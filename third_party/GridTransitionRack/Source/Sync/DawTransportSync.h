#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <cmath>

namespace ry::sync
{

struct TransportSnapshot
{
    double bpm { 128.0 };
    double ppqPosition { 0.0 };
    bool isPlaying { false };
    float autoProgress { 0.0f }; // 0.0 -> 1.0 during quantized auto-transition
    bool autoActive { false };
    bool waitingForQuantize { false };
};

/**
 * Lock-free DAW transport reader & quantized 4/8/16-beat auto-transition state machine.
 * Runs exclusively on the audio thread.
 */
class DawTransportSync
{
public:
    void prepare (double newSampleRate) noexcept
    {
        sampleRate = (newSampleRate > 0.0) ? newSampleRate : 44100.0;
        reset();
    }

    void reset() noexcept
    {
        state = State::Idle;
        startPpq = 0.0;
        targetPpq = 0.0;
        fallbackPpq = 0.0;
        lastProgress = 0.0f;
    }

    void requestAutoTrigger (int beatsLength) noexcept
    {
        requestedLengthBeats = std::max (1, beatsLength);
        if (state == State::Idle)
            state = State::Armed;
        else
            state = State::Idle; // Pressing again cancels cleanly
    }

    TransportSnapshot processBlock (juce::AudioPlayHead* playHead, int numSamples) noexcept
    {
        TransportSnapshot snap;

        if (playHead != nullptr)
        {
            if (auto pos = playHead->getPosition())
            {
                if (auto bpmVal = pos->getBpm())
                    snap.bpm = std::clamp (*bpmVal, 40.0, 240.0);

                snap.isPlaying = pos->getIsPlaying();

                if (auto ppqVal = pos->getPpqPosition())
                {
                    snap.ppqPosition = *ppqVal;
                    hasDawPpq = true;
                }
                else
                {
                    hasDawPpq = false;
                }
            }
        }

        // Fallback internal clock when DAW is stopped or standalone
        if (! snap.isPlaying || ! hasDawPpq)
        {
            const double beatsPerSecond = snap.bpm / 60.0;
            fallbackPpq += (static_cast<double> (numSamples) / sampleRate) * beatsPerSecond;
            snap.ppqPosition = fallbackPpq;
        }
        else
        {
            fallbackPpq = snap.ppqPosition;
        }

        // Quantized state machine
        switch (state)
        {
            case State::Idle:
                lastProgress = 0.0f;
                break;

            case State::Armed:
            {
                // Quantize start to the very next whole beat boundary
                const double nextBeat = std::ceil (snap.ppqPosition - 1e-6);
                targetPpq = nextBeat;
                startPpq = nextBeat;
                state = State::WaitingForBeat;
                snap.waitingForQuantize = true;
                break;
            }

            case State::WaitingForBeat:
                if (snap.ppqPosition >= targetPpq)
                {
                    state = State::Running;
                    snap.autoActive = true;
                    const double elapsed = snap.ppqPosition - startPpq;
                    lastProgress = static_cast<float> (std::clamp (elapsed / static_cast<double> (requestedLengthBeats), 0.0, 1.0));
                    snap.autoProgress = lastProgress;
                }
                else
                {
                    snap.waitingForQuantize = true;
                }
                break;

            case State::Running:
            {
                const double elapsed = snap.ppqPosition - startPpq;
                if (elapsed >= static_cast<double> (requestedLengthBeats) || elapsed < -0.5)
                {
                    state = State::Idle;
                    lastProgress = 0.0f;
                    snap.autoActive = false;
                    snap.autoProgress = 0.0f;
                }
                else
                {
                    lastProgress = static_cast<float> (std::clamp (elapsed / static_cast<double> (requestedLengthBeats), 0.0, 1.0));
                    snap.autoActive = true;
                    snap.autoProgress = lastProgress;
                }
                break;
            }
        }

        return snap;
    }

private:
    enum class State { Idle, Armed, WaitingForBeat, Running };

    double sampleRate { 44100.0 };
    bool hasDawPpq { false };
    State state { State::Idle };
    int requestedLengthBeats { 8 };
    double startPpq { 0.0 };
    double targetPpq { 0.0 };
    double fallbackPpq { 0.0 };
    float lastProgress { 0.0f };
};

} // namespace ry::sync
