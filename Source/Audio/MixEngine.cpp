#include "Audio/MixEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace blendy
{

namespace
{
inline float smoothstep (float t) noexcept
{
    t = juce::jlimit (0.0f, 1.0f, t);
    return t * t * (3.0f - 2.0f * t);
}

inline float equalPowerA (float x) noexcept { return std::cos (x * juce::MathConstants<float>::halfPi); }
inline float equalPowerB (float x) noexcept { return std::sin (x * juce::MathConstants<float>::halfPi); }
}

void MixEngine::setDeckEchoMix (int deck, float mix) noexcept
{
    if (deck < 0 || deck >= maxDecks)
        return;

    deckEchoMix[deck].store (juce::jlimit (0.0f, 1.0f, mix), std::memory_order_relaxed);
}

float MixEngine::getDeckEchoMix (int deck) const noexcept
{
    if (deck < 0 || deck >= maxDecks)
        return 0.0f;

    return deckEchoMix[deck].load (std::memory_order_relaxed);
}

void MixEngine::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
    blockSize = std::max (1, maxBlockSize);

    for (auto& d : decks)
        d.prepare (sampleRate, blockSize);

    rack.prepare (sampleRate, blockSize);
    limiter.prepare (sampleRate);
    echo.prepare (sampleRate);
    reverb.prepare (sampleRate);
    cueEcho.prepare (sampleRate);
    cueReverb.prepare (sampleRate);

    for (auto& deckFx : deckEcho)
        deckFx.prepare (sampleRate);

    scratch.setSize (2, blockSize, false, true, true);
    deckBus.setSize (2, blockSize, false, true, true);
    cueScratch.setSize (2, blockSize, false, true, true);

    tailSamples = static_cast<int> (sampleRate * 1.6);
    effectTailSamples = tailSamples;
    reset();
}

void MixEngine::reset() noexcept
{
    for (auto& d : decks)
        d.reset();

    rack.reset();
    state = TransitionState::idle;
    stateAtomic.store (state);
    outgoing = -1;
    incoming = -1;
    renderedSamples = 0;
    renderedSamplesAtomic.store (0);
    elapsedSamples = 0;
    tailElapsedSamples = 0;
    progressAtomic.store (0.0f);
    outgoingAtomic.store (-1);
    startSampleAtomic.store (-1);
    armRequest.store (false);
    cancelRequest.store (false);
    commandFifo.reset();
}

void MixEngine::pushCommand (const Command& command) noexcept
{
    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    commandFifo.prepareToWrite (1, start1, size1, start2, size2);

    if (size1 > 0)
    {
        commands[static_cast<size_t> (start1)] = command;
        commandFifo.finishedWrite (1);
    }
}

void MixEngine::setDeckCue (int deck, bool on) noexcept
{
    if (deck >= 0 && deck < maxDecks)
        cueEnabled[deck].store (on, std::memory_order_relaxed);
}

bool MixEngine::isDeckCue (int deck) const noexcept
{
    return deck >= 0 && deck < maxDecks && cueEnabled[deck].load (std::memory_order_relaxed);
}

void MixEngine::setCueMix (float mix) noexcept
{
    cueMixAtomic.store (juce::jlimit (0.0f, 1.0f, mix), std::memory_order_relaxed);
}

void MixEngine::setMasterGain (float gain) noexcept
{
    masterGainAtomic.store (juce::jlimit (0.0f, 1.5f, gain), std::memory_order_relaxed);
}

void MixEngine::setPhonesLevelDb (float db) noexcept
{
    phonesDbAtomic.store (juce::jlimit (-60.0f, 6.0f, db), std::memory_order_relaxed);
}

void MixEngine::routePhones (const juce::AudioBuffer<float>& master, const juce::AudioBuffer<float>& cue,
                             juce::AudioBuffer<float>& phones, float cueMix, float phonesGain,
                             bool split, bool cueActive, int numSamples) noexcept
{
    if (phones.getNumChannels() < 2 || numSamples <= 0)
        return;

    // Every buffer is checked for the frames asked for, not only for its channels:
    // a caller that prepared a smaller block than it then asks for used to write
    // past the end of the headphone buffer, which is a heap corruption that shows
    // up somewhere else entirely.
    const int frames = juce::jmin (numSamples,
                                   juce::jmin (phones.getNumSamples(),
                                               juce::jmin (master.getNumSamples(), cue.getNumSamples())));

    if (frames <= 0)
        return;

    const float* masterL = master.getReadPointer (0);
    const float* masterR = master.getNumChannels() > 1 ? master.getReadPointer (1) : masterL;
    const float* cueL = cue.getReadPointer (0);
    const float* cueR = cue.getNumChannels() > 1 ? cue.getReadPointer (1) : cueL;

    float* outL = phones.getWritePointer (0);
    float* outR = phones.getWritePointer (1);

    const float mix = juce::jlimit (0.0f, 1.0f, cueMix);

    for (int i = 0; i < frames; ++i)
    {
        const float masterMono = 0.5f * (masterL[i] + masterR[i]);
        const float cueMono = 0.5f * (cueL[i] + cueR[i]);

        // The headphone mix: the cued deck at one end, the master at the other.
        // With nothing cued the headphone side carries the master instead of
        // silence, so a split output is never left-only on first launch.
        const float headphoneMix = cueActive ? cueMono * (1.0f - mix) + masterMono * mix
                                             : masterMono;

        if (split)
        {
            outL[i] = masterMono;
            outR[i] = headphoneMix * (cueActive ? phonesGain : 1.0f);
        }
        else
        {
            outL[i] = headphoneMix * phonesGain;
            outR[i] = outL[i];
        }
    }
}

