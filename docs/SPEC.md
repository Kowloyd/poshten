# POSHTEN — inženjerska specifikacija (v0.8)

POSHTEN je hibridni instrument sa tri engine-a koji se računaju u realnom vremenu, bez ijednog snimljenog zvuka:
**PHYSICAL** (fizički model pijanina), **SPECTRAL** (električni klavir iz spektralnih komponenti) i **VOLTAGE**
(dva vintage analogna oscilatora sa SHIMMER efektom). Ovaj dokument opisuje algoritme u `Source/dsp/`.

## 1. Arhitektura (`PoshtenSynth.h`)

```
MIDI ─► rutiranje po engine-u (ON, kanal/Omni, opseg tipki, transpozicija, velocity kriva)
          ├─► ARP (PHYSICAL) ─► PHYSICAL ─┐
          ├─► ARP (SPECTRAL) ─► SPECTRAL ─┼─► mikser (LEVEL, glatko ON/OFF 12 ms) ─► modulacija (vibrato/tremolo/brightness)
          └─► ARP (VOLTAGE)  ─► VOLTAGE ──┘        ─► MASTER ─► DC blocker ─► limiter (1 ms lookahead, plafon −1 dBFS) ─► izlaz
```

- Događaji se obrađuju sample-tačno: blok se dijeli na segmente na mjestu svakog MIDI/ARP događaja.
- Ugašen engine se ne računa; engine koji je utihnuo 1 s prelazi u mirovanje (CPU ≈ 0).
- ARP (Juno-60 stil): Up / Down / Up-Down / Random, 1–4 oktave, 8 podjela (sa triolama i tačkastim), sync na tempo i
  poziciju DAW-a ili slobodno u Hz, gate, HOLD; svaki engine ima svoj.
- Zaštita: engine koji vrati NaN/Inf se utiša za taj blok i resetuje (brojač `uiSafetyResets`; u svim testovima ostaje 0).

# A. PHYSICAL

### Tok signala

```
MIDI ──► Hammer (nelinearni) ──► Strings ×1–3 (waveguide) ──► sprega mosta ─┬─► zračenje ploče (EQ) ─┐
                                      ▲                                     ├─► Soundboard (modovi) ──┤
                       Damper / pedale┘                                     └─► Sympathetic ×88 ──────┤
                                                Mechanical + Performer noise ─────────────────────────┤
                                                                     Cabinet ◄────────────────────────┘
                                                                        └─► Reverb (u engine-u) ─► mikser
```

## 2. Žica — bidirekcioni digital waveguide (`PianoVoice.h`)

Četiri cjelobrojne linije kašnjenja (prečka → čekić → most i nazad) plus jedna frakciona linija `V` sa Lagrange interpolacijom 3. reda. Na mostu su:

- **disperzija:** kaskada od M allpass filtera prvog reda, `H(z) = (a + z⁻¹)/(1 + a z⁻¹)`; M = 4 (bas/sredina), 2, 1 (diskant);
- **gubici:** `H(z) = g(1−p)/(1 − p z⁻¹)`.

**Štimovanje:** ukupno kašnjenje petlje mora biti `D = fs/f`. Fazno kašnjenje filtera na f se računa analitički:

```
τ_ap(ω) = [ω − 2·atan2(a·sinω, 1 + a·cosω)] / ω
τ_lp(ω) = atan2(p·sinω, 1 − p·cosω) / ω
V = fs/f − (La+Lb+Lc+Ld) − M·τ_ap(ω₀) − τ_lp(ω₀)
```

Pitch bend, vibrato, MPE bend i glide napada mijenjaju samo `V`, pa je promjena visine glatka. Fiksne linije su dimenzionisane tako da je moguć bend do +24 polutona; memorija je rezervisana za −24.

**Neharmoničnost:** parcijali krute žice su `f_n = n·f₀·√(1 + B·n²)`. Koeficijent `a` se traži bisekcijom tako da odnos 6. i 1. moda petlje (rješenje jednačine faze `ω·D_l + M·φ_ap(ω) + φ_lp(ω) = 2πk`) bude jednak `√((1+Bk²)/(1+B))`. B je ≈ 1.4·10⁻⁴ oko F2, raste do ≈ 1·10⁻² u diskantu (kratke žice pijanina). Stretch štim (Railsback) slijedi iz B.

**Gubici:** iz `T60(f₀)` i odnosa `T60(f₀)/T60(h·f₀)`, gdje je referentni parcijal 8. harmonik, ali ne niži od ~1.8 kHz:

```
|H(ω)|^(f·T60) = 10⁻³   →   g = 10^(−3/(f·T60)) / |LP(ω₀)|,   p bisekcijom
```

**Sprega mosta (unison):** `c_j = −R(b_j − 2κ·Σb_k)`. Matrica `I − 2κ·11ᵀ` ima sopstvene vrijednosti 1 i `1 − 2κN`: zajednički mod brže gubi energiju, a razlike žica (detuning) žive duže → prirodno dvostepeno opadanje i podrhtavanje. κ zavisi od Soundboard parametra i skalira se sa 200/f.

