#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

class ChordsmithEditor : public juce::AudioProcessorEditor,
                         private juce::ChangeListener,
                         private juce::Timer
{
public:
    explicit ChordsmithEditor (ChordsmithProcessor&);
    ~ChordsmithEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentHierarchyChanged() override;
    void visibilityChanged() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class Roll;
    class DragButton;
    struct Laf;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
    void buildControls();
    void refresh();
    void commitSettings (bool fromGenre);
    chordsmith::Settings settingsFromUi() const;
    void layoutChordCards();
    juce::File makeDragFile (chordsmith::Part part);
    void exportMidi();
    void scheduleWindowRecovery();
    void recoverWindowIfNeeded();

    ChordsmithProcessor& processor;
    Laf* laf = nullptr;

    juce::Label title;
    juce::Label bpmReadout;
    juce::Label tensionLabel, spreadLabel, densityLabel, swingLabel;
    juce::Label chordName, bassName, melodyName, drumName;
    juce::ComboBox genreBox, keyBox, scaleBox, cpbBox, rhythmBox, bassBox, contourBox;
    juce::ComboBox chordSound, bassSound, melodySound;
    juce::Slider barsSlider, complexity, spread, density, swing, bpmSlider;
    juce::Slider chordVol, bassVol, melodyVol, drumVol;
    juce::TextButton playButton { "Play" }, stopButton { "Stop" }, regenButton { "Regenerate" };
    juce::TextButton melodyButton { "New melody" }, bassButton { "New bass" };
    juce::ToggleButton loopButton { "Loop" }, melodyLock { "Lock melody" }, bassLock { "Lock bass" };
    juce::ToggleButton drumsButton { "Drums" };
    juce::ToggleButton chordMute { "M" }, bassMute { "M" }, melodyMute { "M" };
    juce::ToggleButton chordSolo { "S" }, bassSolo { "S" }, melodySolo { "S" }, drumSolo { "S" };
    juce::TextEditor seedEditor;
    juce::TextButton exportButton { "Export .mid" };
    juce::Label status;
    std::unique_ptr<DragButton> dragChords, dragBass, dragMelody, dragAll;

    juce::Viewport chordViewport;
    juce::Component chordStrip;
    std::unique_ptr<Roll> roll;
    std::unique_ptr<juce::FileChooser> chooser;

    uint32_t seenGeneration = 0;
    bool refreshing = false;
    bool recoveryScheduled = false;
    bool recoveringWindow = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordsmithEditor)
};
