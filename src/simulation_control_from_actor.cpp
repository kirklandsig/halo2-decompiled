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

#define k_two_pi_radians 6.2831855f

// The packet stores the target direction as yaw and pitch in radians. Yaw wraps into the range
// from 0 to 2 pi. Only the two horizontal components of the actor's throttle go into the packet.
// @retail 0x824d0
void simulation_control_from_actor_state(const byte *input_data, s_simulation_control_packet *output, long object_index)
{
	s_unit_record *object = (s_unit_record *)OBJECT_DATUM_AT(object_index);
	const s_unit_control_input *input = (const s_unit_control_input *)input_data;
	memset(output, 0, sizeof(*output));
	output->facing_yaw = (real)atan2(input->target_direction.j, input->target_direction.i);
	real y = input->target_direction.j;
	real x = input->target_direction.i;
	real z = input->target_direction.k;
	y *= y;
	output->facing_pitch = (real)atan2(z, sqrt(y + x * x));
	if (output->facing_yaw < 0.0f)
		output->facing_yaw += k_two_pi_radians;
	output->throttle_i_bits = input->throttle_i_bits;
	output->throttle_j_bits = input->throttle_j_bits;

	// Setting a flag writes a word. Clearing one writes only the low byte.
	if (input->buttons & k_control_crouch)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_crouch;
	else
		output->low_buttons &= ~k_packet_crouch;
	if (input->buttons & k_control_jump)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_jump;
	else
		output->low_buttons &= ~k_packet_jump;
	if (input->buttons & k_control_boost)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_boost;
	else
		output->low_buttons &= ~k_packet_boost;
	if (input->buttons & k_control_lower_weapon)
		*(word *)((byte *)output + (long)offsetof(s_simulation_control_packet, buttons)) |= k_packet_lower_weapon;
	else
		output->low_buttons &= ~k_packet_lower_weapon;

	// A change in the unit's weapon set invalidates the actor's choice of slots.
	output->weapons.bits = object->weapon_set;
	if (input->weapon_set_identifier == output->weapons.identifier)
		output->weapons.bits = input->weapons.bits;
	output->zoom_level = input->magnification_step;

	// Both hands share the aim target in the tail. A replicated fire request can send it with the triggers.
	simulation_control_read_weapon_triggers(object_index, (s_object_relevance_source *)&input->tail, output);
}
