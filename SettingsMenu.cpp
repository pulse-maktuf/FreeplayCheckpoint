/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#define _CRT_SECURE_NO_WARNINGS
#include "SettingsMenu.h"
#include "DefaultKeys.h"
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
		{"Up", "Up arrow"}, {"Down", "Down arrow"}, {"Left", "Left arrow"}, {"Right", "Right arrow"},
		{"MiddleMouseButton", "Middle mouse button"}, {"ThumbMouseButton", "Mouse side button 1"}, {"ThumbMouseButton2", "Mouse side button 2"},
		{"Zero", "0 (keyboard)"}, {"One", "1 (keyboard)"}, {"Two", "2 (keyboard)"}, {"Three", "3 (keyboard)"}, {"Four", "4 (keyboard)"},
		{"Five", "5 (keyboard)"}, {"Six", "6 (keyboard)"}, {"Seven", "7 (keyboard)"}, {"Eight", "8 (keyboard)"}, {"Nine", "9 (keyboard)"},
	};
	if (key.empty()) {
		return "No button";
	}
	auto it = names.find(key);
	return it != names.end() ? it->second : key + " (keyboard)";
}

// The same, for in a sentence: "Middle mouse button".
std::string plainKey(const std::string& key) {
	const auto lower = [](std::string text) {
		std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return text;
	};
	for (const char* known : {"XboxTypeS_A", "XboxTypeS_B", "XboxTypeS_X", "XboxTypeS_Y", "XboxTypeS_LeftShoulder", "XboxTypeS_RightShoulder", "XboxTypeS_LeftTrigger",
		"XboxTypeS_RightTrigger", "XboxTypeS_Start", "XboxTypeS_Back", "XboxTypeS_DPad_Up", "XboxTypeS_DPad_Down", "XboxTypeS_DPad_Left", "XboxTypeS_DPad_Right"}) {
		if (lower(known) == lower(key)) { // The game writes some of them differently.
			return friendlyKey(known);
		}
	}
	if (lower(key) == "xboxtypes_leftthumbstick") {
		return "L3";
	}
	if (lower(key) == "xboxtypes_rightthumbstick") {
		return "R3";
	}
	std::string text;
	for (size_t i = 0; i < key.size(); i++) {
		const bool word = i > 0 && std::isupper(static_cast<unsigned char>(key[i])) && std::islower(static_cast<unsigned char>(key[i - 1]));
		text += word ? std::string(" ") + static_cast<char>(std::tolower(static_cast<unsigned char>(key[i]))) : std::string(1, key[i]);
	}
	return text;
}

namespace {
	const ImVec4 GOOD(0.45f, 0.85f, 0.45f, 1.0f);
	const ImVec4 WARN(1.0f, 0.75f, 0.30f, 1.0f);
	const ImVec4 HEADING(0.45f, 0.75f, 1.0f, 1.0f);
	constexpr double CAPTURE_SECONDS = 10.0;

	struct Command {
		const char* command;
		const char* label;
		const char* help;
	};

	const Command COMMANDS[] = {
		{"cpt_freeze", "Freeze / rewind", "Freezes the game so you can go back in time.\nDrive to carry on from the moment you picked.\nPress it again while frozen for the quick menu."},
		{"cpt_do_checkpoint", "Save or load shot", "While frozen: saves this moment as a shot.\nWhile playing: loads your last shot.\nHold it on a saved shot to delete the shot. Press again to undo."},
		{"cpt_prev_checkpoint", "Previous shot", "Goes to the previous saved shot in this shot pack."},
		{"cpt_next_checkpoint", "Next shot", "Goes to the next saved shot in this shot pack."},
		{"cpt_mirror_state", "Mirror shot", "While frozen: flips the shot to the other side of the field, and back. It stays the same shot."},
		{"cpt_menu_down", "Quick menu: down", "Only goes down in the quick menu. On a controller, \"Save or load shot\" already does that."},
		{"cpt_copy", "Copy shot", "Copies the shot so you can paste it to a friend."},
		{"cpt_paste", "Paste shot", "Loads a shot that you copied or that a friend sent you."},
		{"cpt_freeze_ball", "Freeze only the ball", "Stops the ball while you can still drive.\nNo button is set for this by default."},
	};

