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

// A small menu for the controller. Pressing the freeze button while frozen
// opens it. It reuses the buttons that work on shots, so nothing new to set up.

Variation::Settings CheckpointPlugin::variationSettings() {
	Variation::Settings now;
	for (size_t i = 0; i < now.size(); i++) {
		now[i] = cvarManager->getCvar(Variation::NAMES[i]).getStringValue();
	}
	return now;
}

void CheckpointPlugin::openQuickMenu() {
	quickMenu.open = true;
	seen.menu++;
	packMenuUsed = packMenuUsed || gameWrapper->IsInCustomTraining(); // Its buttons may also change the shot of the pack.
	quickMenu.editing = false;
	quickMenu.training = false;
	quickMenu.sure = false;
	quickMenu.row = 0;
	quickMenu.hints = quickMenuHints();
	quickMenu.browse = rewindState.atCheckpoint;
	rewindState.deletion.cancel();
	const auto variation = variationSettings();
	quickMenu.variation = Variation::Find(variation);
	if (quickMenu.variation == Variation::Custom) {
		quickMenu.custom = variation;
	}
	// Read once, not every frame.
	quickMenu.presets = getPresetFiles();
	quickMenu.inBlock.clear();
	quickMenu.blocks.clear();
	for (const auto& preset : quickMenu.presets) {
		const std::string block = presetBlock(preset);
		if (PresetBlocks::Rank(quickMenu.blocks, block) == quickMenu.blocks.size()) {
			quickMenu.blocks.push_back(block);
		}
	}
	if (quickMenu.blocks.size() == 1 && quickMenu.blocks.front().empty()) {
		quickMenu.blocks.clear();
	}
	if (quickMenu.blocks.empty()) { // Without blocks, favorites go first, like in the list. A block keeps its order.
		const std::string favorites = "|" + cvarManager->getCvar("cpt_favorites").getStringValue() + "|";
		std::stable_partition(quickMenu.presets.begin(), quickMenu.presets.end(), [&favorites](const std::string& preset) {
			return favorites.find("|" + preset + "|") != std::string::npos;
		});
	}
}

// Where the shot pack is among those of its block. Only looks them up when the shot pack changes.
size_t CheckpointPlugin::placeInBlock() {
	const std::string preset = loadedPreset.filename().string();
	if (quickMenu.inBlock.empty() || quickMenu.inBlockOf != preset) {
		const std::string block = presetBlock(preset);
		quickMenu.inBlockOf = preset;
		quickMenu.inBlock.clear();
		for (const auto& other : quickMenu.presets) {
			if (PresetBlocks::Same(presetBlock(other), block)) {
				quickMenu.inBlock.push_back(other);
			}
		}
	}
	return static_cast<size_t>(std::find(quickMenu.inBlock.begin(), quickMenu.inBlock.end(), preset) - quickMenu.inBlock.begin());
}

// Before showing the shots of another preset: remembers the moment the player froze.
void CheckpointPlugin::keepMoment() {
	if (rewindState.atCheckpoint || quickMenu.browse) {
		return; // A saved shot, or already looking around.
	}
	quickMenu.momentDodge = rewindState.justDeletedCheckpoint ? selectedCheckpointDodge : DodgeHistoryState{};
	quickMenu.moment = stateToSave(quickMenu.momentDodge);
	quickMenu.away = true;
	quickMenu.browse = true;
}

// The preset stays selected, so the moment can be saved there.
void CheckpointPlugin::backToMoment() {
	quickMenu.away = false;
	quickMenu.browse = false;
	quickCheckpoint = quickMenu.moment;
	quickCheckpointDodge = quickMenu.momentDodge;
	hasQuickCheckpoint = true;
	loadLatestCheckpoint();
}

