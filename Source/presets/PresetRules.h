// POSHTEN — Physical Modeling Piano by fiftyONE3
// PresetRules.h : pravila po kojima nastaju fabrički preseti i globalni RANDOM.
//
// Svaki engine ima listu parametara koje preset sadrži (zvuk + ADSR engine-a; bez ON, LEVEL, rutiranja i ARP-a,
// jer to pripada miksu i izvođenju), osnovne opsege i 10 kategorija. Kategorija sužava ili pomjera opsege
// (vrijednosti su u jedinicama parametra: %, s, Hz, dB, indeks izbora). Generator (tools/presets) uzorkuje
// kandidate po ovim pravilima, renderuje ih kroz pravi procesor i prihvata samo one koji prođu validaciju.
// Bez JUCE zavisnosti, da ga koriste i plugin i alati.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>

namespace poshten::presets
{
enum Engine { kPhy = 0, kSpc, kVlt, kNumEngines };

struct Range
{
    std::string id;
    float lo = 0, hi = 0;
    std::vector<float> set;        // ako nije prazno: bira se jedna od vrijednosti
    bool log = false;              // uzorkovanje u log domenu (vremena, frekvencije)
};
inline Range R (const char* id, float lo, float hi) { Range r; r.id = id; r.lo = lo; r.hi = hi; r.log = lo > 0 && hi / lo >= 8.0f; return r; }
inline Range S (const char* id, std::vector<float> v) { Range r; r.id = id; r.set = std::move (v); r.lo = r.set.front(); r.hi = r.set.back(); return r; }

struct Category
{
    std::string name;
    std::vector<Range> ranges;
    std::vector<std::string> adjectives, nouns;
    bool velocitySensitive = true;     // validacija: ff mora biti jači od pp
    float maxTailSeconds = 10.0f;      // validacija: glasovi se moraju osloboditi u ovom vremenu
};

struct EngineRules
{
    std::string prefix, title;
    std::vector<std::string> params;   // redoslijed vrijednosti u presetu
    std::vector<Range> base;
    std::vector<Category> categories;
};

//==============================================================================
// deterministički generator (isti rezultat na svim platformama)
struct Rand
{
    uint64_t s;
    explicit Rand (uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) { next(); }
    uint64_t next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 0x2545F4914F6CDD1Dull; }
    float uni() { return (float) ((next() >> 40) * (1.0 / 16777216.0)); }
    int below (int n) { return (int) (uni() * (float) n) % std::max (1, n); }
};

inline const Range* findRange (const std::vector<Range>& v, const std::string& id)
{
    for (auto& r : v) if (r.id == id) return &r;
    return nullptr;
}

inline float sampleRange (const Range& r, Rand& rnd)
{
    if (! r.set.empty()) return r.set[(size_t) rnd.below ((int) r.set.size())];
    if (r.hi <= r.lo) return r.lo;
    const float u = rnd.uni();
    if (r.log) return r.lo * std::pow (r.hi / r.lo, u);
    return r.lo + (r.hi - r.lo) * u;
}

//==============================================================================
inline std::vector<std::string> spcParamIds();   // definisano niže (prati SpectralParamTable)

