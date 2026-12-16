// POSHTEN — Physical Modeling Piano by fiftyONE3
// UserPresets.cpp
#include "UserPresets.h"
#include "PluginProcessor.h"
#include "../presets/PresetRules.h"

namespace poshten
{
namespace
{
const char* const kFolderNames[] { "Full", "Physical", "Spectral", "Voltage" };
juce::String cleanName (const juce::String& n) { return n.trim().substring (0, 64); }
int scopeFromKey (const juce::String& k)
{
    for (int s = 0; s < kNumScopes; ++s) if (k == scopeKey (s)) return s;
    return -1;
}
}

juce::File UserPresetManager::rootFolder() const
{
    if (root != juce::File()) return root;
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
               .getChildFile ("fiftyONE3").getChildFile ("POSHTEN").getChildFile ("Presets");
}

juce::File UserPresetManager::folder (int scope) const
{
    auto f = rootFolder().getChildFile (kFolderNames[juce::jlimit (0, 3, scope)]);
    f.createDirectory();
    migrateLegacy();
    return f;
}

// v0.1–v0.6 su snimali presete direktno u Presets/: premjesti ih u Presets/Full
void UserPresetManager::migrateLegacy() const
{
    if (migrated) return;
    migrated = true;
    auto full = rootFolder().getChildFile (kFolderNames[kScopeFull]);
    full.createDirectory();
    for (auto& f : rootFolder().findChildFiles (juce::File::findFiles, false, "*.poshten"))
    {
        auto dest = full.getChildFile (f.getFileName());
        if (! dest.existsAsFile()) f.moveFileTo (dest);
    }
}

juce::File UserPresetManager::fileFor (int scope, const juce::String& name) const
{
    return folder (scope).getChildFile (juce::File::createLegalFileName (cleanName (name)) + ".poshten");
}

bool UserPresetManager::readInfo (const juce::File& f, UserPreset& out)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr) return false;
    out.file = f;
    if (xml->hasTagName ("POSHTEN_PRESET"))
    {
        out.scope = scopeFromKey (xml->getStringAttribute ("scope"));
        if (out.scope < 0) return false;
        out.name = xml->getStringAttribute ("name", f.getFileNameWithoutExtension());
        out.category = xml->getStringAttribute ("category", "User");
        return true;
    }
    if (xml->hasTagName ("POSHTEN") && xml->getChildByName ("PARAM") != nullptr)   // stari format (stanje plugina)
    {
        out.scope = kScopeFull;
        out.name = xml->getStringAttribute ("presetName", f.getFileNameWithoutExtension());
        out.category = "User";
        return true;
    }
    return false;
}

juce::Array<UserPreset> UserPresetManager::list (int scope) const
{
    juce::Array<UserPreset> out;
    for (auto& f : folder (scope).findChildFiles (juce::File::findFiles, false, "*.poshten"))
    {
        UserPreset p;
        if (readInfo (f, p) && p.scope == scope) out.add (p);
    }
    std::sort (out.begin(), out.end(), [] (const UserPreset& a, const UserPreset& b) { return a.name.compareNatural (b.name) < 0; });
    return out;
}

juce::StringArray UserPresetManager::categories (int scope) const
{
    juce::StringArray c;
    for (auto& p : list (scope)) c.addIfNotAlreadyThere (p.category);
    c.sortNatural();
    return c;
}

std::unique_ptr<juce::XmlElement> UserPresetManager::makeXml (int scope, const juce::String& name, const juce::String& category) const
{
    auto xml = std::make_unique<juce::XmlElement> ("POSHTEN_PRESET");
    xml->setAttribute ("scope", scopeKey (scope));
    xml->setAttribute ("name", cleanName (name));
    xml->setAttribute ("category", category.trim().isEmpty() ? juce::String ("User") : category.trim().substring (0, 40));
    xml->setAttribute ("version", kFormatVersion);
    xml->setAttribute ("app", juce::String ("POSHTEN ") + JucePlugin_VersionString);
    if (scope == kScopeFull)
    {
        auto state = proc.apvts.copyState();
        state.removeChild (state.getChildWithName ("MIDILEARN"), nullptr);
        state.setProperty ("stateVersion", 2, nullptr);
        // APVTS ne upisuje vrijednost parametara koje niko nije mijenjao: preset mora sadržati sve
        for (auto c : state)
            if (c.hasType ("PARAM") && ! c.hasProperty ("value"))
                if (auto* rp = proc.apvts.getParameter (c.getProperty ("id").toString()))
                    c.setProperty ("value", rp->convertFrom0to1 (rp->getValue()), nullptr);
        state.setProperty ("osc1Preset", proc.oscPresetIndex[0].load(), nullptr);
        state.setProperty ("osc2Preset", proc.oscPresetIndex[1].load(), nullptr);
        for (int e = 0; e < 3; ++e) state.setProperty (juce::String ("enginePreset") + juce::String (e), proc.getEnginePresetName (e), nullptr);
        if (auto s = state.createXml()) xml->addChildElement (s.release());
    }
    else
    {
        const auto& r = presets::rules (scope - 1);
        for (auto& id : r.params)
            if (auto* p = proc.apvts.getParameter (id))
            {
                auto* e = xml->createNewChildElement ("P");
                e->setAttribute ("id", juce::String (id));
                e->setAttribute ("value", (double) p->convertFrom0to1 (p->getValue()));
            }
    }
    return xml;
}

