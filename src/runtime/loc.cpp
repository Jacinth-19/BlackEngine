// Black Engine - localization string tables (content/loc/<lang>.json).
#include "runtime/loc.h"
#include <map>
namespace blk {
namespace {
std::map<std::string, std::map<std::string, std::string>> tables;
std::string current = "en";
const std::map<std::string, std::string>& tableFor(const std::string& lang) {
    auto it = tables.find(lang);
    if (it != tables.end()) return it->second;
    auto& t = tables[lang];
    json j = json::parse(readText("loc/" + lang + ".json"), nullptr, false);
    if (j.is_object()) for (auto& [k, v] : j.items()) if (v.is_string()) t[k] = v.get<std::string>();
    return t;
}
}
void locLoad(const std::string& lang) { tables.erase(lang); current = lang; tableFor(lang); LOGI("[loc] '%s' %zu strings", lang.c_str(), tables[lang].size()); }
void locSet(const std::string& lang) { current = lang; tableFor(lang); }
std::string locLang() { return current; }
std::string locGet(const std::string& key) {
    auto& c = tableFor(current);
    auto it = c.find(key);
    if (it != c.end()) return it->second;
    if (current != "en") { auto& e = tableFor("en"); auto ie = e.find(key); if (ie != e.end()) return ie->second; }
    return key;
}
int locKeyCount() { return (int)tableFor(current).size(); }
void locPut(const std::string& lang, const std::string& key, const std::string& value) { tables[lang][key] = value; }
}
