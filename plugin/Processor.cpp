#include "Processor.h"
#include "Editor.h"
#include <cmath>

Processor::Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    const juce::ScopedLock sl (lock);
    rebuild();
}

bool Processor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void Processor::prepareToPlay (double sampleRate, int)
{
    rate = sampleRate > 0 ? sampleRate : 44100.0;
    position = 0;
    active.fill ({});
    voices.fill ({});
}

void Processor::rebuild()
{
    fm::Analysis analysis;
    const bool fromMidi = fm::analyseChords (model.dropped, analysis);
    chords = fromMidi ? analysis.chords : fm::harmony (model.root, model.scale);

    std::array<int, fm::kIdeas> vary {};
    std::array<const fm::Recipe*, fm::kIdeas> starred {};
    for (int i = 0; i < fm::kIdeas; ++i)
    {
        auto v = model.vary.find ({ model.set, i });
        vary[(size_t) i] = v == model.vary.end() ? 0 : v->second;
        auto s = model.starred.find (i);
        starred[(size_t) i] = s == model.starred.end() ? nullptr : &s->second;
    }
    ideas = fm::composeSet ({ model.mood, model.other, model.blend / 100.0, model.set, 0 },
                            vary, starred, model.root, model.scale, chords);

    Snapshot s;
    const auto& sel = ideas[(size_t) model.sel];
    s.numNotes = juce::jmin ((int) sel.size(), kMaxNotes);
    std::copy_n (sel.begin(), s.numNotes, s.notes.begin());
    for (int b = 0; b < fm::kBars; ++b)
    {
        s.chordSize[(size_t) b] = juce::jmin ((int) chords[(size_t) b].midi.size(), 4);
        std::copy_n (chords[(size_t) b].midi.begin(), s.chordSize[(size_t) b], s.chords[(size_t) b].begin());
    }
    s.bpm = model.bpm; s.sound = model.sound; s.sync = model.sync;
    s.chordsOn = model.chordsOn; s.pump = model.pump;
    {
        const juce::SpinLock::ScopedLockType sl (snapshotLock);
        pending = s;
        snapshotDirty = true;
    }
    ++revision;
}

Processor::View Processor::view() const
{
    const juce::ScopedLock sl (lock);
    return { model, ideas, chords };
}

void Processor::edit (const std::function<void (Model&)>& change)
{
    {
        const juce::ScopedLock sl (lock);
        change (model);
        rebuild();
    }
    sendChangeMessage();
}

void Processor::goToSet (int set)
{
    edit ([set] (Model& m)
    {
        const int next = juce::jlimit (1, 100000, set);
        if (next == m.set) return;
        m.setKeys[m.set] = { m.root, m.scale };
        auto found = m.setKeys.find (next);
        if (m.autoKey && m.dropped.empty())
        {
            if (found != m.setKeys.end()) { m.root = found->second.first; m.scale = found->second.second; }
            else
            {
                const auto& notes = fm::scales()[(size_t) m.scale].notes;
                const bool minor = std::find (notes.begin(), notes.end(), 3) != notes.end();
                m.root = (m.root + 1 + juce::Random::getSystemRandom().nextInt (11)) % 12;
                m.scale = minor ? 0 : 1;             // alternate between major and natural minor
            }
        }
        m.set = next;
    });
}

void Processor::varySelected()
{
    edit ([] (Model& m) { ++m.vary[{ m.set, m.sel }]; m.starred.erase (m.sel); });
}

void Processor::toggleStar (int slot)
{
    edit ([slot] (Model& m)
    {
        if (m.starred.erase (slot) > 0) return;
        auto v = m.vary.find ({ m.set, slot });
        m.starred[slot] = { m.mood, m.other, m.blend / 100.0, m.set, v == m.vary.end() ? 0 : v->second };
    });
}

bool Processor::loadChordMidi (const juce::File& file)
{
    juce::FileInputStream in (file);
    juce::MidiFile midi;
    if (! in.openedOk() || ! midi.readFrom (in)) return false;
    const double ppq = midi.getTimeFormat();
    if (ppq <= 0) return false;                      // SMPTE-timed files are not supported

    std::vector<fm::InputNote> notes;
    for (int t = 0; t < midi.getNumTracks(); ++t)
    {
        juce::MidiMessageSequence seq (*midi.getTrack (t));
        seq.updateMatchedPairs();
        for (auto* e : seq)
            if (e->message.isNoteOn() && e->message.getChannel() != 10 && e->noteOffObject != nullptr && notes.size() < 4000)
            {
                const double start = e->message.getTimeStamp();
                notes.push_back ({ start / ppq, (e->noteOffObject->message.getTimeStamp() - start) / ppq,
                                   e->message.getNoteNumber() });
            }
    }
    fm::Analysis analysis;
    if (! fm::analyseChords (notes, analysis)) return false;
    edit ([&] (Model& m) { m.dropped = notes; m.root = analysis.root; m.scale = analysis.scale; });
    return true;
}

