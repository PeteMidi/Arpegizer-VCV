# Arpegizer — User Manual

**Pete Midi** · VCV Rack module · version 2.0.0

---

## Introduction

**Arpegizer** is a versatile arpeggiator for VCV Rack made for live performance. According to the basic functionality of an arpeggiator, you play or hold one or more notes (MIDI keyboard or polyphonic **1 V/Oct + Gate**), and Arpegizer picks **one note at a time** from that pool (chord) on each clock step. You can extend the pool by adding octaves, similar to classical arpeggiators. But with Arpegizer you have more options: you can add upper and lower octaves separately, and you can specify upper and lower limits of the note range. 

The most important difference as compared to classical arpeggiators is that, unlike the usual up/down/order patterns, note selection in Arpegizer is driven by an **LFO wavetable**: a repeating shape maps the actual LFO amplitude to an index into the current chord. Changing the wave, cycle length, phase, or scale reshapes the pattern without switching to a separate “arp mode.” While playing, you can modify/distort the waveform or use the LFO amplitude to also affect note length and/or velocity.

### Key features

- **Wavetable LFO as the pattern engine** — ramps, triangles, sines, custom CSV waves, and more define *which* held note plays on each step.
- **Live wave display** — the panel shows the active wave and a moving phase marker while the engine runs.
- **Chord-aware indexing** — octave expansion (OCT DN / OCT UP) widens the note pool; the LFO always scans the specified note range (RNG LO / RNG HI).
- **MIDI and CV input** — use either a MIDI device (logo button) or poly **V/Oct + Gate**; when both CV ports are patched, CV takes priority over MIDI note input. Output is monophonic, one note and gate at a time, suited to a single voice or MIDI/CV voice chain. 
- **Swing and clock sync** — internal BPM clock with musical divisions, or an external clock input. For internal clock, you can adjust a swing factor.
- **Randomization** — random can be gradually added as a phase jitter, which varies the LFO position.

---

## Quick start

1. Patch **V/Oct** and **GATE** outputs to your oscillator and envelope (or use **CV-MIDI** downstream).
2. Send notes via **MIDI** (click the logo, choose device/channel) or patch **V/Oct** + **GATE** inputs.
3. Set **CLOCK** (default **1/16**) and **BPM** if not using external **CLOCK**.
4. Choose a **WAVE** and adjust **CYCLE** so the LFO completes over the phrase length you want.
5. Turn **REPEAT** on if you want a gate on every step, even when the same note repeats.

---

## Panel controls (top to bottom)

### Row 1 — Clock, MIDI, Swing, Repeat

| Control | Type | Description |
|--------|------|-------------|
| **BPM** | Knob | Internal tempo (30–300 BPM). Used when the **CLOCK** jack is **not** patched. |
| **CLOCK** | Knob | Step division relative to the beat: **1/1**, **1/2**, **1/2D**, **1/4**, **1/4D**, **1/4T**, **1/8**, **1/8D**, **1/8T**, **1/16** (default), **1/16D**, **1/16T**, **1/32**. |
| **MIDI** | Button | Opens the MIDI input menu (device and channel). Default channel: **All channels**. |
| **SWING** | Knob | Swing amount (0–100%). Delays **odd** steps only; works with the internal clock grid for 1/8, 1/16 and 1/32. |
| **REPEAT** | Switch | **On** (green): gate on every step. **Off**: gate only when the selected step index **changes** (suppresses retriggering on repeated steps, creating rests when GATE < 1). **Right-click** (macOS: Ctrl-click): **Retrigger at phase 0** (default on) — forces a gate at LFO cycle start / after RESET so beat 1 is not dropped when REPEAT is off. |

### Row 2 — Range, Octaves, Latch

