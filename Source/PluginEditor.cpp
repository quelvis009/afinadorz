#include "PluginEditor.h"

//==============================================================================
MainView::MainView (AfinadorProcessor& p)
    : proc (p),
      roll (p, currentTool),
      kSpeed   (T8 ("Velocidad"), juce::Colour (0xffffb547), false, [] (double v) { return juce::String ((int) std::lround (v)) + " ms"; }),
      kAmount  (T8 ("Cantidad"),  juce::Colour (0xfff5d34b), false, [] (double v) { return juce::String ((int) std::lround (v)) + " %"; }),
      kHuman   (T8 ("Humanizar"), juce::Colour (0xffff7a59), false, [] (double v) { return juce::String ((int) std::lround (v)) + " cents"; }),
      kVibrato (T8 ("Vibrato"),   juce::Colour (0xffff5fa2), false, [] (double v) { return juce::String ((int) std::lround (v)) + " %"; }),
      kFormant (T8 ("Formantes"), juce::Colour (0xff4fe3c1), true,  [] (double v) { return signedInt ((int) std::lround (v)) + " st"; }),
      kVolume  (T8 ("Volumen"),   juce::Colour (0xff6aa6ff), true,  [] (double v) { return signedInt ((int) std::lround (v)) + " dB"; }),
      harm (p)
{
    setLookAndFeel (&look);
    setSize (DW, DH);
    setWantsKeyboardFocus (true);
    addMouseListener (this, true);

    // ---- barra superior
    transferBtn.setIcon (true);
    transferBtn.setStyle (1);
    transferBtn.setBounds (617, 17, 253, 49);
    transferBtn.onClick = [this] { doTransfer(); };
    undoBtn.setBounds (882, 17, 153, 49);  undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.setBounds (1047, 17, 167, 49); redoBtn.onClick = [this] { proc.redo(); };
    abBtn.setBounds (1026, 161, 188, 48);  abBtn.onClick = [this] { proc.toggleAB(); };
    for (auto* b : { &transferBtn, &undoBtn, &redoBtn, &abBtn }) addAndMakeVisible (*b);

    // ---- herramientas
    toolbar.setBounds (18, 80, 1196, 68);
    toolbar.current = currentTool;
    toolbar.onSelect = [this] (Tool t) { setTool (t); };
    toolbar.onHoverCategory = [this] (int cat, juce::Rectangle<int> r)
    {
        hideCounter = 0;
        if (popup.isVisible() && popup.cat == cat) return;
        popup.show (cat, toolbar.getX() + std::max (4, r.getX() - 10), toolbar.getBottom() + 2);
    };
    addAndMakeVisible (toolbar);

    popup.current = currentTool;
    popup.onSelect = [this] (Tool t) { setTool (t); };
    popup.setVisible (false);

    // ---- tonalidad / escala / referencia
    auto fill = [&] (juce::ComboBox& box, const char* id)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
            box.addItemList (c->choices, 1);
        box.setWantsKeyboardFocus (false);
        box.setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (box);
    };
    fill (keyBox, "key"); fill (scaleBox, "scale"); fill (refBox, "ref");
    keyBox.setBounds (18, 178, 108, 30);
    scaleBox.setBounds (140, 178, 190, 30);
    refBox.setBounds (344, 178, 150, 30);
    aKey   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "key", keyBox);
    aScale = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "scale", scaleBox);
    aRef   = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "ref", refBox);
    for (auto* b : { &keyBox, &scaleBox, &refBox }) b->onChange = [this] { proc.pushUndo(); };

    // ---- piano roll
    roll.setBounds (18, 222, 838, 398);
    addAndMakeVisible (roll);

    // ---- perillas de corrección
    struct K { GlowKnob* k; const char* id; int x, y; };
    const K ks[] = { { &kSpeed, "speed", 874, 258 }, { &kAmount, "amount", 989, 258 }, { &kHuman, "humanize", 1104, 258 },
                     { &kVibrato, "vibrato", 874, 391 }, { &kFormant, "formant", 989, 391 }, { &kVolume, "volume", 1104, 391 } };
    for (auto& k : ks)
    {
        k.k->setBounds (k.x, k.y, 108, 112);
        addAndMakeVisible (*k.k);
        knobAttach.push_back (std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, k.id, *k.k));
        if (auto* par = proc.apvts.getParameter (k.id))
            k.k->setDoubleClickReturnValue (true, par->convertFrom0to1 (par->getDefaultValue()));
        k.k->onDragStart = [this] { proc.pushUndo(); };
    }

    // ---- armonizador
    harm.setBounds (18, 632, 1196, 286);
    addAndMakeVisible (harm);

    addChildComponent (popup);   // encima de todo
    startTimerHz (30);
}

