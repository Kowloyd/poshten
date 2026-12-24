// POSHTEN — Physical Modeling Piano by fiftyONE3
// RenderDemos.cpp : demo snimci kroz pravi plugin (PoshtenProcessor) sa fabričkim presetima.
// Svaki engine sluša svoj MIDI kanal (PHYSICAL 1, SPECTRAL 2, VOLTAGE 3) ili Omni; transport DAW-a se simulira
// (tempo, pozicija) da arpeggiator i sync rade kao u DAW-u. Izlaz: 24-bit WAV, 48 kHz; normalizacija vrha na −1 dBFS.
// Upotreba: poshten_demos <izlazni folder> [--spectral | --duo | --exp]   (--spectral: samo ENGINE 2; --duo: ENGINE 1 + 2; --exp: eksperimentalni)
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
    struct Pb { double beat; int value; int ch; };            // pitch bend (0..16383, 8192 = sredina)
    struct Au { double beat; juce::String id; float plain; }; // automatizacija parametra (kao iz DAW-a)
    std::vector<Pb> bends;
    std::vector<Au> autos;
    void bend (double b, int v, int ch = 1) { bends.push_back ({ b, juce::jlimit (0, 16383, v), ch }); }
    // linearna automatizacija od a do b u koracima od 1/16 takta
    void ramp (const juce::String& id, double b0, double b1, float a, float b)
    {
        const int steps = juce::jmax (1, (int) ((b1 - b0) * 16.0));
        for (int i = 0; i <= steps; ++i) autos.push_back ({ b0 + (b1 - b0) * i / steps, id, a + (b - a) * (float) i / (float) steps });
    }
    void bendRamp (double b0, double b1, double semiFrom, double semiTo, int ch = 1, double range = 24.0)
    {
        const int steps = juce::jmax (1, (int) ((b1 - b0) * 32.0));
        for (int i = 0; i <= steps; ++i)
        {
            const double x = (double) i / steps, smooth = 0.5 - 0.5 * std::cos (x * juce::MathConstants<double>::pi);
            const double st = semiFrom + (semiTo - semiFrom) * smooth;
            bend (b0 + (b1 - b0) * x, (int) std::lround (8192.0 + st / range * 8191.0), ch);
        }
    }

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
    for (auto& b : s.bends) q.push_back ({ (int) (std::max (0.0, b.beat * spb) * kFs), juce::MidiMessage::pitchWheel (b.ch, b.value) });
    std::stable_sort (s.autos.begin(), s.autos.end(), [] (const Song::Au& a, const Song::Au& b) { return a.beat < b.beat; });
    size_t ai = 0;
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
        while (ai < s.autos.size() && s.autos[ai].beat * spb * kFs < pos + n) { set (proc, s.autos[ai].id, s.autos[ai].plain); ++ai; }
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

//==============================================================================
// DUO (ENGINE 1 + ENGINE 2) — PHYSICAL i SPECTRAL zajedno, bez VOLTAGE-a
static void duoSetup (PoshtenProcessor& p, const char* phyPreset, float phyLevel, const char* spcPreset, float spcLevel, bool omni)
{
    set (p, "phy.on", 1); presetByName (p, 0, phyPreset); set (p, "phy.level", phyLevel);
    set (p, "spc.on", 1); presetByName (p, 1, spcPreset); set (p, "spc.level", spcLevel);
    set (p, "vlt.on", 0);
    if (omni) { set (p, "phy.ch", 0); set (p, "spc.ch", 0); }
}

// D1 Dijalog: klavir prati (kanal 1), tine EP pjeva melodiju (kanal 2)
Song dBallad()
{
    Song s; s.file = "D1_Piano_and_Tines_Ballad"; s.bpm = 72; s.tailSec = 6;
    s.setup = [] (PoshtenProcessor& p) { duoSetup (p, "Golden Stage", 0.8f, "Smooth Tines", 0.75f, false); };
    struct C { int bass; std::initializer_list<int> ch; } prog[] {
        { 36, { 52, 55, 60 } }, { 31, { 50, 55, 59 } }, { 33, { 52, 57, 60 } }, { 29, { 53, 57, 60 } },
        { 36, { 52, 55, 60 } }, { 28, { 52, 55, 59 } }, { 29, { 53, 57, 60 } }, { 31, { 50, 53, 59 } },
        { 33, { 52, 57, 60 } }, { 29, { 53, 57, 60 } }, { 31, { 50, 55, 59 } }, { 36, { 52, 55, 60 } } };
    for (int b = 0; b < 12; ++b)
    {
        const double t = b * 4.0;
        s.n (t, 3.8, prog[b].bass, 74); s.n (t, 3.8, prog[b].bass + 12, 60);
        s.chord (t + 1, 0.9, prog[b].ch, 54); s.chord (t + 2, 0.9, prog[b].ch, 50); s.chord (t + 3, 0.9, prog[b].ch, 52);
        s.pedal (t - 0.04, false); s.pedal (t + 0.06, true);
    }
    struct M { double b, l; int n; } mel[] {
        { 0, 1.5, 76 }, { 1.5, .5, 74 }, { 2, 2, 72 }, { 4, 1, 74 }, { 5, 1, 71 }, { 6, 2, 67 },
        { 8, 1.5, 72 }, { 9.5, .5, 74 }, { 10, 1, 76 }, { 11, 1, 77 }, { 12, 3, 76 },
        { 16, 1, 79 }, { 17, 1, 76 }, { 18, 2, 72 }, { 20, 1.5, 71 }, { 21.5, .5, 72 }, { 22, 2, 74 },
        { 24, 1, 77 }, { 25, 1, 76 }, { 26, 1, 74 }, { 27, 1, 72 }, { 28, 3, 74 },
        { 32, 1.5, 76 }, { 33.5, .5, 77 }, { 34, 2, 79 }, { 36, 1, 77 }, { 37, 1, 76 }, { 38, 2, 74 },
        { 40, 1, 72 }, { 41, 1, 74 }, { 42, 1.5, 71 }, { 43.5, .5, 72 }, { 44, 4, 72 } };
    for (auto& m : mel) s.n (m.b, m.l, m.n, 80, 2);
    s.chord (48, 5, { 24, 36, 48, 52, 55, 60 }, 66, 1, 0.05); s.pedal (53, false);
    return s;
}

