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
#include <chrono>
#include <ctime>
#include <set>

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
		for (auto& step : steps) {
			if (step.packs.empty()) {
				continue;
			}
			std::vector<std::string> packs;
			for (const auto& pack : step.packs) {
				if (presets.count(pack) > 0) {
					packs.push_back(presets.at(pack));
				}
			}
			if (packs.empty() && !step.tagged()) {
				step.preset = step.packs.front(); // Not in the file, so the step goes away below.
			}
			step.packs = packs;
		}
		steps.erase(std::remove_if(steps.begin(), steps.end(), [&presets](const Trainer::Step& s) {
			return !s.preset.empty() && presets.count(s.preset) == 0; }), steps.end());
		for (auto& step : steps) {
			if (!step.preset.empty()) {
				step.preset = presets.at(step.preset);
			}
			step.tidy();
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
	trainer.quick.last = false;
	playQuick = false;
	saveTrainer();
	const auto& plan = trainer.plans[first];
	planAdded = "added \"" + (plan.program.empty() ? plan.name : plan.program) + "\". It's ready on the Training tab";
	report(planAdded);
}

// The training that is on, or that comes next. Null if there is none.
const Trainer::Plan* CheckpointPlugin::playedPlan() const {
	return playQuick ? &quickPlan : trainer.plan < trainer.plans.size() ? &trainer.plans[trainer.plan] : nullptr;
}

const std::vector<Trainer::Step>& CheckpointPlugin::planSteps() const {
	static const std::vector<Trainer::Step> none;
	const auto* plan = playedPlan();
	return plan ? plan->steps : none;
}

// The step that is on, to change it. Null without one.
Trainer::Step* CheckpointPlugin::playedStep() {
	if (!planRun.running() || planRun.step() >= planSteps().size()) {
		return nullptr;
	}
	return &(playQuick ? quickPlan : trainer.plans[trainer.plan]).steps[planRun.step()];
}

// Training variance of the step that is on, -1 for the usual setting.
int CheckpointPlugin::stepVary() const {
	return planRun.running() && planRun.step() < planSteps().size() && !playingPack() ? planSteps()[planRun.step()].vary : -1;
}

// Whether shots that vary do so now. A step without variation shows them as they were saved.
bool CheckpointPlugin::playsVaried() const {
	return variedShots && stepVary() != 0;
}

bool CheckpointPlugin::playingFinisher() const {
	return planRun.running() && planRun.step() < planSteps().size() && planSteps()[planRun.step()].finisher();
}

bool CheckpointPlugin::playingList() const {
	return planRun.running() && planRun.step() < planSteps().size() && planSteps()[planRun.step()].listed();
}

bool CheckpointPlugin::playingPack() const {
	return planRun.step() < planSteps().size() && planSteps()[planRun.step()].pack();
}

// Whether the shot of this step is for a skill that needs both sides.
bool CheckpointPlugin::needsBothSides() const {
	return playingList() && !besideList && tagShots.at < tagShots.shots.size() && tagShots.shots[tagShots.at].both;
}

// How many tries this step wants for each side of its shot, or 0 for random sides.
int CheckpointPlugin::triesEachSide() const {
	const auto& step = planSteps()[planRun.step()];
	return needsBothSides() && step.mirror >= Trainer::BothForSome ? step.tries : 0;
}

// The side for the next load.
bool CheckpointPlugin::otherSide() const {
	if (const int tries = playingList() ? triesEachSide() : 0) {
		return triesAtShot >= tries;
	}
	return mirrorsLoads() ? rand() % 2 == 0 : curCheckpoint < shotInfo.size() && mirroredShots.count(shotInfo[curCheckpoint].id) > 0;
}

// A step of a plan can have its own choice.
bool CheckpointPlugin::mirrorsLoads() const {
	if (planRun.running() && planRun.step() < planSteps().size() && !playingPack() && planSteps()[planRun.step()].mirror >= 0) {
		const int side = planSteps()[planRun.step()].mirror;
		return side == Trainer::RandomSide || (side >= Trainer::BothForSome && needsBothSides()) || (side == Trainer::BothOrUsual && mirrorLoads);
	}
	return mirrorLoads;
}

std::string CheckpointPlugin::stepMessage() const {
	const auto& step = planSteps()[planRun.step()];
	return "Step " + std::to_string(planRun.step() + 1) + " of " + std::to_string(planSteps().size()) + ": " +
		QuickTraining::StepName(step) + ", " + std::to_string(step.minutes) + (step.minutes == 1 ? " minute" : " minutes");
}