void MixEngine::writeToDevice (juce::AudioBuffer<float>& device, int startSample,
                               const juce::AudioBuffer<float>& master,
                               const juce::AudioBuffer<float>& phones,
                               int masterPair, int cuePair, bool split,
                               bool cueOnAnotherDevice) noexcept
{
    const int channels = device.getNumChannels();
    const int frames = juce::jmin (device.getNumSamples() - startSample,
                                   juce::jmin (master.getNumSamples(), phones.getNumSamples()));

    if (channels <= 0 || frames <= 0 || startSample < 0)
        return;

    // Four or more outputs: two pairs, one each. Two outputs: the master goes out, and
    // split shares the pair, which is how a laptop with no interface still pre-listens.
    const bool separateOutputs = channels >= 4;
    const bool splitOnTwoChannels = ! separateOutputs && split && ! cueOnAnotherDevice;

    const int masterStart = juce::jlimit (0, channels - 1, masterPair * 2);
    const int cueStart = juce::jlimit (0, channels - 1, cuePair * 2);

    const auto sourceChannel = [] (int channel, int pairStart, const juce::AudioBuffer<float>& source)
    {
        return juce::jlimit (0, source.getNumChannels() - 1, channel - pairStart);
    };

    for (int ch = 0; ch < channels; ++ch)
    {
        if (separateOutputs)
        {
            const bool inCuePair = ch >= cueStart && ch < cueStart + 2;
            const bool inMasterPair = ch >= masterStart && ch < masterStart + 2;
            const bool onCue = inCuePair && ! inMasterPair;

            // The cue is on a device of its own: this device's cue pair goes quiet rather
            // than carrying a second copy of the headphones, which would be the cue heard
            // twice, once of them a few milliseconds late.
            if (onCue && cueOnAnotherDevice)
            {
                device.clear (ch, startSample, frames);
                continue;
            }

            const auto& source = onCue ? phones : master;

            device.copyFrom (ch, startSample, source,
                             sourceChannel (ch, onCue ? cueStart : masterStart, source), 0, frames);
        }
        else if (splitOnTwoChannels)
        {
            device.copyFrom (ch, startSample, phones, juce::jmin (ch, 1), 0, frames);
        }
        else
        {
            device.copyFrom (ch, startSample, master, sourceChannel (ch, 0, master), 0, frames);
        }
    }
}

void MixEngine::setCrossfader (float position) noexcept
{
    crossfader.store (juce::jlimit (0.0f, 1.0f, position), std::memory_order_relaxed);
}

void MixEngine::setTransitionBeats (int beats) noexcept
{
    // Four beats to sixty-four bars, which is his rule: a transition is a phrase, not a
    // gesture, and sixty-four bars at four beats a bar is 256 beats.
    beatsAtomic.store (juce::jlimit (4, 256, beats), std::memory_order_relaxed);
}

void MixEngine::setRackMode (int mode) noexcept
{
    rackModeAtomic.store (juce::jlimit (0, 4, mode), std::memory_order_relaxed);
}

void MixEngine::startTransition() noexcept
{
    armRequest.store (true, std::memory_order_relaxed);
}

void MixEngine::startTransitionFrom (int deck) noexcept
{
    requestedOutgoing.store (juce::jlimit (0, maxDecks - 1, deck), std::memory_order_relaxed);
    armRequest.store (true, std::memory_order_relaxed);
}

void MixEngine::cancelTransition() noexcept
{
    cancelRequest.store (true, std::memory_order_relaxed);
}

void MixEngine::drainCommands() noexcept
{
    for (;;)
    {
        int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
        commandFifo.prepareToRead (1, start1, size1, start2, size2);

        if (size1 <= 0)
            break;

        const auto command = commands[static_cast<size_t> (start1)];
        commandFifo.finishedRead (1);

        switch (command.type)
        {
            case CommandType::seekDeck:
                decks[static_cast<size_t> (juce::jlimit (0, maxDecks - 1, command.deck))].seekSeconds (command.value);
                break;

            case CommandType::armTransition:
                armRequest.store (true, std::memory_order_relaxed);
                break;

            case CommandType::cancelTransition:
                cancelRequest.store (true, std::memory_order_relaxed);
                break;

            case CommandType::setBeats:
                beatsAtomic.store (juce::jlimit (4, 256, static_cast<int> (command.value)), std::memory_order_relaxed);
                break;

            case CommandType::setRackMode:
                rackModeAtomic.store (juce::jlimit (0, 4, static_cast<int> (command.value)), std::memory_order_relaxed);
                break;

            case CommandType::loadDeck:
            case CommandType::ejectDeck:
                // Track loading happens on a worker; the command only marks intent.
                break;
        }
    }
}

