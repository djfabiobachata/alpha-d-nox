// Alpha D-NOX - audio processor implementation.
#include "PluginProcessor.h"
#include "Parameters.h"
#include "PluginEditor.h"

#include "dnox_df.h"

#include <mutex>

namespace
{
/** One DeepFilterNet3 instance seen through the engine's NeuralChannel interface.
    Self-healing: if the engine reports invalid output, the instance is swapped (on the
    audio thread, lock- and allocation-free) for a fresh spare prepared in the background. */
class DfChannel final : public dnox::NeuralChannel
{
public:
    DfChannel (DnoxDf* s, DnoxDf* sp) : st (s) { spare.store (sp); }
    ~DfChannel() override
    {
        dnox_df_free (st);
        dnox_df_free (spare.exchange (nullptr));
        dnox_df_free (trash.exchange (nullptr));
    }

    bool processFrame (const float* in, float* out, float& lsnr) override
    {
        if (resetRequested.load (std::memory_order_relaxed) && trash.load (std::memory_order_acquire) == nullptr)
        {
            if (DnoxDf* fresh = spare.exchange (nullptr, std::memory_order_acq_rel))
            {
                trash.store (st, std::memory_order_release);  // freed later by maintain()
                st = fresh;
                dnox_df_set_character (st, focus ? 1 : 0);
                resetRequested.store (false, std::memory_order_relaxed);
                resets.fetch_add (1, std::memory_order_relaxed);
            }
        }
        return dnox_df_process (st, in, out, &lsnr) == 0;
    }
    void setCharacter (bool f) override
    {
        focus = f;
        dnox_df_set_character (st, f ? 1 : 0);
    }
    void requestReset() override { resetRequested.store (true, std::memory_order_relaxed); }

    /** Background/message thread: frees replaced instances, keeps a spare ready. */
    template <typename MakeFn>
    void maintain (MakeFn&& make)
    {
        dnox_df_free (trash.exchange (nullptr, std::memory_order_acq_rel));
        if (spare.load (std::memory_order_acquire) == nullptr)
        {
            DnoxDf* s = make();
            DnoxDf* expected = nullptr;
            if (s != nullptr && ! spare.compare_exchange_strong (expected, s))
                dnox_df_free (s);
        }
    }

    std::atomic<int> resets { 0 };

private:
    DnoxDf* st;
    std::atomic<DnoxDf*> spare { nullptr };
    std::atomic<DnoxDf*> trash { nullptr };
    std::atomic<bool> resetRequested { false };
    bool focus = false;
};

/** The model is parsed/optimised once per process and cloned for every channel of
    every plugin instance (cloning is fast and needs no file access). */
struct ModelCache
{
    ~ModelCache()
    {
        if (proto != nullptr)
            dnox_df_free (proto);
    }

    DnoxDf* makeInstance()
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (proto == nullptr && ! failed)
        {
            proto = dnox_df_create();
            failed = proto == nullptr;
        }
        return proto != nullptr ? dnox_df_clone (proto) : nullptr;
    }

    std::mutex mutex;
    DnoxDf* proto = nullptr;
    bool failed = false;
};
} // namespace

//==============================================================================
AlphaDnoxProcessor::AlphaDnoxProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "ALPHA_DNOX", dnox::params::createLayout())
{
    using namespace dnox::params;
    pAmount = apvts.getRawParameterValue (amount);
    pMode = apvts.getRawParameterValue (mode);
    pCharacter = apvts.getRawParameterValue (character);
    pListen = apvts.getRawParameterValue (listen);
    pOutput = apvts.getRawParameterValue (output);
    pBypass = apvts.getRawParameterValue (bypass);
    pSource = apvts.getRawParameterValue (source);
    pDehiss = apvts.getRawParameterValue (dehiss);
    pDeclick = apvts.getRawParameterValue (declick);
    pDehum = apvts.getRawParameterValue (dehum);
    for (int i = 0; i < kNumBands; ++i)
        pBands[(size_t) i] = apvts.getRawParameterValue (band (i));
    for (int i = 0; i < kNumXovers; ++i)
        pXovers[(size_t) i] = apvts.getRawParameterValue (xover (i));
    bypassParam = apvts.getParameter (bypass);

    if (wrapperType == wrapperType_Standalone)
        enableAppSession();

    startEngineLoader();
    maintenance.onTick = [this] { maintainEngine(); };
    maintenance.startTimer (1000);
}

