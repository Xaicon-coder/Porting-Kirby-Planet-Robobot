// runtime/compat_win32.h's definitions (Windows only; empty elsewhere).
#ifdef _WIN32
#include "compat_win32.h"

#include <fcntl.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// open() and fopen() default to binary, as on POSIX (text mode would turn \r\n into \n inside save data)
static const int binary_files = (_set_fmode(_O_BINARY), 0);

static ssize_t at_offset(int fd, void *buf, size_t n, long long offset, bool write) {
    const HANDLE h = (HANDLE)_get_osfhandle(fd);
    if (h == INVALID_HANDLE_VALUE) return -1;
    OVERLAPPED ov{};
    ov.Offset = (DWORD)(offset & 0xFFFFFFFFull);
    ov.OffsetHigh = (DWORD)((unsigned long long)offset >> 32);
    DWORD done = 0;
    const DWORD want = n > 0x7FFFFFFFu ? 0x7FFFFFFFu : (DWORD)n;
    const BOOL ok = write ? WriteFile(h, buf, want, &done, &ov) : ReadFile(h, buf, want, &done, &ov);
    if (!ok) return GetLastError() == ERROR_HANDLE_EOF ? 0 : -1;
    return (ssize_t)done;
}

static std::wstring wide(const char *s, UINT page) {
    const int n = MultiByteToWideChar(page, 0, s, -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1) MultiByteToWideChar(page, 0, s, -1, w.data(), n);
    return w;
}
// one argument as CommandLineToArgvW and the C library read it back
static void append_quoted(std::wstring &line, const std::wstring &arg) {
    if (!line.empty()) line += L' ';
    line += L'"';
    size_t slashes = 0;
    for (wchar_t c : arg) {
        if (c == L'\\') {
            slashes++;
            continue;
        }
        line.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
        slashes = 0;
        line += c;
    }
    line.append(slashes * 2, L'\\');
    line += L'"';
}
int riavvia_processo(const char *path, char *const argv[]) {
    std::wstring line;
    append_quoted(line, wide(path, CP_UTF8));
    for (int i = 1; argv[0] && argv[i]; i++) append_quoted(line, wide(argv[i], CP_ACP));
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    fflush(nullptr);
    if (!CreateProcessW(wide(path, CP_UTF8).c_str(), line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
        errno = ENOENT;
        return -1;
    }
    _exit(0);
}

ssize_t pread(int fd, void *buf, size_t n, long long offset) { return at_offset(fd, buf, n, offset, false); }
ssize_t pwrite(int fd, const void *buf, size_t n, long long offset) {
    return at_offset(fd, const_cast<void *>(buf), n, offset, true);
}
#endif
