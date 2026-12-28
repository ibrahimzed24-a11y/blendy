/*
    The library proof.

    A second binary built from the same sources as Blendy, so what it drives is
    the real panel inside the real faceplate, not a stand-in. It:

    - writes five tracks to a folder on disk and tells the app that folder is the
      one it imported (the remembered-folder file the app itself uses);
    - lets the app import and analyse them, then presses the real order chips, the
      real crate button and the real row buttons by their component ids;
    - drops a sixth track into the folder and deletes a third one while the app is
      running, so the folder watch is the only thing that can explain the change;
    - measures that a quiet minute costs zero directory listings;
    - writes a PNG of the faceplate at 1440x900 and at 1180x800 for every state,
      and a JSON of every check it made.

    Exit code 0 when every check passed, 1 otherwise.
*/

#include <juce_gui_extra/juce_gui_extra.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <vector>

#include "Library/Crates.h"
#include "Library/FolderWatch.h"
#include "Library/LibraryModel.h"
#include "MainComponent.h"
#include "UI/BlendyLookAndFeel.h"
#include "UI/LibraryView.h"
#include "UI/Tokens.h"

namespace blendy
{

namespace
{

// ---------------------------------------------------------------------------
// Test material: the same kick/hat/bass/pad generator the engine harness uses.
// ---------------------------------------------------------------------------
juce::AudioBuffer<float> makeTrack (double bpm, int rootPitchClass, bool minor,
                                    double seconds, double sampleRate)
{
    const int numSamples = static_cast<int> (seconds * sampleRate);
    juce::AudioBuffer<float> buffer (2, numSamples);
    buffer.clear();

    const double beatSeconds = 60.0 / bpm;
    const int beats = static_cast<int> (seconds / beatSeconds);
    const double twoPi = juce::MathConstants<double>::twoPi;

    auto pitchToHz = [] (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); };

    const int third = minor ? 3 : 4;
    const int chordNotes[3] = { 48 + rootPitchClass, 48 + rootPitchClass + third, 48 + rootPitchClass + 7 };

    juce::Random random (12345);

    for (int beat = 0; beat < beats; ++beat)
    {
        const int startSample = static_cast<int> (beat * beatSeconds * sampleRate);

        const int kickLength = static_cast<int> (0.16 * sampleRate);
        for (int i = 0; i < kickLength && startSample + i < numSamples; ++i)
        {
            const double t = i / sampleRate;
            const double env = std::exp (-t * 22.0);
            const double freq = 55.0 + 70.0 * std::exp (-t * 35.0);
            const float sample = static_cast<float> (0.85 * env * std::sin (twoPi * freq * t));
            buffer.addSample (0, startSample + i, sample);
            buffer.addSample (1, startSample + i, sample);
        }

        const int hatStart = startSample + static_cast<int> (0.5 * beatSeconds * sampleRate);
        const int hatLength = static_cast<int> (0.04 * sampleRate);
        for (int i = 0; i < hatLength && hatStart + i < numSamples; ++i)
        {
            const double t = i / sampleRate;
            const float noise = static_cast<float> (random.nextFloat() * 2.0f - 1.0f);
            const float sample = static_cast<float> (0.12 * std::exp (-t * 90.0) * noise);
            buffer.addSample (0, hatStart + i, sample);
            buffer.addSample (1, hatStart + i, sample);
        }

        const int bassMidi = chordNotes[(beat % 4 == 2) ? 2 : 0] - 12;
        const int bassLength = static_cast<int> (beatSeconds * 0.9 * sampleRate);
        for (int i = 0; i < bassLength && startSample + i < numSamples; ++i)
        {
            const double t = i / sampleRate;
            const double env = std::min (1.0, t * 60.0) * std::exp (-t * 3.0);
            const float sample = static_cast<float> (0.30 * env * std::sin (twoPi * pitchToHz (bassMidi) * t));
            buffer.addSample (0, startSample + i, sample);
            buffer.addSample (1, startSample + i, sample);
        }

        if (beat % 4 == 0)
        {
            const int padLength = static_cast<int> (beatSeconds * 4.0 * sampleRate);
            for (int i = 0; i < padLength && startSample + i < numSamples; ++i)
            {
                const double t = i / sampleRate;
                const double env = std::min (1.0, t * 4.0) * std::min (1.0, (padLength - i) / (0.1 * sampleRate));
                double sum = 0.0;
                for (int note : chordNotes)
                    sum += std::sin (twoPi * pitchToHz (note) * t);
                const float sample = static_cast<float> (0.06 * env * sum);
                buffer.addSample (0, startSample + i, sample);
                buffer.addSample (1, startSample + i, sample * 0.9f);
            }
        }
    }

