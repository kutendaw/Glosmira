// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// JUCE adapter around the shared engine. The plug-in is this class; Glosmira owns one too.
#pragma once
#include "Steps.h"
#include "engine/VocalEngine.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace vfapp
{
class Processor : public juce::AudioProcessor, private juce::AsyncUpdater, private juce::AudioProcessorValueTreeState::Listener
{
public:
    explicit Processor (bool withFun = true);                // the joke module exists only in Glosmira
    ~Processor() override;

    juce::AudioProcessorValueTreeState state;
    vf::VocalEngine engine;

    juce::RangedAudioParameter& param (vf::P p) const { return *params[(size_t) p]; }
    bool has (vf::P p) const { return raw[(size_t) p] != nullptr; }
    float value (vf::P p) const { return has (p) ? raw[(size_t) p]->load() : vf::spec (p).def; }
    void setValue (vf::P p, float v);                       // message thread, notifies the host
    double currentRate() const noexcept { return rate.load(); }

    /** Direct stereo entry used by Glosmira. */
    void processStereo (float* l, float* r, int n, double bpm, bool forceBypass = false) noexcept;

    Steps steps { *this };                            // undo and redo
    juce::String presetName;                                // shown in the UI, stored with the state

    const juce::String getName() const override { return "Glosmira"; }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    void reset() override { engine.reset(); }
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock; using juce::AudioProcessor::processBlockBypassed;
    juce::AudioProcessorParameter* getBypassParameter() const override { return params[(size_t) vf::P::bypass]; }
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout (bool withFun);
    void run (juce::AudioBuffer<float>&, bool bypassed);
    void parameterChanged (const juce::String&, float) override { triggerAsyncUpdate(); }
    void handleAsyncUpdate() override;

    std::array<juce::RangedAudioParameter*, (size_t) vf::numParams> params {};
    std::array<std::atomic<float>*, (size_t) vf::numParams> raw {};
    vf::ParamValues values; std::vector<float> second; std::atomic<double> rate { 0 };
};
juce::String formatValue (const vf::ParamSpec&, float value, bool localised);
}
