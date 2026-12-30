#pragma once
// The practice plan and the daily history of the Training tab.
#include "Practice.h"
#include "Skills.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

namespace Trainer {
struct Step {
    std::string preset; // File name, "" for the shots missed this session.
    int mode = 1;       // Practice::Mode
    int minutes = 5;
    std::string code;  // Of a training pack of the game, then there is no preset.
    std::string title; // Name of that pack.
    int learn = -1;    // Goals in the last 10 tries to learn a shot. 0 for never, -1 for the usual setting.
    std::string tags = {}; // Shots with these tags from every preset, then there is no preset.
    bool all = false; // They need all of the tags.
    int mirror = -1; // Randomly mirror the shots: 0 no, 1 yes, -1 for the usual setting.
    int which = 0; // Practice::Which
    int vary = -1; // Training variance: 0 no, 1 small, 2 medium, 3 large, -1 for the usual setting.
    std::vector<std::string> packs = {}; // Several shot packs, then there is no preset. With tags, only their shots with those.
    int cap = 2; // The hardest shots that join in: 0 easy, 1 medium, 2 hard, so every shot.
    int skills = 0; // Only shots for these, see Skills.h. 0 for all of them.
    int tries = 0; // How often to play a shot before the next one, 0 for the usual setting.
    bool tagged() const { return !tags.empty(); }
    bool pack() const { return !code.empty(); }
    bool finisher() const { return preset.empty() && !pack() && !tagged() && packs.empty(); }
    // Its shots are picked from a list, instead of one whole preset.
    bool listed() const { return !pack() && !finisher() && (tagged() || !packs.empty() || which != 0 || cap < 2 || skills != 0); }
    bool uses(const std::string& file) const { return preset == file || std::find(packs.begin(), packs.end(), file) != packs.end(); }
    // One shot pack is just a preset.
    void tidy() {
        if (packs.size() == 1 && !tagged()) {
            preset = packs.front();
            packs.clear();
        }
    }
};

struct Plan {
    std::string name;
    std::vector<Step> steps;
    std::string about;   // What to do, for example from a coach.
    std::string program; // Plans with the same program are done in order. "" for none.
    int times = 0;       // How often to do it before the next one, 0 for as often as you like.
    int done = 0;
    int score = -1;      // Percent that went well the last time, -1 if it was never finished.
    bool finished() const { return times > 0 && done >= times; }
};

// The last choices for a quick training. Only these are kept, never a plan.
struct Quick {
    int type = -1; // QuickTraining::Type, -1 if there never was one.
    std::vector<int> then; // More of them, played after it in this order.
    int minutes = 15;
    std::vector<std::string> packs;
    std::string tags;
    bool last = false; // Whether it was the last thing played, instead of a plan.
    int cap = 2;     // Like in a step.
    int vary = -1;   // 0 for none, 1 for some, -1 for what suits the training.
    int mirror = -1; // The same.
    int skill = 0;   // To focus on, 0 for the first one that has shots.
    bool every = false; // All shot packs were picked, so new ones join in.
};

struct Day {
    std::string date; // 2026-12-31
    int tries = 0;
    int goals = 0;
    double seconds = 0.0;
};

struct Data {
    std::vector<Plan> plans;
    std::size_t plan = 0; // The one in use.
    std::vector<Day> days; // Oldest first.
    Quick quick;
};

inline constexpr std::size_t MaxSteps = 20;
inline constexpr std::size_t MaxPlans = 20;
inline constexpr int MaxQuick = 5; // The last kind of quick training.
inline constexpr std::size_t MaxPlanName = 40;
inline constexpr std::size_t MaxAbout = 200;
inline constexpr int MaxTimes = 20;
inline constexpr std::size_t MaxDays = 400;
inline constexpr int MaxMinutes = 60;
inline constexpr std::size_t MaxTitle = 60;
inline constexpr int MaxLearn = 10;

// Finds the code of a training pack in a text, like EA84-ED56-A847-4B8E. "" if there
// is none. Codes become part of a game command, so nothing else gets through.
inline std::string PackCode(const std::string& text) {
    auto hex = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); };
    auto word = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-'; };
    for (std::size_t start = 0; start < text.size();) {
        if (!word(text[start])) { ++start; continue; }
        std::size_t end = start;
        while (end < text.size() && word(text[end])) ++end;
        const std::string part = text.substr(start, end - start);
        start = end;
        const bool dashes = part.size() == 19;
        if (!dashes && part.size() != 16) continue;
        std::string code;
        bool ok = true;
        for (std::size_t i = 0; i < part.size() && ok; ++i) {
            if (dashes && i % 5 == 4) { ok = part[i] == '-'; continue; }
            ok = hex(part[i]);
            if (!code.empty() && code.size() % 5 == 4) code += '-';
            code += part[i] >= 'a' ? static_cast<char>(part[i] - 'a' + 'A') : part[i];
        }
        if (ok) return code;
    }
    return "";
}

