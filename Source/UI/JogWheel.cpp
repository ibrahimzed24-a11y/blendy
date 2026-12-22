#include "UI/JogWheel.h"

#include <cmath>

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

namespace
{
// One full revolution of the platter is 1.8 seconds of audio at 33 rpm feel.
constexpr double secondsPerRevolution = 1.8;
}

JogWheel::JogWheel()
{
    setOpaque (false);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void JogWheel::setTempo (double bpm, double offsetPercent)
{
    if (juce::approximatelyEqual (bpm, tempoBpm) && juce::approximatelyEqual (offsetPercent, tempoOffset))
        return;

    tempoBpm = bpm;
    tempoOffset = offsetPercent;
    repaint();
}

void JogWheel::setPositionFraction (float fraction)
{
    if (std::abs (fraction - positionFraction) < 0.001f)
        return;

    positionFraction = juce::jlimit (0.0f, 1.0f, fraction);
    repaint();
}

void JogWheel::setEngaged (bool isEngaged)
{
    if (engaged == isEngaged)
        return;

    engaged = isEngaged;
    repaint();
}

float JogWheel::angleForPoint (juce::Point<float> point) const
{
    const auto centre = getLocalBounds().toFloat().getCentre();
    return std::atan2 (point.y - centre.y, point.x - centre.x);
}

void JogWheel::mouseDown (const juce::MouseEvent& event)
{
    lastAngle = angleForPoint (event.position);
    held = true;
    setEngaged (true);
    if (onTurn != nullptr)
        onTurn (0.0, true);
}

void JogWheel::mouseDrag (const juce::MouseEvent& event)
{
    const float angle = angleForPoint (event.position);
    float delta = angle - lastAngle;

    // Shortest way round the circle.
    while (delta > juce::MathConstants<float>::pi) delta -= juce::MathConstants<float>::twoPi;
    while (delta < -juce::MathConstants<float>::pi) delta += juce::MathConstants<float>::twoPi;

    lastAngle = angle;

    if (onTurn != nullptr)
        onTurn (delta / juce::MathConstants<float>::twoPi * secondsPerRevolution, true);
}

void JogWheel::mouseUp (const juce::MouseEvent&)
{
    held = false;
    setEngaged (false);
    if (onTurn != nullptr)
        onTurn (0.0, false);
}

void JogWheel::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat().reduced (2.0f);
    const float diameter = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto circle = juce::Rectangle<float> (diameter, diameter).withCentre (bounds.getCentre());
    const auto centre = circle.getCentre();
    const float radius = diameter * 0.5f;

    g.setColour (colour::surfaceRaised);
    g.fillEllipse (circle);

    g.setColour (colour::lineStrong);
    g.drawEllipse (circle, 1.0f);

    // Platter ridges.
    for (int i = 0; i < 48; ++i)
    {
        const float angle = juce::MathConstants<float>::twoPi * static_cast<float> (i) / 48.0f;
        const float inner = radius * 0.72f;
        const float outer = radius * 0.93f;
        g.setColour (i % 4 == 0 ? colour::lineStrong : colour::lineHairline);
        g.drawLine (centre.x + std::sin (angle) * inner, centre.y - std::cos (angle) * inner,
                    centre.x + std::sin (angle) * outer, centre.y - std::cos (angle) * outer,
                    1.0f);
    }

    // Centre hub.
    const auto hub = juce::Rectangle<float> (radius * 0.62f, radius * 0.62f).withCentre (centre);
    g.setColour (colour::surfaceWell);
    g.fillEllipse (hub);
    g.setColour (colour::lineStrong);
    g.drawEllipse (hub, 1.0f);

    // The tempo inside the platter, the way the reference draws it: the offset it
    // applied above, the figures in the middle, the unit underneath. Three rows with
    // their own heights, so a large BPM figure cannot grow into the unit below it.
    if (tempoBpm > 0.0)
    {
        auto hubArea = hub.reduced (radius * 0.10f);
        const float rowOffset = hubArea.getHeight() * 0.24f;
        const float rowBpm = hubArea.getHeight() * 0.46f;
        const float rowUnit = hubArea.getHeight() * 0.20f;

        g.setColour (colour::textSecondary);
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (9.0f, rowOffset * 0.62f))));
        g.drawText (juce::String (tempoOffset, 1) + "%",
                    hubArea.removeFromTop (rowOffset).toNearestInt(),
                    juce::Justification::centred, false);

        g.setColour (colour::accentSignal);
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (11.0f, rowBpm * 0.78f),
                                                  juce::Font::bold)));
        g.drawFittedText (juce::String (tempoBpm, 1),
                          hubArea.removeFromTop (rowBpm).toNearestInt(),
                          juce::Justification::centred, 1, 0.6f);

        g.setColour (colour::textTertiary);
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (8.0f, rowUnit * 0.62f))));
        g.drawText ("BPM", hubArea.removeFromTop (rowUnit).toNearestInt(),
                    juce::Justification::centred, false);
    }

    // Playhead marker on the platter edge.
    const float markerAngle = juce::MathConstants<float>::twoPi * positionFraction;
    g.setColour (colour::accentSignal);
    g.drawLine (centre.x + std::sin (markerAngle) * radius * 0.30f,
                centre.y - std::cos (markerAngle) * radius * 0.30f,
                centre.x + std::sin (markerAngle) * radius * 0.58f,
                centre.y - std::cos (markerAngle) * radius * 0.58f,
                2.0f);

    if (engaged || held)
    {
        g.setColour (colour::accentSignal.withAlpha (0.5f));
        g.drawEllipse (circle.reduced (1.0f), 2.0f);
    }
}

} // namespace blendy
