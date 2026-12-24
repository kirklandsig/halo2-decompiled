// @flags /O2 /Ob1 /arch:SSE /Gr
/* What scripts can do to the ai. The functions take an ai index (ai_script_commands.h) and spawn, kill, move,
   order or question the squads and actors that it names. Others put actors into vehicles, run command
   scripts, and move or animate the actor whose command script is running. */

#include "base_definitions.h"
#include "globals.h"
#include "squads.h"
#include "ai_script_commands.h"
#include "command_scripts.h"
#include "units.h"
#include "slot_handler.h"
#include "script_object_list.h"
#include "ai_object_iterators.h"
#include "path_point_positions.h"
#include "real_math_types.h"
#include "data_array.h"
#include "object_markers.h"
#include "unit_script_functions.h"
#include <stdlib.h>
#include <string.h>

/* the actor whose command script is running, or NONE */
extern long g_command_script_current_actor_index;

/* the scenario's squads (g_scenario, globals.h), 0x74 bytes each, and their
   starting locations, 0x64 bytes each */
struct s_scenario_starting_location
{
	long name;
	byte unknown04[0x64 - 4];
};

struct s_scenario_squad
{
	byte unknown00[0x48];
	long starting_location_count;
	s_scenario_starting_location *starting_locations;
	byte unknown50[0x74 - 0x50];
};

struct s_scenario_squads_view
{
	byte unknown000[0x158];
	long squad_group_count;
	void *squad_groups;
	long squad_count;
	s_scenario_squad *squads;
};

/* the vitality fields of an object */
struct s_ai_script_object
{
	byte unknown000[0xec];
	real body_vitality;
	byte unknownf0[0x10a - 0xf0];
	word vitality_status;
};

inline s_ai_script_object *ai_script_object_get(long object_index)
{
	return (s_ai_script_object *)object_header_get(object_index)->object;
}

/* a vehicle of a squad, in the list that starts at the squad's first_vehicle_index */
struct s_ai_script_squad_vehicle
{
	byte unknown000[0x3a4];
	long next_squad_vehicle_index;
	long starting_location_name;
};

/* The actor that an ai index of type actor or starting location names, or NONE. For a starting location that
   is the squad member that was placed there. */
// @retail 0x272b70
long ai_index_resolve_actor(long ai_index)
{
	long actor_index = NONE;
	if (ai_index_get_type(ai_index) == _ai_index_type_actor)
	{
		actor_index = data_datum_index(g_actors, ai_index & 0xffff);
	}
	else if (ai_index_get_type(ai_index) == _ai_index_type_starting_location)
	{
		short squad_index = (short)((ai_index >> 16) & 0x3fff);
		short starting_location_index = (short)ai_index;
		if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_scenario)->squad_count)
		{
			s_scenario_squad *squad = &((s_scenario_squads_view *)g_scenario)->squads[(word)squad_index];
			if (starting_location_index >= 0 && starting_location_index < squad->starting_location_count)
			{
				s_scenario_starting_location *starting_location = &squad->starting_locations[starting_location_index];
				s_squad_actor_iterator iterator;
				squad_begin_member_walk(&iterator, squad_index);
				s_actor_datum *actor;
				while ((actor = squad_advance_member_cursor(&iterator)) != NULL)
				{
					if (actor->starting_location_name == starting_location->name)
					{
						actor_index = iterator.actor_index;
						break;
					}
				}
			}
		}
	}
	return actor_index;
}

/* The squad's vehicle that was placed at a starting location, or NONE. */
// @retail 0x272c90
long ai_find_starting_location_vehicle(long ai_index)
{
	long result = NONE;
	if ((ai_index & 0xc0000000) == 0xc0000000)
	{
		short squad_index = (short)((ai_index >> 16) & 0x3fff);
		short starting_location_index = (short)ai_index;
		if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_scenario)->squad_count)
		{
			s_scenario_squad *squad = &((s_scenario_squads_view *)g_scenario)->squads[(word)squad_index];
			if (starting_location_index >= 0 && starting_location_index < squad->starting_location_count)
			{
				s_scenario_starting_location *starting_location = &squad->starting_locations[starting_location_index];
				long object_index = squad_get((word)squad_index)->first_vehicle_index;
				while (object_index != NONE)
				{
					s_ai_script_squad_vehicle *vehicle = (s_ai_script_squad_vehicle *)ai_script_object_get(object_index);
					if (vehicle->starting_location_name == starting_location->name)
					{
						result = object_index;
						break;
					}
					object_index = vehicle->next_squad_vehicle_index;
				}
			}
		}
	}
	return result;
}

/* Starts a walk over the squad an ai index names, or the squads of a group and of the groups below it. The
   other types name no squads. */
// @retail 0x272d50
void ai_squad_iterator_new(long ai_index, s_ai_squad_iterator *iterator)
{
	if (ai_index_get_type(ai_index) == _ai_index_type_squad_group)
	{
		iterator->squad_group_index = ai_index & 0xffff;
		squad_group_begin_subtree_walk(&iterator->group_iterator, ai_index & 0xffff);
	}
	else if (ai_index_get_type(ai_index) == _ai_index_type_squad)
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = ai_index & 0xffff;
	}
	else
	{
		iterator->squad_group_index = NONE;
		iterator->next_squad_index = NONE;
	}
}

/* Starts a walk over the actors of a squad or squad group, or over the one actor that an actor or starting
   location index names. */
// @retail 0x272d90
void ai_actor_iterator_new(long ai_index, s_ai_actor_iterator *iterator)
{
	short type = (short)(ai_index_get_type(ai_index) & 3);
	iterator->single_actor = false;
	if (type == _ai_index_type_squad_group)
	{
		iterator->squad_group_index = ai_index & 0xffff;
		squad_group_begin_subtree_walk(&iterator->group_iterator, ai_index & 0xffff);
		squad_group_advance_subtree_cursor(&iterator->group_iterator);
		iterator->squad_index = iterator->group_iterator.squad_index;
		squad_begin_member_walk(&iterator->squad_member_iterator, iterator->squad_index);
		iterator->actor_index = NONE;
	}
	else if (type == _ai_index_type_squad)
	{
		iterator->squad_group_index = NONE;
		iterator->squad_index = ai_index & 0xffff;
		iterator->actor_index = NONE;
		squad_begin_member_walk(&iterator->squad_member_iterator, ai_index & 0xffff);
	}
	else if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		iterator->squad_index = NONE;
		iterator->squad_group_index = NONE;
		iterator->actor_index = ai_index_resolve_actor(ai_index);
		iterator->single_actor = true;
	}
	else
	{
		iterator->squad_index = NONE;
		iterator->squad_group_index = NONE;
		iterator->actor_index = NONE;
	}
}

/* Returns the next actor and stores its index in the iterator. Returns NULL at the end. */
// @retail 0x272e20
s_actor_datum *ai_actor_iterator_next(s_ai_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	while (iterator->squad_index != NONE)
	{
		actor = squad_advance_member_cursor(&iterator->squad_member_iterator);
		iterator->actor_index = iterator->squad_member_iterator.actor_index;
		if (actor)
			return actor;
		iterator->actor_index = NONE;
		if (iterator->squad_group_index == NONE)
			return actor;
		s_squad_datum *squad = squad_group_advance_subtree_cursor(&iterator->group_iterator);
		iterator->squad_index = iterator->group_iterator.squad_index;
		if (!squad)
			return NULL;
		squad_begin_member_walk(&iterator->squad_member_iterator, iterator->squad_index);
		actor = NULL;
	}
	if (iterator->single_actor)
	{
		if (iterator->actor_index != NONE)
			actor = actor_datum_get(iterator->actor_index);
		iterator->single_actor = false;
		return actor;
	}
	return NULL;
}

long object_list_create(void);
void object_list_prepend(long list_index, long object_index);

struct s_ai_script_object_list
{
	byte unknown00[6];
	short count;
	long first_reference_index;
};

/* Prepends a swarm creature to the script list. The count rises even if allocation fails. */
inline void ai_script_object_list_add(long list_index, long object_index)
{
	s_ai_script_object_list *list = &((s_ai_script_object_list *)g_object_list_headers->data)[list_index & 0xffff];
	long reference_index = record_pool_allocate(g_object_list_references);
	if (reference_index != NONE)
	{
		s_script_object_reference *reference = (s_script_object_reference *)(g_object_list_references->data + (reference_index & 0xffff) * g_object_list_references->size);
		reference->object_index = object_index;
		reference->next_reference_index = list->first_reference_index;
		list->first_reference_index = reference_index;
	}
	list->count++;
}

// Creates a script object list of the units and swarm creatures of the selected actors. NONE if there is no
// ai index or no free list.
// @retail 0x272ea0
long __stdcall ai_build_object_list(long ai_index)
{
	/* Read through a pointer to match the original's code. */
	long const *const selection_pointer = &ai_index;
	long list_index = NONE;
	if (*selection_pointer != NONE)
	{
		list_index = object_list_create();
		if (list_index != NONE)
		{
			s_ai_actor_iterator iterator;
			ai_actor_iterator_new(*selection_pointer, &iterator);
			s_actor_datum *actor;
			while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
			{
				if (actor->unit_index != NONE)
					object_list_prepend(list_index, actor->unit_index);
				if (actor->perception_index != NONE)
				{
					s_ai_object_iterator object_iterator;
					object_iterator.next_index = perception_get(actor->perception_index)->object_index;
					object_iterator.index = NONE;
					while (swarm_creature_iterator_next(&object_iterator))
						ai_script_object_list_add(list_index, object_iterator.index);
				}
			}
		}
	}
	return list_index;
}

/* the type of an object and the actor of a unit */
struct s_ai_script_unit
{
	byte unknown000[0xaa];
	byte object_type;
	byte unknown0ab[0x12c - 0xab];
	long actor_index;
};

/* The ai index of the actor that controls a unit. 0xc3e703e7, starting location 999 of squad 999, stands for
   none. */
// @retail 0x272ff0
long ai_get_unit_actor_reference(long object_index)
{
	if (object_index != NONE)
	{
		s_ai_script_unit *unit = (s_ai_script_unit *)ai_script_object_get(object_index);
		if ((1 << unit->object_type) & 3)
		{
			long actor_index = unit->actor_index;
			if (actor_index != NONE)
				return (actor_index & 0xffff) | 0x80000000;
		}
	}
	return 0xc3e703e7;
}

/* the clumps (g_clumps), 0x50 bytes each */
struct s_ai_script_clump_object
{
	byte unknown00[0x3c];
	bool needs_cleanup;
	byte unknown3d[0x50 - 0x3d];
};

void __stdcall actor_release_and_unlink(long index, bool value);

/* an object, or NULL for NONE */
inline s_slot_object_view *object_get_or_null(long object_index)
{
	return object_index == NONE ? NULL : object_get(object_index);
}

/* Releases the actors of the objects in an object list, so that the ai no longer controls these objects. */
// @retail 0x273150
void ai_detach_list_actors(long list_index)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);

	while (object_index != NONE)
	{
		s_slot_object_view *object = object_get_or_null(object_index);

		if (object->actor_index != NONE)
			actor_release_and_unlink(object->actor_index, 0);
		object_index = script_list_advance_reference(&reference_index);
	}
}

/* Sets or clears the flag (0x4000) that keeps an object from dying. */
inline void ai_script_object_set_flag10a_14(long object_index, bool flag)
{
	if (object_index != NONE)
	{
		word *flags = &ai_script_object_get(object_index)->vitality_status;
		if (flag)
			*flags |= 0x4000;
		else
			*flags &= ~0x4000;
	}
}

/* Keeps the units of the actors an ai index names from dying, or lets them die again. For a swarm this goes
   for each of its creatures. */