int MixEngine::chooseMasterDeck() const noexcept
{
    const float xf = crossfader.load (std::memory_order_relaxed);

    const int candidate = xf > 0.5f ? 1 : 0;
    const int other = 1 - candidate;

    // The master is the deck the mixer is actually listening to, which is the one
    // that is playing. A loaded but stopped deck on the crossfader side is not the
    // master: choosing it made the transition fade out of a silent deck and into
    // the one that was playing, so half of every transition was silence.
    if (decks[static_cast<size_t> (candidate)].isPlaying())
        return candidate;

    if (decks[static_cast<size_t> (other)].isPlaying())
        return other;

    return candidate;
}

double MixEngine::nextBeatFor (int deckIndex) const noexcept
{
    const auto& deckRef = decks[static_cast<size_t> (deckIndex)];

    const double bpm = deckRef.getBpm();

    if (bpm <= 0.0 || ! deckRef.hasTrack())
        return 0.0;

    const double beatSeconds = 60.0 / bpm;
    const double beat = (deckRef.getPositionSeconds() - deckRef.getFirstBeatSeconds()) / beatSeconds;

    // The rack waits for the next downbeat, not the next beat: the checklist asks for
    // a transition at the next bar, and a fade that starts on beat 3 of a bar ends on
    // beat 3 of a bar, so the phrase never lands. Which beat of the bar carries the
    // downbeat is the deck's bar phase, so a track the analyser read a beat out can be
    // corrected by hand and the rack follows the correction.
    const double next = std::floor (beat) + 1.0;
    const double phase = static_cast<double> (deckRef.getBarPhaseBeats());

    double remainder = std::fmod (next - phase, 4.0);

    if (remainder < 0.0)
        remainder += 4.0;

    const double ahead = remainder < 1.0e-9 ? 0.0 : 4.0 - remainder;

    return next + ahead;
}

double MixEngine::nextPhraseFor (int deckIndex) const noexcept
{
    // A phrase is his unit: sixteen bars from the track's first downbeat, so the
    // transition starts where a phrase starts and not wherever the press landed. The
    // grid is the deck's own, moved by hand when the analyser read the downbeat wrong.
    const auto& deckRef = decks[static_cast<size_t> (juce::jlimit (0, maxDecks - 1, deckIndex))];

    const double bpm = deckRef.getBpm();

    if (bpm <= 0.0 || ! deckRef.hasTrack())
        return 0.0;

    const double beatSeconds = 60.0 / bpm;
    const double beat = (deckRef.getPositionSeconds() - deckRef.getFirstBeatSeconds()) / beatSeconds;
    const double phrase = static_cast<double> (phraseBeatsAtomic.load (std::memory_order_relaxed));
    const double phase = static_cast<double> (deckRef.getBarPhaseBeats());

    const double next = std::floor (beat) + 1.0;

    double remainder = std::fmod (next - phase, phrase);

    if (remainder < 0.0)
        remainder += phrase;

    const double ahead = remainder < 1.0e-9 ? 0.0 : phrase - remainder;

    return next + ahead;
}

double MixEngine::samplesUntilBeat (int deckIndex, double targetBeat) const noexcept
{
    const auto& deckRef = decks[static_cast<size_t> (deckIndex)];

    const double bpm = deckRef.getBpm();

    if (bpm <= 0.0 || ! deckRef.hasTrack())
        return 0.0;

    const double beatSeconds = 60.0 / bpm;
    const double beat = (deckRef.getPositionSeconds() - deckRef.getFirstBeatSeconds()) / beatSeconds;
    const double rate = deckRef.getRate() > 0.0 ? deckRef.getRate() : 1.0;

    // The read position advances by rate x the output samples, so the samples left
    // before the target beat are the beat time divided by the rate. Without that
    // division a stretched deck steps over the beat in a single chunk and the wait
    // never resolves, which is what made the armed transition start on a timeout.
    return (targetBeat - beat) * beatSeconds * sampleRate / rate;
}

