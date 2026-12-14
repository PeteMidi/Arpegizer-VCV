// Copyright (c) 2026 Peter Meinicke (Pete Midi)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ArpWidget.h"
#include <app/MidiDisplay.hpp>
#include <cmath>
#include <algorithm>

// === Panel background (no .svg file: drawn procedurally with NanoVG) ===
struct ArpPanel : widget::Widget {
    ArpPanel(Vec size) {
        box.size = size;

        PanelBorder* pb = new PanelBorder;
        pb->box.size = size;
        addChild(pb);
    }

    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
        nvgFillColor(args.vg, nvgRGB(0x2c, 0x2c, 0x30));
        nvgFill(args.vg);
        Widget::draw(args);
    }
};

// === Simple centered text label (no .svg file, uses Rack's system font) ===
struct ArpLabel : widget::TransparentWidget {
    std::string text;
    float fontSize;
    NVGcolor color;

    ArpLabel(Vec pos, std::string text, float fontSize = 8.f, NVGcolor color = nvgRGB(0xd6, 0xd6, 0xd6))
        : text(text), fontSize(fontSize), color(color) {
        box.pos = pos;
        box.size = Vec(0.f, 0.f);
    }

    void draw(const DrawArgs& args) override {
        std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if (!font || font->handle < 0)
            return;
        nvgFontFaceId(args.vg, font->handle);
        nvgFontSize(args.vg, fontSize);
        nvgTextAlign(args.vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(args.vg, color);
        nvgText(args.vg, 0.f, 0.f, text.c_str(), NULL);
    }
};

// === Compact MIDI menu button (logoNew.png opens appendMidiMenu popup) ===
struct ArpMidiLogoButton : widget::OpaqueWidget {
    static constexpr const char* LOGO_ASSET = "res/logoNew.png";

    midi::Port* port = nullptr;
    bool pressed = false;
    int imageHandle = -1;

    void onContextDestroy(const ContextDestroyEvent& e) override {
        imageHandle = -1;
        OpaqueWidget::onContextDestroy(e);
    }

    void drawFallback(NVGcontext* vg, float w, float h) {
        nvgBeginPath(vg);
        nvgRect(vg, 0.f, 0.f, w, h);
        nvgFillColor(vg, nvgRGB(0x44, 0x44, 0x48));
        nvgFill(vg);
        std::shared_ptr<window::Font> font = APP->window->loadFont(asset::system("res/fonts/ShareTechMono-Regular.ttf"));
        if (!font || font->handle < 0)
            return;
        nvgFontFaceId(vg, font->handle);
        nvgFontSize(vg, 8.f);
        nvgTextAlign(vg, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
        nvgFillColor(vg, nvgRGB(0xd6, 0xd6, 0xd6));
        nvgText(vg, w * 0.5f, h * 0.5f, "MIDI", NULL);
    }

    void draw(const DrawArgs& args) override {
        const float w = box.size.x;
        const float h = box.size.y;
        const float inset = 1.5f;
        const float ix = inset;
        const float iy = inset;
        const float iw = w - 2.f * inset;
        const float ih = h - 2.f * inset;

        if (imageHandle <= 0) {
            const std::string path = asset::plugin(pluginInstance, LOGO_ASSET);
            imageHandle = nvgCreateImage(args.vg, path.c_str(), NVG_IMAGE_GENERATE_MIPMAPS);
        }

        if (imageHandle <= 0 || iw <= 0.f || ih <= 0.f) {
            drawFallback(args.vg, w, h);
            return;
        }

        int imgW = 0, imgH = 0;
        nvgImageSize(args.vg, imageHandle, &imgW, &imgH);
        if (imgW <= 0 || imgH <= 0) {
            drawFallback(args.vg, w, h);
            return;
        }

        const float alpha = pressed ? 0.55f : 1.f;
        nvgBeginPath(args.vg);
        nvgRoundedRect(args.vg, ix, iy, iw, ih, 2.f);
        NVGpaint paint = nvgImagePattern(args.vg, ix, iy, iw, ih, 0.f, imageHandle, alpha);
        nvgFillPaint(args.vg, paint);
        nvgFill(args.vg);
    }

    void onButton(const ButtonEvent& e) override {
        if (e.button == GLFW_MOUSE_BUTTON_LEFT) {
            if (e.action == GLFW_PRESS) {
                pressed = true;
            } else if (e.action == GLFW_RELEASE) {
                pressed = false;
                if (port) {
                    ui::Menu* menu = createMenu();
                    menu->addChild(createMenuLabel("MIDI input"));
                    menu->addChild(new ui::MenuSeparator);
                    appendMidiMenu(menu, port);
                }
            }
        }
        OpaqueWidget::onButton(e);
    }

    void onDragEnd(const DragEndEvent& e) override {
        pressed = false;
        OpaqueWidget::onDragEnd(e);
    }
};

// === Mini LFO waveform display with live phase marker ===
// Library/Browser thumbnails create the widget with module == nullptr;
// draw a static default wave so the preview is not an empty box.
struct ArpLfoWaveDisplay : widget::Widget {
    ArpModule* arpModule = nullptr;

