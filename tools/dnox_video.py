#!/usr/bin/env python3
"""Alpha D-NOX for video (and any audio format ffmpeg can read).

Extracts every audio track with ffmpeg, cleans it with the `dnox` command line tool
and puts it back. The video stream is copied untouched (no re-encoding, no quality loss).

    python3 dnox_video.py input.mp4 output.mp4 [dnox options]

Examples
    python3 dnox_video.py interview.mp4 interview_clean.mp4 --preset "Podcast Clean"
    python3 dnox_video.py vlog.mov vlog_clean.mov --source voice --amount 80
    python3 dnox_video.py old_song.mp4 restored.mp4 --preset "Vinyl Restore"
    python3 dnox_video.py clip.mp4 noise_check.mp4 --noise-only     (hear what is removed)

Options of this script (everything else is passed to dnox, see `dnox --help`):
    --dnox PATH        dnox executable (default: next to this script, $DNOX_BIN, or PATH)
    --ffmpeg PATH      ffmpeg executable (default: $FFMPEG or PATH); ffprobe is looked up alongside
    --audio-codec C    force the output audio codec (default: chosen from the container)
    --audio-bitrate B  bitrate for lossy codecs (default 320k)
    --json             print a JSON summary on stdout
    --keep-temp        keep the intermediate WAV files (debugging)

Requires Python 3.8+ and ffmpeg/ffprobe. Standard library only.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time

LOSSLESS_PCM = ("pcm_s16le", "pcm_s24le", "pcm_s32le", "pcm_f32le", "pcm_s16be", "pcm_s24be")


def die(msg, code=1):
    sys.stderr.write("dnox_video: " + msg + "\n")
    sys.exit(code)


def find_exe(explicit, env, names, near_script=True):
    if explicit:
        return explicit
    if env and os.environ.get(env):
        return os.environ[env]
    here = os.path.dirname(os.path.abspath(__file__))
    for n in names:
        if near_script:
            for cand in (os.path.join(here, n), os.path.join(here, "bin", n)):
                if os.path.isfile(cand) and os.access(cand, os.X_OK):
                    return cand
        p = shutil.which(n)
        if p:
            return p
    return None


def run(cmd, quiet=True):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stderr[-4000:] + "\n")
        die("command failed: " + " ".join(cmd[:3]) + " ...", 2)
    return r.stdout


def choose_codec(out_path, original_codec):
    ext = os.path.splitext(out_path)[1].lower()
    if ext in (".wav",):
        return "pcm_s24le", None
    if ext in (".flac",):
        return "flac", None
    if ext in (".mov",) and original_codec in LOSSLESS_PCM:
        return "pcm_s24le", None
    if ext in (".mkv",) and original_codec in LOSSLESS_PCM + ("flac",):
        return "flac", None
    if ext in (".webm",):
        return "libopus", "256k"
    if ext in (".mp3",):
        return "libmp3lame", "320k"
    if ext in (".ogg",):
        return "libvorbis", "320k"
    return "aac", "320k"  # mp4, m4v, m4a, mov, mkv, ...


def main():
    argv = sys.argv[1:]
    if len(argv) < 2 or argv[0] in ("-h", "--help"):
        print(__doc__)
        sys.exit(0 if argv and argv[0] in ("-h", "--help") else 1)

    src, dst = argv[0], argv[1]
    rest = argv[2:]
    opts = {"dnox": None, "ffmpeg": None, "audio-codec": None, "audio-bitrate": None}
    flags = {"json": False, "keep-temp": False}
    dnox_args = []
    i = 0
    while i < len(rest):
        a = rest[i]
        key = a[2:] if a.startswith("--") else None
        if key in opts:
            if i + 1 >= len(rest):
                die(a + " needs a value")
            opts[key] = rest[i + 1]
            i += 2
            continue
        if key in flags:
            flags[key] = True
            i += 1
            continue
        dnox_args.append(a)
        i += 1

    if not os.path.isfile(src):
        die("input not found: " + src)
    if os.path.abspath(src) == os.path.abspath(dst):
        die("output must be a different file than the input")

    exe_names = ["dnox.exe", "dnox"] if os.name == "nt" else ["dnox"]
    dnox = find_exe(opts["dnox"], "DNOX_BIN", exe_names)
    if not dnox:
        die("dnox executable not found (put it next to this script, in PATH, or use --dnox)")
    ffmpeg = find_exe(opts["ffmpeg"], "FFMPEG", ["ffmpeg.exe", "ffmpeg"] if os.name == "nt" else ["ffmpeg"], near_script=False)
    if not ffmpeg:
        die("ffmpeg not found (install it, e.g. 'brew install ffmpeg' / 'winget install ffmpeg')")
    ffprobe = os.path.join(os.path.dirname(ffmpeg), "ffprobe" + (".exe" if os.name == "nt" else ""))
    if not os.path.isfile(ffprobe):
        ffprobe = shutil.which("ffprobe") or die("ffprobe not found")

    t0 = time.time()
    info = json.loads(run([ffprobe, "-v", "error", "-show_streams", "-of", "json", src]))
    streams = info.get("streams", [])
    audio = [s for s in streams if s.get("codec_type") == "audio"]
    video = [s for s in streams if s.get("codec_type") == "video"
             and not s.get("disposition", {}).get("attached_pic", 0)]
    if not audio:
        die("the input has no audio track")

    tmp = tempfile.mkdtemp(prefix="dnox_video_")
    cleaned, reports = [], []
    try:
        for k, st in enumerate(audio):
            raw = os.path.join(tmp, "track%d.wav" % k)
            out = os.path.join(tmp, "track%d_dnox.wav" % k)
            # keep the original sample rate and channel count, 32-bit float
            run([ffmpeg, "-nostdin", "-v", "error", "-y", "-i", src, "-map", "0:a:%d" % k,
                 "-c:a", "pcm_f32le", "-f", "wav", "-rf64", "never", raw])
            r = subprocess.run([dnox, raw, out, "--json", "--bits", "f32"] + dnox_args,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            if r.returncode != 0:
                sys.stderr.write(r.stderr)
                die("dnox failed on audio track %d" % k, 3)
            reports.append(json.loads(r.stdout.strip().splitlines()[-1]))
            cleaned.append(out)
            if not flags["json"]:
                sys.stderr.write("dnox_video: audio track %d/%d cleaned\n" % (k + 1, len(audio)))

        codec, bitrate = (opts["audio-codec"], opts["audio-bitrate"] or "320k") if opts["audio-codec"] \
            else choose_codec(dst, audio[0].get("codec_name", ""))
        if opts["audio-bitrate"]:
            bitrate = opts["audio-bitrate"]

        cmd = [ffmpeg, "-nostdin", "-v", "error", "-y", "-i", src]
        for c in cleaned:
            cmd += ["-i", c]
        # everything from the original except its audio, then the cleaned tracks in order
        cmd += ["-map", "0", "-map", "-0:a"]
        for k in range(len(cleaned)):
            cmd += ["-map", "%d:a:0" % (k + 1)]
        cmd += ["-map_metadata", "0", "-map_chapters", "0", "-c", "copy", "-c:a", codec]
        if bitrate and codec not in ("flac",) and not codec.startswith("pcm_"):
            cmd += ["-b:a", bitrate]
        for k, st in enumerate(audio):
            # keep language / title / default flags of each audio track
            cmd += ["-map_metadata:s:a:%d" % k, "0:s:a:%d" % k]
            if st.get("disposition", {}).get("default"):
                cmd += ["-disposition:a:%d" % k, "default"]
        if os.path.splitext(dst)[1].lower() in (".mp4", ".m4v", ".mov", ".m4a"):
            cmd += ["-movflags", "+faststart"]
        cmd.append(dst)
        run(cmd)
    finally:
        if flags["keep-temp"]:
            sys.stderr.write("dnox_video: temporary files kept in " + tmp + "\n")
        else:
            shutil.rmtree(tmp, ignore_errors=True)

    summary = {
        "ok": True,
        "input": src,
        "output": dst,
        "video_streams_copied": len(video),
        "audio_tracks": len(audio),
        "audio_codec": codec,
        "dnox": reports,
        "seconds": round(time.time() - t0, 2),
    }
    if flags["json"]:
        print(json.dumps(summary))
    else:
        sys.stderr.write("dnox_video: done -> %s (%.1f s)\n" % (dst, summary["seconds"]))


if __name__ == "__main__":
    main()
