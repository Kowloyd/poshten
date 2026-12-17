// POSHTEN — Physical Modeling Piano by fiftyONE3
// RenderDemos.cpp : demo snimci kroz pravi plugin (PoshtenProcessor) sa fabričkim presetima.
// Svaki engine sluša svoj MIDI kanal (PHYSICAL 1, SPECTRAL 2, VOLTAGE 3) ili Omni; transport DAW-a se simulira
// (tempo, pozicija) da arpeggiator i sync rade kao u DAW-u. Izlaz: 24-bit WAV, 48 kHz; normalizacija vrha na −1 dBFS.
// Upotreba: poshten_demos <izlazni folder> [--spectral]   (--spectral: demo samo za ENGINE 2)
#include <juce_audio_formats/juce_audio_formats.h>
#include "../../Source/plugin/PluginProcessor.h"
#include "../../Source/presets/EnginePresets.h"

using namespace poshten;

namespace
{
constexpr double kFs = 48000.0;
constexpr int kBlk = 256;

struct Ev { double beat, len; int note, vel, ch; };
struct Cc { double beat; int cc, value, ch; };

struct Song
{
    juce::String file, title;
    double bpm = 100, tailSec = 4;
    std::vector<Ev> notes;
    std::vector<Cc> ccs;
    std::function<void (PoshtenProcessor&)> setup;

    void n (double b, double l, int note, int vel, int ch = 1) { notes.push_back ({ b, l, note, vel, ch }); }
    void chord (double b, double l, std::initializer_list<int> ns, int vel, int ch = 1, double strum = 0.0)
    {
        int i = 0;
        for (int x : ns) { n (b + strum * i, l - strum * i, x, std::max (1, vel - (i % 2) * 4), ch); ++i; }
    }
    void pedal (double b, bool down, int ch = 1) { ccs.push_back ({ b, 64, down ? 127 : 0, ch }); }
};

class PlayHead : public juce::AudioPlayHead
{
public:
    double bpm = 120, ppq = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (true);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

void set (PoshtenProcessor& p, const juce::String& id, float plain)
{
    if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (plain));
    else std::printf ("UPOZORENJE: nema parametra %s\n", id.toRawUTF8());
}

bool presetByName (PoshtenProcessor& p, int e, const char* name)
{
    for (int i = 0; i < presets::numPresets (e); ++i)
        if (juce::String::fromUTF8 (presets::preset (e, i)->name) == juce::String::fromUTF8 (name)) { p.loadEnginePreset (e, i); return true; }
    std::printf ("UPOZORENJE: preset \"%s\" nije nađen\n", name);
    return false;
}

// osnovno stanje: sve isključeno, kanali 1/2/3, puni opseg tipki, bez ARP-a
void reset (PoshtenProcessor& p)
{
    p.setCurrentProgram (0);
    const char* pre[3] { "phy", "spc", "vlt" };
    for (int e = 0; e < 3; ++e)
    {
        const juce::String P (pre[e]);
        set (p, P + ".on", 0); set (p, P + ".level", 0.8f); set (p, P + ".ch", (float) (e + 1));
        set (p, P + ".keyLo", 0); set (p, P + ".keyHi", 127); set (p, P + ".trans", 0); set (p, P + ".arpOn", 0);
    }
    set (p, "glb.master", 0); set (p, "glb.modDepth", 0);
}

// humanizacija: deterministička (isti snimak svaki put)
struct Human { juce::Random r { 51 }; double t() { return (r.nextDouble() - 0.5) * 0.016; } int v() { return r.nextInt (9) - 4; } };

bool render (Song& s, const juce::File& dir)
{
    PoshtenProcessor proc;
    PlayHead ph; ph.bpm = s.bpm;
    proc.setPlayHead (&ph);
    proc.setPlayConfigDetails (0, 2, kFs, kBlk);
    proc.prepareToPlay (kFs, kBlk);
    reset (proc);
    s.setup (proc);

    struct Msg { int t; juce::MidiMessage m; };
    std::vector<Msg> q;
    Human h;
    const double spb = 60.0 / s.bpm;
    double end = 0;
    for (auto& e : s.notes)
    {
        const double t0 = std::max (0.0, e.beat * spb + h.t()), t1 = std::max (t0 + 0.03, (e.beat + e.len) * spb + h.t() * 0.5);
        const int vel = juce::jlimit (1, 127, e.vel + h.v());
        q.push_back ({ (int) (t0 * kFs), juce::MidiMessage::noteOn (e.ch, e.note, (juce::uint8) vel) });
        q.push_back ({ (int) (t1 * kFs), juce::MidiMessage::noteOff (e.ch, e.note) });
        end = std::max (end, t1);
    }
    for (auto& c : s.ccs) q.push_back ({ (int) (std::max (0.0, c.beat * spb) * kFs), juce::MidiMessage::controllerEvent (c.ch, c.cc, c.value) });
    std::stable_sort (q.begin(), q.end(), [] (const Msg& a, const Msg& b) { return a.t < b.t; });

    const int total = (int) ((end + s.tailSec) * kFs);
    juce::AudioBuffer<float> out (2, total), blk (2, kBlk);
    size_t qi = 0;
    for (int pos = 0; pos < total; pos += kBlk)
    {
        const int n = std::min (kBlk, total - pos);
        juce::MidiBuffer midi;
        while (qi < q.size() && q[qi].t < pos + n) { midi.addEvent (q[qi].m, std::max (0, q[qi].t - pos)); ++qi; }
        ph.ppq = pos / kFs / spb;
        blk.clear();
        proc.processBlock (blk, midi);
        for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, blk, c, 0, n);
    }
    // kratko utišavanje kraja
    const int fade = (int) (1.5 * kFs);
    for (int c = 0; c < 2; ++c) out.applyGainRamp (c, total - fade, fade, 1.0f, 0.0f);
    const float peak = out.getMagnitude (0, total);
    double ss = 0; for (int c = 0; c < 2; ++c) { auto* d = out.getReadPointer (c); for (int i = 0; i < total; ++i) ss += d[i] * d[i]; }
    const float g = peak > 0 ? juce::jmin (10.0f, 0.891f / peak) : 1.0f;
    out.applyGain (g);