// The player's own buttons. Leaves out what has no button.
std::vector<std::string> CheckpointPlugin::quickMenuHints() {
	const auto pair = [this](const char* first, const char* second) {
		const std::string a = boundKey(first), b = boundKey(second);
		if (a.empty() && b.empty()) {
			return std::string();
		}
		return a.empty() || b.empty() || a == b ? friendlyKey(a.empty() ? b : a) : friendlyKey(a) + " and " + friendlyKey(b);
	};
	std::vector<std::string> hints;
	const auto add = [&hints](const std::string& keys, const char* what) {
		if (!keys.empty()) {
			hints.push_back(keys + ": " + what);
		}
	};
	add(pair("cpt_mirror_state", "cpt_do_checkpoint"), "choose");
	add(pair("cpt_prev_checkpoint", "cpt_next_checkpoint"), "change");
	add(pair("cpt_freeze", "cpt_freeze"), "close");
	hints.push_back("Drive to play");
	return hints;
}

std::vector<CheckpointPlugin::QuickMenuRow> CheckpointPlugin::quickMenuRows() {
	// A list stops at its ends, or goes around if the player likes that better.
	const auto list = [this](QuickMenuItem item, const char* label, const std::string& value, bool less, bool more) {
		const bool around = !menuEnds && (less || more);
		return QuickMenuRow{item, label, value, less || around, more || around};
	};
	static const char* modes[] = {"Same shot again", "Next one in the pack", "Random", "Ones I miss more often"};
	std::vector<QuickMenuRow> rows;
	if (quickMenu.editing) {
		const bool changed = editingShot();
		static const char* things[] = {"Ball", "Car", "Both"};
		const BallNudge::Steps moved = changed ? shotChange.moved.of[quickMenu.move] : BallNudge::Steps{};
		rows.push_back({QuickMenuItem::Back, "Back", "Quick menu"});
		rows.push_back(list(QuickMenuItem::Move, "Move", things[quickMenu.move], quickMenu.move > 0, quickMenu.move < 2));
		rows.push_back({QuickMenuItem::MoveRight, "Left / right", BallNudge::Offset(static_cast<float>(moved.right), "left", "right")});
		rows.push_back({QuickMenuItem::MoveAway, "Back / forward", BallNudge::Offset(static_cast<float>(moved.away), "back", "forward")});
		rows.push_back({QuickMenuItem::MoveUp, "Down / up", BallNudge::Offset(moved.up, "down", "up")});
		rows.push_back({QuickMenuItem::Turn, "Turn left / right", BallNudge::Angle(changed ? shotChange.turned.of[quickMenu.move] : 0)});
		const int speed = BallNudge::Speed(latest.ball.velocity), boost = static_cast<int>(std::lround(latest.car.boostAmount * 100));
		rows.push_back({QuickMenuItem::BallSpeed, "Ball speed", std::to_string(speed) + " km/h", speed > 0, speed < BallNudge::MaxSpeed});
		rows.push_back({QuickMenuItem::Boost, "Boost", std::to_string(boost), boost > 0, boost < 100});
		rows.push_back({QuickMenuItem::Flip, "Flip", latest.car.hasDodge ? "Yes" : "No"});
		rows.push_back({QuickMenuItem::SwapSides, "Mirror", changed && shotChange.mirrored ? "Yes" : "No"});
		const size_t rated = ratedShot();
		if (rated < checkpoints.size()) {
			const int level = ShotTags::DifficultyOf(ShotTags::Split(shotInfo[rated].tags));
			rows.push_back(list(QuickMenuItem::Difficulty, "Difficulty", level < 0 ? "Not set" : ShotTags::Difficulty[level], level >= 0, level < 2));
		}
		const size_t shot = editedShot();
		shotNumber(shot); // Also counts them.
		if (changed && shot < checkpoints.size()) {
			rows.push_back({QuickMenuItem::SaveEdit, "Save changes", "Shot " + shotNumber(shot)});
		}
		rows.push_back({QuickMenuItem::SaveNew, "Save as new shot", "Shot " + std::to_string(shotTotal + 1)});
		if (changed) {
			rows.push_back({QuickMenuItem::UndoEdit, "Undo changes", "All"});
		}
		return rows;
	}
	if (quickMenu.training) {
		const bool plan = quickMenu.what >= QuickTraining::TYPES;
		const auto& counts = quickMenu.counts;
		const bool several = quickMenu.what < 0; // The ones picked together in the settings.
		const int shots = quickMenu.what == QuickTraining::New ? counts.fresh : quickMenu.what == QuickTraining::Inconsistent ? counts.inconsistent :
			quickMenu.what == QuickTraining::Focus ? counts.skill[QuickTraining::FocusOn(quickTraining(), counts)] : counts.all();
		rows.push_back({QuickMenuItem::Back, "Back", "Quick menu"});
		rows.push_back({QuickMenuItem::TrainKind, "Training plan", plan ? "My plans" : "Quick training"});
		const auto kinds = trainingKinds();
		const bool known = std::find(kinds.begin(), kinds.end(), quickMenu.what) != kinds.end();
		rows.push_back(list(QuickMenuItem::TrainWhat, plan ? "Plan" : "What", plan ? trainer.plans[quickMenu.what - QuickTraining::TYPES].name :
			several ? QuickTraining::Make(trainer.quick, counts).name :
			QuickTraining::Name(quickMenu.what) + std::string(" (") + std::to_string(shots) + ")",
			!known || quickMenu.what != kinds.front(), !known || quickMenu.what != kinds.back()));
		if (!plan && QuickTraining::Has(QuickTraining::Types(quickTraining()), QuickTraining::Focus)) {
			const int skill = QuickTraining::FocusOn(quickTraining(), counts);
			rows.push_back(list(QuickMenuItem::TrainSkill, "Skill", skill == Skills::None ? "No shots for this" : Skills::Name(skill), nextSkill(-1) > 0, nextSkill(1) > 0));
		}
		if (!plan) {
			static const char* from[] = {"Your last choice", "This shot pack", "My favorites", "All shot packs"};
			rows.push_back(list(QuickMenuItem::TrainShots, "Shots", from[quickMenu.from], nextSource(-1) >= 0, nextSource(1) >= 0));
			static const char* caps[] = {"Easy only", "Up to medium", "Up to hard"};
			rows.push_back(list(QuickMenuItem::TrainLevel, "Difficulty", caps[quickMenu.cap], quickMenu.cap > 0, quickMenu.cap < 2));
			rows.push_back(list(QuickMenuItem::TrainMinutes, "Minutes", std::to_string(quickMenu.minutes), nextMinutes(-1) > 0, nextMinutes(1) > 0));
		}
		rows.push_back({QuickMenuItem::TrainStart, "Start", plan || QuickTraining::CanStart(quickTraining(), counts) ? "Go" :
			counts.all() == 0 ? "No shots here" : quickMenu.what == QuickTraining::Focus ? "Give your shots tags first" : "None yet, train new shots first"});
		return rows;
	}
	const bool training = gameWrapper->IsInCustomTraining();
	const auto addPlan = [&] {
		if (planRun.running() && planRun.step() < planSteps().size()) {
			rows.push_back({QuickMenuItem::SkipStep, "Skip this step", "Step " + std::to_string(planRun.step() + 1) + " of " +
				std::to_string(planSteps().size())});
			rows.push_back({QuickMenuItem::Plan, playQuick ? "Training" : "Practice plan", quickMenu.sure ? "Press again to stop" : "Stop"});
		} else if (planRun.paused()) {
			rows.push_back({QuickMenuItem::Plan, playQuick ? "Training" : "Practice plan", quickMenu.sure ? "Press again to continue" : "Paused, continue"});
		} else {
			rows.push_back({QuickMenuItem::Training, "Training", "Open"});
		}
		if (training) {
			rows.push_back({QuickMenuItem::ToFreeplay, "Back to Freeplay", "Go"});
		}
	};
	if (training && !trainingCheckpoints) { // Nothing about saved shots, they are off here.
		addPlan();
		return rows;
	}
	if (quickMenu.blocks.size() > 1) {
		const std::string block = presetBlock(loadedPreset.filename().string());
		rows.push_back(list(QuickMenuItem::Block, "Block", block.empty() ? "Other shot packs" : block,
			!PresetBlocks::Same(quickMenu.blocks.front(), block), !PresetBlocks::Same(quickMenu.blocks.back(), block)));
	}
	const size_t place = placeInBlock();
	rows.push_back(list(QuickMenuItem::Preset, "Shot pack", loadedPreset.stem().string(), place > 0, place + 1 < quickMenu.inBlock.size() || (place == quickMenu.inBlock.size() && place > 0)));
	if (quickMenu.away) {
		rows.push_back({QuickMenuItem::Moment, "Your frozen moment", "Go back"});
	}
	if (!planRun.running() || playingPack()) {
		rows.push_back(list(QuickMenuItem::NextShot, "Next shot", modes[currentPracticeMode()],
			currentPracticeMode() > 0, currentPracticeMode() < 3));
	}
	if (currentPracticeMode() != Practice::SameShot) {
		rows.push_back({QuickMenuItem::Tries, "Tries per shot", std::to_string(triesPerShot), triesPerShot > 1, triesPerShot < 20});
	}
	if (std::any_of(shotInfo.begin(), shotInfo.end(), [](const ShotInfo& shot) { return shot.vary > 0; })) {
		rows.push_back({QuickMenuItem::Varied, "Varied shots", variedShots ? "On" : "Off"});
	}
	static const char* amounts[] = {"Off", "Small", "Medium", "Large", "Custom"};
	rows.push_back({QuickMenuItem::Mirror, "Random mirroring", mirrorsLoads() ? "On" : "Off"});
	const int amount = stepVary() >= 0 ? stepVary() : static_cast<int>(quickMenu.variation);
	rows.push_back(list(QuickMenuItem::Variation, "Training variance", amounts[amount], amount > 0,
		amount < (stepVary() >= 0 || quickMenu.custom[0].empty() ? 3 : 4)));
	rows.push_back({QuickMenuItem::AfterGoal, "After a goal or save", resetOnGoal ? "Load next try" : "Keep playing"});
	rows.push_back({QuickMenuItem::BallLands, "When ball lands", resetOnBallGround ? "Load next try" : "Keep playing"});
	if (rewindState.atCheckpoint && curCheckpoint < shotInfo.size() && currentPracticeMode() != Practice::SameShot) { // Otherwise nothing gets picked.
		rows.push_back({QuickMenuItem::Skip, "Skip this shot", shotInfo[curCheckpoint].skip ? "Yes" : "No"});
	}
	addPlan();
	rows.push_back({QuickMenuItem::Edit, "Edit this shot", editingShot() ? "Not saved yet" : "Open"});
	return rows;
}

