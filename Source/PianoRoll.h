#pragma once
#include "PluginProcessor.h"
#include "UiKit.h"

class PianoRoll : public juce::Component
{
public:
    PianoRoll (AfinadorProcessor& p, Tool& toolRef) : proc (p), tool (toolRef)
    {
        setOpaque (false);
        setWantsKeyboardFocus (false);
    }

    //==========================================================================
    void fitToNotes()
    {
        const auto notes = proc.getNotes();
        if (notes.empty()) return;
        const auto grid = proc.getGrid();
        const double sr = proc.getCaptureSampleRate();
        float lo = 1e9f, hi = -1e9f;
        double t0 = 1e9, t1 = -1e9;
        for (auto& n : notes)
        {
            const float p = effectiveTarget (n, grid);
            lo = std::min (lo, p); hi = std::max (hi, p);
            t0 = std::min (t0, (double) (proc.getCaptureOrigin() + n.start) / sr);
            t1 = std::max (t1, (double) (proc.getCaptureOrigin() + n.end) / sr);
        }
        const float gridH = (float) (getHeight() - headH);
        const float range = (hi - lo) + 5.f;
        rowH = juce::jlimit (18.f, 40.f, gridH / range);
        const float visible = gridH / rowH;
        midiTop = (hi + lo) * 0.5f - grid.offset + visible * 0.5f - 0.5f;
        const double dur = std::max (1.0, std::min (t1 - t0, 14.0));
        pps = juce::jlimit (20.0, 400.0, (double) (getWidth() - keyW) / (dur + 0.6));
        viewStartSec = t0 - 0.3;
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        const auto notes = proc.getNotes();
        const int st = proc.state.load();
        const auto grid = proc.getGrid();
        const double sr = std::max (8000.0, proc.getCaptureSampleRate());
        const double origin = (double) proc.getCaptureOrigin();
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        const float W = (float) getWidth(), H = (float) getHeight();
        const float gridH = H - headH;

        if (st == AfinadorProcessor::Ready && binsVersion != proc.analysisVersion.load()) rebuildBins();

        g.setColour (juce::Colour (0xff141720));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.f);
        g.saveState();
        {
            juce::Path clip; clip.addRoundedRectangle (getLocalBounds().toFloat(), 10.f);
            g.reduceClipRegion (clip);
        }

        // ---- filas
        const int firstRow = (int) std::floor (midiTop) + 1;
        const int lastRow = (int) std::floor (midiTop - gridH / rowH) - 1;
        for (int m = firstRow; m >= lastRow; --m)
        {
            const float y = (float) headH + (midiTop - (float) m + 0.5f) * rowH - rowH * 0.5f;
            const int pc = ((m % 12) + 12) % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            g.setColour (black ? juce::Colour (0xff10121a) : juce::Colour (0xff1a1d28));
            g.fillRect ((float) keyW, y, W - keyW, rowH);
            g.setColour (juce::Colours::white.withAlpha (pc == 0 ? 0.10f : 0.035f));
            g.drawHorizontalLine ((int) (y + rowH), (float) keyW, W);
        }

        // ---- compases
        const double bpm = std::max (20.0, proc.hostBpm.load());
        const double beatSec = 60.0 / bpm * (4.0 / std::max (1, proc.tsDen.load()));
        const double barSec = beatSec * std::max (1, proc.tsNum.load());
        const double visSec = (W - keyW) / pps;
        {
            const double t0 = viewStartSec, t1 = viewStartSec + visSec;
            if (pps * beatSec > 14.0)
                for (double t = std::floor (t0 / beatSec) * beatSec; t < t1; t += beatSec)
                {
                    const float x = xForSec (t);
                    if (x < keyW) continue;
                    g.setColour (juce::Colours::white.withAlpha (0.04f));
                    g.drawVerticalLine ((int) x, (float) headH, H);
                }
            int every = 1;
            while (pps * barSec * every < 34.0) every *= 2;
            for (double t = std::floor (t0 / barSec) * barSec; t < t1; t += barSec)
            {
                const long bar = std::lround (t / barSec) + 1;
                const float x = xForSec (t);
                if (x < keyW || (bar - 1) % every != 0) continue;
                g.setColour (juce::Colours::white.withAlpha (0.14f));
                g.drawVerticalLine ((int) x, (float) headH, H);
                g.setColour (Pal::dim); g.setFont (F (12.f));
                g.drawText (juce::String (bar), (int) x + 4, 4, 40, 16, juce::Justification::centredLeft, false);
            }
        }

