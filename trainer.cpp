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
			cvarManager->log("Freeplay Checkpoint Trainer: could not save the trainer");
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
	return step.pack() ? step.title : step.tagged() ? TagShots::Text(step.tags, step.all) : step.finisher() ? "Shots you missed" : std::filesystem::path(step.preset).stem().string();
}

// Names end up in a text file with one item per line.
static void cleanPlan(Trainer::Plan& plan) {
	plan.name = ShotInfoStore::CleanName(plan.name, Trainer::MaxPlanName);
	plan.program = ShotInfoStore::CleanName(plan.program, Trainer::MaxPlanName);
	plan.about = ShotInfoStore::CleanName(plan.about, Trainer::MaxAbout);
	if (plan.name.empty()) {
		plan.name = "Plan";
	}
	for (auto& step : plan.steps) {
		step.tags = ShotInfoStore::CleanName(step.tags, ShotInfoStore::MaxNote);
		if (step.pack()) {
			step.title = ShotInfoStore::CleanName(step.title, Trainer::MaxTitle);
			step.title = step.title.empty() ? step.code : step.title;
		}
	}
}

// Plans that came in a file. presets: new file names by the name in the file.
void CheckpointPlugin::addSharedPlans(const std::string& text, const std::map<std::string, std::string>& presets) {
	auto shared = Trainer::Decode(text).plans;
	for (auto& plan : shared) {
		cleanPlan(plan);
		auto& steps = plan.steps;
		steps.erase(std::remove_if(steps.begin(), steps.end(), [&presets](const Trainer::Step& s) {
			return !s.preset.empty() && presets.count(s.preset) == 0; }), steps.end());
		for (auto& step : steps) {
			if (!step.preset.empty()) {
				step.preset = presets.at(step.preset);
			}
		}
	}
	shared.erase(std::remove_if(shared.begin(), shared.end(), [](const Trainer::Plan& p) { return p.steps.empty(); }), shared.end());
	if (shared.empty()) {
		return;
	}
	planRun.stop();
	const size_t first = Trainer::AddPlans(trainer.plans, shared);
	if (first >= trainer.plans.size()) {
		report("you have too many plans. Delete one first, on the Training tab");
		return;
	}
	trainer.plan = first;
	saveTrainer();
	const auto& plan = trainer.plans[first];
	planAdded = "added \"" + (plan.program.empty() ? plan.name : plan.program) + "\". It's ready on the Training tab";
	report(planAdded);
}

const std::vector<Trainer::Step>& CheckpointPlugin::planSteps() const {
	static const std::vector<Trainer::Step> none;
	return trainer.plan < trainer.plans.size() ? trainer.plans[trainer.plan].steps : none;
}

bool CheckpointPlugin::playingFinisher() const {
	return planRun.running() && planRun.step() < planSteps().size() && planSteps()[planRun.step()].finisher();
}

bool CheckpointPlugin::playingTags() const {
	return planRun.running() && planRun.step() < planSteps().size() && planSteps()[planRun.step()].tagged();
}

bool CheckpointPlugin::playingPack() const {
	return planRun.step() < planSteps().size() && planSteps()[planRun.step()].pack();
}

// A step of a plan can have its own choice.
bool CheckpointPlugin::mirrorsLoads() const {
	if (planRun.running() && planRun.step() < planSteps().size() && !playingPack() && planSteps()[planRun.step()].mirror >= 0) {
		return planSteps()[planRun.step()].mirror == 1;
	}
	return mirrorLoads;
}

std::string CheckpointPlugin::stepMessage() const {
	const auto& step = planSteps()[planRun.step()];
	return "Step " + std::to_string(planRun.step() + 1) + " of " + std::to_string(planSteps().size()) + ": " +
		stepName(step) + ", " + std::to_string(step.minutes) + (step.minutes == 1 ? " minute" : " minutes");
}

std::string CheckpointPlugin::planTimeLeft() const {
	const int left = static_cast<int>(std::ceil(std::max(0.0, planSteps()[planRun.step()].minutes - planRun.played() / 60.0)));
	return left <= 1 ? "last minute" : std::to_string(left) + " minutes left";
}

