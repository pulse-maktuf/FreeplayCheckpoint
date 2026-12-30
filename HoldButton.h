#pragma once

// Holding a button for a moment to say yes. A button that was already down when
// the question came up has to be let go first.
class HoldButton {
public:
    static constexpr double SECONDS = 1.0;
    static constexpr double SHOW_AFTER = 0.2; // A normal press shows nothing.
    static constexpr double MAX_GAP = 0.5;    // The game was paused or stuck.

    void reset() { released = false; since = -1.0; }
    // True once, when it was held for long enough.
    bool update(bool held, double now) {
        const bool gap = now - last > MAX_GAP;
        last = now;
        if (!held) {
            released = true;
            since = -1.0;
            return false;
        }
        if (!released) return false;
        if (since < 0.0 || gap) since = now;
        if (now - since < SECONDS) return false;
        reset();
        return true;
    }
    // From 0 to 1, or -1 if there is nothing to show.
    float progress(double now) const {
        return since >= 0.0 && now - since >= SHOW_AFTER ? static_cast<float>((now - since) / SECONDS) : -1.0f;
    }

private:
    bool released = false;
    double since = -1.0;
    double last = 0.0;
};
