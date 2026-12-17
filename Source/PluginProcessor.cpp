#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr int64_t kMaxCaptureSeconds = 6 * 60;

    struct VoiceDefault { bool exists; int interval; float level, pan, tune, width; };
    const VoiceDefault kVoiceDefaults[8] = {
        { true,   3, -4.f, -30.f,  6.f, 140.f },
        { true,   7, -6.f,  30.f, -4.f, 100.f },
        { true, -12, -8.f,   0.f,  9.f,  40.f },
        { true,  -3, -7.f,  60.f, -7.f,   0.f },
        { false,  5, -6.f, -50.f,  3.f, 100.f },
        { false, -5, -6.f,  50.f, -3.f, 100.f },
        { false,  2, -8.f, -20.f,  5.f, 100.f },
        { false, 12, -9.f,  20.f, -5.f, 100.f } };
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout AfinadorProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pid = [] (const String& s) { return ParameterID { s, 1 }; };

    l.add (std::make_unique<AudioParameterFloat> (pid ("speed"), "Velocidad", NormalisableRange<float> (0.f, 400.f, 1.f, 0.45f), 25.f));
    l.add (std::make_unique<AudioParameterFloat> (pid ("amount"), "Cantidad", NormalisableRange<float> (0.f, 100.f, 1.f), 85.f));
    l.add (std::make_unique<AudioParameterFloat> (pid ("humanize"), "Humanizar", NormalisableRange<float> (0.f, 50.f, 1.f), 12.f));
    l.add (std::make_unique<AudioParameterFloat> (pid ("vibrato"), "Vibrato", NormalisableRange<float> (0.f, 200.f, 1.f), 100.f));
    l.add (std::make_unique<AudioParameterFloat> (pid ("formant"), "Formantes", NormalisableRange<float> (-12.f, 12.f, 0.1f), 0.f));
    l.add (std::make_unique<AudioParameterFloat> (pid ("volume"), "Volumen", NormalisableRange<float> (-12.f, 12.f, 0.1f), 0.f));

    StringArray keys, scs, refs;
    for (int i = 0; i < 12; ++i) keys.add (keyNames()[i]);
    for (auto& s : scaleDefs()) scs.add (String::fromUTF8 (s.name));
    for (int i = 0; i < kNumRefs; ++i) refs.add ("A4 = " + String ((int) refFrequencies()[i]) + " Hz");
    l.add (std::make_unique<AudioParameterChoice> (pid ("key"), "Tonalidad", keys, 0));
    l.add (std::make_unique<AudioParameterChoice> (pid ("scale"), "Escala", scs, 0));
    l.add (std::make_unique<AudioParameterChoice> (pid ("ref"), "Referencia", refs, 5));
    l.add (std::make_unique<AudioParameterBool> (pid ("harm_on"), "Armonizador activo", true));

    for (int i = 0; i < kMaxVoices; ++i)
    {
        const auto& d = kVoiceDefaults[i];
        const String n = "Voz " + String (i + 1) + " ";
        l.add (std::make_unique<AudioParameterBool> (pid (voiceId (i, "exists")), n + "existe", d.exists));
        l.add (std::make_unique<AudioParameterBool> (pid (voiceId (i, "on")), n + "activa", true));
        l.add (std::make_unique<AudioParameterInt> (pid (voiceId (i, "int")), n + "intervalo", -12, 12, d.interval));
        l.add (std::make_unique<AudioParameterFloat> (pid (voiceId (i, "level")), n + "nivel", NormalisableRange<float> (-24.f, 6.f, 0.1f), d.level));
        l.add (std::make_unique<AudioParameterFloat> (pid (voiceId (i, "pan")), n + "pan", NormalisableRange<float> (-100.f, 100.f, 1.f), d.pan));
        l.add (std::make_unique<AudioParameterFloat> (pid (voiceId (i, "tune")), n + "tune", NormalisableRange<float> (-50.f, 50.f, 1.f), d.tune));
        l.add (std::make_unique<AudioParameterFloat> (pid (voiceId (i, "width")), n + "ancho", NormalisableRange<float> (0.f, 200.f, 1.f), d.width));
    }
    return l;
}

