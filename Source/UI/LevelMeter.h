#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace blendy
{

/** A thin vertical level meter: current level plus a falling peak hold. */
class LevelMeter final : public juce::Component,
                         private juce::Timer
{
public:
    LevelMeter();
    ~LevelMeter() override = default;

    void setProvider (std::function<float()> levelProvider);

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    std::function<float()> provider;
    float level = 0.0f;
    float peak = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LevelMeter)
};

} // namespace blendy
