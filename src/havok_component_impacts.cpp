// @flags /O2 /arch:SSE /Gr
/* HAVOK_COMPONENT_IMPACTS.CPP: the impacts of a havok component: each component may
   own a list (g_impact_arrays) of up to 15 impacts (g_impacts, at most 0x20) */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include "havok_component_impact_list.h"

#define MAXIMUM_IMPACTS 0x20

extern s_record_pool *g_impacts;
extern long g_impact_lowest_sorted_position; /* impacts.cpp */

/* an impact (g_impacts, 0xa0 bytes) */
struct s_havok_impact
{
	short identifier;
	byte unknown02;
	char unknown03;
	real priority;
	byte unknown08[0xa0 - 0x8];
};

struct s_havok_impact_contact;

/* impacts (impacts.cpp) */
struct s_impact;
struct s_impact_data;
bool impact_matches_data(s_impact *impact, s_impact_data const *data, bool check_position);
void impact_delete(long impact_index);
long impacts_last_sorted(void);

static inline s_havok_impact *havok_impact_get(long impact_index)
{
	return &((s_havok_impact *)g_impacts->data)[impact_index & 0xffff];
}

static inline long havok_component_impact_count(s_havok_component const *component)
{
	return component->impact_list_index == NONE ? 0 : havok_impact_list_get(component->impact_list_index)->count;
}

// @retail 0x1d5460
long havok_component_impact_find(s_havok_component *component, s_havok_impact_contact const *contact, bool check_position)
{
	long list_index = component->impact_list_index;
	long i;

	for (i = 0; i < havok_impact_list_count(list_index); i++)
	{
		long impact_index = havok_impact_list_get(list_index)->impact_indices[i];

		if (impact_matches_data((s_impact *)havok_impact_get(impact_index), (s_impact_data const *)contact, check_position))
		{
			return impact_index;
		}
	}
	return NONE;
}

// @retail 0x1d5500
bool havok_component_impact_make_room(long rigid_body_index, s_havok_component *component, real strength)
{
	long weakest = NONE;
	bool result = false;

	if (rigid_body_index == NONE || (component->rigid_bodies.data[rigid_body_index].flags & 1))
	{
		if (havok_component_impact_count(component) == MAXIMUM_IMPACTS_PER_COMPONENT)
		{
			long i;

			for (i = 0; i < havok_component_impact_count(component); i++)
			{
				if (havok_impact_get(havok_impact_list_get(component->impact_list_index)->impact_indices[i])->priority > strength)
				{
					weakest = i;
				}
			}
		}
		if (havok_component_impact_count(component) >= MAXIMUM_IMPACTS_PER_COMPONENT && weakest == NONE)
		{
			goto done;
		}
		if (weakest != NONE)
		{
			impact_delete(havok_impact_list_get(component->impact_list_index)->impact_indices[weakest]);
		}
		else if (g_impacts->actual_count == MAXIMUM_IMPACTS)
		{
			long impact_index = impacts_last_sorted();

			if (impact_index != NONE && havok_impact_get(impact_index)->priority > strength)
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
		result = g_impacts->actual_count < MAXIMUM_IMPACTS &&
			havok_component_impact_count(component) < MAXIMUM_IMPACTS_PER_COMPONENT;
	}
done:
	return result;
}
