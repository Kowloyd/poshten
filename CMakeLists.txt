# POSHTEN — Physical Modeling Piano VST by fiftyONE3
cmake_minimum_required(VERSION 3.22)
project(POSHTEN VERSION 1.0.0 LANGUAGES C CXX)

option(POSHTEN_SANITIZE "AddressSanitizer + UBSan (za testove)" OFF)
if(POSHTEN_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    # izvorni kod je UTF-8 (naša slova u nazivima preseta); veliki fabrički nizovi traže /bigobj
    add_compile_options(/utf-8 /bigobj /permissive-)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS NOMINMAX)
endif()
# statički MSVC runtime: plugin i alati ne traže instaliran Visual C++ Redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")   # Universal Binary
endif()

# --- JUCE: lokalna kopija (-DPOSHTEN_JUCE_PATH=...) ili automatsko preuzimanje
set(POSHTEN_JUCE_PATH "" CACHE PATH "Putanja do JUCE foldera (prazno = preuzmi automatski)")
set(POSHTEN_FORMATS "VST3;AU;Standalone" CACHE STRING "Formati plugina")
option(POSHTEN_HEADLESS_LINUX "Linux build bez XRandR/Xinerama/ALSA zaglavlja (CI provjera)" OFF)

if(POSHTEN_JUCE_PATH)
    add_subdirectory(${POSHTEN_JUCE_PATH} JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.4 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(NOT APPLE)
    list(REMOVE_ITEM POSHTEN_FORMATS AU)
endif()

juce_add_plugin(POSHTEN
    COMPANY_NAME                "fiftyONE3"
    COMPANY_WEBSITE             ""
    BUNDLE_ID                   "com.fiftyone3.poshten"
    PLUGIN_MANUFACTURER_CODE    F513
    PLUGIN_CODE                 Psht
    PRODUCT_NAME                "POSHTEN"
    DESCRIPTION                 "Physical Modeling Piano VST by fiftyONE3"
    FORMATS                     ${POSHTEN_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           TRUE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Piano
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice)

target_sources(POSHTEN PRIVATE
    Source/plugin/PluginProcessor.cpp
    Source/plugin/PluginEditor.cpp
    Source/plugin/UserPresets.cpp
    Source/plugin/PresetBrowser.cpp)

# resursi: OFL fontovi (Anton, Fira Sans) uvijek; logo ako postoji Resources/logo.png
set(POSHTEN_RESOURCES
    Resources/fonts/Anton-Regular.ttf
    Resources/fonts/FiraSans-Medium.ttf
    Resources/fonts/FiraSans-SemiBold.ttf)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/Resources/logo.png")
    list(APPEND POSHTEN_RESOURCES Resources/logo.png)
    target_compile_definitions(POSHTEN PRIVATE POSHTEN_HAS_LOGO=1)
endif()
juce_add_binary_data(PoshtenData SOURCES ${POSHTEN_RESOURCES})
target_link_libraries(POSHTEN PUBLIC PoshtenData)

target_compile_definitions(POSHTEN PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

if(POSHTEN_HEADLESS_LINUX)
    target_compile_definitions(POSHTEN PUBLIC JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_ALSA=0 JUCE_JACK=0)
endif()

target_link_libraries(POSHTEN
    PRIVATE
        juce::juce_audio_utils
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# --- offline render / test alat (bez JUCE-a)
add_executable(poshten_render tools/render_demo.cpp)
target_include_directories(poshten_render PRIVATE Source)
if(NOT MSVC)
    target_compile_options(poshten_render PRIVATE -O3)
endif()

# --- test plugina bez DAW-a (MIDI, MIDI Learn, MPE, stanje, GUI snimci)
option(POSHTEN_BUILD_TESTS "Napravi poshten_plugin_test" OFF)
if(POSHTEN_BUILD_TESTS)
    juce_add_console_app(poshten_plugin_test PRODUCT_NAME "poshten_plugin_test")
    target_sources(poshten_plugin_test PRIVATE tools/PluginSmokeTest.cpp)
    target_compile_definitions(poshten_plugin_test PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(poshten_plugin_test PRIVATE POSHTEN juce::juce_audio_utils juce::juce_audio_formats)

    # generator fabričkih banaka (renderuje i validira presete kroz pravi procesor)
    juce_add_console_app(poshten_preset_gen PRODUCT_NAME "poshten_preset_gen")
    target_sources(poshten_preset_gen PRIVATE tools/presets/GenerateFactoryBanks.cpp)
    target_compile_definitions(poshten_preset_gen PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(poshten_preset_gen PRIVATE POSHTEN juce::juce_audio_utils juce::juce_audio_formats)

    # mjerenje CPU/RAM kroz cijeli plugin
    juce_add_console_app(poshten_bench PRODUCT_NAME "poshten_bench")
    target_sources(poshten_bench PRIVATE tools/audit/PluginBench.cpp)
    target_compile_definitions(poshten_bench PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(poshten_bench PRIVATE POSHTEN juce::juce_audio_utils)

    # stres testovi kroz cijeli plugin
    juce_add_console_app(poshten_stress PRODUCT_NAME "poshten_stress")
    target_sources(poshten_stress PRIVATE tools/audit/PluginStress.cpp)
    target_compile_definitions(poshten_stress PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(poshten_stress PRIVATE POSHTEN juce::juce_audio_utils)

    # demo snimci kroz pravi plugin
    juce_add_console_app(poshten_demos PRODUCT_NAME "poshten_demos")
    target_sources(poshten_demos PRIVATE tools/demos/RenderDemos.cpp)
    target_compile_definitions(poshten_demos PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(poshten_demos PRIVATE POSHTEN juce::juce_audio_utils juce::juce_audio_formats)

    # DSP testovi bez JUCE-a (faza 2: engine-i i mikser, faza 3: SPECTRAL, arpeggiator)
    foreach(t phase2_tests phase3_tests arp_tests)
        add_executable(poshten_${t} tools/audit/${t}.cpp)
        target_include_directories(poshten_${t} PRIVATE Source)
        if(NOT MSVC)
            target_compile_options(poshten_${t} PRIVATE -O2)
        else()
            # testovi drže PoshtenSynth (~450 KB) na steku; Windows podrazumijeva 1 MB steka (Linux/macOS 8 MB)
            target_link_options(poshten_${t} PRIVATE /STACK:16777216)
        endif()
    endforeach()

    enable_testing()
    add_test(NAME dsp_phase2   COMMAND poshten_phase2_tests)
    add_test(NAME dsp_phase3   COMMAND poshten_phase3_tests)
    add_test(NAME dsp_arp      COMMAND poshten_arp_tests)
    add_test(NAME plugin_smoke COMMAND poshten_plugin_test)
    add_test(NAME plugin_stress COMMAND poshten_stress)
endif()

# --- audio primjeri (12 originalnih komada i demonstracija)
add_executable(poshten_examples tools/render_examples.cpp)
target_include_directories(poshten_examples PRIVATE Source)
