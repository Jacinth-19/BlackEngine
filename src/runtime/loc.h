#pragma once
#include "core/core.h"
#include "json.hpp"
namespace blk {
using json = nlohmann::json;
// Localization: string tables at content/loc/<lang>.json ({"key": "text"}).
// Lookup falls back current language -> English -> the key itself.
void locLoad(const std::string& lang);          // (re)load a language table and make it current
void locSet(const std::string& lang);           // switch current language (loads on demand)
std::string locLang();
std::string locGet(const std::string& key);
int locKeyCount();
void locPut(const std::string& lang, const std::string& key, const std::string& value);
}
