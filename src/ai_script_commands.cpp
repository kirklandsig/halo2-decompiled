// @flags /O2 /Ob1 /arch:SSE /Gr
/* AI_SCRIPT_COMMANDS.CPP: the ai references of the script functions. An ai index
   names a squad, a squad group, an actor or a starting location by its type
   in the top two bits. */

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

/* the actor whose command script is being run (hs_game_evaluators.cpp) */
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

/* the objects (a local view) */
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

/* the vehicles of a squad (a local view of the objects) */
struct s_ai_script_squad_vehicle
{
	byte unknown000[0x3a4];
	long next_squad_vehicle_index;
	long starting_location_name;
};

/* the actor an actor or starting location index names */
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

/* the vehicle a starting location index names */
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

/* The perception loop inlines the object-list insertion. */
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

// Creates a list of the units and swarm creatures belonging to the selected actors.
// @retail 0x272ea0
long __stdcall ai_build_object_list(long ai_index)
{
	/* The caller supplies the ai index on the stack. */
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

/* the objects (a local view) */
struct s_ai_script_unit
{
	byte unknown000[0xaa];
	byte object_type;
	byte unknown0ab[0x12c - 0xab];
	long actor_index;
};

/* the ai index of the actor of a unit */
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

/* the clump objects (g_clumps), 0x50 bytes each */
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

/* resets (1e1a00) the actor of every object in an object list */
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

/* sets a flag of the unit of every actor an ai index names, or of the objects
   of its perception when it has no unit */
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

/* whether an object is dead: flagged so, or by its model, and without
   vitality (object_vitality_floor.cpp) */
bool object_is_at_vitality_floor(long object_index);

/* whether every actor an ai index names (or every object of the perception of
   one without a unit) is dead */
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

/* the flags of the units (a local view) */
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

/* sets a flag of every unit of an object list */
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

/* sets another flag of every unit of an object list */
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

// Marks or unmarks actors for removal when out of view and flags their clumps for review.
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

// Enables or disables sound detection for the selected squads.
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
				s_squad_datum *local_0 = squad_get(iterator.squad_index);
				if (flag) local_0->is_deaf = true;
				else local_0->is_deaf = false;
			}
		}
	}
}

PRIVATE __forceinline void squad_set_perception_suppressed(s_squad_datum *arg_0, bool arg_1)
{
    if (arg_1)
        arg_0->is_blind = true;
    else
        arg_0->is_blind = false;
}

// Enables or disables object detection for selected squads or a single actor.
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

/* the same as hs_game_evaluators.cpp's game_seconds_to_ticks_round */
inline long ai_seconds_to_ticks_round(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

/* the clumps (g_clumps, 0x50 bytes), their props (g_props, 0xc4 bytes) and
   the props' members (g_prop_references, 0x3c bytes) */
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

/* squad_advance_member_cursor (squads.cpp), which retail inlines here */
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

/* sets the state of the props of an object the actors of a squad know (each
   clump once) */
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

/* an actor index singled out for the ai scripts (NONE when there is none) */
long g_ai_current_actor_index = NONE;

// Requests death for each unit or swarm and keeps the actor currently being updated.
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

/* for every squad an ai index names (or the squad of a starting location),
   calls 201520 and remembers the ai index in the ai globals */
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

/* the actors (a local view) */
struct s_actor_squad_transfer_view
{
	byte unknown000[0x20];
	long next_actor_index;
	byte unknown024[0x34 - 0x24];
	long squad_index;
};

void actor_reassign_squad_membership(long actor_index, short squad_index);
bool squad_is_in_group(long squad_index, long squad_group_index);

// Checks whether the reference names the given squad or a group containing it.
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

/* moves the actors and vehicles an ai index names into a squad */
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

/* for every squad an ai index names, calls 201520 and 204010 with a squad */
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

// Returns the number of units engaged in combat for an actor, squad or squad group.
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

/* the actors (a local view) */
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

/* makes the actors an ai index names braindead (or restores them) */
// @retail 0x274e70
void ai_set_actors_braindead(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		/* retail treats the iterator as reachable from memory (as in ai_squad_iterator_next),
		   so the erase lookup recomputes (actor_index & 0xffff) * 0x888 after writing value084 */
		s_ai_actor_iterator *iterator_pointer = &iterator;
		s_ai_actor_iterator *const *iterator_reference = &iterator_pointer;
		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(*iterator_reference))
		{
			long actor_index = iterator.actor_index;
			/* retail stores a copy of the actor index in a stack slot it never reads */
			volatile long stored_actor_index = actor_index;
			actor_set_braindead(actor_index, flag);
		}
	}
}

