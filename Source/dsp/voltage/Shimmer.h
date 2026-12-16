// POSHTEN — Physical Modeling Piano by fiftyONE3
// Shimmer.h : SHIMMER efekat, samo za VOLTAGE engine.
// Ulaz → difuzija → FDN reverb (8 linija, modulisane dužine, prigušenje visokih i niskih u petlji)
//                     └─► pitch shifter (granularni, 2 glave) ─► nazad u reverb (PITCH FEEDBACK)
//                                         └─► sam u sebe (FEEDBACK: kaskada oktava)
// Izlaz: reverb + AMOUNT × pomjereni signal, WIDTH (M/S), WET/DRY.
#pragma once
#include "../common/DspUtil.h"

namespace poshten
{
inline const float* shimmerIntervals() { static const float s[] { -12, 5, 7, 12, 19, 24 }; return s; }
inline const char* const* shimmerIntervalNames() { static const char* n[] { "-12", "+5", "+7", "+12", "+19", "+24" }; return n; }

struct ShimmerParams
{
    bool  on = false;
    float amount = 0.5f;          // nivo pomjerenog (shimmer) dijela
    int   pitch = 3;              // indeks u shimmerIntervals (+12)
    float pitchFeedback = 0.35f;  // pomjereni signal nazad u reverb
    float size = 0.7f;            // 0..1
    float decay = 5.0f;           // RT60 [s]
    float diffusion = 0.7f;       // 0..1
    float modulation = 0.3f;      // 0..1
    float highFreq = 7000.0f;     // prigušenje visokih u petlji [Hz]
    float lowFreq = 120.0f;       // rezanje niskih u petlji [Hz]
    float mix = 0.35f;            // wet/dry
    float width = 1.0f;           // 0 = mono, 1 = puna stereo širina
    float feedback = 0.3f;        // pitch shifter sam u sebe (0..0.9)
};

class PitchShifter
{
public:
    void prepare (double fs) { buf.allocate ((int) (0.25 * fs)); win = (float) (0.08 * fs); phase = 0; }
    void clear() { buf.clear(); phase = 0; }
    inline float process (float x, float ratio)
    {
        buf.write (x);
        phase += (1.0f - ratio) / win;                // glava se kreće relativno prema pisanju
        phase -= std::floor (phase);
        const float p2 = phase + 0.5f - std::floor (phase + 0.5f);
        const float d1 = 2.0f + phase * win, d2 = 2.0f + p2 * win;
        const float w1 = std::sin (phase * (float) kPi), w2 = std::sin (p2 * (float) kPi);   // sin² prozori, zbir = 1
        return buf.read (d1) * w1 * w1 + buf.read (d2) * w2 * w2;
    }
private:
    FracDelay buf; float win = 2880, phase = 0;
};

class Shimmer
{
public:
    static constexpr int N = 8;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& d : lines) d.allocate ((int) (0.4 * fs));
        for (auto& d : diff) d.allocate ((int) (0.05 * fs));
        for (auto& p : ps) p.prepare (fs);
        clear();
    }
    void clear()
    {
        for (auto& d : lines) d.clear();
        for (auto& d : diff) d.clear();
        for (auto& p : ps) p.clear();
        for (int i = 0; i < N; ++i) { lp[i] = hp[i] = hpx[i] = 0; }
        psL = psR = 0; tail = 0; mixSm = 0;
    }
    void setParams (const ShimmerParams& p) { params = p; }
    bool active() const { return params.on || tail > 1e-7f; }

    // obrađuje VOLTAGE izlaz na mjestu
    void process (float* L, float* R, int n)
    {
        if (! active()) return;
        const auto& p = params;
        static const double baseMs[N] { 31.3, 37.9, 41.1, 45.7, 49.9, 55.3, 61.7, 67.9 };
        const double sizeScale = 0.4 + 1.6 * clampd (p.size, 0, 1);
        const float ratio = std::exp2 (shimmerIntervals()[std::max (0, std::min (5, p.pitch))] / 12.0f);
        const float dampC = (float) std::exp (-kTwoPi * clampd (p.highFreq, 500, 18000) / fs);
        const float hpC = (float) std::exp (-kTwoPi * clampd (p.lowFreq, 20, 2000) / fs);
        const float diffG = 0.45f + 0.3f * clampf (p.diffusion, 0, 1);
        const float modDepth = (float) (0.0025 * fs) * clampf (p.modulation, 0, 1);   // do ±2.5 ms
        const float fbPs = clampf (p.feedback, 0, 0.9f);
        const float pfb = clampf (p.pitchFeedback, 0, 0.9f);
        const float mixTarget = p.on ? clampf (p.mix, 0, 1) : 0.0f;
        const float mixC = (float) std::exp (-1.0 / (0.02 * fs));      // glatka promjena WET/DRY i ON/OFF
        float len[N], g[N];
        for (int i = 0; i < N; ++i)
        {
            len[i] = (float) (baseMs[i] * 0.001 * fs * sizeScale);
            g[i] = (float) std::pow (10.0, -3.0 * len[i] / (fs * clampd (p.decay, 0.3, 30.0)));
            g[i] = std::min (g[i], 0.985f);
        }
        static const int diffMs10[4] { 47, 61, 83, 119 };
        float e = 0;
        for (int i = 0; i < n; ++i)
        {
            lfo += 0.37 / fs; if (lfo >= 1) lfo -= 1;
            const float dl = L[i], dr = R[i];
            // ulaz: dry + pomjereni signal nazad (PITCH FEEDBACK)
            float x = 0.5f * (dl + dr) * (p.on ? 1.0f : 0.0f) + pfb * 0.5f * (psL + psR);
            { const float h = x - hpx[0] + hpC * hp[0]; hpx[0] = x; hp[0] = h; x = h; }     // LOW FREQ: rezanje niskih na ulazu
            for (int k = 0; k < 4; ++k)
            {
                const int D = (int) (diffMs10[k] * 0.0001 * fs * sizeScale);
                const float d = diff[k].readInt (D);
                const float y = -diffG * x + d;
                diff[k].write (x + diffG * y);
                x = y;
            }
            float o[N], sum = 0;
            for (int k = 0; k < N; ++k)
            {
                const float m = modDepth * (float) std::sin ((lfo + k * 0.125) * kTwoPi);
                float v = lines[k].read (std::max (8.0f, len[k] + m));
                lp[k] = v + (lp[k] - v) * dampC;                 // prigušenje visokih u petlji
                o[k] = lp[k]; sum += lp[k];
            }
            sum *= 2.0f / N;
            for (int k = 0; k < N; ++k) lines[k].write ((o[k] - sum) * g[k] + x * 0.4f);
            const float rl = 0.5f * (o[0] - o[2] + o[4] - o[6]), rr = 0.5f * (o[1] - o[3] + o[5] - o[7]);
            // pitch shifter na izlazu reverba + sam u sebe (kaskada)
            psL = ps[0].process (rl + fbPs * psL, ratio);
            psR = ps[1].process (rr + fbPs * psR, ratio);
            float wl = 1.6f * (rl + p.amount * psL), wr = 1.6f * (rr + p.amount * psR);
            { const float hl = wl - hpx[1] + hpC * hp[1]; hpx[1] = wl; hp[1] = hl; wl = hl;          // i na izlazu reverba
              const float hr = wr - hpx[2] + hpC * hp[2]; hpx[2] = wr; hp[2] = hr; wr = hr; }
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * clampf (p.width, 0, 1);
            wl = mid + side; wr = mid - side;
            mixSm = mixTarget + (mixSm - mixTarget) * mixC;
            const float wet = mixSm, dry = 1.0f - 0.5f * mixSm;
            L[i] = dl * dry + wl * wet;
            R[i] = dr * dry + wr * wet;
            e += wl * wl + wr * wr;
        }
        tail = e / (float) std::max (1, n) + mixSm * 1e-3f;
        if (! p.on && tail < 1e-7f) clear();
    }

private:
    double fs = 48000;
    ShimmerParams params;
    FracDelay lines[N], diff[4];
    PitchShifter ps[2];
    float lp[N] {}, hp[N] {}, hpx[N] {};
    float psL = 0, psR = 0, tail = 0, mixSm = 0;
    double lfo = 0;
};

} // namespace poshten
