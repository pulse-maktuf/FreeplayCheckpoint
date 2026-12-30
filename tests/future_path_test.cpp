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
    assert(p.size() == 31 && Near(p.back().x, 1000, 1) && Near(p.back().z, 500 + 1000 - 325, 6));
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
    assert(Near(p.back().x, 800, 1) && p.back().z == 92.75f && p.size() == 31);
    p = Flight({0, 0, 90}, {0, 0, 0}, BallRadius, 0, BallSpeed, 1);
    assert(p.back() == p.front());
    // Not faster than the game allows.
    assert(Flight({-3000, 0, 1500}, {9000, 0, 0}, CarRadius, 0, CarSpeed, 0.5f).back().x <= -3000 + 2300 * 0.5f + 1);

    // Turning to the right moves the nose from X to Y, and pitching up lifts it.
    auto n = Nose({0, 0, 2}, {1, 0, 0}, {0, 0, 1}, 80, 0, 0.5f);
    assert(n.size() == 16 && n[0] == (Point{80, 0, 0}) && n.back().y > 30 && Near(n.back().z, 0, 0.1f));
    n = Nose({0, -2, 0}, {1, 0, 0}, {0, 0, 1}, 80, 0, 0.5f);
    assert(n.back().z > 30 && Near(n.back().y, 0, 0.1f));
    for (const auto& q : Nose({3, -4, 2}, {1, 0, 0}, {0, 0, 1}, 80, 10, 1)) assert(Near(Length(q), std::sqrt(6500.0f), 0.5f)); // Same distance.
    n = Nose({5, 0, 0}, {1, 0, 0}, {0, 0, 1}, 80, 0, 1); // Only rolling: the tip stays.
    assert(Near(n.back().x, 80, 0.1f) && Near(n.back().y, 0, 0.1f));
    n = Nose({0, 0, 0}, {1, 0, 0}, {0, 0, 1}, 80, 0, 1);
    assert(n.back() == n.front());

    // What is behind the ball or the car is hidden, what is in front or beside it isn't.
    Solid solid{{0, 0, 1000}, {0, 0, 100}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {Box{{13, 0, 5}, {58, 38, 17}}, Box{{0, 0, 28}, {30, 28, 9}}}};
    const Point eye{-500, 0, 1000};
    assert(Hides(solid, eye, {500, 0, 1000}) && Hides(solid, eye, {0, 0, 1000}) && Hides(solid, eye, {93, 0, 1000}));
    assert(!Hides(solid, eye, {-93.5f, 0, 1000}) && !Hides(solid, eye, {500, 400, 1000}) && !Hides(solid, eye, {-600, 0, 1000}));
    const Point low{-300, 0, 105};
    assert(Hides(solid, low, {300, 0, 105}) && Hides(solid, low, {0, 0, 105}) && !Hides(solid, low, {-60, 0, 105}));
    assert(!Hides(solid, low, {300, 200, 105}) && !Hides(solid, {-300, 0, 180}, {300, 0, 180}));
    assert(Hides(solid, {-300, 0, 130}, {300, 0, 130}) && !Hides(solid, {-300, 34, 130}, {300, 34, 130})); // Cabin, and beside it.
    // Something between 100 and 200 hides the line right there, and nothing can be drawn from 250 on.
    Path straight;
    for (int i = 0; i <= 30; ++i) straight.push_back({i * 10.0f - 4, 0, 0});
    const auto look = [](const Point& q) { return q.x > 250 ? Sight::None : q.x > 100 && q.x < 200 ? Sight::Behind : Sight::Clear; };
    auto line = Visible(straight, 0, {1, 0, 0}, look);
    float clear = 0, behind = 0;
    int dots = 0;
    for (int i = 0; i < line.count; ++i) {
        const auto& q = line.points[i];
        assert(q.joined == (i > 0) && q.at.x <= 250 && Near(q.done, (q.at.x + 3) / 300, 0.001f));
        if (i > 0) (q.behind ? behind : clear) += q.at.x - line.points[i - 1].at.x;
        dots += q.dot;
    }
    assert(Near(behind, 100, 0.5f) && Near(clear, 153, 0.5f) && !line.whole && dots == 8);
    line = Visible(straight, 0, {}, [](const Point& q) { return q.x < 100 ? Sight::None : Sight::Clear; }); // Starts behind the camera.
    assert(line.whole && !line.points[0].joined && Near(line.points[0].at.x, 100, 0.4f) && line.points[1].joined);
    assert(Visible(straight, 0, {}, [](const Point&) { return Sight::None; }).count == 0 && Visible(straight, 30, {}, look).count == 0);
    for (int k = 0; k < 3000; ++k) // Never more points than there is room for.
        assert(Visible(straight, k % 20, {}, [k](const Point& q) { return static_cast<Sight>(static_cast<unsigned>(static_cast<int>(q.x * 0.1f + k) * 7919) % 3); }).count < 96);

    const auto start = std::chrono::steady_clock::now();
    float sum = 0;
    for (int i = 0; i < 1000; ++i) {
        sum += Nose({3, -4, 2}, {1, 0, 0}, {0, 0, 1}, 80, 10, 1).back().x + Flight({0, 0, 900}, {100, 0, 900}, CarRadius, 0, CarSpeed, 1.5f).back().x +
            Flight({0, 0, 900}, {100, 0, static_cast<float>(i)}, BallRadius, BallDrag, BallSpeed, 1.5f).back().x;
    }
    const auto took = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count();
    std::cout << "PASS: future paths, " << took / 1000.0 << " microseconds per shot" << (sum == 0 ? " " : "") << "\n";
}
