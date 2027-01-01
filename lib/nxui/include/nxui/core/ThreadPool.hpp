#pragma once
// ThreadPool — lightweight, reusable worker pool.
//
// Usage:
//     nxui::ThreadPool pool(2);                       // 2 workers
//     auto fut = pool.submit([]{ heavyWork(); });     // returns std::future<void>
//     // ... poll with fut.wait_for(0s) or block with fut.get() ...
//
// The pool shuts down cleanly in its destructor (waits for in-flight tasks).
#include <atomic>
#include <functional>
#include <future>
#include <deque>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <vector>
#include <cstddef>
#include <stdexcept>
#ifdef __SWITCH__
#include <switch.h>
#endif

namespace nxui {

/// Move the calling thread off core 0. On the Switch every new thread starts on
/// the process's default core (0, the render thread's) at a lower priority, so
/// workers only ran in the gaps between frames while cores 1 and 2 sat idle.
/// (From HomeNX.)
inline void moveToWorkerCores() {
#ifdef __SWITCH__
    // Preferred core 1 or 2, either allowed; ignore failure (keeps core 0).
    static std::atomic<int> next{0};
    const int core = 1 + (next.fetch_add(1) & 1);
    svcSetThreadCoreMask(CUR_THREAD_HANDLE, core, (1u << 1) | (1u << 2));
#endif
}

class ThreadPool {
public:
    /// Create a pool with `numWorkers` threads.
    explicit ThreadPool(std::size_t numWorkers = 2) {
        m_workers.reserve(numWorkers);
        for (std::size_t i = 0; i < numWorkers; ++i) {
            m_workers.emplace_back([this]() { workerLoop(); });
        }
    }

    ~ThreadPool() {
        shutdown();
    }

    // Stops accepting work, drains already accepted tasks (the quiet ones not yet
    // begun are dropped), then joins every worker. Safe to call more than once.
    // Owners should call this before destroying any object captured by a task.
    void shutdown() {
        std::deque<std::function<void()>> dropped; // destroyed with the lock open
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_stop && m_workers.empty())
                return;
            m_stop = true;
            dropped.swap(m_quiet);
        }
        m_cv.notify_all();
        for (auto& w : m_workers)
            if (w.joinable()) w.join();
        m_workers.clear();
    }

    bool acceptingTasks() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return !m_stop;
    }

    // Non-copyable, non-movable.
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    /// Submit a task. Returns a future that resolves when the task completes.
    /// `urgent` runs it before the tasks already waiting.
    std::future<void> submit(std::function<void()> task, bool urgent = false) {
        auto promise = std::make_shared<std::promise<void>>();
        auto future  = promise->get_future();

        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_stop) {
                promise->set_exception(std::make_exception_ptr(
                    std::runtime_error("ThreadPool is shutting down")));
                return future;
            }
            auto job = [t = std::move(task), p = std::move(promise)]() {
                try {
                    t();
                    p->set_value();
                } catch (...) {
                    p->set_exception(std::current_exception());
                }
            };
            if (urgent)
                m_queue.push_front(std::move(job));
            else
                m_queue.push_back(std::move(job));
        }
        m_cv.notify_one();
        return future;
    }

    /// Housekeeping nobody is waiting for: behind everything else and one at a
    /// time, so that what is asked for always finds a worker.
    void submitQuiet(std::function<void()> task) {
        {
            std::lock_guard<std::mutex> lk(m_mutex);
            if (m_stop) return;
            m_quiet.push_back(std::move(task));
        }
        m_cv.notify_one();
    }

private:
    void workerLoop() {
        moveToWorkerCores();
        for (;;) {
            std::function<void()> task;
            bool quiet = false;
            {
                std::unique_lock<std::mutex> lk(m_mutex);
                m_cv.wait(lk, [this]() {
                    return m_stop || !m_queue.empty() || (!m_quietRuns && !m_quiet.empty());
                });
                if (m_stop && m_queue.empty()) return;
                quiet = m_queue.empty();
                auto& from = quiet ? m_quiet : m_queue;
                task = std::move(from.front());
                from.pop_front();
                if (quiet) m_quietRuns = true;
            }
            if (!quiet) {
                task();
                continue;
            }
            try { task(); } catch (...) {}
            task = nullptr;
            {
                std::lock_guard<std::mutex> lk(m_mutex);
                m_quietRuns = false;
            }
            m_cv.notify_one(); // the next one of them
        }
    }

    std::vector<std::thread>            m_workers;
    std::deque<std::function<void()>>   m_queue;
    std::deque<std::function<void()>>   m_quiet;
    bool                                m_quietRuns = false;
    mutable std::mutex                  m_mutex;
    std::condition_variable             m_cv;
    bool                                m_stop = false;
};

} // namespace nxui
