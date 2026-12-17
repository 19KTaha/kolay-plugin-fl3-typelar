juce_add_plugin(KolayTune
    COMPANY_NAME "Kolay"
    PLUGIN_MANUFACTURER_CODE Kola
    PLUGIN_CODE Ktun
    FORMATS VST3
    PRODUCT_NAME "KolayTune"
    BUNDLE_ID com.kolay.kolaytune
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx)

target_sources(KolayTune PRIVATE KolayTune.cpp)

target_include_directories(KolayTune PRIVATE ${CMAKE_SOURCE_DIR})

target_compile_definitions(KolayTune PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# Turkce karakterler icin kaynak dosyalar UTF-8 okunur
target_compile_options(KolayTune PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(KolayTune
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
