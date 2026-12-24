// @flags /O2 /arch:SSE /Gr
// The simulation sends an actor's controls in the same format as a player's. The actor supplies
// its aim, movement and zoom. The unit supplies trigger states and the fallback weapon slots.

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include <math.h>

struct s_control_unit_view
{
	byte unknown000[0xc];
	long next;
	long child;
	long parent;
	byte unknown018[0xaa - 0x18];
	char type;
	byte unknown0ab[0x10a - 0xab];
	struct { word bit0 : 1; word bit1 : 1; word bit2 : 1; word unused : 13; } flags10a;
	byte unknown10c[0x13c - 0x10c];
	long controller;
	byte unknown140[0x212 - 0x140];
	char weapon_slots[2];
	byte unknown214[4];
	long weapons[4];
	byte unknown228[0x248 - 0x228];
	long occupant;
	long driver;
};

struct s_control_unit_header_view
{
	byte unknown00[8];
	s_control_unit_view *object;
};

static inline s_control_unit_view *control_unit_get(long object_index)
{
	return ((s_control_unit_header_view *)g_object_headers->data)[object_index & 0xffff].object;
}

struct s_object_relevance_source;
struct s_object_relevance_result
{
 real first;
 real second;
 long object_index;
 long identifier;
};
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_object_relevance_result *result);

struct s_weapon_activity_result
{
 byte unknown00[0x18];
 bool active[2][2];
 bool update_relevance;
 byte unknown1d[3];
 s_object_relevance_result relevance;
 bool consumed[2];
};

struct s_weapon_trigger_view
{
 byte unknown00[8];
 short barrel;
 byte unknown0a[2];
 short mode;
 byte unknown0e[0x40 - 0xe];
};

struct s_weapon_definition_view
{
 byte unknown00[0x2c8];
 long trigger_count;
 s_weapon_trigger_view *triggers;
 long barrel_count;
 byte *barrels;
};

void simulation_control_read_weapon_triggers(long object_index, s_object_relevance_source *source, s_weapon_activity_result *result);

// The packet stores the target direction as yaw and pitch in radians. Yaw wraps into the range
// from 0 to 2 pi. Only the two horizontal components of the actor's throttle go into the packet.
// @retail 0x824d0
void simulation_control_from_actor_state(const byte *input, s_weapon_activity_result *output, long object_index)
{
 byte *object = (byte *)control_unit_get(object_index);
 byte *result = (byte *)output;
 memset(output, 0, 0x34);
 *(real *)result = (real)atan2(*(const real *)(input + 0x38), *(const real *)(input + 0x34));
 real y = *(const real *)(input + 0x38);
 real x = *(const real *)(input + 0x34);
 real z = *(const real *)(input + 0x3c);
 y *= y;
 *(real *)(result + 4) = (real)atan2(z, sqrt(y + x * x));
 if (*(real *)result < 0.0f)
  *(real *)result += 6.2831855f;
 *(long *)(result + 8) = *(const long *)(input + 0x14);
 *(long *)(result + 0xc) = *(const long *)(input + 0x18);
 // The four packet flags carry input bits 0, 1, 11 and 14, in that order.
 if (*(const dword *)(input + 0x10) & 1) *(word *)(result + 0x10) |= 1; else result[0x10] &= ~1;
 if (*(const dword *)(input + 0x10) & 2) *(word *)(result + 0x10) |= 2; else result[0x10] &= ~2;
 if (*(const dword *)(input + 0x10) & 0x800) *(word *)(result + 0x10) |= 4; else result[0x10] &= ~4;
 if (*(const dword *)(input + 0x10) & 0x4000) *(word *)(result + 0x10) |= 8; else result[0x10] &= ~8;
 // A change in the unit's weapon set invalidates the actor's choice of slots.
 *(long *)(result + 0x12) = *(long *)(object + 0x210);
 if (*(const short *)(input + 6) == *(short *)(result + 0x12))
  *(long *)(result + 0x12) = *(const long *)(input + 6);
 *(short *)(result + 0x16) = *(const short *)(input + 0xc);
 simulation_control_read_weapon_triggers(object_index, (s_object_relevance_source *)(input + 0x58), output);
}
