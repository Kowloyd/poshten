// POSHTEN — audio primjeri (originalne kompozicije + demonstracije funkcija), samo DSP engine
//   render_examples <izlazni_folder>
#include "ToolInstrument.h"
#include <cstdio>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>

using namespace poshten;

static void writeWav (const std::string& path, const std::vector<float>& L, const std::vector<float>& R, int fs)
{
    FILE* f = std::fopen (path.c_str(), "wb"); if (! f) return;
    const uint32_t n = (uint32_t) L.size(), bytes = n * 4;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 ((uint32_t) fs); w32 ((uint32_t) fs * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t l = (int16_t) std::lround (clampf (L[i], -1, 1) * 32767.0f), r = (int16_t) std::lround (clampf (R[i], -1, 1) * 32767.0f);
        std::fwrite (&l, 2, 1, f); std::fwrite (&r, 2, 1, f);
    }
    std::fclose (f);
}

struct Score
{
    struct Ev { double t; int order; std::function<void (Instrument&)> fn; };
    std::vector<Ev> ev; int k = 0;
    double bpm = 120, swing = 0;   // swing: 0 = ravno, 1 = trioliranje osmina
    double sec (double beat) const
    {
        if (swing > 0)
        {
            const double b = std::floor (beat), fr = beat - b;
            const double s = fr < 0.5 ? fr * (1 + swing / 3.0) : 0.5 * (1 + swing / 3.0) + (fr - 0.5) * (1 - swing / 3.0);
            beat = b + s;
        }
        return beat * 60.0 / bpm;
    }
    void at (double t, std::function<void (Instrument&)> f) { ev.push_back ({ std::max (0.0, t), k++, std::move (f) }); }
    void note (double beat, int n, float vel, double durBeats)
    {
        const double t0 = sec (beat), t1 = sec (beat + durBeats);
        at (t0, [=] (Instrument& e) { e.noteOn (n, vel); });
        at (std::max (t0 + 0.03, t1 - 0.01), [=] (Instrument& e) { e.noteOff (n); });
    }
    void chord (double beat, std::initializer_list<int> ns, float vel, double dur, double roll = 0.012)
    {
        int i = 0; for (int n : ns) { note (beat + roll * i * bpm / 60.0, n, vel * (1.0f - 0.04f * (float) i), dur); ++i; }
    }
    void pedal (double beat, float v) { at (sec (beat), [=] (Instrument& e) { e.setSustain (v); }); }
    void pedalChange (double beat) { pedal (beat - 0.02, 0); pedal (beat + 0.12, 1); }   // "legato" pedalizacija
    void param (double tSec, std::function<void (AllParams&)> f)
    {
        at (tSec, [f] (Instrument& e) { AllParams p = e.getParams(); f (p); e.setParams (p); });
    }
};

static void render (Instrument& e, Score& s, double seconds, int fs, std::vector<float>& L, std::vector<float>& R)
{
    std::sort (s.ev.begin(), s.ev.end(), [] (auto& a, auto& b) { return a.t < b.t || (a.t == b.t && a.order < b.order); });
    const size_t total = (size_t) (seconds * fs), base = L.size();
    L.resize (base + total, 0); R.resize (base + total, 0);
    size_t pos = 0, ei = 0;
    while (pos < total)
    {
        while (ei < s.ev.size() && (size_t) (s.ev[ei].t * fs) <= pos) s.ev[ei++].fn (e);
        size_t next = std::min (total, pos + 256);
        if (ei < s.ev.size()) next = std::min (next, std::max (pos + 1, (size_t) (s.ev[ei].t * fs)));
        e.process (&L[base + pos], &R[base + pos], (int) (next - pos));
        pos = next;
    }
}

// redosljed: age, hard, strings, inharm, tuning, detune, sb, cab, symp, damper, dyn, harmonics, mech, perf, rev, imperfection, revMode
static AllParams P (std::initializer_list<float> v, int mode, uint32_t seed = 51003u)
{
    const float* x = v.begin();
    AllParams p;
    p.age = x[0]; p.hammerHardness = x[1]; p.stringCondition = x[2]; p.inharmonicity = x[3]; p.tuningStability = x[4];
    p.detuning = x[5]; p.soundboard = x[6]; p.cabinet = x[7]; p.sympathetic = x[8]; p.damper = x[9]; p.dynamicRange = x[10];
    p.harmonics = x[11]; p.mechanicalNoise = x[12]; p.performer = x[13]; p.reverbMix = x[14]; p.imperfection = x[15];
    p.reverbMode = mode; p.seed = seed;
    return p;
}

