#include "Mtp.hpp"
#include "core/DebugLog.hpp"
#include "core/SwitifyClient.hpp"

#include <cstdio>
#include <switch.h>
#include <sys/stat.h>

namespace switchu::usb {
namespace {

constexpr const char* kEnableFlag = "sdmc:/config/SwitchU/mtp_enable";
constexpr std::uint64_t kProgramId = 0x01000000000008FEULL;
constexpr const char* kRunning = "swumtp"; // projects/mtp/src/main.cpp

bool becomes(bool running, int tenths) {
    for (; switify::serviceRegistered(kRunning) != running; --tenths) {
        if (tenths <= 0) return false;
        svcSleepThread(100'000'000);
    }
    return true;
}

} // namespace

Link link() {
    if (!switify::serviceRegistered(kRunning)) return Link::Off;
    if (switify::serviceRegistered("swumtp2")) return Link::Moving;
    return switify::serviceRegistered("swumtp1") ? Link::Connected : Link::Waiting;
}

bool start() {
    FILE* flag = std::fopen(kEnableFlag, "wb");
    if (!flag) return false;
    std::fclose(flag);
    // One that was ending may still hold the port: the launch waits its turn.
    Result rc = 0;
    for (int i = 0; i < 2; ++i) {
        rc = switify::launchProgram(kProgramId);
        if (becomes(true, 10)) {
            DebugLog::log("[usb] on rc=0x%X", static_cast<unsigned>(rc));
            return true;
        }
    }
    std::remove(kEnableFlag);
    DebugLog::log("[usb] did not start rc=0x%X", static_cast<unsigned>(rc));
    return false;
}

bool installed() {
    struct stat info{};
    return stat("sdmc:/atmosphere/contents/01000000000008FE/exefs.nsp", &info) == 0;
}

bool stop() {
    std::remove(kEnableFlag);
    const bool ended = becomes(false, 30);
    DebugLog::log("[usb] off ended=%d", ended ? 1 : 0);
    return ended;
}

} // namespace switchu::usb
