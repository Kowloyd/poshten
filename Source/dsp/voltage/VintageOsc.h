// POSHTEN — Physical Modeling Piano by fiftyONE3
// VintageOsc.h : vintage analogni oscilator (12 izvora zvuka) i 4-polni ladder filter — dijelovi VOLTAGE engine-a
#pragma once
#include "../common/DspUtil.h"

namespace poshten
{
enum class OscWave : int
{
    Sine = 0, Triangle, Saw, Square, Pulse, SuperSaw, Organ, Strings, Choir, SyncSaw, FMBell, Noise, Count
};

inline const char* const* oscWaveNames()
{
    static const char* n[] { "Sine", "Triangle", "Saw", "Square", "Pulse", "SuperSaw", "Organ",
                             "Strings", "Choir", "SyncSaw", "FM Bell", "Noise" };
    return n;
}

//==============================================================================
inline float polyBlep (float t, float dt)
{
    if (t < dt)        { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
inline float fastSin01 (float p)       // sin(2πp), p u [0,1)
{
    const float x = p * 6.2831853f - 3.1415927f;
    const float y = 1.2732395f * x - 0.4052847f * x * std::fabs (x);
    return -(0.225f * (y * std::fabs (y) - y) + y);
}
inline float wrap01 (float p) { return p - std::floor (p); }

struct VintageOsc
{
    float ph[7] {}, sub = 0, pwmLfo = 0, ensLfo[3] { 0.0f, 0.33f, 0.66f }, pink = 0, fmEnv = 1, slave = 0;
    Biquad f1, f2; float lastVowel = -1;
    float driftCur = 0, driftTarget = 0; int driftCount = 0;

    void syncReset() { ph[0] = 0; slave = 0; }   // hard sync: početak perioda

    void reset (Rng& r)
    {
        for (auto& p : ph) p = r.uni();
        slave = 0; fmEnv = 1; pink = 0; f1.reset(); f2.reset(); lastVowel = -1;
        driftCur = driftTarget = r.bi() * 0.3f;
    }

    // vraća pomak drift-a u centima (sporo lutanje analognog oscilatora)
    float drift (Rng& r, float amount, int n, double fs)
    {
        driftCount -= n;
        if (driftCount <= 0) { driftTarget = r.bi(); driftCount = (int) (fs * (0.3 + 0.7 * r.uni())); }
        driftCur += (driftTarget - driftCur) * std::min (1.0f, (float) n / (float) (fs * 0.4));
        return driftCur * amount * 18.0f;
    }

    void prepareVowel (double fs, float shape)
    {
        if (std::fabs (shape - lastVowel) < 0.01f) return;
        lastVowel = shape;
        // a → o → u → e
        static const float F1[4] { 800, 450, 325, 400 }, F2[4] { 1150, 800, 700, 2000 };
        const float x = clampf (shape, 0, 1) * 3.0f; const int i = std::min (2, (int) x); const float t = x - i;
        f1.setBandpass (fs, lerpf (F1[i], F1[i + 1], t), 6.0); f2.setBandpass (fs, lerpf (F2[i], F2[i + 1], t), 8.0);
    }

    // 1/fs keširano (fs se mijenja samo u prepare), bez dijeljenja u svakom uzorku
    inline float invFs (double fs) { if (fs != cachedFs) { cachedFs = fs; cachedInvFs = (float) (1.0 / fs); } return cachedInvFs; }
    double cachedFs = 0; float cachedInvFs = 1.0f / 48000.0f;

    inline float process (int wave, float dt, float shape, Rng& r, double fs)
    {
        float y = 0;
        switch ((OscWave) wave)
        {
            case OscWave::Sine:     y = fastSin01 (ph[0]); break;
            case OscWave::Triangle: y = 1.0f - 4.0f * std::fabs (ph[0] - 0.5f); y = y * (1.0f - 0.3f * shape) + 0.3f * shape * fastTanh (2.5f * y); break;
            case OscWave::Saw:      y = 2.0f * ph[0] - 1.0f - polyBlep (ph[0], dt); break;
            case OscWave::Square:
            case OscWave::Pulse:
            {
                float w = 0.5f;
                if ((OscWave) wave == OscWave::Pulse)
                {
                    pwmLfo = wrap01 (pwmLfo + 0.7f * invFs (fs));
                    w = clampf (0.5f - 0.4f * shape + 0.08f * fastSin01 (pwmLfo), 0.05f, 0.95f);
                }
                y = (ph[0] < w ? 1.0f : -1.0f) + polyBlep (ph[0], dt) - polyBlep (wrap01 (ph[0] - w + 1.0f), dt);
                break;
            }
            case OscWave::SuperSaw:
            {
                static const float det[7] { -1.0f, -0.62f, -0.3f, 0.0f, 0.3f, 0.62f, 1.0f };
                for (int i = 0; i < 7; ++i)
                {
                    const float d = dt * (1.0f + det[i] * 0.012f * (0.2f + shape));
                    if (i > 0) { ph[i] += d; if (ph[i] >= 1) ph[i] -= 1; }
                    y += (2.0f * ph[i] - 1.0f - polyBlep (ph[i], d)) * (i == 3 ? 1.0f : 0.6f);
                }
                y *= 0.22f; break;
            }
            case OscWave::Organ:    // 16' 8' 4' 2⅔' 2' 1⅗' 1' (tonewheel registri)
            {
                static const float ratio[7] { 0.5f, 1, 2, 3, 4, 5, 8 };
                const float bright = shape;
                const float wgt[7] { 0.8f, 1.0f, 0.7f, 0.5f * bright + 0.1f, 0.5f * bright, 0.35f * bright, 0.3f * bright };
                sub += dt * 0.5f; if (sub >= 1) sub -= 1;          // faza na 16' (pola frekvencije)
                for (int i = 0; i < 7; ++i)
                    if (ratio[i] * dt < 0.45f) y += wgt[i] * fastSin01 (wrap01 (sub * ratio[i] * 2.0f));
                y *= 0.28f; break;
            }
            case OscWave::Strings:  // tri razdešena saw-a sa ensemble modulacijom (kao stari string machine)
            {
                for (int i = 0; i < 3; ++i)
                {
                    ensLfo[i] = wrap01 (ensLfo[i] + (0.6f + 0.25f * i) * invFs (fs));
                    const float d = dt * (1.0f + (i - 1) * 0.0035f + 0.004f * shape * fastSin01 (ensLfo[i]));
                    if (i > 0) { ph[i] += d; if (ph[i] >= 1) ph[i] -= 1; }
                    y += 2.0f * ph[i] - 1.0f - polyBlep (ph[i], d);
                }
                y *= 0.4f; break;
            }
            case OscWave::Choir:
            {
                prepareVowel (fs, shape);
                const float s = 2.0f * ph[0] - 1.0f - polyBlep (ph[0], dt);
                ph[1] += dt * 1.004f; if (ph[1] >= 1) ph[1] -= 1;
                const float s2 = 2.0f * ph[1] - 1.0f - polyBlep (ph[1], dt * 1.004f);
                const float x = 0.5f * (s + s2);
                y = (f1.process (x) * 2.2f + f2.process (x) * 1.4f); break;
            }
            case OscWave::SyncSaw:
            {
                const float ratio = 1.0f + shape * 5.0f;
                slave += dt * ratio;
                if (ph[0] < dt) slave = ph[0] * ratio;      // hard sync na početku perioda
                slave = wrap01 (slave);
                y = 2.0f * slave - 1.0f; y *= 0.8f; break;
            }
            case OscWave::FMBell:
            {
                fmEnv *= 0.99996f;
                ph[1] += dt * 3.5f; if (ph[1] >= 1) ph[1] -= 1;
                const float idx = (0.5f + 5.0f * shape) * (0.25f + 0.75f * fmEnv);
                y = fastSin01 (wrap01 (ph[0] + idx * 0.159f * fastSin01 (ph[1]))); break;
            }
            case OscWave::Noise:
            default:
            {
                const float wn = r.bi();
                pink = pink + (wn - pink) * (1.0f - 0.97f * shape);
                y = lerpf (wn, pink * 3.0f, shape) * 0.6f; break;
            }
        }
        ph[0] += dt; if (ph[0] >= 1) ph[0] -= 1;
        return y;
    }
};

//==============================================================================
// 4-polni ladder filter sa tanh saturacijom (Moog-stil), stabilan do samooscilacije
struct Ladder
{
    float s[4] {};
    void reset() { for (auto& x : s) x = 0; }
    inline float process (float x, float G, float k, float drive)
    {
        float u = fastTanh (drive * (x - k * s[3]));
        for (int i = 0; i < 4; ++i)
        {
            const float v = G * (u - s[i]);
            const float y = v + s[i];
            s[i] = y + v;
            u = y;
        }
        return u * (1.0f + 0.25f * k) / std::max (1.0f, drive * 0.7f);
    }
};

} // namespace poshten