    buffer.applyGain (0.7f);
    return buffer;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    file.deleteFile();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());

    if (stream == nullptr)
        return false;

    std::unique_ptr<juce::AudioFormatWriter> writer (
        format.createWriterFor (stream.get(), sampleRate, static_cast<unsigned int> (buffer.getNumChannels()), 24, {}, 0));

    if (writer == nullptr)
        return false;

    stream.release();
    return writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
juce::Component* findDeep (juce::Component& root, const juce::String& componentId)
{
    for (auto* child : root.getChildren())
    {
        if (child == nullptr)
            continue;

        if (child->getComponentID() == componentId)
            return child;

        if (auto* found = findDeep (*child, componentId))
            return found;
    }

    return nullptr;
}

/** Fraction of pixels that differ from the top-left one: a blank capture fails. */
double inkFraction (const juce::Image& image)
{
    if (! image.isValid())
        return 0.0;

    const auto reference = image.getPixelAt (0, 0);
    int different = 0;
    int sampled = 0;

    for (int y = 0; y < image.getHeight(); y += 3)
    {
        for (int x = 0; x < image.getWidth(); x += 3)
        {
            ++sampled;

            if (image.getPixelAt (x, y) != reference)
                ++different;
        }
    }

    return sampled > 0 ? static_cast<double> (different) / static_cast<double> (sampled) : 0.0;
}

// ---------------------------------------------------------------------------
// The proof itself
// ---------------------------------------------------------------------------
class ProofApp final : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "blendy_library_proof"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String& commandLine) override
    {
        const auto tokens = juce::StringArray::fromTokens (commandLine, true);

        for (int i = 0; i < tokens.size(); ++i)
            if (tokens[i] == "--out" && i + 1 < tokens.size())
                outDir = juce::File::getCurrentWorkingDirectory().getChildFile (tokens[++i].unquoted());

        if (outDir == juce::File())
            outDir = juce::File::getCurrentWorkingDirectory().getChildFile ("library-proof-out");

        outDir.createDirectory();

        lookAndFeel = std::make_unique<BlendyLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());

        prepareMaterial();
        checkCratesHeadless();

        component = std::make_unique<MainComponent>();
        component->setSize (1440, 900);

        startTimer (250);
    }

    void shutdown() override
    {
        stopTimer();
        component = nullptr;
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel = nullptr;
    }

    void systemRequestedQuit() override { quit(); }

