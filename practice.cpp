/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include <array>
#include "CheckpointPlugin.h"
#include "bakkesmod/wrappers/GameObject/CameraWrapper.h"
#include <cmath>

// Practice modes, countdown, scores and ghost. Everything here does
// nothing while it is off. Counting goals and the paths of a frozen shot are on by default.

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
	{
		auto cv = cvarManager->registerCvar("cpt_varied_shots", "1", "Shots with a different start: 0 = start as saved and leave out the copies", true, true, 0, true, 1);
		variedShots = cv.getBoolValue();
		cv.addOnValueChanged([this](std::string, CVarWrapper now) {
			if (variedShots != now.getBoolValue()) {
				variedShots = !variedShots;
				variedShotsChanged();
			}
		});
	}
	{
		auto cv = cvarManager->registerCvar("cpt_goal_delay", "0.5", "Seconds between a goal and the next try, if that loads by itself. Freeplay only", true, true, 0, true, 4);
		cv.addOnValueChanged([this](std::string, CVarWrapper now) {
			goalWait = std::min(std::max(now.getFloatValue(), 0.0f), 4.0f);
		});
		cv.notify();
	}
	intvar("cpt_countdown", "Seconds to count down before a shot starts, 0 = off", &countdownSeconds, 0, 0, 5);
	boolvar("cpt_track_goals", "Count tries and goals for each saved checkpoint in Freeplay", &trackGoals, true);
	boolvar("cpt_path_nose", "Show where the nose of the car turns to from the frozen shot", &showNosePath, true);
	boolvar("cpt_path_ball", "Show where the ball goes from the frozen shot", &showBallPath, true);
	boolvar("cpt_path_car", "Show where the car goes from the frozen shot", &showCarPath, true);
	intvar("cpt_path_width", "How thick the paths of the frozen shot are", &pathWidth, 5, 2, 12);
	intvar("cpt_path_style", "Look of the paths of the frozen shot: 0 = glow, 1 = light trail, 2 = dots", &pathStyle, 0, 0, 2);
	intvar("cpt_path_opacity", "How visible the paths of the frozen shot are, in percent", &pathOpacity, 100, 10, 100);
	intvar("cpt_path_hidden", "How visible the paths of the frozen shot are behind the car and the ball, in percent", &pathHidden, 50, 0, 100);
	boolvar("cpt_show_ghost", "Show the path of your fastest goal for each checkpoint", &showGhost);
	intvar("cpt_mastery", "Goals in the last 10 tries to count a checkpoint as learned, 0 = off", &masteryGoals, 7, 0, 10);
	{
		auto cv = cvarManager->registerCvar("cpt_more_time_key", moreKeySetting,
			"Button to hold for 5 more minutes on the last try of a step: camera = the one that switches your camera, off = none, or the name of a button", true);
		moreKeySetting = cv.getStringValue();
		cv.addOnValueChanged([this](std::string, CVarWrapper now) {
			moreKeySetting = now.getStringValue();
			findMoreKeys();
		});
	}
	intvar("cpt_corner", "Text in the corner while frozen: 0 = everything, 1 = only the shot number, 2 = nothing", &cornerShow, 0, 0, 2);
	intvar("cpt_corner_pack", "Name of the shot pack above the shot number: 0 = always, 1 = during a training, 2 = never", &cornerPack, 0, 0, 2);
	intvar("cpt_corner_size", "Size of the corner text in percent", &cornerSize, 100, 50, 150);
	intvar("cpt_corner_x", "Position of the corner text from the left, in percent of the screen", &cornerX, 80, 0, 95);
	intvar("cpt_corner_y", "Position of the corner text from the top, in percent of the screen", &cornerY, 1, 0, 90);
	for (auto place : { std::make_pair("cpt_message_x", &messageX), std::make_pair("cpt_message_y", &messageY) }) {
		const int most = place.second == &messageX ? 100 : 90;
		auto cv = cvarManager->registerCvar(place.first, std::to_string(*place.second),
			place.second == &messageX ? "Position of messages: 0 = left, 100 = right" : "Position of messages from the top, in percent of the screen",
			true, true, 0, true, static_cast<float>(most));
		cv.addOnValueChanged([this, place, most](std::string old, CVarWrapper now) {
			*place.second = std::min(std::max(now.getIntValue(), 0), most);
			if (old != now.getStringValue() && gameWrapper->IsInFreeplay()) {
				showPlanNotice("Messages show up here", 3.0);
			}
		});
		*place.second = std::min(std::max(cv.getIntValue(), 0), most);
	}
	registerPanelCVars();
	cvarManager->registerCvar("cpt_favorites", "", "Favorite shot packs, separated by |");
	cvarManager->registerCvar("cpt_packs_added", "", "Shot packs that were added, separated by |");
}

