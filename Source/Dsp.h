#pragma once
// Motor de afinación: análisis de tono (YIN), segmentación en notas y
// síntesis por PSOLA (cambio de tono, formantes, tiempo, amplitud).
#include <juce_core/juce_core.h>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <functional>
#include <atomic>
#include <cstdint>

//==============================================================================
struct Note
{
    int64_t start = 0, end = 0;   // muestras en el audio capturado
    float medianMidi = 60.f;      // altura detectada (MIDI con decimales, A4 = 440 Hz)
    float targetMidi = 60.f;      // altura destino si el usuario la edita
    bool  manualPitch = false;    // true = el usuario fijó la altura
    float pitchMod = 1.f;         // O  modulación de afinación (escala toda la desviación)
    float drift    = 1.f;         // F  fluctuación (desviación lenta)
    float vibrato  = 1.f;         // B  vibrato (desviación rápida)
    float smooth   = 0.f;         // S  suavizado de la desviación rápida
    float formant  = 0.f;         // N  semitonos
    float gainDb   = 0.f;         // L  amplitud
    float fadeIn   = 0.f;         // D  ms
    float fadeOut  = 0.f;         // D  ms
    float stretch  = 1.f;         // T  tiempo (1 = original)
    int64_t shift  = 0;           // M  desplazamiento en muestras
    bool  selected = false;       // solo interfaz
};

struct PitchTrack
{
    double sampleRate = 44100.0;
    int hop = 441;                // muestras por cuadro (10 ms)
    std::vector<float> f0;        // Hz, 0 = sin voz
};

inline float hzToMidi (float hz) { return 69.f + 12.f * std::log2 (hz / 440.f); }
inline float midiToHz (float m)  { return 440.f * std::pow (2.f, (m - 69.f) / 12.f); }

//==============================================================================
struct ScaleDef { const char* name; std::vector<int> degrees; };

inline const std::vector<ScaleDef>& scaleDefs()
{
    static const std::vector<ScaleDef> s = {
        { "Crom\xc3\xa1tica",        { 0,1,2,3,4,5,6,7,8,9,10,11 } },
        { "Mayor",                   { 0,2,4,5,7,9,11 } },
        { "Menor natural",           { 0,2,3,5,7,8,10 } },
        { "Menor arm\xc3\xb3nica",   { 0,2,3,5,7,8,11 } },
        { "Pentat\xc3\xb3nica mayor",{ 0,2,4,7,9 } },
        { "Pentat\xc3\xb3nica menor",{ 0,3,5,7,10 } },
        { "D\xc3\xb3rica",           { 0,2,3,5,7,9,10 } },
        { "Mixolidia",               { 0,2,4,5,7,9,10 } },
        { "Blues",                   { 0,3,5,6,7,10 } } };
    return s;
}

inline const float* refFrequencies()
{
    static const float r[] = { 415.f, 430.f, 432.f, 435.f, 438.f, 440.f, 442.f, 444.f, 446.f, 450.f };
    return r;
}
constexpr int kNumRefs = 10;
inline const char* const* keyNames()
{
    static const char* k[] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    return k;
}

struct GridSettings { int key = 0; int scale = 0; float offset = 0.f; };

inline float autoTarget (float median, const GridSettings& g)
{
    const auto& deg = scaleDefs()[(size_t) juce::jlimit (0, (int) scaleDefs().size() - 1, g.scale)].degrees;
    const float m = median - g.offset;
    const int base = (int) std::floor (m);
    float best = std::round (m), bestD = 1e9f;
    for (int n = base - 2; n <= base + 3; ++n)
    {
        const int pc = (((n - g.key) % 12) + 12) % 12;
        if (std::find (deg.begin(), deg.end(), pc) == deg.end()) continue;
        const float d = std::abs ((float) n - m);
        if (d < bestD) { bestD = d; best = (float) n; }
    }
    return best + g.offset;
}

inline float effectiveTarget (const Note& n, const GridSettings& g)
{
    return n.manualPitch ? n.targetMidi : autoTarget (n.medianMidi, g);
}

