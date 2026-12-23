#pragma once
#include <cstddef>

// Which saved checkpoint "previous" and "next" select. After a deletion the
// cursor sits in the gap that the deleted checkpoint left, so its neighbours
// are at gap - 1 and gap rather than on either side of the current index.
namespace CheckpointCursor {
constexpr std::size_t NO_GAP = static_cast<std::size_t>(-1);

// count must not be 0.
inline std::size_t Previous(std::size_t current, std::size_t gap, std::size_t count) {
    const std::size_t from = gap == NO_GAP ? current : gap;
    return from == 0 || from > count ? count - 1 : from - 1;
}

inline std::size_t Next(std::size_t current, std::size_t gap, std::size_t count) {
    const std::size_t to = gap == NO_GAP ? current + 1 : gap;
    return to >= count ? 0 : to;
}
} // namespace CheckpointCursor
