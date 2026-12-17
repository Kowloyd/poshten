// POSHTEN — Physical Modeling Piano by fiftyONE3
// PluginBench.cpp : mjerenje CPU-a i RAM-a kroz cijeli plugin (PoshtenProcessor), kao u DAW-u.
//   prosjek  = vrijeme obrade / trajanje zvuka (% jednog jezgra)
//   najgori  = najsporiji blok / trajanje bloka (bitno za mali buffer: >100 % = ispad zvuka)
// Upotreba: poshten_bench            → sve scene
//           poshten_bench ram <fs>   → RAM jednog procesora na datoj frekvenciji (pokreće se kao poseban proces)
#include "../../Source/plugin/PluginProcessor.h"
#include "../../Source/presets/EnginePresets.h"
#include <chrono>
#include <fstream>
#include <ctime>

using namespace poshten;

namespace
{
// CPU vrijeme ovog threada (ne računa vrijeme kad OS da jezgro drugom procesu → stabilnije na dijeljenim mašinama)
double threadSeconds()
{
    timespec ts {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts);
    return (double) ts.tv_sec + 1e-9 * (double) ts.tv_nsec;
}

long rssKb()
{
    std::ifstream f ("/proc/self/status");
    std::string line;
    while (std::getline (f, line)) if (line.rfind ("VmRSS:", 0) == 0) return std::atol (line.c_str() + 6);
    return 0;
}

void set (PoshtenProcessor& p, const juce::String& id, float v)
{
    if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v));
}

struct Scene
{
    const char* name;
    bool phy, spc, vlt;
    int notesPerEngine;
    double fs = 48000; int block = 256;
    bool sustain = true;
};

struct Result { double avg, worst; };

Result run (const Scene& sc, double seconds = 4.0)
{
    PoshtenProcessor p;
    p.setPlayConfigDetails (0, 2, sc.fs, sc.block);
    p.prepareToPlay (sc.fs, sc.block);
    set (p, "phy.on", sc.phy); set (p, "spc.on", sc.spc); set (p, "vlt.on", sc.vlt);
    for (auto* e : { "phy", "spc", "vlt" }) { set (p, juce::String (e) + ".voices", 64); set (p, juce::String (e) + ".ch", 0); }
    p.loadEnginePreset (1, 0);   // Stage Tines
    p.loadEnginePreset (2, 0);   // Warm Pad
    juce::AudioBuffer<float> buf (2, sc.block);
    const int total = (int) (seconds * sc.fs);
    const int warm = (int) (0.5 * sc.fs);
    std::vector<double> times;
    double sum = 0;
    int pos = 0, notes = 0;
    const int maxNotes = sc.notesPerEngine;
    while (pos < total + warm)
    {
        juce::MidiBuffer midi;
        if (pos == 0 && sc.sustain) midi.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
        // nova nota svakih ~20 ms dok se ne dostigne broj glasova (realno: akordi, pedala)
        if (notes < maxNotes && pos % (int) (0.02 * sc.fs) < sc.block)
        {
            const int n = 28 + (notes * 7) % 64;
            midi.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) (60 + (notes * 13) % 60)), 0);
            ++notes;
        }
        buf.clear();
        const double t0 = threadSeconds();
        p.processBlock (buf, midi);
        const double dt = threadSeconds() - t0;
        if (pos >= warm) { times.push_back (dt); sum += dt; }
        pos += sc.block;
    }
    const double blockSec = sc.block / sc.fs;
    std::sort (times.begin(), times.end());
    const double worst = times[(size_t) (times.size() * 0.999)];   // 99.9. percentil (bez jednokratnih skokova OS-a)
    return { 100.0 * sum / seconds, 100.0 * worst / blockSec };
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 3 && juce::String (argv[1]) == "ram")
    {
        const double fs = juce::String (argv[2]).getDoubleValue();
        const long before = rssKb();
        auto p = std::make_unique<PoshtenProcessor>();
        p->setPlayConfigDetails (0, 2, fs, 512);
        p->prepareToPlay (fs, 512);
        const long after = rssKb();
        std::printf ("RAM %6.0f Hz: %.1f MB\n", fs, (after - before) / 1024.0);
        return 0;
    }
    const Scene scenes[] {
        { "PHYSICAL  8 nota",                 true,  false, false, 8 },
        { "PHYSICAL 32 note",                 true,  false, false, 32 },
        { "PHYSICAL 64 note",                 true,  false, false, 64 },
        { "SPECTRAL 32 note",                 false, true,  false, 32 },
        { "SPECTRAL 64 note",                 false, true,  false, 64 },
        { "VOLTAGE  32 note",                 false, false, true,  32 },
        { "VOLTAGE  64 note",                 false, false, true,  64 },
        { "sva 3 × 16 nota",                  true,  true,  true,  16 },
        { "sva 3 × 32 note",                  true,  true,  true,  32 },
        { "sva 3 uključena, tišina",          true,  true,  true,  0 },
        { "sva 3 × 16, 44.1 kHz",             true,  true,  true,  16, 44100 },
        { "sva 3 × 16, 96 kHz",               true,  true,  true,  16, 96000 },
        { "sva 3 × 16, 192 kHz",              true,  true,  true,  16, 192000 },
        { "sva 3 × 16, buffer 32",            true,  true,  true,  16, 48000, 32 },
        { "sva 3 × 16, buffer 64",            true,  true,  true,  16, 48000, 64 },
        { "sva 3 × 16, buffer 2048",          true,  true,  true,  16, 48000, 2048 },
    };
    if (argc >= 4 && juce::String (argv[1]) == "scene")      // jedna scena (za profilisanje)
    {
        const auto& s = scenes[juce::String (argv[2]).getIntValue()];
        auto r = run (s, juce::String (argv[3]).getDoubleValue());
        std::printf ("%s: %.1f %%\n", juce::String::fromUTF8 (s.name).toRawUTF8(), r.avg);
        return 0;
    }
    std::printf ("%-30s %10s %12s\n", "scena (48 kHz, buffer 256)", "prosjek", "najgori blok");
    for (auto& s : scenes)
    {
        auto r = run (s);
        std::printf ("%-30s %8.1f %% %10.1f %%\n", juce::String::fromUTF8 (s.name).toRawUTF8(), r.avg, r.worst);
        std::fflush (stdout);
    }
    return 0;
}
