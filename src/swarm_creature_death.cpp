// @flags /O2 /Gr /arch:SSE
/* What the death of one of its creatures means for a swarm. */

#include "ai_object_iterators.h"
#include "globals.h"

struct s_swarm_creature_owners
{
	byte field_0[4];
	long actor_index;
	long group_index;
};

struct s_swarm_loss_history
{
	byte field_0[0x14];
	short creature_count;
	byte field_16[6];
	short recent_death_count;
	byte field_1e[2];
	long last_death_time;
	byte field_24[0x10];
};

long ai_resolve_damage_source(long object_index, bool prefers_gunner);
void __stdcall actor_on_damage(long actor_index, word damage_type, long attacker_index, real amount, long direction);

// Counts the death among the swarm's recent ones, which can make it scatter (swarm_behaviors.cpp), and tells
// its actor of damage by the attacker, 1 divided by the number of creatures. In a vehicle the gunner counts
// as the attacker, but for damage type 9 the driver. The type is read through a pointer to match the
// original's code.
// @retail 0x28fc50
void swarm_on_creature_death(long object_index, word damage_type, long attacker_index)
{
	word const *damage_type_reference = &damage_type;
	s_handler_object_view *object = handler_object_get(object_index);
	s_swarm_creature_owners *owners = object->creature_controller_type ? NULL : (s_swarm_creature_owners *)((byte *)object + object->ai_offset);
	if (owners && owners->actor_index != NONE && owners->group_index != NONE)
	{
		s_swarm_loss_history *swarm = (s_swarm_loss_history *)perception_get(owners->group_index);
		long source_index = ai_resolve_damage_source(attacker_index, *damage_type_reference != 9);
		swarm->recent_death_count++;
		swarm->last_death_time = g_game_time_globals->game_time;
		actor_on_damage(owners->actor_index, *damage_type_reference, source_index, 1.0f / swarm->creature_count, (long)g_real_math_zero_vector3d);
	}
}
