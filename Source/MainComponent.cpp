#include "MainComponent.h"
#include <initializer_list>

// Set from the CMake project version, so the header cannot claim a build the binary is
// not. The fallback is for any target compiled without the definition.
#ifndef BLENDY_BUILD_STRING
 #define BLENDY_BUILD_STRING "dev"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>

#if JUCE_MAC || JUCE_LINUX
 #include <sys/resource.h>
#elif JUCE_WINDOWS
 #include <windows.h>
 #include <psapi.h>
 #pragma comment(lib, "psapi.lib")
#endif

#include "Analysis/TrackAnalyzer.h"
#include "Diagnostics/TrailLog.h"
#include "Audio/DeckEcho.h"
#include "Audio/MasterReverb.h"
#include "UI/Tokens.h"

namespace blendy
{

bool MainComponent::proofRun = false;

namespace
{
/** The display settings popup: waveform style, colour scheme, zoom and grid.

    Every control applies the moment it changes, so the deck behind the popup shows
    the result while it is still open, which is the only way to choose a look.
*/
class DisplayPanel final : public juce::Component
{
public:
    DisplayPanel (std::function<void (int, int, double, bool)> onChanged,
                  std::function<void()> onClose,
                  std::function<void (int, int)> onTransitionChanged = {})
        : onTransition (std::move (onTransitionChanged)),
          onChange (std::move (onChanged)), onCloseRequested (std::move (onClose))
    {
        addAndMakeVisible (styleBox);
        styleBox.addItem ("FREQUENCY BANDS", 1);
        styleBox.addItem ("SINGLE OUTLINE", 2);
        styleBox.onChange = [this] { push(); };

        addAndMakeVisible (schemeBox);
        schemeBox.addItem ("EMBER", 1);
        schemeBox.addItem ("ICE", 2);
        schemeBox.addItem ("MONO", 3);
        schemeBox.onChange = [this] { push(); };

        addAndMakeVisible (zoomBox);
        zoomBox.addItem ("2 SECONDS", 1);
        zoomBox.addItem ("4 SECONDS", 2);
        zoomBox.addItem ("8 SECONDS", 3);
        zoomBox.addItem ("16 SECONDS", 4);
        zoomBox.addItem ("30 SECONDS", 5);
        zoomBox.onChange = [this] { push(); };

        addAndMakeVisible (gridToggle);
        gridToggle.setButtonText ("BEAT GRID");
        gridToggle.onClick = [this] { push(); };

        // What the middle column used to hold. Out of the interface, function intact:
        // the length and the type of the automatic transitions live here now.
        addAndMakeVisible (beatsBox);
        // Bars, not beats: this box and the BARS row on the faceplate are one setting,
        // and a panel that named it in beats while the row named it in bars showed
        // "8 BEATS" for a transition that was set to thirty-two bars.
        beatsBox.addItem ("4 BARS", 1);
        beatsBox.addItem ("16 BARS", 2);
        beatsBox.addItem ("32 BARS", 3);
        beatsBox.addItem ("64 BARS", 4);
        beatsBox.onChange = [this] { pushTransition(); };

        addAndMakeVisible (modeBox);
        modeBox.addItem ("FILTER WASH", 1);
        modeBox.addItem ("ECHO OUT", 2);
        modeBox.addItem ("TAPE DROP", 3);
        modeBox.addItem ("BASS SWAP", 4);
        modeBox.addItem ("CLUB TENSION", 5);
        modeBox.onChange = [this] { pushTransition(); };

        addAndMakeVisible (closeButton);
        closeButton.onClick = [this] { if (onCloseRequested != nullptr) onCloseRequested(); };

        setSize (320, 268);
    }

    /** Presses CLOSE the way a mouse does. */
    void closeForProof() { closeButton.triggerClick(); }

    /** Shows the current values without firing their handlers. */
    void setValues (int style, int scheme, double zoomSeconds, bool gridVisible,
                    int transitionBeats, int transitionMode)
    {
        styleBox.setSelectedId (style + 1, juce::dontSendNotification);
        schemeBox.setSelectedId (scheme + 1, juce::dontSendNotification);
        zoomBox.setSelectedId (zoomToId (zoomSeconds), juce::dontSendNotification);
        gridToggle.setToggleState (gridVisible, juce::dontSendNotification);
        beatsBox.setSelectedId (idForBeats (transitionBeats), juce::dontSendNotification);
        modeBox.setSelectedId (juce::jlimit (1, 5, transitionMode + 1), juce::dontSendNotification);
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff171a1e));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (juce::Colour (0xff2a2e34));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);

        g.setColour (juce::Colour (0xff9ba2ab));
        g.setFont (juce::Font (juce::FontOptions (11.0f)));
        g.drawText ("SETTINGS", 16, 10, 160, 16, juce::Justification::centredLeft);

        g.setColour (juce::Colour (0xff646b74));
        g.drawText ("WAVEFORM", 16, 46, 120, 14, juce::Justification::centredLeft);
        g.drawText ("COLOURS", 16, 84, 120, 14, juce::Justification::centredLeft);
        g.drawText ("ZOOM", 16, 122, 120, 14, juce::Justification::centredLeft);
        g.drawText ("TRANSITION LENGTH", 16, 198, 200, 14, juce::Justification::centredLeft);
        g.drawText ("TRANSITION TYPE", 16, 236, 200, 14, juce::Justification::centredLeft);
    }

    void resized() override
    {
        closeButton.setBounds (getWidth() - 78, 8, 62, 20);
        styleBox.setBounds (120, 42, getWidth() - 136, 22);
        schemeBox.setBounds (120, 80, getWidth() - 136, 22);
        zoomBox.setBounds (120, 118, getWidth() - 136, 22);
        // Its own row. It used to sit at 152, on top of the TRANSITION LENGTH caption,
        // which read as a checkbox drawn through another row's name.
        gridToggle.setBounds (120, 156, getWidth() - 136, 22);
        beatsBox.setBounds (120, 194, getWidth() - 136, 22);
        modeBox.setBounds (120, 232, getWidth() - 136, 22);
    }

    /** What the length box says, and the beats it stands for, so a proof can hold the
        panel against the row that shares the setting. */
    juce::String lengthText() const { return beatsBox.getText(); }
    int lengthBeats() const { return beatsForId (beatsBox.getSelectedId()); }

private:
    static int beatsForId (int id)
    {
        switch (id)
        {
            case 1: return 16;    // 4 bars
            case 2: return 64;    // 16 bars
            case 4: return 256;   // 64 bars
            default: return 128;  // 32 bars
        }
    }

    static int idForBeats (int beats)
    {
        if (beats <= 16) return 1;
        if (beats <= 64) return 2;
        if (beats <= 128) return 3;
        return 4;
    }

    static int zoomToId (double seconds)
    {
        if (seconds <= 2.0) return 1;
        if (seconds <= 4.0) return 2;
        if (seconds <= 8.0) return 3;
        if (seconds <= 16.0) return 4;
        return 5;
    }

    static double idToZoom (int id)
    {
        switch (id)
        {
            case 1: return 2.0;
            case 2: return 4.0;
            case 4: return 16.0;
            case 5: return 30.0;
            default: return 8.0;
        }
    }

    void push()
    {
        if (onChange != nullptr)
            onChange (styleBox.getSelectedId() - 1, schemeBox.getSelectedId() - 1,
                      idToZoom (zoomBox.getSelectedId()), gridToggle.getToggleState());
    }

    void pushTransition()
    {
        if (onTransition != nullptr)
            onTransition (beatsForId (beatsBox.getSelectedId()), modeBox.getSelectedId() - 1);
    }

    juce::ComboBox styleBox, schemeBox, zoomBox, beatsBox, modeBox;
    std::function<void (int, int)> onTransition;
    juce::ToggleButton gridToggle;
    juce::TextButton closeButton { "CLOSE" };
    std::function<void (int, int, double, bool)> onChange;
    std::function<void()> onCloseRequested;
};
} // namespace


using namespace tokens;

namespace
{
/** Minutes and seconds, for a position the user set by hand. */
juce::String clockText (double seconds)
{
    const int total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}
} // namespace

// ---------------------------------------------------------------------------
// Load job: decode, analyse, build peaks, then hand the finished track over.
// ---------------------------------------------------------------------------
class MainComponent::LoadJob final : public juce::Thread
{
public:
    LoadJob (int deckIndex, juce::File fileToLoad,
             std::function<void (int, Deck::LoadedTrack*)> onReadyToUse,
             std::function<void (int, const juce::String&)> onFailedToUse,
             std::function<void (float)> onProgressToUse = {})
        : juce::Thread ("blendy-load"),
          index (deckIndex),
          file (std::move (fileToLoad)),
          onReady (std::move (onReadyToUse)),
          onFailed (std::move (onFailedToUse)),
          onProgress (std::move (onProgressToUse))
    {
    }

    /** A load that has been replaced must not be applied, and its result must not
        be read after this object is gone. The token is shared with the message it
        posts, so a job that is deleted before its message runs leaves the message
        harmless instead of dangling. */
    void cancel() noexcept { cancelled->store (true, std::memory_order_relaxed); }
    bool isCancelled() const noexcept { return cancelled->load (std::memory_order_relaxed); }

    void run() override
    {
        // Nothing on this thread may throw out of it: an exception that leaves a
        // thread ends the process, and the file being decoded is the one thing
        // most likely to raise one.
        try
        {
            runLoad();
        }
        catch (const std::exception& error)
        {
            finishWithError ("CANNOT PLAY " + file.getFileName().toUpperCase() + ": " + error.what());
        }
        catch (...)
        {
            finishWithError ("CANNOT PLAY " + file.getFileName().toUpperCase() + ": UNKNOWN ERROR");
        }
    }

    void runLoad()
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
        {
            finishWithError ("CANNOT PLAY " + file.getFileName().toUpperCase() + ": UNREADABLE FORMAT");
            return;
        }

        const auto lengthSamples = static_cast<juce::int64> (reader->lengthInSamples);

        if (lengthSamples <= 0 || lengthSamples > static_cast<juce::int64> (reader->sampleRate * 60.0 * 30.0))
        {
            finishWithError ("CANNOT PLAY " + file.getFileName().toUpperCase() + ": LENGTH OUT OF RANGE");
            return;
        }

        auto loaded = std::make_unique<Deck::LoadedTrack>();
        loaded->audio = std::make_shared<juce::AudioBuffer<float>> (2, static_cast<int> (lengthSamples));
        loaded->audio->clear();

        if (! reader->read (loaded->audio.get(), 0, static_cast<int> (lengthSamples), 0, true, true))
        {
            finishWithError ("CANNOT PLAY " + file.getFileName().toUpperCase() + ": READ FAILED");
            return;
        }

        if (threadShouldExit())
            return;

        const double sampleRate = reader->sampleRate;

        // The deck shows the analyser's own frame count, so a long file moves instead of
        // sitting at zero. The reporter was handed in by the component, which owns the
        // deck and can post to the message thread.
        const auto analysis = TrackAnalyzer::analyse (*loaded->audio, sampleRate, onProgress);

        TrackInfo info;
        info.title = file.getFileNameWithoutExtension();
        info.filePath = file.getFullPathName();
        info.bpm = analysis.bpm;
        info.bpmConfidence = analysis.bpmConfidence;
        info.firstBeatSeconds = analysis.firstBeatSeconds;
        info.barPhaseBeats = analysis.barPhaseBeats;

        for (const auto& section : analysis.sections)
            info.sections.push_back ({ section.name, section.startBar, section.barCount });

        info.key = analysis.key;
        info.durationSeconds = static_cast<double> (lengthSamples) / sampleRate;

        // His rule: the analysis pass generates the hot cues, the first on the first
        // beat and then one every sixteen beats. Cue 8 is the mix-out marker the
        // queue follows, so the generated ones stop at cue 7.
        // The pads mark the song's sections first, then the grid fills whatever is left:
        // the waveform then reads the way the track is built, not as an even comb.
        for (const auto& cue : TrackAnalyzer::autoCuePointsForSections (analysis, info.durationSeconds,
                                                                       Deck::numCuePoints - 1))
        {
            info.autoCueSeconds.push_back (cue.seconds);
            info.autoCueSections.push_back (cue.section);
        }
        info.sampleRate = sampleRate;
        info.numChannels = loaded->audio->getNumChannels();
        loaded->info = info;

        // Peaks for the waveform.
        loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
        loaded->peaksMax.assign (Deck::numPeaks, 0.0f);

        const int numSamples = loaded->audio->getNumSamples();
        const int samplesPerPeak = juce::jmax (1, numSamples / Deck::numPeaks);

        for (int bucket = 0; bucket < Deck::numPeaks; ++bucket)
        {
            const int start = bucket * samplesPerPeak;
            const int count = juce::jmin (samplesPerPeak, numSamples - start);
            if (count <= 0)
                break;

            float lo = 0.0f, hi = 0.0f;
            for (int ch = 0; ch < loaded->audio->getNumChannels(); ++ch)
            {
                const auto range = loaded->audio->findMinMax (ch, start, count);
                lo = juce::jmin (lo, range.getStart());
                hi = juce::jmax (hi, range.getEnd());
            }

            loaded->peaksMin[static_cast<size_t> (bucket)] = lo;
            loaded->peaksMax[static_cast<size_t> (bucket)] = hi;
        }

        // The bands come from the decoded samples, not from a decoration: two
        // one-pole splits at 200 Hz and 2 kHz give low, mid and high, and each
        // bucket keeps the peak of its band.
        loaded->bandLow.assign (Deck::numPeaks, 0.0f);
        loaded->bandMid.assign (Deck::numPeaks, 0.0f);
        loaded->bandHigh.assign (Deck::numPeaks, 0.0f);

        {
            const auto sr = static_cast<float> (sampleRate);
            const float lowCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 200.0f / sr);
            const float midCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 2000.0f / sr);

            for (int ch = 0; ch < loaded->audio->getNumChannels(); ++ch)
            {
                const auto* samples = loaded->audio->getReadPointer (ch);
                float lowState = 0.0f;
                float midState = 0.0f;

                for (int i = 0; i < numSamples; ++i)
                {
                    const float x = samples[i];
                    lowState += lowCoeff * (x - lowState);
                    midState += midCoeff * (x - midState);

                    const float low = lowState;
                    const float mid = midState - lowState;
                    const float high = x - midState;

                    const auto bucket = static_cast<size_t> (juce::jmin (Deck::numPeaks - 1, i / samplesPerPeak));

                    loaded->bandLow[bucket] = juce::jmax (loaded->bandLow[bucket], std::abs (low));
                    loaded->bandMid[bucket] = juce::jmax (loaded->bandMid[bucket], std::abs (mid));
                    loaded->bandHigh[bucket] = juce::jmax (loaded->bandHigh[bucket], std::abs (high));
                }
            }
        }

        if (threadShouldExit())
            return;

        auto* raw = loaded.release();

        trail::write ("LOAD  decoded " + file.getFileName() + "  " + juce::String (lengthSamples) + " frames");

        // Copies, not `this`: this job can be deleted while the message is still
        // queued, and the message used to read the job's members when it ran.
        auto token = cancelled;
        auto ready = onReady;
        const int jobIndex = index;

        juce::MessageManager::callAsync ([token, ready, jobIndex, raw]
        {
            if (token->load (std::memory_order_relaxed) || ready == nullptr)
            {
                delete raw;
                return;
            }

            ready (jobIndex, raw);
        });
    }

private:
    void finishWithError (const juce::String& message)
    {
        trail::write ("LOAD  failed " + file.getFileName() + ": " + message);

        auto token = cancelled;
        auto failed = onFailed;
        const int jobIndex = index;

        juce::MessageManager::callAsync ([token, failed, jobIndex, message]
        {
            if (token->load (std::memory_order_relaxed) || failed == nullptr)
                return;

            failed (jobIndex, message);
        });
    }

    int index;
    juce::File file;
    std::function<void (int, Deck::LoadedTrack*)> onReady;
    std::function<void (int, const juce::String&)> onFailed;
    std::function<void (float)> onProgress;
    std::shared_ptr<std::atomic<bool>> cancelled { std::make_shared<std::atomic<bool>> (false) };
};

// ---------------------------------------------------------------------------
// Audio source bridge
// ---------------------------------------------------------------------------
void MixEngineSource::prepareToPlay (int samplesPerBlockExpected, double sampleRate)
{
    engine.prepare (sampleRate, samplesPerBlockExpected);
    buffer.setSize (2, samplesPerBlockExpected, false, true, true);
    cue.setSize (2, samplesPerBlockExpected, false, true, true);
    phones.setSize (2, samplesPerBlockExpected, false, true, true);
}

void MixEngineSource::releaseResources()
{
    buffer.setSize (0, 0);
    cue.setSize (0, 0);
    phones.setSize (0, 0);
}

void MixEngineSource::getNextAudioBlock (const juce::AudioSourceChannelInfo& info)
{
    if (info.buffer == nullptr || info.numSamples <= 0)
        return;

    // Nothing here allocates and nothing resizes. Every buffer this callback
    // touches was sized in prepareToPlay, and a device that hands over more frames
    // than it asked for is rendered in pieces of the prepared size. Growing the
    // mix buffer here used to be a stall on the audio thread, and the headphone
    // buffer and the engine's own buses past it were never grown at all, so a
    // larger block wrote past the end of three buffers.
    const int capacity = juce::jmin (buffer.getNumSamples(),
                                     juce::jmin (cue.getNumSamples(), phones.getNumSamples()));

    if (capacity <= 0)
    {
        info.clearActiveBufferRegion();
        return;
    }

    for (int done = 0; done < info.numSamples; done += capacity)
    {
        const int chunk = juce::jmin (capacity, info.numSamples - done);

        try
        {
            renderInto (info, done, chunk);
        }
        catch (...)
        {
            // A throw on the audio thread ends the process with no word, which is
            // exactly what happened tonight. Silence for one block and a line in
            // the trail beats disappearing.
            trail::write ("AUDIO  the callback threw at frame " + juce::String (done)
                          + " of " + juce::String (info.numSamples));
            info.buffer->clear (info.startSample + done, chunk);
        }
    }
}

void MixEngineSource::renderInto (const juce::AudioSourceChannelInfo& info, int offset, int numSamples)
{
    engine.render (buffer, cue, numSamples);

    {
        // The callback must never wait on a file operation. Hold the lock only
        // across the nonblocking FIFO write, not across the file close/flush.
        const juce::SpinLock::ScopedTryLockType lock (writerLock);
        if (lock.isLocked() && writer != nullptr)
        {
            if (writer->write (buffer.getArrayOfReadPointers(), numSamples))
                samplesWritten.fetch_add (numSamples, std::memory_order_relaxed);
            else
                droppedBlocks.fetch_add (1, std::memory_order_relaxed);
        }
    }

    const int deviceChannels = info.buffer->getNumChannels();
    const float phonesGain = juce::Decibels::decibelsToGain (engine.getPhonesLevelDb());

    MixEngine::routePhones (buffer, cue, phones, engine.getCueMix(), phonesGain,
                            engine.isSplitOutput(), engine.isAnyDeckCued(), numSamples);

    // The headphone bus is recorded as its own file: the cue path is proved by the
    // sound a pair of headphones would get, not by the engine's own flags.
    {
        const juce::SpinLock::ScopedTryLockType lock (writerLock);
        if (lock.isLocked() && phonesWriter != nullptr)
        {
            if (phonesWriter->write (phones.getArrayOfReadPointers(), numSamples))
                phonesSamplesWritten.fetch_add (numSamples, std::memory_order_relaxed);
            else
                phonesDroppedBlocks.fetch_add (1, std::memory_order_relaxed);
        }
    }

    // The headphones are on a second device: hand the cue mix over. It is a ring buffer
    // with a rate that steers itself, not a straight copy, because the two devices are
    // two clocks and a straight copy drifts a beat apart within the hour.
    if (auto* sink = cueSink.load (std::memory_order_acquire))
        sink->push (phones.getReadPointer (0), phones.getReadPointer (1), numSamples);

    // Four or more outputs: the master keeps its pair and the headphones take theirs.
    // Two outputs: the master goes out, unless split is on, in which case the master
    // takes the left channel and the cue mix the right. The channel writing itself lives
    // in the engine so the harness can measure it on a four-channel buffer; a device
    // cannot be made to have four outputs on a runner.
    juce::ignoreUnused (deviceChannels);

    MixEngine::writeToDevice (*info.buffer, info.startSample + offset, buffer, phones,
                             engine.getMasterOutputPair(), engine.getCueOutputPair(),
                             engine.isSplitOutput(),
                             cueSink.load (std::memory_order_relaxed) != nullptr);
}

// ---------------------------------------------------------------------------
// Main component
// ---------------------------------------------------------------------------
namespace
{

/** Where the app remembers what a DJ chose: which pair of the device's outputs carries
    what, and whether split is on. Kept per device name, so plugging an interface in does
    not overwrite what the laptop was set to. There was no settings file in the app at all
    before this. */
juce::PropertiesFile& outputSettings()
{
    static std::unique_ptr<juce::PropertiesFile> properties;

    if (properties == nullptr)
    {
        juce::PropertiesFile::Options options;
        options.applicationName = "Blendy";
        options.filenameSuffix = "settings";
        options.folderName = "Blendy";
        options.osxLibrarySubFolder = "Application Support";
        properties = std::make_unique<juce::PropertiesFile> (options);
    }

    return *properties;
}
/** Where the app keeps its files. A proof can point this somewhere of its own, which
    is what stops two proofs running at the same time from writing each other's cue
    store: the gate launches several in parallel and they were sharing one. */
juce::File blendyDataDirectory()
{
    const auto override = juce::SystemStats::getEnvironmentVariable ("BLENDY_DATA_DIR", {});

    if (override.isNotEmpty())
        return juce::File (override);

    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Blendy");
}
} // namespace

