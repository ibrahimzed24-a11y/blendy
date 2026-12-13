#include <juce_gui_extra/juce_gui_extra.h>

#include "MainComponent.h"
#include "UI/BlendyLookAndFeel.h"
#include "UI/Tokens.h"

namespace blendy
{

class BlendyApplication final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "Blendy"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const juce::String& commandLine) override
    {
        juce::StringArray files;
        for (const auto& token : juce::StringArray::fromTokens (commandLine, true))
            if (! token.startsWith ("-"))
                files.add (token.unquoted());

        lookAndFeel = std::make_unique<BlendyLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());

        mainWindow = std::make_unique<MainWindow> (getApplicationName(), files);
    }

    void shutdown() override
    {
        mainWindow = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel = nullptr;
    }

    void systemRequestedQuit() override { quit(); }

    class MainWindow final : public juce::DocumentWindow
    {
    public:
        MainWindow (const juce::String& name, const juce::StringArray& files)
            : DocumentWindow (name,
                              tokens::colour::surfaceBase,
                              DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            auto* component = new MainComponent();
            setContentOwned (component, true);
            setResizable (true, false);
            setResizeLimits (tokens::metrics::windowMinWidth, tokens::metrics::windowMinHeight, 4096, 2400);
            centreWithSize (1440, 900);
            setVisible (true);

            if (! files.isEmpty())
                component->loadFilesIntoDecks (files);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

private:
    std::unique_ptr<BlendyLookAndFeel> lookAndFeel;
    std::unique_ptr<MainWindow> mainWindow;
};

} // namespace blendy

START_JUCE_APPLICATION (blendy::BlendyApplication)
