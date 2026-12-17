// POSHTEN — Physical Modeling Piano by fiftyONE3
// SpectralEngine.h : ENGINE 2 — SPECTRAL (električni klavir, spektralno komponentno modelovanje)
//
// Inspirisano strukturom Yamaha CP1 (tip klavira + pretpojačalo → modulacioni efekat → pojačalo/kompresor → prostor),
// sa sopstvenim modelom; bez semplova i bez tuđeg koda. Svaki glas se gradi iz komponenti:
//   1) harmonijski parcijali sa sopstvenim spektralnim anvelopama (dvostepeno opadanje, brže za više parcijale)
//   2) neharmonijski "tine/bell" parcijali (brzo opadaju, zavise od jačine udara)
//   3) tonebar rezonanca (dugo držani osnovni ton)
//   4) prelazni udar: filtrirani šum + "thump", kratki spektralni bljesak na početku
//   5) nelinearnost pickupa (parni/neparni harmonici, "bark" kod jačeg udara)
//   6) zvuk otpuštanja i prigušivača
// Tipovi: Tine 73, Tine 78 Suitcase, Reed 200, Electric Grand, FM EP.
#pragma once
#include "../common/EngineCommon.h"
#include "../common/Adsr.h"
#include "../common/Reverb.h"

namespace poshten
{
enum class SpectralType : int { Tine73 = 0, Suitcase78, Reed200, ElectricGrand, FMEP, Count };
inline const char* const* spectralTypeNames() { static const char* n[] { "Tine 73", "Tine 78 Suitcase", "Reed 200", "Electric Grand", "FM EP" }; return n; }
enum class SpectralMod : int { Off = 0, Tremolo, Autopan, Chorus, Phaser, Count };
inline const char* const* spectralModNames() { static const char* n[] { "Off", "Tremolo", "Autopan", "Chorus", "Phaser" }; return n; }

struct SpectralParams
{
    EngineRouting routing { false };
    int maxVoices = 64;
    float envA = 0.0f, envD = 1.0f, envS = 1.0f, envR = 0.0f;   // SPECTRAL ADSR (R = sporije prigušenje, 0 = prirodno)

    // --- glavni panel
    int   type = 0;
    float tone = 0.5f, bell = 0.5f, bark = 0.4f, decay = 0.5f, hammer = 0.5f, drive = 0.2f;
    int   modType = 1;
    float modRate = 4.5f, modDepth = 0.35f, comp = 0.3f, space = 0.15f;

