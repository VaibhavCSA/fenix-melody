// Drives the real plugin with a fake host and renders a picture of its window.
#include "Processor.h"
#include "Editor.h"
#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(c, msg) do { ++checks; if (! (c)) { ++failures; std::printf ("FAIL: %s\n", msg); } } while (0)

struct Host : juce::AudioPlayHead
{
    double bpm = 145, ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p;
    }
};

struct Result { int on = 0, off = 0, melodyOn = 0; float peak = 0; bool finite = true; };

static Result run (Processor& p, double beats, double bpm, int block, Host* host = nullptr)
{
    Result r;
    juce::AudioBuffer<float> audio (2, block);
    juce::MidiBuffer midi;
    const long total = (long) std::llround (beats * 60.0 / bpm * 48000.0);
    for (long done = 0; done < total; done += block)
    {
        const int n = (int) std::min<long> (block, total - done);
        audio.setSize (2, n, false, false, true);
        p.processBlock (audio, midi);
        for (const auto meta : midi)
        {
            const auto m = meta.getMessage();
            if (m.isNoteOn()) { ++r.on; r.melodyOn += m.getChannel() == 1; }
            if (m.isNoteOff()) ++r.off;
        }
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float s = audio.getSample (c, i);
                r.finite &= std::isfinite (s);
                r.peak = std::max (r.peak, std::abs (s));
            }
        if (host) host->ppq += n / 48000.0 * host->bpm / 60.0;
    }
    return r;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    Processor p;
    p.prepareToPlay (48000, 512);
    p.edit ([] (Model& m) { m.sync = false; });

    CHECK (run (p, 4, 128, 512).on == 0, "silent until played");

    for (int block : { 1, 64, 441, 4096 })
    {
        p.internalPlay = false; run (p, 1, 128, block);
        p.internalPlay = true;
        const auto v = p.view();
        const int notes = (int) v.ideas[0].size();
        const auto r = run (p, 32 - 0.01, 128, block);    // two loops
        CHECK (r.melodyOn == notes * 2, "every melody note fires exactly once per loop");
        CHECK (r.finite && r.peak > 0.05f && r.peak <= 1.0f, "audible, finite, not clipping");
        p.internalPlay = false;
        const auto s = run (p, 1, 128, block);
        CHECK (r.on + s.on == r.off + s.off, "no stuck notes after stop");
    }

    for (int sound = 0; sound < 3; ++sound)
    {
        p.edit ([sound] (Model& m) { m.sound = sound; m.pump = sound == 2; });
        p.internalPlay = true;
        CHECK (run (p, 4, 128, 256).peak > 0.03f, "each sound is audible");
        p.internalPlay = false; run (p, 1, 128, 256);
    }

    // Manual BPM: the loop length must match the typed tempo.
    p.edit ([] (Model& m) { m.bpm = 145; m.pump = false; });
    p.internalPlay = true;
    CHECK (run (p, 16 - 0.01, 145, 512).melodyOn == (int) p.view().ideas[0].size(), "one loop at 145 BPM");
    p.internalPlay = false; run (p, 1, 145, 512);

    // Host sync: follows the DAW's tempo and transport without pressing Play.
    Host host;
    p.setPlayHead (&host);
    p.edit ([] (Model& m) { m.sync = true; });
    const auto synced = run (p, 16 - 0.01, 145, 512, &host);
    CHECK (synced.melodyOn == (int) p.view().ideas[0].size(), "host transport plays one loop");
    CHECK (std::abs (p.effectiveBpm.load() - 145.0) < 0.001, "uses host BPM");
    host.playing = false;
    const auto stopped = run (p, 1, 145, 512, &host);
    CHECK (synced.on + stopped.on == synced.off + stopped.off, "no stuck notes when the DAW stops");
    p.setPlayHead (nullptr);

    // Ideas, stars, keys.
    p.toggleStar (2);
    const auto starred = p.view().ideas[2];
    p.goToSet (2);
    CHECK (p.view().ideas[2] == starred, "star survives Generate");
    p.edit ([] (Model& m) { m.autoKey = true; });
    const int root = p.view().model.root, scale = p.view().model.scale;
    p.goToSet (3);
    CHECK (p.view().model.root != root, "new key on Generate");
    p.goToSet (2);
    CHECK (p.view().model.root == root && p.view().model.scale == scale, "back restores the key");
    const auto before = p.view().ideas[0];
    p.edit ([] (Model& m) { m.sel = 0; });
    p.varySelected();
    CHECK (! (p.view().ideas[0] == before), "vary changes the idea");

    // MIDI export, then use a chord file as input.
    auto file = p.writeMidi (0);
    CHECK (file.existsAsFile(), "MIDI written");
    {
        juce::FileInputStream in (file);
        juce::MidiFile mf; CHECK (mf.readFrom (in), "MIDI reads back");
        int ons = 0;
        for (auto* e : *mf.getTrack (0)) ons += e->message.isNoteOn();
        CHECK (ons == (int) p.view().ideas[0].size(), "MIDI has every note");
        CHECK (mf.getLastTimestamp() == 960 * 16, "MIDI is exactly 4 bars");
    }
    {
        juce::MidiFile mf; mf.setTicksPerQuarterNote (480);
        juce::MidiMessageSequence seq;
        const int chords[4][3] = { {50,53,57}, {46,50,53}, {53,57,60}, {48,52,55} };  // Dm Bb F C
        for (int b = 0; b < 4; ++b)
            for (int n : chords[b])
            {
                seq.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 90), b * 1920);
                seq.addEvent (juce::MidiMessage::noteOff (1, n), (b + 1) * 1920);
            }
        mf.addTrack (seq);
        auto chordFile = juce::File::createTempFile (".mid");
        { juce::FileOutputStream out (chordFile); mf.writeTo (out); }
        CHECK (p.loadChordMidi (chordFile), "chord MIDI loads");
        const auto v = p.view();
        CHECK (v.chords[0].name == "Dm" && v.chords[1].name == "Bb" && v.chords[2].name == "F" && v.chords[3].name == "C", "chords read");
        CHECK (v.model.root == 2 && v.model.scale == 1, "key read as D minor");
        chordFile.deleteFile();
        auto junk = juce::File::createTempFile (".mid"); junk.replaceWithText ("not midi");
        CHECK (! p.loadChordMidi (junk), "bad file rejected");
        junk.deleteFile();
    }

    // Save and restore.
    juce::MemoryBlock state;
    p.getStateInformation (state);
    Processor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (q.view().ideas == p.view().ideas, "restored ideas are identical");
    juce::MemoryBlock again; q.getStateInformation (again);
    CHECK (again == state, "state round-trips exactly");
    q.setStateInformation ("garbage", 7);
    CHECK (q.view().ideas == p.view().ideas, "garbage state ignored");

    // Picture of the window.
    p.clearChordMidi();
    p.edit ([] (Model& m) { m.sync = false; m.autoKey = false; m.bpm = 145; });
    std::unique_ptr<juce::AudioProcessorEditor> editor (p.createEditor());
    CHECK (editor != nullptr, "editor opens");
    editor->setSize (1120, 860);
    if (argc > 1)
    {
        juce::File png (argv[1]); png.deleteFile();
        juce::FileOutputStream out (png);
        juce::PNGImageFormat().writeImageToStream (editor->createComponentSnapshot (editor->getLocalBounds()), out);
    }
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
