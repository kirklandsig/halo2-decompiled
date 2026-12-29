// @flags /O2 /Gr
/* The priority and the start of the retreat behavior (_behavior_retreat), in which an actor runs from its threat. Its
   handler, g_actor_behavior_retreat, is in actor_behavior_retreat.cpp. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "actor_behavior_retreat_start.h"
#include "actor_props.h"
#include "actor_behavior.h"
#include "actor_behavior_retreat.h"
#include "props.h"

// The dialogue event the actor requests when the retreat behavior starts, if it has a unit.
enum { _dialogue_retreat_start = 0x42 };

// Gives k_retreat_priority while the actor sees its threat and can keep track of it, otherwise no priority.
// @retail 0x1afde0
short __stdcall actor_behavior_retreat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->threat_prop_ref_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->threat_prop_ref_index);
		// The memory test takes the full prop reference behind the node view.
		if (prop_ref_can_be_remembered((s_prop_ref *)prop) && prop->visual_detection_level > _detection_none)
			result = k_retreat_priority;
	}
	return result;
}

// Starts the retreat and returns true if the actor has a current threat or a remembered threat actor.
// A remembered actor alone requires an initialized route.
// The provoke ally behavior (actor_behavior_provoke_ally.cpp) can fill in the route before the start with
// the actor to flee from and a minimum duration. The start preserves both. Otherwise it uses the current
// threat and sets no minimum. Even a failed start stops the actor using search areas.
// @retail 0x1afe50
bool __stdcall actor_behavior_retreat_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_retreat_route *state = &((s_retreat_slot_state *)slot)->route;
	bool result = false;

	actor->uses_search_areas = false;
	if (actor->threat_prop_ref_index != NONE || state->threat_actor_index != NONE)
	{
		result = true;
		state->destination_reference = g_firing_position_none;
		if (!state->is_initialized)
		{
			// The reference names a shared prop, the record for the threatening object.
			// The pool lookup stays inline to match the original code.
			state->threat_actor_index = ((s_ai_prop *)g_props->data)
				[prop_node_get(actor->threat_prop_ref_index)->prop_index & k_record_pool_index_mask].actor_index;
			state->forced_retreat_ticks = 0;
			state->is_initialized = true;
		}
		state->dialogue_delay_ticks = 0;
		state->unused_search_flag_byte = 0;

		long unit_index = actor_get(actor_index)->unit_index;
		if (unit_index != NONE)
			vocalization_request(_dialogue_retreat_start, unit_index, NONE, NONE, NONE, NULL);
	}
	return result;
}
