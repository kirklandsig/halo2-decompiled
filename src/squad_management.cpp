#include "base_definitions.h"
#include "slot_handler.h"
#include "globals.h"
#include "squads.h"
#include "aim_assist_and_behavior_choice.h"
#include <math.h>
#include <string.h>
#include "object_iterator.h"
#include "unit_requests.h"
#include "vector_magnitudes.h"
#include "data_iterator.h"
#include "props.h"

// @flags /O2 /Gr /arch:SSE

struct s_scenario_identifier_ab;
void *__stdcall scenario_find_placed_object(s_scenario_identifier_ab const *identifier, long *index_out);

// Finds the vehicle with the requested scenario placement index or returns -1.
// @retail 0x201330
long squad_find_placed_vehicle(short placement_index)
{
	long result = NONE;
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	state.iterator.signature = 0x86868686;
	state.iterator.type_mask = 2;
	state.iterator.flags = 0;
	state.iterator.index = 0;
	state.iterator.object_index = NONE;
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long index;
		if (scenario_find_placed_object((s_scenario_identifier_ab const *)((byte *)state.object + 0xa4), &index) && index == placement_index)
		{
			result = state.iterator.object_index;
			break;
		}
	}
	return result;
}

extern s_flag_bits g_actor_behavior_default_types;

long character_general_settings_get(long index);
/* external linkage: machine 1's actor_initialize_unit_controller reads this table too */
extern __declspec(align(8)) short const g_actor_default_team_table[20] =
{
	3, 7, 3, 3, 3, 3, 1, 2, 2, 4, 4, 4, 5, 5, -1, 3, 7, 7, 7, 4
};

// Allocates a squad record and initialises it from its definition.
// @retail 0x200c20
void squad_create_from_definition(byte const *definition)
{
	long index = record_pool_allocate(g_squads);
	s_squad_datum *squad = squad_get(index);
	*(word *)((byte *)squad + 2) = 0;
	if (*(dword const *)(definition + 0x20) & 0x100)
		squad->is_blind = true;
	else
		squad->is_blind = false;
	if (*(dword const *)(definition + 0x20) & 0x200)
		squad->is_deaf = true;
	else
		squad->is_deaf = false;
	squad->first_actor_index = NONE;
	squad->first_vehicle_index = NONE;
	*(long *)((byte *)squad + 0x78) = NONE;
	*(short *)((byte *)squad + 0x7c) = 0;
	*((byte *)squad + 0x26) = 0;
	*(short *)((byte *)squad + 0x2a) = NONE;
	*(short *)((byte *)squad + 0x62) = NONE;
	*(short *)((byte *)squad + 0x64) = NONE;
	*(long *)((byte *)squad + 0x80) = NONE;
	*(long *)((byte *)squad + 0x2c) = NONE;
	*(long *)((byte *)squad + 0x5c) = NONE;
	squad->spawn_count = 0;
	*((byte *)squad + 0x60) = 0;
	*(long *)((byte *)squad + 0x6c) = *(short const *)(definition + 0x26);
	squad->next_squad_index = NONE;
	*(short *)((byte *)squad + 0x7e) = NONE;
	memset((byte *)squad + 0x84, 0xff, 5 * sizeof(long));
	*((byte *)squad + 0x76) = definition[0x24];
	if (!*((byte *)squad + 0x76))
	{
		short palette_index = *(short const *)(definition + 0x36);
		byte *scenario = (byte *)g_scenario;
		if (palette_index >= 0 && palette_index < *(long *)(scenario + 0x178))
		{
			long *palette = (long *)(*(byte **)(scenario + 0x17c) + palette_index * 8);
			if (palette[1] != NONE)
			{
				byte *tag = g_tag_instances[palette[1] & 0xffff].bytes;
				long unit_index = *(long *)(tag + 0x10);
				if (unit_index != NONE)
					*((byte *)squad + 0x76) = g_tag_instances[unit_index & 0xffff].bytes[0xc0];
				else
				{
					unit_index = *(long *)(tag + 0x18);
					if (unit_index != NONE)
						*((byte *)squad + 0x76) = g_tag_instances[unit_index & 0xffff].bytes[0xc0];
				}
				if (!*((byte *)squad + 0x76))
				{
					byte *properties = (byte *)character_general_settings_get(palette[1]);
					if (properties)
					{
						short type = *(short *)(properties + 4);
						if (type >= 0 && type < 20)
							*((byte *)squad + 0x76) = (byte)g_actor_default_team_table[type];
					}
				}
			}
		}
	}
}

void record_pool_release_all(s_record_pool *data);
void squad_build_group_hierarchy(void);

// Resets both pools, creates the squads and groups defined in the scenario and links their hierarchy.
// @retail 0x200b30
void squad_load_scenario_definitions(void)
{
	byte *scenario = (byte *)g_scenario;
	g_squads->valid = true;
	record_pool_release_all(g_squads);
	g_squad_groups->valid = true;
	record_pool_release_all(g_squad_groups);
	for (short i = 0; i < *(long *)(scenario + 0x160); i++)
		squad_create_from_definition(*(byte **)(scenario + 0x164) + i * 0x74);
	for (short i = 0; i < *(long *)(scenario + 0x158); i++)
	{
		byte *definition = *(byte **)(scenario + 0x15c) + i * 0x24;
		long index = record_pool_allocate(g_squad_groups);
		byte *group = (byte *)squad_group_get(index);
		*(long *)(group + 0xc) = NONE;
		*(long *)(group + 4) = NONE;
		*(long *)(group + 8) = NONE;
		*(short *)(group + 0x14) = NONE;
		*(short *)(group + 0x24) = NONE;
		*(short *)(group + 0x26) = NONE;
		group[0x28] = 0;
		*(short *)(group + 0x2a) = NONE;
		*(short *)(group + 0x2c) = NONE;
		*(short *)(group + 0x34) = 0;
		group[0x23] = 0;
		*(long *)(group + 0x10) = *(short *)(definition + 0x20);
		*(long *)(group + 0xc) = NONE;
	}
	squad_build_group_hierarchy();
}

struct s_squad_activity_flags
{
	byte unknown00[2];
	word unused : 7;
	word active : 1;
	word remaining : 8;
};

// Allocates the squad and squad group pools and enables all behavior types in the default mask.
// @retail 0x200930
void squad_storage_initialize(void)
{
	memset(&g_actor_behavior_default_types, 0xff, sizeof(g_actor_behavior_default_types));
	g_squads = data_new_inlined("squad", 335, sizeof(s_squad_datum), 0, g_game_state_allocator);
	g_squad_groups = data_new_inlined("squad group", 100, sizeof(s_squad_group_datum), 0, g_game_state_allocator);
}

// Marks a group active if a squad or child group beneath it is active.
// @retail 0x202420
void __stdcall squad_group_propagate_activity(long group_index)
{
	long const *group_reference = &group_index;
	s_squad_group_datum *group = squad_group_get(*group_reference);
	bool active = false;
	for (long child = group->first_child_index; child != NONE; )
	{
		squad_group_propagate_activity(child);
		s_squad_group_datum *child_group = squad_group_get(child);
		active |= *(bool *)((byte *)child_group + 0x22);
		child = child_group->next_sibling_index;
	}
	for (long index = group->first_squad_index; index != NONE; )
	{
		s_squad_datum *squad = squad_get(index);
		active |= (bool)((((dword)*(short *)((byte *)squad + 2)) >> 7) & 1);
		index = squad->next_squad_index;
	}
	if (active && !*(bool *)((byte *)group + 0x22))
		*(bool *)((byte *)squad_group_get(*group_reference) + 0x22) = true;
}

struct s_squad_group_totals
{
	byte unknown00[4];
	long first_child_index;
	long first_squad_index;
	long next_sibling_index;
	byte unknown10[0x24 - 0x10];
	short count;
	short actor_count;
	byte active;
	byte unknown29;
	short initial_count;
	short remaining_count;
	byte unknown2e[2];
	real average;
	short maximum;
	byte unknown36[2];
};

struct s_squad_count_flags
{
	byte unused : 4;
	byte active : 1;
	byte remaining : 3;
};

// Combines member counts, combat activity, average health and maximum alertness across a group and its children.
// @retail 0x202570
void __stdcall squad_group_aggregate_statistics(long group_index)
{
	s_squad_group_totals *group = (s_squad_group_totals *)squad_group_get(group_index);
	byte active = 0;
	short count = 0;
	short remaining_count = 0;
	group->maximum = 0;
	group->actor_count = 0;
	real weighted_sum = 0.0f;
	for (long child_index = group->first_child_index; child_index != NONE; )
	{
		squad_group_aggregate_statistics(child_index);
		s_squad_group_totals *child = (s_squad_group_totals *)squad_group_get(child_index);
		count += child->count;
		remaining_count += child->remaining_count;
		active |= child->active;
		if (child->maximum > group->maximum)
			group->maximum = child->maximum;
		group->actor_count += child->actor_count;
		if (child->actor_count > 0)
			weighted_sum += child->actor_count * child->average;
		child_index = child->next_sibling_index;
	}
	for (long squad_index = group->first_squad_index; squad_index != NONE; )
	{
		s_squad_datum *squad = squad_get(squad_index);
		count += squad->unit_count;
		remaining_count += squad->combatant_count;
		active |= (*(signed char const *)((byte const *)squad + 2) & 0x10) != 0;
		group->actor_count += squad->actor_count;
		if (squad->actor_count > 0)
			weighted_sum += squad->actor_count * squad->average_vitality;
		short maximum = *(signed char *)((byte *)squad + 0x26);
		if (maximum > group->maximum)
			group->maximum = maximum;
		squad_index = squad->next_squad_index;
	}
	group->average = group->actor_count > 0 ? weighted_sum / group->actor_count : 0.0f;
	if ((group->remaining_count == NONE || group->remaining_count == 0) && remaining_count > 0)
	{
		if (group->count == NONE)
			group->initial_count = count;
		else
			group->initial_count = group->count;
	}
	group->count = count;
	group->remaining_count = remaining_count;
	group->active = active;
}

/* walks the squad groups of g_squad_groups, only while the ai is active */
struct s_group_datum_walk
{
	s_data_datum_iterator iterator;
	long group_index;
};

static inline void group_datum_walk_new(s_group_datum_walk *walk)
{
	if (g_ai_shared_state->active)
	{
		walk->iterator.data = g_squad_groups;
		walk->iterator.index = NONE;
		walk->iterator.datum_index = NONE;
	}
}

/* the next squad group while the ai is active, or NULL */
PRIVATE __forceinline s_squad_group_datum *group_datum_walk_next(s_group_datum_walk *walk, bool active)
{
	s_squad_group_datum *group = NULL;

	if (active)
	{
		if (data_datum_iterator_next_inlined(&walk->iterator))
			group = (s_squad_group_datum *)walk->iterator.datum;
		walk->group_index = walk->iterator.datum_index;
	}
	return group;
}

/* runs squad_group_propagate_activity for each squad group without a parent */
// @retail 0x202370
void squad_update_group_activity(void)
{
	s_group_datum_walk groups;
	group_datum_walk_new(&groups);
	s_squad_group_datum *group;
	while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
	{
		if (group->parent_index == NONE)
			squad_group_propagate_activity(groups.group_index);
	}
}

