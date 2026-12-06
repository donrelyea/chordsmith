#include "Theory/MusicTheory.h"

#include <algorithm>
#include <cmath>

namespace chordsmith {
namespace {

void write16 (std::vector<uint8_t>& o, uint16_t v)
{
    o.push_back (static_cast<uint8_t> ((v >> 8) & 0xff));
    o.push_back (static_cast<uint8_t> (v & 0xff));
}

void write32 (std::vector<uint8_t>& o, uint32_t v)
{
    o.push_back (static_cast<uint8_t> ((v >> 24) & 0xff));
    o.push_back (static_cast<uint8_t> ((v >> 16) & 0xff));
    o.push_back (static_cast<uint8_t> ((v >> 8) & 0xff));
    o.push_back (static_cast<uint8_t> (v & 0xff));
}

void writeVLQ (std::vector<uint8_t>& o, uint32_t value)
{
    uint32_t buffer = value & 0x7fu;
    while ((value >>= 7) != 0)
    {
        buffer <<= 8;
        buffer |= (value & 0x7fu) | 0x80u;
    }
    while (true)
    {
        o.push_back (static_cast<uint8_t> (buffer & 0xffu));
        if ((buffer & 0x80u) != 0)
            buffer >>= 8;
        else
            break;
    }
}

struct Event {
    uint32_t tick = 0;
    int order = 1;
    std::vector<uint8_t> bytes;
};

void addBytes (Event& e, std::initializer_list<uint8_t> b)
{
    e.bytes.insert (e.bytes.end(), b.begin(), b.end());
}

Event metaText (uint32_t tick, uint8_t type, const std::string& text, int order)
{
    Event e;
    e.tick = tick;
    e.order = order;
    e.bytes.push_back (0xff);
    e.bytes.push_back (type);
    writeVLQ (e.bytes, static_cast<uint32_t> (text.size()));
    e.bytes.insert (e.bytes.end(), text.begin(), text.end());
    return e;
}

uint32_t toTick (double beat)
{
    if (beat <= 0)
        return 0;
    return static_cast<uint32_t> (std::llround (beat * 960.0));
}

void addNotes (std::vector<Event>& ev, const std::vector<NoteEvent>& notes, int channel)
{
    for (const auto& n : notes)
    {
        const int pitch = std::clamp (n.pitch, 0, 127);
        const int vel = std::clamp (n.velocity, 1, 127);
        const uint32_t on = toTick (n.startBeat);
        uint32_t off = toTick (n.startBeat + std::max (0.05, n.durationBeats));
        if (off <= on)
            off = on + 1;
        Event a;
        a.tick = on;
        a.order = 2;
        addBytes (a, { static_cast<uint8_t> (0x90 | (channel & 0x0f)), static_cast<uint8_t> (pitch), static_cast<uint8_t> (vel) });
        ev.push_back (std::move (a));
        Event b;
        b.tick = off;
        b.order = 0;
        addBytes (b, { static_cast<uint8_t> (0x80 | (channel & 0x0f)), static_cast<uint8_t> (pitch), 0 });
        ev.push_back (std::move (b));
    }
}

std::vector<uint8_t> encodeTrack (std::vector<Event> ev)
{
    std::sort (ev.begin(), ev.end(), [] (const Event& a, const Event& b) {
        if (a.tick != b.tick)
            return a.tick < b.tick;
        return a.order < b.order;
    });
    std::vector<uint8_t> data;
    uint32_t last = 0;
    for (const auto& e : ev)
    {
        const uint32_t delta = e.tick >= last ? e.tick - last : 0;
        writeVLQ (data, delta);
        last = std::max (last, e.tick);
        data.insert (data.end(), e.bytes.begin(), e.bytes.end());
    }
    uint32_t endTick = last;
    writeVLQ (data, 0);
    data.push_back (0xff);
    data.push_back (0x2f);
    data.push_back (0x00);
    (void) endTick;

    std::vector<uint8_t> chunk;
    chunk.push_back ('M');
    chunk.push_back ('T');
    chunk.push_back ('r');
    chunk.push_back ('k');
    write32 (chunk, static_cast<uint32_t> (data.size()));
    chunk.insert (chunk.end(), data.begin(), data.end());
    return chunk;
}

std::vector<Event> tempoTrack (const Phrase& phrase, const std::string& name)
{
    std::vector<Event> ev;
    const float bpm = std::clamp (phrase.settings.bpm, 40.f, 240.f);
    const uint32_t us = static_cast<uint32_t> (std::llround (60000000.0 / static_cast<double> (bpm)));
    Event tempo;
    tempo.tick = 0;
    tempo.order = 0;
    tempo.bytes = { 0xff, 0x51, 0x03, static_cast<uint8_t> ((us >> 16) & 0xff), static_cast<uint8_t> ((us >> 8) & 0xff),
                    static_cast<uint8_t> (us & 0xff) };
    ev.push_back (std::move (tempo));
    Event sig;
    sig.tick = 0;
    sig.order = 1;
    sig.bytes = { 0xff, 0x58, 0x04, 0x04, 0x02, 0x18, 0x08 };
    ev.push_back (std::move (sig));
    ev.push_back (metaText (0, 0x03, name, 2));
    return ev;
}

std::vector<Event> chordMarkers (const Phrase& phrase)
{
    std::vector<Event> ev;
    for (const auto& c : phrase.chords)
        ev.push_back (metaText (toTick (c.startBeat), 0x06, c.symbol, 1));
    return ev;
}

} // namespace

std::vector<uint8_t> writeMidi (const Phrase& phrase, Part part)
{
    const bool multi = part == Part::All;
    std::vector<std::vector<uint8_t>> tracks;

    if (multi)
    {
        auto meta = tempoTrack (phrase, "Chordsmith");
        tracks.push_back (encodeTrack (std::move (meta)));

        auto chords = chordMarkers (phrase);
        addNotes (chords, phrase.chordNotes, 0);
        tracks.push_back (encodeTrack (std::move (chords)));

        auto bass = std::vector<Event> {};
        bass.push_back (metaText (0, 0x03, "Bass", 0));
        addNotes (bass, phrase.bassNotes, 1);
        tracks.push_back (encodeTrack (std::move (bass)));

        auto melody = std::vector<Event> {};
        melody.push_back (metaText (0, 0x03, "Melody", 0));
        addNotes (melody, phrase.melodyNotes, 2);
        tracks.push_back (encodeTrack (std::move (melody)));

        if (! phrase.drumNotes.empty())
        {
            auto drums = std::vector<Event> {};
            drums.push_back (metaText (0, 0x03, "Drums", 0));
            addNotes (drums, phrase.drumNotes, 9);
            tracks.push_back (encodeTrack (std::move (drums)));
        }
    }
    else
    {
        const std::vector<NoteEvent>* notes = &phrase.chordNotes;
        int channel = 0;
        std::string name = "Chords";
        if (part == Part::Bass)
        {
            notes = &phrase.bassNotes;
            channel = 1;
            name = "Bass";
        }
        else if (part == Part::Melody)
        {
            notes = &phrase.melodyNotes;
            channel = 2;
            name = "Melody";
        }
        else if (part == Part::Drums)
        {
            notes = &phrase.drumNotes;
            channel = 9;
            name = "Drums";
        }
        auto ev = tempoTrack (phrase, "Chordsmith " + name);
        if (part == Part::Chords)
        {
            auto markers = chordMarkers (phrase);
            ev.insert (ev.end(), markers.begin(), markers.end());
        }
        addNotes (ev, *notes, channel);
        tracks.push_back (encodeTrack (std::move (ev)));
    }

    std::vector<uint8_t> file;
    file.push_back ('M');
    file.push_back ('T');
    file.push_back ('h');
    file.push_back ('d');
    write32 (file, 6);
    write16 (file, static_cast<uint16_t> (multi ? 1 : 0));
    write16 (file, static_cast<uint16_t> (tracks.size()));
    write16 (file, 960);
    for (const auto& t : tracks)
        file.insert (file.end(), t.begin(), t.end());
    return file;
}

} // namespace chordsmith