//==============================================================================
AfinadorProcessor::AfinadorProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout()),
      worker (*this)
{
    for (auto* id : { "speed", "amount", "humanize", "vibrato", "formant", "key", "scale", "ref" })
        apvts.addParameterListener (id, this);
    for (int i = 0; i < kMaxVoices; ++i)
        for (auto* n : { "exists", "int", "tune" })
            apvts.addParameterListener (voiceId (i, n), this);

    worker.startThread();
}

AfinadorProcessor::~AfinadorProcessor()
{
    abortRender = true;
    worker.signalThreadShouldExit();
    workerEvent.signal();
    worker.stopThread (10000);
}

juce::AudioProcessorEditor* AfinadorProcessor::createEditor() { return new AfinadorEditor (*this); }

bool AfinadorProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::mono() || o == juce::AudioChannelSet::stereo()) && o == l.getMainInputChannelSet();
}

void AfinadorProcessor::prepareToPlay (double sr, int)
{
    sampleRateNow = sr;
    for (auto& v : vdsp) { v.dl.assign (8192, 0.f); v.wp = 0; v.en = v.gL = v.gR = v.wid = 0.f; }
}

GridSettings AfinadorProcessor::getGrid() const
{
    GridSettings g;
    g.key = (int) *apvts.getRawParameterValue ("key");
    g.scale = (int) *apvts.getRawParameterValue ("scale");
    const int r = juce::jlimit (0, kNumRefs - 1, (int) *apvts.getRawParameterValue ("ref"));
    g.offset = 12.f * std::log2 (refFrequencies()[r] / 440.f);
    return g;
}

