# POSHTEN
**Physical Modeling Piano VST by fiftyONE3** · verzija 1.0

Hibridni instrument sa tri engine-a koji se računaju u realnom vremenu, **bez ijednog sempla**:

| Engine | Šta je | Glavno |
|---|---|---|
| **PHYSICAL** | pijanino simuliran fizički | waveguide žice, nelinearni čekić (Chaigne–Askenfelt), rezonantna ploča (96 modova), 88 simpatičkih žica, prigušivači i pedale, kućište, mehanički šumovi, reverb |
| **SPECTRAL** | električni klavir (inspirisan CP1) | Tine 73, Tine 78 Suitcase, Reed 200, Electric Grand, FM EP; 61 parametar, EDIT panel sa 10 sekcija, lanac efekata |
| **VOLTAGE** | dva vintage analogna oscilatora | 12 izvora, ladder filter i ADSR po oscilatoru, sync / FM / ring, SHIMMER reverb |

Svaki engine ima svoj MIDI kanal, opseg tipki, transpoziciju, nivo i Juno-60 arpeggiator (sinhronizovan sa DAW-om).
Fabrički preseti: **3 × 300** (10 kategorija po engine-u) + korisnički preseti i PRESET BROWSER.

---

## Preuzimanje

Gotovi build-ovi se prave automatski na GitHubu za svaku izmjenu koda:

