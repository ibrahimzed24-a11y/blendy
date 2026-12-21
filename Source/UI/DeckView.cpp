#include "UI/DeckView.h"

#include <cstdio>

#include "UI/KeyReadout.h"
#include "UI/Tokens.h"

#include <cmath>

namespace blendy
{

using namespace tokens;

namespace
{
/** One tick of a controller's jog is a hundredth of a second of audio: a REV1 sends
    around a hundred and eighty ticks a revolution, which is the 1.8 s the mouse
    platter covers. */
constexpr double secondsPerJogTick = 0.01;

/** One jog tick bends the tempo by this fraction while the deck plays: a slow turn
    accumulates to a percent or two, a fast spin reaches the limit, and letting go
    puts it back on the fader's rate. */
constexpr double jogBendPerTick = 0.0025;
constexpr double maxBend = 0.12;
constexpr int bendReleaseMs = 180;

/** What the filter knob is doing, in Hz, or OFF at the centre. */
juce::String describeFilter (float amount)
{
    if (std::abs (amount) < 0.005f)
        return "OFF";

    const auto hz = amount < 0.0f ? DeckFilter::lowPassCutoff (amount) : DeckFilter::highPassCutoff (amount);
    const juce::String value = hz >= 1000.0 ? juce::String (hz / 1000.0, 1) + "K"
                                            : juce::String (juce::roundToInt (hz));

    return (amount < 0.0f ? "LP " : "HP ") + value;
}

} // namespace

DeckView::DeckView (int deckIndex, const juce::String& deckName)
    : index (deckIndex), name (deckName)
{
    setOpaque (false);

    titleLabel.setText ("NO TRACK", juce::dontSendNotification);
    titleLabel.setFont (type::title());
    titleLabel.setColour (juce::Label::textColourId, colour::textPrimary);
    titleLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (titleLabel);

    bpmLabel.setText ("--", juce::dontSendNotification);
    bpmLabel.setFont (type::numericLg());
    bpmLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    bpmLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (bpmLabel);

    keyLabel.setKey ("--", {});
    addAndMakeVisible (keyLabel);

    stateLabel.setFont (type::label());
    stateLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    stateLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (stateLabel);


    for (auto* label : { &mixInLabel, &mixOutLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textTertiary);
        label->setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (*label);
    }

    mixOutLabel.setJustificationType (juce::Justification::centredRight);

    addAndMakeVisible (jog);
    overview.setOverviewOnly (true);
    overview.setVertical (false);
    detail.setDetailOnly (true);
    // Time runs across the deck, not down it: the detail window is a wide band now, so
    // the waveform, its beat grid, its cue marks and its playhead all read left to
    // right. Left vertical, it drew a horizontal playhead and stacked its bar numbers
    // up the left edge inside a box 300 pixels wide.
    detail.setVertical (false);
    addAndMakeVisible (overview);
    addAndMakeVisible (detail);

    // A click or drag on the waveform or its strip seeks the deck.
    detail.onSeek = [this] (double seconds)
    {
        if (deck != nullptr)
            deck->seekSeconds (seconds);
    };

    loadButton.onClick = [this] { if (onLoad != nullptr) onLoad(); };
    ejectButton.onClick = [this] { if (onEject != nullptr) onEject(); };
    // JUCE updates the toggle before sending the click notification. Read the
    // new state here. onStateChange also fires for hover and button-down changes.
    playButton.onClick = [this] { if (onPlayPause != nullptr) onPlayPause (playButton.getToggleState()); };
    syncButton.onClick = [this] { if (onSync != nullptr) onSync(); };

    playButton.setClickingTogglesState (true);

    pflButton.setClickingTogglesState (true);
    pflButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    pflButton.setColour (juce::TextButton::buttonOnColourId, colour::accentDim);
    pflButton.onClick = [this]
    {
        if (onPflToggled != nullptr)
            onPflToggled (pflButton.getToggleState());
    };
    addAndMakeVisible (pflButton);

    for (auto* button : { &loadButton, &ejectButton, &playButton, &syncButton })
    {
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        addAndMakeVisible (*button);
    }

    // After the loop, not before it: that loop sets every transport button back to
    // the same raised grey, which is why the first attempt at this fill did nothing.
    // PLAY is the primary action on the deck, so it is filled and its label is dark.
    playButton.setColour (juce::TextButton::buttonColourId, colour::accentSignal);
    playButton.setColour (juce::TextButton::buttonOnColourId, colour::accentSignal);
    playButton.setColour (juce::TextButton::textColourOffId, colour::textInverse);
    playButton.setColour (juce::TextButton::textColourOnId, colour::textInverse);

    // SYNC is the other transport control the reference fills when it is on.
    syncButton.setColour (juce::TextButton::buttonOnColourId, colour::accentSignal);
    syncButton.setColour (juce::TextButton::textColourOnId, colour::textInverse);

    for (auto* label : { &loopLabel, &cueLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textSecondary);
        addAndMakeVisible (*label);
    }

    // Loop lengths, in beats.
    int beats = 1;
    for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
    {
        const int thisBeats = beats;
        button->setClickingTogglesState (true);
        button->setRadioGroupId (8100 + index);
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        button->setColour (juce::TextButton::buttonOnColourId, colour::accentDim);
        button->onClick = [this, thisBeats]
        {
            currentLoopBeats = thisBeats;
            updateLoopButtons (loopToggle.getToggleState(), currentLoopBeats);

            // A length chosen while a loop is running moves that loop. Chosen while
            // nothing is running it only selects, and LOOP starts it: otherwise this
            // press would light the LOOP button, and the next press would release the
            // loop the performer was trying to start.
            if (loopToggle.getToggleState() && onLoopSet != nullptr)
                onLoopSet (thisBeats);
        };
        addAndMakeVisible (*button);
        beats *= 2;
    }

    // The grid: two buttons that move the first beat a quarter beat at a time, and a
    // label that says how far it has been moved. Four presses rotate the bar, which is
    // the other half of the same control.
    for (auto* button : { &gridBack, &gridForward })
    {
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        addAndMakeVisible (*button);
    }

    gridBack.onClick = [this] { if (onGridNudge != nullptr) onGridNudge (-1); };
    gridForward.onClick = [this] { if (onGridNudge != nullptr) onGridNudge (1); };

    // The bar phase: which beat of the bar the downbeat falls on, 1-4. A track the
    // analyser read a beat out can be put right by hand, and the bar lines, the
    // transition's downbeat and the queue all follow it.
    barPhaseButton.setTooltip ("Which beat of the bar is the downbeat");
    barPhaseButton.setColour (juce::TextButton::buttonColourId, colour::surfacePanel);
    barPhaseButton.setColour (juce::TextButton::textColourOffId, colour::textSecondary);
    barPhaseButton.onClick = [this]
    {
        if (onBarPhaseShift != nullptr)
            onBarPhaseShift (1);
    };
    addAndMakeVisible (barPhaseButton);

    gridLabel.setFont (type::label());
    gridLabel.setColour (juce::Label::textColourId, colour::textTertiary);
    gridLabel.setJustificationType (juce::Justification::centredRight);
    gridLabel.setText ("GRID", juce::dontSendNotification);
    addAndMakeVisible (gridLabel);

    loopToggle.setClickingTogglesState (true);
    loopToggle.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    loopToggle.onClick = [this]
    {
        if (loopToggle.getToggleState())
        {
            if (onLoopSet != nullptr)
                onLoopSet (currentLoopBeats);
        }
        else if (onLoopOff != nullptr)
        {
            onLoopOff();
        }
    };
    addAndMakeVisible (loopToggle);

    for (int pad = 0; pad < Deck::numCuePoints; ++pad)
    {
        auto& button = cuePads[static_cast<size_t> (pad)];
        button.setButtonText (juce::String (pad + 1));
        // The cue pads read as one bank, in their own colour, not as eight more
        // grey buttons among the rest.
        button.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff1b3a44));
        button.onClick = [this, pad]
        {
            if (onCuePressed != nullptr)
                onCuePressed (pad, juce::ModifierKeys::getCurrentModifiers().isAltDown());
        };
        addAndMakeVisible (button);
    }

    // The pitch fader. The stretch engine is honest from 0.75x to 1.5x, so the
    // fader gives a symmetric quarter tone either way and the centre is exact.
    tempoFader.setSliderStyle (juce::Slider::LinearVertical);
    tempoFader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    tempoFader.setRange (-25.0, 25.0, 0.1);
    tempoFader.setValue (0.0, juce::dontSendNotification);
    tempoFader.setDoubleClickReturnValue (true, 0.0);
    tempoFader.onValueChange = [this]
    {
        const auto percent = tempoFader.getValue();

        if (deck != nullptr)
            deck->setRate (1.0 + percent / 100.0);

        tempoReadout.setText ((percent > 0.05 ? "+" : "") + juce::String (percent, 1) + "%",
                              juce::dontSendNotification);
        tempoReadout.setColour (juce::Label::textColourId,
                                std::abs (percent) > 0.05 ? colour::accentSignal : colour::textSecondary);

        // A hand on the fader takes the tempo back: SYNC is a state, not a one-off
        // command, and it ends the moment he sets the tempo himself.
        if (syncButton.getToggleState())
            syncButton.setToggleState (false, juce::dontSendNotification);

        if (onTempoChanged != nullptr)
            onTempoChanged (percent);
    };
    addAndMakeVisible (tempoFader);

    tempoReadout.setText ("0.0%", juce::dontSendNotification);
    tempoReadout.setFont (type::numericSm());
    tempoReadout.setColour (juce::Label::textColourId, colour::textSecondary);
    tempoReadout.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (tempoReadout);

    // The loop bank: the eight lengths the REV1's second pad bank sends.
    static const int loopBeats[8] = { 1, 2, 4, 8, 16, 32, 64, 128 };
    static const char* loopNames[8] = { "1", "2", "4", "8", "16", "32", "64", "128" };

    for (int i = 0; i < 8; ++i)
    {
        auto& button = loopPads[static_cast<size_t> (i)];
        button.setButtonText (loopNames[i]);
        button.setClickingTogglesState (true);
        button.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2a2440));
        button.setColour (juce::TextButton::buttonOnColourId, colour::accentDim);
        button.onClick = [this, i]
        {
            if (onLoopSet != nullptr)
                onLoopSet (loopBeats[i]);
        };
        addAndMakeVisible (button);
    }

    auto setUpKnob = [this] (juce::Slider& slider, juce::Label& label, juce::Label& value, const juce::String& text)
    {
        slider.setRange (-12.0, 12.0, 0.1);
        slider.setValue (0.0, juce::dontSendNotification);
        slider.setDoubleClickReturnValue (true, 0.0);
        addAndMakeVisible (slider);

        label.setText (text, juce::dontSendNotification);
        label.setFont (type::label());
        label.setColour (juce::Label::textColourId, colour::textSecondary);
        label.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (label);

        value.setText ("0.0", juce::dontSendNotification);
        value.setFont (type::numericSm());
        value.setColour (juce::Label::textColourId, colour::textSecondary);
        value.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (value);
    };

    // Gain trim: in front of the EQ, so a quiet file is lifted without moving the
    // channel fader.
    gainTrim.setRange (-12.0, 12.0, 0.1);
    gainTrim.setValue (0.0, juce::dontSendNotification);
    gainTrim.setDoubleClickReturnValue (true, 0.0);
    gainTrim.onValueChange = [this]
    {
        const auto value = static_cast<float> (gainTrim.getValue());
        gainValue.setText (juce::String (value, 1), juce::dontSendNotification);
        if (onTrimChanged != nullptr)
            onTrimChanged (value);
    };
    addAndMakeVisible (gainTrim);

    gainLabel.setText ("GAIN", juce::dontSendNotification);
    gainLabel.setFont (type::label());
    gainLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    gainLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (gainLabel);

    gainValue.setText ("0.0", juce::dontSendNotification);
    gainValue.setFont (type::numericSm());
    gainValue.setColour (juce::Label::textColourId, colour::textSecondary);
    gainValue.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (gainValue);

    meter.setProvider ([this] { return deck != nullptr ? deck->getPeakLevel() : 0.0f; });
    addAndMakeVisible (meter);

    setUpKnob (eqLow, eqLowLabel, eqLowValue, "LOW");
    setUpKnob (eqMid, eqMidLabel, eqMidValue, "MID");
    setUpKnob (eqHigh, eqHighLabel, eqHighValue, "HIGH");

    // The performance filter: one bipolar knob, centre is off. Left sweeps a
    // low-pass down, right sweeps a high-pass up, and the readout says which.
    filterKnob.setRange (-1.0, 1.0, 0.01);
    filterKnob.setValue (0.0, juce::dontSendNotification);
    filterKnob.setDoubleClickReturnValue (true, 0.0);
    filterLabel.setText ("FILTER", juce::dontSendNotification);
    filterLabel.setFont (type::label());
    filterLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    filterLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (filterLabel);

    filterValue.setText ("OFF", juce::dontSendNotification);
    filterValue.setFont (type::numericSm());
    filterValue.setColour (juce::Label::textColourId, colour::textSecondary);
    filterValue.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (filterValue);
    addAndMakeVisible (filterKnob);

    filterKnob.onValueChange = [this]
    {
        const auto amount = static_cast<float> (filterKnob.getValue());
        filterValue.setText (describeFilter (amount), juce::dontSendNotification);

        if (onFilterChanged != nullptr)
            onFilterChanged (amount);
    };

    // The deck's own echo, from nothing to fully wet.
    fxKnob.setRange (0.0, 1.0, 0.01);
    fxKnob.setValue (0.0, juce::dontSendNotification);
    fxKnob.setDoubleClickReturnValue (true, 0.0);
    for (auto* label : { &fxLabel, &fxValue })
    {
        label->setJustificationType (juce::Justification::centred);
        label->setFont (type::label());
    }

    fxLabel.setText ("FX", juce::dontSendNotification);
    fxValue.setText ("OFF", juce::dontSendNotification);
    addAndMakeVisible (fxKnob);
    addAndMakeVisible (fxLabel);
    addAndMakeVisible (fxValue);
    fxKnob.onValueChange = [this]
    {
        const auto mix = static_cast<float> (fxKnob.getValue());
        fxValue.setText (mix <= 0.001f ? juce::String ("OFF")
                                       : juce::String (juce::roundToInt (mix * 100.0f)) + "%",
                         juce::dontSendNotification);

        if (onDeckFxChanged != nullptr)
            onDeckFxChanged (mix);
    };

    eqLow.onValueChange = [this] { if (onEqChanged) onEqChanged (0, static_cast<float> (eqLow.getValue())); };
    eqMid.onValueChange = [this] { if (onEqChanged) onEqChanged (1, static_cast<float> (eqMid.getValue())); };
    eqHigh.onValueChange = [this] { if (onEqChanged) onEqChanged (2, static_cast<float> (eqHigh.getValue())); };

    levelLabel.setText ("LEVEL", juce::dontSendNotification);
    levelLabel.setFont (type::label());
    levelLabel.setColour (juce::Label::textColourId, colour::textSecondary);
    levelLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (levelLabel);

    levelValue.setText ("0.0", juce::dontSendNotification);
    levelValue.setFont (type::numericSm());
    levelValue.setColour (juce::Label::textColourId, colour::textSecondary);
    levelValue.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (levelValue);

    channelFader.setRange (-60.0, 6.0, 0.1);
    channelFader.setValue (0.0, juce::dontSendNotification);
    channelFader.setDoubleClickReturnValue (true, 0.0);
    channelFader.onValueChange = [this]
    {
        const auto value = static_cast<float> (channelFader.getValue());
        levelValue.setText (juce::String (value, 1), juce::dontSendNotification);
        if (onGainChanged) onGainChanged (value);
    };
    addAndMakeVisible (channelFader);

    // The jog scratches while the deck is stopped and bends pitch while it plays.
    jog.onTurn = [this] (double seconds, bool held)
    {
        if (deck == nullptr)
            return;

        if (held)
        {
            if (deck->isPlaying())
                applyBend (seconds * 0.6);
            else
            {
                deck->setScrubbing (true);
                deck->scrubBy (seconds);
            }
        }
        else
        {
            deck->setScrubbing (false);
        }
    };

    const auto positionProvider = [this]() -> double
    {
        return deck != nullptr ? deck->getPositionSeconds() : 0.0;
    };

    overview.setPositionProvider (positionProvider);
    detail.setPositionProvider (positionProvider);

    setAnalysing (false, 0.0f, {});
}