inline const EngineRules& rules (int e)
{
    static const std::vector<EngineRules> all = []
    {
        std::vector<EngineRules> v (kNumEngines);

        // ===================================================================== PHYSICAL
        {
            auto& p = v[kPhy];
            p.prefix = "phy"; p.title = "PHYSICAL";
            p.params = { "phy.age", "phy.hammer", "phy.strings", "phy.inharm", "phy.tuning", "phy.detune", "phy.soundboard", "phy.cabinet",
                         "phy.sympathetic", "phy.damper", "phy.dynamics", "phy.harmonics", "phy.mechanics", "phy.performer", "phy.reverbMix",
                         "phy.reverbMode", "phy.imperfection", "phy.seed", "phy.softAmt", "phy.width", "phy.A", "phy.D", "phy.S", "phy.R" };
            p.base = { R ("phy.age", 0.10f, 0.40f), R ("phy.hammer", 0.35f, 0.65f), R ("phy.strings", 0.60f, 0.95f), R ("phy.inharm", 0.35f, 0.65f),
                       R ("phy.tuning", 0.75f, 0.98f), R ("phy.detune", 0.10f, 0.35f), R ("phy.soundboard", 0.45f, 0.75f), R ("phy.cabinet", 0.30f, 0.60f),
                       R ("phy.sympathetic", 0.30f, 0.65f), R ("phy.damper", 0.60f, 0.90f), R ("phy.dynamics", 0.55f, 0.85f),
                       S ("phy.harmonics", { 192, 256, 384, 512 }), R ("phy.mechanics", 0.15f, 0.40f), R ("phy.performer", 0.0f, 0.12f),
                       R ("phy.reverbMix", 0.10f, 0.28f), S ("phy.reverbMode", { 0, 1 }), R ("phy.imperfection", 0.15f, 0.40f), R ("phy.seed", 1, 99999),
                       R ("phy.softAmt", 0.40f, 0.80f), R ("phy.width", 0.50f, 0.90f),
                       S ("phy.A", { 0 }), S ("phy.D", { 1 }), S ("phy.S", { 1 }), S ("phy.R", { 0 }) };
            auto cat = [&p] (const char* n, std::vector<Range> r, std::vector<std::string> a, std::vector<std::string> no) -> Category&
            { p.categories.push_back ({ n, std::move (r), std::move (a), std::move (no) }); return p.categories.back(); };
            cat ("Concert Upright", { R ("phy.age", 0.02f, 0.15f), R ("phy.hammer", 0.45f, 0.65f), R ("phy.strings", 0.85f, 1.0f), R ("phy.tuning", 0.92f, 1.0f),
                                      R ("phy.detune", 0.08f, 0.20f), R ("phy.soundboard", 0.60f, 0.85f), R ("phy.reverbMix", 0.12f, 0.25f), S ("phy.reverbMode", { 1 }),
                                      R ("phy.mechanics", 0.10f, 0.25f), R ("phy.performer", 0.0f, 0.05f), R ("phy.imperfection", 0.10f, 0.25f) },
                 { "Polished", "Recital", "Evening", "Golden", "Noble", "Clear", "Steady", "Elegant", "Balanced", "Classic", "Pure", "Royal" },
                 { "Upright", "Concert", "Recital", "Stage" });
            cat ("Studio Close", { R ("phy.reverbMix", 0.02f, 0.10f), S ("phy.reverbMode", { 0 }), R ("phy.mechanics", 0.25f, 0.50f), R ("phy.performer", 0.05f, 0.20f),
                                   R ("phy.width", 0.70f, 1.0f), R ("phy.hammer", 0.50f, 0.70f), R ("phy.cabinet", 0.45f, 0.70f), R ("phy.age", 0.05f, 0.30f) },
                 { "Close", "Dry", "Direct", "Booth", "Tracking", "Session", "Present", "Upfront", "Focused", "Tight", "Natural", "Candid" },
                 { "Studio", "Mic", "Room", "Take" });
            cat ("Felt & Soft", { R ("phy.hammer", 0.05f, 0.30f), R ("phy.mechanics", 0.30f, 0.55f), R ("phy.damper", 0.50f, 0.80f), R ("phy.reverbMix", 0.10f, 0.30f),
                                  R ("phy.dynamics", 0.40f, 0.70f), S ("phy.harmonics", { 96, 128, 192, 256 }), R ("phy.performer", 0.05f, 0.25f) },
                 { "Felted", "Hushed", "Muted", "Cotton", "Lullaby", "Whisper", "Velvet", "Soft", "Quiet", "Tender", "Midnight", "Woolen" },
                 { "Felt", "Keys", "Upright", "Room" });
            cat ("Bright & Pop", { R ("phy.hammer", 0.70f, 0.95f), R ("phy.strings", 0.85f, 1.0f), R ("phy.inharm", 0.45f, 0.70f), R ("phy.dynamics", 0.60f, 0.90f),
                                   R ("phy.cabinet", 0.25f, 0.45f), R ("phy.reverbMix", 0.05f, 0.20f), R ("phy.age", 0.02f, 0.20f), R ("phy.tuning", 0.90f, 1.0f) },
                 { "Bright", "Punchy", "Sparkling", "Crisp", "Glossy", "Radio", "Hit", "Snappy", "Chart", "Shiny", "Neon", "Bold" },
                 { "Pop", "Upright", "Keys", "Ballad" });
            cat ("Vintage Upright", { R ("phy.age", 0.45f, 0.70f), R ("phy.strings", 0.45f, 0.70f), R ("phy.tuning", 0.60f, 0.85f), R ("phy.detune", 0.25f, 0.45f),
                                      R ("phy.imperfection", 0.35f, 0.60f), R ("phy.mechanics", 0.30f, 0.50f) },
                 { "Parlour", "Faded", "Sepia", "Old", "Weathered", "Attic", "Heirloom", "Antique", "Dusty", "Mellow", "Family", "Postwar" },
                 { "Upright", "Parlour", "Piano", "Salon" });
            cat ("Honky-Tonk", { R ("phy.detune", 0.60f, 0.95f), R ("phy.tuning", 0.45f, 0.70f), R ("phy.age", 0.40f, 0.70f), R ("phy.hammer", 0.60f, 0.85f),
                                 R ("phy.cabinet", 0.50f, 0.80f), R ("phy.reverbMix", 0.03f, 0.15f), S ("phy.reverbMode", { 0 }) },
                 { "Saloon", "Barrel", "Rag", "Tavern", "Wild", "Dusty", "Ragtime", "Rowdy", "Boardwalk", "Frontier", "Juke", "Tin" },
                 { "Tonk", "Upright", "Joint", "Keys" });
            cat ("Damaged & Lo-Fi", { R ("phy.age", 0.75f, 1.0f), R ("phy.strings", 0.10f, 0.40f), R ("phy.tuning", 0.20f, 0.50f), R ("phy.detune", 0.40f, 0.80f),
                                      R ("phy.imperfection", 0.60f, 0.95f), R ("phy.damper", 0.20f, 0.50f), S ("phy.harmonics", { 32, 48, 64, 96, 128 }),
                                      R ("phy.mechanics", 0.40f, 0.80f) },
                 { "Broken", "Rusted", "Warped", "Cracked", "Flooded", "Forgotten", "Ruined", "Basement", "Derelict", "Tired", "Haunted", "Smoked" },
                 { "Upright", "Relic", "Wreck", "Keys" });
            cat ("Hall & Cathedral", { R ("phy.reverbMix", 0.35f, 0.60f), S ("phy.reverbMode", { 1, 2 }), R ("phy.sympathetic", 0.55f, 0.85f), R ("phy.damper", 0.50f, 0.80f),
                                       R ("phy.width", 0.80f, 1.0f), R ("phy.R", 0.5f, 2.5f), R ("phy.age", 0.05f, 0.35f) },
                 { "Vaulted", "Distant", "Sacred", "Nave", "Echoing", "Stone", "Choir", "Lofty", "Open", "Spacious", "Cloister", "Solemn" },
                 { "Hall", "Cathedral", "Chapel", "Space" });
            cat ("Intimate Performer", { R ("phy.performer", 0.35f, 0.80f), R ("phy.mechanics", 0.40f, 0.75f), R ("phy.reverbMix", 0.05f, 0.18f), S ("phy.reverbMode", { 0 }),
                                         R ("phy.hammer", 0.25f, 0.50f), R ("phy.dynamics", 0.60f, 0.90f) },
                 { "Bedroom", "Late", "Breathing", "Diary", "Living", "Private", "Kitchen", "Rainy", "Sunday", "Confessional", "Homely", "Personal" },
                 { "Session", "Upright", "Room", "Player" });
            auto& ex = cat ("Experimental", { S ("phy.harmonics", { 8, 12, 16, 24, 32, 48 }), R ("phy.inharm", 0.70f, 1.0f), R ("phy.A", 0.02f, 0.8f), R ("phy.D", 0.5f, 4.0f),
                                              R ("phy.S", 0.5f, 0.9f), R ("phy.R", 0.8f, 4.0f), R ("phy.sympathetic", 0.70f, 1.0f), R ("phy.imperfection", 0.50f, 1.0f),
                                              R ("phy.reverbMix", 0.20f, 0.50f), S ("phy.reverbMode", { 0, 1, 2 }) },
                            { "Prepared", "Ghost", "Swelling", "Bowed", "Alien", "Frozen", "Glass", "Hollow", "Reverse", "Orbital", "Spectral", "Drifting" },
                            { "Strings", "Piano", "Harp", "Field" });
            ex.maxTailSeconds = 14.0f;
            p.categories[7].maxTailSeconds = 12.0f;
        }

        // ===================================================================== SPECTRAL
        {
            auto& p = v[kSpc];
            p.prefix = "spc"; p.title = "SPECTRAL";
            p.params = spcParamIds();
            // osnovni opsezi su oko podrazumijevanih vrijednosti modela (vidi SpectralParamTable.h)
            p.base = { S ("spc.type", { 0 }), R ("spc.tone", 0.40f, 0.60f), R ("spc.bell", 0.35f, 0.60f), R ("spc.bark", 0.25f, 0.50f), R ("spc.decay", 0.40f, 0.65f),
                       R ("spc.hammer", 0.40f, 0.65f), R ("spc.drive", 0.10f, 0.30f), S ("spc.modType", { 0, 1 }), R ("spc.modRate", 3.0f, 6.0f),
                       R ("spc.modDepth", 0.20f, 0.45f), R ("spc.comp", 0.20f, 0.40f), R ("spc.space", 0.08f, 0.25f),
                       R ("spc.harmLevel", 0.85f, 1.0f), R ("spc.bellLevel", 0.45f, 0.75f), R ("spc.transLevel", 0.45f, 0.75f), R ("spc.releaseLevel", 0.35f, 0.65f),
                       R ("spc.bodyLevel", 0.20f, 0.40f), R ("spc.partials", 12, 16), R ("spc.evenOdd", -0.15f, 0.15f), R ("spc.tilt", -0.15f, 0.15f),
                       R ("spc.stretch", 0.20f, 0.40f), R ("spc.keyTilt", 0.40f, 0.60f), R ("spc.noiseLevel", 0.35f, 0.60f), R ("spc.noiseFreq", 2200, 4000),
                       R ("spc.noiseDecay", 0.005f, 0.012f), R ("spc.thumpLevel", 0.35f, 0.60f), R ("spc.thumpFreq", 140, 230), R ("spc.bellRatio", 0.9f, 1.1f),
                       R ("spc.bellDecay", 0.25f, 0.50f), R ("spc.bellDetune", 0.15f, 0.40f), R ("spc.bellVel", 0.55f, 0.85f), R ("spc.bellSpread", 0.35f, 0.65f),
                       R ("spc.decayHF", 3.0f, 5.0f), R ("spc.twoStage", 0.35f, 0.65f), R ("spc.releaseTime", 0.10f, 0.22f), R ("spc.damperNoise", 0.25f, 0.55f),
                       R ("spc.decayKey", 0.40f, 0.60f), R ("spc.bodyFreq", 170, 290), R ("spc.bodyQ", 1.0f, 2.2f), R ("spc.tonebar", 0.30f, 0.50f),
                       R ("spc.cabinet", 0.30f, 0.50f), R ("spc.velBright", 0.45f, 0.75f), R ("spc.velBell", 0.45f, 0.75f), R ("spc.velBark", 0.55f, 0.85f),
                       R ("spc.velRange", 28, 40), R ("spc.velTrans", 0.55f, 0.85f), R ("spc.compAttack", 0.006f, 0.016f), R ("spc.compRelease", 0.10f, 0.22f),
                       R ("spc.compMakeup", 2.0f, 4.0f), R ("spc.driveAsym", 0.20f, 0.40f), R ("spc.bass", -1.5f, 1.5f), R ("spc.mid", -1.5f, 1.5f),
                       R ("spc.midFreq", 600, 1100), R ("spc.treble", -1.5f, 1.5f), R ("spc.pickupPos", 0.40f, 0.60f), R ("spc.pickupEven", 0.40f, 0.60f),
                       R ("spc.pickupOdd", 0.20f, 0.40f), R ("spc.flash", 0.30f, 0.50f), R ("spc.flashTime", 0.02f, 0.04f), R ("spc.voiceDetune", 0.10f, 0.30f),
                       R ("spc.stereoSpread", 0.40f, 0.65f),
                       S ("spc.A", { 0 }), S ("spc.D", { 1 }), S ("spc.S", { 1 }), S ("spc.R", { 0 }) };
            auto cat = [&p] (const char* n, std::vector<Range> r, std::vector<std::string> a, std::vector<std::string> no) -> Category&
            { p.categories.push_back ({ n, std::move (r), std::move (a), std::move (no) }); return p.categories.back(); };
            cat ("Tine 73 Classic", { S ("spc.type", { 0 }), R ("spc.bark", 0.30f, 0.55f), R ("spc.bell", 0.45f, 0.70f), S ("spc.modType", { 1 }),
                                      R ("spc.modDepth", 0.20f, 0.45f), R ("spc.modRate", 3.0f, 6.0f), R ("spc.drive", 0.10f, 0.30f) },
                 { "Stage", "Classic", "Soul", "Studio", "Smooth", "Groove", "Session", "Velvet", "Seventies", "Motor", "Satin", "Sunset" },
                 { "Tines", "Stage", "Tine Piano", "Keys" });
            cat ("Suitcase Stereo", { S ("spc.type", { 1 }), S ("spc.modType", { 2 }), R ("spc.modDepth", 0.40f, 0.80f), R ("spc.modRate", 2.5f, 6.0f),
                                      R ("spc.tone", 0.35f, 0.55f), R ("spc.bass", 1.0f, 5.0f), R ("spc.stereoSpread", 0.55f, 0.85f) },
                 { "Suitcase", "Swirling", "Stereo", "Lounge", "Wide", "Rolling", "Panning", "Cozy", "Warm", "Floating", "Silky", "Easy" },
                 { "Suitcase", "Tines", "Pan", "Keys" });
            cat ("Reed 200", { S ("spc.type", { 2 }), S ("spc.modType", { 0, 1 }), R ("spc.bark", 0.40f, 0.80f), R ("spc.drive", 0.20f, 0.50f), R ("spc.tone", 0.45f, 0.70f) },
                 { "Reedy", "Nasal", "Soulful", "Gritty", "Funky", "Breakfast", "Woody", "Honky", "Buzzing", "Chunky", "Dirty", "Mod" },
                 { "Reed", "Reed Piano", "Classroom", "Keys" });
            cat ("Electric Grand", { S ("spc.type", { 3 }), S ("spc.modType", { 0, 3 }), R ("spc.modDepth", 0.10f, 0.35f), R ("spc.tone", 0.55f, 0.80f), R ("spc.bell", 0.10f, 0.30f) },
                 { "Arena", "Eighties", "Ballad", "Stage", "Shimmering", "Power", "Chorused", "Glam", "Prog", "Synthpop", "Big", "Crystal" },
                 { "Grand", "Stage Grand", "Electric", "Keys" });
            cat ("FM EP", { S ("spc.type", { 4 }), R ("spc.bell", 0.40f, 0.80f), R ("spc.tone", 0.50f, 0.80f), S ("spc.modType", { 0, 3 }), R ("spc.space", 0.15f, 0.35f) },
                 { "Digital", "Glassy", "Eighties", "Crystal", "Bell", "Chime", "Silver", "Pristine", "Sparkle", "Clean", "Icy", "Polished" },
                 { "EP", "Digital EP", "Tines", "Keys" });
            cat ("Barky & Driven", { S ("spc.type", { 0, 1, 2 }), R ("spc.bark", 0.75f, 1.0f), R ("spc.drive", 0.55f, 0.95f), R ("spc.velBark", 0.70f, 1.0f),
                                     R ("spc.comp", 0.40f, 0.70f), R ("spc.driveAsym", 0.30f, 0.60f), R ("spc.compMakeup", 4.0f, 8.0f) },
                 { "Barking", "Driven", "Overdriven", "Growling", "Crunchy", "Snarling", "Fuzzy", "Hot", "Raw", "Biting", "Burning", "Angry" },
                 { "Tines", "Reed", "Stage", "Keys" });
            cat ("Mellow & Dark", { S ("spc.type", { 0, 1, 3 }), R ("spc.tone", 0.10f, 0.35f), R ("spc.bell", 0.10f, 0.35f), R ("spc.bark", 0.0f, 0.25f),
                                    R ("spc.treble", -8.0f, -3.0f), R ("spc.hammer", 0.20f, 0.45f), S ("spc.modType", { 0, 1 }) },
                 { "Mellow", "Dark", "Round", "Dusky", "Smoky", "Woolly", "Gentle", "Lamplight", "Night", "Muted", "Amber", "Low-Lit" },
                 { "Tines", "Keys", "EP", "Stage" });
            cat ("Chorus & Phaser", { S ("spc.type", { 0, 1, 3, 4 }), S ("spc.modType", { 3, 4 }), R ("spc.modDepth", 0.45f, 0.85f), R ("spc.modRate", 0.2f, 2.5f),
                                      R ("spc.space", 0.20f, 0.45f) },
                 { "Phased", "Chorused", "Swirly", "Liquid", "Psychedelic", "Jet", "Wavy", "Underwater", "Spinning", "Lush", "Fluid", "Rotating" },
                 { "Tines", "EP", "Keys", "Stage" });
            cat ("Worn Vintage", { S ("spc.type", { 0, 1, 2 }), R ("spc.voiceDetune", 0.50f, 0.90f), R ("spc.bellDetune", 0.50f, 0.90f), R ("spc.stretch", 0.50f, 0.90f),
                                   R ("spc.drive", 0.20f, 0.50f), R ("spc.noiseLevel", 0.50f, 0.80f), R ("spc.damperNoise", 0.50f, 0.90f), R ("spc.treble", -6.0f, -1.0f) },
                 { "Worn", "Tired", "Thrift", "Garage", "Dusty", "Bent", "Wobbly", "Second-Hand", "Tape", "Weathered", "Rusty", "Crackling" },
                 { "Tines", "Reed", "Keys", "EP" });
            auto& amb = cat ("Ambient Space", { S ("spc.type", { 0, 1, 3, 4 }), R ("spc.space", 0.50f, 0.90f), R ("spc.A", 0.05f, 0.6f), R ("spc.R", 1.0f, 4.0f),
                                                R ("spc.decay", 0.70f, 1.0f), S ("spc.modType", { 1, 3 }) },
                               { "Floating", "Distant", "Dreaming", "Cloud", "Aurora", "Nebula", "Misty", "Weightless", "Horizon", "Tidal", "Hazy", "Starlit" },
                               { "Tines", "EP", "Keys", "Space" });
            amb.maxTailSeconds = 12.0f;
        }

        // ===================================================================== VOLTAGE
        {
            auto& p = v[kVlt];
            p.prefix = "vlt"; p.title = "VOLTAGE";
            for (const char* o : { "vlt.oA.", "vlt.oB." })
                for (const char* n : { "Wave", "Level", "Oct", "Semi", "Fine", "Shape", "Drift", "Pan", "Cutoff", "Reso", "FltEnv", "Key", "Drive", "FA", "FD", "FS", "FR" })
                    p.params.push_back (std::string (o) + n);
            for (const char* n : { "vlt.sync", "vlt.fm", "vlt.ring", "vlt.shOn", "vlt.shAmount", "vlt.shPitch", "vlt.shPitchFb", "vlt.shSize", "vlt.shDecay",
                                   "vlt.shDiff", "vlt.shMod", "vlt.shHigh", "vlt.shLow", "vlt.shMix", "vlt.shWidth", "vlt.shFb", "vlt.A", "vlt.D", "vlt.S", "vlt.R" })
                p.params.push_back (n);
            // talasni oblici: 0 Sine, 1 Triangle, 2 Saw, 3 Square, 4 Pulse, 5 SuperSaw, 6 Organ, 7 Strings, 8 Choir, 9 SyncSaw, 10 FM Bell, 11 Noise
            for (const char* o : { "vlt.oA.", "vlt.oB." })
            {
                const bool a = o[5] == 'A';
                auto id = [o] (const char* n) { return std::string (o) + n; };
                auto RR = [&id] (const char* n, float lo, float hi) { return R (id (n).c_str(), lo, hi); };
                auto SS = [&id] (const char* n, std::vector<float> s) { return S (id (n).c_str(), std::move (s)); };
                p.base.push_back (SS ("Wave", { 2 }));            p.base.push_back (RR ("Level", 0.45f, 0.70f));
                p.base.push_back (SS ("Oct", { 0 }));             p.base.push_back (SS ("Semi", { 0 }));
                p.base.push_back (RR ("Fine", a ? -6.0f : 1.0f, a ? -1.0f : 6.0f));
                p.base.push_back (RR ("Shape", 0.30f, 0.70f));    p.base.push_back (RR ("Drift", 0.15f, 0.45f));
                p.base.push_back (RR ("Pan", a ? -0.45f : 0.10f, a ? -0.10f : 0.45f));
                p.base.push_back (RR ("Cutoff", 1500, 7000));     p.base.push_back (RR ("Reso", 0.05f, 0.35f));
                p.base.push_back (RR ("FltEnv", 0.05f, 0.45f));   p.base.push_back (RR ("Key", 0.30f, 0.70f));
                p.base.push_back (RR ("Drive", 0.10f, 0.40f));    p.base.push_back (RR ("FA", 0.002f, 0.05f));
                p.base.push_back (RR ("FD", 0.20f, 1.20f));       p.base.push_back (RR ("FS", 0.40f, 0.80f));
                p.base.push_back (RR ("FR", 0.20f, 1.00f));
            }
            for (auto r : { S ("vlt.sync", { 0 }), S ("vlt.fm", { 0 }), S ("vlt.ring", { 0 }), S ("vlt.shOn", { 0 }), R ("vlt.shAmount", 0.40f, 0.65f),
                            S ("vlt.shPitch", { 3 }), R ("vlt.shPitchFb", 0.25f, 0.45f), R ("vlt.shSize", 0.55f, 0.85f), R ("vlt.shDecay", 3.0f, 7.0f),
                            R ("vlt.shDiff", 0.55f, 0.85f), R ("vlt.shMod", 0.20f, 0.45f), R ("vlt.shHigh", 5000, 9000), R ("vlt.shLow", 90, 200),
                            R ("vlt.shMix", 0.25f, 0.45f), R ("vlt.shWidth", 0.80f, 1.0f), R ("vlt.shFb", 0.20f, 0.40f),
                            R ("vlt.A", 0.005f, 0.05f), R ("vlt.D", 0.30f, 1.20f), R ("vlt.S", 0.60f, 0.90f), R ("vlt.R", 0.20f, 0.80f) })
                p.base.push_back (r);
            auto both = [] (const char* n, std::vector<float> s) { return std::vector<Range> { S ((std::string ("vlt.oA.") + n).c_str(), s), S ((std::string ("vlt.oB.") + n).c_str(), s) }; };
            auto bothR = [] (const char* n, float lo, float hi) { return std::vector<Range> { R ((std::string ("vlt.oA.") + n).c_str(), lo, hi), R ((std::string ("vlt.oB.") + n).c_str(), lo, hi) }; };
            auto join = [] (std::initializer_list<std::vector<Range>> parts) { std::vector<Range> o; for (auto& x : parts) o.insert (o.end(), x.begin(), x.end()); return o; };
            auto cat = [&p] (const char* n, std::vector<Range> r, std::vector<std::string> a, std::vector<std::string> no) -> Category&
            { p.categories.push_back ({ n, std::move (r), std::move (a), std::move (no) }); return p.categories.back(); };

            cat ("Warm Pads", join ({ { S ("vlt.oA.Wave", { 5, 7, 8, 2 }), S ("vlt.oB.Wave", { 7, 8, 1, 5 }), R ("vlt.A", 0.3f, 1.2f), R ("vlt.R", 1.2f, 3.0f),
                                        R ("vlt.S", 0.75f, 0.95f) }, bothR ("Cutoff", 1200, 4500), bothR ("FA", 0.2f, 1.0f) }),
                 { "Warm", "Analog", "Velvet", "Soft", "Glowing", "Evening", "Mellow", "Hazy", "Golden", "Cushioned", "Blanket", "Dusk" },
                 { "Pad", "Layer", "Cloud", "Wash" });
            auto& shp = cat ("Shimmer Pads", join ({ { S ("vlt.shOn", { 1 }), R ("vlt.shMix", 0.35f, 0.60f), R ("vlt.shDecay", 5.0f, 14.0f), S ("vlt.shPitch", { 2, 3, 4 }),
                                                       R ("vlt.A", 0.4f, 1.5f), R ("vlt.R", 1.5f, 3.5f), S ("vlt.oA.Wave", { 7, 8, 1, 0, 5 }), S ("vlt.oB.Wave", { 7, 8, 1, 0 }) },
                                                     bothR ("Cutoff", 1500, 5000) }),
                              { "Shimmering", "Celestial", "Angelic", "Radiant", "Ethereal", "Heavenly", "Luminous", "Glacial", "Halo", "Crystal", "Astral", "Eternal" },
                              { "Pad", "Choir", "Light", "Bloom" });
            shp.maxTailSeconds = 10.0f;
            cat ("Strings & Choir", join ({ { S ("vlt.oA.Wave", { 7, 8 }), S ("vlt.oB.Wave", { 7, 8, 1 }), R ("vlt.A", 0.15f, 0.6f), R ("vlt.R", 0.8f, 2.0f) },
                                            bothR ("Cutoff", 2500, 6000) }),
                 { "Ensemble", "Orchestral", "Vintage", "String-Machine", "Silk", "Cathedral", "Velour", "Hymn", "Lush", "Chamber", "Breathy", "Choral" },
                 { "Strings", "Choir", "Ensemble", "Section" });
            cat ("Brass & Poly", join ({ { S ("vlt.oA.Wave", { 2, 4, 5 }), S ("vlt.oB.Wave", { 2, 4, 3 }), R ("vlt.A", 0.01f, 0.06f), R ("vlt.S", 0.70f, 0.90f) },
                                         bothR ("FA", 0.01f, 0.08f), bothR ("FD", 0.2f, 0.6f), bothR ("FltEnv", 0.30f, 0.60f), bothR ("Cutoff", 900, 2500) }),
                 { "Brassy", "Poly", "Stab", "Fanfare", "Bold", "Jump", "Synth", "Heroic", "Bright", "Funky", "Stately", "Retro" },
                 { "Brass", "Poly", "Horns", "Section" });
            cat ("Leads", join ({ { S ("vlt.oA.Wave", { 2, 3, 9, 4 }), S ("vlt.oB.Wave", { 2, 3, 4 }), S ("vlt.oB.Oct", { 0, 1 }), R ("vlt.oB.Fine", 3.0f, 9.0f),
                                    R ("vlt.A", 0.002f, 0.02f), R ("vlt.S", 0.80f, 1.0f), R ("vlt.R", 0.1f, 0.4f) },
                                  bothR ("Reso", 0.20f, 0.50f), bothR ("Drive", 0.30f, 0.60f), bothR ("Cutoff", 1800, 6000) }),
                 { "Screaming", "Singing", "Solo", "Cutting", "Liquid", "Searing", "Lyrical", "Biting", "Wailing", "Laser", "Silver", "Prog" },
                 { "Lead", "Solo", "Line", "Voice" });
            auto& bass = cat ("Bass", join ({ { S ("vlt.oA.Wave", { 2, 3, 4, 0 }), S ("vlt.oB.Wave", { 2, 3, 0 }), R ("vlt.A", 0.001f, 0.01f), R ("vlt.D", 0.3f, 1.0f),
                                                R ("vlt.S", 0.5f, 0.9f), R ("vlt.R", 0.05f, 0.25f), S ("vlt.oA.Pan", { 0 }), S ("vlt.oB.Pan", { 0 }) },
                                              both ("Oct", { -2, -1 }), bothR ("Cutoff", 300, 1200), bothR ("Reso", 0.20f, 0.60f), bothR ("FltEnv", 0.30f, 0.70f),
                                              bothR ("FD", 0.1f, 0.45f), bothR ("FS", 0.1f, 0.4f) }),
                              { "Deep", "Round", "Rubber", "Sub", "Fat", "Punchy", "Funk", "Ladder", "Growl", "Pluck", "Warm", "Acid" },
                              { "Bass", "Low", "Bottom", "Line" });
            bass.maxTailSeconds = 6.0f;
            cat ("Keys & Plucks", join ({ { S ("vlt.oA.Wave", { 2, 3, 4, 1 }), S ("vlt.oB.Wave", { 1, 2, 3, 0 }), R ("vlt.A", 0.001f, 0.01f), R ("vlt.D", 0.3f, 1.2f),
                                            R ("vlt.S", 0.0f, 0.25f), R ("vlt.R", 0.2f, 0.6f) }, bothR ("FltEnv", 0.40f, 0.80f), bothR ("FD", 0.1f, 0.6f), bothR ("FS", 0.0f, 0.3f) }),
                 { "Plucked", "Bouncy", "Glassy", "Harp", "Mallet", "Thumb", "Staccato", "Dotted", "Sparkle", "Clocks", "Rain", "Droplet" },
                 { "Pluck", "Keys", "Mallet", "Tap" });
            auto& org = cat ("Organ", join ({ { S ("vlt.oA.Wave", { 6 }), S ("vlt.oB.Wave", { 6, 0 }), R ("vlt.A", 0.001f, 0.01f), S ("vlt.S", { 1 }),
                                                R ("vlt.R", 0.05f, 0.15f) }, bothR ("Cutoff", 5000, 12000), bothR ("Drift", 0.05f, 0.20f), bothR ("Shape", 0.20f, 0.90f),
                                              bothR ("FltEnv", 0.0f, 0.10f) }),
                             { "Combo", "Gospel", "Drawbar", "Church", "Rock", "Jazz", "Percussive", "Mellow", "Cheesy", "Full", "Theatre", "Chapel" },
                             { "Organ", "Combo", "Console", "Stops" });
            org.velocitySensitive = false;   // orgulje po prirodi ne reaguju na jačinu udara
            cat ("Bells & FM", join ({ { S ("vlt.oA.Wave", { 10, 0, 1 }), S ("vlt.oB.Wave", { 0, 10, 1 }), R ("vlt.fm", 0.2f, 0.7f), R ("vlt.A", 0.001f, 0.01f),
                                         R ("vlt.D", 1.0f, 3.5f), R ("vlt.S", 0.0f, 0.2f), R ("vlt.R", 0.8f, 2.5f), R ("vlt.ring", 0.0f, 0.3f) }, bothR ("Cutoff", 5000, 12000) }),
                 { "Tubular", "Glass", "Temple", "Music-Box", "Gong", "Celeste", "Crystal", "Clock", "Chiming", "Silver", "Frost", "Toy" },
                 { "Bells", "Chimes", "FM", "Tones" });
            cat ("Sync & Ring FX", join ({ { S ("vlt.sync", { 1 }), R ("vlt.ring", 0.2f, 0.8f), S ("vlt.oA.Wave", { 2, 9, 3 }), S ("vlt.oB.Wave", { 2, 3, 9 }),
                                             S ("vlt.oB.Semi", { 5, 7, 12 }) }, bothR ("FltEnv", 0.30f, 0.70f), bothR ("Drive", 0.30f, 0.60f) }),
                 { "Metallic", "Ripping", "Robotic", "Clangorous", "Tearing", "Electric", "Mutant", "Circuit", "Glitch", "Ring", "Hard", "Sparking" },
                 { "Sync", "FX", "Lead", "Tone" });
        }
        return v;
    }();
    return all[(size_t) std::max (0, std::min ((int) kNumEngines - 1, e))];
}

