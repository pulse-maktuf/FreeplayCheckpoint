#pragma once
#include <algorithm>
#include <cstddef>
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
} // namespace ShotOrder
