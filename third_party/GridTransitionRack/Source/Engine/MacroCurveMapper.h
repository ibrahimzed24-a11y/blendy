#pragma once

#include <algorithm>
#include <cmath>

namespace ry::engine
{

enum class TransitionMode : int
{
    FilterWash = 0,
    EchoOut = 1,
    TapeDrop = 2,
    BassSwap = 3,
    ClubTension = 4
};

struct MacroTargets
{
    float hpfCutoffHz { 20.0f };
    float lpfCutoffHz { 20000.0f };
    float filterResonance { 0.707f };
    float stereoWidth { 1.0f };
    bool monoBass { false };
    float delayWet { 0.0f };
    float delayFeedback { 0.35f };
    float delaySubdivision { 0.5f }; // 0.5 = 1/8 note
    float reverbWet { 0.0f };
    bool tapeStopEngaged { false };
};

class MacroCurveMapper
{
public:
    static MacroTargets evaluate (float macro,
                                  TransitionMode mode,
                                  float filterDepth,
                                  float delayDepth,
                                  float reverbDepth,
                                  float widthDepth,
                                  bool manualTapeStop) noexcept
    {
        MacroTargets out;
        const float m = std::clamp (macro, 0.0f, 1.0f);
        const float expM = m * m;
        const float smoothM = m * m * (3.0f - 2.0f * m);

        switch (mode)
        {
            case TransitionMode::FilterWash:
            {
                const float f = std::clamp (expM * filterDepth, 0.0f, 1.0f);
                out.hpfCutoffHz = 20.0f * std::pow (160.0f, f); // 20 Hz -> 3200 Hz
                out.filterResonance = 0.707f + 1.4f * std::sin (f * 3.14159265f);
                out.reverbWet = std::clamp (smoothM * 0.65f * reverbDepth, 0.0f, 0.85f);
                out.delayWet = std::clamp (expM * 0.35f * delayDepth, 0.0f, 0.70f);
                out.stereoWidth = 1.0f - 0.55f * m * widthDepth;
                out.monoBass = (m > 0.05f);
                break;
            }

            case TransitionMode::EchoOut:
            {
                const float f = std::clamp (m * 0.7f * filterDepth, 0.0f, 1.0f);
                out.hpfCutoffHz = 20.0f * std::pow (70.0f, f); // 20 Hz -> 1400 Hz
                out.delayWet = std::clamp (smoothM * 0.75f * delayDepth, 0.0f, 0.85f);
                out.delayFeedback = 0.45f + 0.35f * m;
                out.delaySubdivision = 0.75f; // 1/8 dotted
                out.reverbWet = std::clamp (expM * 0.40f * reverbDepth, 0.0f, 0.75f);
                out.stereoWidth = 1.0f + 0.25f * m * widthDepth;
                break;
            }

            case TransitionMode::TapeDrop:
            {
                const float f = std::clamp (m * 0.5f * filterDepth, 0.0f, 1.0f);
                out.lpfCutoffHz = 20000.0f * std::pow (0.15f, f); // 20 kHz -> 3 kHz
                out.reverbWet = std::clamp (m * 0.30f * reverbDepth, 0.0f, 0.60f);
                out.stereoWidth = 1.0f - 0.40f * m * widthDepth;
                out.tapeStopEngaged = (m >= 0.78f);
                break;
            }

            case TransitionMode::BassSwap:
            {
                const float f = std::clamp (smoothM * filterDepth, 0.0f, 1.0f);
                out.hpfCutoffHz = 20.0f * std::pow (12.5f, f); // Clean 20 Hz -> 250 Hz sub removal
                out.filterResonance = 0.85f;
                out.monoBass = true;
                out.stereoWidth = 1.0f - 0.30f * m * widthDepth;
                out.delayWet = std::clamp (expM * 0.25f * delayDepth, 0.0f, 0.50f);
                break;
            }

            case TransitionMode::ClubTension:
            {
                const float f = std::clamp (expM * filterDepth, 0.0f, 1.0f);
                out.hpfCutoffHz = 20.0f * std::pow (110.0f, f); // 20 Hz -> 2200 Hz
                out.filterResonance = 0.707f + 1.8f * m;
                out.delayWet = std::clamp (smoothM * 0.50f * delayDepth, 0.0f, 0.80f);
                out.delayFeedback = 0.55f + 0.25f * m;
                out.reverbWet = std::clamp (smoothM * 0.75f * reverbDepth, 0.0f, 0.90f);
                out.stereoWidth = 1.0f - 0.75f * m * widthDepth; // Narrow to build club tension
                out.monoBass = true;
                break;
            }
        }

        if (manualTapeStop)
            out.tapeStopEngaged = true;

        return out;
    }
};

} // namespace ry::engine
