// Copyright (c) 2026 Peter Meinicke (Pete Midi)
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "rack.hpp"
#include <cstdint>
#include <string>
#include <vector>

struct ArpModule : rack::Module {
	static constexpr int MAX_CV_CHANNELS = 16;
	static constexpr int MAX_WAVES = 128;
	static constexpr int MAX_WAVE_LENGTH = 256;

	// === IDs ===
	enum ParamIds {
		BPM_PARAM = 0,
		CLOCK_RATE_PARAM,
		LATCH_PARAM,
		KEY_RESET_PARAM,
		REPEAT_PARAM,
		SWING_PARAM,
		loNote_PARAM,
		hiNote_PARAM,
		downOcts_PARAM,
		upOcts_PARAM,
		LFO_CYCLE_LENGTH_PARAM,
		LFO_WAVEFORM_PARAM,
		LFO_START_PHASE_PARAM,
		LFO_SCALE_PARAM,
		RAND_PARAM,
		LFO_RESET_TRIGGER_PARAM,
		GATE_PARAM,
		G_MOD_PARAM,
		VELO_PARAM,
		V_MOD_PARAM,
		SCALE_MOD_PARAM,
		NUM_PARAMS
	};

	enum InputIds {
		PITCH_INPUT = 0,
		GATE_INPUT,
		CLOCK_INPUT,
		RESET_INPUT,
		LFO_RESET_INPUT,
		CTL_INPUT, // reserved / hidden (not on panel)
		NUM_INPUTS
	};

	enum OutputIds {
		NOTE_OUTPUT = 0,
		GATE_OUTPUT,
		VELO_OUTPUT,
		NUM_OUTPUTS
	};

	enum LightIds {
		LATCH_LIGHT = 0,
		KEY_RESET_LIGHT,
		REPEAT_LIGHT,
		NUM_LIGHTS
	};

	// === Datenstrukturen ===
	uint8_t  noteArray[128] = {0};
	uint32_t velocitySum[128] = {0};
	uint16_t velocityCount[128] = {0};
	uint8_t  maxVelocity[128] = {0};
	uint8_t  chordBuffer[128];

	uint32_t sequencerStep = 0;
	float sequencerTimeAccum = 0.0f;
	float lfoPhase = 0.0f;
	float lfoRandOffset = 0.0f;
	/** LFO-only Reset: verschiebt die Wave-Phase, ohne sequencerStep/Swing-Raster anzufassen */
	float lfoPhaseOffset = 0.0f;
	float lastLfoValue = 0.5f;
	float lastVeloVoltage = 0.0f;
	bool lastClockHigh = false;
	double lastKeyTime = 0.0;
	int lastChordIndex = -1;

	// === Poly CV/Gate Note-Input (1V/Oct + Gate, Prioritaet vor MIDI) ===
	bool lastCvGateHigh[MAX_CV_CHANNELS] = {};
	int lastCvNote[MAX_CV_CHANNELS];
	bool lastCvInputActive = false;

	// === Externer LFO-/Seq-Reset-Trigger ===
	bool lastLfoResetHigh = false;
	bool lastResetTriggerHigh = false;
	bool lastResetInputHigh = false;

	bool lastLatchOn = false;

	float gateTimer = 0.0f;
	float lastStepDuration = 0.1f;
	float timeSinceLastStep = 0.0f;
	bool gateOutActive = false;
	/** Absoluter Transport in Beats (interner Clock) — driftfreies Raster inkl. Swing */
	double transportBeats = 0.0;
	/** Naechster Step-Zeitpunkt in Beats (Cache, vermeidet idealStepBeats jedes Sample) */
	double nextFireBeats = 0.0;
	bool nextFireValid = false;
	int cachedClockRate = -1;
	float cachedSwing01 = -1.f;

	// CYCLE: Rechtsklick-Optionen
	bool cycleSnapToGrid = false;       // Knob auf ganze Beats 1..16
	bool cycleQuantizeToClock = true;   // Default: Periodenlänge auf ganzzahlige Steps rasten
	/** REPEAT off: bei LFO-Phase 0 / nach Reset lastChordIndex loeschen (Default an → 1 feuert) */
	bool repeatRetriggerAtPhase0 = true;

