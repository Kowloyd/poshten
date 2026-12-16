// POSHTEN — Physical Modeling Piano by fiftyONE3
// NoiseEngine.h : mehanički zvuci (tipke, čekići, prigušivači, pedale) i zvuci izvođača
//                 (disanje, stolica, pokreti ruku kroz vazduh, odjeća) — sve sintetisano, bez semplova.
#pragma once
#include "../common/DspUtil.h"

namespace poshten
{
class NoiseEngine
{
public:
    void prepare (double sampleRate, uint32_t seed)
    {
        fs = sampleRate; rng.setSeed (seed ^ 0x51A3u);
        for (auto& b : pool) b.on = false;
        breathBpIn.setBandpass (fs, 1900, 0.9); breathBpEx.setBandpass (fs, 950, 0.7);
        breathLp.setLowpass (fs, 5000, 0.7);
        breathPhase = 0; breathState = 0; breathDur = 3.0f; activity = 0;
    }

    void setAmounts (float mechanical, float performerAmt, float ageAmt, float hardness)
    { mech = mechanical; perf = performerAmt; age = ageAmt; hard = hardness; }

    //--------------------------------------------------------------------------
    void noteOn (int key, float vel, float pan)
    {
        activity = std::min (1.5f, activity + 0.12f);
        const float kn = key / 87.0f;
        if (mech > 0)
        {
            // udar tipke o klavijaturu (thump) + drveni klik
            spawn (0, pan * 0.6f, 0, vel * 0.010f * mech, 400 + 300 * kn, 1.0f, 0.0005f, 0.012f,
                   lerpf (60, 110, kn), vel * 0.03f * mech, 0.025f);
            // klik filca čekića
            spawn (0, pan, (int) (0.0015 * fs), std::pow (vel, 1.5f) * 0.012f * mech * (0.5f + hard), 2600 + 1400 * kn, 2.0f, 0.0002f, 0.003f, 0, 0, 0);
            // "bottoming" tipke kod jačih udara
            if (vel > 0.55f)
                spawn (0, pan * 0.5f, (int) (0.008 * fs), (vel - 0.5f) * 0.012f * mech, 260, 1.2f, 0.0005f, 0.010f, 120, (vel - 0.5f) * 0.025f * mech, 0.015f);
        }
        if (perf > 0)
        {
            const float jump = std::fabs ((float) (key - lastKey));
            const float gap = timeSinceNote;
            if (lastKey >= 0 && jump > 14 && gap < 0.8f)    // ruka prelazi kroz vazduh
                spawnWhoosh (pan, std::min (1.0f, jump / 40.0f) * perf);
            lastKey = key; timeSinceNote = 0;
        }
    }

    void noteOff (int key, float pan, bool damperLands)
    {
        if (mech <= 0) return;
        const float kn = key / 87.0f;
        if (damperLands) spawn (0, pan * 0.7f, 0, 0.0035f * mech, 320 - 120 * kn, 1.0f, 0.002f, 0.025f, 0, 0, 0);
        spawn (0, pan * 0.6f, (int) (0.012 * fs), 0.0025f * mech, 1500, 1.5f, 0.0003f, 0.005f, 0, 0, 0);
    }

    void pedal (bool down)
    {
        if (mech <= 0) return;
        if (down)
        {
            spawn (0, 0, 0, 0.010f * mech, 210, 0.9f, 0.003f, 0.06f, 70, 0.02f * mech, 0.05f);
            if (rng.uni() < 0.25f + age * 0.6f)   // škripa pedale kod starijih instrumenata
                spawn (0, 0.1f, (int) (0.01 * fs), 0, 1000, 1, 0, 0.01f, 900 + 500 * rng.uni(), 0.0035f * mech * (0.3f + age), 0.09f, 0.4f);
        }
        else
        {
            spawn (0, 0, 0, 0.012f * mech, 180, 0.9f, 0.002f, 0.05f, 85, 0.015f * mech, 0.04f);
            spawn (0, 0, (int) (0.004 * fs), 0.003f * mech, 2100, 1.0f, 0.002f, 0.04f, 0, 0, 0);
        }
    }