        // ---- contorno original (línea punteada)
        if (st == AfinadorProcessor::Ready)
        {
            const auto& tr = proc.getTrack();
            juce::Path pth;
            const int hop = std::max (1, tr.hop);
            const int k0 = std::max (0, (int) std::floor ((viewStartSec * sr - origin) / hop) - 2);
            const int k1 = std::min ((int) tr.f0.size() - 1, (int) std::ceil (((viewStartSec + visSec) * sr - origin) / hop) + 2);
            const int stride = pps < 150.0 ? 2 : 1;
            int lastK = -100;
            for (int k = k0; k <= k1; k += stride)
            {
                const float hz = tr.f0[(size_t) k];
                if (hz <= 0.f) continue;
                const float x = xForSec (((double) k * hop + origin) / sr);
                const float y = yForPitch (hzToMidi (hz), grid.offset);
                if (k - lastK > 20 || lastK < 0) pth.startNewSubPath (x, y); else pth.lineTo (x, y);
                lastK = k;
            }
            juce::Path dashed;
            const float dashes[] = { 5.f, 5.f };
            juce::PathStrokeType (1.5f).createDashedStroke (dashed, pth, dashes, 2);
            g.setColour (juce::Colour (0xffaab6d8).withAlpha (0.75f));
            g.fillPath (dashed);
        }

        // ---- notas
        if (st == AfinadorProcessor::Ready)
        {
            const double phNow = proc.hostSeconds.load();
            const bool playing = proc.hostPlaying.load();
            int idx = 0;
            for (auto& n : notes)
            {
                ++idx;
                const auto r = noteRect (n, grid, sr, origin);
                if (r.getRight() < keyW || r.getX() > W) continue;
                const auto col = pitchColour ((r.getCentreY() - headH) / gridH);
                drawNote (g, n, r, col, now, idx, playing ? phNow : -1.0, sr, origin);
            }

            // voces del armonizador (siluetas)
            if (proc.apvts.getRawParameterValue ("harm_on")->load() > 0.5f)
            {
                static const juce::uint32 vc[8] = { 0xfff2c94c, 0xffff9f68, 0xfff06fa0, 0xffa98bf5, 0xff4fe3c1, 0xff6fa8ff, 0xff9be564, 0xffff6b6b };
                for (int v = 0; v < 8; ++v)
                {
                    if (proc.apvts.getRawParameterValue (AfinadorProcessor::voiceId (v, "exists"))->load() < 0.5f) continue;
                    if (proc.apvts.getRawParameterValue (AfinadorProcessor::voiceId (v, "on"))->load() < 0.5f) continue;
                    const float semis = proc.apvts.getRawParameterValue (AfinadorProcessor::voiceId (v, "int"))->load()
                                      + proc.apvts.getRawParameterValue (AfinadorProcessor::voiceId (v, "tune"))->load() * 0.01f;
                    g.setColour (juce::Colour (vc[v]).withAlpha (0.45f));
                    for (auto& n : notes)
                    {
                        auto r = noteRect (n, grid, sr, origin);
                        if (r.getRight() < keyW || r.getX() > W) continue;
                        r = r.translated (0.f, -semis * rowH).withHeight (std::max (6.f, r.getHeight() * 0.45f));
                        g.drawRoundedRectangle (r.withCentre ({ r.getCentreX(), yForPitch (effectiveTarget (n, grid) + semis, grid.offset) }), r.getHeight() * 0.5f, 1.2f);
                    }
                }
            }
        }
        else
        {
            juce::String msg, sub;
            if (st == AfinadorProcessor::Empty) { msg = T8 ("Pulsa Transferir y reproduce el audio en tu DAW"); sub = T8 ("El plugin captura la voz, detecta cada nota y la muestra aqu\xc3\xad"); }
            if (st == AfinadorProcessor::Armed) { msg = T8 ("Armado: dale a reproducir en el DAW"); sub = T8 ("La captura empieza sola cuando el DAW reproduce"); }
            if (st == AfinadorProcessor::Recording)
            {
                const double secs = (double) proc.liveCaptureLength() / std::max (8000.0, proc.getCaptureSampleRate());
                msg = T8 ("Capturando audio\xe2\x80\xa6 ") + juce::String (secs, 1) + " s";
                sub = T8 ("Detén el DAW (o pulsa Transferir) para analizar");
                for (int i = 0; i < 40; ++i)
                {
                    const float a = 0.5f + 0.5f * std::sin ((float) now * 6.f + (float) i * 0.5f);
                    const float x = W * 0.5f - 200.f + (float) i * 10.f, h = 8.f + 40.f * a * (0.4f + 0.6f * std::sin ((float) i * 0.23f + 1.f) * std::sin ((float) i * 0.23f + 1.f));
                    g.setColour (pitchColour ((float) i / 40.f).withAlpha (0.8f));
                    g.fillRoundedRectangle (x, H * 0.5f - 70.f - h * 0.5f, 5.f, h, 2.5f);
                }
            }
            if (st == AfinadorProcessor::Analyzing) { msg = T8 ("Analizando afinaci\xc3\xb3n\xe2\x80\xa6"); sub = T8 ("Un momento"); }
            g.setColour (Pal::text); g.setFont (F (18.f, true));
            g.drawText (msg, getLocalBounds().withTrimmedTop (headH), juce::Justification::centred, false);
            g.setColour (Pal::dim); g.setFont (F (13.f));
            g.drawText (sub, getLocalBounds().withTrimmedTop (headH + 40), juce::Justification::centred, false);
        }

