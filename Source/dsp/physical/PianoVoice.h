// POSHTEN — Physical Modeling Piano by fiftyONE3
// PianoVoice.h : jedan glas = jedna tipka: 1–3 žice (digital waveguide), nelinearni čekić, prigušivač
#pragma once
#include "../common/DspUtil.h"
#include "KeyModel.h"
#include "../common/Adsr.h"

namespace poshten
{
//==============================================================================
// Bidirekcioni digital waveguide jedne žice.
//
//   prečka(nut) ──a──► [čekić] ──b──► V(frakciono) ─► disperzija ─► gubici ─► most(bridge)
//        ▲  (−1)                                                             │ (−1 + sprega mosta)
//        └────────d◄──── [čekić] ◄──────────────c────────────────────────────┘
//
struct PianoString
{
    FixedDelay a, b, c, d;
    FracDelay  v;
    Allpass1   ap[4];
    LossFilter loss;
    int   M = 0;
    int   La = 1, Lb = 1, Lc = 1, Ld = 1, fixedTotal = 4;
    float Z = 2, invTwoZ = 0.25f;
    float baseG = 0.999f;
    double freq = 440, fsr = 48000, lossP = 0.1, dispA = 0;
    float invFsr = 1.0f / 48000.0f;
    float ys = 0;                       // pomjeraj žice u tački udara
    // izlazi tekućeg uzorka
    float aOut = 0, cOut = 0, dOut = 0, bArr = 0;
    // frakciono kašnjenje (interpolirano po pod-blokovima)
    float Vcur = 10, Vstep = 0;

    void allocate (int maxFixed, int maxFrac)
    {
        a.allocate (maxFixed); b.allocate (maxFixed); c.allocate (maxFixed); d.allocate (maxFixed);
        v.allocate (maxFrac);
    }

    void clear()
    {
        a.clear(); b.clear(); c.clear(); d.clear(); v.clear();
        for (auto& f : ap) f.reset();
        loss.reset(); ys = 0;
    }

    double filterLag (double w) const   // fazno kašnjenje filtera u uzorcima
    {
        double lag = lowpassLag (w, lossP);
        for (int i = 0; i < M; ++i) lag += allpassLag (w, dispA);
        return lag / w;
    }

    // Vraća true ako je bilo potrebno resetovati linije (promijenjena geometrija)
    bool setup (const KeyData& kd, double f, double fs, double maxUpRatio, bool keepState)
    {
        freq = f; fsr = fs; invFsr = (float) (1.0 / fs);
        lossP = kd.lossP; dispA = kd.dispA; M = kd.dispM;
        Z = (float) kd.Z; invTwoZ = 1.0f / (2.0f * Z);
        baseG = (float) kd.lossG;
        loss.p = (float) lossP; loss.g = baseG;
        for (int i = 0; i < 4; ++i) ap[i].a = (float) dispA;

        const double D = fs / f;
        const double Dmin = D / std::max (1.0, maxUpRatio);
        const double wmax = std::min (kPi * 0.95, kTwoPi * f * maxUpRatio / fs);
        int F = (int) std::floor (Dmin - filterLag (wmax) - 1.5);
        F = std::max (4, std::min (F, (int) a.buf.size() * 2));

        int nh = (int) std::lround (kd.beta * D * 0.5);
        int nA = std::max (1, std::min (nh, (F - 2) / 2));
        int rest = F - 2 * nA;
        int nB = std::max (1, rest / 2), nC = std::max (1, rest - rest / 2);
        nB = std::min (nB, (int) b.buf.size()); nC = std::min (nC, (int) c.buf.size());

        const bool geometryChanged = nA != La || nB != Lb || nC != Lc;
        La = Ld = nA; Lb = nB; Lc = nC; fixedTotal = La + Lb + Lc + Ld;
        if (geometryChanged || ! keepState)
        {
            a.setLength (La); b.setLength (Lb); c.setLength (Lc); d.setLength (Ld);
            clear();
        }
        Vcur = (float) computeV (1.0); Vstep = 0;
        return geometryChanged;
    }

