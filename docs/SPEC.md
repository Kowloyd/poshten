# POSHTEN — inženjerska specifikacija

Ovaj dokument opisuje fizičke modele i algoritme u `Source/dsp/`. Sve se računa u realnom vremenu; engine ne koristi nijedan snimljeni zvuk.

## 1. Tok signala

```
MIDI ──► Hammer (nelinearni) ──► Strings ×1–3 (waveguide) ──► sprega mosta ─┬─► zračenje ploče (EQ) ─┐
                                      ▲                                     ├─► Soundboard (modovi) ──┤
                       Damper / pedale┘                                     └─► Sympathetic ×88 ──────┤
                                                Mechanical + Performer noise ─────────────────────────┤
                                                                     Cabinet ◄────────────────────────┘
                                                                        └─► Mod (shelf/tremolo) ─► Reverb ─► izlaz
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

Integracija sa 4 pod-koraka po uzorku. Po tipki: m 9 g → 5.5 g, p 2.4 → 3.0, K raste eksponencijalno ka diskantu; Hammer Hardness pomjera K i p. Filc ne pogađa sve žice unisona jednako (žljebovi). Izmjerena trajanja kontakta (mf): E2 ≈ 3.3 ms, C4 ≈ 2.5 ms, C6 ≈ 1.25 ms.

**Velocity → brzina čekića:** `v_h = v_min·(v_max/v_min)^(vel^γ)`, v_max = 5.5 m/s, `v_min = v_max·10^−(0.5+1.3·DynamicRange)`. Soft pedala smanjuje v_h i omekšava filc.

## 4. Prigušivači i pedale

Prigušivač množi pojačanje petlje sa `1 − d·(1 − g_d)`, gdje je `g_d` izveden iz T60 prigušenog tona (0.6 s u basu → 0.12 s u diskantu, sporije kad je Damper nizak). `d` se gladi (~12 ms, kontakt filca). Sustain je kontinuiran: `lift = clamp((CC64/127 − 0.15)/0.6)` → half-pedaling. Sostenuto pamti tipke držane u trenutku pritiska. Tipke iznad F#6 nemaju prigušivače.

## 5. Rezonancije

- **Soundboard:** 56 dvopolnih rezonatora 65 Hz – 4.2 kHz, gustina raste sa frekvencijom, T60 opada sa frekvencijom, stereo raspodjela; Age čini modove neujednačenijim.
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

## 9. Real-time pravila

Nema alokacije u audio niti (sve u `prepare`). FTZ/DAZ protiv denormala. Skupi dizajn filtera radi se postepeno (6 tipki po bloku) kad se promijeni parametar koji ga zahtijeva. Kontrolne vrijednosti se ažuriraju na 64 uzorka, frakciono kašnjenje se interpolira na 16.