/* runs squad_group_aggregate_statistics for each squad group without a parent */
// @retail 0x2024c0
void squad_update_group_totals(void)
{
	s_group_datum_walk groups;
	group_datum_walk_new(&groups);
	s_squad_group_datum *group;
	while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
	{
		if (group->parent_index == NONE)
			squad_group_aggregate_statistics(groups.group_index);
	}
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long object_get_root(long object_index);

struct s_actor_response_flags
{
	dword unused : 1;
	dword disabled : 1;
	dword remaining : 30;
};

// Counts impacts that fall short of the current target and reduces the count for hits or longer shots.
// @retail 0x200240
void actor_on_projectile_impact(long object_index, long target_index)
{
	byte *object = *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
	byte *definition = g_tag_instances[*(long *)object & 0xffff].bytes;
	if (!TEST_FIELD_BIT(((s_actor_response_flags *)(definition + 0xbc))->disabled))
	{
		byte *owner = (byte *)object_try_get(*(long *)(object + 0x140), NONE);
		if (owner && !*(byte *)(owner + 0xaa))
		{
			long actor_index = *(long *)(owner + 0x12c);
			if (actor_index != NONE)
			{
				byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
				if (!*(bool *)(actor + 0x714) && *(long *)(actor + 0x718) > 0 && *(short *)(actor + 0x722) == 1)
				{
					long reference = *(long *)(actor + 0x724);
					if (reference != NONE && g_game_time_globals->game_time - *(long *)(actor + 0x718) >= *(short *)(object + 0x1aa))
					{
						long root;
						if (!(*(real *)(object + 0x168) + 0.5f > *(real *)(actor + 0x71c)) &&
							(!object_try_get(target_index, NONE) ||
							(root = object_get_root(*(long *)(g_prop_references->data + (reference & 0xffff) * 0x3c + 0x20)), object_get_root(target_index) != root)))
						{
							++*(short *)(actor + 0x720);
						}
						else
						{
							*(short *)(actor + 0x720) -= 2;
							if (*(short *)(actor + 0x720) < 0)
								*(short *)(actor + 0x720) = 0;
						}
					}
				}
			}
		}
	}
}

struct s_actor_limit_view
{
	byte unknown000[0x706];
	short blocked_ticks;
	byte unknown708[0x720 - 0x708];
	short short_impact_count;
	byte unknown722[0x888 - 0x722];
};

struct s_actor_channel_view
{
	byte unknown000[0x18];
	long object_index;
	byte unknown01c[0x6ce - 0x1c];
	short channel;
	byte unknown6d0[0x888 - 0x6d0];
};

void unit_animation_channel_blend_set(long object_index, short channel, real value, real time);

// Blends the unit into the selected animation channel and stores its duration on the actor.
// @retail 0x20d870
void actor_blend_dialogue_animation(long actor_index, short channel, short value)
{
	s_actor_channel_view *actor = &((s_actor_channel_view *)g_actors->data)[actor_index & 0xffff];
	if (channel >= 0 && channel < 13)
	{
		unit_animation_channel_blend_set(actor->object_index, channel, 1.0f, 0.5f);
		actor->channel = value;
	}
}

struct s_squad_definition_view
{
	byte unknown00[0x2a];
	short definition_index;
};

struct s_squad_definition_entry
{
	byte data[0x7c];
};

struct s_squad_definition_table_view
{
	byte unknown000[0x244];
	s_squad_definition_entry *entries;
};

struct s_squad_iterator
{
	short squad_index;
	short current;
	short next;
	short palette_index;
	short flags;
	bool uses_vehicle_areas;
	bool flag_b;
	bool ignores_vehicle_filter;
	byte unknown0d[3];
	s_squad_definition_entry *definition;
};

s_squad_definition_entry *squad_get_order_definition(s_squad_definition_view const *squad);

/* one candidate of a squad definition's selection blocks */
struct s_squad_selection
{
	short type;
	short unknown02;
	short palette_index;
	short entry_index;
};

// Starts a filtered area search using orders, a linked squad or the default area palette.
// @retail 0x204ec0
void squad_begin_area_search(s_squad_iterator *iterator, short squad_index, short flags, short mode)
{
	s_squad_datum *squad;
	s_squad_definition_entry *definition;
	for (;;)
	{
		if (squad_index == NONE)
		{
			iterator->next = NONE;
			return;
		}
		squad = squad_get((word)squad_index);
		definition = squad_get_order_definition((s_squad_definition_view const *)squad);
		if (!definition || !(definition->data[0x24] & 0x20) || *(short *)(definition->data + 0x4e) == NONE)
			break;
		squad_index = *(short *)(definition->data + 0x4e);
	}
	iterator->definition = definition;
	iterator->current = NONE;
	iterator->next = 0;
	iterator->squad_index = squad_index;
	if (definition)
	{
		iterator->palette_index = NONE;
		if ((flags & 4) && !(flags & 1))
		{
			bool alternate = *(bool *)((byte *)squad + 0x60);
			long *count_slot;
			if (alternate) count_slot = (long *)(definition->data + 0x5c);
			else count_slot = (long *)(definition->data + 0x54);
			bool found = false;
			for (short index = 0; index < *count_slot; index++)
			{
				s_squad_selection *selection;
				if (!alternate) selection = &(*(s_squad_selection **)(definition->data + 0x58))[index];
				else selection = &(*(s_squad_selection **)(definition->data + 0x60))[index];
				if (selection->type == 2)
				{
					found = true;
					break;
				}
			}
			if (!found)
				flags |= 1;
		}
	}
	else
	{
		byte *scenario = (byte *)g_scenario;
		byte *entry = *(byte **)(scenario + 0x164) + (word)squad_index * 0x74;
		iterator->palette_index = *(short *)(entry + 0x38);
		if (*(short *)(entry + 0x38) == NONE)
			iterator->next = NONE;
		else
		{
			byte *palette = *(byte **)(scenario + 0x16c) + (word)iterator->palette_index * 0x38;
			if (*(long *)(palette + 0x30) > 0)
				iterator->next = 0;
			else
				iterator->next = NONE;
		}
	}
	iterator->flags = flags;
	iterator->flag_b = false;
	iterator->uses_vehicle_areas = false;
	iterator->ignores_vehicle_filter = false;
	if (mode == 2)
		iterator->ignores_vehicle_filter = true;
	else if (mode == 1)
		iterator->uses_vehicle_areas = true;
}

struct s_squad_object_state
{
	byte unknown000[0x10a];
	word unknown_bits : 2;
	word blocked : 1;
	word unused_bits : 13;
	byte unknown10c[0x346 - 0x10c];
	short state_offset;
};

struct s_squad_object_header
{
	byte unknown00[8];
	s_squad_object_state *object;
};

struct s_squad_vehicle_view
{
	byte unknown000[0x3a0];
	long squad_index;
	long next;
};

struct s_squad_vehicle_header
{
	byte unknown00[8];
	s_squad_vehicle_view *object;
};

// Unlinks the vehicle from the squad list and clears its squad index.
// @retail 0x201a50
void squad_unlink_vehicle_member(long squad_index, long object_index)
{
	long *link = &squad_get(squad_index)->first_vehicle_index;
	while (*link != NONE)
	{
		long current = *link;
		s_squad_vehicle_view *object = ((s_squad_vehicle_header *)g_object_headers->data)[current & 0xffff].object;
		if (current == object_index)
		{
			*link = object->next;
			((s_squad_vehicle_header *)g_object_headers->data)[object_index & 0xffff].object->squad_index = NONE;
			break;
		}
		link = &object->next;
	}
}

struct s_squad_object_extra
{
	byte unknown00[8];
	dword unknown_bits : 18;
	dword blocked : 1;
	dword unused_bits : 13;
};

PRIVATE inline void squad_actor_begin_inline(s_squad_actor_iterator *iterator, long squad_index)
{
	if (g_ai_shared_state->active)
	{
		iterator->squad_index = squad_index;
		iterator->actor_index = NONE;
		iterator->next_actor_index = squad_index == NONE ? g_ai_shared_state->first_unassigned_actor_index : squad_get(squad_index)->first_actor_index;
	}
}

PRIVATE __forceinline s_actor_datum *squad_actor_next_inline(s_squad_actor_iterator *iterator)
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

bool actor_can_activate(long actor_index);

PRIVATE inline s_actor_datum *squad_activation_next_actor(s_squad_actor_iterator *iterator)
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

// Checks whether any current or temporarily unassigned squad member can activate.
// @retail 0x204390
bool squad_can_activate(long squad_index)
{
	bool result = false;
	s_squad_actor_iterator iterator;
	squad_actor_begin_inline(&iterator, squad_index);
	while (squad_activation_next_actor(&iterator))
	{
		if (actor_can_activate(iterator.actor_index))
		{
			result = true;
			goto done;
		}
	}
	for (long index = g_ai_shared_state->first_unassigned_actor_index; index != NONE; )
	{
		s_record_pool *local_0 = g_actors;
		s_actor_datum *actor = &((s_actor_datum *)local_0->data)[index & 0xffff];
		long source_squad = *(long *)((byte *)actor + 0x34);
		if (source_squad == squad_index && actor_can_activate(index))
		{
			result = true;
			goto done;
		}
		index = actor->next_actor_index;
	}
done:
	return result;
}

// Checks whether fire has been blocked for over a second or the count of short impacts exceeds six.
// @retail 0x2003a0
long actor_has_obstructed_fire(long actor_index)
{
	s_actor_limit_view *actor = &((s_actor_limit_view *)g_actors->data)[actor_index & 0xffff];
	return actor->blocked_ticks > g_game_time_globals->ticks_per_second || actor->short_impact_count > 6;
}

// Checks that the vehicle is alive and has no squad spawn action in progress.
// @retail 0x2013c0
bool squad_can_spawn_from_vehicle(long object_index)
{
	bool result = true;
	s_squad_object_state *object = ((s_squad_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (TEST_FIELD_BIT(object->blocked) || TEST_FIELD_BIT(((s_squad_object_extra *)((byte *)object + object->state_offset))->blocked))
		result = false;
	return result;
}

struct s_squad_placement_entry
{
	byte unknown00[0x2a];
	word vehicle_seat_mode;
	byte unknown2c[0x3c - 0x2c];
	short placement_index;
	byte unknown3e[2];
	char command_script_name[32];
	short command_script_index;
	byte unknown62[2];
};
typedef char assert_placement_entry_size[(sizeof(s_squad_placement_entry) == 0x64) ? 1 : -1];
typedef char assert_placement_entry_field2a[(offsetof(s_squad_placement_entry, vehicle_seat_mode) == 0x2a) ? 1 : -1];
typedef char assert_placement_entry_alignment[(__alignof(s_squad_placement_entry) == 2) ? 1 : -1];

struct s_squad_placement_definition
{
	byte unknown00[0x48];
	long count;
	s_squad_placement_entry *entries;
	char command_script_name[32];
	short command_script_index;
	byte unknown72[2];
};

struct s_squad_placement_table
{
	byte unknown000[0x164];
	s_squad_placement_definition *squads;
	byte unknown168[0x1b8 - 0x168];
	long script_count;
	byte *scripts;
};

PRIVATE inline bool placement_bit(dword const *bits, short index)
{
	return (bits[index >> 5] & (1 << (index & 31))) != 0;
}

PRIVATE inline short placement_priority(s_squad_placement_entry *entry)
{
	return (*((byte *)entry + 0x1c) & 8) ? 100 : *(short *)((byte *)entry + 0x2a);
}

/* bit index of a placement in a squad's bit vector */
static inline bool squad_is_placement_marked(dword const *bits, long index)
{
	return (bits[index >> 5] & (1 << (index & 31))) != 0;
}

/* a placement's priority, as an if/else */
static inline short squad_get_placement_priority(s_squad_placement_entry *entry)
{
	if (*((byte *)entry + 0x1c) & 8)
		return 100;
	return *(short *)((byte *)entry + 0x2a);
}

// Picks randomly among the highest-priority available placements and marks the chosen one as used.
// @retail 0x2039d0
short squad_choose_spawn_placement(long squad_index, dword *available, dword const *blocked)
{
	short result = NONE;
	s_squad_placement_definition *squad;
	short maximum;
	short maximum_count;
	long index = squad_index & 0xffff;
	for (;;)
	{
		squad = &((s_squad_placement_table *)g_scenario)->squads[index];
		maximum = NONE;
		maximum_count = 0;
		short available_count = 0;
		short blocked_count = 0;
		for (short i = 0; i < squad->count; i++)
		{
			if (squad_is_placement_marked(blocked, i))
				blocked_count++;
			else if (squad_is_placement_marked(available, i))
			{
				short priority = placement_priority(&squad->entries[i]);
				available_count++;
				if (priority > maximum)
				{
					maximum = priority;
					maximum_count = 1;
				}
				else if (priority == maximum)
					maximum_count++;
			}
		}
		if (blocked_count == squad->count)
			goto done;
		if (!available_count && squad->count > 0)
			memset(available, 0xff, ((squad->count + 31) >> 5) * sizeof(dword));
		else
			break;
	}
	if (!maximum_count)
		goto done;
	short choice;
	if (maximum_count > 1)
	{
		g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
		choice = (short)(((g_random_seeds->deterministic_seed >> 16) * maximum_count) >> 16);
	}
	else
		choice = 0;
	short found = 0;
	for (short i = 0; i < squad->count; i++)
	{
		if (squad_is_placement_marked(available, i) && !squad_is_placement_marked(blocked, i) && squad_get_placement_priority(&squad->entries[i]) == maximum)
		{
			if (found == choice)
			{
				available[i >> 5] &= ~(1 << (i & 31));
				result = i;
				goto done;
			}
			found++;
		}
	}
done:
	return result;
}

// Returns the next eligible area from the target list, orders or default palette and saves its palette index.
// @retail 0x205010
short squad_find_next_area(s_squad_iterator *iterator)
{
	short result = NONE;
	if (iterator->next != NONE)
	{
		byte *squad = (byte *)squad_get((word)iterator->squad_index);
		if (*(long *)(squad + 0x80) != NONE)
		{
			if (*(signed char *)(squad + 0x30) >= 0)
			{
				while (iterator->next != NONE)
				{
					short palette_index = *(short *)(squad + iterator->next * 4 + 0x32);
					short entry_index = *(short *)(squad + iterator->next * 4 + 0x34);
					byte *palette = *(byte **)((byte *)g_scenario + 0x16c) + (word)palette_index * 0x38;
					byte *entry = *(byte **)(palette + 0x34) + entry_index * 0x88;
					iterator->next++;
					if (iterator->next >= *(signed char *)(squad + 0x30))
						iterator->next = NONE;
					if (iterator->ignores_vehicle_filter || (*(dword *)(entry + 0x20) & 1) == iterator->uses_vehicle_areas)
					{
						iterator->palette_index = palette_index;
						result = entry_index;
						break;
					}
				}
			}
		}
		else
		{
			s_squad_definition_entry *definition = iterator->definition;
			if (definition)
			{
				long *count_slot;
				if (squad[0x60]) count_slot = (long *)(definition->data + 0x5c);
				else count_slot = (long *)(definition->data + 0x54);
				if (*count_slot > 0)
				{
					while (iterator->next != NONE)
					{
						s_squad_selection *selection;
						if (!squad[0x60]) selection = &(*(s_squad_selection **)(definition->data + 0x58))[iterator->next];
						else selection = &(*(s_squad_selection **)(definition->data + 0x60))[iterator->next];
						iterator->next++;
						if (iterator->next >= *count_slot)
							iterator->next = NONE;
						if (iterator->flags & (1 << selection->type))
						{
							short palette_index = selection->palette_index;
							byte *scenario = (byte *)g_scenario;
							if (palette_index >= 0 && palette_index < *(long *)(scenario + 0x168))
							{
								byte *palette = *(byte **)(scenario + 0x16c) + (word)palette_index * 0x38;
								short entry_index = selection->entry_index;
								if (entry_index >= 0 && entry_index < *(long *)(palette + 0x30))
								{
									byte *entry = *(byte **)(palette + 0x34) + entry_index * 0x88;
									if (iterator->ignores_vehicle_filter || (*(dword *)(entry + 0x20) & 1) == iterator->uses_vehicle_areas)
									{
										iterator->palette_index = palette_index;
										result = entry_index;
										break;
									}
								}
							}
						}
					}
				}
			}
			else
			{
				while (iterator->next != NONE)
				{
					byte *palette = *(byte **)((byte *)g_scenario + 0x16c) + (word)iterator->palette_index * 0x38;
					short entry_index = iterator->next;
					if (entry_index < 0 || entry_index >= *(long *)(palette + 0x30))
					{
						iterator->next = NONE;
						result = NONE;
						break;
					}
					byte *entry = *(byte **)(palette + 0x34) + entry_index * 0x88;
					iterator->next++;
					palette = *(byte **)((byte *)g_scenario + 0x16c) + (word)iterator->palette_index * 0x38;
					if (iterator->next >= *(long *)(palette + 0x30))
						iterator->next = NONE;
					if (iterator->ignores_vehicle_filter || (*(dword *)(entry + 0x20) & 1) == iterator->uses_vehicle_areas)
					{
						result = entry_index;
						break;
					}
				}
			}
		}
	}
	iterator->current = result;
	return result;
}

long command_script_replace_queue(long actor_index, short script_index, long thread_index);

PRIVATE __forceinline short squad_valid_command_script(s_squad_placement_table *scenario, short const &index, char const *name)
{
	if (index >= 0 && index < scenario->script_count)
	{
		char const *string = name;
		unsigned long length = 0;
		while (length < 32 && *string++)
			length++;
		if (length > 0 && *(short *)(scenario->scripts + index * 0x28 + 0x20) == 5)
			return index;
	}
	return NONE;
}

// Starts the command script for the placement, falling back to the squad script.
// @retail 0x201b70
void squad_start_placement_script(long squad_index, short entry_index, long actor_index)
{
	s_squad_placement_definition *squad = &((s_squad_placement_table *)g_scenario)->squads[squad_index & 0xffff];
	s_squad_placement_entry *entry = &squad->entries[entry_index];
	short script_index = squad_valid_command_script((s_squad_placement_table *)g_scenario, entry->command_script_index, entry->command_script_name);
	if (script_index == NONE)
		script_index = squad_valid_command_script((s_squad_placement_table *)g_scenario, squad->command_script_index, squad->command_script_name);
	if (script_index != NONE)
		command_script_replace_queue(actor_index, script_index, NONE);
}

PRIVATE __forceinline s_squad_placement_entry *squad_placement_entry(s_squad_placement_definition *squad, long index)
{
	return &squad->entries[index];
}

// Checks that a placement with a vehicle reference has an available vehicle.
// @retail 0x201400
bool squad_is_placement_available(long squad_index, short entry_index)
{
	s_squad_placement_definition *squad = &((s_squad_placement_table *)g_scenario)->squads[squad_index & 0xffff];
	bool result = true;
	if (entry_index >= 0 && entry_index < squad->count)
	{
		s_squad_placement_entry *entry = &squad->entries[entry_index];
		if (entry->placement_index != NONE)
		{
			long object_index = squad_find_placed_vehicle(entry->placement_index);
			if (object_index != NONE)
				result = squad_can_spawn_from_vehicle(object_index);
			else
				result = false;
		}
	}
	return result;
}

// Marks spawn points whose required vehicles are missing or unavailable.
// @retail 0x201460
void squad_mark_unavailable_placements(long squad_index, dword *unavailable)
{
	s_squad_placement_definition *squad = &((s_squad_placement_table *)g_scenario)->squads[squad_index & 0xffff];
	for (short i = 0; i < squad->count; i++)
	{
		s_squad_placement_entry *entry = &squad->entries[i];
		if (entry->placement_index != NONE)
		{
			long object_index = squad_find_placed_vehicle(entry->placement_index);
			if (object_index == NONE || !squad_can_spawn_from_vehicle(object_index))
				unavailable[i >> 5] |= 1 << (i & 0x1f);
		}
	}
}

// Checks whether every squad member has reached its assigned position.
// @retail 0x203240
bool squad_is_in_position(long squad_index)
{
	bool result = true;
	s_squad_actor_iterator iterator;
	squad_actor_begin_inline(&iterator, squad_index);
	s_actor_datum *actor;
	while (result && (actor = squad_actor_next_inline(&iterator)) != NULL)
		result &= *(bool *)&actor->status_flags[3];
	return result;
}

// Checks whether every actor in the squad has a vehicle.
// @retail 0x2032b0
bool squad_is_fully_mounted(long squad_index)
{
	bool result = true;
	s_squad_actor_iterator iterator;
	squad_actor_begin_inline(&iterator, squad_index);
	s_actor_datum *actor;
	while (result && (actor = squad_actor_next_inline(&iterator)) != NULL)
		result &= actor->vehicle_index != NONE;
	return result;
}

// Returns the current scenario order definition or null if the squad has no orders.
// @retail 0x203330
s_squad_definition_entry *squad_get_order_definition(s_squad_definition_view const *squad)
{
	if (squad->definition_index != NONE)
		return &((s_squad_definition_table_view *)g_scenario)->entries[squad->definition_index];
	return NULL;
}

// Detaches the actor from its squad and decrements the member count unless asked to preserve it.
// @retail 0x203ed0
void squad_remove_actor(long actor_index, bool keep_count)
{
	if (g_ai_shared_state->active)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		if (actor->squad_index != NONE)
		{
			s_squad_datum *squad = squad_get(actor->squad_index);
			long *link = &squad->first_actor_index;
			long current = *link;
			while (current != actor_index)
			{
				link = &actor_datum_get(current)->next_actor_index;
				current = *link;
			}
			*link = actor->next_actor_index;
			if (!keep_count)
				squad->actor_count--;
			actor->next_actor_index = NONE;
			actor->squad_index = NONE;
			((byte *)squad)[3] |= 1;
		}
	}
}

void actor_release_position_claims(long actor_index, bool conditional);

// Adds the actor to the unassigned list, records the time and clears its firing positions.
// @retail 0x203f60
void actor_add_to_unassigned_list(long actor_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		actor->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
		g_ai_shared_state->first_unassigned_actor_index = actor_index;
		actor->is_unassigned = true;
		*(long *)((byte *)actor + 0x14) = g_game_time_globals->game_time;
		actor_release_position_claims(actor_index, false);
	}
}

bool actor_is_in_active_clusters(long actor_index, dword const *clusters);

// Checks whether any squad member has an eligible unit or swarm in the given clusters.
// @retail 0x202310
bool __stdcall squad_has_actor_in_clusters(long squad_index, dword const *clusters, long cluster_count)
{
    long const *local_0 = &cluster_count;
    (void)local_0;
	bool result = false;
	long actor_index = squad_get(squad_index)->first_actor_index;
	while (actor_index != NONE)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		result = actor_is_in_active_clusters(actor_index, clusters);
		if (result)
			break;
		actor_index = actor->next_actor_index;
	}
	return result;
}