    //--------------------------------------------------------------------------
    void process (float* L, float* R, int n)
    {
        const float dt = (float) n / (float) fs;
        timeSinceNote += dt;
        activity *= std::exp (-dt / 6.0f);

        if (perf > 0)
        {
            renderBreath (L, R, n);
            // povremeno škripanje stolice i šuškanje odjeće
            const float creakRate = perf * (0.025f + 0.08f * activity);
            if (rng.uni() < creakRate * dt) spawnCreak (rng.bi() * 0.3f, perf * (0.5f + 0.5f * rng.uni()));
            const float rustleRate = perf * 0.04f * (0.5f + activity);
            if (rng.uni() < rustleRate * dt)
                spawn (0, rng.bi() * 0.6f, 0, 0.0025f * perf, 3500 + 2500 * rng.uni(), 0.7f, 0.04f, 0.18f, 0, 0, 0);
        }

        for (auto& b : pool)
            if (b.on) renderBurst (b, L, R, n);
    }

private:
    struct Burst
    {
        bool on = false; int type = 0; int delay = 0; int t = 0; int maxLen = 0;
        float noiseAmp = 0, ca = 0, cd = 0, aEnv = 1, dEnv = 1;
        Biquad bp, bp2;
        float sineFreq = 0, sineAmp = 0, sineCd = 0, sineEnv = 1, phase = 0, glide = 0;
        float gl = 0.7f, gr = 0.7f;
        // creak / whoosh
        float rate = 50, ratePhase = 0, f1 = 500, f2 = 900;
    };

    double fs = 48000;
    Rng rng;
    Burst pool[48];
    float mech = 0.3f, perf = 0, age = 0, hard = 0.5f;
    float activity = 0, timeSinceNote = 10;
    int   lastKey = -1;
    // disanje
    Biquad breathBpIn, breathBpEx, breathLp;
    float breathPhase = 0, breathDur = 3; int breathState = 0; float breathAmp = 1;

    Burst* freeBurst()
    {
        for (auto& b : pool) if (! b.on) return &b;
        return nullptr;
    }

    static void panGains (float pan, float& l, float& r)
    {
        pan = clampf (pan, -1, 1);
        l = std::cos ((pan + 1) * 0.25f * (float) kPi); r = std::sin ((pan + 1) * 0.25f * (float) kPi);
    }

    void spawn (int type, float pan, int delay, float noiseAmp, float bpFreq, float q, float attack, float decay,
                float sineFreq, float sineAmp, float sineDecay, float glide = 0)
    {
        auto* b = freeBurst(); if (! b) return;
        b->on = true; b->type = type; b->delay = delay; b->t = 0;
        b->noiseAmp = noiseAmp * (0.8f + 0.4f * rng.uni());
        b->ca = attack > 0 ? (float) std::exp (-1.0 / (attack * fs)) : 0.0f; b->aEnv = 1;
        b->cd = (float) std::exp (-1.0 / (std::max (0.0005f, decay) * fs)); b->dEnv = 1;
        b->bp.reset(); b->bp.setBandpass (fs, bpFreq * (0.9f + 0.2f * rng.uni()), q);
        b->sineFreq = sineFreq; b->sineAmp = sineAmp; b->sineEnv = 1; b->phase = 0; b->glide = glide;
        b->sineCd = sineDecay > 0 ? (float) std::exp (-1.0 / (sineDecay * fs)) : 0.0f;
        b->maxLen = (int) (fs * (std::max (decay, sineDecay) * 7.0f + 0.01f)) + delay;
        panGains (pan, b->gl, b->gr);
    }

    void spawnCreak (float pan, float amt)
    {
        auto* b = freeBurst(); if (! b) return;
        b->on = true; b->type = 1; b->delay = 0; b->t = 0;
        b->noiseAmp = 0.006f * amt;
        b->rate = 35 + 90 * rng.uni(); b->glide = (rng.uni() - 0.4f) * 1.5f; b->ratePhase = 0;
        b->f1 = 350 + 500 * rng.uni(); b->f2 = b->f1 * (1.6f + 0.6f * rng.uni());
        b->bp.reset(); b->bp.setBandpass (fs, b->f1, 14); b->bp2.reset(); b->bp2.setBandpass (fs, b->f2, 10);
        const float dur = 0.25f + 0.6f * rng.uni();
        b->ca = (float) std::exp (-1.0 / (0.05 * fs)); b->aEnv = 1;
        b->cd = (float) std::exp (-1.0 / (dur * 0.4 * fs)); b->dEnv = 1;
        b->maxLen = (int) (dur * 3.0f * fs);
        panGains (pan, b->gl, b->gr);
    }

