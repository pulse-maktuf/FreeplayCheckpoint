/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in
 * the LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include "ShotTwins.h"
#include <algorithm>
#include <unordered_set>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
	constexpr const char* PRESET_FOLDER_NAME = "FreeplayCheckpoint";
	constexpr const char* PRESET_SUBFOLDER_NAME = "presets";
	constexpr const char* DEFAULT_PRESET_FILE_NAME = "freeplaycheckpoint.data";

	// Version 1 GameState::write() serializes:
	// 20 floats + 6 int32 values + 1 bool = 105 bytes with the MSVC ABI.
	constexpr std::uintmax_t SERIALIZED_GAME_STATE_SIZE = 20 * sizeof(float) + 6 * sizeof(std::int32_t) + sizeof(bool);

	// Defensive limits for imported files.
	// Windows limits filenames to 255 characters including extensions so with .data, but a bit of extrapadding is good
	// to allow for duplicate import files "..._1, ..._2, etc."
	constexpr std::size_t MAX_PRESET_NAME_LENGTH = 240;
	constexpr std::int32_t MAX_IMPORTED_LOCKS = 50000;
	constexpr std::uintmax_t MAX_PRESET_FILE_SIZE = 64ull * 1024ull * 1024ull;

	std::string trimWhitespace(std::string value) {
		auto notSpace = [](unsigned char c) {
			return !std::isspace(c);
		};

		value.erase(
			value.begin(),
			std::find_if(value.begin(), value.end(), notSpace)
		);

		value.erase(
			std::find_if(value.rbegin(), value.rend(), notSpace).base(),
			value.end()
		);

		return value;
	}

	void migrateFileIfNeeded(
		const std::filesystem::path& oldPath,
		const std::filesystem::path& newPath
	) {
		std::error_code ec;

		if (!std::filesystem::exists(oldPath, ec) || ec) {
			return;
		}

		ec.clear();
		if (std::filesystem::exists(newPath, ec) || ec) {
			return;
		}

		ec.clear();
		std::filesystem::rename(oldPath, newPath, ec);

		if (!ec) {
			return;
		}

		// rename() can fail if the source and destination are on different
		// filesystems. Fall back to copy + remove.
		ec.clear();
		std::filesystem::copy_file(
			oldPath,
			newPath,
			std::filesystem::copy_options::none,
			ec
		);

		if (ec) {
			return;
		}

		ec.clear();
		std::filesystem::remove(oldPath, ec);
	}

}

bool isValidPresetFile(
    const std::filesystem::path& path
) {
	std::error_code ec;
	const auto status = std::filesystem::symlink_status(path, ec);
	if (
		ec ||
		std::filesystem::is_symlink(status) ||
		!std::filesystem::is_regular_file(status)
	) {
		return false;
	}

    const auto size = std::filesystem::file_size(path, ec);

    if (ec) {
        return false;
    }

    // Minimum:
    // version + checkpointCount + lockCount
    if (size < 12) {
        return false;
    }

    if (size > MAX_PRESET_FILE_SIZE) {
        return false;
    }

    std::ifstream in(path, std::ios::binary);

    if (!in) {
        return false;
    }

    uint32_t version = 0;

    in.read(reinterpret_cast<char*>(&version), sizeof(version));

    if (!in || version != SAVE_FILE_VERSION) {
        return false;
    }

    int32_t checkpointCount = 0;

    in.read(reinterpret_cast<char*>(&checkpointCount), sizeof(checkpointCount));

    if (
        !in ||
        checkpointCount < 0 ||
        checkpointCount > MAX_IMPORTED_CHECKPOINTS
    ) {
        return false;
    }

    const std::uintmax_t checkpointBytes = static_cast<std::uintmax_t>(checkpointCount) * SERIALIZED_GAME_STATE_SIZE;

    const std::uintmax_t lockCountOffset = sizeof(uint32_t) + sizeof(int32_t) + checkpointBytes;

    // Need enough bytes left to even contain lockCount.
    if (lockCountOffset + sizeof(int32_t) > size
    ) {
        return false;
    }

    in.seekg(static_cast<std::streamoff>(lockCountOffset), std::ios::beg);

    if (!in) {
        return false;
    }

    int32_t lockCount = 0;

    in.read(reinterpret_cast<char*>(&lockCount),sizeof(lockCount));

    if (
        !in ||
        lockCount < 0 ||
        lockCount > MAX_IMPORTED_LOCKS
    ) {
        return false;
    }

    const std::uintmax_t expectedSize =
        lockCountOffset
        + sizeof(int32_t)
        + static_cast<std::uintmax_t>(lockCount)
	* sizeof(bool);

    // Reject truncated files AND files with appended garbage.
    if (expectedSize != size) {
        return false;
    }

    return true;
}

static void copySidecars(const std::filesystem::path& from, const std::filesystem::path& to) {
	const auto sources = presetSidecars(from);
	const auto targets = presetSidecars(to);
	for (size_t i = 0; i < sources.size(); i++) {
		std::error_code ec;
		if (std::filesystem::exists(sources[i], ec) && !ec) {
			std::filesystem::copy_file(sources[i], targets[i], std::filesystem::copy_options::overwrite_existing, ec);
		}
	}
}

bool CheckpointPlugin::createEmptyPresetFile(
	const std::filesystem::path& path
) {
	std::ofstream out(path, std::ios::binary | std::ios::out | std::ios::trunc);
	if (!out.is_open()) {
		report("could not create shot pack file: " + path.string());
		return false;
	}
	const auto version = SAVE_FILE_VERSION;
	const int32_t zero = 0;
	writePOD(out, version);
	writePOD(out, zero); // checkpoint count
	writePOD(out, zero); // lock count
	if (!out) {
		out.close();
		std::error_code ec;
		std::filesystem::remove(path, ec);
		report("failed to write shot pack file: " + path.string());
		return false;
	}
	return true;
}