    // --- EDIT: Spectral Components
    float harmLevel = 1.0f, bellLevel = 0.6f, transLevel = 0.6f, releaseLevel = 0.5f, bodyLevel = 0.3f;
    // --- Harmonic Structure
    int   partials = 14;          // 4..20
    float evenOdd = 0.0f;         // −1 (neparni) … +1 (parni)
    float tilt = 0.0f;            // −1 tamnije … +1 svjetlije
    float stretch = 0.3f;         // neharmoničnost parcijala
    float keyTilt = 0.5f;         // svjetlina prati registar
    // --- Transients
    float noiseLevel = 0.5f, noiseFreq = 3000.0f, noiseDecay = 0.008f, thumpLevel = 0.5f, thumpFreq = 180.0f;
    // --- Tine / Bell
    float bellRatio = 1.0f, bellDecay = 0.35f, bellDetune = 0.3f, bellVel = 0.7f, bellSpread = 0.5f;
    // --- Decay
    float decayHF = 4.0f, twoStage = 0.5f, releaseTime = 0.15f, damperNoise = 0.4f, decayKey = 0.5f;
    // --- Resonance
    float bodyFreq = 220.0f, bodyQ = 1.5f, tonebar = 0.4f, cabinet = 0.4f;
    // --- Velocity
    float velBright = 0.6f, velBell = 0.6f, velBark = 0.7f, velRange = 34.0f, velTrans = 0.7f;
    // --- Dynamics
    float compAttack = 0.01f, compRelease = 0.15f, compMakeup = 3.0f, driveAsym = 0.3f;
    // --- Tone Shaping
    float bass = 0.0f, mid = 0.0f, midFreq = 800.0f, treble = 0.0f, pickupPos = 0.5f;
    // --- Advanced Modeling
    float pickupEven = 0.5f, pickupOdd = 0.3f, flash = 0.4f, flashTime = 0.03f, voiceDetune = 0.2f, stereoSpread = 0.5f;
};

//==============================================================================
// Model tipa: unutrašnji podaci po kojima se tipovi razlikuju (parametri ih zatim oblikuju)
struct SpectralTypeModel
{
    float rolloff;        // nagib harmonika (veće = tamnije)
    float oddBias;        // > 0 naglašava neparne (jezičak), < 0 parne
    float t60C4;          // opadanje osnovnog tona na C4 [s]
    float bellRatios[4];  // neharmonijski odnosi
    float bellAmp;
    float pickupGain;     // koliko pickup boji
    float stretchScale;   // neharmoničnost "žice"
    float beat;           // treperenje (dvije žice kod Electric Grand)
    float eqBass, eqMid, eqTreble;
};
inline const SpectralTypeModel& spectralModel (int t)
{
    static const SpectralTypeModel m[(int) SpectralType::Count] {
        { 1.9f,  0.0f, 7.0f, { 5.4f, 7.1f, 11.2f, 15.9f }, 0.55f, 1.0f, 0.4f, 0.0f,  0.0f,  1.5f,  1.0f },  // Tine 73
        { 2.1f, -0.1f, 8.0f, { 5.4f, 7.1f, 11.2f, 15.9f }, 0.45f, 1.1f, 0.4f, 0.0f,  3.0f, -1.0f, -0.5f },  // Tine 78 Suitcase
        { 1.35f, 0.55f, 3.2f, { 2.9f, 6.3f, 9.7f, 13.1f }, 0.25f, 1.4f, 0.2f, 0.0f, -1.0f,  3.0f,  0.5f },  // Reed 200
        { 1.05f, 0.0f, 9.0f, { 3.03f, 4.07f, 5.1f, 6.2f }, 0.12f, 0.3f, 1.5f, 0.8f,  0.5f,  0.0f,  2.5f },  // Electric Grand
        { 2.0f,  0.0f, 5.0f, { 14.0f, 1.0f, 1.0f, 1.0f }, 0.5f,  0.2f, 0.0f, 0.0f,  0.0f,  1.0f,  2.0f },  // FM EP
    };
    return m[std::max (0, std::min ((int) SpectralType::Count - 1, t))];
}

//==============================================================================
class SpectralVoice
{
public:
    static constexpr int kMaxPartials = 20, kBells = 4;
    int  note = -1, channel = 1;
    bool active = false, keyDown = false, sustained = false;
    float perNoteBend = 0, pressure = 0, timbre = 0.5f;
    uint64_t order = 0;
    float env = 0;   // praćenje nivoa (za krađu glasova i oslobađanje)

