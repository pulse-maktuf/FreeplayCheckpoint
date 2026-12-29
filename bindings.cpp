/*
 * Copyright (c) 2021
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "pch.h"
#include "CheckpointPlugin.h"
#include "utils/parser.h"
#include <functional>

using namespace std::placeholders;

void CheckpointPlugin::removeBindKeys(std::vector<std::string> params) {
	removeBind(cvarManager->getCvar("cpt_freeze_key").getStringValue(), "cpt_freeze");
	removeBind(cvarManager->getCvar("cpt_do_checkpoint_key").getStringValue(), "cpt_do_checkpoint");
	removeBind(cvarManager->getCvar("cpt_prev_checkpoint_key").getStringValue(), "cpt_prev_checkpoint");
	removeBind(cvarManager->getCvar("cpt_next_checkpoint_key").getStringValue(), "cpt_next_checkpoint");
	removeBind(cvarManager->getCvar("cpt_freeze_ball_key").getStringValue(), "cpt_freeze_ball");
	removeBind(cvarManager->getCvar("cpt_mirror_state_key").getStringValue(), "cpt_mirror_state");
	removeBind(cvarManager->getCvar("cpt_copy_key").getStringValue(), "cpt_copy");
	removeBind(cvarManager->getCvar("cpt_paste_key").getStringValue(), "cpt_paste");
}

void CheckpointPlugin::applyBindKeys(std::vector<std::string> params) {
	addBind(cvarManager->getCvar("cpt_freeze_key").getStringValue(), "cpt_freeze");
	addBind(cvarManager->getCvar("cpt_do_checkpoint_key").getStringValue(), "cpt_do_checkpoint");
	addBind(cvarManager->getCvar("cpt_prev_checkpoint_key").getStringValue(), "cpt_prev_checkpoint");
	addBind(cvarManager->getCvar("cpt_next_checkpoint_key").getStringValue(), "cpt_next_checkpoint");
	addBind(cvarManager->getCvar("cpt_freeze_ball_key").getStringValue(), "cpt_freeze_ball");
	addBind(cvarManager->getCvar("cpt_mirror_state_key").getStringValue(), "cpt_mirror_state");
	addBind(cvarManager->getCvar("cpt_copy_key").getStringValue(), "cpt_copy");
	addBind(cvarManager->getCvar("cpt_paste_key").getStringValue(), "cpt_paste");
}

// On a new install, so it works without opening the menu. Never touches a button that does something else.
void CheckpointPlugin::setUpFirstButtons() {
	bool all = true;
	for (const char* command : { "cpt_freeze", "cpt_do_checkpoint", "cpt_prev_checkpoint", "cpt_next_checkpoint",
			"cpt_mirror_state", "cpt_copy", "cpt_paste" }) {
		const std::string key = cvarManager->getCvar(std::string(command) + "_key").getStringValue();
		if (!boundKey(command).empty()) {
			continue; // The player already picked a button.
		}
		if (SharedKeys::Free(cvarManager->getBindStringForKey(key))) {
			addBind(key, command);
		} else {
			all = false;
		}
	}
	refreshMenuState();
	report(all ? "your buttons are set up. Go into Freeplay and try them" :
		"most of your buttons are set up. Some were in use, so pick others on the Controls tab");
}

void CheckpointPlugin::resetDefaultBindKeys(std::vector<std::string> params) {
	cvarManager->getCvar("cpt_freeze_key").setValue("XboxTypeS_RightThumbStick");
	cvarManager->getCvar("cpt_do_checkpoint_key").setValue("XboxTypeS_DPad_Down");
	cvarManager->getCvar("cpt_prev_checkpoint_key").setValue("XboxTypeS_DPad_Left");
	cvarManager->getCvar("cpt_next_checkpoint_key").setValue("XboxTypeS_DPad_Right");
	cvarManager->getCvar("cpt_freeze_ball_key").setValue("");
	cvarManager->getCvar("cpt_mirror_state_key").setValue("XboxTypeS_DPad_Up");
	cvarManager->getCvar("cpt_copy_key").setValue("C");
	cvarManager->getCvar("cpt_paste_key").setValue("V");
}

static const std::vector<std::string> KEY_LIST = {
	"XboxTypeS_A", "XboxTypeS_B", "XboxTypeS_X", "XboxTypeS_Y", "XboxTypeS_RightShoulder", "XboxTypeS_RightTrigger",
	"XboxTypeS_RightThumbStick", "XboxTypeS_LeftShoulder", "XboxTypeS_LeftTrigger", "XboxTypeS_LeftThumbStick", "XboxTypeS_Start",
	"XboxTypeS_Back", "XboxTypeS_DPad_Up", "XboxTypeS_DPad_Left", "XboxTypeS_DPad_Right", "XboxTypeS_DPad_Down" };

void CheckpointPlugin::registerBindingCVars() {
	cvarManager->registerCvar("cpt_freeze_key", "XboxTypeS_RightThumbStick", "Key to bind cpt_freeze to on cpt_apply_bindings");
	cvarManager->registerCvar("cpt_do_checkpoint_key", "XboxTypeS_DPad_Down", "Key to bind cpt_do_checkpoint to on cpt_apply_bindings");
	cvarManager->registerCvar("cpt_prev_checkpoint_key", "XboxTypeS_DPad_Left", "Key to bind cpt_prev_checkpoint to on cpt_apply_bindings");
	cvarManager->registerCvar("cpt_next_checkpoint_key", "XboxTypeS_DPad_Right", "Key to bind cpt_next_checkpoint to on cpt_apply_bindings");
	cvarManager->registerCvar("cpt_freeze_ball_key", "", "Key to bind cpt_freeze_ball to on cpt_apply_bindings");
	cvarManager->registerCvar("cpt_mirror_state_key", "XboxTypeS_DPad_Up", "Key to bind cpt_mirror_state to on cpt_apply_bindings");
	cvarManager->registerCvar("cpt_copy_key", "C", "Key to bind cpt_copy to on cpt_apply_bindings");
	cvarManager->registerCvar("cpt_paste_key", "V", "Key to bind cpt_paste to on cpt_apply_bindings");
	cvarManager->registerNotifier("cpt_remove_bindings", bind(&CheckpointPlugin::removeBindKeys, this, _1),
		"Removes the configured button bindings for the Freeplay Checkpoint Trainer plugin", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_apply_bindings", bind(&CheckpointPlugin::applyBindKeys, this, _1),
		"Applys the configured button bindings for the Freeplay Checkpoint Trainer plugin", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_reset_default_bindings", bind(&CheckpointPlugin::resetDefaultBindKeys, this, _1),
		"Resets bindings to the default values", PERMISSION_ALL);
	cvarManager->registerNotifier(SharedKeys::Command, [this](std::vector<std::string> params) {
		const auto found = params.size() == 2 ? otherCommands.find(params[1]) : otherCommands.end();
		if (found != otherCommands.end() && !(rewindMode && (trainingCheckpoints || quickMenu.open) && gameWrapper->IsInCustomTraining())) {
			cvarManager->executeCommand(std::string(found->second), true);
		}
	}, "Used by the plugin in Custom Training: runs the other commands of a button, but not while frozen", PERMISSION_ALL);
	cvarManager->registerNotifier("cpt_capture_key", bind(&CheckpointPlugin::captureBindKey, this, _1),
		"Captures currently pressed key and stores in parameter (cvar)", PERMISSION_ALL);
}


// The button that really runs this command, also if it was bound by hand. "" if there is none.
std::string CheckpointPlugin::boundKey(const std::string& command) {
	const std::string configured = cvarManager->getCvar(command + "_key").getStringValue();
	if (isBound(configured, command)) {
		return configured;
	}
	for (const auto& key : KEY_LIST) {
		if (isBound(key, command)) {
			return key;
		}
	}
	return "";
}

std::string CheckpointPlugin::pressedControllerButton() {
	for (const auto& key : KEY_LIST) {
		if (gameWrapper->IsKeyPressed(gameWrapper->GetFNameIndexByString(key))) {
			return key;
		}
	}
	return "";
}

void CheckpointPlugin::captureBindKey(std::vector<std::string> params) {
	if (params.size() != 2) {
		cvarManager->log("cpt_capture_key: error: requires exactly 1 param.");
		return;
	}
	std::string command = params.back();
	auto cvar = cvarManager->getCvar(command + "_key");
	if (cvar.IsNull()) {
		cvarManager->log("cpt_capture_key: error: unknown cvar to capture to.");
		return;
	}
	auto oldKey = cvar.getStringValue();
	removeBind(oldKey, command);
	for (auto key : KEY_LIST) {
		if (gameWrapper->IsKeyPressed(gameWrapper->GetFNameIndexByString(key))) {
			cvar.setValue(key);
			log("cpt_capture_key: " + command + " = " + key);
			break;
		}
	}
	applyBindKeys(std::vector<std::string>());
}

void CheckpointPlugin::addBind(std::string key, std::string cmd) {
	if (key.empty()) {
		return; // No button assigned to this command.
	}
	std::string old = cvarManager->getBindStringForKey(key);
	std::vector<std::string> cmds;

	for (char* token = strtok(const_cast<char*>(old.c_str()), ";");
		token != nullptr;
		token = strtok(nullptr, ";"))
	{
		auto tok = std::string(token);
		trim(tok);
		if (tok != "") {
			cmds.push_back(std::string(tok));
		}
	}
	if (std::find(cmds.begin(), cmds.end(), cmd) == cmds.end()) {
		cmds.push_back(trim(cmd));
	}
	std::stringstream s;
	std::copy(cmds.begin(), cmds.end() - 1, std::ostream_iterator<std::string>(s, ";"));
	s << cmds.back();
	cvarManager->setBind(key, s.str());
}

void CheckpointPlugin::removeBind(std::string key, std::string cmd) {
	if (key.empty()) {
		return; // No button assigned to this command.
	}
	std::string old = cvarManager->getBindStringForKey(key);
	std::vector<std::string> cmds;
	log("removing " + cmd + " from " + key);
	for (char* token = strtok(const_cast<char*>(old.c_str()), ";");
		token != nullptr;
		token = strtok(nullptr, ";"))
	{
		auto tok = std::string(token);
		trim(tok);
		if (tok != "" && tok != cmd) {
			log("pushing " + tok);
			cmds.push_back(std::string(tok));
		}
	}
	if (cmds.size() == 0) {
		cvarManager->executeCommand("unbind " + key);
		return;
	}
	std::stringstream s;
	std::copy(cmds.begin(), cmds.end() - 1, std::ostream_iterator<std::string>(s, ";"));
	s << cmds.back();
	log("setting " + key + " to " + s.str());
	cvarManager->setBind(key, s.str());
}

std::filesystem::path CheckpointPlugin::getSharedKeysFile() {
	return getPresetDirectory().parent_path() / "buttons.txt";
}

void CheckpointPlugin::saveSharedKeys() {
	std::error_code ec;
	if (otherCommands.empty()) {
		std::filesystem::remove(getSharedKeysFile(), ec);
		return;
	}
	std::ofstream out(getSharedKeysFile(), std::ios::binary | std::ios::trunc);
	out << SharedKeys::Encode(otherCommands);
}

// In a training pack, the button for the previous saved shot often also goes to
// the previous shot of the pack. From here on it only does that while driving.
void CheckpointPlugin::shareKeys() {
	keysShared = true;
	std::set<std::string> keys(KEY_LIST.begin(), KEY_LIST.end());
	for (const char* command : { "cpt_freeze", "cpt_do_checkpoint", "cpt_prev_checkpoint", "cpt_next_checkpoint",
			"cpt_freeze_ball", "cpt_mirror_state", "cpt_copy", "cpt_paste" }) {
		keys.insert(cvarManager->getCvar(std::string(command) + "_key").getStringValue());
	}
	std::map<std::string, std::string> binds;
	for (const auto& key : keys) {
		const std::string bind = key.empty() ? "" : SharedKeys::Wrap(key, cvarManager->getBindStringForKey(key), otherCommands);
		if (!bind.empty()) {
			binds[key] = bind;
		}
	}
	if (!binds.empty()) {
		saveSharedKeys(); // First, so the buttons can always be put back.
	}
	for (const auto& [key, bind] : binds) {
		cvarManager->setBind(key, bind);
	}
}

void CheckpointPlugin::unshareKeys(bool loading) {
	keysShared = false;
	if (otherCommands.empty()) {
		return;
	}
	for (auto i = otherCommands.begin(); i != otherCommands.end();) {
		const std::string now = cvarManager->getBindStringForKey(i->first);
		if (loading && now.empty()) { // The buttons may not be loaded yet. Try again when playing.
			keysShared = true;
			++i;
			continue;
		}
		const std::string bind = SharedKeys::Unwrap(i->first, now, i->second);
		if (!bind.empty()) {
			cvarManager->setBind(i->first, bind);
		}
		i = otherCommands.erase(i);
	}
	saveSharedKeys();
}
