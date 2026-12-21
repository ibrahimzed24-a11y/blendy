#include "UI/WaveformStrip.h"

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

WaveformStrip::WaveformStrip (juce::String deckName)
    : name (std::move (deckName))
{
    // The panel has rounded corners and casts a shadow onto the ground behind it, so the
    // strip must let the window's own fill show through.
    setOpaque (false);
}

void WaveformStrip::adopt (juce::Component* component)
{
    if (component == nullptr)
        return;

    addAndMakeVisible (component);
    children.add (component);
}

void WaveformStrip::setSection (const juce::String& text, juce::Colour colour,
                                int bars, int barsDone, double fraction)
{
    if (text == sectionText && colour == sectionTint && bars == sectionBars
        && barsDone == sectionBarsDone && std::abs (fraction - sectionFraction) < 0.001)
        return;

    sectionText = text;
    sectionTint = colour;
    sectionBars = bars;
    sectionBarsDone = barsDone;
    sectionFraction = fraction;

    repaint (sectionRowArea);
    repaint (sectionMeterArea);
}

juce::String WaveformStrip::sectionMeterState() const
{
    return juce::String ("{\"section\": \"") + sectionText
           + "\", \"text\": \"" + sectionText
           + "\", \"colour\": \"" + sectionTint.toDisplayString (true)
           + "\", \"bars\": " + juce::String (sectionBars)
           + ", \"barsDone\": " + juce::String (sectionBarsDone)
           + ", \"fraction\": " + juce::String (sectionFraction, 3)
           + ", \"rowWidth\": " + juce::String (sectionRowArea.getWidth())
           + ", \"rowHeight\": " + juce::String (sectionRowArea.getHeight()) + "}";
}

void WaveformStrip::resized()
{
    auto bounds = getLocalBounds().reduced (metrics::space3);

    // The deck's name, its track, its tempo and its key ride on one row above the
    // waveform, then the state line, then the section row: the waveform keeps every
    // pixel the rest of the strip can spare.
    const int headerHeight = juce::jlimit (22, 30, bounds.getHeight() / 8);
    const int stateHeight = 12;
    // The section row has to stay tall enough to read as a row: the meter is measured
    // against it, and a row under eight pixels is not a row.
    const int sectionHeight = 16;

    headerArea = bounds.removeFromTop (headerHeight);
    stateArea = bounds.removeFromTop (stateHeight);
    sectionRowArea = bounds.removeFromTop (sectionHeight);
    sectionMeterArea = sectionRowArea.removeFromBottom (5);
    sectionRowArea.removeFromBottom (2);
    bounds.removeFromTop (metrics::space1);

    mixArea = bounds.removeFromBottom (12);
    overviewArea = bounds.removeFromTop (juce::jlimit (12, 26, bounds.getHeight() / 6));
    bounds.removeFromTop (metrics::space1);

    // The children arrive in the order the deck adopted them: title, tempo, key, state,
    // mix in, mix out, then the two waveforms. Anything else is laid out by the deck.
    for (auto* child : children)
    {
        if (child == nullptr)
            continue;

        const auto id = child->getName();

        if (id == "title")            child->setBounds (headerArea.withTrimmedLeft (52));
        else if (id == "tempo")       child->setBounds (headerArea.removeFromRight (110));
        else if (id == "key")         child->setBounds (headerArea);
        else if (id == "state")       child->setBounds (stateArea);
        else if (id == "mixIn")       child->setBounds (mixArea.removeFromLeft (mixArea.getWidth() / 2));
        else if (id == "mixOut")      child->setBounds (mixArea);
        else if (id == "overview")    child->setBounds (overviewArea);
        else if (id == "detail")      child->setBounds (bounds);
    }
}

void WaveformStrip::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    tokens::surfaces::shadowedPanel (g, getLocalBounds(), metrics::radiusPanel);

    g.setColour (colour::textTertiary);
    g.setFont (type::label());
    g.drawText (name, getLocalBounds().reduced (metrics::space3).removeFromTop (headerArea.getHeight())
                          .removeFromLeft (48),
                juce::Justification::centredLeft, false);

    if (sectionText.isNotEmpty() && ! sectionRowArea.isEmpty())
    {
        g.setColour (sectionTint);
        g.setFont (type::label());
        g.drawText (sectionText, sectionRowArea, juce::Justification::centredLeft, true);
    }

    if (sectionBars > 0 && sectionMeterArea.getWidth() > 4 && ! sectionMeterArea.isEmpty())
    {
        const auto area = sectionMeterArea.toFloat();
        const int bars = juce::jmax (1, sectionBars);

        g.setColour (colour::surfaceWell);
        g.fillRect (area);

        const float segment = area.getWidth() / static_cast<float> (bars);

        for (int bar = 0; bar < bars; ++bar)
        {
            const float filled = bar < sectionBarsDone
                                     ? 1.0f
                                     : (bar == sectionBarsDone
                                            ? static_cast<float> (sectionFraction * bars - sectionBarsDone)
                                            : 0.0f);

            if (filled <= 0.0f)
                continue;

            g.setColour (sectionTint.withAlpha (0.85f));
            g.fillRect (juce::Rectangle<float> (area.getX() + bar * segment, area.getY(),
                                                segment * filled - 1.0f, area.getHeight()));
        }
    }
}

} // namespace blendy