std::string CheckpointPlugin::planTimeLeft() const {
	const int left = static_cast<int>(std::ceil(std::max(0.0, (planRun.length(planSteps()[planRun.step()].minutes) - planRun.played()) / 60.0)));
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
		} else if (step.listed()) {
			tagShots = i < stepShots.size() ? stepShots[i] : findShots(step);
			tagShots.keep(static_cast<Practice::Which>(step.which), rand() / (RAND_MAX + 1.0),
				step.tries > 1 ? 6 : TagShots::List::WarmUp); // Few, to play each of them often.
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
				!hasShots(step.preset)) {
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
		result.parts.push_back({QuickTraining::StepName(step)});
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
	saveReadyShots();
	finishTraining();
	if (!playQuick && (planTries > 0 || planPacks > 0)) {
		const size_t next = Trainer::Finish(trainer.plans, trainer.plan);
		if (next != trainer.plan) {
			shotMessage += ". Next: " + trainer.plans[next].name;
		}
		trainer.plan = next;
		saveTrainer();
	}
	if (!missed.empty() && !moreButton().empty()) {
		shotMessage += ". Hold " + moreButton() + (missed.size() == 1 ? " to train the shot you missed" : " to train the " + std::to_string(missed.size()) + " shots you missed");
		moreOffer = shotMessage;
	}
}

std::string CheckpointPlugin::resultSummary() const {
	return planTries == 0 ? "" : std::to_string(planGoals) + " of " + std::to_string(planTries) + ", " + std::to_string(planGoals * 100 / planTries) + "%";
}

