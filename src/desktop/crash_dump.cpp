#include "crash_dump.h"

#include <cstdlib>
#include <cstdio>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dbghelp.h>
#include <cwchar>
#include <csignal>
#include <exception>
#include <crtdbg.h>

#pragma comment(lib, "Dbghelp.lib")

namespace DesktopCrashDump {
namespace {

LONG volatile g_dumping = 0;

void buildDumpPath(wchar_t* path, size_t count) {
    wchar_t dir[MAX_PATH] = L".";
    DWORD len = GetModuleFileNameW(nullptr, dir, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        for (DWORD i = len; i > 0; --i) {
            if (dir[i - 1] == L'\\' || dir[i - 1] == L'/') {
                dir[i - 1] = L'\0';
                break;
            }
        }
    }
    SYSTEMTIME t;
    GetLocalTime(&t);
    swprintf(path, count, L"%ls\\learnWordsByBing-%04u%02u%02u-%02u%02u%02u-%lu.dmp", dir,
             t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
             static_cast<unsigned long>(GetCurrentProcessId()));
}

void writeDump(EXCEPTION_POINTERS* exception) {
    if (InterlockedCompareExchange(&g_dumping, 1, 0) != 0) {
        return;
    }
    wchar_t path[MAX_PATH];
    buildDumpPath(path, MAX_PATH);

    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    MINIDUMP_EXCEPTION_INFORMATION info;
    info.ThreadId = GetCurrentThreadId();
    info.ExceptionPointers = exception;
    info.ClientPointers = FALSE;
    MINIDUMP_EXCEPTION_INFORMATION* infoPtr = exception != nullptr ? &info : nullptr;
    MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                      static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory |
                                                 MiniDumpScanMemory |
                                                 MiniDumpWithThreadInfo),
                      infoPtr, nullptr, nullptr);
    FlushFileBuffers(file);
    CloseHandle(file);
    fwprintf(stderr, L"Crash dump written: %ls\n", path);
    fflush(stderr);
}

LONG WINAPI onUnhandledException(EXCEPTION_POINTERS* exception) {
    writeDump(exception);
    return EXCEPTION_EXECUTE_HANDLER;
}

LONG WINAPI onVectoredException(EXCEPTION_POINTERS* exception) {
    // 仅在致命异常时提前落盘；普通 C++/SEH 异常仍交给正常流程。
    if (exception == nullptr || exception->ExceptionRecord == nullptr) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const DWORD code = exception->ExceptionRecord->ExceptionCode;
    switch (code) {
        case EXCEPTION_ACCESS_VIOLATION:
        case EXCEPTION_STACK_OVERFLOW:
        case EXCEPTION_ILLEGAL_INSTRUCTION:
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
        case EXCEPTION_INT_OVERFLOW:
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        case EXCEPTION_DATATYPE_MISALIGNMENT:
        case EXCEPTION_IN_PAGE_ERROR:
        case 0xC0000374:  // STATUS_HEAP_CORRUPTION
        case 0xC0000409:  // STATUS_STACK_BUFFER_OVERRUN / fast fail
            writeDump(exception);
            break;
        default:
            break;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

void onTerminate() {
    writeDump(nullptr);
    std::_Exit(3);
}

void onPureCall() {
    writeDump(nullptr);
    std::_Exit(3);
}

void onInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t) {
    writeDump(nullptr);
    std::_Exit(3);
}

void onSignal(int) {
    writeDump(nullptr);
    std::_Exit(3);
}

}  // namespace

void install() {
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX |
                 SEM_NOOPENFILEERRORBOX);
    AddVectoredExceptionHandler(1, onVectoredException);
    SetUnhandledExceptionFilter(onUnhandledException);
    std::set_terminate(onTerminate);
    _set_purecall_handler(onPureCall);
    _set_invalid_parameter_handler(onInvalidParameter);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::signal(SIGABRT, onSignal);
}

}  // namespace DesktopCrashDump

#elif defined(__linux__)
#include <sys/resource.h>
#include <signal.h>
#include <unistd.h>
#include <cstring>

namespace DesktopCrashDump {
namespace {

void onSignal(int sig) {
    std::fprintf(stderr, "learnWordsByBing crashed (signal %d). Core dump enabled.\n", sig);
    std::signal(sig, SIG_DFL);
    ::raise(sig);
}

}  // namespace

void install() {
    struct rlimit limit;
    limit.rlim_cur = RLIM_INFINITY;
    limit.rlim_max = RLIM_INFINITY;
    if (setrlimit(RLIMIT_CORE, &limit) != 0) {
        std::perror("setrlimit(RLIMIT_CORE)");
    }
    const int signals[] = {SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS};
    for (int sig : signals) {
        std::signal(sig, onSignal);
    }
}

}  // namespace DesktopCrashDump

#else

namespace DesktopCrashDump {
void install() {}
}  // namespace DesktopCrashDump

#endif
