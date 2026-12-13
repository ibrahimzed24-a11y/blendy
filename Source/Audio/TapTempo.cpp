#include "Audio/TapTempo.h"

#include <algorithm>

namespace blendy
{

void TapTempo::tap (double seconds)
{
    if (lastTap >= 0.0)
    {
        const double interval = seconds - lastTap;

        if (interval <= 0.0 || interval > resetGapSeconds)
        {
            // A pause, or a clock that went backwards: this is a new sequence.
            intervals.clear();
        }
        else
        {
            intervals.push_back (interval);

            if (static_cast<int> (intervals.size()) > maxIntervals)
                intervals.erase (intervals.begin());
        }
    }

    lastTap = seconds;
    ++taps;
}

double TapTempo::getBpm() const
{
    if (intervals.empty())
        return 0.0;

    auto sorted = intervals;
    std::sort (sorted.begin(), sorted.end());

    const size_t count = sorted.size();
    const double median = count % 2 == 0 ? 0.5 * (sorted[count / 2 - 1] + sorted[count / 2])
                                         : sorted[count / 2];

    if (median <= 0.0)
        return 0.0;

    const double bpm = 60.0 / median;

    return bpm < minBpm ? minBpm : (bpm > maxBpm ? maxBpm : bpm);
}

void TapTempo::reset() noexcept
{
    intervals.clear();
    lastTap = -1.0;
    taps = 0;
}

} // namespace blendy
