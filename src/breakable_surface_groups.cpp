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

enum
{
	_simulation_distributed_client = 4,
	_simulation_distributed_authority = 5,
	k_maximum_structure_bsps = 16,
	k_structure_breakable_surface_bytes = 0x20,
	k_maximum_instanced_geometry_instances = 0x400,
	k_breakable_word_count = 8,
	k_breakable_surface_slot_count = 0x100,
	k_breakable_surface_slot_none = 0xff
};

#define k_collision_surface_breakable_flag 8
#define k_breakable_word_shift 5
#define k_breakable_surfaces_per_group 32

/* The 0x4201 bytes at g_breakable_surface_state. The first byte is the flag that lets surfaces break. The
   rest are bits that are set while a surface is whole, for each of the 16 structure bsps: 256 bits for the
   surfaces of the structure itself, and one byte for each of 0x400 instances of its geometry, for up to eight
   surfaces. */
struct s_bsp_bit_vectors
{
	byte unknown0;
	byte global_bits[k_maximum_structure_bsps][k_structure_breakable_surface_bytes];
	byte bits[k_maximum_structure_bsps][k_maximum_instanced_geometry_instances];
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
static inline byte *bsp_bit_vector(long instance_index)
{
	if (instance_index == NONE)
	{
		return ((s_bsp_bit_vectors *)g_breakable_surface_state)->global_bits[g_scenario_loaded_structure];
	}
	return &((s_bsp_bit_vectors *)g_breakable_surface_state)->bits[g_scenario_loaded_structure][instance_index];
}

// Deletes the entities of the groups, except in game mode 4 (a client), and forgets them.
// @retail 0x185a30
void breakable_surface_release_groups(void)
{
	for (long i = 0; i < NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers); i++)
	{
		if (g_breakable_surface_slot_tables.slot_identifiers[i] != NONE && g_current_game->simulation_mode != _simulation_distributed_client)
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
	for (long i = 0; i < k_breakable_surface_slot_count; i++)
	{
		g_breakable_surface_slot_tables.slot_pairs[i].b = NONE;
		g_breakable_surface_slot_tables.slot_pairs[i].a = NONE;
	}
	memset(g_breakable_surface_slot_tables.entry_slots, k_breakable_surface_slot_none, sizeof(g_breakable_surface_slot_tables.entry_slots));
	memset(g_breakable_surface_slot_tables.owner_entry_slots, k_breakable_surface_slot_none, sizeof(g_breakable_surface_slot_tables.owner_entry_slots));
}

// Builds the groups again for a new structure bsp. Only game modes 4 and 5, a client and a host, have groups.
// @retail 0x183ee0
void breakable_surface_initialize_for_bsp(void)
{
	long mode = g_current_game->simulation_mode;

	if (mode >= _simulation_distributed_client && mode <= _simulation_distributed_authority)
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

// Checks that a collision surface exists, is breakable and carries the given number. owner_index is the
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
		s_structure_bsp_view *structure_bsp = (s_structure_bsp_view *)g_loaded_level_section;
		if (owner_index >= 0 && owner_index < structure_bsp->instance_count)
		{
			list = &structure_bsp->definitions[structure_bsp->instances[owner_index].definition_index].list;
		}
		else
		{
			list = NULL;
		}
	}

	if (list && entry_index >= 0 && entry_index < list->count)
	{
		s_collision_surface *surface = &list->entries[entry_index];
		if ((surface->flags & k_collision_surface_breakable_flag) && surface->slot == slot)
		{
			result = true;
		}
	}
	return result;
}

// Returns the bits of the surfaces that are still whole, for the structure (NONE) or one of its instances.
// @retail 0x183fc0
byte *breakable_surface_intact_mask(long instance_index)
{
	return bsp_bit_vector(instance_index);
}

// Tells whether a surface is still whole. bit is the number of the surface; for NONE the answer is always
// yes.
// @retail 0x184000
long breakable_surface_is_intact(long instance_index, long bit)
{
	if (bit != NONE)
	{
		dword *vector = (dword *)bsp_bit_vector(instance_index);
		if (!(vector[bit >> 5] & (1 << (bit & 31))))
		{
			return FALSE;
		}
	}
	return TRUE;
}