// @retail 0x273200
void ai_set_death_prevention(long ai_index, bool flag)
{
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		if (actor->unit_index != NONE)
		{
			ai_script_object_set_flag10a_14(actor->unit_index, flag);
		}
		else if (actor->perception_index != NONE)
		{
			s_ai_object_iterator object_iterator;

			object_iterator.next_index = perception_get(actor->perception_index)->object_index;
			object_iterator.index = NONE;
			while (swarm_creature_iterator_next(&object_iterator))
				ai_script_object_set_flag10a_14(object_iterator.index, flag);
		}
	}
}

bool object_is_at_vitality_floor(long object_index);

/* Returns true if every unit or swarm creature checked has death protection and body vitality at or
   below 0.0002. Protection can come from the object or its damage definition. An empty selection passes. */
// @retail 0x2732e0
bool ai_is_at_vitality_floor(long ai_index)
{
	bool result = true;
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		if (actor->unit_index != NONE)
		{
			result = object_is_at_vitality_floor(actor->unit_index);
		}
		else if (actor->perception_index != NONE)
		{
			s_ai_object_iterator object_iterator;

			object_iterator.next_index = perception_get(actor->perception_index)->object_index;
			object_iterator.index = NONE;
			while (swarm_creature_iterator_next(&object_iterator))
			{
				result = object_is_at_vitality_floor(object_iterator.index);
				if (!result)
					break;
			}
		}
		if (!result)
			break;
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

/* the unit flags that scripts set for the ai */
struct s_ai_script_unit_flags
{
	byte unknown000[0x134];
	dword : 7;
	dword is_ignored : 1;
	dword has_target_priority_bonus : 1;
	dword : 23;
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);

/* Makes the ai ignore the units of an object list, or notice them again. */
// @retail 0x275160
void ai_set_units_ignored(long list_index, bool flag)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_ai_script_unit_flags *unit = (s_ai_script_unit_flags *)object_try_get(object_index, 3);
		if (unit)
		{
			if (flag)
				unit->is_ignored = true;
			else
				unit->is_ignored = false;
		}
		object_index = script_list_advance_reference(&reference_index);
	}
}

/* Gives the units of an object list a higher priority as targets, or takes it away. */
// @retail 0x275270
void ai_set_target_priority_bonus(long list_index, bool flag)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_ai_script_unit_flags *unit = (s_ai_script_unit_flags *)object_try_get(object_index, 3);
		if (unit)
		{
			if (flag)
				unit->has_target_priority_bonus = true;
			else
				unit->has_target_priority_bonus = false;
		}
		object_index = script_list_advance_reference(&reference_index);
	}
}

// Allows or prevents cleanup of selected actors out of view. Only enabling cleanup flags their clumps
// for review.
// @retail 0x2738a0
void ai_set_cleanup_eligibility(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		s_actor_datum *actor = ai_actor_iterator_next(&iterator);
		while (actor)
		{
			actor->is_cleanup_eligible = flag;
			if (flag && actor->clump_object_index != NONE)
				((s_ai_script_clump_object *)g_clumps->data)[actor->clump_object_index & 0xffff].needs_cleanup = true;
			actor = ai_actor_iterator_next(&iterator);
		}
	}
}

inline void squad_set_flag1(long squad_index, bool flag)
{
	if (g_ai_shared_state->active)
		squad_get(squad_index)->is_deaf = flag;
}

inline void squad_set_flag0(long squad_index, bool flag)
{
	if (g_ai_shared_state->active)
		squad_get(squad_index)->is_blind = flag;
}

// Makes the selected squads deaf, or lets them hear again.
// @retail 0x273900
void ai_suppress_squad_hearing(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new_inline(&iterator, ai_index);
		while (ai_squad_iterator_next(&iterator))
		{
			if (g_ai_shared_state->active)
			{
				s_squad_datum *squad = squad_get(iterator.squad_index);
				if (flag) squad->is_deaf = true;
				else squad->is_deaf = false;
			}
		}
	}
}

PRIVATE __forceinline void squad_set_perception_suppressed(s_squad_datum *squad, bool is_suppressed)
{
    if (is_suppressed)
        squad->is_blind = true;
    else
        squad->is_blind = false;
}

// Makes the selected squads or a single actor blind, or lets them see again.
// @retail 0x2739d0
void ai_set_perception_suppressed(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		switch (ai_index_get_type(ai_index))
		{
		case _ai_index_type_squad:
		case _ai_index_type_squad_group:
		{
			s_ai_squad_iterator iterator;
			ai_squad_iterator_new(ai_index, &iterator);
			while (ai_squad_iterator_next(&iterator))
				{
                if (g_ai_shared_state->active)
                    squad_set_perception_suppressed(squad_get(iterator.squad_index), flag);
            }
			break;
		}
		case _ai_index_type_actor:
		case _ai_index_type_starting_location:
		{
			long actor_index = ai_index_resolve_actor(ai_index);
			if (actor_index != NONE)
				actor_datum_get(actor_index)->is_blind = flag;
			break;
		}
		}
	}
}

/* seconds in game ticks, rounded to the nearest */
inline long ai_seconds_to_ticks_round(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

/* The clumps (g_clumps, 0x50 bytes), the props a clump knows (g_props, 0xc4 bytes) and the references that
   its actors have to each prop (g_prop_references, 0x3c bytes). In a reference, state is the type of the last
   event the actor noticed from the object and timer the ticks for which that counts. */
struct s_ai_clump_prop_list
{
	byte unknown00[0x14];
	long first_prop_index;
	byte unknown18[0x50 - 0x18];
};

struct s_ai_script_target_prop
{
	byte unknown00[8];
	long object_index;
	byte unknown0c[0x14 - 0xc];
	long next_prop_index;
	long first_member_index;
	long actor_index;
	byte unknown20[0xc4 - 0x20];
};

struct s_ai_prop_event_view
{
	byte unknown00[4];
	long actor_index;
	byte unknown08[0x1c - 8];
	short state;
	short timer;
	byte unknown20[0x34 - 0x20];
	long next_member_index;
	byte unknown38[0x3c - 0x38];
};

inline bool bit_vector_test(dword const *vector, long bit)
{
	return (vector[bit >> 5] & (1 << (bit & 31))) != 0;
}

inline void bit_vector_set(dword *vector, long bit, bool value)
{
	dword *word = &vector[bit >> 5];
	if (value)
		*word |= 1 << (bit & 31);
	else
		*word &= ~(1 << (bit & 31));
}

/* squad_advance_member_cursor, which the original has inline here */
static inline s_actor_datum *squad_actor_iterator_next_inlined(s_squad_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
	{
		actor = actor_datum_get(iterator->next_actor_index);
		iterator->actor_index = iterator->next_actor_index;
		iterator->next_actor_index = actor->next_actor_index;
	}
	return actor;
}

/* Records a type 3 event for five seconds on each squad member's existing reference to the object.
   This gives the event detection level 3. Only a squad index is accepted. */
// @retail 0x273d30
void ai_reveal_object_to_squad(long ai_index, long object_index)
{
	if (!(ai_index & 0xc0000000))
	{
		dword clump_bits[1];
		s_squad_actor_iterator iterator;
		s_actor_datum *actor;

		clump_bits[0] = 0;
		long squad_index = ai_index & 0xffff;
		squad_begin_member_walk(&iterator, squad_index);
		while ((actor = squad_actor_iterator_next_inlined(&iterator)) != NULL)
		{
			long clump_index = actor->clump_object_index;
			if (clump_index == NONE)
				continue;
			if (bit_vector_test(clump_bits, clump_index & 0xffff))
				continue;
			bit_vector_set(clump_bits, clump_index & 0xffff, true);

			long prop_index = ((s_ai_clump_prop_list *)g_clumps->data)[clump_index & 0xffff].first_prop_index;
			while (prop_index != NONE)
			{
				s_ai_script_target_prop *prop = &((s_ai_script_target_prop *)g_props->data)[prop_index & 0xffff];
				if (prop->object_index == object_index)
				{
					long member_index = prop->first_member_index;
					while (member_index != NONE)
					{
						s_ai_prop_event_view *member = &((s_ai_prop_event_view *)g_prop_references->data)[member_index & 0xffff];
						if (actor_datum_get(member->actor_index)->squad_index == squad_index)
						{
							member->state = 3;
							member->timer = (short)ai_seconds_to_ticks_round(5.0f);
						}
						member_index = member->next_member_index;
					}
				}
				prop_index = prop->next_prop_index;
			}
		}
	}
}

// Enables or disables the behavior that approaches a target and adjusts spacing at close range.
// @retail 0x273ef0
void ai_set_close_approach(long ai_index, bool flag)
{
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		actor->use_close_approach = flag;
		actor = ai_actor_iterator_next(&iterator);
	}
}

void actor_request_death(long actor_index, bool flag, bool keep);
bool actor_toggle_unit_cloaking(long actor_index, bool flag);
bool actor_is_engaged_in_combat(long actor_index);

/* the actor that is being updated, or NONE */
long g_ai_current_actor_index = NONE;

// Kills the units and swarms of the selected actors, silently if flag is set. Their actors are released,
// except the one that is being updated.
// @retail 0x273670
void ai_kill_selected_actors(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(&iterator))
			actor_request_death(iterator.actor_index, flag, iterator.actor_index == g_ai_current_actor_index);
	}
}

void squad_spawn(short value, long type, short a, bool b, bool c);
void squad_board_transport_vehicles(long squad_index, long other_squad_index);

/* Spawns the squads an ai index names, or one actor at a starting location, and records what was spawned
   last: the ai index, or for a starting location its squad. */
// @retail 0x273480
void ai_spawn_selection(long ai_index)
{
	if (ai_index != NONE)
	{
		long type = ai_index_get_type(ai_index);
		if (type == _ai_index_type_squad || type == _ai_index_type_squad_group)
		{
			s_ai_squad_iterator iterator;
			ai_squad_iterator_new_inline(&iterator, ai_index);
			while (ai_squad_iterator_next(&iterator))
				squad_spawn(NONE, iterator.squad_index, NONE, 0, 1);
			g_ai_shared_state->last_spawned_index = ai_index;
		}
		else if (type == _ai_index_type_starting_location)
		{
			short squad_index = (short)((ai_index >> 16) & 0x3fff);
			short starting_location_index = (short)ai_index;
			if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_scenario)->squad_count &&
				starting_location_index >= 0 &&
				starting_location_index < ((s_scenario_squads_view *)g_scenario)->squads[(word)squad_index].starting_location_count)
			{
				squad_spawn(1, squad_index, ai_index, 0, 1);
				g_ai_shared_state->last_spawned_index = (word)squad_index;
			}
		}
	}
}

/* For an unassigned actor, squad_index names the squad it is waiting to rejoin. */
struct s_actor_squad_transfer_view
{
	byte unknown000[0x20];
	long next_actor_index;
	byte unknown024[0x34 - 0x24];
	long squad_index;
};

void actor_reassign_squad_membership(long actor_index, short squad_index);
bool squad_is_in_group(long squad_index, long squad_group_index);

// Checks whether an ai index names the given squad or a group that contains it. Never true for an actor or a
// starting location.
// @retail 0x272c40
bool ai_index_has_squad(long ai_index, long squad_index)
{
	bool result = false;
	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_squad:
		result = squad_index == (ai_index & 0xffff);
		break;
	case _ai_index_type_squad_group:
		result = squad_is_in_group(squad_index, ai_index & 0xffff);
		break;
	case _ai_index_type_actor:
		result = false;
		break;
	case _ai_index_type_starting_location:
		result = false;
		break;
	}
	return result;
}

void squad_assign_vehicle(long squad_index, long vehicle_index);
void squad_initialize_orders_and_activity(long squad_index);
void squad_update_pending_statistics(void);

/* Moves the actors and vehicles an ai index names into a squad. Unassigned actors that wait to join one of
   the named squads again wait for the new squad instead. */
