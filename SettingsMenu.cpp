/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#define _CRT_SECURE_NO_WARNINGS
#include "SettingsMenu.h"
#include "PresetBlocks.h"
#include "TagShots.h"
#include "ShotOrder.h"
#include "IMGUI/imgui.h"
#include "IMGUI/imgui_internal.h"

#include <algorithm>
#include <cctype>
#include <cmath>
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
			"Freezes the game so you can go back in time.\nDrive to carry on from the moment you picked.\nPress it again while frozen for the quick menu."},
		{"cpt_do_checkpoint", "Save or load shot", "XboxTypeS_DPad_Down",
			"While frozen: saves this moment as a shot.\nWhile playing: loads your last shot.\nHold it on a saved shot to delete the shot. Press again to undo."},
		{"cpt_prev_checkpoint", "Previous shot", "XboxTypeS_DPad_Left", "Goes to the previous saved shot in this shot pack."},
		{"cpt_next_checkpoint", "Next shot", "XboxTypeS_DPad_Right", "Goes to the next saved shot in this shot pack."},
		{"cpt_mirror_state", "Mirror shot", "XboxTypeS_DPad_Up", "While frozen: flips the shot to the other side of the field, and back. It stays the same shot."},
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

// The preset in use. Opens a list with search and favorites.
void SettingsMenu::presetPicker(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	ImGui::SetNextItemWidth(font * 24.0f);
	if (ImGui::BeginCombo("##preset", presetLabel(state.currentPreset).c_str(), ImGuiComboFlags_HeightLargest)) {
		if (ImGui::IsWindowAppearing()) {
			presetSearch[0] = '\0';
		}
		if (presetList(host)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndCombo();
	}
	ImGui::SameLine();
	int count = state.shotCount;
	if (state.shots) {
		count -= static_cast<int>(std::count_if(state.shots->begin(), state.shots->end(), [](const SettingsMenuShot& shot) { return shot.copy; }));
	}
	ImGui::Text(count == 1 ? "%d shot" : "%d shots", count);
}

std::string SettingsMenu::blockOf(const std::string& preset) {
	const auto at = std::find(state.presets.begin(), state.presets.end(), preset);
	const size_t i = static_cast<size_t>(at - state.presets.begin());
	return i < state.presetBlocks.size() ? state.presetBlocks[i] : "";
}

std::vector<std::string> SettingsMenu::blockNames() {
	std::vector<std::string> names;
	for (const auto& name : state.presetBlocks) { // Sorted already.
		if (!name.empty() && (names.empty() || !PresetBlocks::Same(names.back(), name))) {
			names.push_back(name);
		}
	}
	return names;
}

// In a list of all presets: the name of the block above its first preset.
void SettingsMenu::blockTitle(size_t preset) {
	if (preset >= state.presetBlocks.size()) {
		return;
	}
	const std::string& name = state.presetBlocks[preset];
	if (preset == 0 || !PresetBlocks::Same(state.presetBlocks[preset - 1], name)) {
		if (preset > 0) {
			ImGui::Separator();
		}
		ImGui::TextDisabled("%s", name.empty() ? "Other shot packs" : name.c_str());
	}
}

// Returns the window to open, or nothing.
const char* SettingsMenu::blockOptions(SettingsMenuHost& host) {
	const char* open = nullptr;
	const std::string mine = blockOf(state.currentPreset);
	const auto names = blockNames();
	if (ImGui::MenuItem("New block...")) {
		blockName[0] = '\0';
		open = "New block";
	}
	tooltip("Blocks keep shot packs that belong together in one place, like all your air dribbles.");
	if (!names.empty()) {
		ImGui::Separator();
	}
	for (const auto& name : names) {
		const bool current = PresetBlocks::Same(name, mine);
		if (ImGui::MenuItem(name.c_str(), nullptr, current) && !current) {
			host.menuSetBlock(state.currentPreset, name);
		}
	}
	if (mine.empty()) {
		return open;
	}
	if (ImGui::MenuItem("No block")) {
		host.menuSetBlock(state.currentPreset, "");
	}
	ImGui::Separator();
	const size_t at = static_cast<size_t>(std::find(state.presets.begin(), state.presets.end(), state.currentPreset) - state.presets.begin());
	if (ImGui::MenuItem("Move this shot pack up", nullptr, false, at > 0 && PresetBlocks::Same(state.presetBlocks[at - 1], mine))) {
		host.menuMovePreset(state.currentPreset, true);
	}
	if (ImGui::MenuItem("Move this shot pack down", nullptr, false, at + 1 < state.presetBlocks.size() && PresetBlocks::Same(state.presetBlocks[at + 1], mine))) {
		host.menuMovePreset(state.currentPreset, false);
	}
	if (ImGui::MenuItem("Rename this block...")) {
		blockBefore = mine;
		std::snprintf(blockName, sizeof(blockName), "%s", mine.c_str());
		open = "Rename block";
	}
	if (ImGui::MenuItem("Share this block as a file")) {
		host.menuExportBlock(mine);
	}
	tooltip("Every shot pack of this block in one file. Whoever adds it gets the block too.\nYour scores are not included.");
	return open;
}

// Returns true when a preset was picked.
bool SettingsMenu::presetList(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	ImGui::SetNextItemWidth(font * 20.0f);
	ImGui::InputTextWithHint("##search", "Search your shot packs", presetSearch, sizeof(presetSearch));
	ImGui::SameLine();
	ImGui::TextDisabled("Click a * to keep it at the top.");
	bool picked = false;

	std::vector<std::string> favorites = splitFavorites(host.menuGet("cpt_favorites"));
	auto isFavorite = [&favorites](const std::string& preset) {
		return std::find(favorites.begin(), favorites.end(), preset) != favorites.end();
	};
	const bool opened = ImGui::IsWindowAppearing();
	ImGui::BeginChild("presets", ImVec2(font * 38.0f, font * (state.presetBlocks.empty() ? 17.0f : 24.0f)), true);
	const auto show = [&](size_t i) {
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
		tooltip(favorite ? "Remove from favorites" : "Keep this shot pack at the top");
		ImGui::SameLine(font * 2.0f);
		const bool current = preset == state.currentPreset;
		if (ImGui::Selectable(presetLabel(preset).c_str(), current, 0, ImVec2(font * 28.0f, 0))) {
			host.menuPickPreset(preset);
			picked = true;
		}
		ImGui::SameLine(font * 31.0f);
		const int shots = current ? state.shotCount : i < state.presetShots.size() ? state.presetShots[i] : 0;
		ImGui::TextDisabled(shots == 1 ? "%d shot" : "%d shots", shots);
		ImGui::PopID();
	};
	presetRows(host, opened, "", show);
	ImGui::EndChild();
	return picked;
}

// Every preset that matches the search, in its block. "without" is left out.
void SettingsMenu::presetRows(SettingsMenuHost& host, bool opened, const std::string& without, const std::function<void(size_t)>& show) {
	const auto favorites = splitFavorites(host.menuGet("cpt_favorites"));
	auto isFavorite = [&favorites](const std::string& preset) {
		return std::find(favorites.begin(), favorites.end(), preset) != favorites.end();
	};
	std::vector<size_t> rows;
	for (size_t i = 0; i < state.presets.size(); i++) {
		if (state.presets[i] != without && containsText(presetLabel(state.presets[i]), trimmed(presetSearch, " "))) {
			rows.push_back(i);
		}
	}
	const bool blocks = !state.presetBlocks.empty();
	if (!blocks) {
		std::stable_partition(rows.begin(), rows.end(), [&](size_t i) { return isFavorite(state.presets[i]); });
	}
	if (!blocks) {
		for (size_t i : rows) {
			show(i);
		}
	} else {
		const bool searching = !trimmed(presetSearch, " ").empty();
		const auto section = [&](const std::string& title, const std::vector<size_t>& presets, bool open) {
			if (presets.empty()) {
				return;
			}
			if (searching) {
				ImGui::SetNextItemOpen(true);
			} else if (opened) {
				ImGui::SetNextItemOpen(open);
			}
			ImGui::PushID(title.c_str());
			if (ImGui::CollapsingHeader((title + " (" + std::to_string(presets.size()) + ")###block").c_str())) {
				for (size_t i : presets) {
					show(i);
				}
			}
			ImGui::PopID();
		};
		std::vector<size_t> group;
		std::copy_if(rows.begin(), rows.end(), std::back_inserter(group), [&](size_t i) { return isFavorite(state.presets[i]); });
		section("Favorites", group, true);
		const std::string mine = blockOf(state.currentPreset);
		auto names = blockNames();
		names.push_back("");
		for (const auto& name : names) {
			group.clear();
			std::copy_if(rows.begin(), rows.end(), std::back_inserter(group), [&](size_t i) {
				return PresetBlocks::Same(blockOf(state.presets[i]), name); });
			section(name.empty() ? "Other shot packs" : name, group, PresetBlocks::Same(name, mine));
		}
	}
	if (rows.empty()) {
		ImGui::TextDisabled("No shot pack has that in its name.");
	}
}

// Where the selected shots go. Moving and copying each have their own button, and
// the title says which one it is.
void SettingsMenu::sendPopup(SettingsMenuHost& host, const ShotSelection& selection, bool keep) {
	if (!ImGui::BeginPopup(keep ? "copy shots" : "move shots")) {
		return;
	}
	const float font = ImGui::GetFontSize();
	const bool opened = ImGui::IsWindowAppearing();
	if (opened) {
		presetSearch[0] = '\0';
	}
	const size_t count = selection.shots.size();
	const std::string shots = count == 1 ? "1 shot" : std::to_string(count) + " shots";
	ImGui::TextColored(HEADING, "%s %s to:", keep ? "Copy" : "Move", shots.c_str());
	ImGui::SameLine();
	ImGui::TextDisabled(keep ? (count == 1 ? "It also stays here." : "They also stay here.") :
		(count == 1 ? "It leaves this shot pack." : "They leave this shot pack."));
	if (state.presets.size() < 2) {
		ImGui::TextUnformatted("Make another shot pack first.");
	} else {
		ImGui::SetNextItemWidth(font * 20.0f);
		ImGui::InputTextWithHint("##search", "Search your shot packs", presetSearch, sizeof(presetSearch));
		ImGui::BeginChild("presets", ImVec2(font * 32.0f, font * (state.presetBlocks.empty() ? 14.0f : 20.0f)), true);
		bool sent = false;
		presetRows(host, opened, state.currentPreset, [&](size_t i) {
			ImGui::PushID(static_cast<int>(i));
			if (ImGui::Selectable(presetLabel(state.presets[i]).c_str()) && !sent && count > 0) {
				sent = true;
				host.menuSendShots(selection, state.presets[i], keep);
				if (!keep) {
					changeSent = ImGui::GetTime();
				}
			}
			ImGui::PopID();
		});
		ImGui::EndChild();
		if (sent) {
			ImGui::CloseCurrentPopup();
		}
	}
	ImGui::EndPopup();
}

void SettingsMenu::presetBar(SettingsMenuHost& host) {
	presetPicker(host);
	const char* open = nullptr; // Windows can't open from inside a menu.
	ImGui::SameLine();
	if (ImGui::Button("New shot pack")) {
		newName[0] = '\0';
		open = "Name your shot pack";
	}
	tooltip("Makes an empty shot pack, for example one for air dribbles and one for flicks.");
	ImGui::SameLine();
	if (ImGui::Button("Add shots...")) {
		ImGui::OpenPopup("add shots");
	}
	tooltip("Shots from a friend, ready-made ones, or your own.");
	ImGui::SameLine();
	if (ImGui::Button("Shot pack options...")) {
		ImGui::OpenPopup("preset options");
	}
	tooltip("Rename, share, copy, reset or delete this shot pack, or bring one back.");
	if (ImGui::BeginPopup("add shots")) {
		if (ImGui::MenuItem("From a file or copied text...")) {
			importPath[0] = '\0';
			open = "Import";
		}
		if (ImGui::MenuItem("Make a shot pack from a training pack...")) {
			trainingSearch[0] = 0;
			host.menuListTraining();
			open = "Import a training pack";
		}
		if (ImGui::MenuItem("Ready-made shot packs...")) {
			host.menuListPacks(true);
			open = "Ready-made shot packs";
		}
		ImGui::Separator();
		ImGui::TextDisabled("To save your own, freeze in Freeplay and %s.\nFor replays, see the Controls tab.",
			press("cpt_do_checkpoint").c_str());
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("preset options")) {
		const bool empty = state.shotCount == 0;
		if (ImGui::MenuItem("Rename...")) {
			std::snprintf(renameName, sizeof(renameName), "%s", presetLabel(state.currentPreset).c_str());
			open = "Rename shot pack";
		}
		if (ImGui::MenuItem("Duplicate")) {
			host.menuClonePreset();
		}
		if (ImGui::BeginMenu("Block")) {
			if (const char* window = blockOptions(host)) {
				open = window;
			}
			ImGui::EndMenu();
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Share as a file")) {
			host.menuExport(false);
		}
		tooltip("Saves this shot pack as one file that you can send to a friend. They add it with Add shots.\nNames, notes and tags are included. Your scores are not.");
		if (ImGui::MenuItem("Copy as text", nullptr, false, !empty)) {
			host.menuCopyText();
		}
		tooltip("Copies the shot pack so you can paste it in a chat. Best for a few shots.");
		ImGui::Separator();
		if (ImGui::MenuItem("Reset progress...")) {
			resetPresets = {state.currentPreset};
			resetHistory = false;
			open = "Reset progress";
		}
		if (state.canUndoReset && ImGui::MenuItem("Undo reset")) {
			host.menuUndoReset();
		}
		if (ImGui::MenuItem("Delete shot pack...", nullptr, false, state.presets.size() > 1)) {
			confirmTarget = state.currentPreset;
			open = "Delete shot pack?";
		}
		tooltip(state.presets.size() > 1 ? nullptr : "You need at least one shot pack, so this one can't be deleted.");
		ImGui::Separator();
		if (ImGui::MenuItem("Backups...")) {
			host.menuListBackups();
			open = "Backups";
		}
		tooltip("Brings back a deleted shot pack or an older version of one.");
		if (ImGui::MenuItem("Save all shot packs to one file")) {
			host.menuExport(true);
		}
		tooltip("For moving to another PC or keeping somewhere safe.");
		ImGui::EndPopup();
	}
	if (open != nullptr) {
		ImGui::OpenPopup(open);
	}
	if (namePopup("Name your shot pack", "Name for the new shot pack:", newName, sizeof(newName), "Create")) {
		host.menuCreatePreset(newName);
	}
	if (namePopup("Rename shot pack", "New name:", renameName, sizeof(renameName), "Save name")) {
		host.menuRenamePreset(renameName);
	}
	if (namePopup("New block", "Name of the block. This shot pack goes in it:", blockName, sizeof(blockName), "Create")) {
		host.menuSetBlock(state.currentPreset, blockName);
	}
	if (namePopup("Rename block", "New name of the block:", blockName, sizeof(blockName), "Save name")) {
		host.menuRenameBlock(blockBefore, blockName);
	}
	if (confirmPopup("Delete shot pack?", "Delete \"" + presetLabel(confirmTarget) +
		"\" and every shot in it? A backup is kept, so you can bring it back with Backups.", "Delete it")) {
		host.menuDeletePreset(confirmTarget);
	}
	SettingsMenuTraining training;
	if (pickTraining("Import a training pack", "Makes a shot pack with every shot of a training pack.", true, training)) {
		host.menuImportTraining(training.code, training.file);
	}
	importPopup(host);
	packsPopup(host);
	backupsPopup(host);
	resetPopup(host);
}

void SettingsMenu::backupsPopup(SettingsMenuHost& host) {
	if (!ImGui::BeginPopupModal("Backups", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	const float font = ImGui::GetFontSize();
	ImGui::TextUnformatted("Made automatically before your shot packs change. The last 5 of each are kept.");
	ImGui::TextUnformatted("Restoring adds the backup as its own shot pack. Nothing gets replaced.");
	ImGui::Spacing();
	ImGui::BeginChild("backups", ImVec2(font * 46.0f, font * 16.0f), true);
	if (!state.backups) {
		ImGui::TextDisabled("Looking for backups...");
	} else if (state.backups->empty()) {
		ImGui::TextDisabled("No backups yet. The first one is made when you change a shot pack.");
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

void SettingsMenu::packsPopup(SettingsMenuHost& host) {
	if (!ImGui::BeginPopupModal("Ready-made shot packs", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	const float font = ImGui::GetFontSize();
	ImGui::TextUnformatted(ShotPacks::Online ? "New shots from videos, and packs that come with the plugin. Your own shot packs stay as they are." :
		"Packs that come with the plugin. Your own shot packs stay as they are.");
	ImGui::Spacing();
	ImGui::BeginChild("packs", ImVec2(font * 48.0f, font * 18.0f), true);
	std::vector<ShotPacks::Pack> online;
	if (ShotPacks::Online && state.packs) {
		for (const auto& entry : *state.packs) {
			online.push_back(entry.pack);
		}
	}
	for (const auto& creator : ShotPacks::Online ? ShotPacks::Creators(online) : std::vector<std::string>{}) {
		ImGui::PushID(creator.c_str());
		ImGui::TextUnformatted(("From " + creator + "'s videos").c_str());
		const auto first = std::find_if(online.begin(), online.end(), [&creator](const ShotPacks::Pack& p) { return p.creator == creator && !p.channel.empty(); });
		if (first != online.end()) {
			ImGui::SameLine(font * 39.0f);
			if (ImGui::SmallButton("Channel")) {
				host.menuOpenVideo(first->channel);
			}
		}
		ImGui::Separator();
		bool any = false;
		for (size_t n = 0; n < online.size(); n++) {
			const auto& entry = (*state.packs)[n];
			if (entry.pack.creator != creator) {
				continue;
			}
			any = true;
				ImGui::PushID(entry.pack.file.c_str());
				const bool latest = entry.added == ShotPacks::Added::Yes;
				const bool older = entry.added == ShotPacks::Added::Older;
				if (ImGui::Button(latest ? "Again" : older ? "Update" : "Add")) {
					host.menuAddPack(entry.pack.file);
				}
				tooltip(latest ? "You have this one. Adds it again if you deleted or changed it." :
					older ? "There is a newer version. If shots changed, it's added next to yours, so nothing is lost." : nullptr);
				ImGui::SameLine(font * 5.0f);
				ImGui::TextUnformatted(entry.pack.title.c_str());
				ImGui::SameLine(font * 32.0f);
				ImGui::TextDisabled("%s", entry.pack.date.c_str());
				if (!entry.pack.video.empty()) {
					ImGui::SameLine(font * 39.0f);
					if (ImGui::Button("Watch video")) {
						host.menuOpenVideo(entry.pack.video);
					}
				}
				ImGui::PopID();
		}
		if (!any) {
			ImGui::TextDisabled("Nothing here yet.");
		}
		ImGui::Spacing();
		ImGui::PopID();
	}
	ImGui::TextUnformatted("In the plugin");
	ImGui::Separator();
	if (state.readyPacks) {
		for (const auto& pack : *state.readyPacks) {
			ImGui::PushID(pack.title.c_str());
			beginDisabled(pack.missing == 0);
			if (ImGui::Button(pack.missing == 0 ? "Added" : "Add")) {
				host.menuAddReadyPack(pack.index);
			}
			endDisabled();
			const int count = static_cast<int>(pack.presets.size());
			tooltip(pack.missing == 0 ? "You have these." : pack.missing < count ? "Adds the ones you don't have." : nullptr);
			ImGui::SameLine(font * 5.0f);
			ImGui::TextUnformatted(pack.title.c_str());
			std::string names;
			for (const auto& name : pack.presets) {
				names += (names.empty() ? "" : "\n") + name;
			}
			tooltip(names.c_str());
			ImGui::SameLine(font * 32.0f);
			ImGui::TextDisabled(count == 1 ? "%d shot pack, %d shots" : "%d shot packs, %d shots", count, pack.shots);
			ImGui::PopID();
		}
	}
	ImGui::EndChild();
	if (!state.packStatus.empty()) {
		ImGui::TextDisabled("%s", state.packStatus.c_str());
	}
	if (!state.newPackPresets.empty()) {
		addToPlanButton(host);
	}
	if constexpr (ShotPacks::Online) {
		if (ImGui::Button("Check again")) {
			host.menuListPacks(true);
		}
		tooltip("Looks online for new packs. The ones in the plugin work without internet.");
		ImGui::SameLine();
		if (ImGui::Button("Book coaching")) {
			host.menuOpenCoaching();
		}
		tooltip("Opens maktufcoaching.com in your browser.");
		ImGui::SameLine();
	}
	if (ImGui::Button("Close")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

// Puts the packs that were just added in the current plan, 5 minutes each.
void SettingsMenu::addToPlanButton(SettingsMenuHost& host) {
	if (ImGui::Button("Train these shots")) {
		quick.packs = state.newPackPresets;
		quickTags.clear();
		quickReady = true;
		customTab = 0;
		goToTraining = true;
		ImGui::CloseCurrentPopup();
	}
	tooltip("Opens the Training tab with these shots already picked.");
	ImGui::SameLine();
	auto plans = state.plans;
	size_t current = state.plan;
	if (plans.empty()) {
		return;
	}
	current = current < plans.size() ? current : 0;
	auto& steps = plans[current].steps;
	size_t added = 0;
	for (const auto& preset : state.newPackPresets) {
		const bool there = std::any_of(steps.begin(), steps.end(), [&preset](const Trainer::Step& s) { return s.uses(preset); });
		if (!there && steps.size() < Trainer::MaxSteps) {
			steps.push_back({preset, 1, 5});
			added++;
		}
	}
	beginDisabled(added == 0);
	if (ImGui::Button(added == 0 ? "It's in your plan" : "Add to my plan")) {
		host.menuSetPlans(plans, current);
	}
	endDisabled();
	tooltip(added == 0 ? "Or the plan is full. See the Training tab." :
		("Adds 5 minutes of it to \"" + plans[current].name + "\". A plan that is running stops.").c_str());
	ImGui::SameLine();
}

// How to do something with the button the player really has.
std::string SettingsMenu::press(const char* command) {
	const auto& key = state.bindings[command].inUse;
	if (!key.empty()) {
		return "press " + friendlyKey(key);
	}
	for (const auto& c : COMMANDS) {
		if (c.command == std::string(command)) {
			return std::string("use \"") + c.label + "\"";
		}
	}
	return "";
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
	if (ready && !customized) {
		return;
	}
	const ImVec2 size(ImGui::GetFontSize() * 24.0f, ready ? 0 : ImGui::GetFontSize() * 2.4f);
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

// Four short steps in place of the Start here tab. Only drawn while the player has it open.
void SettingsMenu::tour(SettingsMenuHost& host) {
	const char* titles[] = {"Get shots to practice", "Play them", "Use the quick menu", "Make them yours"};
	constexpr int STEPS = 4;
	const float font = ImGui::GetFontSize();
	const ImVec2 big(font * 24.0f, font * 2.4f);
	auto point = [](const std::string& text) {
		ImGui::Bullet();
		ImGui::TextWrapped("%s", text.c_str());
	};
	ImGui::Spacing();
	ImGui::TextDisabled("Quick tour, step %d of %d", tourStep + 1, STEPS);
	heading(titles[tourStep]);
	if (tourStep == 0) {
		point("Click the button and press Add next to a shot pack.");
		if constexpr (ShotPacks::Online) {
			point("Does it say Update? Then there is a newer version.");
		}
		ImGui::Spacing();
		if (ImGui::Button("GET READY-MADE SHOT PACKS", big)) {
			host.menuListPacks(true);
			ImGui::OpenPopup("Ready-made shot packs");
		}
		packsPopup(host);
		ImGui::Spacing();
		ImGui::TextDisabled("You find them again under Shots > Add shots > Ready-made shot packs.");
	} else if (tourStep == 1) {
		ImGui::TextUnformatted("Pick a shot pack:");
		presetPicker(host);
		ImGui::Spacing();
		point("Do this in Freeplay, and you see its first shot right away.");
		point("Drive to play it. To try it again, " + press("cpt_do_checkpoint") + ".");
		point("For the next shot, " + press("cpt_next_checkpoint") + " while the game is frozen.");
		if (std::any_of(state.bindings.begin(), state.bindings.end(), [](const auto& b) { return !b.second.key.empty() && !b.second.applied; })) {
			ImGui::Spacing();
			setupControlsButton(host);
		}
	} else if (tourStep == 2) {
		point("To freeze the game, " + press("cpt_freeze") + ". Do it once more for the quick menu.");
		point("There you change the shot pack and which shot comes next, without opening this window.");
		point("\"Edit this shot\" moves the ball or changes its speed and your boost.");
	} else {
		point("To save your own shot, freeze, steer left to go back in time and " + press("cpt_do_checkpoint") + ".");
		point("On the Shots tab, select shots and click Edit... to change several at once.");
		point("There, Variation makes a shot start a bit differently on every try.");
		ImGui::Spacing();
		if (ImGui::Button("Open the Shots tab")) {
			goToShots = true;
			tourStep = -1;
			return;
		}
		if constexpr (ShotPacks::Online) {
			ImGui::SameLine();
			if (ImGui::Button("Book coaching")) {
				host.menuOpenCoaching();
			}
			tooltip("Want to know which shots you need? Opens maktufcoaching.com in your browser.");
		}
	}
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::Spacing();
	const ImVec2 size(font * 7.0f, 0);
	beginDisabled(tourStep == 0);
	const bool back = ImGui::Button("Back", size);
	endDisabled();
	ImGui::SameLine();
	const bool next = ImGui::Button(tourStep + 1 < STEPS ? "Next" : "Done", size);
	bool close = false;
	if (tourStep + 1 < STEPS) {
		ImGui::SameLine();
		close = ImGui::Button("Close tour", size);
	}
	if (close || (next && tourStep + 1 == STEPS)) {
		tourStep = -1;
	} else if (next) {
		tourStep++;
	} else if (back && tourStep > 0) {
		tourStep--;
	}
}

void SettingsMenu::startTab(SettingsMenuHost& host) {
	if (tourStep >= 0) {
		tour(host);
		return;
	}
	ImGui::Spacing();
	if (ImGui::Button("QUICK TOUR", ImVec2(ImGui::GetFontSize() * 24.0f, ImGui::GetFontSize() * 2.0f))) {
		tourStep = 0;
	}
	ImGui::SameLine();
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("New here? 4 short steps.");
	heading("How it works");
	const std::string freeze = press("cpt_freeze");
	const std::string save = press("cpt_do_checkpoint");
	auto step = [](const char* number, const std::string& text) {
		ImGui::TextColored(HEADING, "%s", number);
		ImGui::SameLine(ImGui::GetFontSize() * 2.0f);
		ImGui::TextWrapped("%s", text.c_str());
	};
	step("1", "In Freeplay, " + freeze + " to freeze. Steer left to go back in time.");
	step("2", "To save that moment as a shot, " + save + ".");
	step("3", "Drive to play it. To try again, " + save + ".");
	ImGui::TextDisabled("While frozen, %s again for the quick menu.", freeze.c_str());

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
	if (state.shotCount == 0) {
		ImGui::Spacing();
		ImGui::TextWrapped("This shot pack is empty. Save your own shots in it, or start with some that are ready to play:");
		if (ImGui::Button("GET READY-MADE SHOT PACKS", ImVec2(ImGui::GetFontSize() * 24.0f, ImGui::GetFontSize() * 2.0f))) {
			host.menuListPacks(true);
			ImGui::OpenPopup("Ready-made shot packs");
		}
	}
	packsPopup(host);
	ImGui::TextDisabled("Your shots are on the Shots tab. For a guided session, go to Training.");
	ImGui::Spacing();
	ImGui::TextDisabled("Plugins only run offline. To play online, start Rocket League with Easy Anti-Cheat on.");
}

// Keeps the selection in place after our own changes; any other change clears them.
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

static const ImVec4 DIFFICULTY[] = {ImVec4(0.20f, 0.62f, 0.28f, 1.0f), ImVec4(0.80f, 0.62f, 0.08f, 1.0f), ImVec4(0.78f, 0.22f, 0.20f, 1.0f)};

// The shots to list, in the order to list them.
std::vector<size_t> SettingsMenu::visibleShots() {
	std::vector<size_t> view;
	if (!state.shots) {
		return view;
	}
	const auto& shots = *state.shots;
	auto matches = [this](const SettingsMenuShot& shot) {
		const auto tags = ShotTags::Split(shot.tags);
		return std::any_of(tags.begin(), tags.end(), [this](const std::string& tag) { return ShotTags::Same(tag, tagFilter); });
	};
	if (!tagFilter.empty() && std::none_of(shots.begin(), shots.end(), matches)) {
		tagFilter.clear(); // Another preset, or the last one was removed.
	}
	for (size_t i = 0; i < shots.size() && i < selected.size(); i++) {
		if (tagFilter.empty() || matches(shots[i])) {
			view.push_back(i);
		}
	}
	if (sortShots == 2) {
		std::stable_sort(view.begin(), view.end(), [&shots](size_t a, size_t b) {
			auto missed = [](const SettingsMenuShot& s) { return std::min(s.tries, 10) - s.recentGoals; };
			return missed(shots[a]) > missed(shots[b]);
		});
	} else if (sortShots != 0) {
		const auto text = sortShots == 1 ? &SettingsMenuShot::name : &SettingsMenuShot::tags;
		std::stable_sort(view.begin(), view.end(), [&shots, text](size_t a, size_t b) {
			const std::string& x = shots[a].*text;
			const std::string& y = shots[b].*text;
			return x.empty() != y.empty() ? y.empty() : x < y; // Empty ones last.
		});
	}
	return view;
}

// Shows where the shot starts when the mouse is over it: the field from above
// and from the side, with the blue goal on the left.
static void shotPicture(const SettingsMenuShot& shot, int index, int mastery) {
	if (!ImGui::IsItemHovered()) {
		return;
	}
	ImGui::BeginTooltip();
	const float font = ImGui::GetFontSize();
	const float scale = font * 26.0f / 12000.0f; // Pixels per unit.
	const ImVec2 size(12000.0f * scale, 8192.0f * scale);
	const float sideHeight = 2044.0f * scale;
	ImGui::TextUnformatted(shot.name.empty() ? ("Shot " + shot.number).c_str() : shot.name.c_str());
	const ImVec2 at = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(size.x, size.y + sideHeight + font * 0.6f));
	ImDrawList* draw = ImGui::GetWindowDrawList();
	const ImU32 line = IM_COL32(130, 140, 155, 255), blue = IM_COL32(60, 130, 255, 255), orange = IM_COL32(255, 145, 40, 255);
	const ImU32 white = IM_COL32(255, 255, 255, 255), green = IM_COL32(110, 230, 130, 255);
	const ImVec2 middle(at.x + size.x / 2, at.y + size.y / 2);
	const float floor = at.y + size.y + sideHeight + font * 0.4f;
	auto above = [&](const float* p) { return ImVec2(middle.x + p[1] * scale, middle.y - p[0] * scale); };
	auto side = [&](const float* p) { return ImVec2(middle.x + p[1] * scale, floor - p[2] * scale); };
	const float half = 5120.0f * scale, goal = 893.0f * scale, depth = 880.0f * scale;
	draw->AddRect(ImVec2(middle.x - half, at.y), ImVec2(middle.x + half, at.y + size.y), line, 1152.0f * scale);
	draw->AddLine(ImVec2(middle.x, at.y), ImVec2(middle.x, at.y + size.y), line);
	draw->AddRect(ImVec2(middle.x - half - depth, middle.y - goal), ImVec2(middle.x - half, middle.y + goal), blue);
	draw->AddRect(ImVec2(middle.x + half, middle.y - goal), ImVec2(middle.x + half + depth, middle.y + goal), orange);
	draw->AddRect(ImVec2(middle.x - half, floor - sideHeight), ImVec2(middle.x + half, floor), line);
	draw->AddRect(ImVec2(middle.x - half - depth, floor - 643.0f * scale), ImVec2(middle.x - half, floor), blue);
	draw->AddRect(ImVec2(middle.x + half, floor - 643.0f * scale), ImVec2(middle.x + half + depth, floor), orange);
	float later[3]; // Where the ball would be after half a second in a straight line.
	for (int i = 0; i < 3; i++) {
		later[i] = shot.ballAt[i] + shot.ballMoves[i] * 0.5f;
	}
	later[2] = std::max(later[2], 0.0f);
	const float ball = font * 0.32f, car = font * 0.6f;
	draw->PushClipRect(at, ImVec2(at.x + size.x, floor + ball), true);
	draw->AddLine(above(shot.ballAt), above(later), white, 1.5f);
	draw->AddLine(side(shot.ballAt), side(later), white, 1.5f);
	draw->AddCircleFilled(above(shot.ballAt), ball, white, 16);
	draw->AddCircleFilled(side(shot.ballAt), ball, white, 16);
	const ImVec2 c = above(shot.carAt);
	const ImVec2 ahead(std::sin(shot.carYaw), -std::cos(shot.carYaw)), across(-ahead.y, ahead.x);
	auto corner = [&](float f, float a) { return ImVec2(c.x + (ahead.x * f + across.x * a) * car, c.y + (ahead.y * f + across.y * a) * car); };
	draw->AddTriangleFilled(corner(1.0f, 0), corner(-0.7f, 0.6f), corner(-0.7f, -0.6f), green);
	const ImVec2 s = side(shot.carAt);
	draw->AddRectFilled(ImVec2(s.x - car * 0.7f, s.y - car * 0.3f), ImVec2(s.x + car * 0.7f, s.y + car * 0.3f), green);
	draw->PopClipRect();
	ImGui::TextDisabled("From above and from the side. Green is you, white is the ball.");
	ImGui::PushTextWrapPos(size.x);
	if (shot.vary > 0) {
		ImGui::TextDisabled("Starts a bit differently every time.");
	}
	if (!shot.note.empty()) {
		ImGui::TextUnformatted(("Note: " + shot.note).c_str());
	}
	if (!shot.tags.empty()) {
		ImGui::TextDisabled("Tags: %s", shot.tags.c_str());
	}
	ImGui::PopTextWrapPos();
	if (mastery > 0 && shot.tries > 0) {
		ImGui::Text("%d %s in the last 10 tries, %d to learn it", shot.recentGoals, shot.save ? "saves" : "goals", mastery);
	}
	if (shot.save && shot.bestStreak > 0) {
		ImGui::Text("Best: %d saves in a row", shot.bestStreak);
	} else if (shot.bestSeconds > 0) {
		ImGui::Text("Best: %.1f seconds, %d km/h, %d in a row", shot.bestSeconds, shot.bestSpeed, shot.bestStreak);
	}
	ImGui::EndTooltip();
}

// Click a tag to add or remove it. Works on the text field, so typing still works too.
void SettingsMenu::tagButtons() {
	const float font = ImGui::GetFontSize();
	const float start = font * 6.0f, right = font * 34.0f;
	const float gap = font * 0.35f;
	auto tags = ShotTags::Split(shotTags);
	bool changed = false;
	float x = start;
	auto button = [&](const std::string& tag, const ImVec4* color) {
		const float width = ImGui::CalcTextSize(tag.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
		if (x > start && x + width > right) {
			x = start;
		}
		if (x > start) {
			ImGui::SameLine(x);
		} else {
			ImGui::SetCursorPosX(start);
		}
		x += width + gap;
		const bool on = ShotTags::Has(tags, tag);
		const ImVec4 lit = color ? *color : ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive);
		const ImVec4 off = color ? ImVec4(color->x * 0.35f, color->y * 0.35f, color->z * 0.35f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
		const ImVec4 hover(lit.x * 0.8f, lit.y * 0.8f, lit.z * 0.8f, 1.0f);
		ImGui::PushStyleColor(ImGuiCol_Button, on ? lit : off);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? lit : hover);
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, lit);
		if (ImGui::Button((tag + "##tag").c_str())) {
			if (on) {
				ShotTags::Remove(tags, tag);
			} else if (ShotTags::Join(tags).size() + tag.size() + 2 < sizeof(shotTags)) {
				ShotTags::Add(tags, tag);
			}
			changed = true;
		}
		ImGui::PopStyleColor(3);
	};
	for (int i = 0; i < 3; i++) {
		button(ShotTags::Difficulty[i], &DIFFICULTY[i]);
	}
	x = start;
	ShotTags::List known(std::begin(ShotTags::Difficulty), std::end(ShotTags::Difficulty));
	for (const char* tag : ShotTags::Common) {
		button(tag, nullptr);
		known.push_back(tag);
	}
	for (const auto& shot : *state.shots) { // Your own tags in this preset.
		for (const auto& tag : ShotTags::Split(shot.tags)) {
			if (!ShotTags::Has(known, tag) && known.size() < 40) {
				button(tag, nullptr);
				known.push_back(tag);
			}
		}
	}
	if (changed) {
		std::snprintf(shotTags, sizeof(shotTags), "%s", ShotTags::Join(tags).c_str());
	}
}

void SettingsMenu::shotsTab(SettingsMenuHost& host) {
	updateSelection();
	heading("Shot pack");
	presetBar(host);

	heading("Shots");
	if (selected.empty()) {
		ImGui::TextWrapped("This shot pack has no shots yet. To add one, freeze in Freeplay and %s.", press("cpt_do_checkpoint").c_str());
	}

	const auto view = visibleShots();
	if (!tagFilter.empty()) { // Never act on shots that aren't in view.
		std::vector<bool> kept(selected.size(), false);
		for (size_t i : view) {
			kept[i] = selected[i];
		}
		selected = kept;
	}
	const bool ownOrder = sortShots == 0 && tagFilter.empty();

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

	const float font = ImGui::GetFontSize();
	beginDisabled(selected.empty());
	if (ImGui::Button("Select all")) {
		for (size_t i : view) {
			selected[i] = true;
		}
	}
	endDisabled();
	tooltip("Hold Shift to select a whole range.");
	ImGui::SameLine();
	beginDisabled(none);
	if (ImGui::Button("Clear")) {
		selected.assign(selected.size(), false);
	}
	endDisabled();
	ImGui::SameLine();
	ImGui::TextDisabled("%d selected", static_cast<int>(selection.shots.size()));
	if (selected.size() > 1) {
		ImGui::SameLine(font * 24.0f);
		ImGui::SetNextItemWidth(font * 12.0f);
		const char* sorts[] = {"My order", "Sort by name", "Most missed first", "Sort by tag"};
		ImGui::Combo("##sort", &sortShots, sorts, 4);
		std::vector<std::string> tags;
		for (const auto& shot : *state.shots) {
			for (const auto& tag : ShotTags::Split(shot.tags)) {
				if (std::none_of(tags.begin(), tags.end(), [&tag](const std::string& t) { return ShotTags::Same(t, tag); })) {
					tags.push_back(tag);
				}
			}
		}
		if (!tags.empty()) {
			ImGui::SameLine();
			ImGui::SetNextItemWidth(font * 12.0f);
			if (ImGui::BeginCombo("##tag", tagFilter.empty() ? "All shots" : tagFilter.c_str())) {
				if (ImGui::Selectable("All shots", tagFilter.empty())) {
					tagFilter.clear();
				}
				for (const auto& tag : tags) {
					if (ImGui::Selectable(tag.c_str(), ShotTags::Same(tag, tagFilter))) {
						tagFilter = tag;
					}
				}
				ImGui::EndCombo();
			}
		}
	}

	// This line keeps its place, so the list doesn't jump when you select a shot.
	const char* open = nullptr;
	const int inPack = state.shots ? static_cast<int>(state.shots->size()) : 0; // None until the game has sent them.
	const int practiced = inPack == 0 ? 0 : static_cast<int>(std::count_if(state.shots->begin(), state.shots->end(), [](const auto& shot) { return !shot.skipped; }));
	const auto practiceAll = [&] {
		if (ImGui::Button("Practice all shots")) {
			ShotSelection all;
			all.revision = state.shotsRevision;
			for (size_t i = 0; i < selected.size(); i++) {
				all.shots.push_back(i);
			}
			host.menuSkipShots(all, false, false);
		}
		tooltip(("You are practicing " + std::to_string(practiced) + " of " + std::to_string(inPack) + " shots. This brings back the others.").c_str());
	};
	if (none && practiced < inPack) {
		practiceAll();
		ImGui::SameLine();
		ImGui::TextDisabled("You are practicing %d of %d shots.", practiced, inPack);
	} else if (none) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Select shots to change, move or delete them. Point at a shot's name to see it.");
	} else {
		beginDisabled(busy);
		if (ImGui::Button("Edit...")) {
			const auto& shot = (*state.shots)[selection.shots.front()];
			std::snprintf(shotName, sizeof(shotName), "%s", shot.name.c_str());
			std::snprintf(shotNote, sizeof(shotNote), "%s", shot.note.c_str());
			auto common = ShotTags::Split(shot.tags); // The ones all selected shots have.
			for (size_t i : selection.shots) {
				const auto tags = ShotTags::Split((*state.shots)[i].tags);
				common.erase(std::remove_if(common.begin(), common.end(), [&tags](const std::string& tag) {
					return !ShotTags::Has(tags, tag); }), common.end());
			}
			tagsBefore = ShotTags::Join(common);
			std::snprintf(shotTags, sizeof(shotTags), "%s", tagsBefore.c_str());
			shotEdit = {};
			open = "Edit shots";
		}
		endDisabled();
		tooltip("Name, note, tags, type, boost, flip and mirror.");
		ImGui::SameLine();
		if (practiced < inPack) {
			practiceAll();
		} else {
			if (ImGui::Button("Practice...")) {
				ImGui::OpenPopup("practice");
			}
			tooltip("Choose which shots you practice.");
		}
		ImGui::SameLine();
		beginDisabled(busy || !ownOrder);
		for (const bool up : {true, false}) {
			if (ImGui::ArrowButton(up ? "##moveup" : "##movedown", up ? ImGuiDir_Up : ImGuiDir_Down)) {
				host.menuMoveShots(selection, up);
				expect(ShotOrder::Pick(selected, ShotOrder::Moved(selected, up)));
			}
			tooltip(ownOrder ? (up ? "Move up" : "Move down") : "First set the list back to \"My order\" and \"All shots\".");
			ImGui::SameLine();
		}
		endDisabled();
		beginDisabled(busy);
		if (ImGui::Button("Move to...")) {
			ImGui::OpenPopup("move shots");
		}
		tooltip("Puts the selected shots in another shot pack and takes them out of this one.");
		ImGui::SameLine();
		if (ImGui::Button("Copy to...")) {
			ImGui::OpenPopup("copy shots");
		}
		tooltip("Puts a copy in another shot pack. The shots also stay here.");
		endDisabled();
		ImGui::SameLine();
		beginDisabled(busy || allLocked);
		if (ImGui::Button("Delete")) {
			if (selection.shots.size() > 1) {
				open = "Delete shots?";
			} else {
				host.menuDeleteShots(selection);
				changeSent = ImGui::GetTime();
			}
		}
		endDisabled();
		tooltip(allLocked ? "Unlock the shot first." : nullptr);
		ImGui::SameLine();
		beginDisabled(busy);
		if (ImGui::Button("More...")) {
			ImGui::OpenPopup("more");
		}
		endDisabled();
		tooltip("Lock, or reset progress.");
	}
	if (state.canUndoDelete) {
		ImGui::SameLine();
		beginDisabled(busy);
		if (ImGui::Button("Undo delete")) {
			host.menuUndoDeleteShots();
			changeSent = ImGui::GetTime();
		}
		endDisabled();
		tooltip("Brings back the shots you just deleted, in their old places.\nWorks until you change the list again or close the game.");
	}
	sendPopup(host, selection, false);
	sendPopup(host, selection, true);
	if (ImGui::BeginPopup("practice")) {
		ImGui::MenuItem("Practice all shots", nullptr, true); // Otherwise the button does this.
		if (ImGui::MenuItem("Practice only the selected shots", nullptr, false, !none)) {
			host.menuSkipShots(selection, false, true);
		}
		tooltip("Left and right then only go through these shots.");
		if (ImGui::MenuItem("Skip the selected shots", nullptr, false, !none)) {
			host.menuSkipShots(selection, true, false);
		}
		if (practiceMode(host) == 0) {
			ImGui::Separator();
			ImGui::TextDisabled("You now play the same shot again.\nPick another \"Next shot\" on the Training tab.");
		}
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("more")) {
		if (ImGui::MenuItem("Reset progress...", nullptr, false, !none)) {
			open = "Reset these shots?";
		}
		if (state.canUndoReset && ImGui::MenuItem("Undo reset")) {
			host.menuUndoReset();
		}
		ImGui::Separator();
		if (ImGui::MenuItem(!none && allLocked ? "Unlock" : "Lock, so they can't be deleted", nullptr, false, !none)) {
			host.menuLockShots(selection, !allLocked);
			expect(selected);
		}
		ImGui::EndPopup();
	}
	if (open != nullptr) {
		ImGui::OpenPopup(open);
	}
	if (ImGui::BeginPopupModal("Edit shots", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		const float width = font * 14.0f;
		const float column = font * 6.0f;
		const bool one = selection.shots.size() == 1;
		auto text = [&](const char* label, const char* id, const char* hint, char* value, size_t size) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(label);
			ImGui::SameLine(column);
			ImGui::SetNextItemWidth(font * 28.0f);
			ImGui::InputTextWithHint(id, hint, value, size);
		};
		if (one) {
			text("Name", "##name", "Double tap left", shotName, sizeof(shotName));
			text("Note", "##note", "Jump early and tilt back", shotNote, sizeof(shotNote));
			tooltip("A tip that shows on screen while the shot is frozen.");
		} else {
			ImGui::Text("Change %d shots", static_cast<int>(selection.shots.size()));
			ImGui::Spacing();
		}
		text("Tags", "##tags", "Click some below, or type your own", shotTags, sizeof(shotTags));
		tooltip(one ? "For finding shots in the list. Put commas between them." :
			"The tags these shots share. Each shot also keeps its other tags.");
		tagButtons();
		ImGui::Spacing();
		auto pick = [&](const char* label, const char* id, int value, const char* no, const char* yes) {
			const char* options[] = {"Leave as it is", no, yes};
			int at = value + 1;
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted(label);
			ImGui::SameLine(column);
			ImGui::SetNextItemWidth(width);
			ImGui::Combo(id, &at, options, yes ? 3 : 2);
			return at - 1;
		};
		shotEdit.save = pick("Type", "##edittype", shotEdit.save, "Shot", "Save");
		const bool hadBoost = shotEdit.boost >= 0;
		const bool boost = pick("Boost", "##editboost", hadBoost ? 0 : -1, "Set to...", nullptr) == 0;
		shotEdit.boost = boost ? editBoost : -1;
		if (boost) {
			ImGui::SameLine();
			ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
			ImGui::SliderInt("##editamount", &editBoost, 0, 100, "%d");
			editBoost = std::min(std::max(editBoost, 0), 100);
			shotEdit.boost = editBoost;
		}
		shotEdit.flip = pick("Flip", "##editflip", shotEdit.flip, "No flip", "Has a flip");
		shotEdit.mirror = pick("Mirror", "##editmirror", shotEdit.mirror ? 0 : -1, "Swap left and right", nullptr) == 0;
		if (shotEdit.mirror) {
			ImGui::TextDisabled("Mirror them again to go back.\nTo keep both sides, duplicate the shot pack first.");
		}
		{
			const char* options[] = {"Leave as it is", "Always the same", "A bit different", "Different", "Very different"};
			int at = shotEdit.vary + 1;
			ImGui::AlignTextToFramePadding();
			ImGui::TextUnformatted("Variation");
			ImGui::SameLine(column);
			ImGui::SetNextItemWidth(width);
			ImGui::Combo("##editvary", &at, options, 5);
			tooltip("Your car is turned a bit on every try, and stands a bit to the side and back. The ball stays the same.\nIt's saved in the shot pack, so it goes along when you share it.");
			shotEdit.vary = at - 1;
			if (shotEdit.vary > 0) {
				if (ImGui::RadioButton(one ? "Change this shot" : "Change these shots", !shotEdit.addSecond)) {
					shotEdit.addSecond = false;
				}
				tooltip("It never starts exactly the way you saved it, until you set this back to \"Always the same\".");
				if (ImGui::RadioButton(one ? "Keep it, and add a second one that changes" : "Keep them, and add a second one that changes after each", shotEdit.addSecond)) {
					shotEdit.addSecond = true;
				}
				tooltip("First the good start, then the same shot with a different one.\nShots that already have a second one don't get another.");
			}
		}
		ImGui::Spacing();
		const bool saves = shotEdit.boost >= 0 || shotEdit.flip >= 0 || shotEdit.mirror ||
			(shotEdit.vary > 0 && shotEdit.addSecond);
		beginDisabled(none || busy);
		if (ImGui::Button("Save changes")) {
			if (one) {
				host.menuSetShotDetails(selection, shotName, shotNote, shotTags);
			} else if (shotTags != tagsBefore) {
				host.menuTagShots(selection, ShotTags::Split(tagsBefore), ShotTags::Split(shotTags));
			}
			if (saves || shotEdit.save >= 0 || shotEdit.vary >= 0) {
				host.menuEditShots(selection, shotEdit);
			}
			if (saves) {
				expect(selected);
			}
			ImGui::CloseCurrentPopup();
		}
		endDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	if (confirmPopup("Reset these shots?", "Set the tries, goals, saves and personal bests of " + std::to_string(selection.shots.size()) +
		(selection.shots.size() == 1 ? " shot" : " shots") + " back to zero? You can undo this in the same menu.", "Reset")) {
		host.menuResetShots(selection);
	}
	if (confirmPopup("Delete shots?", "Delete " + std::to_string(selection.shots.size()) + " selected shots?" +
		(anyLocked ? " Locked ones are kept." : "") + " You can bring them back with Undo delete until you change the list again.",
		"Delete them")) {
		host.menuDeleteShots(selection);
		changeSent = ImGui::GetTime();
	}

	const int mastery = toInt(host.menuGet("cpt_mastery"));
	ShotSelection copies;
	ShotSelection varied;
	copies.revision = varied.revision = state.shotsRevision;
	for (size_t i = 0; i < selected.size(); i++) {
		if ((*state.shots)[i].vary > 0) {
			varied.shots.push_back(i);
			if ((*state.shots)[i].copy) {
				copies.shots.push_back(i);
			}
		}
	}
	const bool variedOn = toInt(host.menuGet("cpt_varied_shots")) != 0;
	if (!varied.shots.empty()) { // Only in shot packs that have them.
		checkbox(host, "Varied shots", "cpt_varied_shots",
			"On: these shots start a bit differently on every try.\nOff: you only play the exact shots. Added ones are left out, and the others start the way they were saved.\nThe shot pack itself doesn't change.");
		ImGui::SameLine();
		const bool added = !copies.shots.empty();
		const int number = static_cast<int>(added ? copies.shots.size() : varied.shots.size());
		ImGui::TextDisabled(added ? (variedOn ? "%d added" : "%d left out") : (variedOn ? "%d in this pack" : "%d start as saved"), number);
		ImGui::SameLine();
		beginDisabled(busy);
		if (ImGui::Button(added ? "Remove added shots" : "Always start the same")) {
			if (added) {
				host.menuDeleteShots(copies);
			} else {
				ShotEdit same;
				same.vary = 0;
				host.menuEditShots(varied, same);
			}
			changeSent = ImGui::GetTime();
		}
		endDisabled();
		tooltip(added ? "Deletes only the varied copies and keeps your exact shots.\nYou can bring them back with Undo delete." : "Turns the variation off for good. The shots stay.");
	}
	ImGui::BeginChild("shots", ImVec2(0, font * 22.0f), true);
	const float widths[] = {font * 6.5f, font * 13.0f, font * 4.0f, font * 6.0f, font * 8.0f, font * 6.0f, font * 6.0f, font * 4.0f};
	const bool scores = toInt(host.menuGet("cpt_track_goals")) != 0 || toInt(host.menuGet("cpt_practice_mode")) == 3 || mastery > 0;
	auto cell = [&widths](int column) {
		float x = 0;
		for (int i = 0; i < column; i++) {
			x += widths[i];
		}
		ImGui::SameLine(x + ImGui::GetStyle().WindowPadding.x);
	};
	ImGui::TextDisabled("Shot");
	cell(1); ImGui::TextDisabled("Name or ball");
	cell(2); ImGui::TextDisabled("Type");
	tooltip("Click it to switch. With Save, touch the ball and keep it out for 2 seconds. A goal counts as a miss.");
	cell(3); ImGui::TextDisabled("Ball speed");
	cell(4); ImGui::TextDisabled("Boost");
	helpMarker("How much boost you start the shot with. Drag, or hold Ctrl and click to type a number.\n"
		"Only matters if boost is limited in Freeplay. With unlimited boost you never run out.");
	cell(5); ImGui::TextDisabled("Flip");
	helpMarker("On: you start the shot with a flip, like after a flip reset, with no time limit.\n"
		"Off: you start without one. You still get it back by touching the ground or the ball with all four wheels.\n"
		"A time next to it means you had already jumped when you saved the shot, so the flip runs out after that long.\n"
		"Turn it off and on again to remove the time limit.");
	if (scores) {
		cell(6);
		ImGui::TextDisabled("Score");
		tooltip(mastery > 0 ? "Your last 10 tries. Point at a score to see all of them." : "Goals out of tries, or saves out of tries.");
	}
	ImGui::Separator();
	bool boostRowVisible = false;
	ImGuiListClipper clipper(static_cast<int>(view.size())); // Only visible rows cost anything.
	while (clipper.Step()) {
		for (int position = clipper.DisplayStart; position < clipper.DisplayEnd; position++) {
			const size_t i = view[static_cast<size_t>(position)];
			const int row = static_cast<int>(i);
			const auto& shot = (*state.shots)[i];
			ImGui::PushID(row);
			bool ticked = selected[i];
			if (ImGui::Checkbox(("Shot " + shot.number).c_str(), &ticked)) {
				const size_t at = static_cast<size_t>(position); // Ranges follow the list as shown.
				const size_t other = ImGui::GetIO().KeyShift ? std::min(lastClicked, view.size() - 1) : at;
				for (size_t k = std::min(at, other); k <= std::max(at, other); k++) {
					selected[view[k]] = ticked;
				}
				lastClicked = at;
			}
			cell(1);
			const int difficulty = shot.tags.empty() ? -1 : ShotTags::DifficultyOf(ShotTags::Split(shot.tags));
			if (difficulty >= 0) { // A green, yellow or red dot.
				const ImVec2 at = ImGui::GetCursorScreenPos();
				ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(at.x + font * 0.3f, at.y + ImGui::GetFrameHeight() * 0.5f), font * 0.28f,
					ImGui::GetColorU32(DIFFICULTY[difficulty]), 12);
				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + font * 0.9f);
			}
			if (shot.name.empty()) {
				ImGui::TextDisabled("%s", shot.ball.c_str());
			} else {
				const ImVec2 at = ImGui::GetCursorScreenPos(); // Long names must not run into the next column.
				ImGui::PushClipRect(at, ImVec2(at.x + widths[1] - font * (difficulty >= 0 ? 1.4f : 0.5f), at.y + ImGui::GetFrameHeight()), true);
				ImGui::TextUnformatted(shot.name.c_str());
				ImGui::PopClipRect();
			}
			shotPicture(shot, row, mastery);
			cell(2);
			ImGui::PushStyleColor(ImGuiCol_Button, shot.save ? ImVec4(0.65f, 0.40f, 0.10f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_Button));
			if (ImGui::Button(shot.save ? "Save" : "Shot")) {
				host.menuSetShotType({state.shotsRevision, {i}}, !shot.save);
			}
			ImGui::PopStyleColor();
			tooltip(shot.save ? "A goal counts as a miss. Click to make it a shot." : "A goal counts as a success. Click to make it a save.");
			cell(3); ImGui::Text("%d km/h", shot.ballSpeed);
			cell(4);
			ImGui::PushItemFlag(ImGuiItemFlags_Disabled, busy);
			int boost = boostRow == row ? boostValue : shot.boost;
			ImGui::SetNextItemWidth(widths[4] - font);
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
			cell(5);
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
				cell(6);
				const char* word = shot.save ? "saves" : "goals";
				ImGui::Text("%d/%d %s", mastery > 0 ? shot.recentGoals : shot.goals, mastery > 0 ? std::min(shot.tries, 10) : shot.tries, word);
				tooltip(("In total: " + std::to_string(shot.goals) + " " + word + " in " + std::to_string(shot.tries) + " tries").c_str());
			}
			cell(7);
			if (ImGui::Button("Go to")) {
				host.menuGoToShot({state.shotsRevision, {i}});
			}
			cell(8);
			if (row == state.shotOnScreen) {
				ImGui::TextColored(GOOD, "On screen");
			} else if (shot.skipped) {
				ImGui::TextDisabled("Skipped");
			} else if (shot.copy && !variedOn) {
				ImGui::TextDisabled("Left out");
			} else if (mastery > 0 && shot.recentGoals >= mastery) {
				ImGui::TextColored(GOOD, "Learned");
			} else {
				ImGui::TextDisabled(shot.locked ? "Locked" : shot.vary > 0 && variedOn ? "Varied" : "");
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
	checkbox(host, "Only delete shots from this menu", "cpt_disable_delete_on_dpad_down",
		("While frozen on a saved shot, you can also delete it: " + press("cpt_do_checkpoint") + " and hold for half a second.\nTick this so that never happens by accident.").c_str());
	const int training = toInt(host.menuGet("cpt_disable_training")) != 0 ? 2 : toInt(host.menuGet("cpt_training_checkpoints")) != 0 ? 1 : 0;
	const int picked = combo("In Custom Training", {"Freeze and rewind", "Also my saved shots", "Off"}, training,
		"Also my saved shots: save and load your own shots in a training pack. While frozen, your buttons only move through your own shots. While driving, they change the shot of the pack as usual.\nOff: the plugin's buttons do nothing there. Practice plans still work.");
	if (picked >= 0) {
		host.menuSet("cpt_disable_training", picked == 2 ? "1" : "0");
		host.menuSet("cpt_training_checkpoints", picked == 1 ? "1" : "0");
	}
	checkbox(host, "Turn off in workshop maps", "cpt_disable_workshop", "The plugin's buttons do nothing in workshop maps.");

	ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.4f));
	if (ImGui::CollapsingHeader("How to save shots from a replay")) {
		const std::string save = press("cpt_do_checkpoint");
		const std::string copy = press("cpt_copy");
		const std::string paste = press("cpt_paste");
		ImGui::TextWrapped("Open a replay, watch the player with their own camera, and pause at the right moment.");
		ImGui::BulletText("To save the shot in the shot pack you are using, %s.", save.c_str());
		ImGui::BulletText("Or to copy it, %s. You can paste it in a chat.", copy.c_str());
		ImGui::BulletText("To try a copied shot, go to Freeplay and %s.", paste.c_str());
	}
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

// One choice that sets all the variation settings.
void SettingsMenu::variationSection(SettingsMenuHost& host) {
	using namespace Variation;
	Settings now;
	bool any = false;
	for (size_t i = 0; i < NAMES.size(); i++) {
		now[i] = host.menuGet(NAMES[i]);
		any |= i < 4 && toInt(now[i]) != 0;
	}
	int current = Find(now);
	if (customVariation && current != Off) {
		current = Custom;
	}
	const int picked = combo("Training variance", {"Off", "Small", "Medium", "Large", "Custom"}, current,
		"Changes the direction and speed of the ball and your car a little every time,\nso you learn the shot and not just one exact hit.\nThis is for every shot. For only some, select them on the Shots tab and use Edit... > Variation.");
	if (picked >= 0) {
		customVariation = picked == Custom;
		if (picked == Custom ? !any && !Spins(now) : picked != Off) {
			const Settings next = Of(picked == Custom ? Small : static_cast<Amount>(picked));
			for (size_t i = 0; i + 1 < NAMES.size(); i++) {
				host.menuSet(NAMES[i], next[i]);
			}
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

int SettingsMenu::practiceMode(SettingsMenuHost& host) {
	const int mode = toInt(host.menuGet("cpt_practice_mode"));
	if (mode == 0 && toInt(host.menuGet("cpt_randomize_loads")) != 0) {
		return 2; // Set by an older version.
	}
	if (mode == 0 && toInt(host.menuGet("cpt_next_instead_of_reset")) != 0) {
		return 1;
	}
	return std::min(std::max(mode, 0), 3);
}

static const char* const FINISHER = "Shots I missed this session";

static std::string stepLabel(const Trainer::Step& step) {
	return step.finisher() ? FINISHER : QuickTraining::StepName(step);
}

static std::string minutesText(int minutes) {
	return std::to_string(minutes) + (minutes == 1 ? " minute" : " minutes");
}

// Asks for the scores of every shot when this tab opens, and when they may have changed.
void SettingsMenu::refreshShots(SettingsMenuHost& host) {
	const int frame = ImGui::GetFrameCount();
	if (frame - listFrame > 1 || listPresets != state.presets || listUndo != state.canUndoReset) {
		host.menuListShots();
	}
	listFrame = frame;
	listPresets = state.presets;
	listUndo = state.canUndoReset;
}

// Tags to click on and off, with how many shots have them. Returns true if something changed.
// With within, only counts those shot packs, and leaves out the difficulty.
bool SettingsMenu::tagChips(std::vector<std::string>& picked, float right, const std::vector<std::string>* within) {
	const float gap = ImGui::GetFontSize() * 0.35f;
	bool changed = false;
	const auto count = [&](const std::string& tag) {
		return static_cast<int>(std::count_if(state.listed->begin(), state.listed->end(), [&](const SettingsMenuListed& shot) {
			return ShotTags::Has(shot.tags, tag) &&
				(!within || within->empty() || std::find(within->begin(), within->end(), shot.preset) != within->end()); }));
	};
	ShotTags::List used; // Only tags that some shot has.
	for (const auto& shot : *state.listed) {
		for (const auto& tag : shot.tags) {
			if (!ShotTags::Has(used, tag)) {
				used.push_back(tag);
			}
		}
	}
	for (const auto& tag : picked) {
		if (!ShotTags::Has(used, tag)) {
			used.push_back(tag);
		}
	}
	ShotTags::List order;
	const auto place = [&](const std::string& tag) {
		if (ShotTags::Has(used, tag) && !ShotTags::Has(order, tag)) {
			order.push_back(tag);
		}
	};
	for (const char* tag : ShotTags::Difficulty) {
		if (!within || ShotTags::Has(picked, tag)) {
			place(tag);
		}
	}
	const size_t levels = order.size();
	for (const char* tag : ShotTags::Common) place(tag);
	for (const auto& tag : used) {
		if (!TagShots::IsDifficulty(tag)) {
			place(tag);
		}
	}
	float x = 0;
	for (size_t i = 0; i < order.size(); i++) {
		const auto& tag = order[i];
		const std::string label = tag + " (" + std::to_string(count(tag)) + ")";
		const float width = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
		if (i == levels || x + width > right) {
			x = 0;
		}
		if (x > 0) {
			ImGui::SameLine(0, gap);
		}
		x += width + gap;
		const bool on = ShotTags::Has(picked, tag);
		const ImVec4 lit = i < levels ? DIFFICULTY[ShotTags::DifficultyOf({tag})] : ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive);
		const ImVec4 off = i < levels ? ImVec4(lit.x * 0.35f, lit.y * 0.35f, lit.z * 0.35f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
		ImGui::PushStyleColor(ImGuiCol_Button, on ? lit : off);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on ? lit : ImVec4(lit.x * 0.8f, lit.y * 0.8f, lit.z * 0.8f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, lit);
		if (ImGui::Button((label + "###tag " + tag).c_str())) {
			if (on) {
				ShotTags::Remove(picked, tag);
				changed = true;
			} else if (ShotTags::Join(picked).size() + tag.size() + 2 <= ShotInfoStore::MaxNote) {
				picked.push_back(tag);
				changed = true;
			}
		}
		ImGui::PopStyleColor(3);
	}
	return changed;
}

// Shot packs and tags to choose from. Returns true if something changed.
// Cuts a text that is too wide.
static std::string fitText(std::string text, float width) {
	if (ImGui::CalcTextSize(text.c_str()).x <= width) {
		return text;
	}
	while (!text.empty() && ImGui::CalcTextSize((text + "..").c_str()).x > width) {
		while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) { // Whole letters.
			text.pop_back();
		}
		if (!text.empty()) {
			text.pop_back();
		}
	}
	return text + "..";
}

// One list of shot packs. Blocks are lines that open; without blocks it is just the packs.
// Below it, a small button for tags. height is for all of it, 0 for the room there is.
void SettingsMenu::shotPicker(SettingsMenuHost& host, std::vector<std::string>& packs, std::vector<std::string>& tags, float height) {
	const float font = ImGui::GetFontSize();
	const auto picked = [&packs](const std::string& preset) { return std::find(packs.begin(), packs.end(), preset) != packs.end(); };
	const auto pick = [&](const std::string& preset, bool on) {
		if (picked(preset) == on) {
			return;
		}
		if (on) {
			packs.push_back(preset);
		} else {
			packs.erase(std::find(packs.begin(), packs.end(), preset));
		}
	};
	const auto shots = [this](size_t i) { return i < state.presetShots.size() ? state.presetShots[i] : 0; };
	const auto blockAt = [this](size_t i) { return i < state.presetBlocks.size() ? state.presetBlocks[i] : std::string(); };
	const bool blocks = std::any_of(state.presetBlocks.begin(), state.presetBlocks.end(), [](const std::string& b) { return !b.empty(); });
	auto favorites = splitFavorites(host.menuGet("cpt_favorites"));
	favorites.erase(std::remove_if(favorites.begin(), favorites.end(), [this](const std::string& preset) {
		return std::find(state.presets.begin(), state.presets.end(), preset) == state.presets.end(); }), favorites.end());
	const float top = ImGui::GetCursorPosY();
	const float room = height > 0 ? height : ImGui::GetContentRegionAvail().y;
	if (ImGui::SmallButton("All##packs")) {
		for (size_t i = 0; i < state.presets.size(); i++) {
			pick(state.presets[i], shots(i) > 0);
		}
	}
	ImGui::SameLine();
	if (ImGui::SmallButton("None##packs")) {
		packs.clear();
		tags.clear();
	}
	ImGui::SameLine();
	const std::string total = packs.empty() ? tags.empty() ? "None picked" : "By tag" : std::to_string(packs.size()) + " picked";
	ImGui::TextDisabled("%s", total.c_str());

	const bool anyTags = !tags.empty() || (state.listed && std::any_of(state.listed->begin(), state.listed->end(), [](const SettingsMenuListed& shot) {
		return std::any_of(shot.tags.begin(), shot.tags.end(), [](const std::string& tag) { return !TagShots::IsDifficulty(tag); }); }));
	const float below = anyTags ? ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y * 2.0f : 0.0f;
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, font * 0.3f));
	ImGui::BeginChild("pickpacks", ImVec2(0, std::max(room - (ImGui::GetCursorPosY() - top) - below, font * 6.0f)), false, ImGuiWindowFlags_AlwaysUseWindowPadding);
	ImGui::PopStyleVar();
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(ImGui::GetStyle().FramePadding.x, 2.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 3.0f));
	const float right = ImGui::GetWindowContentRegionMax().x;
	const float arrow = blocks ? font * 1.1f : 0.0f; // Room for the arrows, only if there are any.
	// A checkbox, a name that fits, and a quiet number at the end.
	const auto line = [&](const std::string& name, const std::string& id, const std::string& number, float indent, bool on, bool some) {
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
		const float wide = ImGui::CalcTextSize(number.c_str()).x;
		const std::string shown = fitText(name, right - ImGui::GetCursorPosX() - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemInnerSpacing.x - wide - font * 0.6f);
		const ImVec2 at = ImGui::GetCursorScreenPos();
		const bool clicked = ImGui::Checkbox((shown + "##" + id).c_str(), &on);
		if (some) { // Only a part of the block.
			const float box = ImGui::GetFrameHeight(), inset = std::floor(box * 0.3f);
			ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x + inset, at.y + inset), ImVec2(at.x + box - inset, at.y + box - inset), ImGui::GetColorU32(ImGuiCol_CheckMark), 1.0f);
		}
		if (shown != name) {
			tooltip(name.c_str());
		}
		ImGui::SameLine(right - wide);
		ImGui::TextDisabled("%s", number.c_str());
		return clicked;
	};
	const auto packLine = [&](size_t i, float indent) {
		const bool on = picked(state.presets[i]);
		beginDisabled(shots(i) == 0 && !on);
		if (line(presetLabel(state.presets[i]), "pick " + state.presets[i], std::to_string(shots(i)), indent, on, false)) {
			pick(state.presets[i], !on);
		}
		endDisabled();
	};
	if (!favorites.empty()) {
		const auto count = static_cast<size_t>(std::count_if(favorites.begin(), favorites.end(), picked));
		if (line("My favorites", "favorites", std::to_string(favorites.size()), arrow, count == favorites.size(), false)) {
			const bool on = count != favorites.size();
			for (const auto& preset : favorites) {
				pick(preset, on);
			}
		}
		ImGui::Separator();
	}
	for (size_t i = 0; i < state.presets.size();) {
		const std::string block = blockAt(i);
		if (block.empty()) {
			packLine(i++, arrow);
			continue;
		}
		size_t end = i, on = 0, full = 0;
		for (; end < state.presets.size() && PresetBlocks::Same(blockAt(end), block); end++) {
			full += shots(end) > 0 ? 1 : 0;
			on += picked(state.presets[end]) ? 1 : 0;
		}
		const bool open = openBlocks.count(block) > 0;
		const ImVec2 at = ImGui::GetCursorScreenPos();
		if (ImGui::InvisibleButton(("##open " + block).c_str(), ImVec2(arrow, ImGui::GetFrameHeight()))) {
			if (open) {
				openBlocks.erase(block);
			} else {
				openBlocks.insert(block);
			}
		}
		const bool hovered = ImGui::IsItemHovered();
		tooltip(open ? nullptr : "Shows the shot packs in this block, to pick only some.");
		ImGui::RenderArrow(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y + (ImGui::GetFrameHeight() - font) * 0.5f),
			ImGui::GetColorU32(hovered ? ImGuiCol_Text : ImGuiCol_TextDisabled), open ? ImGuiDir_Down : ImGuiDir_Right, 0.7f);
		ImGui::SameLine(0, 0);
		const bool all = full > 0 && on >= full;
		if (line(block, "block " + block, on > 0 && !all ? std::to_string(on) + "/" + std::to_string(full) : std::to_string(full), 0, all, on > 0 && !all)) {
			for (size_t j = i; j < end; j++) {
				pick(state.presets[j], !all && shots(j) > 0);
			}
		}
		for (size_t j = i; open && j < end; j++) {
			packLine(j, arrow * 1.6f);
		}
		i = end;
	}
	ImGui::PopStyleVar(2);
	ImGui::EndChild();
	if (!anyTags) {
		return;
	}
	std::string names;
	for (const auto& tag : tags) {
		names += (names.empty() ? "" : ", ") + tag;
	}
	const std::string label = tags.empty() ? "+ Tags" : fitText("Tags: " + names, ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x * 2.0f);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(tags.empty() ? ImGuiCol_TextDisabled : ImGuiCol_Text));
	if (ImGui::SmallButton((label + "###tags").c_str())) {
		ImGui::OpenPopup("pick tags");
	}
	ImGui::PopStyleColor(2);
	tooltip(tags.empty() ? "Optional. Plays only the shots with certain tags, like Wall or Flick." : names.c_str());
	if (ImGui::BeginPopup("pick tags")) {
		ImGui::TextUnformatted("Only shots with one of these tags");
		ImGui::TextDisabled("%s", packs.empty() ? "From all your shot packs" : "From the shot packs you picked");
		ImGui::Spacing();
		if (state.listed) {
			tagChips(tags, font * 34.0f, &packs);
		}
		ImGui::Spacing();
		if (ImGui::Button("Done##tags")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		beginDisabled(tags.empty());
		if (ImGui::Button("No tags")) {
			tags.clear();
		}
		endDisabled();
		ImGui::EndPopup();
	}
}

// How hard the shots may get. Everything up to it is lit, because easier shots always join in.
void SettingsMenu::capPicker(int& cap, float width) {
	static const char* names[] = {"Easy only", "Up to medium", "Up to hard"};
	static const char* help[] = {"Only easy shots.", "Easy and medium shots.", "Every shot, from easy to hard."};
	const float gap = ImGui::GetStyle().ItemSpacing.x;
	for (int i = 0; i < 3; i++) {
		const ImVec4 lit(DIFFICULTY[i].x * 0.75f, DIFFICULTY[i].y * 0.75f, DIFFICULTY[i].z * 0.75f, 1.0f);
		const ImVec4 off = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
		ImGui::PushStyleColor(ImGuiCol_Button, i <= cap ? lit : off);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, i <= cap ? lit : ImVec4(lit.x * 0.7f, lit.y * 0.7f, lit.z * 0.7f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, lit);
		if (width <= 0 && i > 0) {
			ImGui::SameLine(0, gap);
		}
		if (ImGui::Button((std::string(names[i]) + "##cap").c_str(), ImVec2(std::max(width, 0.0f), 0))) {
			cap = i;
		}
		ImGui::PopStyleColor(3);
		tooltip((std::string(help[i]) + "\nThis comes from the Easy, Medium and Hard tags. Shots without one count as medium,\nunless the name of the shot pack says otherwise.").c_str());
	}
}

void SettingsMenu::startButton(const char* label, bool ready, const std::function<void()>& start, float width) {
	const float font = ImGui::GetFontSize();
	beginDisabled(!ready);
	ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
	const bool clicked = ImGui::Button(label, ImVec2(width != 0 ? width : font * 18.0f, font * 2.0f));
	ImGui::PopStyleColor();
	if (clicked) {
		start();
	}
	endDisabled();
	tooltip("Takes you to Freeplay by itself. The training moves on when a try ends.");
}

static void columnTitle(const char* number, const char* text) {
	const float font = ImGui::GetFontSize();
	const float y = ImGui::GetCursorPosY();
	ImGui::SetWindowFontScale(2.0f);
	ImGui::TextColored(HEADING, "%s", number);
	ImGui::SetWindowFontScale(1.0f);
	ImGui::SameLine(font * 2.2f);
	ImGui::SetCursorPosY(y + font * 0.7f);
	ImGui::TextUnformatted(text);
	ImGui::SetCursorPosY(y + font * 2.5f);
}

// Four columns and go. Nothing is saved, except the choices for next time.
void SettingsMenu::quickSection(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	const auto exists = [this](const std::string& preset) {
		return std::find(state.presets.begin(), state.presets.end(), preset) != state.presets.end();
	};
	if (!quickReady || !std::all_of(quick.packs.begin(), quick.packs.end(), exists)) { // Renamed or deleted packs too.
		quickReady = true;
		quick = state.quick;
		quickTags = ShotTags::Split(quick.tags);
		quickTags.erase(std::remove_if(quickTags.begin(), quickTags.end(), TagShots::IsDifficulty), quickTags.end()); // There is a limit for those.
		quick.packs.erase(std::remove_if(quick.packs.begin(), quick.packs.end(), [&](const std::string& p) { return !exists(p); }), quick.packs.end());
		if (quick.packs.empty() && quickTags.empty()) { // The one in use, or the first one with shots.
			for (size_t i = 0; i < state.presets.size() && i < state.presetShots.size(); i++) {
				if (state.presetShots[i] > 0 && (quick.packs.empty() || state.presets[i] == state.currentPreset)) {
					quick.packs = {state.presets[i]};
				}
			}
		}
	}
	if (countedList != state.listed.get() || countedPacks != quick.packs || countedTags != quickTags || countedCap != quick.cap) {
		countedList = state.listed.get();
		countedPacks = quick.packs;
		countedTags = quickTags;
		countedCap = quick.cap;
		quickCounts = {};
		const std::string* last = nullptr;
		bool whole = false;
		for (const auto& shot : state.listed ? *state.listed : std::vector<SettingsMenuListed>()) {
			if (!last || *last != shot.preset) { // They are in order.
				whole = quick.packs.empty() ? !quickTags.empty() : std::find(quick.packs.begin(), quick.packs.end(), shot.preset) != quick.packs.end();
			}
			last = &shot.preset;
			if (whole && (quickTags.empty() || TagShots::Match(shot.tags, quickTags, false)) &&
				(quick.cap >= 2 || TagShots::Level(ShotTags::Join(shot.tags), shot.preset) <= quick.cap)) {
				quickCounts.add(shot.kind);
			}
		}
	}
	const auto& counts = quickCounts;
	const int type = quick.type >= 0 ? quick.type : QuickTraining::Suggested(counts);

	const float gap = ImGui::GetStyle().ItemSpacing.x;
	const float avail = ImGui::GetContentRegionAvail().x;
	const bool wide = avail >= font * 50.0f; // Otherwise two rows of two.
	const float tall = wide ? std::min(std::max(ImGui::GetContentRegionAvail().y - font * 9.0f, font * 25.0f), font * 38.0f) : font * 19.5f;
	const float shares[] = {1.1f, 1.45f, 0.95f, 1.3f};
	const auto column = [&](int i) {
		const float width = wide ? std::floor((avail - gap * 3.0f) * shares[i] / 4.8f) : std::floor((avail - gap) / 2.0f);
		if (wide ? i > 0 : i % 2 == 1) {
			ImGui::SameLine();
		}
		ImGui::BeginChild(("quick" + std::to_string(i)).c_str(), ImVec2(width, tall), true);
	};

	column(0);
	columnTitle("1", "What");
	const int shown[] = {counts.fresh, counts.inconsistent, counts.all(), counts.all()};
	static const char* about[] = {"never trained", "often missed", "in random order", "easy to hard"};
	ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
	for (int i = 0; i < QuickTraining::TYPES; i++) {
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(i == type ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
		const std::string label = std::string(QuickTraining::Name(i)) + "\n" + std::to_string(shown[i]) + (i == QuickTraining::Full ? ", " : " ") + about[i] + "###type" + std::to_string(i);
		if (ImGui::Button(label.c_str(), ImVec2(-1.0f, font * 3.2f))) {
			quick.type = i;
		}
		ImGui::PopStyleColor();
		tooltip(QuickTraining::About(i));
	}
	ImGui::PopStyleVar();
	ImGui::EndChild();

	column(1);
	columnTitle("2", "Shots");
	shotPicker(host, quick.packs, quickTags, 0);
	ImGui::EndChild();

	column(2);
	columnTitle("3", "Details");
	ImGui::TextDisabled("Minutes");
	const float quarter = std::floor((ImGui::GetContentRegionAvail().x - font * 0.9f) / 4.0f);
	for (int minutes : QuickTraining::MINUTES) {
		if (minutes != QuickTraining::MINUTES[0]) {
			ImGui::SameLine(0, font * 0.3f);
		}
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(minutes == quick.minutes ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ImGui::GetStyle().FramePadding.y));
		if (ImGui::Button((std::to_string(minutes) + "##minutes").c_str(), ImVec2(quarter, 0))) {
			quick.minutes = minutes;
		}
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
	}
	ImGui::Dummy(ImVec2(0, font * 0.6f));
	ImGui::TextDisabled("Difficulty");
	capPicker(quick.cap, ImGui::GetContentRegionAvail().x);
	if (type == QuickTraining::Full && quick.cap > 0) {
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("Starts with the easiest shots and ends with a mix of all of them.");
		ImGui::PopStyleColor();
	}
	ImGui::EndChild();

	column(3);
	columnTitle("4", "Your training");
	quick.tags = ShotTags::Join(quickTags);
	auto chosen = quick;
	chosen.type = type;
	const auto plan = QuickTraining::Make(chosen, counts);
	const bool ready = state.listed && QuickTraining::CanStart(type, counts);
	const bool full = type == QuickTraining::Full;
	bool usualVary = false; // The setting for every try.
	for (const char* cvar : {"cpt_variance_ball_dir", "cpt_variance_ball_spd", "cpt_variance_car_dir", "cpt_variance_car_spd"}) {
		usualVary = usualVary || toInt(host.menuGet(cvar)) != 0;
	}
	const bool usualMirror = host.menuGet("cpt_mirror_loads") == "1";
	const float buttons = font * 4.0f + ImGui::GetStyle().ItemSpacing.y;
	const float switches = ImGui::GetFrameHeightWithSpacing() * 2.0f;
	const float bottom = ImGui::GetWindowContentRegionMax().y - buttons;
	ImGui::BeginChild("what", ImVec2(0, std::max(bottom - switches - font * 0.5f - ImGui::GetCursorPosY(), font * 6.0f)), false);
	if (!state.listed) {
		ImGui::TextDisabled("Counting your shots...");
	} else if (!ready) {
		ImGui::PushStyleColor(ImGuiCol_Text, WARN);
		ImGui::TextWrapped("%s", counts.all() > 0 ? "No inconsistent shots here. Train new shots first: the ones you often miss show up by themselves." :
			quick.packs.empty() && quickTags.empty() ? "Pick your shots in step 2 first." :
			quick.cap < 2 || !quickTags.empty() ? "No shots fit. Pick more shot packs, fewer tags or a higher difficulty." :
			"No shots in there yet. Pick another shot pack, or add shots on the Shots tab.");
		ImGui::PopStyleColor();
	} else {
		for (const auto& step : plan.steps) {
			std::string what = step.which == Practice::EasyShots ? "Easiest shots" : step.which == Practice::EveryShot ? "Random shots" :
				step.which == Practice::NewShots && counts.fresh == 0 ? "Least trained shots" :
				step.which == Practice::InconsistentShots && counts.inconsistent == 0 ? "The ones you just missed" : QuickTraining::WhichName(step.which);
			const bool varies = step.vary > 0 || (step.vary < 0 && usualVary);
			what += step.vary > 1 ? ", more variation" : step.vary == 1 ? ", a little variation" : varies ? ", with variation" : "";
			what += step.mirror == 1 || (step.mirror < 0 && usualMirror) ? ", both sides" : "";
			ImGui::TextDisabled("%d min", step.minutes);
			ImGui::SameLine(font * 3.7f);
			ImGui::TextWrapped("%s", what.c_str());
		}
	}
	ImGui::EndChild();
	const auto toggle = [&](const char* label, int& choice, bool usual, const char* help) {
		bool on = choice < 0 ? full || usual : choice == 1;
		if (ImGui::Checkbox(label, &on)) {
			choice = !on ? 0 : full || usual ? -1 : 1;
		}
		tooltip(help);
	};
	toggle("Variation", quick.vary, usualVary, "Changes the ball and your car a little on every try. A full session only does it near the end.");
	toggle("Mirroring", quick.mirror, usualMirror, "Sometimes plays the shot from the other side. A full session only does it near the end.");
	ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), bottom));
	startButton("START TRAINING", ready, [&] { host.menuStartQuick(chosen, plan); }, -1.0f);
	beginDisabled(!ready || drafting);
	if (ImGui::Button("Customize...", ImVec2(-1.0f, font * 2.0f))) {
		setDraft(plan, plan.name);
	}
	endDisabled();
	tooltip(drafting ? "You have a new plan that isn't saved yet. Save or discard it on My plans first." :
		"Opens it on My plans, to change every step. You can save it as your own plan there.");
	ImGui::EndChild();
}

