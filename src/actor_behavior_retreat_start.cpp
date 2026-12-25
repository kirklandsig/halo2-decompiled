// @flags /O2 /Gr
/* The priority and the start of the retreat behavior (type 0x3a), in which an actor runs from its threat. Its
   handler, g_actor_behavior_retreat, is in actor_behavior_retreat.cpp. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "actor_behavior_retreat_start.h"
#include "actor_props.h"

/* The slot data after the header can already name the actor to flee and set the minimum retreat time. */
struct s_slot_3a_data
{
	short minimum_retreat_ticks;
	byte unknown02;
	byte unknown03;
	s_reference reference;
	byte unknown08[0x10 - 8];
	long actor_index;
	bool is_initialized;
	byte unknown15;
	short dialogue_delay_ticks;
	byte unknown18[0x34 - 0x18];
};

/* The threat's entry in g_props identifies the actor it represents. */
struct s_retreat_threat_prop
{
	byte unknown00[0x1c];
	long actor_index;
	byte unknown20[0xc4 - 0x20];
};

// Gives priority 3 while the actor sees its threat and the threat is one that it can keep track of.
// @retail 0x1afde0
short __stdcall actor_behavior_retreat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->threat_prop_ref_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->threat_prop_ref_index);
		if (prop_ref_can_be_remembered((s_prop_datum *)prop) && prop->visibility > 0)
			result = 3;
	}
	return result;
}

// Preserves a preset threat actor and minimum retreat time. Otherwise remembers the threat's actor
// and sets no minimum. Clears the destination and dialogue delay and requests callout 0x42.
// Fails when there is neither a threat nor a remembered actor.
// @retail 0x1afe50
bool __stdcall actor_behavior_retreat_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_3a_data *state = (s_slot_3a_data *)slot->local_variables;
	bool result = false;

	actor->uses_search_areas = false;
	if (actor->threat_prop_ref_index != NONE || state->actor_index != NONE)
	{
		result = true;
		state->reference = g_firing_position_none;
		if (!state->is_initialized)
		{
			state->actor_index = ((s_retreat_threat_prop *)g_props->data)[prop_node_get(actor->threat_prop_ref_index)->prop_index & 0xffff].actor_index;
			state->minimum_retreat_ticks = 0;
			state->is_initialized = true;
		}
		state->dialogue_delay_ticks = 0;
		state->unknown02 = 0;

		long unit_index = actor_get(actor_index)->unit_index;
		if (unit_index != NONE)
			vocalization_request(0x42, unit_index, NONE, NONE, NONE, NULL);
	}
	return result;
}
