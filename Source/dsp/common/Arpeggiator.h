// POSHTEN — Physical Modeling Piano by fiftyONE3
// Arpeggiator.h : arpeggiator po engine-u, po uzoru na Roland Juno-60
// Juno-60: MODE (UP, U&D, DOWN), RANGE 1–3 oktave, RATE. POSHTEN dodaje RANDOM, 4. oktavu, GATE, HOLD
// i sinhronizaciju sa tempom i pozicijom DAW-a (ili slobodnu brzinu u Hz).
#pragma once
#include "DspUtil.h"

namespace poshten
{
enum class ArpMode : int { Up = 0, Down, UpDown, Random, Count };

inline const char* const* arpDivisionNames()
{
    static const char* n[] { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/4D", "1/8D" };
    return n;
}
inline double arpDivisionBeats (int i)
{
    static const double b[] { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125, 1.5, 0.75 };
    return b[std::max (0, std::min (7, i))];
}

struct ArpParams
{
    bool  on = false;
    int   mode = (int) ArpMode::Up;
    int   range = 1;           // 1..4 oktave
    int   division = 3;        // 1/16
    bool  sync = true;         // true: tempo i pozicija DAW-a; false: slobodno (Hz)
    float freeHz = 8.0f;
    float gate = 0.5f;         // 0.05..1
    bool  hold = false;
};

class Arpeggiator
{
public:
    struct Event { int offset; bool on; int note; float vel; int ch; };
    static constexpr int kMaxHeld = 32, kMaxEvents = 16;

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() { nHeld = nPhys = 0; sounding = -1; step = -1; dir = 1; pendingStart = false; gateLeft = 0; freeCount = 0; lastIdx = -1e9; }
    void setParams (const ArpParams& p) { params = p; params.range = std::max (1, std::min (4, p.range)); }
    const ArpParams& getParams() const { return params; }
    bool hasNotes() const { return nHeld > 0; }

    // tipke koje drži svirač (ili zaključane HOLD-om)
    void keyDown (int note, float vel, int ch)
    {
        if (nPhys == 0 && params.hold) nHeld = 0;          // HOLD: novi akord zamjenjuje zaključani
        ++nPhys;
        for (int i = 0; i < nHeld; ++i) if (held[i].note == note) { held[i].vel = vel; held[i].ch = ch; return; }
        if (nHeld < kMaxHeld) held[nHeld++] = { note, vel, ch };
        if (nHeld == 1) pendingStart = true;               // prvi korak odmah (kao na Juno-60)
    }
    void keyUp (int note, int)
    {
        nPhys = std::max (0, nPhys - 1);
        if (params.hold) return;
        for (int i = 0; i < nHeld; ++i)
            if (held[i].note == note) { for (int j = i; j < nHeld - 1; ++j) held[j] = held[j + 1]; --nHeld; break; }
    }
    void clearHeld() { nHeld = nPhys = 0; }

    // pomjeri vrijeme za n uzoraka; ppq = pozicija na početku (dobe), bps = dobe po uzorku
    int advance (int n, double ppq, double bps, Event* out)
    {
        int ne = 0;
        const double stepBeats = arpDivisionBeats (params.division);
        const double samplesPerStepFree = fs / std::max (0.1f, params.freeHz);
        for (int i = 0; i < n && ne < kMaxEvents - 2; ++i)
        {
            // kraj note (GATE)
            if (sounding >= 0 && gateLeft > 0 && --gateLeft == 0) { out[ne++] = { i, false, sounding, 0, soundCh }; sounding = -1; }

            bool fire = false;
            if (params.sync)
            {
                const double idx = std::floor ((ppq + i * bps) / stepBeats + 1e-9);
                if (idx != lastIdx) { lastIdx = idx; fire = true; }
            }
            else if (++freeCount >= samplesPerStepFree) { freeCount = 0; fire = true; }
            if (pendingStart) { fire = true; pendingStart = false; freeCount = 0;
                                if (params.sync) lastIdx = std::floor ((ppq + i * bps) / stepBeats + 1e-9); }
            if (! fire) continue;

            if (sounding >= 0) { out[ne++] = { i, false, sounding, 0, soundCh }; sounding = -1; }
            if (nHeld == 0) { step = -1; dir = 1; continue; }
            const int len = buildPattern();
            const int idx = nextIndex (len);
            const auto& k = pat[idx];
            out[ne++] = { i, true, k.note, k.vel, k.ch };
            sounding = k.note; soundCh = k.ch;
            const double stepSamples = params.sync ? stepBeats / std::max (1e-9, bps) : samplesPerStepFree;
            gateLeft = std::max (1, (int) (stepSamples * clampd (params.gate, 0.05, 1.0)));
        }
        return ne;
    }

    // zaustavi trenutnu notu (npr. kad se ARP isključi)
    int stop (Event* out)
    {
        if (sounding < 0) return 0;
        out[0] = { 0, false, sounding, 0, soundCh }; sounding = -1; return 1;
    }
    int heldKeys (Event* out) const   // tipke koje svirač i dalje drži (za prelaz ARP → direktno)
    {
        int n = 0; for (int i = 0; i < nHeld && n < kMaxEvents; ++i) out[n++] = { 0, true, held[i].note, held[i].vel, held[i].ch };
        return n;
    }

private:
    struct Key { int note; float vel; int ch; };
    double fs = 48000;
    ArpParams params;
    Key held[kMaxHeld] {}, pat[kMaxHeld * 4] {};
    int nHeld = 0, nPhys = 0, step = -1, dir = 1, sounding = -1, soundCh = 1, gateLeft = 0;
    bool pendingStart = false;
    double freeCount = 0, lastIdx = -1e9;
    Rng rng { 0x5103A4u };

    int buildPattern()
    {
        Key s[kMaxHeld];
        for (int i = 0; i < nHeld; ++i) s[i] = held[i];
        std::sort (s, s + nHeld, [] (const Key& a, const Key& b) { return a.note < b.note; });
        int len = 0;
        for (int o = 0; o < params.range; ++o)
            for (int i = 0; i < nHeld; ++i)
                if (s[i].note + 12 * o <= 127) pat[len++] = { s[i].note + 12 * o, s[i].vel, s[i].ch };
        return len;
    }

    int nextIndex (int len)
    {
        const auto mode = (ArpMode) params.mode;
        if (len <= 1) { step = 0; return 0; }
        switch (mode)
        {
            case ArpMode::Up:     step = (step + 1) % len; return step;
            case ArpMode::Down:   step = (step < 0 ? len - 1 : (step - 1 + len) % len); return step;
            case ArpMode::UpDown: // gore pa dolje, krajnje note se ne ponavljaju (kao Juno-60 U&D)
            {
                if (step < 0) { step = 0; dir = 1; return 0; }
                int s = step + dir;
                if (s >= len) { dir = -1; s = len - 2; }
                else if (s < 0) { dir = 1; s = 1; }
                step = std::max (0, std::min (len - 1, s));
                return step;
            }
            case ArpMode::Random:
            default:
            {
                int s = (int) (rng.uni() * len) % len;
                if (s == step) s = (s + 1) % len;
                step = s; return s;
            }
        }
    }
};

} // namespace poshten
