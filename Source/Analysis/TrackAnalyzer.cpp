#include "Analysis/TrackAnalyzer.h"

#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <array>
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
    // Centred on 104 with a wide spread, so the prior separates a tempo from its own
    // half and double without deciding the answer by itself. At 122 with a 0.65 spread it
    // pushed a track whose raw comb favoured 84 up to 140: the prior was doing the work
    // the music should do.
    const double octaves = std::log2 (bpm / 120.0);
    return std::exp (-0.5 * (octaves / 0.85) * (octaves / 0.85));
}

struct OnsetEnvelope
{
    std::vector<float> values;   // one value per hop, full-band flux
    std::vector<float> low;      // one value per hop, flux below 150 Hz
    std::vector<float> chroma;   // 12 pitch classes, energy weighted
    int fftOrderUsed = fftOrder;
};

OnsetEnvelope buildOnsetEnvelope (const juce::AudioBuffer<float>& audio, double sampleRate,
                                  const std::function<void (double)>& report = {})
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

    // Chroma runs on a longer window than the onset envelope: at 1024 samples a
    // bin is 43 Hz, more than a semitone at bass frequencies, which was enough to
    // smear a minor triad into the wrong key.
    constexpr int chromaOrder = 12;
    constexpr int chromaSize = 1 << chromaOrder;
    juce::dsp::FFT chromaFft (chromaOrder);
    std::vector<float> chromaWindow (chromaSize);
    for (int i = 0; i < chromaSize; ++i)
        chromaWindow[static_cast<size_t> (i)] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                                       * static_cast<float> (i)
                                                                       / static_cast<float> (chromaSize - 1));
    std::vector<float> chromaBuffer (2 * chromaSize, 0.0f);

    std::vector<float> window (fftSize);
    for (int i = 0; i < fftSize; ++i)
        window[static_cast<size_t> (i)] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                                  * static_cast<float> (i)
                                                                  / static_cast<float> (fftSize - 1));

    std::vector<float> fftBuffer (2 * fftSize, 0.0f);
    std::vector<float> previousMagnitude (fftSize / 2, 0.0f);
    std::vector<float> previousLowMagnitude (fftSize / 2, 0.0f);

    const int numFrames = (numSamples - fftSize) / hopSize + 1;
    env.values.reserve (static_cast<size_t> (numFrames));
    env.low.reserve (static_cast<size_t> (numFrames));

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

        }

        env.values.push_back (flux);

        // The low band's own flux. A kick is an attack down here and a cymbal or a vocal
        // stab is not, which is the difference the full-band flux cannot see.
        float lowFlux = 0.0f;

        for (int bin = 1; bin < fftSize / 2; ++bin)
        {
            const float magnitude = fftBuffer[static_cast<size_t> (bin)];

            if (static_cast<double> (bin) * binHz < 150.0)
            {
                const float diff = magnitude - previousLowMagnitude[static_cast<size_t> (bin)];

                if (diff > 0.0f)
                    lowFlux += diff;
            }

            previousLowMagnitude[static_cast<size_t> (bin)] = magnitude;
        }

        env.low.push_back (lowFlux);

        // The envelope is the bulk of the work, so it carries most of the bar. Reported
        // as a fraction of this phase, which the caller maps onto the whole analysis.
        if (report && (frame % 32) == 0)
            report (static_cast<double> (frame) / static_cast<double> (juce::jmax (1, numFrames)));
    }

    // Chroma: every fourth hop, a 4096-point spectrum, peak-picked and mapped to
    // pitch classes with harmonic weighting.
    const double chromaBinHz = sampleRate / static_cast<double> (chromaSize);

    for (int frame = 0; frame < numFrames; frame += 4)
    {
        const int offset = frame * hopSize;
        if (offset + chromaSize > numSamples)
            break;

        for (int i = 0; i < chromaSize; ++i)
            chromaBuffer[static_cast<size_t> (i)] = mono[static_cast<size_t> (offset + i)]
                                                  * chromaWindow[static_cast<size_t> (i)];
        std::fill (chromaBuffer.begin() + chromaSize, chromaBuffer.end(), 0.0f);

        chromaFft.performFrequencyOnlyForwardTransform (chromaBuffer.data());

        float framePeak = 0.0f;
        for (int bin = 1; bin < chromaSize / 2; ++bin)
            framePeak = std::max (framePeak, chromaBuffer[static_cast<size_t> (bin)]);

        if (framePeak <= 0.0f)
            continue;

        for (int bin = 2; bin < chromaSize / 2 - 1; ++bin)
        {
            const float magnitude = chromaBuffer[static_cast<size_t> (bin)];
            const float previous = chromaBuffer[static_cast<size_t> (bin - 1)];
            const float next = chromaBuffer[static_cast<size_t> (bin + 1)];

            if (! (magnitude > previous && magnitude >= next))
                continue;

            if (magnitude < framePeak * 0.01f)   // 40 dB below the loudest partial
                continue;

            const float denominator = previous - 2.0f * magnitude + next;
            const float delta = std::abs (denominator) > 1.0e-12f
                                  ? 0.5f * (previous - next) / denominator
                                  : 0.0f;
            const double freq = (bin + juce::jlimit (-0.5f, 0.5f, delta)) * chromaBinHz;

            if (freq < 60.0 || freq > 4000.0)
                continue;

            const double midi = 69.0 + 12.0 * std::log2 (freq / 440.0);
            int pitchClass = static_cast<int> (std::lround (midi)) % 12;
            if (pitchClass < 0)
                pitchClass += 12;

            // Partials above 180 Hz are mostly harmonics of something lower, so
            // they count as weaker evidence than a fundamental.
            const float weight = freq > 180.0 ? 0.35f : 1.0f;
            env.chroma[static_cast<size_t> (pitchClass)] += magnitude * magnitude * weight;
        }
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
    double scores[2][12] = {};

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
            scores[mode][rotation] = score;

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

    // The third above the tonic decides the mode: profile correlation alone
    // confuses A major with A minor when the bass is loud and the pad is quiet.
    bool modeDecided = false;
    {
        const double third = chroma[static_cast<size_t> ((best.root + 3) % 12)];
        const double majorThird = chroma[static_cast<size_t> ((best.root + 4) % 12)];

        if (third > majorThird * 1.15)
        {
            best.isMinor = true;
            modeDecided = true;
        }
        else if (majorThird > third * 1.15)
        {
            best.isMinor = false;
            modeDecided = true;
        }
    }

    best.confidence = static_cast<float> (juce::jlimit (0.0, 1.0, (bestScore - secondScore) * 2.0));

    // A near-tie is reported as one. Two candidates matter: the other mode on
    // the same tonic (A minor against A major, which is the case a loud bass and
    // a quiet pad produce) and the nearest different key. Both are measured
    // against the margin below, which the harness calibrates.
    {
        const int bestMode = best.isMinor ? 1 : 0;
        const double bestModeScore = scores[bestMode][best.root];
        const double otherModeScore = scores[1 - bestMode][best.root];

        double alternativeScore = -2.0;
        int alternativeRoot = -1;
        bool alternativeIsMinor = false;

        for (int mode = 0; mode < 2; ++mode)
        {
            for (int rotation = 0; rotation < 12; ++rotation)
            {
                if (rotation == best.root)
                    continue;

                if (scores[mode][rotation] > alternativeScore)
                {
                    alternativeScore = scores[mode][rotation];
                    alternativeRoot = rotation;
                    alternativeIsMinor = (mode == 1);
                }
            }
        }

        const double modeGap = bestModeScore - otherModeScore;
        const double keyGap = bestModeScore - alternativeScore;

        if (juce::SystemStats::getEnvironmentVariable ("BLENDY_DEBUG_CHROMA", "0") == "1")
            std::fprintf (stderr, "gaps: modeGap %.4f keyGap %.4f decided %d alt %d%s\n",
                          modeGap, keyGap, modeDecided ? 1 : 0, best.alternativeRoot,
                          best.alternativeIsMinor ? "m" : "M");

        constexpr double ambiguityMargin = 0.05;

        // A mode the third could not decide is a coin flip, whatever the profile
        // says: report both rather than pick one silently.
        if (! modeDecided)
        {
            best.alternativeRoot = best.root;
            best.alternativeIsMinor = ! best.isMinor;
        }
        else if (keyGap < ambiguityMargin && alternativeRoot >= 0)
        {
            best.alternativeRoot = alternativeRoot;
            best.alternativeIsMinor = alternativeIsMinor;
        }
    }

    return best;
}

} // namespace


