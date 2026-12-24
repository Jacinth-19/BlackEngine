// Black Engine - save games: numbered slots in <save dir>/saves/, each holding a
// world snapshot (the level serialisation) plus a Lua-defined state blob and
// metadata. Slot files also sync to the platform cloud backend best-effort
// (see docs/savegames.md).
#pragma once
#include "runtime/world.h"
#include <string>
#include <vector>
namespace blk {
struct SaveMeta { int slot = -1; std::string name, level; long long time = 0; double playtime = 0; };
bool saveSlotExists(int slot);
bool saveReadMeta(int slot, SaveMeta& out);
std::vector<SaveMeta> saveListSlots();
bool saveWriteFileAtomic(const std::string& path, const std::string& contents);
bool saveWriteSlot(int slot, const std::string& name);
void saveRequestLoad(int slot);      // deferred: applied by World::update like a level reload
int saveTakePendingLoad();           // -1 = none
bool saveLoadSlotNow(int slot);      // immediate load (file + world + session state)
bool saveDeleteSlot(int slot);
void saveUpdate(float dt);           // playtime clock, pumped from World::update
double savePlaytime();
void saveSetPlaytime(double t);
json saveSessionState();
void saveSetSessionState(const json& j);
int saveFormatVersion();   // current slot-file format version (written as "v")
int saveLoadedVersion();   // format version of the last loaded slot, -1 = none loaded this session
}