Practice::Mode CheckpointPlugin::currentPracticeMode() const {
	if (planRun.running() && planRun.step() < planSteps().size() && !playingPack()) {
		return static_cast<Practice::Mode>(planSteps()[planRun.step()].mode);
	}
	return practiceMode != 0 ? static_cast<Practice::Mode>(practiceMode) : randomizeLoads ? Practice::Random : Practice::SameShot;
}

// The exact shot that a varied one was copied from, or the shot itself if it is no such copy.
size_t CheckpointPlugin::copyOf(size_t shot) const {
	if (shot >= checkpoints.size() || shot >= shotInfo.size() || shotInfo[shot].vary == 0) {
		return shot;
	}
	for (size_t i = 0; i < checkpoints.size() && i < shotInfo.size(); i++) {
		if (shotInfo[i].vary == 0 && Variation::SameStart(checkpoints[i], checkpoints[shot])) {
			return i;
		}
	}
	return shot;
}

// Varied copies have the number of their exact shot: 1, 1V, 2, 2V. Any other shot that
// varies also gets a V. Only worked out again when the shots change, as it's drawn every frame.
std::string CheckpointPlugin::shotNumber(size_t shot) {
	if (numbersShots != shotsRevision || numbersInfo != infoRevision || shotNumbers.size() != checkpoints.size()) {
		numbersShots = shotsRevision;
		numbersInfo = infoRevision;
		shotNumbers.assign(checkpoints.size(), "");
		shotTotal = 0;
		for (size_t i = 0; i < checkpoints.size(); i++) {
			if (copyOf(i) == i) {
				shotNumbers[i] = std::to_string(++shotTotal);
			}
		}
		for (size_t i = 0; i < checkpoints.size() && i < shotInfo.size(); i++) {
			if (shotInfo[i].vary > 0) {
				shotNumbers[i] = shotNumbers[copyOf(i)] + "V";
			}
		}
	}
	return shot < shotNumbers.size() ? shotNumbers[shot] : std::to_string(shot + 1);
}

bool CheckpointPlugin::leftOut(size_t shot) const {
	return !playsVaried() && copyOf(shot) != shot;
}

// Shows the change right away.
void CheckpointPlugin::variedShotsChanged() {
	if (!rewindMode || !rewindState.atCheckpoint || curCheckpoint >= checkpoints.size() || editingShot()) {
		return;
	}
	if (!variedShots) {
		curCheckpoint = copyOf(curCheckpoint);
	}
	rewindState.deletion.cancel();
	loadShot(shotMirrored);
}

// Loads the shot to play next: after a try, or when the player asks for one.
void CheckpointPlugin::loadForPlay() {
	learnedShot = false;
	finishAttempt();
	updatePlan();
	const bool finisher = playingFinisher() && !hasQuickCheckpoint && pickMissedShot();
	std::vector<ShotInfo> without; // The same, but skips copies while shots don't vary.
	for (size_t i = 0; i < shotInfo.size(); i++) {
		if (leftOut(i)) {
			if (without.empty()) {
				without = shotInfo;
			}
			without[i].skip = true;
		}
	}
	const auto& shots = without.empty() ? shotInfo : without;
	const auto mode = learnedShot && currentPracticeMode() == Practice::SameShot ? Practice::InOrder : currentPracticeMode();
	bool pick = triesAtShot >= triesPerShot || learnedShot;
	if (!pick && triesAtShot == 0 && curCheckpoint < shotInfo.size()) { // Don't start on a skipped shot.
		pick = !Practice::Eligible(shots, planMastery())[curCheckpoint];
	}
	const bool tagged = !finisher && playingList() && !hasQuickCheckpoint && pickTagShot();
	if (tagged) {
		// Already picked.
	} else if (finisher) {
		triesAtShot = 0;
	} else if (!hasQuickCheckpoint && !checkpoints.empty() && mode != Practice::SameShot && pick) {
		const size_t from = deletedGap != CheckpointCursor::NO_GAP && mode == Practice::InOrder
			? (deletedGap == 0 ? checkpoints.size() - 1 : deletedGap - 1) : curCheckpoint;
		curCheckpoint = Practice::Pick(mode, from, shots, rand() / (RAND_MAX + 1.0), planMastery());
		triesAtShot = 0;
	}
	const int tries = triesAtShot;
	loadLatestCheckpoint();
	triesAtShot = tries;
	if (!shotMessage.empty()) { // Only a practice plan sets one.
		showPlanNotice(shotMessage, planRun.running() ? 6.0 : 10.0); // Also while driving. The end of a plan stays longer.
		shotMessage.clear();
	}
	if (countdownSeconds > 0 && rewindMode) {
		countdownEnd = gameWrapper->GetGameEventAsServer().GetSecondsElapsed() + countdownSeconds;
		countdownLeft = static_cast<float>(countdownSeconds);
	}
}

