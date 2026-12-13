#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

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
    struct Result
    {
        double bpm = 0.0;
        double bpmConfidence = 0.0;
        double firstBeatSeconds = 0.0;
        KeySignature key;
        double analysisSeconds = 0.0;
        int framesAnalysed = 0;
    };

    /** Analyses a decoded track. Safe to call off the message thread. */
    static Result analyse (const juce::AudioBuffer<float>& audio, double sampleRate);
};

} // namespace blendy
