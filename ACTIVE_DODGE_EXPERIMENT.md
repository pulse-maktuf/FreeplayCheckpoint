# Experimental active-dodge restoration fork

**Base:** the stable physics-synchronized FreeplayCheckpoint version that the user tested at approximately 119.95 Hz with ~3,600 samples / 30 seconds. Original non-kinematic rewind and player input recording remain unchanged. This is a **separate local source fork**, not a remote GitHub fork or published release.

## Added functionality

- `cpt_restore_active_dodge 0`: **legacy** resume. No new GameState application or dodge-component writes at resume. History recording still captures lightweight runtime dodge metadata for later opt-in testing.
- `cpt_restore_active_dodge 1` (default): normal rewinding **still interpolates visually**, but resuming from a *history timestamp* selects the **nearest actual 120 Hz physics frame**, reapplies that entire `GameState` once, then sets the available dodge-component data on the local car. The exact frame contains matching position, rotation, velocities, boost and dodge metadata. **Saved checkpoints can also restore a dodge** when saved with this option enabled, using a separate matching `.dodge` sidecar next to the unchanged v1 `.data` file. Legacy checkpoints without verified matching metadata follow the exact legacy resume path. Quick checkpoints retain metadata within the session.
- `cpt_dodge_restore_debug 1`: log the selected frame, whether dodge restoration succeeded, the captured dodge activity time and the expected vs immediately observed angular velocity once per enhanced resume. Immediate reads may be delayed by the engine and do not alone establish exact physical results.
- `cpt_clean_history` still works: history truncation retains the exact resumed sample if the enhancement is active.
- Includes a standalone Windows CLion CMake project and the original Visual Studio solution. **No kinematic rewind, collision suppression, or SetFrozen() changes.** The original save format remains unchanged; the new sidecar is optional and versioned.

## Why this is experimental

The BakkesMod SDK exposes `DodgeComponentWrapper::GetbActive`, `GetActivityTime`, `GetDodgeDirection`, `GetDodgeTorque`, and corresponding setters, together with air-control dodge-disable time and FlipCarComponent activity. It **does not guarantee** that these reproduce all engine-internal active-dodge state. This fork uses `SetbActive`, *not* gameplay `SetActive` / `Activate2`, to avoid intentionally generating another activation impulse. Whether this successfully resumes a half-finished flip must be tested in the game.

Do **not** assume old saved checkpoints suddenly support mid-flip continuation: their original serialized format does not store the dodge data. Newly saved checkpoints from enhanced live history can carry that data in a separate `.dodge` file. See `DODGE_CHECKPOINT_COMPATIBILITY.md`.

## Build using CLion

Back up the stable `CheckpointPlugin.dll`. Open this source directory in CLion with the Visual Studio 2022 x64 MSVC toolchain.

```powershell
cmake -S . -B cmake-build-experimental -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build cmake-build-experimental --target CheckpointPlugin -j 6
```

If automatic SDK discovery fails, add `-DBAKKESMOD_SDK_PATH="C:/Users/<you>/AppData/Roaming/bakkesmod/bakkesmod/bakkesmodsdk"` when configuring. The generated DLL is in `cmake-build-experimental/plugins/CheckpointPlugin.dll`. Stop Rocket League and back up the previous DLL before copying the experimental one to `%APPDATA%\bakkesmod\bakkesmod\plugins\`. If you prefer Visual Studio, build `CheckpointPlugin.sln` using the existing project.

## In-game A/B testing

In Freeplay:

```text
cpt_snapshot_interval 0
cpt_history_length 30
cpt_variance_tot 0
cpt_restore_active_dodge 0
cpt_dodge_restore_debug 1
```

1. Test a **straight aerial** from an ordinary rewind cursor and verify that normal momentum resumes. Check the profiler if desired.
2. Test a mid-forward flip and a mid-diagonal flip with `cpt_restore_active_dodge 0`; note the original behavior.
3. Repeat after `cpt_restore_active_dodge 1`. **Pause the rewind cursor on a recorded flip**, not a saved `.data` checkpoint; resume using an input unlikely to trigger a new flip (e.g., brief throttle) and release jump first. Watch for a duplicate impulse, wrong torque, or failure to rotate. Inspect `[DodgeResume]` in F6.
4. Test a non-dodging state, a flip early in activation, and a flip near completion. Confirm the ball and car still have appropriate momentum.
5. Disable with `cpt_restore_active_dodge 0` to restore original behavior immediately (a new rewind/resume cycle is required). Keep the stable DLL available if the experiment misbehaves.
6. Save a new checkpoint from a mid-flip live frame, verify the matching `.dodge` file, restart Rocket League, and reload the checkpoint.
7. Load an original `.data` saved preset and a `cpv1` clipboard checkpoint; confirm both still load. Those legacy formats have no active dodge metadata, so new flip continuation should not be expected.

**Important timing nuance:** the nearest historical frame can be up to approximately 4.17 ms before/after the visual cursor in an uninterrupted 120 Hz recording. This is deliberate to avoid interpolated velocities and dodge timers becoming physically inconsistent.

## Validation and limits

- Nine portable C++ tests, including the controller overlay and regression test pass with GCC and Clang, including the exact capture/restore helper compiled against mocks, active-dodge activity, optional missing components, 120 Hz nearest-frame selection, history truncation, input matching, and previous randomized ring/timeline tests.
- The source project XML is valid; the history recorder, legacy GameState serializers, and `SAVE_FILE_VERSION == 1` are unchanged. No experimental physics-freeze/kinematic collision code remains.
- **Full Windows SDK compilation and in-game flip continuation have not been verified.** The SDK may maintain additional hidden mechanics; do not use this fork as a guaranteed accurate flip-resume trainer until experimentally validated.
