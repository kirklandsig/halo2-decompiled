// @flags /O2 /arch:SSE /Gr
/* A driver fetching an ally on foot (type 0x59) stops near the ally and starts the
   vehicle entry behavior for the driver's own vehicle. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"

/* The driver checks the distance to the chosen ally only after starting the approach. */
struct s_slot_59_view
{
	s_slot_header header;
	real unknown0c;
	long ally_index;
	bool unknown14;
	bool unknown15;
	bool unknown16;
	bool has_started_approach;
	byte unknown18[0x40 - 0x18];
};

/* The state that the behavior for entering a vehicle (type 0x4c) starts from. */
struct s_slot_4c_request
{
	s_slot_header header;
	byte unknown0c[4];
	long element_index;
	byte unknown14[0x1c - 0x14];
	long object_index;
	short seat_index;
	byte flags;
	byte unknown23;
	short unknown24;
	byte unknown26[2];
	real near_radius;
	real far_radius;
	byte unknown30[0x40 - 0x30];
};

/* the character's settings for the vehicle, from actor_get_character_vehicle_entry */
struct s_vehicle_element_59
{
	byte unknown00[0x14];
	real radius;
};

short __stdcall actor_behavior_vehicle_collect_priority(long actor_index);
bool __stdcall actor_hold_position(long actor_index);
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next);

// Ends the pickup if the ally is missing or a gunner is no longer needed. Once the approach starts,
// missing vehicle settings also end it. At less than twice the configured radius, the driver stops
// and requests vehicle entry (0x4c) without specifying a seat.
// @retail 0x1bc850
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next)
{
	short result = g_actor_behavior_result_continue;
	s_slot_59_view *state = (s_slot_59_view *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (state->ally_index == NONE || !actor_behavior_vehicle_collect_priority(actor_index))
		result = g_actor_behavior_result_none;
	else if (state->has_started_approach)
	{
		s_vehicle_element_59 *element = (s_vehicle_element_59 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);
		if (element)
		{
			if (distance3d(&actor->position, &actor_get(state->ally_index)->position) < element->radius * 2.0f)
			{
				s_slot_4c_request *request = (s_slot_4c_request *)next;

				actor_hold_position(actor_index);
				long vehicle_index = actor->vehicle_index;
				request->near_radius = 11.0f;
				request->seat_index = NONE;
				request->far_radius = 14.0f;
				request->object_index = vehicle_index;
				request->flags |= 0x29;
				result = 0x4c;
			}
		}
		else
			result = g_actor_behavior_result_none;
	}
	return result;
}