// @retail 0x274140
void ai_transfer_to_squad(long ai_index, long squad_index)
{
	short actor_count = 0;
	s_ai_squad_iterator squad_cursor;
	s_ai_actor_iterator actor_cursor;
	ai_actor_iterator_new(ai_index, &actor_cursor);
	while (ai_actor_iterator_next(&actor_cursor))
	{
		actor_reassign_squad_membership(actor_cursor.actor_index, squad_index);
		actor_count++;
	}

	long actor_index = g_ai_shared_state->first_unassigned_actor_index;
	while (actor_index != NONE)
	{
		s_actor_squad_transfer_view *actor = (s_actor_squad_transfer_view *)actor_datum_get(actor_index);
		if (actor->squad_index != NONE)
		{
			bool in_ai = false;
			switch (ai_index_get_type(ai_index))
			{
			case _ai_index_type_squad:
				in_ai = actor->squad_index == (ai_index & 0xffff);
				break;
			case _ai_index_type_squad_group:
				in_ai = squad_is_in_group(actor->squad_index, ai_index & 0xffff);
				break;
			case _ai_index_type_actor:
			case _ai_index_type_starting_location:
				in_ai = false;
				break;
			}
			if (in_ai)
				actor->squad_index = squad_index;
		}
		actor_index = actor->next_actor_index;
	}

	s_squad_datum *squad;
	ai_squad_iterator_new_inline(&squad_cursor, ai_index);
	while ((squad = ai_squad_iterator_next(&squad_cursor)) != NULL)
	{
		long vehicle_index = squad->first_vehicle_index;
		while (vehicle_index != NONE)
		{
			long next_vehicle_index = ((s_ai_script_squad_vehicle *)((s_object_header_view *)g_object_headers->data)[vehicle_index & 0xffff].object)->next_squad_vehicle_index;
			squad_assign_vehicle(squad_index, vehicle_index);
			vehicle_index = next_vehicle_index;
		}
	}

	if (actor_count > 0 && squad_index != NONE)
		squad_initialize_orders_and_activity(squad_index);
	squad_update_pending_statistics();
}

/* Spawns the squads an ai index names and loads their actors and vehicles into the vehicles of another squad.
   Does nothing unless squad_ai_index names a squad. */
// @retail 0x2735c0
void ai_spawn_aboard_transports(long ai_index, long squad_ai_index)
{
	if (ai_index != NONE && squad_ai_index != NONE && !(squad_ai_index & 0xc0000000))
	{
		long target_squad_index = squad_ai_index & 0xffff;
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		while (ai_squad_iterator_next(&iterator))
		{
			squad_spawn(NONE, iterator.squad_index, NONE, 0, 1);
			squad_board_transport_vehicles(target_squad_index, iterator.squad_index);
		}
		g_ai_shared_state->last_spawned_index = ai_index;
	}
}

// Starts or stops active camouflage on the units of the selected actors.
// @retail 0x273eb0
void ai_set_active_camouflage(long ai_index, bool flag)
{
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		actor_toggle_unit_cloaking(iterator.actor_index, flag);
}

// Returns the stored combatant count for a squad or group, counting swarm creatures individually.
// An actor or starting location returns 1 if the resolved actor is in combat and 0 otherwise.
// @retail 0x274090
short ai_get_combatant_count(long ai_index)
{
	short result = 0;

	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_actor:
	case _ai_index_type_starting_location:
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE && actor_is_engaged_in_combat(actor_index))
			result = 1;
		break;
	}
	case _ai_index_type_squad:
	{
		long squad_index = ai_index & 0xffff;
		if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_scenario)->squad_count)
			result = squad_get(squad_index)->combatant_count;
		break;
	}
	case _ai_index_type_squad_group:
	{
		long squad_group_index = ai_index & 0xffff;
		if (squad_group_index >= 0 && squad_group_index < ((s_scenario_squads_view *)g_scenario)->squad_group_count)
			result = squad_group_get(squad_group_index)->combatant_count;
		break;
	}
	}
	return result;
}

/* the actor fields for switching its thinking off and on */
struct s_actor_control_reset_view
{
	byte unknown000[7];
	bool is_swarm;
	bool needs_reactivation;
	byte unknown009[0x18 - 9];
	long unit_index;
	long perception_index;
	byte unknown020[0x84 - 0x20];
	short activity_mode;
};

void swarm_reset_orientations(long field_1c);
void actor_neutralize_unit_controls(long unit_index);

inline void actor_reset_movement_controls(long actor_index)
{
	s_actor_control_reset_view *actor = (s_actor_control_reset_view *)actor_datum_get(actor_index);
	if (actor->is_swarm && actor->perception_index != NONE)
		swarm_reset_orientations(actor->perception_index);
	else
		actor_neutralize_unit_controls(actor->unit_index);
	actor->needs_reactivation = true;
}

/* Stops an actor's thinking (activity mode 0) and lets go of its controls, or starts it again (mode 3). */
inline void actor_set_braindead(long actor_index, bool flag)
{
	s_actor_control_reset_view *actor = (s_actor_control_reset_view *)actor_datum_get(actor_index);
	if (flag)
	{
		actor->activity_mode = 0;
		actor_reset_movement_controls(actor_index);
	}
	else if (actor->activity_mode == 0)
	{
		actor->activity_mode = 3;
	}
}

/* Stops the thinking of the actors an ai index names, or starts it again. */
// @retail 0x274e70
void ai_set_actors_braindead(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		/* The pointer and the reference match the original's code. */
		s_ai_actor_iterator *iterator_pointer = &iterator;
		s_ai_actor_iterator *const *iterator_reference = &iterator_pointer;
		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(*iterator_reference))
		{
			long actor_index = iterator.actor_index;
			/* The original stores this copy and never reads it. */
			volatile long stored_actor_index = actor_index;
			actor_set_braindead(actor_index, flag);
		}
	}
}

/* Stops or restarts thinking for actors controlling listed units and their immediate unit children. */
// @retail 0x274f30
void ai_set_list_braindead(long list_index, bool flag)
{
	long reference_index;
	long object_index = object_list_get_first_inlined(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_slot_object_view *unit = (s_slot_object_view *)object_try_get(object_index, 3);
		if (unit)
		{
			if (unit->actor_index != NONE)
				actor_set_braindead(unit->actor_index, flag);
			long child_index = unit->first_child_index;
			while (child_index != NONE)
			{
				s_slot_object_view *child = object_get(child_index);
				if (((1 << child->type) & 3) && child->actor_index != NONE)
					actor_set_braindead(child->actor_index, flag);
				child_index = child->next_object_index;
			}
		}
		object_index = script_list_advance_reference(&reference_index);
	}
}

void __stdcall squad_set_orders(long squad_index, short index, long flag);
void __stdcall squad_group_propagate_orders(long squad_group_index, short index, long flag);

struct s_scenario_order_count_view
{
	byte unknown000[0x240];
	long count;
};

// Gives an order of the scenario to a squad or squad group. An ai index of any type but squad is taken as a
// group.
// @retail 0x275cb0
void ai_assign_orders(long ai_index, short index)
{
	long squad_index = NONE;
	long squad_group_index = NONE;

	if (!(ai_index & 0xc0000000))
		squad_index = ai_index & 0xffff;
	else
		squad_group_index = ai_index & 0xffff;

	if (index >= 0 && index < ((s_scenario_order_count_view *)g_scenario)->count)
	{
		if (squad_index != NONE)
			squad_set_orders(squad_index, index, true);
		else if (squad_group_index != NONE)
			squad_group_propagate_orders(squad_group_index, index, true);
	}
}

/* the scenario's squads and the list of characters that their entry_index picks from */
struct s_squad_character_assignment
{
	byte unknown00[0x20];
	dword flags;
	byte unknown24[0x36 - 0x24];
	short entry_index;
	byte unknown38[0x74 - 0x38];
};

struct s_scenario_character_reference
{
	long unknown0;
	long index;
};

struct s_scenario_squad_characters
{
	byte unknown000[0x160];
	long squad_count;
	s_squad_character_assignment *squads;
	byte unknown168[0x17c - 0x168];
	s_scenario_character_reference *entries;
};

long __stdcall actor_initialize_unit_controller(long entry_index, long squad_index, long unit_index, bool flag);
void squad_update_pending_statistics(void);

/* Gives a unit an actor of the squad's character and puts that actor into the squad. */
// @retail 0x273040
void ai_attach_unit_to_squad(long unit_index, long squad_index)
{
	s_scenario_squad_characters *scenario = (s_scenario_squad_characters *)g_scenario;

	if (g_ai_shared_state->active && unit_index != NONE && squad_index != NONE)
	{
		long index = squad_index & 0xffff;
		if (index >= 0 && index < scenario->squad_count)
		{
			s_squad_character_assignment *squad = &scenario->squads[index & 0xffff];
			if (squad->entry_index != NONE)
			{
				s_scenario_character_reference const *const &entry = &scenario->entries[squad->entry_index];
				long entry_index = entry->index;
				if (entry_index != NONE)
				{
					actor_initialize_unit_controller(entry_index, index, unit_index, (bool)((squad->flags >> 10) & 1));
					squad_update_pending_statistics();
				}
			}
		}
	}
}

/* Assigns an actor from the squad to each unit in a script object list. */
// @retail 0x2730c0
void ai_attach_list_to_squad(long list_index, long squad_index)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		ai_attach_unit_to_squad(object_index, squad_index);
		object_index = script_list_advance_reference(&reference_index);
	}
}

/* squad_begin_member_walk, which the original has inline here */
static inline void squad_actor_iterator_new_inlined(s_squad_actor_iterator *iterator, long squad_index)
{
	if (g_ai_shared_state->active)
	{
		iterator->squad_index = squad_index;
		iterator->actor_index = NONE;
		if (squad_index == NONE)
			iterator->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
		else
			iterator->next_actor_index = squad_get(squad_index)->first_actor_index;
	}
}

/* the team fields of the squads, actors and units */
struct s_ai_squad_team_view
{
	byte unknown00[0x76];
	byte team;
};

struct s_ai_actor_team_view
{
	byte unknown000[7];
	bool is_swarm;
	byte unknown008[0x18 - 8];
	long unit_index;
	long perception_index;
	long next_actor_index;
	short team;
};

struct s_ai_unit_team_view
{
	byte unknown000[0x138];
	short team;
};

void swarm_set_team(long field_1c, short team);
void ai_refresh_prop_teams(void);

/* Sets the team of the squads an ai index names, of their actors and of the units and swarms of these. Does
   nothing for an actor or a starting location. */
// @retail 0x275b60
void ai_set_squad_team(long ai_index, short team)
{
	if (((dword)ai_index & 0xc0000000) <= 0x40000000 && ai_index != NONE && team != NONE)
	{
		s_ai_squad_iterator iterator;
		s_squad_datum *squad;

		ai_squad_iterator_new(ai_index, &iterator);
		while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		{
			s_squad_actor_iterator field_10;
			s_actor_datum *actor;

			((s_ai_squad_team_view *)squad)->team = (byte)team;
			squad_actor_iterator_new_inlined(&field_10, iterator.squad_index);
			while ((actor = squad_actor_iterator_next_inlined(&field_10)) != NULL)
			{
				s_ai_actor_team_view *actor_view = (s_ai_actor_team_view *)actor_datum_get(field_10.actor_index);
				actor_view->team = team;
				if (actor_view->is_swarm)
				{
					swarm_set_team(actor_view->perception_index, team);
				}
				else if (actor_view->unit_index != NONE)
				{
					((s_ai_unit_team_view *)object_header_get(actor_view->unit_index)->object)->team = team;
				}
			}
		}
		ai_refresh_prop_teams();
	}
}

short ai_trigger_find_by_name(char const *name);
bool ai_trigger_is_true(short trigger_index, long squad_index, long squad_group_index);

/* Whether the trigger with a given name holds for the squad or squad group an ai index names. False if there
   is no such trigger or the index is of another type. */