static void normalizeTo (std::vector<float>& L, std::vector<float>& R, float targetPeak)
{
    float pk = 1e-9f; for (size_t i = 0; i < L.size(); ++i) pk = std::max (pk, std::max (std::fabs (L[i]), std::fabs (R[i])));
    const float g = std::min (4.0f, targetPeak / pk);
    for (size_t i = 0; i < L.size(); ++i) { L[i] *= g; R[i] *= g; }
}

//==============================================================================
// 01 — balada (D-dur, original)
static double ballad (Score& s)
{
    s.bpm = 72;
    const int bass[8] { 38, 35, 31, 33, 38, 42, 43, 45 };          // D Bm G A D F#m G A
    const int chords[8][3] { { 54, 57, 62 }, { 54, 59, 62 }, { 55, 59, 62 }, { 55, 57, 61 }, { 54, 57, 62 }, { 54, 57, 61 }, { 55, 59, 62 }, { 55, 57, 61 } };
    const double mel[][3] {   // beat, nota, trajanje
        { 0, 74, 1.5 }, { 1.5, 76, .5 }, { 2, 78, 1 }, { 3, 76, 1 },
        { 4, 74, 2 }, { 6, 71, 1 }, { 7, 73, 1 },
        { 8, 74, 1.5 }, { 9.5, 71, .5 }, { 10, 67, 2 }, { 12, 69, 1 }, { 13, 71, .5 }, { 13.5, 73, .5 }, { 14, 76, 2 },
        { 16, 78, 1.5 }, { 17.5, 79, .5 }, { 18, 81, 1 }, { 19, 78, 1 }, { 20, 76, 2 }, { 22, 73, 1 }, { 23, 76, 1 },
        { 24, 74, 1 }, { 25, 71, 1 }, { 26, 79, 1.5 }, { 27.5, 78, .5 }, { 28, 76, 2 }, { 30, 73, 2 } };
    for (int b = 0; b < 8; ++b)
    {
        const double t = b * 4;
        s.pedalChange (t);
        s.note (t, bass[b], 0.5f, 3.9);
        s.note (t + 1, bass[b] + 12, 0.32f, 2.9);
        s.chord (t + 1.0, { chords[b][0], chords[b][1], chords[b][2] }, 0.3f, 2.8, 0.03);
    }
    for (auto& m : mel) s.note (m[0], (int) m[1], 0.5f + 0.08f * (float) std::sin (m[0] * 0.7), m[2] * 0.95);
    // završni akord
    s.pedalChange (32);
    s.note (32, 26, 0.5f, 8); s.note (32, 38, 0.45f, 8);
    s.chord (32.3, { 57, 62, 66, 69, 74 }, 0.42f, 8, 0.06);
    s.pedal (40, 0);
    return s.sec (40) + 1.5;
}

// 02 — valcer (a-mol, original)
static double waltz (Score& s)
{
    s.bpm = 168;
    const int bass[8] { 45, 40, 50, 45, 52, 45, 50, 52 };
    const int ch[8][3] { { 57, 60, 64 }, { 57, 60, 64 }, { 57, 62, 65 }, { 57, 60, 64 }, { 56, 59, 62 }, { 57, 60, 64 }, { 57, 62, 65 }, { 56, 59, 64 } };
    const double mel[][3] {
        { 0, 76, 2 }, { 2, 74, 1 }, { 3, 72, 2 }, { 5, 71, 1 }, { 6, 69, 3 }, { 9, 72, 1.5 }, { 10.5, 71, .5 }, { 11, 69, 1 },
        { 12, 68, 2 }, { 14, 71, 1 }, { 15, 76, 3 }, { 18, 77, 1 }, { 19, 76, 1 }, { 20, 74, 1 }, { 21, 72, 1 }, { 22, 71, 1 }, { 23, 68, 1 } };
    for (int rep = 0; rep < 2; ++rep)
    {
        const double o = rep * 24;
        for (int b = 0; b < 8; ++b)
        {
            const double t = o + b * 3;
            s.note (t, bass[b], 0.55f, 0.9);
            s.chord (t + 1, { ch[b][0], ch[b][1], ch[b][2] }, 0.32f, 0.5, 0.004);
            s.chord (t + 2, { ch[b][0], ch[b][1], ch[b][2] }, 0.28f, 0.5, 0.004);
        }
        for (auto& m : mel) s.note (o + m[0], (int) m[1] + (rep ? 12 : 0), rep ? 0.5f : 0.58f, m[2] * 0.9);
    }
    s.pedal (48, 1); s.note (48, 33, 0.55f, 5); s.chord (48.2, { 57, 60, 64, 69 }, 0.45f, 5, 0.03);
    s.pedal (53, 0);
    return s.sec (53) + 1.2;
}

