#include <memory>

#include <juce_gui_basics/juce_gui_basics.h>

#include "Audio/AudioEngine.h"
#include "Common/PedalConfig.h"
#include "Common/CrashLog.h"
#include "Common/PedalLog.h"
#include "UI/DarkLookAndFeel.h"
#include "UI/MainComponent.h"

/*==============================================================================
  Application bootstrap.

  Ownership here is not a style choice, it is the only order that does not crash:

    * JUCEApplication owns the AudioEngine and the window.
    * shutdown() deletes the window first. ~ResizableWindow deletes its content,
      and MainComponent's destructor writes the settings file and stops touching
      the engine - so the engine has to still be alive at that moment.
    * The engine is released second, and its destructor calls shutdown(), which
      removes the audio callbacks and closes both devices.

  Making the engine a member of the window instead would invert that: a window's
  own members are destroyed before its base class destructor runs, so the content
  component would be deleted after the engine it references.

  JUCEApplication itself moved modules in JUCE 8: it is declared in
  juce_gui_basics/application/juce_Application.h, not in juce_gui_extra. That is
  why this file includes only juce_gui_basics.
==============================================================================*/
namespace pedal
{

class PedalBoardWindow : public juce::DocumentWindow
{
public:
    explicit PedalBoardWindow (AudioEngine& engineToUse)
        : juce::DocumentWindow ("PedalBoard",
                                 DarkLookAndFeel::windowBackground,
                                 juce::DocumentWindow::minimiseButton
                               | juce::DocumentWindow::maximiseButton
                               | juce::DocumentWindow::closeButton,
                                 true),   // added to the desktop here: see below
          engine (engineToUse)
    {
        setLookAndFeel (&DarkLookAndFeel::instance());

        // A native title bar: the window frame is not where any of this app's
        // value is, and asking JUCE to draw it would mean reimplementing snap,
        // shadow and DPI behaviour that already works.
       #if JUCE_ANDROID
        setUsingNativeTitleBar (false);
       #else
        setUsingNativeTitleBar (true);
       #endif

        setContentOwned (new MainComponent (engine), true);

        // After the content: MainComponent installs the saved language in its
        // constructor, so this is the first point where tr() is the user's table.
        setName (tr ("PedalBoard - guitar chain, monitor and virtual cable output"));

        /*  Fitted to the display instead of a fixed 1240x880.

            The native frame is not part of the bounds JUCE is handed: the peer
            puts the *client area* at these coordinates, so Windows draws the
            caption above them. Measured on the first machine this ran on
            (1366x768, _toolchain_test\window_probe.ps1): a client of 1240x768 at
            y=0 produced a window rect whose top was y=-31, which left the
            caption - and with it the close button - off the screen and the
            window impossible to move or dismiss.

            The margins are logical pixels, which JUCE keeps roughly
            scale-independent, so they do not need recomputing per DPI. */
        auto requestedWidth  = 1240;
        auto requestedHeight = 880;
        auto requestedX      = -1;
        auto requestedY      = -1;

        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto usable    = display->userBounds.toNearestInt();
            const auto topMargin = 48;   // measured caption: 31
            const auto edgeMargin = 8;   // measured invisible resize border

            requestedWidth  = juce::jmax (minWindowWidth, juce::jmin (requestedWidth,  usable.getWidth()  - 2 * edgeMargin));
            requestedHeight = juce::jmax (minWindowHeight, juce::jmin (requestedHeight, usable.getHeight() - topMargin - edgeMargin));
            requestedX      = usable.getX() + (usable.getWidth() - requestedWidth)  / 2;
            requestedY      = usable.getY() + topMargin;
        }

       #if JUCE_ANDROID
        // Full-screen landscape surface; the manifest locks the orientation.
        setResizable (false, false);
        if (auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            setBounds (display->logicalBounds.toNearestInt());
        else
            setSize (minWindowWidth, minWindowHeight);
       #else
        setResizable (true, false);
        setResizeLimits (minWindowWidth, minWindowHeight, 2400, 2000);
       #endif

       #if ! JUCE_ANDROID
        if (requestedX >= 0 && requestedY >= 0)
            setBounds (requestedX, requestedY, requestedWidth, requestedHeight);
        else
            centreWithSize (requestedWidth, requestedHeight);   // no display reported
       #endif

        setVisible (true);
    }

