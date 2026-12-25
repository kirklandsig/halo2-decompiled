// @flags /O2 /arch:SSE /Gr
// The simulation sends an actor's controls in the same format as a player's. The actor supplies
// its aim, movement and zoom. The unit supplies trigger states and the fallback weapon slots.

#include "simulation_control.h"
#include "unit_control_input.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include <string.h>
#include <math.h>
#include "simulation_control_from_actor.h"
#include "simulation_control_packets.h"

struct s_control_unit_view
{
	byte unknown000[0xc];
	long next;
	long child;
	long parent;
	byte unknown018[0xaa - 0x18];
	char type;
	byte unknown0ab[0x10a - 0xab];
	struct { word bit0 : 1; word bit1 : 1; word body_depleted : 1; word unused : 13; } vitality_state;
	byte unknown10c[0x13c - 0x10c];
	long controller;
	byte unknown140[0x212 - 0x140];
	char weapon_slots[2];
	byte unknown214[4];
	long weapons[4];
	byte unknown228[0x248 - 0x228];
	long driver_index;
	long gunner_index;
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
void simulation_aim_target_to_entity(s_object_relevance_source *source, s_aim_target_result *result);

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

// The packet stores the target direction as yaw and pitch in radians. Yaw wraps into the range
// from 0 to 2 pi. Only the two horizontal components of the actor's throttle go into the packet.
// @retail 0x824d0
void simulation_control_from_actor_state(const byte *input_data, s_weapon_activity_result *output, long object_index)
{
 s_unit_record *object = (s_unit_record *)control_unit_get(object_index);
 const s_unit_control_input *input = (const s_unit_control_input *)input_data;
 memset(output, 0, 0x34);
 output->facing_yaw = (real)atan2(input->target_direction.j, input->target_direction.i);
 real y = input->target_direction.j;
 real x = input->target_direction.i;
 real z = input->target_direction.k;
 y *= y;
 output->facing_pitch = (real)atan2(z, sqrt(y + x * x));
 if (output->facing_yaw < 0.0f)
  output->facing_yaw += 6.2831855f;
 output->throttle_i_bits = input->throttle_i_bits;
 output->throttle_j_bits = input->throttle_j_bits;
 // The four packet flags carry input bits 0, 1, 11 and 14, in that order.
 if (input->buttons & 1) *(word *)((byte *)output + 0x10) |= 1; else output->low_buttons &= ~1;
 if (input->buttons & 2) *(word *)((byte *)output + 0x10) |= 2; else output->low_buttons &= ~2;
 if (input->buttons & 0x800) *(word *)((byte *)output + 0x10) |= 4; else output->low_buttons &= ~4;
 if (input->buttons & 0x4000) *(word *)((byte *)output + 0x10) |= 8; else output->low_buttons &= ~8;
 // A change in the unit's weapon set invalidates the actor's choice of slots.
 output->weapons.bits = object->weapon_set;
 if (input->weapon_set_identifier == output->weapons.identifier)
  output->weapons.bits = input->weapons.bits;
 output->zoom_level = input->magnification_step;
 simulation_control_read_weapon_triggers(object_index, (s_object_relevance_source *)&input->tail, output);
}