void Processor::clearChordMidi() { edit ([] (Model& m) { m.dropped.clear(); }); }

bool Processor::saveMidi (int slot, const juce::File& file) const
{
    fm::Notes notes;
    double bpm;
    {
        const juce::ScopedLock sl (lock);
        notes = ideas[(size_t) juce::jlimit (0, fm::kIdeas - 1, slot)];
        bpm = model.sync ? effectiveBpm.load() : model.bpm;
    }
    constexpr int ppq = 960;
    juce::MidiMessageSequence seq;
    auto tempo = juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / bpm));
    seq.addEvent (tempo);
    for (auto& n : notes)
    {
        seq.addEvent (juce::MidiMessage::noteOn (1, n.midi, (juce::uint8) 100), n.step * ppq / 4);
        seq.addEvent (juce::MidiMessage::noteOff (1, n.midi), juce::roundToInt ((n.step + n.len) * ppq / 4));
    }
    seq.updateMatchedPairs();
    seq.addEvent (juce::MidiMessage::endOfTrack(), fm::kSteps * ppq / 4);   // exactly 4 bars long
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (ppq);
    midi.addTrack (seq);
    file.deleteFile();
    juce::FileOutputStream out (file);
    return out.openedOk() && midi.writeTo (out);
}

juce::File Processor::writeMidi (int slot) const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("FenixMelody");
    dir.createDirectory();
    auto file = dir.getChildFile ("FENIX Melody idea " + juce::String (slot + 1) + ".mid");
    return saveMidi (slot, file) ? file : juce::File();
}

// ------------------------------------------------------------------ audio

void Processor::startVoice (int note, int channel, int sound)
{
    Voice* v = &voices[0];
    for (auto& c : voices)
    {
        if (! c.on) { v = &c; break; }
        if (c.age > v->age) v = &c;
    }
    *v = {};
    v->on = true; v->note = note; v->channel = channel; v->sound = sound;
    v->inc = juce::MidiMessage::getMidiNoteInHertz (note) / rate;
}

static float saw (double phase, double inc)          // band-limited sawtooth (polyBLEP)
{
    double v = 2.0 * phase - 1.0;
    if (phase < inc)            { const double t = phase / inc;          v -= t + t - t * t - 1.0; }
    else if (phase > 1.0 - inc) { const double t = (phase - 1.0) / inc;  v -= t * t + t + t + 1.0; }
    return (float) v;
}

