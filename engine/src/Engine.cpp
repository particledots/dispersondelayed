#include "dispersondelayed/Engine.h"

#include <cstring>

namespace dd
{
namespace
{
    constexpr double kPi = 3.14159265358979323846;

    // The last stage, at the oversampled rate: exactly linear up to 0.7 (-3 dB), then bends towards 0.9.
    // After the way down (whose steep filter can overshoot a little) a last guard: linear up to 0.9, never above 0.98.
    template <int kneePercent, int roomPercent>
    inline float bend (float x)
    {
        constexpr float knee = 0.01f * kneePercent, room = 0.01f * roomPercent;
        const float a = std::fabs (x);
        if (a <= knee) return x;
        const float y = knee + room * std::tanh ((a - knee) / room);
        return x < 0.0f ? -y : y;
    }

    // The random shapes: a value for every cycle, always the same one (so a synced random LFO repeats with the song).
    inline float cycleValue (std::int64_t cycle, int lfo)
    {
        std::uint64_t h = (std::uint64_t) cycle * 0x9E3779B97F4A7C15ull + (std::uint64_t) (lfo + 1) * 0xD1B54A32D192ED03ull;
        h ^= h >> 32; h *= 0xD6E8FEB86659FD93ull; h ^= h >> 32; h *= 0xD6E8FEB86659FD93ull; h ^= h >> 32;
        return (float) ((double) (h >> 11) * (2.0 / 9007199254740992.0) - 1.0);
    }
}

float Engine::lfoValue (int shape, double phase, int lfo)
{
    const double whole = std::floor (phase);
    const float p = (float) (phase - whole);
    const auto cycle = (std::int64_t) whole;
    switch (shape)
    {
        case ShapeTriangle:     return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case ShapeSawUp:        return 2.0f * p - 1.0f;
        case ShapeSawDown:      return 1.0f - 2.0f * p;
        case ShapeSquare:       return p < 0.5f ? 1.0f : -1.0f;
        case ShapeRandomSteps:  return cycleValue (cycle, lfo);
        case ShapeRandomSmooth:
        {
            const float a = cycleValue (cycle, lfo), b = cycleValue (cycle + 1, lfo);
            return a + (b - a) * (0.5f - 0.5f * (float) std::cos (kPi * (double) p));
        }
        default:                return (float) std::sin (2.0 * kPi * (double) p);
    }
}

Engine::Engine()
{
    for (int p = 0; p < kNumPaths; ++p)
    {
        shownHz[p].store (freqHz (params.path[p].freq));
        shownDelay[p].store ((float) delaySecondsUsed (params.path[p].delay, params.path[p].sync, 120.0));
        shownPeak[p].store (0.0f);
        shownTrouble[p].store (false);
        for (auto& b : bars[p]) b.store (0.0f);
        barHead[p].store (0);
        paths[p].chip.seed (0x9E3779B9u + 0x5BD1E995u * (unsigned) p);
    }
    for (auto& a : shownIn) a.store (0.0f);
    for (auto& a : shownOut) a.store (0.0f);
    for (auto& a : shownLfo) a.store (0.0f);
    shownFollow.store (0.0f);
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    // Every Quality's filters are made now (never on the audio thread), and the latency is made the same for all three.
    latencyAll = 0;
    int own[kNumQualities] = {};
    double fastest = 0.0;
    for (int q = 0; q < kNumQualities; ++q)
    {
        const int f = factorFor (q, sr);
        fastest = std::max (fastest, sr * f);
        for (auto& u : up[q]) u.prepare (sr, f);
        for (auto& d : dec[q]) d.prepare (sr, f);
        own[q] = (int) std::lround (up[q][0].latency() + dec[q][0].latency() - (double) (f - 1) / f);
        latencyAll = std::max (latencyAll, own[q]);
    }
    for (int q = 0; q < kNumQualities; ++q) extraDelay[q] = std::min (kLate - 1, latencyAll - own[q]);
    for (auto& P : paths)
    {
        P.clean.prepare (kDelayCeil + 0.05, fastest);
        P.clock.prepare (kDelayCeil + 0.05, sr);
    }
    knob = onePole (0.010, sr);
    step20 = (float) (1.0 / (0.020 * sr));
    every = std::max (1, (int) std::lround (sr / 12000.0));
    knobSlow = onePole (0.010, sr / every);
    step20Slow = step20 * (float) every;
    qStep = (float) (1.0 / (0.006 * sr));
    reset();
}

std::size_t Engine::memoryBytes() const
{
    std::size_t n = 0;
    for (const auto& P : paths) n += P.clean.bytes();
    return n;
}

void Engine::reset()
{
    lfoPhase[0] = lfoPhase[1] = 0.0;
    follow = followOut = 0.0f;
    untilMove = 0;
    for (int k = 0; k < 2; ++k)
        for (int p = 0; p < kNumPaths; ++p)
            lfoOut[k][p] = lfoValue (params.lfoShape[k], -(double) p * spreadDegrees (params.lfoSpread[k]) / 360.0, k);
    for (auto& set : up) for (auto& u : set) u.reset();
    for (auto& set : dec) for (auto& d : set) d.reset();
    std::memset (late, 0, sizeof (late));
    latePos = 0;
    split = params.feed == FeedSplit ? 1.0f : 0.0f;
    mixDry = dryGain (params.mix); mixWet = wetGain (params.mix);
    outGain = levelGain (params.out);
    sharp = sharpnessQ (params.sharpness);
    sharpLog = std::log2 (sharp);
    damage = unit (params.damage);
    for (int p = 0; p < kNumPaths; ++p)
    {
        auto& P = paths[p];
        const auto& S = params.path[p];
        P.on.v = S.on ? 1.0f : 0.0f;
        P.broken.v = S.mode == ModeBroken ? 1.0f : 0.0f;
        P.intoFilter.v = params.feedbackInto == IntoFilter ? 1.0f : 0.0f;
        P.feedback = feedbackGain (S.feedback);
        const float a = (std::clamp (S.pan, -1.0f, 1.0f) + 1.0f) * 0.25f * (float) kPi, l = levelGain (S.level) * 1.41421356f;
        P.gainL = l * std::cos (a); P.gainR = l * std::sin (a);
        P.freqMove = S.freqMove; P.delayMove = S.delayMove;
        P.source[0] = P.sourceWas[0] = S.freqSource; P.source[1] = P.sourceWas[1] = S.delaySource;
        P.sourceMix[0] = P.sourceMix[1] = 1.0f;
        P.setQ = -1.0f;
        P.asleep = ! S.on;
        aim (p, P.light[0].v, P.light[1].v);
        P.delay = std::exp2 (-(double) P.light[1].v);
        shownHz[p].store (std::exp2 (P.light[0].v));
        shownDelay[p].store ((float) P.delay);
    }
    setQuality (std::clamp (params.quality, 0, kNumQualities - 1));
    qPhase = 0; qGain = 1.0f;
}

void Engine::clearPath (int p)
{
    auto& P = paths[p];
    P.filter.reset();
    P.clean.reset();
    P.clock.reset (1.0 / (P.delay * sr));
    P.chip.reset();
    P.chipOut = 0.0f;
    barPhase[p] = 0.0; barPeak[p] = 0.0f;
    for (auto& b : bars[p]) b.store (0.0f, std::memory_order_relaxed);
}

void Engine::setQuality (int q)
{
    qActive = q;
    fac = factorFor (q, sr);
    overRate = sr * fac;
    for (auto& d : dec[q]) d.reset();
    for (int p = 0; p < kNumPaths; ++p)
    {
        paths[p].chip.prepare (overRate);
        paths[p].setLogF = -100.0f;
        clearPath (p);
    }
}

void Engine::setTransport (double tempo, bool isPlaying, double ppq)
{
    bpm = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    playing = isPlaying;
    ppqNow = ppq;
    transportNew = true;
}

float Engine::sourceValue (int source, int path) const
{
    switch (source)
    {
        case MoveLfo1:   return lfoOut[0][path];
        case MoveLfo2:   return lfoOut[1][path];
        case MoveFollow: return followOut;
        default:         return 0.0f;
    }
}

float Engine::moveOf (Path& P, int which, int wanted, int path)
{
    if (wanted != P.source[which]) { P.sourceWas[which] = P.source[which]; P.source[which] = wanted; P.sourceMix[which] = 0.0f; }
    if (P.sourceMix[which] < 1.0f) P.sourceMix[which] = std::min (1.0f, P.sourceMix[which] + step20Slow);
    const float w = P.sourceMix[which];
    float v = w * sourceValue (P.source[which], path);
    if (w < 1.0f) v += (1.0f - w) * sourceValue (P.sourceWas[which], path);
    return v;
}

void Engine::aim (int p, float& logF, float& logD) const
{
    const auto& P = paths[p];
    const auto& S = params.path[p];
    logF = std::log2 (freqHz (S.freq)) + kFreqMoveOct * P.freqMove * sourceValue (P.source[0], p);
    logD = -(std::log2 ((float) delaySecondsUsed (S.delay, S.sync, bpm)) + kDelayMoveOct * P.delayMove * sourceValue (P.source[1], p));
}

float Engine::memoryBar (int p, int bar) const
{
    const auto head = barHead[p].load (std::memory_order_relaxed);
    const auto at = head - 1 - (std::int64_t) std::clamp (bar, 0, kMemoryBars - 1);
    return at < 0 ? 0.0f : bars[p][(std::size_t) (at & (kBarRing - 1))].load (std::memory_order_relaxed);
}

// About 12,000 times a second: the LFOs, the follower's reading, the slow lights, the filters' tuning and the delay times.
void Engine::move (const float* baseF, const float* baseD, const double* lfoInc)
{
    const Params& S = params;
    for (int k = 0; k < 2; ++k)
    {
        lfoPhase[k] += lfoInc[k] * every;
        const double apart = spreadDegrees (S.lfoSpread[k]) / 360.0;
        for (int p = 0; p < kNumPaths; ++p) lfoOut[k][p] = lfoValue (S.lfoShape[k], lfoPhase[k] - p * apart, k);
    }
    followOut = follow > 0.0039810717f ? std::min (1.0f, (20.0f * std::log10 (follow) + 48.0f) / 48.0f) : 0.0f;
    damage += knobSlow * (unit (S.damage) - damage);
    sharpLog += knobSlow * (std::log2 (sharpnessQ (S.sharpness)) - sharpLog);
    sharp = std::exp2 (sharpLog);

    const float topHz = (float) std::min (20000.0, 0.45 * sr), loLog = std::log2 (15.0f), hiLog = std::log2 (topHz);
    const float loDelay = -std::log2 ((float) kDelayCeil), hiDelay = -std::log2 ((float) kDelayFloor);
    for (int p = 0; p < kNumPaths; ++p)
    {
        // Freq and Delay keep following their knobs and movers while a path is off, so it comes back where it should be.
        auto& P = paths[p];
        const auto& s = S.path[p];
        P.freqMove += knobSlow * (std::clamp (s.freqMove, -1.0f, 1.0f) - P.freqMove);
        P.delayMove += knobSlow * (std::clamp (s.delayMove, -1.0f, 1.0f) - P.delayMove);
        const float logF = std::clamp (P.light[0].to (baseF[p] + kFreqMoveOct * P.freqMove * moveOf (P, 0, s.freqSource, p)), loLog, hiLog);
        const float logD = std::clamp (P.light[1].to (-(baseD[p] + kDelayMoveOct * P.delayMove * moveOf (P, 1, s.delaySource, p))), loDelay, hiDelay);
        P.delay = std::exp2 (-(double) logD);
        if (P.on.v > 0.0f || s.on)
        {
            if (logF != P.setLogF || sharp != P.setQ)
            {
                P.filter.set (std::tan (kPi * std::min (0.49 * overRate, std::exp2 ((double) logF)) / overRate), 1.0 / (double) sharp);
                P.setLogF = logF; P.setQ = sharp;
            }
            P.chip.control (P.delay, P.broken.v > 0.0f ? damage : 0.0f, sr / every);
        }
    }
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int numSamples)
{
    const Params& S = params;
    float xl[kMaxFactor], xr[kMaxFactor], yl[kMaxFactor], yr[kMaxFactor];
    float peakIn[2] = {}, peakOut[2] = {}, peakPath[kNumPaths] = {};
    bool trouble[kNumPaths] = {};

    // ---- once per block: what the knobs ask for
    double lfoInc[2];
    for (int k = 0; k < 2; ++k)
    {
        const double beats = kDivisionBeats[divisionIndex (S.lfoRate[k])];
        lfoInc[k] = (S.lfoSync[k] ? bpm / 60.0 / beats : (double) lfoHz (S.lfoRate[k])) / sr;
        if (transportNew && playing && ppqNow > -1.0e6 && S.lfoSync[k]) lfoPhase[k] = ppqNow / beats;      // follows the song
    }
    transportNew = false;
    const double fms = followMs (S.followSpeed) * 0.001;
    const float followUp = onePole (std::max (0.0005, 0.1 * fms), sr), followDown = onePole (fms, sr);
    const float followBoost = std::pow (10.0f, followGainDb (S.followGain) / 20.0f);
    const double lag = lagMs (S.lag) * 0.001;
    for (auto& P : paths)
    {
        P.light[0].setTimes (0.25 * lag, lag, sr / every);                        // brighter = higher filter, shorter delay: quick
        P.light[1].setTimes (0.25 * lag, lag, sr / every);
    }
    const int wantQ = std::clamp (S.quality, 0, kNumQualities - 1);
    const float tDry = dryGain (S.mix), tWet = wetGain (S.mix), tOut = levelGain (S.out);
    float baseF[kNumPaths], baseD[kNumPaths], tFb[kNumPaths], tL[kNumPaths], tR[kNumPaths];
    for (int p = 0; p < kNumPaths; ++p)
    {
        const auto& s = S.path[p];
        baseF[p] = std::log2 (freqHz (s.freq));
        baseD[p] = std::log2 ((float) delaySecondsUsed (s.delay, s.sync, bpm));
        tFb[p] = feedbackGain (s.feedback);
        const float a = (std::clamp (s.pan, -1.0f, 1.0f) + 1.0f) * 0.25f * (float) kPi, l = levelGain (s.level) * 1.41421356f;
        tL[p] = l * std::cos (a); tR[p] = l * std::sin (a);                // equal power; the middle is 0 dB
    }

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = inL != nullptr ? inL[i] : 0.0f, r = inR != nullptr ? inR[i] : l;
        peakIn[0] = std::max (peakIn[0], std::fabs (l));
        peakIn[1] = std::max (peakIn[1], std::fabs (r));

        // ---- Quality: fade out, change (the delays start empty), fade in
        if (qPhase == 0 && wantQ != qActive) qPhase = 1;
        if (qPhase == 1) { qGain -= qStep; if (qGain <= 0.0f) { qGain = 0.0f; setQuality (wantQ); qPhase = 2; untilMove = 0; } }
        else if (qPhase == 2) { qGain += qStep; if (qGain >= 1.0f) { qGain = 1.0f; qPhase = 0; } }

        // ---- the movers
        {
            const float a = std::max (std::fabs (l), std::fabs (r)) * followBoost;
            follow += (a > follow ? followUp : followDown) * (a - follow);
            if (follow < 1.0e-9f) follow = 0.0f;
        }
        if (--untilMove <= 0) { untilMove = every; move (baseF, baseD, lfoInc); }

        // ---- smoothed settings
        split += knob * ((S.feed == FeedSplit ? 1.0f : 0.0f) - split);
        mixDry += knob * (tDry - mixDry);
        mixWet += knob * (tWet - mixWet);
        outGain += knob * (tOut - outGain);
        const float peak = peakGain (sharp), unpeak = 1.0f / peak;

        for (int q = 0; q < kNumQualities; ++q)
        {
            if (q == qActive) { up[q][0].process (l, xl); up[q][1].process (r, xr); }
            else              { up[q][0].push (l);        up[q][1].push (r); }
        }
        for (int s = 0; s < fac; ++s) { yl[s] = mixDry * xl[s]; yr[s] = mixDry * xr[s]; }

        // ---- the three paths
        for (int p = 0; p < kNumPaths; ++p)
        {
            auto& P = paths[p];
            const auto& s = S.path[p];
            P.on.to (s.on ? 1.0f : 0.0f, step20);
            if (P.on.v <= 0.0f)
            {
                if (! P.asleep) { clearPath (p); P.asleep = true; }
                continue;
            }
            P.asleep = false;

            P.broken.to (s.mode == ModeBroken ? 1.0f : 0.0f, step20);
            P.intoFilter.to (S.feedbackInto == IntoFilter ? 1.0f : 0.0f, step20);
            P.feedback += knob * (tFb[p] - P.feedback);
            P.gainL += knob * (tL[p] - P.gainL);
            P.gainR += knob * (tR[p] - P.gainR);
            double from, to;
            P.clock.step (1.0 / (P.delay * sr), from, to);
            const double readStep = (to - from);

            const bool chipHeard = P.broken.v > 0.0f, cleanHeard = P.broken.v < 1.0f;
            const float wl = split * (p == 0 ? 0.5f : (p == 2 ? -0.5f : 0.0f));                 // Sum: both; Split: L, both, R
            const float fIn = P.on.v * (0.5f + wl), rIn = P.on.v * (0.5f - wl);
            const float viaFilter = P.feedback * P.intoFilter.v * unpeak, direct = P.feedback * (1.0f - P.intoFilter.v);
            const float gl = mixWet * P.on.v * P.gainL, gr = mixWet * P.on.v * P.gainR;
            float wrote = 0.0f, heard = 0.0f;
            for (int k = 0; k < fac; ++k)
            {
                // The clean memory is read first, so its repeats come back without any extra delay.
                float y = chipHeard ? P.broken.v * P.chipOut : 0.0f;
                if (cleanHeard) y += (1.0f - P.broken.v) * P.clean.read (from * fac + readStep * (double) k);
                const float x = fIn * xl[k] + rIn * xr[k] + viaFilter * y;
                const float into = softLimit (peak * (float) P.filter.process (x) + direct * y);
                P.clean.write (into);
                P.chipOut = P.chip.process (into, chipHeard);
                wrote = std::max (wrote, std::fabs (into));
                heard = std::max (heard, std::fabs (y));
                yl[k] += gl * y;
                yr[k] += gr * y;
            }
            peakPath[p] = std::max (peakPath[p], heard * std::max (P.gainL, P.gainR));
            trouble[p] = trouble[p] || (chipHeard && P.chip.inTrouble());

            // the picture of what is in the memory
            barPeak[p] = std::max (barPeak[p], wrote);
            barPhase[p] += (double) kMemoryBars / (P.delay * sr);
            if (barPhase[p] >= 1.0)
            {
                barPhase[p] = std::min (barPhase[p] - 1.0, 0.999);
                const auto h = barHead[p].load (std::memory_order_relaxed);
                bars[p][(std::size_t) (h & (kBarRing - 1))].store (barPeak[p], std::memory_order_relaxed);
                barHead[p].store (h + 1, std::memory_order_relaxed);
                barPeak[p] = 0.0f;
            }
        }

        // ---- out
        const float g = outGain * qGain;
        for (int s = 0; s < fac; ++s) { yl[s] = bend<70, 20> (g * yl[s]); yr[s] = bend<70, 20> (g * yr[s]); }
        late[0][latePos] = bend<90, 8> (dec[qActive][0].process (yl));
        late[1][latePos] = bend<90, 8> (dec[qActive][1].process (yr));
        const int from = (latePos - extraDelay[qActive]) & (kLate - 1);
        latePos = (latePos + 1) & (kLate - 1);
        outL[i] = late[0][from];
        outR[i] = late[1][from];
        peakOut[0] = std::max (peakOut[0], std::fabs (outL[i]));
        peakOut[1] = std::max (peakOut[1], std::fabs (outR[i]));
    }

    const float fall = (float) std::exp (-(double) numSamples / (0.15 * sr));
    auto show = [fall] (std::atomic<float>& a, float v) { a.store (std::max (v, a.load (std::memory_order_relaxed) * fall), std::memory_order_relaxed); };
    for (int k = 0; k < 2; ++k)
    {
        show (shownIn[k], peakIn[k]);
        show (shownOut[k], peakOut[k]);
        shownLfo[k].store (lfoOut[k][0], std::memory_order_relaxed);
    }
    shownFollow.store (followOut, std::memory_order_relaxed);
    for (int p = 0; p < kNumPaths; ++p)
    {
        shownHz[p].store (std::exp2 (std::clamp (paths[p].light[0].v, std::log2 (15.0f), std::log2 ((float) std::min (20000.0, 0.45 * sr)))), std::memory_order_relaxed);
        shownDelay[p].store ((float) paths[p].delay, std::memory_order_relaxed);
        show (shownPeak[p], peakPath[p]);
        shownTrouble[p].store (trouble[p], std::memory_order_relaxed);
    }
}
} // namespace dd
