// runtime/platform.h on Windows (MinGW-w64 with clang, e.g. MSYS2's CLANG64: pthreads come from winpthreads).
#include "platform.h"

#include <SDL3/SDL.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#include <psapi.h>
#include <shlobj.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>

#include "uiview.h"

extern uint64_t g_frame;  // (runtime/rt.h)

namespace platform {

static std::string utf8(const wchar_t *w) {
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return "";
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
    return s;
}

static std::string slashes(std::string s) {
    for (char &c : s)
        if (c == '\\') c = '/';
    return s;
}

std::string exe_path() {
    wchar_t buf[32768];
    const DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof buf / sizeof buf[0]));
    return n > 0 && n < sizeof buf / sizeof buf[0] ? slashes(utf8(buf)) : "";
}

std::string app_data_dir() {
    // RECOMP_SAVE_DIR: another folder for a packaged game's saves and settings (scripted tests keep theirs in the run's
    // own folder, away from a player's %APPDATA%\3dsrecomp)
    if (const char *d = getenv("RECOMP_SAVE_DIR"); d && *d) return slashes(d);
    wchar_t *path = nullptr;
    std::string out;
    if (SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &path) == S_OK) out = slashes(utf8(path));
    CoTaskMemFree(path);
    return (out.empty() ? std::string(".") : out) + "/3dsrecomp";
}

const char *module_suffix() { return ".dll"; }

void open_folder(const std::string &path) { SDL_OpenURL(("file:///" + path).c_str()); }

std::string device_name() {
    wchar_t name[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
    if (!GetComputerNameW(name, &n) || !name[0]) return "Windows";
    return utf8(name);
}

static wchar_t crash_folder[1024];
static char crash_version[64];

// "PlanetPort.exe+0x1234": the file name alone, as its folder may hold the player's name
static void write_address(FILE *f, DWORD64 pc) {
    HMODULE m = nullptr;
    wchar_t path[1024] = L"?";
    if (pc && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)pc, &m))
        GetModuleFileNameW(m, path, 1024);
    const wchar_t *name = wcsrchr(path, L'\\');
    fprintf(f, "%ls+0x%llx\n", name ? name + 1 : path, (unsigned long long)(m ? pc - (DWORD64)m : pc));
}

static LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    static LONG once;
    if (InterlockedExchange(&once, 1)) return EXCEPTION_CONTINUE_SEARCH;
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t path[1200];
    _snwprintf(path, 1200, L"%ls/crash-%04d%02d%02d-%02d%02d%02d.txt", crash_folder, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    FILE *f = _wfopen(path, L"w");
    if (!f) return EXCEPTION_CONTINUE_SEARCH;
    const EXCEPTION_RECORD &r = *e->ExceptionRecord;
    fprintf(f, "PlanetPort %s, frame %llu\nexception 0x%08lx at ", crash_version, (unsigned long long)g_frame, (unsigned long)r.ExceptionCode);
    write_address(f, (DWORD64)r.ExceptionAddress);
    if (r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2)
        fprintf(f, "%s 0x%llx\n", r.ExceptionInformation[0] == 0 ? "reading" : r.ExceptionInformation[0] == 1 ? "writing" : "running",
                (unsigned long long)r.ExceptionInformation[1]);
    wchar_t *name = nullptr;
    if (SUCCEEDED(GetThreadDescription(GetCurrentThread(), &name)) && name) fprintf(f, "thread %ls\n", name);
    fflush(f);  // (what follows reads a stack that may be damaged)
    CONTEXT c = *e->ContextRecord;
#if defined(__x86_64__)
    for (int i = 0; i < 48 && (c.Rip || !i); i++) {
        write_address(f, c.Rip);
        fflush(f);
        DWORD64 base;
        if (PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &base, nullptr)) {
            void *data;
            DWORD64 frame;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, fn, &c, &data, &frame, nullptr);
        } else {  // a function without a frame, or a call to a wrong address: the return address is on top
            if (IsBadReadPtr((void *)c.Rsp, 8)) break;
            c.Rip = *(DWORD64 *)c.Rsp;
            c.Rsp += 8;
        }
    }
#endif
    fclose(f);
    return EXCEPTION_CONTINUE_SEARCH;
}

void report_crashes(const std::string &folder, const char *version) {
    MultiByteToWideChar(CP_UTF8, 0, folder.c_str(), -1, crash_folder, 1024);
    snprintf(crash_version, sizeof crash_version, "%s", version);
    SetUnhandledExceptionFilter(on_crash);
}

void set_thread_interactive() { SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_HIGH); }

void set_thread_name(const char *name) {
    wchar_t w[64];
    MultiByteToWideChar(CP_UTF8, 0, name, -1, w, 64);
    w[63] = 0;
    SetThreadDescription(GetCurrentThread(), w);
}

// (not measured on Windows yet)
std::string thread_cpu_report(double) { return ""; }

MemoryPeak memory_peak() {
    PROCESS_MEMORY_COUNTERS m{};
    m.cb = sizeof m;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &m, sizeof m)) return {};
    return {m.PeakPagefileUsage, m.PeakWorkingSetSize};
}

// Thread sampling (thread dumps): not on Windows yet. A real one would SuspendThread + GetThreadContext +
// RtlVirtualUnwind; the dumps then show no guest functions, which nothing depends on.
uint64_t thread_handle(pthread_t) { return 0; }

// Not pthread_create: winpthreads commits the whole stack instead of reserving it, 64 MB for every guest thread.
// (Its pthread_exit and thread-local keys work in threads it did not make.)
bool start_thread(void *(*fn)(void *), void *arg, size_t stack, uint64_t *handle) {
    struct Start {
        void *(*fn)(void *);
        void *arg;
    };
    auto *s = new Start{fn, arg};
    const uintptr_t t = _beginthreadex(nullptr, (unsigned)stack, [](void *p) -> unsigned {
        const Start s = *(Start *)p;
        delete (Start *)p;
        s.fn(s.arg);
        return 0;
    }, s, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) {
        delete s;
        return false;
    }
    CloseHandle((HANDLE)t);
    *handle = 0;
    return true;
}
bool is_current_thread(uint64_t) { return false; }
int sample_thread_pcs(uint64_t, uint64_t *, int) { return 0; }

bool can_single_step() { return false; }
void set_single_step(void *, bool) {}
uint64_t fault_pc(void *) { return 0; }

}  // namespace platform

// (iOS only: runtime/uiview.mm)
namespace uiview {
bool keep_filling(SDL_Renderer *) { return false; }
}  // namespace uiview