// D2 Sloj: oba engine-a sviraju iste note (klavir + electric grand, klasični sloj 80-ih)
Song dLayer()
{
    Song s; s.file = "D2_Layered_Piano_and_Electric_Grand"; s.bpm = 96;
    s.setup = [] (PoshtenProcessor& p) { duoSetup (p, "Bright Pop", 0.8f, "Shimmering Grand", 0.55f, true); };
    const std::initializer_list<int> ch[4] { { 55, 60, 64 }, { 55, 59, 62 }, { 57, 60, 64 }, { 57, 60, 65 } };
    const int bass[4] { 36, 43, 45, 41 };
    for (int b = 0; b < 16; ++b)
    {
        const double t = b * 4.0;
        s.n (t, 1.9, bass[b % 4], 86); s.n (t, 1.9, bass[b % 4] + 12, 70);
        s.n (t + 2, 1.4, bass[b % 4] + 7, 70); s.n (t + 3.5, 0.45, bass[b % 4] + 12, 62);
        const double hits[] { 0, 1, 1.5, 2.5, 3 };
        for (int i = 0; i < 5; ++i) s.chord (t + hits[i], i == 0 ? 0.9 : 0.42, ch[b % 4], i == 0 ? 74 : 58);
    }
    const int mel[] { 76, 74, 72, 74, 79, 76, 72, 71, 72, 74, 76, 77, 79, 81, 79, 76 };
    for (int i = 0; i < 16; ++i) { s.n (32 + i * 2, 1.2, mel[i], 88); if (i % 2) s.n (32 + i * 2 + 1.25, 0.6, mel[i] - 3, 70); }
    s.chord (64, 3.5, { 36, 48, 55, 60, 64, 72 }, 90, 1, 0.02);
    return s;
}

// D3 Podijeljena klavijatura: PHYSICAL walking bas (kanal 1), SPECTRAL comping i solo (kanal 2), swing
Song dJazz()
{
    Song s; s.file = "D3_Split_Jazz_Walking_Piano_and_Mellow_Tines"; s.bpm = 128;
    s.setup = [] (PoshtenProcessor& p) { duoSetup (p, "Close Studio", 0.85f, "Mellow Tines", 0.8f, false); };
    // Cm7 F7 Bbmaj7 Ebmaj7 Am7b5 D7 Gm7 G7 (×2)
    const std::initializer_list<int> ch[8] { { 58, 63, 67, 70 }, { 57, 63, 65, 69 }, { 57, 62, 65, 69 }, { 55, 62, 67, 70 },
                                             { 55, 60, 63, 67 }, { 54, 60, 62, 66 }, { 53, 58, 62, 65 }, { 53, 59, 62, 65 } };
    const int walk[8][4] { { 36, 39, 43, 40 }, { 41, 45, 48, 45 }, { 46, 45, 43, 41 }, { 39, 43, 46, 44 },
                           { 45, 48, 51, 49 }, { 38, 42, 45, 44 }, { 43, 46, 50, 48 }, { 43, 47, 50, 49 } };
    auto sw = [] (double b) { return std::floor (b) + ((b - std::floor (b)) > 0.4 ? 0.66 : 0.0); };
    for (int r = 0; r < 2; ++r)
        for (int b = 0; b < 8; ++b)
        {
            const double t = (r * 8 + b) * 4.0;
            for (int k = 0; k < 4; ++k) s.n (t + k, 0.9, walk[b][k], k == 0 ? 92 : 78, 1);
            s.chord (t + sw (1.5), 0.5, ch[b], 62, 2); s.chord (t + sw (3.5), 1.0, ch[b], 58, 2);
            if (r == 0) s.chord (t, 0.8, ch[b], 66, 2);
        }
    const int solo[] { 70, 72, 74, 75, 77, 75, 74, 72, 70, 69, 67, 69, 70, 74, 77, 81, 79, 77, 75, 74, 72, 70, 69, 67, 66, 67, 69, 70, 72, 74, 72, 70 };
    for (int i = 0; i < 32; ++i) s.n (32 + sw (i * 0.5 + (i / 8) * 0.0) + (i / 8) * 4.0 - (i / 8) * 4.0, 0.45, solo[i], i % 2 ? 72 : 88, 2);
    s.n (64, 3, 34, 90, 1); s.chord (64, 3, { 57, 62, 65, 69 }, 66, 2);
    return s;
}

