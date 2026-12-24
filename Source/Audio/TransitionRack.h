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

    /** How much of the mode's own macro is applied. 1 is the mode as it ships; 0 leaves
        the rack's colour out so a measurement can look at the staged lane alone. */
    void setModeAmount (float amount) noexcept { modeAmount = juce::jlimit (0.0f, 1.0f, amount); }

    /** Staged element removal: the outgoing deck loses its kick, then its bass, then its
        mids, then its highs, each over its own stretch of the transition. progress is
        0..1 across the transition. */
    void processStagesOut (juce::AudioBuffer<float>& buffer, float progress) noexcept;

    /** The same lane, read backwards, for the incoming deck: highs, mids, bass, kick. */
    void processStagesIn (juce::AudioBuffer<float>& buffer, float progress) noexcept;

    /** The handover's tail: the outgoing deck's kick and bass keep playing after the
        crossfader has left them, at the level this gain gives them, and nothing above
        them survives. His rule is sixteen bars of it. */
    void processTailLow (juce::AudioBuffer<float>& buffer, float gain) noexcept;

    /** The four bands' gains at a point in the transition, for the readout and the
        proofs: kick, bass, mids, highs. */
    static void stageGainsOut (float progress, float* gains) noexcept;
    static void stageGainsIn (float progress, float* gains) noexcept;

private:
    void splitBands (juce::AudioBuffer<float>& buffer, int band, float gain) noexcept;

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
    float modeAmount = 1.0f;

    // Three one-pole crossovers, in place and allocation free: below 150 Hz is the kick,
    // 150 to 400 the bass, 400 to 3 kHz the mids, above that the highs. The corners sit
    // where the material a DJ mixes actually divides, and a one-pole corner is gentle
    // enough that the sum of the four bands is the signal that went in.
    static constexpr float kickHz = 150.0f;
    static constexpr float bassHz = 400.0f;
    static constexpr float midHz = 3000.0f;
    float alphaKick = 0.0f, alphaBass = 0.0f, alphaMid = 0.0f;
    float lpKick[2] { 0.0f, 0.0f };
    float lpBass[2] { 0.0f, 0.0f };
    float lpMid[2] { 0.0f, 0.0f };
    float lpKickTail[2] { 0.0f, 0.0f };
    float lpKickTail2[2] { 0.0f, 0.0f };
    float lpBassTail[2] { 0.0f, 0.0f };
    float lpBassTail2[2] { 0.0f, 0.0f };
    float lpKickIn[2] { 0.0f, 0.0f };
    float lpBassIn[2] { 0.0f, 0.0f };
    float lpMidIn[2] { 0.0f, 0.0f };
    double stagedRate = 48000.0;

    bool prepared = false;
};

} // namespace blendy