// 03 — boogie / honky tonk (C, original)
static double boogie (Score& s)
{
    s.bpm = 138; s.swing = 1.0;
    const int roots[12] { 36, 36, 36, 36, 41, 41, 36, 36, 43, 41, 36, 43 };
    const int pat[8] { 0, 4, 7, 9, 10, 9, 7, 4 };
    for (int rep = 0; rep < 2; ++rep)
        for (int b = 0; b < 12; ++b)
        {
            const double t = (rep * 12 + b) * 4;
            for (int i = 0; i < 8; ++i) s.note (t + i * 0.5, roots[b] + pat[i], i % 2 ? 0.45f : 0.6f, 0.45);
            const int r = roots[b] + 24;
            if (rep == 0)
            {
                s.chord (t + 0.5, { r + 4, r + 7, r + 10 }, 0.55f, 0.35, 0.002);
                s.chord (t + 2.5, { r + 4, r + 7, r + 10 }, 0.5f, 0.35, 0.002);
                if (b % 2 == 1) { s.note (t + 3.5, r + 15, 0.55f, 0.2); s.note (t + 3.62, r + 16, 0.6f, 0.3); }
            }
            else
            {
                const int lick[6] { 15, 16, 19, 24, 22, 19 };
                for (int i = 0; i < 6; ++i) s.note (t + i * 0.5, r + 12 + lick[(i + b) % 6] - 12, 0.62f, 0.4);
                s.chord (t + 3, { r + 4, r + 10, r + 16 }, 0.6f, 0.8, 0.002);
            }
        }
    s.note (96, 36, 0.7f, 3); s.note (96, 24, 0.7f, 3);
    s.chord (96, { 64, 70, 72, 76 }, 0.65f, 3, 0.002);
    s.note (95.5, 75, 0.6f, 0.4);
    return s.sec (99) + 1.5;
}

// 04 — uspavanka (F-dur, original): mekani filc, izvođač blizu
static double lullaby (Score& s)
{
    s.bpm = 58;
    const int prog[4][4] { { 41, 48, 53, 57 }, { 38, 45, 50, 53 }, { 46, 53, 58, 62 }, { 36, 43, 48, 52 } };
    for (int rep = 0; rep < 2; ++rep)
        for (int b = 0; b < 4; ++b)
        {
            const double t = (rep * 4 + b) * 4;
            s.pedalChange (t);
            for (int i = 0; i < 8; ++i) s.note (t + i * 0.5, prog[b][i % 4] + (i >= 4 ? 12 : 0), 0.26f + 0.04f * (i == 0), 0.9);
        }
    const double mel[][3] { { 0, 72, 2 }, { 2, 69, 2 }, { 4, 74, 3 }, { 7, 72, 1 }, { 8, 70, 2 }, { 10, 74, 2 }, { 12, 72, 4 },
                            { 16, 77, 2 }, { 18, 76, 1 }, { 19, 74, 1 }, { 20, 74, 2 }, { 22, 72, 2 }, { 24, 70, 1.5 }, { 25.5, 69, .5 }, { 26, 70, 2 }, { 28, 69, 4 } };
    for (auto& m : mel) s.note (m[0], (int) m[1], 0.34f, m[2] * 0.95);
    s.pedalChange (32); s.note (32, 29, 0.3f, 6); s.chord (32.5, { 53, 57, 60, 65, 69 }, 0.25f, 6, 0.12);
    s.pedal (39, 0);
    return s.sec (39) + 3.0;
}

