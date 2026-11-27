// Alpha D-NOX CLI - minimal, dependency-free WAV reader/writer.
// Reads PCM 8/16/24/32-bit, IEEE float 32/64, WAVE_FORMAT_EXTENSIBLE.
// Writes PCM 16/24/32 or float 32.
#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace wav
{

struct Audio
{
    int sampleRate = 48000;
    int channels = 0;
    int bits = 16;
    bool isFloat = false;
    std::vector<std::vector<float>> data;  // [channel][sample]
    size_t frames() const { return data.empty() ? 0 : data[0].size(); }
};

namespace detail
{
inline uint32_t u32 (const uint8_t* p) { return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24); }
inline uint16_t u16 (const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }
inline void put16 (std::vector<uint8_t>& b, uint16_t v) { b.push_back ((uint8_t) v); b.push_back ((uint8_t) (v >> 8)); }
inline void put32 (std::vector<uint8_t>& b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back ((uint8_t) (v >> (8 * i))); }
} // namespace detail

inline bool read (const std::string& path, Audio& a, std::string& err)
{
    using namespace detail;
    FILE* f = std::fopen (path.c_str(), "rb");
    if (! f) { err = "cannot open " + path; return false; }
    std::vector<uint8_t> buf;
    {
        uint8_t tmp[1 << 16];
        size_t n;
        while ((n = std::fread (tmp, 1, sizeof (tmp), f)) > 0)
            buf.insert (buf.end(), tmp, tmp + n);
        std::fclose (f);
    }
    if (buf.size() < 12 || std::memcmp (buf.data(), "RIFF", 4) != 0 || std::memcmp (buf.data() + 8, "WAVE", 4) != 0)
    {
        err = "not a RIFF/WAVE file (convert it first, e.g. with ffmpeg)";
        return false;
    }
    int fmtTag = 0, ch = 0, sr = 0, bits = 0;
    const uint8_t* pcm = nullptr;
    size_t pcmBytes = 0;
    size_t pos = 12;
    while (pos + 8 <= buf.size())
    {
        const uint8_t* c = buf.data() + pos;
        uint32_t sz = u32 (c + 4);
        const size_t avail = buf.size() - pos - 8;
        if (std::memcmp (c, "fmt ", 4) == 0 && sz >= 16)
        {
            fmtTag = u16 (c + 8);
            ch = u16 (c + 10);
            sr = (int) u32 (c + 12);
            bits = u16 (c + 22);
            if (fmtTag == 0xFFFE && sz >= 40)
                fmtTag = u16 (c + 8 + 24);  // sub-format GUID first 2 bytes
        }
        else if (std::memcmp (c, "data", 4) == 0)
        {
            if (sz > avail || sz == 0xFFFFFFFFu) sz = (uint32_t) avail;  // truncated / streamed files
            pcm = c + 8;
            pcmBytes = sz;
        }
        pos += 8 + (size_t) sz + (sz & 1u);
    }
    if (! pcm || ch <= 0 || sr <= 0) { err = "missing fmt/data chunk"; return false; }
    const bool isFloat = fmtTag == 3;
    if (! (fmtTag == 1 || isFloat)) { err = "unsupported WAV encoding (use PCM or float)"; return false; }
    const int bps = bits / 8;
    if (bps < 1 || bps > 8) { err = "unsupported bit depth"; return false; }
    const size_t frames = pcmBytes / (size_t) (bps * ch);

    a.sampleRate = sr;
    a.channels = ch;
    a.bits = bits;
    a.isFloat = isFloat;
    a.data.assign ((size_t) ch, std::vector<float> (frames));
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < ch; ++c)
        {
            const uint8_t* p = pcm + (i * (size_t) ch + (size_t) c) * (size_t) bps;
            float v = 0.0f;
            if (isFloat && bps == 4) { float x; std::memcpy (&x, p, 4); v = x; }
            else if (isFloat && bps == 8) { double x; std::memcpy (&x, p, 8); v = (float) x; }
            else if (bps == 1) v = ((float) p[0] - 128.0f) / 128.0f;
            else if (bps == 2) v = (float) (int16_t) u16 (p) / 32768.0f;
            else if (bps == 3) { int32_t x = (int32_t) ((uint32_t) p[0] << 8 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 24); v = (float) (x >> 8) / 8388608.0f; }
            else if (bps == 4) v = (float) ((double) (int32_t) u32 (p) / 2147483648.0);
            a.data[(size_t) c][i] = v;
        }
    return true;
}

/** bits: 16, 24, 32 (int) or 32 with isFloat. 16-bit output is TPDF-dithered. */
inline bool write (const std::string& path, const Audio& a, int bits, bool isFloat, std::string& err)
{
    using namespace detail;
    const int ch = a.channels;
    const size_t frames = a.frames();
    const int bps = bits / 8;
    const uint64_t dataBytes = (uint64_t) frames * (uint64_t) ch * (uint64_t) bps;
    if (dataBytes > 0xFFFFFFF0ull) { err = "output larger than 4 GB (split the file)"; return false; }

    std::vector<uint8_t> h;
    h.insert (h.end(), { 'R', 'I', 'F', 'F' });
    put32 (h, (uint32_t) (36 + dataBytes));
    h.insert (h.end(), { 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' });
    put32 (h, 16);
    put16 (h, isFloat ? 3 : 1);
    put16 (h, (uint16_t) ch);
    put32 (h, (uint32_t) a.sampleRate);
    put32 (h, (uint32_t) (a.sampleRate * ch * bps));
    put16 (h, (uint16_t) (ch * bps));
    put16 (h, (uint16_t) bits);
    h.insert (h.end(), { 'd', 'a', 't', 'a' });
    put32 (h, (uint32_t) dataBytes);

    FILE* f = std::fopen (path.c_str(), "wb");
    if (! f) { err = "cannot write " + path; return false; }
    std::fwrite (h.data(), 1, h.size(), f);

    std::mt19937 rng (12345);
    std::uniform_real_distribution<float> ud (-0.5f, 0.5f);
    std::vector<uint8_t> out;
    out.reserve (65536);
    for (size_t i = 0; i < frames; ++i)
    {
        for (int c = 0; c < ch; ++c)
        {
            float v = a.data[(size_t) c][i];
            if (! std::isfinite (v)) v = 0.0f;
            if (isFloat)
            {
                uint8_t b[4];
                std::memcpy (b, &v, 4);
                out.insert (out.end(), b, b + 4);
                continue;
            }
            v = std::fmax (-1.0f, std::fmin (1.0f, v));
            if (bits == 16)
            {
                const float s = v * 32767.0f + ud (rng) + ud (rng);
                const int32_t q = (int32_t) std::lrint (std::fmax (-32768.0f, std::fmin (32767.0f, s)));
                put16 (out, (uint16_t) (int16_t) q);
            }
            else if (bits == 24)
            {
                const int32_t q = (int32_t) std::lrint ((double) v * 8388607.0);
                out.push_back ((uint8_t) q); out.push_back ((uint8_t) (q >> 8)); out.push_back ((uint8_t) (q >> 16));
            }
            else
            {
                const int32_t q = (int32_t) std::llrint ((double) v * 2147483647.0);
                put32 (out, (uint32_t) q);
            }
        }
        if (out.size() >= 60000)
        {
            std::fwrite (out.data(), 1, out.size(), f);
            out.clear();
        }
    }
    std::fwrite (out.data(), 1, out.size(), f);
    const bool ok = std::ferror (f) == 0;
    std::fclose (f);
    if (! ok) err = "write error (disk full?)";
    return ok;
}

} // namespace wav
