#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace blendy
{

/**
    The deck's waveform well: peaks, beat grid, playhead. It never computes
    musical time itself; the position and the beat grid come from the engine.
*/
class WaveformView final : public juce::Component
{
public:
    WaveformView();

    void setPeaks (std::shared_ptr<const std::vector<float>> minValues,
                   std::shared_ptr<const std::vector<float>> maxValues);

    void setTiming (double bpm, double firstBeatSeconds, double durationSeconds);
    void setPositionProvider (std::function<double()> provider);

    void setEmptyMessage (const juce::String& message);
    void setErrorMessage (const juce::String& message);

    void paint (juce::Graphics&) override;

private:
    std::shared_ptr<const std::vector<float>> peaksMin;
    std::shared_ptr<const std::vector<float>> peaksMax;
    std::function<double()> positionProvider;

    double bpm = 0.0;
    double firstBeat = 0.0;
    double duration = 0.0;

    juce::String emptyMessage { "DROP A TRACK OR PRESS LOAD" };
    juce::String errorMessage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};

} // namespace blendy