DeckView::~DeckView() = default;

void DeckView::KeyLabel::setKey (const juce::String& nameText, const juce::String& camelotText)
{
    if (name == nameText && code == camelotText)
        return;

    name = nameText;
    code = camelotText;
    repaint();
}

void DeckView::KeyLabel::paint (juce::Graphics& g)
{
    keyreadout::paint (g, getLocalBounds(), name, code, colour::textSecondary, colour::textTertiary);
}

void DeckView::applyBend (double amount)
{
    if (deck == nullptr)
        return;

    if (! bending)
    {
        bendBaseRate = deck->getRate();
        bendAmount = 0.0;
        bending = true;
    }

    // A bend accumulates: how far he turns decides how much the tempo moves, and how
    // fast he turns decides how quickly it gets there. Replacing the amount with the
    // last message's step meant a slow turn held a quarter of a percent, which is
    // half a BPM at 124 and useless for lining two tracks up.
    bendAmount = juce::jlimit (-maxBend, maxBend, bendAmount + amount);

    deck->setRate (bendBaseRate * (1.0 + bendAmount));
    startTimer (bendReleaseMs);
}

void DeckView::timerCallback()
{
    stopTimer();

    if (bending && deck != nullptr)
        deck->setRate (bendBaseRate);   // back to the fader's rate, or to SYNC's

    bending = false;
    bendAmount = 0.0;
}