    double computeV (double ratio) const
    {
        const double fr = freq * ratio;
        const double w = std::min (kPi * 0.95, kTwoPi * fr / fsr);
        const double V = fsr / fr - fixedTotal - filterLag (w);
        return clampd (V, 1.0, (double) v.capacity() - 4.0);
    }

    // faza 1: čitanje izlaza linija
    inline float readOuts()
    {
        aOut = a.read(); cOut = c.read(); dOut = d.read();
        v.write (b.read());
        bArr = v.read (Vcur);
        Vcur += Vstep;
        return aOut + cOut;            // brzina žice u tački udara (dolazni talasi)
    }

    // faza 2: upis (F = sila čekića, bridgeTerm = 2κΣb, dampGain = prigušivač)
    inline void writeIns (float F, float bridgeTerm, float g)
    {
        const float inj = F * invTwoZ;
        const float vs = aOut + cOut + inj;
        ys = ys * 0.9995f + vs * invFsr;          // 1/fs izračunat jednom u setup (ranije dijeljenje u svakom uzorku)

        b.write (aOut + inj);
        d.write (cOut + inj);
        // pasivna sprega preko mosta: c_j = −R(b_j − 2κΣb)  (sabirni mod gubi energiju brže →
        // dvostepeno opadanje tona, kao kod pravog klavira)
        float x = bArr - bridgeTerm;
        for (int i = 0; i < M; ++i) x = ap[i].process (x);
        loss.g = g;
        x = loss.process (x);
        c.write (-x);
        a.write (-dOut);
    }
};

//==============================================================================
// Nelinearni čekić: F = K·(δ^p + α·d(δ^p)/dt), δ = kompresija filca
#ifdef POSHTEN_DEBUG
inline float dbgContact = 0, dbgFmax = 0;
#endif
struct Hammer
{
    static constexpr float kMaxForce = 2.0e4f;   // N; izmjereno: puni udar (vel 1.0) u modelu ≤ 210 N, granica je samo zaštita
    bool  active = false;
    float yh = 0, vh = 0, m = 0.0085f, K = 7e8f, p = 2.5f, alpha = 1e-4f;
    float prevPow[kMaxStrings] {}, Kj[kMaxStrings] {};
    float time = 0, contactTime = 0;
    int   sub = 16;   // faza 6: 4 pod-koraka nisu konvergirala u visokom registru (test konvergencije: 16 je unutar 2–5 % od 64)

    void strike (const KeyData& kd, float velocity, float stiffScale, const float* ys, int n)
    {
        m = (float) kd.hamM; K = (float) (kd.hamK * stiffScale / n); p = (float) kd.hamP; alpha = (float) kd.hamAlpha;
        // filc nikad ne pogađa sve žice unisona jednako (žljebovi u filcu) → prirodnije podrhtavanje
        static const float uneven[kMaxStrings] { 1.0f, 0.78f, 1.18f };
        for (int j = 0; j < n; ++j) Kj[j] = K * (n > 1 ? uneven[j] : 1.0f);
        float ymax = -1e9f;
        for (int j = 0; j < n; ++j) { ymax = std::max (ymax, ys[j]); prevPow[j] = 0; }
        yh = ymax - 1e-7f; vh = velocity; time = 0; contactTime = 0; active = true;
    }

