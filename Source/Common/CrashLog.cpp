#include "Common/CrashLog.h"

#if defined (__ANDROID__) || defined (JUCE_ANDROID)

#ifndef JUCE_CORE_INCLUDE_JNI_HELPERS
 #define JUCE_CORE_INCLUDE_JNI_HELPERS 1
#endif
#include <juce_core/juce_core.h>

#include <android/log.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <unwind.h>

namespace pedal
{
namespace
{

constexpr const char* logFileName = "pedalboard-crash.log";

// Written once by installCrashLog() before handlers are armed; read from
// the signal handler, so keep them plain POD.
char logPath[1024] = {};
int logFd = -1;
bool installed = false;

void writeRaw (const char* text, size_t length)
{
    if (logFd >= 0)
    {
        const ssize_t ignored = ::write (logFd, text, length);
        (void) ignored;
        ::fsync (logFd);
    }
}

void writeLine (const char* text)
{
    writeRaw (text, strlen (text));
    writeRaw ("\n", 1);
}

// Async-signal-safe hex/decimal formatting (no snprintf in the handler:
// glibc/bionic snprintf is usually safe in practice, but keep it simple
// and dependency-free anyway).
char* appendStr (char* out, const char* s)
{
    while (*s != '\0')
        *out++ = *s++;
    return out;
}

char* appendHex (char* out, unsigned long long value)
{
    *out++ = '0';
    *out++ = 'x';
    bool started = false;
    for (int shift = 60; shift >= 0; shift -= 4)
    {
        const int digit = (int) ((value >> shift) & 0xf);
        if (digit != 0 || started || shift == 0)
        {
            *out++ = (char) (digit < 10 ? '0' + digit : 'a' + digit - 10);
            started = true;
        }
    }
    return out;
}

char* appendDec (char* out, long long value)
{
    if (value < 0)
    {
        *out++ = '-';
        value = -value;
    }
    char tmp[24];
    int n = 0;
    do
    {
        tmp[n++] = (char) ('0' + (value % 10));
        value /= 10;
    } while (value != 0);
    while (n > 0)
        *out++ = tmp[--n];
    return out;
}

struct BacktraceState
{
    void** frames;
    int count;
    int capacity;
};

_Unwind_Reason_Code collectFrame (struct _Unwind_Context* context, void* arg)
{
    auto* state = static_cast<BacktraceState*> (arg);
    const auto pc = _Unwind_GetIP (context);
    if (pc != 0 && state->count < state->capacity)
        state->frames[state->count++] = reinterpret_cast<void*> (pc);
    return state->count >= state->capacity ? _URC_END_OF_STACK : _URC_NO_REASON;
}

const char* signalName (int sig)
{
    switch (sig)
    {
        case SIGSEGV: return "SIGSEGV";
        case SIGABRT: return "SIGABRT";
        case SIGBUS:  return "SIGBUS";
        case SIGILL:  return "SIGILL";
        case SIGFPE:  return "SIGFPE";
        case SIGTRAP: return "SIGTRAP";
        default:      return "SIG?";
    }
}

void crashSignalHandler (int sig, siginfo_t* info, void* /*ucontext*/)
{
    char buffer[4096];
    char* out = buffer;
    out = appendStr (out, "\n*** NATIVE CRASH ");
    out = appendStr (out, signalName (sig));
    out = appendStr (out, " (");
    out = appendDec (out, sig);
    out = appendStr (out, ") code=");
    out = appendDec (out, info != nullptr ? info->si_code : 0);
    out = appendStr (out, " fault_addr=");
    out = appendHex (out, (unsigned long long) (uintptr_t) (info != nullptr ? info->si_addr : nullptr));
    out = appendStr (out, " pid=");
    out = appendDec (out, (long long) ::getpid());
    out = appendStr (out, " tid=");
    out = appendDec (out, (long long) ::gettid());
    out = appendStr (out, "\nbacktrace PCs:\n");
    writeRaw (buffer, (size_t) (out - buffer));

    void* frames[64];
    BacktraceState state { frames, 0, 64 };
    _Unwind_Backtrace (collectFrame, &state);

    for (int i = 0; i < state.count; ++i)
    {
        char line[96];
        char* p = line;
        p = appendStr (p, "  #");
        p = appendDec (p, i);
        p = appendStr (p, " pc ");
        p = appendHex (p, (unsigned long long) (uintptr_t) frames[i]);
        p = appendStr (p, "\n");
        writeRaw (line, (size_t) (p - line));
    }

    writeLine ("*** end of crash report");

    // Re-raise with the default handler so the system crash dialog /
    // tombstone still happens exactly as without us.
    struct sigaction action {};
    action.sa_handler = SIG_DFL;
    sigemptyset (&action.sa_mask);
    sigaction (sig, &action, nullptr);
    ::raise (sig);
    _exit (128 + sig);
}

// Resolve getExternalFilesDir(null) + logFileName through JNI. Returns
// false (leaving logPath empty) if anything in the chain is missing.
bool resolveExternalLogPath()
{
    auto* env = juce::getEnv();
    if (env == nullptr)
        return false;

    auto context = juce::getAppContext();
    if (context.get() == nullptr)
        return false;

    jclass contextClass = env->GetObjectClass (context.get());
    if (contextClass == nullptr)
        return false;

    jmethodID getExternalFilesDir = env->GetMethodID (
        contextClass, "getExternalFilesDir", "(Ljava/lang/String;)Ljava/io/File;");
    if (getExternalFilesDir == nullptr)
    {
        env->ExceptionClear();
        return false;
    }

    jobject dir = env->CallObjectMethod (context.get(), getExternalFilesDir, nullptr);
    if (dir == nullptr || env->ExceptionCheck())
    {
        env->ExceptionClear();
        return false;
    }

    jclass fileClass = env->GetObjectClass (dir);
    jmethodID getAbsolutePath = env->GetMethodID (
        fileClass, "getAbsolutePath", "()Ljava/lang/String;");
    if (getAbsolutePath == nullptr)
    {
        env->ExceptionClear();
        return false;
    }

    auto pathString = (jstring) env->CallObjectMethod (dir, getAbsolutePath);
    if (pathString == nullptr || env->ExceptionCheck())
    {
        env->ExceptionClear();
        return false;
    }

    const char* utf = env->GetStringUTFChars (pathString, nullptr);
    if (utf == nullptr)
        return false;

    snprintf (logPath, sizeof (logPath), "%s/%s", utf, logFileName);
    env->ReleaseStringUTFChars (pathString, utf);
    return true;
}

} // namespace

void installCrashLog (const char* appTag)
{
    if (installed)
        return;
    installed = true;

    if (! resolveExternalLogPath())
    {
        // Fallback: standard primary-storage location. The Java side
        // writes to getExternalFilesDir(), which is this path on
        // virtually every device (incl. HarmonyOS).
        auto* env = juce::getEnv();
        juce::String packageName = "com.sen.pedalboard";
        if (env != nullptr)
        {
            auto context = juce::getAppContext();
            if (context.get() != nullptr)
            {
                jclass contextClass = env->GetObjectClass (context.get());
                jmethodID getPackageName = contextClass != nullptr
                    ? env->GetMethodID (contextClass, "getPackageName", "()Ljava/lang/String;")
                    : nullptr;
                if (getPackageName != nullptr)
                {
                    auto name = (jstring) env->CallObjectMethod (context.get(), getPackageName);
                    if (name != nullptr && ! env->ExceptionCheck())
                    {
                        const char* utf = env->GetStringUTFChars (name, nullptr);
                        if (utf != nullptr)
                        {
                            packageName = juce::String::fromUTF8 (utf);
                            env->ReleaseStringUTFChars (name, utf);
                        }
                    }
                    else
                    {
                        env->ExceptionClear();
                    }
                }
            }
        }
        snprintf (logPath, sizeof (logPath),
                  "/storage/emulated/0/Android/data/%s/files/%s",
                  packageName.toRawUTF8(), logFileName);
    }

    logFd = ::open (logPath, O_WRONLY | O_CREAT | O_APPEND, 0644);

    struct sigaction action {};
    action.sa_sigaction = crashSignalHandler;
    action.sa_flags = SA_SIGINFO;
    sigemptyset (&action.sa_mask);
    for (int sig : { SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE, SIGTRAP })
        sigaction (sig, &action, nullptr);

    crashBreadcrumb ("native: crash log installed (%s), path=%s fd=%d",
                     appTag != nullptr ? appTag : "?", logPath, logFd);
}

void crashBreadcrumb (const char* format, ...)
{
    char message[1024];
    va_list args;
    va_start (args, format);
    vsnprintf (message, sizeof (message), format, args);
    va_end (args);

    __android_log_print (ANDROID_LOG_INFO, "PedalBoard", "%s", message);

    if (logFd < 0)
        return;

    struct timespec ts {};
    clock_gettime (CLOCK_REALTIME, &ts);
    struct tm tmv {};
    localtime_r (&ts.tv_sec, &tmv);

    char line[1280];
    snprintf (line, sizeof (line), "[%02d:%02d:%02d.%03ld] %s\n",
              tmv.tm_hour, tmv.tm_min, tmv.tm_sec, ts.tv_nsec / 1000000L, message);
    writeRaw (line, strlen (line));
}

} // namespace pedal

#else

namespace pedal
{
void installCrashLog (const char*) {}
void crashBreadcrumb (const char*, ...) {}
} // namespace pedal

#endif
