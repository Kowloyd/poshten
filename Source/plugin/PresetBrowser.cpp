// POSHTEN — Physical Modeling Piano by fiftyONE3
// PresetBrowser.cpp
#include "PresetBrowser.h"
#include "PoshtenLookAndFeel.h"
#include "../presets/EnginePresets.h"

using namespace poshten;
using namespace poshten::ui;

namespace
{
inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
const juce::String kAll = "ALL", kUser = "USER";
constexpr int kTop = 84;
}

PresetBrowser::PresetBrowser (PoshtenProcessor& p) : proc (p)
{
    for (int s = 0; s < kNumScopes; ++s)
    {
        scopeBtn[s].setButtonText (scopeName (s));
        scopeBtn[s].setClickingTogglesState (false);
        scopeBtn[s].getProperties().set ("led", true);
        scopeBtn[s].onClick = [this, s] { showScope (s); };
        addAndMakeVisible (scopeBtn[s]);
    }
    for (auto* l : { &catList, &presetList })
    {
        l->setRowHeight (26);
        l->setColour (juce::ListBox::backgroundColourId, col::deep);
        l->setColour (juce::ListBox::outlineColourId, juce::Colours::black);
        l->setOutlineThickness (1);
        addAndMakeVisible (*l);
    }
    search.setTextToShowWhenEmpty (u8 ("Pretraga…"), col::beigeDim);
    search.setFont (font (15.0f));
    search.onTextChange = [this] { applyFilter(); };
    addAndMakeVisible (search);

    loadBtn.setTooltip (u8 ("Učitaj izabrani preset (klik na preset ga takođe učitava)"));
    saveBtn.setTooltip (u8 ("Snimi preko trenutnog korisničkog preseta (ili kao novi ako ga nema)"));
    saveAsBtn.setTooltip (u8 ("Snimi kao novi korisnički preset (ime + kategorija)"));
    renameBtn.setTooltip (u8 ("Preimenuj izabrani korisnički preset"));
    deleteBtn.setTooltip (u8 ("Obriši izabrani korisnički preset (ide u kantu za otpatke)"));
    importBtn.setTooltip (u8 ("Uvezi .poshten fajl"));
    exportBtn.setTooltip (u8 ("Izvezi izabrani korisnički preset u .poshten fajl"));
    randomBtn.setTooltip (u8 ("Inteligentni RANDOM: nov zvuk iz pravila kategorije (FULL = svi uključeni engine-i)"));
    loadBtn.onClick = [this] { loadRow (presetList.getSelectedRow()); };
    saveBtn.onClick = [this] { doSave (false); };
    saveAsBtn.onClick = [this] { doSave (true); };
    renameBtn.onClick = [this]
    {
        const auto* e = selectedEntry();
        if (! e || ! e->user) { setStatus (u8 ("Izaberite korisnički preset."), true); return; }
        const auto file = e->file;
        askName ("RENAME", e->name, {}, false, [this, file] (juce::String n, juce::String)
        {
            auto r = proc.userPresets.rename (file, n);
            setStatus (r.wasOk() ? u8 ("Preimenovano u \"") + n + "\"." : r.getErrorMessage(), r.failed());
            refresh();
        });
    };
    deleteBtn.onClick = [this]
    {
        const auto* e = selectedEntry();
        if (! e || ! e->user) { setStatus (u8 ("Izaberite korisnički preset."), true); return; }
        const auto file = e->file; const auto name = e->name;
        juce::Component::SafePointer<PresetBrowser> safe (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "DELETE", u8 ("Obrisati preset \"") + name + "\"?", "DELETE", "CANCEL", nullptr,
            juce::ModalCallbackFunction::create ([safe, file, name] (int r)
            {
                if (r != 1 || safe == nullptr) return;
                auto res = safe->proc.userPresets.remove (file);
                safe->setStatus (res.wasOk() ? u8 ("Obrisano: ") + name : res.getErrorMessage(), res.failed());
                safe->refresh();
            }));
    };
    importBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("IMPORT", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.poshten");
        juce::Component::SafePointer<PresetBrowser> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
            [safe] (const juce::FileChooser& fc)
            {
                if (safe == nullptr) return;
                int ok = 0; juce::String err; int lastScope = -1;
                for (auto& f : fc.getResults())
                {
                    UserPreset info;
                    auto r = safe->proc.userPresets.importFile (f, &info);
                    if (r.wasOk()) { ++ok; lastScope = info.scope; } else err = r.getErrorMessage();
                }
                if (lastScope >= 0 && lastScope != safe->scope) safe->showScope (lastScope); else safe->refresh();
                safe->setStatus (err.isEmpty() ? u8 ("Uvezeno preseta: ") + juce::String (ok) : err, err.isNotEmpty());
            });
    };
    exportBtn.onClick = [this]
    {
        const auto* e = selectedEntry();
        if (! e || ! e->user) { setStatus (u8 ("Izaberite korisnički preset za izvoz."), true); return; }
        const auto file = e->file;
        chooser = std::make_unique<juce::FileChooser> ("EXPORT", juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile (file.getFileName()), "*.poshten");
        juce::Component::SafePointer<PresetBrowser> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe, file] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResult() == juce::File()) return;
                auto r = safe->proc.userPresets.exportFile (file, fc.getResult());
                safe->setStatus (r.wasOk() ? u8 ("Izvezeno: ") + fc.getResult().getFileName() : r.getErrorMessage(), r.failed());
            });
    };
    randomBtn.onClick = [this]
    {
        if (scope == kScopeFull) proc.randomizeGlobal();
        else proc.randomizeEngine (scope - 1, (juce::uint64) juce::Random::getSystemRandom().nextInt64());
        setStatus (u8 ("RANDOM: ") + currentName());
        if (onPresetLoaded) onPresetLoaded();
        repaint();
    };
    closeBtn.onClick = [this] { setVisible (false); if (onClose) onClose(); };
    for (auto* b : { &loadBtn, &saveBtn, &saveAsBtn, &renameBtn, &deleteBtn, &importBtn, &exportBtn, &randomBtn, &closeBtn })
        addAndMakeVisible (*b);
    showScope (kScopeFull);
}