void CheckpointPlugin::quickMenuMove(int by) {
	quickMenu.sure = false;
	const int count = static_cast<int>(quickMenuRows().size());
	quickMenu.row = (std::min(quickMenu.row, count - 1) + by + count) % count;
}

// The page for changing the shot. The choice stays on the same line when lines come and go.
void CheckpointPlugin::quickMenuEdit(QuickMenuItem item, int by) {
	QuickMenuItem next = item;
	switch (item) {
	case QuickMenuItem::Move: quickMenu.move = (quickMenu.move + by + 3) % 3; break;
	case QuickMenuItem::Difficulty: rateShot(by); break;
	case QuickMenuItem::MoveRight: moveShot(by, 0, 0); break;
	case QuickMenuItem::MoveAway: moveShot(0, by, 0); break;
	case QuickMenuItem::MoveUp: moveShot(0, 0, by); break;
	case QuickMenuItem::Turn: turnShot(by); break;
	case QuickMenuItem::BallSpeed: changeBallSpeed(by); break;
	case QuickMenuItem::Boost: changeShotCar(by * 10, false); break;
	case QuickMenuItem::Flip: changeShotCar(0, true); break;
	case QuickMenuItem::SwapSides: mirrorShotEdit(); break;
	case QuickMenuItem::SaveEdit: saveShotEdit(); next = QuickMenuItem::Back; break;
	case QuickMenuItem::SaveNew: saveShotEditAsNew(); next = QuickMenuItem::Back; break;
	case QuickMenuItem::UndoEdit: undoShotEdit(); next = QuickMenuItem::Back; break;
	default:
		quickMenu.editing = false;
		next = QuickMenuItem::Edit;
		break;
	}
	const auto rows = quickMenuRows();
	for (size_t i = 0; i < rows.size(); i++) {
		if (rows[i].item == next) {
			quickMenu.row = static_cast<int>(i);
		}
	}
}

