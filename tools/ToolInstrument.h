// POSHTEN — pomoćni omotač za offline alate (render, primjeri, audit).
// Spaja sva tri engine-a preko PoshtenSynth-a, sa jednostavnom strukturom parametara.
#pragma once
#include "../Source/dsp/PoshtenSynth.h"

namespace poshten
{
struct AllParams : PhysicalParams
{
    // globalno
    float masterGainDb = 0.0f, pitchBendRange = 2.0f, modDepth = 0.5f, modRateHz = 5.5f, velocityCurve = 0.5f;
    int   modTarget = 0;
    bool  mpe = false;
    // PHYSICAL miks i ADSR
    float pianoLevel = 1.0f, pianoA = 0.0f, pianoD = 1.0f, pianoS = 1.0f, pianoR = 0.0f;
    // VOLTAGE (uključen kad je neki oscilator čujan)
    VoltageParams synth = [] { VoltageParams v; v.level[0] = v.level[1] = 0.0f; return v; }();
    float voltageLevel = 0.8f;
};

class Instrument
{
public:
    void setParams (const AllParams& p) { params = p; apply(); }
    const AllParams& getParams() const { return params; }
    void prepare (double fs) { apply(); synth.prepare (fs); apply(); }

    void noteOn (int n, float v, int ch = 1)        { synth.noteOn (n, v, ch); }
    void noteOff (int n, float = 0, int ch = 1)     { synth.noteOff (n, ch); }
    void setSustain (float v)    { synth.setSustain (v); }
    void setSostenuto (bool d)   { synth.setSostenuto (d); }
    void setSoftPedal (float v)  { synth.setSoftPedal (v); }
    void setPitchBend (float v)  { synth.setPitchBend (v); }
    void setModWheel (float v)   { synth.setModWheel (v); }
    void process (float* L, float* R, int n) { synth.process (L, R, n); }
    int  activeVoiceCount() const { return synth.activeVoices (kPhysical) + synth.activeVoices (kVoltage); }
    PoshtenSynth& get() { return synth; }

private:
    PoshtenSynth synth;
    AllParams params;

    void apply()
    {
        GlobalParams g;
        g.masterGainDb = params.masterGainDb; g.pitchBendRange = params.pitchBendRange; g.modDepth = params.modDepth;
        g.modRateHz = params.modRateHz; g.modTarget = params.modTarget; g.velocityCurve = params.velocityCurve;
        g.tuningA4 = params.tuningA4; g.mpe = params.mpe;
        synth.setGlobal (g);
        PhysicalParams ph = params;
        ph.routing.on = params.pianoLevel > 0.0f;
        ph.routing.level = params.pianoLevel;
        ph.envA = params.pianoA; ph.envD = params.pianoD; ph.envS = params.pianoS; ph.envR = params.pianoR;
        synth.setPhysical (ph);
        VoltageParams v = params.synth;
        v.routing.on = v.level[0] > 0.0005f || v.level[1] > 0.0005f;
        v.routing.level = params.voltageLevel;
        synth.setVoltage (v);
    }
};

} // namespace poshten
