#include "Theory/MusicTheory.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace chordsmith {
namespace {

struct Rng {
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed ? seed : 1u) {}

    uint32_t next()
    {
        uint32_t x = s;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        s = x ? x : 0xA3C59AC3u;
        return s;
    }

    float uni() { return (next() >> 8) * (1.0f / 16777216.0f); }

    int irange (int lo, int hi)
    {
        if (hi <= lo)
            return lo;
        const uint32_t span = static_cast<uint32_t> (hi - lo + 1);
        return lo + static_cast<int> (next() % span);
    }

    bool chance (float p) { return uni() < p; }
};

struct ScaleDef {
    const char* name;
    int n;
    int iv[7];
};

const ScaleDef& defOf (ScaleType st)
{
    static const ScaleDef k[] = {
        { "Major", 7, { 0, 2, 4, 5, 7, 9, 11 } },
        { "Natural Minor", 7, { 0, 2, 3, 5, 7, 8, 10 } },
        { "Dorian", 7, { 0, 2, 3, 5, 7, 9, 10 } },
        { "Phrygian", 7, { 0, 1, 3, 5, 7, 8, 10 } },
        { "Lydian", 7, { 0, 2, 4, 6, 7, 9, 11 } },
        { "Mixolydian", 7, { 0, 2, 4, 5, 7, 9, 10 } },
        { "Aeolian", 7, { 0, 2, 3, 5, 7, 8, 10 } },
        { "Harmonic Minor", 7, { 0, 2, 3, 5, 7, 8, 11 } },
        { "Melodic Minor", 7, { 0, 2, 3, 5, 7, 9, 11 } },
        { "Major Pentatonic", 5, { 0, 2, 4, 7, 9, 0, 0 } },
        { "Minor Pentatonic", 5, { 0, 3, 5, 7, 10, 0, 0 } },
        { "Blues", 6, { 0, 3, 5, 6, 7, 10, 0 } },
        { "Phrygian Dominant", 7, { 0, 1, 4, 5, 7, 8, 10 } },
        { "Mixolydian b6", 7, { 0, 2, 4, 5, 7, 8, 10 } },
        { "Harmonic Major", 7, { 0, 2, 4, 5, 7, 8, 11 } },
        { "Whole Tone", 6, { 0, 2, 4, 6, 8, 10, 0 } },
    };
    const int i = std::clamp (static_cast<int> (st), 0, static_cast<int> (ScaleType::Count) - 1);
    return k[i];
}

bool heptatonic (ScaleType st) { return defOf (st).n == 7; }

int mod12 (int x) { return (x % 12 + 12) % 12; }

int intervalBetween (int fromPc, int toPc) { return mod12 (toPc - fromPc); }

const char* qualitySuffix (Quality q)
{
    switch (q)
    {
        case Quality::Major: return "";
        case Quality::Minor: return "m";
        case Quality::Dim: return "dim";
        case Quality::Aug: return "aug";
        case Quality::Sus2: return "sus2";
        case Quality::Sus4: return "sus4";
        case Quality::Maj7: return "maj7";
        case Quality::Min7: return "m7";
        case Quality::Dom7: return "7";
        case Quality::Min7b5: return "m7b5";
        case Quality::Dim7: return "dim7";
        case Quality::Maj9: return "maj9";
        case Quality::Min9: return "m9";
        case Quality::Dom9: return "9";
        case Quality::Add9: return "add9";
        case Quality::Six: return "6";
        case Quality::Min6: return "m6";
        case Quality::Power: return "5";
        case Quality::Dom7Sus4: return "7sus4";
        case Quality::MinMaj7: return "mMaj7";
        case Quality::Add11: return "add11";
        case Quality::Count: break;
    }
    return "";
}

bool minorFamily (Quality q)
{
    switch (q)
    {
        case Quality::Minor:
        case Quality::Dim:
        case Quality::Min7:
        case Quality::Min7b5:
        case Quality::Dim7:
        case Quality::Min9:
        case Quality::Min6:
        case Quality::MinMaj7:
            return true;
        default:
            return false;
    }
}

bool dominantFamily (Quality q)
{
    return q == Quality::Dom7 || q == Quality::Dom9 || q == Quality::Dom7Sus4;
}

struct Spelled {
    int letter;
    int acc;
};

constexpr int kNatural[7] = { 0, 2, 4, 5, 7, 9, 11 };

std::string printSpelled (Spelled s)
{
    static const char* letters = "CDEFGAB";
    std::string o;
    o.push_back (letters[std::clamp (s.letter, 0, 6)]);
    if (s.acc == 1)
        o += '#';
    else if (s.acc == -1)
        o += 'b';
    else if (s.acc == 2)
        o += "##";
    else if (s.acc == -2)
        o += "bb";
    else if (s.acc > 2)
        o += std::string (static_cast<size_t> (s.acc), '#');
    else if (s.acc < -2)
        o += std::string (static_cast<size_t> (-s.acc), 'b');
    return o;
}