	// Name the game uses for the keyboard key or extra mouse button pressed this frame, or "".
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
		static const char* arrows[] = {"Left", "Up", "Right", "Down"};
		for (int i = 0; i < 4; i++) {
			if (ImGui::IsKeyPressed(0x25 + i, false)) {
				return arrows[i];
			}
		}
		static const char* mouse[] = {"MiddleMouseButton", "ThumbMouseButton", "ThumbMouseButton2"};
		for (int i = 0; i < 3; i++) {
			if (ImGui::IsMouseClicked(2 + i)) {
				return mouse[i];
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

// Seconds in steps of a half.
void SettingsMenu::halfSlider(SettingsMenuHost& host, const char* label, const char* cvar, int max, const char* help) {
	float value = activeSlider == cvar ? sliderValue[0] : std::strtof(host.menuGet(cvar).c_str(), nullptr);
	ImGui::SetNextItemWidth(ImGui::GetFontSize() * 15.0f);
	if (ImGui::SliderFloat(label, &value, 0.0f, static_cast<float>(max), "%.1f seconds")) {
		activeSlider = cvar;
		sliderValue[0] = std::floor(std::min(std::max(value, 0.0f), static_cast<float>(max)) * 2 + 0.5f) / 2;
	}
	if (activeSlider == cvar && !ImGui::IsItemActive()) {
		char text[16];
		std::snprintf(text, sizeof(text), "%.1f", sliderValue[0]);
		host.menuSet(cvar, text);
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
	ImGui::SetNextItemWidth(font * 21.0f);
	if (ImGui::BeginCombo("##preset", presetLabel(state.currentPreset).c_str(), ImGuiComboFlags_HeightLargest)) {
		if (ImGui::IsWindowAppearing()) {
			presetSearch[0] = '\0';
		}
		if (presetList(host)) {
			ImGui::CloseCurrentPopup();
		}
		ImGui::EndCombo();
	}
	const size_t at = static_cast<size_t>(std::find(state.presets.begin(), state.presets.end(), state.currentPreset) - state.presets.begin());
	const auto arrow = [&](const char* id, ImGuiDir direction, bool there, size_t to) {
		ImGui::SameLine(0, font * 0.25f);
		beginDisabled(!there);
		if (ImGui::ArrowButton(id, direction) && there) {
			host.menuPickPreset(state.presets[to]);
		}
		endDisabled();
		if (there) {
			tooltip(presetLabel(state.presets[to]).c_str());
		}
	};
	arrow("##previous pack", ImGuiDir_Left, at > 0 && at < state.presets.size(), at - 1);
	arrow("##next pack", ImGuiDir_Right, at + 1 < state.presets.size(), at + 1);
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
	if (!state.blocks.empty()) {
		return state.blocks;
	}
	std::vector<std::string> names;
	for (const auto& name : state.presetBlocks) { // Sorted already.
		if (!name.empty() && (names.empty() || !PresetBlocks::Same(names.back(), name))) {
			names.push_back(name);
		}
	}
	return names;
}

// Right-click on a shot pack in the list.
void SettingsMenu::packMenu(SettingsMenuHost& host, const std::string& preset) {
	if (!ImGui::BeginPopupContextItem("pack menu")) {
		return;
	}
	ImGui::TextColored(HEADING, "%s", presetLabel(preset).c_str());
	if (ImGui::MenuItem("Rename...")) {
		packTarget = preset;
		std::snprintf(renameName, sizeof(renameName), "%s", presetLabel(preset).c_str());
		packWindow = "Rename shot pack";
	}
	if (ImGui::MenuItem("Duplicate")) {
		host.menuClonePreset(preset);
	}
	const auto blocks = blockNames();
	if (!blocks.empty() && ImGui::BeginMenu("Move to block")) {
		const std::string mine = blockOf(preset);
		for (const auto& name : blocks) {
			const bool current = PresetBlocks::Same(name, mine);
			if (ImGui::MenuItem(name.c_str(), nullptr, current) && !current) {
				host.menuSetBlock(preset, name);
			}
		}
		ImGui::Separator();
		if (ImGui::MenuItem("No block", nullptr, mine.empty()) && !mine.empty()) {
			host.menuSetBlock(preset, "");
		}
		ImGui::EndMenu();
	}
	if (ImGui::MenuItem("Share as a file")) {
		host.menuExportPreset(preset);
	}
	ImGui::Separator();
	if (ImGui::MenuItem("Delete...", nullptr, false, state.presets.size() > 1)) {
		confirmTarget = preset;
		packWindow = "Delete shot pack?";
	}
	ImGui::EndPopup();
}

// Shows where something that is dragged would go: above or below the last item.
// Returns true when it is dropped.
// side: -1 only above, 1 only below. top and bottom: a whole row instead of the last item.
bool SettingsMenu::dropLine(const char* kind, bool& after, int side, float top, float bottom) {
	ImVec2 from = ImGui::GetItemRectMin(), to = ImGui::GetItemRectMax();
	if (bottom > top) {
		const float left = ImGui::GetWindowPos().x;
		from = ImVec2(left + ImGui::GetWindowContentRegionMin().x, top);
		to = ImVec2(left + ImGui::GetWindowContentRegionMax().x, bottom);
		if (!ImGui::BeginDragDropTargetCustom(ImRect(from, to), ImGui::GetID("##drop"))) {
			return false;
		}
	} else if (!ImGui::BeginDragDropTarget()) {
		return false;
	}
	bool dropped = false;
	if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kind, ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
		after = side > 0 || (side == 0 && ImGui::GetIO().MousePos.y > (from.y + to.y) * 0.5f);
		const float y = after ? to.y : from.y;
		ImGui::GetWindowDrawList()->AddLine(ImVec2(from.x, y), ImVec2(to.x, y), ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.0f);
		dropped = payload->IsDelivery();
	}
	ImGui::EndDragDropTarget();
	return dropped;
}

// Near the top or bottom of a list, it moves along.
void SettingsMenu::scrollWhileDragging() {
	if (ImGui::GetDragDropPayload() == nullptr) {
		return;
	}
	const float font = ImGui::GetFontSize();
	const float mouse = ImGui::GetIO().MousePos.y - ImGui::GetWindowPos().y;
	const float step = font * 25.0f * ImGui::GetIO().DeltaTime;
	if (mouse < font * 1.5f) {
		ImGui::SetScrollY(std::max(0.0f, ImGui::GetScrollY() - step));
	} else if (mouse > ImGui::GetWindowHeight() - font * 1.5f) {
		// ImGui jumps back to the top when it is closer than the padding.
		ImGui::SetScrollY(std::min(ImGui::GetScrollMaxY(), std::max(ImGui::GetScrollY() + step, ImGui::GetStyle().WindowPadding.y + 1.0f)));
	}
}

// The title of a block: drag it to move the block, or drop something on it. "" for the shot packs without one.
void SettingsMenu::dropBlock(SettingsMenuHost& host, const std::string& name) {
	if (!name.empty()) {
		if (ImGui::BeginPopupContextItem("block menu")) {
			ImGui::TextColored(HEADING, "%s", name.c_str());
			if (ImGui::MenuItem("Rename this block...")) {
				blockBefore = name;
				std::snprintf(blockName, sizeof(blockName), "%s", name.c_str());
				packWindow = "Rename block";
			}
			const auto packs = std::count_if(state.presetBlocks.begin(), state.presetBlocks.end(), [&name](const std::string& b) { return PresetBlocks::Same(b, name); });
			if (packs > 0 && ImGui::MenuItem("Share this block as a file")) {
				host.menuExportBlock(name);
			}
			ImGui::Separator();
			if (ImGui::MenuItem(packs > 0 ? "Delete this block..." : "Delete this block")) {
				if (packs > 0) {
					blockBefore = name;
					packWindow = "Delete block?";
				} else {
					host.menuRenameBlock(name, "");
				}
			}
			tooltip("Only the block. The shot packs in it stay.");
			ImGui::EndPopup();
		}
		if (ImGui::BeginDragDropSource()) {
			dragged = name;
			ImGui::SetDragDropPayload("FPC_BLOCK", "", 1);
			ImGui::Text("Move block %s", name.c_str());
			ImGui::EndDragDropSource();
		}
	}
	bool after = false;
	if (dropLine("FPC_BLOCK", after)) {
		const auto names = blockNames();
		const size_t at = PresetBlocks::Rank(names, name) + (after ? 1 : 0);
		tourPack = true;
		host.menuMoveBlock(dragged, at < names.size() ? names[at] : "");
	}
	if (ImGui::BeginDragDropTarget()) {
		if (ImGui::AcceptDragDropPayload("FPC_PACK")) {
			tourPack = true;
			host.menuPlacePresets(draggedPacks, name, "");
		}
		ImGui::EndDragDropTarget();
	}
}

// Returns true when a preset was picked.
bool SettingsMenu::presetList(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	const bool sorted = !state.presetBlocks.empty();
	ImGui::SetNextItemWidth(font * 18.0f);
	ImGui::InputTextWithHint("##search", "Search your shot packs", presetSearch, sizeof(presetSearch));
	ImGui::SameLine();
	ImGui::TextDisabled(sorted ? "Drag to move, right-click for more" : "Right-click for more");
	bool picked = false;

	std::vector<std::string> favorites = splitFavorites(host.menuGet("cpt_favorites"));
	auto isFavorite = [&favorites](const std::string& preset) {
		return std::find(favorites.begin(), favorites.end(), preset) != favorites.end();
	};
	const bool opened = ImGui::IsWindowAppearing();
	ImGui::BeginChild("presets", ImVec2(font * 38.0f, font * (state.presetBlocks.empty() ? 17.0f : 24.0f)), true);
	const bool dragging = ImGui::GetDragDropPayload() != nullptr;
	if (opened) {
		packsOn.clear();
		lastPack = state.currentPreset;
	}
	for (auto it = packsOn.begin(); it != packsOn.end();) { // Some may be gone.
		it = std::find(state.presets.begin(), state.presets.end(), *it) == state.presets.end() ? packsOn.erase(it) : std::next(it);
	}
	packRows.swap(nextPackRows);
	nextPackRows.clear();
	const auto show = [&](size_t i, bool inFavorites) {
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
		if (!inFavorites) {
			nextPackRows.push_back(preset);
		}
		if (ImGui::Selectable(presetLabel(preset).c_str(), packsOn.empty() ? current : packsOn.count(preset) > 0, 0, ImVec2(font * 28.0f, 0)) && !dragging) {
			const auto from = std::find(packRows.begin(), packRows.end(), lastPack), to = std::find(packRows.begin(), packRows.end(), preset);
			if (ImGui::GetIO().KeyShift && from != packRows.end() && to != packRows.end()) {
				packsOn.insert(std::min(from, to), std::max(from, to) + 1);
			} else if (ImGui::GetIO().KeyShift || ImGui::GetIO().KeyCtrl) {
				if (packsOn.erase(preset) == 0) {
					packsOn.insert(preset);
				}
				lastPack = preset;
			} else {
				host.menuPickPreset(preset);
				picked = true;
			}
		}
		packMenu(host, preset);
		if (sorted && !inFavorites) { // Favorites follow the order of the blocks.
			if (ImGui::BeginDragDropSource()) {
				draggedPacks = packsOn.count(preset) > 0 ? packsSelected() : std::vector<std::string>{preset};
				ImGui::SetDragDropPayload("FPC_PACK", "", 1);
				if (draggedPacks.size() > 1) {
					ImGui::Text("Move %d shot packs", static_cast<int>(draggedPacks.size()));
				} else {
					ImGui::TextUnformatted(presetLabel(preset).c_str());
				}
				ImGui::EndDragDropSource();
			}
			bool after = false;
			if (dropLine("FPC_PACK", after)) {
				const std::string block = blockOf(preset);
				tourPack = true;
				host.menuPlacePresets(draggedPacks, block, !after ? preset :
					i + 1 < state.presets.size() && PresetBlocks::Same(blockOf(state.presets[i + 1]), block) ? state.presets[i + 1] : "");
			}
		}
		ImGui::SameLine(font * 31.0f);
		const int shots = current ? state.shotCount : i < state.presetShots.size() ? state.presetShots[i] : 0;
		ImGui::TextDisabled(shots == 1 ? "%d shot" : "%d shots", shots);
		ImGui::PopID();
	};
	scrollWhileDragging();
	presetRows(host, opened, "", true, show);
	ImGui::EndChild();
	packButtons(host);
	return picked || packWindow != nullptr; // A window opens after the list closes.
}

std::vector<std::string> SettingsMenu::packsSelected() {
	std::vector<std::string> packs; // In the order of the list.
	std::copy_if(state.presets.begin(), state.presets.end(), std::back_inserter(packs), [this](const std::string& p) { return packsOn.count(p) > 0; });
	return packs;
}

// Under the list of shot packs: what to do with the selected ones, or a new one.
void SettingsMenu::packButtons(SettingsMenuHost& host) {
	const auto packs = packsSelected();
	if (packs.empty()) {
		if (ImGui::Button("+ New shot pack")) {
			newName[0] = '\0';
			packWindow = "Name your shot pack";
		}
		tooltip("Makes an empty shot pack, for example one for air dribbles and one for flicks.");
		ImGui::SameLine();
		if (ImGui::Button("+ New block")) {
			blockName[0] = '\0';
			packWindow = "New block";
		}
		tooltip("Blocks keep shot packs that belong together in one place, like all your air dribbles.");
		ImGui::SameLine();
		ImGui::TextDisabled("Ctrl + click to select several");
		return;
	}
	ImGui::AlignTextToFramePadding();
	ImGui::Text("%d selected", static_cast<int>(packs.size()));
	ImGui::SameLine();
	beginDisabled(packs.size() < 2);
	if (ImGui::Button("Combine...") && packs.size() > 1) {
		combinePacks = packs;
		std::string name = blockOf(packs.front());
		for (const auto& pack : packs) {
			name = PresetBlocks::Same(blockOf(pack), name) ? name : "";
		}
		std::snprintf(newName, sizeof(newName), "%s", name.c_str());
		packWindow = "Combine shot packs";
	}
	endDisabled();
	tooltip(packs.size() < 2 ? "Select at least two shot packs." : "Makes one new shot pack with all of their shots. The old ones stay.");
	ImGui::SameLine();
	if (ImGui::Button("Duplicate")) {
		host.menuDuplicatePresets(packs);
		packsOn.clear();
	}
	ImGui::SameLine();
	if (ImGui::Button("Share")) {
		host.menuExportPresets(packs);
	}
	tooltip("Saves them together as one file that you can send to a friend. Your scores are not included.");
	ImGui::SameLine();
	const bool all = packs.size() == state.presets.size();
	beginDisabled(all);
	if (ImGui::Button("Delete...") && !all) {
		deletePacks = packs;
		packWindow = "Delete shot packs?";
	}
	endDisabled();
	tooltip(all ? "You need at least one shot pack, so you can't delete all of them." : nullptr);
	ImGui::SameLine();
	if (ImGui::Button("Clear")) {
		packsOn.clear();
	}
}

// Every preset that matches the search, in its block. "without" is left out.
void SettingsMenu::presetRows(SettingsMenuHost& host, bool opened, const std::string& without, bool organize, const std::function<void(size_t, bool)>& show) {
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
			show(i, false);
		}
	} else {
		const bool searching = !trimmed(presetSearch, " ").empty();
		const bool one = toInt(host.menuGet("cpt_one_block")) != 0;
		const bool reset = opened || (wasSearching && !searching && one); // A search opens all of them.
		wasSearching = searching;
		if (opened) {
			nextOnly.clear();
		}
		onlyOpen = nextOnly;
		nextOnly.clear();
		const std::string favoritesTitle = "Favorites";
		// block is null for the favorites. Those are few, so they stay as they are.
		const auto section = [&](const std::string& title, const std::string* block, const std::vector<size_t>& presets, bool open) {
			if (presets.empty() && !(organize && block && !block->empty() && !searching)) {
				return;
			}
			const bool fresh = organize && block && !showBlock.empty() && PresetBlocks::Same(*block, showBlock); // Just made.
			if (fresh) {
				ImGui::SetNextItemOpen(true);
			} else if (searching) {
				ImGui::SetNextItemOpen(true);
			} else if (reset) {
				ImGui::SetNextItemOpen(open);
			} else if (block && !onlyOpen.empty() && title != onlyOpen) {
				ImGui::SetNextItemOpen(false);
			}
			ImGui::PushID(title.c_str());
			const bool above = block && title == onlyOpen && ImGui::GetCursorPosY() < ImGui::GetScrollY();
			const bool shown = ImGui::CollapsingHeader((title + " (" + std::to_string(presets.size()) + ")###block").c_str());
			if (fresh && shown && !opened) { // The list appears twice, and starts over the second time.
				showBlock.clear();
				nextOnly = one ? title : "";
				ImGui::SetScrollHereY(0.5f);
			}
			if (above) { // The ones above it closed, so it moved out of view.
				ImGui::SetScrollHereY(0.0f);
			}
			// Not while dragging: what you hold must stay in the list.
			if (block && one && shown && !searching && ImGui::IsItemToggledOpen() && ImGui::GetDragDropPayload() == nullptr) {
				nextOnly = title;
			}
			if (organize && block) {
				dropBlock(host, *block);
			}
			if (shown) {
				for (size_t i : presets) {
					show(i, block == nullptr);
				}
				if (presets.empty()) {
					ImGui::Indent();
					ImGui::TextDisabled("Drag shot packs here");
					ImGui::Unindent();
					if (ImGui::BeginDragDropTarget()) {
						if (ImGui::AcceptDragDropPayload("FPC_PACK")) {
							tourPack = true;
							host.menuPlacePresets(draggedPacks, *block, "");
						}
						ImGui::EndDragDropTarget();
					}
				}
			}
			ImGui::PopID();
		};
		std::vector<size_t> group;
		std::copy_if(rows.begin(), rows.end(), std::back_inserter(group), [&](size_t i) { return isFavorite(state.presets[i]); });
		section(favoritesTitle, nullptr, group, true);
		const std::string mine = blockOf(state.currentPreset);
		auto names = blockNames();
		names.push_back("");
		for (const auto& name : names) {
			group.clear();
			std::copy_if(rows.begin(), rows.end(), std::back_inserter(group), [&](size_t i) {
				return PresetBlocks::Same(blockOf(state.presets[i]), name); });
			section(name.empty() ? "Other shot packs" : name, &name, group, PresetBlocks::Same(name, mine));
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
		presetRows(host, opened, state.currentPreset, false, [&](size_t i, bool) {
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
	const char* open = packWindow; // Windows can't open from inside a menu.
	packWindow = nullptr;
	ImGui::SameLine();
	if (ImGui::Button("Import...")) {
		ImGui::OpenPopup("import shots");
	}
	tooltip("Shot packs from a friend, from a training pack, or ready-made ones.");
	ImGui::SameLine();
	if (ImGui::Button("Share...")) {
		ImGui::OpenPopup("share shots");
	}
	tooltip("Send this shot pack to a friend, or keep a copy of everything.");
	ImGui::SameLine();
	if (ImGui::Button("Options...")) {
		ImGui::OpenPopup("preset options");
	}
	tooltip("Rename, duplicate, reset or delete this shot pack, or bring one back.");
	if (ImGui::BeginPopup("import shots")) {
		if (ImGui::MenuItem("From a file or copied text...")) {
			importPath[0] = '\0';
			open = "Import";
		}
		if (ImGui::MenuItem("From a training pack...")) {
			trainingSearch[0] = 0;
			host.menuListTraining();
			open = "Import a training pack";
		}
		tooltip("Makes a shot pack with every shot of a training pack.");
		if (ImGui::MenuItem("Ready-made shot packs...")) {
			host.menuListPacks(true);
			open = "Ready-made shot packs";
		}
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("share shots")) {
		if (ImGui::MenuItem("Share as a file")) {
			host.menuExportPreset(state.currentPreset);
		}
		tooltip("Saves this shot pack as one file that you can send to a friend. They add it with Import.\nNames, notes and tags are included. Your scores are not.");
		if (ImGui::MenuItem("Copy as text to share", nullptr, false, state.shotCount > 0)) {
			host.menuCopyText();
		}
		tooltip("Copies the shot pack so you can paste it in a chat. Best for a few shots.");
		const std::string block = blockOf(state.currentPreset);
		if (!block.empty()) {
			if (ImGui::MenuItem(("Share the whole block \"" + block + "\" as a file###shareblock").c_str())) {
				host.menuExportBlock(block);
			}
			tooltip("Every shot pack of this block in one file. Whoever adds it gets the block too.\nYour scores are not included.");
		}
		ImGui::Separator();
		if (ImGui::MenuItem("Save all shot packs to one file")) {
			host.menuExport(true);
		}
		tooltip("For moving to another PC or keeping somewhere safe.");
		ImGui::EndPopup();
	}
	if (ImGui::BeginPopup("preset options")) {
		if (ImGui::MenuItem("Rename...")) {
			packTarget = state.currentPreset;
			std::snprintf(renameName, sizeof(renameName), "%s", presetLabel(state.currentPreset).c_str());
			open = "Rename shot pack";
		}
		if (ImGui::MenuItem("Duplicate")) {
			host.menuClonePreset(state.currentPreset);
		}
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
		ImGui::EndPopup();
	}
	if (open != nullptr) {
		ImGui::OpenPopup(open);
	}
	if (namePopup("Name your shot pack", "Name for the new shot pack:", newName, sizeof(newName), "Create")) {
		host.menuCreatePreset(newName);
	}
	if (namePopup("Rename shot pack", "New name:", renameName, sizeof(renameName), "Save name")) {
		host.menuRenamePreset(packTarget, renameName);
	}
	if (namePopup("New block", "Name of the block, for example Air dribbles:", blockName, sizeof(blockName), "Create")) {
		host.menuAddBlock(blockName);
		showBlock = trimmed(blockName, " ");
		ImGui::OpenPopupEx(ImGui::GetID("##preset")); // Back to the list, to put shot packs in it.
	}
	if (namePopup("Combine shot packs", ("One new shot pack with all the shots of these " + std::to_string(combinePacks.size()) +
		". The old ones stay.\nName for the new one:").c_str(), newName, sizeof(newName), "Combine")) {
		host.menuCombinePresets(combinePacks, newName);
	}
	std::string names;
	for (size_t i = 0; i < deletePacks.size() && i < 8; i++) {
		names += "\n  " + presetLabel(deletePacks[i]);
	}
	if (deletePacks.size() > 8) {
		names += "\n  and " + std::to_string(deletePacks.size() - 8) + " more";
	}
	if (confirmPopup("Delete shot packs?", deletePacks.size() == 1 ? "Delete this shot pack and every shot in it?" + names + "\n\nA backup is kept, so you can bring it back with Options > Backups." :
		"Delete these " + std::to_string(deletePacks.size()) + " shot packs and every shot in them?" + names +
		"\n\nA backup of each is kept, so you can bring them back with Options > Backups.", "Delete them")) {
		host.menuDeletePresets(deletePacks);
	}
	if (confirmPopup("Delete block?", "Delete the block \"" + blockBefore + "\"? Its shot packs stay. You find them under Other shot packs.", "Delete the block")) {
		host.menuRenameBlock(blockBefore, "");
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
		rememberPlans();
		sendPlans(host, plans, current);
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

std::string SettingsMenu::hold(const char* command) {
	const auto& key = state.bindings[command].inUse;
	return key.empty() ? press(command) + " and keep holding it" : "hold " + friendlyKey(key);
}

void SettingsMenu::setupControlsButton(SettingsMenuHost& host) {
	bool ready = true, pad = true, keyboard = true;
	for (const auto& row : DefaultKeys::ROWS) {
		const auto& binding = state.bindings[row.command];
		pad &= binding.key == row.pad;
		keyboard &= binding.key == row.keyboard;
		ready &= binding.key.empty() || binding.applied;
	}
	const bool own = !pad && !keyboard;
	if (ready) {
		ImGui::TextColored(GOOD, "%s", pad ? "Your controls are set up." : keyboard ? "Your keyboard and mouse controls are set up." : "Your controls are set up with your own buttons.");
	} else {
		ImGui::TextColored(WARN, "Some controls aren't working yet. Click the button below to set them up.");
	}
	const ImVec2 size(ImGui::GetFontSize() * 24.0f, ready ? 0 : ImGui::GetFontSize() * 2.4f);
	if (!ready || own) {
		if (ImGui::Button("USE RECOMMENDED CONTROLS", size)) {
			if (own) {
				ImGui::OpenPopup("Replace your buttons?");
			} else {
				host.menuUseRecommendedControls(keyboard);
			}
		}
		if (own && !ready && ImGui::Button("Turn on my own buttons", ImVec2(size.x, 0))) {
			host.menuApplyControls();
		}
	}
	const bool toKeyboard = !keyboard;
	if (ImGui::Button(toKeyboard ? "Use keyboard and mouse###otherkeys" : "Use a controller###otherkeys")) {
		if (own) {
			ImGui::OpenPopup("Replace your buttons?##keyboard");
		} else {
			host.menuUseRecommendedControls(toKeyboard);
		}
	}
	tooltip(toKeyboard ? "X: freeze, and again for the quick menu\nR: save a shot, or try it again\nLeft / right arrow: previous and next shot\nUp arrow: mirror the shot\nUp / down arrow: choose in the quick menu\nC / V: copy and paste a shot\n\nThis replaces the controller buttons. You can change each key on the Controls tab." :
		"Replaces the keyboard keys with the controller buttons.");
	if (confirmPopup("Replace your buttons?",
		"This replaces the buttons you chose for this plugin with the recommended ones for a controller.", "Replace them")) {
		host.menuUseRecommendedControls(false);
	}
	if (confirmPopup("Replace your buttons?##keyboard",
		"This replaces the buttons you chose for this plugin with keys for keyboard and mouse.", "Replace them")) {
		host.menuUseRecommendedControls(true);
	}
}

// A few short steps in place of the Start here tab. Only drawn while the player has it open.
constexpr int TOUR_STEPS = 5;

// Where you are, and what this step is about.
void SettingsMenu::tourTop(const char* title) {
	ImGui::Spacing();
	const float font = ImGui::GetFontSize(), wide = font * 3.0f, high = font * 0.3f;
	const ImVec2 at = ImGui::GetCursorScreenPos();
	auto* draw = ImGui::GetWindowDrawList();
	for (int i = 0; i < TOUR_STEPS; i++) {
		const float x = at.x + i * (wide + high);
		draw->AddRectFilled(ImVec2(x, at.y), ImVec2(x + wide, at.y + high), ImGui::GetColorU32(i <= tourStep ? HEADING : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg)), high * 0.5f);
	}
	ImGui::Dummy(ImVec2(TOUR_STEPS * (wide + high), high));
	ImGui::TextDisabled("Quick tour, step %d of %d", tourStep + 1, TOUR_STEPS);
	heading(title);
}

// Something to try. It gets a check mark by itself.
void SettingsMenu::tourTask(const std::string& text, bool done) {
	const float font = ImGui::GetFontSize(), size = font * 0.38f;
	const ImVec2 at = ImGui::GetCursorScreenPos();
	const ImVec2 middle(at.x + font * 0.6f, at.y + font * 0.5f);
	auto* draw = ImGui::GetWindowDrawList();
	if (done) {
		const ImVec2 mark[] = {ImVec2(middle.x - size, middle.y), ImVec2(middle.x - size * 0.25f, middle.y + size * 0.75f), ImVec2(middle.x + size, middle.y - size * 0.75f)};
		draw->AddPolyline(mark, 3, ImGui::GetColorU32(GOOD), false, font * 0.14f);
	} else {
		draw->AddCircle(middle, size, ImGui::GetColorU32(ImGuiCol_TextDisabled), 16, 1.5f);
	}
	ImGui::Dummy(ImVec2(font * 1.2f, font));
	ImGui::SameLine();
	if (done) {
		ImGui::PushStyleColor(ImGuiCol_Text, GOOD);
	}
	ImGui::TextWrapped("%s", text.c_str());
	if (done) {
		ImGui::PopStyleColor();
	}
}

// The second step of the tour is on the Shots tab itself, so you try it with your own shots.
void SettingsMenu::tourShots(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	tourTop("Put them in your order");
	if (!state.presetBlocks.empty()) {
		tourTask("Open the list of shot packs below, and drag one to another place.", tourPack);
	}
	if (state.shotCount > 1) {
		tourTask("Drag a shot by its name to another place. Select a few first to move them together.", tourShot);
	} else {
		tourTask("Pick a shot pack with shots in the list below. Then you can drag its shots too.", false);
	}
	ImGui::TextDisabled("Just to try it. You can always drag them back, or go on without it.");
	ImGui::Spacing();
	const ImVec2 size(font * 7.0f, 0);
	int next = 1;
	if (ImGui::Button("Back##tour", size)) {
		next = 0;
	}
	ImGui::SameLine();
	if (ImGui::Button("Next##tour", size)) {
		next = 2;
	}
	ImGui::SameLine();
	if (ImGui::Button("Close tour", size)) {
		next = -1;
	}
	if (next != 1) {
		tourStep = next;
		goToStart = next >= 0;
	}
	ImGui::Spacing();
}

void SettingsMenu::tour(SettingsMenuHost& host) {
	const char* titles[] = {"Get shots to practice", "Put them in your order", "Play them", "Use the quick menu", "Save and delete your own shots"};
	constexpr int STEPS = TOUR_STEPS;
	const float font = ImGui::GetFontSize();
	const ImVec2 big(font * 24.0f, font * 2.4f);
	auto point = [](const std::string& text) {
		ImGui::Bullet();
		ImGui::TextWrapped("%s", text.c_str());
	};
	const auto& seen = state.seen;
	const auto tryIt = [] {
		ImGui::Spacing();
		ImGui::TextDisabled("Try it now in Freeplay. You get a check mark for what you did, or just go on without it.");
	};
	tourTop(titles[tourStep]);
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
		ImGui::TextDisabled("You find them again under Shots > Import > Ready-made shot packs.");
	} else if (tourStep == 1) {
		point("On the Shots tab you drag shot packs and shots to where you want them.");
		ImGui::Spacing();
		if (ImGui::Button("SHOW ME", big)) {
			goToShots = true;
		}
	} else if (tourStep == 2) {
		ImGui::TextUnformatted("Pick a shot pack:");
		presetPicker(host);
		ImGui::Spacing();
		point("Do this in Freeplay, and you see its first shot right away.");
		tourTask("Drive to play it. To try it again, " + press("cpt_do_checkpoint") + ".", seen.played > tourFrom.played);
		tourTask("For the next shot, " + press("cpt_next_checkpoint") + " while the game is frozen.", seen.next > tourFrom.next);
		tryIt();
		if (std::any_of(state.bindings.begin(), state.bindings.end(), [](const auto& b) { return !b.second.key.empty() && !b.second.applied; })) {
			ImGui::Spacing();
			setupControlsButton(host);
		}
	} else if (tourStep == 3) {
		tourTask("To freeze the game, " + press("cpt_freeze") + ".", seen.frozen > tourFrom.frozen);
		tourTask("Do it once more for the quick menu.", seen.menu > tourFrom.menu);
		tryIt();
		ImGui::Spacing();
		point("There you change the shot pack and which shot comes next, without opening this window.");
		point("\"Edit this shot\" moves the ball or your car, and changes the speed of the ball and your boost.");
	} else {
		tourTask("To save a shot, freeze, steer left to go back in time and " + press("cpt_do_checkpoint") + ".", seen.saved > tourFrom.saved);
		if (toInt(host.menuGet("cpt_disable_delete_on_dpad_down")) != 0) {
			point("To delete a shot, select it on the Shots tab and click Delete.");
		} else {
			tourTask("To delete it, " + hold("cpt_do_checkpoint") + " for half a second while you are frozen on it.", seen.deleted > tourFrom.deleted);
			point("Deleted the wrong one? Before you do anything else, " + press("cpt_do_checkpoint") + " again and it's back.");
		}
		tryIt();
		ImGui::Spacing();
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
		goToShots = tourStep == 1;
	} else if (back && tourStep > 0) {
		tourStep--;
		goToShots = tourStep == 1;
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
		tourPack = tourShot = false;
		tourFrom = state.seen;
	}
	ImGui::SameLine();
	ImGui::AlignTextToFramePadding();
	ImGui::TextDisabled("New here? 5 short steps.");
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

// The tags that all of these shots have.
std::vector<std::string> SettingsMenu::commonTags(const std::vector<size_t>& shots) const {
	auto common = ShotTags::Split((*state.shots)[shots.front()].tags);
	for (size_t i : shots) {
		const auto tags = ShotTags::Split((*state.shots)[i].tags);
		common.erase(std::remove_if(common.begin(), common.end(), [&tags](const std::string& tag) {
			return !ShotTags::Has(tags, tag); }), common.end());
	}
	return common;
}

// Every tag, to click on and off. Drag one to move it. Pointing at one shows a small x that deletes it.
// has: 0 for none of the shots, 1 for some and 2 for all of them.
void SettingsMenu::tagButtons(SettingsMenuHost& host, const std::function<int(const std::string&)>& has, const std::function<void(const std::string&, bool)>& set, float left) {
	const float font = ImGui::GetFontSize();
	const float start = ImGui::GetCursorPosX() + left, right = start + font * 40.0f;
	const float gap = font * 0.35f, room = font * 0.9f; // room: for the x, half of it on each side of the text.
	const float height = ImGui::GetFrameHeight();
	float x = start;
	const auto next = [&](float width) {
		if (x > start && x + width > right) {
			x = start;
		}
		if (x > start) {
			ImGui::SameLine(x);
		} else {
			ImGui::SetCursorPosX(start);
		}
		x += width + gap;
	};
	const auto remove = [&](const std::string& tag) {
		askedTag = tag;
		deletedTagOn = has(tag) == 2;
		host.menuDeleteTag(tag, false);
	};
	const auto button = [&](const std::string& tag, const ImVec4* color, const std::string* after) {
		const float width = ImGui::CalcTextSize(tag.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f + (color ? 0.0f : room);
		next(width);
		const int on = has(tag);
		const ImVec4 lit = color ? *color : ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive);
		const ImVec4 off = color ? ImVec4(color->x * 0.35f, color->y * 0.35f, color->z * 0.35f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
		const ImVec4 some((lit.x + off.x) * 0.5f, (lit.y + off.y) * 0.5f, (lit.z + off.z) * 0.5f, 1.0f);
		ImGui::PushStyleColor(ImGuiCol_Button, on == 2 ? lit : on == 1 ? some : off);
		ImGui::PushStyleColor(ImGuiCol_ButtonHovered, on == 2 ? lit : ImVec4(lit.x * 0.8f, lit.y * 0.8f, lit.z * 0.8f, 1.0f));
		ImGui::PushStyleColor(ImGuiCol_ButtonActive, lit);
		const bool clicked = ImGui::Button((tag + "##tag").c_str(), ImVec2(width, 0));
		ImGui::PopStyleColor(3);
		if (color) {
			if (clicked) {
				set(tag, on != 2);
			}
			return;
		}
		const ImVec2 from = ImGui::GetItemRectMin(), to = ImGui::GetItemRectMax();
		const bool hovered = ImGui::IsItemHovered() && ImGui::GetDragDropPayload() == nullptr;
		const float edge = to.x - room * 0.5f - ImGui::GetStyle().FramePadding.x;
		const bool cross = ImGui::GetIO().MousePos.x >= edge;
		if (hovered) {
			auto* draw = ImGui::GetWindowDrawList();
			const ImVec2 middle((edge + to.x) * 0.5f, (from.y + to.y) * 0.5f);
			if (cross) {
				draw->AddRectFilled(ImVec2(edge, from.y), to, ImGui::GetColorU32(ImVec4(0.75f, 0.22f, 0.20f, 1.0f)), ImGui::GetStyle().FrameRounding);
			}
			const float arm = font * 0.17f;
			const ImU32 ink = ImGui::GetColorU32(ImVec4(1, 1, 1, cross ? 1.0f : 0.6f));
			draw->AddLine(ImVec2(middle.x - arm, middle.y - arm), ImVec2(middle.x + arm, middle.y + arm), ink, 1.3f);
			draw->AddLine(ImVec2(middle.x - arm, middle.y + arm), ImVec2(middle.x + arm, middle.y - arm), ink, 1.3f);
			if (cross) {
				ImGui::SetTooltip("Delete this tag");
			} else if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(0x2E, false)) {
				remove(tag);
			}
		}
		if (clicked) {
			if (cross) {
				remove(tag);
			} else {
				set(tag, on != 2);
			}
		}
		if (ImGui::BeginDragDropSource()) {
			draggedTag = tag;
			ImGui::SetDragDropPayload("FPC_TAG", "", 1);
			ImGui::TextUnformatted(tag.c_str());
			ImGui::EndDragDropSource();
		}
		if (after != nullptr && ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("FPC_TAG", ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect)) {
				const bool behind = ImGui::GetIO().MousePos.x > (from.x + to.x) * 0.5f;
				const float line = behind ? to.x + gap * 0.5f : from.x - gap * 0.5f;
				ImGui::GetWindowDrawList()->AddLine(ImVec2(line, from.y), ImVec2(line, to.y), ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.0f);
				const std::string& before = behind ? *after : tag;
				if (payload->IsDelivery() && !ShotTags::Same(draggedTag, tag) && !ShotTags::Same(draggedTag, before)) {
					host.menuPlaceTag(draggedTag, before);
				}
			}
			ImGui::EndDragDropTarget();
		}
	};
	for (int i = 0; i < 3; i++) {
		button(ShotTags::Difficulty[i], &DIFFICULTY[i], nullptr);
	}
	x = start;
	static const std::string end;
	for (size_t i = 0; i < state.tags.size(); i++) {
		button(state.tags[i], nullptr, i + 1 < state.tags.size() ? &state.tags[i + 1] : &end);
	}
	if (!addingTag) {
		next(height);
		if (ImGui::Button("+##addtag", ImVec2(height, 0))) {
			addingTag = focusTag = true;
			newTag[0] = 0;
		}
		tooltip("New tag");
	} else {
		next(font * 11.0f);
		ImGui::SetNextItemWidth(font * 11.0f);
		if (focusTag) {
			ImGui::SetKeyboardFocusHere();
			focusTag = false;
		}
		bool add = ImGui::InputTextWithHint("##newtag", "New tag", newTag, sizeof(newTag), ImGuiInputTextFlags_EnterReturnsTrue);
		add = add || (ImGui::IsItemActive() && ImGui::IsKeyPressed(0x0D, false)); // Not every menu passes Enter on.
		next(ImGui::CalcTextSize("Add").x + ImGui::GetStyle().FramePadding.x * 2.0f);
		if (ImGui::Button("Add##newtag") || add) {
			std::string tag = ShotTags::Clean(newTag);
			if (!tag.empty()) {
				const size_t known = ShotTags::Find(state.tags, tag);
				if (known < state.tags.size()) {
					tag = state.tags[known]; // Written the same way everywhere.
				} else {
					host.menuPlaceTag(tag, "");
				}
				set(tag, true);
			}
			addingTag = false;
		}
		if (std::any_of(std::begin(ShotTags::Common), std::end(ShotTags::Common), [this](const char* tag) { return !ShotTags::Has(state.tags, tag); })) {
			next(ImGui::CalcTextSize("Bring back the basic tags").x + ImGui::GetStyle().FramePadding.x * 2.0f);
			if (ImGui::Button("Bring back the basic tags")) {
				host.menuBasicTags();
				addingTag = false;
			}
		}
	}
	ShotTags::List others; // On shots, but not in the list. Older ones, or from somebody else.
	const auto gather = [&](const std::string& tag) {
		if (others.size() < 40 && !ShotTags::IsDifficulty(tag) && !ShotTags::Has(state.tags, tag) && !ShotTags::Has(others, tag)) {
			others.push_back(tag);
		}
	};
	for (const auto& shot : *state.shots) {
		for (const auto& tag : ShotTags::Split(shot.tags)) gather(tag);
	}
	if (state.listed) {
		for (const auto& shot : *state.listed) {
			for (const auto& tag : shot.tags) gather(tag);
		}
	}
	if (!others.empty()) {
		ImGui::SetCursorPosX(start);
		ImGui::TextDisabled("Also on your shots");
		x = start;
		for (const auto& tag : others) {
			button(tag, nullptr, nullptr);
		}
	}
	ImGui::SetCursorPosX(start);
	if (!askedTag.empty() && ShotTags::Same(state.tagInUse, askedTag) && (ShotTags::Has(state.tags, askedTag) || ShotTags::Has(others, askedTag))) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(WARN, "Take \"%s\" off %d %s in %d %s?", askedTag.c_str(), state.tagShots, state.tagShots == 1 ? "shot" : "shots",
			state.tagPacks, state.tagPacks == 1 ? "shot pack" : "shot packs");
		if (state.tagInPlan) {
			tooltip("One of your plans uses this tag too. It won't find shots with it anymore.");
		}
		ImGui::SameLine();
		if (ImGui::Button("Delete tag")) {
			host.menuDeleteTag(askedTag, true);
			askedTag.clear();
		}
		ImGui::SameLine();
		if (ImGui::Button("Keep it")) {
			askedTag.clear();
		}
	} else if (!state.tagUndo.empty()) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Deleted \"%s\"", state.tagUndo.c_str());
		ImGui::SameLine();
		if (ImGui::Button("Undo##tag")) {
			host.menuUndoTag();
		}
	} else {
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Click to add or take off. Drag to move.");
	}
}

// Right-click on a shot: its tags, or those of all the selected ones. Changes them right away.
void SettingsMenu::tagPopup(SettingsMenuHost& host) {
	if (!ImGui::BeginPopup("shot tags")) {
		return;
	}
	const auto& shots = tagTargets.shots;
	if (tagTargets.revision != state.shotsRevision || shots.empty() || shots.back() >= state.shots->size()) { // The list changed.
		ImGui::CloseCurrentPopup();
		ImGui::EndPopup();
		return;
	}
	if (shots.size() == 1) {
		const auto& shot = (*state.shots)[shots.front()];
		ImGui::TextUnformatted(("Tags of shot " + shot.number + (shot.name.empty() ? "" : ": " + shot.name)).c_str());
	} else {
		ImGui::Text("Tags of %d shots", static_cast<int>(shots.size()));
	}
	ImGui::Spacing();
	std::vector<ShotTags::List> tags;
	for (size_t i : shots) {
		tags.push_back(ShotTags::Split((*state.shots)[i].tags));
	}
	tagButtons(host, [&tags](const std::string& tag) {
		const auto count = std::count_if(tags.begin(), tags.end(), [&tag](const ShotTags::List& t) { return ShotTags::Has(t, tag); });
		return count == 0 ? 0 : count < static_cast<std::ptrdiff_t>(tags.size()) ? 1 : 2;
	}, [&](const std::string& tag, bool on) {
		host.menuTagShots(tagTargets, on ? ShotTags::List{} : ShotTags::List{tag}, on ? ShotTags::List{tag} : ShotTags::List{});
	}, 0);
	ImGui::EndPopup();
}

void SettingsMenu::addShotButton(SettingsMenuHost& host) {
	if (ImGui::Button("+ Add a shot")) {
		ImGui::OpenPopup("add a shot");
	}
	tooltip("Puts a shot in this shot pack.");
	bool take = false;
	if (ImGui::BeginPopup("add a shot")) {
		if (ImGui::MenuItem("Paste a copied shot")) {
			host.menuPasteShot();
		}
		tooltip(("Copy a shot first, or the text that a friend sent you.\nTo copy your own, freeze on it and " + press("cpt_copy") + ".").c_str());
		take = ImGui::MenuItem("From another shot pack...", nullptr, false, state.presets.size() > 1);
		ImGui::Separator();
		ImGui::TextDisabled("Or freeze in Freeplay and %s.\nFor replays, see the Controls tab.", press("cpt_do_checkpoint").c_str());
		ImGui::EndPopup();
	}
	if (take) {
		takeFrom.clear();
		takeOn.clear();
		ImGui::OpenPopup("Add from another shot pack");
	}
	takeShotsPopup(host);
}

// Pick a shot pack on the left, then its shots on the right.
void SettingsMenu::takeShotsPopup(SettingsMenuHost& host) {
	if (!ImGui::BeginPopupModal("Add from another shot pack", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		return;
	}
	const float font = ImGui::GetFontSize();
	const bool opened = ImGui::IsWindowAppearing();
	if (opened) {
		presetSearch[0] = '\0';
	}
	ImGui::SetNextItemWidth(font * 20.0f);
	ImGui::InputTextWithHint("##search", "Search your shot packs", presetSearch, sizeof(presetSearch));
	ImGui::BeginChild("presets", ImVec2(font * 23.0f, font * 20.0f), true);
	presetRows(host, opened, state.currentPreset, false, [&](size_t i, bool) {
		ImGui::PushID(static_cast<int>(i));
		if (ImGui::Selectable(presetLabel(state.presets[i]).c_str(), state.presets[i] == takeFrom, ImGuiSelectableFlags_DontClosePopups)) {
			takeFrom = state.presets[i];
			takeOn.clear();
			lastTaken = 0;
			host.menuListPackShots(takeFrom);
		}
		ImGui::PopID();
	});
	ImGui::EndChild();
	ImGui::SameLine();
	ImGui::BeginChild("shots", ImVec2(font * 25.0f, font * 20.0f), true);
	const auto shots = !takeFrom.empty() && state.packShotsOf == takeFrom ? state.packShots : nullptr;
	if (takeFrom.empty()) {
		ImGui::TextDisabled("Pick a shot pack on the left.");
	} else if (!shots) {
		ImGui::TextDisabled("Looking...");
	} else if (shots->empty()) {
		ImGui::TextDisabled("This shot pack has no shots.");
	} else {
		if (takeOn.size() != shots->size()) {
			takeOn.assign(shots->size(), false);
			lastTaken = 0;
		}
		ImGuiListClipper clipper(static_cast<int>(shots->size()));
		while (clipper.Step()) {
			for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
				const size_t i = static_cast<size_t>(row);
				const auto& shot = (*shots)[i];
				ImGui::PushID(row);
				bool on = takeOn[i];
				if (ImGui::Checkbox(("Shot " + shot.number + "##take").c_str(), &on)) {
					const size_t other = ImGui::GetIO().KeyShift ? lastTaken : i;
					for (size_t k = std::min(i, other); k <= std::max(i, other); k++) {
						takeOn[k] = on;
					}
					lastTaken = i;
				}
				ImGui::SameLine(font * 7.0f);
				if (shot.name.empty()) {
					ImGui::TextDisabled("%s", shot.ball.c_str());
				} else {
					ImGui::TextUnformatted(shot.name.c_str());
				}
				shotPicture(shot, row, 0);
				if (shot.twin >= 0) {
					ImGui::SameLine(font * 17.0f);
					ImGui::TextColored(WARN, "Already here");
					tooltip("The shot pack you have open has the same shot, or a mirrored one.");
				}
				ImGui::PopID();
			}
		}
	}
	ImGui::EndChild();
	const size_t count = shots && takeOn.size() == shots->size() ? static_cast<size_t>(std::count(takeOn.begin(), takeOn.end(), true)) : 0;
	const bool full = count > 0 && count == takeOn.size();
	beginDisabled(count == 0);
	if (ImGui::Button((count < 2 ? "Add shot###take" : "Add " + std::to_string(count) + " shots###take").c_str(), ImVec2(font * 9.0f, 0)) && count > 0) {
		std::vector<size_t> picked;
		for (size_t i = 0; i < takeOn.size(); i++) {
			if (takeOn[i]) {
				picked.push_back(i);
			}
		}
		host.menuTakeShots(takeFrom, picked, takeOn.size());
		ImGui::CloseCurrentPopup();
	}
	endDisabled();
	tooltip("Puts copies in the shot pack you have open. The shots also stay in the other one.");
	ImGui::SameLine();
	beginDisabled(takeOn.empty());
	if (ImGui::Button(full ? "Select none###takeall" : "Select every shot###takeall")) {
		takeOn.assign(takeOn.size(), !full);
	}
	endDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Cancel")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
}

void SettingsMenu::shotsTab(SettingsMenuHost& host) {
	updateSelection();
	if (tourStep == 1) {
		tourShots(host);
	}
	heading("Shot pack");
	presetBar(host);

	heading("Shots");
	if (selected.empty()) {
		ImGui::TextWrapped("This shot pack has no shots yet. To add one, freeze in Freeplay and %s, or click \"+ Add a shot\".", press("cpt_do_checkpoint").c_str());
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
	addShotButton(host);
	ImGui::SameLine();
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
		ImGui::SameLine(font * 29.0f);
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
		std::stable_sort(tags.begin(), tags.end(), [this](const std::string& a, const std::string& b) { // In your own order.
			const auto rank = [this](const std::string& tag) { return ShotTags::IsDifficulty(tag) ? 0 : 1 + ShotTags::Find(state.tags, tag); };
			return rank(a) < rank(b);
		});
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
	const int twice = static_cast<int>(std::count_if(view.begin(), view.end(), [this](size_t i) { return (*state.shots)[i].extra && !(*state.shots)[i].locked; }));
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
	} else if (none && twice > 0) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextColored(WARN, twice == 1 ? "1 shot is in here twice." : "%d shots are in here twice.", twice);
		tooltip("Shots that start exactly the same, also when one of them is mirrored. Boost, flip, tags and names can be different.");
		ImGui::SameLine();
		if (ImGui::Button("Select the extra ones")) {
			for (size_t i : view) {
				selected[i] = (*state.shots)[i].extra && !(*state.shots)[i].locked;
			}
		}
		tooltip("Selects them, so you can delete or move them. The first one of each stays.");
	} else if (none) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Select shots to change or delete them. Drag them to change the order, or right-click for tags.");
	} else {
		beginDisabled(busy);
		if (ImGui::Button("Edit...")) {
			const auto& shot = (*state.shots)[selection.shots.front()];
			std::snprintf(shotName, sizeof(shotName), "%s", shot.name.c_str());
			std::snprintf(shotNote, sizeof(shotNote), "%s", shot.note.c_str());
			tagsBefore = ShotTags::Join(commonTags(selection.shots));
			addingTag = false;
			askedTag.clear();
			tagUndoSeen = state.tagUndo;
			host.menuListShots();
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
		{
			auto tags = ShotTags::Split(shotTags); // The same text, so typing works too.
			const auto known = state.tagUndo;
			const auto write = [this](const ShotTags::List& list, char* to, size_t size) {
				if (ShotTags::Join(list).size() < size) {
					std::snprintf(to, size, "%s", ShotTags::Join(list).c_str());
				}
			};
			tagButtons(host, [&tags](const std::string& tag) { return ShotTags::Has(tags, tag) ? 2 : 0; }, [&](const std::string& tag, bool on) {
				if (on) {
					ShotTags::Add(tags, tag);
				} else {
					ShotTags::Remove(tags, tag);
				}
				write(tags, shotTags, sizeof(shotTags));
			}, column);
			if (known != tagUndoSeen) { // A tag was deleted or came back, so the text must follow.
				const std::string changed = known.empty() ? tagUndoSeen : known;
				auto before = ShotTags::Split(tagsBefore);
				tags = ShotTags::Split(shotTags);
				if (!known.empty()) {
					ShotTags::Remove(tags, changed);
					ShotTags::Remove(before, changed);
				} else if (deletedTagOn) {
					ShotTags::Add(tags, changed);
					ShotTags::Add(before, changed);
				}
				write(tags, shotTags, sizeof(shotTags));
				tagsBefore = ShotTags::Join(before);
				tagUndoSeen = known;
			}
		}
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
	const float widths[] = {font * 6.5f, font * 9.6f, font * 5.7f, font * 3.6f, font * 5.7f, font * 7.0f, font * 5.3f, font * 6.1f, font * 3.6f};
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
	cell(2); ImGui::TextDisabled("Difficulty");
	tooltip("Easy, medium or hard. Trainings use it to pick your shots.\nClick it again to take it off. On a selected shot, it changes all the selected ones.");
	cell(3); ImGui::TextDisabled("Type");
	tooltip("Click it to switch. With Save, touch the ball and keep it out for 2 seconds. A goal counts as a miss.");
	cell(4); ImGui::TextDisabled("Ball speed");
	cell(5); ImGui::TextDisabled("Boost");
	helpMarker("How much boost you start the shot with. Drag, or hold Ctrl and click to type a number.\n"
		"Only matters if boost is limited in Freeplay. With unlimited boost you never run out.");
	cell(6); ImGui::TextDisabled("Flip");
	helpMarker("On: you start the shot with a flip, like after a flip reset, with no time limit.\n"
		"Off: you start without one. You still get it back by touching the ground or the ball with all four wheels.\n"
		"A time next to it means you had already jumped when you saved the shot, so the flip runs out after that long.\n"
		"Turn it off and on again to remove the time limit.");
	if (scores) {
		cell(7);
		ImGui::TextDisabled("Score");
		tooltip(mastery > 0 ? "Your last 10 tries. Point at a score to see all of them." : "Goals out of tries, or saves out of tries.");
	}
	ImGui::Separator();
	bool boostRowVisible = false;
	const bool canDrag = ownOrder && !busy && view.size() > 1;
	bool sourceVisible = false;
	size_t dropAt = view.size() + 1; // None.
	const auto dragShots = [&](size_t i) {
		if (!canDrag || !ImGui::BeginDragDropSource()) {
			return;
		}
		sourceVisible = true;
		draggedShots = selected[i] ? selection : ShotSelection{state.shotsRevision, {i}};
		ImGui::SetDragDropPayload("FPC_SHOT", "", 1);
		if (draggedShots.shots.size() == 1) {
			ImGui::Text("Move shot %s", (*state.shots)[draggedShots.shots.front()].number.c_str());
		} else {
			ImGui::Text("Move %d shots", static_cast<int>(draggedShots.shots.size()));
		}
		ImGui::EndDragDropSource();
	};
	scrollWhileDragging();
	bool openTags = false;
	ImGuiListClipper clipper(static_cast<int>(view.size())); // Only visible rows cost anything.
	while (clipper.Step()) {
		for (int position = clipper.DisplayStart; position < clipper.DisplayEnd; position++) {
			const size_t i = view[static_cast<size_t>(position)];
			const int row = static_cast<int>(i);
			const auto& shot = (*state.shots)[i];
			ImGui::PushID(row);
			bool ticked = selected[i];
			const float top = ImGui::GetCursorScreenPos().y;
			if (ImGui::Checkbox(("Shot " + shot.number).c_str(), &ticked)) {
				const size_t at = static_cast<size_t>(position); // Ranges follow the list as shown.
				const size_t other = ImGui::GetIO().KeyShift ? std::min(lastClicked, view.size() - 1) : at;
				for (size_t k = std::min(at, other); k <= std::max(at, other); k++) {
					selected[view[k]] = ticked;
				}
				lastClicked = at;
			}
			dragShots(i);
			cell(1);
			const int difficulty = shot.tags.empty() ? -1 : ShotTags::DifficultyOf(ShotTags::Split(shot.tags));
			{ // The whole name can be dragged. Long ones must not run into the next column.
				const ImVec2 at = ImGui::GetCursorScreenPos();
				const ImVec2 room(widths[1] - font * 0.5f, ImGui::GetFrameHeight());
				ImGui::InvisibleButton("##drag shot", room);
				auto* draw = ImGui::GetWindowDrawList();
				draw->PushClipRect(at, ImVec2(at.x + room.x, at.y + room.y), true);
				draw->AddText(ImVec2(at.x, at.y + ImGui::GetStyle().FramePadding.y), ImGui::GetColorU32(shot.name.empty() ? ImGuiCol_TextDisabled : ImGuiCol_Text),
					(shot.name.empty() ? shot.ball : shot.name).c_str());
				draw->PopClipRect();
				dragShots(i);
			}
			shotPicture(shot, row, mastery);
			cell(2);
			for (int level = 0; level < 3; level++) {
				const ImVec4& lit = DIFFICULTY[level];
				const float dim = level == difficulty ? 1.0f : 0.3f;
				if (level > 0) {
					ImGui::SameLine(0, font * 0.15f);
				}
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(lit.x * dim, lit.y * dim, lit.z * dim, 1.0f));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(lit.x * 0.8f, lit.y * 0.8f, lit.z * 0.8f, 1.0f));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, lit);
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ImGui::GetStyle().FramePadding.y));
				static const char* letters[] = {"E##level", "M##level", "H##level"};
				if (ImGui::Button(letters[level], ImVec2(font * 1.6f, 0))) {
					const ShotSelection these = selected[i] ? selection : ShotSelection{state.shotsRevision, {i}};
					if (level == difficulty) {
						host.menuTagShots(these, {ShotTags::Difficulty[level]}, {});
					} else {
						host.menuTagShots(these, {}, {ShotTags::Difficulty[level]});
					}
				}
				ImGui::PopStyleVar();
				ImGui::PopStyleColor(3);
				tooltip(ShotTags::Difficulty[level]);
			}
			cell(3);
			ImGui::PushStyleColor(ImGuiCol_Button, shot.save ? ImVec4(0.65f, 0.40f, 0.10f, 1.0f) : ImGui::GetStyleColorVec4(ImGuiCol_Button));
			if (ImGui::Button(shot.save ? "Save" : "Shot")) {
				host.menuSetShotType({state.shotsRevision, {i}}, !shot.save);
			}
			ImGui::PopStyleColor();
			tooltip(shot.save ? "A goal counts as a miss. Click to make it a shot." : "A goal counts as a success. Click to make it a save.");
			cell(4); ImGui::Text("%d km/h", shot.ballSpeed);
			cell(5);
			ImGui::PushItemFlag(ImGuiItemFlags_Disabled, busy);
			int boost = boostRow == row ? boostValue : shot.boost;
			ImGui::SetNextItemWidth(widths[5] - font);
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
			cell(6);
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
				cell(7);
				const char* word = shot.save ? "saves" : "goals";
				ImGui::Text("%d/%d %s", mastery > 0 ? shot.recentGoals : shot.goals, mastery > 0 ? std::min(shot.tries, 10) : shot.tries, word);
				tooltip(("In total: " + std::to_string(shot.goals) + " " + word + " in " + std::to_string(shot.tries) + " tries").c_str());
			}
			cell(8);
			if (ImGui::Button("Go to")) {
				host.menuGoToShot({state.shotsRevision, {i}});
			}
			cell(9);
			const auto* twin = shot.twin >= 0 && static_cast<size_t>(shot.twin) < state.shots->size() ? &(*state.shots)[static_cast<size_t>(shot.twin)] : nullptr;
			if (row == state.shotOnScreen) {
				ImGui::TextColored(GOOD, "On screen");
				if (twin != nullptr) {
					tooltip(((shot.twinSame ? "The same as shot " : "Almost the same as shot ") + twin->number).c_str());
				}
				ImGui::SameLine(0, font * 0.4f);
				beginDisabled(busy || shot.locked);
				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.14f, 0.13f, 1.0f));
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.75f, 0.22f, 0.20f, 1.0f));
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.85f, 0.25f, 0.22f, 1.0f));
				ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ImGui::GetStyle().FramePadding.y));
				if (ImGui::Button("X##delete", ImVec2(font * 1.4f, 0)) && !busy && !shot.locked) {
					auto after = selected; // The others stay selected.
					after.erase(after.begin() + static_cast<std::ptrdiff_t>(i));
					host.menuDeleteShots({state.shotsRevision, {i}});
					expect(after);
				}
				ImGui::PopStyleVar();
				ImGui::PopStyleColor(3);
				endDisabled();
				tooltip(shot.locked ? "This shot is locked. Unlock it first, with More..." : "Delete this shot. Undo delete brings it back.");
			} else if (twin != nullptr && shot.twinSame) {
				ImGui::TextColored(WARN, "Same as %s", twin->number.c_str());
				tooltip(("Shot " + shot.number + " and shot " + twin->number + " start exactly the same, or mirrored.\nThe boost, flip, tags or name may be different.").c_str());
			} else if (shot.skipped) {
				ImGui::TextDisabled("Skipped");
			} else if (shot.copy && !variedOn) {
				ImGui::TextDisabled("Left out");
			} else if (twin != nullptr) {
				ImGui::TextDisabled("Almost %s", twin->number.c_str());
				tooltip(("The ball and the car start in the same places as in shot " + twin->number + ", or mirrored.\nOnly a speed or a direction is different.").c_str());
			} else if (mastery > 0 && shot.recentGoals >= mastery) {
				ImGui::TextColored(GOOD, "Learned");
			} else {
				ImGui::TextDisabled(shot.locked ? "Locked" : shot.vary > 0 && variedOn ? "Varied" : "");
			}
			const float half = ImGui::GetStyle().ItemSpacing.y * 0.5f;
			const float mouse = ImGui::GetIO().MousePos.y;
			if (ImGui::IsMouseClicked(1) && mouse >= top - half && mouse < top + ImGui::GetFrameHeight() + half &&
				ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem)) {
				tagTargets = selected[i] ? selection : ShotSelection{state.shotsRevision, {i}};
				openTags = true;
			}
			bool after = false;
			if (canDrag && dropLine("FPC_SHOT", after, 0, top - half, top + ImGui::GetFrameHeight() + half)) {
				dropAt = i + (after ? 1 : 0);
			}
			ImGui::PopID();
		}
	}
	const ImGuiPayload* held = ImGui::GetDragDropPayload();
	if (held != nullptr && held->IsDataType("FPC_SHOT") && !sourceVisible && ImGui::IsMouseDown(0)) {
		// It scrolled out of view, and only visible rows are drawn. Keep holding it.
		if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceExtern)) {
			ImGui::SetDragDropPayload("FPC_SHOT", "", 1);
			ImGui::Text(draggedShots.shots.size() == 1 ? "Move %d shot" : "Move %d shots", static_cast<int>(draggedShots.shots.size()));
			ImGui::EndDragDropSource();
		}
	}
	if (dropAt <= view.size() && draggedShots.revision == state.shotsRevision) {
		std::vector<bool> moving(selected.size(), false);
		for (size_t i : draggedShots.shots) {
			moving[i] = true;
		}
		const auto order = ShotOrder::Dropped(moving, dropAt);
		tourShot = true;
		if (!ShotOrder::Unchanged(order)) {
			host.menuDropShots(draggedShots, dropAt);
			expect(ShotOrder::Pick(selected, order));
		}
	}
	if (!boostRowVisible || (boostSent && !busy && ImGui::GetTime() - changeSent >= 1.0)) {
		boostRow = -1; // Scrolled away, or the change was refused.
		boostSent = false;
	}
	ImGui::EndChild();
	if (openTags) {
		addingTag = false;
		askedTag.clear();
		host.menuListShots(); // For the tags that other shot packs use.
		ImGui::OpenPopup("shot tags");
	}
	tagPopup(host);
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