        // ---- cabezal de reproducción
        if (proc.hostSynced.load())
        {
            const float x = xForSec (proc.hostSeconds.load());
            if (x >= keyW && x <= W)
            {
                g.setColour (Pal::yellow.withAlpha (0.12f)); g.fillRect (x - 4.f, (float) headH, 8.f, gridH);
                g.setColour (Pal::yellow); g.fillRect (x - 1.f, (float) headH, 2.f, gridH);
            }
        }

        // ---- cabecera de compases (encima) y teclado
        g.setColour (juce::Colour (0xff10121a).withAlpha (0.0f));
        drawKeys (g, firstRow, lastRow, H);

        if (overlay.isNotEmpty())
        {
            const auto r = juce::Rectangle<float> (150.f, 24.f).withPosition (juce::jlimit (4.f, W - 154.f, overlayPos.x + 14.f), juce::jlimit ((float) headH + 2.f, H - 28.f, overlayPos.y - 30.f));
            g.setColour (juce::Colour (0xf0090b10)); g.fillRoundedRectangle (r, 6.f);
            g.setColour (Pal::teal); g.drawRoundedRectangle (r, 6.f, 1.f);
            g.setColour (Pal::text); g.setFont (F (13.f, true));
            g.drawText (overlay, r, juce::Justification::centred, false);
        }
        g.restoreState();
        g.setColour (Pal::border);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10.f, 1.f);
    }

    //==========================================================================
    void mouseMove (const juce::MouseEvent&) override
    {
        switch (tool)
        {
            case Tool::Hand: setMouseCursor (juce::MouseCursor::DraggingHandCursor); break;
            case Tool::Pencil: case Tool::Cut: setMouseCursor (juce::MouseCursor::CrosshairCursor); break;
            case Tool::Time: case Tool::Shift: setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); break;
            case Tool::Select: case Tool::ZoomIn: case Tool::ZoomOut: case Tool::Erase: case Tool::Join: setMouseCursor (juce::MouseCursor::PointingHandCursor); break;
            default: setMouseCursor (juce::MouseCursor::UpDownResizeCursor); break;
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        mode = Mode::None; overlay = {};
        downPos = e.position; downStart = viewStartSec; downTop = midiTop;
        dragTool = tool;

        if (tool == Tool::Hand) { mode = Mode::Pan; return; }
        if (tool == Tool::ZoomIn)  { zoomAround (e.position, 1.4f); return; }
        if (tool == Tool::ZoomOut) { zoomAround (e.position, 1.f / 1.4f); return; }
        if (proc.state.load() != AfinadorProcessor::Ready) return;

        auto notes = proc.getNotes();
        const auto grid = proc.getGrid();
        const double sr = std::max (8000.0, proc.getCaptureSampleRate());
        const double origin = (double) proc.getCaptureOrigin();

        const int hit = (tool == Tool::Pencil) ? hitByTime (notes, e.position.x, grid, sr, origin)
                                                : hitNote (notes, e.position, grid, sr, origin);
        if (hit < 0)
        {
            if (tool == Tool::Select)
                proc.editNotes ([] (std::vector<Note>& v) { for (auto& n : v) n.selected = false; }, false);
            return;
        }
        if (tool == Tool::Select && e.mods.isShiftDown())
        {
            proc.editNotes ([hit] (std::vector<Note>& v) { v[(size_t) hit].selected = ! v[(size_t) hit].selected; }, false);
            return;
        }
        if (! notes[(size_t) hit].selected)
            proc.editNotes ([hit] (std::vector<Note>& v) { for (auto& n : v) n.selected = false; v[(size_t) hit].selected = true; }, false);

        notes = proc.getNotes();
        dragIdx.clear(); dragOrig.clear();
        const bool single = (tool == Tool::Cut || tool == Tool::Join);
        for (int i = 0; i < (int) notes.size(); ++i)
            if (notes[(size_t) i].selected && ! single) { dragIdx.push_back (i); dragOrig.push_back (notes[(size_t) i]); }
        if (dragIdx.empty()) { dragIdx.push_back (hit); dragOrig.push_back (notes[(size_t) hit]); }
        const auto hitR = noteRect (notes[(size_t) hit], grid, sr, origin);
        fadeLeft = e.position.x < hitR.getCentreX();
        origWidthPx = std::max (20.f, hitR.getWidth());

        switch (tool)
        {
            case Tool::Erase:
                proc.pushUndo();
                proc.editNotes ([this] (std::vector<Note>& v) { for (int i : dragIdx) resetNote (v[(size_t) i]); });
                return;
            case Tool::Straighten:
                proc.pushUndo();
                proc.editNotes ([this] (std::vector<Note>& v) { for (int i : dragIdx) { v[(size_t) i].pitchMod = 0.f; v[(size_t) i].drift = 0.f; v[(size_t) i].vibrato = 0.f; } });
                return;
            case Tool::Cut:
            {
                proc.pushUndo();
                const double tClick = secForX (e.position.x);
                proc.editNotes ([&] (std::vector<Note>& v)
                {
                    Note a = v[(size_t) hit];
                    const double t0 = (origin + (double) a.start + (double) a.shift) / sr;
                    const int64_t split = a.start + (int64_t) ((tClick - t0) * sr / (double) a.stretch);
                    const int64_t margin = (int64_t) (0.03 * sr);
                    if (split < a.start + margin || split > a.end - margin) return;
                    Note b = a;
                    const int64_t lenA = split - a.start;
                    a.end = split; b.start = split;
                    b.shift = a.shift + (int64_t) ((double) lenA * ((double) a.stretch - 1.0));
                    recomputeMedian (a, proc.getTrack()); recomputeMedian (b, proc.getTrack());
                    a.selected = false; b.selected = true;
                    v[(size_t) hit] = a; v.insert (v.begin() + hit + 1, b);
                });
                return;
            }
            case Tool::Join:
            {
                proc.pushUndo();
                proc.editNotes ([&] (std::vector<Note>& v)
                {
                    const size_t i = (size_t) hit;
                    if (i + 1 >= v.size()) return;
                    if ((double) (v[i + 1].start - v[i].end) > 0.25 * sr) return;
                    Note m = v[i];
                    m.end = v[i + 1].end;
                    if (! m.manualPitch && v[i + 1].manualPitch) { m.manualPitch = true; m.targetMidi = v[i + 1].targetMidi; }
                    m.stretch = 1.f; m.shift = 0;
                    recomputeMedian (m, proc.getTrack());
                    m.selected = true;
                    v[i] = m; v.erase (v.begin() + (long) i + 1);
                });
                return;
            }
            case Tool::Select:  mode = Mode::PitchSnap; break;
            case Tool::Pitch:   mode = Mode::PitchFree; break;
            case Tool::Pencil:  mode = Mode::Pencil; break;
            case Tool::Time:    mode = Mode::Stretch; break;
            case Tool::Shift:   mode = Mode::Shift; break;
            default:            mode = Mode::Value; break;
        }
        if (mode != Mode::None) proc.pushUndo();
        if (mode == Mode::Pencil) mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float dx = e.position.x - downPos.x, dy = e.position.y - downPos.y;
        overlayPos = e.position;
        if (mode == Mode::Pan)
        {
            viewStartSec = std::max (-1.0, downStart - (double) dx / pps);
            midiTop = downTop + dy / rowH;
            repaint(); return;
        }
        if (mode == Mode::None) return;

        const auto grid = proc.getGrid();
        const double sr = std::max (8000.0, proc.getCaptureSampleRate());
        const double origin = (double) proc.getCaptureOrigin();

        if (mode == Mode::Pencil)
        {
            const float row = std::round (midiTop + 0.5f - (e.position.y - (float) headH) / rowH);
            const float pitch = row + grid.offset;
            const auto notes = proc.getNotes();
            const int h = hitByTime (notes, e.position.x, grid, sr, origin);
            if (h >= 0)
                proc.editNotes ([&] (std::vector<Note>& v) { v[(size_t) h].manualPitch = true; v[(size_t) h].targetMidi = pitch; });
            overlay = pitchLabel (pitch, grid.offset);
            repaint(); return;
        }

        proc.editNotes ([&] (std::vector<Note>& v)
        {
            for (size_t k = 0; k < dragIdx.size(); ++k)
            {
                if (dragIdx[k] >= (int) v.size()) continue;
                Note& n = v[(size_t) dragIdx[k]];
                const Note& o = dragOrig[k];
                switch (mode)
                {
                    case Mode::PitchSnap: case Mode::PitchFree:
                    {
                        float delta = -dy / rowH;
                        if (mode == Mode::PitchSnap) delta = std::round (delta);
                        n.manualPitch = true;
                        n.targetMidi = effectiveTarget (o, grid) + delta;
                        if (k == 0) overlay = pitchLabel (n.targetMidi, grid.offset);
                        break;
                    }
                    case Mode::Stretch:
                        n.stretch = juce::jlimit (0.5f, 2.f, o.stretch * (1.f + dx / origWidthPx));
                        if (k == 0) overlay = T8 ("Tiempo ") + juce::String ((int) std::round (n.stretch * 100.f)) + " %";
                        break;
                    case Mode::Shift:
                        n.shift = juce::jlimit<int64_t> ((int64_t) (-sr), (int64_t) sr, o.shift + (int64_t) ((double) dx / pps * sr));
                        if (k == 0) overlay = T8 ("Desplaz. ") + juce::String ((double) n.shift / sr * 1000.0, 0) + " ms";
                        break;
                    default:
                    {
                        const float up = -dy / 150.f;
                        switch (dragTool)
                        {
                            case Tool::PitchMod: n.pitchMod = juce::jlimit (0.f, 2.f, o.pitchMod + up); if (k == 0) overlay = T8 ("Modulaci\xc3\xb3n ") + juce::String ((int) std::round (n.pitchMod * 100.f)) + " %"; break;
                            case Tool::Drift:    n.drift = juce::jlimit (0.f, 2.f, o.drift + up);       if (k == 0) overlay = T8 ("Fluctuaci\xc3\xb3n ") + juce::String ((int) std::round (n.drift * 100.f)) + " %"; break;
                            case Tool::Smooth:   n.smooth = juce::jlimit (0.f, 1.f, o.smooth + up);     if (k == 0) overlay = T8 ("Suavizado ") + juce::String ((int) std::round (n.smooth * 100.f)) + " %"; break;
                            case Tool::Vibrato:  n.vibrato = juce::jlimit (0.f, 2.f, o.vibrato + up);   if (k == 0) overlay = "Vibrato " + juce::String ((int) std::round (n.vibrato * 100.f)) + " %"; break;
                            case Tool::Formant:  n.formant = juce::jlimit (-12.f, 12.f, o.formant + up * 12.f); if (k == 0) overlay = "Formantes " + juce::String (n.formant, 1) + " st"; break;
                            case Tool::Amp:      n.gainDb = juce::jlimit (-24.f, 12.f, o.gainDb + up * 12.f);   if (k == 0) overlay = "Amplitud " + juce::String (n.gainDb, 1) + " dB"; break;
                            case Tool::Fade:
                                if (fadeLeft) n.fadeIn = juce::jlimit (0.f, 600.f, o.fadeIn + up * 300.f);
                                else n.fadeOut = juce::jlimit (0.f, 600.f, o.fadeOut + up * 300.f);
                                if (k == 0) overlay = T8 ("Fundido ") + juce::String ((int) (fadeLeft ? n.fadeIn : n.fadeOut)) + " ms";
                                break;
                            default: break;
                        }
                    }
                }
            }
        });
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override { overlay = {}; mode = Mode::None; repaint(); }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (proc.state.load() != AfinadorProcessor::Ready) return;
        const auto notes = proc.getNotes();
        const auto grid = proc.getGrid();
        const int h = hitNote (notes, e.position, grid, proc.getCaptureSampleRate(), (double) proc.getCaptureOrigin());
        if (h < 0) return;
        proc.pushUndo();
        const Tool t = tool;
        proc.editNotes ([&] (std::vector<Note>& v)
        {
            Note& n = v[(size_t) h];
            switch (t)
            {
                case Tool::Select: case Tool::Pitch: n.manualPitch = false; n.targetMidi = n.medianMidi; break;
                case Tool::PitchMod: n.pitchMod = 1.f; break;
                case Tool::Drift: n.drift = 1.f; break;
                case Tool::Smooth: n.smooth = 0.f; break;
                case Tool::Vibrato: n.vibrato = 1.f; break;
                case Tool::Formant: n.formant = 0.f; break;
                case Tool::Amp: n.gainDb = 0.f; break;
                case Tool::Fade: n.fadeIn = n.fadeOut = 0.f; break;
                case Tool::Time: n.stretch = 1.f; break;
                case Tool::Shift: n.shift = 0; break;
                default: break;
            }
        });
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (e.mods.isCtrlDown() || e.mods.isCommandDown()) { zoomAround (e.position, w.deltaY > 0 ? 1.15f : 1.f / 1.15f); return; }
        if (e.mods.isShiftDown()) { midiTop += w.deltaY * 4.f; repaint(); return; }
        const double vis = (getWidth() - keyW) / pps;
        viewStartSec = std::max (-1.0, viewStartSec - (double) (w.deltaY + w.deltaX) * vis * 0.2);
        repaint();
    }

    void resized() override {}

