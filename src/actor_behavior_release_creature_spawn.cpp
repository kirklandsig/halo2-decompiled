// @flags /O2 /Gr /arch:SSE
/* The step of the release creature behavior (type 0x77) that creates the creature. The rest of the behavior
   is in actor_behavior_release_creature.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_markers.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "ai_object_iterators.h"
#include "swarm.h"
#include "normalize3d.h"
#include <math.h>
#include <stddef.h>

/* The constructor in squad_management.cpp supplies the defaults for the creature's starting position. */
struct s_actor_position_state
{
	s_actor_position_state();
	long flags;
	point3f position;
	short output_index;
	byte unknown12[2];
	real facing;
	real pitch;
	long spawn_flags;
	byte unknown20[0xe];
	short creature_count;
	byte unknown30[0x64 - 0x30];
};
typedef char assert_256bd0_placement_size[(sizeof(s_actor_position_state) == 0x64) ? 1 : -1];
typedef char assert_256bd0_placement_facing[(offsetof(s_actor_position_state, facing) == 0x14) ? 1 : -1];
typedef char assert_256bd0_placement_field2e[(offsetof(s_actor_position_state, creature_count) == 0x2e) ? 1 : -1];
struct s_swarm_placement;
struct s_squad_starting_location;
extern short g_actor_behavior_group_assault_done, g_actor_behavior_group_assault_continue;
extern vector2f *g_real_math_unit_i2d;
real vector3f_normalize_get_length(vector3f *vector);
real vector2f_signed_angle_between(vector2f const *a, vector2f const *b);
long character_general_settings_get(long index);
void swarm_iterator_new(s_swarm_iterator *iterator);
long swarm_spawn_creature(long swarm_handle, long tag_index, long object_definition_index, s_swarm_placement const *placement, bool flag);
long __stdcall actor_create_from_placement(long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute);
bool actor_change_activation(long actor_index, bool active);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear, vector3f const *angular);
void swarm_creatures_set_object_flag(long perception_index, bool flag);
void object_wake_with_parents(long object_index);
real distance_sq3f(point3f const *a, point3f const *b);

// Steps to the next swarm and returns its entry, or null at the end or while the AI is inactive.
static inline byte *actor_creature_release_next_swarm(s_swarm_iterator *iterator)
{
	byte *entry = NULL;
	if (g_ai_shared_state->active)
	{
		/* Written this way to match the original's code. */
		s_swarm_iterator *const *reference = &iterator;
		s_data_datum_iterator *records = (s_data_datum_iterator *)*reference;
		if (data_datum_iterator_next(records))
			entry = records->datum;
		iterator->object_index = records->datum_index;
	}
	return entry;
}

/* Bit 6 of the object's damage flags suppresses the death reaction. */
struct s_creature_release_flags
{
	word unknown0 : 6;
	word should_die_without_reaction : 1;
};

// When the delay ends, tries to spawn the creature named by the unit's tag at the marker or, if missing,
// at the actor's head. Swarm creatures use the nearest swarm less than 5 units away. Without a selected
// swarm the game tries to create an actor in the same squad.
// @retail 0x256bd0
short __stdcall actor_behavior_release_creature_evaluate(long actor_index, s_slot *slot, bool active)
{
	byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	short result = g_actor_behavior_group_assault_continue;
	short *timer = (short *)slot->local_variables;
	--*timer;
	if (*timer <= 0)
	{
		s_object_marker marker;
		point3f position;
		long marker_object_index = *(long *)(actor + 0x18);
		if (object_find_markers(marker_object_index, 0xf0005b4, &marker, 1, false) > 0)
			position = marker.matrix.position;
		else
			position = *(point3f *)(actor + 0x22c);
		vector3f direction = *(vector3f *)(actor + 0x290);
		if (direction.k != 0.0f)
		{
			direction.k = 0.0f;
			if (vector3f_normalize_get_length(&direction) == g_math_real_zero)
				direction = *g_real_math_forward3d;
		}
		s_actor_position_state placement;
		placement.position = position;
		placement.output_index = NONE;
		vector2f const *forward = (vector2f const *)g_real_math_unit_i2d;
		placement.facing = vector2f_signed_angle_between(forward, (vector2f const *)&direction);
		placement.pitch = 0.0f;
		placement.spawn_flags = 4;
		placement.creature_count = 1;
		byte *unit = *(byte **)(g_object_headers->data + (*(long *)(actor + 0x18) & 0xffff) * 12 + 8);
		byte *definition = g_tag_instances[*(long *)unit & 0xffff].bytes;
		long definition_index = *(long *)(definition + 0x30c);
		if (definition_index != NONE)
		{
			long variant = *(long *)(g_tag_instances[definition_index & 0xffff].bytes + 0x18);
			if (variant != NONE)
			{
				long object_index = NONE;
				long selected = NONE;
				byte *flags = (byte *)character_general_settings_get(definition_index);
				if (flags && (flags[0] & 1))
				{
					real minimum = 25.0f;
					s_swarm_iterator iterator;
					swarm_iterator_new(&iterator);
					byte *entry;
					while ((entry = actor_creature_release_next_swarm(&iterator)) != NULL)
					{
						vector3f delta;
						vector3d_from_points3d((point3f const *)(entry + 8), &position, &delta);
						real distance = length_sq3f(&delta);
						if (minimum > distance)
						{
							minimum = distance;
							selected = iterator.object_index;
						}
					}
					if (selected != NONE)
						object_index = swarm_spawn_creature(selected, definition_index, variant, (s_swarm_placement const *)&placement, false);
				}
				if (selected == NONE)
				{
					long spawned = actor_create_from_placement(definition_index, *(long *)(actor + 0x30), (s_squad_starting_location const *)&placement, false);
					if (spawned != NONE)
					{
						byte *other = g_actors->data + (spawned & 0xffff) * 0x888;
						if (*(long *)(actor + 0x30) == NONE)
							actor_change_activation(spawned, true);
						long perception = *(long *)(other + 0x1c);
						if (perception != NONE)
							object_index = *(long *)(g_swarms->data + (perception & 0xffff) * 0x34 + 0x18);
					}
				}
				if (object_index != NONE)
				{
					// Launch the creature along the actor's horizontal facing.
					vector3f velocity;
					vector3f_scale(&direction, 0.03f, &velocity);
					object_change_velocities_and_wake(object_index, &velocity, 0);
				}
			}
		}
		// Even if spawning fails, the original unit or its swarm is marked to die without a reaction.
		actor = g_actors->data + (actor_index & 0xffff) * 0x888;
		if (actor[7])
		{
			long perception = *(long *)(actor + 0x1c);
			if (perception != NONE)
				swarm_creatures_set_object_flag(perception, true);
		}
		else
		{
			long unit_index = *(long *)(actor + 0x18);
			s_creature_release_flags *flags = (s_creature_release_flags *)(*(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8) + 0x10a);
			flags->should_die_without_reaction = true;
			object_wake_with_parents(*(long *)(actor + 0x18));
		}
		return g_actor_behavior_group_assault_done;
	}
	return result;
}
