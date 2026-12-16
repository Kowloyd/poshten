// POSHTEN — Physical Modeling Piano by fiftyONE3
// Resonance.h : rezonantna ploča (modalna sinteza), kućište, simpatetička rezonancija
#pragma once
#include "../common/DspUtil.h"
#include "KeyModel.h"

namespace poshten
{
//==============================================================================
// Rezonantna ploča: direktni put (mostni signal) + banka modova sa stereo raspodjelom
class Soundboard
{
public:
    static constexpr int kModes = 96;

    void prepare (double sampleRate, uint32_t seed)
    {
        fs = sampleRate;
        Rng r (seed ^ 0xB0A4Du);
        for (int i = 0; i < kModes; ++i)
        {
            const double t = (i + 0.5) / kModes;
            freqs[i] = 65.0 * std::pow (4200.0 / 65.0, std::pow (t, 0.85)) * (1.0 + 0.04 * r.bi());
            gains[i] = (r.uni() < 0.5 ? -1.0 : 1.0) * (0.6 + 0.4 * r.uni()) * std::pow (freqs[i] / 200.0, -0.25) * 0.76;
            panL[i] = 0.5f + 0.45f * r.bi();
        }
        hp.setHighpass (fs, 38.0, 0.6);
        lastAmt = -1;
    }

    void setAmount (float amount, float age)
    {
        if (std::fabs (amount - lastAmt) < 1e-4f && std::fabs (age - lastAge) < 1e-4f) return;
        lastAmt = amount; lastAge = age;
        for (int i = 0; i < kModes; ++i)
        {
            // stariji instrument: neujednačeniji, "šuplji" modovi
            const double t60 = (0.08 + 0.55 * amount) * std::pow (freqs[i] / 100.0, -0.55) * (1.0 + 0.6 * age);
            modes[i].set (fs, freqs[i], std::max (0.01, t60), gains[i] * (0.5 + 1.5 * amount));
        }
        modalMix = 0.25f + 1.1f * amount;
    }

    // ulaz: mono mostni signal; izlaz se dodaje na L/R
    void process (const float* in, float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = hp.process (in[i]);
            float l = 0, r = 0;
            for (int k = 0; k < kModes; ++k)
            {
                const float y = modes[k].process (x);
                l += y * panL[k]; r += y * (1.0f - panL[k]);
            }
            // direktni put je već u glasovima; ploča dodaje modalnu boju i "tijelo"
            L[i] += l * modalMix;
            R[i] += r * modalMix;
        }
    }

private:
    double fs = 48000;
    double freqs[kModes] {}, gains[kModes] {};
    float panL[kModes] {};
    Resonator modes[kModes];
    Biquad hp;
    float modalMix = 0.5f, lastAmt = -1, lastAge = -1;
};

//==============================================================================
// Drveno kućište pijanina: niske rezonancije kutije + rane refleksije unutar kućišta
class Cabinet
{
public:
    static constexpr int kModes = 10, kTaps = 6;

    void prepare (double sampleRate, uint32_t seed)
    {
        fs = sampleRate;
        Rng r (seed ^ 0xCAB1u);
        static const double base[kModes] { 92, 118, 147, 176, 211, 248, 296, 352, 431, 517 };
        for (int i = 0; i < kModes; ++i) { f[i] = base[i] * (1.0 + 0.05 * r.bi()); g[i] = (r.uni() < 0.5 ? -1 : 1) * (0.5 + 0.5 * r.uni()); }
        static const double ms[kTaps] { 0.83, 1.37, 1.91, 2.63, 3.42, 4.57 };
        for (int i = 0; i < kTaps; ++i) tapLen[i] = (int) (ms[i] * 0.001 * fs);
        dl.allocate ((int) (0.01 * fs));
        dr.allocate ((int) (0.01 * fs));
        lpL.setLowpass (fs, 3200, 0.7); lpR.setLowpass (fs, 3200, 0.7);
        last = -1;
    }

    void setAmount (float amount)
    {
        if (std::fabs (amount - last) < 1e-4f) return;
        last = amount;
        for (int i = 0; i < kModes; ++i) modes[i].set (fs, f[i], 0.05 + 0.25 * amount, g[i]);
        mix = amount;
    }

