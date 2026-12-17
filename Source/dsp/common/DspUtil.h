// POSHTEN — Physical Modeling Piano by fiftyONE3
// DspUtil.h : osnovni DSP gradivni blokovi (bez JUCE zavisnosti)
#pragma once

#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace poshten
{
constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline float  clampf (float x, float lo, float hi)    { return x < lo ? lo : (x > hi ? hi : x); }
inline double clampd (double x, double lo, double hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float  lerpf  (float a, float b, float t)      { return a + (b - a) * t; }
inline double lerpd  (double a, double b, double t)   { return a + (b - a) * t; }
// brzi tanh (faza 6): Padé (7,6), ulaz ograničen na ±4.97 (kriva ostaje neprekidna); greška < 1e-4, ~4× brži od std::tanh
inline float fastTanh (float x)
{
    x = x > 4.97f ? 4.97f : (x < -4.97f ? -4.97f : x);
    const float x2 = x * x;
    return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}

inline double dbToGain (double db)                    { return std::pow (10.0, db / 20.0); }

//==============================================================================
// Brzi deterministički generator slučajnih brojeva (xorshift32)
struct Rng
{
    uint32_t s = 0x12345678u;
    explicit Rng (uint32_t seed = 0x12345678u) { setSeed (seed); }
    void setSeed (uint32_t seed) { s = seed ? seed : 0x9E3779B9u; for (int i = 0; i < 4; ++i) next(); }
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float  uni()     { return (float) (next() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
    float  bi()      { return uni() * 2.0f - 1.0f; }                             // [-1,1)
    float  gauss()   { float a = uni() + uni() + uni() + uni() - 2.0f; return a * 1.7320508f; } // ~N(0,1)
};

//==============================================================================
// Linija kašnjenja fiksne cjelobrojne dužine (L >= 1). read() pa write() u istom uzorku.
struct FixedDelay
{
    std::vector<float> buf;
    int len = 1, pos = 0;

    void allocate (int maxLen) { buf.assign ((size_t) std::max (1, maxLen), 0.0f); len = 1; pos = 0; }
    void setLength (int L)     { len = std::max (1, std::min (L, (int) buf.size())); pos = 0; }
    void clear()               { std::fill (buf.begin(), buf.begin() + len, 0.0f); }
    inline float read() const  { return buf[(size_t) pos]; }
    inline void  write (float x) { buf[(size_t) pos] = x; if (++pos >= len) pos = 0; }
};

//==============================================================================
// Linija kašnjenja sa promjenljivim, frakcionim kašnjenjem (Lagrange 3. reda).
// Koristi se za štimovanje, pitch bend, vibrato i MPE bend u realnom vremenu.
struct FracDelay
{
    std::vector<float> buf;
    int mask = 0, w = 0;

    void allocate (int maxLen)
    {
        int n = 16; while (n < maxLen + 8) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
    int  capacity() const { return mask - 6; }

    inline void write (float x) { w = (w + 1) & mask; buf[(size_t) w] = x; }

    // kašnjenje d >= 1.0 (u odnosu na posljednji upisani uzorak)
    inline float read (float d) const
    {
        const int   i = (int) d;
        const float t = d - (float) i;
        const float x = 1.0f + t;
        const float h0 = -(x - 1.0f) * (x - 2.0f) * (x - 3.0f) * (1.0f / 6.0f);
        const float h1 =  x * (x - 2.0f) * (x - 3.0f) * 0.5f;
        const float h2 = -x * (x - 1.0f) * (x - 3.0f) * 0.5f;
        const float h3 =  x * (x - 1.0f) * (x - 2.0f) * (1.0f / 6.0f);
        const int b = w - (i - 1);
        return h0 * buf[(size_t) ( b      & mask)]
             + h1 * buf[(size_t) ((b - 1) & mask)]
             + h2 * buf[(size_t) ((b - 2) & mask)]
             + h3 * buf[(size_t) ((b - 3) & mask)];
    }
    inline float readInt (int d) const { return buf[(size_t) ((w - d) & mask)]; }
};

//==============================================================================
// Allpass prvog reda  H(z) = (a + z^-1) / (1 + a z^-1)  — disperzija (neharmoničnost)
struct Allpass1
{
    float a = 0.0f, x1 = 0.0f, y1 = 0.0f;
    inline float process (float x) { const float y = a * x + x1 - a * y1; x1 = x; y1 = y; return y; }
    void reset() { x1 = y1 = 0.0f; }
};

// Niskopropusni filter gubitaka u petlji  H(z) = g (1-p) / (1 - p z^-1)
struct LossFilter
{
    float g = 0.999f, p = 0.1f, y1 = 0.0f;
    inline float process (float x) { y1 = g * (1.0f - p) * x + p * y1; return y1; }
    void reset() { y1 = 0.0f; }
};

//==============================================================================
// Biquad (TDF-II)
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    inline float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void reset() { z1 = z2 = 0; }

    void setLowpass (double fs, double fc, double q)
    {
        fc = clampd (fc, 10.0, fs * 0.49);
        const double w = kTwoPi * fc / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (float) ((1.0 - c) * 0.5 / a0); b1 = (float) ((1.0 - c) / a0); b2 = b0;
        a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - al) / a0);
    }
    void setHighpass (double fs, double fc, double q)
    {
        fc = clampd (fc, 5.0, fs * 0.49);
        const double w = kTwoPi * fc / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (float) ((1.0 + c) * 0.5 / a0); b1 = (float) (-(1.0 + c) / a0); b2 = b0;
        a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - al) / a0);
    }
    void setBandpass (double fs, double fc, double q)   // jedinični dobitak na centru
    {
        fc = clampd (fc, 10.0, fs * 0.49);
        const double w = kTwoPi * fc / fs, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (float) (al / a0); b1 = 0; b2 = (float) (-al / a0);
        a1 = (float) (-2.0 * c / a0); a2 = (float) ((1.0 - al) / a0);
    }
    void setPeak (double fs, double fc, double q, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = kTwoPi * clampd (fc, 10.0, fs * 0.45) / fs;
        const double al = std::sin (w) / (2.0 * q), c = std::cos (w), a0 = 1.0 + al / A;
        b0 = (float) ((1.0 + al * A) / a0); b1 = (float) (-2.0 * c / a0); b2 = (float) ((1.0 - al * A) / a0);
        a1 = b1; a2 = (float) ((1.0 - al / A) / a0);
    }
    void setLowShelf (double fs, double fc, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = kTwoPi * clampd (fc, 20.0, fs * 0.45) / fs;
        const double c = std::cos (w), s = std::sin (w), al = s / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
        const double a0 = (A + 1) + (A - 1) * c + sa;
        b0 = (float) (A * ((A + 1) - (A - 1) * c + sa) / a0);
        b1 = (float) (2 * A * ((A - 1) - (A + 1) * c) / a0);
        b2 = (float) (A * ((A + 1) - (A - 1) * c - sa) / a0);
        a1 = (float) (-2 * ((A - 1) + (A + 1) * c) / a0);
        a2 = (float) (((A + 1) + (A - 1) * c - sa) / a0);
    }
    void setHighShelf (double fs, double fc, double gainDb)
    {
        const double A = std::pow (10.0, gainDb / 40.0), w = kTwoPi * clampd (fc, 20.0, fs * 0.45) / fs;
        const double c = std::cos (w), s = std::sin (w), al = s / 2.0 * std::sqrt (2.0), sa = 2.0 * std::sqrt (A) * al;
        const double a0 = (A + 1) - (A - 1) * c + sa;
        b0 = (float) (A * ((A + 1) + (A - 1) * c + sa) / a0);
        b1 = (float) (-2 * A * ((A - 1) + (A + 1) * c) / a0);
        b2 = (float) (A * ((A + 1) + (A - 1) * c - sa) / a0);
        a1 = (float) (2 * ((A - 1) - (A + 1) * c) / a0);
        a2 = (float) (((A + 1) - (A - 1) * c - sa) / a0);
    }
};