// @retail 0x275d10
bool ai_named_trigger_is_true(char const *name, long ai_index)
{
	volatile bool result = false;
	long trigger_index = ai_trigger_find_by_name(name);

	if (trigger_index != NONE && ai_index != NONE)
	{
		if (ai_index_get_type(ai_index) == _ai_index_type_squad)
			return ai_trigger_is_true((short)trigger_index, ai_index & 0xffff, NONE);
		else if (ai_index_get_type(ai_index) == _ai_index_type_squad_group)
			return ai_trigger_is_true((short)trigger_index, NONE, ai_index & 0xffff);
	}
	return result;
}

/* For squads, mode 0 counts all units, mode 1 counts swarm creatures and other modes count the rest.
   A single resolved actor counts as 1 in every mode. Optional outputs give the actor count and mean
   vitality (1 is full). In squad averages each swarm counts once, using current versus initial size. */
// @retail 0x273f30
long ai_get_population_statistics(long ai_index, short mode, long *actor_count, real *average_vitality)
{
	long result = 0;
	long count = 0;
	real vitality = 0.0f;
	if ((short)(ai_index_get_type(ai_index) & 3) == _ai_index_type_actor || (short)(ai_index_get_type(ai_index) & 3) == _ai_index_type_starting_location)
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE)
		{
			s_actor_datum *actor = actor_datum_get(actor_index);
			vitality = ai_script_object_get(actor->unit_index)->body_vitality;
			result = 1;
			count = 1;
		}
	}
	else
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		s_squad_datum *squad;
		while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		{
			switch (mode)
			{
			case 0:
				result += squad->unit_count;
				break;
			case 1:
				result += squad->swarm_creature_count;
				break;
			default:
				result += squad->unit_count - squad->swarm_creature_count < 0 ? 0 : squad->unit_count - squad->swarm_creature_count;
				break;
			}
			count += squad->actor_count;
			vitality += squad->actor_count * squad->average_vitality;
		}
	}
	if (actor_count)
		*actor_count = count;
	if (average_vitality)
	{
		if (count > 0)
			*average_vitality = vitality / count;
		else
			*average_vitality = 0.0f;
	}
	return result;
}

void game_allegiance_set(short team_a, short team_b, bool team_b_provokes, bool team_a_provokes,
	short incident_threshold, short incident_decay_ticks);

/* Makes two teams allies. An alliance with the player's team (1) breaks after five incidents that the
   player's side causes. The decay time for incidents is 10, 15, 40 or 90 seconds, by difficulty. */
// @retail 0x2742f0
void ai_create_team_alliance(short team_a, short team_b)
{
	if (team_a != NONE && team_b != NONE)
	{
		short ai_team = NONE;
		short incident_threshold = NONE;
		short incident_decay_ticks = NONE;
		bool player_alliance = false;

		if (team_a == 1)
			ai_team = team_b;
		else if (team_b == 1)
			ai_team = team_a;
		if (ai_team != NONE)
		{
			real decay_seconds[4] = { 10.0f, 15.0f, 40.0f, 90.0f };
			long difficulty;

			if (g_current_game_options->state == 1)
				difficulty = g_current_game_options->difficulty;
			else
				difficulty = 1;
			player_alliance = true;
			incident_threshold = 5;
			incident_decay_ticks = (short)ai_seconds_to_ticks_round(decay_seconds[(short)difficulty]);
		}
		game_allegiance_set(team_a, team_b, player_alliance && team_a == ai_team, player_alliance && team_b == ai_team,
			incident_threshold, incident_decay_ticks);
	}
}

/* an actor that may board a vehicle; busy means that it is on its way into one already */
struct s_vehicle_load_candidate
{
	long actor_index;
	real distance_squared;
	bool busy;
};

/* the state of the behavior that gets into a vehicle (type 0x4c) */
struct s_vehicle_enter_slot
{
	short type;
	byte unknown02[0x1c - 0x2];
	long vehicle_index;
	short seat_index;
	byte requires_reach_check : 1;
	byte unknown22_1 : 2;
	byte can_change_seats : 1;
	byte unknown22_4 : 1;
	byte has_vehicle_target : 1;
	byte is_entry_forced : 1;
	byte unknown22_7 : 1;
	byte unknown23[0x28 - 0x23];
	real near_radius;
	real far_radius;
	byte unknown30[0x40 - 0x30];
};

struct s_slot;
struct s_object;
point3f *object_get_world_position(long object_index, point3f *result);
s_object *object_try_get(long object_index, dword type_mask);
long vehicle_get_outermost(long object_index);
long unit_collect_filtered_seats(long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results, long maximum_count);
short actor_behavior_find_level(long owner_index, short type);
bool actor_behavior_start_at_level(long index, short type, s_slot *data, short slot);
bool unit_request_by_type(long unit_index, long type);

real distance_sq3f(point3f const *a, point3f const *b);

/* the seats in a unit's tag */
struct s_unit_driver_seat_definition
{
	byte unknown000[0x1c8];
	long seat_count;
	s_unit_seat_definition *seats;
};

struct s_vehicle_seat_lookup_view
{
	long definition_index;
};

/* The first seat of a vehicle from which it is steered, or NONE. */
// @retail 0x274400
short vehicle_driver_seat_index(long vehicle_index)
{
	s_vehicle_seat_lookup_view *vehicle = (s_vehicle_seat_lookup_view *)((s_object_header_view *)g_object_headers->data)[vehicle_index & 0xffff].object;
	s_unit_driver_seat_definition *definition = (s_unit_driver_seat_definition *)g_tag_instances[vehicle->definition_index & 0xffff].bytes;
	short result = NONE;

	for (short seat_index = 0; seat_index < definition->seat_count; seat_index++)
	{
		s_unit_seat_definition *seat = &definition->seats[seat_index];
		if (TEST_FIELD_BIT(seat->flags.can_steer))
		{
			result = seat_index;
			break;
		}
	}
	return result;
}

/* Sorts the candidates that are not busy first, and each kind from near to far. */
// @retail 0x274a10
PRIVATE int __cdecl vehicle_load_candidate_compare(void const *a, void const *b)
{
	s_vehicle_load_candidate const *candidate_a = (s_vehicle_load_candidate const *)a;
	s_vehicle_load_candidate const *candidate_b = (s_vehicle_load_candidate const *)b;

	if (candidate_a->busy != candidate_b->busy)
		return candidate_a->busy ? 1 : -1;
	if (candidate_b->distance_squared > candidate_a->distance_squared)
		return -1;
	if (candidate_a->distance_squared > candidate_b->distance_squared)
		return 1;
	return 0;
}

/* Puts a unit into a seat at once, without the animation for getting in (request 0x1c). */
PRIVATE __forceinline bool unit_request_immediate_boarding(long unit_index, s_object_seat const *seat, s_unit_request *request)
{
	request->type = 0x1c;
	request->vehicle_entry.object_index = seat->object_index;
	request->vehicle_entry.seat_index = seat->seat_index;
	request->vehicle_entry.skips_entry_animation = true;
	request->vehicle_entry.forces_seat_entry = false;
	return unit_request_dispatch(unit_index, request);
}

/* Assigns compatible empty seats in driver, gunner, passenger, then boarding order. Actors already
   boarding choose last. Each group chooses nearest first. Riders first request exit from other vehicles.
   With load set, entry skips the animation. Otherwise actors approach and enter using behavior 0x4c. */
// @retail 0x274a50
void ai_load_vehicle(long ai_index, long vehicle_index, long filter_range, bool load)
{
	if (ai_index != NONE && object_try_get(vehicle_index, 3))
	{
		short candidate_count = 0;
		long unit_index = vehicle_get_outermost(vehicle_index);
		point3f position;
		s_object_seat seats[64];
		s_vehicle_load_candidate candidates[64];
		short seat_count;
		struct { s_vehicle_enter_slot slot; s_ai_actor_iterator iterator; } walk;

		object_get_world_position(unit_index, &position);
		seat_count = unit_collect_filtered_seats(unit_index, filter_range, 4, 2, seats, sizeof(seats) / sizeof(seats[0]));
		if (seat_count > 0)
		{
			s_actor_datum *actor;

			ai_actor_iterator_new(ai_index, &walk.iterator);
			while ((actor = ai_actor_iterator_next(&walk.iterator)) != NULL)
			{
				if (actor->vehicle_index != unit_index && candidate_count < sizeof(candidates) / sizeof(candidates[0]))
				{
					vector3f vector;

					candidates[candidate_count].actor_index = walk.iterator.actor_index;
					vector3d_from_points3d(&actor->position, &position, &vector);
					candidates[candidate_count].distance_squared = length_sq3f(&vector);
					candidates[candidate_count].busy = actor_behavior_find_level(walk.iterator.actor_index, 0x4c) != NONE;
					candidate_count++;
				}
			}

			qsort(candidates, candidate_count, sizeof(s_vehicle_load_candidate), vehicle_load_candidate_compare);
			for (short candidate_index = 0; candidate_index < candidate_count; candidate_index++)
			{
				s_vehicle_load_candidate *candidate = &candidates[candidate_index];
				s_actor_datum *candidate_actor = actor_datum_get(candidate->actor_index);
				real best_score = 0.0f;
				short best_seat_index = NONE;

				for (short seat_index = 0; seat_index < seat_count; seat_index++)
				{
					s_object_seat *seat = &seats[seat_index];

					if (seat->object_index != NONE && seat->seat_index != NONE &&
						unit_is_seat_compatible(candidate_actor->unit_index, seat->object_index, seat->seat_index))
					{
						real score;

						if (TEST_FIELD_BIT(seat->definition->flags.can_steer))
							score = 3.0f;
						else if (TEST_FIELD_BIT(seat->definition->flags.controls_weapon))
							score = 2.0f;
						else
						{
							score = 1.0f;
							if (TEST_FIELD_BIT(seat->definition->flags.is_boarding_seat))
								score = 0.1f;
						}

						if (score > best_score)
						{
							best_score = score;
							best_seat_index = seat_index;
						}
					}
				}

				if (best_seat_index != NONE)
				{
					s_object_seat *seat = &seats[best_seat_index];
					s_slot_object_view *unit = object_get(candidate_actor->unit_index);
					bool success;

					if (unit->parent_index != NONE && unit->seat_index != NONE && unit->parent_index != seat->object_index)
						unit_request_by_type(candidate_actor->unit_index, load ? 0x1e : 0x1d);

					if (load)
					{
						s_unit_request request;

						request.type = 0x1c;
						request.vehicle_entry.object_index = seat->object_index;
						request.vehicle_entry.seat_index = seat->seat_index;
						request.vehicle_entry.skips_entry_animation = true;
						request.vehicle_entry.forces_seat_entry = false;
						success = unit_request_dispatch(candidate_actor->unit_index, &request);
					}
					else
					{
						memset(&walk.slot, 0, sizeof(walk.slot));
						walk.slot.seat_index = seat->seat_index;
						walk.slot.near_radius = 3.4028235e38f;
						walk.slot.far_radius = 3.4028235e38f;
						walk.slot.vehicle_index = seat->object_index;
						walk.slot.requires_reach_check = false;
						walk.slot.can_change_seats = false;
						walk.slot.has_vehicle_target = true;
						walk.slot.is_entry_forced = true;
						success = actor_behavior_start_at_level(candidate->actor_index, 0x4c, (s_slot *)&walk.slot, 1);
					}

					if (success)
					{
						seat->object_index = NONE;
						seat->seat_index = NONE;
					}
				}
			}
		}
	}
}

bool unit_seat_is_allowed(long filter_range, long object_index, long seat_index);

/* Makes the actors an ai index names get out of their vehicles (request 0x1d). With a seat filter other than
   NONE only those in the seats that it allows get out. */
