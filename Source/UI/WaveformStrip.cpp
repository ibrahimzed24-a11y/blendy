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

        if (id == "title")            child->setBounds (headerArea.withTrimmedLeft (80));
        else if (id == "tempo")       child->setBounds (tempoArea);
        else if (id == "key")         child->setBounds (keyArea);
        else if (id == "state")       child->setBounds (stateArea);
        else if (id == "mixIn")       child->setBounds (mixArea.removeFromLeft (mixArea.getWidth() / 2));
        else if (id == "mixOut")      child->setBounds (mixArea);
        else if (id == "overview")    child->setBounds (overviewArea);
        else if (id == "detail")      child->setBounds (bounds);
    }
}

void WaveformStrip::setSections (std::shared_ptr<const std::vector<SectionMark>> sections,
                                 double firstBarSeconds, double barSeconds, double durationSeconds)
{
    sectionMarks = std::move (sections);
    sectionFirstBar = firstBarSeconds;
    sectionBarSeconds = barSeconds;
    sectionDuration = durationSeconds;
    repaint();
}

namespace
{
/** One colour per section name, from the palette. Colour here means structure, the way
    the plugin chips' colour means identity. */
juce::Colour colourForSection (const juce::String& name)
{
    if (name.equalsIgnoreCase ("Intro"))      return tokens::colour::textTertiary;
    if (name.equalsIgnoreCase ("Build"))      return tokens::colour::pluginReverb;
    if (name.equalsIgnoreCase ("Groove"))     return tokens::colour::accentSignal;
    if (name.equalsIgnoreCase ("Drop"))       return tokens::colour::pluginEcho;
    if (name.equalsIgnoreCase ("Break"))      return tokens::colour::pluginBass;
    if (name.equalsIgnoreCase ("Breakdown"))  return tokens::colour::pluginBass;
    if (name.equalsIgnoreCase ("Outro"))      return tokens::colour::textTertiary;

    return tokens::colour::textSecondary;
}
}

void WaveformStrip::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    if (getWidth() > 4 && getHeight() > 4)
    {
        tokens::surfaces::panel (g, getLocalBounds(), metrics::radiusPanel);
    }

    g.setColour (colour::textTertiary);
    g.setFont (type::label());
    g.drawText (name, headerArea.removeFromLeft (72), juce::Justification::centredLeft, false);

    // The structure the analyser found, as a band along the top of the lane. Drawn only
    // when there is structure: a track the analyser could not read gets no band rather
    // than an even split that would look like one.
    if (sectionMarks != nullptr && ! sectionMarks->empty()
        && sectionBarSeconds > 0.0 && sectionDuration > 0.0 && ! overviewArea.isEmpty())
    {
        auto band = overviewArea.removeFromTop (13).toFloat().reduced (1.0f, 0.0f);

        for (const auto& section : *sectionMarks)
        {
            const double startSeconds = sectionFirstBar + section.startBar * sectionBarSeconds;
            const double endSeconds = sectionFirstBar
                                      + (section.startBar + juce::jmax (1, section.barCount)) * sectionBarSeconds;

            const float x0 = band.getX() + band.getWidth() * static_cast<float> (startSeconds / sectionDuration);
            const float x1 = band.getX() + band.getWidth() * static_cast<float> (endSeconds / sectionDuration);
            const auto block = juce::Rectangle<float> (x0, band.getY(),
                                                       juce::jmax (1.0f, x1 - x0 - 1.0f), band.getHeight());

            g.setColour (colourForSection (section.name));
            g.fillRect (block);

            // A label only where it fits without colliding: the colours carry the rest.
            if (block.getWidth() > 56.0f)
            {
                g.setColour (tokens::colour::textInverse);
                g.setFont (juce::Font (juce::FontOptions (11.0f, juce::Font::bold)));
                g.drawText (section.name.toUpperCase(), block.reduced (3.0f, 0.0f).toNearestInt(),
                            juce::Justification::centredLeft, false);
            }
        }
    }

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
