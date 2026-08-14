#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace core {

// Small worker pool used for portal/DLNA requests so the render loop never
// blocks. Work runs on a background thread and the continuation is delivered on
// the render thread from `drain()`.
class TaskRunner {
public:
    ~TaskRunner();

    void start(size_t workers = 2);
    void stop();

    void post(std::function<void()> work);
    // Runs `work` on a worker, then `then` on the render thread.
    void post(std::function<void()> work, std::function<void()> then);
    // Executes queued continuations; call once per frame.
    void drain();
    size_t pending() const { return pending_.load(); }
    bool busy() const { return pending_.load() > 0; }

private:
    void worker();

    std::vector<std::thread> threads_;
    std::atomic<bool> running_{false};
    std::atomic<size_t> pending_{0};

    std::mutex mutex_;
    std::condition_variable condition_;
    std::deque<std::function<void()>> queue_;

    std::mutex completionMutex_;
    std::deque<std::function<void()>> completions_;
};

}  // namespace core
