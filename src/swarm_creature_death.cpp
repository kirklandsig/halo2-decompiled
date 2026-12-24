// @flags /O2 /Gr /arch:SSE
#include "ai_object_iterators.h"
#include "globals.h"

struct s_swarm_creature_owners
{
	byte field_0[4];
	long field_4;
	long field_8;
};

struct s_swarm_loss_history
{
	byte field_0[0x14];
	short field_14;
	byte field_16[6];
	short field_1c;
	byte field_1e[2];
	long field_20;
	byte field_24[0x10];
};

long ai_resolve_damage_source(long arg_0, bool arg_1);
void __stdcall actor_on_damage(long arg_0, word arg_1, long arg_2, real arg_3, long arg_4);

// Counts and timestamps a death and reports the attacker and a share of damage based on swarm size.
// @retail 0x28fc50
void swarm_on_creature_death(long arg_0, word arg_1, long arg_2)
{
	word const *local_4 = &arg_1;
	s_handler_object_view *local_0 = handler_object_get(arg_0);
	s_swarm_creature_owners *local_1 = local_0->flags134 ? NULL : (s_swarm_creature_owners *)((byte *)local_0 + local_0->ai_offset);
	if (local_1 && local_1->field_4 != NONE && local_1->field_8 != NONE)
	{
		s_swarm_loss_history *local_2 = (s_swarm_loss_history *)perception_get(local_1->field_8);
		long local_3 = ai_resolve_damage_source(arg_2, *local_4 != 9);
		local_2->field_1c++;
		local_2->field_20 = g_game_time_globals->game_time;
		actor_on_damage(local_1->field_4, *local_4, local_3, 1.0f / local_2->field_14, (long)g_real_math_zero_vector3d);
	}
}