// Starts the plan at this step, or at the next one that can be played.
bool CheckpointPlugin::beginStep(size_t from) {
	const auto presets = getPresetFiles();
	const auto steps = planSteps();
	for (size_t i = from; i < steps.size(); i++) {
		const auto& step = steps[i];
		if (step.pack()) {
			if (Trainer::PackCode(step.code).empty()) {
				continue;
			}
		} else if (step.tagged()) {
			tagShots = findTagShots(step);
			if (tagShots.empty()) {
				continue;
			}
		} else if (step.finisher()) {
			if (missed.empty()) {
				continue; // Nothing to fix.
			}
			for (auto& shot : missed) {
				shot.round = 0;
			}
		} else {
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
		}
		planRun.begin(i, steadySeconds());
		stepTries = stepGoals = 0;
		hasQuickCheckpoint = false;
		triesAtShot = 0;
		shotMessage = stepMessage();
		travelTo(step);
		return true;
	}
	return false;
}

void CheckpointPlugin::nextStep() {
	if (beginStep(planRun.step() + 1)) {
		return;
	}
	planRun.stop();
	planSummary = planTries == 0 ? "" : std::to_string(planGoals) + " of " + std::to_string(planTries) + " tries, " +
		std::to_string(planGoals * 100 / planTries) + "%";
	shotMessage = "Plan finished. Well done!" + (planSummary.empty() ? "" : " You made " + planSummary);
	if (planTries > 0 || planPacks > 0) {
		const size_t next = Trainer::Finish(trainer.plans, trainer.plan);
		if (next != trainer.plan) {
			shotMessage += ". Next: " + trainer.plans[next].name;
		}
		trainer.plan = next;
		saveTrainer();
	}
}

// Moves the plan on when the current step has taken long enough.
void CheckpointPlugin::updatePlan() {
	if (!planRun.running() || planTrip.active() || playingPack()) { // Packs: see packRound().
		return;
	}
	const size_t step = planRun.step();
	const bool fixed = playingFinisher() && missed.empty();
	if (step < planSteps().size() && !fixed) {
		const auto time = planRun.next(steadySeconds(), planSteps()[step].minutes);
		if (time == Trainer::Run::Time::LastTry) {
			shotMessage += std::string(shotMessage.empty() ? "" : " ") + "Last try of this step";
		}
		if (time != Trainer::Run::Time::Up) {
			return;
		}
	}
	nextStep();
	if (fixed) {
		shotMessage = "You fixed every shot you missed! " + shotMessage;
	}
}

// For the finisher: goes to the next shot that was missed, also in another preset.
bool CheckpointPlugin::pickMissedShot() {
	while (!missed.empty()) {
		const size_t next = Trainer::NextMissed(missed, loadedPreset.filename().string());
		const auto shot = missed[next];
		if (loadedPreset.filename().string() != shot.preset && countShotsInFile(getPresetPath(shot.preset)) > 0) {
			cvarManager->getCvar("cpt_filename").setValue(shot.preset);
		}
		if (loadedPreset.filename().string() == shot.preset) {
			for (size_t i = 0; i < checkpoints.size(); i++) {
				if (!shotInfo[i].skip && ShotInfoStore::Fingerprint(checkpoints[i]) == shot.shot) {
					missed[next].round++;
					curCheckpoint = i;
					return true;
				}
			}
		}
		missed.erase(missed.begin() + static_cast<std::ptrdiff_t>(next)); // Deleted, changed or skipped.
	}
	return false;
}

// Reads the small text files next to the presets, never the shots themselves.
TagShots::List CheckpointPlugin::findTagShots(const Trainer::Step& step) {
	flushShotInfo();
	TagShots::List found;
	const auto wanted = ShotTags::Split(step.tags);
	for (const auto& preset : getPresetFiles()) {
		const auto shots = ShotInfoStore::ReadAll(getPresetPath(preset));
		for (size_t i = 0; i < shots.size(); i++) {
			const auto& info = shots[i].second;
			if (!variedShots && info.vary > 0 && std::any_of(shots.begin(), shots.end(), [&](const auto& other) {
					return other.second.vary == 0 && other.first == shots[i].first; })) {
				continue; // A varied copy, and those are off.
			}
			if (!info.skip && !info.tags.empty() && TagShots::Match(ShotTags::Split(info.tags), wanted, step.all)) {
				found.add({preset, shots[i].first, i}, info);
			}
		}
	}
	return found;
}