MainComponent::MainComponent()
{
    deckA = std::make_unique<DeckView> (0, "DECK A");
    deckB = std::make_unique<DeckView> (1, "DECK B");

    loadDisplaySettings();
    applyDisplaySettings();
    deckA->deck = &engine.deck (0);
    deckB->deck = &engine.deck (1);
    addAndMakeVisible (*deckA);
    addAndMakeVisible (*deckB);

    // The waveform strips belong to the decks but live in the window, so they are added
    // once here rather than on every layout pass.
    addAndMakeVisible (deckA->waveform());
    addAndMakeVisible (deckB->waveform());

    buildLabel.setText (juce::String ("build ") + BLENDY_BUILD_STRING,
                        juce::dontSendNotification);
    buildLabel.setFont (type::numericSm());
    buildLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    buildLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (buildLabel);

    wordmark.setText ("BLENDY", juce::dontSendNotification);
    wordmark.setFont (type::display());
    wordmark.setColour (juce::Label::textColourId, colour::textPrimary);
    addAndMakeVisible (wordmark);

    masterBpmLabel.setFont (type::numericLg());
    masterBpmLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    masterBpmLabel.setJustificationType (juce::Justification::centredRight);
    masterBpmLabel.setText ("--", juce::dontSendNotification);
    addAndMakeVisible (masterBpmLabel);

    transitionValueLabel.setFont (type::numericLg());
    transitionValueLabel.setColour (juce::Label::textColourId, colour::textPrimary);
    transitionValueLabel.setJustificationType (juce::Justification::centred);
    transitionValueLabel.setText ("IDLE", juce::dontSendNotification);
    addAndMakeVisible (transitionValueLabel);

    transitionStateLabel.setFont (type::label());
    transitionStateLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    addAndMakeVisible (transitionStateLabel);

    statusLabel.setFont (type::numericSm());
    statusLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    addAndMakeVisible (statusLabel);

    // The limiter's gain reduction, shown only while it is actually reducing:
    // a readout that says 0.0 all night is noise.
    limiterLabel.setFont (type::numericSm());
    limiterLabel.setColour (juce::Label::textColourId, colour::stateWarn);
    limiterLabel.setJustificationType (juce::Justification::centredRight);
    limiterLabel.setVisible (false);
    addAndMakeVisible (limiterLabel);

    transitionButton.setClickingTogglesState (false);
    transitionButton.onClick = [this]
    {
        engine.startTransition();
        setStatus ("TRANSITION ARMED, WAITING FOR THE PHRASE");
    };
    addAndMakeVisible (transitionButton);

    // Length is three visible choices rather than a dropdown: a DJ should be able
    // to read the transition length at a glance instead of opening a menu.
    for (auto* button : { &beats4, &beats8, &beats32, &beats16 })
    {
        button->setClickingTogglesState (true);
        button->setRadioGroupId (7001);
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        button->setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
        addAndMakeVisible (*button);
    }

    // Thirty-two bars is his length: it opens there, and the shorter blends stay available
    // without being the default. The control and the queue are set together: one knob, one
    // length, whether the transition is fired by hand or by the queue.
    // Four beats to a bar: 4, 16, 32 and 64 bars.
    beats32.setToggleState (true, juce::dontSendNotification);
    beats4.onClick = [this] { if (beats4.getToggleState()) applyTransitionBeats (16); };
    beats8.onClick = [this] { if (beats8.getToggleState()) applyTransitionBeats (64); };
    beats32.onClick = [this] { if (beats32.getToggleState()) applyTransitionBeats (128); };
    beats16.onClick = [this] { if (beats16.getToggleState()) applyTransitionBeats (256); };
    applyTransitionBeats (128);

    // His rule: a transition is phrase aligned at both ends, sixteen bars a phrase, and the
    // elements come out in stages rather than one macro moving everything at once. A proof
    // run keeps the bar's grid and the lane off, so a mode measurement stays a mode
    // measurement; the phrases and stages proofs measure the two behaviours themselves.
    // His answer, 25 Dec: thirty-two bars. At 124 BPM that is about sixty-two seconds, so a
    // press can wait that long for the phrase; the chip says which bar it is waiting for.
    engine.setPhraseBeats (proofRun ? 4 : 128);
    engine.setStagedRemoval (! proofRun);

    // His rule has the outgoing kick and bass running sixteen bars past the handover. A
    // proof run keeps the rack's own short effect tail, which is what the mode
    // measurements were written against.
    engine.setTailBars (proofRun ? 0 : 16);

    modeBox.addItem ("FILTER WASH", 1);
    modeBox.addItem ("ECHO OUT", 2);
    modeBox.addItem ("TAPE DROP", 3);
    modeBox.addItem ("BASS SWAP", 4);
    modeBox.addItem ("CLUB TENSION", 5);
    modeBox.setSelectedId (1, juce::dontSendNotification);
    modeBox.onChange = [this] { applyTransitionMode (modeBox.getSelectedId() - 1); };
    addAndMakeVisible (modeBox);

    for (auto* label : { &crossfaderLabel, &beatsLabel, &modeLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textSecondary);
        addAndMakeVisible (*label);
    }

    cueMixSlider.setRange (0.0, 1.0, 0.01);
    cueMixSlider.setValue (0.0, juce::dontSendNotification);
    cueMixSlider.setDoubleClickReturnValue (true, 0.0);
    cueMixSlider.onValueChange = [this] { engine.setCueMix (static_cast<float> (cueMixSlider.getValue())); };
    addAndMakeVisible (cueMixSlider);

    phonesSlider.setRange (-60.0, 6.0, 0.5);
    phonesSlider.setValue (0.0, juce::dontSendNotification);
    phonesSlider.setDoubleClickReturnValue (true, 0.0);
    phonesSlider.onValueChange = [this] { engine.setPhonesLevelDb (static_cast<float> (phonesSlider.getValue())); };
    addAndMakeVisible (phonesSlider);

    // The master level: the knob the room hears, in front of the limiter.
    masterSlider.setRange (0.0, 1.5, 0.01);
    masterSlider.setValue (1.0, juce::dontSendNotification);
    masterSlider.setDoubleClickReturnValue (true, 1.0);
    masterSlider.onValueChange = [this]
    {
        engine.setMasterGain (static_cast<float> (masterSlider.getValue()));
        masterLabel.setText (juce::String (juce::roundToInt (masterSlider.getValue() * 100.0)) + "%",
                             juce::dontSendNotification);
    };
    addAndMakeVisible (masterSlider);

    splitButton.setClickingTogglesState (true);
    splitButton.setToggleState (true, juce::dontSendNotification);
    splitButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    splitButton.setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
    crossfaderEnableButton.setClickingTogglesState (true);
    crossfaderEnableButton.setToggleState (true, juce::dontSendNotification);
    crossfaderEnableButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    crossfaderEnableButton.setTooltip ("The crossfader in the path, or out of it");
    crossfaderEnableButton.onClick = [this]
    {
        const bool on = crossfaderEnableButton.getToggleState();
        engine.setCrossfaderEnabled (on);
        crossfader.setEnabled (on);
        setStatus (on ? "CROSSFADER IN THE MIX" : "CROSSFADER OFF, BOTH DECKS AT UNITY");
    };
    addAndMakeVisible (crossfaderEnableButton);

    splitButton.onClick = [this]
    {
        engine.setSplitOutput (splitButton.getToggleState());
        setStatus (splitButton.getToggleState() ? "SPLIT: MASTER LEFT, CUE RIGHT"
                                                : "SPLIT OFF: MASTER ONLY ON THIS OUTPUT");
    };
    addAndMakeVisible (splitButton);

    for (auto* label : { &midiDevicesLabel, &midiLastLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textTertiary);
        label->setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (*label);
    }

    updateMidiStatusLabels();

    for (auto* label : { &cueMixLabel, &phonesLabel, &masterLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textSecondary);
        addAndMakeVisible (*label);
    }

    crossfader.setRange (0.0, 1.0, 0.001);
    crossfader.setValue (0.0, juce::dontSendNotification);
    crossfader.setDoubleClickReturnValue (true, 0.5);
    crossfader.onValueChange = [this]
    {
        if (engine.getTransitionState() == MixEngine::TransitionState::idle)
            engine.setCrossfader (static_cast<float> (crossfader.getValue()));
    };
    addAndMakeVisible (crossfader);

    deckA->onLoad = [this] { requestLoad (0); };
    deckB->onLoad = [this] { requestLoad (1); };

    deckA->onGridNudge = [this] (int direction) { nudgeGrid (0, direction); };
    deckB->onGridNudge = [this] (int direction) { nudgeGrid (1, direction); };
    deckA->onBarPhaseShift = [this] (int direction) { shiftBarPhase (0, direction); };
    deckB->onBarPhaseShift = [this] (int direction) { shiftBarPhase (1, direction); };

    deckA->onDeckFxChanged = [this] (float mix) { engine.setDeckEchoMix (0, mix); };
    deckB->onDeckFxChanged = [this] (float mix) { engine.setDeckEchoMix (1, mix); };

    deckA->onEject = [this] { ejectDeck (0); };
    deckB->onEject = [this] { ejectDeck (1); };

    deckA->onFileDropped = [this] (const juce::File& file) { loadIntoDeck (0, file); };
    deckB->onFileDropped = [this] (const juce::File& file) { loadIntoDeck (1, file); };

    deckA->onPlayPause = [this] (bool play) { startDeck (0, play); };
    deckB->onPlayPause = [this] (bool play) { startDeck (1, play); };

    deckA->onSync = [this] { applySync (0); };
    deckB->onSync = [this] { applySync (1); };

    deckA->onCuePressed = [this] (int pad, bool alt) { handleCue (0, pad, alt); };
    deckB->onCuePressed = [this] (int pad, bool alt) { handleCue (1, pad, alt); };
    deckA->onLoopSet = [this] (int beats) { handleLoop (0, beats); };
    deckB->onLoopSet = [this] (int beats) { handleLoop (1, beats); };
    deckA->onLoopOff = [this] { handleLoopOff (0); };
    deckB->onLoopOff = [this] { handleLoopOff (1); };
    deckA->onLoopIn = [this] { handleLoopIn (0); };
    deckB->onLoopIn = [this] { handleLoopIn (1); };
    deckA->onLoopOut = [this] { handleLoopOut (0); };
    deckB->onLoopOut = [this] { handleLoopOut (1); };
    deckA->onLoopScale = [this] (double factor) { handleLoopScale (0, factor); };
    deckB->onLoopScale = [this] (double factor) { handleLoopScale (1, factor); };
    deckA->onBeatJump = [this] (int direction) { handleBeatJump (0, direction); };
    deckB->onBeatJump = [this] (int direction) { handleBeatJump (1, direction); };

    deckA->onEqChanged = [this] (int band, float db) { engine.deck (0).setEqDb (band, db); };
    deckB->onEqChanged = [this] (int band, float db) { engine.deck (1).setEqDb (band, db); };

    deckA->onFilterChanged = [this] (float amount) { engine.deck (0).setFilterAmount (amount); };
    deckB->onFilterChanged = [this] (float amount) { engine.deck (1).setFilterAmount (amount); };
    deckA->onPflToggled = [this] (bool on) { engine.setDeckCue (0, on); };
    deckB->onPflToggled = [this] (bool on) { engine.setDeckCue (1, on); };
    deckA->onTrimChanged = [this] (float db) { engine.deck (0).setTrimDb (db); };
    deckB->onTrimChanged = [this] (float db) { engine.deck (1).setTrimDb (db); };

    deckA->onGainChanged = [this] (float db) { engine.deck (0).setGainDb (db); };
    deckB->onGainChanged = [this] (float db) { engine.deck (1).setGainDb (db); };

    recordButton.setClickingTogglesState (true);
    recordButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    recordButton.setColour (juce::TextButton::buttonOnColourId, colour::accentSignal);
    recordButton.getProperties().set ("loud", true);
    recordButton.onClick = [this]
    {
        if (recordButton.getToggleState())
            startRecording();
        else
            stopRecording();
    };
    addAndMakeVisible (recordButton);

    revealButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    revealButton.onClick = [this]
    {
        const juce::File folder (recordingFolder());

        if (folder.isDirectory() && folder.getNumberOfChildFiles (juce::File::findFiles, "*.wav") > 0)
        {
            folder.revealToUser();
            setStatus ("SHOWING " + folder.getFullPathName().toUpperCase());
        }
        else
        {
            const juce::File fallback (recordingFallbackFolder());

            if (fallback.isDirectory() && fallback.getNumberOfChildFiles (juce::File::findFiles, "*.wav") > 0)
            {
                fallback.revealToUser();
                setStatus ("SHOWING " + fallback.getFullPathName().toUpperCase());
            }
            else
            {
                setStatus ("NOTHING RECORDED YET  " + folder.getFullPathName().toUpperCase(), true);
            }
        }
    };
    addAndMakeVisible (revealButton);

    displayButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    displayButton.onClick = [this] { showDisplaySettings(); };
    addAndMakeVisible (displayButton);

    midiLearnButton.setClickingTogglesState (true);
    midiLearnButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    midiLearnButton.onClick = [this]
    {
        midiLearnArmed = midiLearnButton.getToggleState();

        if (! midiLearnArmed)
        {
            setStatus ("MIDI LEARN OFF");
            return;
        }

        if (midiDeviceNames.isEmpty())
            setStatus ("MIDI LEARN: NO CONTROLLER FOUND", true);
        else
            setStatus ("MIDI LEARN: MOVE A CONTROL ON " + midiDeviceNames.joinIntoString (", ").toUpperCase());
    };
    addAndMakeVisible (midiLearnButton);

    populateMidiTargets();
    midiTargetBox.setColour (juce::ComboBox::backgroundColourId, colour::surfaceRaised);
    midiTargetBox.setColour (juce::ComboBox::outlineColourId, colour::lineHairline);
    midiTargetBox.setColour (juce::ComboBox::textColourId, colour::textSecondary);

    // The box is what the next learn binds to, and picking a control in it used to do
    // nothing at all: no line, no word, nothing to say the choice had landed. It says
    // which control the next message will be bound to, which is the one thing a
    // performer needs to know before he touches the controller.
    midiTargetBox.onChange = [this]
    {
        const auto target = selectedMidiTarget();
        setStatus (target.isValid() ? "MIDI LEARN TARGET: " + target.name()
                                    : juce::String ("MIDI LEARN: CHOOSE A CONTROL IN THE LIST"),
                   ! target.isValid());
    };
    addAndMakeVisible (midiTargetBox);

    libraryView = std::make_unique<LibraryView> (libraryModel, libraryScanner);
    addAndMakeVisible (*libraryView);

    libraryCacheFile = juce::File (LibraryModel::defaultCachePath());
    libraryModel.loadCache (libraryCacheFile);
    libraryView->refresh();

    libraryView->onImportFolder = [this]
    {
        auto chooser = std::make_shared<juce::FileChooser> ("Choose a folder of music",
                                                            juce::File::getSpecialLocation (juce::File::userMusicDirectory),
                                                            juce::String());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this, chooser] (const juce::FileChooser& fc)
                              {
                                  const auto folder = fc.getResult();

                                  if (folder.isDirectory())
                                  {
                                      libraryFolderFile.replaceWithText (folder.getFullPathName());
                                      importFolder (folder);
                                  }
                              });
    };

    libraryView->onLoadRequested = [this] (int index, int deck) { loadFromLibrary (index, deck); };
    libraryView->onSelectionChanged = [this] (const LibraryEntry* entry) { previewWell.setEntry (entry); };
    // The library was refreshed before this callback existed, so the well is filled
    // once here rather than waiting for a click that may never come.
    previewWell.setEntry (libraryView->getSelectedEntry());
    addAndMakeVisible (previewWell);

    queueView = std::make_unique<QueueView> (queue);
    addChildComponent (*queueView);

    fxView = std::make_unique<FxView>();
    addChildComponent (*fxView);

    fxView->setDivision (engine.getEchoDivision());
    fxView->setEchoMix (engine.getEchoMix());
    fxView->setFeedback (engine.getEchoFeedback());
    fxView->setDecaySeconds (engine.getReverbDecay());
    fxView->setReverbMix (engine.getReverbMix());
    fxView->onDivisionChanged = [this] (int division) { engine.setEchoDivision (division); };
    fxView->onEchoMixChanged = [this] (float mix) { engine.setEchoMix (mix); };
    fxView->onFeedbackChanged = [this] (float feedback) { engine.setEchoFeedback (feedback); };
    fxView->onTap = [this]
    {
        const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        tapTempo.tap (now);

        // The times the handler itself saw. The tap proof checks the tempo the app
        // worked out against these intervals, so a slow message loop shows up as a
        // slow tap rather than as a wrong number.
        recentTapSeconds.push_back (now);

        if (recentTapSeconds.size() > 16)
            recentTapSeconds.erase (recentTapSeconds.begin());

        if (! tapTempo.hasTempo())
        {
            setStatus ("TAP AGAIN TO SET THE ECHO TEMPO");
            return;
        }

        const double bpm = tapTempo.getBpm();
        engine.setEchoTempoOverride (bpm);
        fxView->setTapTempo (bpm, true);
        setStatus ("ECHO TEMPO TAPPED: " + juce::String (bpm, 1) + " BPM");
    };
    fxView->onTapCleared = [this]
    {
        tapTempo.reset();
        engine.setEchoTempoOverride (0.0);
        fxView->setTapTempo (0.0, false);
        setStatus ("ECHO TEMPO FOLLOWS THE DECK");
    };
    fxView->onDecayChanged = [this] (float seconds) { engine.setReverbDecay (seconds); };
    fxView->onReverbMixChanged = [this] (float mix) { engine.setReverbMix (mix); };
    fxView->onCueFxToggled = [this] (bool on)
    {
        engine.setCueEffectsEnabled (on);
        setStatus (on ? "EFFECTS IN THE HEADPHONES TOO" : "EFFECTS ON THE MASTER ONLY");
    };
    fxView->setCueFx (engine.isCueEffectsEnabled());

    // The panel's own state line, so the queue is still readable while another tab
    // is open.
    panelStatusLabel.setFont (type::label());
    panelStatusLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    addAndMakeVisible (panelStatusLabel);

    for (auto* tab : { &libraryTab, &queueTab, &fxTab })
    {
        tab->setClickingTogglesState (true);
        tab->setRadioGroupId (9300);
        tab->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        tab->setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
        addAndMakeVisible (*tab);
    }

    libraryTab.setToggleState (true, juce::dontSendNotification);
    libraryTab.onClick = [this] { if (libraryTab.getToggleState()) showTab (0); };
    queueTab.onClick = [this] { if (queueTab.getToggleState()) showTab (1); };
    fxTab.onClick = [this] { if (fxTab.getToggleState()) showTab (2); };

    queueView->onAdd = [this] { addSelectedToQueue(); };
    queueView->onStart = [this] { startAutoMix(); };
    queueView->onStop = [this] { stopAutoMix(); };
    queueView->onMixOut = [this] { setQueueMixOut(); };
    queueView->onBeats = [this] (int beats) { applyTransitionBeats (beats); };

    libraryView->onScanFinished = [this]
    {
        libraryModel.saveCache (libraryCacheFile);
        const int total = libraryModel.getNumEntries();
        setStatus (juce::String (total) + (total == 1 ? " TRACK" : " TRACKS") + " IN THE LIBRARY");
    };

    deckA->onLibraryDropped = [this] (int index) { loadFromLibrary (index, 0); };
    deckB->onLibraryDropped = [this] (int index) { loadFromLibrary (index, 1); };

    cueFile = blendyDataDirectory().getChildFile ("cues.json");
    cueFile.getParentDirectory().createDirectory();
    loadCueData();

    gridFile = cueFile.getSiblingFile ("grid.json");
    loadGridData();

    // The folder is chosen once. It is remembered here and scanned at launch, so
    // the library is there before anything is clicked.
    libraryFolderFile = cueFile.getSiblingFile ("library-folder.txt");

    {
        const auto remembered = libraryFolderFile.existsAsFile()
                                ? libraryFolderFile.loadFileAsString().trim()
                                : juce::String();
        const juce::File rememberedFolder (remembered);

        if (remembered.isNotEmpty() && rememberedFolder.isDirectory())
            importFolder (rememberedFolder);
    }

    // Audio device: opened through openAudioDevice, which the selector also uses.
    audioDeviceBox.setColour (juce::ComboBox::backgroundColourId, colour::surfaceRaised);
    audioDeviceBox.setColour (juce::ComboBox::outlineColourId, colour::lineHairline);
    audioDeviceBox.setColour (juce::ComboBox::textColourId, colour::textSecondary);
    audioDeviceBox.setColour (juce::ComboBox::arrowColourId, colour::textTertiary);
    audioDeviceBox.onChange = [this]
    {
        const int id = audioDeviceBox.getSelectedId();

        // A choice he made by hand is not overruled by a controller appearing later.
        devicePinnedByUser = id > 1;
        openAudioDevice (id <= 1 ? juce::String() : audioDeviceBox.getText());
        refreshAudioDevices();
    };
    addAndMakeVisible (audioDeviceBox);

    // Which pair carries what, in words. The device box says where the sound goes; this
    // says which half of it is the master and which is the cue, which is the first thing
    // a DJ with an interface looks for.
    outputPairBox.setColour (juce::ComboBox::backgroundColourId, colour::surfaceRaised);
    outputPairBox.setColour (juce::ComboBox::outlineColourId, colour::lineHairline);
    outputPairBox.setColour (juce::ComboBox::textColourId, colour::textSecondary);
    outputPairBox.setColour (juce::ComboBox::arrowColourId, colour::textTertiary);
    outputPairBox.onChange = [this]
    {
        const int id = outputPairBox.getSelectedId();
        auto* device = deviceManager.getCurrentAudioDevice();
        const int outputs = device != nullptr ? device->getActiveOutputChannels().countNumberOfSetBits() : 0;

        if (outputs >= 4)
        {
            // Two pairs: item 2 is the swapped one.
            engine.setOutputPairs (id == 2 ? 1 : 0, id == 2 ? 0 : 1);
        }
        else
        {
            engine.setSplitOutput (true);
        }

        saveOutputPairs();
        refreshOutputPairs();
    };
    addAndMakeVisible (outputPairBox);

    // ---- the headphones on their own device ---------------------------------
    // Two devices are how a DJ works: the master in the room, the cue in the headphones,
    // and nothing to set up on the system side. The box names the second device; when
    // there is only one, it says SAME DEVICE and is greyed rather than gone, because a
    // control that disappears reads as a feature that was removed.
    cueDeviceBox.setColour (juce::ComboBox::backgroundColourId, colour::surfaceRaised);
    cueDeviceBox.setColour (juce::ComboBox::outlineColourId, colour::lineHairline);
    cueDeviceBox.setColour (juce::ComboBox::textColourId, colour::textSecondary);
    cueDeviceBox.setColour (juce::ComboBox::arrowColourId, colour::textTertiary);
    cueDeviceBox.setTooltip ("Where the headphones are. SAME DEVICE puts the cue on the "
                             "master's own cue pair; a second device gives the cue its own "
                             "clock, which is how the two stay together for hours.");
    cueDeviceBox.onChange = [this]
    {
        const int id = cueDeviceBox.getSelectedId();
        openCueDevice (id <= 1 ? juce::String() : cueDeviceBox.getText().fromFirstOccurrenceOf ("CUE  ", false, false));
        refreshCueDevices();
    };
    addAndMakeVisible (cueDeviceBox);

    deviceManager.addChangeListener (this);

    openAudioDevice ({});
    refreshAudioDevices();
    refreshCueDevices();

    setUpMidi();

    startTimerHz (30);
}

void MainComponent::showMenuForCapture()
{
    // The transition mode list: it is on the faceplate at every size, and its selected
    // item is ticked, which is the thing the picture has to show.
    modeBox.showPopup();
}

MainComponent::MenuShot MainComponent::captureOpenMenu()
{
    MenuShot shot;
    shot.image = juce::Image (juce::Image::ARGB, juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);

    juce::Graphics g (shot.image);
    const auto origin = getScreenPosition();

    // Every window this process has on screen, drawn where it is: the faceplate and the
    // open menu, in the order they are stacked.
    auto& desktop = juce::Desktop::getInstance();

    for (int i = 0; i < desktop.getNumComponents(); ++i)
    {
        auto* window = desktop.getComponent (i);

        if (window == nullptr || ! window->isVisible() || window->getPeer() == nullptr)
            continue;

        auto position = window->getScreenPosition() - origin;

        // On a headless runner every window reports the same screen origin, so the popup
        // was drawn in the corner over the wordmark instead of under the control it opens
        // from. When the positions carry no information, the popup hangs from the box that
        // owns it, which is where a person sees it.
        if (! window->isParentOf (this) && position.isOrigin())
            position = modeBox.getBounds().getBottomLeft();

        // The faceplate's window is clamped to whatever display the machine reports, and
        // on a headless runner that display is smaller than the design size: snapshotting
        // the window drew a hundred pixel strip of faceplate and left the rest of the
        // picture white, while the count still said two windows. The faceplate is taken
        // from the component at its design size instead, which is the thing being shown.
        juce::Image image;

        if (window->isParentOf (this))
            image = createComponentSnapshot (getLocalBounds(), true);
        else
            image = window->createComponentSnapshot (window->getLocalBounds(), true);

        if (image.isValid())
        {
            g.drawImageAt (image, position.x, position.y);
            ++shot.windows;
        }
    }

    return shot;
}

juce::Colour MainComponent::transitionPluginColour() const
{
    switch (currentTransitionMode)
    {
        case 0: return colour::pluginFilter;   // FILTER WASH
        case 1: return colour::pluginEcho;     // ECHO OUT
        case 2: return colour::pluginReverb;   // TAPE DROP
        case 3: return colour::pluginBass;     // BASS SWAP
        default: return colour::pluginFilter;  // CLUB TENSION
    }
}

juce::String MainComponent::transitionPluginName() const
{
    switch (currentTransitionMode)
    {
        case 0: return "Filter Sweep";
        case 1: return "Echo Out";
        case 2: return "Tape Drop";
        case 3: return "Bass Swap";
        default: return "Club Tension";
    }
}

void MainComponent::applyTransitionMode (int mode)
{
    currentTransitionMode = juce::jlimit (0, 4, mode);
    engine.setRackMode (currentTransitionMode);
    modeBox.setSelectedId (currentTransitionMode + 1, juce::dontSendNotification);
}

void MainComponent::applyTransitionBeats (int beats)
{
    currentTransitionBeats = beats;
    engine.setTransitionBeats (beats);
    queue.setTransitionBeats (beats);

    if (queueView != nullptr)
        queueView->setLengthDisplay (beats);
}

MainComponent::~MainComponent()
{
    stopTimer();

    deviceManager.removeChangeListener (this);
    deviceManager.removeAudioCallback (&sourcePlayer);

    // The cue device is stopped before the feed it reads from goes away: a callback left
    // on a manager during teardown reads a member that has already been destroyed.
    closeCueDevice();
    if (cueOutput != nullptr)
        cueOutput.reset();

    if (recorderWriter != nullptr)
        stopRecording();

    recorderThread.stopThread (2000);
    sourcePlayer.setSource (nullptr);

    if (loadJobA != nullptr)
        loadJobA->stopThread (2000);
    if (loadJobB != nullptr)
        loadJobB->stopThread (2000);

    for (auto& job : retiredJobs)
    {
        if (job != nullptr)
        {
            job->cancel();
            job->signalThreadShouldExit();
            job->stopThread (2000);
        }
    }

    retiredJobs.clear();

    trail::write ("QUIT  Blendy closed");
}

std::array<double, Deck::numCuePoints> MainComponent::cuesFor (const juce::String& path) const
{
    std::array<double, Deck::numCuePoints> cues;
    cues.fill (-1.0);

    if (auto* object = cueStore.getDynamicObject())
    {
        const auto value = object->getProperty (juce::Identifier (path));
        if (value.isArray())
        {
            const auto* array = value.getArray();
            for (int i = 0; i < Deck::numCuePoints && i < array->size(); ++i)
                cues[static_cast<size_t> (i)] = static_cast<double> ((*array)[i]);
        }
    }

    return cues;
}

void MainComponent::storeCue (const juce::String& path, int pad, double seconds)
{
    auto* object = cueStore.getDynamicObject();
    if (object == nullptr)
        return;

    auto cues = cuesFor (path);
    cues[static_cast<size_t> (pad)] = seconds;

    juce::Array<juce::var> values;
    for (int i = 0; i < Deck::numCuePoints; ++i)
        values.add (cues[static_cast<size_t> (i)]);

    object->setProperty (juce::Identifier (path), values);
    saveCueData();
}

std::array<double, Deck::numCuePoints> MainComponent::applyAutoCues (const TrackInfo& info)
{
    auto cues = cuesFor (info.filePath);
    bool changed = false;

    for (size_t pad = 0; pad < info.autoCueSeconds.size() && pad < cues.size(); ++pad)
    {
        // A cue he set by hand stays where he put it: the generated one only fills
        // an empty pad.
        if (cues[pad] >= 0.0)
            continue;

        const double seconds = info.autoCueSeconds[pad];

        if (seconds >= 0.0)
        {
            cues[pad] = seconds;
            changed = true;
        }
    }

    if (changed)
    {
        if (auto* object = cueStore.getDynamicObject())
        {
            juce::Array<juce::var> values;

            for (int i = 0; i < Deck::numCuePoints; ++i)
                values.add (cues[static_cast<size_t> (i)]);

            object->setProperty (juce::Identifier (info.filePath), values);

            // Written by the timer, not here: this runs on the message thread the
            // moment a load lands, and a file write there changed the timing of the
            // two-loads proof enough that the deck ended up holding nothing.
            cueStoreDirty = true;
        }

        trail::write ("CUES   " + juce::String (static_cast<int> (info.autoCueSeconds.size()))
                      + " generated for " + info.title + ", first at "
                      + juce::String (info.autoCueSeconds.empty() ? -1.0 : info.autoCueSeconds.front(), 4) + " s");

        // Printed as well as logged: the capture run leaves a record of exactly what was
        // generated for each deck, so the pads in the picture can be checked against a
        // number instead of counted by eye.
        juce::String times;

        for (size_t i = 0; i < info.autoCueSeconds.size(); ++i)
            times << (i > 0 ? ", " : "") << juce::String (info.autoCueSeconds[i], 3);

        std::printf ("{\"autoCues\": {\"track\": \"%s\", \"bpm\": %.2f, \"duration\": %.2f, "
                     "\"count\": %d, \"times\": [%s]}}\n",
                     info.title.toRawUTF8(), info.bpm, info.durationSeconds,
                     static_cast<int> (info.autoCueSeconds.size()), times.toRawUTF8());
        std::fflush (stdout);
    }

    return cues;
}

void MainComponent::loadCueData()
{
    cueStore = juce::var (new juce::DynamicObject());

    if (cueFile.existsAsFile())
        if (auto parsed = juce::JSON::parse (cueFile.loadFileAsString()))
            if (parsed.getDynamicObject() != nullptr)
                cueStore = parsed;
}

void MainComponent::saveCueData()
{
    cueFile.replaceWithText (juce::JSON::toString (cueStore));
}

void MainComponent::loadGridData()
{
    gridStore = juce::var (new juce::DynamicObject());

    if (gridFile.existsAsFile())
        if (auto parsed = juce::JSON::parse (gridFile.loadFileAsString()))
            if (parsed.getDynamicObject() != nullptr)
                gridStore = parsed;
}

void MainComponent::saveGridData()
{
    gridFile.replaceWithText (juce::JSON::toString (gridStore));
}

void MainComponent::storeAnalysedGrid (const juce::String& path, double firstBeat, int barPhase)
{
    if (path.isEmpty() || firstBeat < 0.0)
        return;

    auto* object = gridStore.getDynamicObject();

    if (object == nullptr)
        return;

    const auto key = juce::Identifier (path);
    auto entry = object->getProperty (key);

    if (auto* existing = entry.getDynamicObject())
    {
        // The analyser's answer is replaced; what a hand has added is kept, because
        // re-analysing a file must not throw away the grid the performer fixed. The
        // downbeat is the part a hand most often corrects, so once it has been set by
        // hand the analyser does not get it back.
        existing->setProperty ("first", firstBeat);

        const bool phaseByHand = static_cast<bool> (existing->getProperty ("phaseByHand"));

        if (! phaseByHand)
            existing->setProperty ("phase", barPhase);
    }
    else
    {
        auto* fresh = new juce::DynamicObject();
        fresh->setProperty ("first", firstBeat);
        fresh->setProperty ("phase", barPhase);
        fresh->setProperty ("shift", 0.0);
        object->setProperty (key, juce::var (fresh));
    }

    saveGridData();
}

double MainComponent::adjustedFirstBeat (const juce::String& path, double fallback) const
{
    if (auto* object = gridStore.getDynamicObject())
        if (auto* entry = object->getProperty (juce::Identifier (path)).getDynamicObject())
        {
            const double first = static_cast<double> (entry->getProperty ("first"));
            const double shift = static_cast<double> (entry->getProperty ("shift"));

            if (first >= 0.0)
                return juce::jmax (0.0, first + shift);
        }

    return fallback;
}

namespace
{
/** The nearest beat of a deck's grid to a time, and the beat length of that grid. Both
    the looper and the beat jump read the grid this way, so the two can never disagree
    about where the beats are. */
struct GridPoint
{
    double beatSeconds = 0.0;
    double nearestBeat = 0.0;
    bool valid = false;
};

GridPoint nearestGridBeat (const Deck& deck, double position)
{
    GridPoint point;
    const double bpm = deck.getBpm();

    if (bpm <= 0.0)
        return point;

    point.beatSeconds = 60.0 / bpm;

    // The first downbeat, not the first detected beat: the bar phase he set by hand is
    // part of the grid, and a loop that ignores it starts a beat out on a wrong grid.
    const double grid = deck.getFirstDownbeatSeconds();
    const double steps = std::round ((position - grid) / point.beatSeconds);
    point.nearestBeat = juce::jmax (0.0, grid + steps * point.beatSeconds);
    point.valid = true;
    return point;
}
} // namespace

void MainComponent::applyGridToDeck (int deckIndex)
{
    const auto track = engine.deck (deckIndex).getTrack();

    if (track == nullptr)
        return;

    const auto path = track->info.filePath;
    const double first = adjustedFirstBeat (path, track->info.firstBeatSeconds);
    auto& view = deckIndex == 0 ? *deckA : *deckB;

    engine.deck (deckIndex).setFirstBeatSeconds (first);
    engine.deck (deckIndex).setBarPhaseBeats (storedBarPhase (path, track->info.barPhaseBeats));
    view.setBarPhaseNumber (engine.deck (deckIndex).getBarPhaseBeats());
    view.setGridShift (first - track->info.firstBeatSeconds, track->info.bpm);
    view.setGridFirstBeat (first);

    // The queue plans from the track's grid, so it moves with the deck: a mix-out that
    // snapped to the old grid would land a beat away from the one on screen.
    if (queue.setFirstBeatSeconds (path, first))
        queueView->refresh();

    // A loop laid on the old grid repeats a beat out as soon as the grid moves under it,
    // so it is laid again on the new one: same length in beats, back on the beat.
    reLayLoopOnGrid (deckIndex);
}

void MainComponent::reLayLoopOnGrid (int deckIndex)
{
    auto& deck = engine.deck (deckIndex);

    if (! deck.isLoopActive())
        return;

    const auto beat = nearestGridBeat (deck, deck.getLoopStart());

    if (! beat.valid)
        return;

    const int beats = juce::jmax (1, juce::roundToInt ((deck.getLoopEnd() - deck.getLoopStart())
                                                       / beat.beatSeconds));
    const double end = beat.nearestBeat + beats * beat.beatSeconds;

    if (std::abs (end - deck.getLoopEnd()) < 1.0e-4
        && std::abs (beat.nearestBeat - deck.getLoopStart()) < 1.0e-4)
        return;

    deck.setLoop (true, beat.nearestBeat, end);
    loopInSeconds[deckIndex] = beat.nearestBeat;
    (deckIndex == 0 ? *deckA : *deckB).setLoopState (true, beats);
}

int MainComponent::storedBarPhase (const juce::String& path, int analysedPhase) const
{
    auto* object = gridStore.getDynamicObject();

    if (object == nullptr)
        return analysedPhase;

    auto* entry = object->getProperty (juce::Identifier (path)).getDynamicObject();

    if (entry == nullptr || ! entry->hasProperty ("phase"))
        return analysedPhase;

    return juce::jlimit (0, 3, static_cast<int> (entry->getProperty ("phase")));
}

void MainComponent::shiftBarPhase (int deckIndex, int direction)
{
    const auto track = engine.deck (deckIndex).getTrack();

    if (track == nullptr || direction == 0)
    {
        setStatus ("LOAD A TRACK BEFORE MOVING ITS DOWNBEAT", true);
        return;
    }

    auto* object = gridStore.getDynamicObject();

    if (object == nullptr)
        return;

    const auto key = juce::Identifier (track->info.filePath);
    auto* entry = object->getProperty (key).getDynamicObject();

    if (entry == nullptr)
    {
        auto* fresh = new juce::DynamicObject();
        fresh->setProperty ("first", track->info.firstBeatSeconds);
        fresh->setProperty ("phase", track->info.barPhaseBeats);
        fresh->setProperty ("shift", 0.0);
        object->setProperty (key, juce::var (fresh));
        entry = fresh;
    }

    const int current = juce::jlimit (0, 3, static_cast<int> (entry->getProperty ("phase")));
    const int phase = ((current + (direction > 0 ? 1 : -1)) % 4 + 4) % 4;
    entry->setProperty ("phase", phase);
    entry->setProperty ("phaseByHand", true);
    saveGridData();

    applyGridToDeck (deckIndex);

    setStatus ("DECK " + juce::String (deckIndex == 0 ? "A" : "B") + " DOWNBEAT ON BEAT "
               + juce::String (phase + 1));
}

void MainComponent::nudgeGrid (int deckIndex, int direction)
{
    const auto track = engine.deck (deckIndex).getTrack();

    if (track == nullptr || direction == 0)
    {
        setStatus ("LOAD A TRACK BEFORE MOVING ITS GRID", true);
        return;
    }

    const double bpm = track->info.bpm;

    if (bpm <= 0.0)
    {
        setStatus ("NO TEMPO ON THIS TRACK, SO THERE IS NO GRID TO MOVE", true);
        return;
    }

    auto* object = gridStore.getDynamicObject();

    if (object == nullptr)
        return;

    const auto key = juce::Identifier (track->info.filePath);
    auto* entry = object->getProperty (key).getDynamicObject();

    if (entry == nullptr)
    {
        // A file that has never been nudged starts from the analyser's grid.
        auto* fresh = new juce::DynamicObject();
        fresh->setProperty ("first", track->info.firstBeatSeconds);
        fresh->setProperty ("phase", track->info.barPhaseBeats);
        fresh->setProperty ("shift", 0.0);
        object->setProperty (key, juce::var (fresh));
        entry = fresh;
    }

    const double step = (60.0 / bpm) * 0.25 * (direction > 0 ? 1.0 : -1.0);
    const double shift = static_cast<double> (entry->getProperty ("shift")) + step;
    entry->setProperty ("shift", shift);
    saveGridData();

    applyGridToDeck (deckIndex);

    const double beats = shift / (60.0 / bpm);
    const int quarterSteps = juce::roundToInt (beats * 4.0);
    const int phase = ((track->info.barPhaseBeats - quarterSteps / 4) % 4 + 4) % 4;

    setStatus ("DECK " + juce::String (deckIndex == 0 ? "A" : "B") + " GRID "
               + (beats >= 0.0 ? "+" : "") + juce::String (beats, 2) + " BEATS  BAR PHASE "
               + juce::String (phase));
}

juce::String MainComponent::proofLibraryLayout() const
{
    return juce::String ("{\"layout\": {\"window\": [") + juce::String (getWidth()) + ", "
         + juce::String (getHeight()) + "], \"library\": "
         + (libraryView != nullptr ? libraryView->proofLayout() : juce::String ("null")) + "}}";
}

