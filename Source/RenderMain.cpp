#include "Synth/Engine.h"
#include "Theory/MusicTheory.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void writeWav (const std::string& path, const std::vector<float>& left, const std::vector<float>& right, int sampleRate)
{
    float peak = 0.0001f;
    const int frames = static_cast<int> (std::min (left.size(), right.size()));
    for (int i = 0; i < frames; ++i)
    {
        peak = std::max (peak, std::fabs (left[static_cast<size_t> (i)]));
        peak = std::max (peak, std::fabs (right[static_cast<size_t> (i)]));
    }
    const float gain = 0.89f / peak;
    std::ofstream out (path, std::ios::binary);
    if (! out)
        throw std::runtime_error ("could not write " + path);

    const uint32_t dataBytes = static_cast<uint32_t> (frames) * 4;
    const uint32_t riffSize = 36 + dataBytes;
    auto u16 = [&] (uint16_t v) { out.put (static_cast<char> (v & 0xff)); out.put (static_cast<char> ((v >> 8) & 0xff)); };
    auto u32 = [&] (uint32_t v) {
        out.put (static_cast<char> (v & 0xff));
        out.put (static_cast<char> ((v >> 8) & 0xff));
        out.put (static_cast<char> ((v >> 16) & 0xff));
        out.put (static_cast<char> ((v >> 24) & 0xff));
    };
    out.write ("RIFF", 4);
    u32 (riffSize);
    out.write ("WAVE", 4);
    out.write ("fmt ", 4);
    u32 (16);
    u16 (1);
    u16 (2);
    u32 (static_cast<uint32_t> (sampleRate));
    u32 (static_cast<uint32_t> (sampleRate) * 4);
    u16 (4);
    u16 (16);
    out.write ("data", 4);
    u32 (dataBytes);
    for (int i = 0; i < frames; ++i)
    {
        const auto sample = [&] (float x) {
            const int v = static_cast<int> (std::lround (std::clamp (x * gain, -1.f, 1.f) * 32767.f));
            u16 (static_cast<uint16_t> (v));
        };
        sample (left[static_cast<size_t> (i)]);
        sample (right[static_cast<size_t> (i)]);
    }
    std::cout << path << " peak-before-norm " << peak << " frames " << frames << "\n";
}

struct Demo {
    const char* filename;
    chordsmith::Settings settings;
    chordsmith::Mix mix;
};

chordsmith::Settings baseDemo (chordsmith::Genre genre, uint32_t seed)
{
    auto settings = chordsmith::presetSettings (genre);
    settings.seed = seed;
    settings.bars = 4;
    settings.chordsPerBar = 1;
    return settings;
}

void renderPhrase (chordsmith::Engine& engine, const chordsmith::Phrase& phrase, const chordsmith::Mix& mix, const std::string& path)
{
    constexpr int sampleRate = 44100;
    engine.prepare (sampleRate, 512);
    engine.setMix (mix);
    engine.reset();
    const double seconds = phrase.settings.bars * 4.0 * 60.0 / static_cast<double> (phrase.settings.bpm) + 1.4;
    const int frames = static_cast<int> (seconds * sampleRate);
    std::vector<float> left (static_cast<size_t> (frames));
    std::vector<float> right (static_cast<size_t> (frames));
    const double bps = (static_cast<double> (phrase.settings.bpm) / 60.0) / sampleRate;
    double beat = 0;
    for (int pos = 0; pos < frames;)
    {
        const int n = std::min (512, frames - pos);
        engine.renderPhrase (left.data() + pos, right.data() + pos, n, phrase, beat, bps, false, nullptr, 0, &beat, true);
        pos += n;
    }
    writeWav (path, left, right, sampleRate);
}

} // namespace

