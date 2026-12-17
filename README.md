# POSHTEN
**Physical Modeling Piano VST by fiftyONE3**

Pijanino koje se u potpunosti računa matematički, u realnom vremenu, **bez ijednog sempla**.
Svaki ton nastaje simulacijom žica, čekića, prigušivača, rezonantne ploče, kućišta, mehanike i samog pijaniste.

---

## Šta je urađeno (verzija 0.4 — faza 2 od 7)

| Dio | Stanje |
|---|---|
| String Engine: digital waveguide, 1–3 žice po tipki, neharmoničnost (disperzija), stretch štim | ✅ |
| Hammer Engine: nelinearni filc F = K·(δ^p + α·dδ^p/dt), kontinuirana dinamika iz velocity-ja | ✅ |
| Soundboard: modalna sinteza (56 modova) + sprega žica preko mosta (dvostepeno opadanje) | ✅ |
| Sympathetic Resonance: 88 slobodnih žica pobuđenih mostom | ✅ |
| Damper Engine: half-pedaling, sostenuto, najviše tipke bez prigušivača (kao pravi pijanino) | ✅ |
| Cabinet: rezonancije kutije + rane refleksije | ✅ |
| Mechanical Noise: tipke, filc čekića, prigušivači, pedale, škripa, zujanje labavih djelova | ✅ |
| Performer: disanje, stolica, pokreti ruku kroz vazduh, odjeća | ✅ |
| Reverb: ROOM / HALL / CATHEDRAL (FDN) | ✅ |
| Pitch bend **−24 … +24** polutona, Mod wheel (Vibrato / Tremolo / Brightness / Age), Sustain pedala | ✅ |
| MPE (lower zone: po-notni bend, pritisak, timbre CC74) | ✅ |
| MIDI Learn za svaku kontrolu, MIDI IN + MIDI OUT (thru + povratni CC) | ✅ |
| Sve kontrole automatizabilne u DAW-u, modulacija sinhronizovana sa tempom | ✅ |
| 40 fabričkih preseta + korisnički preseti, NEW / VINTAGE / DAMAGED, RANDOM | ✅ |
| **2 vintage analogna oscilatora**, 12 izvora: Sine, Triangle, Saw, Square, Pulse (PWM), SuperSaw, Organ, Strings, Choir, SyncSaw, FM Bell, Noise; Octave, Semi, Fine, Shape, Analog Drift, Pan | ✅ |
| **100 preseta po oscilatoru** (knob PRESET u svakom oscilatoru) | ✅ |
| Svaki oscilator ima svoj vintage 4-polni ladder filter (Cutoff, Reso, Env Amt, Keytrack, Drive) i svoj ADSR | ✅ |
| **3 ADSR:** PIANO (na physical modeling), OSC 1, OSC 2 (ADSR oscilatora pokreće i jačinu i filter) | ✅ |
| Zasebna jačina u master miksu: PIANO LEVEL, OSC 1 LEVEL, OSC 2 LEVEL + MASTER | ✅ |
| Vintage GUI, antracit, proporcija 6U racka, **samo knobovi, tri kolone: PIANO · OSC 1 · OSC 2**, **skalabilan 50–200%**, logo fiftyONE3 | ✅ |
| VST3 (Win/Mac/Linux), AU (Mac), Standalone | ✅ kod; testiran Linux VST3 build |

Izmjereno: štim tačan na ±1 cent duž cijele klavijature, CPU ≈ 3–4% jednog jezgra za tipično sviranje.

---

## Build

Potrebno: **CMake 3.22+**, C++17 kompajler (Xcode na macOS-u, Visual Studio 2022 na Windows-u). JUCE 8 se preuzima automatski.

**macOS** (VST3 + AU + Standalone, Universal Binary):
```bash
cmake -B build -G Xcode
cmake --build build --config Release
```

**Windows** (VST3 + Standalone):
```bat
cmake -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
```

Gotov plugin je u `build/POSHTEN_artefacts/Release/VST3/POSHTEN.vst3` → kopirajte ga u
`/Library/Audio/Plug-Ins/VST3` (Mac) ili `C:\Program Files\Common Files\VST3` (Windows).

Ako već imate JUCE: `-DPOSHTEN_JUCE_PATH=/putanja/do/JUCE`.