    void start (int midiNote, int ch, float vel, uint64_t ord, const SpectralParams& p, double sampleRate, float tuningA4, uint32_t seed)
    {
        fs = sampleRate; note = midiNote; channel = ch; order = ord; velocity = vel;
        active = true; keyDown = true; sustained = false; releasing = false; perNoteBend = 0; pressure = 0; timbre = 0.5f;
        t = 0; env = 1;
        Rng r (seed * 31u + (uint32_t) midiNote * 977u + (uint32_t) ord);
        rng = r;
        const auto& m = spectralModel (p.type);
        model = p.type;
        const float detCents = p.voiceDetune * 6.0f * r.bi();
        f0 = tuningA4 * std::pow (2.0f, (midiNote - 69) / 12.0f + detCents / 1200.0f);
        const float kn = clampf ((midiNote - 21) / 87.0f, 0, 1);

        // --- svjetlina: TONE + jačina udara + registar + TILT
        const float bright = clampf (p.tone + p.velBright * (vel - 0.5f) + p.keyTilt * (kn - 0.4f) * 0.6f, 0.0f, 1.0f);
        const float roll = m.rolloff * (1.6f - 1.2f * bright) - p.tilt * 0.8f;
        const float B = p.stretch * m.stretchScale * 4e-4f * (1.0f + 6.0f * kn * kn);
        // --- opadanje: osnovni T60 po registru, DECAY i KEY tracking
        const float t60 = m.t60C4 * (0.3f + 1.4f * p.decay) * std::pow (261.6f / f0, 0.3f + 0.5f * p.decayKey);
        nPart = 0;
        const float twoStage = clampf (p.twoStage, 0, 1);
        for (int k = 1; k <= std::max (4, std::min (kMaxPartials, p.partials)); ++k)
        {
            const float fk = k * f0 * std::sqrt (1.0f + B * k * k);
            if (fk > 0.45f * fs) break;
            float a = std::pow ((float) k, -std::max (0.2f, roll));
            const bool odd = (k & 1) != 0;
            const float eo = clampf (p.evenOdd - m.oddBias, -1, 1);
            if (k > 1) a *= odd ? (1.0f - 0.8f * std::max (0.0f, eo)) : (1.0f + 0.8f * std::min (0.0f, eo)) * (1.0f + 0.5f * std::max (0.0f, eo));
            const float tk = t60 / (1.0f + (p.decayHF - 1.0f) * (k - 1) / 6.0f);
            auto& pt = part[nPart++];
            pt.set (fk, fs, r.uni());
            pt.amp = a * p.harmLevel;
            pt.slow = expCoef (tk);
            pt.fast = expCoef (tk * 0.12f);
            pt.wFast = twoStage * 0.6f; pt.eFast = 1; pt.eSlow = 1;
            pt.beatPh = r.uni(); pt.beatInc = (0.3f + 1.2f * r.uni()) / (float) fs; pt.beatDepth = m.beat * 0.18f;
        }
        // --- tonebar: dugo držani osnovni ton (rezonanca)
        tonebar.set (f0, fs, r.uni());
        tonebar.amp = p.tonebar * 0.35f; tonebar.slow = expCoef (t60 * 2.2f); tonebar.fast = tonebar.slow; tonebar.wFast = 0; tonebar.eSlow = 1; tonebar.eFast = 0;
        tonebar.beatDepth = 0;
        // --- bell/tine parcijali
        const float bellV = p.bellLevel * p.bell * m.bellAmp * (1.0f - p.bellVel + p.bellVel * vel * vel * 1.6f);
        for (int b = 0; b < kBells; ++b)
        {
            const float ratio = 1.0f + (m.bellRatios[b] - 1.0f) * p.bellRatio * (0.8f + 0.4f * p.bellSpread * (b / 3.0f));
            const float fb = f0 * ratio * std::pow (2.0f, p.bellDetune * 12.0f * r.bi() / 1200.0f);
            auto& bp = bell[b];
            bp.set (fb, fs, r.uni());
            bp.amp = fb < 0.45f * fs ? bellV / (1.0f + b * 0.8f) : 0.0f;
            bp.slow = expCoef (p.bellDecay * (1.0f - 0.15f * b) * (0.5f + 0.5f * (1.0f - kn)));
            bp.fast = bp.slow; bp.wFast = 0; bp.eSlow = 1; bp.eFast = 0; bp.beatDepth = 0;
        }
        // --- FM EP: dva modulatora (1:1 tijelo, 14:1 tine)
        fmC = fmM1 = fmM2 = 0;
        fmI1 = (0.4f + 2.2f * bright) * (0.4f + 0.8f * vel);
        fmI2 = p.bell * p.bellLevel * 1.4f * (0.3f + p.bellVel * vel);
        fmE1 = 1; fmE2 = 1; fmD1 = expCoef (0.25f + 1.2f * p.decay); fmD2 = expCoef (0.03f + 0.25f * p.bellDecay);
        fmAmpSlow = expCoef (t60); fmAmp = 1; fmFast = expCoef (t60 * 0.15f); fmAmpFast = twoStage * 0.5f;

        // --- prelazni udar i bljesak
        const float hv = p.hammer * p.transLevel * (1.0f - p.velTrans + p.velTrans * vel);
        noiseAmp = hv * p.noiseLevel * 0.5f;
        noiseEnv = 1; noiseDec = expCoef (std::max (0.001f, p.noiseDecay));
        noiseBp.setBandpass (fs, p.noiseFreq * (0.8f + 0.4f * kn), 1.2);
        noiseBp.reset();      // svaki udar počinje od čistog stanja (ne zavisi od toga ko je ranije koristio slot)
        thumpAmp = hv * p.thumpLevel * 0.6f; thumpPh = 0; thumpInc = p.thumpFreq / (float) fs; thumpEnv = 1; thumpDec = expCoef (0.03f);
        flashAmt = p.flash * (0.4f + 0.6f * vel); flashEnv = 1; flashDec = expCoef (std::max (0.002f, p.flashTime));
        // --- pickup (nelinearnost) i "bark"
        pickA2 = p.pickupEven * m.pickupGain * 0.9f; pickA3 = p.pickupOdd * m.pickupGain * 0.6f;
        pickOff = (p.pickupPos - 0.5f) * 0.6f;
        barkDrive = 1.0f + p.bark * (1.0f - p.velBark + p.velBark * vel * vel) * 3.0f * m.pickupGain;
        // --- nivo po jačini udara
        static const float typeGain[(int) SpectralType::Count] { 1.0f, 1.0f, 1.5f, 0.9f, 0.9f };   // izjednačen nivo tipova
        velGain = std::pow (10.0f, -(1.0f - vel) * p.velRange / 20.0f) * typeGain[std::max (0, std::min (4, p.type))];
        // --- otpuštanje
        damperAmp = p.damperNoise * p.releaseLevel * 0.25f * (0.4f + 0.6f * vel);
        damperBp.setBandpass (fs, 320.0 + 300.0 * kn, 1.0); damperEnv = 0;
        damperBp.reset();
        // --- panorama
        const float pan = clampf ((kn - 0.5f) * 1.6f * p.stereoSpread, -1, 1);
        gL = std::cos ((pan + 1) * 0.25f * (float) kPi); gR = std::sin ((pan + 1) * 0.25f * (float) kPi);
        adsr.v = 0; adsr.noteOn();
        lastRelease = -1; lastRatio = -1;   // prvi render postavlja visinu (i FM korak)
        buildBank();
    }