// @retail 0x274da0
void ai_exit_vehicles(long ai_index, long filter_range)
{
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	actor = ai_actor_iterator_next(&iterator);
	if (actor)
	{
		bool all_seats = filter_range == NONE;

		do
		{
			bool unload = all_seats;

			if (!unload && actor->vehicle_index != NONE)
			{
				s_slot_object_view *unit = object_get(actor->unit_index);

				if (unit->parent_index != NONE && unit->seat_index != NONE)
					unload = unit_seat_is_allowed(filter_range, unit->parent_index, unit->seat_index);
			}

			if (unload && actor->vehicle_index != NONE && actor->unit_index != NONE)
			{
				s_unit_request request;

				memset(&request, 0, sizeof(request));
				request.type = 0x1d;
				unit_request_dispatch(actor->unit_index, &request);
			}

			actor = ai_actor_iterator_next(&iterator);
		} while (actor);
	}
}

/* the unit and character of an actor (0x888 bytes) */
struct s_actor_resupply_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x54 - 0x1c];
	long character_index;
	byte unknown058[0x888 - 0x58];
};

/* the vitality of a unit and its grenades: the type in use, the type it changes to, and the count of each
   type */
struct s_unit_resupply_view
{
	byte unknown000[0xe4];
	real maximum_body_vitality;
	real maximum_shield_vitality;
	real body_vitality;
	real shield_vitality;
	byte unknown0f4[0x23c - 0xf4];
	char current_grenade_index;
	char desired_grenade_index;
	char grenade_counts[4];
};

/* a character's settings for one grenade type, from character_grenade_settings_get */
struct s_character_grenade_supply
{
	byte unknown00[4];
	short grenade_type;
	byte unknown06[0x34 - 6];
	short minimum_count;
	short maximum_count;
};

void *character_grenade_settings_get(long character_index, short key);

inline s_unit_resupply_view *ai_unit_get(long unit_index)
{
	return (s_unit_resupply_view *)((s_object_header_view *)g_object_headers->data)[unit_index & 0xffff].object;
}

inline s_character_grenade_supply *actor_get_grenade_properties(long actor_index)
{
	s_character_grenade_supply *result = NULL;
	s_actor_resupply_view *actor = &((s_actor_resupply_view *)g_actors->data)[actor_index & 0xffff];
	if (actor->unit_index != NONE)
	{
		short grenade_index = ai_unit_get(actor->unit_index)->current_grenade_index;
		if (grenade_index != NONE)
			result = (s_character_grenade_supply *)character_grenade_settings_get(actor->character_index, grenade_index);
	}
	return result;
}

inline short unit_get_current_grenade_count(long unit_index)
{
	s_unit_resupply_view *unit = ai_unit_get(unit_index);
	short grenade_index = unit->current_grenade_index;
	short count;
	if (grenade_index != NONE)
		count = unit->grenade_counts[grenade_index];
	else
		count = 0;
	return count;
}

inline void unit_add_grenades(long unit_index, short grenade_type, char count)
{
	ai_unit_get(unit_index)->grenade_counts[grenade_type] += count;
	s_unit_resupply_view *unit = ai_unit_get(unit_index);
	unit->desired_grenade_index = (char)grenade_type;
	unit->current_grenade_index = (char)grenade_type;
}

inline short ai_random_range(short lower, short upper)
{
	g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
	return lower + (short)(((upper - lower) * (g_random_seeds->deterministic_seed >> 16)) >> 16);
}

/* Restores the health and shield of the actors' units, and tops up the grenades of their current type to a
   random count within the limits of their character. */
// @retail 0x2758b0
void ai_restore_vitality_and_grenades(long ai_index)
{
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		long unit_index = actor->unit_index;
		if (unit_index != NONE)
		{
			s_character_grenade_supply *grenades = actor_get_grenade_properties(iterator.actor_index);
			s_unit_resupply_view *unit = ai_unit_get(unit_index);

			unit->body_vitality = unit->maximum_body_vitality > 0.0f ? 1.0f : 0.0f;
			unit->shield_vitality = unit->maximum_shield_vitality > 0.0f ? 1.0f : 0.0f;
			if (grenades)
			{
				short count = ai_random_range(grenades->minimum_count, grenades->maximum_count + 1);
				short current_count = unit_get_current_grenade_count(actor->unit_index);
				if (current_count < count)
					/* The volatile read matches the original's code, which reads the unit index again here. */
					unit_add_grenades(((volatile s_actor_datum *)actor)->unit_index, grenades->grenade_type,
						(char)(count - current_count));
			}
		}
	}
}

// Sets whether the selected squads stay active outside the active clusters of the loaded level section.
// @retail 0x275a50
void ai_squads_set_always_active(long ai_index, bool flag)
{
	if (g_ai_shared_state->active && ai_index != NONE)
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		s_squad_datum *squad;
		while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		{
			if (flag)
				squad->is_always_active = true;
			else
				squad->is_always_active = false;
		}
	}
}

// Sets flag00b of the unit's actor, but only while the actor is on the unassigned list. The flag is cleared
// when the actor leaves the list.
// @retail 0x275ad0
void ai_set_unassigned_actor_flag(long unit_index, bool flag)
{
	if (unit_index != NONE)
	{
		long actor_index = ((s_ai_script_unit *)ai_script_object_get(unit_index))->actor_index;
		if (actor_index != NONE)
		{
			s_actor_datum *actor = actor_datum_get(actor_index);
			if (actor->is_unassigned)
				actor->flag00b = flag;
		}
	}
}

/* the parent and type of an object */
struct s_ai_script_vehicle_object
{
	byte unknown000[0x14];
	long parent_object_index;
	byte unknown018[0xaa - 0x18];
	byte object_type;
};

inline s_ai_script_vehicle_object *ai_script_vehicle_object_get(long object_index)
{
	return (s_ai_script_vehicle_object *)ai_script_object_get(object_index);
}

/* Returns the vehicle directly above the actor's unit in the attachment hierarchy, or NONE.
   Only actor and starting location indices can name a unit here. */
// @retail 0x275e20
long ai_find_current_transport(long ai_index)
{
	long result = NONE;
	long type = ai_index_get_type(ai_index);
	if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE)
		{
			s_actor_datum *actor = (s_actor_datum *)datum_get_inlined(g_actors, actor_index);
			if (actor)
			{
				long parent_index = ai_script_vehicle_object_get(actor->unit_index)->parent_object_index;
				if (parent_index != NONE && ai_script_vehicle_object_get(parent_index)->object_type == 1)
				{
					result = parent_index;
				}
			}
		}
	}
	return result;
}

void actor_set_aggressive_pursuit(long actor_index, bool value);

/* Turns aggressive pursuit on or off for the actors an ai index names. */
// @retail 0x275b20
void ai_set_aggressive_pursuit(long ai_index, bool value)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;

		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(&iterator))
			actor_set_aggressive_pursuit(iterator.actor_index, value);
	}
}

/* The sum of the spawn counts of the squads an ai index names. The casts match the original's code. */
// @retail 0x275d70
short ai_get_spawn_count(long ai_index)
{
	long result = 0;
	s_ai_squad_iterator iterator;
	ai_squad_iterator_new_inline(&iterator, ai_index);
	s_squad_datum *squad;
	while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		*(short *)&result += squad->spawn_count;
	return *(short *)&result;
}

/* the seats of a vehicle that scripts have closed to the ai, one bit for each seat */
struct s_ai_script_seat_unit
{
	byte unknown000[0x3b0];
	long reserved_seats;
};

/* Closes a seat to the ai, or opens it again: the first one with the given label on the vehicle or on a
   vehicle attached to it. Returns whether there is one. */
// @retail 0x275eb0
bool ai_set_seat_reserved(long vehicle_index, long seat_label, bool flag)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[0x40];
		short count = 0;
		unit_collect_seats(vehicle_index, seats, &count, 0x40);
		for (short i = 0; i < count; i++)
		{
			s_object_seat *seat = &seats[i];
			if (seat->definition->label == seat_label && object_header_get(seat->object_index)->type == 1)
			{
				s_ai_script_seat_unit *unit = (s_ai_script_seat_unit *)object_header_get(seat->object_index)->object;
				if (flag)
					unit->reserved_seats |= 1 << seat->seat_index;
				else
					unit->reserved_seats &= ~(1 << seat->seat_index);
				result = true;
				break;
			}
		}
	}
	return result;
}

// Sets or clears every seat reservation on each vehicle found among the first 64 collected seats.
// Returns true for any vehicle index other than NONE, even if no seats were found.
// @retail 0x275fc0
bool ai_set_all_seats_reserved(long vehicle_index, bool flag)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[0x40];
		short count = 0;
		unit_collect_seats(vehicle_index, seats, &count, 0x40);
		long object_index = NONE;
		if (count > 0)
		{
			s_object_seat *seat = seats;
			for (short i = count; i > 0; i--, seat++)
			{
				if (object_index != seat->object_index)
				{
					s_object_header_view *header = object_header_get(seat->object_index);
					if (header->type == 1)
						((s_ai_script_seat_unit *)header->object)->reserved_seats = flag ? NONE : 0;
					object_index = seat->object_index;
				}
			}
		}
		result = true;
	}
	return result;
}

// Returns the highest alert level among the selected actors, or zero if there are none.
// @retail 0x276050
short ai_get_maximum_alertness(long ai_index)
{
	short result = 0;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		if (actor->alert_state > result)
			result = actor->alert_state;
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

extern long const g_sound_source_default_gain;
void __stdcall sound_impulse_slot_play_permutation(long sound_index, long object_index, real scale, long a, long b, long name, long flags);

/* Plays a sound on the actor's unit and returns its duration in seconds multiplied by scale.
   The script waits for the scaled duration rounded to ticks. Without a script, the same tick count
   extends the actor's fire delay only if it exceeds the current delay. */
// @retail 0x2760a0
real ai_play_sound_and_wait(long actor_index, long script_index, long name, long sound_index, real scale, real pitch)
{
	real duration;
	sound_impulse_slot_play_permutation(sound_index, actor_datum_get(actor_index)->unit_index, pitch, g_sound_source_default_gain, g_sound_source_default_gain, name, (long)&duration);

	real seconds = duration * scale;
	real exact_ticks = (real)g_game_time_globals->ticks_per_second * seconds;
	/* From here on duration holds the ticks as a whole number. */
	__asm
	{
		fld exact_ticks
		fistp duration
	}

	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		real wait_ticks = (real)*(long *)&duration;
		script->type = 0;
		script->primary_argument = wait_ticks;
	}
	else
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		long ticks = *(long *)&duration;
		if (actor->fire_delay_ticks < (short)ticks)
			actor->fire_delay_ticks = (short)ticks;
	}
	return seconds;
}

bool ai_dialogue_play_actor_line(long line_name, long actor_index, long script_index, real *duration);

/* Makes the first actor an ai index names speak a line, and returns its length in ticks of a thirtieth of a
   second. */
// @retail 0x276160
short ai_play_vocalization(long ai_index, long line_name)
{
	real duration = 0.0f;
	if (line_name != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			real seconds;
			ai_dialogue_play_actor_line(line_name, iterator.actor_index, NONE, &seconds);
			if (seconds > g_math_real_zero)
				duration = seconds;
		}
	}
	return (short)real_to_long(duration * 30.0f);
}

/* An actor's references to the props it knows (g_prop_references, 0x3c bytes each), chained from its
   first_prop_index, and the props (g_props, 0xc4 bytes each). */
struct s_actor_gaze_candidate
{
	byte unknown00[8];
	long prop_index;
	byte unknown0c[0x20 - 0xc];
	long object_index;
	short state;
	byte unknown26[2];
	real distance;
	long next_index;
	byte unknown30[0x3c - 0x30];
};

struct s_ai_player_prop_view
{
	byte unknown00[0x25];
	bool is_player;
	byte unknown26[0xc4 - 0x26];
};

struct s_ai_actor_gaze_view
{
	byte unknown000[0x58];
	long first_prop_index;
	byte unknown05c[0x22c - 0x5c];
	point3f head_position;
	byte unknown238[0x684 - 0x238];
	short override_priority;
	short override_ticks;
	short override_direction_type;
	byte unknown68a[2];
	long override_object_index;
	byte unknown690[0x888 - 0x690];
};

