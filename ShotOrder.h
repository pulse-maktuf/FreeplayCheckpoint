#pragma once
#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

// Works out the new order of a list of shots. An order lists the old index of
// every shot that stays, in its new place.
namespace ShotOrder {
using Order = std::vector<std::size_t>;
constexpr std::size_t NOT_FOUND = static_cast<std::size_t>(-1);

inline Order Without(const std::vector<bool>& removed) {
    Order order;
    for (std::size_t i = 0; i < removed.size(); ++i)
        if (!removed[i]) order.push_back(i);
    return order;
}

// Moves every selected shot one place; shots already at the end stay there.
inline Order Moved(const std::vector<bool>& selected, bool up) {
    Order order(selected.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    if (up) {
        for (std::size_t i = 1; i < order.size(); ++i)
            if (selected[order[i]] && !selected[order[i - 1]]) std::swap(order[i], order[i - 1]);
    } else {
        for (std::size_t i = order.size(); i-- > 1;)
            if (selected[order[i - 1]] && !selected[order[i]]) std::swap(order[i], order[i - 1]);
    }
    return order;
}

// Puts the selected ones together, right before the one that was at "before". The size is the end.
inline Order Dropped(const std::vector<bool>& selected, std::size_t before) {
    Order order;
    const std::size_t at = std::min(before, selected.size());
    for (std::size_t i = 0; i < at; ++i) if (!selected[i]) order.push_back(i);
    for (std::size_t i = 0; i < selected.size(); ++i) if (selected[i]) order.push_back(i);
    for (std::size_t i = at; i < selected.size(); ++i) if (!selected[i]) order.push_back(i);
    return order;
}

inline bool Unchanged(const Order& order) {
    for (std::size_t i = 0; i < order.size(); ++i) if (order[i] != i) return false;
    return true;
}

// For a list where some items share a group and are shown together, where the first one is.
// Moves an item next to another one of its group, or a whole group or a single item among the rest.
inline Order DroppedInGroups(const std::vector<std::string>& groups, std::size_t from, std::size_t to, bool after, bool whole) {
    std::vector<Order> units;
    std::vector<std::size_t> unitOf;
    for (std::size_t i = 0; i < groups.size(); ++i) {
        std::size_t unit = units.size();
        for (std::size_t k = 0; k < i && !groups[i].empty(); ++k) if (groups[k] == groups[i]) { unit = unitOf[k]; break; }
        if (unit == units.size()) units.push_back({});
        units[unit].push_back(i);
        unitOf.push_back(unit);
    }
    if (from < groups.size() && to < groups.size() && from != to) {
        const std::size_t a = unitOf[from], b = unitOf[to];
        if (a == b && !whole) {
            Order& unit = units[a];
            unit.erase(std::find(unit.begin(), unit.end(), from));
            unit.insert(std::find(unit.begin(), unit.end(), to) + (after ? 1 : 0), from);
        } else if (a != b && (whole || groups[from].empty())) {
            const Order unit = units[a];
            units.erase(units.begin() + static_cast<std::ptrdiff_t>(a));
            units.insert(units.begin() + static_cast<std::ptrdiff_t>((b > a ? b - 1 : b) + (after ? 1 : 0)), unit);
        }
    }
    Order order;
    for (const auto& unit : units) order.insert(order.end(), unit.begin(), unit.end());
    return order;
}

template<class T>
std::vector<T> Pick(const std::vector<T>& items, const Order& order) {
    std::vector<T> result;
    result.reserve(order.size());
    for (std::size_t i : order) result.push_back(items[i]);
    return result;
}

inline std::size_t Find(const Order& order, std::size_t oldIndex) {
    const auto it = std::find(order.begin(), order.end(), oldIndex);
    return it == order.end() ? NOT_FOUND : static_cast<std::size_t>(it - order.begin());
}
// Where you are in the list: on a shot, or in the gap a deleted shot left.
struct Position {
    std::size_t current = 0;
    std::size_t gap = NOT_FOUND;
};

inline Position AfterChange(const Order& order, Position before) {
    const bool inGap = before.gap != NOT_FOUND;
    const std::size_t found = inGap ? NOT_FOUND : Find(order, before.current);
    if (found != NOT_FOUND) return {found, NOT_FOUND};
    const std::size_t from = inGap ? before.gap : before.current;
    const std::size_t gap = static_cast<std::size_t>(std::count_if(order.begin(), order.end(),
        [from](std::size_t i) { return i < from; }));
    return {order.empty() ? 0 : std::min(gap, order.size() - 1), gap};
}

// order and before describe the delete being undone; now may have moved since.
inline Position AfterUndo(const Order& order, Position before, Position now) {
    if (now.gap != NOT_FOUND || now.current >= order.size()) return before;
    return {order[now.current], NOT_FOUND};
}
} // namespace ShotOrder