// For 5 more minutes. The one that switches the camera in the game, unless the player picks another.
void SettingsMenu::moreTimeButton(SettingsMenuHost& host) {
	static const std::vector<std::string> keys = {"camera", "XboxTypeS_A", "XboxTypeS_B", "XboxTypeS_X", "XboxTypeS_Y", "XboxTypeS_LeftShoulder", "XboxTypeS_RightShoulder",
		"XboxTypeS_LeftTrigger", "XboxTypeS_RightTrigger", "XboxTypeS_LeftThumbStick", "XboxTypeS_RightThumbStick", "XboxTypeS_DPad_Up", "XboxTypeS_DPad_Down",
		"XboxTypeS_DPad_Left", "XboxTypeS_DPad_Right", "off"};
	const std::string now = host.menuGet("cpt_more_time_key");
	std::vector<std::string> names;
	std::vector<const char*> options;
	int current = 0;
	for (size_t i = 0; i < keys.size(); i++) {
		names.push_back(keys[i] == "camera" ? "My camera button" : keys[i] == "off" ? "Off" : friendlyKey(keys[i]));
		current = keys[i] == now ? static_cast<int>(i) : current;
	}
	for (const auto& name : names) {
		options.push_back(name.c_str());
	}
	const int picked = combo("Hold for 5 more minutes", options, current,
		"On the last try of a step, hold this button for a second to go on for 5 more minutes.\nAt the end of a training, it trains the shots you missed.\nMy camera button: whatever switches between ball and car camera in your game settings.");
	if (picked >= 0) {
		host.menuSet("cpt_more_time_key", keys[static_cast<size_t>(picked)]);
	}
}