**Logo:** `Resources/logo.png` (providna pozadina, boja slova) se automatski ugrađuje u gornji lijevi ugao.

**Test alati:**
- `poshten_render demo demo.wav` — renderuje muzički demo samo iz DSP engine-a (bez JUCE-a).
- `-DPOSHTEN_BUILD_TESTS=ON` → `poshten_plugin_test` provjerava MIDI, MIDI Learn, MIDI out, MPE, stanje i pravi snimke GUI-ja.

---

## Korišćenje

- **PIANO ADSR:** Attack = mekši ulaz, Decay/Sustain = oblikovanje opadanja (Sustain 100% = prirodno), Release = sporiji prigušivači nakon otpuštanja (0 = prirodno).
- **Oscilatori:** PRESET knob bira jedan od 100 preseta; preset postavlja i filter i ADSR tog oscilatora; LEVEL u sekciji SOURCE je jačina oscilatora u master miksu. Oscilatori ne prolaze kroz rezonantnu ploču, ali prolaze kroz reverb.
- **MIDI Learn:** desni klik na bilo koji knob → *MIDI Learn* → pomjerite kontroler. Kazaljka knoba treperi narandžasto dok uči. Mapiranja se čuvaju u projektu.
- **MIDI OUT:** prosljeđuje sve note/CC i šalje vrijednosti naučenih kontrola nazad (za motorizovane i LED kontrolere).
- **Pitch bend:** opseg dugmetom **BEND ±** (0–24 polutona).
- **Mod wheel:** cilj se bira u *MOD:* meniju; **SYNC** veže brzinu za tempo DAW-a.
- **Pedale:** CC64 sustain (sa half-pedalingom), CC66 sostenuto, CC67 soft; ili dugmad desno od klavijature.
- **MPE:** uključite **MPE**; kanal 1 je master, kanali 2–16 nose po-notni bend (opseg **MPE ±**), pritisak (produžava ton) i CC74 (boja).
- **Skaliranje:** povucite donji desni ugao ili izaberite *ZOOM*. Veličina se pamti.
- **Dvostruki klik** na kontrolu vraća podrazumijevanu vrijednost.

Standardni CC: 1 mod, 11 expression, 64/66/67 pedale, 74 timbre, 120/123 all sound/notes off.

---

## Struktura (od v0.6: tri engine-a)

```
POSHTEN/
├── CMakeLists.txt
├── Source/dsp/                      ← zvučni dio (čist C++17, bez JUCE-a)
│   ├── PoshtenSynth.h               ← router nota, 3 engine-a, globalni mikser, MASTER, limiter
│   ├── common/                      ← DspUtil, Adsr, Reverb (FDN), EngineCommon (interfejs engine-a)
│   ├── physical/                    ← ENGINE 1: PhysicalEngine, PianoVoice, KeyModel, Resonance, NoiseEngine
│   ├── spectral/                    ← ENGINE 2: SpectralEngine (faza 3)
│   └── voltage/                     ← ENGINE 3: VoltageEngine, VintageOsc (12 izvora, ladder filter)
├── Source/plugin/                   ← JUCE: parametri (ID-jevi glb./phy./vlt.), MIDI, MPE, MIDI Learn, preseti, GUI
├── tools/                           ← render alati, 16 audio primjera, test plugina
│   └── audit/                       ← mjerenja CPU/RAM, stres test, testovi faze 2
├── docs/SPEC.md                     ← modeli i jednačine
└── Resources/logo.png
```

Tok signala: MIDI → router (po engine-u: ON, kanal, opseg tipki, transpozicija) → PHYSICAL / SPECTRAL / VOLTAGE → globalni mikser → GLOBAL MASTER → zaštitni limiter (−1 dBFS, 1 ms unaprijed) → izlaz.

**Testovi:** `poshten_plugin_test` (21 provjera, potreban `-DPOSHTEN_BUILD_TESTS=ON`) i `tools/audit/phase2_tests.cpp` (18 provjera; `g++ -O2 -std=c++17 tools/audit/phase2_tests.cpp`).

## Sledeći koraci

