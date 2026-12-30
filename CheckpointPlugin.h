/*
 * Copyright (c) 2021
 * All rights reserved.
 *
 * This source code is licensed under the MIT-style license found in the
 * LICENSE file in the root directory of this source tree.
 */

#pragma once


#include "utils/parser.h"
#include "state.h"
#include "HistoryRing.h"
#include "ShotHistory.h"
#include "TrainingCheckpointStore.h"
#include "HistoryTimeline.h"
#include "ResumeFrameSelection.h"
#include "CheckpointCursor.h"
#include "DeleteConfirm.h"
#include "ShotCollection.h"
#include "ShotOrder.h"
#include "Practice.h"
#include "TagShots.h"
#include "QuickTraining.h"
#include "Variation.h"
#include "BallNudge.h"
#include "HoldStill.h"
#include "RoundTracker.h"
#include "HoldButton.h"
#include "PlanTrip.h"
#include "TrainingFiles.h"
#include "SharedKeys.h"
#include "ShotTags.h"
#include "PresetPack.h"
#include "DodgeHistory.h"
#include "DodgeCheckpointStore.h"
#include "OverlayInputProtocol.h"
#include "FlipAngleBridge.h"
#include "bakkesmod/wrappers/GameObject/CarWrapper.h"
#include <atomic>
#include <chrono>
#include <cstdint>
#include "PhysicsInputPairing.h"
#include <cstddef>
#include "IMGUI/imgui.h"
#include "PresetBlocks.h"
#include "SettingsMenu.h"
#include "bakkesmod/plugin/bakkesmodplugin.h"
#include "bakkesmod/plugin/pluginwindow.h"
#include "bakkesmod/plugin/PluginSettingsWindow.h"

#include "version.h"
#include "FuturePath.h"

#include <filesystem>
#include <functional>
#include <mutex>
#include <set>
#include <unordered_map>

constexpr auto plugin_version = stringify(VERSION_MAJOR) "." stringify(VERSION_MINOR) "." stringify(VERSION_PATCH) "." stringify(VERSION_BUILD);
inline constexpr uint32_t SAVE_FILE_VERSION = 1;
constexpr float MAX_DODGE_TIME = 1.2f;

template<typename T>
void writePOD(std::ostream& out, const T& t) {
	out.write(reinterpret_cast<const char*>(&t), sizeof(T));
}

template<typename T>
void readPOD(std::istream& in, T& t) {
	T temp;
	in.read(reinterpret_cast<char*>(&temp), sizeof(T));
	if (in.eof()) {
		return;
	}
	t = temp;
}

// Rotator uses ints instead of floats.  Floats are better.
struct Rot {
	float Pitch, Yaw, Roll;
};

// TODO: make this a full-on "RewindMode" class with functions for operations
struct RewindState {
	bool atCheckpoint = false;
	float virtualTimeOffset = 0; // Delta from end of buffer to "now"
	bool justDeletedCheckpoint = false;
	bool justLoadedQuickCheckpoint = false;
	float holdingFor = 0;
	DeleteConfirm deletion;
	int buttonsDown = 0x7f;

	// The frozen state came from a checkpoint instead of the recorded history.
	// This includes one that was just deleted: it stays on screen.
	bool showingCheckpoint() const {
		return atCheckpoint || justLoadedQuickCheckpoint || justDeletedCheckpoint;
	}
};

// Runtime rewind frames are deliberately separate from saved checkpoint files.
// Persisted GameState serialization (SAVE_FILE_VERSION) is unchanged.
struct HistoryFrame {
    GameState state;
    ControllerInput input{}; // Preserve all available SDK input fields.
    DodgeHistoryState dodge{}; // Runtime-only active dodge metadata, never serialized.
    FlipAngleBridge::Sample lastFlipAngle{}; // Last flip as of this physics frame.
    bool startsSegment = false; // Never interpolate across a shot reset.
    double timestamp = 0.0; // Monotonic recorded-play time (seconds).
    // The input was applied in physicsFrame - 1; this state was read in physicsFrame.
    std::int64_t physicsFrame = -1;
};

