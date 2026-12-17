#pragma once
#include "PluginProcessor.h"
#include "UiKit.h"
#include <bitset>

inline const juce::Colour kVoiceColours[8] = {
    juce::Colour (0xfff2c94c), juce::Colour (0xffff9f68), juce::Colour (0xfff06fa0), juce::Colour (0xffa98bf5),
    juce::Colour (0xff4fe3c1), juce::Colour (0xff6fa8ff), juce::Colour (0xff9be564), juce::Colour (0xffff6b6b) };

inline juce::String signedInt (int v) { return (v > 0 ? "+" : "") + juce::String (v); }

inline juce::String intervalName (int s)
{
    const char* n = nullptr;
    switch (std::abs (s))
    {
        case 2: n = "Segunda"; break;
        case 3: n = "Tercera"; break;
        case 5: n = "Cuarta"; break;
        case 7: n = "Quinta"; break;
        case 12: n = "Octava"; break;
        default: break;
    }
    if (! n) return T8 ("Intervalo ") + signedInt (s);
    return juce::String (n) + (s > 0 ? " superior" : " inferior");
}

//==============================================================================
class VoiceCard : public juce::Component
{
public:
    VoiceCard (AfinadorProcessor& p, int slotIndex)
        : proc (p), slot (slotIndex), col (kVoiceColours[slotIndex]),
          nivel (T8 ("Nivel"), col, false, [] (double v) { const int i = (int) std::lround (v); return juce::String (i) + " dB"; }),
          pan   (T8 ("Pan"), col, true,  [] (double v) { const int i = (int) std::lround (v); return i == 0 ? juce::String ("Centro") : signedInt (i) + " %"; }),
          tune  (T8 ("Tune"), col, true, [] (double v) { return signedInt ((int) std::lround (v)) + T8 (" \xc2\xa2"); }),
          ancho (T8 ("Ancho"), col, false, [] (double v) { const int i = (int) std::lround (v); return i == 0 ? juce::String ("Mono") : juce::String (i) + " %"; })
    {
        auto& ap = proc.apvts;
        auto id = [&] (const char* n) { return AfinadorProcessor::voiceId (slot, n); };
        for (auto* k : { &nivel, &pan, &tune, &ancho }) { addAndMakeVisible (*k); k->onDragStart = [this] { proc.pushUndo(); }; }
        addAndMakeVisible (enable);
        enable.setWantsKeyboardFocus (false);
        enable.setMouseClickGrabsKeyboardFocus (false);
        aOn    = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (ap, id ("on"), enable);
        aLevel = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ap, id ("level"), nivel);
        aPan   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ap, id ("pan"), pan);
        aTune  = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ap, id ("tune"), tune);
        aWidth = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (ap, id ("width"), ancho);
        for (auto pr : { std::make_pair (&nivel, "level"), std::make_pair (&pan, "pan"), std::make_pair (&tune, "tune"), std::make_pair (&ancho, "width") })
            if (auto* par = ap.getParameter (id (pr.second)))
                pr.first->setDoubleClickReturnValue (true, par->convertFrom0to1 (par->getDefaultValue()));
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (juce::Colour (0xff202431)); g.fillRoundedRectangle (b, 12.f);
        g.setColour (Pal::border); g.drawRoundedRectangle (b, 12.f, 1.f);
        g.setColour (col.withAlpha (0.14f)); g.fillRoundedRectangle (b.withHeight (3.f).reduced (14.f, 0.f), 1.5f);

        const int semis = (int) *proc.apvts.getRawParameterValue (AfinadorProcessor::voiceId (slot, "int"));
        g.setColour (col); g.fillEllipse (13.f, 24.f, 9.f, 9.f);
        g.setColour (col.withAlpha (0.25f)); g.fillEllipse (10.f, 21.f, 15.f, 15.f);

        g.setColour (Pal::text); g.setFont (F (15.f, true));
        g.drawText (intervalName (semis), juce::Rectangle<float> (62.f, 12.f, getWidth() - 100.f, 20.f), juce::Justification::centredLeft, true);
        g.setColour (Pal::dim); g.setFont (F (11.5f));
        g.drawText (T8 ("Voz ") + juce::String (slot + 1) + T8 (" \xc2\xb7 ") + signedInt (semis) + (std::abs (semis) == 1 ? " semitono" : " semitonos"),
                    juce::Rectangle<float> (62.f, 32.f, getWidth() - 100.f, 16.f), juce::Justification::centredLeft, true);

        g.setColour (Pal::dim); g.setFont (F (20.f));
        g.drawText (T8 ("\xc3\x97"), removeRect(), juce::Justification::centred, false);
    }

    void resized() override
    {
        enable.setBounds (30, 18, 22, 22);
        const int w = 52;
        int x = 8;
        for (auto* k : { &nivel, &pan, &tune, &ancho }) { k->setBounds (x, 70, w, 100); x += (getWidth() - 16) / 4; }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (removeRect().contains (e.position))
        {
            proc.pushUndo();
            setParam (AfinadorProcessor::voiceId (slot, "exists"), 0.f);
            return;
        }
        if (e.position.y < 56.f && e.position.x > 58.f)
        {
            juce::PopupMenu m;
            const int vals[] = { 12, 7, 5, 3, 2, -2, -3, -5, -7, -12 };
            for (int v : vals) m.addItem (v + 100, intervalName (v) + " (" + signedInt (v) + ")");
            m.showMenuAsync (juce::PopupMenu::Options(), [this] (int r)
            {
                if (r <= 0) return;
                proc.pushUndo();
                setParam (AfinadorProcessor::voiceId (slot, "int"), (float) (r - 100));
            });
        }
    }

    void setParam (const juce::String& id, float plain)
    {
        if (auto* p = proc.apvts.getParameter (id))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (plain));
            p->endChangeGesture();
        }
    }

