/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include "PresetPack.h"
#include <ctime>

// Personal trainer: practice plan, history and learned shots. The plan moves
// on when a try ends, so nothing here runs while driving.

std::filesystem::path CheckpointPlugin::getTrainerFile() {
	return getPresetDirectory().parent_path() / "trainer.txt";
}

void CheckpointPlugin::loadTrainer() {
	std::string text;
	std::error_code ec;
	if (std::filesystem::exists(getTrainerFile(), ec) && PresetPack::ReadFile(getTrainerFile(), text)) {
		trainer = Trainer::Decode(text);
	}
}

void CheckpointPlugin::saveTrainer() {
	const auto path = getTrainerFile();
	auto temp = path;
	temp += ".tmp";
	std::error_code ec;
	{
		std::ofstream out(temp, std::ios::binary | std::ios::trunc);
		out << Trainer::Encode(trainer);
		out.close();
		if (!out) {
			std::filesystem::remove(temp, ec);
			cvarManager->log("Freeplay Checkpoint: could not save the trainer");
			return;
		}
	}
	std::filesystem::rename(temp, path, ec);
}

// Adds the tries since the last time to today. Not called while driving.
void CheckpointPlugin::flushHistory() {
	if (unsavedDay.tries == 0) {
		return;
	}
	const std::time_t now = std::time(nullptr);
	std::tm local{};
	localtime_s(&local, &now);
	char date[16];
	std::strftime(date, sizeof(date), "%Y-%m-%d", &local);
	unsavedDay.date = date;
	Trainer::AddToday(trainer.days, unsavedDay);
	unsavedDay = {};
	saveTrainer();
}

static std::string stepName(const Trainer::Step& step) {
	return std::filesystem::path(step.preset).stem().string();
}

// Starts the plan at this step, or at the next one that can be played.
bool CheckpointPlugin::beginStep(size_t from) {
	const auto presets = getPresetFiles();
	for (size_t i = from; i < trainer.steps.size(); i++) {
		const auto step = trainer.steps[i];
		if (std::find(presets.begin(), presets.end(), step.preset) == presets.end() ||
			countShotsInFile(getPresetPath(step.preset)) <= 0) {
			continue;
		}
		if (cvarManager->getCvar("cpt_filename").getStringValue() != step.preset) {
			cvarManager->getCvar("cpt_filename").setValue(step.preset);
		}
		if (checkpoints.empty()) {
			continue;
		}
		planRun.begin(i, steadySeconds());
		hasQuickCheckpoint = false;
		triesAtShot = 0;
		shotMessage = "Step " + std::to_string(i + 1) + " of " + std::to_string(trainer.steps.size()) + ": " +
			stepName(step) + ", " + std::to_string(step.minutes) + (step.minutes == 1 ? " minute" : " minutes");
		return true;
	}
	return false;
}

// Moves the plan on when the current step has taken long enough.
void CheckpointPlugin::updatePlan() {
	if (!planRun.running()) {
		return;
	}
	const size_t step = planRun.step();
	if (step < trainer.steps.size() && !planRun.finished(steadySeconds(), trainer.steps[step].minutes)) {
		return;
	}
	if (!beginStep(step + 1)) {
		planRun.stop();
		shotMessage = "Practice plan finished. Well done!";
	}
}

bool CheckpointPlugin::startPlan() {
	if (!enabledLoads()) {
		report("go into Freeplay first, then start the plan");
		return false;
	}
	if (!beginStep(0)) {
		report("the plan needs a preset with shots in it");
		return false;
	}
	loadForPlay();
	return true;
}

void CheckpointPlugin::menuStartPlan(bool start) {
	runMenuAction([this, start] {
		if (!start) {
			planRun.stop();
			report("stopped the practice plan");
		} else if (startPlan()) {
			report("the practice plan is on. Close this menu and drive");
		}
	});
}

void CheckpointPlugin::menuSetPlan(const std::vector<Trainer::Step>& steps) {
	runMenuAction([this, steps] {
		planRun.stop(); // The steps may have moved.
		trainer.steps = steps;
		saveTrainer();
	});
}

// Follows a preset that was renamed, or deleted if there is no new name.
void CheckpointPlugin::renamePlanPreset(const std::string& from, const std::string& to) {
	auto& steps = trainer.steps;
	const auto uses = [&from](const Trainer::Step& s) { return s.preset == from; };
	if (std::none_of(steps.begin(), steps.end(), uses)) {
		return;
	}
	if (to.empty()) {
		planRun.stop();
		steps.erase(std::remove_if(steps.begin(), steps.end(), uses), steps.end());
	}
	for (auto& step : steps) {
		if (uses(step)) {
			step.preset = to;
		}
	}
	saveTrainer();
}
