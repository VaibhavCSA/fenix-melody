#include "Editor.h"

namespace {
const juce::Colour bg (0xFF101418), surface (0xFF1A2129), raised (0xFF232B34), line (0xFF39434F),
                   ink (0xFFEDF1F5), muted (0xFFA7B1BD);
juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}
void drawNotes (juce::Graphics& g, const fm::Notes& notes, juce::Rectangle<float> area, juce::Colour c, float height)
{
    g.setColour (c);
    for (auto& n : notes)
        g.fillRoundedRectangle (area.getX() + area.getWidth() * (float) n.step / 64.0f,
                                area.getY() + area.getHeight() * (float) (89 - n.midi) / 35.0f,
                                juce::jmax (2.0f, area.getWidth() * (float) n.len / 64.0f - 1.0f), height, 1.5f);
}
}

Look::Look()
{
    setColour (juce::TextButton::buttonColourId, raised);
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::ComboBox::backgroundColourId, raised);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::ComboBox::outlineColourId, raised);
    setColour (juce::ComboBox::arrowColourId, muted);
    setColour (juce::PopupMenu::backgroundColourId, surface);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::Slider::trackColourId, muted);
    setColour (juce::Slider::thumbColourId, ink);
    setColour (juce::Slider::backgroundColourId, line);
}
juce::Font Look::getTextButtonFont (juce::TextButton&, int) { return font (14.0f); }
void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (c.brighter (down ? 0.2f : over ? 0.1f : 0.0f));
    g.fillRoundedRectangle (r, 8.0f);
    const auto outline = b.findColour (juce::ComboBox::outlineColourId);
    if (outline != raised) { g.setColour (outline); g.drawRoundedRectangle (r, 8.0f, 2.0f); }
}

void IdeaCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (selected ? juce::Colour (0xFF26313C) : surface);
    g.fillRoundedRectangle (r, 10.0f);
    if (selected) { g.setColour (colour); g.drawRoundedRectangle (r, 10.0f, 2.0f); }
    g.setColour (ink);
    g.setFont (font (14.0f, true));
    g.drawText ("Idea " + juce::String (index + 1) + (playing ? "  playing" : ""), 10, 6, getWidth() - 46, 22,
                juce::Justification::centredLeft);
    g.setColour (starred ? colour : muted);
    juce::Path star;
    star.addStar (starArea().getCentre().toFloat(), 5, 4.0f, 9.0f);
    if (starred) g.fillPath (star); else g.strokePath (star, juce::PathStrokeType (1.3f));
    drawNotes (g, notes, r.reduced (10.0f).withTrimmedTop (26.0f), colour, 4.0f);
}
void IdeaCard::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() > 8 && onDrag) { dragging = true; onDrag(); }
}
void IdeaCard::mouseUp (const juce::MouseEvent& e)
{
    if (dragging || ! getLocalBounds().contains (e.getPosition())) return;
    if (starArea().contains (e.getPosition())) { if (onStar) onStar(); }
    else if (onPick) onPick();
}

void Roll::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xFF161C23));
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (line);
    for (int bar = 1; bar < 4; ++bar) g.fillRect (r.getWidth() * (float) bar / 4.0f, 0.0f, 1.0f, r.getHeight());
    drawNotes (g, notes, r, colour, juce::jmax (4.0f, r.getHeight() / 37.0f));
    if (head >= 0) { g.setColour (ink); g.fillRect (r.getWidth() * head, 0.0f, 2.0f, r.getHeight()); }
}

void MidiHandle::paint (juce::Graphics& g)
{
    g.setColour (colour);
    g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1.0f), 8.0f, 2.0f);
    g.setColour (ink);
    g.setFont (font (14.0f, true));
    g.drawText ("Drag MIDI to DAW", getLocalBounds(), juce::Justification::centred);
}
void MidiHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging && e.getDistanceFromDragStart() > 8 && onDrag) { dragging = true; onDrag(); }
}