inline std::vector<std::string> spcParamIds()
{
    // isti redoslijed kao spectralParamTable() (61 parametar) + ADSR
    return { "spc.type", "spc.tone", "spc.bell", "spc.bark", "spc.decay", "spc.hammer", "spc.drive", "spc.modType", "spc.modRate", "spc.modDepth", "spc.comp", "spc.space",
             "spc.harmLevel", "spc.bellLevel", "spc.transLevel", "spc.releaseLevel", "spc.bodyLevel", "spc.partials", "spc.evenOdd", "spc.tilt", "spc.stretch",
             "spc.keyTilt", "spc.noiseLevel", "spc.noiseFreq", "spc.noiseDecay", "spc.thumpLevel", "spc.thumpFreq", "spc.bellRatio", "spc.bellDecay",
             "spc.bellDetune", "spc.bellVel", "spc.bellSpread", "spc.decayHF", "spc.twoStage", "spc.releaseTime", "spc.damperNoise", "spc.decayKey",
             "spc.bodyFreq", "spc.bodyQ", "spc.tonebar", "spc.cabinet", "spc.velBright", "spc.velBell", "spc.velBark", "spc.velRange", "spc.velTrans",
             "spc.compAttack", "spc.compRelease", "spc.compMakeup", "spc.driveAsym", "spc.bass", "spc.mid", "spc.midFreq", "spc.treble", "spc.pickupPos",
             "spc.pickupEven", "spc.pickupOdd", "spc.flash", "spc.flashTime", "spc.voiceDetune", "spc.stereoSpread",
             "spc.A", "spc.D", "spc.S", "spc.R" };
}

