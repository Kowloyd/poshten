// POSHTEN — Physical Modeling Piano by fiftyONE3
// PoshtenLookAndFeel.h : izgled rack modula
//   zaglavlje  — antracit sa vrijednostima u boji kašmira (brend POSHTEN)
//   PHYSICAL   — crni eloksirani panel (inspiracija: Ferris), srebrni obod knobova, ćilibarne lampice
//   SPECTRAL   — bijeli emajlirani panel (inspiracija: EMT 140), crni bakelitni knobovi, crveni akcenat
//   VOLTAGE    — sivo-plavi "hammertone" panel (inspiracija: Singer), krem knobovi, narandžasti akcenat
// Fontovi (OFL, ugrađeni): Anton za POSHTEN i nazive modula, Fira Sans za oznake.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

namespace poshten::ui
{
namespace col
{
    const juce::Colour anthracite   { 0xff2f3134 };
    const juce::Colour panel        { 0xff27292c };
    const juce::Colour deep         { 0xff191a1c };
    const juce::Colour edge         { 0xff46494d };
    const juce::Colour faderCap     { 0xff3b3e42 };
    const juce::Colour faderCapDark { 0xff26282b };
    const juce::Colour cashmere     { 0xffd8c7ad };
    const juce::Colour beige        { 0xffeadcc5 };
    const juce::Colour beigeDim     { 0xff9a9081 };
    const juce::Colour amber        { 0xffd9934a };
    const juce::Colour ivory        { 0xffe6dccb };
}

//==============================================================================
struct Theme
{
    juce::Colour faceTop, faceBottom, legend, legendDim, accent, knobBody, knobBodyDark, knobPointer, knobSkirt, valueBg, valueText, line;
    bool lightFace;
};
enum ThemeId { kThemeHeader = 0, kThemePhysical, kThemeSpectral, kThemeVoltage, kNumThemes };

inline const Theme& theme (int id)
{
    static const Theme t[kNumThemes] {
        // zaglavlje (antracit / kašmir)
        { juce::Colour (0xff34363a), juce::Colour (0xff25272a), col::beige, col::beigeDim, col::amber,
          juce::Colour (0xff45484c), juce::Colour (0xff1f2123), col::cashmere, juce::Colour (0xff5a5d61), col::deep, col::cashmere, juce::Colour (0x66000000), false },
        // PHYSICAL — crni (Ferris)
        { juce::Colour (0xff1f1f21), juce::Colour (0xff131314), col::cashmere, juce::Colour (0xff8c8376), col::amber,
          juce::Colour (0xff2a2a2c), juce::Colour (0xff0c0c0d), col::beige, juce::Colour (0xffa9abae), juce::Colour (0xff0a0a0b), col::cashmere, juce::Colour (0x40d8c7ad), false },
        // SPECTRAL — bijeli (EMT 140)
        { juce::Colour (0xffefece4), juce::Colour (0xffdcd8cd), juce::Colour (0xff222224), juce::Colour (0xff6d6a64), juce::Colour (0xffc0392b),
          juce::Colour (0xff2e2e30), juce::Colour (0xff111112), juce::Colour (0xfff2efe8), juce::Colour (0xff8b8d90), juce::Colour (0xfffbfaf6), juce::Colour (0xff1d1d1f), juce::Colour (0x55222224), true },
        // VOLTAGE — sivo-plavi (Singer)
        { juce::Colour (0xff7d93a1), juce::Colour (0xff5f7482), juce::Colour (0xfff4f1e8), juce::Colour (0xffcdd6dc), juce::Colour (0xffe8823a),
          juce::Colour (0xffe9e1cf), juce::Colour (0xffb9b09c), juce::Colour (0xff1e2328), juce::Colour (0xff3b4750), juce::Colour (0xff27323a), juce::Colour (0xfff4f1e8), juce::Colour (0x5527323a), false },
    };
    return t[juce::jlimit (0, kNumThemes - 1, id)];
}

//==============================================================================
struct Fonts
{
    juce::Typeface::Ptr anton, fira, firaBold;
    static Fonts& get()
    {
        static Fonts f;
        return f;
    }
private:
    Fonts()
    {
        anton    = juce::Typeface::createSystemTypefaceFor (BinaryData::AntonRegular_ttf, (size_t) BinaryData::AntonRegular_ttfSize);
        fira     = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansMedium_ttf, (size_t) BinaryData::FiraSansMedium_ttfSize);
        firaBold = juce::Typeface::createSystemTypefaceFor (BinaryData::FiraSansSemiBold_ttf, (size_t) BinaryData::FiraSansSemiBold_ttfSize);
    }
};

