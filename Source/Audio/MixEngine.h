#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>

#include "Audio/Deck.h"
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
    int getNumActiveDecks() const noexcept { return activeDecks; }

    // ---- message thread -------------------------------------------------
    void pushCommand (const Command& command) noexcept;
    void setCrossfader (float position) noexcept;
    void setTransitionBeats (int beats) noexcept;
    void setRackMode (int mode) noexcept;
    void startTransition() noexcept;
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
    juce::int64 getRenderedSamples() const noexcept { return renderedSamplesAtomic.load (std::memory_order_relaxed); }

    // ---- audio thread ---------------------------------------------------
    void render (juce::AudioBuffer<float>& output, int numSamples) noexcept;

private:
    void drainCommands() noexcept;
    void beginTransition (juce::int64 sampleIndex) noexcept;
    void finishTransition() noexcept;
    int chooseMasterDeck() const noexcept;
    double samplesUntilNextBeat() const noexcept;
    void renderChunk (juce::AudioBuffer<float>& output, int offset, int numSamples) noexcept;

    std::array<Deck, maxDecks> decks;
    TransitionRack rack;
    juce::AudioBuffer<float> scratch;
    juce::AudioBuffer<float> deckBus;

    int activeDecks = 2;
    double sampleRate = 48000.0;
    int blockSize = 256;

    std::atomic<float> crossfader { 0.0f };
    std::atomic<int> beatsAtomic { 8 };
    std::atomic<int> rackModeAtomic { 0 };
    std::atomic<TransitionState> stateAtomic { TransitionState::idle };
    std::atomic<float> progressAtomic { 0.0f };
    std::atomic<int> outgoingAtomic { -1 };
    std::atomic<double> masterBpmAtomic { 0.0 };
    std::atomic<double> beatPositionAtomic { 0.0 };
    std::atomic<juce::int64> startSampleAtomic { -1 };
    std::atomic<juce::int64> renderedSamplesAtomic { 0 };

    std::atomic<bool> armRequest { false };
    std::atomic<bool> cancelRequest { false };

    juce::AbstractFifo commandFifo { commandCapacity };
    std::array<Command, commandCapacity> commands {};

    // audio-thread state
    TransitionState state = TransitionState::idle;
    int outgoing = -1;
    int incoming = -1;
    juce::int64 renderedSamples = 0;
    int elapsedSamples = 0;
    int transitionSamples = 1;
    int tailElapsedSamples = 0;
    int tailSamples = 1;
    float startCrossfader = 0.0f;
    float targetCrossfader = 1.0f;
    double transitionBpm = 120.0;
    float effectiveCrossfader = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixEngine)
};

} // namespace blendy
