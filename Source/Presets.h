// Alpha D-NOX - factory presets (framework independent: shared by plugin and CLI).
#pragma once

namespace dnox::params
{

inline constexpr int kNumBands = 5;
inline constexpr int kNumXovers = 4;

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
