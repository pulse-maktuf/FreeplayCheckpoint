/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#pragma once

#include <map>
#include <string>
#include <vector>

// Name of a key as players know it, for example "D-pad Down".
std::string friendlyKey(const std::string& key);

struct SettingsMenuBinding {
	std::string key;      // Key configured for the command, "" for none.
	bool applied = false; // Whether that key currently runs the command.
};

// Copied from the game thread, so the menu never touches game state directly.
struct SettingsMenuState {
	std::vector<std::string> presets; // File names, including ".data".
	std::string currentPreset;
	int shotCount = 0;
	std::map<std::string, SettingsMenuBinding> bindings; // By command name.
	std::string message;     // Result of the last action.
	std::string heldButton;  // Button held while waiting for a new binding.
};

// Everything the menu can ask of the plugin. Called on the render thread:
// implementations must hand any change over to the game thread.
class SettingsMenuHost {
public:
	virtual ~SettingsMenuHost() = default;

	virtual SettingsMenuState menuState() = 0;
	virtual std::string menuGet(const std::string& cvar) = 0;
	virtual void menuSet(const std::string& cvar, const std::string& value) = 0;

	virtual void menuCreatePreset(const std::string& name) = 0;
	virtual void menuRenamePreset(const std::string& name) = 0;
	virtual void menuClonePreset() = 0;
	virtual void menuDeletePreset(const std::string& filename) = 0;
	virtual void menuDeleteAllShots(const std::string& filename) = 0;
	virtual void menuImportPath(const std::string& path) = 0;
	virtual void menuBrowseImport() = 0;

	virtual void menuUseRecommendedControls() = 0;
	virtual void menuApplyControls() = 0;
	virtual void menuRemoveControls() = 0;
	virtual void menuSetKey(const std::string& command, const std::string& key) = 0;
	virtual void menuStartCapture() = 0;
	virtual void menuPollCapture() = 0;
};

class SettingsMenu {
public:
	void Render(SettingsMenuHost& host);

private:
	void startTab(SettingsMenuHost& host);
	void controlsTab(SettingsMenuHost& host);
	void trainingTab(SettingsMenuHost& host);
	void advancedTab(SettingsMenuHost& host);

	void presetSection(SettingsMenuHost& host);
	void setupControlsButton(SettingsMenuHost& host);
	void bindingRow(SettingsMenuHost& host, const char* command, const char* label, const char* help);
	void updateCapture(SettingsMenuHost& host);

	void checkbox(SettingsMenuHost& host, const char* label, const char* cvar, const char* help);
	void slider(SettingsMenuHost& host, const char* label, const char* cvar, int min, int max, const char* format, const char* help, bool offWhenZero = false);
	void rangeSlider(SettingsMenuHost& host, const char* label, const char* cvar, float max, const char* help);

	SettingsMenuState state;
	std::string capturing; // Command waiting for a new key, "" for none.
	double captureStarted = 0;
	std::string activeSlider; // Slider being dragged; applied on release.
	float sliderValue[2] = {0, 0};
	std::string confirmTarget; // Preset named in the open confirmation.
	char newName[128] = "";
	char renameName[128] = "";
	char importPath[1024] = "";
};