    auto f = dir.getChildFile (s.file + ".wav");
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (auto* w = wav.createWriterFor (os.get(), kFs, 2, 24, {}, 0))
    {
        os.release();
        std::unique_ptr<juce::AudioFormatWriter> wr (w);
        wr->writeFromAudioSampleBuffer (out, 0, total);
    }
    std::printf ("%-30s %5.1f s  plugin vrh %6.1f dBFS, RMS %6.1f dBFS, normalizacija %+5.1f dB\n", s.file.toRawUTF8(), total / kFs,
                 juce::Decibels::gainToDecibels (peak), 10.0 * std::log10 (ss / (2.0 * total) + 1e-20), juce::Decibels::gainToDecibels (g));
    return true;
}

//==============================================================================
// 1) Nocturne — PHYSICAL solo (koncertni pijanino), a-mol, pedala
Song nocturne()
{
    Song s; s.file = "01_Nocturne_PHYSICAL"; s.bpm = 66; s.tailSec = 6;
    s.setup = [] (PoshtenProcessor& p) { set (p, "phy.on", 1); presetByName (p, 0, "Golden Stage"); set (p, "phy.ch", 0); };
    struct C { int root; bool minor; } prog[] { { 45, true }, { 41, false }, { 48, false }, { 43, false }, { 45, true }, { 38, true }, { 40, false }, { 40, false },
                                               { 41, false }, { 43, false }, { 45, true } };
    for (int b = 0; b < 11; ++b)
    {
        const int r = prog[b].root, third = prog[b].minor ? 15 : 16;
        const int pat[8] { r, r + 7, r + 12, r + third, r + 19, r + third, r + 12, r + 7 };
        const int steps = b == 10 ? 3 : 8;
        for (int i = 0; i < steps; ++i) s.n (b * 4 + i * 0.5, b == 10 ? 6.0 - i * 0.5 : 0.9, pat[i], i == 0 ? 64 : 46);
        if (b > 0) s.pedal (b * 4 - 0.04, false);
        s.pedal (b * 4 + 0.06, true);
    }
    struct M { double b, l; int n; } mel[] {
        { 0, 1.5, 76 }, { 1.5, .5, 74 }, { 2, 1, 72 }, { 3, 1, 71 },   { 4, 2, 72 }, { 6, 1, 69 }, { 7, 1, 72 },
        { 8, 1.5, 76 }, { 9.5, .5, 77 }, { 10, 1, 79 }, { 11, 1, 76 }, { 12, 3, 74 }, { 15, 1, 71 },
        { 16, 1.5, 72 }, { 17.5, .5, 71 }, { 18, 1, 69 }, { 19, 1, 72 }, { 20, 2, 77 }, { 22, 1, 76 }, { 23, 1, 74 },
        { 24, 1, 71 }, { 25, .5, 72 }, { 25.5, .5, 74 }, { 26, 2, 76 }, { 28, 1.5, 80 }, { 29.5, .5, 77 }, { 30, 1, 76 }, { 31, 1, 74 },
        { 32, 2, 72 }, { 34, 2, 76 }, { 36, 1, 74 }, { 37, 1, 79 }, { 38, 1, 77 }, { 39, 1, 74 }, { 40, 6, 76 },
    };
    for (auto& m : mel) s.n (m.b, m.l, m.n, 78);
    s.n (40, 6, 69, 60); s.n (40, 6, 72, 62);
    s.pedal (46, false);
    return s;
}

