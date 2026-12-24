#include <xtl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "anylink_time.h"
#include "logger.h"

extern "C" {
    DWORD __stdcall XexGetModuleHandle(LPCSTR moduleName, PHANDLE hand);
    DWORD __stdcall XexGetProcedureAddress(HANDLE hand, DWORD ordinal, PVOID address);
}

namespace {

const DWORD kXNotifyQueueUI = 656; // xam.xex
const long  kMaxLogSize = 256 * 1024;

CRITICAL_SECTION g_lock;
char g_path[260] = "";
char g_pending[8192]; // lines that could not be written yet
int  g_pendingLen = 0;

void WriteLine(const char* level, const char* fmt, va_list args) {
    char line[600];
    int len = _snprintf(line, sizeof(line), "[%s] [%lu] ", level, AnyLink_NowMs());
    const int n = _vsnprintf(line + len, sizeof(line) - len - 2, fmt, args);
    len = n < 0 ? static_cast<int>(sizeof(line)) - 2 : len + n;
    line[len++] = '\r';
    line[len++] = '\n';

    EnterCriticalSection(&g_lock);
    if (g_pendingLen + len <= static_cast<int>(sizeof(g_pending))) {
        memcpy(g_pending + g_pendingLen, line, len);
        g_pendingLen += len;
    }
    FILE* f = g_path[0] ? fopen(g_path, "ab") : NULL;
    if (f) {
        fwrite(g_pending, 1, g_pendingLen, f);
        fclose(f);
        g_pendingLen = 0;
    }
    LeaveCriticalSection(&g_lock);
}

} // namespace

void LogInitEarly() {
    InitializeCriticalSection(&g_lock);
}

void LogInit(const char* appsDir) {
    EnterCriticalSection(&g_lock);
    _snprintf(g_path, sizeof(g_path) - 1, "%s\\AnyLink360.log", appsDir);
    WIN32_FILE_ATTRIBUTE_DATA info;
    if (GetFileAttributesExA(g_path, GetFileExInfoStandard, &info) &&
        static_cast<long>(info.nFileSizeLow) > kMaxLogSize) {
        char old[270];
        _snprintf(old, sizeof(old), "%s.old", g_path);
        DeleteFileA(old);
        MoveFileA(g_path, old);
    }
    LeaveCriticalSection(&g_lock);
}

void LogInfo(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    WriteLine("INFO", fmt, args);
    va_end(args);
}

void LogError(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    WriteLine("ERROR", fmt, args);
    va_end(args);
}

void ShowConsoleNotification(const wchar_t* message) {
    typedef void (*XNotifyQueueUI_t)(DWORD type, DWORD user, DWORD priority, LPCWSTR text, ULONGLONG param);
    // XAM reads the text later, so it must outlive this call.
    static wchar_t s_texts[8][128];
    static volatile LONG s_next = 0;
    __try {
        HANDLE xam = NULL;
        XNotifyQueueUI_t notify = NULL;
        if (XexGetModuleHandle("xam.xex", &xam) != 0 ||
            XexGetProcedureAddress(xam, kXNotifyQueueUI, &notify) != 0 || !notify) return;
        wchar_t* text = s_texts[InterlockedIncrement(&s_next) & 7];
        wcsncpy(text, message, 127);
        text[127] = L'\0';
        notify(14, 0xFFu, 2, text, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}
