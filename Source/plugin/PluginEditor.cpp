// POSHTEN — Physical Modeling Piano by fiftyONE3
// PluginEditor.cpp
#include "PluginEditor.h"
#include "BinaryData.h"

using namespace poshten;
using namespace poshten::ui;

namespace
{
constexpr int kRowH = 92;          // visina reda kontrola u modulu
constexpr int kLabelZone = 12;     // traka za naziv sekcije na vrhu svakog reda
constexpr int kCaptionH = 11;
inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }
}

//==============================================================================
void poshten::ui::showLearnMenu (PoshtenProcessor& proc, juce::Component& target, const juce::String& paramID)
{
    juce::PopupMenu m;
    const int cc = proc.midiLearn.ccFor (paramID);
    m.addSectionHeader (cc >= 0 ? "MIDI: CC " + juce::String (cc) : u8 ("MIDI: nije mapirano"));
    m.addItem (1, proc.midiLearn.isLearning (paramID) ? "Prekini MIDI Learn" : "MIDI Learn");
    m.addItem (2, "Ukloni MIDI mapiranje", cc >= 0);
    m.addSeparator();
    m.addItem (3, "Vrati podrazumijevanu vrijednost");
    juce::Component::SafePointer<juce::Component> safe (&target);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, &proc, paramID] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) { if (proc.midiLearn.isLearning (paramID)) proc.midiLearn.cancelLearning(); else proc.midiLearn.startLearning (paramID); }
        if (r == 2) proc.midiLearn.clear (paramID);
        if (r == 3) if (auto* p = proc.apvts.getParameter (paramID))
        {
            p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture();
        }
    });
}

static void updateLearn (PoshtenProcessor& proc, juce::Component& c, juce::SettableTooltipClient& tc, const juce::String& id, bool blinkOn)
{
    const bool show = proc.midiLearn.isLearning (id) && blinkOn;
    if ((bool) c.getProperties().getWithDefault ("learning", false) != show)
    {
        c.getProperties().set ("learning", show);
        c.repaint();
    }
    const int cc = proc.midiLearn.ccFor (id);
    const juce::String tip = c.getProperties().getWithDefault ("tip", "").toString()
                           + (cc >= 0 ? "\nMIDI CC " + juce::String (cc) : "\nDesni klik: MIDI Learn");
    if (tc.getTooltip() != tip) tc.setTooltip (tip);
}

void LearnableSlider::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) { juce::Slider::mouseDown (e); return; }
    showLearnMenu (proc, *this, paramID);
}
void LearnableSlider::updateLearnState (bool blinkOn) { updateLearn (proc, *this, *this, paramID, blinkOn); }

void LearnableButton::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) { juce::TextButton::mouseDown (e); return; }
    showLearnMenu (proc, *this, paramID);
}
void LearnableButton::updateLearnState (bool blinkOn) { updateLearn (proc, *this, *this, paramID, blinkOn); }

//==============================================================================
static void styleKnob (juce::Slider& s, int themeId, int textW)
{
    s.getProperties().set ("theme", themeId);
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, textW, 15);
    s.setPopupMenuEnabled (false);
    s.setMouseDragSensitivity (220);
    s.sendLookAndFeelChange();   // tema važi i za polje vrijednosti
}

juce::Rectangle<int> PoshtenEditor::cell (int m, int col, int row, int colSpan, int rowSpan) const
{
    const auto& md = modules[m];
    const int last = juce::jlimit (0, md.numCols - 1, col + colSpan - 1);
    const int x = md.gridX + col * md.cellW + md.gapsBefore[(size_t) col] * md.gapW;
    const int x2 = md.gridX + (last + 1) * md.cellW + md.gapsBefore[(size_t) last] * md.gapW;
    return { x, md.bounds.getY() + 14 + row * kRowH, x2 - x, rowSpan * kRowH };
}

void PoshtenEditor::setupModule (int m, const char* name, const char* subtitle, int themeId, int numCols, std::vector<int> gapCols, std::atomic<int>* voices)
{
    auto& md = modules[m];
    md.name = u8 (name); md.subtitle = u8 (subtitle); md.theme = themeId; md.numCols = numCols; md.voices = voices;
    md.bounds = { 0, kHeaderH + m * kModuleH, kBaseW, kModuleH };
    md.gapsBefore.assign ((size_t) numCols + 1, 0);
    for (int c = 0; c <= numCols; ++c)
        for (int g : gapCols) if (c >= g) md.gapsBefore[(size_t) c]++;
    const int nGaps = (int) gapCols.size();
    const int left = kEar + 8 + 146, right = kBaseW - kEar - 12, avail = right - left;
    md.cellW = juce::jmin (90, (avail - nGaps * 12) / numCols);
    md.gapW = nGaps > 0 ? juce::jmin (64, (avail - numCols * md.cellW) / nGaps) : 0;
    const int total = numCols * md.cellW + nGaps * md.gapW;
    md.gridX = left + (avail - total) / 2;
}

void PoshtenEditor::section (int m, const char* label, int col, int row, int cols, int rows)
{
    sections.push_back ({ u8 (label), cell (m, col, row, cols, rows), modules[m].theme, &content });
}

LearnableSlider& PoshtenEditor::knob (juce::Component& parent, int themeId, const juce::String& id, const char* caption, const char* tip,
                                      juce::Rectangle<int> r, bool big)
{
    auto s = std::make_unique<LearnableSlider> (proc, id);
    styleKnob (*s, themeId, juce::jmin (r.getWidth() - 4, big ? 76 : 58));
    if (big) s->getProperties().set ("big", true);
    s->getProperties().set ("tip", u8 (tip));
    sliderAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, *s));
    if (auto* p = proc.apvts.getParameter (id))
        s->setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    s->setBounds (r.withTrimmedTop (kLabelZone + kCaptionH).reduced (1, 0).withTrimmedBottom (3));
    captions.push_back ({ u8 (caption), r.withTrimmedTop (kLabelZone).withHeight (kCaptionH + 1), themeId, &parent });
    parent.addAndMakeVisible (*s);
    s->sendLookAndFeelChange();          // polje vrijednosti dobija temu modula (L&F roditelja)
    sliders.push_back (std::move (s));
    return *sliders.back();
}

