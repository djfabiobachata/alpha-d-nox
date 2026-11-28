// Alpha D-NOX CLI - offline denoising / restoration of WAV files with the same engine
// as the plugin (DeepFilterNet3 for VOICE, restoration chain for MUSIC).
//
//   dnox input.wav output.wav [options]      (dnox --help)
#include "DnoxEngine.h"
#include "Presets.h"
#include "WavFile.h"
#include "dnox_df.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#ifndef DNOX_VERSION
 #define DNOX_VERSION "dev"
#endif

using namespace dnox;

namespace
{
struct DfChannel final : NeuralChannel
{
    explicit DfChannel (DnoxDf* s) : st (s) {}
    ~DfChannel() override { dnox_df_free (st); }
    bool processFrame (const float* in, float* out, float& lsnr) override { return dnox_df_process (st, in, out, &lsnr) == 0; }
    void setCharacter (bool f) override { dnox_df_set_character (st, f ? 1 : 0); }
    DnoxDf* st;
};

std::string lower (std::string s)
{
    for (auto& c : s) c = (char) std::tolower ((unsigned char) c);
    return s;
}

std::string jsonEscape (const std::string& in)
{
    std::string o;
    for (unsigned char c : in)
    {
        if (c == '"' || c == '\\') { o += '\\'; o += (char) c; }
        else if (c < 0x20) { char b[8]; std::snprintf (b, sizeof (b), "\\u%04x", c); o += b; }
        else o += (char) c;
    }
    return o;
}

bool parseBool (const std::string& v, bool& out)
{
    const auto l = lower (v);
    if (l == "on" || l == "1" || l == "true" || l == "yes") { out = true; return true; }
    if (l == "off" || l == "0" || l == "false" || l == "no") { out = false; return true; }
    return false;
}

bool parseList (const std::string& v, float* out, int n)
{
    size_t pos = 0;
    for (int i = 0; i < n; ++i)
    {
        size_t next = v.find (',', pos);
        const std::string tok = v.substr (pos, next == std::string::npos ? std::string::npos : next - pos);
        if (tok.empty()) return false;
        out[i] = (float) std::atof (tok.c_str());
        if (next == std::string::npos) return i == n - 1;
        pos = next + 1;
    }
    return true;
}

void usage()
{
    std::printf (
        "Alpha D-NOX %s - neural voice denoiser & music restorer (command line)\n"
        "\n"
        "Usage:  dnox <input.wav> <output.wav> [options]\n"
        "\n"
        "  --preset <name|number>   start from a factory preset (see --list-presets)\n"
        "  --source voice|music     voice = neural speech denoiser (default)\n"
        "                           music = restoration for old songs/records (keeps the music)\n"
        "  --amount <0-100>         D-NOX amount, how much noise to remove (default 70)\n"
        "  --character natural|focus   (music: natural = gentle, focus = strong)\n"
        "  --hiss on|off  --click on|off  --hum on|off   music restoration switches\n"
        "  --multiband <b1,b2,b3,b4,b5>   per-band amount 0-100 (LOW..AIR), enables multiband\n"
        "  --xover <f1,f2,f3,f4>    crossover frequencies in Hz (default 150,600,2500,7000)\n"
        "  --gain <dB>              output gain (default 0)\n"
        "  --noise-only             write only the removed noise (for checking)\n"
        "  --bits 16|24|32|f32      output format (default: same as input)\n"
        "  --json                   print a JSON summary on stdout\n"
        "  --quiet                  no progress output\n"
        "  --list-presets  --version  --help\n"
        "\n"
        "Input: WAV (PCM 8/16/24/32-bit or float), any sample rate, any number of channels.\n"
        "Output: same length, sample rate and channels; time-aligned with the input.\n"
        "Video: use dnox_video.py (ffmpeg) or extract the audio with ffmpeg first.\n",
        DNOX_VERSION);
}

void listPresets()
{
    for (int i = 0; i < params::numFactoryPresets; ++i)
    {
        const auto& p = params::factoryPresets[i];
        std::printf ("%2d  %-20s %s  amount %3.0f%%  %s\n", i + 1, p.name, p.source ? "MUSIC" : "VOICE", p.amount,
                     p.mode ? "multiband" : "broadband");
    }
}
} // namespace