// Unlinks the actor from the unassigned list and clears its list flags.
// @retail 0x203fb0
void actor_remove_from_unassigned_list(long actor_index)
{
	if (g_ai_shared_state->active)
	{
		s_actor_datum *actor = actor_datum_get(actor_index);
		long *link = &g_ai_shared_state->first_unassigned_actor_index;
		long current = *link;
		while (current != actor_index)
		{
			link = &actor_datum_get(current)->next_actor_index;
			current = *link;
		}
		*link = actor->next_actor_index;
		actor->is_unassigned = false;
		actor->next_actor_index = NONE;
		actor->flag00b = false;
	}
}

void squad_group_append_squad(long group_index, long squad_index);

struct s_squad_tree_group_definition
{
	byte unknown00[0x20];
	short parent;
	byte unknown22[2];
};

struct s_squad_tree_squad_definition
{
	byte unknown00[0x26];
	short parent;
	byte unknown28[0x74 - 0x28];
};

struct s_squad_tree_definition
{
	byte unknown000[0x158];
	long group_count;
	s_squad_tree_group_definition *groups;
	long squad_count;
	s_squad_tree_squad_definition *squads;
};

// Rebuilds the child group and squad lists from the parent indices in the scenario.
// @retail 0x2009d0
void squad_build_group_hierarchy(void)
{
	s_squad_tree_definition *definition = (s_squad_tree_definition *)g_scenario;
	s_record_pool *groups = g_squad_groups;
	s_record_pool *squads = g_squads;
	short i;
	for (i = 0; i < definition->group_count; i++)
	{
		s_squad_group_datum *group = &((s_squad_group_datum *)groups->data)[(word)i];
		group->first_child_index = NONE;
		group->first_squad_index = NONE;
		group->next_sibling_index = NONE;
		group->parent_index = definition->groups[(word)i].parent;
	}
	for (i = 0; i < definition->squad_count; i++)
	{
		s_squad_datum *squad = (&((s_squad_datum *)squads->data)[(word)i]);
		squad->next_squad_index = NONE;
		*(long *)squad->parent_group_index = definition->squads[(word)i].parent;
	}
	for (i = 0; i < definition->group_count; i++)
	{
		s_squad_group_datum *group = &((s_squad_group_datum *)groups->data)[(word)i];
		if (group->parent_index != NONE)
		{
			// unused: the release build keeps only the lookup (its check is compiled out)
			s_squad_group_datum *checked_parent = squad_group_get(group->parent_index);
			s_squad_group_datum *parent = squad_group_get(group->parent_index);
			long child = parent->first_child_index;
			if (child == NONE)
				parent->first_child_index = i;
			else
			{
				s_squad_group_datum *last;
				do
				{
					last = &((s_squad_group_datum *)groups->data)[child & 0xffff];
					child = last->next_sibling_index;
				} while (child != NONE);
				last->next_sibling_index = i;
			}
		}
	}
	for (i = 0; i < definition->squad_count; i++)
	{
		s_squad_datum *squad = squad_get(i);
		if (*(long *)squad->parent_group_index != NONE)
		{
			// unused: the release build keeps only the lookup (its check is compiled out)
			s_squad_group_datum *checked_group = squad_group_get(*(long *)squad->parent_group_index);
			#pragma inline_depth(0)
			squad_group_append_squad(*(long *)squad->parent_group_index, i);
			#pragma inline_depth()
		}
	}
}