void MixEngine::beginTransition (juce::int64 sampleIndex) noexcept
{
    // The caller can name the deck the rack fades away from. Without that the rack
    // guesses from the crossfader, and when the crossfader has been left on a deck
    // that has already run out it mixes silence in for the whole transition.
    const int requested = requestedOutgoing.exchange (-1, std::memory_order_relaxed);
    int master = requested >= 0 ? requested : chooseMasterDeck();

    // A transition fades out of the deck that is playing. If the named deck is not
    // playing and the other one is, the other one is the outgoing deck, whatever
    // the crossfader or the caller said.
    if (! decks[static_cast<size_t> (master)].isPlaying()
        && decks[static_cast<size_t> (1 - master)].isPlaying())
        master = 1 - master;

    outgoing = master;
    incoming = (master == 0) ? 1 : 0;


    const double bpm = decks[static_cast<size_t> (master)].getBpm();
    transitionBpm = bpm > 0.0 ? bpm : 120.0;

    const int requestedBeats = beatsAtomic.load (std::memory_order_relaxed);
    const int phraseBeats = phraseBeatsAtomic.load (std::memory_order_relaxed);
    int beats = requestedBeats;
    bool shortened = false;

    // Both ends land on a phrase. The start already does, because the armed wait held it
    // for one; the end does when the length is a whole number of phrases, so a length
    // that is not gets snapped down to the nearest one it contains.
    if (phraseBeats > 4 && beats >= phraseBeats && beats % phraseBeats != 0)
        beats = (beats / phraseBeats) * phraseBeats;

    // The incoming deck's grid has to agree, and the case that matters is the one where
    // he has already cued it somewhere. A deck the rack starts itself begins on its own
    // downbeat, so its phrases fall exactly where the outgoing deck's do. A deck already
    // playing mid-phrase keeps its own grid, the end cannot land on a phrase of both, and
    // the transition gives up one phrase and says so rather than landing off the phrase.
    {
        const auto& incomingRef = decks[static_cast<size_t> (incoming)];
        const double nominalSeconds = requestedBeats * (60.0 / transitionBpm);
        const double remaining = incomingRef.getDurationSeconds() - incomingRef.getPositionSeconds();
        const bool parkedAtTop = incomingRef.getPositionSeconds() < 0.5;
        const bool willRestart = ! incomingRef.isPlaying()
                                 || remaining < nominalSeconds + 0.25
                                 || parkedAtTop;

        bool offPhrase = false;

        if (phraseBeats > 4 && ! willRestart && incomingRef.getBpm() > 0.0)
        {
            const double inBeatSeconds = 60.0 / incomingRef.getBpm();
            const double inBeat = (incomingRef.getPositionSeconds() - incomingRef.getFirstBeatSeconds())
                                  / inBeatSeconds;
            const double phase = static_cast<double> (incomingRef.getBarPhaseBeats());

            double remainder = std::fmod (inBeat + beats - phase, static_cast<double> (phraseBeats));

            if (remainder < 0.0)
                remainder += phraseBeats;

            offPhrase = std::min (remainder, phraseBeats - remainder) > 0.02;
        }

        if (offPhrase && beats > phraseBeats)
        {
            beats -= phraseBeats;
            shortened = true;
        }
    }

    // The handover's tail is his sixteen bars, not the one and a half seconds the rack's
    // own effects used to ring for: the outgoing kick and bass carry the mix past the
    // handover, which is what makes two tracks sound like one for a phrase.
    {
        const int tailBars = tailBarsAtomic.load (std::memory_order_relaxed);
        tailBarsActive = tailBars;
        const double barSeconds = 4.0 * (60.0 / transitionBpm);
        tailSamples = tailBars > 0 ? static_cast<int> (tailBars * barSeconds * sampleRate)
                                   : static_cast<int> (sampleRate * 1.6);
        effectTailSamples = static_cast<int> (sampleRate * 1.6);
    }

    transitionBeatsUsedAtomic.store (beats, std::memory_order_relaxed);
    shortenedAtomic.store (shortened, std::memory_order_relaxed);
    transitionSamples = std::max (1, static_cast<int> (beats * (60.0 / transitionBpm) * sampleRate));

    // The rack starts the incoming deck itself. Fading the outgoing deck out and
    // expecting the other one to be running already is what made the transition
    // sound like a fade to silence: on a fresh session the other deck is loaded
    // and stopped, and nothing ever started it.
    {
        auto& incomingDeck = decks[static_cast<size_t> (incoming)];
        auto& outgoingDeck = decks[static_cast<size_t> (outgoing)];

        if (incomingDeck.hasTrack())
        {
            // A deck that is about to run out cannot carry the handover, so it goes
            // back to its first downbeat rather than fading into silence halfway
            // through.
            const double transitionSeconds = transitionSamples / sampleRate;
            const double remaining = incomingDeck.getDurationSeconds() - incomingDeck.getPositionSeconds();

            // The rack only moves a deck it is starting itself: one sitting at the
            // top of its file, one that is stopped, or one with too little left. A
            // deck he has already cued somewhere is left exactly where his hand put
            // it.
            const bool parkedAtTop = incomingDeck.getPositionSeconds() < 0.5;

            if (! incomingDeck.isPlaying() || remaining < transitionSeconds + 0.25 || parkedAtTop)
            {
                // The handover starts on a beat of the outgoing deck. A deck started
                // from the top of the file puts its own first beat wherever its
                // lead-in ends, so the two kicks sit apart for the whole fade and the
                // mix is a beat out on any track that does not begin on the one.
                // Starting it on its own downbeat puts its bar 1 on the handover.
                double start = incomingDeck.getFirstDownbeatSeconds();

                if (start <= 0.0 || start >= incomingDeck.getDurationSeconds() - 0.05)
                    start = 0.0;

                incomingDeck.seekSeconds (start);
            }

            incomingDeck.setPlaying (true);
        }

        // And it is tempo matched, so the handover is in time rather than a drift.
        const double outBpm = outgoingDeck.getBpm();
        const double inBpm = incomingDeck.getBpm();

        if (outBpm > 0.0 && inBpm > 0.0 && std::abs (outBpm - inBpm) > 0.01)
            incomingDeck.setRate (outBpm / inBpm);
    }

    startCrossfader = crossfader.load (std::memory_order_relaxed);
    targetCrossfader = (outgoing == 0) ? 1.0f : 0.0f;

    elapsedSamples = 0;
    tailElapsedSamples = 0;
    state = TransitionState::running;
    stateAtomic.store (state, std::memory_order_relaxed);

    rack.reset();
    rack.setMode (rackModeAtomic.load (std::memory_order_relaxed));
    rack.setDepths (1.0f, 1.0f, 1.0f, 1.0f);
    rack.setModeAmount (modeAmountAtomic.load (std::memory_order_relaxed));
    staged = stagedAtomic.load (std::memory_order_relaxed);

    outgoingAtomic.store (outgoing, std::memory_order_relaxed);
    startSampleAtomic.store (sampleIndex, std::memory_order_relaxed);
    progressAtomic.store (0.0f, std::memory_order_relaxed);
}

