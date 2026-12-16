// POSHTEN — Physical Modeling Piano by fiftyONE3
// PluginEditor.h : GUI — zaglavlje + tri rack modula jedan ispod drugog (PHYSICAL, SPECTRAL, VOLTAGE),
// 1600 × 1000 na 100 %, zoom 50–150 %, SPECTRAL EDIT kao overlay panel. Svaki parametar ima kontrolu.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "PoshtenLookAndFeel.h"
#include "PresetBrowser.h"

namespace poshten::ui
{
// knob sa MIDI Learn menijem na desni klik
class LearnableSlider : public juce::Slider
{
public:
    LearnableSlider (PoshtenProcessor& p, juce::String id) : proc (p), paramID (std::move (id)) {}
    void mouseDown (const juce::MouseEvent& e) override;
    void updateLearnState (bool blinkOn);
    const juce::String& getParamID() const { return paramID; }
private:
    PoshtenProcessor& proc;
    juce::String paramID;
};

// prekidač (bool parametar) sa istim MIDI Learn menijem
class LearnableButton : public juce::TextButton
{
public:
    LearnableButton (PoshtenProcessor& p, juce::String id, const juce::String& text) : juce::TextButton (text), proc (p), paramID (std::move (id)) {}
    void mouseDown (const juce::MouseEvent& e) override;
    void updateLearnState (bool blinkOn);
    const juce::String& getParamID() const { return paramID; }
private:
    PoshtenProcessor& proc;
    juce::String paramID;
};

void showLearnMenu (PoshtenProcessor& proc, juce::Component& target, const juce::String& paramID);
} // namespace poshten::ui

class PoshtenEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int kBaseW = 1600, kBaseH = 1000;
    static constexpr int kHeaderH = 104, kModuleH = 298, kEar = 28;

    explicit PoshtenEditor (PoshtenProcessor&);
    ~PoshtenEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    // za testove: ID-jevi svih parametara koji imaju kontrolu na GUI-ju, i otvaranje EDIT panela
    juce::StringArray getBoundParameterIds() const;
    void setSpectralEditVisible (bool shouldShow);
    void showBrowser (int scope);
    poshten::ui::PresetBrowser& getBrowser() { return browser; }

private:
    struct Content : public juce::Component
    {
        explicit Content (PoshtenEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { owner.paintContent (g); }
        PoshtenEditor& owner;
    };
    struct EditPanel : public juce::Component
    {
        explicit EditPanel (PoshtenEditor& e) : owner (e) {}
        void paint (juce::Graphics& g) override { owner.paintEditPanel (g); }
        void mouseDown (const juce::MouseEvent&) override {}      // blokira klikove ka modulima ispod
        PoshtenEditor& owner;
    };

    struct Caption { juce::String text; juce::Rectangle<int> r; int theme; juce::Component* parent; };
    struct Section { juce::String label; juce::Rectangle<int> r; int theme; juce::Component* parent; };
    struct Module
    {
        juce::String name, subtitle;
        int theme = 0, numCols = 0;
        juce::Rectangle<int> bounds;
        std::vector<int> gapsBefore;      // broj razmaka prije svake kolone
        int gridX = 0, cellW = 60, gapW = 16;
        std::atomic<int>* voices = nullptr;
    };

    PoshtenProcessor& proc;
    poshten::ui::LookAndFeel lnf;
    Content content { *this };
    EditPanel editPanel { *this };
    juce::TooltipWindow tooltip { this, 600 };
    poshten::ui::PresetBrowser browser { proc };

    // prikaz preseta engine-a u lijevoj traci modula (klik otvara browser)
    struct PresetDisplay : public juce::Component, public juce::SettableTooltipClient
    {
        std::function<juce::String()> text;
        std::function<void()> onClick;
        int themeId = 0;
        void paint (juce::Graphics& g) override;
        void mouseUp (const juce::MouseEvent& e) override { if (onClick && contains (e.getPosition())) onClick(); }
    };
    PresetDisplay presetDisplay[3];
    juce::TextButton enginePrev[3], engineNext[3];
    juce::TextButton browseBtn { "BROWSE" };

    std::vector<std::unique_ptr<poshten::ui::LearnableSlider>> sliders;
    std::vector<std::unique_ptr<poshten::ui::LearnableButton>> buttons;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> sliderAtts;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtts;
    std::vector<Caption> captions;
    std::vector<Section> sections;
    Module modules[3];
    juce::Slider oscPreset[2];

    juce::ComboBox presetBox, zoomBox;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, saveBtn { "SAVE" }, randomBtn { "RANDOM" };
    juce::TextButton charBtn[3];
    juce::TextButton editBtn { "EDIT" }, editCloseBtn { "CLOSE" };
    juce::TextButton sustainBtn { "SUSTAIN" }, sostBtn { "SOSTENUTO" }, softBtn { "SOFT" };
    juce::Slider pitchWheel, modWheel;
    juce::Image logo;
    std::array<juce::Image, poshten::ui::kNumThemes> textures;   // keš teksture panela po temi
    juce::Array<juce::File> userPresets;
    int blink = 0;
    float meter = 0;
    bool wheelDragging = false;

    // ---- gradnja
    juce::Rectangle<int> cell (int m, int col, int row, int colSpan = 1, int rowSpan = 1) const;
    void setupModule (int m, const char* name, const char* subtitle, int theme, int numCols, std::vector<int> gapCols, std::atomic<int>* voices);
    void section (int m, const char* label, int col, int row, int cols, int rows);
    poshten::ui::LearnableSlider& knob (juce::Component& parent, int theme, const juce::String& id, const char* caption, const char* tip, juce::Rectangle<int> r, bool big = false);
    poshten::ui::LearnableButton& toggle (juce::Component& parent, int theme, const juce::String& id, const char* text, const char* tip, juce::Rectangle<int> r);
    void knobAt (int m, const juce::String& id, const char* caption, const char* tip, int col, int row) { knob (content, modules[m].theme, id, caption, tip, cell (m, col, row)); }
    void engineStrip (int m, const char* prefix);
    void engineCommon (int m, const char* prefix, int col);
    void buildHeader();
    void buildPhysical();
    void buildSpectral();
    void buildVoltage();
    void buildEditPanel();

    // ---- crtanje
    void paintContent (juce::Graphics& g);
    void paintEditPanel (juce::Graphics& g);
    void paintRackPanel (juce::Graphics& g, juce::Rectangle<float> r, int theme, bool ears);
    void paintCaptions (juce::Graphics& g, juce::Component* parent);
    void drawLogo (juce::Graphics& g, juce::Rectangle<float> r);

    void refreshPresetList();
    void timerCallback() override;
    void sendMidi (const juce::MidiMessage& m);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PoshtenEditor)
};