// Time only counts while shots are being played, so a break doesn't use up a step.
class Run {
public:
    static constexpr double MaxGap = 60.0;
    enum class Time { Left, LastTry, Up };
    bool running() const { return active && !held; }
    bool paused() const { return active && held; }
    std::size_t step() const { return index; }
    double played() const { return total; }
    // With the try that is going on.
    double playedAt(double now) const { return total + (running() ? gap(now) : 0.0); }
    bool isLastTry() const { return lastTry; }
    void begin(std::size_t step, double now) {
        active = true;
        held = false;
        lastTry = false;
        index = step;
        total = more = 0.0;
        last = now;
    }
    void stop() { active = false; }
    void pause() { held = true; } // The player left. Goes on when they ask for it.
    void resume(double now) {
        held = false;
        last = now;
    }
    // The game was paused, and goes on again. A step picked in between starts with no time.
    void freeze(double now) {
        if (running()) total += gap(now);
        frozen = true;
    }
    void thaw(double now) {
        frozen = false;
        last = now;
    }
    // Called when a try ends. True once the step has taken long enough.
    bool finished(double now, int minutes) {
        if (!running()) return false;
        total += gap(now);
        last = now;
        return total >= length(minutes);
    }
    // Seconds of the step, with what the player added.
    double length(int minutes) const { return minutes * 60.0 + more; }
    // On the last try: goes on for this long from now.
    void extend(double now, int minutes, double seconds) {
        if (!running() || !lastTry) return;
        lastTry = false;
        more = playedAt(now) + seconds - minutes * 60.0;
    }
    // The same, but with one more try after the time is up, so the end is no surprise.
    Time next(double now, int minutes) {
        if (!finished(now, minutes)) return Time::Left;
        if (lastTry) return Time::Up;
        lastTry = true;
        return Time::LastTry;
    }

private:
    double gap(double now) const { return frozen ? 0.0 : std::min(std::max(now - last, 0.0), MaxGap); }
    bool active = false;
    bool held = false;
    bool frozen = false; // The game is paused.
    bool lastTry = false;
    std::size_t index = 0;
    double total = 0.0;
    double more = 0.0;
    double last = 0.0;
};

// How a training went, for the Training tab.
struct Result {
    struct Part { std::string name; int tries = 0; int goals = 0; };
    struct Miss { std::string preset; std::uint64_t shot = 0; std::string name; int misses = 0; };
    std::string name;
    std::vector<Part> parts;
    std::vector<Miss> misses; // Most missed first, once it is over.
    int learned = 0;
    int before = -1; // Percent of the same plan the time before.
    int tries() const { int n = 0; for (const auto& p : parts) n += p.tries; return n; }
    int goals() const { int n = 0; for (const auto& p : parts) n += p.goals; return n; }
    static int Percent(int goals, int tries) { return tries > 0 ? goals * 100 / tries : 0; }
    int percent() const { return Percent(goals(), tries()); }

    void add(bool success) {
        if (parts.empty()) return;
        ++parts.back().tries;
        parts.back().goals += success ? 1 : 0;
    }
    void miss(const std::string& preset, std::uint64_t shot, const std::string& called) {
        for (auto& m : misses) if (m.shot == shot && m.preset == preset) { ++m.misses; return; }
        misses.push_back({preset, shot, called, 1});
    }
    // The part that went best, if there are several to compare. Null without one.
    const Part* best() const {
        const Part* top = nullptr;
        int compared = 0;
        for (const auto& p : parts) {
            if (p.tries < 3) continue;
            ++compared;
            if (!top || Percent(p.goals, p.tries) > Percent(top->goals, top->tries)) top = &p;
        }
        return compared > 1 ? top : nullptr;
    }
    void finish(std::size_t most) {
        std::stable_sort(misses.begin(), misses.end(), [](const Miss& a, const Miss& b) { return a.misses > b.misses; });
        if (misses.size() > most) misses.resize(most);
    }
};