Spelled spellPc (int pc, bool flats)
{
    pc = mod12 (pc);
    static const int sharpL[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
    static const int sharpA[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
    static const int flatL[12] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
    static const int flatA[12] = { 0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0 };
    if (flats)
        return { flatL[pc], flatA[pc] };
    return { sharpL[pc], sharpA[pc] };
}

int letterSteps (int rel, Quality q)
{
    static const int steps[12] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
    rel = mod12 (rel);
    if (rel == 6)
        return q == Quality::Add11 ? 3 : 4;
    if (rel == 8)
        return q == Quality::Aug ? 4 : 5;
    return steps[rel];
}

Spelled spellFromRoot (Spelled root, int rootPc, int rel, Quality q)
{
    const int steps = letterSteps (rel, q);
    const int letter = (root.letter + steps) % 7;
    const int target = mod12 (rootPc + rel);
    int acc = target - kNatural[letter];
    while (acc > 6)
        acc -= 12;
    while (acc < -6)
        acc += 12;
    return { letter, acc };
}

bool keyPrefersFlats (int keyRoot, ScaleType st)
{
    static const int majorFifths[12] = { 0, 7, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
    int fifths = majorFifths[mod12 (keyRoot)];
    switch (st)
    {
        case ScaleType::NaturalMinor:
        case ScaleType::Aeolian:
        case ScaleType::HarmonicMinor:
        case ScaleType::MelodicMinor:
        case ScaleType::MinorPentatonic:
        case ScaleType::Blues:
            fifths = majorFifths[mod12 (keyRoot + 3)];
            break;
        case ScaleType::Dorian:
            fifths = majorFifths[mod12 (keyRoot + 3)] + 1;
            break;
        case ScaleType::Phrygian:
        case ScaleType::PhrygianDominant:
            fifths = majorFifths[mod12 (keyRoot + 3)] - 1;
            break;
        case ScaleType::Mixolydian:
        case ScaleType::MixolydianFlat6:
            fifths = majorFifths[mod12 (keyRoot)] - 1;
            break;
        case ScaleType::Lydian:
            fifths = majorFifths[mod12 (keyRoot)] + 1;
            break;
        default:
            break;
    }
    return fifths < 0;
}

int degreeIndexForRel (ScaleType st, int rel)
{
    const auto& d = defOf (st);
    for (int i = 0; i < d.n; ++i)
        if (d.iv[i] == rel)
            return i;
    return -1;
}

Quality triadFromIntervals (int i3, int i5)
{
    if (i3 == 4 && i5 == 7)
        return Quality::Major;
    if (i3 == 3 && i5 == 7)
        return Quality::Minor;
    if (i3 == 3 && i5 == 6)
        return Quality::Dim;
    if (i3 == 4 && i5 == 8)
        return Quality::Aug;
    if (i3 == 5 && i5 == 7)
        return Quality::Sus4;
    if (i3 == 2 && i5 == 7)
        return Quality::Sus2;
    return Quality::Major;
}

void tertianIntervals (ScaleType st, int degree, int& i3, int& i5, int& i7)
{
    const auto& d = defOf (st);
    const int n = d.n;
    const int root = d.iv[degree % n];
    const int third = d.iv[(degree + 2) % n];
    const int fifth = d.iv[(degree + 4) % n];
    const int seventh = d.iv[(degree + 6) % n];
    i3 = intervalBetween (root, third);
    i5 = intervalBetween (root, fifth);
    i7 = intervalBetween (root, seventh);
}

std::string extensionText (Quality q)
{
    switch (q)
    {
        case Quality::Maj7:
        case Quality::MinMaj7: return "maj7";
        case Quality::Maj9: return "maj9";
        case Quality::Dom7:
        case Quality::Min7:
        case Quality::Min7b5:
        case Quality::Dim7:
        case Quality::Dom7Sus4: return "7";
        case Quality::Dom9: return "9";
        case Quality::Min9: return "9";
        case Quality::Add9: return "add9";
        case Quality::Sus2: return "sus2";
        case Quality::Sus4: return "sus4";
        case Quality::Six:
        case Quality::Min6: return "6";
        case Quality::Power: return "5";
        case Quality::Add11: return "add11";
        default: return {};
    }
}

std::string degreeNumeral (int rel, Quality q)
{
    static const char* names[12] = { "I", "bII", "II", "bIII", "III", "IV", "bV", "V", "bVI", "VI", "bVII", "VII" };
    rel = mod12 (rel);
    std::string n = names[rel];
    if (rel == 6 && q != Quality::Dim && q != Quality::Min7b5 && q != Quality::Dim7)
        n = "#IV";
    if (minorFamily (q))
    {
        for (char& c : n)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char> (c - 'A' + 'a');
    }
    if (q == Quality::Dim || q == Quality::Dim7)
        n += "°";
    if (q == Quality::Min7b5)
        n += "ø";
    if (q == Quality::Aug)
        n += "+";
    return n;
}

bool containsPc (const std::vector<int>& pcs, int pc)
{
    pc = mod12 (pc);
    return std::find (pcs.begin(), pcs.end(), pc) != pcs.end();
}

int nearestInRange (int from, int pc, int low, int high)
{
    pc = mod12 (pc);
    const int cur = mod12 (from);
    const int up = mod12 (pc - cur);
    const int down = mod12 (cur - pc);
    int cand = up <= down ? from + up : from - down;
    int guard = 0;
    while (cand < low && guard++ < 8)
        cand += 12;
    guard = 0;
    while (cand > high && guard++ < 8)
        cand -= 12;
    if (cand < low || cand > high || mod12 (cand) != pc)
    {
        int best = low;
        int bestD = 999;
        for (int n = low; n <= high; ++n)
        {
            if (mod12 (n) == pc && std::abs (n - from) < bestD)
            {
                bestD = std::abs (n - from);
                best = n;
            }
        }
        return best;
    }
    return cand;
}

std::vector<int> dedupSort (std::vector<int> n)
{
    std::sort (n.begin(), n.end());
    n.erase (std::unique (n.begin(), n.end()), n.end());
    return n;
}

// Functional weights: rows are "from" degree, columns are "to".
void majorWeights (int w[7][7])
{
    const int m[7][7] = {
        { 2, 12, 8, 28, 30, 24, 2 },
        { 14, 0, 4, 10, 48, 12, 4 },
        { 12, 10, 0, 24, 14, 26, 4 },
        { 30, 14, 4, 2, 32, 16, 3 },
        { 50, 6, 8, 16, 0, 22, 2 },
        { 20, 18, 6, 32, 18, 2, 4 },
        { 36, 4, 8, 8, 14, 10, 0 },
    };
    for (int r = 0; r < 7; ++r)
        for (int c = 0; c < 7; ++c)
            w[r][c] = m[r][c];
}

void minorWeights (int w[7][7])
{
    // i ii III iv v VI VII
    const int m[7][7] = {
        { 2, 6, 22, 20, 14, 30, 26 },
        { 18, 0, 8, 10, 28, 16, 10 },
        { 16, 6, 0, 18, 10, 22, 20 },
        { 28, 8, 10, 2, 22, 16, 12 },
        { 40, 4, 8, 12, 0, 18, 8 },
        { 22, 8, 24, 12, 10, 2, 18 },
        { 34, 4, 16, 10, 8, 14, 0 },
    };
    for (int r = 0; r < 7; ++r)
        for (int c = 0; c < 7; ++c)
            w[r][c] = m[r][c];
}

bool minorishScale (ScaleType st)
{
    switch (st)
    {
        case ScaleType::NaturalMinor:
        case ScaleType::Aeolian:
        case ScaleType::Dorian:
        case ScaleType::Phrygian:
        case ScaleType::HarmonicMinor:
        case ScaleType::MelodicMinor:
        case ScaleType::PhrygianDominant:
        case ScaleType::MinorPentatonic:
        case ScaleType::Blues:
            return true;
        default:
            return false;
    }
}

int pickWeighted (const int* w, int n, Rng& rng)
{
    int sum = 0;
    for (int i = 0; i < n; ++i)
        sum += std::max (0, w[i]);
    if (sum <= 0)
        return 0;
    int r = static_cast<int> (rng.next() % static_cast<uint32_t> (sum));
    int acc = 0;
    for (int i = 0; i < n; ++i)
    {
        acc += std::max (0, w[i]);
        if (r < acc)
            return i;
    }
    return 0;
}

Quality chooseQuality (ScaleType st, int degree, float complexity, Genre genre, Rng& rng)
{
    if (! heptatonic (st))
        return Quality::Major;

    const Quality triad = diatonicTriad (st, degree);
    if (genre == Genre::PopPunk)
        return Quality::Power;
    if (genre == Genre::Rock && complexity < 0.55f && rng.chance (0.42f))
        return Quality::Power;

    if ((genre == Genre::Ambient || genre == Genre::Cinematic) && complexity > 0.15f && rng.chance (0.62f))
    {
        if (triad == Quality::Major)
            return rng.chance (0.45f) ? Quality::Maj7 : (rng.chance (0.5f) ? Quality::Add9 : Quality::Sus2);
        if (triad == Quality::Minor)
            return rng.chance (0.45f) ? Quality::Min7 : (rng.chance (0.5f) ? Quality::Min9 : Quality::Sus2);
        if (triad == Quality::Dim)
            return Quality::Min7b5;
    }

    if (complexity > 0.58f && rng.chance (complexity - 0.35f))
    {
        if (triad == Quality::Major)
            return degree == 4 ? Quality::Dom9 : (rng.chance (0.55f) ? Quality::Maj9 : Quality::Add9);
        if (triad == Quality::Minor)
            return Quality::Min9;
        if (triad == Quality::Dim)
            return Quality::Min7b5;
    }

    if (complexity > 0.22f && rng.chance (0.25f + complexity * 0.55f))
        return diatonicSeventh (st, degree);

    if (complexity > 0.32f && (triad == Quality::Major || triad == Quality::Minor) && rng.chance (0.12f * complexity + 0.05f))
        return rng.chance (0.45f) ? Quality::Sus2 : Quality::Sus4;

    return triad;
}

void setChordIdentity (Chord& c, int keyRoot, ScaleType st)
{
    c.bass = mod12 (c.bass);
    c.root = mod12 (c.root);
    c.symbol = chordSymbol (c.root, c.quality, c.bass, keyRoot, st);
    c.roman = romanNumeral (c.root, c.quality, keyRoot, st);
}

int snapToScale (int pitch, ScaleType st, int keyRoot)
{
    if (scaleContainsNote (st, keyRoot, pitch))
        return pitch;
    for (int d = 1; d <= 6; ++d)
    {
        if (scaleContainsNote (st, keyRoot, pitch + d))
            return pitch + d;
        if (scaleContainsNote (st, keyRoot, pitch - d))
            return pitch - d;
    }
    return pitch;
}

int nearestChordTone (int target, const Chord& chord, int low, int high)
{
    const auto pcs = chordPitchClasses (chord.root, chord.quality);
    int best = std::clamp (target, low, high);
    int bestD = 999;
    for (int n = low; n <= high; ++n)
    {
        if (! containsPc (pcs, n))
            continue;
        const int d = std::abs (n - target);
        if (d < bestD)
        {
            bestD = d;
            best = n;
        }
    }
    return best;
}

bool isStrongBeat (double beat)
{
    const double nearest = std::round (beat);
    return std::abs (beat - nearest) < 0.02;
}

const Chord* chordAt (const std::vector<Chord>& chords, double beat)
{
    const Chord* found = chords.empty() ? nullptr : &chords.front();
    for (const auto& c : chords)
        if (beat + 1.0e-6 >= c.startBeat)
            found = &c;
    return found;
}

void applySwing (std::vector<NoteEvent>& notes, float swing, double length)
{
    if (swing <= 0.001f)
        return;
    for (auto& n : notes)
    {
        n.startBeat = swungBeat (n.startBeat, swing);
        if (n.startBeat > length - 0.05)
            n.startBeat = std::max (0.0, length - 0.05);
        if (n.startBeat + n.durationBeats > length)
            n.durationBeats = std::max (0.05, length - n.startBeat - 0.01);
    }
}

std::vector<NoteEvent> renderRhythm (const std::vector<Chord>& chords, ChordRhythm rhythm, Rng& rng)
{
    std::vector<NoteEvent> out;
    for (const auto& chord : chords)
    {
        if (chord.voicing.empty())
            continue;
        const double start = chord.startBeat;
        const double len = chord.lengthBeats;

        auto emit = [&] (int pitch, double t, double dur, int vel) {
            if (t < start - 1.0e-6 || t >= start + len - 0.01)
                return;
            NoteEvent n;
            n.pitch = pitch;
            n.startBeat = t;
            n.durationBeats = std::min (dur, start + len - t - 0.01);
            if (n.durationBeats < 0.04)
                n.durationBeats = 0.04;
            n.velocity = std::clamp (vel, 1, 127);
            out.push_back (n);
        };

        if (rhythm == ChordRhythm::Sustained)
        {
            for (int p : chord.voicing)
                emit (p, start, len * 0.96, 92 + rng.irange (0, 8));
        }
        else if (rhythm == ChordRhythm::Pulsing8ths)
        {
            for (double t = start; t < start + len - 0.02; t += 0.5)
            {
                const bool down = std::abs (t - std::round (t)) < 0.02;
                const int vel = down ? 104 : 78;
                for (int p : chord.voicing)
                    emit (p, t, 0.42, vel + rng.irange (-4, 4));
            }
        }
        else if (rhythm == ChordRhythm::Arpeggio)
        {
            const auto& v = chord.voicing;
            int idx = 0;
            int dir = 1;
            for (double t = start; t < start + len - 0.02; t += 0.5)
            {
                emit (v[static_cast<size_t> (idx)], t, 0.42, 88 + rng.irange (-6, 8));
                idx += dir;
                if (idx >= static_cast<int> (v.size()))
                {
                    dir = -1;
                    idx = std::max (0, static_cast<int> (v.size()) - 2);
                }
                else if (idx < 0)
                {
                    dir = 1;
                    idx = std::min (1, static_cast<int> (v.size()) - 1);
                }
            }
        }
        else // rock stabs
        {
            const double offs[] = { 0.0, 1.5, 2.0, 3.5 };
            const int vels[] = { 112, 96, 104, 88 };
            if (len >= 3.5)
            {
                for (int i = 0; i < 4; ++i)
                    for (int p : chord.voicing)
                        emit (p, start + offs[i], 0.26, vels[i]);
            }
            else
            {
                for (int p : chord.voicing)
                    emit (p, start, std::min (0.35, len * 0.8), 108);
                if (len >= 1.5)
                    for (int p : chord.voicing)
                        emit (p, start + len * 0.5, 0.24, 92);
            }
        }
    }
    return out;
}

int pickBassPitch (int pc, int center)
{
    pc = mod12 (pc);
    int best = center;
    int bestD = 999;
    for (int n = 28; n <= 55; ++n)
    {
        if (mod12 (n) != pc)
            continue;
        const int d = std::abs (n - center);
        if (d < bestD)
        {
            bestD = d;
            best = n;
        }
    }
    return best;
}

std::vector<NoteEvent> renderBass (const std::vector<Chord>& chords, const Settings& s, Rng& rng)
{
    std::vector<NoteEvent> out;
    const int center = 40;
    for (size_t ci = 0; ci < chords.size(); ++ci)
    {
        const auto& chord = chords[ci];
        const double start = chord.startBeat;
        const double len = chord.lengthBeats;
        const int root = pickBassPitch (chord.root, center);
        const int fifth = pickBassPitch (mod12 (chord.root + 7), root + 5);
        const int oct = std::clamp (root + 12, 28, 60);

        auto emit = [&] (int pitch, double t, double dur, int vel) {
            if (t < start - 1.0e-6 || t >= start + len - 0.01)
                return;
            NoteEvent n;
            n.pitch = std::clamp (pitch, 24, 64);
            n.startBeat = t;
            n.durationBeats = std::max (0.05, std::min (dur, start + len - t - 0.02));
            n.velocity = std::clamp (vel, 1, 127);
            out.push_back (n);
        };

        switch (s.bass)
        {
            case BassStyle::Roots:
                emit (root, start, std::min (len * 0.92, 2.2), 104);
                if (len >= 3.5)
                    emit (root, start + 2.0, std::min (1.8, len - 2.0), 92);
                break;
            case BassStyle::RootFifth:
                if (len >= 3.5)
                {
                    emit (root, start, 1.9, 106);
                    emit (fifth, start + 2.0, std::min (1.8, len - 2.0), 98);
                }
                else if (len >= 1.8)
                {
                    emit (root, start, len * 0.48, 104);
                    emit (fifth, start + len * 0.5, len * 0.46, 96);
                }
                else
                    emit (root, start, len * 0.9, 104);
                break;
            case BassStyle::Octave:
                for (double t = start; t < start + len - 0.02; t += 0.5)
                {
                    const bool up = std::fmod (std::round ((t - start) * 2.0), 2.0) > 0.5;
                    emit (up ? oct : root, t, 0.42, up ? 84 : 100);
                }
                break;
            case BassStyle::Walking:
            {
                const int steps = std::max (1, static_cast<int> (std::round (len)));
                const int nextRoot = ci + 1 < chords.size() ? chords[ci + 1].root : chord.root;
                for (int i = 0; i < steps; ++i)
                {
                    int pc = chord.root;
                    if (i == steps - 1 && steps > 1)
                    {
                        // Diatonic approach into the next root.
                        const int rel = scaleContainsPc (s.scale, s.keyRoot, nextRoot)
                                            ? nextRoot
                                            : chord.root;
                        const int approach = mod12 (rel - 2); // whole step below, then snapped
                        pc = scaleContainsPc (s.scale, s.keyRoot, approach) ? approach : chord.root;
                        if (! scaleContainsPc (s.scale, s.keyRoot, pc))
                            pc = chord.root;
                    }
                    else if (i == steps / 2)
                        pc = mod12 (chord.root + 7);
                    else if (i > 0)
                    {
                        const auto pcs = scalePitchClasses (s.scale, s.keyRoot);
                        if (! pcs.empty())
                            pc = pcs[static_cast<size_t> (rng.irange (0, static_cast<int> (pcs.size()) - 1))];
                    }
                    emit (pickBassPitch (pc, center + (i % 2) * 2), start + i, 0.92, 96);
                }
                break;
            }
            case BassStyle::Pulsing8ths:
                for (double t = start; t < start + len - 0.02; t += 0.5)
                {
                    const bool down = std::abs (t - std::round (t)) < 0.02;
                    const bool fifthHit = std::abs (std::fmod (t, 4.0) - 3.5) < 0.02;
                    emit (fifthHit ? fifth : root, t, 0.4, down ? 110 : 82);
                }
                break;
            case BassStyle::Syncopated:
                emit (root, start, 0.7, 108);
                emit (fifth, start + std::min (1.5, len * 0.45), 0.45, 90);
                if (len >= 3.2)
                    emit (oct, start + 3.0, 0.7, 96);
                break;
            case BassStyle::Count:
                break;
        }
    }
    return out;
}

std::vector<NoteEvent> renderMelody (const std::vector<Chord>& chords, const Settings& s, Rng& rng)
{
    std::vector<NoteEvent> out;
    if (chords.empty())
        return out;

    const double total = phraseLengthBeats (s);
    const int low = std::min (s.melodyLow, s.melodyHigh - 5);
    const int high = std::max (s.melodyHigh, low + 5);
    const float density = std::clamp (s.density, 0.f, 1.f);

    double grid = 1.0;
    if (density >= 0.62f)
        grid = 0.25;
    else if (density >= 0.28f)
        grid = 0.5;

    const double motifLen = std::min (8.0, total);
    std::vector<double> motifTimes;
    motifTimes.push_back (0.0);
    for (double t = grid; t < motifLen - 0.01; t += grid)
    {
        float strength = 0.25f;
        if (isStrongBeat (t))
            strength = (std::abs (std::fmod (t, 4.0)) < 0.02f) ? 1.0f : 0.78f;
        else if (std::abs (std::fmod (t, 1.0) - 0.5) < 0.02)
            strength = 0.48f;
        const float p = std::clamp (density * strength + 0.08f, 0.05f, 0.95f);
        if (rng.chance (p))
            motifTimes.push_back (t);
    }

    // Relative contour in scale steps, generated against the opening chord.
    std::vector<int> motifPitches;
    int cursor = (low + high) / 2;
    cursor = snapToScale (cursor, s.scale, s.keyRoot);
    const int nMotif = static_cast<int> (motifTimes.size());
    for (int i = 0; i < nMotif; ++i)
    {
        const double t = motifTimes[static_cast<size_t> (i)];
        const float u = nMotif <= 1 ? 0.5f : static_cast<float> (i) / static_cast<float> (nMotif - 1);
        float bias = 0.f;
        switch (s.contour)
        {
            case Contour::Arch: bias = static_cast<float> (std::sin (u * 3.14159265f)) * 7.f; break;
            case Contour::Ascending: bias = (u - 0.2f) * 10.f; break;
            case Contour::Descending: bias = (0.8f - u) * 10.f; break;
            case Contour::Wave: bias = static_cast<float> (std::sin (u * 6.2831853f)) * 5.f; break;
            case Contour::Count: break;
        }
        const int target = std::clamp (cursor + static_cast<int> (std::round (bias * 0.15f)) + rng.irange (-2, 2), low, high);
        const Chord* ch = chordAt (chords, t);
        int pitch = target;
        if (ch != nullptr && isStrongBeat (t))
            pitch = nearestChordTone (target, *ch, low, high);
        else
        {
            const int step = rng.chance (0.7f) ? rng.irange (-2, 2) : 0;
            pitch = snapToScale (cursor + step, s.scale, s.keyRoot);
            if (s.complexity > 0.72f && rng.chance (0.18f))
                pitch = std::clamp (cursor + (rng.chance (0.5f) ? 1 : -1), low, high); // chromatic neighbour
            else
                pitch = snapToScale (pitch, s.scale, s.keyRoot);
        }
        pitch = std::clamp (pitch, low, high);
        if (! isStrongBeat (t))
            pitch = s.complexity > 0.72f && ! scaleContainsNote (s.scale, s.keyRoot, pitch)
                        ? pitch
                        : snapToScale (pitch, s.scale, s.keyRoot);
        motifPitches.push_back (pitch);
        cursor = pitch;
    }

    const int reps = std::max (1, static_cast<int> (std::ceil (total / motifLen)));
    for (int rep = 0; rep < reps; ++rep)
    {
        const double origin = rep * motifLen;
        for (size_t i = 0; i < motifTimes.size(); ++i)
        {
            const double t = origin + motifTimes[i];
            if (t >= total - 0.02)
                continue;
            int pitch = motifPitches[i];
            if (rep > 0 && ! isStrongBeat (motifTimes[i]) && rng.chance (0.22f))
                pitch = snapToScale (pitch + rng.irange (-2, 2), s.scale, s.keyRoot);

            const Chord* ch = chordAt (chords, t);
            if (ch != nullptr && isStrongBeat (t))
                pitch = nearestChordTone (pitch, *ch, low, high);
            else if (s.complexity <= 0.72f)
                pitch = snapToScale (pitch, s.scale, s.keyRoot);

            pitch = std::clamp (pitch, low, high);
            NoteEvent n;
            n.pitch = pitch;
            n.startBeat = t;
            const double nextT = (i + 1 < motifTimes.size())
                                     ? origin + motifTimes[i + 1]
                                     : std::min (total, origin + motifLen);
            double dur = std::max (grid * 0.85, (nextT - t) * 0.9);
            dur = std::min (dur, density < 0.3f ? 2.0 : 1.25);
            n.durationBeats = dur;
            const bool strong = isStrongBeat (t);
            n.velocity = strong ? rng.irange (96, 114) : rng.irange (70, 92);
            out.push_back (n);
        }
    }

    std::sort (out.begin(), out.end(), [] (const NoteEvent& a, const NoteEvent& b) { return a.startBeat < b.startBeat; });
    return out;
}

void renderDrums (Phrase& phrase, Rng& rng)
{
    phrase.drumNotes.clear();
    if (! phrase.settings.drums)
        return;
    const double total = phraseLengthBeats (phrase.settings);
    auto add = [&] (int pitch, double t, int vel, double dur) {
        if (t < 0 || t >= total - 0.01)
            return;
        NoteEvent n;
        n.pitch = pitch;
        n.startBeat = t;
        n.durationBeats = dur;
        n.velocity = std::clamp (vel + rng.irange (-4, 4), 1, 127);
        phrase.drumNotes.push_back (n);
    };

    for (double bar = 0; bar < total - 0.01; bar += 4.0)
    {
        switch (phrase.settings.genre)
        {
            case Genre::Edm:
                for (int b = 0; b < 4; ++b)
                    add (36, bar + b, 112, 0.2);
                add (38, bar + 1, 104, 0.2);
                add (38, bar + 3, 104, 0.2);
                for (double t = 0; t < 4.0; t += 0.5)
                    add (42, bar + t, std::abs (t - std::round (t)) < 0.02 ? 78 : 58, 0.08);
                break;
            case Genre::Ambient:
                if (std::fmod (bar, 8.0) < 0.1)
                    add (36, bar, 76, 0.4);
                add (42, bar, 42, 0.1);
                add (42, bar + 2.0, 36, 0.1);
                break;
            case Genre::PopPunk:
                add (36, bar, 116, 0.18);
                add (36, bar + 1.5, 88, 0.12);
                add (36, bar + 2.0, 100, 0.16);
                add (38, bar + 1.0, 110, 0.16);
                add (38, bar + 3.0, 110, 0.16);
                for (double t = 0; t < 4.0; t += 0.5)
                    add (42, bar + t, 72, 0.06);
                break;
            case Genre::Synthwave:
                add (36, bar, 110, 0.22);
                add (36, bar + 2.0, 100, 0.2);
                add (38, bar + 1.0, 98, 0.18);
                add (38, bar + 3.0, 98, 0.18);
                for (double t = 0; t < 4.0; t += 0.5)
                    add (42, bar + t, 64, 0.07);
                break;
            case Genre::Cinematic:
                add (36, bar, 90, 0.45);
                if (rng.chance (0.35))
                    add (38, bar + 2.0, 48, 0.3);
                break;
            case Genre::Rock:
            default:
                add (36, bar, 114, 0.2);
                add (36, bar + 2.0, 104, 0.18);
                if (rng.chance (0.3))
                    add (36, bar + 1.75, 78, 0.1);
                add (38, bar + 1.0, 108, 0.16);
                add (38, bar + 3.0, 108, 0.16);
                for (double t = 0; t < 4.0; t += 0.5)
                    add (42, bar + t, std::abs (t - std::round (t)) < 0.02 ? 76 : 56, 0.07);
                break;
        }
    }
}

void voiceAll (std::vector<Chord>& chords, const Settings& s)
{
    std::vector<int> prev;
    for (auto& c : chords)
    {
        if (c.locked && ! c.voicing.empty())
        {
            prev = c.voicing;
            continue;
        }
        c.voicing = voiceLead (prev, c.root, c.quality, s.voicingLow, s.voicingHigh, s.spread);
        prev = c.voicing;
    }
}

void buildHeptatonicChords (std::vector<Chord>& chords, const Settings& s, Rng& rng)
{
    const int n = static_cast<int> (chords.size());
    const bool minorish = minorishScale (s.scale);
    int weights[7][7];
    if (minorish)
        minorWeights (weights);
    else
        majorWeights (weights);

    if (s.genre == Genre::Synthwave || s.genre == Genre::Edm)
    {
        // Favour the i–VI–III–VII family (column boosts).
        for (int r = 0; r < 7; ++r)
        {
            weights[r][0] += 8;
            weights[r][2] += 14;
            weights[r][5] += 16;
            weights[r][6] += 14;
        }
    }
    if (s.genre == Genre::Rock || s.genre == Genre::PopPunk)
    {
        for (int r = 0; r < 7; ++r)
        {
            weights[r][0] += 10;
            weights[r][3] += 10;
            weights[r][4] += 12;
        }
    }
    if (s.genre == Genre::Ambient || s.genre == Genre::Cinematic)
    {
        for (int r = 0; r < 7; ++r)
        {
            weights[r][0] += 6;
            weights[r][1] += 8;
            weights[r][3] += 10;
            weights[r][5] += 8;
        }
    }

    int prev = 0;
    int prev2 = -1;
    for (int i = 0; i < n; ++i)
    {
        if (chords[static_cast<size_t> (i)].locked)
        {
            const int rel = intervalBetween (s.keyRoot, chords[static_cast<size_t> (i)].root);
            const int deg = degreeIndexForRel (s.scale, rel);
            prev2 = prev;
            prev = deg >= 0 ? deg : 0;
            continue;
        }

        int row[7];
        if (i == 0)
        {
            for (int c = 0; c < 7; ++c)
                row[c] = (c == 0 ? 80 : 4);
            if (s.complexity > 0.6f)
            {
                row[5] += 24; // vi
                row[1] += 10;
            }
        }
        else
        {
            for (int c = 0; c < 7; ++c)
                row[c] = weights[prev][c];
            if (i == n - 1)
            {
                if (s.genre == Genre::Synthwave || s.genre == Genre::Edm)
                {
                    row[6] += 28;
                    row[5] += 22;
                    row[0] += 18;
                }
                else if (s.complexity < 0.75f)
                    row[0] += 46;
            }
            if (prev2 == prev)
                row[prev] = std::max (0, row[prev] / 5);
        }

        int deg = pickWeighted (row, 7, rng);
        const int pc = mod12 (s.keyRoot + defOf (s.scale).iv[deg]);
        Chord c;
        c.root = pc;
        c.bass = pc;
        c.quality = chooseQuality (s.scale, deg, s.complexity, s.genre, rng);
        c.locked = false;
        chords[static_cast<size_t> (i)] = c;
        prev2 = prev;
        prev = deg;
    }

    // Secondary dominants point at the following chord.
    if (s.complexity > 0.48f && s.genre != Genre::PopPunk && heptatonic (s.scale))
    {
        const float p = (s.complexity - 0.48f) * 0.62f;
        for (int i = 2; i < n; ++i)
        {
            auto& prevChord = chords[static_cast<size_t> (i - 1)];
            if (prevChord.locked || chords[static_cast<size_t> (i)].locked)
                continue;
            if (! rng.chance (p))
                continue;
            const int target = chords[static_cast<size_t> (i)].root;
            prevChord.root = mod12 (target + 7);
            prevChord.bass = prevChord.root;
            prevChord.quality = s.complexity > 0.75f && rng.chance (0.3f) ? Quality::Dom9 : Quality::Dom7;
        }
    }

    // Borrowed chords / modal interchange.
    const bool homeIsMajor = ! minorish;
    if (s.complexity > 0.34f && (s.scale == ScaleType::Major || s.scale == ScaleType::NaturalMinor || s.scale == ScaleType::Aeolian || s.genre == Genre::Rock))
    {
        const int slots = s.complexity > 0.7f ? 2 : 1;
        for (int k = 0; k < slots; ++k)
        {
            if (! rng.chance (0.55f))
                continue;
            const int i = rng.irange (1, std::max (1, n - 2));
            auto& c = chords[static_cast<size_t> (i)];
            if (c.locked)
                continue;
            if (homeIsMajor)
            {
                const int choice = rng.irange (0, 3);
                if (choice == 0)
                {
                    c.root = mod12 (s.keyRoot + 10);
                    c.quality = Quality::Major;
                }
                else if (choice == 1)
                {
                    c.root = mod12 (s.keyRoot + 8);
                    c.quality = Quality::Major;
                }
                else if (choice == 2)
                {
                    c.root = mod12 (s.keyRoot + 3);
                    c.quality = Quality::Major;
                }
                else
                {
                    c.root = mod12 (s.keyRoot + 5);
                    c.quality = Quality::Minor;
                }
            }
            else
            {
                const int choice = rng.irange (0, 2);
                if (choice == 0)
                {
                    c.root = mod12 (s.keyRoot + 5);
                    c.quality = Quality::Major; // IV
                }
                else if (choice == 1)
                {
                    c.root = mod12 (s.keyRoot + 1);
                    c.quality = Quality::Major; // bII
                }
                else if (i == n - 1)
                {
                    c.root = s.keyRoot;
                    c.quality = Quality::Major; // Picardy
                }
            }
            c.bass = c.root;
        }
    }
}

void buildPaletteChords (std::vector<Chord>& chords, const Settings& s, Rng& rng)
{
    struct Item {
        int rel;
        Quality q;
        int weight;
    };
    std::vector<Item> pool;

    if (s.scale == ScaleType::Blues)
    {
        const Quality q = s.complexity > 0.15f ? Quality::Dom7 : Quality::Major;
        pool = { { 0, q, 46 }, { 5, q, 32 }, { 7, q, 22 } };
    }
    else if (s.scale == ScaleType::MajorPentatonic)
    {
        pool = { { 0, Quality::Major, 36 },
                 { 9, Quality::Minor, 28 },
                 { 7, Quality::Sus4, 20 },
                 { 2, Quality::Sus2, 16 } };
    }
    else if (s.scale == ScaleType::MinorPentatonic)
    {
        pool = { { 0, Quality::Minor, 34 },
                 { 0, Quality::Power, 16 },
                 { 3, Quality::Major, 22 },
                 { 5, Quality::Power, 14 },
                 { 10, Quality::Power, 18 } };
    }
    else if (s.scale == ScaleType::WholeTone)
    {
        pool = { { 0, Quality::Aug, 20 }, { 2, Quality::Aug, 18 }, { 4, Quality::Aug, 18 }, { 6, Quality::Aug, 16 } };
    }
    else
    {
        pool = { { 0, Quality::Major, 1 } };
    }

    if (s.genre == Genre::PopPunk)
        for (auto& item : pool)
            item.q = Quality::Power;

    int prevRel = -1;
    for (auto& chord : chords)
    {
        if (chord.locked)
        {
            prevRel = intervalBetween (s.keyRoot, chord.root);
            continue;
        }
        int weights[8] = {};
        const int n = std::min (8, static_cast<int> (pool.size()));
        for (int i = 0; i < n; ++i)
            weights[i] = pool[static_cast<size_t> (i)].weight;
        int idx = pickWeighted (weights, n, rng);
        if (pool[static_cast<size_t> (idx)].rel == prevRel && n > 1 && rng.chance (0.65f))
            idx = (idx + 1 + rng.irange (0, n - 2)) % n;
        const auto& item = pool[static_cast<size_t> (idx)];
        chord.root = mod12 (s.keyRoot + item.rel);
        chord.bass = chord.root;
        chord.quality = item.q;
        chord.locked = false;
        prevRel = item.rel;
    }
}

void assignTiming (std::vector<Chord>& chords, const Settings& s)
{
    const double beats = 4.0 / static_cast<double> (std::max (1, s.chordsPerBar));
    for (size_t i = 0; i < chords.size(); ++i)
    {
        chords[i].startBeat = static_cast<double> (i) * beats;
        chords[i].lengthBeats = beats;
    }
}

void refitMelodyToChord (Phrase& phrase, int index)
{
    if (phrase.settings.melodyLocked)
        return;
    if (index < 0 || index >= static_cast<int> (phrase.chords.size()))
        return;
    const auto& chord = phrase.chords[static_cast<size_t> (index)];
    const int low = std::min (phrase.settings.melodyLow, phrase.settings.melodyHigh - 5);
    const int high = std::max (phrase.settings.melodyHigh, low + 5);
    for (auto& n : phrase.melodyNotes)
    {
        if (n.startBeat + 1.0e-6 < chord.startBeat || n.startBeat >= chord.startBeat + chord.lengthBeats - 1.0e-6)
            continue;
        if (isStrongBeat (n.startBeat))
            n.pitch = nearestChordTone (n.pitch, chord, low, high);
        else
            n.pitch = snapToScale (n.pitch, phrase.settings.scale, phrase.settings.keyRoot);
    }
}

} // namespace

const char* scaleName (ScaleType st) { return defOf (st).name; }

const char* genreName (Genre g)
{
    switch (g)
    {
        case Genre::Rock: return "Rock";
        case Genre::Synthwave: return "Synthwave";
        case Genre::Cinematic: return "Cinematic";
        case Genre::Edm: return "EDM";
        case Genre::Ambient: return "Ambient";
        case Genre::PopPunk: return "Pop-Punk";
        case Genre::Count: break;
    }
    return "Rock";
}

const char* soundName (SoundId id)
{
    switch (id)
    {
        case SoundId::AcousticGuitar: return "Acoustic Guitar";
        case SoundId::ElectricClean: return "Electric Clean";
        case SoundId::ElectricDriven: return "Electric Driven";
        case SoundId::Piano: return "Piano";
        case SoundId::Pad: return "Pad";
        case SoundId::SawPoly: return "Saw Poly";
        case SoundId::SynthBass: return "Synth Bass";
        case SoundId::SimpleBass: return "Finger Bass";
        case SoundId::Count: break;
    }
    return "Piano";
}

const char* rhythmName (ChordRhythm r)
{
    switch (r)
    {
        case ChordRhythm::Sustained: return "Sustained";
        case ChordRhythm::Pulsing8ths: return "Pulsing 8ths";
        case ChordRhythm::Arpeggio: return "Arpeggio";
        case ChordRhythm::RockStabs: return "Rock Stabs";
        case ChordRhythm::Count: break;
    }
    return "Sustained";
}

const char* bassStyleName (BassStyle b)
{
    switch (b)
    {
        case BassStyle::Roots: return "Roots";
        case BassStyle::RootFifth: return "Root / Fifth";
        case BassStyle::Octave: return "Octave 8ths";
        case BassStyle::Walking: return "Walking";
        case BassStyle::Pulsing8ths: return "Pulsing 8ths";
        case BassStyle::Syncopated: return "Syncopated";
        case BassStyle::Count: break;
    }
    return "Roots";
}

const char* contourName (Contour c)
{
    switch (c)
    {
        case Contour::Arch: return "Arch";
        case Contour::Ascending: return "Ascending";
        case Contour::Descending: return "Descending";
        case Contour::Wave: return "Wave";
        case Contour::Count: break;
    }
    return "Arch";
}

const char* partName (Part p)
{
    switch (p)
    {
        case Part::Chords: return "Chords";
        case Part::Bass: return "Bass";
        case Part::Melody: return "Melody";
        case Part::Drums: return "Drums";
        case Part::All: return "All";
    }
    return "All";
}

int scaleLength (ScaleType st) { return defOf (st).n; }

bool scaleIntervals (ScaleType st, int* out, int cap)
{
    const auto& d = defOf (st);
    if (out == nullptr || cap < d.n)
        return false;
    for (int i = 0; i < d.n; ++i)
        out[i] = d.iv[i];
    return true;
}

std::vector<int> scalePitchClasses (ScaleType st, int keyRoot)
{
    const auto& d = defOf (st);
    std::vector<int> pcs;
    pcs.reserve (static_cast<size_t> (d.n));
    for (int i = 0; i < d.n; ++i)
        pcs.push_back (mod12 (keyRoot + d.iv[i]));
    return pcs;
}

bool scaleContainsPc (ScaleType st, int keyRoot, int pitchClass)
{
    return containsPc (scalePitchClasses (st, keyRoot), pitchClass);
}

bool scaleContainsNote (ScaleType st, int keyRoot, int midiNote)
{
    return scaleContainsPc (st, keyRoot, midiNote);
}

std::vector<int> chordIntervals (Quality q)
{
    switch (q)
    {
        case Quality::Major: return { 0, 4, 7 };
        case Quality::Minor: return { 0, 3, 7 };
        case Quality::Dim: return { 0, 3, 6 };
        case Quality::Aug: return { 0, 4, 8 };
        case Quality::Sus2: return { 0, 2, 7 };
        case Quality::Sus4: return { 0, 5, 7 };
        case Quality::Maj7: return { 0, 4, 7, 11 };
        case Quality::Min7: return { 0, 3, 7, 10 };
        case Quality::Dom7: return { 0, 4, 7, 10 };
        case Quality::Min7b5: return { 0, 3, 6, 10 };
        case Quality::Dim7: return { 0, 3, 6, 9 };
        case Quality::Maj9: return { 0, 4, 7, 11, 14 };
        case Quality::Min9: return { 0, 3, 7, 10, 14 };
        case Quality::Dom9: return { 0, 4, 7, 10, 14 };
        case Quality::Add9: return { 0, 4, 7, 14 };
        case Quality::Six: return { 0, 4, 7, 9 };
        case Quality::Min6: return { 0, 3, 7, 9 };
        case Quality::Power: return { 0, 7, 12 };
        case Quality::Dom7Sus4: return { 0, 5, 7, 10 };
        case Quality::MinMaj7: return { 0, 3, 7, 11 };
        case Quality::Add11: return { 0, 4, 7, 17 };
        case Quality::Count: break;
    }
    return { 0, 4, 7 };
}

std::vector<int> chordPitchClasses (int root, Quality q)
{
    std::vector<int> pcs;
    for (int iv : chordIntervals (q))
    {
        const int pc = mod12 (root + iv);
        if (! containsPc (pcs, pc))
            pcs.push_back (pc);
    }
    return pcs;
}

Quality diatonicTriad (ScaleType st, int degreeIndex)
{
    if (! heptatonic (st))
        return Quality::Major;
    const int n = defOf (st).n;
    degreeIndex = (degreeIndex % n + n) % n;
    int i3 = 0, i5 = 0, i7 = 0;
    tertianIntervals (st, degreeIndex, i3, i5, i7);
    return triadFromIntervals (i3, i5);
}

Quality diatonicSeventh (ScaleType st, int degreeIndex)
{
    if (! heptatonic (st))
        return Quality::Dom7;
    const int n = defOf (st).n;
    degreeIndex = (degreeIndex % n + n) % n;
    int i3 = 0, i5 = 0, i7 = 0;
    tertianIntervals (st, degreeIndex, i3, i5, i7);
    const Quality triad = triadFromIntervals (i3, i5);
    if (i7 == 11 && triad == Quality::Major)
        return Quality::Maj7;
    if (i7 == 10 && triad == Quality::Minor)
        return Quality::Min7;
    if (i7 == 10 && triad == Quality::Major)
        return Quality::Dom7;
    if (i7 == 10 && triad == Quality::Dim)
        return Quality::Min7b5;
    if (i7 == 9 && triad == Quality::Dim)
        return Quality::Dim7;
    if (i7 == 11 && triad == Quality::Minor)
        return Quality::MinMaj7;
    if (i7 == 11 && triad == Quality::Aug)
        return Quality::Maj7;
    return triad;
}

std::string chordSymbol (int root, Quality q, int bass, int keyRoot, ScaleType st)
{
    const bool flats = keyPrefersFlats (keyRoot, st);
    const Spelled rs = spellPc (root, flats);
    std::string s = printSpelled (rs);
    s += qualitySuffix (q);
    if (mod12 (bass) != mod12 (root))
    {
        const int rel = intervalBetween (root, bass);
        Spelled bs = spellFromRoot (rs, mod12 (root), rel, q);
        if (std::abs (bs.acc) > 1)
            bs = spellPc (bass, flats);
        s += '/';
        s += printSpelled (bs);
    }
    return s;
}

std::string romanNumeral (int root, Quality q, int keyRoot, ScaleType st)
{
    const int rel = intervalBetween (keyRoot, root);
    // A dominant on the tonic is I7, not a secondary dominant of IV.
    if (dominantFamily (q) && rel != 0 && rel != 7 && heptatonic (st))
    {
        const int targetRel = mod12 (rel - 7);
        const int deg = degreeIndexForRel (st, targetRel);
        if (deg >= 0)
        {
            const Quality tq = diatonicTriad (st, deg);
            return std::string ("V") + extensionText (q) + "/" + degreeNumeral (targetRel, tq);
        }
    }
    return degreeNumeral (rel, q) + extensionText (q);
}

std::vector<int> voiceLead (const std::vector<int>& previous, int root, Quality q, int low, int high, float spread)
{
    low = std::clamp (low, 24, 96);
    high = std::clamp (high, low + 7, 108);
    spread = std::clamp (spread, 0.f, 1.f);
    root = mod12 (root);
    const auto intervals = chordIntervals (q);
    const auto pcs = chordPitchClasses (root, q);

    auto stackFresh = [&]() {
        int floorNote = low + static_cast<int> ((1.f - spread) * static_cast<float> (high - low) * 0.25f);
        floorNote = std::clamp (floorNote, low, high - 7);
        int rootNote = nearestInRange (floorNote + 3, root, low, high);
        std::vector<int> notes;
        for (int iv : intervals)
        {
            int n = rootNote + iv;
            while (n < low)
                n += 12;
            while (n > high)
                n -= 12;
            if (n >= low && n <= high)
                notes.push_back (n);
        }
        notes = dedupSort (notes);
        if (spread < 0.35f && notes.size() >= 2)
        {
            // Fold extensions back toward a close grip above the lowest note.
            const int base = notes.front();
            for (size_t i = 1; i < notes.size(); ++i)
                while (notes[i] - base > 12 && notes[i] - 12 >= low)
                    notes[i] -= 12;
            notes = dedupSort (notes);
        }
        if (spread > 0.72f && notes.size() >= 3 && notes.back() + 12 <= high)
            notes.back() += 12;
        return dedupSort (notes);
    };

    if (previous.empty())
        return stackFresh();

    std::vector<int> next;
    next.reserve (previous.size());
    for (int p : previous)
        next.push_back (nearestInRange (std::clamp (p, low, high), mod12 (p) == mod12 (p) ? 0 : 0, low, high));

    // Real nearest chord tone (the placeholder above is replaced immediately).
    next.clear();
    for (int p : previous)
    {
        int best = nearestInRange (p, pcs.front(), low, high);
        int bestD = 999;
        for (int pc : pcs)
        {
            const int cand = nearestInRange (p, pc, low, high);
            const int d = std::abs (cand - p);
            if (d < bestD)
            {
                bestD = d;
                best = cand;
            }
        }
        // Octave correction if it clearly smooths the leap and stays in range.
        for (int shift : { -12, 12 })
        {
            const int alt = best + shift;
            if (alt < low || alt > high)
                continue;
            if (mod12 (alt) != mod12 (best))
                continue;
            if (std::abs (alt - p) < std::abs (best - p))
                best = alt;
        }
        next.push_back (best);
    }

    // Cover missing essential tones by retargeting a doubled voice.
    auto missing = pcs;
    for (int n : next)
        missing.erase (std::remove (missing.begin(), missing.end(), mod12 (n)), missing.end());
    for (int pc : missing)
    {
        int dup = -1;
        for (size_t i = 0; i < next.size(); ++i)
        {
            int count = 0;
            for (int n : next)
                if (mod12 (n) == mod12 (next[i]))
                    ++count;
            if (count >= 2)
            {
                dup = static_cast<int> (i);
                break;
            }
        }
        if (dup < 0 && ! next.empty())
            dup = static_cast<int> (next.size()) - 1;
        if (dup >= 0)
            next[static_cast<size_t> (dup)] = nearestInRange (next[static_cast<size_t> (dup)], pc, low, high);
    }

    if (spread > 0.75f && next.size() >= 3)
    {
        auto sorted = next;
        std::sort (sorted.begin(), sorted.end());
        if (sorted.back() + 12 <= high)
        {
            const int raised = sorted.back() + 12;
            for (int& n : next)
                if (n == sorted.back())
                {
                    n = raised;
                    break;
                }
        }
    }

    return dedupSort (next);
}

double swungBeat (double beat, float swing)
{
    if (swing <= 0.f)
        return beat;
    const double barPos = std::fmod (beat, 1.0);
    if (barPos < 0)
        return beat;
    if (std::abs (barPos - 0.5) < 0.02)
        return beat + static_cast<double> (swing) * (1.0 / 6.0);
    return beat;
}

double phraseLengthBeats (const Settings& s)
{
    return static_cast<double> (std::max (1, s.bars)) * 4.0;
}

Settings sanitize (Settings s)
{
    s.keyRoot = mod12 (s.keyRoot);
    if (static_cast<int> (s.scale) < 0 || s.scale >= ScaleType::Count)
        s.scale = ScaleType::Major;
    if (static_cast<int> (s.genre) < 0 || s.genre >= Genre::Count)
        s.genre = Genre::Rock;
    s.bars = std::clamp (s.bars, 1, 16);
    if (s.chordsPerBar != 2 && s.chordsPerBar != 4)
        s.chordsPerBar = 1;
    s.complexity = std::clamp (s.complexity, 0.f, 1.f);
    s.spread = std::clamp (s.spread, 0.f, 1.f);
    s.swing = std::clamp (s.swing, 0.f, 1.f);
    s.density = std::clamp (s.density, 0.f, 1.f);
    s.bpm = std::clamp (s.bpm, 40.f, 240.f);
    if (s.seed == 0)
        s.seed = 1;
    if (s.melodyHigh < s.melodyLow + 5)
        s.melodyHigh = s.melodyLow + 12;
    s.melodyLow = std::clamp (s.melodyLow, 36, 96);
    s.melodyHigh = std::clamp (s.melodyHigh, s.melodyLow + 5, 108);
    if (s.voicingHigh < s.voicingLow + 7)
        s.voicingHigh = s.voicingLow + 12;
    s.voicingLow = std::clamp (s.voicingLow, 36, 84);
    s.voicingHigh = std::clamp (s.voicingHigh, s.voicingLow + 7, 96);
    if (static_cast<int> (s.chordSound) < 0 || s.chordSound >= SoundId::Count)
        s.chordSound = SoundId::Piano;
    if (static_cast<int> (s.bassSound) < 0 || s.bassSound >= SoundId::Count)
        s.bassSound = SoundId::SimpleBass;
    if (static_cast<int> (s.melodySound) < 0 || s.melodySound >= SoundId::Count)
        s.melodySound = SoundId::SawPoly;
    return s;
}

Settings presetSettings (Genre g)
{
    Settings s;
    s.genre = g;
    s.bars = 8;
    s.chordsPerBar = 1;
    s.seed = 1;
    switch (g)
    {
        case Genre::Rock:
            s.keyRoot = 7;
            s.scale = ScaleType::Major;
            s.complexity = 0.32f;
            s.spread = 0.28f;
            s.rhythm = ChordRhythm::RockStabs;
            s.bass = BassStyle::RootFifth;
            s.density = 0.46f;
            s.swing = 0.08f;
            s.bpm = 124.f;
            s.drums = true;
            s.chordSound = SoundId::ElectricDriven;
            s.bassSound = SoundId::SimpleBass;
            s.melodySound = SoundId::ElectricClean;
            s.voicingLow = 52;
            s.voicingHigh = 76;
            s.melodyLow = 64;
            s.melodyHigh = 84;
            s.contour = Contour::Arch;
            break;
        case Genre::Synthwave:
            s.keyRoot = 9;
            s.scale = ScaleType::NaturalMinor;
            s.complexity = 0.44f;
            s.spread = 0.48f;
            s.rhythm = ChordRhythm::Pulsing8ths;
            s.bass = BassStyle::Pulsing8ths;
            s.density = 0.4f;
            s.swing = 0.f;
            s.bpm = 104.f;
            s.drums = true;
            s.chordSound = SoundId::SawPoly;
            s.bassSound = SoundId::SynthBass;
            s.melodySound = SoundId::SawPoly;
            s.voicingLow = 52;
            s.voicingHigh = 79;
            s.melodyLow = 69;
            s.melodyHigh = 88;
            s.contour = Contour::Arch;
            break;
        case Genre::Cinematic:
            s.keyRoot = 2;
            s.scale = ScaleType::Dorian;
            s.complexity = 0.55f;
            s.spread = 0.74f;
            s.rhythm = ChordRhythm::Sustained;
            s.bass = BassStyle::Roots;
            s.density = 0.28f;
            s.bpm = 72.f;
            s.drums = false;
            s.chordSound = SoundId::Pad;
            s.bassSound = SoundId::SimpleBass;
            s.melodySound = SoundId::Piano;
            s.voicingLow = 48;
            s.voicingHigh = 81;
            s.melodyLow = 62;
            s.melodyHigh = 86;
            s.contour = Contour::Arch;
            break;
        case Genre::Edm:
            s.keyRoot = 5;
            s.scale = ScaleType::NaturalMinor;
            s.complexity = 0.3f;
            s.spread = 0.4f;
            s.rhythm = ChordRhythm::Pulsing8ths;
            s.bass = BassStyle::Pulsing8ths;
            s.density = 0.34f;
            s.bpm = 128.f;
            s.drums = true;
            s.chordSound = SoundId::SawPoly;
            s.bassSound = SoundId::SynthBass;
            s.melodySound = SoundId::SawPoly;
            s.voicingLow = 52;
            s.voicingHigh = 76;
            s.melodyLow = 67;
            s.melodyHigh = 86;
            break;
        case Genre::Ambient:
            s.keyRoot = 9;
            s.scale = ScaleType::Lydian;
            s.complexity = 0.4f;
            s.spread = 0.82f;
            s.rhythm = ChordRhythm::Sustained;
            s.bass = BassStyle::Roots;
            s.density = 0.22f;
            s.bpm = 68.f;
            s.drums = false;
            s.chordSound = SoundId::Pad;
            s.bassSound = SoundId::SimpleBass;
            s.melodySound = SoundId::Piano;
            s.voicingLow = 50;
            s.voicingHigh = 84;
            s.melodyLow = 64;
            s.melodyHigh = 88;
            s.contour = Contour::Wave;
            break;
        case Genre::PopPunk:
            s.keyRoot = 2;
            s.scale = ScaleType::Major;
            s.complexity = 0.12f;
            s.spread = 0.16f;
            s.rhythm = ChordRhythm::Pulsing8ths;
            s.bass = BassStyle::Pulsing8ths;
            s.density = 0.55f;
            s.bpm = 176.f;
            s.drums = true;
            s.chordSound = SoundId::ElectricDriven;
            s.bassSound = SoundId::SimpleBass;
            s.melodySound = SoundId::ElectricClean;
            s.voicingLow = 52;
            s.voicingHigh = 72;
            s.melodyLow = 64;
            s.melodyHigh = 86;
            s.contour = Contour::Ascending;
            break;
        case Genre::Count:
            break;
    }
    return sanitize (s);
}

Phrase generatePhrase (Settings settings, const Phrase* existing, GenerateMode mode, int chordIndex, uint32_t salt)
{
    settings = sanitize (settings);
    Phrase phrase;
    phrase.settings = settings;

    const int n = settings.bars * settings.chordsPerBar;
    const bool sameForm = existing != nullptr && existing->settings.bars == settings.bars
                          && existing->settings.chordsPerBar == settings.chordsPerBar
                          && static_cast<int> (existing->chords.size()) == n;

    if (mode == GenerateMode::Melody && existing != nullptr)
    {
        phrase = *existing;
        phrase.settings = settings;
        phrase.settings.melodyLocked = false;
        Rng rng (settings.seed ^ 0x9E3779B9u ^ (salt * 0x85EBCA6Bu));
        phrase.melodyNotes = renderMelody (phrase.chords, phrase.settings, rng);
        applySwing (phrase.melodyNotes, settings.swing, phraseLengthBeats (settings));
        return phrase;
    }

    if (mode == GenerateMode::Bass && existing != nullptr)
    {
        phrase = *existing;
        phrase.settings = settings;
        phrase.settings.bassLocked = false;
        Rng rng (settings.seed ^ 0xC2B2AE35u ^ (salt * 0x27D4EB2Fu));
        phrase.bassNotes = renderBass (phrase.chords, phrase.settings, rng);
        applySwing (phrase.bassNotes, settings.swing, phraseLengthBeats (settings));
        return phrase;
    }

    if (mode == GenerateMode::OneChord && existing != nullptr && sameForm && chordIndex >= 0 && chordIndex < n)
    {
        phrase = *existing;
        phrase.settings = settings;
        auto& target = phrase.chords[static_cast<size_t> (chordIndex)];
        target.locked = false;
        Rng rng (settings.seed ^ (static_cast<uint32_t> (chordIndex + 1) * 0x10007u) ^ (salt * 0x45D9F3Bu));
        std::vector<Chord> scratch (static_cast<size_t> (n));
        for (int i = 0; i < n; ++i)
            scratch[static_cast<size_t> (i)] = phrase.chords[static_cast<size_t> (i)];
        // Unlock only the requested slot, then rebuild harmony with that slot free.
        for (int i = 0; i < n; ++i)
            scratch[static_cast<size_t> (i)].locked = i != chordIndex;
        if (heptatonic (settings.scale))
            buildHeptatonicChords (scratch, settings, rng);
        else
            buildPaletteChords (scratch, settings, rng);
        target = scratch[static_cast<size_t> (chordIndex)];
        target.locked = false;
        assignTiming (phrase.chords, settings);
        // Voice the edited chord from the previous voicing, then the following one if it is free.
        const std::vector<int> prev = chordIndex > 0 ? phrase.chords[static_cast<size_t> (chordIndex - 1)].voicing
                                                     : std::vector<int> {};
        target.voicing = voiceLead (prev, target.root, target.quality, settings.voicingLow, settings.voicingHigh, settings.spread);
        setChordIdentity (target, settings.keyRoot, settings.scale);
        if (chordIndex + 1 < n && ! phrase.chords[static_cast<size_t> (chordIndex + 1)].locked)
        {
            auto& nxt = phrase.chords[static_cast<size_t> (chordIndex + 1)];
            nxt.voicing = voiceLead (target.voicing, nxt.root, nxt.quality, settings.voicingLow, settings.voicingHigh, settings.spread);
        }
        phrase.chordNotes = renderRhythm (phrase.chords, settings.rhythm, rng);
        applySwing (phrase.chordNotes, settings.swing, phraseLengthBeats (settings));
        refitMelodyToChord (phrase, chordIndex);
        return phrase;
    }

    phrase.chords.assign (static_cast<size_t> (n), Chord {});
    if (sameForm)
    {
        for (int i = 0; i < n; ++i)
            if (existing->chords[static_cast<size_t> (i)].locked)
                phrase.chords[static_cast<size_t> (i)] = existing->chords[static_cast<size_t> (i)];
    }

    Rng rng (settings.seed ^ (salt * 0x9E3779B9u));
    if (heptatonic (settings.scale))
        buildHeptatonicChords (phrase.chords, settings, rng);
    else
        buildPaletteChords (phrase.chords, settings, rng);

    assignTiming (phrase.chords, settings);
    voiceAll (phrase.chords, settings);
    for (auto& c : phrase.chords)
        setChordIdentity (c, settings.keyRoot, settings.scale);

    phrase.chordNotes = renderRhythm (phrase.chords, settings.rhythm, rng);
    const bool keepBass = sameForm && existing->settings.bassLocked && ! existing->bassNotes.empty();
    const bool keepMelody = sameForm && existing->settings.melodyLocked && ! existing->melodyNotes.empty();
    if (keepBass)
        phrase.bassNotes = existing->bassNotes;
    else
        phrase.bassNotes = renderBass (phrase.chords, settings, rng);
    if (keepMelody)
        phrase.melodyNotes = existing->melodyNotes;
    else
        phrase.melodyNotes = renderMelody (phrase.chords, settings, rng);
    renderDrums (phrase, rng);

    const double len = phraseLengthBeats (settings);
    applySwing (phrase.chordNotes, settings.swing, len);
    if (! keepBass)
        applySwing (phrase.bassNotes, settings.swing, len);
    if (! keepMelody)
        applySwing (phrase.melodyNotes, settings.swing, len);
    applySwing (phrase.drumNotes, settings.swing, len);
    phrase.settings.melodyLocked = keepMelody;
    phrase.settings.bassLocked = keepBass;
    return phrase;
}

} // namespace chordsmith
