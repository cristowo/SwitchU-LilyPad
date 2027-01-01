/*
 * SwitchU-MTP: the SD card on a computer, over USB. An Atmosphère sysmodule of
 * its own (GPLv2, via Atmosphère's haze): it is not linked into the menu.
 *
 * HOME starts it when "USB connection" is turned on, so it takes no memory
 * otherwise, and writes sdmc:/config/SwitchU/mtp_enable. Without that file it
 * gives the USB port back and ends.
 *
 * What it is doing, it says with service names that nobody opens: asking sm
 * whether one exists costs the menu no session and no read of a busy card.
 *   swumtp   it is running      swumtp1  a computer has it
 *   swumtp2  files are moving
 */

#include <haze.hpp>
#include <haze/transfer_status.hpp>

#include <atomic>
#include <switch.h>
#include <sys/stat.h>

namespace {

constexpr const char* kEnableFlag = "sdmc:/config/SwitchU/mtp_enable";
constexpr u64 kPoll = 250'000'000ULL;
constexpr int kMovingPolls = 8; // 2 s: between one file and the next it is still moving

class StopConsumer : public haze::EventConsumer {
public:
    haze::EventReactor* reactor = nullptr;
    void ProcessEvent() override {
        if (reactor)
            reactor->SetResult(haze::ResultStopRequested());
    }
};

haze::PtpObjectHeap g_heap;
haze::EventReactor g_reactor;
haze::PtpResponder g_responder;
StopConsumer g_stop;
UEvent g_stop_event{};
Thread g_thread{};
std::atomic<bool> g_serving{false};
std::atomic<bool> g_ended{false}; // it stopped, or could not start

bool wanted() {
    struct stat info{};
    return stat(kEnableFlag, &info) == 0;
}

class Sign {
public:
    explicit Sign(const char* name) : m_name(smEncodeName(name)) {}
    void show(bool on) {
        if (on == m_on) return;
        if (on && R_FAILED(smRegisterService(&m_port, m_name, false, 1))) return;
        if (!on) {
            smUnregisterService(m_name);
            svcCloseHandle(m_port);
        }
        m_on = on;
    }

private:
    SmServiceName m_name;
    Handle m_port = INVALID_HANDLE;
    bool m_on = false;
};

void serve(void*) {
    if (R_SUCCEEDED(haze::LoadDeviceProperties())) {
        if (R_SUCCEEDED(g_responder.Initialize(&g_reactor, &g_heap))) {
            g_stop.reactor = &g_reactor;
            if (g_reactor.AddConsumer(&g_stop, waiterForUEvent(&g_stop_event))) {
                g_serving = true;
                (void)g_responder.LoopProcess();
                g_serving = false;
                g_reactor.RemoveConsumer(&g_stop);
            }
        }
        g_responder.Finalize();
    }
    g_ended = true;
}

} // namespace

extern "C" {

// The default takes every free byte of the pool that Spotify and YouTube use
// too. A fixed heap is accounted for when it is launched: without room the
// launch fails, and HOME says so.
void __libnx_initheap() {
    alignas(4096) static char heap[5 * 1024 * 1024]; // haze's list of files: 2 x 2 MiB
    extern char* fake_heap_start;
    extern char* fake_heap_end;
    fake_heap_start = heap;
    fake_heap_end = heap + sizeof(heap);
}

void __appInit() {
    Result rc = smInitialize();
    if (R_FAILED(rc))
        diagAbortWithResult(rc);

    // haze asks for it: without it, it would speak to USB as before 5.0.0.
    if (R_SUCCEEDED(setsysInitialize())) {
        SetSysFirmwareVersion version{};
        if (R_SUCCEEDED(setsysGetFirmwareVersion(&version)))
            hosversionSet(MAKEHOSVERSION(version.major, version.minor, version.micro));
        setsysExit();
    }

    rc = fsInitialize();
    if (R_FAILED(rc))
        diagAbortWithResult(rc);

    rc = fsdevMountSdmc();
    if (R_FAILED(rc))
        diagAbortWithResult(rc);
}

void __appExit() {
    fsdevUnmountAll();
    fsExit();
    smExit();
}

} // extern "C"

int main(int, char**) {
    if (!wanted())
        return 0;

    ueventCreate(&g_stop_event, false);
    g_reactor.SetResult(haze::ResultSuccess());
    if (R_FAILED(threadCreate(&g_thread, serve, nullptr, nullptr, 0x10000, 0x2E, -2)))
        return 0;
    if (R_FAILED(threadStart(&g_thread))) {
        threadClose(&g_thread);
        return 0;
    }

    Sign running{"swumtp"}, connected{"swumtp1"}, moving{"swumtp2"};
    u64 lastBytes = 0;
    int movingLeft = 0;
    while (!g_ended && wanted()) {
        UsbState usb = UsbState_Detached;
        const bool linked = g_serving && R_SUCCEEDED(usbDsGetState(&usb)) && usb == UsbState_Configured;
        const auto& status = haze::GetTransferStatus();
        const u64 bytes = status.bytes.load();
        if (bytes != lastBytes || status.op.load() != haze::TransferOp_None)
            movingLeft = kMovingPolls;
        else if (movingLeft > 0)
            --movingLeft;
        lastBytes = bytes;
        running.show(g_serving);
        connected.show(linked);
        moving.show(linked && movingLeft > 0);
        svcSleepThread(kPoll);
    }

    ueventSignal(&g_stop_event);
    threadWaitForExit(&g_thread);
    threadClose(&g_thread);
    moving.show(false);
    connected.show(false);
    running.show(false);
    return 0;
}