// Adds a squad to the end of the member list of a squad group.
// @retail 0x205280
void squad_group_append_squad(long group_index, long squad_index)
{
	s_squad_group_datum *group = squad_group_get(group_index);
	long index = group->first_squad_index;
	if (index == NONE)
	{
		group->first_squad_index = squad_index;
	}
	else
	{
		s_squad_datum *squad;
		do
		{
			squad = squad_get(index);
			index = squad->next_squad_index;
		} while (index != NONE);
		squad->next_squad_index = (short)squad_index;
	}
}

// Walks up the parent chain to check whether the squad belongs to a given group.
// @retail 0x2052d0
bool squad_is_in_group(long squad_index, long group_index)
{
	bool result = false;
	long index = *(long *)squad_get(squad_index)->parent_group_index;
	while (index != NONE)
	{
		if (index == group_index)
		{
			result = true;
			break;
		}
		index = squad_group_get(index)->parent_index;
	}
	return result;
}

struct s_squad_record_iterator
{
	s_squad_datum *squad;
	s_record_pool_iterator records;
	long squad_index;
};

PRIVATE __forceinline s_squad_datum *next_squad_record(s_squad_record_iterator *iterator)
{
	s_squad_datum *result = NULL;
	if (g_ai_shared_state->active)
	{
		s_record_pool *records = iterator->records.data;
		long index = data_next_absolute_index_inlined(records, iterator->records.index + 1);
		if (index != NONE)
		{
			result = (s_squad_datum *)(records->data + records->size * index);
			iterator->records.index = index;
		}
		iterator->squad = result;
	}
	return result;
}

// Clears the target of every squad following the deleted object.
// @retail 0x205320
void __stdcall squad_on_object_deleted(long group_index)
{
	long const *group_reference = &group_index;
	s_squad_record_iterator iterator;
	if (g_ai_shared_state->active)
	{
		iterator.records.data = g_squads;
		iterator.records.index = NONE;
	}
	s_squad_datum *squad;
	while ((squad = next_squad_record(&iterator)) != NULL)
	{
		if (*(long *)((byte *)squad + 0x80) == *group_reference)
			*(long *)((byte *)squad + 0x80) = NONE;
	}
}

// Removes a vehicle from its previous squad and links it into the requested squad if given.
// @retail 0x201ad0
void squad_assign_vehicle(long squad_index, long object_index)
{
	s_squad_vehicle_view *object = (s_squad_vehicle_view *)object_get(object_index);
	if (object->squad_index != NONE)
		squad_unlink_vehicle_member(object->squad_index, object_index);
	if (squad_index != NONE)
	{
		s_squad_datum *squad = squad_get(squad_index);
		((s_squad_vehicle_view *)object_get(object_index))->next = squad_get(squad_index)->first_vehicle_index;
		squad->first_vehicle_index = object_index;
		if (!(squad_index & 0xffff0000))
			object->squad_index = (*(short *)squad << 16) | squad_index;
		else
			object->squad_index = squad_index;
	}
}

struct s_actor_position_state
{
	s_actor_position_state();
	volatile long flags;
	point3f position;
	short output_index;
	byte unknown12[2];
	real yaw;
	real pitch;
	long spawn_flags;
	short character_index;
	short main_armament_index;
	short backup_armament_index;
	byte unknown26[2];
	short vehicle_type_index;
	short seat_mode;
	short grenade_type;
	short creature_count;
	long unit_variant;
	long vehicle_variant;
	real initial_move_distance;
	short placement_index;
	short initial_action;
	byte command_script_name;
	byte unknown41[0x60 - 0x41];
	short command_script_index;
};

PRIVATE __forceinline void reset_actor_position(s_actor_position_state *state)
{
	state->flags = 0;
	state->position = *g_real_math_origin3d;
}

// @retail 0x200e60
s_actor_position_state::s_actor_position_state() : flags(0)
{
	s_actor_position_state *state = this;
	reset_actor_position(state);
	state->output_index = NONE;
	state->yaw = 0.0f;
	state->pitch = 0.0f;
	state->spawn_flags = 0;
	state->character_index = NONE;
	state->main_armament_index = NONE;
	state->backup_armament_index = NONE;
	state->vehicle_type_index = NONE;
	state->seat_mode = NONE;
	state->grenade_type = NONE;
	state->creature_count = 0;
	state->unit_variant = 0;
	state->vehicle_variant = 0;
	state->initial_move_distance = 0.0f;
	state->initial_action = 0;
	state->placement_index = NONE;
	state->command_script_index = NONE;
	state->command_script_name = 0;
}

// Adjusts the replacement chance for past squad and global results and records the outcome of the roll.
// @retail 0x203900
bool squad_roll_character_substitution(short squad_index, real probability)
{
	s_squad_datum *squad = squad_get((word)squad_index);
	real *global_balance = (real *)((byte *)g_ai_shared_state + 0x1c);
	real delta = *global_balance * (-1.0f / 3.0f);
	real correction = -*(real *)squad->substitution_balance;
	real adjustment = fabs(delta) > fabs(correction) ? delta : correction;
	bool result = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0) < adjustment + probability;
	real change = (real)result - probability;
	*(real *)squad->substitution_balance += change;
	*global_balance += change;
	return result;
}

// Deactivates the squad and its active members, recording the time and reducing the active actor count.
// @retail 0x203cc0
void squad_suspend_members(long squad_index)
{
	s_squad_activity_flags *squad = (s_squad_activity_flags *)squad_get(squad_index);
	squad->active = false;
	s_squad_actor_iterator iterator;
	squad_actor_begin_inline(&iterator, squad_index);
	s_actor_datum *actor;
	while ((actor = squad_actor_next_inline(&iterator)) != NULL)
	{
		if (*(bool *)((byte *)actor + 9))
		{
			actor = actor_datum_get(iterator.actor_index);
			if (*(bool *)((byte *)actor + 9))
			{
				*(bool *)((byte *)actor + 9) = false;
				*(long *)((byte *)actor + 0x10) = g_game_time_globals->game_time;
				(*(short *)((byte *)g_ai_shared_state + 0x36a))--;
			}
		}
	}
}

struct s_squad_difficulty_values
{
	long unknown00;
	real values_a[4];
	real values_b[4];
	real values_c[4];
};

long character_get_difficulty_values(long index);
#include "hud_messages.h"

// Determines whether to replace a character always, never or with a chance based on mode and difficulty.
// @retail 0x2036c0
void squad_get_character_substitution_chance(long definition_index, short mode, bool *enabled, bool *forced, real *value)
{
	s_squad_difficulty_values *data = (s_squad_difficulty_values *)character_get_difficulty_values(definition_index);
	if (data)
	{
		short difficulty = g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1;
		switch (mode)
		{
		case 4:
			if (data->values_c[difficulty] > 0.0f)
			{
				*enabled = false;
				*forced = true;
			}
			else
			{
				*enabled = true;
				*value = 0.0f;
			}
			break;
		case 1:
			*enabled = true;
			*value = data->values_a[difficulty];
			break;
		case 2:
			*enabled = true;
			*value = data->values_c[difficulty];
			break;
		case 3:
			*enabled = false;
			*forced = false;
			break;
		default:
			*enabled = true;
			*value = data->values_b[difficulty];
			break;
		}
	}
	else
	{
		*enabled = false;
		*forced = false;
	}
	if (g_current_game_options->state == 1 && g_campaign_modifiers_active[3])
	{
		*enabled = false;
		*forced = true;
	}
}


bool game_is_team_hostile(short team_a, short team_b);

bool path_node_point_to_world(short output_index, point3f const *point, point3f *out);

/* path_point_get_world_position and path_point_world_distance (src/vocalization_selection.cpp), which retail
   inlines in squad_get_nearest_area_distance */
PRIVATE __forceinline point3f *squad_area_get_world_point(s_path_node_position const *point, point3f *out)
{
    if (point->output_index != NONE)
    {
        if (!path_node_point_to_world(point->output_index, &point->point, out))
            *out = point->point;
    }
    else
    {
        *out = point->point;
    }

    return out;
}

PRIVATE __forceinline real squad_area_distance_to_center(s_path_node_position const *a, point3f const *b)
{
    real distance_squared;

    if (a->output_index == NONE)
    {
        vector3f v;
        vector3d_from_points3d(&a->point, b, &v);
        distance_squared = (v.k * v.k + v.i * v.i) + v.j * v.j;
    }
    else
    {
        point3f point;
        vector3f v;
        squad_area_get_world_point(a, &point);
        vector3d_from_points3d(&point, b, &v);
        distance_squared = (v.i * v.i + v.k * v.k) + v.j * v.j;
    }

    return (real)sqrt(distance_squared);
}

// Finds the distance to the nearest eligible squad area, returning zero if the actor is inside it.
// @retail 0x204950
real squad_get_nearest_area_distance(long squad_index, long actor_index, short mode)
{
    real result = 3.402823466e+38F;
    byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
    if (*(short *)((byte *)squad_get(squad_index) + 0x7e) == g_scenario_loaded_structure &&
        !game_is_team_hostile(*(short *)(actor + 0x24), (signed char)((byte *)squad_get(squad_index))[0x76]))
    {
        s_squad_iterator iterator;
        squad_begin_area_search(&iterator, (short)squad_index, 15, mode);
        while (squad_find_next_area(&iterator) != NONE)
        {
            byte *palette = *(byte **)((byte *)g_scenario + 0x16c) + (word)iterator.palette_index * 0x38;
            byte *entry = *(byte **)(palette + 0x34) + iterator.current * 0x88;
            real distance = squad_area_distance_to_center((s_path_node_position const *)(entry + 0x24), (point3f const *)(actor + 0x238)) -
                *(real *)(entry + 0x34);
            real clamped = 0.0f;
            if (distance > 0.0f)
                clamped = distance;
            if (clamped < result)
                result = clamped;
        }
    }
    return result;
}


PRIVATE __forceinline s_squad_datum *squad_find_next_allocated(s_squad_record_iterator *arg_0);

/* the squad nearest the actor by weighted distance, below 15: squads of another team count 1.333 times as far
   (those for which game_is_team_hostile(team, actor_team) is true are skipped), the actor's own squad 0.666 times;
   NONE when there is none */
// @retail 0x204b20
long actor_find_nearby_squad(long actor_index, short mode)
{
    byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
    real best = 15.0f;
    long result = NONE;
    s_squad_record_iterator iterator;
    if (g_ai_shared_state->active)
    {
        iterator.records.data = g_squads;
        iterator.records.index = NONE;
    }
    for (;;)
    {
        byte *squad = (byte *)squad_find_next_allocated(&iterator);
        if (!squad)
            break;
        long squad_index = iterator.squad_index;
        if (!(squad[2] & 0x80))
            continue;
        short team = (signed char)squad[0x76];
        short actor_team = *(short *)(actor + 0x24);
        real weight;
        if (team == actor_team)
            weight = 1.0f;
        else if (game_is_team_hostile(team, actor_team))
            continue;
        else
            weight = 1.333f;
        real distance = squad_get_nearest_area_distance(squad_index, actor_index, mode);
        if (distance < 3.402823466e+38F)
        {
            if (squad_index == *(long *)(actor + 0x28))
                weight *= 0.666f;
            distance *= weight;
            if (distance < best)
            {
                result = squad_index;
                best = distance;
            }
        }
    }
    return result;
}


#include "unit_requests.h"

struct s_time_entry;
struct s_player_request_globals;
extern s_player_request_globals *g_player_request_globals;
void player_request_history_record(s_time_entry *entries, short type, byte result);
void object_wake_with_parents(long object_index);
long object_get_controlling_parent(long object_index);
short squad_find_available_seat(long object_index, short mode, long *selected_object, short *occupied_count);

typedef bool (__stdcall *t_unit_request_proc)(long, s_unit_request *);
typedef bool (__stdcall *t_unit_request_update_proc)(long, long);
typedef void (__stdcall *t_unit_request_end_proc)(long, long);
struct s_unit_request_definition
{
    t_unit_request_proc perform;
    t_unit_request_update_proc update;
    t_unit_request_end_proc finished;
    t_unit_request_end_proc interrupted;
};
extern s_unit_request_definition *g_unit_request_definition_table[60];

PRIVATE inline byte *squad_transfer_object(long index)
{
    return *(byte **)(g_object_headers->data + (index & 0xffff) * 12 + 8);
}

