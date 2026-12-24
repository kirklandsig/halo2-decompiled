// @flags /O2 /Ob1 /Gr
/* BREAKABLE_SURFACE_GROUPS.CPP: the structure bsp bit vectors (g_breakable_surface_state, allocated by
   183e40) and the eight slot identifiers (slot_identifiers) with the tables that map
   to them (g_breakable_surface_slot_tables, slot_pairs); the lifecycle callbacks of the
   entry with 183e40 (initialize_for_new_structure_bsp and
   dispose_from_old_structure_bsp) */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>

#define FALSE 0
#define TRUE 1

/* g_breakable_surface_state's 0x4201 bytes: a flag, then per structure bsp a 256 bit vector
   and a block of 0x400 bytes */
struct s_bsp_bit_vectors
{
	byte unknown0;
	byte global_bits[16][0x20];
	byte bits[16][0x400];
};

extern byte *g_breakable_surface_state;

/* the view of the match globals the slot code reads */
struct s_slot_entry
{
	byte unknown0[4];
	byte flags;
	byte slot;
	byte unknown6[2];
};

struct s_slot_entry_list
{
	byte unknown00[0x28];
	long count;
	s_slot_entry *entries;
};

struct s_slot_owner
{
	byte unknown00[0x70];
	s_slot_entry_list list;
	byte unknown_a0[0xc8 - 0xa0];
};

struct s_slot_reference
{
	byte unknown00[0x34];
	short owner_index;
	byte unknown36[0x58 - 0x36];
};

struct s_match_globals_slot_view
{
	byte unknown00[0x13c];
	s_slot_owner *owners;
	long reference_count;
	s_slot_reference *references;
};

s_slot_entry_list *g_structure_collision_bsp;

void simulation_entity_delete(long identifier, long object_index);
void breakable_surface_build_groups(void);

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

static inline byte *bsp_bit_vector(long index)
{
	if (index == NONE)
	{
		return ((s_bsp_bit_vectors *)g_breakable_surface_state)->global_bits[g_scenario_loaded_structure];
	}
	return &((s_bsp_bit_vectors *)g_breakable_surface_state)->bits[g_scenario_loaded_structure][index];
}

// Deletes group entities on the host and clears all active group identifiers.
// @retail 0x185a30
void breakable_surface_release_groups(void)
{
	for (long i = 0; i < NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers); i++)
	{
		if (g_breakable_surface_slot_tables.slot_identifiers[i] != NONE && g_current_game_options->mode != 4)
		{
			simulation_entity_delete(g_breakable_surface_slot_tables.slot_identifiers[i], i);
		}
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
	g_breakable_surface_slot_tables.active_slot_count = 0;
}

// Clears both directions of the mapping between surface slots and simulation bits.
// @retail 0x185a70
void breakable_surface_clear_mappings(void)
{
	for (long i = 0; i < 0x100; i++)
	{
		g_breakable_surface_slot_tables.slot_pairs[i].b = NONE;
		g_breakable_surface_slot_tables.slot_pairs[i].a = NONE;
	}
	memset(g_breakable_surface_slot_tables.entry_slots, 0xff, sizeof(g_breakable_surface_slot_tables.entry_slots));
	memset(g_breakable_surface_slot_tables.owner_entry_slots, 0xff, sizeof(g_breakable_surface_slot_tables.owner_entry_slots));
}

// Rebuilds the surface groups for a new structure BSP in a networked simulation.
// @retail 0x183ee0
void breakable_surface_initialize_for_bsp(void)
{
	long mode = g_current_game_options->mode;

	if (mode >= 4 && mode <= 5)
	{
		breakable_surface_release_groups();
		breakable_surface_build_groups();
	}
}

// Releases surface groups and clears their slot mappings as the structure BSP unloads.
// @retail 0x183f00
void breakable_surface_dispose_from_bsp(void)
{
	breakable_surface_release_groups();
	breakable_surface_clear_mappings();
}

// Resets the active group count and identifiers without deleting simulation entities.
// @retail 0x183f10
void breakable_surface_forget_groups(void)
{
	g_breakable_surface_slot_tables.active_slot_count = 0;
	for (long i = 0; i < NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers); i++)
	{
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
}

// Checks that a structure or instance surface exists, is breakable and belongs to the given slot.
// @retail 0x183f50
bool breakable_surface_has_slot(long owner_index, long entry_index, long slot)
{
	bool result = false;
	s_slot_entry_list *list;

	if (owner_index == NONE)
	{
		list = g_structure_collision_bsp;
	}
	else
	{
		s_match_globals_slot_view *globals = (s_match_globals_slot_view *)g_loaded_level_section;
		if (owner_index >= 0 && owner_index < globals->reference_count)
		{
			list = &globals->owners[globals->references[owner_index].owner_index].list;
		}
		else
		{
			list = NULL;
		}
	}

	if (list && entry_index >= 0 && entry_index < list->count)
	{
		s_slot_entry *entry = &list->entries[entry_index];
		if ((entry->flags & 8) && entry->slot == slot)
		{
			result = true;
		}
	}
	return result;
}