juce::String MainComponent::proofGridState() const
{
    const auto describe = [this] (int deckIndex)
    {
        const auto track = engine.deck (deckIndex).getTrack();

        if (track == nullptr)
            return juce::String ("{\"track\": \"none\", \"first\": -1.0, \"analysed\": -1.0, \"phase\": -1}");

        return juce::String ("{\"track\": \"") + juce::File (track->info.filePath).getFileName()
             + "\", \"first\": " + juce::String (engine.deck (deckIndex).getFirstBeatSeconds(), 4)
             + ", \"analysed\": " + juce::String (track->info.firstBeatSeconds, 4)
             + ", \"phase\": " + juce::String (engine.deck (deckIndex).getBarPhaseBeats())
             + ", \"analysedPhase\": " + juce::String (track->info.barPhaseBeats)
             + ", \"bpm\": " + juce::String (track->info.bpm, 2) + "}";
    };

    return juce::String ("{\"grid\": {\"deckA\": ") + describe (0)
         + ", \"deckB\": " + describe (1)
         + ", \"queueTracks\": " + juce::String (queue.getNumTracks())
         + ", \"planStart\": " + juce::String (queue.planFor (0).startSeconds, 4)
         + ", \"planBeats\": " + juce::String (queue.getTransitionBeats())
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::handleCue (int deckIndex, int pad, bool altDown)
{
    auto& deck = engine.deck (deckIndex);
    auto track = deck.getTrack();
    if (track == nullptr)
        return;

    const auto path = track->info.filePath;
    auto cues = cuesFor (path);
    const bool isSet = cues[static_cast<size_t> (pad)] >= 0.0;

    if (altDown && isSet)
    {
        cues[static_cast<size_t> (pad)] = -1.0;

        if (auto* object = cueStore.getDynamicObject())
        {
            juce::Array<juce::var> values;
            for (int i = 0; i < Deck::numCuePoints; ++i)
                values.add (cues[static_cast<size_t> (i)]);
            object->setProperty (juce::Identifier (path), values);
            saveCueData();
        }

        setStatus ("CUE " + juce::String (pad + 1) + " CLEARED");
    }
    else if (isSet)
    {
        deck.seekSeconds (cues[static_cast<size_t> (pad)]);
        setStatus ("CUE " + juce::String (pad + 1));
    }
    else
    {
        const double position = deck.getPositionSeconds();
        cues[static_cast<size_t> (pad)] = position;
        storeCue (path, pad, position);
        setStatus ("CUE " + juce::String (pad + 1) + " SET AT " + juce::String (position, 2) + " S");
    }

    (deckIndex == 0 ? *deckA : *deckB).setCueState (cues);

    // Cue 8 is the mix-out marker, so the queue follows it as soon as it moves.
    if (pad == Deck::numCuePoints - 1)
    {
        const double marker = cues[static_cast<size_t> (pad)];

        if (queue.setCueMarker (path, marker >= 0.0, marker))
            queueView->refresh();

        updateMixOutMarkers();
    }
}

void MainComponent::handleLoop (int deckIndex, int beats)
{
    auto& deck = engine.deck (deckIndex);
    const double bpm = deck.getBpm();
    if (bpm <= 0.0)
    {
        setStatus ("LOAD A TRACK BEFORE SETTING A LOOP", true);
        return;
    }

    const double beatSeconds = 60.0 / bpm;
    const double position = deck.getPositionSeconds();
    const double beatsIn = (position - deck.getFirstBeatSeconds()) / beatSeconds;
    const double start = deck.getFirstBeatSeconds() + std::floor (beatsIn) * beatSeconds;

    deck.setLoop (true, start, start + beats * beatSeconds);
    (deckIndex == 0 ? *deckA : *deckB).setLoopState (true, beats);
    setStatus ("LOOP " + juce::String (beats) + " BEATS FROM " + juce::String (start, 2) + " S");
}

void MainComponent::handleLoopOff (int deckIndex)
{
    engine.deck (deckIndex).setLoop (false, 0.0, 0.0);
    lastLoopAction = "release";
    lastLoopBeats = 0;
    (deckIndex == 0 ? *deckA : *deckB).setLoopState (false, 0);
}

void MainComponent::handleLoopIn (int deckIndex)
{
    auto& deck = engine.deck (deckIndex);
    const auto beat = nearestGridBeat (deck, deck.getPositionSeconds());

    if (! beat.valid)
    {
        setStatus ("LOAD A TRACK BEFORE SETTING A LOOP", true);
        return;
    }

    loopInSeconds[deckIndex] = beat.nearestBeat;
    lastLoopAction = "in";
    lastLoopStart = beat.nearestBeat;
    lastLoopEnd = beat.nearestBeat;
    lastLoopBeats = 0;
    setStatus ("LOOP IN ON THE BEAT AT " + juce::String (beat.nearestBeat, 3) + " S");
}

void MainComponent::handleLoopOut (int deckIndex)
{
    auto& deck = engine.deck (deckIndex);
    const auto beat = nearestGridBeat (deck, deck.getPositionSeconds());

    if (! beat.valid)
    {
        setStatus ("LOAD A TRACK BEFORE SETTING A LOOP", true);
        return;
    }

    double start = loopInSeconds[deckIndex];

    // An out press with no in point is the whole loop, four beats back from here, so the
    // button does something on its own instead of asking for a second press first.
    if (start < 0.0 || start >= beat.nearestBeat - beat.beatSeconds * 0.5)
        start = juce::jmax (0.0, beat.nearestBeat - 4.0 * beat.beatSeconds);

    const int beats = juce::jmax (1, juce::roundToInt ((beat.nearestBeat - start) / beat.beatSeconds));
    const double end = start + beats * beat.beatSeconds;

    if (end - start < beat.beatSeconds * 0.5)
        return;

    deck.setLoop (true, start, end);
    loopInSeconds[deckIndex] = start;
    lastLoopAction = "out";
    lastLoopStart = start;
    lastLoopEnd = end;
    lastLoopBeats = beats;
    (deckIndex == 0 ? *deckA : *deckB).setLoopState (true, beats);
    setStatus ("LOOP " + juce::String (beats) + (beats == 1 ? " BEAT" : " BEATS")
               + ", LOCKED TO THE GRID");
}

void MainComponent::handleLoopScale (int deckIndex, double factor)
{
    auto& deck = engine.deck (deckIndex);
    const auto beat = nearestGridBeat (deck, deck.getPositionSeconds());

    if (! beat.valid)
    {
        setStatus ("LOAD A TRACK BEFORE SETTING A LOOP", true);
        return;
    }

    if (! deck.isLoopActive())
    {
        setStatus ("NO LOOP TO RESIZE", true);
        return;
    }

    const double start = deck.getLoopStart();
    const double end = deck.getLoopEnd();
    const int beats = juce::jmax (1, juce::roundToInt ((end - start) / beat.beatSeconds));
    const int scaled = juce::jlimit (1, 128, juce::roundToInt (beats * factor));

    if (scaled == beats)
        return;

    // A whole number of beats from the same start, so halving and doubling stay on the
    // grid instead of drifting a few milliseconds each press.
    deck.setLoop (true, start, start + scaled * beat.beatSeconds);
    loopInSeconds[deckIndex] = start;
    lastLoopAction = "scale";
    lastLoopStart = start;
    lastLoopEnd = start + scaled * beat.beatSeconds;
    lastLoopBeats = scaled;
    (deckIndex == 0 ? *deckA : *deckB).setLoopState (true, scaled);
    setStatus ("LOOP " + juce::String (scaled) + (scaled == 1 ? " BEAT" : " BEATS"));
}

void MainComponent::handleBeatJump (int deckIndex, int direction)
{
    auto& deck = engine.deck (deckIndex);

    if (! deck.hasTrack())
        return;

    const double position = deck.getPositionSeconds();
    const auto beat = nearestGridBeat (deck, position);

    if (! beat.valid)
        return;

    const int beats = juce::jmax (1, (deckIndex == 0 ? *deckA : *deckB).beatJumpBeats());
    const double wanted = position + direction * beats * beat.beatSeconds;
    const auto landing = nearestGridBeat (deck, wanted);

    // A jump of whole beats from a beat lands on a beat, and the clamp keeps the last
    // beat of the track reachable without running off the end.
    const double lastBeat = juce::jmax (0.0, deck.getDurationSeconds() - beat.beatSeconds * 0.5);
    const double target = juce::jlimit (0.0, lastBeat, landing.nearestBeat);

    if (std::abs (target - position) < 1.0e-4)
        return;

    deck.nudgeSeconds (target - position);
    lastJump = { deckIndex, beats, direction, position, target, true };

    // Said the way it was asked for: a long jump is counted in bars.
    const bool inBars = beats >= 32 && beats % 4 == 0;
    setStatus ("JUMP " + juce::String (direction < 0 ? "-" : "+")
               + juce::String (inBars ? beats / 4 : beats)
               + (inBars ? " BARS" : (beats == 1 ? " BEAT" : " BEATS")) + ", ON THE GRID");
}

void MainComponent::importFolder (const juce::File& folder)
{
    const auto files = LibraryModel::findAudioFiles (folder);
    const auto queued = libraryModel.addFiles (files);

    libraryView->refresh();

    if (files.isEmpty())
    {
        setStatus ("NO AUDIO FILES IN " + folder.getFileName().toUpperCase(), true);
        return;
    }

    if (queued.isEmpty())
    {
        setStatus ("LIBRARY ALREADY HAS THOSE FILES");
        return;
    }

    libraryScanner.startScan (queued);
    setStatus ("ANALYSING " + juce::String (queued.size()) + " OF " + juce::String (files.size()) + " FILES");
}

juce::String MainComponent::deckTrackName (int deckIndex) const
{
    const auto track = engine.deck (deckIndex).getTrack();
    return track != nullptr ? juce::File (track->info.filePath).getFileName() : juce::String();
}

juce::String MainComponent::libraryEntryFileName (int index) const
{
    const auto entry = libraryModel.getEntry (index);
    return entry.path.isEmpty() ? juce::String() : juce::File (entry.path).getFileName();
}

void MainComponent::loadFromLibrary (int libraryIndex, int deckIndex)
{
    const auto entry = libraryModel.getEntry (libraryIndex);

    if (entry.path.isEmpty())
        return;

    if (deckIndex < 0)
    {
        if (! engine.deck (0).hasTrack())
            deckIndex = 0;
        else if (! engine.deck (1).hasTrack())
            deckIndex = 1;
        else
            deckIndex = 0;
    }

    loadIntoDeck (deckIndex, juce::File (entry.path));
}

void MainComponent::loadFilesIntoDecks (const juce::StringArray& paths)
{
    if (paths.size() > 0)
        loadIntoDeck (0, juce::File (paths[0]));
    if (paths.size() > 1)
        loadIntoDeck (1, juce::File (paths[1]));
}

void MainComponent::startDeck (int deckIndex, bool play)
{
    auto& deck = engine.deck (deckIndex);
    const juce::String name = deckIndex == 0 ? "DECK A" : "DECK B";

    if (play)
    {
        if (! deviceOpen || deviceManager.getCurrentAudioDevice() == nullptr)
        {
            setStatus ("NO AUDIO OUTPUT, SO " + name + " CANNOT PLAY", true);
            (deckIndex == 0 ? *deckA : *deckB).setPlayingState (false);
            return;
        }

        if (! deck.hasTrack())
        {
            setStatus ("LOAD A TRACK ON " + name + " FIRST", true);
            (deckIndex == 0 ? *deckA : *deckB).setPlayingState (false);
            return;
        }
    }

    deck.setPlaying (play);
    (deckIndex == 0 ? *deckA : *deckB).setPlayingState (play);

    if (play)
        setStatus (name + " PLAYING  " + (deviceDescription.isNotEmpty() ? deviceDescription.toUpperCase()
                                                                        : juce::String ("NO AUDIO DEVICE")));
}

void MainComponent::ejectDeck (int deckIndex)
{
    auto& deck = engine.deck (deckIndex);

    deck.setPlaying (false);
    deck.setLoop (false, 0.0, 0.0);
    deck.setRate (1.0);
    deck.setTrack (std::shared_ptr<const Deck::LoadedTrack>());

    auto& view = deckIndex == 0 ? *deckA : *deckB;
    view.setPlayingState (false);
    view.setTrackInfo ({}, nullptr, nullptr, nullptr, nullptr, nullptr);
    view.setCueState ({});
    view.setLoopState (false, 4);
    view.setMixOut (false, 0.0);

    setStatus ("DECK " + juce::String (deckIndex == 0 ? "A" : "B") + " EJECTED");
}

void MainComponent::proofLoadFile (const juce::File& file)
{
    proofFilePicker = [file] (int) { return file; };
    proofPressLoad (0);
}

juce::String MainComponent::proofAnalysingState() const
{
    return juce::String ("{\"analysing\": {\"deck\": \"A\", \"label\": \"") + deckA->stateText()
         + "\", \"analysing\": " + (deckA->isAnalysingTrack() ? "true" : "false")
         + ", \"track\": \"" + deckTrackName (0) + "\""
         + ", \"playing\": " + (engine.deck (0).isPlaying() ? "true" : "false")
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::requestLoad (int deckIndex)
{
    const juce::String name = deckIndex == 0 ? "A" : "B";

    // A proof run stands in for the file dialog and nothing else: the file comes
    // back the way the dialog returns it, and the load underneath is the one the
    // button has always done.
    if (proofFilePicker != nullptr)
    {
        const auto picked = proofFilePicker (deckIndex);

        if (picked.existsAsFile())
            loadIntoDeck (deckIndex, picked);
        else
            setStatus ("LOAD CANCELLED, DECK " + name + " UNCHANGED");

        return;
    }

    auto chooser = std::make_shared<juce::FileChooser> ("Load a track into deck " + name, juce::File(),
                                                        "*.wav;*.mp3;*.flac;*.aiff;*.aif;*.ogg;*.m4a");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this, chooser, deckIndex] (const juce::FileChooser& fc)
                          {
                              const auto file = fc.getResult();
                              if (file.existsAsFile())
                                  loadIntoDeck (deckIndex, file);
                          });
}

void MainComponent::loadIntoDeck (int deckIndex, const juce::File& file)
{
    auto& view = deckIndex == 0 ? *deckA : *deckB;

    view.setAnalysing (true, 0.0f, {});
    trail::write ("LOAD  request " + file.getFileName());
    setStatus ("LOADING " + file.getFileName().toUpperCase());

    auto onReady = [this] (int index, Deck::LoadedTrack* loaded)
    {
        (index == 0 ? loadsA : loadsB) += 1;

        auto& deck = engine.deck (index);
        deck.setPlaying (false);
        deck.setTrack (std::shared_ptr<const Deck::LoadedTrack> (loaded));
        deck.setRate (1.0);

        trail::write ("READY " + juce::String (index == 0 ? "A " : "B ") + loaded->info.title);

        auto& targetView = index == 0 ? *deckA : *deckB;
        auto peaksMin = std::make_shared<const std::vector<float>> (loaded->peaksMin);
        auto peaksMax = std::make_shared<const std::vector<float>> (loaded->peaksMax);
        auto bandLow = std::make_shared<const std::vector<float>> (loaded->bandLow);
        auto bandMid = std::make_shared<const std::vector<float>> (loaded->bandMid);
        auto bandHigh = std::make_shared<const std::vector<float>> (loaded->bandHigh);

        trail::write ("READY  track info drawn");
        targetView.setTrackInfo (loaded->info, peaksMin, peaksMax, bandLow, bandMid, bandHigh);
        targetView.setPlayingState (false);
        trail::write ("READY  deck view updated");
        targetView.setCueState (applyAutoCues (loaded->info), loaded->info.autoCueSections);

        // The pads as data, not as pixels: the screenshot can be checked against this
        // instead of counted by eye.
        std::printf ("{\"cuePadsShown\": {\"deck\": \"%s\", \"pads\": %s}}\n",
                     index == 0 ? "A" : "B", targetView.cuePadState().toRawUTF8());
        std::printf ("{\"sectionMeter\": {\"deck\": \"%s\", \"meter\": %s}}\n",
                     index == 0 ? "A" : "B", targetView.sectionMeterState().toRawUTF8());
        std::fflush (stdout);

        // The analyser's grid is kept per file, then the deck and the queue are put on
        // the grid the performer left that file on.
        storeAnalysedGrid (loaded->info.filePath, loaded->info.firstBeatSeconds, loaded->info.barPhaseBeats);
        applyGridToDeck (index);
        trail::write ("READY  grid applied");
        targetView.setLoopState (false, 0);

        setStatus (loaded->info.title.toUpperCase() + "  " + loaded->info.bpmText() + " BPM  "
                   + loaded->info.keyDetailText());

        // Analysis finished: both decks are re-checked, not just this one. Loading
        // the second track is what makes the first deck's SYNC usable, so leaving
        // the other deck's button disabled meant SYNC did nothing on the deck that
        // was loaded first, which is the order a DJ loads in.
        deckA->setSyncEnabled (engine.deck (1).getBpm() > 0.0);
        deckB->setSyncEnabled (engine.deck (0).getBpm() > 0.0);

        // Both lanes show the same number of beats around their own playhead, so a bar is
        // the same width in each and two grids in phase line up column for column. Eight
        // bars, not thirty-two: the lane is half the window wide now, and thirty-two bars
        // across five hundred pixels drew the beat lines into a texture instead of a grid.
        deckA->waveform().setStripBeats (32);
        deckB->waveform().setStripBeats (32);

        // Capture staging: the seek belongs to the track the queue just loaded, so
        // it happens here, after setTrack. On a timer tick it can land while the
        // deck still holds the previous track, and the load then wipes it.
        if (captureSeekPending && autoMixRunning && index == outgoingDeck)
        {
            const int queueIndex = queue.getCurrentIndex();

            if (queueIndex >= 0 && queueIndex < queue.getNumTracks())
            {
                const auto plan = queue.planFor (queueIndex);
                deck.seekSeconds (juce::jmax (0.0, plan.startSeconds - 1.0));
                deck.setPlaying (true);
                targetView.setPlayingState (true);
            }

            captureSeekPending = false;
        }

        // The queue's current track has to be audible the moment it is ready. A load
        // that landed while a transition finished used to leave this deck stopped,
        // and the set sat in silence with nothing to restart it.
        if (autoMixRunning)
        {
            const int currentIndex = queue.getCurrentIndex();
            const bool holdsCurrent = currentIndex >= 0 && currentIndex < queue.getNumTracks()
                                      && queue.getTrack (currentIndex).path == loaded->info.filePath;

            // The deck the rack is mixing into must not be left paused by its own load:
            // a load landing during a running transition used to stop the deck the mix
            // was fading towards, which is silence for the rest of the rack.
            const bool isIncomingUnderRack = transitionFired && index == (1 - outgoingDeck);

            if (holdsCurrent || isIncomingUnderRack)
            {
                deck.setPlaying (true);
                targetView.setPlayingState (true);
            }
        }

        updateMixOutMarkers();
    };

    auto onFailed = [this] (int index, const juce::String& message)
    {
        auto& targetView = index == 0 ? *deckA : *deckB;
        targetView.setError (message);
        setStatus (message, true);
    };

    // The analyser's own frame count, posted to the message thread so the deck's state
    // line moves instead of sitting at zero on a long file.
    juce::Component::SafePointer<DeckView> safeView (&view);
    auto onProgress = [safeView] (float fraction)
    {
        juce::MessageManager::callAsync ([safeView, fraction]
        {
            if (auto* target = safeView.getComponent())
                target->setAnalysing (true, fraction, {});
        });
    };

    trail::write ("LOAD  deck " + juce::String (deckIndex == 0 ? "A" : "B") + "  " + file.getFullPathName());

    if (deckIndex == 0)
        startLoadJob (loadJobA, 0, file, onReady, onFailed, onProgress);
    else
        startLoadJob (loadJobB, 1, file, onReady, onFailed, onProgress);
}

void MainComponent::startLoadJob (std::unique_ptr<LoadJob>& slot, int deckIndex, const juce::File& file,
                                  const std::function<void (int, Deck::LoadedTrack*)>& onReady,
                                  const std::function<void (int, const juce::String&)>& onFailed,
                                  std::function<void (float)> onProgress)
{
    // Finished jobs are dropped here, so the parking list only ever holds work
    // that is actually still running.
    retiredJobs.erase (std::remove_if (retiredJobs.begin(), retiredJobs.end(),
                                       [] (const std::unique_ptr<LoadJob>& job)
                                       {
                                           return job == nullptr || ! job->isThreadRunning();
                                       }),
                       retiredJobs.end());

    if (slot != nullptr)
    {
        // The result of this load is no longer wanted, and the object must outlive
        // its own thread. A decode of a long file runs past the wait, and the job
        // used to be deleted anyway, with the thread still inside it.
        slot->cancel();
        slot->signalThreadShouldExit();

        if (! slot->stopThread (2000))
        {
            trail::write ("LOAD  a replaced load was still running; it is parked until it ends");
            retiredJobs.push_back (std::move (slot));
        }
    }

    slot = std::make_unique<LoadJob> (deckIndex, file, onReady, onFailed, std::move (onProgress));
    slot->startThread();
}

bool MainComponent::isReadyForCapture()
{
    const bool decksLoaded = engine.deck (0).hasTrack() && engine.deck (1).hasTrack();
    const bool loadA = loadJobA != nullptr && loadJobA->isThreadRunning();
    const bool loadB = loadJobB != nullptr && loadJobB->isThreadRunning();
    // The scanner publishes its thread flag a moment after startScan returns, so
    // the gate also waits for every entry to be analysed: a capture never shows
    // a row that is still being read.
    const bool libraryIdle = ! libraryScanner.isScanning()
                             && libraryModel.countAnalysed() >= libraryModel.getNumEntries();

    return decksLoaded && ! loadA && ! loadB && libraryIdle;
}

juce::String MainComponent::recordingFolder() const
{
    // Its own folder inside the music folder: a recording that lands in the folder
    // the library scans comes back as a track, and a DJ who has just recorded a set
    // does not want it in his crate.
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
               .getChildFile ("Blendy")
               .getChildFile ("Recordings")
               .getFullPathName();
}

juce::String MainComponent::recordingFallbackFolder() const
{
    // A folder the app is always allowed to write, so RECORD can never fail because
    // of where the file was going.
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               .getChildFile ("Blendy")
               .getChildFile ("Recordings")
               .getFullPathName();
}

void MainComponent::recordStartFailed (const juce::String& reason)
{
    // Three things, all of them visible: the status line in error colour, the button
    // itself saying it failed, and a line in the trail. The trail is what he can send
    // when the screen says nothing useful, so the reason is written there in full.
    setStatus ("CANNOT RECORD: " + reason, true);
    recordButton.setToggleState (false, juce::dontSendNotification);
    recordButton.setButtonText ("RECORD FAILED");
    recordErrorUntilMs = juce::Time::currentTimeMillis() + 8000;
    trail::write ("RECORD  start refused: " + reason
                  + "  (deviceOpen " + juce::String (deviceOpen ? 1 : 0)
                  + ", engine " + juce::String (engineSource != nullptr ? 1 : 0)
                  + ", device " + juce::String (deviceManager.getCurrentAudioDevice() != nullptr ? 1 : 0) + ")");
}

void MainComponent::startRecording()
{
    if (engineSource == nullptr)
    {
        recordStartFailed ("ENGINE NOT READY");
        return;
    }

    if (recorderWriter != nullptr)
    {
        trail::write ("RECORD  press ignored: already recording "
                      + recordingFile.getFullPathName());
        return;
    }

    if (! deviceOpen || deviceManager.getCurrentAudioDevice() == nullptr)
    {
        recordStartFailed ("NO AUDIO DEVICE");
        return;
    }

    auto* device = deviceManager.getCurrentAudioDevice();
    const double sampleRate = device->getCurrentSampleRate();
    recordingRate = sampleRate;

    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    const auto fileName = "Blendy " + stamp + ".wav";

    std::unique_ptr<juce::FileOutputStream> stream;

    for (const auto& folderName : { recordingFolder(), recordingFallbackFolder() })
    {
        const juce::File folder (folderName);
        folder.createDirectory();

        recordingFile = folder.getChildFile (fileName);
        stream.reset (recordingFile.createOutputStream().release());

        if (stream != nullptr)
            break;

        trail::write ("RECORD  cannot write to " + folderName);
    }

    if (stream == nullptr)
    {
        recordStartFailed ("NO WRITABLE FOLDER  " + recordingFolder() + "  AND  " + recordingFallbackFolder());
        return;
    }

    juce::WavAudioFormat format;
    auto* writer = format.createWriterFor (stream.get(), sampleRate, 2, 24, {}, 0);

    if (writer == nullptr)
    {
        recordStartFailed ("WAV WRITER REFUSED  " + recordingFile.getFullPathName());
        return;
    }

    stream.release();   // the writer owns the stream from here

    recorderThread.startThread();
    recorderWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer, recorderThread,
                                                                               static_cast<int> (sampleRate * 4.0));
    engineSource->droppedBlocks.store (0, std::memory_order_relaxed);
    engineSource->samplesWritten.store (0, std::memory_order_relaxed);
    {
        const juce::SpinLock::ScopedLockType lock (engineSource->writerLock);
        engineSource->writer = recorderWriter.get();
    }

    recordingStartMs = juce::Time::currentTimeMillis();
    recordStartRendered = engine.getRenderedSamples();
    // A start from code leaves a toggling button out of step with the recorder, and
    // then the first press does nothing: the state follows the recorder, not the click.
    recordButton.setToggleState (true, juce::dontSendNotification);
    recordButton.setButtonText ("STOP 0:00");
    recordingStatusUntilMs = recordingStartMs + 8000;

    trail::write ("RECORD  started " + recordingFile.getFullPathName()
                  + "  " + juce::String (sampleRate, 0) + " Hz 24 bit");

    // The whole path, not just the name: "recording works but I cannot find the file"
    // is the same complaint as "recording does not work" from where he is sitting.
    setStatus ("RECORDING TO " + recordingFile.getFullPathName().toUpperCase() + "  "
               + juce::String (sampleRate / 1000.0, 1) + " KHZ  24 BIT");
}

void MainComponent::startPhonesRecording()
{
    if (phonesWriter != nullptr || engineSource == nullptr)
        return;

    auto* device = deviceManager.getCurrentAudioDevice();

    if (device == nullptr)
        return;

    const double sampleRate = device->getCurrentSampleRate();
    const juce::File folder (recordingFolder());
    folder.createDirectory();

    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    phonesRecordingFile = folder.getChildFile ("Blendy " + stamp + " PHONES.wav");

    std::unique_ptr<juce::FileOutputStream> stream (phonesRecordingFile.createOutputStream());

    if (stream == nullptr)
        return;

    juce::WavAudioFormat format;
    auto* writer = format.createWriterFor (stream.get(), sampleRate, 2, 24, {}, 0);

    if (writer == nullptr)
        return;

    stream.release();

    phonesThread.startThread();
    phonesWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer, phonesThread,
                                                                             static_cast<int> (sampleRate * 4.0));
    engineSource->phonesSamplesWritten.store (0, std::memory_order_relaxed);
    engineSource->phonesDroppedBlocks.store (0, std::memory_order_relaxed);
    {
        const juce::SpinLock::ScopedLockType lock (engineSource->writerLock);
        engineSource->phonesWriter = phonesWriter.get();
    }
}

void MainComponent::stopRecording()
{
    if (engineSource == nullptr || recorderWriter == nullptr)
        return;

    {
        const juce::SpinLock::ScopedLockType lock (engineSource->writerLock);
        engineSource->writer = nullptr;
        engineSource->phonesWriter = nullptr;
    }
    recorderWriter.reset();     // flushes and closes the file

    if (phonesWriter != nullptr)
    {
        phonesWriter.reset();
        phonesThread.stopThread (2000);
    }

    recordButton.setToggleState (false, juce::dontSendNotification);
    recordButton.setButtonText ("RECORD");
    recordingStatusUntilMs = 0;

    if (recordingFile.existsAsFile())
    {
        const auto bytes = recordingFile.getSize();
        // The length comes from the samples that reached the file, not from the
        // clock, so the number on screen is the number in the file.
        const double seconds = engineSource != nullptr
                               ? static_cast<double> (engineSource->samplesWritten.load (std::memory_order_relaxed))
                                 / juce::jmax (1.0, recordingRate)
                               : juce::jmax (0.0, (juce::Time::currentTimeMillis() - recordingStartMs) / 1000.0);

        const int dropped = engineSource != nullptr ? engineSource->droppedBlocks.load (std::memory_order_relaxed) : 0;

        juce::String message = "SAVED " + recordingFile.getFileName().toUpperCase() + "  "
                               + juce::String (seconds, 1) + " S  "
                               + juce::String (bytes / 1024) + " KB";

        if (dropped > 0)
            message << "  " << juce::String (dropped) << " BLOCKS DROPPED";

        // The set he just recorded is a track: it goes straight into the library,
        // analyses like any other, and can be loaded and played from the list. A file
        // in a folder he has to go and find is not a finished recording.
        const auto added = libraryModel.addFiles (juce::Array<juce::File> { recordingFile });

        libraryView->refresh();

        if (! added.isEmpty())
        {
            libraryScanner.startScan (added);
            message << "  IN LIBRARY";
            trail::write ("RECORD  added to the library: " + recordingFile.getFullPathName());
        }
        else
        {
            message << "  NOT IN LIBRARY";
            trail::write ("RECORD  the file exists but the library did not take it: "
                          + recordingFile.getFullPathName());
        }

        setStatus (message, dropped > 0);
    }
}

void MainComponent::proofPressRecord()
{
    // The button a hand presses, not the function behind it: the click flips the
    // toggle and runs the handler, so a button wired to nothing fails here.
    recordButton.triggerClick();
}

juce::String MainComponent::proofRecordReport() const
{
    const juce::int64 bytes = recordingFile.existsAsFile() ? recordingFile.getSize() : 0;
    const auto written = engineSource != nullptr
                             ? engineSource->samplesWritten.load (std::memory_order_relaxed)
                             : 0;
    const auto dropped = engineSource != nullptr
                             ? engineSource->droppedBlocks.load (std::memory_order_relaxed)
                             : 0;

    // The number that matters is not the file's size but whether audio is in it: a
    // header with no samples is the same size as a second of silence. The peak comes
    // from reading the file back through the same WAV format that wrote it.
    double peak = 0.0;
    double fileSeconds = 0.0;
    int readRate = 0;
    int readChannels = 0;

    if (bytes > 44)
    {
        juce::WavAudioFormat wav;

        if (auto stream = std::unique_ptr<juce::FileInputStream> (recordingFile.createInputStream()))
        {
            if (auto* reader = wav.createReaderFor (stream.release(), true))
            {
                fileSeconds = static_cast<double> (reader->lengthInSamples)
                              / juce::jmax (1.0, reader->sampleRate);
                readRate = juce::roundToInt (reader->sampleRate);
                readChannels = static_cast<int> (reader->numChannels);

                juce::AudioBuffer<float> block (juce::jmax (1, readChannels),
                                                juce::jmin (static_cast<int> (reader->sampleRate * 5.0),
                                                            static_cast<int> (reader->lengthInSamples)));
                if (block.getNumSamples() > 0)
                {
                    reader->read (&block, 0, block.getNumSamples(), 0, true, true);
                    peak = block.getMagnitude (0, block.getNumSamples());
                }

                delete reader;
            }
        }
    }

    juce::String json;
    json << "{\"record\": {\"buttonText\": \"" << recordButton.getButtonText()
         << "\", \"buttonOn\": " << (recordButton.getToggleState() ? "true" : "false")
         << ", \"writerActive\": " << (recorderWriter != nullptr ? "true" : "false")
         << ", \"deviceOpen\": " << (deviceOpen ? "true" : "false")
         << ", \"file\": \"" << recordingFile.getFullPathName()
         << "\", \"bytes\": " << bytes
         << ", \"samplesWritten\": " << written
         << ", \"secondsWritten\": " << juce::String (static_cast<double> (written)
                                                       / juce::jmax (1.0, recordingRate), 3)
         << ", \"droppedBlocks\": " << dropped
         << ", \"fileSeconds\": " << juce::String (fileSeconds, 3)
         << ", \"fileRate\": " << readRate
         << ", \"fileChannels\": " << readChannels
         << ", \"peakInFile\": " << juce::String (peak, 4)
         << ", \"status\": \"" << statusLabel.getText()
         << "\"}}";

    return json;
}

void MainComponent::showTab (int index)
{
    libraryView->setVisible (index == 0);
    queueView->setVisible (index == 1);
    fxView->setVisible (index == 2);
    libraryTab.setToggleState (index == 0, juce::dontSendNotification);
    queueTab.setToggleState (index == 1, juce::dontSendNotification);
    fxTab.setToggleState (index == 2, juce::dontSendNotification);
}

void MainComponent::addSelectedToQueue()
{
    const int index = libraryView->getSelectedIndex();

    if (index < 0)
    {
        setStatus ("SELECT A LIBRARY TRACK FIRST", true);
        return;
    }

    const auto entry = libraryModel.getEntry (index);

    if (entry.path.isEmpty())
        return;

    QueueTrack track;
    track.path = entry.path;
    track.title = entry.title;
    track.bpm = entry.bpm;
    // The grid the track was last left on, so a queued mix-out snaps to the bar the
    // performer sees rather than to the start of the file.
    track.firstBeatSeconds = adjustedFirstBeat (entry.path, 0.0);
    track.durationSeconds = entry.durationSeconds;
    track.key = entry.key;

    // Cue 8 is the mix-out marker: a track that carries one is planned from it
    // instead of from the bar count.
    const auto cues = cuesFor (entry.path);
    if (cues[Deck::numCuePoints - 1] >= 0.0)
    {
        track.cueMarkerSet = true;
        track.cueMarkerSeconds = cues[Deck::numCuePoints - 1];
    }

    queue.addTrack (track);

    if (queue.getCurrentIndex() < 0)
        queue.setCurrentIndex (0);

    queueView->refresh();
    setStatus ("QUEUE: " + juce::String (queue.getNumTracks()) + " TRACKS");
}

void MainComponent::startAutoMix()
{
    if (queue.getNumTracks() < 2)
    {
        setStatus ("QUEUE NEEDS AT LEAST TWO TRACKS", true);
        queueView->setRunning (false);
        return;
    }

    const auto first = queue.planFor (0);

    if (! first.canAutoMix)
    {
        setStatus ("CANNOT AUTO-MIX THE FIRST PAIR: " + first.reason, true);
        queueView->setRunning (false);
        return;
    }

    queue.setCurrentIndex (0);
    autoMixLooping = false;
    outgoingDeck = 0;
    transitionFired = false;

    loadIntoDeck (0, juce::File (queue.getTrack (0).path));
    loadIntoDeck (1, juce::File (queue.getTrack (1).path));

    autoMixRunning = true;
    queueView->setRunning (true);
    showTab (1);

    setStatus ("AUTO-MIX: " + queue.getTrack (0).title.toUpperCase() + " -> "
               + queue.getTrack (1).title.toUpperCase());
}

void MainComponent::stopAutoMix()
{
    autoMixRunning = false;
    transitionFired = false;
    queueView->setRunning (false);
    setStatus ("AUTO-MIX STOPPED");
}