Panel::Panel (Processor& p) : proc (p)
{
    for (auto* c : std::initializer_list<juce::Component*> { &load, &clear, &autoKey, &sync, &slower, &faster, &play,
             &back, &forward, &generate, &blendMood, &vary, &chordsButton, &pumpButton, &exportButton,
             &key, &scale, &bpm, &blend, &roll, &handle })
        addAndMakeVisible (c);

    for (int i = 0; i < 8; ++i)
    {
        auto& b = moodButtons[(size_t) i];
        b.setButtonText (juce::String (fm::moods()[(size_t) i].name) + "\n" + fm::moods()[(size_t) i].feel);
        b.onClick = [this, i] { proc.edit ([i] (Model& m) { m.mood = i; }); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < fm::kIdeas; ++i)
    {
        auto& c = cards[(size_t) i];
        c.index = i;
        c.onPick = [this, i]
        {
            const bool wasSelected = state.model.sel == i;
            proc.edit ([i] (Model& m) { m.sel = i; });
            // While the DAW is driving playback, a click only switches ideas, so Stop in the DAW really stops.
            if (proc.running.load() && ! proc.internalPlay.load()) return;
            proc.internalPlay = ! (wasSelected && proc.internalPlay.load());
        };
        c.onStar = [this, i] { proc.toggleStar (i); };
        c.onDrag = [this, i] { dragIdea (i); };
        addAndMakeVisible (c);
    }
    const char* sounds[] = { "Lead", "Pluck", "Piano" };
    for (int i = 0; i < 3; ++i)
    {
        auto& b = soundButtons[(size_t) i];
        b.setButtonText (sounds[i]);
        b.onClick = [this, i] { proc.edit ([i] (Model& m) { m.sound = i; }); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < 12; ++i) key.addItem (fm::noteName (i), i + 1);
    for (int i = 0; i < (int) fm::scales().size(); ++i) scale.addItem (fm::scales()[(size_t) i].name, i + 1);
    key.onChange   = [this] { const int v = key.getSelectedId() - 1;   if (v >= 0) proc.edit ([v] (Model& m) { m.root = v; }); };
    scale.onChange = [this] { const int v = scale.getSelectedId() - 1; if (v >= 0) proc.edit ([v] (Model& m) { m.scale = v; }); };
    key.setTitle ("Key"); scale.setTitle ("Scale");

    bpm.setEditable (true, true);
    bpm.setTitle ("BPM");
    bpm.setJustificationType (juce::Justification::centred);
    bpm.setColour (juce::Label::backgroundColourId, bg);
    bpm.setColour (juce::Label::outlineColourId, line);
    bpm.setColour (juce::Label::textColourId, ink);
    bpm.onTextChange = [this] { commitBpm(); };
    auto step = [this] (int d)
    {
        const double now = state.model.sync ? proc.effectiveBpm.load() : state.model.bpm;
        proc.edit ([=] (Model& m) { m.bpm = juce::jlimit (60.0, 200.0, std::round (now) + d); m.sync = false; });
    };
    slower.onClick = [step] { step (-1); };
    faster.onClick = [step] { step (1); };
    sync.onClick = [this] { proc.edit ([] (Model& m) { m.sync = ! m.sync; }); };

    blend.setRange (0, 100, 1);
    blend.setTitle ("Mood blend");
    blend.onValueChange = [this] { const int v = (int) blend.getValue(); proc.edit ([v] (Model& m) { m.blend = v; }); };
    blendMood.onClick = [this]
    {
        proc.edit ([] (Model& m) { m.other = (m.other + 1) % 8; if (m.other == m.mood) m.other = (m.other + 1) % 8; });
    };
    autoKey.onClick = [this] { proc.edit ([] (Model& m) { m.autoKey = ! m.autoKey; }); };
    play.onClick = [this] { proc.internalPlay = ! proc.internalPlay.load(); };
    back.onClick = [this] { proc.goToSet (state.model.set - 1); };
    forward.onClick = generate.onClick = [this] { proc.goToSet (state.model.set + 1); };
    vary.onClick = [this] { proc.varySelected(); };
    chordsButton.onClick = [this] { proc.edit ([] (Model& m) { m.chordsOn = ! m.chordsOn; }); };
    pumpButton.onClick = [this] { proc.edit ([] (Model& m) { m.pump = ! m.pump; }); };
    load.onClick = [this] { openMidi(); };
    clear.onClick = [this] { proc.clearChordMidi(); };
    exportButton.onClick = [this] { exportMidi(); };
    handle.onDrag = [this] { dragIdea (state.model.sel); };
    setSize (W, H);
    refresh();
}

void Panel::commitBpm()
{
    const double v = bpm.getText().getDoubleValue();
    if (v > 0) proc.edit ([v] (Model& m) { m.bpm = juce::jlimit (60.0, 200.0, std::round (v)); m.sync = false; });
    else refresh();
}

void Panel::openMidi()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a chord MIDI file", juce::File(), "*.mid;*.midi");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [safe = juce::Component::SafePointer<Panel> (this)] (const juce::FileChooser& c)
        {
            if (safe == nullptr || c.getResult() == juce::File()) return;
            safe->message = safe->proc.loadChordMidi (c.getResult()) ? "" : "That file has no notes I can read.";
            safe->repaint();
        });
}

