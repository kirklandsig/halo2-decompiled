// @flags /O2 /Gr
/* ACTOR_BEHAVIOR_RETREAT_START.CPP: the first callbacks of slot type 0x3a (its handler,
   g_actor_behavior_retreat, is in actor_behavior_retreat.cpp) */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"

/* the state of a slot of type 0x3a as these callbacks see it: the block after
   the slot's header (s_slot's unknownc) */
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

/* an element of g_props (0xc4 bytes) */
struct s_retreat_threat_prop
{
	byte unknown00[0x1c];
	long actor_index;
	byte unknown20[0xc4 - 0x20];
};

bool prop_ref_can_be_remembered(s_prop_datum *datum);

// Gives retreat priority three if the actor can still see and track the designated threat.
// @retail 0x1afde0
short __stdcall actor_behavior_retreat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->threat_prop_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->threat_prop_index);
		if (prop_ref_can_be_remembered((s_prop_datum *)prop) && prop->visibility > 0)
			result = 3;
	}
	return result;
}

// Remembers the threatening actor, clears the destination and timers and requests a call from the unit.
// @retail 0x1afe50
bool __stdcall actor_behavior_retreat_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_3a_data *state = (s_slot_3a_data *)slot->local_variables;
	bool result = false;

	actor->uses_search_areas = false;
	if (actor->threat_prop_index != NONE || state->actor_index != NONE)
	{
		result = true;
		state->reference = g_firing_position_none;
		if (!state->is_initialized)
		{
			state->actor_index = ((s_retreat_threat_prop *)g_props->data)[prop_node_get(actor->threat_prop_index)->prop_index & 0xffff].actor_index;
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
