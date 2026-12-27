#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "Audio/Deck.h"
#include "UI/JogWheel.h"
#include "UI/LevelMeter.h"
#include "UI/WaveformView.h"
#include "UI/WaveformStrip.h"

namespace blendy
{

/** One deck: jog, header, waveform, transport, loop row, cue pads, EQ, level. */
class DeckView final : public juce::Component,
                       private juce::Timer,
                       public juce::FileDragAndDropTarget,
                       public juce::DragAndDropTarget
{
public:
    DeckView (int deckIndex, const juce::String& deckName);
    ~DeckView() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;

    // A drag that starts inside Blendy: a library row.
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    void setTrackInfo (const TrackInfo& info, std::shared_ptr<const std::vector<float>> peaksMin,
                       std::shared_ptr<const std::vector<float>> peaksMax,
                       std::shared_ptr<const std::vector<float>> bandLow,
                       std::shared_ptr<const std::vector<float>> bandMid,
                       std::shared_ptr<const std::vector<float>> bandHigh);
    void setAnalysing (bool isAnalysing, float progress, const juce::String& message);

    /** The deck's own state line as it reads on screen, and whether it is still working
        on an analysis. A proof reads these instead of a screenshot. */
    juce::String stateText() const { return stateLabel.getText(); }

    /** The strip across the top of the window that carries this deck's waveform, its
        name, tempo, key and section meter. The deck owns it and feeds it; the window
        places it. */
    WaveformStrip& waveform() { return *waveformStrip; }

    /** Where the strip sits in the window, so a proof that measures the waveform's
        pixels can turn them into the window's coordinates. */
    void setWaveformOrigin (juce::Point<int> origin) { waveformOrigin = origin; }

    /** Where the detail waveform sits in this deck, and what stretch it is showing, so
        a proof can measure the marks it draws instead of assuming they are right. */
    juce::Rectangle<int> detailBounds() const
    {
        return detail.getBounds().translated (waveformOrigin.x, waveformOrigin.y);
    }
    std::pair<double, double> detailWindow() const { return detail.visibleWindow(); }
    juce::Rectangle<int> detailWindowArea() const
    {
        const auto inside = detail.windowAreaForProof();
        const auto origin = detail.getBounds().getPosition();

        return inside.toNearestInt().translated (origin.x + waveformOrigin.x,
                                                 origin.y + waveformOrigin.y);
    }
    bool isAnalysingTrack() const noexcept { return analysing; }
    void setError (const juce::String& message);
    void setPlayingState (bool isPlaying);

    /** Presses PLAY the way a mouse does. A harness that sets the transport
        directly never touches the button, which is how a dead button shipped. */
    void clickPlay() { playButton.triggerClick(); }
    void clickSync() { syncButton.triggerClick(); }
    void clickPfl() { pflButton.triggerClick(); }
    void clickLoop() { loopToggle.triggerClick(); }
    void clickCue (int pad) { if (juce::isPositiveAndBelow (pad, Deck::numCuePoints)) cuePads[(size_t) pad].triggerClick(); }
    void clickEject() { ejectButton.triggerClick(); }

    /** Presses LOAD the way a mouse does: the button, its handler and the file
        picker it opens, not a load called behind them. */
    void clickLoad() { loadButton.triggerClick(); }

    /** The grid buttons, pressed the way a mouse presses them. */
    void clickGrid (int direction) { (direction < 0 ? gridBack : gridForward).triggerClick(); }

    /** The bar-phase button, pressed the way a mouse presses it. */
    void clickBarPhase() { barPhaseButton.triggerClick(); }

    /** The grid shift, in beats, as the label under the buttons shows it. */
    void setGridShift (double shiftSeconds, double bpm);

    /** Moves the bar lines on both waveforms to the grid the deck is playing on. */
    void setGridFirstBeat (double seconds);

    /** Which beat of the bar carries the downbeat, 0-3, and the button that moves it. */
    void setBarPhaseNumber (int beats);

    /** The bar and beat readout as the layout left it: the width it was given and the
        width its own words need. A readout narrower than its words is a readout that is
        cut, which is the fault this deck has been handed twice. */
    juce::String gridReadoutState() const;

    /** The looper's four buttons, pressed the way a mouse presses them. */
    void clickLoopIn() { loopInButton.triggerClick(); }
    void clickLoopOut() { loopOutButton.triggerClick(); }
    void clickLoopScale (double factor) { (factor < 1.0 ? loopHalf : loopDouble).triggerClick(); }

    /** Beat jump, pressed the way a mouse presses it. */
    void clickBeatJump (int direction) { (direction < 0 ? jumpBack : jumpForward).triggerClick(); }

    /** The length a beat jump will use: the same length the loop pads are on. */
    int beatJumpBeats() const noexcept { return currentLoopBeats; }

    /** The loop length buttons, pressed the way a mouse presses them, by length in beats. */
    void clickLoopLength (int beats)
    {
        if (lengthInBars && beats % 4 == 0)
        {
            clickBarLength (beats / 4);
            return;
        }

        const int* values = beatPadBeats();
        int index = 0;

        for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
        {
            if (values[index] == beats)
            {
                button->triggerClick();
                return;
            }

            ++index;
        }

        loop4.triggerClick();
    }

    /** A length counted in bars, which is how a performer counts a long jump: eight bars is
        thirty-two beats in four-four. Presses the unit toggle first when the pads are
        showing beats, the way a performer would have to. */
    void clickBarLength (int bars)
    {
        if (! lengthInBars)
            lengthUnit.triggerClick();

        const int* values = barPadBeats();
        int index = 0;

        for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
        {
            if (values[index] == juce::jmax (1, bars) * 4)
            {
                button->triggerClick();
                return;
            }

            ++index;
        }
    }

    /** What the unit toggle and the four length pads say, as they are drawn. */
    juce::String lengthUnitText() const { return lengthUnit.getButtonText(); }
    juce::String lengthPadText (int index) const
    {
        const juce::TextButton* pads[4] = { &loop1, &loop2, &loop4, &loop8 };
        return pads[juce::jlimit (0, 3, index)]->getButtonText();
    }

    /** What the jump pair says it will do, as it is drawn. */
    juce::String jumpBackText() const { return jumpBack.getButtonText(); }
    juce::String jumpForwardText() const { return jumpForward.getButtonText(); }

    /** A knob turned to a value: the slider moves, and its own handler runs. */
    void turnGain (double db) { gainTrim.setValue (db, juce::sendNotificationSync); }
    void turnEq (int band, double db)
    {
        auto& slider = band == 0 ? eqLow : (band == 1 ? eqMid : eqHigh);
        slider.setValue (db, juce::sendNotificationSync);
    }
    void turnFilter (double amount) { filterKnob.setValue (amount, juce::sendNotificationSync); }
    void turnDeckFx (double mix) { fxKnob.setValue (mix, juce::sendNotificationSync); }

    /** A click on the detail window at a fraction of its length: the seek a person gets. */
    void clickWaveform (double fraction) { detail.clickSeek (fraction); }

    // Display settings, applied to this deck's waveform.
    void setWaveformStyle (int style) { overview.setWaveformStyle (style); detail.setWaveformStyle (style); }
    void setWaveformScheme (int scheme) { overview.setColourScheme (scheme); detail.setColourScheme (scheme); }
    void setGridVisible (bool visible) { detail.setGridVisible (visible); }
    void setWaveformZoom (double seconds) { detail.setZoomSeconds (seconds); }
    double getWaveformZoom() const { return detail.getZoomSeconds(); }
    void setRate (double rate);
    void setSyncEnabled (bool canSync);

    /** True while a jog bend is holding the tempo away from the fader's rate: a
        synced deck must not have its bend cancelled by SYNC following the other one. */
    bool isBending() const { return bending; }

    /** The button's own state: lit while this deck is following the other one. */
    void setSyncState (bool synced);
    bool isSyncLit() const { return syncButton.getToggleState(); }

    /** What the tempo readout says, which is the number a DJ compares across decks. */
    /** The tempo the deck shows: the hub's number. The strip header's label is emptied on
        purpose, so reading it reported an empty tempo on a deck that was displaying one. */
    juce::String tempoReadoutText() const { return jog.tempoText(); }
    void setCueState (const std::array<double, Deck::numCuePoints>& cues,
                      const std::vector<juce::String>& cueSections = {});

    /** The section the playhead is in, as it reads on screen, so a proof can check the
        meter against the analysis instead of looking at a picture. */
    juce::String sectionText() const { return sectionTextCache; }

    /** The loop length the deck is set to, in beats: what the loop pads show. */
    int loopBeats() const { return currentLoopBeats; }
    juce::String sectionMeterState() const;

    /** What the eight cue pads actually show, as data rather than as pixels: each pad's
        colour and whether it reads as set. A screenshot cannot be counted by eye. */
    juce::String cuePadState() const;
    void setLoopState (bool active, int beats);
    void setMixOut (bool active, double seconds);
    void setFilterAmount (double amount);
    void refreshFromDeck();

    // Driven by MIDI: set the control and let its own handler run, so the UI and
    // the engine always agree.
    void applyGainDb (double db);
    void applyEqDb (int band, double db);
    void applyPlayPause (bool playing);
    void applyCue (int pad);
    void applyLoopToggle();
    void applyTrimDb (double db);
    void applyPfl (bool on);
    void applyTempoPercent (double percent);
    void applyJogTicks (int ticks);

    /** A hand on the platter: the wheel scratches while it is there. */
    void applyJogTouch (bool touched);
    void applyBeatLoop (int beats);
    void applySync();
    void applyLoopScale (double factor);
    void applyLoopIn();
    void applyLoopOut();

    std::function<void()> onLoad;
    std::function<void()> onEject;
    std::function<void (const juce::File&)> onFileDropped;
    std::function<void (int libraryIndex)> onLibraryDropped;
    std::function<void (bool)> onPlayPause;
    std::function<void()> onSync;
    std::function<void (int band, float db)> onEqChanged;
    std::function<void (float db)> onGainChanged;
    std::function<void (int pad, bool altDown)> onCuePressed;
    std::function<void (bool)> onPflToggled;
    std::function<void (float)> onTrimChanged;
    std::function<void (float)> onFilterChanged;

    /** The beat grid moved by hand: -1 a quarter beat back, +1 a quarter beat on. */
    std::function<void (int direction)> onGridNudge;

    /** The downbeat moved by hand: -1 a beat back, +1 a beat on. */
    std::function<void (int direction)> onBarPhaseShift;
    std::function<void (float)> onDeckFxChanged;
    std::function<void (int beats)> onLoopSet;
    std::function<void()> onLoopOff;
    // The looper: in and out pressed by hand, then halved or doubled.
    std::function<void()> onLoopIn;
    std::function<void()> onLoopOut;
    std::function<void (double)> onLoopScale;
    // Beat jump: forward and back by the length the pads are on.
    std::function<void (int)> onBeatJump;
    std::function<void (double)> onTempoChanged;   // percent, + means faster

    Deck* deck = nullptr;

private:
    /** The file's tempo and the rate being played, drawn as the tempo being played:
        after a SYNC the two files still differ while the decks are locked. */
    void refreshTempoReadout();

    double trackBpm = 0.0;
    // The section meter: which section the playhead is in, how many bars it has, and
    // how far through them the playhead is.
    // Drawn in paint() rather than carried by a Label: the meter is a row of text and a
    // bar in the deck's own colours, and a Label in this row did not appear at all.
    std::unique_ptr<WaveformStrip> waveformStrip;
    juce::Point<int> waveformOrigin;
    juce::Rectangle<int> sectionRowArea;
    juce::Rectangle<int> sectionMeterArea;
    juce::String sectionTextCache;
    std::shared_ptr<const std::vector<SectionMark>> trackSections;
    double trackFirstDownbeat = 0.0;
    double trackDurationSeconds = 0.0;
    int sectionIndex = -1;
    int sectionBarCount = 0;
    int sectionBarsDone = 0;
    double sectionFraction = 0.0;
    double shownRate = 1.0;

    void timerCallback() override;
    void applyBend (double amount);
    void updateCueButtons (const std::array<double, Deck::numCuePoints>& cues,
                           const std::vector<juce::String>& cueSections);
    void refreshSectionMeter();
    double trackPositionSeconds() const;

    /** Where the playhead is in the song's structure: the section, how many of its bars
        have gone, and how far through it the playhead is. */
    struct SectionNow
    {
        int index = -1;
        int barCount = 0;
        int barsDone = 0;
        double fraction = 0.0;
    };

    SectionNow currentSection() const;
    void updateLoopButtons (bool active, int beats);
    void chooseLength (int index);
    void applyLengthLabels();
    bool lengthFitsUnit() const;
    static const int* beatPadBeats();
    static const int* barPadBeats();

    int index = 0;
    juce::String name;

    JogWheel jog;
    // The reference separates the two: a whole-track band across the top of the deck,
    // and a tall vertical detail window beside the jog.
    WaveformView overview;
    WaveformView detail;

    juce::TextButton pflButton { "PFL" };
    juce::Slider gainTrim { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Label gainLabel;
    juce::Label gainValue;
    LevelMeter meter;

    juce::TextButton loadButton { "LOAD" };
    juce::TextButton gridBack { "<" };
    juce::TextButton gridForward { ">" };
    juce::TextButton barPhaseButton { "1" };
    juce::Label gridLabel;
    juce::Label gridValue;
    juce::TextButton ejectButton { "EJECT" };
    juce::TextButton playButton { "PLAY" };
    juce::TextButton syncButton { "SYNC" };

    juce::TextButton loop1 { "1" }, loop2 { "2" }, loop4 { "4" }, loop8 { "8" };
    // The unit the four length pads are in. One control, not three more pads: the pads are
    // renamed in place, so every length stays on the faceplate at every window size.
    juce::TextButton lengthUnit { "BEAT" };
    bool lengthInBars = false;
    juce::TextButton loopToggle { "LOOP" };

    // The reference puts a pitch fader beside the jog; the deck cannot be mixed
    // into a running set without one.
    juce::Slider tempoFader;
    juce::Label tempoReadout;

    // The second bank of pads: the eight beat loops the REV1 sends on its own
    // note range, so the hardware's loop bank has something to press.
    std::array<juce::TextButton, 8> loopPads;

    // The performance row: the looper's four buttons and the beat jump pair. Two pads of
    // the row are left out rather than filled with something that does nothing.
    juce::TextButton loopInButton { "IN" };
    juce::TextButton loopOutButton { "OUT" };
    juce::TextButton loopHalf;
    juce::TextButton loopDouble;
    juce::TextButton jumpBack { "\xc2\xab" "4" };
    juce::TextButton jumpForward { "4\xc2\xbb" };
    double loopInSeconds = -1.0;
    int currentLoopBeats = 4;
    // The cue times the pads were last given, so the proof reads "set" from the cue
    // itself rather than from whatever tint the pad happens to carry.
    std::array<double, Deck::numCuePoints> lastCues { -1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0 };
    std::array<juce::TextButton, Deck::numCuePoints> cuePads;
    juce::Label loopLabel { {}, "BEATS" };
    juce::Label cueLabel { {}, "CUES" };
    // The second pad row is the loop lengths, and under a CUES heading with no label of
    // its own it read as a second row of cues.
    juce::Label loopPadsLabel { {}, "LOOP" };
    juce::Label mixInLabel { {}, "MIX IN" };
    juce::Label mixOutLabel { {}, "MIX OUT" };

    juce::Label titleLabel;
    juce::Label bpmLabel;
    /** The key, drawn rather than laid out as a string: the accidental is its own
        larger run, because at eleven pixels a sharp reads as an F. */
    class KeyLabel final : public juce::Component
    {
    public:
        void setKey (const juce::String& nameText, const juce::String& camelotText);
        void paint (juce::Graphics& g) override;

    private:
        juce::String name { "--" };
        juce::String code;
    };

    KeyLabel keyLabel;
    juce::Label stateLabel;

    juce::Slider eqLow { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider eqMid { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider eqHigh { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider filterKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Slider channelFader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };

    juce::Label eqLowLabel, eqMidLabel, eqHighLabel;
    juce::Label filterLabel, filterValue;
    // The deck's own echo: the reference gives each deck an effect of its own, and a
    // performer works one deck at a time rather than the whole room.
    juce::Slider fxKnob { juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox };
    juce::Label fxLabel, fxValue;
    juce::Label eqLowValue, eqMidValue, eqHighValue;
    juce::Label levelLabel;
    juce::Label levelValue;

    bool analysing = false;
    float analyseProgress = 0.0f;
    bool dragHighlight = false;
    double bendBaseRate = 1.0;
    double bendAmount = 0.0;
    bool bending = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeckView)
};

} // namespace blendy
