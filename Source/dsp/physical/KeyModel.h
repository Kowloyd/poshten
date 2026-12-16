// POSHTEN — Physical Modeling Piano by fiftyONE3
// KeyModel.h : fizički podaci za svaku od 88 tipki (žice, čekić, prigušivač, štim)
#pragma once
#include "../common/DspUtil.h"
#include "PhysicalParams.h"
#include <array>

namespace poshten
{
constexpr int kNumKeys    = 88;
constexpr int kLowestNote = 21;     // A0
constexpr int kMaxStrings = 3;

struct KeyData
{
    // žice
    double f0 = 440;                 // nominalna frekvencija (sa stretch štimom i odstupanjem)
    double B  = 1e-4;                // koeficijent neharmoničnosti
    int    nStrings = 3;
    double cents[kMaxStrings] { 0, 0, 0 };
    double T60 = 5;                  // vrijeme opadanja osnovnog tona [s]
    double hfRatio = 4;              // T60(f0) / T60(h*f0)
    double Z = 2;                    // impedansa žice [kg/s]
    double beta = 0.125;             // položaj udara (dio dužine žice)
    // filteri petlje (dizajnirani)
    int    dispM = 0;
    double dispA = 0;
    double lossP = 0.1, lossG = 0.999;
    // čekić
    double hamM = 0.0085, hamK = 7e8, hamP = 2.5, hamAlpha = 1e-4;
    // prigušivač
    bool   hasDamper = true;
    double dampT60 = 0.2;
    // ostalo
    float  pan = 0, gain = 1, buzz = 0;
};

struct KeyRandom
{
    float det[kMaxStrings] {}, tune = 0, hard = 0, t60 = 0, damp = 0, gain = 0, buzz = 0, hamDelay = 0;
};

class KeyTable
{
public:
    std::array<KeyData, kNumKeys>  keys;
    std::array<KeyRandom, kNumKeys> rnd;

    void prepare (double sampleRate, const PhysicalParams& p)
    {
        fs = sampleRate;
        regenerateRandom (p.seed);
        computeCheap (p);
        for (int k = 0; k < kNumKeys; ++k) designKey (k);
        designCursor = kNumKeys;
        last = p;
    }

    // poziva se jednom po bloku; skupi dizajn filtera radi postepeno (nekoliko tipki po bloku)
    void update (const PhysicalParams& p, int keysPerBlock = 6)
    {
        if (p.seed != last.seed) regenerateRandom (p.seed);

        const bool changed = p.age != last.age || p.hammerHardness != last.hammerHardness
            || p.stringCondition != last.stringCondition || p.inharmonicity != last.inharmonicity
            || p.tuningStability != last.tuningStability || p.detuning != last.detuning
            || p.damper != last.damper || p.imperfection != last.imperfection
            || p.seed != last.seed || p.tuningA4 != last.tuningA4;

        if (changed)
        {
            const bool needsRedesign = p.inharmonicity != last.inharmonicity || p.stringCondition != last.stringCondition
                || p.age != last.age || p.seed != last.seed || p.tuningA4 != last.tuningA4
                || p.tuningStability != last.tuningStability || p.imperfection != last.imperfection;
            computeCheap (p);
            if (needsRedesign) designCursor = 0;
            last = p;
        }
        for (int i = 0; i < keysPerBlock && designCursor < kNumKeys; ++i)
            designKey (designCursor++);
    }

    double sampleRate() const { return fs; }
    uint32_t version = 0;   // povećava se kad se promijene frekvencije/prigušenja (za simpatetičku banku)

private:
    double fs = 48000;
    int designCursor = kNumKeys;
    PhysicalParams last;

    void regenerateRandom (uint32_t seed)
    {
        Rng r (seed * 2654435761u + 17u);
        for (auto& k : rnd)
        {
            for (auto& d : k.det) d = r.gauss();
            k.tune = r.gauss(); k.hard = r.gauss(); k.t60 = r.gauss(); k.damp = r.gauss();
            k.gain = r.gauss(); k.buzz = r.uni(); k.hamDelay = r.uni();
        }
    }

