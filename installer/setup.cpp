// Installs Freeplay Checkpoint Trainer and Controller/KBM Input Overlay in BakkesMod.
// Turns off the versions with the old names: both at once would clash.
// Saved shots, plans and settings are in other folders and are never touched.
#define NOMINMAX
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>
namespace fs = std::filesystem;

struct Plugin { int resource; const wchar_t* file; const char* load; const wchar_t* oldFile; const char* oldLoad; };
const Plugin PLUGINS[] = {
	{101, L"CheckpointTrainer.dll", "checkpointtrainer", L"CheckpointPlugin.dll", "checkpointplugin"},
	{102, L"InputOverlay.dll", "inputoverlay", L"ControllerInputOverlay.dll", "controllerinputoverlay"},
};
const wchar_t* TITLE = L"Freeplay Checkpoint Trainer";

int ask(const wchar_t* head, const std::wstring& text, const wchar_t* button, bool cancel, PCWSTR icon = nullptr) {
	TASKDIALOG_BUTTON b{100, button};
	TASKDIALOGCONFIG c{sizeof(c)};
	c.pszWindowTitle = TITLE;
	c.pszMainInstruction = head;
	c.pszContent = text.c_str();
	c.pszMainIcon = icon;
	c.pButtons = &b;
	c.cButtons = 1;
	c.dwCommonButtons = cancel ? TDCBF_CANCEL_BUTTON : 0;
	c.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
	int pressed = 0;
	return SUCCEEDED(TaskDialogIndirect(&c, &pressed, nullptr, nullptr)) ? pressed : 0;
}

fs::path findBakkesMod() {
	wchar_t text[1024]{};
	DWORD size = sizeof(text) - sizeof(wchar_t);
	std::error_code ec;
	if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\BakkesMod\\AppPath", L"BakkesModPath", RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS &&
			fs::is_directory(fs::path(text) / "plugins", ec)) {
		return text;
	}
	if (GetEnvironmentVariableW(L"APPDATA", text, 1000)) {
		const auto path = fs::path(text) / "bakkesmod" / "bakkesmod";
		if (fs::is_directory(path / "plugins", ec)) return path;
	}
	return {};
}

bool gameRunning() {
	HANDLE list = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (list == INVALID_HANDLE_VALUE) return false;
	PROCESSENTRY32W p{sizeof(p)};
	bool found = false;
	for (BOOL ok = Process32FirstW(list, &p); ok && !found; ok = Process32NextW(list, &p)) {
		found = _wcsicmp(p.szExeFile, L"RocketLeague.exe") == 0;
	}
	CloseHandle(list);
	return found;
}

bool read(const fs::path& path, std::string& bytes) {
	std::ifstream in(path, std::ios::binary);
	std::ostringstream out;
	if (in.peek() != EOF) out << in.rdbuf();
	bytes = out.str();
	return !in.bad() && in.is_open();
}

// Written next to it first, so there is never half a file.
bool write(const fs::path& path, const char* data, size_t size) {
	fs::path temp = path;
	temp += L".new";
	{
		std::ofstream out(temp, std::ios::binary | std::ios::trunc);
		out.write(data, static_cast<std::streamsize>(size));
		out.close();
		if (!out) { DeleteFileW(temp.c_str()); return false; }
	}
	if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
	DeleteFileW(temp.c_str());
	return false;
}