void DeckView::setTrackInfo (const TrackInfo& info, std::shared_ptr<const std::vector<float>> peaksMin,
                             std::shared_ptr<const std::vector<float>> peaksMax,
                             std::shared_ptr<const std::vector<float>> bandLow,
                             std::shared_ptr<const std::vector<float>> bandMid,
                             std::shared_ptr<const std::vector<float>> bandHigh)
{
    titleLabel.setText (info.title.isNotEmpty() ? info.title : "NO TRACK", juce::dontSendNotification);
    trackBpm = info.bpm;
    shownRate = 1.0;
    refreshTempoReadout();
    keyLabel.setKey (info.key.isValid() ? info.key.name() : juce::String ("--"),
                     info.key.isValid() ? info.key.camelot() : juce::String());
    stateLabel.setText ({}, juce::dontSendNotification);
    analysing = false;

    // Both views get the same peaks: the band shows the whole track, the detail shows
    // the window around the playhead.
    for (auto* view : { &overview, &detail })
        view->setPeaks (peaksMin, peaksMax, bandLow, bandMid, bandHigh);
    trackSections = std::make_shared<const std::vector<SectionMark>> (info.sections);
    trackFirstDownbeat = info.bpm > 0.0
                             ? info.firstBeatSeconds + info.barPhaseBeats * 60.0 / info.bpm
                             : info.firstBeatSeconds;
    trackDurationSeconds = info.durationSeconds;
    sectionIndex = -1;
    sectionBarCount = 0;
    sectionBarsDone = 0;
    sectionFraction = 0.0;
    sectionTextCache = {};

    for (auto* view : { &overview, &detail })
    {
        view->setTiming (info.bpm, info.firstBeatSeconds, info.durationSeconds);
        view->setBarPhase (info.barPhaseBeats);
        view->setSections (std::make_shared<const std::vector<SectionMark>> (info.sections));
    }
    playButton.setEnabled (true);
    syncButton.setEnabled (info.bpm > 0.0);

    repaint();
}

