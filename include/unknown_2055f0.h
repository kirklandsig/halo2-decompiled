/* UNKNOWN_2055F0.H: views of an object's and a component's impact records, shared by
   src/unknown_2055f0.cpp, src/unknown_2078f0.cpp, src/unknown_1d5460.cpp and src/unknown_206090.cpp */

#ifndef UNKNOWN_2055F0_H
#define UNKNOWN_2055F0_H

#include "unknown_11c920.h"
#include "data_array.h"

#define MAXIMUM_IMPACTS_PER_COMPONENT 15

extern s_record_pool *g_51ec00;

/* a component's impacts (g_51ec00, 0x40 bytes) */
struct s_havok_impact_list
{
	short identifier;
	short count;
	long impact_indices[MAXIMUM_IMPACTS_PER_COMPONENT];
};

static inline s_havok_impact_list *havok_impact_list_get(long list_index)
{
	return &((s_havok_impact_list *)g_51ec00->data)[list_index & 0xffff];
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
