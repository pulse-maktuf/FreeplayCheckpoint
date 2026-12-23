#pragma once
#include <cstdio>
#include <string>

// What the corner of the screen says about the flip while time is frozen.
namespace FlipStatus {
// lastJumped is the time since the jump, or -1 if nothing limits the flip:
// on the ground, after driving off something, or after a flip reset.
inline std::string Label(bool hasFlip, float lastJumped, float limit) {
    if (!hasFlip) return "No flip";
    if (lastJumped < 0.0f) return "Flip";
    char text[24];
    std::snprintf(text, sizeof(text), "Flip %.1f s", lastJumped < limit ? limit - lastJumped : 0.0f);
    return text;
}
}