void Panel::exportMidi()
{
    chooser = std::make_unique<juce::FileChooser> ("Save this idea",
        juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("FENIX Melody.mid"), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe = juce::Component::SafePointer<Panel> (this)] (const juce::FileChooser& c)
        {
            if (safe == nullptr || c.getResult() == juce::File()) return;
            if (! safe->proc.saveMidi (safe->state.model.sel, c.getResult().withFileExtension ("mid")))
                safe->message = "Could not save the file.";
            safe->repaint();
        });
}

void Panel::dragIdea (int slot)
{
    const auto file = proc.writeMidi (slot);
    if (file.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ file.getFullPathName() }, false, this);
}

void Panel::refresh()
{
    seenRevision = proc.revision.load();
    state = proc.view();
    const auto& m = state.model;
    const juce::Colour colour (fm::moods()[(size_t) m.mood].colour);
    auto ring = [&] (juce::Button& b, bool on) { b.setColour (juce::ComboBox::outlineColourId, on ? colour : raised); b.repaint(); };

    for (int i = 0; i < 8; ++i)
    {
        auto& b = moodButtons[(size_t) i];
        const juce::Colour c (fm::moods()[(size_t) i].colour);
        b.setColour (juce::TextButton::buttonColourId, i == m.mood ? c : bg);
        b.setColour (juce::TextButton::textColourOffId, i == m.mood ? bg : ink);
        b.setColour (juce::ComboBox::outlineColourId, c);
        b.repaint();
    }
    for (int i = 0; i < fm::kIdeas; ++i)
    {
        auto& c = cards[(size_t) i];
        c.notes = state.ideas[(size_t) i]; c.colour = colour;
        c.selected = i == m.sel; c.starred = m.starred.count (i) > 0;
        c.repaint();
    }
    roll.notes = state.ideas[(size_t) m.sel]; roll.colour = colour; roll.repaint();
    handle.colour = colour; handle.repaint();
    for (int i = 0; i < 3; ++i) ring (soundButtons[(size_t) i], i == m.sound);
    key.setSelectedId (m.root + 1, juce::dontSendNotification);
    scale.setSelectedId (m.scale + 1, juce::dontSendNotification);
    autoKey.setButtonText (m.autoKey ? "New key on Generate: on" : "New key on Generate: off");
    ring (autoKey, m.autoKey);
    sync.setButtonText (m.sync ? "Sync to DAW: on" : "Sync to DAW: off");
    ring (sync, m.sync);
    if (! bpm.isBeingEdited())
        bpm.setText (juce::String (juce::roundToInt (m.sync ? proc.effectiveBpm.load() : m.bpm)), juce::dontSendNotification);
    blend.setValue (m.blend, juce::dontSendNotification);
    blendMood.setButtonText ("Blend: " + juce::String (fm::moods()[(size_t) m.other].name) + " " + juce::String (m.blend) + "%");
    chordsButton.setButtonText (m.chordsOn ? "Mute chords" : "Unmute chords");
    pumpButton.setButtonText (m.pump ? "Sidechain: on" : "Sidechain: off");
    ring (pumpButton, m.pump);
    generate.setColour (juce::TextButton::buttonColourId, colour);
    generate.setColour (juce::TextButton::textColourOffId, bg);
    generate.repaint();
    clear.setEnabled (! m.dropped.empty());
    repaint();
}

void Panel::tick()
{
    if (seenRevision != proc.revision.load()) refresh();
    const bool run = proc.running.load() || proc.internalPlay.load();
    play.setButtonText (proc.internalPlay.load() ? "Stop" : "Play");
    roll.head = run ? proc.playPosition.load() : -1.0f;
    roll.repaint();
    for (int i = 0; i < fm::kIdeas; ++i)
    {
        auto& c = cards[(size_t) i];
        const bool playing = run && i == state.model.sel;
        if (c.playing != playing) { c.playing = playing; c.repaint(); }
    }
    if (state.model.sync && ! bpm.isBeingEdited())
        bpm.setText (juce::String (juce::roundToInt (proc.effectiveBpm.load())), juce::dontSendNotification);
}