LearnableButton& PoshtenEditor::toggle (juce::Component& parent, int themeId, const juce::String& id, const char* text, const char* tip, juce::Rectangle<int> r)
{
    auto b = std::make_unique<LearnableButton> (proc, id, u8 (text));
    b->getProperties().set ("theme", themeId);
    b->getProperties().set ("tip", u8 (tip));
    b->setClickingTogglesState (true);
    buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, id, *b));
    b->setBounds (r);
    parent.addAndMakeVisible (*b);
    buttons.push_back (std::move (b));
    return *buttons.back();
}

//==============================================================================
// lijeva traka modula: ime, ON/OFF, LEVEL (veliki knob)
void PoshtenEditor::engineStrip (int m, const char* prefix)
{
    const auto& md = modules[m];
    const int x = kEar + 10, y = md.bounds.getY();
    toggle (content, md.theme, ids::eng (prefix, "on"), "ON", "Uključuje / isključuje engine (bez klikova)", { x + 4, y + 74, 62, 22 });
    knob (content, md.theme, ids::eng (prefix, "level"), "LEVEL", "Jačina engine-a u globalnom mikseru",
          { x + 26, y + 98, 90, 132 }, true);
    // preset engine-a: < ime >
    auto& d = presetDisplay[m];
    d.themeId = md.theme;
    d.text = [this, m] { return proc.getEnginePresetName (m); };
    d.onClick = [this, m] { showBrowser (m + 1); };
    d.setTooltip (juce::String::fromUTF8 ("Preset engine-a — klik otvara PRESET BROWSER"));
    d.setBounds (x + 25, y + 240, 98, 40);
    content.addAndMakeVisible (d);
    for (int k = 0; k < 2; ++k)
    {
        auto& b = k == 0 ? enginePrev[m] : engineNext[m];
        b.setButtonText (k == 0 ? "<" : ">");
        b.getProperties().set ("theme", md.theme);
        b.setTooltip (k == 0 ? juce::String::fromUTF8 ("Prethodni fabrički preset engine-a") : juce::String::fromUTF8 ("Sljedeći fabrički preset engine-a"));
        b.onClick = [this, m, k] { proc.stepEnginePreset (m, k == 0 ? -1 : 1); content.repaint (presetDisplay[m].getBounds()); };
        b.setBounds (k == 0 ? x + 1 : x + 125, y + 248, 22, 24);
        content.addAndMakeVisible (b);
    }
}

void PoshtenEditor::PresetDisplay::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto& t = theme (themeId);
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff141516)); g.fillRoundedRectangle (r, 3.0f);
    g.setColour (Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
    g.setColour (Colour (0xffb9a88a));
    g.setFont (font (7.5f, true).withExtraKerningFactor (0.15f));
    g.drawText ("PRESET", r.withHeight (14.0f).translated (0, 2.0f), Justification::centred);
    g.setColour (isMouseOver() ? Colour (0xfff2c46e) : Colour (0xffe9b45a));
    g.setFont (font (11.0f, true));
    g.drawFittedText (text ? text() : String(), r.withTrimmedTop (14.0f).reduced (4.0f, 1.0f).toNearestInt(), Justification::centred, 2, 0.8f);
    (void) t;
}

// zajedničke sekcije desno: ENVELOPE (2 kol.), ARP (2 kol.), ROUTING (2 kol.)
void PoshtenEditor::engineCommon (int m, const char* p, int c)
{
    const int th = modules[m].theme;
    section (m, "ENVELOPE", c, 0, 2, 2);
    knobAt (m, ids::eng (p, "A"), "ATTACK",  "ADSR engine-a: attack", c, 0);
    knobAt (m, ids::eng (p, "D"), "DECAY",   "ADSR engine-a: decay", c + 1, 0);
    knobAt (m, ids::eng (p, "S"), "SUSTAIN", "ADSR engine-a: sustain", c, 1);
    knobAt (m, ids::eng (p, "R"), "RELEASE", "ADSR engine-a: release", c + 1, 1);

    section (m, "ARPEGGIATOR", c + 2, 0, 2, 3);
    knobAt (m, ids::eng (p, "arpMode"),  "MODE",  "Up / Down / Up-Down / Random", c + 2, 0);
    knobAt (m, ids::eng (p, "arpRange"), "RANGE", "Opseg: 1–4 oktave", c + 3, 0);
    knobAt (m, ids::eng (p, "arpDiv"),   "DIV",   "Podjela takta (kad je SYNC uključen)", c + 2, 1);
    knobAt (m, ids::eng (p, "arpHz"),    "RATE",  "Brzina u Hz (kad je SYNC isključen)", c + 3, 1);
    knobAt (m, ids::eng (p, "arpGate"),  "GATE",  "Dužina note u odnosu na korak", c + 2, 2);
    auto r = cell (m, c + 3, 2).withTrimmedTop (kLabelZone).reduced (3, 0);
    const int bh = 22, gap = (r.getHeight() - 3 * bh) / 3;
    toggle (content, th, ids::eng (p, "arpOn"),   "ARP",  "Arpeggiator ovog engine-a ON/OFF", { r.getX(), r.getY() + 2, r.getWidth(), bh });
    toggle (content, th, ids::eng (p, "arpSync"), "SYNC", "Takt prati tempo i poziciju DAW-a", { r.getX(), r.getY() + 2 + bh + gap, r.getWidth(), bh });
    toggle (content, th, ids::eng (p, "arpHold"), "HOLD", "Drži akord i posle otpuštanja tipki", { r.getX(), r.getY() + 2 + 2 * (bh + gap), r.getWidth(), bh });

    section (m, "ROUTING", c + 4, 0, 2, 3);
    knobAt (m, ids::eng (p, "ch"),     "MIDI CH",  "MIDI kanal (Omni = svi)", c + 4, 0);
    knobAt (m, ids::eng (p, "voices"), "VOICES",   "Maksimalna polifonija", c + 5, 0);
    knobAt (m, ids::eng (p, "keyLo"),  "KEY LOW",  "Najniža tipka (split)", c + 4, 1);
    knobAt (m, ids::eng (p, "keyHi"),  "KEY HIGH", "Najviša tipka (split)", c + 5, 1);
    knobAt (m, ids::eng (p, "trans"),  "TRANSP.",  "Transpozicija engine-a", c + 4, 2);
}

