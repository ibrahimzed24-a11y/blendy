#include <juce_gui_extra/juce_gui_extra.h>

#include <functional>
#include <memory>

#include "Diagnostics/TrailLog.h"
#include "MainComponent.h"
#include "UI/BlendyLookAndFeel.h"
#include "UI/KeyReadout.h"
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
    bool menuCapture = false;
    juce::File keyCaptureFile;
    int captureWidth = 0;
    int captureHeight = 0;
    juce::String captureTab;
    int soakMinutes = 0;
    int proofSeconds = 0;
    int cueProofSeconds = 0;
    double resizeProofSeconds = 0.0;   // resize the faceplate while it plays, time the stalls
    int modeProofSeconds = 0;
    int deviceProofSeconds = 0;
    int loadTapSeconds = 0;   // LOAD and TAP TEMPO, each through its own control
    int noDeviceProofSeconds = 0;   // PLAY with no output device open
    int cuePadProofSeconds = 0;     // the eight cue pads, one press each way
    int liveProofSeconds = 0;       // IDLE, ARMED, RUNNING and TAIL stills
    bool jogProof = false;          // the jog wheel and the platter touch
    int gridProofPhase = 0;         // 1 = nudge the grid and keep it, 2 = read it back
    int modeCase = -1;   // one case on its own, in its own recording
    int deckCase = -1;   // one deck control on its own, in its own recording
    bool midiCheck = false;   // print the MIDI map and quit
    bool loadRace = false;    // two loads into one deck, the second during the first
    bool deviceChangeProof = false;   // the output device is taken away mid-session
    bool jogBendProof = false;        // the jog ring bends the tempo and gives it back
    juce::String restartPhase;        // "write" then "read", in two processes
    juce::String analysingFile;       // a long fixture, to watch the analysing state
    juce::String cueShotFile;         // a fixture, to measure the cue marks in pixels
    bool exportProof = false;         // RECORD, stop, SHOW: does it name the right folder
    int recordProofSeconds = 0;       // RECORD the mix, then play it back from the library
    bool midiFeedbackProof = false;   // a controller message in, the matching light out
    bool layoutProof = false;         // every control a DJ can press has a box on screen
    bool deviceMatchProof = false;    // which output a controller's own interface is
};

