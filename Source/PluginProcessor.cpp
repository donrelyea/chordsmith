#include "PluginProcessor.h"

namespace {

juce::String xmlEscape (const std::string& text)
{
    return juce::String (text);
}

void writeNotes (juce::XmlElement& parent, const char* part, const std::vector<chordsmith::NoteEvent>& notes)
{
    for (const auto& n : notes)
    {
        auto* e = parent.createNewChildElement ("N");
        e->setAttribute ("p", part);
        e->setAttribute ("pitch", n.pitch);
        e->setAttribute ("start", n.startBeat);
        e->setAttribute ("dur", n.durationBeats);
        e->setAttribute ("vel", n.velocity);
    }
}

std::vector<chordsmith::NoteEvent> readNotes (const juce::XmlElement& parent, const juce::String& part)
{
    std::vector<chordsmith::NoteEvent> notes;
    for (auto* e : parent.getChildIterator())
    {
        if (! e->hasTagName ("N") || e->getStringAttribute ("p") != part)
            continue;
        chordsmith::NoteEvent n;
        n.pitch = e->getIntAttribute ("pitch");
        n.startBeat = e->getDoubleAttribute ("start");
        n.durationBeats = e->getDoubleAttribute ("dur");
        n.velocity = e->getIntAttribute ("vel");
        notes.push_back (n);
    }
    return notes;
}

} // namespace

ChordsmithProcessor::ChordsmithProcessor()
    : juce::AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    auto settings = chordsmith::presetSettings (chordsmith::Genre::Rock);
    settings.seed = 1204;
    publish (chordsmith::generatePhrase (settings, nullptr));
    chordSound.store (static_cast<int> (settings.chordSound));
    bassSound.store (static_cast<int> (settings.bassSound));
    melodySound.store (static_cast<int> (settings.melodySound));
    drumOn.store (settings.drums);
    internalBpm.store (settings.bpm);
    displayBpm.store (settings.bpm);
}

ChordsmithProcessor::~ChordsmithProcessor() = default;

void ChordsmithProcessor::publish (chordsmith::Phrase next)
{
    auto shared = std::make_shared<const chordsmith::Phrase> (std::move (next));
    {
        const std::lock_guard<std::mutex> lock (mutex);
        phrase = std::move (shared);
    }
    generation.fetch_add (1);
    sendChangeMessage();
}

chordsmith::Phrase ChordsmithProcessor::getPhrase() const
{
    std::shared_ptr<const chordsmith::Phrase> local;
    {
        const std::lock_guard<std::mutex> lock (mutex);
        local = phrase;
    }
    return local ? *local : chordsmith::Phrase {};
}

void ChordsmithProcessor::replaceSettings (chordsmith::Settings settings, bool newSeed)
{
    settings = chordsmith::sanitize (settings);
    if (newSeed)
        settings.seed = static_cast<uint32_t> (juce::Random::getSystemRandom().nextInt (899999) + 1);
    auto current = getPhrase();
    current.settings.melodyLocked = settings.melodyLocked;
    current.settings.bassLocked = settings.bassLocked;
    auto next = chordsmith::generatePhrase (settings, current.chords.empty() ? nullptr : &current);
    chordSound.store (static_cast<int> (next.settings.chordSound));
    bassSound.store (static_cast<int> (next.settings.bassSound));
    melodySound.store (static_cast<int> (next.settings.melodySound));
    drumOn.store (next.settings.drums);
    internalBpm.store (next.settings.bpm);
    publish (std::move (next));
}

void ChordsmithProcessor::regenerateAll (bool newSeed)
{
    auto current = getPhrase();
    replaceSettings (current.settings, newSeed);
}

void ChordsmithProcessor::regenerateMelody()
{
    auto current = getPhrase();
    const auto salt = editSalt.fetch_add (1) + 1;
    publish (chordsmith::generatePhrase (current.settings, &current, chordsmith::GenerateMode::Melody, -1, salt));
}

void ChordsmithProcessor::regenerateBass()
{
    auto current = getPhrase();
    const auto salt = editSalt.fetch_add (1) + 1;
    publish (chordsmith::generatePhrase (current.settings, &current, chordsmith::GenerateMode::Bass, -1, salt));
}