1. Otvorite **[Actions → build](https://github.com/Kowloyd/poshten/actions/workflows/build.yml)** i kliknite posljednji uspješan (zeleni) build.
2. Na dnu stranice, u dijelu **Artifacts**, preuzmite paket za svoj sistem:
   - `POSHTEN-windows` — VST3 + Standalone (.exe), Windows 10/11 x64
   - `POSHTEN-macos` — VST3 + AU + Standalone (.app), Universal (Apple Silicon + Intel)
   - `POSHTEN-linux` — VST3 + Standalone, x64

Kad se objavi verzija (tag `v1.0.0` i dalje), isti paketi se pojavljuju i pod **Releases**.

## Instalacija

### Windows
1. Raspakujte `POSHTEN-windows.zip`.
2. Kopirajte folder **`POSHTEN.vst3`** u `C:\Program Files\Common Files\VST3\`.
3. U DAW-u pokrenite ponovno skeniranje VST3 plugina (npr. u Ableton-u: *Preferences → Plug-ins → Rescan*; u FL Studio-u: *Plugin manager → Find plugins*; u Reaper-u: *Preferences → VST → Re-scan*).
4. **Standalone:** pokrenite `POSHTEN.exe` direktno (podešavanje zvučne kartice i MIDI ulaza je u meniju *Options*).

Plugin nije potpisan sertifikatom, pa Windows SmartScreen pri prvom pokretanju `POSHTEN.exe` može prikazati upozorenje → *More info → Run anyway*. Visual C++ Redistributable nije potreban (runtime je ugrađen).

### macOS
1. Raspakujte `POSHTEN-macos.zip`.
2. Kopirajte:
   - `POSHTEN.vst3` → `~/Library/Audio/Plug-Ins/VST3/`
   - `POSHTEN.component` → `~/Library/Audio/Plug-Ins/Components/` (Logic, GarageBand i drugi AU hostovi)
   - `POSHTEN.app` → `/Applications/` (Standalone)
3. Build nije notarizovan kod Apple-a (za to je potreban Apple Developer nalog), pa macOS blokira fajlove preuzete sa interneta. U Terminalu jednom pokrenite:
   ```bash
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/POSHTEN.vst3 ~/Library/Audio/Plug-Ins/Components/POSHTEN.component /Applications/POSHTEN.app
   ```
4. Ponovo pokrenite DAW. U Logic-u se plugin nalazi pod *AU Instruments → fiftyONE3 → POSHTEN*.

### Linux
1. Raspakujte `POSHTEN-linux.zip`.
2. Kopirajte `POSHTEN.vst3` u `~/.vst3/`.
3. Standalone: `./POSHTEN` (potrebni su ALSA ili JACK, X11 i FreeType, koji su standardni na desktop distribucijama).

---

## Korišćenje — kratko

- **Gornji red (zaglavlje):** PRESET BROWSER, globalni RANDOM, MASTER, ZOOM (50–150 %; može i povlačenjem donjeg desnog ugla).
- **Tri modula jedan ispod drugog:** PHYSICAL (crni), SPECTRAL (bijeli), VOLTAGE (sivo-plavi). Svaki ima ON, LEVEL, MIDI kanal (ili Omni), opseg tipki, transpoziciju i arpeggiator.
- **SPECTRAL EDIT** otvara panel sa svih 49 detaljnih parametara.
- **MIDI Learn:** desni klik na bilo koji knob ili prekidač → *MIDI Learn* → pomjerite kontroler. Mapiranja se čuvaju u projektu.
- **Dvostruki klik** na kontrolu vraća podrazumijevanu vrijednost.
- **Pitch bend** do ±24 polutona, mod wheel, pedale CC64 (sustain, half-pedaling), CC66 (sostenuto), CC67 (soft), MPE (lower zone).
- **Korisnički preseti** se čuvaju u `Documents/fiftyONE3/POSHTEN/Presets/{Full,Physical,Spectral,Voltage}`.
- Sve kontrole su automatizabilne u DAW-u.

---

## Build iz izvornog koda

Potrebno: **CMake 3.22+** i C++17 kompajler (Visual Studio 2022 ili noviji / Xcode / GCC ili Clang). JUCE 8.0.4 se preuzima automatski.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release            # Windows: dodajte -A x64;  macOS: -G Xcode
cmake --build build --config Release
```

Rezultat: `build/POSHTEN_artefacts/Release/{VST3,AU,Standalone}`. Lokalna kopija JUCE-a: `-DPOSHTEN_JUCE_PATH=/putanja/do/JUCE`.

Na Linuxu su potrebni paketi: `libasound2-dev libjack-jackd2-dev libfreetype6-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libglu1-mesa-dev`.

### Testovi
Uz `-DPOSHTEN_BUILD_TESTS=ON` grade se:

| Program | Šta provjerava |
|---|---|
| `poshten_phase2_tests` | nezavisnost engine-a, ON/OFF bez klika, router nota, nivoi, limiter, CPU, RAM (17 provjera) |
| `poshten_phase3_tests` | SPECTRAL engine, VOLTAGE interakcija, SHIMMER (24 provjere) |
| `poshten_arp_tests` | arpeggiator (12 provjera) |
| `poshten_stress` | 13 stres scenarija kroz cijeli plugin (sve note, ekstremni parametri, 10 min sviranja, promjene sample rate-a i bafera, NaN zaštita) |
| `poshten_plugin_test` | MIDI, MIDI Learn, MIDI out, MPE, stanje, preseti, GUI na svim veličinama (59 provjera) |
| `poshten_bench` | CPU i RAM kroz plugin (mjerenje) |

GitHub Actions (`.github/workflows/build.yml`) na Windows-u, macOS-u i Linux-u pokreće sve ovo, zatim **pluginval** (strogost 10) i, na macOS-u, **auval**.
Sanitizeri: `-DPOSHTEN_SANITIZE=ON` (AddressSanitizer + UBSan, GCC/Clang).

---

## Struktura

```
POSHTEN/
├── CMakeLists.txt
├── .github/workflows/build.yml      ← CI: Windows, macOS, Linux + testovi + pluginval + auval
├── Source/dsp/                      ← zvuk (čist C++17, bez JUCE-a)
│   ├── PoshtenSynth.h               ← router nota, 3 engine-a, mikser, MASTER, limiter, NaN zaštita
│   ├── common/                      ← DspUtil, Adsr, Reverb (FDN), Arpeggiator
│   ├── physical/                    ← ENGINE 1
│   ├── spectral/                    ← ENGINE 2
│   └── voltage/                     ← ENGINE 3 (+ SHIMMER)
├── Source/plugin/                   ← JUCE: parametri, MIDI, MPE, MIDI Learn, preseti, GUI, browser
├── Source/presets/                  ← fabričke banke 3 × 300 i pravila
├── tools/                           ← testovi, mjerenja, generator preseta, demo snimci
├── docs/SPEC.md                     ← modeli, jednačine, tok signala
└── Resources/                       ← logo, fontovi (OFL)
```

Tok signala: MIDI → router (po engine-u: ON, kanal, opseg, transpozicija, arpeggiator) → PHYSICAL / SPECTRAL / VOLTAGE → mikser → MASTER → zaštitni limiter (−1 dBFS, 1 ms unaprijed) → izlaz.

## Istorija razvoja
- **v0.4–0.5 (faze 1–2):** audit, restrukturiranje u tri engine-a, ispravke headroom-a i alokacija.
- **v0.6 (faze 3–4):** SPECTRAL engine, arpeggiatori, VOLTAGE interakcija i SHIMMER; novi GUI sa tri rack modula.
- **v0.7 (faza 5):** 3 × 300 fabričkih preseta validiranih kroz pravi procesor, korisnički preseti, browser, inteligentni RANDOM.
- **v0.8 (faza 6):** optimizacija (CPU 42 % → 30 % za 3 × 32 note), stabilan čekić u visokom registru, stres testovi, sanitizeri.
- **v1.0 (faza 7):** build za Windows, macOS i Linux kroz GitHub Actions, pluginval strogost 10, ispravka vraćanja stanja prekidača u DAW-u, statički MSVC runtime, uputstvo za instalaciju.