std::filesystem::path CheckpointPlugin::getPresetDirectory() {
	if (!presetFolder.empty()) { // Asked for often. Checked again when the shot packs are listed.
		return presetFolder;
	}
	auto presetDirectory =
		gameWrapper->GetDataFolder()
		/ PRESET_FOLDER_NAME
		/ PRESET_SUBFOLDER_NAME;

	std::error_code ec;
	std::filesystem::create_directories(presetDirectory, ec);

	if (ec) {
		report(
			"could not create shot pack directory: "
			+ presetDirectory.string()
		);
	} else {
		presetFolder = presetDirectory;
	}

	return presetDirectory;
}

std::filesystem::path CheckpointPlugin::getPresetPath(
	const std::string& filename
) {
	// filename() strips any supplied parent path. cpt_filename should identify
	// a preset inside our preset directory, never an arbitrary filesystem path.
	auto safeFilename = std::filesystem::path(filename).filename();
	if (
		safeFilename.empty() ||
		safeFilename == "." ||
		safeFilename == ".."
	) {
		report("rejected unsafe shot pack filename: " + filename);
		return getPresetPath(DEFAULT_PRESET_FILE_NAME);
	}
	return getPresetDirectory() / safeFilename;
}

bool isSafePresetFilename(
	const std::string& filename
) {
	if (filename.empty()) {
		return false;
	}

	std::filesystem::path path(filename);

	// It must be exactly one filename, not a path.
	if (
		path.has_root_path() ||
		path.has_parent_path() ||
		path != path.filename() ||
		path.filename().empty() ||
		path == "." ||
		path == ".."
	) {
		return false;
	}

	if (path.extension() != ".data") {
		return false;
	}

	if (!std::all_of(filename.begin(), filename.end(), [](unsigned char c) {
		return
			c >= 32 &&
			c != '@' &&
			c != '&' &&
			c != '|';
		})) {
		return false;
}

	return true;
}

std::filesystem::path CheckpointPlugin::getCurrentPresetPath() {
	auto filename = cvarManager->getCvar("cpt_filename").getStringValue();
	if (!isSafePresetFilename(filename)) {
		report("rejected unsafe shot pack filename: " + filename);
		return getPresetPath(DEFAULT_PRESET_FILE_NAME);
	}
	return getPresetPath(filename);
}

std::vector<std::string> CheckpointPlugin::getPresetFiles() {
	std::vector<std::string> presets;
	presetFolder.clear();
	auto presetDirectory = getPresetDirectory();

	std::error_code ec;
	std::filesystem::directory_iterator iterator(presetDirectory, ec);
	decltype(presetBlocks) blocks;
	// Two changes right after each other can have the same time, so new files are read again.
	const auto settled = std::filesystem::file_time_type::clock::now() - std::chrono::seconds(2);

	if (ec) {
		report("could not enumerate shot pack directory: " + presetDirectory.string());
		return presets;
	}

	for (const auto& entry : iterator) {
		std::error_code entryError;
		const auto status = entry.symlink_status(entryError);
		if (
			entryError ||
			std::filesystem::is_symlink(status) ||
			!std::filesystem::is_regular_file(status)
		) {
			continue;
		}
		const auto filename = entry.path().filename().string();
		if (entry.path().extension() == ".block") { // Only reads files that changed.
			const auto changed = entry.last_write_time(entryError);
			auto preset = entry.path().filename();
			const auto known = presetBlocks.find(preset.replace_extension(".data").string());
			blocks[preset.string()] = known != presetBlocks.end() && known->second.first == changed && changed < settled ? known->second :
				std::make_pair(changed, PresetBlocks::Read(entry.path()));
			continue;
		}
		if (!isSafePresetFilename(filename)) {
			continue;
		}
		presets.push_back(filename);
	}
	presetBlocks = std::move(blocks);

	std::sort(
		presets.begin(),
		presets.end(),
		[](const std::string& left, const std::string& right) {
				std::string lowerLeft = left;
				std::string lowerRight = right;

				std::transform(
					lowerLeft.begin(), lowerLeft.end(), lowerLeft.begin(),
					[](unsigned char c) { return static_cast<char>(std::tolower(c)); }
				);

				std::transform(
					lowerRight.begin(), lowerRight.end(), lowerRight.begin(),
					[](unsigned char c) { return static_cast<char>(std::tolower(c)); }
				);

				return lowerLeft < lowerRight;
		}
	);
	if (!presetBlocks.empty()) {
		std::vector<PresetBlocks::Entry> entries;
		for (const auto& preset : presets) {
			const auto block = presetBlocks.find(preset);
			entries.push_back({preset, block == presetBlocks.end() ? PresetBlocks::Block{} : block->second.second});
		}
		readBlockOrder();
		PresetBlocks::Sort(entries, blockOrder);
		for (size_t i = 0; i < presets.size(); i++) {
			presets[i] = entries[i].preset;
		}
	}
	return presets;
}

std::string CheckpointPlugin::presetBlock(const std::string& preset) {
	const auto block = presetBlocks.find(preset);
	return block == presetBlocks.end() ? "" : block->second.second.name;
}

std::vector<PresetBlocks::Entry> CheckpointPlugin::blockEntries() {
	std::vector<PresetBlocks::Entry> entries;
	for (const auto& preset : getPresetFiles()) {
		const auto block = presetBlocks.find(preset);
		entries.push_back({preset, block == presetBlocks.end() ? PresetBlocks::Block{} : block->second.second});
	}
	return entries;
}