//==============================================================================
// Análisis de tono (YIN sobre señal diezmada)
inline PitchTrack analysePitch (const float* x, int64_t n, double sr, const std::function<bool()>& cancel)
{
    PitchTrack t;
    t.sampleRate = sr;
    t.hop = std::max (1, (int) std::lround (sr * 0.010));

    const int dec = std::max (1, (int) std::lround (sr / 16000.0));
    const double srd = sr / dec;
    const int nd = (int) (n / dec);
    std::vector<float> xd ((size_t) std::max (0, nd));
    for (int i = 0; i < nd; ++i)
    {
        float s = 0.f;
        for (int k = 0; k < dec; ++k) s += x[(int64_t) i * dec + k];
        xd[(size_t) i] = s / (float) dec;
    }

    const int tauMin = std::max (2, (int) (srd / 1000.0));
    const int tauMax = (int) (srd / 70.0);
    const int W = 384;
    const int nFrames = (int) (n / t.hop) + 1;
    t.f0.assign ((size_t) nFrames, 0.f);

    std::vector<float> d ((size_t) tauMax + 2), cm ((size_t) tauMax + 2);
    for (int k = 0; k < nFrames; ++k)
    {
        if ((k & 127) == 0 && cancel && cancel()) break;
        const int c = (int) (((int64_t) k * t.hop) / dec);
        const int s0 = c - W / 2;
        if (s0 < 0 || s0 + W + tauMax + 1 >= nd) continue;

        double e = 0.0;
        for (int j = 0; j < W; ++j) e += (double) xd[(size_t) (s0 + j)] * xd[(size_t) (s0 + j)];
        if (std::sqrt (e / W) < 0.004) continue;

        d[0] = 0.f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            double s = 0.0;
            const float* a = &xd[(size_t) s0];
            const float* b = &xd[(size_t) (s0 + tau)];
            for (int j = 0; j < W; ++j) { const float df = a[j] - b[j]; s += (double) df * df; }
            d[(size_t) tau] = (float) s;
        }
        cm[0] = 1.f;
        double run = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            run += d[(size_t) tau];
            cm[(size_t) tau] = (float) (d[(size_t) tau] * tau / std::max (run, 1e-12));
        }

        int est = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
            if (cm[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && cm[(size_t) tau + 1] < cm[(size_t) tau]) ++tau;
                est = tau; break;
            }
        if (est < 0) continue;

        float p = (float) est;
        if (est > 1 && est < tauMax - 1)
        {
            const float a = cm[(size_t) est - 1], b = cm[(size_t) est], cc = cm[(size_t) est + 1];
            const float den = a - 2.f * b + cc;
            if (std::abs (den) > 1e-9f) p += 0.5f * (a - cc) / den;
        }
        t.f0[(size_t) k] = (float) (srd / p);
    }

    // Limpieza: mediana de 5 y eliminar tramos muy cortos
    std::vector<float> out = t.f0;
    for (int k = 2; k < nFrames - 2; ++k)
    {
        if (t.f0[(size_t) k] <= 0.f) continue;
        float v[5]; int c = 0;
        for (int q = -2; q <= 2; ++q)
            if (t.f0[(size_t) (k + q)] > 0.f) v[c++] = hzToMidi (t.f0[(size_t) (k + q)]);
        if (c >= 3) { std::sort (v, v + c); out[(size_t) k] = midiToHz (v[c / 2]); }
    }
    for (int k = 0; k < nFrames;)
    {
        if (out[(size_t) k] > 0.f)
        {
            int j = k;
            while (j < nFrames && out[(size_t) j] > 0.f) ++j;
            if (j - k < 4) for (int q = k; q < j; ++q) out[(size_t) q] = 0.f;
            k = j;
        }
        else ++k;
    }
    t.f0 = std::move (out);
    return t;
}

inline float noteMedianMidi (const PitchTrack& t, int64_t s, int64_t e)
{
    const int k0 = (int) (s / t.hop), k1 = (int) (e / t.hop);
    std::vector<float> v;
    for (int k = std::max (0, k0); k <= k1 && k < (int) t.f0.size(); ++k)
        if (t.f0[(size_t) k] > 0.f) v.push_back (hzToMidi (t.f0[(size_t) k]));
    if (v.empty()) return 60.f;
    std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
    return v[v.size() / 2];
}