//==============================================================================
PoshtenEditor::PoshtenEditor (PoshtenProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.setBounds (0, 0, kBaseW, kBaseH);

    setupModule (0, "PHYSICAL", "ENGINE 1  ·  PHYSICAL MODELING PIANO", kThemePhysical, 12, { 6, 8, 10 }, &proc.uiVoicesPhy);
    setupModule (1, "SPECTRAL", "ENGINE 2  ·  SPECTRAL ELECTRIC PIANO", kThemeSpectral, 12, { 6, 8, 10 }, &proc.uiVoicesSpc);
    setupModule (2, "VOLTAGE",  "ENGINE 3  ·  VINTAGE ANALOG OSCILLATORS", kThemeVoltage, 24, { 5, 9, 14, 18, 20, 22 }, &proc.uiVoicesVlt);

    buildHeader();
    buildPhysical();
    buildSpectral();
    buildVoltage();
    buildEditPanel();
    browser.setBounds (kEar, kHeaderH, kBaseW - 2 * kEar, kBaseH - kHeaderH);
    content.addChildComponent (browser);
    browser.onPresetLoaded = [this] { refreshPresetList(); content.repaint(); };
    browser.onClose = [this] { refreshPresetList(); };

   #if POSHTEN_HAS_LOGO
    logo = juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
   #endif

    setResizable (true, true);
    setResizeLimits (kBaseW / 2, kBaseH / 2, kBaseW * 3 / 2, kBaseH * 3 / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kBaseW / (double) kBaseH);
    float s = juce::jlimit (0.5f, 1.5f, proc.editorScale.load());
    if (proc.editorScale.load() <= 0.0f)        // prvo otvaranje: stane na ekran
    {
        s = 1.0f;
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            s = juce::jlimit (0.5f, 1.0f, juce::jmin ((float) d->userArea.getWidth() * 0.92f / kBaseW, (float) d->userArea.getHeight() * 0.88f / kBaseH));
    }
    setSize (juce::roundToInt (kBaseW * s), juce::roundToInt (kBaseH * s));
    startTimerHz (30);
}

PoshtenEditor::~PoshtenEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void PoshtenEditor::buildHeader()
{
    const int th = kThemeHeader;
    // ---- preseti
    for (auto* b : { &prevBtn, &nextBtn, &saveBtn, &randomBtn, &browseBtn }) content.addAndMakeVisible (*b);
    content.addAndMakeVisible (presetBox);
    refreshPresetList();
    presetBox.onChange = [this]
    {
        const int id = presetBox.getSelectedId();
        if (id >= 1 && id <= kNumFactoryPresets) proc.setCurrentProgram (id - 1);
        else if (id > 1000 && id - 1001 < userPresets.size()) proc.userPresets.load (userPresets[id - 1001]);
        content.repaint();
        for (int o = 0; o < 2; ++o) oscPreset[o].setValue (proc.oscPresetIndex[o].load(), juce::dontSendNotification);
    };
    auto step = [this] (int d)
    {
        const int n = presetBox.getNumItems(); if (n == 0) return;
        presetBox.setSelectedItemIndex ((presetBox.getSelectedItemIndex() + d + n) % n, juce::sendNotification);
    };
    prevBtn.onClick = [step] { step (-1); };
    nextBtn.onClick = [step] { step (1); };
    saveBtn.setTooltip (juce::String::fromUTF8 ("Snimi cijeli instrument kao korisnički FULL preset"));
    saveBtn.onClick = [this] { showBrowser (kScopeFull); browser.doSave (true); };
    browseBtn.setTooltip (juce::String::fromUTF8 ("PRESET BROWSER: fabrički i korisnički preseti, kategorije, import / export"));
    browseBtn.onClick = [this] { if (browser.isVisible()) browser.setVisible (false); else showBrowser (kScopeFull); };
    randomBtn.setTooltip (juce::String::fromUTF8 ("Globalni inteligentni RANDOM: nov zvuk za svaki uključeni engine, iz pravila kategorija"));
    randomBtn.onClick = [this] { proc.randomizeGlobal(); presetBox.setText (proc.getPresetName(), juce::dontSendNotification); content.repaint(); };
    const char* chars[3] { "NEW", "VINTAGE", "DAMAGED" };
    for (int i = 0; i < 3; ++i)
    {
        charBtn[i].setButtonText (chars[i]);
        charBtn[i].setTooltip (characterPreset (i).name);
        charBtn[i].onClick = [this, i] { proc.applyCharacter (i); presetBox.setText (proc.getPresetName(), juce::dontSendNotification); };
        content.addAndMakeVisible (charBtn[i]);
    }
    prevBtn.setBounds (410, 20, 26, 28);
    presetBox.setBounds (440, 20, 180, 28);
    nextBtn.setBounds (624, 20, 26, 28);
    saveBtn.setBounds (654, 20, 52, 28);
    browseBtn.setBounds (710, 20, 62, 28);
    for (int i = 0; i < 3; ++i) charBtn[i].setBounds (410 + i * 88, 58, 84, 28);
    randomBtn.setBounds (674, 58, 98, 28);

    // ---- zoom
    for (int z : { 50, 75, 100, 125, 150 }) zoomBox.addItem ("ZOOM " + juce::String (z) + "%", z);
    zoomBox.onChange = [this]
    {
        const float s = zoomBox.getSelectedId() / 100.0f;
        setSize (juce::roundToInt (kBaseW * s), juce::roundToInt (kBaseH * s));
    };
    content.addAndMakeVisible (zoomBox);
    zoomBox.setBounds (786, 58, 116, 28);

    // ---- GLOBAL
    sections.push_back ({ "GLOBAL", { 912, 6, 9 * 46, 92 }, th, &content });
    struct G { const char* id; const char* cap; const char* tip; };
    const G gl[] {
        { ids::master,    "MASTER",  "GLOBAL MASTER: nivo zbira sva tri engine-a (limiter na −1 dBFS)" },
        { ids::velCurve,  "VEL CRV", "Kriva osjetljivosti tipki (za sve engine-e)" },
        { ids::tuningA4,  "A4",      "Referentni ton A4" },
        { ids::pbRange,   "BEND ±",  "Pitch bend opseg: do −24 / +24 polutona" },
        { ids::mpeRange,  "MPE ±",   "MPE pitch bend opseg po noti" },
        { ids::modTarget, "MOD TGT", "Mod wheel: Vibrato / Tremolo / Brightness / Age" },
        { ids::modDepth,  "DEPTH",   "Dubina modulacije" },
        { ids::modRate,   "RATE",    "Brzina modulacije (bez TEMPO SYNC)" },
        { ids::modDiv,    "DIV",     "Podjela takta za modulaciju kad je SYNC uključen" },
    };
    for (int i = 0; i < 9; ++i) knob (content, th, gl[i].id, gl[i].cap, gl[i].tip, { 912 + i * 46, 6, 46, 92 });

    toggle (content, th, ids::modSync,  "SYNC",     "Modulacija sinhronizovana sa tempom DAW-a", { 1332, 20, 66, 22 });
    toggle (content, th, ids::mpe,      "MPE",      "MPE (lower zone): kanal 1 = master, 2–16 = po-notni bend, pritisak i timbre", { 1332, 46, 66, 22 });
    toggle (content, th, ids::midiOut,  "MIDI OUT", "MIDI OUT: prosljeđuje MIDI i šalje CC povratne informacije za naučene kontrole", { 1332, 72, 66, 22 });

    // ---- pedale
    sustainBtn.setTooltip (u8 ("Sustain pedala (CC64, podržava half-pedaling)"));
    sostBtn.setTooltip ("Sostenuto pedala (CC66)");
    softBtn.setTooltip ("Soft / una corda pedala (CC67)");
    sostBtn.setButtonText ("SOSTEN.");
    sustainBtn.onClick = [this] { sendMidi (juce::MidiMessage::controllerEvent (1, 64, proc.uiSustain.load() >= 0.5f ? 0 : 127)); };
    sostBtn.onClick    = [this] { sendMidi (juce::MidiMessage::controllerEvent (1, 66, proc.uiSostenuto.load() ? 0 : 127)); };
    softBtn.onClick    = [this] { sendMidi (juce::MidiMessage::controllerEvent (1, 67, proc.uiSoft.load() >= 0.5f ? 0 : 127)); };
    int py = 20;
    for (auto* b : { &sustainBtn, &sostBtn, &softBtn })
    {
        b->getProperties().set ("led", true);
        b->setBounds (1404, py, 70, 22); py += 26;
        content.addAndMakeVisible (*b);
    }

    // ---- točkovi
    for (auto* w : { &pitchWheel, &modWheel })
    {
        w->setSliderStyle (juce::Slider::LinearVertical);
        w->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        w->getProperties().set ("wheel", true);
        content.addAndMakeVisible (*w);
    }
    pitchWheel.setRange (-1.0, 1.0, 0.0);
    modWheel.setRange (0.0, 1.0, 0.0);
    pitchWheel.setTooltip (u8 ("Pitch bend: opseg podešavate knobom BEND ± (do −24 / +24 polutona)"));
    modWheel.setTooltip ("Modulation wheel (CC1)");
    pitchWheel.onDragStart = [this] { wheelDragging = true; };
    pitchWheel.onValueChange = [this]
    {
        const int v = juce::jlimit (0, 16383, 8192 + juce::roundToInt (pitchWheel.getValue() * 8191.0));
        if (wheelDragging || pitchWheel.getValue() == 0.0) sendMidi (juce::MidiMessage::pitchWheel (1, v));
    };
    pitchWheel.onDragEnd = [this] { wheelDragging = false; pitchWheel.setValue (0.0, juce::sendNotificationSync); };
    modWheel.onDragStart = [this] { wheelDragging = true; };
    modWheel.onDragEnd = [this] { wheelDragging = false; };
    modWheel.onValueChange = [this] { if (wheelDragging) sendMidi (juce::MidiMessage::controllerEvent (1, 1, juce::roundToInt (modWheel.getValue() * 127.0))); };
    pitchWheel.setBounds (1486, 18, 24, 66);
    modWheel.setBounds (1520, 18, 24, 66);
}

