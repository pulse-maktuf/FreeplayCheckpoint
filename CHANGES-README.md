# Freeplay Checkpoint Trainer: every bug fix and new feature

Everything that changed since the last version made by someone else.

- **Compared with:** the last change by Ari Frid (SimpleTheory) on 18 December 2026: [`SimpleTheory/FreeplayCheckpoint`](https://github.com/SimpleTheory/FreeplayCheckpoint), branch `feature/proper_dodge_state`, commit `85007f0`.
- **This version:** by Maktuf (`pulse-maktuf`), 30 December 2026, branch [`checkpoint-trainer`](https://github.com/pulse-maktuf/FreeplayCheckpoint/tree/checkpoint-trainer).

It is built directly on top of that code and contains all of it. Rewinding, checkpoints, freezing the ball, variance, presets, active-dodge restore, boost pad respawn and Custom Training support come from the original and are still the core of the plugin, so they are not listed as new. Credit for those goes to NitrOP7674, SimpleTheory and everyone who worked on it with them.

**A note on words:** the menu now says "shot pack" instead of "preset". Files, folders and commands still use "preset".

## Latest update

Added after the first upload of this branch. Everything here is also in the full lists below.

**Training**

- Quick trainings were rebuilt: **Warm-up**, **Full session**, **New shots**, **Mix** and **Inconsistent shots**. They start with easy shots and get harder step by step
- Aerials and finishes are always trained on both sides
- All shot packs are used, so there is nothing to select. **Only some...** picks certain ones
- A training waits while the plugin menu (F2) is open

**Shots and shot packs**

- **Your own list of tags:** 35 basic ones to start with. Add, delete and drag them, and right-click shots to tag them
- **Shots that are in a shot pack twice** are shown, also when one is mirrored
- **Edit this shot** can turn the ball, the car or both
- Make shot packs and blocks inside the list, also empty blocks. Select several shot packs to combine, duplicate, share, delete or drag them
- Add a shot by pasting it, or from another shot pack

**Controls**

- **Use keyboard and mouse:** one click for keys that Rocket League doesn't need in Freeplay
- Arrow keys, and the middle and side buttons of the mouse, can be picked for any control

**Defaults for new players**

- Paths while frozen are on
- The next try loads by itself 0.5 seconds after a goal
- A shot is learned with 7 goals or saves in the last 10 tries

**Removed**

- The "New best" message and the fastest goal times. How fast you score doesn't say how good the shot was

---

## Contents

1. [Bug fixes](#bug-fixes)
2. [Performance](#performance)
3. [New features](#new-features)
   - [1. Quick menu (new)](#1-quick-menu-new)
   - [2. Shot editor (new)](#2-shot-editor-new)
   - [3. Quick training and practice plans (new)](#3-quick-training-and-practice-plans-new)
   - [4. Coaching and sharing plans (new)](#4-coaching-and-sharing-plans-new)
   - [5. Practicing without a plan](#5-practicing-without-a-plan)
   - [6. Scores and progress (new)](#6-scores-and-progress-new)
   - [7. Managing single shots (new)](#7-managing-single-shots-new)
   - [8. Shot packs (presets)](#8-shot-packs-presets)
   - [9. Sharing and importing shots](#9-sharing-and-importing-shots)
   - [10. Backups, undo and safety (new)](#10-backups-undo-and-safety-new)
   - [11. Custom Training](#11-custom-training)
   - [12. While frozen](#12-while-frozen)
   - [13. Controls and first start](#13-controls-and-first-start)
   - [14. Settings menu (new)](#14-settings-menu-new)
   - [15. Installer and new name (new)](#15-installer-and-new-name-new)
   - [16. For developers](#16-for-developers)
4. [Changed defaults](#changed-defaults)
5. [New settings](#new-settings)
6. [What stays compatible](#what-stays-compatible)

---

## Bug fixes

### Bugs that were in the version before

**While frozen**

- **Shaking car and ball.** A frozen shot was put back every frame at full speed, so the game moved it before drawing it. The faster the shot, the more it shook. It is now held almost without speed, and gets its exact speed and spin back the moment you drive. Shots without flip information now start from the exact saved spot instead of up to one frame later.
- **The shot jumped away after deleting it.** Deleting a checkpoint suddenly showed the recorded history instead. The deleted shot now stays on screen until you move on.
- **Previous and next skipped a shot** right after deleting one.
- **Possible crash after deleting everything.** Deleting all checkpoints while frozen on one, and then pressing the checkpoint button, tried to delete from an empty list.
- **Switching preset kept the old shot frozen.** It looked like an unsaved moment, so saving added it to the new preset by accident. Now you see the first shot of the new one.

**Mirroring**

- **Mirroring turned steep cars by a few degrees.** It is now exact, so mirroring twice gives the same shot back.
- **Mirroring a saved shot made it a loose copy.** It lost its place in the preset. It now stays the same shot.
- **Mirroring dropped the flip** that the car was in. The flip is now mirrored too.

**Flips**

- **Copied shots lost their flip.** It now goes along when you copy and paste.
- **The flip was only saved with a setting on**, which was off at first. It is now always saved, and the setting only decides whether it is used.
- **A flip you had just used still counted as available** while rewinding.

**Goals and tries**

- **The checkpoint button did not work well during a goal explosion.** It now resets the round, like the reset button of the game, and goes back to the shot.
- **Endless reloading when the ball starts on the ground.** With "reset when the ball lands" on, a shot or moment with the ball on the ground ended at once, again and again. The same happened with a ball that starts in the goal.

**Custom Training**

- **The frozen shot stayed on screen** when the training pack went on to another shot.
- **One button did two things:** it moved through your own shots and changed the shot of the pack at the same time.

**Files and Windows**

- **A failed save could damage your shots.** The old file was emptied before the new one was written. A new file is now written first.
- **Pasting without text locked the clipboard** for every other program.
- **Menu actions ran at a moment when the game could be using the same data.** They now wait for the game's own turn.
- **Importing needed a separate file window**, which did not always open. You now pick files inside the menu.

### Bugs in the new features, fixed along the way

These never were in the original. They came up while making and testing the new features.

- The ball could only be moved one way when a shot starts next to the car or a wall
- A plan and the time of a goal kept counting while the game was paused or the quick menu was open
- Left and right sometimes went to a random shot instead of the one next to it
- Previous and next also went through shots you had chosen to skip
- A plan had no panel, messages or quick menu in training packs when the plugin was turned off there
- Blocks and shot counts were not always up to date after two quick changes
- A shot that comes only once shifted which shots of a pack got variation
- Shots saved after a flip could not vary anymore
- Learned counts also counted varied copies
- A shot pack that was added again did not bring back missing flips
- Lists did not scroll from the very top while dragging
- The paths shook, ignored their opacity, and were drawn on top of the car and the ball

---

## Performance

Made for slower computers too.

- Shot packs of a training are prepared in memory before it starts, so changing shot pack while playing no longer reads or writes files
- The flip information for overlays is only written when the flip changes, instead of on every physics step
- The paths are worked out once per shot, not every frame, and cost nothing while they are off
- The lists of the quick menu are read once when it opens
- The quick tour and the menu only do something while they are open
- Online shot packs are only looked up when you open that window, never while you play
- No slow motion anywhere

---

## New features

### 1. Quick menu (new)

An on-screen menu for the controller. Press the freeze button again while frozen. Up/down picks a line, left/right changes it, driving closes it. Nothing is saved or deleted by accident while it is open.

- Switch shot pack, and block of shot packs
- Choose which shot comes next
- Turn random mirroring on or off
- Set the training variance: off, small, medium or large
- Choose whether a goal, a save or a landing ball loads the next try
- Set the tries per shot
- Skip a shot
- Start a quick training or one of your plans, each with its own choices. Continue it or stop it
- Skip a step of your training
- Go back to Freeplay from a training pack
- Open the shot editor
- The arrows show which way a list goes on. Shot packs keep the order of their block and stop at the first and last one. To go around instead, turn it off on the Settings tab
- Your own frozen moment is kept while you look through shot packs, and one line takes you back to it

### 2. Shot editor (new)

Change a frozen shot with the controller, from the quick menu.

- **Move the ball, the car, or both.** With Both they stay attached. Left/right, back/forward and down/up, as seen from the player's view
- **Turn the ball, the car, or both** to the left or right, in steps of 10 degrees. The way they move turns along. Both together turn around the middle between them, so the shot itself stays the same
- Change the ball speed, shown in km/h
- Change the starting boost
- Give the car a flip, or take it away
- Mirror the shot
- Set the difficulty: easy, medium or hard
- Drive to try the change before saving it
- **Save changes** to the shot, or **Save as new shot** to make an easier or harder version and keep the original
- **Undo changes**

### 3. Quick training and practice plans (new)

A personal trainer: a list of steps, each with its own shots and number of minutes. The plan picks the shots, keeps the time and moves on by itself.

**Quick training**

Four numbered columns on one screen, and nothing gets saved as a plan:

- **What:** click one, or several to play them one after another in that order:
  - *Warm-up:* a few easy shots, then easy and medium ones mixed, then the training pack *Maktuf's warmup* (`5C28-1573-38E6-C10C`). That pack is hard, so with "Easy only" or "Up to medium" it ends with your own shots instead
  - *Full session:* **1.** basics: a few easy shots, 2 tries each, never more than 5 minutes. **2.** easy and medium shots in random order. **3.** all shots, with new and missed ones more often. **4.** random shots with more variation and mirroring. Only the last part has variation
  - *New shots:* never trained, from easy to hard, 2 tries each, then all of them mixed
  - *Mix:* random shots from everything
  - *Inconsistent shots:* the ones you often miss, first 2 tries each, then mixed with a little variation
- **The basics start with aerials** if you have them, and with more time also resets to neutral or finishes, at least 2 minutes for each. If you don't have those, they are easy shots from whatever you selected. The skill comes from the tags of a shot, or else from the name of its shot pack or block
- **Aerials and finishes are always trained on both sides.** In the basics that is 2 tries on each side. Other shots stay on their own side until the last part. Turning **Mirroring** off keeps every shot on its own side
- **Which shots:** all your shot packs, so there is nothing to select. **Only some...** opens the list, with whole blocks, single shot packs or your favorites. Tags are optional, and leave only the shots that have them. Every training uses the same selection
- **Details:** 10, 15, 25 or 40 minutes, and how hard the shots may get: easy only, up to medium or up to hard
- **Small changes:** variation and mirroring on or off
- You see what you'll do before you start, your choices are remembered, and **Customize** turns it into your own plan
- Also in the quick menu, with the controller

**Building your own plan**

- Up to 20 plans, with up to 20 steps each
- Start from your quick training, from a copy of another plan, or from nothing. A plan is only saved when you press **Save**
- Four columns, like quick training: the steps, the shots of the step you select, how it is played, and the whole plan
- Add, remove and reorder steps
- **Undo** takes back your last changes, also a deleted plan
- Turn a training pack step into a shot pack, or a shot step into a training pack
- Select several steps with Shift or Ctrl, and change their minutes, shots order, variation or mirroring together
- Minutes for each step
- Which shots each step plays: all of them (in order, random, or missed ones more often), or only the easiest, new, inconsistent, known, or not played lately (2 weeks or more)
- The list of shot packs shows how many shots you have learned, like 5/12
- **Random mirroring for each step**, so some steps mirror and others don't
- **Training variance for each step**, from none to large
- How many goals it takes to learn a shot, for each step

**Kinds of steps**

- **Shot packs:** plays one or several shot packs, with every shot or only the easiest, new, inconsistent or known ones, up to the difficulty you choose
- **Tags:** plays every shot with the chosen tags, from all shot packs, for example "Air dribble" + "Hard"
- **Training pack:** opens one of the game's own training packs, from your favorites or by code, and continues with the plan afterwards
- **Finisher:** brings back the shots you missed since you opened the game, until you make each one twice in a row

**While a plan runs**

- Goes to Freeplay or the training pack by itself
- Only counts time spent practicing, and waits while the game is paused, or the quick menu or the plugin menu is open. Opening the plugin menu (F2) puts the shot back at its start, and that try doesn't count
- Lets you finish the last try instead of cutting it off
- **5 more minutes:** hold your camera button for a second on the last try of a step. You can pick another button or turn it off
- At the end you see your score and your best step, and holding the same button trains the shots you missed
- **Last training** shows the score of each step, what you missed most, and how the same plan went the time before
- Learned shots make way for the ones you haven't learned yet
- Pauses when you leave, and continues when you want
- The name of the shot pack that each shot is from, above the shot number. It can also show only during a training, or never
- Messages for learned shots and the result at the end
- **On-screen panel** with the step, what you are practicing, time left, goals and learned shots
- The panel can be full, one line or off, with its own size and place

### 4. Coaching and sharing plans (new)

- Share a plan as **one file**, or as text for a chat. All the shots it needs go along
- Your own scores are never included
- A message with the plan, for example what the student should focus on
- Set how many times a plan should be done
- **Programs:** several plans in order. The next one is picked when one has been done often enough
- Sending a newer version of a plan updates it for the student. No copies, and their progress stays

### 5. Practicing without a plan

The original could already load the next or a random checkpoint, and reset on a goal or when the ball lands. New:

- **Ones I miss more often:** brings back the shots you struggle with
- **Tries per shot:** 1 to 20 tries before the shot changes
- **Countdown** of up to 5 seconds before each try
- **Training variance** as one simple choice (small, medium, large). The separate sliders are still there
- **Saves:** a shot can be marked as a save. It counts when you touch the ball and keep it out for 2 seconds. A goal counts as a miss
- The next try loads by itself after a save
- **Wait after a goal:** 0 to 4 seconds, in steps of half a second, before the next try loads, so you can see the goal explosion
- Left and right always go one shot at a time, also during a training or with random shots
- Skip certain shots, or practice only the ones you selected. Previous and next then only go through those, and **Practice all shots** brings back the rest
- **Variation for chosen shots:** the car starts a bit differently on every try, turned and standing a little to the side and back, while the ball stays the same. Change the shots themselves, or add a second one after each that varies (1, 1V, 2, 2V). It is saved in the shot pack, and one switch plays only the exact shots

### 6. Scores and progress (new)

- Tries and goals (or saves) for every shot
- Your last 10 tries for every shot
- **Learned shots:** a shot is learned after a number of goals in the last 10 tries. The number can be changed
- Goals are also counted when goal scoring is turned off in BakkesMod
- Personal bests for every shot: hardest shot and longest streak
- Personal bests for the whole shot pack
- Chart of your last days: tries, goals and time
- Summary since you opened the game
- **Show my best try:** draws the path of your fastest goal on the field
- Reset progress for chosen shots, chosen shot packs, or the daily history, with undo

### 7. Managing single shots (new)

A list with every shot, in the settings menu.

- Name for every shot
- Note for every shot, shown on screen while the shot is frozen
- Tags: a list of basic ones, plus Easy, Medium and Hard, or your own
- Easy, medium or hard with one click in the list, also for several shots at once, or in **Edit this shot** with the controller
- Picture of the shot from above and from the side when you point at it
- Starting boost for every shot
- Flip or no flip for every shot, for example for flip resets
- Mirror a shot for good, and the flip you were in is mirrored with it
- Every new shot remembers its flip, also when you copy it or share the shot pack. Older shots keep working
- **Go to** a shot from the list
- Filter by tag
- Sort by name, by tag or most missed first
- Move shots up and down, or drag them
- **Add a shot** by pasting a copied one, or pick shots from another shot pack
- **See shots that are in a shot pack twice.** Mirrored shots count as the same. Boost, flip, tags and names don't matter. One click selects the extra ones, and a message warns you when you move, copy or paste a shot that is already there
- **Your own list of tags.** Starts with 35 basic ones. Right-click a shot, or several selected ones, to click tags on or off. Drag tags into your own order, add one with **+**, or delete one with its small **x**. If shots have it, you're asked first, and Undo brings it back
- Move or copy shots to another shot pack
- Lock and unlock from the list
- Delete only the shots you selected
- Change many shots at once: type, boost, flip, mirror and tags
- Select all, or hold Shift to select a range

### 8. Shot packs (presets)

Creating, cloning, renaming, deleting and importing presets was already there. New:

- Search
- Favorites that stay at the top
- **Blocks:** keep shot packs that belong together in one group, in your own order
- Make new shot packs and blocks right inside the list. A block can be empty, and deleting one keeps its shot packs
- **Select several shot packs** with Ctrl or Shift, to combine them into a new one, or to duplicate, share, delete or drag them together
- **Organize by dragging:** move shot packs, whole blocks, shots, the steps of a plan and your saved plans. Selected shots or steps move together. Right-click a shot pack or block for more
- **One block open at a time**, so the list stays short. You can turn it off
- **Arrows** to the previous and next shot pack
- Number of shots shown for each shot pack
- **Ready-made shot packs** inside the plugin, no internet needed: *Air dribbles* (19 shots) and *Resets* (48 shots)
- Support for publishing more shot packs online with a video link. The feature is built, but nothing has been published yet
- When you switch shot pack on a saved shot, the first shot of the new one appears

### 9. Sharing and importing shots

Copying one shot as text and importing one `.data` file was already there. New:

- Share a whole shot pack as **one file** (`.fpc`), with names, notes and tags
- Copy a whole shot pack as text
- Share a whole block of shot packs as one file
- Save all shot packs to one file, for example for a new PC
- Import several files or a whole folder at once
- Import by pasting a file location
- Import from copied text
- **Import a training pack of the game:** turns every shot of a pack into checkpoints, from your favorites, your own packs or any code

### 10. Backups, undo and safety (new)

- Automatic backup before a shot pack changes. The last 5 of each are kept
- Restore a backup as its own shot pack, so nothing is replaced
- **Hold to delete** a checkpoint, instead of pressing twice
- Undo for a deleted checkpoint: press the button again and it returns to its old place
- Undo for shots deleted from the list
- A question before anything big is deleted
- Shots are written to a new file first, so a failed save can't damage the old one

### 11. Custom Training

Saving and loading checkpoints in Custom Training was already there. New:

- The same buttons move through your own shots while frozen, and change the shot of the pack while driving
- When the training pack goes to another shot, the frozen shot is let go
- Training packs can be part of a practice plan
- Training packs can be imported as checkpoints

### 12. While frozen

- **Paths while frozen:** short lines for where the nose turns, and where the ball and the car go. Each has its own switch, and all are on at first. Choose a look (Glow, Light trail or Dots), thickness and opacity, also for the parts behind your car or the ball
- **Frozen shots hold still:** no more shaking, however fast the shot is (see [bug fixes](#bug-fixes))
- The name of the shot pack above the shot number: always, only during a training, or never
- **Flip status:** shows whether you have a flip from that moment, and how long it lasts
- Your score for the shot
- Your note for the shot
- Choose how much text is shown, its size and its place
- A mirrored shot keeps its number and scores, and stays mirrored for the next tries
- After a goal, the checkpoint button resets the round right away, even during the explosion

### 13. Controls and first start

- Buttons are set up by themselves on a new install, only where they are free
- One click for the recommended controls, or to turn on your own
- **Use keyboard and mouse:** one click replaces the controller buttons with keys that Rocket League doesn't need in Freeplay: **X** to freeze, **R** to save or retry a shot, the **arrow keys** for previous, next, mirror and the quick menu, **C** and **V** to copy and paste. **Use a controller** switches back
- Click **Change** and press a controller button, **a keyboard key, or the middle or a side button of the mouse**. Keyboard keys had to be set by hand before
- Remove the button of a single action
- `cpt_menu_down`: a new command that moves down in the quick menu, for the keyboard
- Buttons for copy and paste (C and V by default). They only existed as commands before
- Shows which controls aren't working yet, or share a button
- Instructions name the buttons the player really uses

### 14. Settings menu (new)

- A new menu with five tabs: **Start here**, **Shots**, **Training**, **Controls** and **Settings**
- "Start here" page that explains the basics to new players
- **Quick tour** in 5 short steps: get shot packs, put them in your order, play them, use the quick menu, and save and delete your own shots. What you try in the game gets a check mark by itself
- Explanations in plain words next to the settings
- Messages in the menu that say whether something worked
- Guide for saving shots from a replay
- Advanced settings are kept apart, so new players aren't overwhelmed

### 15. Installer and new name (new)

- New name: **Freeplay Checkpoint Trainer** (`CheckpointTrainer.dll`). The original plugin and its makers are credited in the menu and the README
- One installer for this plugin and the input overlay
- It turns the old version off by itself and keeps its file, so the two never run together. Saved shots, buttons and settings are shared
- An **open version** can be built without the online shot packs and coaching links. It never uses the internet

### 16. For developers

- `cpt_overlay_last_flip_stick`: gives overlays the stick position at the start of the last flip, live and while rewinding
- `tools/publish_pack.py`: puts a shot pack in the online list
- `tools/personal_version.py`: makes a copy of the plugin that brings its own shots and plan
- Define `FPC_OPEN` to build the open version
- 25 automated tests that run without the game, next to simulations of the quick menu, plans and files

---

## Changed defaults

For new installs. Players who already have the plugin keep their own settings.

| Setting | Before | Now |
| --- | --- | --- |
| Save, load or delete a shot | Back / Select | D-pad down |
| Mirror | D-pad down | D-pad up |
| Freeze ball | D-pad up | No button |
| Copy and paste | No button | C and V |
| Previous, next and freeze ball only work while frozen | Off | On |
| Show boost while rewinding | Off | On |
| Load the next try after a goal (`cpt_reset_on_goal`) | Off | On, after 0.5 seconds |
| Continue a flip when you resume (`cpt_restore_active_dodge`) | Off | On |

Freeze (right stick) and previous/next (D-pad left and right) are the same as before.

---

## New settings

| Setting | What it does | Default |
| --- | --- | --- |
| `cpt_practice_mode` | Next shot: 0 same, 1 in order, 2 random, 3 missed more often | 0 |
| `cpt_tries_per_shot` | Tries before the shot changes | 1 |
| `cpt_countdown` | Seconds to count down before a try | 0 |
| `cpt_goal_delay` | Seconds between a goal and the next try | 0.5 |
| `cpt_varied_shots` | Shots with a different start. Off plays only the exact ones | On |
| `cpt_track_goals` | Count tries and goals | On |
| `cpt_mastery` | Goals in the last 10 tries to learn a shot, 0 is off | 7 |
| `cpt_show_ghost` | Show the path of your fastest goal | Off |
| `cpt_hold_still` | Hold frozen shots still | On |
| `cpt_path_nose`, `cpt_path_ball`, `cpt_path_car` | Paths while frozen: nose, ball and car | On |
| `cpt_path_style` | Look of the paths: 0 glow, 1 light trail, 2 dots | 0 |
| `cpt_path_width` | Thickness of the paths, 2 to 12 | 5 |
| `cpt_path_opacity` | How visible the paths are, in percent | 100 |
| `cpt_path_hidden` | The same behind the car and the ball | 50 |
| `cpt_menu_ends` | Quick menu lists stop at their first and last choice | On |
| `cpt_one_block` | Opening a block closes the others | On |
| `cpt_corner` | Text while frozen: 0 everything, 1 only the number, 2 nothing | 0 |
| `cpt_corner_pack` | Name of the shot pack: 0 always, 1 during a training, 2 never | 0 |
| `cpt_corner_size`, `cpt_corner_x`, `cpt_corner_y` | Size and place of that text | 100, 80, 1 |
| `cpt_panel`, `cpt_panel_size`, `cpt_panel_place`, `cpt_panel_x`, `cpt_panel_y` | Training panel: how much, size and place | |
| `cpt_message_x`, `cpt_message_y` | Place of the messages | |
| `cpt_more_time_key` | Button to hold for 5 more minutes | Your camera button |
| `cpt_favorites` | Favorite shot packs | |
| `cpt_copy_key`, `cpt_paste_key` | Buttons for copy and paste | C and V |
| `cpt_overlay_last_flip_stick` | For overlays, set by the plugin | |

`cpt_other_commands` and `cpt_packs_added` are also new, but only for the plugin itself.

**Removed:** `cpt_load_after_reset`, which loaded the last checkpoint with the reset button of the game.

---

## What stays compatible

- Every `cpt_` command still exists with the same name
- `.data` files keep the same format, so old shots work here and new ones work in the original. Extra information is stored in small files next to them
- Shots copied as text can be exchanged with older versions