void CheckpointPlugin::readBlockOrder() {
	if (!blockOrderRead) {
		blockOrderRead = true;
		blockOrder = PresetBlocks::ReadOrder(blockOrderPath());
		keptBlocks = PresetBlocks::ReadOrder(blockOrderPath().replace_filename("emptyblocks.txt"));
	}
}

// After shot packs left their blocks: a block that is empty now stays, so you can fill it again.
void CheckpointPlugin::keepEmptyBlocks(const PresetBlocks::Names& before) {
	readBlockOrder();
	const auto now = PresetBlocks::Blocks(blockEntries());
	bool changed = false;
	for (const auto& name : before) {
		if (PresetBlocks::Rank(now, name) == now.size() && PresetBlocks::Rank(keptBlocks, name) == keptBlocks.size()) {
			keptBlocks.push_back(name);
			changed = true;
		}
	}
	if (changed && !PresetBlocks::WriteOrder(blockOrderPath().replace_filename("emptyblocks.txt"), keptBlocks)) {
		report("could not save the empty block");
	}
}

void CheckpointPlugin::menuAddBlock(const std::string& block) {
	runMenuAction([this, block] {
		const std::string name = ShotInfoStore::CleanName(block, PresetBlocks::MaxName);
		if (name.empty()) {
			return;
		}
		readBlockOrder();
		const auto names = PresetBlocks::All(PresetBlocks::Blocks(blockEntries()), keptBlocks, {});
		if (PresetBlocks::Rank(names, name) < names.size()) {
			report("you already have a block with that name");
			return;
		}
		keepEmptyBlocks({name});
	});
}

// Puts a preset at the end of a block, or in none for an empty name.
void CheckpointPlugin::menuSetBlock(const std::string& preset, const std::string& block) {
	runMenuAction([this, preset, block] {
		PresetBlocks::Block next{ShotInfoStore::CleanName(block, PresetBlocks::MaxName), 1};
		bool found = false;
		const auto entries = blockEntries();
		for (const auto& entry : entries) {
			found = found || entry.preset == preset;
			if (!next.name.empty() && PresetBlocks::Same(entry.block.name, next.name)) {
				if (entry.preset == preset) {
					return;
				}
				next.name = entry.block.name; // Written the same way everywhere.
				next.place = std::max(next.place, entry.block.place + 1);
			}
		}
		if (found && !PresetBlocks::Write(getPresetPath(preset), next)) {
			report("could not change the block");
		}
		keepEmptyBlocks(PresetBlocks::Blocks(entries));
	});
}

// An empty name takes the presets out of the block. The presets themselves stay.
void CheckpointPlugin::menuRenameBlock(const std::string& from, const std::string& to) {
	runMenuAction([this, from, to] {
		const auto entries = blockEntries();
		std::string name = ShotInfoStore::CleanName(to, PresetBlocks::MaxName);
		int last = 0; // Another block may have that name already: go after its presets.
		for (const auto& entry : entries) {
			if (!name.empty() && !PresetBlocks::Same(from, name) && PresetBlocks::Same(entry.block.name, name)) {
				name = entry.block.name;
				last = std::max(last, entry.block.place);
			}
		}
		bool ok = true;
		for (const auto& entry : entries) {
			if (!from.empty() && PresetBlocks::Same(entry.block.name, from)) {
				ok = PresetBlocks::Write(getPresetPath(entry.preset), {name, entry.block.place + last}) && ok;
			}
		}
		if (!ok) {
			report("could not change every shot pack of the block");
		}
		const size_t at = PresetBlocks::Rank(blockOrder, from);
		if (at < blockOrder.size() && !name.empty() && !PresetBlocks::Same(from, name)) { // It keeps its place.
			if (PresetBlocks::Rank(blockOrder, name) < blockOrder.size()) {
				blockOrder.erase(blockOrder.begin() + at);
			} else {
				blockOrder[at] = name;
			}
			PresetBlocks::WriteOrder(blockOrderPath(), blockOrder);
		}
		readBlockOrder();
		const size_t kept = PresetBlocks::Rank(keptBlocks, from);
		if (kept < keptBlocks.size()) { // An empty one, or one that was made empty.
			keptBlocks.erase(keptBlocks.begin() + kept);
			if (!name.empty() && PresetBlocks::Rank(keptBlocks, name) == keptBlocks.size()) {
				keptBlocks.push_back(name);
			}
			PresetBlocks::WriteOrder(blockOrderPath().replace_filename("emptyblocks.txt"), keptBlocks);
		}
	});
}

std::filesystem::path CheckpointPlugin::blockOrderPath() {
	return getPresetDirectory().parent_path() / "blocks.txt";
}

// Drops shot packs in a block, right before another one. An empty "before" is the end.
void CheckpointPlugin::menuPlacePresets(const std::vector<std::string>& presets, const std::string& block, const std::string& before) {
	runMenuAction([this, presets, block, before] {
		bool ok = true;
		const auto entries = blockEntries();
		for (const auto& entry : PresetBlocks::PlaceAll(entries, presets, block, before)) {
			ok = PresetBlocks::Write(getPresetPath(entry.preset), entry.block) && ok;
		}
		if (!ok) {
			report("could not move every shot pack");
		}
		keepEmptyBlocks(PresetBlocks::Blocks(entries));
	});
}