void DeckView::setAnalysing (bool isAnalysing, float progress, const juce::String& message)
{
    analysing = isAnalysing;
    analyseProgress = progress;

    // No percentage until there is one to give: the analysis runs in one call and reports
    // no progress, so "ANALYSING 0%" sat there for the whole load and read as a hang.
    // Measured on a ten minute track: about 1.2 s of analysis, five samples of the deck,
    // every one of them at 0%.
    const auto busyText = progress > 0.0f
                              ? "ANALYSING  " + juce::String (juce::roundToInt (progress * 100.0f)) + "%"
                              : juce::String ("ANALYSING");

    stateLabel.setText (isAnalysing ? busyText : message, juce::dontSendNotification);
    stateLabel.setColour (juce::Label::textColourId, colour::textTertiary);

    playButton.setEnabled (! isAnalysing);
    syncButton.setEnabled (! isAnalysing && bpmLabel.getText() != "--");
    repaint();
}

void DeckView::setError (const juce::String& message)
{
    analysing = false;
    stateLabel.setText (message, juce::dontSendNotification);
    stateLabel.setColour (juce::Label::textColourId, colour::stateError);
    overview.setErrorMessage (message);
    detail.setErrorMessage (message);
    playButton.setEnabled (false);
    syncButton.setEnabled (false);
    repaint();
}

void DeckView::setPlayingState (bool isPlaying)
{
    playButton.setToggleState (isPlaying, juce::dontSendNotification);
    playButton.setButtonText (isPlaying ? "PAUSE" : "PLAY");
}

void DeckView::setRate (double rate)
{
    shownRate = rate > 0.0 ? rate : 1.0;
    refreshTempoReadout();

    bpmLabel.setColour (juce::Label::textColourId,
                        std::abs (shownRate - 1.0) > 0.0005 ? colour::accentSignal : colour::textSecondary);
}

void DeckView::setSyncEnabled (bool canSync)
{
    syncButton.setEnabled (canSync);
}

void DeckView::setSyncState (bool synced)
{
    syncButton.setToggleState (synced, juce::dontSendNotification);
}

void DeckView::refreshTempoReadout()
{
    if (trackBpm <= 0.0)
    {
        bpmLabel.setText ("--", juce::dontSendNotification);
        return;
    }

    // The played tempo, not the file's: two decks at 123 and 126 locked together
    // both read the same number, and a DJ can see the match without doing the
    // arithmetic. The percentage on the fader says how far it had to move.
    bpmLabel.setText (juce::String (trackBpm * shownRate, 1), juce::dontSendNotification);
}

void DeckView::setCueState (const std::array<double, Deck::numCuePoints>& cues,
                            const std::vector<juce::String>& cueSections)
{
    // A proof can ask for the whole sequence of cue arrays this deck was given, which is
    // how a pad that quietly loses its cue gets found: the log shows the call that drops
    // it rather than only the state at the end.
    if (juce::SystemStats::getEnvironmentVariable ("BLENDY_TRACE_CUES", {}) == "1")
    {
        juce::String line;

        for (size_t i = 0; i < cues.size(); ++i)
            line << (i > 0 ? ", " : "") << juce::String (cues[i], 3);

        std::printf ("{\"setCueState\": {\"deck\": \"%s\", \"cues\": [%s]}}\n",
                     name.toRawUTF8(), line.toRawUTF8());
        std::fflush (stdout);
    }

    lastCues = cues;
    updateCueButtons (cues, cueSections);
    detail.setCues (cues);
    overview.setCues (cues);

    // A cue that marks a section is drawn in that section's colour, so the waveform
    // reads as the track's own structure; a cue he set by hand stays the neutral
    // accent, because it belongs to no section.
    std::array<juce::Colour, Deck::numCuePoints> colours;
    colours.fill (colour::accentDim);

    for (size_t pad = 0; pad < cueSections.size() && pad < colours.size(); ++pad)
        if (cues[pad] >= 0.0 && cueSections[pad].isNotEmpty())
            colours[pad] = sectionColour (cueSections[pad]);

    detail.setCueColours (colours);
    overview.setCueColours (colours);
}

void DeckView::setMixOut (bool active, double seconds)
{
    detail.setMixOut (active, seconds);
    mixOutLabel.setColour (juce::Label::textColourId,
                           active ? colour::accentSignal : colour::textTertiary);
    // MIX IN is the head of the track, which is always there, so it is the mark
    // that says the deck is ready to be mixed out of.
    mixInLabel.setColour (juce::Label::textColourId,
                          deck != nullptr && deck->getPositionSeconds() > 0.0 ? colour::textSecondary
                                                                              : colour::textTertiary);
}

void DeckView::setFilterAmount (double amount)
{
    filterKnob.setValue (amount, juce::dontSendNotification);
    filterValue.setText (describeFilter (static_cast<float> (amount)), juce::dontSendNotification);
}

juce::String DeckView::cuePadState() const
{
    juce::String out;

    for (int pad = 0; pad < Deck::numCuePoints; ++pad)
    {
        const auto& button = cuePads[static_cast<size_t> (pad)];

        out << (pad > 0 ? ", " : "")
            << "{\"pad\": " << (pad + 1)
            << ", \"set\": " << (lastCues[static_cast<size_t> (pad)] >= 0.0 ? "true" : "false")
            << ", \"colour\": \"" << button.findColour (juce::TextButton::buttonColourId).toDisplayString (true)
            << "\", \"text\": \"" << button.getButtonText()
            << "\", \"on\": " << (button.getToggleState() ? "true" : "false") << "}";
    }

    return "[" + out + "]";
}

void DeckView::updateCueButtons (const std::array<double, Deck::numCuePoints>& cues,
                                 const std::vector<juce::String>& cueSections)
{
    for (int pad = 0; pad < Deck::numCuePoints; ++pad)
    {
        auto& button = cuePads[static_cast<size_t> (pad)];
        const bool isSet = cues[static_cast<size_t> (pad)] >= 0.0;
        const auto section = pad < static_cast<int> (cueSections.size())
                                 ? cueSections[static_cast<size_t> (pad)]
                                 : juce::String();
        // The bank keeps its own tint whether or not a pad is set, so the eight pads
        // read as one bank; a set pad is brighter rather than a different grey. A pad
        // that marks a section is tinted that section's colour and says its name, so
        // the pad and the band on the waveform are the same thing in two places.
        const auto tint = isSet && section.isNotEmpty()
                              ? sectionColour (section).withAlpha (0.85f)
                              : (isSet ? juce::Colour (0xff2f6f7f) : juce::Colour (0xff1b3a44));

        button.setColour (juce::TextButton::buttonColourId, tint);
        button.setColour (juce::TextButton::textColourOffId,
                          isSet ? colour::accentSignal : colour::textTertiary);
        button.setButtonText (isSet && section.isNotEmpty()
                                  ? juce::String (pad + 1) + " " + section.toUpperCase()
                                  : juce::String (pad + 1));
    }
}