	/** LATCH-Modus: Reset = Hold, Clear bei neuem Note-On nach Zero-Keys; Accumulate = Hold, nur addieren;
	 *  Gated = addieren solange mind. eine Taste gehalten, Pool leer (Arp stoppt) sobald alle Tasten los */
	enum LatchMode {
		LATCH_MODE_RESET = 0,
		LATCH_MODE_ACCUMULATE = 1,
		LATCH_MODE_GATED = 2
	};
	int latchMode = LATCH_MODE_RESET;
	/** MIDI CC64 (Sustain) steuert LATCH-Param (Default aus) */
	bool latchMidiCc64 = false;

	// Wavetables (CSV oder Builtin-Fallback). Alle Waves eines Sets haben gleiche Laenge.
	std::vector<std::string> waveNames;
	std::vector<float> waveData; // flat: [wave * waveLength + sample]
	int waveCount = 0;
	int waveLength = 0;

	rack::midi::InputQueue midiInputQueue;

	ArpModule();
	void process(const ProcessArgs& args) override;
	json_t* dataToJson() override;
	void dataFromJson(json_t* root) override;

	float getBeatsPerStep(int clockRateParam) const;
	float getStepDuration(float bpm, int clockRateParam) const;
	float getCycleBeats();
	/** Effektive Cycle-Länge in Beats (bei Quantize = gerastetes Vielfaches von beatsPerStep) */
	float getEffectiveCycleBeats();
	bool isSwingableRate(int clockRateParam);
	double idealStepBeats(uint32_t stepIndex, float beatsPerStep, float swing01, int clockRateParam);
	/** Erster Step, dessen Zeitpunkt >= nowBeats liegt (Ursprung unveraendert, fuer Rate-/Swing-Wechsel) */
	uint32_t snapStepToGrid(double nowBeats, float beatsPerStep, float swing01, int clockRateParam);
	float phaseFromStep(uint32_t stepIndex, int clockRateParam);
	void syncLfoPhaseFromStep(int clockRateParam);
	void addNote(uint8_t note, uint8_t velocity);
	void removeNote(uint8_t note, bool latchMode);
	void clearNonTrueKeys();
	void clearAllNotes();
	bool anyTrueKey() const;
	bool hasPoolNotes() const;
	/** Latch Gated: Pool leeren, sobald keine Taste mehr gehalten wird */
	void applyGatedLatchRelease();
	/** Vor Note-On: bei Latch+Reset-Modus und keinen TRUEKEYs Pool leeren */
	void prepareLatchNoteOn();
	void setLatchFromCc64(uint8_t value);
	uint8_t getVelocity(uint8_t note, bool meanMode);
	int getChord(uint8_t* chordOut, int loNote, int hiNote, int upOcts, int downOcts);
	int getWaveCount() const { return waveCount; }
	int getWaveLength() const { return waveLength; }
	float getWaveValueRaw(int wave, float t) const;
	float getLfoValue(int wave, float phase, float startPhase, float scale, uint8_t scaleMod) const;
	/** Transport + LFO: Step-Zaehler, Swing-Raster und Phase auf 0 (RESET-Buchse) */
	void resetTransport();
	/** Nur LFO-Phase (Offset); Clock/Swing laufen weiter (LFO RST, KEY RST) */
	void resetLfoPhaseOnly();
	void forceGateRetrigger();

	void loadWaveforms();
	void loadBuiltinWaveforms();
	bool loadWaveformsFromCsv(const std::string& path);
	void applyMidiCcToWave(uint8_t ccNumber, uint8_t ccValue);

	static float cycleNormalizedToBeats(float t);
	static float cycleBeatsToNormalized(float beats);
};

/** MIDI-CC Remote: CC#102..117 setzen Sample 0..15 der aktuellen Wave (0..127 → 0..1). Default an. */
extern bool receiveMidiCC;
