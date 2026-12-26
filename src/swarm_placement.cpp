// @flags /O2 /Gr /arch:SSE
// Creates the group of creatures that a single swarm actor controls at a spawn location.

#include "globals.h"
#include "swarm.h"
#include "swarm_placement.h"
#include "scenario_squads.h"
#include "character_tag_accessors.h"
#include "swarm_creature_spawn.h"
#include "record_pool.h"

#define k_character_swarm_flag 1

enum
{
	k_default_swarm_creature_count = 10
};

// The spawn test uses only the low byte of the general flags.
struct s_swarm_character_flags
{
	byte flags;
};

// Requires the swarm flag in the character's general settings and a creature definition.
// Tries the requested number of spawns, or 10 for a nonpositive count. Keeps the swarm if even
// one creature joins and returns NONE otherwise.
// @retail 0x28dab0
long __stdcall swarm_create_from_placement(long character_index, s_swarm_placement const *placement)
{
	long swarm_handle = NONE;
	s_character_definition *character = character_definition_get(character_index);
	if (((s_swarm_character_flags *)character_general_settings_get(character_index))->flags & k_character_swarm_flag &&
		character->creature_definition_index != NONE)
	{
		swarm_handle = record_pool_allocate(g_swarms);
		if (swarm_handle != NONE)
		{
			s_swarm *swarm = swarm_get(swarm_handle);
			short wanted_count = k_default_swarm_creature_count;
			long object_definition_index = character->creature_definition_index;
			swarm->actor_index = NONE;
			swarm->first_creature_index = NONE;
			swarm->creature_count = 0;
			swarm->initial_creature_count = 0;
			swarm->position = *g_real_math_origin3d;
			swarm->recent_death_count = 0;
			swarm->gather_position = *g_real_math_origin3d;
			swarm->gather_position_valid = false;
			swarm->spawn_slot_reference = true;

			// Effect placements use the same creature count as squad starting locations.
			if (((s_squad_starting_location const *)placement)->creature_count > 0)
				wanted_count = ((s_squad_starting_location const *)placement)->creature_count;
			for (short i = 0; i < wanted_count; i++)
				swarm_spawn_creature(swarm_handle, character_index, object_definition_index, placement, i == 0);

			// Only successful spawns count toward the initial swarm size.
			if (swarm->creature_count <= 0)
			{
				swarm_delete(swarm_handle);
				swarm_handle = NONE;
			}
			else
			{
				swarm->initial_creature_count = swarm->creature_count;
			}
		}
	}
	return swarm_handle;
}