std::vector<std::string> CheckpointPlugin::favoritePresets() {
	const std::string favorites = "|" + cvarManager->getCvar("cpt_favorites").getStringValue() + "|";
	std::vector<std::string> found;
	for (const auto& preset : quickMenu.presets) {
		if (favorites.find("|" + preset + "|") != std::string::npos) {
			found.push_back(preset);
		}
	}
	return found;
}

// The choices on the page for starting a training.
Trainer::Quick CheckpointPlugin::quickTraining() {
	Trainer::Quick quick;
	quick.type = quickMenu.what;
	if (quickMenu.what < 0) {
		quick.type = trainer.quick.type;
		quick.then = trainer.quick.then;
	}
	quick.minutes = quickMenu.minutes;
	quick.skill = quickMenu.skill;
	quick.cap = quickMenu.cap;
	quick.vary = trainer.quick.vary;
	quick.mirror = trainer.quick.mirror;
	if (quickMenu.from == 0) {
		quick.packs = trainer.quick.every ? quickMenu.presets : trainer.quick.packs;
		quick.tags = trainer.quick.tags;
		quick.every = trainer.quick.every;
	} else {
		quick.packs = quickMenu.from == 1 ? std::vector<std::string>{loadedPreset.filename().string()} :
			quickMenu.from == 2 ? favoritePresets() : quickMenu.presets;
	}
	return quick;
}

