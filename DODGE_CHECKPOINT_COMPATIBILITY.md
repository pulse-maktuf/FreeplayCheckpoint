# Persistent active-dodge checkpoints (experimental)

## Backwards compatibility

The canonical `*.data` file remains byte-for-byte in **SimpleTheory v1 format** (`SAVE_FILE_VERSION = 1`). The `GameState` read/write code and controller-overlay protocol have not changed. A copied shot (`cpv1`) can have its flip after the shot itself, as `-1` and hexadecimal text; older versions stop reading at the `-` and still get the shot. An older FreeplayCheckpoint plugin still loads `.data` normally and ignores a neighboring `.dodge` file.

When saving a checkpoint from synchronized live rewind, FreeplayCheckpoint chooses the nearest actual physics frame (not an interpolated preview). It records the exact frame's game state in the regular `.data` preset and, if that frame has dodge component data, records metadata in a separately versioned `.dodge` file:

```text
presets/
  flip_training.data    # always original v1 checkpoint data
  flip_training.dodge   # optional, new v1 dodge sidecar
```

The metadata includes: dodge active, activity timer, direction, torque, air-control dodge-disable timer, and flip-component active/timer, as available. Each entry includes a 64-bit hash of its corresponding checkpoint's *serialized v1 bytes*. It is **not** keyed only by slot number. This prevents stale metadata from being restored when the `.data` file is edited or rewritten by the original plugin. An invalid/truncated/unsupported sidecar is ignored; if the entry's fingerprint does not match, only that entry's dodge state is ignored.

## Precise behavior

- `cpt_restore_active_dodge 0`: original restore path. Dodge data is still saved with new checkpoints, copied and shared, but not used when resuming.
- `cpt_restore_active_dodge 1` (default): when a matching dodge sample is available from live history, a newly saved checkpoint, or the in-session quick checkpoint, the plugin restores the exact physics state and available dodge fields at resume.
- Old `.data` preset without `.dodge`: **full legacy fallback** (no extra GameState apply and no DodgeComponent setters at resume).
- New `.data` whose `.dodge` is missing/mismatched/corrupt: same legacy fallback.
- A new checkpoint may be saved from a valid enhanced quick checkpoint, preserving its dodge state. A copied shot carries it too. One copied by an older version has none, so it uses legacy behavior.
- Quick checkpoints are in-memory only, exactly as before; their dodge metadata survives a preset switch within the session but not a restart.
- Mirroring a checkpoint mirrors its dodge. Both vectors are relative to the car, so the direction swaps the sign of Y, and the torque of X and Z. Recorded flips confirm it: direction (0.71, 0.71) has torque (-184, 158), and (0.71, -0.71) has (184, 158).
- Preset clone/rename/import/delete and legacy preset migrations transfer the optional `.dodge` alongside `.data` when present.
- To share enhanced checkpoints, use **Share** in the plugin: that one file has everything. By hand, send **both** files. Sharing only `.data` still works in both new and old builds, without active-flip restoration.

## Test procedure (keep backup stable DLL)

1. Use a compatible Rocket League/BakkesMod build and load the experimental DLL.
2. In the F6 console:
   ```text
   cpt_snapshot_interval 0
   cpt_variance_tot 0
   cpt_restore_active_dodge 1
   cpt_dodge_restore_debug 1
   ```
3. Do a flip, freeze and rewind to mid-flip, save a **new** checkpoint with your normal checkpoint binding. Verify `flip_training.data` and `flip_training.dodge` appear together in the preset folder.
4. Resume that checkpoint and inspect `[DodgeResume]` in the console. Compare with the same action under `cpt_restore_active_dodge 0`.
5. Restart Rocket League, reopen the same preset, and test the saved checkpoint again (this confirms disk persistence rather than merely in-memory history).
6. Temporarily rename `flip_training.dodge` to `flip_training.dodge.bak` and reload the preset. It should still load and resume via the legacy code. Restore the `.dodge` name afterward.
7. Load an older `.data` file with no sidecar and a `cpv1` clipboard point; both must continue to load.
8. Clone/rename/import the enhanced preset and confirm the `.dodge` moves or copies with `.data`. Test deleting the preset to ensure both are removed.

## Limitations

This is experimental. BakkesMod's exposed dodge fields might not capture **all** engine-internal flip/dodge logic. The field-only restore avoids explicitly calling gameplay activation methods; it does **not** guarantee deterministic half-flip continuation or eliminate possible engine overwrites in the next simulation step. Full MSVC/SDK compilation and in-game behavior still require Windows testing. The zero-velocity/kinematic/collision-freeze experiments are **not** included.