    static float previewWaveValue(float phase) {
        // Default visual: sine (matches builtin WAVE index 3 look)
        return 0.5f + 0.5f * std::sin(2.f * (float) M_PI * phase);
    }

    void draw(const DrawArgs& args) override {
        const float pad = 2.f;
        const float w = box.size.x - 2.f * pad;
        const float h = box.size.y - 2.f * pad;
        if (w <= 0.f || h <= 0.f)
            return;

        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
        nvgFillColor(args.vg, nvgRGBA(0, 0, 0, 90));
        nvgFill(args.vg);

        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0.5f, 0.5f, box.size.x - 1.f, box.size.y - 1.f);
        nvgStrokeColor(args.vg, nvgRGB(0x55, 0x55, 0x5c));
        nvgStrokeWidth(args.vg, 1.f);
        nvgStroke(args.vg);

        const bool live = arpModule && arpModule->getWaveCount() > 0;
        int wave = 0;
        float startPhase = 0.f;
        float scale = 1.f;
        uint8_t scaleMod = 1;
        if (live) {
            int waveMax = std::max(arpModule->getWaveCount() - 1, 0);
            wave = std::clamp((int) std::round(arpModule->params[ArpModule::LFO_WAVEFORM_PARAM].getValue()), 0, waveMax);
            startPhase = arpModule->params[ArpModule::LFO_START_PHASE_PARAM].getValue();
            scale = arpModule->params[ArpModule::LFO_SCALE_PARAM].getValue();
            scaleMod = (uint8_t) std::round(arpModule->params[ArpModule::SCALE_MOD_PARAM].getValue());
        }

        const int points = 96;
        nvgBeginPath(args.vg);
        for (int i = 0; i <= points; i++) {
            const float ph = (float) i / (float) points;
            const float val = live
                ? arpModule->getLfoValue(wave, ph, startPhase, scale, scaleMod)
                : previewWaveValue(ph);
            const float x = pad + ph * w;
            const float y = pad + (1.f - val) * h;
            if (i == 0)
                nvgMoveTo(args.vg, x, y);
            else
                nvgLineTo(args.vg, x, y);
        }
        nvgStrokeColor(args.vg, nvgRGB(0x6e, 0xc9, 0xff));
        nvgStrokeWidth(args.vg, 1.25f);
        nvgStroke(args.vg);

        float markerT = 0.25f; // fixed preview marker for Library thumbnails
        if (live) {
            if (arpModule->inputs[ArpModule::CTL_INPUT].isConnected()) {
                markerT = arpModule->lastLfoValue;
            } else {
                markerT = arpModule->lfoPhase + arpModule->lfoPhaseOffset + arpModule->lfoRandOffset;
                markerT -= std::floor(markerT);
                if (markerT < 0.f)
                    markerT += 1.f;
            }
        }
        const float mx = pad + markerT * w;
        nvgBeginPath(args.vg);
        nvgMoveTo(args.vg, mx, pad);
        nvgLineTo(args.vg, mx, pad + h);
        nvgStrokeColor(args.vg, nvgRGB(0xff, 0xa8, 0x45));
        nvgStrokeWidth(args.vg, 1.f);
        nvgStroke(args.vg);
    }

    void step() override {
        widget::Widget::step();
        if (!arpModule)
            return;
        // Phasenmarker: nur bei sichtbarer Phasen-Aenderung neu zeichnen
        float markerT = arpModule->lfoPhase + arpModule->lfoPhaseOffset + arpModule->lfoRandOffset;
        markerT -= std::floor(markerT);
        if (markerT < 0.f)
            markerT += 1.f;
        if (std::fabs(markerT - lastMarkerT) > 0.001f) {
            lastMarkerT = markerT;
            widget::Widget::DirtyEvent e;
            onDirty(e);
        }
    }

