// POSHTEN — Physical Modeling Piano by fiftyONE3
// VoltageEngine.h : ENGINE 3 — VOLTAGE (dva vintage analogna oscilatora kao jedan engine)
// Tok glasa: OSC A → filter A (svoja anvelopa filtera) ┐
//            OSC B → filter B (svoja anvelopa filtera) ┴→ zbir → VOLTAGE ADSR → (SHIMMER, faza 3) → izlaz
#pragma once
#include "../common/EngineCommon.h"
#include "../common/Adsr.h"
#include "VintageOsc.h"
#include "Shimmer.h"

namespace poshten
{
struct VoltageParams
{
    EngineRouting routing;
    int   maxVoices = 64;

    // po oscilatoru (A = 0, B = 1)
    int   wave[2]      { (int) OscWave::Strings, (int) OscWave::Saw };
    float level[2]     { 0.7f, 0.5f };
    int   octave[2]    { 0, -1 };
    int   semi[2]      { 0, 0 };
    float fine[2]      { 0.0f, 0.0f };       // centi
    float shape[2]     { 0.5f, 0.5f };
    float drift[2]     { 0.3f, 0.3f };
    float pan[2]       { -0.25f, 0.25f };
    float cutoff[2]    { 4000, 3000 }, resonance[2] { 0.15f, 0.2f }, filterEnv[2] { 0.2f, 0.3f };
    float keytrack[2]  { 0.5f, 0.5f }, drive[2] { 0.2f, 0.3f };
    float fA[2] { 0.5f, 0.01f }, fD[2] { 1.2f, 0.6f }, fS[2] { 0.85f, 0.8f }, fR[2] { 1.5f, 0.5f };   // anvelopa filtera

    // interakcija oscilatora: B je hard-sync na A, A frekvencijski moduliše B, ring modulacija A×B
    bool  oscSync = false;
    float fm = 0.0f, ring = 0.0f;
    ShimmerParams shimmer;

    // VOLTAGE ADSR (nivo cijelog engine-a)
    float ampA = 0.01f, ampD = 0.8f, ampS = 0.85f, ampR = 0.6f;
    float mpeBendRange = 48.0f;
};

//==============================================================================
class VoltageVoice
{
public:
    int  note = -1, channel = 1;
    bool keyDown = false, sustained = false;
    float perNoteBend = 0, pressure = 0, timbre = 0.5f;
    uint64_t order = 0;

    bool active() const { return amp.active(); }

    void start (int midiNote, int ch, float vel, uint64_t ord, uint32_t seed, double sampleRate)
    {
        fs = sampleRate;
        const bool retrig = active() && note == midiNote;
        note = midiNote; channel = ch; velocity = vel; order = ord;
        keyDown = true; sustained = false; perNoteBend = 0; pressure = 0; timbre = 0.5f;
        if (! retrig)
        {
            rng.setSeed (seed + (uint32_t) midiNote * 7919u);
            for (auto& o : osc) o.reset (rng);
            lad[0].reset(); lad[1].reset();
            amp.v = 0; fenv[0].v = fenv[1].v = 0;
        }
        static const float spreadTab[5] { -1.0f, 0.4f, -0.3f, 1.0f, 0.1f };
        staticDetune = spreadTab[midiNote % 5];
        amp.noteOn(); fenv[0].noteOn(); fenv[1].noteOn();
        for (auto& o : osc) o.fmEnv = 1.0f;
    }
    void release() { keyDown = false; amp.noteOff(); fenv[0].noteOff(); fenv[1].noteOff(); }
    void kill() { amp.stage = Adsr::Idle; amp.v = 0; }

