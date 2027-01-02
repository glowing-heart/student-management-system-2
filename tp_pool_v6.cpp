#include "并发线程池.h"

ThreadPool::ThreadPool(size_t numThreads) {
    if (numThreads < 2) numThreads = 2;
    if (numThreads > 64) numThreads = 64;
    for (size_t i = 0; i < numThreads; ++i) {
        workers_.emplace_back(&ThreadPool::workerLoop, this);
    }
}

ThreadPool::~ThreadPool() {
    shutdown();
}

bool ThreadPool::submit(std::function<void()> task) {
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (stopping_) return false;
        tasks_.push(std::move(task));
    }
    cv_.notify_one();
    return true;
}

void ThreadPool::shutdown() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        if (stopping_) return;
        stopping_ = true;
    }
    cv_.notify_all();
    for (auto& t : workers_) {
        if (t.joinable()) t.join();
    }
}

size_t ThreadPool::pendingTasks() const {
    std::lock_guard<std::mutex> lk(mu_);
    return tasks_.size();
}

void ThreadPool::workerLoop() {
    while (true) {
        std::function<void()> job;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [this]() { return stopping_ || !tasks_.empty(); });
            if (stopping_ && tasks_.empty()) return;
            job = std::move(tasks_.front());
            tasks_.pop();
        }
        try {
            job();
        } catch (...) {
        }
    }
}
