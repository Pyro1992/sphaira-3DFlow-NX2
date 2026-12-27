#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// How often and how long homebrew is played. A program replaces sphaira while it
// runs, so its time is worked out at the next start of sphaira, from the
// console's own log: time on the HOME menu or asleep does not count.
namespace sphaira::playstats {

struct Event {
    enum class Type { Launch, Exit, InFocus, OutOfFocus, Sleep, Awake, Off };
    Type type{};
    std::int64_t time{};
};

struct Span {
    std::int64_t from{};
    std::int64_t to{};
};

struct Day {
    int number{}; // of the local day, see DayNumber().
    int seconds{};
};

inline constexpr std::size_t MAX_DAYS = 14;

struct Stats {
    std::int64_t launches{};
    std::int64_t seconds{};
    std::int64_t last{};    // seconds of the last session.
    std::int64_t longest{};
    std::int64_t first{};   // when it was started for the first time.
    std::vector<Day> days{}; // the last ones it was played on.
};

// when the program that started at `start` was really in front. relaunch: the
// application restarts itself right at the start, which does not end it.
auto Played(std::span<const Event> events, std::int64_t start, std::int64_t now, bool relaunch) -> std::vector<Span>;
// adds a session. utc_offset: seconds from utc to the local time.
void Add(Stats& stats, std::span<const Span> spans, std::int64_t utc_offset);
auto DayNumber(std::int64_t time, std::int64_t utc_offset) -> int;
auto ParseDays(std::string_view text) -> std::vector<Day>;
auto FormatDays(std::span<const Day> days) -> std::string;

// on the console:
// notes that this nro is being started.
void OnLaunch(const std::string& nro_path);
// at sphaira's start: takes over the session that has ended since.
void Settle();
auto UtcOffset() -> std::int64_t;

} // namespace sphaira::playstats
