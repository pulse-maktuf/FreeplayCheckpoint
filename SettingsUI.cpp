/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include "ShotTwins.h"
#include <cctype>
#include <cmath>
#include <sstream>

// Connects SettingsMenu to the plugin. BakkesMod draws the menu on the render
// thread, so every change runs on the game thread through runMenuAction().

void CheckpointPlugin::RenderSettings() {
	const double now = ImGui::GetTime();
	if (now - lastMenuRefresh > 0.5 || now < lastMenuRefresh) {
		lastMenuRefresh = now;
		runMenuAction([] {});
	}
	settingsMenu.Render(*this);
}

void CheckpointPlugin::SetImGuiContext(uintptr_t ctx) {
	ImGui::SetCurrentContext(reinterpret_cast<ImGuiContext*>(ctx));
}

std::string CheckpointPlugin::GetPluginName() {
	return "Freeplay Checkpoint Trainer";
}

void CheckpointPlugin::runMenuAction(std::function<void()> action) {
	gameWrapper->Execute([this, action](GameWrapper*) {
		try {
			if (!readyShots.empty()) { // The files may change now.
				dropReadyShots();
			}
			action();
			refreshMenuState();
		} catch (const std::exception& e) {
			// For example, a file name that Windows can't convert.
			report(std::string("something went wrong: ") + e.what());
		}
	});
}

static SettingsMenuShot describeShot(const GameState& state, bool locked, const ShotInfo& info) {
	const Vector& ball = state.ball.location;
	const Vector& v = state.ball.velocity;
	SettingsMenuShot shot;
	shot.ball = ball.Z < 150 ? "On the ground" : ball.Z < 700 ? "Low" : "High";
	shot.ball += ball.Y > 1700 ? ", orange side" : ball.Y < -1700 ? ", blue side" : ", midfield";
	shot.ballSpeed = static_cast<int>(std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z) * 0.036f + 0.5f);
	shot.boost = static_cast<int>(state.car.boostAmount * 100.0f + 0.5f);
	shot.flip = state.car.hasDodge;
	if (shot.flip && state.car.lastJumped != -1) {
		shot.flipSeconds = std::max(MAX_DODGE_TIME - state.car.lastJumped, 0.0f);
	}
	shot.locked = locked;
	shot.name = info.name;
	shot.tries = info.tries;
	shot.goals = info.goals;
	shot.recentGoals = info.recentGoals();
	shot.note = info.note;
	shot.tags = info.tags;
	shot.skipped = info.skip;
	shot.save = info.save;
	shot.vary = info.vary;
	shot.bestSeconds = info.bestSeconds;
	shot.bestSpeed = info.bestSpeed;
	shot.bestStreak = info.bestStreak;
	const Vector& car = state.car.actorState.location;
	shot.ballAt[0] = ball.X; shot.ballAt[1] = ball.Y; shot.ballAt[2] = ball.Z;
	shot.ballMoves[0] = v.X; shot.ballMoves[1] = v.Y; shot.ballMoves[2] = v.Z;
	shot.carAt[0] = car.X; shot.carAt[1] = car.Y; shot.carAt[2] = car.Z;
	shot.carYaw = state.car.actorState.rotation.Yaw * CONST_UnrRotToRad;
	return shot;
}

