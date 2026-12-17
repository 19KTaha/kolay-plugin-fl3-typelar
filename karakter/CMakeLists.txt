juce_add_plugin(KolayKarakter
    COMPANY_NAME "Kolay"
    PLUGIN_MANUFACTURER_CODE Kola
    PLUGIN_CODE Kkar
    FORMATS VST3
    PRODUCT_NAME "KolayKarakter"
    BUNDLE_ID com.kolay.kolaykarakter
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx)

target_sources(KolayKarakter PRIVATE KolayKarakter.cpp)

target_include_directories(KolayKarakter PRIVATE ${CMAKE_SOURCE_DIR})

target_compile_definitions(KolayKarakter PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0)

# Turkce karakterler icin kaynak dosyalar UTF-8 okunur
target_compile_options(KolayKarakter PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

target_link_libraries(KolayKarakter
    PRIVATE
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
