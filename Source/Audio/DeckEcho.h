#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace blendy
{

/**
    The deck's beat-synced echo: one delay line per channel, its time taken from
    the deck's tempo and a musical division, with a damped feedback path.

    Divisions are in beats, so the echo follows whatever tempo the deck is at,
    including a queue transition that has synced the deck to another track:

    - 1/4 = 1 beat, 1/8 = 1/2 beat, 1/8 dotted = 3/4 beat, 1/2 = 2 beats.

    Ranges. Mix 0..1 (0 is bypass), feedback 0..0.85, damping fixed at 4 kHz in
    the feedback path so repeats darken instead of piling up. At the maximum
    feedback the tail still decays: 0.85 per repeat with a damped top end.

    Changing division crossfades between two read heads over 30 ms rather than
    gliding one pointer, so the new time arrives without a pitch sweep and without
    a click.
*/
class DeckEcho
{
public:
    static constexpr float maxMix = 1.0f;
    static constexpr float maxFeedback = 0.85f;
    static constexpr float dampingHz = 4000.0f;
    static constexpr int numDivisions = 4;

    void prepare (double newSampleRate);
    void reset() noexcept;

    /** The deck's tempo, in BPM. Zero holds the last delay time. */
    void setTempo (double bpm) noexcept;

    /** 0 = 1/4, 1 = 1/8, 2 = 1/8 dotted, 3 = 1/2. */
    void setDivision (int index) noexcept;
    int getDivision() const noexcept { return division; }

    void setMix (float mix) noexcept;
    float getMix() const noexcept { return mixTarget; }

    void setFeedback (float feedback) noexcept;
    float getFeedback() const noexcept { return feedbackTarget; }

    /** The delay time the settings ask for, before smoothing. */
    double getDelaySeconds() const noexcept;

    static double beatsForDivision (int index) noexcept;
    static juce::String divisionName (int index);

    void processSample (float& left, float& right) noexcept;

    /** The same delay, added to the dry signal instead of replacing part of it.

        A crossfade is right on the master, where the effect is an insert. In the
        headphones it is not: a cue with the echo up at 0.6 came out seven decibels
        quieter than the same cue dry, because two thirds of the dry signal was
        replaced by a delayed copy. A monitor send adds the repeats and leaves the
        deck he is listening to where it was.
    */
    void processSendSample (float& left, float& right, float sendAmount) noexcept;

private:
    void process (float& left, float& right, bool crossfade, float sendAmount) noexcept;
    void updateDelaySamples() noexcept;

    double sampleRate = 48000.0;
    double tempo = 0.0;
    int division = 1;

    float mixTarget = 0.0f;
    float feedbackTarget = 0.0f;
    float mixCurrent = 0.0f;

    double delaySamplesTarget = 0.0;
    double delaySamplesCurrent = 0.0;
    double delaySamplesPrevious = 0.0;
    float fadeProgress = 1.0f;
    float fadeStep = 0.0f;

    std::vector<float> bufferL, bufferR;
    int writeIndex = 0;
    float dampL = 0.0f, dampR = 0.0f;
    float dampCoefficient = 0.0f;
};

} // namespace blendy