/* the same for the actors of the units of an object list and of the units
   attached to them */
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

// Applies a valid scenario order to the referenced squad or squad group.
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

/* the scenario's squads and the entries their +0x36 index names (8 bytes
   each at +0x17c), a local view */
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

/* puts a unit into a squad */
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

/* puts the units of an object list into a squad */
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

/* squad_begin_member_walk (squads.cpp), which retail inlines here */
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

/* the team fields of the squads, actors and objects (local views) */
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

/* sets the team of the squads an ai index names and of their actors */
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

/* whether a named trigger holds for the squad or squad group an ai index names */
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

/* counts the actors an ai index names (mode 0 and 1 pick a count of each
   squad, 2 their difference) and averages their vitality */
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

/* makes two teams allies; an alliance with the player team (1) breaks after
   five incidents and mends after a time that grows with the difficulty */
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

/* an actor that may board a vehicle: whether it is busy with a vehicle
   entry already, then nearest first */
struct s_vehicle_load_candidate
{
	long actor_index;
	real distance_squared;
	bool busy;
};

/* the slot of type 0x4c (entering a vehicle seat) */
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

real distance_sq3f(point3f const *a, point3f const *b); /* fullscreen_passes.cpp */

/* the unit definition's seats, as vehicle_driver_seat_index reads them */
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

/* the first seat of a vehicle flagged as the driver's (bit 2), NONE if none */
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

PRIVATE __forceinline bool unit_request_immediate_boarding(long arg_0, s_object_seat const *arg_1, s_unit_request *arg_2)
{
	arg_2->type = 0x1c;
	arg_2->vehicle_entry.object_index = arg_1->object_index;
	arg_2->vehicle_entry.seat_index = arg_1->seat_index;
	arg_2->vehicle_entry.skips_entry_animation = true;
	arg_2->vehicle_entry.forces_seat_entry = false;
	return unit_request_dispatch(arg_0, arg_2);
}

/* puts the actors an ai index names into the free seats of a vehicle (or
   makes them walk to them), nearest first, best seat first */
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

/* makes the actors an ai index names leave their vehicles (only the seats
   the filter names, unless it is NONE) */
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

/* the actor (0x888 bytes) as 2758b0 reads it: its unit and character */
struct s_actor_resupply_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x54 - 0x1c];
	long character_index;
	byte unknown058[0x888 - 0x58];
};

/* the unit as 2758b0 reads it: two values that set two flags, and its
   grenades (the current type and a count of each) */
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

/* the character's grenade properties of a grenade type (1e53e0) */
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

/* gives the actors an ai index names a random number of grenades of their
   current type, by their character */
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
					/* volatile: retail reads the actor's unit again for the add, keeping the actor in ebp, though
					   no store sits between the two reads; the plain read is shared with the count's */
					unit_add_grenades(((volatile s_actor_datum *)actor)->unit_index, grenades->grenade_type,
						(char)(count - current_count));
			}
		}
	}
}

// Sets whether the selected squads stay active outside active clusters in the current BSP.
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

// Sets a flag on the actor controlling the unit only while the actor is on the unassigned list.
// @retail 0x275ad0
void function_275ad0(long unit_index, bool flag)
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

/* the objects (a local view) */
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

/* the vehicle the actor an ai index names rides in */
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

/* sets a flag (1e4650) on every actor an ai index names */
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

