# Alpha D-NOX – integrazione in altri progetti (CLI, video, Claude Code)

🇮🇹 Italiano | [🇬🇧 English](#english)

Oltre al plugin VST3/AU, Alpha D-NOX esiste come **programma da riga di comando** (`dnox`). Usa lo stesso motore del plugin: rete neurale per la voce e restauro per la musica. Serve per automatizzare la pulizia dell'audio in un flusso di lavoro, per esempio un montaggio video fatto con Claude Code.

## Cosa c'è nello zip `Alpha-D-NOX-CLI-<sistema>.zip`

| File | A cosa serve |
|---|---|
| `dnox` / `dnox.exe` | elabora file WAV (qualsiasi sample rate, qualsiasi numero di canali) |
| `dnox_video.py` | elabora **video** e qualsiasi formato audio tramite ffmpeg: estrae l'audio, lo pulisce e lo rimette, copiando il video senza ricodificarlo |
| `SKILL.md` | skill pronta per Claude Code: "togli il rumore da questo video" |
| `INTEGRATION.md` | questa guida |

Per Mac è un binario Universal (Apple Silicon + Intel); per Windows è x64. Non serve installare nient'altro, a parte **ffmpeg** per i video e **Python 3** per lo script.

## Uso

```bash
# WAV
dnox input.wav output.wav --source voice --amount 80
dnox disco.wav restaurato.wav --preset "Vinyl Restore"

# Video (mp4, mov, mkv, …) e audio compressi (mp3, m4a, flac, …)
python3 dnox_video.py intervista.mp4 intervista_pulita.mp4 --preset "Podcast Clean"
python3 dnox_video.py canzone_vecchia.mp4 restaurata.mp4 --preset "78rpm Shellac"

# Per sentire solo il rumore che viene tolto
python3 dnox_video.py clip.mp4 solo_rumore.mp4 --noise-only
```

Opzioni principali (`dnox --help`, `dnox --list-presets`):

| Opzione | Valori |
|---|---|
| `--preset` | nome o numero (13 preset: 8 voce, 5 musica) |
| `--source` | `voice` (rete neurale) o `music` (restauro, non cancella la musica) |
| `--amount` | 0–100, quanto rumore togliere |
| `--character` | `natural`/`focus` (musica: `gentle`/`strong`) |
| `--hiss` `--click` `--hum` | `on`/`off` (solo music) |
| `--multiband` | `b1,b2,b3,b4,b5` quantità per banda 0–100 |
| `--gain` | guadagno in uscita in dB |
| `--noise-only` | scrive solo il rumore rimosso |
| `--bits` | `16`, `24`, `32`, `f32` (default: come l'ingresso) |
| `--json` | riepilogo leggibile da programmi (stdout) |

Garanzie:
- l'uscita ha la stessa durata, lo stesso sample rate e gli stessi canali dell'ingresso ed è **allineata al campione**: nessuno sfasamento con il video;
- il video viene copiato bit per bit;
- lingua, titolo e flag "default" delle tracce audio restano invariati;
- la velocità è molto superiore al tempo reale: un minuto di audio richiede pochi secondi.

Codici di uscita:

| Codice | Significato |
|---|---|
| 0 | ok |
| 1 | argomenti errati |
| 2 | file d'ingresso non leggibile |
| 3 | motore neurale non avviato |
| 4 | errore di scrittura |

## Integrazione in un "kit" per Claude Code

1. Metti `dnox`, `dnox_video.py` e `SKILL.md` nel kit, per esempio in `tools/dnox/` e `.claude/skills/alpha-dnox/SKILL.md`. In alternativa, fai scaricare lo zip al primo uso: con `curl` macOS non applica la quarantena, quindi non compare l'avviso di Gatekeeper.
2. Adatta nella skill il percorso degli strumenti (`$KIT_TOOLS/dnox`).
3. A quel punto chi usa il kit può scrivere a Claude "togli il rumore di fondo dal video", "pulisci l'audio dell'intervista" oppure "restaura l'audio di questa vecchia canzone". Claude sceglie la modalità, esegue `dnox_video.py` e restituisce un nuovo file, lasciando intatto l'originale.
4. Per un'app di montaggio come "kitcut": se l'app può lanciare comandi o ffmpeg, basta chiamare `dnox_video.py` o `dnox` su una clip, oppure sull'audio esportato, e ricaricare il risultato. Se invece l'app gira solo nel browser, servirebbe una versione WebAssembly del motore: si può fare, ma richiede un lavoro separato.

Consiglio per il montaggio: la modalità `voice` toglie tutto ciò che non è voce, **musica compresa**. Applicala alle clip con il parlato **prima** di aggiungere la musica, oppure usa `music` sui brani.

### Download

Le release sono sul repository GitHub. **Il repository è privato**: chi usa il kit non può scaricare gli zip senza accesso. Ci sono tre soluzioni:
- includere i binari direttamente nel kit (le licenze lo permettono, vedi sotto);
- rendere pubblico il repository o solo le release;
- dare l'accesso al repository a chi deve scaricare.

### Licenze

La versione da riga di comando **non usa JUCE**: contiene solo il codice di Alpha D-NOX, DeepFilterNet (MIT/Apache-2.0) e tract (MIT/Apache-2.0). Si può quindi includere liberamente in altri progetti, mantenendo le note di licenza di DeepFilterNet e tract.

---

<a name="english"></a>
## English

`dnox` is the command line version of Alpha D-NOX: same engine as the plugin, no GUI, no JUCE.

- `dnox in.wav out.wav [--preset NAME] [--source voice|music] [--amount 0-100] …`: WAV at any sample rate and channel count; the output is the same length and sample-aligned.
- `python3 dnox_video.py in.mp4 out.mp4 [dnox options]`: cleans every audio track of a video (or any audio file ffmpeg reads) and copies the video stream bit-exactly. Requires ffmpeg and Python 3.
- `SKILL.md`: a ready-made Claude Code skill, so users of a Claude Code video kit can simply ask "remove the background noise from this video".
- `voice` removes everything that is not speech, **music included**; use `music` (restoration: hiss, clicks, hum) for songs and old recordings.
- Exit codes: 0 ok, 1 bad arguments, 2 unreadable input, 3 neural engine failure, 4 write error.
- Downloading with `curl` avoids the macOS quarantine flag (no Gatekeeper prompt). The GitHub repository is private: bundle the binaries in your kit or grant access.
- License: the CLI contains only Alpha D-NOX code plus DeepFilterNet and tract (both MIT/Apache-2.0), so it can be bundled freely.
