/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include "TrainingFiles.h"
#include "bakkesmod/wrappers/GameEvent/TrainingEditorWrapper.h"

// Training packs in a practice plan: going there, keeping the time, and going
// back to Freeplay. Works when a round starts and while loading, not while driving.

namespace {
	constexpr const char* DEFAULT_MAP = "Park_P"; // The one BakkesMod uses too.
	constexpr int GOALIE = 2;
}

// Of the training pack that is open. Null in other places.
static TrainingEditorSaveDataWrapper openPack(GameWrapper* game) {
	if (game->IsInCustomTraining()) {
		auto server = game->GetGameEventAsServer();
		if (server) {
			auto data = TrainingEditorWrapper(server.memory_address).GetTrainingData();
			if (data) {
				return data.GetTrainingData();
			}
		}
	}
	return TrainingEditorSaveDataWrapper(0);
}

static std::string openPackCode(GameWrapper* game) {
	auto pack = openPack(game);
	return pack ? Trainer::PackCode(pack.GetCode().ToString()) : "";
}

void CheckpointPlugin::showPlanNotice(const std::string& text, double seconds) {
	planNotice = text;
	planNoticeUntil = steadySeconds() + seconds;
}

bool CheckpointPlugin::canStartPlan() {
	if (gameWrapper->IsInFreeplay()) {
		if (enabledLoads()) {
			return true;
		}
		report(gameWrapper->IsPaused() ? "close the menu of the game first, then start the plan" :
			"the plugin is turned off in workshop maps. Go to normal Freeplay first");
		return false;
	}
	if (gameWrapper->IsInOnlineGame() || (!gameWrapper->IsInCustomTraining() && !gameWrapper->IsInReplay() &&
			gameWrapper->GetGameEventAsServer())) {
		report("leave your match first, then start the plan");
		return false;
	}
	return true;
}

void CheckpointPlugin::openFreeplay() {
	const std::string map = freeplayMap.empty() ? DEFAULT_MAP : freeplayMap;
	cvarManager->executeCommand("load_freeplay " + map);
}

void CheckpointPlugin::rememberFreeplayMap() {
	const std::string map = gameWrapper->GetCurrentMap();
	auto server = gameWrapper->GetGameEventAsServer();
	const bool workshop = server && PlaylistIds(server.GetPlaylist().GetPlaylistId()) == PlaylistIds::Workshop;
	const bool plain = std::all_of(map.begin(), map.end(), [](unsigned char c) { return std::isalnum(c) || c == '_'; });
	freeplayMap = plain && !workshop ? map : "";
}

std::string CheckpointPlugin::openTrainingCode() {
	return openPackCode(gameWrapper.get());
}

// Goes to where this step is played, unless we are there already.
void CheckpointPlugin::travelTo(const Trainer::Step& step) {
	const bool freeplay = gameWrapper->IsInFreeplay();
	const bool nowhere = !freeplay && !gameWrapper->IsInCustomTraining();
	planTrip.cancel();
	importTrip.cancel();
	const std::string code = Trainer::PackCode(step.code); // Nothing else may end up in a command.
	if (step.pack()) {
		if (code.empty() || openPackCode(gameWrapper.get()) == code) {
			return;
		}
		if (freeplay) { // To come back to the same map.
			rememberFreeplayMap();
		}
		planTrip.start(PlanTrip::Place::Pack, nowhere, steadySeconds());
	} else {
		if (freeplay) {
			return;
		}
		planTrip.start(PlanTrip::Place::Freeplay, nowhere, steadySeconds());
	}
	// Not from inside the event that got us here.
	const int number = planTrip.number();
	std::weak_ptr<bool> alive = pluginAlive;
	gameWrapper->SetTimeout([this, alive, number, code](GameWrapper*) {
		if (alive.expired() || !planTrip.active() || planTrip.number() != number || !planRun.running()) {
			return;
		}
		if (planTrip.to() == PlanTrip::Place::Pack) {
			cvarManager->executeCommand("load_training " + code);
		} else {
			openFreeplay();
		}
	}, 0.1f);
}

// Shows the current step where it is played. Not for while a trip is going on.
void CheckpointPlugin::playStep() {
	if (gameWrapper->IsInFreeplay() && enabledLoads()) {
		loadForPlay();
	} else if (!shotMessage.empty()) {
		showPlanNotice(shotMessage, planRun.running() ? 6.0 : 10.0); // The end of a plan stays longer.
		shotMessage.clear();
	}
}

