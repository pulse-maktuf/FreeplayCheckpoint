#pragma once
// The buttons and keys that come with the plugin. A player uses one set or the other.
//
// Keyboard: near WASD what you need while playing, and the arrows for looking through shots
// while frozen. Rocket League itself doesn't use X. R only uses items, which Freeplay doesn't
// have, and the arrows only do something in Custom Training, like the D-pad. Not 1 to 5, those
// move the ball in Freeplay, and not F, that is push to talk.
namespace DefaultKeys {
struct Row {
    const char* command;
    const char* pad;
    const char* keyboard;
};
constexpr Row ROWS[] = {
    {"cpt_freeze", "XboxTypeS_RightThumbStick", "X"},
    {"cpt_do_checkpoint", "XboxTypeS_DPad_Down", "R"},
    {"cpt_prev_checkpoint", "XboxTypeS_DPad_Left", "Left"},
    {"cpt_next_checkpoint", "XboxTypeS_DPad_Right", "Right"},
    {"cpt_mirror_state", "XboxTypeS_DPad_Up", "Up"},
    {"cpt_menu_down", "", "Down"}, // On a controller, cpt_do_checkpoint does this.
    {"cpt_copy", "C", "C"},
    {"cpt_paste", "V", "V"},
    {"cpt_freeze_ball", "", ""},
};
} // namespace DefaultKeys
