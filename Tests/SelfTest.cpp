/**
    Offline verification harness.

    Loads (or synthesises) two tracks, analyses them, plays them through the real
    engine, fires one automated transition, renders the result to a WAV file and
    prints measured numbers as JSON.

    No GUI, no audio device, no network. Runs identically on macOS, Windows and
    Linux CI.
*/

#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

#include "Analysis/TrackAnalyzer.h"
#include "Audio/CueFeed.h"
#include "Audio/MixEngine.h"
#include "Library/LibraryModel.h"
#include "Midi/MidiMapping.h"
#include "Audio/TapTempo.h"
#include "Queue/AutoMixQueue.h"

using namespace blendy;

namespace
{
// Allocations are counted only while a case asks for it. The point is the audio callback:
// a knob moving used to call JUCE's coefficient makers every 64 samples, and each of those
// allocates. A number from this counter is the only honest answer to "does the callback
// allocate", because reading the code cannot see inside JUCE.
std::atomic<long long> allocationCount { 0 };
std::atomic<bool> countingAllocations { false };
}

void* operator new (std::size_t size)
{
    if (countingAllocations.load (std::memory_order_relaxed))
        allocationCount.fetch_add (1, std::memory_order_relaxed);

    if (auto* memory = std::malloc (size == 0 ? 1 : size))
        return memory;

    throw std::bad_alloc();
}

void operator delete (void* memory) noexcept { std::free (memory); }
void operator delete (void* memory, std::size_t) noexcept { std::free (memory); }

namespace
{

constexpr double engineRate = 48000.0;
constexpr int blockSize = 256;

struct Options
{
    bool synthetic = false;
    juce::String outDir = "selftest-out";
    juce::StringArray tracks;
    int beats = 8;
    double prerollSeconds = 2.0;
    bool stretchLevels = false;
    bool performance = false;
    bool library = false;
    bool midi = false;
    bool record = false;
    bool cue = false;
    bool limiter = false;
    bool queue = false;
    bool filter = false;
    bool echo = false;
    bool reverb = false;
    bool tap = false;
    bool armed = false;
    bool structure = false;
    bool handover = false;
    bool echoRate = false;
    bool leadIn = false;
    bool keys = false;
    bool autoCue = false;
    bool routing = false;
    bool eqCoeff = false;
    bool eqAlloc = false;
    bool transitionLength = false;
    bool phrases = false;
    bool stages = false;
    bool tail = false;
    int makeLongSeconds = 0;   // write a fixture long enough that analysis takes a while
    bool audioCheck = false;   // measure the audio path: levels, sync drift, crossfader, pitch
    double cueFeedSeconds = 0.0;   // how long to run the two device cue feed for
    bool nullCheck = false;        // the deck at unity against the file it is playing
    bool interpCheck = false;      // what the 44.1 to 48 read path does to a pure tone
    bool deckCheck = false;    // one deck, ten seconds, does it run at the rate it claims
    juce::String analyseFile;  // measure one real file: tempo, key, sections, cues
};

Options parseOptions (int argc, char** argv)
{
    Options options;

    for (int i = 1; i < argc; ++i)
    {
        const juce::String arg = juce::String::fromUTF8 (argv[i]);

        if (arg == "--synthetic")
            options.synthetic = true;
        else if (arg == "--stretch-levels")
            options.stretchLevels = true;
        else if (arg == "--performance")
            options.performance = true;
        else if (arg == "--library")
            options.library = true;
        else if (arg == "--midi")
            options.midi = true;
        else if (arg == "--record")
            options.record = true;
        else if (arg == "--cue")
            options.cue = true;
        else if (arg == "--limiter")
            options.limiter = true;
        else if (arg == "--queue")
            options.queue = true;
        else if (arg == "--filter")
            options.filter = true;
        else if (arg == "--echo")
            options.echo = true;
        else if (arg == "--reverb")
            options.reverb = true;
        else if (arg == "--tap")
            options.tap = true;
        else if (arg == "--armed")
            options.armed = true;
        else if (arg == "--structure")
            options.structure = true;
        else if (arg == "--handover")
            options.handover = true;
        else if (arg == "--echorate")
            options.echoRate = true;
        else if (arg == "--leadin")
            options.leadIn = true;
        else if (arg == "--keys")
            options.keys = true;
        else if (arg == "--autocue")
            options.autoCue = true;
        else if (arg == "--routing")
            options.routing = true;
        else if (arg == "--eqcoeff")
            options.eqCoeff = true;
        else if (arg == "--eqalloc")
            options.eqAlloc = true;
        else if (arg == "--transitionlength")
            options.transitionLength = true;
        else if (arg == "--phrases")
            options.phrases = true;
        else if (arg == "--stages")
            options.stages = true;
        else if (arg == "--tail")
            options.tail = true;
        else if (arg == "--analyse" && i + 1 < argc)
            options.analyseFile = juce::String::fromUTF8 (argv[++i]);
        else if (arg == "--deckcheck")
            options.deckCheck = true;
        else if (arg == "--audiocheck")
            options.audioCheck = true;
        else if (arg == "--null")
            options.nullCheck = true;
        else if (arg == "--interp")
            options.interpCheck = true;
        else if (arg == "--cuefeed" && i + 1 < argc)
            options.cueFeedSeconds = juce::String (argv[++i]).getDoubleValue();
        else if (arg == "--makelong" && i + 1 < argc)
            options.makeLongSeconds = juce::String (argv[++i]).getIntValue();
        else if (arg == "--out" && i + 1 < argc)
            options.outDir = juce::String::fromUTF8 (argv[++i]);
        else if (arg == "--beats" && i + 1 < argc)
            options.beats = juce::String (argv[++i]).getIntValue();
        else if (! arg.startsWith ("--"))
            options.tracks.add (arg);
    }

    return options;
}

/** A musically structured test track: kick, hats, bass and a triad pad. */
juce::AudioBuffer<float> makeSyntheticTrack (double bpm, int rootPitchClass, bool minor,
                                             double seconds, double sampleRate,
                                             double leadInSeconds = 0.0)
{
    const int numSamples = static_cast<int> (seconds * sampleRate);
    const int leadInSamples = static_cast<int> (leadInSeconds * sampleRate);
    juce::AudioBuffer<float> buffer (2, numSamples);
    buffer.clear();

    const double beatSeconds = 60.0 / bpm;
    const int beats = static_cast<int> (seconds / beatSeconds);
    const double twoPi = juce::MathConstants<double>::twoPi;

    auto pitchToHz = [] (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); };

    const int third = minor ? 3 : 4;
    const int chordNotes[3] = { 48 + rootPitchClass, 48 + rootPitchClass + third, 48 + rootPitchClass + 7 };

    juce::Random random (12345);

    for (int beat = 0; beat < beats; ++beat)
    {
        const double startTime = beat * beatSeconds;
        const int startSample = leadInSamples + static_cast<int> (startTime * sampleRate);

        // Kick on every beat.
        const int kickLength = static_cast<int> (0.16 * sampleRate);
        for (int i = 0; i < kickLength && startSample + i < numSamples; ++i)
        {
            const double t = i / sampleRate;
            const double env = std::exp (-t * 22.0);
            const double freq = 55.0 + 70.0 * std::exp (-t * 35.0);
            const float sample = static_cast<float> (0.85 * env * std::sin (twoPi * freq * t));
            buffer.addSample (0, startSample + i, sample);
            buffer.addSample (1, startSample + i, sample);
        }

        // Hat on the offbeat.
        const int hatStart = startSample + static_cast<int> (0.5 * beatSeconds * sampleRate);
        const int hatLength = static_cast<int> (0.04 * sampleRate);
        for (int i = 0; i < hatLength && hatStart + i < numSamples; ++i)
        {
            const double t = i / sampleRate;
            const float noise = static_cast<float> (random.nextFloat() * 2.0f - 1.0f);
            const float sample = static_cast<float> (0.12 * std::exp (-t * 90.0) * noise);
            buffer.addSample (0, hatStart + i, sample);
            buffer.addSample (1, hatStart + i, sample);
        }

        // Bass note every beat, root / root / fifth / root pattern.
        const int bassMidi = chordNotes[(beat % 4 == 2) ? 2 : 0] - 12;
        const int bassLength = static_cast<int> (beatSeconds * 0.9 * sampleRate);
        for (int i = 0; i < bassLength && startSample + i < numSamples; ++i)
        {
            const double t = i / sampleRate;
            const double env = std::min (1.0, t * 60.0) * std::exp (-t * 3.0);
            const float sample = static_cast<float> (0.30 * env * std::sin (twoPi * pitchToHz (bassMidi) * t));
            buffer.addSample (0, startSample + i, sample);
            buffer.addSample (1, startSample + i, sample);
        }

        // Chord pad, one chord per bar.
        if (beat % 4 == 0)
        {
            const int padLength = static_cast<int> (beatSeconds * 4.0 * sampleRate);
            for (int i = 0; i < padLength && startSample + i < numSamples; ++i)
            {
                const double t = i / sampleRate;
                const double env = std::min (1.0, t * 4.0) * std::min (1.0, (padLength - i) / (0.1 * sampleRate));
                double sum = 0.0;
                for (int note : chordNotes)
                    sum += std::sin (twoPi * pitchToHz (note) * t);
                const float sample = static_cast<float> (0.06 * env * sum);
                buffer.addSample (0, startSample + i, sample);
                buffer.addSample (1, startSample + i, sample * 0.9f);
            }
        }
    }

    buffer.applyGain (0.7f);
    return buffer;
}

/** The same instruments as makeSyntheticTrack, arranged the way a house track is
    arranged: intro, build, drop, groove, breakdown, outro, each a known number of bars.
    A structure reading can then be checked against an answer it did not produce. */
juce::AudioBuffer<float> makeArrangedTrack (double bpm, double sampleRate)
{
    struct Section { const char* name; int bars; bool kick, hat, bass, pad, stab; float gain; };
    static const Section sections[] = {
        { "Intro",     16, true,  true,  false, false, false, 0.75f },
        { "Build",     24, true,  true,  true,  true,  false, 0.90f },
        { "Drop",      16, true,  true,  true,  true,  true,  1.00f },
        { "Groove",    28, true,  true,  true,  true,  false, 0.92f },
        { "Breakdown", 16, false, false, true,  true,  false, 0.72f },
        { "Outro",     28, true,  true,  false, false, false, 0.75f },
    };

    int totalBars = 0;
    for (const auto& section : sections)
        totalBars += section.bars;

    const double beatSeconds = 60.0 / bpm;
    const double barSeconds = beatSeconds * 4.0;
    const double seconds = totalBars * barSeconds;
    const int numSamples = static_cast<int> (seconds * sampleRate) + 1;
    const int beats = totalBars * 4;
    const double twoPi = juce::MathConstants<double>::twoPi;

    juce::AudioBuffer<float> buffer (2, numSamples);
    buffer.clear();

    auto pitchToHz = [] (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); };
    const int chordNotes[3] = { 48, 52, 55 };

    juce::Random random (4242);

    for (int beat = 0; beat < beats; ++beat)
    {
        const int bar = beat / 4;
        int barStart = 0;
        const Section* section = &sections[0];
        for (const auto& candidate : sections)
        {
            if (bar >= barStart && bar < barStart + candidate.bars)
            {
                section = &candidate;
                break;
            }
            barStart += candidate.bars;
        }

        const int startSample = static_cast<int> (beat * beatSeconds * sampleRate);
        const float gain = section->gain;

        if (section->kick)
        {
            const int kickLength = static_cast<int> (0.16 * sampleRate);
            for (int i = 0; i < kickLength && startSample + i < numSamples; ++i)
            {
                const double t = i / sampleRate;
                const double env = std::exp (-t * 22.0);
                const double freq = 55.0 + 70.0 * std::exp (-t * 35.0);
                const float sample = static_cast<float> (0.85 * gain * env * std::sin (twoPi * freq * t));
                buffer.addSample (0, startSample + i, sample);
                buffer.addSample (1, startSample + i, sample);
            }
        }

        if (section->hat)
        {
            const int hatStart = startSample + static_cast<int> (0.5 * beatSeconds * sampleRate);
            const int hatLength = static_cast<int> (0.04 * sampleRate);
            for (int i = 0; i < hatLength && hatStart + i < numSamples; ++i)
            {
                const double t = i / sampleRate;
                const float noise = static_cast<float> (random.nextFloat() * 2.0f - 1.0f);
                const float sample = static_cast<float> (0.12 * gain * std::exp (-t * 90.0) * noise);
                buffer.addSample (0, hatStart + i, sample);
                buffer.addSample (1, hatStart + i, sample);
            }
        }

        if (section->bass)
        {
            const int bassMidi = chordNotes[(beat % 4 == 2) ? 2 : 0] - 12;
            const int bassLength = static_cast<int> (beatSeconds * 0.9 * sampleRate);
            for (int i = 0; i < bassLength && startSample + i < numSamples; ++i)
            {
                const double t = i / sampleRate;
                const double env = std::min (1.0, t * 60.0) * std::exp (-t * 3.0);
                const float sample = static_cast<float> (0.30 * gain * env * std::sin (twoPi * pitchToHz (bassMidi) * t));
                buffer.addSample (0, startSample + i, sample);
                buffer.addSample (1, startSample + i, sample);
            }
        }

        if (section->pad && beat % 4 == 0)
        {
            const int padLength = static_cast<int> (beatSeconds * 4.0 * sampleRate);
            for (int i = 0; i < padLength && startSample + i < numSamples; ++i)
            {
                const double t = i / sampleRate;
                const double env = std::min (1.0, t * 4.0) * std::min (1.0, (padLength - i) / (0.1 * sampleRate));
                double sum = 0.0;
                for (int note : chordNotes)
                    sum += std::sin (twoPi * pitchToHz (note) * t);
                const float sample = static_cast<float> (0.06 * gain * env * sum);
                buffer.addSample (0, startSample + i, sample);
                buffer.addSample (1, startSample + i, sample * 0.9f);
            }
        }

        if (section->stab)
        {
            const int stabStart = startSample + static_cast<int> (0.5 * beatSeconds * sampleRate);
            const int stabLength = static_cast<int> (0.18 * sampleRate);
            for (int i = 0; i < stabLength && stabStart + i < numSamples; ++i)
            {
                const double t = i / sampleRate;
                const double env = std::exp (-t * 14.0);
                double sum = 0.0;
                for (int note : chordNotes)
                    sum += std::sin (twoPi * pitchToHz (note + 12) * t);
                const float sample = static_cast<float> (0.10 * env * sum);
                buffer.addSample (0, stabStart + i, sample);
                buffer.addSample (1, stabStart + i, sample);
            }
        }
    }

    buffer.applyGain (0.7f);
    return buffer;
}

bool writeWav (const juce::File& file, const juce::AudioBuffer<float>& buffer, double sampleRate)
{
    file.deleteFile();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());

    if (stream == nullptr)
        return false;

    std::unique_ptr<juce::AudioFormatWriter> writer (
        format.createWriterFor (stream.get(), sampleRate, static_cast<unsigned int> (buffer.getNumChannels()), 24, {}, 0));

    if (writer == nullptr)
        return false;

    stream.release();
    return writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
}

bool loadAudio (const juce::File& file, juce::AudioBuffer<float>& buffer, double& sampleRate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
        return false;

    sampleRate = reader->sampleRate;
    buffer.setSize (2, static_cast<int> (reader->lengthInSamples));
    buffer.clear();
    reader->read (&buffer, 0, static_cast<int> (reader->lengthInSamples), 0, true, true);
    return true;
}

double maxAbsDelta (const juce::AudioBuffer<float>& buffer, int start, int length)
{
    double maxDelta = 0.0;
    const int end = juce::jmin (buffer.getNumSamples(), start + length);

    for (int i = juce::jmax (1, start); i < end; ++i)
    {
        const double delta = std::abs (static_cast<double> (buffer.getSample (0, i))
                                       - static_cast<double> (buffer.getSample (0, i - 1)));
        maxDelta = std::max (maxDelta, delta);
    }

    return maxDelta;
}

double rmsDb (const juce::AudioBuffer<float>& buffer, int start, int length)
{
    const int end = juce::jmin (buffer.getNumSamples(), start + length);
    if (end <= start)
        return -120.0;

    double sum = 0.0;
    for (int i = start; i < end; ++i)
    {
        const double s = buffer.getSample (0, i);
        sum += s * s;
    }

    const double rms = std::sqrt (sum / static_cast<double> (end - start));
    return juce::Decibels::gainToDecibels (rms, -120.0);
}

/** The level of one frequency in one window, by the Goertzel recurrence: a single bin of
    the DFT, which is what a measurement of one tone in a mix needs. */
double toneDb (const juce::AudioBuffer<float>& buffer, int start, int length,
               double frequency, double sampleRate)
{
    const int end = juce::jmin (buffer.getNumSamples(), start + length);

    if (end <= start)
        return -120.0;

    const double w = 2.0 * juce::MathConstants<double>::pi * frequency / sampleRate;
    const double coeff = 2.0 * std::cos (w);

    double s1 = 0.0, s2 = 0.0;

    for (int i = start; i < end; ++i)
    {
        const double s0 = buffer.getSample (0, i) + coeff * s1 - s2;
        s2 = s1;
        s1 = s0;
    }

    const double power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
    const double amplitude = 2.0 * std::sqrt (std::max (0.0, power)) / static_cast<double> (end - start);

    return juce::Decibels::gainToDecibels (amplitude, -120.0);
}

/** Rough spectral centroid over one window, using a Goertzel-free DFT bin sweep. */
double spectralCentroid (const juce::AudioBuffer<float>& buffer, int start, int length, double sampleRate)
{
    juce::dsp::FFT fft (10);
    constexpr int fftSize = 1024;
    std::vector<float> data (2 * fftSize, 0.0f);

    const int offset = juce::jlimit (0, juce::jmax (0, buffer.getNumSamples() - fftSize), start);
    for (int i = 0; i < fftSize; ++i)
        data[static_cast<size_t> (i)] = buffer.getSample (0, offset + i)
                                      * (0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                                 * static_cast<float> (i) / static_cast<float> (fftSize - 1)));

    fft.performFrequencyOnlyForwardTransform (data.data());

    double weighted = 0.0, total = 0.0;
    const double binHz = sampleRate / fftSize;
    for (int bin = 1; bin < fftSize / 2; ++bin)
    {
        const double magnitude = data[static_cast<size_t> (bin)];
        weighted += magnitude * bin * binHz;
        total += magnitude;
    }

    juce::ignoreUnused (length);
    return total > 0.0 ? weighted / total : 0.0;
}

juce::String jsonEscape (const juce::String& text)
{
    return text.replace ("\\", "\\\\").replace ("\"", "\\\"");
}

} // namespace