    void release()
    {
        keyDown = false;
        if (releasing) return;
        releasing = true;
        damperEnv = 1;
    }

    void render (float* L, float* R, int n, const SpectralParams& p, const float* pitchSemis, float sustainLift)
    {
        if (! active) return;
        adsr.set (fs, p.envA, p.envD, p.envS, 1.0f);
        // otpuštanje: prigušivač (ili R ADSR-a, ako je duži) — pedala drži ton
        const bool damping = releasing && sustainLift < 0.5f;
        if (p.envR != lastRelease) { lastRelease = p.envR; relCoefEff = expCoef (std::max (p.releaseTime, p.envR * 1.2f)); }
        const float semis = (pitchSemis ? pitchSemis[n - 1] : 0.0f) + perNoteBend;
        const float ratio = std::exp2 (semis / 12.0f);
        if (std::fabs (ratio - lastRatio) > 1e-6f) { retune (ratio); lastRatio = ratio; }
        const float bark = barkDrive * (1.0f + pressure);
        const float norm = 1.0f / (1.0f + pickA2 * 0.5f + pickA3 * 0.5f);
        // prigušivač: uračunat u koeficijente opadanja (isto kao množenje posle svakog uzorka)
        const float rel = damping ? relCoefEff : 1.0f;
        for (int q = 0; q < nb4; ++q) { kSlow[q] = bSlow[q] * rel; kFast[q] = bFast[q] * rel; }
        float peak = 0;
        for (int i = 0; i < n; ++i)
        {
            const float e = keyDown || sustainLift >= 0.5f || ! releasing ? adsr.next() : adsr.v;
            float x = 0;
            if (model == (int) SpectralType::FMEP)
            {
                fmE1 *= fmD1; fmE2 *= fmD2;
                fmAmp *= fmAmpSlow; fmAmpFast *= fmFast;
                if (damping) { fmAmp *= relCoefEff; fmAmpFast *= relCoefEff; }
                const float m1 = std::sin (fmM1 * (float) kTwoPi), m2 = std::sin (fmM2 * (float) kTwoPi);
                x = std::sin ((fmC + fmI1 * fmE1 * 0.159f * m1 + fmI2 * fmE2 * 0.159f * m2) * (float) kTwoPi) * (fmAmp + fmAmpFast) * p.harmLevel;
                fmC += fmInc; fmM1 += fmInc; fmM2 += fmInc * 14.0f * p.bellRatio;
                fmC -= std::floor (fmC); fmM1 -= std::floor (fmM1); fmM2 -= std::floor (fmM2);
            }
            flashEnv *= flashDec;
            x += anyBeat ? bankTick<true> (flashAmt * flashEnv) : bankTick<false> (flashAmt * flashEnv);
            // pickup: x je "pomjeraj jezička"; asimetrična kriva → parni/neparni harmonici, bark kod jačeg udara
            const float d = x * bark * 0.5f;
            float y = (d + pickA2 * ((d + pickOff) * (d + pickOff) - pickOff * pickOff) + pickA3 * d * d * d) * norm / bark * 2.0f;
            // prelazni udar
            noiseEnv *= noiseDec; thumpEnv *= thumpDec;
            if (noiseEnv > 1e-4f) y += noiseBp.process (rng.bi()) * noiseAmp * noiseEnv * 4.0f;
            if (thumpEnv > 1e-4f) { thumpPh += thumpInc; if (thumpPh >= 1) thumpPh -= 1; y += std::sin (thumpPh * (float) kTwoPi) * thumpAmp * thumpEnv; }
            if (damperEnv > 1e-4f && damping) { damperEnv *= 0.9985f; y += damperBp.process (rng.bi()) * damperAmp * damperEnv * 3.0f; }
            y *= velGain * e;
            L[i] += y * gL; R[i] += y * gR;
            peak = std::max (peak, std::fabs (y));
        }
        t += n;
        bankHousekeeping();
        env = std::max (peak, env * 0.7f);
        if (t > (int) (0.05 * fs) && env < 2e-5f && noiseEnv < 1e-4f) active = false;
    }

private:
    struct Partial
    {
        float c = 1, s = 0, cw = 1, sw = 0, amp = 0, slow = 1, fast = 1, eSlow = 1, eFast = 1, wFast = 0;
        float beatPh = 0, beatInc = 0, beatDepth = 0, baseFreq = 0, fsr = 48000;
        void set (float f, double fs, float phase01)
        {
            baseFreq = f; fsr = (float) fs;
            const float w = (float) kTwoPi * f / (float) fs;
            cw = std::cos (w); sw = std::sin (w);
            c = std::cos (phase01 * (float) kTwoPi); s = std::sin (phase01 * (float) kTwoPi);
        }
    };