    void render (float* L, float* R, int n, const VoltageParams& vp, const float* pitchSemis, float tuningA4, bool mpe)
    {
        if (! active()) return;
        amp.set (fs, vp.ampA, vp.ampD, vp.ampS, vp.ampR);
        bendSm += (perNoteBend - bendSm) * 0.3f;
        const float velGain = 0.35f + 0.65f * velocity;
        const float tShift = (mpe ? (timbre - 0.5f) * 3.0f : 0.0f) + pressure * 1.5f;   // MPE: CC74 i pritisak otvaraju filter

        // VOLTAGE ADSR jednom po uzorku (zajednički za oba oscilatora)
        float a[kBlock];
        for (int i = 0; i < n; ++i) a[i] = amp.next() * velGain;

        static const float waveGain[(int) OscWave::Count] { 1.0f, 1.1f, 1.1f, 0.62f, 0.7f, 1.7f, 1.5f, 1.2f, 1.65f, 1.05f, 0.95f, 1.15f };
        const bool interact = vp.oscSync || vp.fm > 0.0005f || vp.ring > 0.0005f;
        bool on[2]; float dt[2], gl[2], gr[2], drive[2], kt[2];
        for (int o = 0; o < 2; ++o)
        {
            fenv[o].set (fs, vp.fA[o], vp.fD[o], vp.fS[o], vp.fR[o]);
            on[o] = vp.level[o] > 0.0005f || (o == 0 && interact);
            const float drift = osc[o].drift (rng, vp.drift[o], n, fs) + staticDetune * vp.drift[o] * 3.0f;
            const float semis = (float) (note - 69) + 12.0f * vp.octave[o] + vp.semi[o] + (vp.fine[o] + drift) * 0.01f
                              + (pitchSemis ? pitchSemis[n - 1] : 0.0f) + bendSm;
            dt[o] = std::min (0.45f, (float) (tuningA4 * std::exp2 (semis / 12.0f) / fs));
            const float p = clampf (vp.pan[o], -1, 1);
            const float wg = waveGain[std::max (0, std::min ((int) OscWave::Count - 1, vp.wave[o]))] * vp.level[o];
            gl[o] = std::cos ((p + 1) * 0.25f * (float) kPi) * wg; gr[o] = std::sin ((p + 1) * 0.25f * (float) kPi) * wg;
            drive[o] = 1.0f + vp.drive[o] * 4.0f;
            kt[o] = vp.keytrack[o] * (float) (note - 60) / 12.0f;
        }

        constexpr int kSub = 16;
        for (int i0 = 0; i0 < n; i0 += kSub)
        {
            const int m = std::min (kSub, n - i0);
            float G[2], K[2];
            for (int o = 0; o < 2; ++o)
            {
                double fc = vp.cutoff[o] * std::exp2 (vp.filterEnv[o] * fenv[o].v * 7.0f + kt[o] + tShift);
                fc = clampd (fc, 20.0, fs * 0.45);
                const float g = (float) std::tan (kPi * fc / fs);
                G[o] = g / (1.0f + g);
                const float nyq = (float) clampd ((fc / fs - 0.3) / 0.15, 0.0, 1.0);   // manje rezonance blizu Nyquista
                K[o] = vp.resonance[o] * 3.9f * (1.0f - 0.5f * nyq);
            }
            for (int i = i0; i < i0 + m; ++i)
            {
                fenv[0].next(); fenv[1].next();
                float ya = 0, yb = 0;
                if (on[0])
                {
                    const float before = osc[0].ph[0];
                    ya = osc[0].process (vp.wave[0], dt[0], vp.shape[0], rng, fs);
                    if (vp.oscSync && osc[0].ph[0] < before) osc[1].syncReset();       // hard sync B → A
                }
                if (on[1])
                {
                    const float dtb = std::max (0.0f, std::min (0.45f, dt[1] * (1.0f + vp.fm * 2.0f * ya)));   // FM A → B
                    yb = osc[1].process (vp.wave[1], dtb, vp.shape[1], rng, fs);
                    if (vp.ring > 0.0005f) yb = yb * (1.0f - vp.ring) + 2.0f * ya * yb * vp.ring;           // ring A × B
                }
                const float fa = vp.level[0] > 0.0005f ? lad[0].process (ya, G[0], K[0], drive[0]) : 0.0f;
                const float fb = on[1] ? lad[1].process (yb, G[1], K[1], drive[1]) : 0.0f;
                const float g = a[i] * 0.5f;
                L[i] += (fa * gl[0] + fb * gl[1]) * g;
                R[i] += (fa * gr[0] + fb * gr[1]) * g;
            }
        }
    }

private:
    double fs = 48000;
    Rng rng;
    VintageOsc osc[2];
    Ladder lad[2];
    Adsr amp, fenv[2];
    float velocity = 1, staticDetune = 0, bendSm = 0;
};

//==============================================================================
class VoltageEngine : public EngineBase
{
public:
    static constexpr int kMaxVoices = 64;

