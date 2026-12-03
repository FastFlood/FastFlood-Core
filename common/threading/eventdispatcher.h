#ifndef EVENTDISPATCHER_H
#define EVENTDISPATCHER_H

#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <atomic>
#include <chrono>

class EventDispatcher {
public:
    EventDispatcher()
        : stopFlag(false)
    {
        // Start the worker thread
        workerThread = std::thread(&EventDispatcher::workerLoop, this);
        // Start the timer thread for delayed and recurring events
        timerThread = std::thread(&EventDispatcher::timerLoop, this);
    }

    ~EventDispatcher() {
        // Signal the worker thread to stop and join
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            stopFlag = true;
            condVar.notify_all();
        }
        if (workerThread.joinable()) {
            workerThread.join();
        }
        // Signal the timer thread to stop and join
        {
            std::unique_lock<std::mutex> lock(timedTasksMutex);
            stopFlag = true;
            timedCondVar.notify_all();
        }
        if (timerThread.joinable()) {
            timerThread.join();
        }
    }

    // Dispatch a background task with a completion callback.
    // The backgroundTask lambda is executed in the worker thread.
    // After the backgroundTask finishes, the completionTask lambda is executed.
    // If runCompletionOnMainThread is true, completionTask is enqueued for the main thread,
    // otherwise it is executed immediately on the worker thread.
    template <typename F, typename G>
    void DispatchEvent(F backgroundTask, G completionTask, bool runCompletionOnMainThread = true) {
        auto task = [this, backgroundTask, completionTask, runCompletionOnMainThread]() {
            // Execute the background work
            backgroundTask();

            if (runCompletionOnMainThread) {
                // Enqueue the completion lambda to be run in the main thread
                std::unique_lock<std::mutex> lock(mainQueueMutex);
                mainThreadTasks.push(completionTask);
            } else {
                // Execute the completion lambda immediately on this worker thread
                completionTask();
            }
        };

        {
            // Enqueue the composed task to the worker thread queue
            std::unique_lock<std::mutex> lock(queueMutex);
            workerTasks.push(task);
        }
        condVar.notify_one();
    }

    // Dispatch an event after a certain delay (in seconds).
    // The backgroundTask and completionTask work just like in DispatchEvent,
    // but the event is scheduled to run after the delay.
    template <typename F, typename G>
    void DispatchEventAfter(double delaySeconds, F backgroundTask, G completionTask, bool runCompletionOnMainThread = true) {
        auto task = [this, backgroundTask, completionTask, runCompletionOnMainThread]() {
            backgroundTask();
            if (runCompletionOnMainThread) {
                std::unique_lock<std::mutex> lock(mainQueueMutex);
                mainThreadTasks.push(completionTask);
            } else {
                completionTask();
            }
        };
        TimedTask timedTask;
        timedTask.scheduledTime = std::chrono::steady_clock::now() +
            std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(delaySeconds));
        timedTask.task = task;
        timedTask.recurring = false;
        timedTask.interval = delaySeconds; // not used for one-shot tasks
        {
            std::unique_lock<std::mutex> lock(timedTasksMutex);
            timedTasks.push(timedTask);
        }
        timedCondVar.notify_one();
    }

    // Dispatch a recurring event at equal time intervals (in seconds).
    // The recurringTask lambda is executed each time; if it returns false, the recurring dispatch stops.
    // Each invocation is scheduled via the timer thread.
    template <typename F>
    void DispatchRecurringEvent(double intervalSeconds, F recurringTask) {
        // Wrap the recurring task so that after execution its return value is checked.
        auto wrapper = [this, intervalSeconds, recurringTask]() {
            bool shouldContinue = recurringTask();
            if (shouldContinue) {
                // Reschedule the recurring event
                DispatchRecurringEvent(intervalSeconds, recurringTask);
            }
        };
        TimedTask timedTask;
        timedTask.scheduledTime = std::chrono::steady_clock::now() +
            std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(intervalSeconds));
        timedTask.task = wrapper;
        timedTask.recurring = false; // Recurring is handled by re-scheduling in the lambda
        timedTask.interval = intervalSeconds;
        {
            std::unique_lock<std::mutex> lock(timedTasksMutex);
            timedTasks.push(timedTask);
        }
        timedCondVar.notify_one();
    }

    // Call this from your main application loop.
    // It will process and run any completion tasks that were queued for the main thread.
    void UpdateEvents() {
        std::queue<std::function<void()>> localQueue;
        {
            std::unique_lock<std::mutex> lock(mainQueueMutex);
            std::swap(localQueue, mainThreadTasks);
        }
        while (!localQueue.empty()) {
            localQueue.front()();
            localQueue.pop();
        }
    }

private:
    // Main loop of the worker thread. It waits for tasks and executes them.
    void workerLoop() {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(queueMutex);
                condVar.wait(lock, [this]() { return stopFlag || !workerTasks.empty(); });
                if (stopFlag && workerTasks.empty())
                    break;
                task = workerTasks.front();
                workerTasks.pop();
            }
            if (task)
                task();
        }
    }

    // Timer thread loop for handling delayed and recurring tasks.
    void timerLoop() {
        while (true) {
            std::unique_lock<std::mutex> lock(timedTasksMutex);
            if (stopFlag && timedTasks.empty())
                break;
            if (timedTasks.empty()) {
                timedCondVar.wait(lock);
                continue;
            }
            auto now = std::chrono::steady_clock::now();
            auto nextTaskTime = timedTasks.top().scheduledTime;
            if (now >= nextTaskTime) {
                TimedTask timedTask = timedTasks.top();
                timedTasks.pop();
                lock.unlock();
                // Enqueue the timed task into the worker thread queue
                {
                    std::unique_lock<std::mutex> wlock(queueMutex);
                    workerTasks.push(timedTask.task);
                }
                condVar.notify_one();
            } else {
                timedCondVar.wait_until(lock, nextTaskTime);
            }
        }
    }

    // Structure for timed tasks
    struct TimedTask {
        std::chrono::steady_clock::time_point scheduledTime;
        std::function<void()> task;
        bool recurring;
        double interval;
    };

    // Comparator for the priority queue (min-heap based on scheduledTime)
    struct TimedTaskCompare {
        bool operator()(const TimedTask& a, const TimedTask& b) {
            return a.scheduledTime > b.scheduledTime;
        }
    };

    std::queue<std::function<void()>> workerTasks; // Tasks for the worker thread
    std::queue<std::function<void()>> mainThreadTasks; // Callbacks to be executed on the main thread

    std::mutex queueMutex;         // Protects workerTasks
    std::mutex mainQueueMutex;     // Protects mainThreadTasks
    std::condition_variable condVar;
    std::atomic<bool> stopFlag;    // Signals worker thread and timer thread to exit
    std::thread workerThread;

    // Timer-related members
    std::priority_queue<TimedTask, std::vector<TimedTask>, TimedTaskCompare> timedTasks;
    std::mutex timedTasksMutex;
    std::condition_variable timedCondVar;
    std::thread timerThread;
};

inline EventDispatcher * g_EventDispatcher = nullptr;

inline EventDispatcher * GetEventDispatcher()
{
    return g_EventDispatcher;
}
#endif // EVENTDISPATCHER_H
