#pragma once

// On-device crash / startup log (Android diagnostic builds).
//
// The HarmonyOS 4.2 launch crash produced no logcat access and no permission
// dialog, so breadcrumbs now go to a file the user can retrieve with the
// file manager, no adb needed:
//
//   Android/data/com.sen.pedalboard/files/pedalboard-crash.log
//
// The Java side (PedalBoardApp) writes the first lines before the native
// library is even loaded; native code appends to the same file. Every
// breadcrumb is written + fsync'ed immediately, so the last line in the
// file is how far startup got. A signal handler records SIGSEGV/SIGABRT/
// SIGBUS/SIGILL/SIGFPE/SIGTRAP with fault address and backtrace PCs.
//
// No-op off Android.

namespace pedal
{

/** Resolve the log path (external files dir), open it, write a session
    header and install the signal handlers. Call first thing in
    JUCEApplication::initialise(). Safe to call more than once. */
void installCrashLog (const char* appTag);

/** Append one timestamped line to the log file (and logcat). printf-style. */
void crashBreadcrumb (const char* format, ...);

} // namespace pedal
