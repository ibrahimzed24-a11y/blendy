#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "Audio/MixEngine.h"
#include "Audio/CueFeed.h"
#include "Audio/CueDeviceOutput.h"
#include "Library/LibraryModel.h"
#include "Midi/MidiMapping.h"
#include "Audio/TapTempo.h"
#include "Queue/AutoMixQueue.h"
#include "UI/FxView.h"
#include "UI/QueueView.h"
#include "UI/PreviewWell.h"
#include "UI/DeckView.h"
#include "UI/LibraryView.h"

namespace blendy
{

/** Bridges the audio device callback to the engine. */
class MixEngineSource final : public juce::AudioSource
{
public:
    explicit MixEngineSource (MixEngine& engineToUse) : engine (engineToUse) {}

    /** The recorder taps the same buffer the device is playing. */
    juce::SpinLock writerLock;
    juce::AudioFormatWriter::ThreadedWriter* writer = nullptr;
    /** The headphone bus, recorded so the cue path can be measured. */
    juce::AudioFormatWriter::ThreadedWriter* phonesWriter = nullptr;
    std::atomic<int> droppedBlocks { 0 };
    std::atomic<int> phonesDroppedBlocks { 0 };
    /** Samples actually handed to the file, so the running length matches it. */
    std::atomic<juce::int64> samplesWritten { 0 };
    std::atomic<juce::int64> phonesSamplesWritten { 0 };

    /** Where the cue mix goes when the headphones are on a second device: the feed the
        other device pulls from, or null when both live on one device. Set from the
        message thread, read once per block on the audio thread. */
    std::atomic<blendy::CueFeed*> cueSink { nullptr };

    void prepareToPlay (int samplesPerBlockExpected, double sampleRate) override;
    void releaseResources() override;
    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override;

private:
    /** One piece of the device callback, at most as long as the buffers prepared. */
    void renderInto (const juce::AudioSourceChannelInfo& info, int offset, int numSamples);

    MixEngine& engine;
    juce::AudioBuffer<float> buffer;
    juce::AudioBuffer<float> cue;
    juce::AudioBuffer<float> phones;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixEngineSource)
};

