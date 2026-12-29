// @flags /O2 /arch:SSE /Gr
/* Finds detours for an actor's open-ground path steps. On request, checks for the first
   blocking object on open ground and chooses an action if one applies.
   Start at avoidance_build_path_steps, at the end. It copies special moves such as jumps
   unchanged and calls avoidance_search for each open stretch with obstacles.
   The search treats obstacles as circles in the XY plane. A binary heap ranks possible
   turns by estimated total path length. Each turn lies in a sector, a walkable region
   of the level. The point2f casts use just the horizontal coordinates of a 3D point. */

#include "base_definitions.h"
#include "bit_vector.h"
#include "real_math_types.h"
#include "path_obstacles_and_smoothing.h"
#include "path_sector_traces.h"
#include "globals.h"
#include <math.h>
#include <string.h>
#include "vector2f_products.h"
#include "avoidance_search.h"
#include "vector_magnitudes.h"
#include "path_node_bindings.h"
#include "actor_path_maneuvers.h"
#include "path.h"
#include "slot_handler.h"
#include "actor_behavior.h"
#include "layout_checks.h"

CHECK_OFFSET(s_path_search_state, destination_radius, 0x6c);

enum
{
	k_maximum_avoidance_nodes = 64,
	k_maximum_avoidance_obstacle_words = 2
};

// The side of an obstacle on which a detour passes, looking from the node toward the obstacle
enum
{
	_avoidance_side_right = 0,
	_avoidance_side_left = 1,
	k_avoidance_side_count = 2
};

#define k_avoidance_maximum_distance 3.4028235e38f
#define k_avoidance_direction_epsilon 0.0001f
#define k_avoidance_minimum_radius 0.2f
#define k_avoidance_goal_sector_tolerance 0.2f
#define k_avoidance_foot_search_radius 4.0f
#define k_avoidance_vehicle_search_radius 20.0f
#define k_avoidance_final_segment_margin 0.25f

#define k_path_setting_allow_vault 8
#define k_path_setting_allow_leap 0x10
#define k_path_setting_allow_climb 0x20

/* One point of a possible detour: the start, a turn beside an obstacle or an endpoint.
   Circles that touch or overlap after expansion by the clearance radius form a group.
   A detour goes left or right around a group. For a turn, group is the group it goes around.
   original_blocker is the obstacle that blocked a straight line to the goal and led to this turn.
   Another obstacle can supply the tangent around the original blocker.
   Both fields are NONE at the start and at endpoints added at or near the goal. */
struct s_avoidance_node
{
	point2f position;
	long sector_index;
	// Direction and remaining distance on a straight line to the goal.
	point2f direction;
	real distance;
	short group;
	short original_blocker;
	bool is_left_side;
	byte unknown1d;
	/* The last node before the goal's group tracks one approach on each side of that group.
	   Each entry is the index of the last node of that approach, or NONE.
	   The index advances only when a new node extends the recorded node directly. */
	short goal_approach_indices[k_avoidance_side_count];
	byte unknown22[2];
	/* For detours, the cost includes the path so far and the straight-line distance left. */
	real cost;
	short parent;
	/* Count branches and dead ends. Once all branches fail, this node is a dead end too. */
	short branch_count;
	short failed_branches;
	/* This identifies the blocking group, or NONE if no group was recorded. */
	short blocking_group;
	bool dead_end;
	byte unknown31[3];
};

/* The state of one detour search: its inputs, the nodes found so far and the heap of nodes still to try.
   radius is the clearance radius. goal_node_index is the last node of the path found, or NONE.
   Following the parents from there leads back to the start.
   fallback_index records the nearest fallback candidate beside the goal's group. If all branches fail,
   blocking_group records the group passed up to the root, which can be NONE. */
struct s_avoidance_search
{
	real radius;
	byte can_cross_broken_surfaces;
	byte unknown05[3];
	s_obstacle_list *obstacles;
	s_structure_bsp_tag const *level_section;
	point2f goal;
	long goal_sector_index;
	/* This identifies the group containing the goal after expansion, or NONE if none contains it. */
	short goal_group;
	short goal_node_index;
	short fallback_index;
	byte unknown22[2];
	real fallback_distance;
	bool reached_goal;
	bool ignores_flagged_obstacles;
	short node_count;
	s_avoidance_node nodes[k_maximum_avoidance_nodes];
	short heap_count;
	short heap[k_maximum_avoidance_nodes];
	short blocking_group;
};

// Moves a heap entry up while its parent costs more.
// @retail 0x2c3550
void avoidance_heap_sift_up(s_avoidance_search *search, short index)
{
	while (index > 0)
	{
		short parent = (index - 1) >> 1;
		short parent_node = search->heap[parent];

		if (!(search->nodes[parent_node].cost > search->nodes[search->heap[index]].cost))
		{
			break;
		}
		search->heap[parent] = search->heap[index];
		search->heap[index] = parent_node;
		index = parent;
	}
}