// Always starts with the same choices, so you know what you get without reading them.
void CheckpointPlugin::openTrainingPage() {
	quickMenu.training = true;
	quickMenu.row = 0; // On Back, like the page for changing the shot.
	quickMenu.what = QuickTraining::Full;
	quickMenu.minutes = 15;
	quickMenu.cap = 2;
	quickMenu.from = 3; // All shot packs.
	quickMenu.skill = trainer.quick.skill;
	quickMenu.counts = countQuick(quickTraining());
}

// What "What" or "Plan" can be, in order.
std::vector<int> CheckpointPlugin::trainingKinds() {
	std::vector<int> all;
	if (quickMenu.what >= QuickTraining::TYPES) {
		for (size_t i = 0; i < trainer.plans.size(); i++) {
			if (!trainer.plans[i].steps.empty()) { // Empty ones can't be played.
				all.push_back(QuickTraining::TYPES + static_cast<int>(i));
			}
		}
		return all;
	}
	all.assign(std::begin(QuickTraining::ORDER), std::end(QuickTraining::ORDER));
	if (!trainer.quick.then.empty()) {
		all.insert(all.begin(), -1);
	}
	return all;
}

// The next choice for where the shots come from, or -1 if there is none on that side.
int CheckpointPlugin::nextSource(int by) {
	for (int next = quickMenu.from + by; by != 0 && next >= 0 && next < 4; next += by) {
		if (!(next == 0 && trainer.quick.packs.empty() && trainer.quick.tags.empty()) && !(next == 2 && favoritePresets().empty())) {
			return next;
		}
	}
	if (menuEnds || by == 0) {
		return -1;
	}
	for (int next = by < 0 ? 3 : 0; next != quickMenu.from; next += by) { // From the other end.
		if (!(next == 0 && trainer.quick.packs.empty() && trainer.quick.tags.empty()) && !(next == 2 && favoritePresets().empty())) {
			return next;
		}
	}
	return -1;
}

// The next skill that has shots, or 0 if there is none on that side.
int CheckpointPlugin::nextSkill(int by) {
	const int now = QuickTraining::FocusOn(quickTraining(), quickMenu.counts);
	for (int skill = now + by; now > 0 && skill != now; skill += by) {
		if (skill < 1 || skill >= Skills::Count) {
			if (menuEnds) {
				return 0;
			}
			skill = skill < 1 ? Skills::Count : 0; // From the other end.
			continue;
		}
		if (quickMenu.counts.skill[skill] > 0) {
			return skill;
		}
	}
	return 0;
}

// The next minutes that are enough for this training, or 0 if there are none on that side.
int CheckpointPlugin::nextMinutes(int by) {
	int found = 0, first = 0, last = 0;
	const auto types = QuickTraining::Types(quickTraining());
	for (int minutes : QuickTraining::MINUTES) {
		if (!QuickTraining::Fits(types, minutes)) {
			continue;
		}
		first = first == 0 ? minutes : first;
		last = minutes;
		if (by < 0 ? minutes < quickMenu.minutes : minutes > quickMenu.minutes && found == 0) {
			found = minutes;
		}
	}
	return found != 0 || menuEnds ? found : by < 0 ? last : first;
}

