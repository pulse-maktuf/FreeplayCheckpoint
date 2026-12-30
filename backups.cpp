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
#include <algorithm>
#include <ctime>
#include <shellapi.h>

// Backups and sharing. A .fpc file holds one or more presets with everything
// that belongs to them. All of this runs on a click or a save, never while driving.

namespace {
	constexpr size_t BACKUPS_PER_PRESET = 5;
	const std::string PLAN_FILE = "plan.txt"; // Older versions skip it.
	constexpr size_t STAMP_LENGTH = 20; // " 2026-12-31 23-59-59"

	std::string timestamp() {
		const std::time_t now = std::time(nullptr);
		std::tm local{};
		localtime_s(&local, &now);
		char text[32];
		std::strftime(text, sizeof(text), "%Y-%m-%d %H-%M-%S", &local);
		return text;
	}
}

int shotsInBytes(const std::string& preset) {
	int32_t count = 0;
	if (preset.size() >= 8) {
		std::memcpy(&count, preset.data() + 4, sizeof(count));
	}
	return count;
}

// scores: whether to include the player's own scores, or only what belongs to the shots.
bool CheckpointPlugin::packPreset(const std::filesystem::path& path, std::vector<PresetPack::File>& files, bool scores) {
	PresetPack::File file{path.filename().string(), ""};
	if (!isValidPresetFile(path) || !PresetPack::ReadFile(path, file.bytes)) {
		return false;
	}
	files.push_back(std::move(file));
	std::error_code ec;
	for (const auto& extra : presetSidecars(path)) {
		PresetPack::File more{extra.filename().string(), ""};
		if (std::filesystem::exists(extra, ec) && PresetPack::ReadFile(extra, more.bytes)) {
			if (!scores && extra == ShotInfoStore::SidecarPath(path)) {
				more.bytes = ShotInfoStore::WithoutScores(more.bytes);
			}
			files.push_back(std::move(more));
		}
	}
	return true;
}

std::vector<std::filesystem::path> presetSidecars(const std::filesystem::path& preset) {
	return {DodgeCheckpointStore::SidecarPath(preset), TrainingCheckpointStore::SidecarPath(preset),
		ShotInfoStore::SidecarPath(preset), PresetBlocks::SidecarPath(preset)};
}

int countShotsInFile(const std::filesystem::path& preset) {
	char header[8]{};
	std::ifstream in(preset, std::ios::binary);
	return in.read(header, sizeof(header)) ? shotsInBytes(std::string(header, sizeof(header))) : 0;
}

std::filesystem::path CheckpointPlugin::getDataDirectory(const char* name) {
	const auto path = getPresetDirectory().parent_path() / name;
	std::error_code ec;
	std::filesystem::create_directories(path, ec);
	return path;
}

// Copies a preset as it is on disk. Without force, only once per game session.
void CheckpointPlugin::backupPreset(const std::filesystem::path& preset, bool force) {
	const std::string stem = preset.stem().string();
	if (!force && backedUp.count(stem) > 0) {
		return;
	}
	if (countShotsInFile(preset) <= 0) {
		return;
	}
	std::vector<PresetPack::File> files;
	const auto directory = getDataDirectory("backups");
	if (!packPreset(preset, files, true) || !PresetPack::Write(directory / (stem + " " + timestamp() + ".fpc"), files)) {
		cvarManager->log("Freeplay Checkpoint Trainer: could not back up " + stem);
		return;
	}
	backedUp.insert(stem);
	// Keep the newest ones. The names sort by date.
	std::vector<std::filesystem::path> old;
	std::error_code ec;
	for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
		const std::string name = entry.path().stem().string();
		if (entry.path().extension() == ".fpc" && name.size() == stem.size() + STAMP_LENGTH &&
			name.compare(0, stem.size(), stem) == 0) {
			old.push_back(entry.path());
		}
	}
	std::sort(old.begin(), old.end());
	for (size_t i = 0; i + BACKUPS_PER_PRESET < old.size(); i++) {
		std::filesystem::remove(old[i], ec);
	}
}

