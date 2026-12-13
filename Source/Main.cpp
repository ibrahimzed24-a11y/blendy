#include <juce_gui_extra/juce_gui_extra.h>

#include "MainComponent.h"
#include "UI/BlendyLookAndFeel.h"
#include "UI/Tokens.h"

namespace blendy
{

namespace
{

struct LaunchOptions
{
    juce::StringArray files;
    juce::File libraryFolder;
    juce::File captureFile;
    int captureWidth = 0;
    int captureHeight = 0;
    juce::String captureTab;
};

LaunchOptions parseCommandLine (const juce::String& commandLine)
{
    LaunchOptions options;
    const auto tokens = juce::StringArray::fromTokens (commandLine, true);

    for (int i = 0; i < tokens.size(); ++i)
    {
        const auto token = tokens[i];

        if (token == "--capture" && i + 1 < tokens.size())
        {
            options.captureFile = juce::File::getCurrentWorkingDirectory()
                                      .getChildFile (tokens[++i].unquoted());
        }
        else if (token == "--size" && i + 1 < tokens.size())
        {
            const auto size = tokens[++i];
            options.captureWidth = size.upToFirstOccurrenceOf ("x", false, false).getIntValue();
            options.captureHeight = size.fromFirstOccurrenceOf ("x", false, false).getIntValue();
        }
        else if (token == "--tab" && i + 1 < tokens.size())
        {
            options.captureTab = tokens[++i];
        }
        else if (token == "--library" && i + 1 < tokens.size())
        {
            options.libraryFolder = juce::File::getCurrentWorkingDirectory()
                                        .getChildFile (tokens[++i].unquoted());
        }
        else if (! token.startsWith ("-"))
        {
            options.files.add (token.unquoted());
        }
    }

    return options;
}

} // namespace

class BlendyApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Blendy"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& commandLine) override
    {
        options = parseCommandLine (commandLine);

        lookAndFeel = std::make_unique<BlendyLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());

        if (options.captureFile != juce::File())
        {
            // A window is clamped to the display, so a capture never goes through
            // one: the faceplate is laid out at the exact design size offscreen and
            // snapshotted, which is the only way to get a true 1440x900 on a
            // 1024x768 runner.
            captureComponent = std::make_unique<MainComponent>();
            captureComponent->setSize (options.captureWidth > 0 ? options.captureWidth : 1440,
                                       options.captureHeight > 0 ? options.captureHeight : 900);
            if (options.libraryFolder.isDirectory())
                captureComponent->importFolder (options.libraryFolder);

            captureComponent->loadFilesIntoDecks (options.files);
            capture = std::make_unique<CaptureRunner> (*this, *captureComponent, options.captureFile,
                                                       options.captureTab);
        }
        else
        {
            mainWindow = std::make_unique<MainWindow> (getApplicationName(), options);
        }
    }

    void shutdown() override
    {
        capture = nullptr;
        captureComponent = nullptr;
        mainWindow = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel = nullptr;
    }

    void systemRequestedQuit() override { quit(); }

    /** Waits for both decks, snapshots the window, writes a PNG, then quits. */
    class CaptureRunner final : private juce::Timer
    {
    public:
        CaptureRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, juce::File fileToWrite,
                       juce::String tabToUse)
            : owner (ownerToUse), component (componentToUse), file (std::move (fileToWrite)),
              tab (std::move (tabToUse))
        {
            startTimer (200);
        }

    private:
        void timerCallback() override
        {
            ++attempts;

            if (! component.isReadyForCapture())
            {
                if (attempts < 300)          // 60 s
                    return;

                std::printf ("warning: decks were not ready after 60 s; capturing anyway\n");
            }

            if (! staged)
            {
                // One extra tick, so the seeks have been rendered before the shot.
                if (tab == "library")
                {
                    component.stageLibraryForCapture();
                }
                else
                {
                    component.stageForCapture();
                    component.stageQueueForCapture();
                }

                staged = true;
                return;
            }

            // A queue capture is only worth taking while the rack is actually
            // running and far enough in to show a real mix, so the shot waits for
            // the transition. The wait covers a slow load plus the run-up to the
            // mix-out point, which can be most of a track away.
            if (staged && tab != "library" && ! component.isCapturingTransition() && attempts < 300)
                return;

            std::printf ("state: %s after %d checks\n", component.captureState().toRawUTF8(), attempts);

            const auto image = component.createComponentSnapshot (component.getLocalBounds(), true);

            file.deleteFile();
            if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (image, *stream);
                std::printf ("captured %s %dx%d\n", file.getFullPathName().toRawUTF8(),
                             image.getWidth(), image.getHeight());
            }

            stopTimer();
            owner.quit();
        }

        BlendyApplication& owner;
        juce::String tab;
        MainComponent& component;
        juce::File file;
        int attempts = 0;
        bool staged = false;
    };

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, const LaunchOptions& launch)
            : DocumentWindow (name, tokens::colour::surfaceBase, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);

            auto* component = new MainComponent();
            setContentOwned (component, true);
            setResizable (true, false);
            setResizeLimits (tokens::metrics::windowMinWidth, tokens::metrics::windowMinHeight, 4096, 2400);

            const bool capturing = launch.captureFile != juce::File();
            const int width = capturing && launch.captureWidth > 0 ? launch.captureWidth : 1440;
            const int height = capturing && launch.captureHeight > 0 ? launch.captureHeight : 900;

            // A capture has to show the whole faceplate even when the display is
            // smaller than the design size, so the window is placed and sized
            // explicitly rather than centred into whatever the screen allows.
            setTopLeftPosition (0, 0);
            setBounds (0, 0, width, height);
            setVisible (true);

            if (! launch.files.isEmpty())
                component->loadFilesIntoDecks (launch.files);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

private:
    LaunchOptions options;
    std::unique_ptr<BlendyLookAndFeel> lookAndFeel;
    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<MainComponent> captureComponent;
    std::unique_ptr<CaptureRunner> capture;
};

} // namespace blendy

START_JUCE_APPLICATION (blendy::BlendyApplication)