void Processor::renderVoices (float* out, int from, int to, double beat, double beatsPerSample, bool pump)
{
    const float attack = (float) (1.0 / (0.005 * rate)), release = (float) std::exp (-1.0 / (0.03 * rate));
    for (int i = from; i < to; ++i)
    {
        float sum = 0;
        for (auto& v : voices)
        {
            if (! v.on) continue;
            v.age += (float) (1.0 / rate);
            if (v.releasing) v.env *= release;
            else             v.env = juce::jmin (1.0f, v.env + attack);

            float s = 0, gain = 0, cutoff = 3000;
            if (v.channel == 2)          // chord pad
            {
                s = (float) (std::abs (v.phase * 4.0 - 2.0) - 1.0); gain = 0.06f; cutoff = 1300;
            }
            else if (v.sound == 0)       // lead: two detuned saws
            {
                s = 0.5f * (saw (v.phase, v.inc) + saw (v.phase2, v.inc * 1.009)); gain = 0.20f; cutoff = 3500;
            }
            else if (v.sound == 1)       // pluck: closing filter, quick decay
            {
                s = saw (v.phase, v.inc); gain = 0.26f * std::exp (-v.age * 8.0f); cutoff = 300.0f + 4700.0f * std::exp (-v.age * 12.0f);
            }
            else                         // piano-like: decaying harmonics
            {
                const double w = juce::MathConstants<double>::twoPi * v.phase;
                s = (float) (std::sin (w) + 0.4 * std::sin (2 * w) + 0.15 * std::sin (3 * w));
                gain = 0.22f * std::exp (-v.age * 2.5f); cutoff = 4000;
            }
            const float k = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) rate);
            v.low += k * (s - v.low);
            sum += v.low * gain * v.env;

            v.phase += v.inc;          if (v.phase >= 1.0)  v.phase -= 1.0;
            v.phase2 += v.inc * 1.009; if (v.phase2 >= 1.0) v.phase2 -= 1.0;
            if (v.releasing && v.env < 0.001f) v.on = false;
        }
        if (pump)
        {
            const double b = beat + i * beatsPerSample;
            sum *= (float) (0.25 + 0.75 * juce::jmin (1.0, (b - std::floor (b)) / 0.75));
        }
        out[i] = std::tanh (sum);
    }
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    buffer.clear();
    const int n = buffer.getNumSamples();
    if (n == 0 || buffer.getNumChannels() == 0) return;

    if (snapshotDirty.load())
    {
        const juce::SpinLock::ScopedTryLockType sl (snapshotLock);
        if (sl.isLocked()) { live = pending; snapshotDirty = false; }
    }

    double bpm = live.bpm, hostBeat = 0;
    bool hostPlaying = false;
    if (live.sync)
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition())
            {
                if (auto t = pos->getBpm()) bpm = *t;
                if (auto q = pos->getPpqPosition(); q && pos->getIsPlaying()) { hostPlaying = true; hostBeat = *q; }
            }
    bpm = juce::jlimit (20.0, 400.0, bpm);
    effectiveBpm = bpm;

    const bool run = hostPlaying || internalPlay.load();
    const double perSample = bpm / 60.0 / rate, length = n * perSample;
    if (hostPlaying) position = hostBeat;
    else if (! run)  position = 0;

    // Collect this block's events: note-offs first, so a repeated note restarts cleanly.
    std::array<Event, 256> events;
    int count = 0;
    auto push = [&] (int sample, bool on, int note, int channel)
    {
        if (count < (int) events.size()) events[(size_t) count++] = { juce::jlimit (0, n - 1, sample), on, note, channel };
    };
    for (auto& a : active)
    {
        if (! a.used) continue;
        if (! run || a.remaining < length) { push (run ? (int) (a.remaining / perSample) : 0, false, a.note, a.channel); a.used = false; }
        else a.remaining -= length;
    }
    if (run)
    {
        constexpr double eps = 1.0e-9;
        auto trigger = [&] (double startBeat, double beats, int note, int channel)
        {
            const double t = startBeat + 16.0 * std::ceil ((position - eps - startBeat) / 16.0);
            if (t >= position + length - eps) return;
            const double offset = juce::jmax (0.0, t - position);
            const int at = (int) (offset / perSample);
            for (auto& a : active)
                if (a.used && a.note == note && a.channel == channel) { push (at, false, note, channel); a.used = false; }
            push (at, true, note, channel);
            const double left = offset + beats;
            if (left < length) { push ((int) (left / perSample), false, note, channel); return; }
            for (auto& a : active)
                if (! a.used) { a = { note, channel, left - length, true }; return; }
        };
        for (int i = 0; i < live.numNotes; ++i)
            trigger (live.notes[(size_t) i].step / 4.0, live.notes[(size_t) i].len / 4.0, live.notes[(size_t) i].midi, 1);
        if (live.chordsOn)
            for (int bar = 0; bar < fm::kBars; ++bar)
                for (int k = 0; k < live.chordSize[(size_t) bar]; ++k)
                    trigger (bar * 4.0, 3.9, live.chords[(size_t) bar][(size_t) k], 2);
    }
    // insertion sort: stable and allocation-free
    for (int i = 1; i < count; ++i)
    {
        const Event e = events[(size_t) i];
        int j = i;
        for (; j > 0 && events[(size_t) j - 1].sample > e.sample; --j) events[(size_t) j] = events[(size_t) j - 1];
        events[(size_t) j] = e;
    }

    float* out = buffer.getWritePointer (0);
    int done = 0;
    for (int i = 0; i < count; ++i)
    {
        const Event& e = events[(size_t) i];
        renderVoices (out, done, e.sample, position, perSample, live.pump && run);
        done = e.sample;
        if (e.on)
        {
            midi.addEvent (juce::MidiMessage::noteOn (e.channel, e.note, (juce::uint8) 100), e.sample);
            startVoice (e.note, e.channel, live.sound);
        }
        else
        {
            midi.addEvent (juce::MidiMessage::noteOff (e.channel, e.note), e.sample);
            for (auto& v : voices)
                if (v.on && ! v.releasing && v.note == e.note && v.channel == e.channel) v.releasing = true;
        }
    }
    renderVoices (out, done, n, position, perSample, live.pump && run);
    for (int ch = 1; ch < buffer.getNumChannels(); ++ch) buffer.copyFrom (ch, 0, buffer, 0, 0, n);

    running = run;
    playPosition = run ? (float) (std::fmod (juce::jmax (0.0, position), 16.0) / 16.0) : 0.0f;
    if (run) position += length;
}

// ------------------------------------------------------------------ state