void SettingsMenu::controlsTab(SettingsMenuHost& host) {
	heading("Setup");
	setupControlsButton(host);

	heading("Change a button");
	ImGui::TextWrapped("Go into Freeplay, click Change, then press the controller button, keyboard key or extra mouse button you want.");
	ImGui::Spacing();
	updateCapture(host);
	for (const auto& c : COMMANDS) {
		if (c.command == std::string("cpt_menu_down") && state.bindings[c.command].key.empty() && capturing != c.command) {
			continue; // Only the keyboard needs it.
		}
		bindingRow(host, c.command, c.label, c.help);
	}
	moreTimeButton(host);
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

static const char* const FINISHER = "Shots I missed";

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
	for (const auto& tag : state.tags) place(tag); // In your own order.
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
bool SettingsMenu::shotPicker(SettingsMenuHost& host, std::vector<std::string>& packs, std::vector<std::string>& tags, float height, bool* all, int* cap) {
	const int mastery = toInt(host.menuGet("cpt_mastery"));
	if (learnedList != state.listed.get() || learnedGoals != mastery) {
		learnedList = state.listed.get();
		learnedGoals = mastery;
		learnedOf.clear();
		for (const auto& shot : state.listed ? *state.listed : std::vector<SettingsMenuListed>()) {
			auto& count = learnedOf[shot.preset];
			count.first += mastery > 0 && shot.recent >= mastery ? 1 : 0;
			count.second++;
		}
	}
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
	const bool everything = ImGui::SmallButton("All##packs");
	if (everything) {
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
	const bool progress = mastery > 0 && !learnedOf.empty(); // "5/12" instead of "12".
	const float legend = ImGui::CalcTextSize("learned").x;
	if (progress) {
		ImGui::SameLine();
		const float at = ImGui::GetWindowContentRegionMax().x - legend;
		if (ImGui::GetCursorPosX() <= at) {
			ImGui::SetCursorPosX(at);
			ImGui::TextDisabled("learned");
			tooltip("How many shots of each shot pack you have learned, and how many there are.");
		} else {
			ImGui::NewLine();
		}
	}
	const auto numbers = [&](size_t from, size_t to) {
		int learned = 0, count = 0;
		for (size_t i = from; i < to; i++) {
			const auto known = learnedOf.find(state.presets[i]);
			learned += progress && known != learnedOf.end() ? known->second.first : 0;
			count += progress && known != learnedOf.end() ? known->second.second : shots(i);
		}
		return progress ? std::to_string(learned) + "/" + std::to_string(count) : std::to_string(count);
	};

	const bool anyTags = !tags.empty() || (state.listed && std::any_of(state.listed->begin(), state.listed->end(), [](const SettingsMenuListed& shot) {
		return std::any_of(shot.tags.begin(), shot.tags.end(), [](const std::string& tag) { return !TagShots::IsDifficulty(tag); }); }));
	const float below = anyTags || cap ? ImGui::GetTextLineHeight() + ImGui::GetStyle().ItemSpacing.y * 2.0f : 0.0f;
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
		if (line(presetLabel(state.presets[i]), "pick " + state.presets[i], numbers(i, i + 1), indent, on, false)) {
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
				if (toInt(host.menuGet("cpt_one_block")) != 0) {
					openBlocks.clear();
				}
				openBlocks.insert(block);
			}
		}
		const bool hovered = ImGui::IsItemHovered();
		ImGui::RenderArrow(ImGui::GetWindowDrawList(), ImVec2(at.x, at.y + (ImGui::GetFrameHeight() - font) * 0.5f),
			ImGui::GetColorU32(hovered ? ImGuiCol_Text : ImGuiCol_TextDisabled), open ? ImGuiDir_Down : ImGuiDir_Right, 0.7f);
		ImGui::SameLine(0, 0);
		const bool whole = full > 0 && on >= full;
		if (line(block, "block " + block, numbers(i, end), 0, whole, on > 0 && !whole)) {
			for (size_t j = i; j < end; j++) {
				pick(state.presets[j], !whole && shots(j) > 0);
			}
		}
		for (size_t j = i; open && j < end; j++) {
			packLine(j, arrow * 1.6f);
		}
		i = end;
	}
	ImGui::PopStyleVar(2);
	ImGui::EndChild();
	const ImVec2 row = ImGui::GetCursorPos();
	float levels = 0; // Room for the difficulty, next to the tags.
	if (cap) {
		const float pad = ImGui::GetStyle().FramePadding.x * 2.0f, gap = font * 0.2f;
		const char* names[] = {"Easy", "Medium", "Hard"};
		const auto width = [&] { return ImGui::CalcTextSize(names[0]).x + ImGui::CalcTextSize(names[1]).x + ImGui::CalcTextSize(names[2]).x + pad * 3.0f + gap * 2.0f; };
		if (width() + font * 4.5f > ImGui::GetContentRegionAvail().x) {
			names[0] = "E";
			names[1] = "M";
			names[2] = "H";
		}
		levels = width();
		static const char* help[] = {"Only easy shots", "Easy and medium shots", "Easy, medium and hard shots"};
		ImGui::SetCursorPosX(ImGui::GetWindowContentRegionMax().x - levels);
		for (int i = 0; i < 3; i++) {
			const ImVec4 lit(DIFFICULTY[i].x * 0.75f, DIFFICULTY[i].y * 0.75f, DIFFICULTY[i].z * 0.75f, 1.0f);
			const ImVec4 off = ImGui::GetStyleColorVec4(ImGuiCol_FrameBg);
			ImGui::PushStyleColor(ImGuiCol_Button, i <= *cap ? lit : off);
			ImGui::PushStyleColor(ImGuiCol_ButtonHovered, i <= *cap ? lit : ImVec4(lit.x * 0.7f, lit.y * 0.7f, lit.z * 0.7f, 1.0f));
			ImGui::PushStyleColor(ImGuiCol_ButtonActive, lit);
			if (i > 0) {
				ImGui::SameLine(0, gap);
			}
			if (ImGui::SmallButton((std::string(names[i]) + "###cap" + std::to_string(i)).c_str())) {
				*cap = i;
			}
			ImGui::PopStyleColor(3);
			tooltip(help[i]);
		}
	}
	if (!anyTags) {
		return everything;
	}
	ImGui::SetCursorPos(row);
	std::string names;
	for (const auto& tag : tags) {
		names += (names.empty() ? "" : ", ") + tag;
	}
	const std::string label = tags.empty() ? "+ Tags" : cap ? "Tags: " + std::to_string(tags.size()) : fitText("Tags: " + names, ImGui::GetContentRegionAvail().x - ImGui::GetStyle().FramePadding.x * 2.0f);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(tags.empty() ? ImGuiCol_TextDisabled : ImGuiCol_Text));
	if (ImGui::SmallButton((label + "###tags").c_str())) {
		ImGui::OpenPopup("pick tags");
	}
	ImGui::PopStyleColor(2);
	tooltip(tags.empty() ? "Optional. Plays only the shots with certain tags, like Wall or Flick." : names.c_str());
	if (ImGui::BeginPopup("pick tags")) {
		ImGui::TextUnformatted(all && *all ? "Only shots with all of these tags" : "Only shots with one of these tags");
		ImGui::TextDisabled("%s", packs.empty() ? "From all your shot packs" : "From the shot packs you picked");
		ImGui::Spacing();
		if (state.listed) {
			tagChips(tags, font * 34.0f, &packs);
		}
		if (all && std::count_if(tags.begin(), tags.end(), [](const std::string& t) { return !TagShots::IsDifficulty(t); }) > 1) {
			ImGui::Spacing();
			ImGui::Checkbox("Only shots that have all of these tags", all);
		} else if (all) {
			*all = false;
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
	return everything;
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

static const float TITLE = 2.1f; // Height of a column's title, in lines of text.

// How tall the columns are without their title. They grow with the window.
static float columnHeight(bool wide) {
	const float font = ImGui::GetFontSize();
	return wide ? std::min(std::max(ImGui::GetContentRegionAvail().y - font * (TITLE + 1.0f), font * 27.5f), font * 55.0f) : font * 22.0f;
}

// A big number and a title, with a line between them and the box below. Ends with endColumn().
static void beginColumn(const char* id, int number, const char* title, float width, float height) {
	const float font = ImGui::GetFontSize();
	ImGui::BeginGroup();
	const ImVec2 at = ImGui::GetCursorScreenPos();
	auto* draw = ImGui::GetWindowDrawList();
	const std::string text = std::to_string(number);
	const float big = font * 1.6f;
	draw->AddText(ImGui::GetFont(), big, ImVec2(at.x + font * 0.2f, at.y + font * 0.15f), ImGui::GetColorU32(HEADING), text.c_str());
	draw->AddText(ImVec2(at.x + font * 1.6f, at.y + font * 0.6f), ImGui::GetColorU32(ImGuiCol_Text), title);
	draw->AddRectFilled(ImVec2(at.x, at.y + font * (TITLE - 0.15f)), ImVec2(at.x + width, at.y + font * TITLE), ImGui::GetColorU32(HEADING));
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0));
	ImGui::Dummy(ImVec2(width, font * TITLE));
	ImGui::PopStyleVar();
	ImGui::BeginChild(id, ImVec2(width, height), true);
}

