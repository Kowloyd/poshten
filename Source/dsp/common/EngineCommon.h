// POSHTEN — Physical Modeling Piano by fiftyONE3
// EngineCommon.h : ono što dijele sva tri engine-a (PHYSICAL, SPECTRAL, VOLTAGE)
#pragma once
#include "DspUtil.h"

namespace poshten
{
constexpr int kBlock = 64;            // interna kontrolna granulacija (uzorci)

// Ulaz nota po engine-u: uključenost, MIDI kanal, opseg tipki, transpozicija, nivo
struct EngineRouting
{
    bool  on        = true;
    int   channel   = 0;              // 0 = Omni, 1..16
    int   keyLow    = 0;
    int   keyHigh   = 127;
    int   transpose = 0;              // polutonovi
    float level     = 1.0f;           // 0..1 (kriva: level², bez klika)

    bool accepts (int note, int ch) const
    {
        return on && (channel == 0 || channel == ch) && note >= keyLow && note <= keyHigh;
    }
};

// Globalno stanje izvođenja koje svaki engine dobija za jedan kontrolni blok
struct PerfBlock
{
    const float* pitchSemis = nullptr; // pitch bend + vibrato, po uzorku (polutonovi)
    float tuningA4 = 440.0f;
    float ageMod = 0.0f;              // mod wheel → Age (samo PHYSICAL)
    bool  mpe = false;
};

// Zajednički interfejs engine-a. Engine PIŠE (ne sabira) svoj izlaz u L/R.
class EngineBase
{
public:
    virtual ~EngineBase() = default;
    virtual void prepare (double sampleRate) = 0;
    virtual void noteOn (int note, float velocity01, int channel) = 0;
    virtual void noteOff (int note, int channel) = 0;
    virtual void setSustain (float v01) = 0;
    virtual void setSostenuto (bool down) = 0;
    virtual void setSoftPedal (float v01) = 0;
    virtual void setChannelBend (int channel, float semis) = 0;
    virtual void setChannelPressure (int channel, float v01) = 0;
    virtual void setChannelTimbre (int channel, float v01) = 0;
    virtual void allNotesOff() = 0;
    virtual void allSoundOff() = 0;           // trenutno gasi sve glasove i repove efekata
    virtual void render (float* L, float* R, int n, const PerfBlock& perf) = 0;
    virtual int  activeVoices() const = 0;
};

} // namespace poshten
