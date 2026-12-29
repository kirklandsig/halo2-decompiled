// @flags /O2 /Gr /arch:SSE
// Losing a creature counts as damage to the actor that leads the swarm.

#include "swarm.h"
#include "globals.h"
#include "swarm_creature_death.h"
#include "ai.h"
#include "actor_lifecycle.h"
#include "damage.h"

// Counts the creature's death toward scattering and reports damage to the swarm's actor.
// The damage is the fraction of the current swarm that the creature represents.
// @retail 0x28fc50
void swarm_on_creature_death(long object_index, word damage_type, long attacker_index)
{
	// The damage type is read through a pointer to match the original's code.
	word const *damage_type_reference = &damage_type;
	s_object_controller_view *object = object_controller_view_get(object_index);
	s_object_ai_data *creature = object->controller_type ? NULL : (s_object_ai_data *)((byte *)object + object->ai_offset);
	if (creature && creature->actor_index != NONE && creature->swarm_handle != NONE)
	{
		s_swarm *swarm = swarm_get(creature->swarm_handle);
		// A vehicle's gunner normally gets credit before its driver. Driver-credit damage skips the gunner.
		long source_index = ai_resolve_damage_source(attacker_index, *damage_type_reference != _damage_category_driver_credit);
		swarm->recent_death_count++;
		swarm->last_death_time = g_game_time_globals->game_time;
		actor_on_damage(creature->actor_index, *damage_type_reference, source_index,
			1.0f / swarm->creature_count, (long)g_real_math_zero_vector3d);
	}
}
