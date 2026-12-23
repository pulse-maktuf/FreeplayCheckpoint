#undef NDEBUG
#include "CheckpointCursor.h"
#include <cassert>

int main() {
    using namespace CheckpointCursor;
    // No deletion: move by one and wrap around.
    assert(Previous(2, NO_GAP, 5) == 1);
    assert(Previous(0, NO_GAP, 5) == 4);
    assert(Next(2, NO_GAP, 5) == 3);
    assert(Next(4, NO_GAP, 5) == 0);
    assert(Previous(0, NO_GAP, 1) == 0);
    assert(Next(0, NO_GAP, 1) == 0);

    // Deleted the third of five: its neighbours are now at 1 and 2.
    assert(Previous(2, 2, 4) == 1);
    assert(Next(2, 2, 4) == 2);
    // Deleted the first of five.
    assert(Previous(0, 0, 4) == 3);
    assert(Next(0, 0, 4) == 0);
    // Deleted the last of five.
    assert(Previous(3, 4, 4) == 3);
    assert(Next(3, 4, 4) == 0);
    // One checkpoint left.
    assert(Previous(0, 0, 1) == 0);
    assert(Next(0, 1, 1) == 0);
}
