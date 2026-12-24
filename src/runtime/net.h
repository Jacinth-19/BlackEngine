#pragma once
#include "core/core.h"
namespace blk {
// LAN UDP networking: one host, many clients, no master server.
// - Transform replication: peers send STATE snapshots (entity name -> pos/rot)
//   for entities registered with netTrack(); the host relays client-owned
//   state to everyone else. Entity names must exist in every peer's scene.
// - INPUT packets (client -> host) carry move/look axes + button bits.
// - EVENT packets are fire-and-forget named messages with 3 float args.
// Trusted networks only: no authentication or encryption (see docs/production.md).
struct NetEvent { std::string ev, from; float a = 0, b = 0, c = 0; };
bool netHost(int port);
bool netJoin(const std::string& ip, int port);
void netLeave();
std::string netRole();        // "host" | "client" | "none"
int netPeerCount();           // host: connected clients; client: 1 if host seen, else 0
float netPingMs();            // last measured round-trip, -1 if unknown
void netTrack(const std::string& entName);  // replicate this entity's transform
void netMe(const std::string& entName);     // name of this peer's own player entity
bool netSendEvent(const std::string& ev, float a, float b, float c);
bool netPollEvent(NetEvent& out);
// Last INPUT received from the client whose player entity is `entName`.
// Returns false if none. Outputs: moveX, moveY, lookX, lookY, buttons bitmask.
bool netLastInput(const std::string& entName, float& mx, float& my, float& lx, float& ly, uint32_t& buttons);
void netUpdate(float dt);
}
