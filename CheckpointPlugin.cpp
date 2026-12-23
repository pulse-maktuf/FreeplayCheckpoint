/*
 * Copyright (c) 2021
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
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

BAKKESMOD_PLUGIN(CheckpointPlugin, "Freeplay Checkpoint", plugin_version, PLUGINTYPE_FREEPLAY)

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
        &restoreActiveDodge);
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
    cvarManager->registerCvar("cpt_overlay_last_flip", "FA1,0,0.0000,0.0000,0.0000,0", "Versioned last-flip data: FA1,valid,degrees,x,y,active", false);
    boolvar("cpt_history_profile", "Log capture cost, sample rate and history duration every 600 samples", &profileHistory);

	presetFileDialog.SetTitle("Import Freeplay Checkpoint Preset");
	presetFileDialog.SetAcceptableFileTypes("data");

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

	cvarManager->registerCvar("cpt_new_preset_name", "", "Name for a new Freeplay Checkpoint preset");
	cvarManager->registerCvar("cpt_rename_preset_name", "", "New name for the active checkpoint preset");
	cvarManager->registerCvar(
		"cpt_allow_delete_preset",
		"0",
		"Enables the delete preset button",
		false,true,0,true,1,false);


	auto filenameCV = cvarManager->registerCvar(
		"cpt_filename",
		static_cast<std::string>(DEFAULT_SAVE_FILE_NAME),
		"Active Freeplay Checkpoint preset",
		true, false, 0, false, 0, true);

	// State should be reset before switching files to avoid user inconvenience.
	// Quick state is specifically left untouched here so that it can remain global across presets.
	// The idea being if someone has a shot they want for `air_dribbles.data`, they can freeze switch to that preset
	// then save it.
	filenameCV.addOnValueChanged([this](const std::string &old, CVarWrapper now) {
		const std::string filename = now.getStringValue();
		const auto presets = getPresetFiles();
		if (std::find(presets.begin(), presets.end(), filename) == presets.end()) {
			cvarManager->log("Freeplay Checkpoint: rejected nonexistent preset: " + filename);
			now.setValue(old);
			return;
		}
		// The current frozen state/quick checkpoint remains global across presets.
		// It is no longer considered a saved checkpoint in the newly selected preset
		// setFrozen(false, false);
		curCheckpoint = 0;
		detachFromCheckpoint();
		loadCheckpointFile();
	});

	auto resetDelayCV = cvarManager->registerCvar(
		"cpt_load_after_reset", "0", "Load last checkpoint on reset if loaded within last N seconds", true, true, 0, false, 0, true);

	registerVarianceCVars();

	migrateLegacyPresets();
	ensureDefaultPreset();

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

	// Disable rewind mode if the user resets freeplay.
	// Or load latest checkpoint if within N seconds.
	gameWrapper->HookEvent("Function GameEvent_TA.Countdown.BeginState",
		[this](std::string eventName) {
			if (!gameWrapper->IsInFreeplay() || !enabledLoads()) {
				return;
			}
			int resetDelay = cvarManager->getCvar("cpt_load_after_reset").getIntValue();
			if (!rewindMode && playingFromCheckpoint && resetDelay > 0) {
				ServerWrapper sw = gameWrapper->GetGameEventAsServer();
				float lastLoad = sw.GetSecondsElapsed() - lastRewindTime;
				if (lastLoad > 0 && lastLoad < resetDelay) {
					loadLatestCheckpoint();
					return;
				}
			}
			playingFromCheckpoint = false;
			setFrozen(false, false);
			dodgeExpiration = 0.0;
		});

	gameWrapper->HookEvent("Function TAGame.Ball_TA.OnHitGoal",
		[this](std::string eventName) {
			if (!gameWrapper->IsInFreeplay() || rewindMode || !playingFromCheckpoint || !resetOnGoal) {
				return;
			}
			loadLatestCheckpoint();
		});

	// Enter rewind mode.
	cvarManager->registerNotifier("cpt_freeze", [this](std::vector<std::string> command) {
		if (!enabled() || history.size() == 0 || rewindMode || gameWrapper->IsInReplay()) {
			return;
		}
		latest = history.back().state;
		loadGameState(latest);
        selectHistoryFrame();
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
	cvarManager->registerNotifier("cpt_create_preset", std::bind(&CheckpointPlugin::createPreset, this, _1),"Creates a new checkpoint preset", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_clone_preset", std::bind(&CheckpointPlugin::clonePreset, this, _1), "Clones the active checkpoint preset", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_rename_preset",std::bind(&CheckpointPlugin::renamePreset, this, _1),"Renames the active checkpoint preset",PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_delete_preset",std::bind(&CheckpointPlugin::deletePreset, this, _1),"Deletes the active checkpoint preset",PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_import_preset",std::bind(&CheckpointPlugin::importPreset, this, _1),"Imports a checkpoint preset",PERMISSION_ALL);

	// Add default bindings.
	registerBindingCVars();

	// Draw the checkpoint or notification about checkpoint deletion.
	gameWrapper->RegisterDrawable([this](CanvasWrapper canvas) {
		Render(canvas);
	}
);

	removeLegacySettingsFile();
	refreshMenuState();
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
	if (!disableTraining && gameWrapper->IsInCustomTraining()) {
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
		return !disableTraining && trainingCheckpoints;
	}
	if (!gameWrapper->IsInFreeplay()) {
		return false;
	}
	return !disableWorkshop || PlaylistIds(gameWrapper->GetGameEventAsServer().GetPlaylist().GetPlaylistId()) != PlaylistIds::Workshop;
}

void CheckpointPlugin::copyShot(std::vector<std::string> command) {
	std::string output = "";
	if (gameWrapper->IsInReplay()) {
		std::unique_ptr<GameState> gs = getReplayGameState();
		if (gs == nullptr) {
			return;
		}
		output = gs->toString();
	} else if (rewindMode) {
		cvarManager->log("Copying current position");
		output = latest.toString();
	} else if (hasQuickCheckpoint) {
		cvarManager->log("Copying quick checkpoint");
		output = quickCheckpoint.toString();
	} else if (checkpoints.size() > 0) {
		cvarManager->log("Copying checkpoint " + std::to_string(curCheckpoint + 1));
		output = checkpoints.at(curCheckpoint).toString();
	} else {
		cvarManager->log("No checkpoint to copy!");
		return;
	}
	output = "cpv1" + output + ".";
	OpenClipboard(nullptr);
	EmptyClipboard();
	HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, output.size() + 1);
	if (hg == nullptr) {
		cvarManager->log("Error copying to clipboard!");
		CloseClipboard();
		return;
	}
	LPVOID lptstrCopy = GlobalLock(hg);
	if (lptstrCopy == nullptr) {
		cvarManager->log("Error copying to clipboard!");
		CloseClipboard();
		return;
	}
	memcpy(lptstrCopy, output.c_str(), output.size() + 1);
	GlobalUnlock(hg);
	SetClipboardData(CF_TEXT, hg);
	CloseClipboard();
	GlobalFree(hg);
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
	quickCheckpoint = GameState(input.substr(4, input.size() - 5));
    quickCheckpointDodge = {}; // cpv1 clipboard has no component metadata.
	loadCheckpointState(quickCheckpoint);
	hasQuickCheckpoint = true;
	rewindState.justLoadedQuickCheckpoint = true;
}

void CheckpointPlugin::freezeBallUnfreezeCar(std::vector<std::string> command) {
	if (!enabledLoads() || history.size() == 0) {
		return;
	}
	if (rewindMode) {
		setFrozen(false, true);
		return;
	}
	if (freezeBall) {
		setFrozen(false, false);
		latest.car = history.back().state.car;
		latest.apply(gameWrapper, showBoost);
		quickCheckpoint = latest;
        quickCheckpointDodge = {}; // Combined frozen-ball frame is not one recorded physics sample.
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
	if (!enabledLoads() || !rewindMode) {
		return;
	}
	rewindState.atCheckpoint = false;
	hasQuickCheckpoint = true;
	quickCheckpoint = latest.mirror();
    quickCheckpointDodge = {}; // Mirroring a dodge needs a validated direction/torque transform.
	loadLatestCheckpoint();
}

void CheckpointPlugin::deleteAllCheckpoints(std::vector<std::string> command) {
	if (!cvarManager->getCvar("cpt_allow_delete_all").getBoolValue()) {
		return;
	}
	cvarManager->getCvar("cpt_allow_delete_all").setValue("0");
	checkpoints.resize(0);
    checkpointDodge.clear();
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

void CheckpointPlugin::prevCheckpoint(std::vector<std::string> command) {
	if (!enabledLoads() || checkpoints.size() == 0) {
		return;
	}
	if (ignorePrev && !rewindMode) {
		return;
	}
	curCheckpoint = CheckpointCursor::Previous(curCheckpoint, deletedGap, checkpoints.size());
	loadCurCheckpoint();
}

void CheckpointPlugin::nextCheckpoint(std::vector<std::string> command) {
	if (!enabledLoads() || checkpoints.size() == 0) {
		return;
	}
	if (ignoreNext && !rewindMode) {
		return;
	}
	curCheckpoint = CheckpointCursor::Next(curCheckpoint, deletedGap, checkpoints.size());
	loadCurCheckpoint();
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

static double steadySeconds() {
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void CheckpointPlugin::showNotice(const std::string& text) {
	notice = text;
	noticeUntil = steadySeconds() + 2.0;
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
	return checkpointButton.empty() ? "the save button" : friendlyKey(checkpointButton);
}

void CheckpointPlugin::deleteCurCheckpoint() {
	if (curCheckpoint >= checkpoints.size()) {
		return;
	}
	log("at cpt; removing: " + std::to_string(curCheckpoint + 1));
	deletedCheckpoint = checkpoints[curCheckpoint];
	deletedCheckpointDodge = curCheckpoint < checkpointDodge.size() ? checkpointDodge[curCheckpoint] : DodgeHistoryState{};
	checkpoints.erase(checkpoints.begin() + curCheckpoint);
	if (curCheckpoint < checkpointDodge.size()) {
		checkpointDodge.erase(checkpointDodge.begin() + curCheckpoint);
	}
	if (locks.size() > curCheckpoint) {
		locks.erase(locks.begin() + curCheckpoint);
	}
	deletedGap = curCheckpoint;
	curCheckpoint = checkpoints.empty() ? 0 : std::min(curCheckpoint, checkpoints.size() - 1);
	rewindState.atCheckpoint = false;
	rewindState.justDeletedCheckpoint = true;
	notice.clear();
	ignoreUntilReleased = checkpointButtonHeld();
	saveCheckpointFile();
}

// Puts the checkpoint that was just deleted back in its old place.
void CheckpointPlugin::undoDelete() {
	const size_t index = std::min(deletedGap, checkpoints.size());
	checkpoints.insert(checkpoints.begin() + index, deletedCheckpoint);
	if (index <= checkpointDodge.size()) {
		checkpointDodge.insert(checkpointDodge.begin() + index, deletedCheckpointDodge);
	}
	if (index < locks.size()) {
		locks.insert(locks.begin() + index, false); // Locked checkpoints can't be deleted.
	}
	curCheckpoint = index;
	deletedGap = CheckpointCursor::NO_GAP;
	rewindState.justDeletedCheckpoint = false;
	rewindState.atCheckpoint = true;
	ignoreUntilReleased = checkpointButtonHeld(); // This press must not start a new deletion.
	saveCheckpointFile();
	showNotice("Shot " + std::to_string(index + 1) + " restored");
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
		if (wasHolding) {
			showNotice("Hold " + checkpointButtonName() + " to delete this shot");
		}
		break;
	case DeleteConfirm::Result::None:
		break;
	}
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
			saveCheckpointFile();
			return;
		}
		if (gameWrapper->IsInCustomTraining() && !trainingCheckpoints) {
			// Only support loading the quick checkpoint for now.
			if (hasQuickCheckpoint) {
				loadLatestCheckpoint();
			}
			return;
		}
		if (!rewindMode) {
			if (randomizeLoads) {
				loadRandomCheckpoint();
				return;
			}
			loadLatestCheckpoint();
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
				showNotice("Shot " + std::to_string(curCheckpoint + 1) + " is locked");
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
		if (rewindState.justDeletedCheckpoint) {
			if (!ignoreUntilReleased) {
				undoDelete();
			}
			return;
		}
		// Add a new checkpoint here.
		log("adding checkpoint " + std::to_string(checkpoints.size() + 1));
        curCheckpoint = checkpoints.size();
        deletedGap = CheckpointCursor::NO_GAP;
        GameState saved = latest;
        DodgeHistoryState savedDodge{};
        // A persisted dodge must correspond to the EXACT stored physics state,
        // not the interpolated rewind preview (which may blend velocities).
        if (restoreActiveDodge && rewindState.justLoadedQuickCheckpoint &&
            quickCheckpointDodge.valid) {
            // Saving a quick checkpoint preserves its already matched dodge state.
            saved = quickCheckpoint;
            savedDodge = quickCheckpointDodge;
        } else if (restoreActiveDodge && !history.empty() &&
            ResumeFrameSelection::Eligible(rewindState.atCheckpoint,
                rewindState.justLoadedQuickCheckpoint,
                rewindState.justDeletedCheckpoint, rewindState.deletion.active())) {
            const double target = std::clamp(
                history.back().timestamp + static_cast<double>(rewindState.virtualTimeOffset),
                history.front().timestamp, history.back().timestamp);
            const auto i = ShotHistory::ResumeIndex(history, target);
            if (history[i].dodge.valid) {
                saved = history[i].state;
                savedDodge = history[i].dodge;
            }
        }
        checkpoints.push_back(saved);
        checkpointDodge.push_back(savedDodge);
        saveCheckpointFile();
        loadGameState(saved, savedDodge.valid ? &savedDodge : nullptr);
        rewindState.atCheckpoint = true;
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

void CheckpointPlugin::loadCurCheckpoint() {
    deletedGap = CheckpointCursor::NO_GAP;
    auto checkpoint = checkpoints.at(curCheckpoint);
    bool mirrored = mirrorLoads && rand() % 2 == 0;
    if (mirrored) checkpoint = checkpoint.mirror();
    // Never apply unmirrored dodge direction/torque to a mirrored checkpoint.
    const DodgeHistoryState* dodge = !mirrored && curCheckpoint < checkpointDodge.size() &&
        checkpointDodge[curCheckpoint].valid ? &checkpointDodge[curCheckpoint] : nullptr;
    loadCheckpointState(checkpoint, dodge);
	rewindState.atCheckpoint = true;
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
	latest = state;
    selectedCheckpointDodge = dodge ? *dodge : DodgeHistoryState{};
    historyBoundaryPending = true;
    // A v1 checkpoint cannot tell us the most recent flip. An active v2-sidecar
    // dodge can supply its angle; invalid data is published as invalid.
    publishFlipAngle(FlipAngleBridge::FromActiveDodge(selectedCheckpointDodge));
	ServerWrapper sw = gameWrapper->GetGameEventAsServer();
	if (gameWrapper->IsInFreeplay() &&
        cvarManager->getCvar("sv_soccar_enablegoal").getBoolValue()) {
		sw.PlayerResetTraining(); // In case a goal was just scored, there may be no ball.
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

void CheckpointPlugin::OnPreAsync(std::string funcName)
{
    if (!gameWrapper->IsInFreeplay() && !gameWrapper->IsInCustomTraining()) {
        history.clear();
        trackedServerAddress = 0;
        historyBoundaryPending = true;
        clearOverlayInput();
        resetFlipAngle();
        return;
    }
	ServerWrapper sw = gameWrapper->GetGameEventAsServer();
    if (!sw) return;
    const bool customTraining = gameWrapper->IsInCustomTraining();
    if (trackedServerAddress != sw.memory_address || trackedCustomTraining != customTraining) {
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
        resetFlipAngle();
        trackedServerAddress = sw.memory_address;
        trackedCustomTraining = customTraining;
    }
	if (sw.GetBall().IsNull() || sw.GetGameCar().IsNull()) {
        clearOverlayInput();
		return;
	}

	updateDelete();
	if (rewindMode) {
		if (rewind(sw)) {
			applyVariance(latest).apply(gameWrapper, showBoost);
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

    if (buttonsDown != 0) {
        if ((buttonsDown > rewindState.buttonsDown && currentTime - lastRecordTime > .1f) ||
            currentTime - lastRecordTime > .5f) {
            log("resuming...");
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
            lastRecordTime = currentTime; // Exclude the frozen duration from recorded time.
            dodgeExpiration = (latest.car.hasDodge && latest.car.lastJumped != -1)
                ? currentTime + MAX_DODGE_TIME - latest.car.lastJumped : 0.0f;
            if (!rewindState.atCheckpoint) {
                log("quick checkpoint taken");
                hasQuickCheckpoint = true;
                quickCheckpoint = latest;
                quickCheckpointDodge = enhanced ? resumeDodge : DodgeHistoryState{};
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
    const std::string wire = FlipAngleBridge::Encode(sample);
    if (wire == publishedFlipWire) return;
    publishedFlipWire = wire;
    auto valid = cvarManager->getCvar("cpt_overlay_last_flip_valid");
    auto degrees = cvarManager->getCvar("cpt_overlay_last_flip_angle");
    auto payload = cvarManager->getCvar("cpt_overlay_last_flip");
    if (!valid.IsNull()) valid.setValue(sample.valid ? 1 : 0);
    if (!degrees.IsNull()) degrees.setValue(sample.valid ? sample.degrees : 0.0f);
    if (!payload.IsNull()) payload.setValue(wire);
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
	if (playingFromCheckpoint && (resetOnGoal || resetOnBallGround)) {
		auto ball = sw.GetBall();
		if (ball.IsNull()) {
			return;
		}
		auto ballLoc = ball.GetLocation();
		auto ballRad = ball.GetRadius();
		if ((resetOnGoal && sw.IsInGoal(ballLoc)) ||
			(resetOnBallGround && ballLoc.Z < ballRad + 5)) {
			if (nextInsteadOfReset && !hasQuickCheckpoint && checkpoints.size() > 0) {
				if (randomizeLoads) {
					loadRandomCheckpoint();
					return;
				}
				curCheckpoint = CheckpointCursor::Next(curCheckpoint, deletedGap, checkpoints.size());
				loadCurCheckpoint();
				return;
			}
			loadLatestCheckpoint();
			return;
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
    historyBoundaryPending = false;
    frame.input = frame.startsSegment ? ControllerInput{} : appliedInput;
    frame.dodge = captureDodgeHistory(sw.GetGameCar());
    frame.lastFlipAngle = flipAngleTracker.observe(frame.dodge);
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
static void showMessage(CanvasWrapper canvas, const std::string& text, float progress = -1.0f) {
	const Vector2 screen = canvas.GetSize();
	const float scale = 2.5f * screen.Y / 1080.0f;
	const Vector2F size = canvas.GetStringSize(text, scale, scale);
	const int pad = static_cast<int>(8 * scale);
	const int bar = progress >= 0.0f ? static_cast<int>(6 * scale) : 0;
	const Vector2 box = { static_cast<int>(size.X) + 2 * pad, static_cast<int>(size.Y) + 2 * pad + bar };
	const Vector2 corner = { (screen.X - box.X) / 2, static_cast<int>(screen.Y * 0.16f) };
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

void CheckpointPlugin::Render(CanvasWrapper canvas) {
	if (!enabled()) {
		return;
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
	if (!rewindMode) {
		return;
	}
	const double now = steadySeconds();
	if (rewindState.deletion.holding()) {
		showMessage(canvas, "Keep holding to delete shot " + std::to_string(curCheckpoint + 1), rewindState.deletion.progress(now));
	} else if (rewindState.deletion.pressAgain()) {
		showMessage(canvas, "Press again to delete shot " + std::to_string(curCheckpoint + 1));
	} else if (rewindState.justDeletedCheckpoint) {
		showMessage(canvas, "Shot " + std::to_string(deletedGap + 1) + " deleted. Press " + checkpointButtonName() + " to undo");
	} else if (!notice.empty() && now < noticeUntil) {
		showMessage(canvas, notice);
	}
	if (rewindState.atCheckpoint) {
		auto screenSize = canvas.GetSize();
		std::string l = "";
		if (locks.size() > curCheckpoint && locks[curCheckpoint]) {
			l = " (L)";
		}
		Vector2 loc = { (int)(screenSize.X * 0.80), (int)(screenSize.Y * 0.08) };
		canvas.SetPosition(loc + Vector2{ 5,5 });
		canvas.SetColor(0, 0, 0, 100);
		canvas.DrawString(std::to_string(curCheckpoint + 1) +
			" | " +
			std::to_string(checkpoints.size()) + l, 6, 6);
		canvas.SetPosition(loc);
		canvas.SetColor('\xff', '\xff', '\xff', '\xdc');
		canvas.DrawString(std::to_string(curCheckpoint + 1) +
			" | " +
			std::to_string(checkpoints.size()) + l, 6, 6);
	}
}

void CheckpointPlugin::loadCheckpointFile() {
	checkpoints.clear();
    checkpointDodge.clear();
	locks.clear();
	auto path = getCurrentPresetPath();
	std::error_code ec;
	const bool exists = std::filesystem::exists(path, ec);
	if (ec) {
		cvarManager->log("Freeplay Checkpoint: could not check preset file: " + path.string());
		return;
	}
	if (!exists) {
		// This condition would indicate a new checkpoint file.
		// Since this is a new file, there is no need to load any checkpoints or locks.
		return;
	}
	if (!isValidPresetFile(path)) {
		cvarManager->log("Freeplay Checkpoint: preset file is invalid: " + path.string());
		return;
	}
	std::ifstream in(path, std::ios::binary);
	if (!in.is_open()) {
		return;
	}
	uint32_t version = 0;
	readPOD(in, version);

	if (version != SAVE_FILE_VERSION) {
		in.close();
		log("could not load save file with version "+ std::to_string(version));
		return;
	}

	int32_t numSaves = 0;
	readPOD(in, numSaves);

	for (int32_t i = 0; i < numSaves; i++) {
		checkpoints.emplace_back(in);
	}

	int32_t numLocks = 0;
	readPOD(in, numLocks);

	for (int32_t i = 0; i < numLocks; i++) {
		bool locked;
		readPOD(in, locked);
		locks.push_back(locked);
	}

    in.close();
    TrainingCheckpointStore::Load(path, checkpoints);
    if (!DodgeCheckpointStore::Load(path, checkpoints, checkpointDodge)) {
        checkpointDodge.assign(checkpoints.size(), {});
        // Missing files are expected for old presets, no warning needed.
    }
}

void CheckpointPlugin::saveCheckpointFile() {
	std::ofstream out(getCurrentPresetPath(), std::ios::binary | std::ios::out | std::ios::trunc);
	if (!out.is_open()) {
		cvarManager->log("Freeplay Checkpoint: could not open preset file for writing");
		return;
	}
	auto ver = SAVE_FILE_VERSION;
	writePOD(out, ver);
	auto size = int32_t(checkpoints.size());
	writePOD(out, size);
	for (auto& fav : checkpoints) {
		fav.write(out);
	}
	size = int32_t(locks.size());
	writePOD(out, size);
	for (bool l : locks) {
		writePOD(out, l);
	}
    out.close();
    if (!out) {
        cvarManager->log("Freeplay Checkpoint: failed to finish writing the v1 preset");
        return;
    }
    if (!TrainingCheckpointStore::Save(getCurrentPresetPath(), checkpoints))
        cvarManager->log("Freeplay Checkpoint: training timers could not be saved");
    if (!DodgeCheckpointStore::Save(getCurrentPresetPath(), checkpoints, checkpointDodge))
        cvarManager->log("Freeplay Checkpoint: dodge sidecar could not be written; v1 preset remains usable");
}
