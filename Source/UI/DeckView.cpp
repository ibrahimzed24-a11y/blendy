#include "UI/DeckView.h"

#include <cstdio>
#include <initializer_list>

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

    // The waveform and the labels that read it live in their own strip across the top
    // of the window. The strip is handed these components, so there is still one
    // waveform, one set of labels and one place where their values are set; only the
    // position belongs to the strip.
    waveformStrip = std::make_unique<WaveformStrip> (name);
    titleLabel.setName ("title");
    bpmLabel.setName ("tempo");
    keyLabel.setName ("key");
    stateLabel.setName ("state");
    mixInLabel.setName ("mixIn");
    mixOutLabel.setName ("mixOut");
    overview.setName ("overview");
    detail.setName ("detail");

    // The lane keeps its playhead a third in from the left and the track scrolls under
    // it, the way his reference does. Both decks use the same fraction, so the two
    // playheads sit on the same column and a bar on one lane is a bar on the other. The
    // detail window keeps the middle: it is a zoom on one track, not a comparison.
    overview.setPlayheadFraction (0.34);

    // Typed explicitly: a braced list of pointers of different classes does not deduce on
    // MSVC, and the strip takes them all as plain components anyway.
    // The title stays on the card: the lane carries no text now, and the one thing that
    // had to survive the header going away is which track is loaded.
    const std::initializer_list<juce::Component*> adopted
    {
        &bpmLabel, &keyLabel, &stateLabel,
        &mixInLabel, &mixOutLabel, &overview, &detail
    };

    for (auto* component : adopted)
        waveformStrip->adopt (component);

    addAndMakeVisible (titleLabel);


    for (auto* label : { &mixInLabel, &mixOutLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textTertiary);
        label->setJustificationType (juce::Justification::centredLeft);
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
    pflButton.setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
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
    // A dark chip with a cyan glyph at rest, filled cyan only while the deck is playing.
    playButton.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
    playButton.setColour (juce::TextButton::buttonOnColourId, colour::accentSignal);
    playButton.setColour (juce::TextButton::textColourOffId, colour::accentSignal);
    playButton.setColour (juce::TextButton::textColourOnId, colour::textInverse);
    playButton.getProperties().set ("loud", true);

    // SYNC is the other transport control the reference fills when it is on.
    syncButton.setColour (juce::TextButton::buttonOnColourId, colour::accentSignal);
    syncButton.setColour (juce::TextButton::textColourOnId, colour::textInverse);

    // Group captions carry the family letter, the way the reference labels its groups:
    // "A · TIME", "A · CUES". Small, upper case, wide, in the muted ink.
    loopLabel.setText (juce::String (index == 0 ? "A" : "B") + " \xc2\xb7 TIME", juce::dontSendNotification);
    cueLabel.setText (juce::String (index == 0 ? "A" : "B") + " \xc2\xb7 CUES", juce::dontSendNotification);

    loopPadsLabel.setText ("LOOP", juce::dontSendNotification);

    for (auto* label : { &loopLabel, &cueLabel, &loopPadsLabel })
    {
        label->setFont (type::label());
        label->setColour (juce::Label::textColourId, colour::textSecondary);
        label->setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (*label);
    }

    // The four length pads, which are the same four pads in either unit: beats, or bars.
    // One row rather than two, so every length is on the faceplate at every window size,
    // and the unit is a single control beside them that says which it is.
    int padIndex = 0;
    for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
    {
        const int thisPad = padIndex;
        button->setClickingTogglesState (true);
        button->setRadioGroupId (8100 + index);
        button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        button->setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
        button->onClick = [this, thisPad] { chooseLength (thisPad); };
        addAndMakeVisible (*button);
        ++padIndex;
    }

    // BEAT or BARS, saying which unit the four pads are in. It is a small control with its
    // own word on it, so the row never has to be read twice.
    lengthUnit.setClickingTogglesState (false);
    lengthUnit.setColour (juce::TextButton::buttonColourId, colour::surfacePanel);
    lengthUnit.setColour (juce::TextButton::textColourOffId, colour::textSecondary);
    lengthUnit.onClick = [this]
    {
        lengthInBars = ! lengthInBars;

        // The chosen length is kept when the other unit has it, and set to the first one
        // when it does not: a row that shows nothing lit reads as a broken control.
        if (! lengthFitsUnit())
            currentLoopBeats = lengthInBars ? 16 : 4;

        applyLengthLabels();
        updateLoopButtons (loopToggle.getToggleState(), currentLoopBeats);

        if (loopToggle.getToggleState() && onLoopSet != nullptr)
            onLoopSet (currentLoopBeats);
    };
    addAndMakeVisible (lengthUnit);
    applyLengthLabels();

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

    // The grid row is a stepper: a minus pill, where the playhead is in bars and beats,
    // a plus pill. The shift readout stays on the grid label beside it.
    gridValue.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                      11.0f, juce::Font::plain)));
    gridValue.setColour (juce::Label::textColourId, colour::textPrimary);
    gridValue.setJustificationType (juce::Justification::centred);
    gridValue.setText ("BAR 1 \xc2\xb7 BEAT 1", juce::dontSendNotification);
    addAndMakeVisible (gridValue);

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
        button.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        button.setColour (juce::TextButton::textColourOffId, colour::textTertiary);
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
        button.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        button.setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
        button.setColour (juce::TextButton::textColourOffId, colour::textTertiary);
        button.setColour (juce::TextButton::textColourOnId, colour::textPrimary);
        button.onClick = [this, i]
        {
            if (onLoopSet != nullptr)
                onLoopSet (loopBeats[i]);
        };
        addAndMakeVisible (button);
    }

    // The performance row: the looper's four buttons and the beat jump pair. A loop made
    // by hand and a jump by the length the pads are on, both read from the grid.
    {
        struct PerformButton { juce::TextButton* button; const char* tip; };

        const PerformButton perform[]
        {
            { &loopInButton,  "Start the loop on this beat" },
            { &loopOutButton, "End the loop on this beat and play it" },
            { &loopHalf,      "Halve the loop, still on the beat" },
            { &loopDouble,    "Double the loop, still on the beat" },
            { &jumpBack,      "Jump back by the length the pads are on" },
            { &jumpForward,   "Jump forward by the length the pads are on" }
        };

        for (const auto& entry : perform)
        {
            entry.button->setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
            entry.button->setColour (juce::TextButton::buttonOnColourId, colour::surfaceRaised);
            entry.button->setColour (juce::TextButton::textColourOffId, colour::textSecondary);
            entry.button->setTooltip (entry.tip);
            addAndMakeVisible (*entry.button);
        }

        // The two glyph labels go through fromUTF8: a narrow literal widens each byte as
        // Latin-1, and the half and the times sign then read as two characters ("A a half").
        loopHalf.setButtonText (juce::String::fromUTF8 ("\xc2\xbd"));
        loopDouble.setButtonText (juce::String::fromUTF8 ("\xc3\x97") + "2");

        loopInButton.onClick = [this] { if (onLoopIn != nullptr) onLoopIn(); };
        loopOutButton.onClick = [this] { if (onLoopOut != nullptr) onLoopOut(); };
        loopHalf.onClick = [this] { if (onLoopScale != nullptr) onLoopScale (0.5); };
        loopDouble.onClick = [this] { if (onLoopScale != nullptr) onLoopScale (2.0); };
        jumpBack.onClick = [this] { if (onBeatJump != nullptr) onBeatJump (-1); };
        jumpForward.onClick = [this] { if (onBeatJump != nullptr) onBeatJump (1); };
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

    // The lane draws the structure the analyser found, at the positions it found them.
    if (waveformStrip != nullptr)
    {
        const double barSeconds = info.bpm > 0.0 ? 4.0 * 60.0 / info.bpm : 0.0;
        const double firstBar = info.bpm > 0.0
                                    ? info.firstBeatSeconds + info.barPhaseBeats * 60.0 / info.bpm
                                    : 0.0;
        waveformStrip->setSections (trackSections, firstBar, barSeconds, info.durationSeconds);
    }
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
    // The strip header used to print the tempo as well as the platter hub. Printed once,
    // where a DJ looks for it: the hub.
    bpmLabel.setText ({}, juce::dontSendNotification);

    // Pitch is shown once, small, and only when it is not zero: a 0.0% under every fader
    // is a number nobody reads.
    tempoReadout.setText (juce::String ((shownRate - 1.0) * 100.0, 1) + "%",
                          juce::dontSendNotification);
    tempoReadout.setVisible (std::abs (shownRate - 1.0) > 0.0005);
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
        // A pad is a dark chip with light text whether or not it is set; a set pad says
        // so with a 2 px accent underline and a brighter number. The section tints and
        // the violet bank are gone: colour is spent on almost nothing.
        juce::ignoreUnused (section);

        button.setColour (juce::TextButton::buttonColourId, colour::surfaceRaised);
        button.setColour (juce::TextButton::textColourOffId,
                          isSet ? colour::textPrimary : colour::textTertiary);
        button.setToggleState (isSet, juce::dontSendNotification);
        // The pad is a number. A section name in a pad collided with the number and
        // repeated what the lane already says.
        button.setButtonText (juce::String (pad + 1));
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

    const int* padValues = lengthInBars ? barPadBeats() : beatPadBeats();
    int pad = 0;
    for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
        button->setToggleState (beats == padValues[pad++], juce::dontSendNotification);

    // The jump pair says what it will do. A button that says only "jump" makes the
    // performer hold the length in his head as well as the mix. It says the length in the
    // unit the pads are in, and the tooltip carries the beat count as well so the two can
    // be checked against each other.
    const bool inBars = lengthInBars && beats % 4 == 0;
    const auto length = juce::String (inBars ? beats / 4 : beats);
    const auto said = length
                    + (inBars ? juce::String (" bars (") + juce::String (beats) + " beats)"
                              : juce::String (beats == 1 ? " beat" : " beats"));
    jumpBack.setButtonText (juce::String::fromUTF8 ("\xc2\xab") + length);
    jumpForward.setButtonText (length + juce::String::fromUTF8 ("\xc2\xbb"));
    jumpBack.setTooltip ("Jump back " + said + ", on the grid");
    jumpForward.setTooltip ("Jump forward " + said + ", on the grid");
}

