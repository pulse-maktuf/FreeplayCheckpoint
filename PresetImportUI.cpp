/*
* Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include <algorithm>
#include <cctype>
#include <shlobj.h>

// The files in the Import window. A folder is only read when it is opened there.

static std::filesystem::path windowsFolder(REFKNOWNFOLDERID id) {
	PWSTR text = nullptr;
	std::filesystem::path path;
	if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &text))) {
		path = text;
	}
	CoTaskMemFree(text);
	return path;
}

static std::string lowercase(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

static std::string dayOf(const FILETIME& time) {
	SYSTEMTIME utc{}, local{};
	char text[32] = "";
	if (FileTimeToSystemTime(&time, &utc) && SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) {
		snprintf(text, sizeof(text), "%04d-%02d-%02d", local.wYear, local.wMonth, local.wDay);
	}
	return text;
}

// A place from SettingsMenuFolder, or the path of any folder.
std::shared_ptr<SettingsMenuFolder> readImportFolder(const std::string& place) {
	constexpr size_t MOST = 2000;
	auto folder = std::make_shared<SettingsMenuFolder>();
	if (place == SettingsMenuFolder::ThisPC) {
		folder->path = "This PC";
		const DWORD drives = GetLogicalDrives();
		for (int i = 0; i < 26; i++) {
			const std::string drive = std::string(1, static_cast<char>('A' + i)) + ":\\";
			const UINT type = (drives >> i & 1) != 0 ? GetDriveTypeA(drive.c_str()) : DRIVE_NO_ROOT_DIR;
			if (type == DRIVE_FIXED || type == DRIVE_REMOVABLE) { // Others can keep the game waiting.
				folder->folders.push_back({drive, drive, ""});
			}
		}
		return folder;
	}
	const auto path = place == SettingsMenuFolder::Downloads ? windowsFolder(FOLDERID_Downloads) :
		place == SettingsMenuFolder::Desktop ? windowsFolder(FOLDERID_Desktop) :
		place == SettingsMenuFolder::Documents ? windowsFolder(FOLDERID_Documents) : std::filesystem::u8path(place);
	folder->path = path.u8string();
	folder->up = path.has_relative_path() ? path.parent_path().u8string() : SettingsMenuFolder::ThisPC;
	WIN32_FIND_DATAW found{};
	const HANDLE search = path.empty() ? INVALID_HANDLE_VALUE : FindFirstFileW((path / L"*").c_str(), &found);
	if (search == INVALID_HANDLE_VALUE) {
		folder->failed = true;
		return folder;
	}
	std::vector<std::pair<ULONGLONG, SettingsMenuFolder::Entry>> files;
	do {
		const std::filesystem::path name(found.cFileName);
		if (name == L"." || name == L".." || (found.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0) {
			continue;
		}
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
			folder->folders.push_back({name.u8string(), (path / name).u8string(), ""});
		} else {
			const std::string extension = lowercase(name.extension().u8string());
			if (extension == ".fpc" || extension == ".data") {
				const ULONGLONG time = static_cast<ULONGLONG>(found.ftLastWriteTime.dwHighDateTime) << 32 | found.ftLastWriteTime.dwLowDateTime;
				files.push_back({time, {name.u8string(), (path / name).u8string(), dayOf(found.ftLastWriteTime)}});
			}
		}
	} while (files.size() < MOST && folder->folders.size() < MOST && FindNextFileW(search, &found));
	FindClose(search);
	std::stable_sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.first > b.first; }); // Newest first.
	for (const auto& file : files) {
		folder->files.push_back(file.second);
	}
	std::sort(folder->folders.begin(), folder->folders.end(), [](const auto& a, const auto& b) { return lowercase(a.name) < lowercase(b.name); });
	return folder;
}