inline juce::Font font (float size, bool bold = false)
{
    auto& f = Fonts::get();
    auto tf = bold ? f.firaBold : f.fira;
    if (tf == nullptr) return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    return juce::Font (juce::FontOptions (tf).withHeight (size));
}
inline juce::Font displayFont (float size)
{
    auto tf = Fonts::get().anton;
    if (tf == nullptr) return juce::Font (juce::FontOptions (size, juce::Font::bold));
    return juce::Font (juce::FontOptions (tf).withHeight (size));
}

// tekst sa razmakom između slova (gravirani natpisi)
inline void drawSpaced (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, float size, bool bold,
                        float spacing, juce::Justification just, juce::Colour c, bool engraved = true, bool display = false)
{
    auto f = (display ? displayFont (size) : font (size, bold)).withExtraKerningFactor (spacing);
    g.setFont (f);
    if (engraved)
    {
        const bool lightText = c.getPerceivedBrightness() > 0.5f;
        g.setColour (lightText ? juce::Colours::black.withAlpha (0.55f) : juce::Colours::white.withAlpha (0.6f));
        g.drawText (text, r.translated (0, lightText ? 1.0f : 0.8f), just, false);
    }
    g.setColour (c);
    g.drawText (text, r, just, false);
}

inline int themeOf (const juce::Component& c) { return (int) c.getProperties().getWithDefault ("theme", (int) kThemeHeader); }

