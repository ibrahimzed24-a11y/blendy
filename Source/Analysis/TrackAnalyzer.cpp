#include "Analysis/TrackAnalyzer.h"

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace blendy
{

namespace
{

constexpr int fftOrder = 10;                 // 1024 sample frames
constexpr int fftSize  = 1 << fftOrder;
constexpr int hopSize  = 256;                // ~172 frames per second at 44.1 kHz
constexpr double minBpm = 60.0;
constexpr double maxBpm = 200.0;

inline double bpmToLag (double bpm, double sampleRate)
{
    return (60.0 / bpm) * sampleRate / hopSize;
}

inline double lagToBpm (double lag, double sampleRate)
{
    return 60.0 * sampleRate / (lag * hopSize);
}

/** Mild preference for the 90-150 BPM region where most dance music sits. */
inline double tempoPrior (double bpm)
{
    const double octaves = std::log2 (bpm / 122.0);
    return std::exp (-0.5 * (octaves / 0.65) * (octaves / 0.65));
}

struct OnsetEnvelope
{
    std::vector<float> values;   // one value per hop
    std::vector<float> chroma;   // 12 pitch classes, energy weighted
    int fftOrderUsed = fftOrder;
};

OnsetEnvelope buildOnsetEnvelope (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    OnsetEnvelope env;
    env.chroma.assign (12, 0.0f);

    const int numChannels = audio.getNumChannels();
    const int numSamples = audio.getNumSamples();

    if (numChannels <= 0 || numSamples < fftSize)
        return env;

    // Mono mixdown.
    std::vector<float> mono (static_cast<size_t> (numSamples), 0.0f);
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* src = audio.getReadPointer (ch);
        for (int i = 0; i < numSamples; ++i)
            mono[static_cast<size_t> (i)] += src[i];
    }
    const float channelScale = 1.0f / static_cast<float> (numChannels);
    for (auto& s : mono)
        s *= channelScale;

    juce::dsp::FFT fft (fftOrder);
    std::vector<float> window (fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[static_cast<size_t> (i)] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                                  * static_cast<float> (i)
                                                                  / static_cast<float> (fftSize - 1));

    std::vector<float> fftBuffer (2 * fftSize, 0.0f);
    std::vector<float> previousMagnitude (fftSize / 2, 0.0f);

    const int numFrames = (numSamples - fftSize) / hopSize + 1;
    env.values.reserve (static_cast<size_t> (numFrames));

    const double binHz = sampleRate / static_cast<double> (fftSize);

    for (int frame = 0; frame < numFrames; ++frame)
    {
        const int offset = frame * hopSize;

        for (int i = 0; i < fftSize; ++i)
            fftBuffer[static_cast<size_t> (i)] = mono[static_cast<size_t> (offset + i)] * window[static_cast<size_t> (i)];
        std::fill (fftBuffer.begin() + fftSize, fftBuffer.end(), 0.0f);

        fft.performFrequencyOnlyForwardTransform (fftBuffer.data());

        float flux = 0.0f;
        for (int bin = 1; bin < fftSize / 2; ++bin)
        {
            const float magnitude = fftBuffer[static_cast<size_t> (bin)];
            const float diff = magnitude - previousMagnitude[static_cast<size_t> (bin)];
            if (diff > 0.0f)
                flux += diff;
            previousMagnitude[static_cast<size_t> (bin)] = magnitude;

            // Only spectral peaks become pitch evidence. Accumulating every bin lets a
            // peak's leakage skirt reach two or three semitones either side at low
            // frequencies, which smears the chroma into the wrong key.
            const float previous = fftBuffer[static_cast<size_t> (bin - 1)];
            const float next = fftBuffer[static_cast<size_t> (bin + 1)];
            const bool isPeak = magnitude > previous && magnitude >= next && magnitude > 0.0f;

            if (isPeak)
            {
                const float denominator = previous - 2.0f * magnitude + next;
                const float delta = std::abs (denominator) > 1.0e-12f
                                      ? 0.5f * (previous - next) / denominator
                                      : 0.0f;
                const double freq = (bin + juce::jlimit (-0.5f, 0.5f, delta)) * binHz;

                if (freq >= 80.0 && freq <= 2000.0)
                {
                    const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
                    int pitchClass = static_cast<int> (std::lround (midi)) % 12;
                    if (pitchClass < 0)
                        pitchClass += 12;

                    env.chroma[static_cast<size_t> (pitchClass)] += magnitude * magnitude;
                }
            }
        }

        env.values.push_back (flux);
    }

    return env;
}

/** Removes the slow trend so quiet passages do not bias the autocorrelation. */
void highPassEnvelope (std::vector<float>& values)
{
    const int window = 64;   // ~0.37 s
    const int n = static_cast<int> (values.size());
    std::vector<float> local (static_cast<size_t> (n), 0.0f);

    double running = 0.0;
    for (int i = 0; i < n; ++i)
    {
        running += values[static_cast<size_t> (i)];
        if (i >= window)
            running -= values[static_cast<size_t> (i - window)];
        local[static_cast<size_t> (i)] = static_cast<float> (running / std::min (i + 1, window));
    }

    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        values[static_cast<size_t> (i)] = std::max (0.0f, values[static_cast<size_t> (i)] - local[static_cast<size_t> (i)]);
        peak = std::max (peak, values[static_cast<size_t> (i)]);
    }

    if (peak > 1.0e-9f)
        for (auto& v : values)
            v /= peak;
}

