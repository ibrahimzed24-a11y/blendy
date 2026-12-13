#pragma once

#include <juce_core/juce_core.h>

namespace blendy
{

/** A detected musical key, stored as a pitch class plus mode. */
struct KeySignature
{
    int root = -1;              // 0 = C .. 11 = B, -1 = not detected
    bool isMinor = false;
    float confidence = 0.0f;

    bool isValid() const noexcept { return root >= 0; }

    /** "A min", "F# maj" and so on. */
    juce::String name() const
    {
        if (! isValid())
            return "--";

        static const char* names[] = { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[root]) + (isMinor ? " min" : " maj");
    }

    /** Camelot wheel code, the notation DJs use to match keys. */
    juce::String camelot() const
    {
        if (! isValid())
            return "--";

        static const int majorCamelot[] = { 8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1 };
        static const int minorCamelot[] = { 5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10 };

        const int number = isMinor ? minorCamelot[root] : majorCamelot[root];
        return juce::String (number) + (isMinor ? "A" : "B");
    }
};

/** Everything Blendy knows about a loaded track. */
struct TrackInfo
{
    juce::String title;
    juce::String filePath;
    double bpm = 0.0;
    double bpmConfidence = 0.0;
    double firstBeatSeconds = 0.0;   // time of the first detected beat
    KeySignature key;
    double durationSeconds = 0.0;
    double sampleRate = 0.0;
    int numChannels = 0;

    bool isLoaded() const noexcept { return durationSeconds > 0.0; }

    juce::String bpmText() const
    {
        return bpm > 0.0 ? juce::String (bpm, 1) : juce::String ("--");
    }

    juce::String keyText() const
    {
        if (! key.isValid())
            return "--";

        return key.name() + "  " + key.camelot();
    }
};

} // namespace blendy
