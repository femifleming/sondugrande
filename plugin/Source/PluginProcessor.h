// Sondugrande as a plug-in (VST3, CLAP): the application's trajectories, grains and space inside a DAW.
// Part of Sondugrande, a derivative of SoundGrain (Olivier Belanger), GPL version 3 or later.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Engine.h"
#include "Shapes.h"

class SondugrandeProcessor : public juce::AudioProcessor
{
public:
    SondugrandeProcessor();
    ~SondugrandeProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Sondugrande"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // the trajectories, edited by the window (under the lock); the engine takes a copy when they change
    using Trajectories = std::array<sdg::Trajectory, sdg::kMaxStreams>;
    template <typename F> void edit (F&& f)
    {
        { const juce::SpinLock::ScopedLockType sl (trajLock); f (trajectories); }
        trajVersion.fetch_add (1);
    }
    Trajectories snapshot() const { const juce::SpinLock::ScopedLockType sl (trajLock); return trajectories; }
    int version() const noexcept { return trajVersion.load(); }

    sdg::Engine engine;
    int outputs() const noexcept { return numOutNow.load(); }
    sdg::Settings readSettings() const;

private:
    static BusesProperties buses();
    Trajectories trajectories;
    mutable juce::SpinLock trajLock;
    std::atomic<int> trajVersion { 1 };
    int trajSeen = 0;
    std::atomic<int> numOutNow { 2 };

    // the engine's fixed blocks: input gathered, output given back kBlock samples later
    std::vector<float> fifoIn;
    std::array<std::vector<float>, sdg::ambi::kCh> fifoOut;
    int fifoPos = 0;
    double sr = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SondugrandeProcessor)
};
