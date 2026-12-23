# The Disperson Delayed plugin wrapper: what Logic sees (AU, and VST3), the controls and the panel.
# The sound itself lives in ../engine.
#
# The identifiers below were chosen once, for the first build (0.1.0), and must never change (Logic finds saved projects'
# plugins by them). Plugin code Dsdl is used by no other particledots plugin (checked against every repo, 2026-12-22).
# PRODUCT_NAME is the file name (DispersonDelayed.component / .vst3); PLUGIN_NAME is the name Logic shows.

juce_add_plugin(DispersonDelayed
    COMPANY_NAME                "particledots"
    BUNDLE_ID                   com.particledots.dispersondelayed
    PLUGIN_MANUFACTURER_CODE    Pdot
    PLUGIN_CODE                 Dsdl
    FORMATS                     AU VST3
    PRODUCT_NAME                "DispersonDelayed"
    PLUGIN_NAME                 "Disperson Delayed"
    DESCRIPTION                 "Three band-pass filters into three delays (inspired by the Nonlinearcircuits Dispersion Delay; not affiliated)"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Fx Delay
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(DispersonDelayed PRIVATE
    Source/Parameters.h
    Source/Parameters.cpp
    Source/PluginProcessor.h
    Source/PluginProcessor.cpp
    Source/PluginEditor.h
    Source/PluginEditor.cpp
    Source/Controls.h
    Source/Controls.cpp
    Source/Style.h
)

target_compile_definitions(DispersonDelayed PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
)

target_link_libraries(DispersonDelayed
    PRIVATE
        dispersondelayed_engine
        DispersonDelayedFonts
        juce::juce_audio_processors
        juce::juce_gui_basics
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
