// Batch FH: typed console variables + optional localhost remote console.
// Cvars are registered with defaults, persisted to settings/cvars.json, and
// readable/writable from Lua (cvar.get/set), the editor Console Variables
// window, and the remote console (dev.remoteConsole=1 -> 127.0.0.1:7777).
#pragma once
#include <string>
#include <vector>
namespace blk {
struct CvarInfo { std::string name, desc, value; int type = 0; }; /* type 0 int 1 float 2 bool 3 string */
void cvarRegister(const char* name, int def, const char* desc = "");
void cvarRegister(const char* name, float def, const char* desc = "");
void cvarRegister(const char* name, bool def, const char* desc = "");
void cvarRegister(const char* name, const char* def, const char* desc = "");
int cvarGetInt(const char* name, int def = 0);
float cvarGetFloat(const char* name, float def = 0);
bool cvarGetBool(const char* name, bool def = false);
std::string cvarGetString(const char* name, const char* def = "");
bool cvarSet(const char* name, const std::string& value);
std::vector<CvarInfo> cvarList();
bool cvarRemoteActive();
void cvarSave();
void cvarLoad();
bool fhLuaEval(const std::string& code, std::string& out); /* defined in script.cpp */
}