// 2) Neo-Soul Keys — SPECTRAL (tine) akordi + VOLTAGE bas
Song neoSoul()
{
    Song s; s.file = "02_Neo-Soul_SPECTRAL+VOLTAGE"; s.bpm = 84;
    s.setup = [] (PoshtenProcessor& p)
    {
        set (p, "spc.on", 1); presetByName (p, 1, "Soul Tine Piano"); set (p, "spc.level", 0.85f);
        set (p, "vlt.on", 1); presetByName (p, 2, "Round Low"); set (p, "vlt.level", 0.75f);
    };
    const std::initializer_list<int> ch[4] { { 53, 57, 60, 64 }, { 53, 57, 59, 64 }, { 52, 55, 59, 62 }, { 55, 61, 65, 67 } };
    const int roots[4] { 50, 55, 48, 45 }, approach[4] { 54, 47, 44, 49 };
    for (int b = 0; b < 16; ++b)
    {
        const double t = b * 4.0;
        const auto& c = ch[b % 4];
        s.chord (t, 1.4, c, 70, 2, 0.02);
        s.chord (t + 1.75, 0.4, c, 44, 2);
        s.chord (t + 2.5, 1.3, c, 64, 2, 0.015);
        const int r = roots[b % 4];
        s.n (t, 0.8, r, 100, 3); s.n (t + 1.5, 0.45, r + 7, 80, 3); s.n (t + 2.5, 0.5, r + 12, 86, 3); s.n (t + 3.5, 0.45, approach[b % 4], 78, 3);
    }
    // gornja linija u drugoj polovini (d-mol pentatonika)
    const int line[] { 69, 72, 74, 76, 74, 72, 69, 67, 69, 72, 77, 76, 74, 72, 74, 69 };
    for (int i = 0; i < 16; ++i) s.n (32 + i * 2 + (i % 2 ? 0.75 : 0.0), i % 4 == 3 ? 1.6 : 0.9, line[i], 84, 2);
    s.chord (64, 4, { 50, 53, 57, 60, 64 }, 72, 2, 0.03); s.n (64, 3, 38, 100, 3);
    return s;
}

// 3) Shimmer Dawn — PHYSICAL (filc) + VOLTAGE shimmer pad, isti MIDI
Song shimmerDawn()
{
    Song s; s.file = "03_Shimmer_Dawn_PHYSICAL+VOLTAGE"; s.bpm = 60; s.tailSec = 8;
    s.setup = [] (PoshtenProcessor& p)
    {
        set (p, "phy.on", 1); presetByName (p, 0, "Hushed Keys"); set (p, "phy.ch", 0); set (p, "phy.level", 0.9f);
        set (p, "vlt.on", 1); presetByName (p, 2, "Celestial Choir"); set (p, "vlt.ch", 0); set (p, "vlt.level", 0.42f);
    };
    const std::initializer_list<int> ch[8] { { 48, 55, 60, 64 }, { 47, 55, 59, 62 }, { 45, 52, 57, 60 }, { 41, 48, 57, 60 },
                                             { 48, 55, 60, 64 }, { 43, 50, 55, 59 }, { 41, 48, 53, 57 }, { 43, 50, 55, 59 } };
    for (int b = 0; b < 8; ++b) { s.chord (b * 4, 3.9, ch[b], 58, 1, 0.06); s.pedal (b * 4 - 0.05, false); s.pedal (b * 4 + 0.05, true); }
    struct M { double b, l; int n; } mel[] { { 1, 2, 79 }, { 3, 1, 76 }, { 5, 3, 74 }, { 9, 1.5, 72 }, { 10.5, .5, 74 }, { 11, 1, 76 }, { 13, 3, 77 },
                                             { 17, 2, 79 }, { 19, 1, 81 }, { 21, 3, 79 }, { 25, 2, 77 }, { 27, 1, 76 }, { 29, 3, 74 } };
    for (auto& m : mel) s.n (m.b, m.l, m.n, 66);
    s.chord (32, 7, { 36, 48, 55, 60, 64, 67, 72 }, 62, 1, 0.08);
    s.pedal (39, false);
    return s;
}