static void endColumn() {
	ImGui::EndChild();
	ImGui::EndGroup();
}

std::vector<std::string> SettingsMenu::packsWithShots() const {
	std::vector<std::string> packs;
	for (size_t i = 0; i < state.presets.size() && i < state.presetShots.size(); i++) {
		if (state.presetShots[i] > 0) {
			packs.push_back(state.presets[i]);
		}
	}
	return packs;
}

// Four columns and go. Nothing is saved, except the choices for next time.
void SettingsMenu::quickSection(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	const auto exists = [this](const std::string& preset) {
		return std::find(state.presets.begin(), state.presets.end(), preset) != state.presets.end();
	};
	if (!quickReady || !std::all_of(quick.packs.begin(), quick.packs.end(), exists)) { // Renamed or deleted packs too.
		quickReady = true;
		quickNone = false;
		quick = state.quick;
		quickTags = ShotTags::Split(quick.tags);
		quickTags.erase(std::remove_if(quickTags.begin(), quickTags.end(), TagShots::IsDifficulty), quickTags.end()); // There is a limit for those.
		quick.packs.erase(std::remove_if(quick.packs.begin(), quick.packs.end(), [&](const std::string& p) { return !exists(p); }), quick.packs.end());
		if (quick.every || (quick.packs.empty() && quickTags.empty())) { // Every one, until the player picks some.
			quick.packs = packsWithShots();
		}
		quick.minutes = QuickTraining::AtLeast(QuickTraining::Types(quick), quick.minutes);
	}
	if (countedList != state.listed.get() || countedPacks != quick.packs || countedTags != quickTags || countedCap != quick.cap) {
		countedList = state.listed.get();
		countedPacks = quick.packs;
		countedTags = quickTags;
		countedCap = quick.cap;
		quickCounts = {};
		quickCounts.turn = ShotInfo::Today();
		const std::string* last = nullptr;
		bool whole = false;
		for (const auto& shot : state.listed ? *state.listed : std::vector<SettingsMenuListed>()) {
			if (!last || *last != shot.preset) { // They are in order.
				whole = quick.packs.empty() ? !quickTags.empty() : std::find(quick.packs.begin(), quick.packs.end(), shot.preset) != quick.packs.end();
			}
			last = &shot.preset;
			if (whole && (quickTags.empty() || TagShots::Match(shot.tags, quickTags, false)) &&
				(quick.cap >= 2 || TagShots::Level(ShotTags::Join(shot.tags), shot.preset) <= quick.cap)) {
				quickCounts.add(shot.kind, shot.skills, TagShots::Level(ShotTags::Join(shot.tags), shot.preset));
			}
		}
	}
	const auto& counts = quickCounts;
	auto chosen = quick;
	if (chosen.type < 0) {
		chosen.type = QuickTraining::Suggested();
		chosen.then.clear();
	}
	const auto types = quickNone ? std::vector<int>() : QuickTraining::Types(chosen);

	const float gap = ImGui::GetStyle().ItemSpacing.x;
	const float avail = ImGui::GetContentRegionAvail().x;
	const bool wide = avail >= font * 50.0f; // Otherwise two rows of two.
	const float tall = columnHeight(wide);
	const float shares[] = {1.1f, 1.45f, 0.95f, 1.3f};
	const auto column = [&](int i, const char* title) {
		const float width = wide ? std::floor((avail - gap * 3.0f) * shares[i] / 4.8f) : std::floor((avail - gap) / 2.0f);
		if (wide ? i > 0 : i % 2 == 1) {
			ImGui::SameLine();
		}
		beginColumn(("quick" + std::to_string(i)).c_str(), i + 1, title, width, tall);
	};

	column(0, "What");
	const std::string about[] = {std::to_string(counts.fresh) + " never trained", std::to_string(counts.inconsistent) + " often missed",
		std::to_string(counts.all()) + " in random order", "from easy to hard", quick.cap >= 2 ? "ends with a hard pack" : "easy, then harder"};
	ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.0f, 0.5f));
	for (const int i : QuickTraining::ORDER) {
		const auto at = std::find(types.begin(), types.end(), i);
		const bool on = at != types.end();
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(on ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
		const std::string label = std::string(QuickTraining::Name(i)) + "\n" + about[i] + "###type" + std::to_string(i);
		if (ImGui::Button(label.c_str(), ImVec2(-1.0f, font * 2.7f))) {
			auto next = types;
			if (on) {
				next.erase(next.begin() + (at - types.begin()));
			} else if (quick.type < 0) {
				next = {i}; // The suggestion wasn't a choice yet.
			} else {
				next.push_back(i);
			}
			if (!next.empty()) {
				quick.minutes = QuickTraining::AtLeast(next, quick.minutes); // More of them need more time.
			}
			quickNone = next.empty();
			quick.type = quickNone ? -1 : next.front();
			quick.then.assign(next.begin() + (quickNone ? 0 : 1), next.end());
		}
		ImGui::PopStyleColor();
		if (on) { // Its place in the order.
			const std::string number = std::to_string(at - types.begin() + 1);
			const ImVec2 end = ImGui::GetItemRectMax();
			ImGui::GetWindowDrawList()->AddText(ImVec2(end.x - ImGui::CalcTextSize(number.c_str()).x - font * 0.5f, ImGui::GetItemRectMin().y + font * 0.4f),
				ImGui::GetColorU32(ImGuiCol_Text), number.c_str());
		}
	}
	ImGui::PopStyleVar();
	ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
	ImGui::TextWrapped("Click several to play them in that order.");
	ImGui::PopStyleColor();
	endColumn();

	column(1, "Shots");
	const auto every = packsWithShots();
	const bool all = quickTags.empty() && std::all_of(every.begin(), every.end(), [&](const std::string& pack) {
		return std::find(quick.packs.begin(), quick.packs.end(), pack) != quick.packs.end(); });
	const bool list = quickList || !all || every.empty();
	if (list) {
		const bool nothing = quick.packs.empty() && quickTags.empty();
		ImGui::PushStyleColor(ImGuiCol_Text, nothing ? WARN : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("%s", nothing ? "Select at least one. Every training needs shots." : "Every training uses the shots you select here.");
		ImGui::PopStyleColor();
		quickList = !shotPicker(host, quick.packs, quickTags, 0); // "All" goes back to the short version.
	} else {
		ImGui::TextWrapped("All your shot packs (%d)", static_cast<int>(every.size()));
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("Nothing to select. The training picks the right shots.");
		ImGui::PopStyleColor();
		ImGui::Spacing();
		if (ImGui::Button("Only some...##quicklist")) {
			quickList = true;
		}
		tooltip("Choose which blocks, shot packs or tags all trainings use.");
	}
	endColumn();

	column(2, "Details");
	ImGui::TextDisabled("Minutes");
	const float quarter = std::floor((ImGui::GetContentRegionAvail().x - font * 0.9f) / 4.0f);
	for (int minutes : QuickTraining::MINUTES) {
		if (minutes != QuickTraining::MINUTES[0]) {
			ImGui::SameLine(0, font * 0.3f);
		}
		ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(minutes == quick.minutes ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ImGui::GetStyle().FramePadding.y));
		const bool fits = QuickTraining::Fits(types, minutes);
		beginDisabled(!fits);
		if (ImGui::Button((std::to_string(minutes) + "##minutes").c_str(), ImVec2(quarter, 0)) && fits) {
			quick.minutes = minutes;
		}
		endDisabled();
		ImGui::PopStyleVar();
		ImGui::PopStyleColor();
		tooltip(fits ? nullptr : "Too short for everything you picked in step 1.");
	}
	ImGui::Dummy(ImVec2(0, font * 0.6f));
	ImGui::TextDisabled("Difficulty");
	capPicker(quick.cap, ImGui::GetContentRegionAvail().x);
	if (QuickTraining::Has(types, QuickTraining::WarmUp)) {
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("%s", quick.cap >= 2 ? "The warm-up ends with Maktuf's own training pack. It's hard: with \"Up to medium\" it uses your shots instead." :
			"The warm-up only uses your own shots.");
		ImGui::PopStyleColor();
	}
	endColumn();

	column(3, "Your training");
	quick.tags = ShotTags::Join(quickTags);
	chosen = quick; // With what was just clicked.
	if (chosen.type < 0) {
		chosen.type = QuickTraining::Suggested();
	}
	const auto plan = QuickTraining::Make(chosen, counts);
	const auto parts = QuickTraining::Parts(chosen, counts);
	const auto picked = QuickTraining::Types(chosen);
	const bool ownVary = QuickTraining::Has(picked, QuickTraining::Full) || QuickTraining::Has(picked, QuickTraining::Inconsistent); // They decide when.
	const bool ready = state.listed && !quickNone && QuickTraining::CanStart(chosen, counts);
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
	} else if (quickNone) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("Pick what to train in step 1.");
		ImGui::PopStyleColor();
	} else if (!ready) {
		ImGui::PushStyleColor(ImGuiCol_Text, WARN);
		ImGui::TextWrapped("%s", counts.all() > 0 ? "No inconsistent shots here. Train new shots first: the ones you often miss show up by themselves." :
			quick.packs.empty() && quickTags.empty() ? "Pick your shots in step 2 first." :
			quick.cap < 2 || !quickTags.empty() ? "No shots fit. Pick more shot packs, fewer tags or a higher difficulty." :
			"No shots in there yet. Pick another shot pack, or add shots on the Shots tab.");
		ImGui::PopStyleColor();
	} else {
		for (const auto& part : parts) {
			const bool inside = parts.size() > 1 && part.steps.size() > 1;
			if (inside) {
				int total = 0;
				for (const auto& step : part.steps) {
					total += step.minutes;
				}
				ImGui::TextDisabled("%d min", total);
				ImGui::SameLine(font * 3.7f);
				ImGui::TextWrapped("%s:", part.name.c_str());
			}
			for (const auto& step : part.steps) {
				const int skill = Skills::Single(step.skills);
				std::string what = step.pack() ? step.title + ", a training pack" :
					step.which == Practice::EasyShots ? skill != Skills::None ? "Basics: " + std::string(Skills::Name(skill)) : "Your easiest shots" :
					step.which == Practice::EveryShot && step.mode == Practice::WeakShots ? "All shots, missed ones more" :
					step.which == Practice::EveryShot ? step.vary != 0 || step.cap > 1 ? "Random shots" : step.cap == 1 ? "Easy and medium, mixed" : "Easy shots, mixed" :
					step.which == Practice::JustTrained ? "The same ones, mixed" :
					step.which == Practice::NewShots && counts.fresh == 0 ? "Least trained shots" :
					step.which == Practice::InconsistentShots && counts.inconsistent == 0 ? "The ones you just missed" : QuickTraining::WhichName(step.which);
				if (!step.pack()) {
					const bool varies = step.vary > 0 || (step.vary < 0 && usualVary);
					what += step.tries > 1 ? ", " + std::to_string(step.tries) + " tries each" + (step.mirror >= Trainer::BothForSome && (step.skills & Skills::NeedBothSides) ? " side" : "") : "";
					what += step.vary > 1 ? ", more variation" : step.vary == 1 ? ", a little variation" : varies ? ", with variation" : "";
					what += step.mirror == Trainer::RandomSide || (step.mirror == Trainer::BothOrUsual && usualMirror) ? ", both sides" : "";
				}
				const float in = inside ? font * 0.9f : 0.0f;
				ImGui::SetCursorPosX(ImGui::GetCursorPosX() + in);
				ImGui::TextDisabled("%d min", step.minutes);
				ImGui::SameLine(font * 3.7f + in);
				ImGui::TextWrapped("%s", what.c_str());
			}
		}
	}
	ImGui::EndChild();
	const auto toggle = [&](const char* label, int& choice, bool full, bool usual, const char* help) {
		bool on = choice < 0 ? full || usual : choice == 1;
		if (ImGui::Checkbox(label, &on)) {
			choice = !on ? 0 : full || usual ? -1 : 1;
		}
		tooltip(help);
	};
	toggle("Variation", quick.vary, ownVary, usualVary, "Changes the ball and your car a little on every try. Never while you warm up, only near the end.");
	toggle("Mirroring", quick.mirror, true, usualMirror, "Aerials and finishes are always trained on both sides. Other shots only near the end.\nOff: every shot stays on its own side.");
	ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), bottom));
	startButton("START TRAINING", ready, [&] {
		const auto all = packsWithShots(); // Then new shot packs join in the next time.
		chosen.every = all.size() > 1 && std::all_of(all.begin(), all.end(), [&](const std::string& pack) {
			return std::find(chosen.packs.begin(), chosen.packs.end(), pack) != chosen.packs.end(); });
		quick.every = chosen.every;
		host.menuStartQuick(chosen, plan);
	}, -1.0f);
	beginDisabled(!ready || drafting);
	if (ImGui::Button("Customize...", ImVec2(-1.0f, font * 2.0f))) {
		setDraft(plan, plan.name);
	}
	endDisabled();
	tooltip(drafting ? "You have a new plan that isn't saved yet. Save or discard it on My plans first." :
		"Opens it on My plans, to change every step. You can save it as your own plan there.");
	endColumn();
}

