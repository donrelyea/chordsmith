#include "Theory/MusicTheory.h"
#include "Ui/WindowPlacement.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check (bool cond, const char* expr, int line)
{
    if (! cond)
    {
        std::cerr << "FAIL " << line << ": " << expr << "\n";
        ++failures;
    }
}

#define CHECK(cond) check (static_cast<bool> (cond), #cond, __LINE__)

int read16 (const std::vector<uint8_t>& b, size_t i)
{
    return (b[i] << 8) | b[i + 1];
}

int read32 (const std::vector<uint8_t>& b, size_t i)
{
    return (b[i] << 24) | (b[i + 1] << 16) | (b[i + 2] << 8) | b[i + 3];
}

struct MidiNote {
    int tick;
    int channel;
    int pitch;
    int velocity;
    bool on;
};

bool parseMidi (const std::vector<uint8_t>& b, int& format, int& ntrks, int& division, std::vector<MidiNote>& notes, uint32_t& tempoUs)
{
    notes.clear();
    tempoUs = 0;
    if (b.size() < 14)
        return false;
    if (b[0] != 'M' || b[1] != 'T' || b[2] != 'h' || b[3] != 'd')
        return false;
    if (read32 (b, 4) != 6)
        return false;
    format = read16 (b, 8);
    ntrks = read16 (b, 10);
    division = read16 (b, 12);
    size_t pos = 14;
    int tracksRead = 0;
    while (pos + 8 <= b.size() && tracksRead < ntrks)
    {
        if (b[pos] != 'M' || b[pos + 1] != 'T' || b[pos + 2] != 'r' || b[pos + 3] != 'k')
            return false;
        const int len = read32 (b, pos + 4);
        pos += 8;
        if (len < 0 || pos + static_cast<size_t> (len) > b.size())
            return false;
        const size_t end = pos + static_cast<size_t> (len);
        uint32_t tick = 0;
        bool sawEnd = false;
        while (pos < end)
        {
            uint32_t vlq = 0;
            int guard = 0;
            while (pos < end && guard++ < 5)
            {
                const uint8_t byte = b[pos++];
                vlq = (vlq << 7) | (byte & 0x7f);
                if ((byte & 0x80) == 0)
                    break;
            }
            tick += vlq;
            if (pos >= end)
                return false;
            uint8_t status = b[pos++];
            if (status == 0xff)
            {
                if (pos >= end)
                    return false;
                const uint8_t type = b[pos++];
                uint32_t mlen = 0;
                guard = 0;
                while (pos < end && guard++ < 5)
                {
                    const uint8_t byte = b[pos++];
                    mlen = (mlen << 7) | (byte & 0x7f);
                    if ((byte & 0x80) == 0)
                        break;
                }
                if (pos + mlen > end)
                    return false;
                if (type == 0x51 && mlen == 3)
                {
                    tempoUs = (static_cast<uint32_t> (b[pos]) << 16) | (static_cast<uint32_t> (b[pos + 1]) << 8)
                              | b[pos + 2];
                }
                if (type == 0x2f)
                    sawEnd = true;
                pos += mlen;
            }
            else if (status == 0xf0 || status == 0xf7)
            {
                uint32_t mlen = 0;
                guard = 0;
                while (pos < end && guard++ < 5)
                {
                    const uint8_t byte = b[pos++];
                    mlen = (mlen << 7) | (byte & 0x7f);
                    if ((byte & 0x80) == 0)
                        break;
                }
                if (pos + mlen > end)
                    return false;
                pos += mlen;
            }
            else
            {
                const int dataBytes = ((status & 0xf0) == 0xc0 || (status & 0xf0) == 0xd0) ? 1 : 2;
                if (pos + static_cast<size_t> (dataBytes) > end)
                    return false;
                const int d1 = b[pos++];
                const int d2 = dataBytes == 2 ? b[pos++] : 0;
                if ((status & 0xf0) == 0x90 || (status & 0xf0) == 0x80)
                {
                    MidiNote n;
                    n.tick = static_cast<int> (tick);
                    n.channel = status & 0x0f;
                    n.pitch = d1;
                    n.velocity = d2;
                    n.on = (status & 0xf0) == 0x90 && d2 > 0;
                    notes.push_back (n);
                }
            }
        }
        if (! sawEnd)
            return false;
        ++tracksRead;
    }
    return tracksRead == ntrks;
}