inline std::vector<Note> segmentNotes (const PitchTrack& t, int64_t n)
{
    std::vector<Note> notes;
    const int nF = (int) t.f0.size();
    const int hop = t.hop;

    auto closeNote = [&] (int a, int b)
    {
        if (b - a + 1 < 6) return;
        Note nt;
        nt.start = std::max<int64_t> (0, (int64_t) a * hop - hop / 2);
        nt.end   = std::min<int64_t> (n, (int64_t) b * hop + hop / 2 + 1);
        nt.medianMidi = noteMedianMidi (t, nt.start, nt.end);
        nt.targetMidi = nt.medianMidi;
        notes.push_back (nt);
    };

    int k = 0;
    while (k < nF)
    {
        if (t.f0[(size_t) k] <= 0.f) { ++k; continue; }
        int curStart = k, lastVoiced = k, unv = 0, off = 0;
        std::vector<float> acc;
        int i = k;
        for (; i < nF; ++i)
        {
            if (t.f0[(size_t) i] <= 0.f) { if (++unv >= 4) break; continue; }
            unv = 0;
            const float m = hzToMidi (t.f0[(size_t) i]);
            if (! acc.empty())
            {
                std::vector<float> tail (acc.end() - (long) std::min<size_t> (acc.size(), 30), acc.end());
                std::nth_element (tail.begin(), tail.begin() + (long) tail.size() / 2, tail.end());
                const float med = tail[tail.size() / 2];
                if (std::abs (m - med) > 0.8f)
                {
                    if (++off >= 3)
                    {
                        const int splitAt = i - 2;
                        closeNote (curStart, splitAt - 1);
                        curStart = splitAt;
                        acc.clear();
                        for (int q = splitAt; q <= i; ++q)
                            if (t.f0[(size_t) q] > 0.f) acc.push_back (hzToMidi (t.f0[(size_t) q]));
                        off = 0; lastVoiced = i;
                        continue;
                    }
                }
                else off = 0;
            }
            acc.push_back (m);
            lastVoiced = i;
        }
        closeNote (curStart, lastVoiced);
        k = std::max (i, k + 1);
    }
    return notes;
}

//==============================================================================
struct RenderParams
{
    float speedMs = 25.f;        // velocidad de corrección
    float amount = 0.85f;        // cantidad 0..1
    float humanizeCents = 12.f;  // humanizar
    float vibratoGlobal = 1.f;   // vibrato 0..2
    float formantSt = 0.f;       // formantes globales
    GridSettings grid;
};

struct RenderedAudio
{
    std::vector<float> main;                    // voz principal (original con las notas reemplazadas)
    std::array<std::vector<float>, 8> voice;    // voces del armonizador (solo notas)
};

inline float interpAt (const float* x, int64_t len, double pos)
{
    const int64_t i = (int64_t) std::floor (pos);
    if (i < 0 || i + 1 >= len) return 0.f;
    const double f = pos - (double) i;
    return (float) (x[i] + f * (x[i + 1] - x[i]));
}

inline void recomputeMedian (Note& n, const PitchTrack& t)
{
    n.medianMidi = noteMedianMidi (t, n.start, n.end);
    if (! n.manualPitch) n.targetMidi = n.medianMidi;
}