/* the sum of a count of the squads an ai index names */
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
/* the objects (a local view) */
struct s_ai_script_seat_unit
{
	byte unknown000[0x3b0];
	long reserved_seats;
};

/* sets or clears the bit of the seat of a vehicle with the given label in the
   unit holding it */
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

// Reserves or releases all seats on each vehicle in the seat list.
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
// Returns the highest alert level among the selected actors, or zero if none are found.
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

/* plays a sound on the unit of an actor and makes its command script (or the
   actor) wait for it */
// @retail 0x2760a0
real ai_play_sound_and_wait(long actor_index, long script_index, long name, long sound_index, real scale, real pitch)
{
	real duration;
	sound_impulse_slot_play_permutation(sound_index, actor_datum_get(actor_index)->unit_index, pitch, g_sound_source_default_gain, g_sound_source_default_gain, name, (long)&duration);

	real seconds = duration * scale;
	real local_0 = (real)g_game_time_globals->ticks_per_second * seconds;
	__asm
	{
		fld local_0
		fistp duration
	}

	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		real local_1 = (real)*(long *)&duration;
		script->type = 0;
		script->primary_argument = local_1;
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

/* the ticks a vocalization of the first actor an ai index names lasts */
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

/* the actor's prop references (g_prop_references, 0x3c bytes each), chained from the
   actor's +0x58, and the props (g_props, 0xc4 bytes each) they name */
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

/* actor_prop_iterator_begin and actor_advance_contact_walk (ai_clump_iterators.cpp), which retail
   inlines here */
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

/* plays a vocalization on the first actor an ai index names and points that
   actor at the prop it rates highest; returns the vocalization's ticks */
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

/* record_pool_iterator_step (record_pool.cpp) with its next used index search,
   both inlined; the search returns from inside its loop */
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

/* the object an actor would look at: the object of the nearest prop it
   perceives, else the unit of the nearest player */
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

/* sends a unit a request of type 0x24 with every other field clear; the request is this helper's own local
   (see the note at ai_request_cover_pose) */
PRIVATE inline bool unit_request_default_cover(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = 0x24;
	return unit_request_dispatch(unit_index, &request);
}

/* whether an actor an ai index names runs the command script named */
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

/* the scenario's flocks (0x84 bytes each; scenario_flocks.cpp): their structure
   bsp */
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

/* creates the flock named, if it is in the current structure bsp */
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

/* gives every actor an ai index names a command script (258040) */
// @retail 0x276440
void ai_enqueue_command_script(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_enqueue(iterator.actor_index, script_index, NONE);
}

long command_script_push(long actor_index, short script_index, long thread_index);

/* gives every actor an ai index names a command script (257fa0) */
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

/* gives every actor an ai index names a command script (257ed0) */
// @retail 0x2764c0
void ai_replace_command_scripts(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		command_script_replace_queue(iterator.actor_index, script_index, NONE);
}

/* gives the first actors two ai indices name a shared command script */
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

/* gives the first actors three ai indices name a shared command script */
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

/* the object position (+0x30) of a player's unit */
struct s_ai_player_position_view
{
	byte unknown00[0x30];
	point3f center;
};

/* random_real_between's squared distance, inlined (the same terms as
   hs_game_evaluators.cpp's distance3d_inline) */
inline real ai_distance_squared3d(point3f const *a, point3f const *b)
{
	vector3f v;
	v.i = a->x - b->x;
	v.j = a->y - b->y;
	v.k = a->z - b->z;
	return v.j * v.j + (v.i * v.i + v.k * v.k);
}

/* whether the unit of a player is within a distance of an actor an ai index
   names */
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

/* the joint command scripts (g_joint_command_scripts, 0x8c bytes each; command_scripts.cpp) */
struct s_ai_script_joint
{
	byte unknown00[8];
	short scene_index;
	byte unknown0a[0x8c - 0xa];
};

extern s_record_pool *g_joint_command_scripts;

/* the scenario's scenes and their roles (local views) */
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

/* makes the current command script hand itself (258230) to the first actor
   an ai index names */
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

/* makes the current command script take the role named in its joint command
   script */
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

/* whether an actor an ai index names has the command script named queued */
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

/* the length of the chain of command scripts of the actor an ai index names */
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

/* points the current command script at a point of a point set */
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

/* the scenario's point sets (the scripting data of g_scenario) */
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


/* points the current command script at the point of a point set nearest the
   current actor */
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

/* plays a scripted animation on the current actor's unit and makes the
   current command script wait for it (scaled) */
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

/* ends the current actor's unit's scripted animation */
// @retail 0x277380
void command_script_stop_animation(void)
{
	if (g_command_script_current_index != NONE)
	{
		s_actor_datum *local_0 = actor_datum_get(g_command_script_current_actor_index);
		long unit_index = *(volatile long *)&local_0->unit_index;
		if (unit_is_playing_scripted_animation(unit_index))
			unit_end_scripted_animation(unit_index, 0x7000101);
	}
}

/* the actors (a local view) */
struct s_actor_teleport_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x229 - 0x1c];
	bool flying;
};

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