    double fs = 48000;
    Rng rng;
    int model = 0, nPart = 0, t = 0;
    float velocity = 1, f0 = 440, lastRatio = 1;
    Partial part[kMaxPartials], bell[kBells], tonebar;
    bool releasing = false;
    float relCoefEff = 0.99f, lastRelease = -1;
    // FM
    float fmC = 0, fmM1 = 0, fmM2 = 0, fmInc = 0, fmI1 = 1, fmI2 = 0, fmE1 = 1, fmE2 = 1, fmD1 = 1, fmD2 = 1, fmAmp = 1, fmAmpSlow = 1, fmFast = 1, fmAmpFast = 0;
    // prelazi
    float noiseAmp = 0, noiseEnv = 0, noiseDec = 0.9f, thumpAmp = 0, thumpPh = 0, thumpInc = 0, thumpEnv = 0, thumpDec = 0.9f;
    float flashAmt = 0, flashEnv = 0, flashDec = 0.9f;
    Biquad noiseBp, damperBp; float damperAmp = 0, damperEnv = 0;
    // pickup
    float pickA2 = 0, pickA3 = 0, pickOff = 0, barkDrive = 1;
    float velGain = 1, gL = 0.7f, gR = 0.7f;
    Adsr adsr;

    float expCoef (float t60) const { return (float) std::pow (10.0, -3.0 / (std::max (0.001f, t60) * fs)); }

    // ---- banka oscilatora (optimizacija, faza 6): parcijali + zvona + tonebar u SoA nizovima, grupe po 4
    //      (kompajler ih računa SIMD instrukcijama), utihnuli oscilatori se izbacuju
    static constexpr int kBank = 28;
    alignas (16) float bC[kBank] {}, bS[kBank] {}, bCw[kBank] {}, bSw[kBank] {}, bAmp[kBank] {}, bES[kBank] {}, bEF[kBank] {},
                       bSlow[kBank] {}, bFast[kBank] {}, bWF[kBank] {}, bFlw[kBank] {}, bPh[kBank] {}, bInc[kBank] {}, bDep[kBank] {},
                       bFreq[kBank] {}, kSlow[kBank] {}, kFast[kBank] {};
    int nb = 0, nb4 = 0;
    bool anyBeat = false;