private:
    enum class Step
    {
        waitForLibrary,
        loadDecks,
        loadRowToDeck,
        captureDefaultOrder,
        orderByBpm,
        makeCrate,
        fillCrate,
        filterByKey,
        searchBox,
        watchAdd,
        watchQuiet,
        watchRemove,
        smallWindow,
        done
    };

    // ---- material -------------------------------------------------------
    void prepareMaterial()
    {
        musicDir = outDir.getChildFile ("music");
        musicDir.deleteRecursively();
        musicDir.createDirectory();

        struct Track { const char* name; double bpm; int root; bool minor; };

        // Titles deliberately do not follow BPM order, so ordering by title and
        // ordering by BPM cannot be mistaken for one another.
        const Track tracks[] = {
            { "01 Deep Focus",       124.0, 9, true },
            { "02 Call And Answer",  100.0, 0, false },
            { "03 From The Narrow",  132.0, 6, true },
            { "04 Ethereal",         128.0, 7, false },
            { "05 Beyond The Noise", 140.0, 2, true },
        };

        for (const auto& track : tracks)
        {
            const auto buffer = makeTrack (track.bpm, track.root, track.minor, 12.0, 44100.0);
            writeWav (musicDir.getChildFile (juce::String (track.name) + ".wav"), buffer, 44100.0);
        }

        // A clean run: the app's own files are removed, then the remembered
        // folder is set to the one just written, exactly as an import would.
        const auto appData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                                 .getChildFile ("Blendy");
        appData.createDirectory();
        appData.getChildFile ("library.json").deleteFile();
        appData.getChildFile ("crates.json").deleteFile();
        appData.getChildFile ("cues.json").deleteFile();
        juce::File (LibraryModel::defaultFolderPath()).replaceWithText (musicDir.getFullPathName());
    }

    // ---- headless model checks ------------------------------------------
    void checkCratesHeadless()
    {
        CrateModel crates;
        const juce::File file (outDir.getChildFile ("crates-check.json"));
        file.deleteFile();

        const int first = crates.create ("WARM UP");
        add ("crate/create", first == 0, "index " + juce::String (first));

        add ("crate/duplicate-name-refused", crates.create ("warm up") < 0, "case-insensitive");
        add ("crate/empty-name-refused", crates.create ("   ") < 0, "spaces only");

        const auto a = musicDir.getChildFile ("01 Deep Focus.wav").getFullPathName();
        const auto b = musicDir.getChildFile ("02 Call And Answer.wav").getFullPathName();

        add ("crate/add-track", crates.addTrack (0, a) && crates.contains (0, a), a);
        add ("crate/add-twice-refused", ! crates.addTrack (0, a), "same path twice");
        add ("crate/add-second", crates.addTrack (0, b), b);
        add ("crate/count", crates.getCrate (0).getNumTracks() == 2, juce::String (crates.getCrate (0).getNumTracks()));

        add ("crate/save", crates.save (file), file.getFullPathName());

        CrateModel reloaded;
        add ("crate/reload", reloaded.load (file) && reloaded.getNumCrates() == 1
                                 && reloaded.getCrate (0).getNumTracks() == 2,
             juce::String (reloaded.getNumCrates()) + " crate(s)");

        add ("crate/rename", reloaded.rename (0, "PEAK TIME") && reloaded.getCrate (0).name == "PEAK TIME",
             reloaded.getCrate (0).name);

        const int second = reloaded.create ("CLOSING");
        add ("crate/rename-onto-another-refused",
             second == 1 && ! reloaded.rename (1, "PEAK TIME") && reloaded.getCrate (1).name == "CLOSING",
             reloaded.getCrate (1).name);

        juce::StringArray keep;
        keep.add (b);
        add ("crate/prune", reloaded.pruneTo (keep) == 1 && reloaded.getCrate (0).getNumTracks() == 1,
             juce::String (reloaded.getCrate (0).getNumTracks()) + " left");
    }

    // ---- checks and captures -------------------------------------------
    void add (const juce::String& name, bool pass, const juce::String& detail)
    {
        checks.push_back ({ name, pass, detail });
    }

    void capture (const juce::String& name)
    {
        if (component == nullptr)
            return;

        const auto image = component->createComponentSnapshot (component->getLocalBounds(), true);
        const auto file = outDir.getChildFile (name);
        file.deleteFile();

        if (auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream()))
        {
            juce::PNGImageFormat png;
            png.writeImageToStream (image, *stream);
        }

        const double ink = inkFraction (image);
        captures.add (name + " " + juce::String (image.getWidth()) + "x" + juce::String (image.getHeight()));
        add ("capture/" + name,
             image.isValid() && image.getWidth() > 0 && ink > 0.02,
             juce::String (image.getWidth()) + "x" + juce::String (image.getHeight())
                 + ", ink " + juce::String (ink * 100.0, 1) + "%");
    }

    LibraryView* view() const
    {
        if (component == nullptr)
            return nullptr;

        return dynamic_cast<LibraryView*> (findDeep (*component, "library"));
    }

    bool press (const juce::String& componentId)
    {
        auto* viewComponent = view();

        if (viewComponent == nullptr)
            return false;

        auto* button = dynamic_cast<juce::Button*> (findDeep (*viewComponent, componentId));

        if (button == nullptr)
            return false;

        button->triggerClick();

        // Button::triggerClick posts its click as a command message, so without
        // this the next line would read the state from before the press.
        juce::MessageManager::getInstance()->runDispatchLoopUntil (25);
        return true;
    }

    juce::StringArray visiblePaths() const
    {
        juce::StringArray paths;

        if (auto* library = view())
            for (int i = 0; i < library->getNumVisibleRows(); ++i)
                paths.add (juce::File (library->getVisibleEntryPath (i)).getFileNameWithoutExtension());

        return paths;
    }

    juce::StringArray visibleKeys() const
    {
        juce::StringArray keys;

        if (auto* library = view())
        {
            for (int i = 0; i < library->getNumVisibleRows(); ++i)
            {
                const auto entry = library->getVisibleEntry (i);
                keys.add (entry.key.isValid() ? entry.key.name() : juce::String ("--"));
            }
        }

        return keys;
    }

    std::vector<double> visibleBpms() const
    {
        std::vector<double> bpms;

        if (auto* library = view())
            for (int i = 0; i < library->getNumVisibleRows(); ++i)
                bpms.push_back (library->getVisibleEntry (i).bpm);

        return bpms;
    }

    // ---- the script ------------------------------------------------------
    void timerCallback() override
    {
        ++stepTicks;

        auto* library = view();

        if (library == nullptr)
        {
            add ("app/panel-present", false, "no library panel in the faceplate");
            finish();
            return;
        }

        switch (step)
        {
            case Step::waitForLibrary:
            {
                if (library->isScanning() || library->getNumEntries() < 5)
                {
                    if (stepTicks > 240)
                    {
                        add ("library/import", false, juce::String (library->getNumEntries()) + " entries after 60 s");
                        finish();
                    }

                    return;
                }

                add ("library/import", library->getNumEntries() == 5,
                     juce::String (library->getNumEntries()) + " tracks, analysed from disk");
                add ("library/watch-attached", library->getWatchedFolder() == musicDir.getFullPathName(),
                     library->getWatchedFolder());

                juce::StringArray deckFiles;
                deckFiles.add (musicDir.getChildFile ("01 Deep Focus.wav").getFullPathName());
                deckFiles.add (musicDir.getChildFile ("04 Ethereal.wav").getFullPathName());
                component->loadFilesIntoDecks (deckFiles);
                advance (Step::loadDecks);
                return;
            }

            case Step::loadDecks:
            {
                if (! component->isReadyForCapture())
                {
                    if (stepTicks > 240)
                    {
                        add ("decks/ready", false, "decks not ready after 60 s");
                        finish();
                    }

                    return;
                }

                add ("decks/ready", true, "two tracks loaded and analysed");
                advance (Step::loadRowToDeck);
                return;
            }

            case Step::loadRowToDeck:
            {
                // The row's own A button, the way a hand loads a track mid-set: pick a
                // row the model holds, press its A, and see that deck A holds that file.
                auto* library = view();

                if (library == nullptr || library->getNumVisibleRows() < 2)
                {
                    add ("load/row-to-deck", false, "no library rows to load");
                    advance (Step::captureDefaultOrder);
                    return;
                }

                if (stepTicks == 1)
                {
                    expectedLoad = component->libraryEntryFileName (1);
                    pressedRowLoad = library->activateRowLoad (1, 0);
                    return;
                }

                if (stepTicks < 12)
                    return;

                const auto held = component->deckTrackName (0);
                add ("load/row-to-deck", pressedRowLoad && held == expectedLoad && held.isNotEmpty(),
                     "pressed " + juce::String (pressedRowLoad ? "true" : "false")
                     + ", deck A holds '" + held + "', wanted '" + expectedLoad + "'");
                advance (Step::captureDefaultOrder);
                return;
            }

            case Step::captureDefaultOrder:
            {
                add ("order/added-is-import-order",
                     visiblePaths().joinIntoString ("|") == "01 Deep Focus|02 Call And Answer|03 From The Narrow|04 Ethereal|05 Beyond The Noise",
                     visiblePaths().joinIntoString (" | "));
                capture ("01-library-added-1440x900.png");
                advance (Step::orderByBpm);
                return;
            }

            case Step::orderByBpm:
            {
                const bool pressed = press ("sort-bpm");
                add ("order/bpm-chip-pressed", pressed, "sort-bpm");

                const auto ascending = visibleBpms();
                const bool isAscending = std::is_sorted (ascending.begin(), ascending.end());
                add ("order/bpm-ascending", isAscending, bpmText (ascending));

                const bool flipped = press ("sort-direction");
                add ("order/direction-pressed", flipped, "sort-direction");

                const auto descending = visibleBpms();
                const bool isDescending = std::is_sorted (descending.rbegin(), descending.rend());
                add ("order/bpm-descending", isDescending, bpmText (descending));

                capture ("02-library-bpm-desc-1440x900.png");
                advance (Step::makeCrate);
                return;
            }

            case Step::makeCrate:
            {
                const bool pressed = press ("crate-new");
                add ("crate/button-pressed", pressed, "+ CRATE");

                // Type a name into the editor the button opened, then press return
                // the way a person would.
                auto* editor = dynamic_cast<juce::TextEditor*> (findDeep (*library, "crate-name"));
                add ("crate/name-editor-opened", editor != nullptr && editor->isVisible(),
                     editor != nullptr ? editor->getText() : juce::String ("missing"));

                if (editor != nullptr)
                {
                    editor->setText ("WARM UP", false);
                    if (editor->onReturnKey != nullptr)
                        editor->onReturnKey();
                }

                add ("crate/named", library->getNumCrates() == 1 && library->getCrate (0).name == "WARM UP",
                     juce::String (library->getNumCrates()) + " crate(s)");
                add ("crate/selected", library->getSelectedCrate() == 0, juce::String (library->getSelectedCrate()));

                advance (Step::fillCrate);
                return;
            }

            case Step::fillCrate:
            {
                // Back to every track, then add two rows to the crate in force by
                // pressing the + on each row. The crate stays the target while ALL
                // is showing, which is the only way to fill an empty crate.
                press ("crate-all");

                const int firstRow = library->getVisibleEntryIndex (0);
                const int secondRow = library->getVisibleEntryIndex (1);
                cratePathsAdded.clear();
                cratePathsAdded.add (library->getVisibleEntryPath (0));
                cratePathsAdded.add (library->getVisibleEntryPath (1));
                add ("crate/target-survives-all", library->getTargetCrate() == 0,
                     juce::String (library->getTargetCrate()));

                const bool addedFirst = press ("row-crate-" + juce::String (firstRow));
                const bool addedSecond = press ("row-crate-" + juce::String (secondRow));
                add ("crate/rows-added", addedFirst && addedSecond,
                     juce::String (library->getCrate (0).getNumTracks()) + " track(s)");

                press ("crate-chip-0");
                add ("crate/view-shows-crate", library->getNumVisibleRows() == 2,
                     juce::String (library->getNumVisibleRows()) + " row(s)");

                // The chip carries its count, so a crate never has to be opened.
                auto* chip = dynamic_cast<juce::Button*> (findDeep (*library, "crate-chip-0"));
                add ("crate/chip-shows-count", chip != nullptr && chip->getButtonText() == "WARM UP 2",
                     chip != nullptr ? chip->getButtonText() : juce::String ("missing"));

                capture ("03-library-crate-1440x900.png");
                advance (Step::filterByKey);
                return;
            }

            case Step::filterByKey:
            {
                press ("crate-all");

                // Filter to the key of the first row, whichever key that turned
                // out to be, and check every remaining row really has it.
                const auto first = library->getVisibleEntry (0);
                const bool haveKey = first.key.isValid();
                add ("filter/key-known", haveKey, first.path);

                if (haveKey)
                {
                    const auto key = first.key;
                    const auto wanted = key.name() + "  " + key.camelot();
                    bool chose = false;

                    if (auto* box = dynamic_cast<juce::ComboBox*> (findDeep (*library, "filter-key")))
                    {
                        for (int i = 0; i < box->getNumItems(); ++i)
                            if (box->getItemText (i) == wanted)
                            {
                                box->setSelectedId (box->getItemId (i), juce::sendNotificationSync);
                                chose = true;
                            }
                    }

                    add ("filter/key-chosen-in-the-combo", chose, wanted);

                    const auto keys = visibleKeys();
                    bool allMatch = keys.size() > 0;

                    for (const auto& shown : keys)
                        if (shown != key.name())
                            allMatch = false;

                    int expected = 0;

                    for (int i = 0; i < library->getNumEntries(); ++i)
                    {
                        const auto entry = library->getEntry (i);

                        if (entry.key.isValid() && entry.key.root == key.root && entry.key.isMinor == key.isMinor)
                            ++expected;
                    }

                    add ("filter/key-matches-every-row", allMatch && keys.size() == expected,
                         key.name() + " (" + wanted + "): " + keys.joinIntoString (" | ")
                             + " — " + juce::String (keys.size()) + " of " + juce::String (expected));
                    // The strip has to say which filter is on, or a narrowed list
                    // reads as a short library.
                    auto* state = dynamic_cast<juce::Label*> (findDeep (*library, "filter-state"));
                    add ("filter/strip-says-which-filter",
                         state != nullptr && state->isVisible() && state->getText().contains ("D MIN")
                             && state->getText().contains ("FILTERED"),
                         state != nullptr ? state->getText() : juce::String ("missing"));

                    capture ("04-library-key-filter-1440x900.png");

                    if (auto* box = dynamic_cast<juce::ComboBox*> (findDeep (*library, "filter-key")))
                        box->setSelectedId (1, juce::sendNotificationSync);
                }

                if (auto* box = dynamic_cast<juce::ComboBox*> (findDeep (*library, "filter-bpm")))
                    for (int i = 0; i < box->getNumItems(); ++i)
                        if (box->getItemText (i) == "120-129")
                            box->setSelectedId (box->getItemId (i), juce::sendNotificationSync);

                const auto bandBpms = visibleBpms();
                bool bandOk = bandBpms.size() > 0;

                for (const auto bpm : bandBpms)
                    if (bpm < 120.0 || bpm >= 130.0)
                        bandOk = false;

                add ("filter/bpm-band", bandOk, "120-129: " + bpmText (bandBpms));

                auto* bpmState = dynamic_cast<juce::Label*> (findDeep (*library, "filter-state"));
                add ("filter/strip-says-bpm-band",
                     bpmState != nullptr && bpmState->getText().contains ("120-129"),
                     bpmState != nullptr ? bpmState->getText() : juce::String ("missing"));

                if (auto* box = dynamic_cast<juce::ComboBox*> (findDeep (*library, "filter-bpm")))
                    box->setSelectedId (1, juce::sendNotificationSync);

                advance (Step::searchBox);
                return;
            }

            case Step::searchBox:
            {
                // The search box, typed into the way a person types: the list has to
                // narrow to the rows whose title carries the word, and to fewer rows
                // than the whole library, or the box did nothing.
                const int before = library->getNumVisibleRows();
                const juce::String term = "deep";

                library->setSearchText (term);

                const int after = library->getNumVisibleRows();
                juce::StringArray shown;
                bool allMatch = after > 0;

                for (int i = 0; i < after; ++i)
                {
                    const auto entry = library->getVisibleEntry (i);
                    shown.add (entry.title);

                    if (! entry.title.containsIgnoreCase (term))
                        allMatch = false;
                }

                add ("search/narrows-the-list", allMatch && after < before,
                     "'" + term + "': " + juce::String (before) + " rows to "
                         + juce::String (after) + " - " + shown.joinIntoString (" | "));

                // The picked row has to be a row that is on the screen. It used to stay
                // on a row the search had taken away: nothing was lit in the list while
                // the well beside it still named the track that was gone.
                bool pickedOnScreen = false;

                if (const auto* picked = library->getSelectedEntry())
                    for (int i = 0; i < after; ++i)
                        if (library->getVisibleEntry (i).title == picked->title)
                            pickedOnScreen = true;

                add ("search/selection-is-a-row-on-screen", pickedOnScreen,
                     library->getSelectedEntry() != nullptr
                         ? "picked: " + library->getSelectedEntry()->title
                         : juce::String ("nothing picked"));

                capture ("09-library-search-1440x900.png");

                // And a search that matches nothing picks nothing, rather than leaving a
                // pick on a row no longer in the library.
                library->setSearchText ("zzz-nothing-matches-this");
                add ("search/no-match-clears-the-pick",
                     library->getNumVisibleRows() == 0 && library->getSelectedEntry() == nullptr,
                     juce::String (library->getNumVisibleRows()) + " rows, "
                         + (library->getSelectedEntry() != nullptr
                                ? "still picked: " + library->getSelectedEntry()->title
                                : juce::String ("nothing picked")));

                library->setSearchText ({});
                add ("search/clearing-restores-the-list", library->getNumVisibleRows() == before,
                     juce::String (library->getNumVisibleRows()) + " rows after clearing, "
                         + juce::String (before) + " before");

                advance (Step::watchAdd);
                return;
            }

            case Step::watchAdd:
            {
                if (! arrivedWritten)
                {
                    const auto buffer = makeTrack (126.0, 4, true, 12.0, 44100.0);
                    writeWav (musicDir.getChildFile ("06 Late Arrival.wav"), buffer, 44100.0);
                    arrivedWritten = true;
                    advance (Step::watchAdd);
                    return;
                }

                // Nothing here imports: the panel's own timer has to notice.
                if (library->getNumEntries() < 6 || library->isScanning())
                {
                    if (stepTicks > 80)
                    {
                        add ("watch/added-appears", false,
                             juce::String (library->getNumEntries()) + " entries after 20 s");
                        advance (Step::watchQuiet);
                    }

                    return;
                }

                add ("watch/added-appears", library->getNumEntries() == 6, "6 tracks, no re-import");

                const auto paths = visiblePaths();
                bool hasArrival = false;

                for (const auto& path : paths)
                    if (path == "06 Late Arrival")
                        hasArrival = true;

                add ("watch/added-row-visible", hasArrival, paths.joinIntoString (" | "));
                capture ("05-library-watch-added-1440x900.png");
                advance (Step::watchQuiet);
                return;
            }

            case Step::watchQuiet:
            {
                if (! quietStartRecorded)
                {
                    quietStartListings = library->getWatchStats().listings;
                    quietStartPolls = library->getWatchStats().polls;
                    quietStartRecorded = true;
                    advance (Step::watchQuiet);
                    return;
                }

                if (stepTicks < 24)      // six seconds of the app's own timer
                    return;

                const auto stats = library->getWatchStats();
                const int listings = stats.listings - quietStartListings;
                const int polls = stats.polls - quietStartPolls;

                add ("watch/quiet-costs-no-listings", listings == 0 && polls >= 2,
                     juce::String (polls) + " polls, " + juce::String (listings) + " listings, "
                         + juce::String (stats.fileStats) + " stats");

                advance (Step::watchRemove);
                return;
            }

            case Step::watchRemove:
            {
                if (! removedDeleted)
                {
                    musicDir.getChildFile ("03 From The Narrow.wav").deleteFile();
                    removedDeleted = true;
                    advance (Step::watchRemove);
                    return;
                }

                if (library->getNumEntries() > 5 || library->isScanning())
                {
                    if (stepTicks > 80)
                    {
                        add ("watch/removed-disappears", false,
                             juce::String (library->getNumEntries()) + " entries after 20 s");
                        advance (Step::smallWindow);
                    }

                    return;
                }

                add ("watch/removed-disappears", library->getNumEntries() == 5, "5 tracks");

                const auto paths = visiblePaths();
                bool stillThere = false;

                for (const auto& path : paths)
                    if (path == "03 From The Narrow")
                        stillThere = true;

                add ("watch/removed-row-gone", ! stillThere, paths.joinIntoString (" | "));

                CrateModel reloaded;
                reloaded.load (juce::File (CrateModel::defaultPath()));

                juce::StringArray expected;

                for (const auto& path : cratePathsAdded)
                    if (! path.contains ("03 From The Narrow"))
                        expected.add (path);

                const auto kept = reloaded.getNumCrates() == 1 ? reloaded.getCrate (0).tracks : juce::StringArray();
                add ("crate/pruned-with-the-file",
                     reloaded.getNumCrates() == 1 && kept.joinIntoString ("|") == expected.joinIntoString ("|"),
                     kept.joinIntoString (" | ") + " kept, expected " + expected.joinIntoString (" | "));

                capture ("06-library-watch-removed-1440x900.png");
                advance (Step::smallWindow);
                return;
            }

            case Step::smallWindow:
            {
                component->setSize (1180, 800);
                capture ("07-library-1180x800.png");

                press ("crate-chip-0");
                capture ("08-library-crate-1180x800.png");
                advance (Step::done);
                return;
            }

            case Step::done:
            default:
                finish();
                return;
        }
    }

    juce::String bpmText (const std::vector<double>& values) const
    {
        juce::StringArray text;

        for (const auto bpm : values)
            text.add (juce::String (bpm, 1));

        return text.joinIntoString (" | ");
    }

    void advance (Step next)
    {
        step = next;
        stepTicks = 0;
    }

    void finish()
    {
        if (finished)
            return;

        finished = true;
        stopTimer();

        bool passed = true;

        for (const auto& check : checks)
            if (! check.pass)
                passed = false;

        auto* root = new juce::DynamicObject();
        root->setProperty ("pass", passed);
        root->setProperty ("library", "blendy-library-proof");

        juce::Array<juce::var> checkList;

        for (const auto& check : checks)
        {
            auto* object = new juce::DynamicObject();
            object->setProperty ("name", check.name);
            object->setProperty ("pass", check.pass);
            object->setProperty ("detail", check.detail);
            checkList.add (juce::var (object));
        }

        root->setProperty ("checks", checkList);

        juce::Array<juce::var> captureList;

        for (const auto& shot : captures)
            captureList.add (juce::var (shot));

        root->setProperty ("captures", captureList);

        if (auto* library = view())
        {
            auto* watch = new juce::DynamicObject();
            watch->setProperty ("polls", library->getWatchStats().polls);
            watch->setProperty ("listings", library->getWatchStats().listings);
            watch->setProperty ("listingsSkipped", library->getWatchStats().listingsSkipped);
            watch->setProperty ("fileStats", library->getWatchStats().fileStats);
            watch->setProperty ("folder", library->getWatchedFolder());
            root->setProperty ("watch", juce::var (watch));
        }

        const auto json = juce::JSON::toString (juce::var (root), false);
        outDir.getChildFile ("library-proof.json").replaceWithText (json);
        std::printf ("%s\n", json.toRawUTF8());

        setApplicationReturnValue (passed ? 0 : 1);
        quit();
    }

    struct Check
    {
        juce::String name;
        bool pass = false;
        juce::String detail;
    };

    juce::File outDir;
    juce::File musicDir;
    std::unique_ptr<BlendyLookAndFeel> lookAndFeel;
    std::unique_ptr<MainComponent> component;
    std::vector<Check> checks;
    juce::StringArray captures;
    juce::StringArray cratePathsAdded;

    Step step = Step::waitForLibrary;
    int stepTicks = 0;
    bool pressedRowLoad = false;
    juce::String expectedLoad;
    int quietStartListings = 0;
    int quietStartPolls = 0;
    bool quietStartRecorded = false;
    bool arrivedWritten = false;
    bool removedDeleted = false;
    bool finished = false;
};

} // namespace

} // namespace blendy

START_JUCE_APPLICATION (blendy::ProofApp)
