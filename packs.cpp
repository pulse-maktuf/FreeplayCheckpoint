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
#include "BuiltInPacks.h"
#include "TrainingFiles.h"
#include "bakkesmod/wrappers/http/HttpWrapper.h"
#include <cmath>
#include <shellapi.h>

// Shot packs, in the plugin and from the internet, and presets as text. Everything
// here starts with a click in the menu, so nothing happens while playing. Downloads run in the background.

namespace {
	// Only this address is ever contacted, and only to read.
	// See tools/publish_pack.py for how packs get there.
	const std::string PACKS_URL = "https://raw.githubusercontent.com/pulse-maktuf/shot-packs/main/";
	const char* const COACHING_URL = "https://maktufcoaching.com/coaching";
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
			report("could not read this shot pack");
			return;
		}
		copyPack(files);
	});
}

void CheckpointPlugin::menuPasteText() {
	runMenuAction([this] {
		std::string text, bytes;
		if (!readClipboard(text) || !ShotPacks::FromText(text, bytes)) {
			report("that isn't a complete copied shot pack or plan. Copy the whole text and try again");
			return;
		}
		installPack(bytes);
	});
}

int CheckpointPlugin::installPack(const std::string& bytes, bool update) {
	const auto path = getDataDirectory("unpacked") / "incoming.fpc";
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
	}
	const int count = importPack(path, update);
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
	sharedMenuState.newPackPresets.clear();
}

ShotPacks::Added CheckpointPlugin::packAdded(const ShotPacks::Pack& pack) {
	return ShotPacks::Find(cvarManager->getCvar("cpt_packs_added").getStringValue(), pack);
}

void CheckpointPlugin::menuListPacks(bool online) {
	runMenuAction([this] { listReadyPacks(); });
	if (!online) {
		setPacks(nullptr, "");
		return;
	}
	setPacks(nullptr, "Looking for new shot packs...");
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
				setPacks(std::make_shared<std::vector<SettingsMenuPack>>(), "There are no new shot packs right now.");
				return;
			}
			if (code != 200 || text.size() > MAX_LIST_BYTES) {
				setPacks(nullptr, "Could not look for new shot packs. Check your internet and try again.");
				return;
			}
			auto packs = std::make_shared<std::vector<SettingsMenuPack>>();
			for (const auto& pack : ShotPacks::ParseIndex(text)) {
				packs->push_back({pack, packAdded(pack)});
			}
			setPacks(packs, packs->empty() ? "There are no new shot packs right now." : "");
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
				const int count = bytes.empty() ? 0 : installPack(bytes, true);
				if (count == 0) {
					setPacks(nullptr, "Could not add that shot pack. Nothing was changed.");
					return;
				}
				auto packs = std::make_shared<std::vector<SettingsMenuPack>>();
				if (sharedMenuState.packs) {
					*packs = *sharedMenuState.packs;
				}
				for (auto& pack : *packs) {
					if (pack.pack.file == file) {
						pack.added = ShotPacks::Added::Yes;
						auto added = cvarManager->getCvar("cpt_packs_added");
						added.setValue(ShotPacks::Remember(added.getStringValue(), pack.pack));
					}
				}
				if (!importedPresets.empty()) { // Ready to play.
					cvarManager->getCvar("cpt_filename").setValue(importedPresets.front());
				}
				setPacks(packs, "You have it now: " + std::to_string(count) + (count == 1 ? " shot pack" : " shot packs") + ", selected and ready to play." +
					std::string(planAdded.empty() ? "" : " Its plan is on the Training tab."));
				if (planAdded.empty()) {
					std::lock_guard<std::mutex> lock(menuMutex);
					sharedMenuState.newPackPresets = importedPresets;
				}
			});
		});
	}));
}

void CheckpointPlugin::menuOpenCoaching() {
	ShellExecuteA(nullptr, "open", COACHING_URL, nullptr, nullptr, SW_SHOWNORMAL);
}

