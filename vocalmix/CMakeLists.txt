juce_add_plugin(KolayMix
    COMPANY_NAME "Kolay"
    PLUGIN_MANUFACTURER_CODE Kola
    PLUGIN_CODE Kmix
    FORMATS VST3
    PRODUCT_NAME "KolayMix"
    BUNDLE_ID com.kolay.kolaymix
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx)

target_sources(KolayMix PRIVATE KolayMix.cpp)

target_include_directories(KolayMix PRIVATE ${CMAKE_SOURCE_DIR})

target_compile_definitions(KolayMix PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# Turkce karakterler icin kaynak dosyalar UTF-8 okunur
target_compile_options(KolayMix PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(KolayMix
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
