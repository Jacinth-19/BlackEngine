// Black Engine - save games (see savegame.h and docs/savegames.md).
#include "runtime/savegame.h"
#include "runtime/crash.h"
#include <ctime>
#include <filesystem>
#include <fstream>
#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <unistd.h>
#endif
namespace fs = std::filesystem;
namespace blk {
static json gState = json::object();
static double gPlaytime = 0;
static int gPendingLoad = -1;
static int gLoadedVersion = -1;
static std::string savesDir() { std::string d = vfs().writeDir; if (d.empty()) d = "."; return d + "/saves"; }
static std::string slotFile(int slot) { return "saves/slot" + std::to_string(slot) + ".json"; }
static std::string slotPath(int slot) { std::string d = vfs().writeDir; if (d.empty()) d = "."; return d + "/" + slotFile(slot); }
static bool validSlot(int slot) { return slot >= 0 && slot < 1000; }
static bool readFileStr(const std::string& path, std::string& out) { std::ifstream f(path, std::ios::binary); if (!f) return false; out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); return true; }
bool saveWriteFileAtomic(const std::string& path, const std::string& contents) {
    fs::path target(path), parent = target.parent_path();
    std::error_code ec;
    if (!parent.empty()) fs::create_directories(parent, ec);
    fs::path tmp = target; tmp += ".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << contents; f.flush();
        if (!f) { fs::remove(tmp, ec); return false; }
        f.close();
        if (!f) { fs::remove(tmp, ec); return false; }
    }
#if defined(__unix__) || defined(__APPLE__)
    if (int fd = ::open(tmp.c_str(), O_RDONLY); fd >= 0) { ::fsync(fd); ::close(fd); }
#endif
    fs::rename(tmp, target, ec);
    if (ec) { /* Some platforms will not replace an existing destination. */
        std::error_code ec2; fs::remove(target, ec2); ec.clear(); fs::rename(tmp, target, ec);
        if (ec) { fs::remove(tmp, ec2); return false; }
    }
    return true;
}
static bool writeFileStr(const std::string& path, const std::string& s) { return saveWriteFileAtomic(path, s); }
// Reads and validates a slot file; falls back to the platform cloud copy (and
// materialises it locally) when the local file is missing. An empty cloud file
// is a deletion tombstone.
static bool readSlotJson(int slot, json& out) {
    if (!validSlot(slot)) return false;
    std::string t;
    if (readFileStr(slotPath(slot), t) && !t.empty()) { out = json::parse(t, nullptr, false); return !out.is_discarded() && out.value("blackSave", 0) == 1; }
    std::vector<uint8_t> data;
    if (platformCloudRead(slotFile(slot), data) && !data.empty()) {
        t.assign(data.begin(), data.end());
        out = json::parse(t, nullptr, false);
        if (!out.is_discarded() && out.value("blackSave", 0) == 1) { std::error_code ec; fs::create_directories(savesDir(), ec); writeFileStr(slotPath(slot), t); return true; }
    }
    return false;
}
static SaveMeta metaOf(int slot, const json& j) {
    SaveMeta m; m.slot = slot;
    m.name = j.value("name", std::string(""));
    m.level = j.value("level", std::string(""));
    m.time = j.value("time", 0LL);
    m.playtime = j.value("playtime", 0.0);
    if (m.name.empty()) m.name = "Slot " + std::to_string(slot);
    return m;
}
bool saveReadMeta(int slot, SaveMeta& out) { json j; if (!readSlotJson(slot, j)) return false; out = metaOf(slot, j); return true; }
bool saveSlotExists(int slot) { SaveMeta m; return saveReadMeta(slot, m); }
std::vector<SaveMeta> saveListSlots() {
    std::vector<SaveMeta> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(savesDir(), ec)) {
        std::string fn = e.path().filename().string(), num;
        if (fn.rfind("slot", 0) == 0 && fn.size() > 9 && fn.compare(fn.size() - 5, 5, ".json") == 0) {
            num = fn.substr(4, fn.size() - 9);
            bool digits = !num.empty() && num.find_first_not_of("0123456789") == std::string::npos;
            if (digits) { SaveMeta m; if (saveReadMeta(std::stoi(num), m)) out.push_back(m); }
        }
    }
    std::sort(out.begin(), out.end(), [](const SaveMeta& a, const SaveMeta& b) { return a.slot < b.slot; });
    return out;
}
bool saveWriteSlot(int slot, const std::string& name) {
    if (!validSlot(slot)) return false;
    SaveMeta old; bool hadOld = saveReadMeta(slot, old);
    json j;
    j["blackSave"] = 1;
    j["v"] = 2;   // slot format version (files without "v" are version 1)
    j["name"] = name.empty() ? (hadOld ? old.name : "Slot " + std::to_string(slot)) : name;
    j["level"] = world.levelPath;
    j["time"] = (long long)std::time(nullptr);
    j["playtime"] = gPlaytime;
    j["state"] = gState;
    j["world"] = world.toJson();
    std::string s = j.dump(1);
    std::error_code ec; fs::create_directories(savesDir(), ec);
    if (!writeFileStr(slotPath(slot), s)) { LOGE("[save] could not write slot %d", slot); return false; }
    platformCloudWrite(slotFile(slot), std::vector<uint8_t>(s.begin(), s.end())); // best-effort sync
    LOGI("[save] wrote slot %d '%s' (level %s, playtime %.0f s)", slot, j["name"].get<std::string>().c_str(), world.levelPath.c_str(), gPlaytime);
    return true;
}
void saveRequestLoad(int slot) { if (validSlot(slot)) gPendingLoad = slot; }
int saveTakePendingLoad() { int s = gPendingLoad; gPendingLoad = -1; return s; }
bool saveLoadSlotNow(int slot) {
    json j;
    if (!readSlotJson(slot, j)) { LOGE("[save] slot %d not found or corrupt", slot); return false; }
    gState = j.value("state", json::object());
    if (!gState.is_object()) gState = json::object();
    gPlaytime = j.value("playtime", 0.0);
    gLoadedVersion = j.value("v", 1);
    if (j.contains("world")) world.fromJson(j["world"]);
    std::string lv = j.value("level", std::string(""));
    if (!lv.empty()) world.levelPath = lv;
    crashSetContext("level", world.levelPath);
    LOGI("[save] loaded slot %d '%s' (level %s)", slot, metaOf(slot, j).name.c_str(), world.levelPath.c_str());
    return true;
}
bool saveDeleteSlot(int slot) {
    if (!validSlot(slot)) return false;
    std::error_code ec;
    bool ok = fs::remove(slotPath(slot), ec);
    platformCloudWrite(slotFile(slot), {}); // tombstone so a cloud copy cannot resurrect it
    if (ok) LOGI("[save] deleted slot %d", slot);
    return ok;
}
void saveUpdate(float dt) { if (world.playing) gPlaytime += dt; }
double savePlaytime() { return gPlaytime; }
void saveSetPlaytime(double t) { gPlaytime = t; }
json saveSessionState() { return gState; }
void saveSetSessionState(const json& j) { gState = j.is_object() ? j : json::object(); }
int saveFormatVersion() { return 2; }
int saveLoadedVersion() { return gLoadedVersion; }
}
