// @flags /O2 /Ob1 /Gr
/* Which breakable surfaces are still whole, and how a network game shares that.
   The game reads the bits of the whole surfaces through breakable_surface_is_intact. For a network game
   breakable_surface_build_groups, at the end, gives the surfaces of a structure bsp (one section of the level) up
   to 256 slots, in eight groups of 32. Each group is one simulation entity, a record that the host keeps alike on
   all machines, and sends the state of its surfaces to them. An instance is one placed copy of a piece
   of scenery. Each copy has its own intact bits. */

#include "game_loop.h"
#include "structure_geometry.h"
#include <string.h>
#include "breakable_surface_groups.h"
#include "breakable_surface_state.h"
#include "simulation_entity_create.h"
#include "simulation_objects.h"
#include "bit_vector.h"
#if GAME_BUILD
#include "game_notes.h"
#endif

#define FALSE 0
#define TRUE 1

enum
{
	k_breakable_group_count = NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers),
	k_breakable_surface_slot_count = NUMBEROF(g_breakable_surface_slot_tables.slot_pairs),
	k_breakable_surface_slot_none = 0xff
};

#define k_collision_surface_breakable_flag 8
#define k_breakable_surfaces_per_group 32

s_collision_surface_list *g_structure_collision_bsp;

/* Returns a pointer to the intact bits in the loaded structure BSP. NONE selects the structure's own bits.
   An instance index selects that instance's byte. */
static inline byte *bsp_bit_vector(long instance_index)
{
	if (instance_index == NONE)
	{
		return ((s_breakable_surface_state *)g_breakable_surface_state)->structure_bits[g_scenario_loaded_structure];
	}
	return &((s_breakable_surface_state *)g_breakable_surface_state)->instance_bits[g_scenario_loaded_structure][instance_index];
}

// Deletes the entities of the groups, except on a client, and forgets them.
// @retail 0x185a30
void breakable_surface_release_groups(void)
{
	for (long i = 0; i < NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers); i++)
	{
		if (g_breakable_surface_slot_tables.slot_identifiers[i] != NONE &&
			g_current_game->simulation_mode != _simulation_distributed_client)
		{
			simulation_entity_delete(g_breakable_surface_slot_tables.slot_identifiers[i], i);
		}
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
	g_breakable_surface_slot_tables.active_group_count = 0;
}

// Clears the tables that map a surface to its network slot, and a network slot back to its surface.
// @retail 0x185a70
void breakable_surface_clear_mappings(void)
{
	for (long i = 0; i < k_breakable_surface_slot_count; i++)
	{
		g_breakable_surface_slot_tables.slot_pairs[i].breakable_index = NONE;
		g_breakable_surface_slot_tables.slot_pairs[i].instance_index = NONE;
	}
	memset(g_breakable_surface_slot_tables.entry_slots, k_breakable_surface_slot_none,
		sizeof(g_breakable_surface_slot_tables.entry_slots));
	memset(g_breakable_surface_slot_tables.owner_entry_slots, k_breakable_surface_slot_none,
		sizeof(g_breakable_surface_slot_tables.owner_entry_slots));
}

// Builds the groups again for a new structure bsp. Only distributed games need them.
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
	g_breakable_surface_slot_tables.active_group_count = 0;
	for (long i = 0; i < NUMBEROF(g_breakable_surface_slot_tables.slot_identifiers); i++)
	{
		g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
	}
}

// Tells whether a collision face exists, is breakable and has the given breakable number. An instance of NONE
// selects the structure itself.
// @retail 0x183f50
bool breakable_surface_matches_index(long instance_index, long surface_index, long breakable_index)
{
	bool result = false;
	s_bsp3d *list;

	if (instance_index == NONE)
	{
		list = (s_bsp3d *)g_structure_collision_bsp;
	}
	else
	{
		s_structure_bsp_tag *structure_bsp = g_loaded_level_section;
		if (instance_index >= 0 && instance_index < structure_bsp->instance_count)
		{
			list = &structure_bsp->instance_definitions[structure_bsp->instances[instance_index].definition_index].bsp;
		}
		else
		{
			list = NULL;
		}
	}

	if (list && surface_index >= 0 && surface_index < list->surface_count)
	{
		s_collision_bsp_surface_view *surface = &list->surfaces[surface_index];
		if ((surface->flags & k_collision_surface_breakable_flag) && surface->breakable_index == breakable_index)
		{
			result = true;
		}
	}
	return result;
}

