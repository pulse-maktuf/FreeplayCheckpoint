#pragma once
// The practice plan and the daily history of the Personal trainer tab.
#include <algorithm>
#include <cstddef>
#include <sstream>
#include <string>
#include <vector>

namespace Trainer {
struct Step {
    std::string preset; // File name.
    int mode = 1;       // Practice::Mode
    int minutes = 5;
};

struct Day {
    std::string date; // 2026-12-31
    int tries = 0;
    int goals = 0;
    double seconds = 0.0;
};

struct Data {
    std::vector<Step> steps;
    std::vector<Day> days; // Oldest first.
};

inline constexpr std::size_t MaxSteps = 12;
inline constexpr std::size_t MaxDays = 400;
inline constexpr int MaxMinutes = 60;

// Time only counts while shots are being played, so a break doesn't use up a step.
class Run {
public:
    static constexpr double MaxGap = 60.0;
    bool running() const { return active; }
    std::size_t step() const { return index; }
    double played() const { return total; }
    void begin(std::size_t step, double now) {
        active = true;
        index = step;
        total = 0.0;
        last = now;
    }
    void stop() { active = false; }
    // Called when a try ends. True once the step has taken long enough.
    bool finished(double now, int minutes) {
        if (!active) return false;
        total += std::min(std::max(now - last, 0.0), MaxGap);
        last = now;
        return total >= minutes * 60.0;
    }

private:
    bool active = false;
    std::size_t index = 0;
    double total = 0.0;
    double last = 0.0;
};

inline void AddToday(std::vector<Day>& days, const Day& today) {
    if (today.tries == 0) return;
    if (days.empty() || days.back().date != today.date) days.push_back({today.date});
    days.back().tries += today.tries;
    days.back().goals += today.goals;
    days.back().seconds += today.seconds;
    if (days.size() > MaxDays) days.erase(days.begin(), days.end() - MaxDays);
}

inline std::string Encode(const Data& data) {
    std::ostringstream out;
    out << "FPCTRAIN1\n";
    for (const auto& s : data.steps) out << "step " << s.mode << ' ' << s.minutes << ' ' << s.preset << '\n';
    for (const auto& d : data.days)
        out << "day " << d.date << ' ' << d.tries << ' ' << d.goals << ' ' << static_cast<long long>(d.seconds) << '\n';
    return out.str();
}

// Skips anything it doesn't understand.
inline Data Decode(const std::string& text) {
    Data data;
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line) || line != "FPCTRAIN1") return data;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string kind;
        fields >> kind;
        if (kind == "step" && data.steps.size() < MaxSteps) {
            Step s;
            if (!(fields >> s.mode >> s.minutes)) continue;
            fields.get();
            std::getline(fields, s.preset);
            if (s.preset.empty() || s.mode < 0 || s.mode > 3) continue;
            s.minutes = std::min(std::max(s.minutes, 1), MaxMinutes);
            data.steps.push_back(s);
        } else if (kind == "day") {
            Day d;
            if ((fields >> d.date >> d.tries >> d.goals >> d.seconds) && d.date.size() == 10 && d.goals >= 0 &&
                d.tries >= d.goals && d.seconds >= 0) data.days.push_back(d);
        }
    }
    if (data.days.size() > MaxDays) data.days.erase(data.days.begin(), data.days.end() - MaxDays);
    return data;
}
} // namespace Trainer
