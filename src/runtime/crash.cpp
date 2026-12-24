// Black Engine - crash reporting (see crash.h).
#include "runtime/crash.h"
#include "core/core.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <algorithm>
#if defined(__linux__) || defined(__APPLE__)
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#if !defined(__ANDROID__)
#include <execinfo.h>
#else
#include <unwind.h>
#endif
#endif
namespace fs = std::filesystem;
namespace blk {
namespace {
// Fixed-size context slots so the signal path can read them without locks.
constexpr int MAXCTX = 8;
char gKeys[MAXCTX][64] = {};
char gVals[MAXCTX][256] = {};
char gApp[128] = "BlackEngine";
std::atomic<bool> gInCrash{false};
std::chrono::steady_clock::time_point gStart;
std::string dirOf() {
    std::string d = vfs().writeDir.empty() ? std::string(".") : vfs().writeDir;
    return d + "/crashes";
}
void putLine(char* dst, size_t cap, const char* src) { snprintf(dst, cap, "%s", src ? src : ""); }
std::string stamp() {
    auto t = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(t);
    char buf[64];
    std::strftime(buf, sizeof buf, "%Y%m%d-%H%M%S", std::localtime(&tt));
    return buf;
}
} // namespace
void crashSetContext(const std::string& key, const std::string& value) {
    for (int i = 0; i < MAXCTX; i++) if (!gKeys[i][0] || !strcmp(gKeys[i], key.c_str())) { putLine(gKeys[i], sizeof gKeys[i], key.c_str()); putLine(gVals[i], sizeof gVals[i], value.c_str()); return; }
}
std::string crashDir() { return dirOf(); }
static void pruneOldReports() {
    std::error_code ec;
    std::vector<fs::path> files;
    for (auto& e : fs::directory_iterator(dirOf(), ec)) if (e.path().extension() == ".txt") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    while (files.size() > 20) { fs::remove(files.front(), ec); files.erase(files.begin()); }
}
#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__APPLE__)
static int collectBacktrace(void** out, int max) { return backtrace(out, max); }
#elif defined(__ANDROID__)
namespace {
_Unwind_Reason_Code unwindCb(_Unwind_Context* ctx, void* arg) {
    auto* v = (std::pair<void**, int>*)arg;
    if (v->second < 64) v->first[v->second++] = (void*)_Unwind_GetIP(ctx);
    return _URC_END_OF_STACK;
}
}
static int collectBacktrace(void** out, int max) {
    std::pair<void**, int> v{out, 0};
    _Unwind_Backtrace(unwindCb, &v);
    return std::min(v.second, max);
}
#else
static int collectBacktrace(void** out, int max) { (void)out; (void)max; return 0; }
#endif
bool crashWriteReport(const char* reason) {
    std::error_code ec;
    fs::create_directories(dirOf(), ec);
    std::string path = dirOf() + "/crash-" + stamp() + ".txt";
    std::ofstream f(path);
    if (!f) return false;
    double up = std::chrono::duration<double>(std::chrono::steady_clock::now() - gStart).count();
    f << "Black Engine crash report\napp: " << gApp << "\nreason: " << (reason ? reason : "?")
      << "\ntime: " << stamp() << "\nuptime: " << up << " s\n";
    for (int i = 0; i < MAXCTX; i++) if (gKeys[i][0]) f << "context " << gKeys[i] << ": " << gVals[i] << "\n";
#if defined(__linux__) || defined(__APPLE__)
    {
        void* bt[64];
        int n = collectBacktrace(bt, 64);
        f << "backtrace (" << n << " frames):\n";
#if !defined(__ANDROID__)
        char** syms = n > 0 ? backtrace_symbols(bt, n) : nullptr;
        if (syms) { for (int i = 0; i < n; i++) f << "  " << syms[i] << "\n"; free(syms); }
        else
#endif
        for (int i = 0; i < n; i++) f << "  " << bt[i] << "\n";
    }
#endif
    f << "note: editor autosave (<level>.autosave), if any, is preserved next to the level file.\n";
    f.close();
    LOGE("[crash] report written to %s", path.c_str());
    pruneOldReports();
    return true;
}
#if defined(__linux__) || defined(__APPLE__)
namespace {
void headerLine(int fd, const char* s) { (void)!write(fd, s, strlen(s)); }
void onSignal(int sig, siginfo_t* info, void* uctx) {
    bool expected = false;
    if (!gInCrash.compare_exchange_strong(expected, true)) _exit(128 + sig);
    std::error_code ec;
    fs::create_directories(dirOf(), ec);
    char path[1024];
    snprintf(path, sizeof path, "%s/crash-%s.txt", dirOf().c_str(), stamp().c_str());
    int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        char head[1024];
        const char* sname = sig == SIGSEGV ? "SIGSEGV" : sig == SIGABRT ? "SIGABRT" : sig == SIGBUS ? "SIGBUS" : sig == SIGILL ? "SIGILL" : sig == SIGFPE ? "SIGFPE" : "?";
        snprintf(head, sizeof head, "Black Engine crash report\napp: %s\nreason: signal %s (%d)\nfault address: %p\ntime: %s\n", gApp, sname, sig, info ? info->si_addr : nullptr, stamp().c_str());
        headerLine(fd, head);
        for (int i = 0; i < MAXCTX; i++) if (gKeys[i][0]) { snprintf(head, sizeof head, "context %s: %s\n", gKeys[i], gVals[i]); headerLine(fd, head); }
#if defined(__x86_64__) && defined(__linux__)
        if (uctx) { auto* r = &((ucontext_t*)uctx)->uc_mcontext.gregs; snprintf(head, sizeof head, "rip: %016llx rsp: %016llx rbp: %016llx\n", (long long)(*r)[REG_RIP], (long long)(*r)[REG_RSP], (long long)(*r)[REG_RBP]); headerLine(fd, head); }
#elif defined(__aarch64__) && defined(__linux__)
        if (uctx) { auto* r = &((ucontext_t*)uctx)->uc_mcontext; snprintf(head, sizeof head, "pc: %016llx sp: %016llx fp: %016llx lr: %016llx\n", (long long)r->pc, (long long)r->sp, (long long)r->regs[29], (long long)r->regs[30]); headerLine(fd, head); }
#endif
        void* bt[64];
        int n = collectBacktrace(bt, 64);
        headerLine(fd, "backtrace:\n");
#if !defined(__ANDROID__)
        backtrace_symbols_fd(bt, n, fd);
#else
        for (int i = 0; i < n; i++) { snprintf(head, sizeof head, "  %p\n", bt[i]); headerLine(fd, head); }
#endif
        headerLine(fd, "note: editor autosave (<level>.autosave), if any, is preserved next to the level file.\n");
        ::close(fd);
    }
    _exit(128 + sig);
}
}
void crashInit(const std::string& appName) {
    putLine(gApp, sizeof gApp, appName.c_str());
    gStart = std::chrono::steady_clock::now();
    std::error_code ec;
    fs::create_directories(dirOf(), ec);
    pruneOldReports();
    struct sigaction sa {};
    sa.sa_sigaction = onSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_SIGINFO | SA_RESETHAND;
    for (int s : {SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE}) sigaction(s, &sa, nullptr);
    LOGI("[crash] reporting to %s", dirOf().c_str());
}
#elif defined(_WIN32)
#include <windows.h>
#ifndef EXCEPTION_EXECUTE_HANDLED
#define EXCEPTION_EXECUTE_HANDLED 1
#endif
namespace {
LONG WINAPI onException(EXCEPTION_POINTERS* ep) {
    bool expected = false;
    if (!gInCrash.compare_exchange_strong(expected, true)) return EXCEPTION_EXECUTE_HANDLED;
    std::error_code ec;
    fs::create_directories(dirOf(), ec);
    char path[1024];
    snprintf(path, sizeof path, "%s/crash-%s.txt", dirOf().c_str(), stamp().c_str());
    FILE* f = fopen(path, "wb");
    if (f) {
        fprintf(f, "Black Engine crash report\napp: %s\nreason: windows exception 0x%08lX at %p\ntime: %s\n",
                gApp, (unsigned long)ep->ExceptionRecord->ExceptionCode, ep->ExceptionRecord->ExceptionAddress, stamp().c_str());
        for (int i = 0; i < MAXCTX; i++) if (gKeys[i][0]) fprintf(f, "context %s: %s\n", gKeys[i], gVals[i]);
        void* bt[64];
        USHORT n = RtlCaptureStackBackTrace(0, 64, bt, nullptr);
        fprintf(f, "backtrace (%u frames):\n", n);
        for (USHORT i = 0; i < n; i++) fprintf(f, "  %p\n", bt[i]);
        fclose(f);
    }
    return EXCEPTION_EXECUTE_HANDLED;
}
}
void crashInit(const std::string& appName) {
    putLine(gApp, sizeof gApp, appName.c_str());
    gStart = std::chrono::steady_clock::now();
    std::error_code ec;
    fs::create_directories(dirOf(), ec);
    pruneOldReports();
    SetUnhandledExceptionFilter(onException);
    LOGI("[crash] reporting to %s", dirOf().c_str());
}
#else
void crashInit(const std::string& appName) { putLine(gApp, sizeof gApp, appName.c_str()); gStart = std::chrono::steady_clock::now(); }
#endif
}