void MainComponent::setQueueMixOut()
{
    const int index = queue.getCurrentIndex() >= 0 ? queue.getCurrentIndex() : 0;

    if (index >= queue.getNumTracks())
    {
        setStatus ("QUEUE IS EMPTY", true);
        return;
    }

    const auto track = queue.getTrack (index);

    // The point has to come from a deck holding that track: a mix-out is chosen by
    // ear, so there is nothing to type and nothing to guess.
    for (int deckIndex = 0; deckIndex < 2; ++deckIndex)
    {
        const auto held = engine.deck (deckIndex).getTrack();

        if (held == nullptr || held->info.filePath != track.path)
            continue;

        const double seconds = engine.deck (deckIndex).getPositionSeconds();

        storeCue (track.path, Deck::numCuePoints - 1, seconds);
        (deckIndex == 0 ? *deckA : *deckB).setCueState (cuesFor (track.path));
        queue.setCueMarker (track.path, true, seconds);
        queueView->refresh();
        updateMixOutMarkers();

        setStatus ("MIX OUT FOR " + track.title.toUpperCase() + " AT " + clockText (seconds));
        return;
    }

    setStatus ("LOAD " + track.title.toUpperCase() + " ON A DECK, THEN PRESS MIX OUT", true);
}

void MainComponent::updateMixOutMarkers()
{
    for (int deckIndex = 0; deckIndex < 2; ++deckIndex)
    {
        const auto held = engine.deck (deckIndex).getTrack();
        bool active = false;
        double seconds = 0.0;

        if (held != nullptr)
        {
            for (int i = 0; i < queue.getNumTracks(); ++i)
            {
                const auto queued = queue.getTrack (i);

                if (queued.path == held->info.filePath && queued.cueMarkerSet)
                {
                    active = true;
                    seconds = queued.cueMarkerSeconds;
                    break;
                }
            }
        }

        (deckIndex == 0 ? *deckA : *deckB).setMixOut (active, seconds);
    }
}

void MainComponent::driveAutoMix()
{
    if (! autoMixRunning)
        return;

    const int index = queue.getCurrentIndex();
    const int nextIndex = queue.nextIndex (index, true);
    if (nextIndex < 0)
    {
        stopAutoMix();
        return;
    }

    const auto plan = queue.planFor (index, true);

    // The deck that actually holds the queue's current track is the one that plays it,
    // whatever the outgoing pointer says. Trusting that pointer when it was stale left
    // both decks stopped with nothing loading, and the set sat in silence until
    // something unrelated moved.
    // Two files can carry the same track under paths that differ by a prefix or a
    // normalisation, and a strict compare then leaves the queue waiting for a deck
    // that is holding the track already.
    const auto sameTrack = [] (const juce::String& a, const juce::String& b)
    {
        if (a == b)
            return true;

        return a.isNotEmpty() && b.isNotEmpty()
               && juce::File (a).getFileName() == juce::File (b).getFileName();
    };

    {
        const auto currentPath = queue.getTrack (index).path;
        int holder = -1;

        for (int d = 0; d < 2; ++d)
        {
            const auto track = engine.deck (d).getTrack();

            if (track != nullptr && sameTrack (track->info.filePath, currentPath))
                holder = d;
        }

        if (holder < 0)
        {
            // The queue's current track is on neither deck: put it on the deck that is
            // not playing, rather than waiting for a load that was never asked for.
            const bool loadingNow = (loadJobA != nullptr && loadJobA->isThreadRunning())
                                    || (loadJobB != nullptr && loadJobB->isThreadRunning());

            if (! loadingNow)
            {
                const int target = engine.deck (0).isPlaying() ? 1 : 0;

                if (! engine.deck (target).isPlaying())
                    loadIntoDeck (target, juce::File (currentPath));
            }

            return;
        }

        outgoingDeck = holder;
    }

    auto& outDeck = engine.deck (outgoingDeck);

    // The strip carries the mix-out marker of whatever queued track a deck holds,
    // so the handover point is visible while the deck plays toward it.
    updateMixOutMarkers();
    const int incomingDeck = 1 - outgoingDeck;

    if (! transitionFired)
    {
        const auto held = outDeck.getTrack();

        // Wait until the deck holds the queue's own track. Until the load lands
        // the deck may still be holding the previous one, and starting or
        // measuring that one would fire the transition in the wrong place.
        if (held == nullptr || ! sameTrack (held->info.filePath, queue.getTrack (index).path))
            return;

        if (outDeck.getBpm() <= 0.0)
            return;

        // A loop would keep the deck from ever reaching its mix-out, and the queue
        // would sit there for the length of the track. The queue takes the loop off
        // the deck it is driving; he can stop the queue if he wants to loop.
        if (outDeck.isLoopActive())
        {
            outDeck.setLoop (false, 0.0, 0.0);
            (outgoingDeck == 0 ? *deckA : *deckB).setLoopState (false, 0);
        }

        // A track that ran out before its mix-out leaves the queue waiting for a deck
        // that will never play again. Start it from the top and let it play, rather
        // than mixing out of silence into a deck that is not running either: a rack
        // with no audio on either side is exactly the four to seven second hole in the
        // recording.
        const auto duration = outDeck.getDurationSeconds();

        if (! outDeck.isPlaying() && duration > 0.0 && outDeck.getPositionSeconds() >= duration - 0.05)
        {
            outDeck.seekSeconds (0.0);
            outDeck.setPlaying (true);
            return;
        }

        // Loading a track leaves the deck stopped, so the queue starts it here.
        // Without this, START loads both decks, marks the queue running, and
        // nothing ever plays.
        if (! outDeck.isPlaying())
            outDeck.setPlaying (true);

        // The outgoing deck plays until the mix-out point, then the incoming deck
        // starts and the rack takes over on the next beat.
        if (outDeck.getPositionSeconds() >= plan.startSeconds)
        {
            if (! plan.canAutoMix)
            {
                stopAutoMix();
                setStatus ("CANNOT AUTO-MIX: " + plan.reason, true);
                return;
            }

            auto& inDeck = engine.deck (incomingDeck);
            const auto nextTrack = queue.getTrack (nextIndex);
            const auto heldNext = inDeck.getTrack();
            if (heldNext == nullptr || heldNext->info.filePath != nextTrack.path)
            {
                const auto& job = incomingDeck == 0 ? loadJobA : loadJobB;
                if (job == nullptr || ! job->isThreadRunning())
                    loadIntoDeck (incomingDeck, juce::File (nextTrack.path));
                return;
            }

            inDeck.setPlaying (true);

            // An incoming deck sitting at the end of its track is no better than an
            // empty one: the rack would fade into a deck that has nothing left. Start
            // it from the top so both sides of the mix carry audio.
            {
                const double inDuration = inDeck.getDurationSeconds();

                if (inDuration > 0.0 && inDeck.getPositionSeconds() >= inDuration - 0.5)
                {
                    inDeck.seekSeconds (0.0);
                    inDeck.setPlaying (true);
                }
            }

            // A deck that holds a track is not necessarily playing it: a load landing
            // in this moment pauses the deck, and the rack would then run against a
            // deck that never moves. Wait until it is actually running, and keep
            // starting it, but do not wait for ever.
            if (! inDeck.isPlaying())
            {
                inDeck.setPlaying (true);
                ++startCalls;
                lastIncoming = incomingDeck;
            }

            if (inDeck.getPositionSeconds() <= 0.05 && mixWaitTicks < 30)
            {
                ++mixWaitTicks;
                return;
            }

            mixWaitTicks = 0;

            // The LENGTH control governs a queued mix, exactly as it governs a
            // transition fired by hand.
            engine.setTransitionBeats (currentTransitionBeats);
            engine.startTransitionFrom (outgoingDeck);
            transitionFired = true;
            mixWaitTicks = 0;

            setStatus ("TRANSITION: " + queue.getTrack (index).title.toUpperCase() + " -> "
                       + queue.getTrack (nextIndex).title.toUpperCase()
                       + "  " + AutoMixQueue::keyVerdictName (plan.key));
        }

        return;
    }

    // The engine returns to idle once the rack has finished and its tail has gone.
    if (engine.getTransitionState() != MixEngine::TransitionState::idle)
        return;

    transitionFired = false;

    // The track that just came in stays on air, including a wrap from the last
    // row to the first. Preload the next row on the now-quiet deck.
    autoMixLooping = autoMixLooping || nextIndex == 0;
    queue.setCurrentIndex (nextIndex);
    outgoingDeck = incomingDeck;
    const int preloadIndex = queue.nextIndex (nextIndex, true);
    if (preloadIndex >= 0)
        loadIntoDeck (1 - outgoingDeck, juce::File (queue.getTrack (preloadIndex).path));

    queueView->refresh();
    setStatus ("NOW PLAYING: " + queue.getTrack (queue.getCurrentIndex()).title.toUpperCase());
}

void MainComponent::populateMidiTargets()
{
    midiTargetBox.clear (juce::dontSendNotification);

    // One list, in the order a performer reaches for things, and the box's item id is
    // the list index. Nothing here counts targets by hand any more.
    const auto& targets = midiLearnTargets();

    for (size_t i = 0; i < targets.size(); ++i)
        midiTargetBox.addItem (targets[i].name(), static_cast<int> (i) + 1);

    midiTargetBox.setSelectedId (1, juce::dontSendNotification);
}

MidiTarget MainComponent::selectedMidiTarget() const
{
    return midiTargetAt (midiTargetBox.getSelectedId() - 1);
}

void MainComponent::setUpMidi()
{
    midiFile = juce::File (MidiMapping::defaultPath());
    midiMapping.clear();

    // The DDJ-REV1 table is always in place, so the map is ready the instant a
    // controller appears and the probe in the state line has something to check.
    for (const auto& binding : rev1Profile())
        midiMapping.bind (binding);

    midiProfileName = "PIONEER DDJ-REV1";

    // What he learned by hand is laid over the profile and wins.
    midiMapping.load (midiFile);

    refreshMidiDevices();

    if (midiDeviceNames.isEmpty())
        setStatus (deviceOpen ? deviceDescription + "   NO MIDI CONTROLLER" : deviceDescription);
    else
        setStatus ((deviceOpen ? deviceDescription + "   " : juce::String())
                   + "MIDI: " + midiDeviceNames.joinIntoString (", ").toUpperCase());
}

void MainComponent::refreshMidiDevices()
{
    const auto devices = juce::MidiInput::getAvailableDevices();
    juce::StringArray names;

    for (const auto& device : devices)
    {
        names.add (device.name);

        // A controller plugged in after the app started still has to reach it.
        if (! midiOpenDevices.contains (device.identifier))
        {
            deviceManager.setMidiInputDeviceEnabled (device.identifier, true);
            deviceManager.addMidiInputDeviceCallback (device.identifier, this);
            midiOpenDevices.add (device.identifier);
        }
    }

    // The same devices, for the lights. A controller is one box: listening to it and
    // never answering leaves half of it dark.
    for (const auto& device : juce::MidiOutput::getAvailableDevices())
    {
        if (midiOutputDevices.contains (device.identifier))
            continue;

        if (auto output = juce::MidiOutput::openDevice (device.identifier))
        {
            midiOutputs.push_back (std::move (output));
            midiOutputDevices.add (device.identifier);
            trail::write ("MIDI  output opened: " + device.name);
        }
    }

    if (names == midiDeviceNames)
        return;

    midiDeviceNames = names;

    updateMidiStatusLabels();
}

std::vector<juce::MidiMessage> MainComponent::buildMidiFeedback() const
{
    // What the controller's lights should say, read from the app's own state. A light
    // that disagrees with the screen is worse than no light, so every message is built
    // from the same value the faceplate draws.
    std::vector<juce::MidiMessage> messages;

    // A note is sent once, whatever the map holds: a saved map laid over the profile can
    // leave the same control bound twice, and a controller told the same thing twice a
    // frame is a controller that flickers.
    std::vector<std::pair<int, int>> alreadySent;

    auto noteFor = [this, &alreadySent] (MidiTargetKind kind, int deck, int index, bool on,
                                         std::vector<juce::MidiMessage>& out)
    {
        const auto target = MidiTarget { kind, deck, index };

        for (int i = 0; i < midiMapping.getNumBindings(); ++i)
        {
            const auto binding = midiMapping.getBinding (i);

            if (! binding.isNote || ! (binding.target == target))
                continue;

            const std::pair<int, int> key { binding.channel, binding.number };

            if (std::find (alreadySent.begin(), alreadySent.end(), key) != alreadySent.end())
                continue;

            alreadySent.push_back (key);
            out.push_back (juce::MidiMessage::noteOn (binding.channel, binding.number,
                                                     static_cast<juce::uint8> (on ? 0x7f : 0x00)));
        }
    };

    for (int deck = 0; deck < 2; ++deck)
    {
        auto& engineDeck = const_cast<MixEngine&> (engine).deck (deck);
        const auto cues = engineDeck.getTrack() != nullptr ? cuesFor (engineDeck.getTrack()->info.filePath)
                                                           : std::array<double, Deck::numCuePoints>();

        noteFor (MidiTargetKind::playPause, deck, 0, engineDeck.isPlaying(), messages);
        noteFor (MidiTargetKind::pfl, deck, 0, engine.isDeckCue (deck), messages);
        noteFor (MidiTargetKind::loopToggle, deck, 0, engineDeck.isLoopActive(), messages);

        // The SYNC button's light. It was never sent, so the button on the controller went
        // dark whatever the app did: he pressed it, sync engaged on screen, and the
        // controller told him nothing, which reads as a button that does not work.
        noteFor (MidiTargetKind::sync, deck, 0,
                 (deck == 0 ? deckA : deckB)->isSyncLit(), messages);

        for (int pad = 0; pad < Deck::numCuePoints; ++pad)
            noteFor (MidiTargetKind::hotCue, deck, pad, cues[static_cast<size_t> (pad)] >= 0.0, messages);

        // The loop length pads: the chosen length is lit, the rest are dark.
        const int loopBeats = (deck == 0 ? deckA : deckB)->loopBeats();
        static const int lengths[8] = { 1, 2, 4, 8, 16, 32, 64, 128 };

        for (int pad = 0; pad < 8; ++pad)
            noteFor (MidiTargetKind::beatLoop, deck, pad, lengths[pad] == loopBeats, messages);
    }

    return messages;
}

void MainComponent::sendMidiFeedback()
{
    const auto messages = buildMidiFeedback();

    // Sent only when something changed: a controller that is told its own state forty
    // times a second spends the night blinking.
    juce::StringArray lines;

    for (const auto& message : messages)
        lines.add (message.getDescription());

    if (lines == midiFeedbackSent)
        return;

    midiFeedbackSent = lines;

    for (auto& output : midiOutputs)
        if (output != nullptr)
            for (const auto& message : messages)
                output->sendMessageNow (message);
}

juce::String MainComponent::midiFeedbackJson() const
{
    const auto messages = buildMidiFeedback();

    juce::String list;

    for (size_t i = 0; i < messages.size(); ++i)
    {
        const auto& message = messages[i];
        list << (i > 0 ? ", " : "")
             << "{\"channel\": " << message.getChannel()
             << ", \"note\": " << message.getNoteNumber()
             << ", \"velocity\": " << static_cast<int> (message.getVelocity()) << "}";
    }

    // The app's own sync state beside the lights, so a check can hold the light to the
    // state instead of to a guess about whether sync could engage with one deck loaded.
    return juce::String ("{\"midiFeedback\": {\"outputs\": ")
           + juce::String (static_cast<int> (midiOutputs.size()))
           + ", \"syncA\": " + (deckA->isSyncLit() ? "true" : "false")
           + ", \"syncB\": " + (deckB->isSyncLit() ? "true" : "false")
           + ", \"messages\": [" + list + "]}}";
}

void MainComponent::proofSendControllerNote (int channel, int note, bool on)
{
    // A message from the controller, through the same path a real one takes: the
    // feedback proof has to prove the loop (message in, state changed, light out), not
    // the state on its own.
    handleMidiOnMessageThread (juce::MidiMessage::noteOn (channel, note,
                                                          static_cast<juce::uint8> (on ? 100 : 0)));
}

void MainComponent::updateMidiStatusLabels()
{
    const bool noController = midiDeviceNames.isEmpty();

    // Two placeholders side by side read as an unfinished panel: "NO CONTROLLER FOUND" and
    // "NO MESSAGE YET" say the same thing twice. With nothing plugged in the line says so
    // once and the second label stays empty until a message actually arrives.
    midiDevicesLabel.setText ("MIDI: " + (noController
                                              ? juce::String ("NO CONTROLLER")
                                              : midiDeviceNames.joinIntoString ("  ").toUpperCase())
                                         + (midiProfileName.isNotEmpty() ? "  PROFILE " + midiProfileName
                                                                         : juce::String()),
                              juce::dontSendNotification);

    midiLastLabel.setText (midiLastText.isNotEmpty() ? midiLastText
                                                     : (noController ? juce::String()
                                                                     : juce::String ("NO MESSAGE YET")),
                           juce::dontSendNotification);
}

void MainComponent::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{
    // A MIDI callback runs on its own thread: everything that touches the UI or
    // the engine happens on the message thread, and a dead component is not
    // called.
    const auto copy = message;
    juce::Component::SafePointer<MainComponent> safe (this);

    juce::MessageManager::callAsync ([safe, copy]
    {
        if (auto* component = safe.getComponent())
        {
            try
            {
                component->handleMidiOnMessageThread (copy);
            }
            catch (...)
            {
                trail::write ("MIDI  a message from the controller threw and was dropped");
            }
        }
    });
}

void MainComponent::handleMidiOnMessageThread (const juce::MidiMessage& message)
{
    const bool isNote = message.isNoteOn() || message.isNoteOff();

    if (! isNote && ! message.isController())
        return;

    // The panel answers the first question a controller raises: is the app
    // hearing me, on which channel, and what did it do with it.
    {
        const int number = isNote ? message.getNoteNumber() : message.getControllerNumber();
        const int value = isNote ? (message.isNoteOn() ? message.getVelocity() : 0)
                                 : message.getControllerValue();
        const auto target = midiMapping.targetFor (message);

        midiLastText = "CH " + juce::String (message.getChannel()) + "  "
                       + (isNote ? "NOTE " : "CC ") + juce::String (number) + "  "
                       + juce::String (value) + "  "
                       + (target.isValid() ? target.name() : juce::String ("UNMAPPED"));
        updateMidiStatusLabels();
    }

    if (midiLearnArmed)
    {
        const auto target = selectedMidiTarget();

        if (! target.isValid())
        {
            setStatus ("MIDI LEARN: CHOOSE A CONTROL IN THE LIST", true);
            return;
        }

        MidiBinding binding;
        binding.isNote = isNote;
        binding.channel = message.getChannel();
        binding.number = isNote ? message.getNoteNumber() : message.getControllerNumber();
        binding.target = target;

        midiMapping.bind (binding);
        midiMapping.save (midiFile);

        midiLearnButton.setToggleState (false, juce::dontSendNotification);
        midiLearnArmed = false;

        setStatus ("MIDI: " + target.name() + "  <-  " + binding.messageText());
        return;
    }

    const auto binding = midiMapping.bindingFor (message);

    if (! binding.target.isValid())
        return;

    const int rawValue = isNote ? (message.isNoteOn() ? 127 : 0) : message.getControllerValue();
    const bool trigger = isNote ? message.isNoteOn() : rawValue >= 64;

    applyMidiTarget (binding.target, rawValue, trigger, binding.invert);
}

void MainComponent::applyMidiTarget (const MidiTarget& target, int rawValue, bool trigger, bool invert)
{
    switch (target.kind)
    {
        case MidiTargetKind::crossfader:
        {
            const double value = midiValueToRange (rawValue, 0.0, 1.0, invert);
            crossfader.setValue (value, juce::sendNotificationSync);
            break;
        }

        case MidiTargetKind::fader:
            (target.deck == 0 ? *deckA : *deckB).applyGainDb (midiValueToRange (rawValue, -60.0, 6.0, invert));
            break;

        case MidiTargetKind::eqLow:
            (target.deck == 0 ? *deckA : *deckB).applyEqDb (0, midiValueToRange (rawValue, -12.0, 12.0, invert));
            break;

        case MidiTargetKind::eqMid:
            (target.deck == 0 ? *deckA : *deckB).applyEqDb (1, midiValueToRange (rawValue, -12.0, 12.0, invert));
            break;

        case MidiTargetKind::eqHigh:
            (target.deck == 0 ? *deckA : *deckB).applyEqDb (2, midiValueToRange (rawValue, -12.0, 12.0, invert));
            break;

        case MidiTargetKind::playPause:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyPlayPause (! engine.deck (target.deck).isPlaying());
            break;

        case MidiTargetKind::cueTrigger:
            // A controller's CUE button returns to the cue point; the nearest
            // thing Blendy has is hot cue 1, and that is what it fires.
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyCue (0);
            break;

        case MidiTargetKind::loopToggle:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyLoopToggle();
            break;

        case MidiTargetKind::hotCue:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyCue (target.index);
            break;

        case MidiTargetKind::pfl:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyPfl (! engine.isDeckCue (target.deck));
            break;

        case MidiTargetKind::trim:
            (target.deck == 0 ? *deckA : *deckB).applyTrimDb (midiValueToRange (rawValue, -12.0, 12.0, invert));
            break;

        case MidiTargetKind::filter:
        {
            const auto value = midiValueToRange (rawValue, -1.0, 1.0, invert);
            (target.deck == 0 ? *deckA : *deckB).setFilterAmount (value);
            engine.deck (target.deck).setFilterAmount (static_cast<float> (value));
            break;
        }

        case MidiTargetKind::echoMix:
        {
            const auto value = static_cast<float> (midiValueToRange (rawValue, 0.0, 1.0, invert));
            engine.setEchoMix (value);
            fxView->setEchoMix (value);
            break;
        }

        case MidiTargetKind::echoDivision:
        {
            // Stepped: four divisions, so the knob lands on one of them.
            const int division = juce::jlimit (0, DeckEcho::numDivisions - 1,
                                               juce::roundToInt (midiValueToRange (rawValue, 0.0,
                                                                                   DeckEcho::numDivisions - 1.0,
                                                                                   invert)));
            engine.setEchoDivision (division);
            fxView->setDivision (division);
            break;
        }

        case MidiTargetKind::echoFeedback:
        {
            const auto value = static_cast<float> (midiValueToRange (rawValue, 0.0, DeckEcho::maxFeedback, invert));
            engine.setEchoFeedback (value);
            fxView->setFeedback (value);
            break;
        }

        case MidiTargetKind::reverbMix:
        {
            const auto value = static_cast<float> (midiValueToRange (rawValue, 0.0, 1.0, invert));
            engine.setReverbMix (value);
            fxView->setReverbMix (value);
            break;
        }

        case MidiTargetKind::reverbDecay:
        {
            const auto value = static_cast<float> (midiValueToRange (rawValue, MasterReverb::minDecaySeconds,
                                                                     MasterReverb::maxDecaySeconds, invert));
            engine.setReverbDecay (value);
            fxView->setDecaySeconds (value);
            break;
        }

        case MidiTargetKind::cueFx:
            if (trigger)
            {
                const bool on = ! engine.isCueEffectsEnabled();
                engine.setCueEffectsEnabled (on);
                fxView->setCueFx (on);
                setStatus (on ? "EFFECTS IN THE HEADPHONES TOO" : "EFFECTS ON THE MASTER ONLY");
            }
            break;

        case MidiTargetKind::cueMix:
            cueMixSlider.setValue (midiValueToRange (rawValue, 0.0, 1.0, invert), juce::sendNotificationSync);
            break;

        case MidiTargetKind::phonesLevel:
            phonesSlider.setValue (midiValueToRange (rawValue, -60.0, 6.0, invert), juce::sendNotificationSync);
            break;

        case MidiTargetKind::splitOutput:
            if (trigger)
                splitButton.setToggleState (! splitButton.getToggleState(), juce::sendNotificationSync);
            break;

        case MidiTargetKind::tempo:
            (target.deck == 0 ? *deckA : *deckB).applyTempoPercent (
                midiValueToRange (rawValue, -25.0, 25.0, invert));
            break;

        case MidiTargetKind::jog:
        {
            // A turned jog sends a relative step: one to sixty-three forward and
            // sixty-five to a hundred and twenty-seven back, which is the two's
            // complement the controller's message list describes.
            const int delta = rawValue < 64 ? rawValue : (rawValue > 64 ? rawValue - 128 : 0);
            (target.deck == 0 ? *deckA : *deckB).applyJogTicks (delta);
            break;
        }

        case MidiTargetKind::jogTouch:
            // A hand on the platter: the wheel scratches while it is there, and the
            // deck holds where the hand left it when it comes off.
            (target.deck == 0 ? *deckA : *deckB).applyJogTouch (trigger);
            break;

        case MidiTargetKind::sync:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applySync();
            break;

        case MidiTargetKind::loopIn:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyLoopIn();
            break;

        case MidiTargetKind::loopOut:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyLoopOut();
            break;

        case MidiTargetKind::loopHalve:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyLoopScale (0.5);
            break;

        case MidiTargetKind::loopDouble:
            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyLoopScale (2.0);
            break;

        case MidiTargetKind::beatLoop:
        {
            static const int loopBeats[8] = { 1, 2, 4, 8, 16, 32, 64, 128 };

            if (trigger)
                (target.deck == 0 ? *deckA : *deckB).applyBeatLoop (
                    loopBeats[juce::jlimit (0, 7, target.index)]);
            break;
        }

        case MidiTargetKind::browse:
        {
            const int delta = rawValue < 64 ? rawValue : (rawValue > 64 ? rawValue - 128 : 0);

            if (delta != 0)
                libraryView->moveSelection (delta > 0 ? 1 : -1);
            break;
        }

        case MidiTargetKind::loadTrack:
            if (trigger && libraryView->getSelectedIndex() >= 0)
                loadFromLibrary (libraryView->getSelectedIndex(), target.deck);
            break;

        case MidiTargetKind::masterLevel:
            masterSlider.setValue (midiValueToRange (rawValue, 0.0, 1.5, invert),
                                   juce::sendNotificationSync);
            break;

        case MidiTargetKind::none:
            break;
    }
}

void MainComponent::stageQueueForCapture()
{
    const int count = juce::jmin (4, libraryModel.getNumEntries());

    if (count < 2)
        return;

    queue.clear();

    for (int i = 0; i < count; ++i)
    {
        const auto entry = libraryModel.getEntry (i);

        QueueTrack track;
        track.path = entry.path;
        track.title = entry.title;
        track.bpm = entry.bpm;
        track.firstBeatSeconds = adjustedFirstBeat (entry.path, 0.0);
        track.durationSeconds = entry.durationSeconds;
        track.key = entry.key;
        queue.addTrack (track);
    }

    // The capture marks the first track's mix-out by hand, so the still shows the
    // marker on the queue row and on the deck's strip.
    {
        const auto first = libraryModel.getEntry (0);
        const double marker = first.durationSeconds * 0.62;

        if (marker > 1.0)
        {
            storeCue (first.path, Deck::numCuePoints - 1, marker);
            queue.setCueMarker (first.path, true, marker);
        }
    }

    queue.setTransitionBeats (8);
    startAutoMix();

    // The capture shows the FX tab with the queue running behind it, so the panel's
    // state line is the proof that the queue stays readable from another tab. It
    // goes after startAutoMix, which opens the queue tab itself.
    engine.setEchoDivision (1);
    engine.setEchoMix (0.35f);
    engine.setEchoFeedback (0.55f);
    engine.setReverbDecay (1.8f);
    engine.setReverbMix (0.25f);
    fxView->setDivision (1);
    fxView->setEchoMix (0.35f);
    fxView->setFeedback (0.55f);
    fxView->setDecaySeconds (1.8f);
    fxView->setReverbMix (0.25f);
    engine.setCueEffectsEnabled (true);
    fxView->setCueFx (true);

    // A tapped tempo, so the still shows the tap readout doing something.
    engine.setEchoTempoOverride (128.0);
    fxView->setTapTempo (128.0, true);

    // A real MIDI message, so the still proves a controller moves a control: CC 74
    // on channel 1 drives deck B's filter, and the message is the only thing that
    // touches it here. The readout and the knob both move.
    {
        MidiBinding binding;
        binding.isNote = false;
        binding.channel = 1;
        binding.number = 74;
        binding.target.kind = MidiTargetKind::filter;
        binding.target.deck = 1;
        midiMapping.bind (binding);

        handleMidiOnMessageThread (juce::MidiMessage::controllerEvent (1, 74, 22));
    }

    // A second real message, a note this time, bound to CUE FX: the still shows the
    // toggle go from lit to unlit, so the newest target is proven the same way.
    {
        MidiBinding binding;
        binding.isNote = true;
        binding.channel = 1;
        binding.number = 60;
        binding.target.kind = MidiTargetKind::cueFx;
        binding.target.deck = -1;
        midiMapping.bind (binding);

        handleMidiOnMessageThread (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100));
    }
    showTab (2);

    // The decks are still loading here, so the seek waits until the outgoing deck
    // actually holds a track: the driver does it on the next tick.
    captureSeekPending = true;
}

bool MainComponent::isCapturingTransition() const
{
    // A shot taken the instant the transition starts shows a crossfader that has
    // barely left the outgoing deck, which proves nothing. Wait until it is far
    // enough in that both decks are audibly mixed and the fader has visibly moved.
    return engine.getTransitionState() == MixEngine::TransitionState::running
           && engine.getTransitionProgress() >= 0.35f;
}

void MainComponent::stageRecordForCapture()
{
    stageForCapture();

    // A real recording, so the still shows the button carrying a running length and
    // the status line naming the file and its rate. Nothing is faked here: the device
    // renders and the writer writes.
    std::printf ("audio: %s\n", deviceDescription.isEmpty() ? "none" : deviceDescription.toRawUTF8());

    if (deviceOpen && recorderWriter == nullptr)
        startRecording();

    showTab (0);
}

void MainComponent::stageDisplayForCapture()
{
    stageForCapture();

    // The panel open on the real window, so the still shows what he will see when he
    // presses DISPLAY, and the waveform behind it carrying the settings.
    showDisplaySettings();
}

void MainComponent::stageMidiForCapture()
{
    stageForCapture();

    // The learn list and a real binding, from the control change the staging sends to
    // deck B's filter. The status line is the same one a learned control writes.
    midiTargetBox.setSelectedId (9, juce::dontSendNotification);      // index 8: DECK B FILTER
    setStatus ("MIDI: DECK B FILTER  <-  CC 74 CH 1");
    showTab (0);
}

void MainComponent::stageFxForCapture()
{
    stageForCapture();
    showTab (2);
}

void MainComponent::stageLibraryForCapture()
{
    // The still shows the tab the way he will use it: a folder pointed at once, a
    // search narrowing the list, and the row's own A button doing the load.
    showTab (0);
    libraryCaptureLoadPending = true;
}

static juce::int64 soakPeakRssBytes()
{
   #if JUCE_MAC || JUCE_LINUX
    struct rusage usage {};
    getrusage (RUSAGE_SELF, &usage);
   #if JUCE_MAC
    return static_cast<juce::int64> (usage.ru_maxrss);            // bytes on macOS
   #else
    return static_cast<juce::int64> (usage.ru_maxrss) * 1024;      // kilobytes on Linux
   #endif
   #elif JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS counters {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), &counters, sizeof (counters)) != 0)
        return static_cast<juce::int64> (counters.PeakWorkingSetSize);

    return 0;
   #else
    return 0;
   #endif
}

