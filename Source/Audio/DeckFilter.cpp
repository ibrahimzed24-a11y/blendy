#include "Audio/DeckFilter.h"

#include <cmath>

namespace blendy
{

namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr float bypassThreshold = 1.0e-4f;
constexpr double smoothingSeconds = 0.008;
} // namespace

void DeckFilter::prepare (double newSampleRate) noexcept
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    smoothStep = static_cast<float> (1.0 / (smoothingSeconds * sampleRate));
    reset();
}

void DeckFilter::reset() noexcept
{
    ic1eq[0] = ic1eq[1] = 0.0f;
    ic2eq[0] = ic2eq[1] = 0.0f;
    amountCurrent = amountTarget;
    active = std::abs (amountCurrent) > bypassThreshold;
    highPass = amountCurrent > 0.0f;
    updateCoefficients (amountCurrent);
}

void DeckFilter::setAmount (float bipolar) noexcept
{
    amountTarget = bipolar < -maxAmount ? -maxAmount : (bipolar > maxAmount ? maxAmount : bipolar);
}

double DeckFilter::lowPassCutoff (float bipolar) noexcept
{
    const double amount = std::abs (static_cast<double> (bipolar < 0.0f ? bipolar : 0.0f));

    // 20 kHz at the centre, 30 Hz at -1, exponential in between.
    return lowPassTopHz * std::pow (lowPassBottomHz / lowPassTopHz, amount);
}

double DeckFilter::highPassCutoff (float bipolar) noexcept
{
    const double amount = static_cast<double> (bipolar > 0.0f ? bipolar : 0.0f);

    return highPassBottomHz * std::pow (highPassTopHz / highPassBottomHz, amount);
}

void DeckFilter::updateCoefficients (float amount) noexcept
{
    const double cutoff = amount < 0.0f ? lowPassCutoff (amount) : highPassCutoff (amount);

    // The corner is held below Nyquist so tan() never runs away near the top.
    const double clamped = cutoff < 10.0 ? 10.0 : (cutoff > sampleRate * 0.45 ? sampleRate * 0.45 : cutoff);

    g = static_cast<float> (std::tan (pi * clamped / sampleRate));
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    highPass = amount > 0.0f;
}

void DeckFilter::processSample (float& left, float& right) noexcept
{
    // Move the corner towards the knob. A block that does not move skips the
    // coefficient work entirely, which is the normal case.
    if (amountCurrent != amountTarget)
    {
        const float delta = amountTarget - amountCurrent;
        const float step = smoothStep * (delta > 0.0f ? delta : -delta);

        if (std::abs (delta) <= step)
            amountCurrent = amountTarget;
        else
            amountCurrent += delta > 0.0f ? step : -step;

        active = std::abs (amountCurrent) > bypassThreshold;

        if (active)
            updateCoefficients (amountCurrent);
        else
        {
            // Back at the centre: drop the state so re-engaging starts clean.
            ic1eq[0] = ic1eq[1] = 0.0f;
            ic2eq[0] = ic2eq[1] = 0.0f;
        }
    }

    if (! active)
        return;

    float* channels[2] = { &left, &right };

    for (int channel = 0; channel < 2; ++channel)
    {
        const float v0 = *channels[channel];
        const float v3 = v0 - ic2eq[channel];
        const float v1 = a1 * ic1eq[channel] + a2 * v3;
        const float v2 = ic2eq[channel] + a2 * ic1eq[channel] + a3 * v3;

        ic1eq[channel] = 2.0f * v1 - ic1eq[channel];
        ic2eq[channel] = 2.0f * v2 - ic2eq[channel];

        *channels[channel] = highPass ? v0 - k * v1 - v2 : v2;
    }
}

} // namespace blendy
