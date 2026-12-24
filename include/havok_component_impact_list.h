/* HAVOK_COMPONENT_IMPACT_LIST.H: views of an object's and a component's impact records, shared by
   src/havok_component_impact_list.cpp, src/vehicle_contact_impacts.cpp, src/havok_component_impacts.cpp and src/vehicle_ground_forces.cpp */

#ifndef HAVOK_COMPONENT_IMPACT_LIST_H
#define HAVOK_COMPONENT_IMPACT_LIST_H

#include "base_definitions.h"
#include "data_array.h"

#define MAXIMUM_IMPACTS_PER_COMPONENT 15

extern s_record_pool *g_impact_arrays;

/* a component's impacts (g_impact_arrays, 0x40 bytes) */
struct s_havok_impact_list
{
	short identifier;
	short count;
	long impact_indices[MAXIMUM_IMPACTS_PER_COMPONENT];
};

static inline s_havok_impact_list *havok_impact_list_get(long list_index)
{
	return &((s_havok_impact_list *)g_impact_arrays->data)[list_index & 0xffff];
}

static inline long havok_impact_list_count(long list_index)
{
	return list_index == NONE ? 0 : havok_impact_list_get(list_index)->count;
}

struct s_impact_object_view
{
	byte unknown00[0xb4];
	long component_index;
};

struct s_impact_object_header
{
	byte unknown00[8];
	s_impact_object_view *object;
};

struct s_component_impact_view
{
	byte unknown00[8];
	short count;
	byte unknown0a[3];
	char type;
	byte unknown0e[0xa0 - 0xe];
};

#endif