void MixEngine::finishTransition() noexcept
{
    if (outgoing >= 0)
        decks[static_cast<size_t> (outgoing)].setPlaying (false);

    rack.reset();
    state = TransitionState::idle;
    stateAtomic.store (state, std::memory_order_relaxed);
    progressAtomic.store (0.0f, std::memory_order_relaxed);
    outgoingAtomic.store (-1, std::memory_order_relaxed);
    crossfader.store (targetCrossfader, std::memory_order_relaxed);
    effectiveCrossfader = targetCrossfader;
    outgoing = -1;
    incoming = -1;
}

void MixEngine::renderChunk (juce::AudioBuffer<float>& output, juce::AudioBuffer<float>* cue,
                             int offset, int numSamples) noexcept
{
    if (numSamples <= 0)
        return;

    float macro = 0.0f;
    float tailBusGain = 1.0f;

    if (state == TransitionState::running)
    {
        elapsedSamples += numSamples;
        const float progress = juce::jlimit (0.0f, 1.0f, static_cast<float> (elapsedSamples)
                                                            / static_cast<float> (transitionSamples));
        macro = progress;
        effectiveCrossfader = startCrossfader + (targetCrossfader - startCrossfader) * smoothstep (progress);
        progressAtomic.store (progress, std::memory_order_relaxed);

        if (elapsedSamples >= transitionSamples)
        {
            state = TransitionState::tailing;
            stateAtomic.store (state, std::memory_order_relaxed);
            tailElapsedSamples = 0;
        }
    }
    else if (state == TransitionState::tailing)
    {
        tailElapsedSamples += numSamples;
        const float tailProgress = juce::jlimit (0.0f, 1.0f, static_cast<float> (tailElapsedSamples)
                                                            / static_cast<float> (tailSamples));
        effectiveCrossfader = targetCrossfader;

        if (tailBarsActive > 0)
        {
            macro = 0.0f;
            tailBusGain = 1.0f;

            // The kick and bass hold for the whole tail and step out over its last bar, so
            // the rule's sixteen bars are sixteen bars and the handover does not end on a
            // click.
            const double tailSeconds = static_cast<double> (tailSamples) / sampleRate;
            const double lastBarSeconds = 4.0 * (60.0 / transitionBpm);
            const double heldSeconds = juce::jmax (0.0, tailSeconds - lastBarSeconds);
            const double elapsedSeconds = static_cast<double> (tailElapsedSamples) / sampleRate;

            lowTailGain = elapsedSeconds <= heldSeconds
                              ? 1.0f
                              : juce::jlimit (0.0f, 1.0f,
                                              static_cast<float> (1.0 - (elapsedSeconds - heldSeconds)
                                                                  / juce::jmax (0.05, tailSeconds - heldSeconds)));
        }
        else
        {
            // No tail bars: the rack's own effects ring out for a second and a half, which
            // is what every proof that measures a mode was written against.
            const float effectProgress = juce::jlimit (0.0f, 1.0f, static_cast<float> (tailElapsedSamples)
                                                                     / static_cast<float> (juce::jmax (1, tailSamples)));
            const float release = juce::jlimit (0.0f, 1.0f, (effectProgress - 0.1875f) / 0.8125f);
            macro = 1.0f - release;
            tailBusGain = juce::jlimit (0.0f, 1.0f, 1.0f - effectProgress);
        }
    }
    else
    {
        effectiveCrossfader = crossfader.load (std::memory_order_relaxed);
    }

    // With the crossfader switched off both decks sit at unity: the fader is out of the
    // path rather than parked in the middle, so a hand on it cannot move the mix.
    const bool crossfaderEnabled = crossfaderEnabledAtomic.load (std::memory_order_relaxed);
    const float gainA = crossfaderEnabled ? equalPowerA (effectiveCrossfader) : 1.0f;
    const float gainB = crossfaderEnabled ? equalPowerB (effectiveCrossfader) : 1.0f;

    for (int index = 0; index < activeDecks; ++index)
    {
        deckBus.clear();

        auto& d = decks[static_cast<size_t> (index)];

        // Every deck renders, even one the crossfader has faded out: skipping the
        // render freezes that deck's position, so its playhead stops, its beat grid
        // lies, and a transition waiting for its next beat waits forever.
        d.render (deckBus, numSamples);

        // PFL: the cued deck reaches the headphones post-EQ and post-trim, before
        // the channel fader and the crossfader, which is what cueing means.
        if (cue != nullptr && cueEnabled[index].load (std::memory_order_relaxed))
        {
            for (int ch = 0; ch < cue->getNumChannels(); ++ch)
                cue->addFrom (ch, offset, deckBus, juce::jmin (ch, deckBus.getNumChannels() - 1),
                              0, numSamples);
        }

        float channelGain = (index == 0) ? gainA : (index == 1 ? gainB : 0.0f);

        if (index == outgoing && state == TransitionState::tailing && tailBarsActive > 0)
        {
            // The handover is done: the crossfader has left this deck, and what carries it
            // on is its own kick and bass, nothing above them.
            rack.processTailLow (deckBus, lowTailGain);

            for (int ch = 0; ch < output.getNumChannels(); ++ch)
            {
                const int srcCh = juce::jmin (ch, deckBus.getNumChannels() - 1);
                output.addFrom (ch, offset, deckBus, srcCh, 0, numSamples);
            }

            continue;
        }

        if (index == outgoing && state == TransitionState::tailing)
            channelGain = tailBusGain;

        if (channelGain <= 0.0f && index != outgoing)
            continue;

        deckBus.applyGain (channelGain);

        if (index == outgoing && (state == TransitionState::running || state == TransitionState::tailing))
        {
            // The staged lane first, then the mode's colour on what is left of the deck:
            // the lane is the shape of the removal, the mode is what it sounds like.
            if (staged && state == TransitionState::running)
                rack.processStagesOut (deckBus, macro);

            rack.process (deckBus, macro, transitionBpm);
        }

        if (index == incoming && staged && state == TransitionState::running)
            rack.processStagesIn (deckBus, macro);

        // The deck's own echo sits inside that deck's path, after its fader and the
        // rack, so what the room hears is the deck with its effect on it. It runs on
        // silence too, which is what lets the tail ring out after the transport stops.
        const float deckFxMix = deckEchoMix[index].load (std::memory_order_relaxed);

        if (deckFxMix > 0.0001f && deckBus.getNumChannels() > 0)
        {
            auto& deckFx = deckEcho[static_cast<size_t> (index)];
            deckFx.setTempo (d.getBpm());
            deckFx.setDivision (echoDivisionAtomic.load (std::memory_order_relaxed));
            deckFx.setFeedback (echoFeedbackAtomic.load (std::memory_order_relaxed));
            deckFx.setMix (deckFxMix);

            if (deckBus.getNumChannels() > 1)
            {
                float* left = deckBus.getWritePointer (0);
                float* right = deckBus.getWritePointer (1);

                for (int i = 0; i < numSamples; ++i)
                    deckFx.processSample (left[i], right[i]);
            }
            else
            {
                float* mono = deckBus.getWritePointer (0);

                for (int i = 0; i < numSamples; ++i)
                {
                    float left = mono[i];
                    float right = left;
                    deckFx.processSample (left, right);
                    mono[i] = left;
                }
            }
        }

        for (int ch = 0; ch < output.getNumChannels(); ++ch)
        {
            const int srcCh = juce::jmin (ch, deckBus.getNumChannels() - 1);
            output.addFrom (ch, offset, deckBus, srcCh, 0, numSamples);
        }
    }

    if (state == TransitionState::tailing && tailElapsedSamples >= tailSamples)
        finishTransition();
}