namespace
{

/** What one beat looks like: its low band (kick and bass), its level, and its top
    end. The bar phase and the section labels are both read off these. */
struct BeatFeature
{
    double low = 0.0;
    double rms = 0.0;
    double high = 0.0;
};

std::vector<BeatFeature> beatFeatures (const juce::AudioBuffer<float>& audio, double sampleRate,
                                       double firstBeatSeconds, double beatSeconds, int numBeats,
                                       int startBeat = 0)
{
    std::vector<BeatFeature> out (static_cast<size_t> (juce::jmax (0, numBeats)));

    const int numSamples = audio.getNumSamples();
    const int window = juce::jmax (1, static_cast<int> (0.06 * sampleRate));
    const double lowCoeff = std::exp (-2.0 * juce::MathConstants<double>::pi * 120.0 / sampleRate);

    const float* left = audio.getReadPointer (0);
    const float* right = audio.getNumChannels() > 1 ? audio.getReadPointer (1) : left;

    for (int beat = 0; beat < numBeats; ++beat)
    {
        const int start = static_cast<int> ((firstBeatSeconds + (startBeat + beat) * beatSeconds) * sampleRate);

        if (start < 0 || start >= numSamples)
            continue;

        const int end = juce::jmin (numSamples, start + window);

        double lowState = 0.0, lowSum = 0.0, sum = 0.0, highSum = 0.0;
        float previous = 0.0f;

        for (int i = start; i < end; ++i)
        {
            const float x = 0.5f * (left[i] + right[i]);
            lowState = lowCoeff * lowState + (1.0 - lowCoeff) * x;
            const double high = x - previous;
            previous = x;

            lowSum += lowState * lowState;
            highSum += high * high;
            sum += static_cast<double> (x) * x;
        }

        const double count = juce::jmax (1, end - start);
        out[static_cast<size_t> (beat)] = { lowSum / count, std::sqrt (sum / count), highSum / count };
    }

    return out;
}

} // namespace

