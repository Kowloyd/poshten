// POSHTEN — test plugina bez DAW-a: MIDI, MIDI Learn, MIDI out, MPE, stanje, GUI snimci
#include "../Source/plugin/PluginProcessor.h"
#include "../Source/plugin/PluginEditor.h"
#include "../Source/presets/EnginePresets.h"
#include <set>
#include <cstdio>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

static int fails = 0;
static void check (bool ok, const juce::String& whatIn)
{
    // literali u ovom fajlu su UTF-8, a juce::String (const char*) ih čita bajt po bajt: vrati ih u UTF-8
    juce::String what = whatIn;
    {
        juce::MemoryBlock mb; bool latin = true;
        for (auto c : whatIn) { if (c > 255) { latin = false; break; } mb.append (&c, 1); }
        if (latin) { auto u = juce::String::fromUTF8 ((const char*) mb.getData(), (int) mb.getSize()); if (u.isNotEmpty()) what = u; }
    }
    std::printf ("[%s] %s\n", ok ? " OK " : "FAIL", what.toRawUTF8());
    if (! ok) ++fails;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir (argc > 1 ? juce::String (argv[1]) : juce::File::getCurrentWorkingDirectory().getFullPathName());

    std::unique_ptr<PoshtenProcessor> p (dynamic_cast<PoshtenProcessor*> (createPluginFilter()));
    const double fs = 48000; const int bs = 512;
    p->setPlayConfigDetails (0, 2, fs, bs);
    p->prepareToPlay (fs, bs);

    juce::AudioBuffer<float> buf (2, bs);
    juce::AudioBuffer<float> all (2, (int) fs * 6);
    int written = 0;
    auto run = [&] (juce::MidiBuffer& m) -> juce::MidiBuffer
    {
        buf.clear();
        p->processBlock (buf, m);
        for (int c = 0; c < 2; ++c) if (written + bs <= all.getNumSamples()) all.copyFrom (c, written, buf, c, 0, bs);
        written += bs;
        return m;
    };

    // 1) nota + sustain + pitch bend ±24
    {
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), 0);
        m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10);
        m.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 90), 20);
        auto out = run (m);
        check (out.getNumEvents() == 3, "MIDI thru: 3 dogadjaja na izlazu");
        float peak = buf.getMagnitude (0, bs);
        for (int i = 0; i < 20; ++i) { juce::MidiBuffer e; run (e); peak = juce::jmax (peak, buf.getMagnitude (0, bs)); }
        check (peak > 0.01f && peak < 1.0f, "zvuk generisan bez semplova (peak " + juce::String (peak, 3) + ")");
    }
    {
        p->apvts.getParameter (poshten::ids::pbRange)->setValueNotifyingHost (1.0f);   // ±24
        for (int i = 0; i < 40; ++i)
        {
            juce::MidiBuffer m;
            m.addEvent (juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, 8192 + (int) (8191 * std::sin (i / 40.0 * 6.283)))), 0);
            if (i == 20) m.addEvent (juce::MidiMessage::controllerEvent (1, 1, 100), 0);
            run (m);
        }
        check (std::abs (p->uiMod.load() - 100.0f / 127.0f) < 1e-3f, "mod wheel CC1 primljen");
        check ((int) p->apvts.getRawParameterValue (poshten::ids::pbRange)->load() == 24, "pitch bend opseg = 24 polutona");
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::pitchWheel (1, 8192), 0);
        m.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), 1);
        m.addEvent (juce::MidiMessage::noteOff (1, 60), 2); m.addEvent (juce::MidiMessage::noteOff (1, 64), 3);
        run (m);
        check (p->uiSustain.load() == 0.0f, "sustain pedala otpustena");
    }

    // 2) MIDI Learn: Age <- CC20
    {
        p->midiLearn.startLearning (poshten::ids::age);
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::controllerEvent (1, 20, 64), 0);
        run (m);
        check (p->midiLearn.ccFor (poshten::ids::age) == 20, "MIDI Learn: Age naucen na CC20");
        juce::MidiBuffer m2; m2.addEvent (juce::MidiMessage::controllerEvent (1, 20, 127), 0);
        run (m2);
        p->midiLearn.applyPending();     // message nit primjenjuje naučeni CC (audio nit ne zove host)
        check (p->apvts.getRawParameterValue (poshten::ids::age)->load() > 0.99f, "CC20=127 postavlja Age na 100%");
        // povratni CC kada se parametar promijeni iz GUI-ja/automatizacije
        p->apvts.getParameter (poshten::ids::age)->setValueNotifyingHost (0.5f);
        juce::MidiBuffer m3; auto out = run (m3);
        bool fb = false;
        for (const auto meta : out) { auto mm = meta.getMessage(); if (mm.isController() && mm.getControllerNumber() == 20) fb = true; }
        check (fb, "MIDI OUT: povratni CC20 poslat nakon promjene parametra");
    }

    // 3) MPE: po-notni bend na kanalu 2
    {
        p->apvts.getParameter (poshten::ids::mpe)->setValueNotifyingHost (1.0f);
        juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (2, 67, (juce::uint8) 100), 0);
        m.addEvent (juce::MidiMessage::noteOn (3, 71, (juce::uint8) 100), 0);
        m.addEvent (juce::MidiMessage::pitchWheel (2, 12000), 100);
        m.addEvent (juce::MidiMessage::channelPressureChange (3, 90), 120);
        m.addEvent (juce::MidiMessage::controllerEvent (3, 74, 20), 130);
        run (m);
        for (int i = 0; i < 30; ++i) { juce::MidiBuffer e; run (e); }
        check (std::abs (p->uiBend.load()) < 1e-3f, "MPE: bend kanala 2 ne mijenja globalni bend");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (2, 67), 0); off.addEvent (juce::MidiMessage::noteOff (3, 71), 0); run (off);
        p->apvts.getParameter (poshten::ids::mpe)->setValueNotifyingHost (0.0f);
    }

    // 4) preseti i stanje
    {
        p->setCurrentProgram (10);
        check (p->getPresetName() == "Old Kafana", "fabricki preset 11: " + p->getPresetName());
        juce::MemoryBlock mb; p->getStateInformation (mb);
        p->apvts.getParameter (poshten::ids::age)->setValueNotifyingHost (0.0f);
        p->midiLearn.clearAll();
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        check (std::abs (p->apvts.getRawParameterValue (poshten::ids::age)->load() - 0.72f) < 0.01f, "stanje vraceno (Age 72%)");
        check (p->midiLearn.ccFor (poshten::ids::age) == 20, "MIDI Learn mapiranje sacuvano u projektu");
    }

    // 4b) oscilatori: preset, nivo u miksu, zvuk
    {
        p->applyOscPreset (0, 62);   // String Machine
        check (juce::String (poshten::oscPresets()[62].name) == "String Machine"
               && (int) p->apvts.getRawParameterValue (poshten::ids::osc (0, "Wave"))->load() == (int) poshten::OscWave::Strings, "OSC 1 preset 063 = String Machine");
        p->apvts.getParameter (poshten::ids::osc (0, "Level"))->setValueNotifyingHost (0.8f);
        p->apvts.getParameter ("phy.level")->setValueNotifyingHost (0.0f);
        p->apvts.getParameter ("vlt.on")->setValueNotifyingHost (1.0f);
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 57, (juce::uint8) 100), 0); run (m);
        float pk = 0; for (int i = 0; i < 30; ++i) { juce::MidiBuffer e; run (e); pk = juce::jmax (pk, buf.getMagnitude (0, bs)); }
        check (pk > 0.01f, "oscilator svira kad je PIANO = 0 (peak " + juce::String (pk, 3) + ")");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 57), 0); run (off);
        for (int i = 0; i < 60; ++i) { juce::MidiBuffer e; run (e); }
        p->setCurrentProgram (32);
        check (p->getPresetName() == "Piano + String Machine" && p->apvts.getRawParameterValue ("vlt.on")->load() > 0.5f, "hibridni preset 33: Piano + String Machine (VOLTAGE ukljucen)");
        p->setCurrentProgram (0);
        check (p->apvts.getRawParameterValue ("vlt.on")->load() < 0.5f, "obican preset iskljucuje VOLTAGE engine");
    }

    // 4b2) faza 3: SPECTRAL engine, arpeggiator, SHIMMER kroz parametre plugina
    {
        auto setv = [&p] (const char* id, float plain) { auto* q = p->apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (plain)); };
        p->setCurrentProgram (0);
        check (p->apvts.getRawParameterValue ("spc.on")->load() < 0.5f && p->apvts.getRawParameterValue ("phy.arpOn")->load() < 0.5f,
               "preset iskljucuje SPECTRAL i arpeggiatore");
        int nSpc = 0; for (auto* q : p->getParameters()) if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q)) nSpc += w->getParameterID().startsWith ("spc.") ? 1 : 0;
        check (nSpc == (int) poshten::spectralParamTable().size() + 19, "SPECTRAL parametri registrovani: " + juce::String (nSpc));
        setv ("phy.on", 0); setv ("vlt.on", 0); setv ("spc.on", 1); setv ("spc.type", 2);
        juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); run (m);
        float pk = 0; for (int i = 0; i < 20; ++i) { juce::MidiBuffer e; run (e); pk = juce::jmax (pk, buf.getMagnitude (0, bs)); }
        check (pk > 0.01f, "SPECTRAL (Reed 200) svira kroz plugin (peak " + juce::String (pk, 3) + ")");
        juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 60), 0); run (off);
        for (int i = 0; i < 150; ++i) { juce::MidiBuffer e; run (e); }
        check (p->uiVoicesSpc.load() == 0, "SPECTRAL glas oslobodjen posle note-off");
        // arpeggiator (slobodni takt, standalone bez transporta): držana nota proizvodi ponovljene udare
        setv ("spc.arpOn", 1); setv ("spc.arpSync", 0); setv ("spc.arpHz", 10); setv ("spc.arpRange", 2);
        juce::MidiBuffer a; a.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); run (a);
        int maxV = 0; for (int i = 0; i < 100; ++i) { juce::MidiBuffer e; run (e); maxV = juce::jmax (maxV, p->uiVoicesSpc.load()); }
        check (maxV >= 2, "SPECTRAL ARP svira (do " + juce::String (maxV) + " glasova u preklapanju)");
        juce::MidiBuffer aoff; aoff.addEvent (juce::MidiMessage::noteOff (1, 60), 0); run (aoff);
        setv ("spc.arpOn", 0);
        for (int i = 0; i < 200; ++i) { juce::MidiBuffer e; run (e); }
        check (p->uiVoicesSpc.load() == 0, "ARP: posle otpustanja nema zaglavljenih nota");
        // SHIMMER na VOLTAGE: rep traje posle kraja note
        setv ("spc.on", 0); setv ("vlt.on", 1); setv ("vlt.shOn", 1); setv ("vlt.shMix", 0.6f); setv ("vlt.shDecay", 8);
        juce::MidiBuffer v; v.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 100), 0); run (v);
        for (int i = 0; i < 40; ++i) { juce::MidiBuffer e; run (e); }
        juce::MidiBuffer voff; voff.addEvent (juce::MidiMessage::noteOff (1, 64), 0); run (voff);
        for (int i = 0; i < 150; ++i) { juce::MidiBuffer e; run (e); }
        float tail = 0; for (int i = 0; i < 10; ++i) { juce::MidiBuffer e; run (e); tail = juce::jmax (tail, buf.getMagnitude (0, bs)); }
        check (tail > 1e-4f, "SHIMMER rep i 1.5 s posle note-off (peak " + juce::String (tail, 5) + ")");
        setv ("vlt.shOn", 0); setv ("vlt.on", 0); setv ("phy.on", 1);
        p->setCurrentProgram (0);
    }

    // 4c) projekat iz v0.3 (stari ID-jevi) se učitava i prevodi
    {
        juce::XmlElement old ("POSHTEN");
        auto add = [&old] (const char* id, double v) { auto* e = old.createNewChildElement ("PARAM"); e->setAttribute ("id", id); e->setAttribute ("value", v); };
        add ("age", 0.33); add ("o1Level", 0.5); add ("o1A", 1.2); add ("masterGain", -3.0); add ("pianoA", 0.25);
        juce::MemoryBlock mb; juce::AudioProcessor::copyXmlToBinary (old, mb);
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        auto v = [&p] (const char* id) { return p->apvts.getRawParameterValue (id)->load(); };
        check (std::abs (v ("phy.age") - 0.33f) < 0.002f && std::abs (v ("glb.master") + 3.0f) < 0.01f && std::abs (v ("phy.A") - 0.25f) < 0.01f,
               "v0.3 projekat: age, masterGain, pianoA prevedeni");
        check (v ("vlt.on") > 0.5f && std::abs (v ("vlt.oA.Level") - 0.5f) < 0.01f && std::abs (v ("vlt.oA.FA") - 1.2f) < 0.01f,
               "v0.3 projekat: oscilator -> VOLTAGE ukljucen, stari ADSR -> anvelopa filtera");
    }

    // 5) audio u fajl
    {
        juce::WavAudioFormat wav;
        auto f = outDir.getChildFile ("plugin_test.wav"); f.deleteFile();
        if (auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream().release()))
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), fs, 2, 16, {}, 0)))
            {
                os.release();
                w->writeFromAudioSampleBuffer (all, 0, juce::jmin (written, all.getNumSamples()));
            }
    }

    // 5b) faza 5: fabričke banke, korisnički preseti, RANDOM
    {
        using namespace poshten;
        auto plain = [&p] (const juce::String& id) { auto* q = p->apvts.getParameter (id); return q->convertFrom0to1 (q->getValue()); };
        auto setv = [&p] (const juce::String& id, float v) { auto* q = p->apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };
        auto silence = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { juce::MidiBuffer e; run (e); } };
        // --- banke
        std::set<std::string> names;
        bool sizes = true, cats = true;
        for (int e = 0; e < 3; ++e)
        {
            sizes &= presets::numPresets (e) == 300;
            std::map<std::string, int> perCat;
            for (int i = 0; i < presets::numPresets (e); ++i) { names.insert (presets::preset (e, i)->name); perCat[presets::preset (e, i)->category]++; }
            cats &= perCat.size() == 10;
            for (auto& c : perCat) cats &= c.second == 30;
        }
        check (sizes, "fabričke banke: 3 × 300 preseta");
        check (cats, "svaka banka: 10 kategorija × 30 preseta");
        check (names.size() == 900, "svih 900 imena preseta je jedinstveno (" + juce::String ((int) names.size()) + ")");
        // --- tačno učitavanje
        bool exact = true;
        for (int e = 0; e < 3; ++e)
            for (int i : { 0, 137, 299 })
            {
                p->loadEnginePreset (e, i);
                const auto v = presets::presetValues (e, i);
                const auto& r = presets::rules (e);
                for (size_t k = 0; k < v.size(); ++k)
                {
                    auto* q = p->apvts.getParameter (r.params[k]);
                    const float back = q->convertFrom0to1 (q->convertTo0to1 (v[k]));
                    if (std::abs (plain (r.params[k]) - back) > 1e-3f * std::max (1.0f, std::abs (back))) exact = false;
                }
                exact &= p->getEnginePresetName (e) == juce::String::fromUTF8 (presets::preset (e, i)->name) && p->getEnginePresetIndex (e) == i;
            }
        check (exact, "engine preset postavlja sve svoje parametre i ime");
        // --- nasumični preseti zvuče kroz plugin (sva tri engine-a, 6 po engine-u)
        bool sounds = true; juce::String bad;
        const char* pre[3] { "phy", "spc", "vlt" };
        for (int e = 0; e < 3; ++e)
        {
            for (int k = 0; k < 3; ++k) setv (juce::String (pre[k]) + ".on", k == e ? 1.0f : 0.0f);
            for (int i : { 3, 61, 118, 175, 232, 289 })
            {
                p->loadEnginePreset (e, i);
                juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 90), 0); run (m);
                float pk = 0; bool fin = true;
                for (int b = 0; b < 40; ++b) { juce::MidiBuffer x; run (x); pk = std::max (pk, buf.getMagnitude (0, bs)); for (int c = 0; c < 2; ++c) for (int n = 0; n < bs; ++n) fin &= std::isfinite (buf.getSample (c, n)); }
                juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 60), 0); run (off);
                silence (60);
                if (! fin || pk < 0.003f || pk > 0.8915f) { sounds = false; bad << pre[e] << "#" << i << " pk=" << juce::String (pk, 4) << " "; }
            }
        }
        check (sounds, "18 nasumičnih fabričkih preseta svira kroz plugin (čujno, bez NaN, ispod −1 dBFS) " + bad);
        setv ("phy.on", 1); setv ("spc.on", 0); setv ("vlt.on", 0);

        // --- korisnički preseti (u privremenom folderu)
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("poshten_preset_test");
        tmp.deleteRecursively(); tmp.createDirectory();
        // stari preset (v0.6 format) u root folderu → migracija u Full
        {
            auto st = p->apvts.copyState(); st.setProperty ("presetName", "Old Song", nullptr);
            if (auto xml = st.createXml()) xml->writeTo (tmp.getChildFile ("Old Song.poshten"));
        }
        auto& up = p->userPresets;
        up.setRootFolder (tmp);
        check (up.count (kScopeFull) == 1 && up.list (kScopeFull)[0].name == "Old Song", "stari korisnički preset (v0.6) migriran u FULL");
        p->loadEnginePreset (0, 42);
        const float ageSaved = plain ("phy.age");
        auto r1 = up.save (kScopePhysical, "My Piano", "Late Night", false);
        check (r1.wasOk() && up.count (kScopePhysical) == 1 && up.list (kScopePhysical)[0].category == "Late Night", "SAVE AS: engine preset sa kategorijom");
        check (up.save (kScopePhysical, "My Piano", "X", false).failed(), "SAVE AS odbija postojeće ime");
        setv ("phy.age", ageSaved > 0.5f ? 0.1f : 0.9f);
        setv ("spc.tone", 0.11f);
        auto r2 = up.load (up.list (kScopePhysical)[0].file);
        check (r2.wasOk() && std::abs (plain ("phy.age") - ageSaved) < 1e-3f && std::abs (plain ("spc.tone") - 0.11f) < 1e-3f,
               "LOAD engine preseta vraća samo parametre tog engine-a");
        check (p->getEnginePresetName (0) == "My Piano", "ime korisničkog preseta prikazano za engine");
        auto r3 = up.rename (up.list (kScopePhysical)[0].file, "My Upright");
        check (r3.wasOk() && up.list (kScopePhysical)[0].name == "My Upright" && up.list (kScopePhysical)[0].file.getFileName() == "My Upright.poshten", "RENAME (fajl i ime)");
        auto exported = tmp.getChildFile ("export_test.poshten");
        check (up.exportFile (up.list (kScopePhysical)[0].file, exported).wasOk() && exported.existsAsFile(), "EXPORT");
        UserPreset imp;
        check (up.importFile (exported, &imp).wasOk() && imp.name == "My Upright 2" && up.count (kScopePhysical) == 2, "IMPORT (duplikat dobija novo ime)");
        check (up.remove (imp.file).wasOk() && up.count (kScopePhysical) == 1, "DELETE");
        // FULL preset: cijeli instrument
        setv ("vlt.on", 1); setv ("glb.master", -6.0f);
        check (up.save (kScopeFull, "Whole Rig", "Live", false).wasOk(), "SAVE FULL");
        setv ("vlt.on", 0); setv ("glb.master", 0.0f);
        const float keyHiBefore = plain ("phy.keyHi"), a4Before = plain ("glb.a4");
        check (up.load (up.list (kScopeFull)[1].file).wasOk() && plain ("vlt.on") > 0.5f && std::abs (plain ("glb.master") + 6.0f) < 0.05f && p->getPresetName() == "Whole Rig",
               "LOAD FULL vraća cijeli instrument");
        check ((int) plain ("phy.keyHi") == (int) keyHiBefore && std::abs (plain ("glb.a4") - a4Before) < 0.05f, "LOAD FULL čuva i parametre koje niko nije mijenjao (KEY HIGH, A4)");
        {   // stari format sa nezapisanim vrijednostima (kao v0.1–v0.6): podrazumijevano, ne minimum
            auto f = tmp.getChildFile ("Full").getChildFile ("Sparse.poshten");
            f.replaceWithText ("<?xml version=\"1.0\"?>\n<POSHTEN presetName=\"Sparse\" stateVersion=\"2\"><PARAM id=\"phy.age\" value=\"0.3\"/><PARAM id=\"glb.a4\"/><PARAM id=\"phy.keyHi\"/></POSHTEN>");
            check (up.load (f).wasOk() && (int) plain ("phy.keyHi") == 127 && std::abs (plain ("glb.a4") - 440.0f) < 0.05f, "preset bez zapisanih vrijednosti učitava podrazumijevane (ne minimum)");
            f.deleteFile();
        }
        setv ("vlt.on", 0); setv ("glb.master", 0.0f);
        // limit 300 po opsegu
        for (int i = up.count (kScopeVoltage); i < UserPresetManager::kMaxPerScope; ++i) up.save (kScopeVoltage, "V" + juce::String (i), "Bulk", false);
        check (up.count (kScopeVoltage) == 300 && up.save (kScopeVoltage, "V300", "Bulk", false).failed() && up.save (kScopeVoltage, "V7", "Bulk", true).wasOk(),
               "limit 300 korisničkih preseta (novi odbijen, prepisivanje dozvoljeno)");
        check (juce::File::createLegalFileName ("a/b:c") != "a/b:c" && up.save (kScopeSpectral, "a/b:c?", "User", false).wasOk(), "ime sa nedozvoljenim znakovima se bezbjedno snima");

        // --- globalni RANDOM: mijenja samo uključene engine-e, čuva miks i rutiranje
        setv ("phy.on", 1); setv ("spc.on", 1); setv ("vlt.on", 0); setv ("phy.level", 0.66f); setv ("spc.keyHi", 90);
        const float vltBefore = plain ("vlt.oA.Cutoff"), spcBefore = plain ("spc.tone"), phyBefore = plain ("phy.hammer");
        p->randomizeGlobal();
        check (std::abs (plain ("vlt.oA.Cutoff") - vltBefore) < 1e-3f && (std::abs (plain ("spc.tone") - spcBefore) > 1e-4f || std::abs (plain ("phy.hammer") - phyBefore) > 1e-4f),
               "RANDOM mijenja samo uključene engine-e");
        check (std::abs (plain ("phy.level") - 0.66f) < 1e-3f && (int) plain ("spc.keyHi") == 90, "RANDOM čuva LEVEL i rutiranje");
        check (p->getPresetName().startsWith (juce::String::fromUTF8 ("Random · ")), "RANDOM imenuje rezultat po kategoriji: " + p->getPresetName());
        // --- stanje projekta pamti imena preseta engine-a
        p->loadEnginePreset (1, 77);
        juce::MemoryBlock mb; p->getStateInformation (mb);
        p->loadEnginePreset (1, 5);
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        check (p->getEnginePresetIndex (1) == 77 && p->getEnginePresetName (1) == juce::String::fromUTF8 (presets::preset (1, 77)->name), "stanje projekta pamti preset engine-a");
        setv ("spc.on", 0); setv ("spc.keyHi", 127); setv ("phy.level", 0.8f);
        p->setCurrentProgram (0);
        tmp.deleteRecursively();
        up.setRootFolder (tmp);   // testovi koji slijede ne diraju korisnikov Documents folder
    }

    // 6) GUI: svaki parametar ima kontrolu; snimci na 50/75/100/150 % i SPECTRAL EDIT
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* pe = dynamic_cast<PoshtenEditor*> (ed.get());
        check (pe != nullptr, "editor je PoshtenEditor");
        {
            const auto bound = pe->getBoundParameterIds();
            juce::StringArray missing;
            int total = 0;
            for (auto* q : p->getParameters())
                if (auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (q))
                {
                    ++total;
                    if (! bound.contains (w->getParameterID())) missing.add (w->getParameterID());
                }
            check (missing.isEmpty(), "GUI: svih " + juce::String (total) + " parametara ima kontrolu" + (missing.isEmpty() ? juce::String() : " (nedostaje: " + missing.joinIntoString (", ") + ")"));
            check (bound.size() == total, "GUI: nema kontrola bez parametra (" + juce::String (bound.size()) + " vezanih)");
        }
        if (juce::SystemStats::getEnvironmentVariable ("POSHTEN_DEBUG_GUI", {}).isNotEmpty())
        {
            std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
            {
                if (auto* sl = dynamic_cast<poshten::ui::LearnableSlider*> (&c))
                    if (sl->getParamID() == "spc.tone" || sl->getParamID() == "phy.age")
                        for (auto* ch : sl->getChildren())
                            if (auto* l = dynamic_cast<juce::Label*> (ch))
                                std::printf ("DBG %s text=%s bg=%s en=%d\n", sl->getParamID().toRawUTF8(), l->findColour (juce::Label::textColourId).toString().toRawUTF8(),
                                             l->findColour (juce::Label::backgroundColourId).toString().toRawUTF8(), (int) l->isEnabled());
                for (auto* ch : c.getChildren()) walk (*ch);
            };
            walk (*ed);
        }
        for (float s : { 1.0f, 1.5f, 0.75f, 0.5f })
        {
            ed->setSize (juce::roundToInt (PoshtenEditor::kBaseW * s), juce::roundToInt (PoshtenEditor::kBaseH * s));
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png;
            auto f = outDir.getChildFile ("gui_" + juce::String (juce::roundToInt (s * 100)) + ".png"); f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
            check (img.getWidth() == ed->getWidth() && ed->getWidth() > 0, "GUI " + juce::String (juce::roundToInt (s * 100)) + "%: " + juce::String (img.getWidth()) + "x" + juce::String (img.getHeight()));
        }
        ed->setSize (PoshtenEditor::kBaseW, PoshtenEditor::kBaseH);
        {   // cijena crtanja cijelog prozora (prvo crtanje pravi keš teksture)
            ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < 10; ++i) ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / 10.0;
            // vrijeme na satu zavisi od mašine (CI serveri su sporiji i promjenljivi): prag hvata samo očigledan kvar,
            // a izmjerena vrijednost se ispisuje. Potpuno crtanje prozora se dešava samo pri promjeni veličine.
            std::printf ("       [mjerenje] potpuno crtanje 1600x1000: %.1f ms\n", ms);
            check (ms < 250.0, "GUI: cijeli prozor 1600x1000 se crta za " + juce::String (ms, 1) + " ms (softverski renderer, prag 250 ms)");
        }
        pe->setSpectralEditVisible (true);
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png;
            auto f = outDir.getChildFile ("gui_spectral_edit.png"); f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
            check (img.getWidth() == PoshtenEditor::kBaseW, "GUI: SPECTRAL EDIT overlay se otvara");
        }
        pe->setSpectralEditVisible (false);
        pe->showBrowser (poshten::kScopeSpectral);
        {
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
            juce::PNGImageFormat png;
            auto f = outDir.getChildFile ("gui_browser.png"); f.deleteFile();
            if (auto os = f.createOutputStream()) png.writeImageToStream (img, *os);
            check (pe->getBrowser().visibleEntries().size() == 300, "BROWSER: SPECTRAL prikazuje 300 fabričkih preseta");
        }
        pe->getBrowser().setVisible (false);
        ed.reset();
    }

    std::printf ("\n%s (%d gresaka)\n", fails == 0 ? "SVI TESTOVI PROSLI" : "IMA GRESAKA", fails);
    return fails == 0 ? 0 : 1;
}