LaunchOptions parseCommandLine (const juce::String& commandLine)
{
    LaunchOptions options;
    const auto tokens = juce::StringArray::fromTokens (commandLine, true);

    for (int i = 0; i < tokens.size(); ++i)
    {
        const auto token = tokens[i];

        if (token == "--keycapture" && i + 1 < tokens.size())
        {
            options.keyCaptureFile = juce::File::getCurrentWorkingDirectory()
                                        .getChildFile (tokens[++i].unquoted());
        }
        else if (token == "--menucapture")
        {
            options.menuCapture = true;
        }
        else if (token == "--capture" && i + 1 < tokens.size())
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
        else if (token == "--soak" && i + 1 < tokens.size())
        {
            options.soakMinutes = tokens[++i].getIntValue();
        }
        else if (token == "--midicheck")
        {
            options.midiCheck = true;
        }
        else if (token == "--proof" && i + 1 < tokens.size())
        {
            options.proofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--cueproof" && i + 1 < tokens.size())
        {
            options.cueProofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--deckcase" && i + 1 < tokens.size())
        {
            options.deckCase = tokens[++i].getIntValue();
        }
        else if (token == "--modecase" && i + 1 < tokens.size())
        {
            options.modeCase = tokens[++i].getIntValue();
        }
        else if (token == "--gridproof" && i + 1 < tokens.size())
        {
            options.gridProofPhase = tokens[++i].getIntValue();
        }
        else if (token == "--jogproof")
        {
            options.jogProof = true;
        }
        else if (token == "--loadrace")
        {
            options.loadRace = true;
        }
        else if (token == "--devicechange")
        {
            options.deviceChangeProof = true;
        }
        else if (token == "--jogbend")
        {
            options.jogBendProof = true;
        }
        else if (token == "--export")
        {
            options.exportProof = true;
        }
        else if (token == "--midifeedbackproof")
        {
            options.midiFeedbackProof = true;
        }
        else if (token == "--recordproof" && i + 1 < tokens.size())
        {
            options.recordProofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--resizeproof" && i + 1 < tokens.size())
        {
            options.resizeProofSeconds = juce::String (tokens[++i]).getDoubleValue();
        }
        else if (token == "--cueshot" && i + 1 < tokens.size())
        {
            options.cueShotFile = tokens[++i];
        }
        else if (token == "--analysingproof" && i + 1 < tokens.size())
        {
            options.analysingFile = tokens[++i];
        }
        else if (token == "--restart" && i + 1 < tokens.size())
        {
            options.restartPhase = tokens[++i];
        }
        else if (token == "--liveproof" && i + 1 < tokens.size())
        {
            options.liveProofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--cuepadsproof" && i + 1 < tokens.size())
        {
            options.cuePadProofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--nodeviceproof" && i + 1 < tokens.size())
        {
            options.noDeviceProofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--loadtap" && i + 1 < tokens.size())
        {
            options.loadTapSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--deviceproof" && i + 1 < tokens.size())
        {
            options.deviceProofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--modeproof" && i + 1 < tokens.size())
        {
            options.modeProofSeconds = tokens[++i].getIntValue();
        }
        else if (token == "--tab" && i + 1 < tokens.size())
        {
            options.captureTab = tokens[++i];
        }
        else if (token == "--layoutproof")
        {
            options.layoutProof = true;
        }
        else if (token == "--devicematch")
        {
            options.deviceMatchProof = true;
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
    const juce::String getApplicationVersion() override { return "0.2.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    BlendyApplication()
    {
        // The first mark on the record: a run that dies before this line dies inside
        // JUCE's own startup, and a run that dies after it does not. Printed as well as
        // logged, because the trail cannot be opened until the app data folder exists.
        std::printf ("BLENDY START\n");
        std::fflush (stdout);
    }

    void initialise (const juce::String& commandLine) override
    {
        std::printf ("BLENDY INITIALISE\n");
        std::fflush (stdout);

        // Before anything else: from here on, an exit that would otherwise be
        // silent writes its own last line and a backtrace to the trail.
        trail::installCrashHandlers();

        trail::write ("START  Blendy " + getApplicationVersion() + "  " + juce::SystemStats::getOperatingSystemName()
                      + "  " + juce::SystemStats::getDeviceDescription());

        std::printf ("BLENDY TRAIL OPEN\n");
        std::fflush (stdout);

        options = parseCommandLine (commandLine);

        std::printf ("BLENDY OPTIONS PARSED\n");
        std::fflush (stdout);

        lookAndFeel = std::make_unique<BlendyLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());

        if (options.loadRace)
        {
            // The one case that used to delete a running thread and let the older
            // track land on the newer one: two loads into the same deck with no gap.
            captureComponent = std::make_unique<MainComponent>();
            captureComponent->setSize (1280, 800);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);

            if (options.files.size() >= 2)
                captureComponent->proofStartLoadRace (juce::File (options.files[0]),
                                                      juce::File (options.files[1]));

            int waited = 0;

            while (options.files.size() >= 2 && ! captureComponent->proofLoadRaceDone() && waited < 60000)
            {
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                waited += 100;
            }

            std::printf ("%s\n", captureComponent->proofLoadRaceState().toRawUTF8());
            std::fflush (stdout);
            quit();
            return;
        }

        if (options.midiCheck)
        {
            // The controller map is checked without a window and without hardware:
            // a fixed list of DDJ-REV1 messages goes through the map the app holds.
            captureComponent = std::make_unique<MainComponent>();
            captureComponent->setSize (1280, 800);
            // Learn is driven once here, not on every state line: it arms the button,
            // learns an unmapped control and moves it.
            // The device needs a moment of real message loop before it renders, and the
            // learn proof's click goes through the same queue.
            juce::MessageManager::getInstance()->runDispatchLoopUntil (400);
            captureComponent->runMidiLearnProof();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            std::printf ("%s\n", captureComponent->proofState (1).toRawUTF8());
            std::fflush (stdout);
            quit();
            return;
        }

        // The deck header's key label, every key, drawn with the same font and colour
        // the deck uses. The label is the monospaced face at 11 px, and the point of
        // this strip is to see whether a sharp sign survives at that size: on a real
        // library the deck read "GF min 1A" where the key is G sharp minor, Camelot 1A.
        if (options.keyCaptureFile != juce::File())
        {
            struct KeyStrip final : juce::Component
            {
                void paint (juce::Graphics& g) override
                {
                    g.fillAll (tokens::colour::surfaceBase);

                    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F",
                                                     "F#", "G", "G#", "A", "A#", "B" };

                    for (int root = 0; root < 12; ++root)
                    {
                        for (int minor = 0; minor < 2; ++minor)
                        {
                            KeySignature key;
                            key.root = root;
                            key.isMinor = minor == 1;

                            const int row = root * 2 + minor;
                            auto area = juce::Rectangle<int> (0, row * 22, getWidth(), 22).reduced (8, 0);

                            // The deck's own painter, so the strip shows what the deck
                            // draws rather than an approximation of it.
                            keyreadout::paint (g, area.removeFromLeft (getWidth() / 2), key.name(),
                                               key.camelot(), tokens::colour::textSecondary,
                                               tokens::colour::textTertiary);

                            g.setColour (tokens::colour::textTertiary);
                            g.setFont (tokens::type::label());
                            g.drawText (juce::String (names[root]) + (minor == 1 ? " minor" : " major")
                                            + "  wheel " + key.camelot(),
                                        area, juce::Justification::centredRight, false);
                        }
                    }
                }
            };

            KeyStrip strip;
            strip.setSize (440, 24 * 22);

            const auto image = strip.createComponentSnapshot (strip.getLocalBounds(), true);
            options.keyCaptureFile.deleteFile();

            if (auto stream = std::unique_ptr<juce::FileOutputStream> (options.keyCaptureFile.createOutputStream()))
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (image, *stream);
                std::printf ("key strip %s %dx%d\n", options.keyCaptureFile.getFullPathName().toRawUTF8(),
                             image.getWidth(), image.getHeight());
            }

            quit();
            return;
        }

        // Every control a DJ can press has to be on the window, at every size the window
        // allows. The other proofs press these controls directly, so a control the layout
        // gave no box to measures green while nobody can see it: the bar-phase button was
        // off the end of the grid row at every size, and the forward nudge at the smallest,
        // and no measurement said a word about either.
        // A controller with its own interface is the ordinary way a DJ hears anything, and
        // the app played to the laptop while a DDJ-REV1 was on the desk. Which output the
        // app moves to is decided by this matching, so it is held to a table of real names
        // rather than to a device on the runner that does not exist.
        if (options.deviceMatchProof)
        {
            struct Case { const char* controllers; const char* outputs; const char* want; };

            static const Case cases[] =
            {
                { "DDJ-REV1", "MacBook Pro Speakers|Pioneer DDJ-REV1|BlackHole 2ch", "Pioneer DDJ-REV1" },
                { "DDJ-REV1", "MacBook Pro Speakers", "" },
                { "DDJ-REV1 MIDI 1", "DDJ-REV1", "DDJ-REV1" },
                { "|DDJ-REV1", "External Headphones|DDJ-REV1", "DDJ-REV1" },
                { "DDJ-REV1", "DDJ-REV1|DDJ-REV1 (2)", "DDJ-REV1" },
                { "", "MacBook Pro Speakers|Pioneer DDJ-REV1", "" },
                { "Pioneer DDJ-REV1", "DDJ-REV1", "DDJ-REV1" }
            };

            int failed = 0;

            for (const auto& one : cases)
            {
                juce::StringArray controllers;
                controllers.addTokens (one.controllers, "|", {});
                juce::StringArray outputs;
                outputs.addTokens (one.outputs, "|", {});

                const auto got = MainComponent::controllerOutputFor (controllers, outputs);
                const bool pass = got == juce::String (one.want);
                failed += pass ? 0 : 1;

                std::printf ("%s device match: controllers \"%s\" outputs \"%s\" -> \"%s\"%s\n",
                             pass ? "PASS" : "FAIL", one.controllers, one.outputs,
                             got.toRawUTF8(),
                             pass ? "" : (juce::String (" (wanted \"") + one.want + "\")").toRawUTF8());
            }

            std::printf ("%s device match %d case(s), %d wrong\n",
                         failed == 0 ? "PASS" : "FAIL", (int) (sizeof (cases) / sizeof (cases[0])), failed);
            std::fflush (stdout);
            quit();
            return;
        }

        if (options.layoutProof)
        {
            captureComponent = std::make_unique<MainComponent>();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

            int controls = 0;
            int faults = 0;
            juce::StringArray sizesSeen;

            // The faceplate a DJ works on has two tracks on it, and a deck that holds a
            // file draws controls an empty one does not: the loop row, the jump pair, the
            // waveform, the grid row. Given files, the walk runs on that faceplate, so the
            // audit covers the controls that only exist once something is loaded.
            if (! options.files.isEmpty())
            {
                captureComponent->setSize (1440, 900);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
                captureComponent->loadFilesIntoDecks (options.files);

                for (int waited = 0; waited < 200; ++waited)
                {
                    if (captureComponent->deckTrackName (0).isNotEmpty()
                        && (options.files.size() < 2 || captureComponent->deckTrackName (1).isNotEmpty()))
                        break;

                    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                }

                // A few seconds more, because the analysis fills in the grid, the cues and
                // the section labels after the file is in, and those draw controls too.
                juce::MessageManager::getInstance()->runDispatchLoopUntil (1500);

                std::printf ("note layout loaded \"%s\" and \"%s\"\n",
                             captureComponent->deckTrackName (0).toRawUTF8(),
                             captureComponent->deckTrackName (1).toRawUTF8());

                // A walk that was handed files and got an empty deck is a walk of the
                // wrong faceplate, and it would report the empty one as if it were the
                // one a DJ sees.
                if (captureComponent->deckTrackName (0).isEmpty())
                {
                    ++faults;
                    std::printf ("FAIL layout no track loaded into deck A, so this walked an empty deck\n");
                }
            }

            // The window's own limits, and the two design sizes: anything a DJ can drag
            // the window to is a size this has to hold at.
            static const int sizes[][2] = { { 1180, 800 }, { 1280, 800 }, { 1440, 900 }, { 1600, 1000 } };

            auto controlName = [] (juce::Component& component) -> juce::String
            {
                if (component.getName().isNotEmpty())
                    return component.getName();
                if (auto* button = dynamic_cast<juce::TextButton*> (&component))
                    return "button \"" + button->getButtonText() + "\"";
                if (dynamic_cast<juce::Button*> (&component) != nullptr)
                    return "button";
                if (auto* combo = dynamic_cast<juce::ComboBox*> (&component))
                    return "combo \"" + combo->getText() + "\"";
                if (dynamic_cast<juce::Slider*> (&component) != nullptr)
                    return "slider";
                if (dynamic_cast<juce::TextEditor*> (&component) != nullptr)
                    return "field";
                return "box";
            };

            auto isControl = [] (juce::Component& component)
            {
                return dynamic_cast<juce::Button*> (&component) != nullptr
                    || dynamic_cast<juce::Slider*> (&component) != nullptr
                    || dynamic_cast<juce::ComboBox*> (&component) != nullptr
                    || dynamic_cast<juce::TextEditor*> (&component) != nullptr;
            };

            // The faceplate is more than one screen: the library, the queue, the FX
            // panel, the controller list and the display panel each carry controls the
            // default view does not draw, and a control that is dead, clipped or off the
            // window on a screen nobody walks is a fault nobody measures. Each screen is
            // staged the way the captures stage it and walked the same way.
            static const char* stageNames[] = { "default", "library", "queue", "fx", "midi", "display" };
            const int stageCount = 6;

            for (int stageIndex = 0; stageIndex < stageCount; ++stageIndex)
            {
                if (stageIndex == 1)
                    captureComponent->stageLibraryForCapture();
                else if (stageIndex == 2)
                    captureComponent->stageQueueForCapture();
                else if (stageIndex == 3)
                    captureComponent->stageFxForCapture();
                else if (stageIndex == 4)
                    captureComponent->stageMidiForCapture();
                else if (stageIndex == 5)
                    captureComponent->stageDisplayForCapture();

                juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

                for (const auto& size : sizes)
                {
                    captureComponent->setSize (size[0], size[1]);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (120);

                    const auto window = captureComponent->getLocalBounds();
                    const auto where = juce::String (stageNames[stageIndex]) + " "
                                     + juce::String (size[0]) + "x" + juce::String (size[1]);

                    if (stageIndex == 0)
                        sizesSeen.add (juce::String (size[0]) + "x" + juce::String (size[1]));
                    int here = 0;

                    std::function<void (juce::Component&, const juce::String&)> walk =
                        [&] (juce::Component& parent, const juce::String& path)
                        {
                            for (auto* child : parent.getChildren())
                            {
                                if (child == nullptr || ! child->isVisible())
                                    continue;

                                const auto label = path + "/" + controlName (*child);

                                if (isControl (*child))
                                {
                                    ++here;
                                    const auto area = captureComponent->getLocalArea (child, child->getLocalBounds());
                                    const bool hasBox = child->getWidth() > 0 && child->getHeight() > 0;

                                    if (! hasBox || ! window.contains (area))
                                    {
                                        ++faults;
                                        std::printf ("FAIL layout %s %s at %d,%d %dx%d\n", where.toRawUTF8(),
                                                     label.toRawUTF8(), area.getX(), area.getY(),
                                                     area.getWidth(), area.getHeight());
                                    }

                                    // A button whose own word does not fit its box draws as an
                                    // ellipsis, and "BE..." is a control whose name cannot be read:
                                    // the same fault as a control with no box, found three times by
                                    // eye before it was found here.
                                    if (auto* textButton = dynamic_cast<juce::TextButton*> (child))
                                    {
                                        const auto words = textButton->getButtonText();

                                        if (words.isNotEmpty())
                                        {
                                            juce::GlyphArrangement glyphs;
                                            glyphs.addLineOfText (textButton->getLookAndFeel()
                                                                      .getTextButtonFont (*textButton,
                                                                                          (float) textButton->getHeight()),
                                                                  words, 0.0f, 0.0f);
                                            const auto needs = glyphs.getNumGlyphs() > 0
                                                                 ? glyphs.getBoundingBox (0, glyphs.getNumGlyphs(), true)
                                                                       .getWidth()
                                                                 : 0.0f;

                                            // Two pixels of breathing room, not four: the button's
                                            // own border is inside the box it was given, and four
                                            // flagged the looper's OUT at the smallest window, which
                                            // the capture shows drawn whole. The faults this check
                                            // exists for were three and four pixels short, so two
                                            // still catches every one of them.
                                            if (needs > (float) child->getWidth() - 2.0f)
                                            {
                                                ++faults;
                                                std::printf ("FAIL layout %s %s words need %.1f in %d\n",
                                                             where.toRawUTF8(), label.toRawUTF8(),
                                                             needs, child->getWidth());
                                            }
                                        }
                                    }

                                    // A control that is drawn and answers nothing when pressed
                                    // is a dead control: the faceplate offers a button and the
                                    // app ignores it. The proofs press controls directly through
                                    // their own entry points, so a button with no handler of its
                                    // own measures green while a DJ's press does nothing at all.
                                    bool wired = true;

                                    if (auto* button = dynamic_cast<juce::Button*> (child))
                                        wired = button->onClick != nullptr || button->onStateChange != nullptr;
                                    else if (auto* slider = dynamic_cast<juce::Slider*> (child))
                                        wired = slider->onValueChange != nullptr || slider->onDragEnd != nullptr
                                                || slider->onDragStart != nullptr;
                                    else if (auto* combo = dynamic_cast<juce::ComboBox*> (child))
                                        wired = combo->onChange != nullptr;
                                    else if (auto* editor = dynamic_cast<juce::TextEditor*> (child))
                                        wired = editor->onTextChange != nullptr || editor->onReturnKey != nullptr
                                                || editor->onEscapeKey != nullptr || editor->onFocusLost != nullptr;

                                    if (! wired)
                                    {
                                        ++faults;
                                        std::printf ("FAIL layout %s %s does nothing when pressed\n",
                                                     where.toRawUTF8(), label.toRawUTF8());
                                    }

                                    // One list of what is on the faceplate, at the design size,
                                    // so the audit can name every control and say what proves it
                                    // rather than counting them and hoping.
                                    if (size[0] == 1440)
                                        std::printf ("control %s %s%s%s\n", stageNames[stageIndex],
                                                     label.toRawUTF8(),
                                                     wired ? "" : "  DEAD",
                                                     child->isEnabled() ? "" : "  greyed");
                                }

                                // A list scrolled inside its own window is not a control that has
                                // gone missing, so the rows inside a viewport are not walked.
                                if (dynamic_cast<juce::Viewport*> (child) == nullptr)
                                    walk (*child, label);
                            }
                        };

                    walk (*captureComponent, "");
                    controls += here;
                    std::printf ("layout %s %d controls on screen\n", where.toRawUTF8(), here);

                    // The readout is text rather than a button, so the walk above cannot see it:
                    // a box too narrow for its own words reads as a blank space where the bar
                    // and the beat should be, which is how it read at the smallest window.
                    {
                        const auto readouts = captureComponent->proofGridReadoutState();
                        auto lines = juce::StringArray::fromLines (readouts);

                        for (const auto& line : lines)
                        {
                            if (line.isEmpty())
                                continue;

                            if (line.startsWith ("FAIL"))
                                ++faults;

                            std::printf ("%s %s %s\n", line.startsWith ("FAIL") ? "FAIL" : "note",
                                         where.toRawUTF8(), line.toRawUTF8());
                        }
                    }

                    // The settings panel and the BARS row are two controls for one
                    // setting, and a panel that names it in another unit than the row
                    // reads as a different setting. Held against each other here.
                    if (stageIndex == 5)
                    {
                        auto lines = juce::StringArray::fromLines (captureComponent->proofDisplayReadoutState());

                        for (const auto& line : lines)
                        {
                            if (line.isEmpty())
                                continue;

                            if (line.startsWith ("FAIL"))
                                ++faults;

                            std::printf ("%s %s %s\n", line.startsWith ("FAIL") ? "FAIL" : "note",
                                         where.toRawUTF8(), line.toRawUTF8());
                        }
                    }
                }
            }

            std::printf ("%s layout %d controls across %d screens at %s, %d faults\n",
                         faults == 0 ? "PASS" : "FAIL", controls, stageCount,
                         sizesSeen.joinIntoString (" ").toRawUTF8(), faults);
            std::fflush (stdout);
            quit();
            return;
        }

        if (options.captureFile != juce::File() || options.soakMinutes > 0 || options.proofSeconds > 0
            || options.cueProofSeconds > 0 || options.modeProofSeconds > 0
            || options.resizeProofSeconds > 0.0
            || options.deckCase >= 0 || options.modeCase >= 0 || options.deviceProofSeconds > 0
            || options.loadTapSeconds > 0 || options.noDeviceProofSeconds > 0
            || options.cuePadProofSeconds > 0 || options.liveProofSeconds > 0
            || options.jogProof || options.gridProofPhase > 0 || options.deviceChangeProof
            || options.jogBendProof || options.restartPhase.isNotEmpty() || options.exportProof
            || options.analysingFile.isNotEmpty() || options.cueShotFile.isNotEmpty()
            || options.recordProofSeconds > 0 || options.midiFeedbackProof)
        {
            // A window is clamped to the display, so a capture never goes through
            // one: the faceplate is laid out at the exact design size offscreen and
            // snapshotted, which is the only way to get a true 1440x900 on a
            // 1024x768 runner.
            // A capture is a photograph of the app, not a measurement of it: it is taken
            // with the settings a DJ would open, so the picture shows the phrase length and
            // the lane he will actually get.
            MainComponent::proofRun = options.captureFile == juce::File();
            captureComponent = std::make_unique<MainComponent>();
            std::printf ("BLENDY COMPONENT BUILT\n");
            std::fflush (stdout);
            captureComponent->setSize (options.captureWidth > 0 ? options.captureWidth : 1440,
                                       options.captureHeight > 0 ? options.captureHeight : 900);
            // Breadcrumbs: a crash between these lines names the step it died in, which
            // is the only way to read a Windows crash without a debugger.
            std::printf ("BLENDY SIZED %d x %d\n", captureComponent->getWidth(), captureComponent->getHeight());
            std::fflush (stdout);

            if (options.libraryFolder.isDirectory())
                captureComponent->importFolder (options.libraryFolder);

            std::printf ("BLENDY LIBRARY IMPORTED\n");
            std::fflush (stdout);

            captureComponent->loadFilesIntoDecks (options.files);

            std::printf ("BLENDY FILES LOADING\n");
            std::fflush (stdout);
            if (options.proofSeconds > 0)
                proof = std::make_unique<ProofRunner> (*this, *captureComponent, options.proofSeconds);
            else if (options.deviceProofSeconds > 0)
                deviceProof = std::make_unique<DeviceProofRunner> (*this, *captureComponent, options.deviceProofSeconds);
            else if (options.resizeProofSeconds > 0.0)
                resizeProof = std::make_unique<ResizeProofRunner> (*this, *captureComponent,
                                                                   options.resizeProofSeconds);
            else if (options.cueProofSeconds > 0)
                cueProof = std::make_unique<CueProofRunner> (*this, *captureComponent, options.cueProofSeconds);
            else if (options.gridProofPhase > 0)
                gridProof = std::make_unique<GridProofRunner> (*this, *captureComponent,
                                                               options.gridProofPhase == 1);
            else if (options.exportProof)
                exportProof = std::make_unique<ExportProofRunner> (*this, *captureComponent);
            else if (options.midiFeedbackProof)
                midiFeedbackProofRunner = std::make_unique<MidiFeedbackProofRunner> (*this, *captureComponent);
            else if (options.recordProofSeconds > 0)
                recordProof = std::make_unique<RecordProofRunner> (*this, *captureComponent,
                                                                   options.recordProofSeconds);
            else if (options.cueShotFile.isNotEmpty())
                cueMarkProof = std::make_unique<CueMarkProofRunner> (*this, *captureComponent,
                                                                    options.cueShotFile);
            else if (options.analysingFile.isNotEmpty())
                analysingProof = std::make_unique<AnalysingProofRunner> (*this, *captureComponent,
                                                                        options.analysingFile);
            else if (options.restartPhase.isNotEmpty())
                restartProof = std::make_unique<RestartProofRunner> (*this, *captureComponent,
                                                                     options.restartPhase == "write");
            else if (options.jogBendProof)
                jogBendProof = std::make_unique<JogBendProofRunner> (*this, *captureComponent);
            else if (options.deviceChangeProof)
                deviceChangeProof = std::make_unique<DeviceChangeProofRunner> (*this, *captureComponent);
            else if (options.jogProof)
                jogProofRunner = std::make_unique<JogProofRunner> (*this, *captureComponent);
            else if (options.liveProofSeconds > 0)
                liveProof = std::make_unique<LiveProofRunner> (*this, *captureComponent, options.liveProofSeconds);
            else if (options.cuePadProofSeconds > 0)
                cuePadProof = std::make_unique<CuePadProofRunner> (*this, *captureComponent);
            else if (options.noDeviceProofSeconds > 0)
                noDeviceProof = std::make_unique<NoDeviceProofRunner> (*this, *captureComponent, options.noDeviceProofSeconds);
            else if (options.loadTapSeconds > 0)
                loadTapProof = std::make_unique<LoadTapProofRunner> (*this, *captureComponent, options.files);
            else if (options.deckCase >= 0)
                deckProof = std::make_unique<DeckCaseRunner> (*this, *captureComponent, options.deckCase);
            else if (options.modeProofSeconds > 0 || options.modeCase >= 0)
                modeProof = std::make_unique<ModeProofRunner> (*this, *captureComponent,
                                                              options.modeProofSeconds > 0 ? options.modeProofSeconds : 26,
                                                              options.modeCase);
            else if (options.soakMinutes > 0)
                soak = std::make_unique<SoakRunner> (*this, *captureComponent, options.soakMinutes);
            else
            {
                capture = std::make_unique<CaptureRunner> (*this, *captureComponent, options.captureFile,
                                                           options.captureTab);
                capture->setMenuCapture (options.menuCapture);
            }

            // The line that used to sit outside the else above, dereferencing a runner that
            // only exists in capture mode: every other proof mode reached it with a null
            // pointer and died on the first frame, which is the Windows access violation.
            trail::write ("INIT  proof runner chosen");
        }
        else
        {
            mainWindow = std::make_unique<MainWindow> (getApplicationName(), options);
        }
    }

    void shutdown() override
    {
        // Where the process died is the one thing a crash at exit leaves no record of, so
        // each step of the teardown writes its own line. The Windows modes run finished
        // every case and then exited with an access violation, and nothing said whether
        // that was the faceplate going, the device manager closing, or the look and feel.
        trail::write ("SHUTDOWN  runners down");
        proof = nullptr;
        loadTapProof = nullptr;
        noDeviceProof = nullptr;
        cuePadProof = nullptr;
        analysingProof = nullptr;
        cueMarkProof = nullptr;
        resizeProof = nullptr;
        recordProof = nullptr;
        midiFeedbackProofRunner = nullptr;
        exportProof = nullptr;
        liveProof = nullptr;
        jogProofRunner = nullptr;
        gridProof = nullptr;
        soak = nullptr;
        capture = nullptr;
        trail::write ("SHUTDOWN  runners gone");
        captureComponent = nullptr;
        trail::write ("SHUTDOWN  faceplate gone");
        mainWindow = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel = nullptr;
        trail::write ("SHUTDOWN  done");
    }

    void systemRequestedQuit() override
    {
        trail::write ("QUIT  requested");
        quit();
    }

    /**
        Runs the app for a long session the way a person would use it, then reports.

        The staging is the same as a capture's, so the queue, the FX and the recorder
        are all live; after that this drives one scripted action a second through the
        same handlers the controls call, and prints what the session saw every thirty
        seconds.
    */
    /**
        One transition per mode and length, each from a clean start: the outgoing
        deck alone and playing, the incoming deck stopped, no tempo match. The mode
        is the only thing that changes the sound, so the recording can be measured
        against what that mode is supposed to do.
    */
    /**
        One deck control, measured on its own. Each control runs in a fresh process
        with its own recording: a flat deck playing from the top, one press at six
        seconds, and the recording shows what that press did to the sound.
    */
    class DeckCaseRunner final : private juce::Timer
    {
    public:
        DeckCaseRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int caseToUse)
            : owner (ownerToUse), component (componentToUse), caseIndex (caseToUse)
        {
            // The RECORD case has to be the app's own recording, started by the button,
            // so the harness does not open a file of its own for it.
            if (caseIndex != 15)
                component.startRecording();

            startTimer (1000);
        }

        ~DeckCaseRunner() override
        {
            stopTimer();
            component.stopRecording();
        }

        void timerCallback() override
        {
            // A case that starts before the track has loaded records silence, and a
            // silent recording reads as a control that did nothing. Wait for the
            // deck instead, and give up only after twenty seconds.
            const bool needsBoth = caseIndex == 7;

            if (! (component.deckReady (0) && (! needsBoth || component.deckReady (1))))
            {
                if (++waited <= 20)
                {
                    std::printf ("{\"deckWait\": {\"tick\": %d}}\n", waited);
                    return;
                }

                std::printf ("{\"deckWaitFailed\": true}\n");
            }

            ++tick;

            if (caseIndex == 15 && (tick == 2 || tick == 10))
            {
                component.proofRecordToggle();
                std::printf ("{\"deckRecord\": {\"tick\": %d}}\n", tick);
            }

            // A load that finishes after the setup stops the deck. Hold it running
            // until the press, so the case measures the control and not the race.
            // The PLAY case is held stopped on purpose: its silence before the press
            // is the evidence that the press started the deck.
            if (caseIndex != 20 && tick >= 2 && tick < 6)
                component.proofKeepDeckPlaying (caseIndex);

            if (tick == 1)
            {
                component.proofDeckSetup (caseIndex);
                std::printf ("{\"deckCase\": {\"index\": %d}}\n", caseIndex);
            }
            else if (tick == 6)
            {
                // The cue case sets a cue at six seconds. The analysis pass fills the pads
                // when a track loads, and a press on a pad that already holds one jumps
                // instead of setting one, so this case starts from empty pads.
                if (caseIndex == 16)
                    component.proofClearCues();

                // The case number is also the step number, except where a case needs more
                // than one press: then its first press is named here and the rest follow.
                const int firstStep = caseIndex == 21 ? 22 : (caseIndex == 22 ? 26 : caseIndex);
                component.proofDeckStep (firstStep);
                std::printf ("{\"deckPress\": {\"index\": %d, \"tick\": %d}}\n", firstStep, tick);
            }
            else if (caseIndex == 16 && tick == 12)
            {
                // The second press on the same pad: the cue set at six seconds has to
                // pull the playhead back to it.
                component.proofDeckStep (caseIndex);
                std::printf ("{\"deckPress\": {\"index\": %d, \"tick\": %d}}\n", caseIndex, tick);
            }
            else if (caseIndex == 20 && tick == 12)
            {
                // The second press on the same button: PAUSE. The recording has to go
                // quiet, or the button only starts decks and never stops them.
                component.proofDeckStep (20);
                std::printf ("{\"deckPress\": {\"index\": %d, \"tick\": %d}}\n", caseIndex, tick);
            }
            else if (caseIndex == 5 && tick == 12)
            {
                // LOOP pressed again: the row says the same button releases it, so the
                // recording has to stop repeating after this press.
                component.proofDeckStep (21);
                std::printf ("{\"deckPress\": {\"index\": %d, \"tick\": %d}}\n", caseIndex, tick);
            }
            else if ((caseIndex == 18 || caseIndex == 19) && tick == 12)
            {
                // Stop the deck with the echo up: the recording should keep sounding.
                component.proofDeckStep (20);
                std::printf ("{\"deckPress\": {\"index\": %d, \"tick\": %d}}\n", caseIndex, tick);
            }
            else if (caseIndex == 21 && tick >= 8 && tick <= 30 && (tick % 2) == 0)
            {
                // The rest of the beat jump case, one press every two seconds so each
                // landing is measured on its own: back on deck A, the same pair on deck B,
                // then eight, sixteen and thirty-two bars, forward and back.
                static const int jumpSteps[] = { 23, 24, 25, 31, 32, 33, 34, 35, 36, 37, 38, 39 };
                const int step = jumpSteps[(tick - 8) / 2];
                component.proofDeckStep (step);
                std::printf ("{\"deckPress\": {\"index\": %d, \"tick\": %d}}\n", step, tick);
            }
            else if (caseIndex == 22 && (tick == 10 || tick == 14 || tick == 18 || tick == 22))
            {
                // The looper: out on a later beat, then double, then halve, then release.
                const int step = tick == 10 ? 27 : (tick == 14 ? 28 : (tick == 18 ? 29 : 30));
                component.proofDeckStep (step);
                std::printf ("{\"deckPress\": {\"index\": %d, \"tick\": %d}}\n", step, tick);
            }
            else if (caseIndex == 7 && tick >= 7 && tick <= 10)
            {
                // The crossfader travels a quarter at a time, so the recording shows a
                // level falling and the other rising across the travel.
                component.proofCrossfade (tick - 6);
                std::printf ("{\"deckCrossfade\": {\"quarter\": %d}}\n", tick - 6);
            }

            std::printf ("%s\n", component.proofState (700 + tick).toRawUTF8());

            // The auto-mix case needs longer than the rest: the queue waits for the
            // outgoing track's own mix point, and that point sits 20.3 s into a 24.2 s
            // track. A 24 s case ended before the deck ever reached it, so the case could
            // not measure the handover it asked for.
            //
            // It needs longer again now that a transition is thirty-two bars: at 124 BPM
            // that is about 62 seconds, so a case that stopped at 38 s measured the middle
            // of the handover and read deck B at -62 dB, which is deck B coming up, not
            // deck B left behind. The case now runs past the longest transition the app can
            // ask for, so "deck B is up at the end" means the handover finished.
            if (tick >= (caseIndex == 14 ? 95 : (caseIndex == 21 ? 36 : (caseIndex == 22 ? 30 : 18))))
            {
                component.stopRecording();
                std::printf ("{\"deckProofDone\": true, \"ticks\": %d}\n", tick);
                owner.systemRequestedQuit();
            }
        }

    private:
        BlendyApplication& owner;
        MainComponent& component;
        int caseIndex = 0;
        int tick = 0;
        int waited = 0;
    };

    class ModeProofRunner final : private juce::Timer
    {
    public:
        ModeProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse,
                         int secondsToUse, int singleCaseToUse)
            : owner (ownerToUse), component (componentToUse), seconds (secondsToUse),
              singleCase (singleCaseToUse)
        {
            component.startRecording();
            startTimer (1000);
        }

        ~ModeProofRunner() override
        {
            stopTimer();
            component.stopRecording();
        }

        void timerCallback() override
        {
            ++tick;

            const int caseLength = 22;
            const int index = singleCase >= 0 ? singleCase : (tick - 1) / caseLength;
            const int phase = singleCase >= 0 ? (tick - 1) : (tick - 1) % caseLength;

            if (index != currentCase)
            {
                currentCase = index;
                firedThisCase = false;
            }

            if (index >= 0 && index < 10)
            {
                const int mode = index % 5;
                const int beats = index < 5 ? 8 : 16;

                if (phase == 0)
                {
                    component.proofModeSetup (mode, beats);
                    playingSince = -1;
                    restartedThisCase = false;
                    std::printf ("{\"modeCase\": {\"index\": %d, \"mode\": %d, \"beats\": %d}}\n",
                                 index, mode, beats);
                }
                else if (! firedThisCase && phase >= 2)
                {
                    // Fire only after the deck has been running for a few seconds, so
                    // the measurement's pre-transition window carries real audio.
                    if (component.proofDeckRunning (0))
                    {
                        if (playingSince < 0)
                            playingSince = phase;

                        if (phase - playingSince >= 3)
                        {
                            component.proofClickTransition();
                            firedThisCase = true;
                            std::printf ("{\"modeFire\": {\"index\": %d, \"phase\": %d}}\n", index, phase);
                        }
                    }
                    else
                    {
                        playingSince = -1;

                        // A deck that ran to its end still reports playing; seek it
                        // back to the top once, so the case is not measured as silence.
                        if (! restartedThisCase)
                        {
                            component.proofCueRestart();
                            restartedThisCase = true;
                            std::printf ("{\"modeRestart\": {\"index\": %d}}\n", index);
                        }
                    }
                }
            }

            std::printf ("%s\n", component.proofState (400 + tick).toRawUTF8());

            if (tick >= seconds)
            {
                component.stopRecording();
                std::printf ("{\"modeProofDone\": true, \"ticks\": %d}\n", tick);
                owner.systemRequestedQuit();
            }
        }

    private:
        BlendyApplication& owner;
        MainComponent& component;
        int seconds = 240;
        int singleCase = -1;
        int tick = 0;
        int currentCase = -1;
        int playingSince = -1;
        bool firedThisCase = false;
        bool restartedThisCase = false;
    };

    /**
        Cue path proof. The master and the headphone bus are recorded side by side,
        and every state is entered through the control a person would touch: PFL on
        the deck, the CUE MIX knob, the PHONES knob, the SPLIT button. One step every
        few seconds, so each stretch of the recording carries exactly one state.
    */
    /**
        The output device selector, exercised in a run where audio is actually
        rendering: the deck proofs record sound in this same headless configuration,
        so the engine is running here too. The midi check pass quits too early for
        that, which is why this has its own runner.
    */
    class DeviceProofRunner final : private juce::Timer
    {
    public:
        DeviceProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int secondsToUse)
            : owner (ownerToUse), component (componentToUse), seconds (secondsToUse)
        {
            startTimer (1000);
        }

        ~DeviceProofRunner() override { stopTimer(); }

        void timerCallback() override
        {
            ++tick;

            if (tick == 2)
                component.runAudioDeviceProof();

            if (tick >= seconds)
            {
                std::printf ("%s\n", component.proofState (1).toRawUTF8());
                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

    private:
        BlendyApplication& owner;
        MainComponent& component;
        int seconds = 8;
        int tick = 0;
    };

    class CueProofRunner final : private juce::Timer
    {
    public:
        CueProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int secondsToUse)
            : owner (ownerToUse), component (componentToUse), seconds (secondsToUse)
        {
            component.startRecording();
            component.startPhonesRecording();
            startTimer (1000);
        }

        ~CueProofRunner() override
        {
            stopTimer();
            component.stopRecording();
        }

        void timerCallback() override
        {
            ++tick;

            switch (tick)
            {
                // The setup waits for the first tick: the tracks are still loading
                // when the component is constructed, and a PLAY press on a deck with
                // no track yet lands on a disabled button and is lost.
                case 2:  component.proofCueSetup(); break;
                case 6:  component.proofCueStep (0); break;   // PFL on deck A
                case 9:  component.proofCueStep (1); break;   // CUE MIX to cue only
                case 13: component.proofCueStep (2); break;   // CUE MIX to master only
                case 17: component.proofCueStep (1); break;   // back to cue only
                case 18: component.proofCueStep (3); break;   // PHONES to -12 dB
                case 22: component.proofCueStep (4); break;   // PHONES back to 0 dB
                case 23: component.proofCueStep (5); break;   // SPLIT on
                case 28: component.proofCueRestart(); break;  // the tracks are 24 s long
                case 29: component.proofCueStep (6); break;   // SPLIT off
                case 30: component.proofCueStep (2); break;   // master only again
                case 34: component.proofCueStep (7); break;   // PFL off
                // CUE FX: the cue bus has to change while the master does not.
                // CUE FX, three seconds after PFL comes off: with only one second
                // between them the window for "PFL off" caught the cue being turned
                // back on, which is why that line swung between runs.
                case 37: component.proofCueStep (0); break;   // cue A on again
                case 38: component.proofCueStep (1); break;   // cue mix to the phones
                case 40: component.proofCueStep (8); break;   // echo up on the master
                // CUE FX, proved by its tail. A held tone cannot show the effect: the
                // echo is added to the dry signal with a delay, so the two interfere and
                // a steady tone can read a decibel either way. What the switch is for is
                // the sound that keeps going after the cued deck stops, so the deck is
                // stopped once with the effect off and once with it on.
                case 41: component.proofCueStep (11); break;  // deck A from the top
                case 44: component.proofCueStep (10); break;  // stop deck A, CUE FX off
                case 46: component.proofCueStep (9); break;   // CUE FX on
                case 47: component.proofCueStep (11); break;  // deck A from the top again
                case 50: component.proofCueStep (10); break;  // stop deck A, CUE FX on
                case 53: component.proofCueStep (11); break;  // deck A back for the end
                case 54: component.proofCueStep (9); break;   // CUE FX off again
                default: break;
            }

            std::printf ("%s\n", component.proofCueState().toRawUTF8());

            if (tick >= seconds)
            {
                component.stopRecording();
                std::printf ("{\"cueProofDone\": true, \"ticks\": %d}\n", tick);
                owner.systemRequestedQuit();
            }
        }

    private:
        BlendyApplication& owner;
        MainComponent& component;
        int seconds = 39;
        int tick = 0;
    };

    /**
        Proves the controls by pressing them.

        Every action here goes through the real widget: PLAY through the button's
        own click, the transition through the transition button, the length through
        the length buttons, the mode through the dropdown. Nothing sets engine state
        behind the controls, because a harness that does that passes on a build whose
        buttons are dead, which is exactly what happened.

        One step a second, printed as JSON, so the recorded audio can be lined up
        with what the app was doing.
    */
    class ProofRunner final : private juce::Timer
    {
    public:
        ProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int secondsToUse)
            : owner (ownerToUse), component (componentToUse), seconds (secondsToUse)
        {
            // The master is recorded for the whole proof, so every claim about the
            // transition can be checked against the sound itself.
            component.startRecording();
            startTimer (1000);
        }

        ~ProofRunner() override
        {
            stopTimer();
            component.stopRecording();
        }

        void timerCallback() override
        {
            ++tick;

            const int comboLength = 16;
            const int combo = (tick - 1) / comboLength;
            const int phase = (tick - 1) % comboLength;
            const int mode = combo % 5;
            const int beats = (combo / 5) % 2 == 0 ? 8 : 16;

            if (phase == 0 && combo < 10)
            {
                component.proofPrepareCombo();
                component.proofSetMode (mode);
                component.proofSetBeats (beats);
                std::printf ("%s\n", component.proofState (combo).toRawUTF8());
            }
            else if (phase == 2 && combo < 10)
            {
                // Whatever deck holds a track and is stopped is started through its
                // own PLAY button before the transition is fired.
                component.proofStartStoppedDeck();
                std::printf ("%s\n", component.proofState (combo).toRawUTF8());
            }
            else if (phase == 3 && combo < 10)
            {
                component.proofClickTransition();
                std::printf ("%s\n", component.proofState (combo).toRawUTF8());
            }
            else if (phase >= 4)
            {
                std::printf ("%s\n", component.proofState (combo).toRawUTF8());
            }

            // After the ten transition combinations, one deck control per second, so
            // the deck rows of the checklist get the same treatment.
            if (tick >= 162 && tick <= 180)
            {
                const int step = tick - 162;
                component.proofDeckControl (step);
                std::printf ("%s\n", component.proofState (200 + step).toRawUTF8());
            }

            // Record each queue UI result after the posted click has completed.
            if (tick == 181) component.proofPrepareQueue();
            if (tick == 182) component.proofClickQueueBars (4);
            if (tick == 184) component.proofClickQueueBars (8);
            if (tick == 186) component.proofClickQueueBars (16);
            if (tick == 188) component.proofClickQueueBars (4);
            if (tick == 190) component.proofClickQueueStart();
            // The wrap handover needs a whole second track's worth of playback after
            // the first one: with LENGTH at eight beats the queue waits 20.3 s into a
            // 24.2 s track, so the last-to-first mix lands around 40 s after START.
            if (tick == 262) component.proofSetQueueRunning (false);
            if (tick >= 181 && tick <= 265)
                std::printf ("%s\n", component.proofState (300 + tick - 181).toRawUTF8());

            // Near the end, press DISPLAY: the panel has to open from the real
            // button, and the proof reports whether it did.
            // A button press lands on the next message-loop turn, so the state is read
            // one second after the press, not in the same tick.
            if (tick == seconds - 5)
                component.proofClickDisplayButton();

            if (tick == seconds - 4)
                std::printf ("%s\n", component.proofState (99).toRawUTF8());

            if (tick == seconds - 3)
                component.proofClickDisplayCloseButton();

            if (tick == seconds - 2)
                std::printf ("%s\n", component.proofState (98).toRawUTF8());

            if (tick >= seconds)
            {
                component.stopRecording();
                std::printf ("{\"proofDone\": true, \"ticks\": %d}\n", tick);
                owner.systemRequestedQuit();
            }
        }

    private:
        BlendyApplication& owner;
        MainComponent& component;
        int seconds = 0;
        int tick = 0;
    };

    class SoakRunner final : private juce::Timer
    {
    public:
        SoakRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int minutesToUse)
            : owner (ownerToUse), component (componentToUse), minutes (juce::jmax (1, minutesToUse))
        {
            startTimer (1000);
        }

    private:
        void timerCallback() override
        {
            ++ticks;

            if (! staged)
            {
                if (! component.isReadyForCapture())
                {
                    if (ticks < 120)
                        return;

                    std::printf ("warning: decks were not ready after two minutes; starting anyway\n");
                }

                component.stageForCapture();
                component.stageQueueForCapture();
                component.startRecording();
                staged = true;
                return;
            }

            ++seconds;
            component.soakStep (seconds);

            if ((seconds % 30) == 0)
                std::printf ("%s\n", component.soakReport().toRawUTF8());

            if (seconds >= minutes * 60)
            {
                std::printf ("%s\n", component.soakReport().toRawUTF8());
                stopTimer();
                owner.quit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        int minutes = 10;
        int ticks = 0;
        int seconds = 0;
        bool staged = false;
    };

    /**
        The beat grid: the analyser's first beat moved by hand, and the queue's mix
        point moving with it.

        Two processes, because the point of keeping a grid per file is that it is
        still there next time: the first run presses the deck's own grid buttons four
        times - a whole beat - and the second run loads the same file again and reads
        what the deck and the queue are on. A shift of one beat moves every snap point
        on that track by exactly one beat, so the queue's planned start has to move by
        that beat and no more.
    */
    class GridProofRunner final : private juce::Timer
    {
    public:
        GridProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, bool writesToUse)
            : owner (ownerToUse), component (componentToUse), writes (writesToUse)
        {
            startTimer (250);
        }

        ~GridProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (! prepared)
            {
                if (component.libraryEntryFileName (1).isEmpty() || component.deckTrackName (0).isEmpty())
                {
                    if (tick > 200)
                    {
                        std::printf ("{\"gridFailed\": \"the library or the deck never filled\"}\n");
                        finish();
                    }
                    return;
                }

                // Two tracks in the queue, and the queue's first track loaded on deck A,
                // so the grid under test is the grid the plan is computed from.
                component.proofQueueTwoTracks();
                component.proofLoadLibraryRow (0, 0);
                prepared = true;
                wait = 4;
                return;
            }

            if (wait > 0)
            {
                --wait;
                return;
            }

            if (! loaded)
            {
                if (component.deckTrackName (0) != component.libraryEntryFileName (0))
                {
                    if (tick > 300)
                    {
                        std::printf ("{\"gridFailed\": \"the row never reached the deck\"}\n");
                        finish();
                    }
                    return;
                }

                loaded = true;

                if (! writes)
                {
                    print ("reloaded");
                    finish();
                    return;
                }

                print ("before");
                phase = 1;
                return;
            }

            if (phase == 1)
            {
                if (pendingPrint)
                {
                    // Read a few ticks after the press, not in the same one: the click
                    // is posted to the message queue, so a state read beside the press
                    // shows the grid before the press has been handled.
                    pendingPrint = false;
                    print ("quarter");
                    return;
                }

                if (presses < 4)
                {
                    component.proofPressGrid (0, 1);
                    ++presses;
                    pendingPrint = (presses == 1);
                    wait = 3;
                    return;
                }

                print ("whole");

                // The downbeat moved by hand: one press of the deck's own phase
                // button. The bar lines, the transition's downbeat and the queue all
                // follow it, and the grid itself does not move.
                component.proofPressBarPhase (0);
                phase = 2;
                pendingPrint = true;
                wait = 3;
                return;
            }

            if (phase == 2)
            {
                if (pendingPrint)
                {
                    pendingPrint = false;
                    print ("phase");
                }

                finish();
            }
        }

        void print (const char* phaseName)
        {
            std::printf ("%s\n", component.proofGridState().toRawUTF8());
            std::fflush (stdout);
        }

        void finish()
        {
            std::printf ("{\"gridProofDone\": true, \"ticks\": %d}\n", tick);
            std::fflush (stdout);
            stopTimer();
            owner.systemRequestedQuit();
        }

        BlendyApplication& owner;
        MainComponent& component;
        bool writes = true;
        int tick = 0;
        int wait = 0;
        int phase = 0;
        int presses = 0;
        bool prepared = false;
        bool loaded = false;
        bool pendingPrint = false;
    };

    /**
        The jog wheel and the platter touch, driven as the controller sends them.

        Everything here goes through the controller map the app holds: CC 0x22 on
        channel 1 is the wheel and note 0x36 is the platter touch, exactly as the
        DDJ-REV1 profile says. The measurements are the playhead and the rate: the
        wheel has to move the playhead by what it sent, the clock must not move it
        while a hand is on the platter, and a turned wheel on a playing deck with no
        hand on it bends the pitch instead of jumping.
    */
    class JogProofRunner final : private juce::Timer
    {
    public:
        JogProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse)
            : owner (ownerToUse), component (componentToUse)
        {
            startTimer (250);
        }

        ~JogProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (! started)
            {
                if (component.deckTrackName (0).isEmpty())
                {
                    if (tick > 120)
                    {
                        std::printf ("{\"jogFailed\": \"deck A never loaded\"}\n");
                        finish();
                    }
                    return;
                }

                started = true;
                wait = 2;
                return;
            }

            if (wait > 0)
            {
                --wait;
                return;
            }

            switch (tick)
            {
                case 4:
                    component.proofJogPrepare();
                    wait = 3;
                    break;

                case 8:
                    print ("stopped");
                    component.proofJogTicks (10);
                    wait = 3;
                    break;

                case 12:
                    print ("forward");
                    component.proofJogTicks (-10);
                    wait = 3;
                    break;

                case 16:
                    print ("back");
                    component.proofJogTouch (true);
                    wait = 3;
                    break;

                case 20:
                    // Half a second with the platter held: the clock must not have moved
                    // the playhead.
                    print ("held");
                    component.proofJogTicks (20);
                    wait = 3;
                    break;

                case 24:
                    print ("scrub");
                    component.proofJogTouch (false);
                    component.proofJogTicks (10);
                    wait = 3;
                    break;

                case 28:
                    print ("nudge");
                    component.proofJogPlay();
                    wait = 6;
                    break;

                case 35:
                    print ("playing");
                    component.proofJogTicks (10);
                    print ("bend");
                    wait = 8;
                    break;

                case 44:
                    print ("after");
                    finish();
                    break;

                default:
                    break;
            }
        }

        void print (const char* phase)
        {
            std::printf ("%s\n", component.proofJogState (phase).toRawUTF8());
            std::fflush (stdout);
        }

        void finish()
        {
            std::printf ("{\"jogProofDone\": true, \"ticks\": %d}\n", tick);
            std::fflush (stdout);
            stopTimer();
            owner.systemRequestedQuit();
        }

        BlendyApplication& owner;
        MainComponent& component;
        int tick = 0;
        int wait = 0;
        bool started = false;
    };

    /**
        The state line and the meters, photographed as a transition proceeds.

        Deck A is started with its own PLAY button and ECHO OUT is chosen, because its
        tail is the one that lasts long enough to be caught. One still at each state:
        READY, ARMED, RUNNING and TAIL, with the transition state and the deck's own
        peak printed beside each, so a still that shows an empty meter can be told
        from one taken while the deck had gone quiet.
    */
    class LiveProofRunner final : private juce::Timer
    {
    public:
        LiveProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int secondsToUse)
            : owner (ownerToUse), component (componentToUse), seconds (secondsToUse)
        {
            // Twenty ticks a second: the armed window is the gap to the next beat, which
            // can be a quarter of a second, and a one-second timer walked straight past
            // it. The still of a state is taken a few ticks after it appears, so the
            // strip along the bottom has been repainted before the shutter.
            startTimer (50);
        }

        ~LiveProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (! started)
            {
                if (component.deckTrackName (0).isEmpty() || component.deckTrackName (1).isEmpty())
                {
                    if (tick > 600)
                    {
                        std::printf ("{\"liveFailed\": \"the decks never loaded\"}\n");
                        finish();
                    }
                    return;
                }

                component.proofSetMode (1);        // ECHO OUT: the tail that can be caught
                component.proofPressPlay (0);      // deck A playing, so the meters move
                started = true;
                wait = 50;                         // two and a half seconds of playback
                return;
            }

            if (wait > 0)
            {
                --wait;
                return;
            }

            const int state = component.proofTransitionState();

            switch (phase)
            {
                case 0:
                    if (state == 0)
                    {
                        shoot ("live-idle.png");

                        // Pressed where a DJ presses it: the chip that carries the
                        // transition's state, not the button behind it.
                        component.proofClickTransitionChip();
                        std::printf ("{\"livePress\": \"TRANSITION CHIP\", \"chip\": \"%s\"}\n",
                                     component.proofChipBounds().toString().toRawUTF8());
                        phase = 1;
                        seenAt = 0;
                    }
                    break;

                case 1:
                    if (state == 1)
                    {
                        shoot ("live-armed.png");
                        caughtArmed = true;
                        phase = 2;
                        seenAt = 0;
                    }
                    else if (state == 2)
                    {
                        phase = 2;                 // missed the window; try again later
                        seenAt = tick;
                    }
                    break;

                case 2:
                    if (state == 2)
                    {
                        if (seenAt == 0)
                            seenAt = tick;
                        else if (tick >= seenAt + 4)
                        {
                            shoot ("live-running.png");
                            phase = 3;
                            seenAt = 0;
                        }
                    }
                    break;

                case 3:
                    if (state == 3)
                    {
                        if (seenAt == 0)
                            seenAt = tick;
                        else if (tick >= seenAt + 4)
                        {
                            shoot ("live-tail.png");
                            phase = 4;
                            seenAt = 0;
                        }
                    }
                    break;

                case 4:
                    // The armed window can fall between two ticks. Rather than report a
                    // missing state, the pass waits for the rack to come back to idle and
                    // arms it again, up to three times.
                    if (caughtArmed || attempts >= 2)
                        finish();
                    else if (state == 0)
                    {
                        ++attempts;
                        phase = 0;
                        wait = 10;
                    }
                    break;

                default:
                    break;
            }

            if (tick > seconds * 20)
            {
                std::printf ("{\"liveTimeout\": {\"state\": %d}}\n", state);
                finish();
            }
        }

        void shoot (const juce::String& name)
        {
            std::printf ("%s\n", component.proofLiveState().toRawUTF8());

            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (name);
            const auto image = component.createComponentSnapshot (component.getLocalBounds(), true);
            file.deleteFile();

            if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (image, *stream);
                std::printf ("{\"capture\": \"%s\", \"width\": %d, \"height\": %d}\n",
                             name.toRawUTF8(), image.getWidth(), image.getHeight());
            }

            std::fflush (stdout);
        }

        void finish()
        {
            std::printf ("{\"liveProofDone\": true, \"ticks\": %d}\n", tick);
            std::fflush (stdout);
            stopTimer();
            owner.systemRequestedQuit();
        }

        BlendyApplication& owner;
        MainComponent& component;
        int seconds = 60;
        int tick = 0;
        int phase = 0;
        int wait = 0;
        int seenAt = 0;
        int attempts = 0;
        bool started = false;
        bool caughtArmed = false;
    };

    /**
        The eight cue pads, one after another on deck A.

        The playhead is placed by the proof - the pad is the control under test - and
        the deck is stopped, because a seek while paused still publishes its position
        and a playhead that is not moving makes the landing exact. For each pad: place
        the playhead, press the pad to set a cue, move the playhead most of a track
        away, press the same pad again, and read where the playhead is.
    */
    class CuePadProofRunner final : private juce::Timer
    {
    public:
        CuePadProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse)
            : owner (ownerToUse), component (componentToUse)
        {
            startTimer (250);
        }

        ~CuePadProofRunner() override { stopTimer(); }

    private:
        static double cuePosition (int pad) { return 2.0 + pad * 2.0; }
        static constexpr double awayPosition = 21.0;

        void timerCallback() override
        {
            ++tick;

            if (! ready)
            {
                if (component.deckTrackName (0).isEmpty())
                {
                    if (tick > 120)
                    {
                        std::printf ("{\"cuePadsFailed\": \"deck A never loaded\"}\n");
                        finish();
                    }
                    return;
                }

                component.proofStopDeckA();

                // The analysis pass fills the empty pads when a track loads. This proof
                // presses pads to SET cues, and a press on a pad that already holds one
                // jumps instead, so the pads are emptied first and the proof still tests
                // what it says it tests.
                component.proofClearCues();

                ready = true;
                wait = 2;
                return;
            }

            if (wait > 0)
            {
                --wait;
                return;
            }

            if (midiPhase)
            {
                switch (phase)
                {
                    case 0:
                        // The seek lands on the audio thread, so the note waits two ticks.
                        component.proofMidiCuePress (pad, slot);
                        phase = 1;
                        wait = 3;
                        break;

                    case 1:
                        std::printf ("%s\n", component.proofMidiCueState (pad, slot).toRawUTF8());
                        phase = 2;
                        wait = 2;
                        break;

                    case 2:
                        // Second pass: the same pad on the channel his unit reports.
                        if (slot == 0)
                        {
                            slot = 1;
                            phase = 0;
                            wait = 2;
                            break;
                        }

                        slot = 0;

                        if (++pad >= 8)
                            finish();
                        else
                            phase = 0;
                        break;

                    default:
                        break;
                }

                return;
            }

            switch (phase)
            {
                case 0:
                    component.proofPlacePlayhead (cuePosition (pad));
                    phase = 1;
                    wait = 2;
                    break;

                case 1:
                    component.proofPressCuePad (pad);
                    std::printf ("{\"cuePress\": {\"pad\": %d, \"phase\": \"set\"}}\n", pad + 1);
                    phase = 2;
                    wait = 2;
                    break;

                case 2:
                    std::printf ("%s\n", component.proofCuePadState (pad, false).toRawUTF8());
                    component.proofPlacePlayhead (awayPosition);
                    phase = 3;
                    wait = 2;
                    break;

                case 3:
                    component.proofPressCuePad (pad);
                    std::printf ("{\"cuePress\": {\"pad\": %d, \"phase\": \"recall\"}}\n", pad + 1);
                    phase = 4;
                    wait = 2;
                    break;

                case 4:
                    std::printf ("%s\n", component.proofCuePadState (pad, true).toRawUTF8());

                    if (++pad >= 8)
                    {
                        // The same eight cues, now from the controller: the note the
                        // DDJ-REV1 profile binds to each pad, through the handler a real
                        // message takes.
                        midiPhase = true;
                        pad = 0;
                        phase = 0;
                    }
                    else
                    {
                        phase = 0;
                    }
                    break;

                default:
                    break;
            }
        }

        void finish()
        {
            std::printf ("{\"cuePadsDone\": true, \"ticks\": %d}\n", tick);
            std::fflush (stdout);
            stopTimer();
            owner.systemRequestedQuit();
        }

        BlendyApplication& owner;
        MainComponent& component;
        int tick = 0;
        int phase = 0;
        int wait = 0;
        int pad = 0;
        int slot = 0;
        bool midiPhase = false;
        bool ready = false;
    };

    /**
        PLAY with no output device open.

        A runner has a device, so the app is put into the state a machine with no
        output leaves it in: the device is closed, the status line says so, and PLAY
        is then pressed on the deck's own button. What is measured is the refusal:
        the line, the deck staying stopped, and the engine rendering nothing. The
        still is of that line.
    */
    /**
        The jog ring, driven as the controller sends it: a relative CC per detent on the
        deck's channel. A bend has to move the tempo while he turns, move it further the
        further he turns, and put it back on the fader's rate when he lets go.
    */
    class JogBendProofRunner final : private juce::Timer
    {
    public:
        JogBendProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse)
            : owner (ownerToUse), component (componentToUse)
        {
            // Fast enough that a read lands inside the bend: it gives the tempo back
            // 180 ms after the last detent, so a slow schedule would only ever see the
            // release and would call a working bend dead.
            startTimer (100);
        }

        ~JogBendProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            switch (tick)
            {
                case 10:
                    component.proofClickPlay (0);   // the wheel only bends a deck that plays
                    break;

                case 20:
                    std::printf ("%s\n", component.proofJogBendState().toRawUTF8());   // before any turn
                    break;

                case 21:
                    component.proofJogTurn (5);    // five detents forward
                    break;

                case 22:
                    std::printf ("%s\n", component.proofJogBendState().toRawUTF8());   // five detents in
                    break;

                case 23:
                    component.proofJogTurn (15);   // fifteen more: three times the bend
                    break;

                case 24:
                    std::printf ("%s\n", component.proofJogBendState().toRawUTF8());   // twenty detents in
                    break;

                case 60:
                    std::printf ("%s\n", component.proofJogBendState().toRawUTF8());   // long after release
                    std::fflush (stdout);
                    stopTimer();
                    owner.systemRequestedQuit();
                    break;

                default:
                    break;
            }

            std::fflush (stdout);
        }

        BlendyApplication& owner;
        MainComponent& component;
        int tick = 0;
    };

    /**
        Where the recording went. Presses RECORD, plays, stops, then presses SHOW and
        reads what the app says: the folder it names has to be the folder the file is
        in, or the control is telling him something that is not true.
    */
    /**
        RECORD, end to end, on a loaded track that is playing: the mix goes to a file,
        the file lands in the library, and the deck plays it back from there.

        Every step is the app's own control. The numbers printed are the file's own
        size and peak, the library row the file landed in, and the deck's peak while it
        plays the recording back, so a recording that is silent or a row that never
        arrives shows up as a number rather than as a picture.
    */
    /**
        A controller message in, the matching light out.

        The app is driven through the same messages a DDJ-REV1 sends: PLAY, a hot cue
        pad, PFL and a loop length. After each one the feedback is printed as the
        messages the app would send back, so the loop is measured without a controller
        on the desk. What this cannot prove is that a real unit lights up; there is no
        hardware here and the runner has no MIDI port.
    */
    class MidiFeedbackProofRunner final : private juce::Timer
    {
    public:
        MidiFeedbackProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse)
            : owner (ownerToUse), component (componentToUse)
        {
            startTimer (1000);
        }

        ~MidiFeedbackProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (tick == 2)
            {
                // Before anything is pressed: the deck is loaded and stopped, so PLAY is
                // dark and no pad is lit.
                std::printf ("{\"midiFeedbackStep\": {\"step\": \"idle\", \"state\": %s}}\n",
                             component.midiFeedbackJson().toRawUTF8());
                return;
            }

            if (tick == 3)
            {
                component.proofSendControllerNote (1, 0x0B, true);    // PLAY, deck A
                return;
            }

            if (tick == 4)
            {
                component.proofSendControllerNote (8, 0x07, true);    // hot cue pad 8, deck A
                return;
            }

            if (tick == 5)
            {
                component.proofSendControllerNote (1, 0x54, true);    // PFL, deck A
                component.proofSendControllerNote (8, 0x13, true);    // loop length pad 4, deck A
                component.proofSendControllerNote (1, 0x58, true);    // SYNC, deck A
                return;
            }

            if (tick == 6)
            {
                std::printf ("{\"midiFeedbackStep\": {\"step\": \"after\", \"state\": %s}}\n",
                             component.midiFeedbackJson().toRawUTF8());
                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        int tick = 0;
    };

    class RecordProofRunner final : private juce::Timer
    {
    public:
        RecordProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int secondsToUse)
            : owner (ownerToUse), component (componentToUse), seconds (secondsToUse)
        {
            startTimer (1000);
        }

        ~RecordProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (tick == 1)
            {
                component.proofKeepDeckPlaying (0);
                return;
            }

            // The deck has to be making sound before RECORD is pressed, or the file is
            // a recording of silence and proves nothing.
            if (tick == 3)
            {
                component.proofKeepDeckPlaying (0);
                component.proofPressRecord();
                return;
            }

            if (tick == 3 + juce::jmax (2, seconds))
            {
                component.proofPressRecord();     // stop, so the file is closed
                return;
            }

            if (tick == 5 + juce::jmax (2, seconds))
            {
                std::printf ("%s\n", component.proofRecordReport().toRawUTF8());
                component.proofLoadRecordingFromLibrary();
                return;
            }

            // The load is a job on another thread, so playback is started on the ticks
            // after it, once the deck actually holds the recording.
            if (tick > 5 + juce::jmax (2, seconds) && tick < 8 + juce::jmax (2, seconds))
            {
                component.proofPlayRecordingIfHeld();
                return;
            }

            if (tick >= 8 + juce::jmax (2, seconds))
            {
                std::printf ("%s\n", component.proofRecordPlaybackState().toRawUTF8());

                const auto file = juce::File::getCurrentWorkingDirectory().getChildFile ("recordproof.png");
                const auto image = component.createComponentSnapshot (component.getLocalBounds(), true);
                file.deleteFile();

                if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                {
                    juce::PNGImageFormat png;
                    png.writeImageToStream (image, *stream);
                    std::printf ("{\"capture\": \"recordproof.png\", \"width\": %d, \"height\": %d}\n",
                                 image.getWidth(), image.getHeight());
                }

                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        int seconds = 8;
        int tick = 0;
    };

    class ExportProofRunner final : private juce::Timer
    {
    public:
        ExportProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse)
            : owner (ownerToUse), component (componentToUse)
        {
            startTimer (500);
        }

        ~ExportProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (tick == 4)
                component.proofRecordToggle();      // the button, not the writer

            if (tick == 14)
                component.proofRecordToggle();      // stop, so the file is closed

            if (tick == 18)
                component.proofPressShow();

            if (tick >= 22)
            {
                std::printf ("%s\n", component.proofExportState().toRawUTF8());
                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        int tick = 0;
    };

    /**
        Quit and reopen. The first launch imports the folder, loads a track and sets a
        cue on it; the second launch is a different process, and what it can see is
        what survived.
    */
    class RestartProofRunner final : private juce::Timer
    {
    public:
        RestartProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, bool writingToUse)
            : owner (ownerToUse), component (componentToUse), writing (writingToUse)
        {
            startTimer (500);
        }

        ~RestartProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            // The seek lands on the audio thread, so the pad is pressed on a later
            // tick: a cue set in the same turn as the seek stores 0.00 s, which is a
            // cue in the wrong place rather than a cue that did not survive.
            if (writing && tick == 8)
            {
                component.proofPlacePlayhead (6.0);
                return;
            }

            if (writing && tick == 12)
            {
                component.proofPressCuePad (3);   // pad 4, six seconds in
                return;
            }

            if (tick >= (writing ? 18 : 10))
            {
                std::printf ("%s\n", component.proofRestartState (writing ? "write" : "read").toRawUTF8());
                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        bool writing = false;
        int tick = 0;
    };

    /** The output device is taken away mid-session: the app has to ask for one again. */
    class DeviceChangeProofRunner final : private juce::Timer
    {
    public:
        DeviceChangeProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse)
            : owner (ownerToUse), component (componentToUse)
        {
            startTimer (700);
        }

        ~DeviceChangeProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (tick == 4)
            {
                component.proofLoseAudioDevice();
                std::printf ("{\"deviceLost\": true}\n");
                std::fflush (stdout);
                return;
            }

            // Twenty-eight seconds, not seven. The app cannot ask for a device until the
            // manager has actually let go of the old one, which on the Mac runner took
            // about four seconds, and then it waits its own two before the first attempt.
            // Reading at seven measured an app with a reopen pending and no attempt made,
            // which looks like a failure to recover and was a failure to wait.
            if (tick == 12 || tick == 20 || tick == 30)
            {
                std::printf ("%s\n", component.proofDeviceChangeState().toRawUTF8());
                std::fflush (stdout);
                return;
            }

            if (tick >= 40)
            {
                std::printf ("%s\n", component.proofDeviceChangeState().toRawUTF8());
                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        int tick = 0;
    };

    class NoDeviceProofRunner final : private juce::Timer
    {
    public:
        NoDeviceProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse, int secondsToUse)
            : owner (ownerToUse), component (componentToUse), seconds (secondsToUse)
        {
            startTimer (1000);
        }

        ~NoDeviceProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            // The tracks load after the component is built, so the refusal is asked
            // for once the deck holds one: a PLAY on an empty deck is refused for a
            // different reason and would prove the wrong line.
            if (tick == 3)
                component.runNoDeviceProof();

            if (tick >= seconds)
            {
                std::printf ("%s\n", component.proofState (1).toRawUTF8());

                const auto file = juce::File::getCurrentWorkingDirectory().getChildFile ("nodevice.png");
                const auto image = component.createComponentSnapshot (component.getLocalBounds(), true);
                file.deleteFile();

                if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
                {
                    juce::PNGImageFormat png;
                    png.writeImageToStream (image, *stream);
                    std::printf ("{\"capture\": \"nodevice.png\", \"width\": %d, \"height\": %d}\n",
                                 image.getWidth(), image.getHeight());
                }

                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        int seconds = 6;
        int tick = 0;
    };

    /**
        LOAD and TAP TEMPO, each driven through its own control.

        LOAD opens the macOS file dialog, which a headless run cannot click, so the
        picker itself is stood in for: the button, its handler and the load path are
        the app's own, and only the dialog that would return a file is replaced by one
        that returns the file this run was given. TAP TEMPO is pressed on the run's own
        tick schedule, so the readout has to agree with the intervals the presses
        actually made rather than with an interval the harness meant to make.

        Both stills are written from here: the decks after the loads, and the FX panel
        after the taps.
    */
    /**
        Watches a deck analyse a long track: the state line has to say it is analysing,
        PLAY has to be refused while it works, and the track has to arrive when it is
        done. Every one of those is read from the deck, not from a picture.
    */
    /**
        Measures the cue marks on the waveform: the deck draws them, the proof finds them
        in the pixels and compares each one with the position the window and the cue time
        give. The drawing is then proven rather than assumed.
    */
    /**
        Resize the faceplate while it plays, and time what that costs the UI thread.

        This measures one of the two ways a resize can cost audio: the engine's own render
        is not touched here, so a stall inside the audio callback would not show up. What it
        does measure is how long the message thread is inside setSize() and resized(), which
        is the thread that shares state with the audio thread; a block that takes longer than
        one audio buffer is the thing that turns a resize into a click.
    */
    class ResizeProofRunner final : private juce::Timer
    {
    public:
        ResizeProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse,
                           double secondsToRun)
            : owner (ownerToUse), component (componentToUse), limit (secondsToRun)
        {
            startTimer (16);
        }

        ~ResizeProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            if (startTicks == 0)
                startTicks = juce::Time::getHighResolutionTicks();

            const double elapsed = juce::Time::highResolutionTicksToSeconds (
                juce::Time::getHighResolutionTicks() - startTicks);

            static const int sizes[][2] = { { 1440, 900 }, { 1180, 800 }, { 1280, 820 },
                                            { 1600, 1000 }, { 1024, 700 } };
            const auto& size = sizes[step % 5];

            const auto before = juce::Time::getHighResolutionTicks();
            component.setSize (size[0], size[1]);
            const double ms = juce::Time::highResolutionTicksToSeconds (
                juce::Time::getHighResolutionTicks() - before) * 1000.0;

            worstMs = juce::jmax (worstMs, ms);
            totalMs += ms;
            ++step;

            // One buffer at 512 samples and 48 kHz. A block longer than this is a block
            // that would have run the audio thread out of samples if it had waited on it.
            const double bufferMs = 1000.0 * 512.0 / 48000.0;

            if (ms > bufferMs)
                ++overBuffer;

            if (elapsed >= limit)
            {
                std::printf ("{\"resizeProof\": {\"resizes\": %d, \"worstMs\": %.2f, "
                             "\"meanMs\": %.2f, \"overOneBuffer\": %d, \"bufferMs\": %.2f}}\n",
                             step, worstMs, step > 0 ? totalMs / step : 0.0, overBuffer, bufferMs);
                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        double limit = 0.0;
        juce::int64 startTicks = 0;
        int step = 0;
        int overBuffer = 0;
        double worstMs = 0.0;
        double totalMs = 0.0;
    };

    class CueMarkProofRunner final : private juce::Timer
    {
    public:
        CueMarkProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse,
                            const juce::String& fileToUse)
            : owner (ownerToUse), component (componentToUse), file (fileToUse)
        {
            startTimer (250);
        }

        ~CueMarkProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            // The Windows startup crash happens inside this runner, and the only record of
            // it is the trail, so every step it takes is written down before it takes it.
            trail::write ("PROOF cue tick " + juce::String (tick));

            if (tick == 1)
            {
                trail::write ("PROOF cue ejecting deck A");
                component.proofPressEject (0);
                trail::write ("PROOF cue eject returned");
                return;
            }

            if (tick == 4)
            {
                trail::write ("PROOF cue loading " + file);
                component.proofLoadFile (juce::File (file));
                trail::write ("PROOF cue load returned");
                return;
            }

            if (component.deckTrackName (0).isEmpty())
            {
                if (tick > 200)
                {
                    std::printf ("{\"cueMarksFailed\": \"deck A never loaded\"}\n");
                    finish();
                }
                return;
            }

            // A few ticks after the load, so the deck has painted, and then as long as it
            // takes for the analysis to put cues on the deck. Measuring before the cues
            // exist reported zero marks, which reads as a pass and proves nothing.
            if (++afterLoad < 4 || afterLoad % 4 != 0)
                return;

            const auto pixels = component.proofCueMarkPixels();

            if (pixels.contains ("\"cuesPaired\": 0") && tick < 300)
            {
                if (afterLoad == 4)
                {
                    std::printf ("{\"cueMarksWaiting\": \"no cues yet, waiting for the analysis\"}\n");
                    std::fflush (stdout);
                }

                return;
            }

            std::printf ("%s\n", pixels.toRawUTF8());
            std::printf ("{\"cueMarksDone\": {\"ticks\": %d}}\n", tick);
            finish();
        }

        void finish()
        {
            std::fflush (stdout);
            stopTimer();
            owner.systemRequestedQuit();
        }

        BlendyApplication& owner;
        MainComponent& component;
        juce::String file;
        int tick = 0;
        int afterLoad = 0;
    };

    class AnalysingProofRunner final : private juce::Timer
    {
    public:
        AnalysingProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse,
                              const juce::String& fileToUse)
            : owner (ownerToUse), component (componentToUse), file (fileToUse)
        {
            // Fifty milliseconds, not two hundred and fifty. A ten minute track analysed in
            // two samples at the slower rate, so the proof saw the percentage jump 56 to 100
            // and could not tell a moving readout from a stuck one.
            startTimer (50);
        }

        ~AnalysingProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            if (tick == 1)
            {
                component.proofPressEject (0);
                return;
            }

            if (tick == 4)
            {
                component.proofLoadFile (juce::File (file));
                std::printf ("{\"analysingPress\": {\"tick\": %d, \"what\": \"load\"}}\n", tick);
                return;
            }

            if (tick == 8)
            {
                // PLAY while the analysis is still running: the deck has to refuse, or a
                // track is playing before its grid exists.
                component.proofPressPlay (0);
                std::printf ("{\"analysingPress\": {\"tick\": %d, \"what\": \"play\"}}\n", tick);
                return;
            }

            std::printf ("%s\n", component.proofAnalysingState().toRawUTF8());

            const bool loaded = component.deckTrackName (0).isNotEmpty();

            if (loaded && tick > 12)
                ++afterLoad;
            else if (! loaded)
                afterLoad = 0;

            if (afterLoad >= 4 || tick >= 200)
            {
                std::printf ("{\"analysingDone\": {\"ticks\": %d, \"loaded\": %s}}\n",
                             tick, loaded ? "true" : "false");
                std::fflush (stdout);
                stopTimer();
                owner.systemRequestedQuit();
            }
        }

        BlendyApplication& owner;
        MainComponent& component;
        juce::String file;
        int tick = 0;
        int afterLoad = 0;
    };

    class LoadTapProofRunner final : private juce::Timer
    {
    public:
        LoadTapProofRunner (BlendyApplication& ownerToUse, MainComponent& componentToUse,
                            const juce::StringArray& filesToUse)
            : owner (ownerToUse), component (componentToUse), files (filesToUse)
        {
            startTimer (250);
        }

        ~LoadTapProofRunner() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            ++tick;

            // Both decks are filled from the command line, so the run waits for that
            // load and then ejects: a deck that fills after the press filled because
            // of the press.
            if (phase == 0)
            {
                if (component.deckTrackName (0).isEmpty() || component.deckTrackName (1).isEmpty())
                {
                    if (tick > 120)      // 30 s
                    {
                        std::printf ("{\"loadTapFailed\": \"the decks never loaded\"}\n");
                        finish();
                    }
                    return;
                }

                component.proofPressEject (0);
                component.proofPressEject (1);
                phase = 1;
                wait = 4;
                return;
            }

            if (wait > 0)
            {
                --wait;
                return;
            }

            switch (phase)
            {
                case 1:
                    // Both decks empty before anything is pressed, printed so the check
                    // has the before as well as the after.
                    std::printf ("%s\n", component.proofLoadState().toRawUTF8());
                    component.proofFilePicker = [this] (int deck)
                    {
                        return deck < files.size() ? juce::File (files[deck]) : juce::File();
                    };
                    component.proofPressLoad (0);
                    std::printf ("{\"loadPress\": {\"deck\": 0}}\n");
                    phase = 2;
                    wait = 24;           // six seconds: a 24 s file is read and in the deck
                    break;

                case 2:
                    std::printf ("%s\n", component.proofLoadState().toRawUTF8());
                    component.proofPressLoad (1);
                    std::printf ("{\"loadPress\": {\"deck\": 1}}\n");
                    phase = 3;
                    wait = 24;
                    break;

                case 3:
                    std::printf ("%s\n", component.proofLoadState().toRawUTF8());
                    component.proofFilePicker = nullptr;
                    writeSnapshot ("loadtap-deck.png");
                    component.stageFxForCapture();
                    phase = 4;
                    wait = 8;
                    break;

                case 4:
                {
                    component.proofPressTap();
                    std::printf ("{\"tapPress\": {\"tick\": %d}}\n", tick);

                    if (++tapsPressed < 5)
                        wait = 1;        // the next press lands half a second later
                    else
                    {
                        phase = 5;
                        wait = 6;
                    }
                    break;
                }

                case 5:
                    std::printf ("%s\n", component.proofTapState().toRawUTF8());
                    writeSnapshot ("loadtap-fx.png");
                    finish();
                    break;

                default:
                    break;
            }
        }

        void writeSnapshot (const juce::String& name)
        {
            const auto file = juce::File::getCurrentWorkingDirectory().getChildFile (name);
            const auto image = component.createComponentSnapshot (component.getLocalBounds(), true);

            file.deleteFile();

            if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (image, *stream);
                std::printf ("{\"capture\": \"%s\", \"width\": %d, \"height\": %d}\n",
                             name.toRawUTF8(), image.getWidth(), image.getHeight());
            }

            std::fflush (stdout);
        }

        void finish()
        {
            std::printf ("{\"loadTapProofDone\": true, \"ticks\": %d}\n", tick);
            std::fflush (stdout);
            stopTimer();
            owner.systemRequestedQuit();
        }

        BlendyApplication& owner;
        MainComponent& component;
        juce::StringArray files;
        int tick = 0;
        int phase = 0;
        int wait = 0;
        int tapsPressed = 0;
    };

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

        void setMenuCapture (bool shouldCaptureMenu) { menuCapture = shouldCaptureMenu; }

    private:
        void timerCallback() override
        {
            ++attempts;
            // A Windows run that dies during the wait names the tick it died on.
            std::printf ("TICK %d ready=%d\n", attempts, component.isReadyForCapture() ? 1 : 0);
            std::fflush (stdout);

            if (! component.isReadyForCapture())
            {
                if (attempts < 300)          // 60 s
                    return;

                std::printf ("warning: decks were not ready after 60 s; capturing anyway\n");
            }

            if (! staged)
            {
                std::printf ("STAGING %s\n", tab.isEmpty() ? "default" : tab.toRawUTF8());
                std::fflush (stdout);
                // One extra tick, so the seeks have been rendered before the shot.
                if (tab == "library")
                    component.stageLibraryForCapture();
                else if (tab == "fx")
                    component.stageFxForCapture();
                else if (tab == "midi")
                    component.stageMidiForCapture();
                else if (tab == "display")
                    component.stageDisplayForCapture();
                else if (tab == "record")
                    component.stageRecordForCapture();
                else if (tab == "queue")
                {
                    component.stageForCapture();
                    component.stageQueueForCapture();
                }
                else
                    component.stageForCapture();

                staged = true;
                std::printf ("STAGED\n");
                std::fflush (stdout);
                return;
            }

            // A queue capture is only worth taking while the rack is actually
            // running and far enough in to show a real mix, so the shot waits for
            // the transition. The wait covers a slow load plus the run-up to the
            // mix-out point, which can be most of a track away.
            const bool waitsForRack = tab.isEmpty() || tab == "queue";

            if (staged && waitsForRack && ! component.isCapturingTransition() && attempts < 300)
                return;

            std::printf ("state: %s after %d checks\n", component.captureState().toRawUTF8(), attempts);
            std::printf ("%s\n", component.proofLibraryLayout().toRawUTF8());

            // The pads and the section meter as they are at the moment of the shot, so
            // the picture can be checked against a number instead of counted by eye.
            std::printf ("%s\n", component.proofCuePadsShown().toRawUTF8());
            std::printf ("%s\n", component.proofSectionMeters().toRawUTF8());

            const auto image = component.createComponentSnapshot (component.getLocalBounds(), true);

            file.deleteFile();
            if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
            {
                juce::PNGImageFormat png;
                png.writeImageToStream (image, *stream);
                std::printf ("captured %s %dx%d\n", file.getFullPathName().toRawUTF8(),
                             image.getWidth(), image.getHeight());
            }

            // A dropdown opens in its own window, so a snapshot of the faceplate cannot
            // show it. With --menucapture the app opens the real list, waits for it to be
            // on screen, and then draws every window it owns, at the position each one
            // sits at, into one picture: the app as it is on screen with the menu open,
            // not a second rendering of what a menu would look like.
            if (menuCapture && ! menuShotTaken)
            {
                menuShotTaken = true;

                // The tick timer stops here. It kept running, and because the popup needs
                // a moment to be placed and painted, the next tick arrived first, took
                // another faceplate shot over the same file and quit the app: the menu
                // picture was never written and the windows count was never printed, so
                // the capture step failed on a missing line rather than a missing window.
                stopTimer();

                // The design size, taken before any window exists: a headless CI Mac
                // reports a display smaller than the window, and putting the faceplate in a
                // window resizes it to fit that display. The size is put back afterwards, so
                // the picture is the design size and not a thumbnail of it.
                const int designWidth = component.getWidth();
                const int designHeight = component.getHeight();

                // A popup is a window of its own, and a popup only opens out of a component
                // that is on screen. The faceplate therefore goes into a real window for this
                // capture, the real dropdown opens out of it, and the picture is drawn from
                // the windows themselves, at the position each one sits at.
                menuWindow = std::make_unique<juce::DocumentWindow> ("Blendy",
                                                                     tokens::colour::surfaceBase,
                                                                     juce::DocumentWindow::allButtons);
                menuWindow->setUsingNativeTitleBar (false);
                menuWindow->setTitleBarButtonsRequired (0, false);
                menuWindow->setTitleBarHeight (0);
                menuWindow->setContentNonOwned (&component, false);
                menuWindow->setBounds (0, 0, component.getWidth(), component.getHeight());
                menuWindow->setVisible (true);
                menuWindow->toFront (true);

                component.setSize (designWidth, designHeight);
                component.grabKeyboardFocus();
                component.showMenuForCapture();

                // The popup is a window of its own, and a fixed delay was a guess: on a
                // Mac runner the menu had not appeared after 900 ms, so the capture counted
                // one window and drew no menu at all, and the step failed on a missing line
                // rather than a missing window. Ask until it is up, and say plainly when it
                // never arrives instead of writing a picture of the faceplate alone.
                auto tries = std::make_shared<int> (0);
                auto take = std::make_shared<std::function<void()>>();

                *take = [this, take, tries]
                {
                    auto& desktop = juce::Desktop::getInstance();
                    int visible = 0;

                    for (int i = 0; i < desktop.getNumComponents(); ++i)
                    {
                        auto* w = desktop.getComponent (i);

                        if (w != nullptr && w->isVisible() && w->getPeer() != nullptr)
                            ++visible;
                    }

                    if (visible < 2 && ++*tries < 25)
                    {
                        // A popup that did not come up the first time is asked again rather
                        // than waited for: on the Mac runner the menu never appeared at all
                        // in five seconds, which is not slowness, it is the open not taking.
                        if ((*tries % 5) == 0)
                            component.showMenuForCapture();

                        juce::Timer::callAfterDelay (200, [take] { (*take)(); });
                        return;
                    }

                    const auto shot = component.captureOpenMenu();
                    const auto menuFile = file.getSiblingFile ("capture-menu-live.png");
                    menuFile.deleteFile();

                    if (auto menuStream = std::unique_ptr<juce::FileOutputStream> (menuFile.createOutputStream()))
                    {
                        juce::PNGImageFormat png;
                        png.writeImageToStream (shot.image, *menuStream);
                    }

                    if (shot.windows < 2)
                        std::printf ("{\"menuNeverOpened\": true, \"waitedMs\": %d}\n", 400 + 200 * *tries);

                    std::printf ("{\"menuLive\": \"%s\", \"windows\": %d, \"width\": %d, \"height\": %d}\n",
                                 menuFile.getFileName().toRawUTF8(), shot.windows,
                                 shot.image.getWidth(), shot.image.getHeight());
                    std::fflush (stdout);

                    stopTimer();
                    owner.quit();
                };

                juce::Timer::callAfterDelay (400, [take] { (*take)(); });

                return;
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
        bool menuCapture = false;
        bool menuShotTaken = false;
        std::unique_ptr<juce::DocumentWindow> menuWindow;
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
    std::unique_ptr<SoakRunner> soak;
    std::unique_ptr<ProofRunner> proof;
    std::unique_ptr<CueProofRunner> cueProof;
    std::unique_ptr<ModeProofRunner> modeProof;
    std::unique_ptr<DeckCaseRunner> deckProof;
    std::unique_ptr<DeviceProofRunner> deviceProof;
    std::unique_ptr<LoadTapProofRunner> loadTapProof;
    std::unique_ptr<NoDeviceProofRunner> noDeviceProof;
    std::unique_ptr<CuePadProofRunner> cuePadProof;
    std::unique_ptr<AnalysingProofRunner> analysingProof;
    std::unique_ptr<CueMarkProofRunner> cueMarkProof;
    std::unique_ptr<ResizeProofRunner> resizeProof;
    std::unique_ptr<LiveProofRunner> liveProof;
    std::unique_ptr<ExportProofRunner> exportProof;
    std::unique_ptr<RecordProofRunner> recordProof;
    std::unique_ptr<MidiFeedbackProofRunner> midiFeedbackProofRunner;
    std::unique_ptr<RestartProofRunner> restartProof;
    std::unique_ptr<JogBendProofRunner> jogBendProof;
    std::unique_ptr<DeviceChangeProofRunner> deviceChangeProof;
    std::unique_ptr<JogProofRunner> jogProofRunner;
    std::unique_ptr<GridProofRunner> gridProof;
    std::unique_ptr<CaptureRunner> capture;
};

} // namespace blendy

START_JUCE_APPLICATION (blendy::BlendyApplication)
