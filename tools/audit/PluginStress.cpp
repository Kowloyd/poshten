// POSHTEN — Physical Modeling Piano by fiftyONE3
// PluginStress.cpp : stres testovi kroz cijeli plugin (PoshtenProcessor), najgori uslovi iz DAW-a.
// Svaki test provjerava: nema NaN/Inf, izlaz nikad preko −1 dBFS (0.8913), nema zaglavljenih nota na kraju.
// Pokreće se i pod AddressSanitizer/UBSan (build sa -DPOSHTEN_SANITIZE=ON).
#include "../../Source/plugin/PluginProcessor.h"
#include "../../Source/presets/EnginePresets.h"
#include "PlatformStats.h"   // posle ostalih headera (na Windowsu uključuje windows.h)
#include <thread>
#include <atomic>

using namespace poshten;

namespace
{
int fails = 0, checks = 0, safetyTotal = 0;
// POSHTEN_STRESS_CASE=n: samo scenario n
bool want (int n) { auto* c = poshten::platform::env ("POSHTEN_STRESS_CASE"); return c == nullptr || std::atoi (c) == n; }
void check (bool ok, const juce::String& what)
{
    ++checks; if (! ok) ++fails;
    std::printf ("[%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
    std::fflush (stdout);
}
juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

double cpuNow() { return poshten::platform::threadCpuSeconds(); }

struct Stats
{
    bool finite = true; float peak = 0; long samples = 0;
    void take (const juce::AudioBuffer<float>& b, int n)
    {
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            auto* d = b.getReadPointer (c);
            for (int i = 0; i < n; ++i)
            {
                if (! std::isfinite (d[i])) finite = false;
                peak = std::max (peak, std::fabs (d[i]));
            }
        }
        samples += n;
    }
    bool ok() const { return finite && peak <= 0.8914f; }
    juce::String str() const { return "vrh " + juce::String (juce::Decibels::gainToDecibels (peak + 1e-12f), 1) + " dBFS" + (finite ? "" : ", NaN!"); }
};

struct Rig
{
    PoshtenProcessor p;
    juce::Random rnd { 777 };
    juce::AudioBuffer<float> buf;
    double fs = 48000; int maxBlock = 512;

    void prepare (double rate, int block)
    {
        fs = rate; maxBlock = block;
        p.setPlayConfigDetails (0, 2, rate, block);
        p.prepareToPlay (rate, block);
        buf.setSize (2, block, false, false, true);
    }
    void set (const juce::String& id, float plain) { if (auto* q = p.apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (plain)); }
    // POSHTEN_STRESS_ONLY=phy|spc|vlt: samo taj engine (za izolovanje grešaka)
    void allOn()
    {
        const char* onlyEnv = poshten::platform::env ("POSHTEN_STRESS_ONLY");
        const juce::String only (onlyEnv ? onlyEnv : "");
        for (auto* e : { "phy", "spc", "vlt" }) { set (juce::String (e) + ".on", only.isEmpty() || only == e ? 1.0f : 0.0f); set (juce::String (e) + ".ch", 0); }
    }
    int safety() const { return p.uiSafetyResets.load(); }
    void process (juce::MidiBuffer& m, int n, Stats& st)
    {
        jassert (n <= maxBlock);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, n);
        view.clear();
        p.processBlock (view, m);
        st.take (view, n);
    }
    // nasumične note (realistično: akordi, pedala, bend)
    void randomMidi (juce::MidiBuffer& m, int n, double density, int channelLo = 1, int channelHi = 1)
    {
        const int events = (int) (density * n / fs * 20.0) + (rnd.nextDouble() < density * n / fs * 20.0 ? 1 : 0);
        for (int k = 0; k < events; ++k)
        {
            const int t = rnd.nextInt (juce::jmax (1, n));
            const int ch = channelLo + rnd.nextInt (channelHi - channelLo + 1);
            const int r = rnd.nextInt (100);
            if (r < 45) m.addEvent (juce::MidiMessage::noteOn (ch, 24 + rnd.nextInt (84), (juce::uint8) (1 + rnd.nextInt (127))), t);
            else if (r < 88) m.addEvent (juce::MidiMessage::noteOff (ch, 24 + rnd.nextInt (84)), t);
            else if (r < 92) m.addEvent (juce::MidiMessage::controllerEvent (ch, 64, rnd.nextBool() ? 127 : 0), t);
            else if (r < 96) m.addEvent (juce::MidiMessage::pitchWheel (ch, rnd.nextInt (16384)), t);
            else m.addEvent (juce::MidiMessage::controllerEvent (ch, 1, rnd.nextInt (128)), t);
        }
    }
    // tišina na kraju: sve note pušteno, pedala gore → koliko dugo do nula glasova
    double releaseAll (Stats& st, double maxSec = 30.0)
    {
        juce::MidiBuffer m;
        for (int ch = 1; ch <= 16; ++ch) { m.addEvent (juce::MidiMessage::controllerEvent (ch, 64, 0), 0); m.addEvent (juce::MidiMessage::allNotesOff (ch), 0); }
        double t = 0;
        struct Count { Rig& r; ~Count() { safetyTotal += r.safety(); } } count { *this };
        while (t < maxSec)
        {
            process (m, maxBlock, st); m.clear();
            t += maxBlock / fs;
            if (p.uiVoices.load() == 0) return t;
        }
        return 1e9;
    }
};