1. Slušanje i fino podešavanje zvuka (voicing po registrima, karakter čekića, odnos ploče i direktnog zvuka).
2. Klavijatura u GUI-ju (privremeno uklonjena), polifoni aftertouch i dodatna MPE podešavanja (upper zone, RPN 6).
3. Optimizacija (SIMD za glasove) i oversampling čekića za ekstremni fortissimo.
4. Potpisivanje/notarizacija za macOS i installer.


## Faza 3 (v0.6): novo
- `Source/dsp/spectral/SpectralEngine.h`: ENGINE 2 SPECTRAL (Tine 73, Tine 78 Suitcase, Reed 200, Electric Grand, FM EP), 61 parametar (12 glavnih + 49 EDIT u 10 sekcija), tabela u `Source/plugin/SpectralParamTable.h`
- `Source/dsp/common/Arpeggiator.h`: Juno-60 arpeggiator (Up/Down/Up-Down/Random, 1–4 okt., 8 podjela, tempo sync ili Hz, gate, hold), jedan po engine-u
- `Source/dsp/voltage/Shimmer.h`: SHIMMER (FDN + granularni pitch shifter u petlji), 13 parametara
- VOLTAGE interakcija: hard sync B→A, FM A→B, ring A×B
- Testovi: `tools/audit/arp_tests.cpp`, `tools/audit/phase3_tests.cpp`, plugin smoke test proširen

## Faza 4 (v0.6): GUI
- Zaglavlje + tri rack modula jedan ispod drugog: PHYSICAL (crni, Ferris), SPECTRAL (bijeli, EMT 140), VOLTAGE (sivo-plavi, Singer)
- 1600 × 1000 na 100 %, zoom 50–150 % (meni ZOOM ili povlačenje ugla); prvo otvaranje bira veličinu po ekranu
- Svih 200 parametara ima kontrolu; desni klik na knob ili prekidač = MIDI Learn
- SPECTRAL EDIT: overlay panel sa 49 parametara u 10 sekcija
- Fontovi (OFL, ugrađeni): Anton (naslovi), Fira Sans (oznake) — licence u `Resources/fonts/`

## Faza 5 (v0.7): preseti
- Fabričke banke: 3 × 300 preseta (10 kategorija × 30 po engine-u), `Source/presets/FactoryBanks.h`
- Pravila (kategorije, opsezi, koherentnost, imena): `Source/presets/PresetRules.h`; RANDOM: `Source/presets/EnginePresets.h`
- Generator + validacija kroz pravi procesor: `tools/presets/GenerateFactoryBanks.cpp` (target `poshten_preset_gen`, uz `-DPOSHTEN_BUILD_TESTS=ON`)
  ```
  cd tools/presets/out
  poshten_preset_gen 0 bank_phy.inc
  poshten_preset_gen 1 bank_spc.inc bank_phy.inc
  poshten_preset_gen 2 bank_vlt.inc bank_phy.inc bank_spc.inc
  python3 ../merge_banks.py . ../../../Source/presets/FactoryBanks.h
  poshten_preset_gen <engine> - --random 100     # provjera globalnog RANDOM-a
  poshten_preset_gen <engine> tura.wav --tour    # audio tura kategorija
  ```
- Korisnički preseti (`Source/plugin/UserPresets.*`): Documents/fiftyONE3/POSHTEN/Presets/{Full,Physical,Spectral,Voltage}, do 300 po opsegu
- PRESET BROWSER (`Source/plugin/PresetBrowser.*`): opsezi, kategorije, pretraga, LOAD / SAVE / SAVE AS / RENAME / DELETE / IMPORT / EXPORT / RANDOM

## Faza 6 (v0.8): optimizacija i testovi
- CPU: sva 3 engine-a × 32 note 42 % → 30 %, SPECTRAL ×3.4 brži; RAM 11 MB (48 kHz)
- Ispravljen nestabilan čekić u visokom registru (NaN / preglasan C7–C8): 16 pod-koraka, adaptivno do 64
- Novi alati: `tools/audit/PluginBench.cpp` (CPU/RAM kroz plugin), `tools/audit/PluginStress.cpp` (13 stres provjera)
- Sanitizeri: `cmake -DPOSHTEN_SANITIZE=ON -DPOSHTEN_BUILD_TESTS=ON …` (AddressSanitizer + UBSan)
- Specifikacija ažurirana za tri engine-a: `docs/SPEC.md`
