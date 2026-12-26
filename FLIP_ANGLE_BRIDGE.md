# Flip-angle bridge for controller overlays

This builds on **FreeplayCheckpoint_ActiveDodge_PersistentFork**. It does not modify
checkpoint/preset serialization, replay physics, the input sampler, the dodge
restoration path, or the optional controller overlay's existing input protocol.

## BakkesMod CVars

`cpt_overlay_last_flip_valid` — `1` once a flip angle is known for the
current gameplay/rewind position; `0` means no known flip. A legitimate 0-degree
flip is represented by `valid=1`, `angle=0`.

`cpt_overlay_last_flip_angle` — signed degrees in `[-180, 180]` computed as
`atan2(GetDodgeDirection().Y, GetDodgeDirection().X) * 180 / pi`. It represents
the **game's dodge-direction vector**, not the car's rendered rotation and not
necessarily the same angle convention used by a particular controller graphic.
The raw vector below lets the overlay choose its own convention.

`cpt_overlay_last_flip` — versioned, comma-separated wire format:

```
FA1,<valid>,<degrees>,<raw-X>,<raw-Y>,<active>
```

Example:

```
cpt_overlay_last_flip_valid       -> 1
cpt_overlay_last_flip_angle       -> 45.0
cpt_overlay_last_flip             -> FA1,1,45.0000,0.7071,0.7071,0
```

`cpt_overlay_last_flip_stick` — where the stick was when that flip started:
`FS1,<known>,<yaw>,<pitch>,<roll>`, each from -1 to 1. It is the recorded input of
the physics tick that started the dodge. `known=0` for a flip that was loaded with
a shot, since presets don't store the stick.

`active=0` here means the dodge is over but the most recent angle is retained.
A flip which hasn't yet been recorded produces `FA1,0,0.0000,0.0000,0.0000,0`.

## Behavior

- **Live gameplay:** latch the first valid direction when `DodgeComponent` becomes
  active; retain it after the flip ends until another flip begins.
- **Rewind:** each physics-synchronized history frame caches its own last-known
  flip. Scrubbing backward before a flip shows the preceding flip or invalid;
  moving forward shows the recorded flip again.
- **Resume:** the live last-flip cache adopts the selected historical frame's
  value, not a later (future) flip in the old buffer.
- **Load checkpoint:** if metadata describes an **active** saved dodge, expose
  its direction; if there is no active dodge or metadata is absent, expose
  `valid=0`. The preexisting `.data` and `.dodge` save formats are untouched.
- **Reset/new car:** invalidate the last flip so values don't leak across runs.
- **History input bridge:** `cpt_overlay_history_active` and
  `cpt_overlay_history_input` behave exactly as before. No other plugin is required.

## Consume in another BakkesMod plugin

```cpp
const auto valid = cvarManager->getCvar("cpt_overlay_last_flip_valid");
const auto angle = cvarManager->getCvar("cpt_overlay_last_flip_angle");
if (!valid.IsNull() && !angle.IsNull() && valid.getBoolValue()) {
    const float flipDegrees = angle.getFloatValue();
    // Draw flipDegrees in your controller overlay.
}
```

For raw direction and active status, use the versioned payload and
`FlipAngleBridge::Decode` from `FlipAngleBridge.h`; it has no BakkesMod dependency.
If you want the overlay's own convention (e.g., forward=0, right=90), test a
known forward and right flip and apply a sign/offset mapping accordingly.

## Test checklist

1. Start Freeplay; `cpt_overlay_last_flip_valid` should be 0.
2. Do a forward flip and hold still; valid should become 1, angle persists.
3. Perform left/right flips; raw X/Y and angle should change.
4. Rewind to before the first flip; angle should become invalid. Scrub forward
   past the flip; the original angle should reappear.
5. Resume from a frame before a newer flip: the published last flip should not
   retain that newer flip.
6. Load a legacy checkpoint without `.dodge`: validity should be 0. Load a
   saved active-dodge checkpoint: it should show a valid angle.

**Verification limits:** 10 SDK-independent C++ tests can be run via
`python verification/run_portable_tests.py clang++` or `g++`. No BakkesMod DLL
was compiled or tested inside Rocket League in this environment.
