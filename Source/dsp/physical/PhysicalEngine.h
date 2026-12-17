// POSHTEN — Physical Modeling Piano by fiftyONE3
// PhysicalEngine.h : ENGINE 1 — PHYSICAL (fizički model klavira, bez semplova)
// Žice (waveguide), čekići, prigušivači, rezonantna ploča, kućište, simpatetička rezonancija,
// mehanika, izvođač i sopstveni reverb. Piše SAMO svoj izlaz; miks radi PoshtenSynth.
#pragma once
#include "../common/EngineCommon.h"
#include "../common/Reverb.h"
#include "PhysicalParams.h"
#include "KeyModel.h"
#include "PianoVoice.h"
#include "Resonance.h"
#include "NoiseEngine.h"

namespace poshten
{
class PhysicalEngine : public EngineBase
{
public:
    static constexpr int kMaxVoices = 64;

    void prepare (double sampleRate) override
    {
        fs = sampleRate;
        keys.prepare (fs, params);
        // najduža petlja = najniža dozvoljena visina (20 Hz); bend ispod toga se ograničava
        const int maxLoop = (int) (fs / 20.0) + 64;
        for (auto& v : voices) v.prepare (fs, maxLoop);
        soundboard.prepare (fs, params.seed);
        cabinet.prepare (fs, params.seed);
        sympathetic.prepare (fs);
        sympathetic.tune (keys);
        symVersion = keys.version;
        noise.prepare (fs, params.seed);
        reverb.prepare (fs);
        reverb.setMode (params.reverbMode);
        for (auto* r : { radL, radR })
        {
            r[0].setHighShelf (fs, 450.0, 10.0);
            r[1].setHighShelf (fs, 1500.0, 7.0);
            r[2].setPeak (fs, 260.0, 0.9, -2.5);     // manje "blata" → transparentnije
            r[3].setPeak (fs, 105.0, 0.8, 2.0);      // tijelo u basu → gušće
            r[4].setHighShelf (fs, 8500.0, 2.5);     // vazduh
            r[5].setLowpass (fs, 15500.0, 0.6);
            for (int i = 0; i < 6; ++i) r[i].reset();
        }
        std::fill (std::begin (keyHeld), std::end (keyHeld), false);
        std::fill (std::begin (sostKeys), std::end (sostKeys), false);
        wobblePhase = 0;
        idle = true; silentSamples = 0;     // posle prepare je sve tiho: ne računaj tišinu prvu sekundu (faza 6)
        lastAge = -1;
    }

    void setParams (const PhysicalParams& p) { params = p; }
    const PhysicalParams& getParams() const { return params; }

    //==========================================================================
    void noteOn (int note, float velocity01, int channel) override
    {
        const int k = note - kLowestNote;
        if (velocity01 <= 0) { noteOff (note, channel); return; }
        if (k < 0 || k >= kNumKeys) return;                // van opsega klavira
        wake();
        keyHeld[k] = true;
        if (velocity01 < 0.008f) return;                   // nijemo pritisnuta tipka: prigušivač se diže, čekić ne udara
        const auto& kd = keys.keys[(size_t) k];

        // dinamika: velocity (već prošla globalnu krivu) → brzina čekića [m/s]
        const float v = clampf (velocity01, 0, 1);
        const float vmax = 5.5f;
        const float kn = k / 87.0f;   // tvrđi diskantni čekići trebaju veću minimalnu brzinu
        const float vmin = vmax * std::pow (10.0f, -(0.5f + 1.3f * params.dynamicRange)) * (1.0f + 6.0f * kn * kn * kn);
        float hv = vmin * std::pow (vmax / vmin, v);
        float stiff = 1.0f;
        if (soft > 0) { hv *= 1.0f - 0.35f * params.softPedalAmount * soft; stiff *= 1.0f - 0.45f * params.softPedalAmount * soft; }

        PianoVoice* voice = nullptr;
        for (auto& vc : voices) if (vc.active && vc.key == k) { voice = &vc; break; }   // ponovni udar iste žice
        if (! voice) voice = allocateVoice();

        const double maxUp = std::min (4.0, std::exp2 (std::max ((double) params.pitchBendRange, 2.0) / 12.0));
        const float inst = 1.0f - params.tuningStability;
        const float glide = v * v * (4.0f + 8.0f * inst + 4.0f * effAge);
        voice->start (kd, k, note, channel, hv, stiff, maxUp, glide, ++order, kd.buzz * v * v);
        voice->perNoteBend = 0;
        noise.noteOn (k, v, kd.pan * params.stereoWidth);
    }