void Panel::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const juce::Colour colour (fm::moods()[(size_t) state.model.mood].colour);
    g.setFont (font (28.0f, true));
    g.setColour (ink);    g.drawText ("FENIX", 20, 16, 90, 40, juce::Justification::centredLeft);
    g.setColour (colour); g.drawText ("MELODY", 112, 16, 130, 40, juce::Justification::centredLeft);

    g.setColour (line);
    g.drawRoundedRectangle (250.0f, 16.0f, 600.0f, 40.0f, 10.0f, 1.0f);
    for (int b = 0; b < fm::kBars; ++b)
    {
        juce::Rectangle<int> chip (262 + b * 146, 22, 138, 28);
        g.setColour (raised); g.fillRoundedRectangle (chip.toFloat(), 6.0f);
        g.setColour (ink);    g.setFont (font (15.0f));
        g.drawText (state.chords[(size_t) b].name, chip, juce::Justification::centred);
    }
    g.setColour (muted); g.setFont (font (14.0f));
    g.drawText ("Key", 20, 66, 30, 40, juce::Justification::centredLeft);
    g.drawText ("Scale", 140, 66, 42, 40, juce::Justification::centredLeft);
    g.drawText ("BPM", 912, 66, 40, 40, juce::Justification::centredLeft);

    g.setColour (surface);
    g.fillRoundedRectangle (20.0f, 120.0f, 230.0f, 670.0f, 12.0f);
    g.setColour (ink); g.setFont (font (15.0f, true));
    g.drawText ("MOOD", 34, 128, 100, 24, juce::Justification::centredLeft);

    g.setColour (muted); g.setFont (font (13.0f));
    const juce::String hint = message.isNotEmpty() ? message
        : state.model.dropped.empty() ? "Click an idea to hear it. Drag a card into your DAW."
                                      : "Using your chord MIDI. Clear MIDI to go back to key chords.";
    g.drawText (hint, 500, 120, 420, 44, juce::Justification::centred);
    g.drawText ("Set " + juce::String (state.model.set), 396, 120, 60, 44, juce::Justification::centred);

    g.setColour (surface);
    g.fillRoundedRectangle (264.0f, 752.0f, 836.0f, 38.0f, 8.0f);
    g.setColour (colour); g.setFont (font (14.0f, true));
    const auto& mood = fm::moods()[(size_t) state.model.mood];
    const juce::String lead = "Why it sounds " + juce::String (mood.name) + ": ";
    g.drawText (lead, 276, 752, 190, 38, juce::Justification::centredLeft);
    g.setColour (ink); g.setFont (font (14.0f));
    g.drawFittedText (mood.why, 468, 752, 624, 38, juce::Justification::centredLeft, 2);
}

void Panel::resized()
{
    load.setBounds (862, 16, 140, 40);   clear.setBounds (1008, 16, 92, 40);
    key.setBounds (52, 68, 76, 38);      scale.setBounds (186, 68, 180, 38);
    autoKey.setBounds (376, 68, 214, 38);
    sync.setBounds (740, 68, 160, 38);   bpm.setBounds (952, 68, 62, 38);
    slower.setBounds (1018, 68, 40, 38); faster.setBounds (1060, 68, 40, 38);

    for (int i = 0; i < 8; ++i) moodButtons[(size_t) i].setBounds (32, 156 + i * 62, 206, 56);
    blendMood.setBounds (32, 660, 206, 40);
    blend.setBounds (32, 708, 206, 30);

    play.setBounds (264, 120, 88, 44);   back.setBounds (356, 120, 40, 44);
    forward.setBounds (456, 120, 40, 44); generate.setBounds (924, 120, 176, 44);
    for (int i = 0; i < fm::kIdeas; ++i)
        cards[(size_t) i].setBounds (264 + (i % 4) * 211, 176 + (i / 4) * 132, 203, 122);
    roll.setBounds (264, 448, 836, 292);

    for (int i = 0; i < 3; ++i) soundButtons[(size_t) i].setBounds (20 + i * 80, 804, 74, 40);
    vary.setBounds (270, 804, 120, 40);  chordsButton.setBounds (398, 804, 126, 40);
    pumpButton.setBounds (532, 804, 126, 40);
    exportButton.setBounds (768, 804, 116, 40); handle.setBounds (892, 804, 208, 40);
}

Editor::Editor (Processor& p) : AudioProcessorEditor (p), panel (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (panel);
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) Panel::W / Panel::H);
    setResizeLimits (728, 559, 1680, 1290);
    setSize (952, 731);               // fits a 1080p screen; drag the corner to resize
    startTimerHz (30);
}
Editor::~Editor() { stopTimer(); setLookAndFeel (nullptr); }
void Editor::paint (juce::Graphics& g) { g.fillAll (bg); }
void Editor::resized()
{
    const float s = juce::jmin ((float) getWidth() / Panel::W, (float) getHeight() / Panel::H);
    panel.setTransform (juce::AffineTransform::scale (s));
}
bool Editor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && (files[0].endsWithIgnoreCase (".mid") || files[0].endsWithIgnoreCase (".midi"));
}
void Editor::filesDropped (const juce::StringArray& files, int, int)
{
    // Ignore our own exports dragged back onto the window.
    if (files.isEmpty() || juce::File (files[0]).getParentDirectory().getFileName() == "FenixMelody") return;
    panel.message = panel.proc.loadChordMidi (juce::File (files[0])) ? "" : "That file has no notes I can read.";
    panel.repaint();
}