private:
    juce::Rectangle<float> removeRect() const { return { (float) getWidth() - 34.f, 10.f, 24.f, 24.f }; }

    AfinadorProcessor& proc;
    int slot;
    juce::Colour col;
    juce::ToggleButton enable;
    GlowKnob nivel, pan, tune, ancho;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> aOn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> aLevel, aPan, aTune, aWidth;
};

//==============================================================================
class HarmonizerPanel : public juce::Component
{
public:
    explicit HarmonizerPanel (AfinadorProcessor& p) : proc (p)
    {
        for (int i = 0; i < AfinadorProcessor::kMaxVoices; ++i)
        {
            cards[(size_t) i] = std::make_unique<VoiceCard> (proc, i);
            container.addChildComponent (*cards[(size_t) i]);
        }
        viewport.setViewedComponent (&container, false);
        viewport.setScrollBarsShown (false, true);
        viewport.setWantsKeyboardFocus (false);
        addAndMakeVisible (viewport);

        addAndMakeVisible (toggle);
        toggleAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "harm_on", toggle);
        toggle.onClick = [] {};

        struct Def { const char* name; int semis; };
        const Def sup[] = { { "Segunda +2", 2 }, { "Tercera +3", 3 }, { "Cuarta +5", 5 }, { "Quinta +7", 7 }, { "Octava +12", 12 } };
        const Def inf[] = { { "Segunda \xe2\x88\x92" "2", -2 }, { "Tercera \xe2\x88\x92" "3", -3 }, { "Cuarta \xe2\x88\x92" "5", -5 }, { "Quinta \xe2\x88\x92" "7", -7 }, { "Octava \xe2\x88\x92" "12", -12 } };
        for (int i = 0; i < 5; ++i) { makeAdd (sup[i].name, sup[i].semis); }
        for (int i = 0; i < 5; ++i) { makeAdd (inf[i].name, inf[i].semis); }
        refresh (true);
    }

    void refresh (bool force = false)
    {
        int mask = 0;
        for (int i = 0; i < AfinadorProcessor::kMaxVoices; ++i)
            if (proc.apvts.getRawParameterValue (AfinadorProcessor::voiceId (i, "exists"))->load() > 0.5f) mask |= (1 << i);
        if (mask == lastMask && ! force) return;
        lastMask = mask;
        int x = 0;
        for (int i = 0; i < AfinadorProcessor::kMaxVoices; ++i)
        {
            const bool ex = (mask >> i) & 1;
            cards[(size_t) i]->setVisible (ex);
            if (ex) { cards[(size_t) i]->setBounds (x, 0, cardW, cardH); x += cardW + gap; }
        }
        container.setSize (std::max (viewport.getWidth(), x), cardH);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Pal::panel); g.fillRoundedRectangle (b, 14.f);
        g.setColour (Pal::border); g.drawRoundedRectangle (b, 14.f, 1.f);

        g.setColour (Pal::teal); g.setFont (F (15.f, true));
        g.drawText ("ARMONIZADOR", 16, 14, 150, 24, juce::Justification::centredLeft, false);

        const int count = std::bitset<8> (lastMask).count();
        auto pill = juce::Rectangle<float> (142.f, 14.f, 94.f, 26.f);
        g.setColour (juce::Colour (0xff10131a)); g.fillRoundedRectangle (pill, 13.f);
        g.setColour (Pal::text); g.setFont (F (13.f, true));
        g.drawText ("Voces: " + juce::String (count) + " / 8", pill, juce::Justification::centred, false);

        g.setColour (Pal::dim); g.setFont (F (13.f));
        g.drawText (T8 ("Cada voz muestra su intervalo \xc2\xb7 Tune desafina \xc2\xb7 Ancho: 0 % = mono, m\xc3\xa1s = m\xc3\xa1s est\xc3\xa9reo"),
                    260, 14, 700, 26, juce::Justification::centredLeft, true);

        g.setColour (Pal::text); g.setFont (F (14.f, true));
        g.drawText ("Armonizador activo", getWidth() - 175, 14, 160, 26, juce::Justification::centredRight, false);

        // panel "Añadir voz"
        auto ap = addArea().toFloat();
        juce::Path dash; dash.addRoundedRectangle (ap, 10.f);
        juce::Path stroked; const float d[] = { 4.f, 4.f };
        juce::PathStrokeType (1.2f).createDashedStroke (stroked, dash, d, 2);
        g.setColour (Pal::border.brighter (0.4f)); g.fillPath (stroked);
        g.setColour (Pal::text); g.setFont (F (15.f, true));
        g.drawText (T8 ("A\xc3\xb1" "adir voz"), (int) ap.getX() + 12, (int) ap.getY() + 8, 150, 22, juce::Justification::centredLeft, false);
        g.setColour (Pal::dim); g.setFont (F (10.5f));
        g.drawText ("SUPERIORES", (int) ap.getX() + 10, (int) ap.getY() + 34, 95, 14, juce::Justification::centredLeft, false);
        g.drawText ("INFERIORES", (int) ap.getX() + 107, (int) ap.getY() + 34, 95, 14, juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        viewport.setBounds (16, 57, 948, cardH + 14);
        toggle.setBounds (getWidth() - 175 - 62, 14, 52, 26);
        const auto ap = addArea();
        for (int i = 0; i < 10; ++i)
        {
            const int col = i / 5, row = i % 5;
            addButtons[(size_t) i]->setBounds (ap.getX() + 10 + col * 97, ap.getY() + 52 + row * 30, 92, 26);
        }
        refresh (true);
    }