    void noteOff (int note, int channel) override
    {
        const int k = note - kLowestNote;
        if (k < 0 || k >= kNumKeys) return;
        keyHeld[k] = false;
        bool any = false;
        for (auto& v : voices)
            if (v.active && v.key == k && v.keyDown && (v.channel == channel || ! mpe)) { v.release(); any = true; }
        if (any)
        {
            wake();
            const auto& kd = keys.keys[(size_t) k];
            noise.noteOff (k, kd.pan * params.stereoWidth, kd.hasDamper && sustain < 0.3f && ! sostKeys[k]);
        }
    }

    void allNotesOff() override { for (auto& v : voices) v.release(); std::fill (std::begin (keyHeld), std::end (keyHeld), false); }
    void allSoundOff() override
    {
        for (auto& v : voices) v.active = false;
        reverb.clear(); sympathetic.clear();
    }

    void setSustain (float v01) override
    {
        const bool wasDown = sustain >= 0.5f, isDown = v01 >= 0.5f;
        sustain = clampf (v01, 0, 1);
        if (wasDown != isDown) { wake(); noise.pedal (isDown); }
    }
    void setSostenuto (bool down) override
    {
        if (down && ! sostenuto)
        {
            for (auto& v : voices) if (v.active && v.keyDown) v.sostenutoHeld = true;
            for (int k = 0; k < kNumKeys; ++k) sostKeys[k] = keyHeld[k];
        }
        if (! down) { for (auto& v : voices) v.sostenutoHeld = false; std::fill (std::begin (sostKeys), std::end (sostKeys), false); }
        sostenuto = down;
    }
    void setSoftPedal (float v01) override { soft = clampf (v01, 0, 1); }
    void setMpe (bool on) { mpe = on; }

    void setChannelBend (int channel, float semis) override
    { for (auto& v : voices) if (v.active && v.channel == channel) v.perNoteBend = semis; }
    void setChannelPressure (int channel, float v01) override
    { for (auto& v : voices) if (v.active && v.channel == channel) v.pressure = clampf (v01, 0, 1); }
    void setChannelTimbre (int channel, float v01) override
    { for (auto& v : voices) if (v.active && v.channel == channel) v.timbre = clampf (v01, 0, 1); }

    int activeVoices() const override { int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n; }

    //==========================================================================
    void render (float* L, float* R, int n, const PerfBlock& perf) override
    {
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);
        // mirovanje: nema glasova, nema izvođača i rep je utihnuo → ništa se ne računa
        if (idle && params.performer <= 0.0f) return;
        idle = false;
        std::fill (bridge, bridge + n, 0.0f);

        // efektivni parametri (mod wheel → Age); tabela tipki se preračunava samo pri vidljivoj promjeni
        PhysicalParams eff = params;
        eff.tuningA4 = perf.tuningA4;
        eff.age = clampf (params.age + perf.ageMod * (1.0f - params.age), 0, 1);
        if (std::fabs (eff.age - lastAge) < 0.002f && lastAge >= 0) eff.age = lastAge; else lastAge = eff.age;
        effAge = eff.age;
        keys.update (eff);
        if (keys.version != symVersion) { sympathetic.tune (keys); symVersion = keys.version; }

        wobblePhase += n / fs * 0.17;
        const float inst = 1.0f - params.tuningStability;
        const float wobble = inst > 0.6f ? (inst - 0.6f) * 12.0f * (float) std::sin (wobblePhase * kTwoPi) : 0.0f;

