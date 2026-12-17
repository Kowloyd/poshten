// POSHTEN — testovi faze 2: nezavisnost engine-a, ON/OFF bez klika, router nota, nivoi, master, limiter, CPU, RAM
#include "../../Source/dsp/PoshtenSynth.h"
#include <chrono>
#include <ctime>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

using namespace poshten;
static int fails = 0;
static void check (bool ok, const char* what, double val = 0)
{
    std::printf ("[%s] %-62s %s\n", ok ? " OK " : "FAIL", what, val != 0 ? std::to_string (val).c_str() : "");
    if (! ok) ++fails;
}
static long rssKB() { std::ifstream f ("/proc/self/status"); std::string l; while (std::getline (f, l)) if (l.rfind ("VmRSS:", 0) == 0) return std::stol (l.substr (6)); return 0; }

struct Rig
{
    PoshtenSynth s; GlobalParams g; PhysicalParams p; VoltageParams v;
    Rig (bool phyOn, bool vltOn, double fs = 48000)
    {
        p.routing.on = phyOn; v.routing.on = vltOn; p.routing.level = v.routing.level = 0.8f;
        p.performer = 0;
        apply(); s.prepare (fs); apply();
    }
    void apply() { s.setGlobal (g); s.setPhysical (p); s.setVoltage (v); }
    std::vector<float> L, R;
    void run (int n) { const size_t b = L.size(); L.resize (b + (size_t) n); R.resize (b + (size_t) n); for (int i = 0; i < n; i += 256) s.process (&L[b + (size_t) i], &R[b + (size_t) i], std::min (256, n - i)); }
};
static double rms (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, b - a)); }
static float peak (const std::vector<float>& x, size_t a = 0, size_t b = 0) { if (! b) b = x.size(); float m = 0; for (size_t i = a; i < b; ++i) m = std::max (m, std::fabs (x[i])); return m; }
static float maxJump (const std::vector<float>& x, size_t a, size_t b) { float m = 0; for (size_t i = a + 1; i < b; ++i) m = std::max (m, std::fabs (x[i] - x[i - 1])); return m; }

