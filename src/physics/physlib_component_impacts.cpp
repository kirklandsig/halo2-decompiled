// @flags /O2 /arch:SSE /Gr
/* Matches contacts to the impacts that drive sounds and effects and makes room for new impacts.
   A component can have up to 15 impacts, and the whole game up to 32. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "physlib_components.h"
#include "physlib_component_impact_list.h"
#include "physlib_component_impacts.h"
#include "game_state_module_callbacks.h"
#include "impacts.h"

// Returns the impact in the pool slot named by the low bits of its index.
static inline s_impact *physlib_impact_get(long impact_index)
{
	return &((s_impact *)g_impacts->data)[impact_index & k_record_pool_index_mask];
}

// Returns the component's impact count, or zero if it has no list.
static inline long physlib_component_impact_count(s_physlib_component const *component)
{
	return component->impact_list_index == NONE ? 0 : physlib_impact_list_get(component->impact_list_index)->count;
}

// Returns the first matching impact index or NONE.
// check_position also tests separation and, for more distant contacts, normal alignment.
// @retail 0x1d5460
long physlib_component_impact_find(s_physlib_component *component, s_impact_data const *contact, bool check_position)
{
	long list_index = component->impact_list_index;
	long slot_index;

	for (slot_index = 0; slot_index < physlib_impact_list_count(list_index); slot_index++)
	{
		long impact_index = physlib_impact_list_get(list_index)->impact_indices[slot_index];

		if (impact_matches_data(physlib_impact_get(impact_index), contact, check_position))
		{
			return impact_index;
		}
	}
	return NONE;
}

// Tries to make room for an impact and returns true if both the component list and global pool have room.
// A specified body must allow impacts. A larger priority value makes an impact easier to drop.
// A full list drops the last entry in list order whose priority exceeds replacement_priority_threshold.
// If only the pool is full, only its last entry in priority order can be dropped under the same condition.
// @retail 0x1d5500
bool physlib_component_impact_make_room(long rigid_body_index, s_physlib_component *component, real replacement_priority_threshold)
{
	// Priority starts as the squared distance to the nearest local camera, capped at 25000000.
	// With no local camera it starts at that limit. The impact update multiplies it by 1.5 for
	// an impact with sounds or effects. A larger value makes the impact easier to drop.
	// The new impact's squared camera distance supplies the replacement threshold. Joint binding
	// and impacts_assign_component_contacts multiply that squared distance by 1.1.
	long evict_slot_index = NONE;
	bool has_room = false;

	if (rigid_body_index == NONE || (component->rigid_bodies.data[rigid_body_index].flags & k_physlib_rigid_body_records_impacts_flag))
	{
		if (physlib_component_impact_count(component) == MAXIMUM_IMPACTS_PER_COMPONENT)
		{
			long slot_index;

			for (slot_index = 0; slot_index < physlib_component_impact_count(component); slot_index++)
			{
				if (physlib_impact_get(physlib_impact_list_get(component->impact_list_index)->impact_indices[slot_index])->priority >
					replacement_priority_threshold)
				{
					evict_slot_index = slot_index;
				}
			}
		}
		if (physlib_component_impact_count(component) >= MAXIMUM_IMPACTS_PER_COMPONENT && evict_slot_index == NONE)
		{
			goto done;
		}
		if (evict_slot_index != NONE)
		{
			impact_delete(physlib_impact_list_get(component->impact_list_index)->impact_indices[evict_slot_index]);
		}
		else if (g_impacts->actual_count == k_maximum_impacts)
		{
			// An empty last slot advances the cursor for the next call and gives NONE this time.
			long impact_index = impacts_last_sorted();

			if (impact_index != NONE && physlib_impact_get(impact_index)->priority > replacement_priority_threshold)
			{
				impact_delete(impact_index);
				if (g_impact_lowest_sorted_position > 0)
				{
					g_impact_lowest_sorted_position--;
				}
				else
				{
					g_impact_lowest_sorted_position = NONE;
				}
			}
		}
		has_room = g_impacts->actual_count < k_maximum_impacts &&
			physlib_component_impact_count(component) < MAXIMUM_IMPACTS_PER_COMPONENT;
	}
done:
	return has_room;
}