//==============================================================================
void PoshtenEditor::buildPhysical()
{
    const int m = 0;
    engineStrip (m, ids::phy);
    section (m, "INSTRUMENT", 0, 0, 6, 1);
    knobAt (m, ids::age,             "AGE",       "Starost instrumenta: od novog do veoma starog pijanina", 0, 0);
    knobAt (m, ids::hammerHardness,  "HAMMER",    "Tvrdoća filca čekića", 1, 0);
    knobAt (m, ids::stringCondition, "STRINGS",   "Stanje žica (nove / istrošene)", 2, 0);
    knobAt (m, ids::inharmonicity,   "INHARM.",   "Neharmoničnost žica (krutost)", 3, 0);
    knobAt (m, ids::tuningStability, "TUNING",    "Stabilnost štimovanja", 4, 0);
    knobAt (m, ids::detuning,        "DETUNE",    "Razilaženje žica unutar unisona", 5, 0);
    section (m, "RESONANCE  ·  RESPONSE", 0, 1, 6, 1);
    knobAt (m, ids::soundboard,      "SOUNDBRD",  "Rezonantna ploča", 0, 1);
    knobAt (m, ids::cabinet,         "CABINET",   "Rezonancija drvenog kućišta", 1, 1);
    knobAt (m, ids::sympathetic,     "SYMPATH.",  "Simpatetička rezonancija slobodnih žica", 2, 1);
    knobAt (m, ids::damper,          "DAMPER",    "Efikasnost prigušivača", 3, 1);
    knobAt (m, ids::dynamicRange,    "DYNAMICS",  "Odziv na dinamiku (velocity)", 4, 1);
    knobAt (m, ids::harmonics,       "HARMONICS", "Broj harmonika: 1 – 512", 5, 1);
    section (m, "AMBIENCE  ·  CHARACTER", 0, 2, 6, 1);
    knobAt (m, ids::mechanicalNoise, "MECHANICS", "Buka mehanike: tipke, čekići, prigušivači, pedale", 0, 2);
    knobAt (m, ids::performer,       "PERFORMER", "Zvuci pijaniste: disanje, stolica, pokreti ruku", 1, 2);
    knobAt (m, ids::reverbMix,       "REVERB",    "Količina reverba (unutar PHYSICAL engine-a)", 2, 2);
    knobAt (m, ids::reverbMode,      "REV MODE",  "Reverb: Room / Hall / Cathedral", 3, 2);
    knobAt (m, ids::imperfection,    "IMPERFECT", "Random Imperfection: nasumične razlike žica, čekića i prigušivača", 4, 2);
    knobAt (m, ids::seed,            "SEED",      "Seed za nasumične razlike (isti seed = isti instrument)", 5, 2);
    engineCommon (m, ids::phy, 6);
    section (m, "TOUCH", 6, 2, 2, 1);
    knobAt (m, ids::stereoWidth,     "WIDTH",     "Stereo širina klavira", 6, 2);
    knobAt (m, ids::softAmount,      "SOFT AMT",  "Jačina soft (una corda) pedale", 7, 2);
}