AlphaDnoxProcessor::~AlphaDnoxProcessor()
{
    maintenance.stopTimer();
    session.reset();
    if (loader.joinable())
        loader.join();
    neural.store (nullptr);
    neuralOwned.reset();
}

void AlphaDnoxProcessor::startEngineLoader()
{
    loader = std::thread ([this]
    {
        juce::Thread::setCurrentThreadName ("Alpha D-NOX model loader");
        juce::SharedResourcePointer<ModelCache> cache;

        auto set = std::make_unique<dnox::NeuralSet>();
        for (auto& ch : set->channels)
        {
            DnoxDf* s = cache->makeInstance();
            if (s == nullptr)
            {
                engineState.store (EngineState::failed);
                return;
            }
            ch = std::make_unique<DfChannel> (s, cache->makeInstance());
        }
        neuralOwned = std::move (set);
        neural.store (neuralOwned.get(), std::memory_order_release);
        engineState.store (EngineState::ready);
    });
}

void AlphaDnoxProcessor::enableAppSession()
{
    if (session == nullptr)
        session = std::make_unique<dnox::app::AppSession>();
}

std::unique_ptr<dnox::NeuralSet> AlphaDnoxProcessor::createOfflineNeuralSet (int channels)
{
    juce::SharedResourcePointer<ModelCache> cache;
    auto set = std::make_unique<dnox::NeuralSet>();
    for (int c = 0; c < juce::jmin (channels, dnox::kMaxChannels); ++c)
    {
        DnoxDf* s = cache->makeInstance();
        if (s == nullptr)
            return nullptr;
        set->channels[(size_t) c] = std::make_unique<DfChannel> (s, nullptr);
    }
    return set;
}

dnox::EngineParams AlphaDnoxProcessor::makeEngineParams() const
{
    dnox::EngineParams p;
    p.amount = pAmount->load() * 0.01f;
    p.multiband = pMode->load() > 0.5f;
    p.focus = pCharacter->load() > 0.5f;
    p.noiseOnly = pListen->load() > 0.5f;
    p.outputGain = juce::Decibels::decibelsToGain (pOutput->load());
    p.bypass = pBypass->load() > 0.5f;
    p.music = pSource->load() > 0.5f;
    p.dehiss = pDehiss->load() > 0.5f;
    p.declick = pDeclick->load() > 0.5f;
    p.dehum = pDehum->load() > 0.5f;
    for (size_t i = 0; i < 5; ++i)
        p.bandAmount[i] = pBands[i]->load() * 0.01f;
    for (size_t i = 0; i < 4; ++i)
        p.crossoverHz[i] = pXovers[i]->load();
    return p;
}

void AlphaDnoxProcessor::maintainEngine()
{
    if (engineState.load() != EngineState::ready)
        return;
    juce::SharedResourcePointer<ModelCache> cache;
    if (auto* set = neural.load (std::memory_order_acquire))
        for (auto& ch : set->channels)
            if (auto* df = dynamic_cast<DfChannel*> (ch.get()))
                df->maintain ([&] { return cache->makeInstance(); });
}

//==============================================================================
bool AlphaDnoxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void AlphaDnoxProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int channels = juce::jmax (1, juce::jmin (2, getTotalNumOutputChannels()));
    engine.prepare (sampleRate, juce::jmax (32, samplesPerBlock), channels);
    if (session != nullptr)
        session->prepare (sampleRate, samplesPerBlock);
    currentRate.store (sampleRate);
    currentLatency.store (engine.getLatencySamples());
    setLatencySamples (engine.getLatencySamples());
    histAccOut = histAccRem = 0.0f;
    histCount = 0;
}