void DeckView::setLoopState (bool active, int beats)
{
    currentLoopBeats = juce::jmax (1, beats);
    updateLoopButtons (active, currentLoopBeats);

    if (deck != nullptr)
        detail.setLoop (active, deck->getLoopStart(), deck->getLoopEnd());
}

void DeckView::updateLoopButtons (bool active, int beats)
{
    loopToggle.setToggleState (active, juce::dontSendNotification);
    static const int loopBeats[8] = { 1, 2, 4, 8, 16, 32, 64, 128 };

    // The chosen length stays lit whether or not the loop is running: the length is
    // a choice, and a choice that vanishes when the loop stops reads as nothing
    // selected at all.
    for (int i = 0; i < 8; ++i)
        loopPads[static_cast<size_t> (i)].setToggleState (beats == loopBeats[i],
                                                          juce::dontSendNotification);

    loop1.setToggleState (beats == 1, juce::dontSendNotification);
    loop2.setToggleState (beats == 2, juce::dontSendNotification);
    loop4.setToggleState (beats == 4, juce::dontSendNotification);
    loop8.setToggleState (beats == 8, juce::dontSendNotification);
}

void DeckView::applyGainDb (double db)
{
    channelFader.setValue (juce::jlimit (-60.0, 6.0, db), juce::sendNotificationSync);
}

void DeckView::applyEqDb (int band, double db)
{
    auto& slider = band == 0 ? eqLow : (band == 1 ? eqMid : eqHigh);
    slider.setValue (juce::jlimit (-12.0, 12.0, db), juce::sendNotificationSync);
}

void DeckView::applyPlayPause (bool playing)
{
    playButton.setToggleState (playing, juce::dontSendNotification);

    if (onPlayPause != nullptr)
        onPlayPause (playing);
}

void DeckView::applyCue (int pad)
{
    if (onCuePressed != nullptr)
        onCuePressed (juce::jlimit (0, Deck::numCuePoints - 1, pad), false);
}

void DeckView::applyTrimDb (double db)
{
    gainTrim.setValue (juce::jlimit (-12.0, 12.0, db), juce::sendNotificationSync);
}

void DeckView::applyTempoPercent (double percent)
{
    tempoFader.setValue (juce::jlimit (-25.0, 25.0, percent), juce::sendNotificationSync);
}

void DeckView::setGridShift (double shiftSeconds, double bpm)
{
    if (bpm <= 0.0)
    {
        gridLabel.setText ("GRID", juce::dontSendNotification);
        return;
    }

    const double beats = shiftSeconds / (60.0 / bpm);

    if (std::abs (beats) < 0.001)
        gridLabel.setText ("GRID", juce::dontSendNotification);
    else
        gridLabel.setText ((beats > 0.0 ? "+" : "") + juce::String (beats, 2) + " BT",
                           juce::dontSendNotification);

    gridLabel.setColour (juce::Label::textColourId,
                         std::abs (beats) < 0.001 ? colour::textTertiary : colour::accentSignal);
}

void DeckView::setBarPhaseNumber (int beats)
{
    const int phase = juce::jlimit (0, 3, beats);

    barPhaseButton.setButtonText (juce::String (phase + 1));
    overview.setBarPhase (phase);
    detail.setBarPhase (phase);
}

void DeckView::setGridFirstBeat (double seconds)
{
    if (deck == nullptr)
        return;

    const double bpm = deck->getBpm();
    const double duration = deck->getDurationSeconds();

    overview.setTiming (bpm, seconds, duration);
    detail.setTiming (bpm, seconds, duration);
}

void DeckView::applyJogTicks (int ticks)
{
    if (deck == nullptr || ticks == 0)
        return;

    // A wheel under a hand, in the two states that matter. Playing, a turn bends the
    // tempo and recovers when he lets go: that is beatmatching, and it has to work
    // whether or not the wheel reports a touch, because a controller whose touch
    // sensor covers the whole wheel would otherwise scratch on every bend. Stopped,
    // a turn moves the playhead: a scrub while the hand is on it, a nudge when it is
    // not.
    const double seconds = static_cast<double> (ticks) * secondsPerJogTick;

    if (deck->isPlaying())
    {
        applyBend (static_cast<double> (ticks) * jogBendPerTick);
    }
    else if (deck->isScrubbing())
    {
        deck->scrubBy (seconds);
    }
    else
    {
        deck->nudgeSeconds (seconds);
    }
}

void DeckView::applyJogTouch (bool touched)
{
    if (deck == nullptr)
        return;

    // The platter under a hand: the wheel scratches, and the deck holds where the hand
    // left it when the hand comes off.
    deck->setScrubbing (touched);
}

void DeckView::applyBeatLoop (int beats)
{
    if (onLoopSet != nullptr)
        onLoopSet (juce::jmax (1, beats));
}

void DeckView::applySync()
{
    if (onSync != nullptr)
        onSync();
}

void DeckView::applyLoopScale (double factor)
{
    if (onLoopSet != nullptr)
        onLoopSet (juce::jlimit (1, 128, juce::roundToInt (currentLoopBeats * factor)));
}

void DeckView::applyLoopIn()
{
    if (deck == nullptr)
        return;

    loopInSeconds = deck->getPositionSeconds();
    setMixOut (false, 0.0);
}

void DeckView::applyLoopOut()
{
    if (deck == nullptr)
        return;

    const double out = deck->getPositionSeconds();

    if (loopInSeconds < 0.0 || out <= loopInSeconds + 0.05)
    {
        // Without an in point there is no region to loop, so the press is spent
        // making one a quarter second back from where the deck stands.
        loopInSeconds = juce::jmax (0.0, out - 0.25);
    }

    deck->setLoop (true, loopInSeconds, out);
    setLoopState (true, 4);
}

void DeckView::applyPfl (bool on)
{
    pflButton.setToggleState (on, juce::dontSendNotification);

    if (onPflToggled != nullptr)
        onPflToggled (on);
}

void DeckView::applyLoopToggle()
{
    if (loopToggle.getToggleState())
    {
        if (onLoopOff != nullptr)
            onLoopOff();
    }
    else if (onLoopSet != nullptr)
    {
        onLoopSet (4);
    }
}

void DeckView::refreshFromDeck()
{
    if (analysing)
        stateLabel.setText (analyseProgress > 0.0f
                                ? "ANALYSING  " + juce::String (juce::roundToInt (analyseProgress * 100.0f)) + "%"
                                : juce::String ("ANALYSING"),
                            juce::dontSendNotification);

    if (deck != nullptr)
    {
        const double duration = deck->getDurationSeconds();
        jog.setPositionFraction (duration > 0.0
                                     ? static_cast<float> (deck->getPositionSeconds() / duration)
                                     : 0.0f);

        detail.setLoop (deck->isLoopActive(), deck->getLoopStart(), deck->getLoopEnd());

        const double rate = deck->getRate();
        jog.setTempo (deck->getBpm() * rate, (rate - 1.0) * 100.0);
    }

    refreshSectionMeter();

    detail.repaint();
    overview.repaint();
}