int main (int argc, char** argv)
{
    std::vector<std::string> args (argv + 1, argv + argc);
    if (args.empty()) { usage(); return 1; }

    std::string inPath, outPath, outBits;
    bool json = false, quiet = false;
    EngineParams p;
    bool musicSet = false;

    // defaults = preset 1
    auto applyPreset = [&] (const params::Preset& pr) {
        p.amount = pr.amount * 0.01f;
        p.multiband = pr.mode == 1;
        p.focus = pr.character == 1;
        for (int i = 0; i < 5; ++i) p.bandAmount[(size_t) i] = pr.bands[i] * 0.01f;
        for (int i = 0; i < 4; ++i) p.crossoverHz[(size_t) i] = pr.xovers[i];
        p.outputGain = std::pow (10.0f, pr.outputDb / 20.0f);
        p.music = pr.source == 1;
        p.dehiss = pr.hiss;
        p.declick = pr.click;
        p.dehum = pr.hum;
    };
    applyPreset (params::factoryPresets[0]);

    for (size_t i = 0; i < args.size(); ++i)
    {
        const std::string& a = args[i];
        auto need = [&] () -> std::string {
            if (i + 1 >= args.size()) { std::fprintf (stderr, "dnox: %s needs a value\n", a.c_str()); std::exit (1); }
            return args[++i];
        };
        auto bad = [&] (const std::string& v) { std::fprintf (stderr, "dnox: invalid value '%s' for %s\n", v.c_str(), a.c_str()); std::exit (1); };

        if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (a == "--version") { std::printf ("%s\n", DNOX_VERSION); return 0; }
        else if (a == "--list-presets") { listPresets(); return 0; }
        else if (a == "--json") json = true;
        else if (a == "--quiet" || a == "-q") quiet = true;
        else if (a == "--noise-only") p.noiseOnly = true;
        else if (a == "--preset")
        {
            const auto v = need();
            int idx = -1;
            if (! v.empty() && std::all_of (v.begin(), v.end(), ::isdigit)) idx = std::atoi (v.c_str()) - 1;
            else
                for (int k = 0; k < params::numFactoryPresets; ++k)
                    if (lower (params::factoryPresets[k].name) == lower (v)) idx = k;
            if (idx < 0 || idx >= params::numFactoryPresets) bad (v);
            const bool keepMusic = musicSet;
            const bool m = p.music;
            applyPreset (params::factoryPresets[idx]);
            if (keepMusic) p.music = m;
        }
        else if (a == "--source")
        {
            const auto v = lower (need());
            if (v == "voice") p.music = false;
            else if (v == "music") p.music = true;
            else bad (v);
            musicSet = true;
        }
        else if (a == "--amount")
        {
            const auto v = need();
            const float x = (float) std::atof (v.c_str());
            if (x < 0 || x > 100) bad (v);
            p.amount = x * 0.01f;
        }
        else if (a == "--character")
        {
            const auto v = lower (need());
            if (v == "natural" || v == "gentle") p.focus = false;
            else if (v == "focus" || v == "strong") p.focus = true;
            else bad (v);
        }
        else if (a == "--hiss" || a == "--click" || a == "--hum")
        {
            const auto v = need();
            bool b;
            if (! parseBool (v, b)) bad (v);
            (a == "--hiss" ? p.dehiss : a == "--click" ? p.declick : p.dehum) = b;
        }
        else if (a == "--multiband")
        {
            const auto v = need();
            float b[5];
            if (! parseList (v, b, 5)) bad (v);
            for (int k = 0; k < 5; ++k) p.bandAmount[(size_t) k] = std::clamp (b[k], 0.0f, 100.0f) * 0.01f;
            p.multiband = true;
        }
        else if (a == "--xover")
        {
            const auto v = need();
            float f[4];
            if (! parseList (v, f, 4)) bad (v);
            for (int k = 0; k < 4; ++k) p.crossoverHz[(size_t) k] = f[k];
        }
        else if (a == "--gain") p.outputGain = std::pow (10.0f, (float) std::atof (need().c_str()) / 20.0f);
        else if (a == "--bits")
        {
            outBits = lower (need());
            if (outBits != "16" && outBits != "24" && outBits != "32" && outBits != "f32") bad (outBits);
        }
        else if (! a.empty() && a[0] == '-') { std::fprintf (stderr, "dnox: unknown option %s (see --help)\n", a.c_str()); return 1; }
        else if (inPath.empty()) inPath = a;
        else if (outPath.empty()) outPath = a;
        else { std::fprintf (stderr, "dnox: too many arguments\n"); return 1; }
    }
    if (inPath.empty() || outPath.empty()) { usage(); return 1; }

    // ------------------------------------------------------------------ read
    wav::Audio in;
    std::string err;
    if (! wav::read (inPath, in, err)) { std::fprintf (stderr, "dnox: %s\n", err.c_str()); return 2; }
    const size_t N = in.frames();
    const int fs = in.sampleRate;
    if (N == 0) { std::fprintf (stderr, "dnox: input has no audio\n"); return 2; }
    if (fs < 8000 || fs > 384000) { std::fprintf (stderr, "dnox: unsupported sample rate %d\n", fs); return 2; }

    const auto t0 = std::chrono::steady_clock::now();

    // ------------------------------------------------------------------ neural core
    DnoxDf* proto = nullptr;
    if (! p.music)
    {
        proto = dnox_df_create();
        if (proto == nullptr) { std::fprintf (stderr, "dnox: could not initialise the neural engine\n"); return 3; }
    }

    wav::Audio out;
    out.sampleRate = fs;
    out.channels = in.channels;
    out.data.assign ((size_t) in.channels, std::vector<float> (N, 0.0f));

    constexpr int kBlock = 4096;
    int clicks = 0, latency = 0;
    uint32_t underruns = 0;
    const size_t groups = ((size_t) in.channels + 1) / 2;
    size_t done = 0;
    const size_t totalWork = N * groups;
    int lastPct = -1;

    for (size_t g = 0; g < groups; ++g)
    {
        const int c0 = (int) (g * 2);
        const int nch = std::min (2, in.channels - c0);

        std::unique_ptr<NeuralSet> set;
        if (proto != nullptr)
        {
            set = std::make_unique<NeuralSet>();
            for (int c = 0; c < nch; ++c)
            {
                DnoxDf* s = dnox_df_clone (proto);
                if (s == nullptr) { std::fprintf (stderr, "dnox: could not initialise the neural engine\n"); return 3; }
                set->channels[(size_t) c] = std::make_unique<DfChannel> (s);
            }
        }

        DnoxEngine e;
        e.prepare ((double) fs, kBlock, nch);
        const int L = e.getLatencySamples();
        latency = L;

        // stream = mirrored pre-roll (primes the noise estimates / network state,
        //          continuous at the junction) + signal + mirrored tail (flushes latency)
        const size_t P = std::min<size_t> ((size_t) fs * 2, N > 1 ? N - 1 : 0);
        const size_t T = (size_t) L + 16;
        const size_t S = P + N + T;
        auto sampleAt = [&] (int c, size_t k) -> float {
            const auto& x = in.data[(size_t) (c0 + c)];
            if (k < P) return x[P - k];                       // x[P] .. x[1]
            k -= P;
            if (k < N) return x[k];
            k -= N;                                           // tail: x[N-2], x[N-3], ...
            return (k + 2 <= N) ? x[N - 2 - k] : 0.0f;
        };

        int clicksAtStart = -1;
        std::vector<float> buf[2];
        buf[0].resize (kBlock);
        buf[1].resize (kBlock);
        for (size_t pos = 0; pos < S; pos += kBlock)
        {
            const int n = (int) std::min<size_t> (kBlock, S - pos);
            float* ptrs[2] = { buf[0].data(), buf[1].data() };
            for (int c = 0; c < nch; ++c)
                for (int i = 0; i < n; ++i)
                    buf[c][(size_t) i] = sampleAt (c, pos + (size_t) i);
            e.process (ptrs, nch, n, p, set.get());
            // output stream index k corresponds to stream input k - L  ->  signal index k - L - P
            for (int i = 0; i < n; ++i)
            {
                const long long idx = (long long) (pos + (size_t) i) - (long long) L - (long long) P;
                if (idx >= 0 && idx < (long long) N)
                    for (int c = 0; c < nch; ++c)
                        out.data[(size_t) (c0 + c)][(size_t) idx] = buf[c][(size_t) i];
            }
            if (clicksAtStart < 0 && pos + (size_t) n > P + (size_t) L)
                clicksAtStart = e.getStats().clicksRepaired;  // ignore repairs in the mirrored pre-roll
            if (pos >= P)
            {
                done = g * N + std::min (N, pos - P + (size_t) n);
                const int pct = (int) (100.0 * (double) done / (double) totalWork);
                if (! quiet && ! json && pct / 5 != lastPct / 5)
                {
                    std::fprintf (stderr, "\rdnox: %3d%%", pct);
                    std::fflush (stderr);
                    lastPct = pct;
                }
            }
        }
        clicks += e.getStats().clicksRepaired - std::max (0, clicksAtStart);
        underruns += e.getStats().underruns;
    }
    if (proto != nullptr)
        dnox_df_free (proto);
    if (! quiet && ! json)
        std::fprintf (stderr, "\rdnox: 100%%\n");

    // ------------------------------------------------------------------ write
    int bits = in.bits;
    bool isFloat = in.isFloat;
    if (! outBits.empty())
    {
        isFloat = outBits == "f32";
        bits = isFloat ? 32 : std::atoi (outBits.c_str());
    }
    else if (isFloat) bits = 32;
    else if (bits < 16) bits = 16;
    else if (bits > 32) bits = 32;

    if (! wav::write (outPath, out, bits, isFloat, err)) { std::fprintf (stderr, "dnox: %s\n", err.c_str()); return 4; }

    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double dur = (double) N / fs;
    if (json)
    {
        std::printf ("{\"ok\":true,\"input\":\"%s\",\"output\":\"%s\",\"source\":\"%s\",\"amount\":%.1f,"
                     "\"sample_rate\":%d,\"channels\":%d,\"duration_s\":%.3f,\"processing_s\":%.3f,"
                     "\"clicks_repaired\":%d,\"engine_latency_samples\":%d,\"underruns\":%u}\n",
                     jsonEscape (inPath).c_str(), jsonEscape (outPath).c_str(), p.music ? "music" : "voice", p.amount * 100.0f, fs, in.channels,
                     dur, secs, clicks, latency, underruns);
    }
    else if (! quiet)
    {
        std::fprintf (stderr, "dnox: %s -> %s  (%s, %.1f s audio in %.1f s%s)\n", inPath.c_str(), outPath.c_str(),
                      p.music ? "MUSIC" : "VOICE", dur, secs,
                      p.music && p.declick ? (", " + std::to_string (clicks) + " clicks repaired").c_str() : "");
    }
    return 0;
}
