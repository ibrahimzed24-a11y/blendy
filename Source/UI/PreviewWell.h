#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "../Library/LibraryModel.h"

namespace blendy
{

/**
    The well beside the library tabs.

    It shows the row the user has selected: the name, the numbers a DJ reads
    before loading, and the whole-track waveform as a picture. It holds no
    transport of its own, because a preview button that played nothing would be
    a lie about what the app can do.
*/
class PreviewWell : public juce::Component
{
public:
    PreviewWell();

    /** Point the well at a row, or at nothing when the selection is cleared. */
    void setEntry (const LibraryEntry* entry);

    void paint (juce::Graphics& g) override;

private:
    juce::String title, artist, bpm, key, duration, length;
    std::vector<float> peaks;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PreviewWell)
};

} // namespace blendy
