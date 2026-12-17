#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Dsp.h"

struct Snapshot
{
    juce::ValueTree params;
    std::vector<Note> notes;
    bool valid = false;
};

class AfinadorProcessor : public juce::AudioProcessor,
                          private juce::AudioProcessorValueTreeState::Listener
{
public:
    enum State { Empty = 0, Armed, Recording, Analyzing, Ready };
    static constexpr int kMaxVoices = 8;

    AfinadorProcessor();
    ~AfinadorProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Afinador de voces"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==========================================================================
    static juce::String voiceId (int slot, const char* name) { return "v" + juce::String (slot + 1) + "_" + name; }

    juce::AudioProcessorValueTreeState apvts;

    // --- información del anfitrión para la interfaz
    std::atomic<double> hostBpm { 120.0 }, hostSeconds { 0.0 }, hostPpq { 0.0 };
    std::atomic<int> tsNum { 4 }, tsDen { 4 };
    std::atomic<bool> hostPlaying { false }, hostSynced { false };

    // --- captura / análisis
    std::atomic<int> state { Empty };
    std::atomic<int> analysisVersion { 0 };
    void arm();                 // botón Transferir
    void requestRender();
    double getCaptureSampleRate() const { return capSampleRate; }
    int64_t getCaptureOrigin() const { return captureOrigin; }
    int64_t getCaptureLength() const { return capLen; }
    int64_t liveCaptureLength() const { return capLenA.load(); }
    const float* getCapture() const { return capture.data(); }
    const PitchTrack& getTrack() const { return track; }
    GridSettings getGrid() const;

    // --- edición de notas (hilo de interfaz)
    std::vector<Note> getNotes() const;
    void editNotes (const std::function<void (std::vector<Note>&)>& fn, bool rerender = true);

    // --- deshacer / rehacer / A-B
    void pushUndo();
    void undo();
    void redo();
    void toggleAB();
    void clearHistory() { undoStack.clear(); redoStack.clear(); }
    int getABSlot() const { return abSlot; }

private:
    void parameterChanged (const juce::String&, float) override { requestRender(); }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    Snapshot takeSnapshot();
    void applySnapshot (const Snapshot&);

    // hilo de trabajo
    class Worker : public juce::Thread
    {
    public:
        explicit Worker (AfinadorProcessor& p) : juce::Thread ("Afinador worker"), owner (p) {}
        void run() override { owner.workerLoop(); }
        AfinadorProcessor& owner;
    };
    void workerLoop();
    void doAnalysis();
    void doRender();

    Worker worker;
    juce::WaitableEvent workerEvent;
    std::atomic<bool> analysisRequested { false }, renderRequested { false }, abortRender { false };
    juce::CriticalSection renderLock;
    mutable juce::CriticalSection noteLock;
    juce::SpinLock swapLock;

    std::vector<float> capture;
    std::atomic<int64_t> capLenA { 0 };
    int64_t capLen = 0;
    int64_t captureOrigin = 0;
    double capSampleRate = 44100.0;
    PitchTrack track;
    std::vector<Note> notes;
    RenderedAudio rendered;

    // posición de respaldo si el anfitrión no la entrega
    int64_t fallbackPos = 0;
    bool wasPlaying = false;

    struct VoiceDsp
    {
        std::vector<float> dl;
        int wp = 0;
        float gL = 0.f, gR = 0.f, wid = 0.f, en = 0.f;
    };
    std::array<VoiceDsp, kMaxVoices> vdsp;
    double sampleRateNow = 44100.0;

    std::vector<Snapshot> undoStack, redoStack;
    Snapshot abStore[2];
    int abSlot = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorProcessor)
};
