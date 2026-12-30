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

**Use keyboard and mouse** (Start here or Controls tab) replaces these with: X `cpt_freeze`, R `cpt_do_checkpoint`,
left/right arrow `cpt_prev_checkpoint` / `cpt_next_checkpoint`, up arrow `cpt_mirror_state`, down arrow `cpt_menu_down`
(only goes down in the quick menu), C and V as above.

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

**Edit this shot** in the quick menu moves the ball, your car, or both together (left and right are as you see them), turns them to the left or right in steps of
10 degrees with **Turn left / right** (their speed turns along, and both together turn around the middle between them), and changes the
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
  - **Import**: click a file in the list (it opens in Downloads), paste where one or more `.data` or `.fpc` files or a folder are, or use copied text. It never overwrites a
    shot pack. **Ready-made shot packs** has air dribbles and resets, inside the plugin,
    and new shot packs that go with videos of Maktuf and other creators. It looks for those online when you open it, never while you play.
  - **Share**: this shot pack as a file or as text, its whole block as one file, or all shot packs in one file.
  - **Options**: rename, duplicate, reset or delete the shot pack, and **Backups**.
  - At the bottom of the shot pack list, **+ New shot pack** and **+ New block** make new ones. A block can be empty. Drag
    shot packs and whole blocks to put them in your order, and right-click them for more. Without blocks the list is a plain one.
    **Ctrl** or **Shift** + click selects several shot packs, to combine them into a new one, or to duplicate, share, delete or drag them together.
    Deleting a block keeps its shot packs. Shots, the steps of a plan and your saved plans can be dragged too, also several selected shots or steps together.
    The order of the blocks is in `blocks.txt` and the empty ones are in `emptyblocks.txt`. Opening a block closes the others (`cpt_one_block`, on the Settings tab).
  - A shot that is in the shot pack twice says **Same as** and the number of the other one. Mirrored shots count as the same. It compares where the
    ball and car are, how they move and where the car points, not the boost, flip, tags or name. **Select the extra ones** selects them, for example to delete them.
    When only a speed or direction is different, it says **Almost**. You also get a message when you move, copy or paste a shot that is already there.
  - **Tags**: right-click a shot, or one of several selected shots, and click tags on or off. Drag a tag to move it, and click **+** to make a new one.
    Point at a tag and click its small **x** (or press Delete) to delete it. If shots have it, you're asked first, and **Undo** brings it back.
    Your list and order are used everywhere, and are kept in `tags.txt`. Easy, Medium and Hard always stay.
  - **+ Add a shot**: paste a copied shot into this shot pack, or pick shots from another one.
    **Wait after a goal** (`cpt_goal_delay`, 0 to 4 seconds in steps of a half, 0.5 by default) leaves time to see the goal explosion. The game starts over
    by itself about 3 seconds after an explosion, so the next try loads then at the latest.
  - To vary only some shots, select them on the **Shots** tab and use **Edit... > Variation**. The car is then turned
    on every try, and stands a bit to the side and back. The ball stays the same. You can change the
    shots themselves, or keep them and add a second one after each that changes. This is saved in the shot pack and goes along when you share it.
  - **Training variance**: varies the ball and car a little on every shot.
- **Import a training pack**: on the Shots tab, **Import > From a training pack** makes a shot pack with every shot of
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

The ready-made shot packs are the `.fpc` files in `shotpacks` (right-click a block in the shot pack list and click **Share this block as
a file** to make one). Their names are listed in `BuiltInPacks.h` and `CheckpointPlugin.rc`.

New ones can also be published without a new version. **Look for more** reads the `packs` branch of this fork.

1. Put the shots in one shot pack and click **Share** > **Share as a file**.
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