| Control | Type | Description |
|--------|------|-------------|
| **RNG LO** | Knob | Lowest MIDI note (0–127) considered for the chord pool. |
| **RNG HI** | Knob | Highest MIDI note (0–127) considered for the chord pool. |
| **OCT DN** | Knob | Add up to **3** octave-down copies of each held note (0–3, default **0**). |
| **OCT UP** | Knob | Add up to **3** octave-up copies of each held note (0–3, default **0**). |
| **LATCH** | Switch | **On** (red): released notes stay in the pool. **Right-click** selects the latch mode: **Reset (clear on new phrase)** (default) — the last chord keeps playing after all keys are released; the next note-on after that clears the old pool and starts a new chord; **Accumulate (latch add)** — the chord keeps playing and notes keep stacking until Latch is switched off; **Gated (add while keys held, stop on release)** — notes are added to the pool as long as at least one key is held, and the arpeggio stops as soon as all keys are released (the pool is cleared); **MIDI CC64 controls Latch** — sustain pedal toggles Latch (≥64 on, &lt;64 off). |

Held notes outside **RNG LO…RNG HI** are ignored. With octave expansion, the LFO index runs over all in-range notes including shifted octaves.

### LFO wave display

A small scope shows the **current wavetable** (cyan) and the **phase position** (orange vertical line). In the module browser / Library preview, a default sine is shown so the panel is never empty.

### Row 3 — LFO

| Control | Type | Description |
|--------|------|-------------|
| **WAVE** | Knob | Select wavetable (waves are loaded from `res/waveforms/waves.csv`). |
| **CYCLE** | Knob | LFO period in **beats** (display shows effective length; range 1–128, default 4 beats). **Right-click** for **Quantize to clock** (default on: cycle snaps to whole step counts) and **Snap to grid** (integer beats 1–16). |
| **PHASE** | Knob | Start phase offset (0…1) added to the LFO position. |
| **RAND** | Knob | Random phase jitter per step (0 = off). |
| **SCALE** | Knob | Scales the range of LFO amplitude values. Combined with **SCL MOD** below, which sets the origin of the scaling. |

On each clock step, the module reads the wave at the current LFO phase and maps that value (0…1) to a chord index: `floor(value × N)` where **N** is the number of notes in the pool.

### Row 4 — Gate, Velocity, Scale mode

| Control | Type | Description |
|--------|------|-------------|
| **GATE** | Knob | Base gate length as a fraction of the step (0…1). |
| **G-MOD** | Knob | Adds LFO value × **G-MOD** to gate length (can shorten or lengthen per step). |
| **VELO** | Knob | Base velocity voltage on **VELO** output (0–10 V). |
| **V-MOD** | Knob | Adds LFO value × **V-MOD** to velocity. |
| **SCL MOD** | Switch | How **SCALE** is applied to the wave: **Floor**, **Center** (default), or **Ceil**. |

### Row 5 — Clock, Reset, LFO reset, Key reset

| Control | Type | Description |
|--------|------|-------------|
| **CLOCK** | Input | External clock (**gate/trigger**, ≥ 1 V). When patched, **BPM** and **SWING** are ignored and step length follows incoming pulses; the **CLOCK** knob still sets the beat-per-step ratio used to scale **CYCLE** length. |
| **RESET** | Input | Full transport reset: step counter, swing grid and LFO phase → 0. Use for measure sync (e.g. drum sequencer 1/1). |
| **LFO RST** | Input | LFO phase only (via phase offset). Clock/swing raster keeps running without a break. |
| **LFO RST** | Button | Same as **LFO RST** input. |
| **KEY RST** | Switch | **On** (yellow): LFO phase resets on **phrase start** — the first note-on after **no** keys are held (same as **LFO RST**, not a full transport reset). |

### Row 6 — Note I/O

