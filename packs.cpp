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
#include "StarterShots.h"
#include "TrainingFiles.h"
#include "bakkesmod/wrappers/http/HttpWrapper.h"
#include <cmath>
#include <shellapi.h>

// Shot packs from the internet, starter shots, and presets as text. Everything
// here starts with a click in the menu. Downloads run in the background.

namespace {
	// Only this address is ever contacted, and only to read.
	const std::string PACKS_URL = "https://raw.githubusercontent.com/pulse-maktuf/FreeplayCheckpoint/packs/";
	constexpr size_t MAX_LIST_BYTES = 200 * 1024;
	constexpr size_t MAX_PACK_BYTES = 20 * 1024 * 1024;

	bool readClipboard(std::string& text) {
		if (!OpenClipboard(nullptr)) {
			return false;
		}
		bool ok = false;
		if (HANDLE data = GetClipboardData(CF_TEXT)) {
			if (const char* start = static_cast<const char*>(GlobalLock(data))) {
				text.assign(start, strnlen(start, GlobalSize(data)));
				GlobalUnlock(data);
				ok = true;
			}
		}
		CloseClipboard();
		return ok;
	}
}

bool writeClipboard(const std::string& text) {
	if (!OpenClipboard(nullptr)) {
		return false;
	}
	EmptyClipboard();
	bool ok = false;
	if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1)) {
		if (void* target = GlobalLock(memory)) {
			memcpy(target, text.c_str(), text.size() + 1);
			GlobalUnlock(memory);
			ok = SetClipboardData(CF_TEXT, memory) != nullptr;
		}
		if (!ok) {
			GlobalFree(memory); // Otherwise the clipboard owns it.
		}
	}
	CloseClipboard();
	return ok;
}

bool CheckpointPlugin::copyPack(const std::vector<PresetPack::File>& files) {
	std::ostringstream bytes(std::ios::out | std::ios::binary);
	PresetPack::Encode(bytes, files);
	const std::string text = ShotPacks::ToText(bytes.str());
	if (!writeClipboard(text)) {
		report("could not copy. Please try again");
		return false;
	}
	report("copied. Paste it to a friend with Ctrl + V" + std::string(text.size() > 2000 ?
		". It is long, so for Discord a file is easier" : ""));
	return true;
}

void CheckpointPlugin::menuCopyText() {
	runMenuAction([this] {
		flushShotInfo();
		std::vector<PresetPack::File> files;
		if (!packPreset(getCurrentPresetPath(), files, false)) {
			report("could not read this preset");
			return;
		}
		copyPack(files);
	});
}

void CheckpointPlugin::menuPasteText() {
	runMenuAction([this] {
		std::string text, bytes;
		if (!readClipboard(text) || !ShotPacks::FromText(text, bytes)) {
			report("that isn't a complete copied preset or plan. Copy the whole text and try again");
			return;
		}
		installPack(bytes);
	});
}

int CheckpointPlugin::installPack(const std::string& bytes) {
	const auto path = getDataDirectory("unpacked") / "incoming.fpc";
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	}
	const int count = importPack(path);
	std::error_code ec;
	std::filesystem::remove(path, ec);
	return count;
}

void CheckpointPlugin::setPacks(std::shared_ptr<const std::vector<SettingsMenuPack>> packs, const std::string& status) {
	std::lock_guard<std::mutex> lock(menuMutex);
	if (packs) {
		sharedMenuState.packs = packs;
	}
	sharedMenuState.packStatus = status;
}

bool CheckpointPlugin::packAdded(const std::string& file) {
	return ("|" + cvarManager->getCvar("cpt_packs_added").getStringValue() + "|").find("|" + file + "|") != std::string::npos;
}