void CheckpointPlugin::menuMoveBlock(const std::string& block, const std::string& before) {
	runMenuAction([this, block, before] {
		const auto entries = blockEntries();
		readBlockOrder();
		const auto names = PresetBlocks::All(PresetBlocks::Blocks(entries), keptBlocks, blockOrder);
		auto moved = PresetBlocks::MoveBlock(names, block, before);
		if (moved == names) {
			return;
		}
		if (!PresetBlocks::WriteOrder(blockOrderPath(), moved)) {
			report("could not move the block");
			return;
		}
		blockOrder = std::move(moved);
	});
}

// A training has shots of other shot packs in memory, and would write their scores back.
bool CheckpointPlugin::canChangeOther(const std::string& preset) {
	if (planRun.running() || preparing) {
		report("stop the training first");
		return false;
	}
	const auto presets = getPresetFiles();
	if (std::find(presets.begin(), presets.end(), preset) == presets.end()) {
		report("that shot pack is not there anymore");
		return false;
	}
	return true;
}

// One that isn't selected. The menu has asked for confirmation.
void CheckpointPlugin::deleteOtherPreset(const std::string& filename) {
	if (!canChangeOther(filename)) {
		return;
	}
	const auto path = getPresetPath(filename);
	backupPreset(path, true);
	std::error_code ec;
	if (!std::filesystem::remove(path, ec) || ec) {
		report("could not delete shot pack: " + ec.message());
		return;
	}
	for (const auto& sidecar : presetSidecars(path)) {
		std::error_code sidecarEc;
		std::filesystem::remove(sidecar, sidecarEc);
	}
	renameFavorite(filename, "");
	report("deleted " + path.stem().string() + ". You can bring it back on the Shots tab, with Options > Backups");
}

static std::string countPacks(size_t count) {
	return std::to_string(count) + (count == 1 ? " shot pack" : " shot packs");
}

void CheckpointPlugin::menuDuplicatePresets(const std::vector<std::string>& presets) {
	runMenuAction([this, presets] {
		const size_t before = getPresetFiles().size();
		for (const auto& preset : presets) {
			duplicatePreset(getPresetPath(preset), false);
		}
		const size_t made = getPresetFiles().size() - before;
		if (made == presets.size()) { // Otherwise the reason is on screen.
			report("duplicated " + countPacks(made));
		}
	});
}

void CheckpointPlugin::menuDeletePresets(const std::vector<std::string>& presets) {
	runMenuAction([this, presets] {
		const auto all = getPresetFiles();
		const auto going = [&presets](const std::string& p) { return std::find(presets.begin(), presets.end(), p) != presets.end(); };
		if (std::all_of(all.begin(), all.end(), going)) {
			report("you need at least one shot pack, so nothing was deleted");
			return;
		}
		if (planRun.running() || preparing) {
			report("stop the training first");
			return;
		}
		const std::string current = cvarManager->getCvar("cpt_filename").getStringValue();
		for (const auto& preset : presets) {
			if (preset != current) {
				deleteOtherPreset(preset);
			}
		}
		if (going(current)) { // Last, so it goes to one that stays.
			cvarManager->getCvar("cpt_allow_delete_preset").setValue("1");
			deletePreset({});
		}
		const size_t gone = all.size() - getPresetFiles().size();
		if (gone > 1) {
			report("deleted " + countPacks(gone) + ". You can bring them back on the Shots tab, with Options > Backups");
		}
	});
}

// Every shot of these in a new shot pack, in the same order. They stay as they are.
void CheckpointPlugin::menuCombinePresets(const std::vector<std::string>& presets, const std::string& name) {
	runMenuAction([this, presets, name] {
		if (planRun.running() || preparing) {
			report("stop the training first");
			return;
		}
		flushShotInfo();
		std::string filename = sanitizePresetName(name);
		if (filename.empty() || presets.empty()) {
			report("shot pack name cannot be empty");
			return;
		}
		ShotCollection all;
		const auto entries = blockEntries();
		std::string block = presetBlock(presets.front());
		for (const auto& preset : presets) {
			ShotCollection more;
			const auto path = getPresetPath(preset);
			if (!isValidPresetFile(path) || !readPresetFile(path, more)) {
				report("could not read " + path.stem().string() + ", so nothing was done");
				return;
			}
			more.dodge.resize(more.shots.size());
			more.locks.resize(more.shots.size());
			more.info.resize(more.shots.size());
			all.shots.insert(all.shots.end(), more.shots.begin(), more.shots.end());
			all.dodge.insert(all.dodge.end(), more.dodge.begin(), more.dodge.end());
			all.locks.insert(all.locks.end(), more.locks.begin(), more.locks.end());
			all.info.insert(all.info.end(), more.info.begin(), more.info.end());
			if (!PresetBlocks::Same(presetBlock(preset), block)) {
				block.clear();
			}
		}
		if (all.shots.size() > static_cast<size_t>(MAX_IMPORTED_CHECKPOINTS)) {
			report("that is too many shots for one shot pack, so nothing was done");
			return;
		}
		const std::string stem = filename.substr(0, std::min(filename.size() - 5, MAX_PRESET_NAME_LENGTH - 8));
		std::error_code ec;
		for (int copy = 2; std::filesystem::exists(getPresetPath(filename), ec); copy++) { // Never over another one.
			filename = stem + "_" + std::to_string(copy) + ".data";
		}
		std::string warning;
		if (!writePresetFile(getPresetPath(filename), all.shots, all.dodge, all.locks, all.info, warning)) {
			report("could not save the new shot pack");
			return;
		}
		if (!block.empty()) {
			for (const auto& entry : PresetBlocks::Place(blockEntries(), filename, block, "")) {
				PresetBlocks::Write(getPresetPath(entry.preset), entry.block);
			}
		}
		cvarManager->getCvar("cpt_filename").setValue(filename);
		report("combined " + countPacks(presets.size()) + " into " + getPresetPath(filename).stem().string() + ". The old ones are still there");
	});
}