void AlphaDnoxProcessor::releaseResources()
{
    if (session != nullptr)
        session->release();
}

void AlphaDnoxProcessor::reset()
{
    engine.reset();
}

void AlphaDnoxProcessor::pushHistory (const float* out, const float* removed, int n)
{
    for (int i = 0; i < n; ++i)
    {
        histAccOut = juce::jmax (histAccOut, std::abs (out[i]));
        histAccRem = juce::jmax (histAccRem, std::abs (removed[i]));
        if (++histCount >= kHistoryHop)
        {
            const int w = histWrite.load (std::memory_order_relaxed);
            histOut[(size_t) w].store (histAccOut, std::memory_order_relaxed);
            histRemoved[(size_t) w].store (histAccRem, std::memory_order_relaxed);
            histWrite.store ((w + 1) % kHistorySize, std::memory_order_release);
            histAccOut = histAccRem = 0.0f;
            histCount = 0;
        }
    }
}

void AlphaDnoxProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    const int channels = juce::jmin (2, numOut, buffer.getNumChannels());
    if (channels <= 0 || buffer.getNumSamples() == 0)
        return;

    if (session != nullptr)
        session->renderInput (buffer);  // FILE mode: the file replaces the device input

    const dnox::EngineParams p = makeEngineParams();

    engine.process (buffer.getArrayOfWritePointers(), channels, buffer.getNumSamples(), p,
                    neural.load (std::memory_order_acquire));

    const auto& s = engine.getStats();
    meters.inRms.store (s.inRms);
    meters.outRms.store (s.outRms);
    meters.inPeak.store (s.inPeak);
    meters.outPeak.store (s.outPeak);
    meters.removedRms.store (s.removedRms);
    meters.lsnr.store (s.lsnrDb);
    meters.neuralActive.store (s.neuralActive);
    meters.clicks.store (s.clicksRepaired);
    meters.recoveries.store ((int) (s.neuralFaults + s.dspRecoveries));
    meters.humHz.store (s.humHz);

    // the engine exposes scope data of its last internal chunk; for activity history we
    // only need peaks, so the last chunk is representative enough when blocks are split.
    pushHistory (engine.getScopeOutput(), engine.getScopeRemoved(), engine.getScopeSize());
}

//==============================================================================
int AlphaDnoxProcessor::getNumPrograms()
{
    return dnox::params::numFactoryPresets;
}

void AlphaDnoxProcessor::setCurrentProgram (int index)
{
    using namespace dnox::params;
    if (! juce::isPositiveAndBelow (index, numFactoryPresets))
        return;
    currentProgram = index;
    const auto& pr = factoryPresets[index];

    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    };
    set (amount, pr.amount);
    set (mode, (float) pr.mode);
    set (character, (float) pr.character);
    for (int i = 0; i < kNumBands; ++i)
        set (band (i), pr.bands[i]);
    for (int i = 0; i < kNumXovers; ++i)
        set (xover (i), pr.xovers[i]);
    set (output, pr.outputDb);
    set (listen, 0.0f);
    set (source, (float) pr.source);
    set (dehiss, pr.hiss ? 1.0f : 0.0f);
    set (declick, pr.click ? 1.0f : 0.0f);
    set (dehum, pr.hum ? 1.0f : 0.0f);
}

const juce::String AlphaDnoxProcessor::getProgramName (int index)
{
    if (juce::isPositiveAndBelow (index, dnox::params::numFactoryPresets))
        return dnox::params::factoryPresets[index].name;
    return {};
}

void AlphaDnoxProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    state.setProperty ("version", JucePlugin_VersionString, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AlphaDnoxProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = juce::jlimit (0, dnox::params::numFactoryPresets - 1, (int) tree.getProperty ("program", 0));
            apvts.replaceState (tree);
        }
    }
}

//==============================================================================
juce::AudioProcessorEditor* AlphaDnoxProcessor::createEditor()
{
    return new AlphaDnoxEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AlphaDnoxProcessor();
}
