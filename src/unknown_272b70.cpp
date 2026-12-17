// @flags /O2 /Ob1 /arch:SSE /Gr
/* UNKNOWN_272B70.CPP: the ai references of the script functions. An ai index
   names a squad, a squad group, an actor or a starting location by its type
   in the top two bits. */

#include "unknown_11c920.h"
#include "globals.h"
#include "squads.h"
#include "unknown_272b70.h"
#include "command_scripts.h"
#include "units.h"
#include "slot_handler.h"
#include "unknown_1dee50.h"
#include "unknown_2551c0.h"
#include "unknown_20fe20.h"
#include "unknown_0259d0.h"
#include "data_array.h"
#include "object_markers.h"
#include "unknown_11a4d0.h"
#include <stdlib.h>
#include <string.h>

/* the actor whose command script is being run (unknown_29f5b0.cpp) */
extern long g_50240c;

/* the scenario's squads (g_4e0350, globals.h), 0x74 bytes each, and their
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
	word flags10a;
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
long function_272b70(long ai_index)
{
	long actor_index = NONE;
	if (ai_index_get_type(ai_index) == _ai_index_type_actor)
	{
		actor_index = data_datum_index(g_4f55f0, ai_index & 0xffff);
	}
	else if (ai_index_get_type(ai_index) == _ai_index_type_starting_location)
	{
		short squad_index = (short)((ai_index >> 16) & 0x3fff);
		short starting_location_index = (short)ai_index;
		if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_4e0350)->squad_count)
		{
			s_scenario_squad *squad = &((s_scenario_squads_view *)g_4e0350)->squads[(word)squad_index];
			if (starting_location_index >= 0 && starting_location_index < squad->starting_location_count)
			{
				s_scenario_starting_location *starting_location = &squad->starting_locations[starting_location_index];
				s_squad_actor_iterator iterator;
				function_204d30(&iterator, squad_index);
				s_actor_datum *actor;
				while ((actor = function_204d70(&iterator)) != NULL)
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
long function_272c90(long ai_index)
{
	long result = NONE;
	if ((ai_index & 0xc0000000) == 0xc0000000)
	{
		short squad_index = (short)((ai_index >> 16) & 0x3fff);
		short starting_location_index = (short)ai_index;
		if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_4e0350)->squad_count)
		{
			s_scenario_squad *squad = &((s_scenario_squads_view *)g_4e0350)->squads[(word)squad_index];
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
		function_204db0(&iterator->group_iterator, ai_index & 0xffff);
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
		function_204db0(&iterator->group_iterator, ai_index & 0xffff);
		function_204e10(&iterator->group_iterator);
		iterator->squad_index = iterator->group_iterator.squad_index;
		function_204d30(&iterator->field_10, iterator->squad_index);
		iterator->actor_index = NONE;
	}
	else if (type == _ai_index_type_squad)
	{
		iterator->squad_group_index = NONE;
		iterator->squad_index = ai_index & 0xffff;
		iterator->actor_index = NONE;
		function_204d30(&iterator->field_10, ai_index & 0xffff);
	}
	else if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		iterator->squad_index = NONE;
		iterator->squad_group_index = NONE;
		iterator->actor_index = function_272b70(ai_index);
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
		actor = function_204d70(&iterator->field_10);
		iterator->actor_index = iterator->field_10.actor_index;
		if (actor)
			return actor;
		iterator->actor_index = NONE;
		if (iterator->squad_group_index == NONE)
			return actor;
		s_squad_datum *squad = function_204e10(&iterator->group_iterator);
		iterator->squad_index = iterator->group_iterator.squad_index;
		if (!squad)
			return NULL;
		function_204d30(&iterator->field_10, iterator->squad_index);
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

long function_1ded60(void);
void function_1dedb0(long list_index, long object_index);

struct s_ai_script_object_list
{
	byte unknown00[6];
	short count;
	long first_reference_index;
};

/* The perception loop inlines the object-list insertion. */
inline void ai_script_object_list_add(long list_index, long object_index)
{
	s_ai_script_object_list *list = &((s_ai_script_object_list *)g_4f55d8->data)[list_index & 0xffff];
	long reference_index = record_pool_allocate(g_4f55d4);
	if (reference_index != NONE)
	{
		s_object_reference_1dee50 *reference = (s_object_reference_1dee50 *)(g_4f55d4->data + (reference_index & 0xffff) * g_4f55d4->size);
		reference->object_index = object_index;
		reference->next_reference_index = list->first_reference_index;
		list->first_reference_index = reference_index;
	}
	list->count++;
}

// @retail 0x272ea0
long __stdcall function_272ea0(long ai_index)
{
	/* The caller supplies the ai index on the stack. */
	long const *const local_87dd4a = &ai_index;
	long list_index = NONE;
	if (*local_87dd4a != NONE)
	{
		list_index = function_1ded60();
		if (list_index != NONE)
		{
			s_ai_actor_iterator iterator;
			ai_actor_iterator_new(*local_87dd4a, &iterator);
			s_actor_datum *actor;
			while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
			{
				if (actor->unit_index != NONE)
					function_1dedb0(list_index, actor->unit_index);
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
long function_272ff0(long object_index)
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

/* the clump objects (g_502420), 0x50 bytes each */
struct s_ai_script_clump_object
{
	byte unknown00[0x3c];
	bool flag3c;
	byte unknown3d[0x50 - 0x3d];
};

void __stdcall function_1e1a00(long index, bool value);

/* an object, or NULL for NONE */
inline s_slot_object_view *object_get_or_null(long object_index)
{
	return object_index == NONE ? NULL : object_get(object_index);
}

/* resets (1e1a00) the actor of every object in an object list */
// @retail 0x273150
void function_273150(long list_index)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);

	while (object_index != NONE)
	{
		s_slot_object_view *object = object_get_or_null(object_index);

		if (object->actor_index != NONE)
			function_1e1a00(object->actor_index, 0);
		object_index = function_x457076(&reference_index);
	}
}

inline void ai_script_object_set_flag10a_14(long object_index, bool flag)
{
	if (object_index != NONE)
	{
		word *flags = &ai_script_object_get(object_index)->flags10a;
		if (flag)
			*flags |= 0x4000;
		else
			*flags &= ~0x4000;
	}
}

/* sets a flag of the unit of every actor an ai index names, or of the objects
   of its perception when it has no unit */
// @retail 0x273200
void function_273200(long ai_index, bool flag)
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
   vitality (unknown_0dc310.cpp) */
bool function_dc310(long object_index);

/* whether every actor an ai index names (or every object of the perception of
   one without a unit) is dead */
// @retail 0x2732e0
bool function_2732e0(long ai_index)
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
			result = function_dc310(actor->unit_index);
		}
		else if (actor->perception_index != NONE)
		{
			s_ai_object_iterator object_iterator;

			object_iterator.next_index = perception_get(actor->perception_index)->object_index;
			object_iterator.index = NONE;
			while (swarm_creature_iterator_next(&object_iterator))
			{
				result = function_dc310(object_iterator.index);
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
	dword flag7 : 1;
	dword flag8 : 1;
	dword : 23;
};

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);

/* sets a flag of every unit of an object list */
// @retail 0x275160
void function_275160(long list_index, bool flag)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_ai_script_unit_flags *unit = (s_ai_script_unit_flags *)function_badc0(object_index, 3);
		if (unit)
		{
			if (flag)
				unit->flag7 = true;
			else
				unit->flag7 = false;
		}
		object_index = function_x457076(&reference_index);
	}
}

/* sets another flag of every unit of an object list */
// @retail 0x275270
void function_275270(long list_index, bool flag)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_ai_script_unit_flags *unit = (s_ai_script_unit_flags *)function_badc0(object_index, 3);
		if (unit)
		{
			if (flag)
				unit->flag8 = true;
			else
				unit->flag8 = false;
		}
		object_index = function_x457076(&reference_index);
	}
}

// @retail 0x2738a0
void function_2738a0(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		s_actor_datum *actor = ai_actor_iterator_next(&iterator);
		while (actor)
		{
			actor->flag00c = flag;
			if (flag && actor->clump_object_index != NONE)
				((s_ai_script_clump_object *)g_502420->data)[actor->clump_object_index & 0xffff].flag3c = true;
			actor = ai_actor_iterator_next(&iterator);
		}
	}
}

inline void squad_set_flag1(long squad_index, bool flag)
{
	if (g_4f55d0->active)
		squad_get(squad_index)->flag1 = flag;
}

inline void squad_set_flag0(long squad_index, bool flag)
{
	if (g_4f55d0->active)
		squad_get(squad_index)->flag0 = flag;
}

// @retail 0x273900
void function_273900(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new_inline(&iterator, ai_index);
		while (ai_squad_iterator_next(&iterator))
		{
			if (g_4f55d0->active)
			{
				s_squad_datum *local_0 = squad_get(iterator.squad_index);
				if (flag) local_0->flag1 = true;
				else local_0->flag1 = false;
			}
		}
	}
}

PRIVATE __forceinline void function_2739d7(s_squad_datum *arg_0, bool arg_1)
{
    if (arg_1)
        arg_0->flag0 = true;
    else
        arg_0->flag0 = false;
}

// @retail 0x2739d0
void function_2739d0(long ai_index, bool flag)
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
                if (g_4f55d0->active)
                    function_2739d7(squad_get(iterator.squad_index), flag);
            }
			break;
		}
		case _ai_index_type_actor:
		case _ai_index_type_starting_location:
		{
			long actor_index = function_272b70(ai_index);
			if (actor_index != NONE)
				actor_datum_get(actor_index)->flag228 = flag;
			break;
		}
		}
	}
}

/* the same as unknown_29f5b0.cpp's game_seconds_to_ticks_round */
inline long ai_seconds_to_ticks_round(real seconds)
{
	real ticks_real = (real)g_510c54->field_2_3 * seconds;
	long ticks;
	__asm
	{
		fld ticks_real
		fistp ticks
	}
	return ticks;
}

/* the clumps (g_502420, 0x50 bytes), their props (g_50241c, 0xc4 bytes) and
   the props' members (g_502418, 0x3c bytes) */
struct s_ai_clump_273d30
{
	byte unknown00[0x14];
	long first_prop_index;
	byte unknown18[0x50 - 0x18];
};

struct s_ai_prop_273d30
{
	byte unknown00[8];
	long object_index;
	byte unknown0c[0x14 - 0xc];
	long next_prop_index;
	long first_member_index;
	long actor_index;
	byte unknown20[0xc4 - 0x20];
};

struct s_ai_prop_member_273d30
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