// Every frame, but only while going somewhere.
void CheckpointPlugin::updateTrip() {
	if (!planRun.running() || planRun.step() >= planSteps().size()) {
		planTrip.cancel();
		return;
	}
	const double now = steadySeconds();
	const auto result = planTrip.check(gameWrapper->IsInCustomTraining(), gameWrapper->IsInFreeplay(), now);
	if (result == PlanTrip::Result::Waiting) {
		return;
	}
	const auto step = planSteps()[planRun.step()];
	planTrip.cancel();
	if (result == PlanTrip::Result::Failed) {
		if (step.pack()) {
			nextStep(); // The rest of the plan can go on.
			shotMessage = "Couldn't open \"" + step.title + "\". " + shotMessage;
			afterStep();
		} else {
			pausePlan("Couldn't open Freeplay, so your plan is paused");
		}
		return;
	}
	const std::string code = step.pack() ? openPackCode(gameWrapper.get()) : "";
	if (result == PlanTrip::Result::Elsewhere || (!code.empty() && code != Trainer::PackCode(step.code))) {
		pausePlan("Your plan is paused");
		return;
	}
	if (step.pack()) {
		auto pack = openPack(gameWrapper.get());
		if (pack) {
			packSaves = pack.GetType() == GOALIE;
			const std::string name = ShotInfoStore::CleanName(pack.GetTM_Name().ToString(), Trainer::MaxTitle);
			auto& known = (playQuick ? quickPlan : trainer.plans[trainer.plan]).steps[planRun.step()].title;
			if (!name.empty() && known == step.code) { // Added by its code only.
				known = name;
				saveTrainer();
			}
		}
		packTried = false;
		packRoundAt = now;
	}
	planRun.resume(now);
	shotMessage = stepMessage();
	playStep();
}

void CheckpointPlugin::pausePlan(const std::string& why) {
	planRun.pause();
	planHint = false;
	showPlanNotice(why + ". Continue it on the Training tab or in the quick menu", 10.0);
}

// Called every frame. Time in the pause menu of the game doesn't count.
void CheckpointPlugin::followPause() {
	const bool paused = gameWrapper->IsPaused();
	if (paused == gamePaused) {
		return;
	}
	gamePaused = paused;
	const double now = steadySeconds();
	if (paused) {
		pausedSince = now;
		saveReadyShots(); // Nobody is driving now.
		planRun.freeze(now);
	} else {
		planRun.thaw(now);
		attempt.paused(now - pausedSince);
		attemptStarted += now - pausedSince;
		planNoticeUntil += now - pausedSince; // Messages aren't shown while paused.
		noticeUntil += now - pausedSince;
		panel.next = 0;
	}
}

// The player, or a trip, left the match.
void CheckpointPlugin::planLeft() {
	if (importTrip.active()) {
		importTrip.left();
	}
	if (planTrip.active()) {
		planTrip.left();
	} else if (planRun.running()) {
		planRun.pause();
		planHint = true; // Said in the next place.
	}
}

bool CheckpointPlugin::resumePlan() {
	if (!planRun.paused() || !canStartPlan()) {
		return false;
	}
	if (planRun.step() >= planSteps().size()) {
		planRun.stop();
		return false;
	}
	const auto step = planSteps()[planRun.step()];
	if (!step.preset.empty() && loadedPreset.filename().string() != step.preset) {
		cvarManager->getCvar("cpt_filename").setValue(step.preset);
	}
	planRun.resume(steadySeconds());
	readyStepShots();
	planNotice.clear();
	hasQuickCheckpoint = false;
	travelTo(step);
	shotMessage = stepMessage();
	afterStep();
	return true;
}

// A new round in a training pack: the only moment its step can end, so never in the middle of a shot.
void CheckpointPlugin::packRound() {
	const double now = steadySeconds();
	if (!planRun.running() || planTrip.active() || !playingPack() || now - packRoundAt < 1.0) { // Two events per round.
		return;
	}
	packRoundAt = now;
	packTried = false;
	const auto time = planRun.next(now, planSteps()[planRun.step()].minutes);
	if (time == Trainer::Run::Time::LastTry) {
		showPlanNotice("Last try of this step");
	} else if (time == Trainer::Run::Time::Up) {
		planPacks++;
		nextStep();
		afterStep();
	}
}

// Counts for the plan only. Saved shots keep their own scores.
void CheckpointPlugin::packTry(bool goal) {
	if (packTried || !planRun.running() || planTrip.active() || !playingPack()) {
		return;
	}
	packTried = true;
	planTries++;
	planGoals += goal != packSaves ? 1 : 0;
	stepTries++;
	stepGoals += goal != packSaves ? 1 : 0;
}

void CheckpointPlugin::menuResumePlan() {
	runMenuAction([this] {
		if (resumePlan()) {
			report(planTrip.active() ? "the plan goes on. Taking you there now" : "the plan goes on. Close this menu and drive");
		}
	});
}

void CheckpointPlugin::menuListTraining() {
	runMenuAction([this] {
		auto list = std::make_shared<std::vector<SettingsMenuTraining>>();
		for (const auto& pack : TrainingFiles::List()) {
			const std::string name = ShotInfoStore::CleanName(pack.name, Trainer::MaxTitle);
			list->push_back({!name.empty() ? name : pack.code.empty() ? "Without a name" : pack.code, pack.code, pack.shots, pack.own, pack.file});
		}
		std::lock_guard<std::mutex> lock(menuMutex);
		sharedMenuState.training = list;
	});
}