| Jack | Direction | Description |
|------|-----------|-------------|
| **V/OCT** | Input | Polyphonic 1 V/Oct pitch (middle C = 0 V). |
| **GATE** | Input | Polyphonic gate (≥ 1 V = on). Both **V/OCT** and **GATE** must be patched for CV note input; then CV overrides MIDI notes. |
| **V/OCT** | Output | Monophonic arpeggiated pitch (1 V/Oct). |
| **GATE** | Output | Gate for the current arp note. |
| **VELO** | Output | Velocity as control voltage (from **VELO** / **V-MOD** and the LFO). |

---

## Wavetables

Waves are loaded from **`res/waveforms/waves.csv`** inside the plugin package. If the file is missing or invalid, built-in fallback waves are used (**RAMP UP**, **RAMP DOWN**, **TRIANGLE**, **SINE**, **RECT**).

**Included waves (v2.0.0):** RAMP UP, RAMP DOWN, TRIANGLE, SINE, RECT, RollerCoaster, Nervous, Swell, Ripple, SemiRand-01…03, DUpDown-01…02, Noisy, Arpache-01, Arpache-02.

The LFO interpolates **linearly** between sample points over one **CYCLE**.

### CSV format

Each line is one wave:

```text
NAME,v0,v1,v2,...,vN
```

| Field | Meaning |
|-------|---------|
| **NAME** | Display name for the **WAVE** knob (e.g. `SINE`, `RollerCoaster`) |
| **v0…vN** | Sample values in the range **0.0–1.0** (inclusive) |

Example (16 samples):

```text
RAMP UP,0.000000,0.066667,...,1.000000
SINE,0.500000,0.703368,...,0.500000
```

### Editing tips

- **Number of samples is flexible** — you may use 8, 16, 32, … columns. Shorter tables are coarser; longer tables allow finer shapes. The LFO still spans the full cycle with linear interpolation.
- **All waves must share the same length** — every row must have the same number of value columns. If lengths differ (or a value is outside 0…1 / not a number), the file is rejected and the built-in set is loaded instead.
- **16 samples is a sweet spot** — enough detail for useful shapes, and **fully editable via MIDI CC** (see below): one CC per sample.
- Keep one wave name + values per line; no blank columns in the middle of a row.
- After editing `res/waveforms/waves.csv` in the installed plugin folder, restart Rack (or add a new module instance) so the changes are loaded. Runtime MIDI CC edits do **not** rewrite the CSV.

### MIDI CC wave edit

You can reshape the **currently selected** wave live from a MIDI controller (e.g. MIDI Fighter Twister):

| MIDI | Effect |
|------|--------|
| **CC#102–117** | Set samples **0–15** of the active wave |
| CC value **0–127** | Mapped to sample amplitude **0…1** |

Only the first **16** samples are reachable this way. With a 16-point CSV that covers the whole wave; with longer tables, samples beyond index 15 stay as loaded from the file.

CC edits are **runtime-only** (lost on reload unless you recreate them). They are independent of note input: if **V/OCT** and **GATE** inputs are patched, chords come from CV while MIDI CCs can still edit the wave via the MIDI device selected with the **MIDI** button.

---

## Tips

- **Musical phrases**: With **KEY RST** ON each new chord starts the wave from a defined phase; leave it off for continuous motion across chord changes.
- **Polymetric patterns**: Since **CYCLE** and **CLOCK** can be chosen independently, odd ratios can result in interesting ever-changing patterns.
- **Smooth motion**: With **SINE** or **TRIANGLE** waves, a suitable **CYCLE** length that meets your chord size and low **RAND** values you can approximate classical up/down patterns while adding subtle variations.
- **External sync**: Drive **CLOCK** from a master clock module or a dedicated step sequencer for flexible trigger patterns; use **RESET** to align with song start.
- **Rhythm with rests**: Turn **REPEAT** off to avoid retriggering when the LFO lands on the same index twice in a row. The resulting rests can create interesting rhythmic patterns!

---

## Credits

**Arpegizer** by **Pete** / **Pete Midi**.

For updates and support, see the plugin listing in the VCV Library.
