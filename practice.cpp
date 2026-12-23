/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include "bakkesmod/wrappers/GameObject/CameraWrapper.h"
#include <cmath>

// Practice modes, countdown, scores and ghost. Everything here does
// nothing while it is off. Only counting goals is on by default.

namespace {
	constexpr int GHOST_INTERVAL = 8;       // Physics ticks between points: 15 per second.
	constexpr size_t GHOST_MAX_POINTS = 180; // 12 seconds.
	constexpr size_t MAX_GHOSTS = 200;
}

void CheckpointPlugin::registerPracticeCVars() {
	auto intvar = [this](const char* name, const char* description, int* var, int value, int min, int max) {
		auto cv = cvarManager->registerCvar(name, std::to_string(value), description, true, true,
			static_cast<float>(min), true, static_cast<float>(max));
		cv.addOnValueChanged([var, min, max](std::string, CVarWrapper now) {
			*var = std::min(std::max(now.getIntValue(), min), max);
		});
		cv.notify();
	};
	intvar("cpt_practice_mode", "Which shot loads next: 0 = same, 1 = in order, 2 = random, 3 = shots you miss more often", &practiceMode, 0, 0, 3);
	intvar("cpt_tries_per_shot", "Tries before the practice mode picks another shot", &triesPerShot, 1, 1, 20);
	intvar("cpt_countdown", "Seconds to count down before a shot starts, 0 = off", &countdownSeconds, 0, 0, 5);
	boolvar("cpt_track_goals", "Count tries and goals for each saved checkpoint in Freeplay", &trackGoals, true);
	boolvar("cpt_show_ghost", "Show the path of your fastest goal for each checkpoint", &showGhost);
	cvarManager->registerCvar("cpt_favorites", "", "Favorite presets, separated by |");
}

Practice::Mode CheckpointPlugin::currentPracticeMode() const {
	return practiceMode != 0 ? static_cast<Practice::Mode>(practiceMode) : randomizeLoads ? Practice::Random : Practice::SameShot;
}

// Loads the shot to play next: after a try, or when the player asks for one.
void CheckpointPlugin::loadForPlay() {
	finishAttempt();
	const auto mode = currentPracticeMode();
	if (!hasQuickCheckpoint && !checkpoints.empty() && mode != Practice::SameShot && triesAtShot >= triesPerShot) {
		const size_t from = deletedGap != CheckpointCursor::NO_GAP && mode == Practice::InOrder
			? (deletedGap == 0 ? checkpoints.size() - 1 : deletedGap - 1) : curCheckpoint;
		curCheckpoint = Practice::Pick(mode, from, shotInfo, rand() / (RAND_MAX + 1.0));
		triesAtShot = 0;
	}
	const int tries = triesAtShot;
	loadLatestCheckpoint();
	triesAtShot = tries;
	if (countdownSeconds > 0 && rewindMode) {
		countdownEnd = gameWrapper->GetGameEventAsServer().GetSecondsElapsed() + countdownSeconds;
		countdownLeft = static_cast<float>(countdownSeconds);
	}
}

// Called when a saved checkpoint starts playing.
void CheckpointPlugin::startAttempt() {
	triesAtShot++;
	if (!gameWrapper->IsInFreeplay() || curCheckpoint >= shotInfo.size() || !(countsGoals() || showGhost)) {
		return;
	}
	attempt.start(shotInfo[curCheckpoint].id, steadySeconds());
	ghostPath.clear();
	ghostTick = 0;
}

bool CheckpointPlugin::countsGoals() const {
	return trackGoals || practiceMode == Practice::WeakShots;
}

void CheckpointPlugin::finishAttempt() {
	const double now = steadySeconds();
	const auto id = attempt.id();
	const double seconds = attempt.elapsed(now);
	const auto result = attempt.finish(now);
	if (result == Practice::Attempt::Result::None) {
		return;
	}
	const bool goal = result == Practice::Attempt::Result::Goal;
	if (countsGoals()) {
		for (auto& info : shotInfo) {
			if (info.id == id) {
				info.add(goal);
				infoRevision++;
				infoChanged = true; // Saved later, so nothing is written while playing.
			}
		}
	}
	if (goal && showGhost && ghostPath.size() > 1) {
		auto it = ghosts.find(ghostKey);
		if (it == ghosts.end() ? ghosts.size() < MAX_GHOSTS : seconds < it->second.seconds) {
			ghosts[ghostKey] = {seconds, ghostPath};
		}
	}
}

// Runs once per physics tick while playing, and only looks closer 15 times per second.
void CheckpointPlugin::trackAttempt(ServerWrapper sw, const GameState& state) {
	if (!attempt.active() || attempt.scored() || ++ghostTick % GHOST_INTERVAL != 0) {
		return;
	}
	if (showGhost && ghostPath.size() < GHOST_MAX_POINTS) {
		Vector point = state.car.actorState.location;
		if (shotMirrored) {
			point.X *= -1;
		}
		ghostPath.push_back(point);
	}
	if (sw.IsInGoal(state.ball.location)) { // Goals may be turned off, so there may be no event.
		attempt.goal(steadySeconds());
	}
}

// Names and scores go to disk when a session ends or the menu is open.
void CheckpointPlugin::flushShotInfo() {
	if (!infoChanged || loadedPreset.empty()) {
		return;
	}
	infoChanged = false;
	if (!ShotInfoStore::Save(loadedPreset, checkpoints, shotInfo)) {
		cvarManager->log("Freeplay Checkpoint: could not save shot names and scores");
	}
}

void CheckpointPlugin::renderGhost(CanvasWrapper canvas) {
	if (!showGhost || !shotLoaded || !(rewindMode || playingFromCheckpoint)) {
		return;
	}
	const auto it = ghosts.find(ghostKey);
	if (it == ghosts.end()) {
		return;
	}
	CameraWrapper camera = gameWrapper->GetCamera();
	if (!camera) {
		return;
	}
	const Vector eye = camera.GetLocation();
	const Rotator rotation = camera.GetRotation();
	const float pitch = rotation.Pitch * CONST_UnrRotToRad;
	const float yaw = rotation.Yaw * CONST_UnrRotToRad;
	const Vector forward{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
	canvas.SetColor('\x50', '\xdc', '\xff', '\xb4');
	bool visible = false;
	Vector2F last{0, 0};
	for (Vector point : it->second.path) {
		if (shotMirrored) {
			point.X *= -1;
		}
		const Vector d = point - eye;
		// Points behind the camera would be drawn in the wrong place.
		const bool inFront = d.X * forward.X + d.Y * forward.Y + d.Z * forward.Z > 50.0f;
		if (inFront) {
			const Vector2F screen = canvas.ProjectF(point);
			if (visible) {
				canvas.DrawLine(last, screen, 3.0f);
			}
			last = screen;
		}
		visible = inFront;
	}
}

void CheckpointPlugin::menuClearScores() {
	runMenuAction([this] {
		for (auto& info : shotInfo) {
			info.tries = info.goals = 0;
			info.recent = 0;
		}
		infoRevision++;
		infoChanged = true;
		report("cleared the scores in this preset");
	});
}

void CheckpointPlugin::menuRenameShot(const ShotSelection& selection, const std::string& name) {
	runMenuAction([this, selection, name] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		for (size_t i : selection.shots) {
			shotInfo[i].name = ShotInfoStore::CleanName(name);
		}
		infoRevision++;
		infoChanged = true;
	});
}