int main (int argc, char** argv)
{
    const Options options = parseOptions (argc, argv);

    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile (options.outDir);
    outDir.createDirectory();

    // ---- Every key, name against Camelot code ---------------------------------
    //
    // A DJ reads the key off the wheel, so the name and the number have to say the same
    // thing. The canonical pairs are written out here from the wheel itself rather than
    // derived from the app's tables, so a wrong table cannot agree with itself and pass.
    // ---- A fixture long enough to watch the analysing state -------------------
    //
    // Every other fixture analyses in well under a second, so a proof that watches the
    // deck while it analyses has nothing to watch. This one is minutes long, which is
    // what a real track is.
    // ---- One deck on its own, to see whether it runs at the speed it claims ----
    if (options.deckCheck)
    {
        const double dr = engineRate;
        // 500 divides 48000 exactly, so "ten seconds" is ten seconds. 512 does not, and
        // the truncation made the deck look like it ran eight tenths of a percent slow.
        const int db = 500;

        TrackInfo info;
        info.title = "deck";
        info.bpm = 124.0;
        info.bpmConfidence = 1.0;
        info.durationSeconds = 90.0;
        info.sampleRate = dr;
        info.numChannels = 2;

        auto loaded = std::make_shared<Deck::LoadedTrack>();
        loaded->audio = std::make_shared<juce::AudioBuffer<float>> (makeSyntheticTrack (124.0, 0, false, 90.0, dr));
        loaded->info = info;
        loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
        loaded->peaksMax.assign (Deck::numPeaks, 0.0f);

        Deck deck;
        deck.prepare (dr, db);
        deck.setTrack (loaded);
        deck.setRate (1.0);
        deck.setPlaying (true);

        juce::AudioBuffer<float> out (2, db);

        const int blocks = static_cast<int> (dr / db) * 10;   // ten seconds

        for (int i = 0; i < blocks; ++i)
        {
            out.clear();
            deck.render (out, db);
        }

        std::printf ("{\"deckCheck\": {\"secondsRendered\": 10.0, \"positionSeconds\": %.4f, "
                     "\"shortfallSeconds\": %.4f}}\n",
                     deck.getPositionSeconds(), 10.0 - deck.getPositionSeconds());
        std::fflush (stdout);
        return 0;
    }

    // ---- The audio path, measured -------------------------------------------
    //
    // What he will judge with his ears, turned into numbers a runner can report with no
    // output device: the levels, whether two synced decks stay together, what the
    // crossfader does to the mix, and whether the tempo moves the pitch.
    // The two device cue feed, run for as long as it is asked for. Two audio devices are
    // two clocks, and a cue mix handed from one to the other drifts apart unless the reader
    // corrects itself. This pushes a ramp into the ring at the master's rate and pulls it
    // back at a cue rate that is deliberately wrong by seven parts in a thousand, which is
    // far more than two real devices ever differ by, and reports what the correction did.
    // ---- the null test ------------------------------------------------------
    //
    // Play a file at its own rate through the deck and subtract what comes out from what
    // went in. Anything the deck adds that is not the interpolation itself - a gain, a
    // filter that is supposed to be bypassed, a DC offset, a fade at the top - shows up
    // here as a residual, and a residual of zero is the only honest answer to "is the
    // sound untouched".
    //
    // A 48 kHz file into a 48 kHz deck at rate 1.000 is the case where nothing has to be
    // interpolated: the read position lands on whole samples, so the output must be the
    // input, bit for bit.
    if (options.nullCheck)
    {
        const double nullRate = 48000.0;
        const int block = 512;
        const double seconds = 6.0;

        auto source = makeSyntheticTrack (124.0, 0, false, seconds, nullRate);

        Deck deck;
        deck.prepare (nullRate, block);

        auto loaded = std::make_shared<Deck::LoadedTrack>();
        loaded->audio = std::make_shared<juce::AudioBuffer<float>> (source);
        loaded->info.title = "null";
        loaded->info.sampleRate = nullRate;
        loaded->info.bpm = 124.0;
        loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
        loaded->peaksMax.assign (Deck::numPeaks, 0.0f);

        deck.setTrack (loaded);
        deck.setRate (1.0);
        deck.setGainDb (0.0f);
        deck.setTrimDb (0.0f);

        for (int band = 0; band < Deck::numEqBands; ++band)
            deck.setEqDb (band, 0.0f);

        deck.setFilterAmount (0.0f);
        deck.setPlaying (true);

        juce::AudioBuffer<float> out (2, block);

        const int channels = juce::jmin (2, source.getNumChannels());
        const int total = static_cast<int> (seconds * nullRate);
        double peak = 0.0;
        double sumSquares = 0.0;
        double sourcePeak = 0.0;
        int compared = 0;
        int firstBad = -1;
        int nonZero = 0;
        double peakAfterStartup = 0.0;
        juce::String firstDiffs;

        for (int done = 0; done + block <= total; done += block)
        {
            out.clear();
            deck.render (out, block);

            for (int ch = 0; ch < channels; ++ch)
            {
                const float* in = source.getReadPointer (ch);
                const float* produced = out.getReadPointer (ch);

                for (int i = 0; i < block; ++i)
                {
                    const double diff = static_cast<double> (produced[i]) - static_cast<double> (in[done + i]);
                    const double mag = std::abs (diff);

                    sourcePeak = juce::jmax (sourcePeak, std::abs (static_cast<double> (in[done + i])));

                    if (mag > peak)
                        peak = mag;

                    if (mag > 0.0 && firstBad < 0)
                        firstBad = done + i;

                    if (mag > 1.0e-9)
                        ++nonZero;

                    if (done + i >= 64)
                        peakAfterStartup = juce::jmax (peakAfterStartup, mag);

                    // The first samples, sample by sample: a difference that is the file
                    // scaled by a hair is a gain, and one that decays is a transient, and
                    // the two are told apart by looking rather than by guessing.
                    if (done + i < 8)
                        firstDiffs << (firstDiffs.isEmpty() ? "" : " ")
                                   << juce::String (produced[i], 8) << "/"
                                   << juce::String (in[done + i], 8);

                    sumSquares += diff * diff;
                    ++compared;
                }
            }
        }

        const double rms = compared > 0 ? std::sqrt (sumSquares / static_cast<double> (compared)) : 0.0;
        const double rmsDb = rms > 0.0 ? 20.0 * std::log10 (rms) : -200.0;
        const double peakDb = peak > 0.0 ? 20.0 * std::log10 (peak) : -200.0;
        const bool exact = peak == 0.0;

        std::printf ("{\"null\": {\"seconds\": %.1f, \"samplesCompared\": %d, "
                     "\"sourcePeak\": %.6f, \"maxDiff\": %.9f, \"maxDiffDb\": %.1f, "
                     "\"rmsDiffDb\": %.1f, \"firstDifferenceSample\": %d, "
                     "\"samplesOver1e-9\": %d, \"peakAfterStartup\": %.9f, "
                     "\"firstSamples\": \"%s\", \"exact\": %s}}\n",
                     seconds, compared, sourcePeak, peak, peakDb, rmsDb, firstBad,
                     nonZero, peakAfterStartup, firstDiffs.toRawUTF8(),
                     exact ? "true" : "false");
        std::fflush (stdout);
        return 0;
    }

    // ---- the read path, in decibels ----------------------------------------
    //
    // A 44.1 kHz file on a 48 kHz device is resampled at every sample. This measures what
    // that costs: a pure tone in, the tone plus everything else out, in dB below the tone.
    // It is the number behind "it does not sound like the file".
    if (options.interpCheck)
    {
        const double sourceRate = 44100.0;
        const double engineRate = 48000.0;
        const int block = 512;
        const double seconds = 2.0;
        const double frequency = 1000.0;      // two thousand whole cycles in two seconds
        const int sourceFrames = static_cast<int> (sourceRate * seconds);

        juce::AudioBuffer<float> source (2, sourceFrames);

        for (int i = 0; i < sourceFrames; ++i)
        {
            const float value = 0.5f * std::sin (2.0 * juce::MathConstants<double>::pi
                                                 * frequency * i / sourceRate);
            source.setSample (0, i, value);
            source.setSample (1, i, value);
        }

        std::printf ("{\"interp\": {\"sourceRate\": %.0f, \"engineRate\": %.0f, \"tones\": [",
                     sourceRate, engineRate);

        bool firstTone = true;

        // The last case is the same tone at the engine's own rate: nothing has to be
        // resampled at all, so whatever is left is the rest of the deck, not the read path.
        struct ToneCase { double hz; double rate; };

        for (const auto testCase : { ToneCase { 1000.0, sourceRate },
                                     ToneCase { 5000.0, sourceRate },
                                     ToneCase { 10000.0, sourceRate },
                                     ToneCase { 1000.0, engineRate },
                                     ToneCase { 10000.0, engineRate } })
        {
            const double tone = testCase.hz;
            const double fileRate = testCase.rate;
            const int caseFrames = static_cast<int> (fileRate * seconds);

            juce::AudioBuffer<float> toneSource (2, caseFrames);

            for (int i = 0; i < caseFrames; ++i)
            {
                const float value = 0.5f * std::sin (2.0 * juce::MathConstants<double>::pi
                                                     * tone * i / fileRate);
                toneSource.setSample (0, i, value);
                toneSource.setSample (1, i, value);
            }

            Deck deck;
            deck.prepare (engineRate, block);

            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (toneSource);
            loaded->info.title = "tone";
            loaded->info.sampleRate = fileRate;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);

            deck.setTrack (loaded);
            deck.setRate (1.0);
            deck.setPlaying (true);

            const int total = static_cast<int> (engineRate * seconds);
            std::vector<float> captured;
            captured.reserve (static_cast<size_t> (total));

            juce::AudioBuffer<float> out (2, block);

            while (static_cast<int> (captured.size()) < total)
            {
                out.clear();
                deck.render (out, block);

                const int want = juce::jmin (block, total - static_cast<int> (captured.size()));

                for (int i = 0; i < want; ++i)
                    captured.push_back (out.getSample (0, i));
            }

            // Skip the first tenth of a second, then project onto the tone: the fundamental
            // is one number and everything that is not it is the error.
            // Both ends are excluded: the first tenth of a second is the deck settling, and
            // the last of it is the file running out, where the deck writes silence and the
            // residual would be that silence rather than the read path.
            const int skip = static_cast<int> (engineRate * 0.1);
            const int tail = static_cast<int> (engineRate * 0.1);
            const int count = static_cast<int> (captured.size()) - skip - tail;
            double sumSin = 0.0;
            double sumCos = 0.0;
            double sumSquares = 0.0;

            for (int i = 0; i < count; ++i)
            {
                const double phase = 2.0 * juce::MathConstants<double>::pi * tone * i / engineRate;
                const double value = captured[static_cast<size_t> (skip + i)];
                sumSin += value * std::sin (phase);
                sumCos += value * std::cos (phase);
                sumSquares += value * value;
            }

            const double amplitude = 2.0 * std::sqrt (sumSin * sumSin + sumCos * sumCos) / count;
            const double signalRms = amplitude / std::sqrt (2.0);

            // The residual is subtracted sample by sample rather than taken as a difference
            // of two energies: at these levels the subtraction cancels most of the signal
            // and the floor it leaves is the arithmetic's, not the resampler's.
            const double a = 2.0 * sumSin / count;
            const double b = 2.0 * sumCos / count;
            double errorSquares = 0.0;

            for (int i = 0; i < count; ++i)
            {
                const double phase = 2.0 * juce::MathConstants<double>::pi * tone * i / engineRate;
                const double fitted = a * std::sin (phase) + b * std::cos (phase);
                const double residual = captured[static_cast<size_t> (skip + i)] - fitted;
                errorSquares += residual * residual;
            }

            const double errorRms = std::sqrt (errorSquares / count);
            const double thdDb = errorRms > 0.0 ? 20.0 * std::log10 (errorRms / signalRms) : -200.0;

            if (std::getenv ("BLENDY_INTERP_DEBUG") != nullptr)
            {
                double worst = 0.0;
                int worstAt = 0;

                for (int i = 0; i < count; ++i)
                {
                    const double phase = 2.0 * juce::MathConstants<double>::pi * tone * i / engineRate;
                    const double fitted = a * std::sin (phase) + b * std::cos (phase);
                    const double diff = std::abs (captured[static_cast<size_t> (skip + i)] - fitted);

                    if (diff > worst)
                    {
                        worst = diff;
                        worstAt = i;
                    }
                }

                for (int k = 0; k < 6; ++k)
                {
                    const int i = worstAt + k;
                    const double phase = 2.0 * juce::MathConstants<double>::pi * tone * i / engineRate;
                    const double fitted = a * std::sin (phase) + b * std::cos (phase);
                    std::fprintf (stderr, "  hz %.0f fileRate %.0f i=%d got %.9f fit %.9f diff %.3e\n",
                                  tone, fileRate, i, captured[static_cast<size_t> (skip + i)], fitted,
                                  captured[static_cast<size_t> (skip + i)] - fitted);
                }
            }

            std::printf ("%s{\"hz\": %.0f, \"fileRate\": %.0f, \"amplitude\": %.6f, \"thdPlusNdb\": %.1f}",
                         firstTone ? "" : ", ", tone, fileRate, amplitude, thdDb);
            firstTone = false;
        }

        std::printf ("]}}\n");
        std::fflush (stdout);
        return 0;
    }

    if (options.cueFeedSeconds > 0.0)
    {
        const double masterRate = 48000.0;
        const double cueRate = masterRate * 1.0007;      // the cue device runs fast
        const int block = 512;
        const auto totalBlocks = static_cast<juce::int64> (options.cueFeedSeconds * masterRate / block);

        // On the heap, not the stack. The ring is 768 KB, and the Windows runner gives a
        // thread one megabyte: as a local it reserved the whole frame at entry, so every
        // mode of this binary died before it printed a line, --structure included.
        auto feedOwner = std::make_unique<CueFeed>();
        CueFeed& feed = *feedOwner;
        feed.prepare (masterRate, cueRate);

        std::vector<float> pushL (static_cast<size_t> (block)), pushR (static_cast<size_t> (block));
        std::vector<float> pullL (static_cast<size_t> (block * 2)), pullR (static_cast<size_t> (block * 2));

        double cueDebt = 0.0;
        juce::int64 pushed = 0;
        int minFill = feed.capacityFrames;
        int maxFill = 0;
        int pulledBlocks = 0;
        float lastPulled = 0.0f;
        double worstAlignment = 0.0;
        double firstLatency = -1.0;
        double latencySpread = 0.0;

        for (juce::int64 b = 0; b < totalBlocks; ++b)
        {
            // A ramp that wraps once a second: the pulled value says which frame it came
            // from, so a feed that has slipped by a whole block is visible in the sample
            // rather than only in a buffer level.
            for (int i = 0; i < block; ++i)
            {
                const auto index = pushed + i;
                const auto value = static_cast<float> (index % 48000) / 48000.0f;
                pushL[static_cast<size_t> (i)] = value;
                pushR[static_cast<size_t> (i)] = -value;
            }

            feed.push (pushL.data(), pushR.data(), block);
            pushed += block;

            cueDebt += static_cast<double> (block) * (cueRate / masterRate);

            const int toPull = static_cast<int> (cueDebt);
            cueDebt -= toPull;

            if (toPull > 0 && toPull <= static_cast<int> (pullL.size()))
            {
                feed.pull (pullL.data(), pullR.data(), toPull);
                ++pulledBlocks;
                lastPulled = pullL[static_cast<size_t> (toPull - 1)];

                // The distance between what the master pushed and what the cue device got,
                // in frames: a constant is the buffer's own latency, and a feed that is
                // drifting shows this spreading. The spread, not the value, is the measure.
                // The ramp wraps once a second, so both sides are read modulo that second:
                // the constant difference between them is the buffer's own latency, and what
                // a drifting feed does is make that difference move.
                const double expectedIndex = std::fmod (static_cast<double> (pushed - 1), 48000.0);
                const double pulledIndex = static_cast<double> (lastPulled) * 48000.0;
                double latency = expectedIndex - pulledIndex;

                while (latency > 24000.0)
                    latency -= 48000.0;

                while (latency < -24000.0)
                    latency += 48000.0;

                // Only once the feed has primed: before that the reader is waiting by
                // design, and the distance between the two sides is the wait, not drift.
                if (! feed.hasStarted())
                    firstLatency = -1.0;
                else if (firstLatency < 0.0)
                    firstLatency = latency;

                if (firstLatency >= 0.0)
                    latencySpread = juce::jmax (latencySpread, std::abs (latency - firstLatency));

                worstAlignment = latencySpread;
            }

            if (feed.hasStarted())
            {
                const int fill = feed.fillFrames();
                minFill = juce::jmin (minFill, fill);
                maxFill = juce::jmax (maxFill, fill);
            }
        }

        const double rateRatio = masterRate / cueRate;
        const double correction = feed.correction();
        const double correctionError = std::abs (correction - rateRatio) / rateRatio;

        // The feed has to stay fed, stay aligned and settle on the ratio between the two
        // clocks. A second of alignment error is a slip; a few milliseconds is latency.
        const bool passed = feed.underrunFrames() == 0
                            && feed.overrunFrames() == 0
                            && minFill > 0
                            && correctionError < 0.002
                            && latencySpread < 0.05 * 48000.0;

        std::printf ("{\"cueFeed\": {\"seconds\": %.1f, \"blocks\": %lld, \"pulledBlocks\": %d, "
                     "\"minFill\": %d, \"maxFill\": %d, \"targetFill\": %d, "
                     "\"underruns\": %d, \"overruns\": %d, \"correction\": %.6f, "
                     "\"rateRatio\": %.6f, \"correctionError\": %.6f, \"latencySpreadFrames\": %.1f, "
                     "\"passed\": %s}}\n",
                     options.cueFeedSeconds, static_cast<long long> (totalBlocks), pulledBlocks,
                     minFill, maxFill, feed.targetFillFrames(),
                     feed.underrunFrames(), feed.overrunFrames(), correction,
                     rateRatio, correctionError, latencySpread,
                     passed ? "true" : "false");
        std::fflush (stdout);

        // This mode is the whole run: it needs no tracks, and falling through to the
        // track check would exit on a missing argument after a measurement that passed.
        return 0;
    }

    if (options.audioCheck)
    {
        const double acRate = engineRate;
        // 500 divides the sample rate exactly: with 512 the block count per second was
        // truncated from 93.75 to 93 and every time in this report was 0.8 percent short.
        const int acBlock = 500;

        auto makeTrack = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& info)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
            loaded->info = info;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            return loaded;
        };

        auto infoFor = [acRate] (const juce::String& title, double bpm, double seconds)
        {
            TrackInfo info;
            info.title = title;
            info.bpm = bpm;
            info.bpmConfidence = 1.0;
            info.firstBeatSeconds = 0.0;
            info.durationSeconds = seconds;
            info.sampleRate = acRate;
            info.numChannels = 2;
            return info;
        };

        const double seconds = 90.0;
        const auto infoA = infoFor ("A", 124.0, seconds);
        const auto infoB = infoFor ("B", 128.0, seconds);

        MixEngine engine;
        engine.prepare (acRate, acBlock);
        engine.deck (0).setTrack (makeTrack (makeSyntheticTrack (124.0, 0, false, seconds, acRate), infoA));
        engine.deck (1).setTrack (makeTrack (makeSyntheticTrack (128.0, 2, true, seconds, acRate), infoB));

        // Sync: the second deck is pulled to the first deck's tempo, which is what SYNC
        // does. Both start at the top of a bar.
        engine.deck (0).setRate (1.0);
        engine.deck (1).setRate (124.0 / 128.0);
        engine.setCrossfader (0.5f);
        engine.deck (0).setPlaying (true);
        engine.deck (1).setPlaying (true);

        // The beat as it is heard, which is the track's beat divided by the deck's rate:
        // a deck pulled to 124 from 128 has a shorter beat in source time and the same
        // beat in output time. Measuring the source beat made the phase walk by design.
        // Phase is a source position, so it is divided by the deck's rate to become a
        // position in the time the room hears. Comparing a source phase against an output
        // beat measures the rate difference, not the sync.
        const double beatA = 60.0 / 124.0;
        const double beatB = 60.0 / 128.0;
        const double rateA = 1.0;
        const double rateB = 124.0 / 128.0;

        juce::AudioBuffer<float> out (2, acBlock);
        double masterPeak = 0.0;
        double peakA = 0.0;
        double peakB = 0.0;
        double driftFirst = 0.0;
        double driftLast = 0.0;
        double driftWorst = 0.0;
        juce::String sweepText;
        int sweepCount = 0;

        const int blocksPerSecond = static_cast<int> (acRate / acBlock);
        const int totalBlocks = blocksPerSecond * 60;

        for (int i = 0; i < totalBlocks; ++i)
        {
            const double t = i * acBlock / acRate;

            if (t >= 30.0 && t < 40.0)
                engine.setCrossfader (static_cast<float> ((t - 30.0) / 10.0));
            else if (t >= 40.0)
                engine.setCrossfader (1.0f);

            out.clear();
            engine.render (out, acBlock);

            for (int ch = 0; ch < 2; ++ch)
            {
                const auto* d = out.getReadPointer (ch);

                for (int n = 0; n < acBlock; ++n)
                    masterPeak = juce::jmax (masterPeak, static_cast<double> (std::abs (d[n])));
            }

            peakA = juce::jmax (peakA, static_cast<double> (engine.deck (0).getPeakLevel()));
            peakB = juce::jmax (peakB, static_cast<double> (engine.deck (1).getPeakLevel()));

            if (i % blocksPerSecond == 0)
            {
                const double phaseA = std::fmod (engine.deck (0).getPositionSeconds(), beatA) / rateA;
                const double phaseB = std::fmod (engine.deck (1).getPositionSeconds(), beatB) / rateB;
                const double drift = (phaseA - phaseB) * 1000.0;

                if (i == 0)
                    driftFirst = drift;

                driftLast = drift;
                driftWorst = juce::jmax (driftWorst, std::abs (drift));

                if (t >= 30.0 && t < 40.0)
                {
                    double sum = 0.0;

                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const auto* d = out.getReadPointer (ch);

                        for (int n = 0; n < acBlock; ++n)
                            sum += d[n] * d[n];
                    }

                    sweepText << (sweepCount++ > 0 ? ", " : "")
                              << "{\"fader\": " << juce::String (engine.getCrossfader(), 2)
                              << ", \"rms\": " << juce::String (std::sqrt (sum / (2.0 * acBlock)), 4) << "}";
                }
            }
        }

        // Key lock: a tone, the tempo moved six percent, the fundamental measured. If the
        // pitch follows the tempo, key lock is not doing anything.
        // Long enough that a sweep of the crossfader does not run the tone out: the first
        // version used four seconds, and the deck simply reached the end of the track at
        // three quarters of the throw, which read as a fader that goes silent early.
        const double toneSeconds = 40.0;
        juce::AudioBuffer<float> tone (2, static_cast<int> (toneSeconds * acRate));

        for (int i = 0; i < tone.getNumSamples(); ++i)
        {
            const float v = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 440.0
                                                                * static_cast<double> (i) / acRate));
            tone.setSample (0, i, v);
            tone.setSample (1, i, v);
        }

        const auto toneInfo = infoFor ("Tone", 120.0, toneSeconds);

        auto measureFundamental = [&] (double deckRate)
        {
            MixEngine te;
            te.prepare (acRate, acBlock);
            te.deck (0).setTrack (makeTrack (juce::AudioBuffer<float> (tone), toneInfo));
            te.deck (0).setRate (deckRate);
            te.deck (0).setPlaying (true);
            te.setCrossfader (0.0f);

            juce::AudioBuffer<float> buf (2, acBlock);

            for (int i = 0; i < blocksPerSecond; ++i)      // a second to settle
            {
                buf.clear();
                te.render (buf, acBlock);
            }

            int crossings = 0;
            long long samples = 0;
            float last = 0.0f;

            for (int i = 0; i < blocksPerSecond; ++i)
            {
                buf.clear();
                te.render (buf, acBlock);
                const auto* d = buf.getReadPointer (0);

                for (int n = 0; n < acBlock; ++n)
                {
                    if ((last <= 0.0f && d[n] > 0.0f) || (last >= 0.0f && d[n] < 0.0f))
                        ++crossings;

                    last = d[n];
                    ++samples;
                }
            }

            return samples > 0 ? (crossings * 0.5) / (static_cast<double> (samples) / acRate) : 0.0;
        };

        // The crossfader on its own: one deck playing a steady tone, the other silent, so
        // what the sweep shows is the fader's law and not two tracks' dynamics.
        juce::String faderText;
        {
            MixEngine fe;
            fe.prepare (acRate, acBlock);
            fe.deck (0).setTrack (makeTrack (juce::AudioBuffer<float> (tone), toneInfo));
            fe.deck (0).setPlaying (true);
            // The far deck is loaded, playing and silent: a deck a fader is thrown at is
            // playing in real use, and a stopped one sends the engine down its takeover
            // path, which is not what this measures.
            juce::AudioBuffer<float> silence (2, static_cast<int> (toneSeconds * acRate));
            silence.clear();
            fe.deck (1).setTrack (makeTrack (std::move (silence), infoFor ("silent", 120.0, toneSeconds)));
            fe.deck (1).setPlaying (true);

            juce::AudioBuffer<float> buf (2, acBlock);

            // The crossfader taken out of the path. The fader sits at A's end and deck A
            // is the one playing, so with the fader in the mix deck A is faded out; with
            // it switched off deck A has to keep its level wherever the handle is.
            juce::String xfadeOffText;
            {
                auto measureRms = [&] (bool enabled, float position)
                {
                    fe.setCrossfaderEnabled (enabled);
                    fe.setCrossfader (position);

                    for (int i = 0; i < blocksPerSecond / 4; ++i)
                    {
                        buf.clear();
                        fe.render (buf, acBlock);
                    }

                    double sum = 0.0;
                    int n = 0;

                    for (int i = 0; i < blocksPerSecond / 4; ++i)
                    {
                        buf.clear();
                        fe.render (buf, acBlock);

                        for (int ch = 0; ch < 2; ++ch)
                        {
                            const auto* d = buf.getReadPointer (ch);

                            for (int k = 0; k < acBlock; ++k)
                            {
                                sum += d[k] * d[k];
                                ++n;
                            }
                        }
                    }

                    return std::sqrt (sum / juce::jmax (1, n));
                };

                // 0.0 is deck A's own end of the fader, where deck A is fully open, and
                // 1.0 is the far end, where it is shut. Both ends are measured with the
                // fader in the path and with it switched off: without the far end in the
                // path there is nothing to compare the switch against, and a check that
                // only read the open end passed on a fader it had never heard working.
                const double inAtA = measureRms (true, 0.0f);
                const double inAtB = measureRms (true, 1.0f);
                const double offAtA = measureRms (false, 0.0f);
                const double offAtB = measureRms (false, 1.0f);

                fe.setCrossfaderEnabled (true);

                xfadeOffText << "{\"inAtA\": " << juce::String (inAtA, 4)
                             << ", \"inAtB\": " << juce::String (inAtB, 4)
                             << ", \"offAtA\": " << juce::String (offAtA, 4)
                             << ", \"offAtB\": " << juce::String (offAtB, 4) << "}";
            }

            std::printf ("{\"crossfaderOff\": %s}\n", xfadeOffText.toRawUTF8());

            for (int step = 0; step <= 10; ++step)
            {
                const float fader = static_cast<float> (step) / 10.0f;
                fe.setCrossfader (fader);

                for (int i = 0; i < blocksPerSecond / 4; ++i)     // settle
                {
                    buf.clear();
                    fe.render (buf, acBlock);
                }

                double sum = 0.0;
                int n = 0;

                for (int i = 0; i < blocksPerSecond / 4; ++i)
                {
                    buf.clear();
                    fe.render (buf, acBlock);

                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const auto* d = buf.getReadPointer (ch);

                        for (int k = 0; k < acBlock; ++k)
                        {
                            sum += d[k] * d[k];
                            ++n;
                        }
                    }
                }

                faderText << (step > 0 ? ", " : "")
                          << "{\"fader\": " << juce::String (fader, 1)
                          << ", \"rms\": " << juce::String (std::sqrt (sum / juce::jmax (1, n)), 4)
                          << ", \"deckAPeak\": " << juce::String (fe.deck (0).getPeakLevel(), 4)
                          << ", \"playing\": " << (fe.deck (0).isPlaying() ? "true" : "false")
                          << ", \"transition\": " << static_cast<int> (fe.getTransitionState()) << "}";
            }
        }

        const double f100 = measureFundamental (1.0);
        const double f106 = measureFundamental (1.06);
        const double cents = (f100 > 0.0 && f106 > 0.0) ? 1200.0 * std::log2 (f106 / f100) : 0.0;

        // A published position can lag the audio thread by up to its publish interval, so
        // the lag is sampled twice: a lag that stays the same is publication, a lag that
        // grows is the deck actually running at the wrong speed.
        double lagA10 = 0.0, lagB10 = 0.0;

        {
            MixEngine le;
            le.prepare (acRate, acBlock);
            le.deck (0).setTrack (makeTrack (makeSyntheticTrack (124.0, 0, false, seconds, acRate), infoA));
            le.deck (1).setTrack (makeTrack (makeSyntheticTrack (128.0, 2, true, seconds, acRate), infoB));
            le.deck (0).setPlaying (true);
            le.deck (1).setRate (124.0 / 128.0);
            le.deck (1).setPlaying (true);

            juce::AudioBuffer<float> buf (2, acBlock);

            for (int i = 0; i < blocksPerSecond * 10; ++i)
            {
                buf.clear();
                le.render (buf, acBlock);
            }

            lagA10 = le.deck (0).getPositionSeconds() - 10.0;
            lagB10 = le.deck (1).getPositionSeconds() - 10.0 * (124.0 / 128.0);
        }

        const double posAEnd = engine.deck (0).getPositionSeconds();
        const double posBEnd = engine.deck (1).getPositionSeconds();

        std::printf ("{\"syncPositions\": {\"lagA10\": %.4f, \"lagB10\": %.4f, "
                     "\"lagA60\": %.4f, \"lagB60\": %.4f}}\n",
                     lagA10, lagB10, posAEnd - 60.0, posBEnd - 60.0 * (124.0 / 128.0));

        std::printf ("{\"audioCheck\": {\"masterPeak\": %.4f, \"deckAPeak\": %.4f, \"deckBPeak\": %.4f, "
                     "\"syncDriftMsFirst\": %.2f, \"syncDriftMsLast\": %.2f, \"syncDriftMsWorst\": %.2f, "
                     "\"crossfaderSweep\": [%s]}}\n",
                     masterPeak, peakA, peakB, driftFirst, driftLast, driftWorst, sweepText.toRawUTF8());

        std::printf ("{\"crossfaderLaw\": [%s]}\n", faderText.toRawUTF8());
        std::printf ("{\"keyLock\": {\"fundamentalAtRate1\": %.2f, \"fundamentalAtRate1_06\": %.2f, "
                     "\"pitchErrorCents\": %.2f}}\n", f100, f106, cents);

        std::fflush (stdout);
        return 0;
    }

    if (options.makeLongSeconds > 0)
    {
        const double seconds = static_cast<double> (options.makeLongSeconds);
        // Long enough to hold an arrangement: a known intro, build, drop, groove,
        // breakdown and outro, so a reading of the structure has an answer to check against.
        const auto audio = options.makeLongSeconds >= 200
                             ? makeArrangedTrack (124.0, engineRate)
                             : makeSyntheticTrack (124.0, 0, false, seconds, engineRate);
        const auto file = outDir.getChildFile ("long.wav");
        const bool written = writeWav (file, audio, engineRate);

        std::printf ("{\"longFixture\": {\"file\": \"%s\", \"seconds\": %.1f, \"bytes\": %d, "
                     "\"written\": %s}}\n",
                     file.getFullPathName().toRawUTF8(), seconds,
                     file.existsAsFile() ? static_cast<int> (file.getSize()) : 0,
                     written ? "true" : "false");
        std::fflush (stdout);

        return written ? 0 : 1;
    }

    // ---- Hot cues generated by the analysis pass ------------------------------
    //
    // His rule, from the app he ordered this rebuild of: the analysis pass generates
    // the hot cues, the first on the first beat and then one every sixteen beats. Each
    // cue is measured twice: against the track's own grid, in milliseconds, and against
    // the onset peaks in the audio, so a cue that is arithmetically right but sitting
    // between two beats is caught.
    if (options.autoCue)
    {
        // Cue 8 is the mix-out marker the queue follows, so the generated ones stop at
        // cue 7: eight pads, seven generated cues.
        constexpr int maxAutoCues = 7;

        struct Case
        {
            juce::String label;
            juce::AudioBuffer<float> audio;
            double rate = engineRate;
            double knownBpm = 0.0;        // 0 when the tempo is not known in advance
            double knownLeadIn = -1.0;    // -1 when the first beat is not known in advance
        };

        std::vector<Case> cases;

        // A synthetic track whose lead-in is not a whole number of bars: the first cue
        // has to land on the first beat of the audio, not on sample zero.
        {
            Case synth;
            synth.label = "synthetic 128 bpm, 0.75 s lead-in";
            synth.audio = makeSyntheticTrack (128.0, 0, false, 60.0, engineRate, 0.75);
            synth.rate = engineRate;
            synth.knownBpm = 128.0;
            synth.knownLeadIn = 0.75;
            cases.push_back (std::move (synth));
        }

        for (const auto& path : options.tracks)
        {
            const juce::File file (path);
            juce::AudioBuffer<float> audio;
            double rate = engineRate;

            if (file.existsAsFile() && loadAudio (file, audio, rate))
            {
                Case real;
                real.label = file.getFileName();
                real.audio = std::move (audio);
                real.rate = rate;
                cases.push_back (std::move (real));
            }
        }

        int failed = 0;
        int totalCues = 0;

        for (auto& c : cases)
        {
            // The progress callback is measured here as well: the deck's state line is
            // drawn from it, so a callback that never fires is a line that never moves.
            int progressSamples = 0;
            float lastProgress = -1.0f;

            const auto analysis = TrackAnalyzer::analyse (c.audio, c.rate, [&] (float fraction)
            {
                ++progressSamples;
                lastProgress = fraction;
            });
            const double duration = c.audio.getNumSamples() / c.rate;
            const auto generated = TrackAnalyzer::autoCuePointsForSections (analysis, duration, maxAutoCues);
            std::vector<double> cues;

            for (const auto& cue : generated)
                cues.push_back (cue.seconds);

            const auto onset = TrackAnalyzer::cueOnsets (c.audio, c.rate, cues);
            const double beatSeconds = analysis.bpm > 0.0 ? 60.0 / analysis.bpm : 0.0;
            const double firstDownbeat = analysis.firstBeatSeconds
                                         + analysis.barPhaseBeats * beatSeconds;

            // A track with no detectable tempo gets no cues, and that is the rule
            // working, not the rule failing.
            bool caseOk = beatSeconds > 0.0 ? ! cues.empty() : cues.empty();

            if (c.knownBpm > 0.0 && std::abs (analysis.bpm - c.knownBpm) > 1.0)
                caseOk = false;

            if (c.knownLeadIn >= 0.0 && std::abs (analysis.firstBeatSeconds - c.knownLeadIn) > 0.05)
                caseOk = false;

            double worstGridMs = 0.0;
            double worstSectionMs = 0.0;
            double worstOnsetMs = 0.0;
            int onBeat = 0;
            int quiet = 0;
            int sectionCues = 0;
            int gridCues = 0;

            // What the pads should hold, worked out here from the analysis rather than
            // taken from the function under test: every section start inside the track,
            // trimmed to the longest ones when there are more sections than pads.
            struct Expected
            {
                double seconds = 0.0;
                juce::String name;
                int barCount = 0;
            };

            std::vector<Expected> expectedSections;

            for (const auto& section : analysis.sections)
            {
                // A band with no name is the analyser saying it did not read a structure.
                // It draws one neutral stretch, and a stretch with no name gets no cue:
                // there is nothing to call it.
                if (section.name.isEmpty())
                    continue;

                const double seconds = firstDownbeat + static_cast<double> (section.startBar) * 4.0 * beatSeconds;

                if (seconds >= 0.0 && seconds < duration - 1.0e-6)
                    expectedSections.push_back ({ seconds, section.name, section.barCount });
            }

            if (static_cast<int> (expectedSections.size()) > maxAutoCues)
            {
                // The same policy the app states, written out here so the test does not
                // ask the function under test what it should have done: drop, then groove,
                // then build, then breakdown, then intro, then outro, longest first inside
                // a rank.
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

                std::stable_sort (expectedSections.begin(), expectedSections.end(),
                                  [&rankOf] (const Expected& a, const Expected& b)
                                  {
                                      const int rankA = rankOf (a.name);
                                      const int rankB = rankOf (b.name);

                                      if (rankA != rankB)
                                          return rankA < rankB;

                                      return a.barCount > b.barCount;
                                  });
                expectedSections.resize (static_cast<size_t> (maxAutoCues));
            }

            for (size_t i = 0; i < cues.size(); ++i)
            {
                const auto& cue = generated[i];
                const auto measure = i < onset.size() ? onset[i] : TrackAnalyzer::CueOnset();
                const bool beatThere = measure.found && measure.ratio >= 1.5;
                const bool aligned = beatThere && std::abs (measure.nearestMs) <= 40.0;

                if (aligned)
                    ++onBeat;
                else if (! beatThere)
                    ++quiet;

                if (beatThere)
                    worstOnsetMs = juce::jmax (worstOnsetMs, std::abs (measure.nearestMs));

                // A section cue is measured against that section's own downbeat, and a
                // fill cue against the sixteen-beat grid. The two are different rules,
                // so they are measured differently.
                double sectionMs = 0.0;
                double gridMs = 0.0;

                if (cue.section.isNotEmpty())
                {
                    ++sectionCues;

                    bool matched = false;

                    for (const auto& expected : expectedSections)
                        if (expected.name == cue.section && std::abs (expected.seconds - cue.seconds) < 1.0e-6)
                        {
                            sectionMs = (cue.seconds - expected.seconds) * 1000.0;
                            matched = true;
                            break;
                        }

                    // A pad that names a section the analysis does not have is a pad
                    // pointing at nothing.
                    if (! matched)
                        caseOk = false;

                    worstSectionMs = juce::jmax (worstSectionMs, std::abs (sectionMs));
                }
                else
                {
                    ++gridCues;

                    const double beats = beatSeconds > 0.0
                                             ? (cue.seconds - analysis.firstBeatSeconds) / beatSeconds
                                             : 0.0;
                    const double nearestGrid = std::round (beats / TrackAnalyzer::autoCueEveryBeats)
                                               * TrackAnalyzer::autoCueEveryBeats;
                    gridMs = (beats - nearestGrid) * beatSeconds * 1000.0;
                    worstGridMs = juce::jmax (worstGridMs, std::abs (gridMs));
                }

                // A cue is wrong when it is off its own rule's position, when it is past
                // the end, when it does not advance, or when the audio has a clear beat
                // within a quarter of a second and the cue is not on it. A cue over a
                // breakdown is reported as quiet, not failed: there is no beat there.
                const bool advances = i == 0 || cues[i] > cues[i - 1] + 1.0e-6;

                if (std::abs (sectionMs) > 0.5 || std::abs (gridMs) > 0.5
                    || cues[i] >= duration || cues[i] < 0.0 || ! advances
                    || (beatThere && std::abs (measure.nearestMs) > 40.0))
                    caseOk = false;

                std::printf ("{\"autocue\": {\"track\": \"%s\", \"pad\": %d, \"seconds\": %.4f, "
                             "\"section\": \"%s\", \"sectionOffsetMs\": %.3f, "
                             "\"gridOffsetMs\": %.3f, "
                             "\"nearestOnsetMs\": %.3f, \"onsetRatio\": %.2f, "
                             "\"onBeat\": %s}}\n",
                             c.label.toRawUTF8(), static_cast<int> (i) + 1, cues[i],
                             cue.section.toRawUTF8(), sectionMs, gridMs,
                             measure.nearestMs, measure.ratio, aligned ? "true" : "false");
            }

            // Every section that should have a pad has to have one. This is the rule the
            // pads exist for, so a section with no pad is a failed case even when every
            // pad that does exist is perfectly placed.
            int sectionsWithPad = 0;

            for (const auto& expected : expectedSections)
                for (const auto& cue : generated)
                    if (cue.section == expected.name && std::abs (cue.seconds - expected.seconds) < 1.0e-6)
                    {
                        ++sectionsWithPad;
                        break;
                    }

            if (sectionsWithPad != static_cast<int> (expectedSections.size()))
                caseOk = false;

            if (static_cast<int> (cues.size()) > maxAutoCues)
                caseOk = false;

            totalCues += static_cast<int> (cues.size());

            if (! caseOk)
                ++failed;

            juce::String sectionText;

            for (const auto& section : analysis.sections)
                sectionText << (sectionText.isEmpty() ? "" : " | ") << section.name << " "
                            << section.startBar << "+" << section.barCount;

            std::printf ("{\"autocueSummary\": {\"track\": \"%s\", \"bpm\": %.2f, \"firstBeat\": %.4f, "
                         "\"duration\": %.2f, \"cues\": %d, \"sectionCues\": %d, \"gridCues\": %d, "
                         "\"expectedSections\": %d, \"sectionsWithPad\": %d, "
                         "\"cuesOnBeat\": %d, \"cuesQuiet\": %d, \"progressSamples\": %d, "
                         "\"lastProgress\": %.2f, \"sections\": \"%s\", "
                         "\"worstSectionOffsetMs\": %.3f, \"worstGridOffsetMs\": %.3f, "
                         "\"worstOnsetOffsetMs\": %.3f, \"passed\": %s}}\n",
                         c.label.toRawUTF8(), analysis.bpm, analysis.firstBeatSeconds, duration,
                         static_cast<int> (cues.size()), sectionCues, gridCues,
                         static_cast<int> (expectedSections.size()), sectionsWithPad,
                         onBeat, quiet,
                         progressSamples, lastProgress,
                         sectionText.toRawUTF8(), worstSectionMs, worstGridMs, worstOnsetMs,
                         caseOk ? "true" : "false");
        }

        std::printf ("{\"autocueDone\": {\"cases\": %d, \"cues\": %d, \"failed\": %d, \"passed\": %s}}\n",
                     static_cast<int> (cases.size()), totalCues, failed, failed == 0 ? "true" : "false");
        std::fflush (stdout);

        return failed == 0 ? 0 : 1;
    }

    if (options.keys)
    {
        // Camelot number by pitch class, major and minor, from the standard wheel.
        static const int canonicalMajor[12] = { 8, 3, 10, 5, 12, 7, 2, 9, 4, 11, 6, 1 };
        static const int canonicalMinor[12] = { 5, 12, 7, 2, 9, 4, 11, 6, 1, 8, 3, 10 };

        // The name the wheel gives each pitch class, so a name that does not belong to
        // its number is caught even when both come from the same table.
        static const char* majorNames[12] = { "C", "C#", "D", "D#", "E", "F",
                                              "F#", "G", "G#", "A", "A#", "B" };

        int mismatches = 0;

        for (int root = 0; root < 12; ++root)
        {
            for (int minor = 0; minor < 2; ++minor)
            {
                KeySignature key;
                key.root = root;
                key.isMinor = minor == 1;

                const int expectedNumber = minor == 1 ? canonicalMinor[root] : canonicalMajor[root];
                const juce::String expectedName = juce::String (majorNames[root]) + (minor == 1 ? " min" : " maj");
                const juce::String expectedCamelot = juce::String (expectedNumber) + (minor == 1 ? "A" : "B");

                const bool nameOk = key.name() == expectedName;
                const bool camelotOk = key.camelot() == expectedCamelot;

                if (! nameOk || ! camelotOk)
                {
                    ++mismatches;
                    std::printf ("{\"keyMismatch\": {\"root\": %d, \"minor\": %s, \"name\": \"%s\", "
                                 "\"expectedName\": \"%s\", \"camelot\": \"%s\", \"expectedCamelot\": \"%s\"}}\n",
                                 root, minor == 1 ? "true" : "false",
                                 key.name().toRawUTF8(), expectedName.toRawUTF8(),
                                 key.camelot().toRawUTF8(), expectedCamelot.toRawUTF8());
                }
            }
        }

        std::printf ("{\"keys\": {\"pairs\": 24, \"mismatches\": %d, \"passed\": %s}}\n",
                     mismatches, mismatches == 0 ? "true" : "false");
        std::fflush (stdout);

        return mismatches == 0 ? 0 : 1;
    }

    // ---- A lead-in that is not a whole number of bars -------------------------
    //
    // Real music starts with an intro, and the analyser's first beat is a grid line in
    // that intro rather than the first kick. On the two real tracks that came out
    // right by luck, because their lead-ins happened to be near a whole number of
    // beats (4.07 and 16.0). A lead-in of six beats is not: if the analyser puts the
    // grid on the silence and calls that bar one, every bar after it is a half bar out
    // and the transition starts on the wrong bar of the music while every number in the
    // app says it is fine. The bar a DJ would tap is the one that starts on the first
    // kick, so that is what this measures.
    if (options.leadIn)
    {
        constexpr double lRate = 48000.0;
        constexpr double lBpm = 124.0;
        constexpr double lBeats = 6.0;
        const double beatSeconds = 60.0 / lBpm;
        const double leadInSeconds = lBeats * beatSeconds;

        auto material = makeSyntheticTrack (lBpm, 9, true, 16.0, lRate, leadInSeconds);
        const auto analysis = TrackAnalyzer::analyse (material, lRate);

        const double barOne = analysis.firstBeatSeconds + analysis.barPhaseBeats * beatSeconds;
        const double gapBeats = (barOne - leadInSeconds) / beatSeconds;
        const double barsOff = gapBeats / 4.0;
        const double wholeBars = std::round (barsOff);
        const double errorBeats = std::abs (barsOff - wholeBars) * 4.0;

        const bool tempoFound = std::abs (analysis.bpm - lBpm) < 0.5;
        const bool onTheBar = errorBeats <= 0.15;

        std::printf ("{\"leadin\": {\"bpm\": %.2f, \"leadInBeats\": %.1f, \"leadInSeconds\": %.4f, "
                     "\"firstBeatSeconds\": %.4f, \"barPhaseBeats\": %d, \"barOneSeconds\": %.4f, "
                     "\"gapBeats\": %.3f, \"barsOff\": %.3f, \"errorBeats\": %.3f, "
                     "\"tempoFound\": %s, \"onTheBar\": %s, \"passed\": %s}}\n",
                     analysis.bpm, lBeats, leadInSeconds,
                     analysis.firstBeatSeconds, analysis.barPhaseBeats, barOne,
                     gapBeats, barsOff, errorBeats,
                     tempoFound ? "true" : "false", onTheBar ? "true" : "false",
                     (tempoFound && onTheBar) ? "true" : "false");
        std::fflush (stdout);

        return (tempoFound && onTheBar) ? 0 : 1;
    }

    // ---- The echo's tempo follows the deck's rate -----------------------------
    //
    // A deck playing at rate 0.8 puts its beats out at 1.25 times the file's period.
    // An echo set to the file's tempo repeats at the file's period instead, so every
    // repeat drifts further from the beat: a flam that gets worse down the tail. Every
    // tempo-matched transition runs one deck at a rate other than 1, so this is the
    // normal case, and the mode proof plays at rate 1 where the two numbers agree.
    if (options.echoRate)
    {
        constexpr double eRate = 48000.0;
        constexpr int eBlock = 256;
        constexpr double eBpm = 124.0;
        constexpr double deckRate = 0.8;
        constexpr double eSeconds = 8.0;

        // One hit and then silence, so every later onset in the recording is an echo.
        juce::AudioBuffer<float> oneShot (2, static_cast<int> (eSeconds * eRate));
        oneShot.clear();

        {
            const int kickLength = static_cast<int> (0.16 * eRate);

            for (int i = 0; i < kickLength; ++i)
            {
                const double t = i / eRate;
                const double env = std::exp (-t * 22.0);
                const double freq = 55.0 + 70.0 * std::exp (-t * 35.0);
                const float sample = static_cast<float> (0.85 * env * std::sin (juce::MathConstants<double>::twoPi * freq * t));
                oneShot.addSample (0, i, sample);
                oneShot.addSample (1, i, sample);
            }
        }

        TrackInfo eInfo;
        eInfo.title = "One hit";
        eInfo.bpm = eBpm;
        eInfo.bpmConfidence = 1.0;
        eInfo.firstBeatSeconds = 0.0;
        eInfo.durationSeconds = eSeconds;
        eInfo.sampleRate = eRate;
        eInfo.numChannels = 2;

        auto loaded = std::make_shared<Deck::LoadedTrack>();
        loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (oneShot));
        loaded->info = eInfo;
        loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
        loaded->peaksMax.assign (Deck::numPeaks, 0.0f);

        MixEngine eEngine;
        eEngine.prepare (eRate, eBlock);
        eEngine.deck (0).setTrack (loaded);
        eEngine.deck (0).setRate (deckRate);
        eEngine.deck (0).setPlaying (true);
        eEngine.setCrossfader (0.0f);
        eEngine.setEchoDivision (0);          // one beat
        eEngine.setEchoFeedback (0.45f);
        eEngine.setEchoMix (1.0f);

        const int total = static_cast<int> (eSeconds * eRate);
        juce::AudioBuffer<float> capture (2, total);
        capture.clear();

        juce::AudioBuffer<float> block (2, eBlock);

        for (int offset = 0; offset + eBlock <= total; offset += eBlock)
        {
            block.clear();
            eEngine.render (block, eBlock);

            for (int ch = 0; ch < 2; ++ch)
                capture.copyFrom (ch, offset, block, ch, 0, eBlock);
        }

        const double delaySeconds = eEngine.getEchoDelaySeconds();

        // The beat the deck is actually playing at, which is what the echo has to lock to.
        const double beatSeconds = (60.0 / eBpm) / deckRate;

        // Onsets, counted on the envelope rather than on the waveform: a hit's own
        // oscillation crosses any threshold many times, so the level is measured in
        // 20 ms hops and a hit is where that level rises back through the threshold.
        std::vector<double> onsets;
        const int hop = static_cast<int> (0.02 * eRate);
        const int refractory = static_cast<int> (0.10 * eRate);
        int lastOnset = -refractory;
        bool above = false;

        for (int start = 0; start + hop <= total; start += hop)
        {
            double sum = 0.0;

            for (int i = 0; i < hop; ++i)
            {
                const double v = capture.getSample (0, start + i);
                sum += v * v;
            }

            const double rms = std::sqrt (sum / hop);
            const bool nowAbove = rms > 0.02;

            if (nowAbove && ! above && start - lastOnset >= refractory)
            {
                // The hop only says which 20 ms the hit is in. The hit itself is the
                // biggest sample in it, so the interval is not quantised to the hop.
                int peak = start;
                double peakValue = 0.0;

                for (int i = start; i < start + hop; ++i)
                {
                    const double v = std::abs (capture.getSample (0, i));

                    if (v > peakValue)
                    {
                        peakValue = v;
                        peak = i;
                    }
                }

                onsets.push_back (peak / eRate);
                lastOnset = start;
            }

            above = nowAbove;
        }

        std::vector<double> intervals;

        for (size_t i = 1; i < onsets.size(); ++i)
            intervals.push_back (onsets[i] - onsets[i - 1]);

        double median = 0.0;

        if (! intervals.empty())
        {
            std::sort (intervals.begin(), intervals.end());
            median = intervals[intervals.size() / 2];
        }

        const bool readoutLocks = std::abs (delaySeconds - beatSeconds) < 0.005;
        const bool repeatsLock = ! intervals.empty() && std::abs (median - beatSeconds) < 0.015;

        std::printf ("{\"echorate\": {\"bpm\": %.2f, \"rate\": %.3f, "
                     "\"beatSeconds\": %.4f, \"delaySeconds\": %.4f, \"medianOnsetSeconds\": %.4f, "
                     "\"onsets\": %d, \"readoutLocks\": %s, \"repeatsLock\": %s, \"passed\": %s}}\n",
                     eBpm, deckRate, beatSeconds, delaySeconds, median,
                     static_cast<int> (onsets.size()),
                     readoutLocks ? "true" : "false", repeatsLock ? "true" : "false",
                     (readoutLocks && repeatsLock) ? "true" : "false");
        std::fflush (stdout);

        return (readoutLocks && repeatsLock) ? 0 : 1;
    }

    // ---- The handover: both decks in beat phase when the rack starts them -----
    //
    // The rack starts the incoming deck itself on an automated or a hand
    // transition. Started from the top of the file, that deck's first kick lands
    // wherever its lead-in ends, so the two kicks sit apart for the whole fade and
    // the mix is a beat out on any track that does not begin on the one. The fixture
    // here has a 0.31 s lead-in on the incoming side on purpose: a fixture that
    // starts its first kick at zero cannot tell the two behaviours apart, which is
    // why every other proof in this file is blind to it.
    if (options.handover)
    {
        constexpr double hRate = 48000.0;
        constexpr int hBlock = 256;
        constexpr double hBpm = 124.0;
        constexpr double leadIn = 0.31;
        constexpr int hBeats = 8;

        auto materialA = makeSyntheticTrack (hBpm, 9, true, 16.0, hRate, 0.0);
        auto materialB = makeSyntheticTrack (hBpm, 0, false, 16.0, hRate, leadIn);

        const auto analysisA = TrackAnalyzer::analyse (materialA, hRate);
        const auto analysisB = TrackAnalyzer::analyse (materialB, hRate);

        TrackInfo hInfoA;
        hInfoA.title = "Lead-in A";
        hInfoA.bpm = analysisA.bpm;
        hInfoA.bpmConfidence = analysisA.bpmConfidence;
        hInfoA.firstBeatSeconds = analysisA.firstBeatSeconds;
        hInfoA.barPhaseBeats = analysisA.barPhaseBeats;
        hInfoA.key = analysisA.key;
        hInfoA.durationSeconds = materialA.getNumSamples() / hRate;
        hInfoA.sampleRate = hRate;
        hInfoA.numChannels = 2;

        TrackInfo hInfoB = hInfoA;
        hInfoB.title = "Lead-in B";
        hInfoB.bpm = analysisB.bpm;
        hInfoB.firstBeatSeconds = analysisB.firstBeatSeconds;
        hInfoB.barPhaseBeats = analysisB.barPhaseBeats;

        auto makeH = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& info)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
            loaded->info = info;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            return loaded;
        };

        MixEngine hEngine;
        hEngine.prepare (hRate, hBlock);
        hEngine.deck (0).setTrack (makeH (std::move (materialA), hInfoA));
        hEngine.deck (1).setTrack (makeH (std::move (materialB), hInfoB));
        hEngine.setTransitionBeats (hBeats);
        hEngine.setRackMode (0);
        hEngine.setCrossfader (0.0f);

        // Deck A plays; deck B is loaded and stopped, which is the state a hand
        // transition is normally pressed in.
        hEngine.deck (0).setPlaying (true);
        hEngine.deck (1).setPlaying (false);
        hEngine.deck (1).seekSeconds (0.0);

        juce::AudioBuffer<float> hMaster (2, hBlock);

        for (int i = 0; i < 200; ++i)   // a second of the outgoing deck first
        {
            hMaster.clear();
            hEngine.render (hMaster, hBlock);
        }

        hEngine.startTransitionFrom (0);

        int blocksToStart = 0;
        bool started = false;

        for (int i = 0; i < 2000; ++i)
        {
            hMaster.clear();
            hEngine.render (hMaster, hBlock);
            ++blocksToStart;

            if (hEngine.getTransitionState() == MixEngine::TransitionState::running)
            {
                started = true;
                break;
            }
        }

        const double posA = hEngine.deck (0).getPositionSeconds();
        const double posB = hEngine.deck (1).getPositionSeconds();

        const double beatA = hInfoA.bpm > 0.0 ? 60.0 / hInfoA.bpm : 0.5;
        const double beatB = hInfoB.bpm > 0.0 ? 60.0 / hInfoB.bpm : 0.5;

        const double gridA = hInfoA.firstBeatSeconds + hInfoA.barPhaseBeats * beatA;
        const double gridB = hInfoB.firstBeatSeconds + hInfoB.barPhaseBeats * beatB;

        // How far each deck is from its own grid, measured at the same block, so the
        // one block of lag both sides share cancels out of the difference.
        const double phaseA = posA - gridA;
        const double phaseB = posB - gridB;

        // The outgoing deck is a whole number of beats from its grid at the handover,
        // and the incoming one starts on its own downbeat, so the two are in phase
        // when their difference is a whole number of beats: the number that matters
        // is the distance to the nearest beat, not to zero.
        const double gapBeatsRaw = (phaseB - phaseA) / beatA;
        const double gapBeats = gapBeatsRaw - std::round (gapBeatsRaw);
        const double audibleGapSeconds = gapBeats * beatA;

        // Where the handover landed in the outgoing deck's bar: the checklist asks for
        // the next bar, so it has to be a downbeat and not merely a beat.
        const double beatIndexA = (posA - hInfoA.firstBeatSeconds) / beatA;
        double intoBar = std::fmod (beatIndexA - static_cast<double> (hInfoA.barPhaseBeats), 4.0);

        if (intoBar < 0.0)
            intoBar += 4.0;

        const double downbeatOffsetBeats = std::min (intoBar, 4.0 - intoBar);
        const bool onDownbeat = downbeatOffsetBeats * beatA <= 0.006;

        const bool leadInFound = std::abs (hInfoB.firstBeatSeconds - leadIn) < 0.05;
        const bool startedOnTime = started && blocksToStart > 0;
        const bool inPhase = started && std::abs (audibleGapSeconds) <= 0.006;

        std::printf ("{\"handover\": {\"bpm\": %.2f, \"leadIn\": %.3f, "
                     "\"analysedFirstBeatB\": %.4f, \"barPhaseB\": %d, "
                     "\"blocksToStart\": %d, \"outgoingPos\": %.4f, \"incomingPos\": %.4f, "
                     "\"incomingDownbeat\": %.4f, \"phaseGapSeconds\": %.4f, "
                     "\"phaseGapBeats\": %.4f, \"gapBeatsRaw\": %.4f, \"beatIndexA\": %.4f, "
                     "\"downbeatOffsetBeats\": %.4f, \"onDownbeat\": %s, \"leadInFound\": %s, \"started\": %s, "
                     "\"inPhase\": %s, \"passed\": %s}}\n",
                     hInfoA.bpm, leadIn, hInfoB.firstBeatSeconds, hInfoB.barPhaseBeats,
                     blocksToStart, posA, posB, gridB, audibleGapSeconds, gapBeats,
                     gapBeatsRaw, beatIndexA, downbeatOffsetBeats,
                     onDownbeat ? "true" : "false",
                     leadInFound ? "true" : "false", startedOnTime ? "true" : "false",
                     inPhase ? "true" : "false",
                     (leadInFound && startedOnTime && inPhase && onDownbeat) ? "true" : "false");
        std::fflush (stdout);

        return (leadInFound && startedOnTime && inPhase && onDownbeat) ? 0 : 1;
    }

    juce::AudioBuffer<float> trackA, trackB;
    double rateA = 0.0, rateB = 0.0;
    TrackInfo infoA, infoB;

    const double trueBpmA = 124.0;
    const double trueBpmB = 128.0;







    // The auto-mix queue: every rule in PLAN.md M2.0, checked without a GUI.
    if (options.queue)
    {
        auto makeTrack = [] (const juce::String& title, double bpm, int keyRoot, bool keyMinor, double duration)
        {
            QueueTrack track;
            track.title = title;
            track.path = "/tmp/" + title + ".wav";
            track.bpm = bpm;
            track.durationSeconds = duration;
            track.firstBeatSeconds = 0.0;
            track.key.root = keyRoot;
            track.key.isMinor = keyMinor;
            return track;
        };

        AutoMixQueue queue;
        queue.setTransitionBeats (8);

        // 124 A min (8A), 128 C maj (8B), 160 F# min (11A), 100 E maj (12B).
        queue.addTrack (makeTrack ("a-124", 124.0, 9, true, 240.0));
        queue.addTrack (makeTrack ("b-128", 128.0, 0, false, 200.0));
        queue.addTrack (makeTrack ("c-160", 160.0, 6, true, 180.0));
        queue.addTrack (makeTrack ("d-100", 100.0, 4, false, 300.0));

        const auto planAB = queue.planFor (0);
        const auto planBC = queue.planFor (1);
        const auto planCD = queue.planFor (2);

        const double beatA = 60.0 / 124.0;
        const double expectedLengthA = 8.0 * beatA;

        const bool lengthIsBeats = std::abs (planAB.lengthSeconds - expectedLengthA) < 1.0e-6;
        const bool endsAtTrackEnd = std::abs (planAB.startSeconds + planAB.lengthSeconds - 240.0) < 0.02;
        const bool onTheBeatGrid = [&planAB, beatA]
        {
            const double beats = planAB.startSeconds / beatA;
            return std::abs (beats - std::round (beats)) < 1.0e-6;
        }();

        const bool tempoMatched = planAB.tempo == TempoVerdict::matched && planAB.canAutoMix;
        const bool rateIsRatio = std::abs (planAB.rateRatio - (124.0 / 128.0)) < 1.0e-9;

        // 128 -> 160 is 0.8x, inside the window; 160 -> 100 is 1.6x, outside it.
        const bool insideWindow = planBC.tempo == TempoVerdict::matched;
        const bool outsideRefused = planCD.tempo == TempoVerdict::outsideWindow && ! planCD.canAutoMix
                                    && planCD.reason.containsIgnoreCase ("OUTSIDE");

        const bool sameKey = AutoMixQueue::keyVerdict (queue.getTrack (0).key, queue.getTrack (0).key) == KeyVerdict::same;
        const bool relativeKey = AutoMixQueue::keyVerdict (queue.getTrack (0).key, queue.getTrack (1).key) == KeyVerdict::relative;
        const bool clashKey = AutoMixQueue::keyVerdict (queue.getTrack (0).key, queue.getTrack (3).key) == KeyVerdict::clash;

        KeySignature aMinorNeighbour;
        aMinorNeighbour.root = 4;   // E min = 9A, one step from 8A
        aMinorNeighbour.isMinor = true;
        const bool neighbourKey = AutoMixQueue::keyVerdict (queue.getTrack (0).key, aMinorNeighbour) == KeyVerdict::neighbour;

        // A short track cannot start before zero.
        auto shortTrack = makeTrack ("short", 128.0, 0, false, 6.0);
        AutoMixQueue shortQueue;
        shortQueue.addTrack (shortTrack);
        shortQueue.addTrack (makeTrack ("next", 128.0, 0, false, 200.0));
        const auto shortPlan = shortQueue.planFor (0);
        const bool shortTrackClamped = shortPlan.startSeconds >= 0.0;

        // Beats: 4, 8 and 16 are accepted, anything else settles on 8.
        AutoMixQueue barsQueue;
        barsQueue.setTransitionBeats (16);
        const bool beatsSixteen = barsQueue.getTransitionBeats() == 16;
        barsQueue.setTransitionBeats (5);
        const bool beatsFallback = barsQueue.getTransitionBeats() == 8;

        // Advance through the queue and stop at the end.
        queue.setCurrentIndex (0);
        const auto wrapPlan = queue.planFor (3, true);
        const bool wrapsToFirst = queue.nextIndex (3, true) == 0 && queue.nextIndex (3, false) == -1
                               && wrapPlan.canAutoMix && std::abs (wrapPlan.rateRatio - (100.0 / 124.0)) < 1.0e-9;
        const bool advanceOne = queue.advance() && queue.getCurrentIndex() == 1;
        const bool advanceTwo = queue.advance() && queue.getCurrentIndex() == 2;
        const bool advanceThree = queue.advance() && queue.getCurrentIndex() == 3;
        const bool stopsAtEnd = ! queue.advance() && queue.isFinished() && queue.getCurrentIndex() == 3;

        // Reordering keeps every track, and removing shrinks it.
        AutoMixQueue editQueue;
        for (int i = 0; i < 4; ++i)
            editQueue.addTrack (makeTrack ("t" + juce::String (i), 124.0, 9, true, 200.0));

        editQueue.moveTrack (0, 2);
        const bool reordered = editQueue.getTrack (2).title == "t0" && editQueue.getTrack (0).title == "t1";
        editQueue.removeTrack (0);
        const bool removed = editQueue.getNumTracks() == 3;

        // The cue marker overrides the bar count when it is set.
        auto markedTrack = makeTrack ("marked", 124.0, 9, true, 240.0);
        markedTrack.cueMarkerSet = true;
        markedTrack.cueMarkerSeconds = 224.0;
        AutoMixQueue markedQueue;
        markedQueue.addTrack (markedTrack);
        markedQueue.addTrack (makeTrack ("after", 124.0, 9, true, 200.0));
        const auto markedPlan = markedQueue.planFor (0);
        const bool markerUsed = markedPlan.usesCueMarker && std::abs (markedPlan.startSeconds - 224.0) < 0.5;

        // The marker also has to be settable by path, because that is how the deck
        // and the queue panel tell the model where the handover is, and it has to
        // come back off again when the cue is cleared.
        AutoMixQueue pathQueue;
        pathQueue.addTrack (makeTrack ("p-124", 124.0, 9, true, 240.0));
        pathQueue.addTrack (makeTrack ("q-124", 124.0, 9, true, 200.0));
        const bool markerSetByPath = pathQueue.setCueMarker ("/tmp/p-124.wav", true, 200.0)
                                     && pathQueue.planFor (0).usesCueMarker
                                     && std::abs (pathQueue.planFor (0).startSeconds - 200.0) < 0.6;
        const bool markerClearedByPath = pathQueue.setCueMarker ("/tmp/p-124.wav", false, 0.0)
                                         && ! pathQueue.planFor (0).usesCueMarker
                                         && std::abs (pathQueue.planFor (0).lengthSeconds - 32.0 * (60.0 / 124.0)) < 1.0e-6;
        const bool markerByPath = markerSetByPath && markerClearedByPath;

        const bool passed = lengthIsBeats && endsAtTrackEnd && onTheBeatGrid && tempoMatched && rateIsRatio
                            && insideWindow && outsideRefused && sameKey && relativeKey && clashKey
                            && neighbourKey && shortTrackClamped && beatsSixteen && beatsFallback
                            && wrapsToFirst && advanceOne && advanceTwo && advanceThree && stopsAtEnd
                            && reordered && removed && markerUsed && markerByPath;

        std::printf ("{\"queue\": {\"tracks\": %d, \"beats\": %d, \"planAB\": \"%s\", \"planCD\": \"%s\", "
                     "\"lengthIsBeats\": %s, \"endsAtTrackEnd\": %s, \"onTheBeatGrid\": %s, "
                     "\"tempoMatched\": %s, \"rateIsRatio\": %s, \"insideWindow\": %s, "
                     "\"outsideRefused\": %s, \"sameKey\": %s, \"relativeKey\": %s, \"neighbourKey\": %s, "
                     "\"clashKey\": %s, \"shortTrackClamped\": %s, \"beatsSixteen\": %s, \"beatsFallback\": %s, "
                     "\"advanceOne\": %s, \"advanceTwo\": %s, \"advanceThree\": %s, \"stopsAtEnd\": %s, "
                     "\"reordered\": %s, \"removed\": %s, \"markerUsed\": %s, \"markerByPath\": %s, "
                     "\"passed\": %s}}\n",
                     queue.getNumTracks(), static_cast<int> (queue.getTransitionBeats()),
                     jsonEscape (planAB.describe()).toRawUTF8(), jsonEscape (planCD.describe()).toRawUTF8(),
                     lengthIsBeats ? "true" : "false", endsAtTrackEnd ? "true" : "false",
                     onTheBeatGrid ? "true" : "false", tempoMatched ? "true" : "false",
                     rateIsRatio ? "true" : "false", insideWindow ? "true" : "false",
                     outsideRefused ? "true" : "false", sameKey ? "true" : "false",
                     relativeKey ? "true" : "false", neighbourKey ? "true" : "false",
                     clashKey ? "true" : "false", shortTrackClamped ? "true" : "false",
                     beatsSixteen ? "true" : "false", beatsFallback ? "true" : "false",
                     advanceOne ? "true" : "false", advanceTwo ? "true" : "false",
                     advanceThree ? "true" : "false", stopsAtEnd ? "true" : "false",
                     reordered ? "true" : "false", removed ? "true" : "false",
                     markerUsed ? "true" : "false", markerByPath ? "true" : "false",
                     passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // How long a transition really lasts, against the beats it was asked for: four beats,
    // sixteen, and the sixty-four bars his rule asks for. The length used to stop at
    // thirty-two beats, so the last case is the one that would have been clamped.
    if (options.transitionLength)
    {
        int failed = 0;
        int cases = 0;

        for (const int beats : { 4, 16, 64, 256 })
        {
            const double rate = 48000.0;
            const int block = 256;
            const double bpm = 124.0;
            const double seconds = 400.0;

            TrackInfo info;
            info.title = "length";
            info.bpm = bpm;
            info.bpmConfidence = 1.0;
            info.firstBeatSeconds = 0.0;
            info.durationSeconds = seconds;
            info.sampleRate = rate;
            info.numChannels = 2;

            auto makeLoaded = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& trackInfo)
            {
                auto loaded = std::make_shared<Deck::LoadedTrack>();
                loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
                loaded->info = trackInfo;
                loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
                loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
                return loaded;
            };

            MixEngine engine;
            engine.prepare (rate, block);
            engine.deck (0).setTrack (makeLoaded (makeSyntheticTrack (bpm, 0, false, seconds, rate), info));
            engine.deck (1).setTrack (makeLoaded (makeSyntheticTrack (bpm, 5, false, seconds, rate), info));
            engine.deck (0).setRate (1.0);
            engine.deck (1).setRate (1.0);
            engine.deck (0).setPlaying (true);
            engine.deck (1).setPlaying (true);
            engine.setCrossfader (0.0f);
            engine.setTransitionBeats (beats);
            engine.startTransition();

            juce::AudioBuffer<float> master (2, block);
            juce::AudioBuffer<float> cue (2, block);

            juce::int64 rendered = 0;
            const juce::int64 limit = static_cast<juce::int64> (rate) * 200;   // two hundred seconds

            // The transition arms and starts on the next bar, so the wait before it runs is
            // not part of its length: measured from the arm, every length came out exactly
            // one bar long, which is the arm and not the transition.
            while (rendered < limit && engine.getTransitionState() != MixEngine::TransitionState::running)
            {
                engine.render (master, cue, block);
                rendered += block;
            }

            juce::int64 running = 0;

            while (running < limit)
            {
                engine.render (master, cue, block);
                running += block;

                if (engine.getTransitionProgress() >= 1.0f)
                    break;
            }

            const double measuredSeconds = static_cast<double> (running) / rate;
            const double expectedSeconds = beats * (60.0 / bpm);
            const double error = std::abs (measuredSeconds - expectedSeconds);

            // One block of slack: the transition ends inside the block it finishes in.
            const bool passed = error <= (static_cast<double> (block) / rate) * 1.5;
            failed += passed ? 0 : 1;
            ++cases;

            std::printf ("{\"transitionLength\": {\"beats\": %d, \"bars\": %.2f, \"expectedSeconds\": %.3f, "
                         "\"measuredSeconds\": %.3f, \"errorSeconds\": %.3f, \"passed\": %s}}\n",
                         beats, beats / 4.0, expectedSeconds, measuredSeconds, error,
                         passed ? "true" : "false");
        }

        std::printf ("{\"transitionLengthSummary\": {\"cases\": %d, \"failed\": %d, \"passed\": %s}}\n",
                     cases, failed, failed == 0 ? "true" : "false");
        std::fflush (stdout);

        return failed == 0 ? 0 : 1;
    }

    // Phrase alignment at both ends: the start waits for the outgoing deck's next phrase,
    // and the length is a whole number of phrases so the handover lands on one too. The
    // case where the two grids cannot agree is measured as well, because "shorter by a
    // phrase and say so" is a claim and a claim needs a number.
    if (options.phrases)
    {
        int failed = 0;
        int cases = 0;

        const double rate = 48000.0;
        const int block = 256;
        const double bpm = 124.0;
        const double seconds = 400.0;
        const double beatSeconds = 60.0 / bpm;
        const int phraseBeats = 64;          // sixteen bars
        const int requestedBeats = 256;      // sixty-four bars

        for (const int scenario : { 0, 1 })
        {
            TrackInfo info;
            info.title = "phrase";
            info.bpm = bpm;
            info.bpmConfidence = 1.0;
            info.firstBeatSeconds = 0.0;
            info.durationSeconds = seconds;
            info.sampleRate = rate;
            info.numChannels = 2;

            auto makeLoaded = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& trackInfo)
            {
                auto loaded = std::make_shared<Deck::LoadedTrack>();
                loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
                loaded->info = trackInfo;
                loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
                loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
                return loaded;
            };

            MixEngine engine;
            engine.prepare (rate, block);
            engine.deck (0).setTrack (makeLoaded (makeSyntheticTrack (bpm, 0, false, seconds, rate), info));
            engine.deck (1).setTrack (makeLoaded (makeSyntheticTrack (bpm, 5, false, seconds, rate), info));
            engine.deck (0).setRate (1.0);
            engine.deck (1).setRate (1.0);
            engine.setPhraseBeats (phraseBeats);
            engine.setTransitionBeats (requestedBeats);
            engine.setCrossfader (0.0f);

            // The press lands mid-phrase on purpose: that is what the alignment is for.
            engine.deck (0).seekSeconds (3.3);
            engine.deck (0).setPlaying (true);

            if (scenario == 1)
            {
                // The incoming deck is already playing and is not on a phrase, so the two
                // grids cannot agree: the transition has to give up a phrase and say so.
                engine.deck (1).seekSeconds (2.0);
                engine.deck (1).setPlaying (true);
            }

            engine.startTransition();

            juce::AudioBuffer<float> master (2, block);
            juce::AudioBuffer<float> cue (2, block);

            juce::int64 rendered = 0;
            const juce::int64 limit = static_cast<juce::int64> (rate) * 200;

            while (rendered < limit && engine.getTransitionState() != MixEngine::TransitionState::running)
            {
                engine.render (master, cue, block);
                rendered += block;
            }

            const double startBeat = (engine.deck (0).getPositionSeconds() - info.firstBeatSeconds) / beatSeconds;
            const double startRemainder = std::fmod (startBeat, static_cast<double> (phraseBeats));
            const double startOff = std::min (startRemainder, phraseBeats - startRemainder);

            const int used = engine.getTransitionBeatsUsed();
            const bool shortened = engine.wasShortenedByPhrase();

            // Run the transition out, then ask where the incoming deck is: the handover
            // has to land on a phrase of that deck as well as of this one. Measured at
            // the handover and not after the tail, because the tail is the outgoing deck's
            // sound ringing on while the incoming deck keeps playing.
            while (rendered < limit && engine.getTransitionProgress() < 1.0f)
            {
                engine.render (master, cue, block);
                rendered += block;
            }

            const double endBeat = (engine.deck (1).getPositionSeconds() - info.firstBeatSeconds) / beatSeconds;
            const double endRemainder = std::fmod (endBeat, static_cast<double> (phraseBeats));
            const double endOff = std::min (endRemainder, phraseBeats - endRemainder);

            const int expectedUsed = scenario == 0 ? requestedBeats : requestedBeats - phraseBeats;
            const bool startAligned = startOff <= 0.05;
            const bool endAligned = endOff <= 0.05;
            const bool lengthRight = used == expectedUsed;
            const bool flagRight = shortened == (scenario == 1);
            const bool passed = startAligned && lengthRight && flagRight && (scenario == 1 || endAligned);

            failed += passed ? 0 : 1;
            ++cases;

            std::printf ("{\"phrases\": {\"scenario\": %d, \"startBeat\": %.3f, \"startOffPhrase\": %.3f, "
                         "\"beatsUsed\": %d, \"expectedBeats\": %d, \"shortened\": %s, "
                         "\"endBeat\": %.3f, \"endOffPhrase\": %.3f, \"startAligned\": %s, "
                         "\"endAligned\": %s, \"passed\": %s}}\n",
                         scenario, startBeat, startOff, used, expectedUsed,
                         shortened ? "true" : "false", endBeat, endOff,
                         startAligned ? "true" : "false", endAligned ? "true" : "false",
                         passed ? "true" : "false");
        }

        std::printf ("{\"phrasesSummary\": {\"cases\": %d, \"failed\": %d, \"passed\": %s}}\n",
                     cases, failed, failed == 0 ? "true" : "false");
        std::fflush (stdout);

        return failed == 0 ? 0 : 1;
    }

    // The handover's tail: his rule has the outgoing kick and bass still playing sixteen
    // bars after the handover, and nothing above them. Measured on two tones, one low and
    // one high, because "the low band is still there and the highs are gone" is a claim
    // about two numbers.
    if (options.tail)
    {
        const double rate = 48000.0;
        const int block = 256;
        const double bpm = 124.0;
        const double seconds = 120.0;
        const double beatSeconds = 60.0 / bpm;
        const double barSeconds = 4.0 * beatSeconds;
        const int beats = 16;                 // a four bar transition, so the tail is the thing measured
        const double lengthSeconds = beats * beatSeconds;
        const int tailBars = 16;

        const double lowHz = 80.0;
        const double highHz = 5000.0;

        auto makeTones = [rate, seconds, lowHz, highHz] (double lowGain, double highGain)
        {
            juce::AudioBuffer<float> buffer (2, static_cast<int> (seconds * rate));
            buffer.clear();

            for (int i = 0; i < buffer.getNumSamples(); ++i)
            {
                const double t = static_cast<double> (i) / rate;
                const double value = lowGain * std::sin (2.0 * juce::MathConstants<double>::pi * lowHz * t)
                                     + highGain * std::sin (2.0 * juce::MathConstants<double>::pi * highHz * t);
                buffer.setSample (0, i, static_cast<float> (value));
                buffer.setSample (1, i, static_cast<float> (value));
            }

            return buffer;
        };

        TrackInfo info;
        info.title = "tail";
        info.bpm = bpm;
        info.bpmConfidence = 1.0;
        info.firstBeatSeconds = 0.0;
        info.durationSeconds = seconds;
        info.sampleRate = rate;
        info.numChannels = 2;

        auto makeLoaded = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& trackInfo)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
            loaded->info = trackInfo;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            return loaded;
        };

        MixEngine engine;
        engine.prepare (rate, block);
        engine.deck (0).setTrack (makeLoaded (makeTones (0.20, 0.20), info));
        engine.deck (1).setTrack (makeLoaded (makeTones (0.0, 0.0), info));
        engine.deck (0).setRate (1.0);
        engine.deck (1).setRate (1.0);
        engine.deck (0).setPlaying (true);
        engine.setCrossfader (0.0f);
        engine.setPhraseBeats (4);
        engine.setTransitionBeats (beats);
        engine.setTailBars (tailBars);
        engine.setStagedRemoval (false);
        engine.setModeAmount (0.0f);
        engine.startTransition();

        juce::AudioBuffer<float> master (2, block);
        juce::AudioBuffer<float> cue (2, block);

        const double totalSeconds = lengthSeconds + tailBars * barSeconds + 4.0;
        juce::AudioBuffer<float> capture (2, static_cast<int> (totalSeconds * rate));
        capture.clear();

        int written = 0;
        juce::int64 rendered = 0;
        const juce::int64 limit = static_cast<juce::int64> (rate) * 200;

        while (rendered < limit && engine.getTransitionState() != MixEngine::TransitionState::running)
        {
            engine.render (master, cue, block);
            rendered += block;
        }

        while (rendered < limit && written + block <= capture.getNumSamples())
        {
            engine.render (master, cue, block);
            rendered += block;

            for (int ch = 0; ch < 2; ++ch)
                capture.copyFrom (ch, written, master, ch, 0, block);

            written += block;

            if (engine.getTransitionState() == MixEngine::TransitionState::idle)
                break;
        }

        const int window = static_cast<int> (rate * 0.5);
        auto at = [&] (double secondsFromStart)
        {
            return static_cast<int> (secondsFromStart * rate);
        };

        const double lowBefore = toneDb (capture, at (0.5), window, lowHz, rate);
        const double highBefore = toneDb (capture, at (0.5), window, highHz, rate);

        // A bar after the handover the low has to still be there, and four bars after it
        // the highs have to be gone: the tail filter is fed the deck's whole signal at the
        // handover, so its own settling is a bar of the measurement and not a claim.
        const double oneBarAfter = lengthSeconds + barSeconds;
        const double highOneBarAfter = toneDb (capture, at (oneBarAfter), window, highHz, rate);
        const double lowOneBarAfter = toneDb (capture, at (oneBarAfter), window, lowHz, rate);

        const double fourBarsAfter = lengthSeconds + 4.0 * barSeconds;
        const double highAtFourBars = toneDb (capture, at (fourBarsAfter), window, highHz, rate);

        // Fifteen bars after the handover the low is still playing; seventeen bars after,
        // the tail has ended and it is gone.
        const double lowAtFifteen = toneDb (capture, at (lengthSeconds + 15.0 * barSeconds), window, lowHz, rate);
        const double lowAtSeventeen = toneDb (capture, at (lengthSeconds + 17.0 * barSeconds), window, lowHz, rate);

        const bool highsGone = highAtFourBars <= highBefore - 35.0;
        const bool lowStillThere = lowOneBarAfter >= lowBefore - 6.0;
        const bool lowHeld = lowAtFifteen >= lowBefore - 6.0;
        const bool lowEnded = lowAtSeventeen <= lowBefore - 40.0;

        const bool passed = highsGone && lowStillThere && lowHeld && lowEnded;

        std::printf ("{\"tail\": {\"lowBefore\": %.1f, \"highBefore\": %.1f, "
                     "\"highOneBarAfter\": %.1f, \"highAt4Bars\": %.1f, \"lowOneBarAfter\": %.1f, "
                     "\"lowAt15Bars\": %.1f, \"lowAt17Bars\": %.1f, \"highsGone\": %s, "
                     "\"lowHeld\": %s, \"lowEnded\": %s, \"passed\": %s}}\n",
                     lowBefore, highBefore, highOneBarAfter, highAtFourBars, lowOneBarAfter,
                     lowAtFifteen, lowAtSeventeen, highsGone ? "true" : "false",
                     lowHeld ? "true" : "false", lowEnded ? "true" : "false",
                     passed ? "true" : "false");

        std::printf ("{\"tailSummary\": {\"cases\": 1, \"failed\": %d, \"passed\": %s}}\n",
                     passed ? 0 : 1, passed ? "true" : "false");
        std::fflush (stdout);

        return passed ? 0 : 1;
    }

    // Staged element removal: four steady tones, one in each band the lane works on, and
    // the order they leave in is the claim. The kick goes first, then the bass, then the
    // mids, then the highs, each inside its own stretch of the transition.
    if (options.stages)
    {
        const double rate = 48000.0;
        const int block = 256;
        const double bpm = 124.0;
        const double seconds = 40.0;
        const double beatSeconds = 60.0 / bpm;
        const int beats = 64;                 // sixteen bars: long enough to see four stages
        const double lengthSeconds = beats * beatSeconds;

        const double frequencies[4] = { 80.0, 250.0, 800.0, 5000.0 };
        const char* names[4] = { "kick", "bass", "mids", "highs" };

        // One tone per band, all steady, so a band going quiet is the lane and nothing else.
        juce::AudioBuffer<float> tones (2, static_cast<int> (seconds * rate));
        tones.clear();

        for (int i = 0; i < tones.getNumSamples(); ++i)
        {
            const double t = static_cast<double> (i) / rate;
            double value = 0.0;

            for (const double f : frequencies)
                value += 0.15 * std::sin (2.0 * juce::MathConstants<double>::pi * f * t);

            tones.setSample (0, i, static_cast<float> (value));
            tones.setSample (1, i, static_cast<float> (value));
        }

        juce::AudioBuffer<float> silence (2, tones.getNumSamples());
        silence.clear();

        TrackInfo info;
        info.title = "tones";
        info.bpm = bpm;
        info.bpmConfidence = 1.0;
        info.firstBeatSeconds = 0.0;
        info.durationSeconds = seconds;
        info.sampleRate = rate;
        info.numChannels = 2;

        auto makeLoaded = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& trackInfo)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
            loaded->info = trackInfo;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            return loaded;
        };

        MixEngine engine;
        engine.prepare (rate, block);
        engine.deck (0).setTrack (makeLoaded (std::move (tones), info));
        engine.deck (1).setTrack (makeLoaded (std::move (silence), info));
        engine.deck (0).setRate (1.0);
        engine.deck (1).setRate (1.0);
        engine.deck (0).setPlaying (true);
        engine.setCrossfader (0.0f);
        engine.setPhraseBeats (4);
        engine.setTransitionBeats (beats);
        engine.setStagedRemoval (true);
        // The mode's own colour is left out, so what is measured is the lane and not the
        // filter sweep the mode happens to be on.
        engine.setModeAmount (0.0f);
        engine.startTransition();

        juce::AudioBuffer<float> master (2, block);
        juce::AudioBuffer<float> cue (2, block);

        const int totalSamples = static_cast<int> (lengthSeconds * rate) + static_cast<int> (rate * 2.0);
        juce::AudioBuffer<float> capture (2, totalSamples);
        capture.clear();

        int written = 0;
        juce::int64 rendered = 0;
        const juce::int64 limit = static_cast<juce::int64> (rate) * 60;

        while (rendered < limit && engine.getTransitionState() != MixEngine::TransitionState::running)
        {
            engine.render (master, cue, block);
            rendered += block;
        }

        while (rendered < limit && written + block <= totalSamples)
        {
            engine.render (master, cue, block);
            rendered += block;

            for (int ch = 0; ch < 2; ++ch)
                capture.copyFrom (ch, written, master, ch, 0, block);

            written += block;

            if (engine.getTransitionProgress() >= 1.0f)
                break;
        }

        // The level of each tone before the transition, and the point in the transition
        // where it has fallen twelve decibels. Twelve is a drop a DJ hears; a single
        // decibel would be the crossfade rather than the lane.
        const int preWindow = static_cast<int> (rate * 0.5);
        double preLevel[4];
        double fellAt[4];
        bool fell[4];

        for (int band = 0; band < 4; ++band)
        {
            preLevel[band] = toneDb (capture, 0, preWindow, frequencies[band], rate);
            fell[band] = false;
            fellAt[band] = 1.0;

            for (double p = 0.02; p <= 1.0; p += 0.02)
            {
                const int start = static_cast<int> (p * lengthSeconds * rate);
                const int window = static_cast<int> (rate * 0.10);
                const double level = toneDb (capture, start, window, frequencies[band], rate);

                if (level <= preLevel[band] - 12.0)
                {
                    fell[band] = true;
                    fellAt[band] = p;
                    break;
                }
            }
        }

        const bool order = fell[0] && fell[1] && fell[2] && fell[3]
                           && fellAt[0] < fellAt[1] && fellAt[1] < fellAt[2] && fellAt[2] < fellAt[3];

        // And each one leaves inside its own stretch, so the order is the lane's and not
        // four bands drifting down together.
        const double stageWindows[4][2] = { { 0.00, 0.30 }, { 0.10, 0.55 }, { 0.28, 0.78 }, { 0.50, 0.95 } };
        bool inside = true;

        for (int band = 0; band < 4; ++band)
            inside = inside && fell[band]
                     && fellAt[band] >= stageWindows[band][0]
                     && fellAt[band] <= stageWindows[band][1];

        const bool passed = order && inside;

        for (int band = 0; band < 4; ++band)
            std::printf ("{\"stage\": {\"band\": \"%s\", \"preDb\": %.1f, \"fellAt\": %.2f, \"fell\": %s}}\n",
                         names[band], preLevel[band], fellAt[band], fell[band] ? "true" : "false");

        std::printf ("{\"stagesSummary\": {\"cases\": 4, \"failed\": %d, \"order\": %s, \"inWindow\": %s, "
                     "\"passed\": %s}}\n",
                     passed ? 0 : 1, order ? "true" : "false", inside ? "true" : "false",
                     passed ? "true" : "false");
        std::fflush (stdout);

        return passed ? 0 : 1;
    }

    // Ten minutes of audio through the real engine with all three EQ knobs moving, with
    // every allocation counted. The callback must allocate nothing: a knob moving is the
    // one time the coefficient maths runs, and it used to make three new objects a block.
    if (options.eqAlloc)
    {
        constexpr int eqBlock = 64;
        const double eqRate = 48000.0;
        const double eqSeconds = 90.0;

        TrackInfo info;
        info.title = "eqalloc";
        info.bpm = 124.0;
        info.bpmConfidence = 1.0;
        info.firstBeatSeconds = 0.0;
        info.durationSeconds = eqSeconds;
        info.sampleRate = eqRate;
        info.numChannels = 2;

        auto eqTrack = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& trackInfo)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
            loaded->info = trackInfo;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            return loaded;
        };

        MixEngine engine;
        engine.prepare (eqRate, eqBlock);
        engine.deck (0).setTrack (eqTrack (makeSyntheticTrack (124.0, 0, false, eqSeconds, eqRate), info));
        engine.deck (0).setRate (1.0);
        engine.deck (0).setPlaying (true);

        juce::AudioBuffer<float> master (2, eqBlock);
        juce::AudioBuffer<float> cue (2, eqBlock);

        const int blocks = static_cast<int> (eqRate / eqBlock) * 600;   // ten minutes
        long long measured = 0;

        // The counter has to be shown to work before a zero means anything: one allocation
        // made on purpose, counted, then the count is put back to zero.
        allocationCount.store (0);
        countingAllocations.store (true);
        {
            // An explicit call, because the compiler is allowed to throw away a new and a
            // delete of the same pointer, and then the control counts nothing and a zero
            // means nothing either.
            void* control = ::operator new (64);
            ::operator delete (control);
        }
        const long long controlCount = allocationCount.load();
        allocationCount.store (0);

        for (int i = 0; i < blocks; ++i)
        {
            const auto sweep = static_cast<float> (std::sin (i * 0.004));
            engine.deck (0).setEqDb (0, 12.0f * sweep);
            engine.deck (0).setEqDb (1, -12.0f * sweep);
            engine.deck (0).setEqDb (2, 6.0f * sweep);
            engine.render (master, cue, eqBlock);
        }

        countingAllocations.store (false);
        measured = allocationCount.load();

        const bool passed = measured == 0 && controlCount > 0;

        std::printf ("{\"eqAlloc\": {\"seconds\": 600, \"blockSize\": %d, \"blocks\": %d, "
                     "\"allocations\": %lld, \"controlAllocations\": %lld, \"passed\": %s}}\n",
                     eqBlock, blocks, measured, controlCount, passed ? "true" : "false");
        std::fflush (stdout);

        return passed ? 0 : 1;
    }

    // The EQ's coefficients written in place against JUCE's own makers, at the frequencies
    // and Q values the deck really uses. The deck stopped calling makeLowShelf and friends
    // from the audio thread because each call allocates; this proves the numbers did not
    // change when the calls went away.
    if (options.eqCoeff)
    {
        int failed = 0;
        int cases = 0;

        for (const double rate : { 44100.0, 48000.0 })
        {
            for (const double db : { -24.0, -12.0, -6.0, -3.0, 0.0, 3.0, 6.0, 12.0 })
            {
                const auto linear = juce::Decibels::decibelsToGain (static_cast<float> (db));

                struct BandCase
                {
                    const char* name;
                    std::function<juce::dsp::IIR::Coefficients<float>::Ptr()> juce;
                    std::function<void (juce::dsp::IIR::Coefficients<float>&)> mine;
                };

                const BandCase bands[] = {
                    { "low",  [&] { return juce::dsp::IIR::Coefficients<float>::makeLowShelf (rate, 200.0, 0.7f, linear); },
                              [&] (juce::dsp::IIR::Coefficients<float>& c) { Deck::writeLowShelfCoefficients (c, rate, 200.0, 0.7, linear); } },
                    { "mid",  [&] { return juce::dsp::IIR::Coefficients<float>::makePeakFilter (rate, 1000.0, 0.9f, linear); },
                              [&] (juce::dsp::IIR::Coefficients<float>& c) { Deck::writePeakCoefficients (c, rate, 1000.0, 0.9, linear); } },
                    { "high", [&] { return juce::dsp::IIR::Coefficients<float>::makeHighShelf (rate, 4000.0, 0.7f, linear); },
                              [&] (juce::dsp::IIR::Coefficients<float>& c) { Deck::writeHighShelfCoefficients (c, rate, 4000.0, 0.7, linear); } }
                };

                for (const auto& band : bands)
                {
                    ++cases;
                    const auto expected = band.juce();
                    juce::dsp::IIR::Coefficients<float> mine (*expected);
                    band.mine (mine);

                    float worst = 0.0f;
                    juce::String detail;

                    for (int i = 0; i < 5; ++i)
                    {
                        const float got = mine.coefficients[i];
                        const float want = expected->coefficients[i];
                        worst = juce::jmax (worst, std::abs (got - want));
                        detail << (i == 0 ? "" : ", ") << juce::String (got, 6);
                    }

                    const bool passed = worst < 1.0e-6f;
                    failed += passed ? 0 : 1;

                    std::printf ("{\"eqCoeff\": {\"rate\": %.0f, \"gainDb\": %.1f, \"band\": \"%s\", "
                                 "\"measured\": [%s], \"worstError\": %.8f, \"passed\": %s}}\n",
                                 rate, db, band.name, detail.toRawUTF8(),
                                 static_cast<double> (worst), passed ? "true" : "false");
                }
            }
        }

        std::printf ("{\"eqCoeffSummary\": {\"cases\": %d, \"failed\": %d, \"passed\": %s}}\n",
                     cases, failed, failed == 0 ? "true" : "false");
        std::fflush (stdout);

        return failed == 0 ? 0 : 1;
    }

    // Output routing: which pair of the device's outputs carries the master and which
    // carries the cue. A runner cannot be given an interface with four outputs, so the
    // arithmetic is measured here on the buffers a device would hand over. This proves
    // the writer, not a device: the device side is read from the app's own trail.
    if (options.routing)
    {
        struct RoutingCase
        {
            const char* name;
            int channels;
            int masterPair;
            int cuePair;
            bool split;
        };

        const RoutingCase cases[] = {
            { "four outputs, master 1+2 and cue 3+4", 4, 0, 1, false },
            { "four outputs, master 3+4 and cue 1+2", 4, 1, 0, false },
            { "two outputs, split off", 2, 0, 1, false },
            { "two outputs, split on", 2, 0, 1, true }
        };

        const int caseCount = static_cast<int> (sizeof (cases) / sizeof (cases[0]));
        int failed = 0;

        for (const auto& c : cases)
        {
            juce::AudioBuffer<float> master (2, blockSize);
            juce::AudioBuffer<float> phones (2, blockSize);
            juce::AudioBuffer<float> device (c.channels, blockSize);

            master.clear();
            phones.clear();
            device.clear();

            for (int ch = 0; ch < 2; ++ch)
            {
                juce::FloatVectorOperations::fill (master.getWritePointer (ch), 0.5f, blockSize);
                juce::FloatVectorOperations::fill (phones.getWritePointer (ch), 0.25f, blockSize);
            }

            MixEngine::writeToDevice (device, 0, master, phones, c.masterPair, c.cuePair, c.split);

            const bool separate = c.channels >= 4;
            const int cueStart = c.cuePair * 2;
            juce::String measured;
            float worst = 0.0f;

            for (int ch = 0; ch < c.channels; ++ch)
            {
                const float expected = separate ? ((ch >= cueStart && ch < cueStart + 2) ? 0.25f : 0.5f)
                                                : (c.split ? 0.25f : 0.5f);
                const float got = device.getSample (ch, blockSize / 2);

                worst = juce::jmax (worst, std::abs (got - expected));
                measured << (ch == 0 ? "" : ", ") << juce::String (got, 4);
            }

            const bool passed = worst < 1.0e-6f;
            failed += passed ? 0 : 1;

            std::printf ("{\"routing\": {\"case\": \"%s\", \"channels\": %d, \"masterPair\": %d, "
                         "\"cuePair\": %d, \"split\": %s, \"measured\": [%s], \"worstError\": %.6f, "
                         "\"passed\": %s}}\n",
                         c.name, c.channels, c.masterPair, c.cuePair, c.split ? "true" : "false",
                         measured.toRawUTF8(), static_cast<double> (worst), passed ? "true" : "false");
        }

        std::printf ("{\"routingSummary\": {\"cases\": %d, \"failed\": %d, \"passed\": %s}}\n",
                     caseCount, failed, failed == 0 ? "true" : "false");
        std::fflush (stdout);

        return failed == 0 ? 0 : 1;
    }

    // Bars and sections: the bar phase has to be found from the low band, not
    // assumed to be the first beat, and the section labels have to follow the level.
    if (options.structure)
    {
        const double structureBpm = 124.0;
        const double structureSeconds = 100.0;
        const auto base = makeSyntheticTrack (structureBpm, 9, true, structureSeconds, engineRate);

        auto addThump = [] (juce::AudioBuffer<float>& buffer, double bpm, int phase, double seconds)
        {
            const double beatSeconds = 60.0 / bpm;
            const int numBeats = static_cast<int> (seconds / beatSeconds);

            for (int beat = phase; beat < numBeats; beat += 4)
            {
                const int start = static_cast<int> (beat * beatSeconds * engineRate);
                const int length = static_cast<int> (0.12 * engineRate);

                for (int i = 0; i < length && start + i < buffer.getNumSamples(); ++i)
                {
                    const double t = i / engineRate;
                    const float sample = static_cast<float> (0.5 * std::exp (-t * 18.0)
                                                             * std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t));
                    buffer.addSample (0, start + i, sample);
                    buffer.addSample (1, start + i, sample);
                }
            }
        };

        bool passed = true;

        for (int expectedPhase = 0; expectedPhase < 2; ++expectedPhase)
        {
            auto material = base;
            addThump (material, structureBpm, expectedPhase, structureSeconds);

            const auto analysis = TrackAnalyzer::analyse (material, engineRate);
            const bool bpmOk = std::abs (analysis.bpm - structureBpm) < 1.0;
            const bool phaseOk = analysis.barPhaseBeats == expectedPhase;
            passed = passed && bpmOk && phaseOk;

            std::printf ("{\"structure\": {\"case\": \"thump on beat %d\", \"bpm\": %.2f, "
                         "\"firstBeat\": %.3f, \"barPhase\": %d, \"expectedPhase\": %d, "
                         "\"sections\": %d, \"passed\": %s}}\n",
                         expectedPhase, analysis.bpm, analysis.firstBeatSeconds, analysis.barPhaseBeats,
                         expectedPhase, static_cast<int> (analysis.sections.size()),
                         (bpmOk && phaseOk) ? "true" : "false");
        }

        // A quiet intro and outro with a loud body: the labels have to follow.
        auto shaped = base;
        const int shapedSamples = shaped.getNumSamples();

        for (int ch = 0; ch < shaped.getNumChannels(); ++ch)
        {
            auto* data = shaped.getWritePointer (ch);

            for (int i = 0; i < shapedSamples; ++i)
            {
                const double t = i / engineRate;
                const double gain = (t < 20.0 || t > 80.0) ? 0.25 : 1.0;
                data[i] = static_cast<float> (data[i] * gain);
            }
        }

        const auto shapedAnalysis = TrackAnalyzer::analyse (shaped, engineRate);

        juce::String names;
        bool hasDrop = false, hasIntro = false;

        for (const auto& section : shapedAnalysis.sections)
        {
            names << section.name << " " << juce::String (section.barCount) << " | ";
            hasDrop = hasDrop || section.name == "Drop";
            hasIntro = hasIntro || section.name == "Intro";
        }

        std::printf ("{\"structure\": {\"case\": \"labels\", \"sections\": \"%s\", "
                     "\"confident\": %s, \"strongBoundaries\": %d, \"strongestNovelty\": %.4f, "
                     "\"hasDrop\": %s, \"hasIntro\": %s, \"passed\": %s}}\n",
                     names.toRawUTF8(),
                     shapedAnalysis.sectionConfident ? "true" : "false",
                     shapedAnalysis.strongBoundaries,
                     shapedAnalysis.strongestNovelty,
                     hasDrop ? "true" : "false", hasIntro ? "true" : "false",
                     (hasDrop && hasIntro) ? "true" : "false");

        passed = passed && hasDrop && hasIntro;

        std::printf ("{\"structureSummary\": {\"passed\": %s}}\n", passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // Armed timing: a transition must start on the beat it armed for, with a
    // stretched deck as well as an unstretched one. The rack latches the target
    // beat when the press arms it; this measures the sample it actually started
    // on against that beat, so a start on the one-second timeout cannot pass.
    if (options.armed)
    {
        auto materialA = makeSyntheticTrack (124.0, 9, true, 24.0, engineRate);
        auto materialB = makeSyntheticTrack (128.0, 0, false, 24.0, engineRate);

        struct ArmedCase { double rate; double armAtSeconds; };

        // Two arm points and three rates: unity, and the two the sync button
        // produces for a 124/128 pair. 4.72 s is just before a beat boundary.
        const ArmedCase cases[] = { { 1.0000, 3.10 }, { 1.0322, 3.10 }, { 0.9690, 3.10 },
                                    { 1.0322, 4.72 }, { 1.0000, 4.72 } };

        const int numCases = static_cast<int> (sizeof (cases) / sizeof (cases[0]));
        bool allPassed = true;

        for (const auto& testCase : cases)
        {
            MixEngine engineToUse;
            engineToUse.prepare (engineRate, blockSize);

            auto loadInto = [&] (int index, juce::AudioBuffer<float>& material, double bpm)
            {
                auto loaded = std::make_shared<Deck::LoadedTrack>();
                loaded->audio = std::make_shared<juce::AudioBuffer<float>> (material);
                loaded->info.bpm = bpm;
                loaded->info.sampleRate = engineRate;
                loaded->info.durationSeconds = 24.0;
                loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
                loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
                engineToUse.deck (index).setTrack (loaded);
            };

            loadInto (0, materialA, 124.0);
            loadInto (1, materialB, 128.0);

            engineToUse.setCrossfader (0.0f);
            engineToUse.deck (0).setRate (testCase.rate);
            engineToUse.deck (0).setPlaying (true);

            juce::AudioBuffer<float> master (2, blockSize);
            juce::AudioBuffer<float> cue (2, blockSize);

            const int blocksToArm = static_cast<int> (testCase.armAtSeconds * engineRate / blockSize);

            for (int i = 0; i < blocksToArm; ++i)
                engineToUse.render (master, cue, blockSize);

            const double bpm = engineToUse.deck (0).getBpm();
            const double beatSeconds = bpm > 0.0 ? 60.0 / bpm : 0.0;
            const double armPosition = engineToUse.deck (0).getPositionSeconds();
            const double armBeat = beatSeconds > 0.0
                                       ? (armPosition - engineToUse.deck (0).getFirstBeatSeconds()) / beatSeconds
                                       : 0.0;
            // The rack arms for the next downbeat of the outgoing deck, not the next
            // beat: the checklist asks for a transition at the next bar. The bar phase
            // is the deck's, so a track read a beat out can be corrected and the rack
            // follows the correction.
            const int barPhase = engineToUse.deck (0).getBarPhaseBeats();
            const double nextBeat = std::floor (armBeat) + 1.0;
            double intoBar = std::fmod (nextBeat - static_cast<double> (barPhase), 4.0);

            if (intoBar < 0.0)
                intoBar += 4.0;

            const double targetBeat = nextBeat + (intoBar < 1.0e-9 ? 0.0 : 4.0 - intoBar);
            const bool targetIsDownbeat = std::abs (std::fmod (targetBeat - barPhase, 4.0)) < 1.0e-9;
            const juce::int64 armSample = engineToUse.getRenderedSamples();
            const double expected = static_cast<double> (armSample)
                                    + (targetBeat - armBeat) * beatSeconds * engineRate / testCase.rate;

            engineToUse.startTransition();

            // A wait for the next downbeat can be a whole bar, so the cap is six
            // seconds rather than two and a half.
            const int maxBlocks = static_cast<int> (6.0 * engineRate / blockSize);
            int blocks = 0;

            // ARMED is not idle: waiting for the state to leave idle stops the loop
            // before the transition has started, which reads a start sample of -1.
            // The start sample is the thing being measured, so wait for it.
            while (blocks < maxBlocks && engineToUse.getTransitionStartSample() < 0)
            {
                engineToUse.render (master, cue, blockSize);
                ++blocks;
            }

            const double actual = static_cast<double> (engineToUse.getTransitionStartSample());
            const double errorSamples = actual - expected;
            const bool started = engineToUse.getTransitionStartSample() >= 0;

            // How far the deck's own position has drifted from wall-clock x rate by
            // the time the press lands. Zero is what a locked grid needs.
            const double positionDrift = armPosition - testCase.armAtSeconds * testCase.rate;

            // The tolerance is 256 samples, 5.3 ms at 48 kHz and about 1% of a beat
            // at this tempo. It used to have to absorb the deck's own clock running
            // 0.8% fast while stretched, which is half a beat over a thirty second
            // mix; the reader now carries its fractional frame instead, so the clock
            // is exact and the wait for a downbeat lands where it should. The drift is
            // still printed beside the error, and the workflow gates it separately.
            const double waitSamples = expected - static_cast<double> (armSample);
            const double tolerance = 256.0;
            const bool passed = started && targetIsDownbeat && std::abs (errorSamples) <= tolerance;

            allPassed = allPassed && passed;

            std::printf ("{\"armed\": {\"rate\": %.4f, \"armSeconds\": %.2f, \"armBeat\": %.3f, "
                         "\"barPhase\": %d, \"targetBeat\": %.0f, \"targetIsDownbeat\": %s, "
                         "\"expectedSample\": %.0f, \"actualSample\": %.0f, "
                         "\"errorSamples\": %.1f, \"toleranceSamples\": %.1f, \"positionDriftSeconds\": %.4f, "
                         "\"started\": %s, \"passed\": %s}}\n",
                         testCase.rate, testCase.armAtSeconds, armBeat, barPhase, targetBeat,
                         targetIsDownbeat ? "true" : "false",
                         expected, actual, errorSamples, tolerance, positionDrift,
                         started ? "true" : "false", passed ? "true" : "false");
        }

        std::printf ("{\"armedSummary\": {\"cases\": %d, \"passed\": %s}}\n",
                     numCases, allPassed ? "true" : "false");

        return allPassed ? 0 : 1;
    }

    // Tap tempo: the number a person taps out has to come back as a tempo, and one
    // stray tap must not move it.
    if (options.tap)
    {
        TapTempo twoTaps;
        twoTaps.tap (0.0);
        const bool oneTapIsNotATempo = ! twoTaps.hasTempo();
        twoTaps.tap (0.5);
        const double bpmTwoTaps = twoTaps.getBpm();
        const bool twoTapsGive120 = std::abs (bpmTwoTaps - 120.0) < 0.01;

        TapTempo steady;
        for (int i = 0; i < 5; ++i)
            steady.tap (i * 0.4);
        const bool steadyGives150 = std::abs (steady.getBpm() - 150.0) < 0.01;

        // A late tap is one interval out of several, and the median ignores it.
        steady.tap (1.6 + 0.52);
        const bool strayTapIgnored = std::abs (steady.getBpm() - 150.0) < 0.01;

        // A pause longer than the reset gap starts again.
        TapTempo paused;
        paused.tap (0.0);
        paused.tap (0.5);
        paused.tap (3.0);
        const bool pauseRestarts = ! paused.hasTempo();

        TapTempo fast;
        for (int i = 0; i < 4; ++i)
            fast.tap (i * 0.1);
        const bool clampsAtTop = std::abs (fast.getBpm() - TapTempo::maxBpm) < 0.01;

        TapTempo slow;
        for (int i = 0; i < 4; ++i)
            slow.tap (i * 1.9);
        const bool clampsAtBottom = std::abs (slow.getBpm() - TapTempo::minBpm) < 0.01;

        TapTempo cleared;
        cleared.tap (0.0);
        cleared.tap (0.5);
        cleared.reset();
        const bool resetClears = ! cleared.hasTempo() && cleared.getBpm() == 0.0;

        const bool passed = oneTapIsNotATempo && twoTapsGive120 && steadyGives150 && strayTapIgnored
                            && pauseRestarts && clampsAtTop && clampsAtBottom && resetClears;

        std::printf ("{\"tap\": {\"bpmTwoTaps\": %.2f, \"steadyBpm\": %.2f, \"fastBpm\": %.2f, "
                     "\"slowBpm\": %.2f, \"oneTapIsNotATempo\": %s, \"twoTapsGive120\": %s, "
                     "\"steadyGives150\": %s, \"strayTapIgnored\": %s, \"pauseRestarts\": %s, "
                     "\"clampsAtTop\": %s, \"clampsAtBottom\": %s, \"resetClears\": %s, "
                     "\"passed\": %s}}\n",
                     bpmTwoTaps, 150.0, fast.getBpm(), slow.getBpm(),
                     oneTapIsNotATempo ? "true" : "false", twoTapsGive120 ? "true" : "false",
                     steadyGives150 ? "true" : "false", strayTapIgnored ? "true" : "false",
                     pauseRestarts ? "true" : "false", clampsAtTop ? "true" : "false",
                     clampsAtBottom ? "true" : "false", resetClears ? "true" : "false",
                     passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // The master reverb: the decay knob is in seconds, so the harness measures the
    // tail and checks it against the knob rather than trusting the topology.
    if (options.reverb)
    {
        constexpr double rate = 48000.0;

        // A 0.1 s burst at 1 kHz, then silence: the decay slope is measured on a
        // mid-frequency signal, which is the decay a listener hears, rather than on
        // a broadband impulse where the damped top end pulls the number down.
        auto measureRt60 = [rate] (float decaySeconds, double windowSeconds)
        {
            MasterReverb unit;
            unit.prepare (rate);
            unit.setDecaySeconds (decaySeconds);
            unit.setMix (1.0f);
            unit.reset();

            const int burstSamples = static_cast<int> (0.1 * rate);
            const int samples = static_cast<int> (rate * windowSeconds);
            std::vector<float> response (static_cast<size_t> (samples), 0.0f);

            for (int i = 0; i < samples; ++i)
            {
                float left = i < burstSamples
                             ? static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate))
                             : 0.0f;
                float right = left;

                unit.processSample (left, right);
                response[static_cast<size_t> (i)] = left;
            }

            const int blockSize = static_cast<int> (0.01 * rate);
            std::vector<double> energy;

            for (int start = 0; start + blockSize <= samples; start += blockSize)
            {
                double sum = 0.0;

                for (int i = start; i < start + blockSize; ++i)
                    sum += static_cast<double> (response[static_cast<size_t> (i)])
                           * response[static_cast<size_t> (i)];

                energy.push_back (10.0 * std::log10 (sum / blockSize + 1.0e-30));
            }

            // The decay starts where the burst ends.
            const size_t burstBlocks = static_cast<size_t> (burstSamples / blockSize);

            if (burstBlocks + 1 >= energy.size())
                return -1.0;

            const auto peakBlock = std::max_element (energy.begin() + static_cast<long> (burstBlocks),
                                                     energy.end());
            const double peak = *peakBlock;
            const double target = peak - 60.0;
            const size_t peakIndex = static_cast<size_t> (std::distance (energy.begin(), peakBlock));

            for (size_t i = peakIndex + 1; i < energy.size(); ++i)
            {
                if (energy[i] <= target)
                {
                    const double previous = energy[i - 1];
                    const double span = previous - energy[i];
                    const double fraction = span > 0.0 ? (previous - target) / span : 1.0;
                    const double crossing = (static_cast<double> (i - 1) + fraction) * 0.01;

                    return crossing - static_cast<double> (peakIndex) * 0.01;
                }
            }

            return -1.0;
        };

        const double measuredShort = measureRt60 (0.8f, 8.0);
        const double measuredMedium = measureRt60 (2.0f, 12.0);
        const double measuredLong = measureRt60 (6.0f, 20.0);

        // Within 25% of the knob, which is as close as a comb room gets without
        // tuning its own lengths per setting.
        auto within = [] (double measured, double asked)
        {
            return measured > 0.0 && std::abs (measured - asked) <= asked * 0.25;
        };

        const bool decayMatchesKnob = within (measuredShort, 0.8) && within (measuredMedium, 2.0)
                                      && within (measuredLong, 6.0);

        // Dry at zero mix, sample for sample.
        MasterReverb dry;
        dry.prepare (rate);
        dry.setDecaySeconds (2.0f);
        dry.setMix (0.0f);
        dry.reset();

        float worstDryDifference = 0.0f;
        for (int i = 0; i < 9600; ++i)
        {
            const auto value = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
            float left = value;
            float right = value;

            dry.processSample (left, right);
            worstDryDifference = juce::jmax (worstDryDifference, std::abs (left - value));
        }

        const bool dryAtZeroMix = worstDryDifference < 1.0e-7f;

        // Full-scale input at the longest decay: bounded, finite, and it dies.
        MasterReverb loud;
        loud.prepare (rate);
        loud.setDecaySeconds (MasterReverb::maxDecaySeconds);
        loud.setMix (1.0f);
        loud.reset();

        float peak = 0.0f;
        bool finite = true;
        const int feedSamples = static_cast<int> (rate) * 2;
        const int tailSamples = static_cast<int> (rate) * 12;
        float tailPeak = 0.0f;

        for (int i = 0; i < feedSamples + tailSamples; ++i)
        {
            const auto value = i < feedSamples
                               ? static_cast<float> (0.9 * std::sin (juce::MathConstants<double>::twoPi * 220.0 * i / rate))
                               : 0.0f;

            float left = value;
            float right = value;

            loud.processSample (left, right);

            if (! std::isfinite (left) || ! std::isfinite (right))
                finite = false;

            peak = juce::jmax (peak, std::abs (left), std::abs (right));

            if (i >= feedSamples + static_cast<int> (rate) * 11)
                tailPeak = juce::jmax (tailPeak, std::abs (left));
        }

        const bool boundedAndDies = finite && peak < 2.0f && tailPeak < 1.0e-3f;

        // A mix change does not click.
        MasterReverb stepping;
        stepping.prepare (rate);
        stepping.setDecaySeconds (1.5f);
        stepping.setMix (0.0f);
        stepping.reset();

        float maxStep = 0.0f;
        float previous = 0.0f;
        bool firstSample = true;
        float steppingPeak = 0.0f;

        for (int i = 0; i < static_cast<int> (rate) * 3; ++i)
        {
            if (i == static_cast<int> (rate))
                stepping.setMix (0.6f);

            const auto value = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
            float left = value;
            float right = value;

            stepping.processSample (left, right);

            if (! firstSample)
                maxStep = juce::jmax (maxStep, std::abs (left - previous));

            steppingPeak = juce::jmax (steppingPeak, std::abs (left));
            previous = left;
            firstSample = false;
        }

        const bool noClick = maxStep < 0.2f && steppingPeak > 0.1f;

        // Cost per sample.
        MasterReverb timing;
        timing.prepare (rate);
        timing.setDecaySeconds (2.0f);
        timing.setMix (0.4f);
        timing.reset();

        const auto startTicks = juce::Time::getHighResolutionTicks();
        const int timedSamples = static_cast<int> (rate) * 2;

        for (int i = 0; i < timedSamples; ++i)
        {
            const auto value = static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / rate));
            float left = value;
            float right = value;

            timing.processSample (left, right);
        }

        const auto elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks);
        const double nsPerSample = elapsed * 1.0e9 / timedSamples;

        const bool passed = decayMatchesKnob && dryAtZeroMix && boundedAndDies && noClick;

        std::printf ("{\"reverb\": {\"rt60At0p8\": %.2f, \"rt60At2p0\": %.2f, \"rt60At6p0\": %.2f, "
                     "\"peakAtMaxDecay\": %.4f, \"tailPeak\": %.6f, \"maxStep\": %.4f, "
                     "\"steppingPeak\": %.4f, \"worstDryDifference\": %.8f, \"nsPerSample\": %.1f, "
                     "\"decayMatchesKnob\": %s, \"dryAtZeroMix\": %s, \"boundedAndDies\": %s, "
                     "\"noClick\": %s, \"passed\": %s}}\n",
                     measuredShort, measuredMedium, measuredLong, peak, tailPeak, maxStep, steppingPeak,
                     worstDryDifference, nsPerSample,
                     decayMatchesKnob ? "true" : "false", dryAtZeroMix ? "true" : "false",
                     boundedAndDies ? "true" : "false", noClick ? "true" : "false",
                     passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // The beat-synced echo: the delay time has to land on the beat grid the deck is
    // playing, the tail has to decay even at the ceiling, and a division change has
    // to glide rather than click.
    if (options.echo)
    {
        constexpr double rate = 48000.0;

        auto peakBetween = [] (const std::vector<float>& samples, int from, int to)
        {
            float peak = 0.0f;

            for (int i = juce::jmax (0, from); i < juce::jmin (static_cast<int> (samples.size()), to); ++i)
                peak = juce::jmax (peak, std::abs (samples[static_cast<size_t> (i)]));

            return peak;
        };

        // A 5 ms 1 kHz burst, not a single sample: the damping filter in the feedback
        // path smears an impulse over its own step response, so an impulse measures
        // the filter and not the feedback.
        auto renderBurst = [] (DeckEcho& echo, int samples, double rateToUse)
        {
            std::vector<float> out (static_cast<size_t> (samples), 0.0f);
            const int burstSamples = static_cast<int> (0.005 * rateToUse);

            for (int i = 0; i < samples; ++i)
            {
                float left = i < burstSamples
                             ? static_cast<float> (0.9 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rateToUse))
                             : 0.0f;
                float right = left;

                echo.processSample (left, right);
                out[static_cast<size_t> (i)] = left;
            }

            return out;
        };

        // 1. The delay time is the beat division at the deck's tempo.
        DeckEcho timed;
        timed.prepare (rate);
        timed.setTempo (124.0);
        timed.setDivision (1);            // 1/8 = half a beat
        timed.setMix (1.0f);
        timed.setFeedback (0.3f);
        timed.reset();

        const double expectedSeconds = 0.5 * 60.0 / 124.0;
        const bool delayMatchesTempo = std::abs (timed.getDelaySeconds() - expectedSeconds) < 1.0e-9;

        timed.setTempo (60.0);
        const bool delayFollowsTempo = std::abs (timed.getDelaySeconds() - 0.5) < 1.0e-9;

        // 2. The first repeat lands exactly one delay later.
        DeckEcho echoed;
        echoed.prepare (rate);
        echoed.setTempo (120.0);
        echoed.setDivision (1);           // half a beat at 120 = 0.25 s = 12000 samples
        echoed.setMix (1.0f);
        echoed.setFeedback (0.5f);
        echoed.reset();

        const int expectedSamples = 12000;
        auto impulseOut = renderBurst (echoed, expectedSamples * 4, rate);

        // The repeat's onset, not its peak: the burst has its own shape.
        int firstPeakIndex = -1;
        for (int i = 100; i < expectedSamples * 2; ++i)
        {
            if (std::abs (impulseOut[static_cast<size_t> (i)]) > 0.05f)
            {
                firstPeakIndex = i;
                break;
            }
        }

        const bool echoOnTime = std::abs (firstPeakIndex - expectedSamples) <= 2;
        const float firstPeak = peakBetween (impulseOut, expectedSamples, expectedSamples + 400);
        const float secondPeak = peakBetween (impulseOut, expectedSamples * 2, expectedSamples * 2 + 400);
        const double decayRatio = firstPeak > 0.0f ? secondPeak / firstPeak : 0.0;
        const bool decaysEachRepeat = decayRatio > 0.35 && decayRatio < 0.65;

        // 3. Mix at zero is dry, sample for sample.
        DeckEcho dry;
        dry.prepare (rate);
        dry.setTempo (120.0);
        dry.setDivision (1);
        dry.setMix (0.0f);
        dry.reset();

        float worstDryDifference = 0.0f;
        for (int i = 0; i < 4800; ++i)
        {
            const auto value = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
            float left = value;
            float right = value;

            dry.processSample (left, right);
            worstDryDifference = juce::jmax (worstDryDifference, std::abs (left - value));
        }

        const bool dryAtZeroMix = worstDryDifference < 1.0e-7f;

        // 4. At the feedback ceiling the tail still dies, and how long that takes is
        //    a measured number rather than a hope.
        auto measureTail = [rate] (float feedback, double secondsOfTail)
        {
            DeckEcho unit;
            unit.prepare (rate);
            unit.setTempo (120.0);
            unit.setDivision (1);
            unit.setMix (1.0f);
            unit.setFeedback (feedback);
            unit.reset();

            const int feedSamples = static_cast<int> (rate) * 2;
            const int tailSamples = static_cast<int> (rate * secondsOfTail);
            float peak = 0.0f;
            int lastLoudSample = feedSamples;

            for (int i = 0; i < feedSamples + tailSamples; ++i)
            {
                const auto value = i < feedSamples
                                   ? static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate))
                                   : 0.0f;

                float left = value;
                float right = value;

                unit.processSample (left, right);

                if (! std::isfinite (left) || ! std::isfinite (right))
                    return std::pair<float, double> (-1.0f, -1.0);

                peak = juce::jmax (peak, std::abs (left), std::abs (right));

                if (i >= feedSamples && std::abs (left) > 1.0e-3f)
                    lastLoudSample = i;
            }

            return std::pair<float, double> (peak, static_cast<double> (lastLoudSample - feedSamples) / rate);
        };

        const auto ceilingResult = measureTail (DeckEcho::maxFeedback, 14.0);
        const auto defaultResult = measureTail (0.45f, 6.0);
        const float ceilingPeak = ceilingResult.first;
        const double ceilingTailSeconds = ceilingResult.second;
        const double defaultTailSeconds = defaultResult.second;
        const bool ceilingDecays = ceilingPeak > 0.0f && ceilingPeak < 4.0f
                                   && ceilingTailSeconds > 0.0 && ceilingTailSeconds < 14.0;

        // 5. Changing division glides: no step bigger than the sine's own.
        DeckEcho stepping;
        stepping.prepare (rate);
        stepping.setTempo (120.0);
        stepping.setDivision (1);         // 0.25 s, so the echo is audible from the start
        stepping.setMix (1.0f);
        stepping.setFeedback (0.2f);
        stepping.reset();

        float maxStep = 0.0f;
        float steppingPeak = 0.0f;
        float previous = 0.0f;
        bool firstSample = true;

        for (int i = 0; i < static_cast<int> (rate) * 4; ++i)
        {
            if (i == static_cast<int> (rate) * 2)
                stepping.setDivision (0);

            const auto value = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
            float left = value;
            float right = value;

            stepping.processSample (left, right);

            if (! firstSample)
                maxStep = juce::jmax (maxStep, std::abs (left - previous));

            steppingPeak = juce::jmax (steppingPeak, std::abs (left));
            previous = left;
            firstSample = false;
        }

        // Not silent, or the step test proves nothing.
        const bool noClick = maxStep < 0.2f && steppingPeak > 0.1f;

        // 6. Cost per sample.
        DeckEcho timing;
        timing.prepare (rate);
        timing.setTempo (124.0);
        timing.setDivision (1);
        timing.setMix (0.5f);
        timing.reset();

        const auto startTicks = juce::Time::getHighResolutionTicks();
        const int timedSamples = static_cast<int> (rate) * 2;

        for (int i = 0; i < timedSamples; ++i)
        {
            const auto value = static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / rate));
            float left = value;
            float right = value;

            timing.processSample (left, right);
        }

        const auto elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks);
        const double nsPerSample = elapsed * 1.0e9 / timedSamples;

        // The feedback knob's floor: at zero there is exactly one repeat, and the
        // second is silent. The ceiling is proven above by measureTail.
        DeckEcho single;
        single.prepare (rate);
        single.setTempo (120.0);
        single.setDivision (1);
        single.setMix (1.0f);
        single.setFeedback (0.0f);
        single.reset();

        auto singleOut = renderBurst (single, expectedSamples * 3, rate);
        const float oneRepeat = peakBetween (singleOut, expectedSamples, expectedSamples + 400);
        const float noSecondRepeat = peakBetween (singleOut, expectedSamples * 2, expectedSamples * 2 + 400);
        const bool feedbackFloor = oneRepeat > 0.1f && noSecondRepeat < 1.0e-6f;

        const bool passed = delayMatchesTempo && delayFollowsTempo && echoOnTime && decaysEachRepeat
                            && dryAtZeroMix && ceilingDecays && noClick && feedbackFloor;

        std::printf ("{\"echo\": {\"delayMsAt124Eighth\": %.2f, \"delayMsAt60Eighth\": %.2f, "
                     "\"firstEchoSample\": %d, \"expectedSample\": %d, \"decayRatio\": %.3f, "
                     "\"ceilingPeak\": %.4f, \"ceilingTailSeconds\": %.2f, \"defaultTailSeconds\": %.2f, "
                     "\"maxStep\": %.4f, \"steppingPeak\": %.4f, "
                     "\"worstDryDifference\": %.8f, \"nsPerSample\": %.1f, "
                     "\"delayMatchesTempo\": %s, \"delayFollowsTempo\": %s, \"echoOnTime\": %s, "
                     "\"decaysEachRepeat\": %s, \"dryAtZeroMix\": %s, \"ceilingDecays\": %s, "
                     "\"noClick\": %s, \"feedbackFloor\": %s, \"passed\": %s}}\n",
                     (0.5 * 60.0 / 124.0) * 1000.0, 500.0, firstPeakIndex, expectedSamples, decayRatio,
                     ceilingPeak, ceilingTailSeconds, defaultTailSeconds, maxStep, steppingPeak,
                     worstDryDifference, nsPerSample,
                     delayMatchesTempo ? "true" : "false", delayFollowsTempo ? "true" : "false",
                     echoOnTime ? "true" : "false", decaysEachRepeat ? "true" : "false",
                     dryAtZeroMix ? "true" : "false", ceilingDecays ? "true" : "false",
                     noClick ? "true" : "false", feedbackFloor ? "true" : "false", passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // The performance filter: one bipolar control per deck. The numbers are the
    // response at named frequencies, the bypass error at the centre, what a hard
    // knob step does to the waveform, and the cost per sample.
    if (options.filter)
    {
        constexpr double rate = 48000.0;

        auto measureGainDb = [] (DeckFilter& filter, double hz, double seconds)
        {
            const int total = static_cast<int> (seconds * rate);
            const int settle = total / 2;

            double inputSquares = 0.0;
            double outputSquares = 0.0;

            for (int i = 0; i < total; ++i)
            {
                const auto value = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * hz * i / rate));
                float left = value;
                float right = value;

                filter.processSample (left, right);

                if (i >= settle)
                {
                    inputSquares += static_cast<double> (value) * value;
                    outputSquares += static_cast<double> (left) * left;
                }
            }

            const double inputRms = std::sqrt (inputSquares / (total - settle));
            const double outputRms = std::sqrt (outputSquares / (total - settle));

            return outputRms > 0.0 ? 20.0 * std::log10 (outputRms / inputRms) : -120.0;
        };

        DeckFilter bypass;
        bypass.prepare (rate);
        bypass.setAmount (0.0f);
        const double bypassDb = measureGainDb (bypass, 1000.0, 1.0);
        const bool bypassTransparent = std::abs (bypassDb) < 0.05;

        DeckFilter lowPass;
        lowPass.prepare (rate);
        lowPass.setAmount (-0.5f);
        const double lowPass8kDb = measureGainDb (lowPass, 8000.0, 1.0);
        const double lowPass200Db = measureGainDb (lowPass, 200.0, 1.0);
        const bool lowPassCutsHighs = lowPass8kDb < -10.0 && std::abs (lowPass200Db) < 2.0;

        DeckFilter highPass;
        highPass.prepare (rate);
        highPass.setAmount (0.5f);
        const double highPass200Db = measureGainDb (highPass, 200.0, 1.0);
        const double highPass8kDb = measureGainDb (highPass, 8000.0, 1.0);
        const bool highPassCutsLows = highPass200Db < -10.0 && std::abs (highPass8kDb) < 2.0;

        // Full travel at full scale: no blow-up, no NaN.
        float extremePeak = 0.0f;
        bool extremeFinite = true;

        for (float amount : { -1.0f, 1.0f })
        {
            DeckFilter extreme;
            extreme.prepare (rate);
            extreme.setAmount (amount);

            for (int i = 0; i < static_cast<int> (rate); ++i)
            {
                const auto value = static_cast<float> (0.9 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
                float left = value;
                float right = value;

                extreme.processSample (left, right);

                if (! std::isfinite (left) || ! std::isfinite (right))
                    extremeFinite = false;

                extremePeak = juce::jmax (extremePeak, std::abs (left), std::abs (right));
            }
        }

        const bool extremesStable = extremeFinite && extremePeak < 1.2f;

        // A hard knob step must not produce a click: the largest sample-to-sample
        // jump stays in the range a 1 kHz sine of that amplitude produces.
        DeckFilter stepping;
        stepping.prepare (rate);
        stepping.setAmount (0.0f);

        float maxStep = 0.0f;
        float previous = 0.0f;
        bool firstSample = true;

        for (int i = 0; i < static_cast<int> (rate); ++i)
        {
            if (i == static_cast<int> (rate / 4))
                stepping.setAmount (0.8f);

            const auto value = static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
            float left = value;
            float right = value;

            stepping.processSample (left, right);

            if (! firstSample)
                maxStep = juce::jmax (maxStep, std::abs (left - previous));

            previous = left;
            firstSample = false;
        }

        const bool noClick = maxStep < 0.2f;

        // Cost: a sweep is the expensive case, a held corner the normal one.
        DeckFilter timing;
        timing.prepare (rate);
        timing.setAmount (-0.4f);

        const auto startTicks = juce::Time::getHighResolutionTicks();
        const int timedSamples = static_cast<int> (rate) * 2;

        for (int i = 0; i < timedSamples; ++i)
        {
            const auto value = static_cast<float> (std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / rate));
            float left = value;
            float right = value;

            timing.processSample (left, right);
        }

        const auto elapsed = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - startTicks);
        const double nsPerSample = elapsed * 1.0e9 / timedSamples;

        const bool passed = bypassTransparent && lowPassCutsHighs && highPassCutsLows && extremesStable
                            && noClick;

        std::printf ("{\"filter\": {\"bypassDb\": %.4f, \"lowPass8kDb\": %.2f, \"lowPass200Db\": %.2f, "
                     "\"highPass200Db\": %.2f, \"highPass8kDb\": %.2f, \"extremePeak\": %.4f, "
                     "\"maxStep\": %.4f, \"nsPerSample\": %.1f, "
                     "\"bypassTransparent\": %s, \"lowPassCutsHighs\": %s, \"highPassCutsLows\": %s, "
                     "\"extremesStable\": %s, \"noClick\": %s, \"passed\": %s}}\n",
                     bypassDb, lowPass8kDb, lowPass200Db, highPass200Db, highPass8kDb, extremePeak,
                     maxStep, nsPerSample,
                     bypassTransparent ? "true" : "false", lowPassCutsHighs ? "true" : "false",
                     highPassCutsLows ? "true" : "false", extremesStable ? "true" : "false",
                     noClick ? "true" : "false", passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // Limiter: the ceiling is a measurement, not a hope. A loud mix is pushed
    // through and the output peak, the gain reduction and the samples the clamp
    // had to catch are all reported.
    if (options.limiter)
    {
        constexpr double rate = 48000.0;
        constexpr int block = 256;

        auto makeSine = [] (double amplitude, double seconds, double hz)
        {
            const int samples = static_cast<int> (seconds * rate);
            juce::AudioBuffer<float> buffer (2, samples);

            for (int i = 0; i < samples; ++i)
            {
                const auto value = static_cast<float> (amplitude * std::sin (juce::MathConstants<double>::twoPi * hz * i / rate));
                buffer.setSample (0, i, value);
                buffer.setSample (1, i, value);
            }

            return buffer;
        };

        const float ceiling = juce::Decibels::decibelsToGain (MasterLimiter::ceilingDb);

        // 1. A mix that is 6 dB over full scale.
        auto loud = makeSine (2.0, 2.0, 100.0);
        const float loudPeakIn = loud.getMagnitude (0, loud.getNumSamples());

        MasterLimiter limiter;
        limiter.prepare (rate);
        limiter.resetPeakReduction();
        limiter.resetClampedSamples();

        juce::AudioBuffer<float> loudCopy (loud);
        limiter.process (loudCopy, loudCopy.getNumSamples());

        const float loudPeakOut = loudCopy.getMagnitude (0, loudCopy.getNumSamples());
        const float loudReduction = limiter.getPeakReductionDb();
        const int loudClamped = limiter.getClampedSamples();

        const bool ceilingHeld = loudPeakOut <= ceiling + 1.0e-4f;
        const bool reductionApplied = loudReduction < -1.0f;

        // 2. Quiet material passes untouched, which is also the latency check:
        //    a limiter with look-ahead would shift the signal.
        auto quiet = makeSine (0.25, 1.0, 440.0);
        juce::AudioBuffer<float> quietCopy (quiet);

        MasterLimiter quietLimiter;
        quietLimiter.prepare (rate);
        quietLimiter.process (quietCopy, quietCopy.getNumSamples());

        // With look-ahead the output is the input, delayed by exactly the
        // look-ahead: that delay is the latency and it is reported.
        const int latency = quietLimiter.getLookaheadSamples();
        double maxDifference = 0.0;
        for (int i = latency; i < quiet.getNumSamples(); ++i)
            maxDifference = juce::jmax (maxDifference,
                                        static_cast<double> (std::abs (quietCopy.getSample (0, i) - quiet.getSample (0, i - latency))));

        const bool quietUntouched = maxDifference < 1.0e-6;
        const bool noReductionWhenQuiet = quietLimiter.getPeakReductionDb() > -0.1f;

        // 3. Release: after a burst the gain comes back, so the next quiet passage
        //    is not pulled down.
        auto burst = makeSine (2.0, 0.5, 100.0);
        auto after = makeSine (0.25, 1.0, 100.0);

        MasterLimiter releaseLimiter;
        releaseLimiter.prepare (rate);
        releaseLimiter.process (burst, burst.getNumSamples());
        releaseLimiter.process (after, after.getNumSamples());

        const int tailStart = after.getNumSamples() - static_cast<int> (0.1 * rate);
        float tailPeak = 0.0f;

        for (int i = tailStart; i < after.getNumSamples(); ++i)
            tailPeak = juce::jmax (tailPeak, std::abs (after.getSample (0, i)));

        const bool released = std::abs (tailPeak - 0.25f) < 0.02f;

        // 4. The engine path: both decks lifted 12 dB must still come out under
        //    the ceiling.
        MixEngine engineToUse;
        engineToUse.prepare (engineRate, block);
        engineToUse.setLimiterEnabled (true);

        auto material = makeSyntheticTrack (124.0, 9, true, 8.0, 48000.0);

        for (int index = 0; index < 2; ++index)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (material);
            loaded->info.bpm = 124.0;
            loaded->info.sampleRate = 48000.0;
            loaded->info.durationSeconds = 8.0;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            engineToUse.deck (index).setTrack (loaded);
            engineToUse.deck (index).setPlaying (true);
            engineToUse.deck (index).setTrimDb (12.0f);
        }

        engineToUse.setCrossfader (0.5f);

        juce::AudioBuffer<float> master (2, block);
        juce::AudioBuffer<float> cue (2, block);
        float enginePeak = 0.0f;

        for (int i = 0; i < static_cast<int> (1.0 * engineRate / block); ++i)
        {
            engineToUse.render (master, cue, block);
            enginePeak = juce::jmax (enginePeak, master.getMagnitude (0, block));
        }

        const bool engineUnderCeiling = enginePeak <= ceiling + 1.0e-4f;

        // The clamp is only there to catch what the attack missed, so what it had
        // to catch is a number, not a hope.
        const bool clampIsCosmetic = limiter.getMaxOvershootDb() < 0.5f;

        const bool passed = ceilingHeld && reductionApplied && quietUntouched && noReductionWhenQuiet
                            && released && engineUnderCeiling && clampIsCosmetic;

        std::printf ("{\"limiter\": {\"ceilingDbfs\": %.2f, \"lookaheadSamples\": %d, \"latencyMs\": %.2f, "
                     "\"loudPeakIn\": %.4f, \"loudPeakOut\": %.4f, \"loudReductionDb\": %.2f, "
                     "\"clampedSamples\": %d, \"maxOvershootDb\": %.3f, \"quietMaxDifference\": %.8f, "
                     "\"releaseTailPeak\": %.4f, \"enginePeak\": %.4f, "
                     "\"ceilingHeld\": %s, \"reductionApplied\": %s, \"quietUntouched\": %s, "
                     "\"noReductionWhenQuiet\": %s, \"released\": %s, \"engineUnderCeiling\": %s, "
                     "\"clampIsCosmetic\": %s, \"passed\": %s}}\n",
                     static_cast<double> (MasterLimiter::ceilingDb), latency,
                     static_cast<double> (latency) * 1000.0 / rate,
                     static_cast<double> (loudPeakIn), static_cast<double> (loudPeakOut),
                     static_cast<double> (loudReduction), loudClamped,
                     static_cast<double> (limiter.getMaxOvershootDb()),
                     maxDifference, static_cast<double> (tailPeak), static_cast<double> (enginePeak),
                     ceilingHeld ? "true" : "false", reductionApplied ? "true" : "false",
                     quietUntouched ? "true" : "false", noReductionWhenQuiet ? "true" : "false",
                     released ? "true" : "false", engineUnderCeiling ? "true" : "false",
                     clampIsCosmetic ? "true" : "false", passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // Cueing and trim: the headphone bus must carry the cued deck and nothing
    // else, the master must ignore it, and the trim must move a deck's level.
    if (options.cue)
    {
        auto materialA = makeSyntheticTrack (124.0, 9, true, 12.0, 48000.0);
        auto materialB = makeSyntheticTrack (128.0, 0, false, 12.0, 48000.0);

        auto loadInto = [] (MixEngine& engineToUse, int index, juce::AudioBuffer<float>& material, double bpm)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (material);
            loaded->info.bpm = bpm;
            loaded->info.sampleRate = 48000.0;
            loaded->info.durationSeconds = 12.0;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            engineToUse.deck (index).setTrack (loaded);
            engineToUse.deck (index).setPlaying (true);
        };

        struct Measure
        {
            double masterPeak = 0.0;
            double cuePeak = 0.0;
            double deckPeak = 0.0;
        };

        auto measure = [&] (bool deckAPlaying, bool deckBPlaying, float crossfader,
                            bool cueA, bool cueB, float trimDbA) -> Measure
        {
            MixEngine engineToUse;
            engineToUse.prepare (engineRate, blockSize);

            if (deckAPlaying)
                loadInto (engineToUse, 0, materialA, 124.0);

            if (deckBPlaying)
                loadInto (engineToUse, 1, materialB, 128.0);

            engineToUse.deck (0).setTrimDb (trimDbA);
            engineToUse.setCrossfader (crossfader);
            engineToUse.setDeckCue (0, cueA);
            engineToUse.setDeckCue (1, cueB);

            juce::AudioBuffer<float> master (2, blockSize);
            juce::AudioBuffer<float> cue (2, blockSize);

            Measure result;

            for (int i = 0; i < static_cast<int> (1.0 * engineRate / blockSize); ++i)
            {
                engineToUse.render (master, cue, blockSize);
                result.masterPeak = juce::jmax (result.masterPeak, static_cast<double> (master.getMagnitude (0, blockSize)));
                result.cuePeak = juce::jmax (result.cuePeak, static_cast<double> (cue.getMagnitude (0, blockSize)));
                result.deckPeak = juce::jmax (result.deckPeak, static_cast<double> (engineToUse.deck (0).getPeakLevel()));
            }

            return result;
        };

        const auto soloA = measure (true, false, 0.0f, false, false, 0.0f);
        const auto soloB = measure (false, true, 1.0f, false, false, 0.0f);
        const auto cueOnlyA = measure (true, false, 0.0f, true, false, 0.0f);

        // Both decks running, crossfader on B, only A cued: the room hears B and
        // the headphones hear A.
        const auto both = measure (true, true, 1.0f, true, false, 0.0f);

        const auto trimmed = measure (true, false, 0.0f, false, false, -6.0f);

        auto closeEnough = [] (double a, double b, double tolerance)
        {
            return std::abs (a - b) <= tolerance * juce::jmax (a, b, 1.0e-6);
        };

        const bool cueCarriesCuedDeck = cueOnlyA.cuePeak > 0.01 && closeEnough (cueOnlyA.cuePeak, soloA.masterPeak, 0.05);
        const bool cueSilentWhenNotCued = soloA.cuePeak < 1.0e-6 && soloB.cuePeak < 1.0e-6;
        const bool masterIgnoresCue = closeEnough (both.masterPeak, soloB.masterPeak, 0.05);
        const bool cueIsolated = closeEnough (both.cuePeak, cueOnlyA.cuePeak, 0.05);

        const double trimDb = juce::Decibels::gainToDecibels (trimmed.masterPeak / juce::jmax (1.0e-9, soloA.masterPeak));
        const bool trimWorks = std::abs (trimDb + 6.0) < 0.5;

        const bool meterMoves = soloA.deckPeak > 0.01 && both.deckPeak > 0.01;

        // The split headphone pair: master on the left, the cue mix on the right.
        juce::AudioBuffer<float> masterProbe (2, 64);
        juce::AudioBuffer<float> cueProbe (2, 64);
        juce::AudioBuffer<float> phones (2, 64);
        masterProbe.clear();
        cueProbe.clear();

        for (int i = 0; i < 64; ++i)
        {
            masterProbe.setSample (0, i, 0.5f);
            masterProbe.setSample (1, i, 0.5f);
            cueProbe.setSample (0, i, 0.2f);
            cueProbe.setSample (1, i, 0.2f);
        }

        MixEngine::routePhones (masterProbe, cueProbe, phones, 0.0f, 1.0f, true, true, 64);
        const bool splitLeft = std::abs (phones.getSample (0, 10) - 0.5f) < 1.0e-6;
        const bool splitRight = std::abs (phones.getSample (1, 10) - 0.2f) < 1.0e-6;

        MixEngine::routePhones (masterProbe, cueProbe, phones, 1.0f, 1.0f, true, true, 64);
        const bool cueMixMovesToMaster = std::abs (phones.getSample (1, 10) - 0.5f) < 1.0e-6;

        MixEngine::routePhones (masterProbe, cueProbe, phones, 0.0f, 0.5f, false, true, 64);
        const bool phonesGainApplies = std::abs (phones.getSample (0, 10) - 0.1f) < 1.0e-6
                                       && std::abs (phones.getSample (1, 10) - 0.1f) < 1.0e-6;

        // The first-launch case: split on, nothing cued. Both channels must carry
        // the master, or opening the app gives a left-only room.
        MixEngine::routePhones (masterProbe, cueProbe, phones, 0.0f, 1.0f, true, false, 64);
        const bool splitIdleBothChannels = std::abs (phones.getSample (0, 10) - 0.5f) < 1.0e-6
                                           && std::abs (phones.getSample (1, 10) - 0.5f) < 1.0e-6;

        // The effects in the headphones: the cued signal gets them, the master does
        // not change by one sample.
        auto measureCueEffects = [&] (bool enabled) -> Measure
        {
            MixEngine engineToUse;
            engineToUse.prepare (engineRate, blockSize);
            loadInto (engineToUse, 0, materialA, 124.0);
            engineToUse.setCrossfader (0.0f);
            engineToUse.setDeckCue (0, true);
            engineToUse.setEchoMix (0.6f);
            engineToUse.setEchoDivision (1);
            engineToUse.setReverbMix (0.5f);
            engineToUse.setCueEffectsEnabled (enabled);

            juce::AudioBuffer<float> master (2, blockSize);
            juce::AudioBuffer<float> cue (2, blockSize);

            Measure result;

            // Half a second of the deck, so the effects have something to work on.
            for (int i = 0; i < static_cast<int> (0.5 * engineRate / blockSize); ++i)
            {
                engineToUse.render (master, cue, blockSize);
                result.masterPeak = juce::jmax (result.masterPeak, static_cast<double> (master.getMagnitude (0, blockSize)));
                result.cuePeak = juce::jmax (result.cuePeak, static_cast<double> (cue.getMagnitude (0, blockSize)));
            }

            // Then the deck stops and the tail is measured: that is the thing he has
            // to be able to hear before the room does.
            engineToUse.deck (0).setPlaying (false);

            double tailSquares = 0.0;
            const int tailSamples = static_cast<int> (1.0 * engineRate / blockSize);

            for (int i = 0; i < tailSamples; ++i)
            {
                engineToUse.render (master, cue, blockSize);

                for (int channel = 0; channel < cue.getNumChannels(); ++channel)
                    for (int sample = 0; sample < blockSize; ++sample)
                        tailSquares += static_cast<double> (cue.getSample (channel, sample))
                                       * cue.getSample (channel, sample);
            }

            result.deckPeak = std::sqrt (tailSquares / (tailSamples * blockSize * cue.getNumChannels()));
            return result;
        };

        const auto cueFxOff = measureCueEffects (false);
        const auto cueFxOn = measureCueEffects (true);

        const bool cueFxTailInHeadphones = cueFxOff.deckPeak < 1.0e-4 && cueFxOn.deckPeak > 0.01;
        const bool cueFxLeavesMaster = std::abs (cueFxOn.masterPeak - cueFxOff.masterPeak) < 1.0e-9;

        const bool passed = cueCarriesCuedDeck && cueSilentWhenNotCued && masterIgnoresCue && cueIsolated
                            && trimWorks && meterMoves && splitLeft && splitRight && cueMixMovesToMaster
                            && phonesGainApplies && splitIdleBothChannels
                            && cueFxTailInHeadphones && cueFxLeavesMaster;

        std::printf ("{\"cue\": {\"soloAPeak\": %.4f, \"soloBPeak\": %.4f, \"cueOnlyAPeak\": %.4f, "
                     "\"bothMasterPeak\": %.4f, \"bothCuePeak\": %.4f, \"trimDb\": %.2f, "
                     "\"cueCarriesCuedDeck\": %s, \"cueSilentWhenNotCued\": %s, \"masterIgnoresCue\": %s, "
                     "\"cueIsolated\": %s, \"trimWorks\": %s, \"meterMoves\": %s, "
                     "\"splitLeft\": %s, \"splitRight\": %s, \"cueMixMovesToMaster\": %s, "
                     "\"phonesGainApplies\": %s, \"splitIdleBothChannels\": %s, \"cueFxRmsOff\": %.4f, \"cueFxRmsOn\": %.4f, \"cueFxMasterOff\": %.6f, \"cueFxMasterOn\": %.6f, \"cueFxTailInHeadphones\": %s, \"cueFxLeavesMaster\": %s, \"passed\": %s}}\n",
                     soloA.masterPeak, soloB.masterPeak, cueOnlyA.cuePeak, both.masterPeak, both.cuePeak, trimDb,
                     cueCarriesCuedDeck ? "true" : "false", cueSilentWhenNotCued ? "true" : "false",
                     masterIgnoresCue ? "true" : "false", cueIsolated ? "true" : "false",
                     trimWorks ? "true" : "false", meterMoves ? "true" : "false",
                     splitLeft ? "true" : "false", splitRight ? "true" : "false",
                     cueMixMovesToMaster ? "true" : "false", phonesGainApplies ? "true" : "false",
                     splitIdleBothChannels ? "true" : "false",
                     cueFxOff.deckPeak, cueFxOn.deckPeak, cueFxOff.masterPeak, cueFxOn.masterPeak,
                     cueFxTailInHeadphones ? "true" : "false", cueFxLeavesMaster ? "true" : "false",
                     passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // Recording: the same writer chain the app taps the master with, fed a known
    // signal, then read back from the file it produced.
    if (options.record)
    {
        const juce::File file = outDir.getChildFile ("record-test.wav");
        file.deleteFile();

        constexpr double recordRate = 48000.0;
        constexpr int recordBlock = 256;
        constexpr double recordSeconds = 2.0;
        const float amplitude = 0.5f;

        juce::TimeSliceThread thread ("blendy-record-test");
        thread.startThread();

        bool wrote = false;
        int droppedBlocks = 0;

        {
            std::unique_ptr<juce::FileOutputStream> stream (file.createOutputStream());

            if (stream != nullptr)
            {
                juce::WavAudioFormat format;
                auto* writer = format.createWriterFor (stream.get(), recordRate, 2, 24, {}, 0);

                if (writer != nullptr)
                {
                    stream.release();   // the writer owns the stream

                    juce::AudioFormatWriter::ThreadedWriter threaded (writer, thread,
                                                                     static_cast<int> (recordRate * 4.0));

                    juce::AudioBuffer<float> block (2, recordBlock);
                    const int blocks = static_cast<int> (recordSeconds * recordRate / recordBlock);
                    int dropped = 0;

                    for (int b = 0; b < blocks; ++b)
                    {
                        for (int i = 0; i < recordBlock; ++i)
                        {
                            const double t = (b * recordBlock + i) / recordRate;
                            const auto value = static_cast<float> (amplitude * std::sin (juce::MathConstants<double>::twoPi * 440.0 * t));
                            block.setSample (0, i, value);
                            block.setSample (1, i, value);
                        }

                        if (! threaded.write (block.getArrayOfReadPointers(), recordBlock))
                            ++dropped;

                        if ((b % 32) == 0)
                            juce::Thread::sleep (1);
                    }

                    droppedBlocks = dropped;
                    wrote = true;
                }   // the ThreadedWriter flushes and closes on destruction
            }
        }

        thread.stopThread (2000);

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        const bool fileExists = file.existsAsFile() && file.getSize() > 0;
        const bool readable = reader != nullptr;
        const bool twoChannels = readable && reader->numChannels == 2;
        const bool rightRate = readable && std::abs (reader->sampleRate - recordRate) < 1.0;
        const bool rightLength = readable
                                 && std::abs (static_cast<double> (reader->lengthInSamples) / recordRate - recordSeconds) < 0.02;

        double peak = 0.0;

        if (readable)
        {
            const int readSamples = static_cast<int> (juce::jmin (reader->lengthInSamples,
                                                                   static_cast<juce::int64> (48000)));
            juce::AudioBuffer<float> readBack (2, juce::jmax (1, readSamples));
            reader->read (&readBack, 0, readBack.getNumSamples(), 0, true, true);
            peak = readBack.getMagnitude (0, readBack.getNumSamples());
        }

        const bool levelRight = std::abs (peak - amplitude) < 0.01;

        const bool noDrops = droppedBlocks == 0;
        const bool passed = wrote && fileExists && readable && twoChannels && rightRate && rightLength
                            && levelRight && noDrops;

        std::printf ("{\"record\": {\"wrote\": %s, \"fileExists\": %s, \"bytes\": %lld, \"readable\": %s, "
                     "\"channels\": %d, \"sampleRate\": %.0f, \"seconds\": %.3f, \"peak\": %.4f, "
                     "\"twoChannels\": %s, \"rightRate\": %s, \"rightLength\": %s, \"levelRight\": %s, "
                     "\"droppedBlocks\": %d, \"passed\": %s}}\n",
                     wrote ? "true" : "false", fileExists ? "true" : "false",
                     static_cast<long long> (file.getSize()), readable ? "true" : "false",
                     readable ? static_cast<int> (reader->numChannels) : 0,
                     readable ? reader->sampleRate : 0.0,
                     readable ? static_cast<double> (reader->lengthInSamples) / recordRate : 0.0,
                     peak, twoChannels ? "true" : "false", rightRate ? "true" : "false",
                     rightLength ? "true" : "false", levelRight ? "true" : "false",
                     droppedBlocks, passed ? "true" : "false");

        const bool basicPassed = passed;

        // ---- 2. A real transition, recorded through the same writer path -------
        // Two synthetic decks, eight beats of transition at 128 BPM (3.750 s), with a
        // second of each side either end. Every master block that goes to the file is
        // kept as a reference, so the file is compared against what the master was
        // actually doing rather than against a level that merely looks right.
        constexpr double setRate = 48000.0;
        constexpr int setBlock = 256;
        constexpr double setBpm = 128.0;
        constexpr int setBeats = 8;
        const double setTransitionSeconds = setBeats * 60.0 / setBpm;

        auto setTrackA = makeSyntheticTrack (setBpm, 9, false, 14.0, setRate);
        auto setTrackB = makeSyntheticTrack (setBpm, 2, true, 14.0, setRate);

        TrackInfo setInfoA;
        setInfoA.title = "Synthetic A";
        setInfoA.bpm = setBpm;
        setInfoA.bpmConfidence = 1.0;
        setInfoA.durationSeconds = setTrackA.getNumSamples() / setRate;
        setInfoA.sampleRate = setRate;
        setInfoA.numChannels = 2;

        TrackInfo setInfoB = setInfoA;
        setInfoB.title = "Synthetic B";

        auto makeSetTrack = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& info)
        {
            auto loaded = std::make_shared<Deck::LoadedTrack>();
            loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
            loaded->info = info;
            loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
            loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
            return loaded;
        };

        MixEngine setEngine;
        setEngine.prepare (setRate, setBlock);
        setEngine.deck (0).setTrack (makeSetTrack (std::move (setTrackA), setInfoA));
        setEngine.deck (1).setTrack (makeSetTrack (std::move (setTrackB), setInfoB));
        setEngine.setTransitionBeats (setBeats);
        setEngine.setRackMode (0);
        setEngine.setCrossfader (0.0f);
        setEngine.deck (0).setPlaying (true);
        setEngine.deck (1).setPlaying (true);

        const int preroll = static_cast<int> (1.0 * setRate);
        const int setBlocks = static_cast<int> (std::ceil ((1.0 + setTransitionSeconds + 1.0) * setRate
                                                           / static_cast<double> (setBlock)));
        const int setSamples = setBlocks * setBlock;
        const double setSeconds = static_cast<double> (setSamples) / setRate;

        const juce::File setFile = outDir.getChildFile ("record-set.wav");
        setFile.deleteFile();

        juce::TimeSliceThread setThread ("blendy-record-set");
        setThread.startThread();

        juce::AudioBuffer<float> reference (2, setSamples);
        reference.clear();

        bool setWrote = false;
        int setDrops = 0;

        {
            std::unique_ptr<juce::FileOutputStream> stream (setFile.createOutputStream());

            if (stream != nullptr)
            {
                juce::WavAudioFormat setFormat;
                auto* setWriter = setFormat.createWriterFor (stream.get(), setRate, 2, 24, {}, 0);

                if (setWriter != nullptr)
                {
                    stream.release();

                    juce::AudioFormatWriter::ThreadedWriter threaded (setWriter, setThread,
                                                                     static_cast<int> (setRate * 4.0));

                    juce::AudioBuffer<float> setBlockBuffer (2, setBlock);
                    bool armed = false;
    bool structure = false;
                    int written = 0;

                    while (written < setSamples)
                    {
                        const int thisBlock = juce::jmin (setBlock, setSamples - written);

                        if (! armed && written >= preroll)
                        {
                            setEngine.startTransition();
                            armed = true;
                        }

                        setEngine.render (setBlockBuffer, thisBlock);

                        for (int ch = 0; ch < 2; ++ch)
                            reference.copyFrom (ch, written, setBlockBuffer, ch, 0, thisBlock);

                        if (! threaded.write (setBlockBuffer.getArrayOfReadPointers(), thisBlock))
                            ++setDrops;

                        written += thisBlock;
                    }

                    setWrote = true;
                }
            }
        }

        setThread.stopThread (2000);

        juce::AudioFormatManager setFormats;
        setFormats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> setReader (setFormats.createReaderFor (setFile));

        const bool setReadable = setReader != nullptr;
        const bool setTwoChannels = setReadable && setReader->numChannels == 2;
        const bool setRightRate = setReadable && std::abs (setReader->sampleRate - setRate) < 1.0;
        const bool setRightLength = setReadable && setReader->lengthInSamples == setSamples;

        juce::AudioBuffer<float> recorded (2, setSamples);
        recorded.clear();

        if (setReadable)
            setReader->read (&recorded, 0, setSamples, 0, true, true);

        const float setPeak = recorded.getMagnitude (0, setSamples);
        const float setCeiling = juce::Decibels::decibelsToGain (MasterLimiter::ceilingDb);

        int setClipped = 0;
        double maxDifference = 0.0;
        double squares = 0.0;

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto* rec = recorded.getReadPointer (ch);
            const auto* ref = reference.getReadPointer (ch);

            for (int i = 0; i < setSamples; ++i)
            {
                const double value = static_cast<double> (rec[i]);
                squares += value * value;
                maxDifference = juce::jmax (maxDifference, std::abs (value - static_cast<double> (ref[i])));

                if (std::abs (value) >= 0.999)
                    ++setClipped;
            }
        }

        const double setRms = std::sqrt (squares / (2.0 * setSamples));

        // Window by window the file has to match the master's own level, so a file
        // that is half the length, silent, or a different take cannot pass.
        const int windows = 12;
        const int windowSamples = setSamples / windows;
        double worstWindowDb = 0.0;

        for (int w = 0; w < windows; ++w)
        {
            double fileSquares = 0.0;
            double refSquares = 0.0;

            for (int ch = 0; ch < 2; ++ch)
            {
                const auto* rec = recorded.getReadPointer (ch);
                const auto* ref = reference.getReadPointer (ch);

                for (int i = w * windowSamples; i < (w + 1) * windowSamples; ++i)
                {
                    fileSquares += static_cast<double> (rec[i]) * rec[i];
                    refSquares += static_cast<double> (ref[i]) * ref[i];
                }
            }

            const double fileRms = std::sqrt (fileSquares / (2.0 * windowSamples));
            const double refRms = std::sqrt (refSquares / (2.0 * windowSamples));

            if (refRms > 1.0e-6)
                worstWindowDb = juce::jmax (worstWindowDb,
                                            std::abs (20.0 * std::log10 (juce::jmax (1.0e-9, fileRms / refRms))));
        }

        // The transition itself: the first half second is deck A alone, the last half
        // second is deck B alone, and both are audible in the file.
        auto rmsOf = [&recorded] (int from, int count)
        {
            double sum = 0.0;

            for (int ch = 0; ch < 2; ++ch)
            {
                const auto* data = recorded.getReadPointer (ch);

                for (int i = from; i < from + count; ++i)
                    sum += static_cast<double> (data[i]) * data[i];
            }

            return std::sqrt (sum / (2.0 * count));
        };

        const int halfSecond = static_cast<int> (0.5 * setRate);
        const double rmsHead = rmsOf (0, halfSecond);
        const double rmsTail = rmsOf (setSamples - halfSecond, halfSecond);
        const bool bothSidesAudible = rmsHead > 0.01 && rmsTail > 0.01;

        const bool setNotSilent = setRms > 0.01;
        const bool setUnderCeiling = setPeak <= setCeiling + 1.0e-4f;
        const bool setNoClipping = setClipped == 0;
        const bool setMatchesMaster = maxDifference < 1.0e-5;
        const bool setWindowsMatch = worstWindowDb < 0.05;
        const bool setNoDrops = setDrops == 0;

        const bool setPassed = setWrote && setFile.existsAsFile() && setReadable && setTwoChannels
                               && setRightRate && setRightLength && setNotSilent && setUnderCeiling
                               && setNoClipping && setMatchesMaster && setWindowsMatch
                               && bothSidesAudible && setNoDrops;

        std::printf ("{\"recordSet\": {\"wrote\": %s, \"bytes\": %lld, \"sampleRate\": %.0f, "
                     "\"channels\": %d, \"samples\": %lld, \"seconds\": %.3f, \"expectedSeconds\": %.3f, "
                     "\"transitionSeconds\": %.3f, \"peak\": %.4f, \"ceiling\": %.4f, \"rms\": %.4f, "
                     "\"clippedSamples\": %d, \"maxDifferenceFromMaster\": %.9f, \"worstWindowDb\": %.4f, "
                     "\"headRms\": %.4f, \"tailRms\": %.4f, \"droppedBlocks\": %d, "
                     "\"rightRate\": %s, \"rightLength\": %s, \"notSilent\": %s, \"underCeiling\": %s, "
                     "\"noClipping\": %s, \"matchesMaster\": %s, \"windowsMatch\": %s, "
                     "\"bothSidesAudible\": %s, \"passed\": %s}}\n",
                     setWrote ? "true" : "false", static_cast<long long> (setFile.getSize()),
                     setReadable ? setReader->sampleRate : 0.0,
                     setReadable ? static_cast<int> (setReader->numChannels) : 0,
                     setReadable ? static_cast<long long> (setReader->lengthInSamples) : 0LL,
                     setReadable ? static_cast<double> (setReader->lengthInSamples) / setRate : 0.0,
                     setSeconds, setTransitionSeconds, setPeak, setCeiling, setRms, setClipped,
                     maxDifference, worstWindowDb, rmsHead, rmsTail, setDrops,
                     setRightRate ? "true" : "false", setRightLength ? "true" : "false",
                     setNotSilent ? "true" : "false", setUnderCeiling ? "true" : "false",
                     setNoClipping ? "true" : "false", setMatchesMaster ? "true" : "false",
                     setWindowsMatch ? "true" : "false", bothSidesAudible ? "true" : "false",
                     setPassed ? "true" : "false");

        return (basicPassed && setPassed) ? 0 : 1;
    }

    // MIDI: a message goes in, a target comes out. No device, no GUI, so this is
    // the whole learn path minus the hardware.
    if (options.midi)
    {
        MidiMapping mapping;

        auto target = [] (MidiTargetKind kind, int deck, int index = 0)
        {
            MidiTarget t;
            t.kind = kind;
            t.deck = deck;
            t.index = index;
            return t;
        };

        auto cc = [] (int channel, int number, int value = 64)
        {
            return juce::MidiMessage::controllerEvent (channel, number, value);
        };

        auto note = [] (int channel, int number, int velocity = 100)
        {
            return juce::MidiMessage::noteOn (channel, number, (juce::uint8) velocity);
        };

        auto add = [&mapping] (bool isNote, int channel, int number, MidiTarget t, bool invert = false)
        {
            MidiBinding binding;
            binding.isNote = isNote;
            binding.channel = channel;
            binding.number = number;
            binding.target = t;
            binding.invert = invert;
            mapping.bind (binding);
        };

        add (false, 1, 1, target (MidiTargetKind::crossfader, -1));
        add (false, 1, 2, target (MidiTargetKind::fader, 0));
        add (false, 1, 3, target (MidiTargetKind::eqLow, 0));
        add (false, 1, 4, target (MidiTargetKind::eqHigh, 1), true);
        add (true, 1, 36, target (MidiTargetKind::playPause, 0));
        add (true, 1, 38, target (MidiTargetKind::hotCue, 0, 2));
        add (true, 2, 40, target (MidiTargetKind::loopToggle, 1));

        const bool resolvesCc = mapping.targetFor (cc (1, 1)) == target (MidiTargetKind::crossfader, -1);
        const bool resolvesNote = mapping.targetFor (note (1, 38)) == target (MidiTargetKind::hotCue, 0, 2);
        const bool resolvesOtherChannel = mapping.targetFor (note (2, 40)) == target (MidiTargetKind::loopToggle, 1);
        const bool ignoresChannel = ! mapping.targetFor (cc (3, 1)).isValid();
        const bool ignoresNumber = ! mapping.targetFor (cc (1, 60)).isValid();
        const bool ignoresPitchBend = ! mapping.targetFor (juce::MidiMessage::pitchWheel (1, 8000)).isValid();

        // One target never listens to two knobs, and one knob never drives two targets.
        const int before = mapping.getNumBindings();
        add (false, 1, 9, target (MidiTargetKind::fader, 0));
        const bool replacedTarget = mapping.getNumBindings() == before
                                    && ! mapping.targetFor (cc (1, 2)).isValid()
                                    && mapping.targetFor (cc (1, 9)) == target (MidiTargetKind::fader, 0);

        add (false, 1, 9, target (MidiTargetKind::eqMid, 1));
        const bool replacedMessage = mapping.getNumBindings() == before
                                     && mapping.targetFor (cc (1, 9)) == target (MidiTargetKind::eqMid, 1)
                                     && ! mapping.hasTarget (target (MidiTargetKind::fader, 0));

        // Ranges: a controller sweeps the control's whole travel, and inverts.
        const bool rangeLow = std::abs (midiValueToRange (0, -12.0, 12.0, false) + 12.0) < 1.0e-9;
        const bool rangeHigh = std::abs (midiValueToRange (127, -12.0, 12.0, false) - 12.0) < 1.0e-9;
        const bool rangeMid = std::abs (midiValueToRange (64, 0.0, 1.0, false) - 64.0 / 127.0) < 1.0e-9;
        const bool rangeInverted = std::abs (midiValueToRange (0, 0.0, 1.0, true) - 1.0) < 1.0e-9;

        // Saved to disk and read back with every field intact.
        const juce::File file = outDir.getChildFile ("midi-test.json");
        const bool saved = mapping.save (file);

        MidiMapping reloaded;
        const bool loaded = reloaded.load (file);
        const bool sameCount = reloaded.getNumBindings() == mapping.getNumBindings();
        const bool sameTargets = reloaded.targetFor (cc (1, 9)) == target (MidiTargetKind::eqMid, 1)
                                 && reloaded.targetFor (note (2, 40)) == target (MidiTargetKind::loopToggle, 1);
        bool invertKept = false;
        bool namesRead = false;
        for (int i = 0; i < reloaded.getNumBindings(); ++i)
        {
            const auto binding = reloaded.getBinding (i);

            if (binding.target == target (MidiTargetKind::eqHigh, 1))
            {
                invertKept = binding.invert;
                namesRead = binding.target.name() == "DECK B EQ HIGH";
            }
        }

        // The learn list's numbering is what the UI shows and what these assertions
        // pin: a new target goes on the end, so a hot cue never moves.
        const bool listOrder = midiTargetAt (0) == target (MidiTargetKind::playPause, 0)
                               && midiTargetAt (1) == target (MidiTargetKind::cueTrigger, 0)
                               && midiTargetAt (2) == target (MidiTargetKind::playPause, 1)
                               && midiTargetAt (3) == target (MidiTargetKind::cueTrigger, 1)
                               && midiTargetAt (4) == target (MidiTargetKind::crossfader, -1)
                               && midiTargetAt (5) == target (MidiTargetKind::fader, 0)
                               && midiTargetAt (6) == target (MidiTargetKind::fader, 1)
                               && midiTargetAt (7) == target (MidiTargetKind::filter, 0)
                               && midiTargetAt (8) == target (MidiTargetKind::filter, 1);

        const bool hotCueNumbers = midiTargetAt (9) == target (MidiTargetKind::hotCue, 0, 0)
                                   && midiTargetAt (16) == target (MidiTargetKind::hotCue, 0, 7)
                                   && midiTargetAt (17) == target (MidiTargetKind::hotCue, 1, 0)
                                   && midiTargetAt (24) == target (MidiTargetKind::hotCue, 1, 7);

        // Each deck's remaining controls sit right behind that deck's own cues, and
        // the FX block keeps its shape with CUE FX on the end of it.
        const bool deckControls = midiTargetAt (25) == target (MidiTargetKind::trim, 0)
                                  && midiTargetAt (26) == target (MidiTargetKind::eqLow, 0)
                                  && midiTargetAt (27) == target (MidiTargetKind::eqMid, 0)
                                  && midiTargetAt (28) == target (MidiTargetKind::eqHigh, 0)
                                  && midiTargetAt (29) == target (MidiTargetKind::pfl, 0)
                                  && midiTargetAt (30) == target (MidiTargetKind::loopToggle, 0)
                                  && midiTargetAt (31) == target (MidiTargetKind::trim, 1)
                                  && midiTargetAt (36) == target (MidiTargetKind::loopToggle, 1);

        const bool fxTargets = midiTargetAt (37) == target (MidiTargetKind::echoMix, -1)
                               && midiTargetAt (38) == target (MidiTargetKind::echoDivision, -1)
                               && midiTargetAt (39) == target (MidiTargetKind::echoFeedback, -1)
                               && midiTargetAt (40) == target (MidiTargetKind::reverbMix, -1)
                               && midiTargetAt (41) == target (MidiTargetKind::reverbDecay, -1)
                               && midiTargetAt (42) == target (MidiTargetKind::cueFx, -1);

        const bool targetCount = midiLearnTargets().size() == 46;

        bool idsRoundTrip = true;
        for (const auto& entry : midiLearnTargets())
            if (! (MidiTarget::fromId (entry.id()) == entry))
                idsRoundTrip = false;

        const bool passed = resolvesCc && resolvesNote && resolvesOtherChannel && ignoresChannel
                            && ignoresNumber && ignoresPitchBend && replacedTarget && replacedMessage
                            && rangeLow && rangeHigh && rangeMid && rangeInverted
                            && saved && loaded && sameCount && sameTargets && invertKept && namesRead
                            && listOrder && hotCueNumbers && deckControls && fxTargets
                            && targetCount && idsRoundTrip;

        std::printf ("{\"midi\": {\"bindings\": %d, \"resolvesCc\": %s, \"resolvesNote\": %s, "
                     "\"resolvesOtherChannel\": %s, \"ignoresChannel\": %s, \"ignoresNumber\": %s, "
                     "\"ignoresPitchBend\": %s, \"replacedTarget\": %s, \"replacedMessage\": %s, "
                     "\"rangeLow\": %s, \"rangeHigh\": %s, \"rangeMid\": %s, \"rangeInverted\": %s, "
                     "\"saved\": %s, \"loaded\": %s, \"sameCount\": %s, \"sameTargets\": %s, "
                     "\"invertKept\": %s, \"namesRead\": %s, \"listOrder\": %s, \"hotCueNumbers\": %s, "
                     "\"deckControls\": %s, \"fxTargets\": %s, \"targetCount\": %s, \"idsRoundTrip\": %s, "
                     "\"describe\": \"%s\", \"passed\": %s}}\n",
                     mapping.getNumBindings(),
                     resolvesCc ? "true" : "false", resolvesNote ? "true" : "false",
                     resolvesOtherChannel ? "true" : "false", ignoresChannel ? "true" : "false",
                     ignoresNumber ? "true" : "false", ignoresPitchBend ? "true" : "false",
                     replacedTarget ? "true" : "false", replacedMessage ? "true" : "false",
                     rangeLow ? "true" : "false", rangeHigh ? "true" : "false",
                     rangeMid ? "true" : "false", rangeInverted ? "true" : "false",
                     saved ? "true" : "false", loaded ? "true" : "false",
                     sameCount ? "true" : "false", sameTargets ? "true" : "false",
                     invertKept ? "true" : "false", namesRead ? "true" : "false",
                     listOrder ? "true" : "false", hotCueNumbers ? "true" : "false",
                     deckControls ? "true" : "false", fxTargets ? "true" : "false",
                     targetCount ? "true" : "false", idsRoundTrip ? "true" : "false",
                     jsonEscape (reloaded.describe()).toRawUTF8(),
                     passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // Library: a real folder on disk, scanned recursively, analysed, searched,
    // deduplicated, and cached so a restart never re-decodes it.
    if (options.library)
    {
        const juce::File root = outDir.getChildFile ("library-test");
        root.deleteRecursively();
        root.createDirectory();

        const juce::File sub = root.getChildFile ("subfolder");
        sub.createDirectory();

        struct Truth
        {
            const char* name;
            double bpm;
            int root;
            bool minor;
            bool inSubfolder;
        };

        const Truth truths[] =
        {
            { "alpha-124", 124.0, 9, true, false },
            { "bravo-128", 128.0, 0, false, false },
            { "charlie-100", 100.0, 4, false, true },
        };

        for (const auto& truth : truths)
        {
            auto audio = makeSyntheticTrack (truth.bpm, truth.root, truth.minor, 24.0, 48000.0);
            const auto target = truth.inSubfolder ? sub : root;
            writeWav (target.getChildFile (juce::String (truth.name) + ".wav"), audio, 48000.0);
        }

        // Not a track: a folder scan must ignore it.
        root.getChildFile ("notes.txt").replaceWithText ("not a track");

        LibraryModel model;
        const auto files = LibraryModel::findAudioFiles (root);
        const auto queued = model.addFiles (files);

        for (const auto index : queued)
            model.analyseEntry (index);

        bool bpmOk = true, keyOk = true, durationOk = true, overviewOk = true;
        juce::ignoreUnused (truths);
        juce::String worstBpmError;
        double worstBpmErrorValue = 0.0;

        for (int i = 0; i < model.getNumEntries(); ++i)
        {
            const auto entry = model.getEntry (i);
            const auto title = entry.title;

            const Truth* truth = nullptr;
            for (const auto& candidate : truths)
                if (title == juce::String (candidate.name))
                    truth = &candidate;

            if (truth == nullptr)
            {
                keyOk = false;
                continue;
            }

            const double error = std::abs (entry.bpm - truth->bpm);
            if (error > worstBpmErrorValue)
            {
                worstBpmErrorValue = error;
                worstBpmError = title + " " + juce::String (entry.bpm, 2) + " vs " + juce::String (truth->bpm, 1);
            }

            if (error > 1.0)
                bpmOk = false;

            // The library must store exactly what the analyser said about this
            // file: decode it again and compare. Detector accuracy is measured
            // by the main harness on its own material, not here.
            juce::AudioBuffer<float> decoded;
            double decodedRate = 0.0;
            if (! loadAudio (juce::File (entry.path), decoded, decodedRate))
            {
                keyOk = false;
            }
            else
            {
                const auto direct = TrackAnalyzer::analyse (decoded, decodedRate);

                if (! entry.key.isValid()
                    || entry.key.root != direct.key.root
                    || entry.key.isMinor != direct.key.isMinor
                    || std::abs (entry.bpm - direct.bpm) > 0.01)
                    keyOk = false;
            }

            if (std::abs (entry.durationSeconds - 24.0) > 0.1)
                durationOk = false;

            if (static_cast<int> (entry.overviewMax.size()) != LibraryModel::overviewBuckets)
            {
                overviewOk = false;
            }
            else
            {
                float peak = 0.0f;
                for (const auto value : entry.overviewMax)
                    peak = juce::jmax (peak, value);

                if (peak < 0.05f)
                    overviewOk = false;
            }
        }

        const bool filesFound = files.size() == 3;
        const bool allQueued = queued.size() == 3;
        const bool dedupe = model.addFiles (files).isEmpty();

        const bool searchTitle = model.search ("charlie").size() == 1;
        const bool searchFolder = model.search ("subfolder").size() == 1;
        const bool searchEmpty = model.search ("").size() == 3;
        const bool searchMiss = model.search ("no-such-track").isEmpty();

        // Cache: a second model built from the file must know the same facts and
        // must not ask for any file to be analysed again.
        const juce::File cacheFile = outDir.getChildFile ("library-test-cache.json");
        const bool cacheSaved = model.saveCache (cacheFile);

        LibraryModel reloaded;
        const bool cacheLoaded = reloaded.loadCache (cacheFile);
        const bool cacheCount = reloaded.getNumEntries() == 3;
        const bool cacheNoReanalysis = reloaded.addFiles (files).isEmpty();

        juce::String detected;
        for (int i = 0; i < model.getNumEntries(); ++i)
        {
            const auto entry = model.getEntry (i);
            detected << entry.title << "=" << entry.keyDetailText() << "; ";
        }

        bool cacheFacts = cacheLoaded && cacheCount;
        for (int i = 0; i < reloaded.getNumEntries(); ++i)
        {
            const auto entry = reloaded.getEntry (i);
            if (entry.bpm <= 0.0 || ! entry.key.isValid()
                || static_cast<int> (entry.overviewMax.size()) != LibraryModel::overviewBuckets)
                cacheFacts = false;

            // A second candidate must survive the cache, or a reloaded library
            // would quietly turn two keys back into one.
            const auto fresh = model.getEntry (i);

            if (fresh.key.isAmbiguous() != entry.key.isAmbiguous()
                || fresh.key.alternativeRoot != entry.key.alternativeRoot
                || fresh.key.alternativeIsMinor != entry.key.alternativeIsMinor)
                cacheFacts = false;
        }

        // The scanner thread: the same work, off the message thread.
        LibraryModel threaded;
        const auto threadedQueue = threaded.addFiles (files);
        LibraryScanner scanner (threaded);
        scanner.startScan (threadedQueue);

        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 30000.0;
        while (scanner.getDone() < scanner.getTotal()
               && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::Thread::sleep (20);

        const bool scannerFinished = scanner.getDone() == 3 && scanner.getTotal() == 3;
        bool scannerAnalysed = true;
        for (int i = 0; i < threaded.getNumEntries(); ++i)
            if (! threaded.getEntry (i).analysed)
                scannerAnalysed = false;

        const bool passed = filesFound && allQueued && bpmOk && keyOk && durationOk && overviewOk
                            && dedupe && searchTitle && searchFolder && searchEmpty && searchMiss
                            && cacheSaved && cacheLoaded && cacheFacts && cacheNoReanalysis
                            && scannerFinished && scannerAnalysed;

        std::printf ("{\"library\": {\"filesFound\": %d, \"queued\": %d, \"entries\": %d, "
                     "\"bpmOk\": %s, \"worstBpmError\": \"%s\", \"keyOk\": %s, "
                     "\"durationOk\": %s, \"overviewOk\": %s, \"dedupe\": %s, "
                     "\"searchTitle\": %s, \"searchFolder\": %s, \"searchEmpty\": %s, \"searchMiss\": %s, "
                     "\"cacheSaved\": %s, \"cacheLoaded\": %s, \"cacheNoReanalysis\": %s, \"cacheFacts\": %s, "
                     "\"scannerFinished\": %s, \"scannerAnalysed\": %s, \"detected\": \"%s\", \"passed\": %s}}\n",
                     files.size(), queued.size(), model.getNumEntries(),
                     bpmOk ? "true" : "false", jsonEscape (worstBpmError).toRawUTF8(), keyOk ? "true" : "false",
                     durationOk ? "true" : "false", overviewOk ? "true" : "false", dedupe ? "true" : "false",
                     searchTitle ? "true" : "false", searchFolder ? "true" : "false",
                     searchEmpty ? "true" : "false", searchMiss ? "true" : "false",
                     cacheSaved ? "true" : "false", cacheLoaded ? "true" : "false",
                     cacheNoReanalysis ? "true" : "false", cacheFacts ? "true" : "false",
                     scannerFinished ? "true" : "false", scannerAnalysed ? "true" : "false",
                     jsonEscape (detected.trim()).toRawUTF8(),
                     passed ? "true" : "false");

        return passed ? 0 : 1;
    }

    // Stretch level check: the same material at 1.0x and at the sync ratio, so the
    // compensation applied to a stretched deck is a measured number, not a guess.
    if (options.stretchLevels)
    {
        auto material = makeSyntheticTrack (124.0, 9, true, 30.0, 48000.0);
        Deck probe;
        probe.prepare (engineRate, blockSize);

        auto loaded = std::make_shared<Deck::LoadedTrack>();
        loaded->audio = std::make_shared<juce::AudioBuffer<float>> (material);
        loaded->info.bpm = 124.0;
        loaded->info.sampleRate = 48000.0;
        loaded->info.durationSeconds = 30.0;
        loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
        loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
        probe.setTrack (loaded);
        probe.setPlaying (true);

        juce::AudioBuffer<float> probeBlock (2, blockSize);

        auto measure = [&] (double rate) -> double
        {
            probe.seekSeconds (0.0);
            probe.setPlaying (true);
            probe.setRate (rate);
            probe.render (probeBlock, blockSize);   // consumes the seek request
            double sum = 0.0;
            int count = 0;
            for (int i = 0; i < static_cast<int> (3.0 * engineRate / blockSize); ++i)
            {
                probe.render (probeBlock, blockSize);
                for (int ch = 0; ch < 2; ++ch)
                    for (int n = 0; n < blockSize; ++n)
                    {
                        const double v = probeBlock.getSample (ch, n);
                        sum += v * v;
                        ++count;
                    }
            }
            return juce::Decibels::gainToDecibels (std::sqrt (sum / juce::jmax (1, count)), -120.0);
        };

        const double atUnity = measure (1.0);
        const double rates[] = { 0.75, 0.85, 0.96882, 1.10, 1.25, 1.50 };

        std::printf ("{\"stretchLevels\": {\"unityDb\": %.3f, \"trimDbByRate\": {", atUnity);
        for (size_t i = 0; i < sizeof (rates) / sizeof (rates[0]); ++i)
        {
            const double trimmed = atUnity - measure (rates[i]);
            std::printf ("%s\"%.5f\": %.3f", i == 0 ? "" : ", ", rates[i], trimmed);
        }
        std::printf ("}}}\n");
        return 0;
    }

    // Performance checks: loop wrap and jog scrubbing, asserted rather than
    // assumed. Both run through the real deck render path.
    if (options.performance)
    {
        auto material = makeSyntheticTrack (124.0, 9, true, 20.0, 48000.0);
        const double bpm = 124.0;
        const double beatSeconds = 60.0 / bpm;

        Deck probe;
        probe.prepare (engineRate, blockSize);

        auto loaded = std::make_shared<Deck::LoadedTrack>();
        loaded->audio = std::make_shared<juce::AudioBuffer<float>> (material);
        loaded->info.bpm = bpm;
        loaded->info.sampleRate = 48000.0;
        loaded->info.durationSeconds = 20.0;
        loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
        loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
        probe.setTrack (loaded);

        juce::AudioBuffer<float> block (2, blockSize);

        // --- loop wrap ---------------------------------------------------
        const double loopStart = 2.0;
        const double loopEnd = loopStart + 2.0 * beatSeconds;
        probe.seekSeconds (loopStart);
        probe.setLoop (true, loopStart, loopEnd);
        probe.setPlaying (true);

        bool outsideRegion = false;
        for (int i = 0; i < static_cast<int> (4.0 * engineRate / blockSize); ++i)
        {
            probe.render (block, blockSize);
            const double position = probe.getPositionSeconds();
            if (position < loopStart - 0.05 || position > loopEnd + 0.05)
                outsideRegion = true;
        }

        // Periodicity: one full loop rendered twice must be sample-identical, which
        // only holds if the wrap is sample-accurate rather than block-accurate.
        const int loopSamples = static_cast<int> ((loopEnd - loopStart) * engineRate);
        probe.seekSeconds (loopStart);
        probe.render (block, blockSize);

        juce::AudioBuffer<float> passOne (2, loopSamples);
        juce::AudioBuffer<float> passTwo (2, loopSamples);

        auto renderPass = [&] (juce::AudioBuffer<float>& dest)
        {
            int written = 0;
            while (written < loopSamples)
            {
                const int thisBlock = juce::jmin (blockSize, loopSamples - written);
                probe.render (block, thisBlock);
                for (int ch = 0; ch < 2; ++ch)
                    dest.copyFrom (ch, written, block, ch, 0, thisBlock);
                written += thisBlock;
            }
        };

        renderPass (passOne);
        renderPass (passTwo);

        double dot = 0.0, energyA = 0.0, energyB = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < loopSamples; ++n)
            {
                const double a = passOne.getSample (ch, n);
                const double b = passTwo.getSample (ch, n);
                dot += a * b;
                energyA += a * a;
                energyB += b * b;
            }
        const double correlation = (energyA > 0.0 && energyB > 0.0) ? dot / std::sqrt (energyA * energyB) : 0.0;

        probe.setLoop (false, 0.0, 0.0);

        // --- jog scrub ---------------------------------------------------
        probe.setPlaying (false);
        probe.seekSeconds (5.0);
        probe.render (block, blockSize);

        const double beforeScrub = probe.getPositionSeconds();
        probe.setScrubbing (true);
        probe.scrubBy (-1.0);
        probe.render (block, blockSize);
        const double afterScrub = probe.getPositionSeconds();
        probe.setScrubbing (false);
        probe.render (block, blockSize);

        const double scrubErrorMs = (afterScrub - beforeScrub + 1.0) * 1000.0;

        const bool loopPass = ! outsideRegion;
        const bool scrubPass = std::abs (scrubErrorMs) < 25.0;
        const bool periodicPass = correlation > 0.95;

        std::printf ("{\"performance\": {\"loopStayedInside\": %s, \"loopRegionSeconds\": %.3f, "
                     "\"loopPeriodicityCorrelation\": %.4f, \"scrubRequestedSeconds\": -1.0, "
                     "\"scrubMovedSeconds\": %.4f, \"scrubErrorMs\": %.2f, "
                     "\"passed\": %s}}\n",
                     loopPass ? "true" : "false", loopEnd - loopStart, correlation,
                     afterScrub - beforeScrub, scrubErrorMs,
                     (loopPass && scrubPass && periodicPass) ? "true" : "false");

        return (loopPass && scrubPass && periodicPass) ? 0 : 1;
    }

    // ---- One real file, measured ---------------------------------------------
    //
    // The analysis is only worth anything against music a person knows. This reads a
    // file, runs the same analyser the decks run, and prints what it decided: tempo to a
    // tenth with its confidence, the key and its Camelot code, every section boundary
    // with the bar and the second it starts at, and the cue points the analyser's own
    // rule generates, with the beat each one came from. Nothing here is estimated from
    // the filename; the filename is only echoed so the table can be checked against what
    // the person who made the track already knows.
    if (options.analyseFile.isNotEmpty())
    {
        const juce::File file (options.analyseFile);

        if (! file.existsAsFile())
        {
            // The bytes, not the characters: a path that exists on disk but not for this
            // process is an encoding fault, and the only way to see it is to print them.
            const auto asUtf8 = file.getFullPathName().toRawUTF8();
            juce::String bytes;

            for (const auto* p = asUtf8; *p != 0; ++p)
                bytes << juce::String::toHexString (static_cast<int> (static_cast<unsigned char> (*p))).paddedLeft ('0', 2);

            std::printf ("{\"analyseError\": \"no such file\", \"pathUtf8Hex\": \"%s\"}\n",
                         bytes.toRawUTF8());
            return 2;
        }

        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr)
        {
            std::printf ("{\"analyseError\": \"cannot decode\"}\n");
            return 2;
        }

        const double rate = reader->sampleRate;
        // juce::jmin on int64 instantiates a SIMD register JUCE does not define for that
        // type, so the cap is a plain comparison.
        const juce::int64 capSamples = static_cast<juce::int64> (rate) * 60 * 12;
        const juce::int64 wanted = reader->lengthInSamples < capSamples ? reader->lengthInSamples
                                                                       : capSamples;
        const auto lengthSamples = static_cast<int> (wanted);
        juce::AudioBuffer<float> audio (juce::jmax (1, static_cast<int> (reader->numChannels)), lengthSamples);
        reader->read (&audio, 0, lengthSamples, 0, true, true);

        const double durationSeconds = static_cast<double> (reader->lengthInSamples) / rate;
        const auto result = TrackAnalyzer::analyse (audio, rate);
        // The same call the app makes. This printed the older fixed-grid bank, so every
        // cue number in an analysis report described a cue set the app never used: the
        // report said the pads stopped at 71 s of a 138 s track when the app had put them
        // on the section starts. A proof has to measure the component that does the thing.
        const auto generated = TrackAnalyzer::autoCuePointsForSections (result, durationSeconds, 8);
        std::vector<double> cues;
        std::vector<juce::String> cueSections;

        for (const auto& cue : generated)
        {
            cues.push_back (cue.seconds);
            cueSections.push_back (cue.section);
        }
        const double beatSeconds = result.bpm > 0.0 ? 60.0 / result.bpm : 0.0;
        const double firstBeat = result.firstBeatSeconds + result.barPhaseBeats * beatSeconds;

        // Does the grid sit on the music? Mean short-time energy on the beats against
        // the midpoints between them. A grid that landed on transients scores well above
        // 1.0; a grid that is merely self-consistent scores near 1.0, which is how a wrong
        // tempo can look certain.
        double beatRatio = 0.0;
        double beatRatioFirstHalf = 0.0;
        double beatRatioSecondHalf = 0.0;
        {
            const int hop = juce::jmax (1, static_cast<int> (rate * 0.01));
            const int hops = lengthSamples / hop;
            std::vector<double> energy (static_cast<size_t> (juce::jmax (0, hops)), 0.0);

            for (int h = 0; h < hops; ++h)
            {
                const int start = h * hop;
                double sum = 0.0;
                for (int c = 0; c < audio.getNumChannels(); ++c)
                    for (int i = 0; i < hop; ++i)
                    {
                        const float v = audio.getSample (c, start + i);
                        sum += static_cast<double> (v) * v;
                    }
                energy[static_cast<size_t> (h)] = sum / juce::jmax (1, hop * audio.getNumChannels());
            }

            double onBeat = 0.0, offBeat = 0.0;
            int onCount = 0, offCount = 0;

            if (beatSeconds > 0.0)
            {
                for (double t = firstBeat; t < durationSeconds - 0.05; t += beatSeconds)
                {
                    const int h = static_cast<int> (t / 0.01);
                    if (h >= 0 && h < hops) { onBeat += energy[static_cast<size_t> (h)]; ++onCount; }
                    const int ho = static_cast<int> ((t + beatSeconds * 0.5) / 0.01);
                    if (ho >= 0 && ho < hops) { offBeat += energy[static_cast<size_t> (ho)]; ++offCount; }
                }
            }

            if (onCount > 0 && offCount > 0 && offBeat > 0.0)
                beatRatio = (onBeat / onCount) / (offBeat / offCount);

            // The same measure over the first and the second half. A tempo that is right
            // holds its alignment to the end; a tempo that is wrong drifts, and the two
            // halves disagree. This is the label-free test of a grid.
            const auto ratioOver = [&] (double fromSeconds, double toSeconds)
            {
                double on = 0.0, off = 0.0;
                int onN = 0, offN = 0;

                if (beatSeconds <= 0.0)
                    return 0.0;

                for (double t = firstBeat + std::floor ((fromSeconds - firstBeat) / beatSeconds + 1.0) * beatSeconds;
                     t < toSeconds; t += beatSeconds)
                {
                    const int h = static_cast<int> (t / 0.01);
                    if (h >= 0 && h < hops) { on += energy[static_cast<size_t> (h)]; ++onN; }
                    const int ho = static_cast<int> ((t + beatSeconds * 0.5) / 0.01);
                    if (ho >= 0 && ho < hops) { off += energy[static_cast<size_t> (ho)]; ++offN; }
                }

                return (onN > 0 && offN > 0 && off > 0.0) ? (on / onN) / (off / offN) : 0.0;
            };

            beatRatioFirstHalf = ratioOver (0.0, durationSeconds * 0.5);
            beatRatioSecondHalf = ratioOver (durationSeconds * 0.5, durationSeconds);
        }

        // The inter-kick interval, measured directly rather than inferred from a model:
        // peak-pick the low band and take the median gap between hits. If the median gap
        // disagrees with the label, the file is not at the tempo its name claims, and that
        // is worth knowing before anyone tunes a tempo estimator to a filename.
        double medianGapSeconds = 0.0;
        {
            const int hop = juce::jmax (1, static_cast<int> (rate * 0.01));
            const int hops = lengthSamples / hop;
            std::vector<double> lowBand (static_cast<size_t> (juce::jmax (0, hops)), 0.0);

            // A one-pole low pass at about 150 Hz, then a flux over it.
            const double alpha = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 150.0 / rate);
            double state = 0.0;
            std::vector<double> previous (static_cast<size_t> (juce::jmax (0, hops)), 0.0);

            for (int h = 0; h < hops; ++h)
            {
                const int start = h * hop;
                double energy = 0.0;

                for (int i = 0; i < hop; ++i)
                {
                    const float v = audio.getSample (0, start + i);
                    state += alpha * (static_cast<double> (v) - state);
                    energy += state * state;
                }

                lowBand[static_cast<size_t> (h)] = energy;
            }

            for (int h = 1; h < hops; ++h)
                previous[static_cast<size_t> (h)] = juce::jmax (0.0, lowBand[static_cast<size_t> (h)]
                                                                       - lowBand[static_cast<size_t> (h - 1)]);

            double mean = 0.0;
            for (auto v : previous) mean += v;
            mean /= juce::jmax (1, hops);

            std::vector<int> onsets;

            for (int h = 1; h + 1 < hops; ++h)
                if (previous[static_cast<size_t> (h)] > mean * 2.5
                    && previous[static_cast<size_t> (h)] >= previous[static_cast<size_t> (h - 1)]
                    && previous[static_cast<size_t> (h)] >= previous[static_cast<size_t> (h + 1)])
                    onsets.push_back (h);

            std::vector<double> gaps;

            for (size_t i = 1; i < onsets.size(); ++i)
            {
                const double gap = (onsets[i] - onsets[i - 1]) * 0.01;

                if (gap > 0.15 && gap < 2.0)
                    gaps.push_back (gap);
            }

            if (! gaps.empty())
            {
                std::sort (gaps.begin(), gaps.end());
                medianGapSeconds = gaps[gaps.size() / 2];
            }
        }

        // Does the grid stay on the kicks from the first bar to the last? For each
        // quarter, every predicted beat is checked against the strongest onset within
        // fifty milliseconds of it, and the mean offset is reported. A grid that holds
        // keeps its offset near zero; a grid whose tempo is slightly wrong shows the
        // offset growing from the first quarter to the last, and that growth in
        // milliseconds across the whole track is the number that matters for a six minute
        // track, more than a tenth of a BPM on a label.
        std::vector<double> quarterOffsetMs;

        if (beatSeconds > 0.0 && lengthSamples > 0)
        {
            const int hop = juce::jmax (1, static_cast<int> (rate * 0.01));
            const int hops = lengthSamples / hop;
            std::vector<double> flux (static_cast<size_t> (juce::jmax (0, hops)), 0.0);
            const double alpha = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 150.0 / rate);
            double state = 0.0;
            double previousEnergy = 0.0;

            for (int h = 0; h < hops; ++h)
            {
                const int start = h * hop;
                double energy = 0.0;

                for (int i = 0; i < hop; ++i)
                {
                    const float v = audio.getSample (0, start + i);
                    state += alpha * (static_cast<double> (v) - state);
                    energy += state * state;
                }

                flux[static_cast<size_t> (h)] = juce::jmax (0.0, energy - previousEnergy);
                previousEnergy = energy;
            }

            for (int quarter = 0; quarter < 4; ++quarter)
            {
                const double fromSeconds = durationSeconds * 0.25 * quarter;
                const double toSeconds = durationSeconds * 0.25 * (quarter + 1);

                double sumOffset = 0.0;
                int count = 0;

                for (double t = firstBeat; t < toSeconds; t += beatSeconds)
                {
                    if (t < fromSeconds)
                        continue;

                    const int centre = static_cast<int> (t / 0.01);
                    const int radius = 5;   // fifty milliseconds
                    int bestIndex = -1;
                    double bestValue = 0.0;

                    for (int h = centre - radius; h <= centre + radius; ++h)
                    {
                        if (h < 0 || h >= hops)
                            continue;

                        if (flux[static_cast<size_t> (h)] > bestValue)
                        {
                            bestValue = flux[static_cast<size_t> (h)];
                            bestIndex = h;
                        }
                    }

                    if (bestIndex >= 0 && bestValue > 0.0)
                    {
                        sumOffset += (bestIndex - centre) * 10.0;
                        ++count;
                    }
                }

                quarterOffsetMs.push_back (count > 0 ? sumOffset / count : 0.0);
            }
        }

        juce::String json;
        json << "{\"analyse\": {\n";
        json << "  \"file\": \"" << jsonEscape (file.getFileName()) << "\",\n";
        json << "  \"durationSeconds\": " << juce::String (durationSeconds, 3) << ",\n";
        json << "  \"bpm\": " << juce::String (result.bpm, 1) << ",\n";
        json << "  \"bpmConfidence\": " << juce::String (result.bpmConfidence, 3) << ",\n";
        json << "  \"firstBeatSeconds\": " << juce::String (result.firstBeatSeconds, 3) << ",\n";
        json << "  \"barPhaseBeats\": " << result.barPhaseBeats << ",\n";
        json << "  \"firstBarSeconds\": " << juce::String (firstBeat, 3) << ",\n";
        json << "  \"key\": \"" << result.key.name() << "\",\n";
        json << "  \"camelot\": \"" << result.key.camelot() << "\",\n";
        json << "  \"beatEnergyRatio\": " << juce::String (beatRatio, 3) << ",\n";
        json << "  \"quarterOffsetMs\": [";

        for (size_t i = 0; i < quarterOffsetMs.size(); ++i)
            json << (i == 0 ? "" : ", ") << juce::String (quarterOffsetMs[i], 1);

        json << "],\n";
        json << "  \"medianOnsetGapSeconds\": " << juce::String (medianGapSeconds, 4) << ",\n";
        json << "  \"medianOnsetBpm\": " << juce::String (medianGapSeconds > 0.0 ? 60.0 / medianGapSeconds : 0.0, 1) << ",\n";
        json << "  \"beatEnergyRatioFirstHalf\": " << juce::String (beatRatioFirstHalf, 3) << ",\n";
        json << "  \"beatEnergyRatioSecondHalf\": " << juce::String (beatRatioSecondHalf, 3) << ",\n";
        json << "  \"blockRms\": [";

        for (size_t i = 0; i < result.blockRms.size(); ++i)
            json << (i == 0 ? "" : ", ") << juce::String (result.blockRms[i], 5);

        json << "],\n";
        json << "  \"sectionConfident\": " << (result.sectionConfident ? "true" : "false") << ",\n";
        json << "  \"strongBoundaries\": " << result.strongBoundaries
             << ", \"strongestNovelty\": " << juce::String (result.strongestNovelty, 4) << ",\n";
        json << "  \"sections\": [";

        for (size_t i = 0; i < result.sections.size(); ++i)
        {
            const auto& section = result.sections[i];
            const double startSeconds = firstBeat + section.startBar * 4.0 * beatSeconds;
            json << (i == 0 ? "\n" : ",\n");
            json << "    {\"name\": \"" << section.name << "\", \"startBar\": " << section.startBar
                 << ", \"barCount\": " << section.barCount
                 << ", \"startSeconds\": " << juce::String (startSeconds, 3) << "}";
        }

        json << "\n  ],\n";
        json << "  \"cues\": [";

        for (size_t i = 0; i < cues.size(); ++i)
        {
            const int beat = juce::roundToInt ((cues[i] - firstBeat) / juce::jmax (0.001, beatSeconds));
            json << (i == 0 ? "\n" : ",\n");
            json << "    {\"seconds\": " << juce::String (cues[i], 3) << ", \"beat\": " << beat
                 << ", \"section\": \"" << cueSections[i] << "\"}";
        }

        json << "\n  ]\n";
        json << "}}\n";

        std::printf ("%s", json.toRawUTF8());
        return 0;
    }

    if (options.synthetic)
    {
        trackA = makeSyntheticTrack (trueBpmA, 9, true, 24.0, 44100.0);    // A minor
        trackB = makeSyntheticTrack (trueBpmB, 0, false, 24.0, 48000.0);   // C major
        rateA = 44100.0;
        rateB = 48000.0;
        writeWav (outDir.getChildFile ("synthetic-a.wav"), trackA, rateA);
        writeWav (outDir.getChildFile ("synthetic-b.wav"), trackB, rateB);
    }
    else
    {
        if (options.tracks.size() < 2)
        {
            std::printf ("{\"error\":\"two track paths required, or --synthetic\"}\n");
            return 2;
        }

        const juce::File fileA (options.tracks[0]);
        const juce::File fileB (options.tracks[1]);

        if (! loadAudio (fileA, trackA, rateA) || ! loadAudio (fileB, trackB, rateB))
        {
            std::printf ("{\"error\":\"could not decode one of the tracks\"}\n");
            return 3;
        }
    }

    // ---- analysis -------------------------------------------------------
    const auto analysisA = TrackAnalyzer::analyse (trackA, rateA);
    const auto analysisB = TrackAnalyzer::analyse (trackB, rateB);

    infoA.bpm = analysisA.bpm;
    infoA.bpmConfidence = analysisA.bpmConfidence;
    infoA.firstBeatSeconds = analysisA.firstBeatSeconds;
    infoA.key = analysisA.key;
    infoA.durationSeconds = trackA.getNumSamples() / rateA;
    infoA.sampleRate = rateA;
    infoA.numChannels = trackA.getNumChannels();
    infoA.title = options.synthetic ? "Synthetic A" : juce::File (options.tracks[0]).getFileNameWithoutExtension();

    infoB.bpm = analysisB.bpm;
    infoB.bpmConfidence = analysisB.bpmConfidence;
    infoB.firstBeatSeconds = analysisB.firstBeatSeconds;
    infoB.key = analysisB.key;
    infoB.durationSeconds = trackB.getNumSamples() / rateB;
    infoB.sampleRate = rateB;
    infoB.numChannels = trackB.getNumChannels();
    infoB.title = options.synthetic ? "Synthetic B" : juce::File (options.tracks[1]).getFileNameWithoutExtension();

    auto makeLoaded = [] (juce::AudioBuffer<float>&& audio, const TrackInfo& info)
    {
        auto loaded = std::make_shared<Deck::LoadedTrack>();
        loaded->audio = std::make_shared<juce::AudioBuffer<float>> (std::move (audio));
        loaded->info = info;
        loaded->peaksMin.assign (Deck::numPeaks, 0.0f);
        loaded->peaksMax.assign (Deck::numPeaks, 0.0f);
        return loaded;
    };

    MixEngine engine;
    engine.prepare (engineRate, blockSize);
    engine.deck (0).setTrack (makeLoaded (std::move (trackA), infoA));
    engine.deck (1).setTrack (makeLoaded (std::move (trackB), infoB));

    engine.setTransitionBeats (options.beats);
    engine.setRackMode (0);
    engine.setCrossfader (0.0f);

    // Tempo sync: deck B follows deck A.
    const double syncRatio = infoA.bpm > 0.0 && infoB.bpm > 0.0 ? infoA.bpm / infoB.bpm : 1.0;
    engine.deck (1).setRate (syncRatio);

    engine.deck (0).setPlaying (true);
    engine.deck (1).setPlaying (true);

    // ---- render ---------------------------------------------------------
    const int prerollSamples = static_cast<int> (options.prerollSeconds * engineRate);
    const double transitionSeconds = options.beats * 60.0 / juce::jmax (1.0, infoA.bpm);
    const int totalSamples = prerollSamples
                           + static_cast<int> ((transitionSeconds + 4.0) * engineRate);

    juce::AudioBuffer<float> capture (2, totalSamples);
    capture.clear();

    juce::AudioBuffer<float> block (2, blockSize);

    int written = 0;
    bool armed = false;
    bool structure = false;
    juce::int64 armPositionSamples = 0;

    while (written < totalSamples)
    {
        const int thisBlock = juce::jmin (blockSize, totalSamples - written);

        if (! armed && written >= prerollSamples)
        {
            engine.startTransition();
            armed = true;
            armPositionSamples = engine.getRenderedSamples();
        }

        engine.render (block, thisBlock);

        for (int ch = 0; ch < 2; ++ch)
            capture.copyFrom (ch, written, block, ch, 0, thisBlock);

        written += thisBlock;
    }

    const auto startSample = engine.getTransitionStartSample();

    // ---- measurements ---------------------------------------------------
    double peak = 0.0;
    for (int ch = 0; ch < capture.getNumChannels(); ++ch)
        peak = std::max (peak, static_cast<double> (capture.getMagnitude (ch, 0, capture.getNumSamples())));

    // Expected start: the next whole beat of deck A after the arm point.
    double expectedStartSeconds = 0.0;
    if (infoA.bpm > 0.0)
    {
        const double armSeconds = static_cast<double> (armPositionSamples) / engineRate;
        const double beatSeconds = 60.0 / infoA.bpm;
        const double beatsAtArm = (armSeconds - infoA.firstBeatSeconds) / beatSeconds;
        const double nextBeat = std::floor (beatsAtArm) + 1.0;
        const int barPhase = engine.deck (0).getBarPhaseBeats();
        double intoBar = std::fmod (nextBeat - static_cast<double> (barPhase), 4.0);

        if (intoBar < 0.0)
            intoBar += 4.0;

        const double targetBeat = nextBeat + (intoBar < 1.0e-9 ? 0.0 : 4.0 - intoBar);
        expectedStartSeconds = infoA.firstBeatSeconds + targetBeat * beatSeconds;
    }

    const double actualStartSeconds = static_cast<double> (startSample) / engineRate;
    const double startErrorMs = (actualStartSeconds - expectedStartSeconds) * 1000.0;

    const int transitionStartIndex = static_cast<int> (startSample);
    const int transitionLengthSamples = static_cast<int> (transitionSeconds * engineRate);

    const double baselineDelta = maxAbsDelta (capture, juce::jmax (0, transitionStartIndex - static_cast<int> (engineRate)),
                                              static_cast<int> (engineRate * 0.5));
    const double startDelta = maxAbsDelta (capture, juce::jmax (0, transitionStartIndex - 100), 400);
    const double endDelta = maxAbsDelta (capture, transitionStartIndex + transitionLengthSamples - 200, 400);

    const double centroidBefore = spectralCentroid (capture, juce::jmax (0, transitionStartIndex - static_cast<int> (engineRate * 0.5)),
                                                   1024, engineRate);
    const double centroidDuring = spectralCentroid (capture, transitionStartIndex + transitionLengthSamples / 2,
                                                    1024, engineRate);
    const double tailRms = rmsDb (capture, transitionStartIndex + transitionLengthSamples,
                                  static_cast<int> (engineRate * 0.4));

    const juce::File mixFile = outDir.getChildFile ("transition-mix.wav");
    writeWav (mixFile, capture, engineRate);

    // ---- report ---------------------------------------------------------
    juce::String json;
    json << "{\n";
    json << "  \"synthetic\": " << (options.synthetic ? "true" : "false") << ",\n";
    json << "  \"tracks\": [\n";
    auto trackJson = [&] (const TrackInfo& info, const TrackAnalyzer::Result& result, double trueBpm, const char* truthKey)
    {
        juce::String s;
        s << "    {\"title\": \"" << jsonEscape (info.title) << "\", "
          << "\"bpm\": " << juce::String (info.bpm, 2) << ", "
          << "\"bpmConfidence\": " << juce::String (info.bpmConfidence, 3) << ", "
          << "\"trueBpm\": " << juce::String (trueBpm, 1) << ", "
          << "\"bpmError\": " << juce::String (info.bpm - trueBpm, 3) << ", "
          << "\"key\": \"" << info.key.name() << "\", "
          << "\"camelot\": \"" << info.key.camelot() << "\", "
          << "\"keyAmbiguous\": " << (info.key.isAmbiguous() ? "true" : "false") << ", "
          << "\"keyDetail\": \"" << info.keyDetailText() << "\", "
          << "\"trueKey\": \"" << truthKey << "\", "
          << "\"firstBeatSeconds\": " << juce::String (info.firstBeatSeconds, 4) << ", "
          << "\"barPhaseBeats\": " << juce::String (info.barPhaseBeats) << ", "
          << "\"sections\": " << juce::String (static_cast<int> (result.sections.size())) << ", "
          << "\"analysisSeconds\": " << juce::String (result.analysisSeconds, 3) << ", "
          << "\"durationSeconds\": " << juce::String (info.durationSeconds, 2) << "}";
        return s;
    };
    json << trackJson (infoA, analysisA, trueBpmA, options.synthetic ? "A min" : "unknown") << ",\n";
    json << trackJson (infoB, analysisB, trueBpmB, options.synthetic ? "C maj" : "unknown") << "\n";
    json << "  ],\n";
    json << "  \"syncRatio\": " << juce::String (syncRatio, 5) << ",\n";
    json << "  \"transition\": {\n";
    json << "    \"beats\": " << options.beats << ",\n";
    json << "    \"bpm\": " << juce::String (infoA.bpm, 2) << ",\n";
    json << "    \"lengthSeconds\": " << juce::String (transitionSeconds, 3) << ",\n";
    json << "    \"expectedStartSeconds\": " << juce::String (expectedStartSeconds, 4) << ",\n";
    json << "    \"actualStartSeconds\": " << juce::String (actualStartSeconds, 4) << ",\n";
    json << "    \"startErrorMs\": " << juce::String (startErrorMs, 3) << ",\n";
    json << "    \"clickRatioStart\": " << juce::String (baselineDelta > 0.0 ? startDelta / baselineDelta : 0.0, 3) << ",\n";
    json << "    \"clickRatioEnd\": " << juce::String (baselineDelta > 0.0 ? endDelta / baselineDelta : 0.0, 3) << "\n";
    json << "  },\n";
    json << "  \"levels\": {\n";
    json << "    \"peakDbfs\": " << juce::String (juce::Decibels::gainToDecibels (peak, -120.0), 2) << ",\n";
    json << "    \"rmsBeforeDb\": " << juce::String (rmsDb (capture, juce::jmax (0, transitionStartIndex - static_cast<int> (engineRate)),
                                                          static_cast<int> (engineRate * 0.5)), 2) << ",\n";
    json << "    \"rmsDuringDb\": " << juce::String (rmsDb (capture, transitionStartIndex + transitionLengthSamples / 2,
                                                          static_cast<int> (engineRate * 0.5)), 2) << ",\n";
    json << "    \"rmsTailDb\": " << juce::String (tailRms, 2) << "\n";
    json << "  },\n";
    json << "  \"spectral\": {\n";
    json << "    \"centroidBeforeHz\": " << juce::String (centroidBefore, 1) << ",\n";
    json << "    \"centroidDuringHz\": " << juce::String (centroidDuring, 1) << "\n";
    json << "  },\n";
    json << "  \"mixFile\": \"" << jsonEscape (mixFile.getFullPathName()) << "\"\n";
    json << "}\n";

    std::printf ("%s", json.toRawUTF8());
    return 0;
}