// How it went: one message now, and the details on the Training tab.
void CheckpointPlugin::finishTraining() {
	planSummary = resultSummary();
	shotMessage = "Done!" + (planSummary.empty() ? " Well played" : " You made " + planSummary);
	moreOffer.clear();
	if (planTries == 0) {
		return;
	}
	result.name = playedPlan() ? playedPlan()->name : "";
	if (const auto* best = result.best()) {
		shotMessage += ". Best: " + ShotInfoStore::CleanName(best->name, 40) + ", " + std::to_string(Trainer::Result::Percent(best->goals, best->tries)) + "%";
	}
	if (!playQuick && trainer.plan < trainer.plans.size()) {
		auto& score = trainer.plans[trainer.plan].score; // Saved together with how often it was done.
		result.before = score;
		score = result.percent();
	}
	result.finish(5);
	lastResult = std::make_shared<Trainer::Result>(result);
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
			shotMessage += std::string(shotMessage.empty() ? "" : " ") + "Last try of this step" +
				(moreButton().empty() ? "" : ". Hold " + moreButton() + " for " + std::to_string(MORE_MINUTES) + " more minutes");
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
		if (loadedPreset.filename().string() != shot.preset && hasShots(shot.preset)) {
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

// The shots a step can use, from every shot pack it needs. Not for while driving.
TagShots::List CheckpointPlugin::findShots(const Trainer::Step& step) {
	flushShotInfo();
	TagShots::List found;
	const auto wanted = ShotTags::Split(step.tags);
	for (const auto& preset : getPresetFiles()) {
		const bool whole = step.uses(preset);
		if (!whole && (wanted.empty() || !step.packs.empty() || !step.preset.empty())) {
			continue;
		}
		std::vector<std::pair<std::uint64_t, ShotInfo>> shots;
		if (whole) { // Shots without scores or names aren't in the small text file.
			const auto* ready = preset == loadedPreset.filename().string() ? nullptr : readyPreset(preset);
			const auto& states = ready ? ready->shots.shots : checkpoints;
			const auto& info = ready ? ready->shots.info : shotInfo;
			if (ready || preset == loadedPreset.filename().string()) {
				for (size_t i = 0; i < states.size() && i < info.size(); i++) {
					shots.emplace_back(ShotInfoStore::Fingerprint(states[i]), info[i]);
				}
			}
		} else {
			shots = ShotInfoStore::ReadAll(getPresetPath(preset));
		}
		std::set<std::uint64_t> exact;
		for (const auto& shot : shots) {
			if (shot.second.vary == 0) {
				exact.insert(shot.first);
			}
		}
		const std::string packName = QuickTraining::PackName(preset), block = presetBlock(preset);
		for (size_t i = 0; i < shots.size(); i++) {
			const auto& info = shots[i].second;
			if ((!variedShots || step.vary == 0) && info.vary > 0 && exact.count(shots[i].first) > 0) {
				continue; // A varied copy, and those are off.
			}
			const int skills = info.skip ? 0 : Skills::Of(ShotTags::Split(info.tags), packName, block);
			if (!info.skip && (wanted.empty() || (!info.tags.empty() && TagShots::Match(ShotTags::Split(info.tags), wanted, step.all))) &&
				(step.cap >= 2 || TagShots::Level(info.tags, preset) <= step.cap) &&
				(step.skills == 0 || (skills & step.skills) != 0)) {
				found.add({preset, shots[i].first, i, (skills & Skills::NeedBothSides) != 0}, info);
			}
		}
	}
	return found;
}

// ---- Shot packs in memory. A training can change between them after every try, and
// reading or saving files then could make the game stutter on a slow PC.

// Reads it if needed. Null if it can't be read, or if there is nothing in it.
CheckpointPlugin::ReadyShots* CheckpointPlugin::readyPreset(const std::string& preset) {
	const auto path = getPresetPath(preset);
	std::error_code ec;
	const auto changed = std::filesystem::last_write_time(path, ec);
	const auto known = readyShots.find(preset);
	if (known != readyShots.end() && !ec && known->second.changed == changed) {
		return &known->second;
	}
	if (known != readyShots.end()) {
		readyShots.erase(known); // The file was replaced.
	}
	ReadyShots next;
	next.changed = changed;
	if (ec || !isValidPresetFile(path) || !readPresetFile(path, next.shots) || next.shots.shots.empty()) {
		return nullptr;
	}
	return &(readyShots[preset] = std::move(next));
}

bool CheckpointPlugin::hasShots(const std::string& preset) {
	return readyShots.count(preset) > 0 || countShotsInFile(getPresetPath(preset)) > 0;
}

// Before a training starts: finds the shots of every step, and reads their shot packs.
void CheckpointPlugin::prepareShots() {
	dropReadyShots();
	stepShots.clear();
	for (const auto& step : planSteps()) {
		stepShots.push_back(step.listed() ? findShots(step) : TagShots::List{});
	}
	readyStepShots();
}

// Opens every shot pack of the training that isn't in memory yet.
void CheckpointPlugin::readyStepShots() {
	std::set<std::string> needed;
	for (const auto& list : stepShots) {
		for (const auto& shot : list.shots) {
			needed.insert(shot.preset);
		}
	}
	for (const auto& step : planSteps()) {
		if (!step.preset.empty()) {
			needed.insert(step.preset);
		}
	}
	for (const auto& preset : needed) {
		if (preset != loadedPreset.filename().string()) {
			readyPreset(preset);
		}
	}
}

// Instead of saving the scores of the open shot pack: another one is about to open.
void CheckpointPlugin::keepShotsReady() {
	const auto preset = loadedPreset.filename().string();
	std::error_code ec;
	const auto changed = std::filesystem::last_write_time(loadedPreset, ec);
	if (preset.empty() || ec || checkpoints.empty()) {
		flushShotInfo();
		return;
	}
	auto& ready = readyShots[preset];
	ready.shots = {std::move(checkpoints), std::move(checkpointDodge), std::move(locks), std::move(shotInfo)};
	ready.changed = changed;
	ready.unsaved = infoChanged;
	infoChanged = false;
}

void CheckpointPlugin::saveReadyShots() {
	for (auto& ready : readyShots) {
		if (ready.second.unsaved && !ShotInfoStore::Save(getPresetPath(ready.first), ready.second.shots.shots, ready.second.shots.info)) {
			cvarManager->log("Freeplay Checkpoint Trainer: could not save shot names and scores");
		}
		ready.second.unsaved = false;
	}
}

// Before anything that changes files.
void CheckpointPlugin::dropReadyShots() {
	saveReadyShots();
	readyShots.clear();
}

// Selects the current shot of the list, also in another preset. False if there are none left.
bool CheckpointPlugin::goToTagShot() {
	besideList = false;
	while (!tagShots.empty()) {
		const auto shot = tagShots.shots[tagShots.at];
		if (loadedPreset.filename().string() != shot.preset && hasShots(shot.preset)) {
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
	const bool next = tagShots.fresh || triesAtShot >= std::max(std::max(step.tries, triesEachSide() * 2), triesPerShot) || learnedShot;
	if (next && (step.mode != Practice::SameShot || tagShots.fresh || learnedShot)) {
		const auto mode = step.mode == Practice::SameShot ? Practice::InOrder : static_cast<Practice::Mode>(step.mode);
		tagShots.next(mode, rand() / (RAND_MAX + 1.0), planMastery());
		triesAtShot = 0;
	} else if (besideList && curCheckpoint < checkpoints.size()) {
		return true;
	}
	const int tries = triesAtShot;
	const bool found = goToTagShot();
	triesAtShot = tries; // Switching presets starts counting again.
	return found;
}

// After going one shot left or right in the shot pack. That can also be to a shot this step
// isn't about: it stays for the tries it gets, and then the step picks from its own again.
void CheckpointPlugin::followStep() {
	if (!playingList() || curCheckpoint >= checkpoints.size()) {
		return;
	}
	const auto key = ShotInfoStore::Fingerprint(checkpoints[curCheckpoint]);
	const std::string preset = loadedPreset.filename().string();
	const auto same = std::find_if(tagShots.shots.begin(), tagShots.shots.end(),
		[&](const TagShots::Shot& shot) { return shot.key == key && shot.preset == preset; });
	besideList = same == tagShots.shots.end();
	if (!besideList) {
		tagShots.at = static_cast<size_t>(same - tagShots.shots.begin());
	}
}

bool CheckpointPlugin::startPlan() {
	if (!canStartPlan()) {
		return false;
	}
	finishAttempt();
	planTries = planGoals = planPacks = 0;
	result = {};
	moreOffer.clear();
	findMoreKeys();
	planNotice.clear();
	preparing = true;
	prepareShots();
	const bool started = beginStep(0);
	preparing = false;
	if (!started) {
		const auto& steps = planSteps();
		const bool onlyMissed = !steps.empty() && std::all_of(steps.begin(), steps.end(),
			[](const Trainer::Step& s) { return s.finisher(); });
		const bool onlyTags = !steps.empty() && std::all_of(steps.begin(), steps.end(),
			[](const Trainer::Step& s) { return s.tagged() && s.packs.empty(); });
		const bool narrow = std::any_of(steps.begin(), steps.end(),
			[](const Trainer::Step& s) { return s.listed() && (s.tagged() || s.cap < 2); });
		report(onlyTags ? "no shots have those tags yet. Add tags on the Shots tab first" : narrow ? "no shots fit. Pick more shot packs, fewer tags or a higher difficulty" : onlyMissed ? "you have no missed shots to fix yet. Play some first" : "the plan needs a shot pack with shots in it, or a training pack");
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
			saveReadyShots();
			report("stopped the training");
			return;
		}
		playQuick = false;
		trainer.quick.last = false;
		if (startPlan()) {
			report(planTrip.active() ? "the practice plan is on. Taking you there now" : "the practice plan is on. Close this menu and drive");
		}
	});
}

// Plays a plan that isn't saved. Only remembers the choices of a quick training.
bool CheckpointPlugin::startQuick(const Trainer::Quick& quick, const Trainer::Plan& plan) {
	planRun.stop();
	quickPlan = plan;
	cleanPlan(quickPlan);
	playQuick = true;
	if (quick.type >= 0) {
		trainer.quick = quick;
		trainer.quick.last = true;
		saveTrainer();
	}
	return startPlan();
}

void CheckpointPlugin::menuStartQuick(const Trainer::Quick& quick, const Trainer::Plan& plan) {
	runMenuAction([this, quick, plan] {
		if (startQuick(quick, plan)) {
			report(planTrip.active() ? "your training is on. Taking you there now" : "your training is on. Close this menu and drive");
		}
	});
}

// Only the shots that were missed since the game was opened. Isn't saved, like a quick training.
void CheckpointPlugin::startMissed() {
	Trainer::Plan plan;
	plan.name = "Shots you missed";
	plan.steps.push_back({"", Practice::InOrder, MORE_MINUTES});
	menuStartQuick({}, plan);
}

// How many shots of each kind the choices give.
QuickTraining::Counts CheckpointPlugin::countQuick(const Trainer::Quick& quick) {
	Trainer::Step step;
	step.packs = quick.packs;
	step.tags = quick.tags;
	step.cap = quick.cap;
	QuickTraining::Counts counts;
	counts.turn = ShotInfo::Today();
	const auto found = findShots(step);
	for (size_t i = 0; i < found.shots.size(); i++) {
		const auto& info = found.info[i];
		const auto& preset = found.shots[i].preset;
		counts.add(Practice::KindOf(info.tries, info.recentGoals()),
			Skills::Of(ShotTags::Split(info.tags), QuickTraining::PackName(preset), presetBlock(preset)), TagShots::Level(info.tags, preset));
	}
	return counts;
}

void CheckpointPlugin::menuSkipStep() {
	runMenuAction([this] { skipStep(); });
}

void CheckpointPlugin::menuSetPlans(const std::vector<Trainer::Plan>& plans, size_t current) {
	runMenuAction([this, plans, current] {
		planRun.stop(); // The steps may have moved.
		playQuick = false;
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
	const auto follow = [&](std::vector<std::string>& packs) {
		const auto at = std::find(packs.begin(), packs.end(), from);
		if (at == packs.end()) {
			return false;
		}
		changed = true;
		if (to.empty()) {
			packs.erase(at);
		} else {
			*at = to;
		}
		return true;
	};
	follow(trainer.quick.packs);
	const auto update = [&](Trainer::Plan& plan) {
		auto& steps = plan.steps;
		for (auto it = steps.begin(); it != steps.end();) {
			bool gone = false;
			if (follow(it->packs)) {
				gone = it->packs.empty();
				it->tidy();
			} else if (it->preset == from) {
				changed = true;
				it->preset = to;
				gone = to.empty();
			}
			if (gone) {
				planRun.stop();
			}
			it = gone ? steps.erase(it) : it + 1;
		}
	};
	for (auto& plan : trainer.plans) {
		update(plan);
	}
	update(quickPlan);
	for (auto& list : stepShots) {
		for (auto& shot : list.shots) {
			shot.preset = shot.preset == from && !to.empty() ? to : shot.preset;
		}
	}
	for (auto& shot : tagShots.shots) {
		shot.preset = shot.preset == from && !to.empty() ? to : shot.preset;
	}
	if (changed) {
		saveTrainer();
	}
}

// ---- Resetting progress. Names, notes, tags and the shots themselves stay.

void CheckpointPlugin::forgetScores(const ShotInfoStore::ScoreBackup& reset) {
	for (const auto& shot : reset.shots) {
		for (auto& list : stepShots) {
			for (size_t i = 0; i < list.shots.size(); i++) {
				if (list.shots[i].preset == reset.preset && list.shots[i].key == shot.first) {
					list.info[i].clearScores();
				}
			}
		}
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
			lastResult.reset();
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

// Every shot in every shot pack, for choosing what to train. Reads only the small text
// files that changed, and never the shots themselves.
void CheckpointPlugin::menuListShots() {
	runMenuAction([this] {
		flushShotInfo();
		auto list = std::make_shared<std::vector<SettingsMenuListed>>();
		const auto settled = std::filesystem::file_time_type::clock::now() - std::chrono::seconds(2); // See getPresetFiles().
		for (const auto& preset : getPresetFiles()) {
			const auto path = getPresetPath(preset);
			std::error_code ec, none;
			const auto changed = std::filesystem::last_write_time(path, ec);
			const auto scored = std::filesystem::last_write_time(ShotInfoStore::SidecarPath(path), none); // There may be none.
			auto& known = listedShots[preset];
			if (known.changed != changed || known.scored != scored || changed >= settled || (!none && scored >= settled)) {
				known = {changed, scored, {}};
				const auto shots = ShotInfoStore::ReadAll(path);
				std::set<std::uint64_t> exact;
				for (const auto& shot : shots) {
					if (shot.second.vary == 0) {
						exact.insert(shot.first);
					}
				}
				for (const auto& shot : shots) {
					const auto& info = shot.second;
					if (!info.skip && (info.vary == 0 || exact.count(shot.first) == 0)) { // Without varied copies, like everywhere else.
						known.shots.push_back({preset, ShotTags::Split(info.tags), Practice::KindOf(info.tries, info.recentGoals()),
							info.recentGoals(), Practice::Rested(info)});
					}
				}
				const int count = countShotsInFile(path);
				for (int i = static_cast<int>(shots.size()); i < count; i++) { // No names or scores yet.
					known.shots.push_back({preset, {}, Practice::NewShots});
				}
			}
			for (auto& shot : known.shots) { // Its shot pack can be in another block now.
				shot.skills = Skills::Of(shot.tags, QuickTraining::PackName(preset), presetBlock(preset));
			}
			list->insert(list->end(), known.shots.begin(), known.shots.end());
		}
		std::lock_guard<std::mutex> lock(menuMutex);
		sharedMenuState.listed = list;
	});
}
