#undef NDEBUG
#include "ShotOrder.h"
#include <cassert>
#include <random>

int main() {
    using namespace ShotOrder;
    using Flags = std::vector<bool>;
    assert((Without({false, true, false, true}) == Order{0, 2}));
    assert(Without({true, true}).empty() && Without({}).empty());
    assert((Moved({false, false, true, false}, true) == Order{0, 2, 1, 3}));
    assert((Moved({false, true, false, false}, false) == Order{0, 2, 1, 3}));
    // A block moves together, and stops at the end without changing its order.
    assert((Moved({false, true, true, false}, true) == Order{1, 2, 0, 3}));
    assert((Moved({false, true, true, false}, false) == Order{0, 3, 1, 2}));
    assert((Moved({true, true, false}, true) == Order{0, 1, 2}));
    assert((Moved({false, true, true}, false) == Order{0, 1, 2}));
    assert((Moved({true, false, true}, true) == Order{0, 2, 1}));
    assert(Moved({}, true).empty() && Moved({}, false).empty());
    // Dragging.
    assert((Dropped({false, false, false, true}, 1) == Order{0, 3, 1, 2}));
    assert((Dropped({true, false, false, false}, 4) == Order{1, 2, 3, 0}) && (Dropped({true, false, false, false}, 9) == Order{1, 2, 3, 0}));
    assert((Dropped({true, false, true, false, true}, 3) == Order{1, 0, 2, 4, 3}));
    assert(Unchanged(Dropped({false, true, false}, 1)) && Unchanged(Dropped({false, true, false}, 2)) && Unchanged(Dropped({false, false}, 1)) && Unchanged({}));
    const std::vector<std::string> plans{"", "P", "", "P", "Q"}; // Shown as 0, 1 3, 2, 4.
    assert((DroppedInGroups(plans, 3, 1, false, false) == Order{0, 3, 1, 2, 4}) && (DroppedInGroups(plans, 1, 3, true, false) == Order{0, 3, 1, 2, 4}));
    assert((DroppedInGroups(plans, 0, 2, true, false) == Order{1, 3, 2, 0, 4}) && (DroppedInGroups(plans, 2, 1, false, false) == Order{0, 2, 1, 3, 4}));
    assert((DroppedInGroups(plans, 1, 0, false, true) == Order{1, 3, 0, 2, 4}) && (DroppedInGroups(plans, 1, 4, true, true) == Order{0, 2, 4, 1, 3}));
    assert((DroppedInGroups(plans, 1, 4, true, false) == Order{0, 1, 3, 2, 4})); // Not into another program.
    assert((DroppedInGroups(plans, 1, 3, true, true) == Order{0, 1, 3, 2, 4}) && (DroppedInGroups(plans, 2, 2, true, false) == Order{0, 1, 3, 2, 4}));
    assert(Find({2, 0, 1}, 0) == 1 && Find({2, 0}, 1) == NOT_FOUND);
    assert((Pick(std::vector<char>{'a', 'b', 'c'}, {2, 0}) == std::vector<char>{'c', 'a'}));

    // Delete the last of four and undo: back on the last, not the first.
    const Order rest = Without({false, false, false, true});
    Position gone = AfterChange(rest, {3, NOT_FOUND});
    assert(gone.current == 2 && gone.gap == 3);
    assert(AfterUndo(rest, {3, NOT_FOUND}, gone).current == 3);
    // Go to another shot before undoing: stay on that shot.
    const Order first = Without({true, false, false, false});
    assert(AfterUndo(first, {0, NOT_FOUND}, {2, NOT_FOUND}).current == 3);
    // Everything deleted.
    gone = AfterChange({}, {1, NOT_FOUND});
    assert(gone.current == 0 && gone.gap == 0 && AfterUndo({}, {1, NOT_FOUND}, gone).current == 1);

    // Any delete then undo keeps you on the same shot, wherever you went.
    std::mt19937 random(3);
    for (int run = 0; run < 20000; ++run) {
        Flags removed(1 + random() % 12);
        for (std::size_t i = 0; i < removed.size(); ++i) removed[i] = random() % 2;
        const Order kept = Without(removed);
        const Position before{random() % removed.size(), NOT_FOUND};
        Position now = AfterChange(kept, before);
        assert((now.gap == NOT_FOUND) == !removed[before.current]);
        assert(AfterUndo(kept, before, now).current == before.current);
        if (!kept.empty()) {
            now = {random() % kept.size(), NOT_FOUND};
            const Position after = AfterUndo(kept, before, now);
            assert(after.gap == NOT_FOUND && after.current == kept[now.current]);
        }
    }

    std::mt19937 dragging(5);
    for (int run = 0; run < 20000; ++run) { // Nothing gets lost, and both groups keep their order.
        Flags selected(dragging() % 12);
        for (std::size_t i = 0; i < selected.size(); ++i) selected[i] = dragging() % 2;
        const Order order = Dropped(selected, dragging() % 13);
        assert(order.size() == selected.size());
        Order on, off;
        for (std::size_t i : order) (selected[i] ? on : off).push_back(i);
        assert(std::is_sorted(on.begin(), on.end()) && std::is_sorted(off.begin(), off.end()));
        std::vector<std::string> groups(dragging() % 9);
        for (auto& g : groups) g = std::vector<std::string>{"", "P", "Q"}[dragging() % 3];
        Order all = DroppedInGroups(groups, dragging() % 9, dragging() % 9, dragging() % 2, dragging() % 2);
        std::sort(all.begin(), all.end());
        assert(all.size() == groups.size() && Unchanged(all));
    }

    // Moving never loses, repeats or reorders shots within either group.
    std::mt19937 rng(7);
    for (int run = 0; run < 20000; ++run) {
        Flags selected(rng() % 12);
        for (std::size_t i = 0; i < selected.size(); ++i) selected[i] = rng() % 2;
        const Order order = Moved(selected, rng() % 2);
        Order sorted = order;
        std::sort(sorted.begin(), sorted.end());
        for (std::size_t i = 0; i < sorted.size(); ++i) assert(sorted[i] == i);
        std::size_t last[2] = {NOT_FOUND, NOT_FOUND};
        for (std::size_t i : order) {
            std::size_t& before = last[selected[i] ? 1 : 0];
            assert(before == NOT_FOUND || before < i);
            before = i;
        }
    }
}
