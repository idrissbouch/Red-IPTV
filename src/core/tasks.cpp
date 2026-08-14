#include "core/tasks.h"

#include <chrono>

namespace core {

TaskRunner::~TaskRunner() { stop(); }

void TaskRunner::start(size_t workers) {
    if (running_.exchange(true)) return;
    for (size_t i = 0; i < workers; ++i) {
        threads_.emplace_back([this] { worker(); });
    }
}

void TaskRunner::stop() {
    if (!running_.exchange(false)) return;
    condition_.notify_all();
    for (std::thread& thread : threads_) {
        if (thread.joinable()) thread.join();
    }
    threads_.clear();
}

void TaskRunner::post(std::function<void()> work) { post(std::move(work), nullptr); }

void TaskRunner::post(std::function<void()> work, std::function<void()> then) {
    if (!work) return;
    ++pending_;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        queue_.push_back([this, work = std::move(work), then = std::move(then)]() mutable {
            work();
            if (then) {
                std::lock_guard<std::mutex> completionLock(completionMutex_);
                completions_.push_back(std::move(then));
            }
        });
    }
    condition_.notify_one();
}

void TaskRunner::worker() {
    while (running_.load()) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            condition_.wait_for(lock, std::chrono::milliseconds(150),
                                [this] { return !queue_.empty() || !running_.load(); });
            if (!running_.load() && queue_.empty()) return;
            if (queue_.empty()) continue;
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        job();
        --pending_;
    }
}

void TaskRunner::drain() {
    std::deque<std::function<void()>> ready;
    {
        std::lock_guard<std::mutex> lock(completionMutex_);
        ready.swap(completions_);
    }
    for (std::function<void()>& completion : ready) completion();
}

}  // namespace core