//==============================================================================
void AfinadorProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buf.getNumSamples();
    const int nCh = buf.getNumChannels();
    float* L = buf.getWritePointer (0);
    float* R = nCh > 1 ? buf.getWritePointer (1) : nullptr;

    // ---- información del anfitrión
    bool playing = false, posKnown = false;
    int64_t pos = 0;
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
        {
            playing = p->getIsPlaying();
            if (auto t = p->getTimeInSamples()) { pos = *t; posKnown = true; }
            if (auto b = p->getBpm()) hostBpm = *b;
            if (auto q = p->getPpqPosition()) hostPpq = *q;
            if (auto ts = p->getTimeSignature()) { tsNum = ts->numerator; tsDen = ts->denominator; }
            if (posKnown) hostSeconds = (double) pos / sampleRateNow;
            else if (auto s = p->getTimeInSeconds()) hostSeconds = *s;
            hostSynced = true;
        }
    if (! posKnown)
    {
        if (playing && ! wasPlaying) fallbackPos = 0;
        pos = fallbackPos;
        if (playing) fallbackPos += n;
    }
    wasPlaying = playing;
    hostPlaying = playing;

    int st = state.load();

    // ---- captura
    if (st == Armed && playing)
    {
        captureOrigin = pos;
        capSampleRate = sampleRateNow;
        capLenA = 0;
        state = Recording;
        st = Recording;
    }
    if (st == Recording)
    {
        if (! playing)
        {
            int expected = Recording;
            if (state.compare_exchange_strong (expected, Analyzing)) analysisRequested = true;
        }
        else
        {
            int64_t maxIdx = capLenA.load();
            for (int i = 0; i < n; ++i)
            {
                const int64_t idx = pos + i - captureOrigin;
                if (idx < 0 || idx >= (int64_t) capture.size()) continue;
                capture[(size_t) idx] = R ? 0.5f * (L[i] + R[i]) : L[i];
                maxIdx = std::max (maxIdx, idx + 1);
            }
            capLenA = maxIdx;
        }
        return;   // durante la captura el audio pasa sin cambios
    }

    // ---- reproducción del audio corregido
    if (st != Ready || ! playing) return;

    juce::SpinLock::ScopedTryLockType tl (swapLock);
    if (! tl.isLocked() || rendered.main.empty()) return;

    const int64_t mainLen = (int64_t) rendered.main.size();
    const float vol = std::pow (10.f, apvts.getRawParameterValue ("volume")->load() / 20.f);
    const bool harm = apvts.getRawParameterValue ("harm_on")->load() > 0.5f;

    float tL[kMaxVoices], tR[kMaxVoices], tW[kMaxVoices], tEn[kMaxVoices];
    for (int v = 0; v < kMaxVoices; ++v)
    {
        const bool ex = apvts.getRawParameterValue (voiceId (v, "exists"))->load() > 0.5f;
        const bool on = apvts.getRawParameterValue (voiceId (v, "on"))->load() > 0.5f;
        const bool has = ! rendered.voice[(size_t) v].empty();
        tEn[v] = (harm && ex && on && has) ? 1.f : 0.f;
        const float lvl = std::pow (10.f, apvts.getRawParameterValue (voiceId (v, "level"))->load() / 20.f);
        const float pan = apvts.getRawParameterValue (voiceId (v, "pan"))->load() * 0.01f;
        const float ang = (pan + 1.f) * juce::MathConstants<float>::pi * 0.25f;
        tL[v] = lvl * std::cos (ang);
        tR[v] = lvl * std::sin (ang);
        tW[v] = apvts.getRawParameterValue (voiceId (v, "width"))->load() * 0.01f;
    }

    const int delaySamples = juce::jlimit (8, 4000, (int) (0.012 * sampleRateNow));
    for (int i = 0; i < n; ++i)
    {
        const int64_t idx = pos + i - captureOrigin;
        if (idx < 0 || idx >= mainLen) continue;
        const float m = rendered.main[(size_t) idx];
        float sL = m, sR = m;

        for (int v = 0; v < kMaxVoices; ++v)
        {
            auto& vd = vdsp[(size_t) v];
            if (vd.dl.empty()) continue;
            vd.gL += (tL[v] - vd.gL) * 0.002f;
            vd.gR += (tR[v] - vd.gR) * 0.002f;
            vd.wid += (tW[v] - vd.wid) * 0.002f;
            vd.en += (tEn[v] - vd.en) * 0.002f;
            const auto& vb = rendered.voice[(size_t) v];
            if (vb.empty()) continue;
            const float x = vb[(size_t) idx];
            const int mask = (int) vd.dl.size() - 1;
            vd.dl[(size_t) (vd.wp & mask)] = x;
            const float d = vd.dl[(size_t) ((vd.wp - delaySamples) & mask)];
            ++vd.wp;
            if (vd.en < 1e-4f) continue;
            const float nrm = 1.f / std::sqrt (1.f + 0.25f * vd.wid * vd.wid);
            const float side = 0.5f * vd.wid * d;
            sL += vd.en * vd.gL * nrm * (x + side);
            sR += vd.en * vd.gR * nrm * (x - side);
        }
        L[i] = sL * vol;
        if (R) R[i] = sR * vol; else L[i] = 0.5f * (sL + sR) * vol;
    }
}

//==============================================================================
void AfinadorProcessor::arm()
{
    const int st = state.load();
    if (st == Analyzing) return;
    if (st == Recording) { int e = Recording; if (state.compare_exchange_strong (e, Analyzing)) { analysisRequested = true; workerEvent.signal(); } return; }
    if (st == Armed) { state = capLenA.load() > 0 || ! rendered.main.empty() ? Ready : Empty; return; }

    abortRender = true;
    {
        const juce::ScopedLock sl (renderLock);
        abortRender = false;
        state = Empty;
        { juce::SpinLock::ScopedLockType s2 (swapLock); RenderedAudio blank; std::swap (rendered, blank); }
        { const juce::ScopedLock nl (noteLock); notes.clear(); }
        track = PitchTrack();
        capture.assign ((size_t) (kMaxCaptureSeconds * (int64_t) juce::jmax (8000.0, sampleRateNow)), 0.f);
        capLenA = 0; capLen = 0;
        capSampleRate = sampleRateNow;
        state = Armed;
    }
}

