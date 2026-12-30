#undef NDEBUG
#include "../FuturePath.h"
#include <cassert>
#include <chrono>
#include <iostream>

using namespace FuturePath;
static bool Near(float a, float b, float by) { return std::fabs(a - b) <= by; }

int main() {
    // A ball in the air follows a curve: 1000 * 1 - 650 / 2 up after one second.
    auto p = Flight({0, 0, 500}, {1000, 0, 1000}, BallRadius, 0, BallSpeed, 1);
    assert(p.size() == 25 && Near(p.back().x, 1000, 1) && Near(p.back().z, 500 + 1000 - 325, 6));
    assert(Flight({0, 0, 500}, {1000, 0, 0}, BallRadius, BallDrag, BallSpeed, 1).back().x < 1000); // It slows down.
    // It stops at the ground and at a wall, but not in the goal.
    p = Flight({0, 0, 300}, {0, 0, -500}, BallRadius, 0, BallSpeed, 2);
    assert(p.back().z >= BallRadius && p.back().z < BallRadius + 12 && p.size() < 15);
    p = Flight({3800, 0, 1000}, {2000, 0, 0}, BallRadius, 0, BallSpeed, 1);
    assert(p.back().x < 4096 - BallRadius && p.back().x > 3980);
    assert(Flight({0, 4900, 300}, {0, 2000, 0}, BallRadius, 0, BallSpeed, 0.3f).back().y > 5400);
    assert(Flight({0, 4900, 1200}, {0, 2000, 0}, BallRadius, 0, BallSpeed, 0.3f).back().y < 5120);
    // On the ground it rolls on, also one that lies still or a bit too low.
    p = Flight({0, 0, 92.75f}, {800, 0, -3}, BallRadius, 0, BallSpeed, 1);
    assert(Near(p.back().x, 800, 1) && p.back().z == 92.75f && p.size() == 25);
    p = Flight({0, 0, 90}, {0, 0, 0}, BallRadius, 0, BallSpeed, 1);
    assert(p.back() == p.front());
    // Not faster than the game allows.
    assert(Flight({-3000, 0, 1500}, {9000, 0, 0}, CarRadius, 0, CarSpeed, 0.5f).back().x <= -3000 + 2300 * 0.5f + 1);

    // Turning to the right moves the nose from X to Y, and pitching up lifts it.
    auto n = Nose({0, 0, 2}, {1, 0, 0}, {0, 0, 1}, 80, 0, 0.5f);
    assert(n.size() == 13 && n[0] == (Point{80, 0, 0}) && n.back().y > 30 && Near(n.back().z, 0, 0.1f));
    n = Nose({0, -2, 0}, {1, 0, 0}, {0, 0, 1}, 80, 0, 0.5f);
    assert(n.back().z > 30 && Near(n.back().y, 0, 0.1f));
    for (const auto& q : Nose({3, -4, 2}, {1, 0, 0}, {0, 0, 1}, 80, 10, 1)) assert(Near(Length(q), std::sqrt(6500.0f), 0.5f)); // Same distance.
    n = Nose({5, 0, 0}, {1, 0, 0}, {0, 0, 1}, 80, 0, 1); // Only rolling: the tip stays.
    assert(Near(n.back().x, 80, 0.1f) && Near(n.back().y, 0, 0.1f));
    n = Nose({0, 0, 0}, {1, 0, 0}, {0, 0, 1}, 80, 0, 1);
    assert(n.back() == n.front());

    // The arrowhead: from the front only its sides, from behind the base and maybe some sides, never too many.
    auto head = Cone({0, 0, 0}, {5, 0, 0}, 20, {500, 0, 0});
    assert(head.count == 10 && head.sides[0].c == (Point{20, 0, 0}));
    head = Cone({0, 0, 0}, {5, 0, 0}, 20, {-500, 0, 0});
    assert(head.count == 8 && head.sides[0].light == 0.6f);
    assert(Cone({0, 0, 0}, {0, 0, 0}, 20, {500, 0, 0}).count == 0);
    for (int i = 0; i < 5000; ++i) {
        const float t = i * 0.37f, k = i * 0.011f;
        head = Cone({1, 2, 3}, {std::sin(t), std::cos(t), std::sin(k)}, 20, {300 * std::cos(k), 300 * std::sin(k), 200 * std::sin(t)});
        assert(head.count > 0 && head.count <= 18);
        for (int j = 0; j < head.count; ++j) assert(head.sides[j].light >= 0.43f && head.sides[j].light <= 1.0f);
    }

    const auto start = std::chrono::steady_clock::now();
    float sum = 0;
    for (int i = 0; i < 1000; ++i) {
        sum += Nose({3, -4, 2}, {1, 0, 0}, {0, 0, 1}, 80, 10, 1).back().x + Flight({0, 0, 900}, {100, 0, 900}, CarRadius, 0, CarSpeed, 1.5f).back().x +
            Flight({0, 0, 900}, {100, 0, static_cast<float>(i)}, BallRadius, BallDrag, BallSpeed, 1.5f).back().x;
    }
    const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    std::cout << "PASS: future paths, " << took / 1000.0 << " microseconds per shot" << (sum == 0 ? " " : "") << "\n";
}
