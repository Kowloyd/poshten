// POSHTEN — Physical Modeling Piano by fiftyONE3
// PoshtenSynth.h : vrh DSP-a. Tri nezavisna engine-a + router nota + globalni mikser + master + zaštitni limiter.
//
//   MIDI ─► router ─► PHYSICAL ─┐
//            │       SPECTRAL ─┼─► GLOBAL MIXER ─► mod (shelf/tremolo) ─► expression ─► MASTER ─► DC ─► limiter ─► OUT
//            └─────► VOLTAGE  ─┘
//
// Nezavisan od JUCE-a: koriste ga plugin, offline render i testovi.
#pragma once
#include "common/EngineCommon.h"
#include "physical/PhysicalEngine.h"
#include "spectral/SpectralEngine.h"
#include "voltage/VoltageEngine.h"
#include "common/Arpeggiator.h"
#include <cstring>
#include <algorithm>

#if defined(__SSE__) || defined(_M_X64) || defined(_M_IX86)
 #include <xmmintrin.h>
 #define POSHTEN_HAS_SSE 1
#endif

namespace poshten
{
enum class ModTarget : int { Vibrato = 0, Tremolo, Brightness, Age, Count };
enum EngineId : int { kPhysical = 0, kSpectral = 1, kVoltage = 2, kNumEngines = 3 };

struct GlobalParams
{
    float masterGainDb   = 0.0f;
    float pitchBendRange = 2.0f;      // 0..24 polutona
    float mpeBendRange   = 48.0f;
    int   modTarget      = (int) ModTarget::Vibrato;
    float modDepth       = 0.5f;
    float modRateHz      = 5.5f;
    float velocityCurve  = 0.5f;      // 0 meka, 0.5 linearna, 1 tvrda
    float tuningA4       = 440.0f;
    bool  mpe            = false;
};

class PoshtenSynth
{
public:
    static constexpr float kLimiterCeiling = 0.891f;   // −1 dBFS
    static constexpr double kLookaheadSec  = 0.001;    // 1 ms

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        physical.prepare (fs);
        spectral.prepare (fs);
        voltage.prepare (fs);
        for (auto& g : engineGain) { g.setTime (fs, 0.012); g.reset (0); }
        for (auto& r : running) r = false;
        bendSm.setTime (fs, 0.008); bendSm.reset (0);
        modSm.setTime (fs, 0.02); modSm.reset (0);
        exprSm.setTime (fs, 0.02); exprSm.reset (1);
        masterSm.setTime (fs, 0.03); masterSm.reset ((float) dbToGain (global.masterGainDb));
        dcR = (float) (1.0 - kTwoPi * 8.0 / fs);
        dcxL = dcxR = dcyL = dcyR = 0;
        lookahead = std::max (1, (int) std::lround (kLookaheadSec * fs));
        limDL.allocate (lookahead + 8); limDR.allocate (lookahead + 8);
        gainRing.assign ((size_t) lookahead + 1, 1.0f); ringPos = 0;
        limEnv = 1.0f;
        limAtt = (float) std::exp (-1.0 / (lookahead * 0.125));
        limRel = (float) std::exp (-1.0 / (0.12 * fs));
        lastShelf = -100;
        std::memset (noteMap, -1, sizeof (noteMap));
        lfoPhase = 0;
        for (auto& a : arp) a.prepare (fs);
    }

    int latencySamples() const { return lookahead; }

    //==========================================================================
    void setGlobal   (const GlobalParams& g)   { global = g; physical.setMpe (g.mpe); voltage.setMpe (g.mpe); spectral.setMpe (g.mpe); }
    void setPhysical (const PhysicalParams& p) { auto q = p; q.pitchBendRange = global.pitchBendRange; q.mpeBendRange = global.mpeBendRange; physical.setParams (q); route[kPhysical] = p.routing; voltage.setSeed (p.seed); }
    void setSpectral (const SpectralParams& p) { spectral.setParams (p); route[kSpectral] = p.routing; }
    void setVoltage  (const VoltageParams& p)  { voltage.setParams (p); route[kVoltage] = p.routing; }

