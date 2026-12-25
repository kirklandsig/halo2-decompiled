/* The list of impacts that a physics component owns, and the few fields of objects and impacts that the code
   around these lists reads. An impact is a contact that can make a sound and an effect (src/impacts.cpp). */

#ifndef HAVOK_COMPONENT_IMPACT_LIST_H
#define HAVOK_COMPONENT_IMPACT_LIST_H

#include "base_definitions.h"
#include "data_array.h"

#define MAXIMUM_IMPACTS_PER_COMPONENT 15

extern s_record_pool *g_impact_arrays;

/* Each record in g_impact_arrays lists the impacts of one component. */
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

/* A component without a list counts as having zero impacts. */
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

/* An impact. count is the number of contacts that hold it, and type the friction point of a vehicle that it
   belongs to, NONE for other contacts. */
struct s_component_impact_view
{
	byte unknown00[8];
	short count;
	byte unknown0a[3];
	char type;
	byte unknown0e[0xa0 - 0xe];
};

struct s_havok_component;

/* Adds an impact to the component's list, which is made with the first one. Nothing here checks for room
   in the list: havok_component_impact_make_room must have been called before. */
void __fastcall havok_component_impact_add(s_havok_component *component, long impact_index);

void __fastcall vehicle_release_contact_impacts(long const *object_index, long type, bool preserve);

#endif