void PoshtenEditor::buildSpectral()
{
    const int m = 1;
    engineStrip (m, ids::spc);
    const auto& t = spectralParamTable();
    // glavni panel: 12 kontrola u 2 reda (TYPE … HAMMER, DRIVE … SPACE)
    section (m, "VOICE", 0, 0, 6, 1);
    section (m, "PREAMP  ·  MOD FX  ·  AMP  ·  SPACE", 0, 1, 6, 1);
    int k = 0;
    for (const auto& d : t)
        if (d.section == kSpcMain)
        {
            knobAt (m, d.id, d.label, d.name, k % 6, k / 6);
            ++k;
        }
    section (m, "SPECTRAL EDIT", 0, 2, 6, 1);
    auto er = cell (m, 0, 2, 2, 1).withTrimmedTop (kLabelZone + 6).reduced (4, 0).withHeight (34);
    editBtn.getProperties().set ("theme", kThemeSpectral);
    editBtn.setTooltip (u8 ("SPECTRAL EDIT: 49 parametara modela u 10 sekcija"));
    editBtn.onClick = [this] { setSpectralEditVisible (true); };
    editBtn.setBounds (er);
    content.addAndMakeVisible (editBtn);
    engineCommon (m, ids::spc, 6);
}

void PoshtenEditor::buildVoltage()
{
    const int m = 2;
    engineStrip (m, ids::vlt);
    for (int o = 0; o < 2; ++o)
    {
        section (m, o == 0 ? "OSC A" : "OSC B", 0, o, 5, 1);
        section (m, "PITCH", 5, o, 4, 1);
        section (m, "FILTER", 9, o, 5, 1);
        section (m, "FILTER ENV", 14, o, 4, 1);
        // preset oscilatora (100 po oscilatoru): akcija, ne parametar
        auto& ps = oscPreset[o];
        ps.setRange (0, kNumOscPresets - 1, 1);
        ps.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v) + 1).paddedLeft ('0', 3); };
        ps.valueFromTextFunction = [] (const juce::String& txt) { return (double) (txt.getIntValue() - 1); };
        styleKnob (ps, kThemeVoltage, 50);
        ps.setValue (proc.oscPresetIndex[o].load(), juce::dontSendNotification);
        ps.setTooltip (u8 ("100 preseta oscilatora: okrenite knob"));
        ps.onValueChange = [this, o] { proc.applyOscPreset (o, juce::roundToInt (oscPreset[o].getValue())); content.repaint (cell (2, 0, o, 5, 1)); };
        auto pr = cell (m, 0, o);
        ps.setBounds (pr.withTrimmedTop (kLabelZone + kCaptionH).reduced (1, 0).withTrimmedBottom (3));
        captions.push_back ({ "PRESET", pr.withTrimmedTop (kLabelZone).withHeight (kCaptionH + 1), kThemeVoltage, &content });
        content.addAndMakeVisible (ps);
        ps.sendLookAndFeelChange();
        ps.updateText();

        struct O { const char* n; const char* cap; const char* tip; };
        const O os[] {
            { "Wave", "WAVE", "Izvor: Sine, Triangle, Saw, Square, Pulse, SuperSaw, Organ, Strings, Choir, SyncSaw, FM Bell, Noise" },
            { "Shape", "SHAPE", "Karakter izvora: PWM, detune, registri, vokal, sync, FM indeks…" },
            { "Level", "LEVEL", "Jačina oscilatora unutar VOLTAGE engine-a" },
            { "Pan", "PAN", "Položaj u stereo slici" },
            { "Oct", "OCTAVE", "Oktava −3 … +3" },
            { "Semi", "SEMI", "Polutonovi −12 … +12" },
            { "Fine", "FINE", "Fino štimovanje (centi)" },
            { "Drift", "DRIFT", "Analogno lutanje visine" },
            { "Cutoff", "CUTOFF", "Vintage 4-polni ladder filter" },
            { "Reso", "RESO", "Rezonanca" },
            { "FltEnv", "ENV AMT", "Koliko anvelopa filtera pomjera cutoff (±)" },
            { "Key", "KEYTRK", "Cutoff prati visinu tona" },
            { "Drive", "DRIVE", "Analogna saturacija filtera" },
            { "FA", "ATTACK", "Attack anvelope filtera" },
            { "FD", "DECAY", "Decay anvelope filtera" },
            { "FS", "SUSTAIN", "Sustain anvelope filtera" },
            { "FR", "RELEASE", "Release anvelope filtera" },
        };
        for (int i = 0; i < 17; ++i) knobAt (m, ids::osc (o, os[i].n), os[i].cap, os[i].tip, i + 1, o);
    }
    // interakcija i SHIMMER (treći red)
    section (m, "INTERACTION", 0, 2, 3, 1);
    {
        auto r = cell (m, 0, 2).withTrimmedTop (kLabelZone + kCaptionH + 8).reduced (3, 0).withHeight (24);
        captions.push_back ({ "OSC SYNC", cell (m, 0, 2).withTrimmedTop (kLabelZone).withHeight (kCaptionH + 1), kThemeVoltage, &content });
        toggle (content, kThemeVoltage, "vlt.sync", "SYNC", "Hard sync: OSC B se resetuje sa OSC A", r);
    }
    knobAt (m, "vlt.fm",   "FM A>B", "OSC A frekvencijski moduliše OSC B", 1, 2);
    knobAt (m, "vlt.ring", "RING",   "Ring modulacija A × B", 2, 2);
    section (m, "SHIMMER", 3, 2, 15, 1);
    {
        auto r = cell (m, 3, 2).withTrimmedTop (kLabelZone + kCaptionH + 8).reduced (3, 0).withHeight (24);
        captions.push_back ({ "SHIMMER", cell (m, 3, 2).withTrimmedTop (kLabelZone).withHeight (kCaptionH + 1), kThemeVoltage, &content });
        toggle (content, kThemeVoltage, "vlt.shOn", "ON", "SHIMMER ON/OFF", r);
    }
    struct S { const char* id; const char* cap; const char* tip; };
    const S sh[] {
        { "vlt.shAmount",  "AMOUNT",  "Nivo pomjerenog (shimmer) dijela" },
        { "vlt.shPitch",   "PITCH",   "Interval: −12, +5, +7, +12, +19, +24" },
        { "vlt.shPitchFb", "P. FDBK", "Pomjereni signal nazad u reverb" },
        { "vlt.shSize",    "SIZE",    "Veličina prostora" },
        { "vlt.shDecay",   "DECAY",   "Vrijeme opadanja (RT60)" },
        { "vlt.shDiff",    "DIFFUSE", "Difuzija" },
        { "vlt.shMod",     "MOD",     "Modulacija dužina linija" },
        { "vlt.shHigh",    "HIGH",    "Prigušenje visokih u petlji" },
        { "vlt.shLow",     "LOW",     "Rezanje niskih" },
        { "vlt.shMix",     "MIX",     "Wet / dry" },
        { "vlt.shWidth",   "WIDTH",   "Stereo širina" },
        { "vlt.shFb",      "FEEDBK",  "Pitch shifter sam u sebe" },
    };
    for (int i = 0; i < 12; ++i) knobAt (m, sh[i].id, sh[i].cap, sh[i].tip, 4 + i, 2);
    engineCommon (m, ids::vlt, 18);
}

