#include "Engine.h"
#include <algorithm>
#include <cstdio>
#include <string>

static int failures = 0, checks = 0;
#define CHECK(c, msg) do { ++checks; if (! (c)) { ++failures; std::printf ("FAIL: %s\n", msg); } } while (0)

int main (int argc, char** argv)
{
    using namespace fm;
    // "dump" prints ideas so they can be compared with the web prototype.
    if (argc > 1 && std::string (argv[1]) == "dump")
    {
        for (int root = 0; root < 12; root += 1)
            for (int s = 0; s < (int) scales().size(); ++s)
                for (int m = 0; m < (int) moods().size(); ++m)
                    for (double blend : { 0.0, 0.3, 0.7 })
                    {
                        const Recipe r { m, (m + 3) % 8, blend, 1 + (root + s) % 5, m % 2 };
                        const auto ch = harmony (root, s);
                        for (int slot = 0; slot < kIdeas; slot += 3)
                        {
                            for (auto& n : compose (r, slot, root, s, ch)) std::printf ("%d:%d:%.4f,", n.step, n.midi, n.len);
                            std::printf ("\n");
                        }
                    }
        return 0;
    }

    long outOfKey = 0, badRange = 0, dupScreens = 0, screens = 0;
    const std::array<const Recipe*, kIdeas> none {};
    const std::array<int, kIdeas> vary {};
    for (int root = 0; root < 12; ++root)
        for (int s = 0; s < (int) scales().size(); ++s)
            for (int m = 0; m < 8; ++m)
                for (int set = 1; set <= 5; ++set)
                {
                    const auto ideas = composeSet ({ m, (m + 1) % 8, 0.0, set, 0 }, vary, none, root, s, harmony (root, s));
                    ++screens;
                    bool dup = false;
                    for (int i = 0; i < kIdeas; ++i)
                        for (int j = i + 1; j < kIdeas; ++j) dup |= ideas[(size_t) i] == ideas[(size_t) j];
                    dupScreens += dup;
                    for (auto& idea : ideas)
                        for (auto& n : idea)
                        {
                            const auto& sc = scales()[(size_t) s].notes;
                            outOfKey += std::find (sc.begin(), sc.end(), (n.midi - root + 120) % 12) == sc.end();
                            badRange += n.midi < 55 || n.midi > 88 || n.step < 0 || n.step >= kSteps || n.step + n.len > kSteps;
                        }
                }
    std::printf ("screens=%ld\n", screens);
    CHECK (outOfKey == 0, "every note is in the chosen scale");
    CHECK (badRange == 0, "notes stay in range and inside the 4-bar loop");
    CHECK (dupScreens == 0, "no screen shows two identical ideas");

    const auto am = harmony (9, 1);
    CHECK (am[0].name == "Am" && am[1].name == "F" && am[2].name == "C" && am[3].name == "G", "A minor chords");
    const auto cM = harmony (0, 0);
    CHECK (cM[0].name == "C" && cM[1].name == "G" && cM[2].name == "Am" && cM[3].name == "F", "C major chords");

    // Chord MIDI drop-in: build known progressions in all 12 keys and read them back.
    int right = 0, total = 0;
    for (int s = 0; s <= 1; ++s)
        for (int root = 0; root < 12; ++root)
        {
            const auto src = harmony (root, s);
            std::vector<InputNote> in;
            for (int b = 0; b < kBars; ++b)
                for (int n : src[(size_t) b].midi) in.push_back ({ 8.0 + b * 4.0, 4.0, n });
            Analysis a;
            const bool ok = analyseChords (in, a);
            bool names = ok;
            for (int b = 0; b < kBars; ++b) names &= a.chords[(size_t) b].name == src[(size_t) b].name;
            CHECK (names, "dropped chords keep their names");
            ++total; right += a.root == root && a.scale == s;
        }
    std::printf ("key detection: %d of %d block-chord progressions\n", right, total);
    CHECK (right == total, "key detection on clean block chords");
    Analysis a;
    CHECK (! analyseChords ({}, a), "empty MIDI is rejected");

    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
