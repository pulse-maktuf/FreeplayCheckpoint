/*
 * Copyright (c) 2021
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include "BuiltInPacks.h"
#include "FlipStatus.h"
#include "SettingsMenu.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <utility>

#include "bakkesmod/wrappers/GameEvent/TutorialWrapper.h"
#include "bakkesmod/wrappers/GameObject/CarComponent/BoostWrapper.h"
#include "bakkesmod/wrappers/GameObject/CarWrapper.h"
#include "bakkesmod/wrappers/GameObject/BallWrapper.h"
#include "bakkesmod/wrappers/GameObject/CarComponent/DodgeComponentWrapper.h"
#include "bakkesmod/wrappers/GameObject/CarComponent/AirControlComponentWrapper.h"
#include "bakkesmod/wrappers/GameObject/CarComponent/FlipCarComponentWrapper.h"

#include "bakkesmod/wrappers/ArrayWrapper.h"

using namespace std::placeholders;

std::string_view DEFAULT_SAVE_FILE_NAME = "freeplaycheckpoint.data";

BAKKESMOD_PLUGIN(CheckpointPlugin, "Freeplay Checkpoint Trainer", plugin_version, PLUGINTYPE_FREEPLAY)

std::shared_ptr<CVarManagerWrapper> _globalCvarManager;

// Controlled by cvars.
float snapshotInterval = 0.0f; // 0 = every physics tick; >0 = optional time-based decimation
int historyTime = 30; // length of history (s)
// History is limited by actual elapsed recording time, not a presumed sample count.

void CheckpointPlugin::log(std::string s) {
	if (debug) {
		cvarManager->log(s);
	}
}

void CheckpointPlugin::boolvar(std::string name, std::string desc, bool *var, bool defaultValue) {	
	auto cv = cvarManager->registerCvar(name, defaultValue ? "1" : "0", desc, true, true, 0, true, 1);
	cv.addOnValueChanged([this, var](std::string old, CVarWrapper now) {
		*var = now.getBoolValue();
	});
	cv.notify();
}

std::unique_ptr<GameState> CheckpointPlugin::getReplayGameState() {
	ReplayServerWrapper replay = gameWrapper->GetGameEventAsReplay();
	if (!replay) {
		cvarManager->log("Error getting replay");
		return nullptr;
	}
	BallWrapper ball = replay.GetBall();
	if (!ball) {
		cvarManager->log("Error getting ball");
		return nullptr;
	}
	CameraWrapper cam = gameWrapper->GetCamera();
	if (!cam) {
		cvarManager->log("Error getting camera");
		return nullptr;
	}
	PriWrapper specPRI = PriWrapper(reinterpret_cast<std::uintptr_t>(cam.GetViewTarget().PRI));
	if (!specPRI) {
		cvarManager->log("Error getting PRI");
		return nullptr;
	}
	std::string playerName = specPRI.GetPlayerName().ToString();

	ArrayWrapper<CarWrapper> cars = replay.GetCars();
	for (int i = 0; i < cars.Count(); i++) {
		CarWrapper car = cars.Get(i);
		if (!car) {
			continue;
		}
		PriWrapper pri = car.GetPRI();
		if (!pri) {
			continue;
		}
		if (playerName == pri.GetPlayerName().ToString()) {
			return std::unique_ptr<GameState>(new GameState(car, ball));
		}
	}
	return nullptr;
}

// A frozen shot is held without its speed. Playing starts from exactly the saved shot.
void CheckpointPlugin::giveSpeedBack() {
	if (heldStill) {
		heldStill = false;
		applyVariance(latest).apply(gameWrapper, showBoost);
	}
}

void CheckpointPlugin::setFrozen(bool car, bool ball) {
	rewindMode = car;
	freezeBall = ball;
    // No input from before a freeze/unfreeze transition may be matched with
    // a state observed after that transition.
    physicsInputPairer.reset();
    historyBoundaryPending = true;
    trackedCarAddress = 0;
    lastInputGameTime = -1.0f;
	cvarManager->getCvar("cpt_car_frozen").setValue(car);
	cvarManager->getCvar("cpt_ball_frozen").setValue(ball);
    if (!car) clearOverlayInput();
}

void CheckpointPlugin::onLoad()
{
	boolvar("cpt_clean_history", "If set, deletes history after the current point when exiting rewind mode", &deleteFutureHistory);

	boolvar("cpt_reset_on_goal", "If set, restore last resumed checkpoint when scoring a goal", &resetOnGoal);
	boolvar("cpt_reset_on_ball_ground", "If set, restore last resumed checkpoint when ball touches ground", &resetOnBallGround);
	boolvar("cpt_next_instead_of_reset", "If set, load next checkpoint instead of resetting", &nextInsteadOfReset);

	boolvar("cpt_one_block", "If set, opening a block of shot packs in the menu closes the others", &oneBlockOpen, true);
	boolvar("cpt_hold_still", "If set, frozen shots are held without their speed so they don't shake. They get it back when you play", &holdStill, true);
	boolvar("cpt_menu_ends", "If set, lists in the quick menu stop at their first and last choice instead of going around", &menuEnds, true);
	boolvar("cpt_debug", "If set, render debugging info", &debug);

	boolvar("cpt_next_prev_when_frozen", "LEGACY; DO NOT USE", &ignorePNNotFrozen);
	boolvar("cpt_ignore_next", "If set, ignore next when not frozen", &ignorePrev, true);
	boolvar("cpt_ignore_prev", "If set, ignore prev when not frozen", &ignoreNext, true);
	boolvar("cpt_ignore_freeze_ball", "If set, ignore freeze ball when not frozen", &ignoreFreezeBall, true);
	boolvar("cpt_training_checkpoints", "Allow saving and loading checkpoints in Custom Training", &trainingCheckpoints);
	boolvar("cpt_disable_training", "If set, disable in custom training", &disableTraining);
	boolvar("cpt_disable_workshop", "If set, disable in workshop", &disableWorkshop);
	boolvar("cpt_show_boost", "If set, show player boost usage while rewinding", &showBoost, true);
	boolvar("cpt_respawn_boost_on_checkpoint", "Respawn all field boost pads when loading a checkpoint in Freeplay", &respawnBoostOnCheckpoint);
    boolvar("cpt_restore_active_dodge",
        "Resume at nearest recorded physics frame and restore active dodge component (0=legacy)",
        &restoreActiveDodge, true);
    boolvar("cpt_dodge_restore_debug",
        "log dodge/velocity values at enhanced resume", &debugDodgeResume);

	// Migration from cpt_next_prev_when_frozen to split variables.
	if (ignorePNNotFrozen) {
		cvarManager->getCvar("cpt_next_prev_when_frozen").setValue(false);
		cvarManager->getCvar("cpt_ignore_prev").setValue(true);
		cvarManager->getCvar("cpt_ignore_next").setValue(true);
		cvarManager->getCvar("cpt_ignore_freeze_ball").setValue(true);
	}

	boolvar("cpt_mirror_loads", "If set, randomly mirror when loading checkpoints", &mirrorLoads);
	boolvar("cpt_randomize_loads", "If set, load a random checkpoint instead of the latest", &randomizeLoads);
	boolvar("cpt_disable_delete_on_dpad_down", "If set, the checkpoint binding (cpt_do_checkpoint) will not delete checkpoints", &disableDeleteOnDpadDown);

	cvarManager->registerCvar("cpt_allow_delete_all", "0", "Enables the delete all button", false, true, 0, true, 1, false);

	cvarManager->registerCvar("cpt_car_frozen", "0", "Set when the car is frozen; read-only", false, true, 0, true, 1, false);
	cvarManager->registerCvar("cpt_ball_frozen", "0", "Set when the ball is frozen; read-only", false, true, 0, true, 1, false);

    // Optional, read-only-by-convention interface for a separate controller overlay.
    // A consumer must ignore the payload unless cpt_overlay_history_active is 1.
    cvarManager->registerCvar("cpt_overlay_history_active", "0", "Historical input playback is active", false);
    cvarManager->registerCvar("cpt_overlay_history_input", "", "Current OI1 historical input sample", false);
    // Optional last-flip bridge. Angle is atan2(Y,X) of SDK DodgeDirection,
    // measured in degrees (-180..180). Valid=0 means no known flip, NOT 0 deg.
    cvarManager->registerCvar("cpt_overlay_last_flip_valid", "0", "A flip direction has been recorded", false);
    cvarManager->registerCvar("cpt_overlay_last_flip_angle", "0", "Last dodge direction angle (degrees, SDK XY basis)", false);
    cvarManager->registerCvar("cpt_overlay_last_flip_stick", "FS1,0,0,0,0", "Stick position at the start of the last flip: FS1,known,yaw,pitch,roll", false);
    cvarManager->registerCvar("cpt_overlay_last_flip", "FA1,0,0.0000,0.0000,0.0000,0", "Versioned last-flip data: FA1,valid,degrees,x,y,active", false);
    boolvar("cpt_history_profile", "Log capture cost, sample rate and history duration every 600 samples", &profileHistory);

	auto snapshotIntervalCV = cvarManager->registerCvar(
        "cpt_snapshot_interval", "0", "0 = every physics tick (~120 Hz); 1..10 = 10..100 ms. Changing clears history",
        true, true, 0, true, 10, true);
    snapshotIntervalCV.addOnValueChanged([this](std::string old, CVarWrapper now) {
        snapshotInterval = now.getIntValue() == 0 ? 0.0f : now.getIntValue() / 100.0f;
        history.clear();
        resetFlipAngle();
        // Capacity includes headroom; elapsed timestamps enforce the history window.
        history.setCapacity(static_cast<std::size_t>(historyTime) * 144 + 4);
        lastRecordTime = 0.0f;
        physicsInputPairer.reset();
        trackedCarAddress = 0;
        lastInputGameTime = -1.0f;
        clearOverlayInput();
        setFrozen(false, false);
        dodgeExpiration = 0.0f;
    });
    snapshotIntervalCV.notify();

    auto historyLenCV = cvarManager->registerCvar(
        "cpt_history_length", "30", "Save history for <n> seconds", true, true, 10, true, 120, true);
    historyLenCV.addOnValueChanged([this](std::string old, CVarWrapper now) {
        historyTime = now.getIntValue();
        history.setCapacity(static_cast<std::size_t>(historyTime) * 144 + 4);
        if (!history.empty()) {
            const double cutoff = history.back().timestamp - historyTime;
            while (history.size() > 1 && history.front().timestamp < cutoff)
                history.pop_front();
        }
        clearOverlayInput();
    });
    historyLenCV.notify();

	cvarManager->registerCvar("cpt_new_preset_name", "", "Name for a new shot pack");
	cvarManager->registerCvar("cpt_rename_preset_name", "", "New name for the active shot pack");
	cvarManager->registerCvar(
		"cpt_allow_delete_preset",
		"0",
		"Enables the delete shot pack button",
		false,true,0,true,1,false);


	auto filenameCV = cvarManager->registerCvar(
		"cpt_filename",
		static_cast<std::string>(DEFAULT_SAVE_FILE_NAME),
		"Active shot pack",
		true, false, 0, false, 0, true);

	filenameCV.addOnValueChanged([this](const std::string &old, CVarWrapper now) {
		const std::string filename = now.getStringValue();
		const auto presets = readyShots.count(filename) > 0 ? std::vector<std::string>{filename} : getPresetFiles();
		if (std::find(presets.begin(), presets.end(), filename) == presets.end()) {
			cvarManager->log("Freeplay Checkpoint Trainer: rejected nonexistent shot pack: " + filename);
			now.setValue(old);
			return;
		}
		switchPreset();
	});

	registerVarianceCVars();
	registerPracticeCVars();

	migrateLegacyPresets();
	ensureDefaultPreset();
	loadTrainer();

	loadCheckpointFile();

    // PlayerMove may run at render/input cadence: retain it for high-rate rewind
    // controls, but never use it for recording physics states.
	gameWrapper->HookEvent("Function PlayerController_TA.Driving.PlayerMove",
		bind(&CheckpointPlugin::OnPreAsync, this, _1));

    // The POST hook sees the applied vehicle input (including modifications
    // made inside SetVehicleInput). The diagnostic showed PRE and POST observe
    // the same physics state; the next invocation observes the result.
    // Filter to the local car because this event fires once per car per tick.
    gameWrapper->HookEventWithCallerPost<CarWrapper>(
        "Function TAGame.Car_TA.SetVehicleInput",
        [this](CarWrapper car, void* params, std::string) {
            OnVehicleInput(car, params);
        });

	// The game starts a new round: a reset, after a goal, or another training shot.
	for (const char* event : { "Function GameEvent_TA.Countdown.BeginState",
			"Function GameEvent_TrainingEditor_TA.Countdown.BeginState",
			"Function TAGame.GameEvent_TrainingEditor_TA.StartNewRound" }) {
		gameWrapper->HookEvent(event, [this](std::string eventName) {
			const bool waiting = nextTry.waiting() && round.over();
			if ((gameWrapper->IsInFreeplay() || gameWrapper->IsInCustomTraining()) && round.started(steadySeconds())) {
				letGo();
				if (waiting) { // The game doesn't wait any longer after a goal, so neither do we.
					nextTry.wait(steadySeconds(), 0.05);
				}
			}
			if (gameWrapper->IsInCustomTraining()) {
				packRound();
			}
		});
	}

	gameWrapper->HookEvent("Function TAGame.Ball_TA.OnHitGoal",
		[this](std::string eventName) {
			if (gameWrapper->IsInCustomTraining()) {
				packTry(true);
			}
			if (!rewindMode && playingFromCheckpoint && !round.over() && !history.empty()) {
				scoreAttempt(history.back().state.ball);
			}
			roundEnded(resetOnGoal && playingFromCheckpoint);
		});
	// Missed or out of time in Custom Training: the ball explodes too.
	gameWrapper->HookEvent("Function TAGame.GameEvent_TrainingEditor_TA.DestroyBall",
		[this](std::string eventName) {
			packTry(false);
			roundEnded(false);
		});

	// Saves end a moment after the first touch. See record().
	gameWrapper->HookEvent("Function TAGame.Car_TA.EventHitBall",
		[this](std::string eventName) {
			if (rewindMode || !playingFromCheckpoint || !gameWrapper->IsInFreeplay()) {
				return;
			}
			ServerWrapper sw = gameWrapper->GetGameEventAsServer();
			if (sw) {
				touchBall(sw.GetSecondsElapsed());
			}
		});

	// Leaving Freeplay: a good moment to save the scores.
	gameWrapper->HookEvent("Function TAGame.GameEvent_Soccar_TA.Destroyed",
		[this](std::string eventName) {
			attempt.cancel();
			flushShotInfo();
			planLeft();
		});

	// Enter rewind mode.
	cvarManager->registerNotifier("cpt_freeze", [this](std::vector<std::string> command) {
		if (rewindMode && quickMenuEnabled()) {
			if (countdownEnd > 0) { // Stay frozen on the shot.
				countdownEnd = 0;
			} else if (quickMenu.open) {
				quickMenu.open = false;
				if (quickMenu.browse && checkpoints.empty()) { // Browsed to an empty preset.
					releaseShot();
				}
			} else {
				openQuickMenu();
			}
			return;
		}
		if (!enabled() || history.size() == 0 || rewindMode || gameWrapper->IsInReplay()) {
			return;
		}
		attempt.cancel(); // Going back in time is not a fair try.
		quickMenu.open = false;
		quickMenu.away = false;
		latest = history.back().state;
		loadGameState(latest);
        selectHistoryFrame();
		seen.frozen++;
	}, "Activates rewind mode", PERMISSION_ALL);

	// If in play mode, load the latest checkpoint / quick checkpoint.
	// If in rewind mode, add a checkpoint or delete the current checkpoint.
	cvarManager->registerNotifier("cpt_do_checkpoint", std::bind(&CheckpointPlugin::doCheckpoint, this, _1), "Saves/restores/removes a checkpoint", PERMISSION_ALL);

	cvarManager->registerNotifier("cpt_lock_checkpoint", std::bind(&CheckpointPlugin::lockCheckpoint, this, _1), "Lock/unlock a checkpoint", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_prev_checkpoint", std::bind(&CheckpointPlugin::prevCheckpoint, this, _1), "Loads the previous checkpoint", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_next_checkpoint", std::bind(&CheckpointPlugin::nextCheckpoint, this, _1), "Loads the next checkpoint", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_rand_checkpoint", std::bind(&CheckpointPlugin::randCheckpoint, this, _1), "Restores a random saved checkpoint", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_delete_all", std::bind(&CheckpointPlugin::deleteAllCheckpoints, this, _1), "Deletes ALL checkpoints", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_mirror_state", std::bind(&CheckpointPlugin::mirrorState, this, _1), "Mirrors the current frozen state", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_freeze_ball", std::bind(&CheckpointPlugin::freezeBallUnfreezeCar, this, _1), "Freezes/unfreezes the ball", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_copy", std::bind(&CheckpointPlugin::copyShot, this, _1), "Copies the frozen state / quick checkpoint / last checkpoint to the clipboard", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_paste", std::bind(&CheckpointPlugin::pasteShot, this, _1), "Loads a checkpoint from the clipboard as a quick checkpoint", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_create_preset", std::bind(&CheckpointPlugin::createPreset, this, _1),"Creates a new shot pack", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_clone_preset", std::bind(&CheckpointPlugin::clonePreset, this, _1), "Duplicates the active shot pack", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_rename_preset",std::bind(&CheckpointPlugin::renamePreset, this, _1),"Renames the active shot pack",PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_delete_preset",std::bind(&CheckpointPlugin::deletePreset, this, _1),"Deletes the active shot pack",PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_import_preset",std::bind(&CheckpointPlugin::importPreset, this, _1),"Imports a shot pack",PERMISSION_ALL);

	// Add default bindings.
	registerBindingCVars();
	// Normally there is nothing to put back, unless the game closed during a training pack.
	std::string buttons;
	if (PresetPack::ReadFile(getSharedKeysFile(), buttons)) {
		otherCommands = SharedKeys::Decode(buttons);
		unshareKeys(true);
	}
	gameWrapper->HookEvent("Function TAGame.GameEvent_TrainingEditor_TA.Destroyed", [this](std::string eventName) {
		unshareKeys();
		planLeft();
	});
	if (newInstall || !personalPack().empty()) { // A bit later, when the player's own buttons and settings are loaded for sure.
		std::weak_ptr<bool> alive = pluginAlive;
		gameWrapper->SetTimeout([this, alive](GameWrapper*) {
			if (alive.expired()) {
				return;
			}
			if (newInstall) {
				setUpFirstButtons();
			}
			addPersonalPack();
		}, 3.0f);
	}

	// Draw the checkpoint or notification about checkpoint deletion.
	gameWrapper->RegisterDrawable([this](CanvasWrapper canvas) {
		Render(canvas);
	}
);

	removeLegacySettingsFile();
	refreshMenuState();
}

// The setting is for training on your own. A practice plan needs its panel, its
// messages and the quick menu in training packs too.
bool CheckpointPlugin::trainingOff() const {
	return disableTraining && !planRun.running() && !planRun.paused() && planNotice.empty();
}

bool CheckpointPlugin::enabled() {
	if (gameWrapper->IsInReplay()) {
		// Replays may be paused when checkpoints are taken.
		return true;
	}
	if (gameWrapper->IsPaused()) {
		// Don't allow checkpoint operations while paused.
		return false;
	}
	if (!trainingOff() && gameWrapper->IsInCustomTraining()) {
		return true;
	}
	if (!gameWrapper->IsInFreeplay()) {
		return false;
	}
	return !disableWorkshop || PlaylistIds(gameWrapper->GetGameEventAsServer().GetPlaylist().GetPlaylistId()) != PlaylistIds::Workshop;
}

bool CheckpointPlugin::enabledLoads() {
	if (gameWrapper->IsPaused()) {
		// Don't allow checkpoint operations while paused.
		return false;
	}
	if (gameWrapper->IsInCustomTraining()) {
		return !trainingOff() && trainingCheckpoints;
	}
	if (!gameWrapper->IsInFreeplay()) {
		return false;
	}
	return !disableWorkshop || PlaylistIds(gameWrapper->GetGameEventAsServer().GetPlaylist().GetPlaylistId()) != PlaylistIds::Workshop;
}

// In a training pack the quick menu always works, also without saved shots there.
bool CheckpointPlugin::quickMenuEnabled() {
	return enabledLoads() || (!trainingOff() && !gameWrapper->IsPaused() && gameWrapper->IsInCustomTraining());
}

void CheckpointPlugin::copyShot(std::vector<std::string> command) {
	std::string output = "";
	DodgeHistoryState dodge{};
	if (gameWrapper->IsInReplay()) {
		std::unique_ptr<GameState> gs = getReplayGameState();
		if (gs == nullptr) {
			return;
		}
		output = gs->toString();
	} else if (rewindMode) {
		cvarManager->log("Copying current position");
		output = stateToSave(dodge).toString();
	} else if (hasQuickCheckpoint) {
		cvarManager->log("Copying quick checkpoint");
		output = quickCheckpoint.toString();
		dodge = quickCheckpointDodge;
	} else if (checkpoints.size() > 0) {
		cvarManager->log("Copying checkpoint " + std::to_string(curCheckpoint + 1));
		output = checkpoints.at(curCheckpoint).toString();
		dodge = curCheckpoint < checkpointDodge.size() ? checkpointDodge[curCheckpoint] : DodgeHistoryState{};
	} else {
		cvarManager->log("No checkpoint to copy!");
		return;
	}
	output = "cpv1" + output + DodgeCheckpointStore::ToText(dodge) + ".";
	if (!writeClipboard(output)) {
		cvarManager->log("Error copying to clipboard!");
		return;
	}
	cvarManager->log("Data copied to clipboard!");
	log("Written to clipboard: " + output);
}

void CheckpointPlugin::pasteShot(std::vector<std::string> command) {
	if (!enabledLoads()) {
		return;
	}
	OpenClipboard(nullptr);
	HANDLE hData = GetClipboardData(CF_TEXT);
	if (hData == nullptr) {
		CloseClipboard();
		cvarManager->log("Error reading clipboard!");
		return;
	}
	char* pszText = static_cast<char*>(GlobalLock(hData));
	if (pszText == nullptr) {
		CloseClipboard();
		cvarManager->log("Error reading clipboard!");
		return;
	}
	std::string input(pszText);
	GlobalUnlock(hData);
	CloseClipboard();
	log("Read from clipboard: " + input);
	if (input.substr(0, 4) != "cpv1" || input[input.size() - 1] != '.') {
		cvarManager->log("Malformed checkpoint in clipboard: " + input);
		return;
	}
	input = input.substr(4, input.size() - 5);
	quickCheckpoint = GameState(input);
	quickCheckpointDodge = DodgeCheckpointStore::FromText(input); // Older copies have none.
	loadCheckpointState(quickCheckpoint, quickCheckpointDodge.valid ? &quickCheckpointDodge : nullptr);
	hasQuickCheckpoint = true;
	rewindState.justLoadedQuickCheckpoint = true;
}

void CheckpointPlugin::freezeBallUnfreezeCar(std::vector<std::string> command) {
	if (!enabledLoads() || history.size() == 0) {
		return;
	}
	if (rewindMode) {
		giveSpeedBack();
		setFrozen(false, true);
		return;
	}
	if (freezeBall) {
		setFrozen(false, false);
		latest.car = history.back().state.car;
		latest.apply(gameWrapper, showBoost);
		quickCheckpoint = latest;
		quickCheckpointDodge = history.back().dodge; // It belongs to the car, which is from that moment.
		hasQuickCheckpoint = true;
		return;
	}
	if (ignoreFreezeBall) {
		return;
	}
	latest = history.back().state;
	latest.apply(gameWrapper, false);
	setFrozen(false, true);
}

void CheckpointPlugin::mirrorState(std::vector<std::string> command) {
	if (quickMenu.open && rewindMode && quickMenuEnabled()) {
		quickMenuMove(-1);
		return;
	}
	if (!enabledLoads() || !rewindMode) {
		return;
	}
	if (rewindState.atCheckpoint && curCheckpoint < shotInfo.size()) {
		// Still the same shot, seen from the other side. The saved one doesn't change.
		const bool mirrored = !shotMirrored;
		if (!mirrorsLoads()) { // Otherwise the side is random every time.
			const auto id = shotInfo[curCheckpoint].id;
			mirrored ? (void)mirroredShots.insert(id) : (void)mirroredShots.erase(id);
		}
		const int tries = triesAtShot;
		loadShot(mirrored);
		triesAtShot = tries;
		return;
	}
	DodgeHistoryState dodge{};
	quickCheckpoint = stateToSave(dodge).mirror();
	quickCheckpointDodge = DodgeHistory::Mirror(dodge);
	rewindState.atCheckpoint = false;
	hasQuickCheckpoint = true;
	loadLatestCheckpoint();
}

void CheckpointPlugin::deleteAllCheckpoints(std::vector<std::string> command) {
	if (!cvarManager->getCvar("cpt_allow_delete_all").getBoolValue()) {
		return;
	}
	cvarManager->getCvar("cpt_allow_delete_all").setValue("0");
	backupPreset(getCurrentPresetPath(), true);
	checkpoints.resize(0);
    checkpointDodge.clear();
	shotInfo.clear();
	locks.resize(0);
	curCheckpoint = 0;
	detachFromCheckpoint();
	saveCheckpointFile();
}

void CheckpointPlugin::randCheckpoint(std::vector<std::string> command) {
	if (!enabledLoads()) {
		return;
	}
	loadRandomCheckpoint();
}

// Shots that the player chose not to practice, and copies while varied shots are off.
bool CheckpointPlugin::passesOver(size_t shot) const {
	return leftOut(shot) || (shot < shotInfo.size() && shotInfo[shot].skip);
}

// Where a shot pack starts.
size_t CheckpointPlugin::firstShot() const {
	for (size_t i = 0; i < checkpoints.size(); i++) {
		if (!passesOver(i)) {
			return i;
		}
	}
	return 0;
}

// To the next or previous shot in the list that is being practiced.
void CheckpointPlugin::stepShot(bool next) {
	const bool any = !checkpoints.empty() && !passesOver(firstShot()); // With every shot skipped, none is.
	size_t gap = deletedGap;
	do {
		curCheckpoint = next ? CheckpointCursor::Next(curCheckpoint, gap, checkpoints.size())
			: CheckpointCursor::Previous(curCheckpoint, gap, checkpoints.size());
		gap = CheckpointCursor::NO_GAP;
	} while (any ? passesOver(curCheckpoint) : leftOut(curCheckpoint)); // An exact one is never left out.
}

void CheckpointPlugin::prevCheckpoint(std::vector<std::string> command) {
	if (quickMenu.open && rewindMode && quickMenuEnabled()) {
		quickMenuChange(-1);
		return;
	}
	if (!enabledLoads() || checkpoints.size() == 0) {
		return;
	}
	if (ignorePrev && !rewindMode) {
		return;
	}
	stepShot(false); // Always the one next to it, whatever picks the shots after a try.
	followStep();
	loadCurCheckpoint();
}

void CheckpointPlugin::nextCheckpoint(std::vector<std::string> command) {
	if (quickMenu.open && rewindMode && quickMenuEnabled()) {
		quickMenuChange(1);
		return;
	}
	if (!enabledLoads() || checkpoints.size() == 0) {
		return;
	}
	if (ignoreNext && !rewindMode) {
		return;
	}
	stepShot(true);
	followStep();
	loadCurCheckpoint();
	seen.next++;
}

void CheckpointPlugin::lockCheckpoint(std::vector<std::string> command) {
	if (!enabledLoads() || !rewindMode || !rewindState.atCheckpoint) {
		return;
	}
	rewindState.deletion.cancel();
	if (locks.size() <= curCheckpoint) {
		locks.resize(curCheckpoint + 1);
	}
	if (locks[curCheckpoint]) {
		log("at cpt; unlocking: " + std::to_string(curCheckpoint + 1));
	} else {
		log("at cpt; locking: " + std::to_string(curCheckpoint + 1));
	}
	locks[curCheckpoint] = !locks[curCheckpoint];
	saveCheckpointFile();
}

double steadySeconds() {
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void CheckpointPlugin::showNotice(const std::string& text) {
	notice = text;
	noticeUntil = steadySeconds() + 3.0;
}

// Whether a button that runs cpt_do_checkpoint is down.
bool CheckpointPlugin::checkpointButtonHeld() {
	const auto held = [this](const std::string& key) {
		return isBound(key, "cpt_do_checkpoint") &&
			gameWrapper->IsKeyPressed(gameWrapper->GetFNameIndexByString(key));
	};
	const std::string configured = cvarManager->getCvar("cpt_do_checkpoint_key").getStringValue();
	if (held(configured)) {
		checkpointButton = configured;
		return true;
	}
	// The user may have bound another controller button by hand.
	const std::string pressed = pressedControllerButton();
	if (held(pressed)) {
		checkpointButton = pressed;
		return true;
	}
	return false;
}

std::string CheckpointPlugin::checkpointButtonName() {
	const std::string key = isBound(checkpointButton, "cpt_do_checkpoint") ? checkpointButton : boundKey("cpt_do_checkpoint");
	return key.empty() ? "" : friendlyKey(key);
}

void CheckpointPlugin::deleteCurCheckpoint() {
	if (curCheckpoint >= checkpoints.size()) {
		return;
	}
	log("at cpt; removing: " + std::to_string(curCheckpoint + 1));
	std::vector<bool> removed(checkpoints.size(), false);
	removed[curCheckpoint] = true;
	deleteShots(removed);
	seen.deleted++;
}

// Deletes the flagged shots and remembers the list for undoDelete(). A deleted
// shot that is on screen stays there.
bool CheckpointPlugin::deleteShots(const std::vector<bool>& removed) {
	checkpointDodge.resize(checkpoints.size());
	locks.resize(checkpoints.size());
	if (std::count(removed.begin(), removed.end(), true) > 1) {
		backupPreset(getCurrentPresetPath(), true);
	}
	shotInfo.resize(checkpoints.size());
	deletedShots.before = {checkpoints, checkpointDodge, locks, shotInfo};
	deletedShots.order = ShotOrder::Without(removed);
	deletedShots.position = {curCheckpoint, deletedGap};
	deletedShots.shown = latest;
	deletedShots.number.clear();
	const auto first = std::find(removed.begin(), removed.end(), true);
	if (first != removed.end()) {
		deletedShots.number = shotNumber(static_cast<size_t>(first - removed.begin()));
	}
	const bool onScreen = rewindMode && rewindState.atCheckpoint && removed[curCheckpoint];
	deletedShots.onScreen = onScreen;
	deletedShots.mirrored = onScreen && shotMirrored;
	if (onScreen) {
		rewindState.atCheckpoint = false;
	}
	const bool saved = applyShotOrder(deletedShots.order);
	deletedShots.revision = shotsRevision;
	if (onScreen) {
		rewindState.justDeletedCheckpoint = true;
		notice.clear();
		ignoreUntilReleased = checkpointButtonHeld();
	}
	return saved;
}

// Also true when the deleted shot was played and then loaded again.
bool CheckpointPlugin::showingDeletedShot() {
	return rewindMode && deletedShots.onScreen && deletedShots.revision == shotsRevision && deletedGap != CheckpointCursor::NO_GAP &&
		(rewindState.justDeletedCheckpoint || (rewindState.justLoadedQuickCheckpoint &&
			DodgeCheckpointStore::Fingerprint(latest) == DodgeCheckpointStore::Fingerprint(deletedShots.shown)));
}

// Puts the checkpoint that was just deleted back in its old place.
// Puts back the exact list from before the last delete.
bool CheckpointPlugin::undoDelete() {
	const bool showing = showingDeletedShot();
	const size_t restored = deletedShots.before.shots.size() - checkpoints.size();
	const auto position = ShotOrder::AfterUndo(deletedShots.order, deletedShots.position, {curCheckpoint, deletedGap});
	for (size_t i = 0; i < deletedShots.order.size() && i < shotInfo.size(); i++) {
		deletedShots.before.info[deletedShots.order[i]] = shotInfo[i]; // Keep names and scores from after the delete.
	}
	shotInfo = std::move(deletedShots.before.info);
	checkpoints = std::move(deletedShots.before.shots);
	checkpointDodge = std::move(deletedShots.before.dodge);
	locks = std::move(deletedShots.before.locks);
	deletedShots.revision = -1;
	curCheckpoint = position.current;
	deletedGap = position.gap;
	rewindState.deletion.cancel();
	if (showing) {
		rewindState.atCheckpoint = true;
		shotMirrored = deletedShots.mirrored;
		rewindState.justDeletedCheckpoint = false;
		rewindState.justLoadedQuickCheckpoint = false;
		hasQuickCheckpoint = false;
	}
	ignoreUntilReleased = checkpointButtonHeld(); // This press must not start a new deletion.
	const bool saved = saveCheckpointFile();
	showNotice(restored == 1 && showing ? "Shot " + shotNumber(curCheckpoint) + " restored" :
		std::to_string(restored) + (restored == 1 ? " shot restored" : " shots restored"));
	return saved;
}

// Follows the button while the user holds it to delete a checkpoint.
void CheckpointPlugin::updateDelete() {
	if (ignoreUntilReleased && !checkpointButtonHeld()) {
		ignoreUntilReleased = false;
	}
	if (!rewindState.deletion.active()) {
		return;
	}
	if (!rewindMode || !rewindState.atCheckpoint) {
		rewindState.deletion.cancel();
		return;
	}
	const bool wasHolding = rewindState.deletion.holding();
	switch (rewindState.deletion.update(checkpointButtonHeld(), steadySeconds())) {
	case DeleteConfirm::Result::Delete:
		deleteCurCheckpoint();
		break;
	case DeleteConfirm::Result::Cancelled:
		if (wasHolding && !checkpointButtonName().empty()) {
			showNotice("Hold " + checkpointButtonName() + " to delete this shot");
		}
		break;
	case DeleteConfirm::Result::None:
		break;
	}
}

// The frozen moment as it should be saved, with its flip. That is always kept, also if the
// player doesn't use it: the setting only decides what happens when resuming.
GameState CheckpointPlugin::stateToSave(DodgeHistoryState& dodge) {
    GameState saved = latest;
    // A persisted dodge must correspond to the EXACT stored physics state,
    // not the interpolated rewind preview (which may blend velocities).
    if (rewindState.justLoadedQuickCheckpoint &&
        quickCheckpointDodge.valid) {
        // Saving a quick checkpoint preserves its already matched dodge state.
        saved = quickCheckpoint;
        dodge = quickCheckpointDodge;
    } else if (rewindState.atCheckpoint || rewindState.justDeletedCheckpoint) {
        dodge = selectedCheckpointDodge; // Matches the shot on screen.
    } else if (!history.empty() &&
        ResumeFrameSelection::Eligible(rewindState.atCheckpoint,
            rewindState.justLoadedQuickCheckpoint,
            rewindState.justDeletedCheckpoint, rewindState.deletion.active())) {
        const double target = std::clamp(
            history.back().timestamp + static_cast<double>(rewindState.virtualTimeOffset),
            history.front().timestamp, history.back().timestamp);
        const auto i = ShotHistory::ResumeIndex(history, target);
        if (history[i].dodge.valid) {
            saved = history[i].state;
            dodge = history[i].dodge;
        }
    }
    return saved;
}

void CheckpointPlugin::doCheckpoint(std::vector<std::string> command) {
	{
		if (!enabled()) {
			return;
		}
		if (gameWrapper->IsInReplay()) {
			std::unique_ptr<GameState> gs = getReplayGameState();
			if (gs == nullptr) {
				return;
			}
			cvarManager->log("adding checkpoint " + std::to_string(checkpoints.size() + 1));
			checkpoints.push_back(*gs);
            checkpointDodge.emplace_back(); // Replays provide no live dodge component.
			shotInfo.emplace_back();
			saveCheckpointFile();
			return;
		}
		if (gameWrapper->IsInCustomTraining() && !trainingCheckpoints && !(quickMenu.open && rewindMode)) {
			// Only support loading the quick checkpoint for now.
			if (hasQuickCheckpoint) {
				loadLatestCheckpoint();
			}
			return;
		}
		if (!rewindMode) {
			loadForPlay();
			return;
		}
		if (round.justReset(steadySeconds()) && !quickMenu.open) {
			return; // Meant to bring the shot back, which just happened by itself.
		}
		if (quickMenu.open) {
			quickMenuMove(1);
			return;
		}
		if (countdownEnd > 0) { // Stop the countdown and stay on the shot.
			countdownEnd = 0;
			return;
		}
		hasQuickCheckpoint = false;
		if (rewindState.atCheckpoint) { // Delete the current checkpoint we are at.
			if (disableDeleteOnDpadDown) {
				// Deleting via the checkpoint binding (cpt_do_checkpoint) is disabled.
				rewindState.deletion.cancel();
				log("at cpt; delete disabled by cpt_disable_delete_on_dpad_down");
				return;
			}
			if (locks.size() > curCheckpoint && locks[curCheckpoint]) {
				showNotice("Shot " + shotNumber(curCheckpoint) + " is locked");
				log("at cpt but locked: " + std::to_string(curCheckpoint + 1));
				return;
			}
			if (ignoreUntilReleased) {
				return;
			}
			if (rewindState.deletion.press(steadySeconds()) == DeleteConfirm::Result::Delete) {
				deleteCurCheckpoint();
			}
			return;
		}
		if (showingDeletedShot()) { // Put it back in its old place instead of at the end.
			if (!ignoreUntilReleased) {
				undoDelete();
			}
			return;
		}
		// Add a new checkpoint here.
		log("adding checkpoint " + std::to_string(checkpoints.size() + 1));
        curCheckpoint = checkpoints.size();
        deletedGap = CheckpointCursor::NO_GAP;
        DodgeHistoryState savedDodge{};
        const GameState saved = stateToSave(savedDodge);
        checkpoints.push_back(saved);
        checkpointDodge.push_back(savedDodge);
		shotInfo.emplace_back();
        saveCheckpointFile();
        loadGameState(saved, savedDodge.valid ? &savedDodge : nullptr);
        rewindState.atCheckpoint = true;
		seen.saved++;
	}
}

void CheckpointPlugin::registerVarianceCVars() {
	cvarManager->registerCvar("cpt_variance_car_dir", "0", "If set, randomly vary car's direction when resuming", true, true, 0, true, 30, true);
	cvarManager->registerCvar("cpt_variance_car_spd", "0", "If set, randomly vary car's speed when resuming", true, true, 0, true, 50, true);
	cvarManager->registerCvar("cpt_variance_car_rot", "0", "If set, randomly vary car's rotation when resuming", true, true, 0, true, 10, true);
	cvarManager->registerCvar("cpt_variance_ball_dir", "0", "If set, randomly vary ball's direction when resuming", true, true, 0, true, 30, true);
	cvarManager->registerCvar("cpt_variance_ball_spd", "0", "If set, randomly vary ball's speed when resuming", true, true, 0, true, 50, true);
	cvarManager->registerCvar("cpt_variance_ball_rot", "0", "If set, randomly vary ball's rotation when resuming", true, true, 0, true, 10, true);
	cvarManager->registerCvar("cpt_variance_tot", "0", "Total variance applied to all factors (range)", true, true, 0, true, 50, true);
}

void CheckpointPlugin::onUnload() {
    pluginAlive.reset();
    attempt.cancel();
    flushShotInfo();
    unshareKeys();
    clearOverlayInput();
    resetFlipAngle();
}

void CheckpointPlugin::loadLatestCheckpoint() {
	if (hasQuickCheckpoint) {
		log("loading quick checkpoint");
		loadCheckpointState(quickCheckpoint, quickCheckpointDodge.valid ? &quickCheckpointDodge : nullptr);
		hasQuickCheckpoint = true;
		rewindState.justLoadedQuickCheckpoint = true;
		return;
	}
	if (checkpoints.size() > 0) {
		log("loading checkpoint " + std::to_string(curCheckpoint+1));
		loadCurCheckpoint();
		return;
	}
	log("no checkpoint to load");
	rewindState.virtualTimeOffset = 0;
	rewindState.holdingFor = 0;
}

void CheckpointPlugin::loadRandomCheckpoint() {
	if (checkpoints.size() == 0) {
		return;
	}
	hasQuickCheckpoint = false;
	curCheckpoint = rand() % checkpoints.size();
	if (passesOver(curCheckpoint)) {
		stepShot(true);
	}
	loadLatestCheckpoint();
}

// Keeps the frozen state on screen when its checkpoint is no longer in the list,
// by turning it into a quick checkpoint. Otherwise rewind mode would jump to
// the recorded history.
void CheckpointPlugin::detachFromCheckpoint() {
	if (rewindMode && (rewindState.atCheckpoint || rewindState.justDeletedCheckpoint)) {
		quickCheckpoint = latest;
		quickCheckpointDodge = selectedCheckpointDodge;
		rewindState.justLoadedQuickCheckpoint = true;
	}
	rewindState.atCheckpoint = false;
	rewindState.justDeletedCheckpoint = false;
	rewindState.deletion.cancel();
	deletedGap = CheckpointCursor::NO_GAP;
}

// Loads the shots of the preset that was just selected.
// A moment the player froze stays, so it can be saved in another preset. A saved
// shot of the old preset doesn't: the save button would add it to the new one.
void CheckpointPlugin::switchPreset() {
	const bool onShot = rewindMode && rewindState.atCheckpoint;
	const size_t shot = curCheckpoint;
	const size_t count = checkpoints.size();
	const auto key = onShot && shot < count ? ShotInfoStore::Fingerprint(checkpoints[shot]) : 0;
	attempt.cancel();
	if (planRun.running() || preparing) {
		keepShotsReady();
	} else {
		flushShotInfo();
	}
	curCheckpoint = 0;
	triesAtShot = 0;
	shotLoaded = false;
	if (!onShot) {
		detachFromCheckpoint();
	}
	loadCheckpointFile();
	curCheckpoint = firstShot();
	if (!onShot) {
		return;
	}
	rewindState.deletion.cancel();
	deletedGap = CheckpointCursor::NO_GAP;
	if (shot < count && checkpoints.size() == count && ShotInfoStore::Fingerprint(checkpoints[shot]) == key) {
		curCheckpoint = shot; // Renamed or duplicated: still the same shot.
		shotLoaded = true;
	} else if (!checkpoints.empty() && enabledLoads()) {
		loadCurCheckpoint();
	} else if (quickMenu.open && enabledLoads()) {
		rewindState.atCheckpoint = false; // Still choosing a preset. See cpt_freeze.
	} else {
		releaseShot();
	}
}

// Back to playing, without keeping the shot that was on screen.
void CheckpointPlugin::releaseShot() {
	giveSpeedBack();
	quickMenu.open = false;
	quickMenu.away = false;
	countdownEnd = 0;
	rewindState.atCheckpoint = false;
	rewindState.justLoadedQuickCheckpoint = false;
	hasQuickCheckpoint = false;
	playingFromCheckpoint = false;
	setFrozen(false, false);
}

void CheckpointPlugin::loadCurCheckpoint() {
	loadShot(mirrorsLoads() ? rand() % 2 == 0 :
		curCheckpoint < shotInfo.size() && mirroredShots.count(shotInfo[curCheckpoint].id) > 0);
}

// Loads the current shot, on its own side or on the other one.
void CheckpointPlugin::loadShot(bool mirrored) {
    deletedGap = CheckpointCursor::NO_GAP;
    auto checkpoint = checkpoints.at(curCheckpoint);
    if (mirrored) checkpoint = checkpoint.mirror();
	DodgeHistoryState dodge = curCheckpoint < checkpointDodge.size() ? checkpointDodge[curCheckpoint] : DodgeHistoryState{};
	if (mirrored && dodge.valid) {
		dodge = DodgeHistory::Mirror(dodge);
	}
	const int vary = playsVaried() && curCheckpoint < shotInfo.size() ? shotInfo[curCheckpoint].vary : 0;
	const bool varied = vary > 0 && !(dodge.valid && dodge.active); // A flip in progress has to match its shot exactly.
	if (varied) {
		const auto any = [] { return rand() * 2.0f / RAND_MAX - 1.0f; };
		Variation::VaryStart(checkpoint.car.actorState, vary, any(), any(), any(),
			Variation::Carries(checkpoint.car.actorState, checkpoint.ball));
	}
	loadCheckpointState(checkpoint, dodge.valid ? &dodge : nullptr);
	rewindState.atCheckpoint = true;
	shotVaried = varied;
	shotLoaded = true;
	shotMirrored = mirrored;
	ghostKey = showGhost ? ShotInfoStore::Fingerprint(checkpoints[curCheckpoint]) : 0;
}

void CheckpointPlugin::loadCheckpointState(const GameState& state, const DodgeHistoryState* dodge) {
	loadGameState(state, dodge);
	// This runs once per checkpoint load, not while scrubbing or recording.
	// Use BakkesMod's built-in field-pad respawn (not the car's boost amount).
	if (respawnBoostOnCheckpoint && gameWrapper->IsInFreeplay() &&
		!gameWrapper->IsInCustomTraining() && !gameWrapper->IsInOnlineGame()) {
		ServerWrapper server = gameWrapper->GetGameEventAsServer();
		if (server) {
			server.ResetPickups();
		}
	}
}

void CheckpointPlugin::loadGameState(const GameState& state, const DodgeHistoryState* dodge) {
	finishAttempt();
	saveTimer.clear();
	nextTry.cancel();
	countdownEnd = 0;
	triesAtShot = 0;
	shotLoaded = false;
	shotMirrored = false;
	shotVaried = false;
	latest = state;
    selectedCheckpointDodge = dodge ? *dodge : DodgeHistoryState{};
    historyBoundaryPending = true;
    // A v1 checkpoint cannot tell us the most recent flip. An active v2-sidecar
    // dodge can supply its angle; invalid data is published as invalid.
    publishFlipAngle(FlipAngleBridge::FromActiveDodge(selectedCheckpointDodge));
	if (gameWrapper->IsInFreeplay() || gameWrapper->IsInCustomTraining()) {
		// After a goal there may be no ball, and the game is about to start a new round.
		if (round.over() || gameWrapper->GetGameEventAsServer().GetBall().IsNull() || (gameWrapper->IsInFreeplay() &&
				cvarManager->getCvar("sv_soccar_enablegoal").getBoolValue())) {
			resetRound();
		}
	}
	latest.apply(gameWrapper, false);
	rewindState.virtualTimeOffset = 0;
	rewindState.holdingFor = 0;
	setFrozen(true, true);
	rewindState.atCheckpoint = false;
	hasQuickCheckpoint = false;
	rewindState.justDeletedCheckpoint = false;
	rewindState.justLoadedQuickCheckpoint = false;
	rewindState.deletion.cancel();
	notice.clear();
	rewindState.buttonsDown = 0x7f;
	playingFromCheckpoint = true; // not playing yet but must resume eventually.
}

// Same as the reset button of the game.
void CheckpointPlugin::resetRound() {
	round.beginReset(steadySeconds());
	gameWrapper->GetGameEventAsServer().PlayerResetTraining();
	round.endReset();
}

// Stop holding the car and the ball: the game put new ones on the field.
void CheckpointPlugin::letGo() {
	heldStill = false;
	finishAttempt();
	saveTimer.clear();
	nextTry.cancel();
	countdownEnd = 0;
	quickMenu.open = false;
	quickMenu.away = false;
	playingFromCheckpoint = false;
	setFrozen(false, false);
	dodgeExpiration = 0.0;
}

// The ball exploded. Without a reset, the game would start its own round in 3 seconds.
void CheckpointPlugin::roundEnded(bool loadNext) {
	if (!gameWrapper->IsInFreeplay() && !gameWrapper->IsInCustomTraining()) {
		return;
	}
	ServerWrapper sw = gameWrapper->GetGameEventAsServer();
	if (!sw) {
		return;
	}
	const auto action = round.ended(rewindMode, rewindMode && sw.IsInGoal(latest.ball.location), loadNext);
	if (action == RoundTracker::Action::None) {
		return;
	}
	if (action == RoundTracker::Action::LoadNext && goalWait > 0 && gameWrapper->IsInFreeplay()) {
		nextTry.wait(steadySeconds(), goalWait); // See Render().
		return;
	}
	// Not from inside the goal itself: let the game finish that first.
	std::weak_ptr<bool> alive = pluginAlive;
	gameWrapper->SetTimeout([this, alive, action](GameWrapper*) {
		if (alive.expired() || !round.over() ||
			(!gameWrapper->IsInFreeplay() && !gameWrapper->IsInCustomTraining()) ||
			!gameWrapper->GetGameEventAsServer()) {
			return;
		}
		if (rewindMode) {
			resetRound(); // The frozen shot is put back on the next frame.
		} else if (action == RoundTracker::Action::LoadNext && playingFromCheckpoint) {
			loadNextTry();
		}
	}, 0.01f);
}

// After a goal, a save, or when the ball lands.
void CheckpointPlugin::loadNextTry() {
	if (planRun.running() || practiceMode != Practice::SameShot || !nextInsteadOfReset) {
		loadForPlay();
		return;
	}
	if (!hasQuickCheckpoint && checkpoints.size() > 0) {
		if (randomizeLoads) {
			loadRandomCheckpoint();
			return;
		}
		stepShot(true);
		loadCurCheckpoint();
		return;
	}
	loadLatestCheckpoint();
}

void CheckpointPlugin::OnPreAsync(std::string funcName)
{
    if (!gameWrapper->IsInFreeplay() && !gameWrapper->IsInCustomTraining()) {
        history.clear();
        trackedServerAddress = 0;
        historyBoundaryPending = true;
        clearOverlayInput();
        resetFlipAngle();
        if (planTrip.active()) planTrip.left();
        if (importTrip.active()) importTrip.left();
        return;
    }
	ServerWrapper sw = gameWrapper->GetGameEventAsServer();
    if (!sw) return;
    const bool customTraining = gameWrapper->IsInCustomTraining();
    if (trackedServerAddress != sw.memory_address || trackedCustomTraining != customTraining) {
        attempt.cancel();
        saveTimer.clear();
        nextTry.cancel();
        flushShotInfo();
        countdownEnd = 0;
        shotLoaded = false;
        quickMenu.open = false;
        history.clear();
        physicsInputPairer.reset();
        trackedCarAddress = 0;
        lastInputGameTime = -1.0f;
        lastRecordTime = sw.GetSecondsElapsed();
        historyBoundaryPending = true;
        hasQuickCheckpoint = false;
        playingFromCheckpoint = false;
        dodgeExpiration = 0.0f;
        setFrozen(false, false);
        round.leave();
        resetFlipAngle();
        packMenuUsed = false;
        planLeft();
        if (planHint) {
            pausePlan("Your plan is paused");
        }
        trackedServerAddress = sw.memory_address;
        trackedCustomTraining = customTraining;
    }
	if (keysShared != (customTraining && !trainingOff() && (trainingCheckpoints || packMenuUsed))) { // Once per training pack.
		keysShared ? unshareKeys() : shareKeys();
	}
	if (customTraining && round.changedShot(GameEditorWrapper(sw.memory_address).GetActiveRoundNumber())) {
		letGo();
	}
	if (sw.GetBall().IsNull() || sw.GetGameCar().IsNull()) {
        clearOverlayInput();
		return;
	}
	if (planTrip.active()) {
		updateTrip();
	}
	if (importTrip.active()) {
		updateImport();
	}

	updateDelete();
	if (rewindMode) {
		if (rewind(sw)) {
			const GameState shot = applyVariance(latest);
			(holdStill ? HoldStill::Held(shot) : shot).apply(gameWrapper, showBoost);
			heldStill = holdStill;
		}
    }
}

void CheckpointPlugin::breakRecordingSegment(float gameTime) {
    physicsInputPairer.reset();
    // Keep earlier shots in rewind history; the next frame starts a new segment.
    historyBoundaryPending = true;
    lastRecordTime = gameTime;
    dodgeExpiration = 0.0f;
    resetFlipAngle();
    clearOverlayInput();
}

// Called at the physics rate, independently of PlayerMove and rendering.
// The input supplied during frame N produces the state visible at frame N+1.
void CheckpointPlugin::OnVehicleInput(CarWrapper car, void* params)
{
    if (!car || params == nullptr || rewindMode ||
        (!gameWrapper->IsInFreeplay() && !gameWrapper->IsInCustomTraining()) ||
        gameWrapper->IsPaused()) {
        physicsInputPairer.reset();
        trackedCarAddress = 0;
        lastInputGameTime = -1.0f;
        return;
    }

    ServerWrapper sw = gameWrapper->GetGameEventAsServer();
    if (!sw || trackedServerAddress != sw.memory_address ||
        trackedCustomTraining != gameWrapper->IsInCustomTraining()) return;
    const CarWrapper localCar = sw.GetGameCar();
    if (!localCar || localCar.memory_address != car.memory_address) {
        // Do not disturb the local player's pending pair for other cars.
        return;
    }
    if (sw.GetBall().IsNull()) {
        historyBoundaryPending = true;
        physicsInputPairer.reset();
        return;
    }
    auto engine = gameWrapper->GetEngine();
    if (!engine) {
        physicsInputPairer.reset();
        return;
    }

    const float gameTime = sw.GetSecondsElapsed();
    const auto physicsFrame = static_cast<std::int64_t>(engine.GetPhysicsFrame());
    if ((trackedCarAddress != 0 && trackedCarAddress != car.memory_address) ||
        (lastInputGameTime >= 0.0f && gameTime < lastInputGameTime)) {
        breakRecordingSegment(gameTime);
    }
    trackedCarAddress = car.memory_address;
    lastInputGameTime = gameTime;

    const auto outcome = physicsInputPairer.observe(
        physicsFrame, *static_cast<const ControllerInput*>(params));
    if (outcome.kind == PhysicsInputPairing::Kind::Gap) {
        ++skippedPhysicsFrames; // Do not invent the input for a missing step.
    } else if (outcome.kind == PhysicsInputPairing::Kind::Reset) {
        breakRecordingSegment(gameTime);
    } else if (outcome.kind == PhysicsInputPairing::Kind::Matched) {
        // The observed state belongs to this physics frame; the matched input
        // was supplied for the immediately preceding physics frame.
        record(sw, outcome.input, physicsFrame);
    }
}

// Use the same tested capture/restore helpers as the portable mock-SDK tests.
DodgeHistoryState CheckpointPlugin::captureDodgeHistory(CarWrapper car) {
    return DodgeHistory::Capture(car);
}
bool CheckpointPlugin::restoreDodgeHistory(CarWrapper car, const DodgeHistoryState& state) {
    return DodgeHistory::Restore(car, state);
}

// Returns true if we need to apply the state again.
bool CheckpointPlugin::rewind(ServerWrapper sw) {
    if (history.empty()) {
        clearOverlayInput();
        return false;
    }
    const ControllerInput ci = sw.GetGameCar().GetInput();
    const float currentTime = sw.GetSecondsElapsed();
    const float elapsed = std::min(currentTime - lastRewindTime, 0.03f);
    if (elapsed < 0.0f) {
        lastRewindTime = currentTime;
        lastRecordTime = std::min(lastRecordTime, currentTime); // Or no button would resume.
        return false;
    }
    // PlayerMove is independent of the 120 Hz physics recorder; no 10 ms throttle.
    lastRewindTime = currentTime;
    const int buttonsDown = (abs(ci.Throttle) > 0.1f ? 0x01 : 0) |
        (abs(ci.Roll) > 0.1f ? 0x02 : 0) |
        (ci.Handbrake ? 0x04 : 0) |
        (ci.Jump ? 0x08 : 0) |
        (ci.ActivateBoost ? 0x10 : 0) |
        (ci.HoldingBoost ? 0x20 : 0) |
        (rewindState.showingCheckpoint() && abs(ci.Steer) >= .05f ? 0x40 : 0) |
        ((rewindState.showingCheckpoint() || abs(ci.Pitch) >= .7f) && abs(ci.Pitch) >= .05f ? 0x80 : 0);

    bool countdownDone = false;
    if (countdownEnd > 0) {
        countdownLeft = countdownEnd - currentTime;
        // The clock can jump when the game resets, so don't trust a wait that is too long.
        if (countdownLeft > 0 && countdownLeft <= countdownSeconds + 0.5f) {
            rewindState.buttonsDown = buttonsDown;
            clearOverlayInput();
            return true;
        }
        countdownEnd = 0;
        countdownDone = true;
    }

    if (buttonsDown != 0 || countdownDone) {
        if (countdownDone || (buttonsDown > rewindState.buttonsDown && currentTime - lastRecordTime > .1f) ||
            currentTime - lastRecordTime > .5f) {
            if (trackedCustomTraining && round.waitForStart(sw.GetbRoundActive() != 0, steadySeconds())) {
                if (countdownDone) countdownEnd = currentTime;
                return true;
            }
            log("resuming...");
            quickMenu.open = false;
            quickMenu.away = false;
            // In legacy mode this branch remains behaviorally unchanged.
            // Enhanced mode uses one actual recorded physics frame, rather
            // than an interpolated position/velocity/dodge component.
            bool exactHistoryFrame = false;
            std::size_t resumeIndex = 0;
            DodgeHistoryState resumeDodge{};
            if (restoreActiveDodge) {
                if (rewindState.showingCheckpoint()) {
                    // Old .data / cpv1 presets have no metadata: remain fully legacy.
                    resumeDodge = rewindState.justLoadedQuickCheckpoint
                        ? quickCheckpointDodge : selectedCheckpointDodge;
                } else if (ResumeFrameSelection::Eligible(
                               rewindState.atCheckpoint, rewindState.justLoadedQuickCheckpoint,
                               rewindState.justDeletedCheckpoint, rewindState.deletion.active()) &&
                           !history.empty()) {
                    const double target = std::clamp(
                        history.back().timestamp + static_cast<double>(rewindState.virtualTimeOffset),
                        history.front().timestamp, history.back().timestamp);
                    resumeIndex = ShotHistory::ResumeIndex(history, target);
                    if (history[resumeIndex].dodge.valid) {
                        latest = history[resumeIndex].state;
                        resumeDodge = history[resumeIndex].dodge;
                        exactHistoryFrame = true;
                    }
                }
            }
            const bool enhanced = ResumeFrameSelection::ShouldEnhance(restoreActiveDodge, resumeDodge.valid);
            // Adopt the last flip at the exact point we are resuming, not a
            // later flip recorded before rewind. Does not modify physical state.
            if (rewindState.showingCheckpoint()) {
                const DodgeHistoryState& saved = rewindState.justLoadedQuickCheckpoint
                    ? quickCheckpointDodge : selectedCheckpointDodge;
                flipAngleTracker.adopt(FlipAngleBridge::FromActiveDodge(saved));
            } else if (!history.empty()) {
                const std::size_t i = exactHistoryFrame ? resumeIndex : historyCursorIndex();
                flipAngleTracker.adopt(history[i].lastFlipAngle);
            }
            setFrozen(false, false); // Also invalidates the optional overlay playback feed.
            publishFlipAngle(flipAngleTracker.last());
            if (enhanced) {
                // Apply the authoritative full physical state once at resume.
                // No additional state apply is performed for old checkpoints.
                applyVariance(latest).apply(gameWrapper, showBoost);
                auto liveCar = sw.GetGameCar();
                const bool appliedDodge = restoreDodgeHistory(liveCar, resumeDodge);
                if (debugDodgeResume && liveCar) {
                    const Vector expected = latest.car.actorState.angVelocity;
                    const Vector actual = liveCar.GetAngularVelocity();
                    cvarManager->log(
                        "[DodgeResume] exact=" + std::to_string(exactHistoryFrame) +
                        " component=" + std::to_string(appliedDodge) +
                        " active=" + std::to_string(resumeDodge.active) +
                        " time=" + std::to_string(resumeDodge.activityTime) +
                        " expectedAngVel=(" + std::to_string(expected.X) + "," +
                        std::to_string(expected.Y) + "," + std::to_string(expected.Z) + ")" +
                        " readbackAngVel=(" + std::to_string(actual.X) + "," +
                        std::to_string(actual.Y) + "," + std::to_string(actual.Z) + ")");
                }
            }
            const bool waited = round.takeWaited();
            if (enhanced) {
                heldStill = false; // It has its speed again.
            } else if (waited) {
                applyVariance(latest).apply(gameWrapper, showBoost); // The game just launched its own ball.
                heldStill = false;
            } else {
                giveSpeedBack();
            }
            lastRecordTime = currentTime; // Exclude the frozen duration from recorded time.
            ballWatch.start(currentTime);
            dodgeExpiration = (latest.car.hasDodge && latest.car.lastJumped != -1)
                ? currentTime + MAX_DODGE_TIME - latest.car.lastJumped : 0.0f;
            if (rewindState.atCheckpoint) {
                startAttempt();
            } else {
                log("quick checkpoint taken");
                hasQuickCheckpoint = true;
                if (!enhanced) {
                    latest = stateToSave(resumeDodge); // Keeps the flip, for saving it later.
                }
                quickCheckpoint = latest;
                quickCheckpointDodge = resumeDodge;
                if (deleteFutureHistory) {
                    // Enhanced mode can select the next sample when closer;
                    // retain its exact physics state if used for resume.
                    history.truncate(exactHistoryFrame ? resumeIndex + 1 :
                        historyCursorIndex() + 1);
                }
            }
            return false;
        }
        rewindState.buttonsDown = buttonsDown;
        if (!rewindState.showingCheckpoint())
            selectHistoryFrame();
        return true;
    }
    rewindState.buttonsDown = buttonsDown;

    if (abs(ci.Steer) >= .05f) {
        rewindState.deletion.cancel();
        rewindState.atCheckpoint = false;
        rewindState.justLoadedQuickCheckpoint = false;
        rewindState.justDeletedCheckpoint = false;
        if (ci.Steer < -.95f && rewindState.holdingFor <= 0.0f)
            rewindState.holdingFor -= elapsed;
        else if (ci.Steer > .95f && rewindState.holdingFor >= 0.0f)
            rewindState.holdingFor += elapsed;
        else
            rewindState.holdingFor = 0.0f;
        const float factor = std::clamp(abs(rewindState.holdingFor) * 2.0f, 1.0f, 10.0f);
        const float delta = factor * elapsed * ci.Steer;
        const double historySpan = history.back().timestamp - history.front().timestamp;
        rewindState.virtualTimeOffset = std::clamp(
            rewindState.virtualTimeOffset + delta, -static_cast<float>(historySpan), 0.0f);
    }
    if (!rewindState.showingCheckpoint())
        selectHistoryFrame();
    else
        clearOverlayInput();
    return true;
}

// The timeline indexes real elapsed recording timestamps, rather than assuming
// equidistant history frames, so delayed/missed callbacks do not distort scrubbing.
std::size_t CheckpointPlugin::historyCursorIndex() const {
    if (history.empty()) return 0;
    const double target = std::clamp(
        history.back().timestamp + static_cast<double>(rewindState.virtualTimeOffset),
        history.front().timestamp, history.back().timestamp);
    return HistoryTimeline::IndexAt(history, target);
}

void CheckpointPlugin::publishFlipAngle(const FlipAngleBridge::Sample& sample) {
    if (flipPublished && sample == publishedFlip) return; // Nearly always: nothing is written out as text then.
    flipPublished = true;
    publishedFlip = sample;
    auto valid = cvarManager->getCvar("cpt_overlay_last_flip_valid");
    auto degrees = cvarManager->getCvar("cpt_overlay_last_flip_angle");
    auto payload = cvarManager->getCvar("cpt_overlay_last_flip");
    if (!valid.IsNull()) valid.setValue(sample.valid ? 1 : 0);
    if (!degrees.IsNull()) degrees.setValue(sample.valid ? sample.degrees : 0.0f);
    auto stick = cvarManager->getCvar("cpt_overlay_last_flip_stick");
    if (!stick.IsNull()) stick.setValue(FlipAngleBridge::EncodeStick(sample));
    if (!payload.IsNull()) payload.setValue(FlipAngleBridge::Encode(sample));
}

void CheckpointPlugin::resetFlipAngle() {
    flipAngleTracker.reset();
    publishFlipAngle({});
}

void CheckpointPlugin::clearOverlayInput() {
    publishedIndex = static_cast<std::size_t>(-1);
    auto active = cvarManager->getCvar("cpt_overlay_history_active");
    if (!active.IsNull() && active.getBoolValue()) active.setValue(false);
}

void CheckpointPlugin::selectHistoryFrame() {
    if (!rewindMode || history.empty() || rewindState.showingCheckpoint()) {
        clearOverlayInput();
        return;
    }
    const std::size_t current = historyCursorIndex();
    const double target = std::clamp(
        history.back().timestamp + static_cast<double>(rewindState.virtualTimeOffset),
        history.front().timestamp, history.back().timestamp);
    if (current + 1 < history.size() && !history[current + 1].startsSegment) {
        const auto& earlier = history[current];
        const auto& later = history[current + 1];
        const double duration = later.timestamp - earlier.timestamp;
        const float alpha = duration > 0.0
            ? static_cast<float>(std::clamp((target - earlier.timestamp) / duration, 0.0, 1.0))
            : 0.0f;
        // GameState's historical interpolation constructor weights its FIRST
        // argument by percent (i.e., inverse of conventional lerp alpha).
        latest = GameState(earlier.state, later.state, 1.0f - alpha);
    } else {
        latest = history[current].state;
    }
    // The cached last flip belongs to the selected historical frame, so
    // scrubbing backward past a flip removes it and forward restores it.
    publishFlipAngle(history[current].lastFlipAngle);
    // Digital button events are sampled; never interpolate jump/boost/etc.
    auto active = cvarManager->getCvar("cpt_overlay_history_active");
    auto payload = cvarManager->getCvar("cpt_overlay_history_input");
    if (!active.IsNull() && !payload.IsNull() &&
        (current != publishedIndex || !active.getBoolValue())) {
        payload.setValue(OverlayInputProtocol::Encode(OverlayInputProtocol::FromControllerInput(history[current].input)));
        active.setValue(true);
        publishedIndex = current;
    }
}

void CheckpointPlugin::record(ServerWrapper sw, const ControllerInput& appliedInput, std::int64_t resultPhysicsFrame)
{
	const float currentTime = sw.GetSecondsElapsed();
    float elapsed = currentTime - lastRecordTime;
    if (elapsed < 0.0f) {
        breakRecordingSegment(currentTime);
        return; // Re-seed input pairing after the clock discontinuity.
    }
    if (elapsed <= 0.0f || (snapshotInterval > 0.0f && elapsed < snapshotInterval))
        return;
	// This cannot be event-based since goals may be disabled.
	if (playingFromCheckpoint && !round.over() && !nextTry.waiting() && (resetOnGoal || resetOnBallGround)) {
		auto ball = sw.GetBall();
		if (ball.IsNull()) {
			return;
		}
		auto ballLoc = ball.GetLocation();
		auto ballRad = ball.GetRadius();
		const bool inGoal = resetOnGoal && ballWatch.scored(sw.IsInGoal(ballLoc));
		const bool landed = ballWatch.landed(ballLoc.Z - ballRad, currentTime) && resetOnBallGround;
		const bool saved = resetOnGoal && saveTimer.done(currentTime);
		if (inGoal || saved || landed) {
			if (inGoal) {
				scoreAttempt(ActorState(ball));
			}
			if (!inGoal || goalWait == 0 || trackedCustomTraining) {
				loadNextTry();
				return;
			}
			nextTry.wait(steadySeconds(), goalWait); // Starts again if the ball explodes.
		}
	}

	lastRecordTime = currentTime;
    const auto captureStart = profileHistory ? std::chrono::steady_clock::now()
        : std::chrono::steady_clock::time_point{};
	if (dodgeExpiration != 0) {
		// If the timer expires or if the player double-jumps or gets a reset,
		// clear the jump timer so we don't take the player's dodge.
		auto c = sw.GetGameCar();
		if (c && (currentTime > dodgeExpiration ||
				  c.GetbDoubleJumped() ||
				  c.GetNumWheelContacts() == 4)) {
			c.SetbJumped(true);
			c.SetbDoubleJumped(true);
			dodgeExpiration = 0;
		}
	}

	if (freezeBall) {
		latest.ball.apply(sw.GetBall());
	}

    // The current state is the RESULT of the immediately previous physics step.
    // Store the input applied in that step, not the new input arriving right now.
    // Elapsed in-game timestamps remain authoritative for scrubbing, even if
    // optional snapshot decimation is enabled.
    HistoryFrame frame;
    frame.state = dodgeExpiration == 0.0f
        ? GameState(gameWrapper)
        : GameState(gameWrapper, MAX_DODGE_TIME - currentTime + dodgeExpiration);
    frame.startsSegment = historyBoundaryPending;
    if (!history.empty() && !historyBoundaryPending) {
        const auto& previous = history.back().state;
        const auto ballDelta = frame.state.ball.location - previous.ball.location;
        const auto carDelta = frame.state.car.actorState.location - previous.car.actorState.location;
        frame.startsSegment = frame.startsSegment || ShotHistory::Discontinuous(
            previous.time, frame.state.time, elapsed, ballDelta.magnitude(), carDelta.magnitude());
        if (frame.startsSegment) {
            resetFlipAngle();
            dodgeExpiration = 0.0f;
            // Don't carry an expired-jump override into the new shot.
            frame.state = GameState(gameWrapper);
        }
    }
    trackAttempt(sw, frame.state);
    historyBoundaryPending = false;
    frame.input = frame.startsSegment ? ControllerInput{} : appliedInput;
    frame.dodge = captureDodgeHistory(sw.GetGameCar());
    frame.lastFlipAngle = flipAngleTracker.observe(frame.dodge, !frame.startsSegment, frame.input.Yaw, frame.input.Pitch, frame.input.Roll);
    publishFlipAngle(frame.lastFlipAngle);
    frame.physicsFrame = resultPhysicsFrame;
    frame.timestamp = history.empty() ? 0.0 : history.back().timestamp + ShotHistory::Elapsed(elapsed, frame.startsSegment);
    history.push_back(std::move(frame));
    const double cutoff = history.back().timestamp - static_cast<double>(historyTime);
    while (history.size() > 1 && history.front().timestamp < cutoff)
        history.pop_front();

    if (profileHistory) {
        const auto now = std::chrono::steady_clock::now();
        const double captureUs = std::chrono::duration<double, std::micro>(now - captureStart).count();
        if (captureSamples == 0) {
            profileWindowStart = now;
            profileFirstGameTime = currentTime;
            profileFirstPhysicsFrame = resultPhysicsFrame;
            captureMicroseconds = 0.0;
            captureMaxMicroseconds = 0.0;
        }
        captureMicroseconds += captureUs;
        captureMaxMicroseconds = std::max(captureMaxMicroseconds, captureUs);
        if (++captureSamples >= 600) {
            const double wallSeconds = std::chrono::duration<double>(now - profileWindowStart).count();
            const double gameSeconds = static_cast<double>(currentTime - profileFirstGameTime);
            const double recordedHz = wallSeconds > 0.0 ? (captureSamples - 1) / wallSeconds : 0.0;
            const double physicsHz = gameSeconds > 0.0
                ? (resultPhysicsFrame - profileFirstPhysicsFrame) / gameSeconds : 0.0;
            const double historySeconds = history.size() > 1
                ? history.back().timestamp - history.front().timestamp : 0.0;
            cvarManager->log("[Checkpoint] capture mean=" +
                std::to_string(captureMicroseconds / captureSamples) +
                " us max=" + std::to_string(captureMaxMicroseconds) +
                " us; recorded=" + std::to_string(recordedHz) +
                " Hz; physics=" + std::to_string(physicsHz) +
                " frames/game-sec; history=" + std::to_string(history.size()) +
                " frames (" + std::to_string(historySeconds) +
                " s); gaps=" + std::to_string(skippedPhysicsFrames));
            captureMicroseconds = 0.0;
            captureSamples = 0;
        }
    }
}

void show(CanvasWrapper canvas, Vector2 *loc, std::string s) {
	static const float scale = 1.5f;
	canvas.SetPosition(*loc);
	canvas.DrawString(s, scale, scale);
	loc->Y += 20;
}

// Draws a message near the top of the screen, with an optional progress bar.
void CheckpointPlugin::showMessage(CanvasWrapper& canvas, const std::string& text, float progress) {
	const Vector2 screen = canvas.GetSize();
	float scale = 2.5f * screen.Y / 1080.0f;
	Vector2F size = canvas.GetStringSize(text, scale, scale);
	if (size.X > screen.X * 0.9f) { // Long messages get smaller, so they stay on the screen.
		scale *= screen.X * 0.9f / size.X;
		size = canvas.GetStringSize(text, scale, scale);
	}
	const int pad = static_cast<int>(8 * scale);
	const int bar = progress >= 0.0f ? static_cast<int>(6 * scale) : 0;
	const Vector2 box = { static_cast<int>(size.X) + 2 * pad, static_cast<int>(size.Y) + 2 * pad + bar };
	const Vector2 corner = { (screen.X - box.X) * messageX / 100, std::min(screen.Y * messageY / 100, screen.Y - box.Y) };
	canvas.SetPosition(corner);
	canvas.SetColor(0, 0, 0, '\xb4');
	canvas.FillBox(box);
	if (bar > 0) {
		canvas.SetPosition(corner + Vector2{ 0, box.Y - bar });
		canvas.SetColor('\xff', '\x50', '\x3c', '\xff');
		canvas.FillBox(Vector2{ static_cast<int>(box.X * progress), bar });
	}
	canvas.SetPosition(corner + Vector2{ pad, pad });
	canvas.SetColor('\xff', '\xff', '\xff', '\xff');
	canvas.DrawString(text, scale, scale);
}

// A small mark in the corner: do you have a flip if you start driving now?
void CheckpointPlugin::renderFlipStatus(CanvasWrapper canvas, Vector2 at, float scale) {
	const CarState* car = &latest.car;
	if (restoreActiveDodge && !history.empty() && !rewindState.showingCheckpoint()) {
		// Playing starts from the nearest recorded moment, not the blended one on screen.
		const double target = std::clamp(
			history.back().timestamp + static_cast<double>(rewindState.virtualTimeOffset),
			history.front().timestamp, history.back().timestamp);
		const auto i = ShotHistory::ResumeIndex(history, target);
		if (history[i].dodge.valid) {
			car = &history[i].state.car;
		}
	}
	const int size = static_cast<int>(7 * scale);
	const int middle = static_cast<int>(canvas.GetStringSize("Flip", scale, scale).Y / 2);
	if (car->hasDodge) {
		canvas.SetColor('\x6e', '\xe6', '\x82', '\xc8');
	} else {
		canvas.SetColor('\xb4', '\xb4', '\xb4', '\x96');
	}
	canvas.SetPosition(at + Vector2{ 0, middle - size / 2 });
	if (car->hasDodge) {
		canvas.FillBox(Vector2{ size, size });
	} else {
		canvas.DrawBox(Vector2{ size, size });
	}
	canvas.SetPosition(at + Vector2{ size * 2, 0 });
	canvas.DrawString(FlipStatus::Label(car->hasDodge, car->lastJumped, MAX_DODGE_TIME), scale, scale);
}

void CheckpointPlugin::Render(CanvasWrapper canvas) {
	followPause();
	if (!enabled()) {
		return;
	}
	if (nextTry.waiting() && !gamePaused && nextTry.due(steadySeconds()) && !rewindMode && gameWrapper->IsInFreeplay()) {
		loadNextTry();
	}
	if (debug) {
		canvas.SetColor('\xff', '\xff', '\xff', '\xdc');
		auto screenSize = canvas.GetSize();
		Vector2 loc = { (int)(screenSize.X * 0.08), (int)(screenSize.Y * 0.08) };
		show(canvas, &loc, "rewindMode: " + std::to_string(rewindMode));
		show(canvas, &loc, "atCheckpoint: " + std::to_string(rewindState.atCheckpoint));
		show(canvas, &loc, "justDeletedCheckpoint: " + std::to_string(rewindState.justDeletedCheckpoint));
		show(canvas, &loc, "justLoadedQuickCheckpoint: " + std::to_string(rewindState.justLoadedQuickCheckpoint));
		show(canvas, &loc, "hasQuickCheckpoint: " + std::to_string(hasQuickCheckpoint));
		show(canvas, &loc, "virtualTimeOffset: " + std::to_string(rewindState.virtualTimeOffset));
		show(canvas, &loc, "buttonsDown: " + std::to_string(rewindState.buttonsDown));
		const std::size_t current = historyCursorIndex();
		show(canvas, &loc, "current: " + std::to_string(current));
	}
	renderGhost(canvas);
	renderFuture(canvas);
	if (panelShow != 2 && planRun.running()) {
		renderPanel(canvas);
	}
	const double now = steadySeconds();
	if (!planNotice.empty() && now >= planNoticeUntil) {
		planNotice.clear();
	}
	bool asked = false;
	updateMore(canvas, now, asked);
	if (!rewindMode) {
		if (!planNotice.empty() && !asked) {
			showMessage(canvas, planNotice);
		}
		return;
	}
	if (asked) {
		// The message about the button is there already.
	} else if (countdownEnd > 0) {
		const std::string left = std::to_string(std::max(1, static_cast<int>(std::ceil(countdownLeft))));
		showMessage(canvas, !planNotice.empty() ? planNotice + "   " + left : !notice.empty() && now < noticeUntil ? notice + "   " + left : left);
	} else if (rewindState.deletion.holding()) {
		showMessage(canvas, "Keep holding to delete shot " + shotNumber(curCheckpoint), rewindState.deletion.progress(now));
	} else if (rewindState.deletion.pressAgain()) {
		showMessage(canvas, "Press again to delete shot " + shotNumber(curCheckpoint));
	} else if (rewindState.justDeletedCheckpoint) {
		const size_t count = deletedShots.before.shots.size() - checkpoints.size();
		showMessage(canvas, (count == 1 ? "Shot " + deletedShots.number : std::to_string(count) + " shots") +
			" deleted" + (checkpointButtonName().empty() ? "" : ". Press " + checkpointButtonName() + " to undo"));
	} else if (!planNotice.empty()) {
		showMessage(canvas, planNotice);
	} else if (!notice.empty() && now < noticeUntil) {
		showMessage(canvas, notice);
	}
	renderCorner(canvas);
	if (quickMenu.open) {
		renderQuickMenu(canvas);
	}
}

// Shot number, score, flip and note. Only while frozen.
void CheckpointPlugin::renderCorner(CanvasWrapper canvas) {
	if (cornerShow == 2) {
		return;
	}
	const Vector2 screen = canvas.GetSize();
	const float size = cornerSize / 100.0f * std::min(1.0f, screen.Y / 1080.0f);
	const float big = 6 * size;
	const float smallText = 1.6f * cornerSize / 100.0f * screen.Y / 1080.0f;
	// 80, 8 was the place before. The controller overlay is right below it, so it is higher now.
	const int top = cornerX == 80 && cornerY == 8 ? 1 : cornerY;
	Vector2 loc = { screen.X * cornerX / 100, screen.Y * top / 100 };
	if (panelCovers(loc.X, loc.Y, screen.X / 5, static_cast<int>(95 * size + 100 * smallText))) {
		const int below = panel.y + panel.height + 10;
		loc.Y = below < screen.Y / 2 ? below : std::max(0, panel.y - static_cast<int>(95 * size + 100 * smallText));
	}
	const int line = static_cast<int>(20 * smallText);
	const bool packName = cornerShow == 0 && rewindState.atCheckpoint && (cornerPack == 0 || (cornerPack == 1 && planRun.running()));
	const int nameLine = static_cast<int>(17 * smallText);
	const int nameY = std::max(static_cast<int>(screen.Y * 0.015f), loc.Y - nameLine); // Not at the very edge.
	if (packName) {
		loc.Y = nameY + nameLine; // Only moves down if there is no room above it.
	}
	int y = loc.Y + static_cast<int>(95 * size);
	// Long text starts further left, so it stays on the screen.
	const auto text = [&](const std::string& s, float scale) {
		const float width = canvas.GetStringSize(s, scale, scale).X;
		const int x = std::max(0, std::min(loc.X, static_cast<int>(screen.X * 0.98f - width)));
		canvas.SetPosition(Vector2{ x, y });
		canvas.DrawString(s, scale, scale);
		y += static_cast<int>(20 * scale);
	};
	if (packName) {
		const int below = y;
		y = nameY;
		canvas.SetColor('\x73', '\xbe', '\xff', '\xdc');
		text(loadedPreset.stem().string(), smallText * 1.25f);
		y = below;
	}
	if (cornerShow == 0) {
		renderFlipStatus(canvas, Vector2{ loc.X, y }, smallText);
		y += line;
	}
	if (!rewindState.atCheckpoint) {
		return;
	}
	const std::string number = shotNumber(curCheckpoint) + " | " + std::to_string(shotTotal) +
		(locks.size() > curCheckpoint && locks[curCheckpoint] ? " (L)" : "");
	canvas.SetPosition(loc + Vector2{ 5,5 });
	canvas.SetColor(0, 0, 0, 100);
	canvas.DrawString(number, big, big);
	canvas.SetPosition(loc);
	canvas.SetColor('\xff', '\xff', '\xff', '\xdc');
	canvas.DrawString(number, big, big);
	if (cornerShow != 0 || curCheckpoint >= shotInfo.size()) {
		return;
	}
	if (panelShow == 2 && planRun.running() && planRun.step() < planSteps().size()) { // Otherwise it is on the panel.
		text("Step " + std::to_string(planRun.step() + 1) + " of " + std::to_string(planSteps().size()) + ", " + planTimeLeft(), smallText);
	}
	if (shotMirrored || shotVaried) {
		text(!shotVaried ? "Mirrored" : shotMirrored ? "Mirrored, varied" : "Varied", smallText);
	}
	const auto& info = shotInfo[curCheckpoint];
	std::string title = info.name;
	if (info.tries > 0 && countsGoals()) {
		title += (title.empty() ? "" : "   ") + (masteryGoals > 0 ?
			std::to_string(info.recentGoals()) + "/" + std::to_string(std::min(info.tries, 10)) : // How it goes lately.
			std::to_string(info.goals) + "/" + std::to_string(info.tries)) + info.word();
	}
	if (!title.empty()) {
		text(title, smallText * 1.25f);
	}
	if (!info.note.empty()) {
		canvas.SetColor('\xff', '\xe1', '\x96', '\xdc');
		text(info.note, smallText);
	}
}

void CheckpointPlugin::loadCheckpointFile() {
	checkpoints.clear();
	checkpointDodge.clear();
	locks.clear();
	shotInfo.clear();
	infoChanged = false;
	shotsRevision++;
	const auto path = getCurrentPresetPath();
	loadedPreset = path;
	std::error_code ec;
	const auto ready = readyShots.find(path.filename().string());
	if (ready != readyShots.end()) {
		if (std::filesystem::last_write_time(path, ec) == ready->second.changed && !ec) {
			auto shots = std::move(ready->second.shots);
			infoChanged = ready->second.unsaved;
			readyShots.erase(ready);
			checkpoints = std::move(shots.shots);
			checkpointDodge = std::move(shots.dodge);
			locks = std::move(shots.locks);
			shotInfo = std::move(shots.info);
			return;
		}
		readyShots.erase(ready); // The file was replaced.
	}
	const bool exists = std::filesystem::exists(path, ec);
	if (ec) {
		cvarManager->log("Freeplay Checkpoint Trainer: could not check shot pack file: " + path.string());
		return;
	}
	if (!exists) {
		// This is a new file, there is no need to load any checkpoints or locks.
		return;
	}
	ShotCollection loaded;
	if (!isValidPresetFile(path) || !readPresetFile(path, loaded)) {
		cvarManager->log("Freeplay Checkpoint Trainer: shot pack file is invalid: " + path.string());
		return;
	}
	checkpoints = std::move(loaded.shots);
	checkpointDodge = std::move(loaded.dodge);
	locks = std::move(loaded.locks);
	shotInfo = std::move(loaded.info);
}

bool CheckpointPlugin::saveCheckpointFile() {
	shotsRevision++;
	shotInfo.resize(checkpoints.size());
	backupPreset(getCurrentPresetPath(), false);
	std::string warning;
	if (!writePresetFile(getCurrentPresetPath(), checkpoints, checkpointDodge, locks, shotInfo, warning)) {
		report("could not save your shots. The shot pack file on disk still has the old ones");
		return false;
	}
	infoChanged = false;
	if (!warning.empty()) {
		cvarManager->log("Freeplay Checkpoint Trainer: " + warning);
	}
	return true;
}