    /** Explicit, so the order is stated rather than implied: the content is
        deleted here, while the engine it references is still alive, instead of
        from ~ResizableWindow after this class has already been torn down. */
    ~PedalBoardWindow() override { setContentOwned (nullptr, false); }

    void closeButtonPressed() override
    {
        juce::JUCEApplicationBase::getInstance()->systemRequestedQuit();
    }

private:
    AudioEngine& engine;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalBoardWindow)
};

//==============================================================================
class PedalBoardApplication : public juce::JUCEApplication
{
public:
    PedalBoardApplication() = default;
    ~PedalBoardApplication() override = default;

    const juce::String getApplicationName() override    { return "PedalBoard"; }
    const juce::String getApplicationVersion() override { return "1.1.0"; }

    /** One instance per machine: two processes opening the same guitar input and
        the same CABLE Input stream would fight over both. */
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String&) override
    {
       #if JUCE_ANDROID
        pedal::installCrashLog ("PedalBoard");
       #endif
        PEDAL_LOG ("initialise() entered");
        // Installed before anything is built, so every widget - including the
        // custom ones that read the palette statically - starts dark.
        juce::LookAndFeel::setDefaultLookAndFeel (&DarkLookAndFeel::instance());

       #if JUCE_ANDROID
        // RECORD_AUDIO should be granted before Oboe opens an input stream,
        // but startup must not depend on the permission callback: on some
        // ROMs (HarmonyOS 4.2 reported) the dialog never appears and the
        // callback never fires, which left a black screen that looked like
        // a crash. Build the UI from whichever comes first -- the callback
        // or a 2s fallback timer -- and reopen audio if permission arrives
        // after the UI is already up.
        auto startOnce = [this] (const char* why)
        {
            if (androidStarted)
                return;
            androidStarted = true;
            PEDAL_LOG ("building engine+window (%s)", why);
            try
            {
                engine = std::make_unique<AudioEngine>();
                PEDAL_LOG ("AudioEngine constructed");
                window = std::make_unique<PedalBoardWindow> (*engine);
                PEDAL_LOG ("window constructed, startup complete");
            }
            catch (const std::exception& e)
            {
                PEDAL_LOGE ("startup exception: %s", e.what());
            }
            catch (...)
            {
                PEDAL_LOGE ("startup exception: unknown");
            }
        };

        PEDAL_LOG ("checking RECORD_AUDIO permission");
        if (juce::RuntimePermissions::isGranted (juce::RuntimePermissions::recordAudio))
        {
            startOnce ("permission already granted");
        }
        else
        {
            PEDAL_LOG ("requesting RECORD_AUDIO permission");
            juce::RuntimePermissions::request (
                juce::RuntimePermissions::recordAudio,
                [this, startOnce] (bool granted)
                {
                    PEDAL_LOG ("RECORD_AUDIO callback: granted=%d started=%d",
                               (int) granted, (int) androidStarted);
                    if (androidStarted)
                    {
                        if (granted && engine != nullptr)
                            engine->restartAndroidAudio();
                    }
                    else
                    {
                        startOnce ("permission callback");
                    }
                });
            juce::MessageManager::callAsync ([this, startOnce]
            {
                juce::Timer::callAfterDelay (2000, [startOnce]
                {
                    startOnce ("fallback timer, permission callback never fired");
                });
            });
        }
       #else
        engine = std::make_unique<AudioEngine>();
        window = std::make_unique<PedalBoardWindow> (*engine);
       #endif
    }

    void shutdown() override
    {
        window.reset();     // deletes MainComponent, which saves its settings
        engine.reset();     // then closes the devices on a still-valid engine

        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    void systemRequestedQuit() override
    {
        // No confirmation: the settings file is written continuously, so there is
        // nothing to lose by going straight away.
        quit();
    }

    void anotherInstanceStarted (const juce::String&) override {}

private:
    std::unique_ptr<PedalBoardWindow> window;
    std::unique_ptr<AudioEngine> engine;
    bool androidStarted = false;
};

} // namespace pedal

// Generates the Windows boilerplate that launches the app above.
START_JUCE_APPLICATION (pedal::PedalBoardApplication)
