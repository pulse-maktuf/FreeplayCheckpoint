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

// Training packs as presets. The game keeps favorites, your own packs and the
// ones you opened last on this computer. For any other pack we open it once,
// read the copy the game made, and go back to Freeplay.

namespace {
	constexpr double LOOK_FOR = 8.0; // The game may still be saving its copy.
	constexpr double LOOK_EVERY = 0.5;
}

void CheckpointPlugin::menuImportTraining(const std::string& text, const std::string& file) {
	runMenuAction([this, text, file] {
		const std::string code = Trainer::PackCode(text); // Nothing else may end up in a command.
		importTrip.cancel();
		TrainingFiles::Pack pack;
		if (TrainingFiles::Find(code, file, pack)) {
			importTraining(pack);
			return;
		}
		if (code.empty()) {
			report("couldn't read that training pack");
			return;
		}
		if (planRun.running() || planTrip.active()) {
			report("stop your practice plan first, because the training pack has to be opened to copy its shots");
			return;
		}
		const bool freeplay = gameWrapper->IsInFreeplay();
		const bool nowhere = !freeplay && !gameWrapper->IsInCustomTraining();
		if (gameWrapper->IsInOnlineGame() || (nowhere && !gameWrapper->IsInReplay() && gameWrapper->GetGameEventAsServer())) {
			report("leave your match first, then import the training pack");
			return;
		}
		importCode = code;
		importUntil = importNext = 0;
		if (openTrainingCode() == code) { // Already there.
			importTrip.start(PlanTrip::Place::Pack, true, steadySeconds());
			return;
		}
		if (freeplay) {
			rememberFreeplayMap();
		}
		report("opening the training pack to copy its shots. You'll be back in Freeplay in a moment");
		importTrip.start(PlanTrip::Place::Pack, nowhere, steadySeconds());
		goImport("load_training " + code);
	});
}

// Not from inside the event that got us here.
void CheckpointPlugin::goImport(const std::string& command) {
	const int number = importTrip.number();
	std::weak_ptr<bool> alive = pluginAlive;
	gameWrapper->SetTimeout([this, alive, number, command](GameWrapper*) {
		if (alive.expired() || !importTrip.active() || importTrip.number() != number) {
			return;
		}
		if (command.empty()) {
			openFreeplay();
		} else {
			cvarManager->executeCommand(command);
		}
	}, 0.1f);
}

// Every frame, but only while importing a pack that has to be opened.
void CheckpointPlugin::updateImport() {
	const double now = steadySeconds();
	const auto result = importTrip.check(gameWrapper->IsInCustomTraining(), gameWrapper->IsInFreeplay(), now);
	if (result == PlanTrip::Result::Waiting) {
		return;
	}
	const auto say = [this](const std::string& text) {
		report(text);
		showPlanNotice(text);
	};
	if (importTrip.to() == PlanTrip::Place::Freeplay) {
		importTrip.cancel();
		if (result == PlanTrip::Result::Arrived) {
			showPlanNotice(importMessage);
		}
		return;
	}
	if (result != PlanTrip::Result::Arrived) {
		importTrip.cancel();
		say(result == PlanTrip::Result::Failed ? "Couldn't open that training pack. Check the code" : "The import was stopped");
		return;
	}
	if (now < importNext) {
		return;
	}
	if (importUntil == 0) {
		importUntil = now + LOOK_FOR;
	}
	importNext = now + LOOK_EVERY;
	const std::string open = openTrainingCode();
	if (!open.empty() && open != importCode) {
		importTrip.cancel();
		say("The import was stopped, because another training pack is open");
		return;
	}
	TrainingFiles::Pack pack;
	const bool found = TrainingFiles::Find(importCode, "", pack, true);
	if (!found && now < importUntil) {
		return;
	}
	if (!found) { // Stays here, so it can be added to the favorites.
		importTrip.cancel();
		say("Couldn't copy the shots. Add this pack to your favorites in the game, then import it from the list");
		return;
	}
	importTraining(pack);
	importTrip.start(PlanTrip::Place::Freeplay, false, now);
	goImport("");
}
