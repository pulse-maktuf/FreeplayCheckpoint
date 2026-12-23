/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#define _CRT_SECURE_NO_WARNINGS
#include "SettingsMenu.h"
#include "ShotOrder.h"
#include "IMGUI/imgui.h"
#include "IMGUI/imgui_internal.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

std::string friendlyKey(const std::string& key) {
	static const std::map<std::string, std::string> names = {
		{"XboxTypeS_A", "A / Cross"}, {"XboxTypeS_B", "B / Circle"},
		{"XboxTypeS_X", "X / Square"}, {"XboxTypeS_Y", "Y / Triangle"},
		{"XboxTypeS_LeftShoulder", "LB / L1"}, {"XboxTypeS_RightShoulder", "RB / R1"},
		{"XboxTypeS_LeftTrigger", "LT / L2"}, {"XboxTypeS_RightTrigger", "RT / R2"},
		{"XboxTypeS_LeftThumbStick", "L3 (press left stick)"},
		{"XboxTypeS_RightThumbStick", "R3 (press right stick)"},
		{"XboxTypeS_Start", "Start / Options"}, {"XboxTypeS_Back", "Back / Share"},
		{"XboxTypeS_DPad_Up", "D-pad Up"}, {"XboxTypeS_DPad_Down", "D-pad Down"},
		{"XboxTypeS_DPad_Left", "D-pad Left"}, {"XboxTypeS_DPad_Right", "D-pad Right"},
	};
	if (key.empty()) {
		return "No button";
	}
	auto it = names.find(key);
	return it != names.end() ? it->second : key + " (keyboard)";
}

namespace {
	const ImVec4 GOOD(0.45f, 0.85f, 0.45f, 1.0f);
	const ImVec4 WARN(1.0f, 0.75f, 0.30f, 1.0f);
	const ImVec4 HEADING(0.45f, 0.75f, 1.0f, 1.0f);
	constexpr double CAPTURE_SECONDS = 10.0;

	struct Command {
		const char* command;
		const char* label;
		const char* recommended;
		const char* help;
	};

	// Keep "recommended" in step with resetDefaultBindKeys() in bindings.cpp.
	const Command COMMANDS[] = {
		{"cpt_freeze", "Freeze / rewind", "XboxTypeS_RightThumbStick",
			"Freezes the game so you can go back in time.\nDrive to carry on from the moment you picked."},
		{"cpt_do_checkpoint", "Save or load shot", "XboxTypeS_DPad_Down",
			"While frozen: saves this moment as a shot.\nWhile playing: loads your last shot.\nHold it on a saved shot to delete the shot. Press again to undo."},
		{"cpt_prev_checkpoint", "Previous shot", "XboxTypeS_DPad_Left", "Goes to the previous saved shot in this preset."},
		{"cpt_next_checkpoint", "Next shot", "XboxTypeS_DPad_Right", "Goes to the next saved shot in this preset."},
		{"cpt_mirror_state", "Mirror shot", "XboxTypeS_DPad_Up", "While frozen: flips the shot to the other side of the field."},
		{"cpt_copy", "Copy shot", "C", "Copies the shot so you can paste it to a friend."},
		{"cpt_paste", "Paste shot", "V", "Loads a shot that you copied or that a friend sent you."},
		{"cpt_freeze_ball", "Freeze only the ball", "",
			"Stops the ball while you can still drive.\nNo button is set for this by default."},
	};

	// Name the game uses for the keyboard key pressed this frame, or "".
	std::string pressedKeyboardKey() {
		static const char* digits[] = {"Zero", "One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine"};
		for (int key = 'A'; key <= 'Z'; key++) {
			if (ImGui::IsKeyPressed(key, false)) {
				return std::string(1, static_cast<char>(key));
			}
		}
		for (int i = 0; i < 10; i++) {
			if (ImGui::IsKeyPressed('0' + i, false)) {
				return digits[i];
			}
		}
		return "";
	}

	std::string presetLabel(const std::string& filename) {
		const std::string extension = ".data";
		if (filename.size() > extension.size() &&
			filename.compare(filename.size() - extension.size(), extension.size(), extension) == 0) {
			return filename.substr(0, filename.size() - extension.size());
		}
		return filename;
	}

	std::string trimmed(const std::string& s, const char* chars) {
		const auto first = s.find_first_not_of(chars);
		if (first == std::string::npos) {
			return "";
		}
		return s.substr(first, s.find_last_not_of(chars) - first + 1);
	}

	void heading(const char* text) {
		ImGui::Spacing();
		ImGui::Spacing();
		ImGui::TextColored(HEADING, "%s", text);
		ImGui::Separator();
		ImGui::Spacing();
	}

	void tooltip(const char* text) {
		if (text != nullptr && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 28.0f);
			ImGui::TextUnformatted(text);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	void helpMarker(const char* text) {
		ImGui::SameLine();
		ImGui::TextDisabled("(?)");
		tooltip(text);
	}

	void beginDisabled(bool disabled) {
		ImGui::PushItemFlag(ImGuiItemFlags_Disabled, disabled);
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (disabled ? 0.45f : 1.0f));
	}

	void endDisabled() {
		ImGui::PopStyleVar();
		ImGui::PopItemFlag();
	}

