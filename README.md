# Freeplay Checkpoint Trainer
### Rewind, Save, and Restore Checkpoints in Freeplay, Replays, and Custom Training!
<p align="center"><img src="banner.png" width="350"></p>

Made by Maktuf, based on [Freeplay Checkpoint](https://github.com/NitrOP7674/FreeplayCheckpoint) by NitrOP7674, with later changes by [SimpleTheory](https://github.com/SimpleTheory/FreeplayCheckpoint).

The file is `CheckpointTrainer.dll`. It replaces `CheckpointPlugin.dll`: never run both at the same time. The installer takes care of that. Saved shots, buttons and settings are shared with the old one.

**Setup:**

1. Open bakkesmod window (F2 by default)
2. Click "Plugins"
3. Find "Freeplay Checkpoint Trainer" in the plugin list on the left.
4. On the "Start here" tab, click "Use recommended controls".
5. Optional: choose your own buttons on the "Controls" tab.

**Default Bindings:**

| Button | Command |
| --- | --- |
| Right thumb stick (press) | `cpt_freeze` |
| D-pad down | `cpt_do_checkpoint` |
| D-pad up | `cpt_mirror_state` |
| D-pad left | `cpt_prev_checkpoint` |
| D-pad right | `cpt_next_checkpoint` |
| C (keyboard) | `cpt_copy` |
| V (keyboard) | `cpt_paste` |

`cpt_freeze_ball` has no button by default.

Alternatively, assign the `cpt_` commands (listed in the Command
Reference section below) as desired in the "Bindings" tab.

It is recommended to disable goal scoring in bakkesmod while using this plugin.

**Basic Usage:**

Note: assumes default bindings from above.

1. Start freeplay mode.  Set up a shot.
2. Enter rewind mode by pressing the right thumb stick.
3. Steer left/right to rewind/advance time.
4. When you find a point in time to save, press down on the dpad.
5. Resume driving.
6. Press down on the dpad again to return to that checkpoint.
7. Hold down on the dpad for half a second on a currently frozen checkpoint to delete it.
   Press it again before moving on to undo.
8. Press left/right on the dpad to navigate between multiple saved checkpoints.

While frozen, a small mark in the corner shows whether you have a flip from that moment. A time next to
it means the flip runs out, and no time means nothing limits it, like after a flip reset.

**Quick menu:** press the freeze button again while frozen to change the shot pack, which shot comes
next, random mirroring, training variance, whether a goal, a save or a landing ball loads the next try, or to start a quick training or one of your plans (**Training**) without opening the plugin menu. Up/down picks a line, left/right changes it.
The arrows show which way a list goes on. Shot packs go from the first to the last one of their block (`cpt_menu_ends`, on the Settings tab, to go around instead).
While you go through your shot packs, you see the first shot of each one. Drive to play it. If you froze a moment of your own,
**Your frozen moment** takes you back to it, for example to save it in that shot pack.
Frozen shots are held still (`cpt_hold_still`, on the Settings tab), and get their exact speed back when you drive.
Drive to close the menu and play. Nothing is saved or deleted while it is open.

**Edit this shot** in the quick menu moves the ball, your car, or both together (left and right are as you see them), and changes the
speed of the ball, your boost and flip, or mirrors the shot. To switch between a shot and a save, use the **Shots** tab. You can drive to try it before saving. **Save changes** updates the shot,
and **Save as new shot** adds one new shot and leaves the original alone, for making easier or harder versions.

**Command Reference:**

- `cpt_freeze`: activates rewind mode in Freeplay or Custom Training. While frozen: opens or closes the quick menu
- `cpt_do_checkpoint`:
  - In rewind mode, not at a saved checkpoint: saves the current state as a checkpoint
  - In rewind mode, at a saved checkpoint: deletes the current checkpoint (hold for half a second).
    If the plugin can't tell which button is held, it asks for a second press instead.
  - In rewind mode, right after deleting a checkpoint: puts it back
  - While playing: loads the latest checkpoint
  - In a replay, saves the currently selected car & ball as a checkpoint
  - If **Only delete shots from this menu** is checked, this command never deletes checkpoints
  - After a goal, even during the explosion: resets the round like the reset button of the game, and puts you back on your shot
- `cpt_prev_checkpoint` / `cpt_next_checkpoint`: loads the shot before or after this one in the shot pack, one at a time.
  Also during a training and with **Next shot** on random: that only decides what you get after a try
- `cpt_rand_checkpoint`: loads a random saved checkpoint
- `cpt_lock_checkpoint`: locks/unlocks the current checkpoint to prevent/allow its deletion.
- `cpt_mirror_state`: when frozen, mirrors car and ball to the opposite side of the field. A saved shot stays the same
  shot, with its number and scores, and stays mirrored until you press it again, switch shot pack or close the game. The
  saved shot itself doesn't change. To change it for good, use **Edit** on the Shots tab.
- `cpt_freeze_ball`:
  - In rewind mode: unfreezes the player's car while keeping the ball frozen
  - While playing: freezes the ball without freezing the player's car
- `cpt_copy`\*:
  - In rewind mode: copy the current state to the clipboard
  - While playing: copy the last loaded checkpoint or quick checkpoint to the clipboard
  - In a replay: copy the currently selected car & ball to the clipboard
- `cpt_paste`\*: load a checkpoint from the clipboard as a quick checkpoint

\* - The `cpt_copy` and `cpt_paste` commands can also be entered in the F6 console of bakkesmod.

**Settings Reference:**

Point at the `(?)` next to a setting to see what it does.

- **Start here**: how it works, your controls and the shot pack to practice.
  - **Quick tour**: five short steps to get shot packs, drag them into your order, play them, use the quick menu, and
    save and delete your own shots. What you try in the game gets a check mark by itself.
  - **Use recommended controls**: sets and turns on the default bindings listed above.
- **Shots**: your shot packs and the shots in them.
  - Open the shot pack list to pick, search, or click a `*` to keep a shot pack at the top.
  - **Add shots**: click a file in the list (it opens in Downloads), paste where one or more `.data` or `.fpc` files or a folder are, or use copied text. It never overwrites a
    shot pack. **Ready-made shot packs** has air dribbles and resets, inside the plugin,
    and new shot packs that go with videos of Maktuf and other creators. It looks for those online when you open it, never while you play.
  - **Shot pack options**: rename, duplicate, copy, reset or delete the shot pack. With **Block** you can sort shot packs into
    blocks, change their order and share a whole block as one file. Without blocks the list is a plain one.
    In the list you can also drag shot packs and whole blocks, and right-click them for the same options. Shots, the
    steps of a plan and your saved plans can be dragged too, also several selected shots or steps together. The order of the
    blocks is in `blocks.txt`. Opening a block closes the others (`cpt_one_block`, on the Settings tab).
    - **Share as a file** saves it with its names, notes and tags as one `.fpc` file, without your scores.
      **Copy as text** does the same for pasting in a chat.
    - **Backups** are made before a shot pack changes for the first time in a session, and before deleting
      several shots or a shot pack. The last 5 of each shot pack are kept. Restoring adds a new shot pack.
    - **Save all shot packs to one file** keeps every shot pack with its scores, for moving to another PC.
  - Quick checkpoints (*freezes*) stay available when switching shot packs, so you can
    freeze a shot, switch to another shot pack and save it there. On a saved shot, switching
    takes you to the first shot of the new shot pack instead.
  - Select shots to edit, reorder, lock, copy, move or delete them together. Point at a shot's name to see
    where it starts. **Move to** takes them out of this shot pack, **Copy to** leaves them here too.
  - **Edit**: name, a note that shows on screen while the shot is frozen, type, boost and flip, or mirror left
    to right. Click tags to add them, or type your own. Easy, medium and hard also have their own
    buttons (E, M, H) in the list, and a line in **Edit this shot**. With several shots, only the tags you add or remove change.
  - **Practice**: play only the selected shots, or skip them. Previous and next then only go through the shots you
    practice, and **Practice all shots** brings back the others.
  - **Varied shots** shows up in shot packs that have shots with a different start. Turn it off to play only the exact
    ones, also from the quick menu. **Remove added shots** deletes just the varied copies.
    A copy has the number of its shot with a V: 1, 1V, 2, 2V.
  - **Type**: click it to switch between Shot and Save. A save counts when the ball stays out for 2 seconds
    after your first touch. A goal counts as a miss. Without a touch or a goal, the try doesn't count.
  - Locked shots are never deleted here. **Undo delete** works until the list changes again.
  - **Boost** sets how much boost you start the shot with. It only matters with limited boost.
  - **Flip** sets whether you start with a flip, like after a flip reset.
  - **Go to** loads a shot, so you can check which one it is.
- **Training**:
  - **Quick training**: four columns. Pick what to train (a full session, inconsistent shots, a mix or new shots; click several to play
    them in that order and share the minutes), whole
    blocks or single shot packs, the minutes and how hard the shots may get. Tags are optional and leave only shots with them. Nothing is saved as a plan. A shot is new until you try it, and
    inconsistent while you make less than 60% of its last 10 tries. **Full session** starts with the easiest shots without
    variation and ends with random shots, more variation and mirroring. **Customize** turns it into your own plan.
  - **My plans**: your own plans, also in four columns: the steps, the shots of the selected step, how it is played, and the
    whole plan. Select several steps with Shift or Ctrl to change how they are played, move or remove them together. Saved plans are in the list at the top. A plan plays shot packs one after another, each for the minutes you pick. Only time spent
    practicing counts, so the plan waits while the game is paused. Keep up to 20. New plans are
    only saved with **Save**.
  - A step can use several shot packs, up to a difficulty. It plays all of their shots (in order, random, or missed ones more), or
    only the easiest, new, inconsistent or known ones, or those not played in the last 2 weeks.
  - **Variation** and **Mirroring** can be different for every step. Until you choose, they follow **Training settings**.
  - The list of shot packs shows how many shots you have learned, like 5/12.
  - **5 more minutes**: on the last try of a step, hold your camera button for a second. Pick another button, or turn it off, on the
    Controls tab (`cpt_more_time_key`).
  - At the end you see how it went, and holding the same button trains the shots you missed. **Last training** on the Training
    tab shows the score of each step, what you missed most and how the same plan went the time before.
  - **Finisher**: a step that brings back the shots you missed since you opened the game, from every shot pack
    you played, until you make each one twice in a row.
  - **Training packs**: a step can also be a training pack of the game. Pick one of your favorites or paste a
    code. The plan opens it, lets you finish your shot when the time is up, and goes on with the next step.
    Goals there count for the plan, not for your saved shots. The quick menu skips the
    step, or takes you back to Freeplay. If you leave by yourself, the plan waits until you continue it.
  - On a training pack step, **Make it a shot pack** copies its shots, so they get scores and variation. **Use a training pack...** goes the
    other way. **Undo**, at the top right, takes back your last changes to the plans.
  - **Program**: several plans to do in order. When a plan was done as often as asked, the next one is picked.
  - **Name, message**: a name, a message for whoever does the plan, and how often to do it.
  - **Share** saves plans as one `.fpc` file (or as text) with every shot they need, without your scores.
    Others add it with **My plans** > **Import**. Sending it again updates it: no copies, and progress stays.
  - **Learn your shots** (`cpt_mastery`, 6 by default): a shot is learned after this many goals or saves in
    the last 10 tries. During a plan you then move on, and learned shots stop coming up until the rest are
    learned too. While this is on, scores show your last 10 tries. Messages about learned shots and new
    bests (your fastest goal, from the start of the shot) only appear during a plan.
    Each step can have its own number under **Learned at**: less for hard shots, more for easy ones.
  - **Panel** (`cpt_panel`): during a plan it shows the step, what you are practicing, the time left, your goals in
    this step and how many shots you learned. It is in the bottom left corner. The Settings tab
    can move it to the top right or anywhere else, change its size, or make it one line.
  - **Reset progress**: scores and personal bests of the shot packs you pick, and your daily history if you
    want. **Undo reset** works until you close the game. For single shots, use **More** on the Shots tab after selecting them.
  - Your progress per day, and your fastest goal, hardest shot and longest streak.
  - **Count my goals** (`cpt_track_goals`): tries and goals per shot, in Freeplay. A try that ends
    within a second doesn't count, and neither does one where you go back in time.
  - **Show my best try** (`cpt_show_ghost`): draws the path of your fastest goal on each shot.
  - **Training settings** has the options below, and how many goals it takes to learn a shot.
  - **Next shot** (`cpt_practice_mode`), without a plan: play the same shot, the next one, a random one, or
    the ones you miss more often. **Tries per shot** sets how often you play a shot before it changes.
  - **Paths while frozen on a shot** (`cpt_path_nose`, `cpt_path_ball`, `cpt_path_car`, all off by default) show where the nose
    turns to and where the ball and the car go when you resume, with gravity but without inputs or touches.
    Behind the car and the ball they are dashed and fainter (`cpt_path_hidden`, 0 to 100). `cpt_path_style` is their look (0 = glow, 1 = light trail, 2 = dots),
    `cpt_path_width` (2 to 12) their thickness and `cpt_path_opacity` (10 to 100) how visible they are.
  - **Every try**: load the next try after a goal or a save, or when the ball lands (both off by default), with an optional
    **countdown**. A save ends 2 seconds after your first touch, or right away if the ball goes in.
    **Wait after a goal** (`cpt_goal_delay`, 0 to 4 seconds in steps of a half, 0.5 by default) leaves time to see the goal explosion. The game starts over
    by itself about 3 seconds after an explosion, so the next try loads then at the latest.
  - To vary only some shots, select them on the **Shots** tab and use **Edit... > Variation**. The car is then turned
    on every try, and stands a bit to the side and back. The ball stays the same. You can change the
    shots themselves, or keep them and add a second one after each that changes. This is saved in the shot pack and goes along when you share it.
  - **Training variance**: varies the ball and car a little on every shot.
- **Import a training pack**: on the Shots tab, **Add shots > Make a shot pack from a training pack** makes a shot pack with every shot of
  a pack. Pick a favorite or one of your own, or paste any code. If the game has no copy of that pack yet, the plugin
  opens it for a few seconds and takes you back to Freeplay. Shots start with 100 boost, and time limits are left out.
- **Controls**:
  - In Freeplay, click "Change" and press the controller button or keyboard key to use.
  - Recommended: do *not* use the same button as "reset shot" to save or load shots.
  - **Previous, next and freeze ball only work while frozen** (default on): avoids
    interfering with bakkesmod default commands.
  - **Only delete shots from this menu**: `cpt_do_checkpoint` no longer deletes
    a frozen checkpoint when held.
  - **In Custom Training**: only freeze and rewind, also save and load your own shots, or nothing. With your own
    shots, the buttons only move through those while frozen; while driving, they change the shot of the pack as usual.
  - How to save shots from a replay.
- **Settings**:
  - **Show boost while rewinding** (default on): shows the boost flame if the player was
    boosting while recording. Does not affect checkpoints.
  - **Refill boost pads when loading a shot**: respawns field boost pads in Freeplay.
    The car's recorded boost amount is still restored (`cpt_respawn_boost_on_checkpoint`).
  - **Text on screen**: what the corner text, the messages and the plan panel show, their size and their place.
    The corner text also has the name of the shot pack that the shot is from: always, only during a training, or never (`cpt_corner_pack`).
  - **Messages on screen** (`cpt_message_x`, `cpt_message_y`): moves the messages, for example when a controller overlay is in the way.
  - Rewind length.
  - **Advanced**: recording detail, active-dodge restore and debugging tools.

**Other CVars**
- `cpt_car_frozen`/`cpt_ball_frozen`:
  - These are set by this plugin whenever the car or ball or both are frozen in freeplay.

**Publishing a shot pack:**

The ready-made shot packs are the `.fpc` files in `shotpacks` (**Shot pack options** > **Block** > **Share this block as
a file** makes one). Their names are listed in `BuiltInPacks.h` and `CheckpointPlugin.rc`.

New ones can also be published without a new version. **Look for more** reads the `packs` branch of this fork.

1. Put the shots in one shot pack and click **Shot pack options** > **Share as a file**.
2. Upload the `.fpc` file to the `packs` branch. Use only letters, numbers, `-` and `_` in its name.
3. Add a line to `index.txt` on that branch: `file.fpc|2026-12-31|Title|https://youtu.be/...`
   The video link is optional and must be a YouTube link.

**Open version:**

Define `FPC_OPEN` when building (for example `set CL=/DFPC_OPEN` before `msbuild`) for a version without the
online shot packs and the coaching links. It never uses the internet. Everything else is the same.

**Uninstalling:**

To conveniently remove bindings from buttons, click "Remove all buttons"
on the "Controls" tab.

**Contact:**

Feel free to submit feature requests or bugs on Github, or contact me on Discord at NitroP#7674.

**Please read this document fully before contacting me about bugs.  Thank you!**


## Experimental active-dodge checkpoint persistence

This fork supports optional active-dodge continuation from recorded history and **newly saved checkpoints** while `cpt_restore_active_dodge` is `1` (the default). It stores extra dodge data in a versioned `*.dodge` companion file next to the original, fully compatible `*.data` file. The data is always saved, mirrored with the shot, and goes along when you share a shot pack or copy a shot. Older files and copied shots load normally, without it. For setup, exact behavior, sharing both files, and validation, see [DODGE_CHECKPOINT_COMPATIBILITY.md](DODGE_CHECKPOINT_COMPATIBILITY.md).
