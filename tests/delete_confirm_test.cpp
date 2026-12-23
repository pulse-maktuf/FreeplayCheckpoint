#undef NDEBUG
#include "DeleteConfirm.h"
#include <cassert>

using Result = DeleteConfirm::Result;

// Runs 120 updates per second over [from, to) and returns the first result.
static Result run(DeleteConfirm& d, bool held, double from, double to, double* when = nullptr) {
    for (int i = 0; from + i / 120.0 < to; i++) {
        const Result r = d.update(held, from + i / 120.0);
        if (r != Result::None) {
            if (when) *when = from + i / 120.0;
            return r;
        }
    }
    return Result::None;
}

int main() {
    double when = 0;
    { // Holding deletes once, after the full time.
        DeleteConfirm d;
        assert(d.press(10.0) == Result::None);
        assert(run(d, true, 10.0, 12.0, &when) == Result::Delete);
        assert(when >= 10.5 && when < 10.52);
        assert(!d.active() && run(d, true, 12.0, 15.0) == Result::None);
    }
    { // Quick taps never delete, however many there are.
        DeleteConfirm d;
        for (int i = 0; i < 10; i++) {
            const double t = 10.0 + i * 0.2;
            assert(d.press(t) == Result::None);
            assert(run(d, true, t, t + 0.08) == Result::None);
            assert(run(d, false, t + 0.08, t + 0.2) == Result::Cancelled);
        }
    }
    { // Letting go just before the end cancels; key repeats don't matter.
        DeleteConfirm d;
        d.press(0.0);
        assert(run(d, true, 0.0, 0.25) == Result::None);
        assert(d.press(0.25) == Result::None);
        assert(run(d, true, 0.25, 0.47) == Result::None);
        assert(d.progress(0.47) > 0.9f);
        assert(d.update(false, 0.48) == Result::Cancelled && d.progress(0.49) == 0.0f);
    }
    { // A pause during the hold cancels it.
        DeleteConfirm d;
        d.press(0.0);
        assert(run(d, true, 0.0, 0.3) == Result::None);
        assert(d.update(true, 5.0) == Result::Cancelled);
    }
    { // Unknown button: asks for a second press, which expires.
        DeleteConfirm d;
        d.press(0.0);
        assert(run(d, false, 0.0, 0.5) == Result::None && d.pressAgain());
        assert(d.press(1.0) == Result::Delete && !d.active());
        d.press(2.0);
        assert(run(d, false, 2.0, 7.0) == Result::Cancelled);
        assert(d.press(8.0) == Result::None);
        assert(run(d, false, 8.0, 8.5) == Result::None);
        assert(d.press(30.0) == Result::None); // Expired without any update.
    }
}
