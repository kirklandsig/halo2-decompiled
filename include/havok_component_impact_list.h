/* A component keeps a list of impacts for sounds and effects. A vehicle can release the impacts
   of one friction point when it loses contact. */

#ifndef HAVOK_COMPONENT_IMPACT_LIST_H
#define HAVOK_COMPONENT_IMPACT_LIST_H

#include "base_definitions.h"
#include "data_array.h"

#define MAXIMUM_IMPACTS_PER_COMPONENT 15
#define k_havok_datum_index_mask 0xffff

/* Each record in g_impact_arrays lists one component's indices into g_impacts.
   Deletion fills the gap with the last index and frees the list when it empties. */
struct s_havok_impact_list
{
	short identifier;
	short count;
	long impact_indices[MAXIMUM_IMPACTS_PER_COMPONENT];
};

/* The vehicle supplies the component whose impacts belong to its friction points. */
struct s_impact_object_view
{
	byte unknown00[0xb4];
	long component_index;
};

/* Entry in g_object_headers for the vehicle. */
struct s_impact_object_header
{
	byte unknown00[8];
	s_impact_object_view *object;
};

/* A record in g_impacts as the vehicle sees it. */
struct s_component_impact_view
{
	byte unknown00[8];
	short count; // References held by contacts, joints or vehicle friction points
	byte unknown0a[3];
	char type; // Vehicle friction point index, or NONE
	byte unknown0e[0xa0 - 0xe];
};

struct s_havok_component;

extern s_record_pool *g_impact_arrays;

/* Requires a list index other than NONE. */
static inline s_havok_impact_list *havok_impact_list_get(long list_index)
{
	return &((s_havok_impact_list *)g_impact_arrays->data)[list_index & k_havok_datum_index_mask];
}

/* A component without a list counts as having zero impacts. */
static inline long havok_impact_list_count(long list_index)
{
	return list_index == NONE ? 0 : havok_impact_list_get(list_index)->count;
}

/* Allocates the list on first use and appends without checking capacity.
   Call havok_component_impact_make_room first. */
void __fastcall havok_component_impact_add(s_havok_component *component, long impact_index);

/* Releases one reference to each impact of this friction point with a positive count.
   The shared sound pass sets preserve to skip the scan. */
void __fastcall vehicle_release_contact_impacts(long const *object_index, long friction_point_index, bool preserve);

#endif