PRIVATE __forceinline bool squad_transfer_request(long unit_index, long object_index, short seat)
{
    s_unit_request request;
    request.type = 0x1c;
    request.vehicle_entry.object_index = object_index;
    request.vehicle_entry.seat_index = seat;
    request.vehicle_entry.skips_entry_animation = true;
    request.vehicle_entry.forces_seat_entry = false;
    s_unit_request_definition *definition = g_unit_request_definition_table[0x1c];
    object_wake_with_parents(unit_index);
    bool result = definition->perform(unit_index, &request);
    if (unit_index != NONE)
    {
        byte *const &object = squad_transfer_object(unit_index);
        long player_index = *(long *)(object + 0x13c);
        if (player_index != NONE)
        {
            byte *const &player = g_player_records->data + (player_index & 0xffff) * 0x21c;
            short controller = *(short *)(player + 0x28);
            if (controller != NONE)
            {
/* retail calls the controller update out of line */
#pragma inline_depth(0)
                player_request_history_record((s_time_entry *)((byte *)g_player_request_globals + controller * 0x1b0 + 0x150),
                    (short)request.type, result);
#pragma inline_depth(255)
            }
        }
    }
    return result;
}

/* the next actor of a squad walk (the walk's current index is not kept) */
PRIVATE inline s_actor_datum *squad_transfer_next_actor(s_squad_actor_iterator *iterator)
{
    s_actor_datum *actor = NULL;
    if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
    {
        actor = actor_datum_get(iterator->next_actor_index);
        iterator->next_actor_index = actor->next_actor_index;
    }
    return actor;
}

// Tries to load the actors and vehicles of one squad into the vehicles of another.
// @retail 0x204010
void squad_board_transport_vehicles(long squad_index, long other_squad_index)
{
    (void)&other_squad_index;
    if (other_squad_index != NONE && squad_index != NONE)
    {
        s_squad_datum *squad = squad_get(squad_index);
        for (long vehicle_index = squad_get(other_squad_index)->first_vehicle_index; vehicle_index != NONE; )
        {
            byte *vehicle = squad_transfer_object(vehicle_index);
            byte *definition = g_tag_instances[*(long *)vehicle & 0xffff].bytes;
            for (long target = squad->first_vehicle_index; target != NONE; )
            {
                byte *target_vehicle = squad_transfer_object(target);
                short mode = 4 + (*(short *)(definition + 0x244) != 0);
                long selected = NONE;
                short seat = squad_find_available_seat(target, mode, &selected, NULL);
                if (seat != NONE && squad_transfer_request(vehicle_index, selected, seat))
                    break;
                target = *(long *)(target_vehicle + 0x3a4);
            }
            vehicle_index = *(long *)(vehicle + 0x3a4);
        }
        s_squad_actor_iterator iterator;
        squad_begin_member_walk(&iterator, other_squad_index);
        s_actor_datum *actor;
        while ((actor = squad_transfer_next_actor(&iterator)) != NULL)
        {
            long unit_index = actor->unit_index;
            byte *unit = squad_transfer_object(unit_index);
            long parent_index = *(long *)(unit + 0x14);
            if (parent_index != NONE)
            {
                byte *parent = squad_transfer_object(object_get_controlling_parent(parent_index));
                if (parent[0xaa] == 1 && (*(long *)(parent + 0x3a0) & 0xffff) != (other_squad_index & 0xffff))
                    unit_request_by_type(unit_index, 0x1e);
            }
            if (*(long *)(unit + 0x14) == NONE)
            {
                for (long target = squad->first_vehicle_index; target != NONE; )
                {
                    long selected = NONE;
                    byte *target_vehicle = squad_transfer_object(target);
                    short seat = squad_find_available_seat(target, 0, &selected, NULL);
                    if (seat != NONE && squad_transfer_request(actor->unit_index, selected, seat))
                        break;
                    target = *(long *)(target_vehicle + 0x3a4);
                }
            }
        }
    }
}


#include "path_point_positions.h"
extern s_reference g_ai_area_reference_none;
point3f *object_get_world_position(long object_index, point3f *point);
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);

/* fills the squad's area list around its target unit (a player's unit when the definition sets 0x10):
   up to ten areas whose reach covers the target, else the nearest one; the two area loops store that
   pair in opposite orders in retail, so each loop writes out its own test */
// @retail 0x204450
void squad_select_target_areas(long definition_index, long squad_index)
{
    byte *squad = (byte *)squad_get(squad_index);
    byte *definition = *(byte **)((byte *)g_scenario + 0x244) + definition_index * 0x7c;
    point3f point;
    if (definition[0x24] & 0x10)
    {
        long target = NONE;
        s_data_datum_iterator players;
        players.data = g_player_records;
        players.index = NONE;
        while (data_datum_iterator_next_inlined(&players))
        {
            long unit_index = *(long *)(players.datum + 0x2c);
            if (unit_index != NONE)
            {
                object_get_world_position(unit_index, &point);
                vector3f difference;
                vector3d_from_points3d(&point, (point3f *)(squad + 0x18), &difference);
                if (sqrt(length_sq3f(&difference)) < 3.402823466e+38F)
                    target = unit_index;
            }
        }
        *(long *)(squad + 0x80) = target;
    }
    if (*(long *)(squad + 0x80) != NONE)
    {
        s_reference best = g_ai_area_reference_none;
        real nearest = 3.402823466e+38F;
        squad[0x30] = 0;
        object_get_world_position(*(long *)(squad + 0x80), &point);
        byte *entries = squad[0x60] ? definition + 0x5c : definition + 0x54;
        if (*(long *)entries > 0)
        {
            for (short i = 0; i < *(long *)entries && (signed char)squad[0x30] < 10; i++)
            {
                byte *entry = !squad[0x60] ? *(byte **)(definition + 0x58) + i * 8 : *(byte **)(definition + 0x60) + i * 8;
                byte *scenario = (byte *)g_scenario;
                if (*(short *)(entry + 4) >= 0 && *(short *)(entry + 4) < *(long *)(scenario + 0x168))
                {
                    byte *palette = *(byte **)(scenario + 0x16c) + (word)*(short *)(entry + 4) * 0x38;
                    if (*(short *)(entry + 6) >= 0 && *(short *)(entry + 6) < *(long *)(palette + 0x30))
                    {
                        byte *area = *(byte **)(palette + 0x34) + *(short *)(entry + 6) * 0x88;
                        real distance = path_point_world_distance((s_path_node_position const *)(area + 0x24), &point);
                        if (*(real *)(area + 0x34) + *(real const *)(definition + 0x50) > distance)
                        {
                            *(short *)(squad + 0x32 + (signed char)squad[0x30] * 4) = *(short *)(entry + 4);
                            *(short *)(squad + 0x34 + (signed char)squad[0x30] * 4) = *(short *)(entry + 6);
                            ++squad[0x30];
                        }
                        else if (distance < nearest)
                        {
                            nearest = distance;
                            best.block_or_type = *(short *)(entry + 6);
                            best.entry_index = *(short *)(entry + 4);
                        }
                    }
                }
            }
        }
        else
        {
            byte *scenario = (byte *)g_scenario;
            byte *scenario_squad = *(byte **)(scenario + 0x164) + (squad_index & 0xffff) * 0x74;
            short palette_index = *(short *)(scenario_squad + 0x38);
            if (palette_index >= 0 && palette_index < *(long *)(scenario + 0x168))
            {
                byte *palette = *(byte **)(scenario + 0x16c) + (word)palette_index * 0x38;
                for (short i = 0; i < *(long *)(palette + 0x30) && (signed char)squad[0x30] < 10; i++)
                {
                    byte *area = *(byte **)(palette + 0x34) + i * 0x88;
                    real distance = path_point_world_distance((s_path_node_position const *)(area + 0x24), &point);
                    if (*(real *)(area + 0x34) + *(real const *)(definition + 0x50) > distance)
                    {
                        *(short *)(squad + 0x32 + (signed char)squad[0x30] * 4) = *(short *)(scenario_squad + 0x38);
                        *(short *)(squad + 0x34 + (signed char)squad[0x30] * 4) = i;
                        ++squad[0x30];
                    }
                    else if (distance < nearest)
                    {
                        nearest = distance;
                        best.entry_index = *(short *)(scenario_squad + 0x38);
                        best.block_or_type = i;
                    }
                }
            }
        }
        if (!squad[0x30] && !REFERENCE_EQUAL(best, g_ai_area_reference_none))
        {
            *(s_reference *)(squad + 0x32) = best;
            squad[0x30] = 1;
        }
        s_squad_actor_iterator iterator;
        squad_actor_begin_inline(&iterator, squad_index);
        s_actor_datum *actor;
        while ((actor = squad_actor_next_inline(&iterator)) != NULL)
        {
            s_reference reference = *(s_reference *)((byte *)actor + 0x418);
            bool valid = false;
            if (!REFERENCE_EQUAL(reference, g_firing_position_none) &&
                !(reference.block_or_type & 0x8000))
            {
                long entry_index = reference.entry_index;
                byte *palette = *(byte **)((byte *)g_scenario + 0x16c) + (word)reference.block_or_type * 0x38;
                if (entry_index >= 0 && entry_index < *(long *)(palette + 0x28))
                {
                    byte *entry = *(byte **)(palette + 0x2c) + entry_index * 0x20;
                    if (entry)
                    {
                        for (short i = 0; i < (signed char)squad[0x30]; i++)
                        {
                            if (*(short *)(squad + 0x32 + i * 4) == reference.block_or_type &&
                                *(short *)(squad + 0x34 + i * 4) == *(short *)(entry + 0x10))
                            {
                                valid = true;
                                break;
                            }
                        }
                    }
                }
            }
            if (!valid)
            {
                actor_claim_firing_position(iterator.actor_index, g_firing_position_none);
                *((byte *)actor + 0x227) = 0;
            }
        }
    }
    *(long *)(squad + 0x5c) = g_game_time_globals->game_time;
}


bool actor_change_activation(long actor_index, bool active);

/* actor_add_to_unassigned_list stays out of line here as in squad_add_actor's walk; the flag word is tested and
   returned through one pointer, and the tick is read through its own lookup as squad_add_actor reads it */
// @retail 0x203bf0
bool squad_wake_members(long squad_index)
{
    s_squad_datum *squad = squad_get(squad_index);
    short *flags = (short *)((byte *)squad + 2);
    if (*(short *)((byte *)squad_get(squad_index) + 0x7e) == g_scenario_loaded_structure)
    {
        if (!(*flags & 0x80))
        {
            s_squad_actor_iterator iterator;
            squad_begin_member_walk(&iterator, squad_index);
            s_actor_datum *actor;
            while ((actor = squad_actor_next_inline(&iterator)) != NULL)
            {
                long actor_index = iterator.actor_index;
                if (!actor_change_activation(actor_index, true))
                {
                    *(long *)actor->previous_squad_index = squad_index;
                    squad_remove_actor(actor_index, false);
                    #pragma inline_depth(0)
                    actor_add_to_unassigned_list(actor_index);
                    #pragma inline_depth()
                }
            }
        }
        *(long *)((byte *)squad + 0x78) = g_game_time_globals->game_time;
        *(word *)((byte *)squad + 2) |= 0x80;
    }
    return (bool)((((dword)*flags) >> 7) & 1);
}


extern s_record_pool *g_swarms;
bool actor_is_engaged_in_combat(long actor_index);
bool game_has_team_alliance(short team_a, short team_b);

