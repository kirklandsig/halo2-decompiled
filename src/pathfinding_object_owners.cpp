// @flags /O2 /arch:SSE /Gr
/* Connects placed scenery and machines to the pathfinding surfaces they own in the loaded part of the level (BSP).
   path_bind_objects_to_bsp assigns owners and applies each object's obstacle policy.
   path_get_object_owner_index looks up the owner of a single object.
   path_collect_placed_objects lists scenery and machines in scenario order and reserves slots for BSP instances.
   The placement identifier spans the two 32-bit fields identifier and identifier_info. */

#include "pathfinding_object_owners.h"
#include "object_datum.h"
#include "tag_links.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include <string.h>
#include "object_transforms.h"
#include "scenery.h"

enum
{
	k_empty_placement_byte = 0xff, /* Fills each slot with NONE. */
	_pathfinding_skip_obstacle = 0,
	_pathfinding_bsp_owner = 1,
	_pathfinding_keep_obstacle = 2,
	_pathfinding_default = 3,
	_machine_keep_obstacle = 0,
	_machine_bsp_owner = 1,
	_machine_skip_obstacle = 2,
	k_object_has_pathfinding_flag = 0x400000,
	k_object_skip_pathfinding_obstacle_flag = 0x800000
};

// Scenario placement counts include objects that have not been created.
struct s_path_object_counts
{
	byte unknown00[0x50];
	long scenery_count;
	byte unknown54[0xa8 - 0x54];
	long machine_count;
};

CHECK_OFFSET(s_path_object_counts, scenery_count, 0x50);
CHECK_OFFSET(s_path_object_counts, machine_count, 0xa8);

// Returns the combined scenery and machine count in the low 16 bits.
__forceinline long path_count_placed_objects(s_path_object_counts const *counts)
{
	return (word)(counts->scenery_count + counts->machine_count);
}

// Fills objects with the indices of placed scenery, then machines, each in scenario order.
// Missing objects and BSP instances have slots set to NONE. Returns the slot count even if it exceeds
// maximum_count. A slot at or above maximum_count ends the walk for that object type.
// @retail 0x2960e0
long path_collect_placed_objects(s_path_object_counts *counts, long *objects, long maximum_count)
{
	memset(objects, k_empty_placement_byte, maximum_count * sizeof(long));
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, k_object_scenery_flag, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long placement_index = NONE;
		if (scenario_find_placed_object(
			(s_placement_identifier const *)&((s_object_common_datum *)state.object)->identifier, &placement_index))
		{
			short slot = (short)placement_index;
#if GAME_BUILD /* A place past 32,767 comes out negative, in front of objects. */
			if (slot < 0)
				break;
#endif
			if (slot >= maximum_count)
				break;
			objects[slot] = state.iterator.object_index;
		}
	}

	// Machines follow the entire scenery table, including its empty slots.
	s_path_object_counts const *base_counts = counts;
	object_iterator_new(&state.iterator, k_object_machine_flag, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != NULL)
	{
		long placement_index = NONE;
		if (scenario_find_placed_object(
			(s_placement_identifier const *)&((s_object_common_datum *)state.object)->identifier, &placement_index))
		{
			short slot = (short)(base_counts->scenery_count + (short)placement_index);
#if GAME_BUILD
			if (slot < 0)
				break;
#endif
			if (slot >= maximum_count)
				break;
			objects[slot] = state.iterator.object_index;
		}
	}

	// The slot numbers and the BSP instance count use only the low short.
	short instance_count = (short)g_loaded_level_section->instance_count;
	for (short instance_index = 0; instance_index < instance_count; instance_index++)
	{
		short slot = (short)(path_count_placed_objects(counts) + instance_index);
#if GAME_BUILD
		if (slot < 0)
			break;
#endif
		if (slot >= maximum_count)
			break;
		objects[slot] = NONE;
	}
	return counts->scenery_count + counts->machine_count + instance_count;
}

// Returns the owner index for scenery or a machine, or NONE if the object has no owner.
// @retail 0x296230
short path_get_object_owner_index(long object_index)
{
	short result = NONE;
	s_pathfinding_object *object = (s_pathfinding_object *)object_get(object_index);
	if (object->type == _object_kind_scenery)
		result = object->scenery_pathfinding_index;
	else if (object->type == _object_kind_machine)
		result = object->machine_pathfinding_index;
	return result;
}