// 4) Arp Machine — VOLTAGE arpeggiator (sync 1/16) + SPECTRAL phaser akordi + PHYSICAL bas
Song arpMachine()
{
    Song s; s.file = "04_Arp_Machine_3_ENGINES"; s.bpm = 118;
    s.setup = [] (PoshtenProcessor& p)
    {
        set (p, "vlt.on", 1); presetByName (p, 2, "Bouncy Keys"); set (p, "vlt.level", 0.6f);
        set (p, "vlt.arpOn", 1); set (p, "vlt.arpMode", 2); set (p, "vlt.arpRange", 2); set (p, "vlt.arpDiv", 3); set (p, "vlt.arpSync", 1); set (p, "vlt.arpGate", 0.45f);
        set (p, "spc.on", 1); presetByName (p, 1, "Phased Tines"); set (p, "spc.level", 0.55f);
        set (p, "phy.on", 1); presetByName (p, 0, "Punchy Upright"); set (p, "phy.level", 0.7f);
    };
    const std::initializer_list<int> ch[4] { { 57, 60, 64, 67 }, { 53, 57, 60, 64 }, { 55, 60, 64, 67 }, { 55, 59, 62, 67 } };
    const std::initializer_list<int> lo[4] { { 45, 48, 52, 55 }, { 41, 45, 48, 52 }, { 43, 48, 52, 55 }, { 43, 47, 50, 55 } };
    const int bass[4] { 33, 29, 36, 31 };
    for (int b = 0; b < 16; ++b)
    {
        const double t = b * 4.0;
        if (b >= 0) s.chord (t, 3.95, ch[b % 4], 80, 3);
        if (b >= 4) s.chord (t, 3.8, lo[b % 4], 56, 2, 0.01);
        if (b >= 8) for (int k = 0; k < 4; ++k) { s.n (t + k, 0.6, bass[b % 4] + (k == 2 ? 12 : 0), k == 0 ? 96 : 70, 1); s.n (t + k, 0.6, bass[b % 4] + 12 + (k == 2 ? 12 : 0), 60, 1); }
    }
    s.chord (64, 3, { 57, 60, 64, 69 }, 70, 2, 0.02); s.n (64, 3, 33, 100, 1); s.n (64, 3, 45, 80, 1);
    return s;
}

