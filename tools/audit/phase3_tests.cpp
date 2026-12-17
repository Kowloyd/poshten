// POSHTEN — testovi faze 3: ARP u synth-u, VOLTAGE interakcija, SHIMMER, SPECTRAL
#include "../../Source/dsp/PoshtenSynth.h"
#include <complex>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

using namespace poshten;
static int fails = 0;
static void check (bool ok, const std::string& w, double v = 0)
{ std::printf ("[%s] %-66s %s\n", ok ? " OK " : "FAIL", w.c_str(), v != 0 ? std::to_string (v).c_str() : ""); if (! ok) ++fails; }

struct Rig
{
    PoshtenSynth s; GlobalParams g; PhysicalParams p; VoltageParams v; SpectralParams sp;
    std::vector<float> L, R;
    Rig (bool phy, bool spc, bool vlt)
    {
        p.routing.on = phy; sp.routing.on = spc; v.routing.on = vlt;
        p.routing.level = sp.routing.level = v.routing.level = 0.8f; p.performer = 0;
        apply(); s.prepare (48000); apply();
    }
    void apply() { s.setGlobal (g); s.setPhysical (p); s.setSpectral (sp); s.setVoltage (v); }
    void run (double sec) { const int n = (int) (sec * 48000); const size_t b = L.size(); L.resize (b + n); R.resize (b + n);
                            for (int i = 0; i < n; i += 256) s.process (&L[b + i], &R[b + i], std::min (256, n - i)); }
};
static double rms (const std::vector<float>& x, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += x[i] * x[i]; return std::sqrt (s / std::max<size_t> (1, b - a)); }
static double diff (const std::vector<float>& a, const std::vector<float>& b) { double d = 0; for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, (double) std::fabs (a[i] - b[i])); return d; }
static bool finite (const std::vector<float>& x) { for (float v : x) if (! std::isfinite (v)) return false; return true; }
static float peak (const std::vector<float>& x) { float m = 0; for (float v : x) m = std::max (m, std::fabs (v)); return m; }
static double band (const std::vector<float>& x, size_t a, size_t n, double f)   // amplituda na frekvenciji f (Goertzel, Hann)
{ std::complex<double> s = 0; for (size_t i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (kTwoPi * i / n); s += w * x[a + i] * std::polar (1.0, -kTwoPi * f * i / 48000.0); } return std::abs (s) / n; }

