// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"

/* slot type 0x59's evaluate callback: once the actor has reached the other
   actor it follows (+0x10) and both are close enough for its vehicle, it
   hands over to slot type 0x4c, boarding the vehicle */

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

/* the state slot type 0x4c starts from */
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

/* the actor's entry for its vehicle (actor_get_character_vehicle_entry) */
struct s_vehicle_element_59
{
	byte unknown00[0x14];
	real radius;
};

short __stdcall actor_behavior_vehicle_collect_priority(long actor_index);
bool __stdcall actor_hold_position(long actor_index);
short __stdcall actor_behavior_vehicle_collect_evaluate(long actor_index, s_slot *slot, s_slot *next);

// Stops near the chosen ally and starts the joint that gets it into the actor's vehicle.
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