void CheckpointPlugin::refreshMenuState() {
	SettingsMenuState next;
	next.presets = getPresetFiles();
	readBlockOrder();
	if (!presetBlocks.empty() || !keptBlocks.empty()) {
		for (const auto& preset : next.presets) {
			next.presetBlocks.push_back(presetBlock(preset));
			const auto& block = next.presetBlocks.back();
			if (!block.empty() && (next.blocks.empty() || !PresetBlocks::Same(next.blocks.back(), block))) {
				next.blocks.push_back(block); // They come sorted.
			}
		}
		next.blocks = PresetBlocks::All(next.blocks, keptBlocks, blockOrder);
	}
	readTags();
	next.tags = knownTags;
	next.tagUndo = deletedTag.tag;
	next.currentPreset = cvarManager->getCvar("cpt_filename").getStringValue();
	next.shotCount = static_cast<int>(checkpoints.size());
	next.shotsRevision = shotsRevision;
	next.shotOnScreen = rewindMode && rewindState.atCheckpoint ? static_cast<int>(curCheckpoint) : -1;
	next.seen = seen;
	next.canUndoDelete = deletedShots.revision == shotsRevision;
	if (sharedMenuState.shots && sharedMenuState.shotsRevision == shotsRevision && menuInfoRevision == infoRevision) { // Only written on this thread.
		next.shots = sharedMenuState.shots;
	} else {
		auto shots = std::make_shared<std::vector<SettingsMenuShot>>();
		for (size_t i = 0; i < checkpoints.size(); i++) {
			shots->push_back(describeShot(checkpoints[i], i < locks.size() && locks[i],
				i < shotInfo.size() ? shotInfo[i] : ShotInfo{}));
			shots->back().copy = copyOf(i) != i;
			shots->back().number = shotNumber(i);
		}
		std::vector<ShotTwins::Setup> setups;
		std::vector<bool> copies; // Varied ones are meant to be the same.
		for (size_t i = 0; i < checkpoints.size(); i++) {
			setups.push_back(ShotTwins::Of(checkpoints[i]));
			copies.push_back((*shots)[i].copy);
		}
		const auto twins = ShotTwins::Find(setups, copies);
		for (size_t i = 0; i < twins.size(); i++) {
			(*shots)[i].twin = twins[i].other;
			(*shots)[i].twinSame = twins[i].match == ShotTwins::Same;
			(*shots)[i].extra = twins[i].extra;
		}
		next.shots = shots;
		menuInfoRevision = infoRevision;
	}
	flushShotInfo(); // Only while the menu is open.
	next.plans = trainer.plans;
	next.plan = trainer.plan;
	next.quick = trainer.quick;
	if ((planRun.running() || planRun.paused()) && playedPlan()) {
		next.playing = *playedPlan();
	}
	next.planRunning = planRun.running() || planRun.paused();
	next.planPaused = planRun.paused();
	next.planTravelling = planTrip.active();
	next.planStep = planRun.step();
	next.planSeconds = static_cast<int>(planRun.played());
	next.planLength = planRun.running() || planRun.paused() ? static_cast<int>(planRun.length(0)) : 0;
	next.planTries = planTries;
	next.planGoals = planGoals;
	next.planSummary = planSummary;
	next.result = lastResult;
	next.importedTraining = importedTraining;
	next.missed = static_cast<int>(missed.size());
	next.canUndoReset = !resetUndo.empty() || !resetDays.empty();
	next.session = session;
	next.days.assign(trainer.days.end() - std::min<std::ptrdiff_t>(14, trainer.days.size()), trainer.days.end());
	const auto directory = getPresetDirectory();
	next.presetShots.reserve(next.presets.size());
	const auto settled = std::filesystem::file_time_type::clock::now() - std::chrono::seconds(2); // See getPresetFiles().
	for (const auto& preset : next.presets) { // Only reads files that changed.
		std::error_code ec;
		const auto path = directory / preset;
		const auto changed = std::filesystem::last_write_time(path, ec);
		auto& known = presetCounts[preset];
		if (known.first != changed || changed >= settled) {
			known = {changed, countShotsInFile(path)};
		}
		next.presetShots.push_back(known.second);
	}
	for (const char* command : {"cpt_freeze", "cpt_do_checkpoint", "cpt_prev_checkpoint", "cpt_next_checkpoint",
		"cpt_mirror_state", "cpt_copy", "cpt_paste", "cpt_freeze_ball"}) {
		SettingsMenuBinding binding;
		binding.key = cvarManager->getCvar(std::string(command) + "_key").getStringValue();
		binding.applied = isBound(binding.key, command);
		binding.inUse = binding.applied ? binding.key : boundKey(command);
		next.bindings[command] = binding;
	}
	std::lock_guard<std::mutex> lock(menuMutex);
	next.message = sharedMenuState.message;
	next.backups = sharedMenuState.backups;
	next.packs = sharedMenuState.packs;
	next.readyPacks = sharedMenuState.readyPacks;
	next.training = sharedMenuState.training;
	next.folder = sharedMenuState.folder;
	next.listed = sharedMenuState.listed;
	next.packShots = sharedMenuState.packShots;
	next.packShotsOf = sharedMenuState.packShotsOf;
	next.tagInUse = sharedMenuState.tagInUse;
	next.tagShots = sharedMenuState.tagShots;
	next.tagPacks = sharedMenuState.tagPacks;
	next.tagInPlan = sharedMenuState.tagInPlan;
	next.packStatus = sharedMenuState.packStatus;
	next.newPackPresets = sharedMenuState.newPackPresets;
	next.heldButton = sharedMenuState.heldButton;
	sharedMenuState = next;
}

