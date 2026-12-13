#pragma once

#include <vector>

namespace blendy
{

/**
    Tap tempo: the tempo a person taps, worked out from the intervals between taps.

    The median of the last four intervals is used rather than the mean, so one late
    or doubled tap does not move the answer. A gap longer than two seconds starts a
    new sequence, and a single tap is not a tempo.

    Ranges. 60 to 200 BPM, which covers anything a delay division is used on. The
    result is clamped rather than refused: a tap sequence that lands outside the
    range is still a tempo he meant, just at the edge of what the effect can use.
*/
class TapTempo
{
public:
    static constexpr int maxIntervals = 4;
    static constexpr double resetGapSeconds = 2.0;
    static constexpr double minBpm = 60.0;
    static constexpr double maxBpm = 200.0;

    /** One tap, at a monotonic time in seconds. */
    void tap (double seconds);

    bool hasTempo() const noexcept { return ! intervals.empty(); }
    int getTapCount() const noexcept { return taps; }
    double getBpm() const;

    void reset() noexcept;

private:
    std::vector<double> intervals;
    double lastTap = -1.0;
    int taps = 0;
};

} // namespace blendy