PresetBrowser::~PresetBrowser() { catList.setModel (nullptr); presetList.setModel (nullptr); }

juce::String PresetBrowser::currentName() const
{
    return scope == kScopeFull ? proc.getPresetName() : proc.getEnginePresetName (scope - 1);
}

void PresetBrowser::showScope (int s)
{
    scope = juce::jlimit (0, kNumScopes - 1, s);
    for (int k = 0; k < kNumScopes; ++k) scopeBtn[k].setToggleState (k == scope, juce::dontSendNotification);
    selectedCategory = 0;
    search.clear();
    refresh();
}

void PresetBrowser::refresh()
{
    rebuildEntries();
    catList.updateContent();
    catList.selectRow (juce::jlimit (0, categories.size() - 1, selectedCategory), true, true);
    applyFilter();
    repaint();
}

void PresetBrowser::rebuildEntries()
{
    all.clear();
    categories.clear();
    categories.add (kAll);
    if (scope == kScopeFull)
    {
        for (int i = 0; i < kNumFactoryPresets; ++i)
            all.add ({ factoryPresets()[i].name, findLayerPreset (i) ? "Hybrid" : "Piano", false, i, {} });
        categories.addArray ({ "Piano", "Hybrid" });
    }
    else
    {
        const int e = scope - 1;
        for (int i = 0; i < presets::numPresets (e); ++i)
        {
            const auto* p = presets::preset (e, i);
            all.add ({ juce::String::fromUTF8 (p->name), juce::String::fromUTF8 (p->category), false, i, {} });
        }
        for (auto& c : presets::rules (e).categories) categories.add (juce::String::fromUTF8 (c.name.c_str()));
    }
    const auto user = proc.userPresets.list (scope);
    userCount = user.size();
    userFolder = proc.userPresets.folder (scope).getFullPathName();
    if (! user.isEmpty())
    {
        categories.add (kUser);
        for (auto& u : user)
        {
            all.add ({ u.name, u.category, true, -1, u.file });
            if (! categories.contains (u.category)) categories.add (u.category);
        }
    }
}

void PresetBrowser::applyFilter()
{
    shown.clear();
    const auto cat = categories[selectedCategory];
    const auto q = search.getText().trim();
    for (auto& e : all)
    {
        if (cat == kUser && ! e.user) continue;
        if (cat != kAll && cat != kUser && e.category != cat) continue;
        if (q.isNotEmpty() && ! e.name.containsIgnoreCase (q) && ! e.category.containsIgnoreCase (q)) continue;
        shown.add (e);
    }
    presetList.updateContent();
    // označi trenutni preset ako je u listi
    const auto cur = currentName();
    presetList.deselectAllRows();
    for (int i = 0; i < shown.size(); ++i)
        if (shown[i].name == cur) { presetList.selectRow (i, true, true); break; }
    presetList.repaint();
}