    void bankAdd (const Partial& p, float flashWeight)
    {
        if (p.amp <= 0.0f || nb >= kBank) return;
        const int q = nb++;
        bC[q] = p.c; bS[q] = p.s; bCw[q] = p.cw; bSw[q] = p.sw; bAmp[q] = p.amp; bES[q] = p.eSlow; bEF[q] = p.eFast;
        bSlow[q] = p.slow; bFast[q] = p.fast; bWF[q] = p.wFast; bFlw[q] = flashWeight;
        bPh[q] = p.beatPh; bInc[q] = p.beatInc; bDep[q] = p.beatDepth; bFreq[q] = p.baseFreq;
    }
    void bankPad()
    {
        nb4 = (nb + 3) & ~3;
        for (int q = nb; q < nb4; ++q)
        {
            bC[q] = 1; bS[q] = 0; bCw[q] = 1; bSw[q] = 0; bAmp[q] = 0; bES[q] = 0; bEF[q] = 0; bSlow[q] = 1; bFast[q] = 1;
            bWF[q] = 0; bFlw[q] = 0; bPh[q] = 0; bInc[q] = 0; bDep[q] = 0; bFreq[q] = 0;
        }
        anyBeat = false;
        for (int q = 0; q < nb; ++q) anyBeat |= bDep[q] > 0.0f;
    }
    void buildBank()
    {
        nb = 0;
        if (model != (int) SpectralType::FMEP)
        {
            for (int k = 0; k < nPart; ++k) bankAdd (part[k], 2.0f * (float) k / (float) nPart);
            for (auto& b : bell) bankAdd (b, 0.0f);
        }
        bankAdd (tonebar, 0.0f);
        bankPad();
    }
    template <bool Beat>
    inline float bankTick (float fl)
    {
        float acc[4] { 0, 0, 0, 0 };
        for (int k = 0; k < nb4; k += 4)
            for (int j = 0; j < 4; ++j)
            {
                const int q = k + j;
                const float c = bC[q], s = bS[q];
                const float nc = c * bCw[q] - s * bSw[q];
                const float ns = c * bSw[q] + s * bCw[q];
                bC[q] = nc; bS[q] = ns;
                const float eS = bES[q] * kSlow[q], eF = bEF[q] * kFast[q];
                bES[q] = eS; bEF[q] = eF;
                float a = bAmp[q] * (eS + (eF - eS) * bWF[q]) * (1.0f + fl * bFlw[q]);
                if constexpr (Beat)
                {
                    float ph = bPh[q] + bInc[q];
                    ph -= ph >= 1.0f ? 1.0f : 0.0f;
                    bPh[q] = ph;
                    a *= 1.0f - bDep[q] * (1.0f - 2.0f * std::fabs (ph - 0.5f));   // treperenje dvije žice
                }
                acc[j] += ns * a;
            }
        return (acc[0] + acc[1]) + (acc[2] + acc[3]);
    }
    // jednom po bloku: renormalizacija rotacije i izbacivanje utihnulih oscilatora (< −140 dB)
    void bankHousekeeping()
    {
        for (int q = 0; q < nb; ++q) { const float g = 1.5f - 0.5f * (bC[q] * bC[q] + bS[q] * bS[q]); bC[q] *= g; bS[q] *= g; }
        bool removed = false;
        for (int q = 0; q < nb;)
        {
            const float lvl = bAmp[q] * std::max (bES[q], bEF[q]) * (1.0f + 2.0f * flashAmt);
            if (lvl < 1e-7f)
            {
                const int last = nb - 1;
                bC[q] = bC[last]; bS[q] = bS[last]; bCw[q] = bCw[last]; bSw[q] = bSw[last]; bAmp[q] = bAmp[last]; bES[q] = bES[last]; bEF[q] = bEF[last];
                bSlow[q] = bSlow[last]; bFast[q] = bFast[last]; bWF[q] = bWF[last]; bFlw[q] = bFlw[last]; bPh[q] = bPh[last]; bInc[q] = bInc[last];
                bDep[q] = bDep[last]; bFreq[q] = bFreq[last];
                --nb; removed = true;
            }
            else ++q;
        }
        if (removed) bankPad();
    }

    void retune (float ratio)
    {
        for (int q = 0; q < nb; ++q)
        {
            const float w = (float) kTwoPi * std::min (bFreq[q] * ratio, 0.45f * (float) fs) / (float) fs;
            bCw[q] = std::cos (w); bSw[q] = std::sin (w);
        }
        fmInc = f0 * ratio / (float) fs;
    }
};

//==============================================================================
class SpectralEngine : public EngineBase
{
public:
    static constexpr int kMaxVoices = 64;

    void prepare (double sampleRate) override
    {
        fs = sampleRate;
        reverb.prepare (fs); reverb.setMode (0);
        chorusL.allocate ((int) (0.05 * fs)); chorusR.allocate ((int) (0.05 * fs));
        allSoundOff();
        lastEq = -1;
    }
    void setParams (const SpectralParams& p) { params = p; }
    const SpectralParams& getParams() const { return params; }
    void setTuning (float a4) { tuningA4 = a4; }

