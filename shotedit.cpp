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

// Changing the frozen shot from the quick menu. The first change turns it into
// a quick checkpoint, so it can be played before it is saved. Nothing in the
// preset changes until the player saves.

bool CheckpointPlugin::editingShot() {
	return shotChange.active && rewindMode && rewindState.justLoadedQuickCheckpoint &&
		DodgeCheckpointStore::Fingerprint(latest) == shotChange.shown;
}

// Where the shot being edited is in the preset, or the number of shots if it isn't there.
size_t CheckpointPlugin::editedShot() {
	size_t i = 0;
	while (i < shotInfo.size() && i < checkpoints.size() && shotInfo[i].id != shotChange.id) {
		i++;
	}
	return std::min(i, checkpoints.size());
}

void CheckpointPlugin::beginShotEdit() {
	if (editingShot()) {
		return;
	}
	shotChange = {};
	DodgeHistoryState dodge{};
	if (rewindState.atCheckpoint && curCheckpoint < shotInfo.size()) {
		shotChange.id = shotInfo[curCheckpoint].id;
		shotChange.mirroredLoad = shotMirrored;
		shotChange.save = shotInfo[curCheckpoint].save;
		dodge = selectedCheckpointDodge;
		if (shotVaried) { // Change the saved shot, not the random start on screen.
			latest = shotMirrored ? checkpoints[curCheckpoint].mirror() : checkpoints[curCheckpoint];
			shotVaried = false;
		}
	} else {
		latest = stateToSave(dodge);
	}
	shotChange.active = true;
	shotChange.original = latest;
	shotChange.originalDodge = dodge;
	// Left and right are as you see them.
	float yaw = latest.car.actorState.rotation.Yaw * CONST_UnrRotToRad;
	CameraWrapper camera = gameWrapper->GetCamera();
	if (camera) {
		yaw = camera.GetRotation().Yaw * CONST_UnrRotToRad;
	}
	shotChange.forwardX = std::cos(yaw);
	shotChange.forwardY = std::sin(yaw);
	const Vector& v = latest.ball.velocity;
	const float speed = std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z);
	if (speed > 1.0f) {
		shotChange.direction = Vector{ v.X / speed, v.Y / speed, v.Z / speed };
	} else { // A ball that lies still starts to roll away from you.
		shotChange.direction = Vector{ shotChange.forwardX, shotChange.forwardY, 0.0f };
	}
	shotChange.startDirection = shotChange.direction;
	shotChange.ballBase = latest.ball.location;
	shotChange.carBase = latest.car.actorState.location;
	quickCheckpointDodge = dodge;
	rewindState.atCheckpoint = false;
	rewindState.justDeletedCheckpoint = false;
	rewindState.justLoadedQuickCheckpoint = true;
	rewindState.deletion.cancel();
	quickMenu.browse = false; // Switching presets keeps the shot, so it can be saved there.
	showShotEdit();
}

void CheckpointPlugin::showShotEdit() {
	quickCheckpoint = latest;
	hasQuickCheckpoint = true;
	shotChange.shown = DodgeCheckpointStore::Fingerprint(latest);
}

void CheckpointPlugin::moveShot(int right, int away, int up) {
	beginShotEdit();
	if (shotChange.carTurned) {
		shotChange.carTurned = false;
		CameraWrapper camera = gameWrapper->GetCamera();
		const float yaw = camera ? camera.GetRotation().Yaw * CONST_UnrRotToRad : 0.0f;
		if (camera && std::cos(yaw) * shotChange.forwardX + std::sin(yaw) * shotChange.forwardY < 0.87f) {
			// It turned along with the car. Left and right are as you see them, so count from here.
			shotChange.forwardX = std::cos(yaw);
			shotChange.forwardY = std::sin(yaw);
			shotChange.ballBase = latest.ball.location;
			shotChange.carBase = latest.car.actorState.location;
			shotChange.moved = {};
		}
	}
	const Rotator& turned = latest.car.actorState.rotation;
	const float ground = BallNudge::CarGround(turned.Pitch * CONST_UnrRotToRad, turned.Roll * CONST_UnrRotToRad);
	if (BallNudge::Move(shotChange.ballBase, shotChange.carBase, ground, latest.ball.location, latest.car.actorState.location, shotChange.moved, shotChange.forwardX,
			shotChange.forwardY, static_cast<BallNudge::What>(quickMenu.move), { right, away, static_cast<float>(up) })) {
		shotChange.around.on = false;
		showShotEdit();
	}
}