/* function_204d70 (squads.cpp), which retail inlines here */
static inline s_actor_datum *squad_actor_iterator_next_inlined(s_squad_actor_iterator *iterator)
{
	s_actor_datum *actor = NULL;
	if (g_4f55d0->active && iterator->next_actor_index != NONE)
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
void function_273d30(long ai_index, long object_index)
{
	if (!(ai_index & 0xc0000000))
	{
		dword clump_bits[1];
		s_squad_actor_iterator iterator;
		s_actor_datum *actor;

		clump_bits[0] = 0;
		long squad_index = ai_index & 0xffff;
		function_204d30(&iterator, squad_index);
		while ((actor = squad_actor_iterator_next_inlined(&iterator)) != NULL)
		{
			long clump_index = actor->clump_object_index;
			if (clump_index == NONE)
				continue;
			if (bit_vector_test(clump_bits, clump_index & 0xffff))
				continue;
			bit_vector_set(clump_bits, clump_index & 0xffff, true);

			long prop_index = ((s_ai_clump_273d30 *)g_502420->data)[clump_index & 0xffff].first_prop_index;
			while (prop_index != NONE)
			{
				s_ai_prop_273d30 *prop = &((s_ai_prop_273d30 *)g_50241c->data)[prop_index & 0xffff];
				if (prop->object_index == object_index)
				{
					long member_index = prop->first_member_index;
					while (member_index != NONE)
					{
						s_ai_prop_member_273d30 *member = &((s_ai_prop_member_273d30 *)g_502418->data)[member_index & 0xffff];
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

// @retail 0x273ef0
void function_273ef0(long ai_index, bool flag)
{
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		actor->flag223 = flag;
		actor = ai_actor_iterator_next(&iterator);
	}
}

void function_1e2a00(long actor_index, bool flag, bool keep);
bool function_1e32e0(long actor_index, bool flag);
bool function_1e1de0(long actor_index);

/* an actor index singled out for the ai scripts (NONE when there is none) */
long g_46fc80 = NONE;

// @retail 0x273670
void function_273670(long ai_index, bool flag)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(&iterator))
			function_1e2a00(iterator.actor_index, flag, iterator.actor_index == g_46fc80);
	}
}

void function_201520(short value, long type, short a, bool b, bool c);
void function_204010(long squad_index, long other_squad_index);

/* for every squad an ai index names (or the squad of a starting location),
   calls 201520 and remembers the ai index in the ai globals */
// @retail 0x273480
void function_273480(long ai_index)
{
	if (ai_index != NONE)
	{
		long type = ai_index_get_type(ai_index);
		if (type == _ai_index_type_squad || type == _ai_index_type_squad_group)
		{
			s_ai_squad_iterator iterator;
			ai_squad_iterator_new_inline(&iterator, ai_index);
			while (ai_squad_iterator_next(&iterator))
				function_201520(NONE, iterator.squad_index, NONE, 0, 1);
			g_4f55d0->unknown364 = ai_index;
		}
		else if (type == _ai_index_type_starting_location)
		{
			short squad_index = (short)((ai_index >> 16) & 0x3fff);
			short starting_location_index = (short)ai_index;
			if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_4e0350)->squad_count &&
				starting_location_index >= 0 &&
				starting_location_index < ((s_scenario_squads_view *)g_4e0350)->squads[(word)squad_index].starting_location_count)
			{
				function_201520(1, squad_index, ai_index, 0, 1);
				g_4f55d0->unknown364 = (word)squad_index;
			}
		}
	}
}

/* the actors (a local view) */
struct s_actor_274140
{
	byte unknown000[0x20];
	long next_actor_index;
	byte unknown024[0x34 - 0x24];
	long squad_index;
};

void function_1e3400(long actor_index, short squad_index);
bool function_2052d0(long squad_index, long squad_group_index);

// @retail 0x272c40
bool function_272c40(long ai_index, long squad_index)
{
	bool result = false;
	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_squad:
		result = squad_index == (ai_index & 0xffff);
		break;
	case _ai_index_type_squad_group:
		result = function_2052d0(squad_index, ai_index & 0xffff);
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
void function_201ad0(long squad_index, long vehicle_index);
void function_2011f0(long squad_index);
void function_201df0(void);

/* moves the actors and vehicles an ai index names into a squad */
// @retail 0x274140
void function_274140(long ai_index, long squad_index)
{
	short actor_count = 0;
	s_ai_squad_iterator squad_cursor;
	s_ai_actor_iterator actor_cursor;
	ai_actor_iterator_new(ai_index, &actor_cursor);
	while (ai_actor_iterator_next(&actor_cursor))
	{
		function_1e3400(actor_cursor.actor_index, squad_index);
		actor_count++;
	}

	long actor_index = g_4f55d0->unknown14;
	while (actor_index != NONE)
	{
		s_actor_274140 *actor = (s_actor_274140 *)actor_datum_get(actor_index);
		if (actor->squad_index != NONE)
		{
			bool in_ai = false;
			switch (ai_index_get_type(ai_index))
			{
			case _ai_index_type_squad:
				in_ai = actor->squad_index == (ai_index & 0xffff);
				break;
			case _ai_index_type_squad_group:
				in_ai = function_2052d0(actor->squad_index, ai_index & 0xffff);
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
			long next_vehicle_index = ((s_ai_script_squad_vehicle *)((s_object_header_view *)g_4e0300->data)[vehicle_index & 0xffff].object)->next_squad_vehicle_index;
			function_201ad0(squad_index, vehicle_index);
			vehicle_index = next_vehicle_index;
		}
	}

	if (actor_count > 0 && squad_index != NONE)
		function_2011f0(squad_index);
	function_201df0();
}

/* for every squad an ai index names, calls 201520 and 204010 with a squad */
// @retail 0x2735c0
void function_2735c0(long ai_index, long squad_ai_index)
{
	if (ai_index != NONE && squad_ai_index != NONE && !(squad_ai_index & 0xc0000000))
	{
		long target_squad_index = squad_ai_index & 0xffff;
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		while (ai_squad_iterator_next(&iterator))
		{
			function_201520(NONE, iterator.squad_index, NONE, 0, 1);
			function_204010(target_squad_index, iterator.squad_index);
		}
		g_4f55d0->unknown364 = ai_index;
	}
}

// @retail 0x273eb0
void function_273eb0(long ai_index, bool flag)
{
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		function_1e32e0(iterator.actor_index, flag);
}

// @retail 0x274090
short function_274090(long ai_index)
{
	short result = 0;

	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_actor:
	case _ai_index_type_starting_location:
	{
		long actor_index = function_272b70(ai_index);
		if (actor_index != NONE && function_1e1de0(actor_index))
			result = 1;
		break;
	}
	case _ai_index_type_squad:
	{
		long squad_index = ai_index & 0xffff;
		if (squad_index >= 0 && squad_index < ((s_scenario_squads_view *)g_4e0350)->squad_count)
			result = squad_get(squad_index)->value16;
		break;
	}
	case _ai_index_type_squad_group:
	{
		long squad_group_index = ai_index & 0xffff;
		if (squad_group_index >= 0 && squad_group_index < ((s_scenario_squads_view *)g_4e0350)->squad_group_count)
			result = squad_group_get(squad_group_index)->value2c;
		break;
	}
	}
	return result;
}

/* the actors (a local view) */
struct s_actor_274e70
{
	byte unknown000[7];
	bool flag007;
	bool flag008;
	byte unknown009[0x18 - 9];
	long unit_index;
	long field_1c;
	byte unknown020[0x84 - 0x20];
	short value084;
};

void swarm_reset_orientations(long field_1c);
void function_1e31b0(long unit_index);

inline void actor_274e70_erase(long actor_index)
{
	s_actor_274e70 *actor = (s_actor_274e70 *)actor_datum_get(actor_index);
	if (actor->flag007 && actor->field_1c != NONE)
		swarm_reset_orientations(actor->field_1c);
	else
		function_1e31b0(actor->unit_index);
	actor->flag008 = true;
}

inline void actor_274f30_update(long actor_index, bool flag)
{
	s_actor_274e70 *actor = (s_actor_274e70 *)actor_datum_get(actor_index);
	if (flag)
	{
		actor->value084 = 0;
		actor_274e70_erase(actor_index);
	}
	else if (actor->value084 == 0)
	{
		actor->value084 = 3;
	}
}

/* makes the actors an ai index names braindead (or restores them) */
// score 47 (was 47): frame (0x34), dead actor_index store and length (192/192 B) match retail; only the shared lookup product differs (ours shares imul eax, eax, 0x888 between update and erase as matched 0x274f30 does; retail computes imul ecx, ecx, 0x888 and imul eax, eax, 0x888 from the one masked eax). GA14 (35 fresh trials, all keeping 0x274f30 and peers matched unless noted): same-TU non-inline static/extern/stdcall/cdecl erase or update 110-175 (fail to inline under /Ob1, break 0x274f30); cross-TU LTCG inlining of erase/update from unknown_1e1f20.cpp (/O2 /Gr, fastcall/stdcall/cdecl, with 0x1e3240 sharing erase, with volatile/record/plain) 47/59; signed/unsigned byte-offset products 47; s_actor_view in erase 47; pointer/const-ref/param-ref index without volatile 59; direct erase with iterator.actor_index 47 or stored_actor_index 49 (201 B); g_4f55f0/data/slot locals 47; inverted if (!flag) 53 (breaks 0x274f30); (word) only in erase 43 or only in update 15 (193 B, movzx, breaks 0x274f30); short *value pointer 65 (breaks 0x274f30/0x2a55a0).
// frame (0x34), dead stack store and length (192/192 B) match; only the shared
// `imul ..., 0x888` differs (while matched 0x274f30 shares it). GB r16 (fast with 0x274f30 and 7 peers
// MATCH, 25 real trials + 1 diag): &actor_index / erase taking long const* (no volatile) 59 (176 B);
// actor_datum_get in each branch 41 (192 B, breaks 0x274f30 149); 0xffffu / byte-offset mul / shift mask /
// % 65536 / padded 0x888 struct / work struct copy-vs-iter / direct iter erase / early return / do-while /
// inverted erase branch all tie 47; (long)(short)&0xffff in update 15 (193 B, movzx, breaks 0x274f30 120) /
// in erase 43 (196 B, breaks 0x274f30 132); direct (word) erase 43 (196 B); flag split 48; inverted if(!flag)
// 53 (breaks 0x274f30 117); diag #pragma optimize("s") 190 (53 B). GA20 (12 real trials + 1 diag, fast with 0x274f30 and
// 7 peers MATCH): stored_actor_index to update 44 (extra reload of [esp+8], NOT kept); masked arg to update 50 (breaks
// 0x2a55a0 10); update local masked index / commuted 0x888 mul / unsigned-vs-signed index either way / real s_actor_datum
// in erase / work struct for-loop / work struct const-ref update (breaks 0x274f30 145) / work struct iter-update+ref-erase /
// diag split mul shape / diag #pragma inline_depth(255) all tie 47.
// 53 (breaks 0x274f30 117); diag #pragma optimize("s") 190 (53 B).
// AO r5 (fast with 0x274f30 and 6 peers): the slot stored from and update fed by iterator.actor_index directly 47;
// the slot declared bare ahead of the iterator and assigned in the loop 47; the index declared in a for header 47;
// every erase field read through its own lookup 35 (194 B, breaks 0x274f30 146: the product is still shared, so the
// lookups' repetition is not the cause); update's three reads through their own lookups 41 (breaks 0x274f30); erase
// taking short/word 177 (64 B, update no longer inlined, breaks 0x274f30/0x2a55a0) or dword 47; update taking short 50
// (movzx, 178 B, breaks 0x274f30); update written out in this body (0x274f30 untouched) with a lookup per branch 48 or
// one shared lookup 47: the product is still hoisted and shared.
// GB r25 (fast with 0x274f30 and 7 peers MATCH, 13 fresh trials): __forceinline erase alone 176 (64 B, update stops
// inlining, breaks 0x274f30/0x2a55a0); mismatched array-index vs byte-offset mul (both directions), mismatched dword vs
// long mask inside lookup (both directions), masked-slot helper in erase, per-arm flag008 stores, while(actor) loop
// (nested and early-return), mismatched padded 0x888 s_actor_274e70 pointer arithmetic (update-only and erase-only),
// shift-mask in erase, and direct update with iterator.actor_index + erase with actor_index all tie 47 (product still
// shared).
// GB r29 (fast with 0x274f30 and 7 peers MATCH, 30 fresh trials + 8 diags): __forceinline both or update alone, swapped
// (flag, actor_index) param order, `long flag` param, macro update/erase, parameterized `datum_get_fixed` (erase or
// both), `static inline` both, commuted byte-offset mul in erase, all 9 signed-vs-unsigned `0x888` and pointer-arith
// combinations, early `if (ai_index == NONE) return`, `word value084`, `actor_get` both, `for`-header iterator, and
// `&actor_index` ref inside erase (keeping volatile) all tie 47 (product still shared); `&actor_index` ref inside update
// or erase without volatile 59 (176 B, drops [esp+8]); direct returned `actor` for update + `iterator.actor_index` for
// erase 81 (156 B); template `datum_get` 175 (67 B, breaks 0x274f30); diags: no `/Ob1` inline 47 / static no-volatile
// 59, 4-byte handle struct by value no-volatile 59, `_ReadWriteBarrier` before erase 47 (breaks 0x274f30) / after flag
// 47, no `/arch:SSE` / `/Ox` / `/G6` / `/G7` / `*(long const *)&actor_index` all 47.
// GB r34 (fast with 0x274f30 and 7 peers MATCH, 20 fresh valid + 2 diag trials): early-return update 53 (breaks
// 0x274f30 117); s_actor_274e70 references 47; union handle without volatile 59; non-forceinline erase_abs / handle
// struct 176 (64 B, update stops inlining, breaks 0x274f30/0x2a55a0); forceinline unmasked-abs split both ways 47;
// wrapper class with init/next methods 61 (out-of-line under /Ob1); work struct without volatile (both w.actor_index or
// split iter/w.actor_index) 47; const-size datum_get_sz 47; actor_get in update + actor_datum_get in erase 47; dword:16
// bitfield union in erase/update/both/274e70-only 47; offset mul in update 47; flag local 47. Diagnostics (forbidden
// redundant Pass-B-eliminated guard `flag ? (actor_index & 0xffff) : 0` or `if (flag)` inside erase): MATCH 00274e70
// byte-for-byte (0 diffs, 192/192 B), proving Pass-A imul CSE is the sole remaining difference (also splits 0x274f30 to
// 568 B / 120). Body unchanged.
// M3 lane GA r37 (21 valid untried fast trials + 1 diag across 2 batches with 0x274f30 and 7 peers MATCH unless noted;
// control 47 at 192/192 B, +0x8, al=19, mk=16; body unchanged): `work` struct (no volatile) with `update` written out in
// 0x274e70 (0x274f30 untouched): iter-then-w 47, w-then-iter 47, store after lookup 49, erase byte mul 47; 0x274e70-only
// `(idx<<3)*0x111` (erase or update), `(idx*0x111)<<3`, 2D `byte[0x111][8]`, `idx*0x880+idx*8`, and diag `(idx+1)*0x888-0x888`
// all fold before Pass A CSE -> 47; `update_ptr(actor, idx, flag)` 47; hoisted `pool` split 48; `while ((it = ...))` 47;
// `erase_pool` / `update_iter` / `erase_ref` (inline or __forceinline with inline erase) 166-176 (64-77 B, stops inlining,
// breaks peers); 0x274e70-only `(word)actor_index` in update (0x274f30 untouched) 15 at 193/192 B (both volatile and work-struct
// no-volatile, al=5, mk=5, all 8 peers MATCH; NOT kept: writes update out by hand + steering `(word)` cast -> `movzx ecx, ax`
// + `and eax, 0xffff` instead of retail's single `and eax, 0xffff; mov ecx, eax`); in erase 43 (196 B).
// M3 lane 7 r243 (fast with 0x274f30 and 0x2a55a0, both MATCH; control 47): the stored copy declared at function scope
// and assigned in the loop 47; stored after the update call 40 (not kept: a statement order, and it adds an ebp home for
// the index where retail has none); the iterator declared at function scope 47; the loop test written `!= NULL` 47; the
// stored copy read from the iterator ahead of the index local 47. The product is still shared.
// M3 lane 7 r246 (h2m fast with 0x274f30 and 0x2a55a0, both MATCH; control 47): the erase helper's arms swapped with
// the test negated 47; update's zero test written `!value` 47; update defined ahead of erase (erase declared first)
// 47; the index local `long const` 47; the flag read once through a const pointer to the parameter 47. The product
// is still shared.
// M3 lane 5 r264 (reduced-image screen with 0x274f30 and 0x2a55a0, both MATCH; control 47): the update written out
// here with the dead copy stored after the lookup 49 (product shared); the index local's address taken and read through
// a pointer for both lookups, no volatile, 59 (176 B: the address folds at once, the store goes, the product stays
// shared); no dead copy at all 59 (176 B, product shared, so the volatile copy does not decide the CSE); the keep arm
// tested `!actor->value084` 47 (same code); the erase step given the update's actor pointer 175 (67 B, the update stops
// inlining; 0x274f30 373). Reading: retail's 0x274f30 reloads g_4f55f0 at each lookup and shares the product, while
// here g_4f55f0 is hoisted into EDI for the loop and the product is recomputed from the shared mask; retail's
// 0x12ce00 shows the same missed CSE (the block index masked twice) in a loop whose pool globals are hoisted. Body
// unchanged.
// M3 lane 5 r265 (reduced-image screen with 0x274f30 and 0x2a55a0; control 47): the erase helper's swarm handle named
// once for its test and call 46 (0x274f30 159, 542 B); the flag copied into a named bool for the update 47; both
// helpers' parameters const 47; the dead copy typed dword 47; the unit index named ahead of the 0x1e31b0 call 47 (the
// 47s the same code). Body unchanged.
// M3 lane GA r47 (10 untried fast trials + 1 diag with 0x274f30, 0x2a55a0 and 6 peers MATCH unless noted; control 47 at
// 192/192 B; body unchanged): actor_index declared at outer block scope 47; erase taking (s_record_pool *, actor_index)
// 176 (64 B, breaks 0x274f30 238 / 0x2a55a0 12); forceinline step helper taking iterator * 47; erase re-fetching actor
// in else arm 46 (breaks 0x274f30 87); update returning bool 47; erase raw byte-offset data load 47; switch on value084
// in else arm 47; flag == true with size_t slot in erase 58 (174 B, breaks 0x274f30 87 / 0x2a55a0 10); negated empty
// value084 branch 47; s_actor_datum in update with work struct (no volatile) 47; diag #pragma inline_depth(2) 47. Pass-A
// CSE still merges imul in every valid form.
// M3 lane 7 r250 (fast screen with 0x274f30 and 0x2a55a0, both MATCH; control 47; the allocator listing shows the shared
// product as one candidate spanning the update and erase blocks, made before allocation): the iterator's returned actor
// pointer held in a local tested `!= NULL` 47; no index local, the dead copy and the update both fed the iterator's field
// 47; the update call in a block of its own 47; the index bound by `long const &` to the iterator's field 47; the erase
// helper taking the index by `long const &` 47. The product is still shared. Body unchanged.
// M3 lane 4 r287 (fast screen with 0x274f30 and 0x2a55a0; control 47): `__assume(actor_index != NONE)` ahead of the
// update with the dead copy 47 (same code), without the copy 59 (176 B); the update's two arms split into a value
// if/else followed by a second `if (flag)` for the erase 60 (170 B; 0x274f30 115, 0x2a55a0 10); the erase called ahead
// of the value reset 44 (0x274f30 112); the erase's lookup written as an array index into the pool 47 (same code). The
// product is still shared. Body unchanged.
// M3 lane 7 r254 (reduced-image screen with 0x274f30 and 0x2a55a0, both MATCH; control 47), the update step written out
// here only: the erase given `(word)(actor_index & 0xffff)` 43 (196 B: the two products split, but the zero-extend
// stays); given `actor_index & 0xffff` 47 and `flag ? actor_index : NONE` 47 (both fold before the product is
// shared); given `flag ? (actor_index & 0xffff) : 0` (diagnostic) 38 (197 B: retail's two products, but the erase's
// own mask stays as a second `and`); the arms swapped under `if (!flag)` 53 (176 B); the update called with
// `flag != false` 47. Body unchanged.
// M3 lane GB r52 (20 valid fast trials across 2 batches with 0x274f30/0x272d90/0x272e20/0x290040/0x1e31b0/0x2a55a0/
// 0x2a55f0/0x1dee80 MATCH unless noted; control 47 at 192/192 B, +0x8; body unchanged): `erase` checking `actor_index ==
// NONE` 40 (53/51 insns, product still shared, breaks 0x274f30 123); `!flag && value084 == 0` before `if (flag)` 53
// (breaks 0x274f30 117); `actor_274f30_set_state(actor_index, 0)` helper 47 (breaks 0x274f30 161); `bool const &flag`
// 47; direct `iterator.actor_index` in both update and erase without volatile 59 (176 B); work-struct `iterator` in
// update + `work.actor_index` in erase 47; local in update + `iterator` in erase with volatile 47; macro update on
// `work.iterator.actor_index` 47; `do/while` with `actor` pointer and work struct 47; `dword` unsigned erase param 47;
// shift-mask in update 47; ternary `value084` before `if (flag)` erase 42 (breaks 0x274f30 135 / 0x2a55a0 10);
// `union { long raw; struct { word index; short salt; }; }` in erase 43 (196 B, breaks 0x274f30 132) or update 15 (193
// B, movzx, breaks 0x274f30 120); inline/forceinline 2-param `erase`, forceinline handle-struct / template / pool-param
// `erase`, and single-helper two-lookup body all push `update` past `/Ob1` to 176 (64 B, break 0x274f30 / 0x2a55a0).
// M3 lane 7 r258 (fast screen with 0x274f30 and 0x2a55a0, both MATCH; control 47): the erase taking a `short` absolute
// index with the update `__forceinline` (so it still inlines) 43 (196 B, movzx at the call; 0x274f30 132), a `word`
// index with both helpers `__forceinline` 43 (the same); the update written out here with the erase deferred behind a
// NONE sentinel set in the flag arm 51 (jump-threaded, the product still shared; 0x2a55a0 10); the erase given
// `flag ? actor_index : NONE` inside the helper 47; the erase's lookup through actor_get (the unsigned byte-offset
// product 0x1e3240 uses) 47; the update's through actor_get 47. The product is still shared. Body unchanged.
// M3 lane 2 r183 (fast screen with 0x274f30 and 0x2a55a0, both MATCH; control 47): the dead copy and the update call
// moved into a file-local wrapper taking the index and the flag, always inlined 47 and plain `inline` 47; the volatile
// copy in a block of its own ahead of the update 47; the update's actor pointer read through a `const &` binding to a
// named lookup result 47, the erase's the same 47. The product is still shared. Body unchanged.
// M3 lane GB r57 (14 fast trials with 0x274f30, 0x2a55a0, 0x2a55f0, 0x272d90, 0x272e20, 0x290040 and 0x1e31b0 MATCH
// unless noted; control 47 at 192/192 B, +0x8): `switch (flag)` in update 31 (192 B, spurious `sub/dec`, breaks
// 0x274f30 110 / 0x2a55a0 10); `if (actor_index != NONE)` in update 22 (192 B, spurious `cmp -1`, breaks 0x274f30 161);
// both update and erase taking `long const &` with work struct (actor_index or iterator.actor_index) 47 each (break
// 0x274f30 145); value-handle struct with inline `update`/`erase` methods 47; local `0xffff` mask var in erase 47;
// double `& 0xffff` mask in erase or update 47 each; runtime `g_4f55f0->size` in erase 41 (194 B, breaks 0x274f30 142);
// `for` pre-call/step-call with work struct 47; `actor_index ^ (actor_index & 0xffff0000)` 47; `actor_index - (actor_index
// & 0xffff0000)` 60 (210 B, breaks 0x274f30 127); `bool const &flag` with work struct 47; split `0x7fff | 0x8000` mask in
// erase 47. Pass-A CSE still merges `imul` in every valid form. Body unchanged.
// @retail 0x274e70
void function_274e70(long ai_index, bool flag)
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
			actor_274f30_update(actor_index, flag);
		}
	}
}

/* the same for the actors of the units of an object list and of the units
   attached to them */
// @retail 0x274f30
void function_274f30(long list_index, bool flag)
{
	long reference_index;
	long object_index = object_list_get_first_inlined(list_index, &reference_index);
	while (object_index != NONE)
	{
		s_slot_object_view *unit = (s_slot_object_view *)function_badc0(object_index, 3);
		if (unit)
		{
			if (unit->actor_index != NONE)
				actor_274f30_update(unit->actor_index, flag);
			long child_index = unit->first_child_index;
			while (child_index != NONE)
			{
				s_slot_object_view *child = object_get(child_index);
				if (((1 << child->type) & 3) && child->actor_index != NONE)
					actor_274f30_update(child->actor_index, flag);
				child_index = child->next_object_index;
			}
		}
		object_index = function_x457076(&reference_index);
	}
}

void __stdcall function_202e90(long squad_index, short index, long flag);
void __stdcall function_203120(long squad_group_index, short index, long flag);

struct s_scenario_275cb0_view
{
	byte unknown000[0x240];
	long count;
};

// @retail 0x275cb0
void function_275cb0(long ai_index, short index)
{
	long squad_index = NONE;
	long squad_group_index = NONE;

	if (!(ai_index & 0xc0000000))
		squad_index = ai_index & 0xffff;
	else
		squad_group_index = ai_index & 0xffff;

	if (index >= 0 && index < ((s_scenario_275cb0_view *)g_4e0350)->count)
	{
		if (squad_index != NONE)
			function_202e90(squad_index, index, true);
		else if (squad_group_index != NONE)
			function_203120(squad_group_index, index, true);
	}
}

/* the scenario's squads and the entries their +0x36 index names (8 bytes
   each at +0x17c), a local view */
struct s_scenario_squad_273040
{
	byte unknown00[0x20];
	dword flags;
	byte unknown24[0x36 - 0x24];
	short entry_index;
	byte unknown38[0x74 - 0x38];
};

struct s_scenario_entry_273040
{
	long unknown0;
	long index;
};

struct s_scenario_273040_view
{
	byte unknown000[0x160];
	long squad_count;
	s_scenario_squad_273040 *squads;
	byte unknown168[0x17c - 0x168];
	s_scenario_entry_273040 *entries;
};

long __stdcall function_1e0160(long entry_index, long squad_index, long unit_index, bool flag);
void function_201df0(void);

/* puts a unit into a squad */
// @retail 0x273040
void function_273040(long unit_index, long squad_index)
{
	s_scenario_273040_view *scenario = (s_scenario_273040_view *)g_4e0350;

	if (g_4f55d0->active && unit_index != NONE && squad_index != NONE)
	{
		long index = squad_index & 0xffff;
		if (index >= 0 && index < scenario->squad_count)
		{
			s_scenario_squad_273040 *squad = &scenario->squads[index & 0xffff];
			if (squad->entry_index != NONE)
			{
				s_scenario_entry_273040 const *const &entry = &scenario->entries[squad->entry_index];
				long entry_index = entry->index;
				if (entry_index != NONE)
				{
					function_1e0160(entry_index, index, unit_index, (bool)((squad->flags >> 10) & 1));
					function_201df0();
				}
			}
		}
	}
}

