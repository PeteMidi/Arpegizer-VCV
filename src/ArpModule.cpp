// Copyright (c) 2026 Peter Meinicke (Pete Midi)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ArpModule.h"
#include "plugin.hpp"
#include <cmath>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <sstream>

using namespace rack;

/** MIDI-CC Remote fuer Wavetable-Samples (CC#102..117). Im Quellcode auf false setzen zum Abschalten. */
bool receiveMidiCC = true;

namespace {
const char* NOTE_NAMES[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

// Clock rates: fractional beats per step (1 beat = quarter note)
struct ClockRateDef {
	const char* label;
	float beatsPerStep;
};

const ClockRateDef CLOCK_RATES[] = {
	{"1/1",   4.f},
	{"1/2",   2.f},
	{"1/2D",  3.f},
	{"1/4",   1.f},
	{"1/4D",  1.5f},
	{"1/4T",  2.f / 3.f},
	{"1/8",   0.5f},
	{"1/8D",  0.75f},
	{"1/8T",  1.f / 3.f},
	{"1/16",  0.25f},
	{"1/16D", 0.375f},
	{"1/16T", 1.f / 6.f},
	{"1/32",  0.125f},
};
constexpr int NUM_CLOCK_RATES = (int) (sizeof(CLOCK_RATES) / sizeof(CLOCK_RATES[0]));
constexpr int DEFAULT_CLOCK_RATE = 9; // 1/16

std::string midiNoteToString(int note) {
	note = std::clamp(note, 0, 127);
	int octave = note / 12 - 1;
	return string::f("%s%d", NOTE_NAMES[note % 12], octave);
}

struct NoteParamQuantity : ParamQuantity {
	float getDisplayValue() override {
		return std::round(getValue());
	}

	void setDisplayValue(float displayValue) override {
		setImmediateValue(std::clamp(displayValue, 0.f, 127.f));
	}

	std::string getDisplayValueString() override {
		return midiNoteToString((int) std::round(getValue()));
	}
};

struct LabeledIntParamQuantity : ParamQuantity {
	std::vector<std::string> labels;

	float getDisplayValue() override {
		return std::round(getValue());
	}

	void setDisplayValue(float displayValue) override {
		setImmediateValue(std::clamp(displayValue, minValue, maxValue));
	}

	std::string getDisplayValueString() override {
		int i = (int) std::round(getValue());
		int idx = i - (int) std::round(minValue);
		if (idx >= 0 && idx < (int) labels.size())
			return labels[idx];
		return string::f("%d", i);
	}
};

// CYCLE: param stores normalized 0..1, mid (0.5) = 4 beats.
// Lower half 1..4 (fine), upper half 4..128 (log, denser near 4).
struct CycleParamQuantity : ParamQuantity {
	float getDisplayValue() override {
		ArpModule* m = dynamic_cast<ArpModule*>(module);
		float raw = ArpModule::cycleNormalizedToBeats(getValue());
		// Quantize-to-clock: angezeigten = effektiven (gerasteten) Wert zeigen
		if (m && m->cycleQuantizeToClock)
			return m->getEffectiveCycleBeats();
		return raw;
	}

	void setDisplayValue(float displayValue) override {
		ArpModule* m = dynamic_cast<ArpModule*>(module);
		if (m && m->cycleSnapToGrid) {
			displayValue = std::round(displayValue);
			displayValue = std::clamp(displayValue, 1.f, 16.f);
		}
		else {
			displayValue = std::clamp(displayValue, 1.f, 128.f);
		}
		setImmediateValue(ArpModule::cycleBeatsToNormalized(displayValue));
	}

	void setValue(float value) override {
		value = std::clamp(value, minValue, maxValue);
		ArpModule* m = dynamic_cast<ArpModule*>(module);
		if (m && m->cycleSnapToGrid) {
			float beats = ArpModule::cycleNormalizedToBeats(value);
			beats = std::clamp(std::round(beats), 1.f, 16.f);
			value = ArpModule::cycleBeatsToNormalized(beats);
		}
		ParamQuantity::setValue(value);
	}

	std::string getDisplayValueString() override {
		float beats = getDisplayValue();
		if (std::fabs(beats - std::round(beats)) < 0.001f)
			return string::f("%d", (int) std::round(beats));
		// Ein Dezimal genuegt fuer typische Raster (z.B. 2.5 bei 1/16)
		if (std::fabs(beats * 10.f - std::round(beats * 10.f)) < 0.001f)
			return string::f("%.1f", beats);
		return string::f("%.2f", beats);
	}

	std::string getUnit() override {
		return " beats";
	}
};
} // namespace

const uint8_t BIT_ORIGINAL = 0x01;
const uint8_t BIT_TRUEKEY  = 0x02;
const uint8_t BIT_OCT_DOWN1 = 0x04;
const uint8_t BIT_OCT_DOWN2 = 0x08;
const uint8_t BIT_OCT_DOWN3 = 0x10;
const uint8_t BIT_OCT_UP1   = 0x20;
const uint8_t BIT_OCT_UP2   = 0x40;
const uint8_t BIT_OCT_UP3   = 0x80;

float ArpModule::cycleNormalizedToBeats(float t) {
	t = std::clamp(t, 0.f, 1.f);
	if (t <= 0.5f) {
		// 0 -> 1, 0.5 -> 4
		return 1.f + (t / 0.5f) * 3.f;
	}
	// 0.5 -> 4, 1.0 -> 128 via 4 * 32^u
	float u = (t - 0.5f) / 0.5f;
	return 4.f * std::pow(32.f, u);
}

float ArpModule::cycleBeatsToNormalized(float beats) {
	beats = std::clamp(beats, 1.f, 128.f);
	if (beats <= 4.f) {
		return ((beats - 1.f) / 3.f) * 0.5f;
	}
	return 0.5f + 0.5f * std::log(beats / 4.f) / std::log(32.f);
}

ArpModule::ArpModule() : Module() {
	config(NUM_PARAMS, NUM_INPUTS, NUM_OUTPUTS, NUM_LIGHTS);

	for (int c = 0; c < MAX_CV_CHANNELS; ++c)
		lastCvNote[c] = -1;

	loadWaveforms();

	// MIDI standardmaessig auf alle Kanaele (-1 = All channels; 0..15 = Kanal 1..16)
	midiInputQueue.setChannel(-1);

	configParam(BPM_PARAM, 30.0f, 300.0f, 120.0f, "BPM");

	std::vector<std::string> clockLabels;
	clockLabels.reserve(NUM_CLOCK_RATES);
	for (int i = 0; i < NUM_CLOCK_RATES; ++i)
		clockLabels.push_back(CLOCK_RATES[i].label);
	auto clockQ = configParam<LabeledIntParamQuantity>(CLOCK_RATE_PARAM, 0.0f, (float) (NUM_CLOCK_RATES - 1), (float) DEFAULT_CLOCK_RATE, "Clock Rate");
	clockQ->snapEnabled = true;
	clockQ->smoothEnabled = false;
	clockQ->labels = std::move(clockLabels);

	configParam(LATCH_PARAM, 0.0f, 1.0f, 0.0f, "Latch");
	configParam(KEY_RESET_PARAM, 0.0f, 1.0f, 0.0f, "Key Reset");
	configParam(REPEAT_PARAM, 0.0f, 1.0f, 1.0f, "Repeat");
	configParam(SWING_PARAM, 0.0f, 100.0f, 0.0f, "Swing", "%");

	auto loNoteQ = configParam<NoteParamQuantity>(loNote_PARAM, 0.0f, 127.0f, 0.0f, "Range Low");
	loNoteQ->snapEnabled = true;
	auto hiNoteQ = configParam<NoteParamQuantity>(hiNote_PARAM, 0.0f, 127.0f, 127.0f, "Range High");
	hiNoteQ->snapEnabled = true;
	auto downOctsQ = configParam<LabeledIntParamQuantity>(downOcts_PARAM, 0.0f, 3.0f, 0.0f, "Octaves Down");
	downOctsQ->snapEnabled = true;
	downOctsQ->smoothEnabled = false;
	downOctsQ->labels = {"0", "1", "2", "3"};
	auto upOctsQ = configParam<LabeledIntParamQuantity>(upOcts_PARAM, 0.0f, 3.0f, 0.0f, "Octaves Up");
	upOctsQ->snapEnabled = true;
	upOctsQ->smoothEnabled = false;
	upOctsQ->labels = {"0", "1", "2", "3"};

	// Normalized 0..1, default 0.5 (= 4 beats)
	configParam<CycleParamQuantity>(LFO_CYCLE_LENGTH_PARAM, 0.0f, 1.0f, 0.5f, "LFO Cycle");
	{
		const float waveMax = (float) std::max(waveCount - 1, 0);
		auto lfoWaveQ = configParam<LabeledIntParamQuantity>(LFO_WAVEFORM_PARAM, 0.0f, waveMax, 0.0f, "LFO Waveform");
		lfoWaveQ->snapEnabled = true;
		lfoWaveQ->smoothEnabled = false;
		lfoWaveQ->labels = waveNames;
	}
	configParam(LFO_START_PHASE_PARAM, 0.0f, 1.0f, 0.0f, "LFO Start Phase");
	configParam(LFO_SCALE_PARAM, 0.0f, 2.0f, 1.0f, "LFO Scale");
	configParam(RAND_PARAM, 0.0f, 1.0f, 0.0f, "Random Phase");
	configButton(LFO_RESET_TRIGGER_PARAM, "LFO Reset");

	configParam(GATE_PARAM, 0.0f, 1.0f, 0.5f, "Gate Length");
	configParam(G_MOD_PARAM, -1.0f, 1.0f, 0.0f, "Gate LFO Mod");
	configParam(VELO_PARAM, 0.0f, 10.0f, 5.0f, "Velocity");
	configParam(V_MOD_PARAM, -5.0f, 5.0f, 0.0f, "Velocity LFO Mod");
	configSwitch(SCALE_MOD_PARAM, 0.0f, 2.0f, 1.0f, "Scale Mode", {"Floor", "Center", "Ceil"});

	configInput(PITCH_INPUT, "Pitch In");
	configInput(GATE_INPUT, "Gate In");
	configInput(CLOCK_INPUT, "Clock");
	configInput(RESET_INPUT, "Reset");
	configInput(LFO_RESET_INPUT, "LFO Reset");
	configInput(CTL_INPUT, "Control In");

	configOutput(NOTE_OUTPUT, "Note Out");
	configOutput(GATE_OUTPUT, "Gate Out");
	configOutput(VELO_OUTPUT, "Velocity Out");

	configLight(LATCH_LIGHT, "Latch LED");
	configLight(KEY_RESET_LIGHT, "Key Reset LED");
	configLight(REPEAT_LIGHT, "Repeat LED");
}

float ArpModule::getBeatsPerStep(int clockRateParam) const {
	clockRateParam = std::clamp(clockRateParam, 0, NUM_CLOCK_RATES - 1);
	return CLOCK_RATES[clockRateParam].beatsPerStep;
}

float ArpModule::getStepDuration(float bpm, int clockRateParam) const {
	float secondsPerBeat = 60.0f / bpm;
	return secondsPerBeat * getBeatsPerStep(clockRateParam);
}

bool ArpModule::isSwingableRate(int clockRateParam) {
	// Nur gerades 1/8, 1/16, 1/32
	return clockRateParam == 6 || clockRateParam == 9 || clockRateParam == 12;
}

double ArpModule::idealStepBeats(uint32_t stepIndex, float beatsPerStep, float swing01, int clockRateParam) {
	// Gerade Steps (0,2,4,...) bleiben auf dem Idealraster n * beatsPerStep.
	// Ungerade Steps werden um bis zu beatsPerStep/3 verzoegert (100% = Triolen-Offbeat).
	const double D = (double) beatsPerStep;
	double t = (double) stepIndex * D;
	if (isSwingableRate(clockRateParam) && swing01 > 0.0001f && (stepIndex % 2u) == 1u) {
		t += (double) std::clamp(swing01, 0.f, 1.f) * D / 3.0;
	}
	return t;
}

uint32_t ArpModule::snapStepToGrid(double nowBeats, float beatsPerStep, float swing01, int clockRateParam) {
	const double D = (double) beatsPerStep;
	if (D <= 0.0 || nowBeats <= 0.0)
		return 0;
	// Erste Rasterlinie >= jetzt auf dem unverschobenen Ursprung (Swing verzoegert nur ungerade Steps).
	double k = std::ceil(nowBeats / D - 1e-9);
	k = std::clamp(k, 0.0, 4294967000.0);
	uint32_t step = (uint32_t) k;
	for (int n = 0; n < 4 && step < 4294967000u; ++n) {
		if (idealStepBeats(step, beatsPerStep, swing01, clockRateParam) >= nowBeats - 1e-9)
			break;
		step++;
	}
	return step;
}

float ArpModule::phaseFromStep(uint32_t stepIndex, int clockRateParam) {
	const double cycleBeats = (double) getCycleBeats();
	const double beatsPerStep = (double) getBeatsPerStep(clockRateParam);
	if (cycleBeats <= 0.0 || beatsPerStep <= 0.0)
		return 0.f;

	if (cycleQuantizeToClock) {
		const uint32_t stepsPerCycle = (uint32_t) std::max(1.0, std::round(cycleBeats / beatsPerStep));
		return (float) ((double) (stepIndex % stepsPerCycle) / (double) stepsPerCycle);
	}

	double phase = std::fmod((double) stepIndex * beatsPerStep, cycleBeats) / cycleBeats;
	if (phase < 0.0)
		phase += 1.0;
	return (float) phase;
}

void ArpModule::syncLfoPhaseFromStep(int clockRateParam) {
	lfoPhase = phaseFromStep(sequencerStep, clockRateParam);
}

void ArpModule::forceGateRetrigger() {
	gateTimer = 0.f;
	if (gateOutActive) {
		outputs[GATE_OUTPUT].setVoltage(0.f, 0);
		outputs[VELO_OUTPUT].setVoltage(0.f, 0);
		gateOutActive = false;
	}
}

void ArpModule::resetLfoPhaseOnly() {
	// Clock-/Swing-Raster bleibt; Offset so, dass aktuelle Step-Phase → effektive Phase 0
	const int clockRate = (int) std::round(params[CLOCK_RATE_PARAM].getValue());
	const float stepPhase = phaseFromStep(sequencerStep, clockRate);
	float off = -stepPhase;
	off -= std::floor(off);
	if (off < 0.f)
		off += 1.f;
	lfoPhaseOffset = off;
	lfoRandOffset = 0.f;
	lfoPhase = stepPhase; // Display/Marker konsistent bis zum naechsten Step
	if (repeatRetriggerAtPhase0)
		lastChordIndex = -1;
	forceGateRetrigger();
}

void ArpModule::resetTransport() {
	lfoPhase = 0.f;
	lfoRandOffset = 0.f;
	lfoPhaseOffset = 0.f;
	sequencerStep = 0;
	sequencerTimeAccum = 0.f;
	transportBeats = 0.0;
	nextFireBeats = 0.0;
	nextFireValid = false;
	cachedClockRate = -1;
	cachedSwing01 = -1.f;
	timeSinceLastStep = 0.f;
	if (repeatRetriggerAtPhase0)
		lastChordIndex = -1;
	lastClockHigh = false;
	if (lastStepDuration < 1e-4f) {
		const float bpm = std::max(params[BPM_PARAM].getValue(), 1.f);
		const int clockRate = (int) std::round(params[CLOCK_RATE_PARAM].getValue());
		lastStepDuration = getStepDuration(bpm, clockRate);
	}
	forceGateRetrigger();
}

float ArpModule::getCycleBeats() {
	return std::max(cycleNormalizedToBeats(params[LFO_CYCLE_LENGTH_PARAM].getValue()), 1.f);
}

float ArpModule::getEffectiveCycleBeats() {
	const float cycleBeats = getCycleBeats();
	if (!cycleQuantizeToClock)
		return cycleBeats;
	const int clockRate = (int) std::round(params[CLOCK_RATE_PARAM].getValue());
	const float beatsPerStep = getBeatsPerStep(clockRate);
	if (beatsPerStep <= 0.f)
		return cycleBeats;
	const float steps = std::max(1.f, std::round(cycleBeats / beatsPerStep));
	return steps * beatsPerStep;
}

void ArpModule::clearAllNotes() {
	std::memset(noteArray, 0, sizeof(noteArray));
	lastChordIndex = -1;
}

bool ArpModule::anyTrueKey() const {
	for (int n = 0; n < 128; ++n) {
		if (noteArray[n] & BIT_TRUEKEY)
			return true;
	}
	return false;
}

void ArpModule::addNote(uint8_t note, uint8_t velocity) {
	noteArray[note] |= BIT_ORIGINAL | BIT_TRUEKEY;

	for (int oct = -3; oct <= 3; ++oct) {
		if (oct == 0) continue;
		int expandedNote = note + oct * 12;
		if (expandedNote < 0 || expandedNote > 127) continue;

		uint8_t octBit = (oct < 0) ? (uint8_t)(0x04 << (-oct - 1)) : (uint8_t)(0x20 << (oct - 1));
		noteArray[expandedNote] |= octBit;
	}

	velocitySum[note] += velocity;
	velocityCount[note]++;
	if (velocity > maxVelocity[note]) maxVelocity[note] = velocity;

	for (int oct = -3; oct <= 3; ++oct) {
		if (oct == 0) continue;
		int expandedNote = note + oct * 12;
		if (expandedNote < 0 || expandedNote > 127) continue;

		velocitySum[expandedNote] += velocity;
		velocityCount[expandedNote]++;
		if (velocity > maxVelocity[expandedNote]) maxVelocity[expandedNote] = velocity;
	}
}

void ArpModule::removeNote(uint8_t note, bool latchMode) {
	if (latchMode) {
		noteArray[note] &= ~BIT_TRUEKEY;
	} else {
		noteArray[note] &= ~(BIT_ORIGINAL | BIT_TRUEKEY);

		for (int oct = -3; oct <= 3; ++oct) {
			if (oct == 0) continue;
			int expandedNote = note + oct * 12;
			if (expandedNote < 0 || expandedNote > 127) continue;

			uint8_t octBit = (oct < 0) ? (uint8_t)(0x04 << (-oct - 1)) : (uint8_t)(0x20 << (oct - 1));
			noteArray[expandedNote] &= ~octBit;
		}
	}
}

void ArpModule::clearNonTrueKeys() {
	for (int n = 0; n < 128; ++n) {
		if (!(noteArray[n] & BIT_TRUEKEY)) {
			noteArray[n] &= ~BIT_ORIGINAL;

			for (int oct = -3; oct <= 3; ++oct) {
				if (oct == 0) continue;
				int expandedNote = n + oct * 12;
				if (expandedNote < 0 || expandedNote > 127) continue;

				uint8_t octBit = (oct < 0) ? (uint8_t)(0x04 << (-oct - 1)) : (uint8_t)(0x20 << (oct - 1));
				noteArray[expandedNote] &= ~octBit;
			}
		}
	}
}

bool ArpModule::hasPoolNotes() const {
	for (int n = 0; n < 128; ++n) {
		if (noteArray[n] != 0)
			return true;
	}
	return false;
}

void ArpModule::applyGatedLatchRelease() {
	// Gated: Pool waechst solange mindestens eine Taste gehalten wird,
	// sobald alle Tasten los sind, wird der Pool geleert (Arpeggio stoppt).
	if (!anyTrueKey() && hasPoolNotes())
		clearNonTrueKeys();
}

void ArpModule::prepareLatchNoteOn() {
	const bool latchOn = params[LATCH_PARAM].getValue() > 0.5f;
	if (latchOn && latchMode == LATCH_MODE_RESET && !anyTrueKey())
		clearNonTrueKeys();
}

void ArpModule::setLatchFromCc64(uint8_t value) {
	// MIDI Sustain: >= 64 = on (Standard)
	const bool on = value >= 64;
	const bool wasOn = params[LATCH_PARAM].getValue() > 0.5f;
	params[LATCH_PARAM].setValue(on ? 1.f : 0.f);
	if (wasOn && !on)
		clearNonTrueKeys();
	lastLatchOn = on;
}

uint8_t ArpModule::getVelocity(uint8_t note, bool meanMode) {
	if (velocityCount[note] == 0) return 0;
	if (meanMode) {
		return (uint8_t)((velocitySum[note] + velocityCount[note] / 2) / velocityCount[note]);
	}
	return maxVelocity[note];
}

int ArpModule::getChord(uint8_t* chordOut, int loNote, int hiNote, int upOcts, int downOcts) {
	int count = 0;
	for (int n = loNote; n <= hiNote; ++n) {
		uint8_t flags = noteArray[n];
		if (flags == 0) continue;

		bool audible = (flags & BIT_ORIGINAL) != 0;
		if (!audible && (flags & BIT_OCT_UP1) && upOcts >= 1) audible = true;
		if (!audible && (flags & BIT_OCT_UP2) && upOcts >= 2) audible = true;
		if (!audible && (flags & BIT_OCT_UP3) && upOcts >= 3) audible = true;
		if (!audible && (flags & BIT_OCT_DOWN1) && downOcts >= 1) audible = true;
		if (!audible && (flags & BIT_OCT_DOWN2) && downOcts >= 2) audible = true;
		if (!audible && (flags & BIT_OCT_DOWN3) && downOcts >= 3) audible = true;

		if (audible) {
			chordOut[count++] = n;
		}
	}
	return count;
}

float ArpModule::getWaveValueRaw(int wave, float t) const {
	if (waveCount <= 0 || waveLength <= 0 || waveData.empty())
		return 0.f;

	wave = std::clamp(wave, 0, waveCount - 1);
	t = std::clamp(t, 0.f, 1.f);

	const float* samples = waveData.data() + wave * waveLength;
	if (waveLength == 1)
		return samples[0];

	// Lineare Interpolation zwischen waveLength Punkten auf [0, 1]
	const float x = t * (float) (waveLength - 1);
	int i = (int) x;
	if (i >= waveLength - 1)
		return samples[waveLength - 1];
	const float frac = x - (float) i;
	return samples[i] + frac * (samples[i + 1] - samples[i]);
}

float ArpModule::getLfoValue(int wave, float phase, float startPhase, float scale, uint8_t scaleMod) const {
	float t = phase + startPhase;
	t = t - std::floor(t);
	if (t < 0.0f) t += 1.0f;

	float rawValue = getWaveValueRaw(wave, t);
	float scaled = rawValue;
	scale = std::clamp(scale, 0.f, 2.f);
	scaleMod = (uint8_t) std::min<int>(scaleMod, 2);

	switch (scaleMod) {
		case 0: // Floor
			scaled = rawValue * scale;
			break;
		case 1: // Center
			scaled = (rawValue - 0.5f) * scale + 0.5f;
			break;
		case 2: // Ceil
			scaled = 1.0f - (1.0f - rawValue) * scale;
			break;
		default:
			break;
	}

	return std::clamp(scaled, 0.0f, 1.0f);
}

void ArpModule::loadBuiltinWaveforms() {
	constexpr int N = 16;
	waveNames = {"RAMP UP", "RAMP DOWN", "TRIANGLE", "SINE", "RECT"};
	waveCount = (int) waveNames.size();
	waveLength = N;
	waveData.assign((size_t) waveCount * (size_t) N, 0.f);

	for (int w = 0; w < waveCount; ++w) {
		for (int i = 0; i < N; ++i) {
			const float t = (float) i / (float) (N - 1);
			float v = 0.f;
			switch (w) {
				case 0: v = t; break;
				case 1: v = 1.f - t; break;
				case 2: v = (t < 0.5f) ? (2.f * t) : (2.f * (1.f - t)); break;
				case 3: v = 0.5f + 0.5f * std::sin(2.f * (float) M_PI * t); break;
				case 4: default: v = (i < N / 2) ? 0.f : 1.f; break;
			}
			waveData[(size_t) w * (size_t) N + (size_t) i] = v;
		}
	}
}

bool ArpModule::loadWaveformsFromCsv(const std::string& path) {
	std::ifstream file(path);
	if (!file.is_open())
		return false;

	std::vector<std::string> names;
	std::vector<float> data;
	int length = -1;
	int rows = 0;
	std::string line;

	while (std::getline(file, line)) {
		// Trim trailing CR (Windows) / Whitespace
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
			line.pop_back();
		if (line.empty())
			continue;

		std::vector<std::string> fields;
		{
			std::stringstream ss(line);
			std::string field;
			while (std::getline(ss, field, ',')) {
				// Trim field
				size_t a = 0;
				while (a < field.size() && (field[a] == ' ' || field[a] == '\t'))
					++a;
				size_t b = field.size();
				while (b > a && (field[b - 1] == ' ' || field[b - 1] == '\t'))
					--b;
				fields.push_back(field.substr(a, b - a));
			}
		}

		if (fields.size() < 2)
			return false;

		const std::string& name = fields[0];
		if (name.empty())
			return false;

		const int rowLen = (int) fields.size() - 1;
		if (rowLen < 2 || rowLen > MAX_WAVE_LENGTH)
			return false;
		if (length < 0)
			length = rowLen;
		else if (rowLen != length)
			return false;

		if (rows >= MAX_WAVES)
			return false;

		names.push_back(name);
		for (int i = 1; i < (int) fields.size(); ++i) {
			try {
				size_t consumed = 0;
				float v = std::stof(fields[i], &consumed);
				if (consumed == 0 || !std::isfinite(v) || v < 0.f || v > 1.f)
					return false;
				// Trailing junk after number?
				while (consumed < fields[i].size() && (fields[i][consumed] == ' ' || fields[i][consumed] == '\t'))
					++consumed;
				if (consumed != fields[i].size())
					return false;
				data.push_back(v);
			}
			catch (...) {
				return false;
			}
		}
		++rows;
	}

	if (rows <= 0 || length < 2)
		return false;

	waveNames = std::move(names);
	waveData = std::move(data);
	waveCount = rows;
	waveLength = length;
	return true;
}

void ArpModule::loadWaveforms() {
	const std::string assetPath = asset::plugin(pluginInstance, "res/waveforms/waves.csv");
	if (!loadWaveformsFromCsv(assetPath))
		loadBuiltinWaveforms();
}

void ArpModule::applyMidiCcToWave(uint8_t ccNumber, uint8_t ccValue) {
	// CC#102..117 → Sample 0..15 der aktuellen Wave (vermeidet Kollisionen mit Keyboard-CCs)
	constexpr uint8_t CC_BASE = 102;
	constexpr uint8_t CC_COUNT = 16;
	if (ccNumber < CC_BASE || ccNumber >= CC_BASE + CC_COUNT)
		return;
	if (waveCount <= 0 || waveLength <= 0 || waveData.empty())
		return;

	const int sampleIndex = (int) ccNumber - (int) CC_BASE;
	if (sampleIndex >= waveLength)
		return;

	const int waveMax = std::max(waveCount - 1, 0);
	const int wave = std::clamp((int) std::round(params[LFO_WAVEFORM_PARAM].getValue()), 0, waveMax);
	waveData[(size_t) wave * (size_t) waveLength + (size_t) sampleIndex] = (float) ccValue / 127.f;
}

void ArpModule::process(const ProcessArgs& args) {
	float deltaTime = args.sampleTime;

	bool latchOn = params[LATCH_PARAM].getValue() > 0.5f;
	if (!latchOn && lastLatchOn) {
		clearNonTrueKeys();
	}
	lastLatchOn = latchOn;

	bool resetTrigger = params[LFO_RESET_TRIGGER_PARAM].getValue() > 0.5f;
	if (resetTrigger && !lastResetTriggerHigh) {
		resetLfoPhaseOnly();
	}
	lastResetTriggerHigh = resetTrigger;

	const bool lfoResetConnected = inputs[LFO_RESET_INPUT].isConnected();
	if (lfoResetConnected) {
		bool resetHigh = inputs[LFO_RESET_INPUT].getVoltage() >= 1.0f;
		if (resetHigh && !lastLfoResetHigh) {
			resetLfoPhaseOnly();
		}
		lastLfoResetHigh = resetHigh;
	} else {
		lastLfoResetHigh = false;
	}

	const bool resetConnected = inputs[RESET_INPUT].isConnected();
	if (resetConnected) {
		bool resetHigh = inputs[RESET_INPUT].getVoltage() >= 1.0f;
		if (resetHigh && !lastResetInputHigh) {
			resetTransport();
		}
		lastResetInputHigh = resetHigh;
	} else {
		lastResetInputHigh = false;
	}

	bool keyResetOn = params[KEY_RESET_PARAM].getValue() > 0.5f;

	// CV/Gate hat Prioritaet vor MIDI-Noten, sobald BEIDE Ports belegt sind.
	// MIDI-Noten werden dann verworfen (CC weiter). Nach dem Abziehen sauberer Reset.
	bool cvActive = inputs[GATE_INPUT].isConnected() && inputs[PITCH_INPUT].isConnected();

	if (cvActive && !lastCvInputActive) {
		// MIDI → CV: Chord leeren, Tracking neu
		clearAllNotes();
		for (int c = 0; c < MAX_CV_CHANNELS; ++c) {
			lastCvGateHigh[c] = false;
			lastCvNote[c] = -1;
		}
	}
	if (!cvActive && lastCvInputActive) {
		// CV → MIDI: immer voll stauben (auch bei Latch), sonst bleiben CV-Geisternoten
		clearAllNotes();
		for (int c = 0; c < MAX_CV_CHANNELS; ++c) {
			lastCvGateHigh[c] = false;
			lastCvNote[c] = -1;
		}
	}
	lastCvInputActive = cvActive;

	if (cvActive) {
		int channels = std::max(inputs[GATE_INPUT].getChannels(), inputs[PITCH_INPUT].getChannels());
		channels = std::clamp(channels, 1, MAX_CV_CHANNELS);

		for (int c = 0; c < channels; ++c) {
			bool gateHigh = inputs[GATE_INPUT].getPolyVoltage(c) >= 1.0f;
			int cvNote = std::clamp((int) std::round(inputs[PITCH_INPUT].getPolyVoltage(c) * 12.0f) + 60, 0, 127);

			if (gateHigh && !lastCvGateHigh[c]) {
				// KEY RST nur bei Phrasenstart: keine TRUEKEY mehr gehalten
				const bool phraseStart = !anyTrueKey();
				if (lastCvNote[c] >= 0) removeNote((uint8_t) lastCvNote[c], latchOn);
				prepareLatchNoteOn();
				addNote((uint8_t) cvNote, 100);
				lastCvNote[c] = cvNote;
				if (keyResetOn && phraseStart) {
					resetLfoPhaseOnly();
				}
				lastKeyTime = args.sampleTime;
			} else if (!gateHigh && lastCvGateHigh[c]) {
				if (lastCvNote[c] >= 0) removeNote((uint8_t) lastCvNote[c], latchOn);
				lastCvNote[c] = -1;
			} else if (gateHigh && cvNote != lastCvNote[c]) {
				if (lastCvNote[c] >= 0) removeNote((uint8_t) lastCvNote[c], latchOn);
				addNote((uint8_t) cvNote, 100);
				lastCvNote[c] = cvNote;
			}
			lastCvGateHigh[c] = gateHigh;
		}

		for (int c = channels; c < MAX_CV_CHANNELS; ++c) {
			if (lastCvNote[c] >= 0) {
				removeNote((uint8_t) lastCvNote[c], latchOn);
				lastCvNote[c] = -1;
			}
			lastCvGateHigh[c] = false;
		}
	}

	// MIDI nur pollen, wenn ein Input-Device gewaehlt ist (sonst teurer Idle-Pfad)
	if (midiInputQueue.getDeviceId() >= 0) {
		midi::Message msg;
		while (midiInputQueue.tryPop(&msg, args.frame)) {
			uint8_t status = msg.getStatus();

			if (status == 0xB) {
				const uint8_t cc = msg.getNote();
				const uint8_t ccVal = msg.getValue();
				if (latchMidiCc64 && cc == 64) {
					setLatchFromCc64(ccVal);
					latchOn = params[LATCH_PARAM].getValue() > 0.5f;
					continue;
				}
				if (receiveMidiCC) {
					applyMidiCcToWave(cc, ccVal);
					continue;
				}
				continue;
			}

			if (cvActive)
				continue;

			uint8_t note = msg.getNote();
			uint8_t value = msg.getValue();

			bool isNoteOn = (status == 0x9) && value > 0;
			bool isNoteOff = (status == 0x8) || (status == 0x9 && value == 0);

			if (isNoteOn) {
				// KEY RST nur bei Phrasenstart: erste Taste nach komplettem Release
				const bool phraseStart = !anyTrueKey();
				prepareLatchNoteOn();
				addNote(note, value);
				if (keyResetOn && phraseStart) {
					resetLfoPhaseOnly();
				}
				lastKeyTime = args.sampleTime;
			} else if (isNoteOff) {
				removeNote(note, latchOn);
			}
		}
	}

	// Latch "Gated": nach Note-Off/CV-Gate-Off alle Tasten los → Pool leeren
	if (latchOn && latchMode == LATCH_MODE_GATED)
		applyGatedLatchRelease();

	bool stepTriggered = false;
	int clockRate = (int) std::round(params[CLOCK_RATE_PARAM].getValue());
	float beatsPerStep = getBeatsPerStep(clockRate);
	float swing01 = params[SWING_PARAM].getValue() / 100.f;

	if (inputs[CLOCK_INPUT].isConnected()) {
		nextFireValid = false;
		// Externe Clock zaehlt nur sequencerStep. Die interne Transportzeit mitfuehren und den
		// Cache ungueltig machen, damit beim Abziehen des Kabels auf das Raster gesnappt wird.
		transportBeats = (double) sequencerStep * (double) beatsPerStep;
		cachedClockRate = -1;
		cachedSwing01 = -1.f;
		timeSinceLastStep += deltaTime;
		float clockVoltage = inputs[CLOCK_INPUT].getVoltage();
		if (clockVoltage >= 1.0f && !lastClockHigh) {
			// Nach RESET ist timeSinceLastStep ~0. Dann die zuletzt gemessene
			// Step-Dauer behalten (Ext-Clock-Tempo), nicht den BPM-Knob erzwingen.
			// Fester De-Glitch-Schwellwert (5 ms) statt BPM/CLOCK-abhaengigem expected*0.25.
			if (timeSinceLastStep > 0.005f) {
				lastStepDuration = timeSinceLastStep;
			} else if (lastStepDuration < 1e-4f) {
				const float bpm = std::max(params[BPM_PARAM].getValue(), 1.f);
				lastStepDuration = getStepDuration(bpm, clockRate);
			}
			// else: lastStepDuration unveraendert (z.B. nach Measure-Reset auf der 1)
			timeSinceLastStep = 0.0f;
			stepTriggered = true;
		}
		lastClockHigh = (clockVoltage >= 1.0f);
	} else {
		float bpm = params[BPM_PARAM].getValue();
		float secondsPerBeat = 60.0f / std::max(bpm, 1.f);
		transportBeats += (double) deltaTime / (double) secondsPerBeat;

		if (clockRate != cachedClockRate) {
			cachedClockRate = clockRate;
			cachedSwing01 = swing01;
			// Rate-Wechsel (oder Rueckkehr von externer Clock): naechsten Step auf die
			// erste Rasterlinie >= jetzt legen. Der Ursprung (Transportstart) bleibt unveraendert.
			// Ohne das waere der naechste Step "alte Step-Nummer * neue Laenge": Stille bei
			// langsamerer, Burst bei schnellerer Rate.
			sequencerStep = snapStepToGrid(transportBeats, beatsPerStep, swing01, clockRate);
			nextFireValid = false;
		} else if (swing01 != cachedSwing01) {
			// Swing-Wechsel bei gleicher Rate: nur nextFireBeats fuer den wartenden Step
			// neu berechnen, nicht snappen (sonst wuerden wartende ungerade Steps uebersprungen).
			cachedSwing01 = swing01;
			nextFireValid = false;
		}
		if (!nextFireValid) {
			nextFireBeats = idealStepBeats(sequencerStep, beatsPerStep, swing01, clockRate);
			nextFireValid = true;
		}

		if (transportBeats >= nextFireBeats) {
			// Gate-Dauer = Abstand bis zum naechsten Step (nicht zurueck zum vorherigen).
			// Nach Reset ist thisFire==prevFire==0 → alter Fallback lieferte nur 5% Step-Laenge.
			double followingFire = idealStepBeats(sequencerStep + 1, beatsPerStep, swing01, clockRate);
			double stepBeats = followingFire - nextFireBeats;
			if (stepBeats < (double) beatsPerStep * 0.05)
				stepBeats = (double) beatsPerStep;
			lastStepDuration = (float) (stepBeats * (double) secondsPerBeat);
			stepTriggered = true;
		}
	}

	if (stepTriggered) {
		syncLfoPhaseFromStep(clockRate);

		// REPEAT off + Retrigger at phase 0: Cycle-Start erzwingt neues Gate (auch ohne RESET)
		if (repeatRetriggerAtPhase0) {
			float effPhase = lfoPhase + lfoPhaseOffset;
			effPhase -= std::floor(effPhase);
			if (effPhase <= 1e-5f || effPhase >= 1.f - 1e-5f)
				lastChordIndex = -1;
		}

		float randAmt = params[RAND_PARAM].getValue();
		if (randAmt > 0.0001f) {
			lfoRandOffset = (random::uniform() * 2.f - 1.f) * 0.5f * randAmt;
		} else {
			lfoRandOffset = 0.f;
		}

		sequencerStep++;
		nextFireBeats = idealStepBeats(sequencerStep, beatsPerStep, swing01, clockRate);
		nextFireValid = true;

		int loNote = (int) std::round(params[loNote_PARAM].getValue());
		int hiNote = (int) std::round(params[hiNote_PARAM].getValue());
		int upOcts = (int) std::round(params[upOcts_PARAM].getValue());
		int downOcts = (int) std::round(params[downOcts_PARAM].getValue());
		int chordLength = getChord(chordBuffer, loNote, hiNote, upOcts, downOcts);

		if (chordLength > 0) {
			int waveMax = std::max(getWaveCount() - 1, 0);
			int wave = std::clamp((int) std::round(params[LFO_WAVEFORM_PARAM].getValue()), 0, waveMax);
			float startPhase = params[LFO_START_PHASE_PARAM].getValue();
			float scale = params[LFO_SCALE_PARAM].getValue();
			uint8_t scaleMod = (uint8_t) std::clamp((int) std::round(params[SCALE_MOD_PARAM].getValue()), 0, 2);

			float selectValue;
			if (inputs[CTL_INPUT].isConnected()) {
				selectValue = std::clamp(inputs[CTL_INPUT].getVoltage() / 10.f, 0.f, 1.f);
			} else {
				float effectivePhase = lfoPhase + lfoPhaseOffset + lfoRandOffset;
				selectValue = getLfoValue(wave, effectivePhase, startPhase, scale, scaleMod);
			}
			lastLfoValue = selectValue;

			int chordIndex = (int) (selectValue * (float) chordLength);
			if (chordIndex >= chordLength)
				chordIndex = chordLength - 1;

			uint8_t note = chordBuffer[chordIndex];
			outputs[NOTE_OUTPUT].setVoltage((note - 60) / 12.0f, 0);

			float gateLen = std::clamp(
				params[GATE_PARAM].getValue() + lastLfoValue * params[G_MOD_PARAM].getValue(),
				0.f, 1.f);
			lastVeloVoltage = std::clamp(
				params[VELO_PARAM].getValue() + lastLfoValue * params[V_MOD_PARAM].getValue(),
				0.f, 10.f);

			bool repeatOn = params[REPEAT_PARAM].getValue() > 0.5f;
			bool sameAsBefore = (chordIndex == lastChordIndex);
			if (repeatOn || !sameAsBefore) {
				gateTimer = lastStepDuration * gateLen;
			} else {
				gateTimer = 0.0f;
			}
			lastChordIndex = chordIndex;
		} else {
			gateTimer = 0.0f;
			lastChordIndex = -1;
		}
	}

	// Gate/Velo bei Zustandswechsel schreiben (bei Legato VELO am Step-Start trotzdem aktualisieren)
	if (gateTimer > 0.0f) {
		gateTimer -= deltaTime;
		if (!gateOutActive) {
			outputs[GATE_OUTPUT].setVoltage(10.0f, 0);
			outputs[VELO_OUTPUT].setVoltage(lastVeloVoltage, 0);
			gateOutActive = true;
		} else if (stepTriggered) {
			outputs[VELO_OUTPUT].setVoltage(lastVeloVoltage, 0);
		}
	} else if (gateOutActive) {
		outputs[GATE_OUTPUT].setVoltage(0.0f, 0);
		outputs[VELO_OUTPUT].setVoltage(0.0f, 0);
		gateOutActive = false;
	}

	lights[LATCH_LIGHT].setBrightness(latchOn ? 1.f : 0.f);
	lights[REPEAT_LIGHT].setBrightness(params[REPEAT_PARAM].getValue() > 0.5f ? 1.f : 0.f);
	lights[KEY_RESET_LIGHT].setBrightness(keyResetOn ? 1.f : 0.f);
}

json_t* ArpModule::dataToJson() {
	json_t* root = json_object();
	json_t* notes = json_array();
	for (int n = 0; n < 128; ++n) {
		if (noteArray[n] != 0) {
			json_t* note = json_object();
			json_object_set_new(note, "note", json_integer(n));
			json_object_set_new(note, "flags", json_integer(noteArray[n] & ~BIT_TRUEKEY));
			json_object_set_new(note, "velocitySum", json_integer(velocitySum[n]));
			json_object_set_new(note, "velocityCount", json_integer(velocityCount[n]));
			json_object_set_new(note, "maxVelocity", json_integer(maxVelocity[n]));
			json_array_append_new(notes, note);
		}
	}
	json_object_set_new(root, "notes", notes);
	json_object_set_new(root, "loNote", json_integer((int) params[loNote_PARAM].getValue()));
	json_object_set_new(root, "hiNote", json_integer((int) params[hiNote_PARAM].getValue()));
	json_object_set_new(root, "upOcts", json_integer((int) params[upOcts_PARAM].getValue()));
	json_object_set_new(root, "downOcts", json_integer((int) params[downOcts_PARAM].getValue()));
	json_object_set_new(root, "cycleSnapToGrid", json_boolean(cycleSnapToGrid));
	json_object_set_new(root, "cycleQuantizeToClock", json_boolean(cycleQuantizeToClock));
	json_object_set_new(root, "repeatRetriggerAtPhase0", json_boolean(repeatRetriggerAtPhase0));
	json_object_set_new(root, "latchMode", json_integer(latchMode));
	json_object_set_new(root, "latchMidiCc64", json_boolean(latchMidiCc64));
	json_object_set_new(root, "midi", midiInputQueue.toJson());
	return root;
}

void ArpModule::dataFromJson(json_t* root) {
	json_t* notes = json_object_get(root, "notes");
	if (notes) {
		for (size_t i = 0; i < json_array_size(notes); ++i) {
			json_t* note = json_array_get(notes, i);
			int n = json_integer_value(json_object_get(note, "note"));
			velocitySum[n] = json_integer_value(json_object_get(note, "velocitySum"));
			velocityCount[n] = json_integer_value(json_object_get(note, "velocityCount"));
			maxVelocity[n] = json_integer_value(json_object_get(note, "maxVelocity"));
			json_t* flagsJ = json_object_get(note, "flags");
			noteArray[n] = flagsJ ? (uint8_t) json_integer_value(flagsJ) : BIT_ORIGINAL;
		}
	}
	json_t* loNoteJ = json_object_get(root, "loNote");
	if (loNoteJ) params[loNote_PARAM].setValue((float) json_integer_value(loNoteJ));
	json_t* hiNoteJ = json_object_get(root, "hiNote");
	if (hiNoteJ) params[hiNote_PARAM].setValue((float) json_integer_value(hiNoteJ));
	json_t* upOctsJ = json_object_get(root, "upOcts");
	if (upOctsJ) params[upOcts_PARAM].setValue((float) json_integer_value(upOctsJ));
	json_t* downOctsJ = json_object_get(root, "downOcts");
	if (downOctsJ) params[downOcts_PARAM].setValue((float) json_integer_value(downOctsJ));
	json_t* snapJ = json_object_get(root, "cycleSnapToGrid");
	if (snapJ) cycleSnapToGrid = json_is_true(snapJ);
	json_t* quantJ = json_object_get(root, "cycleQuantizeToClock");
	if (quantJ) cycleQuantizeToClock = json_is_true(quantJ);
	json_t* retrigJ = json_object_get(root, "repeatRetriggerAtPhase0");
	if (retrigJ) repeatRetriggerAtPhase0 = json_is_true(retrigJ);
	json_t* latchModeJ = json_object_get(root, "latchMode");
	if (latchModeJ) {
		int m = (int) json_integer_value(latchModeJ);
		if (m == LATCH_MODE_ACCUMULATE) latchMode = LATCH_MODE_ACCUMULATE;
		else if (m == LATCH_MODE_GATED) latchMode = LATCH_MODE_GATED;
		else latchMode = LATCH_MODE_RESET;
	}
	json_t* latchCcJ = json_object_get(root, "latchMidiCc64");
	if (latchCcJ) latchMidiCc64 = json_is_true(latchCcJ);
	json_t* midiJ = json_object_get(root, "midi");
	if (midiJ)
		midiInputQueue.fromJson(midiJ);
}