// D4 Filc i staklo: mekan klavir razlaže akorde (kanal 1), FM EP drži akorde i zvonku melodiju (kanal 2)
Song dFeltGlass()
{
    Song s; s.file = "D4_Felt_Piano_and_Glass_EP"; s.bpm = 66; s.tailSec = 7;
    s.setup = [] (PoshtenProcessor& p) { duoSetup (p, "Lullaby Felt", 0.9f, "Glassy Digital EP", 0.5f, false); };
    struct C { int root; std::initializer_list<int> ch; } prog[] {
        { 38, { 62, 66, 69 } }, { 35, { 59, 62, 66 } }, { 31, { 59, 62, 67 } }, { 33, { 57, 61, 64 } },
        { 38, { 62, 66, 69 } }, { 35, { 59, 62, 66 } }, { 31, { 59, 62, 67 } }, { 33, { 57, 61, 64 } } };
    for (int b = 0; b < 8; ++b)
    {
        const double t = b * 4.0; const int r = prog[b].root;
        const int arp[8] { r, r + 7, r + 12, r + 16, r + 19, r + 16, r + 12, r + 7 };
        for (int i = 0; i < 8; ++i) s.n (t + i * 0.5, 0.9, arp[i], i == 0 ? 60 : 44, 1);
        s.pedal (t - 0.04, false); s.pedal (t + 0.06, true);
        if (b >= 2) s.chord (t, 3.9, prog[b].ch, 46, 2, 0.04);
    }
    struct M { double b, l; int n; } mel[] { { 8, 2, 78 }, { 10, 2, 81 }, { 12, 3, 83 }, { 16, 2, 81 }, { 18, 1, 78 }, { 19, 1, 76 }, { 20, 3, 74 },
                                             { 24, 2, 76 }, { 26, 2, 78 }, { 28, 4, 76 } };
    for (auto& m : mel) s.n (m.b, m.l, m.n, 70, 2);
    s.chord (32, 6, { 26, 38, 50, 57, 62, 66 }, 58, 1, 0.08); s.chord (32, 6, { 62, 66, 69, 74 }, 50, 2, 0.05); s.pedal (38, false);
    return s;
}

// D5 Pitanje i odgovor (gospel): klavir svira akorde i bas (kanal 1), reed EP odgovara (kanal 2)
Song dGospel()
{
    Song s; s.file = "D5_Gospel_Call_and_Response"; s.bpm = 80;
    s.setup = [] (PoshtenProcessor& p) { duoSetup (p, "Punchy Upright", 0.8f, "Soulful Classroom", 0.75f, false); };
    struct C { int bass; std::initializer_list<int> ch; } prog[] {
        { 36, { 55, 60, 64, 67 } }, { 41, { 57, 60, 65, 69 } }, { 36, { 55, 60, 64, 67 } }, { 43, { 55, 59, 62, 65 } },
        { 45, { 57, 60, 64, 67 } }, { 41, { 57, 60, 65, 69 } }, { 43, { 55, 59, 62, 65 } }, { 36, { 55, 60, 64, 67 } },
        { 41, { 57, 60, 65, 69 } }, { 42, { 57, 60, 63, 69 } }, { 43, { 55, 59, 62, 67 } }, { 36, { 55, 60, 64, 67 } } };
    for (int b = 0; b < 12; ++b)
    {
        const double t = b * 4.0;
        s.n (t, 1.4, prog[b].bass, 92); s.n (t, 1.4, prog[b].bass - 12, 76);
        s.chord (t, 1.4, prog[b].ch, 80, 1, 0.01); s.chord (t + 1.5, 0.4, prog[b].ch, 60); s.chord (t + 2, 0.9, prog[b].ch, 74);
        s.n (t + 2.5, 0.4, prog[b].bass + 7, 70);
        s.pedal (t - 0.04, false); s.pedal (t + 0.06, true);
    }
    // odgovori reed EP-a u drugoj polovini takta
    const int resp[12][3] { { 76, 79, 81 }, { 81, 77, 76 }, { 72, 76, 79 }, { 79, 77, 74 }, { 76, 79, 84 }, { 81, 79, 77 },
                            { 74, 77, 79 }, { 79, 76, 72 }, { 77, 81, 84 }, { 84, 81, 78 }, { 79, 77, 74 }, { 76, 0, 0 } };
    for (int b = 0; b < 12; ++b)
        for (int i = 0; i < 3; ++i)
            if (resp[b][i]) s.n (b * 4 + 2.5 + i * 0.5, i == 2 ? 0.9 : 0.4, resp[b][i], i == 0 ? 92 : 80, 2);
    s.chord (48, 4, { 24, 36, 55, 60, 64, 67, 72 }, 92, 1, 0.03); s.n (48, 3.5, 84, 90, 2); s.pedal (52, false);
    return s;
}

// D6 Arpeggio iz snova: SPECTRAL arpeggiator (kanal 2) ispod sporih akorda i melodije PHYSICAL katedrale (kanal 1)
Song dDreamArp()
{
    Song s; s.file = "D6_Dream_Arp_Tines_and_Cathedral_Piano"; s.bpm = 100; s.tailSec = 7;
    s.setup = [] (PoshtenProcessor& p)
    {
        duoSetup (p, "Distant Cathedral", 0.8f, "Aurora Tines", 0.55f, false);
        set (p, "spc.arpOn", 1); set (p, "spc.arpMode", 2); set (p, "spc.arpRange", 2); set (p, "spc.arpDiv", 1); set (p, "spc.arpSync", 1); set (p, "spc.arpGate", 0.6f);
    };
    const std::initializer_list<int> arp[4] { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 59, 62 }, { 52, 55, 59 } };
    const int roots[4] { 33, 29, 31, 28 };
    for (int b = 0; b < 12; ++b)
    {
        const double t = b * 4.0;
        s.chord (t, 3.95, arp[b % 4], 66, 2);
        if (b >= 2) { s.n (t, 3.8, roots[b % 4], 70, 1); s.n (t, 3.8, roots[b % 4] + 12, 58, 1); }
        s.pedal (t - 0.04, false); s.pedal (t + 0.06, true);
    }
    struct M { double b, l; int n; } mel[] { { 16, 3, 76 }, { 19, 1, 74 }, { 20, 4, 72 }, { 24, 2, 71 }, { 26, 2, 72 }, { 28, 4, 74 },
                                             { 32, 3, 76 }, { 35, 1, 79 }, { 36, 4, 77 }, { 40, 2, 76 }, { 42, 2, 74 }, { 44, 4, 76 } };
    for (auto& m : mel) s.n (m.b, m.l, m.n, 76, 1);
    s.chord (48, 6, { 57, 60, 64 }, 60, 2); s.chord (48, 6, { 33, 45, 57, 64, 69 }, 62, 1, 0.06); s.pedal (54, false);
    return s;
}

