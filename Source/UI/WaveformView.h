#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Model/TrackInfo.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace blendy
{

/**
    The deck's waveform well: a zoomed window that follows the playhead, with the
    whole track on a strip along the bottom of the same well.

    The window is what a DJ beat-matches on; the strip is where he is in the
    track, with the cue points and the loop marked on it. Clicking or dragging on
    either area seeks. The wheel zooms the window between two and thirty seconds.

    It never computes musical time itself: the position and the beat grid come
    from the engine.
*/
class WaveformView final : public juce::Component
{
public:
    static constexpr int numCueMarkers = 8;

    WaveformView();

    void setPeaks (std::shared_ptr<const std::vector<float>> minValues,
                   std::shared_ptr<const std::vector<float>> maxValues,
                   std::shared_ptr<const std::vector<float>> lowValues = nullptr,
                   std::shared_ptr<const std::vector<float>> midValues = nullptr,
                   std::shared_ptr<const std::vector<float>> highValues = nullptr);

    void setTiming (double bpm, double firstBeatSeconds, double durationSeconds);

    /** Which beat of the bar is the downbeat, and the labelled sections. Bar 1
        starts at firstBeatSeconds + barPhaseBeats x one beat, and every bar number
        and section band on screen comes from that. */
    void setBarPhase (int beats);
    void setSections (std::shared_ptr<const std::vector<SectionMark>> newSections);
    void setPositionProvider (std::function<double()> provider);

    /** A click at a fraction of the width, down the same path a real click takes. */
    void clickSeek (double fraction)
    {
        // The vertical detail window reads its position down the height, so a click
        // at a fraction has to travel down it, not across it.
        const auto area = getLocalBounds().toFloat();
        const auto f = static_cast<float> (juce::jlimit (0.0, 1.0, fraction));

        seekFromPoint (vertical ? juce::Point<float> (area.getCentreX(), area.getY() + area.getHeight() * f)
                                : juce::Point<float> (area.getX() + area.getWidth() * f, area.getCentreY()));
    }

    void setCues (const std::array<double, numCueMarkers>& cueSeconds);

    /** The colour each cue mark is drawn in: its section's colour, or the neutral
        accent for a cue he set by hand. */
    void setCueColours (const std::array<juce::Colour, numCueMarkers>& newColours);
    void setLoop (bool active, double startSeconds, double endSeconds);

    /** Where the zoomed window sits inside this component, for a proof that measures
        what is drawn in it. */
    juce::Rectangle<float> windowAreaForProof() const { return windowArea(); }

    /** The stretch of the track the detail window is showing, in seconds. */
    std::pair<double, double> visibleWindow() const
    {
        const double here = positionProvider != nullptr ? positionProvider() : 0.0;
        const double from = windowStartFor (here);

        return { from, from + windowLength() };
    }

    /** The stretch of the track the beat lane is showing, in seconds, computed the same
        way the paint computes it. The lane is measured in beats, not in the detail
        window's zoom, and the two are different rulers on the same track: a proof that
        scans the lane for cue marks and measures against the detail window reported two
        cues paired out of four drawn, with the rest of the marks it found being the
        section band. One computation, used by the paint and by any proof. */
    std::pair<double, double> stripWindow() const
    {
        const double beatForWindow = bpm > 0.0 ? 60.0 / bpm : 0.0;
        const double length = beatForWindow > 0.0 ? stripBeats * beatForWindow : duration;
        const double here = positionProvider != nullptr ? positionProvider() : 0.0;
        const double from = juce::jlimit (0.0, juce::jmax (0.0, duration - length),
                                         here - length * playheadFraction);

        return { from, from + length };
    }

    /** The queue's manual mix-out point for this track, drawn on the strip so the
        handover is visible without the queue panel. */
    void setMixOut (bool active, double seconds);

    /** Whether the outgoing deck has a mix point marked. */
    bool isMixOutActive() const noexcept { return mixOutActive; }
    void setZoomSeconds (double seconds);

    /** How many beats one lane shows, centred on its own playhead. Both lanes are given
        the same count, so a bar occupies the same width in each whatever the track length
        or the tempo: beat nought of each grid sits on the same column when the two are in
        phase, and drift shows as a horizontal offset. */
    void setStripBeats (int beats);

    /** Where the playhead sits across the lane, as a fraction of its width: 0.5 puts
        it in the middle, 0.34 a third in from the left. His reference keeps the
        playhead at a third and scrolls the track under it, and both lanes put it at the
        same x, so bar n of one deck lands on the same column as bar n of the other. The
        paint and the proof both read this, so they cannot disagree. */
    void setPlayheadFraction (double fraction)
    {
        playheadFraction = juce::jlimit (0.1, 0.9, fraction);
    }

    /** 0 = frequency bands, 1 = a single outline. */
    /** The reference draws its detailed waveform vertically, time running down, so
        the two decks' detail views sit side by side in the middle of the mixer. */
    void setVertical (bool shouldBeVertical) { vertical = shouldBeVertical; }
    bool isVertical() const noexcept { return vertical; }

    /** The whole-track band on its own: the deck's overview. */
    void setOverviewOnly (bool shouldBeOverviewOnly) { overviewOnly = shouldBeOverviewOnly; }

    /** The zoomed window on its own: the tall vertical detail beside the jog. */
    void setDetailOnly (bool shouldBeDetailOnly) { detailOnly = shouldBeDetailOnly; }

    void setWaveformStyle (int style);
    /** Colour presets, so the waveform can be read on any screen. */
    void setColourScheme (int scheme);
    void setGridVisible (bool visible);
    double getZoomSeconds() const noexcept { return zoomSeconds; }

    void setEmptyMessage (const juce::String& message);
    void setErrorMessage (const juce::String& message);

    void paint (juce::Graphics&) override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Called with a position in seconds when the user clicks or drags. */
    std::function<void (double)> onSeek;

private:
    juce::Rectangle<float> windowArea() const;
    juce::Rectangle<float> stripArea() const;
    double windowStartFor (double position) const;
    double windowLength() const;
    void seekFromPoint (juce::Point<float> point);

    std::shared_ptr<const std::vector<SectionMark>> sections;
    std::array<juce::Colour, numCueMarkers> cueColours;
    std::shared_ptr<const std::vector<float>> peaksMin;
    std::shared_ptr<const std::vector<float>> peaksMax;
    std::shared_ptr<const std::vector<float>> bandLow;
    std::shared_ptr<const std::vector<float>> bandMid;
    std::shared_ptr<const std::vector<float>> bandHigh;
    std::function<double()> positionProvider;
    double playheadFraction = 0.5;

    std::array<double, numCueMarkers> cues {};
    bool loopActive = false;
    double loopStart = 0.0;
    double loopEnd = 0.0;

    bool mixOutActive = false;
    double mixOutSeconds = 0.0;

    double bpm = 0.0;
    double firstBeat = 0.0;
    int barPhase = 0;
    double duration = 0.0;
    double zoomSeconds = 8.0;
    int stripBeats = 128;   // thirty-two bars at four beats
    bool vertical = true;
    bool overviewOnly = false;
    bool detailOnly = false;
    int waveformStyle = 0;
    int colourScheme = 0;
    bool gridVisible = true;

    juce::String emptyMessage { "DROP A TRACK OR PRESS LOAD" };
    juce::String errorMessage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformView)
};

} // namespace blendy