    // ARP po engine-u. Uključivanje/isključivanje prebacuje držane tipke bez zaglavljenih nota.
    void setArp (int e, const ArpParams& p)
    {
        auto& a = arp[e];
        const bool was = a.getParams().on;
        a.setParams (p);
        if (was == p.on) return;
        Arpeggiator::Event ev[Arpeggiator::kMaxEvents];
        if (! p.on)
        {
            for (int i = 0, n = a.stop (ev); i < n; ++i) engine (e).noteOff (ev[i].note, ev[i].ch);
            // tipke koje svirač još drži nastavljaju da sviraju direktno
            for (int ch = 0; ch < 16; ++ch)
                for (int nt = 0; nt < 128; ++nt)
                    if (noteMap[e][ch][nt] >= 0 && arpHeld[e][ch][nt]) { engine (e).noteOn (noteMap[e][ch][nt], arpVel[e][ch][nt], ch + 1); arpHeld[e][ch][nt] = false; }
            a.clearHeld();
        }
        else
        {
            for (int ch = 0; ch < 16; ++ch)
                for (int nt = 0; nt < 128; ++nt)
                    if (noteMap[e][ch][nt] >= 0)
                    {
                        engine (e).noteOff (noteMap[e][ch][nt], ch + 1);
                        a.keyDown (noteMap[e][ch][nt], 0.7f, ch + 1); arpHeld[e][ch][nt] = true; arpVel[e][ch][nt] = 0.7f;
                    }
        }
    }

    // transport DAW-a (poziva se na početku svakog bloka hosta)
    void setTransport (double bpmNow, double ppqNow, bool playing)
    {
        bpm = bpmNow > 1.0 ? bpmNow : 120.0;
        if (playing) ppq = ppqNow;            // u reprodukciji: tačna pozicija DAW-a
        hostPlaying = playing;
    }

    //==========================================================================
    // MIDI
    void noteOn (int note, float velocity01, int channel)
    {
        if (velocity01 <= 0) { noteOff (note, channel); return; }
        const int ch = std::max (1, std::min (16, channel));
        const float v = velocity01 < 0.008f ? velocity01   // nijema tipka ostaje nijema
                      : std::pow (clampf (velocity01, 0, 1), std::exp ((0.5f - global.velocityCurve) * 1.4f));
        for (int e = 0; e < kNumEngines; ++e)
        {
            if (! route[e].accepts (note, ch)) continue;
            const int tn = note + route[e].transpose;
            if (tn < 0 || tn > 127) continue;
            noteMap[e][ch - 1][note] = (int8_t) tn;
            if (arp[e].getParams().on && v >= 0.008f) { arp[e].keyDown (tn, v, ch); arpHeld[e][ch - 1][note] = true; arpVel[e][ch - 1][note] = v; }
            else engine (e).noteOn (tn, v, ch);
        }
    }

    void noteOff (int note, int channel)
    {
        const int ch = std::max (1, std::min (16, channel));
        for (int e = 0; e < kNumEngines; ++e)
        {
            const int tn = noteMap[e][ch - 1][note];
            if (tn < 0) continue;
            noteMap[e][ch - 1][note] = -1;
            if (arpHeld[e][ch - 1][note]) { arp[e].keyUp (tn, ch); arpHeld[e][ch - 1][note] = false; }
            else engine (e).noteOff (tn, ch);
        }
    }

    void setSustain (float v)     { sustain = clampf (v, 0, 1); for (int e = 0; e < kNumEngines; ++e) engine (e).setSustain (sustain); }
    void setSostenuto (bool d)    { sostenuto = d; for (int e = 0; e < kNumEngines; ++e) engine (e).setSostenuto (d); }
    void setSoftPedal (float v)   { soft = clampf (v, 0, 1); for (int e = 0; e < kNumEngines; ++e) engine (e).setSoftPedal (soft); }
    void setPitchBend (float norm){ bendNorm = clampf (norm, -1, 1); }
    void setModWheel (float v)    { modWheel = clampf (v, 0, 1); }
    void setExpression (float v)  { expression = clampf (v, 0, 1); }
    void setLfoPhase (double ph)  { lfoPhase = ph - std::floor (ph); }
    void setChannelBend (int ch, float norm)     { for (int e = 0; e < kNumEngines; ++e) engine (e).setChannelBend (ch, clampf (norm, -1, 1) * global.mpeBendRange); }
    void setChannelPressure (int ch, float v)    { for (int e = 0; e < kNumEngines; ++e) engine (e).setChannelPressure (ch, v); }
    void setChannelTimbre (int ch, float v)      { for (int e = 0; e < kNumEngines; ++e) engine (e).setChannelTimbre (ch, v); }
    void allNotesOff()
    {
        Arpeggiator::Event ev[Arpeggiator::kMaxEvents];
        for (int e = 0; e < kNumEngines; ++e) { for (int i = 0, n = arp[e].stop (ev); i < n; ++i) engine (e).noteOff (ev[i].note, ev[i].ch); arp[e].clearHeld(); engine (e).allNotesOff(); }
        std::memset (noteMap, -1, sizeof (noteMap)); std::memset (arpHeld, 0, sizeof (arpHeld));
    }
    void allSoundOff() { for (int e = 0; e < kNumEngines; ++e) engine (e).allSoundOff(); }

