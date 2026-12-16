// POSHTEN — Physical Modeling Piano by fiftyONE3
// Presets.h : 40 fabričkih preseta + tri karaktera (NEW / VINTAGE / DAMAGED)
#pragma once
#include <juce_core/juce_core.h>

namespace poshten
{
struct FactoryPreset
{
    const char* name;
    //  age  hard  str  inh  tune  det  sb   cab  sym  damp dyn  harm  mech perf rev  mode imp
    float v[16];
    int   reverbMode;
};

// redosljed vrijednosti u v[]: age, hammerHardness, stringCondition, inharmonicity, tuningStability, detuning,
// soundboard, cabinet, sympathetic, damper, dynamicRange, harmonics, mechanicalNoise, performer, reverbMix, imperfection
inline const FactoryPreset* factoryPresets()
{
    static const FactoryPreset p[] {
        { "Concert Upright",            { .05f,.60f,.95f,.50f,.97f,.15f, .65f,.40f,.55f,.80f,.75f,512, .15f,.00f,.20f,.10f }, 1 },
        { "Studio Upright",             { .10f,.55f,.90f,.50f,.95f,.20f, .60f,.45f,.50f,.80f,.70f,512, .20f,.00f,.10f,.15f }, 0 },
        { "Conservatory Practice Room", { .30f,.58f,.80f,.52f,.88f,.30f, .55f,.60f,.45f,.70f,.70f,512, .35f,.20f,.14f,.30f }, 0 },
        { "Bright Pop Upright",         { .08f,.85f,.95f,.55f,.96f,.18f, .60f,.35f,.45f,.80f,.65f,512, .20f,.00f,.15f,.12f }, 1 },
        { "Soft Felt Night",            { .15f,.12f,.85f,.48f,.95f,.20f, .65f,.50f,.60f,.85f,.80f,512, .45f,.15f,.18f,.15f }, 0 },
        { "Close Mic Intimate",         { .12f,.40f,.88f,.50f,.94f,.22f, .55f,.55f,.50f,.80f,.80f,512, .70f,.35f,.05f,.18f }, 0 },
        { "Hall Upright",               { .08f,.55f,.92f,.50f,.96f,.18f, .70f,.35f,.60f,.80f,.75f,512, .12f,.00f,.38f,.12f }, 1 },
        { "Cathedral Upright",          { .10f,.50f,.90f,.50f,.95f,.20f, .70f,.30f,.70f,.78f,.75f,512, .10f,.00f,.45f,.12f }, 2 },
        { "Salon 1928",                 { .55f,.45f,.62f,.55f,.80f,.45f, .62f,.65f,.55f,.65f,.65f,512, .40f,.20f,.18f,.45f }, 0 },
        { "Grandma's Parlour",          { .65f,.35f,.55f,.55f,.72f,.50f, .58f,.70f,.50f,.60f,.60f,512, .45f,.25f,.12f,.50f }, 0 },
        { "Old Kafana",                 { .72f,.70f,.45f,.60f,.62f,.65f, .55f,.70f,.45f,.55f,.60f,512, .55f,.40f,.16f,.60f }, 0 },
        { "Honky Tonk Saloon",          { .60f,.80f,.55f,.60f,.55f,.95f, .55f,.65f,.40f,.60f,.60f,512, .45f,.20f,.14f,.55f }, 0 },
        { "School Gym Piano",           { .55f,.75f,.55f,.58f,.70f,.55f, .50f,.55f,.40f,.60f,.65f,512, .45f,.10f,.35f,.50f }, 1 },
        { "Church Basement",            { .60f,.40f,.55f,.55f,.70f,.45f, .55f,.60f,.55f,.60f,.60f,512, .40f,.20f,.30f,.50f }, 2 },
        { "Seaside Hotel Lobby",        { .45f,.55f,.60f,.55f,.78f,.40f, .58f,.55f,.50f,.65f,.65f,512, .30f,.10f,.28f,.40f }, 1 },
        { "Attic Find",                 { .85f,.50f,.35f,.62f,.45f,.70f, .50f,.75f,.45f,.45f,.55f,512, .65f,.30f,.12f,.75f }, 0 },
        { "Damaged Warehouse",          { .95f,.60f,.22f,.70f,.30f,.85f, .45f,.80f,.40f,.35f,.55f,512, .80f,.40f,.32f,.90f }, 1 },
        { "Broken & Beautiful",         { .90f,.35f,.30f,.65f,.40f,.75f, .60f,.70f,.65f,.40f,.65f,512, .60f,.35f,.30f,.85f }, 1 },
        { "Detuned Dream",              { .50f,.30f,.60f,.55f,.35f,1.0f, .65f,.50f,.75f,.60f,.70f,512, .25f,.10f,.40f,.70f }, 2 },
        { "Rusty Strings",              { .80f,.65f,.10f,.75f,.55f,.60f, .50f,.65f,.40f,.50f,.60f,512, .50f,.20f,.15f,.70f }, 0 },
        { "Felt Lullaby",               { .20f,.05f,.85f,.48f,.92f,.25f, .65f,.55f,.65f,.85f,.85f,512, .50f,.30f,.25f,.20f }, 1 },
        { "Music Box Upper",            { .10f,.90f,.90f,.70f,.95f,.10f, .40f,.30f,.30f,.80f,.50f,  6, .25f,.00f,.30f,.10f }, 1 },
        { "Piano + Vintage Pad",        { .10f,.45f,.92f,.50f,.95f,.15f, .62f,.40f,.60f,.80f,.75f,512, .10f,.00f,.25f,.05f }, 1 },
        { "Sine Piano",                 { .05f,.50f,.95f,.20f,.98f,.05f, .50f,.30f,.40f,.80f,.70f,  1, .05f,.00f,.30f,.05f }, 1 },
        { "Piano + FM Bells",           { .05f,.70f,.95f,.60f,.95f,.15f, .55f,.30f,.60f,.80f,.65f,512, .15f,.00f,.30f,.15f }, 1 },
        { "Dark Wood",                  { .35f,.20f,.70f,.45f,.90f,.25f, .70f,.80f,.50f,.75f,.75f, 48, .30f,.10f,.15f,.30f }, 0 },
        { "Big Soundboard",             { .15f,.55f,.90f,.50f,.95f,.20f, 1.0f,.50f,.70f,.75f,.80f,512, .15f,.00f,.20f,.15f }, 1 },
        { "Piano + Tonewheel Organ",    { .30f,.60f,.80f,.50f,.88f,.25f, .55f,.60f,.40f,.80f,.70f,512, .35f,.00f,.00f,.25f }, 0 },
        { "Sympathetic Halo",           { .15f,.45f,.90f,.50f,.94f,.20f, .70f,.40f,1.0f,.70f,.75f,512, .15f,.00f,.30f,.15f }, 2 },
        { "Una Corda Whisper",          { .20f,.15f,.85f,.48f,.93f,.25f, .60f,.55f,.55f,.85f,.90f,512, .55f,.30f,.15f,.20f }, 0 },
        { "Performer's Room",           { .30f,.50f,.80f,.50f,.90f,.30f, .60f,.60f,.50f,.75f,.75f,512, .60f,1.0f,.12f,.30f }, 0 },
        { "Late Night Session",         { .35f,.30f,.75f,.52f,.88f,.35f, .62f,.60f,.55f,.75f,.80f,512, .55f,.60f,.20f,.35f }, 0 },
        { "Piano + String Machine",     { .40f,.40f,.70f,.55f,.80f,.40f, .60f,.60f,.55f,.70f,.70f,512, .60f,.40f,.15f,.60f }, 0 },
        { "Unstable Memory",            { .85f,.45f,.40f,.65f,.15f,.90f, .55f,.65f,.55f,.45f,.65f,512, .50f,.30f,.35f,.90f }, 1 },
        { "Piano + Choir",              { .15f,.45f,.88f,.50f,.94f,.20f, .65f,.45f,.65f,.78f,.75f,512, .20f,.10f,.35f,.20f }, 2 },
        { "Film Score Felt",            { .18f,.10f,.88f,.48f,.94f,.22f, .70f,.50f,.70f,.80f,.85f,512, .55f,.25f,.35f,.18f }, 1 },
        { "Jazz Club Upright",          { .40f,.60f,.70f,.52f,.85f,.35f, .60f,.60f,.45f,.70f,.70f,512, .35f,.15f,.18f,.35f }, 0 },
        { "Mountain Cabin Durmitor",    { .70f,.45f,.50f,.58f,.60f,.55f, .60f,.80f,.55f,.55f,.65f,512, .50f,.45f,.10f,.60f }, 0 },
        { "Podgorica Studio",           { .20f,.55f,.85f,.50f,.93f,.22f, .62f,.50f,.50f,.78f,.72f,512, .25f,.10f,.14f,.20f }, 0 },
        { "fiftyONE3 Signature",        { .38f,.48f,.72f,.54f,.84f,.38f, .68f,.62f,.62f,.70f,.78f,512, .40f,.35f,.24f,.40f }, 1 },
    };
    return p;
}
constexpr int kNumFactoryPresets = 40;

// hibridni preseti: klavir + oscilatori (ostali fabrički preseti isključuju oscilatore)
struct LayerPreset
{
    int presetIndex; const char* osc1; const char* osc2; float o1Level, o2Level, pianoLevel;
    float cutoff, reso, fenv, ampA, ampD, ampS, ampR, pianoR;
};
inline const LayerPreset* findLayerPreset (int presetIndex)
{
    static const LayerPreset l[] {
        { 22, "PWM Pad",      "String Machine",  0.45f, 0.35f, 0.85f, 2200, 0.15f, 0.25f, 0.9f, 2.0f, 0.75f, 2.5f, 1.2f },
        { 24, "FM Bell",      "Glass Sine",      0.40f, 0.25f, 0.90f, 9000, 0.10f, 0.10f, 0.002f, 2.5f, 0.0f, 1.8f, 0.6f },
        { 27, "Jazz Organ",   "Tonewheel Full",  0.40f, 0.15f, 0.80f, 7000, 0.05f, 0.00f, 0.004f, 0.3f, 1.0f, 0.15f, 0.0f },
        { 32, "Vintage Solina", "Cello Ensemble", 0.50f, 0.30f, 0.80f, 3500, 0.10f, 0.15f, 0.6f, 1.5f, 0.85f, 1.8f, 0.8f },
        { 34, "Choir Aah",    "Choir Ooh",       0.45f, 0.30f, 0.85f, 4500, 0.10f, 0.10f, 0.7f, 1.5f, 0.85f, 2.2f, 1.0f },
    };
    for (auto& x : l) if (x.presetIndex == presetIndex) return &x;
    return nullptr;
}

inline const char* const* presetParamIds()
{
    static const char* ids[16] { "phy.age", "phy.hammer", "phy.strings", "phy.inharm", "phy.tuning", "phy.detune",
                                 "phy.soundboard", "phy.cabinet", "phy.sympathetic", "phy.damper", "phy.dynamics", "phy.harmonics",
                                 "phy.mechanics", "phy.performer", "phy.reverbMix", "phy.imperfection" };
    return ids;
}

// tri osnovna karaktera — mijenjaju parametre fizičkog modela, ne EQ
inline const FactoryPreset& characterPreset (int c)
{
    static const FactoryPreset ch[3] {
        { "NEW / CONCERT",      { .03f,.62f,.97f,.50f,.98f,.12f, .65f,.40f,.55f,.85f,.75f,512, .12f,.00f,.20f,.08f }, 1 },
        { "VINTAGE / AGED",     { .55f,.40f,.60f,.55f,.75f,.45f, .62f,.65f,.55f,.62f,.65f,512, .45f,.25f,.18f,.45f }, 0 },
        { "DAMAGED / UNSTABLE", { .95f,.55f,.22f,.72f,.30f,.85f, .50f,.80f,.45f,.35f,.55f,512, .85f,.35f,.15f,.95f }, 0 },
    };
    return ch[juce::jlimit (0, 2, c)];
}

} // namespace poshten
