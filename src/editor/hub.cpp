// Batch EP: Project Hub - recent projects, project discovery, and new-project
// scaffolding. Everything here is editor-side logic; the actual switch to
// another project happens in a freshly spawned editor process (like the
// player) because vfs()/project paths are process-global.
#include "editor/editor.h"
#include "json.hpp"  // vendored single-header nlohmann::json (third_party/json)
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif
namespace fs = std::filesystem;
using json = nlohmann::json;
namespace blk {

// ---- recent-projects store: engine-global (~/.blackeditor.json) ------------
static std::string hubStorePath() {
    const char* h = getenv("HOME");
    if (h && *h) return std::string(h) + "/.blackeditor.json";
    return ".blackeditor.json";
}
static std::string hubReadAbs(const std::string& p) {
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return "";
    char b[4096];
    std::string s;
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}
static bool hubWriteAbs(const std::string& p, const std::string& t) {
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) return false;
    bool ok = fwrite(t.data(), 1, t.size(), f) == t.size();
    fclose(f);
    return ok;
}

std::vector<HubEntry> hubRecents() {
    std::vector<HubEntry> out;
    json j = json::parse(hubReadAbs(hubStorePath()), nullptr, false);
    if (!j.is_object() || !j.contains("recent") || !j["recent"].is_array()) return out;
    for (auto& e : j["recent"]) {
        if (!e.is_object()) continue;
        HubEntry h;
        h.path = e.value("path", "");
        h.name = e.value("name", "");
        h.startLevel = e.value("startLevel", "");
        h.last = e.value("last", 0LL);
        if (!h.path.empty()) out.push_back(h);
    }
    return out;
}
void hubSaveRecents(const std::vector<HubEntry>& v) {
    json j;
    j["recent"] = json::array();
    for (auto& h : v) j["recent"].push_back({{"path", h.path}, {"name", h.name}, {"startLevel", h.startLevel}, {"last", h.last}});
    hubWriteAbs(hubStorePath(), j.dump(2));
}
void hubRememberProject(const std::string& projPath) {
    if (projPath.empty()) return;
    std::vector<HubEntry> v = hubRecents();
    json pj = json::parse(hubReadAbs(projPath + "/black.project.json"), nullptr, false);
    std::string name, start;
    if (pj.is_object()) {
        name = pj.value("name", "");
        start = pj.value("startLevel", "");
    }
    v.erase(std::remove_if(v.begin(), v.end(), [&](const HubEntry& h) { return h.path == projPath; }), v.end());
    HubEntry h;
    h.path = projPath;
    h.name = name.empty() ? projPath : name;
    h.startLevel = start;
    h.last = (long long)time(nullptr);
    v.insert(v.begin(), h);
    if (v.size() > 12) v.resize(12);
    hubSaveRecents(v);
}

// ---- project discovery -------------------------------------------------------
static bool hubIsProject(const fs::path& dir) {
    std::error_code ec;
    return fs::exists(dir / "black.project.json", ec) && fs::is_directory(dir / "content", ec);
}
std::vector<HubFound> hubDiscover(const std::string& root) {
    std::vector<HubFound> out;
    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec)) return out;
    if (hubIsProject(root)) {
        HubFound f;
        f.path = fs::absolute(root, ec).lexically_normal().string();
        json pj = json::parse(hubReadAbs(f.path + "/black.project.json"), nullptr, false);
        if (pj.is_object()) {
            f.name = pj.value("name", "");
            f.startLevel = pj.value("startLevel", "");
        }
        if (f.name.empty()) f.name = fs::path(f.path).filename().string();
        out.push_back(f);
        return out;
    }
    // One or two levels down (projects/<name>, or <name> under the given root).
    for (int depth = 0; depth < 2; depth++) {
        for (auto& de : fs::directory_iterator(root, ec)) {
            if (ec || !de.is_directory(ec)) continue;
            fs::path d = de.path();
            if (d.filename() == ".blackeditor" || d.filename() == "saved" || d.filename() == "content") continue;
            if (hubIsProject(d)) {
                HubFound f;
                f.path = fs::absolute(d, ec).lexically_normal().string();
                json pj = json::parse(hubReadAbs(f.path + "/black.project.json"), nullptr, false);
                if (pj.is_object()) {
                    f.name = pj.value("name", "");
                    f.startLevel = pj.value("startLevel", "");
                }
                if (f.name.empty()) f.name = d.filename().string();
                out.push_back(f);
            }
        }
        if (!out.empty()) break;
    }
    std::sort(out.begin(), out.end(), [](const HubFound& a, const HubFound& b) { return a.name < b.name; });
    out.erase(std::unique(out.begin(), out.end(), [](const HubFound& a, const HubFound& b) { return a.path == b.path; }), out.end());
    return out;
}

