// POSHTEN — Physical Modeling Piano by fiftyONE3
// EnginePresets.h : pristup fabričkim bankama i inteligentni RANDOM (bez JUCE zavisnosti).
//
// Inteligentni RANDOM ne bira vrijednosti "naslijepo": uzima kategoriju, dva validirana preseta iz nje,
// pravi mješavinu (linearnu ili logaritamsku, zavisno od parametra) i dodaje blagu mutaciju unutar opsega
// kategorije, pa primijeni pravila koherentnosti. Rezultat ostaje u karakteru kategorije.
// Koliko takvih rezultata prolazi istu validaciju kao fabrički preseti mjeri alat poshten_preset_gen --random.
#pragma once
#include "PresetRules.h"
#include "FactoryBanks.h"

namespace poshten::presets
{
inline int numPresets (int e) { return factory::bank (e).numPresets; }
inline const factory::BankPreset* preset (int e, int i)
{
    const auto& b = factory::bank (e);
    return (i >= 0 && i < b.numPresets) ? &b.presets[i] : nullptr;
}

// indeks kategorije (redoslijed iz pravila) za preset
inline int categoryIndex (int e, const char* name)
{
    const auto& cats = rules (e).categories;
    for (size_t c = 0; c < cats.size(); ++c) if (cats[c].name == name) return (int) c;
    return -1;
}

// vrijednosti preseta redom kao rules(e).params (banka može imati drugačiji redoslijed / podskup)
inline std::vector<float> presetValues (int e, int i)
{
    const auto& b = factory::bank (e);
    const auto& r = rules (e);
    std::vector<float> v (r.params.size(), 0.0f);
    if (i < 0 || i >= b.numPresets) return {};
    for (size_t k = 0; k < r.params.size(); ++k)
    {
        const Range* rg = findRange (r.base, r.params[k]);
        v[k] = rg ? (rg->set.empty() ? 0.5f * (rg->lo + rg->hi) : rg->set.front()) : 0.0f;
        for (int j = 0; j < b.numParams; ++j)
            if (r.params[k] == b.ids[j]) { v[k] = b.presets[i].values[j]; break; }
    }
    return v;
}

inline std::vector<float> intelligentRandom (int e, uint64_t seed, int* outCategory = nullptr)
{
    const auto& b = factory::bank (e);
    const auto& r = rules (e);
    if (b.numPresets < 2) return {};
    Rand rnd (seed ^ 0xA5A5F00Dull);
    // kategorija sa bar dva preseta
    std::vector<std::vector<int>> byCat (r.categories.size());
    for (int i = 0; i < b.numPresets; ++i)
    {
        const int c = categoryIndex (e, b.presets[i].category);
        if (c >= 0) byCat[(size_t) c].push_back (i);
    }
    std::vector<int> usable;
    for (size_t c = 0; c < byCat.size(); ++c) if (byCat[c].size() >= 2) usable.push_back ((int) c);
    if (usable.empty()) return {};
    const int cat = usable[(size_t) rnd.below ((int) usable.size())];
    auto& list = byCat[(size_t) cat];
    const int ia = list[(size_t) rnd.below ((int) list.size())];
    int ib = ia;
    while (ib == ia) ib = list[(size_t) rnd.below ((int) list.size())];
    const auto va = presetValues (e, ia), vb = presetValues (e, ib);
    const float t = 0.25f + 0.5f * rnd.uni();
    const auto& c = r.categories[(size_t) cat];
    std::vector<float> v (va.size());
    for (size_t k = 0; k < v.size(); ++k)
    {
        const Range* rg = findRange (c.ranges, r.params[k]);
        if (! rg) rg = findRange (r.base, r.params[k]);
        if (! rg || ! rg->set.empty() || rg->hi <= rg->lo) { v[k] = rnd.uni() < t ? vb[k] : va[k]; continue; }
        float x = rg->log && va[k] > 0 && vb[k] > 0 ? va[k] * std::pow (vb[k] / va[k], t) : va[k] + (vb[k] - va[k]) * t;
        if (rnd.uni() < 0.5f)       // blaga mutacija: ±8 % opsega kategorije
        {
            const float span = rg->hi - rg->lo;
            x += (rnd.uni() * 2.0f - 1.0f) * 0.08f * span;
        }
        v[k] = std::clamp (x, rg->lo, rg->hi);
    }
    applyCoherence (e, r, v);
    if (outCategory) *outCategory = cat;
    return v;
}

} // namespace poshten::presets
