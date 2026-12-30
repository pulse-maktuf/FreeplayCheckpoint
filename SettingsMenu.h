/*
 * Copyright (c) 2026
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#pragma once

#include "ShotPacks.h"
#include "Trainer.h"
#include "QuickTraining.h"
#include "Variation.h"
#include "ShotTags.h"
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// Name of a key as players know it, for example "D-pad Down".
std::string friendlyKey(const std::string& key);
std::string plainKey(const std::string& key);

struct SettingsMenuBinding {
	std::string key;      // Key configured for the command, "" for none.
	bool applied = false; // Whether that key currently runs the command.
	std::string inUse; // The button that runs it now, maybe bound by hand. Empty if none.
};

struct SettingsMenuShot {
	std::string ball; // Where the ball is, for example "High, midfield".
	int ballSpeed = 0; // km/h
	int boost = 0; // Percent
	bool flip = false; // Whether you can still flip when the shot starts.
	float flipSeconds = -1; // How long, -1 for no time limit.
	bool locked = false;
	std::string name; // Given by the player, "" for none.
	int tries = 0;
	int goals = 0; // Or saves.
	int recentGoals = 0; // In the last 10 tries.
	std::string note;
	std::string tags; // Separated by commas.
	bool skipped = false;
	bool save = false; // A shot to stop.
	int vary = 0; // See ShotInfo.
	bool copy = false; // Varies, and the exact one is in the list too.
	std::string number; // As shown, like "2" or "2V" for a varied one.
	int twin = -1; // Another shot that starts like this one, also when it is mirrored.
	bool twinSame = false; // Exactly, or only almost.
	bool extra = false; // The same shot comes earlier in the list.
	float bestSeconds = 0; // 0 for none, like the next one.
	int bestSpeed = 0;
	int bestStreak = 0;
	float ballAt[3] = {0, 0, 0};
	float ballMoves[3] = {0, 0, 0};
	float carAt[3] = {0, 0, 0};
	float carYaw = 0;
};

struct SettingsMenuPack {
	ShotPacks::Pack pack;
	ShotPacks::Added added = ShotPacks::Added::No;
};

// A shot pack that is inside the plugin.
struct SettingsMenuReadyPack {
	std::string title;
	size_t index = 0;
	std::vector<std::string> presets;
	int shots = 0;
	int missing = 0; // Presets the player doesn't have.
};

// A training pack of the game.
struct SettingsMenuTraining {
	std::string name;
	std::string code;
	int shots = 0;
	bool own = false; // Made by the player, otherwise a favorite.
	std::string file;
};

// The training pack that was copied into a shot pack last.
struct SettingsMenuImported {
	std::string code;
	std::string preset;
	int number = 0; // Goes up with every one.
};

// What the Import window shows.
struct SettingsMenuFolder {
	static constexpr const char* Downloads = "downloads";
	static constexpr const char* Desktop = "desktop";
	static constexpr const char* Documents = "documents";
	static constexpr const char* ThisPC = "this pc";
	struct Entry {
		std::string name;
		std::string path;
		std::string day;
	};
	std::string path;
	std::string up; // Empty if there is nothing above it.
	bool failed = false;
	std::vector<Entry> folders;
	std::vector<Entry> files;
};
std::shared_ptr<SettingsMenuFolder> readImportFolder(const std::string& place);

struct SettingsMenuSession {
	int tries = 0;
	int goals = 0;
	int bests = 0;
	int learned = 0;
};

struct SettingsMenuBackup {
	std::string file;
	std::string preset;
	std::string when;
	int shots = 0;
};

// Shots picked in the menu, by index. The revision tells whether the list has
// changed since, so an action never touches the wrong shots.
struct ShotSelection {
	int revision = -1;
	std::vector<size_t> shots;
};

// What to change on the picked shots. -1 leaves it as it is.
struct ShotEdit {
	int save = -1;
	int boost = -1; // Percent
	int flip = -1;
	bool mirror = false;
	int vary = -1; // See ShotInfo.
	bool addSecond = false; // The shots stay exact, and each gets a copy after it that varies.
};

// A shot in any preset, without the ones that are skipped.
struct SettingsMenuListed {
	std::string preset;
	std::vector<std::string> tags;
	Practice::Which kind = Practice::NewShots;
	int recent = 0; // Goals or saves in the last 10 tries.
	bool rested = false; // Not played in a while.
	int skills = 0; // See Skills.h.
};

// Copied from the game thread, so the menu never touches game state directly.
// How often the player did something since the game was opened. The quick tour checks it off.
struct SettingsMenuSeen {
	int frozen = 0, menu = 0, played = 0, next = 0, saved = 0, deleted = 0;
};

struct SettingsMenuState {
	SettingsMenuSeen seen;
	std::vector<std::string> presets; // File names, including ".data".
	std::vector<int> presetShots; // Number of shots, in the same order.
	std::vector<std::string> presetBlocks; // The block of each, "" for none. Empty if there are no blocks.
	std::vector<std::string> blocks; // Every block in order, also the empty ones.
	std::vector<std::string> tags; // The ones to choose from, in the player's order.
	std::string tagInUse; // Waits for a yes before it is deleted.
	int tagShots = 0, tagPacks = 0; // That have it.
	bool tagInPlan = false;
	std::string tagUndo; // The last one that was deleted, "" for none.
	std::string currentPreset;
	int shotCount = 0;
	std::shared_ptr<const std::vector<SettingsMenuShot>> shots; // Replaced, never changed.
	int shotsRevision = -1;
	int shotOnScreen = -1; // Index of the frozen saved shot, -1 for none.
	bool canUndoDelete = false;
	std::shared_ptr<const std::vector<SettingsMenuBackup>> backups; // Newest first, after menuListBackups().
	std::shared_ptr<const std::vector<SettingsMenuPack>> packs; // After menuListPacks().
	std::shared_ptr<const std::vector<SettingsMenuReadyPack>> readyPacks;
	std::string packStatus;
	std::vector<std::string> newPackPresets; // From the online pack that was just added.
	std::vector<Trainer::Plan> plans;
	size_t plan = 0; // The one in use.
	std::shared_ptr<const std::vector<SettingsMenuTraining>> training; // After menuListTraining().
	std::shared_ptr<const SettingsMenuFolder> folder; // After menuListFolder().
	std::shared_ptr<const std::vector<SettingsMenuListed>> listed; // After menuListShots().
	std::shared_ptr<const std::vector<SettingsMenuShot>> packShots; // Of packShotsOf, after menuListPackShots().
	std::string packShotsOf;
	Trainer::Quick quick; // The last choices.
	Trainer::Plan playing; // The training that is on, which may not be a saved one.
	bool planRunning = false; // Also while paused.
	bool planPaused = false;
	bool planTravelling = false; // The game is loading the place of the step.
	size_t planStep = 0;
	int planSeconds = 0; // Played in this step.
	int planLength = 0; // Seconds that the player added to it.
	int planTries = 0;
	int planGoals = 0;
	std::string planSummary; // Of the last finished plan.
	std::shared_ptr<const Trainer::Result> result; // The details of it.
	SettingsMenuImported importedTraining;
	int missed = 0; // Shots a finisher would play now.
	bool canUndoReset = false;
	std::vector<Trainer::Day> days; // The last ones, oldest first.
	SettingsMenuSession session; // Since the game was opened.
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
	virtual void menuRenamePreset(const std::string& preset, const std::string& name) = 0;
	virtual void menuClonePreset(const std::string& preset) = 0;
	virtual void menuDeletePreset(const std::string& filename) = 0;
	virtual void menuPickPreset(const std::string& preset) = 0;
	virtual void menuGoToShot(const ShotSelection& selection) = 0;
	virtual void menuDeleteShots(const ShotSelection& selection) = 0;
	virtual void menuUndoDeleteShots() = 0;
	virtual void menuMoveShots(const ShotSelection& selection, bool up) = 0;
	virtual void menuDropShots(const ShotSelection& selection, size_t before) = 0; // Before the shot at that place now.
	virtual void menuLockShots(const ShotSelection& selection, bool locked) = 0;
	virtual void menuSetShotBoost(const ShotSelection& selection, int percent) = 0;
	virtual void menuEditShots(const ShotSelection& selection, const ShotEdit& edit) = 0;
	virtual void menuSetShotFlip(const ShotSelection& selection, bool flip) = 0;
	virtual void menuSendShots(const ShotSelection& selection, const std::string& preset, bool keep) = 0;
	virtual void menuImportPath(const std::string& path) = 0;
	virtual void menuListFolder(const std::string& place) = 0;
	virtual void menuExport(bool all) = 0;
	virtual void menuExportPreset(const std::string& preset) = 0;
	virtual void menuExportBlock(const std::string& block) = 0;
	virtual void menuSetBlock(const std::string& preset, const std::string& block) = 0;
	virtual void menuRenameBlock(const std::string& from, const std::string& to) = 0;
	virtual void menuPlacePresets(const std::vector<std::string>& presets, const std::string& block, const std::string& before) = 0; // Before "" is the end.
	virtual void menuAddBlock(const std::string& block) = 0; // An empty one.
	virtual void menuDuplicatePresets(const std::vector<std::string>& presets) = 0;
	virtual void menuDeletePresets(const std::vector<std::string>& presets) = 0;
	virtual void menuExportPresets(const std::vector<std::string>& presets) = 0; // In one file.
	virtual void menuCombinePresets(const std::vector<std::string>& presets, const std::string& name) = 0; // Into a new one.
	virtual void menuPasteShot() = 0;
	virtual void menuPlaceTag(const std::string& tag, const std::string& before) = 0; // Adds it, or moves it. "" is the end.
	virtual void menuDeleteTag(const std::string& tag, bool sure) = 0; // Asks first with state.tagInUse if shots have it.
	virtual void menuUndoTag() = 0;
	virtual void menuBasicTags() = 0; // Brings back the ones that are gone.
	virtual void menuListPackShots(const std::string& preset) = 0;
	virtual void menuTakeShots(const std::string& preset, const std::vector<size_t>& shots, size_t count) = 0; // Copies them from another shot pack, which has "count".
	virtual void menuMoveBlock(const std::string& block, const std::string& before) = 0;
	virtual void menuListBackups() = 0;
	virtual void menuRestoreBackup(const std::string& file) = 0;
	virtual void menuResetShots(const ShotSelection& selection) = 0;
	virtual void menuResetPresets(const std::vector<std::string>& presets, bool history) = 0;
	virtual void menuUndoReset() = 0;
	virtual void menuSetShotDetails(const ShotSelection& selection, const std::string& name, const std::string& note, const std::string& tags) = 0;
	virtual void menuTagShots(const ShotSelection& selection, const std::vector<std::string>& before, const std::vector<std::string>& after) = 0;
	virtual void menuSetShotType(const ShotSelection& selection, bool save) = 0;
	virtual void menuSkipShots(const ShotSelection& selection, bool skip, bool others) = 0;
	virtual void menuSetPlans(const std::vector<Trainer::Plan>& plans, size_t current) = 0;
	virtual void menuSkipStep() = 0;
	virtual void menuSharePlans(const std::vector<size_t>& plans, const std::string& program, bool text) = 0;
	virtual void menuStartPlan(bool start) = 0;
	virtual void menuStartQuick(const Trainer::Quick& quick, const Trainer::Plan& plan) = 0; // Doesn't save the plan.
	virtual void menuCopyText() = 0;
	virtual void menuPasteText() = 0;
	virtual void menuOpenCoaching() = 0;
	virtual void menuListPacks(bool online) = 0; // Without online: only the ones in the plugin.
	virtual void menuAddPack(const std::string& file) = 0;
	virtual void menuOpenVideo(const std::string& link) = 0;
	virtual void menuAddReadyPack(size_t index) = 0;
	virtual void menuResumePlan() = 0;
	virtual void menuListTraining() = 0;
	virtual void menuListShots() = 0;
	virtual void menuImportTraining(const std::string& code, const std::string& file) = 0;

	virtual void menuUseRecommendedControls(bool keyboard) = 0;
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
	void tour(SettingsMenuHost& host);
	void shotsTab(SettingsMenuHost& host);
	void controlsTab(SettingsMenuHost& host);
	void trainingTab(SettingsMenuHost& host);
	void planSection(SettingsMenuHost& host);
	void planRunning(SettingsMenuHost& host);
	void refreshShots(SettingsMenuHost& host);
	void quickSection(SettingsMenuHost& host);
	bool shotPicker(SettingsMenuHost& host, std::vector<std::string>& packs, std::vector<std::string>& tags, float height, bool* all = nullptr, int* cap = nullptr);
	void capPicker(int& cap, float width);
	bool tagChips(std::vector<std::string>& picked, float right, const std::vector<std::string>* within = nullptr);
	void setDraft(const Trainer::Plan& plan, const std::string& name);
	void sendPlans(SettingsMenuHost& host, const std::vector<Trainer::Plan>& plans, size_t current);
	void planPicker(SettingsMenuHost& host);
	void planColumns(SettingsMenuHost& host);
	bool stepList(SettingsMenuHost& host, std::vector<Trainer::Step>& steps);
	bool stepShots(SettingsMenuHost& host, Trainer::Step& step);
	bool stepHow(SettingsMenuHost& host, std::vector<Trainer::Step>& steps);
	bool planOverview(SettingsMenuHost& host, Trainer::Plan& plan, bool unsaved);
	void resultPopup(SettingsMenuHost& host);
	void selectStep(size_t step, size_t count);
	void clickStep(size_t step);
	bool applyMinutes(std::vector<Trainer::Step>& steps);
	std::string firstPack();
	bool hasPack(const std::string& preset);
	bool packGone(const Trainer::Step& step);
	void moreTimeButton(SettingsMenuHost& host);
	void startButton(const char* label, bool ready, const std::function<void()>& start, float width = 0);
	bool pickTraining(const char* popup, const char* text, bool import, SettingsMenuTraining& picked);
	void resetButton(SettingsMenuHost& host);
	void resetPopup(SettingsMenuHost& host);
	void importPopup(SettingsMenuHost& host);
	void importButton(SettingsMenuHost& host, const char* label);
	void sharePlansPopup(SettingsMenuHost& host);
	static std::string plansKey(std::vector<Trainer::Plan> plans);
	void rememberPlans();
	void undoPlans(SettingsMenuHost& host);
	void undoButton(SettingsMenuHost& host);
	void finishConvert(SettingsMenuHost& host);
	void progressSection(SettingsMenuHost& host);
	void packsPopup(SettingsMenuHost& host);
	void addToPlanButton(SettingsMenuHost& host);
	std::vector<size_t> visibleShots();
	int practiceMode(SettingsMenuHost& host);
	void settingsTab(SettingsMenuHost& host);

	void presetPicker(SettingsMenuHost& host);
	bool presetList(SettingsMenuHost& host);
	void presetRows(SettingsMenuHost& host, bool opened, const std::string& without, bool organize, const std::function<void(size_t, bool)>& show);
	void sendPopup(SettingsMenuHost& host, const ShotSelection& selection, bool keep);
	std::string blockOf(const std::string& preset);
	std::vector<std::string> blockNames();
	std::vector<std::string> packsSelected();
	void packButtons(SettingsMenuHost& host);
	void addShotButton(SettingsMenuHost& host);
	void takeShotsPopup(SettingsMenuHost& host);
	void packMenu(SettingsMenuHost& host, const std::string& preset);
	bool dropLine(const char* kind, bool& after, int side = 0, float top = 0, float bottom = 0);
	void scrollWhileDragging();
	void tourShots(SettingsMenuHost& host);
	void tourTop(const char* title);
	void tourTask(const std::string& text, bool done);
	void dropBlock(SettingsMenuHost& host, const std::string& name);
	void presetBar(SettingsMenuHost& host);
	void backupsPopup(SettingsMenuHost& host);
	void variationSection(SettingsMenuHost& host);
	int combo(const char* label, const std::vector<const char*>& options, int current, const char* help);
	void updateSelection();
	std::string press(const char* command);
	std::string hold(const char* command);
	void setupControlsButton(SettingsMenuHost& host);
	void bindingRow(SettingsMenuHost& host, const char* command, const char* label, const char* help);
	void updateCapture(SettingsMenuHost& host);

	void checkbox(SettingsMenuHost& host, const char* label, const char* cvar, const char* help);
	void slider(SettingsMenuHost& host, const char* label, const char* cvar, int min, int max, const char* format, const char* help, bool offWhenZero = false);
	void halfSlider(SettingsMenuHost& host, const char* label, const char* cvar, int max, const char* help);
	void rangeSlider(SettingsMenuHost& host, const char* label, const char* cvar, float max, const char* help);

	SettingsMenuState state;
	int tourStep = -1; // Of the quick tour, -1 while it is closed.
	bool goToShots = false; // Switch to the Shots tab.
	bool goToStart = false;
	SettingsMenuSeen tourFrom; // What was done before the tour started.
	bool tourPack = false, tourShot = false; // Dragged one during the tour.
	ShotSelection draggedShots;
	std::vector<bool> draggedSteps;
	size_t draggedPlan = 0;
	std::string capturing; // Command waiting for a new key, "" for none.
	double captureStarted = 0;
	std::string activeSlider; // Slider being dragged; applied on release.
	float sliderValue[2] = {0, 0};
	std::string packTarget; // The shot pack that the open window is about.
	const char* packWindow = nullptr; // To open once the list has closed.
	std::string dragged; // The block that is being dragged.
	std::vector<std::string> draggedPacks;
	std::set<std::string> packsOn; // Selected in the list of shot packs.
	std::string lastPack; // For selecting a range with Shift.
	std::vector<std::string> packRows, nextPackRows; // The ones on screen, in order.
	std::vector<std::string> combinePacks, deletePacks; // In the open window.
	std::string showBlock; // Opens as soon as it is there.
	std::string takeFrom; // The shot pack to copy shots from,
	std::vector<bool> takeOn; // and which ones.
	size_t lastTaken = 0;
	std::string onlyOpen, nextOnly; // The block that was just opened: the others close.
	bool wasSearching = false;
	std::string confirmTarget; // Preset named in the open confirmation.
	std::vector<bool> selected; // In the list of shots.
	int selectedRevision = -1;
	size_t lastClicked = 0; // For selecting a range with Shift.
	std::vector<bool> expectedSelection; // After our own change to the list.
	int expectedRevision = -1;
	int boostRow = -1; // Shot whose boost slider is being used.
	int boostValue = 0;
	bool boostSent = false;
	double changeSent = -10.0; // When we asked for a change that isn't visible yet.
	char newName[128] = "";
	char renameName[128] = "";
	char blockName[41] = "";
	std::string blockBefore; // The block being renamed.
	char importPath[8192] = "";
	char presetSearch[64] = "";
	char trainingSearch[64] = "";
	size_t stepAt = 0; // The step that is being edited: the last one that was clicked.
	std::vector<bool> stepsOn; // All that are selected.
	std::vector<size_t> minutesFor; // Steps that get the minutes below.
	int stepsOf = -2; // Its plan, -1 for the new one.
	int pickedPlan = -1; // In the list of plans.
	int loadedStep = -1, loadedPlan = -2; // What the shots below were read from.
	std::string loadedSource;
	bool stepAll = false; // They need all of the tags.
	Trainer::Data sentPlans; // Our own last change, until the game has it.
	double sentAt = -1.0;
	const void* learnedList = nullptr; // For the learned shots of each shot pack, counted again when this changes:
	int learnedGoals = -1;
	std::map<std::string, std::pair<int, int>> learnedOf;
	int minutesRow = -1; // Step whose minutes are being changed; applied when done.
	int minutesValue = 0;
	int customTab = -1; // On the Training tab: 0 = quick training, 1 = custom training.
	size_t knownPlans = 0;
	Trainer::Quick quick; // The choices on the quick tab. The type is -1 until one is clicked.
	std::vector<std::string> quickTags;
	bool quickReady = false;
	QuickTraining::Counts quickCounts; // For these choices, counted again when they change:
	const void* countedList = nullptr;
	std::vector<std::string> countedPacks, countedTags;
	int countedCap = 2;
	std::set<std::string> openBlocks; // In the list of shot packs to train.
	int listFrame = -10; // When the Training tab was last on screen.
	std::vector<std::string> listPresets;
	bool listUndo = false;
	bool quickList = false; // Choosing shot packs, although all of them are selected.
	bool quickNone = false; // Everything was unselected.
	struct PlanUndo {
		std::vector<Trainer::Plan> plans;
		size_t plan;
		Trainer::Plan draft;
		bool drafting, onDraft;
		size_t step;
	};
	std::vector<PlanUndo> planUndo; // From before each change on My plans.
	std::string planKey; // The plans as this menu left them.
	std::string convertCode; // The training pack that is being copied for a step, "" if none.
	std::string convertPlan;
	size_t convertStep = 0;
	bool convertDraft = false;
	int convertAfter = 0;
	Trainer::Plan draft; // A new plan, until it's saved.
	bool drafting = false;
	bool onDraft = false; // Whether it's the one on screen.
	std::vector<std::string> stepPacks, stepTags; // Picked for the step that is being edited.
	bool goToTraining = false; // Switch to the Training tab.
	char planName[41] = "";
	char planAbout[201] = "";
	int planTimes = 0;
	char programName[41] = "";
	std::vector<bool> sharePlans; // In the share window.
	std::vector<std::string> resetPresets; // In the reset window.
	bool resetHistory = false;
	ShotEdit shotEdit; // In the edit window.
	int editBoost = 100;
	char shotName[61] = "";
	char shotNote[121] = "";
	char shotTags[121] = "";
	std::string tagsBefore;
	void tagButtons(SettingsMenuHost& host, const std::function<int(const std::string&)>& has, const std::function<void(const std::string&, bool)>& set, float left);
	void tagPopup(SettingsMenuHost& host);
	std::vector<std::string> packsWithShots() const;
	std::vector<std::string> commonTags(const std::vector<size_t>& shots) const;
	ShotSelection tagTargets; // The shots that were right-clicked.
	std::string tagUndoSeen;
	std::string draggedTag, askedTag; // askedTag: its x was clicked.
	bool addingTag = false, focusTag = false, deletedTagOn = false;
	char newTag[ShotTags::MaxTag + 1] = "";
	std::string tagFilter; // Only show shots with this tag, "" for all.
	int sortShots = 0; // 0 = the order in the preset.
	bool customVariation = false; // Picked "Custom" in the menu.
};