class MainComponent final : public juce::Component,
                            public juce::DragAndDropContainer,
                            public juce::MidiInputCallback,
                            public juce::ChangeListener,
                            private juce::Timer
{
public:
    /** A proof run measures the engine rather than the app's own defaults: the bar's grid
        instead of a sixteen bar phrase, and no staged lane, so a mode measurement is the
        mode and nothing else. The phrases and stages proofs measure those two behaviours
        directly, in the harness. Set before any component is built. */
    static bool proofRun;

    MainComponent();
    ~MainComponent() override;

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& event) override;
    void resized() override;

    /** Called by the application with files from the command line or a double click. */
    void loadFilesIntoDecks (const juce::StringArray& paths);

    /** Imports a folder into the library and analyses everything new in it. */
    void importFolder (const juce::File& folder);

    /** Loads a library row onto a deck. deckIndex -1 picks a free deck. */
    void loadFromLibrary (int libraryIndex, int deckIndex);

    /** The file name of the track a deck is holding, or an empty string. */
    juce::String deckTrackName (int deckIndex) const;

    /** The file name of a library row, by model index. */
    juce::String libraryEntryFileName (int index) const;

    /** True once both decks hold an analysed track and no load is running. */
    bool isReadyForCapture();

    /** Puts the decks where a still can show what the waveform does: mid-track,
        with cue markers and a loop on the strip. Capture mode only. */
    void stageForCapture();

    /** Fills the queue from the library and drives it into a running transition,
        so a still can show the queue mid-mix. Capture mode only. */
    void stageQueueForCapture();

    /** The library tab: a remembered folder, a search, and a row's own load button. */
    void stageLibraryForCapture();

    /** The FX tab with real values on it. */
    void stageFxForCapture();

    /** The MIDI learn list and a learned binding. */
    void stageMidiForCapture();
    void stageDisplayForCapture();

    /** A recording actually running, with its running length. */
    void stageRecordForCapture();

    /** One second of a long session, driven through the same handlers the controls use. */
    void soakStep (int second);

    /** What the session saw, as one JSON line. */
    juce::String soakReport();
    bool isCapturingTransition() const;

    /** One line for the capture log: what the app thinks it is showing. */
    juce::String captureState();

    // Control proof: every call below is a press on the real control, and the
    // state string is what the window shows after it. Public so the harness in
    // Main.cpp can drive them; nothing in the app calls them.
    void proofSetMode (int modeIndex);
    void proofSetBeats (int beats);
    void proofClickPlay (int deck);
    /** The output whose name matches a connected controller, or empty when none does.
        Static and pure so a proof can hold the matching to a table of names without a
        device on the desk: a controller with its own interface is the ordinary way a DJ
        hears anything at all, and the app played to the laptop with a DDJ-REV1 on the
        desk because the system default is not always the controller. */
    static juce::String controllerOutputFor (const juce::StringArray& controllers,
                                             const juce::StringArray& outputs);

    void proofClickTransition();

    /** The chip the transition is read on, pressed the way a mouse presses it: the chip
        is the control now, and a chip that only draws is a readout where the button
        used to be. */
    void proofClickTransitionChip();
    juce::Rectangle<int> proofChipBounds() const { return pluginChipBounds; }
    void proofClickQueueStart();
    void proofSetQueueRunning (bool running);
    void proofPrepareQueue();
    void proofClickQueueBars (int bars) { queueView->clickBars (bars); }
    double proofLastDeckPos[2] { -1.0, -1.0 };
    int deckCaseIndex = -1;

    void proofStartStoppedDeck();
    void proofPrepareCombo();
    juce::String proofState (int combo);
    juce::String midiProbeJson() const;

    /** MIDI LEARN, driven the way a performer drives it: pick the control, arm LEARN,
        move a control the map does not know, then move it again and watch the control
        follow. Run once by the --midicheck pass. */
    void runMidiLearnProof();

    /** The output device selector, exercised through the control itself. */
    void runAudioDeviceProof();

    /** PLAY with no output device open: the app has to refuse and say why rather
        than doing nothing. Run once by the --nodeviceproof pass. */
    void runNoDeviceProof();

    /** Presses SHOW, the control that tells him where the recording went. */
    void proofPressShow();
    juce::String proofExportState() const;

    /** Sets a cue on deck A at a known position, through the pad. */
    void proofSetCue (int pad, double seconds);

    /** What survived a restart: the library, the track, and the cues on it. */
    juce::String proofRestartState (const juce::String& phase) const;

    /** A jog turn as the controller sends it: a relative CC on the deck's channel.
        Positive ticks turn forward, negative back. */
    void proofJogTurn (int ticks);
    juce::String proofJogBendState() const;

    /** Takes the output away the way unplugging a controller does, so the app has to
        find a device again on its own. */
    void proofLoseAudioDevice();
    juce::String proofDeviceChangeState() const;

    /** LOAD, pressed on the deck's own button. The macOS file dialog cannot be
        clicked from a headless run, so a run may stand in for the picker itself:
        the button, its handler and the load path are the app's own, and only the
        dialog that would return a file is replaced. Empty in the app, where the
        real dialog opens. */
    std::function<juce::File (int)> proofFilePicker;

    /** Two loads into one deck, back to back: the second arrives while the first is
        still decoding, which is the case that used to delete a running thread and
        let the older track land on top of the newer one. */
    /** The device list changed: a device that went away is asked for again, because
        nothing else in the app ever would. */
    void changeListenerCallback (juce::ChangeBroadcaster* source) override;
    void reopenAudioDevice();
    void describeCurrentDevice();

    /** Locks this deck to the tempo the other deck is playing. */
    void applySync (int deckIndex);

    void proofStartLoadRace (const juce::File& first, const juce::File& second);
    bool proofLoadRaceDone() const;
    juce::String proofLoadRaceState() const;

    void proofPressLoad (int deckIndex);

    /** Loads a named file through the LOAD button, the way the file dialog returns it. */
    void proofLoadFile (const juce::File& file);

    /** Deck A's own state line, whether it is still analysing, and whether it is
        playing, so the analysing state can be measured rather than photographed. */
    juce::String proofAnalysingState() const;
    void proofPressEject (int deckIndex);
    juce::String proofLoadState() const;

    /** RECORD, pressed on the real button, then stopped the same way. The report is
        read back out of the file on disk, so a button that lights up and writes
        nothing cannot pass. */
    void proofPressRecord();
    juce::String proofRecordReport() const;

    /** The recording as a library track: the row it landed in, and the deck playing
        it back from that row. */
    void proofLoadRecordingFromLibrary();
    void proofPlayRecordingIfHeld();
    juce::String proofRecordPlaybackState() const;

    /** TAP, pressed on the FX panel's own button, with the times the app's handler
        saw so the readout can be checked against the taps that made it. */
    void proofPressTap();
    juce::String proofTapState() const;

    /** The eight cue pads on deck A, pressed in turn: set at the playhead, move the
        playhead away, press again, and the playhead has to come back to the cue.
        The playhead is placed by the proof; the pads are the controls under test. */
    void proofPlacePlayhead (double seconds);
    void proofStopDeckA();
    void proofPressCuePad (int pad);
    juce::String proofCuePadState (int pad, bool afterRecall) const;

    /** What the eight cue pads of both decks show right now, as data. */
    juce::String proofCuePadsShown() const;
    juce::String proofSectionMeters() const;

    /** The cue marks as pixels: where the deck actually drew them, against where the
        window and the cue times say they belong. */
    /** The bar and beat readout on both decks, as the layout left it. */
    juce::String proofGridReadoutState() const;

    /** The settings panel's transition length against the BARS row it shares a setting
        with. Two controls, one setting: they have to say the same thing. */
    juce::String proofDisplayReadoutState();
    juce::String proofCueMarkPixels();

    /** The same pad, pressed on the controller: the note the DDJ-REV1 profile binds
        to that hot cue, sent through the handler a real message takes. Slot 0 is the
        channel the profile documents, slot 1 the channel his unit reports. Press and
        state are separate so the seek can settle in between. */
    void proofMidiCuePress (int pad, int slot);
    juce::String proofMidiCueState (int pad, int slot) const;
    bool proofMidiCueBinding (int pad, int channel, int& note) const;

    /** Clears every stored cue for the track in deck A, so a proof that presses pads
        to set cues starts from empty pads instead of the generated ones. */
    void proofClearCues();

    /** A transition driven from the button, for the stills of IDLE, ARMED, RUNNING and
        TAIL and for the deck meters while the deck is actually playing. */
    void proofPressPlay (int deckIndex);
    int proofTransitionState() const { return static_cast<int> (engine.getTransitionState()); }
    juce::String proofLiveState() const;

    /** The beat grid: the analyser's first beat, moved by hand and kept per file. */
    void nudgeGrid (int deckIndex, int direction);
    void shiftBarPhase (int deckIndex, int direction);
    int storedBarPhase (const juce::String& path, int analysedPhase) const;
    void applyGridToDeck (int deckIndex);
    void storeAnalysedGrid (const juce::String& path, double firstBeat, int barPhase);
    void loadGridData();
    void saveGridData();

    /** The first beat a track should be played on: the analyser's, plus the hand. */
    double adjustedFirstBeat (const juce::String& path, double fallback) const;

    /** The grid moved by hand, for the proof. */
    juce::String proofGridState() const;
    void proofLoadLibraryRow (int row, int deckIndex) { loadFromLibrary (row, deckIndex); }
    void proofPressGrid (int deckIndex, int direction) { (deckIndex == 0 ? *deckA : *deckB).clickGrid (direction); }
    void proofPressBarPhase (int deckIndex) { (deckIndex == 0 ? *deckA : *deckB).clickBarPhase(); }
    juce::String proofLibraryLayout() const;

    /** The jog wheel and the platter touch, driven through the controller map the app
        holds: scratch while a hand is on it, move the playhead while the deck is
        stopped, bend the pitch while it plays. Run once by the --jogproof pass. */
    void proofJogPrepare();
    void proofJogTicks (int ticks);
    void proofJogTouch (bool touched);
    void proofJogPlay();
    juce::String proofJogState (const juce::String& phase) const;
    juce::String midiMapJson() const;

    /** The automatic transitions' length and type, the two things the middle column used
        to hold. Settings calls these, so the engine follows whatever it shows. */
    void applyTransitionMode (int mode);

    /** Opens a real dropdown for a capture, and draws every window the app owns at the
        position it sits at, so the picture shows the app with the menu genuinely open. */
    void showMenuForCapture();
    struct MenuShot { juce::Image image; int windows = 0; };
    MenuShot captureOpenMenu();

    /** The plugin chip's colour and title: colour means "which plugin" here and nowhere
        else on the screen. */
    juce::Colour transitionPluginColour() const;
    juce::String transitionPluginName() const;

    /** The messages the app would send to light the controller: what a player looks
        at instead of the screen. Built from the app's own state, so a proof can read
        them without a controller plugged in, and sent to every open output when one
        is. */
    std::vector<juce::MidiMessage> buildMidiFeedback() const;
    void sendMidiFeedback();
    juce::String midiFeedbackJson() const;
    void proofSendControllerNote (int channel, int note, bool on);
    void proofClickDisplayButton() { displayButton.triggerClick(); }
    void proofClickDisplayCloseButton();
    void proofDeckControl (int step);

    /** One deck control on its own: a flat deck playing, then a single press. */
    /** True once the deck has a track in it. A case started before this records
        silence and reports it as a control that did nothing. */
    bool deckReady (int deckIndex);

    void proofDeckSetup (int step);

    /** Queues two tracks, which is the least an auto-mix can be asked to mix. */
    void proofQueueTwoTracks();

    /** Keeps the deck running while a case waits to press: a load finishing late
        stops the deck, and a stopped deck measures silence instead of the control. */
    void proofKeepDeckPlaying (int step);
    void proofDeckStep (int step);

    /** The crossfader moved a quarter of its travel at a time. */
    void proofCrossfade (int quarter);

    /** The RECORD button pressed the way a mouse presses it. */
    void proofRecordToggle();

    // ---- MIDI -----------------------------------------------------------
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