//==============================================================================
class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
    {
        using namespace juce;
        setColour (Slider::textBoxTextColourId, col::cashmere);
        setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
        setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
        setColour (Slider::textBoxHighlightColourId, col::amber.withAlpha (0.4f));
        setColour (Label::textColourId, col::cashmere);
        setColour (ComboBox::backgroundColourId, col::deep);
        setColour (ComboBox::textColourId, col::beige);
        setColour (ComboBox::outlineColourId, col::edge);
        setColour (ComboBox::arrowColourId, col::cashmere);
        setColour (PopupMenu::backgroundColourId, col::panel);
        setColour (PopupMenu::textColourId, col::beige);
        setColour (PopupMenu::highlightedBackgroundColourId, col::edge);
        setColour (PopupMenu::highlightedTextColourId, col::beige);
        setColour (PopupMenu::headerTextColourId, col::cashmere);
        setColour (TextButton::buttonColourId, col::faderCapDark);
        setColour (TextButton::buttonOnColourId, col::faderCap);
        setColour (TextButton::textColourOffId, col::cashmere);
        setColour (TextButton::textColourOnId, col::beige);
        setColour (ToggleButton::textColourId, col::cashmere);
        setColour (AlertWindow::backgroundColourId, col::panel);
        setColour (AlertWindow::textColourId, col::beige);
        setColour (AlertWindow::outlineColourId, col::edge);
        setColour (TextEditor::backgroundColourId, col::deep);
        setColour (TextEditor::textColourId, col::beige);
        setColour (TextEditor::outlineColourId, col::edge);
        setColour (TooltipWindow::backgroundColourId, col::deep);
        setColour (TooltipWindow::textColourId, col::beige);
        setColour (TooltipWindow::outlineColourId, col::edge);
    }

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font& f) override
    {
        auto& fonts = Fonts::get();
        if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName() && fonts.fira != nullptr)
            return f.isBold() && fonts.firaBold != nullptr ? fonts.firaBold : fonts.fira;
        return LookAndFeel_V4::getTypefaceForFont (f);
    }

    //--------------------------------------------------------------------------
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float sliderPos, float, float,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (s.getProperties().contains ("wheel")) { drawWheel (g, x, y, w, h, s); return; }
        LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, sliderPos, 0, 0, style, s);
    }

    // točkovi za pitch bend / modulaciju
    void drawWheel (juce::Graphics& g, int x, int y, int w, int h, juce::Slider& s)
    {
        using namespace juce;
        Rectangle<float> r ((float) x, (float) y, (float) w, (float) h);
        g.setColour (Colours::black); g.fillRoundedRectangle (r, 4.0f);
        auto wheel = r.reduced (4.0f, 3.0f);
        ColourGradient gr (Colour (0xff141416), wheel.getX(), wheel.getY(), Colour (0xff141416), wheel.getX(), wheel.getBottom(), false);
        gr.addColour (0.5, col::faderCap.brighter (0.15f));
        g.setGradientFill (gr);
        g.fillRoundedRectangle (wheel, 3.0f);
        const double norm = (s.getValue() - s.getMinimum()) / (s.getMaximum() - s.getMinimum());
        for (int i = 0; i < 14; ++i)
        {
            const float ph = (float) std::fmod (i / 14.0 + (1.0 - norm) * 0.5, 1.0);
            const float yy = wheel.getY() + wheel.getHeight() * (0.5f - 0.5f * std::cos (ph * MathConstants<float>::pi));
            g.setColour (Colours::black.withAlpha (0.4f));
            g.fillRect (wheel.getX() + 2, yy, wheel.getWidth() - 4, 1.0f);
        }
        const float my = wheel.getBottom() - (float) norm * wheel.getHeight();
        g.setColour (col::cashmere);
        g.fillRect (wheel.getX() + 1, juce::jlimit (wheel.getY(), wheel.getBottom() - 3, my - 1.5f), wheel.getWidth() - 2, 3.0f);
    }

    //--------------------------------------------------------------------------
    // knob: stil zavisi od teme modula
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        using namespace juce;
        const auto& t = theme (themeOf (s));
        const bool big = s.getProperties().contains ("big");
        const float size = (float) jmin (w, h) - (big ? 10.0f : 8.0f);
        const auto c = Rectangle<float> ((float) x, (float) y, (float) w, (float) h).getCentre();
        const float rad = size * 0.5f;
        const bool learning = s.getProperties().contains ("learning") && (bool) s.getProperties()["learning"];

        // skala (11 crtica)
        for (int i = 0; i <= 10; ++i)
        {
            const float a = a0 + (a1 - a0) * i / 10.0f;
            const float r1 = rad + 1.5f, r2 = rad + (i % 5 == 0 ? 5.0f : 3.5f);
            g.setColour (t.legend.withAlpha (i % 5 == 0 ? 0.75f : 0.4f));
            g.drawLine (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), c.x + r2 * std::sin (a), c.y - r2 * std::cos (a), 1.0f);
        }
        // luk vrijednosti
        {
            const bool bip = s.getMinimum() < 0 && s.getMaximum() > 0;
            const float from = bip ? (a0 + a1) * 0.5f : a0;
            const float to = a0 + (a1 - a0) * pos;
            Path arc; arc.addCentredArc (c.x, c.y, rad - 0.5f, rad - 0.5f, 0, jmin (from, to), jmax (from, to), true);
            g.setColour ((learning ? col::amber : t.accent).withAlpha (0.85f));
            g.strokePath (arc, PathStrokeType (1.6f));
        }
        // sjenka i obod (skirt)
        const auto skirt = Rectangle<float> (size - 3, size - 3).withCentre (c);
        g.setColour (Colours::black.withAlpha (t.lightFace ? 0.25f : 0.55f));
        g.fillEllipse (skirt.translated (0, 2.0f));
        {
            ColourGradient sg (t.knobSkirt.brighter (0.35f), skirt.getX(), skirt.getY(), t.knobSkirt.darker (0.5f), skirt.getRight(), skirt.getBottom(), false);
            g.setGradientFill (sg); g.fillEllipse (skirt);
        }
        // tijelo knoba
        const auto body = skirt.reduced (skirt.getWidth() * 0.13f);
        {
            ColourGradient bg (t.knobBody.brighter (0.18f), body.getX(), body.getY(), t.knobBodyDark, body.getRight(), body.getBottom(), false);
            g.setGradientFill (bg); g.fillEllipse (body);
            g.setColour (Colours::black.withAlpha (0.45f)); g.drawEllipse (body, 0.8f);
            // ivica sa rebrima (knurl) na obodu tijela
            g.setColour (Colours::black.withAlpha (0.18f));
            for (int i = 0; i < 24; ++i)
            {
                const float a = i * MathConstants<float>::twoPi / 24.0f;
                const float r1 = body.getWidth() * 0.43f, r2 = body.getWidth() * 0.5f;
                g.drawLine (c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), c.x + r2 * std::sin (a), c.y - r2 * std::cos (a), 0.8f);
            }
            g.setColour (Colours::white.withAlpha (t.lightFace ? 0.10f : 0.06f));
            g.fillEllipse (body.reduced (body.getWidth() * 0.2f).translated (-body.getWidth() * 0.06f, -body.getWidth() * 0.08f));
        }
        // kazaljka
        const float a = a0 + (a1 - a0) * pos;
        const float p1 = body.getWidth() * 0.08f, p2 = skirt.getWidth() * 0.5f - 1.0f;
        g.setColour (learning ? col::amber : t.knobPointer);
        g.drawLine (c.x + p1 * std::sin (a), c.y - p1 * std::cos (a), c.x + p2 * std::sin (a), c.y - p2 * std::cos (a), big ? 2.8f : 2.0f);
    }

    //--------------------------------------------------------------------------
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        using namespace juce;
        const auto& t = theme (themeOf (b));
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        const bool on = b.getToggleState();
        const bool learning = b.getProperties().contains ("learning") && (bool) b.getProperties()["learning"];
        // tamni prekidač na svim temama (kao na starim uređajima)
        ColourGradient gr (Colour (0xff3d4044), r.getX(), r.getY(), Colour (0xff1c1d1f), r.getX(), r.getBottom(), false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (r, 2.5f);
        if (over || down) { g.setColour (Colours::white.withAlpha (down ? 0.10f : 0.05f)); g.fillRoundedRectangle (r, 2.5f); }
        g.setColour (learning ? col::amber : (t.lightFace ? Colours::black.withAlpha (0.7f) : Colours::black.withAlpha (0.85f)));
        g.drawRoundedRectangle (r, 2.5f, learning ? 1.6f : 1.0f);
        if (b.getClickingTogglesState() || b.getProperties().contains ("led"))
        {
            const auto led = Rectangle<float> (5.5f, 5.5f).withCentre ({ r.getX() + 8.0f, r.getCentreY() });
            if (on) { g.setColour (t.accent.withAlpha (0.35f)); g.fillEllipse (led.expanded (2.5f)); }
            g.setColour (on ? t.accent.brighter (0.2f) : Colour (0xff3a2a22));
            g.fillEllipse (led);
            g.setColour (Colours::black.withAlpha (0.6f)); g.drawEllipse (led, 0.6f);
        }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        if (b.getClickingTogglesState() || b.getProperties().contains ("led")) r.removeFromLeft (12.0f);
        const float sz = juce::jmin (11.0f, r.getHeight() * 0.48f);
        drawSpaced (g, b.getButtonText(), r, sz, true, 0.06f, juce::Justification::centred,
                    b.getToggleState() ? col::beige : col::cashmere.withAlpha (0.85f), false);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox&) override
    {
        using namespace juce;
        Rectangle<float> r (0, 0, (float) w, (float) h);
        g.setColour (col::deep); g.fillRoundedRectangle (r, 3.0f);
        g.setColour (Colours::black); g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (col::edge.withAlpha (0.5f)); g.drawLine (2, (float) h - 0.5f, (float) w - 2, (float) h - 0.5f);
        Path p; const float ax = (float) w - 14.0f, ay = h * 0.5f;
        p.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (col::cashmere); g.fillPath (p);
    }

    juce::Font getComboBoxFont (juce::ComboBox& c) override { return font (juce::jmin (14.0f, c.getHeight() * 0.55f)); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return font (juce::jmin (11.0f, h * 0.48f), true); }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        const auto& t = theme (themeOf (s));
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (font (10.5f, true));
        l->setColour (juce::Label::textColourId, t.valueText);
        l->setColour (juce::Label::backgroundColourId, t.valueBg);
        l->setColour (juce::Label::outlineColourId, juce::Colours::black.withAlpha (t.lightFace ? 0.35f : 0.8f));
        l->setColour (juce::TextEditor::textColourId, t.valueText);
        l->setColour (juce::TextEditor::backgroundColourId, t.valueBg);
        return l;
    }
};

} // namespace poshten::ui
