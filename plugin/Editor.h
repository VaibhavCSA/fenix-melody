#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include "Processor.h"

struct Look : juce::LookAndFeel_V4
{
    Look();
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

// A small piano roll with a star and drag-to-DAW.
struct IdeaCard : juce::Component
{
    fm::Notes notes; juce::Colour colour; int index = 0;
    bool selected = false, starred = false, playing = false, dragging = false;
    std::function<void()> onPick, onStar, onDrag;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    juce::Rectangle<int> starArea() const { return { getWidth() - 34, 4, 30, 26 }; }
};

struct Roll : juce::Component
{
    fm::Notes notes; juce::Colour colour; float head = -1;
    void paint (juce::Graphics&) override;
};

struct MidiHandle : juce::Component
{
    juce::Colour colour; std::function<void()> onDrag; bool dragging = false;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent& e) override;
};

// Laid out at a fixed design size; the editor scales it to fit the window.
struct Panel : juce::Component
{
    static constexpr int W = 1120, H = 860;
    explicit Panel (Processor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void tick();
    void openMidi();
    void exportMidi();
    void dragIdea (int slot);
    void commitBpm();

    Processor& proc;
    Processor::View state;
    std::array<juce::TextButton, 8> moodButtons;
    std::array<IdeaCard, fm::kIdeas> cards;
    std::array<juce::TextButton, 3> soundButtons;
    juce::TextButton load { "Load chord MIDI" }, clear { "Clear MIDI" }, autoKey, sync, slower { "-" }, faster { "+" },
                     play { "Play" }, back { "<" }, forward { ">" }, generate { "Generate 8 new" }, blendMood,
                     vary { "Vary selected" }, chordsButton, pumpButton, exportButton { "Export MIDI" };
    juce::ComboBox key, scale;
    juce::Label bpm;
    juce::Slider blend { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
    Roll roll;
    MidiHandle handle;
    juce::String message;
    std::unique_ptr<juce::FileChooser> chooser;
    int seenRevision = -1;
};

class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget,
               public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit Editor (Processor&);
    ~Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
private:
    void timerCallback() override { panel.tick(); }
    Look look;
    Panel panel;
};
