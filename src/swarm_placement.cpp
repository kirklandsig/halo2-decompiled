// @flags /O2 /Gr /arch:SSE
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

long character_general_settings_get(long arg_0);
long swarm_spawn_creature(long arg_0, long arg_1, long arg_2, s_swarm_placement const *arg_3, bool arg_4);
void __stdcall swarm_delete(long arg_0);

// Spawns the requested number of creatures or ten by default and discards the swarm if none were created.
// @retail 0x28dab0
long __stdcall swarm_create_from_placement(long arg_0, s_swarm_placement const *arg_1)
{
	long local_0 = NONE;
	s_swarm_character_definition *local_1 = (s_swarm_character_definition *)g_tag_instances[arg_0 & 0xffff].bytes;
	if ((*(byte *)character_general_settings_get(arg_0) & 1) && local_1->creature_definition_index != NONE)
	{
		local_0 = record_pool_allocate(g_swarms);
		if (local_0 != NONE)
		{
			s_swarm *local_3 = swarm_get(local_0);
			short local_4 = 10;
			long local_2 = local_1->creature_definition_index;
			local_3->actor_index = NONE;
			local_3->first_creature_index = NONE;
			local_3->creature_count = 0;
			local_3->initial_creature_count = 0;
			local_3->position = *g_real_math_origin3d;
			local_3->event_count = 0;
			local_3->gather_position = *g_real_math_origin3d;
			local_3->gather_position_valid = false;
			local_3->spawn_slot_reference = true;
			if (arg_1->creature_count > 0)
				local_4 = arg_1->creature_count;
			for (short local_5 = 0; local_5 < local_4; local_5++)
				swarm_spawn_creature(local_0, arg_0, local_2, arg_1, local_5 == 0);
			if (local_3->creature_count <= 0)
			{
				swarm_delete(local_0);
				local_0 = NONE;
			}
			else
			{
				local_3->initial_creature_count = local_3->creature_count;
			}
		}
	}
	return local_0;
}