void CheckpointPlugin::menuListBackups() {
	runMenuAction([this] {
		auto list = std::make_shared<std::vector<SettingsMenuBackup>>();
		std::error_code ec;
		for (const auto& entry : std::filesystem::directory_iterator(getDataDirectory("backups"), ec)) {
			const std::string name = entry.path().stem().string();
			std::vector<PresetPack::File> files;
			if (entry.path().extension() != ".fpc" || name.size() <= STAMP_LENGTH ||
				!PresetPack::Read(entry.path(), files) || files.empty()) {
				continue;
			}
			SettingsMenuBackup backup;
			backup.file = entry.path().filename().string();
			backup.preset = name.substr(0, name.size() - STAMP_LENGTH);
			backup.when = name.substr(name.size() - STAMP_LENGTH + 1, 16);
			backup.when[13] = ':';
			backup.shots = shotsInBytes(files.front().bytes);
			list->push_back(backup);
		}
		std::sort(list->begin(), list->end(), [](const SettingsMenuBackup& a, const SettingsMenuBackup& b) {
			return a.file.substr(a.file.size() - STAMP_LENGTH - 4) > b.file.substr(b.file.size() - STAMP_LENGTH - 4);
		});
		std::lock_guard<std::mutex> lock(menuMutex);
		sharedMenuState.backups = list;
	});
}

// Never overwrites anything: the backup comes back as its own preset.
void CheckpointPlugin::menuRestoreBackup(const std::string& file) {
	runMenuAction([this, file] {
		const auto name = std::filesystem::path(file).filename();
		if (importPack(getDataDirectory("backups") / name) > 0) {
			report("restored as \"" + std::filesystem::path(cvarManager->getCvar("cpt_filename").getStringValue()).stem().string() + "\"");
		}
	});
}

void CheckpointPlugin::menuExport(bool all) {
	runMenuAction([this, all] {
		const std::string current = cvarManager->getCvar("cpt_filename").getStringValue();
		exportPresets(all ? getPresetFiles() : std::vector<std::string>{current},
			all ? "All shot packs " + timestamp() : std::filesystem::path(current).stem().string(), all);
	});
}

void CheckpointPlugin::menuExportPreset(const std::string& preset) {
	runMenuAction([this, preset] {
		exportPresets({preset}, std::filesystem::path(preset).stem().string(), false);
	});
}

void CheckpointPlugin::menuExportPresets(const std::vector<std::string>& presets) {
	runMenuAction([this, presets] {
		exportPresets(presets, presets.size() == 1 ? std::filesystem::path(presets.front()).stem().string() :
			std::to_string(presets.size()) + " shot packs " + timestamp(), false);
	});
}

void CheckpointPlugin::menuExportBlock(const std::string& block) {
	runMenuAction([this, block] {
		std::vector<std::string> presets;
		for (const auto& entry : blockEntries()) {
			if (!block.empty() && PresetBlocks::Same(entry.block.name, block)) {
				presets.push_back(entry.preset);
			}
		}
		const std::string name = sanitizePresetName(block);
		exportPresets(presets, (name.empty() ? "Block" : name.substr(0, name.size() - 5)) + " (block)", false);
	});
}