void AfinadorProcessor::requestRender()
{
    renderRequested = true;
    workerEvent.signal();
}

void AfinadorProcessor::workerLoop()
{
    while (! worker.threadShouldExit())
    {
        workerEvent.wait (100);
        if (worker.threadShouldExit()) break;

        if (analysisRequested.exchange (false))
        {
            juce::Thread::sleep (80);
            doAnalysis();
        }
        if (renderRequested.load() && state.load() == Ready)
        {
            do
            {
                renderRequested = false;
                for (int i = 0; i < 8 && ! worker.threadShouldExit(); ++i) juce::Thread::sleep (15);
            } while (renderRequested.load());
            doRender();
        }
    }
}

void AfinadorProcessor::doAnalysis()
{
    {
        const juce::ScopedLock sl (renderLock);
        capLen = capLenA.load();
        if (capLen < (int64_t) (capSampleRate * 0.3)) { state = Empty; return; }
        track = analysePitch (capture.data(), capLen, capSampleRate, [this] { return worker.threadShouldExit(); });
        auto nv = segmentNotes (track, capLen);
        { const juce::ScopedLock nl (noteLock); notes = nv; }
        ++analysisVersion;
        state = Ready;
    }
    requestRender();
}

void AfinadorProcessor::doRender()
{
    if (state.load() != Ready) return;
    const juce::ScopedLock sl (renderLock);
    if (abortRender.load() || state.load() != Ready || capLen <= 0) return;

    std::vector<Note> nv;
    { const juce::ScopedLock nl (noteLock); nv = notes; }

    RenderParams rp;
    rp.speedMs = apvts.getRawParameterValue ("speed")->load();
    rp.amount = apvts.getRawParameterValue ("amount")->load() * 0.01f;
    rp.humanizeCents = apvts.getRawParameterValue ("humanize")->load();
    rp.vibratoGlobal = apvts.getRawParameterValue ("vibrato")->load() * 0.01f;
    rp.formantSt = apvts.getRawParameterValue ("formant")->load();
    rp.grid = getGrid();

    std::array<float, 8> semis {};
    std::array<bool, 8> exists {};
    for (int v = 0; v < kMaxVoices; ++v)
    {
        exists[(size_t) v] = apvts.getRawParameterValue (voiceId (v, "exists"))->load() > 0.5f;
        semis[(size_t) v] = apvts.getRawParameterValue (voiceId (v, "int"))->load()
                          + apvts.getRawParameterValue (voiceId (v, "tune"))->load() * 0.01f;
    }

    RenderedAudio fresh;
    if (renderAll (nv, track, capture.data(), capLen, rp, semis, exists, fresh, abortRender))
    {
        { juce::SpinLock::ScopedLockType s2 (swapLock); std::swap (rendered, fresh); }
    }
}

//==============================================================================
std::vector<Note> AfinadorProcessor::getNotes() const
{
    const juce::ScopedLock sl (noteLock);
    return notes;
}

void AfinadorProcessor::editNotes (const std::function<void (std::vector<Note>&)>& fn, bool rerender)
{
    {
        const juce::ScopedLock sl (noteLock);
        fn (notes);
        std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    }
    if (rerender) requestRender();
}

Snapshot AfinadorProcessor::takeSnapshot()
{
    Snapshot s;
    s.params = apvts.copyState();
    s.notes = getNotes();
    s.valid = true;
    return s;
}

void AfinadorProcessor::applySnapshot (const Snapshot& s)
{
    { const juce::ScopedLock sl (noteLock); notes = s.notes; }
    apvts.replaceState (s.params);
    requestRender();
}