bool pcsEqual (const std::vector<int>& got, std::initializer_list<int> exp)
{
    if (got.size() != exp.size())
        return false;
    size_t i = 0;
    for (int e : exp)
        if (got[i++] != e)
            return false;
    return true;
}

chordsmith::PlacementInput windowOn (chordsmith::ScreenRect frame, int titleHeight, int minW = 1100, int minH = 700)
{
    chordsmith::PlacementInput input;
    input.frame = frame;
    input.editorBounds = frame;
    const int title = std::max (1, std::min (titleHeight, frame.h));
    input.titleBar = { frame.x, frame.y, frame.w, title };
    input.editorMinWidth = minW;
    input.editorMinHeight = minH;
    return input;
}

void testWindowPlacement()
{
    using chordsmith::ScreenRect;
    using chordsmith::WorkArea;

    const WorkArea laptop { { 0, 25, 1440, 800 }, true };
    const WorkArea side { { 1440, 0, 1920, 1080 }, false };
    const WorkArea displays[] = { laptop, side };

    // Reachable on the secondary display, including a window that hangs off its right edge.
    {
        const auto hung = windowOn ({ 2500, 80, 1280, 820 }, 28);
        const auto plan = chordsmith::planWindowPlacement (hung, displays, 2);
        CHECK (! plan.moveFrame);
        CHECK (plan.titleReachable);
        CHECK (! plan.resizeEditor);
    }

    // Fully on the left-hand monitor, which is not the primary.
    {
        const WorkArea left { { -1920, 0, 1920, 1080 }, false };
        const WorkArea primary { { 0, 0, 1920, 1080 }, true };
        const WorkArea pair[] = { primary, left };
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ -1500, 100, 800, 600 }, 28, 640, 480), pair, 2);
        CHECK (! plan.moveFrame);
        CHECK (plan.titleReachable);
    }

    // Saved on a disconnected ultrawide: completely off every work area, so it
    // is centered on the nearest (only) display rather than left at the edge.
    {
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 5000, 100, 1000, 600 }, 28, 640, 480), &laptop, 1);
        CHECK (plan.moveFrame);
        CHECK (! plan.titleReachable);
        CHECK (plan.frame.w == 1000);
        CHECK (plan.frame.h == 600);
        CHECK (plan.frame.x == laptop.bounds.x + (laptop.bounds.w - 1000) / 2);
        CHECK (plan.frame.y == laptop.bounds.y + (laptop.bounds.h - 600) / 2);
        CHECK (! plan.resizeEditor);
    }

    // Closer to the secondary display than the primary when nothing intersects.
    {
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 4000, 40, 800, 600 }, 28, 640, 480), displays, 2);
        CHECK (plan.moveFrame);
        CHECK (plan.frame.x >= side.bounds.x);
        CHECK (plan.frame.right() <= side.bounds.right());
        CHECK (plan.frame.y >= side.bounds.y);
        CHECK (plan.frame.bottom() <= side.bounds.bottom());
    }

    // Only a sliver of the title bar remains on screen: nudge onto that display.
    {
        const WorkArea desk { { 0, 0, 1920, 1080 }, true };
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 1900, 100, 1280, 820 }, 22), &desk, 1);
        CHECK (plan.moveFrame);
        CHECK (! plan.titleReachable);
        CHECK (plan.frame == (ScreenRect { 1920 - 1280, 100, 1280, 820 }));

        // 80px of the title bar is enough to grab; one pixel less is not.
        const auto reachable = chordsmith::planWindowPlacement (windowOn ({ 1920 - 80, 100, 1280, 820 }, 22), &desk, 1);
        CHECK (! reachable.moveFrame);
        CHECK (reachable.titleReachable);
        const auto shortGrab = chordsmith::planWindowPlacement (windowOn ({ 1920 - 79, 100, 1280, 820 }, 22), &desk, 1);
        CHECK (shortGrab.moveFrame);
        CHECK (! shortGrab.titleReachable);

        // Four pixels of the title bar peeking under the top edge is not a grab.
        const auto peeking = chordsmith::planWindowPlacement (windowOn ({ 100, -18, 1280, 820 }, 22), &desk, 1);
        CHECK (peeking.moveFrame);
        CHECK (! peeking.titleReachable);
        CHECK (peeking.frame.y == 0);
        CHECK (peeking.frame.x == 100);
    }

    // Title bar still has a comfortable grab, even though the body hangs off.
    {
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 3000, 40, 1280, 820 }, 28), &side, 1);
        CHECK (! plan.moveFrame);
        CHECK (plan.titleReachable);
    }

    // Title bar is up in the menu bar. The body is on screen, but it cannot be dragged.
    {
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 100, 0, 1280, 700 }, 22, 640, 480), &laptop, 1);
        CHECK (plan.moveFrame);
        CHECK (plan.frame.y == laptop.bounds.y);
        CHECK (plan.frame.x == 100);
        CHECK (plan.frame.h == 700);
    }

    // Default size is taller than the only work area: shrink and keep the resize floor.
    {
        const WorkArea small { { 0, 40, 1280, 720 }, true };
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 10, 40, 1280, 820 }, 28), &small, 1);
        CHECK (plan.moveFrame);
        CHECK (plan.titleReachable);
        CHECK (plan.frame.w == 1280);
        CHECK (plan.frame.h == 720);
        CHECK (plan.frame.x == 0);
        CHECK (plan.frame.y == 40);
        CHECK (plan.resizeEditor);
        CHECK (plan.editorWidth == 1280);
        CHECK (plan.editorHeight == 720);
        CHECK (plan.editorMinWidth == 1100);
        CHECK (plan.editorMinHeight == 700);
    }

    // Work area smaller than the nominal minimum: the window may go below that minimum.
    {
        const WorkArea tiny { { 0, 0, 1000, 600 }, true };
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 0, 0, 1280, 820 }, 28), &tiny, 1);
        CHECK (plan.moveFrame);
        CHECK (plan.frame.w == 1000);
        CHECK (plan.frame.h == 600);
        CHECK (plan.resizeEditor);
        CHECK (plan.editorWidth == 1000);
        CHECK (plan.editorHeight == 600);
        CHECK (plan.editorMinWidth == 1000);
        CHECK (plan.editorMinHeight == 600);
    }

    // A window that genuinely spans two monitors is left where it is.
    {
        const WorkArea left { { 0, 0, 1920, 1080 }, true };
        const WorkArea right { { 1920, 0, 1920, 1080 }, false };
        const WorkArea pair[] = { left, right };
        const auto plan = chordsmith::planWindowPlacement (windowOn ({ 100, 100, 3000, 800 }, 28, 640, 480), pair, 2);
        CHECK (! plan.moveFrame);
        CHECK (plan.titleReachable);
    }

    // Docked inside a much larger host window: never steal that window.
    {
        auto docked = windowOn ({ -4000, -200, 3000, 1800 }, 28);
        docked.editorBounds = { -3600, -80, 1280, 820 };
        const auto plan = chordsmith::planWindowPlacement (docked, &laptop, 1);
        CHECK (! plan.moveFrame);
        CHECK (! plan.resizeEditor);
    }

    // Coordinate mismatch between the editor and the frame: do nothing.
    {
        auto mismatch = windowOn ({ 5000, 5000, 400, 300 }, 28, 200, 150);
        mismatch.editorBounds = { 0, 0, 400, 300 };
        const auto plan = chordsmith::planWindowPlacement (mismatch, &laptop, 1);
        CHECK (! plan.moveFrame);
    }

    // No editor yet, or no displays: do nothing.
    {
        auto pending = windowOn ({ 10, 10, 800, 600 }, 28, 640, 480);
        pending.editorBounds = {};
        CHECK (! chordsmith::planWindowPlacement (pending, &laptop, 1).moveFrame);
        CHECK (! chordsmith::planWindowPlacement (windowOn ({ 5000, 0, 800, 600 }, 28, 640, 480), nullptr, 0).moveFrame);
    }

    // A floating host chrome that is not the plugin view still gets moved, but the
    // editor component is not resized to match that larger window.
    {
        auto loose = windowOn ({ 4000, 100, 1600, 1000 }, 28);
        loose.editorBounds = { 4010, 180, 1280, 820 };
        const auto plan = chordsmith::planWindowPlacement (loose, &laptop, 1);
        CHECK (plan.moveFrame);
        CHECK (! plan.resizeEditor);
        CHECK (plan.frame.right() <= laptop.bounds.right());
        CHECK (plan.frame.bottom() <= laptop.bounds.bottom());
    }

    // Fixed aspect ratio is preserved while fitting a smaller work area.
    {
        const WorkArea square { { 0, 0, 800, 800 }, true };
        auto wide = windowOn ({ -2000, 0, 1000, 500 }, 20, 200, 100);
        wide.aspect = 2.f;
        const auto plan = chordsmith::planWindowPlacement (wide, &square, 1);
        CHECK (plan.moveFrame);
        CHECK (plan.frame.w == 800);
        CHECK (plan.frame.h == 400);
        CHECK (plan.frame.x == (800 - 800) / 2);
        CHECK (plan.frame.y == (800 - 400) / 2);
    }

    // Initial content size stays at the default when any connected display can hold it,
    // and shrinks only when every display is smaller.
    {
        const auto open = chordsmith::fitContentToWorkAreas (1280, 820, 1100, 700, 2200, 1500, displays, 2, 0, 40);
        CHECK (open.width == 1280);
        CHECK (open.height == 820);
        CHECK (open.minWidth == 1100);
        CHECK (open.minHeight == 700);

        const auto cramped = chordsmith::fitContentToWorkAreas (1280, 820, 1100, 700, 2200, 1500, &laptop, 1, 0, 40);
        CHECK (cramped.width == 1280);
        CHECK (cramped.height == 800 - 40);
        CHECK (cramped.minWidth == 1100);
        CHECK (cramped.minHeight == 700);

        const WorkArea tiny { { 0, 0, 1000, 640 }, true };
        const auto tighter = chordsmith::fitContentToWorkAreas (1280, 820, 1100, 700, 2200, 1500, &tiny, 1, 0, 40);
        CHECK (tighter.width == 1000);
        CHECK (tighter.height == 600);
        CHECK (tighter.minWidth == 1000);
        CHECK (tighter.minHeight == 600);

        const auto headless = chordsmith::fitContentToWorkAreas (1280, 820, 1100, 700, 2200, 1500, nullptr, 0, 0, 40);
        CHECK (headless.width == 1280);
        CHECK (headless.height == 820);
    }
}

} // namespace

