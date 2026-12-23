// POSHTEN — Physical Modeling Piano by fiftyONE3
// PluginProcessor.cpp
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../presets/EnginePresets.h"

using namespace poshten;

namespace
{
const char* const kGlobalIds[] { ids::master, ids::pbRange, ids::mpeRange, ids::mpe, ids::midiOut, ids::modTarget,
                                 ids::modDepth, ids::modRate, ids::modSync, ids::modDiv, ids::velCurve, ids::tuningA4 };
enum { gMaster, gPb, gMpeR, gMpe, gMidiOut, gModT, gModD, gModR, gModS, gModDiv, gVel, gA4 };
const char* const kCommonNames[] { "on", "level", "ch", "keyLo", "keyHi", "trans", "voices", "A", "D", "S", "R" };
const char* const kPhyIds[] { ids::age, ids::hammerHardness, ids::stringCondition, ids::inharmonicity, ids::tuningStability,
                              ids::detuning, ids::soundboard, ids::cabinet, ids::sympathetic, ids::damper, ids::dynamicRange,
                              ids::harmonics, ids::mechanicalNoise, ids::performer, ids::reverbMix, ids::reverbMode,
                              ids::imperfection, ids::seed, ids::softAmount, ids::stereoWidth };
const char* const kOscNames[] { "Wave", "Level", "Oct", "Semi", "Fine", "Shape", "Drift", "Pan", "Cutoff", "Reso", "FltEnv",
                                "Key", "Drive", "FA", "FD", "FS", "FR" };
const char* const kArpNames[] { "arpOn", "arpMode", "arpRange", "arpDiv", "arpSync", "arpHz", "arpGate", "arpHold" };
const char* const kVxIds[] { "vlt.sync", "vlt.fm", "vlt.ring", "vlt.shOn", "vlt.shAmount", "vlt.shPitch", "vlt.shPitchFb", "vlt.shSize",
                             "vlt.shDecay", "vlt.shDiff", "vlt.shMod", "vlt.shHigh", "vlt.shLow", "vlt.shMix", "vlt.shWidth", "vlt.shFb" };
inline float ld (std::atomic<float>* p) { return p->load (std::memory_order_relaxed); }
} // namespace

PoshtenProcessor::PoshtenProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "POSHTEN", createParameterLayout())
{
    cacheParameterPointers();
    // početno stanje VOLTAGE odgovara stvarnim presetima oscilatora (OSC A: String Machine, OSC B: Warm Saw)
    applyOscPreset (0, 62);
    applyOscPreset (1, 1);
    midiOutBuf.ensureSize (16384);
    startTimerHz (100);
}

PoshtenProcessor::~PoshtenProcessor() { stopTimer(); }

void PoshtenProcessor::cacheParameterPointers()
{
    auto get = [this] (const juce::String& id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };
    for (int i = 0; i < kNumGlobal; ++i) rGlb[i] = get (kGlobalIds[i]);
    for (int i = 0; i < kNumCommon; ++i) { rPhyC[i] = get (ids::eng (ids::phy, kCommonNames[i])); rVltC[i] = get (ids::eng (ids::vlt, kCommonNames[i])); }
    for (int i = 0; i < kNumPhy; ++i) rPhy[i] = get (kPhyIds[i]);
    for (int o = 0; o < 2; ++o) for (int i = 0; i < kNumOsc; ++i) rOsc[o][i] = get (ids::osc (o, kOscNames[i]));
    for (int i = 0; i < kNumCommon; ++i) rSpcC[i] = get (ids::eng (ids::spc, kCommonNames[i]));
    const char* const pre[3] { ids::phy, ids::spc, ids::vlt };
    for (int e = 0; e < 3; ++e) for (int i = 0; i < kNumArp; ++i) rArp[e][i] = get (ids::eng (pre[e], kArpNames[i]));
    for (const auto& d : spectralParamTable()) rSpc.push_back (get (d.id));
    for (int i = 0; i < kNumVx; ++i) rVx[i] = get (kVxIds[i]);
}

bool PoshtenProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void PoshtenProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    scratch.assign ((size_t) juce::jmax (512, samplesPerBlock * 2), 0.0f);
    updateEngineParams();
    if (sampleRate != lastSampleRate)
    {
        synth.prepare (sampleRate);          // alokacija samo kad se promijeni sample rate (van audio niti)
        lastSampleRate = sampleRate;
    }
    updateEngineParams();
    setLatencySamples (synth.latencySamples());
}

