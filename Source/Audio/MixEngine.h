#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

#include "Audio/Deck.h"
#include "Audio/DeckEcho.h"
#include "Audio/MasterReverb.h"
#include "Audio/MasterLimiter.h"
#include "Audio/TransitionRack.h"

namespace blendy
{

/**
    Two decks now, four slots for later, one crossfader, one beat clock and the
    transition state machine that wraps the vendored rack.

    The message thread talks to the audio thread through atomics and one SPSC
    command ring. The audio thread publishes telemetry through atomics. Nothing
    in render() allocates, locks, frees or logs.
*/
class MixEngine
{
public:
    static constexpr int maxDecks = 4;
    static constexpr int commandCapacity = 256;

    enum class TransitionState { idle, armed, running, tailing };

    enum class CommandType { loadDeck, ejectDeck, seekDeck, armTransition, cancelTransition, setBeats, setRackMode };

    struct Command
    {
        CommandType type = CommandType::cancelTransition;
        int deck = 0;
        double value = 0.0;
    };

    MixEngine() = default;

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    Deck& deck (int index) noexcept { return decks[static_cast<size_t> (juce::jlimit (0, maxDecks - 1, index))]; }
    /** The same deck, for a read-only question: what it holds, its tempo, its level. */
    const Deck& deck (int index) const noexcept { return decks[static_cast<size_t> (juce::jlimit (0, maxDecks - 1, index))]; }
    int getNumActiveDecks() const noexcept { return activeDecks; }

    // ---- message thread -------------------------------------------------
    void pushCommand (const Command& command) noexcept;
    void setCrossfader (float position) noexcept;

    // ---- cue (PFL) ------------------------------------------------------
    void setDeckCue (int deck, bool on) noexcept;
    bool isDeckCue (int deck) const noexcept;
    void setCueMix (float mix) noexcept;            // 0 = cue only, 1 = master only
    void setMasterGain (float gain) noexcept;       // the master level control
    float getCueMix() const noexcept { return cueMixAtomic.load (std::memory_order_relaxed); }
    void setPhonesLevelDb (float db) noexcept;
    float getPhonesLevelDb() const noexcept { return phonesDbAtomic.load (std::memory_order_relaxed); }
    void setSplitOutput (bool on) noexcept { splitAtomic.store (on, std::memory_order_relaxed); }

    /** Takes the crossfader out of the path: both decks play at unity whatever the fader
        says. A DJ who mixes with the channel faders does not want a second fader in the
        way, and a fader that is not being used should not be able to move the mix. */
    void setCrossfaderEnabled (bool on) noexcept { crossfaderEnabledAtomic.store (on, std::memory_order_relaxed); }
    bool isCrossfaderEnabled() const noexcept { return crossfaderEnabledAtomic.load (std::memory_order_relaxed); }
    bool isSplitOutput() const noexcept { return splitAtomic.load (std::memory_order_relaxed); }

    /** Which pair of the device's outputs carries what, numbered from zero: pair 0 is
        outputs 1 and 2. Four or more outputs is the ordinary way a DJ hears the master in
        the room and the cue in the headphones at once. */
    void setOutputPairs (int masterPairToUse, int cuePairToUse) noexcept
    {
        masterPairAtomic.store (juce::jmax (0, masterPairToUse), std::memory_order_relaxed);
        cuePairAtomic.store (juce::jmax (0, cuePairToUse), std::memory_order_relaxed);
    }

    int getMasterOutputPair() const noexcept { return masterPairAtomic.load (std::memory_order_relaxed); }
    int getCueOutputPair() const noexcept { return cuePairAtomic.load (std::memory_order_relaxed); }
    bool isAnyDeckCued() const noexcept
    {
        for (const auto& flag : cueEnabled)
            if (flag.load (std::memory_order_relaxed))
                return true;

        return false;
    }
    float getMasterPeak() const noexcept { return masterPeakAtomic.load (std::memory_order_relaxed); }

