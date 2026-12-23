// Disperson Delayed engine: the building blocks of one path. Header only, plain C++17.
//
//   BandPass    a zero-delay-feedback state-variable filter, band-pass output (the filter form of MODUQUAD and PEDWAR).
//   SlowLight   a value that follows its target like a light sensor: quick one way, slow the other.
//   ClockTime   the delay's clock. The delay is a fixed length of memory read by a clock whose speed can change (as in the
//               module's delay chip), so a changing delay time bends the pitch and never plays backwards.
//   CleanDelay  the memory of the Normal mode: every sample kept exactly.
//   Chip        the memory of the Broken mode: 44,000 one-bit cells with an adaptive delta coder in front and behind (what
//               the PT2399's data sheet describes), and the ways it breaks down (Damage).

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace dd
{
    inline float onePole (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (std::max (1.0e-6, seconds) * rate))); }

    struct Random                          // xorshift: the same numbers on every computer
    {
        std::uint32_t s = 0x9E3779B9u;
        std::uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
        float unit() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }           // 0 .. <1
    };

    // From Mimic-Phon (through Anamnesis): exactly linear below 0.8, bends smoothly towards 1.0 and never goes above it.
    // Every repeat passes it on its way into the delay, so the loop can pile up but never run away.
    inline float softLimit (float x)
    {
        constexpr float knee = 0.8f, room = 1.0f - knee;
        const float a = std::fabs (x);
        if (! (a > knee)) return x;
        const float y = knee + room * std::tanh ((a - knee) / room);
        return x < 0.0f ? -y : y;
    }

    struct BandPass
    {
        double ic1 = 0.0, ic2 = 0.0;
        double g = 0.1, k = 0.2, a1 = 1.0, a2 = 0.0;
        void reset() { ic1 = ic2 = 0.0; }
        void set (double newG, double newK) { g = newG; k = newK; a1 = 1.0 / (1.0 + g * (g + k)); a2 = g * a1; }
        // Gain 1 at the peak.
        double process (double x)
        {
            const double v3 = x - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + g * v1;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            return k * v1;
        }
    };

    struct SlowLight
    {
        float v = 0.0f, up = 0.1f, down = 0.1f;
        void setTimes (double secondsUp, double secondsDown, double rate) { up = onePole (secondsUp, rate); down = onePole (secondsDown, rate); }
        float to (float target) { v += (target > v ? up : down) * (target - v); return v; }
    };

    // Counts how many times the memory has gone round (phi). A sound put in at time t comes out when phi has grown by 1.
    // phi is kept for every project-rate sample, so the read point is found exactly, whatever the clock did in between.
    class ClockTime
    {
    public:
        void prepare (double seconds, double rate)
        {
            std::size_t n = 1;
            while ((double) n < seconds * rate + 16.0) n <<= 1;
            phi.assign (n, 0.0);
            mask = (std::int64_t) n - 1;
            reset (0.01);
        }
        // From here on the memory is empty; perSample = 1 / (delay in samples).
        void reset (double perSample) { now = 0; phi[0] = 0.0; j = 0; first = perSample; }
        // The clock advances by perSample over this sample. Gives the read point (in samples) at its start and end.
        void step (double perSample, double& readStart, double& readEnd)
        {
            readStart = find (phi[(std::size_t) (now & mask)] - 1.0);
            const double next = phi[(std::size_t) (now & mask)] + perSample;
            ++now;
            phi[(std::size_t) (now & mask)] = next;
            readEnd = find (next - 1.0);
        }
        std::int64_t time() const { return now; }
    private:
        double find (double target)
        {
            if (target < 0.0) return target / first;                      // before anything was put in
            if (now - j > mask - 2) j = now - mask + 2;                    // (never in practice)
            while (j + 1 < now && phi[(std::size_t) ((j + 1) & mask)] <= target) ++j;
            const double a = phi[(std::size_t) (j & mask)], b = phi[(std::size_t) ((j + 1) & mask)];
            return (double) j + (b > a ? (target - a) / (b - a) : 0.0);
        }
        std::vector<double> phi;
        std::int64_t mask = 0, now = 0, j = 0;
        double first = 0.01;
    };

    class CleanDelay
    {
    public:
        void prepare (double seconds, double rate)
        {
            std::size_t n = 1;
            while ((double) n < seconds * rate + 64.0) n <<= 1;
            data.assign (n, 0.0f);
            mask = (std::int64_t) n - 1;
            reset();
        }
        void reset() { count = 0; }                                        // what was there before is never read again
        void write (float x) { data[(std::size_t) (count & mask)] = x; ++count; }
        // The sound at position "pos" (counted in samples written), between samples if need be (cubic, as in Anamnesis).
        float read (double pos) const
        {
            const double whole = std::floor (pos);
            const std::int64_t i = (std::int64_t) whole;
            const float f = (float) (pos - whole);
            const float xm1 = tap (i - 1), x0 = tap (i), x1 = tap (i + 1), x2 = tap (i + 2);
            const float c1 = 0.5f * (x1 - xm1);
            const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            return ((c3 * f + c2) * f + c1) * f + x0;
        }
        std::size_t bytes() const { return data.size() * sizeof (float); }
    private:
        float tap (std::int64_t i) const { return (i < 0 || i >= count || i < count - mask) ? 0.0f : data[(std::size_t) (i & mask)]; }
        std::vector<float> data;
        std::int64_t mask = 0, count = 0;
    };

    // The adaptive delta coder: each bit says "go up" or "go down"; a run of equal bits makes the steps bigger, a mix makes
    // them smaller. The same circuit rebuilds the sound from the bits. The steps are counted in ticks of the clock, so a
    // slower clock plays the same sound lower and rougher, not louder.
    struct DeltaCoder
    {
        static constexpr float kStepMin = 0.0012f, kStepMax = 0.40f;       // of full scale, for one tick
        float est = 0.0f, steep = 0.0f, step = 0.0f;
        unsigned run = 2;
        void reset() { est = steep = step = 0.0f; run = 2; }
        // "settle": 1 / how many ticks the step size takes to settle.
        void take (bool b, float settle)
        {
            run = ((run << 1) | (b ? 1u : 0u)) & 7u;
            const bool same = run == 7u || run == 0u;
            steep += settle * ((same ? 1.0f : 0.0f) - steep);
            const float s = kStepMin + kStepMax * steep * steep;
            step = b ? s : -s;
        }
        // The integrator between bits: "ticks" is the part of a tick that passes (a small leak keeps it centred).
        void advance (float ticks, float leak) { est += step * ticks; est -= leak * est; }
    };

    class Chip
    {
    public:
        static constexpr double kCells = 44000.0;
        static constexpr double kFastest = 384000.0;       // the clock's ceiling (short delays then use fewer cells)
        static constexpr int kRing = 1 << 18;

        void prepare (double overRate)
        {
            if (bits.empty()) bits.assign (kRing, 0);
            sub = std::max (1, (int) std::lround (kFastest / overRate));
            dt = 1.0 / (overRate * sub);
            ceiling = 0.999 / dt;
            leak = (float) (dt / 0.020);
            tone = onePole (1.0 / (2.0 * 3.14159265358979 * 15900.0), overRate);       // the module's 1k and 10 nF
            block = onePole (1.0 / (2.0 * 3.14159265358979 * 12.0), overRate);
            reset();
        }
        void reset()
        {
            in.reset(); out.reset();
            tick = 0; phase = 0.0; toneState = blockState = 0.0f;
            eventLeft = 0; event = None; loopLen = 0; clockMul = 1.0f; nextFlip = 500;
        }
        void seed (std::uint32_t s) { rnd.s = s; }

        // About 12,000 times a second ("rate"): the delay time wanted, and how badly the chip is doing (Damage, 0 = perfectly).
        void control (double delaySeconds, float damage, double rate)
        {
            const double wanted = kCells / delaySeconds;
            const double clock = std::min (wanted, ceiling);
            cells = (int) std::lround (clock * delaySeconds);
            settle = (float) (1.0 / std::max (180.0, 0.004 * clock));                    // 4 ms, or 180 ticks of a slow clock

            // The longer the delay, the more the chip is outside what it was made for, and the more goes wrong.
            const float strain = damage * (0.45f + 0.55f * (float) std::clamp ((delaySeconds - 0.10) / 0.70, 0.0, 1.0));
            stress = strain;
            if (event != None && --eventLeft <= 0)
            {
                event = None;
                loopLen = 0;
            }
            if (event == None && strain > 0.0f)
            {
                const float perSecond = 10.0f * std::pow (strain, 1.6f);       // Damage at full: about ten a second
                if (rnd.unit() < perSecond / (float) rate)
                    begin (clock, rate);
            }
            float target = 1.0f;
            if (event == Slip) target = slipTo;
            else if (event == Stall) target = 0.0f;
            clockMul += onePole (0.0015, rate) * (target - clockMul);         // the clock itself takes a moment
            // a slightly unsteady clock
            if (strain > 0.0f) { wobble += 0.01f * ((rnd.unit() - 0.5f) - wobble); }
            else wobble = 0.0f;
            const double c = clock * std::max (0.0, (double) clockMul * (1.0 + 1.5 * strain * wobble));
            inc = std::min (0.999, c * dt);
        }

        // One oversampled sample. "listen" false: only record (the Normal mode is being heard).
        float process (float x, bool listen)
        {
            const float d = (float) inc;
            for (int s = 0; s < sub; ++s)
            {
                in.advance (d, leak);
                if (listen) out.advance (d, leak);
                phase += inc;
                if (phase >= 1.0)
                {
                    phase -= 1.0;
                    const bool b = x > in.est;
                    in.take (b, settle);
                    bits[(std::size_t) (tick & (kRing - 1))] = b ? 1 : 0;
                    ++tick;
                    if (listen) out.take (fetch(), settle);
                }
            }
            if (! listen) { out.est *= 0.999f; return 0.0f; }
            toneState += tone * (out.est - toneState);
            blockState += block * (toneState - blockState);
            return toneState - blockState;
        }

        float writtenLevel() const { return std::fabs (in.est); }
        double turns() const { return cells > 0 ? (double) tick / (double) cells : 0.0; }
        bool inTrouble() const { return event != None; }
        std::uint64_t troubles() const { return count; }

    private:
        enum Event { None = 0, Slip, Stall, Stutter };

        // Something goes wrong: the clock slips down, the chip stalls, or it repeats a scrap of memory. Always ends by itself.
        void begin (double clock, double rate)
        {
            ++count;
            const float r = rnd.unit(), how = rnd.unit();
            if (r < 0.40f)
            {
                event = Slip;
                slipTo = std::exp2 (-1.0f - 3.0f * stress * rnd.unit());
                eventLeft = (int) (rate * (0.010 + 0.160 * how));
            }
            else if (r < 0.40f + 0.22f * std::min (1.0f, 1.5f * stress))
            {
                event = Stall;
                eventLeft = (int) (rate * (0.015 + (0.05 + 0.45 * stress) * how * how));
            }
            else
            {
                event = Stutter;
                const double len = 0.004 + 0.070 * how * how;               // 4 .. 74 ms, two to nine times
                const int times = 2 + (int) (rnd.unit() * (2.0f + 6.0f * stress));
                loopLen = std::max (16, (int) (len * clock));
                loopFrom = tick - cells;
                loopAt = 0;
                eventLeft = (int) (rate * std::min (0.6, len * times));
            }
        }
        bool fetch()
        {
            std::int64_t at = tick - 1 - cells;
            if (event == Stutter && loopLen > 0) { at = loopFrom + loopAt; if (++loopAt >= loopLen) loopAt = 0; }
            if (at < 0 || tick - at >= kRing) return (tick & 1) != 0;       // nothing there yet: the bit pattern of silence
            bool b = bits[(std::size_t) (at & (kRing - 1))] != 0;
            // (only while there is a sound in the memory: forgotten bits of silence would crackle for ever)
            if (stress > 0.0f && out.steep > 0.002f && --nextFlip <= 0)
            {
                b = ! b;                                                    // a cell that forgot
                nextFlip = 1 + (int) (-std::log (1.0f - rnd.unit()) / (0.0002f + 0.030f * stress * stress));
            }
            else if (stress <= 0.0f) nextFlip = 0;
            return b;
        }

        std::vector<std::uint8_t> bits;
        DeltaCoder in, out;
        Random rnd;
        int sub = 2, cells = 44000, eventLeft = 0, loopLen = 0, loopAt = 0, nextFlip = 0;
        double dt = 1.0 / 384000.0, ceiling = 384000.0, phase = 0.0, inc = 0.1;
        std::int64_t tick = 0, loopFrom = 0;
        std::uint64_t count = 0;
        float leak = 0.0f, settle = 1.0f / 180.0f, tone = 1.0f, block = 0.0f, toneState = 0.0f, blockState = 0.0f;
        float clockMul = 1.0f, slipTo = 1.0f, stress = 0.0f, wobble = 0.0f;
        Event event = None;
    };
} // namespace dd