juce::Result UserPresetManager::save (int scope, const juce::String& name, const juce::String& category, bool overwrite)
{
    const auto n = cleanName (name);
    if (n.isEmpty()) return juce::Result::fail ("Ime preseta je prazno.");
    const auto file = fileFor (scope, n);
    const bool exists = file.existsAsFile();
    if (exists && ! overwrite) return juce::Result::fail ("Preset \"" + n + "\" već postoji.");
    if (! exists && count (scope) >= kMaxPerScope)
        return juce::Result::fail (juce::String ("Dostignut je limit od ") + juce::String (kMaxPerScope) + " korisničkih preseta za " + scopeName (scope) + ".");
    auto xml = makeXml (scope, n, category);
    if (! xml->writeTo (file)) return juce::Result::fail ("Fajl nije moguće snimiti: " + file.getFullPathName());
    current[scope] = file;
    if (scope == kScopeFull) proc.setPresetName (n);
    else proc.setEnginePresetName (scope - 1, n, -1);
    return juce::Result::ok();
}

juce::Result UserPresetManager::rename (const juce::File& f, const juce::String& newName)
{
    UserPreset info;
    if (! readInfo (f, info)) return juce::Result::fail ("Preset nije čitljiv.");
    const auto n = cleanName (newName);
    if (n.isEmpty()) return juce::Result::fail ("Ime preseta je prazno.");
    const auto dest = fileFor (info.scope, n);
    if (dest.existsAsFile() && dest != f) return juce::Result::fail ("Preset \"" + n + "\" već postoji.");
    auto xml = juce::XmlDocument::parse (f);
    if (xml->hasTagName ("POSHTEN_PRESET")) xml->setAttribute ("name", n);
    else xml->setAttribute ("presetName", n);
    if (! xml->writeTo (dest)) return juce::Result::fail ("Fajl nije moguće snimiti.");
    if (dest != f) f.deleteFile();
    for (auto& c : current) if (c == f) c = dest;
    return juce::Result::ok();
}

juce::Result UserPresetManager::remove (const juce::File& f)
{
    if (! f.existsAsFile()) return juce::Result::fail ("Preset ne postoji.");
    if (! f.isAChildOf (rootFolder())) return juce::Result::fail ("Briše se samo preset iz POSHTEN foldera.");
    const bool ok = f.moveToTrash() || f.deleteFile();
    if (! ok) return juce::Result::fail ("Preset nije moguće obrisati.");
    for (auto& c : current) if (c == f) c = juce::File();
    return juce::Result::ok();
}

juce::Result UserPresetManager::importFile (const juce::File& src, UserPreset* imported)
{
    UserPreset info;
    if (! readInfo (src, info)) return juce::Result::fail ("Fajl nije POSHTEN preset: " + src.getFileName());
    if (count (info.scope) >= kMaxPerScope) return juce::Result::fail (juce::String ("Dostignut je limit od 300 preseta za ") + scopeName (info.scope) + ".");
    auto dest = fileFor (info.scope, info.name);
    for (int k = 2; dest.existsAsFile(); ++k) dest = fileFor (info.scope, info.name + " " + juce::String (k));
    if (! src.copyFileTo (dest)) return juce::Result::fail ("Kopiranje nije uspjelo.");
    if (dest.getFileNameWithoutExtension() != juce::File::createLegalFileName (info.name))   // novo ime upiši i u fajl
    {
        if (auto xml = juce::XmlDocument::parse (dest))
        {
            const auto n = dest.getFileNameWithoutExtension();
            if (xml->hasTagName ("POSHTEN_PRESET")) xml->setAttribute ("name", n); else xml->setAttribute ("presetName", n);
            xml->writeTo (dest);
            info.name = n;
        }
    }
    info.file = dest;
    if (imported) *imported = info;
    return juce::Result::ok();
}

juce::Result UserPresetManager::exportFile (const juce::File& preset, const juce::File& dest) const
{
    UserPreset info;
    if (! readInfo (preset, info)) return juce::Result::fail ("Preset nije čitljiv.");
    auto d = dest.hasFileExtension ("poshten") ? dest : dest.withFileExtension ("poshten");
    if (! preset.copyFileTo (d)) return juce::Result::fail ("Izvoz nije uspio: " + d.getFullPathName());
    return juce::Result::ok();
}

juce::Result UserPresetManager::applyXml (const juce::XmlElement& xml, int scope, const juce::String& name)
{
    if (scope == kScopeFull)
    {
        const juce::XmlElement* stateXml = xml.hasTagName ("POSHTEN_PRESET") ? xml.getFirstChildElement() : &xml;
        if (stateXml == nullptr) return juce::Result::fail ("Preset je prazan.");
        auto t = juce::ValueTree::fromXml (*stateXml);
        proc.applyFullState (t, name);
        return juce::Result::ok();
    }
    const int e = scope - 1;
    const auto& r = presets::rules (e);
    int n = 0;
    for (auto* p : xml.getChildWithTagNameIterator ("P"))
    {
        const auto id = p->getStringAttribute ("id");
        if (std::find (r.params.begin(), r.params.end(), id.toStdString()) == r.params.end()) continue;   // samo parametri ovog engine-a
        if (auto* rp = proc.apvts.getParameter (id))
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->convertTo0to1 ((float) p->getDoubleAttribute ("value")));
            rp->endChangeGesture();
            ++n;
        }
    }
    if (n == 0) return juce::Result::fail ("Preset ne sadrži parametre engine-a.");
    proc.setEnginePresetName (e, name, -1);
    return juce::Result::ok();
}

juce::Result UserPresetManager::load (const juce::File& f)
{
    UserPreset info;
    if (! readInfo (f, info)) return juce::Result::fail ("Preset nije čitljiv: " + f.getFileName());
    auto xml = juce::XmlDocument::parse (f);
    auto res = applyXml (*xml, info.scope, info.name);
    if (res.wasOk()) current[info.scope] = f;
    return res;
}
} // namespace poshten