//==============================================================================
// EKSPERIMENTALNI — fizički model i oscilatori izvan "normalnih" vrijednosti, automatizacija i pitch bend kao u DAW-u
static void phyOnly (PoshtenProcessor& p, const char* preset) { set (p, "phy.on", 1); set (p, "phy.ch", 0); presetByName (p, 0, preset); }

// X1 Pripremljeni klavir: krajnja inharmoničnost, tvrdi čekići, istrošene i raštimovane žice → gamelan / Cage
Song xPrepared()
{
    Song s; s.file = "X1_Prepared_Piano_Gamelan"; s.bpm = 112; s.tailSec = 6;
    s.setup = [] (PoshtenProcessor& p)
    {
        phyOnly (p, "Punchy Upright");
        set (p, "phy.inharm", 1.0f); set (p, "phy.hammer", 0.95f); set (p, "phy.strings", 0.15f); set (p, "phy.detune", 0.85f);
        set (p, "phy.imperfection", 1.0f); set (p, "phy.mechanics", 0.7f); set (p, "phy.harmonics", 40.0f); set (p, "phy.damper", 0.2f);
        set (p, "phy.sympathetic", 0.9f); set (p, "phy.reverbMode", 1); set (p, "phy.reverbMix", 0.35f);
    };
    // pelog-slična skala; 5 protiv 4 (poliritam), donji gong svaka 4 takta
    const int scale[] { 60, 61, 63, 67, 68, 72, 73, 75, 79, 80 };
    juce::Random r (7);
    for (int i = 0; i < 128; ++i)
    {
        const double t = i * 0.5;
        if (i % 5 == 0 || i % 5 == 3) s.n (t, 0.4, scale[(i * 3) % 10], 96);
        if (i % 4 == 2) s.n (t, 0.3, scale[(i / 4) % 6] - 12, 70);
        if (i % 7 == 0) s.n (t + 0.25, 0.25, scale[r.nextInt (10)] + 12, 60);
        if (i % 32 == 0) { s.n (t, 6, 36, 110); s.n (t, 6, 43, 90); }
    }
    s.chord (64, 5, { 36, 43, 60, 63, 67, 72 }, 104);
    return s;
}

// X2 Gravitacija: PHYSICAL + VOLTAGE shimmer, pitch bend do ±24 polutona (glissando dvije oktave)
Song xGravity()
{
    Song s; s.file = "X2_Gravity_Pitch_Bend_24"; s.bpm = 70; s.tailSec = 9;
    s.setup = [] (PoshtenProcessor& p)
    {
        phyOnly (p, "Distant Cathedral"); set (p, "phy.level", 0.8f);
        set (p, "vlt.on", 1); set (p, "vlt.ch", 0); presetByName (p, 2, "Celestial Choir"); set (p, "vlt.level", 0.55f);
        set (p, "glb.pbRange", 24);
    };
    const std::initializer_list<int> ch[4] { { 45, 57, 64, 69, 72 }, { 41, 53, 60, 65, 69 }, { 43, 55, 62, 67, 71 }, { 40, 52, 59, 64, 67 } };
    for (int b = 0; b < 8; ++b) { s.chord (b * 4, 3.9, ch[b % 4], 72, 1, 0.08); s.pedal (b * 4 - 0.05, false); s.pedal (b * 4 + 0.05, true); }
    s.bendRamp (6, 8, 0, -12);  s.bendRamp (8, 9, -12, 0);     // akord tone oktavu i vraća se
    s.bendRamp (14, 16, 0, 7);  s.bendRamp (16, 17, 7, 0);
    s.bendRamp (22, 24, 0, -24); s.bendRamp (24, 26, -24, 24); s.bendRamp (26, 28, 24, 0);
    s.chord (32, 6, { 33, 45, 57, 64, 69, 76 }, 80, 1, 0.1);
    s.bendRamp (34, 39, 0, -24);
    s.pedal (39, false);
    return s;
}

// X3 Poliritmička mašina: tri arpeggiatora (1/8T, 1/16, 1/8D) na istim akordima — fazno pomjeranje
Song xPolymeter()
{
    Song s; s.file = "X3_Polymeter_Three_Arpeggiators"; s.bpm = 104; s.tailSec = 6;
    s.setup = [] (PoshtenProcessor& p)
    {
        set (p, "phy.on", 1); presetByName (p, 0, "Bright Pop"); set (p, "phy.level", 0.6f);
        set (p, "phy.arpOn", 1); set (p, "phy.arpMode", 0); set (p, "phy.arpRange", 2); set (p, "phy.arpDiv", 2); set (p, "phy.arpSync", 1); set (p, "phy.arpGate", 0.5f);
        set (p, "spc.on", 1); presetByName (p, 1, "Glassy Digital EP"); set (p, "spc.level", 0.6f);
        set (p, "spc.arpOn", 1); set (p, "spc.arpMode", 3); set (p, "spc.arpRange", 3); set (p, "spc.arpDiv", 3); set (p, "spc.arpSync", 1); set (p, "spc.arpGate", 0.35f);
        set (p, "vlt.on", 1); presetByName (p, 2, "Bouncy Keys"); set (p, "vlt.level", 0.5f);
        set (p, "vlt.arpOn", 1); set (p, "vlt.arpMode", 1); set (p, "vlt.arpRange", 1); set (p, "vlt.arpDiv", 7); set (p, "vlt.arpSync", 1); set (p, "vlt.arpGate", 0.7f);
        set (p, "phy.ch", 0); set (p, "spc.ch", 0); set (p, "vlt.ch", 0);
        set (p, "phy.keyHi", 59); set (p, "vlt.keyLo", 60); // PHYSICAL dobija lijevu ruku, VOLTAGE desnu, SPECTRAL sve
    };
    const std::initializer_list<int> ch[4] { { 40, 47, 64, 67, 71 }, { 36, 43, 64, 67, 72 }, { 38, 45, 62, 66, 69 }, { 35, 42, 62, 66, 71 } };
    for (int b = 0; b < 12; ++b) s.chord (b * 4, 3.98, ch[b % 4], 64 + (b % 4) * 6);
    s.chord (48, 4, { 40, 47, 64, 67, 71, 76 }, 70);
    return s;
}