void CheckpointPlugin::quickMenuTrain(QuickMenuItem item, int by) {
	std::vector<int> plans; // Empty ones can't be played.
	for (size_t i = 0; i < trainer.plans.size(); i++) {
		if (!trainer.plans[i].steps.empty()) {
			plans.push_back(QuickTraining::TYPES + static_cast<int>(i));
		}
	}
	const bool plan = quickMenu.what >= QuickTraining::TYPES;
	if (item == QuickMenuItem::TrainKind) {
		if (plan) {
			quickMenu.what = QuickTraining::Full;
		} else if (plans.empty()) {
			showNotice("You have no plans yet. Make one in the plugin menu, on the Training tab");
		} else {
			const int last = QuickTraining::TYPES + static_cast<int>(trainer.plan);
			quickMenu.what = std::find(plans.begin(), plans.end(), last) != plans.end() ? last : plans.front();
		}
	} else if (item == QuickMenuItem::TrainWhat) {
		const std::vector<int> all = trainingKinds();
		const int count = static_cast<int>(all.size());
		const int at = static_cast<int>(std::find(all.begin(), all.end(), quickMenu.what) - all.begin());
		quickMenu.what = all[at == count ? 0 : (at + by + count) % count];
		if (!QuickTraining::Fits(QuickTraining::Types(quickTraining()), quickMenu.minutes)) {
			quickMenu.minutes = QuickTraining::AtLeast(QuickTraining::Types(quickTraining()), quickMenu.minutes);
		}
	} else if (item == QuickMenuItem::TrainSkill) {
		const int skill = nextSkill(by);
		quickMenu.skill = skill > 0 ? skill : quickMenu.skill;
	} else if (item == QuickMenuItem::TrainShots) {
		quickMenu.from = std::max(nextSource(by), 0);
		quickMenu.counts = countQuick(quickTraining());
	} else if (item == QuickMenuItem::TrainLevel) {
		quickMenu.cap = (quickMenu.cap + by + 3) % 3;
		quickMenu.counts = countQuick(quickTraining());
	} else if (item == QuickMenuItem::TrainMinutes) {
		quickMenu.minutes = nextMinutes(by);
	} else if (item == QuickMenuItem::TrainStart) {
		bool started = false;
		if (quickMenu.what >= QuickTraining::TYPES) {
			trainer.plan = static_cast<size_t>(quickMenu.what - QuickTraining::TYPES);
			trainer.quick.last = false;
			playQuick = false;
			started = startPlan();
		} else if (QuickTraining::CanStart(quickTraining(), quickMenu.counts)) {
			auto quick = quickTraining();
			const auto plan = QuickTraining::Make(quick, quickMenu.counts);
			if (quickMenu.from != 0 && trainer.quick.type >= 0) { // The choice made in the settings stays.
				quick.packs = trainer.quick.packs;
				quick.tags = trainer.quick.tags;
				quick.every = trainer.quick.every;
			}
			started = startQuick(quick, plan);
		}
		quickMenu.open = quickMenu.open && !started;
	} else {
		quickMenu.training = false;
		const auto rows = quickMenuRows();
		for (size_t i = 0; i < rows.size(); i++) {
			quickMenu.row = rows[i].item == QuickMenuItem::Training ? static_cast<int>(i) : quickMenu.row;
		}
	}
}