//==============================================================================
// koherentnost: odnosi među parametrima koje fizički ima smisla poštovati
inline void applyCoherence (int e, const EngineRules& r, std::vector<float>& v)
{
    auto at = [&] (const char* id) -> float* { for (size_t i = 0; i < r.params.size(); ++i) if (r.params[i] == id) return &v[i]; return nullptr; };
    if (e == kPhy)
    {
        // star instrument: žice i štimovanje ne mogu biti kao nove
        const float age = *at ("phy.age");
        *at ("phy.tuning")  = std::min (*at ("phy.tuning"), 1.05f - 0.6f * age);
        *at ("phy.strings") = std::min (*at ("phy.strings"), 1.10f - 0.7f * age);
        // mekan čekić ne ide uz ekstremnu dinamiku
        if (*at ("phy.hammer") < 0.25f) *at ("phy.dynamics") = std::min (*at ("phy.dynamics"), 0.75f);
        *at ("phy.seed") = std::round (*at ("phy.seed"));
    }
    else if (e == kSpc)
    {
        // jak kompresor bez makeup-a gubi nivo: makeup prati količinu kompresije
        *at ("spc.compMakeup") = std::max (*at ("spc.compMakeup"), 1.0f + 8.0f * std::max (0.0f, *at ("spc.comp") - 0.3f));
        *at ("spc.partials") = std::round (*at ("spc.partials"));
        // spori attack/release ambient preseta: S ostaje visok da ton ne nestane
        if (*at ("spc.A") > 0.04f) *at ("spc.S") = 1.0f;
    }
    else
    {
        // VOLTAGE: bar jedan oscilator mora biti čujan; kod sync-a B je "slave" i nosi zvuk
        float* la = at ("vlt.oA.Level"); float* lb = at ("vlt.oB.Level");
        if (std::max (*la, *lb) < 0.45f) *la = 0.55f;
        if (*at ("vlt.sync") > 0.5f) *lb = std::max (*lb, 0.6f);
        // veoma visoka rezonanca uz jak drive pravi neprijatne pikove
        for (const char* o : { "vlt.oA.", "vlt.oB." })
        {
            float* reso = at ((std::string (o) + "Reso").c_str());
            float* drive = at ((std::string (o) + "Drive").c_str());
            if (*reso > 0.45f) *drive = std::min (*drive, 0.45f);
        }
    }
}