    // ---- master echo ----------------------------------------------------
    void setEchoMix (float mix) noexcept { echoMixAtomic.store (mix, std::memory_order_relaxed); }
    float getEchoMix() const noexcept { return echoMixAtomic.load (std::memory_order_relaxed); }
    void setEchoDivision (int division) noexcept { echoDivisionAtomic.store (division, std::memory_order_relaxed); }
    int getEchoDivision() const noexcept { return echoDivisionAtomic.load (std::memory_order_relaxed); }
    void setEchoFeedback (float feedback) noexcept { echoFeedbackAtomic.store (feedback, std::memory_order_relaxed); }
    float getEchoFeedback() const noexcept { return echoFeedbackAtomic.load (std::memory_order_relaxed); }
    /** The delay the echo is running at right now, computed from the published
        tempo and division rather than read out of the audio thread's state. */
    double getEchoDelaySeconds() const noexcept
    {
        // A tapped tempo wins here too, or the readout would say one thing and the
        // echo would do another.
        const double tapped = echoTempoOverrideAtomic.load (std::memory_order_relaxed);
        const double rate = masterRateAtomic.load (std::memory_order_relaxed);
        const double bpm = tapped > 0.0 ? tapped
                                        : masterBpmAtomic.load (std::memory_order_relaxed)
                                              * (rate > 0.0 ? rate : 1.0);

        if (bpm <= 0.0)
            return 0.0;

        return DeckEcho::beatsForDivision (echoDivisionAtomic.load (std::memory_order_relaxed)) * 60.0 / bpm;
    }

    // ---- master reverb ---------------------------------------------------
    void setReverbDecay (float seconds) noexcept { reverbDecayAtomic.store (seconds, std::memory_order_relaxed); }
    float getReverbDecay() const noexcept { return reverbDecayAtomic.load (std::memory_order_relaxed); }
    void setReverbMix (float mix) noexcept { reverbMixAtomic.store (mix, std::memory_order_relaxed); }
    float getReverbMix() const noexcept { return reverbMixAtomic.load (std::memory_order_relaxed); }

    /** A tempo he tapped, which overrides the deck's tempo for the echo until it is
        cleared. Zero means follow the master deck. */
    void setEchoTempoOverride (double bpm) noexcept
    {
        echoTempoOverrideAtomic.store (bpm > 0.0 ? bpm : 0.0, std::memory_order_relaxed);
    }
    double getEchoTempoOverride() const noexcept { return echoTempoOverrideAtomic.load (std::memory_order_relaxed); }

    // ---- effects in the headphones ---------------------------------------
    /** When on, the cued signal carries the same echo and reverb the master does,
        so the tail can be heard before the room hears it. The master path is not
        touched either way. */
    /** A deck's own echo, in that deck's signal path: the room keeps the mix, this
        is the effect a performer works on one deck at a time. */
    void setDeckEchoMix (int deck, float mix) noexcept;
    float getDeckEchoMix (int deck) const noexcept;
    void setCueEffectsEnabled (bool on) noexcept { cueEffectsAtomic.store (on, std::memory_order_relaxed); }
    bool isCueEffectsEnabled() const noexcept { return cueEffectsAtomic.load (std::memory_order_relaxed); }

    // ---- master limiter -------------------------------------------------
    void setLimiterEnabled (bool on) noexcept { limiter.setEnabled (on); }
    bool isLimiterEnabled() const noexcept { return limiter.isEnabled(); }
    float getLimiterReductionDb() const noexcept { return limiter.getGainReductionDb(); }
    float getLimiterPeakReductionDb() const noexcept { return limiter.getPeakReductionDb(); }
    float getCuePeak() const noexcept { return cuePeakAtomic.load (std::memory_order_relaxed); }
    void setTransitionBeats (int beats) noexcept;

    /** The phrase the transition aligns to, in beats. Sixteen bars is his unit: the start
        waits for the outgoing deck's next phrase and the length is a whole number of
        phrases, so both ends land on one. The engine's default is the bar, so a proof
        that measures the rack is not made to wait sixteen bars for its start. */
    void setPhraseBeats (int beats) noexcept
    {
        phraseBeatsAtomic.store (juce::jlimit (4, 256, beats), std::memory_order_relaxed);
    }
    int getPhraseBeats() const noexcept { return phraseBeatsAtomic.load (std::memory_order_relaxed); }

    /** The bar the armed transition is waiting for, numbered from the track's first
        downbeat, so the faceplate can say what it is waiting for. -1 when not armed. */
    int getArmedStartBar() const noexcept { return armedBarAtomic.load (std::memory_order_relaxed); }

