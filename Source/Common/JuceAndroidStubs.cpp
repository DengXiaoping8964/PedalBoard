// Stub for JUCE's push-notification intent handler.
//
// Why this exists: JuceActivity.java unconditionally calls the native
// appOnResume()/appNewIntent() from onResume()/onNewIntent(), but JUCE only
// registers those JNI callbacks when JUCE_PUSH_NOTIFICATIONS_ACTIVITY is
// defined (juce_Windowing_android.cpp). Projucer's Android exporter always
// defines it (plus JUCE_PUSH_NOTIFICATIONS=1); our hand-written CMake
// originally defined neither, so the app crashed on first resume with
// UnsatisfiedLinkError: No implementation found for
// com.rmsl.juce.JuceActivity.appOnResume() (confirmed by on-device crash
// log, HUAWEI DBR-W00 / HarmonyOS 4.2, 2026-12-24).
//
// Defining the macros makes juce_Windowing_android.cpp call
// juce::juce_handleNotificationIntent(), which normally lives in
// juce_gui_extra's PushNotifications Android implementation. We don't link
// juce_gui_extra (no push notifications in this app), so provide the
// no-op here: no notification intents are ever generated, and returning
// false ("not handled") matches JUCE's behaviour when no
// PushNotifications instance exists.

#if defined(__ANDROID__)

namespace juce
{
    bool juce_handleNotificationIntent (void* /*intent*/)
    {
        return false;
    }
} // namespace juce

#endif // __ANDROID__