void ChordsmithProcessor::regenerateChord (int index)
{
    auto current = getPhrase();
    const auto salt = editSalt.fetch_add (1) + 1;
    publish (chordsmith::generatePhrase (current.settings, &current, chordsmith::GenerateMode::OneChord, index, salt));
}

void ChordsmithProcessor::setChordLocked (int index, bool locked)
{
    auto current = getPhrase();
    if (index < 0 || index >= static_cast<int> (current.chords.size()))
        return;
    current.chords[static_cast<size_t> (index)].locked = locked;
    publish (std::move (current));
}

void ChordsmithProcessor::setMelodyLocked (bool locked)
{
    auto current = getPhrase();
    current.settings.melodyLocked = locked;
    publish (std::move (current));
}

void ChordsmithProcessor::setBassLocked (bool locked)
{
    auto current = getPhrase();
    current.settings.bassLocked = locked;
    publish (std::move (current));
}

void ChordsmithProcessor::setPartGain (chordsmith::Part part, float gain)
{
    gain = juce::jlimit (0.f, 1.25f, gain);
    if (part == chordsmith::Part::Chords)
        chordGain.store (gain);
    else if (part == chordsmith::Part::Bass)
        bassGain.store (gain);
    else if (part == chordsmith::Part::Melody)
        melodyGain.store (gain);
    else
        drumGain.store (gain);
}

void ChordsmithProcessor::setPartAudible (chordsmith::Part part, bool audible)
{
    if (part == chordsmith::Part::Chords)
        chordOn.store (audible);
    else if (part == chordsmith::Part::Bass)
        bassOn.store (audible);
    else if (part == chordsmith::Part::Melody)
        melodyOn.store (audible);
    else
        drumOn.store (audible);
}

void ChordsmithProcessor::setPartSolo (chordsmith::Part part, bool solo)
{
    if (part == chordsmith::Part::Bass)
        bassSolo.store (solo);
    else if (part == chordsmith::Part::Melody)
        melodySolo.store (solo);
    else if (part == chordsmith::Part::Drums)
        drumSolo.store (solo);
    else
        chordSolo.store (solo);
}

void ChordsmithProcessor::setPartSound (chordsmith::Part part, chordsmith::SoundId id)
{
    const int v = static_cast<int> (id);
    if (part == chordsmith::Part::Chords)
        chordSound.store (v);
    else if (part == chordsmith::Part::Bass)
        bassSound.store (v);
    else if (part == chordsmith::Part::Melody)
        melodySound.store (v);
}

void ChordsmithProcessor::setDrumsEnabled (bool enabled) { drumOn.store (enabled); }
void ChordsmithProcessor::setInternalBpm (float bpm) { internalBpm.store (juce::jlimit (40.f, 240.f, bpm)); }

float ChordsmithProcessor::getPartGain (chordsmith::Part part) const
{
    if (part == chordsmith::Part::Bass)
        return bassGain.load();
    if (part == chordsmith::Part::Melody)
        return melodyGain.load();
    if (part == chordsmith::Part::Drums)
        return drumGain.load();
    return chordGain.load();
}

bool ChordsmithProcessor::getPartAudible (chordsmith::Part part) const
{
    if (part == chordsmith::Part::Bass)
        return bassOn.load();
    if (part == chordsmith::Part::Melody)
        return melodyOn.load();
    if (part == chordsmith::Part::Drums)
        return drumOn.load();
    return chordOn.load();
}

bool ChordsmithProcessor::getPartSolo (chordsmith::Part part) const
{
    if (part == chordsmith::Part::Bass)
        return bassSolo.load();
    if (part == chordsmith::Part::Melody)
        return melodySolo.load();
    if (part == chordsmith::Part::Drums)
        return drumSolo.load();
    return chordSolo.load();
}

chordsmith::SoundId ChordsmithProcessor::getPartSound (chordsmith::Part part) const
{
    int v = chordSound.load();
    if (part == chordsmith::Part::Bass)
        v = bassSound.load();
    else if (part == chordsmith::Part::Melody)
        v = melodySound.load();
    v = juce::jlimit (0, static_cast<int> (chordsmith::SoundId::Count) - 1, v);
    return static_cast<chordsmith::SoundId> (v);
}

bool ChordsmithProcessor::getDrumsEnabled() const { return drumOn.load(); }
float ChordsmithProcessor::getInternalBpm() const { return internalBpm.load(); }