/* puts the units of an object list into a squad */
// @retail 0x2730c0
void function_2730c0(long list_index, long squad_index)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		function_273040(object_index, squad_index);
		object_index = function_x457076(&reference_index);
	}
}

/* function_204d30 (squads.cpp), which retail inlines here */
static inline void squad_actor_iterator_new_inlined(s_squad_actor_iterator *iterator, long squad_index)
{
	if (g_4f55d0->active)
	{
		iterator->squad_index = squad_index;
		iterator->actor_index = NONE;
		if (squad_index == NONE)
			iterator->next_actor_index = g_4f55d0->unknown14;
		else
			iterator->next_actor_index = squad_get(squad_index)->first_actor_index;
	}
}

/* the team fields of the squads, actors and objects (local views) */
struct s_squad_275b60
{
	byte unknown00[0x76];
	byte team;
};

struct s_actor_275b60
{
	byte unknown000[7];
	bool flag007;
	byte unknown008[0x18 - 8];
	long unit_index;
	long field_1c;
	long next_actor_index;
	short team;
};

struct s_object_275b60
{
	byte unknown000[0x138];
	short team;
};

void swarm_set_team(long field_1c, short team);
void function_1c9a00(void);

/* sets the team of the squads an ai index names and of their actors */
// @retail 0x275b60
void function_275b60(long ai_index, short team)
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

			((s_squad_275b60 *)squad)->team = (byte)team;
			squad_actor_iterator_new_inlined(&field_10, iterator.squad_index);
			while ((actor = squad_actor_iterator_next_inlined(&field_10)) != NULL)
			{
				s_actor_275b60 *actor_view = (s_actor_275b60 *)actor_datum_get(field_10.actor_index);
				actor_view->team = team;
				if (actor_view->flag007)
				{
					swarm_set_team(actor_view->field_1c, team);
				}
				else if (actor_view->unit_index != NONE)
				{
					((s_object_275b60 *)object_header_get(actor_view->unit_index)->object)->team = team;
				}
			}
		}
		function_1c9a00();
	}
}

short ai_trigger_find_by_name(char const *name);
bool function_290e20(short trigger_index, long squad_index, long squad_group_index);

/* whether a named trigger holds for the squad or squad group an ai index names */
// @retail 0x275d10
bool function_275d10(char const *name, long ai_index)
{
	volatile bool result = false;
	long trigger_index = ai_trigger_find_by_name(name);

	if (trigger_index != NONE && ai_index != NONE)
	{
		if (ai_index_get_type(ai_index) == _ai_index_type_squad)
			return function_290e20((short)trigger_index, ai_index & 0xffff, NONE);
		else if (ai_index_get_type(ai_index) == _ai_index_type_squad_group)
			return function_290e20((short)trigger_index, NONE, ai_index & 0xffff);
	}
	return result;
}

/* counts the actors an ai index names (mode 0 and 1 pick a count of each
   squad, 2 their difference) and averages their vitality */
// @retail 0x273f30
long function_273f30(long ai_index, short mode, long *actor_count, real *average_vitality)
{
	long result = 0;
	long count = 0;
	real vitality = 0.0f;
	if ((short)(ai_index_get_type(ai_index) & 3) == _ai_index_type_actor || (short)(ai_index_get_type(ai_index) & 3) == _ai_index_type_starting_location)
	{
		long actor_index = function_272b70(ai_index);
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
				result += squad->count_a;
				break;
			case 1:
				result += squad->count_c;
				break;
			default:
				result += squad->count_a - squad->count_c < 0 ? 0 : squad->count_a - squad->count_c;
				break;
			}
			count += squad->actor_count;
			vitality += squad->actor_count * squad->value10;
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

void function_1df6c0(short team_a, short team_b, bool team_b_provokes, bool team_a_provokes,
	short incident_threshold, short incident_decay_ticks);

/* makes two teams allies; an alliance with the player team (1) breaks after
   five incidents and mends after a time that grows with the difficulty */
// @retail 0x2742f0
void function_2742f0(short team_a, short team_b)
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

			if (g_4e6948->state == 1)
				difficulty = g_4e6948->difficulty;
			else
				difficulty = 1;
			player_alliance = true;
			incident_threshold = 5;
			incident_decay_ticks = (short)ai_seconds_to_ticks_round(decay_seconds[(short)difficulty]);
		}
		function_1df6c0(team_a, team_b, player_alliance && team_a == ai_team, player_alliance && team_b == ai_team,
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
	byte flag0 : 1;
	byte unknown22_1 : 2;
	byte flag3 : 1;
	byte unknown22_4 : 1;
	byte flag5 : 1;
	byte flag6 : 1;
	byte unknown22_7 : 1;
	byte unknown23[0x28 - 0x23];
	real unknown28;
	real unknown2c;
	byte unknown30[0x40 - 0x30];
};

struct s_slot;
struct s_object;
point3f *function_b9dd0(long object_index, point3f *result);
s_object *function_badc0(long object_index, dword type_mask);
long function_1b8c80(long object_index);
long function_2116f0(long unit_index, long filter_range, long seat_type, long occupancy, s_object_seat *results, long maximum_count);
short actor_behavior_find_level(long owner_index, short type);
bool function_1a80e0(long index, short type, s_slot *data, short slot);
bool function_e68c0(long unit_index, long type);

real distance_sq3f(point3f const *a, point3f const *b); /* unknown_023540.cpp */

/* the unit definition's seats, as function_274400 reads them */
struct s_unit_definition_274400
{
	byte unknown000[0x1c8];
	long seat_count;
	s_unit_seat_definition *seats;
};

struct s_object_274400
{
	long definition_index;
};