void MixEngine::render (juce::AudioBuffer<float>& output, int numSamples) noexcept
{
    render (output, cueScratch, numSamples);
}

void MixEngine::render (juce::AudioBuffer<float>& output, juce::AudioBuffer<float>& cue, int numSamples) noexcept
{
    const juce::ScopedNoDenormals noDenormals;

    output.clear();

    const bool cueValid = cue.getNumChannels() > 0 && cue.getNumSamples() >= numSamples;

    if (cueValid)
        cue.clear();

    drainCommands();

    if (cancelRequest.exchange (false, std::memory_order_relaxed))
    {
        if (state != TransitionState::idle)
        {
            rack.reset();
            state = TransitionState::idle;
            stateAtomic.store (state, std::memory_order_relaxed);
            progressAtomic.store (0.0f, std::memory_order_relaxed);
            outgoing = -1;
            outgoingAtomic.store (-1, std::memory_order_relaxed);
        }
    }

    if (armRequest.exchange (false, std::memory_order_relaxed) && state == TransitionState::idle)
    {
        state = TransitionState::armed;
        armedBarAtomic.store (-1, std::memory_order_relaxed);
        armedWaitSamples = 0;
        armedStallReported = false;
        armedMaster = -1;
        armedTargetBeat = 0.0;
        stateAtomic.store (state, std::memory_order_relaxed);
    }

    int offset = 0;
    int remaining = numSamples;

    while (remaining > 0)
    {
        int chunk = remaining;

        if (state == TransitionState::armed)
        {
            // The target beat is latched once, when the press arms the rack, and the
            // wait is measured against that fixed target. A target recomputed every
            // block recedes as the deck steps past it, so the crossing never happens
            // and the rack starts on the one-second timeout instead of on a beat.
            const int master = chooseMasterDeck();

            if (master != armedMaster)
            {
                armedMaster = master;
                armedTargetBeat = phraseBeatsAtomic.load (std::memory_order_relaxed) > 4
                                      ? nextPhraseFor (master)
                                      : nextBeatFor (master);

                const auto& armedDeck = decks[static_cast<size_t> (armedMaster)];
                const double phase = static_cast<double> (armedDeck.getBarPhaseBeats());
                armedBarAtomic.store (static_cast<int> (std::floor ((armedTargetBeat - phase) / 4.0)) + 1,
                                      std::memory_order_relaxed);
            }

            const double samplesToBeat = samplesUntilBeat (armedMaster, armedTargetBeat);

            const auto& masterDeck = decks[static_cast<size_t> (armedMaster)];
            const double masterRate = masterDeck.getRate() > 0.0 ? masterDeck.getRate() : 1.0;
            const double beatSamples = masterDeck.getBpm() > 0.0
                                           ? 60.0 / masterDeck.getBpm() * sampleRate / masterRate
                                           : static_cast<double> (sampleRate);

            // The wait has to allow a whole phrase and a little, or the wait for the
            // phrase times out on every press and the fallback becomes the normal path,
            // which would put the transition back on a beat.
            const double waitBeats = std::max (4.2,
                                               static_cast<double> (phraseBeatsAtomic.load (std::memory_order_relaxed)) + 0.2);
            const int waitLimit = static_cast<int> (std::max (static_cast<double> (sampleRate),
                                                              waitBeats * beatSamples));

            chunk = juce::jlimit (1, remaining, static_cast<int> (std::floor (samplesToBeat)));
            armedWaitSamples += chunk;

            // A press has to lead to a transition. If the wait for the target beat
            // has not resolved within the limit, the rack starts anyway: a transition
            // that never starts is worse than one that starts a fraction off the beat.
            const bool waitedTooLong = armedWaitSamples > waitLimit;

            if (samplesToBeat <= 1.0 || waitedTooLong)
            {
                // A stall here means the wait for the target beat never resolved. The
                // transition starts anyway, and the numbers behind the stall are
                // printed once so the cause can be found rather than covered up.
                if (waitedTooLong && ! armedStallReported)
                {
                    armedStallReported = true;

                    const double stallBeatSeconds = masterDeck.getBpm() > 0.0
                                                        ? 60.0 / masterDeck.getBpm() : 0.0;
                    const double stallBeat = stallBeatSeconds > 0.0
                                                 ? (masterDeck.getPositionSeconds()
                                                    - masterDeck.getFirstBeatSeconds()) / stallBeatSeconds
                                                 : 0.0;

                    std::printf ("{\"armedStall\": {\"master\": %d, \"bpm\": %.2f, \"pos\": %.3f, "
                                 "\"firstBeat\": %.3f, \"playing\": %s, \"rate\": %.3f, \"crossfader\": %.3f, "
                                 "\"beat\": %.3f, \"targetBeat\": %.3f, \"samplesToBeat\": %.1f, \"waited\": %d}}\n",
                                 armedMaster, masterDeck.getBpm(), masterDeck.getPositionSeconds(),
                                 masterDeck.getFirstBeatSeconds(),
                                 masterDeck.isPlaying() ? "true" : "false",
                                 masterDeck.getRate(),
                                 crossfader.load (std::memory_order_relaxed),
                                 stallBeat, armedTargetBeat, samplesToBeat, armedWaitSamples);
                }

                armedWaitSamples = 0;
                armedMaster = -1;
                armedBarAtomic.store (-1, std::memory_order_relaxed);
                beginTransition (renderedSamples);
            }
        }

        renderChunk (output, cueValid ? &cue : nullptr, offset, chunk);
        offset += chunk;
        remaining -= chunk;
        renderedSamples += chunk;
    }

    // The echo sits on the summed master, in front of the ceiling, so its repeats
    // go through the limiter like everything else. Its time follows whichever deck
    // the mixer is listening to, which is the deck the queue is playing.
    // A tapped tempo wins over the deck's, because he tapped it on purpose.
    const double tappedTempo = echoTempoOverrideAtomic.load (std::memory_order_relaxed);
    const auto& echoDeck = decks[static_cast<size_t> (chooseMasterDeck())];
    const double echoRate = echoDeck.getRate() > 0.0 ? echoDeck.getRate() : 1.0;

    // The beat the ear hears is the file's tempo times the rate the deck plays at. An
    // echo set to the file's tempo drifts against a tempo-matched deck for the whole
    // tail: a flam on every repeat rather than a lock.
    const double echoTempo = tappedTempo > 0.0 ? tappedTempo : echoDeck.getBpm() * echoRate;

    echo.setTempo (echoTempo);
    echo.setMix (echoMixAtomic.load (std::memory_order_relaxed));
    echo.setDivision (echoDivisionAtomic.load (std::memory_order_relaxed));
    echo.setFeedback (echoFeedbackAtomic.load (std::memory_order_relaxed));

    reverb.setDecaySeconds (reverbDecayAtomic.load (std::memory_order_relaxed));
    reverb.setMix (reverbMixAtomic.load (std::memory_order_relaxed));

    if (output.getNumChannels() > 0)
    {
        float* left = output.getWritePointer (0);
        float* right = output.getNumChannels() > 1 ? output.getWritePointer (1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            float l = left[i];
            float r = right != nullptr ? right[i] : l;

            echo.processSample (l, r);
            reverb.processSample (l, r);

            left[i] = l;
            if (right != nullptr)
                right[i] = r;
        }
    }

    // The master level is applied before the ceiling, so turning it up is caught by
    // the limiter rather than pushed past it.
    const float masterGain = masterGainAtomic.load (std::memory_order_relaxed);

    if (std::abs (masterGain - 1.0f) > 1.0e-4f)
        output.applyGain (masterGain);

    // The ceiling sits on the summed master, which is the buffer both the device
    // and the recorder read.
    limiter.process (output, numSamples);

    // The headphones get their own copies of the effects, with the same settings,
    // so the tail can be auditioned without it reaching the room. The master path
    // above is untouched by this switch, which the harness checks sample for sample.
    if (cueValid && cueEffectsAtomic.load (std::memory_order_relaxed))
    {
        cueEcho.setTempo (echoTempo);
        cueEcho.setMix (echoMixAtomic.load (std::memory_order_relaxed));
        cueEcho.setDivision (echoDivisionAtomic.load (std::memory_order_relaxed));
        cueEcho.setFeedback (echoFeedbackAtomic.load (std::memory_order_relaxed));
        cueReverb.setDecaySeconds (reverbDecayAtomic.load (std::memory_order_relaxed));
        cueReverb.setMix (reverbMixAtomic.load (std::memory_order_relaxed));

        for (int channel = 0; channel < cue.getNumChannels(); ++channel)
        {
            float* samples = cue.getWritePointer (channel);

            for (int i = 0; i < numSamples; ++i)
            {
                float left = samples[i];
                float right = left;

                cueEcho.processSendSample (left, right, echoMixAtomic.load (std::memory_order_relaxed));
                cueReverb.processSendSample (left, right, reverbMixAtomic.load (std::memory_order_relaxed));
                samples[i] = left;
            }
        }
    }
    else if (cueValid)
    {
        // Switching off drops the tail rather than letting it linger.
        cueEcho.reset();
        cueReverb.reset();
    }

    masterPeakAtomic.store (output.getMagnitude (0, numSamples), std::memory_order_relaxed);

    if (cueValid)
        cuePeakAtomic.store (cue.getMagnitude (0, numSamples), std::memory_order_relaxed);

    renderedSamplesAtomic.store (renderedSamples, std::memory_order_relaxed);
    const auto& masterForEcho = decks[static_cast<size_t> (chooseMasterDeck())];
    masterBpmAtomic.store (masterForEcho.getBpm(), std::memory_order_relaxed);
    masterRateAtomic.store (masterForEcho.getRate(), std::memory_order_relaxed);

    const auto& masterDeck = decks[static_cast<size_t> (chooseMasterDeck())];
    const double bpm = masterDeck.getBpm();
    if (bpm > 0.0)
        beatPositionAtomic.store ((masterDeck.getPositionSeconds() - masterDeck.getFirstBeatSeconds()) * bpm / 60.0,
                                  std::memory_order_relaxed);
}

} // namespace blendy