bool CheckpointPlugin::isBound(const std::string& key, const std::string& command) {
	if (key.empty()) {
		return false;
	}
	std::stringstream commands(cvarManager->getBindStringForKey(key));
	std::string token;
	while (std::getline(commands, token, ';')) {
		if (trim(token) == command) {
			return true;
		}
	}
	return false;
}

// Logs the result of an action and shows it at the top of the menu.
void CheckpointPlugin::report(std::string message) {
	cvarManager->log("Freeplay Checkpoint Trainer: " + message);
	if (!message.empty()) {
		message[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(message[0])));
	}
	std::lock_guard<std::mutex> lock(menuMutex);
	sharedMenuState.message = message;
}

// Older versions described their menu in a file. BakkesMod would show both.
void CheckpointPlugin::removeLegacySettingsFile() {
	std::error_code ec;
	const auto path = gameWrapper->GetBakkesModPath() / "plugins" / "settings" / "checkpointplugin.set";
	if (std::filesystem::remove(path, ec)) {
		cvarManager->executeCommand("cl_settings_refreshplugins");
	}
}

SettingsMenuState CheckpointPlugin::menuState() {
	std::lock_guard<std::mutex> lock(menuMutex);
	return sharedMenuState;
}

std::string CheckpointPlugin::menuGet(const std::string& cvar) {
	auto wrapper = cvarManager->getCvar(cvar);
	return wrapper.IsNull() ? "" : wrapper.getStringValue();
}

void CheckpointPlugin::menuSet(const std::string& cvar, const std::string& value) {
	runMenuAction([this, cvar, value] {
		auto wrapper = cvarManager->getCvar(cvar);
		if (!wrapper.IsNull()) {
			wrapper.setValue(value);
		}
	});
}

void CheckpointPlugin::menuCreatePreset(const std::string& name) {
	runMenuAction([this, name] {
		cvarManager->getCvar("cpt_new_preset_name").setValue(name);
		createPreset({});
	});
}

void CheckpointPlugin::menuRenamePreset(const std::string& preset, const std::string& name) {
	runMenuAction([this, preset, name] {
		if (cvarManager->getCvar("cpt_filename").getStringValue() != preset) {
			const std::string filename = sanitizePresetName(name);
			if (filename.empty()) {
				report("new shot pack name cannot be empty");
			} else if (canChangeOther(preset)) {
				renamePresetFile(getPresetPath(preset), filename);
			}
			return;
		}
		cvarManager->getCvar("cpt_rename_preset_name").setValue(name);
		renamePreset({});
	});
}

void CheckpointPlugin::menuClonePreset(const std::string& preset) {
	runMenuAction([this, preset] {
		duplicatePreset(getPresetPath(preset), cvarManager->getCvar("cpt_filename").getStringValue() == preset);
	});
}

void CheckpointPlugin::menuDeletePreset(const std::string& filename) {
	runMenuAction([this, filename] {
		if (cvarManager->getCvar("cpt_filename").getStringValue() != filename) {
			deleteOtherPreset(filename);
			return;
		}
		cvarManager->getCvar("cpt_allow_delete_preset").setValue("1");
		deletePreset({});
	});
}

// Turns the menu's selection into one flag per shot. False if it is out of date.
bool CheckpointPlugin::selectShots(const ShotSelection& selection, std::vector<bool>& selected) {
	selected.assign(checkpoints.size(), false);
	bool valid = selection.revision == shotsRevision && !selection.shots.empty();
	for (size_t i : selection.shots) {
		valid = valid && i < selected.size();
		if (valid) {
			selected[i] = true;
		}
	}
	if (!valid) {
		report("the shots changed in the meantime, so nothing was done. Please try again");
	}
	return valid;
}