/* the first seat of a vehicle flagged as the driver's (bit 2), NONE if none */
// @retail 0x274400
short function_274400(long vehicle_index)
{
	s_object_274400 *vehicle = (s_object_274400 *)((s_object_header_view *)g_4e0300->data)[vehicle_index & 0xffff].object;
	s_unit_definition_274400 *definition = (s_unit_definition_274400 *)g_4e3b44[vehicle->definition_index & 0xffff].bytes;
	short result = NONE;

	for (short seat_index = 0; seat_index < definition->seat_count; seat_index++)
	{
		s_unit_seat_definition *seat = &definition->seats[seat_index];
		if (TEST_FIELD_BIT(seat->flags.bit2))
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

PRIVATE __forceinline bool function_274a51(long arg_0, s_object_seat const *arg_1, s_unit_request *arg_2)
{
	arg_2->type = 0x1c;
	arg_2->type1c.object_index = arg_1->object_index;
	arg_2->type1c.seat_index = arg_1->seat_index;
	arg_2->type1c.unknowna = true;
	arg_2->type1c.unknownb = false;
	return function_e6900(arg_0, arg_2);
}

/* puts the actors an ai index names into the free seats of a vehicle (or
   makes them walk to them), nearest first, best seat first */
// score 32 (was 32): Frame 0x6ac and the 846-byte extent agree; iterator/candidate scheduling, leave-request registers and request/slot publication homes remain.
// Round 244: shared displacement dot 41; existing distance producer 278 (782 bytes);
// pointer-result for traversal 274, with shared dot 274; capacity-first admission 45,
// with traversal 278; existing request output/seat reference formals 41/41. All restored.
// Round 251: bounded candidate count/index byte-short, char-short, short-byte, short-char, byte-byte, byte-char, char-byte, char-char 188/90/182/269/78/190/190/148. Original short counters and body restored.
// Round 255: native complete candidate record, four construction lifetimes with aggregate assignment
// 204/204/204/204; library-copy counterparts 204/204/204/204 (861 bytes). All restored.
// Round 298: native selected-seat copies at selection/object lookup/after leave/winning
// update 125/124/80/168; library-copy counterparts 125/124/80/168. All restored;
// selected-seat retention does not recover the initial candidate schedule or request homes.
// Round 433: Complementary walk decision bool/byte/short/long at entry
// 230/230/234/233, at the selected seat 99/99/91/85. All restored;
// real decision polarity/lifetime does not recover the request registers or seat loads.
// Round 234: Actual request outcome byte/short/long/dword 41/70/68/68; complementary failure carriers
// 73/73/72/72. Original outcome and body restored; iterator scaling and request/seat scheduling remain.
// Round 450: scalar candidate transfer/final-publication increment/both 41/41/41;
// direct priority result alone/with transfer/with increment/both 42/42/42/42;
// shared seat-definition input 48. Scalar address copies exact-only; all original code restored.
// Round 454: Collection entry/mid-publication record receivers 153/153, each 153 with
// sorted candidate fields at every use; persistent collection cursor with derived short count
// 231/231, with original bounded short count 213/213. Comparator survives; original body restored.
// Round 252: Positive load decision byte/short/word/long at admission and selection 41/56/56/52/41/56/56/52.
// Original complete executable source restored; Iterator/candidate scaling, leave-request registers and seat
// loads across clearing remain.
// Round 267: Seeded while/for, condition-declared actor, for-declared actor: 41/274/41/274;
// the same four with collection-only iterator scope 41/274/41/274. Original traversal and iterator
// lifetime restored; handle/candidate scaling and late request/seat scheduling remain.
// Round 269: Actual winning-seat pointer, early/late initialization, score/receiver update order and
// nested/continue admission: eight forms 144 each, frame 0x6b0 versus 0x6ac. Original short
// winner ordinal, requests and complete body restored; iterator/candidate and seat-load schedules remain.
// Round 236: Complete cleared-slot family orders OEF/FOE/FEO/EFO, ordinary/chained flags:
// 41/41/34/34/34/34/34/34. Flag-first 34 is a seven-point form, restored alone; with seat-first fields,
// FOE/FEO ordinary/chained 32/32/32/32; interleaved clear/set phases 52/51. Kept the unchained
// flags then seat/object fields: plain 32 from 41, 846/846 bytes. Every original slot byte, memset, call and loop is retained.
// Round 491: native distance/actor/busy, busy/actor/distance, busy/distance/actor, actor/busy/distance,
// distance/busy/actor publications 56/253/253/254/253/253/253/253 (last three use a two-consumer actor
// index). Original publication and requests restored.
// Round 280: actor identifier used twice with scalar geometry/actor publication orders
// 55/56/55/253; collection-owned count counterparts 76/77/76/255. Original executable
// body restored; iterator scaling, request registers and seat loads across clearing remain.
// Round 282: complete actor-position values mutable/const 229/229; vehicle-position values
// 271/271; paired mutable/immutable/mixed values 307/307/307/307. All exact-only captures restored;
// original candidate/request body, frame 0x6ac and matched comparator retained.
// Round 236: Complete cleared-slot family orders OEF/FOE/FEO/EFO, ordinary/chained flags:
// 41/41/34/34/34/34/34/34. Flag-first 34 is a seven-point form, restored alone; with seat-first fields,
// FOE/FEO ordinary/chained 32/32/32/32; interleaved clear/set phases 52/51. Kept the unchained
// flags then seat/object fields: plain 32 from 41, 846/846 bytes. Every original slot byte, memset, call and loop is retained.
// Round 233: Native load parameter char/signed-char/byte/short/word/int/long/dword
// 32/32/32/74/74/32/32/32. Definition and sole shared declaration changed together; original bool
// contract, declaration and complete body restored. Iterator scaling, leave-selector registers and
// request publication remain.
// Round 336: shared collection ordinal long/dword/word/byte/signed-byte/const
// long/const-dword/const-short 32/32/32/49/49/32/32/32; actual leave-request
// conditional value long/dword/short/word/byte/signed-byte/const-long/const-short
// 32/32/69/69/42/42/32/69. Original complete body restored; candidate schedule,
// leave-request registers and request/slot publication homes remain.
// Round 243: scalar count/ordinal/selection lexical names, four individual and four paired/complete
// families, 32 each. Original names and entire executable body restored; candidate scaling,
// leave-request transport and request publication still differ at the matching frame and extent.
// Round 459: Native busy field byte/signed-char/short/word/long/dword/unsigned-bit/bool-bit with comparator controls
// 32/32/183/183/159/159/203/201. Original executable source restored.
// Round 350: Nested actor/capacity and ordered collection rejection gates 32/32/36/36; walk-first
// requests on those graphs 60/60/64/64. Iterator scaling, leave-selector and publication homes remain.
// Round 275: Load-request families T type, O object, S seat, F flags, ordered
// OSTF/OSFT/FTOS/FOST/SOTF/SOFT/TSOF/FSOT 32/34/34/34/31/33/32/34. Original helper and complete body restored.
// DL237: Whole-slot zero initialization with native extent chaining: memset/chained 34; value
// ordinary/chained 100/100; at-use aggregate ordinary/chained 197/197; omit already-zero bit
// stores with memset/value/aggregate 72/101/191. All restored; iterator/candidate and
// request/slot scheduling remain.
// Round 316: Selected-seat word-first invalidation / failed-request continue /
// both 34/32/34; later pure receiver alone/with invalidation/continue/both
// 42/44/42/44; all with chained identical extent stores 46.
// Original receiver, request continuation, invalidation and extent stores restored.
// P265: Existing request-producer submit-test success bool/byte/short/long, before fields
// 85/89/93/92; at submission 83/87/91/90. All exact-only result flags restored;
// original helper/body retained. Candidate scaling, leave selector and publication homes remain.
// DH285: Joint native array/geometric workspace lexical priorities, branch-owned then
// collection-owned displacement, eight compiled forms: 32/32/32/32/32/32/32/32. Original body restored;
// iterator/candidate schedule, leave-selector transport and request publication remain.
// Round 287: Native short-winner declaration/update order and inner-seat rejection,
// seven combinations then read-only candidate/actor/selection-seat views: 32/34/34/32/32/34/34/34. Original
// source restored; iterator scaling, leave-selector and request publication homes remain.
// DH291: Native mutable/read-only complete seat-flag inputs with nested/conditional/default-first/
// override priorities 39/40/52/121 in both sets. Original flags, score graph, request publication,
// frame 0x6ac and complete executable body restored; iterator/leave-request homes remain.
// DH293: Actual leave-request type shared by the leave call and load/walk choice,
// long/dword/int/short/word/byte/char/const-long 90/90/90/82/82/103/103/90.
// Original body restored; iterator scaling, leave registers and request/slot homes remain.
// DH296: Complete live sorted-candidate/actor/object receiver subsets 1-7
// 32/198/198/32/32/198/198; all with byte request outcome 198. Actor re-fetches
// grow to 898 bytes; original receivers and complete body restored at 846 bytes.
// Round 378: Native slot flag byte/bit view, combined/split clear-set, mask-result and
// byte-capture producers, then seat/object-interleaved publication: 32/32/52/51/32/32/51/41.
// Original actual slot type, bit-field stores and complete body restored; iterator/candidate,
// leave-selector and request/slot publication schedules remain.
// DH311: Single own-parameter first-consumer reads, direct ai/vehicle/range/load 32/32/32/32;
// entry pointer counterparts 170/237/32/32. All exact-only own-address/alias forms restored;
// iterator scaling, leave-request registers and request/slot publication homes remain.
// F350: Repeated sorted actor identity/unit/parent observations, seven
// subsets then all immutable: 103/88/32/124/103/88/124/124, all 846 bytes.
// Original per-use fields and complete body restored; iterator scaling,
// leave-selector and request/slot publication homes remain.
// DH313: Native/read-only iterator actor-index field pointer before/after initialization,
// at loop entry or candidate admission: 32 each. NOT kept: exact-only field aliases fail
// agreement. Original body restored; iterator/leave-request and request/slot homes remain.
// DH316: Genuine collection/selection pointer-receiver lexical identities, seven subsets
// then the complete iterator identity: eight 32s, 846/846 bytes. Original entire body
// restored; iterator scaling, leave-selector and request/slot publication homes remain.
// AC503: Native sorted-row pointer/count traversal, short/word/long/dword counters, mutable/read-only
// receivers 36/36/75/75/36/36/75/75. Original ordinal loop and complete body restored; iterator load, leave-selector
// and request/publication allocation remain. NOT kept: unmatched traversal/domain forms.
// M344: Winning-seat presence/absence produced by all original score improvements,
// bool/byte/short/long 147/147/143/147/147/147/147/151. NOT kept: unmatched selection
// flags grow the frame and body; original short winner, requests and complete body restored.
// P309: Existing request builder split from submission: void-pointer/pointer-result/void-reference/
// unit-result, forced/ordinary expansion, 72/72/72/32/72/72/72/32. Original helper and
// complete body restored; iterator/leave-selector/request homes remain; no exact builder split.
// DH320: Existing request producer returns canonical submission in byte/signed-char/char/
// short/word/int/long/dword domains: 77/77/77/77/77/77/77/77. Original bool helper
// and complete body restored; iterator/leave-selector/request homes remain.
// M355: Appended row pointer/reference, count release after actor/geometry/distance
// or at acquisition on the retained slot graph: 153/153/153/153/153/153/153/153.
// NOT kept: no exact append lifetime; retail increments after the busy query. Full body restored.
// M357: Complete actor/capacity admission at collection, positive then complementary bool/byte/short/long:
// 32/32/32/32/32/32/32/32. NOT kept: no exact producer/contract form; original complete body restored.
// DH323: Actual collection/sorted-candidate/selected-seat record lvalues, seven
// subsets 150/32/150/32/150/32/150; all four seat/candidate roles 150.
// NOT kept: no handle/scaling, leave-selector or publication-home recovery;
// comparator remains exact. Original pointers and complete body restored.
// DH325: Entry/no-seat completion and no-winner continuation, seven subsets,
// then split entry exits: 32/32/32/32/32/32/32/32. Original complete body restored;
// iterator acquisition, leave-selector and request/publication homes remain.
// DH327: Native sorted-array end bound, cached/per-use, equality/ordered and
// mutable/read-only candidate receivers: eight 150s, 848/846 bytes. Original
// traversal and complete body restored; iterator scaling, leave-selector and
// request/slot publication remain. NOT kept: all bounds regress and lengthen.
// DH329: Native inner seat cursor, short/word/long/dword ordinals, mutable/read-only
// rows 34/176/165/165/34/176/165/165. Original ordinal loop and complete body restored;
// NOT kept: no match or qualifying gain; iterator/leave-request/publication homes remain.
// DH337: Read-only returned-actor for ownership and displacement-output lifetimes:
// 276/276/276/276/276/276/276/276, frame 0x6b0 and 975 bytes. NOT kept: regressions;
// original iterator/body restored, iterator/leave-request/publication homes remain.
// DH341: Actual returned seat-count long/int/dword/unsigned-int/word/byte/char
// storage 171/171/171/171/187/207/180; immutable short at the producer 32.
// NOT kept: no iterator/request recovery; wider or narrower domains lengthen. Original body restored.
// DH344: Complete native scalar displacement mutable/immutable, with mutable/immutable
// squared components, then original vector with mutable/immutable squares:
// 32/32/32/32/32/32/32/32. NOT kept: no exact scalarization; iterator/leave-selector/request homes remain.
// Original complete executable source restored.
// DH346: Immutable native sorted-candidate/actor/seat pointer bindings, seven subsets,
// then all with immutable unit receiver: 32/32/32/32/32/32/32/32. Original body restored;
// iterator scaling, leave-selector transport and request/publication homes remain.
// DH352: Complete parent/seat departure predicate in bool/byte/char/short/word/int/long/dword
// storage: eight at 32. NOT kept: no exact predicate-owner form. Original guard,
// leave/load/walk requests and body restored; iterator and publication homes remain.
// N386: Actual best-score storage before sort/iterator/seat discovery/entry, original-site zeros;
// zero before candidate/actor, row-entry declaration and double score: 32/32/32/32/32/32/32/285.
// NOT kept: no equality or gain; original score storage, strict selection and full body restored.
// DH360: Busy-query presence/absence truth at its original publication, bool/byte/short/long,
// eight at 32; constrained 600s search, 53 proposals, best 32. NOT kept: no exact result;
// original direct busy store, iterator, geometry, requests, slot publication and full body restored.
// DH364: Actual candidate actor-handle/truth metadata int with bool/byte/signed-char,
// dword with bool/byte/signed-char, unsigned-int with bool/byte: eight at 32.
// NOT kept: no native handle-before-scaling or request-home recovery; original
// 12-byte record, exact comparator and complete body restored.
// DH368: Standard scalar transfers at iterator-handle/load-request/enter-slot fields,
// seven subsets then backward transfers: 227/105/96/243/241/124/263/305. NOT kept: all regress
// and lengthen; original stores, existing helper, memset and complete body restored.
// DH370: Actual inner seat-validity, suitability-call and strict-score improvement
// producers, subsets 1/2/4/3/5/6/7 then all complementary: eight at 32.
// NOT kept: no exact selection-result form; original full body and helper restored.
// Iterator scaling, leave-selector and request/publication schedules remain.
// T58: Candidate-count zero after unit/position/seat/positive admission, local then entry declarations:
// 36/45/46/53/36/45/46/53. NOT kept: no eligible match or gain; complete original source restored.
// Iterator/candidate scheduling, leave-selector and request/slot publication homes remain.
// T60: Actual actor pointer/reference and request pointer/reference at the existing
// producer, forced/ordinary expansion on the retained slot graph: eight at 81/846.
// NOT kept: regressions; original unit-value producer, slot publication and entire
// body restored. Iterator/leave-selector/request homes remain.
// Y606: Two-consumer unit handle ends at the first leave call, preserving the later
// load-request field reload; long/dword/int/const-long before/after selected-seat
// receiver: eight at 32. NOT kept: no exact mixed observation graph. Body restored.
// F396: Winning unit/object/seat field storage borrowed at all marked-body uses, seven subsets then immutable bindings: 32/32/32/32/32/32/32/32.
// NOT kept: no byte equality; iterator scaling, leave-selector and request/slot publication homes remain. Original complete body and helpers restored.
// DH379: Actual iterator/request/slot declarations before entry admission, seven
// subsets then both native arrays too: eight at 32. NOT kept: no exact storage
// boundary or iterator/request recovery; original complete body restored.
// DH383: Existing load-request scalar seat inputs, object/seat/both/reversed, immutable complete pairs
// and after-type pairs: eight at 32. NOT kept: no exact one-use acquisition form; all 66 calibrated
// matches survive. Original helper, inputs, request publication and complete body restored; iterator and
// leave/request schedules remain.
// DH385: Entry-owned actual candidate/seat/winner ordinal declarations, seven subsets
// and all with the best-score declaration: 32/32/32/32/32/32/32/32. NOT kept: no exact
// storage shape; original initialization sites, loop scopes, helper and complete body restored.
// T76: Departure parent/attached-seat field references, mutable/read-only
// single and paired bindings, then paired field pointers: eight at 32.
// NOT kept: no exact field-storage form; original observations and body restored.
// Iterator scaling, leave-selector and request/slot publication homes remain.
// P442: Complete direct-lvalue seat-priority leaf producers, eight branch orientations:
// 33/113/108/113/32/113/108/113. NOT kept: no exact iterator/request-home repair; original
// priority, flag observations, selection, requests and complete body restored.
// P463: Caller-owned submit-test success bool/byte/short/long 29/29/29/29;
// submit-test failure counterparts 73/73/73/73 reduced (control/full 32).
// NOT kept: test-set results lack equality; success repairs candidate-handle
// scheduling only, leaving departure/request/slot homes. Original full body restored.
// P479: Standard actor/capacity/iterator/positive-seat/strict-score/busy/winner/departure
// predicate producers 253/230/249/215/175/201/197/175. NOT kept: all regress and grow
// beyond 846 bytes; original iterator, geometry, requests, memset and full body restored.
// Native handle-before-scaling, departure selector and request/slot homes remain.
// P486: Standard candidate squared-norm ranges, explicit operators, displacement
// forward/backward ranges and paired graphs: 249/217/249/236/369/215/228/351. NOT kept:
// no native iterator/leave/request recovery; original geometry, helper and body restored.
// T108: Ordinary inline metadata at existing iterator-new/iterator-next/seat-scan/slot-submit providers, four isolated, three pairs and all:
// 32/181/32/32/32/181/181/181. NOT kept: no qualifying native-shape gain or equality; original complete source
// and every provider declaration restored. Native frame and first storage/scheduling gap remain.
// P509: Contiguous native flag-writer orders 3056/0365/3065/5603/6503/5630/6530/3560:
// 32/32/32/32/32/32/32/32. NOT kept: no iterator/leave/request-home equality;
// original flag stores and full body restored at the native frame and length.
// P523: Actual handle full-width long/int/dword/unsigned-int bitfields 32/32/32/32;
// busy full-byte byte/signed-char/char/bool fields 29/29/29/29. The 29 forms recover
// handle-before-scaling (first +0x255), but NOT kept: three-count gain and no equality.
// Original 12-byte row, comparator, requests, slot stores and complete body restored.
// P570: Twice-consumed iterator handle at walk entry or after ownership admission, before
// capacity admission, long/dword/const-long/const-dword: 32/32/32/32/32/32/32/32.
// NOT kept: no handle-before-scaling, departure-selector or request/slot-home recovery;
// original observations, publication, requests and complete body restored.
// P587: Eight independent original iterator-workspace identities with all original
// receiver names and publication scopes: eight 32 at native 846-byte extent.
// NOT kept: no handle-before-scaling or leave/request/slot-home repair; full body restored.
// b13E (11-17) walk against retail, fast build on r846: logic agrees (every difference is scheduling or register
// choice). Three spots remain, and two cancel in the byte count (ours leaves out retail's `mov ecx, eax` 0x274cc7 and
// adds `mov eax, esi`, so 846 = 846 hides it): the append's `mov ecx,[esp+0x94]` 0x274aef sits before the movsx in
// retail; retail computes the leave type in eax (0x274cb5-0x274cc7, `push ecx` after the setne, no other caller of
// 0xe68c0 has that shape); the slot stores run seat 0x274d2c, vehicle 0x274d38, flags 0x274d41 with ax for the seat.
// New: writing function_274a51's body out at the call with candidate_actor->unit_index passed directly gives retail's
// append order (only the leave block, the unit load at 0x274ce0 after the seat reads, and the seat register ax remain)
// but scores 72 (68 with the slot seat, vehicle, flags order; 67 vehicle, seat, flags): a 2-byte shift moves every
// branch target. With the unit in a local before or after the type store it is 41/44 and the append order returns.
// Not kept: no match, and Kirk undoes a written-out helper. Also 32 each: 0x1d + (load ? 1 : 0), (load != 0) + 0x1d,
// 0x1d + !!load, a forced-inline leave wrapper (same bytes as the plain call).
// Read the stored row identity for the busy query, as indexed fields or a row reference.
// Original/branch-local walking slot/branch-local load request/both scopes:
// 32/199/190/190 and 150/213/207/207. NOT kept: the indexed form ties with the original
// scopes, and every other form regresses. Handle-before-scaling and request register placement remain.
// Published handle for busy query, indexed/row reference/row pointer 32/150/150;
// explicit busy outcomes 32/150/150; nested admission indexed/reference 32/150.
// NOT kept: ties or regressions. Iterator-handle acquisition, leave selector
// and request/slot publication still differ.
// Round 462 full busy byte backed by short/word/long/dword bitfields 29/29/29/29,
// with named query level 32/32/32/32. NOT kept: three-point gain. The unsigned
// variants also regress the comparator. Short-backed byte with seat/vehicle first 38,
// clear and set around seat/vehicle 48, default departure type 59, branch-assigned type 44.
// The original busy field, requests and slot stores are retained.
// DH391: Combined flag mask with all six flag/seat/vehicle store orders, 32/34/51/41/52/41;
// split clear/set around seat and vehicle stores 51/52. NOT kept: tie or regression.
// DH393: Departure gates split after parent, after attachment or into three tests 32/32/32.
// Shared parent alone/with split gates 32/32. Selected seat bound after departure 93.
// Full-byte busy field with nested gates/shared parent 29/29, first +0x255 at 846 bytes.
// NOT kept: three-point prefix gain only. Departure type registers and request/slot stores remain.
// DH397: Separate short append ordinal using indexed mutable/const, row reference/pointer, with original observations and one shared iterator handle 32/32/150/150/32/32/150/150.
// NOT kept: The indexed forms tie; row aliases move the first difference earlier and regress, with the 846-byte extent intact. The iterator handle, departure selector and request/slot schedules remain. The original body is restored.
// AO r5 (fast with the four callers and every callee, all MATCH): the leave request as two calls in an if/else 82 (855 B);
// the candidate's unit index in a named local for the object lookup, the leave and the load request 88; the load helper
// taking the actor and reading its unit at the request 81 (844 B: the unit load moves after the seat reads as retail, but
// the append's distance products reorder); the count stepped in the busy store's index 32; the unit looked up before the
// seat pointer 42; the slot's seat and vehicle stored ahead of the flags, either order, 41/41; `success` initialised false
// 32. NOT kept: no gain.
// GB27 (fast with 0x274a10, 0x274da0, 0x274470, 4 callers and 11 callees, all MATCH; control 32, 40 trials): matched
// peer 0x274470's slot order (seat, extents, vehicle, flags) or shared init helper (preserving 0x274470 MATCH) 41
// (38 with byte busy:8; matches all 15 interleaved instructions after rep stosd, only hoisting seat->seat_index into
// dx above rep stosd); veh/ext/seat/flags and ext/seat/veh/flags 41/41; flags/seat/ext/veh and flags/ext/seat/veh
// 32/32; flags/veh/ext/seat 34; flags split around seat/vehicle (5 forms) 51-63; shared submit helper 55; word slot
// bitfields 47 (0x274470 lost); function_274a51 3-arg and 4-arg scalar param reorders and ordinary inline all 32 (29
// with byte busy:8); request local inside function_274a51 190; inlined request + 0x274470 slot order 68 (fixes +0x9f
// append, 2 B shorter without the leave-call mov ecx,eax; 0xe68c0 is contributor-owned). Restored.
// GB34 (fast with 0x274a10, 0x274da0, 0x274470, 4 callers and 11 callees all MATCH; control 32, 26 fresh trials):
// direct inline request (matching 0x11b0c0/0x274da0, no function_274a51) + 0x274470 slot order 68 (846/846 B, al=36,
// mk=12; fixes +0x9f append and all 160 opening insns verbatim; main slot order 72 al=30 mk=20; seat/veh/flags/ext
// 68; veh/seat/flags/ext 67; local seat/veh vars 68; unit before seat 78; request.type after seat fields 68); on inline
// request + 0x274470 slot order: negated ternary `!load ? 0x1d : 0x1e` 68 (on main 32), `(load != 0) ? 0x1e : 0x1d` 68,
// `long leave_type` local 68, `0x1d + (load ? 1 : 0)` 68, `0x1d + (long)load` 75 (on main 76), `if`/`if-else` leave_type
// 80/82, unit local before leave 68, staged obj/si/u before request.type 41 (al=36, mk=13), 4-arg helper + 0x274470
// slot order (u/v/s/r, r/u/v/s, r/s/v/u, u/s/v/r) 41 each (al=36, mk=13), staged seat/actor helper 50, scoped request
// / slot / both 193/200/193 (al=33, mk=10, frame changes). Body unchanged.
// M3 lane 7 r243 (fast with 0x274a10, 0x274da0, 0x274470, all MATCH; control 32): the leave type as `0x1e - !load` 70
// (848 B); as a `long exit_type` named at the top of the chosen-seat block 32 (same code); the slot cleared by value
// initialisation in place of memset 100 (867 B); the unit's parent index in a named local for its two tests 32 (same
// code); the slot's two far limits set by one chained assignment 34. Retail computes the leave type in eax ahead of the
// unit push (its load in bl), ours pushes first and builds the type in ecx: the argument order, not the type's spelling.
// M3 lane 16 r205 (reduced-image screen with 0x274a10, 0x274da0, 0x274470 and the four callers, all MATCH; control 32): the unit
// lookup declared ahead of the zero count 36 (first +0x28); the busy query taking the stored row's actor index 32; the
// actor pointer declared in the `while` condition 32; the seat count initialised at its declaration 32; the load flag
// copied into a bool at the top of the chosen-seat block for both tests 32 (all four the same code). A forced-ranking
// search: the best single decision (the append's index temporary in EDX) gives 31 and moves the first difference to
// +0xa6, so several decisions remain.
// M3 lane 1 r185 (h2m fast with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32). A forced-ranking search on main
// (40 decisions): the best is the append's index temporary in ESI, 29 (first difference +0x254), then EDX/EDI 31; no
// single decision matches. Retail's matched 0xa30b0 pushes the unit before building a ternary type for the same callee,
// so the leave block's order here is particular to this function. Forms: the iterator's actor index read once into a
// named local for the append and the busy query 32 (same code); the vector declared at the top of the actor loop 32
// (same code); the unit lookup above the zero count 36 (r205's form again); the iterator set up ahead of the seat-count
// test 52; the leave type in a local set to 0x1d and raised to 0x1e by `if (load)` 59 (850 B).
// M3 lane 4 r278 (fast screen with 0x274a10, 0x274da0, 0x274470 and the four callers, all MATCH; control 32). Allocator
// reading: the append's scaled index (priority 168) takes ESI first; the sign-extended count feeding it (84) then takes
// ECX as the first free register, where retail's takes ESI (a forced decision giving it ESI 29, EDX 31; the
// iterator's actor-index load, coloured later at 56, wants ECX). Forms: the request and the slot declared in the
// chosen-seat block 190 (the frame changes); the best seat index declared ahead of the best score 32 (same code); the
// parent compared seat-first 33; the squared distance through dot3f 32 (same code); the slot's flag pairs set by
// chained assignments 32 (same code).
// M3 lane 16 r209: HELD (needs the owners' OK), a match with nothing lost in a full check, held as a patch. Four changes
// together: (1) 0xe68c0 takes (unit_index, type) at its definition, every declaration and every call (89 sites; the
// contributor bodies among them are 0xe68c0 itself, 0xd0c10, 0xcc590 and 0x204010); it and every matched caller keep
// their bytes in both orders, and retail's leave block here computes the type ahead of the unit push, which only this
// order gives; (2) the load request written in place and the one-caller helper dropped, with the request declared in the
// load arm (or in the chosen-seat block: same code); (3) the slot filled as the matched 0x274470 does (seat, extents,
// vehicle, flags); (4) the slot and the iterator as one aggregate at the outer block, also as 0x274470. Ablation on the
// reorder: (1) alone with the helper 55; (1) and (2) 31 with the request at the top; with (3) 7 (seat, vehicle, flags,
// extents 7; seat, vehicle, extents, flags 7; vehicle first 11); with (4) and the request at the top 7; the request local
// to the helper 199 (three forms). The request's load of the unit moves above its stores only when the request's block
// opens after the actor pointer is formed, and then the frame keeps 0x6ac only with the iterator in the aggregate.
// Without (1), fast screens (0x274a10, 0x274da0, 0x274470 all MATCH): (2)+(3)+(4) 65; on it the leave through an inline
// (unit, type) wrapper 65, the type bound by const reference 79, named 65, if/else 79, `load != false` named 65. On (2)
// alone (72): leave type by if/else into a long local 74, else first 74, declared at the block top 74, raised or lowered
// from a default 77, through a two-return inline function 74 (47 with the helper kept), int/dword/unsigned/enum 74,
// char/byte 70, short or word 34 (the leave block is then retail's but for movsx in place of mov), the argument cast to
// short 34, wrappers in both parameter orders 74, the unit index named 74; slot orders 68 to 73; request and slot in inner
// scopes 191 to 198, with the iterator declared at the top 194. The helper with scalar parameters in three orders 32 each.
// M3 lane 1 r189 (fast screen with 0x274a10, 0x274da0, 0x274470 and the four callers, all MATCH; control 32): the count
// stepped in the append's last store (`candidates[candidate_count++].busy = ...`) 32 (same code); the unit's three fields
// read through object_get at each use, no unit local 32 (same code); the candidate's unit index named once for its four
// uses in place of the actor pointer 150 (830 B); the unit looked up before the chosen seat is named 42; the slot's two
// far limits set before its seat and vehicle 32 (same code). Body unchanged; the match still needs the held callee order.
// M3 lane 13 r180 (fast screen; control 32): the load flag read through a `bool const &` for both tests 32 (same
// code); the leave type from a two-entry constant table indexed by the flag 81; the load request filled in place
// without the helper, the request still at the outer scope 72 (first +0x11); the unit pointer const 32; the leave
// test split into two nested ifs 32. Body unchanged; the match still needs the held callee order.
// M3 lane GA r53 (14 fast trials with 0x274a10/0x274da0/0x274470 MATCH; control 32 at 846/846 B; body unchanged): on
// main's 32-base, the {slot, iterator} aggregate alone 32, + 0x274470 slot order 41, 0x274da0-style do/while iterator
// 32; on r209's clean {slot, iterator} + inline-request + peer-slot 65-base (without touching contributor 0xe68c0),
// hoisted long exit_type / early continue / 0x1d+(load?1:0) / (load!=false)+0x1d / do/while iterator / indexed
// candidates[candidate_index] 65 each, swapped !load arm 72, request inside the aggregate 72, exit_type++ 77, and
// short exit_type 18 (847/846 B, al=3, mk=4: only dl/bl and movsx ecx,ax vs mov ecx,eax; not kept: width cast without
// match). Still BLOCKED-BY contributor 0xe68c0's held parameter order.
// M3 lane 15 r172 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32): the append's test split
// into nested ifs 32 (same code); the count bound written as 64 33 (first +0x9d); the candidates array declared ahead
// of the seats 32; the position declared after both arrays 32; qsort's element size as `sizeof(candidates[0])` 32.
// Body unchanged; the match still needs the held callee order.
// M3 lane GB r52 (23 compiled untried fast trials across 2 batches with 0x274a10, 0x274da0, 0x274470 and the four
// callers, all 7 matched peers MATCH; control 32 at 846/846 B, +0x9f; body unchanged): on main's 32-base, `unknownb`
// before `unknowna` in `function_274a51` 34, literal `64` in both bounds + `sizeof(candidates[0])` 33 (+0x9d), z-y-x
// scalar distance 36 (+0x84), reordered leave parent clauses 37, `seat_index` before `object_index` 38, `!load` arm
// first 60 (+0x11), `best_score`/`best_seat_index` ahead of `candidate` 34. On r209's `{slot, iterator}` + inline
// request + `0x274470` slot order 65-base (without touching contributor 0xe68c0): 2-use `candidate_unit`, inline
// `leave_unit_274a50` helper, `0x1d + !!load`, `0x1d + (load != 0)`, `0x1d - -(load ? 1 : 0)`, `delta` local /
// hoisted `delta` / `exit_code += load ? 1 : 0` 65 each (al=33, mk=9: MSVC folds every additive `0x1d + ...` directly
// into `ecx` after `push ecx` under `(type, unit_index)` order); `0x1d + (load == true)` 64; 3-use `candidate_unit`
// 75; `0x1d + (int)load` 75; reversed `{iterator, slot}` 199 (856 B); non-commutative `0x1e - (!load ? 1 : 0)` /
// `0x1e - (load == false)` 19 (848/846 B, 222/222 insns, al=3, mk=3: recovers retail's `mov bl; xor eax, eax; test
// bl, bl; push ecx`, leaving only `sete`/`mov ecx,0x1e; sub` vs `setne`/`add eax,0x1d; mov ecx,eax`; without the
// aggregate 26 at 848 B, al=7, mk=7; NOT kept: non-retail arithmetic +2 B and forbidden aggregate without match).
// Still blocked by contributor 0xe68c0's held `(unit_index, type)` parameter order.
// M3 lane 7 r258 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32, aligned 31): on main's body
// the leave type as `0x1d + load` 76 (first +0x11); the seat score as one if/else-if chain with the 0.1 arm ahead of
// the 1.0 default 33; the two seat clears as one chained assignment 34; the best seat index declared ahead of the best score
// 32 (same code); the seat loop indexing the array at each use, no seat pointer, 40. Body unchanged; the match
// still needs the held callee order.
// M3 lane 2 r183 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32): the append's test
// inverted into `continue` (the vector declared at the loop top) 32 (same code); the actor loop as a `for` whose
// header calls the iterator twice 276 (975 B: the first call is duplicated); the count declared after the iterator
// is set up 54 (first +0x25); the squared distance named before its store 32 (same code); the count bound tested
// ahead of the unit test 36 (first +0x91). Body unchanged; the match still needs the held callee order.
// M3 lane GB r57 (14 fast trials with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32 at 846/846 B, +0x9f): on
// main's 32-base, `long idx = candidate_count` in append 32 (same code); `s_object_seat *best_seat` pointer 142;
// pointer-based candidate loop 150 (848 B); pointer-based seat loop 274 (929 B); `s_vehicle_enter_slot *s = &slot` 52;
// `veh_id`/`seat_id` locals before leave 32 (same code). On r209's `{slot, iterator}` + inline request + `0x274470` slot
// order 65-base (without touching contributor 0xe68c0): `short`/`word` `flag_add = load ? 1 : 0` with `0x1d + flag_add`
// 22/22 (847 B, `movsx`/`movzx ecx, ax`); `byte flag_add` 70; `long type` + `long u` locals 65; `enum` local 65;
// `0x1d + (-(long)(load != false) & 1)` 74 (849 B); `(word)(load ? 0x1e : 0x1d)` 18 (847 B, `dl`/`bl` + `movzx ecx, ax`,
// NOT kept: width cast + aggregate without match); re-reading `actor_datum_get` at leave 111 (868 B). Still blocked by
// contributor 0xe68c0's held `(unit_index, type)` parameter order. Body unchanged.
// M3 lane 11 r202 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32): the unit lookup and the leave
// call in a block of their own 32; that with `success` declared first 32; `success` declared ahead of the seat and the
// unit 32; the unit bound as a `const &` to the looked-up object 32 (the same code each); the chosen seat indexed at
// each use, no seat local, 159 (879 B). Body unchanged; the match still needs the held callee order.
// Completing the busy key or distance after collection 371/399. Filling both keys from stored handles
// in one pass 434, separate distance-first or behavior-first passes 530/529. A cursor over the deferred
// busy key or both keys 391/459. Behavior before distance in the joint pass 438. Zero weight for an
// unavailable seat at the common best-seat comparison 181. Retail completes both keys before advancing
// the actor iterator and loads its handle before scaling the row index.
// With an inclusive last candidate, claiming or committing a short index scored 180/179. Testing the next
// index before admission scored 240. Converting the last index to a count after claiming or committing scored
// 106/105. The full-width claim, commit and prospective-index forms scored 255/245/249. The short forms
// at 846 bytes first differ at +0x28, before retail loads the iterator handle at +0x9f.
// M3 lane 13 r194 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32; body unchanged). Forms
// on the append block: the appended row through a pointer local for its three stores 150; the iterator's actor
// index read into a local at the top of the loop body 32 (same code); the vector formed ahead of the actor-index
// store 46; the row pointer taken with the count stepped in the same expression 153; the pointer-local form with
// the actor index in a local for the store and the busy query 150. First difference unchanged: retail loads the
// iterator's actor index into ECX ahead of the count's sign extension. BLOCKED-BY 0xe68c0 (the callee's parameter
// order, as noted above).
// M3 lane GB r65 (16 untried compiled fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0,
// 0x1b8c80, 0x2116f0 and 0xc8200, all MATCH; control 32 at 846/846 B, +0x9f; body unchanged): on main's 32-base,
// `{slot, iterator}` aggregate + kept `function_274a51` + scoped `request` inside `if (load)` 41 (846 B),
// `function_274a51` taking `s_object_seat` by value 81 (853 B), `candidate_count` declared inside `if (seat_count > 0)`
// 53 (846 B, +0x25), `0x1e - (!load ? 1 : 0)` 70 (848 B), `(word)(load ? 0x1e : 0x1d)` 69 (847 B), `long candidate_index`
// 75 (846 B), `long seat_index` 165 (860 B). On r209's `{slot, iterator}` + inline request + 0x274470 slot order 65-base
// (without touching contributor 0xe68c0): `long flag = load != false; flag + 0x1d` 65, `long flag = load ? 1 : 0; flag +
// 0x1d` 65, branch-set `flag` + `0x1d` 72, `(load ? 1 : 0) + 0x1d` 65, `(long)(load ? (short)1 : (short)0) + 0x1d` and
// `(long)(word)(load ? 1 : 0) + 0x1d` 22/22 (847 B), `long exit_type = (short)/(word)(load ? 0x1e : 0x1d)` (also with
// staged `u`) 18/18/18 (847/846 B, 222/222 insns, al 4, mk 2: only `movsx`/`movzx ecx, ax` vs `mov ecx, eax` and
// `dl`/`bl`; NOT kept: width cast + aggregate without match). Still BLOCKED-BY contributor 0xe68c0's held order.
// M3 lane 6 r289 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32): the busy query reading the
// appended row's actor index back 32 (same code); the iterator and the actor pointer declared with the outer block's
// locals 32; the vector formed ahead of the actor-index store 46 (as before); the vector declared beside the position 32;
// the candidate's unit index named once from the lookup and used at its four uses 150 (830 B). Body unchanged; the
// match still needs the held callee order.
// M3 lane 1 r209 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32): the load parameter
// declared `bool const` 32; the sorted candidate and its actor as const pointers 32; the chosen seat's unit view const
// 32; the busy flag as `!(... == NONE)` 32; the outer guard split into two nested ifs 32 (all five the same code).
// Allocator reading unchanged: in the append block the count's sign extension (84) takes ECX ahead of the iterator's
// actor-index load (56), retail's takes ESI. Body unchanged; the match still needs the held callee order.
// M3 lane GB r70 (12 untried fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80,
// 0x2116f0 and 0xc8200, all MATCH; control 32 at 846/846 B, +0x9f, al=32, mk=17; body unchanged): scoping `request`
// inside `if (load)` without the `{slot, iterator}` aggregate (outer `slot`+`iterator`, inner `slot`+`iterator`, or
// main's scopes) overlays `request` onto `iterator` (`fr=0x68c`, 193/193/193, `ms=13`); eliminating `bool success` by
// duplicating seat clears in both arms 97 (862 B) on main and 91 (860 B) on r209's 65-base; on r209's 65-base, shared
// 2-use `long`/`short` `exit_type` or `load_flag` across leave and `if (load)` 89/87/93 (846 B), split `if (load)`
// leave calls 58 (853 B, `mk=11`); on main's 32-base, indexed `candidates[candidate_index]`, 2-use `candidate_unit` for
// `object_get` + leave, and `best_score < score` + prefix `++` all 32 (same code). Still BLOCKED-BY contributor
// 0xe68c0's held parameter order.
// M3 lane GB r72 (12 untried fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80,
// 0x2116f0 and 0xc8200, all MATCH; control 32 at 846/846 B, +0x9f, al=32, mk=17; body unchanged): on main's 32-base,
// wrapping `qsort` + candidate loop under `if (candidate_count > 0)` 173 (862 B), guarding only the candidate loop 32
// (same code), reversed `vector3d_from_points3d(&position, &actor->position, &vector)` 176 (862 B), direct ternary
// priority chain on `seat->definition->flags` 33 (846 B), `!(score <= best_score)` 106 (854 B), `k*k + j*j + i*i` squared
// distance 44 (846 B). On r209's `{slot, iterator}` + inline request + `0x274470` slot order 65-base (without touching
// contributor `0xe68c0`): `0x1d ^ (load ? 3 : 0)` 65, `0x1d - (load ? -1 : 0)` 71 (846 B, al 9, mk 8: `neg/sbb/sub`
// 1 B shorter), `(load & 1) + 0x1d` 73, `(load != false) ? 0x1e : 0x1d` 65, `leave_type = 0x1e; if (!load) = 0x1d` 77,
// outer-scope `request` 68. Still BLOCKED-BY contributor 0xe68c0's held parameter order.
// M3 lane 11 r211 (H2M_FAST with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x2116f0 and 0xc8200, all
// MATCH; control 32). On main: the leave type as a named short local 69 (847 B), as a word 69; that with the request
// written at the call as 0x274da0 writes its own (no function_274a51) 38 (846 B); that with the slot stores seat,
// vehicle, flags (retail's order) 25 (847 B: the append and slot blocks are then retail's; left the leave type's movsx,
// the load flag in DL for BL, and the unit load after the request stores; under the bar and match-only); with a long
// leave type 68; with `request` in the `if (load)` arm 197 (frame 0x68c), the same with a long type 193, with `slot` in
// the else arm too 197, `request` in the best-seat block 197, `slot` there 198, both 197. Frame reading: `request` is
// live from its outer block, so it interferes with the iterator; any inner scope lets the 48-byte iterator join its
// 32-byte slot. HELD (needs the owner's OK), as a patch: with 0xe68c0 taking (unit_index, type), as retail's setup
// here implies (the type computed in EAX before the unit's push, then `mov ecx, eax`), changed at every call, the
// order alone 55, with the slot order 63 (848 B), with the written-out request 31, with both 7 at 846 B (0xe68c0 and
// its 39 matched callers MATCH; the load flag then takes BL as retail). Left on that lead: the unit load and the
// request address still follow the request stores. On it, `request` in the `if (load)` arm 196 (retail's load order,
// frame 0x68c), that with the iterator declared among the outer locals 196, the seat and unit reads staged in locals
// ahead of the stores 63, the unit read into a local between the stores 62 (848 B).
// On the held lead, the candidate's unit re-fetched through a fresh actor lookup at the 0xe6900 call 109 (871 B), so
// the actor pointer held across both calls is retail's.
// M3 lane 4 r312 (fast screen with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x2116f0 and 0xc8200, all
// MATCH; control 32 at 846/846 B, aligned 31). On main: the slot stores seat, vehicle, flags 41 (that arm's stores then
// run in retail's order, but the seat's index is read ahead of the clear and the arm's temporaries trade AX/CX/DX); the
// slot's vehicle, seat, flags 41; seat, vehicle, both floats, flags 41; the appended actor index in a two-use local 32
// (same code); the append through a candidate pointer 150 (first difference at +0x7b); that local with retail's slot
// order 41. All match-only and none lower; still BLOCKED-BY contributor 0xe68c0's parameter order (the leave type is
// computed ahead of the unit's push only when the unit is declared first).
// M3 lane 1 r215 (fast screen with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x2116f0 and 0xc8200, all
// MATCH; control 32). The displacement computed ahead of the actor-index store 46; the append index in a three-use
// `long index` local 32, the count's increment folded into the last store's subscript 32 (same code each); the two
// float bounds in one chained assignment 34; `success` initialised false at its declaration 32 (same code). Still
// BLOCKED-BY contributor 0xe68c0's parameter order. Body unchanged.
// M3 lane GC r16 (11 compiled untried fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0,
// 0x1b8c80, 0x2116f0 and 0xc8200 all MATCH each run; control 32 at 846/846 B, al=21, mk=9; body unchanged): on main's
// 32-base, `function_274a51` taking references (`const &`, `&`), staging `seat` fields into locals before `type`, writing
// `seat` fields before `type`, and slot flag order `flag3/flag0/flag6/flag5` all 32 (same code); inline `z, y, x` vector
// sub + squared distance 36 (846 B, +0x84); `function_274a51` taking `s_actor_datum const *` + `0x274470` slot order 77
// (846 B, mk=8). On r209's `{slot, iterator}` + inline request + `0x274470` slot order 65-base (without touching
// contributor `0xe68c0`): inline `leave_type_274a50(load)` helper 65 (mk=5), embedded assignment `(leave_type = ...)` 65
// (mk=5), `(load ? 2 : 1) + 0x1c` 64 (mk=5), `(load ? 0x1f : 0x1e) - 1` 64 (mk=5), `(((dword)(load != false)) & 1) + 0x1d`
// 45 (847 B, al=22, mk=4). Still BLOCKED-BY contributor 0xe68c0's held parameter order. Body unchanged.
// M3 lane 5 r299 (fast with 0x274a10, 0x274da0, 0x274470, 0xe68c0 and 0xe6900 MATCH; control 32). Lane 11 r211's held
// lead re-measured on today's tree 7 (846 B; left: the unit load and the request address follow the five request
// stores); on it `request` declared in the seat-count block 7 (same code), and with `request` in the `if (load)` arm the
// iterator joins its slot (frame 0x68c) wherever the iterator is declared, since a local declared in an inner block is
// live only from that block. On main: `request` declared in the seat-count block 32, `slot` there 32, both 32 (same
// code each). Body unchanged; still BLOCKED-BY contributor 0xe68c0's parameter order.
// M3 lane 7 r279 (fast with 0x274a10, 0x274da0, 0x274470, 0xe68c0 and 0xe6900 MATCH; control 32). Lane 16 r209's form
// still matches on today's tree: 0xe68c0 with its two parameters swapped at its definition, declarations and every
// call; the slot and the iterator as one local aggregate; the load request written out in the load arm; and the slot
// filled seat, extents, vehicle, flags. HELD (needs the owner's OK): 0xe68c0 is a contributor's function (its
// definition and 88 call lines in 24 files), held as a patch. Ablations on it: without the swapped order 65; without
// the aggregate 196 (849 B: the iterator shares the request's home); the existing request helper called in the load arm
// 63 (848 B); main's slot store order 24. On main: the append through a short index local for its three stores 179.
// Body unchanged; still BLOCKED-BY contributor 0xe68c0's parameter order.
// M3 lane GB r84 (14 compiled untried fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0,
// 0x1b8c80, 0x2116f0 and 0xc8200 all MATCH each run; control 32 at 846/846 B, +0x9f; body unchanged): on main's 32-base,
// inverted seat-loop `continue`, explicit `byte pad[3]` in `s_vehicle_load_candidate`, prefix `++` on all three counters,
// and aggregate vector initializer `{ position.x - actor->position.x, ... }` all 32 (same code); `else if (bit11) 0.1f;
// else 1.0f;` 33; `score = 1.0f` initializer 45; leave check merged into `if (load)`/`else` 106 (868 B); `memset` inside
// `function_274a51` 123 (877 B); `request` declared inside `if (load)` with `function_274a51` 190 (+0x2); `slot` declared
// inside `else` with `function_274a51` or inline request 199/199 (+0x2). On r209's `{slot, iterator}` + inline request +
// 0x274470 slot order 65-base (without touching contributor 0xe68c0): request `object_index`/`seat_index` before `type` 66,
// main's slot store order 69, leave check merged into `if (load)`/`else` 99 (866 B). Still BLOCKED-BY contributor 0xe68c0's
// held parameter order.
// M3 lane GD r25 (12 compiled untried fast trials with all 9 matched peers 0x274a10, 0x274da0, 0x274470, 0xe68c0,
// 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and 0xc8200 MATCH each run; control 32 at 846/846 B, +0x9f, al=79, mk=16;
// body unchanged): on main's 32-base, `long const &actor_id` in append, direct `vector.i/j/k` squared distance, 2-use
// `parent_index` local in leave guard, plain `inline function_274a51`, 2-use `max_extent` float local, and early
// `continue` on NONE seat all tie 32 (same code); `else` ternary for bit 11 33; 3-use `seat_def` pointer 39;
// `function_274a51` flags-first 34; `slot` filled seat, extents, vehicle, flags 41 (846 B, mk=14); inline request
// without `function_274a51` 72 (846 B, +0x11, mk=13), and with `slot` filled seat, extents, vehicle, flags 68 (846 B,
// +0x11, mk=11: fixes the +0x9f append block verbatim without the aggregate, leaving only the 2-byte-shorter 0xe68c0
// call setup and late `unit_index`/`&request` loads). Still BLOCKED-BY contributor 0xe68c0's held parameter order.
// M3 lane GC r24 (12 compiled untried fast trials with all 9 matched peers 0x274a10, 0x274da0, 0x274470, 0xe68c0,
// 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and 0xc8200 MATCH each run; control 32 at 846/846 B, +0x9f; body unchanged):
// `s_unit_request` declared inside `function_274a51` 190 (846 B, +0x2, shrinks frame to 0x68c); `function_274a51` param
// orders `(seat, unit, req)`, `(req, seat, unit)` and scalar `(obj, seat, unit, req)` all tie 32, and `(req, seat,
// actor)` 81 (846 B, +0x11); `slot` store order `seat, flags, vehicle, extents` 51 (846 B, +0x11) and `extents, seat,
// vehicle, flags` 41 (846 B, +0x9f); `request` store order `type, flags, object, seat` 34; plain `for` actor iterator
// loop 32, outer decls in retail stack order 32, and `leave_type` local 32 (same code each); seat bit 11 tested first
// in `else if` 33. Still BLOCKED-BY contributor 0xe68c0's held parameter order.
// M3 lane 6 r299 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32). Allocator reading: the
// count's sign extension (priority 84) takes ECX as the first free register although ESI is free for it as well;
// retail's takes ESI. Forms: the busy test written `NONE != ...` 32 (same code); the unit test with the unit index on
// the left 33 (first +0x91); the best seat index as a long 168 (first +0x2); `success` declared with the request and
// the slot in the outer block 32 (same code); the chosen seat cleared index first 34. Body unchanged; still BLOCKED-BY
// contributor 0xe68c0's parameter order.
// M3 lane 5 r304 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32). Allocator reading: the
// count's sign extension in the append has no preference for ESI (only EBX is scored), so it takes ECX ahead of the
// actor-index load; retail's shares ESI with the scaled row index. Forms: the row index taken with the count stepped at
// the top of the append, `long index = candidate_count++;`, 38; the leave call's unit index named in a block of its own
// inside the guard 32 (same code); the request helper taking the unit index by const reference 81 (first +0x11: the unit
// is read after the request stores and the distance products reorder); the helper reading the seat's two fields into
// locals ahead of the stores 32 (same code); the sorted count named once as a long for qsort and the loop bound 180
// (860 B). Body unchanged; still BLOCKED-BY contributor 0xe68c0's parameter order.
// M3 lane GA r94 (17 compiled untried fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0,
// 0x1b8c80, 0x2116f0 and 0xc8200, all MATCH each run; control 32 at 846/846 B, +0x9f; body unchanged): on main's
// 32-base, reversed relational bounds (`0 <`, `64 >`, `count > idx`), truthy `while (actor = ...)`, inner seat-loop
// `s_object_seat const *`, explicit `(short)`/`(size_t)` casts, and `sizeof(s_vehicle_enter_slot)` all tie 32 (same
// code); `0x274470` slot order with reversed `flag6/5/3/0` 41; outer inline `request` in `OSTF` order + `0x274470` slot
// order 68 (846 B, +0x11); non-inline `PRIVATE bool function_274a51` 223 (810 B). On r209's `{slot, iterator}` + inline
// request + `0x274470` slot order 65-base (without touching contributor `0xe68c0`): `0x1du + (load ? 1u : 0u)` 65;
// flags-first `request` 66; static const 2-entry `long` table `[load ? 1 : 0]` 73 (848 B) and `[load]` 82 (846 B);
// `(load ? 2 : 0) + 0x1d - (load ? 1 : 0)` 83 (854 B); `0x1c | (load ? 2 : 1)` 45 (846 B); `0x1d + ((load ? 1 : 0) & 1)`
// 45 (847 B); `0x1e - (load ? 0 : 1)` and `0x1e - (long)!load` 19/19 (848 B: every line outside the leave call verbatim,
// leaving `sete`/`mov ecx,0x1e; sub` vs `setne`/`add eax,0x1d; mov ecx,eax`; NOT kept: non-retail arithmetic + aggregate
// without match). Still BLOCKED-BY contributor `0xe68c0`'s held `(unit_index, type)` parameter order.
// M3 lane GB r93 (14 compiled untried fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0,
// 0x1b8c80, 0x2116f0 and 0xc8200, all MATCH each run; control 32 at 846/846 B, +0x9f; body unchanged): on main's
// 32-base, `request` / `slot` / both declared inside `for (candidate_index)` 190/199/190 (`fr=0x68c`/`0x67c`/`0x68c`,
// overlaying `iterator`), `candidate_count != 64` cap test 33 (`+0x9d`), `!=` candidate and seat loops 35, direct
// `vector.i/j/k` component subtractions + `length_sq3f` 32 (same code), and `busy` ternary `!= NONE ? true : false` 32
// (same code). With inline request + `0x274470` slot order (no aggregate): `request` or both `slot`/`request` declared in
// `if (seat_count > 0)` after `iterator` 68/68 (`846 B`, `fr=0x6ac`, fixes `+0x9f` append, `unit_index`/`&request` stay
// after the stores), `request` in `for (candidate_index)` 193 (`fr=0x68c`), `iterator` outer-early + `request` in
// `if (load)` 193 (`fr=0x68c`, moves `unit_index` load before `0x1c`). On r209's 65-base (without touching `0xe68c0`):
// `(load ? 0x1d : 0x1c) + 1` 64 (`mov bl` for `load`, still builds type in `ecx` after `push ecx`), `0x1d + ((load != 0)
// ? 1 : 0)` 65, `0x1d + (load ? 1 : 0) * 1` 65. Still BLOCKED-BY contributor `0xe68c0`'s held parameter order.
// M3 lane 8 r293 (fast screen with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and
// 0xc8200, all MATCH each run; control 32). Diagnostic: one to eight unused initialised locals ahead of the function's
// locals 32 each (same code: the append's order is not a numbering state). The slot's two flag clears, then seat and
// vehicle, then the two flag sets 51 (the clears and sets still merge into one and/or pair), with the two far limits
// between seat and vehicle 51; the load request written out at the call with those two slot orders 73 / 73; that with
// the leave type in a short local 41 (diagnostic). Retail's slot arm stores seat, vehicle, flags with the flag byte
// live past the first push, which no split of the flag statements gives. Body unchanged; still BLOCKED-BY contributor
// 0xe68c0's parameter order.
// M3 lane 6 r302 (fast screen with 0x274a10, 0x274da0 and 0x274470, all MATCH; control 32). On main's body: the append's
// actor-index store after the distance and busy stores 253 (878 B); the count limit tested ahead of the unit test 36
// (first +0x91); the chosen block's unit lookup ahead of its seat pointer 42; `success` initialised false 32 (same
// code); the seat loop's two NONE tests as a `continue` ahead of the 0xc8200 test 32 (same code). Body unchanged; still
// BLOCKED-BY contributor 0xe68c0's parameter order.
// M3 lane 13 r214 (fast screen with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and
// 0xc8200, all MATCH each run; control 32 at 846 B, first +0x9f). On main's body, the append block: a whole local row
// filled and assigned to the array element 202 (859 B, first +0x11); the busy query's level in a `short` local ahead of
// its test 32 (same code); the walk as `for (;;)` with the NULL test and a `break` 32 (same code); the busy query and
// its store ahead of the vector and the distance 254 (879 B, first +0x6); the three stores through `(candidates +
// candidate_count)->` 32 (same code); the count stepped in the first store's subscript with `candidate_count - 1` in the
// other two 198 (859 B). None lower: the first difference is still retail's iterator handle load ahead of the count's
// sign extension. Body unchanged; still BLOCKED-BY contributor 0xe68c0's parameter order.
// M3 lane GA r112 (20 untried fast trials with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80,
// 0x2116f0 and 0xc8200, all MATCH each run; control 32 at 846/846 B, fr=0x6ac, +0x9f; body unchanged). On main's
// 32-base: reusing `actor` in the candidate loop, nested seat validity/suitability ifs, `candidate_index`/`seat_index`
// declared in `if (seat_count > 0)`, `&candidates[0]`/`&vehicle_load_candidate_compare` to qsort, seeded `while`,
// `iterator` in its own `{...}` block, and `slot`/`request` declared in `if (seat_count > 0)` after `while` all tie
// 32 (same code, fr=0x6ac). With `0x274470` slot order: `function_274a51(actor, seat, req)` reading `unit_index` first
// 50 (846 B, +0x9f, reorders y/x distance squares); `function_274a51(seat, actor, req)` 77 (846 B, +0x11, fixes +0x9f,
// reorders y/x squares). On clean non-aggregate inline-request + `0x274470` slot order (68 at 846/846 B, fr=0x6ac,
// +0x11: fixes all 160 opening insns including +0x9f verbatim): reusing `actor`, declaring `request` in
// `if (seat_count > 0)` after `while`, outer `candidate_actor` with `request` in `if (seat_count > 0)`, early returns,
// and copying `load` to a local bool all tie 68; staging `load_unit` before `type` / after `type` / after `seat_index`
// 41 / 42 / 42 (restores the +0x9f diff via `mov eax, esi`); `unit` lookup before `seat` 78; outer `iterator` +
// `request` in `if (load)` 193 (847 B, fr=0x68c, still overlays `iterator` and uses `eax/cx` because `0xe68c0` uses `dl`
// instead of `bl`). Body unchanged; still BLOCKED-BY contributor `0xe68c0`'s held `(unit_index, type)` parameter order.
// M3 lane GB r111 (13 compiled untried fast trials with all 9 matched peers 0x274a10, 0x274da0, 0x274470, 0xe68c0,
// 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and 0xc8200 MATCH and 0 caveats each run; control 32 at 846/846 B, fr=0x6ac,
// +0x9f, al=29, mk=16; body unchanged): `slot` store order `seat, vehicle, flags, extents` (SVFE) and `seat, vehicle,
// extents, flags` (SVEF) both 41 (`846 B, +0x9f, al=33, mk=11`, matching retail's walk-slot store schedule masked-exact
// while hoisting `mov dx, [ebp+4]` ahead of `movss xmm0`), `flags, seat, extents, vehicle` (FSEV) 32 (same code),
// inline request + SVFE 68 (`846 B, +0x11, mk=11`), inline request SOTF + main slot 71 (`846 B`); `function_274a51`
// taking `(actor, seat, req)` or `(seat, actor, req)` with main's slot order both 81 (`846 B, +0x11, mk=16`);
// `if (load) function_e68c0(0x1e, ...); else function_e68c0(0x1d, ...)` 82 (`855 B`); 3-use `candidate_unit_index` in
// chosen block 88 (`846 B, mk=14`) and 4-use in candidate loop 204 (`803 B`); dropping `bool success` with per-arm
// seat clears 97 (`862 B`); ternary seat score chain 33 (`846 B`); `0x1d + (load ? 1 : 0)` on main 32 (same code).
// Body unchanged; still BLOCKED-BY contributor `0xe68c0`'s held `(unit_index, type)` parameter order.
// M3 lane GD r56 (12 untried compiled fast trials with all 9 matched peers 0x274a10, 0x274da0, 0x274470, 0xe68c0,
// 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and 0xc8200 MATCH and 0 caveats each run; control 32 at 846/846 B, fr=0x6ac,
// +0x9f, al=31, mk=16; body unchanged): on main's 32-base, early returns on entry and `seat_count <= 0`, `if/else` for
// the busy store in append, and dropping the `candidate` pointer local (direct `candidates[candidate_index]`) all tie
// 32 (846 B, same code); `unit_index` declared ahead of `candidate_count` 36 (`+0x28`); file-local always-inlined
// walk-slot helper 55 (`846 B, +0x11`); `leave_type` via `if (load)` 59 (`850 B, +0x11`); swapped `if (!load)` /
// `else` 60 (`846 B, +0x11`); append `entry` pointer local 150 (`846 B, +0x7b`); `long seat_index` loop counter 165
// (`860 B, +0x11`). On clean inline-request + `0x274470` slot order (68-base, no aggregate): swapped `if (!load)` /
// `else` 72 (`846 B, +0x11`), file-local always-inlined walk-slot helper 75 (`846 B, +0x11`), and `leave_type` via
// `if (load)` 80 (`846 B, +0x11`). Body unchanged; still BLOCKED-BY contributor `0xe68c0`'s held parameter order.
// M3 lane GB r119 (14 untried compiled clean single-file fast trials with all 9 matched peers 0x274a10, 0x274da0,
// 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and 0xc8200 MATCH and 0 caveats every run; control 32 at
// 846/846 B, +0x9f, fr=0x6ac, al=32, mk=17; body unchanged): nested entry guards, nested leave guard, nested append
// guard, slot flag order `flag5/6/0/3`, extents before flags then seat/vehicle, flat `else if (!bit11)` seat score,
// and reversed `best_score < score` all tie 32 (same code); swapped `unknownb`/`unknowna` in `function_274a51` 34;
// `best_seat_index` stored before `best_score` 34; leave guard `parent_index != seat->object_index` ahead of
// `unknown1fc != NONE` 37; `0x274470` slot order with `flag5/6/0/3` 41 (mk=15); void init-only `function_274a51` with
// `function_e6900` in caller 72 (846 B, +0x11, al=31, mk=14) and with `0x274470` slot order 68 (846 B, +0x11, mk=12);
// direct bitfield reads without `TEST_FIELD_BIT` 134 (829 B). Still BLOCKED-BY contributor `0xe68c0`'s held parameter
// order.
// M3 lane 5 r310 (H2M_FAST with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0 and
// 0xc8200, MATCH each run; control 32): the load arm's unit read again through the candidate record (no
// candidate_actor at that call) 110 (870 B); the enter slot declared inside the unload arm 199 (first +0x2); the
// seat's two NONE tests swapped 38; the position query after the seat query 132 (847 B); the slot's two max-float
// stores chained 34. Still BLOCKED-BY contributor 0xe68c0's parameter order. Body unchanged.
// M3 lane 11 r226 (H2M_FAST with 0x274a10, 0x274da0 and 0x274470, MATCH each run; control 32): the chosen seat
// cleared through `seats[best_seat_index]` on success 110 (869 B, first +0x11); the busy query passed the stored
// record's actor index 32 (same code); the leave guard's last test as `seat->object_index != unit->parent_index` 33;
// the unit index declared after the request and assigned at the top 32 (same code); the actor's position through a
// one-use const pointer 32 (same code). The allocator ranks the scaled append index (6 references) above the actor
// index (3) and the count's sign extension (2); a forced-ranking search's best moves only the actor index (ECX to
// EDX) for 31 with the first difference at +0xa6. Still BLOCKED-BY contributor 0xe68c0's parameter order. Body
// unchanged.
// M3 lane 16 r257 (fast screens with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900, 0x1a80e0, 0x1b8c80, 0x2116f0
// and 0xc8200, all MATCH; control 32 at 846/846 B, +0x9f). The listing still differs at the append's actor-index load
// (retail reads it ahead of the `movsx` of the count) and the leave call (retail keeps `load` in BL and builds the type
// in EAX before `mov ecx, eax`), then the load arm's seat reads and the slot stores. Forms: `best_seat_index` declared
// ahead of `best_score` 32 (same code); the seat scan walking one seat pointer in the for's step, reused for the chosen
// seat, 32 (same code); `load` copied into a bool in the chosen-seat block for the leave type and the arm test 32; the
// candidate loop walking one candidate pointer in the for's step 36; `best_seat_index == NONE || score > best_score`
// (the same result, every score is above zero) 112 (856 B, +0x11). Still BLOCKED-BY contributor 0xe68c0's parameter
// order. Body unchanged.
// M3 lane 2 r220 (fast screen with 0x274a10, 0x274da0, 0x274470, 0xe68c0, 0xe6900 and 0x1a80e0, all MATCH each run;
// control 32): `success` initialised false at its declaration 32; `success` declared with the best score at the top of
// the candidate body 32; the seat score defaulted to 1.0 with one `else if` chain for the three bits 45; the candidate
// distance through dot3f in place of length_sq3f 32; the admission's two tests as nested ifs 32 (the 32s the same code).
// Body unchanged; the match still needs the held callee order (BLOCKED-BY contributor 0xe68c0).
// @retail 0x274a50
void function_274a50(long ai_index, long vehicle_index, long filter_range, bool load)
{
	if (ai_index != NONE && function_badc0(vehicle_index, 3))
	{
		short candidate_count = 0;
		long unit_index = function_1b8c80(vehicle_index);
		point3f position;
		s_object_seat seats[64];
		s_vehicle_load_candidate candidates[64];
		short seat_count;
		struct { s_vehicle_enter_slot slot; s_ai_actor_iterator iterator; } walk;

		function_b9dd0(unit_index, &position);
		seat_count = function_2116f0(unit_index, filter_range, 4, 2, seats, sizeof(seats) / sizeof(seats[0]));
		if (seat_count > 0)
		{
			s_actor_datum *actor;

			ai_actor_iterator_new(ai_index, &walk.iterator);
			while ((actor = ai_actor_iterator_next(&walk.iterator)) != NULL)
			{
				if (actor->unknown26c != unit_index && candidate_count < sizeof(candidates) / sizeof(candidates[0]))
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
						function_c8200(candidate_actor->unit_index, seat->object_index, seat->seat_index))
					{
						real score;

						if (TEST_FIELD_BIT(seat->definition->flags.bit2))
							score = 3.0f;
						else if (TEST_FIELD_BIT(seat->definition->flags.bit3))
							score = 2.0f;
						else
						{
							score = 1.0f;
							if (TEST_FIELD_BIT(seat->definition->flags.bit11))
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

					if (unit->parent_index != NONE && unit->unknown1fc != NONE && unit->parent_index != seat->object_index)
						function_e68c0(candidate_actor->unit_index, load ? 0x1e : 0x1d);

					if (load)
					{
						s_unit_request request;

						request.type = 0x1c;
						request.type1c.object_index = seat->object_index;
						request.type1c.seat_index = seat->seat_index;
						request.type1c.unknowna = true;
						request.type1c.unknownb = false;
						success = function_e6900(candidate_actor->unit_index, &request);
					}
					else
					{
						memset(&walk.slot, 0, sizeof(walk.slot));
						walk.slot.seat_index = seat->seat_index;
						walk.slot.unknown28 = 3.4028235e38f;
						walk.slot.unknown2c = 3.4028235e38f;
						walk.slot.vehicle_index = seat->object_index;
						walk.slot.flag0 = false;
						walk.slot.flag3 = false;
						walk.slot.flag5 = true;
						walk.slot.flag6 = true;
						success = function_1a80e0(candidate->actor_index, 0x4c, (s_slot *)&walk.slot, 1);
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

bool function_211830(long filter_range, long object_index, long seat_index);

/* makes the actors an ai index names leave their vehicles (only the seats
   the filter names, unless it is NONE) */
// @retail 0x274da0
void function_274da0(long ai_index, long filter_range)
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

			if (!unload && actor->unknown26c != NONE)
			{
				s_slot_object_view *unit = object_get(actor->unit_index);

				if (unit->parent_index != NONE && unit->unknown1fc != NONE)
					unload = function_211830(filter_range, unit->parent_index, unit->unknown1fc);
			}

			if (unload && actor->unknown26c != NONE && actor->unit_index != NONE)
			{
				s_unit_request request;

				memset(&request, 0, sizeof(request));
				request.type = 0x1d;
				function_e6900(actor->unit_index, &request);
			}

			actor = ai_actor_iterator_next(&iterator);
		} while (actor);
	}
}

/* the actor (0x888 bytes) as 2758b0 reads it: its unit and character */
struct s_ai_actor_2758b0
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x54 - 0x1c];
	long character_index;
	byte unknown058[0x888 - 0x58];
};

/* the unit as 2758b0 reads it: two values that set two flags, and its
   grenades (the current type and a count of each) */
struct s_ai_unit_2758b0
{
	byte unknown000[0xe4];
	real valuee4;
	real valuee8;
	real valueec;
	real valuef0;
	byte unknown0f4[0x23c - 0xf4];
	char current_grenade_index;
	char desired_grenade_index;
	char grenade_counts[4];
};

/* the character's grenade properties of a grenade type (1e53e0) */
struct s_character_grenades_2758b0
{
	byte unknown00[4];
	short grenade_type;
	byte unknown06[0x34 - 6];
	short minimum_count;
	short maximum_count;
};

void *character_grenade_settings_get(long character_index, short key);

inline s_ai_unit_2758b0 *ai_unit_get(long unit_index)
{
	return (s_ai_unit_2758b0 *)((s_object_header_view *)g_4e0300->data)[unit_index & 0xffff].object;
}

inline s_character_grenades_2758b0 *actor_get_grenade_properties(long actor_index)
{
	s_character_grenades_2758b0 *result = NULL;
	s_ai_actor_2758b0 *actor = &((s_ai_actor_2758b0 *)g_4f55f0->data)[actor_index & 0xffff];
	if (actor->unit_index != NONE)
	{
		short grenade_index = ai_unit_get(actor->unit_index)->current_grenade_index;
		if (grenade_index != NONE)
			result = (s_character_grenades_2758b0 *)character_grenade_settings_get(actor->character_index, grenade_index);
	}
	return result;
}

inline short unit_get_current_grenade_count(long unit_index)
{
	s_ai_unit_2758b0 *unit = ai_unit_get(unit_index);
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
	s_ai_unit_2758b0 *unit = ai_unit_get(unit_index);
	unit->desired_grenade_index = (char)grenade_type;
	unit->current_grenade_index = (char)grenade_type;
}

inline short ai_random_range(short lower, short upper)
{
	g_4e7408->unknown0 = g_4e7408->unknown0 * 0x19660d + 0x3c6ef35f;
	return lower + (short)(((upper - lower) * (g_4e7408->unknown0 >> 16)) >> 16);
}

/* gives the actors an ai index names a random number of grenades of their
   current type, by their character */
// score MATCH (was 21): only the grenade tail differs. Ours keeps actor->unit_index
// (read once after the seed store) in esi through the count lookup and the add,
// so g_4e0300->data is hoisted above the imul and the unit goes in ebp; retail
// reads [actor+0x18] again for the add and keeps the actor in ebp. No store sits
// between the two reads in retail either. Tried: the local unit_index in the
// count call (104) or the add call (98), the count before the random (125), the
// count recomputed in the add (101), the add through an actor wrapper (21), the
// count as 0xcdff0(unit, 0xce020(unit)) inline copies (21), unsigned helper
// parameters (21), random_next() for the seed step (21), an early-return count
// helper (21), no unit_index local (21), the tail as one inline helper (not
// inlined, 257).
// b13E (11-17) walk against retail, fast build on r846: logic already agreed (flag stores 0x27595e and 0x275979, seed
// step 0x275989-0x2759a5, count lookup 0x2759cb, add 0x275a17). The 21 came from retail reading [ebp+0x18]
// (actor->unit_index) a third time for the add (0x2759f6) with the actor kept in ebp, though no store sits between
// that read and the count's (0x2759b7). A volatile read of the actor's unit for the add reproduces it: MATCH, with
// 0x2a5720 and the three callees still MATCH. A plain read is shared with the count's, which frees ebp for the unit
// and moves the data load above the imul. No other form was tried; the volatile is the match-only recipe.
// @retail 0x2758b0
void function_2758b0(long ai_index)
{
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
		long unit_index = actor->unit_index;
		if (unit_index != NONE)
		{
			s_character_grenades_2758b0 *grenades = actor_get_grenade_properties(iterator.actor_index);
			s_ai_unit_2758b0 *unit = ai_unit_get(unit_index);

			unit->valueec = unit->valuee4 > 0.0f ? 1.0f : 0.0f;
			unit->valuef0 = unit->valuee8 > 0.0f ? 1.0f : 0.0f;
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

// @retail 0x275a50
void function_275a50(long ai_index, bool flag)
{
	if (g_4f55d0->active && ai_index != NONE)
	{
		s_ai_squad_iterator iterator;
		ai_squad_iterator_new(ai_index, &iterator);
		s_squad_datum *squad;
		while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		{
			if (flag)
				squad->flag9 = true;
			else
				squad->flag9 = false;
		}
	}
}

// @retail 0x275ad0
void function_275ad0(long unit_index, bool flag)
{
	if (unit_index != NONE)
	{
		long actor_index = ((s_ai_script_unit *)ai_script_object_get(unit_index))->actor_index;
		if (actor_index != NONE)
		{
			s_actor_datum *actor = actor_datum_get(actor_index);
			if (actor->flag00a)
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
long function_275e20(long ai_index)
{
	long result = NONE;
	long type = ai_index_get_type(ai_index);
	if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		long actor_index = function_272b70(ai_index);
		if (actor_index != NONE)
		{
			s_actor_datum *actor = (s_actor_datum *)datum_get_inlined(g_4f55f0, actor_index);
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

void function_1e4650(long actor_index, bool value);

/* sets a flag (1e4650) on every actor an ai index names */
// @retail 0x275b20
void function_275b20(long ai_index, bool value)
{
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;

		ai_actor_iterator_new(ai_index, &iterator);
		while (ai_actor_iterator_next(&iterator))
			function_1e4650(iterator.actor_index, value);
	}
}

/* the sum of a count of the squads an ai index names */
// @retail 0x275d70
short function_275d70(long ai_index)
{
	long result = 0;
	s_ai_squad_iterator iterator;
	ai_squad_iterator_new_inline(&iterator, ai_index);
	s_squad_datum *squad;
	while ((squad = ai_squad_iterator_next(&iterator)) != NULL)
		*(short *)&result += squad->value24;
	return *(short *)&result;
}
/* the objects (a local view) */
struct s_ai_script_seat_unit
{
	byte unknown000[0x3b0];
	long value3b0;
};

/* sets or clears the bit of the seat of a vehicle with the given label in the
   unit holding it */
// @retail 0x275eb0
bool function_275eb0(long vehicle_index, long seat_label, bool flag)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[0x40];
		short count = 0;
		function_c8a40(vehicle_index, seats, &count, 0x40);
		for (short i = 0; i < count; i++)
		{
			s_object_seat *seat = &seats[i];
			if (seat->definition->label == seat_label && object_header_get(seat->object_index)->type == 1)
			{
				s_ai_script_seat_unit *unit = (s_ai_script_seat_unit *)object_header_get(seat->object_index)->object;
				if (flag)
					unit->value3b0 |= 1 << seat->seat_index;
				else
					unit->value3b0 &= ~(1 << seat->seat_index);
				result = true;
				break;
			}
		}
	}
	return result;
}

// @retail 0x275fc0
bool function_275fc0(long vehicle_index, bool flag)
{
	bool result = false;
	if (vehicle_index != NONE)
	{
		s_object_seat seats[0x40];
		short count = 0;
		function_c8a40(vehicle_index, seats, &count, 0x40);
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
						((s_ai_script_seat_unit *)header->object)->value3b0 = flag ? NONE : 0;
					object_index = seat->object_index;
				}
			}
		}
		result = true;
	}
	return result;
}
// @retail 0x276050
short function_276050(long ai_index)
{
	short result = 0;
	s_ai_actor_iterator iterator;
	ai_actor_iterator_new(ai_index, &iterator);
	s_actor_datum *actor = ai_actor_iterator_next(&iterator);
	while (actor)
	{
		if (actor->value086 > result)
			result = actor->value086;
		actor = ai_actor_iterator_next(&iterator);
	}
	return result;
}

extern long const g_444ae0;
void __stdcall function_189cd0(long sound_index, long object_index, real scale, long a, long b, long name, long flags);

/* plays a sound on the unit of an actor and makes its command script (or the
   actor) wait for it */
// @retail 0x2760a0
real function_2760a0(long actor_index, long script_index, long name, long sound_index, real scale, real pitch)
{
	real duration;
	function_189cd0(sound_index, actor_datum_get(actor_index)->unit_index, pitch, g_444ae0, g_444ae0, name, (long)&duration);

	real seconds = duration * scale;
	real local_0 = (real)g_510c54->field_2_3 * seconds;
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
		script->value8 = local_1;
	}
	else
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		long ticks = *(volatile long *)&duration;
		if (actor->value620 < (short)ticks)
			actor->value620 = (short)ticks;
	}
	return seconds;
}

bool function_291ea0(long arg_80f1d4, long actor_index, long script_index, real *duration);

/* the ticks a vocalization of the first actor an ai index names lasts */
// @retail 0x276160
short function_276160(long ai_index, long arg_80f1d4)
{
	real duration = 0.0f;
	if (arg_80f1d4 != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			real seconds;
			function_291ea0(arg_80f1d4, iterator.actor_index, NONE, &seconds);
			if (seconds > g_45dbd8)
				duration = seconds;
		}
	}
	real ticks_real = duration * 30.0f;
	long ticks;
	__asm
	{
		fld ticks_real
		fistp ticks
	}
	return (short)ticks;
}

/* the actor's prop references (g_502418, 0x3c bytes each), chained from the
   actor's +0x58, and the props (g_50241c, 0xc4 bytes each) they name */
struct s_ai_prop_reference_2761d0
{
	byte unknown00[8];
	long prop_index;
	byte unknown0c[0x20 - 0xc];
	long object_index;
	short state;
	byte unknown26[2];
	real unknown28;
	long next_index;
	byte unknown30[0x3c - 0x30];
};

struct s_ai_prop_2761d0
{
	byte unknown00[0x25];
	bool unknown25;
	byte unknown26[0xc4 - 0x26];
};

struct s_ai_actor_2761d0
{
	byte unknown000[0x58];
	long first_prop_index;
	byte unknown05c[0x22c - 0x5c];
	point3f position22c;
	byte unknown238[0x684 - 0x238];
	short unknown684;
	short unknown686;
	short unknown688;
	byte unknown68a[2];
	long unknown68c;
	byte unknown690[0x888 - 0x690];
};

struct s_ai_actor_prop_iterator
{
	long index;
	long next;
};

/* function_26be00 and function_26be30 (unknown_26bda0.cpp), which retail
   inlines here */
static inline void actor_prop_iterator_new(long actor_index, s_ai_actor_prop_iterator *iterator)
{
	s_ai_actor_2761d0 *actor = &((s_ai_actor_2761d0 *)g_4f55f0->data)[actor_index & 0xffff];
	iterator->next = actor->first_prop_index;
}

static inline s_ai_prop_reference_2761d0 *actor_prop_iterator_next(s_ai_actor_prop_iterator *iterator)
{
	s_ai_prop_reference_2761d0 *reference = 0;
	long index = iterator->next;

	if (index != NONE)
	{
		reference = &((s_ai_prop_reference_2761d0 *)g_502418->data)[index & 0xffff];
		iterator->index = index;
		iterator->next = reference->next_index;
	}

	return reference;
}

/* plays a vocalization on the first actor an ai index names and points that
   actor at the prop it rates highest; returns the vocalization's ticks */
// @retail 0x2761d0
short function_2761d0(long ai_index, long arg_80f1d4)
{
	real duration = 0.0f;
	if (arg_80f1d4 != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator))
		{
			long actor_index = iterator.actor_index;
			real best_rating = 0.0f;
			long best_index = NONE;
			real seconds = 0.0f;

			function_291ea0(arg_80f1d4, actor_index, NONE, &seconds);
			if (seconds > g_45dbd8)
				duration = seconds;

			s_ai_actor_2761d0 *actor = &((s_ai_actor_2761d0 *)g_4f55f0->data)[actor_index & 0xffff];
			s_ai_actor_prop_iterator prop_iterator;
			s_ai_prop_reference_2761d0 *reference;

			actor_prop_iterator_new(actor_index, &prop_iterator);
			while ((reference = actor_prop_iterator_next(&prop_iterator)) != NULL)
			{
				s_ai_prop_2761d0 *prop = &((s_ai_prop_2761d0 *)g_50241c->data)[reference->prop_index & 0xffff];
				if (prop->unknown25)
				{
					real rating = 0.1f;
					if (reference->state >= 1 && reference->state <= 2)
						rating = 15.1f;
					if (15.0f > reference->unknown28)
						rating = 15.0f - reference->unknown28 + rating;
					if (rating > best_rating)
					{
						best_rating = rating;
						best_index = prop_iterator.index;
					}
				}
			}

			if (best_index != NONE)
			{
				s_ai_prop_reference_2761d0 *best = &((s_ai_prop_reference_2761d0 *)g_502418->data)[best_index & 0xffff];
				if (actor->unknown684 <= 1)
				{
					actor->unknown686 = (short)ai_seconds_to_ticks_round(2.0f);
					actor->unknown688 = 6;
					actor->unknown68c = best->object_index;
					actor->unknown684 = 1;
				}
			}
		}
	}
	real ticks_real = duration * 30.0f;
	long ticks;
	__asm
	{
		fld ticks_real
		fistp ticks
	}
	return (short)ticks;
}

