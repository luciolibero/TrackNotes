# TrackNotes by CQLab

Plugin audio multipiattaforma (**VST3**, **AU** su macOS, **AAX** per Pro Tools e **Standalone**) realizzato in **C++17 / JUCE 8** da **CQLab** (produttore nella DAW: `CQLab`, Bundle ID: `com.lucioardito.tracknotes`) per annotare note testuali e allegare foto dei settaggi direttamente sulle tracce della tua DAW.

Tutte le informazioni — titolo, testo e immagini compresse — vengono serializzate **direttamente nello stato binario del plugin salvato nel file di progetto della DAW** (`.als`, `.logicx`, `.ptx`, `.cpr`, `.rpp`, `.song`, ecc.), così da poter essere richiamate in qualsiasi momento in futuro senza dipendere da cartelle o file esterni.

> **Download pronti all'uso (macOS VST3+AU+AAX, Windows VST3+AAX, Linux VST3):** scarica i pacchetti dalla pagina [**Releases**](https://github.com/luciolibero/TrackNotes/releases/latest) (nessun login GitHub richiesto).  
> **Supporta il progetto su Ko-fi:** [ko-fi.com/lucio54341](https://ko-fi.com/lucio54341)

---

## Funzionalità principali

- **Live Room Companion — Import Wi-Fi QR multi-traccia da smartphone (`v2.0.0`)**:
  - Pulsante **`QR`** nella barra superiore: avvia un mini-server HTTP locale sulla tua rete Wi-Fi (**zero cloud, zero app da installare**, token casuale monouso e auto-spegnimento dopo 15 minuti di inattività).
  - Scansionando il QR con iPhone o Android apri una pagina mobile scura da cui puoi **scegliere su quale traccia TrackNotes della DAW inviare**, scattare foto di microfonazioni/ampli, inviare note vocali o aggiungere note testuali rapide direttamente dalla sala ripresa!
- **Note vocali / Audio Memo integrati nella traccia (`v2.0.0`)**:
  - Tripla acquisizione senza conflitti ASIO/CoreAudio: **(1)** registra direttamente dal bus audio della traccia DAW (`Rec DAW`), **(2)** Drag & Drop / Import di file audio (`.wav`, `.mp3`, `.m4a`, `.ogg`, `.flac`, `.aiff`), **(3)** invio dallo smartphone via QR Wi-Fi.
  - Compressione automatica in **Ogg Vorbis 24 kHz mono** (max 60s, ~6–10 KB/s), anteprima waveform con riproduzione lock-free sul bus DAW, salvataggio nativo nel progetto e pulsante **`WAV`** per esportare.
- **Salvataggio nativo nel progetto DAW**: implementa `getStateInformation` / `setStateInformation` con formato binario versionato (`TNOT`) senza overhead Base64 e notifica automatica alla DAW (`updateHostDisplay`) quando il contenuto cambia.
- **Pass-through audio trasparente (0 latenza)**: il thread audio non esegue allocazioni né lock, supporta elaborazione `float` e `double` e qualsiasi configurazione simmetrica di canali (Mono, Stereo, 5.1, ecc.).
- **Compressione e ridimensionamento automatico delle immagini**:
  - **Compatto**: max `1024 px`, JPEG 68% (~40–100 KB per foto)
  - **Bilanciato** *(predefinito)*: max `1600 px`, JPEG 78% (~100–250 KB — ideale per leggere scritte e posizioni dei potenziometri)
  - **Alta**: max `2400 px`, JPEG 88%
  - Pulsante **Ricomp.** per ricomprimere tutte le immagini già inserite cambiando preset, e contatore in tempo reale dell'ingombro nello stato della DAW.
- **Galleria, Lightbox con Zoom & Annotazioni grafiche vettoriali (`v1.4.0`)**:
  - Drag & drop diretto sul plugin (immagini PNG/JPG/GIF/BMP/TIFF o schede `.tracknotes`) oppure selettore file asincrono, con **correzione automatica dell'orientamento EXIF** per le foto da smartphone.
  - Anteprima a schermo intero con zoom fino a 500% (rotella mouse / doppio clic), pan tramite trascinamento, **rotazione 90° (`Ruota`)**, didascalie editabili, riordinamento, eliminazione e **Salva JPG**.
  - **Strumenti di annotazione non distruttivi** sopra la foto: **Freccia**, **Cerchio**, **Box**, **Etichetta testo** (*es. `Gain 6.5`, `Fase INV`, `3 cm`*) e **Matita libera** in 4 colori ad alto contrasto + **Undo (`Ctrl+Z`)** e **Pulisci**. Le annotazioni ruotano automaticamente con `Ruota 90°`, si vedono sulle miniature e vengono esportate nitide sia in **`Salva JPG`** che nel **PDF di sessione**!
- **Template da studio rapidi & Template personalizzati (`v1.3.0`)**:
  - 6 template integrati pronti per la sala (*Batteria / Live Room, Chitarra / Ampli & Cab, Basso / Ampli + DI, Voce / Vocal Chain, Synth / Outboard Rack, Note di Mix*).
  - Funzione **`Salva scheda corrente come mio template...`** (`.tnplate` salvati localmente sul computer e condivisi tra tutte le tue DAW e progetti futuri).
- **Stato traccia, Tag rapidi & Checklist recall interattiva (`v1.3.0`)**:
  - Badge **Stato** per ogni traccia (*Da registrare, In corso, Da rifare, OK*), **Tag rapidi** cliccabili (es. `#Batteria`, `#Outboard`, `#Overdub`) e **Checklist di recall** spuntabile con avanzamento (`2/4`) — tutto salvato nel progetto DAW e incluso nel PDF.
- **Panoramica Live Sessione (`Sessione (N)`, `v1.3.0`)**:
  - Switch superiore **`Traccia | Sessione (N)`** per vedere, cercare, filtrare per stato/tag, spuntare checklist, aprire le foto nel Lightbox e **modificare in tempo reale** qualsiasi istanza TrackNotes caricata nella DAW da un'unica finestra.
- **Esportazione PDF di tutta la sessione DAW (completo o filtrato)**:
  - Rileva automaticamente tutte le istanze di **TrackNotes** caricate nella sessione della DAW (con nome e colore traccia forniti dalla DAW) e mostra il contatore in tempo reale nella barra inferiore.
  - Genera un **PDF A4 multipagina** pronto per stampa o archivio con stato traccia, tag, checklist, note e foto — per tutta la sessione, solo per le tracce filtrate (es. *solo Da rifare*) oppure per la singola traccia, in modalità **Note + Immagini**, **Solo Note** o **Solo Immagini**.
  - *(Nota: rileva tutte le istanze caricate nello stesso processo host della DAW — comportamento standard su Pro Tools, Logic Pro, Cubase, Ableton Live, Studio One, FL Studio e Reaper predefinito.)*
- **Esportazione e importazione tra progetti (`.tracknotes`)**:
  - Esporta una scheda completa (note, stato, tag, checklist + immagini) in un singolo file `.tracknotes`.
  - Importa in un'altra traccia o in un'altra DAW scegliendo se **sostituire** la scheda corrente oppure **unire** note e immagini.
- **Interfaccia bilingue `IT / EN`, Guida rapida (`?`) e supporto Ko-fi**:
  - Selettore lingua **`IT / EN`** in alto (salvato nelle preferenze locali) e pulsante **`?`** con guida rapida e link diretto a [Ko-fi (`ko-fi.com/lucio54341`)](https://ko-fi.com/lucio54341).

---

## Requisiti di compilazione

- **CMake** >= 3.22
- **Compilatore C++17** (Xcode su macOS, Visual Studio 2022 su Windows, GCC/Clang su Linux)
- **Connessione internet** alla prima configurazione (CMake scarica automaticamente JUCE `8.0.17-security` via `FetchContent`; in alternativa passa `-DJUCE_DIR=/percorso/a/JUCE`).

---

## Compilazione

### macOS (VST3 + AU Universal `arm64` / `x86_64`)

```bash
cmake -B build -G Xcode \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  -DTRACKNOTES_COPY_PLUGIN_AFTER_BUILD=ON

cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

I plugin vengono generati in:
- `build/TrackNotes_artefacts/Release/VST3/TrackNotes.vst3`
- `build/TrackNotes_artefacts/Release/AU/TrackNotes.component`

Percorsi di installazione standard su macOS:
- VST3: `~/Library/Audio/Plug-Ins/VST3/` (o `/Library/Audio/Plug-Ins/VST3/`)
- AU: `~/Library/Audio/Plug-Ins/Components/` (o `/Library/Audio/Plug-Ins/Components/`)

> **Installazione automatica dal pacchetto precompilato:** lo ZIP macOS include [`Installa-TrackNotes.command`](Packaging/macOS/Installa-TrackNotes.command) che copia VST3, AU e Standalone nelle cartelle corrette, rimuove la quarantena Gatekeeper (`xattr -cr`), applica la firma locale `ad-hoc` (`codesign`) e aggiorna la cache AU (`AudioComponentRegistrar`). Fai **Tasto destro → Apri** sullo script.

---

### Windows (VST3 x64)

Apri **Developer Command Prompt for VS 2022** (o PowerShell con Visual Studio 2022 installato):

```powershell
cmake -B build -A x64 -DTRACKNOTES_COPY_PLUGIN_AFTER_BUILD=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Plugin generato in:
- `build\TrackNotes_artefacts\Release\VST3\TrackNotes.vst3`

Percorso di installazione standard su Windows:
- `C:\Program Files\Common Files\VST3\TrackNotes.vst3`

---

### Linux (VST3 x64)

```bash
sudo apt-get install -y cmake ninja-build pkg-config \
  libasound2-dev libfreetype-dev libfontconfig-dev \
  libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev \
  libxcomposite-dev libgl-dev

cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Plugin generato in:
- `build/TrackNotes_artefacts/Release/VST3/TrackNotes.vst3` (da copiare in `~/.vst3/`).

---

### Formato AAX (Pro Tools — macOS e Windows)

Grazie a **JUCE 8** (che include l'SDK Avid AAX con licenza GPLv3), il formato **AAX (`TrackNotes.aaxplugin`) viene compilato automaticamente** sia su macOS che su Windows senza dover scaricare separatamente l'SDK!

- Se desideri usare una tua copia personalizzata/commerciale dell'Avid AAX SDK, puoi comunque passarla con `-DAAX_SDK_PATH="/percorso/al/AAX_SDK"`.
- Per disabilitare la compilazione AAX localmente, passa `-DTRACKNOTES_BUILD_AAX=OFF`.

**Firma digitale per Pro Tools Retail**:
- **Pro Tools Developer Build** carica direttamente il bundle `TrackNotes.aaxplugin` non firmato per test e sviluppo.
- **Pro Tools Retail** (versione commerciale) richiede la firma del bundle `.aaxplugin` tramite **PACE Eden / iLok WrapTool** (`wraptool sign ...`).

Percorsi di installazione AAX:
- macOS: `/Library/Application Support/Avid/Audio/Plug-Ins/TrackNotes.aaxplugin`
- Windows: `C:\Program Files\Common Files\Avid\Audio\Plug-Ins\TrackNotes.aaxplugin`

---

## Build automatiche su GitHub Actions

Il repository include già [`.github/workflows/build.yml`](.github/workflows/build.yml): se carichi il progetto su GitHub, GitHub Actions compila automaticamente e carica come artefatti scaricabili:
- **macOS**: `TrackNotes.vst3` + `TrackNotes.component` (Universal Apple Silicon + Intel)
- **Windows**: `TrackNotes.vst3` (x64)
- **Linux**: `TrackNotes.vst3` (x64)

---

## Struttura del progetto

```text
TrackNotes/
├── CMakeLists.txt
├── .github/workflows/build.yml
├── Source/
│   ├── Model/
│   │   ├── ImageCompressor.{h,cpp}      # Ridimensionamento e compressione JPEG
│   │   ├── NoteImage.h                  # Struttura dati immagine incorporata
│   │   └── NoteDocument.{h,cpp}         # Modello stato, serializzazione DAW e .tracknotes
│   ├── UI/
│   │   ├── Theme.{h,cpp}                # Palette dark studio e LookAndFeel
│   │   ├── SettingsBar.{h,cpp}          # Barra titolo, preset compressione, Esporta/Importa
│   │   ├── ImageGalleryComponent.{h,cpp}# Griglia miniature responsive e dropzone
│   │   └── ImageLightbox.{h,cpp}        # Visualizzatore zoom/pan, didascalia, Salva JPG
│   ├── PluginProcessor.{h,cpp}          # Pass-through audio 0-latenza e persistenza DAW
│   └── PluginEditor.{h,cpp}             # Interfaccia ridimensionabile e drag & drop
└── Tests/
    └── TrackNotesTests.cpp              # Test automatici su compressione, stato DAW e audio
```

---

## Licenza

Distribuito con licenza **GNU General Public License v3.0 (GPLv3)** — vedi [`LICENSE`](LICENSE).  
Copyright © CQLab · [Ko-fi](https://ko-fi.com/lucio54341)