    void spawnWhoosh (float pan, float amt)
    {
        auto* b = freeBurst(); if (! b) return;
        b->on = true; b->type = 2; b->delay = 0; b->t = 0;
        b->noiseAmp = 0.004f * amt;
        b->f1 = 300; b->f2 = 1400 + 800 * rng.uni();
        b->ca = (float) std::exp (-1.0 / (0.07 * fs)); b->aEnv = 1;
        b->cd = (float) std::exp (-1.0 / (0.09 * fs)); b->dEnv = 1;
        b->maxLen = (int) (0.6 * fs);
        b->bp.reset();
        panGains (pan, b->gl, b->gr);
    }

    void renderBurst (Burst& b, float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (b.delay > 0) { --b.delay; continue; }
            b.aEnv *= b.ca; b.dEnv *= b.cd;
            const float env = (1.0f - b.aEnv) * b.dEnv;
            float y = 0;
            if (b.type == 0)
            {
                y = b.bp.process (rng.bi()) * b.noiseAmp * env * 4.0f;
                if (b.sineAmp > 0)
                {
                    b.sineEnv *= b.sineCd;
                    const float f = b.sineFreq * (1.0f + b.glide * (float) b.t / (float) fs);
                    b.phase += f / (float) fs; if (b.phase >= 1) b.phase -= 1;
                    y += std::sin (b.phase * (float) kTwoPi) * b.sineAmp * b.sineEnv * (1.0f - b.aEnv * 0.0f);
                }
            }
            else if (b.type == 1)    // stick-slip škripa
            {
                const float r = b.rate * (1.0f + b.glide * (float) b.t / (float) fs) * (1.0f + 0.15f * rng.bi());
                b.ratePhase += r / (float) fs;
                float imp = 0;
                if (b.ratePhase >= 1) { b.ratePhase -= 1; imp = 1.0f + 0.5f * rng.bi(); }
                y = (b.bp.process (imp) + 0.6f * b.bp2.process (imp)) * b.noiseAmp * env * 20.0f;
            }
            else                     // whoosh: šum sa pomjeranjem filtera
            {
                if ((b.t & 31) == 0)
                {
                    const float prog = std::min (1.0f, (float) b.t / (0.25f * (float) fs));
                    b.bp.setBandpass (fs, b.f1 + (b.f2 - b.f1) * std::sin (prog * (float) kPi), 0.8);
                }
                y = b.bp.process (rng.bi()) * b.noiseAmp * env * 3.0f;
            }
            L[i] += y * b.gl; R[i] += y * b.gr;
            if (++b.t > b.maxLen) { b.on = false; return; }
        }
    }

    void renderBreath (float* L, float* R, int n)
    {
        // ciklus: udah (kraći) → izdah → pauza; dubina prati aktivnost sviranja
        const float amp = perf * 0.0035f * (0.45f + 0.55f * std::min (1.0f, activity));
        for (int i = 0; i < n; ++i)
        {
            breathPhase += 1.0f / ((float) fs * breathDur);
            if (breathPhase >= 1.0f)
            {
                breathPhase = 0; breathState = (breathState + 1) % 3;
                breathDur = breathState == 0 ? 1.1f + 0.6f * rng.uni() : (breathState == 1 ? 1.6f + 1.0f * rng.uni() : 0.5f + 1.2f * rng.uni());
                breathAmp = 0.7f + 0.6f * rng.uni();
            }
            float y = 0;
            const float s = std::sin (breathPhase * (float) kPi);
            const float e = s * s * breathAmp;
            const float nz = breathLp.process (rng.bi());
            if (breathState == 0)      y = breathBpIn.process (nz) * e * 1.2f;
            else if (breathState == 1) y = breathBpEx.process (nz) * e;
            L[i] += y * amp * 6.0f; R[i] += y * amp * 6.0f;
        }
    }
};

} // namespace poshten
