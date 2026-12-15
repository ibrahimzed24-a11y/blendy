#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace blendy
{

/** A detected musical key, stored as a pitch class plus mode. */
struct KeySignature
{
    int root = -1;              // 0 = C .. 11 = B, -1 = not detected
    bool isMinor = false;
    float confidence = 0.0f;

    // A second key the profiles could not separate from the first. -1 when the
    // answer was clear. Blendy shows both rather than picking one silently.
    int alternativeRoot = -1;
    bool alternativeIsMinor = false;

    bool isValid() const noexcept { return root >= 0; }
    bool isAmbiguous() const noexcept { return root >= 0 && alternativeRoot >= 0; }

    static juce::String nameOf (int rootToUse, bool minor)
    {
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };

        if (rootToUse < 0 || rootToUse > 11)
            return "--";

        return juce::String (names[rootToUse]) + (minor ? " min" : " maj");
    }

    static juce::String camelotOf (int rootToUse, bool minor)
    {
        static const int majorCamelot[] = { 8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1 };
        static const int minorCamelot[] = { 5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10 };

        if (rootToUse < 0 || rootToUse > 11)
            return "--";

        const int number = minor ? minorCamelot[rootToUse] : majorCamelot[rootToUse];
        return juce::String (number) + (minor ? "A" : "B");
    }

    /** "A min", "F# maj" and so on. */
    juce::String name() const
    {
        return isValid() ? nameOf (root, isMinor) : juce::String ("--");
    }

    /** Camelot wheel code, the notation DJs use to match keys. */
    juce::String camelot() const
    {
        return isValid() ? camelotOf (root, isMinor) : juce::String ("--");
    }

    /** The second candidate, when there is one. */
    juce::String alternativeName() const
    {
        return isAmbiguous() ? nameOf (alternativeRoot, alternativeIsMinor) : juce::String();
    }

    juce::String alternativeCamelot() const
    {
        return isAmbiguous() ? camelotOf (alternativeRoot, alternativeIsMinor) : juce::String();
    }

    /** Both candidates when there are two, one when there is one. */
    juce::String detailText() const
    {
        if (! isValid())
            return "--";

        if (! isAmbiguous())
            return name() + "  " + camelot();

        return name() + "  " + camelot() + "  OR  " + alternativeName() + "  " + alternativeCamelot();
    }
};

/** One labelled stretch of a track, in bars from the first downbeat. */
struct SectionMark
{
    juce::String name;
    int startBar = 0;
    int barCount = 0;
};

/** Everything Blendy knows about a loaded track. */
struct TrackInfo
{
    juce::String title;
    juce::String filePath;
    double bpm = 0.0;
    double bpmConfidence = 0.0;
    double firstBeatSeconds = 0.0;   // time of the first detected beat
    int barPhaseBeats = 0;           // which beat of the bar is the downbeat, 0-3
    std::vector<SectionMark> sections;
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

        return key.name() + "  " + key.camelot() + (key.isAmbiguous() ? " *" : "");
    }

    /** Both candidates when the analysis could not separate them. */
    juce::String keyDetailText() const { return key.detailText(); }
};

} // namespace blendy
