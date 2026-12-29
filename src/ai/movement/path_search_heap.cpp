/* Sets up a path search and orders the binary heap of its open nodes, the cheapest at entry 1.
   A node is open while it waits for the search to explore it. path_heap_push and path_heap_pop
   in path.cpp add and remove nodes.
   Once path_search_run starts, heap_count is the next free slot. An empty heap has heap_count 1. */
#include "base_definitions.h"
#include "globals.h"
#include "path.h"
#include "actor_path_maneuvers.h"
#include <string.h>

// @flags /O2 /Gr

// Prepares a path search from source in the loaded level section. link_exclusions holds saved links and the
// mask of those that a retry leaves out. Without it no link is excluded. Without settings only ordinary edges are
// allowed. avoidance_cache_address is the address of an s_avoidance_cache, which keeps the obstacles and detour
// searches between calls. Zero means no cache.
// @retail 0x271300
void path_search_initialize(s_path_search_state *state, s_path_link_exclusions const *link_exclusions,
	s_path_settings const *settings, s_path_source const *source, long avoidance_cache_address)
{
	s_structure_bsp_tag *bsp;
	s_pathfinding_data *pathfinding;

	state->destination_valid = 0;
	state->closest_node_index = NONE;
	state->node_count = 0;
	state->heap_count = 0;
	if (link_exclusions)
	{
		state->link_exclusions = *link_exclusions;
	}
	else
	{
		state->link_exclusions.exclusion_mask = 0;
		state->link_exclusions.saved_link_count = 0;
	}
	bsp = g_loaded_level_section;
	pathfinding = NULL;
	if (bsp->pathfinding_count > 0)
	{
		pathfinding = bsp->pathfinding;
	}
	state->pathfinding = pathfinding;
	state->source = *source;
	state->avoidance_cache_address = avoidance_cache_address;
	state->forces_obstacle_avoidance = false;
	if (settings)
	{
		state->settings = *settings;
	}
	else
	{
		memset(&state->settings, 0, sizeof(state->settings));
	}
	state->flight_point_cache.point_count = 0;
}

// Moves the entry at index toward the root until its parent costs no more than it does.
// Each node that changes its slot gets its new heap_index.
// @retail 0x271e50
PRIVATE void path_heap_sift_up(s_path_search_state *state, short index)
{
	short node = state->heap[index].node;
	short cost = state->heap[index].cost;

	while (index > k_path_heap_root)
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

// Moves the entry at index away from the root until neither child costs less.
// At each step the cheaper child takes its place. Each node that changes its slot gets its new heap_index.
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
		short child_number = 0;
		short child = index * 2;
		for (; child_number < 2; child_number++, child++)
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