    float lastMarkerT = -1.f;
};

// === Subtle horizontal section divider ===
struct ArpDivider : widget::Widget {
    ArpDivider(Vec pos, float widthMm) {
        box.pos = mm2px(pos);
        box.size = mm2px(Vec(widthMm, 0.3f));
    }

    void draw(const DrawArgs& args) override {
        nvgBeginPath(args.vg);
        nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
        nvgFillColor(args.vg, nvgRGBA(0xff, 0xff, 0xff, 30));
        nvgFill(args.vg);
    }
};

static ArpLabel* createArpLabel(Vec pos, std::string text, float fontSize = 8.f) {
    return new ArpLabel(mm2px(pos), text, fontSize);
}

// Enumerated knobs (few steps): raise drag sensitivity so one step needs little mouse travel.
template <class TKnob = RoundBlackKnob>
TKnob* createDiscreteKnobCentered(Vec mmPos, engine::Module* module, int paramId, float minValue, float maxValue) {
    TKnob* knob = createParamCentered<TKnob>(mm2px(mmPos), module, paramId);
    float span = std::max(maxValue - minValue, 1.f);
    knob->speed = 48.f / span;
    knob->smooth = false;
    return knob;
}

// CYCLE knob: Rechtsklick — Quantize to clock (Default) / Snap to grid
struct CycleKnob : RoundBlackKnob {
	void appendContextMenu(ui::Menu* menu) override {
		RoundBlackKnob::appendContextMenu(menu);
		ArpModule* m = dynamic_cast<ArpModule*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createBoolMenuItem("Quantize to clock", "",
			[=]() { return m->cycleQuantizeToClock; },
			[=](bool enabled) { m->cycleQuantizeToClock = enabled; }));
		menu->addChild(createBoolMenuItem("Snap to grid", "",
			[=]() { return m->cycleSnapToGrid; },
			[=](bool enabled) {
				m->cycleSnapToGrid = enabled;
				if (enabled) {
					engine::ParamQuantity* pq = getParamQuantity();
					if (pq) {
						float beats = ArpModule::cycleNormalizedToBeats(pq->getValue());
						beats = std::clamp(std::round(beats), 1.f, 16.f);
						pq->setImmediateValue(ArpModule::cycleBeatsToNormalized(beats));
					}
				}
			}));
	}
};

// REPEAT latch: Rechtsklick — Retrigger at phase 0 (Default an)
struct RepeatLatch : VCVLatch {
	void appendContextMenu(ui::Menu* menu) override {
		VCVLatch::appendContextMenu(menu);
		ArpModule* m = dynamic_cast<ArpModule*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createBoolMenuItem("Retrigger at phase 0", "",
			[=]() { return m->repeatRetriggerAtPhase0; },
			[=](bool enabled) { m->repeatRetriggerAtPhase0 = enabled; }));
	}
};

// LATCH: Rechtsklick — Reset / Accumulate / Gated, optional CC64
struct LatchButton : VCVLatch {
	void appendContextMenu(ui::Menu* menu) override {
		VCVLatch::appendContextMenu(menu);
		ArpModule* m = dynamic_cast<ArpModule*>(module);
		if (!m)
			return;
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createCheckMenuItem("Reset (clear on new phrase)", "",
			[=]() { return m->latchMode == ArpModule::LATCH_MODE_RESET; },
			[=]() { m->latchMode = ArpModule::LATCH_MODE_RESET; }));
		menu->addChild(createCheckMenuItem("Accumulate (latch add)", "",
			[=]() { return m->latchMode == ArpModule::LATCH_MODE_ACCUMULATE; },
			[=]() { m->latchMode = ArpModule::LATCH_MODE_ACCUMULATE; }));
		menu->addChild(createCheckMenuItem("Gated (add while keys held, stop on release)", "",
			[=]() { return m->latchMode == ArpModule::LATCH_MODE_GATED; },
			[=]() { m->latchMode = ArpModule::LATCH_MODE_GATED; }));
		menu->addChild(new ui::MenuSeparator);
		menu->addChild(createBoolMenuItem("MIDI CC64 controls Latch", "",
			[=]() { return m->latchMidiCc64; },
			[=](bool enabled) { m->latchMidiCc64 = enabled; }));
	}
};