// Adds shots at the end of the shot pack that is open.
bool CheckpointPlugin::appendShots(const ShotCollection& more) {
	if (checkpoints.size() + more.shots.size() > static_cast<size_t>(MAX_IMPORTED_CHECKPOINTS)) {
		report("this shot pack is full, so nothing was added");
		return false;
	}
	checkpointDodge.resize(checkpoints.size());
	locks.resize(checkpoints.size());
	shotInfo.resize(checkpoints.size());
	for (size_t i = 0; i < more.shots.size(); i++) {
		checkpoints.push_back(more.shots[i]);
		checkpointDodge.push_back(i < more.dodge.size() ? more.dodge[i] : DodgeHistoryState{});
		locks.push_back(i < more.locks.size() && more.locks[i]);
		shotInfo.push_back(i < more.info.size() ? more.info[i] : ShotInfo{});
		shotInfo.back().skip = false; // You just picked it.
	}
	return saveCheckpointFile();
}

void CheckpointPlugin::menuTakeShots(const std::string& preset, const std::vector<size_t>& shots, size_t count) {
	runMenuAction([this, preset, shots, count] {
		flushShotInfo();
		const auto presets = getPresetFiles();
		ShotCollection from, picked;
		if (std::find(presets.begin(), presets.end(), preset) == presets.end() || !isValidPresetFile(getPresetPath(preset)) ||
			!readPresetFile(getPresetPath(preset), from) || from.shots.size() != count) {
			report("that shot pack changed in the meantime, so nothing was added. Please try again");
			return;
		}
		from.dodge.resize(count);
		from.locks.resize(count);
		from.info.resize(count);
		size_t twice = 0;
		for (size_t i : shots) {
			if (i < count) {
				twice += ShotTwins::FindSame(checkpoints, from.shots[i]) >= 0 ? 1 : 0;
				picked.shots.push_back(from.shots[i]);
				picked.dodge.push_back(from.dodge[i]);
				picked.locks.push_back(from.locks[i]);
				picked.info.push_back(from.info[i]);
			}
		}
		if (!picked.shots.empty() && appendShots(picked)) {
			report("added " + std::to_string(picked.shots.size()) + (picked.shots.size() == 1 ? " shot from " : " shots from ") + getPresetPath(preset).stem().string() +
				(twice == 0 ? "" : ". Careful: " + std::to_string(twice) + (twice == 1 ? " was" : " were") + " already in here"));
		}
	});
}

std::string CheckpointPlugin::sanitizePresetName(
    const std::string& rawName
) {
    std::string name = trimWhitespace(rawName);
    if (name.empty()) {
	    return"";
    }

    // Replace filesystem-invalid characters AND characters used by
    // BakkesMod's .set combobox syntax.
    for (char& c : name) {
        const unsigned char uc = static_cast<unsigned char>(c);

        if (
            uc < 32 ||
            c == '<' ||
            c == '>' ||
            c == ':' ||
            c == '"' ||
            c == '/' ||
            c == '\\' ||
            c == '|' ||
            c == '?' ||
            c == '*' ||
            c == '@' ||
            c == '&'
        ) {
            c = '_';
        }
    }

    name = trimWhitespace(name);

    // Windows doesn't permit trailing dots/spaces.
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) {
        name.pop_back();
    }

    if (name.empty() || name == "." || name == "..") {
        return "";
    }

    std::filesystem::path path(name);

    // Don't double-add .data.
    if (path.extension() == ".data") {
        name = path.stem().string();
    }

    if (name.empty()) {
        return "";
    }

    // Keep filenames comfortably short.

    if (name.size() > MAX_PRESET_NAME_LENGTH) {
        name.resize(MAX_PRESET_NAME_LENGTH);
    }

    // Windows device names are invalid even when an extension is present.
    std::string upperName = name;

    std::transform(
        upperName.begin(),
        upperName.end(),
        upperName.begin(),
        [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        }
    );

    static const std::unordered_set<std::string> reservedNames = {
        "CON",
        "PRN",
        "AUX",
        "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5",
        "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5",
        "LPT6", "LPT7", "LPT8", "LPT9"
    };

    if (reservedNames.find(upperName) != reservedNames.end()) {
        name += "_";
    }

    return name + ".data";
}

void CheckpointPlugin::createPreset(
	std::vector<std::string> command
) {
	auto presetNameCvar = cvarManager->getCvar("cpt_new_preset_name");

	if (presetNameCvar.IsNull()) {
		report("cpt_new_preset_name is not registered");
		return;
	}

	std::string filename = sanitizePresetName(presetNameCvar.getStringValue());

	if (filename.empty()) {
		report("shot pack name cannot be empty");
		return;
	}

	std::filesystem::path presetPath = getPresetPath(filename);
	std::error_code ec;

	if (std::filesystem::exists(presetPath, ec)) {
		// If the file already exists just switch to it, don't overwrite
		if (!isValidPresetFile(presetPath)) {
			report("existing shot pack file is invalid: " + filename);
			return;
		}
		cvarManager->getCvar("cpt_filename").setValue(filename);
		presetNameCvar.setValue("");
		report("switched to existing shot pack " + filename);
		return;
	}

	if (ec) {
		report("could not check shot pack path: " + presetPath.string());
		return;
	}
	// A new preset starts as an empty saved-checkpoint collection. The global quick checkpoint is intentionally preserved.
	// Create a valid empty preset before selecting it.
	if (!createEmptyPresetFile(presetPath)) {
		return;
	}
	// The file now exists, so the cpt_filename callback can safely select/load it.
	cvarManager->getCvar("cpt_filename").setValue(filename);
	presetNameCvar.setValue("");

	report("created shot pack " + filename);
}