// 05 — raspadnuti pijanino (e-mol, spori akordi)
static double damaged (Score& s)
{
    s.bpm = 50;
    const int ch[5][5] { { 28, 40, 55, 59, 64 }, { 24, 36, 52, 55, 60 }, { 33, 45, 52, 57, 60 }, { 35, 47, 54, 59, 63 }, { 28, 40, 52, 59, 67 } };
    for (int b = 0; b < 5; ++b)
    {
        const double t = b * 4;
        s.pedalChange (t);
        s.chord (t, { ch[b][0], ch[b][1], ch[b][2], ch[b][3], ch[b][4] }, 0.55f, 3.8, 0.05);
        s.note (t + 2, ch[b][4] + 12, 0.45f, 1.5); s.note (t + 3, ch[b][3] + 12, 0.4f, 1);
    }
    s.note (21, 88, 0.5f, 1); s.note (21.5, 91, 0.45f, 1); s.note (22, 95, 0.4f, 2);
    s.pedal (24, 0);
    return s.sec (24) + 1.0;
}

//==============================================================================
int main (int argc, char** argv)
{
    const int fs = 48000;
    const std::string dir = argc > 1 ? argv[1] : ".";
    struct Job { const char* file; std::function<double (Score&, Instrument&)> make; AllParams p; };
    std::vector<Job> jobs;

    jobs.push_back ({ "01 Concert Upright - balada", [] (Score& s, Instrument&) { return ballad (s); },
                      P ({ .05f,.58f,.95f,.50f,.97f,.15f, .65f,.40f,.55f,.80f,.75f,512, .15f,.00f,.24f,.10f }, 1) });
    jobs.push_back ({ "02 Old Kafana - valcer", [] (Score& s, Instrument&) { return waltz (s); },
                      P ({ .72f,.70f,.45f,.60f,.62f,.65f, .55f,.70f,.45f,.55f,.60f,512, .55f,.40f,.16f,.60f }, 0, 777u) });
    jobs.push_back ({ "03 Honky Tonk Saloon - boogie", [] (Score& s, Instrument&) { return boogie (s); },
                      P ({ .60f,.80f,.55f,.60f,.55f,.95f, .55f,.65f,.40f,.60f,.60f,512, .45f,.20f,.14f,.55f }, 0, 1913u) });
    jobs.push_back ({ "04 Felt Lullaby - uspavanka", [] (Score& s, Instrument&) { return lullaby (s); },
                      P ({ .20f,.05f,.85f,.48f,.92f,.25f, .65f,.55f,.65f,.85f,.85f,512, .55f,.45f,.22f,.20f }, 1) });
    jobs.push_back ({ "05 Damaged Warehouse - raspadnuti pijanino", [] (Score& s, Instrument&) { return damaged (s); },
                      P ({ .95f,.60f,.22f,.70f,.30f,.85f, .45f,.80f,.40f,.35f,.55f,512, .80f,.40f,.30f,.90f }, 1, 4242u) });

    // 06 — dinamika: ista nota od pp do ff u tri registra
    jobs.push_back ({ "06 Dinamika pp do ff - tri registra", [] (Score& s, Instrument&)
    {
        s.bpm = 60; double t = 0;
        for (int n : { 36, 60, 84 })
        {
            for (int i = 0; i < 7; ++i) { s.note (t, n, 0.1f + 0.15f * i, 0.85); t += 1; }
            t += 0.6;
        }
        s.chord (t, { 36, 48, 55, 64, 72 }, 1.0f, 3, 0.002);
        return s.sec (t + 3) + 1.0;
    }, [] { auto p = P ({ .10f,.55f,.90f,.50f,.95f,.20f, .60f,.45f,.40f,.80f,.80f,512, .25f,.00f,.12f,.15f }, 0); p.masterGainDb = -8; return p; }() });

    // 07 — cijela klavijatura: arpeggio A0 → C8 i nazad
    jobs.push_back ({ "07 Cijela klavijatura A0 do C8", [] (Score& s, Instrument&)
    {
        s.bpm = 200; std::vector<int> up;
        for (int n = 21; n <= 108; ++n) { const int pc = n % 12; if (pc == 0 || pc == 4 || pc == 7 || pc == 9) up.push_back (n); }
        double t = 0;
        for (int n : up) { s.note (t, n, 0.55f, 0.9); t += 0.5; }
        for (int i = (int) up.size() - 2; i >= 0; --i) { s.note (t, up[(size_t) i], 0.5f, 0.9); t += 0.5; }
        s.pedal (t, 1); s.chord (t, { 21, 33, 45, 57, 69, 81, 93, 105 }, 0.6f, 6, 0.004); s.pedal (t + 12, 0);
        return s.sec (t + 12) + 1.0;
    }, P ({ .10f,.55f,.90f,.50f,.95f,.20f, .60f,.45f,.50f,.80f,.75f,512, .20f,.00f,.15f,.15f }, 1) });

    // 08 — simpatetička rezonancija: nijemo pritisnute tipke + kratki udar basa; zatim sustain
    jobs.push_back ({ "08 Simpateticka rezonancija i sustain", [] (Score& s, Instrument&)
    {
        s.bpm = 60;
        // a) bez pedale, bez nijemih tipki
        s.note (0, 36, 0.9f, 0.25);
        // b) nijemo pritisnut C-dur akord (C4–G5), pa kratki udar C2: slobodne žice zvone
        for (int n : { 60, 64, 67, 72, 76, 79 }) s.note (3, n, 0.0005f, 4.5);
        s.note (3.5, 36, 0.9f, 0.25);
        // c) isti udar sa pritisnutom sustain pedalom: zvoni cijela harfa žica
        s.pedal (8.4, 1); s.note (8.5, 36, 0.9f, 0.25); s.pedal (14, 0);
        // d) akord bez i sa pedalom
        s.chord (15, { 48, 55, 64, 72 }, 0.6f, 0.3); s.pedal (17.9, 1); s.chord (18, { 48, 55, 64, 72 }, 0.6f, 0.3); s.pedal (23, 0);
        return s.sec (24);
    }, [] { auto p = P ({ .10f,.55f,.90f,.50f,.95f,.20f, .65f,.45f,.90f,.80f,.75f,512, .30f,.00f,.05f,.10f }, 0); p.masterGainDb = -8; return p; }() });

    // 09 — Harmonics: ista fraza sa 512, 24, 6, 3 i 1 harmonikom
    jobs.push_back ({ "09 Harmonics 512 - 24 - 6 - 3 - 1", [] (Score& s, Instrument&)
    {
        s.bpm = 100;
        const float hs[5] { 512, 24, 6, 3, 1 };
        const int ph[8] { 60, 64, 67, 72, 76, 72, 67, 64 };
        for (int r = 0; r < 5; ++r)
        {
            const double t = r * 6;
            const float h = hs[r];
            s.param (s.sec (t) - 0.01, [h] (AllParams& p) { p.harmonics = h; });
            for (int i = 0; i < 8; ++i) s.note (t + i * 0.5, ph[i], 0.55f, 0.6);
            s.chord (t + 4, { 48, 60, 64, 67 }, 0.5f, 1.8);
        }
        return s.sec (30) + 1.0;
    }, P ({ .05f,.55f,.95f,.50f,.97f,.15f, .60f,.40f,.40f,.80f,.70f,512, .10f,.00f,.18f,.10f }, 1) });

    // 10 — Age: ista fraza na 0%, 33%, 66% i 100%
    jobs.push_back ({ "10 Age 0 - 33 - 66 - 100 posto", [] (Score& s, Instrument&)
    {
        s.bpm = 96;
        const float ages[4] { 0.0f, 0.33f, 0.66f, 1.0f };
        for (int r = 0; r < 4; ++r)
        {
            const double t = r * 8;
            const float a = ages[r];
            s.param (s.sec (t) - 0.05, [a] (AllParams& p)
            {
                p.age = a; p.stringCondition = 1.0f - 0.75f * a; p.tuningStability = 1.0f - 0.65f * a;
                p.detuning = 0.12f + 0.7f * a; p.imperfection = 0.05f + 0.9f * a; p.mechanicalNoise = 0.1f + 0.7f * a; p.damper = 0.85f - 0.45f * a;
            });
            s.pedalChange (t);
            s.note (t, 45, 0.55f, 3.8); s.chord (t + 1, { 57, 60, 64 }, 0.38f, 2.8);
            const int mel[6] { 76, 74, 72, 71, 72, 69 };
            for (int i = 0; i < 6; ++i) s.note (t + i * 0.66, mel[i], 0.55f, 0.6);
            s.pedalChange (t + 4); s.note (t + 4, 40, 0.55f, 3.5); s.chord (t + 5, { 56, 59, 64 }, 0.38f, 2.5);
            s.note (t + 4, 71, 0.55f, 1); s.note (t + 5, 68, 0.5f, 1); s.note (t + 6, 64, 0.5f, 1.5);
            s.pedal (t + 7.8, 0);
        }
        return s.sec (32) + 1.5;
    }, P ({ 0,.55f,.95f,.50f,.97f,.15f, .62f,.55f,.50f,.80f,.72f,512, .20f,.00f,.14f,.10f }, 0) });

    // 11 — reverb modovi: ROOM, HALL, CATHEDRAL
    jobs.push_back ({ "11 Reverb ROOM - HALL - CATHEDRAL", [] (Score& s, Instrument&)
    {
        s.bpm = 90;
        for (int m = 0; m < 3; ++m)
        {
            const double t = m * 9;
            s.param (s.sec (t) - 0.05, [m] (AllParams& p) { p.reverbMode = m; p.reverbMix = 0.35f; });
            s.chord (t, { 43, 55, 62, 67, 71 }, 0.6f, 1.2, 0.01);
            s.note (t + 2, 79, 0.6f, 0.4); s.note (t + 2.5, 83, 0.6f, 0.4); s.note (t + 3, 86, 0.65f, 0.5);
            s.chord (t + 4, { 48, 60, 64, 67, 76 }, 0.65f, 0.4, 0.004);
        }
        return s.sec (27) + 1.5;
    }, P ({ .10f,.55f,.90f,.50f,.95f,.20f, .60f,.45f,.50f,.80f,.75f,512, .15f,.00f,.35f,.15f }, 0) });

    // 12 — izvođač i mehanika: rijetko sviranje, tišine u kojima se čuje pijanista
    jobs.push_back ({ "12 Performer i mehanika", [] (Score& s, Instrument&)
    {
        s.bpm = 60;
        s.note (2, 64, 0.35f, 1.5); s.note (3.5, 67, 0.3f, 1);
        s.note (5, 33, 0.45f, 2); s.note (5.3, 91, 0.4f, 0.8);          // veliki skok ruke
        s.pedal (8, 1); s.chord (8.1, { 45, 52, 57, 60, 64 }, 0.35f, 2.5, 0.05); s.pedal (12, 0);
        s.note (15, 72, 0.3f, 0.3); s.note (15.4, 71, 0.28f, 0.3); s.note (15.8, 69, 0.3f, 1.2);
        s.pedal (18, 1); s.pedal (19, 0);
        s.note (21, 40, 0.55f, 0.3); s.note (21.3, 95, 0.45f, 0.4);
        return 26.0;
    }, P ({ .40f,.45f,.75f,.52f,.85f,.30f, .60f,.65f,.50f,.70f,.75f,512, .95f,1.0f,.06f,.40f }, 0, 909u) });

    // 13 — klavir + String Machine (oscilatori ispod klavira)
    jobs.push_back ({ "13 Piano + String Machine", [] (Score& s, Instrument&) { return ballad (s); }, []
    {
        auto p = P ({ .25f,.45f,.85f,.52f,.90f,.25f, .62f,.50f,.55f,.75f,.72f,512, .25f,.05f,.26f,.25f }, 1);
        auto& sp = p.synth;
        sp.wave[0] = (int) OscWave::Strings; sp.shape[0] = 1.0f; sp.fine[0] = -3; sp.level[0] = 0.5f; sp.drift[0] = 0.5f; sp.pan[0] = -0.3f;
        sp.wave[1] = (int) OscWave::Strings; sp.octave[1] = -1; sp.shape[1] = 0.6f; sp.level[1] = 0.32f; sp.pan[1] = 0.3f;
        sp.cutoff[0] = sp.cutoff[1] = 3500; sp.resonance[0] = sp.resonance[1] = 0.1f; sp.filterEnv[0] = sp.filterEnv[1] = 0.15f; sp.ampA = 0.6f; sp.ampD = 1.5f; sp.ampS = 0.85f; sp.ampR = 1.8f; p.pianoLevel = 0.85f; p.pianoR = 0.8f;
        return p;
    }() });

    // 14 — klavir + FM zvona (uspavanka)
    jobs.push_back ({ "14 Piano + FM Bells", [] (Score& s, Instrument&) { return lullaby (s); }, []
    {
        auto p = P ({ .10f,.40f,.92f,.52f,.95f,.15f, .62f,.45f,.65f,.82f,.85f,512, .30f,.15f,.30f,.15f }, 1);
        auto& sp = p.synth;
        sp.wave[0] = (int) OscWave::FMBell; sp.octave[0] = 1; sp.shape[0] = 0.4f; sp.level[0] = 0.55f; sp.drift[0] = 0.1f;
        sp.wave[1] = (int) OscWave::Sine; sp.octave[1] = 2; sp.fine[1] = 4; sp.level[1] = 0.25f; sp.pan[1] = 0.3f;
        sp.cutoff[0] = sp.cutoff[1] = 9000; sp.resonance[0] = sp.resonance[1] = 0.1f; sp.filterEnv[0] = sp.filterEnv[1] = 0.1f; sp.ampA = 0.002f; sp.ampD = 2.5f; sp.ampS = 0.0f; sp.ampR = 1.8f; p.pianoLevel = 0.9f; p.pianoR = 0.6f;
        return p;
    }() });

    // 15 — PIANO ADSR: prirodno, zatim spori attack (swell), kratki decay/sustain, dugi release
    jobs.push_back ({ "15 Piano ADSR - prirodno swell kratko dugi release", [] (Score& s, Instrument&)
    {
        s.bpm = 60;
        struct A { float a, d, sus, r; } env[4] { { 0, 1, 1, 0 }, { 1.2f, 1, 1, 0.5f }, { 0, 0.25f, 0.15f, 0 }, { 0.05f, 1, 1, 3.0f } };
        for (int i = 0; i < 4; ++i)
        {
            const double t = i * 6.0;
            const A e = env[i];
            s.param (t - 0.05, [e] (AllParams& p) { p.pianoA = e.a; p.pianoD = e.d; p.pianoS = e.sus; p.pianoR = e.r; });
            s.chord (t, { 45, 57, 60, 64, 69 }, 0.55f, 2.5, 0.01);
            s.note (t + 3, 76, 0.55f, 0.8); s.note (t + 3.5, 74, 0.5f, 0.8); s.note (t + 4, 72, 0.5f, 1.2);
        }
        return 25.0;
    }, P ({ .10f,.55f,.90f,.50f,.95f,.20f, .65f,.45f,.50f,.80f,.75f,512, .15f,.00f,.20f,.15f }, 1) });

    // 16 — svih 12 izvora oscilatora (bez klavira), kroz vintage ladder filter
    jobs.push_back ({ "16 Oscilatori - svih 12 izvora", [] (Score& s, Instrument&)
    {
        s.bpm = 120;
        for (int w = 0; w < (int) OscWave::Count; ++w)
        {
            const double b = w * 4.0;
            s.param (s.sec (b) - 0.02, [w] (AllParams& p) { p.synth.wave[0] = w; });
            s.chord (b, { 48, 55, 64 }, 0.75f, 1.6, 0.0);
            s.note (b + 2, 72, 0.8f, 0.4); s.note (b + 2.5, 76, 0.8f, 0.4); s.note (b + 3, 79, 0.8f, 0.8);
        }
        return s.sec (48) + 1.5;
    }, []
    {
        auto p = P ({ .10f,.55f,.90f,.50f,.95f,.20f, .60f,.45f,.40f,.80f,.75f,512, .00f,.00f,.18f,.10f }, 1);
        p.pianoLevel = 0; p.synth.level[0] = 0.8f; p.synth.level[1] = 0; p.synth.shape[0] = 0.5f; p.synth.drift[0] = 0.3f; p.synth.pan[0] = 0;
        p.synth.cutoff[0] = p.synth.cutoff[1] = 3000; p.synth.resonance[0] = p.synth.resonance[1] = 0.3f; p.synth.filterEnv[0] = p.synth.filterEnv[1] = 0.35f; p.synth.ampA = 0.01f; p.synth.ampD = 0.5f; p.synth.ampS = 0.7f; p.synth.ampR = 0.4f; return p;
    }() });

    for (auto& j : jobs)
    {
        Instrument eng; eng.setParams (j.p); eng.prepare (fs);
        Score s; std::vector<float> L, R;
        const double dur = j.make (s, eng);
        render (eng, s, dur, fs, L, R);
        normalizeTo (L, R, 0.89f);
        const std::string path = dir + "/" + j.file + ".wav";
        writeWav (path, L, R, fs);
        std::printf ("%-48s %5.1f s\n", j.file, dur);
    }
    return 0;
}
