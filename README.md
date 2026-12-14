# Arpegizer — VCV Rack 2

**Arpegizer** by **Pete Midi** is an LFO-based wavetable arpeggiator for [VCV Rack 2](https://vcvrack.com/), made for live performance.

![Arpegizer panel](images/arpegizer-panel.png)

Instead of fixed up/down/order patterns, the note is picked from the held chord by a **wavetable LFO**: the wave value at each clock step maps to an index into the current note pool. Changing the wave, cycle length, phase or scale reshapes the pattern.

## Highlights

- Wavetable LFO as the pattern engine (editable CSV waves, live editing via MIDI CC 102–117)
- Live wave display with phase marker
- Octave expansion (up and down separately) and note range limits
- MIDI input or polyphonic V/Oct + Gate input
- Internal clock with swing, or external clock; RESET and LFO RST inputs, plus LFO RST button and KEY RST switch
- LATCH with three modes: Reset, Accumulate and Gated (optional MIDI CC64 sustain control)
- Gate length, velocity and phase randomization driven by the LFO

## Documentation

See the **[User Manual](MANUAL.md)** for all controls, wavetable format and tips.

## Installation

**VCV Rack Library (recommended):** Arpegizer is available in the [VCV Rack Library](https://library.vcvrack.com/). Subscribe to the plugin there and Rack installs it automatically.

**Manual download:** Download the file for your platform from the **[latest release](https://github.com/PeteMidi/Arpegizer-VCV/releases/latest)**:

| Platform | File |
|----------|------|
| macOS, Apple Silicon (M1 and later) | `PeteMidi-Arpegizer-2.0.0-mac-arm64.vcvplugin` |
| macOS, Intel | `PeteMidi-Arpegizer-2.0.0-mac-x64.vcvplugin` |
| Windows (64 bit) | `PeteMidi-Arpegizer-2.0.0-win-x64.vcvplugin` |
| Linux (64 bit) | `PeteMidi-Arpegizer-2.0.0-lin-x64.vcvplugin` |

Then in Rack choose **Help → Open user folder**, copy the file into the `plugins-<platform>` folder (for example `plugins-mac-arm64`) and restart Rack. Rack unpacks the file by itself. Requires VCV Rack 2.

## Building from source

Requires the [VCV Rack 2 SDK](https://vcvrack.com/downloads/) and a C++17 compiler toolchain (`make`, `jq`, `zstd`):

```bash
export RACK_DIR=/path/to/Rack-SDK
make dist
```

This creates the installable `.vcvplugin` package in `dist/`. Use `make install` to install it directly into your local Rack 2 user folder.

## Support

Questions, bug reports and suggestions: [info@petemidi.com](mailto:info@petemidi.com) or open an [issue](../../issues) in this repository. Please note that pull requests are not accepted.

## License

All **source code** (`src/`) and wavetable definitions (`res/waveforms/`) are **Copyright © 2026 Peter Meinicke (Pete Midi)** and licensed under the **GNU General Public License v3.0 or later** (`GPL-3.0-or-later`). See [LICENSE.txt](LICENSE.txt) for the full license text.

### Brand Assets & Artwork

The brand name **Pete Midi** and the logo (`res/logoNew.png`) are **Copyright © 2026 Peter Meinicke (Pete Midi). All rights reserved.**
They are not covered by the GPLv3 license and may not be used, copied, or redistributed in derivative works without explicit permission. Redistribution as part of unmodified official builds (including via the VCV Library) is permitted.
