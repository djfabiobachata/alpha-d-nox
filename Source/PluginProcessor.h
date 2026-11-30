// Alpha D-NOX - audio processor.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "dsp/DnoxEngine.h"
#include "app/AppSession.h"

#include <array>
#include <atomic>
#include <functional>
#include <thread>

class AlphaDnoxProcessor final : public juce::AudioProcessor
{
public:
    AlphaDnoxProcessor();
    ~AlphaDnoxProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;

    enum class EngineState { loading, ready, failed };
    EngineState getEngineState() const noexcept { return engineState.load(); }

    struct Meters
    {
        std::atomic<float> inRms { 0 }, outRms { 0 }, inPeak { 0 }, outPeak { 0 };
        std::atomic<float> removedRms { 0 }, lsnr { 0 };
        std::atomic<bool> neuralActive { false };
        std::atomic<int> clicks { 0 }, humHz { 50 }, recoveries { 0 };
    } meters;

    /** Activity history for the scope: one entry per kHistoryHop samples. */
    static constexpr int kHistorySize = 1024;
    static constexpr int kHistoryHop = 256;
    std::array<std::atomic<float>, kHistorySize> histOut {}, histRemoved {};
    std::atomic<int> histWrite { 0 };

    double getCurrentSampleRate() const noexcept { return currentRate.load(); }

    //==============================================================================
    // Stand-alone app (FILE / LIVE input, export). Null inside a DAW.
    dnox::app::AppSession* getSession() noexcept { return session.get(); }
    bool isStandaloneApp() const noexcept { return session != nullptr; }
    void enableAppSession();                         // used by the stand-alone wrapper / dev tools
    dnox::EngineParams makeEngineParams() const;
    std::unique_ptr<dnox::NeuralSet> createOfflineNeuralSet (int channels);
    int getCurrentLatency() const noexcept { return currentLatency.load(); }

private:
    void startEngineLoader();
    void maintainEngine();

    struct MaintenanceTimer final : juce::Timer
    {
        std::function<void()> onTick;
        void timerCallback() override { if (onTick) onTick(); }
    } maintenance;
    void pushHistory (const float* out, const float* removed, int n);

    dnox::DnoxEngine engine;
    std::unique_ptr<dnox::app::AppSession> session;
    std::unique_ptr<dnox::NeuralSet> neuralOwned;
    std::atomic<dnox::NeuralSet*> neural { nullptr };
    std::atomic<EngineState> engineState { EngineState::loading };
    std::thread loader;

    std::atomic<float>* pAmount = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pCharacter = nullptr;
    std::atomic<float>* pListen = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pBypass = nullptr;
    std::atomic<float>* pSource = nullptr;
    std::atomic<float>* pDehiss = nullptr;
    std::atomic<float>* pDeclick = nullptr;
    std::atomic<float>* pDehum = nullptr;
    std::array<std::atomic<float>*, 5> pBands {};
    std::array<std::atomic<float>*, 4> pXovers {};
    juce::AudioProcessorParameter* bypassParam = nullptr;

    int currentProgram = 0;
    std::atomic<double> currentRate { 44100.0 };
    std::atomic<int> currentLatency { 0 };

    float histAccOut = 0, histAccRem = 0;
    int histCount = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlphaDnoxProcessor)
};