// 5) Saloon Rag — PHYSICAL honky-tonk, stride lijeva ruka
Song saloonRag()
{
    Song s; s.file = "05_Saloon_Rag_PHYSICAL"; s.bpm = 104;
    s.setup = [] (PoshtenProcessor& p) { set (p, "phy.on", 1); presetByName (p, 0, "Saloon Tonk"); set (p, "phy.ch", 0); };
    struct B { int bass, fifth; std::initializer_list<int> chord; } prog[] {
        { 36, 43, { 52, 55, 60 } }, { 36, 43, { 52, 55, 60 } }, { 43, 38, { 53, 55, 59 } }, { 43, 38, { 53, 55, 59 } },
        { 36, 43, { 52, 55, 60 } }, { 36, 43, { 52, 55, 58 } }, { 41, 36, { 53, 57, 60 } }, { 42, 36, { 51, 54, 57 } },
        { 43, 38, { 52, 55, 60 } }, { 43, 38, { 53, 55, 59 } }, { 36, 43, { 52, 55, 60 } }, { 36, 43, { 52, 55, 60 } } };
    for (int b = 0; b < 12; ++b)
    {
        const double t = b * 4.0;
        s.n (t, 0.8, prog[b].bass, 92); s.n (t, 0.8, prog[b].bass - 12, 70);
        s.chord (t + 1, 0.7, prog[b].chord, 66);
        s.n (t + 2, 0.8, prog[b].fifth, 84); s.n (t + 2, 0.8, prog[b].fifth - 12, 64);
        s.chord (t + 3, 0.7, prog[b].chord, 64);
    }
    // desna ruka: sinkopirane figure
    const int fig[12][6] { { 72, 76, 79, 76, 84, 79 }, { 81, 79, 76, 72, 76, 79 }, { 77, 79, 83, 79, 86, 83 }, { 84, 83, 79, 77, 74, 71 },
                           { 72, 76, 79, 76, 84, 79 }, { 82, 79, 76, 70, 76, 79 }, { 77, 81, 84, 81, 89, 84 }, { 78, 81, 84, 81, 87, 84 },
                           { 79, 84, 88, 84, 91, 88 }, { 86, 83, 79, 77, 74, 71 }, { 72, 76, 79, 84, 88, 84 }, { 84, 0, 0, 0, 0, 0 } };
    const double rhythm[6] { 0, 0.5, 1.0, 1.75, 2.5, 3.0 };
    const double lens[6] { 0.45, 0.45, 0.7, 0.7, 0.45, 0.9 };
    for (int b = 0; b < 12; ++b)
        for (int i = 0; i < 6; ++i)
            if (fig[b][i] > 0) s.n (b * 4 + rhythm[i], b == 11 ? 3.5 : lens[i], fig[b][i], i == 2 || i == 3 ? 90 : 78);
    s.n (44, 3.5, 76, 74); s.n (44, 3.5, 79, 74);
    return s;
}

// 6) Lo-Fi Memory — PHYSICAL oštećen pijanino, spori jazz akordi
Song loFi()
{
    Song s; s.file = "06_Lo-Fi_Memory_PHYSICAL"; s.bpm = 72; s.tailSec = 5;
    s.setup = [] (PoshtenProcessor& p) { set (p, "phy.on", 1); presetByName (p, 0, "Cracked Keys"); set (p, "phy.ch", 0); };
    const std::initializer_list<int> ch[4] { { 41, 52, 55, 57, 64 }, { 40, 50, 55, 59, 62 }, { 38, 48, 53, 57, 60 }, { 36, 47, 52, 55, 59 } };
    for (int b = 0; b < 8; ++b)
    {
        s.chord (b * 4, 2.6, ch[b % 4], 60, 1, 0.045);
        s.chord (b * 4 + 2.75, 1.1, ch[b % 4], 40, 1, 0.03);
        s.pedal (b * 4 - 0.04, false); s.pedal (b * 4 + 0.06, true);
    }
    struct M { double b, l; int n; } mel[] { { 0.5, 1, 69 }, { 1.5, .5, 72 }, { 2, 1.5, 76 }, { 4.5, 1, 74 }, { 5.5, 2, 71 }, { 8.5, 1, 72 }, { 9.5, .5, 69 }, { 10, 2, 67 },
                                             { 12.5, 1, 71 }, { 13.5, 2.5, 72 }, { 16.5, 1, 76 }, { 17.5, .5, 77 }, { 18, 1.5, 79 }, { 20.5, 1, 77 }, { 21.5, 2, 74 },
                                             { 24.5, 1, 72 }, { 25.5, .5, 74 }, { 26, 1.5, 76 }, { 28.5, 3.5, 71 } };
    for (auto& m : mel) s.n (m.b, m.l, m.n, 70);
    s.chord (32, 5, { 36, 47, 52, 55, 59, 64 }, 54, 1, 0.07);
    s.pedal (37, false);
    return s;
}