#if GAME_BUILD
// Tells whether the instance tables have a place for a surface. The structure itself (NONE) always passes.
// The tables hold 8 bits for each of 1,024 instances, one instance after the other, and only the combined index
// instance_index * 8 + breakable_index is checked. So a number above 7 can pass and then names a bit of a later
// instance, as 255 does for each surface that cannot break. The game goes on with that bit. Only a place behind the
// last instance is refused.
bool breakable_surface_has_place(long instance_index, long breakable_index)
{
	long const surface_limit = s_breakable_surface_slot_tables::k_instance_breakable_surface_limit;

	return instance_index == NONE ||
		instance_index >= 0 && instance_index * surface_limit + breakable_index < k_structure_instance_limit * surface_limit;
}
#endif

// Returns the bits of the surfaces that are still whole, for the structure (NONE) or one of its instances.
// @retail 0x183fc0
byte *breakable_surface_intact_mask(long instance_index)
{
	return bsp_bit_vector(instance_index);
}

// Tells whether a surface is still whole. A bit of NONE (-1) always counts as intact. The number 255 of a face that
// cannot break is not NONE here: it is looked up like any other.
// @retail 0x184000
long breakable_surface_is_intact(long instance_index, long bit)
{
	if (bit != NONE)
	{
#if GAME_BUILD
		if (!breakable_surface_has_place(instance_index, bit))
			return TRUE;
#endif
		// The test reads a whole word even when the instance owns only one byte.
		dword *vector = (dword *)bsp_bit_vector(instance_index);
		if (!(vector[bit >> k_bit_vector_dword_shift] & (1 << (bit & k_bit_vector_dword_mask))))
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
#if GAME_BUILD
		else if (breakable_surface_has_place(instance_index, breakable_index))
#else
		else
#endif
		{
			slot_index = g_breakable_surface_slot_tables.owner_entry_slots[instance_index][breakable_index];
		}
	}
	if (slot_index != NONE)
	{
		result = g_breakable_surface_slot_tables.slot_identifiers[slot_index >> k_bit_vector_dword_shift];
	}
	return result;
}

s_breakable_surface_slot_tables g_breakable_surface_slot_tables;

// Returns the identifier of the group that holds this surface, or NONE if the group has no identifier.
// As in breakable_surface_get_group_entity, an unmapped surface selects group 7.
// With /Ob1 the group builder needs its own inline version of the entity lookup.
PRIVATE inline long group_entity_for_surface_inline(long breakable_index, long instance_index)
{
	long result = NONE;
	byte slot_index = k_breakable_surface_slot_none;

	if (breakable_index != NONE)
	{
		if (instance_index == NONE)
		{
			slot_index = g_breakable_surface_slot_tables.entry_slots[breakable_index];
		}
#if GAME_BUILD
		else if (breakable_surface_has_place(instance_index, breakable_index))
#else
		else
#endif
		{
			slot_index = g_breakable_surface_slot_tables.owner_entry_slots[instance_index][breakable_index];
		}
	}
	if (slot_index != NONE)
	{
		result = g_breakable_surface_slot_tables.slot_identifiers[slot_index >> k_bit_vector_dword_shift];
	}
	return result;
}

/* Records the network slot in both tables. The flags track which groups have received a surface,
   even if the host could not create an entity. Clients temporarily use group numbers as identifiers. */