// X4 Ring Mod Drone: VOLTAGE sync + FM + ring, rezonantni filter se sporo otvara, shimmer +19 sa velikim feedbackom
Song xRingDrone()
{
    Song s; s.file = "X4_Ring_Mod_FM_Drone_Shimmer"; s.bpm = 60; s.tailSec = 10;
    s.setup = [] (PoshtenProcessor& p)
    {
        set (p, "vlt.on", 1); set (p, "vlt.ch", 0); presetByName (p, 2, "Round Low"); set (p, "vlt.level", 0.7f);
        set (p, "vlt.oA.Wave", 2); set (p, "vlt.oB.Wave", 3); set (p, "vlt.oB.Semi", 7); set (p, "vlt.oB.Fine", 13.0f); set (p, "vlt.oA.Drift", 0.6f); set (p, "vlt.oB.Drift", 0.6f);
        set (p, "vlt.sync", 1); set (p, "vlt.fm", 0.35f); set (p, "vlt.ring", 0.55f);
        for (const char* o : { "vlt.oA.", "vlt.oB." })
        {
            const juce::String O (o);
            set (p, O + "Cutoff", 180.0f); set (p, O + "Reso", 0.78f); set (p, O + "Drive", 0.5f); set (p, O + "Level", 0.7f);
            set (p, O + "FltEnv", 0.0f); set (p, O + "Key", 0.3f);
        }
        set (p, "vlt.A", 2.5f); set (p, "vlt.S", 1.0f); set (p, "vlt.R", 6.0f);
        set (p, "vlt.shOn", 1); set (p, "vlt.shPitch", 4); set (p, "vlt.shFb", 0.8f); set (p, "vlt.shPitchFb", 0.6f); set (p, "vlt.shSize", 1.0f); set (p, "vlt.shDecay", 20.0f); set (p, "vlt.shMix", 0.45f);
        set (p, "glb.modTarget", 2); set (p, "glb.modDepth", 0.6f);
    };
    s.n (0, 40, 33, 100); s.n (8, 32, 40, 80); s.n (16, 24, 45, 70); s.n (24, 16, 52, 60); s.n (28, 12, 57, 55);
    s.ramp ("vlt.oA.Cutoff", 0, 30, 180.0f, 5200.0f); s.ramp ("vlt.oB.Cutoff", 4, 34, 160.0f, 7500.0f);
    s.ramp ("vlt.ring", 12, 32, 0.55f, 0.95f); s.ramp ("vlt.fm", 16, 34, 0.35f, 0.8f);
    s.ramp ("vlt.oA.Cutoff", 30, 40, 5200.0f, 220.0f); s.ramp ("vlt.oB.Cutoff", 34, 40, 7500.0f, 200.0f);
    for (int i = 0; i <= 40; ++i) s.ccs.push_back ({ i * 1.0, 1, (int) (64 + 63 * std::sin (i * 0.4)), 1 });
    return s;
}

// X5 Metamorfoza: jedna melodija na PHYSICAL dok se instrument pretvara — klavir → staro zvono → duh u katedrali
Song xMorph()
{
    Song s; s.file = "X5_Metamorphosis_Piano_to_Bell"; s.bpm = 76; s.tailSec = 9;
    s.setup = [] (PoshtenProcessor& p)
    {
        phyOnly (p, "Golden Stage");
        set (p, "phy.inharm", 0.1f); set (p, "phy.harmonics", 512.0f); set (p, "phy.reverbMode", 2); set (p, "phy.reverbMix", 0.1f);
    };
    struct M { double b, l; int n; } mel[] { { 0, 1, 69 }, { 1, 1, 72 }, { 2, 2, 76 }, { 4, 1, 74 }, { 5, 1, 72 }, { 6, 2, 71 },
        { 8, 1, 69 }, { 9, 1, 72 }, { 10, 2, 77 }, { 12, 1, 76 }, { 13, 1, 74 }, { 14, 2, 72 } };
    for (int r = 0; r < 3; ++r)
    {
        for (auto& m : mel) s.n (r * 16 + m.b, m.l + 0.5, m.n + (r == 2 ? 12 : 0), 82);
        for (int b = 0; b < 4; ++b) { static const int lo[4] { 45, 41, 43, 40 }; s.n (r * 16 + b * 4, 3.8, lo[b], 66); s.n (r * 16 + b * 4, 3.8, lo[b] + 12, 54); }
    }
    s.ramp ("phy.inharm", 12, 40, 0.1f, 1.0f);
    s.ramp ("phy.harmonics", 16, 40, 512.0f, 6.0f);
    s.ramp ("phy.age", 20, 44, 0.0f, 1.0f);
    s.ramp ("phy.detune", 24, 44, 0.1f, 0.9f);
    s.ramp ("phy.reverbMix", 24, 48, 0.1f, 0.9f);
    s.n (48, 8, 81, 90); s.n (48, 8, 45, 70);
    return s;
}

