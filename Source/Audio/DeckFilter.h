#pragma once

namespace blendy
{

/**
    The deck's performance filter: one bipolar control, centre bypass, left a
    low-pass sweep, right a high-pass sweep.

    Topology-preserving state-variable filter (Zavalishin), second order, one per
    channel. Cutoff is smoothed per sample, so a fast sweep moves the corner
    rather than stepping it.

    Ranges. The control is -1..+1. Low-pass corner runs 20 kHz at the centre down
    to 30 Hz at -1; high-pass corner runs 20 Hz at the centre up to 18 kHz at +1;
    both exponential in frequency, so the knob feels even across its travel.
    Resonance is fixed at Q = 1.2, which lifts the corner a little without ringing.

    At the centre the filter is bypassed rather than run wide open, so a centred
    knob is bit-identical to no filter at all.
*/
class DeckFilter
{
public:
    static constexpr float maxAmount = 1.0f;
    static constexpr float lowPassTopHz = 20000.0f;
    static constexpr float lowPassBottomHz = 30.0f;
    static constexpr float highPassBottomHz = 20.0f;
    static constexpr float highPassTopHz = 18000.0f;
    static constexpr float resonance = 1.2f;

    void prepare (double newSampleRate) noexcept;
    void reset() noexcept;

    /** -1 low-pass, 0 bypass, +1 high-pass. */
    void setAmount (float bipolar) noexcept;
    float getAmount() const noexcept { return amountTarget; }

    /** True while the filter is doing anything, for the readout. */
    bool isActive() const noexcept { return active; }

    void processSample (float& left, float& right) noexcept;

    static double lowPassCutoff (float bipolar) noexcept;
    static double highPassCutoff (float bipolar) noexcept;

private:
    void updateCoefficients (float amount) noexcept;

    double sampleRate = 48000.0;
    float amountTarget = 0.0f;
    float amountCurrent = 0.0f;
    float smoothStep = 0.0f;

    float ic1eq[2] { 0.0f, 0.0f };
    float ic2eq[2] { 0.0f, 0.0f };

    float g = 0.0f, k = 1.0f / resonance, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;
    bool active = false;
    bool highPass = false;
};

} // namespace blendy
