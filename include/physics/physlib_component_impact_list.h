/* A component keeps a list of impacts for sounds and effects. A vehicle can release the impacts
   of one friction point when it loses contact. A friction point is a ground contact such as a wheel. */

#ifndef PHYSLIB_COMPONENT_IMPACT_LIST_H
#define PHYSLIB_COMPONENT_IMPACT_LIST_H

#include "base_definitions.h"
#include "data_array.h"
#include "impacts.h"
#include "layout_checks.h"
#include "record_pool.h"

#define MAXIMUM_IMPACTS_PER_COMPONENT 15

/* Each record in g_impact_arrays lists one component's indices into g_impacts.
   Deletion fills the gap with the last index and frees the list when it empties. */
struct s_physlib_impact_list
{
	short salt;
	short count;
	long impact_indices[MAXIMUM_IMPACTS_PER_COMPONENT];
};
CHECK_SIZE(s_physlib_impact_list, 0x40);

struct s_physlib_component;

extern s_record_pool *g_impact_arrays;

/* Returns the component's impact list from g_impact_arrays. Requires a list index other than NONE. */
static inline s_physlib_impact_list *physlib_impact_list_get(long list_index)
{
	return &((s_physlib_impact_list *)g_impact_arrays->data)[list_index & k_record_pool_index_mask];
}

/* Returns the number of impacts in the list, or zero if list_index is NONE. */
static inline long physlib_impact_list_count(long list_index)
{
	return list_index == NONE ? 0 : physlib_impact_list_get(list_index)->count;
}

/* Appends an impact index to the component's list. Allocates the list on first use.
   Call physlib_component_impact_make_room first because this function does not check capacity. */
void __fastcall physlib_component_impact_add(s_physlib_component *component, long impact_index);

/* Releases one reference to each impact of this friction point that still has references.
   Friction points with the same pair of materials can share a sound. When updating that sound,
   the caller sets preserve to skip the scan. */
void __fastcall vehicle_release_contact_impacts(long const *object_index, long friction_point_index, bool preserve);

/* Walks the physics components to assign impacts to contacts and joints that lack them.
   A component can have no impact list yet. */
struct s_impact_component_iterator
{
	s_physlib_component *component;
	s_record_pool_iterator iterator;
};

#endif
