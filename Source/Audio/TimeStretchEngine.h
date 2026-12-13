#pragma once

#include <memory>

namespace blendy
{

/**
    The one place tempo and pitch are changed without changing the deck's read
    speed. Signalsmith Stretch is the only implementation (MIT), and it stays
    behind this interface so a paid engine could be dropped in later without
    touching the decks.

    Two rules come from Signalsmith's own documentation and are binding here:

    - the library is up to ten times slower when built without optimisation, so
      it is compiled with optimisation even in debug builds (see CMakeLists.txt);
    - time-stretching sounds best between 0.75x and 1.5x, so v1 offers no rate
      outside that range, in the engine or in the UI.
*/
class TimeStretchEngine
{
public:
    static constexpr double minRate = 0.75;
    static constexpr double maxRate = 1.5;

    virtual ~TimeStretchEngine() = default;

    virtual void prepare (double sampleRate, int maxBlockSize, int numChannels) = 0;
    virtual void reset() = 0;

    /** Playback rate: 2.0 is twice as fast. Clamped to [minRate, maxRate]. */
    virtual void setRate (double rate) = 0;

    /** Pitch offset in semitones, used later for key lock. */
    virtual void setPitchSemitones (double semitones) = 0;

    virtual int getLatencySamples() const = 0;

    /** Reads inputSamples from inputs and writes outputSamples to outputs. */
    virtual void process (const float* const* inputs, int inputSamples,
                          float* const* outputs, int outputSamples) = 0;
};

/** The only factory. There is no second engine and no flag that swaps one in. */
std::unique_ptr<TimeStretchEngine> makeTimeStretchEngine();

} // namespace blendy
