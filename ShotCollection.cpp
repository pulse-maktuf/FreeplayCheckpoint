/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "ShotCollection.h"
#include "CheckpointPlugin.h"
#include "DodgeCheckpointStore.h"
#include "TrainingCheckpointStore.h"

bool readPresetFile(const std::filesystem::path& path, ShotCollection& collection) {
	collection = {};
	std::ifstream in(path, std::ios::binary);
	uint32_t version = 0;
	readPOD(in, version);
	if (!in || version != SAVE_FILE_VERSION) {
		return false;
	}
	int32_t numSaves = 0;
	readPOD(in, numSaves);
	for (int32_t i = 0; i < numSaves; i++) {
		collection.shots.emplace_back(in);
	}
	int32_t numLocks = 0;
	readPOD(in, numLocks);
	for (int32_t i = 0; i < numLocks; i++) {
		bool locked = false;
		readPOD(in, locked);
		collection.locks.push_back(locked);
	}
	if (!in) {
		collection = {};
		return false;
	}
	TrainingCheckpointStore::Load(path, collection.shots);
	if (!DodgeCheckpointStore::Load(path, collection.shots, collection.dodge)) {
		// Missing files are expected for old presets, no warning needed.
		collection.dodge.assign(collection.shots.size(), {});
	}
	collection.info = ShotInfoStore::Load(path, collection.shots);
	return true;
}

bool writePresetFile(const std::filesystem::path& path, const std::vector<GameState>& shots,
	const std::vector<DodgeHistoryState>& dodge, const std::vector<bool>& locks,
	const std::vector<ShotInfo>& info, std::string& warning) {
	auto temp = path;
	temp += ".tmp";
	std::error_code ec;
	{
		std::ofstream out(temp, std::ios::binary | std::ios::trunc);
		writePOD(out, SAVE_FILE_VERSION);
		writePOD(out, static_cast<int32_t>(shots.size()));
		for (const auto& shot : shots) {
			shot.write(out);
		}
		writePOD(out, static_cast<int32_t>(locks.size()));
		for (bool locked : locks) {
			writePOD(out, locked);
		}
		out.close();
		if (!out) {
			std::filesystem::remove(temp, ec);
			return false;
		}
	}
	std::filesystem::rename(temp, path, ec); // Replaces the old file.
	if (ec) {
		std::error_code ignored;
		std::filesystem::remove(temp, ignored);
		return false;
	}
	if (!TrainingCheckpointStore::Save(path, shots)) {
		warning = "training timers could not be saved";
	}
	if (!DodgeCheckpointStore::Save(path, shots, dodge)) {
		warning = "dodge data could not be saved; the shots themselves are safe";
	}
	if (!ShotInfoStore::Save(path, shots, info)) {
		warning = "shot names and scores could not be saved; the shots themselves are safe";
	}
	return true;
}