//==============================================================================
// SPECTRAL EDIT: overlay preko modula, 10 sekcija × do 6 kontrola
void PoshtenEditor::buildEditPanel()
{
    editPanel.setBounds (kEar, kHeaderH, kBaseW - 2 * kEar, kBaseH - kHeaderH);
    content.addChildComponent (editPanel);
    editCloseBtn.getProperties().set ("theme", kThemeSpectral);
    editCloseBtn.setTooltip ("Zatvori SPECTRAL EDIT");
    editCloseBtn.onClick = [this] { setSpectralEditVisible (false); };
    editCloseBtn.setBounds (editPanel.getWidth() - 140, 26, 104, 30);
    editPanel.addAndMakeVisible (editCloseBtn);

    const int cw = 88, ch = 168, secGap = 22, cols = 3, rowGap = 44;
    const int secW = cols * cw, x0 = (editPanel.getWidth() - (5 * secW + 4 * secGap)) / 2;
    const int y0 = 84 + (editPanel.getHeight() - 84 - 12 - (4 * ch + rowGap)) / 2;
    const auto& t = spectralParamTable();
    for (int s = kSpcComponents; s < kSpcNumSections; ++s)
    {
        const int idx = s - kSpcComponents, sx = x0 + (idx % 5) * (secW + secGap), sy = y0 + (idx / 5) * (2 * ch + rowGap);
        sections.push_back ({ spcSectionNames()[s], { sx, sy, secW, 2 * ch }, kThemeSpectral, &editPanel });
        int k = 0;
        for (const auto& d : t)
            if (d.section == s)
            {
                knob (editPanel, kThemeSpectral, d.id, d.label, d.name, { sx + (k % cols) * cw, sy + (k / cols) * ch, cw, ch }, true);
                ++k;
            }
    }
}

void PoshtenEditor::showBrowser (int scope)
{
    editPanel.setVisible (false);
    browser.showScope (scope);
    browser.setVisible (true);
    browser.toFront (true);
}

void PoshtenEditor::setSpectralEditVisible (bool shouldShow)
{
    if (shouldShow) browser.setVisible (false);
    editPanel.setVisible (shouldShow);
    if (shouldShow) editPanel.toFront (false);
}

juce::StringArray PoshtenEditor::getBoundParameterIds() const
{
    juce::StringArray s;
    for (auto& k : sliders) s.addIfNotAlreadyThere (k->getParamID());
    for (auto& b : buttons) s.addIfNotAlreadyThere (b->getParamID());
    return s;
}

void PoshtenEditor::refreshPresetList()
{
    presetBox.clear (juce::dontSendNotification);
    presetBox.addSectionHeading ("FACTORY");
    for (int i = 0; i < kNumFactoryPresets; ++i)
        presetBox.addItem (juce::String (i + 1).paddedLeft ('0', 2) + "  " + factoryPresets()[i].name, i + 1);
    userPresets.clear();
    for (auto& u : proc.userPresets.list (kScopeFull)) userPresets.add (u.file);
    if (! userPresets.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("USER");
        const auto list = proc.userPresets.list (kScopeFull);
        for (int i = 0; i < list.size(); ++i) presetBox.addItem (list[i].name, 1001 + i);
    }
    presetBox.setText (proc.getPresetName(), juce::dontSendNotification);
}

void PoshtenEditor::sendMidi (const juce::MidiMessage& m) { proc.guiMidi.push (m); }

void PoshtenEditor::resized()
{
    const float s = (float) getWidth() / (float) kBaseW;
    content.setTransform (juce::AffineTransform::scale (s));
    proc.editorScale.store (s);
    zoomBox.setText ("ZOOM " + juce::String (juce::roundToInt (s * 100.0f)) + "%", juce::dontSendNotification);
}

void PoshtenEditor::paint (juce::Graphics& g) { g.fillAll (juce::Colour (0xff0d0d0e)); }

//==============================================================================
static void drawScrew (juce::Graphics& g, juce::Point<float> c, float r, float angle)
{
    using namespace juce;
    g.setColour (Colours::black.withAlpha (0.6f)); g.fillEllipse (Rectangle<float> (r * 2 + 2, r * 2 + 2).withCentre (c.translated (0, 1)));
    ColourGradient gr (Colour (0xffa8abaf), c.x - r, c.y - r, Colour (0xff3a3c3f), c.x + r, c.y + r, false);
    g.setGradientFill (gr); g.fillEllipse (Rectangle<float> (r * 2, r * 2).withCentre (c));
    g.setColour (Colours::black.withAlpha (0.7f));
    for (float a : { angle, angle + MathConstants<float>::halfPi })
        g.drawLine (c.x - r * 0.65f * std::cos (a), c.y - r * 0.65f * std::sin (a), c.x + r * 0.65f * std::cos (a), c.y + r * 0.65f * std::sin (a), 1.4f);
}

