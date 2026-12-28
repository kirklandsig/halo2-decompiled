// @flags /O2 /Gr /arch:SSE
// Counts down the delay set in actor_behavior_release_creature.cpp, tries to release a creature
// and marks the host unit or swarm to die even if the release fails.

#include "string_handles.h"
#include "base_definitions.h"
#include "actor_datum.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_markers.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "ai_object_iterators.h"
#include "swarm.h"
#include "normalize3d.h"
#include "actor_behavior_release_creature_spawn.h"
#include "actor_behavior_formation.h"
#include "vector_angle_and_perpendicular.h"
#include "character_tag_accessors.h"
#include "swarm_creature_spawn.h"
#include "actor_lifecycle.h"
#include "actor_state_and_controls.h"
#include "object_velocity_change.h"
#include "simulation_entity_create.h"

enum
{
	k_swarm_spawn_use_angles_flag = 4,
	k_character_swarm_flag = 1
};

#define k_swarm_join_distance_squared 25.0f
#define k_release_speed 0.03f

extern short g_actor_assault_and_release_done, g_actor_assault_and_release_continue;

// Steps to the next swarm and returns its entry, or null at the end or while the AI is inactive.
static inline s_swarm *actor_creature_release_next_swarm(s_swarm_iterator *iterator)
{
	s_swarm *entry = NULL;
	if (g_ai_shared_state->active)
	{
		/* Written this way to match the original's code. */
		s_swarm_iterator *const *reference = &iterator;
		s_data_datum_iterator *records = (s_data_datum_iterator *)*reference;
		if (data_datum_iterator_next(records))
			entry = (s_swarm *)records->datum;
		iterator->swarm_index = records->datum_index;
	}
	return entry;
}

// The start callback in actor_behavior_release_creature.cpp writes this same slot layout.
struct s_release_creature_slot
{
	s_slot_header header;
	short release_ticks;
	byte unknown0e[sizeof(s_slot) - 0xe];
};

CHECK_SIZE(s_release_creature_slot, sizeof(s_slot));
CHECK_OFFSET(s_release_creature_slot, release_ticks, offsetof(s_slot, local_variables));

/* Bit 6 requests the same silent death as s_swarm_object::is_silent_kill_pending.
   The original code keeps a pointer to the flag word inside the host object.
   The bit field itself has no address, so this view starts at the word. */
struct s_creature_release_flags
{
	word : 6;
	word is_silent_kill_pending : 1;
};

// Counts down to release and returns k_actor_result_continue while time remains.
// At expiry, tries to spawn the creature named by the unit's tag. It appears at the body's first revival
// marker, a place where a swarm creature can attach, or, if the marker is missing,
// at the actor's head. Swarm creatures use the nearest swarm less than 5 units away. Without a selected
// swarm the game tries to create an actor in the same squad.
// Requests the original unit's or swarm's death and returns NONE even if spawning fails.
// @retail 0x256bd0
short __stdcall actor_behavior_release_creature_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_assault_and_release_continue;
	short *release_ticks = &((s_release_creature_slot *)slot)->release_ticks;
	--*release_ticks;
	if (*release_ticks <= 0)
	{
		// Release at the marker if present, keeping the initial velocity horizontal.
		s_object_marker marker;
		point3f position;
		long marker_object_index = actor->unit_index;
		if (object_find_markers(marker_object_index, _marker_revival_hold_0, &marker, 1, false) > 0)
			position = marker.matrix.position;
		else
			position = actor->head_position;
		vector3f direction = actor->forward;
		if (direction.k != 0.0f)
		{
			direction.k = 0.0f;
			if (vector3f_normalize_get_length(&direction) == g_math_real_zero)
				direction = *g_real_math_forward3d;
		}

		// The swarm and squad spawn routines read the same placement through their own views.
		// Face the new creature along the launch direction.
		s_actor_spawn_placement placement;
		placement.position = position;
		placement.binding_index = NONE;
		vector2f const *forward = (vector2f const *)g_real_math_unit_i2d;
		// Yaw uses only the horizontal components of the launch direction.
		placement.yaw = vector2f_signed_angle_between(forward, (vector2f const *)&direction);
		placement.pitch = 0.0f;
		placement.flags = k_swarm_spawn_use_angles_flag;
		placement.creature_count = 1;

		// The biped names a character. That character supplies the creature object definition.
		s_object_common_datum *unit = OBJECT_DATUM_AT(actor->unit_index);
		s_biped_definition *definition =
			(s_biped_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
		long character_index = definition->biped.death_spawn_character.tag_index;
		if (character_index != NONE)
		{
			long creature_definition_index =
				((s_character_definition *)g_tag_instances[character_index & k_tag_index_mask].bytes)->creature_definition_index;
			if (creature_definition_index != NONE)
			{
				long released_creature_index = NONE;
				long nearest_swarm_index = NONE;
				s_actor_creation_definition *general_settings = character_general_settings_get(character_index);

				// Search existing swarms by distance to their center.
				if (general_settings && (general_settings->flags & k_character_swarm_flag))
				{
					real nearest_distance_squared = k_swarm_join_distance_squared;
					s_swarm_iterator iterator;
					swarm_iterator_new(&iterator);
					s_swarm *entry;
					while ((entry = actor_creature_release_next_swarm(&iterator)) != NULL)
					{
						vector3f delta;
						vector3d_from_points3d(&entry->position, &position, &delta);
						real distance_squared = length_sq3f(&delta);
						if (nearest_distance_squared > distance_squared)
						{
							nearest_distance_squared = distance_squared;
							nearest_swarm_index = iterator.swarm_index;
						}
					}
					if (nearest_swarm_index != NONE)
						released_creature_index = swarm_spawn_creature(nearest_swarm_index, character_index, creature_definition_index,
							(s_swarm_placement const *)&placement, false);
				}

				// Create an actor only if no swarm was selected. A failed spawn in a selected swarm ends the attempt.
				if (nearest_swarm_index == NONE)
				{
					long spawned_actor_index = actor_create_from_placement(character_index, actor->squad_index,
						(s_squad_starting_location const *)&placement, false);
					if (spawned_actor_index != NONE)
					{
						// The stride is signed to match the original's code.
						s_actor_view *spawned_actor = (s_actor_view *)(g_actors->data +
							(spawned_actor_index & k_record_pool_index_mask) * (long)sizeof(s_actor_view));
						if (actor->squad_index == NONE)
							actor_change_activation(spawned_actor_index, true);
						long swarm_index = spawned_actor->swarm_index;
						if (swarm_index != NONE)
							released_creature_index = swarm_get(swarm_index)->first_creature_index;
					}
				}

				// Launch only if the spawn supplied a creature object.
				if (released_creature_index != NONE)
				{
					vector3f velocity;
					vector3f_scale(&direction, k_release_speed, &velocity);
					object_change_velocities_and_wake(released_creature_index, &velocity, 0);
				}
			}
		}

		// Even if spawning fails, the original unit or its swarm is marked to die without a reaction.
		actor = actor_get(actor_index);
		// Read as a byte to match the original's code.
		if (*(byte *)&actor->is_swarm)
		{
			long swarm_index = actor->swarm_index;
			if (swarm_index != NONE)
				swarm_request_creature_deaths(swarm_index, true);
		}
		else
		{
			long unit_index = actor->unit_index;
			s_creature_release_flags *flags = (s_creature_release_flags *)&OBJECT_DATUM_AT(unit_index)->vitality_flags_word;
			flags->is_silent_kill_pending = true;
			object_wake_with_parents(actor->unit_index);
		}
		return g_actor_assault_and_release_done;
	}
	return result;
}
