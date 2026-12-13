#include "Audio/TimeStretchEngine.h"

#include <algorithm>
#include <vector>

#include "signalsmith-stretch.h"

namespace blendy
{

namespace
{

class SignalsmithTimeStretch final : public TimeStretchEngine
{
public:
    void prepare (double sampleRate, int maxBlockSize, int numChannels) override
    {
        channels = std::max (1, numChannels);
        stretch.presetDefault (channels, static_cast<float> (sampleRate));
        stretch.setTransposeSemitones (0.0f);
        reset();
    }

    void reset() override
    {
        stretch.reset();
    }

    void setRate (double newRate) override
    {
        // The rate is expressed by the ratio of input to output samples handed to
        // process(); there is no separate time-factor setter in this version.
        rate = std::min (maxRate, std::max (minRate, newRate));
    }

    void setPitchSemitones (double semitones) override
    {
        stretch.setTransposeSemitones (static_cast<float> (semitones));
    }

    int getLatencySamples() const override
    {
        return 0;
    }

    void process (const float* const* inputs, int inputSamples,
                  float* const* outputs, int outputSamples) override
    {
        stretch.process (inputs, inputSamples, outputs, outputSamples);
    }

private:
    signalsmith::stretch::SignalsmithStretch<float> stretch;
    int channels = 2;
    double rate = 1.0;
};

} // namespace

std::unique_ptr<TimeStretchEngine> makeTimeStretchEngine()
{
    return std::make_unique<SignalsmithTimeStretch>();
}

} // namespace blendy
