#include "playstats.hpp"

#include <algorithm>
#include <charconv>

namespace sphaira::playstats {

auto Played(std::span<const Event> events, std::int64_t start, std::int64_t now, bool relaunch) -> std::vector<Span> {
    std::vector<Span> spans;
    bool focused = true, asleep = false, ended = false;
    std::int64_t from = start;

    const auto change = [&](std::int64_t time, auto&& apply) {
        const bool before = focused && !asleep && !ended;
        apply();
        const bool after = focused && !asleep && !ended;
        if (before && !after && time > from) {
            spans.push_back({from, time});
        } else if (!before && after) {
            from = time;
        }
    };

    for (const auto& e : events) {
        if (e.time < start) {
            continue;
        }
        const auto time = std::min(e.time, now);
        using Type = Event::Type;
        if (ended) {
            // only the restart that belongs to the launch goes on.
            if (relaunch && e.type == Type::Launch && time - start < 30) {
                change(time, [&]{ ended = false; focused = true; });
                continue;
            }
            if (relaunch && time - start < 30) {
                continue;
            }
            break;
        }
        switch (e.type) {
            case Type::Launch: change(time, [&]{ ended = !(relaunch && time - start < 30); }); break;
            case Type::Exit:
            case Type::Off: change(time, [&]{ ended = true; }); break;
            case Type::InFocus: change(time, [&]{ focused = true; asleep = false; }); break;
            case Type::OutOfFocus: change(time, [&]{ focused = false; }); break;
            case Type::Sleep: change(time, [&]{ asleep = true; }); break;
            case Type::Awake: change(time, [&]{ asleep = false; }); break;
        }
    }
    if (focused && !asleep && !ended && now > from) {
        spans.push_back({from, now});
    }
    return spans;
}

auto DayNumber(std::int64_t time, std::int64_t utc_offset) -> int {
    return int((time + utc_offset) / 86400);
}

void Add(Stats& stats, std::span<const Span> spans, std::int64_t utc_offset) {
    std::int64_t total{};
    for (auto [from, to] : spans) {
        total += to - from;
        while (from < to) { // cut at midnight.
            const auto day = DayNumber(from, utc_offset);
            const auto end = std::min(to, (std::int64_t(day) + 1) * 86400 - utc_offset);
            auto it = std::ranges::find(stats.days, day, &Day::number);
            if (it == stats.days.end()) {
                stats.days.push_back({day, 0});
                it = stats.days.end() - 1;
            }
            it->seconds += int(end - from);
            from = end;
        }
    }
    std::ranges::sort(stats.days, {}, &Day::number);
    if (stats.days.size() > MAX_DAYS) {
        stats.days.erase(stats.days.begin(), stats.days.end() - MAX_DAYS);
    }
    stats.seconds += total;
    stats.last = total;
    stats.longest = std::max(stats.longest, total);
}

auto ParseDays(std::string_view text) -> std::vector<Day> {
    std::vector<Day> days;
    const auto* p = text.data();
    const auto* end = p + text.size();
    while (p < end && days.size() < MAX_DAYS) {
        Day d;
        const auto a = std::from_chars(p, end, d.number);
        if (a.ec != std::errc{} || a.ptr == end || *a.ptr != ':') break;
        const auto b = std::from_chars(a.ptr + 1, end, d.seconds);
        if (b.ec != std::errc{}) break;
        days.push_back(d);
        p = b.ptr;
        if (p == end || *p != ',') break;
        p++;
    }
    return days;
}

auto FormatDays(std::span<const Day> days) -> std::string {
    std::string out;
    for (const auto& d : days) {
        out += (out.empty() ? "" : ",") + std::to_string(d.number) + ":" + std::to_string(d.seconds);
    }
    return out;
}

} // namespace sphaira::playstats