// Returns the intact surface bits for the current structure or one of its geometry instances.
// @retail 0x183fc0
byte *breakable_surface_intact_mask(long index)
{
	return bsp_bit_vector(index);
}

// Returns true for an unspecified slot or a surface whose intact bit is set.
// @retail 0x184000
long breakable_surface_is_intact(long index, long bit)
{
	if (bit != NONE)
	{
		dword *vector = (dword *)bsp_bit_vector(index);
		if (!(vector[bit >> 5] & (1 << (bit & 31))))
		{
			return FALSE;
		}
	}
	return TRUE;
}

// Looks up the simulation entity for the group containing a structure or instance surface slot.
// @retail 0x184400
long breakable_surface_get_group_entity(long a, long b)
{
	long result = NONE;
	byte value = 0xff;

	if (a != NONE)
	{
		if (b == NONE)
		{
			value = g_breakable_surface_slot_tables.entry_slots[a];
		}
		else
		{
			value = g_breakable_surface_slot_tables.owner_entry_slots[b][a];
		}
	}
	if (value != NONE)
	{
		result = g_breakable_surface_slot_tables.slot_identifiers[value >> 5];
	}
	return result;
}

void breakable_surface_group_create_entity(long slot);
s_slot_table_globals g_breakable_surface_slot_tables;

struct s_slot_group
{
	byte field_0[0x98];
	long count;
	short *references;
	byte field_a0[0x10];
};

struct s_slot_groups_view
{
	byte field_0[0x9c];
	long count;
	s_slot_group *groups;
};

PRIVATE inline long slot_identifier(long entry, long owner)
{
	long result = NONE;
	byte value = -1;
	if (entry != NONE)
	{
		if (owner == NONE) value = g_breakable_surface_slot_tables.entry_slots[entry];
		else value = g_breakable_surface_slot_tables.owner_entry_slots[owner][entry];
	}
	if (value != NONE) result = g_breakable_surface_slot_tables.slot_identifiers[value >> 5];
	return result;
}

__forceinline void slot_assign(long owner, long entry, long index, bool *used)
{
	long slot = index / 32;
	if (owner == NONE) g_breakable_surface_slot_tables.entry_slots[entry] = (byte)index;
	else g_breakable_surface_slot_tables.owner_entry_slots[owner][entry] = (byte)index;
	g_breakable_surface_slot_tables.slot_pairs[index].b = entry;
	g_breakable_surface_slot_tables.slot_pairs[index].a = owner;
	if (!used[slot])
	{
		breakable_surface_group_create_entity(slot);
		g_breakable_surface_slot_tables.active_slot_count++;
		used[slot] = true;
		if (g_current_game_options->mode == 4 && slot >= 0 && slot < 8)
			g_breakable_surface_slot_tables.slot_identifiers[slot] = slot;
	}
}

// Assigns breakable slots to groups of 32 and requests a simulation entity for each group.
// @retail 0x185630
void breakable_surface_build_groups()
{
	s_match_globals_slot_view *globals = (s_match_globals_slot_view *)g_loaded_level_section;
	s_slot_entry_list *list = g_structure_collision_bsp;
	long count = 0;
	bool used[8] = { false };
	for (long i = 0; i < list->count; ++i)
	{
		s_slot_entry *entry = &list->entries[i];
		if ((entry->flags & 8) && slot_identifier(entry->slot, NONE) == NONE)
		{
			slot_assign(NONE, entry->slot, count, used);
			++count;
		}
	}
	s_slot_groups_view *groups = (s_slot_groups_view *)globals;
	for (long group_index = 0; group_index < groups->count; ++group_index)
	{
		s_slot_group *group = &groups->groups[group_index];
		for (long i = 0; i < group->count; ++i)
		{
			long owner = group->references[i];
			s_slot_owner *definition = &globals->owners[globals->references[owner].owner_index];
			for (long j = 0; j < definition->list.count; ++j)
			{
				s_slot_entry *entry = &definition->list.entries[j];
				if ((entry->flags & 8) && slot_identifier(entry->slot, owner) == NONE)
				{
					slot_assign(owner, entry->slot, count, used);
					++count;
				}
			}
		}
	}
	if (g_current_game_options->mode == 4)
	{
		g_breakable_surface_slot_tables.active_slot_count = 0;
		for (long i = 0; i < 8; ++i) g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
	g_breakable_surface_slot_tables.assigned_entry_count = count;
}
