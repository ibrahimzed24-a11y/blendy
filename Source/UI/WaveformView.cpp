#include "UI/WaveformView.h"

#include <utility>
#include <vector>

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

namespace
{
constexpr float stripHeight = 26.0f;
constexpr float barGutter = 24.0f;   // the bar numbers sit down the left edge
constexpr float stripGap = 4.0f;
constexpr double minZoomSeconds = 2.0;
constexpr double maxZoomSeconds = 30.0;
} // namespace

WaveformView::WaveformView()
{
    setOpaque (true);
    cues.fill (-1.0);
    cueColours.fill (tokens::colour::accentDim);
}

void WaveformView::setPeaks (std::shared_ptr<const std::vector<float>> minValues,
                             std::shared_ptr<const std::vector<float>> maxValues,
                             std::shared_ptr<const std::vector<float>> lowValues,
                             std::shared_ptr<const std::vector<float>> midValues,
                             std::shared_ptr<const std::vector<float>> highValues)
{
    peaksMin = std::move (minValues);
    peaksMax = std::move (maxValues);
    bandLow = std::move (lowValues);
    bandMid = std::move (midValues);
    bandHigh = std::move (highValues);
    repaint();
}

void WaveformView::setTiming (double newBpm, double firstBeatSeconds, double durationSeconds)
{
    bpm = newBpm;
    firstBeat = firstBeatSeconds;
    duration = durationSeconds;
    repaint();
}

void WaveformView::setBarPhase (int beats)
{
    barPhase = juce::jlimit (0, 3, beats);
    repaint();
}

void WaveformView::setSections (std::shared_ptr<const std::vector<SectionMark>> newSections)
{
    sections = std::move (newSections);
    repaint();
}

void WaveformView::setPositionProvider (std::function<double()> provider)
{
    positionProvider = std::move (provider);
}

void WaveformView::setCueColours (const std::array<juce::Colour, numCueMarkers>& newColours)
{
    cueColours = newColours;
    repaint();
}

void WaveformView::setCues (const std::array<double, numCueMarkers>& cueSeconds)
{
    cues = cueSeconds;
}

void WaveformView::setLoop (bool active, double startSeconds, double endSeconds)
{
    loopActive = active;
    loopStart = startSeconds;
    loopEnd = endSeconds;
}

void WaveformView::setMixOut (bool active, double seconds)
{
    if (mixOutActive == active && mixOutSeconds == seconds)
        return;

    mixOutActive = active;
    mixOutSeconds = seconds;
    repaint();
}

void WaveformView::setStripBeats (int beats)
{
    if (stripBeats == beats)
        return;

    stripBeats = juce::jlimit (4, 1024, beats);
    repaint();
}

void WaveformView::setZoomSeconds (double seconds)
{
    zoomSeconds = juce::jlimit (minZoomSeconds, maxZoomSeconds, seconds);
    repaint();
}

void WaveformView::setWaveformStyle (int style)
{
    waveformStyle = juce::jlimit (0, 2, style);
    repaint();
}

void WaveformView::setColourScheme (int scheme)
{
    colourScheme = juce::jlimit (0, 2, scheme);
    repaint();
}

void WaveformView::setGridVisible (bool visible)
{
    gridVisible = visible;
    repaint();
}

void WaveformView::setEmptyMessage (const juce::String& message)
{
    emptyMessage = message;
    errorMessage.clear();
    repaint();
}

void WaveformView::setErrorMessage (const juce::String& message)
{
    errorMessage = message;
    repaint();
}

juce::Rectangle<float> WaveformView::windowArea() const
{
    auto inner = getLocalBounds().toFloat().reduced (1.0f);

    if (overviewOnly)
        return {};

    if (! detailOnly)
        inner.removeFromTop (stripHeight + stripGap);

    inner.removeFromLeft (vertical ? barGutter : 0);
    return inner;
}

juce::Rectangle<float> WaveformView::stripArea() const
{
    auto inner = getLocalBounds().toFloat().reduced (1.0f);

    if (detailOnly)
        return {};

    return overviewOnly ? inner : inner.removeFromTop (stripHeight);
}

double WaveformView::windowLength() const
{
    return juce::jlimit (minZoomSeconds, juce::jmax (minZoomSeconds, duration), zoomSeconds);
}

double WaveformView::windowStartFor (double position) const
{
    const double length = windowLength();

    if (duration <= length)
        return 0.0;

    return juce::jlimit (0.0, duration - length, position - length * playheadFraction);
}