const PresetBrowser::Entry* PresetBrowser::selectedEntry() const
{
    const int r = presetList.getSelectedRow();
    return (r >= 0 && r < shown.size()) ? &shown.getReference (r) : nullptr;
}

void PresetBrowser::loadRow (int row)
{
    if (row < 0 || row >= shown.size()) return;
    const auto e = shown[row];
    if (e.user)
    {
        auto r = proc.userPresets.load (e.file);
        setStatus (r.wasOk() ? u8 ("Učitano: ") + e.name : r.getErrorMessage(), r.failed());
    }
    else if (scope == kScopeFull) { proc.setCurrentProgram (e.factoryIndex); setStatus (u8 ("Učitano: ") + e.name); }
    else { proc.loadEnginePreset (scope - 1, e.factoryIndex); setStatus (u8 ("Učitano: ") + e.name); }
    if (onPresetLoaded) onPresetLoaded();
    repaint();
}

void PresetBrowser::setStatus (const juce::String& s, bool error)
{
    status = s; statusIsError = error;
    repaint();
}

void PresetBrowser::askName (const juce::String& title, const juce::String& name, const juce::String& category, bool withCategory,
                             std::function<void (juce::String, juce::String)> done)
{
    auto* w = new juce::AlertWindow (title, withCategory ? u8 ("Ime i kategorija preseta:") : u8 ("Novo ime preseta:"), juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", name, "Ime");
    if (withCategory) w->addTextEditor ("category", category.isEmpty() ? juce::String ("User") : category, "Kategorija");
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PresetBrowser> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, withCategory, done] (int r)
    {
        if (r != 1 || safe == nullptr) return;
        done (w->getTextEditorContents ("name").trim(), withCategory ? w->getTextEditorContents ("category").trim() : juce::String());
    }), true);
}

void PresetBrowser::doSave (bool asNew)
{
    UserPreset cur;
    const bool haveCurrent = proc.userPresets.current[scope].existsAsFile() && UserPresetManager::readInfo (proc.userPresets.current[scope], cur);
    if (! asNew && haveCurrent && cur.name == currentName())
    {
        auto r = proc.userPresets.save (scope, cur.name, cur.category, true);
        setStatus (r.wasOk() ? u8 ("Snimljeno: ") + cur.name : r.getErrorMessage(), r.failed());
        refresh();
        return;
    }
    const auto defCat = categories[selectedCategory] == kAll || categories[selectedCategory] == kUser ? juce::String ("User") : categories[selectedCategory];
    askName (asNew ? "SAVE AS" : "SAVE", currentName(), defCat, true, [this] (juce::String n, juce::String c)
    {
        auto r = proc.userPresets.save (scope, n, c, false);
        setStatus (r.wasOk() ? u8 ("Snimljeno: ") + n + "  (" + c + ")" : r.getErrorMessage(), r.failed());
        refresh();
    });
}

//==============================================================================
void PresetBrowser::CategoryModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= owner.categories.size()) return;
    if (selected) { g.setColour (col::edge); g.fillRect (0, 0, w, h); }
    const auto& c = owner.categories[row];
    int n = 0;
    for (auto& e : owner.all)
        if (c == kAll || (c == kUser ? e.user : e.category == c)) ++n;
    const bool special = c == kAll || c == kUser;
    g.setColour (special ? col::amber : (selected ? col::beige : col::cashmere));
    g.setFont (font (14.0f, special || selected));
    g.drawText (c, 12, 0, w - 60, h, juce::Justification::centredLeft);
    g.setColour (col::beigeDim);
    g.setFont (font (12.0f));
    g.drawText (juce::String (n), w - 52, 0, 40, h, juce::Justification::centredRight);
}

void PresetBrowser::CategoryModel::selectedRowsChanged (int row)
{
    if (row < 0) return;
    owner.selectedCategory = row;
    owner.applyFilter();
}

void PresetBrowser::PresetModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= owner.shown.size()) return;
    const auto& e = owner.shown.getReference (row);
    if (selected) { g.setColour (col::edge); g.fillRect (0, 0, w, h); }
    else if (row % 2) { g.setColour (juce::Colours::white.withAlpha (0.02f)); g.fillRect (0, 0, w, h); }
    g.setColour (col::beigeDim); g.setFont (font (11.0f));
    g.drawText (juce::String (row + 1).paddedLeft ('0', 3), 8, 0, 34, h, juce::Justification::centredLeft);
    g.setColour (selected ? col::beige : col::cashmere); g.setFont (font (15.0f, selected));
    g.drawText (e.name, 48, 0, w - 330, h, juce::Justification::centredLeft);
    g.setColour (col::beigeDim); g.setFont (font (12.5f));
    g.drawText (e.category, w - 270, 0, 190, h, juce::Justification::centredLeft);
    g.setColour (e.user ? col::amber : col::beigeDim.withAlpha (0.7f)); g.setFont (font (10.5f, true));
    g.drawText (e.user ? "USER" : "FACTORY", w - 76, 0, 66, h, juce::Justification::centredRight);
}