void PoshtenProcessor::updateEngineParams()
{
    // ---- global
    GlobalParams g;
    g.masterGainDb   = ld (rGlb[gMaster]);
    g.pitchBendRange = ld (rGlb[gPb]);
    g.mpeBendRange   = ld (rGlb[gMpeR]);
    g.mpe            = ld (rGlb[gMpe]) > 0.5f;
    g.modTarget      = (int) ld (rGlb[gModT]);
    g.modDepth       = ld (rGlb[gModD]);
    g.modRateHz      = ld (rGlb[gModR]);
    g.velocityCurve  = ld (rGlb[gVel]);
    g.tuningA4       = ld (rGlb[gA4]);
    if (ld (rGlb[gModS]) > 0.5f)                       // modulacija sinhronizovana sa tempom DAW-a
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                const double bpm = pos->getBpm().orFallback (120.0);
                const double beats = syncDivisionBeats ((int) ld (rGlb[gModDiv]));
                g.modRateHz = (float) (bpm / 60.0 / beats);
                if (pos->getIsPlaying())
                    if (auto ppq = pos->getPpqPosition()) synth.setLfoPhase (*ppq / beats);
            }
    synth.setGlobal (g);

    auto routing = [] (std::atomic<float>* const* c)
    {
        EngineRouting r;
        r.on = ld (c[kOn]) > 0.5f; r.level = ld (c[kLevel]); r.channel = (int) ld (c[kCh]);
        r.keyLow = (int) ld (c[kKeyLo]); r.keyHigh = (int) ld (c[kKeyHi]); r.transpose = (int) ld (c[kTrans]);
        return r;
    };

    // ---- PHYSICAL
    PhysicalParams p;
    p.routing = routing (rPhyC);
    p.maxVoices = (int) ld (rPhyC[kVoices]);
    p.envA = ld (rPhyC[kA]); p.envD = ld (rPhyC[kD]); p.envS = ld (rPhyC[kS]); p.envR = ld (rPhyC[kR]);
    p.age = ld (rPhy[0]); p.hammerHardness = ld (rPhy[1]); p.stringCondition = ld (rPhy[2]); p.inharmonicity = ld (rPhy[3]);
    p.tuningStability = ld (rPhy[4]); p.detuning = ld (rPhy[5]); p.soundboard = ld (rPhy[6]); p.cabinet = ld (rPhy[7]);
    p.sympathetic = ld (rPhy[8]); p.damper = ld (rPhy[9]); p.dynamicRange = ld (rPhy[10]); p.harmonics = ld (rPhy[11]);
    p.mechanicalNoise = ld (rPhy[12]); p.performer = ld (rPhy[13]); p.reverbMix = ld (rPhy[14]); p.reverbMode = (int) ld (rPhy[15]);
    p.imperfection = ld (rPhy[16]); p.seed = (uint32_t) ld (rPhy[17]); p.softPedalAmount = ld (rPhy[18]); p.stereoWidth = ld (rPhy[19]);
    p.tuningA4 = g.tuningA4;
    synth.setPhysical (p);

    // ---- VOLTAGE
    VoltageParams v;
    v.routing = routing (rVltC);
    v.maxVoices = (int) ld (rVltC[kVoices]);
    v.ampA = ld (rVltC[kA]); v.ampD = ld (rVltC[kD]); v.ampS = ld (rVltC[kS]); v.ampR = ld (rVltC[kR]);
    for (int o = 0; o < 2; ++o)
    {
        auto* r = rOsc[o];
        v.wave[o] = (int) ld (r[0]); v.level[o] = ld (r[1]); v.octave[o] = (int) ld (r[2]); v.semi[o] = (int) ld (r[3]);
        v.fine[o] = ld (r[4]); v.shape[o] = ld (r[5]); v.drift[o] = ld (r[6]); v.pan[o] = ld (r[7]);
        v.cutoff[o] = ld (r[8]); v.resonance[o] = ld (r[9]); v.filterEnv[o] = ld (r[10]); v.keytrack[o] = ld (r[11]); v.drive[o] = ld (r[12]);
        v.fA[o] = ld (r[13]); v.fD[o] = ld (r[14]); v.fS[o] = ld (r[15]); v.fR[o] = ld (r[16]);
    }
    v.oscSync = ld (rVx[0]) > 0.5f; v.fm = ld (rVx[1]); v.ring = ld (rVx[2]);
    auto& sh = v.shimmer;
    sh.on = ld (rVx[3]) > 0.5f; sh.amount = ld (rVx[4]); sh.pitch = (int) ld (rVx[5]); sh.pitchFeedback = ld (rVx[6]);
    sh.size = ld (rVx[7]); sh.decay = ld (rVx[8]); sh.diffusion = ld (rVx[9]); sh.modulation = ld (rVx[10]);
    sh.highFreq = ld (rVx[11]); sh.lowFreq = ld (rVx[12]); sh.mix = ld (rVx[13]); sh.width = ld (rVx[14]); sh.feedback = ld (rVx[15]);
    v.mpeBendRange = g.mpeBendRange;
    synth.setVoltage (v);

    // ---- SPECTRAL
    SpectralParams sp;
    sp.routing = routing (rSpcC);
    sp.maxVoices = (int) ld (rSpcC[kVoices]);
    sp.envA = ld (rSpcC[kA]); sp.envD = ld (rSpcC[kD]); sp.envS = ld (rSpcC[kS]); sp.envR = ld (rSpcC[kR]);
    {
        const auto& t = spectralParamTable();
        for (size_t i = 0; i < t.size(); ++i)
        {
            const float x = ld (rSpc[i]);
            if (t[i].f) sp.*(t[i].f) = x; else sp.*(t[i].i) = juce::roundToInt (x);
        }
    }
    synth.setSpectral (sp);

    // ---- ARPEGGIATORI i transport DAW-a
    for (int e = 0; e < 3; ++e)
    {
        auto* a = rArp[e];
        ArpParams ap;
        ap.on = ld (a[aOn]) > 0.5f; ap.mode = (int) ld (a[aMode]); ap.range = (int) ld (a[aRange]); ap.division = (int) ld (a[aDiv]);
        ap.sync = ld (a[aSync]) > 0.5f; ap.freeHz = ld (a[aHz]); ap.gate = ld (a[aGate]); ap.hold = ld (a[aHold]) > 0.5f;
        synth.setArp (e, ap);
    }
}