void MainComponent::soakStep (int second)
{
    if (soakStartMs == 0)
        soakStartMs = juce::Time::currentTimeMillis();

    // Every transition the auto-mix starts, counted: a session that stalls shows up
    // as fewer transitions than the queue asked for.
    const auto state = engine.getTransitionState();

    if (state == MixEngine::TransitionState::running && soakLastTransition != state)
        ++soakTransitions;

    soakLastTransition = state;

    // The controls a performer moves while it plays, through the same handlers the
    // knobs and buttons use.

    // A stall is the thing worth catching: both decks stopped with nothing loading.
    // Printed the moment it happens, at most every three seconds, with everything
    // needed to name the cause.
    {
        const bool loading = (loadJobA != nullptr && loadJobA->isThreadRunning())
                             || (loadJobB != nullptr && loadJobB->isThreadRunning());
        const bool stopped = ! engine.deck (0).isPlaying() && ! engine.deck (1).isPlaying();

        if (stopped && ! loading && (second - lastStallSecond) >= 3)
        {
            lastStallSecond = second;

            const int index = queue.getCurrentIndex();
            const auto plan = queue.planFor (index);
            const auto pathOf = [] (Deck& deck)
            {
                const auto track = deck.getTrack();
                return track != nullptr ? juce::File (track->info.filePath).getFileName() : juce::String ("none");
            };

            juce::String line;
            line << "{\"stall\": {\"second\": " << second
                 << ", \"queueIndex\": " << index
                 << ", \"queueRunning\": " << (autoMixRunning ? "true" : "false")
                 << ", \"queueTrack\": \"" << juce::File (queue.getTrack (index).path).getFileName() << "\""
                 << ", \"transition\": " << static_cast<int> (engine.getTransitionState())
                 << ", \"planStart\": " << juce::String (plan.startSeconds, 2)
                 << ", \"transitionFired\": " << (transitionFired ? "true" : "false")
                 << ", \"mixWaitTicks\": " << mixWaitTicks
                 << ", \"engineOutgoing\": " << engine.getOutgoingDeck()
                 << ", \"engineProgress\": " << juce::String (engine.getTransitionProgress(), 3)
                 << ", \"loadsA\": " << loadsA
                 << ", \"loadsB\": " << loadsB
                 << ", \"startCalls\": " << startCalls
                 << ", \"lastIncoming\": " << lastIncoming
                 << ", \"incomingDeckNow\": " << (1 - outgoingDeck)
                 << ", \"deckA\": {\"track\": \"" << pathOf (engine.deck (0))
                 << "\", \"pos\": " << juce::String (engine.deck (0).getPositionSeconds(), 2)
                 << ", \"dur\": " << juce::String (engine.deck (0).getDurationSeconds(), 2)
                 << ", \"playing\": " << (engine.deck (0).isPlaying() ? "true" : "false") << "}"
                 << ", \"deckB\": {\"track\": \"" << pathOf (engine.deck (1))
                 << "\", \"pos\": " << juce::String (engine.deck (1).getPositionSeconds(), 2)
                 << ", \"dur\": " << juce::String (engine.deck (1).getDurationSeconds(), 2)
                 << ", \"playing\": " << (engine.deck (1).isPlaying() ? "true" : "false") << "}"
                 << ", \"status\": \"" << statusLabel.getText() << "\"}}";
            std::printf ("%s\n", line.toRawUTF8());
        }
    }

    if ((second % 9) == 3)
    {
        soakFilterSign = -soakFilterSign;
        deckA->setFilterAmount (soakFilterSign > 0 ? 0.45 : -0.6);
    }

    if ((second % 13) == 7)
        deckB->setFilterAmount ((second % 26) == 7 ? -0.4 : 0.3);

    if ((second % 11) == 0)
        deckB->applyEqDb ((second / 11) % 3, ((second / 11) % 2) == 0 ? -6.0 : 0.0);

    if ((second % 11) == 5)
        deckA->applyEqDb ((second / 11) % 3, ((second / 11) % 2) == 0 ? 3.0 : 0.0);

    if ((second % 23) == 5 || (second % 23) == 6)
        tapTempo.tap (juce::Time::getMillisecondCounterHiRes() / 1000.0);

    if ((second % 23) == 6 && tapTempo.hasTempo())
    {
        const double bpm = tapTempo.getBpm();
        engine.setEchoTempoOverride (bpm);
        fxView->setTapTempo (bpm, true);
    }

    if ((second % 17) == 9)
    {
        const int division = (second / 17) % 3;
        engine.setEchoDivision (division);
        fxView->setDivision (division);
    }

    if ((second % 19) == 12)
    {
        const float mix = ((second / 19) % 2) == 0 ? 0.45f : 0.25f;
        engine.setEchoMix (mix);
        fxView->setEchoMix (mix);
    }

    if ((second % 29) == 20)
    {
        const float mix = ((second / 29) % 2) == 0 ? 0.35f : 0.15f;
        engine.setReverbMix (mix);
        fxView->setReverbMix (mix);
    }
}

juce::String MainComponent::soakReport()
{
    const double wall = soakStartMs > 0
                            ? (juce::Time::currentTimeMillis() - soakStartMs) / 1000.0
                            : 0.0;
    const double recorded = engineSource != nullptr
                                ? static_cast<double> (engineSource->samplesWritten.load (std::memory_order_relaxed))
                                  / juce::jmax (1.0, recordingRate)
                                : 0.0;
    const int dropped = engineSource != nullptr ? engineSource->droppedBlocks.load (std::memory_order_relaxed) : 0;

    juce::String json;
    json << "{\"soak\": {\"wallSeconds\": " << juce::String (wall, 1)
         << ", \"recordedSeconds\": " << juce::String (recorded, 3)
         << ", \"droppedBlocks\": " << dropped
         << ", \"transitions\": " << soakTransitions
         << ", \"masterPeak\": " << juce::String (engine.getMasterPeak(), 4)
         << ", \"limiterReductionDb\": " << juce::String (engine.getLimiterReductionDb(), 2)
         << ", \"queueTracks\": " << queue.getNumTracks()
         << ", \"waveformZoom\": " << juce::String (deckA->getWaveformZoom(), 1)
         << ", \"cuePadsA\": \"" << deckA->cuePadState().replace ("\"", "\\\"") << "\""
         << ", \"cuePadsB\": \"" << deckB->cuePadState().replace ("\"", "\\\"") << "\""
         << ", \"queueIndex\": " << queue.getCurrentIndex()
         << ", \"queueRunning\": " << (autoMixRunning ? "true" : "false")
         << ", \"crossfader\": " << juce::String (engine.getCrossfader(), 2)
      << ", \"deckAPos\": " << juce::String (engine.deck (0).getPositionSeconds(), 2)
         << ", \"deckBPos\": " << juce::String (engine.deck (1).getPositionSeconds(), 2)
         << ", \"deckAPlaying\": " << (engine.deck (0).isPlaying() ? "true" : "false")
         << ", \"deckBPlaying\": " << (engine.deck (1).isPlaying() ? "true" : "false")
         << ", \"status\": \"" << statusLabel.getText() << "\""
         << ", \"loadingA\": " << ((loadJobA != nullptr && loadJobA->isThreadRunning()) ? "true" : "false")
         << ", \"loadingB\": " << ((loadJobB != nullptr && loadJobB->isThreadRunning()) ? "true" : "false")
         << ", \"scanning\": " << (libraryScanner.isScanning() ? "true" : "false")
         << ", \"transition\": " << static_cast<int> (engine.getTransitionState())
         << ", \"peakRssMb\": " << (soakPeakRssBytes() / (1024 * 1024))
         << ", \"playing\": " << ((engine.deck (0).isPlaying() || engine.deck (1).isPlaying()) ? "true" : "false")
         << ", \"recording\": " << (recorderWriter != nullptr ? "true" : "false")
         << ", \"file\": \"" << recordingFile.getFileName() << "\"}}";
    return json;
}

void MainComponent::stageForCapture()
{
    auto& deckZero = engine.deck (0);
    auto& deckOne = engine.deck (1);

    const double durationA = deckZero.getDurationSeconds();
    const double durationB = deckOne.getDurationSeconds();

    if (durationA > 20.0)
        deckZero.seekSeconds (durationA * 0.45);

    if (durationB > 20.0)
        deckOne.seekSeconds (durationB * 0.22);

    // The cues are left alone: the analysis pass put them on the track when it loaded,
    // and the still has to show what the app really does. The staging used to paint its
    // own three and two markers at fractions of the track, which is why the pictures
    // showed three lit pads on one deck and two on the other while the app reported four
    // on each.

    // The loop is placed from the position the deck was just sent to, not from
    // the position it publishes: the seek is applied on the next audio block.
    const double loopBpm = deckZero.getBpm();
    if (loopBpm > 0.0 && durationA > 20.0)
    {
        const double beatSeconds = 60.0 / loopBpm;
        const double target = durationA * 0.45;
        const double firstBeat = deckZero.getFirstBeatSeconds();
        const double beatsIn = (target - firstBeat) / beatSeconds;
        const double start = firstBeat + std::floor (beatsIn) * beatSeconds;

        deckZero.setLoop (true, start, start + 4.0 * beatSeconds);
        deckA->setLoopState (true, 4);
    }

    // The capture engages one deck's filter, so the still shows the knob and its
    // readout in a working position rather than only at the centre.
    engine.deck (1).setFilterAmount (0.35f);
    deckB->setFilterAmount (0.35);

}

juce::String MainComponent::captureState()
{
    const int decks = (engine.deck (0).hasTrack() ? 1 : 0) + (engine.deck (1).hasTrack() ? 1 : 0);

    return "decks=" + juce::String (decks)
           + " library=" + juce::String (libraryModel.countAnalysed()) + "/" + juce::String (libraryModel.getNumEntries())
           + " scanning=" + juce::String (libraryScanner.isScanning() ? 1 : 0)
           + " transition=" + juce::String (static_cast<int> (engine.getTransitionState()))
           + " progress=" + juce::String (engine.getTransitionProgress(), 2);
}

void MainComponent::proofSetMode (int modeIndex)
{
    modeBox.setSelectedId (juce::jlimit (1, 5, modeIndex + 1), juce::sendNotificationSync);
}

void MainComponent::proofSetBeats (int beats)
{
    // The faceplate offers bars now (4, 16 and 64), so no button means eight beats any
    // more: pressing the old button names asked the engine for 64 or 256 beats while the
    // check measured the windows of an 8 or 16 beat transition, and ECHO OUT read a deck
    // still playing where the handover should have been. The proof sets the engine's own
    // length, and the faceplate shows whichever of its choices that length is.
    applyTransitionBeats (beats);

    beats4.setToggleState (beats == 16, juce::dontSendNotification);
    beats8.setToggleState (beats == 64, juce::dontSendNotification);
    beats32.setToggleState (beats == 128, juce::dontSendNotification);
    beats16.setToggleState (beats == 256, juce::dontSendNotification);

    std::printf ("{\"modeBeats\": {\"asked\": %d, \"engine\": %d}}\n",
                 beats, engine.getTransitionBeats());
}

void MainComponent::proofClickPlay (int deck)
{
    (deck == 0 ? deckA : deckB)->clickPlay();
}

void MainComponent::proofClickTransition()
{
    transitionButton.triggerClick();
}

void MainComponent::mouseUp (const juce::MouseEvent& event)
{
    // The transition's own button is off the faceplate, and the chip that shows what the
    // transition is doing was only drawn: the automatic transition could be fired by the
    // queue and by a proof, and not by a person. The chip is the control, in the place a
    // DJ is already reading.
    if (pluginChipBounds.contains (event.getPosition()))
        transitionButton.triggerClick();
}

void MainComponent::proofClickTransitionChip()
{
    const auto centre = pluginChipBounds.getCentre().toFloat();
    const auto now = juce::Time::getCurrentTime();

    juce::MouseEvent event (juce::Desktop::getInstance().getMainMouseSource(), centre,
                            juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                            this, this, now, centre, now, 1, false);
    mouseUp (event);
}

void MainComponent::proofPrepareCombo()
{
    // The proofs fire transitions one after another and measure each inside a fixed
    // window, so they run on the bar's grid: waiting up to sixteen bars for a phrase is
    // the app's behaviour and is measured by the phrases case in the harness, not here.
    engine.setPhraseBeats (4);

    // Every combination starts from the same place: both decks at their beginning
    // and stopped, so one combo's leftovers cannot explain the next one's result.
    for (int index = 0; index < 2; ++index)
    {
        auto& deck = engine.deck (index);
        deck.setPlaying (false);
        deck.seekSeconds (0.0);
    }
}

void MainComponent::proofCueSetup()
{
    // Master on B and the cued deck on A, so the headphones and the room can be
    // told apart by the sound alone, not by the engine's own flags.
    crossfader.setValue (1.0, juce::sendNotificationSync);

    if (! engine.deck (0).isPlaying())
        deckA->clickPlay();

    if (! engine.deck (1).isPlaying())
        deckB->clickPlay();

    cueMixSlider.setValue (1.0, juce::sendNotificationSync);   // master only
    phonesSlider.setValue (0.0, juce::sendNotificationSync);

    // SPLIT is on by default, which puts the master on the left ear and the cue on
    // the right. The proof has to start from a plain headphone mix, or every window
    // measures the split rather than the control it just pressed.
    if (engine.isSplitOutput())
        splitButton.triggerClick();
}

bool MainComponent::proofDeckPlaying (int deckIndex)
{
    return engine.deck (juce::jlimit (0, 1, deckIndex)).isPlaying();
}

bool MainComponent::proofDeckRunning (int deckIndex)
{
    const int index = juce::jlimit (0, 1, deckIndex);
    auto& deck = engine.deck (index);
    const double position = deck.getPositionSeconds();
    const bool moved = std::abs (position - proofLastDeckPos[index]) > 1.0e-4;
    proofLastDeckPos[index] = position;

    return deck.isPlaying() && moved;
}

void MainComponent::proofCueRestart()
{
    // The test tracks are 24 seconds long and the proof runs longer than that, so
    // without this the last windows measure silence rather than the controls.
    for (int index = 0; index < 2; ++index)
    {
        engine.deck (index).seekSeconds (0.0);

        // Set the transport directly. A finished transition stops the outgoing deck
        // but leaves its PLAY button lit, so a guarded click there toggles the button
        // off and the deck never starts again.
        if (! engine.deck (index).isPlaying())
            engine.deck (index).setPlaying (true);
    }
}

void MainComponent::proofCueStep (int step)
{
    // Every step is the control a person would touch, not the engine behind it.
    switch (step)
    {
        // Set the state rather than toggling it: a toggle whose lit state already
        // disagrees with the engine turns the cue off and the case then measures the
        // opposite of what it asked for. That is why this line swung between runs.
        case 0: deckA->applyPfl (true); break;                                 // cue A on
        case 1: cueMixSlider.setValue (0.0, juce::sendNotificationSync); break; // cue only
        case 2: cueMixSlider.setValue (1.0, juce::sendNotificationSync); break; // master only
        case 3: phonesSlider.setValue (-12.0, juce::sendNotificationSync); break;
        case 4: phonesSlider.setValue (0.0, juce::sendNotificationSync); break;
        case 5: splitButton.setToggleState (true, juce::sendNotificationSync); break;   // split on
        case 6: splitButton.setToggleState (false, juce::sendNotificationSync); break;  // split off
        case 7: deckA->applyPfl (false); break;                                // cue A off
        case 8: fxView->turnEchoMix (0.6); break;                              // echo up
        case 9: fxView->clickCueFx(); break;                                   // CUE FX toggle
        // The cued deck's transport, set directly: a guarded click on a deck that has
        // run out toggles its lit PLAY button off and the deck never starts again.
        case 10: engine.deck (0).setPlaying (false); break;                    // stop deck A
        case 11:
            engine.deck (0).seekSeconds (0.0);
            engine.deck (0).setPlaying (true);
            break;                                                            // deck A from the top
        default: break;
    }
}

juce::String MainComponent::proofCueState()
{
    return "{\"cue\": {\"crossfader\": " + juce::String (engine.getCrossfader(), 2)
           + ", \"anyCued\": " + juce::String (engine.isAnyDeckCued() ? "true" : "false")
           + ", \"cueMix\": " + juce::String (engine.getCueMix(), 2)
           + ", \"phonesDb\": " + juce::String (engine.getPhonesLevelDb(), 1)
           + ", \"split\": " + juce::String (engine.isSplitOutput() ? "true" : "false")
           + ", \"deckAPlaying\": " + juce::String (engine.deck (0).isPlaying() ? "true" : "false")
           + ", \"deckBPlaying\": " + juce::String (engine.deck (1).isPlaying() ? "true" : "false")
           + ", \"deckAPos\": " + juce::String (engine.deck (0).getPositionSeconds(), 2)
           + ", \"deckBPos\": " + juce::String (engine.deck (1).getPositionSeconds(), 2)
           + ", \"cuePeak\": " + juce::String (engine.getCuePeak(), 6)
           + ", \"cueFxOn\": " + juce::String (engine.isCueEffectsEnabled() ? "true" : "false")
           + ", \"phonesFile\": \"" + phonesRecordingFile.getFileName() + "\""
           + ", \"phonesSamples\": " + juce::String (engineSource != nullptr
                                                       ? engineSource->phonesSamplesWritten.load (std::memory_order_relaxed) : 0)
           + ", \"masterSamples\": " + juce::String (engineSource != nullptr
                                                       ? engineSource->samplesWritten.load (std::memory_order_relaxed) : 0)
           + "}}";
}

void MainComponent::proofModeSetup (int mode, int beats)
{
    // One clean case: the outgoing deck alone and playing, the incoming deck stopped
    // at its beginning, the crossfader on the outgoing side and no tempo match, so
    // the mode's own effect is the only thing that changes the sound.
    proofPrepareCombo();
    proofSetMode (mode);
    proofSetBeats (beats);
    crossfader.setValue (0.0, juce::sendNotificationSync);
    engine.clearTransitionStart();

    // Start the outgoing deck from the top every case. A blind clickPlay toggles the
    // button, so if the deck was still running the click stopped it and the case then
    // measured a silent deck; only click when the engine says it is stopped.
    engine.deck (0).seekSeconds (0.0);
    engine.deck (1).seekSeconds (0.0);

    if (! engine.deck (0).isPlaying())
        deckA->clickPlay();
}

void MainComponent::applySync (int deckIndex)
{
    const int other = 1 - deckIndex;
    const double otherBpm = engine.deck (other).getBpm();
    const double otherRate = engine.deck (other).getRate();
    const double ownBpm = engine.deck (deckIndex).getBpm();

    if (otherBpm <= 0.0 || ownBpm <= 0.0)
    {
        setStatus ("LOAD A TRACK ON BOTH DECKS TO SYNC", true);
        return;
    }

    // The tempo to match is what the other deck is *playing*, not the tempo of the
    // file it loaded. Using the file's tempo meant SYNC was wrong the moment the
    // other deck was itself shifted, and pressing the two buttons in turn made the
    // decks chase each other and never lock.
    const double wanted = (otherBpm * otherRate) / ownBpm;
    engine.deck (deckIndex).setRate (wanted);

    auto& view = deckIndex == 0 ? *deckA : *deckB;
    view.setRate (engine.deck (deckIndex).getRate());
    view.setSyncState (true);

    const double played = ownBpm * engine.deck (deckIndex).getRate();

    setStatus ("DECK " + juce::String (deckIndex == 0 ? "A" : "B") + " SYNCED TO DECK "
               + juce::String (deckIndex == 0 ? "B" : "A") + "  "
               + juce::String (played, 1) + " BPM");
}

void MainComponent::proofDeckControl (int step)
{
    // One deck control per call, pressed the way a person presses it: the button's
    // own click, or the knob's slider moved to a value so its handler runs.
    auto& deckView = *deckA;

    switch (step)
    {
        case 0:  deckView.clickSync(); break;
        case 1:  deckView.clickPfl(); break;
        case 2:  deckView.clickLoop(); break;
        case 3:  deckView.clickLoopLength (8); break;
        case 4:  deckView.clickLoop(); break;
        case 5:  deckView.turnGain (-6.0); break;
        case 6:  deckView.turnGain (0.0); break;
        case 7:  deckView.turnEq (0, -18.0); break;
        case 8:  deckView.turnEq (0, 0.0); break;
        case 9:  deckView.turnFilter (-0.8); break;
        case 10: deckView.turnFilter (0.0); break;
        case 11: deckView.clickCue (0); break;
        case 12: deckView.clickCue (0); break;
        case 13: deckView.turnEq (1, -18.0); break;
        case 14: deckView.turnEq (1, 0.0); break;
        case 15: deckView.turnEq (2, -18.0); break;
        case 16: deckView.turnEq (2, 0.0); break;
        default: break;
    }
}

void MainComponent::proofRecordToggle()
{
    recordButton.triggerClick();
}

void MainComponent::proofCrossfade (int quarter)
{
    crossfader.setValue (juce::jlimit (0, 4, quarter) * 0.25, juce::sendNotificationSync);
}

bool MainComponent::deckReady (int deckIndex)
{
    return engine.deck (juce::jlimit (0, 1, deckIndex)).getDurationSeconds() > 0.0;
}

void MainComponent::proofKeepDeckPlaying (int step)
{
    const int decks = step == 7 ? 2 : 1;

    for (int index = 0; index < decks; ++index)
    {
        auto& deck = engine.deck (index);

        if (deck.getTrack() != nullptr && ! deck.isPlaying())
            deck.setPlaying (true);
    }
}

void MainComponent::proofQueueTwoTracks()
{
    if (libraryView->getNumEntries() < 2)
        return;

    libraryView->selectRow (0);
    addSelectedToQueue();
    libraryView->selectRow (1);
    addSelectedToQueue();
}

void MainComponent::proofDeckSetup (int step)
{
    deckCaseIndex = step;

    // A flat deck, playing from the top: gain and EQ neutral, filter open, crossfader
    // on deck A. One process per case, so nothing from the last control can colour
    // this one's measurement.
    proofPrepareCombo();
    crossfader.setValue (0.0, juce::sendNotificationSync);

    deckA->turnGain (0.0);
    deckA->turnEq (0, 0.0);
    deckA->turnEq (1, 0.0);
    deckA->turnEq (2, 0.0);
    deckA->turnFilter (0.0);

    engine.deck (0).seekSeconds (0.0);

    // The PLAY case is the one case that starts stopped: if the setup pressed the
    // button, the press at six seconds would pause a running deck instead of starting
    // it, and the case would measure the opposite of what it asked for.
    if (deckCaseIndex == 20)
    {
        engine.deck (0).setPlaying (false);
        deckA->setPlayingState (false);
        engine.deck (0).seekSeconds (0.0);
        return;
    }

    // Press the button, then make sure the transport actually started. A click on a
    // button whose lit state disagrees with the engine toggles it off, and the case
    // then measures a silent deck: that is how the crossfader and jog cases failed.
    deckA->clickPlay();

    if (! engine.deck (0).isPlaying())
        engine.deck (0).setPlaying (true);

    // The beat jump case jumps on deck B as well, and a stopped deck has no seam to
    // listen for, so both decks play.
    if (deckCaseIndex == 21)
    {
        // Four beats, the length a jump is measured at, chosen on both decks the way a
        // performer chooses it before he jumps.
        deckA->clickLoopLength (4);
        deckB->clickLoopLength (4);
        engine.deck (1).seekSeconds (0.0);
        deckB->clickPlay();

        if (! engine.deck (1).isPlaying())
            engine.deck (1).setPlaying (true);

        // Both decks through the middle of the crossfader, so the recording carries deck
        // B as well and a break at its jump is something the recording can hear.
        crossfader.setValue (0.5, juce::sendNotificationSync);
    }

    // The crossfader case needs both decks sounding: one level falling while the
    // other rises is the whole claim.
    if (deckCaseIndex == 7)
    {
        engine.deck (1).seekSeconds (0.0);
        deckB->clickPlay();

        if (! engine.deck (1).isPlaying())
            engine.deck (1).setPlaying (true);
    }

    // The queue cases need a row selected, the way a person selects one before
    // pressing +.
    if (deckCaseIndex == 10 || deckCaseIndex == 14)
    {
        if (libraryView->getNumEntries() > 0)
            libraryView->selectRow (0);
    }
}

void MainComponent::proofDeckStep (int step)
{
    switch (step)
    {
        case 0: deckA->turnGain (-6.0); break;
        case 1: deckA->turnEq (0, -18.0); break;
        case 2: deckA->turnEq (1, -18.0); break;
        case 3: deckA->turnEq (2, -18.0); break;
        case 4: deckA->turnFilter (-0.8); break;
        case 5: deckA->clickLoopLength (4); deckA->clickLoop(); break;
        case 6: deckA->clickSync(); break;
        case 7: deckA->clickCue (0); break;
        case 8: deckA->clickWaveform (0.6); break;              // jog: seek to 60%
        case 9: deckA->setWaveformZoom (30.0); break;           // zoom out to 30 s
        case 10: addSelectedToQueue(); break;                   // queue the selected row
        case 11: deckA->clickLoopLength (1); deckA->clickLoop(); break;
        case 12: deckA->clickLoopLength (2); deckA->clickLoop(); break;
        case 13: deckA->clickLoopLength (8); deckA->clickLoop(); break;
        case 14: proofQueueTwoTracks(); queueView->clickStart(); break;   // auto-mix
        // The hot cue row: the first press sets a cue at the playhead, the second
        // jumps back to it, so this case is pressed twice (tick 6 and tick 12).
        case 16: deckA->clickCue (2); break;
        case 17: deckA->clickEject(); break;
        // The master echo: the mix is turned up, then the deck is stopped. What the
        // echo is for is the tail that keeps sounding after the source has gone, so
        // that is what gets measured. Step 19 is the stop, pressed at tick 12.
        case 18: fxView->turnEchoMix (0.7); break;
        // The deck's own echo, on the deck rather than on the room.
        case 19: deckA->turnDeckFx (0.7); break;
        // The stop both echo cases press at twelve seconds: the tail is what proves
        // either effect, and it only exists once the transport is off.
        case 20: deckA->clickPlay(); break;
        // The loop released by the same button that set it: the case presses this
        // twelve seconds in, and the recording has to stop repeating.
        case 21: deckA->clickLoop(); break;
        // Beat jump, four beats forward and four back, then the same on deck B: the
        // playhead has to land on a beat of the grid both ways, and the recording has
        // to keep sounding across the seam.
        case 22: deckA->clickBeatJump (1); break;
        case 23: deckA->clickBeatJump (-1); break;
        case 24: deckB->clickBeatJump (1); break;
        case 25: deckB->clickBeatJump (-1); break;
        // The looper: in on one beat, out on a later one, then halved and doubled, then
        // released by the same button that starts a loop.
        case 26: deckA->clickLoopIn(); break;
        case 27: deckA->clickLoopOut(); break;
        case 28: deckA->clickLoopScale (2.0); break;
        case 29: deckA->clickLoopScale (0.5); break;
        case 30: deckA->clickLoop(); break;
        // The long lengths: the bar pads are pressed, then the jump pair, so the proof
        // measures the length a performer chose and not one the harness set behind the
        // faceplate. Eight, sixteen and thirty-two bars, forward and back on deck A.
        case 31: deckA->clickBarLength (8); break;
        case 32: deckA->clickBeatJump (1); break;
        case 33: deckA->clickBeatJump (-1); break;
        case 34: deckA->clickBarLength (16); break;
        case 35: deckA->clickBeatJump (1); break;
        case 36: deckA->clickBeatJump (-1); break;
        case 37: deckA->clickBarLength (32); break;
        case 38: deckA->clickBeatJump (1); break;
        case 39: deckA->clickBeatJump (-1); break;
        default: break;
    }
}

void MainComponent::proofStartStoppedDeck()
{
    for (int index = 0; index < 2; ++index)
    {
        auto& deck = engine.deck (index);

        if (deck.getTrack() == nullptr || deck.isPlaying())
            continue;

        // The harness tracks are 24 seconds long, so a deck that ran out is put
        // back to its start before the button is pressed: otherwise half the run
        // proves nothing but that a finished track stays finished.
        if (deck.getPositionSeconds() >= deck.getDurationSeconds() - 0.2)
            deck.seekSeconds (0.0);

        (index == 0 ? deckA : deckB)->clickPlay();
        return;
    }
}

void MainComponent::proofPrepareQueue()
{
    // Stage two decoded fixtures; only the queue widgets may start the queue or
    // select its bars. Use fresh playback positions for an isolated queue test.
    proofPrepareCombo();
    crossfader.setValue (0.0, juce::sendNotificationSync);
    queue.clear();

    for (int index = 0; index < 2; ++index)
    {
        const auto track = engine.deck (index).getTrack();
        if (track == nullptr)
            continue;

        const auto& info = track->info;
        queue.addTrack ({ info.filePath, info.title, info.bpm, info.firstBeatSeconds,
                          info.durationSeconds, info.key });
    }

    queue.setCurrentIndex (0);
    showTab (1);
    queueView->refresh();
}

void MainComponent::proofClickQueueStart()
{
    queueView->clickStart();
}

void MainComponent::proofSetQueueRunning (bool running)
{
    // START is a toggle, so pressing it to stop a queue that has already stopped
    // starts it again. The proof needs the state, not the toggle.
    if (running && ! autoMixRunning)
        startAutoMix();
    else if (! running && autoMixRunning)
        stopAutoMix();
}

juce::String MainComponent::midiMapJson() const
{
    juce::StringArray names;

    for (int i = 0; i < midiMapping.getNumBindings(); ++i)
    {
        const auto binding = midiMapping.getBinding (i);
        names.add (juce::String ("\"") + binding.target.name() + "\"");
    }

    return "[" + names.joinIntoString (", ") + "]";
}

void MainComponent::runMidiLearnProof()
{
    // CC 90 on channel 5 is not in the DDJ-REV1 profile, so it starts unbound and the
    // only way it can end up driving anything is through LEARN.
    const int channel = 5;
    const int number = 90;
    const auto move = [channel, number] (int value)
    {
        return juce::MidiMessage::controllerEvent (channel, number, value);
    };

    // Pick the control to learn, the way a hand picks it in the list.
    const auto& targets = midiLearnTargets();
    bool choseTarget = false;

    for (size_t i = 0; i < targets.size(); ++i)
        if (targets[i].name() == "DECK A FADER")
        {
            midiTargetBox.setSelectedId (static_cast<int> (i) + 1, juce::dontSendNotification);
            choseTarget = true;
            break;
        }

    const bool wasBound = midiMapping.targetFor (move (0)).isValid();

    if (! midiLearnArmed)
    {
        midiLearnButton.triggerClick();

        // triggerClick posts the click to the message queue, so the button's own
        // handler has not run yet. Let the queue run before asking whether it armed.
        juce::MessageManager::getInstance()->runDispatchLoopUntil (150);
    }

    const bool armed = midiLearnArmed;

    handleMidiOnMessageThread (move (0));      // the first move is the one it learns

    const auto learned = midiMapping.targetFor (move (0));
    const bool disarmed = ! midiLearnArmed;

    handleMidiOnMessageThread (move (127));
    const double gainHigh = engine.deck (0).getGainDb();

    handleMidiOnMessageThread (move (0));
    const double gainLow = engine.deck (0).getGainDb();

    midiLearnProofJson = "{\"choseTarget\": " + juce::String (choseTarget ? "true" : "false")
                         + ", \"wasBound\": " + juce::String (wasBound ? "true" : "false")
                         + ", \"armed\": " + juce::String (armed ? "true" : "false")
                         + ", \"disarmed\": " + juce::String (disarmed ? "true" : "false")
                         + ", \"learned\": \"" + (learned.isValid() ? learned.name() : juce::String ("UNMAPPED")) + "\""
                         + ", \"gainHigh\": " + juce::String (gainHigh, 2)
                         + ", \"gainLow\": " + juce::String (gainLow, 2)
                         + "}";
}

void MainComponent::runAudioDeviceProof()
{
    // The engine's own render count, not the recorder's: nothing is being written to
    // disk in this pass, and samplesWritten only moves while a file is open.
    const juce::int64 samplesBefore = engine.getRenderedSamples();

    // The list the selector actually offers, read from the control rather than from the
    // device manager: what a person sees in the menu is what has to be right.
    juce::StringArray offered;

    for (int i = 0; i < audioDeviceBox.getNumItems(); ++i)
        offered.add (audioDeviceBox.getItemText (i));

    auto* current = deviceManager.getCurrentAudioDevice();
    const juce::String currentName = current != nullptr ? current->getName() : juce::String();

    int deviceId = 0;

    for (int i = 0; i < audioDeviceBox.getNumItems(); ++i)
        if (audioDeviceBox.getItemText (i) == currentName)
            deviceId = i + 1;

    // Move the selector twice, the way a hand does: to the system default and then to
    // the named device. Two physical outputs would be needed to prove a switch between
    // two different ones; what this proves is that the control reopens audio and that
    // the engine keeps rendering across the reopen.
    audioDeviceBox.setSelectedId (1, juce::sendNotificationSync);
    juce::Thread::sleep (150);

    if (deviceId > 0)
    {
        audioDeviceBox.setSelectedId (deviceId, juce::sendNotificationSync);
        juce::Thread::sleep (250);
    }

    // Reopening the device resets the engine, so the count starts again from zero.
    // What has to be shown is that it keeps climbing afterwards, which is the thing
    // that would fail if the selector left the app silent.
    const juce::int64 samplesAfter = engine.getRenderedSamples();
    juce::Thread::sleep (300);
    const juce::int64 samplesLater = engine.getRenderedSamples();

    auto* reopened = deviceManager.getCurrentAudioDevice();

    audioDeviceProofJson = "{\"offered\": \"" + offered.joinIntoString ("|") + "\""
                           + ", \"namedDevice\": \"" + currentName + "\""
                           + ", \"selectedId\": " + juce::String (deviceId)
                           + ", \"deviceOpen\": " + juce::String (deviceOpen ? "true" : "false")
                           + ", \"reopenedName\": \"" + (reopened != nullptr ? reopened->getName() : juce::String()) + "\""
                           + ", \"status\": \"" + deviceDescription + "\""
                           + ", \"samplesBefore\": " + juce::String (samplesBefore)
                           + ", \"samplesAfter\": " + juce::String (samplesAfter)
                           + ", \"samplesLater\": " + juce::String (samplesLater)
                           + "}";
}

