#pragma once
// The moment between a goal and the next try. Only the last call counts.
class NextTryTimer {
public:
    void wait(double now, double seconds) { at_ = now + seconds; waiting_ = true; }
    bool waiting() const { return waiting_; }
    void cancel() { waiting_ = false; }
    void paused(double seconds) { at_ += seconds; }
    bool due(double now) { // True once.
        if (!waiting_ || now < at_) return false;
        waiting_ = false;
        return true;
    }

private:
    bool waiting_ = false;
    double at_ = 0;
};

// When a try ends by itself. A moment can start with the ball on the ground, about to land or
// in the goal. Ending the try for that would load the same moment again and again, and the
// player could never drive away.
class BallWatch {
public:
    static constexpr float Touching = 5;  // Between the ball and the ground, in game units.
    static constexpr float Up = 30;       // More than a rolling ball does.
    static constexpr float First = 1.0f;  // Seconds in which a landing doesn't count yet.

    void start(float now) {
        since_ = now;
        up_ = out_ = false;
    }
    bool landed(float gap, float now) {
        if (now < since_) since_ = now; // The clock of the game started over.
        if (gap > Up) up_ = true;
        if (gap >= Touching) return false;
        const bool was = up_;
        up_ = false;
        return was && now - since_ >= First;
    }
    bool scored(bool inGoal) { // Only if it wasn't in there all along.
        out_ = out_ || !inGoal;
        return inGoal && out_;
    }

private:
    float since_ = 0;
    bool up_ = false;
    bool out_ = false;
};

// Follows the rounds of the game, so a goal explosion or another training shot
// can't leave the plugin holding on to a round that no longer exists.
// Nothing in here runs per physics tick, except reading over().
class RoundTracker {
public:
    enum class Action { None, ResetShot, LoadNext };

    // The ball exploded: a goal, or a missed shot in Custom Training.
    // The game starts a new round by itself about 3 seconds later.
    Action ended(bool frozen, bool ballInGoal, bool loadNext) {
        if (resetting_) return Action::None;
        over_ = true;
        if (frozen) return ballInGoal ? Action::None : Action::ResetShot;
        return loadNext ? Action::LoadNext : Action::None;
    }
    bool over() const { return over_; }

    // Around our own reset of the round.
    void beginReset(double now) {
        resetting_ = true;
        started_ = false;
        if (over_) lastReset_ = now;
        ownUntil_ = now + 0.5;
    }
    void endReset() {
        resetting_ = false;
        over_ = false;
        if (started_) ownUntil_ = 0; // It started right away: the next one isn't ours.
    }

    // A new round started. Returns whether to let go of the frozen shot.
    bool started(double now) {
        started_ = true;
        over_ = false;
        return !resetting_ && now >= ownUntil_;
    }

    // Another shot of the training pack is on screen.
    bool changedShot(int shot) {
        const bool changed = shot_ >= 0 && shot != shot_;
        shot_ = shot;
        return changed;
    }

    // A shot was just brought back after an explosion. The button is often
    // pressed at the same moment, and must not save or delete anything then.
    bool justReset(double now) const { return now >= lastReset_ && now - lastReset_ < 1.0; }

    // In Custom Training the game launches its own ball when the round starts, on
    // the same button that resumes. Wait for that, but never for long.
    bool waitForStart(bool active, double now) {
        if (active) return false;
        if (now < waitSince_ || now - waitLast_ > 0.5) waitSince_ = now;
        waitLast_ = now;
        waited_ = true;
        return now - waitSince_ < 0.25;
    }
    bool takeWaited() {
        const bool waited = waited_;
        waited_ = false;
        waitLast_ = -10;
        return waited;
    }

    void leave() { *this = RoundTracker(); } // Other game mode or training pack.

private:
    bool over_ = false;
    bool resetting_ = false;
    bool started_ = false;
    bool waited_ = false;
    int shot_ = -1;
    double ownUntil_ = 0;
    double lastReset_ = -10;
    double waitSince_ = 0;
    double waitLast_ = -10;
};
