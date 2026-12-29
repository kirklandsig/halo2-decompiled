// @flags /O2 /Ob0 /Gr
/* Adds a creature to a swarm, a chain of creatures that one actor controls.
   Inlining is disabled to match the original's code. */

#include "base_definitions.h"
#include "swarm.h"
#include "pending_messages.h"
#include "network_message_types.h"
#include "creature_object_type.h"

// Puts a creature that has no swarm yet at the front of a swarm's chain and gives it the swarm's actor.
// Returns true if it did. The creature must be of the kind that a swarm controls (controller_type zero),
// and the swarm_handle in its AI data must still be NONE.
// @retail 0x28e320
bool swarm_add_creature(long swarm_handle, long object_index)
{
	bool is_added = false;
	// This is the lookup of swarm_get, written out in steps to match the original's code.
	byte *swarm_bytes = g_swarms->data;
	long swarm_offset = (swarm_handle & k_swarm_datum_index_mask) * sizeof(s_swarm);
	s_swarm *swarm = (s_swarm *)(swarm_bytes + swarm_offset);
	s_object_controller_view *object = object_controller_view_get(object_index);
	s_object_ai_data *links;
	if (!object->controller_type &&
		(links = (s_object_ai_data *)((byte *)object + object->ai_offset)) != NULL &&
		links->swarm_handle == NONE)
	{
		links->next_creature_index = swarm->first_creature_index;
		swarm->first_creature_index = object_index;
		links->swarm_handle = swarm_handle;
		links->actor_index = swarm->actor_index;
		creature_set_controlled(object_index, true);
		swarm->creature_count++;
		is_added = true;
	}
	return is_added;
}