    // jedan korak (sa pod-koracima); vin = dolazna brzina žice, Z, ys su po žici; Fout = prosječna sila
    inline void step (const float* vin, const float* invTwoZ, float* ys, float* Fout, int n, float fs)
    {
        // adaptivni pod-koraci (faza 6): krutost filca raste kao δ^(p−1); kod najviših tipki i punog udara
        // fiksna 4 pod-koraka nisu bila dovoljna i eksplicitna integracija je divergirala (NaN).
        // Broj pod-koraka se bira tako da ω·dt ≤ 0.5 i (k/2Z)·dt ≤ 0.5; normalni udari ostaju na 4.
        int subNow = sub;
        {
            float dmax = 0, kSum = 0, zMax = 0;
            for (int j = 0; j < n; ++j) { dmax = std::max (dmax, yh - ys[j]); kSum += Kj[j]; zMax = std::max (zMax, invTwoZ[j]); }
            if (dmax > 0)
            {
                const float kEff = kSum * p * std::pow (dmax, p - 1.0f);
                const float rate = std::max (std::sqrt (kEff / m), kEff * zMax);
                const float need = rate / (0.5f * fs);
                if (need > (float) subNow) subNow = (int) std::min (64.0f, std::ceil (need));
            }
        }
        const float dt = 1.0f / (fs * (float) subNow);
        float acc[kMaxStrings] { 0, 0, 0 };
        float ysl[kMaxStrings];
        for (int j = 0; j < n; ++j) ysl[j] = ys[j];
        bool contact = false;

        for (int s = 0; s < subNow; ++s)
        {
            float Ftot = 0;
            for (int j = 0; j < n; ++j)
            {
                const float delta = yh - ysl[j];
                float F = 0;
                if (delta > 0)
                {
                    const float pw = std::pow (delta, p);
                    F = Kj[j] * (pw + alpha * (pw - prevPow[j]) / dt);
                    F = F < 0 ? 0 : (F > kMaxForce ? kMaxForce : F);    // zaštita: fizički nemoguća sila
                    prevPow[j] = pw; contact = true;
                }
                else prevPow[j] = 0;
                ysl[j] += (vin[j] + F * invTwoZ[j]) * dt;
                acc[j] += F; Ftot += F;
            }
            vh -= Ftot / m * dt;
            yh += vh * dt;
        }
        for (int j = 0; j < n; ++j) Fout[j] = acc[j] / (float) subNow;

        time += 1.0f / fs;
        if (contact) contactTime = time;
       #ifdef POSHTEN_DEBUG
        if (contact) { dbgContact = contactTime; float ft = 0; for (int j = 0; j < n; ++j) ft += Fout[j]; dbgFmax = std::max (dbgFmax, ft); }
       #endif
        if ((! contact && vh < 0 && time > 0.0005f && time - contactTime > 0.002f) || time > 0.06f)
            active = false;
    }
};

//==============================================================================
struct VoiceBlockControl
{
    const float* pitchSemis = nullptr;   // globalni bend + vibrato po uzorku (polutonovi)
    float sustainLift = 0;               // 0..1 (half-pedaling)
    float kappa = 0.003f;                // sprega mosta
    float harmonics = 512;               // ograničenje harmonika
    float stereoWidth = 0.7f;
    float tuningWobble = 0;              // nestabilnost (centi)
    float mpeBendRange = 48;
    // PIANO ADSR
    float envA = 0, envD = 1, envS = 1, envR = 0;
    float unisonSpread = 0.5f;           // stereo širina žica unutar unisona (gušći zvuk)
};

class PianoVoice
{
public:
    int  key = -1, note = -1, channel = 1;
    bool active = false, keyDown = false, sostenutoHeld = false;
    uint64_t startOrder = 0;
    float env = 0;
    float perNoteBend = 0, pressure = 0, timbre = 1;

    void prepare (double sampleRate, int maxLoopSamples)
    {
        fs = sampleRate;
        // maxLoopSamples = najduža petlja (najniža dozvoljena visina, 20 Hz); fiksne linije trebaju najviše D/2
        for (auto& s : str) s.allocate (maxLoopSamples / 2 + 8, maxLoopSamples + 16);
        active = false;
    }