void WaveformView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    // The lane is a well cut into the ground: the deepest step, with the stripes sunk
    // into it and a dark rim on the outside, so it reads as recessed rather than laid on.
    g.setColour (colour::surfaceWell);
    g.fillRoundedRectangle (bounds, metrics::radiusMedium);
    tokens::surfaces::stripes (g, getLocalBounds(), metrics::radiusMedium, 6, colour::surfaceRecess);
    g.setColour (colour::surfaceRecess);
    g.drawRoundedRectangle (bounds.reduced (0.5f), metrics::radiusMedium, 1.0f);
    g.setColour (colour::lineHighlight.withAlpha (0.25f));
    g.drawRoundedRectangle (bounds.reduced (1.5f), metrics::radiusMedium - 1.0f, 1.0f);

    const auto inner = bounds.reduced (1.0f);

    if (peaksMin == nullptr || peaksMax == nullptr || peaksMin->empty() || duration <= 0.0)
    {
        // Empty state, drawn rather than left blank: a centre line and a bar grid
        // hint at what will appear, and a hairline frame keeps the well from
        // reading as a hole in the faceplate.
        const auto well = inner.reduced (1.0f);

        g.setColour (colour::lineHairline);
        g.drawRect (well, 1.0f);

        g.setColour (colour::lineStrong.withAlpha (0.35f));
        g.fillRect (juce::Rectangle<float> (well.getWidth(), 1.0f).withCentre (well.getCentre()));

        const int bars = 8;
        for (int i = 1; i < bars; ++i)
        {
            const float x = well.getX() + well.getWidth() * static_cast<float> (i) / bars;
            g.setColour (colour::lineHairline.withAlpha (0.6f));
            g.fillRect (juce::Rectangle<float> (x, well.getY(), 1.0f, well.getHeight()));
        }

        g.setColour (errorMessage.isNotEmpty() ? colour::stateError : colour::textTertiary);
        g.setFont (type::label());
        g.drawText (errorMessage.isNotEmpty() ? errorMessage : emptyMessage,
                    inner.reduced (0.0f, inner.getHeight() * 0.18f),
                    juce::Justification::centred, false);
        return;
    }

    const double position = positionProvider != nullptr ? positionProvider() : 0.0;
    const int numPeaks = static_cast<int> (peaksMin->size());

    const auto window = windowArea();
    const auto strip = stripArea();

    const double length = windowLength();
    const double start = windowStartFor (position);
    const double end = juce::jmin (duration, start + length);

    struct Band
    {
        const std::vector<float>* values;
        juce::Colour colour;
    };

    // Three presets, each with a low, mid and high colour. The first is the theme's own
    // wave: white at the bass, greys above it, no hue at all, which is how Gate 31 draws
    // its own waveform and how the screen keeps its colour for two controls.
    struct Scheme
    {
        juce::Colour low, mid, high;
    };

    static const Scheme schemes[3] = {
        { tokens::colour::bandBass, tokens::colour::bandMid, tokens::colour::bandHigh },
        { juce::Colour (0xff3f7bff), juce::Colour (0xff41d6c3), juce::Colour (0xffd9f2ff) },
        { juce::Colour (0xffe8ebef), juce::Colour (0xffa9b1bb), juce::Colour (0xff6f7782) }
    };

    const auto& scheme = schemes[juce::jlimit (0, 2, colourScheme)];

    // Drawn back to front: the highs sit furthest out, the bass sits at the centre,
    // so the shape reads as a frequency stack rather than one flat colour.
    // Drawn from the centre outwards, each band filling only the ring the previous one
    // left: the bass at the core, the mids above it, the highs at the tip. Drawing each
    // band over the whole envelope let the bass hide the mids, so the picture read as
    // orange on grey instead of three legible bands.
    std::array<Band, 3> bandArray {{
        { bandLow.get(),  scheme.low },    // low, at the core
        { bandMid.get(),  scheme.mid },    // mid, the ring above it
        { bandHigh.get(), scheme.high }    // high, at the tip
    }};

    const bool haveBands = waveformStyle == 0
                           && bandLow != nullptr && bandMid != nullptr && bandHigh != nullptr
                           && bandLow->size() == bandMid->size() && bandLow->size() == bandHigh->size();
    const std::array<Band, 3>* bands = haveBands ? &bandArray : nullptr;

    auto drawPeaks = [&] (juce::Rectangle<float> area, double from, double to)
    {
        const int columns = static_cast<int> (area.getWidth());

        if (columns <= 0 || to <= from)
            return;

        const float midY = area.getCentreY();
        const float halfHeight = area.getHeight() * 0.46f;
        const double span = to - from;

        // The lane fills the way his does: the track's own loudest peak is scaled to the
        // height of the band, so a quiet master still reads as a waveform instead of a
        // row of spikes. The gain is capped at three so a track that is almost silent
        // shows as almost silent rather than as noise turned up.
        float loudest = 0.0f;

        for (const auto value : *peaksMax)
            loudest = juce::jmax (loudest, std::abs (value));

        const float loudestLow = [&]
        {
            float lowest = 0.0f;

            for (const auto value : *peaksMin)
                lowest = juce::jmax (lowest, std::abs (value));

            return lowest;
        }();

        loudest = juce::jmax (loudest, loudestLow);
        const float displayGain = juce::jlimit (1.0f, 3.0f, 0.92f / juce::jmax (0.02f, loudest));

        for (int x = 0; x < columns; ++x)
        {
            const double t0 = from + span * x / columns;
            const double t1 = from + span * (x + 1) / columns;

            const int b0 = juce::jlimit (0, numPeaks - 1, static_cast<int> (t0 / duration * numPeaks));
            const int b1 = juce::jlimit (0, numPeaks - 1, static_cast<int> (t1 / duration * numPeaks));

            float lo = 0.0f, hi = 0.0f;
            for (int b = b0; b <= b1; ++b)
            {
                lo = juce::jmin (lo, (*peaksMin)[static_cast<size_t> (b)]);
                hi = juce::jmax (hi, (*peaksMax)[static_cast<size_t> (b)]);
            }

            const bool played = t0 <= position;
            const float x0 = area.getX() + static_cast<float> (x);

            hi = juce::jlimit (-1.0f, 1.0f, hi * displayGain);
            lo = juce::jlimit (-1.0f, 1.0f, lo * displayGain);

            // Symmetric about the centre line, the way his reference draws it. The
            // recorded minima are not the mirror of the maxima on every master, and using
            // them put the whole shape above the line with the bass band along the bottom
            // edge instead of at the core.
            const float reach = juce::jmax (std::abs (hi), std::abs (lo));
            const float top = midY - reach * halfHeight;
            const float bottom = midY + reach * halfHeight;
            const float height = juce::jmax (1.0f, bottom - top);

            // Gate 31 draws its waveform as vertical bars, not a filled shape: a cyan
            // body with coral above it and blue below. The third style is the old filled
            // envelope, kept because it is a setting a person can choose.
            if (waveformStyle == 2)
            {
                g.setColour (played ? colour::wavePlayed.withAlpha (0.55f) : colour::waveUnplayed);
                g.fillRect (juce::Rectangle<float> (x0, top, 1.0f, height));
                continue;
            }

            // Every column, not every fourth: the reference draws a solid shape, and a
            // bar every four pixels left the lane reading as a comb with gaps in it. A
            // three pixel bar on a one pixel stride overlaps its neighbour, so the
            // envelope closes up without any of the peaks being smoothed away.
            const float barWidth = 3.0f;

            if (bands == nullptr)
            {
                g.setColour ((waveformStyle == 1 ? colour::waveBody : colour::wavePlayed)
                                 .withAlpha (played ? 1.0f : 0.5f));
                g.fillRect (juce::Rectangle<float> (x0, top, barWidth, height));
                continue;
            }

            // The body: the whole envelope, dim, so a bar has mass between the bands.
            g.setColour ((played ? colour::wavePlayed : colour::waveUnplayed)
                             .withAlpha (played ? 0.32f : 0.22f));
            g.fillRect (juce::Rectangle<float> (x0, top, barWidth, height));

            // Colour by frequency band, widest first: the highs sit at the tips, the bass
            // at the core, so a bass drop or a hat break is legible as colour, not shape.
            {
                // The djay reading of a waveform: the whole envelope is the mid band's
                // cyan, the bass is a coral core inside it, and the highs are a violet tip
                // over the last third. Nesting the raw band heights let a strong bass fill
                // the bar and hide the mids, which read as orange on grey.
                const float alpha = played ? 1.0f : 0.45f;

                float bassPeak = 0.0f, highPeak = 0.0f;

                for (int b = b0; b <= b1; ++b)
                {
                    bassPeak = juce::jmax (bassPeak, (*bandLow.get())[static_cast<size_t> (b)]);
                    highPeak = juce::jmax (highPeak, (*bandHigh.get())[static_cast<size_t> (b)]);
                }

                // Shares, not raw band heights: the core keeps the inner 40% of the bar,
                // the mids own the band above it, the highs own the outer 38%. A bass-heavy
                // track cannot fill the bar with coral and hide the other two.
                const float bodyH = hi * halfHeight;
                const float coreH = juce::jmin (bassPeak, hi * 0.40f) * halfHeight;
                const float tipH = juce::jlimit (hi * 0.62f, hi, juce::jmax (highPeak, hi * 0.62f))
                                   * halfHeight;

                g.setColour (scheme.mid.withAlpha (alpha));
                g.fillRect (juce::Rectangle<float> (x0, midY - bodyH, barWidth, bodyH * 2.0f));

                if (coreH > 0.5f)
                {
                    g.setColour (scheme.low.withAlpha (alpha));
                    g.fillRect (juce::Rectangle<float> (x0, midY - coreH, barWidth, coreH * 2.0f));
                }

                if (bodyH - tipH > 0.5f)
                {
                    g.setColour (scheme.high.withAlpha (alpha));
                    g.fillRect (juce::Rectangle<float> (x0, midY - bodyH, barWidth,
                                                        (bodyH - tipH) * 2.0f));
                }
            }
        }
    };

    auto drawPeaksVertical = [&] (juce::Rectangle<float> area, double from, double to)
    {
        const int rows = static_cast<int> (area.getHeight());

        if (rows <= 0 || to <= from)
            return;

        const float midX = area.getCentreX();
        const float halfWidth = area.getWidth() * 0.46f;
        const double span = to - from;

        for (int y = 0; y < rows; ++y)
        {
            const double t0 = from + span * y / rows;
            const double t1 = from + span * (y + 1) / rows;

            const int b0 = juce::jlimit (0, numPeaks - 1, static_cast<int> (t0 / duration * numPeaks));
            const int b1 = juce::jlimit (0, numPeaks - 1, static_cast<int> (t1 / duration * numPeaks));

            float lo = 0.0f, hi = 0.0f;
            for (int b = b0; b <= b1; ++b)
            {
                lo = juce::jmin (lo, (*peaksMin)[static_cast<size_t> (b)]);
                hi = juce::jmax (hi, (*peaksMax)[static_cast<size_t> (b)]);
            }

            const bool played = t0 <= position;
            const float y0 = area.getY() + static_cast<float> (y);

            g.setColour (played ? colour::wavePlayed.withAlpha (0.55f) : colour::waveUnplayed);

            const float left = midX + lo * halfWidth;
            const float right = midX + hi * halfWidth;
            g.fillRect (juce::Rectangle<float> (left, y0, juce::jmax (1.0f, right - left), 1.0f));

            if (bands != nullptr)
            {
                const float alpha = played ? 1.0f : 0.35f;

                for (const auto& band : *bands)
                {
                    float bandPeak = 0.0f;

                    for (int b = b0; b <= b1; ++b)
                        bandPeak = juce::jmax (bandPeak, (*band.values)[static_cast<size_t> (b)]);

                    const float w = juce::jmin (hi, bandPeak) * halfWidth;

                    if (w <= 0.5f)
                        continue;

                    g.setColour (band.colour.withAlpha (alpha));
                    g.fillRect (juce::Rectangle<float> (midX - w, y0, w * 2.0f, 1.0f));
                }
            }
        }
    };

    // ---- zoomed window ---------------------------------------------------
    if (! window.isEmpty() && vertical)
    {
        // Time runs down the box, the way the reference draws it: the two decks'
        // detail views then stand side by side in the middle of the mixer.
        g.saveState();
        g.reduceClipRegion (window.toNearestInt());

        auto timeToY = [&] (double t)
        {
            return window.getY() + window.getHeight() * static_cast<float> ((t - start) / (end - start));
        };

        if (loopActive && loopEnd > loopStart)
        {
            const float y1 = timeToY (loopStart);
            const float y2 = timeToY (loopEnd);
            g.setColour (colour::accentSignal.withAlpha (0.08f));
            g.fillRect (juce::Rectangle<float> (window.getX(), y1, window.getWidth(),
                                                juce::jmax (1.0f, y2 - y1)));
        }

        drawPeaksVertical (window, start, end);

        std::vector<std::pair<float, int>> barLabels;

        if (bpm > 0.0 && gridVisible)
        {
            const double beatSeconds = 60.0 / bpm;
            const int firstIndex = static_cast<int> (std::floor ((start - firstBeat) / beatSeconds));

            for (int beat = juce::jmax (0, firstIndex); ; ++beat)
            {
                const double t = firstBeat + beat * beatSeconds;

                if (t > end)
                    break;

                if (t < start)
                    continue;

                const float y = timeToY (t);
                const int beatInBar = ((beat - barPhase) % 4 + 4) % 4;

                if (beatInBar == 0)
                {
                    const int bar = (beat - barPhase) / 4;

                    if ((bar % 2) != 0)
                    {
                        const float barHeight = window.getHeight()
                                                * static_cast<float> ((4.0 * beatSeconds) / (end - start));
                        g.setColour (colour::textPrimary.withAlpha (0.012f));
                        g.fillRect (juce::Rectangle<float> (window.getX(), y, window.getWidth(), barHeight));
                    }

                    g.setColour (colour::waveGridDownbeat.withAlpha (0.45f));
                    g.fillRect (juce::Rectangle<float> (window.getX(), y, window.getWidth(), 1.0f));
                    barLabels.emplace_back (y, bar + 1);
                }
                else
                {
                    g.setColour (colour::waveGrid.withAlpha (0.22f));
                    g.fillRect (juce::Rectangle<float> (window.getX(), y, window.getWidth(), 1.0f));
                }
            }
        }

        for (int pad = 0; pad < numCueMarkers; ++pad)
        {
            const double cue = cues[static_cast<size_t> (pad)];

            if (cue < start || cue > end)
                continue;

            // Whole pixels, not a fractional rectangle: an antialiased mark is a blend
            // of the mark and whatever is behind it, and then neither the position nor
            // the colour can be read back out of the picture exactly.
            g.setColour (cueColours[static_cast<size_t> (pad)]);
            g.fillRect (juce::Rectangle<int> (juce::roundToInt (window.getX()),
                                              juce::roundToInt (timeToY (cue)),
                                              juce::roundToInt (window.getWidth()), 1));
        }

        if (position >= start && position <= end)
        {
            g.setColour (colour::accentSignal);
            g.fillRect (juce::Rectangle<float> (window.getX(), timeToY (position), window.getWidth(), 2.0f));
        }

        g.restoreState();

        // The numbers live in the gutter, outside the clip.
        g.setFont (juce::Font (juce::FontOptions (9.0f)));

        for (const auto& label : barLabels)
        {
            if (label.first < window.getY() + 6.0f || label.first > window.getBottom() - 2.0f)
                continue;

            g.setColour (colour::textSecondary.withAlpha (0.85f));
            g.drawText (juce::String (label.second),
                        juce::Rectangle<float> (window.getX() - barGutter, label.first - 6.0f,
                                                barGutter - 4.0f, 12.0f),
                        juce::Justification::centredRight, false);
        }
    }
    else if (! window.isEmpty())
    {
        // The window is the instrument: it gets the beat grid, the loop, the cue
        // lines and a centred playhead.
        g.saveState();
        g.reduceClipRegion (window.toNearestInt());

        if (loopActive && loopEnd > loopStart)
        {
            const float x1 = window.getX() + window.getWidth() * static_cast<float> ((loopStart - start) / (end - start));
            const float x2 = window.getX() + window.getWidth() * static_cast<float> ((loopEnd - start) / (end - start));
            g.setColour (colour::accentSignal.withAlpha (0.08f));
            g.fillRect (juce::Rectangle<float> (x1, window.getY(), juce::jmax (1.0f, x2 - x1), window.getHeight()));
        }

        drawPeaks (window, start, end);

        // The grid goes on top of the waveform: drawn underneath it, the peaks cover
        // it completely, which is why the beatgrid could not be seen.
        if (bpm > 0.0 && gridVisible)
        {
            const double beatSeconds = 60.0 / bpm;
            const int firstIndex = static_cast<int> (std::floor ((start - firstBeat) / beatSeconds));

            for (int beat = juce::jmax (0, firstIndex); ; ++beat)
            {
                const double t = firstBeat + beat * beatSeconds;

                if (t > end)
                    break;

                if (t < start)
                    continue;

                const float x = window.getX() + window.getWidth() * static_cast<float> ((t - start) / (end - start));
                const int beatInBar = ((beat - barPhase) % 4 + 4) % 4;
                const bool downbeat = beatInBar == 0;
                const float barWidthPx = window.getWidth()
                                         * static_cast<float> ((4.0 * beatSeconds) / (end - start));

                // Bars are what a DJ counts in, so they carry the weight: a solid
                // line, with the beats between them faint enough to read the groove
                // through. Every other bar is shaded, so four bars are countable at a
                // glance without counting lines.
                if (downbeat)
                {
                    const int bar = (beat - barPhase) / 4;

                    if ((bar % 2) != 0)
                    {
                        const float barWidth = window.getWidth()
                                               * static_cast<float> ((4.0 * beatSeconds) / (end - start));
                        g.setColour (colour::textPrimary.withAlpha (0.012f));
                        g.fillRect (juce::Rectangle<float> (x, window.getY(), barWidth, window.getHeight()));
                    }

                    // A bar line is a reference, not the loudest thing on screen: the
                    // playhead stays the brightest mark in the well.
                    g.setColour (colour::waveGridDownbeat.withAlpha (0.45f));
                    g.fillRect (juce::Rectangle<float> (x, window.getY(), 1.0f, window.getHeight()));

                    // The bar number, the way a DJ counts: printed at the bar line,
                    // small enough not to fight the waveform. Not when the bars are closer
                    // together than the number is wide: the deck's small display shows the
                    // whole track, and a hundred numbers across it is a grey smear.
                    if (window.getWidth() > 120.0f && barWidthPx > 18.0f)
                    {
                        // A small white box with the bar number in it, sat on the floor of
                        // the lane: a ruler mark, not a label.
                        const auto box = juce::Rectangle<float> (x + 1.0f, window.getBottom() - 12.0f, 14.0f, 10.0f);

                        g.setColour (colour::textPrimary.withAlpha (0.92f));
                        g.fillRoundedRectangle (box, 2.0f);
                        g.setColour (colour::textInverse);
                        g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(),
                                                                  8.0f, juce::Font::plain)));
                        g.drawText (juce::String (bar + 1), box, juce::Justification::centred, false);
                    }
                }
                else if (barWidthPx > 6.0f)
                {
                    g.setColour (colour::waveGrid.withAlpha (0.22f));
                    g.fillRect (juce::Rectangle<float> (x, window.getY(), 1.0f, window.getHeight()));
                }
            }
        }

        int lastBadgeX = -1000;

        for (int pad = 0; pad < numCueMarkers; ++pad)
        {
            const double cue = cues[static_cast<size_t> (pad)];

            if (cue < start || cue > end)
                continue;

            // A cue at the very start of the window lands on the well's own edge, where
            // the border and the clipping can eat it: the mark is kept one pixel inside,
            // which is a whole pixel of the picture and nothing to the ear.
            const float x = window.getX() + window.getWidth() * static_cast<float> ((cue - start) / (end - start));
            const int markX = juce::jlimit (juce::roundToInt (window.getX()) + 1,
                                            juce::roundToInt (window.getRight()) - 1,
                                            juce::roundToInt (x));

            const auto cueColour = cueColours[static_cast<size_t> (pad)];

            g.setColour (cueColour);
            g.fillRect (juce::Rectangle<int> (markX, juce::roundToInt (window.getY()),
                                              1, juce::roundToInt (window.getHeight())));

            // The pad's own number on the mark, in the pad's own colour: a cue he can see
            // but cannot name is a cue he has to hunt for on the pads. It sits at the top
            // of the lane so it never covers the music under it, and the deck's small
            // display carries the same mark, so the two read as one track.
            // Only where the badges have room between them. A track with twenty cues put
            // twenty numbers in a row and the lane read as a scale rather than as music;
            // the marks themselves stay, the number is dropped where it would collide.
            const bool roomForBadge = (markX - lastBadgeX) >= 20;

            if (window.getHeight() > 22.0f && roomForBadge)
            {
                lastBadgeX = markX;

                const auto badge = juce::Rectangle<float> (static_cast<float> (markX) + 1.0f,
                                                           window.getY() + 1.0f, 9.0f, 8.0f);

                g.setColour (cueColour);
                g.fillRoundedRectangle (badge, 2.0f);
                g.setColour (juce::Colours::black.withAlpha (0.85f));
                g.setFont (juce::Font (juce::FontOptions (7.0f, juce::Font::bold)));
                g.drawText (juce::String (pad + 1), badge, juce::Justification::centred, false);
            }
        }

        if (position >= start && position <= end)
        {
            const float x = window.getX() + window.getWidth() * static_cast<float> ((position - start) / (end - start));
            g.setColour (colour::accentSignal);
            g.fillRect (juce::Rectangle<float> (x, window.getY(), 1.0f, window.getHeight()));
        }

        g.restoreState();
    }

    // ---- whole-track strip ----------------------------------------------
    if (! strip.isEmpty())
    {
        // A window around this deck's own playhead, in beats rather than in seconds. Both
        // lanes show the same number of beats, so a bar is the same width in each and two
        // grids in phase line up column for column, whatever the tracks' lengths.
        // The lane's own window, from the one function that computes it, so what is
        // drawn and what a proof measures against it cannot be two different rulers.
        const auto laneWindow = stripWindow();
        const double windowStart = laneWindow.first;
        const double windowLength = laneWindow.second - laneWindow.first;
        const double timeline = juce::jmax (1.0e-6, windowLength);

        g.setColour (colour::lineHairline);
        g.fillRect (juce::Rectangle<float> (inner.getX(), strip.getBottom() + stripGap * 0.5f, inner.getWidth(), 1.0f));

        drawPeaks (strip, windowStart, windowStart + windowLength);

        // The beat grid across the lane, so a match can be seen rather than heard: a beat
        // is a hairline, a bar is stronger, every fourth bar stronger still. Thin and
        // quiet, drawn over the waveform, because the waveform is still the subject.
        if (bpm > 0.0 && gridVisible && strip.getWidth() > 8.0f)
        {
            const double beatSeconds = 60.0 / bpm;
            const auto timeToX = [&] (double t)
            {
                return strip.getX() + strip.getWidth() * static_cast<float> ((t - windowStart) / timeline);
            };

            for (int beat = 0; ; ++beat)
            {
                const double t = firstBeat + beat * beatSeconds;

                if (t > windowStart + windowLength)
                    break;

                if (t < windowStart)
                    continue;

                const int beatInBar = ((beat - barPhase) % 4 + 4) % 4;
                const float x = timeToX (t);

                if (beatInBar == 0)
                {
                    const int bar = (beat - barPhase) / 4;
                    const bool phrase = (bar % 4) == 0;

                    g.setColour (colour::waveGridDownbeat.withAlpha (phrase ? 0.55f : 0.32f));
                    g.fillRect (juce::Rectangle<float> (x, strip.getY(), phrase ? 1.5f : 1.0f,
                                                        strip.getHeight()));
                }
                else
                {
                    g.setColour (colour::waveGrid.withAlpha (0.16f));
                    g.fillRect (juce::Rectangle<float> (x, strip.getY(), 1.0f, strip.getHeight()));
                }
            }
        }

        // Named, coloured section bands across the whole track: where the intro
        // ends, where the drop lands, and how many bars each stretch runs for.
        if (sections != nullptr && bpm > 0.0 && windowLength > 0.0 && strip.getWidth() > 120.0f)
        {
            const double beatSeconds = 60.0 / bpm;
            const double barSeconds = 4.0 * beatSeconds;

            for (const auto& section : *sections)
            {
                const double from = firstBeat + (barPhase + section.startBar * 4) * beatSeconds;
                const double to = from + section.barCount * barSeconds;

                if (to <= windowStart || from >= windowStart + windowLength)
                    continue;

                const float x1 = strip.getX() + strip.getWidth() * static_cast<float> ((juce::jmax (windowStart, from) - windowStart) / timeline);
                const float x2 = strip.getX() + strip.getWidth() * static_cast<float> ((juce::jmin (windowStart + windowLength, to) - windowStart) / timeline);
                const float width = juce::jmax (1.0f, x2 - x1);

                juce::Colour band (0xff3a6ea5);

                band = tokens::sectionColour (section.name);

                g.setColour (band.withAlpha (0.55f));
                g.fillRect (juce::Rectangle<float> (x1, strip.getY(), width, 4.0f));

                if (width > 46.0f)
                {
                    g.setColour (colour::textPrimary.withAlpha (0.9f));
                    g.setFont (juce::Font (juce::FontOptions (9.0f)));
                    g.drawText (section.name + " " + juce::String (section.barCount),
                                juce::Rectangle<float> (x1 + 3.0f, strip.getY() + 4.0f, width - 4.0f, strip.getHeight() - 4.0f),
                                juce::Justification::centredLeft, false);
                }
            }

            // A track the analyser found no boundaries in is one unbroken stretch, and that
            // is what the row should say. Leaving it blank made a short loop look like a
            // track whose analysis had failed.
            if (sections->empty())
            {
                g.setColour (colour::lineHighlight.withAlpha (0.22f));
                g.fillRect (juce::Rectangle<float> (strip.getX(), strip.getY(), strip.getWidth(), 4.0f));
            }
        }

        if (loopActive && loopEnd > loopStart)
        {
            const float x1 = strip.getX() + strip.getWidth() * static_cast<float> ((loopStart - windowStart) / timeline);
            const float x2 = strip.getX() + strip.getWidth() * static_cast<float> ((loopEnd - windowStart) / timeline);
            g.setColour (colour::accentSignal.withAlpha (0.25f));
            g.fillRect (juce::Rectangle<float> (x1, strip.getY(), juce::jmax (1.0f, x2 - x1), strip.getHeight()));
        }

        for (int pad = 0; pad < numCueMarkers; ++pad)
        {
            const double cue = cues[static_cast<size_t> (pad)];

            if (cue < windowStart || cue > windowStart + windowLength)
                continue;

            const float x = strip.getX() + strip.getWidth() * static_cast<float> ((cue - windowStart) / timeline);
            const int markX = juce::jlimit (juce::roundToInt (strip.getX()) + 1,
                                            juce::roundToInt (strip.getRight()) - 1,
                                            juce::roundToInt (x));

            // A cue is a line down the whole lane, the way a DJ reads a hot cue: the tick
            // it used to draw was five pixels at the top of the strip, under the section
            // band, and a capture showed it was not visible at all.
            g.setColour (cueColours[static_cast<size_t> (pad)]);
            const int markTop = juce::roundToInt (strip.getY());
            const int markBottom = juce::roundToInt (strip.getBottom());
            g.fillRect (juce::Rectangle<int> (markX, markTop, 2, juce::jmax (2, markBottom - markTop)));

            // A small flag at the head, so a cue can be told from the beat grid at a glance.
            juce::Path flag;
            flag.addTriangle (static_cast<float> (markX), static_cast<float> (markTop),
                              static_cast<float> (markX + 7), static_cast<float> (markTop),
                              static_cast<float> (markX), static_cast<float> (markTop + 6));
            g.fillPath (flag);
        }

        // The queue's mix-out: a hand-set handover point, drawn in the warning
        // colour with a flag so it cannot be mistaken for a cue tick.
        if (mixOutActive && mixOutSeconds > 0.0 && mixOutSeconds <= duration)
        {
            const float x = strip.getX() + strip.getWidth() * static_cast<float> ((mixOutSeconds - windowStart) / timeline);

            g.setColour (colour::stateWarn);
            g.fillRect (juce::Rectangle<float> (x - 1.0f, strip.getY(), 2.0f, strip.getHeight()));

            juce::Path flag;
            flag.addTriangle (x - 4.0f, strip.getY(), x + 4.0f, strip.getY(), x, strip.getY() + 6.0f);
            g.fillPath (flag);
        }

        // The part of the track the window is showing.
        if (duration > length)
        {
            const float x1 = strip.getX() + strip.getWidth() * static_cast<float> ((start - windowStart) / timeline);
            const float x2 = strip.getX() + strip.getWidth() * static_cast<float> ((end - windowStart) / timeline);
            g.setColour (colour::lineStrong);
            g.drawRect (juce::Rectangle<float> (x1, strip.getY(), juce::jmax (1.0f, x2 - x1), strip.getHeight()), 1.0f);
        }

        const float playheadX = strip.getX() + strip.getWidth() * static_cast<float> (juce::jlimit (0.0, 1.0, (position - windowStart) / timeline));
        g.setColour (colour::accentSignal);
        g.fillRect (juce::Rectangle<float> (playheadX, strip.getY(), 2.0f, strip.getHeight()));
    }
}

