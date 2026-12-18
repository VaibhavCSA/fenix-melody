#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace fm {

const std::vector<Mood>& moods()
{
    static const std::vector<Mood> m {
        { "Euphoric",   0xFFFFB347, "Hands up, rising",    {0,3,6,8,11,14},      76, 4,  1, 0.75, "high register, rising lines and a syncopated 3-3-2 rhythm." },
        { "Melancholy", 0xFF7FB2FF, "Longing, falling",    {0,6,8,12},           72, 2, -1, 0.60, "long notes that step downwards." },
        { "Dark",       0xFFB79CFF, "Low and menacing",    {0,3,10,13},          62, 2, -1, 0.60, "low register and a sparse, narrow, falling line. Try the Phrygian scale." },
        { "Hypnotic",   0xFF4FD1C5, "Loop that locks in",  {0,2,4,6,8,10,12,14}, 69, 1,  0, 0.90, "steady 8th notes that move very little." },
        { "Dreamy",     0xFFF3A6D8, "Floating, spacious",  {0,8,14},             76, 5,  0, 0.55, "few long notes with wide gaps between them." },
        { "Tense",      0xFFFF7A6B, "Build before a drop", {0,1,4,7,8,9,12,15},  69, 2,  1, 0.45, "a clustered rhythm that keeps climbing. Try Harmonic minor." },
        { "Groovy",     0xFFB5E655, "Bouncy, off-beat",    {2,3,7,10,11,14},     69, 3,  0, 0.75, "short off-beat notes that leave room for the kick." },
        { "Triumphant", 0xFFFFD84D, "Big festival hook",   {0,4,6,8,12},         74, 7,  1, 0.85, "wide jumps of a fourth or fifth that land on chord tones on strong beats." } };
    return m;
}

const std::vector<Scale>& scales()
{
    static const std::vector<int> maj {0,2,4,5,7,9,11}, min {0,2,3,5,7,8,10};
    static const std::vector<Scale> s {
        { "Major", maj, maj, {0,4,5,3} },
        { "Natural minor", min, min, {0,5,2,6} },
        { "Harmonic minor", {0,2,3,5,7,8,11}, {0,2,3,5,7,8,11}, {0,5,3,4} },
        { "Melodic minor",  {0,2,3,5,7,9,11}, {0,2,3,5,7,9,11}, {0,3,4,0} },
        { "Dorian",         {0,2,3,5,7,9,10}, {0,2,3,5,7,9,10}, {0,3,0,6} },
        { "Phrygian",       {0,1,3,5,7,8,10}, {0,1,3,5,7,8,10}, {0,1,0,6} },
        { "Lydian",         {0,2,4,6,7,9,11}, {0,2,4,6,7,9,11}, {0,1,0,4} },
        { "Mixolydian",     {0,2,4,5,7,9,10}, {0,2,4,5,7,9,10}, {0,6,3,0} },
        { "Locrian",        {0,1,3,5,6,8,10}, {0,1,3,5,6,8,10}, {0,1,6,0} },
        { "Phrygian dominant", {0,1,4,5,7,8,10}, {0,1,4,5,7,8,10}, {0,1,0,6} },
        { "Hungarian minor",   {0,2,3,6,7,8,11}, {0,2,3,6,7,8,11}, {0,5,4,0} },
        { "Harmonic major",    {0,2,4,5,7,8,11}, {0,2,4,5,7,8,11}, {0,3,4,0} },
        { "Major pentatonic", {0,2,4,7,9},    maj, {0,4,5,3} },
        { "Minor pentatonic", {0,3,5,7,10},   min, {0,5,2,6} },
        { "Minor blues",      {0,3,5,6,7,10}, min, {0,3,0,4} },
        { "Major blues",      {0,2,3,4,7,9},  maj, {0,3,0,4} } };
    return s;
}

const char* noteName (int pc)
{
    static const char* n[] = { "C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B" };
    return n[((pc % 12) + 12) % 12];
}

