#undef NDEBUG
#include "../SharedKeys.h"
#include <cassert>
#include <iostream>

int main() {
    using namespace SharedKeys;
    const std::string left = "XboxTypeS_DPad_Left";
    Others others;
    // Our command stays on the button, the rest waits behind ours.
    const std::string wrapped = Wrap(left, "default_left;cpt_prev_checkpoint", others);
    assert(wrapped == "cpt_other_commands XboxTypeS_DPad_Left;cpt_prev_checkpoint" && others[left] == "default_left");
    assert(Unwrap(left, wrapped, others[left]) == "default_left;cpt_prev_checkpoint");
    assert(Wrap(left, wrapped, others).empty() && others[left] == "default_left"); // Never twice.
    // Buttons that only do one thing are left alone.
    assert(Wrap("A", "cpt_freeze", others).empty() && Wrap("A", "default_up", others).empty() && Wrap("A", "", others).empty() &&
        Wrap("", "x;cpt_freeze", others).empty() && Wrap("A", "say \"a;b\";cpt_freeze", others).empty() && others.size() == 1);
    // Several commands, with spaces and values.
    Others more;
    const auto w = Wrap("V", " boost set 100 ; cpt_copy;toggle x 1 0;cpt_paste ;", more);
    assert(w == "cpt_other_commands V;cpt_copy;cpt_paste" && more["V"] == "boost set 100;toggle x 1 0");
    // The player changed the button in the meantime: their choice stays.
    assert(Unwrap(left, "cpt_freeze", "default_left").empty() && Unwrap(left, "", "default_left").empty());
    assert(Unwrap(left, "cpt_other_commands XboxTypeS_DPad_Left", "default_left") == "default_left");
    assert(Unwrap(left, wrapped + ";new", "default_left") == "default_left;cpt_prev_checkpoint;new");
    // Survives a crash.
    more[left] = "default_left";
    assert(Decode(Encode(more)) == more && Decode("").empty() && Decode("bad\n=x\ny=\r\nk=v\r\n") == (Others{ {"k", "v"} }));
    std::cout << "PASS: shared buttons in training packs\n";
}