// A new plan that only exists here until it's saved.
void SettingsMenu::setDraft(const Trainer::Plan& plan, const std::string& name) {
	rememberPlans();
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
			const int length = step.minutes * 60 + state.planLength; // With what was added on the last try.
			ImGui::ProgressBar(std::min(1.0f, state.planSeconds / static_cast<float>(length)), ImVec2(font * 24.0f, 0),
				(std::to_string(played) + " of " + minutesText((length + 30) / 60)).c_str());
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
		"Your training waits while this menu is open. Close it and drive to go on.");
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
		rememberPlans();
		sendPlans(host, plans, state.plan == moved ? moved - 1 : state.plan == moved - 1 ? moved : state.plan);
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
	ImGui::TextDisabled("All the shots in the plans go along, also the ones picked by tags, with their names and notes. Your scores don't.\nTraining packs open by their code, so nobody needs them in their favorites.\nThey add it with \"Import...\" on this page.");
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

// ---- My plans: the steps of one plan, in four columns like Quick training.

// What the player made, without how it went.
std::string SettingsMenu::plansKey(std::vector<Trainer::Plan> plans) {
	for (auto& plan : plans) {
		plan.done = 0;
		plan.score = -1;
	}
	return Trainer::Encode({plans, 0});
}

// Before every change on My plans, so it can be undone.
void SettingsMenu::rememberPlans() {
	if (planUndo.empty()) {
		planKey = plansKey(state.plans);
	}
	if (planUndo.size() >= 30) {
		planUndo.erase(planUndo.begin());
	}
	planUndo.push_back({state.plans, state.plan, draft, drafting, onDraft, stepAt});
}

void SettingsMenu::undoPlans(SettingsMenuHost& host) {
	auto last = planUndo.back();
	planUndo.pop_back();
	for (auto& plan : last.plans) { // What was trained since then stays.
		for (const auto& now : state.plans) {
			if (now.name == plan.name) {
				plan.done = now.done;
				plan.score = now.score;
			}
		}
	}
	const bool other = last.plan != state.plan || plansKey(last.plans) != plansKey(state.plans);
	draft = last.draft;
	drafting = last.drafting;
	onDraft = last.onDraft;
	std::snprintf(planName, sizeof(planName), "%s", draft.name.c_str());
	convertCode.clear();
	minutesRow = -1;
	loadedStep = -1;
	if (other) {
		sendPlans(host, last.plans, last.plan);
	}
	knownPlans = state.plans.size();
	stepsOf = onDraft && drafting ? -1 : static_cast<int>(state.plan);
	const size_t count = stepsOf < 0 ? draft.steps.size() : state.plan < state.plans.size() ? state.plans[state.plan].steps.size() : 0;
	selectStep(count == 0 ? 0 : std::min(last.step, count - 1), count);
}

// On the right of the row with the plans.
void SettingsMenu::undoButton(SettingsMenuHost& host) {
	const float width = ImGui::CalcTextSize("Undo").x + ImGui::GetStyle().FramePadding.x * 2.0f;
	ImGui::SameLine();
	ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - width));
	const bool none = planUndo.empty();
	beginDisabled(none);
	const bool clicked = ImGui::Button("Undo##plans") && !none;
	endDisabled();
	if (clicked) {
		undoPlans(host);
	}
}

// A training pack became a shot pack: the step that asked for it uses it now.
void SettingsMenu::finishConvert(SettingsMenuHost& host) {
	if (convertCode.empty() || state.importedTraining.number == convertAfter) {
		return;
	}
	const auto made = state.importedTraining;
	const std::string code = convertCode;
	convertCode.clear();
	if (made.code != code || !hasPack(made.preset)) {
		return;
	}
	const auto change = [&](std::vector<Trainer::Step>& steps) {
		const auto fits = [&code](const Trainer::Step& s) { return s.code == code; };
		auto at = convertStep < steps.size() && fits(steps[convertStep]) ? steps.begin() + static_cast<std::ptrdiff_t>(convertStep) :
			std::find_if(steps.begin(), steps.end(), fits);
		if (at == steps.end()) {
			return false;
		}
		Trainer::Step next;
		next.preset = made.preset;
		next.minutes = at->minutes;
		*at = next;
		return true;
	};
	if (convertDraft) {
		auto next = draft;
		if (drafting && change(next.steps)) {
			rememberPlans();
			draft = next;
		}
		return;
	}
	auto plans = state.plans;
	for (auto& plan : plans) {
		if (plan.name == convertPlan && change(plan.steps)) {
			rememberPlans();
			sendPlans(host, plans, state.plan);
			return;
		}
	}
}

// Sends the plans to the game. Until it answers, the menu goes on with these, so quick clicks don't get lost.
void SettingsMenu::sendPlans(SettingsMenuHost& host, const std::vector<Trainer::Plan>& plans, size_t current) {
	planKey = plansKey(plans);
	host.menuSetPlans(plans, current);
	sentPlans.plans = plans;
	sentPlans.plan = current;
	sentAt = ImGui::GetTime();
	state.plans = plans;
	state.plan = current;
}

// How much every try changes if a step has no choice of its own.
static int usualVariation(SettingsMenuHost& host) {
	Variation::Settings now;
	for (size_t i = 0; i < now.size(); i++) {
		now[i] = host.menuGet(Variation::NAMES[i]);
	}
	return Variation::Find(now);
}

// The small line under a step: "Random, small variation, mirrored".
static std::string stepDetails(const Trainer::Step& step, int usualVary, bool usualMirror) {
	if (step.pack()) {
		return "Training pack of the game";
	}
	static const char* amounts[] = {"", ", small variation", ", medium variation", ", large variation", ", with variation"};
	const int vary = step.vary < 0 ? usualVary : step.vary;
	return std::string(step.finisher() ? "Until each is fixed" : QuickTraining::HowName(step)) + amounts[vary] +
		(step.mirror == 1 || (step.mirror < 0 && usualMirror) ? ", mirrored" : step.mirror > 1 ? ", aerials on both sides" : "");
}

static int planMinutes(const Trainer::Plan& plan) {
	int minutes = 0;
	for (const auto& step : plan.steps) {
		minutes += step.minutes;
	}
	return minutes;
}

// One small list with every saved plan, and the buttons to get more.
void SettingsMenu::planPicker(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	const bool onPlan = state.plan < state.plans.size();
	const std::string shown = drafting && onDraft ? "New plan, not saved yet" : onPlan ? state.plans[state.plan].name : "No plans yet";
	const float width = std::min(font * 24.0f, ImGui::GetContentRegionAvail().x - font * 28.5f);
	ImGui::SetNextItemWidth(width);
	ShotOrder::Order planOrder;
	if (ImGui::BeginCombo("##plan", shown.c_str(), ImGuiComboFlags_HeightLarge)) {
		const bool canDrag = state.plans.size() > 1 && !state.planRunning; // Changing plans stops a training.
		const bool dragging = ImGui::GetDragDropPayload() != nullptr;
		std::vector<std::string> groups;
		for (const auto& plan : state.plans) {
			groups.push_back(plan.program);
		}
		scrollWhileDragging();
		if (canDrag) {
			ImGui::TextDisabled("Drag to change the order");
		}
		// A plan of a program moves inside it. The others, and whole programs, move among each other.
		const auto drag = [&](size_t i, const char* kind, const std::string& name) {
			if (canDrag && ImGui::BeginDragDropSource()) {
				draggedPlan = i;
				ImGui::SetDragDropPayload(kind, "", 1);
				ImGui::Text("Move %s", name.c_str());
				ImGui::EndDragDropSource();
			}
		};
		const auto drop = [&](size_t i, bool inside, int side) {
			bool after = false;
			if (inside && (draggedPlan >= groups.size() || groups[draggedPlan] != groups[i])) {
				return;
			}
			if (canDrag && dropLine(inside ? "FPC_INSIDE" : "FPC_PLAN", after, side)) {
				planOrder = ShotOrder::DroppedInGroups(groups, draggedPlan, i, after, !inside);
			}
		};
		const auto line = [&](size_t i, float indent) {
			const auto& plan = state.plans[i];
			const bool selected = i == state.plan && !(drafting && onDraft);
			ImGui::PushID(static_cast<int>(i));
			ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
			const std::string info = plan.program.empty() ? std::to_string(plan.steps.size()) + (plan.steps.size() == 1 ? " step, " : " steps, ") + minutesText(planMinutes(plan)) :
				plan.finished() ? "Done" : plan.times > 0 ? std::to_string(plan.done) + " of " + std::to_string(plan.times) + " times" : "Done " + std::to_string(plan.done) + " times";
			const float wide = ImGui::CalcTextSize(info.c_str()).x;
			const float right = ImGui::GetWindowContentRegionMax().x;
			const std::string name = fitText(plan.name, right - ImGui::GetCursorPosX() - wide - font);
			const bool clicked = ImGui::Selectable((name + "##planrow").c_str(), selected);
			const bool inside = !plan.program.empty();
			drag(i, inside ? "FPC_INSIDE" : "FPC_PLAN", plan.name);
			drop(i, inside, 0);
			if (inside && std::find(groups.begin() + static_cast<std::ptrdiff_t>(i) + 1, groups.end(), plan.program) == groups.end()) {
				drop(i, false, 1); // Below the last plan is below the program.
			}
			if (clicked && !selected && !dragging) {
				onDraft = false;
				if (i != state.plan) {
					pickedPlan = static_cast<int>(i);
				}
			}
			ImGui::SameLine(right - wide);
			ImGui::TextDisabled("%s", info.c_str());
			ImGui::PopID();
		};
		if (drafting && ImGui::Selectable("New plan, not saved yet##draft", onDraft)) {
			onDraft = true;
			std::snprintf(planName, sizeof(planName), "%s", draft.name.c_str());
		}
		std::vector<std::string> programs;
		for (size_t i = 0; i < state.plans.size(); i++) {
			const std::string program = state.plans[i].program;
			if (program.empty()) {
				line(i, 0);
				continue;
			}
			if (std::find(programs.begin(), programs.end(), program) != programs.end()) {
				continue;
			}
			programs.push_back(program);
			ImGui::PushID(static_cast<int>(i));
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::InvisibleButton("##program", ImVec2(std::max(font, ImGui::GetContentRegionAvail().x), ImGui::GetTextLineHeight()));
			ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(HEADING), program.c_str());
			drag(i, "FPC_PLAN", program);
			drop(i, false, -1);
			ImGui::PopID();
			for (size_t j = i; j < state.plans.size(); j++) {
				if (state.plans[j].program == program) {
					line(j, font);
				}
			}
		}
		ImGui::EndCombo();
	}
	tooltip("Your saved plans. Pick one to train with it or change it.");
	if (!planOrder.empty() && !ShotOrder::Unchanged(planOrder)) {
		rememberPlans();
		const auto plans = ShotOrder::Pick(state.plans, planOrder);
		sendPlans(host, plans, ShotOrder::Find(planOrder, state.plan) == ShotOrder::NOT_FOUND ? 0 : ShotOrder::Find(planOrder, state.plan));
		pickedPlan = -1;
	}
	if (pickedPlan >= 0) { // Not while the list is being drawn.
		const auto plans = state.plans;
		sendPlans(host, plans, static_cast<size_t>(pickedPlan));
		pickedPlan = -1;
	}
	ImGui::SameLine();
	beginDisabled(drafting);
	if (ImGui::Button("New...")) {
		ImGui::OpenPopup("new plan");
	}
	endDisabled();
	tooltip(drafting ? "Save or discard the new plan first." : "It's only added to your plans when you save it.");
	if (ImGui::BeginPopup("new plan")) {
		ImGui::TextDisabled("Start from");
		if (quickReady && !quickNone && quickCounts.all() > 0 && ImGui::MenuItem("My quick training")) {
			auto chosen = quick;
			chosen.type = quick.type >= 0 ? quick.type : QuickTraining::Suggested();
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
	importButton(host, "Import...");
	if ((drafting && onDraft) || state.plan >= state.plans.size()) {
		undoButton(host);
		return;
	}
	const size_t current = state.plan;
	ImGui::SameLine();
	if (ImGui::Button("Share...##plan")) {
		const std::string program = state.plans[current].program;
		sharePlans.assign(state.plans.size(), false);
		for (size_t i = 0; i < state.plans.size(); i++) { // The whole program, or just this one.
			sharePlans[i] = i == current || (!program.empty() && state.plans[i].program == program);
		}
		std::snprintf(programName, sizeof(programName), "%s", program.c_str());
		ImGui::OpenPopup("Share plans");
	}
	tooltip("Sends this plan with all its shots to a friend or student.");
	ImGui::SameLine();
	if (ImGui::Button("Delete...##plan")) {
		ImGui::OpenPopup("Delete plan?");
	}
	sharePlansPopup(host);
	if (state.plan < state.plans.size() &&
		confirmPopup("Delete plan?", "Delete the plan \"" + state.plans[state.plan].name + "\"? Your shot packs and shots stay.", "Delete it")) {
		auto plans = state.plans;
		plans.erase(plans.begin() + static_cast<std::ptrdiff_t>(state.plan));
		stepsOf = -2; // Another plan, even if it has the same place in the list.
		rememberPlans();
		sendPlans(host, plans, 0);
	}
	undoButton(host);
}

void SettingsMenu::selectStep(size_t step, size_t count) {
	stepAt = step;
	stepsOn.assign(count, false);
	if (step < count) {
		stepsOn[step] = true;
	}
}

// Shift selects everything from the last one that was clicked, Ctrl adds or removes one.
void SettingsMenu::clickStep(size_t step) {
	const auto& io = ImGui::GetIO();
	if (io.KeyShift && stepAt < stepsOn.size()) {
		for (size_t i = 0; i < stepsOn.size(); i++) {
			stepsOn[i] = (io.KeyCtrl && stepsOn[i]) || (i >= std::min(stepAt, step) && i <= std::max(stepAt, step));
		}
	} else if (io.KeyCtrl) {
		const bool only = stepsOn[step] && std::count(stepsOn.begin(), stepsOn.end(), true) == 1;
		stepsOn[step] = !stepsOn[step] || only;
		stepAt = stepsOn[step] ? step : static_cast<size_t>(std::find(stepsOn.begin(), stepsOn.end(), true) - stepsOn.begin());
	} else {
		selectStep(step, stepsOn.size());
	}
}

// 1: the steps. Returns whether the plan changed.
bool SettingsMenu::stepList(SettingsMenuHost& host, std::vector<Trainer::Step>& steps) {
	const float font = ImGui::GetFontSize();
	const int usualVary = usualVariation(host);
	const bool usualMirror = host.menuGet("cpt_mirror_loads") == "1";
	bool changed = false;
	stepsOn.resize(steps.size(), false);
	const bool dragging = ImGui::GetDragDropPayload() != nullptr;
	size_t dropAt = steps.size() + 1; // None.
	scrollWhileDragging();
	for (size_t i = 0; i < steps.size(); i++) {
		const auto& step = steps[i];
		ImGui::PushID(static_cast<int>(i));
		const ImVec2 at = ImGui::GetCursorScreenPos();
		const float wide = ImGui::GetContentRegionAvail().x;
		if (ImGui::Selectable("##step", stepsOn[i], 0, ImVec2(0, font * 2.5f)) && !dragging) {
			clickStep(i);
		}
		const bool pointed = ImGui::IsItemHovered();
		if (steps.size() > 1 && ImGui::BeginDragDropSource()) {
			draggedSteps.assign(steps.size(), false);
			draggedSteps[i] = true;
			if (stepsOn[i]) {
				draggedSteps = stepsOn;
			}
			const int count = static_cast<int>(std::count(draggedSteps.begin(), draggedSteps.end(), true));
			ImGui::SetDragDropPayload("FPC_STEP", "", 1);
			ImGui::Text(count == 1 ? "Move step %d" : "Move %d steps", count == 1 ? static_cast<int>(i) + 1 : count);
			ImGui::EndDragDropSource();
		}
		bool after = false;
		if (dropLine("FPC_STEP", after)) {
			dropAt = i + (after ? 1 : 0);
		}
		const std::string number = std::to_string(i + 1), minutes = std::to_string(step.minutes) + " min";
		const std::string name = step.finisher() ? FINISHER : QuickTraining::Source(step);
		const bool gone = packGone(step);
		const std::string details = gone ? "Shot pack not found" : stepDetails(step, usualVary, usualMirror);
		const float left = font * 1.7f, end = ImGui::CalcTextSize(minutes.c_str()).x + font * 0.3f;
		const std::string shownName = fitText(name, wide - left - end - font * 0.5f), shownDetails = fitText(details, wide - left);
		if (shownName != name || shownDetails != details) {
			tooltip((name + "\n" + details).c_str());
		}
		auto* draw = ImGui::GetWindowDrawList();
		const ImU32 bright = ImGui::GetColorU32(ImGuiCol_Text), quiet = ImGui::GetColorU32(pointed ? ImGuiCol_Text : ImGuiCol_TextDisabled);
		draw->AddText(ImVec2(at.x + font * 0.3f, at.y + font * 0.1f), pointed ? bright : ImGui::GetColorU32(HEADING), number.c_str());
		draw->AddText(ImVec2(at.x + left, at.y + font * 0.1f), bright, shownName.c_str());
		draw->AddText(ImVec2(at.x + wide - end, at.y + font * 0.1f), quiet, minutes.c_str());
		draw->AddText(ImVec2(at.x + left, at.y + font * 1.25f), gone && !pointed ? ImGui::GetColorU32(WARN) : quiet, shownDetails.c_str());
		ImGui::PopID();
	}
	if (dropAt <= steps.size() && draggedSteps.size() == steps.size()) {
		const auto order = ShotOrder::Dropped(draggedSteps, dropAt);
		if (!ShotOrder::Unchanged(order)) {
			steps = ShotOrder::Pick(steps, order);
			stepsOn = ShotOrder::Pick(stepsOn, order);
			stepAt = std::min(ShotOrder::Find(order, stepAt), steps.size() - 1);
			changed = true;
		}
	}
	if (steps.empty()) {
		ImGui::TextWrapped("A plan is a list of steps. Add the first one.");
	}
	const bool full = steps.size() >= Trainer::MaxSteps;
	beginDisabled(full);
	if (ImGui::Button("+ Add step", ImVec2(-1.0f, 0))) {
		ImGui::OpenPopup("add step");
	}
	endDisabled();
	tooltip(full ? "This plan is full." : nullptr);
	if (steps.size() > 1) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("Drag to move. Shift or Ctrl + click selects several");
		ImGui::PopStyleColor();
	}
	bool pickPack = false;
	const auto add = [&](const Trainer::Step& step) {
		steps.push_back(step);
		selectStep(steps.size() - 1, steps.size());
		changed = true;
	};
	if (ImGui::BeginPopup("add step")) {
		if (ImGui::MenuItem("Shot packs")) {
			add({firstPack(), Practice::InOrder, 5});
		}
		tooltip("Your own shots. Choose which ones in column 2.");
		if (ImGui::MenuItem("Training pack...")) {
			trainingSearch[0] = 0;
			host.menuListTraining();
			pickPack = true;
		}
		tooltip("Takes you to a training pack of the game for some minutes, then goes on with the plan.");
		if (ImGui::MenuItem(FINISHER)) {
			add({"", Practice::InOrder, 5});
		}
		tooltip("Brings back the shots you missed this session, from every shot pack you played.");
		ImGui::EndPopup();
	}
	if (pickPack) {
		ImGui::OpenPopup("Add a training pack");
	}
	SettingsMenuTraining pack;
	if (pickTraining("Add a training pack", "The plan opens the training pack for you, and goes on by itself when the time is up.", false, pack)) {
		add({"", Practice::InOrder, 5, pack.code, pack.name});
	}
	return changed;
}