private:
    enum class Mode { None, Pan, PitchSnap, PitchFree, Pencil, Stretch, Shift, Value };

    static constexpr int keyW = 62, headH = 26;

    AfinadorProcessor& proc;
    Tool& tool;
    Tool dragTool = Tool::Select;
    Mode mode = Mode::None;
    double viewStartSec = 0.0, pps = 80.0, downStart = 0.0;
    float midiTop = 71.5f, rowH = 31.f, downTop = 0.f;
    juce::Point<float> downPos, overlayPos;
    std::vector<int> dragIdx;
    std::vector<Note> dragOrig;
    bool fadeLeft = true;
    float origWidthPx = 100.f;
    juce::String overlay;

    std::vector<float> bins;
    float binMax = 1e-6f;
    int binsVersion = -1;
    static constexpr int binSize = 256;

    //==========================================================================
    float xForSec (double s) const { return (float) keyW + (float) ((s - viewStartSec) * pps); }
    double secForX (float x) const { return viewStartSec + (double) (x - (float) keyW) / pps; }
    float yForPitch (float pitch440, float offset) const { return (float) headH + (midiTop - (pitch440 - offset) + 0.5f) * rowH; }

    static juce::Colour pitchColour (float t)
    {
        static const juce::Colour stops[] = { juce::Colour (0xfff5d26b), juce::Colour (0xffffb066), juce::Colour (0xfff59a8b),
                                              juce::Colour (0xfff08fb0), juce::Colour (0xffb79cff) };
        const float f = juce::jlimit (0.f, 1.f, t) * 4.f;
        const int i = juce::jlimit (0, 3, (int) f);
        return stops[i].interpolatedWith (stops[i + 1], f - (float) i);
    }

    juce::Rectangle<float> noteRect (const Note& n, const GridSettings& grid, double sr, double origin) const
    {
        const double t0 = (origin + (double) n.start + (double) n.shift) / sr;
        const double t1 = t0 + (double) (n.end - n.start) * (double) n.stretch / sr;
        const float x0 = xForSec (t0), x1 = xForSec (t1);
        const float h = std::max (10.f, rowH * 0.64f);
        const float yc = yForPitch (effectiveTarget (n, grid), grid.offset);
        return { x0, yc - h * 0.5f, std::max (6.f, x1 - x0), h };
    }

    int hitNote (const std::vector<Note>& notes, juce::Point<float> p, const GridSettings& grid, double sr, double origin) const
    {
        for (int i = (int) notes.size() - 1; i >= 0; --i)
            if (noteRect (notes[(size_t) i], grid, sr, origin).expanded (2.f, 4.f).contains (p)) return i;
        return -1;
    }
    int hitByTime (const std::vector<Note>& notes, float x, const GridSettings& grid, double sr, double origin) const
    {
        for (int i = (int) notes.size() - 1; i >= 0; --i)
        {
            const auto r = noteRect (notes[(size_t) i], grid, sr, origin);
            if (x >= r.getX() && x <= r.getRight()) return i;
        }
        return -1;
    }

    static void resetNote (Note& n)
    {
        n.manualPitch = false; n.targetMidi = n.medianMidi; n.pitchMod = 1.f; n.drift = 1.f; n.vibrato = 1.f;
        n.smooth = 0.f; n.formant = 0.f; n.gainDb = 0.f; n.fadeIn = n.fadeOut = 0.f; n.stretch = 1.f; n.shift = 0;
    }

    juce::String pitchLabel (float pitch440, float offset) const
    {
        const float m = pitch440 - offset;
        const int r = (int) std::lround (m);
        const int cents = (int) std::lround ((m - (float) r) * 100.f);
        auto s = juce::String (keyNames()[((r % 12) + 12) % 12]) + juce::String (r / 12 - 1);
        if (cents != 0) s += juce::String::formatted (" %+d c", cents);
        return s;
    }

    void zoomAround (juce::Point<float> p, float f)
    {
        const double s = secForX (p.x);
        pps = juce::jlimit (10.0, 1500.0, pps * (double) f);
        viewStartSec = s - (double) (p.x - (float) keyW) / pps;
        const float rowAt = midiTop + 0.5f - (p.y - (float) headH) / rowH;
        rowH = juce::jlimit (14.f, 64.f, rowH * std::sqrt (f));
        midiTop = rowAt - 0.5f + (p.y - (float) headH) / rowH;
        repaint();
    }

    void rebuildBins()
    {
        binsVersion = proc.analysisVersion.load();
        const int64_t len = proc.getCaptureLength();
        const float* x = proc.getCapture();
        const int64_t nb = len / binSize + 1;
        bins.assign ((size_t) nb, 0.f);
        binMax = 1e-6f;
        for (int64_t b = 0; b < nb; ++b)
        {
            double e = 0.0; int c = 0;
            for (int j = 0; j < binSize; ++j) { const int64_t i = b * binSize + j; if (i < len) { e += (double) x[i] * x[i]; ++c; } }
            bins[(size_t) b] = c ? (float) std::sqrt (e / c) : 0.f;
            binMax = std::max (binMax, bins[(size_t) b]);
        }
    }

    float ampAt (int64_t sample) const
    {
        const int64_t b = sample / binSize;
        float a = 0.f; int c = 0;
        for (int64_t q = b - 1; q <= b + 1; ++q)
            if (q >= 0 && q < (int64_t) bins.size()) { a += bins[(size_t) q]; ++c; }
        if (! c) return 0.f;
        return std::pow (juce::jlimit (0.f, 1.f, a / (float) c / binMax), 0.55f);
    }

    void drawNote (juce::Graphics& g, const Note& n, juce::Rectangle<float> r, juce::Colour col, double now, int idx,
                   double playheadSec, double sr, double origin) const
    {
        const float pulse = 0.5f + 0.5f * std::sin ((float) now * 2.2f + (float) idx);
        const float rad = r.getHeight() * 0.5f;

        // resplandor
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (col.withAlpha ((0.035f + 0.025f * pulse + (n.selected ? 0.03f : 0.f)) * (5.f - (float) i) * 0.5f));
            g.fillRoundedRectangle (r.expanded ((float) i * 3.2f), rad + (float) i * 3.2f);
        }
        juce::Path blob; blob.addRoundedRectangle (r, rad);
        g.setGradientFill (juce::ColourGradient (col.brighter (0.15f).withAlpha (0.42f), r.getX(), r.getY(),
                                                 col.darker (0.4f).withAlpha (0.30f), r.getX(), r.getBottom(), false));
        g.fillPath (blob);
        g.setColour (col.withAlpha (0.65f));
        g.strokePath (blob, juce::PathStrokeType (1.3f));

        g.saveState();
        g.reduceClipRegion (blob);

        // onda suave en espejo con ondulación animada
        const float yc = r.getCentreY();
        const float maxH = r.getHeight() * 0.47f;
        juce::Path top, bottom;
        bool first = true;
        const float x0 = r.getX() + 3.f, x1 = r.getRight() - 3.f;
        const float step = 2.f;
        const int64_t len = n.end - n.start;
        std::vector<float> hs;
        for (float x = x0; x <= x1; x += step)
        {
            const float u = (x - r.getX()) / std::max (1.f, r.getWidth());
            const int64_t s = n.start + (int64_t) (u * (float) len);
            const float a = ampAt (s);
            const float ripple = 1.f + 0.10f * std::sin ((float) now * 4.f + x * 0.17f + (float) idx);
            const float edge = std::min (1.f, std::min (x - x0, x1 - x) / 10.f);
            hs.push_back (std::max (0.6f, a * ripple * maxH * edge));
        }
        juce::Path wf;
        int i = 0;
        for (float x = x0; x <= x1; x += step, ++i)
        {
            if (first) { wf.startNewSubPath (x, yc - hs[(size_t) i]); first = false; }
            else wf.lineTo (x, yc - hs[(size_t) i]);
        }
        i = (int) hs.size() - 1;
        for (float x = x1 - std::fmod (x1 - x0, step); i >= 0; x -= step, --i)
            wf.lineTo (x, yc + hs[(size_t) i]);
        wf.closeSubPath();

        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.92f), 0.f, r.getY(),
                                                 col.brighter (0.5f).withAlpha (0.80f), 0.f, yc, true));
        g.setGradientFill (juce::ColourGradient (col.brighter (0.75f).withAlpha (0.95f), 0.f, yc - maxH,
                                                 col.withAlpha (0.78f), 0.f, yc + maxH, false));
        g.fillPath (wf);
        g.setColour (juce::Colours::white.withAlpha (0.35f + 0.2f * pulse));
        g.drawLine (x0, yc, x1, yc, 1.f);

        // barrido luminoso
        const float sweepX = r.getX() + std::fmod ((float) now * 70.f + (float) idx * 37.f, std::max (30.f, r.getWidth() + 40.f)) - 20.f;
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.f), sweepX - 18.f, 0.f,
                                                 juce::Colours::white.withAlpha (0.22f), sweepX, 0.f, false));
        g.fillRect (sweepX - 18.f, r.getY(), 18.f, r.getHeight());

        // parte ya reproducida, más brillante
        if (playheadSec >= 0.0)
        {
            const float px = xForSec (playheadSec);
            if (px > r.getX())
            {
                g.saveState();
                g.reduceClipRegion (juce::Rectangle<int> ((int) r.getX(), (int) r.getY(), (int) std::min (px - r.getX(), r.getWidth()) + 1, (int) r.getHeight() + 1));
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.fillPath (wf);
                g.restoreState();
            }
        }
        g.restoreState();

        if (n.selected)
        {
            g.setColour (juce::Colours::white.withAlpha (0.9f));
            juce::Path dashed; const float d[] = { 4.f, 3.f };
            juce::PathStrokeType (1.4f).createDashedStroke (dashed, blob, d, 2);
            g.fillPath (dashed);
        }
        (void) sr; (void) origin;
    }

    void drawKeys (juce::Graphics& g, int firstRow, int lastRow, float H)
    {
        g.saveState();
        g.reduceClipRegion (juce::Rectangle<int> (0, headH, keyW, (int) H - headH));
        g.setColour (juce::Colour (0xff0b0d12));
        g.fillRect (0, 0, keyW, (int) H);
        for (int m = firstRow; m >= lastRow; --m)
        {
            const float y = (float) headH + (midiTop - (float) m + 0.5f) * rowH - rowH * 0.5f;
            const int pc = ((m % 12) + 12) % 12;
            const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            auto r = juce::Rectangle<float> (0.f, y + 0.5f, (float) keyW - 1.f, rowH - 1.f);
            g.setColour (black ? juce::Colour (0xff1b1d27) : juce::Colour (0xffeef0f5));
            g.fillRect (r);
            g.setColour (black ? juce::Colour (0xffb8bdcc) : juce::Colour (0xff22252f));
            g.setFont (F (12.f, true));
            g.drawText (juce::String (keyNames()[pc]) + juce::String (m / 12 - 1), r.withTrimmedLeft (8.f), juce::Justification::centredLeft, false);
        }
        g.restoreState();
        g.setColour (juce::Colour (0xff141720));
        g.fillRect (0, 0, keyW, headH);
    }
};