/* places the current actor's unit at a point, facing another point */
// @retail 0x2773d0
void command_script_teleport_actor(long point_reference, long facing_point_reference)
{
	if (g_command_script_current_actor_index != NONE && command_script_point_is_valid(point_reference))
	{
		s_actor_teleport_view *actor = (s_actor_teleport_view *)actor_datum_get(g_command_script_current_actor_index);
		s_command_script_teleport_pose local_0;
		local_0.unit_index = actor->unit_index;

		path_point_get_world_position(scenario_point_get(point_reference), &local_0.destination);
		long unit_index = local_0.unit_index;
		object_get_facing_vector(unit_index, &local_0.forward);
		if (command_script_point_is_valid(facing_point_reference))
		{
			s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_scenario;
			s_path_node_position *facing = &scenario->scripting_data->point_sets[(facing_point_reference >> 16) & 0xffff].points[facing_point_reference & 0xffff].position;
			path_point_get_world_position(facing, &local_0.facing_point_or_up.unit_index);
			vector3d_from_points3d(&local_0.destination, &local_0.facing_point_or_up.unit_index, &local_0.forward);
			if (actor->flying)
			{
				if (vector3f_normalize_get_length(&local_0.forward) == g_math_real_zero)
					object_get_facing_vector(unit_index, &local_0.forward);
				vector3f_get_up_for_forward(&local_0.forward, &local_0.facing_point_or_up.up);
			}
			else
			{
				local_0.forward.k = 0.0f;
				if (normalize2d((point2f *)&local_0.forward) == 0.0f)
				{
					object_get_facing_vector(unit_index, &local_0.forward);
					local_0.forward.k = 0.0f;
					if (normalize2d((point2f *)&local_0.forward) == g_math_real_zero)
						local_0.forward = *g_real_math_forward3d;
				}
				local_0.facing_point_or_up.up = *g_real_math_up3d;
			}

			long object_index = object_get_root(unit_index);
			object_set_position_and_axes(object_index, &local_0.destination, &local_0.forward, &local_0.facing_point_or_up.up, NULL, false);
			object_reset_after_teleport(object_index);
			actor_hold_position(g_command_script_current_actor_index);
		}
	}
}

void command_script_clear_follow_target(long cs_index);

void command_script_clear_follow_target(long cs_index);

/* the current command script's distances (stored squared) to an object */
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
			s_command_script *local_0 = command_script_get(script_index);
			local_0->has_aim_target = true;
			local_0->aim_target_type = 1;
			local_0->aim_target_index = object_index;
			target->should_face_target = true;
			target->lowers_weapon = true;
		}
	}
}

/* the current command script's distances (stored squared) */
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

// Gives the target actors maximum detection priority among selected observers for five seconds.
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

void actor_remove_and_adjust_drops(long arg_0);
void __stdcall object_request_deletion(long arg_0);
void __stdcall swarm_delete(long arg_0);
bool __stdcall object_is_tied_to_player(long arg_0);

