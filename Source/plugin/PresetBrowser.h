// POSHTEN — Physical Modeling Piano by fiftyONE3
// PresetBrowser.h : preset browser (overlay unutar prozora plugina)
//   opsezi FULL / PHYSICAL / SPECTRAL / VOLTAGE · kategorije · lista (fabrički + korisnički) sa pretragom
//   LOAD · SAVE · SAVE AS · RENAME · DELETE · IMPORT · EXPORT · RANDOM
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace poshten::ui
{
class PresetBrowser : public juce::Component
{
public:
    explicit PresetBrowser (PoshtenProcessor& p);
    ~PresetBrowser() override;

    void showScope (int scope);          // otvori browser na opsegu
    int getScope() const { return scope; }
    void refresh();                      // ponovo pročitaj listu (posle snimanja, brisanja…)
    std::function<void()> onClose, onPresetLoaded;
    void doSave (bool asNew);            // SAVE / SAVE AS za trenutni opseg

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override {}   // ne propušta klikove modulima ispod

    struct Entry
    {
        juce::String name, category;
        bool user = false;
        int factoryIndex = -1;
        juce::File file;
    };
    const juce::Array<Entry>& visibleEntries() const { return shown; }

private:
    struct CategoryModel : public juce::ListBoxModel
    {
        explicit CategoryModel (PresetBrowser& b) : owner (b) {}
        int getNumRows() override { return owner.categories.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override;
        void selectedRowsChanged (int row) override;
        PresetBrowser& owner;
    };
    struct PresetModel : public juce::ListBoxModel
    {
        explicit PresetModel (PresetBrowser& b) : owner (b) {}
        int getNumRows() override { return owner.shown.size(); }
        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override;
        void listBoxItemClicked (int row, const juce::MouseEvent&) override;
        void returnKeyPressed (int row) override { owner.loadRow (row); }
        PresetBrowser& owner;
    };

    PoshtenProcessor& proc;
    int scope = kScopeFull;
    juce::Array<Entry> all, shown;
    juce::StringArray categories;      // "ALL", fabričke, "USER", korisničke
    int selectedCategory = 0;
    juce::String status;

    CategoryModel catModel { *this };
    PresetModel presetModel { *this };
    juce::ListBox catList { "categories", &catModel }, presetList { "presets", &presetModel };
    juce::TextButton scopeBtn[kNumScopes];
    juce::TextEditor search;
    juce::TextButton loadBtn { "LOAD" }, saveBtn { "SAVE" }, saveAsBtn { "SAVE AS" }, renameBtn { "RENAME" }, deleteBtn { "DELETE" },
                     importBtn { "IMPORT" }, exportBtn { "EXPORT" }, randomBtn { "RANDOM" }, closeBtn { "CLOSE" };
    std::unique_ptr<juce::FileChooser> chooser;

    void rebuildEntries();
    void applyFilter();
    void loadRow (int row);
    const Entry* selectedEntry() const;
    void askName (const juce::String& title, const juce::String& name, const juce::String& category, bool withCategory,
                  std::function<void (juce::String, juce::String)> done);
    void setStatus (const juce::String& s, bool error = false);
    bool statusIsError = false;
    int userCount = 0;
    juce::String userFolder;
    juce::String currentName() const;
};
} // namespace poshten::ui
