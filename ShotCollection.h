/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#pragma once

#include "state.h"
#include "DodgeHistory.h"
#include "ShotInfo.h"
#include <filesystem>
#include <string>
#include <vector>

// The saved shots of one preset. dodge has one entry per shot; locks may be shorter.
struct ShotCollection {
	std::vector<GameState> shots;
	std::vector<DodgeHistoryState> dodge;
	std::vector<bool> locks;
	std::vector<ShotInfo> info;
};

// Reads a preset that isValidPresetFile() accepted.
bool readPresetFile(const std::filesystem::path& path, ShotCollection& collection);

// Replaces the file only once the new one is complete. Returns false and leaves
// the old file alone if that fails. warning describes lost extra data, if any.
bool writePresetFile(const std::filesystem::path& path, const std::vector<GameState>& shots,
	const std::vector<DodgeHistoryState>& dodge, const std::vector<bool>& locks,
	const std::vector<ShotInfo>& info, std::string& warning);
