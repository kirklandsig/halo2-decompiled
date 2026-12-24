// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"

/* slot type 0x6b, and the evaluate callback many handlers share */

short __stdcall actor_behavior_squad_area_priority(long actor_index);
bool __stdcall actor_behavior_squad_area_move(long actor_index, s_slot *slot);
real actor_get_remaining_path_length(long actor_index);

/* iterates the squads of an encounter (squad_begin_area_search and squad_find_next_area) */
struct s_squad_iterator
{
	byte unknown00[0x14];
};

void squad_begin_area_search(s_squad_iterator *iterator, short encounter_index, short a, short b);
short squad_find_next_area(s_squad_iterator *iterator);

// Returns 1 when the actor's squad has an area to go to.
// @retail 0x1bcc90
short __stdcall actor_behavior_squad_area_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;
	s_squad_iterator iterator;

	squad_begin_area_search(&iterator, (short)actor->unknown030, 5, actor->unknown26c != NONE);
	if (squad_find_next_area(&iterator) != NONE)
		result = 1;
	return result;
}

// Moves the actor to a position in its squad's areas and discards the one it has reached.
// @retail 0x1bcd00
bool __stdcall actor_behavior_squad_area_move(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);

	if (actor_get(actor_index)->unknown040)
	{
		byte *scratch;
		s_firing_position_request request;
		long other_index;
		bool unknown;

		if (!REFERENCE_EQUAL(actor->unknown418, g_firing_position_none) &&
			(actor->unknown504 == 2 || (actor->unknown225 ? 1.2f : 0.6f) > actor_get_remaining_path_length(actor_index)))
		{
			actor_remember_firing_position(actor_index, actor->unknown418, false);
		}

		memset(&request, 0, sizeof(request));
		request.type = 4;
		request.unknown015 = true;
		request.unknown05b = true;
		request.unknown69c = actor->unknown328 <= 2;
		scratch = ai_scratch_buffer_get();
		s_reference reference = actor_find_firing_position(actor_index, &request, 0, &other_index, scratch, &unknown);
		if (REFERENCE_EQUAL(reference, g_firing_position_none))
		{
			actor_get(actor_index)->unknown040 = false;
			result = false;
		}
		else
		{
			s_reference found_reference = reference;

			reference = actor_adopt_firing_position(actor_index, reference, other_index, scratch, unknown, true);
			if (REFERENCE_EQUAL(reference, g_firing_position_none) && (actor->unknown5b4 > 4 || actor->unknown26c != NONE))
			{
				actor_remember_firing_position(actor_index, found_reference, false);
			}
		}
		ai_scratch_buffer_release(scratch);
	}
	return result;
}

// Sets the actor's movement flags for the trip, with a slower pace in a vehicle.
// @retail 0x1bce80
void __stdcall actor_behavior_squad_area_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->unknown4ae = true;
	actor->unknown484 = true;
	actor->unknown485 = true;
	if (actor->unknown26c != NONE)
		actor->unknown4b4 = 0.6f;
}

// Keeps the behavior running; shared by the behaviors that never end by themselves.
// @retail 0x1bced0
short __stdcall actor_behavior_evaluate_continue(long actor_index, s_slot *slot, bool active)
{
	return g_actor_behavior_result_continue;
}

s_slot_handler_2 g_actor_behavior_squad_area =
{
	{
		0x6b, 2, 0xfff, -2, 0,
		actor_behavior_squad_area_priority, actor_behavior_evaluate_continue, slot_start_true, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_squad_area_move, 0, actor_behavior_squad_area_control
};