// Selects the current shot of the list, also in another preset. False if there are none left.
bool CheckpointPlugin::goToTagShot() {
	while (!tagShots.empty()) {
		const auto shot = tagShots.shots[tagShots.at];
		if (loadedPreset.filename().string() != shot.preset && countShotsInFile(getPresetPath(shot.preset)) > 0) {
			cvarManager->getCvar("cpt_filename").setValue(shot.preset);
		}
		if (loadedPreset.filename().string() == shot.preset) {
			const auto here = [&](size_t i) {
				return i < checkpoints.size() && !shotInfo[i].skip && ShotInfoStore::Fingerprint(checkpoints[i]) == shot.key;
			};
			size_t i = shot.index;
			if (!here(i)) { // The preset changed since the step started.
				for (i = 0; i < checkpoints.size() && !here(i); i++) {}
			}
			if (i < checkpoints.size()) {
				tagShots.shots[tagShots.at].index = i;
				tagShots.fresh = false;
				curCheckpoint = i;
				return true;
			}
		}
		tagShots.remove(tagShots.at); // Deleted, changed or skipped.
	}
	return false;
}

// For a step with tags: the next shot, picked the way the step says.
bool CheckpointPlugin::pickTagShot() {
	const auto& step = planSteps()[planRun.step()];
	const bool next = tagShots.fresh || triesAtShot >= triesPerShot || learnedShot;
	if (next && (step.mode != Practice::SameShot || tagShots.fresh || learnedShot)) {
		const auto mode = step.mode == Practice::SameShot ? Practice::InOrder : static_cast<Practice::Mode>(step.mode);
		tagShots.next(mode, rand() / (RAND_MAX + 1.0), planMastery());
		triesAtShot = 0;
	}
	const int tries = triesAtShot;
	const bool found = goToTagShot();
	triesAtShot = tries; // Switching presets starts counting again.
	return found;
}

// Next and previous stay inside the shots of the step.
bool CheckpointPlugin::stepTagShot(int by) {
	if (!playingTags() || tagShots.empty()) {
		return false;
	}
	tagShots.step(by);
	return goToTagShot();
}

bool CheckpointPlugin::startPlan() {
	if (!canStartPlan()) {
		return false;
	}
	finishAttempt();
	planTries = planGoals = planPacks = 0;
	planNotice.clear();
	if (!beginStep(0)) {
		const auto& steps = planSteps();
		const bool onlyMissed = !steps.empty() && std::all_of(steps.begin(), steps.end(),
			[](const Trainer::Step& s) { return s.finisher(); });
		const bool onlyTags = !steps.empty() && std::all_of(steps.begin(), steps.end(),
			[](const Trainer::Step& s) { return s.tagged(); });
		report(onlyTags ? "no shots have those tags yet. Add tags on the Shots tab first" : onlyMissed ? "you have no missed shots to fix yet. Play some first" : "the plan needs a shot pack with shots in it, or a training pack");
		return false;
	}
	afterStep();
	return true;
}

void CheckpointPlugin::skipStep() {
	if (!planRun.running()) {
		return;
	}
	finishAttempt();
	nextStep();
	afterStep();
}

// After a step was picked by hand: play it, or say where we are going.
void CheckpointPlugin::afterStep() {
	if (planTrip.active()) {
		showPlanNotice(shotMessage);
		shotMessage.clear();
	} else {
		playStep();
	}
}

void CheckpointPlugin::menuStartPlan(bool start) {
	runMenuAction([this, start] {
		if (!start) {
			planRun.stop();
			report("stopped the practice plan");
		} else if (startPlan()) {
			report(planTrip.active() ? "the practice plan is on. Taking you there now" : "the practice plan is on. Close this menu and drive");
		}
	});
}

void CheckpointPlugin::menuSkipStep() {
	runMenuAction([this] { skipStep(); });
}

void CheckpointPlugin::menuSetPlans(const std::vector<Trainer::Plan>& plans, size_t current) {
	runMenuAction([this, plans, current] {
		planRun.stop(); // The steps may have moved.
		trainer.plans = plans;
		trainer.plan = current < plans.size() ? current : 0;
		for (auto& plan : trainer.plans) {
			cleanPlan(plan);
		}
		saveTrainer();
	});
}

// Follows a preset that was renamed, or deleted if there is no new name.
void CheckpointPlugin::renamePlanPreset(const std::string& from, const std::string& to) {
	for (auto it = missed.begin(); it != missed.end();) {
		if (it->preset == from && to.empty()) {
			it = missed.erase(it);
			continue;
		}
		if (it->preset == from) {
			it->preset = to;
		}
		++it;
	}
	bool changed = false;
	for (auto& plan : trainer.plans) {
		auto& steps = plan.steps;
		for (auto it = steps.begin(); it != steps.end();) {
			if (it->preset != from) {
				++it;
				continue;
			}
			changed = true;
			if (to.empty()) {
				planRun.stop();
				it = steps.erase(it);
			} else {
				(it++)->preset = to;
			}
		}
	}
	if (changed) {
		saveTrainer();
	}
}

// ---- Resetting progress. Names, notes, tags and the shots themselves stay.

