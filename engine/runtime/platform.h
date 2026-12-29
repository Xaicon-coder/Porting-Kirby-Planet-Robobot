// What differs between the host systems, behind one interface: runtime/platform_apple.mm (macOS, iOS) and
// runtime/platform_posix.cpp (Linux and other POSIX systems). New system-specific code goes here, not into the
// portable files.
// Still POSIX outside this layer, for a Windows port to take over: the guest address space (mmap in core.cpp, mprotect
// in watch.cpp), host threads (pthreads in kernel.cpp), files and folders (unistd/fcntl/dirent in services/fs.cpp,
// cloud.cpp, settings.cpp, gsp.cpp's dumps), loadable code (dlopen/dladdr in core.cpp, main.cpp, kernel.cpp), signals
// (watch.cpp), restarting the process (execv in frontend.cpp) and realpath (core.cpp).
#pragma once
#if defined(__has_include)
#if __has_include(<TargetConditionals.h>)
#include <TargetConditionals.h>
#endif
#endif
#ifndef TARGET_OS_IOS
#define TARGET_OS_IOS 0
#endif
#ifndef TARGET_OS_IPHONE
#define TARGET_OS_IPHONE 0
#endif
#ifndef TARGET_OS_OSX
#define TARGET_OS_OSX 0
#endif

// phones and tablets (iOS, Android): touch controls, full screen, one process that cannot restart itself and no
// compiler to recompile missing code with
#if TARGET_OS_IOS || defined(__ANDROID__)
#define HOST_MOBILE 1
#else
#define HOST_MOBILE 0
#endif

#include <pthread.h>

#include <cstdint>
#include <cstdlib>
#include <string>

namespace platform {
// started from RecompLauncher (recomplauncher.json), which has its own window, settings page and updates
inline bool other_launcher() {
    const char *v = getenv("RECOMPLAUNCHER");
    return v && *v && std::string(v) != "0";
}
// the running executable's path ("" if unknown)
std::string exe_path();
#if defined(__ANDROID__)
// the app's own folder on shared storage (Android/data/<package>/files) becomes the working folder; for tests, the
// NAME=value lines of its ambiente.txt go into the environment
void android_start();
#endif
// where an app bundle's saves go: ~/Library/Application Support/3dsrecomp (Apple),
// $XDG_DATA_HOME/3dsrecomp, by default ~/.local/share/3dsrecomp (elsewhere)
std::string app_data_dir();
// file name suffix of loadable code: game modules of a multi-game app, lazily recompiled code
const char *module_suffix();
// shows a folder in the system's file manager
void open_folder(const std::string &path);
// this device's name, as the user knows it (cloud saves name devices with it)
std::string device_name();
// from now on a crash leaves crash-<date>.txt in `folder` (UTF-8): `version`, the exception and the stack as module +
// offset, without paths or names of the player's computer (Windows; elsewhere the system's own reports do)
void report_crashes(const std::string &folder, const char *version);
// the calling thread serves the player directly (GPU commands, input, audio): scheduled ahead of others
void set_thread_interactive();
// names the calling thread for debuggers, profilers and top (at most 15 characters are kept)
void set_thread_name(const char *name);
// CPU time each named thread used since the last call, in ms per second of span_s, busiest first ("gx 312,
// guest-00100000 508, ..."; threads sharing a name are added up, idle ones left out; "" where not supported)
std::string thread_cpu_report(double span_s);
// The most memory this process has had, in bytes: committed (what counts against the PC's RAM plus page file, touched
// or not; 0 where not known) and in RAM
struct MemoryPeak {
    uint64_t committed, ram;
};
MemoryPeak memory_peak();
// Starts a detached thread, which may end with pthread_exit, with room for `stack` bytes of stack: only what it uses of
// them takes memory. *handle becomes its thread_handle.
bool start_thread(void *(*fn)(void *), void *arg, size_t stack, uint64_t *handle);
// Sampling another thread's stack (thread dumps show the guest functions a thread is in): a handle for the thread
// (0: none), whether it is the calling one, and the return addresses on its stack, innermost first (pc first)
uint64_t thread_handle(pthread_t t);
bool is_current_thread(uint64_t handle);
int sample_thread_pcs(uint64_t handle, uint64_t *pcs, int max);
// the program counter of a signal's ucontext_t (SIGSEGV handlers)
uint64_t fault_pc(void *ucontext);
// single-stepping the interrupted thread from a signal handler (the trap flag: SIGTRAP after one instruction), where
// the host has it (RECOMP_WATCH's exact write log)
bool can_single_step();
void set_single_step(void *ucontext, bool on);
}  // namespace platform
