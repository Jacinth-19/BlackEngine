// Black Engine - AI assistant provider client (plain-HTTP sockets; see aiassist.h)
#include "runtime/aiassist.h"
#include "runtime/world.h"   /* json alias + logging used across the runtime */
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
static const sock_t BAD_SOCK = INVALID_SOCKET;
static void sockClose(sock_t s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int sock_t;
static const sock_t BAD_SOCK = -1;
static void sockClose(sock_t s) { close(s); }
#endif
namespace blk {
static bool sockInit() {
#ifdef _WIN32
    static bool ok = false, tried = false;
    if (!tried) { WSADATA wsa; ok = WSAStartup(MAKEWORD(2, 2), &wsa) == 0; tried = true; }
    return ok;
#else
    return true;
#endif
}
static bool splitBase(const std::string& base, std::string& host, int& port, std::string& prefix, std::string& err) {
    std::string u = base;
    if (u.rfind("https://", 0) == 0) { err = "https endpoints are not supported directly; use a local endpoint (Ollama/LM Studio) or an http:// proxy"; return false; }
    if (u.rfind("http://", 0) != 0) { err = "base URL must start with http:// (got: " + base + ")"; return false; }
    u = u.substr(7);
    size_t slash = u.find('/');
    std::string hp = slash == std::string::npos ? u : u.substr(0, slash);
    prefix = slash == std::string::npos ? "" : u.substr(slash);
    while (!prefix.empty() && prefix.back() == '/') prefix.pop_back();
    size_t colon = hp.rfind(':');
    host = colon == std::string::npos ? hp : hp.substr(0, colon);
    port = colon == std::string::npos ? 80 : atoi(hp.substr(colon + 1).c_str());
    if (host.empty() || port <= 0) { err = "could not parse host:port from base URL"; return false; }
    return true;
}
static std::string dechunk(const std::string& b) {
    std::string out; size_t i = 0;
    while (i < b.size()) { size_t e = b.find("\r\n", i); if (e == std::string::npos) break;
        long len = strtol(b.substr(i, e - i).c_str(), nullptr, 16); if (len <= 0) break;
        out.append(b, e + 2, (size_t)len); i = e + 2 + (size_t)len + 2; }
    return out;
}
static bool httpPost(const AiConfig& cfg, const std::string& path, const std::string& body, std::string& respBody, std::string& err) {
    if (!sockInit()) { err = "socket init failed"; return false; }
    std::string host, prefix;
    int port = 80;
    if (!splitBase(cfg.base, host, port, prefix, err)) return false;
    addrinfo hints{}; hints.ai_socktype = SOCK_STREAM; hints.ai_family = AF_UNSPEC;
    addrinfo* res = nullptr;
    std::string ps = std::to_string(port);
    if (getaddrinfo(host.c_str(), ps.c_str(), &hints, &res) != 0 || !res) { err = "cannot resolve " + host; return false; }
    sock_t fd = BAD_SOCK;
    for (auto* ai = res; ai; ai = ai->ai_next) { fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol); if (fd == BAD_SOCK) continue;
        if (connect(fd, ai->ai_addr, (int)ai->ai_addrlen) == 0) break; sockClose(fd); fd = BAD_SOCK; }
    freeaddrinfo(res);
    if (fd == BAD_SOCK) { err = "connect failed to " + host + ":" + ps + " (is the local model server running?)"; return false; }
#ifndef _WIN32
    { timeval tv{45, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); }
#else
    { DWORD tv = 45000; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof tv); }
#endif
    std::string full = prefix + path;
    std::string req = "POST " + full + " HTTP/1.1\r\nHost: " + host + "\r\nContent-Type: application/json\r\nContent-Length: " +
        std::to_string(body.size()) + "\r\nConnection: close\r\n";
    if (!cfg.key.empty()) req += "Authorization: Bearer " + cfg.key + "\r\n";
    req += "\r\n" + body;
    size_t sent = 0;
    while (sent < req.size()) { int n = send(fd, req.data() + sent, (int)std::min<size_t>(65536, req.size() - sent), 0); if (n <= 0) { sockClose(fd); err = "send failed"; return false; } sent += (size_t)n; }
    std::string raw;
    char buf[8192];
    for (;;) { int n = recv(fd, buf, sizeof buf, 0); if (n < 0) { sockClose(fd); err = "receive failed (timeout?)"; return false; } if (n == 0) break; raw.append(buf, (size_t)n); }
    sockClose(fd);
    size_t he = raw.find("\r\n\r\n");
    if (he == std::string::npos) { err = "malformed HTTP response"; return false; }
    std::string head = raw.substr(0, he);
    int status = 0;
    if (sscanf(head.c_str(), "HTTP/%*s %d", &status) != 1 || status < 200 || status >= 300) {
        std::string b = raw.substr(he + 4);
        err = "HTTP " + std::to_string(status) + ": " + b.substr(0, 240);
        return false;
    }
    respBody = raw.substr(he + 4);
    if (head.find("chunked") != std::string::npos) respBody = dechunk(respBody);
    return true;
}
bool aiChat(const AiConfig& cfg, const std::string& system, const std::string& user, std::string& out, std::string& err) {
    out.clear(); err.clear();
    json req;
    req["model"] = cfg.model;
    req["messages"] = json::array();
    if (!system.empty()) req["messages"].push_back({{"role", "system"}, {"content", system}});
    req["messages"].push_back({{"role", "user"}, {"content", user}});
    std::string path, resp;
    if (cfg.type == 0) { req["stream"] = false; path = "/api/chat"; }
    else path = "/chat/completions";
    if (!httpPost(cfg, path, req.dump(), resp, err)) return false;
    json j = json::parse(resp, nullptr, false);
    if (j.is_discarded()) { err = "AI reply was not JSON: " + resp.substr(0, 200); return false; }
    if (cfg.type == 0) out = j.value("message", json::object()).value("content", std::string(""));
    else if (j.contains("choices") && j["choices"].is_array() && !j["choices"].empty())
        out = j["choices"][0].value("message", json::object()).value("content", std::string(""));
    if (out.empty()) { err = "AI reply had no content: " + resp.substr(0, 200); return false; }
    return true;
}
static std::mutex aiMtx;
static bool aiDone = false, aiRunning = false;
static std::string aiRes, aiErr;
void aiChatAsync(const AiConfig& cfg, std::string system, std::string user) {
    { std::lock_guard<std::mutex> lk(aiMtx); if (aiRunning) return; aiRunning = true; aiDone = false; aiRes.clear(); aiErr.clear(); }
    std::thread([cfg, system, user] {
        std::string out, err;
        aiChat(cfg, system, user, out, err);
        std::lock_guard<std::mutex> lk(aiMtx);
        aiRes = out; aiErr = err; aiRunning = false; aiDone = true;
    }).detach();
}
bool aiPoll(std::string& out, std::string& err) {
    std::lock_guard<std::mutex> lk(aiMtx);
    if (!aiDone || aiRunning) return false;
    out = aiRes; err = aiErr; aiDone = false;
    return true;
}
bool aiBusy() { std::lock_guard<std::mutex> lk(aiMtx); return aiRunning; }
}
