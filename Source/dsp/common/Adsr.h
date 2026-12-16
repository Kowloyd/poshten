// POSHTEN — Physical Modeling Piano by fiftyONE3
// Adsr.h : ADSR sa analognim krivama (zajedničko za sva tri engine-a)
#pragma once
#include "DspUtil.h"

namespace poshten
{
//==============================================================================
// ADSR sa analognim krivama (eksponencijalni decay/release, attack sa "overshoot" ciljem)
struct Adsr
{
    enum Stage { Idle, Attack, Decay, Sustain, Release };
    Stage stage = Idle;
    float v = 0, sustain = 1, ca = 0, cd = 0, cr = 0;

    void set (double fs, float a, float d, float s, float r)
    {
        auto coef = [fs] (float t) { return (float) std::exp (-1.0 / (std::max (0.0005f, t) * fs)); };
        ca = coef (a * 0.6f); cd = coef (d * 0.3f); cr = coef (r * 0.3f); sustain = clampf (s, 0, 1);
    }
    void noteOn (bool hard = false) { stage = Attack; if (hard) v = 0; }
    void noteOff() { if (stage != Idle) stage = Release; }
    bool active() const { return stage != Idle; }

    inline float next()
    {
        switch (stage)
        {
            case Attack:  v = 1.3f + (v - 1.3f) * ca; if (v >= 1.0f) { v = 1.0f; stage = Decay; } break;
            case Decay:   v = sustain + (v - sustain) * cd; if (std::fabs (v - sustain) < 1e-4f) { v = sustain; stage = Sustain; } break;
            case Sustain: v = sustain; break;
            case Release: v *= cr; if (v < 1e-5f) { v = 0; stage = Idle; } break;
            case Idle: default: v = 0; break;
        }
        return v;
    }
};

} // namespace poshten
