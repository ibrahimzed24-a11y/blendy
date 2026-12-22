#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <functional>

#include "Model/TrackInfo.h"

namespace blendy
{

/**
    On-device musical analysis: tempo, beat phase and key.

    Everything here runs locally on the decoded audio. No network, no model
    download, no database.

    Tempo: spectral-flux onset envelope, autocorrelation over the 60-200 BPM
    lag range with a log-tempo prior to settle the octave, then a comb-filter
    refinement of +/- 2 BPM and a beat-phase search on the final period.

    Key: a chromagram built from the same FFT frames, correlated against the
    Krumhansl-Kessler major and minor profiles over all twelve rotations.
*/
class TrackAnalyzer
{
public:
    /** A labelled stretch of the track, in bars from the first downbeat. */
    struct Section
    {
        juce::String name;
        int startBar = 0;
        int barCount = 0;
    };

    struct Result
    {
        double bpm = 0.0;
        double bpmConfidence = 0.0;
        double firstBeatSeconds = 0.0;
        KeySignature key;
        double analysisSeconds = 0.0;
        int framesAnalysed = 0;

        /** Which beat of the bar carries the downbeat, 0-3. Bar 1 starts at
            firstBeatSeconds + barPhaseBeats x one beat. */
        int barPhaseBeats = 0;

        /** Labelled sections in bar order. Empty when the track is too short. */
        std::vector<Section> sections;

        /** Whether the analyser read a structure it is willing to name. When this is
            false, sections holds one band with no name: one honest neutral stretch is
            better than a confident wrong label. */
        /** The mean RMS of every four-bar block, in order. Printed so a label can be
            traced to the energy it was given rather than argued about. */
        std::vector<double> blockRms;

        bool sectionConfident = false;
        double strongestNovelty = 0.0;
        int strongBoundaries = 0;
    };

    /** Analyses a decoded track. Safe to call off the message thread.

        onProgress is called with a fraction between 0 and 1 as the work goes, and once
        with 1.0 at the end. It is called from the analysing thread, so a caller that
        draws it has to hand it to the message thread itself. Without it the deck has no
        number to show, which is why the state line falls back to plain ANALYSING. */
    static Result analyse (const juce::AudioBuffer<float>& audio, double sampleRate,
                           std::function<void (float)> onProgress = {});

    /** His rule, from the DJ app he ordered this rebuild of: the analysis pass
        generates the hot cues, the first on the first beat and then one every
        sixteen beats. No manual step, no per-track input. */
    static constexpr int autoCueEveryBeats = 16;

    /** Cue times in seconds: the first on the first beat, then one every sixteen
        beats, up to maxCues and never past the end of the track. Empty when the
        analysis found no tempo, so a track with no beat gets no cues rather than
        a cue at zero. */
    static std::vector<double> autoCuePoints (const Result& result, double durationSeconds, int maxCues);

    /** A generated hot cue: where it is, and the section it marks. The section name is
        empty for a cue that fills a pad no section start claimed. */
    struct AutoCue
    {
        double seconds = -1.0;
        juce::String section;
    };

    /** Section starts first, in track order, one pad each; the longest sections win
        when there are more sections than pads. Pads left over are filled from the
        sixteen-beat grid, skipping any that would land within two beats of a section
        cue. Every cue sits on the track's own grid. */
    static std::vector<AutoCue> autoCuePointsForSections (const Result& result, double durationSeconds,
                                                          int maxCues);

    /** What the audio is doing at a cue, measured rather than assumed. */
    struct CueOnset
    {
        /** Signed distance in milliseconds to the strongest onset peak within a
            quarter of a second: negative when that peak comes before the cue. */
        double nearestMs = 0.0;

        /** That peak over the median onset around it. Around 1.0 means the music is
            flat there and there is no beat to land on, which a real track does in a
            breakdown; a cue cannot be blamed for a beat that is not playing. */
        double ratio = 0.0;

        bool found = false;
    };

    /** For each cue, the strongest onset near it and how far off it is. This is how
        a cue is shown to sit on a beat independently of the arithmetic that placed
        it, and how a cue over a quiet stretch is told apart from a cue that missed. */
    static std::vector<CueOnset> cueOnsets (const juce::AudioBuffer<float>& audio, double sampleRate,
                                            const std::vector<double>& cues);
};

} // namespace blendy