void ChordsmithProcessor::play() { internalPlaying.store (true); }
void ChordsmithProcessor::pause() { internalPlaying.store (false); }
void ChordsmithProcessor::stop()
{
    internalPlaying.store (false);
    renderBeat = 0;
    playhead.store (0);
    engine.releaseTag (1);
}
void ChordsmithProcessor::setLooping (bool shouldLoop) { looping.store (shouldLoop); }

juce::File ChordsmithProcessor::writeMidiFile (chordsmith::Part part, const juce::File& destination) const
{
    auto current = getPhrase();
    current.settings.bpm = displayBpm.load();
    const auto bytes = chordsmith::writeMidi (current, part);
    destination.getParentDirectory().createDirectory();
    destination.replaceWithData (bytes.data(), bytes.size());
    return destination;
}

void ChordsmithProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    liveScratch.reserve (128);
}

void ChordsmithProcessor::releaseResources() { engine.reset(); }

bool ChordsmithProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() && layouts.getMainInputChannelSet().isDisabled();
}

chordsmith::Mix ChordsmithProcessor::currentMix() const
{
    chordsmith::Mix mix;
    mix.chord = chordGain.load();
    mix.bass = bassGain.load();
    mix.melody = melodyGain.load();
    mix.drum = drumGain.load();
    const bool anySolo = chordSolo.load() || bassSolo.load() || melodySolo.load() || drumSolo.load();
    auto hear = [anySolo] (bool on, bool solo) { return on && (! anySolo || solo); };
    mix.chordOn = hear (chordOn.load(), chordSolo.load());
    mix.bassOn = hear (bassOn.load(), bassSolo.load());
    mix.melodyOn = hear (melodyOn.load(), melodySolo.load());
    mix.drumOn = hear (drumOn.load(), drumSolo.load());
    mix.chordSound = static_cast<chordsmith::SoundId> (juce::jlimit (0, static_cast<int> (chordsmith::SoundId::Count) - 1, chordSound.load()));
    mix.bassSound = static_cast<chordsmith::SoundId> (juce::jlimit (0, static_cast<int> (chordsmith::SoundId::Count) - 1, bassSound.load()));
    mix.melodySound = static_cast<chordsmith::SoundId> (juce::jlimit (0, static_cast<int> (chordsmith::SoundId::Count) - 1, melodySound.load()));
    return mix;
}

void ChordsmithProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    if (buffer.getNumChannels() < 2 || buffer.getNumSamples() <= 0)
        return;

    double bpm = internalBpm.load();
    bool hostPlay = false;
    double hostPpq = 0;
    if (auto* head = getPlayHead())
    {
        if (auto pos = head->getPosition())
        {
            if (auto hostBpm = pos->getBpm())
                if (*hostBpm > 1.0)
                    bpm = *hostBpm;
            hostPlay = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition())
                hostPpq = *ppq;
        }
    }
    hostPlaying.store (hostPlay);
    displayBpm.store (static_cast<float> (bpm));

    engine.setMix (currentMix());
    std::shared_ptr<const chordsmith::Phrase> local;
    {
        const std::lock_guard<std::mutex> lock (mutex);
        local = phrase;
    }
    if (! local)
        return;

    liveScratch.clear();
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (msg.isNoteOn())
            liveScratch.push_back ({ meta.samplePosition, chordsmith::Part::Chords, msg.getNoteNumber(), msg.getVelocity(), 2u });
        else if (msg.isNoteOff())
            liveScratch.push_back ({ meta.samplePosition, chordsmith::Part::Chords, msg.getNoteNumber(), 0, 2u });
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            engine.releaseTag (2);
    }

    const bool run = hostPlay || internalPlaying.load();
    const double bps = (bpm / 60.0) / getSampleRate();
    double start = renderBeat;
    if (hostPlay)
    {
        const double len = chordsmith::phraseLengthBeats (local->settings);
        start = std::fmod (hostPpq, len);
        if (start < 0)
            start += len;
    }

    double outBeat = start;
    const bool still = engine.renderPhrase (buffer.getWritePointer (0), buffer.getWritePointer (1), buffer.getNumSamples(),
                                             *local, start, bps, looping.load(), liveScratch.data(),
                                             static_cast<int> (liveScratch.size()), &outBeat, run);
    if (! hostPlay)
    {
        renderBeat = outBeat;
        if (run && ! still && ! looping.load())
            internalPlaying.store (false);
    }
    else
        renderBeat = outBeat;
    playhead.store (run ? start : renderBeat);
}

void ChordsmithProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto current = getPhrase();
    juce::XmlElement xml ("Chordsmith");
    xml.setAttribute ("chordGain", chordGain.load());
    xml.setAttribute ("bassGain", bassGain.load());
    xml.setAttribute ("melodyGain", melodyGain.load());
    xml.setAttribute ("drumGain", drumGain.load());
    xml.setAttribute ("chordOn", chordOn.load());
    xml.setAttribute ("bassOn", bassOn.load());
    xml.setAttribute ("melodyOn", melodyOn.load());
    xml.setAttribute ("drumOn", drumOn.load());
    xml.setAttribute ("chordSolo", chordSolo.load());
    xml.setAttribute ("bassSolo", bassSolo.load());
    xml.setAttribute ("melodySolo", melodySolo.load());
    xml.setAttribute ("drumSolo", drumSolo.load());
    xml.setAttribute ("chordSound", chordSound.load());
    xml.setAttribute ("bassSound", bassSound.load());
    xml.setAttribute ("melodySound", melodySound.load());
    xml.setAttribute ("bpm", internalBpm.load());
    xml.setAttribute ("loop", looping.load());

    auto* settings = xml.createNewChildElement ("Settings");
    const auto& s = current.settings;
    settings->setAttribute ("key", s.keyRoot);
    settings->setAttribute ("scale", static_cast<int> (s.scale));
    settings->setAttribute ("bars", s.bars);
    settings->setAttribute ("cpb", s.chordsPerBar);
    settings->setAttribute ("complexity", s.complexity);
    settings->setAttribute ("spread", s.spread);
    settings->setAttribute ("genre", static_cast<int> (s.genre));
    settings->setAttribute ("seed", static_cast<int> (s.seed));
    settings->setAttribute ("swing", s.swing);
    settings->setAttribute ("density", s.density);
    settings->setAttribute ("contour", static_cast<int> (s.contour));
    settings->setAttribute ("melodyLow", s.melodyLow);
    settings->setAttribute ("melodyHigh", s.melodyHigh);
    settings->setAttribute ("bass", static_cast<int> (s.bass));
    settings->setAttribute ("rhythm", static_cast<int> (s.rhythm));
    settings->setAttribute ("drums", s.drums);
    settings->setAttribute ("voicingLow", s.voicingLow);
    settings->setAttribute ("voicingHigh", s.voicingHigh);
    settings->setAttribute ("melodyLocked", s.melodyLocked);
    settings->setAttribute ("bassLocked", s.bassLocked);

    for (const auto& c : current.chords)
    {
        auto* e = xml.createNewChildElement ("Chord");
        e->setAttribute ("root", c.root);
        e->setAttribute ("quality", static_cast<int> (c.quality));
        e->setAttribute ("bass", c.bass);
        e->setAttribute ("locked", c.locked);
        e->setAttribute ("start", c.startBeat);
        e->setAttribute ("length", c.lengthBeats);
        e->setAttribute ("symbol", xmlEscape (c.symbol));
        e->setAttribute ("roman", xmlEscape (c.roman));
        juce::String notes;
        for (size_t i = 0; i < c.voicing.size(); ++i)
        {
            if (i)
                notes << " ";
            notes << c.voicing[i];
        }
        e->setAttribute ("notes", notes);
    }
    writeNotes (xml, "c", current.chordNotes);
    writeNotes (xml, "b", current.bassNotes);
    writeNotes (xml, "m", current.melodyNotes);
    writeNotes (xml, "d", current.drumNotes);
    copyXmlToBinary (xml, destData);
}

void ChordsmithProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("Chordsmith"))
        return;

    chordGain.store (static_cast<float> (xml->getDoubleAttribute ("chordGain", chordGain.load())));
    bassGain.store (static_cast<float> (xml->getDoubleAttribute ("bassGain", bassGain.load())));
    melodyGain.store (static_cast<float> (xml->getDoubleAttribute ("melodyGain", melodyGain.load())));
    drumGain.store (static_cast<float> (xml->getDoubleAttribute ("drumGain", drumGain.load())));
    chordOn.store (xml->getBoolAttribute ("chordOn", true));
    bassOn.store (xml->getBoolAttribute ("bassOn", true));
    melodyOn.store (xml->getBoolAttribute ("melodyOn", true));
    drumOn.store (xml->getBoolAttribute ("drumOn", true));
    chordSolo.store (xml->getBoolAttribute ("chordSolo", false));
    bassSolo.store (xml->getBoolAttribute ("bassSolo", false));
    melodySolo.store (xml->getBoolAttribute ("melodySolo", false));
    drumSolo.store (xml->getBoolAttribute ("drumSolo", false));
    chordSound.store (xml->getIntAttribute ("chordSound", chordSound.load()));
    bassSound.store (xml->getIntAttribute ("bassSound", bassSound.load()));
    melodySound.store (xml->getIntAttribute ("melodySound", melodySound.load()));
    internalBpm.store (static_cast<float> (xml->getDoubleAttribute ("bpm", internalBpm.load())));
    looping.store (xml->getBoolAttribute ("loop", true));

    chordsmith::Phrase next;
    if (auto* settings = xml->getChildByName ("Settings"))
    {
        auto& s = next.settings;
        s.keyRoot = settings->getIntAttribute ("key");
        s.scale = static_cast<chordsmith::ScaleType> (settings->getIntAttribute ("scale"));
        s.bars = settings->getIntAttribute ("bars", 8);
        s.chordsPerBar = settings->getIntAttribute ("cpb", 1);
        s.complexity = static_cast<float> (settings->getDoubleAttribute ("complexity", 0.3));
        s.spread = static_cast<float> (settings->getDoubleAttribute ("spread", 0.3));
        s.genre = static_cast<chordsmith::Genre> (settings->getIntAttribute ("genre"));
        s.seed = static_cast<uint32_t> (settings->getIntAttribute ("seed", 1));
        s.swing = static_cast<float> (settings->getDoubleAttribute ("swing"));
        s.density = static_cast<float> (settings->getDoubleAttribute ("density", 0.4));
        s.contour = static_cast<chordsmith::Contour> (settings->getIntAttribute ("contour"));
        s.melodyLow = settings->getIntAttribute ("melodyLow", 60);
        s.melodyHigh = settings->getIntAttribute ("melodyHigh", 81);
        s.bass = static_cast<chordsmith::BassStyle> (settings->getIntAttribute ("bass"));
        s.rhythm = static_cast<chordsmith::ChordRhythm> (settings->getIntAttribute ("rhythm"));
        s.drums = settings->getBoolAttribute ("drums", true);
        s.voicingLow = settings->getIntAttribute ("voicingLow", 48);
        s.voicingHigh = settings->getIntAttribute ("voicingHigh", 76);
        s.melodyLocked = settings->getBoolAttribute ("melodyLocked");
        s.bassLocked = settings->getBoolAttribute ("bassLocked");
        s.chordSound = static_cast<chordsmith::SoundId> (chordSound.load());
        s.bassSound = static_cast<chordsmith::SoundId> (bassSound.load());
        s.melodySound = static_cast<chordsmith::SoundId> (melodySound.load());
        s.bpm = internalBpm.load();
        s = chordsmith::sanitize (s);
    }

    for (auto* e : xml->getChildIterator())
    {
        if (! e->hasTagName ("Chord"))
            continue;
        chordsmith::Chord c;
        c.root = e->getIntAttribute ("root");
        c.quality = static_cast<chordsmith::Quality> (e->getIntAttribute ("quality"));
        c.bass = e->getIntAttribute ("bass");
        c.locked = e->getBoolAttribute ("locked");
        c.startBeat = e->getDoubleAttribute ("start");
        c.lengthBeats = e->getDoubleAttribute ("length", 4);
        c.symbol = e->getStringAttribute ("symbol").toStdString();
        c.roman = e->getStringAttribute ("roman").toStdString();
        for (auto token : juce::StringArray::fromTokens (e->getStringAttribute ("notes"), " ", ""))
            if (token.isNotEmpty())
                c.voicing.push_back (token.getIntValue());
        next.chords.push_back (std::move (c));
    }
    next.chordNotes = readNotes (*xml, "c");
    next.bassNotes = readNotes (*xml, "b");
    next.melodyNotes = readNotes (*xml, "m");
    next.drumNotes = readNotes (*xml, "d");
    if (next.chords.empty())
        return;
    publish (std::move (next));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ChordsmithProcessor();
}
