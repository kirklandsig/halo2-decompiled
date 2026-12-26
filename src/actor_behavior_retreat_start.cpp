// @flags /O2 /Gr
/* The priority and the start of the retreat behavior (type 0x3a), in which an actor runs from its threat. Its
   handler, g_actor_behavior_retreat, is in actor_behavior_retreat.cpp. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "actor_behavior_retreat_start.h"
#include "actor_props.h"
#include "actor_behavior.h"
#include "actor_behavior_retreat.h"
#include "props.h"

enum { k_retreat_start_callout = 0x42 };

// Gives priority 3 while the actor sees its threat and the threat is one that it can keep track of.
// @retail 0x1afde0
short __stdcall actor_behavior_retreat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = k_actor_priority_none;

	if (actor->threat_prop_ref_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->threat_prop_ref_index);
		if (prop_ref_can_be_remembered((s_prop_datum *)prop) && prop->visual_detection_level > _detection_none)
			result = k_retreat_priority;
	}
	return result;
}

// A retreat requested by provoke ally already has a threat actor and a minimum duration.
// Otherwise take the actor from the current threat and set no minimum.
// The first retreat line is due as soon as the unit's dialogue permits it.
// Even a failed start stops the actor using search areas.
// @retail 0x1afe50
bool __stdcall actor_behavior_retreat_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_retreat_route *state = (s_actor_retreat_route *)slot->local_variables;
	bool result = false;

	actor->uses_search_areas = false;
	if (actor->threat_prop_ref_index != NONE || state->threat_actor_index != NONE)
	{
		result = true;
		state->destination_reference = g_firing_position_none;
		if (!state->is_initialized)
		{
			state->threat_actor_index = ((s_ai_prop *)g_props->data)
				[prop_node_get(actor->threat_prop_ref_index)->prop_index & 0xffff].actor_index;
			state->forced_retreat_ticks = 0;
			state->is_initialized = true;
		}
		state->dialogue_delay_ticks = 0;
		state->search_flag_byte = 0;

		long unit_index = actor_get(actor_index)->unit_index;
		if (unit_index != NONE)
			vocalization_request(k_retreat_start_callout, unit_index, NONE, NONE, NONE, NULL);
	}
	return result;
}
