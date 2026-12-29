# PedalBoard Android native build.
# Layout expected:
#   pedalboard-android/
#     JUCE/                 (JUCE 8.0.15 checkout, or pass -DJUCE_DIR=...)
#     android-port/
#       Source/  JuceLibraryCode/  vendor/  Resources/
#       android/app/CMakeLists.txt   <- this file
cmake_minimum_required(VERSION 3.22)
project(juce_jni_project)

set(BINARY_NAME "juce_jni")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(PORT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(JUCE_DIR "${PORT_ROOT}/../JUCE" CACHE PATH "Path to the JUCE 8.0.15 checkout")

if (NOT EXISTS "${JUCE_DIR}/modules/juce_core/juce_core.h")
    message(FATAL_ERROR "JUCE not found at ${JUCE_DIR}. Clone JUCE 8.0.15 there or pass -DJUCE_DIR=<path>.")
endif()

# Oboe (AAudio/OpenSL low-latency audio) ships inside juce_audio_devices.
set(OBOE_DIR "${JUCE_DIR}/modules/juce_audio_devices/native/oboe")
add_subdirectory(${OBOE_DIR} ./oboe)

add_library("cpufeatures" STATIC "${ANDROID_NDK}/sources/android/cpufeatures/cpu-features.c")
set_source_files_properties("${ANDROID_NDK}/sources/android/cpufeatures/cpu-features.c"
    PROPERTIES COMPILE_FLAGS "-Wno-sign-conversion -Wno-gnu-statement-expression")

enable_language(ASM)

add_library(${BINARY_NAME} SHARED
    ${PORT_ROOT}/Source/Main.cpp
    ${PORT_ROOT}/Source/Common/CrashLog.cpp
    ${PORT_ROOT}/Source/Common/JuceAndroidStubs.cpp
    ${PORT_ROOT}/Source/Audio/AudioEngine.cpp
    ${PORT_ROOT}/Source/Common/PedalLanguage.cpp
    ${PORT_ROOT}/Source/Effects/EffectFactory.cpp
    ${PORT_ROOT}/Source/VirtualDevice/VBCableRouterAndroid.cpp
    ${PORT_ROOT}/Source/UI/DarkLookAndFeel.cpp
    ${PORT_ROOT}/Source/UI/EffectCard.cpp
    ${PORT_ROOT}/Source/UI/DeviceChooserPanel.cpp
    ${PORT_ROOT}/Source/UI/MainComponent.cpp

    ${PORT_ROOT}/JuceLibraryCode/PedalBoardIRData.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_core.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_core_CompilationTime.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_events.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_data_structures.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_graphics.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_graphics_Harfbuzz.cpp
    ${JUCE_DIR}/modules/juce_graphics/juce_graphics_Sheenbidi.c
    ${PORT_ROOT}/JuceLibraryCode/include_juce_gui_basics.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_gui_basics_2.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_gui_basics_3.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_gui_basics_4.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_gui_basics_5.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_audio_basics.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_audio_devices.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_audio_formats.cpp
    ${PORT_ROOT}/JuceLibraryCode/include_juce_dsp.cpp
)

target_include_directories(${BINARY_NAME} PRIVATE
    ${PORT_ROOT}/Source
    ${PORT_ROOT}/JuceLibraryCode
    ${JUCE_DIR}/modules
    ${PORT_ROOT}/vendor/signalsmith-stretch/repo/include
    ${PORT_ROOT}/vendor/signalsmith-stretch/linear/include
    "${ANDROID_NDK}/sources/android/cpufeatures"
)

target_compile_definitions(${BINARY_NAME} PRIVATE
    JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_MODULE_AVAILABLE_juce_core=1
    JUCE_MODULE_AVAILABLE_juce_events=1
    JUCE_MODULE_AVAILABLE_juce_data_structures=1
    JUCE_MODULE_AVAILABLE_juce_graphics=1
    JUCE_MODULE_AVAILABLE_juce_gui_basics=1
    JUCE_MODULE_AVAILABLE_juce_audio_basics=1
    JUCE_MODULE_AVAILABLE_juce_audio_devices=1
    JUCE_MODULE_AVAILABLE_juce_audio_formats=1
    JUCE_MODULE_AVAILABLE_juce_dsp=1
    JUCE_STANDALONE_APPLICATION=1
    JUCE_ANDROID=1
    JUCE_ANDROID_API_VERSION=24
    JUCE_ANDROID_GL_ES_VERSION_3_0=1
    # Audio back ends: Oboe (AAudio with OpenSL fallback) only.
    JUCE_USE_ANDROID_OBOE=1
    JUCE_USE_ANDROID_OPENSLES=0
    JUCE_ASIO=0
    JUCE_WASAPI=0
    JUCE_WASAPI_EXCLUSIVE=0
    JUCE_DIRECTSOUND=0
    JUCE_ALSA=0
    JUCE_COREAUDIO=0
    JUCE_AUHAL=0
    # No plugin hosting, browser, curl or splash on Android.
    # JUCE_PUSH_NOTIFICATIONS must be 1 with the activity macro below, even
    # though the app sends no notifications: JuceActivity.java calls the
    # native appOnResume()/appNewIntent() unconditionally, and JUCE only
    # registers them when JUCE_PUSH_NOTIFICATIONS_ACTIVITY is defined
    # (this is what Projucer's Android exporter emits). Omitting them
    # crashes on first resume with UnsatisfiedLinkError. The intent
    # handler itself is stubbed in Source/Common/JuceAndroidStubs.cpp
    # because juce_gui_extra is not linked.
    JUCE_PLUGINHOST_VST3=0
    JUCE_PLUGINHOST_VST=0
    JUCE_PLUGINHOST_AU=0
    JUCE_PLUGINHOST_LADSPA=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_PUSH_NOTIFICATIONS=1
    "JUCE_PUSH_NOTIFICATIONS_ACTIVITY=\"com/rmsl/juce/JuceActivity\""
    JUCE_APP_VERSION=1.1.0
    JUCE_APP_VERSION_HEX=0x10100
    JUCE_PROJUCER_VERSION=0x8000f
    JUCE_CONTENT_SHARING=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    $<$<CONFIG:Debug>:DEBUG=1>
    $<$<CONFIG:Debug>:_DEBUG=1>
    $<$<CONFIG:Release>:NDEBUG=1>
)

target_compile_options(${BINARY_NAME} PRIVATE
    # Declares juce::juce_handleNotificationIntent (see JuceAndroidStubs.h).
    -include ${PORT_ROOT}/Source/Common/JuceAndroidStubs.h
    -fsigned-char
    -Wno-unused-parameter
)

find_library(log-lib log)
find_library(android-lib android)
find_library(gles-lib GLESv3)
find_library(egl-lib EGL)

target_link_libraries(${BINARY_NAME}
    ${log-lib}
    ${android-lib}
    ${gles-lib}
    ${egl-lib}
    cpufeatures
    oboe
)