// Rearranges the saved shots and drops the ones that aren't in the order.
bool CheckpointPlugin::applyShotOrder(const ShotOrder::Order& order) {
	const auto position = ShotOrder::AfterChange(order, {curCheckpoint, deletedGap});
	if (rewindState.justDeletedCheckpoint ||
		(rewindState.atCheckpoint && position.gap != ShotOrder::NOT_FOUND)) {
		detachFromCheckpoint();
	}
	rewindState.deletion.cancel();
	checkpointDodge.resize(checkpoints.size());
	locks.resize(checkpoints.size());
	shotInfo.resize(checkpoints.size());
	checkpoints = ShotOrder::Pick(checkpoints, order);
	checkpointDodge = ShotOrder::Pick(checkpointDodge, order);
	locks = ShotOrder::Pick(locks, order);
	shotInfo = ShotOrder::Pick(shotInfo, order);
	curCheckpoint = position.current;
	deletedGap = position.gap;
	return saveCheckpointFile();
}

static std::string countShots(size_t count) {
	return std::to_string(count) + (count == 1 ? " shot" : " shots");
}

// Picks a shot pack and shows its first shot, like the quick menu.
void CheckpointPlugin::menuPickPreset(const std::string& preset) {
	runMenuAction([this, preset] {
		const bool show = !planRun.running() && enabledLoads(); // A plan picks its own shots.
		if (show && rewindMode) { // The quick menu can go back to a moment you froze yourself.
			quickMenu.browse = rewindState.atCheckpoint;
			keepMoment();
		}
		if (loadedPreset.filename().string() != preset) {
			cvarManager->getCvar("cpt_filename").setValue(preset);
		} else {
			curCheckpoint = firstShot();
			rewindState.atCheckpoint = rewindState.atCheckpoint && !show;
		}
		if (!show) {
			return;
		}
		if (checkpoints.empty()) {
			if (quickMenu.away) { // Nothing to show, but the moment can be saved here.
				backToMoment();
			}
		} else if (!rewindState.atCheckpoint) { // Otherwise it is already on screen.
			hasQuickCheckpoint = false;
			loadCurCheckpoint();
		}
	});
}

void CheckpointPlugin::menuGoToShot(const ShotSelection& selection) {
	runMenuAction([this, selection] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		if (!enabledLoads()) {
			report("go into Freeplay to look at a shot");
			return;
		}
		hasQuickCheckpoint = false;
		curCheckpoint = selection.shots.front();
		loadCurCheckpoint();
	});
}

void CheckpointPlugin::menuDeleteShots(const ShotSelection& selection) {
	runMenuAction([this, selection] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		size_t kept = 0;
		for (size_t i : selection.shots) {
			if (i < locks.size() && locks[i]) {
				selected[i] = false;
				kept++;
			}
		}
		if (kept == selection.shots.size()) {
			report("locked shots can't be deleted");
			return;
		}
		const bool saved = deleteShots(selected);
		if (saved) {
			report("deleted " + countShots(selection.shots.size() - kept) +
				(kept > 0 ? " and kept " + std::to_string(kept) + " locked" : ""));
		}
	});
}

void CheckpointPlugin::menuUndoDeleteShots() {
	runMenuAction([this] {
		if (deletedShots.revision != shotsRevision) {
			report("the shots changed in the meantime, so the delete can't be undone");
			return;
		}
		const size_t restored = deletedShots.before.shots.size() - checkpoints.size();
		if (undoDelete()) {
			report("restored " + countShots(restored));
		}
	});
}

void CheckpointPlugin::menuDropShots(const ShotSelection& selection, size_t before) {
	runMenuAction([this, selection, before] {
		std::vector<bool> selected;
		if (selectShots(selection, selected)) {
			applyShotOrder(ShotOrder::Dropped(selected, before));
		}
	});
}

void CheckpointPlugin::menuMoveShots(const ShotSelection& selection, bool up) {
	runMenuAction([this, selection, up] {
		std::vector<bool> selected;
		if (selectShots(selection, selected)) {
			applyShotOrder(ShotOrder::Moved(selected, up));
		}
	});
}

// The list is about to change, so the delete on screen can't be undone any more.
void CheckpointPlugin::forgetDeletedShot() {
	if (rewindState.justDeletedCheckpoint) {
		const size_t gap = deletedGap;
		detachFromCheckpoint();
		deletedGap = gap;
	}
}

