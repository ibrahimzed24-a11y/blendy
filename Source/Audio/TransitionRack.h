#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include "DSP/DJFilter.h"
#include "DSP/StereoWidth.h"
#include "DSP/BeatDelay.h"
#include "DSP/WashReverb.h"
#include "DSP/TapeStop.h"
#include "Engine/MacroCurveMapper.h"

namespace blendy
{

/**
    Adapter around the vendored GridTransitionRack DSP.

    Uses the rack's own filter, width, delay, reverb, tape stop and macro curve
    mapper, in the same order and with the same mapping the rack's processor
    uses, and adds nothing except the tanh ceiling the rack also applies.
*/
class TransitionRack
{
public:
    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    void setMode (int modeIndex) noexcept;
    void setDepths (float filter, float delay, float reverb, float width) noexcept;

    /** Processes the outgoing deck's bus in place. macro is 0..1. */
    void process (juce::AudioBuffer<float>& buffer, float macro, double bpm) noexcept;

private:
    ry::dsp::DJFilter djFilter;
    ry::dsp::StereoWidth stereoWidth;
    ry::dsp::BeatDelay beatDelay;
    ry::dsp::WashReverb washReverb;
    ry::dsp::TapeStop tapeStop;

    int mode = 0;
    float filterDepth = 1.0f;
    float delayDepth = 1.0f;
    float reverbDepth = 1.0f;
    float widthDepth = 1.0f;
    bool prepared = false;
};

} // namespace blendy
