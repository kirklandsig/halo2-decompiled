// @flags /O2 /arch:SSE /Gr
// The simulation rebuilds one tick of a remote player's input from a control packet.
// Actions the packet omits keep the defaults from player_action_initialize.

#include "base_definitions.h"
#include "simulation_control_to_action.h"
#include "player_lifecycle.h"

struct s_weapon_activity_result;
struct s_player_action;
struct s_object_relevance_result;
struct s_object_relevance_source;
void simulation_aim_target_to_object(const s_object_relevance_result *source, s_object_relevance_source *result);

// The pragmas keep the initialization call separate to match the original's code.
#pragma inline_depth(0)
static __forceinline void player_action_reset_before_unpack(s_player_action *action)
{
 player_action_initialize(action);
}
#pragma inline_depth(8)

// The packet carries four button flags and two triggers per hand. The action keeps its default
// target unless at least one aim weight is positive and the entity maps to a local object.
// @retail 0x825e0
void simulation_control_to_player_action(const s_weapon_activity_result *input, s_player_action *action)
{
 const byte *source = (const byte *)input;
 byte *result = (byte *)action;
 player_action_reset_before_unpack(action);
 *(long *)(result + 4) = *(const long *)source;
 *(long *)(result + 8) = *(const long *)(source + 4);
 *(long *)(result + 0xc) = *(const long *)(source + 8);
 *(long *)(result + 0x10) = *(const long *)(source + 0xc);
 if (source[0x10] & 1) *(dword *)result |= 1; else *(dword *)result &= ~1;
 if (source[0x10] & 2) *(dword *)result |= 2; else *(dword *)result &= ~2;
 if (source[0x10] & 4) *(dword *)result |= 0x800; else *(dword *)result &= ~0x800;
 if (source[0x10] & 8) *(dword *)result |= 0x4000; else *(dword *)result &= ~0x4000;
 *(long *)(result + 0x1e) = *(const long *)(source + 0x12);
 *(word *)(result + 0x24) = *(const word *)(source + 0x16);
 if (source[0x18]) *(dword *)result |= 0x40000; else *(dword *)result &= ~0x40000;
 if (source[0x19]) *(dword *)result |= 0x80000; else *(dword *)result &= ~0x80000;
 if (source[0x1a]) *(dword *)result |= 0x800000; else *(dword *)result &= ~0x800000;
 if (source[0x1b]) *(dword *)result |= 0x1000000; else *(dword *)result &= ~0x1000000;
 simulation_aim_target_to_object((const s_object_relevance_result *)(source + 0x20), (s_object_relevance_source *)(result + 0x34));
 // Bits 30 and 31 report dry fires for the two hands. The next flag records motion sensor activity.
 if (source[0x30]) *(dword *)result |= 0x40000000; else *(dword *)result &= ~0x40000000;
 if (source[0x31]) *(dword *)result |= 0x80000000; else *(dword *)result &= ~0x80000000;
 result[0x58] = source[0x32];
}