void CheckpointPlugin::editShots(const ShotSelection& selection, const std::function<void(CarState&)>& change) {
	std::vector<bool> selected;
	if (!selectShots(selection, selected)) {
		return;
	}
	for (size_t i : selection.shots) {
		change(checkpoints[i].car);
		if (rewindMode && rewindState.atCheckpoint && i == curCheckpoint) {
			change(latest.car); // Show it on the frozen shot right away.
		}
	}
	forgetDeletedShot();
	rewindState.deletion.cancel();
	saveCheckpointFile();
}

void CheckpointPlugin::menuSetShotBoost(const ShotSelection& selection, int percent) {
	runMenuAction([this, selection, percent] {
		const float amount = std::min(std::max(percent, 0), 100) / 100.0f;
		editShots(selection, [amount](CarState& car) { car.boostAmount = amount; });
	});
}

void CheckpointPlugin::menuSetShotFlip(const ShotSelection& selection, bool flip) {
	runMenuAction([this, selection, flip] {
		editShots(selection, [flip](CarState& car) {
			car.hasDodge = flip;
			car.lastJumped = -1; // No time limit, like after a flip reset.
		});
	});
}

// Puts a copy that varies after each of these shots. Doing it again adds no more: then it
// only changes how much they vary. Returns how many were added.
size_t CheckpointPlugin::addVariedShots(const std::vector<bool>& selected, int amount) {
	ShotCollection all;
	size_t added = 0;
	size_t current = curCheckpoint;
	locks.resize(checkpoints.size());
	for (size_t i = 0; i < checkpoints.size(); i++) {
		all.shots.push_back(checkpoints[i]);
		all.dodge.push_back(checkpointDodge[i]);
		all.locks.push_back(locks[i]);
		all.info.push_back(shotInfo[i]);
		if (i >= selected.size() || !selected[i] || shotInfo[i].vary > 0) {
			continue;
		}
		if (i + 1 < checkpoints.size() && shotInfo[i + 1].vary > 0 &&
				Variation::SameStart(checkpoints[i], checkpoints[i + 1])) {
			shotInfo[i + 1].vary = amount;
			continue;
		}
		ShotInfo info;
		info.name = shotInfo[i].name;
		info.note = shotInfo[i].note;
		info.tags = shotInfo[i].tags;
		info.skip = shotInfo[i].skip;
		info.save = shotInfo[i].save;
		info.vary = amount;
		all.shots.push_back(checkpoints[i]);
		all.dodge.push_back(checkpointDodge[i]);
		all.locks.push_back(false);
		all.info.push_back(info);
		added++;
		current += i < curCheckpoint ? 1 : 0;
	}
	checkpoints = std::move(all.shots);
	checkpointDodge = std::move(all.dodge);
	locks = std::move(all.locks);
	shotInfo = std::move(all.info);
	curCheckpoint = current;
	infoRevision++;
	infoChanged = true;
	return added;
}

// Several changes to several shots at once, with one save.
void CheckpointPlugin::menuEditShots(const ShotSelection& selection, const ShotEdit& edit) {
	runMenuAction([this, selection, edit] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		if (edit.save >= 0) {
			for (size_t i : selection.shots) {
				shotInfo[i].setSave(edit.save == 1);
			}
			infoRevision++;
			infoChanged = true;
		}
		if (edit.vary > 0 && !variedShots) { // Or nothing would seem to happen.
			cvarManager->getCvar("cpt_varied_shots").setValue("1");
		}
		const bool adds = edit.vary > 0 && edit.addSecond;
		if (edit.vary >= 0 && !adds) {
			for (size_t i : selection.shots) {
				shotInfo[i].vary = std::min(edit.vary, 3);
			}
			infoRevision++;
			infoChanged = true;
		}
		size_t added = 0;
		if (edit.mirror || edit.boost >= 0 || edit.flip >= 0 || adds) {
			if (selection.shots.size() > 1) {
				flushShotInfo();
				backupPreset(getCurrentPresetPath(), true);
			}
			const auto change = [&edit](GameState& shot) {
				if (edit.mirror) {
					shot = shot.mirror();
				}
				if (edit.boost >= 0) {
					shot.car.boostAmount = std::min(edit.boost, 100) / 100.0f;
				}
				if (edit.flip == 0 || (edit.flip == 1 && !shot.car.hasDodge)) { // Keeps time limits.
					shot.car.hasDodge = edit.flip == 1;
					shot.car.lastJumped = -1;
				}
			};
			checkpointDodge.resize(checkpoints.size());
			std::vector<size_t> shots = selection.shots;
			for (size_t i = 0; edit.mirror && i < selected.size(); i++) { // Copies stay with their exact shot.
				if (!selected[i] && selected[copyOf(i)]) {
					shots.push_back(i);
				}
			}
			for (size_t i : shots) {
				change(checkpoints[i]);
				if (edit.mirror) {
					checkpointDodge[i] = DodgeHistory::Mirror(checkpointDodge[i]);
				}
				if (rewindMode && rewindState.atCheckpoint && i == curCheckpoint) { // Show it right away.
					change(latest);
					if (edit.mirror) {
						selectedCheckpointDodge = DodgeHistory::Mirror(selectedCheckpointDodge);
					}
				}
			}
			if (adds) {
				added = addVariedShots(selected, std::min(edit.vary, 3));
			}
			forgetDeletedShot();
			rewindState.deletion.cancel();
			saveCheckpointFile();
		}
		if (edit.vary >= 0 && rewindMode && rewindState.atCheckpoint && curCheckpoint < checkpoints.size()) {
			loadShot(shotMirrored); // Show it right away.
		}
		report(adds ? "added " + countShots(added) + " with a different start" : "changed " + countShots(selection.shots.size()));
	});
}