    //==========================================================================
    void process (float* L, float* R, int numSamples)
    {
       #if POSHTEN_HAS_SSE
        const unsigned int csr = _mm_getcsr();
        _mm_setcsr (csr | 0x8040);       // FTZ + DAZ (bez denormala); na ARM-u to radi ScopedNoDenormals u pluginu
       #endif
        for (int done = 0; done < numSamples; )
        {
            const int n = std::min (kBlock, numSamples - done);
            processBlock (L + done, R + done, n);
            done += n;
        }
       #if POSHTEN_HAS_SSE
        _mm_setcsr (csr);
       #endif
    }

    // stanje za GUI i testove
    int   activeVoices (int e) const { return engineC (e).activeVoices(); }
    bool  isRunning (int e) const    { return running[e]; }
    float getSustain() const         { return sustain; }
    float getSoft() const            { return soft; }
    bool  getSostenuto() const       { return sostenuto; }
    int getSafetyResets() const { return safetyResets; }     // broj aktiviranja zaštite od NaN (dijagnostika)
    float getLimiterGain() const     { return limEnv; }
    PhysicalEngine& getPhysical()    { return physical; }
    double getPpq() const            { return ppq; }

private:
    double fs = 48000;
    GlobalParams global;
    PhysicalEngine physical;
    SpectralEngine spectral;
    VoltageEngine voltage;
    EngineRouting route[kNumEngines] { {}, { false }, {} };
    Smoother engineGain[kNumEngines];
    bool running[kNumEngines] {};
    int safetyResets = 0;
    int8_t noteMap[kNumEngines][16][128];
    bool  arpHeld[kNumEngines][16][128] {};
    float arpVel[kNumEngines][16][128] {};
    Arpeggiator arp[kNumEngines];
    double ppq = 0, bpm = 120;
    bool hostPlaying = false;
    float eBuf[kNumEngines][2][kBlock] {};

    float sustain = 0, soft = 0, bendNorm = 0, modWheel = 0, expression = 1;
    bool  sostenuto = false;
    Smoother bendSm, modSm, exprSm, masterSm;
    double lfoPhase = 0;
    Biquad shelfL, shelfR; float lastShelf = -100;
    float dcR = 0.999f, dcxL = 0, dcxR = 0, dcyL = 0, dcyR = 0;
    // limiter
    int lookahead = 48, ringPos = 0;
    FracDelay limDL, limDR;
    std::vector<float> gainRing;
    float limEnv = 1, limAtt = 0.9f, limRel = 0.9999f;

    float pitchBuf[kBlock] {}, tremBuf[kBlock] {}, eL[kBlock] {}, eR[kBlock] {};

    EngineBase& engine (int e) { return e == kPhysical ? (EngineBase&) physical : (e == kSpectral ? (EngineBase&) spectral : (EngineBase&) voltage); }
    const EngineBase& engineC (int e) const { return e == kPhysical ? (const EngineBase&) physical : (e == kSpectral ? (const EngineBase&) spectral : (const EngineBase&) voltage); }

    void processBlock (float* L, float* R, int n)
    {
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);

        // --- mod wheel + LFO, pitch bend
        modSm.target = modWheel;
        float mw = 0; for (int i = 0; i < n; ++i) mw = modSm.next();
        const float mAmt = mw * global.modDepth;
        const auto target = (ModTarget) global.modTarget;
        bendSm.target = bendNorm * global.pitchBendRange;
        const double lfoInc = global.modRateHz / fs;
        const float vibDepth = target == ModTarget::Vibrato ? mAmt * 0.6f : 0.0f;
        const float tremDepth = target == ModTarget::Tremolo ? mAmt * 0.7f : 0.0f;
        for (int i = 0; i < n; ++i)
        {
            lfoPhase += lfoInc; if (lfoPhase >= 1) lfoPhase -= 1;
            const float s = (float) std::sin (lfoPhase * kTwoPi);
            pitchBuf[i] = bendSm.next() + vibDepth * s;
            tremBuf[i] = 1.0f - tremDepth * (0.5f + 0.5f * s);
        }

        // --- ARP događaji u ovom bloku (sample-tačno), pa render engine-a po segmentima između događaja
        const double bps = bpm / 60.0 / fs;
        struct Ev { int off; int e; Arpeggiator::Event a; };
        Ev evs[kNumEngines * Arpeggiator::kMaxEvents]; int nev = 0;
        for (int e = 0; e < kNumEngines; ++e)
            if (arp[e].getParams().on && (running[e] || route[e].on))
            {
                Arpeggiator::Event tmp[Arpeggiator::kMaxEvents];
                const int k = arp[e].advance (n, ppq, bps, tmp);
                for (int i = 0; i < k; ++i) evs[nev++] = { tmp[i].offset, e, tmp[i] };
            }
        std::sort (evs, evs + nev, [] (const Ev& a, const Ev& b) { return a.off < b.off || (a.off == b.off && ! a.a.on && b.a.on); });
        ppq += n * bps;