    void noteOn (int note, float vel, int channel) override
    {
        if (vel <= 0) { noteOff (note, channel); return; }
        if (vel < 0.008f) return;
        SpectralVoice* v = nullptr;
        for (auto& x : voices) if (x.active && x.note == note && x.channel == channel) { v = &x; break; }   // ponovni udar
        if (! v) v = allocate();
        v->start (note, channel, clampf (vel * (1.0f - 0.3f * soft), 0, 1), ++order, params, fs, tuningA4, 7919u);   // soft pedala
        idle = false;
    }
    void noteOff (int note, int channel) override
    {
        for (auto& v : voices)
            if (v.active && v.note == note && v.keyDown && (v.channel == channel || ! mpe)) v.release();
    }
    void setSustain (float v) override { sustain = clampf (v, 0, 1); }
    void setSostenuto (bool) override {}
    void setSoftPedal (float v) override { soft = clampf (v, 0, 1); }
    void setChannelBend (int ch, float semis) override { for (auto& v : voices) if (v.active && v.channel == ch) v.perNoteBend = semis; }
    void setChannelPressure (int ch, float x) override { for (auto& v : voices) if (v.active && v.channel == ch) v.pressure = clampf (x, 0, 1); }
    void setChannelTimbre (int ch, float x) override { for (auto& v : voices) if (v.active && v.channel == ch) v.timbre = clampf (x, 0, 1); }
    void allNotesOff() override { for (auto& v : voices) if (v.active) v.release(); }
    void allSoundOff() override
    {
        for (auto& v : voices) v.active = false;
        reverb.clear(); chorusL.clear(); chorusR.clear();
        for (auto& a : phL) a.reset();
        for (auto& a : phR) a.reset();
        for (auto* f : { &bodyL, &bodyR, &cabL, &cabR, &eqL[0], &eqL[1], &eqL[2], &eqR[0], &eqR[1], &eqR[2] }) f->reset();
        phFbL = phFbR = 0; lfo = 0;
        compEnv = 0; idle = true; silent = 0;
    }
    void setMpe (bool on) { mpe = on; }
    int activeVoices() const override { int n = 0; for (auto& v : voices) n += v.active ? 1 : 0; return n; }

    void render (float* L, float* R, int n, const PerfBlock& perf) override
    {
        std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f);
        if (idle) return;
        tuningA4 = perf.tuningA4;
        const auto& p = params;
        const float lift = sustain >= 0.5f ? 1.0f : 0.0f;
        for (auto& v : voices) if (v.active) v.render (L, R, n, p, perf.pitchSemis, lift);

        updateFilters();
        // tijelo / ormarić (rezonance) + pretpojačalo (EQ, drive)
        const float body = p.bodyLevel, cab = p.cabinet * 0.6f;
        const float drv = 1.0f + p.drive * 6.0f, asym = p.driveAsym * 0.35f;
        const float drvNorm = 1.0f / std::tanh (drv * 0.5f) * 0.5f;
        const float asymOff = fastTanh (drv * asym);        // konstanta bloka (ranije računata dvaput po uzorku)
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            l += bodyL.process (l) * body + cabL.process (l) * cab;
            r += bodyR.process (r) * body + cabR.process (r) * cab;
            for (auto* f : { &eqL[0], &eqL[1], &eqL[2] }) l = f->process (l);
            for (auto* f : { &eqR[0], &eqR[1], &eqR[2] }) r = f->process (r);
            if (p.drive > 0.001f)
            {
                l = (fastTanh (drv * (l + asym)) - asymOff) * drvNorm;
                r = (fastTanh (drv * (r + asym)) - asymOff) * drvNorm;
            }
            L[i] = l; R[i] = r;
        }
        modulation (L, R, n);
        compressor (L, R, n);
        for (int i = 0; i < n; ++i) { L[i] *= kOutputTrim; R[i] *= kOutputTrim; }
        reverb.process (L, R, n, p.space);

        float e = 0; for (int i = 0; i < n; ++i) e += L[i] * L[i] + R[i] * R[i];
        if (activeVoices() == 0 && e < 1e-12f * n) { silent += n; if (silent > (int) fs) idle = true; } else silent = 0;
    }

    static constexpr float kOutputTrim = 0.44f;   // izjednačeno sa PHYSICAL i VOLTAGE na fabričkim presetima (faza 5)

