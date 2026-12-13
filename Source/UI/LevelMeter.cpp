#include "UI/LevelMeter.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

LevelMeter::LevelMeter()
{
    setInterceptsMouseClicks (false, false);
    startTimerHz (30);
}

void LevelMeter::setProvider (std::function<float()> levelProvider)
{
    provider = std::move (levelProvider);
}

void LevelMeter::timerCallback()
{
    const float next = provider != nullptr ? juce::jlimit (0.0f, 1.5f, provider()) : 0.0f;

    // Fast attack, slow release, so a transient is visible for a moment and the
    // meter does not flicker.
    level = next > level ? next : level * 0.82f;
    peak = juce::jmax (next, peak * 0.985f);

    if (level > 0.0005f || peak > 0.0005f)
        repaint();
    else if (level != 0.0f || peak != 0.0f)
    {
        level = 0.0f;
        peak = 0.0f;
        repaint();
    }
}

void LevelMeter::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat();

    g.setColour (colour::surfaceWell);
    g.fillRoundedRectangle (bounds, metrics::radiusSmall);
    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.reduced (0.5f), metrics::radiusSmall, 1.0f);

    const auto inner = bounds.reduced (1.0f);

    if (inner.getHeight() <= 1.0f)
        return;

    // Level in decibels over a 60 dB window, so quiet material still shows.
    const float levelDb = juce::Decibels::gainToDecibels (level, -60.0f);
    const float peakDb = juce::Decibels::gainToDecibels (peak, -60.0f);
    const float levelFraction = juce::jlimit (0.0f, 1.0f, (levelDb + 60.0f) / 60.0f);
    const float peakFraction = juce::jlimit (0.0f, 1.0f, (peakDb + 60.0f) / 60.0f);

    const float height = inner.getHeight() * levelFraction;

    g.setColour (levelDb > -1.0f ? colour::stateWarn : colour::accentSignal);
    g.fillRect (juce::Rectangle<float> (inner.getX(), inner.getBottom() - height, inner.getWidth(), height));

    const float peakY = inner.getBottom() - inner.getHeight() * peakFraction;
    g.setColour (colour::textSecondary);
    g.fillRect (juce::Rectangle<float> (inner.getX(), peakY - 1.0f, inner.getWidth(), 1.0f));
}

} // namespace blendy