// What went wrong since the game was opened. A shot is fixed after two in a row.
struct Missed {
    std::string preset;
    std::uint64_t shot = 0; // Fingerprint, so it is found again after switching presets.
    int misses = 0;
    int streak = 0;
    int round = 0; // How often the finisher has shown it.
};
inline constexpr int FixedAfter = 2;

inline void AddTry(std::vector<Missed>& list, const std::string& preset, std::uint64_t shot, bool success) {
    const auto it = std::find_if(list.begin(), list.end(), [&](const Missed& m) { return m.shot == shot && m.preset == preset; });
    if (it == list.end()) {
        if (!success) list.push_back({preset, shot, 1});
        return;
    }
    if (!success) {
        ++it->misses;
        it->streak = 0;
    } else if (++it->streak >= FixedAfter) {
        list.erase(it);
    }
}

// Every shot once per round, most missed first. Stays in a preset as long as
// possible, because switching means reading a file. Returns list.size() for none.
inline std::size_t NextMissed(const std::vector<Missed>& list, const std::string& preset) {
    std::size_t best = list.size();
    for (std::size_t i = 0; i < list.size(); ++i) {
        if (best == list.size()) { best = i; continue; }
        const Missed& a = list[i];
        const Missed& b = list[best];
        const bool hereA = a.preset == preset, hereB = b.preset == preset;
        if (a.round != b.round ? a.round < b.round : hereA != hereB ? hereA :
            a.preset != b.preset ? a.preset < b.preset : a.misses > b.misses) best = i;
    }
    return best;
}

// Counts a finished plan. Returns the plan to do next, which is the next
// unfinished one of the same program once this one has been done often enough.
inline std::size_t Finish(std::vector<Plan>& plans, std::size_t plan) {
    ++plans[plan].done;
    if (!plans[plan].finished() || plans[plan].program.empty()) return plan;
    for (std::size_t i = plan + 1; i < plans.size(); ++i)
        if (plans[i].program == plans[plan].program && !plans[i].finished()) return i;
    return plan;
}

