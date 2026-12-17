#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <functional>
#include <vector>

#define T8(s) juce::String (juce::CharPointer_UTF8 (s))

namespace Pal
{
    inline const juce::Colour bg      { 0xff0e1016 };
    inline const juce::Colour panel   { 0xff1a1d27 };
    inline const juce::Colour panelHi { 0xff232734 };
    inline const juce::Colour border  { 0xff2c3141 };
    inline const juce::Colour text    { 0xffe9ebf1 };
    inline const juce::Colour dim     { 0xff8b91a4 };
    inline const juce::Colour teal    { 0xff4fe3c1 };
    inline const juce::Colour blue    { 0xff4d8dff };
    inline const juce::Colour yellow  { 0xfff2c94c };
}

inline juce::Font F (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

//==============================================================================
class AfinLook : public juce::LookAndFeel_V4
{
public:
    AfinLook()
    {
        setColour (juce::ComboBox::backgroundColourId, Pal::panelHi);
        setColour (juce::ComboBox::outlineColourId, Pal::border);
        setColour (juce::ComboBox::textColourId, Pal::text);
        setColour (juce::ComboBox::arrowColourId, Pal::teal);
        setColour (juce::PopupMenu::backgroundColourId, Pal::panel);
        setColour (juce::PopupMenu::textColourId, Pal::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Pal::teal.withAlpha (0.25f));
        setColour (juce::PopupMenu::highlightedTextColourId, Pal::text);
        setColour (juce::ToggleButton::tickColourId, Pal::teal);
        setColour (juce::ToggleButton::tickDisabledColourId, Pal::dim);
        setColour (juce::ScrollBar::thumbColourId, Pal::teal.withAlpha (0.4f));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return F (14.f); }
    juce::Font getPopupMenuFont() override { return F (14.f); }
};

//==============================================================================
// Perilla con brillo animado: el color gana intensidad al subir y la pierde al bajar.
class GlowKnob : public juce::Slider, private juce::Timer
{
public:
    GlowKnob (const juce::String& nm, juce::Colour c, bool bipolarKnob,
              std::function<juce::String (double)> fmt)
        : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox),
          name (nm), colour (c), bipolar (bipolarKnob), formatter (std::move (fmt))
    {
        setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        setMouseDragSensitivity (220);
        setPopupDisplayEnabled (false, false, nullptr);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }

    void valueChanged() override { pulse = 1.f; if (! isTimerRunning()) startTimerHz (60); }

    float norm() { return (float) valueToProportionOfLength (getValue()); }
    float intensityTarget() { const float n = norm(); return bipolar ? std::abs (n - 0.5f) * 2.f : n; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const float labelH = 32.f;
        auto kb = b.removeFromTop (b.getHeight() - labelH);
        const float d = std::min (kb.getWidth(), kb.getHeight()) - 8.f;
        const auto area = juce::Rectangle<float> (d, d).withCentre (kb.getCentre());
        const auto ctr = area.getCentre();
        const float rad = d * 0.5f;

        const float target = intensityTarget();
        if (shown < 0.f) shown = target;
        if (! isTimerRunning() && (std::abs (target - shown) > 0.002f || pulse > 0.01f)) startTimerHz (60);

        const float t = std::pow (shown, 0.85f);
        const auto vivid = colour.withMultipliedSaturation (0.25f + 0.75f * t)
                                 .withMultipliedBrightness (0.40f + 0.60f * t);

        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float n = norm();
        const float av = a0 + n * (a1 - a0);
        const float aStart = bipolar ? (a0 + 0.5f * (a1 - a0)) : a0;

        const float arcR = rad - 3.f;
        // pista
        juce::Path track;
        track.addCentredArc (ctr.x, ctr.y, arcR, arcR, 0.f, a0, a1, true);
        g.setColour (juce::Colour (0xff2a2e3b));
        g.strokePath (track, juce::PathStrokeType (4.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // arco de valor + resplandor
        juce::Path arc;
        const float lo = std::min (aStart, av), hi = std::max (aStart, av);
        if (hi - lo > 0.001f)
        {
            arc.addCentredArc (ctr.x, ctr.y, arcR, arcR, 0.f, lo, hi, true);
            for (int i = 4; i >= 1; --i)
            {
                g.setColour (vivid.withAlpha ((0.05f + 0.10f * t + 0.18f * pulse) / (float) i * 1.6f));
                g.strokePath (arc, juce::PathStrokeType (4.f + (float) i * 3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            g.setColour (vivid);
            g.strokePath (arc, juce::PathStrokeType (4.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // cuerpo
        const float bodyR = rad - 10.f;
        juce::ColourGradient cg (juce::Colour (0xff3a3f50), ctr.x - bodyR * 0.4f, ctr.y - bodyR * 0.6f,
                                 juce::Colour (0xff151822), ctr.x + bodyR * 0.5f, ctr.y + bodyR * 0.8f, false);
        g.setGradientFill (cg);
        g.fillEllipse (ctr.x - bodyR, ctr.y - bodyR, bodyR * 2.f, bodyR * 2.f);
        g.setColour (vivid.withAlpha (0.25f + 0.45f * t));
        g.drawEllipse (ctr.x - bodyR, ctr.y - bodyR, bodyR * 2.f, bodyR * 2.f, 1.2f);

        // aguja
        const float sx = std::sin (av), sy = -std::cos (av);
        g.setColour (juce::Colours::white.withAlpha (0.55f + 0.4f * t));
        g.drawLine (ctr.x + sx * bodyR * 0.25f, ctr.y + sy * bodyR * 0.25f,
                    ctr.x + sx * bodyR * 0.82f, ctr.y + sy * bodyR * 0.82f, 2.4f);

        // textos
        g.setColour (Pal::dim);
        g.setFont (F (12.f));
        g.drawText (name, b.withY (kb.getBottom() + 1).withHeight (14.f).withX (0).withWidth (b.getWidth()),
                    juce::Justification::centred, false);
        g.setColour (Pal::text);
        g.setFont (F (13.f, true));
        const auto txt = formatter ? formatter (getValue()) : juce::String (getValue(), 1);
        g.drawText (txt, juce::Rectangle<float> (0.f, kb.getBottom() + 15.f, b.getWidth(), 16.f),
                    juce::Justification::centred, false);
    }

private:
    void timerCallback() override
    {
        const float t = intensityTarget();
        shown += (t - shown) * 0.22f;
        pulse *= 0.88f;
        if (std::abs (t - shown) < 0.002f && pulse < 0.01f) { shown = t; pulse = 0.f; stopTimer(); }
        repaint();
    }

    juce::String name;
    juce::Colour colour;
    bool bipolar;
    std::function<juce::String (double)> formatter;
    float shown = -1.f, pulse = 0.f;
};

//==============================================================================
class AnimSwitch : public juce::ToggleButton, private juce::Timer
{
public:
    AnimSwitch() { setWantsKeyboardFocus (false); setMouseClickGrabsKeyboardFocus (false); }
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const float target = getToggleState() ? 1.f : 0.f;
        if (std::abs (target - pos) > 0.01f && ! isTimerRunning()) startTimerHz (60);
        auto b = getLocalBounds().toFloat().reduced (1.f);
        const auto on = Pal::yellow, off = juce::Colour (0xff3a3f50);
        g.setColour (off.interpolatedWith (on, pos));
        g.fillRoundedRectangle (b, b.getHeight() * 0.5f);
        if (pos > 0.05f)
        {
            g.setColour (on.withAlpha (0.10f * pos));
            for (int i = 1; i <= 3; ++i) g.fillRoundedRectangle (b.expanded ((float) i * 2.5f), b.getHeight() * 0.5f + (float) i * 2.5f);
        }
        const float d = b.getHeight() - 6.f;
        const float x = b.getX() + 3.f + pos * (b.getWidth() - d - 6.f);
        g.setColour (juce::Colour (0xff12141b));
        g.fillEllipse (x, b.getY() + 3.f, d, d);
        if (over) { g.setColour (juce::Colours::white.withAlpha (0.08f)); g.fillRoundedRectangle (b, b.getHeight() * 0.5f); }
    }
private:
    void timerCallback() override
    {
        const float target = getToggleState() ? 1.f : 0.f;
        pos += (target - pos) * 0.3f;
        if (std::abs (target - pos) < 0.01f) { pos = target; stopTimer(); }
        repaint();
    }
    float pos = -1.f;
public:
    void visibilityChanged() override { if (pos < 0.f) pos = getToggleState() ? 1.f : 0.f; }
};

//==============================================================================
class PillButton : public juce::Button, private juce::Timer
{
public:
    PillButton (const juce::String& title, const juce::String& shortcutText = {})
        : juce::Button (title), titleText (title), shortcut (shortcutText)
    {
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
        startTimerHz (30);
    }

    void setTitle (const juce::String& s) { titleText = s; repaint(); }
    void setSub (const juce::String& s) { if (s != subText) { subText = s; repaint(); } }
    void setStyle (int s) { style = s; }      // 0 normal, 1 degradado teal->azul, 2 rojo (grabando), 3 gris
    void setBadge (const juce::String& s) { badge = s; }
    void setIcon (bool download) { hasDownloadIcon = download; }

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        const float pulse = 0.5f + 0.5f * std::sin (phase);
        if (style == 0)
        {
            g.setColour (down ? Pal::panelHi.brighter (0.1f) : (over ? Pal::panelHi : Pal::panel));
            g.fillRoundedRectangle (b, 10.f);
            g.setColour (over ? Pal::teal.withAlpha (0.6f) : Pal::border);
            g.drawRoundedRectangle (b, 10.f, 1.2f);
        }
        else
        {
            juce::Colour c1 = Pal::teal, c2 = Pal::blue;
            if (style == 2) { c1 = juce::Colour (0xffff5a6e); c2 = juce::Colour (0xffff9a4d); }
            if (style == 3) { c1 = juce::Colour (0xff5a6074); c2 = juce::Colour (0xff3d4254); }
            if (style == 1 && subText.startsWithIgnoreCase ("Armado"))
                { c1 = c1.brighter (0.15f * pulse); c2 = c2.brighter (0.15f * pulse); }
            if (style == 2) { c1 = c1.brighter (0.25f * pulse); c2 = c2.brighter (0.25f * pulse); }
            g.setColour (c1.withAlpha (0.10f + 0.10f * pulse));
            for (int i = 1; i <= 3; ++i) g.fillRoundedRectangle (b.expanded ((float) i * 2.f), 10.f + (float) i * 2.f);
            g.setGradientFill (juce::ColourGradient (c1, b.getX(), b.getY(), c2, b.getRight(), b.getBottom(), false));
            g.fillRoundedRectangle (b, 10.f);
            if (down) { g.setColour (juce::Colours::black.withAlpha (0.2f)); g.fillRoundedRectangle (b, 10.f); }
        }

        const bool grad = style != 0;
        const auto fg = grad ? juce::Colour (0xff0b1a1c) : Pal::text;
        float tx = 16.f;
        if (hasDownloadIcon)
        {
            const float cx = 30.f, cy = b.getCentreY();
            juce::Path p;
            p.startNewSubPath (cx, cy - 10.f); p.lineTo (cx, cy + 4.f);
            p.startNewSubPath (cx - 7.f, cy - 3.f); p.lineTo (cx, cy + 5.f); p.lineTo (cx + 7.f, cy - 3.f);
            p.startNewSubPath (cx - 10.f, cy + 10.f); p.lineTo (cx + 10.f, cy + 10.f);
            g.setColour (fg);
            g.strokePath (p, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            tx = 52.f;
        }
        if (subText.isNotEmpty())
        {
            g.setColour (fg); g.setFont (F (17.f, true));
            g.drawText (titleText, juce::Rectangle<float> (tx, b.getY() + 6.f, b.getWidth() - tx - 8.f, 22.f), juce::Justification::centredLeft, false);
            g.setFont (F (12.f)); g.setColour (fg.withAlpha (0.85f));
            g.drawText (subText, juce::Rectangle<float> (tx, b.getY() + 27.f, b.getWidth() - tx - 8.f, 16.f), juce::Justification::centredLeft, false);
        }
        else
        {
            g.setColour (fg); g.setFont (F (16.f, true));
            g.drawText (titleText, juce::Rectangle<float> (tx, b.getY(), b.getWidth() - tx - 8.f, b.getHeight()), juce::Justification::centredLeft, false);
            if (shortcut.isNotEmpty())
            {
                g.setColour (Pal::dim); g.setFont (F (12.f));
                g.drawText (shortcut, b.withTrimmedRight (14.f), juce::Justification::centredRight, false);
            }
        }
        if (badge.isNotEmpty())
        {
            auto r = juce::Rectangle<float> (b.getRight() - 78.f, b.getCentreY() - 12.f, 26.f, 24.f);
            g.setColour (Pal::teal.withAlpha (0.2f)); g.fillRoundedRectangle (r, 6.f);
            g.setColour (Pal::teal); g.setFont (F (14.f, true));
            g.drawText (badge, r, juce::Justification::centred, false);
        }
    }

private:
    void timerCallback() override { phase += 0.22f; if (style == 2 || subText.startsWithIgnoreCase ("Armado")) repaint(); }
    juce::String titleText, shortcut, subText, badge;
    int style = 0;
    bool hasDownloadIcon = false;
    float phase = 0.f;
};

//==============================================================================
// Herramientas
enum class Tool { Select, Hand, Pencil, Erase, ZoomIn, ZoomOut, Cut, Join, Time, Shift,
                  Pitch, PitchMod, Drift, Straighten, Smooth, Vibrato, Formant, Amp, Fade };

struct ToolInfo { Tool tool; const char* name; char key; int cat; };

inline const std::vector<ToolInfo>& toolInfos()
{
    static const std::vector<ToolInfo> t = {
        { Tool::Select,   "Seleccionar", 'V', 0 }, { Tool::Hand, "Mano", 'H', 0 }, { Tool::Pencil, "L\xc3\xa1piz", 'P', 0 },
        { Tool::Erase,    "Borrar", 'E', 0 },      { Tool::ZoomIn, "Ampliar", '+', 0 }, { Tool::ZoomOut, "Reducir", '-', 0 },
        { Tool::Cut,      "Cortar", 'C', 1 },      { Tool::Join, "Unir", 'J', 1 },    { Tool::Time, "Tiempo", 'T', 1 },
        { Tool::Shift,    "Desplazamiento", 'M', 1 },
        { Tool::Pitch,    "Afinaci\xc3\xb3n", 'A', 2 }, { Tool::PitchMod, "Modulaci\xc3\xb3n de afinaci\xc3\xb3n", 'O', 2 },
        { Tool::Drift,    "Fluctuaci\xc3\xb3n de afinaci\xc3\xb3n", 'F', 2 }, { Tool::Straighten, "Enderezar", 'R', 2 },
        { Tool::Smooth,   "Suavizar", 'S', 2 },
        { Tool::Vibrato,  "Vibrato", 'B', 3 }, { Tool::Formant, "Formantes", 'N', 3 }, { Tool::Amp, "Amplitud", 'L', 3 },
        { Tool::Fade,     "Fundido", 'D', 3 } };
    return t;
}
inline const ToolInfo& infoFor (Tool t) { for (auto& i : toolInfos()) if (i.tool == t) return i; return toolInfos()[0]; }
inline const char* categoryName (int c) { static const char* n[] = { "EDICI\xc3\x93N", "NOTA", "AFINACI\xc3\x93N", "VOZ" }; return n[c]; }

inline void drawToolIcon (juce::Graphics& g, Tool t, juce::Rectangle<float> r, juce::Colour c)
{
    const float s = r.getWidth() / 24.f;
    auto X = [&] (float x) { return r.getX() + x * s; };
    auto Y = [&] (float y) { return r.getY() + y * s; };
    g.setColour (c);
    const juce::PathStrokeType st (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path p;
    auto poly = [&] (std::initializer_list<std::pair<float, float>> pts, bool close)
    {
        bool first = true;
        for (auto& q : pts) { if (first) p.startNewSubPath (X (q.first), Y (q.second)); else p.lineTo (X (q.first), Y (q.second)); first = false; }
        if (close) p.closeSubPath();
    };
    auto wave = [&] (float amp, float cycles, float slope)
    {
        for (int i = 0; i <= 40; ++i)
        {
            const float u = (float) i / 40.f, x = 3.f + 18.f * u;
            const float y = 12.f + amp * std::sin (u * cycles * juce::MathConstants<float>::twoPi) + slope * (u - 0.5f);
            if (i == 0) p.startNewSubPath (X (x), Y (y)); else p.lineTo (X (x), Y (y));
        }
    };

    switch (t)
    {
        case Tool::Select:   poly ({ {6,3},{6,19},{10.5f,15},{14,22},{16.5f,21},{13,14.5f},{19,14} }, true); break;
        case Tool::Hand:
            p.addRoundedRectangle (X (6), Y (11), 12 * s, 9 * s, 3 * s);
            for (float fx : { 8.5f, 11.f, 13.5f, 16.f }) { p.startNewSubPath (X (fx), Y (11)); p.lineTo (X (fx), Y (fx == 11.f || fx == 13.5f ? 4.5f : 6.5f)); }
            poly ({ {6,14},{3,11} }, false); break;
        case Tool::Pencil:
            poly ({ {5,19},{17,7} }, false);
            poly ({ {17,7},{19,5} }, false);
            poly ({ {4,20},{5,16},{8,19} }, true); break;
        case Tool::Erase:    poly ({ {4,15},{12,7},{19,12},{11,20} }, true); poly ({ {12,20},{21,20} }, false); break;
        case Tool::ZoomIn: case Tool::ZoomOut:
            p.addEllipse (X (4), Y (4), 13 * s, 13 * s);
            poly ({ {15,15},{21,21} }, false);
            poly ({ {7.5f,10.5f},{13.5f,10.5f} }, false);
            if (t == Tool::ZoomIn) poly ({ {10.5f,7.5f},{10.5f,13.5f} }, false);
            break;
        case Tool::Cut:      poly ({ {12,3},{12,21} }, false); poly ({ {8,9},{4,12},{8,15} }, false); poly ({ {16,9},{20,12},{16,15} }, false); break;
        case Tool::Join:     poly ({ {12,8},{12,16} }, false); poly ({ {4,9},{8,12},{4,15} }, false); poly ({ {20,9},{16,12},{20,15} }, false); poly ({ {8,12},{16,12} }, false); break;
        case Tool::Time:     p.addEllipse (X (3), Y (3), 18 * s, 18 * s); poly ({ {12,12},{12,6.5f} }, false); poly ({ {12,12},{16,14} }, false); break;
        case Tool::Shift:    poly ({ {3,12},{21,12} }, false); poly ({ {7,8},{3,12},{7,16} }, false); poly ({ {17,8},{21,12},{17,16} }, false); break;
        case Tool::Pitch:
            p.addEllipse (X (4), Y (15), 7 * s, 5.5f * s);
            poly ({ {10.8f,17.5f},{10.8f,4} }, false); poly ({ {10.8f,4},{17,7},{10.8f,10} }, false); break;
        case Tool::PitchMod: wave (4.f, 1.5f, 0.f); break;
        case Tool::Drift:    wave (2.5f, 1.f, 6.f); break;
        case Tool::Straighten: poly ({ {3,12},{21,12} }, false); poly ({ {3,8},{3,16} }, false); poly ({ {21,8},{21,16} }, false); break;
        case Tool::Smooth:
            p.startNewSubPath (X (3), Y (16)); p.cubicTo (X (9), Y (16), X (9), Y (8), X (15), Y (8)); p.lineTo (X (21), Y (8)); break;
        case Tool::Vibrato:  wave (4.5f, 2.f, 0.f); break;
        case Tool::Formant:
        {
            const float hs[] = { 6, 12, 16, 10, 5 };
            for (int i = 0; i < 5; ++i) { const float x = 4.f + 4.f * (float) i; poly ({ {x,20},{x,20 - hs[i]} }, false); }
            break;
        }
        case Tool::Amp:      poly ({ {12,3},{12,21} }, false); poly ({ {8,7},{12,3},{16,7} }, false); poly ({ {8,17},{12,21},{16,17} }, false); break;
        case Tool::Fade:     poly ({ {3,19},{21,19},{21,5} }, true); poly ({ {3,19},{21,5} }, false); break;
    }
    g.strokePath (p, st);
    if (t == Tool::Pitch) g.fillEllipse (X (4), Y (15), 7 * s, 5.5f * s);
}

inline void paintToolButton (juce::Graphics& g, const ToolInfo& ti, juce::Rectangle<float> r, bool selected, bool hover)
{
    if (selected)
    {
        g.setColour (Pal::teal.withAlpha (0.16f)); g.fillRoundedRectangle (r, 9.f);
        g.setColour (Pal::teal.withAlpha (0.85f)); g.drawRoundedRectangle (r.reduced (0.5f), 9.f, 1.4f);
    }
    else if (hover)
    {
        g.setColour (juce::Colours::white.withAlpha (0.06f)); g.fillRoundedRectangle (r, 9.f);
    }
    const auto col = selected ? Pal::teal : Pal::text;
    drawToolIcon (g, ti.tool, juce::Rectangle<float> (22.f, 22.f).withCentre ({ r.getCentreX(), r.getY() + 17.f }), col);
    g.setColour (col);
    g.setFont (F (11.5f, selected));
    g.drawFittedText (T8 (ti.name), r.toNearestInt().withTrimmedTop ((int) r.getHeight() - 17).reduced (2, 0),
                      juce::Justification::centred, 1, 0.75f);

    auto badge = juce::Rectangle<float> (18.f, 16.f).withPosition (r.getRight() - 22.f, r.getY() + 3.f);
    g.setColour (juce::Colour (0xff0f1118)); g.fillRoundedRectangle (badge, 4.f);
    g.setColour (Pal::border.brighter (0.2f)); g.drawRoundedRectangle (badge, 4.f, 1.f);
    g.setColour (Pal::text); g.setFont (F (11.f, true));
    g.drawText (juce::String::charToString ((juce::juce_wchar) ti.key), badge, juce::Justification::centred, false);
}

//==============================================================================
class ToolBar : public juce::Component
{
public:
    std::function<void (Tool)> onSelect;
    std::function<void (int, juce::Rectangle<int>)> onHoverCategory;
    Tool current = Tool::Pencil;

    struct Slot { Tool tool; juce::Rectangle<float> rect; int cat; };

    std::vector<Slot> computeSlots() const
    {
        static const std::vector<std::vector<Tool>> defaults = {
            { Tool::Select, Tool::Hand, Tool::Pencil, Tool::Erase, Tool::ZoomIn },
            { Tool::Cut, Tool::Time },
            { Tool::Pitch },
            { Tool::Vibrato, Tool::Formant, Tool::Amp } };
        std::vector<Slot> out;
        float x = 16.f;
        for (int c = 0; c < 4; ++c)
        {
            auto list = defaults[(size_t) c];
            if (infoFor (current).cat == c && std::find (list.begin(), list.end(), current) == list.end())
                list.back() = current;
            for (auto t : list)
            {
                out.push_back ({ t, juce::Rectangle<float> (x, 20.f, 74.f, 46.f), c });
                x += 77.f;
            }
            x += 27.f;
        }
        return out;
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (Pal::panel); g.fillRoundedRectangle (b, 12.f);
        g.setColour (Pal::border); g.drawRoundedRectangle (b.reduced (0.5f), 12.f, 1.f);
        int lastCat = -1;
        for (auto& s : computeSlots())
        {
            if (s.cat != lastCat)
            {
                lastCat = s.cat;
                g.setColour (Pal::dim); g.setFont (F (11.f));
                g.drawText (T8 (categoryName (s.cat)), (int) s.rect.getX() + 6, 5, 120, 14, juce::Justification::centredLeft, false);
            }
            paintToolButton (g, infoFor (s.tool), s.rect, s.tool == current, s.tool == hoverTool);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        Tool h = Tool::Select; bool found = false; int cat = -1;
        auto slots = computeSlots();
        for (auto& s : slots) if (s.rect.contains (e.position)) { h = s.tool; found = true; cat = s.cat; }
        const auto newHover = found ? h : (Tool) -1;
        if (newHover != hoverTool) { hoverTool = newHover; repaint(); }
        if (found && onHoverCategory)
        {
            float x0 = 1e9f;
            for (auto& s : slots) if (s.cat == cat) x0 = std::min (x0, s.rect.getX());
            onHoverCategory (cat, juce::Rectangle<int> ((int) x0, 0, 10, getHeight()));
        }
    }
    void mouseExit (const juce::MouseEvent&) override { hoverTool = (Tool) -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        for (auto& s : computeSlots())
            if (s.rect.contains (e.position)) { if (onSelect) onSelect (s.tool); return; }
    }

private:
    Tool hoverTool = (Tool) -1;
};

//==============================================================================
class ToolPopup : public juce::Component
{
public:
    std::function<void (Tool)> onSelect;
    Tool current = Tool::Pencil;
    int cat = 0;

    void show (int c, int xLeft, int yTop)
    {
        cat = c;
        const int n = (int) tools().size();
        setBounds (xLeft, yTop, 20 + n * 98 + 4, 104);
        setVisible (true); toFront (false); repaint();
    }
    std::vector<ToolInfo> tools() const { std::vector<ToolInfo> v; for (auto& t : toolInfos()) if (t.cat == cat) v.push_back (t); return v; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (1.f);
        g.setColour (juce::Colour (0xf2161a24)); g.fillRoundedRectangle (b, 12.f);
        g.setColour (Pal::teal.withAlpha (0.7f)); g.drawRoundedRectangle (b, 12.f, 1.3f);
        g.setColour (Pal::dim); g.setFont (F (11.f));
        g.drawText (T8 (categoryName (cat)) + T8 (" \xc2\xb7 OPCIONES"), 14, 6, 300, 14, juce::Justification::centredLeft, false);
        int i = 0;
        for (auto& t : tools())
        {
            const auto r = rectFor (i++);
            paintToolButton (g, t, r, t.tool == current, t.tool == hoverTool);
        }
    }
    juce::Rectangle<float> rectFor (int i) const { return juce::Rectangle<float> (10.f + (float) i * 98.f, 26.f, 94.f, 68.f); }
    void mouseMove (const juce::MouseEvent& e) override
    {
        Tool h = (Tool) -1; int i = 0;
        for (auto& t : tools()) { if (rectFor (i++).contains (e.position)) h = t.tool; }
        if (h != hoverTool) { hoverTool = h; repaint(); }
    }
    void mouseExit (const juce::MouseEvent&) override { hoverTool = (Tool) -1; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        int i = 0;
        for (auto& t : tools()) { if (rectFor (i++).contains (e.position)) { if (onSelect) onSelect (t.tool); return; } }
    }
private:
    Tool hoverTool = (Tool) -1;
};