std::vector<juce::String> allParamIds (PoshtenProcessor& p)
{
    std::vector<juce::String> v;
    for (auto* q : p.getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q)) v.push_back (w->getParameterID());
    return v;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const double t0 = juce::Time::getMillisecondCounterHiRes();

    // 1) veličine bloka: od 1 do 4096 uzoraka
    if (want (1))
    {
        bool ok = true; juce::String info;
        for (int bs : { 1, 2, 7, 31, 64, 127, 256, 1000, 4096 })
        {
            Rig r; r.prepare (48000, bs); r.allOn();
            Stats st;
            const int total = (int) (1.5 * 48000);
            for (int pos = 0; pos < total; pos += bs) { juce::MidiBuffer m; r.randomMidi (m, bs, 2.0); r.process (m, bs, st); }
            const double rel = r.releaseAll (st);
            ok &= st.ok() && rel < 30.0;
            info << bs << ":" << juce::String (juce::Decibels::gainToDecibels (st.peak + 1e-12f), 0) << " ";
        }
        check (ok, u8 ("blok 1…4096 uzoraka, sva 3 engine-a, nasumične note (vrh po bloku dBFS: ") + info + ")");
    }

    // 2) promjenljiva veličina bloka u svakom pozivu (kao Ableton/FL kod automatizacije)
    if (want (2))
    {
        Rig r; r.prepare (48000, 2048); r.allOn();
        Stats st;
        for (int pos = 0; pos < 48000 * 6;) { const int n = 1 + r.rnd.nextInt (2048); juce::MidiBuffer m; r.randomMidi (m, n, 2.0); r.process (m, n, st); pos += n; }
        const double rel = r.releaseAll (st);
        check (st.ok() && rel < 30.0, u8 ("promjenljiv blok 1…2048 u svakom pozivu, 6 s: ") + st.str() + u8 (", tišina posle ") + juce::String (rel, 1) + " s");
    }

    // 3) frekvencije uzorkovanja i promjena frekvencije usred sviranja (prepareToPlay ponovo)
    if (want (3))
    {
        bool ok = true; juce::String info;
        Rig r; r.prepare (44100, 512); r.allOn();
        Stats st;
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0, 32000.0, 48000.0 })
        {
            r.prepare (fs, 512);       // bez releaseResources: DAW koji promijeni rate dok note sviraju
            Stats s1;
            for (int pos = 0; pos < (int) fs; pos += 512) { juce::MidiBuffer m; r.randomMidi (m, 512, 2.0); r.process (m, 512, s1); }
            ok &= s1.ok();
            info << (int) (fs / 100) / 10.0 << "k ";
        }
        const double rel = r.releaseAll (st);
        check (ok && st.ok() && rel < 30.0, u8 ("frekvencije ") + info + u8 ("(promjena usred sviranja)"));
    }

    // 4) automatizacija SVIH parametara: svakih ~10 ms 12 nasumičnih parametara na nasumične vrijednosti
    if (want (4))
    {
        Rig r; r.prepare (48000, 256); r.allOn();
        auto ids = allParamIds (r.p);
        Stats st;
        for (int pos = 0; pos < 48000 * 30; pos += 256)
        {
            for (int k = 0; k < 6; ++k)
            {
                auto* q = r.p.apvts.getParameter (ids[(size_t) r.rnd.nextInt ((int) ids.size())]);
                q->setValueNotifyingHost (r.rnd.nextFloat());
            }
            r.set ("glb.master", 0.0f);   // master ostaje na 0 dB da test mjeri limiter u najgorem slučaju
            juce::MidiBuffer m; r.randomMidi (m, 256, 3.0); r.process (m, 256, st);
        }
        r.allOn();
        for (auto* e : { "phy", "spc", "vlt" }) { r.set (juce::String (e) + ".arpOn", 0); r.set (juce::String (e) + ".arpHold", 0); }
        const double rel = r.releaseAll (st, 40.0);
        check (st.ok(), u8 ("automatizacija svih ") + juce::String ((int) ids.size()) + u8 (" parametara, 30 s (≈ 70.000 promjena): ") + st.str());
        check (rel < 40.0, u8 ("posle automatizacije nema zaglavljenih nota (tišina posle ") + juce::String (rel, 1) + " s)");
    }

    // 5) preseti dok svira: engine preseti, programi, globalni RANDOM, svakih 80 ms
    if (want (5))
    {
        Rig r; r.prepare (48000, 256); r.allOn();
        Stats st; int loads = 0;
        for (int pos = 0; pos < 48000 * 20; pos += 256)
        {
            if (pos % 3840 < 256)
            {
                const int k = r.rnd.nextInt (5);
                if (k < 3) r.p.loadEnginePreset (k, r.rnd.nextInt (300));
                else if (k == 3) r.p.setCurrentProgram (r.rnd.nextInt (r.p.getNumPrograms()));
                else r.p.randomizeGlobal();
                r.allOn(); ++loads;
            }
            juce::MidiBuffer m; r.randomMidi (m, 256, 3.0); r.process (m, 256, st);
        }
        const double rel = r.releaseAll (st);
        check (st.ok() && rel < 30.0, u8 ("promjena preseta dok svira (") + juce::String (loads) + u8 (" promjena): ") + st.str());
    }

    // 6) MPE: kanali 2–16, po-notni bend ±48, pritisak, timbre (CC74)
    if (want (6))
    {
        Rig r; r.prepare (48000, 128); r.allOn(); r.set ("glb.mpe", 1); r.set ("glb.mpeRange", 48);
        Stats st;
        for (int pos = 0; pos < 48000 * 10; pos += 128)
        {
            juce::MidiBuffer m; r.randomMidi (m, 128, 2.0, 2, 16);
            for (int k = 0; k < 3; ++k)
            {
                const int ch = 2 + r.rnd.nextInt (15);
                m.addEvent (juce::MidiMessage::pitchWheel (ch, r.rnd.nextInt (16384)), r.rnd.nextInt (128));
                m.addEvent (juce::MidiMessage::channelPressureChange (ch, r.rnd.nextInt (128)), r.rnd.nextInt (128));
                m.addEvent (juce::MidiMessage::controllerEvent (ch, 74, r.rnd.nextInt (128)), r.rnd.nextInt (128));
            }
            r.process (m, 128, st);
        }
        const double rel = r.releaseAll (st);
        check (st.ok() && rel < 30.0, u8 ("MPE oluja (bend ±48, pritisak, timbre na 15 kanala), 10 s: ") + st.str());
    }

    // 7) MIDI poplava: 3000 događaja u jednom bloku, note-off bez note-on, dupli note-on, vel 0, sysex, program change, CC 120/123
    if (want (7))
    {
        Rig r; r.prepare (48000, 512); r.allOn();
        Stats st;
        for (int rep = 0; rep < 20; ++rep)
        {
            juce::MidiBuffer m;
            for (int k = 0; k < 3000; ++k)
            {
                const int t = r.rnd.nextInt (512), ch = 1 + r.rnd.nextInt (16), n = r.rnd.nextInt (128);
                switch (r.rnd.nextInt (8))
                {
                    case 0: case 1: m.addEvent (juce::MidiMessage::noteOn (ch, n, (juce::uint8) r.rnd.nextInt (128)), t); break;   // vel 0 uključen
                    case 2: case 3: m.addEvent (juce::MidiMessage::noteOff (ch, n), t); break;
                    case 4: m.addEvent (juce::MidiMessage::controllerEvent (ch, r.rnd.nextInt (128), r.rnd.nextInt (128)), t); break;
                    case 5: m.addEvent (juce::MidiMessage::programChange (ch, r.rnd.nextInt (128)), t); break;
                    case 6: { const juce::uint8 sx[] { 0x7e, 0x7f, 0x09, 0x01 }; m.addEvent (juce::MidiMessage::createSysExMessage (sx, 4), t); break; }
                    default: m.addEvent (juce::MidiMessage::pitchWheel (ch, r.rnd.nextInt (16384)), t); break;
                }
            }
            r.process (m, 512, st);
        }
        const double rel = r.releaseAll (st);
        check (st.ok() && rel < 30.0, u8 ("MIDI poplava: 20 blokova × 3000 događaja (sysex, program change, CC 120/123…): ") + st.str());
    }

    // 8) snimanje/učitavanje stanja dok svira (isti thread) + istovremeno iz drugog threada (kao DAW autosave)
    if (want (8))
    {
        Rig r; r.prepare (48000, 256); r.allOn();
        Stats st;
        std::atomic<bool> stop { false };
        std::atomic<int> saves { 0 };
        std::thread saver ([&]
        {
            while (! stop.load())
            {
                juce::MemoryBlock mb;
                r.p.getStateInformation (mb);
                saves.fetch_add (1);
                std::this_thread::sleep_for (std::chrono::milliseconds (5));
            }
        });
        juce::MemoryBlock last;
        for (int pos = 0; pos < 48000 * 10; pos += 256)
        {
            if (pos % 24000 < 256)
            {
                if (last.getSize() > 0) r.p.setStateInformation (last.getData(), (int) last.getSize());
                r.p.getStateInformation (last);
                r.allOn();
            }
            juce::MidiBuffer m; r.randomMidi (m, 256, 3.0); r.process (m, 256, st);
        }
        stop = true; saver.join();
        const double rel = r.releaseAll (st);
        check (st.ok() && rel < 30.0, u8 ("stanje snimano/učitavano dok svira + ") + juce::String (saves.load()) + u8 (" snimanja iz drugog threada: ") + st.str());
    }

    // 9) duga reprodukcija (10 min zvuka) i denormali: CPU tišine posle sviranja ≈ CPU prije sviranja
    if (want (9))
    {
        Rig r; r.prepare (48000, 512); r.allOn();
        Stats st;
        auto measureSilence = [&] (double sec)
        {
            const double c0 = cpuNow();
            for (int pos = 0; pos < (int) (sec * 48000); pos += 512) { juce::MidiBuffer m; r.process (m, 512, st); }
            return 100.0 * (cpuNow() - c0) / sec;
        };
        const double before = measureSilence (3.0);
        for (int pos = 0; pos < 48000 * 600; pos += 512) { juce::MidiBuffer m; r.randomMidi (m, 512, 1.5); r.process (m, 512, st); }
        const double rel = r.releaseAll (st, 60.0);
        measureSilence (12.0);                         // repovi reverba/shimmera utihnu
        const double after = measureSilence (5.0);
        check (st.ok() && rel < 60.0, u8 ("10 minuta neprekidnog sviranja (sva 3 engine-a): ") + st.str());
        // tolerancija: 0.3 % + dva otkucaja tajmera CPU vremena (na Windowsu ~15.6 ms, tj. 0.6 % na 5 s mjerenja)
        const double tol = 0.3 + 100.0 * 2.0 * poshten::platform::threadCpuResolutionSeconds() / 5.0;
        check (after < before * 1.5 + tol, u8 ("posle 10 min: CPU tišine ") + juce::String (after, 2) + u8 (" % (prije sviranja ") + juce::String (before, 2) + u8 (" %), bez denormala"));
    }

    // 10) maksimalno opterećenje: 64 glasa po engine-u, sustain, sva tri engine-a, ARP na svima
    if (want (10))
    {
        Rig r; r.prepare (48000, 256); r.allOn();
        for (auto* e : { "phy", "spc", "vlt" }) { r.set (juce::String (e) + ".voices", 64); r.set (juce::String (e) + ".arpOn", 1); r.set (juce::String (e) + ".arpSync", 0); r.set (juce::String (e) + ".arpHz", 20); }
        Stats st;
        juce::MidiBuffer m0; m0.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
        for (int n = 0; n < 88; ++n) m0.addEvent (juce::MidiMessage::noteOn (1, 21 + n, (juce::uint8) 127), n);
        r.process (m0, 256, st);
        for (int pos = 0; pos < 48000 * 8; pos += 256) { juce::MidiBuffer m; r.process (m, 256, st); }
        for (auto* e : { "phy", "spc", "vlt" }) r.set (juce::String (e) + ".arpOn", 0);
        const double rel = r.releaseAll (st);
        check (st.ok() && rel < 30.0 && r.safety() == 0, u8 ("88 tipki ff + pedala + ARP na sva 3 engine-a (192 glasa): ") + st.str() + u8 (", zaštita od NaN aktivirana ") + juce::String (r.safety()) + "×");
    }

    check (safetyTotal == 0, u8 ("zaštita od NaN se nije aktivirala nijednom (") + juce::String (safetyTotal) + u8 ("×) — greške su popravljene u izvoru"));
    std::printf ("\n%s: %d / %d provjera (%.0f s)\n", fails ? "IMA GREŠAKA" : "SVI STRES TESTOVI PROŠLI", checks - fails, checks,
                 (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0);
    return fails ? 1 : 0;
}