const int* DeckView::beatPadBeats()
{
    static const int values[4] = { 1, 2, 4, 8 };
    return values;
}

const int* DeckView::barPadBeats()
{
    // Four, eight, sixteen and thirty-two bars, in beats. Four bars is the smallest whole
    // bar a performer counts, and thirty-two is the longest jump asked for.
    static const int values[4] = { 16, 32, 64, 128 };
    return values;
}

bool DeckView::lengthFitsUnit() const
{
    const int* values = lengthInBars ? barPadBeats() : beatPadBeats();

    for (int i = 0; i < 4; ++i)
        if (values[i] == currentLoopBeats)
            return true;

    return false;
}

void DeckView::chooseLength (int index)
{
    const int beats = (lengthInBars ? barPadBeats() : beatPadBeats())[juce::jlimit (0, 3, index)];
    currentLoopBeats = beats;
    updateLoopButtons (loopToggle.getToggleState(), currentLoopBeats);

    // A length chosen while a loop is running moves that loop. Chosen while nothing is
    // running it only selects, and LOOP starts it: otherwise this press would light the
    // LOOP button, and the next press would release the loop he was trying to start.
    if (loopToggle.getToggleState() && onLoopSet != nullptr)
        onLoopSet (beats);
}

void DeckView::applyLengthLabels()
{
    static const char* beatNames[4] = { "1", "2", "4", "8" };
    static const char* barNames[4] = { "4", "8", "16", "32" };

    int index = 0;
    for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
    {
        button->setButtonText (lengthInBars ? barNames[index] : beatNames[index]);
        button->setTooltip (lengthInBars ? juce::String (barNames[index]) + " bars"
                                         : juce::String (beatNames[index]) + " beats");
        ++index;
    }

    lengthUnit.setButtonText (lengthInBars ? "BARS" : "BEAT");
    lengthUnit.setTooltip (lengthInBars ? "The lengths are in bars; press for beats"
                                        : "The lengths are in beats; press for bars");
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
    // The same path the button takes, so a controller press and a mouse press make the
    // same loop: the grid decides where the loop starts, not whichever arrives first.
    if (onLoopIn != nullptr)
        onLoopIn();
}