// Moves a heap entry down while a child costs less.
// @retail 0x2c35c0
void avoidance_heap_sift_down(s_avoidance_search *search, short index)
{
	if (index >= search->heap_count)
	{
		return;
	}
	for (;;)
	{
		short count = search->heap_count;
		short smallest = index;
		short child = index * 2 + 1;

		if (child < count && search->nodes[search->heap[index]].cost > search->nodes[search->heap[child]].cost)
		{
			smallest = child;
		}
		child = index * 2 + 2;
		if (child < count && search->nodes[search->heap[smallest]].cost > search->nodes[search->heap[child]].cost)
		{
			smallest = child;
		}
		if (smallest == index)
		{
			break;
		}
		{
			short node = search->heap[index];
			short other = search->heap[smallest];

			search->heap[smallest] = node;
			search->heap[index] = other;
		}
		index = smallest;
	}
}

/* Marks dead ends and passes the blocking group up the path until a parent has a branch left.
   The search records the root's blocking group if the root becomes a dead end. */
// @retail 0x2c3cc0
void avoidance_mark_path(s_avoidance_search *search, short index, short blocking_group)
{
	while (index != NONE)
	{
		s_avoidance_node *node = &search->nodes[index];
		s_avoidance_node *parent;

		node->dead_end = true;
		if (node->blocking_group == NONE && blocking_group != NONE)
		{
			node->blocking_group = blocking_group;
		}
		if (node->parent == NONE)
		{
			search->blocking_group = node->blocking_group;
			return;
		}
		parent = &search->nodes[node->parent];
		parent->failed_branches++;
		if (parent->failed_branches < parent->branch_count)
		{
			return;
		}
		index = node->parent;
	}
}

// Scales the direction to unit length and returns its old length.
// Leaves a very short direction alone and returns zero.
// The inverse length comes first for x and last for y to match the original's code.
// The shared vector helpers multiply the components in a different order.
static __forceinline real avoidance_normalize2d(point2f *direction)
{
	real distance = (real)sqrt(direction->x * direction->x + direction->y * direction->y);

	if (!(fabs(distance) < k_avoidance_direction_epsilon))
	{
		real inverse = 1.0f / distance;

		direction->x = inverse * direction->x;
		direction->y = direction->y * inverse;
	}
	else
	{
		distance = 0.0f;
	}
	return distance;
}

// Returns the 2D cross product of the other approach with direction.
// A positive result puts direction to the left of the other approach.
static __forceinline real avoidance_cross2d(point2f const *direction, real other_x, real other_y)
{
	return other_x * direction->y - other_y * direction->x;
}

/* Adds a start, turn or endpoint. Returns its index or NONE at 64 nodes or on a side reversal
   within a group. In the goal's group, rejects moves farther from the goal. It also rejects
   crossing the opposite approach if the directions to the goal form an acute angle. */
// @retail 0x2c3680
short avoidance_add_node(s_avoidance_search *search, point2f const *point, bool is_left_side, long sector_index, short group,
	short original_blocker, real cost_before_remaining_distance, short parent)
{
	short result = NONE;

	if (search->node_count < k_maximum_avoidance_nodes)
	{
		bool reaches_goal_group = false;
		point2f direction;
		real distance;
		short index;
		s_avoidance_node *node;

		vector2d_from_points2d(point, &search->goal, &direction);
		distance = avoidance_normalize2d(&direction);

		// Check ancestors for a side reversal or an invalid approach around the goal's group.
		for (index = parent; index != NONE; index = node->parent)
		{
			node = &search->nodes[index];
			if (node->group != group)
			{
				if (group == search->goal_group && search->goal_group != NONE)
				{
					short opposite_approach_index;
					short *goal_approach_slot;

					reaches_goal_group = true;
					opposite_approach_index = node->goal_approach_indices[!is_left_side];
					if (opposite_approach_index != NONE)
					{
						s_avoidance_node *other = &search->nodes[opposite_approach_index];

						// The product helpers take vectors. Nodes store the same components as points.
						if (dot_product2d((vector2f const *)&other->direction, (vector2f const *)&direction) > 0.0f)
						{
							s_avoidance_node *from = &search->nodes[parent];

							if (0.0f > cross_product2d((vector2f const *)&other->direction, (vector2f const *)&from->direction) *
								avoidance_cross2d(&direction, other->direction.x, other->direction.y))
							{
								goto done;
							}
						}
					}
					goal_approach_slot = &node->goal_approach_indices[is_left_side];
					if (*goal_approach_slot == parent || *goal_approach_slot == NONE)
					{
						*goal_approach_slot = search->node_count;
					}
				}
				break;
			}
			if (node->is_left_side != is_left_side)
			{
				goto done;
			}
			if (group == search->goal_group && search->goal_group != NONE && distance > node->distance)
			{
				goto done;
			}
		}

		// Store the node. Its cost is the cost from the caller plus the straight distance left to the goal.
		index = search->node_count++;
		node = &search->nodes[index];
		node->position.x = point->x;
		node->position.y = point->y;
		node->sector_index = sector_index;
		node->direction = direction;
		node->original_blocker = original_blocker;
		node->branch_count = 0;
		node->failed_branches = 0;
		node->blocking_group = NONE;
		node->distance = distance;
		node->group = group;
		node->is_left_side = is_left_side;
		node->cost = node->distance + cost_before_remaining_distance;
		node->parent = parent;
		node->dead_end = false;
		memset(node->goal_approach_indices, NONE, sizeof(node->goal_approach_indices));

		// Keep the closest approach around the goal's group as a fallback.
		if (reaches_goal_group && search->fallback_distance > node->distance)
		{
			search->fallback_distance = node->distance;
			search->fallback_index = index;
		}
		if (search->heap_count < k_maximum_avoidance_nodes)
		{
			short heap_index = search->heap_count++;

			search->heap[heap_index] = index;
			avoidance_heap_sift_up(search, heap_index);
		}
		result = index;
	}
done:
	return result;
}

