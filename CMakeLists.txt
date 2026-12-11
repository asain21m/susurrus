cmake_minimum_required(VERSION 3.22)

project(VibeFX VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# AVX2 noticeably speeds up NAM (Eigen). Almost every CPU since ~2013 supports it.
option(VIBEFX_AVX2 "Compile with AVX2 + FMA" ON)

add_subdirectory(external/JUCE)

# Plugin formats: VST3, CLAP and Standalone. CLAP comes from external/clap-juce-extensions (MIT).
# No VST2 (Steinberg licence) and no AAX (PACE signing) on purpose.
option(VIBEFX_CLAP "Build the CLAP plugin (external/clap-juce-extensions)" ON)
if(VIBEFX_CLAP)
    add_subdirectory(external/clap-juce-extensions EXCLUDE_FROM_ALL)
endif()

juce_add_plugin(VibeFX
    COMPANY_NAME "Susurrus"
    BUNDLE_ID "com.vibefx.vibefx"
    PLUGIN_MANUFACTURER_CODE Vbfx
    PLUGIN_CODE Vfx1
    FORMATS VST3 Standalone
    PRODUCT_NAME "Susurrus"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Distortion)

if(VIBEFX_CLAP)
    clap_juce_extensions_plugin(TARGET VibeFX
        CLAP_ID "com.vibefx.vibefx"
        CLAP_FEATURES audio-effect distortion stereo)
endif()

set(NAM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/external/NeuralAmpModelerCore)
file(GLOB NAM_SOURCES CONFIGURE_DEPENDS ${NAM_DIR}/NAM/*.cpp ${NAM_DIR}/NAM/*/*.cpp)
file(GLOB_RECURSE VIBEFX_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/Source/*.h)

target_sources(VibeFX PRIVATE ${VIBEFX_SOURCES} ${NAM_SOURCES})

# Interface font: Nunito Regular / SemiBold / ExtraBold (SIL Open Font License, Resources/Fonts/OFL.txt)
juce_add_binary_data(SusurrusAssets
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES
        Resources/Fonts/Nunito-Regular.ttf
        Resources/Fonts/Nunito-SemiBold.ttf
        Resources/Fonts/Nunito-ExtraBold.ttf)
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR}/Source PREFIX Source FILES ${VIBEFX_SOURCES})
source_group(NAM FILES ${NAM_SOURCES})

target_include_directories(VibeFX PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
    ${NAM_DIR}
    ${NAM_DIR}/NAM
    ${NAM_DIR}/Dependencies/nlohmann)
target_include_directories(VibeFX SYSTEM PRIVATE ${NAM_DIR}/Dependencies/eigen)

target_compile_definitions(VibeFX PRIVATE
    NAM_SAMPLE_FLOAT
    NAM_ENABLE_A2_FAST
    NOMINMAX
    _USE_MATH_DEFINES
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

if(MSVC)
    target_compile_options(VibeFX PRIVATE /MP /bigobj /utf-8 $<$<CONFIG:Release>:/O2 /Oi /fp:fast>)
    if(VIBEFX_AVX2)
        target_compile_options(VibeFX PRIVATE /arch:AVX2)
    endif()
else()
    target_compile_options(VibeFX PRIVATE $<$<CONFIG:Release>:-O3 -ffast-math>)
    if(VIBEFX_AVX2)
        target_compile_options(VibeFX PRIVATE -mavx2 -mfma)
    endif()
endif()

target_link_libraries(VibeFX
    PRIVATE
        SusurrusAssets
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_cryptography
    PUBLIC
        juce::juce_recommended_config_flags)

# Dev tool: loads the built VST3 like a DAW does and checks that NAM models process audio and that
# the host tempo reaches tempo-synced blocks. Build with -DVIBEFX_BUILD_HOSTCHECK=ON.
option(VIBEFX_BUILD_HOSTCHECK "Build the VST3 host check tool" OFF)
if(VIBEFX_BUILD_HOSTCHECK)
    juce_add_console_app(VibeFXHostCheck PRODUCT_NAME "VibeFXHostCheck")
    target_sources(VibeFXHostCheck PRIVATE tools/HostCheck/Main.cpp)
    target_compile_definitions(VibeFXHostCheck PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_MODAL_LOOPS_PERMITTED=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 NOMINMAX)
    if(MSVC)
        target_compile_options(VibeFXHostCheck PRIVATE /utf-8 /bigobj)
    endif()
    target_link_libraries(VibeFXHostCheck PRIVATE
        juce::juce_audio_processors juce::juce_audio_utils
        juce::juce_recommended_config_flags)
endif()

# Dev tool: runs the NAM model analyser (level / cab / effects detection) over folders of .nam files
# and prints the measurements as CSV, to calibrate the thresholds in Source/Nam/ModelProfile.cpp.
option(VIBEFX_BUILD_NAMPROFILE "Build the NAM model analyser tool" OFF)
if(VIBEFX_BUILD_NAMPROFILE)
    juce_add_console_app(VibeFXNamProfile PRODUCT_NAME "VibeFXNamProfile")
    target_sources(VibeFXNamProfile PRIVATE tools/NamProfile/Main.cpp Source/Nam/ModelProfile.cpp ${NAM_SOURCES})
    target_include_directories(VibeFXNamProfile PRIVATE Source ${NAM_DIR} ${NAM_DIR}/NAM ${NAM_DIR}/Dependencies/nlohmann)
    target_include_directories(VibeFXNamProfile SYSTEM PRIVATE ${NAM_DIR}/Dependencies/eigen)
    target_compile_definitions(VibeFXNamProfile PRIVATE NAM_SAMPLE_FLOAT NAM_ENABLE_A2_FAST NOMINMAX _USE_MATH_DEFINES
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    if(MSVC)
        target_compile_options(VibeFXNamProfile PRIVATE /MP /bigobj /utf-8 $<$<CONFIG:Release>:/O2 /fp:fast>)
        if(VIBEFX_AVX2)
            target_compile_options(VibeFXNamProfile PRIVATE /arch:AVX2)
        endif()
    endif()
    target_link_libraries(VibeFXNamProfile PRIVATE juce::juce_core juce::juce_dsp juce::juce_cryptography
        juce::juce_recommended_config_flags)
endif()