void PoshtenProcessor::handleMidi (const juce::MidiMessage& m, juce::MidiBuffer& out, int pos)
{
    const bool mpe = ld (rGlb[gMpe]) > 0.5f;
    const int ch = m.getChannel();
    const bool member = mpe && ch >= 2;     // MPE lower zone: kanal 1 = master, 2–16 = članovi
    bool thru = true;

    if (m.isNoteOn())             synth.noteOn (m.getNoteNumber(), m.getFloatVelocity(), ch);
    else if (m.isNoteOff())       synth.noteOff (m.getNoteNumber(), ch);
    else if (m.isPitchWheel())
    {
        const float norm = juce::jlimit (-1.0f, 1.0f, (float) (m.getPitchWheelValue() - 8192) / 8191.0f);
        if (member) synth.setChannelBend (ch, norm);
        else { synth.setPitchBend (norm); uiBend.store (norm); }
    }
    else if (m.isController())
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        if (midiLearn.handleController (cc, v)) thru = false;
        else switch (cc)
        {
            case 1:   synth.setModWheel (v / 127.0f); uiMod.store (v / 127.0f); break;
            case 11:  synth.setExpression (v / 127.0f); break;
            case 64:  synth.setSustain (v / 127.0f); uiSustain.store (v / 127.0f); break;
            case 66:  sostenutoDown = v >= 64; synth.setSostenuto (sostenutoDown); uiSostenuto.store (sostenutoDown); break;
            case 67:  synth.setSoftPedal (v / 127.0f); uiSoft.store (v / 127.0f); break;
            case 74:  if (member || ! mpe) synth.setChannelTimbre (ch, v / 127.0f); break;
            case 120: synth.allSoundOff(); break;
            case 121: synth.setModWheel (0); synth.setPitchBend (0); synth.setExpression (1); break;
            case 123: synth.allNotesOff(); break;
            default: break;
        }
    }
    else if (m.isChannelPressure()) synth.setChannelPressure (ch, m.getChannelPressureValue() / 127.0f);
    else if (m.isAllNotesOff())     synth.allNotesOff();

    if (thru) out.addEvent (m, pos);
}

void PoshtenProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();

    updateEngineParams();
    {
        double bpm = 120.0, ppq = -1.0; bool playing = false;
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                playing = pos->getIsPlaying();
                if (auto q = pos->getPpqPosition()) ppq = *q;
            }
        synth.setTransport (bpm, ppq, playing);
    }
    guiMidi.popInto (midi);                 // GUI točkovi i pedale (lock-free)

    midiOutBuf.clear();                     // unaprijed alociran bafer: bez alokacije u audio niti
    float* L = buffer.getWritePointer (0);
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    if (! R && (int) scratch.size() < n) { buffer.clear(); return; }   // ne bi smjelo da se desi (prepareToPlay)
    float* RR = R ? R : scratch.data();

    int pos = 0;
    for (const auto meta : midi)            // sample-tačna obrada MIDI događaja
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > pos) { synth.process (L + pos, RR + pos, at - pos); pos = at; }
        handleMidi (meta.getMessage(), midiOutBuf, at);
    }
    if (pos < n) synth.process (L + pos, RR + pos, n - pos);
    if (! R) for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + RR[i]);
    for (int c = 2; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);

    midi.clear();
    if (ld (rGlb[gMidiOut]) > 0.5f)
    {
        midiLearn.appendFeedback (midiOutBuf);
        midi.swapWith (midiOutBuf);
    }

    uiVoicesPhy.store (synth.activeVoices (kPhysical));
    uiVoicesVlt.store (synth.activeVoices (kVoltage));
    uiVoicesSpc.store (synth.activeVoices (kSpectral));
    uiVoices.store (uiVoicesPhy.load() + uiVoicesVlt.load() + uiVoicesSpc.load());
    uiLevel.store (buffer.getMagnitude (0, 0, n));
    uiLimiter.store (synth.getLimiterGain());
    uiSafetyResets.store (synth.getSafetyResets());
}

//==============================================================================
static void setParam (juce::AudioProcessorValueTreeState& s, const juce::String& id, float plain)
{
    if (auto* prm = s.getParameter (id))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
        prm->endChangeGesture();
    }
}

void PoshtenProcessor::applyPresetValues (const FactoryPreset& p)
{
    const char* const* idsArr = presetParamIds();
    for (int i = 0; i < 16; ++i) setParam (apvts, idsArr[i], p.v[i]);
    setParam (apvts, ids::reverbMode, (float) p.reverbMode);
    setPresetName (p.name);
}

void PoshtenProcessor::applyOscPreset (int o, int index)
{
    if (o < 0 || o > 1 || index < 0 || index >= kNumOscPresets) return;
    oscPresetIndex[o].store (index);
    const auto& p = oscPresets()[index];
    setEnginePresetName (2, juce::String (oscPresets()[oscPresetIndex[0].load()].name) + " + " + oscPresets()[oscPresetIndex[1].load()].name, -1);
    auto set = [this, o] (const char* name, float v) { setParam (apvts, ids::osc (o, name), v); };
    set ("Wave", (float) p.wave); set ("Oct", (float) p.octave); set ("Semi", (float) p.semi); set ("Fine", p.fine);
    set ("Shape", p.shape); set ("Drift", p.drift); set ("Pan", p.pan);

    // filter i anvelopa filtera po kategoriji izvora (+ prilagođavanje po imenu preseta)
    struct Cat { float cutoff, reso, env, a, d, s, r; };
    static const Cat cat[(int) OscWave::Count] {
        { 9000, 0.00f, 0.00f, 0.010f, 0.8f, 0.90f, 0.5f },   // Sine
        { 8000, 0.05f, 0.05f, 0.010f, 0.8f, 0.90f, 0.5f },   // Triangle
        { 3500, 0.20f, 0.30f, 0.010f, 0.6f, 0.80f, 0.5f },   // Saw
        { 3000, 0.15f, 0.20f, 0.010f, 0.5f, 0.80f, 0.4f },   // Square
        { 3200, 0.20f, 0.25f, 0.020f, 0.6f, 0.75f, 0.6f },   // Pulse
        { 5000, 0.15f, 0.20f, 0.050f, 0.8f, 0.85f, 0.9f },   // SuperSaw
        { 9000, 0.00f, 0.00f, 0.003f, 0.2f, 1.00f, 0.08f },  // Organ
        { 4000, 0.10f, 0.15f, 0.500f, 1.2f, 0.85f, 1.5f },   // Strings
        { 5000, 0.05f, 0.10f, 0.600f, 1.2f, 0.85f, 1.6f },   // Choir
        { 4000, 0.25f, 0.40f, 0.005f, 0.4f, 0.70f, 0.3f },   // SyncSaw
        { 10000,0.00f, 0.05f, 0.002f, 2.5f, 0.00f, 1.8f },   // FM Bell
        { 6000, 0.30f, 0.30f, 0.300f, 1.0f, 0.60f, 1.0f } }; // Noise
    Cat c = cat[juce::jlimit (0, (int) OscWave::Count - 1, p.wave)];
    const juce::String nm (p.name);
    if (nm.containsIgnoreCase ("Pad") || nm.containsIgnoreCase ("Slow") || nm.containsIgnoreCase ("Lush")) { c.a = juce::jmax (c.a, 0.8f); c.r = juce::jmax (c.r, 1.8f); }
    if (nm.containsIgnoreCase ("Bass")) { c.cutoff *= 0.5f; c.a = 0.003f; c.r = 0.2f; c.s = 0.9f; }
    if (nm.containsIgnoreCase ("Lead") || nm.containsIgnoreCase ("Scream")) c.reso = juce::jmin (0.6f, c.reso + 0.15f);
    if (nm.containsIgnoreCase ("Brass")) { c.a = 0.06f; c.env = 0.45f; c.cutoff = 1800; }
    set ("Cutoff", c.cutoff); set ("Reso", c.reso); set ("FltEnv", c.env);
    set ("FA", c.a); set ("FD", c.d); set ("FS", c.s); set ("FR", c.r);
}

void PoshtenProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= kNumFactoryPresets) return;
    currentProgram = index;
    applyPresetValues (factoryPresets()[index]);

    // ADSR klavira i VOLTAGE: podrazumijevano, VOLTAGE isključen osim u hibridnim presetima
    const PhysicalParams dp; const VoltageParams dv;
    setParam (apvts, "phy.A", dp.envA); setParam (apvts, "phy.D", dp.envD); setParam (apvts, "phy.S", dp.envS); setParam (apvts, "phy.R", dp.envR);
    setParam (apvts, "phy.on", 1.0f); setParam (apvts, "phy.level", 0.8f);
    setParam (apvts, "vlt.on", 0.0f);
    setParam (apvts, "spc.on", 0.0f);
    for (auto* e : { "phy", "spc", "vlt" }) setParam (apvts, ids::eng (e, "arpOn"), 0.0f);
    setParam (apvts, "vlt.sync", 0.0f); setParam (apvts, "vlt.fm", 0.0f); setParam (apvts, "vlt.ring", 0.0f); setParam (apvts, "vlt.shOn", 0.0f);
    if (auto* l = findLayerPreset (index))
    {
        auto byName = [] (const char* n) { for (int i = 0; i < kNumOscPresets; ++i) if (juce::String (oscPresets()[i].name) == n) return i; return 0; };
        applyOscPreset (0, byName (l->osc1)); applyOscPreset (1, byName (l->osc2));
        setParam (apvts, ids::osc (0, "Level"), l->o1Level); setParam (apvts, ids::osc (1, "Level"), l->o2Level);
        setParam (apvts, "phy.level", 0.8f * l->pianoLevel);
        for (int o = 0; o < 2; ++o)
        {
            setParam (apvts, ids::osc (o, "Cutoff"), l->cutoff); setParam (apvts, ids::osc (o, "Reso"), l->reso);
            setParam (apvts, ids::osc (o, "FltEnv"), l->fenv);
        }
        setParam (apvts, "vlt.A", l->ampA); setParam (apvts, "vlt.D", l->ampD); setParam (apvts, "vlt.S", l->ampS); setParam (apvts, "vlt.R", l->ampR);
        setParam (apvts, "vlt.on", 1.0f); setParam (apvts, "vlt.level", 0.8f);
        setParam (apvts, "phy.R", l->pianoR);
    }
    setEnginePresetName (0, factoryPresets()[index].name, -1);
}

const juce::String PoshtenProcessor::getProgramName (int index)
{
    return (index >= 0 && index < kNumFactoryPresets) ? juce::String (factoryPresets()[index].name) : juce::String();
}

