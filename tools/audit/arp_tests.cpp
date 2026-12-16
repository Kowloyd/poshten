// POSHTEN — testovi arpeggiatora (redosljed nota, tempo, gate, hold, opseg)
#include "../../Source/dsp/common/Arpeggiator.h"
#include <cstdio>
#include <vector>
#include <string>
using namespace poshten;
static int fails = 0;
static void check (bool ok, const std::string& w) { std::printf ("[%s] %s\n", ok ? " OK " : "FAIL", w.c_str()); if (! ok) ++fails; }

struct Run { std::vector<int> ons; std::vector<int> onTimes, offTimes; };
static Run run (ArpParams p, std::vector<int> keys, double seconds, double bpm = 120, double fs = 48000, bool releaseHalfway = false)
{
    Arpeggiator a; a.prepare (fs); a.setParams (p);
    for (int k : keys) a.keyDown (k, 0.7f, 1);
    Run r; double ppq = 0; const double bps = bpm / 60.0 / fs; long t = 0;
    const long total = (long) (seconds * fs);
    while (t < total)
    {
        if (releaseHalfway && t >= total / 2 && t - 64 < total / 2) for (int k : keys) a.keyUp (k, 1);
        Arpeggiator::Event ev[Arpeggiator::kMaxEvents];
        const int n = a.advance (64, ppq, bps, ev);
        for (int i = 0; i < n; ++i) { if (ev[i].on) { r.ons.push_back (ev[i].note); r.onTimes.push_back ((int) (t + ev[i].offset)); } else r.offTimes.push_back ((int) (t + ev[i].offset)); }
        ppq += 64 * bps; t += 64;
    }
    return r;
}
static std::string str (const std::vector<int>& v, size_t n) { std::string s; for (size_t i = 0; i < std::min (n, v.size()); ++i) s += std::to_string (v[i]) + " "; return s; }

int main()
{
    ArpParams p; p.on = true; p.division = 3; p.sync = true;   // 1/16 na 120 BPM = 8 nota u sekundi
    { auto r = run (p, { 64, 60, 67 }, 1.0); check (r.ons.size() == 8, "UP, 1/16, 120 BPM: 8 nota u 1 s (" + std::to_string (r.ons.size()) + ")");
      check (str (r.ons, 6) == "60 64 67 60 64 67 ", "UP redosljed: " + str (r.ons, 6)); }
    { auto q = p; q.mode = (int) ArpMode::Down; auto r = run (q, { 60, 64, 67 }, 1.0); check (str (r.ons, 4) == "67 64 60 67 ", "DOWN redosljed: " + str (r.ons, 4)); }
    { auto q = p; q.mode = (int) ArpMode::UpDown; auto r = run (q, { 60, 64, 67 }, 1.0); check (str (r.ons, 8) == "60 64 67 64 60 64 67 64 ", "U&D bez ponavljanja krajnjih nota: " + str (r.ons, 8)); }
    { auto q = p; q.range = 2; auto r = run (q, { 60, 64 }, 1.0); check (str (r.ons, 5) == "60 64 72 76 60 ", "RANGE 2 oktave: " + str (r.ons, 5)); }
    { auto q = p; q.mode = (int) ArpMode::Random; auto r = run (q, { 60, 64, 67, 71 }, 4.0); bool rep = false; for (size_t i = 1; i < r.ons.size(); ++i) rep |= r.ons[i] == r.ons[i - 1];
      check (! rep && r.ons.size() == 32, "RANDOM: 32 nota, bez iste note dvaput zaredom"); }
    { auto r = run (p, { 60 }, 1.0); bool ok = r.onTimes.size() > 2; for (size_t i = 1; i + 1 < r.onTimes.size(); ++i) ok &= std::abs (r.onTimes[i + 1] - r.onTimes[i] - 6000) <= 1;
      check (ok, "tempo: korak 1/16 na 120 BPM = 6000 uzoraka"); }
    { auto q = p; q.gate = 0.25f; auto r = run (q, { 60 }, 1.0); check (! r.offTimes.empty() && std::abs (r.offTimes[0] - r.onTimes[0] - 1500) <= 1, "GATE 25 %: nota traje 1500 uzoraka"); }
    { auto r = run (p, { 60, 64 }, 1.0, 90); check (r.ons.size() == 6, "90 BPM: 6 nota u 1 s (" + std::to_string (r.ons.size()) + ")"); }
    { auto r = run (p, { 60, 64 }, 2.0, 120, 48000, true); check (r.ons.size() <= 9 && r.ons.size() >= 7, "bez HOLD: arp staje kad se tipke puste"); }
    { auto q = p; q.hold = true; auto r = run (q, { 60, 64 }, 2.0, 120, 48000, true); check (r.ons.size() == 16, "HOLD: arp nastavlja posle puštanja tipki"); }
    { auto q = p; q.sync = false; q.freeHz = 10; auto r = run (q, { 60 }, 1.0); check (r.ons.size() == 10, "slobodna brzina 10 Hz: 10 nota u 1 s"); }
    std::printf ("\n%s (%d gresaka)\n", fails ? "IMA GRESAKA" : "SVI TESTOVI ARPEGGIATORA PROSLI", fails);
    return fails ? 1 : 0;
}
