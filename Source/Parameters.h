// Alpha D-NOX - parameter IDs, layout and factory presets.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace dnox::params
{

inline constexpr const char* amount = "dnox";
inline constexpr const char* mode = "mode";            // 0 = Broadband, 1 = Multiband
inline constexpr const char* character = "character";  // 0 = Natural, 1 = Focus
inline constexpr const char* listen = "listen";        // 0 = Output, 1 = Noise
inline constexpr const char* output = "output";        // dB
inline constexpr const char* bypass = "bypass";
inline constexpr const char* source = "source";        // 0 = Voice (neural), 1 = Music (restore)
inline constexpr const char* dehiss = "dehiss";
inline constexpr const char* declick = "declick";
inline constexpr const char* dehum = "dehum";

inline juce::String band (int i) { return "band" + juce::String (i + 1); }
inline juce::String xover (int i) { return "xover" + juce::String (i + 1); }

inline constexpr int kNumBands = 5;
inline constexpr int kNumXovers = 4;

inline const char* const bandNames[kNumBands] = { "LOW", "LOW-MID", "MID", "HI-MID", "AIR" };
inline constexpr float xoverDefault[kNumXovers] = { 150.0f, 600.0f, 2500.0f, 7000.0f };
inline constexpr float xoverMin[kNumXovers] = { 40.0f, 200.0f, 800.0f, 3000.0f };
inline constexpr float xoverMax[kNumXovers] = { 400.0f, 1500.0f, 6000.0f, 16000.0f };

inline juce::String formatHz (float hz)
{
    if (hz >= 1000.0f)
        return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + "k";
    return juce::String (juce::roundToInt (hz));
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (
        [] (float v, int) { return String (roundToInt (v)) + "%"; });

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { amount, 1 }, "D-NOX",
                                                       NormalisableRange<float> (0.0f, 100.0f, 0.1f), 70.0f, pct));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { mode, 1 }, "Mode",
                                                        StringArray { "Broadband", "Multiband" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { character, 1 }, "Character",
                                                        StringArray { "Natural", "Focus" }, 0));

    for (int i = 0; i < kNumBands; ++i)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { band (i), 1 },
                                                           String ("Band ") + bandNames[i],
                                                           NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f, pct));

    for (int i = 0; i < kNumXovers; ++i)
    {
        NormalisableRange<float> r (xoverMin[i], xoverMax[i], 1.0f);
        r.setSkewForCentre (std::sqrt (xoverMin[i] * xoverMax[i]));
        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { xover (i), 1 }, "Crossover " + String (i + 1), r, xoverDefault[i],
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (
                [] (float v, int) { return formatHz (v) + "Hz"; })));
    }

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { listen, 1 }, "Listen",
                                                        StringArray { "Output", "Noise" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { output, 1 }, "Output", NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
            [] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; })));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { bypass, 1 }, "Bypass", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { source, 2 }, "Source",
                                                        StringArray { "Voice", "Music" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { dehiss, 2 }, "De-Hiss", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { declick, 2 }, "De-Click", true));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { dehum, 2 }, "De-Hum", false));
    return layout;
}

struct Preset
{
    const char* name;
    float amount;
    int mode;
    int character;
    float bands[kNumBands];
    float xovers[kNumXovers];
    float outputDb;
    int source = 0;          // 0 voice, 1 music
    bool hiss = true, click = true, hum = false;
};

inline const Preset factoryPresets[] = {
    // ---- VOICE (neural)
    { "Default",            70.0f, 0, 0, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f },
    { "Podcast Clean",      85.0f, 0, 0, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f },
    { "Gentle Polish",      40.0f, 0, 0, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f },
    { "Vocal Booth",        65.0f, 1, 0, { 100,  70,  55,  75, 100 }, { 120, 500, 2500, 8000 }, 0.0f },
    { "Rumble & Hiss Kill", 100.0f, 1, 0, { 100,  35,  25,  60, 100 }, { 180, 700, 3000, 9000 }, 0.0f },
    { "Street Interview",   95.0f, 0, 1, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f },
    { "Natural Room",       55.0f, 1, 0, {  80, 100, 100,  70,  50 }, { 150, 600, 2500, 7000 }, 0.0f },
    { "Heavy Rescue",      100.0f, 0, 1, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 1.5f },
    // ---- MUSIC (restoration)
    { "Vinyl Restore",      80.0f, 0, 0, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f, 1, true, true, false },
    { "78rpm Shellac",      95.0f, 1, 1, {  60, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f, 1, true, true, true },
    { "Old Tape Hiss",      75.0f, 1, 0, {  20,  60, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f, 1, true, false, false },
    { "Crackle Only",      100.0f, 0, 0, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f, 1, false, true, false },
    { "Hum Remover",       100.0f, 0, 0, { 100, 100, 100, 100, 100 }, { 150, 600, 2500, 7000 }, 0.0f, 1, false, false, true },
};

inline constexpr int numFactoryPresets = (int) (sizeof (factoryPresets) / sizeof (factoryPresets[0]));

} // namespace dnox::params