// Looks up the group entity for a breakable surface number in an instance (NONE for the structure).
// An unmapped surface or a surface number of NONE leaves the unsigned slot byte at 0xff.
// This differs from NONE (-1), so the lookup returns group 7's identifier, which may itself be NONE.
// @retail 0x184400
long breakable_surface_get_group_entity(long breakable_index, long instance_index)
{
	long result = NONE;
	byte slot_index = k_breakable_surface_slot_none;

	if (breakable_index != NONE)
	{
		if (instance_index == NONE)
		{
			slot_index = g_breakable_surface_slot_tables.entry_slots[breakable_index];
		}
		else
		{
			slot_index = g_breakable_surface_slot_tables.owner_entry_slots[instance_index][breakable_index];
		}
	}
	if (slot_index != NONE)
	{
		result = g_breakable_surface_slot_tables.slot_identifiers[slot_index >> k_breakable_word_shift];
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
	byte slot_index = k_breakable_surface_slot_none;

	if (entry != NONE)
	{
		if (owner == NONE)
		{
			slot_index = g_breakable_surface_slot_tables.entry_slots[entry];
		}
		else
		{
			slot_index = g_breakable_surface_slot_tables.owner_entry_slots[owner][entry];
		}
	}
	if (slot_index != NONE)
	{
		result = g_breakable_surface_slot_tables.slot_identifiers[slot_index >> k_breakable_word_shift];
	}
	return result;
}

/* Records the network slot in both tables. The used flags track which groups have received a surface,
   even if the host could not create an entity. Clients temporarily use group numbers as identifiers. */
__forceinline void slot_assign(long owner, long entry, long slot_index, bool *used)
{
	long group_index = slot_index / k_breakable_surfaces_per_group;

	if (owner == NONE)
	{
		g_breakable_surface_slot_tables.entry_slots[entry] = (byte)slot_index;
	}
	else
	{
		g_breakable_surface_slot_tables.owner_entry_slots[owner][entry] = (byte)slot_index;
	}
	g_breakable_surface_slot_tables.slot_pairs[slot_index].b = entry;
	g_breakable_surface_slot_tables.slot_pairs[slot_index].a = owner;
	if (!used[group_index])
	{
		breakable_surface_group_create_entity(group_index);
		g_breakable_surface_slot_tables.active_slot_count++;
		used[group_index] = true;
		if (g_current_game->simulation_mode == _simulation_distributed_client && group_index >= 0 && group_index < k_breakable_word_count)
		{
			g_breakable_surface_slot_tables.slot_identifiers[group_index] = group_index;
		}
	}
}

// Numbers the structure's breakable surfaces first, then those of its instances by cluster. The host
// requests one entity per group of 32. Clients (mode 4) keep the mappings but clear the temporary
// identifiers and active group count at the end.
// @retail 0x185630
void breakable_surface_build_groups()
{
	s_structure_bsp_view *structure_bsp = (s_structure_bsp_view *)g_loaded_level_section;
	s_collision_surface_list *list = g_structure_collision_bsp;
	long count = 0;
	bool group_used[k_breakable_word_count] = { false };
	for (long i = 0; i < list->count; ++i)
	{
		s_collision_surface *surface = &list->entries[i];
		if ((surface->flags & k_collision_surface_breakable_flag) && slot_identifier(surface->slot, NONE) == NONE)
		{
			slot_assign(NONE, surface->slot, count, group_used);
			++count;
		}
	}
	s_structure_clusters_view *clusters_view = (s_structure_clusters_view *)structure_bsp;
	for (long cluster_index = 0; cluster_index < clusters_view->cluster_count; ++cluster_index)
	{
		s_structure_cluster_group *cluster = &clusters_view->clusters[cluster_index];
		for (long i = 0; i < cluster->count; ++i)
		{
			long instance_index = cluster->references[i];
			s_instanced_geometry_definition *definition = &structure_bsp->definitions[structure_bsp->instances[instance_index].definition_index];
			for (long j = 0; j < definition->list.count; ++j)
			{
				s_collision_surface *surface = &definition->list.entries[j];
				if ((surface->flags & k_collision_surface_breakable_flag) && slot_identifier(surface->slot, instance_index) == NONE)
				{
					slot_assign(instance_index, surface->slot, count, group_used);
					++count;
				}
			}
		}
	}
	if (g_current_game->simulation_mode == _simulation_distributed_client)
	{
		g_breakable_surface_slot_tables.active_slot_count = 0;
		for (long i = 0; i < k_breakable_word_count; ++i)
		{
			g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
		}
	}
	g_breakable_surface_slot_tables.assigned_entry_count = count;
}