// X6 Klasteri i rezonanca: Cowell — klasteri podlakticom, tihe tipke drže prigušivače podignute, simpatičke žice odgovaraju
Song xClusters()
{
    Song s; s.file = "X6_Clusters_and_Sympathetic_Resonance"; s.bpm = 90; s.tailSec = 10;
    s.setup = [] (PoshtenProcessor& p)
    {
        phyOnly (p, "Golden Stage");
        set (p, "phy.sympathetic", 1.0f); set (p, "phy.soundboard", 1.0f); set (p, "phy.reverbMode", 2); set (p, "phy.reverbMix", 0.45f); set (p, "phy.mechanics", 0.8f);
    };
    // tiho pritisnuti akord u sredini ostaje držan cijelo vrijeme (vel 1 = prigušivači podignuti, bez udara)
    for (int n : { 55, 60, 62, 67, 69, 74 }) s.n (0, 44, n, 1);
    for (int k = 0; k < 6; ++k)
    {
        const double t = 2 + k * 6;
        std::vector<int> cl; for (int n = 24 + k * 2; n < 40 + k * 2; ++n) cl.push_back (n);
        for (size_t i = 0; i < cl.size(); ++i) s.n (t + i * 0.004, 0.25, cl[i], 120);           // kratak, jak klaster: odzvanjaju samo podignute žice
        for (int i = 0; i < 12; ++i) s.n (t + 2 + i * 0.125, 0.11, (i % 2 ? 96 : 95) + (k % 3), 70 - i * 3); // visoki tremolo
    }
    s.pedal (38, true);
    for (int n = 21; n < 60; ++n) s.n (40 + (n - 21) * 0.01, 0.4, n, 126);
    s.pedal (48, false);
    return s;
}

// X7 Mikrotonalni duo: nestabilan štim PHYSICAL-a protiv VOLTAGE oscilatora razdešenih ±40 centi → spore i brze talasaste smetnje
Song xMicrotonal()
{
    Song s; s.file = "X7_Microtonal_Beating_Duo"; s.bpm = 58; s.tailSec = 8;
    s.setup = [] (PoshtenProcessor& p)
    {
        set (p, "phy.on", 1); presetByName (p, 0, "Hushed Keys"); set (p, "phy.tuning", 0.0f); set (p, "phy.detune", 1.0f); set (p, "phy.age", 0.8f); set (p, "phy.level", 0.85f);
        set (p, "vlt.on", 1); presetByName (p, 2, "Silk Strings"); set (p, "vlt.level", 0.45f);
        set (p, "vlt.oA.Wave", 0); set (p, "vlt.oB.Wave", 1); set (p, "vlt.oA.Fine", -40.0f); set (p, "vlt.oB.Fine", 40.0f); set (p, "vlt.oB.Semi", 0);
        set (p, "phy.ch", 0); set (p, "vlt.ch", 0);
    };
    const int notes[] { 57, 64, 60, 69, 62, 67, 59, 65 };
    for (int i = 0; i < 8; ++i) { s.n (i * 4, 3.9, notes[i], 70); s.n (i * 4 + 0.5, 3.4, notes[i] - 12, 56); if (i % 2) s.n (i * 4 + 2, 1.9, notes[i] + 7, 60); }
    s.ramp ("vlt.oB.Fine", 16, 32, 40.0f, 3.0f); s.ramp ("vlt.oA.Fine", 16, 32, -40.0f, -3.0f);
    s.chord (32, 7, { 45, 52, 57, 64 }, 72, 1, 0.1);
    return s;
}

// X8 Industrijski tine: SPECTRAL sa maksimalnim preamp drive-om, bark-om, ubrzanim phaserom i kompresijom; inharmonični rastegnuti parcijali
Song xIndustrial()
{
    Song s; s.file = "X8_Industrial_Overdriven_Tines"; s.bpm = 96; s.tailSec = 5;
    s.setup = [] (PoshtenProcessor& p)
    {
        spcOnly (p, "Barking Tines");
        set (p, "spc.drive", 1.0f); set (p, "spc.driveAsym", 0.8f); set (p, "spc.bark", 1.0f); set (p, "spc.comp", 0.9f);
        set (p, "spc.stretch", 1.0f); set (p, "spc.bell", 0.9f); set (p, "spc.bellRatio", 1.41f); set (p, "spc.evenOdd", -0.8f);
        set (p, "spc.modType", 4); set (p, "spc.modRate", 7.0f); set (p, "spc.modDepth", 0.9f); set (p, "spc.space", 0.5f);
        set (p, "glb.pbRange", 12);
    };
    for (int b = 0; b < 12; ++b)
        for (int k = 0; k < 16; ++k)
            if ((0b1011010010110110 >> k) & 1) s.n (b * 4 + k * 0.25, 0.2, (k % 3 ? 40 : 52) + (b >= 8 ? 5 : 0), k % 4 == 0 ? 124 : 96);
    for (int b = 4; b < 12; ++b) { s.chord (b * 4 + 1.5, 0.8, { 64, 70, 75 }, 118); s.chord (b * 4 + 3.25, 0.5, { 63, 69, 74 }, 110); }
    s.ramp ("spc.modRate", 16, 40, 7.0f, 0.4f);
    s.bendRamp (44, 47.5, 0, -12, 1, 12.0);
    s.chord (48, 3, { 28, 40, 47, 52, 58 }, 127);
    return s;
}