void CheckpointPlugin::forgetScores(const ShotInfoStore::ScoreBackup& reset) {
	for (const auto& shot : reset.shots) {
		ghosts.erase(shot.first);
		missed.erase(std::remove_if(missed.begin(), missed.end(), [&](const Trainer::Missed& m) {
			return m.preset == reset.preset && m.shot == shot.first; }), missed.end());
	}
}

void CheckpointPlugin::menuResetShots(const ShotSelection& selection) {
	runMenuAction([this, selection] {
		std::vector<bool> which;
		if (!selectShots(selection, which)) {
			return;
		}
		attempt.cancel();
		resetUndo = {ShotInfoStore::ResetScores(loadedPreset.filename().string(), checkpoints, shotInfo, which)};
		resetDays.clear();
		forgetScores(resetUndo.front());
		infoRevision++;
		infoChanged = true;
		report("reset the progress of " + std::to_string(selection.shots.size()) + (selection.shots.size() == 1 ? " shot" : " shots"));
	});
}

void CheckpointPlugin::menuResetPresets(const std::vector<std::string>& presets, bool history) {
	runMenuAction([this, presets, history] {
		attempt.cancel();
		flushShotInfo();
		resetUndo.clear();
		resetDays.clear();
		const auto existing = getPresetFiles();
		int failed = 0;
		for (const auto& preset : presets) {
			if (std::find(existing.begin(), existing.end(), preset) == existing.end()) {
				continue;
			}
			ShotInfoStore::ScoreBackup backup;
			if (preset == loadedPreset.filename().string()) {
				backup = ShotInfoStore::ResetScores(preset, checkpoints, shotInfo, std::vector<bool>(checkpoints.size(), true));
				infoRevision++;
				infoChanged = true;
				flushShotInfo();
			} else {
				const auto path = getPresetPath(preset);
				ShotCollection shots;
				if (countShotsInFile(path) <= 0) {
					continue;
				}
				if (!isValidPresetFile(path) || !readPresetFile(path, shots)) {
					failed++;
					continue;
				}
				backup = ShotInfoStore::ResetScores(preset, shots.shots, shots.info, std::vector<bool>(shots.shots.size(), true));
				if (!ShotInfoStore::Save(path, shots.shots, shots.info)) {
					failed++;
					continue;
				}
			}
			forgetScores(backup);
			resetUndo.push_back(std::move(backup));
		}
		if (history) {
			resetDays = trainer.days;
			trainer.days.clear();
			session = {};
			planSummary.clear();
			saveTrainer();
		}
		const size_t done = resetUndo.size();
		report(failed > 0 ? "could not reset " + std::to_string(failed) + " of the shot packs" :
			"reset the progress of " + std::to_string(done) + (done == 1 ? " shot pack" : " shot packs") + (history ? " and your daily history" : ""));
	});
}

void CheckpointPlugin::menuUndoReset() {
	runMenuAction([this] {
		attempt.cancel();
		flushShotInfo();
		for (const auto& backup : resetUndo) {
			if (backup.preset == loadedPreset.filename().string()) {
				ShotInfoStore::RestoreScores(backup, checkpoints, shotInfo);
				infoRevision++;
				infoChanged = true;
				continue;
			}
			const auto path = getPresetPath(backup.preset);
			ShotCollection shots;
			if (countShotsInFile(path) > 0 && isValidPresetFile(path) && readPresetFile(path, shots)) {
				ShotInfoStore::RestoreScores(backup, shots.shots, shots.info);
				ShotInfoStore::Save(path, shots.shots, shots.info);
			}
		}
		if (!resetDays.empty()) {
			for (const auto& day : trainer.days) { // Played since the reset.
				Trainer::AddToday(resetDays, day);
			}
			trainer.days = resetDays;
			saveTrainer();
		}
		resetUndo.clear();
		resetDays.clear();
		report("brought your progress back");
	});
}

// Every shot with tags, for picking the tags of a step.
void CheckpointPlugin::menuListTags() {
	runMenuAction([this] {
		flushShotInfo();
		auto list = std::make_shared<std::vector<SettingsMenuTagged>>();
		for (const auto& preset : getPresetFiles()) {
			for (const auto& shot : ShotInfoStore::ReadAll(getPresetPath(preset))) {
				if (!shot.second.skip && !shot.second.tags.empty()) {
					list->push_back({preset, ShotTags::Split(shot.second.tags)});
				}
			}
		}
		std::lock_guard<std::mutex> lock(menuMutex);
		sharedMenuState.tagged = list;
	});
}