void CheckpointPlugin::menuLockShots(const ShotSelection& selection, bool locked) {
	runMenuAction([this, selection, locked] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		locks.resize(checkpoints.size());
		for (size_t i : selection.shots) {
			locks[i] = locked;
		}
		forgetDeletedShot();
		rewindState.deletion.cancel();
		saveCheckpointFile();
	});
}

// Copies shots to the end of another preset, then removes them here unless
// they should be kept.
// Adds a shot that was copied as text to the shot pack that is open.
void CheckpointPlugin::menuPasteShot() {
	runMenuAction([this] {
		std::string text, bytes;
		readClipboard(text);
		if (ShotPacks::FromText(text, bytes)) {
			installPack(bytes); // A whole shot pack. It says what was added.
			return;
		}
		const auto start = text.find("cpv1"), end = text.find('.', start); // There may be more in the message.
		if (start == std::string::npos || end == std::string::npos) {
			report("no copied shot found. Copy the whole text of a shot first");
			return;
		}
		const std::string input = text.substr(start + 4, end - start - 4);
		const GameState shot(input);
		const Vector& ball = shot.ball.location;
		const Vector& car = shot.car.actorState.location;
		const auto inside = [](float v) { return std::isfinite(v) && std::abs(v) < 20000.0f; };
		if (input.find('-') < GameState{}.toString().size() || input.size() < GameState{}.toString().size() ||
			!inside(ball.X) || !inside(ball.Y) || !inside(ball.Z) || !inside(car.X) || !inside(car.Y) || !inside(car.Z)) {
			report("that copied shot isn't complete. Copy the whole text and try again");
			return;
		}
		ShotCollection one;
		one.shots.push_back(shot);
		one.dodge.push_back(DodgeCheckpointStore::FromText(input));
		const int same = ShotTwins::FindSame(checkpoints, shot);
		if (appendShots(one)) {
			report("added the copied shot as the last one of this shot pack" + (same < 0 ? std::string() :
				". Careful: it is the same as shot " + shotNumber(static_cast<size_t>(same))));
		}
	});
}

void CheckpointPlugin::menuListPackShots(const std::string& preset) {
	runMenuAction([this, preset] {
		auto list = std::make_shared<std::vector<SettingsMenuShot>>();
		ShotCollection pack;
		const auto path = getPresetPath(preset);
		if (isValidPresetFile(path) && readPresetFile(path, pack)) {
			for (size_t i = 0; i < pack.shots.size(); i++) {
				list->push_back(describeShot(pack.shots[i], i < pack.locks.size() && pack.locks[i], i < pack.info.size() ? pack.info[i] : ShotInfo{}));
				list->back().number = std::to_string(i + 1);
				list->back().twin = ShotTwins::FindSame(checkpoints, pack.shots[i]); // In the open shot pack.
			}
		}
		std::lock_guard<std::mutex> lock(menuMutex);
		sharedMenuState.packShots = list;
		sharedMenuState.packShotsOf = preset;
	});
}