// 7) Eighties Ballad — SPECTRAL electric grand + VOLTAGE gudači
Song ballad()
{
    Song s; s.file = "07_Eighties_Ballad_SPECTRAL+VOLTAGE"; s.bpm = 76; s.tailSec = 6;
    s.setup = [] (PoshtenProcessor& p)
    {
        set (p, "spc.on", 1); presetByName (p, 1, "Eighties Stage Grand"); set (p, "spc.level", 0.85f);
        set (p, "vlt.on", 1); presetByName (p, 2, "Silk Strings"); set (p, "vlt.level", 0.5f);
    };
    struct B { int bass; std::initializer_list<int> chord; } prog[] {
        { 38, { 54, 57, 62 } }, { 37, { 52, 57, 61 } }, { 35, { 50, 54, 59 } }, { 31, { 50, 55, 59 } },
        { 42, { 54, 57, 62 } }, { 31, { 50, 55, 59 } }, { 33, { 52, 57, 61 } }, { 33, { 52, 55, 57, 61 } } };
    for (int r = 0; r < 2; ++r)
        for (int b = 0; b < 8; ++b)
        {
            const double t = (r * 8 + b) * 4.0;
            s.n (t, 3.8, prog[b].bass, 82, 2);
            for (int k = 0; k < 4; ++k) s.chord (t + k, 0.9, prog[b].chord, k == 0 ? 66 : 52, 2);
            if (r == 1 || b >= 4) s.chord (t, 4.0, prog[b].chord, 70, 3);
            s.pedal (t - 0.04, false, 2); s.pedal (t + 0.05, true, 2);
        }
    const int mel[16][3] { { 74, 76, 78 }, { 76, 73, 69 }, { 74, 73, 71 }, { 71, 74, 79 }, { 78, 76, 74 }, { 74, 76, 79 }, { 81, 79, 76 }, { 76, 73, 76 },
                           { 78, 81, 83 }, { 81, 76, 73 }, { 74, 76, 78 }, { 79, 78, 74 }, { 78, 79, 81 }, { 83, 81, 79 }, { 81, 76, 73 }, { 76, 0, 0 } };
    for (int b = 0; b < 16; ++b)
    {
        s.n (b * 4, 1.8, mel[b][0], 82, 2);
        if (mel[b][1]) s.n (b * 4 + 2, 1, mel[b][1], 76, 2);
        if (mel[b][2]) s.n (b * 4 + 3, 1, mel[b][2], 74, 2);
    }
    s.n (64, 6, 38, 80, 2); s.chord (64, 6, { 54, 57, 62, 66 }, 66, 2, 0.04); s.chord (64, 6, { 54, 57, 62 }, 66, 3);
    s.pedal (70, false, 2);
    return s;
}
//==============================================================================
// SPECTRAL (ENGINE 2) — samo električni klavir, sve na Omni
static void spcOnly (PoshtenProcessor& p, const char* preset)
{
    set (p, "spc.on", 1); set (p, "spc.ch", 0); set (p, "spc.level", 0.85f);
    presetByName (p, 1, preset);
}

// S1 Tine Ballad — Tine 73 (tremolo), spora balada, pedala
Song sTineBallad()
{
    Song s; s.file = "S1_Tine_Ballad_Stage_Tines"; s.bpm = 70; s.tailSec = 5;
    s.setup = [] (PoshtenProcessor& p) { spcOnly (p, "Stage Tines"); };
    const std::initializer_list<int> ch[8] { { 41, 52, 57, 60, 64 }, { 43, 53, 57, 59, 64 }, { 45, 55, 60, 64, 67 }, { 38, 53, 57, 60, 65 },
                                             { 41, 52, 57, 60, 64 }, { 43, 53, 59, 62, 65 }, { 36, 52, 55, 59, 62 }, { 36, 52, 55, 60, 64 } };
    for (int b = 0; b < 8; ++b)
    {
        s.chord (b * 4, 1.9, ch[b], 62, 1, 0.03);
        s.chord (b * 4 + 2, 1.9, ch[b], 50, 1, 0.02);
        s.pedal (b * 4 - 0.04, false); s.pedal (b * 4 + 0.06, true);
    }
    struct M { double b, l; int n; } mel[] { { 0.5, 1, 72 }, { 1.5, 1, 74 }, { 2.5, 1.5, 76 }, { 4.5, 1, 77 }, { 5.5, .5, 76 }, { 6, 2, 74 },
        { 8.5, 1, 72 }, { 9.5, 1, 76 }, { 10.5, 1.5, 79 }, { 12.5, 1, 77 }, { 13.5, .5, 76 }, { 14, 2, 74 },
        { 16.5, 1, 72 }, { 17.5, 1, 74 }, { 18.5, 1.5, 76 }, { 20.5, 1, 79 }, { 21.5, .5, 77 }, { 22, 2, 74 }, { 24.5, 1, 74 }, { 25.5, .5, 76 }, { 26, 1.5, 71 }, { 28, 4, 72 } };
    for (auto& m : mel) s.n (m.b, m.l, m.n, 80);
    s.pedal (33, false);
    return s;
}