private:
    static constexpr int cardW = 228, cardH = 196, gap = 9;

    juce::Rectangle<int> addArea() const { return { 974, 57, 209, 210 }; }

    void makeAdd (const char* name, int semis)
    {
        auto b = std::make_unique<juce::TextButton> (T8 (name));
        b->setColour (juce::TextButton::buttonColourId, Pal::panelHi);
        b->setColour (juce::TextButton::textColourOffId, Pal::text);
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        b->onClick = [this, semis] { addVoice (semis); };
        addAndMakeVisible (*b);
        addButtons.push_back (std::move (b));
    }

    void addVoice (int semis)
    {
        for (int i = 0; i < AfinadorProcessor::kMaxVoices; ++i)
        {
            if (proc.apvts.getRawParameterValue (AfinadorProcessor::voiceId (i, "exists"))->load() > 0.5f) continue;
            proc.pushUndo();
            const float pan = (i % 2 == 0) ? -40.f : 40.f;
            set (AfinadorProcessor::voiceId (i, "int"), (float) semis);
            set (AfinadorProcessor::voiceId (i, "level"), -6.f);
            set (AfinadorProcessor::voiceId (i, "pan"), pan);
            set (AfinadorProcessor::voiceId (i, "tune"), 0.f);
            set (AfinadorProcessor::voiceId (i, "width"), 100.f);
            set (AfinadorProcessor::voiceId (i, "on"), 1.f);
            set (AfinadorProcessor::voiceId (i, "exists"), 1.f);
            refresh();
            return;
        }
    }
    void set (const juce::String& id, float plain)
    {
        if (auto* p = proc.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (plain)); p->endChangeGesture(); }
    }

    AfinadorProcessor& proc;
    std::array<std::unique_ptr<VoiceCard>, AfinadorProcessor::kMaxVoices> cards;
    juce::Component container;
    juce::Viewport viewport;
    AnimSwitch toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttach;
    std::vector<std::unique_ptr<juce::TextButton>> addButtons;
    int lastMask = -1;
};
