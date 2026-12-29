#pragma once

// Startup diagnostics. Breadcrumbs go to logcat (tag "PedalBoard") AND to
// the on-device crash log file (see CrashLog.h):
//
//   Android/data/com.sen.pedalboard/files/pedalboard-crash.log
//
// so the last line in that file shows how far startup got, no adb needed.
// installCrashLog() must run before the first PEDAL_LOG for the file copy;
// logcat works regardless. No-op off Android.

#include "Common/CrashLog.h"

#if defined (__ANDROID__) || defined (JUCE_ANDROID)
 #define PEDAL_LOG(...)  pedal::crashBreadcrumb (__VA_ARGS__)
 #define PEDAL_LOGE(...) pedal::crashBreadcrumb (__VA_ARGS__)
#else
 #define PEDAL_LOG(...)  do {} while (false)
 #define PEDAL_LOGE(...) do {} while (false)
#endif