bool CheckpointPlugin::renamePresetFile(const std::filesystem::path& oldPath, const std::string& newFilename) {
	flushShotInfo();
	const auto newPath = getPresetPath(newFilename);

	if (oldPath.filename() == newPath.filename()) {
		return true;
	}

	std::error_code ec;
	if (!std::filesystem::exists(oldPath, ec) || ec) {
		report("current shot pack file does not exist");
		return false;
	}

	ec.clear();
	if (std::filesystem::exists(newPath, ec)) {
		report("a shot pack with that name already exists");
		return false;
	}

	if (ec) {
		report("could not check rename destination");
		return false;
	}

	ec.clear();
	std::filesystem::rename(oldPath, newPath, ec);

	if (ec) {
		report("could not rename shot pack: " + ec.message());
		return false;
	}

	// Move everything that belongs to the preset along with it.
	const auto oldSidecars = presetSidecars(oldPath);
	const auto newSidecars = presetSidecars(newPath);
	for (size_t i = 0; i < oldSidecars.size(); i++) {
		std::error_code sidecarEc;
		if (std::filesystem::exists(oldSidecars[i], sidecarEc) && !sidecarEc) {
			std::filesystem::rename(oldSidecars[i], newSidecars[i], sidecarEc);
			if (sidecarEc) report("some extra data was not renamed; the shots themselves are safe");
		}
	}
	renameFavorite(oldPath.filename().string(), newFilename);
	report("renamed shot pack to " + newFilename);
	return true;
}

void CheckpointPlugin::renamePreset(
	std::vector<std::string> command
) {
	auto renameCvar = cvarManager->getCvar("cpt_rename_preset_name");
	if (renameCvar.IsNull()) {
		return;
	}
	const std::string newFilename = sanitizePresetName(renameCvar.getStringValue());
	if (newFilename.empty()) {
		report("new shot pack name cannot be empty");
		return;
	}

	if (renamePresetFile(getCurrentPresetPath(), newFilename)) {
		// Updating cpt_filename reloads the same preset under its new name.
		cvarManager->getCvar("cpt_filename").setValue(newFilename);
		renameCvar.setValue("");
	}
}

void CheckpointPlugin::deletePreset(
	std::vector<std::string> command
) {
	auto allowDeleteCvar = cvarManager->getCvar("cpt_allow_delete_preset");

	if (allowDeleteCvar.IsNull() || !allowDeleteCvar.getBoolValue()) {
		report("shot pack deletion is not enabled");
		return;
	}

	auto presets = getPresetFiles();

	if (presets.size() <= 1) {
		allowDeleteCvar.setValue(false);
		report("cannot delete the only shot pack");
		return;
	}

	const std::string currentFilename = std::filesystem::path(
			cvarManager->getCvar("cpt_filename").getStringValue()
		).filename().string();

	auto currentIt = std::find(presets.begin(), presets.end(), currentFilename);

	if (currentIt == presets.end()) {
		allowDeleteCvar.setValue(false);
		report("current shot pack was not found");
		return;
	}

	const auto currentIndex = static_cast<std::size_t>(std::distance(presets.begin(), currentIt));

	const std::string replacementFilename =
		(currentIndex + 1 < presets.size())
			? presets[currentIndex + 1]
			: presets[currentIndex - 1];

	flushShotInfo();
	backupPreset(getCurrentPresetPath(), true);
	std::error_code ec;
	if (!std::filesystem::remove(getCurrentPresetPath(), ec) || ec) {
		allowDeleteCvar.setValue(false);
		report("could not delete shot pack: " + ec.message());
		return;
	}

	for (const auto& sidecar : presetSidecars(getPresetPath(currentFilename))) {
		std::error_code sidecarEc;
		std::filesystem::remove(sidecar, sidecarEc);
	}
	loadedPreset.clear(); // Its scores must not be written back.
	renameFavorite(currentFilename, "");
	allowDeleteCvar.setValue(false);

	// The cpt_filename callback clears preset-specific rewind state and loads
	// the replacement preset. It must NOT clear the global quick checkpoint.
	cvarManager->getCvar("cpt_filename").setValue(replacementFilename);

	report("deleted " + std::filesystem::path(currentFilename).stem().string() + ". You can bring it back on the Shots tab, with Options > Backups");
}

bool CheckpointPlugin::importPresetFile(
    const std::filesystem::path& source
) {
    std::error_code ec;

	if (_wcsicmp(source.extension().c_str(), L".data") != 0) {
		report("only .data files can be imported");
		return false;
	}

    // Make sure the selected path actually exists and is a regular file.
    if (
        !std::filesystem::exists(source, ec)
        || ec
        || !std::filesystem::is_regular_file(source, ec)
        || ec
    ) {
        report("selected import file does not exist");
        return false;
    }

    // Only accept valid Freeplay Checkpoint Trainer files.
    if (!isValidPresetFile(source)) {
        report("selected file is not a valid shot pack");
        return false;
    }

    // Turn the external filename into a safe preset filename.
    //
    // Example:
    //     "Flip Resets.data"
    //          ↓
    //     "flip_resets.data"
    std::string filename =sanitizePresetName(source.stem().string() + ".data");

    if (filename.empty()) {
        report("imported shot pack has an invalid filename");
        return false;
    }

    std::filesystem::path destination = getPresetPath(filename);

    /*
     * Don't overwrite an existing preset.
     *
     * flip_resets.data
     * flip_resets_2.data
     * flip_resets_3.data
     * ...
     */
    if (std::filesystem::exists(destination)) {
        const std::filesystem::path filenamePath(filename);

        const std::string stem = filenamePath.stem().string();

        const std::string extension = filenamePath.extension().string();

        int suffix = 2;

        do {
            filename = stem + "_" + std::to_string(suffix) + extension;
            destination = getPresetPath(filename);
            ++suffix;
        } while (std::filesystem::exists(destination));
    }

    // Copy the external file into our managed preset directory.
    ec.clear();

    std::filesystem::copy_file(
        source,
        destination,
        std::filesystem::copy_options::none,
        ec
    );

    if (ec) {
        report("failed to import shot pack: "+ ec.message());
        return false;
    }

    // Everything that belongs to it, if supplied. Loading ignores data that
    // does not match the shots.
    copySidecars(source, destination);
    /*
     * Select the imported preset.
     *
     * This triggers the existing cpt_filename callback, which:
     *   - resets curCheckpoint
     *   - clears preset-specific rewind state
     *   - calls loadCheckpointFile()
     *
     * The global quickCheckpoint is intentionally left untouched.
     */
    cvarManager->getCvar("cpt_filename").setValue(filename);


    report("imported shot pack " + filename);
	return true;
}

