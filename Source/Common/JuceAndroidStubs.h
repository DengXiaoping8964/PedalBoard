// Force-included (CMake -include) into every TU of the Android build.
//
// juce_Windowing_android.cpp calls juce::juce_handleNotificationIntent()
// from the appNewIntent JNI callback (registered when
// JUCE_PUSH_NOTIFICATIONS_ACTIVITY is defined, which JuceActivity.java
// requires), but only *declares* it under
//   #if JUCE_PUSH_NOTIFICATIONS && JUCE_MODULE_AVAILABLE_juce_gui_extra
// We don't link juce_gui_extra, so declare it here; the no-op definition
// is in JuceAndroidStubs.cpp. See that file for the full story.
#pragma once

#if defined(__ANDROID__) && defined(__cplusplus)

namespace juce
{
    bool juce_handleNotificationIntent (void* intent);
}

#endif
