// Installs Freeplay Checkpoint and Controller Input Overlay in BakkesMod.
// Saved shots, plans and settings are in other folders and are never touched.
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include "PlanSetup.h"
namespace fs = std::filesystem;

struct Plugin { int resource; const wchar_t* file; const char* load; };
const Plugin PLUGINS[] = {
	{101, L"CheckpointPlugin.dll", "checkpointplugin"},
	{102, L"ControllerInputOverlay.dll", "controllerinputoverlay"},
};
const wchar_t* TITLE = L"Maktuf's Rocket League plugins";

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

// The list of plugins that BakkesMod starts. Only adds what isn't there.
std::string withPlugins(std::string list) {
	std::string lower = list;
	std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(tolower(c)); });
	for (const auto& plugin : PLUGINS) {
		std::istringstream in(lower);
		std::string line;
		bool there = false;
		while (std::getline(in, line)) {
			std::istringstream words(line);
			std::string a, b, name;
			words >> a >> b >> name;
			there |= a == "plugin" && b == "load" && name == plugin.load;
		}
		if (!there) {
			if (!list.empty() && list.back() != '\n') list += "\r\n";
			list += std::string("plugin load ") + plugin.load + "\r\n";
		}
	}
	return list;
}

// The plugin adds the plan the next time the game starts. It also keeps this installer,
// without the plan, so that it can make one for somebody else.
bool leaveForPlugin(const fs::path& root, const std::string& self) {
	std::error_code ec;
	const auto data = root / "data" / "FreeplayCheckpoint";
	fs::create_directories(data / "incoming", ec);
	const std::string plan = PlanSetup::Plan(self);
	bool ok = true;
	if (!plan.empty()) {
		std::string there;
		auto path = data / "incoming" / "plan.fpc";
		for (int i = 2; fs::exists(path, ec) && read(path, there) && there != plan && i < 100; i++) {
			path = data / "incoming" / ("plan " + std::to_string(i) + ".fpc");
		}
		ok = write(path, plan.data(), plan.size());
	}
	const std::string setup = PlanSetup::Without(self);
	write(data / "setup.exe", setup.data(), setup.size());
	return ok;
}

std::string readSelf() {
	std::wstring name(32768, L'\0');
	name.resize(GetModuleFileNameW(nullptr, &name[0], static_cast<DWORD>(name.size())));
	std::string self;
	read(name, self);
	return self;
}

enum Result { Done, NoList, Failed };

Result install(const fs::path& root, const std::string& self) {
	const auto cfg = root / "cfg" / "plugins.cfg";
	std::string list;
	if (!read(cfg, list)) return NoList;
	std::vector<std::pair<fs::path, std::string>> before; // To undo everything if one of them fails.
	std::vector<fs::path> added;
	const auto undo = [&] {
		for (const auto& file : before) write(file.first, file.second.data(), file.second.size());
		for (const auto& file : added) DeleteFileW(file.c_str());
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
	const std::string now = withPlugins(list);
	if (now != list && !write(cfg, now.data(), now.size())) return undo();
	if (!leaveForPlugin(root, self)) return undo();
	return Done;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
	const std::string self = readSelf();
	const bool plan = PlanSetup::PlanSize(self) > 0;
	int count = 0;
	LPWSTR* args = CommandLineToArgvW(GetCommandLineW(), &count);
	if (args && count == 3 && !wcscmp(args[1], L"/test")) { // Installs in another folder without windows.
		return install(args[2], self);
	}
	const auto root = findBakkesMod();
	if (root.empty()) {
		if (ask(L"You need BakkesMod first", L"These plugins run inside BakkesMod, which is free. Install it, start Rocket League once with it, and then open this installer again.",
				L"Get BakkesMod", true, TD_WARNING_ICON) == 100) {
			ShellExecuteW(nullptr, L"open", L"https://bakkesmod.com/download", nullptr, nullptr, SW_SHOWNORMAL);
		}
		return 1;
	}
	if (ask(plan ? L"Your practice plan and plugins" : L"Freeplay Checkpoint and Controller Input Overlay",
			plan ? L"This installs Freeplay Checkpoint and Controller Input Overlay, and adds a practice plan with all its shots.\n\n"
			L"If you already have the plugins, this updates them. Your own shots, plans and settings stay." :
			L"Save shots and practice them, with your controller on screen.\n\nIf you already have them, this updates them. Your shots, plans and settings stay.", L"Install", true) != 100) {
		return 1;
	}
	while (gameRunning()) {
		if (ask(L"Please close Rocket League", L"The plugins can't be changed while the game is open.", L"I closed it", true, TD_WARNING_ICON) != 100) {
			return 1;
		}
	}
	const Result result = install(root, self);
	if (result == NoList) {
		ask(L"Almost there", L"Start Rocket League once with BakkesMod open, close it, and then open this installer again.", L"OK", false, TD_WARNING_ICON);
	} else if (result == Failed) {
		ask(L"That didn't work", L"Nothing was changed. Close Rocket League and BakkesMod and try again. If it keeps happening, your antivirus may be blocking it.", L"OK", false, TD_ERROR_ICON);
	} else {
		ask(L"You're all set", plan ? L"Open BakkesMod, start Rocket League and go to Freeplay. Your plan is added a few seconds after the game starts.\n\n"
			L"To start it, press F2, open the Plugins tab, click Freeplay Checkpoint and go to Training." : L"Open BakkesMod, start Rocket League and go to Freeplay. Your buttons are set up by themselves the first time.\n\n"
			L"To look around, press F2 and open the Plugins tab.", L"Done", false, TD_INFORMATION_ICON);
	}
	return result;
}