Chords harmony (int root, int si)
{
    const auto& sc = scales()[(size_t) si];
    Chords out;
    for (int bar = 0; bar < kBars; ++bar)
    {
        const int d = sc.progression[(size_t) bar];
        int iv[3];
        for (int k = 0; k < 3; ++k) { const int i = d + k * 2; iv[k] = sc.chordParent[(size_t) (i % 7)] + (i >= 7 ? 12 : 0); }
        const int third = iv[1] - iv[0], fifth = iv[2] - iv[0];
        const char* kind = third == 3 ? (fifth == 6 ? "dim" : "m") : (fifth == 8 ? "aug" : (fifth == 6 ? "(b5)" : ""));
        const int low = (root > 6 ? 36 : 48) + root;
        auto& c = out[(size_t) bar];
        c.name = std::string (noteName (root + iv[0])) + kind;
        for (int x : iv) { c.pcs.push_back ((root + x) % 12); c.midi.push_back (low + x); }
    }
    return out;
}

namespace {
// Park-Miller generator: the same numbers on every platform, and the same as the web prototype.
struct Rng {
    int64_t s;
    explicit Rng (int64_t seed) : s (seed) { for (int i = 0; i < 6; ++i) next(); }
    double next() { s = (s * 48271) % 2147483647; return (double) s / 2147483647.0; }
};
int jsRound (double x) { return (int) std::floor (x + 0.5); }
}

Notes compose (const Recipe& r, int slot, int root, int si, const Chords& chords)
{
    std::vector<int> scale;
    for (int x : scales()[(size_t) si].notes) scale.push_back ((root + x) % 12);
    const auto& a = moods()[(size_t) r.mood];
    const auto& b = moods()[(size_t) r.other];
    const double t = r.blend;
    auto mix = [t] (double x, double y) { return x + (y - x) * t; };
    Rng rnd (((int64_t) r.set * 999983 + slot * 7919 + r.mood * 104729 + (int64_t) r.vary * 15485863) % 2147483646 + 1);
    const auto& src = t < 0.5 ? a : b;
    Rng rr (((int64_t) r.set * 31 + slot * 17 + r.mood * 5) % 2147483646 + 1);

    std::vector<int> rhythm;
    for (size_t k = 0; k < src.onsets.size(); ++k)
        if (k == 0 || rr.next() > 0.22) rhythm.push_back (src.onsets[k]);
    const int adds = (int) std::floor (rr.next() * 3);
    for (int i = 0; i < adds; ++i)
    {
        const int s = 2 * (int) std::floor (rr.next() * 8);
        if (std::find (rhythm.begin(), rhythm.end(), s) == rhythm.end()) rhythm.push_back (s);
    }
    std::sort (rhythm.begin(), rhythm.end());

    const double base = mix (a.base, b.base), leap = mix (a.leap, b.leap), ct = mix (a.chordTone, b.chordTone);
    Notes notes;
    double prev = base + jsRound ((rnd.next() - 0.5) * 7);
    for (int bar = 0; bar < kBars; ++bar)
        for (size_t k = 0; k < rhythm.size(); ++k)
        {
            const int st = rhythm[k];
            const bool strong = st == 0 || st == 8;
            std::vector<int> inKey;
            for (int pc : chords[(size_t) bar].pcs)
                if (std::find (scale.begin(), scale.end(), pc) != scale.end()) inKey.push_back (pc);
            const bool useChord = ! inKey.empty() && (strong || rnd.next() < ct);
            const auto& pcs = useChord ? inKey : scale;
            const double r1 = rnd.next();   // drawn in separate statements so the order is fixed
            const double r2 = rnd.next();
            const double target = prev + src.dir * leap * r1 + (r2 - 0.5) * 2 * leap + (base - prev) * 0.35;
            double best = prev, dist = 99;
            for (int p = 55; p <= 88; ++p)
                if (std::find (pcs.begin(), pcs.end(), p % 12) != pcs.end())
                {
                    const double d = std::abs (p - target);
                    if (d < dist) { dist = d; best = p; }
                }
            prev = best;
            const int next = k + 1 < rhythm.size() ? rhythm[k + 1] : 16;
            notes.push_back ({ bar * 16 + st, std::max (1.0, (next - st) * 0.85), (int) best });
        }
    return notes;
}