// S2 Suitcase Groove — stereo autopan, soul comping sa lijevom rukom
Song sSuitcase()
{
    Song s; s.file = "S2_Suitcase_Groove_Swirling_Tines"; s.bpm = 92;
    s.setup = [] (PoshtenProcessor& p) { spcOnly (p, "Swirling Tines"); };
    const std::initializer_list<int> ch[4] { { 57, 60, 64, 67 }, { 55, 59, 62, 65 }, { 55, 60, 64, 67 }, { 53, 57, 60, 64 } };
    const int bass[4] { 45, 43, 48, 41 };
    for (int b = 0; b < 12; ++b)
    {
        const double t = b * 4.0;
        s.n (t, 1.4, bass[b % 4], 84); s.n (t + 1.5, 0.4, bass[b % 4] + 7, 60); s.n (t + 2.5, 1.2, bass[b % 4] + 12, 72);
        s.chord (t + 0.5, 0.45, ch[b % 4], 66); s.chord (t + 1.5, 0.3, ch[b % 4], 44);
        s.chord (t + 2.0, 0.9, ch[b % 4], 70, 1, 0.01); s.chord (t + 3.5, 0.45, ch[b % 4], 54);
    }
    const int lick[] { 76, 79, 81, 79, 76, 74, 72, 74, 76, 72, 69, 72 };
    for (int i = 0; i < 12; ++i) s.n (16 + i * 2.5, 0.9, lick[i], 80);
    s.chord (48, 3, { 45, 57, 60, 64, 67, 71 }, 70, 1, 0.03);
    return s;
}

// S3 Reed Funk — Reed 200, sinkopirani funk riff
Song sReedFunk()
{
    Song s; s.file = "S3_Reed_Funk_Funky_Reed"; s.bpm = 104;
    s.setup = [] (PoshtenProcessor& p) { spcOnly (p, "Funky Reed"); };
    // E9 / A13 riff (šesnaestine)
    const double hits[] { 0, 0.75, 1.5, 2.25, 2.75, 3.5 };
    const double lens[] { 0.3, 0.3, 0.55, 0.25, 0.4, 0.3 };
    for (int b = 0; b < 12; ++b)
    {
        const bool a = (b % 4) >= 2;
        const std::initializer_list<int> c = a ? std::initializer_list<int> { 55, 61, 66, 69 } : std::initializer_list<int> { 56, 62, 66, 68 };
        const int root = a ? 45 : 40;
        for (int i = 0; i < 6; ++i) s.chord (b * 4 + hits[i], lens[i], c, i % 2 ? 62 : 92);
        s.n (b * 4, 0.4, root, 96); s.n (b * 4 + 1.0, 0.25, root + 12, 70); s.n (b * 4 + 2.5, 0.3, root + 10, 76); s.n (b * 4 + 3.0, 0.4, root + 7, 80);
    }
    const int fill[] { 79, 81, 79, 76, 74, 76, 79, 76 };
    for (int i = 0; i < 8; ++i) s.n (44 + i * 0.5, 0.35, fill[i], 96);
    s.chord (48, 2.5, { 40, 56, 62, 66, 68 }, 100);
    return s;
}

// S4 Electric Grand Pop — osmine, pop ritam
Song sGrand()
{
    Song s; s.file = "S4_Electric_Grand_Pop_Arena_Grand"; s.bpm = 120;
    s.setup = [] (PoshtenProcessor& p) { spcOnly (p, "Arena Grand"); };
    const std::initializer_list<int> ch[4] { { 60, 64, 67 }, { 59, 62, 67 }, { 57, 60, 64 }, { 57, 60, 65 } };
    const int bass[4] { 36, 43, 45, 41 };
    for (int b = 0; b < 16; ++b)
    {
        const double t = b * 4.0;
        for (int e = 0; e < 8; ++e) s.chord (t + e * 0.5, 0.42, ch[b % 4], e % 2 ? 58 : 78);
        s.n (t, 1.9, bass[b % 4], 92); s.n (t, 1.9, bass[b % 4] + 12, 74); s.n (t + 2, 1.9, bass[b % 4] + 12, 80);
    }
    const int mel[] { 76, 74, 72, 74, 76, 79, 76, 74, 72, 71, 72, 74, 76, 77, 79, 84 };
    for (int i = 0; i < 16; ++i) s.n (32 + i * 2, 1.7, mel[i] + 12, 86);
    s.chord (64, 3, { 36, 48, 60, 64, 67, 72 }, 96);
    return s;
}

