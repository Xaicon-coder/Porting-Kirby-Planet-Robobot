#include "alarm.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>

#include <algorithm>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

struct Alarm::Impl {
    HANDLE rung = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    bool coarse = false;
};

Alarm::Alarm() : d(new Impl) {
    if (!d->timer) {  // (before Windows 10 1803) the system's own tick, brought down to a millisecond
        d->coarse = timeBeginPeriod(1) == TIMERR_NOERROR;
        d->timer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }
}
Alarm::~Alarm() {
    CloseHandle(d->rung);
    CloseHandle(d->timer);
    if (d->coarse) timeEndPeriod(1);
    delete d;
}
void Alarm::wait(uint64_t ns) {
    if (ns == kNever) {
        WaitForSingleObject(d->rung, INFINITE);
        return;
    }
    LARGE_INTEGER due;  // (negative: from now, in units of 100 ns)
    due.QuadPart = -(LONGLONG)std::clamp<uint64_t>(ns / 100, 1, INT64_MAX);
    const HANDLE h[2] = {d->rung, d->timer};
    if (SetWaitableTimer(d->timer, &due, 0, nullptr, nullptr, FALSE)) WaitForMultipleObjects(2, h, FALSE, INFINITE);
    else WaitForSingleObject(d->rung, 1);
}
void Alarm::ring() { SetEvent(d->rung); }

#else
#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <mutex>

struct Alarm::Impl {
    std::mutex m;
    std::condition_variable cv;
    bool rung = false;
};

Alarm::Alarm() : d(new Impl) {}
Alarm::~Alarm() { delete d; }
void Alarm::wait(uint64_t ns) {
    std::unique_lock<std::mutex> lk(d->m);
    if (ns == kNever) d->cv.wait(lk, [&] { return d->rung; });
    else  // (a day at most: the clock's sum with longer times would overflow)
        d->cv.wait_for(lk, std::chrono::nanoseconds(std::min<uint64_t>(ns, 86400ull * 1000000000)), [&] { return d->rung; });
    d->rung = false;
}
void Alarm::ring() {
    {
        std::lock_guard<std::mutex> lk(d->m);
        d->rung = true;
    }
    d->cv.notify_one();
}
#endif