// ---- new project scaffolding -------------------------------------------------
bool hubScaffold(const std::string& root, const std::string& name, int kind, std::string& err) {
    std::error_code ec;
    fs::path base(root);
    if (name.empty()) { err = "Name is empty."; return false; }
    if (fs::exists(base / "black.project.json", ec)) { err = "A project already exists there."; return false; }
    fs::create_directories(base / "content/levels", ec);
    fs::create_directories(base / "content/models", ec);
    fs::create_directories(base / "content/scripts", ec);
    fs::create_directories(base / "content/textures", ec);
    fs::create_directories(base / "saved", ec);
    if (ec) { err = "Cannot create folders: " + ec.message(); return false; }
    json ent1, ent2, lvl;
    ent1["id"] = 1; ent1["name"] = "Ground"; ent1["parent"] = 0; ent1["visible"] = true;
    ent1["template"] = false; ent1["open"] = false;
    ent1["pos"] = {0, -0.5, 0}; ent1["rot"] = {0, 0, 0}; ent1["scale"] = {30, 1, 30};
    ent1["components"] = {
        {"Mesh", {{"Shape", "Box"}, {"Color", {0.42, 0.42, 0.44}}, {"Roughness", 1}, {"Metallic", 0}, {"Tiling (m)", 4}, {"Shading", "Standard"}, {"Normal strength", 1}}},
        {"Rigid Body", {{"Type", "Static"}, {"Mass", 20}}}};
    ent1["children"] = json::array();
    ent2["id"] = 2; ent2["name"] = "Camera"; ent2["parent"] = 0; ent2["visible"] = true;
    ent2["template"] = false; ent2["open"] = false;
    ent2["pos"] = {0, 3, -9}; ent2["rot"] = {17, 0, 0}; ent2["scale"] = {1, 1, 1};
    ent2["components"] = {{"Camera", {{"Field of view", 60}, {"Near", 0.08}, {"Far", 400}}}};
    ent2["children"] = json::array();
    json ents = {ent1, ent2};
    if (kind == 1) { json e3; e3["id"] = 3; e3["name"] = "Sky"; e3["parent"] = 0; e3["visible"] = true; e3["template"] = false; e3["open"] = false; e3["pos"] = {0, 0, 0}; e3["rot"] = {0, 0, 0}; e3["scale"] = {1, 1, 1}; e3["components"] = {{"Sky and sun", {{"Time of day", 16.5}, {"Sun strength", 2.2}, {"Volumetric fog", 0.12}}}}; e3["children"] = json::array(); ents.push_back(e3); }
    if (kind == 2) { ent2["components"]["Camera"]["Pixel perfect"] = true; ent2["components"]["Camera"]["Pixels per unit"] = 16; ents[1] = ent2; json e3; e3["id"] = 3; e3["name"] = "Sun2D"; e3["parent"] = 0; e3["visible"] = true; e3["template"] = false; e3["open"] = false; e3["pos"] = {0, 2, 0}; e3["rot"] = {0, 0, 0}; e3["scale"] = {1, 1, 1}; e3["components"] = {{"2D Light", {{"Color", {1, 0.95, 0.8}}, {"Radius", 6}, {"Intensity", 1.2}}}}; e3["children"] = json::array(); ents.push_back(e3); }
    lvl["version"] = 1;
    lvl["entities"] = ents;
    if (!hubWriteAbs((base / "content/levels/main.blevel").string(), lvl.dump(2))) { err = "Cannot write the starter level."; return false; }
    json pj;
    pj["name"] = name;
    pj["startLevel"] = "levels/main.blevel";
    pj["scenes"] = {"levels/main.blevel"};
    pj["defines"] = json::array();
    pj["inputmap"] = "inputmap.json";
    pj["mainMenu"] = false;
    pj["quality"] = "auto";
    pj["performanceReadout"] = false;
    pj["company"] = "Black Engine";
    pj["version"] = "1.0";
    pj["windowW"] = 1280;
    pj["windowH"] = 720;
    pj["fullscreen"] = false;
    if (!hubWriteAbs((base / "black.project.json").string(), pj.dump(2))) { err = "Cannot write black.project.json."; return false; }
    return true;
}

// ---- process spawn (same pattern as editor tasks) ----------------------------
static std::string hubQuote(const std::string& s) {
    std::string o = "'";
    for (char c : s) {
        if (c == '\'') o += "'\\''";
        else o += c;
    }
    return o + "'";
}
static std::string hubExeDir() {
#ifdef _WIN32
    char buf[1024];
    DWORD n = GetModuleFileNameA(nullptr, buf, (DWORD)sizeof buf);
    if (n > 0 && n < sizeof buf) {
        buf[n] = 0;
        return fs::path(buf).parent_path().string();
    }
    return "";
#else
    // /proc/self/exe works on Linux; fall back to the engine bin dir otherwise.
    char buf[1024];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof buf - 1);
    if (n > 0) {
        buf[n] = 0;
        return fs::path(buf).parent_path().string();
    }
    return "";
#endif
}
void hubSpawnEditor(const std::string& projPath, const std::string& level) {
#ifdef _WIN32
    std::string exe = hubExeDir() + "/blackeditor.exe";
    std::string cmd = "\"" + exe + "\" \"" + projPath + "\"";
    if (!level.empty()) cmd += " --level \"" + level + "\"";
#else
    std::string exe = hubExeDir() + "/blackeditor";
    std::string cmd = hubQuote(exe) + " " + hubQuote(projPath);
    if (!level.empty()) cmd += " --level " + hubQuote(level);
    cmd += " >/dev/null 2>&1 &";
#endif
    std::thread([cmd]() { (void)system(cmd.c_str()); }).detach();
    // Give the child a moment to start before this process exits.
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
}



// ---- hub window helpers (called from editor.cpp's window code) --------------
std::string hubFmtTime(long long t) {
    if (!t) return "-";
    time_t tt = (time_t)t;
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &tt);
#else
    localtime_r(&tt, &tmv);
#endif
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M", &tmv);
    return b;
}
std::string hubBaseNameOf(const std::string& p) {
    fs::path f(p);
    std::string n = f.filename().string();
    return n.empty() ? p : n;
}
} // namespace blk
