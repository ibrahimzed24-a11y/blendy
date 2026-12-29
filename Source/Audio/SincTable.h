#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace blendy
{

/**
    The weights that turn four neighbouring samples into sixteen.

    A 44.1 kHz file on a 48 kHz device is resampled at every sample it plays, and the
    shape of that reconstruction is the difference between a file sounding like itself
    and sounding like a photocopy of itself. A four-point cubic is a short filter: it is
    35 dB better than a straight line at 1 kHz and still only 26 dB below the tone at
    10 kHz, which on cymbals is grit.

    This is a windowed sinc: sixteen taps, eight either side of the read position, with a
    Blackman-Harris window and a table of five hundred and twelve phases so the weight for
    any position is a linear blend of two of them rather than a sine evaluated per sample.
    Every phase is normalised so a constant signal stays constant.

    At a whole-sample position the weights are exactly one and zero, so a file at its own
    rate comes back out untouched, sample for sample. That is what the null test holds.
*/
class SincTable
{
public:
    static constexpr int taps = 16;          // eight either side of the read position
    static constexpr int halfTaps = taps / 2;
    static constexpr int phases = 512;
    static constexpr int entries = phases + 1;

    static const SincTable& instance()
    {
        static const SincTable table;
        return table;
    }

    /** The weights for a read position `frac` of the way from one sample to the next.
        Tap k sits at (index + k - halfTaps + 1). Written into `out`. */
    void weights (double frac, float* out) const noexcept
    {
        double scaled = frac * static_cast<double> (phases);
        int phase = static_cast<int> (scaled);

        if (phase < 0)
            phase = 0;

        if (phase >= phases)
            phase = phases - 1;

        const float blend = static_cast<float> (scaled - static_cast<double> (phase));
        const auto& low = table[static_cast<size_t> (phase)];
        const auto& high = table[static_cast<size_t> (phase + 1)];

        if (blend <= 0.0f)
        {
            for (int k = 0; k < taps; ++k)
                out[k] = low[static_cast<size_t> (k)];

            return;
        }

        for (int k = 0; k < taps; ++k)
            out[k] = low[static_cast<size_t> (k)]
                     + blend * (high[static_cast<size_t> (k)] - low[static_cast<size_t> (k)]);
    }

private:
    SincTable()
    {
        for (int p = 0; p < entries; ++p)
        {
            const double frac = static_cast<double> (p) / static_cast<double> (phases);
            double sum = 0.0;

            for (int k = 0; k < taps; ++k)
            {
                // The distance from the read position to this tap, in samples.
                const double d = frac + static_cast<double> (halfTaps - 1 - k);

                const double sinc = std::abs (d) < 1.0e-9
                                        ? 1.0
                                        : std::sin (3.14159265358979323846 * d)
                                              / (3.14159265358979323846 * d);

                // Blackman-Harris over the sixteen taps: the stopband is what keeps the
                // images of a 10 kHz tone out of the audible band.
                const double w = 0.35875
                                 + 0.48829 * std::cos (3.14159265358979323846 * d / static_cast<double> (halfTaps))
                                 + 0.14128 * std::cos (2.0 * 3.14159265358979323846 * d / static_cast<double> (halfTaps))
                                 + 0.01168 * std::cos (3.0 * 3.14159265358979323846 * d / static_cast<double> (halfTaps));

                const double value = sinc * w;
                table[static_cast<size_t> (p)][static_cast<size_t> (k)] = static_cast<float> (value);
                sum += value;
            }

            // Unity at DC, so a constant is not a ripple.
            if (std::abs (sum) > 1.0e-9)
            {
                const float inverse = static_cast<float> (1.0 / sum);

                for (int k = 0; k < taps; ++k)
                    table[static_cast<size_t> (p)][static_cast<size_t> (k)] *= inverse;
            }

            // A whole-sample position must be exact, not nearly exact: normalising the
            // zeros is harmless, but the centre tap has to be one and the rest zero for
            // the null test to stay at zero.
            if (p == 0)
            {
                for (int k = 0; k < taps; ++k)
                    table[0][static_cast<size_t> (k)] = (k == halfTaps - 1) ? 1.0f : 0.0f;
            }
        }
    }

    std::array<std::array<float, taps>, entries> table {};
};

} // namespace blendy
