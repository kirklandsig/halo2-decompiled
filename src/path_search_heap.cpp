/* Sets up a path search and keeps the binary heap of its open nodes, the cheapest at entry 1. */
#include "base_definitions.h"
#include "globals.h"
#include "path.h"
#include <string.h>

// @flags /O2 /Gr

/* the structure bsp's pathfinding data (g_loaded_level_section) */
struct s_structure_bsp_path_view
{
	byte unknown00[0xc4];
	long pathfinding_count;
	void *pathfinding;
};

// Prepares a search in the current structure. Without a location no link is left out. Without settings all of
// them are zero, which allows no surface records, only the edges between sectors. The last parameter shares
// its place in the state with the pointer to an avoidance cache, so 0 also means that there is none.
// @retail 0x271300
void path_search_initialize(s_path_search_state *state, s_path_location const *location, s_path_settings const *settings,
	s_path_source const *source, long flags)
{
	s_structure_bsp_path_view *bsp;
	void *pathfinding;

	state->destination_valid = 0;
	state->closest_node_index = NONE;
	state->node_count = 0;
	state->heap_count = 0;
	if (location)
	{
		state->location = *location;
	}
	else
	{
		state->location.exclusion_mask = 0;
		state->location.entry_count = 0;
	}
	bsp = (s_structure_bsp_path_view *)g_loaded_level_section;
	pathfinding = NULL;
	if (bsp->pathfinding_count > 0)
	{
		pathfinding = bsp->pathfinding;
	}
	state->pathfinding = pathfinding;
	state->source = *source;
	state->flags = flags;
	state->forces_obstacle_avoidance = false;
	if (settings)
	{
		state->settings = *settings;
	}
	else
	{
		memset(&state->settings, 0, sizeof(state->settings));
	}
	state->flight_point_count = 0;
}

// Moves a heap entry up while its parent costs more, and keeps the heap index of each moved node right.
// @retail 0x271e50
PRIVATE void path_heap_sift_up(s_path_search_state *state, short index)
{
	short node = state->heap[index].node;
	short cost = state->heap[index].cost;

	while (index > 1)
	{
		short parent = index >> 1;
		short parent_node = state->heap[parent].node;
		short parent_cost = state->heap[parent].cost;
		if (cost >= parent_cost)
		{
			break;
		}
		state->heap[index].node = parent_node;
		state->heap[index].cost = parent_cost;
		state->nodes[parent_node].heap_index = index;
		index = parent;
	}

	state->heap[index].node = node;
	state->heap[index].cost = cost;
	state->nodes[node].heap_index = index;
}

// Moves a heap entry down while a child costs less, and keeps the heap index of each moved node right.
// @retail 0x271ef0
PRIVATE void path_heap_sift_down(s_path_search_state *state, short index)
{
	short cost;
	short node;
	node = state->heap[index].node;
	cost = state->heap[index].cost;

	for (;;)
	{
		short best = index;
		short best_node = node;
		short best_cost = cost;
		short i = 0;
		short child = index * 2;
		for (; i < 2; i++, child++)
		{
			if (child >= state->heap_count)
			{
				break;
			}
			short child_cost = state->heap[child].cost;
			if (child_cost < best_cost)
			{
				best_node = state->heap[child].node;
				best = child;
				best_cost = child_cost;
			}
		}
		if (best == index)
		{
			break;
		}
		state->heap[index].cost = best_cost;
		state->heap[index].node = best_node;
		state->nodes[best_node].heap_index = index;
		index = best;
	}

	state->heap[index].node = node;
	state->heap[index].cost = cost;
	state->nodes[node].heap_index = index;
}