// Recounts units and combatants, updates health, alertness and position, and refreshes target areas when due.
// @retail 0x203360
void squad_update_statistics(long squad_index)
{
    s_squad_datum *squad = squad_get(squad_index);
    bool hostile = false;
    *(word *)((byte *)squad + 2) &= ~0x10;
    squad->combatant_count = 0;
    squad->swarm_creature_count = 0;
    squad->unit_count = 0;
    squad->average_vitality = 0.0f;
    squad->alertness_and_orders[0] = 0;
    s_squad_actor_iterator iterator;
    squad_actor_begin_inline(&iterator, squad_index);
    s_actor_datum *actor;
#if GAME_BUILD
    /* retail's count lives in one register through the loop; before the first actor it holds the squad's index */
    word count = (word)squad_index;
#endif
    while ((actor = squad_actor_next_inline(&iterator)) != NULL)
    {
        real health = 0.0f;
#if !GAME_BUILD
        word count;  /* retail sets it only on the two paths below; an actor with neither adds the previous value */
#endif
        if (actor->unit_index != NONE)
        {
            health = object_get(actor->unit_index)->body_vitality;
            count = 1;
        }
        else if (actor->perception_index != NONE)
        {
            byte *perception = g_swarms->data + (actor->perception_index & 0xffff) * 0x34;
            health = (real)*(short *)(perception + 0x14) / (real)*(short *)(perception + 0x16);
            count = *(word *)(perception + 0x14);
        }
        squad->unit_count += count;
        squad->swarm_creature_count += actor->swarm * count;
        squad->average_vitality += health;
        /* retail calls the actor test here */
#pragma inline_depth(0)
        squad->combatant_count += actor_is_engaged_in_combat(iterator.actor_index) * count;
#pragma inline_depth()
        long tracking_index = ((s_actor_view *)actor)->prop_index;
        if (tracking_index != NONE)
        {
            s_prop_node_view *node = prop_node_get(tracking_index);
            if (!game_has_team_alliance(((s_actor_view *)actor)->team, prop_get(node->prop_index)->team))
                hostile = true;
            actor_is_engaged_in_combat(iterator.actor_index);
            if (actor->alert_state > (signed char)squad->alertness_and_orders[0])
                squad->alertness_and_orders[0] = (byte)actor->alert_state;
            if (actor->alert_state >= 7)
                *(word *)((byte *)squad + 2) |= 0x10;
        }
    }
    if (hostile)
        *(word *)((byte *)squad + 2) &= ~0x20;
    if (squad->actor_count > 0)
    {
        real health = squad->average_vitality / (real)squad->actor_count;
        squad->average_vitality = health < 0.0f ? 0.0f : health;
    }
    *(word *)((byte *)squad + 2) &= ~0x100;
    s_squad_actor_iterator position_iterator;
    squad_actor_begin_inline(&position_iterator, squad_index);
    point3f *position = (point3f *)squad->position;
    *position = *g_real_math_origin3d;
    while ((actor = squad_actor_next_inline(&position_iterator)) != NULL)
    {
        position->x += actor->position.x;
        position->y += actor->position.y;
        position->z += actor->position.z;
    }
    real scale = (real)squad->unit_count;
    position->x *= scale;
    position->y *= scale;
    position->z *= scale;
    short definition_index = ((s_squad_definition_view *)squad)->definition_index;
    if (definition_index != NONE)
    {
        byte *definition = *(byte **)((byte *)g_scenario + 0x244) + definition_index * 0x7c;
        if ((*(dword *)(definition + 0x24) & 0x10) || ((*(dword *)(definition + 0x24) & 0x20) && *(short *)(definition + 0x4e) != NONE))
        {
            long last_update = *(long *)((byte *)squad + 0x5c);
            if (last_update == NONE || (g_game_time_globals->game_time - last_update) * g_game_time_globals->rate > 2.0f)
                squad_select_target_areas(definition_index, squad_index);
        }
    }
}


void actor_assign_allegiance(long actor_index, short team);

// Adds the actor to the squad, updates BSP and activation state and optionally assigns the squad team.
// @retail 0x203d70
void squad_add_actor(long actor_index, short squad_index, bool keep_team)
{
    if (g_ai_shared_state->active)
    {
        s_actor_datum *actor = actor_datum_get(actor_index);
        s_squad_datum *squad = squad_get((word)squad_index);
        if (actor_can_activate(actor_index))
        {
            if (*(short *)((byte *)squad_get((word)squad_index) + 0x7e) != g_scenario_loaded_structure)
            {
                s_squad_actor_iterator iterator;
                squad_begin_member_walk(&iterator, squad_index);
                s_actor_datum *previous;
                while ((previous = squad_actor_next_inline(&iterator)) != NULL)
                {
                    long previous_index = iterator.actor_index;
                    *(long *)previous->previous_squad_index = squad_index;
                    squad_remove_actor(previous_index, false);
                    #pragma inline_depth(0)
                    actor_add_to_unassigned_list(previous_index);
                    #pragma inline_depth()
                }
                *(short *)((byte *)squad_get((word)squad_index) + 0x7e) = g_scenario_loaded_structure;
            }
            if (actor->active && !(((byte *)squad)[2] & 0x80))
                squad_wake_members(squad_index);
        }
        *(long *)actor->previous_squad_index = NONE;
        actor->next_actor_index = squad->first_actor_index;
        squad->first_actor_index = actor_index;
        actor->squad_index = squad_index;
        actor_change_activation(actor_index, (bool)((((dword)*(short *)((byte *)squad + 2)) >> 7) & 1));
        short team = (signed char)squad->team_and_state[0];
        if (((s_actor_view *)actor)->team != team && !keep_team)
            actor_assign_allegiance(actor_index, team);
        squad->actor_count++;
        *(word *)((byte *)squad + 2) |= 0x100;
    }
}


#include "object_queries.h"
void location_find_for_position(s_location *location, point3f const *point);

struct s_squad_datum_walk
{
    s_data_datum_iterator iterator;
    long walk_index;
};

/* the next squad while the ai is active, or NULL */
PRIVATE __forceinline s_squad_datum *squad_datum_walk_next(s_squad_datum_walk *walk, bool active)
{
    s_squad_datum *squad = NULL;
    if (active)
    {
        if (data_datum_iterator_next_inlined(&walk->iterator))
            squad = (s_squad_datum *)walk->iterator.datum;
        walk->walk_index = walk->iterator.datum_index & 0xffff;
    }
    return squad;
}

PRIVATE __forceinline long squad_tick_round(real ticks)
{
    long result;
    __asm
    {
        fld ticks
        fistp result
    }
    return result;
}

// Wakes or deactivates squads and unassigned actors using active clusters, orders and timers.
// @retail 0x201ea0
void squad_update_activation(void)
{
    long elapsed = squad_tick_round((real)g_game_time_globals->ticks_per_second);
    byte *structure = (byte *)g_loaded_level_section;
    dword const *clusters = (dword const *)((byte *)g_current_game_options + 0x1138);
    s_squad_datum_walk squads;
    s_location location;
    if (g_ai_shared_state->active)
    {
        squads.iterator.data = g_squads;
        squads.iterator.index = NONE;
    }
    byte *squad;
    while ((squad = (byte *)squad_datum_walk_next(&squads, g_ai_shared_state->active)) != NULL)
    {
        long squad_index = squads.walk_index;
        bool wake = false;
        if (*(short *)((byte *)squad_get(squad_index) + 0x7e) == g_scenario_loaded_structure)
        {
            wake = (bool)((*(word *)((byte *)squad + 2) >> 9) & 1);
            if (!wake || *(long *)(squad + 0x78) == NONE)
                wake |= squad_has_actor_in_clusters(squad_index, clusters, 0x200);
            if (!wake)
            {
                short definition_index = *(short *)(squad + 0x2a);
                if (definition_index != NONE)
                {
                    byte *definition = *(byte **)((byte *)g_scenario + 0x244) + definition_index * 0x7c;
                    if (definition)
                        wake = (bool)((*(dword *)(definition + 0x24) >> 1) & 1);
                }
            }
            if (wake)
                *(short *)(squad + 0x7c) = 0;
            else
                *(short *)(squad + 0x7c) += elapsed;
            if (!wake && *(short *)(squad + 0x7c) < g_game_time_globals->ticks_per_second * 20 && *(short *)(squad + 0x2a) != NONE)
            {
                s_squad_iterator areas;
                squad_begin_area_search(&areas, (short)squad_index, 15, 2);
                location.leaf_index = (long)&areas;
                while (squad_find_next_area(&areas) != NONE)
                {
                    if (wake)
                        break;
                    byte *palette = *(byte **)((byte *)g_scenario + 0x16c) + (word)areas.palette_index * 0x38;
                    byte *area = *(byte **)(palette + 0x34) + areas.current * 0x88;
                    long words = (*(long *)(structure + 0x9c) + 31) >> 5;
                    bool overlap = false;
                    while (--words >= 0)
                    {
                        location.leaf_index = clusters[words] & ((dword *)(area + 0x3c))[words];
                        if (location.leaf_index)
                            overlap = true;
                    }
                    wake |= overlap;
                }
            }
        }
        if (wake)
        {
            *(short *)(squad + 0x28) = (short)squad_tick_round((real)g_game_time_globals->ticks_per_second * 5.0f);
            if (!(squad[2] & 0x80))
                squad_wake_members(squad_index);
        }
        else if ((*(word *)(squad + 2) & 0x80) && *(short *)(squad + 0x28) > elapsed)
            *(short *)(squad + 0x28) -= elapsed;
        else if (*(word *)(squad + 2) & 0x80)
            squad_suspend_members(squad_index);
    }
    long actor_index = g_ai_shared_state->first_unassigned_actor_index;
    long current_time = g_game_time_globals->game_time;
    while (actor_index != NONE)
    {
        byte *actor = (byte *)actor_datum_get(actor_index);
        long current = actor_index;
        actor_index = *(long *)(actor + 0x20);
        bool wake = false;
        if (actor_can_activate(current))
        {
            wake = actor_is_in_active_clusters(current, clusters);
            if (wake)
                *(long *)(actor + 0x14) = current_time;
            else if (actor[9] && current_time - *(long *)(actor + 0x14) <
                squad_tick_round((real)g_game_time_globals->ticks_per_second * 15.0f))
            {
                byte *state = (byte *)actor_datum_get(current);
                if (state[0x50c] && *(short *)(state + 0x504) == 1)
                {
                    point3f point;
                    path_point_get_world_position((s_path_node_position const *)(actor + 0x4ec), &point);
                    point3f raised;
                    raised.x = point.x + g_real_math_up3d->i * 0.1f;
                    raised.y = point.y + g_real_math_up3d->j * 0.1f;
                    raised.z = point.z + g_real_math_up3d->k * 0.1f;
                    location_find_for_position(&location, &raised);
                    if (location.cluster_index != NONE)
                        wake = (clusters[location.cluster_index >> 5] & (1 << (location.cluster_index & 31))) != 0;
                }
            }
        }
        actor_change_activation(current, wake);
    }
}


// Recomputes statistics for squads marked as changed since the previous update.
// @retail 0x201df0
void squad_update_pending_statistics(void)
{
    s_squad_record_iterator local_0;
    if (g_ai_shared_state->active)
    {
        local_0.records.data = g_squads;
        local_0.records.index = NONE;
    }
    while (squad_find_next_allocated(&local_0))
    {
        if (*(word *)((byte *)local_0.squad + 2) & 0x100)
            squad_update_statistics(local_0.squad_index);
    }
}

void actor_reassign_squad_membership(long actor_index, short squad_index);
void dynamic_firing_points_set_owner(long actor_index, long owner_index);

// Assigns a waiting actor to a nearby squad or schedules another search in three seconds.
// @retail 0x204ca0
void actor_update_squad_reassignment(long actor_index)
{
    byte *actor = g_actors->data + (actor_index & 0xffff) * 0x888;
    if (actor[0x3c])
    {
        if (*(short *)(actor + 0x2c) > 0)
            --*(short *)(actor + 0x2c);
        if (!*(short *)(actor + 0x2c))
        {
            long squad_index = actor_find_nearby_squad(actor_index, *(long *)(actor + 0x26c) != NONE);
            if (squad_index != NONE)
            {
                if (squad_index != *(long *)(actor + 0x30))
                    actor_reassign_squad_membership(actor_index, squad_index);
                actor[0x3c] = false;
                if (*(long *)(actor + 0x3f8) != NONE)
                    dynamic_firing_points_set_owner(actor_index, NONE);
            }
            else
                *(short *)(actor + 0x2c) = g_game_time_globals->ticks_per_second * 3;
        }
    }
}

void ai_order_start_script(short arg_0, long arg_1);

void squad_group_set_orders(short arg_0, long arg_1, byte arg_2);

struct s_actor_options;
void actor_apply_squad_orders(long arg_0, s_actor_options const *arg_1);
void clump_evaluate_alertness(long arg_0);

