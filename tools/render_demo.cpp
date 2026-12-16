// POSHTEN — offline render / test alat (bez JUCE-a)
//   render_demo demo  out.wav            → muzički demo (tri karaktera, pedala, bend, mod)
//   render_demo note  out.wav note vel   → jedna nota (za analizu)
//   render_demo sweep out.wav            → svih 88 tipki, mf (za izjednačavanje glasnoće)
#include "ToolInstrument.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <chrono>
#include <algorithm>

using namespace poshten;

static void writeWav (const char* path, const std::vector<float>& L, const std::vector<float>& R, int fs)
{
    FILE* f = std::fopen (path, "wb"); if (! f) return;
    const uint32_t n = (uint32_t) L.size(), dataBytes = n * 2 * 2;
    auto w32 = [&] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto w16 = [&] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); w32 (36 + dataBytes); std::fwrite ("WAVEfmt ", 1, 8, f);
    w32 (16); w16 (1); w16 (2); w32 ((uint32_t) fs); w32 ((uint32_t) fs * 4); w16 (4); w16 (16);
    std::fwrite ("data", 1, 4, f); w32 (dataBytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t l = (int16_t) std::lround (clampf (L[i], -1, 1) * 32767.0f);
        int16_t r = (int16_t) std::lround (clampf (R[i], -1, 1) * 32767.0f);
        std::fwrite (&l, 2, 1, f); std::fwrite (&r, 2, 1, f);
    }
    std::fclose (f);
}

struct Ev { double t; std::function<void (Instrument&)> fn; };

static double renderEvents (Instrument& e, std::vector<Ev> evs, double seconds, int fs, std::vector<float>& L, std::vector<float>& R)
{
    std::sort (evs.begin(), evs.end(), [] (const Ev& a, const Ev& b) { return a.t < b.t; });
    const size_t total = (size_t) (seconds * fs);
    const size_t start = L.size();
    L.resize (start + total, 0); R.resize (start + total, 0);
    size_t pos = 0, ei = 0;
    const int block = 256;
    auto t0 = std::chrono::steady_clock::now();
    while (pos < total)
    {
        while (ei < evs.size() && (size_t) (evs[ei].t * fs) <= pos) { evs[ei].fn (e); ++ei; }
        size_t next = std::min (total, pos + (size_t) block);
        if (ei < evs.size()) next = std::min (next, std::max (pos + 1, (size_t) (evs[ei].t * fs)));
        e.process (&L[start + pos], &R[start + pos], (int) (next - pos));
        pos = next;
    }
    auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double> (t1 - t0).count();
}

static AllParams character (int c)
{
    AllParams p;
    if (c == 0) { p.age = 0.05f; p.hammerHardness = 0.6f; p.stringCondition = 0.95f; p.tuningStability = 0.97f; p.detuning = 0.18f; p.mechanicalNoise = 0.15f; p.imperfection = 0.1f; p.reverbMode = 1; p.reverbMix = 0.22f; }
    if (c == 1) { p.age = 0.55f; p.hammerHardness = 0.42f; p.stringCondition = 0.6f; p.tuningStability = 0.75f; p.detuning = 0.45f; p.mechanicalNoise = 0.45f; p.imperfection = 0.45f; p.performer = 0.5f; p.reverbMode = 0; p.reverbMix = 0.2f; p.cabinet = 0.65f; }
    if (c == 2) { p.age = 0.95f; p.hammerHardness = 0.55f; p.stringCondition = 0.25f; p.tuningStability = 0.35f; p.detuning = 0.8f; p.mechanicalNoise = 0.8f; p.imperfection = 0.9f; p.performer = 0.6f; p.reverbMode = 0; p.reverbMix = 0.15f; p.cabinet = 0.8f; p.inharmonicity = 0.7f; }
    return p;
}

static void phrase (std::vector<Ev>& ev, double t0)
{
    // kratka fraza: akordi lijeve ruke + melodija, sa pedalom
    const int chords[4][3] { { 48, 55, 64 }, { 45, 52, 60 }, { 41, 48, 57 }, { 43, 50, 59 } };
    const int mel[16] { 72, 71, 72, 76, 74, 72, 71, 69, 69, 71, 72, 74, 76, 74, 79, 76 };
    for (int c = 0; c < 4; ++c)
    {
        const double t = t0 + c * 1.6;
        ev.push_back ({ t - 0.02, [] (Instrument& e) { e.setSustain (0); } });
        ev.push_back ({ t + 0.05, [] (Instrument& e) { e.setSustain (1); } });
        for (int j = 0; j < 3; ++j)
        {
            const int n = chords[c][j];
            ev.push_back ({ t + j * 0.015, [n] (Instrument& e) { e.noteOn (n, 0.45f); } });
            ev.push_back ({ t + 1.5, [n] (Instrument& e) { e.noteOff (n); } });
        }
        const int bass = chords[c][0] - 12;
        ev.push_back ({ t, [bass] (Instrument& e) { e.noteOn (bass, 0.55f); } });
        ev.push_back ({ t + 1.5, [bass] (Instrument& e) { e.noteOff (bass); } });
        for (int m = 0; m < 4; ++m)
        {
            const int n = mel[c * 4 + m];
            const double tm = t + m * 0.4;
            const float vel = 0.55f + 0.25f * (m == 0) + 0.05f * (float) ((c * 7 + m * 3) % 5) / 5.0f;
            ev.push_back ({ tm, [n, vel] (Instrument& e) { e.noteOn (n, vel); } });
            ev.push_back ({ tm + 0.38, [n] (Instrument& e) { e.noteOff (n); } });
        }
    }
    ev.push_back ({ t0 + 6.5, [] (Instrument& e) { e.setSustain (0); } });
}