void MainView::setTool (Tool t)
{
    currentTool = t;
    toolbar.current = t;
    popup.current = t;
    toolbar.repaint(); popup.repaint();
}

void MainView::doTransfer() { proc.arm(); }

bool MainView::handleKey (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    const int code = k.getKeyCode();
    if (mods.isCtrlDown() || mods.isCommandDown())
    {
        const int c = std::toupper (code);
        if (c == 'Z') { if (mods.isAltDown() || mods.isShiftDown()) proc.redo(); else proc.undo(); return true; }
        if (c == 'Y') { proc.redo(); return true; }
        if (c == 'T') { doTransfer(); return true; }
        if (c == 'B') { proc.toggleAB(); return true; }
        return false;
    }
    if (code == juce::KeyPress::numberPadAdd)      { setTool (Tool::ZoomIn);  return true; }
    if (code == juce::KeyPress::numberPadSubtract) { setTool (Tool::ZoomOut); return true; }
    const juce::juce_wchar ch = k.getTextCharacter();
    if (ch == '+' || ch == '=') { setTool (Tool::ZoomIn);  return true; }
    if (ch == '-' || ch == '_') { setTool (Tool::ZoomOut); return true; }
    const int up = std::toupper ((int) (ch != 0 ? ch : (juce::juce_wchar) code));
    for (auto& ti : toolInfos())
        if (std::isalpha ((unsigned char) ti.key) && ti.key == (char) up) { setTool (ti.tool); return true; }
    return false;
}

juce::String MainView::timeText() const
{
    const double s = std::max (0.0, proc.hostSeconds.load());
    const int h = (int) (s / 3600.0), m = (int) (std::fmod (s, 3600.0) / 60.0);
    const double sec = std::fmod (s, 60.0);
    const double ppq = std::max (0.0, proc.hostPpq.load());
    const int num = std::max (1, proc.tsNum.load()), den = std::max (1, proc.tsDen.load());
    const double ppqBar = 4.0 * num / den, ppqBeat = 4.0 / den;
    const int bar = (int) (ppq / ppqBar) + 1;
    const int beat = (int) (std::fmod (ppq, ppqBar) / ppqBeat) + 1;
    return juce::String::formatted ("%02d:%02d:%06.3f", h, m, sec) + T8 (" \xc2\xb7 Comp\xc3\xa1s ") + juce::String (bar) + "." + juce::String (beat)
           + T8 (" \xc2\xb7 ") + juce::String ((int) std::lround (proc.hostBpm.load())) + " BPM";
}

void MainView::timerCallback()
{
    // el menú de categoría desaparece cuando el ratón sale
    if (popup.isVisible())
    {
        if (! popup.isMouseOver (true) && ! toolbar.isMouseOver (true)) { if (++hideCounter > 8) popup.setVisible (false); }
        else hideCounter = 0;
    }

    const int v = proc.analysisVersion.load();
    if (v != seenAnalysis && proc.state.load() == AfinadorProcessor::Ready)
    {
        seenAnalysis = v;
        proc.clearHistory();
        roll.fitToNotes();
    }

    switch (proc.state.load())
    {
        case AfinadorProcessor::Armed:     transferBtn.setStyle (1); transferBtn.setSub (T8 ("Armado: reproduce en el DAW")); break;
        case AfinadorProcessor::Recording: transferBtn.setStyle (2); transferBtn.setSub (T8 ("Capturando\xe2\x80\xa6 clic para terminar")); break;
        case AfinadorProcessor::Analyzing: transferBtn.setStyle (3); transferBtn.setSub (T8 ("Analizando\xe2\x80\xa6")); break;
        case AfinadorProcessor::Ready:     transferBtn.setStyle (1); transferBtn.setSub (T8 ("Listo \xc2\xb7 clic para transferir otra vez")); break;
        default:                           transferBtn.setStyle (1); transferBtn.setSub (T8 ("Pulsa y reproduce en el DAW")); break;
    }
    abBtn.setBadge (proc.getABSlot() == 0 ? "A" : "B");
    harm.refresh();
    roll.repaint();
    repaint (242, 17, 348, 49);
}