double autocorrelation (const std::vector<float>& values, int lag)
{
    const int n = static_cast<int> (values.size());
    if (lag <= 0 || lag >= n)
        return 0.0;

    double sum = 0.0;
    for (int i = 0; i + lag < n; ++i)
        sum += static_cast<double> (values[static_cast<size_t> (i)])
             * static_cast<double> (values[static_cast<size_t> (i + lag)]);

    return sum / static_cast<double> (n - lag);
}

/** Sum of the envelope at the beat positions for one phase, over one period. */
double combScore (const std::vector<float>& values, double period, double phase)
{
    const int n = static_cast<int> (values.size());
    if (period < 2.0)
        return 0.0;

    double sum = 0.0;
    int count = 0;

    for (double pos = phase; pos < n - 1.0; pos += period)
    {
        const int i = static_cast<int> (pos);
        const double frac = pos - i;
        const double v = values[static_cast<size_t> (i)] * (1.0 - frac)
                       + values[static_cast<size_t> (i + 1)] * frac;
        sum += v;
        ++count;
    }

    return count > 0 ? sum / count : 0.0;
}

KeySignature detectKey (const std::vector<float>& chroma)
{
    static const double majorProfile[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09,
                                             2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double minorProfile[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53,
                                             2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };

    double total = 0.0;
    for (double v : chroma)
        total += v;

    if (juce::SystemStats::getEnvironmentVariable ("BLENDY_DEBUG_CHROMA", "0") == "1")
    {
        juce::String line ("chroma:");
        for (double v : chroma)
            line << " " << juce::String (v / juce::jmax (1.0, total), 3);
        std::fprintf (stderr, "%s\n", line.toRawUTF8());
    }

    KeySignature best;
    if (total <= 0.0)
        return best;

    // Normalise and compress so one loud bass note cannot own the answer.
    std::vector<double> normalised (12, 0.0);
    for (int i = 0; i < 12; ++i)
        normalised[static_cast<size_t> (i)] = std::sqrt (chroma[static_cast<size_t> (i)] / total);

    double bestScore = -2.0;
    double secondScore = -2.0;

    for (int mode = 0; mode < 2; ++mode)
    {
        const double* profile = mode == 0 ? majorProfile : minorProfile;

        for (int rotation = 0; rotation < 12; ++rotation)
        {
            double meanX = 0.0, meanY = 0.0;
            for (int i = 0; i < 12; ++i)
            {
                meanX += normalised[static_cast<size_t> (i)];
                meanY += profile[i];
            }
            meanX /= 12.0;
            meanY /= 12.0;

            double numerator = 0.0, denomX = 0.0, denomY = 0.0;
            for (int i = 0; i < 12; ++i)
            {
                const double x = normalised[static_cast<size_t> (i)] - meanX;
                const double y = profile[(i + 12 - rotation) % 12] - meanY;
                numerator += x * y;
                denomX += x * x;
                denomY += y * y;
            }

            const double denominator = std::sqrt (denomX * denomY);
            const double score = denominator > 1.0e-12 ? numerator / denominator : 0.0;

            if (score > bestScore)
            {
                secondScore = bestScore;
                bestScore = score;
                best.root = rotation;
                best.isMinor = (mode == 1);
            }
            else if (score > secondScore)
            {
                secondScore = score;
            }
        }
    }

    if (best.root < 0)
        return KeySignature();

    best.confidence = static_cast<float> (juce::jlimit (0.0, 1.0, (bestScore - secondScore) * 2.0));
    return best;
}

} // namespace

