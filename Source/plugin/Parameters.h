// POSHTEN — Physical Modeling Piano by fiftyONE3
// Parameters.h : svi parametri. ID-jevi su ZAMRZNUTI od v0.4 (prefiks po engine-u: glb. phy. spc. vlt.).
// Stari ID-jevi (v0.1–v0.3) se prevode pri učitavanju projekta: legacyParamMap().
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../dsp/PoshtenSynth.h"
#include "SpectralParamTable.h"
#include <map>

namespace poshten::ids
{
// ---- GLOBAL
inline constexpr const char* master    = "glb.master";
inline constexpr const char* pbRange   = "glb.pbRange";
inline constexpr const char* mpeRange  = "glb.mpeRange";
inline constexpr const char* mpe       = "glb.mpe";
inline constexpr const char* midiOut   = "glb.midiOut";
inline constexpr const char* modTarget = "glb.modTarget";
inline constexpr const char* modDepth  = "glb.modDepth";
inline constexpr const char* modRate   = "glb.modRate";
inline constexpr const char* modSync   = "glb.modSync";
inline constexpr const char* modDiv    = "glb.modDiv";
inline constexpr const char* velCurve  = "glb.velCurve";
inline constexpr const char* tuningA4  = "glb.a4";

// ---- zajedničko za svaki engine: "<prefiks>.on", ".level", ".ch", ".keyLo", ".keyHi", ".trans", ".voices", ".A/.D/.S/.R"
inline juce::String eng (const char* prefix, const char* name) { return juce::String (prefix) + "." + name; }
inline constexpr const char* phy = "phy";
inline constexpr const char* vlt = "vlt";
inline constexpr const char* spc = "spc";

// ---- PHYSICAL
inline constexpr const char* age             = "phy.age";
inline constexpr const char* hammerHardness  = "phy.hammer";
inline constexpr const char* stringCondition = "phy.strings";
inline constexpr const char* inharmonicity   = "phy.inharm";
inline constexpr const char* tuningStability = "phy.tuning";
inline constexpr const char* detuning        = "phy.detune";
inline constexpr const char* soundboard      = "phy.soundboard";
inline constexpr const char* cabinet         = "phy.cabinet";
inline constexpr const char* sympathetic     = "phy.sympathetic";
inline constexpr const char* damper          = "phy.damper";
inline constexpr const char* dynamicRange    = "phy.dynamics";
inline constexpr const char* harmonics       = "phy.harmonics";
inline constexpr const char* mechanicalNoise = "phy.mechanics";
inline constexpr const char* performer       = "phy.performer";
inline constexpr const char* reverbMix       = "phy.reverbMix";
inline constexpr const char* reverbMode      = "phy.reverbMode";
inline constexpr const char* imperfection    = "phy.imperfection";
inline constexpr const char* seed            = "phy.seed";
inline constexpr const char* softAmount      = "phy.softAmt";
inline constexpr const char* stereoWidth     = "phy.width";

// ---- VOLTAGE: oscilatori A i B → "vlt.oA.Wave", "vlt.oB.Cutoff" ...
inline juce::String osc (int i, const char* name) { return juce::String (i == 0 ? "vlt.oA." : "vlt.oB.") + name; }
} // namespace poshten::ids

