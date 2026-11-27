#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>

#include "../dsp/chord15_core.h"

class Chord15Processor : public juce::AudioProcessor
{
public:
    Chord15Processor();
    ~Chord15Processor() override = default;

    //============================================================== audio
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //============================================================== editor
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    //============================================================== meta
    const juce::String getName() const override { return "Chord15"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram.load(); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //============================================================== state
    juce::AudioProcessorValueTreeState apvts;
    std::array<std::atomic<int>, 6> lfoLedLevels {};
    std::atomic<float> gateMeter { 0.0f };

    // The boot animation belongs to the first time the editor is opened for this
    // plugin instance, not to every window open.
    std::atomic<bool> introPlayed { false };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void handleMidi (const juce::MidiBuffer& midi);
    void readParams (chord15::Params& p);

    std::atomic<int> currentProgram { 0 };
    chord15::Core core;
    juce::AudioParameterChoice* pEngine = nullptr;

    static constexpr int kNumParams = 22;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Chord15Processor)
};
