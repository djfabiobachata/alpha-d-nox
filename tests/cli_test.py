#!/usr/bin/env python3
"""End-to-end tests of the `dnox` command line tool (standard library only).

usage: python3 tests/cli_test.py <path-to-dnox> [--real]
  --real  also check the neural VOICE path (needs the real DeepFilterNet build)
"""
import json
import math
import os
import random
import struct
import subprocess
import sys
import tempfile
import wave

DNOX = sys.argv[1]
REAL = "--real" in sys.argv
TMP = tempfile.mkdtemp(prefix="dnox_cli_")
failures = 0


def check(cond, msg):
    global failures
    if cond:
        print("  ok   ", msg)
    else:
        failures += 1
        print("  FAIL ", msg)


def write_wav(path, chans, fs, bits=16):
    n = len(chans[0])
    with open(path, "wb") as f:
        bps = bits // 8
        is_float = bits == 32
        data = bytearray()
        for i in range(n):
            for c in chans:
                v = max(-1.0, min(1.0, c[i]))
                if is_float:
                    data += struct.pack("<f", v)
                else:
                    data += struct.pack("<h", int(round(v * 32767)))
        hdr = b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack(
            "<IHHIIHH", 16, 3 if is_float else 1, len(chans), fs, fs * len(chans) * bps, len(chans) * bps, bits
        ) + b"data" + struct.pack("<I", len(data))
        f.write(hdr + data)


def read_wav(path):
    with open(path, "rb") as f:
        b = f.read()
    assert b[:4] == b"RIFF" and b[8:12] == b"WAVE"
    pos, fmt, data = 12, None, None
    while pos + 8 <= len(b):
        cid, sz = b[pos:pos + 4], struct.unpack("<I", b[pos + 4:pos + 8])[0]
        if cid == b"fmt ":
            fmt = struct.unpack("<HHIIHH", b[pos + 8:pos + 24])
        elif cid == b"data":
            data = b[pos + 8:pos + 8 + sz]
        pos += 8 + sz + (sz & 1)
    tag, ch, fs, _, _, bits = fmt
    n = len(data) // (ch * bits // 8)
    out = [[0.0] * n for _ in range(ch)]
    for i in range(n):
        for c in range(ch):
            o = (i * ch + c) * bits // 8
            if tag == 3:
                out[c][i] = struct.unpack("<f", data[o:o + 4])[0]
            elif bits == 16:
                out[c][i] = struct.unpack("<h", data[o:o + 2])[0] / 32768.0
            elif bits == 24:
                out[c][i] = int.from_bytes(data[o:o + 3], "little", signed=True) / 8388608.0
    return out, fs


def music(fs, secs, phase=0.0):
    n = int(fs * secs)
    return [0.6 * (0.2 * math.sin(2 * math.pi * 220 * t / fs + phase) + 0.1 * math.sin(2 * math.pi * 440 * t / fs + 1)
                   + 0.06 * math.sin(2 * math.pi * 1760 * t / fs)) for t in range(n)]


def run(*args):
    r = subprocess.run([DNOX, *args, "--json"], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr)
        return None
    return json.loads(r.stdout.strip().splitlines()[-1])


def rms(x, a=0, b=None):
    x = x[a:b]
    return math.sqrt(sum(v * v for v in x) / max(1, len(x)))


def snr(ref, y):
    e = sum((a - b) ** 2 for a, b in zip(ref, y))
    r = sum(a * a for a in ref)
    return 10 * math.log10(r / max(e, 1e-30))


random.seed(1)
fs = 44100

print("[cli] transparency + alignment (MUSIC, all restoration off)")
L, R = music(fs, 3.0), music(fs, 3.0, 0.7)
src = os.path.join(TMP, "music.wav")
write_wav(src, [L, R], fs, 32)
out = os.path.join(TMP, "music_out.wav")
j = run(src, out, "--source", "music", "--hiss", "off", "--click", "off", "--hum", "off", "--amount", "100", "--bits", "f32")
check(j is not None and j["ok"], "runs")
y, yfs = read_wav(out)
check(yfs == fs and len(y) == 2 and len(y[0]) == len(L), "same rate / channels / length")
s = snr(L[2000:-2000], y[0][2000:-2000])
check(s > 60, "output time-aligned with input (SNR %.1f dB)" % s)

print("[cli] de-click")
clicked = list(L)
n_clicks = 0
for i in range(fs // 2, len(clicked) - 100, fs // 10):
    clicked[i] += 0.5 if n_clicks % 2 else -0.5
    n_clicks += 1
src2 = os.path.join(TMP, "clicks.wav")
write_wav(src2, [clicked], fs, 16)
out2 = os.path.join(TMP, "clicks_out.wav")
j = run(src2, out2, "--preset", "Crackle Only")
check(j is not None and j["clicks_repaired"] >= int(0.8 * n_clicks),
      "clicks repaired %s / %d" % (j and j["clicks_repaired"], n_clicks))
y, _ = read_wav(out2)
s_before, s_after = snr(L[2000:-2000], clicked[2000:-2000]), snr(L[2000:-2000], y[0][2000:-2000])
check(s_after > s_before + 10, "click damage reduced (SNR %.1f -> %.1f dB)" % (s_before, s_after))

print("[cli] de-hiss")
hiss = [v + random.gauss(0, 0.01) for v in L]
src3 = os.path.join(TMP, "hiss.wav")
write_wav(src3, [hiss], fs, 16)
out3 = os.path.join(TMP, "hiss_out.wav")
j = run(src3, out3, "--source", "music", "--amount", "100", "--click", "off")
y, _ = read_wav(out3)
s_before, s_after = snr(L[fs:-2000], hiss[fs:-2000]), snr(L[fs:-2000], y[0][fs:-2000])
check(s_after > s_before + 5, "hiss reduced (SNR %.1f -> %.1f dB)" % (s_before, s_after))

print("[cli] 3-channel file, 48 kHz, 24-bit output")
fs2 = 48000
chans = [music(fs2, 1.0, k) for k in range(3)]
src4 = os.path.join(TMP, "three.wav")
write_wav(src4, chans, fs2, 16)
out4 = os.path.join(TMP, "three_out.wav")
j = run(src4, out4, "--source", "music", "--bits", "24")
y, yfs = read_wav(out4)
check(j is not None and len(y) == 3 and yfs == fs2 and len(y[0]) == len(chans[0]), "3 channels preserved")

print("[cli] errors")
r = subprocess.run([DNOX, os.path.join(TMP, "missing.wav"), out], capture_output=True)
check(r.returncode != 0, "missing input -> non-zero exit")

if REAL:
    print("[cli] VOICE (DeepFilterNet3) on noise")
    noise = [random.gauss(0, 0.03) for _ in range(fs * 3)]
    src5 = os.path.join(TMP, "noise.wav")
    write_wav(src5, [noise, noise], fs, 16)
    out5 = os.path.join(TMP, "noise_out.wav")
    j = run(src5, out5, "--source", "voice", "--amount", "100")
    y, _ = read_wav(out5)
    red = 20 * math.log10(rms(noise, fs // 2) / max(rms(y[0], fs // 2), 1e-9))
    check(j is not None and red > 15, "voice mode removes noise (%.1f dB)" % red)
    print("        speed: %.1f s of audio in %.2f s" % (j["duration_s"], j["processing_s"]))

print("ALL CLI TESTS PASSED" if failures == 0 else "%d CLI CHECK(S) FAILED" % failures)
sys.exit(1 if failures else 0)