// S5 FM EP Eighties — stakleni digitalni EP, balada
Song sFm()
{
    Song s; s.file = "S5_FM_EP_Eighties_Glassy_Digital_EP"; s.bpm = 80; s.tailSec = 5;
    s.setup = [] (PoshtenProcessor& p) { spcOnly (p, "Glassy Digital EP"); };
    const std::initializer_list<int> ch[4] { { 50, 57, 62, 66, 69 }, { 47, 54, 59, 62, 66 }, { 43, 55, 59, 62, 67 }, { 45, 55, 57, 61, 64 } };
    for (int b = 0; b < 8; ++b)
    {
        s.chord (b * 4, 2.8, ch[b % 4], 66, 1, 0.025);
        s.chord (b * 4 + 3, 0.9, ch[b % 4], 48);
        s.pedal (b * 4 - 0.04, false); s.pedal (b * 4 + 0.06, true);
    }
    const int mel[] { 78, 81, 83, 81, 78, 76, 74, 76, 78, 81, 86, 85, 83, 81, 78, 81 };
    for (int i = 0; i < 16; ++i) s.n (i * 2 + (i % 2 ? 0.5 : 0.0), i % 2 ? 1.4 : 1.9, mel[i], 84);
    s.chord (32, 5, { 38, 50, 57, 62, 66, 69, 74 }, 70, 1, 0.04);
    s.pedal (37, false);
    return s;
}

// S6 Barky Blues — overdrive i "bark" pri jakom udaru
Song sBark()
{
    Song s; s.file = "S6_Barky_Blues_Barking_Tines"; s.bpm = 88;
    s.setup = [] (PoshtenProcessor& p) { spcOnly (p, "Barking Tines"); };
    const int roots[12] { 45, 45, 45, 45, 50, 50, 45, 45, 52, 50, 45, 52 };
    for (int b = 0; b < 12; ++b)
    {
        const int r = roots[b];
        const std::initializer_list<int> c { r + 7 + 12, r + 10 + 12, r + 16 + 12 };
        for (int k = 0; k < 4; ++k) { s.n (b * 4 + k, 0.55, r - 12 + (k % 2 ? 7 : 0), 92); s.n (b * 4 + k + 0.66, 0.3, r - 12 + (k % 2 ? 9 : 7), 66); }
        s.chord (b * 4 + 0.66, 0.5, c, 108); s.chord (b * 4 + 2.0, 1.2, c, 120);
    }
    const int lick[] { 81, 84, 81, 79, 76, 79, 81, 84, 86, 84 };
    for (int i = 0; i < 10; ++i) s.n (16 + i * 0.66 + (i > 4 ? 4 : 0), 0.5, lick[i], 118);
    s.chord (48, 3, { 33, 45, 55, 61, 64, 67 }, 124);
    return s;
}

// S7 Ambient Arp — SPECTRAL arpeggiator (Up, 1/8, 2 oktave) + prostor
Song sAmbientArp()
{
    Song s; s.file = "S7_Ambient_Arp_Dreaming_Keys"; s.bpm = 90; s.tailSec = 8;
    s.setup = [] (PoshtenProcessor& p)
    {
        spcOnly (p, "Dreaming Keys");
        set (p, "spc.arpOn", 1); set (p, "spc.arpMode", 0); set (p, "spc.arpRange", 2); set (p, "spc.arpDiv", 1); set (p, "spc.arpSync", 1); set (p, "spc.arpGate", 0.8f);
    };
    const std::initializer_list<int> ch[4] { { 52, 55, 59, 62 }, { 48, 52, 55, 59 }, { 50, 55, 59, 62 }, { 47, 50, 54, 57 } };
    for (int b = 0; b < 12; ++b) s.chord (b * 4, 3.95, ch[b % 4], b < 4 ? 58 : 72);
    s.chord (48, 6, { 52, 55, 59, 64 }, 66);
    return s;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    dir.createDirectory();
    const bool spectral = argc > 2 && juce::String (argv[2]) == "--spectral";
    std::vector<Song (*)()> list;
    if (spectral) list = { sTineBallad, sSuitcase, sReedFunk, sGrand, sFm, sBark, sAmbientArp };
    else          list = { nocturne, neoSoul, shimmerDawn, arpMachine, saloonRag, loFi, ballad };
    for (auto make : list)
    {
        auto s = make();
        render (s, dir);
    }
    return 0;
}