void DeckView::applyLoopOut()
{
    if (onLoopOut != nullptr)
        onLoopOut();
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
    // Where the playhead is, counted the way a DJ counts: bar and beat from the first
    // downbeat the grid was set on.
    if (deck != nullptr && trackBpm > 0.0)
    {
        const double beatSeconds = 60.0 / trackBpm;
        const double beatsIn = (deck->getPositionSeconds() - deck->getFirstBeatSeconds()) / beatSeconds;
        const int bar = static_cast<int> (std::floor (beatsIn / 4.0)) + 1;
        const int beat = (static_cast<int> (std::floor (beatsIn)) % 4 + 4) % 4 + 1;

        gridValue.setText ("BAR " + juce::String (juce::jmax (1, bar)) + " \xc2\xb7 BEAT "
                               + juce::String (beat),
                           juce::dontSendNotification);
    }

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

double DeckView::trackPositionSeconds() const
{
    if (deck == nullptr)
        return -1.0;

    // Seconds into the track, not a fraction of it: the band's blocks are placed by the
    // analyser's duration, and the deck's own duration is a different number.
    return deck->getPositionSeconds();
}

void DeckView::refreshSectionMeter()
{
    // The strip across the top draws the meter; this decides what it says. Both the
    // meter and the pads read the same section list, so the two can never disagree.
    const auto now = currentSection();

    if (now.index < 0 || trackSections == nullptr || waveformStrip == nullptr
        || now.index >= static_cast<int> (trackSections->size()))
    {
        if (waveformStrip != nullptr)
            waveformStrip->setSection ({}, colour::textTertiary, 0, 0, 0.0, trackPositionSeconds());

        sectionIndex = -1;
        return;
    }

    const auto& section = (*trackSections)[static_cast<size_t> (now.index)];
    const int remaining = juce::jmax (1, section.barCount - now.barsDone);
    const auto text = section.name.toUpperCase() + "   "
                      + (remaining <= 1 ? juce::String ("NOW") : juce::String (remaining) + " BARS");

    waveformStrip->setSection (text, sectionColour (section.name), section.barCount,
                               now.barsDone, now.fraction, trackPositionSeconds());

    sectionIndex = now.index;
    sectionBarCount = now.barCount;
    sectionBarsDone = now.barsDone;
    sectionFraction = now.fraction;
    sectionTextCache = text;
}

juce::String DeckView::gridReadoutState() const
{
    const auto text = gridValue.getText();
    const auto needed = gridValue.getFont().getStringWidthFloat (text);
    const auto width = gridValue.getWidth();
    const auto deck = juce::String (index == 0 ? "A" : "B");

    if (needed > static_cast<float> (width))
        return "FAIL layout readout deck " + deck + ": " + juce::String (width)
               + " px wide, its words need " + juce::String (needed, 1) + " (" + text + ")";

    return "readout deck " + deck + ": " + juce::String (width) + " px wide, its words need "
           + juce::String (needed, 1) + " (" + text + ")";
}

juce::String DeckView::sectionMeterState() const
{
    const auto sections = trackSections != nullptr ? static_cast<int> (trackSections->size()) : 0;

    juce::String json = "{\"section\": \"\", \"bars\": 0, \"barsDone\": 0, \"fraction\": 0.0";

    // The strip owns the meter now, so its state is the meter's state; the fields the
    // strip cannot know (how many sections the track has, the tempo, where the playhead
    // is) are added here rather than duplicated there.
    if (waveformStrip != nullptr)
    {
        const auto strip = waveformStrip->sectionMeterState();

        if (strip.isNotEmpty() && strip.endsWithChar ('}'))
            json = strip.dropLastCharacters (1);
    }

    return json + ", \"sections\": " + juce::String (sections)
           + ", \"bpm\": " + juce::String (trackBpm, 2)
           + ", \"duration\": " + juce::String (trackDurationSeconds, 2)
           + ", \"position\": " + juce::String (deck != nullptr ? deck->getPositionSeconds() : -1.0, 3)
           + "}";
}

void DeckView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    if (getWidth() > 4 && getHeight() > 4)
        tokens::surfaces::panel (g, getLocalBounds(), metrics::radiusPanel);

    if (dragHighlight)
    {
        g.setColour (colour::surfaceOverlay);
        g.fillRoundedRectangle (bounds, metrics::radiusPanel);
        g.setColour (colour::accentSignal);
        g.drawRoundedRectangle (bounds.reduced (3.0f), metrics::radiusPanel, 2.0f);
        g.setFont (type::label());
        g.drawText ("DROP TO LOAD", getLocalBounds(), juce::Justification::centred, false);
    }
}

