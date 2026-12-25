// @flags /O2 /Ob1 /Gr
/* Which breakable surfaces are still whole, and how a network game shares that. The surfaces of a structure
   bsp get up to 256 slots, in eight groups of 32. Each group is one simulation entity, which sends the state
   of its surfaces to the other machines. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "breakable_surface_groups.h"
#include "breakable_surface_state.h"
#include "simulation_entity_create.h"
#include "simulation_objects.h"

#define FALSE 0
#define TRUE 1

/* The 0x4201 bytes at g_breakable_surface_state. The first byte is the flag that lets surfaces break. The
   rest are bits that are set while a surface is whole, for each of the 16 structure bsps: 256 bits for the
   surfaces of the structure itself, and one byte for each of 0x400 instances of its geometry, for up to eight
   surfaces. */
struct s_bsp_bit_vectors
{
	byte unknown0;
	byte global_bits[16][0x20];
	byte bits[16][0x400];
};

/* A collision surface as read here. Bit 3 of flags marks a breakable surface, and slot is its number in the
   bsp. */
struct s_collision_surface
{
	byte unknown0[4];
	byte flags;
	byte slot;
	byte unknown6[2];
};

struct s_collision_surface_list
{
	byte unknown00[0x28];
	long count;
	s_collision_surface *entries;
};

/* an instanced geometry definition; list holds its collision surfaces */
struct s_instanced_geometry_definition
{
	byte unknown00[0x70];
	s_collision_surface_list list;
	byte unknown_a0[0xc8 - 0xa0];
};

/* a placed instance of an instanced geometry; definition_index is its definition */
struct s_instanced_geometry_instance
{
	byte unknown00[0x34];
	short definition_index;
	byte unknown36[0x58 - 0x36];
};

/* the structure bsp (g_loaded_level_section): the definitions and the instances of its geometry */
struct s_structure_bsp_view
{
	byte unknown00[0x13c];
	s_instanced_geometry_definition *definitions;
	long instance_count;
	s_instanced_geometry_instance *instances;
};

s_collision_surface_list *g_structure_collision_bsp;

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* the bits of the structure (NONE) or of an instance, in the loaded structure bsp */
static inline byte *bsp_bit_vector(long index)
{
	if (index == NONE)
	{
		return ((s_bsp_bit_vectors *)g_breakable_surface_state)->global_bits[g_scenario_loaded_structure];
	}
	return &((s_bsp_bit_vectors *)g_breakable_surface_state)->bits[g_scenario_loaded_structure][index];
}

// Deletes the entities of the groups, except in game mode 4 (a client), and forgets them.
// @retail 0x185a30
void breakable_surface_release_groups(void)
{
	for (long i = 0; i < NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers); i++)
	{
		if (g_breakable_surface_slot_tables.slot_identifiers[i] != NONE && g_current_game->simulation_mode != 4)
		{
			simulation_entity_delete(g_breakable_surface_slot_tables.slot_identifiers[i], i);
		}
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
	g_breakable_surface_slot_tables.active_slot_count = 0;
}

// Clears the tables that map a surface to its network slot, and a network slot back to its surface.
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

// Builds the groups again for a new structure bsp. Only game modes 4 and 5, a client and a host, have groups.
// @retail 0x183ee0
void breakable_surface_initialize_for_bsp(void)
{
	long mode = g_current_game->simulation_mode;

	if (mode >= 4 && mode <= 5)
	{
		breakable_surface_release_groups();
		breakable_surface_build_groups();
	}
}

// Releases the groups and clears their tables when the structure bsp is unloaded.
// @retail 0x183f00
void breakable_surface_dispose_from_bsp(void)
{
	breakable_surface_release_groups();
	breakable_surface_clear_mappings();
}

// Forgets the groups without deleting their simulation entities.
// @retail 0x183f10
void breakable_surface_forget_groups(void)
{
	g_breakable_surface_slot_tables.active_slot_count = 0;
	for (long i = 0; i < NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers); i++)
	{
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
}