## 3. Čekić (`Hammer`)

Model Chaigne–Askenfelt sa histerezisom (Stulov):

```
δ = y_h − y_s            (kompresija filca)
F = K·(δ^p + α·d(δ^p)/dt),   F ≥ 0
m·ÿ_h = −ΣF_j
v_s = v_in + F/(2Z)      (žica viđena kao impedansa Z sa dolaznim talasima)
```

Integracija sa 16 pod-koraka po uzorku, adaptivno do 64 kad efektivna krutost filca (∝ δ^(p−1)) to traži, tako da je ω·dt ≤ 0.5. Test konvergencije (faza 6): 4 pod-koraka su u visokom registru bila nestabilna (C7–C8 haotično, NaN pri punom udaru); 16 je unutar 2–5 % od 64 za sve tipke. Sila je ograničena na 20 kN kao zaštita (puni udar u modelu ≤ 210 N). Po tipki: m 9 g → 5.5 g, p 2.4 → 3.0, K raste eksponencijalno ka diskantu; Hammer Hardness pomjera K i p. Filc ne pogađa sve žice unisona jednako (žljebovi). Izmjerena trajanja kontakta (mf): E2 ≈ 3.3 ms, C4 ≈ 2.5 ms, C6 ≈ 1.25 ms.

**Velocity → brzina čekića:** `v_h = v_min·(v_max/v_min)^(vel^γ)`, v_max = 5.5 m/s, `v_min = v_max·10^−(0.5+1.3·DynamicRange)`. Soft pedala smanjuje v_h i omekšava filc.

## 4. Prigušivači i pedale

Prigušivač množi pojačanje petlje sa `1 − d·(1 − g_d)`, gdje je `g_d` izveden iz T60 prigušenog tona (0.6 s u basu → 0.12 s u diskantu, sporije kad je Damper nizak). `d` se gladi (~12 ms, kontakt filca). Sustain je kontinuiran: `lift = clamp((CC64/127 − 0.15)/0.6)` → half-pedaling. Sostenuto pamti tipke držane u trenutku pritiska. Tipke iznad F#6 nemaju prigušivače.

## 5. Rezonancije

- **Soundboard:** 96 dvopolnih rezonatora 65 Hz – 4.2 kHz, gustina raste sa frekvencijom, T60 opada sa frekvencijom, stereo raspodjela; Age čini modove neujednačenijim.
- **Zračenje ploče:** shelving EQ (+6 dB/okt u srednjem opsegu, pad iznad ~10 kHz).
- **Sympathetic:** 88 comb žica (Thiran allpass + gubici), štimovane kao glavne žice; slobodne kad je sustain dolje, tipka držana ili tipka bez prigušivača. Pobuđuje ih mostni signal.
- **Cabinet:** 10 niskih rezonancija kutije (90–520 Hz) + 6 ranih refleksija (0.8–4.6 ms).

## 6. Mehanika i izvođač (`NoiseEngine.h`)

Sintetizovani događaji (filtrirani šum + prigušene sinusoide): udar tipke, klik filca, "bottoming", povratak tipke, spuštanje prigušivača, pedala dolje/gore, škripa pedale (Age). Izvođač: ciklus disanja (udah/izdah/pauza, prati gustinu sviranja), stick-slip škripa stolice, whoosh pri velikim skokovima ruke, šuškanje odjeće. Labavi djelovi: nelinearno zujanje kod jakih udara na nekim tipkama (Random Imperfection).

## 7. Reverb

FDN sa 8 linija, Householder matrica, prigušenje visokih po liniji, ulazna difuzija sa 4 allpass-a.

| Mod | Veličina | RT60 | Prigušenje | Predelay |
|---|---|---|---|---|
| ROOM | 0.38 | 0.75 s | 7.0 kHz | 6 ms |
| HALL | 1.00 | 2.1 s | 5.2 kHz | 22 ms |
| CATHEDRAL | 1.65 | 4.6 s | 3.8 kHz | 45 ms |

## 8. Parametri → fizika

| Fader | Šta mijenja u modelu |
|---|---|
| Age | tvrdoća filca ↓, neujednačenost ↑, histerezis ↑, blago snižen štim, modovi ploče |
| Hammer Hardness | K i p filca |
| String Condition | T60, gubici visokih, neharmoničnost |
| Inharmonicity | B (×0.16 … ×6.3) |
| Tuning Stability | odstupanje tipki od štima, lagano "plivanje" ispod 40% |
| Detuning | razmak žica u unisonu (centi) |
| Soundboard | κ sprega mosta, gain i T60 modova |
| Cabinet | rezonancije kutije i refleksije |
| Sympathetic | sprega mosta sa slobodnim žicama |
| Damper | T60 prigušenog tona |
| Dynamic Range | opseg brzine čekića |
| Harmonics | filter koji prati ton: propušta prvih N harmonika (1–512) |
| Mechanical Noise / Performer | nivo i učestalost događaja |