void WaveformView::seekFromPoint (juce::Point<float> point)
{
    if (onSeek == nullptr || duration <= 0.0)
        return;

    if (stripArea().contains (point))
    {
        onSeek (juce::jlimit (0.0, duration, duration * (point.getX() - stripArea().getX()) / juce::jmax (1.0f, stripArea().getWidth())));
        return;
    }

    const auto window = windowArea();
    const double start = windowStartFor (positionProvider != nullptr ? positionProvider() : 0.0);
    const double fraction = vertical
        ? juce::jlimit (0.0, 1.0, static_cast<double> (point.getY() - window.getY())
                                     / juce::jmax (1.0, static_cast<double> (window.getHeight())))
        : juce::jlimit (0.0, 1.0, static_cast<double> (point.getX() - window.getX())
                                     / juce::jmax (1.0, static_cast<double> (window.getWidth())));

    onSeek (juce::jlimit (0.0, duration, start + windowLength() * fraction));
}

void WaveformView::mouseDown (const juce::MouseEvent& event)
{
    seekFromPoint (event.position);
}

void WaveformView::mouseDrag (const juce::MouseEvent& event)
{
    seekFromPoint (event.position);
}

void WaveformView::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    const double factor = wheel.deltaY > 0.0f ? 1.25 : 0.8;
    setZoomSeconds (zoomSeconds * factor);
}

} // namespace blendy