class CheckpointPlugin
	: public BakkesMod::Plugin::BakkesModPlugin,
      public BakkesMod::Plugin::PluginSettingsWindow,
      private SettingsMenuHost
{
	//Boilerplate
	virtual void onLoad();
	void copyShot(std::vector<std::string> command);
	void mirrorState(std::vector<std::string> command);
	void deleteAllCheckpoints(std::vector<std::string> command);
	void randCheckpoint(std::vector<std::string> command);
	void pasteShot(std::vector<std::string> command);
	void freezeBallUnfreezeCar(std::vector<std::string> command);
	virtual void onUnload();
	void doCheckpoint(std::vector<std::string> command);
	void lockCheckpoint(std::vector<std::string> command);
	void prevCheckpoint(std::vector<std::string> command);
	void nextCheckpoint(std::vector<std::string> command);

	void SetImGuiContext(uintptr_t ctx) override;

	void RenderSettings() override;
	std::string GetPluginName() override;

private:
	RewindState rewindState;
	HistoryRing<HistoryFrame> history;
	GameState latest;
	std::vector<GameState> checkpoints;
    std::vector<DodgeHistoryState> checkpointDodge; // Index-aligned with v1 checkpoints.
	std::vector<bool> locks;
	std::vector<ShotInfo> shotInfo; // Index-aligned with checkpoints.
	int shotsRevision = 0; // Changes whenever the list of saved checkpoints does.
	struct {
		ShotCollection before;
		std::string number; // Of the first deleted one.
		ShotOrder::Order order; // The shots that were kept.
		ShotOrder::Position position; // Before the delete.
		bool onScreen = false; // Whether one of the deleted shots was, as shown.
		bool mirrored = false; // It was on its other side.
		GameState shown;
		int revision = -1; // Undo is only safe while shotsRevision is still this.
	} deletedShots;
	size_t curCheckpoint = 0;
	size_t deletedGap = CheckpointCursor::NO_GAP; // Where the last deleted checkpoint was.
	bool ignoreUntilReleased = false; // The button that deleted a checkpoint is still down.
	std::string checkpointButton; // Last button seen running cpt_do_checkpoint.
	std::string notice; // Short message on screen until noticeUntil.
	double noticeUntil = 0;
	bool rewindMode = false;
	bool freezeBall = false;
	float dodgeExpiration = 0;
	bool hasQuickCheckpoint = false;
	GameState quickCheckpoint;
    DodgeHistoryState quickCheckpointDodge{}; // Session-only quick checkpoint.
    DodgeHistoryState selectedCheckpointDodge{}; // Metadata for currently loaded state.
	float lastRecordTime = 0;
	float lastRewindTime = 0;
	std::vector<GameState> gameHistory;
	int carNum = 0;
	bool playingFromCheckpoint = false;
	RoundTracker round; // Goals, resets and training shots.

	// Settings:
	bool deleteFutureHistory = false;
	bool ignorePNNotFrozen = false;
	bool ignorePrev = false;
	bool ignoreNext = false;
	bool ignoreFreezeBall = false;
	bool disableTraining = false;
    bool trainingCheckpoints = false;
	bool disableWorkshop = false;
	bool debug = false;
	bool resetOnGoal = false;
	bool resetOnBallGround = false;
	bool nextInsteadOfReset = false;
	bool mirrorLoads = false;
	bool randomizeLoads = false;
	bool showBoost = false;
	bool respawnBoostOnCheckpoint = false;
	bool disableDeleteOnDpadDown = false;
    bool restoreActiveDodge = true; // Experimental; 0 keeps the legacy path.
    bool debugDodgeResume = false;

	void addBind(std::string key, std::string cmd);
	void removeBind(std::string key, std::string cmd);
	void OnPreAsync(std::string funcName);
	void registerVarianceCVars();
	void registerBindingCVars();
	void captureBindKey(std::vector<std::string> params);
	void removeBindKeys(std::vector<std::string> params);
	void applyBindKeys(std::vector<std::string> params);
	void resetDefaultBindKeys(std::vector<std::string> params);
	void useDefaultKeys(bool keyboard);
	GameState applyVariance(GameState& s);
	bool rewind(ServerWrapper sw);
    DodgeHistoryState captureDodgeHistory(CarWrapper car);
    bool restoreDodgeHistory(CarWrapper car, const DodgeHistoryState& state);

	// Presets
	std::filesystem::path presetFolder;
	std::filesystem::path getPresetDirectory();
	std::filesystem::path getPresetPath(const std::string& filename);
	std::filesystem::path getCurrentPresetPath();

	std::vector<std::string> getPresetFiles(); // Sorted by block, then by name.
	std::map<std::string, std::pair<std::filesystem::file_time_type, PresetBlocks::Block>> presetBlocks; // By preset, as of getPresetFiles().
	std::string presetBlock(const std::string& preset);
	std::vector<PresetBlocks::Entry> blockEntries();
	PresetBlocks::Names blockOrder; // The player's own, from blocks.txt.
	ShotTags::List knownTags; // To choose from, in the player's order, from tags.txt.
	bool tagsRead = false;
	struct TaggedShot { size_t index; std::uint64_t key; };
	struct {
		std::string tag;
		std::string before; // The next one in the list.
		bool known = false;
		std::map<std::string, std::vector<TaggedShot>> shots; // By shot pack.
	} deletedTag;
	void readTags();
	void saveTags();
	bool changeTags(const std::string& preset, const std::function<bool(const std::vector<GameState>&, std::vector<ShotInfo>&)>& change);
	PresetBlocks::Names keptBlocks; // Stay when they are empty, from emptyblocks.txt.
	bool blockOrderRead = false;
	void readBlockOrder();
	void keepEmptyBlocks(const PresetBlocks::Names& before);
	bool appendShots(const ShotCollection& more);
	bool oneBlockOpen = true; // Only for the menu.
	bool holdStill = true; // Frozen shots are held without their speed, so they don't shake.
	bool heldStill = false; // The game has the shot without its speed right now.
	bool menuEnds = true; // Lists in the quick menu stop at their ends.
	std::filesystem::path blockOrderPath();
	bool canChangeOther(const std::string& preset);
	bool renamePresetFile(const std::filesystem::path& oldPath, const std::string& newFilename);
	void duplicatePreset(const std::filesystem::path& sourcePath, bool select);
	void deleteOtherPreset(const std::string& filename);
	void exportPresets(const std::vector<std::string>& presets, const std::string& name, bool scores);
	bool createEmptyPresetFile(const std::filesystem::path& path);
	std::string sanitizePresetName(const std::string& rawName);

	void createPreset(std::vector<std::string> command);
	void clonePreset(std::vector<std::string> command);
	void renamePreset(std::vector<std::string> command);
	void deletePreset(std::vector<std::string> command);
	void importPreset(std::vector<std::string> command);
	bool importPresetFile(const std::filesystem::path& source);
	std::filesystem::path loadedPreset; // Where the shots in memory came from.

	// Backups and sharing
	std::set<std::string> backedUp; // Presets that already have a backup from this session.
	std::filesystem::path getDataDirectory(const char* name);
	void backupPreset(const std::filesystem::path& preset, bool force);
	int importPack(const std::filesystem::path& source, bool update = false);
	std::vector<std::string> importedPresets; // By the last importPack().
	int importFile(const std::filesystem::path& source);
	void renameFavorite(const std::string& from, const std::string& to);

	// Practice
	struct Ghost {
		double seconds;
		std::vector<Vector> path;
	};
	int practiceMode = 0;
	int triesPerShot = 1;
	bool variedShots = true; // Off: varied shots start exactly as saved, and their copies are left out.
	int countdownSeconds = 0;
	bool trackGoals = false;
	bool showGhost = false;
	Practice::Attempt attempt;
	Practice::SaveTimer saveTimer; // Started by the first touch when playing a save.
	int triesAtShot = 0; // Since the current shot was picked.
	float countdownEnd = 0; // Game time, 0 while not counting down.
	float countdownLeft = 0;
	bool shotLoaded = false; // Whether a saved checkpoint is on screen or being played.
	bool shotMirrored = false; // On its other side.
	std::vector<std::string> shotNumbers; // As shown, see shotNumber().
	size_t shotTotal = 0; // Without varied copies.
	int numbersShots = -1;
	int numbersInfo = -1;
	bool shotVaried = false; // Not exactly as it was saved. See ShotInfo::vary.
	std::set<std::uint64_t> mirroredShots; // Which ones the player mirrored, by id. Until the preset or the game is closed.
	// Where things go from the frozen shot, if nobody touches anything.
	bool showNosePath = false;
	bool showBallPath = false;
	bool showCarPath = false;
	struct {
		bool ready = false;
		ActorState car, ball; // What the paths were worked out for.
		FuturePath::Path nosePath, ballPath, carPath;
		FuturePath::Solid solid;
	} future;
	void renderFuture(CanvasWrapper canvas);
	struct FutureLook {
		FuturePath::Point shift; // From the shot to where the game shows it now.
		unsigned char r, g, b;
	};
	enum PathStyle { Glow, Trail, Dots };
	int pathStyle = Glow;
	int pathWidth = 5;
	int pathOpacity = 100;
	int pathHidden = 50;
	void drawFuture(CanvasWrapper& canvas, const FuturePath::Path& path, float inside, const FuturePath::Solid& solid, const FutureLook& look);
	std::uint64_t ghostKey = 0; // Content of the loaded checkpoint.
	std::unordered_map<std::uint64_t, Ghost> ghosts; // Until the game closes.
	std::vector<Vector> ghostPath;
	int ghostTick = 0;
	int infoRevision = 0;
	bool infoChanged = false; // Names or scores that aren't on disk yet.
	void registerPracticeCVars();
	Practice::Mode currentPracticeMode() const;
	void loadForPlay();
	void loadNextTry();
	void resetRound();
	void roundEnded(bool loadNext);
	void letGo();
	bool countsGoals() const;
	void startAttempt();
	void touchBall(float now);
	int planMastery() const;
	int learnGoals() const;
	void finishAttempt();
	void trackAttempt(ServerWrapper sw, const GameState& state);
	void flushShotInfo();
	void renderGhost(CanvasWrapper canvas);
	void renderFlipStatus(CanvasWrapper canvas, Vector2 at, float scale);
	void renderCorner(CanvasWrapper canvas);
	int cornerShow = 0;
	int cornerPack = 0; // Name of the shot pack: 0 = always, 1 = during a training, 2 = never.
	int cornerSize = 100;
	int cornerX = 80;
	int cornerY = 1;

	// Personal trainer
	int masteryGoals = 0; // Of the last 10 tries, 0 for off.
	int goalSpeed = 0; // Speed of the ball in the goal, for the current try.
	double attemptStarted = 0;
	bool learnedShot = false; // The try that just ended was enough to learn the shot.
	std::string shotMessage; // Shown when the next shot loads.
	Trainer::Data trainer;
	Trainer::Run planRun;
	std::vector<Trainer::Missed> missed; // Since the game was opened.
	TagShots::List tagShots; // For a step with tags. Gathered once, when the step starts.
	Trainer::Plan quickPlan; // Being played without being saved, instead of one of the plans.
	bool playQuick = false;
	const Trainer::Plan* playedPlan() const;
	Trainer::Step* playedStep();
	int stepVary() const;
	bool playsVaried() const;
	// Shot packs of the training that is on, so changing between them never waits for the disk.
	struct ReadyShots {
		ShotCollection shots;
		std::filesystem::file_time_type changed;
		bool unsaved = false; // Has scores that aren't in the file yet.
	};
	std::map<std::string, ReadyShots> readyShots; // By file name.
	bool preparing = false;
	ReadyShots* readyPreset(const std::string& preset);
	bool hasShots(const std::string& preset);
	void prepareShots();
	void readyStepShots();
	void keepShotsReady();
	void saveReadyShots();
	void dropReadyShots();
	std::vector<TagShots::List> stepShots; // For each step, gathered before the training starts.
	struct ListedShots {
		std::filesystem::file_time_type changed, scored;
		std::vector<SettingsMenuListed> shots;
	};
	std::map<std::string, ListedShots> listedShots; // For the menu, by file name.
	bool startQuick(const Trainer::Quick& quick, const Trainer::Plan& plan);
	QuickTraining::Counts countQuick(const Trainer::Quick& quick);
	bool playingList() const;
	TagShots::List findShots(const Trainer::Step& step);
	bool goToTagShot();
	bool pickTagShot();
	void followStep();
	bool besideList = false; // The player went to a shot that this step isn't about.
	int planTries = 0;
	int planGoals = 0;
	int stepTries = 0; // In the current step.
	int stepGoals = 0;
	std::string planSummary; // Of the last finished plan.
	Trainer::Result result; // Of the training that is on.
	std::shared_ptr<const Trainer::Result> lastResult; // Of the last one that was finished.
	std::string resultSummary() const;
	void finishTraining();
	// One button to say yes while driving: 5 more minutes on the last try, or to train the missed shots afterwards.
	static constexpr int MORE_MINUTES = 5;
	std::string moreKeySetting = "camera";
	std::vector<int> moreKeys; // What the game calls them.
	std::string morePad, morePc; // For the player to read.
	HoldButton moreHold;
	std::string moreOffer; // The message that asks to train the missed shots.
	bool moreAsking = false;
	void findMoreKeys();
	std::string moreButton() const;
	void updateMore(CanvasWrapper& canvas, double now, bool& drawn);
	void startMissed();
	std::vector<ShotInfoStore::ScoreBackup> resetUndo;
	std::vector<Trainer::Day> resetDays;
	const std::vector<Trainer::Step>& planSteps() const;
	bool playingFinisher() const;
	bool playingPack() const;
	bool mirrorsLoads() const;
	bool needsBothSides() const;
	int triesEachSide() const;
	bool otherSide() const;
	std::string stepMessage() const;
	std::string planTimeLeft() const;
	void afterStep();
	bool pickMissedShot();
	void nextStep();
	void addSharedPlans(const std::string& text, const std::map<std::string, std::string>& presets);
	bool updateSharedPreset(const std::filesystem::path& source, std::string& preset);
	bool copyPack(const std::vector<PresetPack::File>& files);
	std::string planAdded; // Message about the plan in the last import, "" for none.
	void skipStep();
	void forgetScores(const ShotInfoStore::ScoreBackup& reset);
	Trainer::Day unsavedDay; // Tries since the history was last saved.
	SettingsMenuSession session;
	void scoreAttempt(const ActorState& ball);
	std::filesystem::path getTrainerFile();
	void loadTrainer();
	void saveTrainer();
	void flushHistory();
	bool beginStep(size_t from);
	void updatePlan();
	bool startPlan();
	void renamePlanPreset(const std::string& from, const std::string& to);

	// Training packs in a plan. See plantrip.cpp.
	PlanTrip planTrip;
	std::string freeplayMap; // To come back to, "" for the default.
	std::string planNotice; // Also shown while not frozen.
	double planNoticeUntil = 0;
	bool planHint = false; // Paused, but not said yet.
	int planPacks = 0; // Pack steps that were finished.
	bool packTried = false; // This round was counted.
	bool packSaves = false; // A pack for goalies.
	double packRoundAt = 0;
	void showPlanNotice(const std::string& text, double seconds = 6.0);
	void showMessage(CanvasWrapper& canvas, const std::string& text, float progress = -1.0f);
	int messageX = 50, messageY = 16; // In percent.
	bool trainingOff() const;
	bool canStartPlan();
	void openFreeplay();
	void travelTo(const Trainer::Step& step);
	void playStep();
	void updateTrip();
	void pausePlan(const std::string& why);
	void planLeft();
	void followPause();
	void holdForMenu();
	bool gamePaused = false;
	bool planClockStopped = false; // Also while the quick menu is open.
	NextTryTimer nextTry;
	BallWatch ballWatch;
	float goalWait = 0.5f; // Seconds.
	double pausedSince = 0;
	bool resumePlan();
	void packRound();
	void packTry(bool goal);
	void rememberFreeplayMap();
	std::string openTrainingCode();

	// Training packs as presets. See trainingimport.cpp.
	PlanTrip importTrip; // Only for packs that have to be opened first.
	std::string importCode;
	std::string importMessage; // How it went.
	SettingsMenuImported importedTraining;
	double importUntil = 0; // Gives up then.
	double importNext = 0;
	bool importTraining(const TrainingFiles::Pack& pack);
	void goImport(const std::string& command);
	void updateImport();

	// Panel during a plan. See panel.cpp.
	int panelShow = 0; // 0 = full, 1 = one line, 2 = off
	int panelSize = 100;
	int panelPlace = 0; // 0 = bottom left, 1 = top right, 2 = panelX and panelY
	int panelX = 98;
	int panelY = 40;
	struct PanelText {
		int x;
		int y;
		std::string text;
		float scale;
		bool bright;
	};
	struct {
		double next = 0; // When to work it out again.
		size_t step = 0;
		std::vector<PanelText> texts;
		float scale = 1;
		float done = 0; // Of the time.
		int x = 0, y = 0, width = 0, height = 0;
		int pad = 0, line = 0, dot = 0, dotsY = 0, bar = 0, barY = 0;
		int info = -1, shots = -1, goals = -1, learned = 0, total = 0; // Counted for this state of the preset.
	} panel;
	void registerPanelCVars();
	void refreshPanel(CanvasWrapper& canvas, double now);
	void renderPanel(CanvasWrapper& canvas);
	bool panelCovers(int x, int y, int width, int height) const;

	// New players
	bool newInstall = false;
	void setUpFirstButtons();

	// Quick menu
	bool quickMenuEnabled();
	bool packMenuUsed = false; // In this training pack.
	enum class QuickMenuItem { Block, Preset, Moment, NextShot, Varied, Tries, Skip, Move, SkipStep, Mirror, Variation, BallLands, Plan,
		Training, TrainKind, TrainWhat, TrainShots, TrainLevel, TrainMinutes, TrainStart,
		AfterGoal, ToFreeplay,
		Edit, Difficulty, MoveRight, MoveAway, MoveUp, Turn, BallSpeed, Boost, Flip, SwapSides, SaveEdit, SaveNew, UndoEdit, Back };
	struct QuickMenuRow {
		QuickMenuItem item;
		std::string label;
		std::string value;
		bool less = true, more = true; // Whether left and right do something: a list stops at its ends.
	};
	struct {
		bool open = false;
		bool editing = false; // The page for changing the shot.
		bool training = false; // The page for starting a training.
		int move = BallNudge::Ball; // What the page for changing the shot moves.
		int what = 0; // QuickTraining::Type, and after those the plans. -1 for several types together.
		int from = 0; // Where a quick training gets its shots. See quickTraining().
		int minutes = 15;
		QuickTraining::Counts counts; // Of those shots.
		int cap = 2; // The hardest ones to play.
		bool sure = false; // Pressed once on the practice plan.
		int row = 0;
		bool browse = false; // Whether a saved shot was on screen.
		bool away = false; // Looking at shot packs, while the player's own frozen moment waits here:
		GameState moment;
		DodgeHistoryState momentDodge;
		std::vector<std::string> presets;
		std::vector<std::string> inBlock; // Those in the block of "inBlockOf", in their own order.
		std::string inBlockOf;
		std::vector<std::string> blocks; // In order, "" for presets without one. Empty if none are used.
		std::vector<std::string> hints; // Which buttons to use.
		::Variation::Amount variation = ::Variation::Off;
		::Variation::Settings custom; // Your own amounts, to come back to. Empty if there are none.
	} quickMenu;
	void openQuickMenu();
	void keepMoment();
	void backToMoment();
	SettingsMenuSeen seen; // For the quick tour.
	std::vector<std::string> quickMenuHints();
	size_t placeInBlock();
	std::vector<int> trainingKinds();
	int nextSource(int by);
	int nextMinutes(int by);
	void quickMenuEdit(QuickMenuItem item, int by);
	void openTrainingPage();
	void quickMenuTrain(QuickMenuItem item, int by);
	std::vector<std::string> favoritePresets();
	Trainer::Quick quickTraining();

	// Changing the frozen shot
	struct {
		bool active = false;
		std::uint64_t id = 0; // The saved shot, 0 if it wasn't one.
		bool mirroredLoad = false; // It was on screen mirrored.
		bool mirrored = false;
		bool save = false; // A shot to stop.
		GameState original;
		DodgeHistoryState originalDodge;
		std::uint64_t shown = 0;
		float forwardX = 0, forwardY = 1;
		Vector direction{ 0, 1, 0 };
		BallNudge::Moves moved; // From where they were:
		Vector ballBase, carBase;
		BallNudge::Turns turned{};
		Vector startDirection{ 0, 1, 0 }; // Of the ball, before turning.
		bool speedChanged = false;
		bool carTurned = false; // The camera may look another way now.
		struct {
			bool on = false; // Turning both, several times after each other.
			int steps = 0;
			Vector ball, car, middle, forward;
		} around;
	} shotChange;
	bool editingShot();
	size_t editedShot();
	size_t ratedShot();
	void rateShot(int by);
	void beginShotEdit();
	void showShotEdit();
	void moveShot(int right, int away, int up);
	void turnShot(int by);
	void changeBallSpeed(int by);
	void changeShotCar(int boost, bool flip);
	void mirrorShotEdit();
	void finishShotEdit(size_t index, const DodgeHistoryState& dodge, bool mirroredLoad);
	void saveShotEdit();
	void saveShotEditAsNew();
	void undoShotEdit();
	GameState stateToSave(DodgeHistoryState& dodge);
	::Variation::Settings variationSettings();
	std::vector<QuickMenuRow> quickMenuRows();
	void quickMenuMove(int by);
	void quickMenuChange(int by);
	void renderQuickMenu(CanvasWrapper canvas);

	// Shot packs
	std::shared_ptr<bool> pluginAlive = std::make_shared<bool>(true); // Lets late downloads see that we are gone.
	bool packPreset(const std::filesystem::path& path, std::vector<PresetPack::File>& files, bool scores);
	int installPack(const std::string& bytes, bool update = false);
	void setPacks(std::shared_ptr<const std::vector<SettingsMenuPack>> packs, const std::string& status);
	ShotPacks::Added packAdded(const ShotPacks::Pack& pack);
	void listReadyPacks();
	void addPersonalPack();

	void migrateLegacyPresets();
	void ensureDefaultPreset();

	// Checkpoint persistence
	void loadCheckpointFile();
	bool saveCheckpointFile();

	void Render(CanvasWrapper canvas);
    // POST SetVehicleInput observes the current pre-simulation state and supplies
    // the current tick's vehicle input. At the next tick it can finalize the prior pair.
    void breakRecordingSegment(float gameTime);
    void OnVehicleInput(CarWrapper car, void* params);
    void record(ServerWrapper sw, const ControllerInput& appliedInput, std::int64_t resultPhysicsFrame);
    std::size_t historyCursorIndex() const;
    void selectHistoryFrame();
    void clearOverlayInput();
    void publishFlipAngle(const FlipAngleBridge::Sample& sample);
    void resetFlipAngle();
    FlipAngleBridge::Tracker flipAngleTracker;
    FlipAngleBridge::Sample publishedFlip;
    bool flipPublished = false;
    PhysicsInputPairing::Pairer<ControllerInput> physicsInputPairer;
    std::uintptr_t trackedCarAddress = 0;
    std::uintptr_t trackedServerAddress = 0;
    bool trackedCustomTraining = false;
    bool historyBoundaryPending = true;
    float lastInputGameTime = -1.0f;
    std::uint64_t skippedPhysicsFrames = 0;
    bool profileHistory = false;
    double captureMicroseconds = 0.0;
    double captureMaxMicroseconds = 0.0;
    unsigned int captureSamples = 0;
    std::chrono::steady_clock::time_point profileWindowStart{};
    float profileFirstGameTime = 0.0f;
    std::int64_t profileFirstPhysicsFrame = 0;
    std::size_t publishedIndex = static_cast<std::size_t>(-1);
	void loadLatestCheckpoint();
	void loadCurCheckpoint();
	void loadShot(bool mirrored);
	void detachFromCheckpoint();
	void switchPreset();
	void releaseShot();
	void giveSpeedBack();
	void deleteCurCheckpoint();
	bool deleteShots(const std::vector<bool>& removed);
	bool showingDeletedShot();
	bool undoDelete();
	void updateDelete();
	bool checkpointButtonHeld();
	std::string checkpointButtonName();
	std::string boundKey(const std::string& command);

	// Buttons that also do something else in Custom Training
	SharedKeys::Others otherCommands;
	bool keysShared = false;
	std::filesystem::path getSharedKeysFile();
	void saveSharedKeys();
	void shareKeys();
	void unshareKeys(bool loading = false);
	void showNotice(const std::string& text);
	void loadRandomCheckpoint();
	void loadCheckpointState(const GameState&, const DodgeHistoryState* dodge = nullptr);
	void loadGameState(const GameState&, const DodgeHistoryState* dodge = nullptr);
	void log(std::string s);
	void boolvar(std::string name, std::string desc, bool* var, bool defaultValue = false);
	std::unique_ptr<GameState> getReplayGameState();
	void setFrozen(bool car, bool ball);

	// Settings menu
	void removeLegacySettingsFile();
	void runMenuAction(std::function<void()> action);
	void refreshMenuState();
	bool isBound(const std::string& key, const std::string& command);
	void report(std::string message);
	std::string pressedControllerButton();
	bool selectShots(const ShotSelection& selection, std::vector<bool>& selected);
	void forgetDeletedShot();
	void editShots(const ShotSelection& selection, const std::function<void(CarState&)>& change);
	size_t copyOf(size_t shot) const;
	std::string shotNumber(size_t shot);
	void stepShot(bool next);
	size_t firstShot() const;
	bool passesOver(size_t shot) const;
	bool leftOut(size_t shot) const;
	void variedShotsChanged();
	size_t addVariedShots(const std::vector<bool>& selected, int amount);
	bool applyShotOrder(const ShotOrder::Order& order);

	SettingsMenuState menuState() override;
	std::string menuGet(const std::string& cvar) override;
	void menuSet(const std::string& cvar, const std::string& value) override;
	void menuCreatePreset(const std::string& name) override;
	void menuRenamePreset(const std::string& preset, const std::string& name) override;
	void menuClonePreset(const std::string& preset) override;
	void menuDeletePreset(const std::string& filename) override;
	void menuPickPreset(const std::string& preset) override;
	void menuGoToShot(const ShotSelection& selection) override;
	void menuDeleteShots(const ShotSelection& selection) override;
	void menuUndoDeleteShots() override;
	void menuMoveShots(const ShotSelection& selection, bool up) override;
	void menuDropShots(const ShotSelection& selection, size_t before) override;
	void menuLockShots(const ShotSelection& selection, bool locked) override;
	void menuSetShotBoost(const ShotSelection& selection, int percent) override;
	void menuEditShots(const ShotSelection& selection, const ShotEdit& edit) override;
	void menuSetShotFlip(const ShotSelection& selection, bool flip) override;
	void menuSendShots(const ShotSelection& selection, const std::string& preset, bool keep) override;
	void menuImportPath(const std::string& path) override;
	void menuListFolder(const std::string& place) override;
	void menuExport(bool all) override;
	void menuExportPreset(const std::string& preset) override;
	void menuExportBlock(const std::string& block) override;
	void menuSetBlock(const std::string& preset, const std::string& block) override;
	void menuRenameBlock(const std::string& from, const std::string& to) override;
	void menuPlacePresets(const std::vector<std::string>& presets, const std::string& block, const std::string& before) override;
	void menuAddBlock(const std::string& block) override;
	void menuDuplicatePresets(const std::vector<std::string>& presets) override;
	void menuDeletePresets(const std::vector<std::string>& presets) override;
	void menuExportPresets(const std::vector<std::string>& presets) override;
	void menuCombinePresets(const std::vector<std::string>& presets, const std::string& name) override;
	void menuPasteShot() override;
	void menuListPackShots(const std::string& preset) override;
	void menuPlaceTag(const std::string& tag, const std::string& before) override;
	void menuDeleteTag(const std::string& tag, bool sure) override;
	void menuUndoTag() override;
	void menuBasicTags() override;
	void menuTakeShots(const std::string& preset, const std::vector<size_t>& shots, size_t count) override;
	void menuMoveBlock(const std::string& block, const std::string& before) override;
	void menuListBackups() override;
	void menuRestoreBackup(const std::string& file) override;
	void menuResetShots(const ShotSelection& selection) override;
	void menuResetPresets(const std::vector<std::string>& presets, bool history) override;
	void menuUndoReset() override;
	void menuSetShotDetails(const ShotSelection& selection, const std::string& name, const std::string& note, const std::string& tags) override;
	void menuTagShots(const ShotSelection& selection, const std::vector<std::string>& before, const std::vector<std::string>& after) override;
	void menuSetShotType(const ShotSelection& selection, bool save) override;
	void menuSkipShots(const ShotSelection& selection, bool skip, bool others) override;
	void menuSetPlans(const std::vector<Trainer::Plan>& plans, size_t current) override;
	void menuSkipStep() override;
	void menuSharePlans(const std::vector<size_t>& plans, const std::string& program, bool text) override;
	void menuStartPlan(bool start) override;
	void menuStartQuick(const Trainer::Quick& quick, const Trainer::Plan& plan) override;
	void menuCopyText() override;
	void menuPasteText() override;
	void menuOpenCoaching() override;
	void menuListPacks(bool online) override;
	void menuAddPack(const std::string& file) override;
	void menuOpenVideo(const std::string& link) override;
	void menuAddReadyPack(size_t index) override;
	void menuResumePlan() override;
	void menuListTraining() override;
	void menuListShots() override;
	void menuImportTraining(const std::string& code, const std::string& file) override;
	void menuUseRecommendedControls(bool keyboard) override;
	void menuApplyControls() override;
	void menuRemoveControls() override;
	void menuSetKey(const std::string& command, const std::string& key) override;
	void menuStartCapture() override;
	void menuPollCapture() override;

	SettingsMenu settingsMenu; // Render thread only.
	double lastMenuRefresh = -1.0;
	std::atomic<double> menuDrawnAt{ -1.0 }; // The settings are on screen as long as this keeps up.
	bool menuShown = false;
	std::mutex menuMutex; // Guards the two members below.
	SettingsMenuState sharedMenuState;
	int captureId = 0;
	int menuInfoRevision = -1; // Game thread only, like the next one.
	std::map<std::string, std::pair<std::filesystem::file_time_type, int>> presetCounts;

	bool enabled();
	bool enabledLoads();
};

inline constexpr std::int32_t MAX_IMPORTED_CHECKPOINTS = 50000;
std::vector<std::filesystem::path> presetSidecars(const std::filesystem::path& preset);
int shotsInBytes(const std::string& preset);
int countShotsInFile(const std::filesystem::path& preset);
double steadySeconds();
bool writeClipboard(const std::string& text);
bool readClipboard(std::string& text);
bool isValidPresetFile(const std::filesystem::path& path);
