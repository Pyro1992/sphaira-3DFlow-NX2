#include "playstats.hpp"

#include "app.hpp"
#include "log.hpp"
#include "minIni.h"
#include "platform.hpp"

#include <switch.h>
#include <ctime>

namespace sphaira::playstats {
namespace {

// the program that was started last.
constexpr const char* SESSION = "session";
// without the console's log only a session of a likely length is believed.
constexpr s64 MAX_UNKNOWN = 4 * 60 * 60;

auto Now() -> s64 {
    u64 time{};
    return R_SUCCEEDED(timeGetCurrentTime(TimeType_UserSystemClock, &time)) ? s64(time) : 0;
}

auto GetRange(s32& first, s32& last) -> bool {
    s32 total{};
    return R_SUCCEEDED(pdmqryGetAvailablePlayEventRange(&total, &first, &last)) && total > 0;
}

// what happened to our application from the entry `from` on.
auto ReadEvents(s32 from, std::vector<Event>& out) -> bool {
    // held only for the call: the console has few sessions of it.
    if (R_FAILED(pdmqryInitialize())) {
        return false;
    }
    bool ok{};
    s32 first{}, last{};
    if (GetRange(first, last)) {
        ok = true;
        const auto type = appletGetAppletType();
        const bool application = type == AppletType_Application || type == AppletType_SystemApplication;
        std::vector<PdmPlayEvent> events(64);
        for (auto index = std::max(from, first); index <= last;) {
            s32 count{};
            if (R_FAILED(pdmqryQueryPlayEvent(index, events.data(), events.size(), &count))) {
                ok = false;
                break;
            }
            if (count <= 0) {
                break;
            }
            for (s32 i = 0; i < count; i++) {
                const auto& e = events[i];
                const auto time = s64(e.timestamp_user);
                if (e.play_event_type == PdmPlayEventType_Applet) {
                    const auto& a = e.event_data.applet;
                    if (a.applet_id != (application ? AppletId_application : AppletId_LibraryAppletPhotoViewer)) {
                        continue;
                    }
                    switch (a.event_type) {
                        case PdmAppletEventType_Launch: out.push_back({Event::Type::Launch, time}); break;
                        case PdmAppletEventType_InFocus: out.push_back({Event::Type::InFocus, time}); break;
                        case PdmAppletEventType_OutOfFocus:
                        case PdmAppletEventType_OutOfFocus4: out.push_back({Event::Type::OutOfFocus, time}); break;
                        default: out.push_back({Event::Type::Exit, time}); break;
                    }
                } else if (e.play_event_type == PdmPlayEventType_PowerStateChange) {
                    switch (e.event_data.power_state_change.value) {
                        case 1: case 5: out.push_back({Event::Type::Off, time}); break;
                        case 2: out.push_back({Event::Type::Sleep, time}); break;
                        case 3: out.push_back({Event::Type::Awake, time}); break;
                    }
                }
            }
            index += count;
        }
    }
    pdmqryExit();
    return ok;
}

} // namespace

auto UtcOffset() -> std::int64_t {
    const time_t now = std::time(nullptr);
    struct tm local{}, utc{};
    localtime_r(&now, &local);
    gmtime_r(&now, &utc);
    s64 days = local.tm_yday - utc.tm_yday;
    if (local.tm_year != utc.tm_year) {
        days = local.tm_year > utc.tm_year ? 1 : -1;
    }
    return days * 86400 + (local.tm_hour - utc.tm_hour) * 3600 + (local.tm_min - utc.tm_min) * 60;
}

void OnLaunch(const std::string& path) {
    const auto now = Now();
    const auto file = App::PLAYLOG_PATH;
    ini_putl(path.c_str(), "launches", ini_getl(path.c_str(), "launches", 0, file) + 1, file);
    if (!ini_getl(path.c_str(), "first", 0, file)) {
        ini_putl(path.c_str(), "first", now, file);
    }

    s32 first{}, last{-1};
    if (R_SUCCEEDED(pdmqryInitialize())) {
        if (!GetRange(first, last)) {
            last = -1;
        }
        pdmqryExit();
    }
    ini_puts(SESSION, "path", path.c_str(), file);
    ini_putl(SESSION, "index", last, file);
    ini_putl(SESSION, "start", now, file);
}

void Settle() {
    const auto file = App::PLAYLOG_PATH;
    const auto start = s64(ini_getl(SESSION, "start", 0, file));
    if (start <= 0) {
        return;
    }
    char path[FS_MAX_PATH]{};
    ini_gets(SESSION, "path", "", path, sizeof(path), file);
    const auto index = ini_getl(SESSION, "index", -1, file);
    // first of all, so that it is never counted twice.
    ini_putl(SESSION, "start", 0, file);

    const auto now = Now();
    if (!path[0] || now <= start) {
        return;
    }

    std::vector<Event> events;
    std::vector<Span> spans;
    if (index >= 0 && ReadEvents(s32(index) + 1, events)) {
        spans = Played(events, start, now, platform::SupportsForwarders);
    } else if (now - start <= MAX_UNKNOWN) {
        spans.push_back({start, now});
    }

    Stats s;
    char days[512]{};
    s.seconds = ini_getl(path, "playtime", 0, file);
    s.longest = ini_getl(path, "longest", 0, file);
    ini_gets(path, "days", "", days, sizeof(days), file);
    s.days = ParseDays(days);
    Add(s, spans, UtcOffset());
    log_write("[STATS] %s: %ld seconds, %zu events\n", path, long(s.last), events.size());

    ini_putl(path, "playtime", s.seconds, file);
    ini_putl(path, "longest", s.longest, file);
    ini_putl(path, "last_session", s.last, file);
    ini_puts(path, "days", FormatDays(s.days).c_str(), file);
}

} // namespace sphaira::playstats