    void process (float* L, float* R, int n)
    {
        if (mix <= 0.0001f) return;
        for (int i = 0; i < n; ++i)
        {
            const float mono = 0.5f * (L[i] + R[i]);
            float box = 0;
            for (int k = 0; k < kModes; ++k) box += modes[k].process (mono);
            dl.write (lpL.process (L[i])); dr.write (lpR.process (R[i]));
            float el = 0, er = 0;
            for (int t = 0; t < kTaps; ++t)
            {
                const float s = (t & 1) ? -0.55f : 0.6f;
                el += s * dl.readInt (tapLen[t]) / (1.0f + t * 0.4f);
                er += s * dr.readInt (tapLen[(t + 3) % kTaps]) / (1.0f + t * 0.4f);
            }
            L[i] += mix * (box * 1.4f + el * 0.35f);
            R[i] += mix * (box * 1.4f + er * 0.35f);
        }
    }

private:
    double fs = 48000;
    double f[kModes] {}, g[kModes] {};
    Resonator modes[kModes];
    int tapLen[kTaps] {};
    FracDelay dl, dr;
    Biquad lpL, lpR;
    float mix = 0, last = -1;
};

//==============================================================================
// Simpatetička rezonancija: 88 lakih "comb" žica pobuđenih mostom.
// Neprigušene su kada je sustain pritisnut, kada je tipka držana ili kada tipka nema prigušivač.
class SympatheticBank
{
public:
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        const int maxLen = (int) (fs / 26.0) + 8;
        for (auto& s : strings) { s.buf.assign ((size_t) maxLen, 0.0f); s.pos = 0; s.energy = 0; }
    }

    void tune (const KeyTable& kt)
    {
        for (int k = 0; k < kNumKeys; ++k)
        {
            auto& s = strings[(size_t) k];
            const auto& kd = kt.keys[(size_t) k];
            const double f = kd.f0;
            const double w = kTwoPi * f / fs;
            const double p = 0.15;
            const double D = fs / f - lowpassLag (w, p) / w;
            int L = (int) std::floor (D - 0.5);
            L = std::max (1, std::min (L, (int) s.buf.size() - 1));
            const double dfr = D - L;
            s.len = L;
            s.eta = (float) ((1.0 - dfr) / (1.0 + dfr));
            s.p = (float) p;
            s.gUndamped = (float) std::min (0.9997, std::pow (10.0, -3.0 / (f * kd.T60 * 0.8)) / lowpassMag (w, p));
            s.gDamped   = (float) std::min (0.99, std::pow (10.0, -3.0 / (f * 0.05)) / lowpassMag (w, p));
            s.hasDamper = kd.hasDamper;
            s.pan = kd.pan;
        }
    }

    void clear()
    {
        for (auto& s : strings) { std::fill (s.buf.begin(), s.buf.end(), 0.0f); s.energy = 0; s.x1 = s.y1 = s.lp = 0; }
    }

    // undamped[k] = true ako je žica slobodna; skip[k] = true ako tipka već svira pun glas
    void process (const float* in, float* L, float* R, int n, const bool* keyHeld, const bool* voiceActive,
                  float sustainLift, float amount, float width)
    {
        if (amount <= 0.0001f) return;
        const float coupling = 0.012f * amount;
        for (int k = 0; k < kNumKeys; ++k)
        {
            auto& s = strings[(size_t) k];
            const bool free = keyHeld[k] || ! s.hasDamper || sustainLift > 0.05f;
            if (voiceActive[k] || (! free && s.energy < 1e-7f)) { if (s.energy != 0) { std::fill (s.buf.begin(), s.buf.end(), 0.0f); s.energy = 0; s.x1 = s.y1 = s.lp = 0; } continue; }
            const float lift = keyHeld[k] || ! s.hasDamper ? 1.0f : sustainLift;
            const float g = s.gDamped + (s.gUndamped - s.gDamped) * lift;
            const float pn = clampf (s.pan * width, -1, 1);
            const float gl = std::cos ((pn + 1) * 0.25f * (float) kPi), gr = std::sin ((pn + 1) * 0.25f * (float) kPi);
            float e = 0;
            const int len = s.len;
            for (int i = 0; i < n; ++i)
            {
                const float dl = s.buf[(size_t) s.pos];
                const float th = s.eta * dl + s.x1 - s.eta * s.y1;   // Thiran allpass
                s.x1 = dl; s.y1 = th;
                s.lp = g * (1.0f - s.p) * th + s.p * s.lp;
                const float y = s.lp + in[i] * coupling;
                s.buf[(size_t) s.pos] = y;
                if (++s.pos >= len) s.pos = 0;
                L[i] += y * gl * 0.5f; R[i] += y * gr * 0.5f;
                e += y * y;
            }
            s.energy = e / (float) n;
        }
    }

private:
    struct Str
    {
        std::vector<float> buf;
        int len = 100, pos = 0;
        float eta = 0, p = 0.15f, gUndamped = 0.999f, gDamped = 0.9f, x1 = 0, y1 = 0, lp = 0, energy = 0, pan = 0;
        bool hasDamper = true;
    };
    double fs = 48000;
    std::array<Str, kNumKeys> strings;
};

} // namespace poshten