// Added to a message, so you know right away.
static std::string alreadyThere(size_t twice, size_t count) {
	return twice == 0 ? "" : count == 1 ? ". Careful: the same shot was already in there" :
		". Careful: " + std::to_string(twice) + (twice == 1 ? " of them was already in there" : " of them were already in there");
}

void CheckpointPlugin::menuSendShots(const ShotSelection& selection, const std::string& preset, bool keep) {
	runMenuAction([this, selection, preset, keep] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		const auto presets = getPresetFiles();
		if (preset == cvarManager->getCvar("cpt_filename").getStringValue() ||
			std::find(presets.begin(), presets.end(), preset) == presets.end()) {
			report("could not find that shot pack, so nothing was done");
			return;
		}
		const auto path = getPresetPath(preset);
		ShotCollection target;
		if (!isValidPresetFile(path) || !readPresetFile(path, target)) {
			report("could not read that shot pack, so nothing was done");
			return;
		}
		if (target.shots.size() + selection.shots.size() > static_cast<size_t>(MAX_IMPORTED_CHECKPOINTS)) {
			report("that shot pack is full, so nothing was done");
			return;
		}
		target.locks.resize(target.shots.size());
		target.info.resize(target.shots.size());
		size_t twice = 0;
		for (size_t i = 0; i < selected.size(); i++) {
			if (selected[i]) {
				twice += copyOf(i) == i && ShotTwins::FindSame(target.shots, checkpoints[i]) >= 0 ? 1 : 0;
				target.shots.push_back(checkpoints[i]);
				target.dodge.push_back(i < checkpointDodge.size() ? checkpointDodge[i] : DodgeHistoryState{});
				target.locks.push_back(i < locks.size() && locks[i]);
				target.info.push_back(shotInfo[i]);
			}
		}
		backupPreset(path, true);
		std::string warning;
		if (!writePresetFile(path, target.shots, target.dodge, target.locks, target.info, warning)) {
			report("could not save that shot pack, so nothing was done");
			return;
		}
		if (keep || applyShotOrder(ShotOrder::Without(selected))) {
			report((keep ? "copied " : "moved ") + countShots(selection.shots.size()) + " to " + path.stem().string() + alreadyThere(twice, selection.shots.size()));
		}
	});
}

void CheckpointPlugin::menuListFolder(const std::string& place) {
	runMenuAction([this, place] {
		auto folder = readImportFolder(place);
		std::lock_guard<std::mutex> lock(menuMutex);
		sharedMenuState.folder = folder;
	});
}

void CheckpointPlugin::menuUseRecommendedControls() {
	runMenuAction([this] {
		unshareKeys(); // Done again on the next frame if needed.
		removeBindKeys({});
		resetDefaultBindKeys({});
		applyBindKeys({});
		report("the recommended controls are on");
	});
}

void CheckpointPlugin::menuApplyControls() {
	runMenuAction([this] {
		unshareKeys();
		applyBindKeys({});
		report("your controls are on");
	});
}

void CheckpointPlugin::menuRemoveControls() {
	runMenuAction([this] {
		unshareKeys();
		removeBindKeys({});
		report("the controls are off");
	});
}

void CheckpointPlugin::menuSetKey(const std::string& command, const std::string& key) {
	runMenuAction([this, command, key] {
		auto cvar = cvarManager->getCvar(command + "_key");
		if (cvar.IsNull()) {
			return;
		}
		unshareKeys();
		removeBind(cvar.getStringValue(), command);
		cvar.setValue(key);
		addBind(key, command);
	});
}

void CheckpointPlugin::menuStartCapture() {
	std::lock_guard<std::mutex> lock(menuMutex);
	captureId++;
	sharedMenuState.heldButton.clear();
}

void CheckpointPlugin::menuPollCapture() {
	int id;
	{
		std::lock_guard<std::mutex> lock(menuMutex);
		id = captureId;
	}
	gameWrapper->Execute([this, id](GameWrapper*) {
		if (!gameWrapper->IsInFreeplay() && !gameWrapper->IsInCustomTraining()) {
			return;
		}
		const std::string button = pressedControllerButton();
		std::lock_guard<std::mutex> lock(menuMutex);
		// Ignore checks left over from an earlier capture.
		if (id == captureId && !button.empty()) {
			sharedMenuState.heldButton = button;
		}
	});
}