private:
    double fs = 48000;
    SpectralParams params;
    SpectralVoice voices[kMaxVoices];
    uint64_t order = 0;
    float sustain = 0, soft = 0, tuningA4 = 440;
    bool mpe = false, idle = true;
    int silent = 0;
    FdnReverb reverb;
    Biquad bodyL, bodyR, cabL, cabR, eqL[3], eqR[3];
    float lastEq = -1;
    // modulacioni efekti
    double lfo = 0;
    FracDelay chorusL, chorusR;
    Allpass1 phL[4], phR[4];
    float phFbL = 0, phFbR = 0;
    float compEnv = 0;

    SpectralVoice* allocate()
    {
        const int maxV = std::max (8, std::min (kMaxVoices, params.maxVoices));
        for (int i = 0; i < maxV; ++i) if (! voices[i].active) return &voices[i];
        SpectralVoice* best = &voices[0]; float bs = 1e30f;
        for (int i = 0; i < maxV; ++i)
        {
            const float sc = voices[i].env * (voices[i].keyDown ? 100.0f : 1.0f) + (float) voices[i].order * 1e-9f;
            if (sc < bs) { bs = sc; best = &voices[i]; }
        }
        best->active = false;
        return best;
    }

    void updateFilters()
    {
        const auto& p = params;
        const auto& m = spectralModel (p.type);
        const float key = p.bass + p.mid * 7 + p.midFreq * 0.001f + p.treble * 13 + p.bodyFreq * 0.01f + p.bodyQ * 17 + (float) p.type * 31;
        if (key == lastEq) return;
        lastEq = key;
        for (auto* f : { &bodyL, &bodyR }) f->setBandpass (fs, p.bodyFreq, std::max (0.3f, p.bodyQ));
        for (auto* f : { &cabL, &cabR }) f->setBandpass (fs, 110.0, 0.9);
        for (auto* e : { eqL, eqR })
        {
            e[0].setLowShelf (fs, 140.0, p.bass + m.eqBass);
            e[1].setPeak (fs, p.midFreq, 0.8, p.mid + m.eqMid);
            e[2].setHighShelf (fs, 3200.0, p.treble + m.eqTreble);
        }
    }

    void modulation (float* L, float* R, int n)
    {
        const auto& p = params;
        const auto type = (SpectralMod) p.modType;
        if (type == SpectralMod::Off || p.modDepth <= 0.0005f) return;
        const double inc = p.modRate / fs;
        for (int i = 0; i < n; ++i)
        {
            lfo += inc; if (lfo >= 1) lfo -= 1;
            const float s = (float) std::sin (lfo * kTwoPi), c = (float) std::cos (lfo * kTwoPi);
            switch (type)
            {
                case SpectralMod::Tremolo: { const float g = 1.0f - p.modDepth * (0.5f + 0.5f * s); L[i] *= g; R[i] *= g; break; }
                case SpectralMod::Autopan: { const float pn = p.modDepth * s; L[i] *= 1.0f - std::max (0.0f, pn); R[i] *= 1.0f + std::min (0.0f, pn); break; }
                case SpectralMod::Chorus:
                {
                    chorusL.write (L[i]); chorusR.write (R[i]);
                    const float base = (float) (0.007 * fs), dep = (float) (0.003 * fs) * p.modDepth;
                    const float wl = chorusL.read (base + dep * s), wr = chorusR.read (base + dep * c);
                    L[i] = 0.7f * L[i] + 0.55f * wl; R[i] = 0.7f * R[i] + 0.55f * wr; break;
                }
                case SpectralMod::Phaser:
                {
                    const float aL = -0.25f - 0.65f * (0.5f + 0.5f * s) * p.modDepth, aR = -0.25f - 0.65f * (0.5f + 0.5f * c) * p.modDepth;
                    float xl = L[i] + phFbL * 0.4f, xr = R[i] + phFbR * 0.4f;
                    for (auto& a : phL) { a.a = aL; xl = a.process (xl); }
                    for (auto& a : phR) { a.a = aR; xr = a.process (xr); }
                    phFbL = xl; phFbR = xr;
                    L[i] = 0.6f * (L[i] + xl); R[i] = 0.6f * (R[i] + xr); break;
                }
                default: break;
            }
        }
    }

    void compressor (float* L, float* R, int n)
    {
        const auto& p = params;
        if (p.comp <= 0.0005f) return;
        const float thr = std::pow (10.0f, (-6.0f - 30.0f * p.comp) / 20.0f);
        const float ratio = 1.5f + 6.0f * p.comp;
        const float att = (float) std::exp (-1.0 / (std::max (0.0005f, p.compAttack) * fs));
        const float rel = (float) std::exp (-1.0 / (std::max (0.005f, p.compRelease) * fs));
        const float makeup = std::pow (10.0f, p.compMakeup / 20.0f);
        for (int i = 0; i < n; ++i)
        {
            const float lvl = std::max (std::fabs (L[i]), std::fabs (R[i])) * kOutputTrim * 4.0f;
            compEnv = lvl > compEnv ? lvl + (compEnv - lvl) * att : lvl + (compEnv - lvl) * rel;
            float g = 1.0f;
            if (compEnv > thr) g = std::pow (compEnv / thr, 1.0f / ratio - 1.0f);
            L[i] *= g * makeup; R[i] *= g * makeup;
        }
    }
};

} // namespace poshten