// rack panel: uši sa šarafima, lice u boji teme sa blagom teksturom
void PoshtenEditor::paintRackPanel (juce::Graphics& g, juce::Rectangle<float> r, int themeId, bool ears)
{
    using namespace juce;
    const auto& t = theme (themeId);
    auto face = r;
    if (ears)
    {
        for (int side = 0; side < 2; ++side)
        {
            Rectangle<float> ear = side == 0 ? r.withWidth ((float) kEar) : r.withLeft (r.getRight() - (float) kEar);
            ColourGradient eg (t.faceTop.darker (0.15f), ear.getX(), 0, t.faceBottom.darker (0.35f), ear.getRight(), 0, false);
            g.setGradientFill (eg); g.fillRect (ear.reduced (0, 1));
            g.setColour (Colours::black.withAlpha (0.5f));
            g.fillRect (side == 0 ? ear.getRight() - 1.0f : ear.getX(), ear.getY() + 1, 1.0f, ear.getHeight() - 2);
            for (float yy : { ear.getY() + 22.0f, ear.getBottom() - 22.0f })
            {
                Rectangle<float> slot (ear.getCentreX() - 7.0f, yy - 4.5f, 14.0f, 9.0f);
                g.setColour (Colours::black.withAlpha (0.85f)); g.fillRoundedRectangle (slot, 4.5f);
                drawScrew (g, slot.getCentre(), 5.0f, yy * 0.07f + (float) themeId);
            }
        }
        face = r.reduced ((float) kEar, 1.0f);
    }
    ColourGradient fg (t.faceTop, 0, face.getY(), t.faceBottom, 0, face.getBottom(), false);
    g.setGradientFill (fg); g.fillRect (face);
    // fina tekstura (brušeno / emajl / hammertone): keširana slika po temi, pravi se jednom
    auto& tex = textures[(size_t) themeId];
    const int tw = (int) face.getWidth(), thh = (int) face.getHeight();
    if (! tex.isValid() || tex.getWidth() != tw || tex.getHeight() != thh)
    {
        tex = Image (Image::ARGB, tw, thh, true);
        Graphics tg (tex);
        Random rnd (51 + themeId);
        const int n = (int) ((float) tw * (float) thh / (t.lightFace ? 90.0f : 60.0f));
        for (int i = 0; i < n; ++i)
        {
            const float x = rnd.nextFloat() * (float) tw, y = rnd.nextFloat() * (float) thh;
            tg.setColour ((rnd.nextBool() ? Colours::black : Colours::white).withAlpha (t.lightFace ? 0.035f : 0.05f));
            if (themeId == kThemePhysical) tg.fillRect (x, y, 2.0f + rnd.nextFloat() * 6.0f, 1.0f);      // brušeni aluminijum
            else                           tg.fillRect (x, y, 1.5f, 1.5f);
        }
    }
    g.drawImageAt (tex, (int) face.getX(), (int) face.getY());
    g.setColour (Colours::white.withAlpha (t.lightFace ? 0.5f : 0.08f)); g.fillRect (face.getX(), face.getY(), face.getWidth(), 1.0f);
    g.setColour (Colours::black.withAlpha (0.55f)); g.fillRect (face.getX(), face.getBottom() - 1.0f, face.getWidth(), 1.0f);
}

void PoshtenEditor::drawLogo (juce::Graphics& g, juce::Rectangle<float> r)
{
    if (logo.isValid()) { g.setOpacity (1.0f); g.drawImage (logo, r, juce::RectanglePlacement::centred); return; }
    g.setColour (col::beige);
    g.setFont (displayFont (r.getHeight() * 0.5f));
    g.drawText ("51", r, juce::Justification::centred);
}

void PoshtenEditor::paintCaptions (juce::Graphics& g, juce::Component* parent)
{
    using namespace juce;
    for (const auto& s : sections)
    {
        if (s.parent != parent) continue;
        const auto& t = theme (s.theme);
        auto lb = s.r.toFloat().withHeight ((float) kLabelZone).translated (0, 0.5f);
        const float size = parent == &editPanel ? 10.5f : 8.5f;
        String shown = s.label;
        if (shown.startsWith ("OSC A") || shown.startsWith ("OSC B"))
            shown = shown.substring (0, 5) + u8 ("  ·  ") + oscPresets()[proc.oscPresetIndex[shown[4] == 'A' ? 0 : 1].load()].name;
        const float tw = font (size, true).withExtraKerningFactor (0.22f).getStringWidthFloat (shown.toUpperCase()) + 12.0f;
        g.setColour (t.legend.withAlpha (0.35f));
        const float ly = lb.getCentreY();
        g.fillRect (lb.getX() + 3, ly, juce::jmax (0.0f, (lb.getWidth() - tw) * 0.5f - 5), 1.0f);
        g.fillRect (lb.getCentreX() + tw * 0.5f + 2, ly, juce::jmax (0.0f, (lb.getWidth() - tw) * 0.5f - 5), 1.0f);
        drawSpaced (g, shown.toUpperCase(), lb, size, true, 0.22f, Justification::centred, t.legendDim, false);
    }
    for (const auto& c : captions)
    {
        if (c.parent != parent) continue;
        const auto& t = theme (c.theme);
        const bool longCap = c.text.length() > 8;
        drawSpaced (g, c.text, c.r.toFloat(), parent == &editPanel ? 11.0f : (longCap ? 8.5f : 9.5f), true, longCap ? 0.02f : 0.07f,
                    Justification::centred, t.legend, ! t.lightFace);
    }
}