int main()
{
    // ---------------- ARP u synth-u
    {
        Rig r (true, false, true);
        ArpParams a; a.on = true; a.division = 3; r.s.setArp (kPhysical, a);   // samo PHYSICAL ima ARP
        r.s.setTransport (120, 0, true);
        r.s.noteOn (60, 0.7f, 1); r.s.noteOn (64, 0.7f, 1); r.s.noteOn (67, 0.7f, 1);
        r.run (0.05);
        check (r.s.activeVoices (kVoltage) == 3, "ARP samo na PHYSICAL: VOLTAGE svira akord direktno (3 glasa)");
        check (r.s.activeVoices (kPhysical) == 1, "ARP na PHYSICAL: u prvom koraku svira 1 nota");
        r.run (1.0);
        r.s.noteOff (60, 1); r.s.noteOff (64, 1); r.s.noteOff (67, 1);
        r.run (3.0);
        check (r.s.activeVoices (kVoltage) == 0 && r.s.activeVoices (kPhysical) == 0, "posle puštanja tipki nema zaglavljenih nota (oba engine-a)");
        r.s.noteOn (62, 0.7f, 1); r.run (0.05);
        a.on = false; r.s.setArp (kPhysical, a); r.run (0.05);
        check (r.s.activeVoices (kPhysical) >= 1, "ARP isključen dok se tipka drži: nota nastavlja direktno");
        r.s.noteOff (62, 1); r.run (3.0);
        check (r.s.activeVoices (kPhysical) == 0, "i note-off posle toga gasi notu");
    }
    // ---------------- VOLTAGE interakcija
    {
        auto render = [] (bool sync, float fm, float ring)
        {
            Rig r (false, false, true);
            r.v.wave[0] = (int) OscWave::Saw; r.v.wave[1] = (int) OscWave::Saw; r.v.semi[1] = 7; r.v.level[0] = 0.0f; r.v.level[1] = 0.8f;
            r.v.oscSync = sync; r.v.fm = fm; r.v.ring = ring; r.v.cutoff[1] = 12000; r.v.filterEnv[1] = 0; r.apply();
            r.s.noteOn (45, 0.8f, 1); r.run (0.5); return r.L;
        };
        const auto base = render (false, 0, 0), sy = render (true, 0, 0), fm = render (false, 0.5f, 0), rg = render (false, 0, 0.8f);
        check (diff (base, sy) > 0.01, "SYNC mijenja zvuk oscilatora B", diff (base, sy));
        check (diff (base, fm) > 0.01, "FM A→B mijenja zvuk", diff (base, fm));
        check (diff (base, rg) > 0.01, "RING mijenja zvuk", diff (base, rg));
        // sync: osnovna frekvencija B postaje frekvencija A (110 Hz) umjesto kvinte (164,8 Hz)
        const double a110s = band (sy, 9600, 9600, 110.0), a165s = band (sy, 9600, 9600, 164.8);
        const double a110b = band (base, 9600, 9600, 110.0), a165b = band (base, 9600, 9600, 164.8);
        check (a110s > a165s && a165b > a110b, "SYNC: perioda B prati A (110 Hz jače od 164,8 Hz)");
    }
    // ---------------- SHIMMER
    {
        auto render = [] (bool on, float amount)
        {
            Rig r (false, false, true);
            r.v.wave[0] = (int) OscWave::Sine; r.v.level[0] = 0.8f; r.v.level[1] = 0; r.v.cutoff[0] = 15000; r.v.filterEnv[0] = 0;
            r.v.shimmer.on = on; r.v.shimmer.amount = amount; r.v.shimmer.mix = 0.6f; r.v.shimmer.pitch = 3; r.v.shimmer.decay = 6; r.apply();
            r.s.noteOn (57, 0.8f, 1); r.run (1.0); r.s.noteOff (57, 1); r.run (2.0); return r.L;
        };
        const auto off = render (false, 0), on = render (true, 1.0f);
        const size_t t = (size_t) (1.8 * 48000);
        check (rms (on, t, t + 24000) > 10 * rms (off, t, t + 24000) + 1e-6, "SHIMMER: rep traje posle puštanja note");
        // granularni pitch shifter daje oktavu sa bočnim trakama (±brzina zrna), pa se mjeri maksimum u opsegu 410–470 Hz
        auto bandMax = [] (const std::vector<float>& x, size_t a, double lo, double hi) { double m = 0; for (double f = lo; f <= hi; f += 2.5) m = std::max (m, band (x, a, 24000, f)); return m; };
        const double f220 = band (on, t, 24000, 220.0), f440 = bandMax (on, t, 410, 470), f440off = bandMax (off, 60000 - 24000, 410, 470);
        check (f440 > 0.25 * f220 && f440 > 10 * f440off, "SHIMMER +12: oktava iznad (440 Hz) prisutna u repu");
        // shimmer ne dira PHYSICAL
        Rig a (true, false, false), b (true, false, true);
        b.v.level[0] = b.v.level[1] = 0; b.v.shimmer.on = true; b.v.shimmer.mix = 1; b.apply();
        for (auto* r : { &a, &b }) { r->s.noteOn (60, 0.6f, 1); r->run (1.0); }
        check (diff (a.L, b.L) < 1e-6, "SHIMMER ne utiče na PHYSICAL (VOLTAGE tih, shimmer na 100 %)");
        // stabilnost na ekstremima
        Rig x (false, false, true);
        x.v.shimmer = { true, 1.0f, 5, 0.9f, 1.0f, 30.0f, 1.0f, 1.0f, 18000.0f, 20.0f, 1.0f, 1.0f, 0.9f }; x.v.wave[0] = (int) OscWave::SuperSaw; x.apply();
        for (int k = 0; k < 6; ++k) x.s.noteOn (48 + k * 5, 1.0f, 1);
        x.run (2.0); for (int k = 0; k < 6; ++k) x.s.noteOff (48 + k * 5, 1); x.run (8.0);
        check (finite (x.L) && peak (x.L) <= 0.8915f && rms (x.L, x.L.size() - 48000, x.L.size()) < rms (x.L, 96000, 144000),
               "SHIMMER na ekstremima (feedback 0.9, decay 30 s): bez NaN, rep opada");
    }
    // ---------------- SPECTRAL
    {
        for (int t = 0; t < (int) SpectralType::Count; ++t)
        {
            Rig r (false, true, false); r.sp.type = t; r.apply();
            r.s.noteOn (60, 0.3f, 1); r.run (0.5); r.s.noteOff (60, 1); r.run (0.5);
            r.s.noteOn (60, 0.95f, 1); r.run (0.5);
            const double pp = rms (r.L, 0, 12000), ff = rms (r.L, 48000, 60000);
            check (finite (r.L) && pp > 1e-4 && ff > 2.0 * pp, std::string ("SPECTRAL ") + spectralTypeNames()[t] + ": zvuk, ff jači od pp (dB)", 20 * std::log10 (ff / pp));
        }
        // velocity mijenja spektar (svjetlina), ne samo nivo: odnos 5. harmonika i osnovnog
        Rig a (false, true, false); a.sp.modType = 0; a.sp.space = 0; a.sp.comp = 0; a.apply(); a.s.noteOn (57, 0.25f, 1); a.run (0.4);
        Rig b (false, true, false); b.sp.modType = 0; b.sp.space = 0; b.sp.comp = 0; b.apply(); b.s.noteOn (57, 1.0f, 1); b.run (0.4);
        const double ra = band (a.L, 4800, 9600, 1100.0) / band (a.L, 4800, 9600, 220.0), rb = band (b.L, 4800, 9600, 1100.0) / band (b.L, 4800, 9600, 220.0);
        check (rb > 2.0 * ra, "SPECTRAL: jači udar = svjetliji spektar (5. harmonik / osnovni)", rb / ra);
        // otpuštanje i pedala
        Rig c (false, true, false); c.s.noteOn (60, 0.7f, 1); c.run (0.3); c.s.noteOff (60, 1); c.run (1.5);
        check (c.s.activeVoices (kSpectral) == 0, "SPECTRAL: posle otpuštanja glas se oslobađa");
        Rig d (false, true, false); d.s.setSustain (1); d.s.noteOn (60, 0.7f, 1); d.run (0.3); d.s.noteOff (60, 1); d.run (1.5);
        check (d.s.activeVoices (kSpectral) == 1, "SPECTRAL: sustain pedala drži ton");
        // nasumične ekstremne kombinacije parametara: bez NaN i bez eksplozije
        Rng rr (99);
        bool ok = true;
        for (int it = 0; it < 40; ++it)
        {
            Rig x (false, true, false);
            auto& q = x.sp;
            q.type = (int) (rr.uni() * 5); q.tone = rr.uni(); q.bell = rr.uni(); q.bark = rr.uni(); q.decay = rr.uni(); q.hammer = rr.uni();
            q.drive = rr.uni(); q.modType = (int) (rr.uni() * 5); q.modDepth = rr.uni(); q.comp = rr.uni(); q.space = rr.uni();
            q.partials = 4 + (int) (rr.uni() * 17); q.evenOdd = rr.bi(); q.tilt = rr.bi(); q.stretch = rr.uni(); q.pickupEven = rr.uni(); q.pickupOdd = rr.uni();
            q.pickupPos = rr.uni(); q.bellRatio = 0.5f + 1.5f * rr.uni(); q.decayHF = 1 + 9 * rr.uni(); q.twoStage = rr.uni(); q.flash = rr.uni();
            q.bass = 12 * rr.bi(); q.mid = 12 * rr.bi(); q.treble = 12 * rr.bi(); q.bodyQ = 0.5f + 7.5f * rr.uni(); q.compMakeup = 12 * rr.uni();
            x.apply();
            for (int k = 0; k < 8; ++k) x.s.noteOn (30 + k * 9, rr.uni(), 1);
            x.run (0.4);
            ok &= finite (x.L) && peak (x.L) <= 0.8915f;
        }
        check (ok, "SPECTRAL: 40 nasumičnih ekstremnih kombinacija bez NaN i preko granice");
        // ponovni udar u zauzeti slot = isti početak note kao udar u slobodan slot (faza 6: reset filtera šuma)
        {
            SpectralEngine ea, eb; SpectralParams q; q.routing.on = true; q.modType = 0; q.space = 0;
            PerfBlock pf {}; pf.tuningA4 = 440;
            for (auto* en : { &ea, &eb }) { en->prepare (48000); en->setParams (q); }
            std::vector<float> la (48000), ra (48000), lb (48000), rb (48000);
            auto rend = [&] (SpectralEngine& en, std::vector<float>& l, std::vector<float>& r, int from, int to) { for (int i = from; i < to; i += 64) en.render (&l[(size_t) i], &r[(size_t) i], 64, pf); };
            ea.noteOn (60, 0.9f, 1); rend (ea, la, ra, 0, 9600); ea.noteOff (60, 1); rend (ea, la, ra, 9600, 12032);
            eb.noteOn (72, 0.9f, 1); rend (eb, lb, rb, 0, 9600); eb.noteOff (72, 1); rend (eb, lb, rb, 9600, 12032);
            ea.allSoundOff(); eb.allSoundOff();      // samo stanje glasova: oba engine-a kreću od tišine
            ea.noteOn (60, 0.7f, 1); eb.noteOn (60, 0.7f, 1);
            std::vector<float> xa (960), ya (960), xb (960), yb (960);
            for (int i = 0; i < 960; i += 64) { ea.render (&xa[(size_t) i], &ya[(size_t) i], 64, pf); eb.render (&xb[(size_t) i], &yb[(size_t) i], 64, pf); }
            float dmax = 0; for (int i = 0; i < 960; ++i) dmax = std::max (dmax, std::fabs (xa[(size_t) i] - xb[(size_t) i]));
            check (dmax < 1e-6f, "SPECTRAL: početak note ne zavisi od prethodnog stanja slota", dmax);
        }
        // CPU
        Rig y (false, true, false); y.s.setSustain (1);
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 32; ++k) { y.s.noteOn (24 + (k * 29) % 80, 0.6f, 1); y.run (0.05); }
        y.run (4.4);
        const double cpu = 100.0 * std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 6.0;
        check (cpu < 25.0, "SPECTRAL 32 note: CPU (% jednog jezgra)", cpu);
    }
    std::printf ("\n%s (%d gresaka)\n", fails ? "IMA GRESAKA" : "SVI TESTOVI FAZE 3 PROSLI", fails);
    return fails ? 1 : 0;
}