        for (int e = 0; e < kNumEngines; ++e)
            if (! running[e] && route[e].on) running[e] = true;

        int pos = 0, ei = 0;
        while (pos < n)
        {
            while (ei < nev && evs[ei].off <= pos)
            {
                const auto& x = evs[ei++];
                if (x.a.on) engine (x.e).noteOn (x.a.note, x.a.vel, x.a.ch); else engine (x.e).noteOff (x.a.note, x.a.ch);
            }
            const int end = ei < nev ? std::min (n, evs[ei].off) : n;
            if (end <= pos) continue;
            PerfBlock perf;
            perf.pitchSemis = pitchBuf + pos;
            perf.tuningA4 = global.tuningA4;
            perf.mpe = global.mpe;
            for (int e = 0; e < kNumEngines; ++e)
            {
                if (! running[e]) continue;
                perf.ageMod = (e == kPhysical && target == ModTarget::Age) ? mAmt : 0.0f;
                engine (e).render (eBuf[e][0] + pos, eBuf[e][1] + pos, end - pos, perf);
            }
            pos = end;
        }

        // --- zaštita (faza 6): engine koji vrati NaN/Inf se utiša za ovaj blok i resetuje; host nikad ne dobija NaN
        for (int e = 0; e < kNumEngines; ++e)
        {
            if (! running[e]) continue;
            float sum = 0;
            for (int i = 0; i < n; ++i) sum += eBuf[e][0][i] * 0.0f + eBuf[e][1][i] * 0.0f;   // NaN/Inf × 0 = NaN
            if (! std::isfinite (sum))
            {
                std::fill (eBuf[e][0], eBuf[e][0] + n, 0.0f);
                std::fill (eBuf[e][1], eBuf[e][1] + n, 0.0f);
                engine (e).allSoundOff();
                ++safetyResets;
            }
        }

        // --- globalni mikser (ON/OFF i nivo bez klika; ugašen engine se ne računa)
        for (int e = 0; e < kNumEngines; ++e)
        {
            auto& gs = engineGain[e];
            gs.target = route[e].on ? route[e].level * route[e].level : 0.0f;
            if (! running[e]) { gs.reset (0); continue; }
            for (int i = 0; i < n; ++i)
            {
                const float g = gs.next();
                L[i] += eBuf[e][0][i] * g; R[i] += eBuf[e][1][i] * g;
            }
            if (! route[e].on && gs.v < 1e-3f)          // −60 dB: ostatak se gasi, engine prestaje da se računa
            {
                engine (e).allNotesOff(); engine (e).allSoundOff();
                running[e] = false;
                for (auto& c : noteMap[e]) std::memset (c, -1, sizeof (c));
                std::memset (arpHeld[e], 0, sizeof (arpHeld[e]));
                arp[e].clearHeld();
            }
        }

        // --- svjetlina (mod), tremolo, expression, master, DC
        const float shelfDb = target == ModTarget::Brightness ? mAmt * 10.0f : 0.0f;
        if (std::fabs (shelfDb - lastShelf) > 0.05f) { shelfL.setHighShelf (fs, 2500, shelfDb); shelfR.setHighShelf (fs, 2500, shelfDb); lastShelf = shelfDb; }
        exprSm.target = expression;
        masterSm.target = (float) dbToGain (global.masterGainDb);
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (shelfDb != 0) { l = shelfL.process (l); r = shelfR.process (r); }
            const float g = tremBuf[i] * exprSm.next() * masterSm.next();
            l *= g; r *= g;
            const float yl = l - dcxL + dcR * dcyL; dcxL = l; dcyL = yl;
            const float yr = r - dcxR + dcR * dcyR; dcxR = r; dcyR = yr;
            L[i] = yl; R[i] = yr;
        }

        // --- zaštitni limiter sa 1 ms unaprijed (radi samo kad je zbir preko −1 dBFS)
        for (int i = 0; i < n; ++i)
        {
            const float pk = std::max (std::fabs (L[i]), std::fabs (R[i]));
            gainRing[(size_t) ringPos] = pk > kLimiterCeiling ? kLimiterCeiling / pk : 1.0f;
            ringPos = (ringPos + 1) % (int) gainRing.size();
            float gmin = 1.0f;
            for (float x : gainRing) gmin = x < gmin ? x : gmin;
            limEnv = gmin < limEnv ? gmin + (limEnv - gmin) * limAtt : gmin + (limEnv - gmin) * limRel;
            limDL.write (L[i]); limDR.write (R[i]);
            L[i] = clampf (limDL.readInt (lookahead) * limEnv, -kLimiterCeiling, kLimiterCeiling);   // apsolutna granica
            R[i] = clampf (limDR.readInt (lookahead) * limEnv, -kLimiterCeiling, kLimiterCeiling);
        }
    }
};

} // namespace poshten