// Checks that a collision surface exists, is breakable and carries the given number. definition_index is the
// instance, or NONE for the structure itself.
// @retail 0x183f50
bool breakable_surface_has_slot(long owner_index, long entry_index, long slot)
{
	bool result = false;
	s_collision_surface_list *list;

	if (owner_index == NONE)
	{
		list = g_structure_collision_bsp;
	}
	else
	{
		s_structure_bsp_view *globals = (s_structure_bsp_view *)g_loaded_level_section;
		if (owner_index >= 0 && owner_index < globals->instance_count)
		{
			list = &globals->definitions[globals->instances[owner_index].definition_index].list;
		}
		else
		{
			list = NULL;
		}
	}

	if (list && entry_index >= 0 && entry_index < list->count)
	{
		s_collision_surface *entry = &list->entries[entry_index];
		if ((entry->flags & 8) && entry->slot == slot)
		{
			result = true;
		}
	}
	return result;
}

// Returns the bits of the surfaces that are still whole, for the structure (NONE) or one of its instances.
// @retail 0x183fc0
byte *breakable_surface_intact_mask(long index)
{
	return bsp_bit_vector(index);
}

// Tells whether a surface is still whole. bit is the number of the surface; for NONE the answer is always
// yes.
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

// Looks up the group entity for surface number a in instance b (NONE for the structure).
// An unmapped surface or a surface number of NONE leaves the unsigned slot byte at 0xff.
// This differs from NONE (-1), so the lookup returns group 7's identifier, which may itself be NONE.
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

s_slot_table_globals g_breakable_surface_slot_tables;

/* a cluster of the structure bsp; references are the instances in it */
struct s_structure_cluster_group
{
	byte field_0[0x98];
	long count;
	short *references;
	byte field_a0[0x10];
};

struct s_structure_clusters_view
{
	byte field_0[0x9c];
	long cluster_count;
	s_structure_cluster_group *clusters;
};

/* the same as breakable_surface_get_group_entity, for use within this file */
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

/* Records the network slot in both tables. The used flags track which groups have received a surface,
   even if the host could not create an entity. Clients temporarily use group numbers as identifiers. */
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
		if (g_current_game->simulation_mode == 4 && slot >= 0 && slot < 8)
			g_breakable_surface_slot_tables.slot_identifiers[slot] = slot;
	}
}

// Numbers the structure's breakable surfaces first, then those of its instances by cluster. The host
// requests one entity per group of 32. Clients (mode 4) keep the mappings but clear the temporary
// identifiers and active group count at the end.
// @retail 0x185630
void breakable_surface_build_groups()
{
	s_structure_bsp_view *globals = (s_structure_bsp_view *)g_loaded_level_section;
	s_collision_surface_list *list = g_structure_collision_bsp;
	long count = 0;
	bool used[8] = { false };
	for (long i = 0; i < list->count; ++i)
	{
		s_collision_surface *entry = &list->entries[i];
		if ((entry->flags & 8) && slot_identifier(entry->slot, NONE) == NONE)
		{
			slot_assign(NONE, entry->slot, count, used);
			++count;
		}
	}
	s_structure_clusters_view *groups = (s_structure_clusters_view *)globals;
	for (long group_index = 0; group_index < groups->cluster_count; ++group_index)
	{
		s_structure_cluster_group *group = &groups->clusters[group_index];
		for (long i = 0; i < group->count; ++i)
		{
			long owner = group->references[i];
			s_instanced_geometry_definition *definition = &globals->definitions[globals->instances[owner].definition_index];
			for (long j = 0; j < definition->list.count; ++j)
			{
				s_collision_surface *entry = &definition->list.entries[j];
				if ((entry->flags & 8) && slot_identifier(entry->slot, owner) == NONE)
				{
					slot_assign(owner, entry->slot, count, used);
					++count;
				}
			}
		}
	}
	if (g_current_game->simulation_mode == 4)
	{
		g_breakable_surface_slot_tables.active_slot_count = 0;
		for (long i = 0; i < 8; ++i) g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
	g_breakable_surface_slot_tables.assigned_entry_count = count;
}