int main (int argc, char** argv)
{
    const int fs = 48000;
    const std::string mode = argc > 1 ? argv[1] : "demo";
    const char* out = argc > 2 ? argv[2] : "poshten_demo.wav";
    std::vector<float> L, R;
    Instrument eng;

    if (mode == "note")
    {
        const int note = argc > 3 ? std::atoi (argv[3]) : 60;
        const float vel = argc > 4 ? (float) std::atof (argv[4]) : 0.6f;
        const double dur = argc > 5 ? std::atof (argv[5]) : 4.0;
        AllParams p; p.reverbMix = 0; p.mechanicalNoise = 0; p.performer = 0; p.cabinet = 0; p.soundboard = argc > 6 ? (float) std::atof (argv[6]) : 0.6f;
        p.sympathetic = 0;
        eng.setParams (p); eng.prepare (fs);
        std::vector<Ev> ev { { 0.01, [=] (Instrument& e) { e.noteOn (note, vel); } } };
        renderEvents (eng, ev, dur, fs, L, R);
    }
    else if (mode == "sweep")
    {
        AllParams p; p.reverbMix = 0; p.mechanicalNoise = 0; p.performer = 0; p.sympathetic = 0; p.masterGainDb = (float) (argc > 3 ? std::atof (argv[3]) : 0.0); if (argc > 4) p.soundboard = (float) std::atof (argv[4]); if (argc > 5) p.cabinet = (float) std::atof (argv[5]);
        eng.setParams (p); eng.prepare (fs);
        std::vector<Ev> ev;
        for (int k = 0; k < 88; ++k)
        {
            const int n = 21 + k; const double t = k * 1.0 + 0.01;
            ev.push_back ({ t, [n] (Instrument& e) { e.noteOn (n, 0.6f); } });
            ev.push_back ({ t + 0.9, [n] (Instrument& e) { e.noteOff (n); } });
        }
        renderEvents (eng, ev, 88.5, fs, L, R);
    }
    else if (mode == "bend")
    {
        AllParams p; p.pitchBendRange = 24; p.reverbMix = 0.15f;
        eng.setParams (p); eng.prepare (fs);
        std::vector<Ev> ev { { 0.01, [] (Instrument& e) { e.setSustain (1); e.noteOn (60, 0.7f); e.noteOn (64, 0.6f); e.noteOn (67, 0.6f); } } };
        for (int i = 0; i < 200; ++i) { const double t = 0.8 + i * 0.01; const float b = (float) std::sin (i / 200.0 * kTwoPi); ev.push_back ({ t, [b] (Instrument& e) { e.setPitchBend (b); } }); }
        ev.push_back ({ 2.85, [] (Instrument& e) { e.setPitchBend (0); } });
        ev.push_back ({ 3.0, [] (Instrument& e) { e.setModWheel (1); } });
        renderEvents (eng, ev, 6.0, fs, L, R);
    }
    else // demo
    {
        double cpu = 0, audio = 0;
        const char* names[3] { "NEW / CONCERT", "VINTAGE / AGED", "DAMAGED / UNSTABLE" };
        for (int c = 0; c < 3; ++c)
        {
            AllParams p = character (c);
            eng.setParams (p); eng.prepare (fs);
            std::vector<Ev> ev;
            phrase (ev, 0.3);
            // dinamički raspon: ista nota pp → ff
            for (int i = 0; i < 5; ++i) { const float v = 0.15f + 0.2f * i; const double t = 7.3 + i * 0.45; ev.push_back ({ t, [v] (Instrument& e) { e.noteOn (67, v); } }); ev.push_back ({ t + 0.4, [] (Instrument& e) { e.noteOff (67); } }); }
            // bas sa pedalom (simpatetička rezonancija)
            ev.push_back ({ 9.8, [] (Instrument& e) { e.setSustain (1); e.noteOn (28, 0.75f); e.noteOn (40, 0.6f); } });
            ev.push_back ({ 10.4, [] (Instrument& e) { e.noteOff (28); e.noteOff (40); } });
            ev.push_back ({ 12.6, [] (Instrument& e) { e.setSustain (0); } });
            std::printf ("Render: %s\n", names[c]);
            cpu += renderEvents (eng, ev, 13.5, fs, L, R);
            audio += 13.5;
        }
        std::printf ("CPU: %.2f s za %.1f s zvuka (%.1f%% realnog vremena, 1 jezgro)\n", cpu, audio, 100.0 * cpu / audio);
    }

    float peak = 0; for (size_t i = 0; i < L.size(); ++i) peak = std::max (peak, std::max (std::fabs (L[i]), std::fabs (R[i])));
    std::printf ("peak = %.3f (%.1f dBFS), %zu uzoraka\n", peak, 20 * std::log10 (peak + 1e-9), L.size());
    writeWav (out, L, R, fs);
    return 0;
}