// A new plan that only exists here until it's saved.
void SettingsMenu::setDraft(const Trainer::Plan& plan, const std::string& name) {
	draft = plan;
	draft.program.clear();
	draft.done = 0;
	std::string free = name;
	for (int n = 2; std::any_of(state.plans.begin(), state.plans.end(), [&free](const Trainer::Plan& p) { return p.name == free; }); n++) {
		free = name.substr(0, Trainer::MaxPlanName - 3) + " " + std::to_string(n);
	}
	draft.name = free;
	std::snprintf(planName, sizeof(planName), "%s", draft.name.c_str());
	drafting = onDraft = true;
	customTab = 1;
}

// For a plan. Returns true if one was added.
bool SettingsMenu::trainingPopup(std::vector<Trainer::Step>& steps) {
	SettingsMenuTraining pack;
	if (!pickTraining("Add a training pack", "The plan opens the training pack for you, and goes on by itself when the time is up.", false, pack)) {
		return false;
	}
	steps.push_back({"", 1, 5, pack.code, pack.name});
	return true;
}

// Tags for one step. The shots come from every preset, and none are copied.
bool SettingsMenu::tagsPopup(std::vector<Trainer::Step>& steps) {
	if (!ImGui::BeginPopupModal("Shots with certain tags", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return false;
	}
	const float right = ImGui::GetFontSize() * 40.0f;
	bool changed = false;
	ImGui::TextUnformatted("Click the tags to practice. The shots come from all your shot packs.");
	ImGui::Spacing();
	const bool listed = state.listed != nullptr;
	const auto count = [this](const ShotTags::List& tags, bool all) {
		int shots = 0;
		for (const auto& shot : *state.listed) {
			shots += TagShots::Match(shot.tags, tags, all) ? 1 : 0;
		}
		return shots;
	};
	if (!listed) {
		ImGui::TextDisabled("Looking for your tags...");
	} else {
		tagChips(pickedTags, right);
		if (std::none_of(state.listed->begin(), state.listed->end(), [](const SettingsMenuListed& shot) { return !shot.tags.empty(); })) {
			ImGui::PushTextWrapPos(right);
			ImGui::TextWrapped("None of your shots have tags yet. On the Shots tab, select some shots, open \"Edit this shot\" and click their tags.");
			ImGui::PopTextWrapPos();
		}
		ImGui::Spacing();
		const auto others = std::count_if(pickedTags.begin(), pickedTags.end(), [](const std::string& t) { return !TagShots::IsDifficulty(t); });
		if (others > 1) {
			ImGui::Checkbox("Only shots that have all of these tags", &allTags);
			tooltip("Off: a shot needs at least one of them.\nEasy, Medium and Hard always narrow it down.");
		}
		if (pickedTags.empty()) {
			ImGui::TextDisabled("Nothing picked yet");
		} else {
			std::vector<std::string> from;
			for (const auto& shot : *state.listed) {
				if (TagShots::Match(shot.tags, pickedTags, allTags) && std::find(from.begin(), from.end(), shot.preset) == from.end()) {
					from.push_back(shot.preset);
				}
			}
			const int shots = count(pickedTags, allTags);
			ImGui::PushTextWrapPos(right);
			if (shots == 0) {
				ImGui::TextColored(WARN, "No shot has this combination. Pick fewer tags.");
			} else {
				ImGui::Text("%s\n%d %s from %d %s", TagShots::Text(ShotTags::Join(pickedTags), allTags).c_str(), shots, shots == 1 ? "shot" : "shots",
					static_cast<int>(from.size()), from.size() == 1 ? "shot pack" : "shot packs");
			}
			ImGui::PopTextWrapPos();
		}
	}
	ImGui::TextDisabled("Shots you tag later join in by themselves.");
	ImGui::Spacing();
	beginDisabled(!listed || pickedTags.empty() || count(pickedTags, allTags) == 0);
	if (ImGui::Button("Use these shots")) {
		if (tagsRow >= steps.size()) {
			steps.push_back({"", Practice::Random, 5});
			tagsRow = steps.size() - 1;
		}
		auto& step = steps[tagsRow];
		if (step.finisher() || step.pack()) {
			step.mode = Practice::Random;
		}
		step.preset.clear();
		step.packs.clear();
		step.code.clear();
		step.tags = ShotTags::Join(pickedTags);
		step.all = allTags;
		changed = true;
		ImGui::CloseCurrentPopup();
	}
	endDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel##tags")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	return changed;
}

// Picks a training pack of the game: a favorite, one of your own, or any code.
bool SettingsMenu::pickTraining(const char* popup, const char* text, bool import, SettingsMenuTraining& picked) {
	if (!ImGui::BeginPopupModal(popup, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return false;
	}
	const float font = ImGui::GetFontSize();
	bool added = false;
	const auto add = [&](const SettingsMenuTraining& pack) {
		picked = pack;
		added = true;
		ImGui::CloseCurrentPopup();
	};
	ImGui::TextUnformatted(text);
	ImGui::Spacing();
	ImGui::SetNextItemWidth(font * 26.0f);
	ImGui::InputTextWithHint("##trainingsearch", "Search, or paste the code of any pack", trainingSearch, sizeof(trainingSearch));
	const std::string code = Trainer::PackCode(trainingSearch);
	const bool listed = state.training != nullptr;
	ImGui::BeginChild("traininglist", ImVec2(font * 42.0f, font * 18.0f), true);
	if (!code.empty()) {
		SettingsMenuTraining known{code, code};
		if (listed) {
			for (const auto& pack : *state.training) {
				if (pack.code == code) {
					known = pack;
				}
			}
		}
		if (ImGui::Button(((import ? "Import " : "Add ") + known.name).c_str())) {
			add(known);
		}
		if (import && known.file.empty()) {
			ImGui::Spacing();
			ImGui::TextWrapped("If the game has no copy of this pack yet, it opens for a few seconds. Then you are back in Freeplay with its shots.");
		}
	} else if (!listed) {
		ImGui::TextDisabled("Looking for your favorites...");
	} else {
		int shown = 0;
		for (const bool own : {false, true}) {
			bool title = false;
			for (size_t i = 0; i < state.training->size(); i++) {
				const auto& pack = (*state.training)[i];
				if (pack.own != own || !containsText(pack.name, trainingSearch) || (!import && pack.code.empty())) {
					continue;
				}
				if (!title) {
					ImGui::TextColored(HEADING, own ? "Packs you made" : "Your favorites");
					title = true;
				}
				shown++;
				ImGui::PushID(static_cast<int>(i));
				if (ImGui::Selectable("##training", false, 0, ImVec2(font * 38.0f, 0))) {
					add(pack);
				}
				ImGui::SameLine(font * 1.0f);
				ImGui::TextUnformatted(pack.name.c_str());
				ImGui::SameLine(font * 33.0f);
				ImGui::TextDisabled(pack.shots == 1 ? "%d shot" : "%d shots", pack.shots);
				ImGui::PopID();
			}
		}
		if (shown == 0) {
			ImGui::TextWrapped(state.training->empty() ?
				"No favorites found. In the game, open a training pack and add it to your favorites, or paste a code above." :
				"Nothing found with that name.");
		}
	}
	ImGui::EndChild();
	ImGui::TextDisabled(import ? "Every shot starts with 100 boost. You can change that for all of them on the Shots tab." :
		"Packs you made are only here after you published them in the game.");
	if (ImGui::Button("Cancel")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	return added;
}

// Several shot packs, and tags, for one step.
bool SettingsMenu::packsStepPopup(SettingsMenuHost& host, std::vector<Trainer::Step>& steps) {
	const float font = ImGui::GetFontSize();
	ImGui::SetNextWindowSize(ImVec2(font * 36.0f, 0));
	if (!ImGui::BeginPopupModal("Choose the shots", nullptr, ImGuiWindowFlags_NoResize)) {
		return false;
	}
	bool changed = false;
	ImGui::TextUnformatted("Pick one or more shot packs for this step.");
	shotPicker(host, stepPacks, stepTags, font * 20.0f);
	ImGui::Spacing();
	ImGui::TextDisabled("Difficulty");
	capPicker(stepCap, 0);
	ImGui::Spacing();
	beginDisabled(stepPacks.empty() && stepTags.empty());
	if (ImGui::Button("Use these shots")) {
		if (tagsRow >= steps.size()) {
			steps.push_back({"", Practice::Random, 5});
			tagsRow = steps.size() - 1;
		}
		auto& step = steps[tagsRow];
		step.preset.clear();
		step.code.clear();
		step.packs = stepPacks;
		step.tags = ShotTags::Join(stepTags);
		step.cap = stepCap;
		step.tidy();
		changed = true;
		ImGui::CloseCurrentPopup();
	}
	endDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel##packs")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
	return changed;
}

// The steps of the plan in use. Returns true if something changed.
bool SettingsMenu::planSteps(SettingsMenuHost& host, std::vector<Trainer::Step>& steps) {
	static const char* modes[] = {"Same shot again", "Next one in the pack", "Random", "Ones I miss more often"};
	const float font = ImGui::GetFontSize();
	bool changed = false;
	static const char* tagModes[] = {"Same shot again", "In order, every pack", "Random", "Ones I miss more often"};
	bool pickTags = false;
	const auto openTags = [&](size_t row) {
		tagsRow = row;
		pickedTags = row < steps.size() ? ShotTags::Split(steps[row].tags) : std::vector<std::string>();
		allTags = row < steps.size() && steps[row].all;
		host.menuListShots();
		pickTags = true;
	};
	bool pickPacks = false;
	const auto openPacks = [&](size_t row) {
		tagsRow = row;
		stepPacks.clear();
		stepTags.clear();
		stepCap = 2;
		if (row < steps.size()) {
			stepCap = steps[row].cap;
			stepPacks = steps[row].packs;
			stepTags = ShotTags::Split(steps[row].tags);
			if (!steps[row].preset.empty()) {
				stepPacks = {steps[row].preset};
			}
		}
		pickPacks = true;
	};
	int remove = -1, up = -1;
	const float moveAt = font * 1.6f, whatAt = font * 5.4f, howAt = font * 18.3f, learnAt = font * 30.4f, varyAt = font * 39.0f, mirrorAt = font * 45.8f, minutesAt = font * 50.8f, removeAt = font * 57.6f;
	const std::string usual = std::to_string(toInt(host.menuGet("cpt_mastery")));
	const std::string usualText = usual == "0" ? "Usual (never)" : "Usual (" + usual + "/10)";
	if (!steps.empty()) {
		const std::pair<float, const char*> titles[] = {{moveAt, "Move"}, {whatAt, "What"}, {howAt, "How"}, {learnAt, "Learned at"}, {varyAt, "Training\nvariance"}, {mirrorAt, "Random\nmirroring"}, {minutesAt, "Minutes"}};
		for (const auto& title : titles) {
			ImGui::SameLine(title.first);
			ImGui::TextDisabled("%s", title.second);
		}
	}
	for (size_t i = 0; i < steps.size(); i++) {
		auto& step = steps[i];
		const int row = static_cast<int>(i);
		ImGui::PushID(row);
		ImGui::AlignTextToFramePadding();
		ImGui::Text("%d", row + 1);
		ImGui::SameLine(moveAt);
		beginDisabled(i == 0);
		if (ImGui::ArrowButton("##up", ImGuiDir_Up)) {
			up = row;
		}
		endDisabled();
		tooltip("Do this step earlier.");
		ImGui::SameLine(0, font * 0.2f);
		beginDisabled(i + 1 == steps.size());
		if (ImGui::ArrowButton("##down", ImGuiDir_Down)) {
			up = row + 1;
		}
		endDisabled();
		tooltip("Do this step later.");
		ImGui::SameLine(whatAt);
		ImGui::SetNextItemWidth(font * 12.5f);
		if (ImGui::BeginCombo("##preset", (step.finisher() ? FINISHER : QuickTraining::Source(step)).c_str(), ImGuiComboFlags_HeightLarge)) {
			if (ImGui::Selectable(FINISHER, step.finisher()) && !step.finisher()) {
				step.preset.clear();
				step.packs.clear();
				step.cap = 2;
				step.which = 0;
				step.code.clear();
				step.tags.clear();
				step.mode = 1;
				changed = true;
			}
			if (ImGui::Selectable("Choose shots...", !step.packs.empty() || step.cap < 2)) {
				openPacks(i);
			}
			if (ImGui::Selectable("Shots with certain tags...", step.tagged() && step.packs.empty())) {
				openTags(i);
			}
			ImGui::Separator();
			for (const auto& preset : state.presets) {
				blockTitle(static_cast<size_t>(&preset - state.presets.data()));
				if (ImGui::Selectable(presetLabel(preset).c_str(), preset == step.preset) && preset != step.preset) {
					step.preset = preset;
					step.packs.clear();
					step.cap = 2;
					step.code.clear();
					step.tags.clear();
					changed = true;
				}
			}
			ImGui::EndCombo();
		}
		if (!step.packs.empty()) {
			std::string names;
			for (const auto& preset : step.packs) {
				names += presetLabel(preset) + "\n";
			}
			tooltip((names + (step.tagged() ? "Only shots with " + TagShots::Text(step.tags, step.all) + "\n" : "") +
				"Pick \"Choose shots...\" again to change them.").c_str());
		} else if (step.tagged()) {
			tooltip(("Every shot with these tags, from all your shot packs:\n" + stepLabel(step) + "\nPick \"Shots with certain tags...\" again to change them.").c_str());
		}
		ImGui::SameLine(howAt);
		if (step.pack()) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("Training pack");
			tooltip(("Opens by itself. Code: " + step.code).c_str());
		} else if (step.finisher()) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled("Until each is fixed");
			tooltip("From every shot pack you played. A shot is fixed when you make it twice in a row.\nEnds early when all of them are fixed.");
		} else {
			const char* const* names = step.packs.empty() && !step.tagged() ? modes : tagModes;
			ImGui::SetNextItemWidth(font * 11.7f);
			if (ImGui::BeginCombo("##how", step.which != 0 ? QuickTraining::WhichName(step.which) : names[step.mode], ImGuiComboFlags_HeightLarge)) {
				for (int mode = 0; mode < 4; mode++) {
					if (ImGui::Selectable(names[mode], step.which == 0 && mode == step.mode)) {
						changed = changed || step.which != 0 || step.mode != mode;
						step.which = 0;
						step.mode = mode;
					}
				}
				ImGui::Separator();
				const std::pair<Practice::Which, const char*> kinds[] = {
					{Practice::EasyShots, "The easy ones, to warm up. By their tags, or else by the name of the shot pack and your goals."},
					{Practice::NewShots, "Shots you have never trained, easy ones first. If there are none left, those you trained least."},
					{Practice::InconsistentShots, "Shots you often miss: less than 6 of the last 10 went well. If there are none, every shot."},
					{Practice::KnownShots, "Shots you make at least 6 of 10 times. If there are none, every shot."}};
				for (const auto& kind : kinds) {
					if (ImGui::Selectable(QuickTraining::WhichName(kind.first), step.which == kind.first) && step.which != kind.first) {
						step.which = kind.first;
						step.mode = kind.first == Practice::InconsistentShots ? Practice::WeakShots : kind.first == Practice::KnownShots ? Practice::Random : Practice::InOrder;
						changed = true;
					}
					tooltip(kind.second);
				}
				ImGui::EndCombo();
			}
		}
		ImGui::SameLine(learnAt);
		if (step.pack() || step.finisher()) {
			ImGui::AlignTextToFramePadding();
			ImGui::TextDisabled(step.pack() ? "Time only" : "Twice in a row");
		} else {
			const auto label = [&usualText](int goals) {
				return goals < 0 ? usualText : goals == 0 ? std::string("Never") : std::to_string(goals) + " of 10";
			};
			ImGui::SetNextItemWidth(font * 8.3f);
			if (ImGui::BeginCombo("##learn", label(step.learn).c_str(), ImGuiComboFlags_HeightLarge)) {
				for (int goals = -1; goals <= Trainer::MaxLearn; goals++) {
					if (ImGui::Selectable(label(goals).c_str(), goals == step.learn) && goals != step.learn) {
						step.learn = goals;
						changed = true;
					}
				}
				ImGui::EndCombo();
			}
			tooltip("Goals or saves in the last 10 tries to learn a shot in this step. Learned shots make way for the others.\n"
				"Pick less for hard shots and more for easy ones. \"Usual\" is the setting under Your progress.");
		}
		if (!step.pack()) {
			static const char* amounts[] = {"Usual", "Off", "Small", "Medium", "Large"};
			ImGui::SameLine(varyAt);
			ImGui::SetNextItemWidth(font * 6.5f);
			int vary = step.vary + 1;
			if (ImGui::Combo("##stepvary", &vary, amounts, 5)) {
				step.vary = vary - 1;
				changed = true;
			}
			tooltip("How much the ball and the car change on every try of this step.\nOff: exactly as saved. \"Usual\" is the setting under Every try.");
			ImGui::SameLine(mirrorAt + font * 1.3f);
			bool mirror = step.mirror < 0 ? host.menuGet("cpt_mirror_loads") == "1" : step.mirror == 1;
			if (ImGui::Checkbox("##mirror", &mirror)) {
				step.mirror = mirror ? 1 : 0;
				changed = true;
			}
			tooltip("Randomly mirrors the shots of this step, so you practice both sides.\nOther steps keep their own choice.");
		}
		ImGui::SameLine(minutesAt);
		int minutes = minutesRow == row ? minutesValue : step.minutes;
		bool touched = false, busy = false;
		ImGui::PushButtonRepeat(true); // Hold to go faster.
		const ImVec2 square(ImGui::GetFrameHeight(), 0);
		if (ImGui::Button("-", square)) {
			minutes = std::max(minutes - 1, 1);
			touched = true;
		}
		busy |= ImGui::IsItemActive();
		ImGui::SameLine(0, font * 0.2f);
		ImGui::SetNextItemWidth(font * 2.4f);
		touched |= ImGui::InputInt("##minutes", &minutes, 0, 0);
		busy |= ImGui::IsItemActive();
		ImGui::SameLine(0, font * 0.2f);
		if (ImGui::Button("+", square)) {
			minutes = std::min(minutes + 1, Trainer::MaxMinutes);
			touched = true;
		}
		busy |= ImGui::IsItemActive();
		ImGui::PopButtonRepeat();
		if (touched) {
			minutesRow = row;
			minutesValue = minutes;
		}
		if (minutesRow == row && !busy) { // Saved once, not on every click while holding.
			step.minutes = std::min(std::max(minutesValue, 1), Trainer::MaxMinutes);
			changed = true;
			minutesRow = -1;
		}
		ImGui::SameLine(removeAt);
		if (ImGui::Button("Remove")) {
			remove = row;
		}
		ImGui::PopID();
	}
	if (up > 0) {
		std::swap(steps[up], steps[up - 1]);
		changed = true;
	}
	if (remove >= 0) {
		steps.erase(steps.begin() + remove);
		changed = true;
	}
	beginDisabled(steps.size() >= Trainer::MaxSteps);
	if (ImGui::Button("Add step...")) {
		ImGui::OpenPopup("add step");
	}
	endDisabled();
	tooltip(steps.size() >= Trainer::MaxSteps ? "This plan is full." : nullptr);
	bool pickPack = false;
	if (ImGui::BeginPopup("add step")) {
		if (ImGui::MenuItem("Shot pack")) {
			steps.push_back({state.currentPreset, 1, 5});
			changed = true;
		}
		tooltip("Plays a shot pack for some minutes. Choose which one in the list.");
		if (ImGui::MenuItem("Choose shots...")) {
			openPacks(steps.size());
		}
		tooltip("Plays the shots of all the shot packs you pick.");
		if (ImGui::MenuItem("Shots with certain tags...")) {
			openTags(steps.size());
		}
		tooltip("Practices every shot with the tags you pick, from all your shot packs.");
		if (ImGui::MenuItem("Training pack...")) {
			trainingSearch[0] = 0;
			host.menuListTraining();
			pickPack = true;
		}
		tooltip("Takes you to a training pack of the game for some minutes, then goes on with the plan.");
		if (ImGui::MenuItem("Finisher (shots I missed)")) {
			steps.push_back({"", 1, 5});
			changed = true;
		}
		tooltip("Brings back the shots you missed this session, from every shot pack you played.");
		ImGui::EndPopup();
	}
	if (pickPack) {
		ImGui::OpenPopup("Add a training pack");
	}
	if (pickTags) {
		ImGui::OpenPopup("Shots with certain tags");
	}
	changed |= trainingPopup(steps);
	if (pickPacks) {
		ImGui::OpenPopup("Choose the shots");
	}
	changed |= tagsPopup(steps);
	changed |= packsStepPopup(host, steps);
	int total = 0;
	for (const auto& step : steps) {
		total += step.minutes;
	}
	ImGui::SameLine();
	ImGui::TextDisabled("%s in total", minutesText(total).c_str());
	return changed;
}

void SettingsMenu::planRunning(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	const auto& plan = state.playing;
	heading(((state.planPaused ? "Paused: " : "Now training: ") + plan.name).c_str());
	if (!plan.about.empty()) {
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextUnformatted(plan.about.c_str());
		ImGui::PopTextWrapPos();
		ImGui::Spacing();
	}
	for (size_t i = 0; i < plan.steps.size(); i++) {
		const auto& step = plan.steps[i];
		const std::string line = std::to_string(i + 1) + "  " + stepLabel(step) + ", " + minutesText(step.minutes);
		if (i == state.planStep) {
			ImGui::TextColored(GOOD, "%s", line.c_str());
			const int played = state.planSeconds / 60;
			ImGui::ProgressBar(std::min(1.0f, state.planSeconds / (step.minutes * 60.0f)), ImVec2(font * 24.0f, 0),
				(std::to_string(played) + " of " + minutesText(step.minutes)).c_str());
		} else if (i < state.planStep) {
			ImGui::TextDisabled("%s, done", line.c_str());
		} else {
			ImGui::TextUnformatted(line.c_str());
		}
	}
	ImGui::Spacing();
	if (state.planTries > 0) {
		ImGui::Text("So far: %d of %d tries, %d%%. Missed shots left to fix: %d.", state.planGoals, state.planTries,
			state.planGoals * 100 / state.planTries, state.missed);
	}
	if (state.planTravelling) {
		ImGui::TextDisabled("Taking you there now...");
	}
	if (state.planPaused) {
		if (ImGui::Button("Continue")) {
			host.menuResumePlan();
		}
		tooltip("Takes you back to this step.");
	} else if (ImGui::Button("Skip to the next step")) {
		host.menuSkipStep();
	}
	ImGui::SameLine();
	if (ImGui::Button("Stop")) {
		host.menuStartPlan(false);
	}
	ImGui::TextDisabled(state.planPaused ? "You left, so your training is waiting for you." :
		"Close this menu and drive. Only the time you are practicing counts.");
}

void SettingsMenu::importButton(SettingsMenuHost& host, const char* label) {
	if (ImGui::Button(label)) {
		importPath[0] = '\0';
		ImGui::OpenPopup("Import");
	}
	tooltip("Adds shots or plans that someone sent you, from a file or copied text.");
	importPopup(host);
}

void SettingsMenu::importPopup(SettingsMenuHost& host) {
	if (ImGui::BeginPopupModal("Import", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		const float font = ImGui::GetFontSize();
		if (ImGui::IsWindowAppearing()) {
			host.menuListFolder(SettingsMenuFolder::Downloads);
		}
		ImGui::TextUnformatted("Click the file you got:");
		const std::pair<const char*, const char*> places[] = {{"Downloads", SettingsMenuFolder::Downloads},
			{"Desktop", SettingsMenuFolder::Desktop}, {"Documents", SettingsMenuFolder::Documents}, {"This PC", SettingsMenuFolder::ThisPC}};
		for (const auto& place : places) {
			if (ImGui::Button(place.first)) {
				host.menuListFolder(place.second);
			}
			ImGui::SameLine();
		}
		const auto folder = state.folder; // Stays the same one while it is drawn.
		beginDisabled(!folder || folder->up.empty());
		if (ImGui::Button("Up")) {
			host.menuListFolder(folder->up);
		}
		endDisabled();
		tooltip("The folder that this one is in.");
		ImGui::TextDisabled("%s", folder ? folder->path.c_str() : "Looking...");
		ImGui::BeginChild("importfiles", ImVec2(font * 42.0f, font * 14.0f), true);
		if (folder) {
			if (folder->failed) {
				ImGui::TextWrapped("This folder can't be opened.");
			} else if (folder->files.empty()) {
				ImGui::TextDisabled("No shots or plans here. Those files end in .fpc or .data.");
			}
			ImGuiListClipper clipper(static_cast<int>(folder->files.size() + folder->folders.size()));
			while (clipper.Step()) {
				for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
					const size_t row = static_cast<size_t>(i);
					const bool file = row < folder->files.size();
					const auto& entry = file ? folder->files[row] : folder->folders[row - folder->files.size()];
					ImGui::PushID(i);
					if (ImGui::Selectable("##importrow", false, ImGuiSelectableFlags_DontClosePopups)) {
						if (file) {
							host.menuImportPath("\"" + entry.path + "\"");
							ImGui::CloseCurrentPopup();
						} else {
							host.menuListFolder(entry.path);
						}
					}
					ImGui::SameLine(font * 1.0f);
					if (file) {
						ImGui::TextUnformatted(entry.name.c_str());
						ImGui::SameLine(font * 34.0f);
						ImGui::TextDisabled("%s", entry.day.c_str());
					} else {
						ImGui::TextColored(HEADING, "%s", entry.name.c_str());
						ImGui::SameLine(font * 34.0f);
						ImGui::TextDisabled("Folder");
					}
					ImGui::PopID();
				}
			}
		}
		ImGui::EndChild();
		ImGui::Spacing();
		ImGui::TextUnformatted("Or paste where it is. You can paste several files, or a folder:");
		ImGui::SetNextItemWidth(font * 34.0f);
		ImGui::InputTextWithHint("##path", "C:\\Users\\you\\Downloads\\shots.fpc", importPath, sizeof(importPath));
		const std::string path = trimmed(importPath, " \t\r\n");
		ImGui::SameLine();
		beginDisabled(path.empty());
		if (ImGui::Button("Import")) {
			host.menuImportPath(path);
			ImGui::CloseCurrentPopup();
		}
		endDisabled();
		ImGui::TextDisabled("Tip: in Windows, select the files, hold Shift, right-click and choose \"Copy as path\".");
		ImGui::Spacing();
		if (ImGui::Button("Paste copied text")) {
			host.menuPasteText();
			ImGui::CloseCurrentPopup();
		}
		tooltip("If you got shots or a plan as text, copy the whole message first.");
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
}

// Picks the plans to send. Several together become a program.
void SettingsMenu::sharePlansPopup(SettingsMenuHost& host) {
	if (!ImGui::BeginPopupModal("Share plans", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	const float font = ImGui::GetFontSize();
	auto plans = state.plans;
	sharePlans.resize(plans.size(), false);
	ImGui::TextUnformatted("Select one plan, or several to make a program that is done in this order:");
	ImGui::BeginChild("sharelist", ImVec2(font * 38.0f, font * 11.0f), true);
	int up = -1;
	for (size_t i = 0; i < plans.size(); i++) {
		ImGui::PushID(static_cast<int>(i));
		beginDisabled(i == 0);
		if (ImGui::ArrowButton("##shareup", ImGuiDir_Up)) {
			up = static_cast<int>(i);
		}
		endDisabled();
		ImGui::SameLine();
		bool on = sharePlans[i];
		if (ImGui::Checkbox("##share", &on)) {
			sharePlans[i] = on;
		}
		ImGui::SameLine();
		ImGui::TextUnformatted(plans[i].name.c_str());
		if (!plans[i].program.empty()) {
			ImGui::SameLine();
			ImGui::TextDisabled("%s", plans[i].program.c_str());
		}
		ImGui::PopID();
	}
	ImGui::EndChild();
	if (up > 0) {
		std::swap(plans[up], plans[up - 1]);
		const bool ticked = sharePlans[up];
		sharePlans[up] = sharePlans[up - 1];
		sharePlans[up - 1] = ticked;
		const size_t moved = static_cast<size_t>(up);
		host.menuSetPlans(plans, state.plan == moved ? moved - 1 : state.plan == moved - 1 ? moved : state.plan);
	}
	std::vector<size_t> picked;
	for (size_t i = 0; i < plans.size(); i++) {
		if (sharePlans[i]) {
			picked.push_back(i);
		}
	}
	if (picked.size() > 1) {
		ImGui::SetNextItemWidth(font * 20.0f);
		ImGui::InputTextWithHint("Name of the program", "First month", programName, sizeof(programName));
	}
	ImGui::TextDisabled("All the shots in the plans go along, also the ones picked by tags, with their names and notes. Your scores don't.\nTraining packs open by their code, so nobody needs them in their favorites.\nThey add it with \"Import plan...\" on this tab.");
	ImGui::Spacing();
	const bool ready = !picked.empty() && up < 0 && (picked.size() == 1 || !trimmed(programName, " \t").empty());
	beginDisabled(!ready);
	for (const bool text : {false, true}) {
		if (ImGui::Button(text ? "Copy as text##plan" : "Save as a file")) {
			host.menuSharePlans(picked, programName, text);
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
	}
	endDisabled();
	if (ImGui::Button("Cancel")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

// Your own plans. A program is one line, however many plans it has.
void SettingsMenu::planList(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	struct Row { std::string name, info; size_t plan; bool selected; };
	std::vector<Row> rows;
	std::vector<std::string> programs;
	for (size_t i = 0; i < state.plans.size(); i++) {
		const auto& plan = state.plans[i];
		if (plan.program.empty()) {
			int minutes = 0;
			for (const auto& step : plan.steps) {
				minutes += step.minutes;
			}
			rows.push_back({plan.name, std::to_string(plan.steps.size()) + (plan.steps.size() == 1 ? " step, " : " steps, ") + minutesText(minutes), i, i == state.plan});
			continue;
		}
		if (std::find(programs.begin(), programs.end(), plan.program) != programs.end()) {
			continue;
		}
		programs.push_back(plan.program);
		size_t next = state.plans.size(), count = 0, number = 0;
		for (size_t j = i; j < state.plans.size(); j++) {
			if (state.plans[j].program != plan.program) {
				continue;
			}
			count++;
			if (next == state.plans.size() && !state.plans[j].finished()) {
				next = j;
				number = count;
			}
		}
		const bool here = state.plan < state.plans.size() && state.plans[state.plan].program == plan.program;
		rows.push_back({plan.program, number == 0 ? "All done" : "Plan " + std::to_string(number) + " of " + std::to_string(count), number == 0 ? i : next, here});
	}
	if (rows.empty() && !drafting) {
		ImGui::TextWrapped("No plans yet. Make your own here, or press Customize... on Quick training.");
	} else {
		const float line = ImGui::GetTextLineHeightWithSpacing();
		const size_t lines = rows.size() + (drafting ? 1 : 0);
		ImGui::BeginChild("planlist", ImVec2(0, line * std::min<size_t>(lines, 7) + ImGui::GetStyle().WindowPadding.y * 2.0f), true);
		if (drafting) {
			if (ImGui::Selectable("New plan##draft", onDraft)) {
				onDraft = true;
				std::snprintf(planName, sizeof(planName), "%s", draft.name.c_str());
			}
			ImGui::SameLine(font * 30.0f);
			ImGui::TextColored(WARN, "Not saved yet");
		}
		for (const auto& row : rows) {
			ImGui::PushID(static_cast<int>(row.plan));
			const bool selected = row.selected && !onDraft;
			if (ImGui::Selectable((row.name + "##planrow").c_str(), selected) && !selected) {
				onDraft = false;
				if (!row.selected) {
					host.menuSetPlans(state.plans, row.plan);
				}
			}
			ImGui::SameLine(font * 30.0f);
			ImGui::TextDisabled("%s", row.info.c_str());
			ImGui::PopID();
		}
		ImGui::EndChild();
	}
	beginDisabled(drafting);
	if (ImGui::Button("New plan...")) {
		ImGui::OpenPopup("new plan");
	}
	endDisabled();
	tooltip(drafting ? "Save or discard the new plan first." : "It's only added to your plans when you save it.");
	if (ImGui::BeginPopup("new plan")) {
		ImGui::TextDisabled("Start from");
		if (quickReady && quickCounts.all() > 0 && ImGui::MenuItem("My quick training")) {
			auto chosen = quick;
			chosen.type = quick.type >= 0 ? quick.type : QuickTraining::Suggested(quickCounts);
			const auto plan = QuickTraining::Make(chosen, quickCounts);
			setDraft(plan, plan.name);
		}
		if (state.plan < state.plans.size() && ImGui::MenuItem(("A copy of \"" + state.plans[state.plan].name + "\"").c_str())) {
			setDraft(state.plans[state.plan], state.plans[state.plan].name);
		}
		if (ImGui::MenuItem("Empty")) {
			setDraft({"My plan"}, "My plan");
		}
		ImGui::EndPopup();
	}
	ImGui::SameLine();
	importButton(host, "Import plan...");
}

// The new plan. Everything can be changed and even played before it's saved.
void SettingsMenu::draftSection(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	heading("New plan, not saved yet");
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted("Name");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(font * 20.0f);
	if (ImGui::InputText("##draftname", planName, sizeof(planName))) {
		draft.name = planName;
	}
	const bool full = state.plans.size() >= Trainer::MaxPlans;
	const bool ready = !draft.steps.empty();
	ImGui::SameLine();
	beginDisabled(!ready || full || trimmed(planName, " \t").empty());
	if (ImGui::Button("Save##draft")) {
		auto plans = state.plans;
		plans.push_back(draft);
		knownPlans = plans.size();
		drafting = onDraft = false;
		host.menuSetPlans(plans, plans.size() - 1);
	}
	endDisabled();
	tooltip(full ? "You have too many plans. Delete one first." : ready ? "Adds it to your plans." : "Add a step first.");
	ImGui::SameLine();
	if (ImGui::Button("Discard")) {
		drafting = onDraft = false;
	}
	ImGui::Spacing();
	planSteps(host, draft.steps);
	ImGui::Spacing();
	startButton("START WITHOUT SAVING", !draft.steps.empty(), [&] { host.menuStartQuick({}, draft); });
}

// The way through a program: which plan is done, and which is next.
void SettingsMenu::programSection(SettingsMenuHost& host) {
	const std::string program = state.plans[state.plan].program;
	if (program.empty()) {
		return;
	}
	const float font = ImGui::GetFontSize();
	heading(program.c_str());
	bool allDone = true;
	for (size_t i = 0; i < state.plans.size(); i++) {
		const auto& plan = state.plans[i];
		if (plan.program != program) {
			continue;
		}
		ImGui::PushID(static_cast<int>(i));
		allDone = allDone && plan.finished();
		if (ImGui::Selectable("##program", i == state.plan, 0, ImVec2(font * 34.0f, 0)) && i != state.plan) {
			host.menuSetPlans(state.plans, i);
		}
		ImGui::SameLine(font * 0.5f);
		ImGui::TextUnformatted(plan.name.c_str());
		ImGui::SameLine(font * 22.0f);
		if (plan.finished()) {
			ImGui::TextColored(GOOD, "Done");
		} else if (plan.times > 0) {
			ImGui::TextDisabled("%d of %d times", plan.done, plan.times);
		} else {
			ImGui::TextDisabled("Done %d times", plan.done);
		}
		ImGui::PopID();
	}
	if (allDone) {
		ImGui::TextColored(GOOD, "You finished the whole program. Well done!");
	} else {
		ImGui::TextDisabled("Do them in order. The next one is picked for you when one is done.");
	}
}

void SettingsMenu::planSection(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	if (state.planRunning) {
		knownPlans = state.plans.size();
		listFrame = -10; // The scores change, so they are counted again afterwards.
		planRunning(host);
		return;
	}
	refreshShots(host);
	if (customTab < 0) { // What was played last. A plan from a coach is there right away.
		customTab = !state.plans.empty() && !state.quick.last ? 1 : 0;
	} else if (state.plans.size() > knownPlans) { // One was just imported.
		customTab = 1;
		onDraft = false;
	}
	knownPlans = state.plans.size();
	const char* tabs[] = {"Quick training", "My plans"};
	const ImVec2 start = ImGui::GetCursorScreenPos();
	const float high = font * 2.1f;
	auto* lines = ImGui::GetWindowDrawList();
	for (int i = 0; i < 2; i++) {
		const bool open = i == customTab;
		const float width = ImGui::CalcTextSize(tabs[i]).x + font * 2.4f;
		const ImVec2 at = ImGui::GetCursorScreenPos();
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_FrameBg));
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(open ? ImGuiCol_Text : ImGuiCol_TextDisabled));
		if (ImGui::Button(tabs[i], ImVec2(width, high))) {
			customTab = i;
		}
		ImGui::PopStyleColor(3);
		tooltip(i == 0 ? "Choose what to train and go. Nothing gets saved." : "Plans you made or got, with all the options for every step.");
		if (open) {
			lines->AddRectFilled(ImVec2(at.x, at.y + high - 3.0f), ImVec2(at.x + width, at.y + high), ImGui::GetColorU32(HEADING));
		}
		ImGui::SameLine(0, 0);
	}
	if (!state.planSummary.empty()) {
		ImGui::SameLine(0, font);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + font * 0.5f);
		ImGui::TextColored(GOOD, "Last time: %s", state.planSummary.c_str());
	} else {
		ImGui::NewLine();
	}
	lines->AddLine(ImVec2(start.x, start.y + high), ImVec2(start.x + ImGui::GetContentRegionAvail().x, start.y + high), ImGui::GetColorU32(ImGuiCol_Separator));
	ImGui::SetCursorScreenPos(ImVec2(start.x, start.y + high + font * 0.6f));
	if (customTab == 0) {
		quickSection(host);
		return;
	}
	planList(host);
	if (drafting && onDraft) {
		draftSection(host);
		return;
	}
	if (state.plan >= state.plans.size()) {
		return;
	}
	programSection(host);
	auto plans = state.plans;
	const size_t current = state.plan;
	bool changed = false;
	heading(plans[current].name.c_str());
	if (ImGui::Button("Plan options...")) {
		ImGui::OpenPopup("plan options");
	}
	tooltip("Share it, change its name and message, or delete it.");
	const char* open = nullptr;
	if (ImGui::BeginPopup("plan options")) {
		if (ImGui::MenuItem("Share...##plan")) {
			sharePlans.assign(plans.size(), false);
			for (size_t i = 0; i < plans.size(); i++) { // The whole program, or just this one.
				sharePlans[i] = i == current || (!plans[current].program.empty() && plans[i].program == plans[current].program);
			}
			std::snprintf(programName, sizeof(programName), "%s", plans[current].program.c_str());
			open = "Share plans";
		}
		tooltip("Sends this plan with all its shots to a friend or student.");
		if (ImGui::MenuItem("Name, message and how often...")) {
			open = "Plan details";
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Delete plan...")) {
			open = "Delete plan?";
		}
		ImGui::EndPopup();
	}
	if (open != nullptr && open == std::string("Plan details")) {
		std::snprintf(planName, sizeof(planName), "%s", plans[current].name.c_str());
		std::snprintf(planAbout, sizeof(planAbout), "%s", plans[current].about.c_str());
		planTimes = plans[current].times;
	}
	if (open != nullptr) {
		ImGui::OpenPopup(open);
	}
	if (ImGui::BeginPopupModal("Plan details", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		const float width = font * 32.0f;
		ImGui::TextUnformatted("Name");
		ImGui::SetNextItemWidth(width);
		ImGui::InputText("##planname", planName, sizeof(planName));
		ImGui::TextUnformatted("Message");
		ImGui::SetNextItemWidth(width);
		ImGui::InputTextWithHint("##planabout", "Take your time. Clean touches first, speed later.", planAbout, sizeof(planAbout));
		ImGui::TextDisabled("Shows above the plan. Good for telling a student what to focus on.");
		ImGui::TextUnformatted("Do it");
		ImGui::SetNextItemWidth(width);
		ImGui::SliderInt("##plantimes", &planTimes, 0, Trainer::MaxTimes, planTimes == 0 ? "as often as you like" : planTimes == 1 ? "%d time" : "%d times");
		planTimes = std::min(std::max(planTimes, 0), Trainer::MaxTimes);
		ImGui::Spacing();
		beginDisabled(trimmed(planName, " \t").empty());
		if (ImGui::Button("Save##plan")) {
			plans[current].name = planName;
			plans[current].about = planAbout;
			plans[current].times = planTimes;
			changed = true;
			ImGui::CloseCurrentPopup();
		}
		endDisabled();
		ImGui::SameLine();
		if (ImGui::Button("Cancel")) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndPopup();
	}
	sharePlansPopup(host);
	if (confirmPopup("Delete plan?", "Delete the plan \"" + plans[current].name + "\"? Your shot packs and shots stay.", "Delete it")) {
		plans.erase(plans.begin() + static_cast<std::ptrdiff_t>(current));
		host.menuSetPlans(plans, 0);
		return;
	}
	const auto& plan = state.plans[state.plan];
	if (!plan.about.empty()) {
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextUnformatted(plan.about.c_str());
		ImGui::PopTextWrapPos();
	}
	if (plan.program.empty() && plan.times > 0) {
		ImGui::TextDisabled("Done %d of %d times", std::min(plan.done, plan.times), plan.times);
	}
	ImGui::Spacing();
	if (!changed) {
		changed = planSteps(host, plans[current].steps);
	}
	ImGui::Spacing();
	startButton("START THE PLAN", !plans[current].steps.empty(), [&] { host.menuStartPlan(true); });
	if (changed) {
		host.menuSetPlans(plans, current);
	}
}

// Asks which presets to reset. Used on the Shots and Training tabs.
void SettingsMenu::resetButton(SettingsMenuHost& host) {
	if (ImGui::Button("Reset progress...")) {
		resetPresets = {state.currentPreset};
		resetHistory = false;
		ImGui::OpenPopup("Reset progress");
	}
	tooltip("Sets tries, goals, saves and personal bests back to zero.");
	if (state.canUndoReset) {
		ImGui::SameLine();
		if (ImGui::Button("Undo reset")) {
			host.menuUndoReset();
		}
		tooltip("Brings back the progress you just reset. Works until you close the game.");
	}
	resetPopup(host);
}

void SettingsMenu::resetPopup(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	if (!ImGui::BeginPopupModal("Reset progress", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	ImGui::TextUnformatted("Start fresh in which shot packs?");
	if (ImGui::Button("All shot packs")) {
		resetPresets = state.presets;
	}
	ImGui::SameLine();
	if (ImGui::Button("None")) {
		resetPresets.clear();
	}
	ImGui::BeginChild("resetlist", ImVec2(font * 30.0f, font * 14.0f), true);
	for (const auto& preset : state.presets) {
		const auto it = std::find(resetPresets.begin(), resetPresets.end(), preset);
		bool on = it != resetPresets.end();
		if (ImGui::Checkbox((presetLabel(preset) + "##reset " + preset).c_str(), &on)) {
			if (on) {
				resetPresets.push_back(preset);
			} else {
				resetPresets.erase(it);
			}
		}
	}
	ImGui::EndChild();
	ImGui::Checkbox("Also my daily history", &resetHistory);
	ImGui::TextDisabled("Your shots, names, notes and tags stay. For single shots, select them on the Shots tab and use More...");
	ImGui::Spacing();
	beginDisabled(resetPresets.empty() && !resetHistory);
	if (ImGui::Button("Reset")) {
		host.menuResetPresets(resetPresets, resetHistory);
		ImGui::CloseCurrentPopup();
	}
	endDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void SettingsMenu::progressSection(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	heading("Your last days");
	const auto& now = state.session;
	if (now.tries > 0) {
		ImGui::Text("Since you opened the game: %d goals and saves in %d tries, %d%%. New bests: %d. Shots learned: %d.",
			now.goals, now.tries, now.goals * 100 / now.tries, now.bests, now.learned);
	}
	if (state.days.empty()) {
		ImGui::TextDisabled("Nothing here yet. Play a saved shot in Freeplay and your goals show up here.");
	} else {
		int most = 1;
		for (const auto& day : state.days) {
			most = std::max(most, day.tries);
		}
		const float height = font * 7.0f, width = font * 2.6f;
		ImDrawList* draw = ImGui::GetWindowDrawList();
		for (size_t i = 0; i < state.days.size(); i++) {
			const auto& day = state.days[i];
			if (i > 0) {
				ImGui::SameLine();
			}
			ImGui::BeginGroup();
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(width, height));
			const float bottom = at.y + height;
			draw->AddRectFilled(ImVec2(at.x, bottom - height * day.tries / most), ImVec2(at.x + width, bottom), IM_COL32(70, 80, 100, 255));
			draw->AddRectFilled(ImVec2(at.x, bottom - height * day.goals / most), ImVec2(at.x + width, bottom), IM_COL32(90, 200, 110, 255));
			ImGui::TextDisabled("%s", day.date.substr(5).c_str());
			ImGui::EndGroup();
			const int minutes = static_cast<int>(day.seconds / 60.0 + 0.5);
			tooltip((day.date + "\n" + std::to_string(day.goals) + " goals and saves in " + std::to_string(day.tries) + " tries, " +
				std::to_string(day.goals * 100 / std::max(day.tries, 1)) + "%\n" + std::to_string(minutes) +
				(minutes == 1 ? " minute" : " minutes") + " of trying shots").c_str());
		}
		ImGui::TextDisabled("Your last days of practice. Green is goals and saves, gray is tries. Point at a day for more.");
	}

	heading("Personal bests in this shot pack");
	int fastest = -1, hardest = -1, longest = -1;
	const auto shots = state.shots;
	for (int i = 0; shots && i < static_cast<int>(shots->size()); i++) {
		const auto& s = (*shots)[i];
		if (!s.save && s.bestSeconds > 0 && (fastest < 0 || s.bestSeconds < (*shots)[fastest].bestSeconds)) {
			fastest = i;
		}
		if (!s.save && s.bestSpeed > 0 && (hardest < 0 || s.bestSpeed > (*shots)[hardest].bestSpeed)) {
			hardest = i;
		}
		if (s.bestStreak > 0 && (longest < 0 || s.bestStreak > (*shots)[longest].bestStreak)) {
			longest = i;
		}
	}
	if (fastest < 0 && hardest < 0 && longest < 0) {
		ImGui::TextDisabled("Score on a saved shot to set your first one.");
	} else {
		auto row = [&](const char* label, int index, const std::string& value) {
			if (index < 0) {
				return;
			}
			const auto& s = (*shots)[index];
			ImGui::TextUnformatted(label);
			ImGui::SameLine(font * 11.0f);
			ImGui::TextColored(GOOD, "%s", value.c_str());
			ImGui::SameLine(font * 20.0f);
			ImGui::TextDisabled("%s", (s.name.empty() ? "Shot " + s.number : s.name).c_str());
		};
		char seconds[32] = "";
		if (fastest >= 0) {
			std::snprintf(seconds, sizeof(seconds), "%.1f seconds", (*shots)[fastest].bestSeconds);
		}
		row("Fastest goal", fastest, seconds);
		row("Hardest shot", hardest, hardest < 0 ? "" : std::to_string((*shots)[hardest].bestSpeed) + " km/h");
		row("Most in a row", longest, longest < 0 ? "" : std::to_string((*shots)[longest].bestStreak));
		ImGui::TextDisabled("Point at a shot's name on the Shots tab to see its own bests.");
	}
}

void SettingsMenu::trainingTab(SettingsMenuHost& host) {
	const std::string load = press("cpt_do_checkpoint");
	const float font = ImGui::GetFontSize();
	auto section = [font](const char* label, bool open) {
		ImGui::Dummy(ImVec2(0, font * 0.4f));
		return ImGui::CollapsingHeader(label, open ? ImGuiTreeNodeFlags_DefaultOpen : 0);
	};
	planSection(host);
	const int mode = practiceMode(host);
	const int mastery = toInt(host.menuGet("cpt_mastery"));

	if (section("Practice without a plan", false)) {
		if (state.planRunning) {
			ImGui::TextColored(GOOD, "Your training picks the shots now. This is for when it ends.");
		}
		const int picked = combo("Next shot", {"Same shot again", "Next one in the pack", "Random", "Ones I miss more often"}, mode,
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
	}

	if (section("Every try", false)) {
		ImGui::TextDisabled("To end a try, %s. Or let these do it for you:", load.c_str());
		checkbox(host, "After a goal or a save", "cpt_reset_on_goal",
			"Loads the next try when you score. For shots marked as Save, 2 seconds after your first touch,\nor right away if the ball goes in. Without a touch it doesn't count. Freeplay only.");
		checkbox(host, "When the ball touches the ground", "cpt_reset_on_ball_ground",
			"Loads the next try when the ball lands. Good for air dribbles. Freeplay only.");
		slider(host, "Countdown", "cpt_countdown", 0, 5, "%d seconds",
			("Counts down before each try and then starts it by itself.\nTo stop it and stay on the shot, " + load + ".").c_str(), true);
		variationSection(host);
		checkbox(host, "Random mirroring", "cpt_mirror_loads", "Sometimes flips the shot to the other side, so you practice both.\nIn a plan, each step can have its own choice.");
	}

	if (section("Your progress", false)) {
		slider(host, "Goals or saves to learn a shot", "cpt_mastery", 0, 10, "%d of the last 10 tries",
			"During a practice plan, you move on when you learn a shot, and it stops coming up until the rest are learned too.\nOutside a plan nothing changes, and you get no messages about it.\nEach step of a plan can also have its own number.", true);
		if (mastery > 0 && state.shots && !state.shots->empty()) {
			int learned = 0, count = 0; // Without varied copies, like everywhere else.
			for (const auto& shot : *state.shots) {
				count += shot.copy ? 0 : 1;
				learned += !shot.copy && shot.recentGoals >= mastery ? 1 : 0;
			}
			ImGui::Text("%d of %d shots learned in this shot pack", learned, count);
		}
		progressSection(host);
		ImGui::Spacing();
		if (mode != 3 && mastery == 0) { // Those need it, so then it's always on.
			checkbox(host, "Count my goals", "cpt_track_goals", "Counts tries and goals for each saved shot in Freeplay.\nSee them on the Shots tab and on screen while frozen.");
		}
		checkbox(host, "Show my best try", "cpt_show_ghost",
			"Draws the path of your fastest goal on each shot, until you close the game.\nTurn it off if your game runs slower with it.");
		resetButton(host);
	}
}

void SettingsMenu::settingsTab(SettingsMenuHost& host) {
	heading("Shots and rewinding");
	checkbox(host, "Show boost while rewinding", "cpt_show_boost",
		"Shows your boost flame at the moments you were boosting.");
	checkbox(host, "Refill boost pads when loading a shot", "cpt_respawn_boost_on_checkpoint",
		"Brings back every boost pad on the field each time you load a shot. Freeplay only.");
	slider(host, "How far back you can rewind", "cpt_history_length", 10, 120, "%d seconds", "Longer uses more memory.");

	ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.4f));
	if (ImGui::CollapsingHeader("Text on screen: what you see, size and place")) {
		heading("Text in the corner while frozen");
		const int show = std::min(std::max(toInt(host.menuGet("cpt_corner")), 0), 2);
		const int picked = combo("Show", {"Everything", "Only the shot number", "Nothing"}, show,
			"Everything is the shot number, your goals, whether you have a flip, and your note.");
		if (picked >= 0) {
			host.menuSet("cpt_corner", std::to_string(picked));
		}
		if (show != 2) {
			slider(host, "Size", "cpt_corner_size", 50, 150, "%d%%", "Freeze in Freeplay to see it change.");
			slider(host, "Left or right", "cpt_corner_x", 0, 95, "%d%%", "How far from the left side of the screen.");
			slider(host, "Up or down", "cpt_corner_y", 0, 90, "%d%%", "How far from the top of the screen.");
		}

		heading("Messages on screen");
		slider(host, "Left or right##message", "cpt_message_x", 0, 100, "%d%%", "50% is the middle. In Freeplay you see it change.");
		slider(host, "Up or down##message", "cpt_message_y", 0, 90, "%d%%", "How far from the top. Move them if something else is in the way, like a controller overlay.");

		heading("Panel during a practice plan");
		const int panel = std::min(std::max(toInt(host.menuGet("cpt_panel")), 0), 2);
		const int pickedPanel = combo("Show##panel", {"Everything", "One line", "Nothing"}, panel,
			"Your step, the time left and your goals. If your game runs slower with it, pick One line.");
		if (pickedPanel >= 0) {
			host.menuSet("cpt_panel", std::to_string(pickedPanel));
		}
		if (panel != 2) {
			slider(host, "Size##panel", "cpt_panel_size", 50, 150, "%d%%", "Start a plan to see it change.");
			const int place = std::min(std::max(toInt(host.menuGet("cpt_panel_place")), 0), 2);
			const int pickedPlace = combo("Place##panel", {"Bottom left", "Top right", "Somewhere else"}, place, "Where the panel is on your screen.");
			if (pickedPlace >= 0) {
				host.menuSet("cpt_panel_place", std::to_string(pickedPlace));
			}
			if (place == 2) {
				slider(host, "Left or right##panel", "cpt_panel_x", 0, 100, "%d%%", "0% is all the way to the left.");
				slider(host, "Up or down##panel", "cpt_panel_y", 0, 100, "%d%%", "0% is all the way to the top.");
			}
		}
	}

	ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.4f));
	if (ImGui::CollapsingHeader("Advanced")) {
		ImGui::TextDisabled("Most players never need to change anything here.");
		slider(host, "Recording detail", "cpt_snapshot_interval", 0, 10, "%d",
			"0 is the smoothest. Raise it only if the game stutters.\nChanging this clears what you can currently rewind to.");
		checkbox(host, "Forget what came after the point I resume from", "cpt_clean_history",
			"When you resume from an earlier moment, you can no longer go forward to what happened after it.");
		checkbox(host, "Keep flips when resuming (experimental)", "cpt_restore_active_dodge",
			"If you freeze in the middle of a flip, the flip carries on when you resume.\nAlso saves an extra .dodge file next to your shot packs.");
		checkbox(host, "Show debug information", "cpt_debug", "For reporting bugs.");
		checkbox(host, "Log recording performance", "cpt_history_profile", "Writes timings to the BakkesMod console (F6). For developers.");
	}

	heading("About");
	ImGui::TextUnformatted("Made by Maktuf, based on Freeplay Checkpoint.");
	ImGui::TextUnformatted("Original plugin by NitrOP7674, later changes by SimpleTheory:");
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
		const auto shotsFlags = goToShots ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
		goToShots = false;
		if (ImGui::BeginTabItem("Shots", nullptr, shotsFlags)) {
			shotsTab(host);
			ImGui::EndTabItem();
		}
		const auto trainingFlags = goToTraining ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
		goToTraining = false;
		if (ImGui::BeginTabItem("Training", nullptr, trainingFlags)) {
			trainingTab(host);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Controls")) {
			controlsOpen = true;
			controlsTab(host);
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Settings")) {
			settingsTab(host);
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
		if (!controlsOpen) {
			capturing.clear();
		}
	}
}