// The plugin that a line of the list starts, in small letters.
std::string loads(std::string line) {
	std::transform(line.begin(), line.end(), line.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
	std::istringstream words(line);
	std::string a, b, name;
	words >> a >> b >> name;
	return a == "plugin" && b == "load" ? name : "";
}

// The list of plugins that BakkesMod starts, with the new names instead of the old ones.
std::string withPlugins(const std::string& list) {
	std::string now;
	bool there[std::size(PLUGINS)]{};
	for (size_t at = 0; at < list.size();) {
		const size_t end = std::min(list.find('\n', at), list.size() - 1) + 1;
		const std::string line = list.substr(at, end - at), name = loads(line);
		at = end;
		bool old = false;
		for (size_t i = 0; i < std::size(PLUGINS); i++) {
			there[i] |= name == PLUGINS[i].load;
			old |= name == PLUGINS[i].oldLoad;
		}
		if (!old) now += line;
	}
	for (size_t i = 0; i < std::size(PLUGINS); i++) {
		if (there[i]) continue;
		if (!now.empty() && now.back() != '\n') now += "\r\n";
		now += std::string("plugin load ") + PLUGINS[i].load + "\r\n";
	}
	return now;
}

enum Result { Done, NoList, Failed };

Result install(const fs::path& root) {
	const auto cfg = root / "cfg" / "plugins.cfg";
	std::string list;
	if (!read(cfg, list)) return NoList;
	std::vector<std::pair<fs::path, std::string>> before; // To undo everything if one of them fails.
	std::vector<fs::path> added, putAway;
	const auto undo = [&] {
		for (const auto& file : before) write(file.first, file.second.data(), file.second.size());
		for (const auto& file : added) DeleteFileW(file.c_str());
		for (const auto& file : putAway) MoveFileExW((file.wstring() + L".old").c_str(), file.c_str(), MOVEFILE_WRITE_THROUGH);
		return Failed;
	};
	for (const auto& plugin : PLUGINS) {
		HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(plugin.resource), RT_RCDATA);
		HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
		const char* data = loaded ? static_cast<const char*>(LockResource(loaded)) : nullptr;
		if (!data) return undo();
		const auto target = root / "plugins" / plugin.file;
		std::string old;
		std::error_code ec;
		const bool existed = fs::exists(target, ec);
		if (existed && !read(target, old)) return undo();
		if (!write(target, data, SizeofResource(nullptr, found))) return undo();
		if (existed) before.push_back({target, old}); else added.push_back(target);
	}
	for (const auto& plugin : PLUGINS) { // Kept as .old, which BakkesMod doesn't see.
		const auto file = root / "plugins" / plugin.oldFile;
		std::error_code ec;
		if (!fs::exists(file, ec)) continue;
		if (!MoveFileExW(file.c_str(), (file.wstring() + L".old").c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return undo();
		putAway.push_back(file);
	}
	const std::string now = withPlugins(list);
	if (now != list && !write(cfg, now.data(), now.size())) return undo();
	return Done;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
	int count = 0;
	LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &count);
	if (args && count == 3 && !wcscmp(args[1], L"/test")) { // Installs in another folder without windows.
		return install(args[2]);
	}
	const auto root = findBakkesMod();
	if (root.empty()) {
		if (ask(L"You need BakkesMod first", L"These plugins run inside BakkesMod, which is free. Install it, start Rocket League once with it, and then open this installer again.",
				L"Get BakkesMod", true, TD_WARNING_ICON) == 100) {
			ShellExecuteW(nullptr, L"open", L"https://bakkesmod.com/download", nullptr, nullptr, SW_SHOWNORMAL);
		}
		return 1;
	}
	if (ask(L"Freeplay Checkpoint Trainer and Controller/KBM Input Overlay",
			L"Save shots and practice them, with your controller or keyboard on screen.\n\nIf you already have them, or the versions with the old names, this updates them. Your shots, plans and settings stay.", L"Install", true) != 100) {
		return 1;
	}
	while (gameRunning()) {
		if (ask(L"Please close Rocket League", L"The plugins can't be changed while the game is open.", L"I closed it", true, TD_WARNING_ICON) != 100) {
			return 1;
		}
	}
	const Result result = install(root);
	if (result == NoList) {
		ask(L"Almost there", L"Start Rocket League once with BakkesMod open, close it, and then open this installer again.", L"OK", false, TD_WARNING_ICON);
	} else if (result == Failed) {
		ask(L"That didn't work", L"Nothing was changed. Close Rocket League and BakkesMod and try again. If it keeps happening, your antivirus may be blocking it.", L"OK", false, TD_ERROR_ICON);
	} else {
		ask(L"You're all set", L"Open BakkesMod, start Rocket League and go to Freeplay. Your buttons are set up by themselves the first time.\n\n"
			L"To look around, press F2 and open the Plugins tab.", L"Done", false, TD_INFORMATION_ICON);
	}
	return result;
}