// Sintetiza una nota con PSOLA y la suma en 'out'.
inline void renderNote (const Note& n, const PitchTrack& tr, const float* src, int64_t srcLen,
                        const RenderParams& rp, float voiceSemis, float* out, int64_t outLen)
{
    const double sr = tr.sampleRate;
    const int64_t len = n.end - n.start;
    if (len < 64) return;
    const int hop = tr.hop;
    const int k0 = (int) (n.start / hop), k1 = (int) ((n.end - 1) / hop);
    const int nk = k1 - k0 + 1;
    if (nk < 2) return;

    std::vector<float> c ((size_t) nk), dev ((size_t) nk), slow ((size_t) nk), fast ((size_t) nk);
    std::vector<char> voiced ((size_t) nk);
    int firstV = -1;
    float last = n.medianMidi;
    for (int i = 0; i < nk; ++i)
    {
        const int k = k0 + i;
        const float hz = (k >= 0 && k < (int) tr.f0.size()) ? tr.f0[(size_t) k] : 0.f;
        voiced[(size_t) i] = hz > 0.f;
        if (hz > 0.f) { last = hzToMidi (hz); if (firstV < 0) firstV = i; }
        c[(size_t) i] = last;
    }
    if (firstV > 0) for (int i = 0; i < firstV; ++i) c[(size_t) i] = c[(size_t) firstV];

    for (int i = 0; i < nk; ++i) dev[(size_t) i] = c[(size_t) i] - n.medianMidi;
    {   // media móvil de ±12 cuadros = componente lenta
        std::vector<double> pre ((size_t) nk + 1, 0.0);
        for (int i = 0; i < nk; ++i) pre[(size_t) i + 1] = pre[(size_t) i] + dev[(size_t) i];
        for (int i = 0; i < nk; ++i)
        {
            const int a = std::max (0, i - 12), b = std::min (nk - 1, i + 12);
            slow[(size_t) i] = (float) ((pre[(size_t) b + 1] - pre[(size_t) a]) / (b - a + 1));
            fast[(size_t) i] = dev[(size_t) i] - slow[(size_t) i];
        }
    }

    const float A = n.manualPitch ? 1.f : rp.amount;
    const float hum = rp.humanizeCents * 0.01f;
    const float target = effectiveTarget (n, rp.grid);
    const float fullShift = target - n.medianMidi;
    const float tau = std::max (0.001f, rp.speedMs * 0.001f);
    const double ff = std::pow (2.0, (n.formant + rp.formantSt) / 12.0);
    const float gainLin = std::pow (10.f, n.gainDb / 20.f);

    const double stretch = juce::jlimit (0.25, 4.0, (double) n.stretch);
    const int64_t outLenNote = (int64_t) ((double) len * stretch);
    const int64_t outStart = n.start + n.shift;
    const double R = std::max (8.0, 0.005 * sr);
    const double fadeInS  = n.fadeIn  * 0.001 * sr;
    const double fadeOutS = n.fadeOut * 0.001 * sr;

    double ts = 0.0;
    while (ts < (double) outLenNote)
    {
        const double ta = ts / stretch;
        const int ki = juce::jlimit (0, nk - 1, (int) ((n.start + (int64_t) ta) / hop) - k0);
        const bool v = voiced[(size_t) ki] != 0;

        const float tsec = (float) (ts / sr);
        const float ramp = 1.f - std::exp (-tsec / tau);
        const float dNote = (slow[(size_t) ki] * n.drift
                             + fast[(size_t) ki] * (1.f - n.smooth) * n.vibrato * rp.vibratoGlobal) * n.pitchMod;
        const float dOut = (1.f - A) * dNote + A * juce::jlimit (-hum, hum, dNote);

        float semis = 0.f;
        if (v) semis = dOut - dev[(size_t) ki] + fullShift * A * ramp + voiceSemis;
        const double ratio = std::pow (2.0, semis / 12.0);

        const double Tin = v ? sr / (double) midiToHz (c[(size_t) ki]) : 0.005 * sr;
        const double Tout = std::max (16.0, Tin / ratio);
        const double H = std::max (Tin, Tout);

        double ma = (double) n.start + ta;
        if (v)
        {
            const int q = (int) (Tin * 0.5);
            float best = -1e9f; double snapped = ma;
            for (int j = -q; j <= q; ++j)
            {
                const float a = interpAt (src, srcLen, ma + j);
                if (a > best) { best = a; snapped = ma + j; }
            }
            ma = snapped;
        }

        double env = std::min ({ 1.0, ts / R, ((double) outLenNote - ts) / R });
        if (fadeInS > 1.0 && ts < fadeInS) env *= ts / fadeInS;
        if (fadeOutS > 1.0 && ((double) outLenNote - ts) < fadeOutS) env *= ((double) outLenNote - ts) / fadeOutS;
        const float g = (float) (Tout / H) * gainLin * (float) std::max (0.0, env);

        const int Hi = (int) H;
        const int64_t centre = outStart + (int64_t) ts;
        for (int m = -Hi; m <= Hi; ++m)
        {
            const int64_t oi = centre + m;
            if (oi < 0 || oi >= outLen) continue;
            const float w = 0.5f * (1.f + std::cos (juce::MathConstants<float>::pi * (float) m / (float) H));
            out[oi] += g * w * interpAt (src, srcLen, ma + (double) m * ff);
        }
        ts += Tout;
    }
}

inline bool renderAll (const std::vector<Note>& notes, const PitchTrack& tr, const float* src, int64_t len,
                       const RenderParams& rp, const std::array<float, 8>& voiceSemis,
                       const std::array<bool, 8>& voiceExists, RenderedAudio& out, const std::atomic<bool>& abortFlag)
{
    out.main.assign ((size_t) len, 0.f);
    std::copy (src, src + len, out.main.begin());
    const int R = std::max (8, (int) (0.005 * tr.sampleRate));
    for (auto& n : notes)
    {
        const int64_t a = std::max<int64_t> (0, n.start), b = std::min<int64_t> (len, n.end);
        for (int64_t i = a; i < b; ++i)
        {
            const float w = std::min ({ 1.f, (float) (i - a) / (float) R, (float) (b - i) / (float) R });
            out.main[(size_t) i] *= (1.f - w);
        }
    }
    for (auto& n : notes)
    {
        if (abortFlag.load()) return false;
        renderNote (n, tr, src, len, rp, 0.f, out.main.data(), len);
    }
    for (int v = 0; v < 8; ++v)
    {
        out.voice[(size_t) v].clear();
        if (! voiceExists[(size_t) v]) continue;
        out.voice[(size_t) v].assign ((size_t) len, 0.f);
        for (auto& n : notes)
        {
            if (abortFlag.load()) return false;
            renderNote (n, tr, src, len, rp, voiceSemis[(size_t) v], out.voice[(size_t) v].data(), len);
        }
    }
    return true;
}