// Turns the ball, the car or both to the left or right. The way they move and spin turns along.
// Both turn around the middle between them, so the shot itself stays the same.
void CheckpointPlugin::turnShot(int by) {
	beginShotEdit();
	const auto what = static_cast<BallNudge::What>(quickMenu.move);
	if (what == BallNudge::Both) {
		auto& around = shotChange.around;
		const Vector ball = latest.ball.location, car = latest.car.actorState.location;
		if (!around.on) {
			around = { true, 0, shotChange.ballBase, shotChange.carBase, Vector{ (ball.X + car.X) / 2, (ball.Y + car.Y) / 2, 0 },
				Vector{ shotChange.forwardX, shotChange.forwardY, 0 } };
		}
		const int steps = around.steps + by; // From where it began, so going back ends in the same place.
		const Vector ballBase = BallNudge::TurnedAround(around.ball, around.middle, steps);
		const Vector carBase = BallNudge::TurnedAround(around.car, around.middle, steps);
		const Vector forward = BallNudge::Turned(around.forward, steps);
		const Vector toBall = BallNudge::Place(ballBase, shotChange.moved, BallNudge::Ball, forward.X, forward.Y);
		const Vector toCar = BallNudge::Place(carBase, shotChange.moved, BallNudge::Car, forward.X, forward.Y);
		if ((BallNudge::Inside(ball, BallNudge::Radius) && !BallNudge::Inside(toBall, BallNudge::Radius)) ||
			(BallNudge::Inside(car, BallNudge::CarRadius) && !BallNudge::Inside(toCar, BallNudge::CarRadius))) {
			showNotice("There is a wall in the way");
			return;
		}
		around.steps = steps;
		shotChange.ballBase = ballBase;
		shotChange.carBase = carBase;
		shotChange.forwardX = forward.X; // The camera turns along.
		shotChange.forwardY = forward.Y;
		latest.ball.location = toBall;
		latest.car.actorState.location = toCar;
	}
	auto& turned = shotChange.turned;
	turned.of[what] = BallNudge::Wrapped(turned.of[what] + by);
	const GameState start = shotChange.mirrored ? shotChange.original.mirror() : shotChange.original;
	if (what != BallNudge::Car) {
		const int steps = turned.of[BallNudge::Ball] + turned.of[BallNudge::Both];
		const Vector velocity = latest.ball.velocity;
		BallNudge::TurnInPlace(latest.ball, start.ball, steps);
		shotChange.direction = BallNudge::Turned(shotChange.startDirection, steps);
		if (shotChange.speedChanged) {
			const float speed = std::sqrt(velocity.X * velocity.X + velocity.Y * velocity.Y + velocity.Z * velocity.Z);
			const Vector& d = shotChange.direction;
			latest.ball.velocity = Vector{ d.X * speed, d.Y * speed, d.Z * speed };
		}
	}
	if (what != BallNudge::Ball) {
		BallNudge::TurnInPlace(latest.car.actorState, start.car.actorState, turned.of[BallNudge::Car] + turned.of[BallNudge::Both]);
		shotChange.carTurned = shotChange.carTurned || what == BallNudge::Car;
	}
	showShotEdit();
}

void CheckpointPlugin::changeBallSpeed(int by) {
	beginShotEdit();
	const int speed = std::min(std::max(BallNudge::Speed(latest.ball.velocity) + by * BallNudge::SpeedStep, 0), BallNudge::MaxSpeed);
	const float units = speed * BallNudge::KmhToUnits;
	shotChange.speedChanged = true;
	const Vector& d = shotChange.direction;
	latest.ball.velocity = Vector{ d.X * units, d.Y * units, d.Z * units };
	showShotEdit();
}

void CheckpointPlugin::changeShotCar(int boost, bool flip) {
	beginShotEdit();
	if (boost != 0) {
		const int now = static_cast<int>(std::lround(latest.car.boostAmount * 100));
		latest.car.boostAmount = std::min(std::max(now + boost, 0), 100) / 100.0f;
	}
	if (flip) {
		latest.car.hasDodge = !latest.car.hasDodge;
		latest.car.lastJumped = -1; // No time limit, like after a flip reset.
	}
	showShotEdit();
}

void CheckpointPlugin::mirrorShotEdit() {
	beginShotEdit();
	latest = latest.mirror();
	quickCheckpointDodge = DodgeHistory::Mirror(quickCheckpointDodge);
	shotChange.mirrored = !shotChange.mirrored;
	shotChange.forwardX *= -1;
	shotChange.direction.X *= -1;
	for (auto& steps : shotChange.moved.of) {
		steps.right *= -1;
	}
	for (int& steps : shotChange.turned.of) {
		steps *= -1;
	}
	shotChange.startDirection.X *= -1;
	shotChange.ballBase.X *= -1;
	shotChange.carBase.X *= -1;
	shotChange.around.on = false;
	showShotEdit();
}

// The saved shot that is on screen or being changed. As many as there are shots if it isn't one.
size_t CheckpointPlugin::ratedShot() {
	const size_t i = editingShot() ? editedShot() : rewindMode && rewindState.atCheckpoint ? curCheckpoint : checkpoints.size();
	return i < checkpoints.size() && i < shotInfo.size() ? copyOf(i) : checkpoints.size();
}