// The shot pack in use, or the first one with shots.
std::string SettingsMenu::firstPack() {
	std::string first = state.currentPreset;
	for (size_t i = 0; i < state.presets.size() && i < state.presetShots.size(); i++) {
		if (state.presetShots[i] > 0) {
			if (state.presets[i] == state.currentPreset) {
				return state.currentPreset;
			}
			first = first.empty() || first == state.currentPreset ? state.presets[i] : first;
		}
	}
	return first;
}

bool SettingsMenu::hasPack(const std::string& preset) {
	return std::find(state.presets.begin(), state.presets.end(), preset) != state.presets.end();
}

// Whether none of the shot packs of a step are left, for example because the files were deleted.
bool SettingsMenu::packGone(const Trainer::Step& step) {
	if (step.pack() || step.finisher()) {
		return false;
	}
	return step.packs.empty() ? !step.preset.empty() && !hasPack(step.preset) :
		std::none_of(step.packs.begin(), step.packs.end(), [this](const std::string& preset) { return hasPack(preset); });
}

// 2: the shots of the step that is selected.
bool SettingsMenu::stepShots(SettingsMenuHost& host, Trainer::Step& step) {
	const float font = ImGui::GetFontSize();
	const auto useShots = [&] {
		if (!ImGui::Button("Use shot packs instead")) {
			return false;
		}
		Trainer::Step next;
		next.preset = firstPack();
		next.minutes = step.minutes;
		step = next;
		return true;
	};
	if (step.pack()) {
		ImGui::TextWrapped("%s", step.title.c_str());
		ImGui::TextDisabled("%s", step.code.c_str());
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("A training pack of the game. It opens by itself.");
		ImGui::PopStyleColor();
		ImGui::Spacing();
		if (ImGui::Button("Change...")) {
			trainingSearch[0] = 0;
			host.menuListTraining();
			ImGui::OpenPopup("Choose a training pack");
		}
		SettingsMenuTraining pack;
		if (pickTraining("Choose a training pack", "This step opens the training pack for you.", false, pack)) {
			step.code = pack.code;
			step.title = pack.name;
			return true;
		}
		ImGui::Spacing();
		if (ImGui::Button("Make it a shot pack")) {
			convertCode = step.code;
			convertStep = stepAt;
			convertDraft = drafting && onDraft;
			convertPlan = convertDraft ? "" : state.plans[state.plan].name;
			convertAfter = state.importedTraining.number;
			host.menuImportTraining(step.code, "");
		}
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("Copies its shots, so you get scores, variation and mirroring. This step uses the copy.");
		ImGui::PopStyleColor();
		ImGui::Spacing();
		return useShots();
	}
	if (step.finisher()) {
		ImGui::TextWrapped("The shots you missed since you opened the game, from every shot pack you played.");
		ImGui::Spacing();
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("A shot is done when you make it twice in a row. The step ends early when all of them are.");
		ImGui::PopStyleColor();
		ImGui::Spacing();
		return useShots();
	}
	const auto source = [&step] {
		std::string all = step.preset + "|" + step.tags + "|" + (step.all ? "1" : "0");
		for (const auto& preset : step.packs) {
			all += "|" + preset;
		}
		return all;
	};
	if (loadedStep != static_cast<int>(stepAt) || loadedPlan != stepsOf || loadedSource != source()) {
		loadedStep = static_cast<int>(stepAt);
		loadedPlan = stepsOf;
		loadedSource = source();
		stepPacks = step.preset.empty() ? step.packs : std::vector<std::string>{step.preset};
		stepPacks.erase(std::remove_if(stepPacks.begin(), stepPacks.end(), [this](const std::string& preset) { return !hasPack(preset); }), stepPacks.end());
		stepTags = ShotTags::Split(step.tags);
		stepAll = step.all;
	}
	bool changed = false;
	const bool nothing = stepPacks.empty() && stepTags.empty();
	const std::string missing = packGone(step) ? "Its shot pack isn't here any more, so this step is skipped. Pick other shots." :
		"Pick some shots. Until then this step keeps the ones it had.";
	const float below = (nothing ?
		ImGui::CalcTextSize(missing.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x).y + ImGui::GetStyle().ItemSpacing.y : 0.0f);
	const auto packs = stepPacks;
	const auto tags = stepTags;
	const bool all = stepAll;
	const int cap = step.cap;
	shotPicker(host, stepPacks, stepTags, ImGui::GetContentRegionAvail().y - below, &stepAll, &step.cap);
	changed = step.cap != cap;
	if ((packs != stepPacks || tags != stepTags || all != stepAll) && !(stepPacks.empty() && stepTags.empty())) {
		step.preset.clear();
		step.packs = stepPacks;
		step.tags = ShotTags::Join(stepTags);
		step.all = stepAll;
		step.tidy();
		loadedSource = source();
		changed = true;
	}
	if (nothing) {
		ImGui::PushStyleColor(ImGuiCol_Text, WARN);
		ImGui::TextWrapped("%s", missing.c_str());
		ImGui::PopStyleColor();
	}
	return changed;
}

// 3: how the selected steps are played. With several, a choice goes to all of them.
bool SettingsMenu::stepHow(SettingsMenuHost& host, std::vector<Trainer::Step>& steps) {
	const float font = ImGui::GetFontSize();
	const int row = static_cast<int>(stepAt);
	std::vector<size_t> on;
	for (size_t i = 0; i < steps.size(); i++) {
		if (stepsOn[i]) {
			on.push_back(i);
		}
	}
	const auto usesShots = [](const Trainer::Step& s) { return !s.pack() && !s.finisher(); };
	const auto usesBall = [](const Trainer::Step& s) { return !s.pack(); };
	const auto anyStep = [](const Trainer::Step&) { return true; };
	// The clicked step if this is something it has, otherwise the first one that does. Null if none do.
	const auto shown = [&](auto fits) -> const Trainer::Step* {
		if (fits(steps[stepAt])) {
			return &steps[stepAt];
		}
		const auto found = std::find_if(on.begin(), on.end(), [&](size_t i) { return fits(steps[i]); });
		return found == on.end() ? nullptr : &steps[*found];
	};
	const auto differ = [&](auto fits, auto value) {
		const auto* first = shown(fits);
		return std::any_of(on.begin(), on.end(), [&](size_t i) { return fits(steps[i]) && value(steps[i]) != value(*first); });
	};
	bool changed = false;
	const auto each = [&](auto fits, auto change) {
		for (const size_t i : on) {
			if (fits(steps[i])) {
				change(steps[i]);
			}
		}
		changed = true;
	};
	const auto label = [font](const char* text, bool mixed) {
		ImGui::TextDisabled(mixed ? "%s (different)" : "%s", text);
	};
	const auto space = [font] { ImGui::Dummy(ImVec2(0, font * 0.15f)); };
	ImGui::PushID(row);
	label("Minutes", differ(anyStep, [](const Trainer::Step& s) { return s.minutes; }));
	int minutes = minutesRow == row ? minutesValue : steps[stepAt].minutes;
	bool touched = false, busy = false;
	ImGui::PushButtonRepeat(true); // Hold to go faster.
	const ImVec2 square(ImGui::GetFrameHeight(), 0);
	if (ImGui::Button("-", square)) {
		minutes = std::max(minutes - 1, 1);
		touched = true;
	}
	busy |= ImGui::IsItemActive();
	ImGui::SameLine(0, font * 0.2f);
	ImGui::SetNextItemWidth(font * 2.8f);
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
		minutesFor = on;
	}
	if (minutesRow == row && !busy) { // Saved once, not on every click while holding.
		changed |= applyMinutes(steps);
	}

	if (const auto* step = shown(usesShots)) {
		const bool mixedHow = differ(usesShots, [](const Trainer::Step& s) { return s.which * 10 + (s.which == 0 ? s.mode : 0); });
		space();
		label("Which shots", false);
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::BeginCombo("##how", mixedHow ? "Different" : QuickTraining::HowName(*step), ImGuiComboFlags_HeightLarge)) {
			static const std::pair<int, const char*> modes[] = {
				{Practice::InOrder, "One after another."},
				{Practice::Random, "Any of them, never the same one twice in a row."},
				{Practice::WeakShots, "Every shot can come up, but the ones you miss come back more often."},
				{Practice::SameShot, "Stays on one shot until you learn it."}};
			const int oldWhich = step->which, oldMode = step->mode;
			ImGui::TextDisabled("All shots");
			for (const auto& mode : modes) {
				const bool same = !mixedHow && oldWhich == 0 && mode.first == oldMode;
				if (ImGui::Selectable(QuickTraining::ModeName(mode.first), same) && !same) {
					each(usesShots, [&](Trainer::Step& s) {
						s.which = 0;
						s.mode = mode.first;
					});
				}
				tooltip(mode.second);
			}
			ImGui::Spacing();
			ImGui::TextDisabled("Only some");
			static const std::pair<int, const char*> kinds[] = {
				{Practice::EasyShots, "The easy ones, to warm up. By their tags, or else by the name of the shot pack and your goals."},
				{Practice::MediumShots, "Mostly the medium ones, with a few hard ones in between."},
				{Practice::NewShots, "Shots you have never trained, easy ones first. If there are none left, those you trained least."},
				{Practice::InconsistentShots, "Only shots you often miss: less than 6 of the last 10 went well. If there are none, every shot."},
				{Practice::KnownShots, "Shots you make at least 6 of 10 times. If there are none, every shot."},
				{Practice::RestedShots, "Shots you trained before, but not in the last 2 weeks. If there are none, every shot.\nThis is counted since the update that added it, so it needs 2 weeks to find the first ones."}};
			for (const auto& kind : kinds) {
				const bool same = !mixedHow && oldWhich == kind.first;
				if (ImGui::Selectable(QuickTraining::OnlyName(kind.first), same) && !same) {
					each(usesShots, [&](Trainer::Step& s) {
						s.which = kind.first;
						s.mode = kind.first == Practice::InconsistentShots ? Practice::WeakShots :
							kind.first == Practice::KnownShots || kind.first == Practice::RestedShots || kind.first == Practice::MediumShots ? Practice::Random : Practice::InOrder;
					});
				}
				tooltip(kind.second);
			}
			ImGui::EndCombo();
		}
		if (step->skills != 0) { // From a quick training that was customized.
			space();
			label("Skill", false);
			ImGui::SetNextItemWidth(-1.0f);
			const int skill = Skills::Single(step->skills);
			if (ImGui::BeginCombo("##stepskill", skill == Skills::None ? "Several" : Skills::Name(skill), ImGuiComboFlags_HeightLarge)) {
				for (int i = 0; i < Skills::Count; i++) {
					if (ImGui::Selectable(Skills::Name(i), i > 0 && i == skill)) {
						each(usesShots, [&](Trainer::Step& s) { s.skills = Skills::Bit(i); });
					}
				}
				ImGui::EndCombo();
			}
			tooltip("Only shots for this skill. Found by their tags, or else by the name of the shot pack or block.");
		}
		if (step->tries > 0) {
			space();
			bool more = true;
			if (ImGui::Checkbox((std::to_string(step->tries) + " tries for each shot").c_str(), &more)) {
				each(usesShots, [&](Trainer::Step& s) { s.tries = 0; });
			}
			tooltip("Without it, the usual number of tries.");
		}
		space();
		label("Learned at", false);
		const int usual = std::min(std::max(toInt(host.menuGet("cpt_mastery")), 0), Trainer::MaxLearn);
		const auto learn = [usual](const Trainer::Step& s) { return s.learn < 0 ? usual : s.learn; };
		const auto goals = [](int count) { return count == 0 ? std::string("Never") : std::to_string(count) + "/10"; };
		const bool mixed = differ(usesShots, learn);
		const int now = learn(*step);
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::BeginCombo("##learn", mixed ? "Different" : goals(now).c_str(), ImGuiComboFlags_HeightLarge)) {
			for (int count = 0; count <= Trainer::MaxLearn; count++) {
				const bool same = !mixed && count == now;
				if (ImGui::Selectable(goals(count).c_str(), same) && !same) {
					each(usesShots, [count](Trainer::Step& s) { s.learn = count; });
				}
			}
			ImGui::EndCombo();
		}
		tooltip("Goals or saves in the last 10 tries to learn a shot. Learned shots make way for the others.\nPick less for hard shots and more for easy ones.");
	}
	if (const auto* step = shown(usesBall)) {
		const int usual = usualVariation(host);
		const auto vary = [usual](const Trainer::Step& s) { return s.vary < 0 ? usual : s.vary; };
		const bool mixed = differ(usesBall, vary);
		const int now = mixed ? -1 : vary(*step);
		space();
		label("Variation", mixed);
		static const char* names[] = {"Off", "S", "M", "L", "Own"};
		static const char* help[] = {"Exactly as saved.", "Small: the ball and the car change a little on every try.", "Medium: a bit more.", "Large: every try is quite different.",
			"Your own amounts, from Training settings."};
		const int count = usual == Variation::Custom ? 5 : 4;
		const float gap = font * 0.2f;
		const float wide = std::floor((ImGui::GetContentRegionAvail().x - gap * (count - 1)) / count);
		for (int i = 0; i < count; i++) {
			if (i > 0) {
				ImGui::SameLine(0, gap);
			}
			ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(i == now ? ImGuiCol_ButtonActive : ImGuiCol_FrameBg));
			ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ImGui::GetStyle().FramePadding.y));
			if (ImGui::Button((std::string(names[i]) + "##stepvary").c_str(), ImVec2(wide, 0)) && i != now) {
				each(usesBall, [i](Trainer::Step& s) { s.vary = i == Variation::Custom ? -1 : i; });
			}
			ImGui::PopStyleVar();
			ImGui::PopStyleColor();
			tooltip(help[i]);
		}
		space();
		const bool usualMirror = host.menuGet("cpt_mirror_loads") == "1";
		const auto mirrored = [usualMirror](const Trainer::Step& s) { return s.mirror < 0 ? usualMirror : s.mirror == 1; };
		const bool some = differ(usesBall, mirrored);
		bool mirror = !some && mirrored(*step);
		if (ImGui::Checkbox(some ? "Mirroring (different)###stepmirror" : step->mirror > 1 ? "Mirroring (now: aerials, finishes)###stepmirror" : "Mirroring###stepmirror", &mirror)) {
			each(usesBall, [mirror](Trainer::Step& s) { s.mirror = mirror ? 1 : 0; });
		}
		tooltip("Sometimes plays the shot from the other side, so you practice both.");
	}

	space();
	const std::string these = "These " + std::to_string(on.size()) + " steps";
	label(on.size() > 1 ? these.c_str() : "This step", false);
	const float gap = font * 0.3f;
	const float third = std::floor((ImGui::GetContentRegionAvail().x - gap * 2.0f) / 3.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0, ImGui::GetStyle().FramePadding.y));
	const bool first = on.front() == 0, last = on.back() + 1 >= steps.size();
	beginDisabled(first);
	const bool up = ImGui::Button("Up##step", ImVec2(third, 0)) && !first;
	endDisabled();
	ImGui::SameLine(0, gap);
	beginDisabled(last);
	const bool down = ImGui::Button("Down##step", ImVec2(third, 0)) && !last;
	endDisabled();
	ImGui::SameLine(0, gap);
	const bool remove = ImGui::Button("Remove##step", ImVec2(third, 0));
	ImGui::PopStyleVar();
	if (on.size() == 1 && !steps[stepAt].pack()) {
		if (ImGui::Button("Use a training pack...", ImVec2(-1.0f, 0))) {
			trainingSearch[0] = 0;
			host.menuListTraining();
			ImGui::OpenPopup("Use a training pack");
		}
		SettingsMenuTraining pack;
		if (pickTraining("Use a training pack", "This step opens the training pack for you.", false, pack)) {
			const int length = steps[stepAt].minutes;
			steps[stepAt] = {"", Practice::InOrder, length, pack.code, pack.name};
			changed = true;
		}
	}
	ImGui::PopID();
	if (up || down) {
		if (down) {
			std::reverse(on.begin(), on.end()); // The last one goes first, to make room.
		}
		stepsOn.assign(steps.size(), false);
		for (const size_t i : on) {
			const size_t to = up ? i - 1 : i + 1;
			std::swap(steps[i], steps[to]);
			stepsOn[to] = true;
		}
		stepAt = up ? stepAt - 1 : stepAt + 1;
		changed = true;
	}
	if (remove) {
		for (auto i = on.rbegin(); i != on.rend(); ++i) {
			steps.erase(steps.begin() + static_cast<std::ptrdiff_t>(*i));
		}
		selectStep(steps.empty() ? 0 : std::min(on.front(), steps.size() - 1), steps.size());
		changed = true;
	}
	return changed;
}