DeckView::SectionNow DeckView::currentSection() const
{
    SectionNow now;

    if (trackSections == nullptr || trackSections->empty() || trackBpm <= 0.0 || trackDurationSeconds <= 0.0)
        return now;

    const double position = deck != nullptr ? deck->getPositionSeconds() : 0.0;
    const double barSeconds = 4.0 * 60.0 / trackBpm;
    const double barsIn = (position - trackFirstDownbeat) / barSeconds;

    for (size_t i = 0; i < trackSections->size(); ++i)
    {
        const auto& section = (*trackSections)[i];
        const double from = static_cast<double> (section.startBar);
        const double to = from + juce::jmax (1, section.barCount);

        if (barsIn >= from && barsIn < to)
        {
            now.index = static_cast<int> (i);
            now.barCount = section.barCount;
            now.barsDone = juce::jlimit (0, section.barCount,
                                         static_cast<int> (std::floor (barsIn - from)));
            now.fraction = juce::jlimit (0.0, 1.0, (barsIn - from) / juce::jmax (1.0, static_cast<double> (section.barCount)));
            return now;
        }
    }

    // Before the first downbeat there is no section under the playhead, and a blank
    // meter on a loaded track reads as "no sections". The opening section is shown.
    if (barsIn < 0.0)
    {
        const auto& section = trackSections->front();
        now.index = 0;
        now.barCount = section.barCount;
        now.barsDone = 0;
        now.fraction = 0.0;
    }

    return now;
}

void DeckView::refreshSectionMeter()
{
    if (trackSections == nullptr || trackSections->empty() || trackBpm <= 0.0
        || trackDurationSeconds <= 0.0)
    {
        if (sectionTextCache.isNotEmpty())
        {
            sectionTextCache = {};
            sectionIndex = -1;
            repaint (sectionRowArea);
        }

        return;
    }

    const double position = deck != nullptr ? deck->getPositionSeconds() : 0.0;
    const double barSeconds = 4.0 * 60.0 / trackBpm;
    const double barsIn = (position - trackFirstDownbeat) / barSeconds;

    int found = -1;

    for (size_t i = 0; i < trackSections->size(); ++i)
    {
        const auto& section = (*trackSections)[i];
        const double from = static_cast<double> (section.startBar);
        const double to = from + juce::jmax (1, section.barCount);

        if (barsIn >= from && barsIn < to)
        {
            found = static_cast<int> (i);
            break;
        }
    }

    // Before the first downbeat there is no section under the playhead, and a blank
    // meter on a loaded track reads as "no sections". The track's opening section is
    // shown instead, so the deck says where the music is about to go.
    if (found < 0 && barsIn < 0.0 && ! trackSections->empty())
        found = 0;

    if (found < 0)
    {
        if (sectionIndex != -1 || sectionTextCache.isNotEmpty())
        {
            sectionTextCache = {};
            sectionIndex = -1;
            sectionBarCount = 0;
            sectionBarsDone = 0;
            sectionFraction = 0.0;
            repaint (sectionRowArea);
        }

        return;
    }

    const auto& section = (*trackSections)[static_cast<size_t> (found)];
    const double from = static_cast<double> (section.startBar);
    const double span = juce::jmax (1.0, static_cast<double> (section.barCount));
    const int barsDone = juce::jlimit (0, section.barCount,
                                       static_cast<int> (std::floor (barsIn - from)));
    const double fraction = juce::jlimit (0.0, 1.0, (barsIn - from) / span);

    const int remaining = section.barCount - barsDone;
    const auto text = section.name.toUpperCase() + "   "
                      + (remaining <= 1 ? juce::String ("NOW") : juce::String (remaining) + " BARS");

    if (sectionTextCache != text)
    {
        sectionTextCache = text;
        repaint (sectionRowArea);
    }

    if (found != sectionIndex || barsDone != sectionBarsDone || std::abs (fraction - sectionFraction) > 0.001)
    {
        sectionIndex = found;
        sectionBarCount = section.barCount;
        sectionBarsDone = barsDone;
        sectionFraction = fraction;
        repaint (sectionRowArea);
    }
}

juce::String DeckView::sectionMeterState() const
{
    // Everything that decides whether a meter can be drawn is reported, including when
    // it is empty: "no section" and "no sections in the track" are different faults and
    // the picture cannot tell them apart.
    const auto diagnostics = juce::String ("\"sections\": ")
                             + juce::String (static_cast<int> (trackSections != nullptr ? trackSections->size() : 0))
                             + ", \"bpm\": " + juce::String (trackBpm, 2)
                             + ", \"duration\": " + juce::String (trackDurationSeconds, 2)
                             + ", \"position\": " + juce::String (deck != nullptr ? deck->getPositionSeconds() : -1.0, 3)
                             + ", \"rowHeight\": " + juce::String (sectionRowArea.getHeight())
                             + ", \"rowWidth\": " + juce::String (sectionRowArea.getWidth());

    if (trackSections == nullptr || sectionIndex < 0 || sectionIndex >= static_cast<int> (trackSections->size()))
        return "{\"section\": \"\", \"bars\": 0, \"barsDone\": 0, \"fraction\": 0.0, " + diagnostics + "}";

    const auto& section = (*trackSections)[static_cast<size_t> (sectionIndex)];

    return juce::String ("{\"section\": \"") + section.name
           + "\", \"colour\": \"" + sectionColour (section.name).toDisplayString (true)
           + "\", \"bars\": " + juce::String (sectionBarCount)
           + ", \"barsDone\": " + juce::String (sectionBarsDone)
           + ", \"fraction\": " + juce::String (sectionFraction, 3)
           + ", \"text\": \"" + sectionTextCache + "\", " + diagnostics + "}";
}