    /** The length the last transition actually ran, in beats: shorter than the request
        when the incoming deck's grid could not agree with the outgoing one. */
    int getTransitionBeatsUsed() const noexcept { return transitionBeatsUsedAtomic.load (std::memory_order_relaxed); }
    bool wasShortenedByPhrase() const noexcept { return shortenedAtomic.load (std::memory_order_relaxed); }

    /** Staged element removal: the outgoing deck loses kick, bass, mids and highs one
        after another, and the incoming deck gains them back in the reverse order. */
    void setStagedRemoval (bool on) noexcept { stagedAtomic.store (on, std::memory_order_relaxed); }
    bool isStagedRemoval() const noexcept { return stagedAtomic.load (std::memory_order_relaxed); }

    /** How long the outgoing deck's kick and bass keep playing after the handover, in
        bars. His rule is sixteen. */
    void setTailBars (int bars) noexcept { tailBarsAtomic.store (juce::jlimit (0, 64, bars), std::memory_order_relaxed); }
    int getTailBars() const noexcept { return tailBarsAtomic.load (std::memory_order_relaxed); }

    /** How much of the rack mode's own macro is applied, 0 to 1. */
    void setModeAmount (float amount) noexcept { modeAmountAtomic.store (juce::jlimit (0.0f, 1.0f, amount), std::memory_order_relaxed); }

    void setRackMode (int mode) noexcept;
    void startTransition() noexcept;
    /** Start a transition that fades away from this deck, whatever the crossfader says. */
    void startTransitionFrom (int deck) noexcept;
    void cancelTransition() noexcept;

    // ---- telemetry ------------------------------------------------------
    float getCrossfader() const noexcept { return crossfader.load (std::memory_order_relaxed); }
    TransitionState getTransitionState() const noexcept { return stateAtomic.load (std::memory_order_relaxed); }
    float getTransitionProgress() const noexcept { return progressAtomic.load (std::memory_order_relaxed); }
    int getTransitionBeats() const noexcept { return beatsAtomic.load (std::memory_order_relaxed); }
    int getRackMode() const noexcept { return rackModeAtomic.load (std::memory_order_relaxed); }
    int getOutgoingDeck() const noexcept { return outgoingAtomic.load (std::memory_order_relaxed); }
    double getMasterBpm() const noexcept { return masterBpmAtomic.load (std::memory_order_relaxed); }
    double getBeatPosition() const noexcept { return beatPositionAtomic.load (std::memory_order_relaxed); }
    juce::int64 getTransitionStartSample() const noexcept { return startSampleAtomic.load (std::memory_order_relaxed); }

    /** Forget the last transition's start, so a fresh case cannot inherit it. */
    void clearTransitionStart() noexcept { startSampleAtomic.store (-1, std::memory_order_relaxed); }
    juce::int64 getRenderedSamples() const noexcept { return renderedSamplesAtomic.load (std::memory_order_relaxed); }

    // ---- audio thread ---------------------------------------------------
    void render (juce::AudioBuffer<float>& output, int numSamples) noexcept;

    /** Master plus the headphone bus, which is what the device needs. */
    void render (juce::AudioBuffer<float>& master, juce::AudioBuffer<float>& cue, int numSamples) noexcept;

    /** Builds the headphone pair from the master and cue buses: with split on,
        master goes left and the cue mix right, for a machine with one stereo
        output and no second interface. */
    static void routePhones (const juce::AudioBuffer<float>& master, const juce::AudioBuffer<float>& cue,
                             juce::AudioBuffer<float>& phones, float cueMix, float phonesGain,
                             bool split, bool cueActive, int numSamples) noexcept;

    /** Writes the two buses into the device's own channels: the master on its output
        pair, the cue on its own pair when the device has four or more outputs, and the
        split share of a single pair when it has two. Pairs are numbered from zero, so
        pair 0 is outputs 1 and 2 and pair 1 is outputs 3 and 4. */
    static void writeToDevice (juce::AudioBuffer<float>& device, int startSample,
                               const juce::AudioBuffer<float>& master,
                               const juce::AudioBuffer<float>& phones,
                               int masterPair, int cuePair, bool split,
                               bool cueOnAnotherDevice = false) noexcept;

private:
    void drainCommands() noexcept;
    void beginTransition (juce::int64 sampleIndex) noexcept;
    void finishTransition() noexcept;
    int chooseMasterDeck() const noexcept;