void MainComponent::proofPressLoad (int deckIndex)
{
    (deckIndex == 0 ? *deckA : *deckB).clickLoad();
}

void MainComponent::proofPressEject (int deckIndex)
{
    (deckIndex == 0 ? *deckA : *deckB).clickEject();
}

void MainComponent::proofPressTap()
{
    fxView->clickTap();
}

void MainComponent::proofStartLoadRace (const juce::File& first, const juce::File& second)
{
    loadRaceFirst = first.getFullPathName();
    loadRaceSecond = second.getFullPathName();

    trail::write ("PROOF  two loads into deck A, the second during the first");

    loadIntoDeck (0, first);
    loadIntoDeck (0, second);
}

bool MainComponent::proofLoadRaceDone() const
{
    const bool currentIdle = (loadJobA == nullptr || ! loadJobA->isThreadRunning())
                             && (loadJobB == nullptr || ! loadJobB->isThreadRunning());

    bool parkedRunning = false;

    for (const auto& job : retiredJobs)
        if (job != nullptr && job->isThreadRunning())
            parkedRunning = true;

    return currentIdle && ! parkedRunning;
}

juce::String MainComponent::proofLoadRaceState() const
{
    // The second file is the one the deck must end up holding. The first one's
    // result arriving late is exactly the bug: it looks like a successful load and
    // it is the wrong track.
    const auto held = deckTrackName (0);
    const auto wanted = juce::File (loadRaceSecond).getFileName();
    const bool pass = wanted.isNotEmpty() && held.equalsIgnoreCase (wanted);

    return juce::String ("{\"loadRace\": {\"first\": \"") + juce::File (loadRaceFirst).getFileName()
         + "\", \"second\": \"" + wanted
         + "\", \"held\": \"" + held
         + "\", \"pass\": " + (pass ? "true" : "false") + "}}";
}