// Resets pending changes and applies new orders, behavior permissions and area settings to the squad.
// @retail 0x202e90
void __stdcall squad_set_orders(long arg_0, short arg_1, long arg_2)
{
    struct s_entry_view
    {
        long field_0;
        long tag_index;
    };
    long local_2 = g_game_time_globals->game_time;
    byte *local_3 = (byte *)squad_get(arg_0);
    *(long *)(local_3 + 0x2c) = local_2;
    *(short *)(local_3 + 0x62) = NONE;
    *(short *)(local_3 + 0x64) = NONE;
    local_3[0x60] = false;
    if (*(short *)(local_3 + 0x2a) != (short)arg_1 ||
        ((((dword)*(short *)(local_3 + 2)) >> 6) & 1) != (byte)arg_2)
    {
        byte *local_4 = NULL;
        if ((short)arg_1 >= 0 && (short)arg_1 < *(long *)((byte *)g_scenario + 0x240))
            local_4 = *(byte **)((byte *)g_scenario + 0x244) + (short)arg_1 * 0x7c;
        *(short *)(local_3 + 0x2a) = (short)arg_1;
        if ((byte)arg_2)
            *(word *)(local_3 + 2) |= 0x40;
        else
            *(word *)(local_3 + 2) &= ~0x40;
        *(long *)(local_3 + 0x80) = NONE;
        s_squad_actor_iterator local_5;
        squad_actors_begin(&local_5, arg_0);
        s_actor_datum *actor;
        while ((actor = squad_actors_next(&local_5)) != NULL)
            actor_apply_squad_orders(local_5.actor_index, (s_actor_options const *)local_4);
        if (local_4)
        {
            if (local_4[0x24] & 0x10)
                squad_select_target_areas((short)arg_1, arg_0);
            ai_order_start_script((short)arg_1, arg_0 & 0xffff);
            short local_8 = *(short *)(local_4 + 0x20);
            if (local_8 == NONE)
            {
                memset(local_3 + 0x84, 0xff, sizeof(s_flag_bits));
            }
            else if (local_8 >= 0 && local_8 < *(long *)((byte *)g_scenario + 0x150))
            {
                s_entry_view const *const &entry = (s_entry_view const *)*(byte **)((byte *)g_scenario + 0x154) + local_8;
                long local_10 = entry->tag_index;
                if (local_10 != NONE)
                    *(s_flag_bits *)(local_3 + 0x84) = *(s_flag_bits const *)(g_tag_instances[local_10 & 0xffff].bytes + 0x38);
            }
            if (*(short *)(local_4 + 0x28) > 0)
            {
                long local_11 = NONE;
                squad_begin_member_walk(&local_5, arg_0);
                s_actor_datum *local_12;
                while ((local_12 = squad_actors_next(&local_5)) != NULL)
                {
                    long local_13 = local_12->clump_object_index;
                    if (local_13 != NONE && local_13 != local_11)
                    {
                        byte *local_14 = g_clumps->data + (local_13 & 0xffff) * 0x50;
                        *(short *)(local_14 + 0x26) = 0;
                        *(long *)(local_14 + 0x28) = 0;
                        clump_evaluate_alertness(local_12->clump_object_index);
                        local_11 = local_12->clump_object_index;
                    }
                }
            }
        }
        else
            *(s_flag_bits *)(local_3 + 0x84) = g_actor_behavior_default_types;
    }
}

void squad_spawn(short arg_0, long arg_1, short arg_2, bool arg_3, bool arg_4);

PRIVATE __forceinline s_squad_datum *squad_advance_pool_cursor(s_squad_record_iterator *arg_0)
{
    s_squad_datum *local_0 = NULL;
    if (g_ai_shared_state->active)
    {
        local_0 = (s_squad_datum *)data_iterator_next_inlined(&arg_0->records);
        arg_0->squad_index = arg_0->records.datum_index & 0xffff;
        arg_0->squad = local_0;
    }
    return local_0;
}

PRIVATE __forceinline s_squad_datum *squad_find_next_allocated(s_squad_record_iterator *arg_0)
{
    s_squad_datum *local_0 = NULL;
    if (g_ai_shared_state->active)
    {
        s_record_pool *local_1 = arg_0->records.data;
        long local_2 = data_find_index(local_1, arg_0->records.index + 1);
        if (local_2 != NONE)
        {
            local_0 = (s_squad_datum *)(local_1->data + local_1->size * local_2);
            arg_0->records.index = local_2;
            arg_0->records.datum_index = (*(short *)local_0 << 16) | local_2;
        }
        else
        {
            arg_0->records.index = local_1->maximum_count;
            arg_0->records.datum_index = NONE;
        }
        arg_0->squad_index = arg_0->records.datum_index & 0xffff;
        arg_0->squad = local_0;
    }
    return local_0;
}

// Spawns each squad marked for placement at the start of the map.
// @retail 0x200d80
void squad_spawn_on_map_start(void)
{
    s_squad_record_iterator local_0;
    if (g_ai_shared_state->active)
    {
        local_0.records.data = g_squads;
        local_0.records.index = NONE;
    }
    while (squad_find_next_allocated(&local_0))
    {
        long local_1 = local_0.squad_index;
        dword local_2 = *(dword *)(*(byte **)((byte *)g_scenario + 0x164) + (local_1 & 0xffff) * 0x74 + 0x20);
        if ((bool)((local_2 >> 12) & 1))
            squad_spawn(NONE, local_1, NONE, 0, 0);
    }
}

void __stdcall squad_group_propagate_orders(long arg_0, short arg_1, long arg_2);

// Initializes parents first and applies each group order or an inherited order when eligible.
// @retail 0x201100
void __stdcall squad_group_initialize_orders(long arg_0, dword *arg_1)
{
    byte *local_2 = *(byte **)((byte *)g_scenario + 0x15c) + (arg_0 & 0xffff) * 0x24;
    s_record_pool *local_10 = g_squad_groups;
    byte *local_3 = local_10->data + (arg_0 & 0xffff) * 0x38;
    if (!local_3[0x23])
    {
        dword mask = 1 << (arg_0 & 0x1f);
        dword *bits = &arg_1[arg_0 >> 5];
        if (!(*bits & mask))
        {
            long local_6 = *(short *)(local_2 + 0x20);
            byte *local_7 = NULL;
            local_3[0x23] = true;
            if (local_6 != NONE)
            {
                local_7 = local_10->data + (local_6 & 0xffff) * 0x38;
                if (!local_7[0x23])
                    squad_group_initialize_orders(local_6, arg_1);
            }
            short local_8 = *(short *)(local_2 + 0x22);
            if (local_8 >= 0 && local_8 < *(long *)((byte *)g_scenario + 0x240))
                squad_group_propagate_orders(arg_0, local_8, true);
            else if (*(short *)(local_3 + 0x14) != NONE && local_7 && local_7[0x23])
            {
                short const *inherited = (short const *)(local_7 + 0x14);
                long local_9 = *inherited;
                if (*inherited != NONE)
                    squad_group_propagate_orders(arg_0, local_9, false);
            }
            *bits |= mask;
        }
    }
}

// Sends orders to a group and its initialized descendants, respecting orders that block inheritance.
// @retail 0x203120
void __stdcall squad_group_propagate_orders(long arg_0, short arg_1, long arg_2)
{
    long const *local_0 = &arg_0;
    short const *local_1 = &arg_1;
    byte *local_3 = (byte *)squad_group_get(*local_0);
    /* retail stores the choice's ignore bit to the stack before testing it (into arg_0's
       dead slot), so it is kept in memory through a pointer here */
    byte ignored;
    byte *local_2 = &ignored;
    if (!(byte)arg_2 && local_3[0x16] && *(short *)(local_3 + 0x14) != NONE)
    {
        byte *local_4 = *(byte **)((byte *)g_scenario + 0x244) + *(short *)(local_3 + 0x14) * 0x7c;
        if (local_4)
        {
            *local_2 = local_4[0x24] & 1;
            if (*local_2)
                return;
        }
    }
    squad_group_set_orders((short)*local_1, *local_0, (byte)arg_2);
    for (long local_5 = *(long *)(local_3 + 4); local_5 != NONE; )
    {
        byte *local_6 = (byte *)squad_group_get(local_5);
        if (local_6[0x23])
            squad_group_propagate_orders(local_5, *local_1, false);
        local_5 = *(long *)(local_6 + 0xc);
    }
    for (long local_7 = *(long *)(local_3 + 8); local_7 != NONE; )
    {
        byte *local_8 = (byte *)squad_get(local_7);
        if (local_8[2] & 4)
        {
            byte *local_9 = NULL;
            short local_10 = *(short *)(local_8 + 0x2a);
            if (local_10 != NONE)
                local_9 = *(byte **)((byte *)g_scenario + 0x244) + local_10 * 0x7c;
            if (!local_9 || !(local_9[0x24] & 1))
                squad_set_orders(local_7, *local_1, false);
        }
        local_7 = *(short *)(local_8 + 0x74);
    }
}

short ai_order_choose_transition(short arg_0, long arg_1, long arg_2, short *arg_3, short *arg_4);
bool ai_trigger_is_true(short arg_0, long arg_1, long arg_2);
bool ai_dialogue_request_squad_line(long arg_0, short arg_1);

// Applies inherited or triggered orders and switches to the alternate area list when its conditions hold.
// @retail 0x202be0
void squad_evaluate_orders(long arg_0, long arg_1)
{
    byte *local_1 = (byte *)squad_get(arg_1);
    if (arg_0 != NONE && (!(local_1[2] & 0x40) ||
        *(short *)(local_1 + 0x2a) == NONE ||
        !(*(word *)((*(byte **)((byte *)g_scenario + 0x244) + *(short *)(local_1 + 0x2a) * 0x7c) + 0x23) & 0x100)))
        squad_set_orders(arg_1, (short)arg_0, false);
    else if ((local_1[2] & 0x40) && *(short *)(local_1 + 0x2a) != NONE)
    {
        short local_2 = NONE;
        short local_3;
        word pending = *(word *)(local_1 + 0x62);
        word local_4 = (word)NONE;
        if (pending != (word)NONE)
        {
            if (*(short *)(local_1 + 0x64) <= 0)
            {
                local_4 = pending;
                local_2 = *(short *)(local_1 + 0x66);
            }
        }
        else
        {
            local_4 = ai_order_choose_transition(*(short *)(local_1 + 0x2a), arg_1, NONE, &local_3, &local_2);
            if (local_4 != (word)NONE && local_3 > 0)
            {
                *(short *)(local_1 + 0x64) = local_3;
                *(word *)(local_1 + 0x62) = local_4;
                *(short *)(local_1 + 0x66) = (short)local_2;
                local_4 = (word)NONE;
            }
        }
        if (local_4 != (word)NONE)
        {
            squad_set_orders(arg_1, (short)local_4, true);
            if ((short)local_2 != NONE)
                ai_dialogue_request_squad_line(arg_1, (short)local_2);
        }
    }
    if (*(short *)(local_1 + 0x62) == NONE && !local_1[0x60])
    {
        byte *local_5 = *(short *)(local_1 + 0x2a) != NONE ?
            *(byte **)((byte *)g_scenario + 0x244) + *(short *)(local_1 + 0x2a) * 0x7c : NULL;
        if (local_5 && *(long *)(local_5 + 0x5c) > 0 && *(long *)(local_5 + 0x64) > 0)
        {
            byte *local_6 = *(byte **)(local_5 + 0x68);
            long local_7 = 0;
            short local_8;
            if (*(short *)local_6 == 0)
                local_8 = 1;
            else
                local_8 = *(short *)(local_6 + 4);
            for (short local_9 = 0; local_9 < *(long *)(local_6 + 4); local_9++)
            {
                byte *local_10 = *(byte **)(local_6 + 8) + local_9 * 8;
                word local_11 = *(word *)(local_10 + 4);
                if (local_11 != (word)NONE &&
                    ai_trigger_is_true((short)local_11, arg_1, NONE) != ((*(dword *)local_10 & 1) != 0))
                {
                    local_7++;
                    if ((short)local_7 >= (short)local_8)
                    {
                        short local_12 = *(short *)(local_6 + 2);
                        short local_13 = local_12 == 0 ? (short)NONE : (short)(local_12 + 0x6e);
                        s_squad_actor_iterator local_14;
                        local_1[0x60] = true;
                        squad_begin_member_walk(&local_14, arg_1);
                        while (squad_actor_next_inline(&local_14) != NULL)
                            actor_apply_squad_orders(local_14.actor_index, (s_actor_options const *)local_5);
                        if (local_13 != NONE)
                            ai_dialogue_request_squad_line(arg_1, local_13);
                        break;
                    }
                }
            }
        }
    }
}

struct s_ai_event_payload;
bool __stdcall vocalization_request(short arg_0, long arg_1, long arg_2, long arg_3, short arg_4, s_ai_event_payload const *arg_5);

/* arm 1 is squad_group_set_orders inlined (src/squad_group_transitions.cpp stays /Ob1 so arm 2 and
   squad_group_propagate_orders call it) */
