#include "UI/WaveformStrip.h"

#include "UI/WaveformView.h"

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

juce::Rectangle<int> WaveformStrip::waveformArea() const
{
    for (auto* child : children)
        if (child != nullptr && child->getName() == "overview")
            return child->getBounds();

    return overviewArea;
}

std::pair<double, double> WaveformStrip::waveformWindow() const
{
    // The lane, by name, because the strip also holds the detail view and taking the
    // first waveform it found took the detail's eight second window instead of the
    // lane's thirty-two bars. The proof then measured drawn marks against the wrong
    // stretch of the track and called four cues two.
    for (auto* child : children)
        if (child != nullptr && child->getName() == "overview")
            if (auto* wave = dynamic_cast<WaveformView*> (child))
                return wave->stripWindow();

    for (auto* child : children)
        if (auto* wave = dynamic_cast<WaveformView*> (child))
            return wave->stripWindow();

    return { 0.0, 0.0 };
}

void WaveformStrip::adopt (juce::Component* component)
{
    if (component == nullptr)
        return;

    addAndMakeVisible (component);
    children.add (component);
}

void WaveformStrip::setSection (const juce::String& text, juce::Colour colour,
                                int bars, int barsDone, double fraction,
                                double positionSecondsToUse)
{
    if (! juce::approximatelyEqual (positionSecondsToUse, trackPositionSeconds))
    {
        trackPositionSeconds = positionSecondsToUse;
        repaint (sectionBandArea);
    }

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

    // The lane carries no text at all: no deck name, no key, no tempo, no MIX IN or MIX
    // OUT row. Everything that used to sit above and below the waveform is on the deck
    // card or in the platter hub, and the height it took goes to the waveform.
    headerArea = {};
    tempoArea = {};
    keyArea = {};
    stateArea = {};
    sectionTextArea = {};
    mixArea = {};

    sectionMeterArea = bounds.removeFromBottom (6);
    bounds.removeFromBottom (2);
    // The band gets its own row above the waveform: the waveform child paints over
    // everything in its own bounds, so a band drawn in the same area is invisible.
    // Eighteen pixels, not thirty-four: the band is a map of the track, and at thirty-four
    // with saturated fills and sixteen pixel capitals it was the loudest thing on the
    // screen, which is not what a map is for.
    sectionBandArea = bounds.removeFromTop (18);
    overviewArea = bounds.removeFromTop (bounds.getHeight());
    bounds.removeFromTop (2);

    for (auto* child : children)
    {
        if (child == nullptr)
            continue;

        const auto id = child->getName();

        if (id == "title")            child->setBounds ({});   // the deck card carries it now
        else if (id == "tempo")       child->setBounds (tempoArea);
        else if (id == "key")         child->setBounds (keyArea);
        else if (id == "state")       child->setBounds (stateArea);
        else if (id == "mixIn" || id == "mixOut") child->setVisible (false);
        else if (id == "overview")    child->setBounds (overviewArea);
        else if (id == "detail")      child->setBounds (bounds);
    }
}

void WaveformStrip::setStripBeats (int beats)
{
    for (auto* child : children)
        if (child != nullptr && child->getName() == "overview")
            if (auto* view = dynamic_cast<WaveformView*> (child))
                view->setStripBeats (beats);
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
juce::Colour colourForSection (int index)
{
    static const juce::Colour palette[] = {
        tokens::colour::sectionCyan, tokens::colour::sectionViolet,
        tokens::colour::sectionCoral, tokens::colour::sectionAmber,
        tokens::colour::sectionGreen, tokens::colour::sectionMagenta,
        tokens::colour::sectionBlue, tokens::colour::sectionNeutral
    };

    return palette[static_cast<size_t> (index) % (sizeof (palette) / sizeof (palette[0]))];
}
}