void DeckView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (colour::surfacePanel);
    g.fillRoundedRectangle (bounds, metrics::radiusMedium);

    g.setColour (colour::lineHighlight);
    g.fillRect (bounds.withHeight (2.0f));

    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.reduced (0.5f), metrics::radiusMedium, 1.0f);

    g.setColour (colour::textTertiary);
    g.setFont (type::label());
    g.drawText (name, getLocalBounds().reduced (metrics::space3).removeFromTop (metrics::deckHeader)
                          .removeFromLeft (48),
                juce::Justification::centredLeft, false);

    // The section the playhead is in, in that section's colour, drawn here rather than
    // carried by a Label: it is one line of text and a bar, and it has to be on screen.
    const auto meter = currentSection();

    if (meter.index >= 0 && trackSections != nullptr
        && meter.index < static_cast<int> (trackSections->size()) && ! sectionRowArea.isEmpty())
    {
        const auto& section = (*trackSections)[static_cast<size_t> (meter.index)];
        const int remaining = juce::jmax (1, section.barCount - meter.barsDone);

        g.setColour (sectionColour (section.name));
        g.setFont (type::label());
        g.drawText (section.name.toUpperCase() + "   "
                        + (remaining <= 1 ? juce::String ("NOW") : juce::String (remaining) + " BARS"),
                    sectionRowArea, juce::Justification::centredLeft, true);
    }

    // The section meter: one bar per section, filled to where the playhead is, in the
    // section's own colour. No animation: it is redrawn from the beat clock.
    if (sectionMeterArea.getWidth() > 4 && trackSections != nullptr && sectionIndex >= 0
        && sectionIndex < static_cast<int> (trackSections->size()))
    {
        const auto colourOfSection = sectionColour ((*trackSections)[static_cast<size_t> (sectionIndex)].name);
        const auto area = sectionMeterArea.toFloat();
        const int bars = juce::jmax (1, sectionBarCount);

        g.setColour (colour::surfaceWell);
        g.fillRect (area);

        const float segment = area.getWidth() / static_cast<float> (bars);

        for (int bar = 0; bar < bars; ++bar)
        {
            const float filled = bar < sectionBarsDone
                                     ? 1.0f
                                     : (bar == sectionBarsDone
                                            ? static_cast<float> (sectionFraction * bars - sectionBarsDone)
                                            : 0.0f);

            if (filled <= 0.0f)
                continue;

            g.setColour (colourOfSection.withAlpha (0.85f));
            g.fillRect (juce::Rectangle<float> (area.getX() + bar * segment, area.getY(),
                                                segment * filled - 1.0f, area.getHeight()));
        }
    }

    if (dragHighlight)
    {
        g.setColour (colour::surfaceOverlay);
        g.fillRoundedRectangle (bounds, metrics::radiusMedium);
        g.setColour (colour::accentSignal);
        g.drawRoundedRectangle (bounds.reduced (3.0f), metrics::radiusMedium, 2.0f);
        g.setFont (type::label());
        g.drawText ("DROP TO LOAD", getLocalBounds(), juce::Justification::centred, false);
    }
}