void CheckpointPlugin::menuListPacks() {
	setPacks(nullptr, "Looking for shot packs...");
	CurlRequest request;
	request.url = PACKS_URL + "index.txt";
	request.verb = "GET";
	std::weak_ptr<bool> alive = pluginAlive;
	auto game = gameWrapper;
	HttpWrapper::SendCurlRequest(request, CurlRequestDoneStringReturn([this, alive, game](int code, std::string text) {
		if (alive.expired()) { // The plugin was turned off in the meantime.
			return;
		}
		game->Execute([this, alive, code, text](GameWrapper*) {
			if (alive.expired()) {
				return;
			}
			if (code == 404) {
				setPacks(std::make_shared<std::vector<SettingsMenuPack>>(), "There are no shot packs yet.");
				return;
			}
			if (code != 200 || text.size() > MAX_LIST_BYTES) {
				setPacks(nullptr, "Could not reach the list. Check your internet and try again.");
				return;
			}
			auto packs = std::make_shared<std::vector<SettingsMenuPack>>();
			for (const auto& pack : ShotPacks::ParseIndex(text)) {
				packs->push_back({pack, packAdded(pack.file)});
			}
			setPacks(packs, packs->empty() ? "There are no shot packs yet." : "");
		});
	}));
}

void CheckpointPlugin::menuAddPack(const std::string& file) {
	if (!ShotPacks::SafeFile(file)) {
		return;
	}
	setPacks(nullptr, "Downloading...");
	CurlRequest request;
	request.url = PACKS_URL + file;
	request.verb = "GET";
	std::weak_ptr<bool> alive = pluginAlive;
	auto game = gameWrapper;
	HttpWrapper::SendCurlRequest(request, CurlRequestDoneBinaryReturn([this, alive, game, file](int code, char* data, size_t size) {
		if (alive.expired()) {
			return;
		}
		const std::string bytes = code == 200 && data != nullptr && size <= MAX_PACK_BYTES ? std::string(data, size) : "";
		game->Execute([this, alive, bytes, file](GameWrapper*) {
			if (alive.expired()) {
				return;
			}
			runMenuAction([this, bytes, file] {
				const int count = bytes.empty() ? 0 : installPack(bytes);
				if (count == 0) {
					setPacks(nullptr, "Could not add that pack. Nothing was changed.");
					return;
				}
				if (!packAdded(file)) {
					auto added = cvarManager->getCvar("cpt_packs_added");
					const std::string before = added.getStringValue();
					added.setValue(before.empty() ? file : before + "|" + file);
				}
				auto packs = std::make_shared<std::vector<SettingsMenuPack>>();
				if (sharedMenuState.packs) {
					*packs = *sharedMenuState.packs;
				}
				for (auto& pack : *packs) {
					pack.added |= pack.pack.file == file;
				}
				setPacks(packs, "Added " + std::to_string(count) + (count == 1 ? " preset" : " presets") + ". You can find it in your presets." +
					std::string(planAdded.empty() ? "" : " Its plan is on the Training tab."));
			});
		});
	}));
}