void Processor::getStateInformation (juce::MemoryBlock& data)
{
    const juce::ScopedLock sl (lock);
    juce::XmlElement x ("FenixMelody");
    x.setAttribute ("version", 1);
    x.setAttribute ("mood", model.mood);       x.setAttribute ("other", model.other);
    x.setAttribute ("blend", model.blend);     x.setAttribute ("set", model.set);
    x.setAttribute ("sel", model.sel);         x.setAttribute ("root", model.root);
    x.setAttribute ("scale", model.scale);     x.setAttribute ("sound", model.sound);
    x.setAttribute ("bpm", model.bpm);         x.setAttribute ("sync", model.sync);
    x.setAttribute ("autoKey", model.autoKey); x.setAttribute ("chordsOn", model.chordsOn);
    x.setAttribute ("pump", model.pump);
    for (auto& [key, take] : model.vary)
    {
        auto* e = x.createNewChildElement ("vary");
        e->setAttribute ("set", key.first); e->setAttribute ("slot", key.second); e->setAttribute ("take", take);
    }
    for (auto& [slot, r] : model.starred)
    {
        auto* e = x.createNewChildElement ("star");
        e->setAttribute ("slot", slot); e->setAttribute ("mood", r.mood); e->setAttribute ("other", r.other);
        e->setAttribute ("blend", r.blend); e->setAttribute ("set", r.set); e->setAttribute ("vary", r.vary);
    }
    for (auto& [set, key] : model.setKeys)
    {
        auto* e = x.createNewChildElement ("key");
        e->setAttribute ("set", set); e->setAttribute ("root", key.first); e->setAttribute ("scale", key.second);
    }
    for (auto& nt : model.dropped)
    {
        auto* e = x.createNewChildElement ("chordNote");
        e->setAttribute ("s", nt.startBeat); e->setAttribute ("l", nt.lengthBeats); e->setAttribute ("n", nt.midi);
    }
    copyXmlToBinary (x, data);
}

void Processor::setStateInformation (const void* data, int size)
{
    auto x = getXmlFromBinary (data, size);
    if (x == nullptr || ! x->hasTagName ("FenixMelody")) return;
    const int lastMood = (int) fm::moods().size() - 1, lastScale = (int) fm::scales().size() - 1;
    auto num = [] (const juce::XmlElement& e, const char* name, int fallback, int lo, int hi)
    { return juce::jlimit (lo, hi, e.getIntAttribute (name, fallback)); };

    Model m;                                         // every value is range-checked: a damaged file must not crash
    m.mood  = num (*x, "mood", 0, 0, lastMood);      m.other = num (*x, "other", 1, 0, lastMood);
    m.blend = num (*x, "blend", 0, 0, 100);          m.set   = num (*x, "set", 1, 1, 100000);
    m.sel   = num (*x, "sel", 0, 0, fm::kIdeas - 1); m.root  = num (*x, "root", 9, 0, 11);
    m.scale = num (*x, "scale", 1, 0, lastScale);    m.sound = num (*x, "sound", 1, 0, 2);
    const double bpm = x->getDoubleAttribute ("bpm", 128.0);
    m.bpm = std::isfinite (bpm) ? juce::jlimit (60.0, 200.0, bpm) : 128.0;
    m.sync = x->getBoolAttribute ("sync", true);     m.autoKey = x->getBoolAttribute ("autoKey", false);
    m.chordsOn = x->getBoolAttribute ("chordsOn", true); m.pump = x->getBoolAttribute ("pump", false);
    for (auto* e : x->getChildIterator())
    {
        if (e->hasTagName ("vary"))
            m.vary[{ num (*e, "set", 1, 1, 100000), num (*e, "slot", 0, 0, 7) }] = num (*e, "take", 0, 0, 100000);
        else if (e->hasTagName ("star"))
            m.starred[num (*e, "slot", 0, 0, 7)] = { num (*e, "mood", 0, 0, lastMood), num (*e, "other", 1, 0, lastMood),
                juce::jlimit (0.0, 1.0, e->getDoubleAttribute ("blend")), num (*e, "set", 1, 1, 100000), num (*e, "vary", 0, 0, 100000) };
        else if (e->hasTagName ("key"))
            m.setKeys[num (*e, "set", 1, 1, 100000)] = { num (*e, "root", 9, 0, 11), num (*e, "scale", 1, 0, lastScale) };
        else if (e->hasTagName ("chordNote") && m.dropped.size() < 4000)
        {
            const double s = e->getDoubleAttribute ("s"), l = e->getDoubleAttribute ("l");
            if (std::isfinite (s) && std::isfinite (l) && s >= 0 && l > 0 && s < 1.0e6 && l < 1.0e6)
                m.dropped.push_back ({ s, l, num (*e, "n", 60, 0, 127) });
        }
    }
    edit ([&] (Model& current) { current = m; });
}

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
