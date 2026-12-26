// @flags /O2 /Ob0 /Gr
/* Adds a creature to the chain controlled by a swarm's actor. Inlining is disabled to match the original's code. */

#include "base_definitions.h"
#include "swarm.h"
#include "pending_messages.h"
#include "network_message_types.h"
#include "creature_object_type.h"

// Puts a creature that has no swarm yet at the front of a swarm's chain and gives it the swarm's actor.
// Its AI data must exist and its swarm_handle must still be NONE.
// @retail 0x28e320
bool swarm_add_creature(long swarm_index, long object_index)
{
	bool is_added = false;
	byte *swarm_data = g_swarms->data;
	long swarm_offset = (swarm_index & 0xffff) * sizeof(s_swarm);
	s_swarm *swarm = (s_swarm *)(swarm_data + swarm_offset);
	s_handler_object_view *object = handler_object_get(object_index);
	s_object_ai_data *links;
	if (!object->controller_type &&
		(links = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL &&
		links->swarm_handle == NONE)
	{
		links->next_creature_index = swarm->first_creature_index;
		swarm->first_creature_index = object_index;
		links->swarm_handle = swarm_index;
		links->actor_index = swarm->actor_index;
		creature_set_controlled(object_index, true);
		swarm->creature_count++;
		is_added = true;
	}
	return is_added;
}
