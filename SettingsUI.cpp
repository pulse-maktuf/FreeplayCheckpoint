/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include <cctype>
#include <sstream>

// Connects SettingsMenu to the plugin. BakkesMod draws the menu on the render
// thread, so every change runs on the game thread through runMenuAction().

void CheckpointPlugin::RenderSettings() {
	const double now = ImGui::GetTime();
	if (now - lastMenuRefresh > 0.5 || now < lastMenuRefresh) {
		lastMenuRefresh = now;
		runMenuAction([] {});
	}
	settingsMenu.Render(*this);
}

std::string CheckpointPlugin::GetPluginName() {
	return "Freeplay Checkpoint";
}

void CheckpointPlugin::runMenuAction(std::function<void()> action) {
	gameWrapper->Execute([this, action](GameWrapper*) {
		try {
			action();
			refreshMenuState();
		} catch (const std::exception& e) {
			// For example, a file name that Windows can't convert.
			report(std::string("something went wrong: ") + e.what());
		}
	});
}

void CheckpointPlugin::refreshMenuState() {
	SettingsMenuState next;
	next.presets = getPresetFiles();
	next.currentPreset = cvarManager->getCvar("cpt_filename").getStringValue();
	next.shotCount = static_cast<int>(checkpoints.size());
	for (const char* command : {"cpt_freeze", "cpt_do_checkpoint", "cpt_prev_checkpoint", "cpt_next_checkpoint",
		"cpt_mirror_state", "cpt_copy", "cpt_paste", "cpt_freeze_ball"}) {
		SettingsMenuBinding binding;
		binding.key = cvarManager->getCvar(std::string(command) + "_key").getStringValue();
		binding.applied = isBound(binding.key, command);
		next.bindings[command] = binding;
	}
	std::lock_guard<std::mutex> lock(menuMutex);
	next.message = sharedMenuState.message;
	next.heldButton = sharedMenuState.heldButton;
	sharedMenuState = next;
}

bool CheckpointPlugin::isBound(const std::string& key, const std::string& command) {
	if (key.empty()) {
		return false;
	}
	std::stringstream commands(cvarManager->getBindStringForKey(key));
	std::string token;
	while (std::getline(commands, token, ';')) {
		if (trim(token) == command) {
			return true;
		}
	}
	return false;
}

// Logs the result of an action and shows it at the top of the menu.
void CheckpointPlugin::report(std::string message) {
	cvarManager->log("Freeplay Checkpoint: " + message);
	if (!message.empty()) {
		message[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(message[0])));
	}
	std::lock_guard<std::mutex> lock(menuMutex);
	sharedMenuState.message = message;
}

// Older versions described their menu in a file. BakkesMod would show both.
void CheckpointPlugin::removeLegacySettingsFile() {
	std::error_code ec;
	const auto path = gameWrapper->GetBakkesModPath() / "plugins" / "settings" / "checkpointplugin.set";
	if (std::filesystem::remove(path, ec)) {
		cvarManager->executeCommand("cl_settings_refreshplugins");
	}
}

SettingsMenuState CheckpointPlugin::menuState() {
	std::lock_guard<std::mutex> lock(menuMutex);
	return sharedMenuState;
}

std::string CheckpointPlugin::menuGet(const std::string& cvar) {
	auto wrapper = cvarManager->getCvar(cvar);
	return wrapper.IsNull() ? "" : wrapper.getStringValue();
}

void CheckpointPlugin::menuSet(const std::string& cvar, const std::string& value) {
	runMenuAction([this, cvar, value] {
		auto wrapper = cvarManager->getCvar(cvar);
		if (!wrapper.IsNull()) {
			wrapper.setValue(value);
		}
	});
}

void CheckpointPlugin::menuCreatePreset(const std::string& name) {
	runMenuAction([this, name] {
		cvarManager->getCvar("cpt_new_preset_name").setValue(name);
		createPreset({});
	});
}

void CheckpointPlugin::menuRenamePreset(const std::string& name) {
	runMenuAction([this, name] {
		cvarManager->getCvar("cpt_rename_preset_name").setValue(name);
		renamePreset({});
	});
}

void CheckpointPlugin::menuClonePreset() {
	runMenuAction([this] { clonePreset({}); });
}

void CheckpointPlugin::menuDeletePreset(const std::string& filename) {
	runMenuAction([this, filename] {
		// Only delete the preset that the user confirmed.
		if (cvarManager->getCvar("cpt_filename").getStringValue() != filename) {
			report("the preset changed, so nothing was deleted");
			return;
		}
		cvarManager->getCvar("cpt_allow_delete_preset").setValue("1");
		deletePreset({});
	});
}

void CheckpointPlugin::menuDeleteAllShots(const std::string& filename) {
	runMenuAction([this, filename] {
		if (cvarManager->getCvar("cpt_filename").getStringValue() != filename) {
			report("the preset changed, so nothing was deleted");
			return;
		}
		cvarManager->getCvar("cpt_allow_delete_all").setValue("1");
		deleteAllCheckpoints({});
		report("deleted all shots in this preset");
	});
}

void CheckpointPlugin::menuImportPath(const std::string& path) {
	runMenuAction([this, path] { importPresetFile(std::filesystem::u8path(path)); });
}

void CheckpointPlugin::menuBrowseImport() {
	importPreset({});
}

void CheckpointPlugin::menuUseRecommendedControls() {
	runMenuAction([this] {
		removeBindKeys({});
		resetDefaultBindKeys({});
		applyBindKeys({});
		report("the recommended controls are on");
	});
}

void CheckpointPlugin::menuApplyControls() {
	runMenuAction([this] {
		applyBindKeys({});
		report("your controls are on");
	});
}

void CheckpointPlugin::menuRemoveControls() {
	runMenuAction([this] {
		removeBindKeys({});
		report("the controls are off");
	});
}

void CheckpointPlugin::menuSetKey(const std::string& command, const std::string& key) {
	runMenuAction([this, command, key] {
		auto cvar = cvarManager->getCvar(command + "_key");
		if (cvar.IsNull()) {
			return;
		}
		removeBind(cvar.getStringValue(), command);
		cvar.setValue(key);
		addBind(key, command);
	});
}

void CheckpointPlugin::menuStartCapture() {
	std::lock_guard<std::mutex> lock(menuMutex);
	captureId++;
	sharedMenuState.heldButton.clear();
}

void CheckpointPlugin::menuPollCapture() {
	int id;
	{
		std::lock_guard<std::mutex> lock(menuMutex);
		id = captureId;
	}
	gameWrapper->Execute([this, id](GameWrapper*) {
		if (!gameWrapper->IsInFreeplay() && !gameWrapper->IsInCustomTraining()) {
			return;
		}
		const std::string button = pressedControllerButton();
		std::lock_guard<std::mutex> lock(menuMutex);
		// Ignore checks left over from an earlier capture.
		if (id == captureId && !button.empty()) {
			sharedMenuState.heldButton = button;
		}
	});
}
