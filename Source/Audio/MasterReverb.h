#pragma once

#include <vector>

namespace blendy
{

/**
    The master reverb: a comb-and-allpass room whose decay is set in seconds, not
    as a "size" that means nothing until it is measured.

    Six parallel comb filters per channel, each damped at 5 kHz, then three
    allpasses in series. Every comb's feedback is computed from the decay time and
    that comb's own length, so the tail reaches -60 dB in the time the knob says,
    which is what the harness measures.

    Ranges. Decay 0.3 s to 8.0 s, default 1.8 s. Mix 0 to 1, where 0 is bit-exact
    dry. The room's shape is fixed: changing it is a different reverb, not a knob.
*/
class MasterReverb
{
public:
    static constexpr float minDecaySeconds = 0.3f;
    static constexpr float maxDecaySeconds = 8.0f;
    static constexpr int numCombs = 6;
    static constexpr int numAllpasses = 3;

    void prepare (double newSampleRate);
    void reset() noexcept;

    void setDecaySeconds (float seconds) noexcept;
    float getDecaySeconds() const noexcept { return decayTarget; }

    void setMix (float mix) noexcept;
    float getMix() const noexcept { return mixTarget; }

    void processSample (float& left, float& right) noexcept;

    /** The same tail, added to the dry signal instead of replacing part of it.

        The cue bus is a monitor send: the deck being cued has to keep its level
        while the effect sits on top of it, or pressing CUE FX makes the headphones
        quieter exactly when he is listening to them.
    */
    void processSendSample (float& left, float& right, float sendAmount) noexcept;

private:
    void process (float& left, float& right, bool crossfade, float sendAmount) noexcept;
    void updateFeedback() noexcept;

    struct Comb
    {
        std::vector<float> buffer;
        int index = 0;
        float damp = 0.0f;
    };

    struct Allpass
    {
        std::vector<float> buffer;
        int index = 0;
    };

    double sampleRate = 48000.0;
    float decayTarget = 1.8f;
    float decayCurrent = 1.8f;
    float mixTarget = 0.0f;
    float mixCurrent = 0.0f;
    float feedback[numCombs] {};

    Comb combLeft[numCombs], combRight[numCombs];
    Allpass allpassLeft[numAllpasses], allpassRight[numAllpasses];

    float dampCoefficient = 0.0f;
};

} // namespace blendy
