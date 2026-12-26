// @flags /O2 /arch:SSE /Gr
// Speaker selection uses the target actor's leader type to find actors that can lead it.
// An actor type can leave its leader type unset.

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_leader_types.h"
#include "actor_props.h"

// Tells whether the second actor is of the type that leads the first actor's type.
// @retail 0x277790
bool actor_can_follow_type(long actor_index, long other_actor_index)
{
	short leader_type = g_actor_types_table[actor_get(actor_index)->behavior_class]->leader_type;
	bool result = false;
	if (leader_type == actor_get(other_actor_index)->behavior_class)
		result = true;
	return result;
}
