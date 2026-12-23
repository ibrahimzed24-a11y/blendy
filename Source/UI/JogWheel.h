#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace blendy
{

/**
    The jog wheel. It reports rotation as seconds of audio: slow drags move a
    little, fast flicks move a lot, which is how a platter feels. What the deck
    does with that (scratch while stopped, pitch bend while playing) is the
    deck's decision, not the wheel's.
*/
class JogWheel final : public juce::Component
{
public:
    JogWheel();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    void setPositionFraction (float fraction);
    void setEngaged (bool isEngaged);

    /** The reference puts the tempo inside the platter, with the offset it applied. */
    void setTempo (double bpm, double offsetPercent);

    /** The number drawn in the hub, as the hub draws it: one decimal, or empty when the
        deck has no tempo yet. A proof that reads the tempo has to read this, because the
        strip header no longer prints one. */
    juce::String tempoText() const
    {
        return tempoBpm > 0.0 ? juce::String (tempoBpm, 1) : juce::String();
    }

    /** seconds: how far the platter turned. isHeld: true while the hand is on it. */
    std::function<void (double seconds, bool isHeld)> onTurn;

private:
    float angleForPoint (juce::Point<float> point) const;

    float lastAngle = 0.0f;
    float positionFraction = 0.0f;
    double tempoBpm = 0.0;
    double tempoOffset = 0.0;
    bool held = false;
    bool engaged = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (JogWheel)
};

} // namespace blendy