// @retail 0x202a00
void __stdcall squad_group_evaluate_orders(long arg_0, long arg_1)
{
    while (arg_0 != NONE)
    {
        long local_2 = NONE;
        byte *local_4 = (byte *)squad_group_get(arg_0);
        if (arg_1 != NONE && (!local_4[0x16] ||
            *(short *)(local_4 + 0x14) == NONE ||
            !((*(byte **)((byte *)g_scenario + 0x244) + *(short *)(local_4 + 0x14) * 0x7c)[0x24] & 1)))
        {
            byte *group = (byte *)squad_group_get(arg_0);
            *(short *)(group + 0x14) = (short)arg_1;
            group[0x16] = false;
            *(long *)(group + 0x18) = g_game_time_globals->game_time;
            *(short *)(group + 0x1c) = NONE;
            *(short *)(group + 0x1e) = NONE;
            if ((short)arg_1 != NONE)
                ai_order_start_script((short)arg_1, (arg_0 & 0xffff) | 0x40000000);
            local_2 = arg_1;
        }
        else if (local_4[0x16] && *(short *)(local_4 + 0x14) != NONE)
        {
            short local_5 = NONE;
            short local_6;
            word pending = *(word *)(local_4 + 0x1c);
            word local_7 = (word)NONE;
            if (pending != (word)NONE)
            {
                if (*(short *)(local_4 + 0x1e) <= 0)
                {
                    local_7 = pending;
                    local_5 = *(short *)(local_4 + 0x20);
                }
            }
            else
            {
                local_7 = ai_order_choose_transition(*(short *)(local_4 + 0x14), NONE, arg_0, &local_6, &local_5);
                if (local_7 != (word)NONE && local_6 > 0)
                {
                    *(short *)(local_4 + 0x1e) = local_6;
                    *(word *)(local_4 + 0x1c) = local_7;
                    *(short *)(local_4 + 0x20) = local_5;
                    local_7 = (word)NONE;
                }
            }
            if (local_7 != (word)NONE)
            {
                local_2 = (short)local_7;
                squad_group_set_orders((short)local_2, arg_0, true);
                if (local_5 != NONE)
                    vocalization_request(local_5, NONE, NONE, (arg_0 & 0xffff) | 0x40000000, NONE, NULL);
            }
            else
            {
                local_2 = NONE;
            }
        }
        if (*(long *)(local_4 + 4) != NONE)
            squad_group_evaluate_orders(*(long *)(local_4 + 4), local_2);
        for (long local_8 = *(long *)(local_4 + 8); local_8 != NONE; )
        {
            byte *local_9 = (byte *)squad_get(local_8);
            squad_evaluate_orders(local_2, local_8);
            local_8 = *(short *)(local_9 + 0x74);
        }
        arg_0 = *(long *)(local_4 + 0xc);
    }
}

static __forceinline long real_to_long(real value);

// Counts down pending order changes and evaluates orders for all groups and independent squads.
// @retail 0x202720
void squad_advance_order_timers(void)
{
    s_group_datum_walk groups;
    s_squad_datum_walk squads;
    s_squad_group_datum *group;
    s_squad_datum *squad;
    group_datum_walk_new(&groups);
    while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
    {
        if (*(short *)((byte *)group + 0x1e) > 0)
        {
            real local_2 = (real)g_game_time_globals->ticks_per_second * 2.0f;
            long local_3;
            local_3 = real_to_long(local_2);
            *(short *)((byte *)group + 0x1e) -= (short)local_3;
        }
    }
    if (g_ai_shared_state->active)
    {
        squads.iterator.data = g_squads;
        squads.iterator.index = NONE;
    }
    while ((squad = squad_datum_walk_next(&squads, g_ai_shared_state->active)) != NULL)
    {
        if (*(short *)((byte *)squad + 0x64) > 0)
        {
            real local_2 = (real)g_game_time_globals->ticks_per_second * 2.0f;
            long local_3;
            local_3 = real_to_long(local_2);
            *(short *)((byte *)squad + 0x64) -= (short)local_3;
        }
    }
    group_datum_walk_new(&groups);
    while ((group = group_datum_walk_next(&groups, g_ai_shared_state->active)) != NULL)
    {
        if (*(long *)((byte *)group + 0x10) == NONE)
            squad_group_evaluate_orders(groups.group_index, NONE);
    }
    if (g_ai_shared_state->active)
    {
        squads.iterator.data = g_squads;
        squads.iterator.index = NONE;
    }
    while ((squad = squad_datum_walk_next(&squads, g_ai_shared_state->active)) != NULL)
    {
        if (*(long *)((byte *)squad + 0x6c) == NONE)
            squad_evaluate_orders(NONE, squads.walk_index);
    }
}


// Schedules updates to squad activity, statistics and orders and refreshes squads with changed membership.
// @retail 0x201c80
void squad_update_all(void)
{
    long local_0 = g_game_time_globals->game_time;
    long period_once = real_to_long((real)g_game_time_globals->ticks_per_second);
    long period_twice = real_to_long((real)g_game_time_globals->ticks_per_second * 2.0f);
    long period_half = real_to_long((real)g_game_time_globals->ticks_per_second * 0.5f);
    if (local_0 % period_once == 0)
    {
        squad_update_pending_statistics();
        squad_update_activation();
        squad_update_group_activity();
    }
    if (local_0 % period_twice == 10)
    {
        squad_update_group_totals();
        squad_advance_order_timers();
    }
    s_squad_datum_walk squad_walk;
    if (g_ai_shared_state->active)
    {
        squad_walk.iterator.data = g_squads;
        squad_walk.iterator.index = NONE;
    }
    s_squad_datum *squad;
    while ((squad = squad_datum_walk_next(&squad_walk, g_ai_shared_state->active)) != NULL)
    {
        long squad_slot = squad_walk.walk_index;
        if (((squad_slot & 0xffff) + local_0) % period_half == 0 && (*((byte *)squad + 2) & 0x80))
            squad_update_statistics(squad_slot);
    }
    squad_update_pending_statistics();
}

struct s_effect_owner;
void object_placement_set_defaults(void *arg_0, long arg_1, long arg_2, s_effect_owner const *arg_3);
long __stdcall object_new_from_placement(void *arg_0);
void __stdcall simulation_object_create_entities(long arg_0);
void yaw_pitch_get_forward_and_up(vector3f *arg_1, vector3f *arg_2, vector2f const *arg_0);
long squad_spawn_actor_at_location(long arg_0, short arg_1, short arg_2, bool arg_3);
long squad_choose_vehicle_for_seat(long arg_0, short arg_1, short arg_2, short *arg_3);
void squad_initialize_orders_and_activity(long arg_0);

// Selects placements, creates vehicles and actors, assigns seats and starts command scripts.
// @retail 0x201520
void squad_spawn(short arg_0, long arg_1, short arg_2, bool arg_3, bool arg_4)
{
    if (!g_ai_shared_state->active)
        return;
    byte *squad = (byte *)squad_get(arg_1);
    s_squad_placement_definition *row = &((s_squad_placement_table *)g_scenario)->squads[arg_1 & 0xffff];
    long head = NONE;
    bool flag = false;
    if (arg_2 != NONE)
        arg_0 = 1;
    byte *options;
    if (*(short *)(squad + 0x2a) != NONE)
        options = *(byte **)(((byte *)g_scenario) + 0x244) + *(short *)(squad + 0x2a) * 0x7c;
    else
        options = NULL;

    if (arg_0 == NONE)
    {
        long difficulty = g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1;
        switch ((short)difficulty)
        {
                case 0:
                case 1: arg_0 = *(short *)((byte *)row + 0x2c); break;
                case 2: arg_0 = (short)((*(short *)((byte *)row + 0x2c) + *(short *)((byte *)row + 0x2e)) / 2); break;
                case 3: arg_0 = *(short *)((byte *)row + 0x2e); break;
        }

    }
    dword available[1];
    dword blocked[1];
    memset(available, 0xff, ((((s_squad_placement_table *)g_scenario)->squads[(word)arg_1].count + 31) >> 5) * sizeof(dword));
    blocked[0] = 0;
    if (arg_2 == NONE)
        squad_mark_unavailable_placements(arg_1, blocked);
    else if (!arg_3 && !squad_is_placement_available(arg_1, arg_2))
        arg_0 = 0;
    for (short attempt = 0; attempt < arg_0; attempt++)
    {
        short spawn;
        if (arg_2 == NONE)
            spawn = squad_choose_spawn_placement(arg_1, available, blocked);
        else
            spawn = arg_2;
        if (spawn >= 0 && spawn < row->count)
        {
            s_squad_placement_entry *placement_entry = &row->entries[spawn];
            long placement_object = NONE;
            short placement = placement_entry->placement_index;
            if (placement != NONE)
            {
                placement_object = squad_find_placed_vehicle(placement);
                if (!arg_3 && placement_object != NONE)
                {
                    s_unit_request request;
                    request.type = 0x32;
                    *(word *)request.arguments = (word)arg_1;
                    *(short *)(request.arguments + 2) = spawn;
                    if (unit_request_dispatch(placement_object, &request))
                        flag = true;
                }
            }
            if (!flag)
            {
                long location = *(short *)((byte *)placement_entry + 0x28);
                if (location == NONE)
                    location = *(short *)((byte *)row + 0x34);
                long actor = NONE;
                short seat = NONE;
                if (location != NONE && placement_entry->vehicle_seat_mode != 7)
                {
                    actor = squad_choose_vehicle_for_seat(head, (short)location, placement_entry->vehicle_seat_mode, &seat);
                    if (actor == NONE)
                    {
                        byte creation[0xc4];
                        object_placement_set_defaults(creation, *(long *)(*(byte **)(((byte *)g_scenario) + 0x7c) + location * 0x28 + 4), NONE, NULL);
                        path_point_get_world_position((s_path_node_position const *)((byte *)placement_entry + 4), (point3f *)(creation + 0x1c));
                        yaw_pitch_get_forward_and_up((vector3f *)(creation + 0x28), (vector3f *)(creation + 0x34), (vector2f const *)((byte *)placement_entry + 0x14));
                        long field = *(long *)((byte *)placement_entry + 0x34);
                        if (!field)
                            field = *(long *)((byte *)row + 0x44);
                        if (field)
                            *(long *)(creation + 0xc) = field;
                        seat = NONE;

                        actor = object_new_from_placement(creation);
                        if (actor != NONE)
                        {
                            byte *actor_bytes = squad_transfer_object(actor);
                            *(long *)(actor_bytes + 0x3a0) = arg_1;
                            *(long *)(actor_bytes + 0x3a4) = head;
                            *(long *)(actor_bytes + 0x3a8) = *(long *)placement_entry;
                            head = actor;
                            if (!squad[0x76])
                            {
                                byte *object = g_tag_instances[*(long *)actor_bytes & 0xffff].bytes;
                                if (*(short *)(object + 0xc0))
                                    squad[0x76] = object[0xc0];
                            }
                            else
                                *(short *)(actor_bytes + 0x138) = (signed char)squad[0x76];
                            simulation_object_create_entities(actor);
                            if (placement_entry->vehicle_seat_mode != 6)
                            {
                                long replaced = NONE;
                                seat = squad_find_available_seat(actor, placement_entry->vehicle_seat_mode, &replaced, NULL);
                                if (seat != NONE)
                                    actor = replaced;
                            }
                        }
                    }
                    if (actor != NONE && (*(dword *)((byte *)row + 0x20) & 0x2000))
                    {
                        byte *actor_bytes = squad_transfer_object(actor);
                        dword *flags = (dword *)(actor_bytes + 0x134);
                        *flags |= 0x1000;
                    }
                }
                if (placement_entry->vehicle_seat_mode != 6)
                {
                    long spawned = squad_spawn_actor_at_location(placement_object, spawn, (short)arg_1, arg_4);
                    if (spawned != NONE)
                    {
                        ++*(short *)(squad + 0x24);
                        if (options)
                            actor_apply_squad_orders(spawned, (s_actor_options const *)options);
                        if (actor != NONE && seat != NONE)
                        {
                            byte *actor_view = g_actors->data + (spawned & 0xffff) * 0x888;
                            s_unit_request request;
                            request.type = 0x1c;
                            request.vehicle_entry.object_index = actor;
                            request.vehicle_entry.seat_index = seat;
                            request.vehicle_entry.skips_entry_animation = true;
                            request.vehicle_entry.forces_seat_entry = false;
                            if (unit_request_dispatch(*(long *)(actor_view + 0x18), &request))
                            {
                                byte *actor_bytes = squad_transfer_object(actor);
                                *(short *)(actor_bytes + 0x138) = *(short *)(actor_view + 0x24);
                            }
                        }
                        squad_start_placement_script(arg_1, spawn, spawned);
                    }
                }
            }
        }
    }
    if (head != NONE)
    {
        long next = head;
        do
        {
            long cursor = next;
            next = *(long *)(squad_transfer_object(cursor) + 0x3a4);
            byte *squad_row = (byte *)squad_get(arg_1);
            *(long *)(squad_transfer_object(cursor) + 0x3a4) = *(long *)(squad_row + 0x70);
            *(long *)(squad_row + 0x70) = cursor;
        }
        while (next != NONE);
    }
    if (!flag)
        squad_initialize_orders_and_activity(arg_1);
}