TrackAnalyzer::Result TrackAnalyzer::analyse (const juce::AudioBuffer<float>& audio, double sampleRate,
                                               std::function<void (float)> onProgress)
{
    const double started = juce::Time::getMillisecondCounterHiRes() / 1000.0;

    Result result;

    if (audio.getNumChannels() <= 0 || audio.getNumSamples() < fftSize || sampleRate <= 0.0)
        return result;

    // Reported by whole percent, so a caller drawing it is not woken for every frame.
    int lastPercent = -1;
    const auto report = [&onProgress, &lastPercent] (double fraction)
    {
        if (! onProgress)
            return;

        const int percent = juce::jlimit (0, 100, static_cast<int> (fraction * 100.0));

        if (percent == lastPercent)
            return;

        lastPercent = percent;
        onProgress (static_cast<float> (percent) / 100.0f);
    };

    auto env = buildOnsetEnvelope (audio, sampleRate, [&report] (double fraction)
    {
        report (fraction * 0.6);   // the envelope is the first sixty per cent
    });
    report (0.6);
    result.framesAnalysed = static_cast<int> (env.values.size());

    if (env.values.size() < 64)
        return result;

    result.key = detectKey (env.chroma);
    report (0.65);

    auto envelope = env.values;
    highPassEnvelope (envelope);

    const int numFrames = static_cast<int> (envelope.size());
    const double lagMin = bpmToLag (maxBpm, sampleRate);
    const double lagMax = bpmToLag (minBpm, sampleRate);

    // Tempo and phase are chosen together. The old estimator picked the tallest
    // autocorrelation peak first and only then looked for a phase, so a peak that was
    // already the wrong metrical level could not be escaped: a track labelled 83 came
    // back as 140, and a 117 came back as 118, both with a confident score.
    //
    // Every candidate tempo is scored by its best comb over all phases, normalised by the
    // number of beats it puts in the track, so a subdivision cannot win by having more
    // teeth, and weighted by a prior that favours the 70-180 range a DJ actually plays.
    double bestScore = -1.0e30;
    double bestLag = 0.0;
    double bestAcf = 0.0;
    double runnerUpScore = -1.0e30;

    /** The best comb over all phases for one tempo, divided by the beats it places, so
        tempos that place more teeth do not win by arithmetic. */
    const auto normalisedComb = [&] (double bpm) -> double
    {
        const double candidatePeriod = bpmToLag (bpm, sampleRate);

        if (candidatePeriod < 2.0 || candidatePeriod * 4.0 >= static_cast<double> (numFrames))
            return 0.0;

        double phaseBest = 0.0;

        for (double phase = 0.0; phase < candidatePeriod; phase += 1.0)
            phaseBest = std::max (phaseBest, combScore (envelope, candidatePeriod, phase));

        const double beats = std::floor (static_cast<double> (numFrames) / candidatePeriod);

        return phaseBest / juce::jmax (1.0, beats);
    };

    // A candidate is scored on its own comb and on the combs of its half and its double.
    // A track at 83 with a strong 166 in it should beat a 70 that happens to fit every
    // other kick: the level whose subdivisions also line up is the level a person hears.
    const auto scoreTempo = [&] (double bpm, double& bestPhaseOut, double& normalisedOut)
    {
        const double own = normalisedComb (bpm);

        if (own <= 0.0)
            return -1.0e30;

        const double half = bpm * 0.5 >= 40.0 ? normalisedComb (bpm * 0.5) : 0.0;
        const double twice = bpm * 2.0 <= 220.0 ? normalisedComb (bpm * 2.0) : 0.0;

        bestPhaseOut = 0.0;
        normalisedOut = own;

        const double combined = own + 0.15 * half + 0.15 * twice;

        return combined * tempoPrior (bpm);
    };

    for (double bpm = 70.0; bpm <= 180.0; bpm += 0.25)
    {
        double phaseAt = 0.0, normalised = 0.0;
        const double score = scoreTempo (bpm, phaseAt, normalised);

        if (score > bestScore)
        {
            if (std::abs (bpm - bestLag) > 2.0)
                runnerUpScore = juce::jmax (runnerUpScore, bestScore);

            bestScore = score;
            bestLag = bpm;
            bestAcf = normalised;
        }
        else if (score > runnerUpScore && std::abs (bpm - bestLag) > 2.0)
        {
            runnerUpScore = score;
        }
    }

    if (bestLag <= 0.0)
        return result;

    // BLENDY_TEMPO_DEBUG=1 prints the top candidates, so a wrong answer can be argued
    // about with the scores in hand rather than by guesswork.
    if (std::getenv ("BLENDY_TEMPO_DEBUG") != nullptr)
    {
        std::vector<std::pair<double, double>> top;

        for (double bpm = 60.0; bpm <= 190.0; bpm += 0.5)
        {
            double phaseAt = 0.0, normalised = 0.0;
            const double score = scoreTempo (bpm, phaseAt, normalised);
            top.emplace_back (score, bpm);
        }

        std::sort (top.begin(), top.end(), [] (const auto& a, const auto& b) { return a.first > b.first; });

        std::printf ("{\"tempoTop\": [");
        for (int i = 0; i < 8 && i < static_cast<int> (top.size()); ++i)
            std::printf ("%s{\"bpm\": %.2f, \"score\": %.4f}", i == 0 ? "" : ", ",
                         top[static_cast<size_t> (i)].second, top[static_cast<size_t> (i)].first);
        std::printf ("]}\n");
        std::fflush (stdout);
    }

    // Fine pass around the winner: 0.02 BPM steps, so the reported figure is not a
    // quantisation of the coarse grid.
    double refinedBpm = bestLag;
    double refinedScore = -1.0e30;

    for (double bpm = bestLag - 0.5; bpm <= bestLag + 0.5; bpm += 0.02)
    {
        double phaseAt = 0.0, normalised = 0.0;
        const double score = scoreTempo (bpm, phaseAt, normalised);

        if (score > refinedScore)
        {
            refinedScore = score;
            refinedBpm = bpm;
            bestAcf = normalised;
        }
    }

    // Double-time correction. A comb at half the pulse puts a beat on every other hit and
    // leaves the ones between it; when those between-beats carry most of the energy, the
    // tempo is twice what the comb chose. This is the difference between a house track
    // read as 70 and the 140 it is played at.
    {
        const double halfPeriod = bpmToLag (refinedBpm, sampleRate);

        if (env.low.size() > static_cast<size_t> (halfPeriod * 8.0))
        {
            const auto meanLowAt = [&] (double offsetFrames)
            {
                double sum = 0.0;
                int count = 0;

                for (double centre = offsetFrames; centre + 2.0 < static_cast<double> (env.low.size());
                     centre += halfPeriod)
                {
                    float best = 0.0f;

                    for (double frame = centre - 0.2 * halfPeriod; frame <= centre + 0.2 * halfPeriod; frame += 1.0)
                    {
                        const int index = juce::jlimit (0, static_cast<int> (env.low.size()) - 1,
                                                        static_cast<int> (std::llround (frame)));
                        best = juce::jmax (best, env.low[static_cast<size_t> (index)]);
                    }

                    sum += best;
                    ++count;
                }

                return count > 0 ? sum / count : 0.0;
            };

            const double onBeat = meanLowAt (0.0);
            const double betweenBeats = meanLowAt (0.5 * halfPeriod);

            if (onBeat > 0.0 && betweenBeats > 0.90 * onBeat && refinedBpm * 2.0 <= 190.0)
                refinedBpm *= 2.0;
        }
    }

    const double period = bpmToLag (refinedBpm, sampleRate);

    // The phase is chosen on the kick, not on the full-band flux. A house track's hats
    // and claps sit between the kicks and give the full band a comb that scores just as
    // well half a beat out; the low band does not, and the kick is what a DJ counts.
    const auto& phaseSource = env.low.size() > static_cast<size_t> (period * 4.0) ? env.low : envelope;

    double bestPhase = 0.0;
    double bestPhaseScore = -1.0;
    for (double phase = 0.0; phase < period; phase += 0.5)
    {
        const double score = combScore (phaseSource, period, phase);
        if (score > bestPhaseScore)
        {
            bestPhaseScore = score;
            bestPhase = phase;
        }
    }

    result.bpm = refinedBpm;
    // Confidence is the margin over the best rival tempo, not the height of the winning
    // peak. A perfectly periodic track scores near 1.0 on the winner whatever the tempo
    // is, which is how a wrong 118 on a 117 track came back as certainty.
    {
        const double margin = runnerUpScore > -1.0e29 ? (bestScore - runnerUpScore) : bestScore;

        result.bpmConfidence = juce::jlimit (0.0, 1.0, margin / juce::jmax (1.0e-9, std::abs (bestScore)));
    }

    // The comb search settles the period and a phase, but with a steady pattern every
    // phase scores the same, so the winner can sit a whole beat into the track. The
    // anchor is snapped back to the first clear onset when it is that far out, so bar
    // one starts at the first beat instead of one beat late.
    double anchorFrames = bestPhase;

    float envelopePeak = 0.0f;

    for (const auto value : envelope)
        envelopePeak = juce::jmax (envelopePeak, value);

    /** The mean of the onset envelope between two frames, in frames. */
    const auto meanEnvelopeBetween = [&] (double fromFrames, double toFrames)
    {
        const int from = juce::jmax (0, static_cast<int> (fromFrames));
        const int to = juce::jmin (static_cast<int> (envelope.size()), static_cast<int> (toFrames));

        double sum = 0.0;
        int count = 0;

        for (int i = from; i < to; ++i)
        {
            sum += envelope[static_cast<size_t> (i)];
            ++count;
        }

        return count > 0 ? sum / count : 0.0;
    };

    {
        if (envelopePeak > 0.0f)
        {
            const int searchFrames = static_cast<int> (juce::jmin (static_cast<double> (envelope.size()),
                                                                   2.0 * period));

            for (int frame = 0; frame < searchFrames; ++frame)
            {
                if (envelope[static_cast<size_t> (frame)] > 0.35f * envelopePeak)
                {
                    // Move back only by whole periods, so the anchor stays on the comb
                    // grid: snapping it to the raw onset can drop it onto an offbeat hat
                    // and leave the grid half a beat off the music.
                    if (static_cast<double> (frame) < anchorFrames - 0.5 * period)
                    {
                        const double steps = std::floor ((anchorFrames - static_cast<double> (frame)) / period + 0.5);
                        const double candidate = anchorFrames - steps * period;

                        // Never walk back into silence. A quiet or silent intro is not
                        // music, and a grid that starts there puts bar one in the intro:
                        // on a track whose music begins after six beats of silence the
                        // bars came out 0.975 of a beat from the first kick, which is a
                        // whole beat out, and on real music the same walk-back landed on
                        // an intro note rather than the first kick. The step is only
                        // taken while the beat at the destination still carries a real
                        // share of the energy at the onset.
                        const auto meanEnvelope = [&] (double centre)
                        {
                            return meanEnvelopeBetween (centre - 0.5 * period, centre + 0.5 * period);
                        };

                        const double here = meanEnvelope (anchorFrames);

                        if (candidate <= 0.0 || meanEnvelope (candidate) >= 0.25 * here)
                            anchorFrames = juce::jmax (0.0, candidate);
                    }

                    break;
                }
            }
        }
    }

    // The mirror of the walk-back above, and the reason a six-beat intro was still
    // coming out half a bar wrong: on a steady grid every phase scores the same, so
    // the comb search can settle five beats back, in the silence. Walking back is
    // guarded against silence, but nothing walked *forward* out of it, so bar one sat
    // in the lead-in and every bar after it was inverted. The anchor now moves
    // forward by whole periods to the first place the music actually starts.
    if (envelopePeak > 0.0f)
    {
        int firstOnset = -1;

        for (int frame = 0; frame < static_cast<int> (envelope.size()); ++frame)
        {
            if (envelope[static_cast<size_t> (frame)] > 0.35f * envelopePeak)
            {
                firstOnset = frame;
                break;
            }
        }

        if (firstOnset >= 0 && static_cast<double> (firstOnset) > anchorFrames + 0.5 * period)
        {
            // The grid starts where the music starts. A bar line one beat out is a
            // mixing fault; a section label that goes missing is a convenience, and the
            // labels are measured over the whole file rather than from the anchor, so
            // snapping costs nothing. On a real track with an eight second intro this is
            // the difference between bar one on the first kick and bar one a beat off the
            // music for the whole track.
            const double steps = std::floor ((static_cast<double> (firstOnset) - anchorFrames) / period + 0.5);
            anchorFrames += steps * period;
        }
    }

    // The grid starts where the kick is playing. Sampling the low band on the grid the
    // comb search already found, rather than hunting for a peak, is what makes this
    // robust: it does not care about an onset at sample zero, and it does not care how
    // loud the first kick is compared with the loudest one in the track. keep-me's intro
    // figure sits on the first grid beats and its kick arrives three beats later; the
    // fixture's kick is on every beat from the start, so neither moves on a guess.
    if (env.low.size() > static_cast<size_t> (period * 2.0))
    {
        std::vector<float> atBeat;

        for (int beat = 0; beat < 16; ++beat)
        {
            const double centre = anchorFrames + beat * period;

            if (centre + 0.25 * period >= static_cast<double> (env.low.size()))
                break;

            float best = 0.0f;

            for (double frame = centre - 0.25 * period; frame <= centre + 0.25 * period; frame += 1.0)
            {
                const int index = juce::jlimit (0, static_cast<int> (env.low.size()) - 1,
                                                static_cast<int> (std::llround (frame)));
                best = juce::jmax (best, env.low[static_cast<size_t> (index)]);
            }

            atBeat.push_back (best);
        }

        if (atBeat.size() >= 4)
        {
            auto sorted = atBeat;
            std::sort (sorted.begin(), sorted.end());
            const float median = sorted[sorted.size() / 2];

            for (size_t beat = 0; beat < atBeat.size(); ++beat)
            {
                if (atBeat[beat] >= 0.5f * median)
                {
                    anchorFrames += static_cast<double> (beat) * period;
                    break;
                }
            }
        }
    }

    // Half-beat check. A grid can be perfectly self-consistent and still sit between the
    // kicks: on the two real tracks this was measured on, the energy on the grid was 0.76
    // and 0.96 of the energy between it, which is a grid on the off-beats. The low band
    // decides, because the kick is what a DJ counts.
    if (env.low.size() > static_cast<size_t> (period * 8.0))
    {
        const auto meanLowOnGrid = [&] (double offsetFrames)
        {
            double sum = 0.0;
            int count = 0;

            for (double centre = anchorFrames + offsetFrames; centre + 2.0 < static_cast<double> (env.low.size());
                 centre += period)
            {
                float best = 0.0f;

                for (double frame = centre - 0.2 * period; frame <= centre + 0.2 * period; frame += 1.0)
                {
                    const int index = juce::jlimit (0, static_cast<int> (env.low.size()) - 1,
                                                    static_cast<int> (std::llround (frame)));
                    best = juce::jmax (best, env.low[static_cast<size_t> (index)]);
                }

                sum += best;
                ++count;
            }

            return count > 0 ? sum / count : 0.0;
        };

        const double onGrid = meanLowOnGrid (0.0);
        const double halfOff = meanLowOnGrid (0.5 * period);

        if (halfOff > onGrid * 1.10)
            anchorFrames += 0.5 * period;
    }

    result.firstBeatSeconds = (anchorFrames * hopSize) / sampleRate;

    // Bars and sections. Everything the interface draws on the waveform comes from
    // this: the bar phase decides where bar 1 is, and the sections are four-bar
    // blocks labelled by how loud they are relative to the rest of the track.
    const double beatSeconds = 60.0 / refinedBpm;
    const double durationSeconds = static_cast<double> (audio.getNumSamples()) / sampleRate;
    int numBeats = static_cast<int> (std::floor ((durationSeconds - result.firstBeatSeconds) / beatSeconds));

    if (numBeats >= 16)
    {
        // The beats that fit before the anchor are measured too. A section label is a
        // property of the audio over time, not of where the grid happens to begin, so a
        // quiet intro in front of a grid that starts on the first kick is still an Intro
        // rather than nothing at all.
        const int beatsBefore = juce::jmax (0, static_cast<int> (std::floor (result.firstBeatSeconds / beatSeconds + 1.0e-6)));
        const int totalBeats = numBeats + beatsBefore;

        report (0.75);

        auto features = beatFeatures (audio, sampleRate, result.firstBeatSeconds, beatSeconds, totalBeats, -beatsBefore);
        report (0.9);

        double phaseScore[4] = { 0.0, 0.0, 0.0, 0.0 };

        for (int beat = 0; beat < numBeats; ++beat)
            phaseScore[beat % 4] += features[static_cast<size_t> (beat + beatsBefore)].low;

        int phase = 0;

        for (int candidate = 1; candidate < 4; ++candidate)
            if (phaseScore[candidate] > phaseScore[phase])
                phase = candidate;

        // A track with no accent on the downbeat gives four scores that are equal to
        // within the noise, and the winner is then whatever the noise did: on the
        // six-beat lead-in fixture the bars came out one beat off for exactly this
        // reason. The bar only moves off the first beat when the winning phase is
        // clearly above the middle of the four; with no evidence of a bar line, bar one
        // starts on the first beat, which is what a DJ counts from.
        {
            std::array<double, 4> sorted { phaseScore[0], phaseScore[1], phaseScore[2], phaseScore[3] };
            std::sort (sorted.begin(), sorted.end());

            const double highest = sorted[3];
            const double middle = 0.5 * (sorted[1] + sorted[2]);

            if (highest <= 0.0 || highest < 1.08 * middle)
                phase = 0;
        }

        if (std::getenv ("BLENDY_PHASE_DEBUG") != nullptr)
            std::fprintf (stderr, "phaseScores %.4f %.4f %.4f %.4f -> %d\n",
                          phaseScore[0], phaseScore[1], phaseScore[2], phaseScore[3], phase);

        result.barPhaseBeats = phase;

        const int barsPerBlock = 4;
        const int blockBeats = barsPerBlock * 4;
        std::vector<double> energy;

        // The first block boundary at or before the start of the file, on the bar grid:
        // the blocks run from there, so the intro is covered.
        const int firstBlock = phase - 4 * ((beatsBefore + phase + 3) / 4);

        for (int beat = firstBlock; beat + blockBeats <= numBeats; beat += blockBeats)
        {
            double sum = 0.0;
            int counted = 0;

            for (int i = 0; i < blockBeats; ++i)
            {
                // The first block can start before the audio does, when the bar grid runs
                // back past the beginning of the file. Casting that negative index to
                // size_t read outside the feature array and put 1.4e13 into the first
                // block's energy, which then made the intro the loudest part of the track
                // and had it labelled a drop.
                const int index = beat + i + beatsBefore;

                if (index < 0 || index >= static_cast<int> (features.size()))
                    continue;

                sum += features[static_cast<size_t> (index)].rms;
                ++counted;
            }

            energy.push_back (counted > 0 ? sum / counted : 0.0);
        }

        if (energy.size() >= 4)
        {
            std::vector<double> sorted = energy;
            std::sort (sorted.begin(), sorted.end());
            const double median = sorted[sorted.size() / 2];

            size_t peakIndex = 0;
            double peak = -1.0;

            for (size_t i = 0; i < energy.size(); ++i)
                if (energy[i] > peak)
                {
                    peak = energy[i];
                    peakIndex = i;
                }

            std::vector<juce::String> labels (energy.size());

            // Boundaries from the music's own repetition, not from loudness. Each block of
            // four bars is described by three numbers - the low band, the level and the
            // high band - and two blocks are similar when those numbers are close. A
            // boundary is a place where the blocks just after it look unlike the blocks
            // just before it, which is what a texture change is; loudness alone put an
            // Outro in the middle of a house track and a Drop twelve bars before the end.
            const auto blockVector = [&] (size_t block)
            {
                std::array<double, 3> v { 0.0, 0.0, 0.0 };
                const int first = firstBlock + static_cast<int> (block) * blockBeats;

                for (int i = 0; i < blockBeats; ++i)
                {
                    const int index = first + i + beatsBefore;

                    if (index < 0 || index >= static_cast<int> (features.size()))
                        continue;

                    v[0] += features[static_cast<size_t> (index)].low;
                    v[1] += features[static_cast<size_t> (index)].rms;
                    v[2] += features[static_cast<size_t> (index)].high;
                }

                for (auto& value : v)
                    value /= juce::jmax (1, blockBeats);

                return v;
            };

            std::vector<std::array<double, 3>> vectors;
            vectors.reserve (energy.size());

            for (size_t i = 0; i < energy.size(); ++i)
                vectors.push_back (blockVector (i));

            // Each dimension scaled to unit spread, so a loud low band cannot dominate.
            std::array<double, 3> mean { 0.0, 0.0, 0.0 };
            std::array<double, 3> spread { 1.0e-9, 1.0e-9, 1.0e-9 };

            for (const auto& v : vectors)
                for (int d = 0; d < 3; ++d)
                    mean[static_cast<size_t> (d)] += v[static_cast<size_t> (d)];

            for (int d = 0; d < 3; ++d)
                mean[static_cast<size_t> (d)] /= juce::jmax (1.0, static_cast<double> (vectors.size()));

            for (const auto& v : vectors)
                for (int d = 0; d < 3; ++d)
                {
                    const double diff = v[static_cast<size_t> (d)] - mean[static_cast<size_t> (d)];
                    spread[static_cast<size_t> (d)] += diff * diff;
                }

            for (int d = 0; d < 3; ++d)
                spread[static_cast<size_t> (d)] = std::sqrt (spread[static_cast<size_t> (d)]
                                                             / juce::jmax (1.0, static_cast<double> (vectors.size())));

            const auto normalised = [&] (size_t i)
            {
                std::array<double, 3> v {};

                for (int d = 0; d < 3; ++d)
                    v[static_cast<size_t> (d)] = (vectors[i][static_cast<size_t> (d)]
                                                  - mean[static_cast<size_t> (d)])
                                                 / juce::jmax (1.0e-9, spread[static_cast<size_t> (d)]);

                return v;
            };

            const auto distance = [&] (size_t a, size_t b)
            {
                const auto va = normalised (a);
                const auto vb = normalised (b);
                double sum = 0.0;

                for (int d = 0; d < 3; ++d)
                {
                    const double diff = va[static_cast<size_t> (d)] - vb[static_cast<size_t> (d)];
                    sum += diff * diff;
                }

                return std::sqrt (sum);
            };

            // Four blocks either side is sixteen bars, which is right for a six minute
            // track and too coarse for a two minute one: a short track then has room for a
            // single boundary and reports Intro then Outro with nothing between them.
            const int window = energy.size() >= 30 ? 4 : (energy.size() >= 22 ? 3 : 2);
            std::vector<double> novelty (energy.size(), 0.0);

            for (size_t i = 0; i < energy.size(); ++i)
            {
                double inside = 0.0, across = 0.0;
                int insideCount = 0, acrossCount = 0;

                for (int a = 1; a <= window; ++a)
                    for (int b = 1; b <= window; ++b)
                    {
                        const int before = static_cast<int> (i) - a;
                        const int after = static_cast<int> (i) + b - 1;

                        if (before < 0 || after >= static_cast<int> (energy.size()))
                            continue;

                        across += distance (static_cast<size_t> (before), static_cast<size_t> (after));
                        ++acrossCount;
                    }

                for (int a = 1; a <= window; ++a)
                    for (int b = a + 1; b <= window; ++b)
                    {
                        const int first = static_cast<int> (i) - b;
                        const int second = static_cast<int> (i) - a;

                        if (first < 0 || second < 0)
                            continue;

                        inside += distance (static_cast<size_t> (first), static_cast<size_t> (second));
                        ++insideCount;

                        const int third = static_cast<int> (i) + a - 1;
                        const int fourth = static_cast<int> (i) + b - 1;

                        if (third >= static_cast<int> (energy.size()) || fourth >= static_cast<int> (energy.size()))
                            continue;

                        inside += distance (static_cast<size_t> (third), static_cast<size_t> (fourth));
                        ++insideCount;
                    }

                const double acrossMean = acrossCount > 0 ? across / acrossCount : 0.0;
                const double insideMean = insideCount > 0 ? inside / insideCount : 0.0;

                novelty[i] = acrossMean - insideMean;
            }

            // Boundaries: peaks of the novelty curve, at least four blocks apart, and
            // never in the first or last block of the track.
            std::vector<size_t> boundaries;

            const size_t edge = static_cast<size_t> (window);
            const size_t minGap = static_cast<size_t> (window);

            for (size_t i = edge; i + edge < energy.size(); ++i)
                if (novelty[i] > 0.0
                    && novelty[i] >= novelty[i - 1] && novelty[i] >= novelty[i + 1]
                    && (boundaries.empty() || i - boundaries.back() >= minGap))
                    boundaries.push_back (i);

            // How strong the boundaries were, against the strongest one the track offered.
            // A track whose peaks are all weak is a track the analyser cannot read, and a
            // confident wrong label is worse than one honest neutral band: his words, and
            // the code agrees with them now.
            double strongestPeak = 0.0;

            for (auto boundary : boundaries)
                strongestPeak = juce::jmax (strongestPeak, novelty[boundary]);

            int strongBoundaries = 0;

            for (auto boundary : boundaries)
                if (strongestPeak > 0.0 && novelty[boundary] >= strongestPeak * 0.20)
                    ++strongBoundaries;

            // One segment per run between boundaries, labelled by its own level and where
            // it sits. His words: Intro, Build, Drop, Breakdown, Outro, and Groove for the
            // steady full-energy body his five do not name.
            std::vector<std::pair<size_t, size_t>> segments;

            {
                size_t from = 0;

                for (auto boundary : boundaries)
                {
                    if (boundary > from)
                        segments.emplace_back (from, boundary);

                    from = boundary;
                }

                if (from < energy.size())
                    segments.emplace_back (from, energy.size());
            }

            std::vector<double> segmentEnergy (segments.size(), 0.0);

            for (size_t s = 0; s < segments.size(); ++s)
            {
                double sum = 0.0;

                for (size_t i = segments[s].first; i < segments[s].second; ++i)
                    sum += energy[i];

                segmentEnergy[s] = sum / juce::jmax (1.0, static_cast<double> (segments[s].second - segments[s].first));
            }

            size_t loudestSegment = 0;

            for (size_t s = 0; s < segments.size(); ++s)
                if (segmentEnergy[s] > segmentEnergy[loudestSegment])
                    loudestSegment = s;

            for (size_t s = 0; s < segments.size(); ++s)
            {
                juce::String name;

                // Position decides the ends of a track before loudness does. A track's
                // first stretch is its intro unless it is the loudest part of the whole
                // track, and its last is the outro on the same terms: a short track whose
                // middle is all drop pulls the median up, and the intro then read as a
                // drop because it sat above that median.
                const bool isFirst = s == 0;
                const bool isLast = s + 1 == segments.size();

                if (isFirst && s != loudestSegment)
                    name = "Intro";
                else if (isLast && s != loudestSegment)
                    name = "Outro";
                else if (s == loudestSegment)
                    name = "Drop";
                else if (segmentEnergy[s] < median * 0.85)
                    name = "Breakdown";
                else if (s > 0 && s <= loudestSegment && segmentEnergy[s] > segmentEnergy[s - 1] * 1.02)
                    name = "Build";
                else
                    name = "Groove";

                for (size_t i = segments[s].first; i < segments[s].second; ++i)
                    labels[i] = name;
            }

            // Fewer than two boundaries that stand out means the analyser did not read a
            // structure, whatever the peak picker found. One band, no name, no claim.
            // One boundary that stands out is a track with two parts, and two parts can be
            // named: a quiet opening and a body is an intro and a drop. No boundary at all
            // is a track the analyser did not read, and that gets one neutral band.
            const bool confident = strongBoundaries >= 1 && segments.size() >= 2;

            result.blockRms = energy;
            result.sectionConfident = confident;
            result.strongestNovelty = strongestPeak;
            result.strongBoundaries = strongBoundaries;

            if (! confident)
            {
                result.sections.clear();
                result.sections.push_back ({ {}, 0, static_cast<int> (energy.size()) * barsPerBlock });
            }
            else
            {
                for (size_t i = 0; i < labels.size(); )
                {
                    size_t j = i;

                    while (j + 1 < labels.size() && labels[j + 1] == labels[i])
                        ++j;

                    result.sections.push_back ({ labels[i],
                                                 static_cast<int> (i) * barsPerBlock,
                                                 static_cast<int> (j - i + 1) * barsPerBlock });
                    i = j + 1;
                }
            }
        }
    }

    result.analysisSeconds = juce::Time::getMillisecondCounterHiRes() / 1000.0 - started;

    report (1.0);

    return result;
}

