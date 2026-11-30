ALPHA D-NOX - Neural Voice Denoiser & Music Restorer (VST3 / AU)
================================================================

INSTALLATION - macOS (Apple Silicon and Intel) - VST3 + Audio Unit
  The plugin is not signed with a paid Apple Developer certificate, so macOS shows
  "Apple could not verify..." and offers "Move to Trash". Click DONE, then:
  1. Open Terminal, type  xattr -cr   (with a trailing space), drag the "Alpha D-NOX"
     folder extracted from the zip into the window and press Return.
  2. Double-click "install-macos.command" and enter your Mac password.
     (It installs to /Library/Audio/Plug-Ins/VST3 and /Library/Audio/Plug-Ins/Components.)
  3. If the warning still appears: System Settings > Privacy & Security >
     at the bottom, "Open Anyway".
  4. FL Studio: Options > Manage plugins > Find more plugins.
     DaVinci Resolve: restart it, then Fairlight > Effects > Audio FX.
     If it is missing: Preferences > System > Audio Plugins, re-enable it and restart.
  Emergency command (plugin already installed but blocked):
     sudo xattr -cr /Library/Audio/Plug-Ins/VST3/"Alpha D-NOX.vst3" /Library/Audio/Plug-Ins/Components/"Alpha D-NOX.component"

INSTALLATION - Windows (64-bit)
  1. Copy the "Alpha D-NOX.vst3" folder to:  C:\Program Files\Common Files\VST3
     (or right-click "install-windows.bat" > Run as administrator)
  2. FL Studio > Options > Manage plugins > Find more plugins.
     DaVinci Resolve: restart it, then Fairlight > Effects > Audio FX.

STAND-ALONE APP (no DAW needed)
  Mac: "Alpha D-NOX" in Applications (installed by the script). Windows: "Alpha D-NOX.exe".
  OPEN (or drop a file) ...... opens audio or video (video needs ffmpeg:
                               brew install ffmpeg / winget install Gyan.FFmpeg)
  PLAY ....................... listen to the cleaned file, adjust the knobs in real time
  EXPORT ..................... saves the cleaned file (audio: 24-bit WAV/FLAC/AIFF;
                               video: same format, picture copied untouched)
  LIVE ....................... cleans the microphone in real time (use headphones!);
                               audio device in Options > Audio/MIDI Settings

QUICK GUIDE
  VOICE / MUSIC .... VOICE = neural network for speech and vocals. MUSIC = restoration of
                     old songs and recordings (does not remove the music).
  HISS/CLICK/HUM ... (MUSIC) hiss, clicks and crackle, 50/60 Hz mains hum.
  D-NOX ............ how much noise to remove (0% = none, 100% = maximum).
  NATURAL / FOCUS .. character: NATURAL is transparent, FOCUS cleans more between words.
                     (In MUSIC mode: GENTLE / STRONG.)
  BROADBAND ........ the same reduction across the whole spectrum.
  MULTIBAND ........ 5 bands (LOW, LOW-MID, MID, HI-MID, AIR): each knob sets how much of
                     D-NOX is applied in that band. X1..X4 = crossover frequencies.
  LISTEN NOISE ..... hear only the noise being removed (useful for fine-tuning).
  OUTPUT ........... output gain.
  BYPASS ........... turns the effect off while keeping the latency compensated.
  Double-click a knob = default value. Click the PRESET display = preset list.

NOTES
  - Latency ~40 ms, compensated automatically by the DAW.
  - Works at any sample rate (44.1 - 192 kHz), mono or stereo.
  - VOICE mode is designed for spoken and sung voice; use MUSIC for full songs.
