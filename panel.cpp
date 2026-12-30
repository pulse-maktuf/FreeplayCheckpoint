/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include <cmath>

// The panel during a practice plan. All text and sizes are worked out once per
// second. A frame in between only draws a few boxes and lines of text.

void CheckpointPlugin::registerPanelCVars() {
	auto intvar = [this](const char* name, const char* description, int* var, int value, int min, int max) {
		auto cv = cvarManager->registerCvar(name, std::to_string(value), description, true, true,
			static_cast<float>(min), true, static_cast<float>(max));
		cv.addOnValueChanged([this, var, min, max](std::string, CVarWrapper now) {
			*var = std::min(std::max(now.getIntValue(), min), max);
			panel.next = 0;
		});
		cv.notify();
	};
	intvar("cpt_panel", "Panel during a practice plan: 0 = full, 1 = one line, 2 = off", &panelShow, 0, 0, 2);
	intvar("cpt_panel_size", "Size of the practice plan panel in percent", &panelSize, 100, 50, 150);
	intvar("cpt_panel_place", "Place of the practice plan panel: 0 = bottom left, 1 = top right, 2 = cpt_panel_x and cpt_panel_y", &panelPlace, 0, 0, 2);
	intvar("cpt_panel_x", "Position of the practice plan panel: 0 = left, 100 = right", &panelX, 98, 0, 100);
	intvar("cpt_panel_y", "Position of the practice plan panel: 0 = top, 100 = bottom", &panelY, 40, 0, 100);
}

void CheckpointPlugin::refreshPanel(CanvasWrapper& canvas, double now) {
	static const char* modes[] = {"Same shot again", "Next one in the pack", "Random", "Ones I miss more often"};
	const auto& steps = planSteps();
	const auto& step = steps[planRun.step()];
	const Vector2 screen = canvas.GetSize();
	const float scale = 1.5f * panelSize / 100.0f * screen.Y / 1080.0f;
	panel.next = now + 1.0;
	panel.step = planRun.step();
	panel.scale = scale;
	panel.pad = static_cast<int>(10 * scale);
	panel.line = static_cast<int>(19 * scale);
	panel.texts.clear();

	std::string name = step.listed() && step.which != 0 ? QuickTraining::WhichName(step.which) : QuickTraining::Source(step);
	const std::string shorter = ShotInfoStore::CleanName(name, 28);
	name = shorter.size() < name.size() ? shorter + "..." : name;
	const double total = step.minutes * 60.0;
	const double played = planRun.playedAt(now);
	const int seconds = static_cast<int>(std::ceil(std::max(0.0, total - played)));
	const std::string rest = std::to_string(seconds % 60);
	const std::string left = planRun.isLastTry() ? "Last try" :
		std::to_string(seconds / 60) + (rest.size() < 2 ? ":0" : ":") + rest + " left";
	const std::string percent = stepTries > 0 ? std::to_string(stepGoals * 100 / stepTries) + "%" : "";
	const std::string number = "Step " + std::to_string(panel.step + 1) + " of " + std::to_string(steps.size());
	panel.done = static_cast<float>(std::min(1.0, played / total));

	const auto width = [&canvas](const std::string& text, float size) {
		return static_cast<int>(canvas.GetStringSize(text, size, size).X);
	};
	const auto add = [this](int x, int y, const std::string& text, float size, bool bright) {
		panel.texts.push_back({ x, y, text, size, bright });
	};
	if (panelShow == 1) {
		const std::string text = number + "   " + left + (percent.empty() ? "" : "   " + percent);
		add(panel.pad, panel.pad / 2, text, scale, true);
		panel.width = width(text, scale) + 2 * panel.pad;
		panel.height = panel.line + panel.pad;
	} else {
		const std::string how = step.pack() ? "Training pack" : step.finisher() ? "Until each is fixed" : step.which != 0 ? ShotInfoStore::CleanName(QuickTraining::Source(step), 40) : step.listed() && step.mode == Practice::InOrder ? "In order, every pack" : modes[step.mode];
		const std::string score = stepTries > 0 ? std::to_string(stepGoals) + " of " + std::to_string(stepTries) + ", " + percent : "No tries yet";
		std::string learned;
		if (step.finisher()) {
			learned = std::to_string(missed.size()) + " left to fix";
		} else if (step.listed() && learnGoals() > 0) {
			learned = std::to_string(tagShots.learned(learnGoals())) + " of " + std::to_string(tagShots.shots.size()) + " shots learned";
		} else if (!step.pack() && learnGoals() > 0) {
			if (panel.info != infoRevision || panel.shots != shotsRevision || panel.goals != learnGoals()) { // Big presets have many shots.
				panel.info = infoRevision;
				panel.shots = shotsRevision;
				panel.goals = learnGoals();
				panel.learned = panel.total = 0;
				for (size_t i = 0; i < shotInfo.size(); i++) {
					if (copyOf(i) == i) { // Without varied copies.
						panel.total++;
						panel.learned += Practice::Learned(shotInfo[i], panel.goals) ? 1 : 0;
					}
				}
			}
			learned = std::to_string(panel.learned) + " of " + std::to_string(panel.total) + " shots learned";
		}
		const float big = scale * 1.3f;
		panel.dot = static_cast<int>(8 * scale);
		const int dots = static_cast<int>(steps.size()) * panel.dot * 3 / 2;
		const int numberWidth = width(number, scale), scoreWidth = width(score, scale);
		panel.width = std::max({ static_cast<int>(200 * scale), width(name, big), width(how, scale), width(learned, scale),
			dots + panel.pad + numberWidth, width(left, scale) + panel.pad * 2 + scoreWidth }) + 2 * panel.pad;
		int y = panel.pad;
		panel.dotsY = y + (panel.line - panel.dot) / 2;
		add(panel.width - panel.pad - numberWidth, y, number, scale, false);
		y += panel.line + panel.pad / 2;
		add(panel.pad, y, name, big, true);
		y += panel.line * 13 / 10;
		add(panel.pad, y, how, scale, false);
		y += panel.line + panel.pad / 2;
		panel.barY = y;
		panel.bar = std::max(2, static_cast<int>(4 * scale));
		y += panel.bar + panel.pad / 2;
		add(panel.pad, y, left, scale, true);
		add(panel.width - panel.pad - scoreWidth, y, score, scale, true);
		y += panel.line;
		if (!learned.empty()) {
			add(panel.pad, y, learned, scale, false);
			y += panel.line;
		}
		panel.height = y + panel.pad / 2;
	}
	const int x = panelPlace == 0 ? 1 : panelPlace == 1 ? 99 : panelX;
	const int y = panelPlace == 0 ? 98 : panelPlace == 1 ? 2 : panelY;
	panel.x = std::max(0, screen.X - panel.width) * x / 100;
	panel.y = std::max(0, screen.Y - panel.height) * y / 100;
}