std::array<Notes, kIdeas> composeSet (const Recipe& cur, const std::array<int, kIdeas>& vary,
                                      const std::array<const Recipe*, kIdeas>& starred,
                                      int root, int scale, const Chords& chords)
{
    std::array<Notes, kIdeas> out;
    for (int i = 0; i < kIdeas; ++i)
    {
        Recipe p = cur; p.vary = vary[(size_t) i];
        if (starred[(size_t) i] != nullptr) p = *starred[(size_t) i];
        const int v = p.vary;
        auto n = compose (p, i, root, scale, chords);
        for (int k = 1; starred[(size_t) i] == nullptr && k < 30
                        && std::find (out.begin(), out.begin() + i, n) != out.begin() + i; ++k)
        {
            p.vary = v + 1000 * k;
            n = compose (p, i, root, scale, chords);
        }
        out[(size_t) i] = std::move (n);
    }
    return out;
}

bool analyseChords (const std::vector<InputNote>& in, Analysis& out)
{
    if (in.empty()) return false;
    double first = in.front().startBeat, last = 0;
    for (auto& n : in) first = std::min (first, n.startBeat);
    first = std::floor (first / 4.0) * 4.0;   // start of the bar holding the first note
    for (auto& n : in) last = std::max (last, n.startBeat + n.lengthBeats - first);
    const int bars = std::max (1, std::min (kBars, (int) std::ceil (last / 4.0 - 0.01)));

    std::array<double, 12> total {};
    std::array<std::array<double, 12>, kBars> w {};
    std::array<int, kBars> low; low.fill (128);
    for (auto& n : in)
    {
        const double s = n.startBeat - first, e = s + n.lengthBeats;
        for (int b = 0; b < bars; ++b)
        {
            const double o = std::min (e, (b + 1) * 4.0) - std::max (s, b * 4.0);
            if (o <= 0.05) continue;
            w[(size_t) b][(size_t) (n.midi % 12)] += o;
            total[(size_t) (n.midi % 12)] += o;
            low[(size_t) b] = std::min (low[(size_t) b], n.midi);
        }
    }

    // Key: most time inside the scale; ties broken towards the first chord's bass note.
    double bestScore = -1;
    const int bass = low[0] < 128 ? low[0] % 12 : 0;
    for (int si = 0; si <= 1; ++si)
        for (int root = 0; root < 12; ++root)
        {
            double score = 0;
            for (int x : scales()[(size_t) si].notes) score += total[(size_t) ((root + x) % 12)];
            // scale fit first, then the first chord's bass note, then how often the root appears
            score = score * 1000.0 + (root == bass ? 500.0 : 0.0) + total[(size_t) root];
            if (score > bestScore) { bestScore = score; out.root = root; out.scale = si; }
        }

    for (int bar = 0; bar < kBars; ++bar)
    {
        int b = bar % bars;
        if (low[(size_t) b] == 128) b = 0;
        std::vector<std::pair<double, int>> order;
        for (int pc = 0; pc < 12; ++pc)
            if (w[(size_t) b][(size_t) pc] > 0) order.push_back ({ -w[(size_t) b][(size_t) pc], pc });
        std::sort (order.begin(), order.end());
        if (order.size() > 4) order.resize (4);

        Chord c;
        const int rootPc = low[(size_t) b] < 128 ? low[(size_t) b] % 12 : out.root;
        for (auto& o : order) c.pcs.push_back (o.second);
        auto has = [&] (int iv) { return std::find (c.pcs.begin(), c.pcs.end(), (rootPc + iv) % 12) != c.pcs.end(); };
        c.name = std::string (noteName (rootPc)) + (has (3) ? "m" : "");
        const int base = (rootPc > 6 ? 36 : 48) + rootPc;
        for (int pc : c.pcs) c.midi.push_back (base + ((pc - rootPc + 12) % 12));
        std::sort (c.midi.begin(), c.midi.end());
        out.chords[(size_t) bar] = c;
    }
    return true;
}

} // namespace fm
