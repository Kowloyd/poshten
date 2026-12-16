// POSHTEN — Physical Modeling Piano by fiftyONE3
// Reverb.h : FDN reverb (8 linija, Householder matrica) sa tri moda: ROOM, HALL, CATHEDRAL
#pragma once
#include "DspUtil.h"

namespace poshten
{
class FdnReverb
{
public:
    static constexpr int N = 8;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        for (auto& d : lines) d.allocate ((int) (0.25 * fs));
        pre.allocate ((int) (0.12 * fs)); preR.allocate ((int) (0.12 * fs));
        for (int i = 0; i < 4; ++i) { diff[i].allocate ((int) (0.02 * fs)); }
        mode = -1; setMode (0);
    }

    void setMode (int m)
    {
        if (m == mode) return;
        mode = m;
        struct Cfg { double size, rt, damp, predelay, diffusion; };
        static const Cfg cfg[3] {
            { 0.38, 0.75, 7000, 0.006, 0.55 },   // ROOM: mala soba, topla
            { 1.00, 2.10, 5200, 0.022, 0.70 },   // HALL: koncertna sala
            { 1.65, 4.60, 3800, 0.045, 0.75 } }; // CATHEDRAL: kamen, dug rep
        const Cfg c = cfg[std::max (0, std::min (2, m))];
        static const double baseMs[N] { 29.7, 37.1, 41.1, 43.7, 47.3, 53.9, 59.3, 67.1 };
        for (int i = 0; i < N; ++i)
        {
            len[i] = std::max (8, (int) (baseMs[i] * c.size * 0.001 * fs));
            fb[i]  = (float) std::pow (10.0, -3.0 * len[i] / (fs * c.rt));
            const double cut = c.damp;
            dampC[i] = (float) std::exp (-kTwoPi * cut / fs);
            state[i] = 0;
        }
        preLen = (int) (c.predelay * fs);
        static const double dms[4] { 4.7, 6.1, 8.3, 11.9 };
        for (int i = 0; i < 4; ++i) { diffLen[i] = (int) (dms[i] * 0.001 * fs * std::max (0.5, c.size)); }
        diffG = (float) c.diffusion;
        for (auto& d : lines) d.clear();
    }

    void clear()
    {
        for (auto& d : lines) d.clear();
        pre.clear(); preR.clear();
        for (auto& d : diff) d.clear();
        for (auto& x : state) x = 0;
    }

    void process (float* L, float* R, int n, float mix)
    {
        if (mix <= 0.0001f) return;
        const float dry = 1.0f - 0.45f * mix, wet = mix * 0.9f;
        for (int i = 0; i < n; ++i)
        {
            pre.write (L[i]); preR.write (R[i]);
            float inL = pre.readInt (preLen), inR = preR.readInt (preLen);
            float x = 0.5f * (inL + inR);
            // ulazna difuzija (serijski allpass)
            for (int k = 0; k < 4; ++k)
            {
                const float dl = diff[k].readInt (diffLen[k]);
                const float y = -diffG * x + dl;
                diff[k].write (x + diffG * y);
                x = y;
            }
            float o[N], sum = 0;
            for (int k = 0; k < N; ++k)
            {
                float v = lines[k].readInt (len[k]);
                state[k] = v + (state[k] - v) * dampC[k];    // prigušenje visokih
                o[k] = state[k]; sum += o[k];
            }
            sum *= 2.0f / N;
            const float side = 0.25f * (inL - inR);
            for (int k = 0; k < N; ++k)
            {
                const float in = (k & 1) ? (x - side) : (x + side);
                lines[k].write ((o[k] - sum) * fb[k] + in * 0.35f);
            }
            const float wl = o[0] - o[2] + o[4] - o[6] + 0.5f * o[1];
            const float wr = o[1] - o[3] + o[5] - o[7] + 0.5f * o[2];
            L[i] = L[i] * dry + wl * wet * 0.5f;
            R[i] = R[i] * dry + wr * wet * 0.5f;
        }
    }

private:
    double fs = 48000;
    FracDelay lines[N], pre, preR, diff[4];
    int len[N] {}, preLen = 0, diffLen[4] {};
    float fb[N] {}, dampC[N] {}, state[N] {};
    float diffG = 0.6f;
    int mode = -1;
};

} // namespace poshten