namespace poshten
{
inline const juce::StringArray& syncDivisionNames()
{
    static const juce::StringArray s { "1/1", "1/2", "1/4", "1/8", "1/16", "1/4T", "1/8T", "1/8D" };
    return s;
}
inline double syncDivisionBeats (int i)
{
    static const double b[] { 4.0, 2.0, 1.0, 0.5, 0.25, 2.0 / 3.0, 1.0 / 3.0, 0.75 };
    return b[juce::jlimit (0, 7, i)];
}

// v0.1–v0.3 → v0.4
inline const std::map<juce::String, juce::String>& legacyParamMap()
{
    static const std::map<juce::String, juce::String> m = []
    {
        std::map<juce::String, juce::String> x {
            { "masterGain", ids::master }, { "pitchBendRange", ids::pbRange }, { "mpeBendRange", ids::mpeRange },
            { "mpeEnabled", ids::mpe }, { "midiOut", ids::midiOut }, { "modTarget", ids::modTarget }, { "modDepth", ids::modDepth },
            { "modRate", ids::modRate }, { "modSync", ids::modSync }, { "modSyncDiv", ids::modDiv }, { "velocityCurve", ids::velCurve },
            { "tuningA4", ids::tuningA4 },
            { "age", ids::age }, { "hammerHardness", ids::hammerHardness }, { "stringCondition", ids::stringCondition },
            { "inharmonicity", ids::inharmonicity }, { "tuningStability", ids::tuningStability }, { "detuning", ids::detuning },
            { "soundboard", ids::soundboard }, { "cabinet", ids::cabinet }, { "sympathetic", ids::sympathetic }, { "damper", ids::damper },
            { "dynamicRange", ids::dynamicRange }, { "harmonics", ids::harmonics }, { "mechanicalNoise", ids::mechanicalNoise },
            { "performer", ids::performer }, { "reverbMix", ids::reverbMix }, { "reverbMode", ids::reverbMode },
            { "imperfection", ids::imperfection }, { "seed", ids::seed }, { "softAmount", ids::softAmount }, { "stereoWidth", ids::stereoWidth },
            { "polyphony", "phy.voices" }, { "pianoLevel", "phy.level" },
            { "pianoA", "phy.A" }, { "pianoD", "phy.D" }, { "pianoS", "phy.S" }, { "pianoR", "phy.R" } };
        // stari ADSR po oscilatoru je sada anvelopa filtera tog oscilatora
        const char* same[] { "Wave", "Level", "Oct", "Semi", "Fine", "Shape", "Drift", "Pan", "Cutoff", "Reso", "FltEnv", "Key", "Drive" };
        for (int o = 0; o < 2; ++o)
        {
            const juce::String old = "o" + juce::String (o + 1);
            for (auto* s : same) x[old + s] = ids::osc (o, s);
            x[old + "A"] = ids::osc (o, "FA"); x[old + "D"] = ids::osc (o, "FD");
            x[old + "S"] = ids::osc (o, "FS"); x[old + "R"] = ids::osc (o, "FR");
        }
        return x;
    }();
    return m;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    const PhysicalParams dp; const VoltageParams dv; const GlobalParams dg;

    auto pct = [] (const juce::String& id, const juce::String& name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (0.0f, 1.0f, 0.001f), def,
            AudioParameterFloatAttributes().withLabel ("%")
                .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })
                .withValueFromStringFunction ([] (const String& t) { return t.retainCharacters ("0123456789.-").getFloatValue() / 100.0f; }));
    };
    auto bip = [] (const juce::String& id, const juce::String& name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (-1.0f, 1.0f, 0.001f), def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.004f ? "+" : "") + String (roundToInt (v * 100.0f)) + "%"; }));
    };
    auto timeText = [] (float v, int) { return v < 1.0f ? String (roundToInt (v * 1000.0f)) + " ms" : String (v, 2) + " s"; };
    auto timeParam = [timeText] (const juce::String& id, const juce::String& name, float lo, float hi, float centre, float def)
    {
        NormalisableRange<float> r (lo, hi, 0.0001f); r.setSkewForCentre (centre);
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withLabel ("s").withStringFromValueFunction (timeText));
    };
    auto boolP = [] (const juce::String& id, const juce::String& name, bool def)
    { return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def); };
    auto intP = [] (const juce::String& id, const juce::String& name, int lo, int hi, int def, std::function<String (int, int)> txt = nullptr)
    {
        AudioParameterIntAttributes a; if (txt) a = a.withStringFromValueFunction (txt);
        return std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def, a);
    };
    const auto pm = String::fromUTF8 ("\xc2\xb1");
    auto stText = [pm] (int v, int) { return pm + String (v) + " st"; };
    auto noteText = [] (int v, int) { return MidiMessage::getMidiNoteName (v, true, true, 4); };

    // ================= GLOBAL
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::master, 1 }, "Global Master", NormalisableRange<float> (-36.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    layout.add (intP (ids::pbRange, "Pitch Bend Range", 0, 24, (int) dg.pitchBendRange, stText));
    layout.add (intP (ids::mpeRange, "MPE Bend Range", 1, 96, (int) dg.mpeBendRange, stText));
    layout.add (boolP (ids::mpe, "MPE", false));
    layout.add (boolP (ids::midiOut, "MIDI Out", true));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::modTarget, 1 }, "Mod Wheel Target", StringArray { "Vibrato", "Tremolo", "Brightness", "Age" }, dg.modTarget));
    layout.add (pct (ids::modDepth, "Mod Depth", dg.modDepth));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::modRate, 1 }, "Mod Rate", NormalisableRange<float> (0.1f, 12.0f, 0.01f, 0.5f), dg.modRateHz,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));
    layout.add (boolP (ids::modSync, "Mod Tempo Sync", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::modDiv, 1 }, "Mod Sync Division", syncDivisionNames(), 3));
    layout.add (pct (ids::velCurve, "Velocity Curve", dg.velocityCurve));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::tuningA4, 1 }, "Tuning A4", NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " Hz"; })));

    // ================= zajedničko po engine-u
    auto engineCommon = [&] (const char* p, const String& title, bool on, int maxVoices, float A, float D, float S, float R, float rLo)
    {
        layout.add (boolP (ids::eng (p, "on"), title + " On", on));
        layout.add (pct (ids::eng (p, "level"), title + " Level", 0.8f));
        layout.add (intP (ids::eng (p, "ch"), title + " MIDI Channel", 0, 16, 0, [] (int v, int) { return v == 0 ? String ("Omni") : String (v); }));
        layout.add (intP (ids::eng (p, "keyLo"), title + " Key Low", 0, 127, 0, noteText));
        layout.add (intP (ids::eng (p, "keyHi"), title + " Key High", 0, 127, 127, noteText));
        layout.add (intP (ids::eng (p, "trans"), title + " Transpose", -24, 24, 0, [] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " st"; }));
        layout.add (intP (ids::eng (p, "voices"), title + " Voices", 8, maxVoices, maxVoices));
        layout.add (timeParam (ids::eng (p, "A"), title + " Attack",  0.0f, 5.0f, 0.3f, A));
        layout.add (timeParam (ids::eng (p, "D"), title + " Decay",   0.05f, 20.0f, 2.0f, D));
        layout.add (pct       (ids::eng (p, "S"), title + " Sustain", S));
        layout.add (timeParam (ids::eng (p, "R"), title + " Release", rLo, 10.0f, 1.0f, R));
    };

    // ================= ARPEGGIATOR (Juno-60 stil), jedan po engine-u
    auto arp = [&] (const char* p, const String& title)
    {
        const ArpParams d;
        layout.add (boolP (ids::eng (p, "arpOn"), title + " Arp On", false));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::eng (p, "arpMode"), 1 }, title + " Arp Mode", StringArray { "Up", "Down", "Up/Down", "Random" }, d.mode));
        layout.add (intP (ids::eng (p, "arpRange"), title + " Arp Range", 1, 4, d.range, [] (int v, int) { return String (v) + " oct"; }));
        StringArray divs; for (int i = 0; i < 8; ++i) divs.add (arpDivisionNames()[i]);
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::eng (p, "arpDiv"), 1 }, title + " Arp Division", divs, d.division));
        layout.add (boolP (ids::eng (p, "arpSync"), title + " Arp Tempo Sync", d.sync));
        NormalisableRange<float> hr (0.5f, 30.0f, 0.01f); hr.setSkewForCentre (6.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::eng (p, "arpHz"), 1 }, title + " Arp Rate", hr, d.freeHz,
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " Hz"; })));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::eng (p, "arpGate"), 1 }, title + " Arp Gate", NormalisableRange<float> (0.05f, 1.0f, 0.001f), d.gate,
            AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })));
        layout.add (boolP (ids::eng (p, "arpHold"), title + " Arp Hold", false));
    };

    // ================= PHYSICAL
    arp (ids::phy, "Physical");
    engineCommon (ids::phy, "Physical", true, PhysicalEngine::kMaxVoices, dp.envA, dp.envD, dp.envS, dp.envR, 0.0f);
    layout.add (pct (ids::age,             "Physical Age",                  dp.age));
    layout.add (pct (ids::hammerHardness,  "Physical Hammer Hardness",      dp.hammerHardness));
    layout.add (pct (ids::stringCondition, "Physical String Condition",     dp.stringCondition));
    layout.add (pct (ids::inharmonicity,   "Physical String Inharmonicity", dp.inharmonicity));
    layout.add (pct (ids::tuningStability, "Physical Tuning Stability",     dp.tuningStability));
    layout.add (pct (ids::detuning,        "Physical Detuning",             dp.detuning));
    layout.add (pct (ids::soundboard,      "Physical Soundboard",           dp.soundboard));
    layout.add (pct (ids::cabinet,         "Physical Cabinet",              dp.cabinet));
    layout.add (pct (ids::sympathetic,     "Physical Sympathetic",          dp.sympathetic));
    layout.add (pct (ids::damper,          "Physical Damper",               dp.damper));
    layout.add (pct (ids::dynamicRange,    "Physical Dynamic Range",        dp.dynamicRange));
    {
        NormalisableRange<float> hr (1.0f, 512.0f, 1.0f); hr.setSkewForCentre (32.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::harmonics, 1 }, "Physical Harmonics", hr, 512.0f,
            AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)); })
                                           .withValueFromStringFunction ([] (const String& t) { return t.getFloatValue(); })));
    }
    layout.add (pct (ids::mechanicalNoise, "Physical Mechanical Noise",     dp.mechanicalNoise));
    layout.add (pct (ids::performer,       "Physical Performer",            dp.performer));
    layout.add (pct (ids::reverbMix,       "Physical Reverb Mix",           dp.reverbMix));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::reverbMode, 1 }, "Physical Reverb Mode", StringArray { "Room", "Hall", "Cathedral" }, dp.reverbMode));
    layout.add (pct (ids::imperfection,    "Physical Random Imperfection",  dp.imperfection));
    layout.add (intP (ids::seed,           "Physical Seed", 1, 99999, (int) dp.seed));
    layout.add (pct (ids::softAmount,      "Physical Soft Pedal Amount",    dp.softPedalAmount));
    layout.add (pct (ids::stereoWidth,     "Physical Stereo Width",         dp.stereoWidth));

    // ================= SPECTRAL
    {
        const SpectralParams ds;
        arp (ids::spc, "Spectral");
        engineCommon (ids::spc, "Spectral", false, SpectralEngine::kMaxVoices, ds.envA, ds.envD, ds.envS, ds.envR, 0.0f);
        for (const auto& d : spectralParamTable())
        {
            const String id (d.id), name (d.name);
            switch (d.kind)
            {
                case SpcKind::Pct: layout.add (pct (id, name, d.def)); break;
                case SpcKind::Bip: layout.add (bip (id, name, d.def)); break;
                case SpcKind::Int: layout.add (intP (id, name, (int) d.lo, (int) d.hi, (int) d.def)); break;
                case SpcKind::Choice:
                {
                    StringArray c;
                    for (int i = 0; i <= (int) d.hi; ++i) c.add (id == "spc.type" ? spectralTypeNames()[i] : spectralModNames()[i]);
                    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, (int) d.def));
                    break;
                }
                case SpcKind::Sec: layout.add (timeParam (id, name, d.lo, d.hi, d.centre, d.def)); break;
                case SpcKind::Hz:
                case SpcKind::Db:
                case SpcKind::Float:
                {
                    NormalisableRange<float> r (d.lo, d.hi, 0.001f); if (d.centre > 0) r.setSkewForCentre (d.centre);
                    const auto k = d.kind;
                    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, d.def,
                        AudioParameterFloatAttributes().withLabel (k == SpcKind::Hz ? "Hz" : k == SpcKind::Db ? "dB" : "")
                            .withStringFromValueFunction ([k] (float v, int)
                            {
                                if (k == SpcKind::Hz) return v < 1000.0f ? String (roundToInt (v)) + " Hz" : String (v / 1000.0f, 2) + " kHz";
                                if (k == SpcKind::Db) return (v > 0.04f ? "+" : "") + String (v, 1) + " dB";
                                return String (v, 2);
                            })));
                    break;
                }
            }
        }
    }

    // ================= VOLTAGE
    arp (ids::vlt, "Voltage");
    engineCommon (ids::vlt, "Voltage", false, VoltageEngine::kMaxVoices, dv.ampA, dv.ampD, dv.ampS, dv.ampR, 0.001f);
    // interakcija oscilatora
    layout.add (boolP ("vlt.sync", "Voltage Osc Sync", false));
    layout.add (pct ("vlt.fm", "Voltage FM A>B", 0.0f));
    layout.add (pct ("vlt.ring", "Voltage Ring Mod", 0.0f));
    // SHIMMER
    {
        const ShimmerParams sh;
        NormalisableRange<float> hz (200.0f, 18000.0f, 1.0f); hz.setSkewForCentre (3000.0f);
        NormalisableRange<float> lz (20.0f, 1000.0f, 1.0f); lz.setSkewForCentre (150.0f);
        auto hzText = [] (float v, int) { return v < 1000.0f ? String (roundToInt (v)) + " Hz" : String (v / 1000.0f, 2) + " kHz"; };
        layout.add (boolP ("vlt.shOn", "Voltage Shimmer On", false));
        layout.add (pct ("vlt.shAmount", "Voltage Shimmer Amount", sh.amount));
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "vlt.shPitch", 1 }, "Voltage Shimmer Pitch", StringArray { "-12", "+5", "+7", "+12", "+19", "+24" }, sh.pitch));
        layout.add (pct ("vlt.shPitchFb", "Voltage Shimmer Pitch Feedback", sh.pitchFeedback));
        layout.add (pct ("vlt.shSize", "Voltage Shimmer Size", sh.size));
        layout.add (timeParam ("vlt.shDecay", "Voltage Shimmer Decay", 0.5f, 30.0f, 5.0f, sh.decay));
        layout.add (pct ("vlt.shDiff", "Voltage Shimmer Diffusion", sh.diffusion));
        layout.add (pct ("vlt.shMod", "Voltage Shimmer Modulation", sh.modulation));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vlt.shHigh", 1 }, "Voltage Shimmer High Freq", hz, sh.highFreq, AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vlt.shLow", 1 }, "Voltage Shimmer Low Freq", lz, sh.lowFreq, AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText)));
        layout.add (pct ("vlt.shMix", "Voltage Shimmer Mix", sh.mix));
        layout.add (pct ("vlt.shWidth", "Voltage Shimmer Width", sh.width));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "vlt.shFb", 1 }, "Voltage Shimmer Feedback", NormalisableRange<float> (0.0f, 0.9f, 0.001f), sh.feedback,
            AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })));
    }
    StringArray waves; for (int i = 0; i < (int) OscWave::Count; ++i) waves.add (oscWaveNames()[i]);
    for (int o = 0; o < 2; ++o)
    {
        const String n = o == 0 ? "Voltage Osc A " : "Voltage Osc B ";
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ids::osc (o, "Wave"), 1 }, n + "Wave", waves, dv.wave[o]));
        layout.add (pct (ids::osc (o, "Level"), n + "Level", dv.level[o]));
        layout.add (intP (ids::osc (o, "Oct"), n + "Octave", -3, 3, dv.octave[o], [] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " oct"; }));
        layout.add (intP (ids::osc (o, "Semi"), n + "Semi", -12, 12, dv.semi[o], [] (int v, int) { return (v > 0 ? "+" : "") + String (v) + " st"; }));
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::osc (o, "Fine"), 1 }, n + "Fine", NormalisableRange<float> (-50.0f, 50.0f, 0.1f), dv.fine[o],
            AudioParameterFloatAttributes().withLabel ("ct").withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " ct"; })));
        layout.add (pct (ids::osc (o, "Shape"), n + "Shape", dv.shape[o]));
        layout.add (pct (ids::osc (o, "Drift"), n + "Analog Drift", dv.drift[o]));
        layout.add (bip (ids::osc (o, "Pan"), n + "Pan", dv.pan[o]));
        NormalisableRange<float> fr (20.0f, 20000.0f, 0.1f); fr.setSkewForCentre (1000.0f);
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { ids::osc (o, "Cutoff"), 1 }, n + "Cutoff", fr, dv.cutoff[o],
            AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return v < 1000.0f ? String (roundToInt (v)) + " Hz" : String (v / 1000.0f, 2) + " kHz"; })));
        layout.add (pct (ids::osc (o, "Reso"), n + "Resonance", dv.resonance[o]));
        layout.add (bip (ids::osc (o, "FltEnv"), n + "Filter Env Amount", dv.filterEnv[o]));
        layout.add (pct (ids::osc (o, "Key"), n + "Filter Keytrack", dv.keytrack[o]));
        layout.add (pct (ids::osc (o, "Drive"), n + "Filter Drive", dv.drive[o]));
        layout.add (timeParam (ids::osc (o, "FA"), n + "Filter Attack",  0.0005f, 10.0f, 0.5f, dv.fA[o]));
        layout.add (timeParam (ids::osc (o, "FD"), n + "Filter Decay",   0.001f, 15.0f, 1.0f, dv.fD[o]));
        layout.add (pct       (ids::osc (o, "FS"), n + "Filter Sustain", dv.fS[o]));
        layout.add (timeParam (ids::osc (o, "FR"), n + "Filter Release", 0.001f, 15.0f, 1.0f, dv.fR[o]));
    }
    return layout;
}

} // namespace poshten