struct s_ai_actor_prop_iterator
{
	long index;
	long next;
};

/* actor_prop_iterator_begin and actor_advance_contact_walk, which the original has inline here */
static inline void actor_prop_iterator_new(long actor_index, s_ai_actor_prop_iterator *iterator)
{
	s_ai_actor_gaze_view *actor = &((s_ai_actor_gaze_view *)g_actors->data)[actor_index & 0xffff];
	iterator->next = actor->first_prop_index;
}

static inline s_actor_gaze_candidate *actor_prop_iterator_next(s_ai_actor_prop_iterator *iterator)
{
	s_actor_gaze_candidate *reference = 0;
	long index = iterator->next;

	if (index != NONE)
	{
		reference = &((s_actor_gaze_candidate *)g_prop_references->data)[index & 0xffff];
		iterator->index = index;
		iterator->next = reference->next_index;
	}

	return reference;
}

/* The first selected actor speaks and looks at the highest rated player for two seconds unless a
   gaze override has priority above 1. States 1 and 2 add 15 points, and each distance unit closer
   than 15 adds one. Returns the line length in thirtieths of a second. */
// @retail 0x2761d0
short ai_speak_to_player(long ai_index, long line_name)
{
	real duration = 0.0f;
	if (line_name != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			long actor_index = iterator.actor_index;
			real best_rating = 0.0f;
			long best_index = NONE;
			real seconds = 0.0f;

			ai_dialogue_play_actor_line(line_name, actor_index, NONE, &seconds);
			if (seconds > g_math_real_zero)
				duration = seconds;

			s_ai_actor_gaze_view *actor = &((s_ai_actor_gaze_view *)g_actors->data)[actor_index & 0xffff];
			s_ai_actor_prop_iterator prop_iterator;
			s_actor_gaze_candidate *reference;

			actor_prop_iterator_new(actor_index, &prop_iterator);
			while ((reference = actor_prop_iterator_next(&prop_iterator)) != NULL)
			{
				s_ai_player_prop_view *prop = &((s_ai_player_prop_view *)g_props->data)[reference->prop_index & 0xffff];
				if (prop->is_player)
				{
					real rating = 0.1f;
					if (reference->state >= 1 && reference->state <= 2)
						rating = 15.1f;
					if (15.0f > reference->distance)
						rating = 15.0f - reference->distance + rating;
					if (rating > best_rating)
					{
						best_rating = rating;
						best_index = prop_iterator.index;
					}
				}
			}

			if (best_index != NONE)
			{
				s_actor_gaze_candidate *best = &((s_actor_gaze_candidate *)g_prop_references->data)[best_index & 0xffff];
				if (actor->override_priority <= 1)
				{
					actor->override_ticks = (short)ai_seconds_to_ticks_round(2.0f);
					actor->override_direction_type = 6;
					actor->override_object_index = best->object_index;
					actor->override_priority = 1;
				}
			}
		}
	}
	return (short)real_to_long(duration * 30.0f);
}

/* the players (g_player_records), 0x21c bytes each */
struct s_ai_player_unit_view
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

/* record_pool_iterator_step and its search for the next index in use, which the original has inline here */
static inline long player_data_next_index(s_record_pool *data, long index)
{
	if (index >= 0 && index < data->high_water_index)
	{
		long count = data->high_water_index;
		dword *bits = data->bitmap;
		do
		{
			if (bits[index >> 5] & (1 << (index & 0x1f)))
				return index;
			index++;
		} while (index < count);
	}
	return NONE;
}

static inline byte *player_iterator_next(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = player_data_next_index(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

/* Returns the nearest player unit among references in state 1 or higher, including remembered players.
   If none qualifies, compares player unit markers to the actor's head. Returns NONE if no unit is found. */
// @retail 0x276dd0
long actor_find_player_to_watch(long actor_index)
{
	real best_distance = 3.4028235e38f;
	long result = NONE;
	s_ai_actor_gaze_view *actor = &((s_ai_actor_gaze_view *)g_actors->data)[actor_index & 0xffff];
	s_ai_actor_prop_iterator iterator;
	s_actor_gaze_candidate *reference;

	actor_prop_iterator_new(actor_index, &iterator);
	while ((reference = actor_prop_iterator_next(&iterator)) != NULL)
	{
		if (reference->state >= 1)
		{
			s_ai_player_prop_view *prop = &((s_ai_player_prop_view *)g_props->data)[reference->prop_index & 0xffff];
			if (prop->is_player && best_distance > reference->distance)
			{
				result = reference->object_index;
				best_distance = reference->distance;
			}
		}
	}

	if (result == NONE)
	{
		real best_distance_squared = 3.4028235e38f;
		s_record_pool_iterator player_cursor;
		s_ai_player_unit_view *player;

		player_cursor.data = g_player_records;
		player_cursor.index = NONE;
		while ((player = (s_ai_player_unit_view *)player_iterator_next(&player_cursor)) != NULL)
		{
			if (player->unit_index != NONE)
			{
				s_object_marker marker;
				object_find_markers(player->unit_index, 0x4000095, &marker, 1, false);
				point3f position = marker.matrix.position;
				vector3f vector;
				vector3d_from_points3d(&position, &actor->head_position, &vector);
				real distance_squared = length_sq3f(&vector);
				if (best_distance_squared > distance_squared)
				{
					result = player->unit_index;
					best_distance_squared = distance_squared;
				}
			}
		}
	}

	return result;
}

/* Sends a unit a request of type 0x24 with all other fields clear. */
PRIVATE inline bool unit_request_default_cover(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = 0x24;
	return unit_request_dispatch(unit_index, &request);
}

/* Asks the unit of the actor an ai index names to take a cover pose. Returns whether the unit accepts. */
// @retail 0x276380
bool ai_request_cover_pose(long ai_index)
{
	bool result = false;
	long actor_index = ai_index_resolve_actor(ai_index);
	if (actor_index != NONE)
	{
		result = unit_request_default_cover(actor_datum_get(actor_index)->unit_index);
	}
	return result;
}

long command_script_enqueue(long actor_index, short script_index, long thread_index);

short flock_definition_find(long name);
bool flock_create_from_definition(long definition_index);

/* the scenario's flocks (0x84 bytes each) and the level section that each belongs to */
struct s_scenario_flock_bsp
{
	short level_section_index;
	byte unknown02[0x84 - 2];
};

struct s_scenario_flock_table
{
	byte unknown000[0x354];
	s_scenario_flock_bsp *flocks;
};

/* Creates the flock with the given name if it belongs to the loaded level section. */
// @retail 0x2763f0
bool flock_create_by_name(long name)
{
	volatile bool result = false;
	short definition_index = flock_definition_find(name);
	if (definition_index != NONE &&
		((s_scenario_flock_table *)g_scenario)->flocks[definition_index].level_section_index == g_scenario_loaded_structure)
	{
		return flock_create_from_definition(definition_index);
	}
	return result;
}

/* Adds a command script to the end of the queue of each actor an ai index names. */
// @retail 0x276440
void ai_enqueue_command_script(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_enqueue(iterator.actor_index, script_index, NONE);
}

long command_script_push(long actor_index, short script_index, long thread_index);

/* Puts a command script at the front of the queue of each actor an ai index names. */
// @retail 0x276480
void ai_push_command_script(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_push(iterator.actor_index, script_index, NONE);
}

long command_script_replace_queue(long actor_index, short script_index, long thread_index);
bool joint_command_script_start(short squad_index, short script_index, long *actor_indices, short count);

/* Replaces all command scripts of each actor an ai index names with a new one. */
// @retail 0x2764c0
void ai_replace_command_scripts(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_replace_queue(iterator.actor_index, script_index, NONE);
}

/* Starts a command script shared by the first actors of two ai indices. False if one of them has no actor. */
// @retail 0x276500
bool joint_command_script_start_pair(short script_index, long ai_index0, long ai_index1)
{
	long actor_indices[2];
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index0, &iterator);
	if (ai_actor_iterator_next(&iterator))
	{
		actor_indices[0] = iterator.actor_index;
		ai_actor_iterator_new(ai_index1, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			actor_indices[1] = iterator.actor_index;
			return joint_command_script_start(NONE, script_index, actor_indices, 2);
		}
	}
	return false;
}

/* Starts a command script shared by the first actors of three ai indices. */
// @retail 0x276560
bool joint_command_script_start_trio(short script_index, long ai_index0, long ai_index1, long ai_index2)
{
	long actor_indices[3];
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index0, &iterator);
	if (ai_actor_iterator_next(&iterator))
	{
		actor_indices[0] = iterator.actor_index;
		ai_actor_iterator_new(ai_index1, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			actor_indices[1] = iterator.actor_index;
			ai_actor_iterator_new(ai_index2, &iterator);
			if (ai_actor_iterator_next(&iterator))
			{
				actor_indices[2] = iterator.actor_index;
				return joint_command_script_start(NONE, script_index, actor_indices, 3);
			}
		}
	}
	return false;
}

/* the center of the bounds of a player's unit */
struct s_ai_player_position_view
{
	byte unknown00[0x30];
	point3f center;
};

/* The squared distance between two points. The order of the terms matches the original's code. */
inline real ai_distance_squared3d(point3f const *a, point3f const *b)
{
	vector3f v;
	v.i = a->x - b->x;
	v.j = a->y - b->y;
	v.k = a->z - b->z;
	return v.j * v.j + (v.i * v.i + v.k * v.k);
}

/* Returns true if any player unit's bounds center is strictly closer than distance to a selected actor. */
// @retail 0x2765e0
bool ai_has_player_in_range(long ai_index, real distance)
{
	real distance_squared = distance * distance;
	bool result = false;
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
			s_record_pool_iterator player_cursor;
			s_ai_player_unit_view *player;

			player_cursor.data = g_player_records;
			player_cursor.index = NONE;
			while ((player = (s_ai_player_unit_view *)player_iterator_next(&player_cursor)) != NULL)
			{
				if (player->unit_index != NONE)
				{
					point3f *center = &((s_ai_player_position_view *)((s_object_header_view *)g_object_headers->data)[player->unit_index & 0xffff].object)->center;
					if (distance_squared > ai_distance_squared3d(center, &actor->position))
					{
						result = true;
						break;
					}
				}
			}
		if (result)
			break;
	}
	return result;
}

/* a joint command script (g_joint_command_scripts, 0x8c bytes each); scene_index is the scene it plays */
struct s_ai_script_joint
{
	byte unknown00[8];
	short scene_index;
	byte unknown0a[0x8c - 0xa];
};

extern s_record_pool *g_joint_command_scripts;

/* the scenario's scenes and their roles */
struct s_ai_script_scene_role
{
	long name;
	byte unknown04[0x10 - 0x4];
};

struct s_ai_script_scene
{
	byte unknown00[0x10];
	long role_count;
	s_ai_script_scene_role *roles;
};

struct s_ai_script_scenes_view
{
	byte unknown000[0x170];
	long scene_count;
	s_ai_script_scene *scenes;
};

bool joint_command_script_set_leader(short participant_index, long joint_index);

bool command_script_transfer(long cs_index, short mode, long actor_index, long new_actor_index);

/* Hands the current command script over to the first actor of an ai index, unless that actor already runs it.
   The script replaces the scripts of the new actor (mode 0) or goes to the front (1) or the end (2) of its
   queue. */
// @retail 0x276860
void command_script_transfer_to_actor(long ai_index, short mode)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		command_script_get(script_index)->type = 0x17;

		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator) && g_command_script_current_actor_index != iterator.actor_index)
			command_script_transfer(script_index, mode, g_command_script_current_actor_index, iterator.actor_index);
	}
}