// Adds plans from someone else. The same plan sent again replaces the old one
// and keeps how often it was done. Returns the first one, or plans.size() if there is no room.
inline std::size_t AddPlans(std::vector<Plan>& plans, const std::vector<Plan>& added) {
    std::size_t first = plans.size();
    bool any = false;
    for (Plan plan : added) {
        auto it = std::find_if(plans.begin(), plans.end(), [&](const Plan& p) { return p.name == plan.name && p.program == plan.program; });
        std::size_t at = static_cast<std::size_t>(it - plans.begin());
        plan.done = it == plans.end() ? 0 : it->done;
        plan.score = it == plans.end() ? -1 : it->score;
        if (it != plans.end()) *it = plan;
        else if (plans.size() < MaxPlans) plans.push_back(plan);
        else continue;
        if (!any) first = at;
        any = true;
    }
    return any ? first : plans.size();
}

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
    for (const auto& p : data.plans) {
        out << "plan " << p.name << '\n';
        if (!p.about.empty()) out << "about " << p.about << '\n';
        if (!p.program.empty()) out << "program " << p.program << '\n';
        if (p.times > 0 || p.done > 0) out << "times " << p.times << ' ' << p.done << '\n';
        if (p.score >= 0) out << "score " << p.score << '\n';
        for (const auto& s : p.steps) {
            if (s.pack()) out << "pack " << s.minutes << ' ' << s.code << ' ' << s.title << '\n';
            else if (!s.packs.empty()) {
                out << "pool " << s.mode << ' ' << s.minutes << ' ' << s.all << ' ' << s.packs.front() << '\n'; // Older versions skip all of it.
                for (std::size_t i = 1; i < s.packs.size(); ++i) out << "from " << s.packs[i] << '\n';
                if (s.tagged()) out << "with " << s.tags << '\n';
            } else if (s.tagged()) out << "tags " << s.mode << ' ' << s.minutes << ' ' << s.all << ' ' << s.tags << '\n';
            else if (s.finisher()) out << "missed " << s.minutes << '\n';
            else out << "step " << s.mode << ' ' << s.minutes << ' ' << s.preset << '\n';
            if (s.learn >= 0 && !s.pack() && !s.finisher()) out << "learn " << s.learn << '\n'; // Older versions skip it.
            if (s.mirror >= 0 && !s.pack()) out << "mirror " << s.mirror << '\n'; // After it, for the same reason.
            if (s.which != 0 && s.listed()) out << "which " << s.which << '\n'; // The newest are last.
            if (s.vary >= 0 && !s.pack()) out << "vary " << s.vary << '\n';
            if (s.cap < 2 && s.listed()) out << "cap " << s.cap << '\n';
            if (s.skills != 0 && s.listed()) out << "skills " << s.skills << '\n';
            if (s.tries > 0 && s.listed()) out << "tries " << s.tries << '\n';
        }
    }
    if (data.quick.type >= 0) {
        out << "quick " << data.quick.type << ' ' << data.quick.minutes << ' ' << data.quick.last << '\n';
        if (!data.quick.then.empty()) {
            out << "quickthen";
            for (const int type : data.quick.then) out << ' ' << type;
            out << '\n';
        }
        for (const auto& preset : data.quick.packs) out << "quickfrom " << preset << '\n';
        if (!data.quick.tags.empty()) out << "quickwith " << data.quick.tags << '\n';
        out << "quickhow " << data.quick.cap << ' ' << data.quick.vary << ' ' << data.quick.mirror << '\n';
        if (data.quick.skill > 0) out << "quickskill " << data.quick.skill << '\n';
        if (data.quick.every) out << "quickall 1\n";
    }
    out << "use " << data.plan << '\n';
    for (const auto& d : data.days)
        out << "day " << d.date << ' ' << d.tries << ' ' << d.goals << ' ' << static_cast<long long>(d.seconds) << '\n';
    return out.str();
}