    void computeCheap (const PhysicalParams& p)
    {
        ++version;
        const double age  = p.age;
        const double cond = p.stringCondition;
        const double imp  = clampd (p.imperfection + 0.5 * age, 0.0, 1.0);
        const double inst = 1.0 - p.tuningStability;
        const double inhF = std::pow (10.0, (p.inharmonicity - 0.5) * 1.6) * (1.0 + (1.0 - cond) * 0.5);

        for (int k = 0; k < kNumKeys; ++k)
        {
            auto& d = keys[(size_t) k];
            const auto& r = rnd[(size_t) k];
            const int note = k + kLowestNote;
            const double kn = k / 87.0;

            // --- neharmoničnost: minimum oko F2, raste ka diskantu (kratke žice pijanina)
            double lb = k <= 20 ? lerpd (-3.2, -3.85, k / 20.0) : lerpd (-3.85, -1.9, (k - 20) / 67.0);
            d.B = std::pow (10.0, lb) * inhF;

            // --- stretch štim (Railsback) + odstupanje štima
            double x = (note - 69) / 39.0;
            double stretch = (x > 0 ? 22.0 * x * x : -14.0 * x * x) * std::sqrt (inhF);
            double dev = r.tune * (inst * 18.0 + age * 4.0) * (0.4 + 0.6 * imp) - age * 6.0;
            d.f0 = p.tuningA4 * std::pow (2.0, (note - 69) / 12.0 + (stretch + dev) / 1200.0);

            // --- unison
            d.nStrings = k < 10 ? 1 : (k < 28 ? 2 : 3);
            const double spread = p.detuning * 7.0 + age * 2.0 + inst * 3.0;
            const double rnd3 = 0.35 * spread * (0.3 + imp);
            if (d.nStrings == 1)      { d.cents[0] = 0; }
            else if (d.nStrings == 2) { d.cents[0] = -0.5 * spread + r.det[0] * rnd3; d.cents[1] = 0.5 * spread + r.det[1] * rnd3; }
            else { d.cents[0] = -0.6 * spread + r.det[0] * rnd3; d.cents[1] = r.det[1] * rnd3 * 0.5; d.cents[2] = 0.6 * spread + r.det[2] * rnd3; }

            // --- opadanje
            d.T60 = 60.0 * std::pow (10.0, -k / 55.0) * (0.35 + 0.65 * cond) * clampd (1.0 + 0.15 * r.t60 * imp, 0.6, 1.4);
            d.hfRatio = 2.2 + (1.0 - cond) * 6.0 + age * 2.0;

            // --- impedansa i položaj udara
            d.Z = k <= 39 ? 15.0 * std::pow (2.0 / 15.0, k / 39.0) : 2.0 * std::pow (1.4 / 2.0, (k - 39) / 48.0);
            d.beta = 0.125 - 0.04 * kn;

            // --- čekić (Chaigne–Askenfelt model sa histerezisom)
            const double hard = clampd (p.hammerHardness - age * 0.25 + r.hard * imp * 0.12, 0.0, 1.0);
            d.hamM = 0.0090 * std::pow (0.0055 / 0.0090, kn);
            d.hamP = 2.4 + 0.6 * kn + (hard - 0.5) * 0.6;
            const double lk = k <= 39 ? lerpd (7.6, 8.9, k / 39.0) : lerpd (8.9, 11.6, (k - 39) / 48.0);
            d.hamK = std::pow (10.0, lk + 0.9 + (hard - 0.5) * 1.6);
            d.hamAlpha = 0.6e-4 * (1.0 + age * 2.0);

            // --- prigušivač (najviše tipke nemaju prigušivače, kao na pravom pijaninu)
            d.hasDamper = k < 70;
            d.dampT60 = lerpd (0.6, 0.12, std::min (1.0, k / 69.0)) * (1.0 + (1.0 - p.damper) * 4.0)
                      * clampd (1.0 + r.damp * imp * 0.4, 0.4, 2.5);

            d.pan  = (float) ((k - 43.5) / 43.5);
            d.gain = (float) (voicing (k) * clampd (1.0 + 0.15 * r.gain * imp, 0.6, 1.4));
            d.buzz = (float) (r.buzz < 0.12 ? imp * (0.12 - r.buzz) / 0.12 : 0.0);   // labavi djelovi
        }
    }