/* Starts the search and finds the goal's group after expanding obstacles by the clearance radius.
   A goal on the rim counts for grouping. Only a goal strictly inside sets the overlap flag.
   This preserves existing flags and includes obstacles that retry traces ignore. */
// @retail 0x2c3900
void avoidance_search_begin(s_avoidance_search *search, byte can_cross_broken_surfaces, s_obstacle_list *obstacles,
	s_structure_bsp_tag const *level_section, real radius,
	point2f const *start, long sector_index, point2f const *goal, long goal_sector_index, bool ignores_flagged_obstacles)
{
	short containing;

	search->radius = radius;
	search->obstacles = obstacles;
	search->level_section = level_section;
	search->can_cross_broken_surfaces = can_cross_broken_surfaces;
	search->reached_goal = false;
	search->goal = *goal;
	search->goal_sector_index = goal_sector_index;
	containing = obstacle_list_find_containing(obstacles, NONE, goal, radius);
	search->goal_group = containing != NONE ? obstacles->obstacles[containing].group : NONE;
	search->ignores_flagged_obstacles = ignores_flagged_obstacles;
	search->goal_node_index = NONE;
	search->fallback_index = NONE;
	search->blocking_group = NONE;
	search->fallback_distance = k_avoidance_maximum_distance;
	search->node_count = 0;
	search->heap_count = 0;
	avoidance_add_node(search, start, false, sector_index, NONE, NONE, 0.0f, NONE);
	for (short i = 0; i < obstacles->count; i++)
	{
		s_obstacle *obstacle = &obstacles->obstacles[i];
		real dx = obstacle->center.x - goal->x;
		real dy = obstacle->center.y - goal->y;
		real distance_squared = dx * dx;

		distance_squared += dy * dy;
		if ((real)sqrt(distance_squared) < radius + obstacle->radius)
		{
			obstacle->flags |= k_obstacle_flag_overlaps_goal;
		}
	}
}