	// Returns true when the user confirms.
	bool confirmPopup(const char* id, const std::string& text, const char* confirmLabel) {
		bool confirmed = false;
		if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
			ImGui::TextUnformatted(text.c_str());
			ImGui::PopTextWrapPos();
			ImGui::Spacing();
			if (ImGui::Button(confirmLabel)) {
				confirmed = true;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel")) {
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		return confirmed;
	}

	// Returns true when the user submits a name that is not empty.
	bool namePopup(const char* id, const char* text, char* buffer, size_t size, const char* submitLabel, bool allowEmpty = false) {
		bool submitted = false;
		if (ImGui::BeginPopupModal(id, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::TextUnformatted(text);
			if (ImGui::IsWindowAppearing()) {
				ImGui::SetKeyboardFocusHere();
			}
			ImGui::SetNextItemWidth(ImGui::GetFontSize() * 20.0f);
			const bool enter = ImGui::InputText("##name", buffer, size, ImGuiInputTextFlags_EnterReturnsTrue);
			const bool valid = allowEmpty || !trimmed(buffer, " \t").empty();
			beginDisabled(!valid);
			const bool clicked = ImGui::Button(submitLabel);
			endDisabled();
			if (valid && (enter || clicked)) {
				submitted = true;
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("Cancel")) {
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndPopup();
		}
		return submitted;
	}

	int toInt(const std::string& s) {
		return static_cast<int>(std::strtof(s.c_str(), nullptr));
	}
}

void SettingsMenu::checkbox(SettingsMenuHost& host, const char* label, const char* cvar, const char* help) {
	bool value = toInt(host.menuGet(cvar)) != 0;
	if (ImGui::Checkbox(label, &value)) {
		host.menuSet(cvar, value ? "1" : "0");
	}
	helpMarker(help);
}

// Applied on release: some settings clear the rewind history when they change.
void SettingsMenu::slider(SettingsMenuHost& host, const char* label, const char* cvar,
	int min, int max, const char* format, const char* help, bool offWhenZero) {
	int value = activeSlider == cvar ? static_cast<int>(sliderValue[0]) : toInt(host.menuGet(cvar));
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15.0f);
	const bool changed = ImGui::SliderInt(label, &value, min, max, min == 0 && value == 0 && offWhenZero ? "Off" : format);
	if (changed) {
		activeSlider = cvar;
		sliderValue[0] = static_cast<float>(std::min(std::max(value, min), max));
	}
	if (activeSlider == cvar && !ImGui::IsItemActive()) {
		host.menuSet(cvar, std::to_string(static_cast<int>(sliderValue[0])));
		activeSlider.clear();
	}
	helpMarker(help);
}

// The value is a single number or "(from, to)", which picks a random number
// in between each time.
void SettingsMenu::rangeSlider(SettingsMenuHost& host, const char* label, const char* cvar, float max, const char* help) {
	float values[2] = {0, 0};
	if (activeSlider == cvar) {
		values[0] = sliderValue[0];
		values[1] = sliderValue[1];
	} else {
		const std::string text = host.menuGet(cvar);
		if (std::sscanf(text.c_str(), " ( %f , %f )", &values[0], &values[1]) != 2) {
			values[0] = values[1] = std::strtof(text.c_str(), nullptr);
		}
	}
	ImGui::PushID(cvar);
	ImGui::BeginGroup();
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15.0f);
	const bool changed = ImGui::SliderFloat2(label, values, 0.0f, max, "%.1f");
	ImGui::EndGroup();
	ImGui::PopID();
	if (changed) {
		activeSlider = cvar;
		sliderValue[0] = std::min(std::max(values[0], 0.0f), max);
		sliderValue[1] = std::min(std::max(values[1], 0.0f), max);
	}
	if (activeSlider == cvar && !ImGui::IsItemActive()) {
		char text[64];
		std::snprintf(text, sizeof(text), "(%.6f, %.6f)",
			std::min(sliderValue[0], sliderValue[1]), std::max(sliderValue[0], sliderValue[1]));
		host.menuSet(cvar, text);
		activeSlider.clear();
	}
	helpMarker(help);
}

void SettingsMenu::presetPicker(SettingsMenuHost& host) {
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 24.0f);
	if (ImGui::BeginCombo("##preset", presetLabel(state.currentPreset).c_str(), ImGuiComboFlags_HeightLarge)) {
		for (size_t i = 0; i < state.presets.size(); i++) {
			const bool selected = state.presets[i] == state.currentPreset;
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Selectable(presetLabel(state.presets[i]).c_str(), selected) && !selected) {
				host.menuSet("cpt_filename", state.presets[i]);
			}
			if (selected) {
				ImGui::SetItemDefaultFocus();
			}
			ImGui::PopID();
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	ImGui::Text(state.shotCount == 1 ? "%d shot" : "%d shots", state.shotCount);
}

// Favorites are kept as file names separated by '|'.
static std::vector<std::string> splitFavorites(const std::string& list) {
	std::vector<std::string> names;
	size_t start = 0;
	while (start <= list.size()) {
		const size_t end = std::min(list.find('|', start), list.size());
		if (end > start) {
			names.push_back(list.substr(start, end - start));
		}
		start = end + 1;
	}
	return names;
}

static bool containsText(const std::string& text, const std::string& search) {
	auto same = [](char a, char b) {
		return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
	};
	return std::search(text.begin(), text.end(), search.begin(), search.end(), same) != text.end();
}

void SettingsMenu::presetList(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	ImGui::SetNextItemWidth(font * 20.0f);
	ImGui::InputTextWithHint("##search", "Search your presets", presetSearch, sizeof(presetSearch));
	ImGui::SameLine();
	ImGui::TextDisabled("Click a preset to use it. Click its * to keep it at the top.");

	std::vector<std::string> favorites = splitFavorites(host.menuGet("cpt_favorites"));
	auto isFavorite = [&favorites](const std::string& preset) {
		return std::find(favorites.begin(), favorites.end(), preset) != favorites.end();
	};
	std::vector<size_t> rows;
	for (size_t i = 0; i < state.presets.size(); i++) {
		if (containsText(presetLabel(state.presets[i]), trimmed(presetSearch, " "))) {
			rows.push_back(i);
		}
	}
	std::stable_partition(rows.begin(), rows.end(), [&](size_t i) { return isFavorite(state.presets[i]); });

	ImGui::BeginChild("presets", ImVec2(0, font * 17.0f), true);
	for (size_t i : rows) {
		const auto& preset = state.presets[i];
		const bool favorite = isFavorite(preset);
		ImGui::PushID(preset.c_str());
		ImGui::PushStyleColor(ImGuiCol_Text, favorite ? WARN : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		if (ImGui::Selectable("*", false, 0, ImVec2(font, 0))) {
			if (favorite) {
				favorites.erase(std::find(favorites.begin(), favorites.end(), preset));
			} else {
				favorites.push_back(preset);
			}
			std::string list;
			for (const auto& name : favorites) {
				list += (list.empty() ? "" : "|") + name;
			}
			host.menuSet("cpt_favorites", list);
		}
		ImGui::PopStyleColor();
		tooltip(favorite ? "Remove from favorites" : "Keep this preset at the top");
		ImGui::SameLine(font * 2.0f);
		const bool current = preset == state.currentPreset;
		if (ImGui::Selectable(presetLabel(preset).c_str(), current, 0, ImVec2(font * 34.0f, 0)) && !current) {
			host.menuSet("cpt_filename", preset);
		}
		ImGui::SameLine(font * 38.0f);
		const int shots = current ? state.shotCount : i < state.presetShots.size() ? state.presetShots[i] : 0;
		ImGui::TextDisabled(shots == 1 ? "%d shot" : "%d shots", shots);
		if (current) {
			ImGui::SameLine(font * 45.0f);
			ImGui::TextColored(GOOD, "In use");
		}
		ImGui::PopID();
	}
	if (rows.empty()) {
		ImGui::TextDisabled("No preset has that in its name.");
	}
	ImGui::EndChild();
}

void SettingsMenu::presetButtons(SettingsMenuHost& host) {
	if (ImGui::Button("Rename")) {
		std::snprintf(renameName, sizeof(renameName), "%s", presetLabel(state.currentPreset).c_str());
		ImGui::OpenPopup("Rename preset");
	}
	ImGui::SameLine();
	if (ImGui::Button("Duplicate")) {
		host.menuClonePreset();
	}
	tooltip("Makes a copy, so you can change it and keep the original.");
	ImGui::SameLine();
	beginDisabled(state.shotCount == 0);
	if (ImGui::Button("Copy all shots to...")) {
		ImGui::OpenPopup("merge");
	}
	endDisabled();
	tooltip("Combines presets: adds these shots to another one. Nothing is removed here.");
	ImGui::SameLine();
	if (ImGui::Button("Share")) {
		host.menuExport(false);
	}
	tooltip("Saves this preset as one file that you can send to a friend. They add it with Import.");
	ImGui::SameLine();
	const bool onlyPreset = state.presets.size() <= 1;
	beginDisabled(onlyPreset);
	if (ImGui::Button("Delete preset")) {
		confirmTarget = state.currentPreset;
		ImGui::OpenPopup("Delete preset?");
	}
	endDisabled();
	tooltip(onlyPreset ? "You need at least one preset, so this one can't be deleted." : nullptr);

	if (namePopup("Rename preset", "New name:", renameName, sizeof(renameName), "Save name")) {
		host.menuRenamePreset(renameName);
	}
	if (confirmPopup("Delete preset?", "Delete \"" + presetLabel(confirmTarget) +
		"\" and every shot in it? A backup is kept, so you can bring it back with Backups.", "Delete it")) {
		host.menuDeletePreset(confirmTarget);
	}
	if (ImGui::BeginPopup("merge")) {
		ImGui::TextDisabled("Add these shots to which preset?");
		for (const auto& preset : state.presets) {
			if (preset != state.currentPreset && ImGui::Selectable(presetLabel(preset).c_str())) {
				ShotSelection all;
				all.revision = state.shotsRevision;
				for (int i = 0; i < state.shotCount; i++) {
					all.shots.push_back(static_cast<size_t>(i));
				}
				host.menuSendShots(all, preset, true);
			}
		}
		if (onlyPreset) {
			ImGui::TextUnformatted("Make another preset first.");
		}
		ImGui::EndPopup();
	}
}

void SettingsMenu::backupsPopup(SettingsMenuHost& host) {
	if (!ImGui::BeginPopupModal("Backups", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	const float font = ImGui::GetFontSize();
	ImGui::TextUnformatted("Made automatically before your presets change. The last 5 of each are kept.");
	ImGui::TextUnformatted("Restoring adds the backup as its own preset. Nothing gets replaced.");
	ImGui::Spacing();
	ImGui::BeginChild("backups", ImVec2(font * 46.0f, font * 16.0f), true);
	if (!state.backups) {
		ImGui::TextDisabled("Looking for backups...");
	} else if (state.backups->empty()) {
		ImGui::TextDisabled("No backups yet. The first one is made when you change a preset.");
	} else {
		for (const auto& backup : *state.backups) {
			ImGui::PushID(backup.file.c_str());
			if (ImGui::Button("Restore")) {
				host.menuRestoreBackup(backup.file);
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			ImGui::Text("%s", backup.when.c_str());
			ImGui::SameLine(font * 15.0f);
			ImGui::TextDisabled(backup.shots == 1 ? "%d shot" : "%d shots", backup.shots);
			ImGui::SameLine(font * 21.0f);
			ImGui::TextUnformatted(backup.preset.c_str());
			ImGui::PopID();
		}
	}
	ImGui::EndChild();
	if (ImGui::Button("Close")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void SettingsMenu::presetsTab(SettingsMenuHost& host) {
	heading("Your presets");
	ImGui::TextWrapped("A preset is a collection of saved shots, for example one for air dribbles and one for flicks.");
	presetList(host);
	ImGui::Spacing();
	if (ImGui::Button("New preset")) {
		newName[0] = '\0';
		ImGui::OpenPopup("Name your preset");
	}
	tooltip("Makes an empty preset.");
	ImGui::SameLine();
	if (ImGui::Button("Import...")) {
		importPath[0] = '\0';
		ImGui::OpenPopup("Import preset");
	}
	tooltip("Adds presets that you downloaded or that a friend sent you.");
	ImGui::SameLine();
	if (ImGui::Button("Backups...")) {
		host.menuListBackups();
		ImGui::OpenPopup("Backups");
	}
	tooltip("Brings back a deleted preset or an older version of one.");
	ImGui::SameLine();
	if (ImGui::Button("Save all to one file")) {
		host.menuExport(true);
	}
	tooltip("Puts every preset in one file, for moving to another PC or keeping somewhere safe.");

	heading(("Change \"" + presetLabel(state.currentPreset) + "\"").c_str());
	presetButtons(host);

	if (namePopup("Name your preset", "Name for the new preset:", newName, sizeof(newName), "Create")) {
		host.menuCreatePreset(newName);
	}
	backupsPopup(host);
	if (ImGui::BeginPopupModal("Import preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		ImGui::TextUnformatted("Paste where the files are on your PC. You can paste several, or a folder:");
		ImGui::SetNextItemWidth(ImGui::GetFontSize() * 30.0f);
		ImGui::InputTextWithHint("##path", "C:\\Users\\you\\Downloads\\shots.data", importPath, sizeof(importPath));
		ImGui::TextDisabled("Tip: in Windows, select the files, hold Shift, right-click and choose \"Copy as path\".");
		ImGui::Spacing();
		const std::string path = trimmed(importPath, " \t\r\n");
		beginDisabled(path.empty());
		if (ImGui::Button("Import")) {
			host.menuImportPath(path);
			ImGui::CloseCurrentPopup();
		}
		endDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Browse folders instead")) {
			host.menuBrowseImport();
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

void SettingsMenu::setupControlsButton(SettingsMenuHost& host) {
	bool ready = true;
	bool customized = false;
	for (const auto& c : COMMANDS) {
		const auto& binding = state.bindings[c.command];
		customized |= binding.key != c.recommended;
		ready &= binding.key.empty() || binding.applied;
	}
	if (ready && !customized) {
		ImGui::TextColored(GOOD, "Your controls are set up.");
	} else if (ready) {
		ImGui::TextColored(GOOD, "Your controls are set up with your own buttons.");
	} else {
		ImGui::TextColored(WARN, "Some controls aren't working yet. Click the button below to set them up.");
	}
	const ImVec2 size(ImGui::GetFontSize() * 24.0f, ImGui::GetFontSize() * 2.4f);
	if (ImGui::Button("USE RECOMMENDED CONTROLS", size)) {
		if (customized) {
			ImGui::OpenPopup("Replace your buttons?");
		} else {
			host.menuUseRecommendedControls();
		}
	}
	if (customized && !ready) {
		if (ImGui::Button("Turn on my own buttons", ImVec2(size.x, 0))) {
			host.menuApplyControls();
		}
	}
	if (confirmPopup("Replace your buttons?",
		"This replaces the buttons you chose for this plugin with the recommended ones.", "Replace them")) {
		host.menuUseRecommendedControls();
	}
}

void SettingsMenu::startTab(SettingsMenuHost& host) {
	heading("How it works");
	const std::string freeze = friendlyKey(state.bindings["cpt_freeze"].key);
	const std::string save = friendlyKey(state.bindings["cpt_do_checkpoint"].key);
	auto step = [](const char* number, const std::string& text) {
		ImGui::TextColored(HEADING, "%s", number);
		ImGui::SameLine(ImGui::GetFontSize() * 2.0f);
		ImGui::TextWrapped("%s", text.c_str());
	};
	step("1", "In Freeplay, press " + freeze + " to freeze. Steer left to go back in time.");
	step("2", "Press " + save + " to save that moment as a shot.");
	step("3", "Drive to play it. Press " + save + " to try again.");

	heading("Set up your controls");
	setupControlsButton(host);
	if (ImGui::TreeNode("See all buttons")) {
		const float column = ImGui::GetFontSize() * 16.0f;
		auto row = [column](const std::string& key, const char* label, const char* help) {
			ImGui::TextUnformatted(key.c_str());
			ImGui::SameLine(column);
			ImGui::TextUnformatted(label);
			if (help != nullptr) {
				helpMarker(help);
			}
		};
		for (const auto& c : COMMANDS) {
			const auto& binding = state.bindings[c.command];
			if (binding.key.empty()) {
				continue;
			}
			row(friendlyKey(binding.key), c.label, c.help);
			if (&c == &COMMANDS[0]) {
				row("Steer left / right", "Move through time while frozen", nullptr);
			}
		}
		ImGui::TreePop();
	}

	heading("Pick what to practice");
	presetPicker(host);
	ImGui::TextDisabled("Make, share and restore presets on the Presets tab.");

	heading("Popular settings");
	checkbox(host, "Show boost while rewinding", "cpt_show_boost",
		"Shows your boost flame at the moments you were boosting.");
	checkbox(host, "Refill boost pads when loading a shot", "cpt_respawn_boost_on_checkpoint",
		"Brings back every boost pad on the field each time you load a shot. Freeplay only.");
	checkbox(host, "Use saved shots in Custom Training", "cpt_training_checkpoints",
		"Lets you save and load your own shots while playing a training pack.");
}

// Keeps the ticks in place after our own changes; any other change clears them.
void SettingsMenu::updateSelection() {
	const size_t count = state.shots ? state.shots->size() : 0;
	if (selectedRevision == state.shotsRevision && selected.size() == count) {
		return;
	}
	if (state.shotsRevision == expectedRevision && expectedSelection.size() == count) {
		selected = expectedSelection;
	} else {
		selected.assign(count, false);
	}
	selectedRevision = state.shotsRevision;
	expectedRevision = -1;
	lastClicked = 0;
	boostRow = -1;
	boostSent = false;
	changeSent = -10.0;
}

void SettingsMenu::shotsTab(SettingsMenuHost& host) {
	updateSelection();
	heading("Preset");
	presetPicker(host);

	heading("Organize your shots");
	if (selected.empty()) {
		ImGui::TextWrapped("This preset has no shots yet. Freeze in Freeplay and press the save button to add one.");
	}

	ShotSelection selection;
	selection.revision = state.shotsRevision;
	bool anyLocked = false;
	bool allLocked = true;
	for (size_t i = 0; i < selected.size(); i++) {
		if (selected[i]) {
			selection.shots.push_back(i);
			anyLocked |= (*state.shots)[i].locked;
			allLocked &= (*state.shots)[i].locked;
		}
	}
	const bool none = selection.shots.empty();
	const bool busy = ImGui::GetTime() - changeSent < 1.0; // Wait for the list to change.
	// The plugin saves once per change, so the next revision is ours.
	auto expect = [this](std::vector<bool> after) {
		expectedSelection = std::move(after);
		expectedRevision = state.shotsRevision + 1;
		changeSent = ImGui::GetTime();
	};

	beginDisabled(selected.empty());
	if (ImGui::Button("Select all")) {
		selected.assign(selected.size(), true);
	}
	endDisabled();
	ImGui::SameLine();
	beginDisabled(none);
	if (ImGui::Button("Clear")) {
		selected.assign(selected.size(), false);
	}
	endDisabled();
	ImGui::SameLine();
	ImGui::TextDisabled("%d selected. Hold Shift to tick a whole range.", static_cast<int>(selection.shots.size()));

	beginDisabled(selection.shots.size() != 1);
	if (ImGui::Button("Name")) {
		std::snprintf(shotName, sizeof(shotName), "%s", (*state.shots)[selection.shots.front()].name.c_str());
		ImGui::OpenPopup("Name this shot");
	}
	endDisabled();
	tooltip(selection.shots.size() != 1 ? "Tick one shot to name it." : "Give it a name, like \"Double tap left\".");
	if (namePopup("Name this shot", "Name, or leave it empty for none:", shotName, sizeof(shotName), "Save name", true)) {
		host.menuRenameShot(selection, shotName);
	}
	ImGui::SameLine();
	beginDisabled(none || busy);
	for (const bool up : {true, false}) {
		if (ImGui::Button(up ? "Move up" : "Move down")) {
			host.menuMoveShots(selection, up);
			expect(ShotOrder::Pick(selected, ShotOrder::Moved(selected, up)));
		}
		ImGui::SameLine();
	}
	if (ImGui::Button(!none && allLocked ? "Unlock" : "Lock")) {
		host.menuLockShots(selection, !allLocked);
		expect(selected);
	}
	tooltip("Locked shots can't be deleted by holding the save button or from this list.");
	ImGui::SameLine();
	if (ImGui::Button("Copy to...")) {
		ImGui::OpenPopup("copy");
	}
	ImGui::SameLine();
	if (ImGui::Button("Move to...")) {
		ImGui::OpenPopup("move");
	}
	ImGui::SameLine();
	endDisabled();
	beginDisabled(none || busy || allLocked);
	if (ImGui::Button("Delete")) {
		if (selection.shots.size() > 1) {
			ImGui::OpenPopup("Delete shots?");
		} else {
			host.menuDeleteShots(selection);
			changeSent = ImGui::GetTime();
		}
	}
	endDisabled();
	tooltip(!none && allLocked ? "Unlock the shot first." : nullptr);
	ImGui::SameLine();
	beginDisabled(!state.canUndoDelete || busy);
	if (ImGui::Button("Undo delete")) {
		host.menuUndoDeleteShots();
		changeSent = ImGui::GetTime();
	}
	endDisabled();
	tooltip("Brings back the shots you just deleted, in their old places.\nWorks until you change the list again or close the game.");

	for (const bool keep : {true, false}) {
		if (ImGui::BeginPopup(keep ? "copy" : "move")) {
			ImGui::TextDisabled(keep ? "Copy to which preset?" : "Move to which preset?");
			int others = 0;
			for (size_t i = 0; i < state.presets.size(); i++) {
				if (state.presets[i] == state.currentPreset) {
					continue;
				}
				others++;
				ImGui::PushID(static_cast<int>(i));
				if (ImGui::Selectable(presetLabel(state.presets[i]).c_str())) {
					host.menuSendShots(selection, state.presets[i], keep);
					if (!keep) {
						changeSent = ImGui::GetTime();
					}
				}
				ImGui::PopID();
			}
			if (others == 0) {
				ImGui::TextUnformatted("Make another preset first, on the Presets tab.");
			}
			ImGui::EndPopup();
		}
	}
	if (confirmPopup("Delete shots?", "Delete " + std::to_string(selection.shots.size()) + " selected shots?" +
		(anyLocked ? " Locked ones are kept." : "") + " You can bring them back with Undo delete until you change the list again.",
		"Delete them")) {
		host.menuDeleteShots(selection);
		changeSent = ImGui::GetTime();
	}

	const float font = ImGui::GetFontSize();
	ImGui::BeginChild("shots", ImVec2(0, font * 22.0f), true);
	const float widths[] = {font * 7.0f, font * 13.0f, font * 6.5f, font * 8.5f, font * 6.0f, font * 4.5f, font * 4.5f};
	const bool scores = toInt(host.menuGet("cpt_track_goals")) != 0 || toInt(host.menuGet("cpt_practice_mode")) == 3;
	auto cell = [&widths](int column) {
		float x = 0;
		for (int i = 0; i < column; i++) {
			x += widths[i];
		}
		ImGui::SameLine(x + ImGui::GetStyle().WindowPadding.x);
	};
	ImGui::TextDisabled("Shot");
	cell(1); ImGui::TextDisabled("Name or ball");
	cell(2); ImGui::TextDisabled("Ball speed");
	cell(3); ImGui::TextDisabled("Boost");
	helpMarker("How much boost you start the shot with. Drag, or hold Ctrl and click to type a number.\n"
		"Only matters if boost is limited in Freeplay. With unlimited boost you never run out.");
	cell(4); ImGui::TextDisabled("Flip");
	helpMarker("On: you start the shot with a flip, like after a flip reset, with no time limit.\n"
		"Off: you start without one. You still get it back by touching the ground or the ball with all four wheels.\n"
		"A time next to it means you had already jumped when you saved the shot, so the flip runs out after that long.\n"
		"Turn it off and on again to remove the time limit.");
	if (scores) {
		cell(5);
		ImGui::TextDisabled("Goals");
		tooltip("Goals out of tries.");
	}
	ImGui::Separator();
	bool boostRowVisible = false;
	ImGuiListClipper clipper(static_cast<int>(selected.size())); // Only visible rows cost anything.
	while (clipper.Step()) {
		for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
			const size_t i = static_cast<size_t>(row);
			const auto& shot = (*state.shots)[i];
			ImGui::PushID(row);
			bool ticked = selected[i];
			if (ImGui::Checkbox(("Shot " + std::to_string(row + 1)).c_str(), &ticked)) {
				const size_t from = ImGui::GetIO().KeyShift ? std::min(lastClicked, i) : i;
				const size_t to = ImGui::GetIO().KeyShift ? std::max(lastClicked, i) : i;
				for (size_t k = from; k <= to; k++) {
					selected[k] = ticked;
				}
				lastClicked = i;
			}
			cell(1);
			if (shot.name.empty()) {
				ImGui::TextDisabled("%s", shot.ball.c_str());
			} else {
				const ImVec2 at = ImGui::GetCursorScreenPos(); // Long names must not run into the next column.
				ImGui::PushClipRect(at, ImVec2(at.x + widths[1] - font * 0.5f, at.y + ImGui::GetFrameHeight()), true);
				ImGui::TextUnformatted(shot.name.c_str());
				ImGui::PopClipRect();
				tooltip((shot.name + "\n" + shot.ball).c_str());
			}
			cell(2); ImGui::Text("%d km/h", shot.ballSpeed);
			cell(3);
			ImGui::PushItemFlag(ImGuiItemFlags_Disabled, busy);
			int boost = boostRow == row ? boostValue : shot.boost;
			ImGui::SetNextItemWidth(widths[3] - font);
			if (ImGui::SliderInt("##boost", &boost, 0, 100)) {
				boostRow = row;
				boostValue = std::min(std::max(boost, 0), 100);
			}
			if (boostRow == row) {
				boostRowVisible = true;
				if (!ImGui::IsItemActive() && !boostSent) { // Save once, on release.
					if (boostValue != shot.boost) {
						host.menuSetShotBoost({state.shotsRevision, {i}}, boostValue);
						expect(selected);
						boostSent = true;
					} else {
						boostRow = -1;
					}
				}
			}
			cell(4);
			bool flip = shot.flip;
			if (ImGui::Checkbox("##flip", &flip)) {
				host.menuSetShotFlip({state.shotsRevision, {i}}, flip);
				expect(selected);
			}
			ImGui::PopItemFlag();
			if (shot.flip && shot.flipSeconds >= 0) {
				ImGui::SameLine();
				ImGui::TextDisabled("%.1f s", shot.flipSeconds);
			}
			if (scores && shot.tries > 0) {
				cell(5);
				ImGui::Text("%d/%d", shot.goals, shot.tries);
			}
			cell(6);
			if (ImGui::Button("Go to")) {
				host.menuGoToShot({state.shotsRevision, {i}});
			}
			cell(7);
			if (row == state.shotOnScreen) {
				ImGui::TextColored(GOOD, shot.locked ? "On screen, locked" : "On screen");
			} else {
				ImGui::TextDisabled(shot.locked ? "Locked" : "");
			}
			ImGui::PopID();
		}
	}
	if (!boostRowVisible || (boostSent && !busy && ImGui::GetTime() - changeSent >= 1.0)) {
		boostRow = -1; // Scrolled away, or the change was refused.
		boostSent = false;
	}
	ImGui::EndChild();
}

void SettingsMenu::updateCapture(SettingsMenuHost& host) {
	if (capturing.empty()) {
		return;
	}
	std::string key = pressedKeyboardKey();
	if (key.empty()) {
		key = state.heldButton;
	}
	if (!key.empty()) {
		host.menuSetKey(capturing, key);
		capturing.clear();
	} else if (ImGui::GetTime() - captureStarted > CAPTURE_SECONDS) {
		capturing.clear();
	} else {
		host.menuPollCapture();
	}
}

void SettingsMenu::bindingRow(SettingsMenuHost& host, const char* command, const char* label, const char* help) {
	const auto binding = state.bindings[command];
	const float font = ImGui::GetFontSize();
	ImGui::PushID(command);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(label);
	helpMarker(help);
	ImGui::SameLine(font * 14.0f);
	if (capturing == command) {
		ImGui::TextColored(WARN, "Press a button... %d",
			static_cast<int>(CAPTURE_SECONDS - (ImGui::GetTime() - captureStarted)) + 1);
	} else {
		ImGui::TextUnformatted(friendlyKey(binding.key).c_str());
	}
	ImGui::SameLine(font * 27.0f);
	if (capturing == command) {
		if (ImGui::Button("Cancel")) {
			capturing.clear();
		}
	} else {
		if (ImGui::Button("Change")) {
			capturing = command;
			captureStarted = ImGui::GetTime();
			state.heldButton.clear();
			host.menuStartCapture();
		}
		if (!binding.key.empty()) {
			ImGui::SameLine();
			if (ImGui::Button("Remove")) {
				host.menuSetKey(command, "");
			}
			std::string note = binding.applied ? "" : "Not on yet";
			for (const auto& other : COMMANDS) {
				if (command != std::string(other.command) && state.bindings[other.command].key == binding.key) {
					note = std::string("Same button as ") + other.label;
				}
			}
			if (!note.empty()) {
				ImGui::SameLine();
				ImGui::TextColored(WARN, "%s", note.c_str());
			}
		}
	}
	ImGui::PopID();
}

void SettingsMenu::controlsTab(SettingsMenuHost& host) {
	heading("Setup");
	setupControlsButton(host);

	heading("Change a button");
	ImGui::TextWrapped("Go into Freeplay, click Change, then press the controller button or keyboard key you want.");
	ImGui::Spacing();
	updateCapture(host);
	for (const auto& c : COMMANDS) {
		bindingRow(host, c.command, c.label, c.help);
	}
	ImGui::Spacing();
	if (ImGui::Button("Remove all buttons")) {
		ImGui::OpenPopup("Remove all buttons?");
	}
	tooltip("Do this before you uninstall the plugin.");
	if (confirmPopup("Remove all buttons?",
		"Your buttons will stop controlling this plugin until you set them up again.", "Remove them")) {
		host.menuRemoveControls();
	}

	heading("When the buttons work");
	static const char* IGNORE_CVARS[] = {"cpt_ignore_prev", "cpt_ignore_next", "cpt_ignore_freeze_ball"};
	bool onlyFrozen = true;
	for (const char* cvar : IGNORE_CVARS) {
		onlyFrozen &= toInt(host.menuGet(cvar)) != 0;
	}
	if (ImGui::Checkbox("Previous, next and freeze ball only work while frozen", &onlyFrozen)) {
		for (const char* cvar : IGNORE_CVARS) {
			host.menuSet(cvar, onlyFrozen ? "1" : "0");
		}
	}
	helpMarker("Recommended. Stops these buttons from interrupting you while you are driving.");
	checkbox(host, "Never delete a shot with the save button", "cpt_disable_delete_on_dpad_down",
		"Normally, holding the save button for half a second on a saved shot deletes it.");
	checkbox(host, "Turn off in Custom Training", "cpt_disable_training", "The plugin's buttons do nothing in training packs.");
	checkbox(host, "Turn off in workshop maps", "cpt_disable_workshop", "The plugin's buttons do nothing in workshop maps.");
}

// Returns the option the user picked, or -1.
int SettingsMenu::combo(const char* label, const std::vector<const char*>& options, int current, const char* help) {
	int picked = -1;
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15.0f);
	if (ImGui::BeginCombo(label, options[static_cast<size_t>(current)])) {
		for (size_t i = 0; i < options.size(); i++) {
			const bool selected = static_cast<int>(i) == current;
			if (ImGui::Selectable(options[i], selected) && !selected) {
				picked = static_cast<int>(i);
			}
		}
		ImGui::EndCombo();
	}
	helpMarker(help);
	return picked;
}

// One choice that sets all the variation settings. Zero in cpt_variance_tot
// turns everything off, and it limits the sum of all the changes.
void SettingsMenu::variationSection(SettingsMenuHost& host) {
	struct Level {
		int ballDirection, ballSpeed, carDirection, carSpeed;
	};
	static const Level levels[] = {{2, 4, 1, 3}, {4, 8, 2, 6}, {8, 15, 4, 10}};
	static const char* names[] = {"cpt_variance_ball_dir", "cpt_variance_ball_spd", "cpt_variance_car_dir", "cpt_variance_car_spd"};
	enum { Off, Small, Medium, Large, Custom };

	auto apply = [&host](const Level& level) {
		const int values[] = {level.ballDirection, level.ballSpeed, level.carDirection, level.carSpeed};
		for (int i = 0; i < 4; i++) {
			host.menuSet(names[i], std::to_string(values[i]));
		}
		host.menuSet("cpt_variance_ball_rot", "0");
		host.menuSet("cpt_variance_car_rot", "0");
	};
	int values[4];
	bool any = false;
	for (int i = 0; i < 4; i++) {
		values[i] = toInt(host.menuGet(names[i]));
		any |= values[i] != 0;
	}
	bool spin = false;
	for (const char* cvar : {"cpt_variance_ball_rot", "cpt_variance_car_rot"}) {
		const std::string text = host.menuGet(cvar);
		spin |= text.find_first_of("123456789") != std::string::npos;
	}
	const int total = toInt(host.menuGet("cpt_variance_tot"));
	int current = Custom;
	if (total == 0) {
		current = Off;
	} else if (!customVariation && !spin && total == 50) {
		for (int i = 0; i < 3; i++) {
			const Level& l = levels[i];
			if (values[0] == l.ballDirection && values[1] == l.ballSpeed && values[2] == l.carDirection && values[3] == l.carSpeed) {
				current = Small + i;
			}
		}
	}
	const int picked = combo("Change each try", {"Off", "Small", "Medium", "Large", "Custom"}, current,
		"Changes the direction and speed of the ball and your car a little every time,\nso you learn the shot and not just one exact hit.");
	if (picked >= 0) {
		customVariation = picked == Custom;
		if (picked == Custom ? !any && !spin : picked != Off) {
			apply(levels[picked == Custom ? 0 : picked - Small]);
		}
		host.menuSet("cpt_variance_tot", picked == Off ? "0" : "50");
	}
	if (current != Custom) {
		return;
	}
	ImGui::Indent();
	slider(host, "Ball direction", "cpt_variance_ball_dir", 0, 30, "%d degrees", "How far the ball's direction can change.");
	slider(host, "Ball speed", "cpt_variance_ball_spd", 0, 50, "%d%%", "How much faster or slower the ball can be.");
	rangeSlider(host, "Ball spin (from, to)", "cpt_variance_ball_rot", 10.0f, "Adds a random spin between these two strengths.");
	slider(host, "Car direction", "cpt_variance_car_dir", 0, 30, "%d degrees", "How far your car's direction can change.");
	slider(host, "Car speed", "cpt_variance_car_spd", 0, 50, "%d%%", "How much faster or slower your car can be.");
	rangeSlider(host, "Car spin (from, to)", "cpt_variance_car_rot", 10.0f, "Adds a random spin between these two strengths.");
	slider(host, "Limit for everything together", "cpt_variance_tot", 1, 50, "%d", "If the changes above add up to more than this, they are all made smaller.");
	ImGui::Unindent();
}

void SettingsMenu::trainingTab(SettingsMenuHost& host) {
	const std::string load = friendlyKey(state.bindings["cpt_do_checkpoint"].key);
	heading("Choose how to practice");
	int mode = toInt(host.menuGet("cpt_practice_mode"));
	if (mode == 0 && toInt(host.menuGet("cpt_randomize_loads")) != 0) {
		mode = 2; // Set by an older version.
	} else if (mode == 0 && toInt(host.menuGet("cpt_next_instead_of_reset")) != 0) {
		mode = 1;
	}
	mode = std::min(std::max(mode, 0), 3);
	const int picked = combo("Next shot", {"Same shot again", "Next one in the preset", "Random", "Ones I miss more often"}, mode,
		"Which shot you get after a try.\n\"Ones I miss more often\" counts your goals and brings back the shots you struggle with.");
	if (picked >= 0) {
		host.menuSet("cpt_practice_mode", std::to_string(picked));
		host.menuSet("cpt_randomize_loads", "0"); // Replaced by the practice mode.
		host.menuSet("cpt_next_instead_of_reset", "0");
	}
	const bool oldInOrder = mode == 1 && toInt(host.menuGet("cpt_practice_mode")) == 0; // Has no tries per shot.
	if (mode != 0 && !oldInOrder) {
		slider(host, "Tries per shot", "cpt_tries_per_shot", 1, 20, "%d", "How many times you play a shot before you get another one.");
	}
	ImGui::TextDisabled("A try ends when you press %s, or automatically with these:", load.c_str());
	checkbox(host, "After a goal", "cpt_reset_on_goal", "Loads the next try when you score. Freeplay only.");
	checkbox(host, "When the ball touches the ground", "cpt_reset_on_ball_ground",
		"Loads the next try when the ball lands. Good for air dribbles. Freeplay only.");
	slider(host, "Countdown", "cpt_countdown", 0, 5, "%d seconds",
		"Counts down before each try and then starts it by itself.\nPress freeze or the load button to stop it and stay on the shot.", true);

	heading("See your progress");
	const bool weak = mode == 3;
	beginDisabled(weak);
	if (weak) {
		bool on = true;
		ImGui::Checkbox("Count my goals", &on);
	} else {
		checkbox(host, "Count my goals", "cpt_track_goals", "Counts tries and goals for each saved shot in Freeplay.\nSee them on the Shots tab and on screen while frozen.");
	}
	endDisabled();
	tooltip(weak ? "\"Ones I miss more often\" needs this." : nullptr);
	checkbox(host, "Show my best try", "cpt_show_ghost",
		"Draws the path of your fastest goal on each shot, until you close the game.\nTurn it off if your game runs slower with it.");
	if (ImGui::Button("Clear scores in this preset")) {
		ImGui::OpenPopup("Clear scores?");
	}
	if (confirmPopup("Clear scores?", "Set the tries and goals of every shot in this preset back to zero?", "Clear them")) {
		host.menuClearScores();
	}

	heading("Mix it up");
	variationSection(host);
	checkbox(host, "Randomly mirror shots", "cpt_mirror_loads", "Sometimes flips the shot to the other side, so you practice both.");

	heading("More");
	slider(host, "Reset Shot loads my last shot", "cpt_load_after_reset", 0, 30, "for %d seconds",
		"If you loaded a shot within this many seconds, the game's Reset Shot button loads it again.", true);
	if (ImGui::TreeNode("How to save shots from a replay")) {
		ImGui::TextWrapped("1. Pick the preset you want to add to, then open a replay in Rocket League.");
		ImGui::TextWrapped("2. Watch the player whose shot you want. Use their camera, not the free camera.");
		ImGui::TextWrapped("3. Pause at the right moment and press %s.", load.c_str());
		ImGui::TextWrapped("4. Go to Freeplay. The shot is the last one in your preset.");
		ImGui::TreePop();
	}
}

void SettingsMenu::advancedTab(SettingsMenuHost& host) {
	ImGui::Spacing();
	ImGui::TextWrapped("Most players never need to change anything here.");

	heading("Rewind");
	slider(host, "How far back you can rewind", "cpt_history_length", 10, 120, "%d seconds", "Longer uses more memory.");
	slider(host, "Recording detail", "cpt_snapshot_interval", 0, 10, "%d",
		"0 is the smoothest. Raise it only if the game stutters.\nChanging this clears what you can currently rewind to.");
	checkbox(host, "Forget what came after the point I resume from", "cpt_clean_history",
		"When you resume from an earlier moment, you can no longer go forward to what happened after it.");
	checkbox(host, "Keep flips when resuming (experimental)", "cpt_restore_active_dodge",
		"If you freeze in the middle of a flip, the flip carries on when you resume.\nAlso saves an extra .dodge file next to your presets.");

	heading("Troubleshooting");
	checkbox(host, "Show debug information", "cpt_debug", "For reporting bugs.");
	checkbox(host, "Log recording performance", "cpt_history_profile", "Writes timings to the BakkesMod console (F6). For developers.");

	heading("Danger zone");
	beginDisabled(state.shotCount == 0);
	if (ImGui::Button("Delete all shots in this preset")) {
		confirmTarget = state.currentPreset;
		ImGui::OpenPopup("Delete all shots?");
	}
	endDisabled();
	if (confirmPopup("Delete all shots?", "Delete every shot in \"" + presetLabel(confirmTarget) +
		"\", including locked ones? A backup is kept on the Presets tab.", "Delete them all")) {
		host.menuDeleteAllShots(confirmTarget);
	}

	heading("Help");
	ImGui::TextUnformatted("Guide and bug reports:");
	ImGui::TextUnformatted("https://github.com/SimpleTheory/FreeplayCheckpoint");
}

void SettingsMenu::Render(SettingsMenuHost& host) {
	state = host.menuState();
	if (!state.message.empty()) {
		ImGui::TextColored(WARN, "%s", state.message.c_str());
	}
	if (ImGui::BeginTabBar("FreeplayCheckpointTabs")) {
		bool controlsOpen = false;
		if (ImGui::BeginTabItem("Start here")) {
			startTab(host);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Presets")) {
			presetsTab(host);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Shots")) {
			shotsTab(host);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Training")) {
			trainingTab(host);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Controls")) {
			controlsOpen = true;
			controlsTab(host);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Advanced")) {
			advancedTab(host);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
		if (!controlsOpen) {
			capturing.clear();
		}
	}
}