// Skips anything it doesn't understand.
inline Data Decode(const std::string& text) {
    Data data;
    std::istringstream in(text);
    std::string line;
    bool full = false;
    bool added = false; // Whether the line before was a step of the last plan.
    if (!std::getline(in, line) || line != "FPCTRAIN1") return data;
    while (std::getline(in, line)) {
        std::istringstream fields(line);
        std::string kind;
        fields >> kind;
        const bool afterStep = added;
        added = false;
        if (kind == "learn") {
            int learn = 0;
            if (afterStep && fields >> learn) data.plans.back().steps.back().learn = std::min(std::max(learn, 0), MaxLearn);
            added = afterStep;
        } else if (kind == "mirror") {
            int mirror = 0;
            if (afterStep && fields >> mirror) data.plans.back().steps.back().mirror = mirror != 0 ? 1 : 0;
            added = afterStep;
        } else if (kind == "which") {
            int which = 0;
            if (afterStep && fields >> which && which >= 0 && which <= Practice::LastWhich) data.plans.back().steps.back().which = which;
            added = afterStep;
        } else if (kind == "vary") {
            int vary = 0;
            if (afterStep && fields >> vary && vary >= 0 && vary <= 3) data.plans.back().steps.back().vary = vary;
            added = afterStep;
        } else if (kind == "cap") {
            int cap = 2;
            if (afterStep && fields >> cap && cap >= 0 && cap <= 2) data.plans.back().steps.back().cap = cap;
            added = afterStep;
        } else if (kind == "skills") {
            int skills = 0;
            if (afterStep && fields >> skills) data.plans.back().steps.back().skills = skills & Skills::Every;
            added = afterStep;
        } else if (kind == "tries") {
            int tries = 0;
            if (afterStep && fields >> tries) data.plans.back().steps.back().tries = std::min(std::max(tries, 0), 20);
            added = afterStep;
        } else if (kind == "quickskill") {
            int skill = 0;
            if (fields >> skill && skill > 0 && skill < Skills::Count) data.quick.skill = skill;
        } else if (kind == "quickall") {
            data.quick.every = true;
        } else if (kind == "from" || kind == "with") {
            std::string text;
            fields.get();
            std::getline(fields, text);
            if (afterStep && !text.empty()) {
                auto& step = data.plans.back().steps.back();
                if (kind == "with") step.tags = text;
                else step.packs.push_back(text);
            }
            added = afterStep;
        } else if (kind == "quick") {
            Quick q;
            if ((fields >> q.type >> q.minutes >> q.last) && q.type >= 0 && q.type <= MaxQuick) {
                q.minutes = std::min(std::max(q.minutes, 1), MaxMinutes);
                data.quick = q;
            }
        } else if (kind == "quickthen") {
            auto& then = data.quick.then;
            for (int type; data.quick.type >= 0 && fields >> type;)
                if (type >= 0 && type <= MaxQuick && type != data.quick.type && std::find(then.begin(), then.end(), type) == then.end()) then.push_back(type);
        } else if (kind == "quickhow") {
            int cap = 2, vary = -1, mirror = -1;
            if (fields >> cap >> vary >> mirror) {
                data.quick.cap = std::min(std::max(cap, 0), 2);
                data.quick.vary = std::min(std::max(vary, -1), 1);
                data.quick.mirror = std::min(std::max(mirror, -1), 1);
            }
        } else if (kind == "quickfrom" || kind == "quickwith") {
            std::string text;
            fields.get();
            std::getline(fields, text);
            if (kind == "quickwith") data.quick.tags = text;
            else if (!text.empty()) data.quick.packs.push_back(text);
        } else if (kind == "plan") {
            Plan p;
            fields.get();
            std::getline(fields, p.name);
            full = data.plans.size() >= MaxPlans;
            if (!full) data.plans.push_back(p);
        } else if ((kind == "about" || kind == "program") && !full && !data.plans.empty()) {
            fields.get();
            std::getline(fields, kind == "about" ? data.plans.back().about : data.plans.back().program);
        } else if (kind == "times" && !full && !data.plans.empty()) {
            int times = 0, done = 0;
            if (!(fields >> times >> done)) continue;
            data.plans.back().times = std::min(std::max(times, 0), MaxTimes);
            data.plans.back().done = std::max(done, 0);
        } else if (kind == "score" && !full && !data.plans.empty()) {
            int score = -1;
            if (fields >> score && score >= 0 && score <= 100) data.plans.back().score = score;
        } else if (kind == "use") {
            fields >> data.plan;
        } else if (kind == "step" || kind == "missed" || kind == "pack" || kind == "tags" || kind == "pool") {
            Step s;
            if (kind == "step") {
                if (!(fields >> s.mode >> s.minutes)) continue;
                fields.get();
                std::getline(fields, s.preset);
                if (s.preset.empty() || s.mode < 0 || s.mode > 3) continue;
            } else if (kind == "pool") {
                std::string first;
                if (!(fields >> s.mode >> s.minutes >> s.all)) continue;
                fields.get();
                std::getline(fields, first);
                if (first.empty() || s.mode < 0 || s.mode > 3) continue;
                s.packs = {first};
            } else if (kind == "tags") {
                if (!(fields >> s.mode >> s.minutes >> s.all)) continue;
                fields.get();
                std::getline(fields, s.tags);
                if (s.tags.empty() || s.mode < 0 || s.mode > 3) continue;
            } else if (!(fields >> s.minutes)) continue;
            if (kind == "pack") {
                std::string code;
                fields >> code;
                s.code = PackCode(code);
                if (!s.pack()) continue;
                fields.get();
                std::getline(fields, s.title);
                if (s.title.empty()) s.title = s.code;
            }
            s.minutes = std::min(std::max(s.minutes, 1), MaxMinutes);
            if (data.plans.empty()) data.plans.push_back({"My plan"}); // From before plans had names.
            added = !full && data.plans.back().steps.size() < MaxSteps;
            if (added) data.plans.back().steps.push_back(s);
        } else if (kind == "day") {
            Day d;
            if ((fields >> d.date >> d.tries >> d.goals >> d.seconds) && d.date.size() == 10 && d.goals >= 0 &&
                d.tries >= d.goals && d.seconds >= 0) data.days.push_back(d);
        }
    }
    if (data.days.size() > MaxDays) data.days.erase(data.days.begin(), data.days.end() - MaxDays);
    if (data.plan >= data.plans.size()) data.plan = 0;
    return data;
}
} // namespace Trainer