void DeckView::resized()
{
    auto bounds = getLocalBounds().reduced (metrics::space4, metrics::space3);

    // The waveform has its own strip above this card, so the card is only controls: the
    // transport and the loop above the pads, the pads in the middle, the EQ across the
    // bottom, and the jog and pitch fader on the outer edge where his hand already is.
    const bool mirrored = (index == 1);

    auto takeEdge = [&bounds, mirrored] (int width)
    {
        return mirrored ? bounds.removeFromRight (width) : bounds.removeFromLeft (width);
    };

    // The platter takes the outer edge of the whole card at full height, the way a
    // controller lays it out. It used to be sized from the pads block, which left it at
    // fifty pixels: a knob, not a jog, and scratching is v1. A hand needs the room.
    {
        const int platter = juce::jlimit (72, 148,
                                          juce::jmin (bounds.getHeight(), bounds.getWidth() / 3));
        jog.setBounds (takeEdge (platter).reduced (2));
        takeEdge (metrics::space2);

        const int tempoWidth = juce::jlimit (38, 56, bounds.getWidth() / 10);
        auto tempoArea = takeEdge (tempoWidth);
        tempoReadout.setBounds (tempoArea.removeFromBottom (16));
        tempoFader.setBounds (tempoArea.reduced (0, 2));

        takeEdge (metrics::space2);
    }

    // The transport row was generous and the EQ row was starved. The height moves from
    // the buttons, which only need to be hit, to the knobs, which need to be read.
    // The gaps inside the card are 4 rather than 8: the space between two rows is worth
    // less than the height of a knob or a library row.
    const int rowGap = metrics::space1;
    // The track's name lives on the card now that the lane carries no text at all.
    {
        auto titleRow = bounds.removeFromTop (18);

        // The header carries the grid cluster and the jump pair. The transport row and the
        // loop row below are both full at the smallest window, and a control that has to be
        // reachable cannot be the one that gives way: the header has the room.
        const int jumpWidth = juce::jlimit (22, 28, titleRow.getWidth() / 14);
        jumpForward.setBounds (titleRow.removeFromRight (jumpWidth).reduced (0, 1));
        titleRow.removeFromRight (metrics::space1);
        jumpBack.setBounds (titleRow.removeFromRight (jumpWidth).reduced (0, 1));
        titleRow.removeFromRight (metrics::space2);

        const int nudgeWidth = juce::jlimit (18, 24, titleRow.getWidth() / 18);
        barPhaseButton.setBounds (titleRow.removeFromRight (nudgeWidth).reduced (0, 1));
        titleRow.removeFromRight (metrics::space1);
        gridForward.setBounds (titleRow.removeFromRight (nudgeWidth).reduced (0, 1));
        titleRow.removeFromRight (metrics::space1);

        const int valueRoom = juce::jmin (112, juce::jmax (72, titleRow.getWidth() - 150));
        gridValue.setBounds (titleRow.removeFromRight (valueRoom));
        gridValue.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                          valueRoom < 100 ? 9.0f : 11.0f,
                                                          juce::Font::plain)));
        titleRow.removeFromRight (metrics::space1);
        gridBack.setBounds (titleRow.removeFromRight (nudgeWidth).reduced (0, 1));
        titleRow.removeFromRight (metrics::space1);

        const bool gridWordFits = titleRow.getWidth() > 130;
        gridLabel.setVisible (gridWordFits);

        if (gridWordFits)
            gridLabel.setBounds (titleRow.removeFromRight (34));

        titleRow.removeFromRight (metrics::space2);
        titleLabel.setBounds (titleRow);
        bounds.removeFromTop (2);
    }

    const int transportHeight = juce::jlimit (24, 34, bounds.getHeight() / 8);
    const int loopHeight = juce::jlimit (18, 26, bounds.getHeight() / 10);
    const int eqHeight = juce::jlimit (60, 88, (bounds.getHeight() * 21) / 50);

    auto transportRow = bounds.removeFromTop (transportHeight);
    const int buttonWidth = juce::jmin (96, (transportRow.getWidth() - metrics::space3 * 4) / 5);

    for (auto* button : { &loadButton, &ejectButton, &playButton, &syncButton, &pflButton })
    {
        button->setBounds (transportRow.removeFromLeft (buttonWidth)
                               .withSizeKeepingCentre (buttonWidth, juce::jmax (20, transportHeight - 6)));
        transportRow.removeFromLeft (metrics::space3);
    }

    bounds.removeFromTop (rowGap);

    auto loopRow = bounds.removeFromTop (loopHeight);
    loopLabel.setBounds (loopRow.removeFromLeft (juce::jlimit (44, 64, loopRow.getWidth() / 7)));

    // The looper's four buttons sit at the right of the loop row, where the grid cluster
    // used to be, and they are placed before the length pads so a pad can shrink but the
    // looper cannot fall off the row.
    {
        const int toolWidth = juce::jlimit (24, 34, loopRow.getWidth() / 12);

        loopDouble.setBounds (loopRow.removeFromRight (toolWidth).reduced (0, 2));
        loopRow.removeFromRight (metrics::space1);
        loopHalf.setBounds (loopRow.removeFromRight (toolWidth).reduced (0, 2));
        loopRow.removeFromRight (metrics::space1);
        loopOutButton.setBounds (loopRow.removeFromRight (toolWidth).reduced (0, 2));
        loopRow.removeFromRight (metrics::space1);
        loopInButton.setBounds (loopRow.removeFromRight (toolWidth).reduced (0, 2));
        loopRow.removeFromRight (metrics::space2);
    }

    {
        const int toggleWidth = 44;
        const int toggleHere = juce::jmin (toggleWidth, loopRow.getWidth());
        loopToggle.setBounds (loopRow.removeFromRight (toggleHere)
                                  .withSizeKeepingCentre (toggleHere, juce::jmax (18, loopHeight - 2)));
        loopRow.removeFromRight (metrics::space1);
    }

    // One control more than the row had: the unit toggle sits beside the four pads it
    // renames, and the pads give up the width for it. Measured at the smallest window: the
    // four pads and the toggle fit, and every length stays on the faceplate.
    // The toggle carries a word, and a box narrower than the word draws as "BE...": the
    // width comes from the word itself, with thirty-four as the floor under "BARS".
    juce::GlyphArrangement unitWord;
    unitWord.addLineOfText (lengthUnit.getLookAndFeel()
                                .getTextButtonFont (lengthUnit, (float) loopHeight),
                            "BARS", 0.0f, 0.0f);
    const int unitTextWidth = unitWord.getNumGlyphs() > 0
                                ? juce::roundToInt (unitWord.getBoundingBox (0, unitWord.getNumGlyphs(), true)
                                                        .getWidth())
                                : 0;
    const int unitWidth = juce::jmin (loopRow.getWidth() / 4,
                                      juce::jmax (34, unitTextWidth + 10));
    const int loopButtonWidth = juce::jlimit (16, 34,
                                              (loopRow.getWidth() - unitWidth
                                                 - metrics::space1 * 4) / 4);

    // Segmented: the four length pills sit against each other with no gap, the way a
    // segmented control does, and the active one is the only one a step lighter.
    for (auto* button : { &loop1, &loop2, &loop4, &loop8 })
        button->setBounds (loopRow.removeFromLeft (loopButtonWidth)
                               .withTrimmedTop (2).withTrimmedBottom (2));

    loopRow.removeFromLeft (metrics::space1);
    lengthUnit.setBounds (loopRow.removeFromLeft (unitWidth).withTrimmedTop (2).withTrimmedBottom (2));
    bounds.removeFromTop (rowGap);

    auto eqRow = bounds.removeFromBottom (eqHeight);
    bounds.removeFromBottom (rowGap);

    // Three banks: the hot cues on top, the eight loop lengths under them, which is the
    // pair of note ranges the REV1 sends from its pad section, and the performance row
    // under that: the looper's four buttons and the beat jump pair.
    auto padArea = bounds;
    const auto padLabelColumn = padArea.removeFromLeft (64);

    const int padColumns = 8;
    const int padRows = 2;

    // The three bar lengths live at the right end of the loop-length bank row, in their own
    // group with their own caption. The loop row and the header row are both full at the
    // smallest window: a length pushed off either of them is a length that cannot be
    // pressed, which is what the layout proof caught twice. Thirty-four pixels is the floor
    // under the word BAR, which is what it needs to draw whole.
    const int padWidth = (padArea.getWidth() - metrics::space1 * (padColumns - 1)) / padColumns;
    // Two rows in whatever height is left, never taller than that: a floor of sixteen
    // pushed the second row over the EQ when the card was short.
    const int padHeight = juce::jmax (12, (padArea.getHeight() - metrics::space1) / padRows);

    for (int row = 0; row < padRows; ++row)
    {
        auto line = padArea.removeFromTop (padHeight);
        padArea.removeFromTop (metrics::space1);

        // In the label column, not out of the pad row: taking sixty-four pixels from the
        // line cut the eighth loop pad off the card at the smallest window. Each row gets
        // its own caption, so no two ever sit on top of each other.
        auto caption = juce::Rectangle<int> (padLabelColumn.getX(), line.getY(),
                                             padLabelColumn.getWidth(), line.getHeight());

        if (row == 0)
            cueLabel.setBounds (caption);
        else
            loopPadsLabel.setBounds (caption);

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

    auto meterArea = eqRow.removeFromRight (10);
    eqRow.removeFromRight (metrics::space2);
    auto faderArea = eqRow.removeFromRight (56);

    meter.setBounds (meterArea.reduced (0, 8));

    const int labelHeight = juce::jlimit (10, 13, eqRow.getHeight() / 6);
    const int valueHeight = juce::jlimit (11, 15, eqRow.getHeight() / 5);
    const int knobRoom = juce::jmax (20, eqRow.getHeight() - labelHeight - valueHeight - 4);
    const int knobHere = juce::jmin (60, knobRoom);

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