int main()
{
    const int fs = 48000;
    {   // 0) RAM (prvo, dok heap još nije korišćen)
        const long r0 = rssKB();
        auto* s = new PoshtenSynth(); s->prepare (48000); const long r48 = rssKB() - r0;
        s->prepare (192000); const long r192 = rssKB() - r0;
        std::printf ("       RAM: %.1f MB na 48 kHz, %.1f MB na 192 kHz (v0.3: 18.9 / 75.4 MB)\n", r48 / 1024.0, r192 / 1024.0);
        check (r48 < 12 * 1024, "RAM na 48 kHz manji od 12 MB");
        delete s;
    }

    // 1) nezavisnost: PHYSICAL sam vs PHYSICAL + VOLTAGE na drugom MIDI kanalu → PHYSICAL izlaz identičan
    {
        Rig a (true, false), b (true, true);
        b.v.routing.channel = 2; b.apply();
        for (auto* r : { &a, &b }) { r->s.noteOn (60, 0.6f, 1); r->s.noteOn (64, 0.6f, 1); r->run (fs / 2); }
        double d = 0; for (size_t i = 0; i < a.L.size(); ++i) d = std::max (d, (double) std::fabs (a.L[i] - b.L[i]));
        check (d < 1e-6, "VOLTAGE ukljucen na drugom kanalu ne mijenja PHYSICAL (max razlika)", d);
        check (b.s.activeVoices (kVoltage) == 0, "VOLTAGE ne dobija note sa kanala 1 kad slusa kanal 2");
    }
    // 2) ADSR nezavisnost: promjena PHYSICAL ADSR ne mijenja VOLTAGE izlaz
    {
        Rig a (false, true), b (false, true);
        b.p.envA = 3.0f; b.p.envS = 0.1f; b.p.envR = 8.0f; b.apply();
        for (auto* r : { &a, &b }) { r->s.noteOn (57, 0.7f, 1); r->run (fs / 2); r->s.noteOff (57, 1); r->run (fs / 2); }
        double d = 0; for (size_t i = 0; i < a.L.size(); ++i) d = std::max (d, (double) std::fabs (a.L[i] - b.L[i]));
        check (d < 1e-6, "PHYSICAL ADSR ne utice na VOLTAGE (max razlika)", d);
        Rig c (false, true); c.v.ampA = 1.0f; c.apply(); c.s.noteOn (57, 0.7f, 1); c.run (fs / 10);
        check (rms (c.L, 0, fs / 10) < 0.5 * rms (a.L, 0, fs / 10), "VOLTAGE ADSR attack 1 s stvarno usporava ulaz VOLTAGE-a");
    }
    // 3) nivoi i GLOBAL MASTER
    {
        Rig a (true, false), b (true, false), c (true, false);
        b.p.routing.level = 0.4f; b.apply();             // level² kriva → −12 dB
        c.g.masterGainDb = -6.0f; c.apply();
        for (auto* r : { &a, &b, &c }) { r->s.noteOn (60, 0.5f, 1); r->run (fs); }
        const double ra = rms (a.L, fs / 4, fs), rb = rms (b.L, fs / 4, fs), rc = rms (c.L, fs / 4, fs);
        check (std::fabs (20 * std::log10 (rb / ra) + 12.04) < 0.3, "PHYSICAL LEVEL 0.8 -> 0.4 daje -12 dB (dB)", 20 * std::log10 (rb / ra));
        check (std::fabs (20 * std::log10 (rc / ra) + 6.0) < 0.3, "GLOBAL MASTER -6 dB daje -6 dB (dB)", 20 * std::log10 (rc / ra));
    }
    // 4) ON/OFF bez klika i bez računanja kad je ugašen
    {
        Rig a (true, true);
        a.s.setSustain (1);
        for (int n : { 48, 55, 60, 64, 67 }) a.s.noteOn (n, 0.8f, 1);
        a.run (fs / 2);
        const float jumpBefore = maxJump (a.L, fs / 4, fs / 2);
        a.p.routing.on = false; a.apply();
        a.run (fs / 5);
        const float jumpAt = maxJump (a.L, fs / 2 - 4, fs / 2 + fs / 50);
        check (jumpAt <= jumpBefore * 1.05f + 1e-4f, "gasenje PHYSICAL-a: bez skoka veceg od normalnog signala", jumpAt);
        check (! a.s.isRunning (kPhysical) && a.s.activeVoices (kPhysical) == 0, "ugasen PHYSICAL ne racuna i nema glasova");
        check (a.s.isRunning (kVoltage) && a.s.activeVoices (kVoltage) == 5, "VOLTAGE nastavlja da svira dok je PHYSICAL ugasen");
        a.p.routing.on = true; a.apply(); a.s.noteOn (72, 0.7f, 1); a.run (fs / 10);
        check (a.s.activeVoices (kPhysical) == 1, "ponovo ukljucen PHYSICAL svira nove note");
    }
    // 5) router: opseg tipki, transpozicija, note-off posle promjene transpozicije (bez zaglavljenih nota)
    {
        Rig a (true, true);
        a.p.routing.keyHigh = 59; a.v.routing.keyLow = 60; a.v.routing.transpose = 12; a.apply();
        a.s.noteOn (48, 0.6f, 1); a.s.noteOn (72, 0.6f, 1); a.run (fs / 20);
        check (a.s.activeVoices (kPhysical) == 1 && a.s.activeVoices (kVoltage) == 1, "split: C3 -> PHYSICAL, C5 -> VOLTAGE");
        a.v.routing.transpose = 0; a.apply();           // promjena transpozicije dok je nota držana
        a.s.noteOff (72, 1); a.run (fs * 3);
        check (a.s.activeVoices (kVoltage) == 0, "note-off stize do transponovane note (nema zaglavljene note)");
    }
    // 6) limiter: sva tri engine-a fortissimo, 16 nota → bez prekoračenja, bez NaN
    {
        Rig a (true, true);
        a.p.routing.level = a.v.routing.level = 1.0f; a.v.level[0] = a.v.level[1] = 1.0f;
        a.v.wave[0] = (int) OscWave::SuperSaw; a.v.wave[1] = (int) OscWave::Square; a.g.masterGainDb = 12; a.apply();
        a.s.setSustain (1);
        for (int k = 0; k < 16; ++k) a.s.noteOn (36 + k * 3, 1.0f, 1);
        a.run (fs * 2);
        bool nan = false; for (float x : a.L) nan |= ! std::isfinite (x);
        check (! nan && peak (a.L) <= 0.8915f && peak (a.R) <= 0.8915f, "limiter: +12 dB master, 16 nota ff -> peak <= -1 dBFS", peak (a.L));
        check (a.s.getLimiterGain() < 1.0f, "limiter stvarno radi u tom slucaju");
    }
    // 7) normalno sviranje ne dira limiter (rezerva)
    {
        Rig a (true, true); a.s.setSustain (1);
        for (int n : { 48, 52, 55, 60 }) a.s.noteOn (n, 0.6f, 1);
        a.run (fs);
        check (peak (a.L) < 0.5f, "mf akord na oba engine-a: peak ispod -6 dBFS (limiter miruje)", peak (a.L));
    }
    // 8) RAM i CPU
    {
        auto bench = [&] (bool phy, bool vlt, int notes)
        {
            Rig a (phy, vlt); a.v.wave[0] = (int) OscWave::SuperSaw; a.v.wave[1] = (int) OscWave::Strings; a.apply();
            a.s.setSustain (1);
            std::vector<float> L (256), R (256);
            // CPU vrijeme ovog threada (faza 6): wall clock na dijeljenoj mašini hvata i tuđe procese
            auto cpuNow = [] { timespec ts {}; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts); return (double) ts.tv_sec + 1e-9 * (double) ts.tv_nsec; };
            // bez nota: prva sekunda je stvaran zvuk pedale; mjeri se mirovanje od 1. do 7. sekunde
            const int warm = notes == 0 ? (int) (fs / 256) : 0;
            double t0 = cpuNow();
            for (int b = 0, k = 0; b < fs * 6 / 256 + warm; ++b)
            {
                if (b == warm) t0 = cpuNow();
                if (k < notes && b * 256 >= k * 2400) { a.s.noteOn (24 + (k * 29) % 80, 0.6f, 1); ++k; }
                a.s.process (L.data(), R.data(), 256);
            }
            return 100.0 * (cpuNow() - t0) / 6.0;
        };
        std::printf ("       CPU (%% jednog jezgra, 48 kHz): PHYSICAL 32 note %.1f | VOLTAGE 32 note %.1f | oba 32 %.1f | oba ugasena %.2f\n",
                     bench (true, false, 32), bench (false, true, 32), bench (true, true, 32), bench (false, false, 32));
        const double idle = bench (true, false, 0);
        check (idle < 1.0, "PHYSICAL ukljucen bez nota (pedala dolje): < 1 % CPU u mirovanju, sekunde 1-7", idle);
    }
    std::printf ("\n%s (%d gresaka)\n", fails == 0 ? "SVI TESTOVI FAZE 2 PROSLI" : "IMA GRESAKA", fails);
    return fails ? 1 : 0;
}
