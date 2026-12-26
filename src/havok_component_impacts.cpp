// @flags /O2 /arch:SSE /Gr
/* The impacts of a physics component: finding the one that a contact belongs to, and making room for a new
   one. A component can have up to 15 impacts, and the whole game up to 32. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include "havok_component_impact_list.h"
#include "havok_component_impacts.h"
#include "game_state_module_callbacks.h"
#include "impacts.h"

#define MAXIMUM_IMPACTS 0x20
#define k_datum_index_mask 0xffff
#define k_rigid_body_can_record_impacts_flag 1

/* Each record in g_impacts has a priority equal to the squared distance to the nearest local
   player's camera, capped at 25,000,000. Smaller values take precedence. */
struct s_havok_impact
{
	short identifier;
	byte unknown02;
	char unknown03;
	real priority;
	byte unknown08[0xa0 - 0x8];
};

struct s_havok_impact_contact;

struct s_impact;
struct s_impact_data;

static inline s_havok_impact *havok_impact_get(long impact_index)
{
	return &((s_havok_impact *)g_impacts->data)[impact_index & k_datum_index_mask];
}

static inline long havok_component_impact_count(s_havok_component const *component)
{
	return component->impact_list_index == NONE ? 0 : havok_impact_list_get(component->impact_list_index)->count;
}

// Returns the first matching impact index or NONE. contact points to an s_impact_data.
// check_position also tests separation and, for more distant contacts, normal alignment.
// @retail 0x1d5460
long havok_component_impact_find(s_havok_component *component, s_havok_impact_contact const *contact, bool check_position)
{
	long list_index = component->impact_list_index;
	long slot_index;

	for (slot_index = 0; slot_index < havok_impact_list_count(list_index); slot_index++)
	{
		long impact_index = havok_impact_list_get(list_index)->impact_indices[slot_index];

		if (impact_matches_data((s_impact *)havok_impact_get(impact_index), (s_impact_data const *)contact, check_position))
		{
			return impact_index;
		}
	}
	return NONE;
}

// A specified body must allow impacts. NONE skips that test.
// A full component list drops the last qualifying entry in list order, which can differ from
// distance order. If only the global pool is full, try the last slot in the distance ranking.
// In either case the old impact must be farther away than the supplied squared-distance limit.
// @retail 0x1d5500
bool havok_component_impact_make_room(long rigid_body_index, s_havok_component *component, real maximum_camera_distance_squared)
{
	// The threshold is squared camera distance. Joint binding and impacts_assign_component_contacts
	// multiply it by 1.1.
	long evict_slot_index = NONE;
	bool has_room = false;

	if (rigid_body_index == NONE || (component->rigid_bodies.data[rigid_body_index].flags & k_rigid_body_can_record_impacts_flag))
	{
		if (havok_component_impact_count(component) == MAXIMUM_IMPACTS_PER_COMPONENT)
		{
			long slot_index;

			for (slot_index = 0; slot_index < havok_component_impact_count(component); slot_index++)
			{
				if (havok_impact_get(havok_impact_list_get(component->impact_list_index)->impact_indices[slot_index])->priority >
					maximum_camera_distance_squared)
				{
					evict_slot_index = slot_index;
				}
			}
		}
		if (havok_component_impact_count(component) >= MAXIMUM_IMPACTS_PER_COMPONENT && evict_slot_index == NONE)
		{
			goto done;
		}
		if (evict_slot_index != NONE)
		{
			impact_delete(havok_impact_list_get(component->impact_list_index)->impact_indices[evict_slot_index]);
		}
		else if (g_impacts->actual_count == MAXIMUM_IMPACTS)
		{
			// An empty last slot advances the cursor for the next call and gives NONE this time.
			long impact_index = impacts_last_sorted();

			if (impact_index != NONE && havok_impact_get(impact_index)->priority > maximum_camera_distance_squared)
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
		has_room = g_impacts->actual_count < MAXIMUM_IMPACTS &&
			havok_component_impact_count(component) < MAXIMUM_IMPACTS_PER_COMPONENT;
	}
done:
	return has_room;
}
