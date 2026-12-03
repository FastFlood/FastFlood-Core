#ifndef PERIODICTASK_H
#define PERIODICTASK_H

#include <iostream>
#include <functional>
#include <chrono>
#include <thread>
#include <mutex>
#include <condition_variable>

class PeriodicTask {
public:
    // Constructor takes the task and the interval between calls.
    PeriodicTask(std::function<bool(void)> task, std::chrono::milliseconds interval)
        : task_(std::move(task)), interval_(interval), stopFlag_(false)
    {
        worker_ = std::thread(&PeriodicTask::run, this);
    }

    // Destructor stops the background thread.
    ~PeriodicTask() {
        stop();
        if (worker_.joinable())
            worker_.join();
    }

    // Allows manual stop of the periodic execution.
    void stop() {
        {
            std::lock_guard<std::mutex> lock(mtx_);
            stopFlag_ = true;
        }
        cv_.notify_all();
    }

private:
    void run() {
        while (true) {
            // Wait for the interval, or until stopFlag_ becomes true.
            std::unique_lock<std::mutex> lock(mtx_);
            if (cv_.wait_for(lock, interval_, [this](){ return stopFlag_; }))
                break; // Stop was signaled.
            lock.unlock();

            // Call the task. If it returns false, exit the loop.
            if (!task_())
                break;
        }
    }

    std::function<bool(void)> task_;
    std::chrono::milliseconds interval_;
    std::thread worker_;
    std::mutex mtx_;
    std::condition_variable cv_;
    bool stopFlag_;
};


#endif // PERIODICTASK_H