//==============================================================================
// "Right Place Keys" — Prophet-5 stil (Kid A): dva saw-a razdešena i raširena L/R, zatvoren ladder filter, kratka filter anvelopa
void rightPlacePatch (PoshtenProcessor& p)
{
    set (p, "phy.on", 0); set (p, "spc.on", 0);
    set (p, "phy.arpOn", 0); set (p, "spc.arpOn", 0); set (p, "vlt.arpOn", 0);
    set (p, "vlt.on", 1); set (p, "vlt.ch", 0); set (p, "vlt.level", 0.8f); set (p, "vlt.trans", 0);
    set (p, "vlt.sync", 0); set (p, "vlt.fm", 0.0f); set (p, "vlt.ring", 0.0f); set (p, "vlt.shOn", 0);
    const float fine[2] { -4.0f, 4.5f }, pan[2] { -0.75f, 0.75f }, drift[2] { 0.25f, 0.3f };
    for (int o = 0; o < 2; ++o)
    {
        const juce::String O (o == 0 ? "vlt.oA." : "vlt.oB.");
        set (p, O + "Wave", 2); set (p, O + "Level", 0.7f); set (p, O + "Oct", 0); set (p, O + "Semi", 0);
        set (p, O + "Fine", fine[o]); set (p, O + "Shape", 0.0f); set (p, O + "Drift", drift[o]); set (p, O + "Pan", pan[o]);
        set (p, O + "Cutoff", 850.0f); set (p, O + "Reso", 0.15f); set (p, O + "FltEnv", 0.35f); set (p, O + "Key", 0.5f); set (p, O + "Drive", 0.15f);
        set (p, O + "FA", 0.002f); set (p, O + "FD", 1.6f); set (p, O + "FS", 0.25f); set (p, O + "FR", 0.5f);
    }
    set (p, "vlt.A", 0.003f); set (p, "vlt.D", 2.8f); set (p, "vlt.S", 0.35f); set (p, "vlt.R", 0.45f);
    set (p, "glb.modTarget", 0); set (p, "glb.modDepth", 0.3f);   // mod wheel = blagi vibrato (kao na Prophet-u)
    set (p, "glb.pbRange", 2);
}


// originalni riff u 7/8 (2+2+3 osmine) sa "Right Place Keys": pulsirajući akordi, bas ton se pomjera, filter se otvara
Song rightPlaceRiff()
{
    Song s; s.file = "Right_Place_Keys_Original_Riff_7-8"; s.bpm = 100; s.tailSec = 5;
    s.setup = [] (PoshtenProcessor& p) { rightPlacePatch (p); };
    // akordi (originalni): Fmaj9, G6/B, Am(add9), Em7/G — gornji glasovi ostaju, bas se kreće
    const std::vector<int> ch[4] { { 41, 57, 60, 64, 67 }, { 47, 55, 59, 62, 64 }, { 45, 57, 59, 60, 64 }, { 43, 55, 59, 62, 64 } };
    const double bar = 3.5;                               // 7 osmina = 3.5 četvrtine
    const double hits[] { 0.0, 1.0, 2.0, 2.5 };           // 2+2+3 + sinkopa
    const double lens[] { 0.9, 0.9, 0.45, 0.9 };
    int b = 0;
    for (; b < 16; ++b)
    {
        const double t = b * bar; const auto& c = ch[(b / 2) % 4];
        for (int h = 0; h < 4; ++h)
        {
            const int vel = h == 0 ? 92 : (h == 3 ? 80 : 70);
            for (size_t i = 0; i < c.size(); ++i)
                if (i == 0 ? h == 0 : true) s.n (t + hits[h] + i * 0.006, i == 0 ? bar - 0.1 : lens[h], c[i], i == 0 ? 86 : vel);
        }
        if (b >= 8 && b % 2 == 1) s.n (t + 3.0, 0.4, c.back() + 5, 64); // mali gornji odgovor u drugoj polovini
    }
    s.chord (b * bar, 6, { 41, 53, 57, 60, 64, 67 }, 88);
    s.ramp ("vlt.oA.Cutoff", 4 * bar, 14 * bar, 850.0f, 3600.0f);
    s.ramp ("vlt.oB.Cutoff", 4 * bar, 14 * bar, 850.0f, 3600.0f);
    s.ramp ("vlt.oA.Cutoff", 14 * bar, 17 * bar, 3600.0f, 1100.0f);
    s.ramp ("vlt.oB.Cutoff", 14 * bar, 17 * bar, 3600.0f, 1100.0f);
    return s;
}


// sinkopirani akordi po želji korisnika: C-dur ×3, Des-dur ×3, Es-dur ×3 (udari na 1, "i" posle 2, 4), krug se ponavlja
Song rightPlaceSync()
{
    Song s; s.file = "Right_Place_Keys_Syncopated_C_Db_Eb"; s.bpm = 104; s.tailSec = 5;
    s.setup = [] (PoshtenProcessor& p) { rightPlacePatch (p); };
    const std::vector<int> ch[3] { { 36, 48, 52, 55, 60 }, { 37, 49, 53, 56, 61 }, { 39, 51, 55, 58, 63 } };
    const double hits[3] { 0.0, 1.5, 3.0 }, lens[3] { 1.3, 1.3, 0.85 };
    const int vels[3] { 90, 78, 84 };
    const int cycles = 6;
    for (int c = 0; c < cycles; ++c)
        for (int k = 0; k < 3; ++k)
        {
            const double bar = (c * 3 + k) * 4.0;
            for (int h = 0; h < 3; ++h)
                for (size_t i = 0; i < ch[k].size(); ++i)
                    s.n (bar + hits[h] + i * 0.005, i == 0 && h == 0 ? 3.9 : lens[h], ch[k][i], vels[h] - (i == 0 ? 4 : 0));
        }
    const double end = cycles * 12.0;
    for (int n : { 36, 48, 52, 55, 60, 64 }) s.n (end, 6, n, 88);
    s.ramp ("vlt.oA.Cutoff", 12, end - 12, 850.0f, 3800.0f);
    s.ramp ("vlt.oB.Cutoff", 12, end - 12, 850.0f, 3800.0f);
    s.ramp ("vlt.oA.Cutoff", end - 12, end, 3800.0f, 1200.0f);
    s.ramp ("vlt.oB.Cutoff", end - 12, end, 3800.0f, 1200.0f);
    return s;
}