    void start (const KeyData& kd, int keyIndex, int midiNote, int ch, float hammerVelocity,
                float stiffScale, double maxUpRatio, float glideCents, uint64_t order, float buzzAmt)
    {
        const bool restrike = active && key == keyIndex;
        key = keyIndex; note = midiNote; channel = ch;
        kdCopy = kd;
        nStr = kd.nStrings;
        for (int j = 0; j < nStr; ++j)
        {
            const double f = kd.f0 * std::pow (2.0, kd.cents[j] / 1200.0);
            str[j].setup (kd, f, fs, maxUpRatio, restrike);
        }
        float ys[kMaxStrings]; for (int j = 0; j < nStr; ++j) ys[j] = str[j].ys;
        ham.strike (kd, hammerVelocity, stiffScale, ys, nStr);

        if (! restrike) { damp.reset (0); env = 0; for (auto& f : lp) f.reset(); tilt = 0; perNoteBend = 0; pressure = 0; timbre = 1; bendSm = 0; }
        damp.setTime (fs, 0.012);
        keyDown = true; sostenutoHeld = false; active = true;
        startOrder = order;
        glide = glideCents; glideEnv = 1.0f;
        glideDecay = (float) std::exp (-1.0 / (0.08 * fs));
        if (! restrike) { outHp.reset(); sideHp.reset(); penv.v = 0; }
        penv.noteOn();
        sideHp.setHighpass (fs, std::max (40.0, kd.f0 * 0.8), 0.6);
        lastR = -1;
        outHp.setHighpass (fs, std::max (18.0, kd.f0 * 0.5), 0.6);   // uklanja DC mod petlje
        buzz = buzzAmt; buzzBp.setBandpass (fs, 1800.0 + 900.0 * (keyIndex % 7) / 7.0, 6.0);
        gainKey = kd.gain;
        dampG = (float) std::pow (10.0, -3.0 / (kd.f0 * kd.dampT60));
        hasDamper = kd.hasDamper;
        lastH = -1;
        timeAlive = 0;
    }

    void release() { keyDown = false; }