# B. SPECTRAL (`spectral/SpectralEngine.h`)

Električni klavir sastavljen iz komponenti, po uzoru na strukturu Yamaha CP1 (tip → pretpojačalo → modulacioni efekat →
kompresor → prostor), sa sopstvenim modelom.

| Komponenta | Model |
|---|---|
| Harmonijski parcijali (4–20) | rekurzivni sinusni oscilatori (rotacija), dvostepeno opadanje, viši parcijali brže (HF DECAY), STRETCH = neharmoničnost |
| Tine / bell | 4 neharmonijska parcijala sa odnosima po tipu (npr. 5.4, 7.1, 11.2, 15.9 za tine), brzo opadanje, jačaju sa udarom |
| Tonebar | dugo držani osnovni ton |
| Prelazni udar | filtrirani šum, "thump", kratki spektralni bljesak (FLASH) |
| Pickup | asimetrična polinomska nelinearnost (parni/neparni), "bark" kod jačeg udara |
| Otpuštanje | prigušivač (vrijeme ili R iz ADSR-a), šum prigušivača |
| FM EP | poseban model sa dva operatora (1:1 tijelo, 14:1 tine) |

Lanac engine-a: rezonanca tijela i ormarića → EQ (bass, mid + frekvencija, treble) → drive sa asimetrijom →
MOD FX (Tremolo / Autopan / Chorus / Phaser) → kompresor → SPACE (FDN). Tipovi: Tine 73, Tine 78 Suitcase, Reed 200,
Electric Grand, FM EP. 12 glavnih + 49 EDIT parametara (`plugin/SpectralParamTable.h`).

Optimizacija (faza 6): parcijali, zvona i tonebar jednog glasa su u SoA nizovima u grupama po 4 (SIMD), prigušivač
je uračunat u koeficijente opadanja, renormalizacija rotacije jednom po bloku, oscilatori ispod −140 dB se izbacuju.
CPU ×3.4 manji, razlika signala ≤ −77 dB.

# C. VOLTAGE (`voltage/`)

- 2 oscilatora × 12 izvora (Sine, Triangle, Saw, Square, Pulse sa PWM, SuperSaw 7 glasova, Organ 7 registara,
  Strings 3 saw-a + ensemble, Choir sa formantima, SyncSaw, FM Bell, Noise), polyBLEP protiv aliasinga, analogni drift.
- Po oscilatoru: 4-polni ladder filter sa tanh saturacijom (rezonanca se smanjuje blizu Nyquista), filter anvelopa,
  keytrack, drive, pan. Jedan amp ADSR po glasu.
- Interakcija: hard sync (B se resetuje sa A), FM A→B, ring A×B.
- SHIMMER: FDN sa 8 linija i modulisanim dužinama, granularni pitch shifter (2 zrna, sin² prozor, 80 ms) na izlazu
  reverba sa povratnom spregom u sebe i u FDN; intervali −12, +5, +7, +12, +19, +24.

# D. Preseti (`presets/`)

3 × 300 fabričkih preseta nastaje po pravilima (`PresetRules.h`: 10 kategorija po engine-u, opsezi, koherentnost) i
validaciji kroz pravi procesor (`tools/presets/GenerateFactoryBanks.cpp`): bez NaN, mf akord −36 … −24 dBFS, limiter
≤ 4 dB, ff ≥ pp + 3 dB, glasovi se oslobode, različitost parametara i zvučnog otiska. Globalni RANDOM miješa dva
validirana preseta iste kategorije i dodaje blagu mutaciju u opsegu kategorije.

# E. Real-time pravila i provjere

- Nema alokacije ni zaključavanja u audio niti (sve u `prepare`); MIDI Learn i GUI MIDI idu kroz lock-free FIFO.
- FTZ/DAZ protiv denormala; skupi dizajn filtera PHYSICAL-a radi se postepeno (6 tipki po bloku).
- `fastTanh` (Padé 7/6, greška < 1e-4) u VOLTAGE filteru/oscilatoru, SPECTRAL drive-u i PHYSICAL buzz-u.
- Stres testovi (`tools/audit/PluginStress.cpp`, 13 provjera): blok 1…4096 i promjenljiv blok, 32–192 kHz i promjena
  usred sviranja, automatizacija svih 200 parametara, preseti dok svira, MPE oluja, MIDI poplava, snimanje stanja iz
  drugog threada, 10 min sviranja (denormali), 192 glasa ff + ARP. Isti testovi rade i pod AddressSanitizer/UBSan
  (`-DPOSHTEN_SANITIZE=ON`).
- CPU (jedno jezgro, 48 kHz, buffer 256, `tools/audit/PluginBench.cpp`): PHYSICAL 32 note ≈ 14 %, SPECTRAL ≈ 3.4 %,
  VOLTAGE ≈ 13 %, sva tri × 32 ≈ 30 %. RAM ≈ 11 MB na 48 kHz, 40 MB na 192 kHz.