// Called when a saved checkpoint starts playing.
void CheckpointPlugin::startAttempt() {
	triesAtShot++;
	seen.played++;
	if (!gameWrapper->IsInFreeplay() || curCheckpoint >= shotInfo.size() || !(countsGoals() || showGhost)) {
		return;
	}
	attemptStarted = steadySeconds();
	attempt.start(shotInfo[curCheckpoint].id, attemptStarted);
	ghostPath.clear();
	ghostTick = 0;
	goalSpeed = 0;
}

// Called when a car hits the ball.
void CheckpointPlugin::touchBall(float now) {
	if (!rewindMode && playingFromCheckpoint && shotLoaded && !hasQuickCheckpoint &&
		curCheckpoint < shotInfo.size() && shotInfo[curCheckpoint].save) {
		saveTimer.touch(now);
	}
}

// Learned shots only make way for others during a practice plan.
int CheckpointPlugin::planMastery() const {
	return planRun.running() ? learnGoals() : 0;
}

// Goals to learn a shot: a step of the plan can have its own.
int CheckpointPlugin::learnGoals() const {
	if (planRun.running() && planRun.step() < planSteps().size() && planSteps()[planRun.step()].learn >= 0) {
		return planSteps()[planRun.step()].learn;
	}
	return masteryGoals;
}

bool CheckpointPlugin::countsGoals() const {
	return trackGoals || masteryGoals > 0 || planRun.running() || currentPracticeMode() == Practice::WeakShots;
}