TrackAnalyzer::Result TrackAnalyzer::analyse (const juce::AudioBuffer<float>& audio, double sampleRate)
{
    const double started = juce::Time::getMillisecondCounterHiRes() / 1000.0;

    Result result;

    if (audio.getNumChannels() <= 0 || audio.getNumSamples() < fftSize || sampleRate <= 0.0)
        return result;

    auto env = buildOnsetEnvelope (audio, sampleRate);
    result.framesAnalysed = static_cast<int> (env.values.size());

    if (env.values.size() < 64)
        return result;

    result.key = detectKey (env.chroma);

    auto envelope = env.values;
    highPassEnvelope (envelope);

    const int numFrames = static_cast<int> (envelope.size());
    const double lagMin = bpmToLag (maxBpm, sampleRate);
    const double lagMax = bpmToLag (minBpm, sampleRate);

    double bestScore = -1.0e30;
    double bestLag = 0.0;
    double bestAcf = 0.0;
    const double zeroLag = std::max (1.0e-9, autocorrelation (envelope, 0));

    for (int lag = static_cast<int> (std::floor (lagMin));
         lag <= static_cast<int> (std::ceil (lagMax)); ++lag)
    {
        if (lag >= numFrames / 2)
            break;

        const double acf = autocorrelation (envelope, lag) / zeroLag;
        if (acf <= 0.0)
            continue;

        const double bpm = lagToBpm (static_cast<double> (lag), sampleRate);
        const double score = acf * tempoPrior (bpm);

        if (score > bestScore)
        {
            bestScore = score;
            bestLag = static_cast<double> (lag);
            bestAcf = acf;
        }
    }

    if (bestLag <= 0.0)
        return result;

    // Comb refinement: +/- 2 BPM around the autocorrelation peak, 0.02 BPM steps,
    // scoring every candidate over its best phase.
    double refinedBpm = lagToBpm (bestLag, sampleRate);
    double refinedScore = -1.0e30;

    for (double bpm = refinedBpm - 2.0; bpm <= refinedBpm + 2.0; bpm += 0.02)
    {
        if (bpm < minBpm || bpm > maxBpm)
            continue;

        const double period = bpmToLag (bpm, sampleRate);
        double phaseBest = 0.0;
        for (double phase = 0.0; phase < period; phase += 0.5)
            phaseBest = std::max (phaseBest, combScore (envelope, period, phase));

        const double score = phaseBest * tempoPrior (bpm);
        if (score > refinedScore)
        {
            refinedScore = score;
            refinedBpm = bpm;
        }
    }

    const double period = bpmToLag (refinedBpm, sampleRate);

    double bestPhase = 0.0;
    double bestPhaseScore = -1.0;
    for (double phase = 0.0; phase < period; phase += 0.25)
    {
        const double score = combScore (envelope, period, phase);
        if (score > bestPhaseScore)
        {
            bestPhaseScore = score;
            bestPhase = phase;
        }
    }

    result.bpm = refinedBpm;
    result.bpmConfidence = juce::jlimit (0.0, 1.0, bestAcf);
    result.firstBeatSeconds = (bestPhase * hopSize) / sampleRate;
    result.analysisSeconds = juce::Time::getMillisecondCounterHiRes() / 1000.0 - started;

    return result;
}

} // namespace blendy