// Dvopolni rezonator za modalnu sintezu (rezonantna ploča, kućište)
struct Resonator
{
    float c1 = 0, c2 = 0, gain = 0, y1 = 0, y2 = 0;
    void set (double fs, double freq, double t60, double g)
    {
        const double r = std::pow (10.0, -3.0 / (t60 * fs));
        c1 = (float) (2.0 * r * std::cos (kTwoPi * freq / fs));
        c2 = (float) (-r * r);
        gain = (float) (g * (1.0 - r) * 2.0 * std::max (0.01, std::sin (kTwoPi * freq / fs)));   // vrh ≈ g
    }
    inline float process (float x) { const float y = gain * x + c1 * y1 + c2 * y2; y2 = y1; y1 = y; return y; }
    void reset() { y1 = y2 = 0; }
};

// Jednopolni glačalac parametara
struct Smoother
{
    float v = 0, target = 0, coef = 0.999f;
    void setTime (double fs, double seconds) { coef = (float) std::exp (-1.0 / std::max (1.0, seconds * fs)); }
    void reset (float x) { v = target = x; }
    inline float next() { v = target + (v - target) * coef; return v; }
};

// Fazna kašnjenja filtera (za tačno štimovanje petlje)
inline double allpassLag (double w, double a) { return w - 2.0 * std::atan2 (a * std::sin (w), 1.0 + a * std::cos (w)); }
inline double lowpassLag (double w, double p) { return std::atan2 (p * std::sin (w), 1.0 - p * std::cos (w)); }
inline double lowpassMag (double w, double p) { return (1.0 - p) / std::sqrt (1.0 - 2.0 * p * std::cos (w) + p * p); }

} // namespace poshten