struct s_ai_squad_vehicle_link
{
	byte field_0[0x3a0];
	long squad_index;
	long next_squad_vehicle_index;
};

// Removes actors, units, swarms and unprotected squad vehicles, deferring removal of the current actor.
// @retail 0x2736c0
void __stdcall ai_erase_selection(long arg_0)
{
	if (arg_0 != NONE)
	{
		s_ai_squad_iterator squad_cursor;
		s_ai_actor_iterator actor_cursor;
		s_actor_datum *local_1;
		ai_actor_iterator_new(arg_0, &actor_cursor);
		while ((local_1 = ai_actor_iterator_next(&actor_cursor)) != NULL)
		{
			if (actor_cursor.actor_index == g_ai_current_actor_index)
				*((byte *)local_1 + 0xd) = true;
			else
			{
				s_actor_datum *local_2 = actor_datum_get(actor_cursor.actor_index);
				long local_3 = local_2->unit_index;
				long local_4 = local_2->perception_index;
				actor_remove_and_adjust_drops(actor_cursor.actor_index);
				if (local_3 != NONE)
					object_request_deletion(local_3);
				else if (local_4 != NONE)
					swarm_delete(local_4);
			}
		}
		s_squad_datum *local_6;
		ai_squad_iterator_new_inline(&squad_cursor, arg_0);
		while ((local_6 = ai_squad_iterator_next(&squad_cursor)) != NULL)
		{
			long local_7 = local_6->first_vehicle_index;
			long local_8 = NONE;
			while (local_7 != NONE)
			{
				long local_11 = local_7;
				s_ai_squad_vehicle_link *local_10 = (s_ai_squad_vehicle_link *)object_try_get(local_7, 2);
				if (!local_10)
					break;
				local_7 = local_10->next_squad_vehicle_index;
				if (!object_is_tied_to_player(local_11))
				{
					local_10->squad_index = NONE;
					object_request_deletion(local_11);
				}
				else
				{
					local_10->next_squad_vehicle_index = local_8;
					local_8 = local_11;
				}
			}
			local_6->first_vehicle_index = local_8;
		}
	}
}

PRIVATE __forceinline bool vehicle_seat_is_unavailable(long arg_0, short arg_1, s_slot_object_view *object)
{
	bool result = false;
	if (unit_seat_find_seated_child(arg_0, arg_1) != NONE)
		result = true;
	else if (object->type == 1 && ((object->blocked_seats & (1 << arg_1)) || (object->reserved_seats & (1 << arg_1))))
		result = true;
	return result;
}

PRIVATE __forceinline long vehicle_resolve_controlling_parent(long arg_0)
{
	long result = arg_0;
	long local_0 = arg_0;
	while (local_0 != NONE)
	{
		s_slot_object_view *local_1 = object_get(local_0);
		if (!TEST_FIELD_BIT((*(dword *)((byte *)local_1 + 4) >> 26) & 1)) break;
		local_0 = local_1->parent_index;
	}
	if (object_header_get(local_0)->type == 1)
		result = local_0;
	return result;
}

