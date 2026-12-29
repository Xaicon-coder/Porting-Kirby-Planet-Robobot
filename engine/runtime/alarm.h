// A thread's wait for a time, that another thread can end early: the kernel's timeouts (kernel.cpp) are often a tenth
// of a millisecond away, thousands of times a second. On Windows a condition variable's timed wait counts whole
// milliseconds and returns at once below one, so the thread waiting for them kept a whole CPU core busy.
#pragma once
#include <cstdint>

class Alarm {
public:
    static constexpr uint64_t kNever = UINT64_MAX;
    Alarm();
    ~Alarm();
    Alarm(const Alarm &) = delete;
    Alarm &operator=(const Alarm &) = delete;
    // (one thread) until `ns` have passed or ring(); a ring() since the last wait ends this one at once. Windows wakes
    // a thread up to about half a millisecond late
    void wait(uint64_t ns);
    void ring();  // (any thread)

private:
    struct Impl;
    Impl *d;
};
