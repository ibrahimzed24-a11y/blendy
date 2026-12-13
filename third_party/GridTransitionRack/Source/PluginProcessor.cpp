#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

GridTransitionAudioProcessor::GridTransitionAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout GridTransitionAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "macro", "Macro", juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.0f));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "mode", "Transition Mode",
        juce::StringArray { "Filter Wash", "Echo Out", "Tape Drop", "Bass Swap", "Club Tension" }, 0));

    params.push_back (std::make_unique<juce::AudioParameterChoice> (
        "gridBeats", "Grid Beats", juce::StringArray { "4 Beats", "8 Beats", "16 Beats" }, 1));

    params.push_back (std::make_unique<juce::AudioParameterBool> (
        "tapeStop", "Tape Stop", false));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "filterDepth", "Filter Depth", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "delayDepth", "Delay Depth", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "reverbDepth", "Reverb Depth", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    params.push_back (std::make_unique<juce::AudioParameterFloat> (
        "widthDepth", "Width Depth", juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    return { params.begin(), params.end() };
}

void GridTransitionAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32> (samplesPerBlock);
    spec.numChannels = static_cast<juce::uint32> (getTotalNumOutputChannels());

    transportSync.prepare (sampleRate);
    djFilter.prepare (spec);
    stereoWidth.prepare (spec);
    beatDelay.prepare (spec);
    washReverb.prepare (spec);
    tapeStop.prepare (spec);
}

void GridTransitionAudioProcessor::releaseResources()
{
    transportSync.reset();
    djFilter.reset();
    stereoWidth.reset();
    beatDelay.reset();
    washReverb.reset();
    tapeStop.reset();
}

bool GridTransitionAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
        && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}

void GridTransitionAudioProcessor::requestQuantizedTrigger() noexcept
{
    pendingTriggerRequest.store (true, std::memory_order_relaxed);
}

void GridTransitionAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const int gridIdx = static_cast<int> (apvts.getRawParameterValue ("gridBeats")->load());
    const int gridBeats = (gridIdx == 0) ? 4 : (gridIdx == 1 ? 8 : 16);

    // Trigger via UI button or any MIDI Note-On
    bool shouldTrigger = pendingTriggerRequest.exchange (false, std::memory_order_relaxed);
    for (const auto metadata : midiMessages)
    {
        if (metadata.getMessage().isNoteOn())
        {
            shouldTrigger = true;
            break;
        }
    }

    if (shouldTrigger)
        transportSync.requestAutoTrigger (gridBeats);

    const auto snap = transportSync.processBlock (getPlayHead(), buffer.getNumSamples());

    const float manualMacro = apvts.getRawParameterValue ("macro")->load();
    const float effectiveMacro = snap.autoActive ? std::max (manualMacro, snap.autoProgress) : manualMacro;

    const auto mode = static_cast<ry::engine::TransitionMode> (
        static_cast<int> (apvts.getRawParameterValue ("mode")->load()));
    const float fDepth = apvts.getRawParameterValue ("filterDepth")->load();
    const float dDepth = apvts.getRawParameterValue ("delayDepth")->load();
    const float rDepth = apvts.getRawParameterValue ("reverbDepth")->load();
    const float wDepth = apvts.getRawParameterValue ("widthDepth")->load();
    const bool manualTape = apvts.getRawParameterValue ("tapeStop")->load() > 0.5f;

    const auto targets = ry::engine::MacroCurveMapper::evaluate (
        effectiveMacro, mode, fDepth, dDepth, rDepth, wDepth, manualTape);

    djFilter.setTargets (targets.hpfCutoffHz, targets.lpfCutoffHz, targets.filterResonance);
    stereoWidth.setTarget (targets.stereoWidth, targets.monoBass);
    beatDelay.setTargets (snap.bpm, targets.delaySubdivision, targets.delayWet, targets.delayFeedback);
    washReverb.setTarget (targets.reverbWet);
    tapeStop.setEngaged (targets.tapeStopEngaged, snap.bpm);

    // Signal Chain
    djFilter.process (buffer);
    stereoWidth.process (buffer);
    beatDelay.process (buffer);
    washReverb.process (buffer);
    tapeStop.process (buffer);

    // Soft safety ceiling on master output
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
    {
        float* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            data[i] = std::tanh (data[i]);
    }

    uiMacroProgress.store (effectiveMacro, std::memory_order_relaxed);
    uiCurrentBpm.store (snap.bpm, std::memory_order_relaxed);
    uiAutoActive.store (snap.autoActive, std::memory_order_relaxed);
    uiWaitingQuantize.store (snap.waitingForQuantize, std::memory_order_relaxed);
}

void GridTransitionAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void GridTransitionAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState (getXmlFromBinary (data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xmlState));
}

juce::AudioProcessorEditor* GridTransitionAudioProcessor::createEditor()
{
    return new GridTransitionAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new GridTransitionAudioProcessor();
}