void CheckpointPlugin::quickMenuChange(int by) {
	const auto rows = quickMenuRows();
	const auto& row = rows[std::min(static_cast<size_t>(quickMenu.row), rows.size() - 1)];
	const auto item = row.item;
	if (by == 0 || (by < 0 ? !row.less : !row.more)) {
		return; // The end of the list.
	}
	const bool sure = quickMenu.sure;
	quickMenu.sure = false;
	auto set = [this](const char* cvar, int value) { cvarManager->getCvar(cvar).setValue(std::to_string(value)); };
	if (quickMenu.editing) {
		quickMenuEdit(item, by);
	} else if (quickMenu.training) {
		quickMenuTrain(item, by);
	} else if (item == QuickMenuItem::Training) {
		openTrainingPage();
	} else if (item == QuickMenuItem::Edit) {
		quickMenu.editing = true;
		quickMenu.row = 0;
	} else if (item == QuickMenuItem::Preset || item == QuickMenuItem::Block) {
		std::string block = presetBlock(loadedPreset.filename().string());
		if (item == QuickMenuItem::Block) {
			const int count = static_cast<int>(quickMenu.blocks.size());
			int next = 0;
			while (next < count - 1 && !PresetBlocks::Same(quickMenu.blocks[next], block)) {
				next++;
			}
			block = quickMenu.blocks[(next + by + count) % count];
		}
		std::string next;
		if (item == QuickMenuItem::Preset) {
			const size_t place = placeInBlock();
			const size_t count = quickMenu.inBlock.size();
			next = quickMenu.inBlock[by < 0 ? (place > 0 ? place : count) - 1 : place + 1 < count ? place + 1 : 0];
		} else {
			const auto found = std::find_if(quickMenu.presets.begin(), quickMenu.presets.end(), [&](const std::string& preset) {
				return PresetBlocks::Same(presetBlock(preset), block);
			});
			next = found == quickMenu.presets.end() ? loadedPreset.filename().string() : *found;
		}
		if (next == loadedPreset.filename().string()) {
			return;
		}
		keepMoment();
		cvarManager->getCvar("cpt_filename").setValue(next);
		if (checkpoints.empty() && quickMenu.away) { // Nothing to show, but the moment can be saved here.
			backToMoment();
			return;
		}
		// Show the first shot.
		if (quickMenu.browse && !rewindState.atCheckpoint && !checkpoints.empty() && enabledLoads()) {
			hasQuickCheckpoint = false;
			loadCurCheckpoint();
		}
	} else if (item == QuickMenuItem::Moment) {
		backToMoment();
		quickMenu.row--; // This line is gone. Stay on the shot pack.
	} else if (item == QuickMenuItem::NextShot) {
		const int mode = (currentPracticeMode() + by + 4) % 4;
		cvarManager->getCvar("cpt_randomize_loads").setValue("0"); // Replaced by the practice mode.
		cvarManager->getCvar("cpt_next_instead_of_reset").setValue("0");
		set("cpt_practice_mode", mode);
	} else if (item == QuickMenuItem::Varied) {
		set("cpt_varied_shots", variedShots ? 0 : 1);
	} else if (item == QuickMenuItem::Tries) {
		set("cpt_tries_per_shot", std::min(std::max(triesPerShot + by, 1), 20));
	} else if (item == QuickMenuItem::Skip) {
		shotInfo[curCheckpoint].skip = !shotInfo[curCheckpoint].skip;
		infoRevision++;
		infoChanged = true;
	} else if (item == QuickMenuItem::Mirror) {
		auto* step = playedStep();
		if (step && !step->pack() && step->mirror >= 0) {
			step->mirror = mirrorsLoads() ? 0 : 1; // Only this step.
			saveTrainer();
		} else {
			set("cpt_mirror_loads", !mirrorLoads);
		}
	} else if (item == QuickMenuItem::AfterGoal) {
		set("cpt_reset_on_goal", !resetOnGoal);
	} else if (item == QuickMenuItem::BallLands) {
		set("cpt_reset_on_ball_ground", !resetOnBallGround);
	} else if (item == QuickMenuItem::Variation && stepVary() >= 0) {
		auto* step = playedStep();
		step->vary = (step->vary + by + 4) % 4; // Only this step too.
		saveTrainer();
	} else if (item == QuickMenuItem::Variation) {
		const int count = quickMenu.custom[0].empty() ? 4 : 5;
		quickMenu.variation = static_cast<Variation::Amount>((quickMenu.variation + by + count) % count);
		if (quickMenu.variation == Variation::Off) {
			set("cpt_variance_tot", 0);
			return;
		}
		const auto next = quickMenu.variation == Variation::Custom ? quickMenu.custom : Variation::Of(quickMenu.variation);
		for (size_t i = 0; i < next.size(); i++) {
			cvarManager->getCvar(Variation::NAMES[i]).setValue(next[i]);
		}
	} else if (item == QuickMenuItem::SkipStep) {
		quickMenu.open = false;
		skipStep();
	} else if (item == QuickMenuItem::ToFreeplay) {
		quickMenu.open = false;
		openFreeplay(); // A plan that is on gets paused.
	} else if (!sure) { // The plan can take you to another place, so it asks first.
		quickMenu.sure = true;
	} else if (planRun.running()) {
		planRun.stop();
		saveReadyShots();
	} else if (resumePlan()) {
		quickMenu.open = false;
	}
}