// Mark visits with a single OR. The shared setter also has a branch for clearing bits.
static inline void avoidance_bit_set(dword *bits, long index)
{
	bits[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
}

// Writes the displacement along the trace and returns its address.
static __forceinline point2f *avoidance_scale2d(point2f const *direction, real distance, point2f *scaled)
{
	scaled->x = distance * direction->x;
	scaled->y = direction->y * distance;
	return scaled;
}

// Writes the point reached from the origin at this distance and returns its address.
static __forceinline point2f *avoidance_point_along2d(point2f const *origin, point2f const *direction,
	real distance, point2f *point)
{
	point->x = direction->x * distance + origin->x;
	point->y = direction->y * distance + origin->y;
	return point;
}

// Returns the horizontal length of a displacement stored as a point.
static __forceinline real avoidance_length2d(point2f const *direction)
{
	real square = direction->x * direction->x;

	square += direction->y * direction->y;
	return (real)sqrt(square);
}

/* Tries both tangents around a blocker and repeats for each new obstacle encountered along them.
   Returns the number of nodes added. If the first side yields a turn to try, its distance
   also limits the trace on the second side. */
// @retail 0x2c39f0
short __stdcall avoidance_expand_obstacle(s_pathfinding_data const *pathfinding, s_avoidance_search *search,
	short node_index, short obstacle_index)
{
	s_avoidance_node *node = &search->nodes[node_index];
	dword visited[k_maximum_avoidance_obstacle_words];
	short pending[k_obstacle_list_capacity];
	short pending_count;
	short added;

	// Visit each obstacle at most once, even when both tangents run into it.
	memset(visited, 0, ((search->obstacles->count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	avoidance_bit_set(visited, obstacle_index);
	added = 0;
	pending[0] = obstacle_index;
	pending_count = 1;
	do
	{
		pending_count--;
		short current = pending[pending_count];
		short group = current != NONE ? search->obstacles->obstacles[current].group : NONE;
		point2f directions[k_avoidance_side_count];
		real tangent_length;

		// Allow at least the clearance radius before turning, then extend the first trace by both radii combined.
		obstacle_tangent_directions(&node->position, search->obstacles, current, search->radius,
			&directions[_avoidance_side_right], &directions[_avoidance_side_left], &tangent_length);
		if (search->radius > tangent_length)
		{
			tangent_length = search->radius;
		}
		real distance = search->obstacles->obstacles[current].radius + search->radius + tangent_length;
		for (short side = 0; side < k_avoidance_side_count; side++)
		{
			s_avoidance_trace trace;

			avoidance_trace_clearance(pathfinding, search->obstacles, current, &node->position, node->sector_index, NONE,
				&directions[side], search->radius, distance, false, false, search->ignores_flagged_obstacles, NULL, &trace);
			if (trace.obstacle != NONE && !bit_vector_test(visited, trace.obstacle))
			{
				avoidance_bit_set(visited, trace.obstacle);
				pending[pending_count++] = trace.obstacle;
			}

			// Aim halfway between the adjusted tangent distance and the reported distance.
			if (trace.distance > tangent_length && trace.group != group)
			{
				distance = (trace.distance + tangent_length) * 0.5f;
				point3f origin;
				vector3f direction;
				s_path_trace_result sector_trace;

				origin.x = node->position.x;
				origin.y = node->position.y;
				origin.z = 0.0f;
				direction.i = directions[side].x;
				direction.j = directions[side].y;
				direction.k = 0.0f;
				path_trace_sectors(pathfinding, &origin, node->sector_index, NONE, &direction, distance, NULL, &sector_trace);
				// The new turn belongs to the sector where the trace ends.
				// The pointer into the local trace matches the original's code.
				if (avoidance_add_node(search, (point2f const *)&sector_trace.point, side > 0,
					(&sector_trace)->sector_index, group, obstacle_index,
					node->cost - node->distance + distance, node_index) != NONE)
				{
					added++;
				}
			}
		}
	}
	while (pending_count > 0);
	return added;
}

/* Takes the cheapest node off the heap and tries to reach the goal from it. Returns true if the goal
   is still missing and the heap holds another node.
   Traces toward the goal and tries detours around blockers. A blocking edge sends the search
   back to the original blocker if present. The straight run from the start node skips edge checks,
   but the traces along tangents from it do not.
   final_step is true if the goal ends a complete route. */
// @retail 0x2c3d40
bool avoidance_search_step(s_avoidance_search *search, s_pathfinding_data const *pathfinding, bool final_step)
{
	if (search->heap_count > 0)
	{
		short index = search->heap[0];

		// Take the cheapest approach off the heap and try a straight run to the goal.
		search->heap_count--;
		search->heap[0] = search->heap[search->heap_count];
		avoidance_heap_sift_down(search, 0);
		if ((short)index != NONE)
		{
			s_avoidance_node *node = &search->nodes[(short)index];
			short outgoing_branch_count = 0;
			s_avoidance_trace trace;

			avoidance_trace_clearance(pathfinding, search->obstacles, NONE, &node->position, node->sector_index,
				search->goal_sector_index, &node->direction, search->radius, node->distance, node->parent == NONE,
				true, search->ignores_flagged_obstacles, NULL, &trace);

			if (trace.edge == k_pathfinding_invalid_index)
			{
				if (trace.obstacle == NONE)
				{
					// Accept another sector only if the node is less than 0.2 units from the goal, even on a blocked
					// trace.
					if (trace.sector == search->goal_sector_index || node->distance < k_avoidance_goal_sector_tolerance)
					{
						point2f point;

						avoidance_point_along2d(&node->position, &node->direction, trace.distance, &point);
						search->goal_node_index = avoidance_add_node(search, &point, false, search->goal_sector_index, NONE, NONE,
							node->cost - node->distance + trace.distance, (short)index);
						outgoing_branch_count = 1;
					}
				}
				else
				{
					point2f const *direction = &node->direction;
					s_obstacle *obstacle = &search->obstacles->obstacles[trace.obstacle];

					// A complete route can end at a hit in the goal's group less than one obstacle radius
					// from the goal if the goal is over half that radius from the obstacle's center.
					// This endpoint uses the parent's full cost in place of distance traveled.
					if (final_step && trace.group == search->goal_group)
					{
						point2f offset;
						point2f point;
						point2f movement;

						offset.x = search->goal.x - obstacle->center.x;
						offset.y = search->goal.y - obstacle->center.y;
						point = node->position;
						avoidance_scale2d(direction, trace.distance, &movement);
						point.x += movement.x;
						point.y += movement.y;
						real dx = point.x - search->goal.x;
						real dy = point.y - search->goal.y;
						if (dy * dy + dx * dx < obstacle->radius * obstacle->radius &&
							obstacle->radius - sqrt(offset.y * offset.y + offset.x * offset.x) < obstacle->radius * 0.5f)
						{
							search->goal_node_index = avoidance_add_node(search, &point, false, search->goal_sector_index, NONE, NONE,
								node->cost, (short)index);
							outgoing_branch_count = 1;
						}
					}

					// Save a closer fallback if both node and blocker belong to the goal's group.
					if (!outgoing_branch_count)
					{
						if (trace.group == search->goal_group && search->fallback_distance > node->distance &&
							node->group == trace.group)
						{
							search->fallback_distance = node->distance;
							search->fallback_index = (short)index;
						}
						outgoing_branch_count = avoidance_expand_obstacle(pathfinding, search, (short)index, trace.obstacle);
					}
				}
			}
			else if (node->original_blocker != NONE)
			{
				// At a sector edge, try the original blocker again from this node.
				outgoing_branch_count = avoidance_expand_obstacle(pathfinding, search, (short)index, node->original_blocker);
				trace.obstacle = node->original_blocker;
			}

			// As in the original, both goal paths count a branch even when avoidance_add_node returns NONE.
			node->branch_count = outgoing_branch_count;
			if (!outgoing_branch_count)
			{
				long group = NONE;

				if (trace.obstacle != NONE)
				{
					group = search->obstacles->obstacles[trace.obstacle].group;
				}

				avoidance_mark_path(search, (short)index, (short)group);
			}
		}
	}
	return search->goal_node_index == NONE && search->heap_count > 0;
}

/* Searches for a way from start to goal around the obstacles. Returns whether it found a usable endpoint.
   final_step is true if the goal ends a complete route. It is false for a point on the way
   and for the end of an incomplete route. reached_goal includes a stop at an accepted
   obstacle hit. If the search runs out of nodes to try, it leaves reached_goal false and can still
   use the nearest candidate beside the goal's group. */
// @retail 0x2c4030
bool avoidance_search(s_pathfinding_data const *pathfinding, s_avoidance_search *search,
	s_path_search_state const *state, byte can_cross_broken_surfaces, s_obstacle_list *obstacles, real radius,
	point2f const *start, long sector, point2f const *goal, long target_sector, bool final_step, bool ignores_flagged_obstacles)
{
	avoidance_search_begin(search, can_cross_broken_surfaces, obstacles, g_loaded_level_section, radius,
		start, sector, goal, target_sector, ignores_flagged_obstacles);
	while (avoidance_search_step(search, pathfinding, final_step))
	{
	}
	if (search->goal_node_index != NONE)
	{
		search->reached_goal = true;
	}
	else if (search->fallback_index != NONE)
	{
		// With final_step, a fallback must pass a distance test before adding a straight leg
		// to the goal. Without final_step, the path stops at the fallback node itself.
		if (final_step)
		{
			s_avoidance_node *node = &search->nodes[search->fallback_index];
			bool accept = state->destination_radius > 0.0f && state->destination_radius > node->distance;

			// Otherwise apply the near-goal hit test to the fallback's original blocker.
			if (!accept)
			{
				s_obstacle *obstacle = &obstacles->obstacles[node->original_blocker];
				point2f offset;

				offset.x = goal->x - obstacle->center.x;
				offset.y = goal->y - obstacle->center.y;
				accept = obstacle->radius > node->distance &&
					obstacle->radius - avoidance_length2d(&offset) < obstacle->radius * 0.5f;
			}
			if (accept)
			{
				// This endpoint uses just the last leg as its cost before adding any remaining distance.
				point2f point;

				real distance = node->distance;
				point.x = distance * node->direction.x + node->position.x;
				point.y = node->direction.y * distance + node->position.y;
				search->goal_node_index = avoidance_add_node(search, &point, false, search->goal_sector_index, NONE, NONE,
					node->distance, search->fallback_index);
			}
		}
		else
		{
			search->goal_node_index = search->fallback_index;
		}
	}
	return search->goal_node_index != NONE;
}

// Optional storage for obstacle lists and detour searches by input step. The game supplies none.
// search_count counts open steps that finish collecting obstacles, even if they find none.
// An empty list leaves the search untouched. A lock freezes only the count.
struct s_avoidance_cache
{
	byte unknown00[0x147b0];
	bool is_locked;
	byte unknown147b1;
	short search_count;
	s_obstacle_list obstacles[k_actor_path_step_count];
	s_avoidance_search searches[k_actor_path_step_count];
};

/* Appends the steps of a route to steps_out, with detours where obstacles block open ground.
   Copies special moves such as jumps, the steps with a type other than NONE, unchanged.
   Returns true unless a detour search fails and no retry succeeds. Each step allows one retry at most.
   Supply the existing step count and whether the input reaches its goal. The output holds four
   steps in all. Truncation clears complete but still returns true.
   To get the first blocker, supply an action initialized to NONE in case no move applies.
   Only failure on the last input step can signal a blocked goal, even on an incomplete route.
   The endpoint must lie strictly inside an obstacle expanded by the greater of the actor's
   radius and 0.2 units. */
// @retail 0x2c41b0
bool __stdcall avoidance_build_path_steps(long actor_index, s_path_search_state *state, short count,
	s_actor_point_entry const *steps, bool force_avoidance, short *step_count_out,
	s_actor_point_entry *steps_out, bool *complete, long *blocking_object_out, short *obstacle_action_out, bool *is_goal_blocked_out)
{
	bool result = true;
	s_actor_view *actor = NULL;
	// The detour search reads the level's sector data without changing it.
	s_pathfinding_data const *pathfinding = state->pathfinding;
	real radius = state->source.radius > k_avoidance_minimum_radius ? state->source.radius : k_avoidance_minimum_radius;
	real search_radius = k_avoidance_foot_search_radius;
	short first_new_step = 0;
	long collection_flags = 0;
	point3f previous_point;
	long previous_sector_index;
	bool route_complete = *complete;

	if (actor_index != NONE)
	{
		actor = actor_get(actor_index);
		if (actor->vehicle_index != NONE)
		{
			search_radius = k_avoidance_vehicle_search_radius;
		}
	}
	if (blocking_object_out)
	{
		*blocking_object_out = NONE;
	}
	if (state->cache && !state->cache->is_locked)
	{
		state->cache->search_count = 0;
	}
	if (is_goal_blocked_out)
	{
		*is_goal_blocked_out = false;
	}

	// Actors can ignore eligible objects with positive priority up to the path limit. On foot, they
	// can jump over nonbipeds. Other moves require at least k_alert_fast_notice or force_avoidance.
	if (actor)
	{
		collection_flags = k_obstacle_collect_ignore;
		if (actor->vehicle_index == NONE)
		{
			collection_flags = k_obstacle_collect_ignore | k_obstacle_collect_jump;
			if (actor->alert_state >= k_alert_fast_notice || force_avoidance)
			{
				collection_flags = k_obstacle_collect_ignore | k_obstacle_collect_jump | k_obstacle_collect_smash;
				if ((state->settings.flags & k_path_setting_allow_vault) && (state->settings.marker_flags & k_path_marker_vault_mask))
				{
					collection_flags |= k_obstacle_collect_vault;
				}
				if ((state->settings.flags & k_path_setting_allow_leap) && (state->settings.marker_flags & k_path_marker_leap_mask))
				{
					collection_flags |= k_obstacle_collect_leap;
				}
				if ((state->settings.flags & k_path_setting_allow_climb) && (state->settings.marker_flags & k_path_marker_climb_mask))
				{
					collection_flags |= k_obstacle_collect_climb;
				}

				// A forced search can target destructible objects only if the shooting behavior is available.
				if (force_avoidance &&
					g_actor_behavior_handler_table[_behavior_shoot_obstacle]->disabled_decision_stamp !=
						g_actor_behavior_decision_stamp &&
					(g_actor_behavior_handler_table[_behavior_shoot_obstacle]->mask & g_actor_behavior_state_mask) ==
						g_actor_behavior_state_mask &&
					(bool)((g_actor_behavior_allowed_types[_behavior_shoot_obstacle >> k_bit_vector_dword_shift] >>
						(_behavior_shoot_obstacle & k_bit_vector_dword_mask)) & 1))
				{
					collection_flags |= k_obstacle_collect_destructible;
				}
			}
		}
	}

	// The first step starts at the search source. Each later step starts where the previous one ended,
	// even if a fallback stopped short. A forced retry of a later step uses the previous input step's endpoint.
	short step_index = 0;
	if (count > 0)
		do
		{
			s_avoidance_search local_search;
			s_obstacle_list local_obstacles;
			s_obstacle_list blocking;
			s_avoidance_search *search = &local_search;
			s_obstacle_list *obstacles = &local_obstacles;
			bool final_step = step_index == count - 1 && route_complete;
			short retry_group = NONE;
			point3f const *start;
			long start_sector_index;

			if (*step_count_out >= k_actor_path_step_count)
			{
				*complete = false;
				break;
			}
			if (step_index > 0)
			{
				start = &previous_point;
				start_sector_index = previous_sector_index;
			}
			else
			{
				start = &state->source.point.point;
				start_sector_index = state->source.start_sector_index;
			}
			point3f const *goal = &steps[step_index].point.point;
			long goal_sector_index = steps[step_index].sector_index;

			// A step can be relative to a moving object. Obstacle collection uses a world position
			// when possible, but the direction and the detour stay in step coordinates.
			if (steps[step_index].type == NONE)
			{
				short node_binding_index = steps[step_index].point.binding_index;
				vector3f direction;
				vector3f actor_forward;
				point3f position;

				if (state->cache)
				{
					obstacles = &state->cache->obstacles[step_index];
					search = &state->cache->searches[step_index];
				}
				vector3d_from_points3d(start, goal, &direction);
				vector3f_normalize_get_length(&direction);
				if (actor)
				{
					actor_forward = actor->forward;
				}
				if (!path_node_point_to_world(node_binding_index, start, &position))
				{
					position = *start;
				}

				// One list guides the detour. The other holds objects the actor can act on.
				obstacles->group_count = 0;
				obstacles->count = 0;
				obstacles->ignorable_count = 0;
				obstacles->destructible_count = 0;
				// Both lists clear just the first short of this four-byte gap.
				*(short *)obstacles->unknown08 = 0;
				blocking.group_count = 0;
				blocking.count = 0;
				blocking.ignorable_count = 0;
				blocking.destructible_count = 0;
				*(short *)blocking.unknown08 = 0;
				obstacle_list_collect_nearby(actor_index, (byte)collection_flags, &state->settings, obstacles,
					&blocking, &position, search_radius, &direction,
					actor ? &actor_forward : NULL, state->source.object_index, state->source.ignored_object_index);

				// Convert both lists' centers from world z = 0 to step coordinates where possible.
				for (short j = 0; j < obstacles->count; j++)
				{
					s_obstacle *obstacle = &obstacles->obstacles[j];
					point3f point;

					point.x = obstacle->center.x;
					point.y = obstacle->center.y;
					point.z = 0.0f;
					path_node_point_from_world(node_binding_index, &point, &point);
					obstacle->center.x = point.x;
					obstacle->center.y = point.y;
				}
				for (short j = 0; j < blocking.count; j++)
				{
					s_obstacle *obstacle = &blocking.obstacles[j];
					point3f point;

					point.x = obstacle->center.x;
					point.y = obstacle->center.y;
					point.z = 0.0f;
					path_node_point_from_world(node_binding_index, &point, &point);
					obstacle->center.x = point.x;
					obstacle->center.y = point.y;
				}

				// A repeller marks a circle the actor should avoid on the first search. A normal retry can ignore it.
				if (state->source.repeller_valid && state->source.avoids_repeller)
				{
					point3f point;

					path_node_point_from_world(node_binding_index, &state->source.repeller_point, &point);
					obstacle_list_add(obstacles, k_obstacle_flag_ignore_on_retry, (point2f const *)&point,
						state->source.repeller_object_index, state->source.repeller_radius);
				}

				// Group circles that touch or overlap after expansion by the clearance radius.
				obstacle_list_group(obstacles, radius);
				if (state->cache && !state->cache->is_locked)
				{
					state->cache->search_count++;
				}
			}

			// The detour search allows one retry.
			if (steps[step_index].type == NONE && obstacles->count > 0)
			{
				bool found = avoidance_search(pathfinding, search, state, state->source.can_cross_broken_surfaces, obstacles,
					radius, (point2f const *)start, start_sector_index,
					(point2f const *)goal, goal_sector_index, final_step, false);

				// A normal retry skips flagged bipeds moving ahead and the repeller in ray tests.
				// A forced retry skips only destructible obstacles in the blocking group, if any.
				// The counts still reflect the original flags.
				if (!found)
				{
					if (!force_avoidance)
					{
						if (obstacles->ignorable_count > 0)
						{
							found = avoidance_search(pathfinding, search, state, state->source.can_cross_broken_surfaces, obstacles,
								radius, (point2f const *)start, start_sector_index,
								(point2f const *)goal, goal_sector_index, final_step, true);
						}
					}
					else if ((obstacles->destructible_count > 0 && search->blocking_group != NONE) ||
						obstacles->ignorable_count > 0)
					{
						for (short j = 0; j < obstacles->count; j++)
						{
							s_obstacle *obstacle = &obstacles->obstacles[j];

							if (obstacle->group == search->blocking_group && (obstacle->flags & k_obstacle_flag_destructible))
							{
								obstacle->flags |= k_obstacle_flag_ignore_on_retry;
							}
							else
							{
								obstacle->flags &= ~k_obstacle_flag_ignore_on_retry;
							}
						}
						retry_group = search->blocking_group;
						// A forced retry starts on the original route even if the last detour ended short.
						if (step_index > 0)
						{
							start = &steps[step_index - 1].point.point;
							start_sector_index = steps[step_index - 1].sector_index;
						}
						found = avoidance_search(pathfinding, search, state, state->source.can_cross_broken_surfaces, obstacles,
							radius, (point2f const *)start, start_sector_index,
							(point2f const *)goal, goal_sector_index, final_step, true);
					}
				}
				if (found)
				{
					// A fallback can leave the next step starting short of its planned origin.
					s_actor_point_entry path_steps[k_maximum_avoidance_nodes];
					bool truncated = false;
					short path_count = 0;

					if (search->reached_goal)
					{
						previous_point = *goal;
						previous_sector_index = goal_sector_index;
					}
					else
					{
						s_avoidance_node *node = &search->nodes[search->goal_node_index];

						previous_point.x = node->position.x;
						previous_point.y = node->position.y;
						previous_point.z = goal->z;
						previous_sector_index = node->sector_index;
					}

					// The parent links lead back to the start node, which the detour omits.
					for (short node_index = search->goal_node_index; node_index != 0;)
					{
						s_actor_point_entry *step = &path_steps[path_count++];
						s_avoidance_node *node = &search->nodes[node_index];

						step->sector_index = node->sector_index;
						step->point.point.x = node->position.x;
						step->point.point.y = node->position.y;
						step->point.point.z = goal->z;
						step->type = NONE;
						step->link_index = NONE;
						step->unused_step_value = 0;
						step->point.binding_index = steps[step_index].point.binding_index;
						node_index = node->parent;
						if (path_count >= k_maximum_avoidance_nodes)
						{
							truncated = true;
							break;
						}
					}

					// The steps go onto the route in travel order until it fills up.
					short output_count = *step_count_out;
					for (short j = path_count - 1; j >= 0; j--)
					{
						if (output_count >= k_actor_path_step_count)
						{
							truncated = true;
							break;
						}
						steps_out[output_count++] = path_steps[j];
					}
					*step_count_out = output_count;
					if (truncated)
					{
						*complete = false;
						break;
					}
				}
				else
				{
					// Overlap at the last input point counts even on an incomplete route.
					if (step_index == count - 1)
					{
						for (short j = 0; j < obstacles->count; j++)
						{
							if ((obstacles->obstacles[j].flags & k_obstacle_flag_overlaps_goal) && is_goal_blocked_out)
							{
								*is_goal_blocked_out = true;
							}
						}
					}
					result = false;
					break;
				}
			}
			else
			{
				// Copy special moves unchanged. Do the same for open steps with no obstacles in the detour list.
				s_actor_point_entry *step = &steps_out[*step_count_out];

				*step = steps[step_index];
				(*step_count_out)++;
				previous_point = step->point.point;
				previous_sector_index = step->sector_index;
			}

			// The blocking list takes as much of the retry group as fits, including objects the retry ignored.
			if (steps[step_index].type == NONE && blocking_object_out && *blocking_object_out == NONE &&
				(blocking.count > 0 || retry_group != NONE))
			{
				if (retry_group != NONE)
				{
					for (short j = 0; j < obstacles->count; j++)
					{
						s_obstacle *obstacle = &obstacles->obstacles[j];

						if (obstacle->group == retry_group)
						{
							point2f center;

							center.x = obstacle->center.x;
							center.y = obstacle->center.y;
							real obstacle_radius = obstacle->radius;
							word obstacle_flags = obstacle->flags;

							obstacle_list_add(&blocking, obstacle_flags, &center, obstacle->object_index, obstacle_radius);
						}
					}
				}

				// Only the first input step also checks open segments already in the output.
				for (short j = first_new_step; j < *step_count_out; j++)
				{
					if (steps_out[j].type == NONE)
					{
						point3f const *from;
						long sector;
						vector3f delta;

						if (j == 0)
						{
							from = &state->source.point.point;
							sector = state->source.start_sector_index;
						}
						else
						{
							from = &steps_out[j - 1].point.point;
							sector = steps_out[j - 1].sector_index;
						}
						delta.i = steps_out[j].point.point.x - from->x;
						delta.j = steps_out[j].point.point.y - from->y;
						real magnitude = avoidance_length2d(&delta.xy);

						if (!(fabs(magnitude) < k_avoidance_direction_epsilon))
						{
							real inverse = 1.0f / magnitude;

							delta.i *= inverse;
							delta.j *= inverse;
						}
						else
						{
							magnitude = 0.0f;
						}
						real distance = magnitude;

						delta.k = 0.0f;
						// On a complete input route, stop a quarter unit short of the final output point.
						// That point can be an accepted obstacle hit before the goal.
						if (final_step && j == *step_count_out - 1)
						{
							distance -= k_avoidance_final_segment_margin;
						}
						if (distance > 0.0f)
						{
							s_avoidance_trace trace;

							avoidance_trace_clearance(pathfinding, &blocking, NONE, (point2f const *)from, sector, NONE,
								&delta.xy, radius,
								distance, true, false, false, NULL, &trace);
							if (trace.obstacle >= 0 && trace.obstacle < blocking.count)
							{
								s_obstacle *obstacle = &blocking.obstacles[trace.obstacle];

								// The first applicable move wins.
								*blocking_object_out = obstacle->object_index;
								if (obstacle->flags & k_obstacle_flag_smashable)
								{
									*obstacle_action_out = _obstacle_smash;
								}
								else if (obstacle->flags & k_obstacle_flag_vaultable)
								{
									*obstacle_action_out = _obstacle_vault;
								}
								else if (obstacle->flags & k_obstacle_flag_jumpable)
								{
									*obstacle_action_out = _obstacle_jump;
								}
								else if (obstacle->flags & k_obstacle_flag_leapable)
								{
									*obstacle_action_out = _obstacle_leap;
								}
								else if (obstacle->flags & k_obstacle_flag_climbable)
								{
									*obstacle_action_out = _obstacle_climb;
								}
								else if (obstacle->flags & k_obstacle_flag_destructible)
								{
									*obstacle_action_out = _obstacle_shoot;
								}
								else if (obstacle->flags & k_obstacle_flag_friendly_vehicle)
								{
									*obstacle_action_out = _obstacle_friendly_vehicle;
								}
								break;
							}
						}
					}
				}
			}
			first_new_step = *step_count_out;
			step_index++;
		}
		while (step_index < count);
	return result;
}
