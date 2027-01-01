// The quiet lane: one at a time, behind the rest, and dropped when the pool closes.
#include "nxui/core/ThreadPool.hpp"
#include <cassert>
#include <chrono>

using namespace std::chrono_literals;

int main() {
    std::atomic<int> running{0}, most{0}, done{0};
    {
        nxui::ThreadPool pool(3);
        for (int i = 0; i < 6; ++i)
            pool.submitQuiet([&] {
                const int now = ++running;
                if (now > most) most = now;
                std::this_thread::sleep_for(20ms);
                --running;
                ++done;
            });
        // With six of them waiting, what is asked for does not.
        const auto asked = std::chrono::steady_clock::now();
        pool.submit([] {}).get();
        assert(std::chrono::steady_clock::now() - asked < 60ms && done < 6);
        while (done < 6) std::this_thread::sleep_for(1ms);
        assert(most == 1);

        // One that throws does not close the lane.
        pool.submitQuiet([] { throw 1; });
        pool.submitQuiet([&] { ++done; });
        for (int i = 0; i < 1000 && done < 7; ++i) std::this_thread::sleep_for(1ms);
        assert(done == 7);

        // Closing: what was accepted is finished, the quiet ones not begun are not.
        std::atomic<bool> begun{false};
        pool.submitQuiet([&] { begun = true; std::this_thread::sleep_for(30ms); ++done; });
        pool.submitQuiet([&] { done += 100; });
        while (!begun) std::this_thread::sleep_for(1ms);
        auto last = pool.submit([&] { ++done; });
        pool.shutdown();
        last.get();
        assert(done == 9);
        pool.submitQuiet([&] { done += 100; });
    }
    assert(done == 9);
}