void CheckpointPlugin::exportPresets(const std::vector<std::string>& presets, const std::string& title, bool scores) {
	flushShotInfo();
	std::vector<PresetPack::File> files;
	size_t count = 0;
	for (const auto& preset : presets) {
		count += packPreset(getPresetPath(preset), files, scores) ? 1 : 0;
	}
	const auto directory = getDataDirectory("exports");
	const std::string name = title + ".fpc";
	if (count == 0 || !PresetPack::Write(directory / name, files)) {
		report("could not create the file");
		return;
	}
	report("saved \"" + name + "\". The folder is open in Windows");
	ShellExecuteW(nullptr, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// Plans with every preset they use, for example from a coach to a student.
void CheckpointPlugin::menuSharePlans(const std::vector<size_t>& plans, const std::string& program, bool text) {
	runMenuAction([this, plans, program, text] {
		flushShotInfo();
		Trainer::Data shared;
		std::vector<PresetPack::File> files;
		std::set<std::string> packed;
		int missing = 0;
		for (size_t i : plans) {
			if (i >= trainer.plans.size()) {
				return;
			}
			auto plan = trainer.plans[i];
			plan.done = 0;
			plan.score = -1;
			plan.program = plans.size() > 1 ? ShotInfoStore::CleanName(program, Trainer::MaxPlanName) : "";
			for (const auto& step : plan.steps) {
				if (!step.preset.empty() && packed.insert(step.preset).second) {
					missing += packPreset(getPresetPath(step.preset), files, false) ? 0 : 1;
				}
				for (const auto& preset : step.packs) {
					if (packed.insert(preset).second) {
						missing += packPreset(getPresetPath(preset), files, false) ? 0 : 1;
					}
				}
				if (step.tagged() && step.packs.empty()) { // Every preset with a shot for it.
					for (const auto& shot : findShots(step).shots) {
						if (packed.insert(shot.preset).second) {
							missing += packPreset(getPresetPath(shot.preset), files, false) ? 0 : 1;
						}
					}
				}
			}
			shared.plans.push_back(plan);
		}
		if (shared.plans.empty()) {
			return;
		}
		if (missing > 0) {
			report("a shot pack in this plan is empty or gone. Pick another one for that step first");
			return;
		}
		files.push_back({PLAN_FILE, Trainer::Encode(shared)});
		if (text) {
			copyPack(files);
			return;
		}
		std::string name = sanitizePresetName(plans.size() > 1 && !program.empty() ? program : shared.plans.front().name);
		name = (name.empty() ? "Plan" : std::filesystem::path(name).stem().string()) + " (plan).fpc";
		const auto directory = getDataDirectory("exports");
		if (!PresetPack::Write(directory / name, files)) {
			report("could not create the file");
			return;
		}
		report("saved \"" + name + "\". The folder is open in Windows");
		ShellExecuteW(nullptr, L"open", directory.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	});
}

// Whether the player already has exactly these shots. If so, only the names and
// notes are updated, so a plan that is sent again adds no copies and keeps the scores.
bool CheckpointPlugin::updateSharedPreset(const std::filesystem::path& source, std::string& preset) {
	std::string bytes, other;
	if (!PresetPack::ReadFile(source, bytes)) {
		return false;
	}
	auto presets = getPresetFiles(); // Look at the one with the same name first.
	std::stable_partition(presets.begin(), presets.end(), [&source](const std::string& p) { return p == source.filename().string(); });
	for (const auto& candidate : presets) {
		const auto path = getPresetPath(candidate);
		std::error_code ec;
		if (std::filesystem::file_size(path, ec) != bytes.size() || ec || !PresetPack::ReadFile(path, other) || other != bytes) {
			continue;
		}
		ShotCollection from, mine;
		if (!readPresetFile(source, from) || !readPresetFile(path, mine)) {
			return false;
		}
		const bool current = path == loadedPreset;
		auto& info = current ? shotInfo : mine.info;
		if (from.info.size() != info.size()) {
			return false;
		}
		for (size_t i = 0; i < info.size(); i++) {
			info[i].name = from.info[i].name;
			info[i].note = from.info[i].note;
			info[i].tags = from.info[i].tags;
			info[i].setSave(from.info[i].save);
			info[i].vary = from.info[i].vary;
		}
		if (current) {
			infoRevision++;
			infoChanged = true;
		} else {
			ShotInfoStore::Save(path, mine.shots, info);
		}
		// Flips the player's copy doesn't have yet, from before they were always shared.
		auto& dodge = current ? checkpointDodge : mine.dodge;
		bool newFlips = false;
		for (size_t i = 0; i < dodge.size() && i < from.dodge.size(); i++) {
			if (!dodge[i].valid && from.dodge[i].valid) {
				dodge[i] = from.dodge[i];
				newFlips = true;
			}
		}
		if (newFlips) {
			DodgeCheckpointStore::Save(path, current ? checkpoints : mine.shots, dodge);
			readyShots.erase(candidate);
		}
		if (PresetBlocks::Read(path).name.empty()) { // The player's own sorting stays.
			PresetBlocks::Write(path, PresetBlocks::Read(source));
		}
		preset = candidate;
		return true;
	}
	return false;
}

// Returns how many presets were added. With update, shots the player already has are
// not added again.
int CheckpointPlugin::importPack(const std::filesystem::path& source, bool update) {
	importedPresets.clear();
	std::vector<PresetPack::File> files;
	if (!PresetPack::Read(source, files)) {
		report("that file is damaged or isn't a shot pack file");
		return 0;
	}
	const auto directory = getDataDirectory("unpacked");
	const auto plan = std::find_if(files.begin(), files.end(), [](const PresetPack::File& f) { return f.name == PLAN_FILE; });
	std::map<std::string, std::string> names; // From the name in the file to the one it got here.
	planAdded.clear();
	flushShotInfo();
	int count = 0;
	for (const auto& preset : files) {
		// The names come from outside, so only the cleaned-up file name is used.
		if (std::filesystem::path(preset.name).extension() != ".data") {
			continue;
		}
		const std::string clean = sanitizePresetName(preset.name);
		if (clean.empty()) {
			continue;
		}
		const auto target = directory / clean;
		std::vector<std::filesystem::path> written;
		for (const auto& file : files) {
			const std::filesystem::path name(file.name);
			for (const char* extension : {".data", ".dodge", ".training", ".info", ".block"}) {
				if (name.extension() == extension && name.stem() == std::filesystem::path(preset.name).stem()) {
					auto path = target;
					path.replace_extension(extension);
					std::ofstream out(path, std::ios::binary | std::ios::trunc);
					out.write(file.bytes.data(), static_cast<std::streamsize>(file.bytes.size()));
					written.push_back(path);
				}
			}
		}
		std::string name;
		if ((update || plan != files.end()) && updateSharedPreset(target, name)) {
			names[preset.name] = name;
			count++;
		} else if (importPresetFile(target)) {
			names[preset.name] = cvarManager->getCvar("cpt_filename").getStringValue();
			count++;
		}
		std::error_code ec;
		for (const auto& path : written) {
			std::filesystem::remove(path, ec);
		}
	}
	for (const auto& name : names) {
		importedPresets.push_back(name.second);
	}
	if (plan != files.end()) {
		addSharedPlans(plan->bytes, names);
	}
	return planAdded.empty() ? count : std::max(count, 1);
}

int CheckpointPlugin::importFile(const std::filesystem::path& source) {
	return _wcsicmp(source.extension().c_str(), L".fpc") == 0 ? importPack(source) : importPresetFile(source) ? 1 : 0;
}

// Accepts one or more files, or a folder with presets in it.
void CheckpointPlugin::menuImportPath(const std::string& text) {
	runMenuAction([this, text] {
		int count = 0;
		int failed = 0;
		std::string plan;
		for (const auto& part : PresetPack::SplitPaths(text)) {
			const auto path = std::filesystem::u8path(part);
			std::error_code ec;
			std::vector<std::filesystem::path> sources{path};
			if (std::filesystem::is_directory(path, ec)) {
				sources.clear();
				for (const auto& entry : std::filesystem::directory_iterator(path, ec)) {
					const auto extension = entry.path().extension();
					if (_wcsicmp(extension.c_str(), L".data") == 0 || _wcsicmp(extension.c_str(), L".fpc") == 0) {
						sources.push_back(entry.path());
					}
				}
			}
			for (const auto& source : sources) {
				planAdded.clear();
				const int added = importFile(source);
				plan = planAdded.empty() ? plan : planAdded;
				count += added;
				failed += added == 0 ? 1 : 0;
			}
		}
		if (failed == 0 && !plan.empty()) {
			report(plan);
		} else if (count > 1 || (count == 1 && failed > 0)) {
			report("added " + std::to_string(count) + (count == 1 ? " shot pack" : " shot packs") +
				(failed > 0 ? ". " + std::to_string(failed) + " files could not be read" : ""));
		} else if (count == 0 && failed == 0) {
			report("there are no shot packs there");
		}
	});
}

// cpt_favorites is a list of file names separated by '|', which names can't contain.
void CheckpointPlugin::renameFavorite(const std::string& from, const std::string& to) {
	renamePlanPreset(from, to);
	auto cvar = cvarManager->getCvar("cpt_favorites");
	std::string list = "|" + cvar.getStringValue() + "|";
	const auto at = list.find("|" + from + "|");
	if (at == std::string::npos) {
		return;
	}
	list.replace(at, from.size() + 2, to.empty() ? "|" : "|" + to + "|");
	const auto first = list.find_first_not_of('|');
	cvar.setValue(first == std::string::npos ? "" : list.substr(first, list.find_last_not_of('|') - first + 1));
}