juce::String MainComponent::proofLoadState() const
{
    const auto describe = [this] (int deckIndex)
    {
        const auto& deck = engine.deck (deckIndex);
        const auto track = deck.getTrack();
        const auto key = track != nullptr ? track->info.key : KeySignature();

        return juce::String ("{\"name\": \"") + deckTrackName (deckIndex)
             + "\", \"hasTrack\": " + (deck.hasTrack() ? "true" : "false")
             + ", \"bpm\": " + juce::String (deck.getBpm(), 2)
             + ", \"duration\": " + juce::String (deck.getDurationSeconds(), 2)
             + ", \"keyValid\": " + (key.isValid() ? "true" : "false")
             + ", \"keyRoot\": " + juce::String (key.root)
             + ", \"keyMinor\": " + (key.isMinor ? "true" : "false") + "}";
    };

    return juce::String ("{\"loadState\": {\"deckA\": ") + describe (0)
         + ", \"deckB\": " + describe (1)
         + ", \"loadsA\": " + juce::String (loadsA)
         + ", \"loadsB\": " + juce::String (loadsB)
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::proofJogPrepare()
{
    auto& deck = engine.deck (0);
    deck.setPlaying (false);
    deckA->setPlayingState (false);
    deck.seekSeconds (5.0);
}

void MainComponent::proofJogTicks (int ticks)
{
    // The messages a DDJ-REV1 sends: CC 0x22 on channel 1, one to sixty-three forward
    // and sixty-five to a hundred and twenty-seven back.
    const int value = ticks >= 0 ? juce::jlimit (1, 63, ticks)
                                 : juce::jlimit (65, 127, 128 + ticks);
    handleMidiOnMessageThread (juce::MidiMessage::controllerEvent (1, 0x22, value));
}

void MainComponent::proofJogTouch (bool touched)
{
    handleMidiOnMessageThread (juce::MidiMessage::noteOn (1, 0x36,
                                                          static_cast<juce::uint8> (touched ? 127 : 0)));
}

void MainComponent::proofJogPlay()
{
    deckA->setPlayingState (false);
    deckA->clickPlay();
}

juce::String MainComponent::proofJogState (const juce::String& phase) const
{
    const auto& deck = engine.deck (0);

    return juce::String ("{\"jog\": {\"phase\": \"") + phase
         + "\", \"pos\": " + juce::String (deck.getPositionSeconds(), 4)
         + ", \"rate\": " + juce::String (deck.getRate(), 4)
         + ", \"scrubbing\": " + (deck.isScrubbing() ? "true" : "false")
         + ", \"playing\": " + (deck.isPlaying() ? "true" : "false")
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::proofPressPlay (int deckIndex)
{
    (deckIndex == 0 ? *deckA : *deckB).clickPlay();
}

juce::String MainComponent::proofLiveState() const
{
    const auto state = engine.getTransitionState();
    const char* name = state == MixEngine::TransitionState::idle ? "IDLE"
                     : (state == MixEngine::TransitionState::armed ? "ARMED"
                     : (state == MixEngine::TransitionState::running ? "RUNNING" : "TAIL"));

    return juce::String ("{\"live\": {\"state\": \"") + name
         + "\", \"stateIndex\": " + juce::String (static_cast<int> (state))
         + ", \"progress\": " + juce::String (engine.getTransitionProgress(), 3)
         + ", \"deckAPeak\": " + juce::String (engine.deck (0).getPeakLevel(), 4)
         + ", \"deckBPeak\": " + juce::String (engine.deck (1).getPeakLevel(), 4)
         + ", \"deckAPlaying\": " + (engine.deck (0).isPlaying() ? "true" : "false")
         + ", \"deckBPlaying\": " + (engine.deck (1).isPlaying() ? "true" : "false")
         + ", \"mode\": \"" + modeBox.getText() + "\""
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::proofPlacePlayhead (double seconds)
{
    // Setup, not a control: the pad is what this proof measures, and a playhead placed
    // by the proof is a playhead in a known place.
    engine.deck (0).seekSeconds (seconds);
}

void MainComponent::proofStopDeckA()
{
    engine.deck (0).setPlaying (false);
    deckA->setPlayingState (false);
}

void MainComponent::proofPressCuePad (int pad)
{
    deckA->clickCue (pad);
}

juce::String MainComponent::proofCuePadState (int pad, bool afterRecall) const
{
    return juce::String ("{\"cuePad\": {\"pad\": ") + juce::String (pad + 1)
         + ", \"phase\": \"" + (afterRecall ? "recall" : "set") + "\""
         + ", \"pos\": " + juce::String (engine.deck (0).getPositionSeconds(), 4)
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

juce::String MainComponent::proofTapState() const
{
    juce::String intervals;

    for (size_t i = 1; i < recentTapSeconds.size(); ++i)
        intervals << (i > 1 ? ", " : "")
                  << juce::String (recentTapSeconds[i] - recentTapSeconds[i - 1], 4);

    return juce::String ("{\"tapState\": {\"taps\": ") + juce::String (tapTempo.getTapCount())
         + ", \"intervals\": [" + intervals + "]"
         + ", \"bpm\": " + juce::String (tapTempo.getBpm(), 3)
         + ", \"override\": " + juce::String (engine.getEchoTempoOverride(), 3)
         + ", \"divisionBeats\": " + juce::String (DeckEcho::beatsForDivision (engine.getEchoDivision()), 4)
         + ", \"delaySeconds\": " + juce::String (engine.getEchoDelaySeconds(), 4)
         + ", \"readout\": \"" + fxView->tapCaptionText() + "\""
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::runNoDeviceProof()
{
    // A machine with no audio hardware cannot be conjured on a CI runner, so the app
    // is put into the state such a machine leaves it in: no output device open at
    // all, and nothing rendering.
    deviceReopenSuppressed = true;
    deviceManager.removeAudioCallback (&sourcePlayer);
    sourcePlayer.setSource (nullptr);
    deviceManager.closeAudioDevice();

    deviceOpen = false;
    deviceDescription = {};
    deviceFormat = {};
    setStatus ("NO AUDIO OUTPUT: the system reports no output device", true);
    refreshAudioDevices();

    const bool noDevice = deviceManager.getCurrentAudioDevice() == nullptr;
    const juce::int64 samplesBefore = engine.getRenderedSamples();

    // PLAY pressed the way a hand presses it, with nothing to play through. The
    // button is put in its not-playing state first, so the click asks to start rather
    // than toggling a lit button off and never reaching the gate.
    deckA->setPlayingState (false);
    deckA->clickPlay();
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

    const juce::int64 samplesAfter = engine.getRenderedSamples();

    noDeviceProofJson = "{\"noDevice\": " + juce::String (noDevice ? "true" : "false")
                        + ", \"deviceOpen\": " + juce::String (deviceOpen ? "true" : "false")
                        + ", \"status\": \"" + statusLabel.getText() + "\""
                        + ", \"deckAPlaying\": " + juce::String (engine.deck (0).isPlaying() ? "true" : "false")
                        + ", \"deckAHasTrack\": " + juce::String (engine.deck (0).hasTrack() ? "true" : "false")
                        + ", \"selector\": \"" + audioDeviceBox.getText() + "\""
                        + ", \"samplesBefore\": " + juce::String (samplesBefore)
                        + ", \"samplesAfter\": " + juce::String (samplesAfter)
                        + "}";
}

juce::String MainComponent::midiProbeJson() const
{
    // A fixed list of messages the DDJ-REV1 sends, fed through the map the app is
    // actually holding. It proves the table, not the hardware: what arrives from a
    // real controller is what the MIDI panel shows.
    struct Probe { bool isNote; int channel; int number; const char* expected; };

    static const Probe probes[] =
    {
        { true,  1, 0x0B, "DECK A PLAY" },
        { true,  2, 0x0C, "DECK B CUE" },
        { true,  2, 0x58, "DECK B SYNC" },
        { false, 1, 0x00, "DECK A TEMPO" },
        { false, 2, 0x13, "DECK B FADER" },
        { false, 1, 0x0B, "DECK A EQ MID" },
        { false, 7, 0x17, "DECK A FILTER" },
        { false, 7, 0x1F, "CROSSFADER" },
        { false, 7, 0x08, "MASTER LEVEL" },
        { false, 7, 0x40, "BROWSE" },
        { true,  7, 0x46, "LOAD DECK A" },
        { true,  8, 0x03, "DECK A HOT CUE 4" },
        { true,  8, 0x12, "DECK A LOOP 4" },
        { true, 10, 0x00, "DECK B HOT CUE 1" },
    };

    juce::StringArray parts;
    int matched = 0;
    const int total = static_cast<int> (sizeof (probes) / sizeof (probes[0]));

    for (const auto& probe : probes)
    {
        const auto message = probe.isNote ? juce::MidiMessage::noteOn (probe.channel, probe.number,
                                                                      (juce::uint8) 127)
                                          : juce::MidiMessage::controllerEvent (probe.channel, probe.number, 127);
        const auto target = midiMapping.targetFor (message);
        const bool ok = target.isValid() && target.name() == juce::String (probe.expected);

        if (ok)
            ++matched;

        parts.add (juce::String ("{\"message\": \"") + (probe.isNote ? "NOTE " : "CC ")
                   + juce::String (probe.number) + " CH " + juce::String (probe.channel)
                   + "\", \"target\": \"" + (target.isValid() ? target.name() : juce::String ("UNMAPPED"))
                   + "\", \"ok\": " + (ok ? "true" : "false") + "}");
    }

    return "{\"matched\": " + juce::String (matched) + ", \"total\": " + juce::String (total)
           + ", \"ok\": " + (matched == total ? "true" : "false")
           + ", \"cases\": [" + parts.joinIntoString (", ") + "]}";
}

juce::String MainComponent::proofState (int combo)
{
    const auto deckJson = [] (const Deck& deck)
    {
        const auto track = deck.getTrack();
        return juce::String ("{\"track\": \"")
             + (track != nullptr ? juce::File (track->info.filePath).getFileName() : juce::String ("none"))
             + "\", \"pos\": " + juce::String (deck.getPositionSeconds(), 3)
             + ", \"dur\": " + juce::String (deck.getDurationSeconds(), 2)
             + ", \"bpm\": " + juce::String (deck.getBpm(), 4)
             + ", \"firstDownbeat\": " + juce::String (deck.getFirstDownbeatSeconds(), 4)
             + ", \"loop\": " + (deck.isLoopActive() ? "true" : "false")
             + ", \"loopStart\": " + juce::String (deck.getLoopStart(), 4)
             + ", \"loopEnd\": " + juce::String (deck.getLoopEnd(), 4)
             + ", \"playing\": " + (deck.isPlaying() ? "true" : "false")
             + ", \"peak\": " + juce::String (deck.getPeakLevel(), 4) + "}";
    };

    juce::String s;
    s << "{\"proof\": {\"combo\": " << combo
      << ", \"recordedSamples\": " << (engineSource == nullptr ? 0 : engineSource->samplesWritten.load())
      << ", \"queueBeats\": " << queue.getTransitionBeats()
      << ", \"queueIndex\": " << queue.getCurrentIndex()
      << ", \"queueStartSeconds\": " << juce::String (queue.planFor (0).startSeconds, 3)
      << ", \"queueRunning\": " << (autoMixRunning ? "true" : "false")
      << ", \"queueTracks\": " << queue.getNumTracks()
      << ", \"crossfader\": " << juce::String (engine.getCrossfader(), 2)
      << ", \"waveformZoom\": " << juce::String (deckA->getWaveformZoom(), 1)
      << ", \"mode\": \"" << modeBox.getText() << "\""
      << ", \"midiProfile\": \"" << midiProfileName << "\""
      << ", \"midiDevices\": \"" << midiDeviceNames.joinIntoString ("|") << "\""
      << ", \"midiBindings\": " << midiMapping.getNumBindings()
      << ", \"midiProbe\": " << midiProbeJson()
      << ", \"midiLearn\": " << (midiLearnProofJson.isNotEmpty() ? midiLearnProofJson : juce::String ("{}"))
      << ", \"audioDevice\": " << (audioDeviceProofJson.isNotEmpty() ? audioDeviceProofJson : juce::String ("{}"))
      << ", \"noDevice\": " << (noDeviceProofJson.isNotEmpty() ? noDeviceProofJson : juce::String ("{}"))
      << ", \"midiMap\": " << midiMapJson()
      << ", \"beats\": " << currentTransitionBeats
      << ", \"transition\": " << static_cast<int> (engine.getTransitionState())
      << ", \"startSample\": " << engine.getTransitionStartSample()
      << ", \"recordStart\": " << recordStartRendered
      << ", \"progress\": " << juce::String (engine.getTransitionProgress(), 3)
      << ", \"outgoing\": " << engine.getOutgoingDeck()
      << ", \"jumpPads\": [\"" << deckA->jumpBackText() << "\", \"" << deckA->jumpForwardText()
      << "\", \"" << deckB->jumpBackText() << "\", \"" << deckB->jumpForwardText() << "\"]"
      << ", \"lengthPads\": {\"A\": [\"" << deckA->lengthPadText (0) << "\", \"" << deckA->lengthPadText (1)
      << "\", \"" << deckA->lengthPadText (2) << "\", \"" << deckA->lengthPadText (3) << "\"], \"unitA\": \""
      << deckA->lengthUnitText() << "\", \"B\": [\"" << deckB->lengthPadText (0) << "\", \""
      << deckB->lengthPadText (1) << "\", \"" << deckB->lengthPadText (2) << "\", \""
      << deckB->lengthPadText (3) << "\"], \"unitB\": \"" << deckB->lengthUnitText() << "\"}"
      << ", \"lastJump\": {\"deck\": " << lastJump.deck
      << ", \"beats\": " << lastJump.beats
      << ", \"dir\": " << lastJump.direction
      << ", \"from\": " << juce::String (lastJump.from, 4)
      << ", \"to\": " << juce::String (lastJump.to, 4)
      << ", \"valid\": " << (lastJump.valid ? "true" : "false") << "}"
      << ", \"lastLoop\": {\"action\": \"" << lastLoopAction << "\""
      << ", \"start\": " << juce::String (lastLoopStart, 4)
      << ", \"end\": " << juce::String (lastLoopEnd, 4)
      << ", \"beats\": " << lastLoopBeats << "}"
      << ", \"displayPanelOpen\": " << (isDisplayPanelOpen() ? "true" : "false")
      << ", \"displayStyle\": " << displayStyle
      << ", \"displayScheme\": " << displayScheme
      << ", \"displayZoom\": " << displayZoom
      << ", \"displayGrid\": " << (displayGrid ? "true" : "false")
      << ", \"deckAControls\": {\"rate\": " << juce::String (engine.deck (0).getRate(), 4)
      << ", \"gainDb\": " << juce::String (engine.deck (0).getGainDb(), 2)
      << ", \"trimDb\": " << juce::String (engine.deck (0).getTrimDb(), 2)
      << ", \"deckBbpm\": " << juce::String (engine.deck (1).getBpm(), 2)
      << ", \"deckBrate\": " << juce::String (engine.deck (1).getRate(), 4)
      << ", \"bpmText\": \"" << deckA->tempoReadoutText() << "\""
      << ", \"syncLit\": " << (deckA->isSyncLit() ? "true" : "false")
      << ", \"playedBpm\": " << juce::String (engine.deck (0).getBpm() * engine.deck (0).getRate(), 3)
      << ", \"deckAbpm\": " << juce::String (engine.deck (0).getBpm(), 2)
      << ", \"lowDb\": " << juce::String (engine.deck (0).getEqDb (0), 2)
      << ", \"midDb\": " << juce::String (engine.deck (0).getEqDb (1), 2)
      << ", \"highDb\": " << juce::String (engine.deck (0).getEqDb (2), 2)
      << ", \"anyCued\": " << (engine.isAnyDeckCued() ? "true" : "false")
      << ", \"filter\": " << juce::String (engine.deck (0).getFilterAmount(), 3)
      << ", \"loopStart\": " << juce::String (engine.deck (0).getLoopStart(), 3)
      << ", \"loopEnd\": " << juce::String (engine.deck (0).getLoopEnd(), 3) << "}"
      << ", \"recordButton\": \"" << recordButton.getButtonText() << "\""
      << ", \"recordingFile\": \"" << recordingFile.getFileName() << "\""
      << ", \"recordingBytes\": " << (recordingFile.existsAsFile() ? recordingFile.getSize() : 0)
      << ", \"deviceOpen\": " << (deviceOpen ? "true" : "false")
      << ", \"device\": \"" << deviceDescription << "\""
      << ", \"cueDevice\": \"" << cueDeviceName << "\""
      << ", \"cueOnOwnDevice\": " << (cueOnItsOwnDevice() ? "true" : "false")
      << ", \"cueDeviceFrames\": " << (cueOutput != nullptr ? cueOutput->framesWritten() : 0)
      << ", \"status\": \"" << statusLabel.getText() << "\""
      << ", \"deckA\": " << deckJson (engine.deck (0))
      << ", \"deckB\": " << deckJson (engine.deck (1))
      << "}}";
    return s;
}

juce::String MainComponent::controllerOutputFor (const juce::StringArray& controllers,
                                                 const juce::StringArray& outputs)
{
    // Names differ by punctuation and by what the driver adds: the controller says
    // "DDJ-REV1", CoreAudio says "Pioneer DDJ-REV1", and a MIDI port may say
    // "DDJ-REV1 MIDI 1". Compared with everything but letters and digits removed, and
    // with either name containing the other.
    const auto squash = [] (juce::String text)
    {
        text = text.toUpperCase();
        juce::String out;

        for (auto character : text)
            if (juce::CharacterFunctions::isLetterOrDigit (character))
                out << character;

        return out;
    };

    for (const auto& controller : controllers)
    {
        const auto key = squash (controller);

        if (key.isEmpty())
            continue;

        for (const auto& output : outputs)
        {
            const auto candidate = squash (output);

            if (candidate.isEmpty())
                continue;

            if (candidate.contains (key) || key.contains (candidate))
                return output;
        }
    }

    return {};
}

void MainComponent::followControllerOutput()
{
    if (devicePinnedByUser || midiDeviceNames.isEmpty())
        return;

    juce::StringArray outputs;

    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        if (type == nullptr)
            continue;

        type->scanForDevices();

        for (const auto& name : type->getDeviceNames (false))
            outputs.add (name);
    }

    const auto wanted = controllerOutputFor (midiDeviceNames, outputs);

    if (wanted.isEmpty())
        return;

    auto* current = deviceManager.getCurrentAudioDevice();
    const auto currentName = current != nullptr ? current->getName() : juce::String();

    if (wanted == currentName || wanted == lastControllerOutputTried)
        return;

    lastControllerOutputTried = wanted;
    trail::write ("DEVICE  controller " + midiDeviceNames.joinIntoString (",")
                  + " has its own output: " + wanted + ", moving to it");

    openAudioDevice (wanted);
    refreshAudioDevices();

    if (deviceOpen)
        setStatus ("AUDIO IS ON " + wanted.toUpperCase() + ", THE CONTROLLER'S OWN OUTPUT");
    else
        setStatus ("THE CONTROLLER'S OUTPUT " + wanted.toUpperCase()
                       + " WOULD NOT OPEN, STILL ON " + currentName.toUpperCase(),
                   true);
}

void MainComponent::openAudioDevice (const juce::String& preferredName)
{
    deviceManager.removeAudioCallback (&sourcePlayer);
    sourcePlayer.setSource (nullptr);

    // An empty name asks for whatever macOS is currently using, so a fresh machine
    // and a machine whose headphones just unplugged both land somewhere real.
    auto error = deviceManager.initialise (0, 2, nullptr, true, preferredName);
    auto* device = deviceManager.getCurrentAudioDevice();

    // A device is asked for every output it has, not for two. An interface with four
    // outputs is the ordinary way a DJ hears the master in the room and the cue in the
    // headphones at the same time, and a two-channel open made that unreachable: the
    // routing could put the cue on outputs 3 and 4, but the device never had a 3 or a 4.
    if (error.isEmpty() && device != nullptr)
    {
        const int deviceOutputs = device->getOutputChannelNames().size();
        const int openOutputs = device->getActiveOutputChannels().countNumberOfSetBits();

        if (deviceOutputs > openOutputs && deviceOutputs > 2)
        {
            auto fullSetup = deviceManager.getAudioDeviceSetup();
            fullSetup.useDefaultOutputChannels = false;
            fullSetup.outputChannels.clear();
            fullSetup.outputChannels.setRange (0, deviceOutputs, true);

            const auto fullError = deviceManager.setAudioDeviceSetup (fullSetup, true);
            auto* opened = deviceManager.getCurrentAudioDevice();

            if (fullError.isNotEmpty() || opened == nullptr)
            {
                // Ask for more than the device will give and it may close entirely, which
                // leaves a DJ with no sound at all. The two-channel setup goes back.
                trail::write ("DEVICE  every output refused (" + juce::String (deviceOutputs)
                              + "): " + (fullError.isNotEmpty() ? fullError
                                                                : juce::String ("the device closed")));

                error = deviceManager.initialise (0, 2, nullptr, true, preferredName);
                device = deviceManager.getCurrentAudioDevice();
            }
            else
            {
                device = opened;
            }
        }
    }

    if (error.isNotEmpty() || device == nullptr)
    {
        deviceOpen = false;
        deviceDescription = {};
        deviceFormat = {};
        trail::write ("DEVICE  none: " + (error.isNotEmpty() ? error : juce::String ("no output device")));

        setStatus ("NO AUDIO OUTPUT: "
                   + (error.isNotEmpty() ? error
                                         : juce::String ("the system reports no output device")), true);
        return;
    }

    deviceOpen = true;
    deviceHasOpened = true;
    // A device is here: nothing is pending, and the next loss starts from a clean count.
    deviceReopenPending = false;
    deviceRetryAttempts = 0;

    trail::write ("DEVICE  opened " + device->getName() + "  "
                  + juce::String (device->getCurrentSampleRate(), 0) + " Hz  "
                  + juce::String (device->getCurrentBufferSizeSamples()) + " frames  "
                  + juce::String (device->getActiveOutputChannels().countNumberOfSetBits()) + " outputs");

    // Split shares one stereo output between the master and the cue, which is what a
    // laptop with no interface needs to pre-listen at all, and is wrong the moment there
    // are two pairs: a four-output device gets a real stereo master and a real stereo cue
    // without anyone touching a setting. The selector overrides this and persists it.
    {
        const int openOutputs = device->getActiveOutputChannels().countNumberOfSetBits();

        // Split is off unless he asks for it. It used to be on for every two-channel
        // device, and split on a stereo output puts the master in the left channel as a
        // mono sum and the cue in the right: he heard that as "the music sounds bad, not
        // hi-fi", and he was right, because it was one speaker and a mono fold. Two
        // channels carry a stereo master, shared with the cue, and the selector turns
        // split on when he wants to pre-listen through one output.
        engine.setSplitOutput (false);
        splitButton.setToggleState (false, juce::dontSendNotification);
        trail::write ("DEVICE  split off for " + juce::String (openOutputs)
                      + " outputs unless he turns it on");
    }

    // What this device was last set to, if it has been seen before. The default above is
    // the rule; this is the DJ's own choice overriding it, kept per device name.
    {
        auto& settings = outputSettings();
        const auto deviceName = device->getName();

        const int storedMaster = settings.getIntValue ("output.masterPair." + deviceName, -1);
        const int storedCue = settings.getIntValue ("output.cuePair." + deviceName, -1);

        if (storedMaster >= 0 && storedCue >= 0)
            engine.setOutputPairs (storedMaster, storedCue);

        if (settings.containsKey ("output.split." + deviceName))
            engine.setSplitOutput (settings.getBoolValue ("output.split." + deviceName));

        refreshOutputPairs();
    }

    if (engineSource == nullptr)
        engineSource = std::make_unique<MixEngineSource> (engine);

    sourcePlayer.setSource (engineSource.get());
    deviceManager.addAudioCallback (&sourcePlayer);

    // The engine and the recording both run at 48 kHz: the device is asked for it,
    // and if it cannot give it the file is written at whatever the device does run
    // at, which the status line then says.
    if (std::abs (device->getCurrentSampleRate() - 48000.0) > 1.0)
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.sampleRate = 48000.0;

        if (deviceManager.setAudioDeviceSetup (setup, true).isEmpty())
            device = deviceManager.getCurrentAudioDevice();
    }

    if (device == nullptr)
    {
        deviceOpen = false;
        deviceDescription = {};
        deviceFormat = {};
        setStatus ("NO AUDIO OUTPUT: the device closed while it was being configured", true);
        return;
    }

    deviceFormat = juce::String (device->getCurrentSampleRate() / 1000.0, 1) + " kHz  "
                 + juce::String (device->getCurrentBufferSizeSamples()) + " frames";

    deviceDescription = device->getName() + "  " + deviceFormat;

    setStatus (deviceDescription);

    // The master just changed, and the feed's idea of the master's rate went with it. If
    // the headphones are on a device of their own they are reopened against the new rate,
    // because a feed prepared for the old one steers towards a drift that is no longer there.
    reopenCueDeviceAfterMasterChange();
}

void MainComponent::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source != &deviceManager || deviceReopenSuppressed)
        return;

    if (deviceManager.getCurrentAudioDevice() != nullptr)
    {
        // Still have an output, so this is a change rather than a loss: the format on
        // the status line follows the device instead of going stale.
        describeCurrentDevice();
        return;
    }

    if (deviceReopenPending)
        return;

    // Retried from the timer, with a backoff, rather than straight away from this
    // callback: opening a device that is not there fires another change, and doing that
    // immediately turned into a loop that hammered the audio driver until the app fell
    // over on a machine with no output at all.
    deviceReopenPending = true;
    deviceRetryTicks = retryDelayTicks (deviceRetryAttempts);
}

void MainComponent::reopenAudioDevice()
{
    if (deviceReopenSuppressed || deviceManager.getCurrentAudioDevice() != nullptr)
        return;

    ++deviceRetryAttempts;

    trail::write ("DEVICE  the output went away; asking for one again (attempt "
                  + juce::String (deviceRetryAttempts) + ")");
    setStatus ("AUDIO OUTPUT LOST, RECONNECTING", true);

    openAudioDevice ({});

    // What the attempt did, on stdout, because the recovery path had no record a proof
    // could read: the device change proof could only report that the app ended with no
    // output, not whether it asked for one or what it was told when it did.
    std::printf ("{\"deviceReopen\": {\"attempt\": %d, \"hasDevice\": %s, \"deviceOpen\": %s}}\n",
                 deviceRetryAttempts,
                 deviceManager.getCurrentAudioDevice() != nullptr ? "true" : "false",
                 deviceOpen ? "true" : "false");
    std::fflush (stdout);

    if (! deviceOpen)
    {
        // The attempt itself fires another change, so the next one is scheduled here
        // rather than left to the callback.
        deviceReopenPending = true;
        deviceRetryTicks = retryDelayTicks (deviceRetryAttempts);
        setStatus ("NO AUDIO OUTPUT: the device went away and none came back", true);
    }
    else
    {
        deviceReopenPending = false;
        deviceRetryAttempts = 0;
    }
}

int MainComponent::retryDelayTicks (int attempts)
{
    // Two seconds, doubling to a ceiling of ten: a machine with no output settles into a
    // slow poll instead of a spin, and a device that comes back is still found quickly.
    const int seconds = juce::jmin (10, 2 << juce::jmin (3, juce::jmax (0, attempts)));
    return seconds * 30;
}

void MainComponent::describeCurrentDevice()
{
    auto* device = deviceManager.getCurrentAudioDevice();

    if (device == nullptr)
        return;

    deviceOpen = true;
    // A device that arrives through a change message rather than through an open is still
    // a device the app has: without this the app never learned it had one, so it never
    // noticed the loss either, and the device change proof measured an app that had gone
    // quiet without anything pending.
    deviceHasOpened = true;
    deviceFormat = juce::String (device->getCurrentSampleRate() / 1000.0, 1) + " kHz  "
                 + juce::String (device->getCurrentBufferSizeSamples()) + " frames";

    // Where the master goes and where the cue goes, in words, on the line he reads. A DJ
    // with an interface needs to see which pair is the room and which is the headphones;
    // a wrong choice used to be silent, and silence is what he reported from the REV1.
    const int outputs = device->getActiveOutputChannels().countNumberOfSetBits();
    juce::String routing;

    if (outputs >= 4)
        routing = "MASTER " + juce::String (engine.getMasterOutputPair() * 2 + 1) + "-"
                  + juce::String (engine.getMasterOutputPair() * 2 + 2) + "  CUE "
                  + juce::String (engine.getCueOutputPair() * 2 + 1) + "-"
                  + juce::String (engine.getCueOutputPair() * 2 + 2);
    else if (outputs == 2)
        routing = engine.isSplitOutput() ? juce::String ("MASTER LEFT  CUE RIGHT")
                                         : juce::String ("MASTER AND CUE SHARED");

    deviceDescription = device->getName() + "  " + (routing.isNotEmpty() ? routing + "  " : juce::String())
                        + deviceFormat;

    trail::write ("DEVICE  now " + deviceDescription);
}

void MainComponent::proofPressShow()
{
    revealButton.triggerClick();
}

juce::String MainComponent::proofExportState() const
{
    const auto file = recordingFile;
    const auto folder = file == juce::File() ? juce::File() : file.getParentDirectory();

    return juce::String ("{\"export\": {\"file\": \"") + file.getFileName()
         + "\", \"folder\": \"" + folder.getFullPathName()
         + "\", \"exists\": " + (file.existsAsFile() ? "true" : "false")
         + ", \"bytes\": " + juce::String (file.existsAsFile() ? file.getSize() : 0)
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::proofLoadRecordingFromLibrary()
{
    const auto path = recordingFile.getFullPathName();
    const int index = libraryModel.indexOfPath (path);

    if (index < 0)
        return;

    // Loading is a job on another thread: asking the deck to play here would be asking
    // before the file is on it, and the load then clears it. The runner starts playback
    // once the deck actually holds the recording.
    proofPressEject (0);
    loadFromLibrary (index, 0);
}

void MainComponent::proofPlayRecordingIfHeld()
{
    const auto path = recordingFile.getFullPathName();
    const auto track = engine.deck (0).getTrack();

    if (track == nullptr || track->info.filePath != path)
        return;

    if (! engine.deck (0).isPlaying())
        engine.deck (0).setPlaying (true);
}

juce::String MainComponent::proofRecordPlaybackState() const
{
    const auto path = recordingFile.getFullPathName();
    const int index = libraryModel.indexOfPath (path);
    const auto entry = index >= 0 ? libraryModel.getEntry (index) : LibraryEntry();
    auto& deck = const_cast<Deck&> (engine.deck (0));

    const bool holdingRecording = deck.getTrack() != nullptr
                                  && deck.getTrack()->info.filePath == path;

    juce::String json;
    json << "{\"recordLibrary\": {\"libraryEntries\": " << libraryModel.getNumEntries()
         << ", \"analysed\": " << libraryModel.countAnalysed()
         << ", \"rowIndex\": " << index
         << ", \"rowTitle\": \"" << entry.title
         << "\", \"rowBpm\": " << juce::String (entry.bpm, 1)
         << ", \"rowDuration\": " << juce::String (entry.durationSeconds, 2)
         << ", \"rowAnalysed\": " << (entry.analysed ? "true" : "false")
         << ", \"deckHoldsRecording\": " << (holdingRecording ? "true" : "false")
         << ", \"deckPlaying\": " << (deck.isPlaying() ? "true" : "false")
         << ", \"deckPosition\": " << juce::String (deck.getPositionSeconds(), 3)
         << ", \"deckDuration\": " << juce::String (deck.getDurationSeconds(), 3)
         << ", \"deckPeak\": " << juce::String (deck.getPeakLevel(), 4)
         << ", \"status\": \"" << statusLabel.getText()
         << "\"}}";

    return json;
}

void MainComponent::proofSetCue (int pad, double seconds)
{
    // The analysis pass fills the empty pads on load, so the pad is cleared first:
    // a press on a pad that already holds a cue jumps instead of setting one.
    if (auto track = engine.deck (0).getTrack())
        if (cuesFor (track->info.filePath)[static_cast<size_t> (pad)] >= 0.0)
            handleCue (0, pad, true);

    proofPlacePlayhead (seconds);
    deckA->clickCue (pad);
}

juce::String MainComponent::proofRestartState (const juce::String& phase) const
{
    const auto path = deckTrackName (0).isEmpty() ? juce::String() : engine.deck (0).getTrack()->info.filePath;
    const auto cues = path.isEmpty() ? std::array<double, Deck::numCuePoints>() : cuesFor (path);
    juce::String values;

    for (size_t i = 0; i < cues.size(); ++i)
        values << (i > 0 ? ", " : "") << juce::String (cues[i], 3);

    return juce::String ("{\"restart\": {\"phase\": \"") + phase
         + "\", \"entries\": " + juce::String (libraryModel.getNumEntries())
         + ", \"analysed\": " + juce::String (libraryModel.countAnalysed())
         + ", \"track\": \"" + deckTrackName (0) + "\""
         + ", \"cues\": [" + values + "]}}";
}

juce::String MainComponent::proofSectionMeters() const
{
    return juce::String ("{\"sectionMetersAtShot\": {\"a\": ") + deckA->sectionMeterState()
           + ", \"b\": " + deckB->sectionMeterState() + "}}";
}

juce::String MainComponent::proofCuePadsShown() const
{
    return juce::String ("{\"cuePadsAtShot\": {\"a\": ") + deckA->cuePadState()
         + ", \"b\": " + deckB->cuePadState()
         + ", \"trackA\": \"" + deckTrackName (0) + "\""
         + ", \"trackB\": \"" + deckTrackName (1) + "\"}}";
}

juce::String MainComponent::proofDisplayReadoutState()
{
    juce::StringArray lines;

    auto* panel = static_cast<DisplayPanel*> (displayPanel.get());

    if (panel == nullptr || ! panel->isVisible())
    {
        lines.add ("FAIL display panel is not open, so its length box was not read");
        return lines.joinIntoString ("\n");
    }

    // The panel is opened with the current values in it, the way a DJ opens it.
    panel->setValues (displayStyle, displayScheme, displayZoom, displayGrid,
                      currentTransitionBeats, currentTransitionMode);

    const auto shown = panel->lengthText();
    const int shownBeats = panel->lengthBeats();
    const auto expected = juce::String (currentTransitionBeats / 4) + " BARS";

    lines.add ((shownBeats == currentTransitionBeats && shown == expected ? "note " : "FAIL ")
               + juce::String ("display panel length says \"") + shown + "\" ("
               + juce::String (shownBeats) + " beats) for a transition set to "
               + juce::String (currentTransitionBeats) + " beats");

    return lines.joinIntoString ("\n");
}

juce::String MainComponent::proofGridReadoutState() const
{
    juce::String out;

    if (deckA != nullptr)
        out += deckA->gridReadoutState() + "\n";

    if (deckB != nullptr)
        out += deckB->gridReadoutState() + "\n";

    return out;
}

juce::String MainComponent::proofCueMarkPixels()
{
    const auto track = engine.deck (0).getTrack();

    if (track == nullptr)
        return juce::String ("{\"cueMarks\": {\"error\": \"no track in deck A\"}}");

    // The whole track in the window, so every cue is in view and the marks are spread
    // across the width rather than crowded into eight seconds.
    deckA->setWaveformZoom (track->info.durationSeconds + 1.0);

    // The waveform is its own strip now, above the deck card, so the picture to scan is
    // the strip and every rectangle is turned back into the strip's own coordinates.
    auto& strip = deckA->waveform();

    // A proof can run before the window has ever been laid out, and snapshotting a
    // component with no size makes an empty image to scan. Lay out first, and say so
    // rather than measuring nothing.
    if (strip.getWidth() < 8 || strip.getHeight() < 8)
        resized();

    if (strip.getWidth() < 8 || strip.getHeight() < 8)
        return juce::String ("{\"cueMarks\": {\"error\": \"the waveform strip has no size\"}}");

    // The waveform is adopted into the strip, so the strip's snapshot contains it at the
    // waveform's own rectangle inside the strip. Asking the deck for its detail bounds and
    // then translating by the strip's origin mixed two coordinate spaces, and the scan
    // landed on a region with no cue marks in it: seven cues on the deck, zero found.
    const auto drawn = strip.waveformArea();
    const auto area = drawn;

    // The lane draws inside the child's bounds, inset by one pixel, and a cue at zero is
    // kept one pixel inside the well so the border cannot eat it. Measuring from the
    // child's edge rather than the lane's put every expected position three pixels left
    // of its mark at the left edge, which read as a defect in the deck.
    const auto lane = drawn.reduced (1);

    // The playhead is the same teal as a cue mark, so the deck is sent to the end: it
    // then sits at the right edge, out of the way of the cues being measured.
    engine.deck (0).seekSeconds (track->info.durationSeconds);

    // The window is read after the seek, because the lane is centred on the playhead:
    // reading it first measured the marks against where the lane was before the move.
    const auto window = strip.waveformWindow();

    const auto image = strip.createComponentSnapshot (strip.getLocalBounds(), true);

    // The snapshot is at the screen's scale, which is two on a Retina runner: without
    // this the scan looks at the top-left quarter of the picture and finds nothing.
    const double scale = strip.getWidth() > 0
                             ? static_cast<double> (image.getWidth()) / static_cast<double> (strip.getWidth())
                             : 1.0;

    const int scanLeft = juce::roundToInt (drawn.getX() * scale);
    const int scanRight = juce::roundToInt (drawn.getRight() * scale);
    const int scanTop = juce::roundToInt (drawn.getY() * scale);
    const int scanBottom = juce::roundToInt (drawn.getBottom() * scale);

    // A cue mark is one pixel wide and the full height of the window, drawn in its
    // section's colour (or the neutral accent for a hand-set cue). A column counts as a
    // mark when most of it is one of those colours, which is what tells it apart from a
    // beat line or the playhead. The playhead is sent to the end before the snapshot,
    // so the one colour the marks share with it cannot be confused with it.
    // The colour a hand-set cue is drawn in, taken from the tokens rather than copied:
    // the copy went stale the moment the palette changed.
    const juce::Colour cueColour (tokens::colour::accentDim);
    std::vector<juce::Colour> cuePalette { cueColour };

    for (const auto& name : { "Intro", "Build", "Groove", "Drop", "Break", "Outro" })
        cuePalette.push_back (tokens::sectionColour (name));

    // Which palette colour a pixel is, or -1 when it is none of them. A one pixel mark
    // at a fractional position is drawn across two columns at partial alpha, so the
    // match is by distance rather than by equality; the well is near-black and the beat
    // grid is grey, so neither lands near any of these.
    const auto paletteIndex = [&cuePalette] (juce::Colour pixel)
    {
        for (size_t i = 0; i < cuePalette.size(); ++i)
        {
            const auto& c = cuePalette[i];

            // The marks are drawn on whole pixels, so their colour is exact: a loose
            // match let the played waveform's own tint pass for a mark and turned four
            // cues into forty.
            if (std::abs (pixel.getRed() - c.getRed()) <= 8
                && std::abs (pixel.getGreen() - c.getGreen()) <= 8
                && std::abs (pixel.getBlue() - c.getBlue()) <= 8)
                return static_cast<int> (i);
        }

        return -1;
    };
    std::vector<int> columns;

    const int columnHeight = juce::jmax (1, scanBottom - scanTop);
    juce::ignoreUnused (columnHeight);

    // The palette colour each column is, for the columns that are a mark.
    std::vector<int> columnPalette;
    std::vector<int> markPalette;

    // A cue mark is a short tick below the section band, so a column counts as a mark
    // when it carries a run of that colour, not when most of the column is that colour.
    // The old rule wanted sixty percent of the column and could never match a tick, which
    // is why the proof reported zero marks on a deck that had seven cues on it.
    // A cue is a line down the whole lane. Four pixels of run was enough for the section
    // band along the top, which is drawn in the same colours, so the scan reported twelve
    // columns for four cues and paired a band edge with a cue. Most of the lane's height
    // is the difference between a mark and a band.
    const int scanHeight = juce::jmax (1, scanBottom - scanTop);
    const int markRunNeeded = juce::jmax (4, juce::roundToInt (0.5 * static_cast<double> (scanHeight)));

    for (int x = scanLeft; x < scanRight && x < image.getWidth(); ++x)
    {
        int run = 0;
        int bestRun = 0;
        int lastIndex = -1;

        for (int y = scanTop; y < scanBottom && y < image.getHeight(); ++y)
        {
            const int index = paletteIndex (image.getPixelAt (x, y));

            if (index >= 0)
            {
                ++run;
                bestRun = juce::jmax (bestRun, run);
                lastIndex = index;
            }
            else
            {
                run = 0;
            }
        }

        if (bestRun >= markRunNeeded)
        {
            columns.push_back (x);
            columnPalette.push_back (lastIndex);
        }
    }

    // One x per mark: a mark two pixels wide is still one mark.
    std::vector<int> marks;

    for (size_t i = 0; i < columns.size(); ++i)
        if (marks.empty() || columns[i] - marks.back() > 2)
        {
            marks.push_back (columns[i]);
            markPalette.push_back (i < columnPalette.size() ? columnPalette[i] : -1);
        }

    const auto cues = cuesFor (track->info.filePath);
    const double span = window.second - window.first;

    juce::String expected;
    juce::String measured;
    double worstPx = 0.0;
    int paired = 0;
    int unpaired = 0;
    std::vector<int> colourMismatches;

    // How far a mark may sit from where its cue puts it and still be that cue's mark: the
    // two pixels the line is drawn with, one of rounding, and the rest for the scan's own
    // column. Without a limit, every cue "paired" with whatever mark was nearest, and a
    // cue with no mark at all reported a small error against the wrong line.
    const double pairTolerance = juce::jmax (4.0, 4.0 * scale);

    for (size_t pad = 0; pad < cues.size(); ++pad)
    {
        const double cue = cues[pad];

        if (cue < window.first || cue > window.second || span <= 0.0)
            continue;

        const double fraction = (cue - window.first) / span;
        const double wantedX = (lane.getX() + fraction * lane.getWidth()) * scale;

        // The nearest mark to where that cue belongs, so a missing mark reads as a large
        // error rather than shifting every later pair.
        double nearest = -1.0;
        double nearestDistance = 1.0e9;

        for (int mark : marks)
        {
            const double distance = std::abs (static_cast<double> (mark) - wantedX);

            if (distance < nearestDistance)
            {
                nearestDistance = distance;
                nearest = mark;
            }
        }

        if (nearest < 0.0 || nearestDistance > pairTolerance)
        {
            ++unpaired;
            continue;
        }

        // Which palette colour the mark nearest this cue is, against the colour the
        // cue's section asks for. A cue drawn in the wrong section's colour is a mark
        // that reads as a different part of the track than it is.
        int markIndex = -1;

        for (size_t m = 0; m < marks.size(); ++m)
            if (marks[m] == static_cast<int> (nearest))
                markIndex = m < markPalette.size() ? markPalette[m] : -1;

        const auto section = pad < track->info.autoCueSections.size()
                                 ? track->info.autoCueSections[pad]
                                 : juce::String();
        const auto wantedColour = section.isNotEmpty() ? tokens::sectionColour (section) : cueColour;
        const auto markColour = markIndex >= 0 ? cuePalette[static_cast<size_t> (markIndex)] : juce::Colour();

        if (markColour != wantedColour)
            colourMismatches.push_back (static_cast<int> (pad));

        expected << (paired > 0 ? ", " : "") << juce::String (wantedX, 2);
        measured << (paired > 0 ? ", " : "") << juce::String (nearest, 2);
        worstPx = juce::jmax (worstPx, nearestDistance);
        ++paired;
    }

    juce::String mismatchText;

    for (size_t i = 0; i < colourMismatches.size(); ++i)
        mismatchText << (i > 0 ? ", " : "") << colourMismatches[i];

    return juce::String ("{\"cueMarks\": {\"windowStart\": ") + juce::String (window.first, 3)
         + ", \"windowEnd\": " + juce::String (window.second, 3)
         + ", \"areaX\": " + juce::String (area.getX())
         + ", \"areaWidth\": " + juce::String (area.getWidth())
         + ", \"drawnX\": " + juce::String (drawn.getX())
         + ", \"drawnWidth\": " + juce::String (drawn.getWidth())
         + ", \"imageWidth\": " + juce::String (image.getWidth())
         + ", \"scale\": " + juce::String (scale, 2)
         + ", \"columnsFound\": " + juce::String (static_cast<int> (columns.size()))
         + ", \"marksFound\": " + juce::String (static_cast<int> (marks.size()))
         + ", \"cuesPaired\": " + juce::String (paired)
         + ", \"cuesUnpaired\": " + juce::String (unpaired)
         + ", \"cuesInWindow\": " + juce::String (paired + unpaired)
         + ", \"expectedX\": [" + expected + "]"
         + ", \"measuredX\": [" + measured + "]"
         + ", \"worstErrorPx\": " + juce::String (worstPx, 2)
         + ", \"colourMismatches\": [" + mismatchText + "]}}";
}

void MainComponent::proofClearCues()
{
    const auto track = engine.deck (0).getTrack();

    if (track == nullptr)
        return;

    const auto path = track->info.filePath;

    if (auto* object = cueStore.getDynamicObject())
    {
        juce::Array<juce::var> values;

        for (int i = 0; i < Deck::numCuePoints; ++i)
            values.add (-1.0);

        object->setProperty (juce::Identifier (path), values);
        saveCueData();
    }

    deckA->setCueState (cuesFor (path));
}

bool MainComponent::proofMidiCueBinding (int pad, int, int& note) const
{
    for (const auto& candidate : rev1Profile())
        if (candidate.target.kind == MidiTargetKind::hotCue && candidate.target.deck == 0
            && candidate.target.index == pad)
        {
            note = candidate.number;
            return true;
        }

    return false;
}

void MainComponent::proofMidiCuePress (int pad, int slot)
{
    int note = 0;

    if (! proofMidiCueBinding (pad, slot, note))
        return;

    // Slot 0 is the channel the profile documents, slot 1 the one his unit reports.
    const int channel = slot == 0 ? 8 : 7;

    proofPlacePlayhead (20.0);

    // The seek lands on the audio thread, so the note is sent on a later message: a
    // note sent in the same turn reads the playhead before the seek and measures
    // nothing.
    juce::MessageManager::callAsync ([this, channel, note]
    {
        handleMidiOnMessageThread (juce::MidiMessage::noteOn (channel, note, 1.0f));
    });
}

juce::String MainComponent::proofMidiCueState (int pad, int slot) const
{
    int note = 0;

    if (! proofMidiCueBinding (pad, slot, note))
        return juce::String ("{\"cuePadMidi\": {\"pad\": ") + juce::String (pad + 1)
             + ", \"bound\": false, \"error\": \"the profile binds no pad to this cue\"}}";

    const auto track = engine.deck (0).getTrack();

    if (track == nullptr)
        return juce::String ("{\"cuePadMidi\": {\"pad\": ") + juce::String (pad + 1)
             + ", \"bound\": false, \"error\": \"no track in deck A\"}}";

    const int channel = slot == 0 ? 8 : 7;
    const auto bound = midiMapping.targetFor (juce::MidiMessage::noteOn (channel, note, 1.0f));
    const auto cues = cuesFor (track->info.filePath);
    const double cue = cues[static_cast<size_t> (pad)];
    const double position = engine.deck (0).getPositionSeconds();

    return juce::String ("{\"cuePadMidi\": {\"pad\": ") + juce::String (pad + 1)
         + ", \"channel\": " + juce::String (channel)
         + ", \"note\": " + juce::String (note)
         + ", \"profileChannel\": " + (slot == 0 ? "true" : "false")
         + ", \"bound\": " + (bound.kind == MidiTargetKind::hotCue && bound.index == pad ? "true" : "false")
         + ", \"cueSeconds\": " + juce::String (cue, 4)
         + ", \"pos\": " + juce::String (position, 4)
         + ", \"errorMs\": " + juce::String ((position - cue) * 1000.0, 2)
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::proofJogTurn (int ticks)
{
    if (ticks == 0)
        return;

    const int step = ticks > 0 ? 1 : 127;   // the two's complement a relative encoder sends
    const int channel = 1;                  // deck A's channel in the REV1 map

    for (int i = 0; i < std::abs (ticks); ++i)
        handleIncomingMidiMessage (nullptr, juce::MidiMessage::controllerEvent (channel, 0x22, step));
}

juce::String MainComponent::proofJogBendState() const
{
    const double bpm = engine.deck (0).getBpm();
    const double rate = engine.deck (0).getRate();

    return juce::String ("{\"jogBend\": {\"rate\": ") + juce::String (rate, 5)
         + ", \"bpm\": " + juce::String (bpm, 3)
         + ", \"playedBpm\": " + juce::String (bpm * rate, 3)
         + ", \"readout\": \"" + deckA->tempoReadoutText() + "\""
         + ", \"bending\": " + (deckA->isBending() ? "true" : "false") + "}}";
}

void MainComponent::proofLoseAudioDevice()
{
    // Exactly what unplugging the interface does: the device closes and nothing tells
    // the app to look for another one. What it does next is the measurement.
    trail::write ("PROOF  the output device is taken away");

    deviceManager.removeAudioCallback (&sourcePlayer);
    sourcePlayer.setSource (nullptr);
    deviceManager.closeAudioDevice();
    deviceOpen = false;

    deviceManager.sendChangeMessage();
}

juce::String MainComponent::proofDeviceChangeState() const
{
    auto* device = deviceManager.getCurrentAudioDevice();
    const bool hasDevice = device != nullptr;

    return juce::String ("{\"deviceChange\": {\"hasDevice\": ") + (hasDevice ? "true" : "false")
         + ", \"deviceOpen\": " + (deviceOpen ? "true" : "false")
         + ", \"everOpened\": " + (deviceHasOpened ? "true" : "false")
         + ", \"reopenAttempts\": " + juce::String (deviceRetryAttempts)
         + ", \"reopenPending\": " + (deviceReopenPending ? "true" : "false")
         + ", \"name\": \"" + (hasDevice ? device->getName() : juce::String()) + "\""
         // What the device actually gave, not what was asked for: how many outputs it
         // has, how many are open, and whether split is on because there is only one
         // pair. Without these three the routing work has no reading on a real device.
         + ", \"outputsAvailable\": " + juce::String (hasDevice ? device->getOutputChannelNames().size() : 0)
         + ", \"outputsOpen\": " + juce::String (hasDevice ? device->getActiveOutputChannels().countNumberOfSetBits() : 0)
         + ", \"masterPair\": " + juce::String (engine.getMasterOutputPair())
         + ", \"cuePair\": " + juce::String (engine.getCueOutputPair())
         + ", \"split\": " + (engine.isSplitOutput() ? "true" : "false")
         + ", \"status\": \"" + statusLabel.getText() + "\"}}";
}

void MainComponent::showNoDeviceInSelector()
{
    audioDeviceBox.setSelectedId (0, juce::dontSendNotification);
    audioDeviceBox.setText ("NO OUTPUT DEVICE", juce::dontSendNotification);
    audioDeviceBox.setColour (juce::ComboBox::textColourId, colour::stateError);
}

void MainComponent::refreshOutputPairs()
{
    auto* device = deviceManager.getCurrentAudioDevice();
    const int outputs = device != nullptr ? device->getActiveOutputChannels().countNumberOfSetBits() : 0;

    outputPairBox.clear (juce::dontSendNotification);

    if (outputs >= 4)
    {
        // The words a DJ reads, not settings vocabulary: what is on each pair.
        outputPairBox.addItem ("MASTER 1+2  CUE 3+4", 1);
        outputPairBox.addItem ("MASTER 3+4  CUE 1+2", 2);

        const bool swapped = engine.getMasterOutputPair() == 1;
        outputPairBox.setSelectedId (swapped ? 2 : 1, juce::dontSendNotification);
    }
    else if (outputs == 2)
    {
        outputPairBox.addItem ("CUE SHARED 1+2", 1);
        outputPairBox.setSelectedId (1, juce::dontSendNotification);
        outputPairBox.setTooltip ("Master and cue share one output. Plug in an interface with four "
                                  "outputs for a separate stereo cue.");
    }
    else
    {
        outputPairBox.addItem ("NO OUTPUT", 1);
        outputPairBox.setSelectedId (0, juce::dontSendNotification);
    }

    // Nothing to choose on one pair, so the control says what is happening and cannot be
    // opened into a list of options that do not exist.
    outputPairBox.setEnabled (outputs >= 4);
}

void MainComponent::saveOutputPairs()
{
    auto* device = deviceManager.getCurrentAudioDevice();
    const auto deviceName = device != nullptr ? device->getName() : juce::String ("none");

    auto& settings = outputSettings();
    settings.setValue ("output.masterPair." + deviceName, engine.getMasterOutputPair());
    settings.setValue ("output.cuePair." + deviceName, engine.getCueOutputPair());
    settings.setValue ("output.split." + deviceName, engine.isSplitOutput() ? 1 : 0);
    settings.saveIfNeeded();
}

void MainComponent::refreshAudioDevices()
{
    audioDeviceBox.clear (juce::dontSendNotification);
    audioDeviceBox.addItem ("SYSTEM DEFAULT OUTPUT", 1);

    auto* current = deviceManager.getCurrentAudioDevice();
    const auto currentName = current != nullptr ? current->getName() : juce::String();

    // Nothing is open, so nothing is selected: the box says so rather than naming a
    // device the app is not running.
    if (current == nullptr)
    {
        showNoDeviceInSelector();
        return;
    }

    int id = 2;
    int selected = 1;

    for (auto* type : deviceManager.getAvailableDeviceTypes())
    {
        if (type == nullptr)
            continue;

        type->scanForDevices();

        for (const auto& name : type->getDeviceNames (false))
        {
            audioDeviceBox.addItem (name, id);

            if (name == currentName)
                selected = id;

            ++id;
        }
    }

    audioDeviceBox.setSelectedId (selected, juce::dontSendNotification);

    // The box says, in the warning colour, when a controller with its own interface is
    // plugged in and the sound is going somewhere else. That is the fault he hit: a
    // DDJ-REV1 on the desk, the laptop's speakers on the status bar, and silence where
    // he was listening.
    juce::StringArray outputs;

    for (auto* type : deviceManager.getAvailableDeviceTypes())
        if (type != nullptr)
            for (const auto& name : type->getDeviceNames (false))
                outputs.add (name);

    const auto wanted = controllerOutputFor (midiDeviceNames, outputs);
    const bool elsewhere = wanted.isNotEmpty() && wanted != currentName;

    audioDeviceBox.setColour (juce::ComboBox::textColourId,
                              elsewhere ? colour::stateWarn : colour::textSecondary);
    audioDeviceBox.setTooltip (elsewhere
                                   ? "The controller's own output is " + wanted
                                         + ". Press to choose it."
                                   : juce::String());

    refreshCueDevices();
}

void MainComponent::refreshCueDevices()
{
    cueDeviceBox.clear (juce::dontSendNotification);
    cueDeviceBox.addItem ("CUE  SAME DEVICE", 1);

    auto* master = deviceManager.getCurrentAudioDevice();
    const auto masterName = master != nullptr ? master->getName() : juce::String();

    int id = 2;
    int selected = 1;
    int offered = 0;

    for (auto* type : cueDeviceManager.getAvailableDeviceTypes())
    {
        if (type == nullptr)
            continue;

        type->scanForDevices();

        for (const auto& name : type->getDeviceNames (false))
        {
            // The master cannot also be the cue: one box cannot be handed the same frames
            // on two clocks. A machine with a single output therefore has nothing to offer
            // here, and the box says SAME DEVICE.
            if (name == masterName)
                continue;

            cueDeviceBox.addItem ("CUE  " + name, id);
            ++offered;

            if (name == cueDeviceName)
                selected = id;

            ++id;
        }
    }

    cueDeviceBox.setSelectedId (selected, juce::dontSendNotification);
    cueDeviceBox.setEnabled (offered > 0);
    cueDeviceBox.setColour (juce::ComboBox::textColourId,
                            cueDeviceName.isNotEmpty() ? colour::accentSignal
                                                       : colour::textSecondary);
}

void MainComponent::openCueDevice (const juce::String& preferredName)
{
    closeCueDevice();

    auto* master = deviceManager.getCurrentAudioDevice();

    if (preferredName.isEmpty() || master == nullptr)
        return;

    if (master->getName() == preferredName)
    {
        setStatus ("THE CUE CANNOT BE ON THE MASTER'S DEVICE, STILL ON ONE DEVICE", true);
        return;
    }

    auto error = cueDeviceManager.initialise (0, 2, nullptr, true, preferredName);
    auto* cueDevice = cueDeviceManager.getCurrentAudioDevice();

    if (error.isNotEmpty() || cueDevice == nullptr)
    {
        trail::write ("CUE  " + preferredName + " would not open: "
                      + (error.isNotEmpty() ? error : juce::String ("no device")));

        cueDeviceManager.closeAudioDevice();
        setStatus ("THE CUE DEVICE " + preferredName.toUpperCase() + " WOULD NOT OPEN, STILL ON ONE DEVICE", true);
        return;
    }

    cueDeviceName = cueDevice->getName();

    // The feed is prepared with both rates, so its correction starts from the truth
    // rather than from a guess that takes a minute to walk away from.
    cueFeed.prepare (master->getCurrentSampleRate(), cueDevice->getCurrentSampleRate());

    if (cueOutput == nullptr)
        cueOutput = std::make_unique<blendy::CueDeviceOutput> (cueFeed);

    cueOutput->resetCounters();
    cueDeviceManager.addAudioCallback (cueOutput.get());

    if (engineSource != nullptr)
        engineSource->cueSink.store (&cueFeed, std::memory_order_release);

    trail::write ("CUE  on its own device: " + cueDeviceName + "  "
                  + juce::String (cueDevice->getCurrentSampleRate(), 0) + " Hz, master "
                  + master->getName() + "  " + juce::String (master->getCurrentSampleRate(), 0) + " Hz");

    setStatus ("MASTER ON " + master->getName().toUpperCase() + ", CUE ON " + cueDeviceName.toUpperCase());
}

void MainComponent::closeCueDevice()
{
    if (cueOutput != nullptr)
        cueDeviceManager.removeAudioCallback (cueOutput.get());

    cueDeviceManager.closeAudioDevice();
    cueDeviceName = {};

    if (engineSource != nullptr)
        engineSource->cueSink.store (nullptr, std::memory_order_release);
}

void MainComponent::reopenCueDeviceAfterMasterChange()
{
    const auto wanted = cueDeviceName;

    if (wanted.isEmpty())
        return;

    openCueDevice (wanted);
}

void MainComponent::showDisplaySettings()
{
    if (displayPanel == nullptr)
    {
        // The panel is a child of the window, not a popup: a popup is invisible to a
        // capture and unprovable, and this panel has to be provable like everything
        // else.
        displayPanel = std::make_unique<DisplayPanel> (
            [this] (int style, int scheme, double zoom, bool grid)
            {
                displayStyle = style;
                displayScheme = scheme;
                displayZoom = zoom;
                displayGrid = grid;
                applyDisplaySettings();
                saveDisplaySettings();
            },
            [this]
            {
                if (displayPanel != nullptr)
                    displayPanel->setVisible (false);
            },
            [this] (int beats, int mode)
            {
                // The same two calls the old column's buttons made, so the automatic
                // transitions behave exactly as they did with the panel on screen.
                applyTransitionBeats (beats);
                applyTransitionMode (mode);
            });

        addChildComponent (*displayPanel);
    }

    if (auto* panel = static_cast<DisplayPanel*> (displayPanel.get()))
        panel->setValues (displayStyle, displayScheme, displayZoom, displayGrid,
                          currentTransitionBeats, currentTransitionMode);

    displayPanel->setVisible (true);
    displayPanel->toFront (false);

    resized();

    setStatus (isDisplayPanelOpen() ? "DISPLAY SETTINGS OPEN" : "DISPLAY SETTINGS");
}

void MainComponent::proofClickDisplayCloseButton()
{
    if (auto* panel = static_cast<DisplayPanel*> (displayPanel.get()))
        panel->closeForProof();
}

bool MainComponent::isDisplayPanelOpen() const
{
    return displayPanel != nullptr && displayPanel->isVisible();
}

void MainComponent::applyDisplaySettings()
{
    for (auto* deck : { deckA.get(), deckB.get() })
    {
        deck->setWaveformStyle (displayStyle);
        deck->setWaveformScheme (displayScheme);
        deck->setGridVisible (displayGrid);
        deck->setWaveformZoom (displayZoom);
    }
}

void MainComponent::loadDisplaySettings()
{
    const auto file = blendyDataDirectory().getChildFile ("display.json");

    if (! file.existsAsFile())
        return;

    const auto parsed = juce::JSON::parse (file.loadFileAsString());
    auto* object = parsed.getDynamicObject();

    if (object == nullptr)
        return;

    displayStyle = juce::jlimit (0, 1, static_cast<int> (object->getProperty ("style")));
    displayScheme = juce::jlimit (0, 2, static_cast<int> (object->getProperty ("scheme")));
    displayZoom = juce::jlimit (2.0, 30.0, static_cast<double> (object->getProperty ("zoom")));
    displayGrid = static_cast<bool> (object->getProperty ("grid"));
}

void MainComponent::saveDisplaySettings()
{
    const auto folder = blendyDataDirectory();
    folder.createDirectory();

    auto* object = new juce::DynamicObject();
    object->setProperty ("style", displayStyle);
    object->setProperty ("scheme", displayScheme);
    object->setProperty ("zoom", displayZoom);
    object->setProperty ("grid", displayGrid);

    folder.getChildFile ("display.json").replaceWithText (juce::JSON::toString (juce::var (object), true));
}

void MainComponent::setStatus (const juce::String& message, bool isError)
{
    // The device format rides on every status line, so the audio state is visible
    // whatever the app is busy saying: an empty line means nothing else is wrong.
    auto text = message;

    if (! isError && deviceFormat.isNotEmpty() && ! message.contains (deviceFormat))
        text = message.isNotEmpty() ? message + "   " + deviceFormat : deviceFormat;

    statusLabel.setText (text, juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId, isError ? colour::stateError : colour::textTertiary);

    // Every action ends in a status line, so this is the trail of what the app was
    // doing: the last line written before an exit names the last thing it did.
    trail::write (juce::String (isError ? "STATUS! " : "STATUS  ") + text);
}

void MainComponent::updateTransitionUi()
{
    const auto state = engine.getTransitionState();

    switch (state)
    {
        case MixEngine::TransitionState::idle:
            transitionButton.setButtonText ("TRANSITION");
            lastArmedStatus = juce::String();
            phraseShortfallShown = false;
            {
                const int beats = engine.getTransitionBeats();
                const juce::String modeName = modeBox.getText().isNotEmpty() ? modeBox.getText()
                                                                             : juce::String ("FILTER WASH");
                transitionStateLabel.setText (modeName + "  " + juce::String (beats) + " BEATS  "
                                              + juce::String (beats / 4) + (beats == 4 ? " BAR" : " BARS"),
                                              juce::dontSendNotification);
            }
            transitionValueLabel.setText ("READY", juce::dontSendNotification);
            transitionProgress = 0.0;
            crossfader.setEnabled (true);
            break;

        case MixEngine::TransitionState::armed:
        {
            transitionButton.setButtonText ("ARMED");

            // The wait is a phrase now, not a beat, so the line says which bar it is
            // waiting for. A press that seems to do nothing for sixteen bars needs a
            // reason on the screen, not a guess.
            const int bar = engine.getArmedStartBar();
            const juce::String armedText = bar > 0
                                               ? ("ARMED, STARTS ON BAR " + juce::String (bar))
                                               : juce::String ("ARMED, WAITING FOR THE PHRASE");

            transitionStateLabel.setText (armedText, juce::dontSendNotification);

            // Only when he armed it by hand. A queued mix writes a line naming both
            // tracks, and replacing that with the bar number loses which handover is
            // about to happen, which is the thing the queue is there to say.
            if (armedText != lastArmedStatus)
            {
                lastArmedStatus = armedText;

                if (statusLabel.getText().startsWith ("TRANSITION ARMED"))
                    setStatus (armedText);

                repaint (pluginChipBounds);
            }

            transitionValueLabel.setText ("ARMED", juce::dontSendNotification);
            crossfader.setEnabled (false);
            break;
        }

        case MixEngine::TransitionState::running:
        {
            const float progress = engine.getTransitionProgress();
            transitionProgress = progress;
            transitionButton.setButtonText ("RUNNING");
            transitionStateLabel.setText ("BEATS  " + juce::String (engine.getTransitionBeats()),
                                          juce::dontSendNotification);

            // When the incoming deck's grid could not agree with the outgoing one, the
            // transition is one phrase shorter and the screen says so.
            if (engine.wasShortenedByPhrase() && ! phraseShortfallShown)
            {
                phraseShortfallShown = true;
                setStatus ("PHRASES DISAGREE, ONE PHRASE SHORT: "
                           + juce::String (engine.getTransitionBeatsUsed()) + " BEATS");
                repaint (pluginChipBounds);
            }
            transitionValueLabel.setText (juce::String (juce::roundToInt (progress * 100.0f)) + "%",
                                          juce::dontSendNotification);
            crossfader.setValue (engine.getCrossfader(), juce::dontSendNotification);
            crossfader.setEnabled (false);
            break;
        }

        case MixEngine::TransitionState::tailing:
            transitionButton.setButtonText ("TAIL");
            transitionStateLabel.setText ("FX TAIL", juce::dontSendNotification);
            transitionValueLabel.setText ("TAIL", juce::dontSendNotification);
            crossfader.setValue (engine.getCrossfader(), juce::dontSendNotification);
            break;
    }

    // The button is the state, and it says so the way every other on control does: the
    // pill one step lighter and its word in the accent. The word alone was the only
    // sign, and "ARMED" reads the same whether or not the button is lit.
    transitionButton.setToggleState (state != MixEngine::TransitionState::idle,
                                     juce::dontSendNotification);
    transitionButton.setColour (juce::TextButton::buttonColourId,
                                colour::surfaceRaised);

    // The strip along the bottom is read as often as the panel, and it was still
    // saying the transition was armed while it was running and while it rang out.
    // One line per change of state, not per frame - and never while the queue is
    // driving: the queue's own line names the handover, and overwriting it would
    // take the one line that says which track is taking over.
    if (state != lastTransitionState)
    {
        const juce::String modeName = modeBox.getText().isNotEmpty() ? modeBox.getText()
                                                                    : juce::String ("FILTER WASH");

        if (autoMixRunning)
        {
            // The queue writes this line itself.
        }
        else if (state == MixEngine::TransitionState::running)
            setStatus ("TRANSITION RUNNING  " + modeName + "  "
                       + juce::String (engine.getTransitionBeats()) + " BEATS");
        else if (state == MixEngine::TransitionState::tailing)
            setStatus ("TRANSITION TAIL  " + modeName);
        else if (state == MixEngine::TransitionState::idle
                 && lastTransitionState == MixEngine::TransitionState::tailing)
            setStatus ("TRANSITION COMPLETE");

        lastTransitionState = state;
    }

    repaint();
}

void MainComponent::timerCallback()
{
    // A device that is gone is gone whether or not a change message said so. The manager
    // can close after it has broadcast, which left the app with no output, nothing pending
    // and a status line still naming the device that had left.
    if (! deviceReopenPending && ! deviceReopenSuppressed && deviceHasOpened
        && deviceManager.getCurrentAudioDevice() == nullptr)
    {
        deviceReopenPending = true;
        deviceRetryTicks = retryDelayTicks (deviceRetryAttempts);
    }

    if (deviceReopenPending && --deviceRetryTicks <= 0)
    {
        deviceReopenPending = false;
        reopenAudioDevice();
    }

    if (cueStoreDirty)
    {
        cueStoreDirty = false;
        saveCueData();
    }

    // A controller plugged in while the app is running has to be found, and the
    // device list is cheap enough to re-read a couple of times a second.
    if (++midiPollTicks >= 30)
    {
        midiPollTicks = 0;
        refreshMidiDevices();

        // A controller plugged in after launch has its own interface, and the app used
        // to keep playing to the laptop while the DJ listened to the controller.
        followControllerOutput();
    }

    deckA->setPlayingState (engine.deck (0).isPlaying());
    deckB->setPlayingState (engine.deck (1).isPlaying());

    // A deck that is synced keeps following the other one: SYNC is a state he leaves
    // by touching the fader, not a command that fires once. Without this the lock
    // broke the moment the other deck's tempo moved.
    for (int deckIndex = 0; deckIndex < 2; ++deckIndex)
    {
        auto& view = deckIndex == 0 ? *deckA : *deckB;

        if (! view.isSyncLit())
            continue;

        const int other = 1 - deckIndex;
        const double otherBpm = engine.deck (other).getBpm();
        const double ownBpm = engine.deck (deckIndex).getBpm();

        if (otherBpm <= 0.0 || ownBpm <= 0.0)
        {
            view.setSyncState (false);
            continue;
        }

        const double wanted = juce::jlimit (0.5, 2.0, (otherBpm * engine.deck (other).getRate()) / ownBpm);

        // A beatmatch lives inside a few percent. A rate outside a fifth either way is not
        // a beatmatch, it is two grids that disagree by an octave: his 123 BPM track was
        // read at 82 on the deck, synced to 124, and played fifty-one percent fast. The
        // deck is left alone and the line says why, rather than playing something absurd
        // and calling it sync.
        if (wanted < 0.8 || wanted > 1.25)
        {
            if (syncGridWarning != deckIndex)
            {
                syncGridWarning = deckIndex;
                setStatus ("SYNC NEEDS A GRID FIX: " + juce::String (ownBpm, 1) + " AGAINST "
                               + juce::String (otherBpm * engine.deck (other).getRate(), 1)
                               + " IS " + juce::String ((wanted - 1.0) * 100.0, 0) + "%",
                           true);
            }

            continue;
        }

        if (syncGridWarning == deckIndex)
            syncGridWarning = -1;

        if (std::abs (engine.deck (deckIndex).getRate() - wanted) > 1.0e-5)
            engine.deck (deckIndex).setRate (wanted);
    }

    deckA->setRate (engine.deck (0).getRate());
    deckB->setRate (engine.deck (1).getRate());

    const double masterBpm = engine.getMasterBpm();
    masterBpmLabel.setText (masterBpm > 0.0 ? juce::String (masterBpm, 1) : juce::String ("--"),
                            juce::dontSendNotification);

    updateTransitionUi();

    // The panel's state line: what the queue is doing, on every tab.
    juce::String panelState = queueView->headerText();
    const auto transition = engine.getTransitionState();

    if (transition == MixEngine::TransitionState::running)
        panelState << "  TRANSITION "
                   << juce::roundToInt (engine.getTransitionProgress() * 100.0f) << "%";
    else if (transition == MixEngine::TransitionState::tailing)
        panelState << "  TRANSITION TAIL";

    if (autoMixRunning)
        panelState = (autoMixLooping ? "AUTO-MIX LOOP  " : "AUTO-MIX  ") + panelState;

    // A closed audio device is the one state a performer must never have to guess at,
    // so it sits on the line that is rebuilt every tick rather than in a message that
    // the next action overwrites.
    if (! deviceOpen || deviceManager.getCurrentAudioDevice() == nullptr)
        panelState = "NO AUDIO OUTPUT  " + panelState;

    panelStatusLabel.setText (panelState, juce::dontSendNotification);

    fxView->setDelaySeconds (engine.getEchoDelaySeconds());
    fxView->setTempo (masterBpm);

    deckA->refreshFromDeck();
    deckB->refreshFromDeck();

    // The controller's lights follow the same state the faceplate just drew, on the
    // same tick, so the two can never disagree for longer than one frame.
    sendMidiFeedback();

    libraryView->tick();
    driveAutoMix();

    if (libraryCaptureLoadPending
        && libraryModel.getNumEntries() > 0
        && libraryModel.countAnalysed() >= libraryModel.getNumEntries())
    {
        libraryView->setSearchText ("bravo");

        if (libraryView->getNumVisibleRows() > 0)
        {
            libraryView->activateRowLoad (0, 0);
            libraryCaptureLoadPending = false;
        }
    }

    // A failed start leaves the button saying so, so a press that did nothing is not
    // mistaken for a press that was never taken.
    if (recorderWriter == nullptr && recordErrorUntilMs > 0
        && juce::Time::currentTimeMillis() < recordErrorUntilMs)
    {
        recordButton.setButtonText ("RECORD FAILED");
        recordButton.setColour (juce::TextButton::buttonColourId, colour::stateError);
    }
    else if (recorderWriter == nullptr && recordErrorUntilMs > 0)
    {
        recordErrorUntilMs = 0;
        recordButton.setButtonText ("RECORD");
        recordButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    }

    // While it records, the button carries the running length, counted from the
    // samples that actually reached the file.
    if (recorderWriter != nullptr && engineSource != nullptr)
    {
        const auto total = static_cast<int> (engineSource->samplesWritten.load (std::memory_order_relaxed)
                                             / juce::jmax (1.0, recordingRate));
        recordButton.setButtonText ("STOP " + juce::String (total / 60) + ":"
                                    + juce::String (total % 60).paddedLeft ('0', 2));

        // For the first seconds the status line names the file being written; after
        // that the deck's own messages come back and the button keeps the length.
        if (juce::Time::currentTimeMillis() < recordingStatusUntilMs)
            setStatus ("RECORDING TO " + recordingFile.getFileName().toUpperCase() + "  "
                       + juce::String (recordingRate / 1000.0, 1) + " KHZ  24 BIT");
    }

    const float reduction = engine.getLimiterReductionDb();

    if (reduction < -0.05f)
    {
        limiterLabel.setText ("LIM " + juce::String (reduction, 1) + " DB", juce::dontSendNotification);
        limiterLabel.setVisible (true);
    }
    else
    {
        limiterLabel.setVisible (false);
    }
}

void MainComponent::paint (juce::Graphics& g)
{
    g.fillAll (colour::surfaceBase);

    auto bounds = getLocalBounds();

    // Top bar hairline.
    g.setColour (colour::lineHairline);
    g.fillRect (bounds.removeFromTop (metrics::topBar).removeFromBottom (1));

    // Mixer panel.
    const auto mixer = mixerBounds;

    if (! mixer.isEmpty())
        tokens::surfaces::panel (g, mixer, metrics::radiusPanel);

    if (! crossBlockBounds.isEmpty())
    {
        // A plain mixer fader, the kind every DJ expects: one recessed horizontal track,
        // one raised rectangular handle that slides along it, a detent at the centre and
        // A and B at the two ends. The crossing curves were decoration; he said so.
        const auto block = crossBlockBounds;
        const auto track = block.withSizeKeepingCentre (block.getWidth(), 10).toFloat();

        g.setColour (colour::surfaceWell);
        g.fillRoundedRectangle (track, 5.0f);
        g.setColour (colour::surfaceRecess.withAlpha (0.9f));
        g.drawRoundedRectangle (track.reduced (0.5f), 5.0f, 1.0f);

        const float t = crossfader.getRange().getLength() > 0.0
                            ? static_cast<float> ((crossfader.getValue() - crossfader.getMinimum())
                                                  / (crossfader.getMaximum() - crossfader.getMinimum()))
                            : 0.5f;

        // The centre detent, so the middle can be found without reading a number.
        const float centreX = track.getCentreX();
        g.setColour (colour::lineHighlight.withAlpha (0.55f));
        g.fillRect (juce::Rectangle<float> (1.0f, track.getHeight() + 8.0f)
                        .withCentre ({ centreX, static_cast<float> (track.getCentreY()) }));

        const float handleWidth = 22.0f;
        const float handleX = track.getX() + (track.getWidth() - handleWidth) * t;
        const auto handle = juce::Rectangle<float> (handleWidth, block.getHeight() - 8.0f)
                                .withCentre ({ handleX + handleWidth * 0.5f, static_cast<float> (block.getCentreY()) });

        g.setColour (colour::surfaceRaised);
        g.fillRoundedRectangle (handle, 4.0f);
        g.setColour (colour::lineHighlight.withAlpha (0.8f));
        g.drawRoundedRectangle (handle.reduced (0.5f), 4.0f, 1.0f);
        g.setColour (colour::surfaceRecess.withAlpha (0.55f));
        g.drawRoundedRectangle (handle.reduced (1.5f), 3.0f, 1.0f);
        g.setColour (colour::accentSignal);
        g.fillRect (juce::Rectangle<float> (2.0f, handle.getHeight() * 0.5f)
                        .withCentre (handle.getCentre()));

        // A and B sit outside the track, not at its ends inside it: a handle parked at
        // either extreme covered its own label.
        g.setColour (colour::textTertiary);
        g.setFont (type::label());
        g.drawText ("A", juce::Rectangle<int> (block.getX() - 14, block.getY(), 12, block.getHeight()),
                    juce::Justification::centredRight, false);
        g.drawText ("B", juce::Rectangle<int> (block.getRight() + 2, block.getY(), 12, block.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    if (! pluginChipBounds.isEmpty())
    {
        // The chip is where a DJ looks to see what the transition is doing, so the bar it is
        // waiting for belongs here and not only in the status line: a press that seems to do
        // nothing for sixteen bars has to say why where he is already looking.
        // The phrase length is on the faceplate, not only in the engine: the number he
        // chose is the one thing that decides how long a press waits.
        const int phraseBars = engine.getPhraseBeats() / 4;
        juce::String chipDetail ("MANUAL \xc2\xb7 PHRASE " + juce::String (phraseBars)
                                 + (phraseBars == 1 ? " BAR" : " BARS"));
        const auto transitionState = engine.getTransitionState();

        if (transitionState == MixEngine::TransitionState::armed)
        {
            const int bar = engine.getArmedStartBar();
            chipDetail = bar > 0 ? ("STARTS ON BAR " + juce::String (bar))
                                 : juce::String ("WAITING FOR THE PHRASE");
        }
        else if (transitionState == MixEngine::TransitionState::running)
        {
            chipDetail = juce::String (engine.getTransitionBeatsUsed() / 4) + " BARS";

            if (engine.wasShortenedByPhrase())
                chipDetail += "  ONE PHRASE SHORT";
        }

        tokens::surfaces::pluginChip (g, pluginChipBounds, transitionPluginColour(),
                                      transitionPluginName(), chipDetail);
    }

    // Status bar hairline.
    g.setColour (colour::lineHairline);
    g.fillRect (getLocalBounds().removeFromBottom (metrics::statusBar).removeFromTop (1));
}

void MainComponent::resized()
{
    // The faceplate is designed at 1180x800. Below that the whole plate is scaled
    // to fit rather than cut: every control stays visible and reachable, just
    // smaller, which is the honest interim until there is a real narrow layout.
    const bool scaled = getWidth() < metrics::windowMinWidth || getHeight() < metrics::windowMinHeight;
    const int layoutWidth = juce::jmax (getWidth(), metrics::windowMinWidth);
    const int layoutHeight = juce::jmax (getHeight(), metrics::windowMinHeight);

    auto bounds = juce::Rectangle<int> (0, 0, layoutWidth, layoutHeight);

    auto top = bounds.removeFromTop (metrics::topBar).reduced (metrics::space4, 0);

    // The header is a product name and its build on the left, quiet outlined controls
    // on the right, and the tempo last. Five equal-weight pills across the bar read as
    // a toolbar; this reads as a product.
    wordmark.setBounds (top.removeFromLeft (132).withSizeKeepingCentre (132, 30));
    buildLabel.setBounds (top.removeFromLeft (128).withSizeKeepingCentre (128, 14));

    masterBpmLabel.setBounds (top.removeFromRight (120).withSizeKeepingCentre (120, 28));
    top.removeFromRight (metrics::space4);

    displayButton.setBounds (top.removeFromRight (juce::jmin (92, top.getWidth()))
                                 .withSizeKeepingCentre (juce::jmin (92, top.getWidth()), 22));
    top.removeFromRight (metrics::space2);
    midiTargetBox.setBounds (top.removeFromRight (juce::jmin (196, top.getWidth()))
                                 .withSizeKeepingCentre (juce::jmin (196, top.getWidth()), 22));
    top.removeFromRight (metrics::space2);
    midiLearnButton.setBounds (top.removeFromRight (juce::jmin (108, top.getWidth()))
                                   .withSizeKeepingCentre (juce::jmin (108, top.getWidth()), 22));
    top.removeFromRight (metrics::space2);
    revealButton.setBounds (top.removeFromRight (juce::jmin (72, top.getWidth()))
                                .withSizeKeepingCentre (juce::jmin (72, top.getWidth()), 22));
    top.removeFromRight (metrics::space2);
    recordButton.setBounds (top.removeFromRight (juce::jmin (88, top.getWidth()))
                                .withSizeKeepingCentre (juce::jmin (88, top.getWidth()), 22));

    if (displayPanel != nullptr)
    {
        // Bottom right, over the library filters: the panel must not cover the
        // transition control, which is the thing a DJ is watching while he changes
        // how the waveform looks.
        const int width = juce::jmin (320, bounds.getWidth() - metrics::space5 * 2);
        displayPanel->setBounds (bounds.getRight() - width - metrics::space4,
                                 bounds.getBottom() - metrics::statusBar - 268 - metrics::space4,
                                 width, 268);
        displayPanel->toFront (false);
    }

    // The controller panel sits above the status bar, where it is read the moment a
    // cable goes in.
    // One status bar, not two: the controller's own line used to sit in a strip of its
    // own above this one, thirty-four pixels of almost-empty window that the waveforms
    // wanted more than it did.
    auto status = bounds.removeFromBottom (metrics::statusBar).reduced (metrics::space4, 0);
    limiterLabel.setBounds (status.removeFromRight (120));
    status.removeFromRight (metrics::space3);
    // Where the headphones are, beside where the sound goes: the two answers a DJ looks
    // for on this line. Narrower than the master box because SAME DEVICE is the common
    // answer and CUE <name> only has to be readable.
    // Read left to right, the line says where the sound goes and then where the headphones
    // are, which is the order the two questions are asked in. The boxes are taken from the
    // right, so the cue is placed first and the master ends up to its left.
    const int cueWidth = juce::jmin (196, status.getWidth() / 4);
    const int masterWidth = juce::jmin (212, status.getWidth() / 3);
    cueDeviceBox.setBounds (status.removeFromRight (cueWidth)
                                  .withSizeKeepingCentre (cueWidth, 20));
    status.removeFromRight (metrics::space2);
    audioDeviceBox.setBounds (status.removeFromRight (masterWidth)
                                    .withSizeKeepingCentre (masterWidth, 20));
    // The pair selector lives with the mixer, next to SPLIT, not in the status bar: in the
    // status bar it took room the library line needs, and at 1180 that line ended in an
    // ellipsis it does not end in without the control.
    status.removeFromRight (metrics::space3);
    midiLastLabel.setBounds (status.removeFromRight (juce::jmin (150, status.getWidth() / 4)));
    status.removeFromRight (metrics::space3);
    midiDevicesLabel.setBounds (status.removeFromRight (juce::jmin (230, status.getWidth() / 3)));
    status.removeFromRight (metrics::space3);
    statusLabel.setBounds (status);

    auto content = bounds.reduced (metrics::space4, metrics::space4);

    // The library is docked along the bottom and the decks keep their minimum
    // height, so nothing is ever clipped at the smallest window.
    // The library takes its share of the window and the decks are laid out in what
    // is left, rather than the library taking the leftovers.
    // The deck block is laid out from the bottom up: one waveform band, two deck cards
    // and the mixer row take what they need, and the library gets everything that is
    // left. A tall window therefore gives its surplus to the library in whole rows.
    const int gap = metrics::space3;
    // One band, not two: each deck's waveform now sits under its own card in its own
    // column, so both lanes share a row and a bar is at the same place on both sides.
    // That halves what the waveforms cost in height, and the band spends it on being
    // readable at half the width.
    const int stripMin = 66;
    const int stripCap = 118;
    // The card has to hold a transport row, a loop row, two pad rows and an EQ row with
    // knobs a person can aim at. At 176 the knobs drew at fourteen pixels, which is a
    // tick, not a control; the padding between those rows was where the surplus went.
    // The rows are packed now, and the card keeps every control it had.
    // The card carries its own small display now, across the bottom of it, so its floor is
    // a control block plus a waveform and not just the controls.
    const int cardMin = 224;
    const int mixerMin = 44;

    // The tabs and the panel's own two control rows are fixed; the list is what grows.
    // The panel is laid out with the same two control rows whether it is compact or not,
    // so its floor is padding plus both rows plus two rows of list.
    const int tabChrome = metrics::libraryHeader + metrics::space2 + metrics::space1;
    const int listFloor = metrics::space2 * 2 + metrics::libraryHeader * 2 + metrics::space2
                          + 2 * metrics::libraryRow;
    const int libraryFloor = tabChrome + listFloor;

    // The library takes a share of the window, not the leftovers. He said the decks were
    // taking the room the library needs, and the old arithmetic gave the library its floor
    // and then handed every spare pixel to the waveform strips: a taller window bought him
    // two strips and not one more row. The share is the library's, and the strips are laid
    // out in what is left, inside their own floor and cap.
    // A third, which is what his reference gives the library, and what the working pair
    // under the decks needs back: two full width lanes do not fit in a leftover.
    const int libraryShare = juce::jmax (libraryFloor,
                                         juce::roundToInt (content.getHeight() * 0.33));
    const int stripHeight = juce::jlimit (stripMin, stripCap,
                                          (content.getHeight() - cardMin - mixerMin
                                               - gap * 5 - libraryShare) / 2);
    const int libraryHeight = juce::jmax (libraryFloor,
                                          content.getHeight() - 2 * stripHeight - cardMin
                                              - mixerMin - gap * 5);

    auto libraryArea = content.removeFromBottom (libraryHeight);
    content.removeFromBottom (gap);

    // The tabs sit above the panel instead of in a rail beside it. The rail was 150
    // pixels of width taken from the list he reads, and the list is the thing he said
    // was too small: the tabs cost nothing across the top.
    {
        auto tabStrip = libraryArea.removeFromTop (metrics::libraryHeader + metrics::space2);
        auto tabs = tabStrip;

        libraryTab.setBounds (tabs.removeFromLeft (116).withSizeKeepingCentre (116, metrics::libraryHeader));
        tabs.removeFromLeft (metrics::space1);
        queueTab.setBounds (tabs.removeFromLeft (104).withSizeKeepingCentre (104, metrics::libraryHeader));
        tabs.removeFromLeft (metrics::space1);
        fxTab.setBounds (tabs.removeFromLeft (88).withSizeKeepingCentre (88, metrics::libraryHeader));

        // The row he has picked, readable without loading it: the well rides at the
        // right end of the tab strip rather than in a column of its own.
        previewWell.setBounds (tabs.removeFromRight (juce::jmin (220, tabs.getWidth())).reduced (0, 2));

        // The panel's state line shares this row instead of owning one: it is a line of
        // text, and a line of text does not need thirty-two pixels of its own.
        tabs.removeFromRight (metrics::space3);
        panelStatusLabel.setBounds (tabs.removeFromRight (juce::jmin (260, tabs.getWidth())));
    }

    libraryArea.removeFromTop (metrics::space1);

    libraryView->setBounds (libraryArea);
    queueView->setBounds (libraryArea);
    fxView->setBounds (libraryArea);

    // The window reads top to bottom the way his own reference does: each deck in its own
    // column, its card above its own waveform, and the two waveforms in one band at the
    // same height so a bar sits at the same place on both sides and one track can be read
    // against the other across the centre. Two full-width strips stacked could never do
    // that: comparing two grids meant jumping between rows. Then the mixer row, then the
    // library.
    {
        const int deckHeight = content.getHeight();
        const int mixerHeight = juce::jlimit (mixerMin, 60,
                                              deckHeight - 2 * stripHeight - cardMin - gap * 2);

        auto cardRow = content.removeFromTop (juce::jmax (cardMin, deckHeight - 2 * stripHeight
                                                          - mixerHeight - gap * 2));
        content.removeFromTop (gap);

        // The working pair: the two lanes stacked one above the other across the whole
        // window, so one grid runs through both and a bar on deck A is a bar on deck B at
        // the same x. Each deck's own display stays in its card above.
        auto stripA = content.removeFromTop (stripHeight);
        auto stripB = content.removeFromTop (stripHeight);

        content.removeFromTop (gap);

        // The mixer row: the crossfader, the master level and the three output controls.
        auto mixerRow = content.removeFromBottom (juce::jmax (mixerMin, content.getHeight()));

        const int cardWidth = (cardRow.getWidth() - gap) / 2;
        deckA->setBounds (cardRow.removeFromLeft (cardWidth));
        cardRow.removeFromLeft (gap);
        deckB->setBounds (cardRow);

        // The strips belong to the decks and are placed here, so the deck keeps one copy
        // of its waveform and the window owns the geometry.
        auto& waveA = deckA->waveform();
        auto& waveB = deckB->waveform();
        waveA.setBounds (stripA);
        waveB.setBounds (stripB);
        deckA->setWaveformOrigin (stripA.getPosition());
        deckB->setWaveformOrigin (stripB.getPosition());

        mixerBounds = mixerRow;
        displayBounds = {};
        progressBarBounds = {};
        auto mixer = mixerRow.reduced (metrics::space3, 2);

        // Nothing from the old middle column is on screen any more. Its state is still
        // what the engine follows, which is why these are hidden rather than deleted.
        // The length control comes back: the engine takes 4 to 64 bars now, and a length a
        // DJ cannot reach from the faceplate is a length that does not exist for him. The
        // transition button, its state line and the mode list stay off the faceplate.
        const std::initializer_list<juce::Component*> retired
        {
            &transitionButton, &transitionValueLabel, &transitionStateLabel,
            &modeLabel, &modeBox
        };

        for (auto* component : retired)
            if (component != nullptr)
                component->setVisible (false);

        // The crossfade is the X-curve block from the reference: two curves crossing in a
        // recessed lane, with the fader running across it.
        // The right-hand cluster is placed from the right edge inwards and the crossfade
        // takes whatever is left. A shorter fader still works; SPLIT and the pair selector
        // simply stop existing if the row runs out before them, which is what the 1180
        // capture of b5c5d2c showed: BARS arrived and took their room.
        const int knobWidth   = juce::jmax (44, juce::jmin (52, mixer.getWidth() / 12));
        const int splitWidth  = 64;
        const int xfadeWidth  = 64;
        const int pairWidth   = 170;
        const int lengthWidth = 124;
        const int chipWidth   = juce::jmin (208, mixer.getWidth() / 4);

        const int reserved = knobWidth * 3 + splitWidth + xfadeWidth + pairWidth + lengthWidth + chipWidth
                             + metrics::space2 * 3 + metrics::space3 * 4;

        auto crossArea = mixer.removeFromLeft (juce::jmax (200, mixer.getWidth() - reserved));
        crossfaderLabel.setBounds (crossArea.removeFromTop (12).reduced (metrics::space3, 0));
        // The lane starts under the label, so the handle can never ride over the word.
        crossBlockBounds = crossArea;
        crossfader.setBounds (crossArea.reduced (metrics::space3, 4));

        mixer.removeFromLeft (metrics::space3);

        // The transition plugin, as a chip in its own colour: the only place colour
        // means "which plugin" and nothing else.
        pluginChipBounds = mixer.removeFromLeft (chipWidth).reduced (0, 4);
        mixer.removeFromLeft (metrics::space3);

        auto placeKnob = [&mixer] (juce::Slider& slider, juce::Label& label, int width)
        {
            auto cell = mixer.removeFromLeft (width);
            label.setBounds (cell.removeFromTop (12));
            slider.setBounds (cell.withSizeKeepingCentre (juce::jmin (width - 4, 34),
                                                          juce::jmax (20, cell.getHeight() - 2)));
        };

        // BARS 4 16 64, before the knobs: a phrase length is read at a glance, and it is
        // the control the audit said the app did not have at all.
        {
            auto lengthArea = mixer.removeFromLeft (lengthWidth);

            beatsLabel.setBounds (lengthArea.removeFromTop (12));
            beatsLabel.setJustificationType (juce::Justification::centredLeft);

            const int buttonWidth = juce::jmin (28, lengthArea.getWidth() / 4);

            for (auto* button : { &beats4, &beats8, &beats32, &beats16 })
            {
                button->setBounds (lengthArea.removeFromLeft (buttonWidth)
                                              .withSizeKeepingCentre (buttonWidth, 22));
                lengthArea.removeFromLeft (2);
            }

            mixer.removeFromLeft (metrics::space3);
        }

        placeKnob (masterSlider, masterLabel, knobWidth);
        mixer.removeFromLeft (metrics::space2);
        placeKnob (cueMixSlider, cueMixLabel, knobWidth);
        mixer.removeFromLeft (metrics::space2);
        placeKnob (phonesSlider, phonesLabel, knobWidth);
        mixer.removeFromLeft (metrics::space2);
        crossfaderEnableButton.setBounds (mixer.removeFromLeft (xfadeWidth)
                                              .withSizeKeepingCentre (xfadeWidth, 26));
        mixer.removeFromLeft (metrics::space2);
        splitButton.setBounds (mixer.removeFromLeft (splitWidth).withSizeKeepingCentre (splitWidth, 26));

        // Which pair carries what, beside SPLIT, because they answer the same question:
        // where does the cue go. Only shown when there is a choice to make.
        mixer.removeFromLeft (metrics::space3);

        // Read the width before taking it: jmin of what is left after the removal is zero,
        // and a zero-width box is a control that exists in the code and not on the screen.
        const int pairCell = juce::jmin (pairWidth, mixer.getWidth());
        outputPairBox.setBounds (mixer.removeFromLeft (pairCell)
                                       .withSizeKeepingCentre (pairCell, 24));
    }

    const float scale = juce::jmin (static_cast<float> (getWidth()) / static_cast<float> (layoutWidth),
                                    static_cast<float> (getHeight()) / static_cast<float> (layoutHeight));

    // Centre the shrunken plate in whatever space it has, so the empty margin is
    // shared rather than all of it hanging off one corner.
    const auto plate = juce::AffineTransform::scale (scale)
                           .translated ((getWidth() - layoutWidth * scale) * 0.5f,
                                        (getHeight() - layoutHeight * scale) * 0.5f);

    for (auto* child : getChildren())
        child->setTransform (scaled ? plate : juce::AffineTransform());
}

} // namespace blendy
