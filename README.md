# FENIX Melody (v0.1.0)

Melody idea instrument: pick a mood, key and scale, get 8 four-bar ideas, click to hear, drag the MIDI into your DAW.

## Use it
- Put it on an instrument track. Click an idea to hear it, or press your DAW's play with "Sync to DAW" on.
- Type a BPM (or use - / +) to set it yourself; this turns sync off.
- "Load chord MIDI", or drop a .mid on the window, to write over your own chords (first 4 bars, 4/4).
- Star ideas to keep them. Drag a card, or "Drag MIDI to DAW", onto a track.

## Build
Windows (Visual Studio 2022 with C++) or macOS (Xcode), plus CMake 3.22+:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release

The VST3 is in build/FenixMelody_artefacts/Release/VST3. Copy "FENIX Melody.vst3" to
C:\Program Files\Common Files\VST3 (Windows) or ~/Library/Audio/Plug-Ins/VST3 (macOS), then rescan in your DAW.
Pushing to GitHub builds both platforms automatically (see .github/workflows/build.yml).

## Known limits
No automatable parameters yet. Time signature is 4/4. Preview sounds are simple synths.
Builds are not code-signed. JUCE licence terms apply if the plugin is sold.