void CheckpointPlugin::importPreset(
	std::vector<std::string> command
) {
	report("press F2 and go to Plugins > Freeplay Checkpoint Trainer > Shots > Import");
}

void CheckpointPlugin::migrateLegacyPresets() {
	auto dataDirectory = gameWrapper->GetDataFolder();
	auto presetDirectory = getPresetDirectory();

	migrateFileIfNeeded(
		dataDirectory / DEFAULT_PRESET_FILE_NAME,
		presetDirectory / DEFAULT_PRESET_FILE_NAME
	);
    migrateFileIfNeeded(
        DodgeCheckpointStore::SidecarPath(dataDirectory / DEFAULT_PRESET_FILE_NAME),
        DodgeCheckpointStore::SidecarPath(presetDirectory / DEFAULT_PRESET_FILE_NAME)
    );

	auto filenameCvar = cvarManager->getCvar("cpt_filename");

	if (!filenameCvar.IsNull()) {
		auto configuredFilename =
			std::filesystem::path(filenameCvar.getStringValue()).filename();

		if (
			!configuredFilename.empty()
			&& configuredFilename != DEFAULT_PRESET_FILE_NAME
		) {
			migrateFileIfNeeded(
				dataDirectory / configuredFilename,
				presetDirectory / configuredFilename
			);
            migrateFileIfNeeded(
                DodgeCheckpointStore::SidecarPath(dataDirectory / configuredFilename),
                DodgeCheckpointStore::SidecarPath(presetDirectory / configuredFilename)
            );
		}
	}
}

void CheckpointPlugin::ensureDefaultPreset() {
	auto presets = getPresetFiles();

	if (!presets.empty()) {
		auto currentFilename = std::filesystem::path(
				cvarManager
					->getCvar("cpt_filename")
					.getStringValue()
			).filename().string();
		auto currentPath = getPresetPath(currentFilename);
		std::error_code ec;
		if (
			currentFilename.empty()
			|| !std::filesystem::exists(currentPath, ec)
			|| ec
		) {
			cvarManager->getCvar("cpt_filename").setValue(presets.front());
		}
		return;
	}

	const auto defaultPath = getPresetPath(DEFAULT_PRESET_FILE_NAME);
	// Create a valid empty preset before selecting it.
	if (!createEmptyPresetFile(defaultPath)) {
		return;
	}

	cvarManager->getCvar("cpt_filename").setValue(DEFAULT_PRESET_FILE_NAME);
	newInstall = true;
}

void CheckpointPlugin::duplicatePreset(const std::filesystem::path& sourcePath, bool select) {
	flushShotInfo();
	if (!isValidPresetFile(sourcePath)) {
		report("current shot pack cannot be duplicated because its file is invalid");
		return;
	}
	std::string sourceStem = sourcePath.stem().string();

	// Leave room for "_copy", numeric suffixes, and the extension.
	if (sourceStem.size() > MAX_PRESET_NAME_LENGTH - 32) {
		sourceStem.resize(MAX_PRESET_NAME_LENGTH - 32);
	}

	std::string filename = sanitizePresetName(sourceStem + "_copy");
	auto destinationPath = getPresetPath(filename);
	std::error_code ec;
	int suffix = 2;
	while (true) {
		ec.clear();
		const bool exists = std::filesystem::exists(destinationPath, ec);
		if (ec) {
			report("could not check the new file: " + ec.message());
			return;
		}
		if (!exists) {
			break;
		}
		filename = sanitizePresetName(sourceStem + "_copy_" + std::to_string(suffix++));
		destinationPath = getPresetPath(filename);
	}
	ec.clear();
	std::filesystem::copy_file(sourcePath, destinationPath, std::filesystem::copy_options::none,ec);
	if (ec) {
		report("could not duplicate the shot pack: " + ec.message());
		return;
	}
	copySidecars(sourcePath, destinationPath);
	// The clone now exists, so it is safe for the filename callback to load it.
	if (select) {
		cvarManager->getCvar("cpt_filename").setValue(filename);
	}
	report("duplicated the shot pack as " + filename);
}

void CheckpointPlugin::clonePreset(
	std::vector<std::string> command
) {
	duplicatePreset(getCurrentPresetPath(), true);
}

void CheckpointPlugin::readTags() {
	if (!tagsRead) {
		tagsRead = true;
		knownTags = ShotTags::ReadKnown(blockOrderPath().replace_filename("tags.txt"));
	}
}

void CheckpointPlugin::saveTags() {
	if (!ShotTags::WriteKnown(blockOrderPath().replace_filename("tags.txt"), knownTags)) {
		report("could not save the list of tags");
	}
}