void PresetBrowser::PresetModel::listBoxItemClicked (int row, const juce::MouseEvent&) { owner.loadRow (row); }

//==============================================================================
void PresetBrowser::resized()
{
    const int w = getWidth(), h = getHeight();
    for (int s = 0; s < kNumScopes; ++s) scopeBtn[s].setBounds (400 + s * 118, 28, 110, 30);
    closeBtn.setBounds (w - 140, 28, 104, 30);
    catList.setBounds (36, kTop + 34, 300, h - kTop - 70);
    search.setBounds (356, kTop, 760, 28);
    presetList.setBounds (356, kTop + 34, 760, h - kTop - 70);
    const int bx = 1140, bw = w - bx - 36, half = (bw - 10) / 2;
    juce::TextButton* pairs[4][2] { { &loadBtn, &saveBtn }, { &saveAsBtn, &renameBtn }, { &deleteBtn, &importBtn }, { &exportBtn, &randomBtn } };
    for (int i = 0; i < 4; ++i)
    {
        pairs[i][0]->setBounds (bx, kTop + 150 + i * 44, half, 34);
        pairs[i][1]->setBounds (bx + half + 10, kTop + 150 + i * 44, half, 34);
    }
}

void PresetBrowser::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto& t = theme (kThemeHeader);
    auto r = getLocalBounds().toFloat();
    ColourGradient fg (t.faceTop, 0, 0, t.faceBottom, 0, r.getBottom(), false);
    g.setGradientFill (fg); g.fillRect (r);
    g.setColour (Colours::black.withAlpha (0.6f)); g.drawRect (r, 1.0f);
    drawSpaced (g, "PRESET  BROWSER", { 36.0f, 14.0f, 360.0f, 52.0f }, 40.0f, false, 0.03f, Justification::centredLeft, col::beige, true, true);
    g.setColour (t.line.withAlpha (0.8f)); g.fillRect (36.0f, 70.0f, r.getWidth() - 72.0f, 1.0f);
    drawSpaced (g, "KATEGORIJE", { 36.0f, (float) kTop, 300.0f, 28.0f }, 10.0f, true, 0.2f, Justification::centredLeft, col::beigeDim, false);

    // info panel
    Rectangle<float> info (1140.0f, (float) kTop, r.getWidth() - 1176.0f, 136.0f);
    g.setColour (col::deep); g.fillRoundedRectangle (info, 4.0f);
    g.setColour (Colours::black); g.drawRoundedRectangle (info, 4.0f, 1.0f);
    auto ir = info.reduced (14.0f, 10.0f);
    drawSpaced (g, String (scopeName (scope)) + u8 ("  ·  TRENUTNO"), ir.removeFromTop (16.0f), 9.5f, true, 0.18f, Justification::centredLeft, col::beigeDim, false);
    drawSpaced (g, currentName(), ir.removeFromTop (34.0f), 22.0f, false, 0.02f, Justification::centredLeft, Colour (0xffe9b45a), false, true);
    const int nFactory = scope == kScopeFull ? kNumFactoryPresets : presets::numPresets (scope - 1);
    const int nUser = userCount;
    drawSpaced (g, String (nFactory) + u8 (" fabričkih  ·  ") + String (nUser) + " / " + String (UserPresetManager::kMaxPerScope) + u8 (" korisničkih"),
                ir.removeFromTop (18.0f), 11.0f, false, 0.03f, Justification::centredLeft, col::cashmere, false);
    if (status.isNotEmpty())
        drawSpaced (g, status, ir.removeFromTop (40.0f), 11.5f, true, 0.0f, Justification::topLeft, statusIsError ? Colour (0xffe07a5f) : col::beige, false);
    drawSpaced (g, u8 ("Klik na preset ga učitava.  Korisnički preseti:  ") + userFolder,
                { 356.0f, r.getHeight() - 30.0f, r.getWidth() - 392.0f, 20.0f }, 10.0f, false, 0.0f, Justification::centredLeft, col::beigeDim, false);
}