    // Dodaje izlaz u L/R. Vraća bridge signal (mono) za rezonantnu ploču u bridgeOut.
    void render (float* L, float* R, float* bridgeOut, int n, const VoiceBlockControl& ctl)
    {
        if (! active) return;

        // prigušivač
        const bool undamped = keyDown || sostenutoHeld || ! hasDamper;
        damp.target = undamped ? 0.0f : 1.0f - ctl.sustainLift;

        // PIANO ADSR: A/D/S oblikuju ton dok je tipka (ili pedala) dolje; R produžava rad prigušivača
        penv.set (fs, ctl.envA, ctl.envD, ctl.envS, 1.0f);
        const bool gate = keyDown || sostenutoHeld || ctl.sustainLift > 0.5f;
        if (ctl.envR != lastR)
        {
            lastR = ctl.envR;
            dampG = (float) std::pow (10.0, -3.0 / (kdCopy.f0 * std::max (kdCopy.dampT60, (double) ctl.envR * 1.2)));
        }
        const bool sideOn = nStr >= 2 && ctl.unisonSpread > 0.001f;
        const float sideAmt = ctl.unisonSpread * 0.9f;

        // filter harmonika
        const float H = ctl.harmonics;
        if (H != lastH)
        {
            lastH = H;
            const double fc = kdCopy.f0 * (H + 0.5);
            lpOn = fc < 0.45 * fs;
            if (lpOn) for (auto& f : lp) f.setLowpass (fs, fc, 0.707);
        }
        // MPE timbre (tilt)
        const float tiltC = (float) std::exp (-kTwoPi * (600.0 * std::pow (30.0, (double) timbre)) / fs);

        // panorama
        const float pan = clampf (kdCopy.pan * ctl.stereoWidth, -1, 1);
        const float gL = std::cos ((pan + 1.0f) * 0.25f * (float) kPi), gR = std::sin ((pan + 1.0f) * 0.25f * (float) kPi);

        // sprega skalirana sa frekvencijom → sličan odnos brzog/sporog opadanja po registrima
        const float kap2 = 2.0f * ctl.kappa * clampf ((float) (200.0 / kdCopy.f0), 0.04f, 2.0f);
        const float outScale = gainKey * (float) std::sqrt (kdCopy.Z) * 0.012f;
        const float press = pressure;
        float peak = 0;
        float vin[kMaxStrings], itz[kMaxStrings], ysv[kMaxStrings], F[kMaxStrings] { 0, 0, 0 };
        for (int j = 0; j < nStr; ++j) itz[j] = str[j].invTwoZ;

        constexpr int kSub = 16;
        for (int i0 = 0; i0 < n; i0 += kSub)
        {
            const int m = std::min (kSub, n - i0);
            // pitch na kraju pod-bloka
            const float target = perNoteBend;
            bendSm += (target - bendSm) * 0.25f;
            const float semis = (ctl.pitchSemis ? ctl.pitchSemis[std::min (n - 1, i0 + m - 1)] : 0.0f)
                              + bendSm + (glide * glideEnv + ctl.tuningWobble) * 0.01f;
            // visina ostaje između 20 Hz i 0.42·fs (bez aliasinga i van memorije petlje)
            const double ratio = clampd (std::exp2 ((double) semis / 12.0), 20.0 / kdCopy.f0, 0.42 * fs / kdCopy.f0);
            for (int j = 0; j < nStr; ++j)
            {
                const float Vt = (float) str[j].computeV (ratio);
                str[j].Vstep = (Vt - str[j].Vcur) / (float) m;
            }

            for (int i = i0; i < i0 + m; ++i)
            {
                const float dm = damp.next();
                float bsum = 0;
                for (int j = 0; j < nStr; ++j) { vin[j] = str[j].readOuts(); bsum += str[j].bArr; }

                if (ham.active)
                {
                    for (int j = 0; j < nStr; ++j) ysv[j] = str[j].ys;
                    ham.step (vin, itz, ysv, F, nStr, (float) fs);
                }
                else for (int j = 0; j < nStr; ++j) F[j] = 0;

                const float bridgeTerm = kap2 * bsum;
                for (int j = 0; j < nStr; ++j)
                {
                    float g = str[j].baseG;
                    g += (0.99995f - g) * press * 0.8f;           // MPE pritisak produžava ton
                    g *= 1.0f - dm * (1.0f - dampG);
                    str[j].writeIns (F[j], bridgeTerm, g);
                }

                const float e = gate ? penv.next() : penv.v;
                float y = outHp.process (bsum * outScale) * e;
                float side = 0;
                if (sideOn) side = sideHp.process ((str[0].bArr - str[nStr - 1].bArr) * outScale) * sideAmt * e;
                if (buzz > 0)   // zujanje labavih djelova kod jakih udara
                {
                    // meka nelinearnost (bez oštrih ivica): višak iznad praga kroz tanh koljeno
                    const float th = 0.25f;
                    const float ex = y - th * fastTanh (y / th);
                    y += buzzBp.process (ex) * buzz * 6.0f;
                }
                if (lpOn) y = lp[2].process (lp[1].process (lp[0].process (y)));
                tilt = y + (tilt - y) * tiltC; y = tilt;

                if (lpOn) side = 0;
                L[i] += y * gL + side; R[i] += y * gR - side;
                bridgeOut[i] += y;
                const float ay = std::fabs (y);
                peak = ay > peak ? ay : peak;
            }
            glideEnv *= std::pow (glideDecay, (float) m);
        }

        env = std::max (peak, env * 0.7f);
        timeAlive += (float) n / (float) fs;
        if (! ham.active && timeAlive > 0.05f && env < 2e-5f) active = false;
    }

    float currentFreq() const { return (float) kdCopy.f0; }

private:
    double fs = 48000;
    PianoString str[kMaxStrings];
    Hammer ham;
    KeyData kdCopy;
    int nStr = 3;
    Smoother damp;
    Biquad lp[3]; bool lpOn = false; float lastH = -1;
    Biquad buzzBp, outHp, sideHp; float buzz = 0;
    Adsr penv; float lastR = -1;
    float tilt = 0, bendSm = 0;
    float glide = 0, glideEnv = 0, glideDecay = 0.999f;
    float gainKey = 1, dampG = 0.9f;
    bool hasDamper = true;
    float timeAlive = 0;
};

} // namespace poshten