void CheckpointPlugin::menuPlaceTag(const std::string& tag, const std::string& before) {
	runMenuAction([this, tag, before] {
		readTags();
		ShotTags::PlaceKnown(knownTags, ShotTags::Clean(tag), before);
		saveTags();
	});
}

void CheckpointPlugin::menuBasicTags() {
	runMenuAction([this] {
		readTags();
		for (const char* tag : ShotTags::Common) {
			if (!ShotTags::Has(knownTags, tag)) {
				ShotTags::PlaceKnown(knownTags, tag, "");
			}
		}
		saveTags();
	});
}

// Changes only names and tags, in the open shot pack or in another one. The shots stay as they are.
bool CheckpointPlugin::changeTags(const std::string& preset, const std::function<bool(const std::vector<GameState>&, std::vector<ShotInfo>&)>& change) {
	const auto path = getPresetPath(preset);
	if (path == getCurrentPresetPath()) {
		if (shotInfo.size() == checkpoints.size() && change(checkpoints, shotInfo)) {
			infoRevision++;
			infoChanged = true;
			flushShotInfo();
		}
		return true;
	}
	ShotCollection pack;
	if (!isValidPresetFile(path) || !readPresetFile(path, pack)) {
		return false;
	}
	pack.info.resize(pack.shots.size());
	return !change(pack.shots, pack.info) || ShotInfoStore::Save(path, pack.shots, pack.info);
}

// Takes a tag off the list and off every shot. If shots have it, it asks first.
void CheckpointPlugin::menuDeleteTag(const std::string& tag, bool sure) {
	runMenuAction([this, tag, sure] {
		readTags();
		flushShotInfo();
		if (tag.empty() || ShotTags::IsDifficulty(tag)) {
			return;
		}
		std::vector<std::string> packs;
		int count = 0;
		for (const auto& preset : getPresetFiles()) { // Only reads the small text files.
			int here = 0;
			for (const auto& shot : ShotInfoStore::ReadAll(getPresetPath(preset))) {
				here += ShotTags::Has(ShotTags::Split(shot.second.tags), tag) ? 1 : 0;
			}
			count += here;
			if (here > 0) {
				packs.push_back(preset);
			}
		}
		if (count > 0 && !sure) {
			bool planned = false;
			for (const auto& plan : trainer.plans) {
				for (const auto& step : plan.steps) {
					planned = planned || ShotTags::Has(ShotTags::Split(step.tags), tag);
				}
			}
			std::lock_guard<std::mutex> lock(menuMutex);
			sharedMenuState.tagInUse = tag;
			sharedMenuState.tagShots = count;
			sharedMenuState.tagPacks = static_cast<int>(packs.size());
			sharedMenuState.tagInPlan = planned;
			return;
		}
		deletedTag = {};
		deletedTag.tag = tag;
		const size_t at = ShotTags::Find(knownTags, tag);
		if (at < knownTags.size()) {
			deletedTag.known = true;
			deletedTag.tag = knownTags[at];
			deletedTag.before = at + 1 < knownTags.size() ? knownTags[at + 1] : "";
			ShotTags::Remove(knownTags, tag);
			saveTags();
		}
		bool ok = true;
		for (const auto& preset : packs) {
			ok = changeTags(preset, [&](const std::vector<GameState>& shots, std::vector<ShotInfo>& info) {
				auto& had = deletedTag.shots[preset];
				for (size_t i = 0; i < shots.size(); i++) {
					auto tags = ShotTags::Split(info[i].tags);
					if (ShotTags::Has(tags, tag)) {
						had.push_back({i, ShotInfoStore::Fingerprint(shots[i])});
						ShotTags::Remove(tags, tag);
						info[i].tags = ShotTags::Join(tags);
					}
				}
				return !had.empty();
			}) && ok;
		}
		if (!ok) {
			report("could not take the tag off every shot");
		}
		if (count > 0) {
			menuListShots(); // The Training tab shows how many shots have a tag.
		}
	});
}

void CheckpointPlugin::menuUndoTag() {
	runMenuAction([this] {
		const auto undo = std::move(deletedTag);
		deletedTag = {};
		if (undo.tag.empty()) {
			return;
		}
		readTags();
		flushShotInfo();
		if (undo.known) {
			ShotTags::PlaceKnown(knownTags, undo.tag, undo.before);
			saveTags();
		}
		const auto presets = getPresetFiles();
		for (const auto& entry : undo.shots) {
			if (std::find(presets.begin(), presets.end(), entry.first) == presets.end()) {
				continue; // Deleted or renamed since then.
			}
			changeTags(entry.first, [&](const std::vector<GameState>& shots, std::vector<ShotInfo>& info) {
				std::vector<std::uint64_t> keys;
				for (const auto& shot : shots) {
					keys.push_back(ShotInfoStore::Fingerprint(shot));
				}
				bool changed = false;
				for (const auto& shot : entry.second) {
					size_t i = shot.index;
					if (i >= keys.size() || keys[i] != shot.key) { // The order changed.
						i = static_cast<size_t>(std::find(keys.begin(), keys.end(), shot.key) - keys.begin());
					}
					if (i >= keys.size()) {
						continue;
					}
					auto tags = ShotTags::Split(info[i].tags);
					ShotTags::Add(tags, undo.tag);
					if (ShotTags::Join(tags).size() <= ShotInfoStore::MaxNote) {
						info[i].tags = ShotTags::Join(tags);
						changed = true;
					}
				}
				return changed;
			});
		}
		if (!undo.shots.empty()) {
			menuListShots();
		}
	});
}