/* Lets the actor with the named role in the scene go on with the current joint command script. */
// @retail 0x2768d0
void joint_command_script_select_role(long role_name)
{
	if (g_command_script_current_index != NONE)
	{
		s_command_script *script = command_script_get(g_command_script_current_index);
		long joint_index = script->joint_index;

		script->type = 0x16;
		if (joint_index != NONE)
		{
			s_ai_script_joint *joint = (s_ai_script_joint *)(g_joint_command_scripts->data + (joint_index & 0xffff) * sizeof(s_ai_script_joint));

			if (joint->scene_index != NONE)
			{
				s_ai_script_scenes_view *scenario = (s_ai_script_scenes_view *)g_scenario;

				if (joint->scene_index >= 0 && joint->scene_index < scenario->scene_count)
				{
					s_ai_script_scene *scene = &scenario->scenes[joint->scene_index];
					short participant_index = NONE;

					if (role_name != NONE)
					{
						for (short i = 0; i < scene->role_count; i++)
						{
							if (scene->roles[i].name == role_name)
							{
								participant_index = i;
								break;
							}
						}
					}
					if (participant_index != NONE)
						joint_command_script_set_leader(participant_index, joint_index);
				}
			}
		}
	}
}

// Checks whether any selected actor is running the named command script.
// @retail 0x2766f0
bool ai_is_command_script_running(long ai_index, long name_index)
{
	bool result = false;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		if (actor->active_command_script_index != NONE && command_script_get(actor->active_command_script_index)->name_index == name_index)
		{
			result = true;
			break;
		}
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

/* Whether an actor an ai index names has the named command script in its queue, running or not. */
// @retail 0x276770
bool ai_has_command_script_queued(long ai_index, long name_index)
{
	bool result = false;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		long script_index = actor->command_script_index;
		while (script_index != NONE)
		{
			s_command_script *script = command_script_get(script_index);
			if (script->name_index == name_index)
			{
				result = true;
				break;
			}
			script_index = script->next_index;
		}
		if (result)
			break;
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

/* The number of command scripts in the queue of the actor an ai index names. 0 for a squad or squad group. */
// @retail 0x2767f0
short ai_command_script_count(long ai_index)
{
	short count = 0;
	long type = ai_index_get_type(ai_index);
	if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		long actor_index = ai_index_resolve_actor(ai_index);
		if (actor_index != NONE)
		{
			long script_index = actor_datum_get(actor_index)->command_script_index;
			while (script_index != NONE)
			{
				script_index = command_script_get(script_index)->next_index;
				count++;
			}
		}
	}
	return count;
}

/* Sends the actor of the current command script to a script point (command type 1). A point reference has the
   point set in its high word and the point in its low word. */
// @retail 0x276990
void command_script_move_to_point(long point_reference)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 1;
		script->reference = point_reference;
		script->primary_argument = 0.0f;
	}
}

/* the scenario's point sets for scripts */
struct s_scenario_point
{
	byte unknown00[0x20];
	s_path_node_position position;
	byte unknown2e[0x3c - 0x30];
};

struct s_scenario_point_set
{
	byte unknown00[0x20];
	long point_count;
	s_scenario_point *points;
	byte unknown28[0x30 - 0x28];
};

struct s_scenario_scripting_data
{
	long point_set_count;
	s_scenario_point_set *point_sets;
};

struct s_scenario_scripting_view
{
	byte unknown000[0x1d8];
	long scripting_data_count;
	s_scenario_scripting_data *scripting_data;
};

/* Sends the actor of the current command script to the nearest point of the set in the reference. The point
   in the reference does not matter. */
// @retail 0x2769d0
void command_script_move_to_nearest(long point_reference)
{
	if (g_command_script_current_actor_index != NONE)
	{
		s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_scenario;
		if (scenario->scripting_data_count > 0)
		{
			s_actor_datum *actor = actor_datum_get(g_command_script_current_actor_index);
			short point_set_index = (short)(point_reference >> 16);
			if (point_set_index >= 0 && point_set_index < scenario->scripting_data->point_set_count)
			{
				real best_distance = 3.4028235e38f;
				short best_index = NONE;
				s_scenario_point_set *point_set = &((s_scenario_scripting_view *)g_scenario)->scripting_data->point_sets[point_set_index];
				for (short point_index = 0; point_index < point_set->point_count; point_index++)
				{
					s_path_node_position *point = &point_set->points[point_index].position;
					real distance = path_point_world_distance_squared(point, &actor->position);
					if (best_distance > distance)
					{
						best_distance = distance;
						best_index = point_index;
					}
				}
				if (best_index != NONE)
					command_script_move_to_point((point_set_index << 16) | (word)best_index);
			}
		}
	}
}

/* Plays an animation on the current actor's unit. The script waits for the remaining animation time
   multiplied by scale and rounded to game ticks. There is no wait if the animation cannot start. */
// @retail 0x2772b0
void __stdcall command_script_play_animation(long animation_graph_index, long animation_name, real scale, bool interpolate)
{
	if (g_command_script_current_index != NONE)
	{
		s_command_script *script = command_script_get(g_command_script_current_index);
		s_actor_datum *actor = actor_datum_get(g_command_script_current_actor_index);
		real duration = 0.0f;

		long unit_index = actor->unit_index;
		if (unit_start_scripted_animation(unit_index, animation_graph_index, animation_name, interpolate, NONE, false))
		{
			real animation_ticks = unit_scripted_animation_get_time_left(actor->unit_index);
			real scaled_ticks = animation_ticks * scale;
			duration = (real)real_to_long((real)g_game_time_globals->ticks_per_second * scaled_ticks);
		}
		script->type = 0;
		script->primary_argument = duration;
	}
}

/* Ends the scripted animation of the current actor's unit. The volatile read matches the original's code. */
// @retail 0x277380
void command_script_stop_animation(void)
{
	if (g_command_script_current_index != NONE)
	{
		s_actor_datum *actor = actor_datum_get(g_command_script_current_actor_index);
		long unit_index = *(volatile long *)&actor->unit_index;
		if (unit_is_playing_scripted_animation(unit_index))
			unit_end_scripted_animation(unit_index, 0x7000101);
	}
}

/* an actor's unit, and whether it flies */
struct s_actor_teleport_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x229 - 0x1c];
	bool flying;
};

/* The new position and direction of a unit. The point that it faces and its up vector share their place, as
   in the original's code. */
struct s_command_script_teleport_pose
{
	volatile long unit_index;
	vector3f forward;
	union
	{
		point3f unit_index;
		vector3f up;
	} facing_point_or_up;
	point3f destination;
};

bool command_script_point_is_valid(long reference);
void object_get_facing_vector(long object_index, vector3f *forward);
vector3f *vector3f_get_up_for_forward(vector3f const *v, vector3f *out);
real vector3f_normalize_get_length(vector3f *v);
real normalize2d(point2f *v);
long object_get_root(long object_index);
struct s_location;
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void object_reset_after_teleport(long object_index);
bool __stdcall actor_hold_position(long actor_index);

inline s_path_node_position *scenario_point_get(long point_reference)
{
	s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_scenario;
	return &scenario->scripting_data->point_sets[(point_reference >> 16) & 0xffff].points[point_reference & 0xffff].position;
}

/* Moves the current actor's unit, with everything it is attached to, to a script point and turns it towards
   another point. Does nothing unless both points are valid. Only an actor that flies may tilt up or down.
   Afterwards the actor holds its position. */
// @retail 0x2773d0
void command_script_teleport_actor(long point_reference, long facing_point_reference)
{
	if (g_command_script_current_actor_index != NONE && command_script_point_is_valid(point_reference))
	{
		s_actor_teleport_view *actor = (s_actor_teleport_view *)actor_datum_get(g_command_script_current_actor_index);
		s_command_script_teleport_pose pose;
		pose.unit_index = actor->unit_index;

		path_point_get_world_position(scenario_point_get(point_reference), &pose.destination);
		long unit_index = pose.unit_index;
		object_get_facing_vector(unit_index, &pose.forward);
		if (command_script_point_is_valid(facing_point_reference))
		{
			s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_scenario;
			s_path_node_position *facing = &scenario->scripting_data->point_sets[(facing_point_reference >> 16) & 0xffff].points[facing_point_reference & 0xffff].position;
			path_point_get_world_position(facing, &pose.facing_point_or_up.unit_index);
			vector3d_from_points3d(&pose.destination, &pose.facing_point_or_up.unit_index, &pose.forward);
			if (actor->flying)
			{
				if (vector3f_normalize_get_length(&pose.forward) == g_math_real_zero)
					object_get_facing_vector(unit_index, &pose.forward);
				vector3f_get_up_for_forward(&pose.forward, &pose.facing_point_or_up.up);
			}
			else
			{
				pose.forward.k = 0.0f;
				if (normalize2d((point2f *)&pose.forward) == 0.0f)
				{
					object_get_facing_vector(unit_index, &pose.forward);
					pose.forward.k = 0.0f;
					if (normalize2d((point2f *)&pose.forward) == g_math_real_zero)
						pose.forward = *g_real_math_forward3d;
				}
				pose.facing_point_or_up.up = *g_real_math_up3d;
			}

			long object_index = object_get_root(unit_index);
			object_set_position_and_axes(object_index, &pose.destination, &pose.forward, &pose.facing_point_or_up.up, NULL, false);
			object_reset_after_teleport(object_index);
			actor_hold_position(g_command_script_current_actor_index);
		}
	}
}

void command_script_clear_follow_target(long cs_index);

void command_script_clear_follow_target(long cs_index);

/* Command 0x14 looks and aims at the object and approaches to distance a. The target must be within
   radius b of the starting position. On arrival the follow radius becomes c around the actor's arrival
   position. NONE selects the nearest player. The volatile writes match the original's code. */
// @retail 0x276b40
void command_script_approach_object(long object_index, real a, real b, real c)
{
	if (g_command_script_current_index != NONE)
	{
		long script_index = g_command_script_current_index;
		s_command_script *script = command_script_get(script_index);

		command_script_clear_follow_target(script_index);
		script->stop_distance_squared = a * a;
		script->acquisition_radius_squared = b * b;
		script->type = 0x14;
		script->is_follow_pending = true;
		script->waits_for_arrival = true;
		script->follow_target_index = object_index;
		script->follow_radius_squared = c * c;

		if (object_index != NONE)
		{
			s_command_script *target = command_script_get(script_index);

			((s_command_script volatile *)target)->has_look_target = true;
			((s_command_script volatile *)target)->has_aim_target = false;
			((s_command_script volatile *)target)->lowers_weapon = false;
			target->look_target_type = 1;
			target->look_target_index = object_index;
			s_command_script *aim_script = command_script_get(script_index);
			aim_script->has_aim_target = true;
			aim_script->aim_target_type = 1;
			aim_script->aim_target_index = object_index;
			target->should_face_target = true;
			target->lowers_weapon = true;
		}
	}
}

/* Makes the current command script follow the nearest player within b. The distances are those of
   command_script_approach_object. */
// @retail 0x276cc0
void command_script_approach_nearest_player(real a, real b, real c)
{
	if (g_command_script_current_index != NONE)
	{
		s_command_script *script = command_script_get(g_command_script_current_index);

		command_script_clear_follow_target(g_command_script_current_index);
		script->stop_distance_squared = a * a;
		script->acquisition_radius_squared = b * b;
		script->type = 0x14;
		script->is_follow_pending = true;
		script->waits_for_arrival = true;
		script->follow_target_index = NONE;
		script->follow_radius_squared = c * c;
	}
}

/* The same test as ai_index_has_squad, inline in its caller. */
__forceinline bool ai_observer_selection_has_squad(long ai_index, long squad_index)
{
	bool result = false;
	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_squad: result = squad_index == (ai_index & 0xffff); break;
	case _ai_index_type_squad_group: result = squad_is_in_group(squad_index, ai_index & 0xffff); break;
	case _ai_index_type_actor: result = false; break;
	case _ai_index_type_starting_location: result = false; break;
	}
	return result;
}