// Whether something drawn there would be on top of the panel.
bool CheckpointPlugin::panelCovers(int x, int y, int width, int height) const {
	return panelShow != 2 && planRun.running() && !planTrip.active() &&
		x < panel.x + panel.width && panel.x < x + width && y < panel.y + panel.height && panel.y < y + height;
}

void CheckpointPlugin::renderPanel(CanvasWrapper& canvas) {
	const size_t count = planSteps().size();
	if (planTrip.active() || planRun.step() >= count) {
		return;
	}
	const double now = steadySeconds();
	if (now >= panel.next || panel.step != planRun.step()) {
		refreshPanel(canvas, now);
	}
	const auto box = [&](int x, int y, int width, int height) {
		canvas.SetPosition(Vector2{ panel.x + x, panel.y + y });
		canvas.FillBox(Vector2{ width, height });
	};
	canvas.SetColor(0, 0, 0, '\xaa');
	box(0, 0, panel.width, panel.height);
	if (panelShow == 0) {
		for (size_t i = 0; i < count; i++) { // Green is done, white is now.
			if (i < panel.step) {
				canvas.SetColor('\x6e', '\xe6', '\x82', '\xff');
			} else if (i == panel.step) {
				canvas.SetColor('\xff', '\xff', '\xff', '\xff');
			} else {
				canvas.SetColor('\x78', '\x78', '\x78', '\xff');
			}
			box(panel.pad + static_cast<int>(i) * panel.dot * 3 / 2, panel.dotsY, panel.dot, panel.dot);
		}
		const int width = panel.width - 2 * panel.pad;
		canvas.SetColor('\x50', '\x50', '\x50', '\xff');
		box(panel.pad, panel.barY, width, panel.bar);
		canvas.SetColor('\x73', '\xbe', '\xff', '\xff');
		box(panel.pad, panel.barY, static_cast<int>(width * panel.done), panel.bar);
	}
	for (const bool bright : { true, false }) {
		canvas.SetColor(bright ? '\xff' : '\xbe', bright ? '\xff' : '\xbe', bright ? '\xff' : '\xbe', '\xff');
		for (const auto& text : panel.texts) {
			if (text.bright == bright) {
				canvas.SetPosition(Vector2{ panel.x + text.x, panel.y + text.y });
				canvas.DrawString(text.text, text.scale, text.scale);
			}
		}
	}
}
