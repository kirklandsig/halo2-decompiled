// @flags /O2 /Gr /arch:SSE
// The creation of a swarm with its creatures at the place where an actor of its character is to appear.

#include "ai_object_iterators.h"
#include "globals.h"
#include "swarm.h"

struct s_swarm_character_definition
{
	byte field_0[0x18];
	long creature_definition_index;
};

struct s_swarm_placement
{
	byte field_0[0x2e];
	short creature_count;
};

long character_general_settings_get(long character_index);
long swarm_spawn_creature(long swarm_handle, long character_index, long object_definition_index, s_swarm_placement const *placement, bool is_first);
void __stdcall swarm_delete(long swarm_handle);

// Creates a swarm for a character that is meant for swarms (bit 0x1 of its general settings), with as many
// creatures as the placement asks for, or 10 if it gives no number. Returns NONE if not one could be created.
// @retail 0x28dab0
long __stdcall swarm_create_from_placement(long character_index, s_swarm_placement const *placement)
{
	long swarm_handle = NONE;
	s_swarm_character_definition *character = (s_swarm_character_definition *)g_tag_instances[character_index & 0xffff].bytes;
	if ((*(byte *)character_general_settings_get(character_index) & 1) && character->creature_definition_index != NONE)
	{
		swarm_handle = record_pool_allocate(g_swarms);
		if (swarm_handle != NONE)
		{
			s_swarm *swarm = swarm_get(swarm_handle);
			short wanted_count = 10;
			long object_definition_index = character->creature_definition_index;
			swarm->actor_index = NONE;
			swarm->first_creature_index = NONE;
			swarm->creature_count = 0;
			swarm->initial_creature_count = 0;
			swarm->position = *g_real_math_origin3d;
			swarm->event_count = 0;
			swarm->gather_position = *g_real_math_origin3d;
			swarm->gather_position_valid = false;
			swarm->spawn_slot_reference = true;
			if (placement->creature_count > 0)
				wanted_count = placement->creature_count;
			for (short i = 0; i < wanted_count; i++)
				swarm_spawn_creature(swarm_handle, character_index, object_definition_index, placement, i == 0);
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
