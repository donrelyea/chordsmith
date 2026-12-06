#pragma once

#include "Synth/Engine.h"
#include "Theory/MusicTheory.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <mutex>

class ChordsmithProcessor : public juce::AudioProcessor,
                            public juce::ChangeBroadcaster
{
public:
    ChordsmithProcessor();
    ~ChordsmithProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Chordsmith"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.8; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    chordsmith::Phrase getPhrase() const;
    void replaceSettings (chordsmith::Settings settings, bool newSeed);
    void regenerateAll (bool newSeed);
    void regenerateMelody();
    void regenerateBass();
    void regenerateChord (int index);
    void setChordLocked (int index, bool locked);
    void setMelodyLocked (bool locked);
    void setBassLocked (bool locked);

    void setPartGain (chordsmith::Part part, float gain);
    void setPartAudible (chordsmith::Part part, bool audible);
    void setPartSolo (chordsmith::Part part, bool solo);
    void setPartSound (chordsmith::Part part, chordsmith::SoundId id);
    void setDrumsEnabled (bool enabled);
    void setInternalBpm (float bpm);

    float getPartGain (chordsmith::Part part) const;
    bool getPartAudible (chordsmith::Part part) const;
    bool getPartSolo (chordsmith::Part part) const;
    chordsmith::SoundId getPartSound (chordsmith::Part part) const;
    bool getDrumsEnabled() const;
    float getInternalBpm() const;

    void play();
    void pause();
    void stop();
    void setLooping (bool shouldLoop);
    bool getLooping() const { return looping.load(); }
    bool getInternalPlaying() const { return internalPlaying.load(); }
    bool getHostPlaying() const { return hostPlaying.load(); }
    double getPlayheadBeats() const { return playhead.load(); }
    float getDisplayBpm() const { return displayBpm.load(); }
    uint32_t getGeneration() const { return generation.load(); }

    juce::File writeMidiFile (chordsmith::Part part, const juce::File& destination) const;

private:
    void publish (chordsmith::Phrase next);
    chordsmith::Mix currentMix() const;

    chordsmith::Engine engine;
    mutable std::mutex mutex;
    std::shared_ptr<const chordsmith::Phrase> phrase;
    double renderBeat = 0;

    std::atomic<float> chordGain { 0.72f };
    std::atomic<float> bassGain { 0.78f };
    std::atomic<float> melodyGain { 0.62f };
    std::atomic<float> drumGain { 0.55f };
    std::atomic<bool> chordOn { true };
    std::atomic<bool> bassOn { true };
    std::atomic<bool> melodyOn { true };
    std::atomic<bool> drumOn { true };
    std::atomic<bool> chordSolo { false };
    std::atomic<bool> bassSolo { false };
    std::atomic<bool> melodySolo { false };
    std::atomic<bool> drumSolo { false };
    std::atomic<int> chordSound { static_cast<int> (chordsmith::SoundId::Piano) };
    std::atomic<int> bassSound { static_cast<int> (chordsmith::SoundId::SimpleBass) };
    std::atomic<int> melodySound { static_cast<int> (chordsmith::SoundId::SawPoly) };
    std::atomic<float> internalBpm { 120.f };
    std::atomic<float> displayBpm { 120.f };
    std::atomic<bool> internalPlaying { false };
    std::atomic<bool> looping { true };
    std::atomic<bool> hostPlaying { false };
    std::atomic<double> playhead { 0 };
    std::atomic<uint32_t> generation { 1 };
    std::atomic<uint32_t> editSalt { 1 };
    std::vector<chordsmith::LiveEvent> liveScratch;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordsmithProcessor)
};