/* the players (g_4e8c24), 0x21c bytes each */
struct s_player_276dd0
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

/* record_pool_iterator_step (unknown_16b570.cpp) with its next used index search,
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
long function_276dd0(long actor_index)
{
	real best_distance = 3.4028235e38f;
	long result = NONE;
	s_ai_actor_2761d0 *actor = &((s_ai_actor_2761d0 *)g_4f55f0->data)[actor_index & 0xffff];
	s_ai_actor_prop_iterator iterator;
	s_ai_prop_reference_2761d0 *reference;

	actor_prop_iterator_new(actor_index, &iterator);
	while ((reference = actor_prop_iterator_next(&iterator)) != NULL)
	{
		if (reference->state >= 1)
		{
			s_ai_prop_2761d0 *prop = &((s_ai_prop_2761d0 *)g_50241c->data)[reference->prop_index & 0xffff];
			if (prop->unknown25 && best_distance > reference->unknown28)
			{
				result = reference->object_index;
				best_distance = reference->unknown28;
			}
		}
	}

	if (result == NONE)
	{
		real best_distance_squared = 3.4028235e38f;
		s_record_pool_iterator local_51cbf5;
		s_player_276dd0 *player;

		local_51cbf5.data = g_4e8c24;
		local_51cbf5.index = NONE;
		while ((player = (s_player_276dd0 *)player_iterator_next(&local_51cbf5)) != NULL)
		{
			if (player->unit_index != NONE)
			{
				s_object_marker marker;
				function_b8d30(player->unit_index, 0x4000095, &marker, 1, false);
				point3f position = marker.matrix.position;
				vector3f vector;
				vector3d_from_points3d(&position, &actor->position22c, &vector);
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
   (see the note at 0x276380) */
