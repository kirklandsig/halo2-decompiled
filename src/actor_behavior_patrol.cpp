// @flags /O2 /arch:SSE /Gr
/* On patrol (type 0x6d), an actor moves between squad areas on foot or in a vehicle. Each circuit
   covers up to 32 areas. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "normalize3d.h"

short __stdcall actor_behavior_patrol_priority(long actor_index);
bool __stdcall actor_behavior_patrol_start(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_patrol_move(long actor_index, s_slot *slot);

/* Goes through the areas of a squad (squad_begin_area_search and squad_find_next_area). The index of the
   current area is the short at offset 2, that of its zone the short at offset 6. */
struct s_squad_iterator
{
	byte area_search[0x14];
};

void squad_begin_area_search(s_squad_iterator *iterator, short encounter_index, short a, short b);
short squad_find_next_area(s_squad_iterator *iterator);

// Returns priority one if the squad has at least two areas for the actor to visit.
// @retail 0x1b2ff0
short __stdcall actor_behavior_patrol_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;
	short count = 0;
	s_squad_iterator iterator;

	squad_begin_area_search(&iterator, (short)actor->squad_index, 5, actor->vehicle_index != NONE);
	while (squad_find_next_area(&iterator) != NONE)
	{
		if (++count >= 2)
		{
			result = 1;
			break;
		}
	}
	return result;
}

/* Each bit in tried marks one of the first 32 areas returned by the search. The actor marks an area
   when it chooses it, before it arrives. */
struct s_squad_choice
{
	dword tried;
	short zone_index;
	short area_index;
};

struct s_slot_6d
{
	s_slot_header header;
	s_squad_choice choice;
	byte unknown14[0x40 - 0x14];
};

bool __stdcall actor_patrol_select_destination(long actor_index, s_squad_choice *choice);

// Clears the visited areas and tries to choose the first patrol destination.
// @retail 0x1b3360
bool __stdcall actor_behavior_patrol_start(long actor_index, s_slot *slot)
{
	s_squad_choice *choice = &((s_slot_6d *)slot)->choice;

	choice->tried = 0;
	return actor_patrol_select_destination(actor_index, choice);
}

// Allows the actor to pass through destinations and play idle animations. Vehicles use 60 percent speed.
// @retail 0x1b3540
void __stdcall actor_behavior_patrol_set_pace(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->can_pass_through = true;
	actor->allows_idle_animation = true;
	if (actor->vehicle_index != NONE)
		actor->speed_scale = 0.6f;
}

