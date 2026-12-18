#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <map>
#include "Engine.h"

// Everything the window can change. Message-thread side, guarded by Processor::lock.
struct Model {
    int mood = 0, other = 1, blend = 0, set = 1, sel = 0, root = 9, scale = 1, sound = 1;
    double bpm = 128.0;
    bool sync = true, autoKey = false, chordsOn = true, pump = false;
    std::map<std::pair<int,int>, int> vary;          // (set, slot) -> take number
    std::map<int, fm::Recipe> starred;               // slot -> recipe
    std::map<int, std::pair<int,int>> setKeys;       // set -> (root, scale)
    std::vector<fm::InputNote> dropped;              // chord MIDI, if one was dropped in
};

class Processor : public juce::AudioProcessor, public juce::ChangeBroadcaster
{
public:
    Processor();

    const juce::String getName() const override { return "FENIX Melody"; }
    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.5; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- window actions ----
    struct View { Model model; std::array<fm::Notes, fm::kIdeas> ideas; fm::Chords chords; };
    View view() const;
    void edit (const std::function<void (Model&)>&);
    void goToSet (int set);
    void varySelected();
    void toggleStar (int slot);
    bool loadChordMidi (const juce::File&);
    void clearChordMidi();
    juce::File writeMidi (int slot) const;           // temp .mid for drag or export
    bool saveMidi (int slot, const juce::File&) const;

    std::atomic<bool> internalPlay { false }, running { false };
    std::atomic<float> playPosition { 0.0f };
    std::atomic<double> effectiveBpm { 128.0 };
    std::atomic<int> revision { 0 };

private:
    static constexpr int kMaxNotes = 160;
    struct Snapshot {
        std::array<fm::Note, kMaxNotes> notes {}; int numNotes = 0;
        std::array<std::array<int,4>, fm::kBars> chords {}; std::array<int, fm::kBars> chordSize {};
        double bpm = 128.0; int sound = 1; bool sync = true, chordsOn = true, pump = false;
    };
    struct Active { int note = 0, channel = 1; double remaining = 0; bool used = false; };
    struct Voice { bool on = false, releasing = false; int note = 0, channel = 1, sound = 1;
                   double phase = 0, phase2 = 0, inc = 0; float env = 0, age = 0, low = 0; };
    struct Event { int sample; bool on; int note, channel; };

    void rebuild();                                  // call with lock held
    void renderVoices (float* out, int from, int to, double beatAtStart, double beatsPerSample, bool pump);
    void startVoice (int note, int channel, int sound);

    juce::CriticalSection lock;
    Model model;
    std::array<fm::Notes, fm::kIdeas> ideas;
    fm::Chords chords;

    juce::SpinLock snapshotLock;
    Snapshot pending, live;
    std::atomic<bool> snapshotDirty { false };

    std::array<Active, 64> active {};
    std::array<Voice, 32> voices {};
    double rate = 44100.0, position = 0.0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Processor)
};