void CheckpointPlugin::menuOpenVideo(const std::string& link) {
	if (ShotPacks::SafeVideo(link)) {
		ShellExecuteA(nullptr, "open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}
}

// Writes the starter presets that aren't there yet. Returns how many.
int CheckpointPlugin::createStarterPresets() {
	int count = 0;
	for (const auto& preset : StarterShots::All()) {
		const auto path = getPresetPath(std::string(preset.name) + ".data");
		std::error_code ec;
		if (std::filesystem::exists(path, ec)) {
			continue;
		}
		ShotCollection c;
		for (const auto& shot : preset.shots) {
			GameState state;
			state.ball.location = Vector{shot.ball[0], shot.ball[1], shot.ball[2]};
			state.ball.velocity = Vector{shot.ballSpeed[0], shot.ballSpeed[1], shot.ballSpeed[2]};
			auto& car = state.car.actorState;
			const float angle = std::atan2(shot.aim[1] - shot.car[1], shot.aim[0] - shot.car[0]);
			car.location = Vector{shot.car[0], shot.car[1], 17};
			car.velocity = Vector{std::cos(angle) * shot.carSpeed, std::sin(angle) * shot.carSpeed, 0};
			car.rotation = Rotator{0, static_cast<int>(angle * 32768.0f / 3.14159265f), 0};
			state.car.boostAmount = 1.0f;
			state.car.hasDodge = true;
			state.car.lastJumped = -1;
			ShotInfo info;
			info.name = shot.name;
			info.note = shot.note;
			info.save = preset.saves;
			c.shots.push_back(state);
			c.dodge.emplace_back();
			c.info.push_back(info);
		}
		std::string warning;
		count += writePresetFile(path, c.shots, c.dodge, c.locks, c.info, warning) ? 1 : 0;
	}
	return count;
}

// Makes a preset from a training pack and selects it.
bool CheckpointPlugin::importTraining(const TrainingFiles::Pack& pack) {
	ShotCollection c;
	for (const auto& shot : pack.list) {
		GameState state;
		state.ball.location = Vector{shot.ball[0], shot.ball[1], shot.ball[2]};
		state.ball.velocity = Vector{shot.ballSpeed[0], shot.ballSpeed[1], shot.ballSpeed[2]};
		auto& car = state.car.actorState;
		car.location = Vector{shot.car[0], shot.car[1], shot.car[2]};
		car.velocity = Vector{shot.carSpeed[0], shot.carSpeed[1], shot.carSpeed[2]};
		car.rotation = Rotator{shot.carRotation[0], shot.carRotation[1], shot.carRotation[2]};
		state.car.boostAmount = 1.0f; // Packs don't say how much.
		state.car.hasDodge = true;
		state.car.lastJumped = -1;
		ShotInfo info;
		info.save = pack.goalie;
		if (c.info.empty()) { // Who made it goes along when the preset is shared.
			info.note = "Training pack" + (pack.code.empty() ? "" : " " + pack.code) +
				(pack.creator.empty() ? "" : " by " + ShotInfoStore::CleanName(pack.creator, 40));
		}
		c.shots.push_back(state);
		c.dodge.emplace_back();
		c.locks.push_back(false);
		c.info.push_back(info);
	}
	const std::string name = ShotInfoStore::CleanName(pack.name, Trainer::MaxTitle);
	std::string filename = sanitizePresetName(name);
	if (filename.empty()) {
		filename = pack.code.empty() ? "Training pack.data" : pack.code + ".data";
	}
	const std::string stem = filename.substr(0, filename.size() - 5);
	const std::string count = std::to_string(c.shots.size()) + (c.shots.size() == 1 ? " shot" : " shots");
	std::error_code ec;
	for (int copy = 2; std::filesystem::exists(getPresetPath(filename), ec); copy++) {
		ShotCollection old;
		if (readPresetFile(getPresetPath(filename), old) && old.shots.size() == c.shots.size() &&
				std::equal(old.shots.begin(), old.shots.end(), c.shots.begin(), [](const GameState& a, const GameState& b) {
					return ShotInfoStore::Fingerprint(a) == ShotInfoStore::Fingerprint(b); })) {
			cvarManager->getCvar("cpt_filename").setValue(filename);
			importMessage = "You already have \"" + filename.substr(0, filename.size() - 5) + "\", so it is selected now";
			report(importMessage);
			return true;
		}
		filename = stem + "_" + std::to_string(copy) + ".data";
	}
	std::string warning;
	if (c.shots.empty() || !writePresetFile(getPresetPath(filename), c.shots, c.dodge, c.locks, c.info, warning)) {
		importMessage = "Couldn't save the shots of that training pack";
		report(importMessage);
		return false;
	}
	cvarManager->getCvar("cpt_filename").setValue(filename);
	importMessage = "Imported " + count + " into the preset \"" + filename.substr(0, filename.size() - 5) + "\"";
	report(importMessage);
	return true;
}

// For a new player with an empty preset: something to play right away.
void CheckpointPlugin::menuTryStarterShots() {
	runMenuAction([this] {
		createStarterPresets();
		cvarManager->getCvar("cpt_filename").setValue(std::string(StarterShots::All().front().name) + ".data");
		report("the starter shots are ready. Go into Freeplay, close this menu and load your first shot");
	});
}

void CheckpointPlugin::menuAddStarterShots() {
	runMenuAction([this] {
		const int count = createStarterPresets();
		report(count > 0 ? "added " + std::to_string(count) + " starter presets" : "you already have the starter presets");
	});
}
