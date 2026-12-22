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

    repaint (sectionTextArea);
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
           + ", \"rowWidth\": " + juce::String (sectionMeterArea.getWidth())
           + ", \"rowHeight\": " + juce::String (sectionMeterArea.getHeight()) + "}";
}

void WaveformStrip::resized()
{
    auto bounds = getLocalBounds().reduced (8);

    // Everything the strip must say rides on one header row, and the section meter is a
    // thin bar under the waveform: the rows that used to sit between the header and the
    // waveform cost forty pixels, which is a third of a small waveform's height.
    const int headerHeight = 24;

    headerArea = bounds.removeFromTop (headerHeight);
    mixArea = bounds.removeFromBottom (12);
    bounds.removeFromBottom (2);
    sectionMeterArea = bounds.removeFromBottom (8);
    bounds.removeFromBottom (2);
    overviewArea = bounds.removeFromTop (12);
    bounds.removeFromTop (2);

    // The right of the header is a fixed run of readouts, so the track name gets what is
    // left and never pushes them off the edge.
    tempoArea = headerArea.removeFromRight (120);
    keyArea = headerArea.removeFromRight (100);
    stateArea = headerArea.removeFromRight (90);
    sectionTextArea = headerArea.removeFromRight (190);

    for (auto* child : children)
    {
        if (child == nullptr)
            continue;

        const auto id = child->getName();

        if (id == "title")            child->setBounds (headerArea.withTrimmedLeft (158));
        else if (id == "tempo")       child->setBounds (tempoArea);
        else if (id == "key")         child->setBounds (keyArea);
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

    if (getWidth() > 4 && getHeight() > 4)
    {
        tokens::surfaces::panel (g, getLocalBounds(), metrics::radiusPanel);
        tokens::surfaces::stripes (g, getLocalBounds(), metrics::radiusPanel, 7,
                                   colour::stripe.withAlpha (0.45f));
    }

    g.setColour (colour::textTertiary);
    g.setFont (type::label());
    g.drawText (name + " \xc2\xb7 WAVEFORM", headerArea.removeFromLeft (150),
                juce::Justification::centredLeft, false);

    if (sectionText.isNotEmpty() && ! sectionTextArea.isEmpty())
    {
        g.setColour (sectionTint);
        g.setFont (type::label());
        g.drawText (sectionText, sectionTextArea, juce::Justification::centredRight, true);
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