void MainView::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg);

    g.setColour (Pal::text); g.setFont (F (28.f, true));
    g.drawText ("Afinador de voces", 18, 14, 230, 46, juce::Justification::centredLeft, false);

    // píldora de sincronización
    auto pill = juce::Rectangle<float> (242.f, 17.f, 348.f, 49.f);
    g.setColour (juce::Colour (0xff141720)); g.fillRoundedRectangle (pill, 10.f);
    g.setColour (Pal::border); g.drawRoundedRectangle (pill, 10.f, 1.f);
    const bool synced = proc.hostSynced.load();
    const bool playing = proc.hostPlaying.load();
    const float pulse = playing ? 0.6f + 0.4f * std::sin ((float) juce::Time::getMillisecondCounterHiRes() * 0.008f) : 1.f;
    g.setColour ((synced ? Pal::teal : Pal::dim).withAlpha (pulse));
    g.fillEllipse (258.f, 26.f, 7.f, 7.f);
    g.setColour (Pal::dim); g.setFont (F (11.f));
    g.drawText (synced ? "SINCRONIZADO CON EL PROYECTO" : "ESPERANDO AL DAW", 272, 22, 300, 16, juce::Justification::centredLeft, false);
    g.setColour (Pal::text); g.setFont (juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 17.f, juce::Font::bold)));
    g.drawText (timeText(), 256, 38, 330, 24, juce::Justification::centredLeft, false);

    // etiquetas de la fila de escala
    g.setColour (Pal::dim); g.setFont (F (11.f));
    g.drawText ("TONALIDAD", 20, 160, 100, 14, juce::Justification::centredLeft, false);
    g.drawText ("ESCALA", 142, 160, 100, 14, juce::Justification::centredLeft, false);
    g.drawText (T8 ("REFERENCIA"), 346, 160, 120, 14, juce::Justification::centredLeft, false);

    // panel derecho
    auto rp = juce::Rectangle<float> (868.f, 222.f, 346.f, 398.f);
    g.setColour (Pal::panel); g.fillRoundedRectangle (rp, 14.f);
    g.setColour (Pal::border); g.drawRoundedRectangle (rp.reduced (0.5f), 14.f, 1.f);
    g.setColour (Pal::teal); g.setFont (F (14.f, true));
    g.drawText (T8 ("CORRECCI\xc3\x93N"), 884, 234, 200, 20, juce::Justification::centredLeft, false);
    g.drawText ("VOZ NATURAL", 884, 367, 200, 20, juce::Justification::centredLeft, false);

    g.setColour (Pal::dim); g.setFont (F (12.5f));
    g.drawText (T8 ("Al cargar, el plugin se sincroniza con el tempo y los compases del proyecto \xc2\xb7 Pasa el cursor sobre una herramienta para ver las de su categor\xc3\xad" "a \xc2\xb7 L\xc3\xadnea punteada: voz original"),
                18, 928, DW - 36, 28, juce::Justification::centredLeft, false);
}

//==============================================================================
AfinadorEditor::AfinadorEditor (AfinadorProcessor& p)
    : juce::AudioProcessorEditor (p), view (p)
{
    addAndMakeVisible (view);
    setResizable (true, true);
    setResizeLimits (616, 484, 1848, 1452);
    getConstrainer()->setFixedAspectRatio ((double) MainView::DW / (double) MainView::DH);
    setSize (1108, 871);
    setWantsKeyboardFocus (true);
}

void AfinadorEditor::resized()
{
    const float s = (float) getWidth() / (float) MainView::DW;
    view.setTransform (juce::AffineTransform::scale (s));
    view.setBounds (0, 0, MainView::DW, MainView::DH);
}