        VoiceBlockControl ctl;
        ctl.pitchSemis = perf.pitchSemis;
        ctl.sustainLift = clampf ((sustain - 0.15f) / 0.6f, 0, 1);
        ctl.kappa = 0.0002f + 0.0007f * params.soundboard;
        ctl.harmonics = std::max (1.0f, std::min (512.0f, params.harmonics));
        ctl.stereoWidth = params.stereoWidth;
        ctl.tuningWobble = wobble;
        ctl.mpeBendRange = params.mpeBendRange;
        ctl.envA = params.envA; ctl.envD = params.envD; ctl.envS = params.envS; ctl.envR = params.envR;
        ctl.unisonSpread = 0.35f + 0.65f * params.stereoWidth;
        bool voiceOn[kNumKeys] {};
        for (auto& v : voices)
            if (v.active) { v.render (L, R, bridge, n, ctl); if (v.active) voiceOn[v.key] = true; }

        // zračenje rezonantne ploče: akceleracija ~ +6 dB/okt u srednjem opsegu, pad na vrhu
        for (int i = 0; i < n; ++i)
        {
            { float x = L[i]; for (auto& b : radL) x = b.process (x); L[i] = x; }
            { float x = R[i]; for (auto& b : radR) x = b.process (x); R[i] = x; }
        }

        bool held[kNumKeys];
        for (int k = 0; k < kNumKeys; ++k) held[k] = keyHeld[k] || sostKeys[k];
        sympathetic.process (bridge, L, R, n, held, voiceOn, ctl.sustainLift, params.sympathetic, params.stereoWidth);
        soundboard.setAmount (params.soundboard, effAge);
        soundboard.process (bridge, L, R, n);

        noise.setAmounts (params.mechanicalNoise, params.performer, effAge, params.hammerHardness);
        noise.process (L, R, n);

        cabinet.setAmount (params.cabinet);
        cabinet.process (L, R, n);

        // kalibracija nivoa engine-a (rezerva za zbir tri engine-a; vidi tools/audit)
        for (int i = 0; i < n; ++i) { L[i] *= kOutputTrim; R[i] *= kOutputTrim; }

        reverb.setMode (params.reverbMode);
        reverb.process (L, R, n, params.reverbMix);

        // detekcija mirovanja (1 s potpune tišine bez glasova)
        float e = 0; for (int i = 0; i < n; ++i) e += L[i] * L[i] + R[i] * R[i];
        if (activeVoices() == 0 && params.performer <= 0.0f && e < 1e-12f * n)
        { silentSamples += n; if (silentSamples > (int) (0.25 * fs)) idle = true; }   // 0.25 s ispod −120 dB → mirovanje
        else silentSamples = 0;
    }

    // za GUI / testove
    bool isKeyHeld (int note) const { const int k = note - kLowestNote; return k >= 0 && k < kNumKeys && keyHeld[k]; }
    static constexpr float kOutputTrim = 0.68f;   // mf akord 4 note ≈ −29 dBFS RMS, ff akord 8 nota ≈ −1 dBFS peak

private:
    double fs = 48000;
    PhysicalParams params;
    KeyTable keys;
    PianoVoice voices[kMaxVoices];
    Soundboard soundboard;
    Cabinet cabinet;
    SympatheticBank sympathetic;
    NoiseEngine noise;
    FdnReverb reverb;
    uint32_t symVersion = 0;
    uint64_t order = 0;
    bool  keyHeld[kNumKeys] {}, sostKeys[kNumKeys] {};
    float sustain = 0, soft = 0;
    bool  sostenuto = false, mpe = false;
    float effAge = 0, lastAge = -1;
    double wobblePhase = 0;
    Biquad radL[6], radR[6];
    float bridge[kBlock] {};
    bool idle = false;
    int silentSamples = 0;
    void wake() { idle = false; silentSamples = 0; }

    PianoVoice* allocateVoice()
    {
        const int maxV = std::max (8, std::min (kMaxVoices, params.maxVoices));
        for (int i = 0; i < maxV; ++i) if (! voices[i].active) return &voices[i];
        // krađa: najtiši otpušteni glas, inače najstariji
        PianoVoice* best = &voices[0]; float bestScore = 1e30f;
        for (int i = 0; i < maxV; ++i)
        {
            auto& v = voices[i];
            const float score = v.env * (v.keyDown ? 100.0f : 1.0f) + (float) v.startOrder * 1e-9f;
            if (score < bestScore) { bestScore = score; best = &v; }
        }
        best->active = false;
        return best;
    }
};

} // namespace poshten