// Easy, medium, hard or nothing. It says something about the shot and doesn't change it, so
// there is nothing to save or undo. Varied copies stay the same as their exact shot.
void CheckpointPlugin::rateShot(int by) {
	const size_t shot = ratedShot();
	if (shot >= checkpoints.size()) {
		return;
	}
	const int level = (ShotTags::DifficultyOf(ShotTags::Split(shotInfo[shot].tags)) + 1 + (by < 0 ? 3 : 1)) % 4 - 1;
	for (size_t i = 0; i < checkpoints.size() && i < shotInfo.size(); i++) {
		if (copyOf(i) != shot) {
			continue;
		}
		auto tags = ShotTags::Split(shotInfo[i].tags);
		for (const char* d : ShotTags::Difficulty) {
			ShotTags::Remove(tags, d);
		}
		if (level >= 0) {
			ShotTags::Add(tags, ShotTags::Difficulty[level]);
		}
		shotInfo[i].tags = ShotInfoStore::CleanName(ShotTags::Join(tags), ShotInfoStore::MaxNote);
	}
	infoRevision++;
	infoChanged = true;
}

// The shot on screen is now this one in the preset.
void CheckpointPlugin::finishShotEdit(size_t index, const DodgeHistoryState& dodge, bool mirroredLoad) {
	curCheckpoint = index;
	deletedGap = CheckpointCursor::NO_GAP;
	selectedCheckpointDodge = dodge;
	hasQuickCheckpoint = false;
	rewindState.justLoadedQuickCheckpoint = false;
	rewindState.atCheckpoint = true;
	ignoreUntilReleased = checkpointButtonHeld(); // This press must not start deleting the shot.
	shotLoaded = true;
	shotMirrored = mirroredLoad;
	ghostKey = showGhost ? ShotInfoStore::Fingerprint(checkpoints[index]) : 0;
	quickMenu.browse = true;
	shotChange = {};
}

void CheckpointPlugin::saveShotEdit() {
	const size_t i = editedShot();
	if (!editingShot() || i >= checkpoints.size()) {
		return;
	}
	std::vector<size_t> copies; // Varied copies stay with their exact shot.
	for (size_t k = 0; k < checkpoints.size(); k++) {
		if (k != i && copyOf(k) == i) {
			copies.push_back(k);
		}
	}
	// The shot may have been on screen mirrored because of "Randomly mirror shots".
	checkpoints[i] = shotChange.mirroredLoad ? latest.mirror() : latest;
	checkpointDodge.resize(checkpoints.size());
	if (shotChange.mirrored) {
		checkpointDodge[i] = DodgeHistory::Mirror(checkpointDodge[i]);
	}
	for (size_t k : copies) {
		checkpoints[k] = checkpoints[i];
		checkpointDodge[k] = checkpointDodge[i];
	}
	copies.push_back(i);
	for (size_t k : copies) {
		if (k < shotInfo.size() && shotInfo[k].save != shotChange.save) {
			shotInfo[k].setSave(shotChange.save);
			infoRevision++;
			infoChanged = true;
		}
	}
	forgetDeletedShot();
	saveCheckpointFile();
	finishShotEdit(i, quickCheckpointDodge, shotChange.mirroredLoad);
	showNotice("Shot " + shotNumber(i) + " changed");
}

void CheckpointPlugin::saveShotEditAsNew() {
	beginShotEdit();
	const size_t from = editedShot();
	ShotInfo info;
	if (from < shotInfo.size()) {
		const auto& old = shotInfo[from];
		info.note = old.note;
		info.tags = old.tags;
		info.vary = old.vary;
		if (!old.name.empty()) {
			info.name = ShotTags::NextName(old.name, [this](const std::string& name) {
				return std::any_of(shotInfo.begin(), shotInfo.end(), [&name](const ShotInfo& s) { return s.name == name; });
			});
		}
	}
	info.save = shotChange.save;
	const DodgeHistoryState dodge = quickCheckpointDodge;
	shotInfo.resize(checkpoints.size());
	checkpointDodge.resize(checkpoints.size());
	locks.resize(checkpoints.size());
	checkpoints.push_back(latest);
	checkpointDodge.push_back(dodge);
	shotInfo.push_back(info);
	locks.push_back(false);
	infoRevision++;
	infoChanged = true;
	forgetDeletedShot();
	saveCheckpointFile();
	finishShotEdit(checkpoints.size() - 1, dodge, false);
	showNotice("Saved as shot " + shotNumber(checkpoints.size() - 1));
}

void CheckpointPlugin::undoShotEdit() {
	if (!editingShot()) {
		return;
	}
	const size_t i = editedShot();
	latest = shotChange.original;
	if (i < checkpoints.size()) {
		finishShotEdit(i, shotChange.originalDodge, shotChange.mirroredLoad);
	} else {
		quickCheckpointDodge = shotChange.originalDodge;
		quickCheckpoint = latest;
		shotChange = {};
	}
}
