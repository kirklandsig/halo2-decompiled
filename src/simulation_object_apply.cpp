// @flags /O2 /arch:SSE /Gr
/* How a state that came over the network is put into an object of this machine. The parts of the state are
   those that simulation_object_collect_changes gathers on the other side. */

#include "base_definitions.h"
#include "globals.h"
#include "simulation_objects.h"
#include "object_tag_definitions.h"

long __stdcall simulation_object_choose_correction(long object_index, long mode, point3f const *position);
void simulation_object_correct_motion(long selection, long object_index, vector3f const *linear, long mode,
	point3f const *position, vector3f const *forward, vector3f const *up, vector3f const *angular);
bool simulation_unit_is_local_on_client(long index, long which);
void damage_force_object_death(long index);
void object_change_scale(long index, real scale, real seconds);
void object_set_shield_vitality(long index, real shield, short value);
void object_set_region_states(long index, byte const *states);
void __stdcall damage_apply_constraint_changes(long index, short first, short second);
void object_get_region_arrays(long object_index, long *state_count, byte **states, long *a, long *b);

/* the data of an object, as bytes */
PRIVATE byte *simulation_object_get_update_target(long index)
{
	return *(byte **)(g_object_headers->data + (index & 0xffff) * 12 + 8);
}

// Applies the parts of a received state whose flags are set in mask. Flags and layout of the state are those
// of s_object_state in simulation_object_changes.cpp. A position, axes and velocities (0x36) are not applied
// to an object that is attached to another one; simulation_object_choose_correction decides how they are. An
// item that gets a position no longer rests on an object (bit 0x40 of its flags at +0x12c). The states of
// the regions and constraints are used only if their number is the same as on this machine. The reference to
// the number of regions and the order of the reads match the original's code.
// @retail 0xa6430
void simulation_object_state_take_over(c_object_type_definition const *definition, long mask, long object_index, long state_address)
{
	byte *state = (byte *)state_address;
	if ((mask & 1) && state[0x4d])
		damage_force_object_death(object_index);
	if ((mask & 2) || (mask & 0x34))
	{
		byte *header = g_object_headers->data + (object_index & 0xffff) * 12;
		byte *object = *(byte **)(header + 8);
		if (*(long *)(object + 0x14) == NONE)
		{
			point3f const *position = NULL;
			vector3f const *forward = NULL;
			vector3f const *up = NULL;
			vector3f const *linear = NULL;
			vector3f const *angular = NULL;
			if (mask & 2)
			{
				position = (point3f const *)state;
				if ((1 << header[3]) & 0x1c)
					object[0x12c] &= 0xbf;
			}
			if (mask & 4)
			{
				forward = (vector3f const *)(state + 0xc);
				up = (vector3f const *)(state + 0x18);
			}
			if (mask & 0x10) linear = (vector3f const *)(state + 0x28);
			if (mask & 0x20) angular = (vector3f const *)(state + 0x34);
			long mode = simulation_unit_is_local_on_client(object_index, 0) ? 1 : 0;
			long selection = simulation_object_choose_correction(object_index, mode, position);
			simulation_object_correct_motion(selection, object_index, linear, mode, position, forward, up, angular);
		}
	}
	if (mask & 8)
		object_change_scale(object_index, *(real *)(state + 0x24), 0.0f);
	if (mask & 0x40)
	{
		short value = state[0x44] == 0;
		byte *object = simulation_object_get_update_target(object_index);
		*(long *)(object + 0xec) = *(long *)(state + 0x40);
		*(short *)(object + 0x106) = value;
	}
	if (mask & 0x80)
		object_set_shield_vitality(object_index, *(real *)(state + 0x48), state[0x4c] == 0);
	if (mask & 0x100)
	{
		long region_count;
		object_get_region_arrays(object_index, &region_count, NULL, NULL, NULL);
		long const &expected = state[0x50];
		if (region_count == expected)
			object_set_region_states(object_index, state + 0x51);
	}
	if (mask & 0x200)
	{
		byte *object = simulation_object_get_update_target(object_index);
		s_object_definition const *definition = (s_object_definition const *)g_tag_instances[*(long *)object & 0xffff].bytes;
		long count = 0;
		if (definition->model_tag_index != NONE)
		{
			byte *model_tag_bytes = g_tag_instances[definition->model_tag_index & 0xffff].bytes;
			if (*(long *)(model_tag_bytes + 0x60) > 0)
				count = *(long *)(*(byte **)(model_tag_bytes + 0x64) + 0xe0);
		}
		if (state[0x61] == count)
		{
			word first = *(word *)(state + 0x62);
			if (first || *(word *)(state + 0x64))
			{
				word second = *(word *)(state + 0x64);
				damage_apply_constraint_changes(object_index, first, second);
				object_set_physics_at_rest(object_index, false);
			}
		}
	}
}
