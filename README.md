# Barberwire

A moving-notch filter effect (VST3 and AU) for macOS on Apple Silicon.

A dry path runs against a wet path that is delayed, phase-rotated and sent through a chain of all-pass filters. The two cancel at a series of notches, and rotating the phase moves them endlessly up or down. There is no FFT, and the plugin reports zero latency.

## Controls

- **Notches:** Rate (centre is Freeze; can sync to tempo), Phase, Delay, Spread, Freq, Pinch, Notches, Stretch, Stack
- **Feedback:** X/Y pad, Invert, Clip, DC cut
- **Output:** band limit, wet gain, mix, output
- **Rack:** Filter, Distort, Multiband, EQ. Drag a card's header to reorder.
- **LFOs:** four, with drawable curves, tempo sync, offset and smoothing. Free, Retrigger or One shot.
- **Trigger:** audio hits or MIDI notes

Drag an LFO tab onto a knob to connect it. Option-drag the knob to set the amount. Right-click to remove or invert. In a curve, double-click adds or removes a point, and dragging a line bends it.

## Build

Every push to `main` builds on GitHub and updates the `latest` release. Locally:

    cmake -B build -DCMAKE_BUILD_TYPE=Release -DBW_BUILD_TESTS=ON
    cmake --build build --config Release -j 4

JUCE 8 is downloaded automatically and has its own licence terms.