Song rightPlaceDemo()
{
    Song s; s.file = "Right_Place_Keys_Preset_Demo"; s.bpm = 84; s.tailSec = 4;
    s.setup = [] (PoshtenProcessor& p) { rightPlacePatch (p); };
    // generička progresija (ne melodija pjesme): prvo zatvoren zvuk, zatim automatizacija Cutoff-a otvara filter (kao u DAW-u)
    const std::initializer_list<int> ch[4] { { 45, 57, 60, 64, 67 }, { 41, 57, 60, 65, 69 }, { 38, 53, 57, 60, 64 }, { 40, 52, 56, 59, 62 } };
    for (int b = 0; b < 8; ++b)
    {
        s.chord (b * 4, 1.8, ch[b % 4], 84, 1, 0.012);
        s.chord (b * 4 + 2, 1.6, ch[b % 4], 72, 1, 0.012);
    }
    s.chord (32, 6, { 45, 57, 60, 64, 67, 72 }, 86);
    s.ramp ("vlt.oA.Cutoff", 16, 32, 850.0f, 3800.0f); s.ramp ("vlt.oB.Cutoff", 16, 32, 850.0f, 3800.0f);
    return s;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : juce::File::getCurrentWorkingDirectory();
    dir.createDirectory();
    const bool spectral = argc > 2 && juce::String (argv[2]) == "--spectral";
    const bool duo = argc > 2 && juce::String (argv[2]) == "--duo";
    const bool exper = argc > 2 && juce::String (argv[2]) == "--exp";
    if (argc > 2 && juce::String (argv[2]) == "--rightplace")
    {
        // preset fajlovi (.poshten) kroz pravi UserPresetManager + demo snimak
        const juce::File& out = dir;
        PoshtenProcessor p;
        p.prepareToPlay (kFs, 512);
        rightPlacePatch (p);
        p.setEnginePresetName (0, "Off", -1); p.setEnginePresetName (1, "Off", -1); p.setEnginePresetName (2, "Right Place Keys", -1);
        p.userPresets.setRootFolder (out.getChildFile ("Presets"));
        auto r1 = p.userPresets.save (poshten::kScopeFull, "Right Place Keys", "Keys", true);
        auto r2 = p.userPresets.save (poshten::kScopeVoltage, "Right Place Keys", "Keys", true);
        // varijanta sa otvorenim filterom (zvuk iz kasnijeg dijela pjesme)
        for (const char* O : { "vlt.oA.", "vlt.oB." }) { set (p, juce::String (O) + "Cutoff", 3200.0f); set (p, juce::String (O) + "FltEnv", 0.2f); }
        p.setEnginePresetName (2, "Right Place Keys Open", -1);
        if (! p.userPresets.save (poshten::kScopeFull, "Right Place Keys Open", "Keys", true).wasOk()
            || ! p.userPresets.save (poshten::kScopeVoltage, "Right Place Keys Open", "Keys", true).wasOk()) r2 = juce::Result::fail ("Open");
        rightPlacePatch (p); p.setEnginePresetName (2, "Right Place Keys", -1);
        std::printf ("FULL: %s | VOLTAGE: %s\n", r1.wasOk() ? "OK" : r1.getErrorMessage().toRawUTF8(), r2.wasOk() ? "OK" : r2.getErrorMessage().toRawUTF8());
        // provjera: učitaj FULL preset u svjež plugin i uporedi sve parametre
        {
            PoshtenProcessor q; q.prepareToPlay (kFs, 512);
            auto lr = q.userPresets.load (out.getChildFile ("Presets/Full/Right Place Keys.poshten"));
            int diff = 0;
            for (int i = 0; i < p.getParameters().size(); ++i)
                if (std::abs (p.getParameters()[i]->getValue() - q.getParameters()[i]->getValue()) > 1.0e-5f) ++diff;
            std::printf ("ucitavanje: %s, razlicitih parametara: %d od %d\n", lr.wasOk() ? "OK" : "GRESKA", diff, p.getParameters().size());
        }
        auto demo = rightPlaceDemo();
        render (demo, out);
        auto riff = rightPlaceRiff();
        render (riff, out);
        auto sync = rightPlaceSync();
        render (sync, out);
        return r1.wasOk() && r2.wasOk() ? 0 : 1;
    }
    std::vector<Song (*)()> list;
    if (exper) list = { xPrepared, xGravity, xPolymeter, xRingDrone, xMorph, xClusters, xMicrotonal, xIndustrial };
    else if (duo) list = { dBallad, dLayer, dJazz, dFeltGlass, dGospel, dDreamArp };
    else if (spectral) list = { sTineBallad, sSuitcase, sReedFunk, sGrand, sFm, sBark, sAmbientArp };
    else          list = { nocturne, neoSoul, shimmerDawn, arpMachine, saloonRag, loFi, ballad };
    for (auto make : list)
    {
        auto s = make();
        render (s, dir);
    }
    return 0;
}