void CheckpointPlugin::renderQuickMenu(CanvasWrapper canvas) {
	const auto rows = quickMenuRows();
	const int selected = std::min(quickMenu.row, static_cast<int>(rows.size()) - 1);
	const Vector2 screen = canvas.GetSize();
	const float scale = 1.9f * screen.Y / 1080.0f;
	const int line = static_cast<int>(19 * scale);
	const int pad = static_cast<int>(8 * scale);
	Vector2 corner = { static_cast<int>(screen.X * 0.04f), static_cast<int>(screen.Y * 0.28f) };
	int column = static_cast<int>(130 * scale);
	for (const auto& row : rows) { // So a long name never runs into its value.
		column = std::max(column, static_cast<int>(canvas.GetStringSize(row.label, scale, scale).X + 10 * scale));
	}
	const auto& hints = quickMenu.hints; // The edit page works the same way.
	std::string title = quickMenu.editing ? "Edit this shot" : quickMenu.training ? "Training" : "Quick menu";
	const auto& car = latest.car.actorState;
	if (quickMenu.editing && editingShot() && BallNudge::InsideCar(latest.ball.location, car.location, car.rotation.Pitch * CONST_UnrRotToRad,
			car.rotation.Yaw * CONST_UnrRotToRad, car.rotation.Roll * CONST_UnrRotToRad)) {
		title += ": the ball is inside the car";
	}
	float width = std::max(330 * scale, canvas.GetStringSize(title, scale, scale).X + 2 * pad);
	for (const auto& row : rows) {
		width = std::max(width, column + canvas.GetStringSize("< " + row.value + " >", scale, scale).X + 2 * pad);
	}
	for (const auto& hint : hints) {
		width = std::max(width, canvas.GetStringSize(hint, scale * 0.7f, scale * 0.7f).X + 2 * pad);
	}
	const int lines = static_cast<int>(rows.size()) + 1;
	const int height = lines * line + static_cast<int>(hints.size()) * line * 7 / 10 + 3 * pad;
	if (panelCovers(corner.X, corner.Y, static_cast<int>(width), height)) {
		corner.Y = std::max(0, panel.y - height - pad); // A long menu starts higher.
	}
	canvas.SetColor(0, 0, 0, '\xbe');
	canvas.SetPosition(corner);
	canvas.FillBox(Vector2{ static_cast<int>(width), height });
	int y = corner.Y + pad;
	const auto text = [&](int x, const std::string& s, float size) {
		canvas.SetPosition(Vector2{ x, y });
		canvas.DrawString(s, size, size);
	};
	canvas.SetColor('\x73', '\xbe', '\xff', '\xff');
	text(corner.X + pad, title, scale);
	y += line;
	for (int i = 0; i < static_cast<int>(rows.size()); i++) {
		if (i == selected) {
			canvas.SetColor('\x28', '\x50', '\x82', '\xc8');
			canvas.SetPosition(Vector2{ corner.X, y });
			canvas.FillBox(Vector2{ static_cast<int>(width), line });
		}
		canvas.SetColor('\xff', '\xff', '\xff', i == selected ? '\xff' : '\xb4');
		text(corner.X + pad, rows[i].label, scale);
		text(corner.X + pad + column, i != selected ? rows[i].value : (rows[i].less ? "< " : "") + rows[i].value + (rows[i].more ? " >" : ""), scale);
		y += line;
	}
	y += pad;
	canvas.SetColor('\xc8', '\xc8', '\xc8', '\xc8');
	for (const auto& hint : hints) {
		text(corner.X + pad, hint, scale * 0.7f);
		y += line * 7 / 10;
	}
}