std::vector<double> TrackAnalyzer::autoCuePoints (const Result& result, double durationSeconds, int maxCues)
{
    std::vector<double> cues;

    if (maxCues <= 0 || result.bpm <= 0.0 || result.firstBeatSeconds < 0.0 || durationSeconds <= 0.0)
        return cues;

    const double beatSeconds = 60.0 / result.bpm;

    for (int i = 0; i < maxCues; ++i)
    {
        const double seconds = result.firstBeatSeconds
                               + static_cast<double> (i * autoCueEveryBeats) * beatSeconds;

        // A cue past the end of the track is a pad that jumps nowhere.
        if (seconds >= durationSeconds - 1.0e-6)
            break;

        cues.push_back (seconds);
    }

    return cues;
}

std::vector<TrackAnalyzer::AutoCue> TrackAnalyzer::autoCuePointsForSections (const Result& result,
                                                                             double durationSeconds,
                                                                             int maxCues)
{
    std::vector<AutoCue> cues;

    if (maxCues <= 0 || result.bpm <= 0.0 || result.firstBeatSeconds < 0.0 || durationSeconds <= 0.0)
        return cues;

    const double beatSeconds = 60.0 / result.bpm;
    const double firstDownbeat = result.firstBeatSeconds + result.barPhaseBeats * beatSeconds;

    struct Candidate
    {
        double seconds = 0.0;
        juce::String name;
        int barCount = 0;
        int order = 0;
    };

    std::vector<Candidate> candidates;

    for (size_t i = 0; i < result.sections.size(); ++i)
    {
        const auto& section = result.sections[i];

        // A band with no name is the analyser saying it did not read a structure. There is
        // nothing to call the cue, so there is no cue: a pad labelled with nothing is worse
        // than a pad that stays free for a hand.
        if (section.name.isEmpty())
            continue;

        const double seconds = firstDownbeat + static_cast<double> (section.startBar) * 4.0 * beatSeconds;

        if (seconds < 0.0 || seconds >= durationSeconds - 1.0e-6)
            continue;

        candidates.push_back ({ seconds, section.name, section.barCount, static_cast<int> (i) });
    }

    // More sections than pads: his order decides, not the length. He said keep eight and
    // choose the most important, and named the order himself: the drop and the groove
    // first, then the build and the breakdown, then the ends of the track. A total order
    // with the bar count and then the position as tie breaks, so the same track always
    // lands the same way and nothing depends on how the sections happened to be ordered.
    if (static_cast<int> (candidates.size()) > maxCues)
    {
        auto rankOf = [] (const juce::String& sectionName)
        {
            if (sectionName == "Drop")      return 0;
            if (sectionName == "Groove")    return 1;
            if (sectionName == "Build")     return 2;
            if (sectionName == "Breakdown") return 3;
            if (sectionName == "Intro")     return 4;
            if (sectionName == "Outro")     return 5;

            return 6;
        };

        std::stable_sort (candidates.begin(), candidates.end(),
                          [&rankOf] (const Candidate& a, const Candidate& b)
                          {
                              const int rankA = rankOf (a.name);
                              const int rankB = rankOf (b.name);

                              if (rankA != rankB)
                                  return rankA < rankB;

                              if (a.barCount != b.barCount)
                                  return a.barCount > b.barCount;

                              return a.order < b.order;
                          });
        candidates.resize (static_cast<size_t> (maxCues));
    }

    std::stable_sort (candidates.begin(), candidates.end(),
                      [] (const Candidate& a, const Candidate& b) { return a.seconds < b.seconds; });

    for (const auto& candidate : candidates)
        cues.push_back ({ candidate.seconds, candidate.name });

    // Pads no section start claimed come from the sixteen-beat grid, so a track with two
    // sections still fills its bank. A fill within two beats of a section cue is
    // dropped: two pads that jump to the same place are one pad.
    for (int i = 0; static_cast<int> (cues.size()) < maxCues && i < 512; ++i)
    {
        const double seconds = result.firstBeatSeconds
                               + static_cast<double> (i * autoCueEveryBeats) * beatSeconds;

        if (seconds >= durationSeconds - 1.0e-6)
            break;

        // Four beats, not two: at two, a grid pad a hair over two beats before a section
        // start survived, and the bank held two pads 0.94 s apart that jump to the same
        // place. A jump under a bar from the one next to it is not a second jump.
        bool tooClose = false;

        for (const auto& cue : cues)
            if (std::abs (cue.seconds - seconds) < 4.0 * beatSeconds)
                tooClose = true;

        if (! tooClose)
            cues.push_back ({ seconds, {} });
    }

    std::stable_sort (cues.begin(), cues.end(),
                      [] (const AutoCue& a, const AutoCue& b) { return a.seconds < b.seconds; });

    return cues;
}