s_slot_handler_2 g_actor_behavior_patrol =
{
	{
		0x6d, 2, 0xfff, -2, 0,
		actor_behavior_patrol_priority, actor_behavior_evaluate_continue, actor_behavior_patrol_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_patrol_move, 0, actor_behavior_patrol_set_pace
};

/* An area's score: the cosine between the direction to its point and the actor's facing, less a tenth of its
   distance. The distance is a parameter because the call that gives it, normalize3d, also makes the direction
   a unit vector and so has to run first. */
static __forceinline real squad_score(real distance, vector3f const *direction, vector3f const *facing)
{
#if GAME_BUILD
	/* The PC version uses double precision here, because the console rounds neither the products nor their
	   sum before the subtraction. */
	return (real)((double)direction->k * facing->k + (double)direction->j * facing->j +
		(double)direction->i * facing->i - distance * 0.1);
#else
	return (real)(dot3f(direction, facing) - distance * 0.1);
#endif
}

// Picks the unvisited area with the best score. After the last one it marks only the current area as visited,
// empties the history of firing positions and picks again. Fails if the squad has fewer than two areas.
// @retail 0x1b3070
bool __stdcall actor_patrol_select_destination(long actor_index, s_squad_choice *choice)
{
	s_actor_view *actor = actor_get(actor_index);
	short current;
	real best_score;
	short best;
	short best_encounter;
	short best_squad;
	short previous;
	previous = NONE;
	current = 0;
	best_squad = NONE;
	best_encounter = NONE;
	best = NONE;
	best_score = -3.402823466e38f;
	s_squad_iterator iterator;
	squad_begin_area_search(&iterator, (short)actor->squad_index, 5, actor->vehicle_index != NONE);
	short squad = squad_find_next_area(&iterator);
	if (squad == NONE)
		return false;
	do
	{
		if (current >= 32)
			break;
		if (!(choice->tried & (1 << current)))
		{
			word encounter = *(word *)(iterator.area_search + 6);
			byte *encounters = *(byte **)((byte *)g_scenario + 0x16c);
			byte *squads = *(byte **)(encounters + encounter * 0x38 + 0x34);
			s_path_node_position *target = (s_path_node_position *)(squads + squad * 0x88 + 0x24);
			point3f point;
			vector3f direction;
			if (target->output_index == NONE)
				vector3d_from_points3d(&actor->position, &target->point, &direction);
			else
			{
				if (!path_node_point_to_world(target->output_index, &target->point, &point))
					point = target->point;
				vector3d_from_points3d(&actor->position, &point, &direction);
			}
			real score = squad_score(normalize3d(&direction), &direction, &actor->forward);
			if (score > best_score)
			{
				best = current;
				best_squad = *(short *)(iterator.area_search + 2);
				best_encounter = *(short *)(iterator.area_search + 6);
				best_score = score;
			}
		}
		else if (squad == choice->area_index && *(short *)(iterator.area_search + 6) == choice->zone_index)
			previous = current;
		current++;
		squad = squad_find_next_area(&iterator);
	} while (squad != NONE);
	if (current < 2)
		return false;
	if (best != NONE)
	{
		choice->zone_index = best_encounter;
		choice->area_index = best_squad;
		choice->tried |= 1 << best;
		return true;
	}
	choice->tried = 1 << previous;
	actor = actor_get(actor_index);
	actor->position_history_index = 3;
	long i = 0;
	do
	{
		actor->firing_position_history[i].reference = g_firing_position_none;
		i++;
	} while (i < 4);
	actor_patrol_select_destination(actor_index, choice);
	return true;
}

real actor_get_remaining_path_length(long actor_index);

// Selects a position in the chosen area and moves there. When the actor has arrived or has less than 0.6
// units to go, it first adds the old position to its history and chooses the next area.
// @retail 0x1b3380
bool __stdcall actor_behavior_patrol_move(long actor_index, s_slot *slot)
{
    bool result = true;
    s_actor_view *actor = actor_get(actor_index);
    if (actor_get(actor_index)->can_update_path)
    {
        if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) &&
            (actor->route_status == 2 || actor_get_remaining_path_length(actor_index) < 0.6f))
        {
            actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
            result = actor_patrol_select_destination(actor_index, &((s_slot_6d *)slot)->choice);
            if (!result)
                goto done;
        }
        byte *scratch = ai_scratch_buffer_get();
        s_firing_position_request request;
        memset(&request, 0, sizeof(request));
        request.type = 4;
        request.prefers_forward_positions = true;
        *((byte *)&request + 0x68c) = true;
        *(short *)((byte *)&request + 0x68e) = ((s_slot_6d *)slot)->choice.zone_index;
        *(short *)((byte *)&request + 0x690) = ((s_slot_6d *)slot)->choice.area_index;
        *(real *)((byte *)&request + 0x1c) = 50.0f;
        request.allows_random_fallback = true;
        *((byte *)&request + 0x59) = true;
        request.restricts_default_areas = actor->threat_level <= 2;
        long other_index;
        bool unknown;
        s_reference reference = actor_find_firing_position(actor_index, &request, 0, &other_index, scratch, &unknown);
        if (REFERENCE_EQUAL(reference, g_firing_position_none))
        {
            actor_get(actor_index)->can_update_path = false;
            result = false;
        }
        else
        {
            s_reference selected = reference;
            reference = actor_adopt_firing_position(actor_index, selected, other_index, scratch, unknown, true);
            if (REFERENCE_EQUAL(reference, g_firing_position_none))
            {
                if (actor->path_exclusion_mask > 4 || (actor->vehicle_index != NONE && actor->path_exclusion_mask > 2))
                    actor_remember_firing_position(actor_index, selected, false);
            }
        }
        ai_scratch_buffer_release(scratch);
    }
done:
    return result;
}