// The minutes that were typed or clicked, for the steps that were selected then.
bool SettingsMenu::applyMinutes(std::vector<Trainer::Step>& steps) {
	for (const size_t i : minutesFor) {
		if (i < steps.size()) {
			steps[i].minutes = std::min(std::max(minutesValue, 1), Trainer::MaxMinutes);
		}
	}
	minutesRow = -1;
	return true;
}

// 4: the whole plan, and what to do with it. Returns whether it changed.
bool SettingsMenu::planOverview(SettingsMenuHost& host, Trainer::Plan& plan, bool unsaved) {
	const float font = ImGui::GetFontSize();
	const float line = ImGui::GetFrameHeightWithSpacing();
	const float half = std::floor((ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) / 2.0f);
	bool changed = false;
	const float bottom = ImGui::GetWindowContentRegionMax().y - font * 2.0f - ImGui::GetStyle().ItemSpacing.y - line;
	if (unsaved) {
		ImGui::TextDisabled("Name");
		ImGui::SetNextItemWidth(-1.0f);
		if (ImGui::InputText("##draftname", planName, sizeof(planName))) {
			draft.name = plan.name = planName;
		}
	}
	ImGui::BeginChild("overview", ImVec2(0, std::max(bottom - ImGui::GetCursorPosY(), font * 4.0f)), false);
	if (!unsaved) {
		ImGui::TextWrapped("%s", plan.name.c_str());
	}
	ImGui::TextDisabled("%d %s, %s", static_cast<int>(plan.steps.size()), plan.steps.size() == 1 ? "step" : "steps", minutesText(planMinutes(plan)).c_str());
	if (!plan.program.empty()) {
		int number = 0, count = 0;
		bool allDone = true;
		for (size_t i = 0; i < state.plans.size(); i++) {
			if (state.plans[i].program == plan.program) {
				count++;
				number = i == state.plan ? count : number;
				allDone = allDone && state.plans[i].finished();
			}
		}
		ImGui::Spacing();
		ImGui::TextWrapped("Plan %d of %d in %s", number, count, plan.program.c_str());
		if (allDone) {
			ImGui::PushStyleColor(ImGuiCol_Text, GOOD);
			ImGui::TextWrapped("You finished the whole program. Well done!");
			ImGui::PopStyleColor();
		}
	}
	if (plan.times > 0) {
		ImGui::TextDisabled("Done %d of %d times", std::min(plan.done, plan.times), plan.times);
	}
	if (plan.score >= 0) {
		ImGui::TextDisabled("Last time: %d%%", plan.score);
	}
	if (!plan.about.empty()) {
		ImGui::Spacing();
		ImGui::TextWrapped("%s", plan.about.c_str());
	}
	ImGui::EndChild();
	ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(), bottom));
	if (unsaved) {
		startButton("START WITHOUT SAVING", !plan.steps.empty(), [&] { host.menuStartQuick({}, plan); }, -1.0f);
		const bool full = state.plans.size() >= Trainer::MaxPlans;
		const bool ready = !plan.steps.empty();
		beginDisabled(!ready || full || trimmed(planName, " \t").empty());
		if (ImGui::Button("Save##draft", ImVec2(half, 0))) {
			rememberPlans();
			auto plans = state.plans;
			plans.push_back(plan);
			knownPlans = plans.size();
			drafting = onDraft = false;
			stepsOf = static_cast<int>(plans.size()) - 1; // Stays on the same step.
			sendPlans(host, plans, plans.size() - 1);
		}
		endDisabled();
		tooltip(full ? "You have too many plans. Delete one first." : ready ? "Adds it to your plans." : "Add a step first.");
		ImGui::SameLine();
		if (ImGui::Button("Discard", ImVec2(half, 0))) {
			rememberPlans();
			drafting = onDraft = false;
		}
		return false;
	}
	startButton("START THE PLAN", !plan.steps.empty(), [&] { host.menuStartPlan(true); }, -1.0f);
	if (ImGui::Button("Name, message...", ImVec2(-1.0f, 0))) {
		std::snprintf(planName, sizeof(planName), "%s", plan.name.c_str());
		std::snprintf(planAbout, sizeof(planAbout), "%s", plan.about.c_str());
		planTimes = plan.times;
		ImGui::OpenPopup("Plan details");
	}
	tooltip("Its name, a message for whoever plays it, and how often to do it.");
	if (ImGui::BeginPopupModal("Plan details", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
		const float width = font * 32.0f;
		ImGui::TextUnformatted("Name");
		ImGui::SetNextItemWidth(width);
		ImGui::InputText("##planname", planName, sizeof(planName));
		ImGui::TextUnformatted("Message");
		ImGui::SetNextItemWidth(width);
		ImGui::InputTextWithHint("##planabout", "Take your time. Clean touches first, speed later.", planAbout, sizeof(planAbout));
		ImGui::TextDisabled("Shows next to the plan. Good for telling a student what to focus on.");
		ImGui::TextUnformatted("Do it");
		ImGui::SetNextItemWidth(width);
		ImGui::SliderInt("##plantimes", &planTimes, 0, Trainer::MaxTimes, planTimes == 0 ? "as often as you like" : planTimes == 1 ? "%d time" : "%d times");
		planTimes = std::min(std::max(planTimes, 0), Trainer::MaxTimes);
		ImGui::Spacing();
		beginDisabled(trimmed(planName, " \t").empty());
		if (ImGui::Button("Save##plan")) {
			plan.name = planName;
			plan.about = planAbout;
			plan.times = planTimes;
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
	return changed;
}

void SettingsMenu::planColumns(SettingsMenuHost& host) {
	const float font = ImGui::GetFontSize();
	const bool unsaved = drafting && onDraft;
	if (!unsaved && state.plan >= state.plans.size()) {
		ImGui::Spacing();
		ImGui::TextWrapped("No plans yet. Press New... to make one, or Customize... on Quick training.");
		return;
	}
	const size_t current = state.plan;
	auto plan = unsaved ? draft : state.plans[current];
	auto& steps = plan.steps;
	const int which = unsaved ? -1 : static_cast<int>(current);
	if (stepsOf != which) {
		stepsOf = which;
		selectStep(0, steps.size());
		minutesRow = -1;
	}
	if (stepsOn.size() != steps.size() || stepAt >= steps.size() || !stepsOn[stepAt]) {
		selectStep(steps.empty() ? 0 : std::min(stepAt, steps.size() - 1), steps.size());
	}

	const float gap = ImGui::GetStyle().ItemSpacing.x;
	const float avail = ImGui::GetContentRegionAvail().x;
	const bool wide = avail >= font * 50.0f; // Otherwise two rows of two.
	const float tall = columnHeight(wide);
	const float shares[] = {1.25f, 1.3f, 1.15f, 1.1f};
	const auto column = [&](int i, const char* title) {
		const float width = wide ? std::floor((avail - gap * 3.0f) * shares[i] / 4.8f) : std::floor((avail - gap) / 2.0f);
		if (wide ? i > 0 : i % 2 == 1) {
			ImGui::SameLine();
		}
		beginColumn(("plan" + std::to_string(i)).c_str(), i + 1, title, width, tall);
	};
	bool changed = false;
	column(0, "Steps");
	changed |= stepList(host, steps);
	endColumn();
	const auto count = std::count(stepsOn.begin(), stepsOn.end(), true);
	if (minutesRow >= 0 && (minutesRow != static_cast<int>(stepAt) || static_cast<std::ptrdiff_t>(minutesFor.size()) != count)) {
		changed |= applyMinutes(steps); // Typed, and then went to other steps.
	}
	const std::string of = steps.empty() || count > 1 ? "" : " of step " + std::to_string(stepAt + 1);
	column(1, ("Shots" + of).c_str());
	if (steps.empty()) {
		ImGui::TextDisabled("Add a step first");
	} else if (count > 1) {
		ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		ImGui::TextWrapped("%d steps are selected. Each one keeps its own shots. Click one step to change its shots.", static_cast<int>(count));
		ImGui::PopStyleColor();
	} else {
		changed |= stepShots(host, steps[stepAt]);
	}
	endColumn();
	column(2, count > 1 ? ("How, " + std::to_string(count) + " steps").c_str() : "How");
	if (steps.empty()) {
		ImGui::TextDisabled("Add a step first");
	} else {
		changed |= stepHow(host, steps);
	}
	endColumn();
	column(3, "Your plan");
	changed |= planOverview(host, plan, unsaved);
	endColumn();
	if (!changed) {
		return;
	}
	rememberPlans();
	if (unsaved) {
		draft = plan;
	} else {
		auto plans = state.plans;
		if (current < plans.size()) {
			plans[current] = plan;
			sendPlans(host, plans, current);
		}
	}
}

// How the last training went, behind one small button.
void SettingsMenu::resultPopup(SettingsMenuHost& host) {
	if (!ImGui::BeginPopup("last training")) {
		return;
	}
	const float font = ImGui::GetFontSize();
	const auto& result = *state.result;
	const float scoreAt = font * 24.0f;
	const auto row = [&](const std::string& name, const std::string& score) {
		ImGui::TextUnformatted(fitText(name, scoreAt - font * 1.5f).c_str());
		ImGui::SameLine(scoreAt);
		ImGui::TextDisabled("%s", score.c_str());
	};
	ImGui::TextColored(HEADING, "%s", result.name.c_str());
	ImGui::Text("%d of %d tries went well, %d%%", result.goals(), result.tries(), result.percent());
	if (result.before >= 0) {
		const int more = result.percent() - result.before;
		ImGui::TextColored(more >= 0 ? GOOD : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled), more == 0 ? "The same as last time" : "Last time: %d%%", result.before);
	}
	if (result.learned > 0) {
		ImGui::TextColored(GOOD, result.learned == 1 ? "You learned %d shot" : "You learned %d shots", result.learned);
	}
	ImGui::Separator();
	for (const auto& part : result.parts) {
		row(part.name, part.tries == 0 ? "No tries" : std::to_string(part.goals) + " of " + std::to_string(part.tries) + ", " +
			std::to_string(Trainer::Result::Percent(part.goals, part.tries)) + "%");
	}
	if (!result.misses.empty()) {
		ImGui::Spacing();
		ImGui::TextColored(HEADING, "Most missed");
		for (const auto& miss : result.misses) {
			row(miss.name, std::to_string(miss.misses) + (miss.misses == 1 ? " miss" : " misses"));
		}
	}
	ImGui::Spacing();
	beginDisabled(state.missed == 0);
	if (ImGui::Button("Train the shots you missed")) {
		Trainer::Plan plan;
		plan.name = "Shots you missed";
		plan.steps.push_back({"", Practice::InOrder, 5});
		host.menuStartQuick({}, plan);
		ImGui::CloseCurrentPopup();
	}
	endDisabled();
	tooltip(state.missed == 0 ? "You made all of them twice in a row since then." : "5 minutes with only the shots you missed since you opened the game.");
	ImGui::SameLine();
	if (ImGui::Button("Close##result")) {
		ImGui::CloseCurrentPopup();
	}
	ImGui::EndPopup();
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
	if (sentAt >= 0) { // The game hasn't taken over the last change yet.
		if (ImGui::GetTime() - sentAt < 1.0 && Trainer::Encode({state.plans, state.plan}) != Trainer::Encode({sentPlans.plans, sentPlans.plan})) {
			state.plans = sentPlans.plans;
			state.plan = sentPlans.plan;
		} else {
			sentAt = -1.0;
		}
	}
	if (!planUndo.empty() && sentAt < 0 && plansKey(state.plans) != planKey) { // Changed somewhere else, for example by an import.
		planUndo.clear();
	}
	finishConvert(host);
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
	if (state.result) {
		ImGui::SameLine(0, font);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + font * 0.3f);
		ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
		ImGui::PushStyleColor(ImGuiCol_Text, GOOD);
		if (ImGui::Button(("Last training: " + state.planSummary + "###lasttraining").c_str())) {
			ImGui::OpenPopup("last training");
		}
		ImGui::PopStyleColor(2);
		tooltip("Shows how each part went, and the shots you missed most.");
		resultPopup(host);
	} else if (!state.planSummary.empty()) {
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
	planPicker(host);
	ImGui::Dummy(ImVec2(0, font * 0.2f));
	planColumns(host);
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

	if (section("Your progress", false)) {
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
	if (section("Training settings", false)) {
		heading("Learning a shot");
		slider(host, "Goals or saves to learn a shot", "cpt_mastery", 0, 10, "%d of the last 10 tries",
			"During a practice plan, you move on when you learn a shot, and it stops coming up until the rest are learned too.\nOutside a plan nothing changes, and you get no messages about it.\nEach step of a plan can also have its own number.", true);

		heading("Practice without a plan");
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

		heading("Every try");
		ImGui::TextDisabled("To end a try, %s. Or let these do it for you:", load.c_str());
		checkbox(host, "After a goal or a save, load next try automatically", "cpt_reset_on_goal",
			"Loads the next try when you score. For shots marked as Save, 2 seconds after your first touch,\nor right away if the ball goes in. Without a touch it doesn't count. Freeplay only.");
		if (toInt(host.menuGet("cpt_reset_on_goal")) != 0) {
			ImGui::Indent();
			halfSlider(host, "Wait after a goal", "cpt_goal_delay", 4,
				"0 loads the next try right away, before the goal explosion.\nWith more, you see the explosion first. The game itself starts over about 3 seconds after\nan explosion, so then your next try loads at that moment at the latest.");
			ImGui::Unindent();
		}
		checkbox(host, "When the ball touches the ground, load next try automatically", "cpt_reset_on_ball_ground",
			"Loads the next try when the ball lands. Good for air dribbles. Freeplay only.\nA ball that starts on the ground has to go up first, and the first second doesn't count.");
		slider(host, "Countdown", "cpt_countdown", 0, 5, "%d seconds",
			("Counts down before each try and then starts it by itself.\nTo stop it and stay on the shot, " + load + ".").c_str(), true);
		variationSection(host);
		checkbox(host, "Random mirroring", "cpt_mirror_loads", "Sometimes flips the shot to the other side, so you practice both.\nIn a plan, each step can have its own choice.");

		heading("Paths while frozen on a shot");
		ImGui::TextDisabled("Short lines that show where things go when you resume, if you don't touch anything.");
		checkbox(host, "Nose of the car", "cpt_path_nose", "Orange. Which way your nose is turning, and how fast. Only the rotation, not how fast you fly.");
		ImGui::SameLine(0, font * 1.5f);
		checkbox(host, "Ball", "cpt_path_ball", "White. Where the ball goes in the next second.");
		ImGui::SameLine(0, font * 1.5f);
		checkbox(host, "Car", "cpt_path_car", "Blue. Where the middle of your car goes in the next second.");
		const int style = combo("Style##paths", {"Glow", "Light trail", "Dots"}, std::min(std::max(toInt(host.menuGet("cpt_path_style")), 0), 2),
			"Glow: a soft line with a small arrow.\nLight trail: gets thinner towards its end.\nDots: one every tenth of a second, so a bigger gap means faster.");
		if (style >= 0) {
			host.menuSet("cpt_path_style", std::to_string(style));
		}
		slider(host, "Thickness##paths", "cpt_path_width", 2, 12, "%d", "For all three paths. A line gets thicker towards you and thinner away from you.");
		slider(host, "Opacity##paths", "cpt_path_opacity", 10, 100, "%d%%", "Lower blends in more with the game.");
		slider(host, "Opacity behind car and ball", "cpt_path_hidden", 0, 100, "%d%%", "The parts of a path that are behind your car or the ball are dashed. Off hides them.", true);
	}
}

void SettingsMenu::settingsTab(SettingsMenuHost& host) {
	heading("Shots and rewinding");
	checkbox(host, "Show boost while rewinding", "cpt_show_boost",
		"Shows your boost flame at the moments you were boosting.");
	checkbox(host, "Refill boost pads when loading a shot", "cpt_respawn_boost_on_checkpoint",
		"Brings back every boost pad on the field each time you load a shot. Freeplay only.");
	checkbox(host, "Hold frozen shots still", "cpt_hold_still",
		"The car and the ball don't shake while you are frozen, however fast the shot is.\nThey get their exact speed back the moment you drive.");
	checkbox(host, "Quick menu: stop at the first and last choice", "cpt_menu_ends",
		"The arrows show which way you can go. For example, shot packs go from the first to the last one of their block.\nWhen it's off, they go around: after the last one comes the first.");
	checkbox(host, "Keep only one block of shot packs open", "cpt_one_block",
		"Opening a block closes the one that was open, so the list stays short. Your favorites stay open.");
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
		if (show == 0) {
			const int pack = combo("Name of the shot pack", {"Always", "Only during a training", "Never"},
				std::min(std::max(toInt(host.menuGet("cpt_corner_pack")), 0), 2), "Above the shot number, so you know which shot pack this shot is from.");
			if (pack >= 0) {
				host.menuSet("cpt_corner_pack", std::to_string(pack));
			}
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
			"If you freeze in the middle of a flip, the flip carries on when you resume.\nShots always remember their flip. This only decides if it is used.");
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
		const auto startFlags = goToStart ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
		goToStart = false;
		if (ImGui::BeginTabItem("Start here", nullptr, startFlags)) {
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
