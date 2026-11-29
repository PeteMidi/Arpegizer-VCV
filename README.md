# Arpegizer — VCV Rack 2

**Arpegizer** by **Pete Midi** is an LFO-based wavetable arpeggiator for [VCV Rack 2](https://vcvrack.com/), made for live performance.

![Arpegizer panel](images/arpegizer-panel.png)

Instead of fixed up/down/order patterns, the note is picked from the held chord by a **wavetable LFO**: the wave value at each clock step maps to an index into the current note pool. Changing the wave, cycle length, phase or scale reshapes the pattern.

## Highlights

- Wavetable LFO as the pattern engine (editable CSV waves, live editing via MIDI CC 102–117)
- Live wave display with phase marker
- Octave expansion (up and down separately) and note range limits
- MIDI input or polyphonic V/Oct + Gate input
- Internal clock with swing, or external clock; RESET, LFO RST and KEY RST inputs
- LATCH with three modes: Reset, Accumulate and Gated (optional MIDI CC64 sustain control)
- Gate length, velocity and phase randomization driven by the LFO

## Documentation

See the **[User Manual](MANUAL.md)** for all controls, wavetable format and tips.

## Installation

Arpegizer is distributed through the [VCV Rack Library](https://library.vcvrack.com/). Subscribe to the plugin there and Rack installs it automatically.

## Support

Questions, bug reports and suggestions: [info@petemidi.com](mailto:info@petemidi.com) or open an [issue](../../issues) in this repository.

---

This repository contains the documentation only. Arpegizer is proprietary software; see the plugin listing for license terms.