void CheckpointPlugin::menuOpenVideo(const std::string& link) {
	if (ShotPacks::SafeVideo(link)) {
		ShellExecuteA(nullptr, "open", link.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	}
}

// The packs inside the plugin. Read when the list opens and after adding one.
void CheckpointPlugin::listReadyPacks() {
	auto list = std::make_shared<std::vector<SettingsMenuReadyPack>>();
	for (size_t i = 0; i < BuiltInPacks::Titles().size(); i++) {
		std::istringstream in(builtInPack(i), std::ios::in | std::ios::binary);
		std::vector<PresetPack::File> files;
		if (!PresetPack::Decode(in, in.str().size(), files)) {
			continue;
		}
		SettingsMenuReadyPack pack{BuiltInPacks::Titles()[i], i};
		for (const auto& file : files) {
			const std::filesystem::path name(file.name);
			if (name.extension() == ".data") {
				std::error_code ec;
				pack.presets.push_back(name.stem().string());
				pack.shots += shotsInBytes(file.bytes);
				pack.missing += std::filesystem::exists(getPresetPath(file.name), ec) ? 0 : 1;
			}
		}
		list->push_back(pack);
	}
	std::lock_guard<std::mutex> lock(menuMutex);
	sharedMenuState.readyPacks = list;
}

// A version made for one person brings its own shots and plan. Added once: what the
// player changes or deletes later stays that way. A newer one updates the old one.
void CheckpointPlugin::addPersonalPack() {
	const std::string bytes = personalPack();
	if (bytes.empty()) {
		return;
	}
	const auto marker = getPresetDirectory().parent_path() / "personal.txt";
	const std::string id = ShotPacks::Checksum(bytes);
	std::string before;
	if (PresetPack::ReadFile(marker, before) && before == id) {
		return;
	}
	if (installPack(bytes) == 0) {
		return; // Tried again next time.
	}
	std::ofstream(marker, std::ios::binary | std::ios::trunc) << id;
	showFirstShots();
}

// Selects the first shot pack of the plan that was just added.
void CheckpointPlugin::showFirstShots() {
	for (const auto& step : planSteps()) {
		if (!step.preset.empty()) {
			cvarManager->getCvar("cpt_filename").setValue(step.preset);
			break;
		}
	}
	report("your shot packs and your plan are ready. Open the Training tab to start");
}

// Left by an installer that somebody made with "Make an installer".
std::vector<std::filesystem::path> CheckpointPlugin::waitingPlans() {
	std::vector<std::filesystem::path> plans;
	std::error_code ec;
	const auto directory = getPresetDirectory().parent_path() / "incoming";
	for (std::filesystem::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec)) {
		if (it->path().extension() == ".fpc") {
			plans.push_back(it->path());
		}
	}
	return plans;
}

// Each one is added once. A plan with the same name is updated and keeps how far it is.
void CheckpointPlugin::addWaitingPlans() {
	int added = 0;
	for (const auto& path : waitingPlans()) {
		added += importPack(path, true) > 0 ? 1 : 0;
		std::error_code ec;
		std::filesystem::remove(path, ec);
	}
	if (added > 0 && !planAdded.empty()) {
		showFirstShots();
	}
}

// Adds the presets of a pack that aren't there yet, and selects its first one.
void CheckpointPlugin::menuAddReadyPack(size_t index) {
	runMenuAction([this, index] {
		std::istringstream in(builtInPack(index), std::ios::in | std::ios::binary);
		std::vector<PresetPack::File> files;
		if (!PresetPack::Decode(in, in.str().size(), files)) {
			setPacks(nullptr, "Could not add those shot packs. Nothing was changed.");
			return;
		}
		int count = 0;
		std::string first;
		for (const auto& preset : files) {
			const std::filesystem::path name(preset.name);
			std::error_code ec;
			if (name.extension() != ".data") {
				continue;
			}
			first = first.empty() ? preset.name : first;
			if (std::filesystem::exists(getPresetPath(preset.name), ec)) {
				continue;
			}
			bool written = true;
			const auto write = [&](const PresetPack::File& file) {
				std::ofstream out(getPresetPath(file.name), std::ios::binary | std::ios::trunc);
				out.write(file.bytes.data(), static_cast<std::streamsize>(file.bytes.size()));
				out.close();
				written = written && out;
			};
			for (const auto& file : files) { // The shots last, so there is never half a preset.
				if (std::filesystem::path(file.name).stem() == name.stem() && file.name != preset.name) {
					write(file);
				}
			}
			if (written) {
				write(preset);
			}
			if (!written) {
				std::filesystem::remove(getPresetPath(preset.name), ec);
				for (const auto& extra : presetSidecars(getPresetPath(preset.name))) {
					std::filesystem::remove(extra, ec);
				}
				listReadyPacks();
				setPacks(nullptr, "Could not save all of them. Is your disk full?");
				return;
			}
			count++;
		}
		listReadyPacks();
		if (count > 0) {
			cvarManager->getCvar("cpt_filename").setValue(first);
		}
		setPacks(nullptr, count == 0 ? "You already have those." : "Added " + std::to_string(count) +
			(count == 1 ? " shot pack. \"" : " shot packs. \"") + std::filesystem::path(first).stem().string() + "\" is selected, so you can play it right away.");
	});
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
	importMessage = "Imported " + count + " into the shot pack \"" + filename.substr(0, filename.size() - 5) + "\"";
	report(importMessage);
	return true;
}