void WaveformStrip::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    if (getWidth() > 4 && getHeight() > 4)
    {
        tokens::surfaces::panel (g, getLocalBounds(), metrics::radiusPanel);
    }

    // The two lanes are told apart by their own tint rather than by a gap or a letter:
    // deck A sits on the standard well, deck B a step darker, so the block reads as two
    // halves of one waveform without a line between them.
    {
        const bool isSecondDeck = name.containsIgnoreCase ("B");
        const auto lane = overviewArea.toFloat();

        if (! lane.isEmpty())
        {
            g.setColour (isSecondDeck ? colour::surfaceRecess.withAlpha (0.45f)
                                      : juce::Colours::transparentBlack);
            g.fillRoundedRectangle (lane, metrics::radiusMedium);
        }
    }

    // The structure the analyser found, as a band along the top of the lane. Drawn only
    // when there is structure: a track the analyser could not read gets no band rather
    // than an even split that would look like one.
    if (sectionMarks != nullptr && ! sectionMarks->empty()
        && sectionBarSeconds > 0.0 && sectionDuration > 0.0 && ! sectionBandArea.isEmpty())
    {
        auto band = sectionBandArea.toFloat().reduced (1.0f, 0.0f);
        int sectionIndex = 0;

        for (const auto& section : *sectionMarks)
        {
            const double startSeconds = sectionFirstBar + section.startBar * sectionBarSeconds;
            const double endSeconds = sectionFirstBar
                                      + (section.startBar + juce::jmax (1, section.barCount)) * sectionBarSeconds;

            const float x0 = band.getX() + band.getWidth() * static_cast<float> (startSeconds / sectionDuration);
            const float x1 = band.getX() + band.getWidth() * static_cast<float> (endSeconds / sectionDuration);
            // A clear gap between sections is the boundary: the colour changes and the
            // edge is a 2 px break rather than a hairline nobody can see.
            const auto block = juce::Rectangle<float> (x0, band.getY(),
                                                       juce::jmax (1.0f, x1 - x0 - 2.0f), band.getHeight());

            // A tint, not a block: the section colour at a third, with a solid edge
            // along the bottom of the band so the boundary still reads. Saturated fills
            // at full strength turned the lane into a flag banner that pulled the eye off
            // the waveform underneath it.
            const auto tint = colourForSection (sectionIndex);

            g.setColour (tint.withAlpha (0.30f));
            g.fillRoundedRectangle (block, 3.0f);

            g.setColour (tint.withAlpha (0.85f));
            g.fillRect (juce::Rectangle<float> (block.getX(), block.getBottom() - 2.0f,
                                                block.getWidth(), 2.0f));

            // The name and its bar count, small, in the lane's own ink. Drawn only when
            // the whole label fits: a truncated section name is worse than no name, and
            // "BREAK..." on the faceplate was a clipped control by his rule.
            const auto label = section.name.toUpperCase() + " " + juce::String (section.barCount);
            const auto font = juce::Font (juce::FontOptions (9.0f, juce::Font::bold));
            const auto textWidth = juce::GlyphArrangement::getStringWidth (font, label);

            if (block.getWidth() > textWidth + 10.0f)
            {
                g.setColour (tokens::colour::textSecondary);
                g.setFont (font);
                g.drawText (label, block.reduced (5.0f, 0.0f).toNearestInt(),
                            juce::Justification::centredLeft, false);
            }

            ++sectionIndex;
        }

        // Where the deck is on that shape. Two pixels of the band's own ink, with a small
        // cap so it reads against a block of any colour. The cap is clamped inside the
        // band: at the start of a track the mark sits on the band's left edge, and a cap
        // drawn from x - 4 hung four pixels outside it, which reads as a stray tick on the
        // card rather than a mark on the band.
        // The same time base as the blocks above: the analyser's duration, not the
        // deck's, so the mark lands where the sections say it should.
        if (trackPositionSeconds >= 0.0 && sectionDuration > 0.0)
        {
            const auto through = juce::jlimit (0.0, 1.0, trackPositionSeconds / sectionDuration);
            const float x = band.getX() + band.getWidth() * static_cast<float> (through);
            const float capLeft = juce::jlimit (band.getX(),
                                                juce::jmax (band.getX(), band.getRight() - 8.0f),
                                                x - 4.0f);

            g.setColour (tokens::colour::accentSignal);
            g.fillRect (juce::Rectangle<float> (x - 1.0f, band.getY(), 2.0f, band.getHeight()));
            g.fillRect (juce::Rectangle<float> (capLeft, band.getY(), 8.0f, 3.0f));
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
