#include "PreviewWell.h"

#include "Tokens.h"

#include <cmath>

namespace blendy
{

using namespace tokens;

PreviewWell::PreviewWell()
{
    setInterceptsMouseClicks (false, false);
}

void PreviewWell::setEntry (const LibraryEntry* entry)
{
    if (entry == nullptr)
    {
        title = artist = bpm = key = duration = length = {};
        peaks.clear();
        repaint();
        return;
    }

    title = entry->title;
    artist = entry->artist.isNotEmpty() ? entry->artist : entry->folder;
    bpm = entry->analysed ? entry->bpmText() : juce::String ("--");
    key = entry->analysed ? entry->keyText() : juce::String ("--");
    duration = entry->analysed ? entry->durationText() : juce::String ("--");
    length = entry->analysed ? juce::String (static_cast<int> (peaks.size())) : juce::String();

    peaks.clear();

    if (! entry->overviewMax.empty())
    {
        // One bar per pixel column, taking the loudest sample in each bucket so
        // a quiet passage still reads as quiet without losing the transients.
        const int columns = 240;
        peaks.reserve (static_cast<size_t> (columns));
        const auto total = static_cast<int> (entry->overviewMax.size());

        for (int i = 0; i < columns; ++i)
        {
            const int from = i * total / columns;
            const int to = juce::jmax (from + 1, (i + 1) * total / columns);
            float peak = 0.0f;

            for (int s = from; s < to && s < total; ++s)
                peak = juce::jmax (peak, std::abs (entry->overviewMax[static_cast<size_t> (s)]));

            peaks.push_back (peak);
        }
    }

    repaint();
}

void PreviewWell::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds();

    g.setColour (colour::surfaceWell);
    g.fillRoundedRectangle (bounds.toFloat(), metrics::radiusSmall);
    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.toFloat().reduced (0.5f), metrics::radiusSmall, 1.0f);

    auto inner = bounds.reduced (metrics::space2);

    // Given one line's height, the well says one line: the caption and the artist used
    // to be drawn past its own bottom edge and landed on the search field below.
    const bool oneLine = bounds.getHeight() < 44;

    if (oneLine)
    {
        g.setColour (title.isEmpty() ? colour::textTertiary : colour::textPrimary);
        g.setFont (type::body());
        g.drawText (title.isEmpty() ? juce::String ("NOTHING PICKED") : title, inner,
                    juce::Justification::centredLeft, true);
        return;
    }

    g.setColour (colour::textTertiary);
    g.setFont (type::label());
    g.drawText ("SELECTED", inner.removeFromTop (12), juce::Justification::centredLeft, false);

    if (title.isEmpty())
    {
        g.setColour (colour::textTertiary);
        g.setFont (type::label());
        g.drawText ("NOTHING PICKED", inner, juce::Justification::centred, false);
        return;
    }

    g.setColour (colour::textPrimary);
    g.setFont (type::title());
    g.drawText (title, inner.removeFromTop (18), juce::Justification::centredLeft, true);

    g.setColour (colour::textSecondary);
    g.setFont (type::label());
    g.drawText (artist, inner.removeFromTop (14), juce::Justification::centredLeft, true);

    auto numbers = inner.removeFromTop (14);
    g.setFont (type::numericSm());
    g.setColour (colour::textSecondary);
    g.drawText (bpm, numbers.removeFromLeft (numbers.getWidth() / 2), juce::Justification::centredLeft, false);
    g.setColour (colour::accentSignal);
    g.drawText (key, numbers, juce::Justification::centredRight, false);

    if (peaks.empty())
        return;

    auto wave = inner.removeFromBottom (juce::jmax (24, inner.getHeight() - 12)).reduced (0, metrics::space1);
    const auto mid = static_cast<float> (wave.getCentreY());
    const float half = wave.getHeight() * 0.5f;
    const int columns = juce::jmin (static_cast<int> (peaks.size()), wave.getWidth());

    g.setColour (colour::wavePlayed.withAlpha (0.85f));

    for (int i = 0; i < columns; ++i)
    {
        const auto peak = peaks[static_cast<size_t> (i * static_cast<int> (peaks.size()) / juce::jmax (1, columns))];
        const float h = juce::jmax (1.0f, peak * half);
        g.fillRect (static_cast<float> (wave.getX() + i), mid - h, 1.0f, h * 2.0f);
    }

    g.setColour (colour::textTertiary);
    g.setFont (type::numericSm());
    g.drawText (duration, inner.removeFromBottom (14), juce::Justification::centredRight, false);
}

} // namespace blendy
