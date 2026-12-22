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

    // Centre hub. It was 0.62 of the radius across, which is narrower than the tempo
    // printed in it: the number was squeezed and, on Windows where the same font is wider,
    // the last digit was cut off. The well is widened to hold the number, and the type size
    // is untouched, so the macOS reading stays exactly as it was.
    const auto hub = juce::Rectangle<float> (radius * 1.16f, radius * 0.82f).withCentre (centre);
    g.setColour (colour::surfaceWell);
    g.fillEllipse (hub);
    g.setColour (colour::lineStrong);
    g.drawEllipse (hub, 1.0f);

    // One number, in the middle of the platter: the tempo. He said the stack of pitch,
    // tempo and unit around each jog was overwhelming, and he is right.
    if (tempoBpm > 0.0)
    {
        auto hubArea = hub.reduced (radius * 0.05f);

        g.setColour (colour::textPrimary);
        g.setFont (juce::Font (juce::FontOptions (juce::jmax (12.0f, radius * 0.34f),
                                                  juce::Font::bold)));
        g.drawFittedText (juce::String (tempoBpm, 1), hubArea.toNearestInt(),
                          juce::Justification::centred, 1, 0.9f);
    }

    // Playhead marker on the platter edge.
    const float markerAngle = juce::MathConstants<float>::twoPi * positionFraction;
    // The marker sits outside the widened well, so it still reads as the playhead
    // rather than as a line through the tempo.
    g.setColour (colour::accentSignal);
    g.drawLine (centre.x + std::sin (markerAngle) * radius * 0.66f,
                centre.y - std::cos (markerAngle) * radius * 0.66f,
                centre.x + std::sin (markerAngle) * radius * 0.90f,
                centre.y - std::cos (markerAngle) * radius * 0.90f,
                2.0f);

    if (engaged || held)
    {
        g.setColour (colour::accentSignal.withAlpha (0.5f));
        g.drawEllipse (circle.reduced (1.0f), 2.0f);
    }
}

} // namespace blendy