void PoshtenEditor::paintContent (juce::Graphics& g)
{
    using namespace juce;
    g.fillAll (Colour (0xff0d0d0e));

    // ---- zaglavlje
    paintRackPanel (g, { 0, 0, (float) kBaseW, (float) kHeaderH }, kThemeHeader, true);
    drawLogo (g, { 40.0f, 16.0f, 72.0f, 72.0f });
    drawSpaced (g, "POSHTEN", { 124.0f, 4.0f, 280.0f, 68.0f }, 62.0f, false, 0.04f, Justification::centredLeft, col::beige, true, true);
    drawSpaced (g, "Physical Modeling Piano VST by fiftyONE3", { 126.0f, 70.0f, 280.0f, 18.0f }, 12.5f, false, 0.05f, Justification::centredLeft, col::cashmere);
    // status: glasovi i nivo
    {
        Rectangle<float> st (786.0f, 20.0f, 116.0f, 28.0f);
        g.setColour (col::deep); g.fillRoundedRectangle (st, 3.0f);
        g.setColour (Colours::black); g.drawRoundedRectangle (st, 3.0f, 1.0f);
        drawSpaced (g, "VOICES " + String (proc.uiVoices.load()), st.withTrimmedRight (32).withTrimmedLeft (8), 10.5f, true, 0.06f, Justification::centredLeft, col::cashmere, false);
        Rectangle<float> mtr (st.getRight() - 28.0f, st.getY() + 7.0f, 20.0f, st.getHeight() - 14.0f);
        g.setColour (Colours::black); g.fillRect (mtr);
        const float lv = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (meter, -60.0f) + 60.0f) / 60.0f);
        g.setColour (meter > 0.89f ? Colour (0xffc0503a) : col::amber);
        g.fillRect (mtr.withTrimmedRight (mtr.getWidth() * (1.0f - lv)));
    }
    drawSpaced (g, "PITCH", { 1478.0f, 86.0f, 40.0f, 12.0f }, 8.0f, true, 0.1f, Justification::centred, col::beigeDim, false);
    drawSpaced (g, "MOD", { 1512.0f, 86.0f, 40.0f, 12.0f }, 8.0f, true, 0.1f, Justification::centred, col::beigeDim, false);
    drawSpaced (g, "PEDALS", { 1404.0f, 6.0f, 70.0f, 12.0f }, 8.0f, true, 0.22f, Justification::centred, col::beigeDim, false);
    drawSpaced (g, "MIDI", { 1332.0f, 6.0f, 66.0f, 12.0f }, 8.0f, true, 0.22f, Justification::centred, col::beigeDim, false);

    // ---- moduli
    for (int m = 0; m < 3; ++m)
    {
        const auto& md = modules[m];
        const auto& t = theme (md.theme);
        paintRackPanel (g, md.bounds.toFloat(), md.theme, true);
        const float x = (float) kEar + 10.0f, y = (float) md.bounds.getY();
        // ime modula (Anton) i podnaslov
        drawSpaced (g, md.name, { x + 4, y + 8, 160.0f, 40.0f }, 40.0f, false, 0.03f, Justification::centredLeft, t.legend, ! t.lightFace, true);
        drawSpaced (g, md.subtitle, { x + 5, y + 48, 170.0f, 22.0f }, 7.6f, true, 0.06f, Justification::topLeft, t.legendDim, false);
        // aktivnost: broj glasova + lampica
        const int v = md.voices ? md.voices->load() : 0;
        Rectangle<float> led (x + 78, y + 81, 8, 8);
        if (v > 0) { g.setColour (t.accent.withAlpha (0.35f)); g.fillEllipse (led.expanded (3)); }
        g.setColour (v > 0 ? t.accent.brighter (0.2f) : (t.lightFace ? Colour (0xffbdb7aa) : Colour (0xff2c241e)));
        g.fillEllipse (led);
        drawSpaced (g, String (v), { x + 90, y + 76, 40.0f, 18.0f }, 11.0f, true, 0.0f, Justification::centredLeft, t.legend, false);
        // pregrada između trake i mreže
        g.setColour (t.line); g.fillRect (x + 150.0f, y + 14.0f, 1.0f, (float) kModuleH - 28.0f);
        // SPECTRAL: prikaz tipa pored dugmeta EDIT
        if (m == 1)
        {
            auto dr = cell (1, 2, 2, 4, 1).withTrimmedTop (kLabelZone + 6).reduced (6, 0).withHeight (52).toFloat();
            g.setColour (Colour (0xff1d1f1c)); g.fillRoundedRectangle (dr, 3.0f);
            g.setColour (Colours::black); g.drawRoundedRectangle (dr, 3.0f, 1.0f);
            const int type = roundToInt (proc.apvts.getRawParameterValue ("spc.type")->load());
            drawSpaced (g, String (spectralTypeNames()[jlimit (0, 4, type)]).toUpperCase(), dr.withHeight (30).translated (0, 4), 22.0f, false, 0.04f,
                        Justification::centred, Colour (0xffe9b45a), false, true);
            drawSpaced (g, u8 ("SPECTRAL COMPONENT MODEL  ·  49 EDIT PARAMETARA"), dr.withTrimmedTop (34).withHeight (14), 7.5f, true, 0.12f,
                        Justification::centred, Colour (0xffb9a88a), false);
        }
    }
    paintCaptions (g, &content);
}

void PoshtenEditor::paintEditPanel (juce::Graphics& g)
{
    using namespace juce;
    const auto& t = theme (kThemeSpectral);
    auto r = editPanel.getLocalBounds().toFloat();
    paintRackPanel (g, r, kThemeSpectral, false);
    g.setColour (Colours::black.withAlpha (0.4f)); g.drawRect (r, 1.0f);
    drawSpaced (g, "SPECTRAL  EDIT", { 36.0f, 14.0f, 400.0f, 52.0f }, 44.0f, false, 0.03f, Justification::centredLeft, t.legend, false, true);
    const int type = roundToInt (proc.apvts.getRawParameterValue ("spc.type")->load());
    drawSpaced (g, String (spectralTypeNames()[jlimit (0, 4, type)]).toUpperCase() + u8 ("   ·   SPECTRAL COMPONENT MODELING"),
                { 360.0f, 30.0f, 700.0f, 24.0f }, 13.0f, true, 0.16f, Justification::centredLeft, t.legendDim, false);
    g.setColour (t.line); g.fillRect (36.0f, 70.0f, r.getWidth() - 72.0f, 1.0f);
    paintCaptions (g, &editPanel);
}

//==============================================================================
void PoshtenEditor::timerCallback()
{
    blink = (blink + 1) % 30;
    const bool on = blink < 18;
    for (auto& k : sliders) k->updateLearnState (on);
    for (auto& b : buttons) b->updateLearnState (on);

    if (! wheelDragging)
    {
        if (std::abs (pitchWheel.getValue() - proc.uiBend.load()) > 1e-3) pitchWheel.setValue (proc.uiBend.load(), juce::dontSendNotification);
        if (std::abs (modWheel.getValue() - proc.uiMod.load()) > 1e-3)    modWheel.setValue (proc.uiMod.load(), juce::dontSendNotification);
    }
    sustainBtn.setToggleState (proc.uiSustain.load() >= 0.5f, juce::dontSendNotification);
    sostBtn.setToggleState (proc.uiSostenuto.load(), juce::dontSendNotification);
    softBtn.setToggleState (proc.uiSoft.load() >= 0.5f, juce::dontSendNotification);

    for (int o = 0; o < 2; ++o)
        if (juce::roundToInt (oscPreset[o].getValue()) != proc.oscPresetIndex[o].load() && ! oscPreset[o].isMouseButtonDown())
        { oscPreset[o].setValue (proc.oscPresetIndex[o].load(), juce::dontSendNotification); content.repaint (cell (2, 0, o, 5, 1)); }

    if (presetBox.getText() != proc.getPresetName() && ! presetBox.isPopupActive())
        presetBox.setText (proc.getPresetName(), juce::dontSendNotification);

    meter = juce::jmax (proc.uiLevel.load(), meter * 0.85f);
    content.repaint (786, 20, 116, 28);
    for (int m = 0; m < 3; ++m) content.repaint (kEar + 80, modules[m].bounds.getY() + 72, 60, 26);
    content.repaint (cell (1, 2, 2, 4, 1));
    for (auto& d : presetDisplay) d.repaint();
    if (editPanel.isVisible()) editPanel.repaint (340, 24, 760, 36);
}