PRIVATE inline bool function_276381(long unit_index)
{
	s_unit_request request;
	memset(&request, 0, sizeof(request));
	request.type = 0x24;
	return function_e6900(unit_index, &request);
}

/* whether an actor an ai index names runs the command script named */
// MATCH (105 B). The request is the helper's own local, and the unit index is the helper's argument, so the index is
// read outside the block that declares the request. Retail's order is the same instructions as before with the unit
// load free to sit among the request's zero stores; the earlier body kept every zero store behind that load.
// Why: the scheduler orders a load against the stores of an escaped local only when the load's alias group lists that
// local, and (measured with small test programs, `h2m trace --order` prints the group of every load) a load's group
// lists the escaped locals whose declaring block is open where its base pointer is formed. Read in the request's own
// block, the unit load listed the request (lane 12's "memory edge" below); read as the argument of the inline that
// owns the request, it lists nothing. Measured in the reduced image with 0x272b70, 0xe6900 and 0x1ac270 matched each
// run: the body before 7; the request in a nested block of its own inside this function, the helper unchanged,
// MATCH; this form MATCH; this form with the helper `__forceinline` MATCH.
// Earlier at 7 (was 7): Seven request-clear versus actor-address scheduling rows remain at exact retail length.
// Roasted-Codes (claimed 2026-11-28, returned the same day; whole-image baseline 7 at 105 B, first difference +25; the
// forms below are check.py --fast runs on reduced images, so their scores are diagnostic): the actor named through
// actor_datum_get, the request cleared, then actor->unit_index passed 16 (+17; the actor pool's data load then waits
// behind all eight clear stores, where retail loads it early); the uninitialised request declared at function scope
// after the result's initialisation 7 (+25, the same schedule); the admitted-actor arm as a guarded do-while(false)
// that breaks on a NONE actor 272 of 300 B (+14; more callee code is inlined); the two outgoing values in a record
// local to the body, the unit field assigned before the memset, 30 of 109 B (+2; the frame grows from 0x20 to 0x24 and
// the address-against-clear schedule stays).
// DL209: Byte/char/short/long results born after actor lookup, constant false or actor-admission
// produced: 28/29/28/29/28/37/28/34. All remove the saved BL lifetime and regress; original result
// restored.
// M3 lane 12 r201 (fast screen with 0x272b70/0xe6900, both MATCH; control 7). Scheduler reading: the unit load keeps a
// memory edge ahead of the first zero store (a load before frame stores of the escaping request), so the lookup chain
// inherits the store chain's height (the mask ranks 36 against the zeroing xor's 29) and is emitted first; retail's
// interleaving fits the same instructions with no such edge. The matched 0x1ac270 (lookup, then clear) keeps that edge in
// retail too. Forms: the clear ahead of the lookup re-measured 16 (the pool's data load then waits for every store); that
// through the slot handlers' actor view 16; the lookup through that view in place 7 (same code); the clear first with the
// type store and the 0xe6900 call written out 16, through the actor view 16; the request initialised `= {0}` 28.
// @retail 0x276380
bool function_276380(long ai_index)
{
	bool result = false;
	long actor_index = function_272b70(ai_index);
	if (actor_index != NONE)
	{
		result = function_276381(actor_datum_get(actor_index)->unit_index);
	}
	return result;
}
long function_258040(long actor_index, short script_index, long thread_index);