void CheckpointPlugin::finishAttempt() {
	const double now = steadySeconds();
	const auto id = attempt.id();
	const double seconds = attempt.elapsed(now);
	const auto played = std::find_if(shotInfo.begin(), shotInfo.end(), [id](const ShotInfo& info) { return info.id == id; });
	const bool save = played != shotInfo.end() && played->save;
	if (save && !attempt.scored()) { // Only a save if you touched it and it stayed out for a moment.
		auto server = gameWrapper->GetGameEventAsServer();
		if (!server || !saveTimer.done(server.GetSecondsElapsed())) {
			attempt.cancel();
			return;
		}
	}
	const auto result = attempt.finish(now, save ? 0.0 : Practice::Attempt::MIN_SECONDS);
	if (result == Practice::Attempt::Result::None) {
		return;
	}
	const bool goal = result == Practice::Attempt::Result::Goal && !save;
	const bool success = goal || (save && result == Practice::Attempt::Result::Miss);
	if (countsGoals()) {
		for (auto& info : shotInfo) {
			if (info.id == id) {
				const int needed = learnGoals();
				const bool learned = Practice::Learned(info, needed);
				info.add(success);
				if (goal && (info.bestSeconds <= 0 || seconds < info.bestSeconds)) {
					if (info.bestSeconds > 0) {
						if (planRun.running()) {
							char text[48];
							std::snprintf(text, sizeof(text), "New best: %.1f seconds", seconds);
							shotMessage = text;
						}
						session.bests++;
					}
					info.bestSeconds = static_cast<float>(seconds);
				}
				if (goal && goalSpeed > info.bestSpeed) {
					info.bestSpeed = goalSpeed;
				}
				if (!learned && Practice::Learned(info, needed)) {
					session.learned++;
					if (planRun.running()) {
						this->result.learned++;
						learnedShot = true;
						shotMessage = "You learned " + (info.name.empty() ? "shot " + shotNumber(static_cast<size_t>(&info - shotInfo.data())) : info.name) + ": " +
							std::to_string(info.recentGoals()) + " of your last " + std::to_string(std::min(info.tries, 10)) +
							(info.save ? " were saves!" : " went in!");
					}
				}
				const auto index = static_cast<size_t>(&info - shotInfo.data());
				if (index < checkpoints.size()) {
					Trainer::AddTry(missed, loadedPreset.filename().string(), ShotInfoStore::Fingerprint(checkpoints[index]), success);
					if (planRun.running() && !success) {
						this->result.miss(loadedPreset.filename().string(), ShotInfoStore::Fingerprint(checkpoints[index]),
							info.name.empty() ? QuickTraining::PackName(loadedPreset.filename().string()) + ", shot " + shotNumber(index) : info.name);
					}
					if (playingList()) {
						tagShots.played(loadedPreset.filename().string(), ShotInfoStore::Fingerprint(checkpoints[index]), success);
					}
					for (auto& list : stepShots) { // The next steps look at these scores.
						list.played(loadedPreset.filename().string(), ShotInfoStore::Fingerprint(checkpoints[index]), success);
					}
				}
				if (planRun.running()) {
					planTries++;
					planGoals += success ? 1 : 0;
					stepTries++;
					stepGoals += success ? 1 : 0;
					this->result.add(success);
				}
				session.tries++;
				session.goals += success ? 1 : 0;
				unsavedDay.tries++;
				unsavedDay.goals += success ? 1 : 0;
				unsavedDay.seconds += std::min(now - attemptStarted, 60.0);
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
		scoreAttempt(state.ball);
	}
}

void CheckpointPlugin::scoreAttempt(const ActorState& ball) {
	if (attempt.active() && !attempt.scored()) {
		const Vector& v = ball.velocity;
		goalSpeed = static_cast<int>(std::sqrt(v.X * v.X + v.Y * v.Y + v.Z * v.Z) * 0.036f + 0.5f);
		attempt.goal(steadySeconds());
	}
}

// Names and scores go to disk when a session ends or the menu is open.
void CheckpointPlugin::flushShotInfo() {
	if (!planRun.running()) { // A plan switches presets between tries, so write less.
		flushHistory();
	}
	saveReadyShots();
	if (!planRun.running() && !planRun.paused() && !preparing) {
		readyShots.clear();
	}
	if (!infoChanged || loadedPreset.empty()) {
		return;
	}
	infoChanged = false;
	if (!ShotInfoStore::Save(loadedPreset, checkpoints, shotInfo)) {
		cvarManager->log("Freeplay Checkpoint Trainer: could not save shot names and scores");
	}
}

// Only while a saved shot is frozen. The paths are worked out again when the shot changes.
void CheckpointPlugin::renderFuture(CanvasWrapper canvas) {
	if (!(showNosePath || showBallPath || showCarPath) || !rewindMode || !(rewindState.atCheckpoint || editingShot())) {
		return;
	}
	const ActorState& car = latest.car.actorState;
	const ActorState& ball = latest.ball;
	const auto same = [](const Vector& a, const Vector& b) { return a.X == b.X && a.Y == b.Y && a.Z == b.Z; };
	if (!future.ready || !same(car.location, future.car.location) || !same(car.velocity, future.car.velocity) ||
		!same(car.angVelocity, future.car.angVelocity) || car.rotation.Pitch != future.car.rotation.Pitch ||
		car.rotation.Yaw != future.car.rotation.Yaw || car.rotation.Roll != future.car.rotation.Roll ||
		!same(ball.location, future.ball.location) || !same(ball.velocity, future.ball.velocity)) {
		future.ready = true;
		future.car = car;
		future.ball = ball;
		const auto point = [](const Vector& v) { return FuturePath::Point{v.X, v.Y, v.Z}; };
		future.ballPath = FuturePath::Flight(point(ball.location), point(ball.velocity), FuturePath::BallRadius,
			FuturePath::BallDrag, FuturePath::BallSpeed, 1.0f);
		future.carPath = FuturePath::Flight(point(car.location), point(car.velocity), FuturePath::CarRadius, 0, FuturePath::CarSpeed, 1.0f);
		const float pitch = car.rotation.Pitch * CONST_UnrRotToRad, yaw = car.rotation.Yaw * CONST_UnrRotToRad, roll = car.rotation.Roll * CONST_UnrRotToRad;
		const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw), cr = std::cos(roll), sr = std::sin(roll);
		const FuturePath::Point forward{cp * cy, cp * sy, sp};
		const FuturePath::Point up{-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp};
		Vector offset{13.9f, 0, 20.8f}, half{59.0f, 42.1f, 18.1f}; // An Octane, if the game doesn't tell.
		ServerWrapper server = gameWrapper->GetGameEventAsServer();
		CarWrapper body = server ? server.GetGameCar() : CarWrapper(0);
		if (!body.IsNull()) {
			const Vector size = body.GetLocalCollisionExtent();
			if (size.X > 20 && size.X < 200 && size.Y > 10 && size.Y < 200 && size.Z > 5 && size.Z < 100) {
				half = size;
				offset = body.GetLocalCollisionOffset();
			}
		}
		// A low, long body down to the wheels, and a smaller cabin on top of it.
		const float top = offset.Z + half.Z, middle = offset.Z + half.Z * 0.1f, bottom = -12.0f;
		future.solid.forward = forward;
		future.solid.up = up;
		future.solid.side = FuturePath::Cross(up, forward);
		future.solid.boxes[0] = {{offset.X, offset.Y, (middle + bottom) * 0.5f}, {half.X * 0.95f, half.Y * 0.9f, (middle - bottom) * 0.5f}};
		future.solid.boxes[1] = {{offset.X - half.X * 0.2f, offset.Y, (top + middle) * 0.5f - 1.0f}, {half.X * 0.5f, half.Y * 0.65f, (top - middle) * 0.5f}};
		future.nosePath.clear();
		if (car.location.Z > 25.0f || up.z < 0.9f) { // On its wheels it doesn't spin freely.
			future.nosePath = FuturePath::Nose(point(car.angVelocity), forward, up, 80.0f, 10.0f, 0.6f);
			for (auto& p : future.nosePath) {
				p = {p.x + car.location.X, p.y + car.location.Y, p.z + car.location.Z};
			}
		}
	}
	// Every tick the shot is put back and the game moves it a bit before drawing it, together with the camera.
	// Lines that stay in place would shake, so all of them move with the car, like the camera. The ball moves
	// at its own speed, so a line that follows the ball would shake too.
	const auto shift = [](ActorWrapper actor, const Vector& at) {
		if (actor.IsNull()) {
			return FuturePath::Point{};
		}
		const Vector now = actor.GetLocation();
		const FuturePath::Point moved{now.X - at.X, now.Y - at.Y, now.Z - at.Z};
		return FuturePath::Length(moved) < 200.0f ? moved : FuturePath::Point{}; // Farther: another shot is on its way.
	};
	ServerWrapper sw = gameWrapper->GetGameEventAsServer();
	if (!sw) {
		return;
	}
	const auto moved = shift(sw.GetGameCar(), car.location);
	auto solid = future.solid;
	solid.car = {car.location.X + moved.x, car.location.Y + moved.y, car.location.Z + moved.z};
	solid.ball = {ball.location.X + moved.x, ball.location.Y + moved.y, ball.location.Z + moved.z};
	if (showCarPath) {
		drawFuture(canvas, future.carPath, 0, solid, {moved, 80, 165, 255});
	}
	if (showNosePath) {
		drawFuture(canvas, future.nosePath, 0, solid, {moved, 255, 170, 60});
	}
	if (showBallPath) {
		drawFuture(canvas, future.ballPath, FuturePath::BallRadius, solid, {moved, 225, 235, 255});
	}
}

// inside: this much of the start is left out, because it is inside the ball.
void CheckpointPlugin::drawFuture(CanvasWrapper& canvas, const FuturePath::Path& path, float inside, const FuturePath::Solid& solid, const FutureLook& look) {
	using FuturePath::Point;
	CameraWrapper camera = gameWrapper->GetCamera();
	size_t first = 0;
	while (first < path.size() && FuturePath::Length({path[first].x - path[0].x, path[first].y - path[0].y, path[first].z - path[0].z}) < inside) {
		first++;
	}
	if (!camera || path.size() < first + 2) {
		return;
	}
	const Vector location = camera.GetLocation();
	const Point eye{location.X, location.Y, location.Z};
	const Rotator rotation = camera.GetRotation();
	const float pitch = rotation.Pitch * CONST_UnrRotToRad;
	const float yaw = rotation.Yaw * CONST_UnrRotToRad;
	const Point ahead{std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch)};
	const auto depth = [&](const Point& p) { return FuturePath::Dot({p.x - eye.x, p.y - eye.y, p.z - eye.z}, ahead); };
	constexpr float NEAREST = 50.0f; // Closer or behind the camera would be drawn in the wrong place.
	const auto line = FuturePath::Visible(path, first, look.shift, [&](const Point& p) {
		return depth(p) <= NEAREST ? FuturePath::Sight::None : FuturePath::Hides(solid, eye, p) ? FuturePath::Sight::Behind : FuturePath::Sight::Clear;
	});
	if (line.count < 2) {
		return;
	}

	const float scale = std::max(0.7f, canvas.GetSize().Y / 1080.0f);
	const float start = std::max(depth({path[first].x + look.shift.x, path[first].y + look.shift.y, path[first].z + look.shift.z}), NEAREST);
	struct Spot {
		Vector2F at{0, 0};
		float size = 1;
	};
	std::array<Spot, std::tuple_size<decltype(line.points)>::value> spots;
	float length = 0;
	for (int i = 0; i < line.count; i++) {
		const Point& p = line.points[i].at;
		spots[i].at = canvas.ProjectF(Vector{p.x, p.y, p.z});
		// Thicker towards you and thinner away from you, like something in the arena.
		spots[i].size = std::min(std::max(start / std::max(depth(p), NEAREST), 0.45f), 2.0f);
		if (line.points[i].joined) {
			length += std::hypot(spots[i].at.X - spots[i - 1].at.X, spots[i].at.Y - spots[i - 1].at.Y);
		}
	}
	if (length < 6.0f * scale) {
		return; // It hardly moves.
	}

	// Everything is made of lines: the game draws FillTriangle solid, whatever its opacity is.
	const auto color = [&](bool light, bool behind, float alpha) {
		const auto part = [light](unsigned char value) {
			return static_cast<char>(static_cast<unsigned char>(light ? value + (255 - value) * 0.55f : value));
		};
		canvas.SetColor(part(look.r), part(look.g), part(look.b),
			static_cast<char>(static_cast<unsigned char>(std::min(std::max(alpha * (behind ? pathHidden : pathOpacity) / 100.0f, 0.0f), 1.0f) * 255.0f)));
	};
	const float base = pathWidth * scale;
	// One layer. The soft ones skip every other point, which nobody can see, and what is behind something.
	const auto strip = [&](bool light, bool soft, float width, float narrowing, float alpha, float fading) {
		const auto wide = [&](int i) {
			return base * width * spots[i].size * (narrowing > 0 ? std::pow(std::max(1.0f - line.points[i].done, 0.0f), narrowing) : 1.0f);
		};
		int before = 0;
		for (int i = 1; i < line.count; i++) {
			const auto& point = line.points[i];
			if (!point.joined || (point.behind && (soft || !point.dash || pathHidden == 0))) {
				before = i;
				continue;
			}
			if (soft && i - before == 1 && i + 1 < line.count && line.points[i + 1].joined && !line.points[i + 1].behind) {
				continue;
			}
			color(light, point.behind, alpha * (1.0f - fading * point.done));
			canvas.DrawLine(spots[before].at, spots[i].at, std::max((wide(before) + wide(i)) * 0.5f, 1.0f));
			before = i;
		}
	};
	if (pathStyle == Trail) {
		strip(false, true, 3.6f, 0.8f, 0.16f, 0);
		strip(true, false, 1.5f, 0.8f, 0.9f, 0);
		return;
	}
	if (pathStyle == Dots) {
		strip(false, false, 0.45f, 0, 0.5f, 0);
		for (int i = 0; i < line.count; i++) {
			const auto& point = line.points[i];
			if (!point.dot || (point.behind && pathHidden == 0)) {
				continue;
			}
			const auto round = [&](float radius) { // Slices from top to bottom.
				const int slices = std::min(std::max(static_cast<int>(radius), 4), 8);
				const float high = 2.0f * radius / slices;
				for (int k = 0; k < slices; k++) {
					const float y = -radius + high * k, middle = y + high * 0.5f;
					canvas.DrawLine(Vector2F{spots[i].at.X, spots[i].at.Y + y}, Vector2F{spots[i].at.X, spots[i].at.Y + y + high},
						2.0f * std::sqrt(std::max(radius * radius - middle * middle, 0.0f)));
				}
			};
			const float radius = std::max(base * 0.62f * spots[i].size, 1.5f), alpha = 1.0f - 0.35f * point.done;
			if (!point.behind) {
				color(false, false, 0.22f * alpha);
				round(radius * 2.1f);
			}
			color(true, point.behind, 0.95f * alpha);
			round(radius);
		}
	} else {
		strip(false, true, 5.0f, 0, 0.12f, 0.4f);
		strip(false, true, 2.6f, 0, 0.22f, 0.4f);
		strip(true, false, 0.8f, 0, 0.95f, 0.3f);
	}

	const int last = line.count - 1;
	const bool behind = line.points[last].behind;
	if (!line.whole || length < 16.0f * scale || (behind && pathHidden == 0)) {
		return; // The end is behind the camera, or there is no room for an arrow.
	}
	int from = last - 1; // Far enough back to know the direction on the screen.
	while (from > 0 && line.points[from].joined && std::hypot(spots[last].at.X - spots[from].at.X, spots[last].at.Y - spots[from].at.Y) < 4.0f * scale) {
		from--;
	}
	const float x = spots[last].at.X - spots[from].at.X, y = spots[last].at.Y - spots[from].at.Y, size = std::hypot(x, y);
	if (size < 0.5f) {
		return;
	}
	const bool glow = pathStyle == Glow;
	const float tip = (glow ? 8.0f * scale + base * 3.0f : 6.0f * scale + base * 1.8f) * std::max(0.8f, spots[last].size);
	const float wide = tip * (glow ? 0.84f : 0.72f);
	const Vector2F end = spots[last].at;
	const int slices = std::min(std::max(static_cast<int>(tip / 1.5f), 6), 16);
	color(true, behind, 0.95f);
	for (int k = 0; k < slices; k++) {
		const float a = tip * k / slices / size, b = tip * (k + 1) / slices / size;
		canvas.DrawLine(Vector2F{end.X + x * a, end.Y + y * a}, Vector2F{end.X + x * b, end.Y + y * b}, wide * (1.0f - (k + 0.5f) / slices));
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

// For one shot.
void CheckpointPlugin::menuSetShotDetails(const ShotSelection& selection, const std::string& name,
	const std::string& note, const std::string& tags) {
	runMenuAction([this, selection, name, note, tags] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		for (size_t i : selection.shots) {
			shotInfo[i].name = ShotInfoStore::CleanName(name);
			shotInfo[i].note = ShotInfoStore::CleanName(note, ShotInfoStore::MaxNote);
			shotInfo[i].tags = ShotInfoStore::CleanName(tags, ShotInfoStore::MaxNote);
		}
		infoRevision++;
		infoChanged = true;
	});
}

// Adds and removes tags, and leaves the other tags of each shot alone.
void CheckpointPlugin::menuTagShots(const ShotSelection& selection, const std::vector<std::string>& before,
	const std::vector<std::string>& after) {
	runMenuAction([this, selection, before, after] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		for (size_t i : selection.shots) {
			auto& tags = shotInfo[i].tags;
			const auto next = ShotTags::Join(ShotTags::Change(ShotTags::Split(tags), before, after));
			if (next.size() > ShotInfoStore::MaxNote && next.size() > tags.size()) { // Never half a tag.
				report("a shot can't have more tags than that");
				continue;
			}
			tags = ShotInfoStore::CleanName(next, ShotInfoStore::MaxNote);
		}
		infoRevision++;
		infoChanged = true;
	});
}

void CheckpointPlugin::menuSetShotType(const ShotSelection& selection, bool save) {
	runMenuAction([this, selection, save] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		for (size_t i : selection.shots) {
			shotInfo[i].setSave(save);
		}
		infoRevision++;
		infoChanged = true;
	});
}

// others: whether the shots that aren't selected get the opposite.
void CheckpointPlugin::menuSkipShots(const ShotSelection& selection, bool skip, bool others) {
	runMenuAction([this, selection, skip, others] {
		std::vector<bool> selected;
		if (!selectShots(selection, selected)) {
			return;
		}
		for (size_t i = 0; i < selected.size() && i < shotInfo.size(); i++) {
			if (selected[i] || others) {
				shotInfo[i].skip = selected[i] ? skip : !skip;
			}
		}
		infoRevision++;
		infoChanged = true;
		// Show the first one that is practiced, if the shot on screen isn't anymore.
		if (rewindMode && rewindState.atCheckpoint && !planRun.running() && enabledLoads() && !editingShot() &&
			passesOver(curCheckpoint) && !passesOver(firstShot())) {
			rewindState.deletion.cancel();
			curCheckpoint = firstShot();
			loadCurCheckpoint();
		}
	});
}
