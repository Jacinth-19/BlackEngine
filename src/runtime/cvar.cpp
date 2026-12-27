// Batch FH: console variables + remote console (see cvar.h).
#include "runtime/cvar.h"
#include "runtime/world.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <queue>
#include <thread>
#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
namespace blk {
namespace {
struct Entry { int type = 0; long long iv = 0; double fv = 0; bool bv = false; std::string sv; std::string desc; };
std::map<std::string, Entry>& reg() { static std::map<std::string, Entry> r; return r; }
bool& loadedF() { static bool b = false; return b; }
std::string fmtVal(const Entry& e) {
    char buf[96];
    switch (e.type) {
        case 0: snprintf(buf, sizeof buf, "%lld", e.iv); return buf;
        case 1: snprintf(buf, sizeof buf, "%g", e.fv); return buf;
        case 2: return e.bv ? "1" : "0";
        default: return e.sv;
    }
}
Entry& ensure(const char* name) {
    auto& r = reg();
    auto it = r.find(name);
    if (it != r.end()) return it->second;
    Entry e; e.type = 3; e.sv = "";
    r[name] = e;
    return r[name];
}
bool applyStr(Entry& e, const std::string& v) {
    try {
        if (e.type == 0) { e.iv = std::stoll(v); return true; }
        if (e.type == 1) { e.fv = std::stod(v); return true; }
        if (e.type == 2) { e.bv = (v == "1" || v == "true" || v == "yes" || v == "on"); return true; }
        e.sv = v; return true;
    } catch (...) { return false; }
}
void builtins() {
    static bool done = false; if (done) return; done = true;
    cvarRegister("dev.overlay", false, "On-device debug overlay (FPS/frame stats)");
    cvarRegister("dev.remoteConsole", false, "Remote console on 127.0.0.1:7777 (localhost dev only)");
    cvarRegister("dev.debugDraw", true, "Show debug.draw* shapes");
    cvarRegister("perf.showFps", false, "Show FPS in the overlay");
    cvarRegister("game.timeScale", 1.f, "World simulation time scale (applied in World::update)");
    cvarLoad();
}
} // namespace

void cvarRegister(const char* name, int def, const char* desc) { builtins(); auto& e = ensure(name); if (e.type == 3 && e.sv.empty()) { e.type = 0; e.iv = def; e.desc = desc; } }
void cvarRegister(const char* name, float def, const char* desc) { builtins(); auto& e = ensure(name); if (e.type == 3 && e.sv.empty()) { e.type = 1; e.fv = def; e.desc = desc; } }
void cvarRegister(const char* name, bool def, const char* desc) { builtins(); auto& e = ensure(name); if (e.type == 3 && e.sv.empty()) { e.type = 2; e.bv = def; e.desc = desc; } }
void cvarRegister(const char* name, const char* def, const char* desc) { builtins(); auto& e = ensure(name); if (e.type == 3 && e.sv.empty()) { e.sv = def; e.desc = desc; } }
int cvarGetInt(const char* name, int def) { builtins(); auto it = reg().find(name); return it == reg().end() ? def : (int)it->second.iv; }
float cvarGetFloat(const char* name, float def) { builtins(); auto it = reg().find(name); return it == reg().end() ? def : (float)it->second.fv; }
bool cvarGetBool(const char* name, bool def) { builtins(); auto it = reg().find(name); return it == reg().end() ? def : it->second.bv; }
std::string cvarGetString(const char* name, const char* def) { builtins(); auto it = reg().find(name); return it == reg().end() ? def : it->second.sv; }
bool cvarSet(const char* name, const std::string& value) {
    builtins();
    auto it = reg().find(name);
    if (it == reg().end()) return false;
    if (!applyStr(it->second, value)) return false;
    if (loadedF()) cvarSave();
    return true;
}
std::vector<CvarInfo> cvarList() {
    builtins();
    std::vector<CvarInfo> out;
    for (auto& [n, e] : reg()) out.push_back({n, e.desc, fmtVal(e), e.type});
    return out;
}
void cvarSave() {
    json j = json::object();
    for (auto& [n, e] : reg()) j[n] = fmtVal(e);
    writeText("settings/cvars.json", j.dump(2));
}
void cvarLoad() {
    builtins();
    std::string txt = readText("settings/cvars.json");
    if (!txt.empty()) try {
        json j = json::parse(txt);
        if (j.is_object()) for (auto& [k, v] : j.items()) { auto it = reg().find(k); if (it != reg().end() && v.is_string()) applyStr(it->second, v.get<std::string>()); }
    } catch (...) {}
    loadedF() = true;
}

// ---- remote console: localhost TCP, commands executed on the main thread ----
namespace {
std::atomic<bool> gRunning{false};
std::thread gThread;
std::mutex gMutex;
std::queue<std::string> gCmds, gReplies;
bool& remoteOn() { static bool b = false; return b; }
#if defined(_WIN32)
using sock_t = SOCKET; constexpr sock_t BAD_SOCK = INVALID_SOCKET;
#else
using sock_t = int; constexpr sock_t BAD_SOCK = -1;
#endif
void sockClose(sock_t s) { if (s != BAD_SOCK) {
#if defined(_WIN32)
    closesocket(s);
#else
    ::close(s);
#endif
} }
void serverLoop() {
    gRunning = true;
#if defined(_WIN32)
    WSADATA wsa; WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    sock_t srv = BAD_SOCK;
    sockaddr_in addr{};
    addr.sin_family = AF_INET; addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); addr.sin_port = htons(7777);
    srv = ::socket(AF_INET, SOCK_STREAM, 0);
    if (srv != BAD_SOCK) {
        int one = 1;
#if !defined(_WIN32)
        setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#endif
        if (::bind(srv, (sockaddr*)&addr, sizeof(addr)) != 0) { sockClose(srv); srv = BAD_SOCK; }
        else listen(srv, 4);
    }
    if (srv != BAD_SOCK) {
#if !defined(_WIN32)
        timeval tv{0, 200000}; setsockopt(srv, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
        while (gRunning) {
            sock_t cli = ::accept(srv, nullptr, nullptr);
            if (cli == BAD_SOCK) continue;
            std::string line;
            char buf[1024];
            bool open = true;
            while (open && gRunning) {
                int n = ::recv(cli, buf, sizeof(buf), 0);
                if (n <= 0) break;
                line.append(buf, (size_t)n);
                size_t nl;
                while ((nl = line.find('\n')) != std::string::npos) {
                    std::string cmd = line.substr(0, nl);
                    line.erase(0, nl + 1);
                    if (!cmd.empty() && cmd.back() == '\r') cmd.pop_back();
                    { std::lock_guard<std::mutex> lk(gMutex); gCmds.push(cmd); }
                    // wait briefly for the main thread to answer
                    for (int i = 0; i < 40 && gRunning; i++) {
                        std::string rep;
                        { std::lock_guard<std::mutex> lk(gMutex); if (!gReplies.empty()) { rep = gReplies.front(); gReplies.pop(); } }
                        if (!rep.empty()) { ::send(cli, rep.c_str(), (int)rep.size(), 0); break; }
                        std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    }
                }
            }
            sockClose(cli);
        }
        sockClose(srv);
    }
#if defined(_WIN32)
    WSACleanup();
#endif
    gRunning = false;
}
std::string execCmd(const std::string& cmd) {
    if (cmd == "ping") return "pong\n";
    if (cmd.rfind("cvar get ", 0) == 0) {
        std::string n = cmd.substr(9);
        auto it = reg().find(n);
        return it == reg().end() ? "unknown cvar\n" : (n + " = " + fmtVal(it->second) + "\n");
    }
    if (cmd.rfind("cvar set ", 0) == 0) {
        std::string rest = cmd.substr(9);
        auto sp = rest.find(' ');
        if (sp == std::string::npos) return "usage: cvar set <name> <value>\n";
        std::string n = rest.substr(0, sp), v = rest.substr(sp + 1);
        return cvarSet(n.c_str(), v) ? ("ok " + n + " = " + v + "\n") : "set failed\n";
    }
    if (cmd.rfind("cvar list", 0) == 0) {
        std::string out;
        for (auto& [n, e] : reg()) out += n + " = " + fmtVal(e) + "\n";
        return out.empty() ? "(no cvars)\n" : out;
    }
    if (cmd.rfind("lua ", 0) == 0 || cmd.rfind("lua=", 0) == 0) {
        std::string code = cmd.substr(4);
        std::string out;
        return fhLuaEval(code, out) ? ("ok " + out + "\n") : ("error " + out + "\n");
    }
    if (cmd == "quit") return "bye\n";
    return "unknown command (ping | cvar get/set/list | lua <expr>)\n";
}
} // namespace

bool cvarRemoteActive() { return remoteOn(); }
void cvarTick(float) {
    builtins();
    bool want = cvarGetBool("dev.remoteConsole", false);
    if (want && !remoteOn()) {
        remoteOn() = true;
        if (gThread.joinable()) gThread.join();
        gThread = std::thread(serverLoop);
        LOGI("[cvar] remote console listening on 127.0.0.1:7777");
    } else if (!want && remoteOn()) {
        remoteOn() = false;
        gRunning = false;
        if (gThread.joinable()) gThread.join();
        LOGI("[cvar] remote console stopped");
    }
    std::queue<std::string> cmds;
    { std::lock_guard<std::mutex> lk(gMutex); cmds.swap(gCmds); }
    while (!cmds.empty()) {
        std::string rep = execCmd(cmds.front()); cmds.pop();
        std::lock_guard<std::mutex> lk(gMutex);
        gReplies.push(rep);
    }
    // game.timeScale applied by World::update via simScale hookup in cvar consumers
}
} // namespace blk