struct s_machine_pathfinding_definition
{
	byte unknown00[0x130];
	short pathfinding_policy;
};
CHECK_OFFSET(s_machine_pathfinding_definition, pathfinding_policy, 0x130);

struct s_path_owner_reference
{
	short unknown00;
	short owner_index;
};
CHECK_SIZE(s_path_owner_reference, 4);

// Scenery and machine placements store their per-BSP owner arrays at different offsets.
struct s_path_object_placement
{
	byte unknown00[0x40];
	long machine_owner_count;
	s_path_owner_reference *machine_owners;
	byte unknown48[8];
	long scenery_owner_count;
	s_path_owner_reference *scenery_owners;
};

// Refreshes a collidable object's record in the clusters it occupies.
// Keep this inline declaration for the original compiler's choice of calls. The definition is in
// object_transforms.cpp.
inline void object_refresh_cluster_record(long object_index);

// Binds placed scenery and machines to the BSP's pathfinding data according to their obstacle policies.
// Rebinding clears the old owner. A previously set skip flag survives the change of BSP.
// @retail 0x295e60
void path_bind_objects_to_bsp(short bsp_index)
{
	struct
	{
		s_pathfinding_object *object;
		s_object_table_cursor iterator;
	} state;

	// Scenery placements can override the definition's pathfinding policy.
	object_iterator_new(&state.iterator, k_object_scenery_flag, 0);
	while ((state.object = (s_pathfinding_object *)object_advance_walk(&state.iterator)) != NULL)
	{
		s_path_object_placement *placement = (s_path_object_placement *)scenario_find_placed_object(
			(s_placement_identifier const *)&((s_object_common_datum *)state.object)->identifier, NULL);
		dword *flags = &state.object->flags;
		*flags &= ~k_object_has_pathfinding_flag;
		state.object->scenery_pathfinding_index = NONE;
		if (placement)
		{
			switch (scenery_get_pathfinding_policy(state.object->definition_index, (s_scenery_placement *)placement))
			{
			case _pathfinding_skip_obstacle:
			case _pathfinding_default:
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			case _pathfinding_bsp_owner:
				if (bsp_index < placement->scenery_owner_count)
				{
					s_path_owner_reference *entry = &placement->scenery_owners[bsp_index];
					state.object->scenery_pathfinding_index = entry->owner_index;
					if (entry->owner_index != NONE)
						*flags |= k_object_has_pathfinding_flag;
				}
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			}
		}
		object_refresh_cluster_record(state.iterator.object_index);
	}

	// Machine definitions number the policies differently. Translate before binding the owner.
	object_iterator_new(&state.iterator, k_object_machine_flag, 0);
	while ((state.object = (s_pathfinding_object *)object_advance_walk(&state.iterator)) != NULL)
	{
		s_path_object_placement *placement = (s_path_object_placement *)scenario_find_placed_object(
			(s_placement_identifier const *)&((s_object_common_datum *)state.object)->identifier, NULL);
		dword *flags = &state.object->flags;
		*flags &= ~k_object_has_pathfinding_flag;
		state.object->machine_pathfinding_index = NONE;
		if (placement)
		{
			short policy = _pathfinding_default;
			if (state.object->definition_index != NONE)
			{
				s_machine_pathfinding_definition *definition = (s_machine_pathfinding_definition *)
					g_tag_instances[state.object->definition_index & k_tag_index_mask].bytes;
				switch (definition->pathfinding_policy)
				{
				case _machine_keep_obstacle:
					policy = _pathfinding_keep_obstacle;
					break;
				case _machine_bsp_owner:
					policy = _pathfinding_bsp_owner;
					break;
				case _machine_skip_obstacle:
					policy = _pathfinding_skip_obstacle;
					break;
				default:
					policy = _pathfinding_default;
					break;
				}
			}

			// An absent owner still leaves the skip flag set under the BSP policy.
			switch (policy)
			{
			case _pathfinding_skip_obstacle:
			case _pathfinding_default:
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			case _pathfinding_bsp_owner:
				if (bsp_index < placement->machine_owner_count)
				{
					s_path_owner_reference *entry = &placement->machine_owners[bsp_index];
					state.object->machine_pathfinding_index = entry->owner_index;
					if (entry->owner_index != NONE)
						*flags |= k_object_has_pathfinding_flag;
				}
				*flags |= k_object_skip_pathfinding_obstacle_flag;
				break;
			}
		}
		object_refresh_cluster_record(state.iterator.object_index);
	}
}