private:
    void timerCallback() override;

    void setUpMidi();
    void handleMidiOnMessageThread (const juce::MidiMessage& message);

public:
    void startRecording();
    void stopRecording();

    /** Records the headphone bus as well as the master, so the cue path can be
        checked against the sound rather than against the engine's own flags. */
    void startPhonesRecording();
    void proofCueSetup();
    void proofCueRestart();
    void proofModeSetup (int mode, int beats);
    bool proofDeckPlaying (int deckIndex);

    /** Playing and actually moving: a deck that reached the end still reports
        playing, and a measurement taken there reads silence. */
    bool proofDeckRunning (int deckIndex);
    void proofCueStep (int step);
    juce::String proofCueState();

private:
    juce::String recordingFolder() const;
    juce::String recordingFallbackFolder() const;
    MidiTarget selectedMidiTarget() const;
    void populateMidiTargets();
    void applyMidiTarget (const MidiTarget& target, int rawValue, bool trigger, bool invert);

    void applyTransitionBeats (int beats);
    void ejectDeck (int deckIndex);
    void requestLoad (int deckIndex);
    void startDeck (int deckIndex, bool play);
    void loadIntoDeck (int deckIndex, const juce::File& file);
    void setQueueMixOut();
    void updateMixOutMarkers();
    void handleCue (int deckIndex, int pad, bool altDown);
    void handleLoop (int deckIndex, int beats);
    // The looper: in and out on the grid, then halved or doubled while it plays.
    void handleLoopIn (int deckIndex);
    void handleLoopOut (int deckIndex);
    void handleLoopScale (int deckIndex, double factor);
    // Beat jump: a jump of the chosen length, landed on a beat of the grid.
    void handleBeatJump (int deckIndex, int direction);
    double loopInSeconds[2] { -1.0, -1.0 };
    // What the last jump and the last loop press did, so a proof can check the numbers
    // the app itself moved by rather than inferring them from a row that was printed a
    // second later.
    struct JumpProof
    {
        int deck = -1;
        int beats = 0;
        int direction = 0;
        double from = 0.0;
        double to = 0.0;
        bool valid = false;
    };
    JumpProof lastJump;
    juce::String lastLoopAction;
    double lastLoopStart = 0.0;
    double lastLoopEnd = 0.0;
    int lastLoopBeats = 0;
    void reLayLoopOnGrid (int deckIndex);
    void handleLoopOff (int deckIndex);
    std::array<double, Deck::numCuePoints> cuesFor (const juce::String& path) const;

    /** The cues for a freshly analysed track: the analysis pass has already put one
        on the first beat and one every sixteen beats after it, and this fills the
        pads that hold nothing. A cue he set by hand is his and is never replaced. */
    std::array<double, Deck::numCuePoints> applyAutoCues (const TrackInfo& info);
    void storeCue (const juce::String& path, int pad, double seconds);
    void loadCueData();
    void saveCueData();

    /** Set when the cue store has changed and has not been written yet: the write
        happens on the timer, never inside a load. */
    bool cueStoreDirty = false;

    juce::var cueStore;
    juce::File cueFile;

    /** Per file: the analyser's first beat and bar phase, and how far a hand has moved
        the grid since. Kept beside the cues, because it belongs to the track. */
    juce::var gridStore;
    juce::File gridFile;
    void setStatus (const juce::String& message, bool isError = false);

    // Audio output: the device is opened through one path, so the selector, the
    // status line and the play gate all read the same state.
    void openAudioDevice (const juce::String& preferredName);
    void reopenCueDeviceAfterMasterChange();
    void refreshAudioDevices();
    void refreshOutputPairs();
    void saveOutputPairs();

    /** The selector says no device when nothing is open. A device name left sitting
        in the box while no output is running is a small lie, and the box is read
        before the status line. */
    void showNoDeviceInSelector();

    void showDisplaySettings();

    /** Follows a controller that appears while the app is running, unless he has picked
        an output himself. */
    void followControllerOutput();
    bool isDisplayPanelOpen() const;
    void applyDisplaySettings();
    void loadDisplaySettings();
    void saveDisplaySettings();

    void updateTransitionUi();

    class LoadJob;

    /** Loads that were still decoding when another load replaced them. They are
        kept alive until their own thread ends, because deleting a running thread's
        object is what a crash looks like from the outside. */
    std::vector<std::unique_ptr<LoadJob>> retiredJobs;

    void startLoadJob (std::unique_ptr<LoadJob>& slot, int deckIndex, const juce::File& file,
                       const std::function<void (int, Deck::LoadedTrack*)>& onReady,
                       const std::function<void (int, const juce::String&)>& onFailed,
                       std::function<void (float)> onProgress);

    MixEngine engine;
    juce::AudioDeviceManager deviceManager;

    // ---- two devices at once ------------------------------------------------
    // The master device plays the room; the cue device is the headphones. They are two
    // separate clocks, so the cue mix crosses between them through a ring buffer that
    // steers its own read rate, rather than being handed over frame for frame.
    blendy::CueFeed cueFeed;
    juce::AudioDeviceManager cueDeviceManager;
    std::unique_ptr<blendy::CueDeviceOutput> cueOutput;
    juce::String cueDeviceName;            // empty when the cue shares the master device
    juce::ComboBox cueDeviceBox;
    void refreshCueDevices();
    void openCueDevice (const juce::String& preferredName);
    void closeCueDevice();
    bool cueOnItsOwnDevice() const { return cueOutput != nullptr && cueDeviceName.isNotEmpty(); }

    bool deviceReopenPending = false;
    bool deviceReopenSuppressed = false;   // the no-device proof simulates absent hardware
    // A device that has opened once is one the app must get back. Without this the app
    // only asked for another device when the manager broadcast a change, and a close that
    // arrives after the broadcast left it with no output and nothing pending: the proof
    // measured hasDevice false, no reopen attempted, and a status line still naming the
    // device that had gone.
    bool deviceHasOpened = false;
    juce::AudioSourcePlayer sourcePlayer;
    std::unique_ptr<MixEngineSource> engineSource;
    juce::AudioBuffer<float> cueBuffer;
    juce::AudioBuffer<float> phonesBuffer;

    std::unique_ptr<DeckView> deckA;
    std::unique_ptr<DeckView> deckB;

    LibraryModel libraryModel;
    LibraryScanner libraryScanner { libraryModel };
    std::unique_ptr<LibraryView> libraryView;
    std::unique_ptr<QueueView> queueView;
    std::unique_ptr<FxView> fxView;
    AutoMixQueue queue;
    TapTempo tapTempo;
    juce::TextButton revealButton { "SHOW" };
    juce::TextButton libraryTab { "LIBRARY" };
    juce::TextButton queueTab { "QUEUE" };
    juce::TextButton fxTab { "FX" };
    juce::Label panelStatusLabel;
    juce::String loadRaceFirst, loadRaceSecond;
    bool autoMixRunning = false;
    bool transitionFired = false;
    bool captureSeekPending = false;
    int outgoingDeck = 0;

    void showTab (int index);
    void addSelectedToQueue();
    void startAutoMix();
    void stopAutoMix();
    void driveAutoMix();
    juce::File libraryCacheFile;

    juce::TextButton transitionButton { "TRANSITION" };
    // Three visible lengths, in bars now rather than beats: his rule is a phrase, and the
    // engine takes beats, so the numbers on the buttons are bars and the handlers convert.
    juce::TextButton beats4 { "4" };      // 4 bars
    juce::TextButton beats8 { "16" };     // 16 bars
    juce::TextButton beats32 { "32" };    // 32 bars, his length
    juce::TextButton beats16 { "64" };    // 64 bars
    juce::ComboBox modeBox;
    juce::Slider crossfader { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    juce::Slider cueMixSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider phonesSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::TextButton splitButton { "SPLIT" };

    /** Takes the crossfader out of the mix. He mixes on the channel faders and does not
        want a second fader in the path. */
    juce::TextButton crossfaderEnableButton { "XFADE" };
    juce::Label cueMixLabel { {}, "CUE MIX" };
    juce::Label phonesLabel { {}, "PHONES" };
    juce::Slider masterSlider { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Label masterLabel { {}, "MASTER" };

    juce::Label wordmark;
    juce::Label buildLabel;
    juce::Label masterBpmLabel;
    juce::Label transitionStateLabel;
    juce::Label transitionValueLabel;
    juce::Rectangle<int> progressBarBounds;
    juce::Rectangle<int> displayBounds;
    juce::Rectangle<int> mixerBounds;
    juce::Rectangle<int> crossBlockBounds;
    juce::Rectangle<int> pluginChipBounds;
    int currentTransitionMode = 0;
    // A lost audio device is retried on the timer with a backoff, never in a spin.
    int deviceRetryTicks = 0;
    int deviceRetryAttempts = 0;
    static int retryDelayTicks (int attempts);
    juce::Label statusLabel;
    juce::Label limiterLabel;
    juce::TextButton recordButton { "RECORD" };
    juce::TimeSliceThread recorderThread { "blendy-recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> recorderWriter;
    juce::TimeSliceThread phonesThread { "blendy-phones" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> phonesWriter;
    juce::File phonesRecordingFile;
    juce::File recordingFile;
    juce::int64 recordingStartMs = 0;
    juce::int64 recordStartRendered = 0;
    double recordingRate = 48000.0;
    juce::int64 recordingStatusUntilMs = 0;
    // A failed start has to say so on the button itself: the status line scrolls
    // away under whatever the deck says next, and the press then looks ignored.
    juce::int64 recordErrorUntilMs = 0;
    void recordStartFailed (const juce::String& reason);
    juce::File libraryFolderFile;
    juce::int64 soakStartMs = 0;
    int soakTransitions = 0;
    int soakFilterSign = 1;
    int lastStallSecond = -100;
    int mixWaitTicks = 0;
    int loadsA = 0;
    int loadsB = 0;

    /** The transition state the status strip was last written for. */
    MixEngine::TransitionState lastTransitionState = MixEngine::TransitionState::idle;

    /** The last few tap times the tap handler saw, so a proof can compare the tempo
        the app worked out with the intervals that actually reached it. */
    std::vector<double> recentTapSeconds;
    int startCalls = 0;
    bool autoMixLooping = false;
    int lastIncoming = -1;
    MixEngine::TransitionState soakLastTransition = MixEngine::TransitionState::idle;
    bool libraryCaptureLoadPending = false;

    juce::TextButton midiLearnButton { "MIDI LEARN" };
    juce::ComboBox midiTargetBox;
    juce::ComboBox audioDeviceBox;

    /** Which pair of the device's outputs carries the master and which carries the cue,
        in words. Hidden when there is nothing to choose: a two-output device shares its
        one pair and says so. */
    juce::ComboBox outputPairBox;
    juce::TextButton displayButton { "SETTINGS" };
    // Owned as a plain Component because the panel class lives in the .cpp; the
    // only place that knows its type is the code that creates it.
    std::unique_ptr<juce::Component> displayPanel;
    PreviewWell previewWell;
    MidiMapping midiMapping;
    juce::File midiFile;
    bool midiLearnArmed = false;
    juce::StringArray midiDeviceNames;
    juce::StringArray midiOpenDevices;
    // Controllers get told what the app is doing: the lights on a REV1 are the only
    // state a DJ sees while both hands are on the unit.
    juce::StringArray midiOutputDevices;
    std::vector<std::unique_ptr<juce::MidiOutput>> midiOutputs;
    juce::StringArray midiFeedbackSent;
    juce::int64 midiFeedbackTickMs = 0;
    juce::String midiProfileName;
    juce::String midiLastText;
    juce::String midiLearnProofJson;
    juce::String audioDeviceProofJson;
    juce::String noDeviceProofJson;
    int midiPollTicks = 0;
    juce::Label midiDevicesLabel;
    juce::Label midiLastLabel;

    void refreshMidiDevices();
    void updateMidiStatusLabels();

    juce::Label crossfaderLabel { {}, "CROSSFADER" };
    juce::Label beatsLabel { {}, "BARS" };
    juce::Label modeLabel { {}, "MODE" };

    double transitionProgress = 0.0;

    // What the status line last said about the phrase the transition is waiting for, so
    // it is written once rather than sixty times a second, and whether the phrase
    // shortfall has been reported for this transition.
    juce::String lastArmedStatus;
    bool phraseShortfallShown = false;

    std::unique_ptr<LoadJob> loadJobA;
    std::unique_ptr<LoadJob> loadJobB;

    juce::String deviceDescription;
    bool devicePinnedByUser = false;
    int syncGridWarning = -1;   // the deck whose sync was refused as an octave apart
    juce::String lastControllerOutputTried;

    // Display settings: what the waveform looks like. Persisted with the app data,
    // so a DJ's choice survives a restart.
    int displayStyle = 0;
    int displayScheme = 0;
    double displayZoom = 8.0;
    bool displayGrid = true;
    juce::String deviceFormat;
    int currentTransitionBeats = 8;
    bool deviceOpen = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

} // namespace blendy
