#include "ThreadPool.hpp"

namespace vault::jobs {

ThreadPool::ThreadPool(std::size_t workerCount) {
    for (std::size_t index = 0; index < workerCount; ++index) {
        workers_.emplace_back([this]() { workerLoop(); });
    }
}

ThreadPool::~ThreadPool() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    taskAvailable_.notify_all();

    for (std::thread& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void ThreadPool::submit(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        tasks_.push(std::move(task));
        ++pendingTasks_;
    }
    taskAvailable_.notify_one();
}

void ThreadPool::waitAll() {
    std::unique_lock<std::mutex> lock(mutex_);
    idle_.wait(lock, [this]() { return pendingTasks_ == 0; });
}

void ThreadPool::workerLoop() {
    while (true) {
        std::function<void()> task;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            taskAvailable_.wait(lock, [this]() { return stop_ || !tasks_.empty(); });
            if (tasks_.empty()) {
                if (stop_) {
                    return;
                }
                continue;
            }
            task = std::move(tasks_.front());
            tasks_.pop();
        }

        task();

        {
            std::lock_guard<std::mutex> lock(mutex_);
            --pendingTasks_;
            if (pendingTasks_ == 0) {
                idle_.notify_all();
            }
        }
    }
}

} // namespace vault::jobs
