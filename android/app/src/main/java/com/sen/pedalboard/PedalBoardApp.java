package com.sen.pedalboard;

import android.app.Application;
import android.os.Build;
import android.util.Log;

import com.rmsl.juce.Java;

import java.io.File;
import java.io.FileOutputStream;
import java.io.PrintWriter;
import java.io.StringWriter;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

/**
 * Application class replacing JUCE's JuceApp so the very first startup
 * steps land in a file the user can retrieve without adb:
 *
 *   Android/data/<package>/files/pedalboard-crash.log
 *
 * Breadcrumbs are written before Java.initialiseJUCE() triggers
 * System.loadLibrary("juce_jni"), so even a native-library load failure
 * leaves a trace. Native code (CrashLog.cpp) appends to the same file.
 */
public class PedalBoardApp extends Application
{
    private static final String TAG = "PedalBoard";
    private static File logFile;

    /** Absolute path of the crash log, for native-side cross-checks. */
    public static String crashLogPath = "";

    static synchronized void breadcrumb(String message)
    {
        Log.i(TAG, message);
        if (logFile == null)
            return;
        try
        {
            String stamp = new SimpleDateFormat("HH:mm:ss.SSS", Locale.US)
                    .format(new Date());
            FileOutputStream out = new FileOutputStream(logFile, true);
            out.write(("[" + stamp + "] " + message + "\n").getBytes("UTF-8"));
            out.flush();
            out.getFD().sync();
            out.close();
        }
        catch (Throwable ignored)
        {
        }
    }

    @Override
    public void onCreate()
    {
        // Set up the log before anything JUCE/native is touched.
        try
        {
            File dir = getExternalFilesDir(null);
            if (dir == null)
                dir = getFilesDir();
            if (dir != null)
            {
                //noinspection ResultOfMethodCallIgnored
                dir.mkdirs();
                logFile = new File(dir, "pedalboard-crash.log");
                if (logFile.length() > 256 * 1024)
                {
                    File old = new File(dir, "pedalboard-crash.log.old");
                    //noinspection ResultOfMethodCallIgnored
                    old.delete();
                    //noinspection ResultOfMethodCallIgnored
                    logFile.renameTo(old);
                }
                crashLogPath = logFile.getAbsolutePath();
            }
        }
        catch (Throwable ignored)
        {
        }

        breadcrumb("==== session start: " + getPackageName()
                + " device=" + Build.MANUFACTURER + " " + Build.MODEL
                + " android=" + Build.VERSION.RELEASE
                + " sdk=" + Build.VERSION.SDK_INT
                + " fingerprint=" + Build.FINGERPRINT);
        breadcrumb("java: Application.onCreate entered, log=" + crashLogPath);

        final Thread.UncaughtExceptionHandler previous =
                Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((thread, error) ->
        {
            try
            {
                StringWriter sw = new StringWriter();
                error.printStackTrace(new PrintWriter(sw));
                breadcrumb("*** JAVA UNCAUGHT EXCEPTION on thread "
                        + thread.getName() + ":\n" + sw);
            }
            catch (Throwable ignored)
            {
            }
            if (previous != null)
                previous.uncaughtException(thread, error);
            else
            {
                android.os.Process.killProcess(android.os.Process.myPid());
                System.exit(10);
            }
        });

        super.onCreate();
        breadcrumb("java: super.onCreate done, calling Java.initialiseJUCE (loads libjuce_jni.so)");
        try
        {
            Java.initialiseJUCE(this);
        }
        catch (Throwable error)
        {
            StringWriter sw = new StringWriter();
            error.printStackTrace(new PrintWriter(sw));
            breadcrumb("*** initialiseJUCE threw:\n" + sw);
            throw error;
        }
        breadcrumb("java: initialiseJUCE returned OK");
    }
}
