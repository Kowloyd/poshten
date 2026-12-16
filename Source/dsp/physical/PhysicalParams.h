// POSHTEN — Physical Modeling Piano by fiftyONE3
// PhysicalParams.h : parametri PHYSICAL engine-a (normalizovani 0..1 osim gdje piše drugačije)
#pragma once
#include <cstdint>
#include "../common/EngineCommon.h"

namespace poshten
{
enum class ReverbMode : int { Room = 0, Hall, Cathedral, Count };

struct PhysicalParams
{
    EngineRouting routing;
    int   maxVoices         = 64;

    // --- instrument
    float age               = 0.15f;  // 0 = nov, 1 = veoma star
    float hammerHardness    = 0.50f;  // tvrdoća filca
    float stringCondition   = 0.85f;  // 1 = nove žice, 0 = istrošene / zarđale
    float inharmonicity     = 0.50f;  // 0.5 = prirodno za pijanino
    float tuningStability   = 0.90f;  // 1 = savršeno naštiman
    float detuning          = 0.25f;  // razilaženje žica unutar unisona
    // --- rezonancije
    float soundboard        = 0.60f;
    float cabinet           = 0.45f;
    float sympathetic       = 0.50f;
    float damper            = 0.75f;
    // --- odziv
    float dynamicRange      = 0.70f;
    float harmonics         = 512.f;  // 1..512
    // --- ambijent
    float mechanicalNoise   = 0.30f;
    float performer         = 0.00f;
    float reverbMix         = 0.18f;
    int   reverbMode        = (int) ReverbMode::Room;
    float stereoWidth       = 0.70f;
    // --- nesavršenosti
    float imperfection      = 0.30f;
    uint32_t seed           = 51003u;
    // --- izvođenje
    float softPedalAmount   = 0.60f;
    float pitchBendRange    = 2.0f;   // za dimenzionisanje linija (postavlja globalni sloj)
    float mpeBendRange      = 48.0f;
    float tuningA4          = 440.0f; // postavlja globalni sloj
    // --- PHYSICAL ADSR: A = mekši ulaz, D/S = oblikovanje opadanja, R = sporiji prigušivači (0 = prirodno)
    float envA = 0.0f, envD = 1.0f, envS = 1.0f, envR = 0.0f;
};

} // namespace poshten