    // izjednačavanje glasnoće duž klavijature (izmjereno render testom)
    static double voicing (int k)
    {
        static const double db[12] { 19.5, 17.9, 14.2, 12.2, 9.9, 8.2, 6.0, 4.5, 1.7, 0.2, 2.6, 3.7 };
        const double pos = std::min (11.0, k / 8.0);
        const int i = std::min (10, (int) pos);
        const double t = k >= 80 ? (k - 80) / 7.0 : pos - i;
        const int i0 = k >= 80 ? 10 : i;
        return dbToGain (lerpd (db[i0], db[i0 + 1], t));
    }

    void designKey (int k)
    {
        ++version;
        auto& d = keys[(size_t) k];
        const double f = d.f0;
        const double w0 = kTwoPi * f / fs;
        const double D = fs / f;

        // --- filter gubitaka: g i p iz T60 na f0 i na h*f0
        // referentni parcijal: 8. harmonik, ali ne niže od ~1.8 kHz (inače bi bas bio pretup)
        int h = std::max (8, (int) std::lround (1800.0 / f));
        h = std::min (h, (int) std::floor (0.4 * fs / f));
        if (h >= 2)
        {
            const double r = d.hfRatio * std::sqrt (std::max (1.0, h / 8.0));
            const double target = std::pow (10.0, -3.0 * (r - 1.0) / (f * d.T60));
            const double wh = w0 * h;
            double lo = 0.0, hi = 0.95;
            for (int it = 0; it < 40; ++it)
            {
                const double pm = 0.5 * (lo + hi);
                const double ratio = lowpassMag (wh, pm) / lowpassMag (w0, pm);
                if (ratio > target) lo = pm; else hi = pm;
            }
            d.lossP = 0.5 * (lo + hi);
        }
        else d.lossP = 0.05;
        d.lossG = std::pow (10.0, -3.0 / (f * d.T60)) / lowpassMag (w0, d.lossP);
        d.lossG = std::min (d.lossG, 0.99995);

        // --- disperzija: kaskada allpass filtera, a biramo da k-ti parcijal ima pravi odnos
        d.dispM = f < 500 ? 4 : (f < 1500 ? 2 : 1);
        d.dispA = 0;
        int kr = 0;
        for (int kk = 6; kk >= 2; --kk)
            if (kk * f * std::sqrt (1.0 + d.B * kk * kk) < 0.35 * fs) { kr = kk; break; }
        if (kr < 2 || d.B < 1e-7) return;

        const double Rt = std::sqrt ((1.0 + d.B * kr * kr) / (1.0 + d.B));
        const double M = d.dispM;
        const double lp0 = lowpassLag (w0, d.lossP);
        const double budget = 0.35 * D;  // ostavljamo mjesta za pitch bend
        double amin = -0.95;
        while (amin < -0.01 && M * allpassLag (w0, amin) / w0 > budget) amin += 0.01;
        if (amin >= -0.01) return;

        auto ratioFor = [&] (double a) -> double
        {
            const double Dl = D - (M * allpassLag (w0, a) + lp0) / w0;
            const double target = kTwoPi * kr;
            double lo = w0 * kr * 0.9, hi = std::min (kPi * 0.999, w0 * kr * 3.0);
            for (int it = 0; it < 32; ++it)
            {
                const double wm = 0.5 * (lo + hi);
                const double th = wm * Dl + M * allpassLag (wm, a) + lowpassLag (wm, d.lossP);
                if (th < target) lo = wm; else hi = wm;
            }
            return 0.5 * (lo + hi) / (w0 * kr);
        };

        if (ratioFor (amin) <= Rt) { d.dispA = amin; return; }
        double lo = amin, hi = 0.0;
        for (int it = 0; it < 26; ++it)
        {
            const double am = 0.5 * (lo + hi);
            if (ratioFor (am) > Rt) lo = am; else hi = am;
        }
        d.dispA = 0.5 * (lo + hi);
    }
};

} // namespace poshten