    std::atomic<float> masterGainAtomic { 1.0f };
    double nextBeatFor (int deckIndex) const noexcept;
    double nextPhraseFor (int deckIndex) const noexcept;
    double samplesUntilBeat (int deckIndex, double targetBeat) const noexcept;
    void renderChunk (juce::AudioBuffer<float>& output, juce::AudioBuffer<float>* cue,
                      int offset, int numSamples) noexcept;

    std::array<Deck, maxDecks> decks;
    TransitionRack rack;
    MasterLimiter limiter;
    DeckEcho echo;
    MasterReverb reverb;
    DeckEcho cueEcho;
    MasterReverb cueReverb;
    juce::AudioBuffer<float> scratch;
    juce::AudioBuffer<float> deckBus;

    int activeDecks = 2;
    double sampleRate = 48000.0;
    int blockSize = 256;

    std::atomic<float> crossfader { 0.0f };
    std::atomic<bool> cueEnabled[maxDecks] { { false }, { false }, { false }, { false } };
    std::atomic<float> deckEchoMix[maxDecks] { { 0.0f }, { 0.0f }, { 0.0f }, { 0.0f } };
    std::array<DeckEcho, maxDecks> deckEcho;
    std::atomic<float> cueMixAtomic { 0.0f };
    std::atomic<float> phonesDbAtomic { 0.0f };
    std::atomic<bool> splitAtomic { true };
    std::atomic<bool> crossfaderEnabledAtomic { true };
    std::atomic<int> masterPairAtomic { 0 };
    std::atomic<int> cuePairAtomic { 1 };
    std::atomic<float> masterPeakAtomic { 0.0f };
    std::atomic<float> cuePeakAtomic { 0.0f };
    juce::AudioBuffer<float> cueScratch;
    std::atomic<int> beatsAtomic { 8 };
    std::atomic<int> phraseBeatsAtomic { 4 };
    std::atomic<int> armedBarAtomic { -1 };
    std::atomic<int> transitionBeatsUsedAtomic { 0 };
    std::atomic<bool> shortenedAtomic { false };
    std::atomic<bool> stagedAtomic { true };
    std::atomic<float> modeAmountAtomic { 1.0f };
    std::atomic<int> tailBarsAtomic { 16 };
    std::atomic<int> rackModeAtomic { 0 };
    std::atomic<TransitionState> stateAtomic { TransitionState::idle };
    std::atomic<float> progressAtomic { 0.0f };
    std::atomic<int> outgoingAtomic { -1 };
    std::atomic<double> masterBpmAtomic { 0.0 };
    std::atomic<double> masterRateAtomic { 1.0 };
    std::atomic<float> echoMixAtomic { 0.0f };
    std::atomic<int> echoDivisionAtomic { 1 };
    std::atomic<float> echoFeedbackAtomic { 0.45f };
    std::atomic<float> reverbDecayAtomic { 1.8f };
    std::atomic<float> reverbMixAtomic { 0.0f };
    std::atomic<bool> cueEffectsAtomic { false };
    std::atomic<double> echoTempoOverrideAtomic { 0.0 };
    std::atomic<double> beatPositionAtomic { 0.0 };
    std::atomic<juce::int64> startSampleAtomic { -1 };
    std::atomic<juce::int64> renderedSamplesAtomic { 0 };

    std::atomic<bool> armRequest { false };
    std::atomic<int> requestedOutgoing { -1 };
    std::atomic<bool> cancelRequest { false };

    juce::AbstractFifo commandFifo { commandCapacity };
    std::array<Command, commandCapacity> commands {};

    // audio-thread state
    TransitionState state = TransitionState::idle;
    bool staged = true;
    int outgoing = -1;
    int armedWaitSamples = 0;
    bool armedStallReported = false;
    int armedMaster = -1;
    double armedTargetBeat = 0.0;
    int incoming = -1;
    juce::int64 renderedSamples = 0;
    int elapsedSamples = 0;
    int transitionSamples = 1;
    int tailElapsedSamples = 0;
    int tailSamples = 1;
    int effectTailSamples = 1;
    int tailBarsActive = 0;
    float lowTailGain = 1.0f;
    float startCrossfader = 0.0f;
    float targetCrossfader = 1.0f;
    double transitionBpm = 120.0;
    float effectiveCrossfader = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixEngine)
};

} // namespace blendy
