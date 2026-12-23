#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

#include "Model/TrackInfo.h"

namespace blendy
{

/**
    One deck's waveform, across the whole window.

    The deck card underneath holds the transport, the jog, the pads and the EQ; the
    waveform is the thing a DJ reads, so it gets the width and the height and the card
    compresses around it. This strip owns nothing of its own: the deck hands it the
    components it must lay out, so the deck keeps one copy of the waveform, its labels
    and its cues, and there is no second source of truth to drift.
*/
class WaveformStrip final : public juce::Component
{
public:
    explicit WaveformStrip (juce::String deckName);

    /** Takes a component from the deck and lays it out here. The deck keeps the
        pointer and keeps calling it; only the position changes hands. */
    void adopt (juce::Component* component);

    /** The section the playhead is in, as the strip draws it: the name and bars left
        in the section's colour, and the bar meter under it. */
    void setSection (const juce::String& text, juce::Colour colour,
                     int bars, int barsDone, double fraction,
                     double positionSeconds = -1.0);

    /** The structure the analyser found, drawn as a band along the top of the lane: one
        block per section in that section's colour, with its name where there is room.
        Empty means the analyser found no structure, and then nothing is drawn rather
        than an even split that would look like structure. */
    void setSections (std::shared_ptr<const std::vector<SectionMark>> sections,
                      double firstBarSeconds, double barSeconds, double durationSeconds);

    /** How many beats one lane shows, forwarded to the waveform. */
    void setStripBeats (int beats);

    /** The section meter's own state, for a proof to read instead of a picture. */
    juce::String sectionMeterState() const;

    /** Where the waveform itself sits inside this strip. A proof that scans the strip for
        cue marks has to know the waveform's own rectangle: the deck's coordinates and the
        strip's are not the same space, and the difference is what made the cue proof report
        zero marks on a deck with seven cues on it. */
    juce::Rectangle<int> waveformArea() const;

    /** The stretch of the track the waveform is showing, from the component that draws it,
        so a proof's expected positions and the drawn positions come from one source. */
    std::pair<double, double> waveformWindow() const;

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    juce::String name;
    juce::Array<juce::Component*> children;

    juce::Rectangle<int> headerArea;
    juce::Rectangle<int> tempoArea;
    juce::Rectangle<int> keyArea;
    juce::Rectangle<int> stateArea;
    juce::Rectangle<int> sectionTextArea;
    juce::Rectangle<int> sectionMeterArea;
    juce::Rectangle<int> overviewArea;
    juce::Rectangle<int> sectionBandArea;
    juce::Rectangle<int> mixArea;

    std::shared_ptr<const std::vector<SectionMark>> sectionMarks;
    double sectionFirstBar = 0.0;
    double sectionBarSeconds = 0.0;
    double sectionDuration = 0.0;

    juce::String sectionText;
    juce::Colour sectionTint;
    int sectionBars = 0;
    int sectionBarsDone = 0;
    double sectionFraction = 0.0;

    // Where the deck is in the track, in seconds, for the mark on the structure band: the
    // band shows the song's shape, and without a mark on it a DJ can see the drop coming
    // but not how far away it is. Seconds, not a fraction: the band's blocks are placed by
    // the analyser's own duration, and a fraction worked out from the deck's duration put
    // the mark about a second and a half to the right of where the sections said it was.
    double trackPositionSeconds = -1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformStrip)
};

} // namespace blendy
