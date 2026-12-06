#pragma once

#include "Theory/MusicTheory.h"

#include <cstdint>

namespace chordsmith {

struct LiveEvent {
    int sampleOffset = 0;
    Part part = Part::Chords;
    int pitch = 60;
    int velocity = 0;
    uint32_t tag = 2;
};

struct Mix {
    float chord = 0.72f;
    float bass = 0.78f;
    float melody = 0.62f;
    float drum = 0.55f;
    bool chordOn = true;
    bool bassOn = true;
    bool melodyOn = true;
    bool drumOn = true;
    SoundId chordSound = SoundId::Piano;
    SoundId bassSound = SoundId::SimpleBass;
    SoundId melodySound = SoundId::SawPoly;
};

// Audition synth. Phrase rendering and one-shot note triggering share one voice pool
// per part so the plugin, the demo renderer, and the tests hear the same instruments.
class Engine {
public:
    Engine();
    ~Engine();
    Engine (const Engine&) = delete;
    Engine& operator= (const Engine&) = delete;

    void prepare (double sampleRate, int maxBlock);
    void reset();
    void setMix (const Mix&);

    void noteOn (Part part, int pitch, int velocity, uint32_t tag);
    void noteOff (Part part, int pitch, uint32_t tag);
    void releaseTag (uint32_t tag);

    void process (float* left, float* right, int numSamples);

    // Renders `numSamples` of `phrase` starting at `startBeat`. Loop wraps inside the phrase.
    // Returns false once a non-looping phrase has ended.
    bool renderPhrase (float* left, float* right, int numSamples, const Phrase& phrase, double startBeat,
                       double beatsPerSample, bool loop, const LiveEvent* live, int numLive, double* beatOut,
                       bool playPhrase = true);

    double sampleRate() const;

private:
    struct Impl;
    Impl* impl;
};

} // namespace chordsmith