// Orders nearby free actors into priority seats in squad vehicles and returns the number assigned.
// @retail 0x274470
short __stdcall ai_board_squad_vehicles(long arg_0)
{
	struct { s_vehicle_enter_slot motion_sample; s_ai_actor_iterator boarding_iterator; } local_40;
	dword local_0[10];
	s_object_seat local_1[320];
	short local_2 = 0;
	short local_3 = 0;
	short local_4 = 0;
	memset(local_0, 0, sizeof(local_0));
	{
		s_ai_squad_iterator local_5;
		ai_squad_iterator_new_inline(&local_5, arg_0);
		s_squad_datum *local_6;
		while ((local_6 = ai_squad_iterator_next(&local_5)) != NULL)
		{
			long local_7 = local_6->first_vehicle_index;
			while (local_7 != NONE && local_2 < 320)
			{
				s_ai_script_squad_vehicle *local_8 = (s_ai_script_squad_vehicle *)ai_script_object_get(local_7);
				short local_9 = 0;
				unit_collect_seats(local_7, &local_1[local_2], &local_9, 320 - local_2);
				local_2 += local_9;
				local_7 = local_8->next_squad_vehicle_index;
			}
			if (local_2 >= 320) break;
		}
	}
	for (short local_10 = 0; local_10 < local_2; local_10++)
		if (vehicle_seat_is_unavailable(local_1[local_10].object_index, local_1[local_10].seat_index, object_get(local_1[local_10].object_index)))
			bit_vector_set(local_0, local_10, true);

	ai_actor_iterator_new(arg_0, &local_40.boarding_iterator);
	while (ai_actor_iterator_next(&local_40.boarding_iterator))
		if (actor_behavior_find_level(local_40.boarding_iterator.actor_index, 0x4c) == NONE) local_4++;
	for (;;)
	{
		short local_13 = NONE;
		real local_12 = 0.0f;
		long local_14 = NONE;
		bool local_15 = false;
		for (short local_16 = 0; local_16 < local_2; local_16++)
		{
			s_object_seat *local_17 = &local_1[local_16];
			if (local_17->object_index != local_14)
			{
				local_14 = local_17->object_index;
				long local_18 = vehicle_resolve_controlling_parent(local_14);
				local_15 = vehicle_seat_is_unavailable(local_18, vehicle_driver_seat_index(local_18), object_get(local_18));
			}
			if (!bit_vector_test(local_0, local_16))
			{
				s_unit_seat_definition *local_29 = local_17->definition;
				real local_19 = 0.0f;
				if (TEST_FIELD_BIT(local_29->flags.can_steer))
				{
					if (TEST_FIELD_BIT(local_29->flags.controls_weapon)) local_19 = 3.0f;
					else if (local_4 > 0) local_19 = 5.0f;
				}
				else if (TEST_FIELD_BIT(local_29->flags.controls_weapon))
				{
					local_19 = local_15 ? 20.0f : 0.0f;
				}
				else if (!TEST_FIELD_BIT(local_29->flags.is_boarding_seat))
				{
					local_19 = local_15 ? 1.0f : 0.0f;
				}
				if (local_19 > local_12) { local_12 = local_19; local_13 = local_16; }
			}
		}
		if (local_13 == NONE) break;
		long local_20 = local_1[local_13].object_index;
		short local_21 = local_1[local_13].seat_index;
		real local_22 = 3.402823466e38f;
		long local_23 = NONE;
		if (local_12 == 0.0f) break;
		point3f local_24;
		object_get_world_position(local_20, &local_24);
		s_ai_actor_iterator local_25;
		ai_actor_iterator_new(arg_0, &local_25);
		s_actor_datum *local_26;
		while ((local_26 = ai_actor_iterator_next(&local_25)) != NULL)
		{
			if (actor_behavior_find_level(local_25.actor_index, 0x4c) == NONE && local_26->vehicle_index == NONE)
			{
				vector3f local_27;
				vector3d_from_points3d(&local_26->position, &local_24, &local_27);
				real local_28 = length_sq3f(&local_27);
				if (local_28 < local_22) { local_23 = local_25.actor_index; local_22 = local_28; }
			}
		}
		if (local_23 != NONE)
		{

			memset(&local_40.motion_sample, 0, sizeof(local_40.motion_sample));
			local_40.motion_sample.seat_index = local_21;
			local_40.motion_sample.near_radius = 3.402823466e38f;
			local_40.motion_sample.far_radius = 3.402823466e38f;
			local_40.motion_sample.vehicle_index = local_20;
			local_40.motion_sample.requires_reach_check = false;
			local_40.motion_sample.can_change_seats = false;
			local_40.motion_sample.has_vehicle_target = true;
			local_40.motion_sample.is_entry_forced = true;
			if (actor_behavior_start_at_level(local_23, 0x4c, (s_slot *)&local_40.motion_sample, 1))
			{
				local_3++;
				local_4--;
			}
		}
		bit_vector_set(local_0, local_13, true);
	}
	return local_3;
}