    void prepare (double sampleRate) override { fs = sampleRate; shimmer.prepare (fs); allSoundOff(); }
    void setParams (const VoltageParams& p) { params = p; }
    const VoltageParams& getParams() const { return params; }
    void setSeed (uint32_t s) { seed = s; }
    void setMpe (bool on) { mpe = on; }

    void noteOn (int note, float velocity01, int channel) override
    {
        if (velocity01 <= 0) { noteOff (note, channel); return; }
        if (velocity01 < 0.008f) return;          // nijemo pritisnuta tipka (za PHYSICAL) — ovdje tišina
        VoltageVoice* v = nullptr;
        for (auto& x : voices) if (x.active() && x.note == note && x.channel == channel) { v = &x; break; }
        if (! v) v = allocate();
        v->start (note, channel, clampf (velocity01, 0, 1), ++order, seed, fs);
    }

    void noteOff (int note, int channel) override
    {
        for (auto& v : voices)
            if (v.active() && v.note == note && v.keyDown && (v.channel == channel || ! mpe))
            {
                if (sustain >= 0.5f) { v.keyDown = false; v.sustained = true; } else v.release();
            }
    }

    void setSustain (float v01) override
    {
        const bool wasDown = sustain >= 0.5f;
        sustain = clampf (v01, 0, 1);
        if (wasDown && sustain < 0.5f)
            for (auto& v : voices) if (v.active() && v.sustained && ! v.keyDown) { v.sustained = false; v.release(); }
    }
    void setSostenuto (bool) override {}
    void setSoftPedal (float) override {}
    void setChannelBend (int ch, float semis) override { for (auto& v : voices) if (v.active() && v.channel == ch) v.perNoteBend = semis; }
    void setChannelPressure (int ch, float x) override { for (auto& v : voices) if (v.active() && v.channel == ch) v.pressure = clampf (x, 0, 1); }
    void setChannelTimbre (int ch, float x) override { for (auto& v : voices) if (v.active() && v.channel == ch) v.timbre = clampf (x, 0, 1); }
    void allNotesOff() override { for (auto& v : voices) v.release(); }
    void allSoundOff() override { for (auto& v : voices) v.kill(); shimmer.clear(); }
    int  activeVoices() const override { int n = 0; for (auto& v : voices) n += v.active() ? 1 : 0; return n; }

    void render (float* L, float* R, int n, const PerfBlock& perf) override
    {
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);
        for (auto& v : voices)
            if (v.active()) v.render (L, R, n, params, perf.pitchSemis, perf.tuningA4, perf.mpe);
        for (int i = 0; i < n; ++i) { L[i] *= kOutputTrim; R[i] *= kOutputTrim; }
        shimmer.setParams (params.shimmer);
        shimmer.process (L, R, n);              // SHIMMER djeluje samo na VOLTAGE
    }

    static constexpr float kOutputTrim = 0.40f;   // mf akord 4 note ≈ −29 dBFS RMS (isto kao PHYSICAL)

private:
    double fs = 48000;
    VoltageParams params;
    VoltageVoice voices[kMaxVoices];
    Shimmer shimmer;
    uint64_t order = 0;
    uint32_t seed = 51003u;
    float sustain = 0;
    bool mpe = false;

    VoltageVoice* allocate()
    {
        const int maxV = std::max (8, std::min (kMaxVoices, params.maxVoices));
        for (int i = 0; i < maxV; ++i) if (! voices[i].active()) return &voices[i];
        VoltageVoice* best = &voices[0];
        for (int i = 0; i < maxV; ++i)
        {
            auto& v = voices[i];
            const bool vRel = ! v.keyDown, bRel = ! best->keyDown;
            if ((vRel && ! bRel) || (vRel == bRel && v.order < best->order)) best = &v;
        }
        best->kill();
        return best;
    }
};

} // namespace poshten