void DeckView::resized()
{
    auto bounds = getLocalBounds().reduced (metrics::space3);

    // Two sizes: the roomy one, and a compact one for when the library has taken
    // its half of the window. Every block shrinks together so nothing is clipped.
    const bool compact = getHeight() < 470;
    // The type went up a step, so the rows that hold it did too: a seventeen pixel
    // title in a thirty pixel header is a title with its descenders cut off.
    const int headerHeight = compact ? 34 : metrics::deckHeader;
    const int stateHeight = compact ? 12 : 14;
    const int overviewHeight = compact ? 18 : 26;
    const int transportHeight = compact ? 42 : 64;
    const int loopHeight = compact ? 22 : 32;
    const int cueHeight = compact ? 32 : 44;
    const int eqHeight = compact ? 56 : 88;
    const int transportButton = compact ? 30 : 48;
    const int knobSize = compact ? 30 : 44;

    auto header = bounds.removeFromTop (headerHeight);
    header.removeFromLeft (52);
    auto meta = header.removeFromRight (120);
    bpmLabel.setBounds (meta.removeFromTop (28));
    keyLabel.setBounds (meta);

    titleLabel.setBounds (header);
    stateLabel.setBounds (bounds.removeFromTop (stateHeight));

    // The section meter sits directly under the deck's state line: the section name and
    // its bar count, then a thin bar that fills as the bars go by. Absent, not empty,
    // when the track has no sections.
    sectionRowArea = bounds.removeFromTop (stateHeight);
    sectionMeterArea = compact ? juce::Rectangle<int>() : sectionRowArea.removeFromBottom (3);
    sectionRowArea.removeFromBottom (compact ? 0 : 2);
    bounds.removeFromTop (metrics::space1);

    // The whole-track band across the top of the deck, the way the reference lays it
    // out: section names and bar counts read before any of the controls.
    overview.setBounds (bounds.removeFromTop (overviewHeight));
    bounds.removeFromTop (metrics::space2);

    auto mainRow = bounds.removeFromTop (juce::jmax (compact ? 72 : 110,
                                                     bounds.getHeight() - transportHeight - loopHeight
                                                     - cueHeight - eqHeight - metrics::space3 * 3));

    // The waveform runs across the deck instead of down a column. A wide short
    // waveform at the same height on both decks, on each deck's inner edge, is as
    // close together as the mixer between them allows; the tall column it replaces
    // was 150 px wide and read as a slab of colour rather than a track.
    //
    // The jog takes the outer edge, where his hand already is: deck A's jog on the
    // left of deck A, deck B's on the right of deck B. So the deck mirrors itself
    // around the mixer.
    const bool mirrored = (index == 1);
    const int tempoWidth = juce::jmin (46, mainRow.getWidth() / 5);
    const int jogSize = juce::jlimit (60, mainRow.getHeight(),
                                      (mainRow.getWidth() - tempoWidth - metrics::space3 * 3) / 2);

    auto takeEdge = [&mainRow, mirrored] (int width)
    {
        return mirrored ? mainRow.removeFromRight (width) : mainRow.removeFromLeft (width);
    };

    auto jogArea = takeEdge (jogSize);
    jog.setBounds (jogArea.withSizeKeepingCentre (jogArea.getWidth(), jogArea.getHeight()).reduced (2));

    if (mirrored) mainRow.removeFromRight (metrics::space3);
    else mainRow.removeFromLeft (metrics::space3);

    // The pitch fader stands beside the jog, where a hand reaches for it.
    {
        auto tempoArea = takeEdge (tempoWidth);
        tempoReadout.setBounds (tempoArea.removeFromBottom (16));
        tempoFader.setBounds (tempoArea.withSizeKeepingCentre (tempoArea.getWidth(), tempoArea.getHeight()));
    }

    if (mirrored) mainRow.removeFromRight (metrics::space3);
    else mainRow.removeFromLeft (metrics::space3);

    // The mix markers are named under the waveform, the way the reference prints
    // MIX IN and MIX OUT beneath its waveform.
    {
        auto mixRow = mainRow.removeFromBottom (14);
        mixInLabel.setBounds (mixRow.removeFromLeft (mixRow.getWidth() / 2));
        mixOutLabel.setBounds (mixRow);
    }

    detail.setBounds (mainRow.reduced (0, 2));

    bounds.removeFromTop (metrics::space3);
    auto transportRow = bounds.removeFromTop (transportHeight);
    const int buttonWidth = juce::jmin (96, (transportRow.getWidth() - metrics::space3 * 4) / 5);

    for (auto* button : { &loadButton, &ejectButton, &playButton, &syncButton, &pflButton })
    {
        button->setBounds (transportRow.removeFromLeft (buttonWidth)
                               .withSizeKeepingCentre (buttonWidth, transportButton));
        transportRow.removeFromLeft (metrics::space3);
    }

    bounds.removeFromTop (metrics::space2);
    auto loopRow = bounds.removeFromTop (loopHeight);
    loopLabel.setBounds (loopRow.removeFromLeft (36));
    const int loopButtonWidth = 30;
    for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
    {
        button->setBounds (loopRow.removeFromLeft (loopButtonWidth));
        loopRow.removeFromLeft (metrics::space1);
    }
    loopToggle.setBounds (loopRow.removeFromLeft (56));

    // The grid buttons sit at the far end of the loop row, where a hand can reach
    // them without covering the pads.
    {
        auto gridArea = loopRow.removeFromRight (juce::jmin (120, loopRow.getWidth()));
        gridLabel.setBounds (gridArea.removeFromLeft (38));
        gridBack.setBounds (gridArea.removeFromLeft (24).reduced (0, 2));
        gridArea.removeFromLeft (metrics::space1);
        gridForward.setBounds (gridArea.removeFromLeft (24).reduced (0, 2));
        gridArea.removeFromLeft (metrics::space1);
        barPhaseButton.setBounds (gridArea.removeFromLeft (24).reduced (0, 2));
    }

    bounds.removeFromTop (metrics::space2);

    // Sixteen pads in two banks: the hot cues on top, the eight loop lengths under
    // them, which is the pair of note ranges the REV1 sends from its pad section.
    auto padArea = bounds.removeFromTop (cueHeight);
    cueLabel.setBounds (padArea.removeFromLeft (36));

    const int padColumns = 8;
    const int padRows = 2;
    const int padWidth = (padArea.getWidth() - metrics::space1 * (padColumns - 1)) / padColumns;
    const int padHeight = (padArea.getHeight() - metrics::space1 * (padRows - 1)) / juce::jmax (1, padRows);

    for (int row = 0; row < padRows; ++row)
    {
        auto line = padArea.removeFromTop (padHeight);
        padArea.removeFromTop (metrics::space1);

        for (int column = 0; column < padColumns; ++column)
        {
            auto cell = line.removeFromLeft (padWidth);
            line.removeFromLeft (metrics::space1);

            if (row == 0)
                cuePads[static_cast<size_t> (column)].setBounds (cell);
            else
                loopPads[static_cast<size_t> (column)].setBounds (cell);
        }
    }

    bounds.removeFromTop (metrics::space3);
    auto eqRow = bounds.removeFromTop (eqHeight);
    auto meterArea = eqRow.removeFromRight (10);
    eqRow.removeFromRight (metrics::space2);
    auto faderArea = eqRow.removeFromRight (56);

    meter.setBounds (meterArea.reduced (0, 8));

    // The row is the last block on the deck, so at the smallest window it gets whatever
    // height is left rather than the height it asked for. Sizing the knob from the cell
    // it actually got is what stops the label, the knob and the value being drawn on top
    // of each other: at 1180x800 the label sat across the knob and the pointer ran
    // through the word.
    const int labelHeight = juce::jlimit (9, 12, eqRow.getHeight() / 5);
    const int valueHeight = juce::jlimit (10, 14, eqRow.getHeight() / 4);
    const int knobRoom = juce::jmax (16, eqRow.getHeight() - labelHeight - valueHeight - 2);
    const int knobHere = juce::jmin (knobSize, knobRoom);

    const int cellWidth = eqRow.getWidth() / 6;
    auto placeKnob = [&eqRow, cellWidth, knobHere, labelHeight, valueHeight]
                     (juce::Slider& slider, juce::Label& label, juce::Label& value)
    {
        auto cell = eqRow.removeFromLeft (cellWidth);
        label.setBounds (cell.removeFromTop (labelHeight));
        value.setBounds (cell.removeFromBottom (valueHeight));
        slider.setBounds (cell.withSizeKeepingCentre (knobHere, knobHere));
    };

    {
        auto cell = eqRow.removeFromLeft (cellWidth);
        gainLabel.setBounds (cell.removeFromTop (labelHeight));
        gainValue.setBounds (cell.removeFromBottom (valueHeight));
        gainTrim.setBounds (cell.withSizeKeepingCentre (knobHere, knobHere));
    }

    placeKnob (eqLow, eqLowLabel, eqLowValue);
    placeKnob (eqMid, eqMidLabel, eqMidValue);
    placeKnob (eqHigh, eqHighLabel, eqHighValue);

    placeKnob (filterKnob, filterLabel, filterValue);
    placeKnob (fxKnob, fxLabel, fxValue);

    levelLabel.setBounds (faderArea.removeFromTop (labelHeight));
    levelValue.setBounds (faderArea.removeFromBottom (valueHeight));
    channelFader.setBounds (faderArea);
}

bool DeckView::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& file : files)
        if (file.endsWithIgnoreCase (".wav") || file.endsWithIgnoreCase (".mp3")
            || file.endsWithIgnoreCase (".flac") || file.endsWithIgnoreCase (".aiff")
            || file.endsWithIgnoreCase (".aif") || file.endsWithIgnoreCase (".ogg")
            || file.endsWithIgnoreCase (".m4a"))
            return true;

    return false;
}

void DeckView::fileDragEnter (const juce::StringArray&, int, int)
{
    dragHighlight = true;
    repaint();
}

void DeckView::fileDragExit (const juce::StringArray&)
{
    dragHighlight = false;
    repaint();
}

namespace
{
/** "library:12" carries a library row's index between the panel and a deck. */
int libraryIndexFromDescription (const juce::var& description)
{
    const auto text = description.toString();

    if (! text.startsWith ("library:"))
        return -1;

    return text.fromFirstOccurrenceOf ("library:", false, false).getIntValue();
}
} // namespace

bool DeckView::isInterestedInDragSource (const SourceDetails& details)
{
    return libraryIndexFromDescription (details.description) >= 0;
}

void DeckView::itemDragEnter (const SourceDetails&)
{
    dragHighlight = true;
    repaint();
}

void DeckView::itemDragExit (const SourceDetails&)
{
    dragHighlight = false;
    repaint();
}

void DeckView::itemDropped (const SourceDetails& details)
{
    dragHighlight = false;
    repaint();

    const int index = libraryIndexFromDescription (details.description);

    if (index >= 0 && onLibraryDropped != nullptr)
        onLibraryDropped (index);
}

void DeckView::filesDropped (const juce::StringArray& files, int, int)
{
    dragHighlight = false;
    repaint();

    if (files.isEmpty() || onFileDropped == nullptr)
        return;

    onFileDropped (juce::File (files[0]));
}

} // namespace blendy
