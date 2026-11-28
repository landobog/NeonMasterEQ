# NEON//MASTER EQ

8-band mastering EQ for Windows (VST3 + standalone). 64-bit processing, cyberpunk UI.

## Features
- 8 parametric bands: Bell, Low Shelf, High Shelf, Notch, Band Pass (+/-24 dB, Q 0.1-18, 20 Hz-20 kHz)
- Per-band stereo mode: Stereo / Mid / Side / Left / Right (true M/S mastering moves)
- **Dynamic EQ on every band**: threshold, range (+/-24 dB), attack, release. A dynamic cut ducks a
  frequency only when it gets loud (e.g. 808 resonance, hat sizzle); the display shows the live offset
- Low Cut and High Cut with 6/12/24/36/48/72 dB/oct Butterworth slopes
- **Saturation**: tanh with anti-aliasing (ADAA), drive, tube-style warmth (even harmonics), mix
- **Bass Mono**: 24 dB/oct Linkwitz-Riley on the side channel, adjustable corner (40-300 Hz)
- **Stereo Width** 0-200%
- **Soft Clipper** with a hard ceiling (-12..0 dB) and activity lamp
- Real-time spectrum analyzer (pre + post), combined EQ curve, selected-band highlight
- Input / output gain, LED ladder meters with peak hold and clip lamps
- A/B compare with copy, bypass, 13 presets (8 tuned for bass-heavy hip hop / trap / glitch masters)
- Zero latency, 64-bit filters, click-free smoothing; state saved with your DAW project

Signal chain: input gain > low/high cut > bands (with dynamic EQ) > bass mono + width >
saturation > output gain > clipper.

## Using the display
- Double-click empty space: add a band there
- Drag a node: frequency + gain (hold Shift for fine control)
- Mouse wheel over a node: Q
- Right-click a node: shape, stereo mode, reset, delete
- Double-click a node: reset its gain

## Building on Windows (no downloads needed)
JUCE is bundled in the `JUCE` folder, so the build is fully offline. You only need
**Visual Studio 2022** (workload "Desktop development with C++") and **CMake** installed.

Double-click `build_windows.bat`. It builds everything, puts `Neon Master EQ.exe` and
`Neon Master EQ.vst3` in a `release` folder, and offers to install the VST3 into
`C:\Program Files\Common Files\VST3\` (rescan plugins in your DAW afterwards).

No Visual Studio? Push this folder to a GitHub repo instead: the included workflow
(Actions tab) builds it in the cloud and gives you a downloadable `NeonMasterEQ-Windows`
artifact containing the .vst3 and .exe.

JUCE 8.0.6 (bundled). JUCE is AGPL/commercial: fine for personal use;
a commercial release needs a JUCE license.
