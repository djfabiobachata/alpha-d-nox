# Alpha D-NOX

🇮🇹 Italiano | [🇬🇧 English](README.en.md)

**Riduttore di rumore neurale per la voce e restauro di vecchie registrazioni musicali. Formato VST3 (e AU su Mac) per macOS (Apple Silicon + Intel) e Windows x64.**
Pensato per FL Studio; funziona anche in DaVinci Resolve (Fairlight) e in qualsiasi DAW VST3, oppure AU su Mac.

![Alpha D-NOX - Voice](docs/screenshot.png)
![Alpha D-NOX - Music](docs/screenshot-music.png)

Alpha D-NOX separa la voce dal rumore con una rete neurale ([DeepFilterNet3](https://github.com/Rikorose/DeepFilterNet)),
come fanno i denoiser "AI" di fascia alta. Rimuove ronzii, fruscii, rumore di stanza, traffico, ventole e condizionatori
mantenendo la voce naturale. Con una sola manopola, **D-NOX**, scegli quanto rumore togliere.

La modalità **MUSIC** è pensata per canzoni e registrazioni vecchie (vinile, 78 giri, nastro): toglie fruscio, click e ronzio **senza cancellare la musica**.

## Funzioni

| Controllo | Cosa fa |
|---|---|
| **SOURCE: VOICE / MUSIC** | *Voice*: rete neurale per voce parlata/cantata. *Music*: restauro per canzoni e registrazioni antiche (vinile, 78 giri, nastro), che **non cancella la musica**. |
| **RESTORE: HISS / CLICK / HUM** | (solo Music) toglie il fruscio di fondo, ripara click, pop e crackle, rimuove il ronzio a 50/60 Hz (rilevato in automatico). |
| **D-NOX** | Quantità di riduzione: 0% = nessuna, 100% = massima (il display mostra i dB di riduzione massima). |
| **NATURAL / FOCUS** (Music: GENTLE / STRONG) | Carattere: *Natural/Gentle* è trasparente; *Focus/Strong* riduce di più. |
| **BROADBAND / MULTIBAND** | Riduzione uniforme, oppure 5 bande (LOW, LOW-MID, MID, HI-MID, AIR) con crossover regolabili (X1–X4). |
| **LISTEN: OUTPUT / NOISE** | Ascolta il risultato o solo il rumore che viene rimosso. |
| **OUTPUT** | Guadagno di uscita (-24 / +12 dB). |
| **BYPASS** | Esclusione con latenza compensata (nessuno sfasamento nel mix). |
| VU IN/OUT, NOISE REMOVED, SCOPE | Livelli, quantità di riduzione e attività di voce/rumore in tempo reale. |
| Preset | 13 preset di fabbrica: 8 per la voce e 5 per la musica (Vinyl Restore, 78rpm Shellac, Old Tape Hiss, Crackle Only, Hum Remover). |

Dettagli tecnici:
- motore neurale a 48 kHz con ricampionamento band-limited interno: funziona a ogni sample rate (44.1–192 kHz), in mono o in stereo;
- latenza fissa di circa 40 ms, riportata all'host: FL Studio la compensa automaticamente;
- la riduzione è applicata con allineamento al campione, quindi a D-NOX parziale non ci sono effetti di filtro a pettine;
- uso CPU (modalità Voice) di circa il 4–8% di un core per canale. Sulle tracce mono, anche se messe su un canale stereo, la rete lavora una volta sola. L'interfaccia è pre-renderizzata, quindi i misuratori costano pochissimo;
- il modello è incorporato nel plugin: nessun file esterno, nessuna connessione internet;
- se il motore neurale avesse un problema, il plugin passa il segnale pulito invece di bloccare la DAW.

## Download e installazione

Scarica lo zip per il tuo sistema dalla pagina **[Releases](../../releases)** (oppure, per l'ultima build, da **Actions → ultima esecuzione → Artifacts**).

**macOS** (VST3 + Audio Unit)

Il plugin non è firmato con un certificato Apple Developer, quindi macOS mostra *"Apple non può verificare…"* con il pulsante *Sposta nel Cestino*. Clicca **Fine** e poi:
1. Apri il Terminale, scrivi `xattr -cr ` (con uno spazio finale), trascina nella finestra la cartella `Alpha D-NOX` estratta dallo zip e premi Invio.
2. Fai doppio clic su `install-macos.command` e inserisci la password del Mac. Lo script installa in `/Library/Audio/Plug-Ins/VST3` e `/Library/Audio/Plug-Ins/Components`.
3. Se l'avviso compare ancora, vai in *Impostazioni di Sistema → Privacy e sicurezza* e clicca **Apri comunque**.
4. **FL Studio**: *Options → Manage plugins → Find more plugins*. **DaVinci Resolve**: riavvialo; il plugin è in *Fairlight → Effects → Audio FX*. Se non compare, controlla *Preferences → System → Audio Plugins*.

Per eliminare del tutto l'avviso serve firmare e notarizzare il plugin con un account Apple Developer (99 $/anno). La pipeline può essere estesa per farlo in automatico.

**Windows**
1. Copia la cartella `Alpha D-NOX.vst3` in `C:\Program Files\Common Files\VST3`. In alternativa, fai clic destro su `install-windows.bat` e scegli **Esegui come amministratore**.
2. In FL Studio: *Options → Manage plugins → Find more plugins*.

## App stand-alone

Alpha D-NOX funziona anche **senza DAW**: su Mac l'app *Alpha D-NOX* va in Applicazioni, su Windows c'è `Alpha D-NOX.exe`. Sotto l'interfaccia del plugin c'è una barra per i file:

- **OPEN** (o trascina un file sulla finestra): apre audio (WAV, AIFF, FLAC, MP3, OGG, M4A…) e **video** (MP4, MOV, MKV…). Per i video serve [ffmpeg](https://ffmpeg.org) (`brew install ffmpeg` / `winget install Gyan.FFmpeg`).
- **▶**: ascolti il file pulito; puoi regolare le manopole mentre suona, e con BYPASS confronti con l'originale. Clicca sulla barra del tempo per spostarti.
- **EXPORT**: salva il file intero pulito con le impostazioni attuali, senza mai sovrascrivere l'originale. Un audio diventa WAV/FLAC/AIFF a 24 bit, mentre un video viene salvato nello stesso formato con l'immagine copiata identica.
- **LIVE**: pulisce in tempo reale l'ingresso della scheda audio, per esempio un microfono, per dirette o registrazioni. Usa le cuffie per evitare il ritorno. Scheda audio e ingressi si scelgono da *Options → Audio/MIDI Settings*.

![Alpha D-NOX - app](docs/screenshot-app.png)

## Riga di comando, video e Claude Code

Oltre al plugin c'è **`dnox`**, la versione da riga di comando con lo stesso motore (zip `Alpha-D-NOX-CLI-*` nelle release). Lo zip contiene anche `dnox_video.py`, che pulisce l'audio dei video tramite ffmpeg senza ricodificare l'immagine, e una **skill per Claude Code**. Così in un flusso di montaggio basta chiedere a Claude "togli il rumore di fondo da questo video".

```bash
dnox input.wav output.wav --preset "Podcast Clean"
python3 dnox_video.py intervista.mp4 intervista_pulita.mp4 --source voice --amount 80
```

Guida completa: [docs/INTEGRATION.md](docs/INTEGRATION.md).

## Compilare dai sorgenti

I binari vengono compilati automaticamente da GitHub Actions (`.github/workflows/build.yml`) a ogni push su `main`. La release `vX.Y.Z` viene creata o aggiornata in automatico con la versione indicata in `CMakeLists.txt`.

Per compilare in locale servono CMake ≥ 3.22, un compilatore C++17 (Xcode o Visual Studio 2022) e Rust (`rustup`):

```bash
# macOS (universal)
rustup target add aarch64-apple-darwin x86_64-apple-darwin
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release

# Windows
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Il plugin si trova in `build/AlphaDNOX_artefacts/Release/VST3/` (e `AU/` su Mac). Il programma `dnox_engine_tests` verifica latenza, allineamento,
assenza di dropout a ogni sample rate, il percorso di restauro musicale e la riduzione del rumore della rete reale.

### Struttura

```
native/dnox_df/     wrapper Rust (C API, a prova di panic) attorno a DeepFilterNet3, modello incorporato
Source/dsp/         motore C++: ricampionamento, FIFO a latenza costante, crossover LR4 a 5 bande,
                    restauro musicale (de-click, de-hum, de-hiss STFT)
native/vendor/      tract-linalg 0.21.4 con kernel Apple AMX disattivati (stabilità su Apple Silicon)
Source/ui/          grafica (look & feel, VU, scope, LCD, terminale)
Source/             processor JUCE, parametri e preset, editor
tests/              test del motore
```

## Licenze

- Codice di Alpha D-NOX: © Alpha Audio.
- [JUCE 8](https://juce.com) è distribuito con licenza AGPLv3 o commerciale. Per uso personale non c'è problema. Se intendi **vendere o distribuire** il plugin a codice chiuso, ti serve una licenza JUCE adeguata (per piccoli fatturati è gratuita: verifica le condizioni su juce.com).
- DeepFilterNet (codice e modello): MIT / Apache-2.0, © Hendrik Schröter.
- tract: MIT / Apache-2.0, © Sonos.
- Font: Black Ops One, Rajdhani, Share Tech Mono — SIL Open Font License (vedi `assets/fonts/`).
- VST è un marchio di Steinberg Media Technologies GmbH.