short flock_definition_find(long name);
bool function_2930c0(long definition_index);

/* the scenario's flocks (0x84 bytes each; unknown_293070.cpp): their structure
   bsp */
struct s_scenario_flock_2763f0
{
	short field_0_3;
	byte unknown02[0x84 - 2];
};

struct s_scenario_flocks_2763f0
{
	byte unknown000[0x354];
	s_scenario_flock_2763f0 *flocks;
};

/* creates the flock named, if it is in the current structure bsp */
// @retail 0x2763f0
bool function_2763f0(long name)
{
	volatile bool result = false;
	short definition_index = flock_definition_find(name);
	if (definition_index != NONE &&
		((s_scenario_flocks_2763f0 *)g_4e0350)->flocks[definition_index].field_0_3 == g_4686c4)
	{
		return function_2930c0(definition_index);
	}
	return result;
}

/* gives every actor an ai index names a command script (258040) */
// @retail 0x276440
void function_276440(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		function_258040(iterator.actor_index, script_index, NONE);
}

long function_257fa0(long actor_index, short script_index, long thread_index);

/* gives every actor an ai index names a command script (257fa0) */
// @retail 0x276480
void function_276480(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		function_257fa0(iterator.actor_index, script_index, NONE);
}

long function_257ed0(long actor_index, short script_index, long thread_index);
bool function_2580c0(short squad_index, short script_index, long *actor_indices, short count);

