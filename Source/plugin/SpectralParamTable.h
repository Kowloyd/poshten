// POSHTEN — Physical Modeling Piano by fiftyONE3
// SpectralParamTable.h : jedna tabela za sve SPECTRAL parametre (ID, ime, opseg, sekcija EDIT prozora, veza sa DSP-om).
// Iz nje se prave parametri u APVTS-u, povezuju sa DSP-om i (u fazi 4) raspoređuju u glavni panel i EDIT prozor.
#pragma once
#include "../dsp/spectral/SpectralEngine.h"

namespace poshten
{
enum class SpcKind { Pct, Bip, Float, Int, Choice, Hz, Sec, Db };

enum SpcSection
{
    kSpcMain = 0, kSpcComponents, kSpcHarmonic, kSpcTransients, kSpcTineBell, kSpcDecay,
    kSpcResonance, kSpcVelocity, kSpcDynamics, kSpcTone, kSpcAdvanced, kSpcNumSections
};
inline const char* const* spcSectionNames()
{
    static const char* n[] { "Main", "Spectral Components", "Harmonic Structure", "Transients", "Tine / Bell", "Decay",
                             "Resonance", "Velocity", "Dynamics", "Tone Shaping", "Advanced Modeling" };
    return n;
}

struct SpcDef
{
    const char* id; const char* name; int section; SpcKind kind;
    float lo, hi, def, centre;               // centre > 0 → logaritamska skala
    float SpectralParams::* f; int SpectralParams::* i;
    const char* label;                       // kratka oznaka za GUI
};

inline const std::vector<SpcDef>& spectralParamTable()
{
    using P = SpectralParams;
    static const std::vector<SpcDef> t {
        // ---- glavni panel
        { "spc.type",      "Spectral Type",            kSpcMain, SpcKind::Choice, 0, 4, 0, 0, nullptr, &P::type, "TYPE" },
        { "spc.tone",      "Spectral Tone",            kSpcMain, SpcKind::Pct, 0, 1, 0.5f, 0, &P::tone, nullptr, "TONE" },
        { "spc.bell",      "Spectral Bell",            kSpcMain, SpcKind::Pct, 0, 1, 0.5f, 0, &P::bell, nullptr, "BELL" },
        { "spc.bark",      "Spectral Bark",            kSpcMain, SpcKind::Pct, 0, 1, 0.4f, 0, &P::bark, nullptr, "BARK" },
        { "spc.decay",     "Spectral Decay",           kSpcMain, SpcKind::Pct, 0, 1, 0.5f, 0, &P::decay, nullptr, "DECAY" },
        { "spc.hammer",    "Spectral Hammer",          kSpcMain, SpcKind::Pct, 0, 1, 0.5f, 0, &P::hammer, nullptr, "HAMMER" },
        { "spc.drive",     "Spectral Preamp Drive",    kSpcMain, SpcKind::Pct, 0, 1, 0.2f, 0, &P::drive, nullptr, "DRIVE" },
        { "spc.modType",   "Spectral Mod FX",          kSpcMain, SpcKind::Choice, 0, 4, 1, 0, nullptr, &P::modType, "MOD FX" },
        { "spc.modRate",   "Spectral Mod Rate",        kSpcMain, SpcKind::Hz, 0.1f, 12, 4.5f, 2.0f, &P::modRate, nullptr, "RATE" },
        { "spc.modDepth",  "Spectral Mod Depth",       kSpcMain, SpcKind::Pct, 0, 1, 0.35f, 0, &P::modDepth, nullptr, "DEPTH" },
        { "spc.comp",      "Spectral Compressor",      kSpcMain, SpcKind::Pct, 0, 1, 0.3f, 0, &P::comp, nullptr, "COMP" },
        { "spc.space",     "Spectral Space",           kSpcMain, SpcKind::Pct, 0, 1, 0.15f, 0, &P::space, nullptr, "SPACE" },
        // ---- Spectral Components
        { "spc.harmLevel",    "Spectral Harmonic Level",   kSpcComponents, SpcKind::Pct, 0, 1, 1.0f, 0, &P::harmLevel, nullptr, "HARMONIC" },
        { "spc.bellLevel",    "Spectral Bell Level",       kSpcComponents, SpcKind::Pct, 0, 1, 0.6f, 0, &P::bellLevel, nullptr, "BELL" },
        { "spc.transLevel",   "Spectral Transient Level",  kSpcComponents, SpcKind::Pct, 0, 1, 0.6f, 0, &P::transLevel, nullptr, "TRANSIENT" },
        { "spc.releaseLevel", "Spectral Release Level",    kSpcComponents, SpcKind::Pct, 0, 1, 0.5f, 0, &P::releaseLevel, nullptr, "RELEASE" },
        { "spc.bodyLevel",    "Spectral Body Level",       kSpcComponents, SpcKind::Pct, 0, 1, 0.3f, 0, &P::bodyLevel, nullptr, "BODY" },
        // ---- Harmonic Structure
        { "spc.partials",  "Spectral Partials",        kSpcHarmonic, SpcKind::Int, 4, 20, 14, 0, nullptr, &P::partials, "PARTIALS" },
        { "spc.evenOdd",   "Spectral Even/Odd",        kSpcHarmonic, SpcKind::Bip, -1, 1, 0, 0, &P::evenOdd, nullptr, "EVEN/ODD" },
        { "spc.tilt",      "Spectral Tilt",            kSpcHarmonic, SpcKind::Bip, -1, 1, 0, 0, &P::tilt, nullptr, "TILT" },
        { "spc.stretch",   "Spectral Stretch",         kSpcHarmonic, SpcKind::Pct, 0, 1, 0.3f, 0, &P::stretch, nullptr, "STRETCH" },
        { "spc.keyTilt",   "Spectral Key Tilt",        kSpcHarmonic, SpcKind::Pct, 0, 1, 0.5f, 0, &P::keyTilt, nullptr, "KEY TILT" },
        // ---- Transients
        { "spc.noiseLevel", "Spectral Noise Level",    kSpcTransients, SpcKind::Pct, 0, 1, 0.5f, 0, &P::noiseLevel, nullptr, "NOISE" },
        { "spc.noiseFreq",  "Spectral Noise Color",    kSpcTransients, SpcKind::Hz, 500, 8000, 3000, 2000, &P::noiseFreq, nullptr, "COLOR" },
        { "spc.noiseDecay", "Spectral Noise Decay",    kSpcTransients, SpcKind::Sec, 0.001f, 0.04f, 0.008f, 0.008f, &P::noiseDecay, nullptr, "N. DECAY" },
        { "spc.thumpLevel", "Spectral Thump Level",    kSpcTransients, SpcKind::Pct, 0, 1, 0.5f, 0, &P::thumpLevel, nullptr, "THUMP" },
        { "spc.thumpFreq",  "Spectral Thump Freq",     kSpcTransients, SpcKind::Hz, 60, 600, 180, 180, &P::thumpFreq, nullptr, "T. FREQ" },
        // ---- Tine / Bell
        { "spc.bellRatio",  "Spectral Bell Ratio",     kSpcTineBell, SpcKind::Float, 0.5f, 2, 1, 0, &P::bellRatio, nullptr, "RATIO" },
        { "spc.bellDecay",  "Spectral Bell Decay",     kSpcTineBell, SpcKind::Sec, 0.05f, 2, 0.35f, 0.35f, &P::bellDecay, nullptr, "B. DECAY" },
        { "spc.bellDetune", "Spectral Bell Detune",    kSpcTineBell, SpcKind::Pct, 0, 1, 0.3f, 0, &P::bellDetune, nullptr, "DETUNE" },
        { "spc.bellVel",    "Spectral Bell Velocity",  kSpcTineBell, SpcKind::Pct, 0, 1, 0.7f, 0, &P::bellVel, nullptr, "VEL SENS" },
        { "spc.bellSpread", "Spectral Bell Spread",    kSpcTineBell, SpcKind::Pct, 0, 1, 0.5f, 0, &P::bellSpread, nullptr, "SPREAD" },
        // ---- Decay
        { "spc.decayHF",     "Spectral HF Decay",      kSpcDecay, SpcKind::Float, 1, 10, 4, 0, &P::decayHF, nullptr, "HF DECAY" },
        { "spc.twoStage",    "Spectral Two-Stage",     kSpcDecay, SpcKind::Pct, 0, 1, 0.5f, 0, &P::twoStage, nullptr, "2-STAGE" },
        { "spc.releaseTime", "Spectral Release Time",  kSpcDecay, SpcKind::Sec, 0.02f, 2, 0.15f, 0.2f, &P::releaseTime, nullptr, "RELEASE" },
        { "spc.damperNoise", "Spectral Damper Noise",  kSpcDecay, SpcKind::Pct, 0, 1, 0.4f, 0, &P::damperNoise, nullptr, "DAMPER" },
        { "spc.decayKey",    "Spectral Decay Keytrack",kSpcDecay, SpcKind::Pct, 0, 1, 0.5f, 0, &P::decayKey, nullptr, "KEYTRACK" },
        // ---- Resonance
        { "spc.bodyFreq",  "Spectral Body Freq",       kSpcResonance, SpcKind::Hz, 80, 800, 220, 250, &P::bodyFreq, nullptr, "BODY HZ" },
        { "spc.bodyQ",     "Spectral Body Q",          kSpcResonance, SpcKind::Float, 0.5f, 8, 1.5f, 0, &P::bodyQ, nullptr, "BODY Q" },
        { "spc.tonebar",   "Spectral Tonebar",         kSpcResonance, SpcKind::Pct, 0, 1, 0.4f, 0, &P::tonebar, nullptr, "TONEBAR" },
        { "spc.cabinet",   "Spectral Cabinet",         kSpcResonance, SpcKind::Pct, 0, 1, 0.4f, 0, &P::cabinet, nullptr, "CABINET" },
        // ---- Velocity
        { "spc.velBright", "Spectral Vel > Brightness", kSpcVelocity, SpcKind::Pct, 0, 1, 0.6f, 0, &P::velBright, nullptr, "BRIGHT" },
        { "spc.velBell",   "Spectral Vel > Bell",       kSpcVelocity, SpcKind::Pct, 0, 1, 0.6f, 0, &P::velBell, nullptr, "BELL" },
        { "spc.velBark",   "Spectral Vel > Bark",       kSpcVelocity, SpcKind::Pct, 0, 1, 0.7f, 0, &P::velBark, nullptr, "BARK" },
        { "spc.velRange",  "Spectral Vel Range",        kSpcVelocity, SpcKind::Db, 10, 50, 34, 0, &P::velRange, nullptr, "RANGE" },
        { "spc.velTrans",  "Spectral Vel > Transient",  kSpcVelocity, SpcKind::Pct, 0, 1, 0.7f, 0, &P::velTrans, nullptr, "TRANS" },
        // ---- Dynamics
        { "spc.compAttack",  "Spectral Comp Attack",   kSpcDynamics, SpcKind::Sec, 0.0005f, 0.05f, 0.01f, 0.01f, &P::compAttack, nullptr, "ATTACK" },
        { "spc.compRelease", "Spectral Comp Release",  kSpcDynamics, SpcKind::Sec, 0.02f, 0.5f, 0.15f, 0.15f, &P::compRelease, nullptr, "RELEASE" },
        { "spc.compMakeup",  "Spectral Comp Makeup",   kSpcDynamics, SpcKind::Db, 0, 12, 3, 0, &P::compMakeup, nullptr, "MAKEUP" },
        { "spc.driveAsym",   "Spectral Drive Asymmetry", kSpcDynamics, SpcKind::Pct, 0, 1, 0.3f, 0, &P::driveAsym, nullptr, "ASYM" },
        // ---- Tone Shaping
        { "spc.bass",      "Spectral Bass",            kSpcTone, SpcKind::Db, -12, 12, 0, 0, &P::bass, nullptr, "BASS" },
        { "spc.mid",       "Spectral Mid",             kSpcTone, SpcKind::Db, -12, 12, 0, 0, &P::mid, nullptr, "MID" },
        { "spc.midFreq",   "Spectral Mid Freq",        kSpcTone, SpcKind::Hz, 200, 3000, 800, 800, &P::midFreq, nullptr, "MID HZ" },
        { "spc.treble",    "Spectral Treble",          kSpcTone, SpcKind::Db, -12, 12, 0, 0, &P::treble, nullptr, "TREBLE" },
        { "spc.pickupPos", "Spectral Pickup Position", kSpcTone, SpcKind::Pct, 0, 1, 0.5f, 0, &P::pickupPos, nullptr, "PICKUP" },
        // ---- Advanced Modeling
        { "spc.pickupEven", "Spectral Pickup Even",    kSpcAdvanced, SpcKind::Pct, 0, 1, 0.5f, 0, &P::pickupEven, nullptr, "EVEN" },
        { "spc.pickupOdd",  "Spectral Pickup Odd",     kSpcAdvanced, SpcKind::Pct, 0, 1, 0.3f, 0, &P::pickupOdd, nullptr, "ODD" },
        { "spc.flash",      "Spectral Attack Flash",   kSpcAdvanced, SpcKind::Pct, 0, 1, 0.4f, 0, &P::flash, nullptr, "FLASH" },
        { "spc.flashTime",  "Spectral Flash Time",     kSpcAdvanced, SpcKind::Sec, 0.002f, 0.1f, 0.03f, 0.03f, &P::flashTime, nullptr, "F. TIME" },
        { "spc.voiceDetune","Spectral Voice Detune",   kSpcAdvanced, SpcKind::Pct, 0, 1, 0.2f, 0, &P::voiceDetune, nullptr, "DETUNE" },
        { "spc.stereoSpread","Spectral Stereo Spread", kSpcAdvanced, SpcKind::Pct, 0, 1, 0.5f, 0, &P::stereoSpread, nullptr, "SPREAD" },
    };
    return t;
}

} // namespace poshten
