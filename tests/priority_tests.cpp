#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <thread>

int main() {
    const DWORD previous_class = GetPriorityClass(GetCurrentProcess());
    const int previous_thread = GetThreadPriority(GetCurrentThread());
    if (!SetPriorityClass(GetCurrentProcess(), REALTIME_PRIORITY_CLASS)) return 1;
    if (!SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL)) return 2;
    if (GetPriorityClass(GetCurrentProcess()) != REALTIME_PRIORITY_CLASS) return 3;
    if (GetThreadPriority(GetCurrentThread()) != THREAD_PRIORITY_TIME_CRITICAL) return 4;

    std::atomic<int> worker_result{0};
    std::thread worker([&worker_result]() {
        if (!SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL))
            worker_result.store(5);
        else if (GetThreadPriority(GetCurrentThread()) != THREAD_PRIORITY_TIME_CRITICAL)
            worker_result.store(6);
    });
    worker.join();
    const int result = worker_result.load();

    if (previous_thread != THREAD_PRIORITY_ERROR_RETURN)
        SetThreadPriority(GetCurrentThread(), previous_thread);
    if (previous_class != 0)
        SetPriorityClass(GetCurrentProcess(), previous_class);
    return result;
}