//==============================================================================
// preseti engine-a
juce::String PoshtenProcessor::getEnginePresetName (int e) const
{
    const juce::SpinLock::ScopedLockType l (nameLock);
    return enginePresetName[juce::jlimit (0, 2, e)];
}

void PoshtenProcessor::setEnginePresetName (int e, const juce::String& name, int factoryIndex)
{
    e = juce::jlimit (0, 2, e);
    {
        const juce::SpinLock::ScopedLockType l (nameLock);
        enginePresetName[e] = name;
    }
    enginePresetIndex[e].store (factoryIndex);
}

void PoshtenProcessor::applyEngineValues (int e, const std::vector<float>& v)
{
    const auto& r = poshten::presets::rules (e);
    for (size_t i = 0; i < r.params.size() && i < v.size(); ++i)
        if (auto* p = apvts.getParameter (r.params[i]))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (v[i]));
            p->endChangeGesture();
        }
}

void PoshtenProcessor::loadEnginePreset (int e, int index)
{
    const auto* p = poshten::presets::preset (e, index);
    if (p == nullptr) return;
    applyEngineValues (e, poshten::presets::presetValues (e, index));
    setEnginePresetName (e, juce::String::fromUTF8 (p->name), index);
}

void PoshtenProcessor::stepEnginePreset (int e, int delta)
{
    const int n = poshten::presets::numPresets (e);
    if (n == 0) return;
    const int cur = getEnginePresetIndex (e);
    loadEnginePreset (e, cur < 0 ? (delta > 0 ? 0 : n - 1) : (cur + delta + n) % n);
}

void PoshtenProcessor::randomizeEngine (int e, juce::uint64 seed)
{
    int cat = 0;
    auto v = poshten::presets::intelligentRandom (e, seed, &cat);
    if (v.empty()) return;
    applyEngineValues (e, v);
    setEnginePresetName (e, juce::String::fromUTF8 ("Random · ") + juce::String::fromUTF8 (poshten::presets::rules (e).categories[(size_t) cat].name.c_str()), -1);
}

// globalni inteligentni RANDOM: svaki uključeni engine dobija nov zvuk iz pravila svoje kategorije;
// miks (LEVEL), rutiranje, ARP i globalne kontrole ostaju kako ih je korisnik namjestio
void PoshtenProcessor::randomizeGlobal()
{
    const char* pre[3] { ids::phy, ids::spc, ids::vlt };
    bool any = false;
    for (int e = 0; e < 3; ++e) any |= apvts.getRawParameterValue (ids::eng (pre[e], "on"))->load() > 0.5f;
    if (! any) setParam (apvts, ids::eng (ids::phy, "on"), 1.0f);
    juce::StringArray parts;
    for (int e = 0; e < 3; ++e)
        if (apvts.getRawParameterValue (ids::eng (pre[e], "on"))->load() > 0.5f)
        {
            randomizeEngine (e, (juce::uint64) presetRandom.nextInt64());
            parts.add (getEnginePresetName (e).fromFirstOccurrenceOf (juce::String::fromUTF8 ("· "), false, false));
        }
    setPresetName (juce::String::fromUTF8 ("Random · ") + parts.joinIntoString (" + "));
}

void PoshtenProcessor::applyFullState (juce::ValueTree t, const juce::String& name)
{
    if (! t.hasType (apvts.state.getType())) return;
    migrateLegacyState (t);
    for (auto c : t)
        if (c.hasType ("PARAM"))
            if (auto* rp = apvts.getParameter (c.getProperty ("id").toString()))
            {
                // parametar bez zapisane vrijednosti = nije mijenjan → podrazumijevana vrijednost (ne 0)
                const float norm = c.hasProperty ("value") ? rp->convertTo0to1 ((float) c.getProperty ("value")) : rp->getDefaultValue();
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (norm);
                rp->endChangeGesture();
            }
    oscPresetIndex[0].store ((int) t.getProperty ("osc1Preset", oscPresetIndex[0].load()));
    oscPresetIndex[1].store ((int) t.getProperty ("osc2Preset", oscPresetIndex[1].load()));
    for (int e = 0; e < 3; ++e)
        if (t.hasProperty ("enginePreset" + juce::String (e)))
            setEnginePresetName (e, t.getProperty ("enginePreset" + juce::String (e)).toString(), -1);
    setPresetName (name);
}