ArpWidget::ArpWidget(ArpModule* module) {
    setModule(module);

    Vec panelSize = Vec(RACK_GRID_WIDTH * 16, RACK_GRID_HEIGHT);
    setPanel(new ArpPanel(panelSize));

    addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, 0)));
    addChild(createWidget<ScrewSilver>(Vec(panelSize.x - 2 * RACK_GRID_WIDTH, 0)));
    addChild(createWidget<ScrewSilver>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
    addChild(createWidget<ScrewSilver>(Vec(panelSize.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

    const float CENTER = 40.64f;
    const float C1 = 14.f, C2 = 26.5f, C3 = CENTER, C4 = 54.5f, C5 = 67.f;
    const float LOGO_X = (C2 + C4) / 2.f;

    // 1. Title
    addChild(createArpLabel(Vec(CENTER, 8.f), "ARPEGIZER", 13.f));

    // 2. Clock / MIDI / Swing / Repeat
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C1, 17.f)), module, ArpModule::BPM_PARAM));
    addChild(createDiscreteKnobCentered(Vec(C2, 17.f), module, ArpModule::CLOCK_RATE_PARAM, 0.f, 12.f));
    ArpMidiLogoButton* midiButton = createWidget<ArpMidiLogoButton>(mm2px(Vec(LOGO_X, 17.f)));
    midiButton->box.size = mm2px(Vec(9.f, 9.f));
    midiButton->box.pos = midiButton->box.pos.minus(midiButton->box.size.div(2));
    if (module) {
        midiButton->port = &module->midiInputQueue;
    }
    addChild(midiButton);
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C4, 17.f)), module, ArpModule::SWING_PARAM));
    addChild(createParamCentered<RepeatLatch>(mm2px(Vec(C5, 17.f)), module, ArpModule::REPEAT_PARAM));
    addChild(createLightCentered<SmallLight<GreenLight>>(mm2px(Vec(C5, 12.f)), module, ArpModule::REPEAT_LIGHT));
    addChild(createArpLabel(Vec(C1, 24.f), "BPM"));
    addChild(createArpLabel(Vec(C2, 24.f), "CLOCK"));
    addChild(createArpLabel(Vec(LOGO_X, 24.f), "MIDI"));
    addChild(createArpLabel(Vec(C4, 24.f), "SWING"));
    addChild(createArpLabel(Vec(C5, 24.f), "REPEAT"));
    addChild(new ArpDivider(Vec(6.64f, 27.f), 68.f));

    // 3. Range / octaves / Latch
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C1, 34.f)), module, ArpModule::loNote_PARAM));
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C2, 34.f)), module, ArpModule::hiNote_PARAM));
    addChild(createDiscreteKnobCentered(Vec(C3, 34.f), module, ArpModule::downOcts_PARAM, 0.f, 3.f));
    addChild(createDiscreteKnobCentered(Vec(C4, 34.f), module, ArpModule::upOcts_PARAM, 0.f, 3.f));
    addChild(createParamCentered<LatchButton>(mm2px(Vec(C5, 34.f)), module, ArpModule::LATCH_PARAM));
    addChild(createLightCentered<SmallLight<RedLight>>(mm2px(Vec(C5, 29.f)), module, ArpModule::LATCH_LIGHT));
    addChild(createArpLabel(Vec(C1, 41.f), "RNG LO"));
    addChild(createArpLabel(Vec(C2, 41.f), "RNG HI"));
    addChild(createArpLabel(Vec(C3, 41.f), "OCT DN"));
    addChild(createArpLabel(Vec(C4, 41.f), "OCT UP"));
    addChild(createArpLabel(Vec(C5, 41.f), "LATCH"));
    addChild(new ArpDivider(Vec(6.64f, 44.f), 68.f));

    // 4. LFO wave display (etwas hoeher fuer Abstand zu den Knobs)
    ArpLfoWaveDisplay* lfoWaveDisplay = createWidget<ArpLfoWaveDisplay>(mm2px(Vec(14.64f, 45.5f)));
    lfoWaveDisplay->box.size = mm2px(Vec(52.f, 10.f));
    lfoWaveDisplay->arpModule = module;
    addChild(lfoWaveDisplay);

    // 5. LFO knobs
    float waveMax = module ? (float) std::max(module->getWaveCount() - 1, 0) : 4.f;
    addChild(createDiscreteKnobCentered(Vec(C1, 62.f), module, ArpModule::LFO_WAVEFORM_PARAM, 0.f, waveMax));
    addChild(createParamCentered<CycleKnob>(mm2px(Vec(C2, 62.f)), module, ArpModule::LFO_CYCLE_LENGTH_PARAM));
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C3, 62.f)), module, ArpModule::LFO_START_PHASE_PARAM));
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C4, 62.f)), module, ArpModule::RAND_PARAM));
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C5, 62.f)), module, ArpModule::LFO_SCALE_PARAM));
    addChild(createArpLabel(Vec(C1, 69.f), "WAVE"));
    addChild(createArpLabel(Vec(C2, 69.f), "CYCLE"));
    addChild(createArpLabel(Vec(C3, 69.f), "PHASE"));
    addChild(createArpLabel(Vec(C4, 69.f), "RAND"));
    addChild(createArpLabel(Vec(C5, 69.f), "SCALE"));

    // 6. Gate / Velocity / Scale mod
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C1, 77.f)), module, ArpModule::GATE_PARAM));
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C2, 77.f)), module, ArpModule::G_MOD_PARAM));
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C3, 77.f)), module, ArpModule::VELO_PARAM));
    addChild(createParamCentered<RoundBlackKnob>(mm2px(Vec(C4, 77.f)), module, ArpModule::V_MOD_PARAM));
    addChild(createParamCentered<CKSSThree>(mm2px(Vec(C5, 77.f)), module, ArpModule::SCALE_MOD_PARAM));
    addChild(createArpLabel(Vec(C1, 84.f), "GATE"));
    addChild(createArpLabel(Vec(C2, 84.f), "G-MOD"));
    addChild(createArpLabel(Vec(C3, 84.f), "VELO"));
    addChild(createArpLabel(Vec(C4, 84.f), "V-MOD"));
    addChild(createArpLabel(Vec(C5, 84.f), "SCL MOD"));
    addChild(new ArpDivider(Vec(6.64f, 87.f), 68.f));

    // 7. Clock / Reset / LFO RST / KEY RST
    addChild(createInputCentered<PJ301MPort>(mm2px(Vec(C1, 94.f)), module, ArpModule::CLOCK_INPUT));
    addChild(createInputCentered<PJ301MPort>(mm2px(Vec(C2, 94.f)), module, ArpModule::RESET_INPUT));
    addChild(createInputCentered<PJ301MPort>(mm2px(Vec(C3, 94.f)), module, ArpModule::LFO_RESET_INPUT));
    addChild(createParamCentered<VCVButton>(mm2px(Vec(C4, 94.f)), module, ArpModule::LFO_RESET_TRIGGER_PARAM));
    addChild(createParamCentered<VCVLatch>(mm2px(Vec(C5, 94.f)), module, ArpModule::KEY_RESET_PARAM));
    addChild(createLightCentered<SmallLight<YellowLight>>(mm2px(Vec(C5, 89.f)), module, ArpModule::KEY_RESET_LIGHT));
    addChild(createArpLabel(Vec(C1, 100.f), "CLOCK"));
    addChild(createArpLabel(Vec(C2, 100.f), "RESET"));
    addChild(createArpLabel(Vec(C3, 100.f), "LFO RST"));
    addChild(createArpLabel(Vec(C4, 100.f), "LFO RST"));
    addChild(createArpLabel(Vec(C5, 100.f), "KEY RST"));

    // 8. Note I/O (etwas hoeher fuer Footer)
    addChild(createInputCentered<PJ301MPort>(mm2px(Vec(C1, 108.f)), module, ArpModule::PITCH_INPUT));
    addChild(createInputCentered<PJ301MPort>(mm2px(Vec(C2, 108.f)), module, ArpModule::GATE_INPUT));
    addChild(createOutputCentered<PJ301MPort>(mm2px(Vec(C3, 108.f)), module, ArpModule::NOTE_OUTPUT));
    addChild(createOutputCentered<PJ301MPort>(mm2px(Vec(C4, 108.f)), module, ArpModule::GATE_OUTPUT));
    addChild(createOutputCentered<PJ301MPort>(mm2px(Vec(C5, 108.f)), module, ArpModule::VELO_OUTPUT));
    addChild(createArpLabel(Vec(C1, 114.f), "V/OCT"));
    addChild(createArpLabel(Vec(C2, 114.f), "GATE"));
    addChild(createArpLabel(Vec(C3, 114.f), "V/OCT"));
    addChild(createArpLabel(Vec(C4, 114.f), "GATE"));
    addChild(createArpLabel(Vec(C5, 114.f), "VELO"));

    // Footer
    addChild(createArpLabel(Vec(CENTER, 121.f), "PETE MIDI", 7.f));
}

Model* modelArpegizer = createModel<ArpModule, ArpWidget>("Arpegizer");