int main()
{
    testWindowPlacement();

    using namespace chordsmith;

    int iv[8] = {};
    CHECK (scaleIntervals (ScaleType::Major, iv, 8));
    CHECK (iv[0] == 0 && iv[1] == 2 && iv[2] == 4 && iv[3] == 5 && iv[4] == 7 && iv[5] == 9 && iv[6] == 11);
    CHECK (pcsEqual (scalePitchClasses (ScaleType::NaturalMinor, 9), { 9, 11, 0, 2, 4, 5, 7 }));
    CHECK (pcsEqual (scalePitchClasses (ScaleType::HarmonicMinor, 9), { 9, 11, 0, 2, 4, 5, 8 }));
    CHECK (scaleContainsNote (ScaleType::Major, 0, 60));
    CHECK (! scaleContainsNote (ScaleType::Major, 0, 61));
    CHECK (scaleContainsPc (ScaleType::Dorian, 2, 2));
    CHECK (scaleContainsPc (ScaleType::Dorian, 2, 11)); // D dorian: D E F G A B C
    CHECK (! scaleContainsPc (ScaleType::Dorian, 2, 6));
    CHECK (scaleLength (ScaleType::Blues) == 6);
    CHECK (scaleLength (ScaleType::MajorPentatonic) == 5);
    CHECK (std::string (scaleName (ScaleType::MixolydianFlat6)) == "Mixolydian b6");

    const ScaleType modes[] = { ScaleType::Major,     ScaleType::NaturalMinor, ScaleType::Dorian,
                                ScaleType::Phrygian,  ScaleType::Lydian,       ScaleType::Mixolydian,
                                ScaleType::Aeolian,   ScaleType::HarmonicMinor, ScaleType::MelodicMinor,
                                ScaleType::PhrygianDominant, ScaleType::MixolydianFlat6, ScaleType::HarmonicMajor };
    for (auto m : modes)
        CHECK (scaleLength (m) == 7);

    CHECK (diatonicTriad (ScaleType::Major, 0) == Quality::Major);
    CHECK (diatonicTriad (ScaleType::Major, 1) == Quality::Minor);
    CHECK (diatonicTriad (ScaleType::Major, 4) == Quality::Major);
    CHECK (diatonicTriad (ScaleType::Major, 6) == Quality::Dim);
    CHECK (diatonicSeventh (ScaleType::Major, 0) == Quality::Maj7);
    CHECK (diatonicSeventh (ScaleType::Major, 4) == Quality::Dom7);
    CHECK (diatonicSeventh (ScaleType::Major, 1) == Quality::Min7);
    CHECK (diatonicSeventh (ScaleType::Major, 6) == Quality::Min7b5);
    CHECK (diatonicTriad (ScaleType::HarmonicMinor, 4) == Quality::Major);
    CHECK (diatonicSeventh (ScaleType::HarmonicMinor, 4) == Quality::Dom7);
    CHECK (diatonicTriad (ScaleType::NaturalMinor, 4) == Quality::Minor);

    CHECK (chordSymbol (9, Quality::Min7, 9, 0, ScaleType::Major) == "Am7");
    CHECK (chordSymbol (5, Quality::Maj9, 5, 0, ScaleType::Major) == "Fmaj9");
    CHECK (chordSymbol (4, Quality::Dom7, 8, 0, ScaleType::Major) == "E7/G#");
    CHECK (romanNumeral (9, Quality::Min7, 0, ScaleType::Major) == "vi7");
    CHECK (romanNumeral (5, Quality::Maj9, 0, ScaleType::Major) == "IVmaj9");
    CHECK (romanNumeral (4, Quality::Dom7, 0, ScaleType::Major) == "V7/vi");
    CHECK (romanNumeral (7, Quality::Dom7, 0, ScaleType::Major) == "V7");
    CHECK (romanNumeral (10, Quality::Major, 0, ScaleType::Major) == "bVII");
    CHECK (romanNumeral (2, Quality::Dom7, 0, ScaleType::Major) == "V7/V");
    CHECK (pcsEqual (chordPitchClasses (9, Quality::Min7), { 9, 0, 4, 7 }));
    CHECK (pcsEqual (chordPitchClasses (5, Quality::Maj9), { 5, 9, 0, 4, 7 }));
    CHECK (pcsEqual (chordPitchClasses (4, Quality::Dom7), { 4, 8, 11, 2 }));

    auto close = voiceLead ({}, 0, Quality::Major, 48, 76, 0.f);
    CHECK (close.size() >= 3);
    CHECK (close.back() - close.front() <= 14);
    for (int n : close)
    {
        CHECK (n >= 48 && n <= 76);
        CHECK (n % 12 == 0 || n % 12 == 4 || n % 12 == 7);
    }
    auto led = voiceLead (close, 5, Quality::Major, 48, 76, 0.1f);
    CHECK (! led.empty());
    int move = 0;
    int counted = 0;
    for (int n : led)
    {
        CHECK (n >= 48 && n <= 76);
        CHECK (n % 12 == 5 || n % 12 == 9 || n % 12 == 0);
        int best = 99;
        for (int p : close)
            best = std::min (best, std::abs (p - n));
        move += best;
        ++counted;
        CHECK (best <= 12);
    }
    if (counted > 0)
        CHECK (move / counted <= 7);

    CHECK (std::abs (swungBeat (0.0, 1.f) - 0.0) < 1.0e-9);
    CHECK (std::abs (swungBeat (0.5, 1.f) - (0.5 + 1.0 / 6.0)) < 1.0e-9);
    CHECK (std::abs (swungBeat (1.0, 1.f) - 1.0) < 1.0e-9);
    CHECK (std::abs (swungBeat (1.5, 0.5f) - (1.5 + 0.5 / 6.0)) < 1.0e-9);

    Settings s;
    s.keyRoot = 0;
    s.scale = ScaleType::Major;
    s.bars = 8;
    s.chordsPerBar = 1;
    s.complexity = 0.f;
    s.spread = 0.2f;
    s.genre = Genre::Rock;
    s.seed = 42;
    s.swing = 0.f;
    s.density = 0.55f;
    s.melodyLow = 60;
    s.melodyHigh = 81;
    s.bass = BassStyle::RootFifth;
    s.rhythm = ChordRhythm::Sustained;
    s.drums = false;
    s.voicingLow = 48;
    s.voicingHigh = 76;

    const auto a = generatePhrase (s, nullptr);
    const auto b = generatePhrase (s, nullptr);
    CHECK (a.chords.size() == 8);
    CHECK (a.chordNotes.size() == b.chordNotes.size());
    CHECK (a.melodyNotes == b.melodyNotes);
    CHECK (a.bassNotes == b.bassNotes);
    for (size_t i = 0; i < a.chords.size(); ++i)
    {
        CHECK (a.chords[i].symbol == b.chords[i].symbol);
        CHECK (a.chords[i].roman == b.chords[i].roman);
        CHECK (a.chords[i].voicing == b.chords[i].voicing);
    }

    Settings s2 = s;
    s2.seed = 99;
    const auto c = generatePhrase (s2, nullptr);
    bool differed = a.melodyNotes != c.melodyNotes;
    for (size_t i = 0; i < a.chords.size() && i < c.chords.size(); ++i)
        if (a.chords[i].symbol != c.chords[i].symbol)
            differed = true;
    CHECK (differed);

    int leaps = 0;
    int leapN = 0;
    for (size_t i = 0; i < a.chords.size(); ++i)
    {
        const auto& ch = a.chords[i];
        CHECK (! ch.symbol.empty());
        CHECK (! ch.roman.empty());
        CHECK (! ch.voicing.empty());
        const auto pcs = chordPitchClasses (ch.root, ch.quality);
        for (int n : ch.voicing)
        {
            CHECK (n >= s.voicingLow && n <= s.voicingHigh);
            bool ok = false;
            for (int pc : pcs)
                if ((n % 12 + 12) % 12 == pc)
                    ok = true;
            CHECK (ok);
        }
        if (i > 0)
        {
            for (int n : ch.voicing)
            {
                int best = 99;
                for (int p : a.chords[i - 1].voicing)
                    best = std::min (best, std::abs (n - p));
                leaps += best;
                ++leapN;
                CHECK (best <= 12);
            }
        }
    }
    if (leapN > 0)
        CHECK (leaps / leapN <= 6);

    CHECK (! a.melodyNotes.empty());
    for (const auto& n : a.melodyNotes)
    {
        CHECK (n.pitch >= s.melodyLow && n.pitch <= s.melodyHigh);
        CHECK (scaleContainsNote (s.scale, s.keyRoot, n.pitch));
        if (std::abs (n.startBeat - std::round (n.startBeat)) < 0.02)
        {
            const Chord* owner = &a.chords.front();
            for (const auto& ch : a.chords)
                if (n.startBeat + 1.0e-6 >= ch.startBeat)
                    owner = &ch;
            const auto pcs = chordPitchClasses (owner->root, owner->quality);
            bool tone = false;
            for (int pc : pcs)
                if ((n.pitch % 12 + 12) % 12 == pc)
                    tone = true;
            CHECK (tone);
        }
    }

    for (const auto& n : a.bassNotes)
    {
        CHECK (n.pitch >= 28 && n.pitch <= 64);
        const Chord* owner = &a.chords.front();
        for (const auto& ch : a.chords)
            if (n.startBeat + 1.0e-6 >= ch.startBeat)
                owner = &ch;
        const int pc = (n.pitch % 12 + 12) % 12;
        const int root = owner->root % 12;
        const int fifth = (root + 7) % 12;
        const bool chordish = pc == root || pc == fifth;
        const bool inKey = scaleContainsPc (s.scale, s.keyRoot, pc);
        CHECK (chordish || inKey);
    }

    auto locked = a;
    locked.chords[2].locked = true;
    const auto savedSym = locked.chords[2].symbol;
    const auto savedVoice = locked.chords[2].voicing;
    Settings s3 = s;
    s3.seed = 7;
    const auto kept = generatePhrase (s3, &locked);
    CHECK (kept.chords[2].locked);
    CHECK (kept.chords[2].symbol == savedSym);
    CHECK (kept.chords[2].voicing == savedVoice);

    auto melLock = a;
    melLock.settings.melodyLocked = true;
    Settings s4 = s;
    s4.seed = 8;
    s4.melodyLocked = true;
    const auto keptMel = generatePhrase (s4, &melLock);
    CHECK (keptMel.melodyNotes == a.melodyNotes);

    const auto one = generatePhrase (s, &a, GenerateMode::OneChord, 3, 11);
    CHECK (one.chords.size() == a.chords.size());
    CHECK (one.chords[0].symbol == a.chords[0].symbol);
    CHECK (one.chords[1].symbol == a.chords[1].symbol);
    bool chordChanged = one.chords[3].symbol != a.chords[3].symbol || one.chords[3].voicing != a.chords[3].voicing;
    // A different salt should usually move the chord. If the palette is tiny it might collide;
    // either a new symbol or a new voicing is acceptable, and a total collision fails the check below
    // only when we try several salts.
    if (! chordChanged)
    {
        const auto oneB = generatePhrase (s, &a, GenerateMode::OneChord, 3, 99);
        chordChanged = oneB.chords[3].symbol != a.chords[3].symbol || oneB.chords[3].voicing != a.chords[3].voicing;
    }
    CHECK (chordChanged);

    const auto newMel = generatePhrase (s, &a, GenerateMode::Melody, -1, 5);
    CHECK (newMel.chords[0].symbol == a.chords[0].symbol);
    CHECK (newMel.bassNotes == a.bassNotes);
    CHECK (newMel.melodyNotes != a.melodyNotes);

    s.bpm = 120.f;
    auto bytes = writeMidi (a, Part::Chords);
    int format = -1, ntrks = -1, division = -1;
    std::vector<MidiNote> notes;
    uint32_t tempo = 0;
    CHECK (parseMidi (bytes, format, ntrks, division, notes, tempo));
    CHECK (format == 0);
    CHECK (ntrks == 1);
    CHECK (division == 960);
    CHECK (tempo == 500000);
    int ons = 0;
    int offs = 0;
    for (const auto& n : notes)
    {
        CHECK (n.pitch >= 0 && n.pitch <= 127);
        CHECK (n.tick >= 0);
        if (n.on)
            ++ons;
        else
            ++offs;
    }
    CHECK (ons == static_cast<int> (a.chordNotes.size()));
    CHECK (offs == ons);

    auto multi = writeMidi (a, Part::All);
    CHECK (parseMidi (multi, format, ntrks, division, notes, tempo));
    CHECK (format == 1);
    CHECK (ntrks >= 4);
    CHECK (division == 960);
    CHECK (tempo == 500000);

    // Every note-on has a later note-off of the same pitch on the same channel.
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (! notes[i].on)
            continue;
        bool found = false;
        for (size_t j = i + 1; j < notes.size(); ++j)
        {
            if (! notes[j].on && notes[j].pitch == notes[i].pitch && notes[j].channel == notes[i].channel
                && notes[j].tick >= notes[i].tick)
            {
                found = true;
                break;
            }
        }
        CHECK (found);
    }

    const auto preset = presetSettings (Genre::Synthwave);
    CHECK (preset.scale == ScaleType::NaturalMinor);
    CHECK (preset.chordSound == SoundId::SawPoly);
    CHECK (preset.bpm > 40.f);
    const auto wave = generatePhrase (preset, nullptr);
    CHECK (static_cast<int> (wave.chords.size()) == preset.bars * preset.chordsPerBar);
    CHECK (! wave.chords.front().symbol.empty());

    if (failures != 0)
    {
        std::cerr << failures << " failure(s)\n";
        return 1;
    }
    std::cout << "Chordsmith tests passed\n";
    return 0;
}