int main (int argc, char** argv)
{
    std::string directory = "demos";
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--demos" && i + 1 < argc)
            directory = argv[++i];
    }

    using namespace chordsmith;
    std::vector<Demo> demos;

    {
        auto settings = baseDemo (Genre::Cinematic, 1204);
        settings.keyRoot = 7;
        settings.scale = ScaleType::Major;
        settings.rhythm = ChordRhythm::Arpeggio;
        settings.complexity = 0.22f;
        settings.spread = 0.22f;
        settings.bpm = 92.f;
        settings.drums = false;
        settings.voicingLow = 52;
        settings.voicingHigh = 76;
        settings.chordSound = SoundId::AcousticGuitar;
        Mix mix;
        mix.chordSound = SoundId::AcousticGuitar;
        mix.bassOn = mix.melodyOn = mix.drumOn = false;
        demos.push_back ({ "acoustic_guitar.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::Rock, 88);
        settings.keyRoot = 9;
        settings.scale = ScaleType::Major;
        settings.rhythm = ChordRhythm::Arpeggio;
        settings.complexity = 0.18f;
        settings.bpm = 108.f;
        settings.drums = false;
        settings.voicingLow = 52;
        settings.voicingHigh = 76;
        Mix mix;
        mix.chordSound = SoundId::ElectricClean;
        mix.bassOn = mix.melodyOn = mix.drumOn = false;
        demos.push_back ({ "electric_clean.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::PopPunk, 42);
        settings.rhythm = ChordRhythm::Pulsing8ths;
        settings.complexity = 0.1f;
        settings.bpm = 156.f;
        settings.drums = false;
        settings.voicingLow = 52;
        settings.voicingHigh = 72;
        Mix mix;
        mix.chordSound = SoundId::ElectricDriven;
        mix.bassOn = mix.melodyOn = mix.drumOn = false;
        demos.push_back ({ "electric_driven.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::Cinematic, 7);
        settings.keyRoot = 0;
        settings.scale = ScaleType::Major;
        settings.rhythm = ChordRhythm::Sustained;
        settings.complexity = 0.48f;
        settings.spread = 0.45f;
        settings.bpm = 84.f;
        settings.drums = false;
        settings.voicingLow = 48;
        settings.voicingHigh = 79;
        Mix mix;
        mix.chordSound = SoundId::Piano;
        mix.bassOn = mix.melodyOn = mix.drumOn = false;
        demos.push_back ({ "piano.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::Ambient, 21);
        settings.rhythm = ChordRhythm::Sustained;
        settings.bpm = 70.f;
        settings.drums = false;
        Mix mix;
        mix.chordSound = SoundId::Pad;
        mix.bassOn = mix.melodyOn = mix.drumOn = false;
        demos.push_back ({ "pad.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::Synthwave, 64);
        settings.rhythm = ChordRhythm::Pulsing8ths;
        settings.bpm = 100.f;
        settings.drums = false;
        Mix mix;
        mix.chordSound = SoundId::SawPoly;
        mix.bassOn = mix.melodyOn = mix.drumOn = false;
        demos.push_back ({ "saw_poly.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::Synthwave, 64);
        settings.bass = BassStyle::Pulsing8ths;
        settings.bpm = 100.f;
        settings.drums = false;
        Mix mix;
        mix.bassSound = SoundId::SynthBass;
        mix.chordOn = mix.melodyOn = mix.drumOn = false;
        mix.bass = 1.f;
        demos.push_back ({ "synth_bass.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::Rock, 18);
        settings.bass = BassStyle::RootFifth;
        settings.bpm = 118.f;
        settings.drums = false;
        Mix mix;
        mix.bassSound = SoundId::SimpleBass;
        mix.chordOn = mix.melodyOn = mix.drumOn = false;
        mix.bass = 1.f;
        demos.push_back ({ "simple_bass.wav", settings, mix });
    }
    {
        auto settings = baseDemo (Genre::Rock, 1204);
        settings.bars = 8;
        settings.drums = true;
        settings.bpm = 120.f;
        Mix mix;
        mix.chordSound = SoundId::ElectricDriven;
        mix.bassSound = SoundId::SimpleBass;
        mix.melodySound = SoundId::ElectricClean;
        mix.drumOn = true;
        demos.push_back ({ "full_mix.wav", settings, mix });
    }

    std::filesystem::create_directories (directory);
    Engine engine;
    for (const auto& demo : demos)
    {
        const auto phrase = generatePhrase (demo.settings, nullptr);
        renderPhrase (engine, phrase, demo.mix, directory + "/" + demo.filename);
    }
    return 0;
}