// jedan kandidat: kategorija + seed → vrijednosti (u jedinicama parametra, redom kao rules(e).params)
inline std::vector<float> samplePreset (int e, int category, uint64_t seed)
{
    const auto& r = rules (e);
    const auto& c = r.categories[(size_t) category];
    Rand rnd (seed * 977u + (uint64_t) e * 131u + (uint64_t) category * 7919u);
    std::vector<float> v (r.params.size());
    for (size_t i = 0; i < r.params.size(); ++i)
    {
        const Range* rg = findRange (c.ranges, r.params[i]);
        if (! rg) rg = findRange (r.base, r.params[i]);
        v[i] = rg ? sampleRange (*rg, rnd) : 0.0f;
    }
    applyCoherence (e, r, v);
    return v;
}

inline std::string presetName (int e, int category, int index)
{
    // index 0..(adj × noun): ime = pridjev + imenica, svako jedinstveno unutar kategorije
    const auto& c = rules (e).categories[(size_t) category];
    const size_t na = c.adjectives.size(), nn = c.nouns.size();
    const size_t a = (size_t) index % na, n = ((size_t) index / na + (size_t) index % nn) % nn;
    return c.adjectives[a] + " " + c.nouns[n];
}

// ime je loše ako pridjev i imenica dijele korijen ("Felted Felt", "Stage Stage", "Reedy Reed")
inline bool redundantName (const std::string& name)
{
    std::vector<std::string> w;
    std::string cur;
    for (char ch : name) { if (ch == ' ' || ch == '-') { if (! cur.empty()) w.push_back (cur); cur.clear(); } else cur += (char) std::tolower ((unsigned char) ch); }
    if (! cur.empty()) w.push_back (cur);
    for (size_t i = 0; i < w.size(); ++i)
        for (size_t j = i + 1; j < w.size(); ++j)
        {
            const size_t n = std::min<size_t> (4, std::min (w[i].size(), w[j].size()));
            if (w[i].compare (0, n, w[j], 0, n) == 0) return true;
        }
    return false;
}

} // namespace poshten::presets