std::vector<TrackAnalyzer::CueOnset> TrackAnalyzer::cueOnsets (const juce::AudioBuffer<float>& audio,
                                                               double sampleRate,
                                                               const std::vector<double>& cues)
{
    std::vector<CueOnset> measures (cues.size());

    if (cues.empty() || sampleRate <= 0.0)
        return measures;

    const auto env = buildOnsetEnvelope (audio, sampleRate);
    const int frames = static_cast<int> (env.values.size());

    if (frames < 4)
        return measures;

    const double frameSeconds = static_cast<double> (hopSize) / sampleRate;
    const int searchFrames = juce::jmax (2, static_cast<int> (0.25 / frameSeconds));
    const int medianFrames = juce::jmax (searchFrames * 2, static_cast<int> (1.0 / frameSeconds));

    for (size_t i = 0; i < cues.size(); ++i)
    {
        const int centre = juce::jlimit (0, frames - 1, static_cast<int> (std::llround (cues[i] / frameSeconds)));

        // The nearest onset peak within a quarter of a second, not the loudest one:
        // a clap on the off-beat is often louder than the kick, and picking the loudest
        // would blame the cue for landing on the beat it was placed on.
        int bestFrame = -1;
        float bestValue = 0.0f;
        double bestDistance = 1.0e9;

        for (int frame = juce::jmax (1, centre - searchFrames);
             frame <= juce::jmin (frames - 2, centre + searchFrames); ++frame)
        {
            const float value = env.values[static_cast<size_t> (frame)];

            const bool isPeak = value >= env.values[static_cast<size_t> (frame - 1)]
                                && value > env.values[static_cast<size_t> (frame + 1)];

            if (! isPeak)
                continue;

            const double distance = std::abs (static_cast<double> (frame) * frameSeconds - cues[i]);

            if (distance < bestDistance)
            {
                bestDistance = distance;
                bestFrame = frame;
                bestValue = value;
            }
        }

        if (bestFrame < 0)
            continue;

        // The median onset around that point, so a loud chorus does not make a quiet
        // verse look like a missed beat.
        std::vector<float> around;

        for (int frame = juce::jmax (0, centre - medianFrames);
             frame <= juce::jmin (frames - 1, centre + medianFrames); ++frame)
            around.push_back (env.values[static_cast<size_t> (frame)]);

        if (around.empty())
            continue;

        std::nth_element (around.begin(), around.begin() + static_cast<long> (around.size() / 2), around.end());
        const float median = around[around.size() / 2];

        measures[i].nearestMs = (static_cast<double> (bestFrame) * frameSeconds - cues[i]) * 1000.0;
        measures[i].ratio = median > 0.0f ? static_cast<double> (bestValue / median) : 0.0;
        measures[i].found = true;
    }

    return measures;
}

} // namespace blendy