/* gives every actor an ai index names a command script (257ed0) */
// @retail 0x2764c0
void function_2764c0(long ai_index, short script_index)
{
	s_ai_actor_iterator iterator;

	ai_actor_iterator_new(ai_index, &iterator);
	while (ai_actor_iterator_next(&iterator))
		function_257ed0(iterator.actor_index, script_index, NONE);
}

/* gives the first actors two ai indices name a shared command script */
// @retail 0x276500
bool function_276500(short script_index, long ai_index0, long ai_index1)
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
			return function_2580c0(NONE, script_index, actor_indices, 2);
		}
	}
	return false;
}

/* gives the first actors three ai indices name a shared command script */
// @retail 0x276560
bool function_276560(short script_index, long ai_index0, long ai_index1, long ai_index2)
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
				return function_2580c0(NONE, script_index, actor_indices, 3);
			}
		}
	}
	return false;
}

/* the object position (+0x30) of a player's unit */
struct s_object_2765e0
{
	byte unknown00[0x30];
	point3f center;
};

/* unknown_0259d0's squared distance, inlined (the same terms as
   unknown_29f5b0.cpp's distance3d_inline) */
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
bool function_2765e0(long ai_index, real distance)
{
	real distance_squared = distance * distance;
	bool result = false;
	s_ai_actor_iterator iterator;
	s_actor_datum *actor;

	ai_actor_iterator_new(ai_index, &iterator);
	while ((actor = ai_actor_iterator_next(&iterator)) != NULL)
	{
			s_record_pool_iterator local_51cbf5;
			s_player_276dd0 *player;

			local_51cbf5.data = g_4e8c24;
			local_51cbf5.index = NONE;
			while ((player = (s_player_276dd0 *)player_iterator_next(&local_51cbf5)) != NULL)
			{
				if (player->unit_index != NONE)
				{
					point3f *center = &((s_object_2765e0 *)((s_object_header_view *)g_4e0300->data)[player->unit_index & 0xffff].object)->center;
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

/* the joint command scripts (g_502404, 0x8c bytes each; unknown_257d00.cpp) */
struct s_ai_script_joint
{
	byte unknown00[8];
	short scene_index;
	byte unknown0a[0x8c - 0xa];
};

extern s_record_pool *g_502404;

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

bool function_258340(short participant_index, long joint_index);

bool function_258230(long cs_index, short mode, long actor_index, long new_actor_index);

/* makes the current command script hand itself (258230) to the first actor
   an ai index names */
// @retail 0x276860
void function_276860(long ai_index, short mode)
{
	long script_index = g_502410;
	if (script_index != NONE)
	{
		command_script_get(script_index)->type = 0x17;

		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		if (ai_actor_iterator_next(&iterator) && g_50240c != iterator.actor_index)
			function_258230(script_index, mode, g_50240c, iterator.actor_index);
	}
}

/* makes the current command script take the role named in its joint command
   script */
// @retail 0x2768d0
void function_2768d0(long role_name)
{
	if (g_502410 != NONE)
	{
		s_command_script *script = command_script_get(g_502410);
		long joint_index = script->joint_index;

		script->type = 0x16;
		if (joint_index != NONE)
		{
			s_ai_script_joint *joint = (s_ai_script_joint *)(g_502404->data + (joint_index & 0xffff) * sizeof(s_ai_script_joint));

			if (joint->scene_index != NONE)
			{
				s_ai_script_scenes_view *scenario = (s_ai_script_scenes_view *)g_4e0350;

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
						function_258340(participant_index, joint_index);
				}
			}
		}
	}
}

// @retail 0x2766f0
bool function_2766f0(long ai_index, long name_index)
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
bool function_276770(long ai_index, long name_index)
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
short function_2767f0(long ai_index)
{
	short count = 0;
	long type = ai_index_get_type(ai_index);
	if (type == _ai_index_type_actor || type == _ai_index_type_starting_location)
	{
		long actor_index = function_272b70(ai_index);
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
void function_276990(long point_reference)
{
	long script_index = g_502410;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = 1;
		script->index_a = point_reference;
		script->value8 = 0.0f;
	}
}

/* the scenario's point sets (the scripting data of g_4e0350) */
struct s_scenario_point
{
	byte unknown00[0x20];
	s_type_c3b527 position;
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
void function_2769d0(long point_reference)
{
	if (g_50240c != NONE)
	{
		s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_4e0350;
		if (scenario->scripting_data_count > 0)
		{
			s_actor_datum *actor = actor_datum_get(g_50240c);
			short point_set_index = (short)(point_reference >> 16);
			if (point_set_index >= 0 && point_set_index < scenario->scripting_data->point_set_count)
			{
				real best_distance = 3.4028235e38f;
				short best_index = NONE;
				s_scenario_point_set *point_set = &((s_scenario_scripting_view *)g_4e0350)->scripting_data->point_sets[point_set_index];
				for (short point_index = 0; point_index < point_set->point_count; point_index++)
				{
					s_type_c3b527 *point = &point_set->points[point_index].position;
					real distance = function_210b60(point, &actor->position);
					if (best_distance > distance)
					{
						best_distance = distance;
						best_index = point_index;
					}
				}
				if (best_index != NONE)
					function_276990((point_set_index << 16) | (word)best_index);
			}
		}
	}
}

/* plays a scripted animation on the current actor's unit and makes the
   current command script wait for it (scaled) */
// @retail 0x2772b0
void __stdcall function_2772b0(long animation_graph_index, long animation_name, real scale, bool interpolate)
{
	if (g_502410 != NONE)
	{
		s_command_script *script = command_script_get(g_502410);
		s_actor_datum *actor = actor_datum_get(g_50240c);
		real duration = 0.0f;

		long unit_index = actor->unit_index;
		if (function_11b520(unit_index, animation_graph_index, animation_name, interpolate, NONE, false))
		{
			real animation_ticks = function_11b6b0(actor->unit_index);
			real scaled_ticks = animation_ticks * scale;
			real ticks_real = (real)g_510c54->field_2_3 * scaled_ticks;
			long ticks;
			__asm
			{
				fld ticks_real
				fistp ticks
			}
			duration = (real)ticks;
		}
		script->type = 0;
		script->value8 = duration;
	}
}

/* ends the current actor's unit's scripted animation */
// @retail 0x277380
void function_277380(void)
{
	if (g_502410 != NONE)
	{
		s_actor_datum *local_0 = actor_datum_get(g_50240c);
		long unit_index = *(volatile long *)&local_0->unit_index;
		if (function_11b930(unit_index))
			function_11b710(unit_index, 0x7000101);
	}
}

/* the actors (a local view) */
struct s_actor_2773d0
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x229 - 0x1c];
	bool flying;
};

struct s_2773d1
{
	volatile long field_0;
	vector3f field_4;
	union
	{
		point3f field_0;
		vector3f field_1;
	} field_10;
	point3f field_1c;
};

bool function_25ab50(long reference);
void function_118e80(long object_index, vector3f *forward);
vector3f *function_11d090(vector3f const *v, vector3f *out);
real function_30bf0(vector3f *v);
real normalize2d(point2f *v);
long function_baf80(long object_index);
struct s_location;
void function_b75a0(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void function_b73b0(long object_index);
bool __stdcall function_1f4280(long actor_index);

inline s_type_c3b527 *scenario_point_get(long point_reference)
{
	s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_4e0350;
	return &scenario->scripting_data->point_sets[(point_reference >> 16) & 0xffff].points[point_reference & 0xffff].position;
}

/* places the current actor's unit at a point, facing another point */
// @retail 0x2773d0
void function_2773d0(long point_reference, long facing_point_reference)
{
	if (g_50240c != NONE && function_25ab50(point_reference))
	{
		s_actor_2773d0 *actor = (s_actor_2773d0 *)actor_datum_get(g_50240c);
		s_2773d1 local_0;
		local_0.field_0 = actor->unit_index;

		function_210850(scenario_point_get(point_reference), &local_0.field_1c);
		long unit_index = local_0.field_0;
		function_118e80(unit_index, &local_0.field_4);
		if (function_25ab50(facing_point_reference))
		{
			s_scenario_scripting_view *scenario = (s_scenario_scripting_view *)g_4e0350;
			s_type_c3b527 *facing = &scenario->scripting_data->point_sets[(facing_point_reference >> 16) & 0xffff].points[facing_point_reference & 0xffff].position;
			function_210850(facing, &local_0.field_10.field_0);
			vector3d_from_points3d(&local_0.field_1c, &local_0.field_10.field_0, &local_0.field_4);
			if (actor->flying)
			{
				if (function_30bf0(&local_0.field_4) == g_45dbd8)
					function_118e80(unit_index, &local_0.field_4);
				function_11d090(&local_0.field_4, &local_0.field_10.field_1);
			}
			else
			{
				local_0.field_4.k = 0.0f;
				if (normalize2d((point2f *)&local_0.field_4) == 0.0f)
				{
					function_118e80(unit_index, &local_0.field_4);
					local_0.field_4.k = 0.0f;
					if (normalize2d((point2f *)&local_0.field_4) == g_45dbd8)
						local_0.field_4 = *g_4687a8;
				}
				local_0.field_10.field_1 = *g_4687b0;
			}

			long object_index = function_baf80(unit_index);
			function_b75a0(object_index, &local_0.field_1c, &local_0.field_4, &local_0.field_10.field_1, NULL, false);
			function_b73b0(object_index);
			function_1f4280(g_50240c);
		}
	}
}

void function_259e70(long cs_index);

void function_259e70(long cs_index);

/* the current command script's distances (stored squared) to an object */
// @retail 0x276b40
void function_276b40(long object_index, real a, real b, real c)
{
	if (g_502410 != NONE)
	{
		long script_index = g_502410;
		s_command_script *script = command_script_get(script_index);

		function_259e70(script_index);
		script->valueb4 = a * a;
		script->valueb8 = b * b;
		script->type = 0x14;
		script->flagac = true;
		script->flagd0 = true;
		script->indexb0 = object_index;
		script->valuebc = c * c;

		if (object_index != NONE)
		{
			s_command_script *target = command_script_get(script_index);

			((s_command_script volatile *)target)->flag52 = true;
			((s_command_script volatile *)target)->flag46 = false;
			((s_command_script volatile *)target)->flag51 = false;
			target->type54 = 1;
			target->index58 = object_index;
			s_command_script *local_0 = command_script_get(script_index);
			local_0->flag46 = true;
			local_0->type48 = 1;
			local_0->index4c = object_index;
			target->flag50 = true;
			target->flag51 = true;
		}
	}
}

/* the current command script's distances (stored squared) */
// @retail 0x276cc0
void function_276cc0(real a, real b, real c)
{
	if (g_502410 != NONE)
	{
		s_command_script *script = command_script_get(g_502410);

		function_259e70(g_502410);
		script->valueb4 = a * a;
		script->valueb8 = b * b;
		script->type = 0x14;
		script->flagac = true;
		script->flagd0 = true;
		script->indexb0 = NONE;
		script->valuebc = c * c;
	}
}

__forceinline bool squad_in_ai_273ac0(long ai_index, long squad_index)
{
	bool result = false;
	switch (ai_index_get_type(ai_index))
	{
	case _ai_index_type_squad: result = squad_index == (ai_index & 0xffff); break;
	case _ai_index_type_squad_group: result = function_2052d0(squad_index, ai_index & 0xffff); break;
	case _ai_index_type_actor: result = false; break;
	case _ai_index_type_starting_location: result = false; break;
	}
	return result;
}

// @retail 0x273ac0
void __stdcall function_273ac0(long ai_index, long target_ai_index)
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
		long prop_index = ((s_ai_clump_273d30 *)g_502420->data)[clump_index & 0xffff].first_prop_index;
		while (prop_index != NONE)
		{
			s_ai_prop_273d30 *prop = &((s_ai_prop_273d30 *)g_50241c->data)[prop_index & 0xffff];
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
						target_matches = function_272c40(target_ai_index, target_datum->squad_index);
					break;
				}
				case _ai_index_type_actor:
				case _ai_index_type_starting_location:
					target_matches = target_actor_index == function_272b70(target_ai_index);
					break;
				}
				if (target_matches)
				{
					long member_index = prop->first_member_index;
					while (member_index != NONE)
					{
						s_ai_prop_member_273d30 *member = &((s_ai_prop_member_273d30 *)g_502418->data)[member_index & 0xffff];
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
								matches = squad_in_ai_273ac0(ai_index, datum->squad_index);
							}
							break;
						}
						case _ai_index_type_actor:
						case _ai_index_type_starting_location:
							matches = actor_index == function_272b70(ai_index);
							break;
						}
						if (matches)
						{
							s_ai_prop_member_273d30 *update = &((s_ai_prop_member_273d30 *)g_502418->data)[member_index & 0xffff];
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

void function_1e2a90(long arg_0);
void __stdcall function_b8540(long arg_0);
void __stdcall swarm_delete(long arg_0);
bool __stdcall function_beb30(long arg_0);

struct s_2736c0
{
	byte field_0[0x3a0];
	long field_3a0;
	long field_3a4;
};

// @retail 0x2736c0
void __stdcall function_2736c0(long arg_0)
{
	if (arg_0 != NONE)
	{
		s_ai_squad_iterator squad_cursor;
		s_ai_actor_iterator actor_cursor;
		s_actor_datum *local_1;
		ai_actor_iterator_new(arg_0, &actor_cursor);
		while ((local_1 = ai_actor_iterator_next(&actor_cursor)) != NULL)
		{
			if (actor_cursor.actor_index == g_46fc80)
				*((byte *)local_1 + 0xd) = true;
			else
			{
				s_actor_datum *local_2 = actor_datum_get(actor_cursor.actor_index);
				long local_3 = local_2->unit_index;
				long local_4 = local_2->perception_index;
				function_1e2a90(actor_cursor.actor_index);
				if (local_3 != NONE)
					function_b8540(local_3);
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
				s_2736c0 *local_10 = (s_2736c0 *)function_badc0(local_7, 2);
				if (!local_10)
					break;
				local_7 = local_10->field_3a4;
				if (!function_beb30(local_11))
				{
					local_10->field_3a0 = NONE;
					function_b8540(local_11);
				}
				else
				{
					local_10->field_3a4 = local_8;
					local_8 = local_11;
				}
			}
			local_6->first_vehicle_index = local_8;
		}
	}
}

PRIVATE __forceinline bool function_274611(long arg_0, short arg_1, s_slot_object_view *object)
{
	bool result = false;
	if (function_c8f60(arg_0, arg_1) != NONE)
		result = true;
	else if (object->type == 1 && ((object->unknown3b0 & (1 << arg_1)) || (object->unknown3b4 & (1 << arg_1))))
		result = true;
	return result;
}

PRIVATE __forceinline long function_2746fc(long arg_0)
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

// @retail 0x274470
short __stdcall function_274470(long arg_0)
{
	struct { s_vehicle_enter_slot field_0; s_ai_actor_iterator field_40; } local_40;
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
				function_c8a40(local_7, &local_1[local_2], &local_9, 320 - local_2);
				local_2 += local_9;
				local_7 = local_8->next_squad_vehicle_index;
			}
			if (local_2 >= 320) break;
		}
	}
	for (short local_10 = 0; local_10 < local_2; local_10++)
		if (function_274611(local_1[local_10].object_index, local_1[local_10].seat_index, object_get(local_1[local_10].object_index)))
			bit_vector_set(local_0, local_10, true);

	ai_actor_iterator_new(arg_0, &local_40.field_40);
	while (ai_actor_iterator_next(&local_40.field_40))
		if (actor_behavior_find_level(local_40.field_40.actor_index, 0x4c) == NONE) local_4++;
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
				long local_18 = function_2746fc(local_14);
				local_15 = function_274611(local_18, function_274400(local_18), object_get(local_18));
			}
			if (!bit_vector_test(local_0, local_16))
			{
				s_unit_seat_definition *local_29 = local_17->definition;
				real local_19 = 0.0f;
				if (TEST_FIELD_BIT(local_29->flags.bit2))
				{
					if (TEST_FIELD_BIT(local_29->flags.bit3)) local_19 = 3.0f;
					else if (local_4 > 0) local_19 = 5.0f;
				}
				else if (TEST_FIELD_BIT(local_29->flags.bit3))
				{
					local_19 = local_15 ? 20.0f : 0.0f;
				}
				else if (!TEST_FIELD_BIT(local_29->flags.bit11))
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
		function_b9dd0(local_20, &local_24);
		s_ai_actor_iterator local_25;
		ai_actor_iterator_new(arg_0, &local_25);
		s_actor_datum *local_26;
		while ((local_26 = ai_actor_iterator_next(&local_25)) != NULL)
		{
			if (actor_behavior_find_level(local_25.actor_index, 0x4c) == NONE && local_26->unknown26c == NONE)
			{
				vector3f local_27;
				vector3d_from_points3d(&local_26->position, &local_24, &local_27);
				real local_28 = length_sq3f(&local_27);
				if (local_28 < local_22) { local_23 = local_25.actor_index; local_22 = local_28; }
			}
		}
		if (local_23 != NONE)
		{

			memset(&local_40.field_0, 0, sizeof(local_40.field_0));
			local_40.field_0.seat_index = local_21;
			local_40.field_0.unknown28 = 3.402823466e38f;
			local_40.field_0.unknown2c = 3.402823466e38f;
			local_40.field_0.vehicle_index = local_20;
			local_40.field_0.flag0 = false;
			local_40.field_0.flag3 = false;
			local_40.field_0.flag5 = true;
			local_40.field_0.flag6 = true;
			if (function_1a80e0(local_23, 0x4c, (s_slot *)&local_40.field_0, 1))
			{
				local_3++;
				local_4--;
			}
		}
		bit_vector_set(local_0, local_13, true);
	}
	return local_3;
}