void AfinadorProcessor::pushUndo()
{
    undoStack.push_back (takeSnapshot());
    if (undoStack.size() > 80) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

void AfinadorProcessor::undo()
{
    if (undoStack.empty()) return;
    redoStack.push_back (takeSnapshot());
    auto s = undoStack.back();
    undoStack.pop_back();
    applySnapshot (s);
}

void AfinadorProcessor::redo()
{
    if (redoStack.empty()) return;
    undoStack.push_back (takeSnapshot());
    auto s = redoStack.back();
    redoStack.pop_back();
    applySnapshot (s);
}

void AfinadorProcessor::toggleAB()
{
    abStore[abSlot] = takeSnapshot();
    abSlot = 1 - abSlot;
    if (abStore[abSlot].valid) applySnapshot (abStore[abSlot]);
    else abStore[abSlot] = abStore[1 - abSlot];
}

//==============================================================================
void AfinadorProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::MemoryOutputStream out (dest, false);
    out.writeInt (0x41565a31);
    if (auto xml = apvts.copyState().createXml()) out.writeString (xml->toString());
    else out.writeString ({});

    const auto nv = getNotes();
    out.writeInt ((int) nv.size());
    for (auto& n : nv)
    {
        out.writeInt64 (n.start); out.writeInt64 (n.end);
        out.writeFloat (n.medianMidi); out.writeFloat (n.targetMidi); out.writeBool (n.manualPitch);
        out.writeFloat (n.pitchMod); out.writeFloat (n.drift); out.writeFloat (n.vibrato); out.writeFloat (n.smooth);
        out.writeFloat (n.formant); out.writeFloat (n.gainDb); out.writeFloat (n.fadeIn); out.writeFloat (n.fadeOut);
        out.writeFloat (n.stretch); out.writeInt64 (n.shift);
    }

    const bool saveAudio = state.load() == Ready && capLen > 0 && capLen * 2 < 90 * 1024 * 1024;
    out.writeBool (saveAudio);
    if (saveAudio)
    {
        out.writeDouble (capSampleRate);
        out.writeInt64 (captureOrigin);
        out.writeInt64 (capLen);
        out.writeInt (track.hop);
        out.writeInt ((int) track.f0.size());
        for (float f : track.f0) out.writeFloat (f);
        for (int64_t i = 0; i < capLen; ++i)
            out.writeShort ((short) juce::jlimit (-32767, 32767, (int) std::lround (capture[(size_t) i] * 32767.f)));
    }
}

void AfinadorProcessor::setStateInformation (const void* data, int size)
{
    juce::MemoryInputStream in (data, (size_t) size, false);
    if (in.readInt() != 0x41565a31) return;

    const auto xmlText = in.readString();
    if (auto xml = juce::XmlDocument::parse (xmlText))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));

    std::vector<Note> nv;
    const int nn = in.readInt();
    if (nn < 0 || nn > 200000) return;
    for (int i = 0; i < nn; ++i)
    {
        Note n;
        n.start = in.readInt64(); n.end = in.readInt64();
        n.medianMidi = in.readFloat(); n.targetMidi = in.readFloat(); n.manualPitch = in.readBool();
        n.pitchMod = in.readFloat(); n.drift = in.readFloat(); n.vibrato = in.readFloat(); n.smooth = in.readFloat();
        n.formant = in.readFloat(); n.gainDb = in.readFloat(); n.fadeIn = in.readFloat(); n.fadeOut = in.readFloat();
        n.stretch = in.readFloat(); n.shift = in.readInt64();
        nv.push_back (n);
    }

    if (in.readBool())
    {
        abortRender = true;
        const juce::ScopedLock sl (renderLock);
        abortRender = false;
        state = Empty;
        capSampleRate = in.readDouble();
        captureOrigin = in.readInt64();
        const int64_t len = in.readInt64();
        track.sampleRate = capSampleRate;
        track.hop = in.readInt();
        const int nf = in.readInt();
        if (len <= 0 || len > 200000000 || nf < 0 || nf > 100000000) return;
        track.f0.resize ((size_t) nf);
        for (int i = 0; i < nf; ++i) track.f0[(size_t) i] = in.readFloat();
        capture.assign ((size_t) len, 0.f);
        for (int64_t i = 0; i < len; ++i) capture[(size_t) i] = (float) in.readShort() / 32767.f;
        capLen = len; capLenA = len;
        { const juce::ScopedLock nl (noteLock); notes = nv; }
        ++analysisVersion;
        state = Ready;
        requestRender();
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new AfinadorProcessor(); }
