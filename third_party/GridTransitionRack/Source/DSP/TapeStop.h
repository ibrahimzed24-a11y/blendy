#pragma once

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace ry::dsp
{

/**
 * Zero-click Tape Stop / Vinyl Brake using a circular buffer + 4-point Hermite interpolation
 * and a 15 ms equal-power crossfade back to live audio on release.
 */
class TapeStop
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = (spec.sampleRate > 0.0) ? spec.sampleRate : 44100.0;
        bufferSize = static_cast<size_t> (sampleRate * 4.0) + 16;
        bufL.assign (bufferSize, 0.0f);
        bufR.assign (bufferSize, 0.0f);

        stopDurationSamples = static_cast<float> (sampleRate * 0.45); // ~1 beat at 133 BPM
        releaseFadeSamples  = std::max (1, static_cast<int> (sampleRate * 0.015)); // 15 ms crossfade
        reset();
    }

    void reset() noexcept
    {
        std::fill (bufL.begin(), bufL.end(), 0.0f);
        std::fill (bufR.begin(), bufR.end(), 0.0f);
        writePos = 0;
        readPos = 0.0;
        phase = Phase::Bypass;
        stopElapsed = 0.0f;
        fadeCounter = 0;
        lastSampleL = 0.0f;
        lastSampleR = 0.0f;
    }

    void setEngaged (bool shouldEngage, double bpm) noexcept
    {
        const double beatSec = 60.0 / std::clamp (bpm, 40.0, 240.0);
        stopDurationSamples = static_cast<float> (beatSec * 0.75 * sampleRate); // 3/4 beat brake

        if (shouldEngage && (phase == Phase::Bypass || phase == Phase::Releasing))
        {
            phase = Phase::Stopping;
            readPos = static_cast<double> (writePos);
            stopElapsed = 0.0f;
        }
        else if (! shouldEngage && (phase == Phase::Stopping || phase == Phase::Stopped))
        {
            phase = Phase::Releasing;
            fadeCounter = 0;
        }
    }

    void process (juce::AudioBuffer<float>& buffer) noexcept
    {
        if (bufferSize < 16 || buffer.getNumChannels() == 0)
            return;

        const int numChannels = buffer.getNumChannels();
        const int numSamples = buffer.getNumSamples();
        float* chL = buffer.getWritePointer (0);
        float* chR = (numChannels > 1) ? buffer.getWritePointer (1) : chL;

        for (int i = 0; i < numSamples; ++i)
        {
            const float liveL = chL[i];
            const float liveR = chR[i];

            // Always record live input into circular buffer
            bufL[writePos] = liveL;
            bufR[writePos] = liveR;

            float outL = liveL;
            float outR = liveR;

            switch (phase)
            {
                case Phase::Bypass:
                    break;

                case Phase::Stopping:
                {
                    const float t = std::clamp (stopElapsed / stopDurationSamples, 0.0f, 1.0f);
                    const float speed = std::max (0.0f, 1.0f - (t * t));

                    outL = interpolateHermite (bufL, readPos) * (1.0f - 0.15f * t);
                    outR = interpolateHermite (bufR, readPos) * (1.0f - 0.15f * t);

                    readPos += static_cast<double> (speed);
                    while (readPos >= static_cast<double> (bufferSize))
                        readPos -= static_cast<double> (bufferSize);

                    stopElapsed += 1.0f;
                    if (t >= 1.0f)
                        phase = Phase::Stopped;

                    lastSampleL = outL;
                    lastSampleR = outR;
                    break;
                }

                case Phase::Stopped:
                    // Gentle exponential decay to silence while held
                    lastSampleL *= 0.998f;
                    lastSampleR *= 0.998f;
                    outL = lastSampleL;
                    outR = lastSampleR;
                    break;

                case Phase::Releasing:
                {
                    const float alpha = static_cast<float> (fadeCounter) / static_cast<float> (releaseFadeSamples);
                    outL = lastSampleL * (1.0f - alpha) + liveL * alpha;
                    outR = lastSampleR * (1.0f - alpha) + liveR * alpha;

                    ++fadeCounter;
                    if (fadeCounter >= releaseFadeSamples)
                        phase = Phase::Bypass;
                    break;
                }
            }

            writePos = (writePos + 1) % bufferSize;
            chL[i] = outL;
            if (numChannels > 1)
                chR[i] = outR;
        }
    }

private:
    float interpolateHermite (const std::vector<float>& buf, double pos) const noexcept
    {
        const size_t i1 = static_cast<size_t> (pos) % bufferSize;
        const size_t i0 = (i1 + bufferSize - 1) % bufferSize;
        const size_t i2 = (i1 + 1) % bufferSize;
        const size_t i3 = (i1 + 2) % bufferSize;

        const float frac = static_cast<float> (pos - std::floor (pos));
        const float y0 = buf[i0], y1 = buf[i1], y2 = buf[i2], y3 = buf[i3];

        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);

        return ((c3 * frac + c2) * frac + c1) * frac + c0;
    }

    enum class Phase { Bypass, Stopping, Stopped, Releasing };

    double sampleRate { 44100.0 };
    std::vector<float> bufL, bufR;
    size_t bufferSize { 0 };
    size_t writePos { 0 };
    double readPos { 0.0 };

    Phase phase { Phase::Bypass };
    float stopDurationSamples { 20000.0f };
    float stopElapsed { 0.0f };
    int releaseFadeSamples { 660 };
    int fadeCounter { 0 };
    float lastSampleL { 0.0f }, lastSampleR { 0.0f };
};

} // namespace ry::dsp