__forceinline void slot_assign(long instance_index, long breakable_index, long slot_index, bool *group_used)
{
	long group_index = slot_index / k_breakable_surfaces_per_group;

	if (instance_index == NONE)
	{
		g_breakable_surface_slot_tables.entry_slots[breakable_index] = (byte)slot_index;
	}
	else
	{
		g_breakable_surface_slot_tables.owner_entry_slots[instance_index][breakable_index] = (byte)slot_index;
	}
	// Network updates use the slot to find the breakable surface and its instance.
	g_breakable_surface_slot_tables.slot_pairs[slot_index].breakable_index = breakable_index;
	g_breakable_surface_slot_tables.slot_pairs[slot_index].instance_index = instance_index;
	if (!group_used[group_index])
	{
		breakable_surface_group_create_entity(group_index);
		g_breakable_surface_slot_tables.active_group_count++;
		group_used[group_index] = true;
		if (g_current_game->simulation_mode == _simulation_distributed_client &&
			group_index >= 0 && group_index < k_breakable_group_count)
		{
			g_breakable_surface_slot_tables.slot_identifiers[group_index] = group_index;
		}
	}
}

#if GAME_BUILD
/* Tells whether a breakable surface can have the next slot. There are 256, and at most 8 for one instance. */
static bool slot_is_left(long instance_index, long breakable_index, long slot_index)
{
	if (slot_index < k_breakable_surface_slot_count && breakable_surface_has_place(instance_index, breakable_index) &&
		(instance_index == NONE || breakable_index < s_breakable_surface_slot_tables::k_instance_breakable_surface_limit))
		return true;
	port_game_note("this level has more breakable surfaces than a match keeps in step: a late player sees the rest whole");
	return false;
}
#endif

// Numbers the structure's breakable surfaces first, then those of its instances by cluster.
// A cluster is a region of the level. An instance can belong to several clusters, so the walk
// skips surfaces whose group already has an identifier.
// The host requests one entity per group of 32. Clients keep the mappings but clear the temporary
// identifiers and active group count at the end.
// @retail 0x185630
void breakable_surface_build_groups()
{
	s_structure_bsp_tag *structure_bsp = g_loaded_level_section;
	s_bsp3d *list = (s_bsp3d *)g_structure_collision_bsp;
	long slot_count = 0;
	bool group_used[k_breakable_group_count] = { false };

	// As in the original, once group 7 has an identifier, slot 0xff makes unmapped surfaces look assigned.
	// Reserve the first slots for the structure itself.
	for (long i = 0; i < list->surface_count; ++i)
	{
		s_collision_bsp_surface_view *surface = &list->surfaces[i];
		if ((surface->flags & k_collision_surface_breakable_flag) &&
			group_entity_for_surface_inline(surface->breakable_index, NONE) == NONE
#if GAME_BUILD
			&& slot_is_left(NONE, surface->breakable_index, slot_count)
#endif
			)
		{
			slot_assign(NONE, surface->breakable_index, slot_count, group_used);
			++slot_count;
		}
	}

	// Instances can occur in several clusters. Skip surfaces whose group already has an identifier.
	s_structure_bsp_tag *clusters_view = structure_bsp;
	for (long cluster_index = 0; cluster_index < clusters_view->cluster_count; ++cluster_index)
	{
		s_level_cluster *cluster = &clusters_view->clusters[cluster_index];
		for (long i = 0; i < cluster->instance_count; ++i)
		{
			// This walk reads the stored instance index as a signed short.
			long instance_index = ((short *)cluster->instance_indices)[i];
			s_structure_instance_definition *definition =
				&structure_bsp->instance_definitions[structure_bsp->instances[instance_index].definition_index];
			for (long j = 0; j < definition->bsp.surface_count; ++j)
			{
				s_collision_bsp_surface_view *surface = &definition->bsp.surfaces[j];
				if ((surface->flags & k_collision_surface_breakable_flag) &&
					group_entity_for_surface_inline(surface->breakable_index, instance_index) == NONE
#if GAME_BUILD
					&& slot_is_left(instance_index, surface->breakable_index, slot_count)
#endif
					)
				{
					slot_assign(instance_index, surface->breakable_index, slot_count, group_used);
					++slot_count;
				}
			}
		}
	}

	// A client will receive the real group identifiers from the host.
	if (g_current_game->simulation_mode == _simulation_distributed_client)
	{
		g_breakable_surface_slot_tables.active_group_count = 0;
		for (long i = 0; i < k_breakable_group_count; ++i)
		{
			g_breakable_surface_slot_tables.slot_identifiers[i] = NONE;
		}
	}
	g_breakable_surface_slot_tables.assigned_entry_count = slot_count;
}
