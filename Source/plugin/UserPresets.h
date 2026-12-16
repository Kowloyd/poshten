// POSHTEN — Physical Modeling Piano by fiftyONE3
// UserPresets.h : korisnički preseti — SAVE, SAVE AS, RENAME, DELETE, IMPORT, EXPORT, kategorije.
//
// Četiri opsega, svaki u svom folderu i sa najviše 300 preseta:
//   FULL      — cijeli instrument (sva tri engine-a, mikser, globalno, MIDI mapiranja se NE snimaju)
//   PHYSICAL / SPECTRAL / VOLTAGE — samo zvuk jednog engine-a (isti parametri kao fabrički preseti engine-a)
// Format: XML fajl .poshten (root POSHTEN_PRESET, atributi scope, name, category, version).
// Stari korisnički preseti (v0.1–v0.6, root = stanje plugina) se učitavaju kao FULL i sele u folder Full.
// Sve funkcije se pozivaju sa message threada.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class PoshtenProcessor;

namespace poshten
{
enum PresetScope { kScopeFull = 0, kScopePhysical, kScopeSpectral, kScopeVoltage, kNumScopes };
inline const char* scopeName (int s) { static const char* n[] { "FULL", "PHYSICAL", "SPECTRAL", "VOLTAGE" }; return n[juce::jlimit (0, 3, s)]; }
inline const char* scopeKey (int s)  { static const char* n[] { "full", "phy", "spc", "vlt" }; return n[juce::jlimit (0, 3, s)]; }

struct UserPreset
{
    juce::File file;
    juce::String name, category;
    int scope = kScopeFull;
};

class UserPresetManager
{
public:
    static constexpr int kMaxPerScope = 300;
    static constexpr int kFormatVersion = 5;

    explicit UserPresetManager (PoshtenProcessor& p) : proc (p) {}

    void setRootFolder (const juce::File& f) { root = f; migrated = false; }   // za testove
    juce::File rootFolder() const;
    juce::File folder (int scope) const;

    juce::Array<UserPreset> list (int scope) const;
    juce::StringArray categories (int scope) const;          // kategorije koje korisnički preseti koriste
    int count (int scope) const { return list (scope).size(); }

    // SAVE (overwrite = true prepisuje preset istog imena) / SAVE AS (overwrite = false: ime mora biti novo)
    juce::Result save (int scope, const juce::String& name, const juce::String& category, bool overwrite);
    juce::Result rename (const juce::File& f, const juce::String& newName);
    juce::Result remove (const juce::File& f);
    juce::Result importFile (const juce::File& src, UserPreset* imported = nullptr);
    juce::Result exportFile (const juce::File& preset, const juce::File& dest) const;
    juce::Result load (const juce::File& f);

    static bool readInfo (const juce::File& f, UserPreset& out);
    juce::File current[kNumScopes];                            // zadnji učitan / snimljen preset po opsegu (za SAVE)

private:
    PoshtenProcessor& proc;
    juce::File root;
    mutable bool migrated = false;
    void migrateLegacy() const;
    std::unique_ptr<juce::XmlElement> makeXml (int scope, const juce::String& name, const juce::String& category) const;
    juce::File fileFor (int scope, const juce::String& name) const;
    juce::Result applyXml (const juce::XmlElement& xml, int scope, const juce::String& name);
};
} // namespace poshten
