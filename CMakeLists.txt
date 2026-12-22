cmake_minimum_required(VERSION 3.22)

# macOS: must be set before project() to take effect. Runs on macOS 11 Big Sur and later, Apple Silicon + Intel.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
endif()
project(ApolloTrinity VERSION 0.8.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")   # static runtime: no VC++ redistributable needed

if(DEFINED ENV{JUCE_DIR})
    add_subdirectory($ENV{JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.12 GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

# Neural Amp Modeler engine (MIT) + Eigen (MPL2), used by Apollo Nexus to play .nam captures
include(FetchContent)
if(DEFINED ENV{NAM_DIR})
    set(nam_SOURCE_DIR $ENV{NAM_DIR})
else()
    FetchContent_Declare(nam GIT_REPOSITORY https://github.com/sdatkinson/NeuralAmpModelerCore.git GIT_TAG v0.6.2 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
    FetchContent_MakeAvailable(nam)
endif()
if(DEFINED ENV{EIGEN_DIR})
    set(eigen_SOURCE_DIR $ENV{EIGEN_DIR})
else()
    FetchContent_Declare(eigen GIT_REPOSITORY https://gitlab.com/libeigen/eigen.git GIT_TAG 3.4.0 GIT_SHALLOW TRUE SOURCE_SUBDIR _none)
    FetchContent_MakeAvailable(eigen)
endif()
file(GLOB NAM_SOURCES ${nam_SOURCE_DIR}/NAM/*.cpp ${nam_SOURCE_DIR}/NAM/wavenet/*.cpp)
add_library(ApolloNam STATIC ${NAM_SOURCES} Source/nexus/NamModel.cpp)
target_include_directories(ApolloNam SYSTEM PRIVATE ${nam_SOURCE_DIR} ${nam_SOURCE_DIR}/Dependencies/nlohmann ${nam_SOURCE_DIR}/Dependencies ${eigen_SOURCE_DIR})
target_compile_features(ApolloNam PRIVATE cxx_std_20)
target_compile_definitions(ApolloNam PRIVATE NAM_ENABLE_A2_FAST NOMINMAX)
set_target_properties(ApolloNam PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 20)
if(MSVC)
    target_compile_options(ApolloNam PRIVATE /bigobj /w)
else()
    target_compile_options(ApolloNam PRIVATE -w)
endif()

set(APOLLO_FORMATS Standalone VST3)
if(APPLE)
    list(APPEND APOLLO_FORMATS AU)
endif()

juce_add_plugin(ApolloTrinity
    COMPANY_NAME "Apollo Development LLC"
    BUNDLE_ID "io.apollodevelopment.trinity"
    PLUGIN_MANUFACTURER_CODE Aplo
    PLUGIN_CODE Atr1
    FORMATS ${APOLLO_FORMATS}
    PRODUCT_NAME "Apollo Trinity"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Apollo Trinity needs your audio interface input to process your guitar."
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    NEEDS_MIDI_OUTPUT FALSE
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD FALSE)

juce_add_binary_data(ApolloData SOURCES
    Resources/cab_recto_412.wav
    Resources/cab_blues_112.wav
    Resources/cab_brit_412.wav
    Resources/cab_ember_412.wav
    Resources/cab_open_212.wav
    Resources/cab_blue_212.wav
    Resources/cab_crystal_212.wav
    Resources/cab_tweed_410.wav
    Resources/cab_fury_412.wav
    Resources/cab_titan_810.wav
    Resources/fonts/Inter-Light.ttf
    Resources/fonts/Inter-Regular.ttf
    Resources/fonts/Inter-Medium.ttf
    Resources/fonts/Inter-SemiBold.ttf
    Resources/fonts/Inter-Bold.ttf
    Resources/fonts/Cinzel-Regular.ttf
    Resources/fonts/Cinzel-Bold.ttf
    Resources/fonts/GreatVibes-Regular.ttf
    Resources/ui/background.jpg
    Resources/ui/title.png
    Resources/ui/tall_green.png
    Resources/ui/tall_blue.png
    Resources/ui/tall_red.png
    Resources/ui/tall_gold.png
    Resources/ui/tall_blue2.png
    Resources/ui/tall_orange.png
    Resources/ui/tall_purple.png
    Resources/ui/tall_teal.png
    Resources/ui/grime_dark.png
    Resources/ui/grime_light.png
    Resources/ui/amp_cathedral.png
    Resources/ui/amp_riot.png
    Resources/ui/amp_ember.png
    Resources/ui/cab_ember.png
    Resources/ui/amp_soloist.png
    Resources/ui/cab.png
    Resources/ui/knob.png
    Resources/ui/mic_dynamic.png
    Resources/ui/mic_ribbon.png
    Resources/ui/mic_condenser.png
    Resources/ui/pedal_green.png
    Resources/ui/pedal_blue.png
    Resources/ui/pedal_red.png
    Resources/ui/pedal_gold.png
    Resources/ui/pedal_blue2.png
    Resources/ui/pedal_orange.png
    Resources/ui/pedal_purple.png
    Resources/web/remote.html
    Resources/web/nexus.html)

target_sources(ApolloTrinity PRIVATE Source/PluginProcessor.cpp Source/PluginEditor.cpp)
if(APPLE)
    target_sources(ApolloTrinity PRIVATE Source/MacSupport.mm)
endif()

target_compile_definitions(ApolloTrinity PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_ASIO=1                     # low-latency drivers in the standalone app (ASIO SDK is bundled with JUCE 8.0.11+)
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0)

target_link_libraries(ApolloTrinity
    PRIVATE ApolloData juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Apollo Nexus: modular modeler (own version number and update channel)
set(NEXUS_VERSION 0.3.1)
juce_add_plugin(ApolloNexus
    VERSION ${NEXUS_VERSION}
    COMPANY_NAME "Apollo Development LLC"
    BUNDLE_ID io.apollodevelopment.nexus
    PLUGIN_MANUFACTURER_CODE Aplo
    PLUGIN_CODE Anx1
    FORMATS ${APOLLO_FORMATS}
    PRODUCT_NAME "Apollo Nexus"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "Apollo Nexus needs your audio interface input to process your guitar."
    AU_MAIN_TYPE kAudioUnitType_MusicEffect
    VST3_CATEGORIES Fx Distortion
    COPY_PLUGIN_AFTER_BUILD FALSE)
target_sources(ApolloNexus PRIVATE Source/nexus/NexusProcessor.cpp Source/nexus/NexusEditor.cpp)
if(APPLE)
    target_sources(ApolloNexus PRIVATE Source/MacSupport.mm)
endif()
set(NEXUS_DEFS
    APOLLO_APP_NAME="Apollo Nexus" APOLLO_UPDATE_CHANNEL="nexus-updates" APOLLO_INSTALLER_PREFIX="ApolloNexus-Setup-"
    APOLLO_SONGS_FOLDER="Apollo Nexus Songs" APOLLO_REMOTE_PAGE="nexus_html")
target_compile_definitions(ApolloNexus PUBLIC
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0 JUCE_ASIO=1 JUCE_USE_WINDOWS_MEDIA_FORMAT=0 APOLLO_STANDALONE_UI=1
    ${NEXUS_DEFS})
target_link_libraries(ApolloNexus
    PRIVATE ApolloData ApolloNam juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra juce::juce_cryptography
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)

option(APOLLO_BUILD_TESTS "Build the offline render test" OFF)
if(APOLLO_BUILD_TESTS)
    juce_add_console_app(ApolloRender PRODUCT_NAME "ApolloRender")
    target_sources(ApolloRender PRIVATE tests/render.cpp Source/PluginProcessor.cpp Source/PluginEditor.cpp)
    target_compile_definitions(ApolloRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1
        JucePlugin_Name="Apollo Trinity" JucePlugin_VersionString="${PROJECT_VERSION}" JucePlugin_Build_Standalone=1 JucePlugin_WantsMidiInput=1 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(ApolloRender PRIVATE ApolloData juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra juce::juce_cryptography
        juce::juce_recommended_config_flags)
    juce_add_console_app(NexusRender PRODUCT_NAME "NexusRender")
    target_sources(NexusRender PRIVATE tests/nexus_render.cpp Source/nexus/NexusProcessor.cpp Source/nexus/NexusEditor.cpp)
    target_compile_definitions(NexusRender PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1 JUCE_MODAL_LOOPS_PERMITTED=1
        JucePlugin_Name="Apollo Nexus" JucePlugin_VersionString="${NEXUS_VERSION}" JucePlugin_Build_Standalone=1 JucePlugin_WantsMidiInput=1 ${NEXUS_DEFS})
    target_link_libraries(NexusRender PRIVATE ApolloData ApolloNam juce::juce_audio_utils juce::juce_dsp juce::juce_gui_extra juce::juce_cryptography
        juce::juce_recommended_config_flags)
endif()
