#pragma once
#include "PluginProcessor.h"
#include "UiKit.h"
#include "PianoRoll.h"
#include "Harmonizer.h"

//==============================================================================
// Vista principal en coordenadas de diseño fijas (1232 x 968); el editor la escala.
class MainView : public juce::Component, private juce::Timer
{
public:
    static constexpr int DW = 1232, DH = 968;

    explicit MainView (AfinadorProcessor& p);
    ~MainView() override { stopTimer(); setLookAndFeel (nullptr); }

    void paint (juce::Graphics&) override;
    void resized() override {}
    bool handleKey (const juce::KeyPress&);
    void mouseEnter (const juce::MouseEvent&) override { grabKeyboardFocus(); }
    void mouseDown (const juce::MouseEvent&) override { grabKeyboardFocus(); }
    bool keyPressed (const juce::KeyPress& k) override { return handleKey (k); }

private:
    void timerCallback() override;
    void setTool (Tool t);
    void doTransfer();
    juce::String timeText() const;

    AfinadorProcessor& proc;
    AfinLook look;
    Tool currentTool = Tool::Pencil;

    PillButton transferBtn { "Transferir" }, undoBtn { "Deshacer", "Ctrl+Z" }, redoBtn { "Rehacer", "Ctrl+Alt+Z" }, abBtn { "Comparar A/B", "Ctrl+B" };
    ToolBar toolbar;
    ToolPopup popup;
    int hideCounter = 0;

    juce::ComboBox keyBox, scaleBox, refBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> aKey, aScale, aRef;

    PianoRoll roll;

    GlowKnob kSpeed, kAmount, kHuman, kVibrato, kFormant, kVolume;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>> knobAttach;

    HarmonizerPanel harm;
    int seenAnalysis = 0;
};

//==============================================================================
class AfinadorEditor : public juce::AudioProcessorEditor
{
public:
    explicit AfinadorEditor (AfinadorProcessor&);
    void resized() override;
    void paint (juce::Graphics& g) override { g.fillAll (Pal::bg); }
    bool keyPressed (const juce::KeyPress& k) override { return view.handleKey (k); }

private:
    MainView view;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AfinadorEditor)
};
