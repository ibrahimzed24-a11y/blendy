#include "UI/WaveformView.h"

#include "UI/Tokens.h"

namespace blendy
{

using namespace tokens;

WaveformView::WaveformView()
{
    setOpaque (true);
}

void WaveformView::setPeaks (std::shared_ptr<const std::vector<float>> minValues,
                             std::shared_ptr<const std::vector<float>> maxValues)
{
    peaksMin = std::move (minValues);
    peaksMax = std::move (maxValues);
    repaint();
}

void WaveformView::setTiming (double newBpm, double firstBeatSeconds, double durationSeconds)
{
    bpm = newBpm;
    firstBeat = firstBeatSeconds;
    duration = durationSeconds;
    repaint();
}

void WaveformView::setPositionProvider (std::function<double()> provider)
{
    positionProvider = std::move (provider);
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

void WaveformView::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.setColour (colour::surfaceWell);
    g.fillRoundedRectangle (bounds, metrics::radiusMedium);
    g.setColour (colour::lineHairline);
    g.drawRoundedRectangle (bounds.reduced (0.5f), metrics::radiusMedium, 1.0f);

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
            g.fillRect (juce::Rectangle<float> (1.0f, well.getHeight()).withX (x));
        }

        g.setColour (errorMessage.isNotEmpty() ? colour::stateError : colour::textTertiary);
        g.setFont (type::label());
        g.drawText (errorMessage.isNotEmpty() ? errorMessage : emptyMessage,
                    inner.reduced (0.0f, inner.getHeight() * 0.18f),
                    juce::Justification::centred, false);
        return;
    }

    const double position = positionProvider != nullptr ? positionProvider() : 0.0;
    const float progress = duration > 0.0
                             ? static_cast<float> (juce::jlimit (0.0, 1.0, position / duration))
                             : 0.0f;

    // Beat grid, drawn under the peaks.
    if (bpm > 0.0)
    {
        const double beatSeconds = 60.0 / bpm;
        int beatIndex = 0;

        for (double t = firstBeat; t < duration; t += beatSeconds, ++beatIndex)
        {
            const float x = inner.getX() + inner.getWidth() * static_cast<float> (t / duration);
            const bool downbeat = (beatIndex % 4) == 0;
            g.setColour (downbeat ? colour::waveGridDownbeat : colour::waveGrid);
            g.fillRect (juce::Rectangle<float> (1.0f, inner.getHeight()).withX (x));
        }
    }

    // Peaks.
    const int numPeaks = static_cast<int> (peaksMin->size());
    const float midY = inner.getCentreY();
    const float halfHeight = inner.getHeight() * 0.46f;

    for (int x = 0; x < static_cast<int> (inner.getWidth()); ++x)
    {
        const int bucket = juce::jlimit (0, numPeaks - 1,
                                         static_cast<int> ((*peaksMin).size() * x / juce::jmax (1.0f, inner.getWidth())));
        const float lo = (*peaksMin)[static_cast<size_t> (bucket)];
        const float hi = (*peaksMax)[static_cast<size_t> (bucket)];

        const float played = (static_cast<float> (x) / juce::jmax (1.0f, inner.getWidth()));
        g.setColour (played <= progress ? colour::wavePlayed : colour::waveUnplayed);

        const float top = midY - hi * halfHeight;
        const float bottom = midY - lo * halfHeight;
        g.fillRect (juce::Rectangle<float> (static_cast<float> (x) + inner.getX(), top,
                                            1.0f, juce::jmax (1.0f, bottom - top)));
    }

    // Playhead.
    const float playheadX = inner.getX() + inner.getWidth() * progress;
    g.setColour (colour::accentSignal);
    g.fillRect (juce::Rectangle<float> (1.0f, inner.getHeight()).withX (playheadX));
}

} // namespace blendy