// Visits each selected clump once and records a type 3 event for five seconds on existing references
// from selected observers to selected targets. This gives the event detection level 3.
// @retail 0x273ac0
void __stdcall ai_reveal_target_actors(long ai_index, long target_ai_index)
{
	dword clump_bits[1];
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;
	clump_bits[0] = 0;
	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		long clump_object_index = actor->clump_object_index;
		if (clump_object_index == NONE)
			continue;
		long clump_index = clump_object_index;
		if (bit_vector_test(clump_bits, clump_index & 0xffff))
			continue;
		bit_vector_set(clump_bits, clump_index & 0xffff, true);
		long prop_index = ((s_ai_clump_prop_list *)g_clumps->data)[clump_index & 0xffff].first_prop_index;
		while (prop_index != NONE)
		{
			s_ai_script_target_prop *prop = &((s_ai_script_target_prop *)g_props->data)[prop_index & 0xffff];
			long target_actor_index = prop->actor_index;
			if (target_actor_index != NONE)
			{
				bool target_matches = false;
				switch (ai_index_get_type(target_ai_index))
				{
				case _ai_index_type_squad:
				case _ai_index_type_squad_group:
				{
					s_actor_datum *target_datum = actor_datum_get(target_actor_index);
					if (target_datum->squad_index != NONE)
						target_matches = ai_index_has_squad(target_ai_index, target_datum->squad_index);
					break;
				}
				case _ai_index_type_actor:
				case _ai_index_type_starting_location:
					target_matches = target_actor_index == ai_index_resolve_actor(target_ai_index);
					break;
				}
				if (target_matches)
				{
					long member_index = prop->first_member_index;
					while (member_index != NONE)
					{
						s_ai_prop_event_view *member = &((s_ai_prop_event_view *)g_prop_references->data)[member_index & 0xffff];
						long actor_index = member->actor_index;
						bool matches = false;
						switch (ai_index_get_type(ai_index))
						{
						case _ai_index_type_squad:
						case _ai_index_type_squad_group:
						{
							s_actor_datum *datum = actor_datum_get(actor_index);
							if (datum->squad_index != NONE)
							{
								matches = ai_observer_selection_has_squad(ai_index, datum->squad_index);
							}
							break;
						}
						case _ai_index_type_actor:
						case _ai_index_type_starting_location:
							matches = actor_index == ai_index_resolve_actor(ai_index);
							break;
						}
						if (matches)
						{
							s_ai_prop_event_view *update = &((s_ai_prop_event_view *)g_prop_references->data)[member_index & 0xffff];
							update->state = 3;
							update->timer = (short)ai_seconds_to_ticks_round(5.0f);
						}
						member_index = member->next_member_index;
					}
				}
			}
			prop_index = prop->next_prop_index;
		}
	}
}

void actor_remove_and_adjust_drops(long actor_index);
void __stdcall object_request_deletion(long object_index);
void __stdcall swarm_delete(long swarm_handle);
bool __stdcall object_is_tied_to_player(long object_index);

struct s_ai_squad_vehicle_link
{
	byte field_0[0x3a0];
	long squad_index;
	long next_squad_vehicle_index;
};

// Removes the selected actors with their units and swarms, and the vehicles of the selected squads that no
// player uses. The actor that is being updated is only marked (+0xd), and removed at the next update of all
// actors.
// @retail 0x2736c0
void __stdcall ai_erase_selection(long ai_index)
{
	if (ai_index != NONE)
	{
		s_ai_squad_iterator squad_cursor;
		s_ai_actor_iterator actor_cursor;
		s_actor_datum *actor;
		ai_actor_iterator_new(ai_index, &actor_cursor);
		while ((actor = ai_actor_iterator_next(&actor_cursor)) != NULL)
		{
			if (actor_cursor.actor_index == g_ai_current_actor_index)
				*((byte *)actor + 0xd) = true;
			else
			{
				s_actor_datum *erased_actor = actor_datum_get(actor_cursor.actor_index);
				long erased_unit_index = erased_actor->unit_index;
				long erased_swarm_index = erased_actor->perception_index;
				actor_remove_and_adjust_drops(actor_cursor.actor_index);
				if (erased_unit_index != NONE)
					object_request_deletion(erased_unit_index);
				else if (erased_swarm_index != NONE)
					swarm_delete(erased_swarm_index);
			}
		}
		s_squad_datum *squad;
		ai_squad_iterator_new_inline(&squad_cursor, ai_index);
		while ((squad = ai_squad_iterator_next(&squad_cursor)) != NULL)
		{
			long next_vehicle_index = squad->first_vehicle_index;
			long kept_vehicle_index = NONE;
			while (next_vehicle_index != NONE)
			{
				long vehicle_index = next_vehicle_index;
				s_ai_squad_vehicle_link *vehicle = (s_ai_squad_vehicle_link *)object_try_get(next_vehicle_index, 2);
				if (!vehicle)
					break;
				next_vehicle_index = vehicle->next_squad_vehicle_index;
				if (!object_is_tied_to_player(vehicle_index))
				{
					vehicle->squad_index = NONE;
					object_request_deletion(vehicle_index);
				}
				else
				{
					vehicle->next_squad_vehicle_index = kept_vehicle_index;
					kept_vehicle_index = vehicle_index;
				}
			}
			squad->first_vehicle_index = kept_vehicle_index;
		}
	}
}

/* Whether a seat is taken, or closed or reserved on its vehicle. */
PRIVATE __forceinline bool vehicle_seat_is_unavailable(long unit_index, short seat_index, s_slot_object_view *object)
{
	bool result = false;
	if (unit_seat_find_seated_child(unit_index, seat_index) != NONE)
		result = true;
	else if (object->type == 1 && ((object->blocked_seats & (1 << seat_index)) || (object->reserved_seats & (1 << seat_index))))
		result = true;
	return result;
}

/* The vehicle that an attached part belongs to, or the object itself if there is none. Bit 26 at +4 marks an
   object that the model of its parent created. */
PRIVATE __forceinline long vehicle_resolve_controlling_parent(long object_index)
{
	long result = object_index;
	long controller_index = object_index;
	while (controller_index != NONE)
	{
		s_slot_object_view *object = object_get(controller_index);
		if (!TEST_FIELD_BIT((*(dword *)((byte *)object + 4) >> 26) & 1)) break;
		controller_index = object->parent_index;
	}
	if (object_header_get(controller_index)->type == 1)
		result = controller_index;
	return result;
}

// Assigns up to 320 seats, matching each highest scoring seat to the nearest actor outside a vehicle
// who is not already boarding. Driver seats score 5, or 3 with a weapon. Gunner (20) and passenger (1)
// seats score only if the driver seat is occupied, blocked or reserved. Returns the number sent to board.
// @retail 0x274470
short __stdcall ai_board_squad_vehicles(long ai_index)
{
	struct { s_vehicle_enter_slot motion_sample; s_ai_actor_iterator boarding_iterator; } walk;
	dword unavailable_seats[10];
	s_object_seat seats[320];
	short seat_count = 0;
	short assigned_count = 0;
	short free_actor_count = 0;
	memset(unavailable_seats, 0, sizeof(unavailable_seats));
	{
		s_ai_squad_iterator squad_iterator;
		ai_squad_iterator_new_inline(&squad_iterator, ai_index);
		s_squad_datum *squad;
		while ((squad = ai_squad_iterator_next(&squad_iterator)) != NULL)
		{
			long squad_vehicle_index = squad->first_vehicle_index;
			while (squad_vehicle_index != NONE && seat_count < 320)
			{
				s_ai_script_squad_vehicle *vehicle = (s_ai_script_squad_vehicle *)ai_script_object_get(squad_vehicle_index);
				short vehicle_seat_count = 0;
				unit_collect_seats(squad_vehicle_index, &seats[seat_count], &vehicle_seat_count, 320 - seat_count);
				seat_count += vehicle_seat_count;
				squad_vehicle_index = vehicle->next_squad_vehicle_index;
			}
			if (seat_count >= 320) break;
		}
	}
	for (short i = 0; i < seat_count; i++)
		if (vehicle_seat_is_unavailable(seats[i].object_index, seats[i].seat_index, object_get(seats[i].object_index)))
			bit_vector_set(unavailable_seats, i, true);

	ai_actor_iterator_new(ai_index, &walk.boarding_iterator);
	while (ai_actor_iterator_next(&walk.boarding_iterator))
		if (actor_behavior_find_level(walk.boarding_iterator.actor_index, 0x4c) == NONE) free_actor_count++;
	for (;;)
	{
		short best_index = NONE;
		real best_score = 0.0f;
		long scored_object_index = NONE;
		bool is_driver_seat_taken = false;
		for (short candidate_index = 0; candidate_index < seat_count; candidate_index++)
		{
			s_object_seat *candidate = &seats[candidate_index];
			if (candidate->object_index != scored_object_index)
			{
				scored_object_index = candidate->object_index;
				long controlling_index = vehicle_resolve_controlling_parent(scored_object_index);
				is_driver_seat_taken = vehicle_seat_is_unavailable(controlling_index, vehicle_driver_seat_index(controlling_index), object_get(controlling_index));
			}
			if (!bit_vector_test(unavailable_seats, candidate_index))
			{
				s_unit_seat_definition *seat_definition = candidate->definition;
				real score = 0.0f;
				if (TEST_FIELD_BIT(seat_definition->flags.can_steer))
				{
					if (TEST_FIELD_BIT(seat_definition->flags.controls_weapon)) score = 3.0f;
					else if (free_actor_count > 0) score = 5.0f;
				}
				else if (TEST_FIELD_BIT(seat_definition->flags.controls_weapon))
				{
					score = is_driver_seat_taken ? 20.0f : 0.0f;
				}
				else if (!TEST_FIELD_BIT(seat_definition->flags.is_boarding_seat))
				{
					score = is_driver_seat_taken ? 1.0f : 0.0f;
				}
				if (score > best_score) { best_score = score; best_index = candidate_index; }
			}
		}
		if (best_index == NONE) break;
		long target_object_index = seats[best_index].object_index;
		short target_seat_index = seats[best_index].seat_index;
		real nearest_distance_squared = 3.402823466e38f;
		long nearest_actor_index = NONE;
		if (best_score == 0.0f) break;
		point3f vehicle_position;
		object_get_world_position(target_object_index, &vehicle_position);
		s_ai_actor_iterator actor_iterator;
		ai_actor_iterator_new(ai_index, &actor_iterator);
		s_actor_datum *actor;
		while ((actor = ai_actor_iterator_next(&actor_iterator)) != NULL)
		{
			if (actor_behavior_find_level(actor_iterator.actor_index, 0x4c) == NONE && actor->vehicle_index == NONE)
			{
				vector3f offset;
				vector3d_from_points3d(&actor->position, &vehicle_position, &offset);
				real distance_squared = length_sq3f(&offset);
				if (distance_squared < nearest_distance_squared) { nearest_actor_index = actor_iterator.actor_index; nearest_distance_squared = distance_squared; }
			}
		}
		if (nearest_actor_index != NONE)
		{

			memset(&walk.motion_sample, 0, sizeof(walk.motion_sample));
			walk.motion_sample.seat_index = target_seat_index;
			walk.motion_sample.near_radius = 3.402823466e38f;
			walk.motion_sample.far_radius = 3.402823466e38f;
			walk.motion_sample.vehicle_index = target_object_index;
			walk.motion_sample.requires_reach_check = false;
			walk.motion_sample.can_change_seats = false;
			walk.motion_sample.has_vehicle_target = true;
			walk.motion_sample.is_entry_forced = true;
			if (actor_behavior_start_at_level(nearest_actor_index, 0x4c, (s_slot *)&walk.motion_sample, 1))
			{
				assigned_count++;
				free_actor_count--;
			}
		}
		bit_vector_set(unavailable_seats, best_index, true);
	}
	return assigned_count;
}
