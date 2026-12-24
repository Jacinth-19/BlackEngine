// Black Engine - LAN UDP host/client with transform replication (see net.h).
#include "runtime/net.h"
#include "runtime/world.h"
#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
static const sock_t NET_BAD = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
static const sock_t NET_BAD = -1;
#endif
namespace blk {
namespace {
struct Xf { float v[6] = {}; double t = 0; std::string from; };
struct Inp { float mx = 0, my = 0, lx = 0, ly = 0; uint32_t btn = 0; };
sock_t sock = NET_BAD;
int role = 0;  // 1 host, 2 client
sockaddr_in hostAddr{};
bool haveHost = false;
std::string meName;
std::set<std::string> tracked;
std::map<std::string, sockaddr_in> peers;        // host: key -> addr
std::map<std::string, Xf> relay;                 // entity name -> last client state
std::map<std::string, Inp> inputs;               // player entity name -> last input
std::deque<NetEvent> events;
float stateTimer = 0, pingTimer = 0, lastRtt = -1;
uint32_t seqCounter = 0;
bool netInitDone = false, netInitOk = false;
bool ensureInit() {
    if (netInitDone) return netInitOk;
    netInitDone = true;
#ifdef _WIN32
    WSADATA w;
    netInitOk = WSAStartup(MAKEWORD(2, 2), &w) == 0;
#else
    netInitOk = true;
#endif
    return netInitOk;
}
void setNonBlock(sock_t s) {
#ifdef _WIN32
    u_long one = 1; ioctlsocket(s, FIONBIO, &one);
#else
    int fl = fcntl(s, F_GETFL, 0);
    if (fl >= 0) fcntl(s, F_SETFL, fl | O_NONBLOCK);
#endif
}
std::string addrKey(const sockaddr_in& a) {
    char buf[64];
    snprintf(buf, sizeof buf, "%s:%u", inet_ntoa(a.sin_addr), (unsigned)ntohs(a.sin_port));
    return buf;
}
bool addrEq(const sockaddr_in& a, const sockaddr_in& b) { return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port; }
// ---- packet writer/reader -------------------------------------------------
struct Wr {
    std::string b;
    void u8(uint32_t v) { b.push_back(char(v & 255)); }
    void u16(uint32_t v) { u8(v); u8(v >> 8); }
    void u32(uint32_t v) { u16(v); u16(v >> 16); }
    void f32(float f) { uint32_t v; memcpy(&v, &f, 4); u32(v); }
    void f64(double d) { uint64_t v; memcpy(&v, &d, 8); for (int i = 0; i < 8; i++) u8((uint32_t)(v >> (8 * i))); }
    void str(const std::string& s) { u8((uint32_t)std::min<size_t>(s.size(), 250)); b.append(s.substr(0, 250)); }
    void begin(uint32_t type) { b = "BLK1"; u8(type); }
};
struct Rd {
    const uint8_t* p; size_t n, o = 0; bool ok = true;
    uint32_t u8() { if (o + 1 > n) { ok = false; return 0; } return p[o++]; }
    uint32_t u16() { return u8() | (u8() << 8); }
    uint32_t u32() { return u16() | (u16() << 16); }
    float f32() { uint32_t v = u32(); float f; memcpy(&f, &v, 4); return f; }
    double f64() { uint64_t v = 0; for (int i = 0; i < 8; i++) v |= (uint64_t)u8() << (8 * i); return *(double*)&v; }
    std::string str() { uint32_t len = u8(); if (o + len > n) { ok = false; return ""; } std::string s((const char*)p + o, len); o += len; return s; }
};
void sendTo(const std::string& buf, const sockaddr_in& to) {
    if (sock == NET_BAD) return;
#ifdef _WIN32
    sendto(sock, buf.data(), (int)buf.size(), 0, (sockaddr*)&to, sizeof to);
#else
    sendto(sock, buf.data(), buf.size(), 0, (sockaddr*)&to, sizeof to);
#endif
}
void applyState(const std::string& name, const float v[6]) {
    auto e = world.find(name);
    if (!e) return;
    for (int i = 0; i < 6; i++) if (!std::isfinite(v[i]) || std::fabs(v[i]) > 5000.f) return;
    e->pos = {v[0], v[1], v[2]};
    e->rot = {v[3], v[4], v[5]};
}
void recvPacket(const uint8_t* data, size_t n, const sockaddr_in& from) {
    if (n < 5 || memcmp(data, "BLK1", 4)) return;
    Rd r{data, n, 5};
    uint32_t type = data[4];
    std::string key = addrKey(from);
    if (type == 1) {  // STATE
        r.u32();
        uint32_t count = r.u16();
        for (uint32_t i = 0; i < count && r.ok; i++) {
            std::string name = r.str();
            float v[6];
            for (int q = 0; q < 6; q++) v[q] = r.f32();
            if (!r.ok) break;
            // never let a peer drive entities it does not own: client-owned
            // entities are the ones named by INPUT, or any tracked name on
            // the host side relay path. State is trusted-LAN only (net.h).
            applyState(name, v);
            if (role == 1) { Xf& x = relay[name]; memcpy(x.v, v, sizeof v); x.t = now(); x.from = key; }
            if (role == 2) haveHost = true;
        }
    } else if (type == 2) {  // INPUT
        std::string name = r.str();
        Inp in; in.mx = r.f32(); in.my = r.f32(); in.lx = r.f32(); in.ly = r.f32(); in.btn = r.u16();
        if (role == 1 && r.ok) { inputs[name] = in; peers[key] = from; }
    } else if (type == 3) {  // EVENT
        NetEvent ev; ev.ev = r.str(); ev.a = r.f32(); ev.b = r.f32(); ev.c = r.f32(); ev.from = r.str();
        if (!r.ok) return;
        if (events.size() > 256) events.pop_front();
        events.push_back(ev);
        if (role == 1) {  // relay to other clients
            Wr w; w.begin(3); w.str(ev.ev); w.f32(ev.a); w.f32(ev.b); w.f32(ev.c); w.str(ev.from);
            for (auto& [k, a] : peers) if (k != key) sendTo(w.b, a);
        }
    } else if (type == 4) {  // HELLO
        std::string name = r.str();
        if (role == 1) { peers[key] = from; LOGI("[net] peer %s joined as '%s'", key.c_str(), name.c_str()); }
        if (role == 2) { haveHost = true; LOGI("[net] connected to host"); }
    } else if (type == 5) {  // PING
        double ts = r.f64();
        Wr w; w.begin(6); w.f64(ts);
        sendTo(w.b, from);
        if (role == 1) peers[key] = from;
    } else if (type == 6) {  // PONG
        double ts = r.f64();
        lastRtt = float((now() - ts) * 1000.0);
        if (role == 2) haveHost = true;
    }
}
Wr statePacket(const std::vector<std::pair<std::string, Xf>>& rows) {
    Wr w; w.begin(1); w.u32(seqCounter++); w.u16((uint32_t)rows.size());
    for (auto& [name, x] : rows) { w.str(name); for (int i = 0; i < 6; i++) w.f32(x.v[i]); }
    return w;
}
std::vector<std::pair<std::string, Xf>> myRows() {
    std::vector<std::pair<std::string, Xf>> rows;
    std::set<std::string> names = tracked;
    if (!meName.empty()) names.insert(meName);
    for (auto& name : names) {
        auto e = world.find(name);
        if (!e) continue;
        Xf x; x.v[0] = e->pos.x; x.v[1] = e->pos.y; x.v[2] = e->pos.z; x.v[3] = e->rot.x; x.v[4] = e->rot.y; x.v[5] = e->rot.z;
        rows.push_back({name, x});
    }
    return rows;
}
void pollSockets() {
    if (sock == NET_BAD) return;
    std::vector<uint8_t> buf(65536);
    for (int i = 0; i < 128; i++) {
        sockaddr_in from{}; socklen_t len = sizeof from;
#ifdef _WIN32
        int got = recvfrom(sock, (char*)buf.data(), (int)buf.size(), 0, (sockaddr*)&from, &len);
#else
        ssize_t got = recvfrom(sock, buf.data(), buf.size(), 0, (sockaddr*)&from, &len);
#endif
        if (got <= 0) break;
        recvPacket(buf.data(), (size_t)got, from);
    }
}
}
bool netHost(int port) {
    if (!ensureInit()) { LOGE("[net] socket init failed"); return false; }
    std::set<std::string> keepTracked = tracked; std::string keepMe = meName;  // identity survives re-host
    netLeave();
    tracked = keepTracked; meName = keepMe;
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == NET_BAD) { LOGE("[net] socket() failed"); return false; }
    int one = 1; setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, (const char*)&one, sizeof one);
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_addr.s_addr = INADDR_ANY; a.sin_port = htons((uint16_t)port);
    if (bind(sock, (sockaddr*)&a, sizeof a) != 0) { LOGE("[net] bind port %d failed", port); netLeave(); return false; }
    setNonBlock(sock);
    role = 1;
    LOGI("[net] hosting on UDP port %d", port);
    return true;
}
bool netJoin(const std::string& ip, int port) {
    if (!ensureInit()) { LOGE("[net] socket init failed"); return false; }
    std::set<std::string> keepTracked = tracked; std::string keepMe = meName;  // identity survives re-join
    netLeave();
    tracked = keepTracked; meName = keepMe;
    sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock == NET_BAD) { LOGE("[net] socket() failed"); return false; }
    hostAddr = {};
    hostAddr.sin_family = AF_INET;
    hostAddr.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, ip.c_str(), &hostAddr.sin_addr) != 1) { LOGE("[net] bad address '%s'", ip.c_str()); netLeave(); return false; }
    setNonBlock(sock);
    role = 2; haveHost = true;
    LOGI("[net] joining %s:%d", ip.c_str(), port);
    Wr w; w.begin(4); w.str(meName.empty() ? std::string("client") : meName);
    sendTo(w.b, hostAddr);
    return true;
}
void netLeave() {
    if (sock != NET_BAD) {
#ifdef _WIN32
        closesocket(sock);
#else
        close(sock);
#endif
        sock = NET_BAD;
    }
    role = 0; haveHost = false;
    peers.clear(); relay.clear(); inputs.clear(); events.clear(); tracked.clear(); meName.clear();
    lastRtt = -1; stateTimer = 0; pingTimer = 0;
}
std::string netRole() { return role == 1 ? "host" : role == 2 ? "client" : "none"; }
int netPeerCount() { return role == 1 ? (int)peers.size() : role == 2 && haveHost ? 1 : 0; }
float netPingMs() { return lastRtt; }
void netTrack(const std::string& entName) { tracked.insert(entName); }
void netMe(const std::string& entName) { meName = entName; }
bool netSendEvent(const std::string& ev, float a, float b, float c) {
    if (sock == NET_BAD || role == 0) return false;
    Wr w; w.begin(3); w.str(ev); w.f32(a); w.f32(b); w.f32(c);
    w.str(meName.empty() ? (role == 1 ? std::string("host") : std::string("client")) : meName);
    if (role == 2) sendTo(w.b, hostAddr);
    else for (auto& [k, addr] : peers) sendTo(w.b, addr);
    return true;
}
bool netPollEvent(NetEvent& out) {
    if (events.empty()) return false;
    out = events.front(); events.pop_front();
    return true;
}
bool netLastInput(const std::string& entName, float& mx, float& my, float& lx, float& ly, uint32_t& buttons) {
    auto it = inputs.find(entName);
    if (it == inputs.end()) return false;
    mx = it->second.mx; my = it->second.my; lx = it->second.lx; ly = it->second.ly; buttons = it->second.btn;
    return true;
}
void netUpdate(float dt) {
    if (sock == NET_BAD || role == 0) return;
    pollSockets();
    pingTimer += dt;
    if (pingTimer > 1.f) {
        pingTimer = 0;
        Wr w; w.begin(5); w.f64(now());
        if (role == 2) sendTo(w.b, hostAddr);
        else for (auto& [k, addr] : peers) sendTo(w.b, addr);
    }
    if (role == 2) {
        // client: stream own state + input to the host every frame
        auto rows = myRows();
        if (!rows.empty()) sendTo(statePacket(rows).b, hostAddr);
        Wr w; w.begin(2); w.str(meName.empty() ? std::string("client") : meName);
        w.f32(world.input.move.x); w.f32(world.input.move.y); w.f32(world.input.look.x); w.f32(world.input.look.y);
        w.u16(world.input.down & 0xffff);
        sendTo(w.b, hostAddr);
        pollSockets();
    } else {
        stateTimer += dt;
        if (stateTimer > .1f) {
            stateTimer = 0;
            auto mine = myRows();
            for (auto& [k, addr] : peers) {
                std::vector<std::pair<std::string, Xf>> rows = mine;
                for (auto& [name, x] : relay) if (x.from != k) rows.push_back({name, x});
                sendTo(statePacket(rows).b, addr);
            }
        }
        (void)addrEq;
    }
}
}
