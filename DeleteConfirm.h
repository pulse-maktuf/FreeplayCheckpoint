#pragma once
#include <algorithm>

// Decides when a checkpoint may be deleted: the button must be held for a
// moment. If the plugin can't see which button ran the command (for example,
// one bound by hand to a key it doesn't know), it asks for a second press.
// Times are in seconds, from any steady clock.
class DeleteConfirm {
public:
    static constexpr double HOLD_SECONDS = 1.0;
    static constexpr double DETECT_SECONDS = 0.15;     // To see the button being held.
    static constexpr double PRESS_AGAIN_SECONDS = 3.0;
    static constexpr double MAX_UPDATE_GAP = 0.5;      // The game was paused or stuck.

    enum class Result { None, Delete, Cancelled };

    // The command ran at a saved checkpoint.
    Result press(double now) {
        if (state == State::PressAgain && now - started <= PRESS_AGAIN_SECONDS) {
            cancel();
            return Result::Delete;
        }
        if (state == State::Idle || state == State::PressAgain) {
            state = State::Detecting;
            started = lastUpdate = now;
        }
        return Result::None;
    }

    // Call often while active.
    Result update(bool held, double now) {
        const bool gap = now - lastUpdate > MAX_UPDATE_GAP;
        lastUpdate = now;
        switch (state) {
        case State::Idle:
            return Result::None;
        case State::Detecting:
            if (held && !gap) {
                state = State::Holding;
            } else if (now - started > DETECT_SECONDS) {
                state = State::PressAgain;
                started = now;
            }
            return Result::None;
        case State::Holding:
            if (!held || gap) {
                cancel();
                return Result::Cancelled;
            }
            if (now - started >= HOLD_SECONDS) {
                cancel();
                return Result::Delete;
            }
            return Result::None;
        case State::PressAgain:
            if (now - started > PRESS_AGAIN_SECONDS) {
                cancel();
                return Result::Cancelled;
            }
            return Result::None;
        }
        return Result::None;
    }

    void cancel() { state = State::Idle; }
    bool active() const { return state != State::Idle; }
    bool holding() const { return state == State::Holding; }
    bool pressAgain() const { return state == State::PressAgain; }
    float progress(double now) const {
        return holding() ? static_cast<float>(std::clamp((now - started) / HOLD_SECONDS, 0.0, 1.0)) : 0.0f;
    }

private:
    enum class State { Idle, Detecting, Holding, PressAgain };
    State state = State::Idle;
    double started = 0.0;
    double lastUpdate = 0.0;
};