// v0.1–v0.3 → v0.4: preimenovanje ID-jeva, VOLTAGE uključen ako je neki oscilator bio čujan
void PoshtenProcessor::migrateLegacyState (juce::ValueTree& t)
{
    if ((int) t.getProperty ("stateVersion", 1) >= 2) return;
    const auto& map = legacyParamMap();
    bool anyOsc = false;
    for (auto c : t)
    {
        if (! c.hasType ("PARAM")) continue;
        const auto oldId = c.getProperty ("id").toString();
        auto it = map.find (oldId);
        if (it == map.end()) continue;
        c.setProperty ("id", it->second, nullptr);
        if ((oldId == "o1Level" || oldId == "o2Level") && (float) c.getProperty ("value") > 0.0005f) anyOsc = true;
        if (oldId == "pianoLevel") c.setProperty ("value", 0.8f * (float) c.getProperty ("value"), nullptr);
    }
    juce::ValueTree on ("PARAM"); on.setProperty ("id", "vlt.on", nullptr); on.setProperty ("value", anyOsc ? 1.0f : 0.0f, nullptr);
    t.addChild (on, -1, nullptr);
    t.setProperty ("stateVersion", 2, nullptr);
}

void PoshtenProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("MIDILEARN"), nullptr);
    state.addChild (midiLearn.toValueTree(), -1, nullptr);
    state.setProperty ("stateVersion", 2, nullptr);
    if (editorScale.load() > 0.0f) state.setProperty ("editorScale", editorScale.load(), nullptr);
    state.setProperty ("presetName", getPresetName(), nullptr);
    state.setProperty ("osc1Preset", oscPresetIndex[0].load(), nullptr);
    state.setProperty ("osc2Preset", oscPresetIndex[1].load(), nullptr);
    for (int e = 0; e < 3; ++e)
    {
        state.setProperty ("enginePreset" + juce::String (e), getEnginePresetName (e), nullptr);
        state.setProperty ("enginePresetIdx" + juce::String (e), getEnginePresetIndex (e), nullptr);
    }
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, destData);
}

void PoshtenProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto t = juce::ValueTree::fromXml (*xml);
        if (! t.hasType (apvts.state.getType())) return;
        migrateLegacyState (t);
        // MIDI Learn mapiranja čuvaju ID parametra → i njih prevodimo
        auto learn = t.getChildWithName ("MIDILEARN");
        for (auto m : learn)
        {
            auto it = legacyParamMap().find (m.getProperty ("param").toString());
            if (it != legacyParamMap().end()) m.setProperty ("param", it->second, nullptr);
        }
        midiLearn.fromValueTree (learn);
        if (t.hasProperty ("editorScale")) editorScale.store (juce::jlimit (0.5f, 1.5f, (float) t.getProperty ("editorScale")));
        setPresetName (t.getProperty ("presetName", "Concert Upright").toString());
        oscPresetIndex[0].store ((int) t.getProperty ("osc1Preset", 62));
        oscPresetIndex[1].store ((int) t.getProperty ("osc2Preset", 1));
        for (int e = 0; e < 3; ++e)
            if (t.hasProperty ("enginePreset" + juce::String (e)))
                setEnginePresetName (e, t.getProperty ("enginePreset" + juce::String (e)).toString(), (int) t.getProperty ("enginePresetIdx" + juce::String (e), -1));
        t.removeChild (t.getChildWithName ("MIDILEARN"), nullptr);
        apvts.replaceState (t);

        // Prekidači i izbori (AudioParameterBool/Choice/Int) čuvaju sirovu vrijednost koju je host poslao (npr. 0.544 = ON).
        // replaceState ih ne dira kad se logička vrijednost ne mijenja, pa bi host i posle učitavanja projekta vidio 0.544
        // umjesto 1.0 (pluginval: "Plugin state restoration"). Zato se posle vraćanja stanja svaka vrijednost
        // svodi na dozvoljeni korak i javlja hostu.
        for (auto* p : getParameters())
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                const float raw = rp->getValue();
                const float legal = rp->convertTo0to1 (rp->convertFrom0to1 (raw));
                if (std::abs (legal - raw) > 1.0e-6f)
                    rp->setValueNotifyingHost (legal);
            }
    }
}

juce::AudioProcessorEditor* PoshtenProcessor::createEditor() { return new PoshtenEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PoshtenProcessor(); }
