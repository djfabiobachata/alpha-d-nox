---
name: alpha-dnox-denoise
description: Remove background noise from the audio of a video or audio file with Alpha D-NOX (neural voice denoiser, or restoration of old music: hiss, clicks/crackle, hum). Use when the user asks to clean up, denoise or fix the audio of a video ("togli il rumore", "pulisci l'audio", "rimuovi fruscio/ronzio/click", "remove background noise/hum/hiss").
---

# Alpha D-NOX – audio noise reduction for videos

Alpha D-NOX cleans the audio tracks of a video and copies the picture untouched
(no re-encoding, sync is preserved sample-accurately). Two engines:

- **voice** – neural speech denoiser (DeepFilterNet3). For dialogue, interviews, vlogs,
  podcasts, voice-overs, sung vocals. It removes everything that is not voice, *music included*.
- **music** – restoration for songs and old recordings (vinyl, 78 rpm, tape, archive footage).
  Keeps the music; removes steady hiss, clicks/crackle and optionally 50/60 Hz hum.

## 1. Make sure the tools are available

Needed: `python3`, `ffmpeg`/`ffprobe`, and the `dnox` binary with `dnox_video.py`
(release asset `Alpha-D-NOX-CLI-macOS.zip` or `Alpha-D-NOX-CLI-Windows.zip`).

```bash
# check
dnox --version || "$DNOX_BIN" --version
ffmpeg -version | head -1
```

If `dnox` is missing, install it into the kit's tools folder (example for macOS;
use the Windows zip and `dnox.exe` on Windows). Downloading with curl does not set the
macOS quarantine flag, so no Gatekeeper prompt appears:

```bash
mkdir -p "$KIT_TOOLS/dnox" && cd "$KIT_TOOLS/dnox"
curl -fsSL -o dnox.zip "<URL of Alpha-D-NOX-CLI-macOS.zip>"
unzip -o -q dnox.zip && rm dnox.zip
chmod +x dnox && ./dnox --version
```

If ffmpeg is missing: macOS `brew install ffmpeg`, Windows `winget install Gyan.FFmpeg`.

## 2. Choose the settings

| Material | Command options |
|---|---|
| Speech with background noise (default) | `--source voice --amount 70` |
| Podcast / voice-over, clean result | `--preset "Podcast Clean"` |
| Very noisy outdoor / street interview | `--preset "Street Interview"` |
| Light polish, keep room feel | `--preset "Gentle Polish"` |
| Old song / vinyl transfer | `--preset "Vinyl Restore"` |
| 78 rpm / very old recording | `--preset "78rpm Shellac"` |
| Tape hiss on music | `--preset "Old Tape Hiss"` |
| Only clicks and crackle | `--preset "Crackle Only"` |
| Only electrical hum | `--preset "Hum Remover"` |
| Video with both speech and music bed | prefer `--source music` (voice mode would remove the music) or ask the user |

`--amount` 0–100 controls how much is removed (40 subtle, 70 normal, 90–100 aggressive).
`--character focus` (voice) / `strong` (music) removes more. `dnox --list-presets` lists all presets.
If the user did not say what the audio contains, check it (or ask) before choosing voice vs music.

## 3. Run it

```bash
python3 "$KIT_TOOLS/dnox/dnox_video.py" "<input video>" "<output video>" --preset "Podcast Clean" --json
```

- Never overwrite the original: write a new file (e.g. `name_dnox.mp4`) and keep the original
  so the user can compare or undo in the editor (kitcut).
- All audio tracks are processed; video, subtitles, chapters and metadata are copied.
- Output audio codec follows the container (AAC 320k for mp4/mov, PCM kept for mov with PCM,
  FLAC for mkv with lossless audio). Override with `--audio-codec`.
- To let the user hear what is being removed: add `--noise-only` and write to a separate file.
- Audio-only files work too (`.wav`, `.mp3`, `.m4a`, `.flac`…).
- For a plain WAV, call `dnox in.wav out.wav [options]` directly.

In an editing pipeline, apply it to the **source clips** (or to the final mixed dialogue
track) *before* music and effects are mixed in, otherwise voice mode will also remove the
music. Processing is much faster than real time (about 1 minute of audio in a few seconds).

## 4. Report

Read the JSON summary (`ok`, `audio_tracks`, `dnox[].clicks_repaired`, `seconds`) and tell the
user which mode/preset was used and where the new file is. If the result sounds too processed,
re-run with a lower `--amount` (e.g. 50); if noise remains, raise it or use `--character focus`.

## Troubleshooting

- `dnox executable not found`: pass `--dnox /path/to/dnox` or set `DNOX_BIN`.
- macOS "cannot be opened / not verified": the binary was downloaded with a browser;
  run `xattr -dr com.apple.quarantine /path/to/dnox`.
- Exit code 3: the neural engine could not start (reinstall the binary for the right OS).
