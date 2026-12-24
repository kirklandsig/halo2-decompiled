// @flags /O2 /arch:SSE /Gr
/* The search for a way around the obstacles on an actor's path. It works on the ground plane with circular
   obstacles: a node is a point beside an obstacle, passed on one side, and the open nodes are kept in a
   binary heap ordered by cost. avoidance_build_path_steps applies it to every step of a path. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "path_obstacles_and_smoothing.h"
#include "path_sector_traces.h"
#include "globals.h"
#include <math.h>
#include <string.h>
#include "vector2f_products.h"

/* A node of the search: a point on the way, reached by passing an obstacle on one side. obstacle is the
   number of that obstacle's group, blocker_entry the obstacle's own index. */
struct s_avoidance_node
{
	point2f position;
	long sector_index;
	/* the direction from the point to the search's goal */
	point2f direction;
	/* the distance from the point to the search's goal */
	real distance;
	short obstacle;
	short blocker_entry;
	bool side;
	byte unknown1d;
	/* the first nodes that pass the goal's group of obstacles on either side, coming from this one */
	short children[2];
	byte unknown22[2];
	/* the length of the way here plus the distance to the goal */
	real cost;
	short parent;
	/* how many nodes were added from this one, and how many of those are dead ends; when all are, so is this
	   one */
	short required_count;
	short reached_count;
	/* the group of obstacles that made it a dead end, or NONE */
	short value;
	/* it is a dead end */
	bool marked;
	byte unknown31[3];
};

/* The state of a search. best_index is the node nearest to the goal beside the goal's own group, for when
   the goal cannot be reached. result is the group that blocked the way when every node was a dead end. */
struct s_avoidance_search
{
	real radius;
	byte value04;
	byte unknown05[3];
	s_obstacle_list *obstacles;
	s_match_globals const *level_section;
	point2f goal;
	long goal_sector_index;
	/* the group of obstacles that holds the goal, or NONE */
	short goal_obstacle;
	short goal_node_index;
	short best_index;
	byte unknown22[2];
	real best_distance;
	bool reached_goal;
	bool ignores_flagged_obstacles;
	short node_count;
	s_avoidance_node nodes[64];
	short heap_count;
	short heap[64];
	short result;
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

/* Marks a node as a dead end because of a group of obstacles (value), and then its parents as long as all
   the nodes added from them are dead ends. When this comes to the root, the search has failed and result
   is set. */
// @retail 0x2c3cc0
void avoidance_mark_path(s_avoidance_search *search, short index, short value)
{
	while (index != NONE)
	{
		s_avoidance_node *node = &search->nodes[index];
		s_avoidance_node *parent;

		node->marked = true;
		if (node->value == NONE && value != NONE)
		{
			node->value = value;
		}
		if (node->parent == NONE)
		{
			search->result = node->value;
			return;
		}
		parent = &search->nodes[node->parent];
		parent->reached_count++;
		if (parent->reached_count < parent->required_count)
		{
			return;
		}
		index = node->parent;
	}
}

// Normalizes a direction and returns its length; one shorter than 0.0001 stays as it is and gives 0.
static __forceinline real avoidance_normalize2d(point2f *direction)
{
	real distance = (real)sqrt(direction->x * direction->x + direction->y * direction->y);

	if (!(fabs(distance) < 0.0001f))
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

// The z component of the cross product of (x, y) and the direction.
static __forceinline real avoidance_cross2d(point2f const *direction, real x, real y)
{
	return x * direction->y - y * direction->x;
}

/* Adds a node at a point in a sector (value08), which passes a group of obstacles (obstacle) on a side, at
   the obstacle with the index value1a. cost is the length of the way there. Returns the node's index, or
   NONE if it is refused: when it would turn back around the same group, or when around the goal's group it
   leads away from the goal or across the way on the other side. */
// @retail 0x2c3680
short avoidance_add_node(s_avoidance_search *search, point2f const *point, bool side, long value08, short obstacle,
	short value1a, real cost, short parent)
{
	short result = NONE;

	if (search->node_count < 64)
	{
		bool reaches_goal_obstacle = false;
		point2f direction;
		real distance;
		short index;
		s_avoidance_node *node;

		vector2d_from_points2d(point, &search->goal, &direction);
		distance = avoidance_normalize2d(&direction);
		for (index = parent; index != NONE; index = node->parent)
		{
			node = &search->nodes[index];
			if (node->obstacle != obstacle)
			{
				if (obstacle == search->goal_obstacle && search->goal_obstacle != NONE)
				{
					short sibling;
					short *child;

					reaches_goal_obstacle = true;
					sibling = node->children[!side];
					if (sibling != NONE)
					{
						s_avoidance_node *other = &search->nodes[sibling];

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
					child = &node->children[side];
					if (*child == parent || *child == NONE)
					{
						*child = search->node_count;
					}
				}
				break;
			}
			if (node->side != side)
			{
				goto done;
			}
			if (obstacle == search->goal_obstacle && search->goal_obstacle != NONE && distance > node->distance)
			{
				goto done;
			}
		}
		index = search->node_count++;
		node = &search->nodes[index];
		node->position.x = point->x;
		node->position.y = point->y;
		node->sector_index = value08;
		node->direction = direction;
		node->blocker_entry = value1a;
		node->required_count = 0;
		node->reached_count = 0;
		node->value = NONE;
		node->distance = distance;
		node->obstacle = obstacle;
		node->side = side;
		node->cost = node->distance + cost;
		node->parent = parent;
		node->marked = false;
		memset(node->children, NONE, sizeof(node->children));
		if (reaches_goal_obstacle && search->best_distance > node->distance)
		{
			search->best_distance = node->distance;
			search->best_index = index;
		}
		if (search->heap_count < 64)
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

/* Starts a search from a point in the sector value08 to a goal in the sector value18, and sets bit 1 in
   the flags of every obstacle that holds the goal when grown by the radius. value29 makes the search
   ignore the obstacles with bit 0. value04 and value0c are only stored. */
// @retail 0x2c3900
void avoidance_search_begin(s_avoidance_search *search, byte value04, s_obstacle_list *obstacles, s_match_globals const *value0c, real radius,
	point2f const *start, long value08, point2f const *goal, long value18, bool value29)
{
	short containing;

	search->radius = radius;
	search->obstacles = obstacles;
	search->level_section = value0c;
	search->value04 = value04;
	search->reached_goal = false;
	search->goal = *goal;
	search->goal_sector_index = value18;
	containing = obstacle_list_find_containing(obstacles, NONE, goal, radius);
	search->goal_obstacle = containing != NONE ? obstacles->obstacles[containing].group : NONE;
	search->ignores_flagged_obstacles = value29;
	search->goal_node_index = NONE;
	search->best_index = NONE;
	search->result = NONE;
	search->best_distance = 3.4028235e38f;
	search->node_count = 0;
	search->heap_count = 0;
	avoidance_add_node(search, start, false, value08, NONE, NONE, 0.0f, NONE);
	for (short i = 0; i < obstacles->count; i++)
	{
		s_obstacle *obstacle = &obstacles->obstacles[i];
		real dx = obstacle->center.x - goal->x;
		real dy = obstacle->center.y - goal->y;
		real distance = dx * dx;

		distance += dy * dy;
		if ((real)sqrt(distance) < radius + obstacle->radius)
		{
			obstacle->flags |= 2;
		}
	}
}

/* What a trace along a line meets first: an edge of the sectors (edge, 0xffff for none) or an obstacle
   (its index and group, NONE for none), and the distance and the sector it stops in. */
struct s_avoidance_trace
{
	real distance;
	long sector;
	long edge;
	short obstacle;
	short group;
};

struct s_path_location;
bool __stdcall avoidance_trace_clearance(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
	short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
	real radius, real distance, bool first, bool stop_at_goal, bool value29, s_path_location const *location, s_avoidance_trace *trace);
void obstacle_tangent_directions(point2f const *point, s_obstacle_list const *list, short index, real radius,
	point2f *left, point2f *right, real *tangent_length);

static inline bool avoidance_bit_test(dword const *bits, long index)
{
	return (bits[index >> 5] & (1 << (index & 31))) != 0;
}

static inline void avoidance_bit_set(dword *bits, long index)
{
	bits[index >> 5] |= 1 << (index & 31);
}

static __forceinline point2f *avoidance_scale2d(point2f const *direction, real distance, point2f *scaled)
{
	scaled->x = distance * direction->x;
	scaled->y = direction->y * distance;
	return scaled;
}

static __forceinline point2f *avoidance_point_along2d(point2f const *origin, point2f const *direction,
	real distance, point2f *point)
{
	point->x = direction->x * distance + origin->x;
	point->y = direction->y * distance + origin->y;
	return point;
}

static __forceinline real avoidance_length2d(point2f const *direction)
{
	real square = direction->x * direction->x;

	square += direction->y * direction->y;
	return (real)sqrt(square);
}

/* Adds nodes that pass an obstacle, which blocks the way from a node, on either side. Where the line along
   the side is blocked by another obstacle, that one is tried in the same way. Returns how many nodes were
   added. */
// @retail 0x2c39f0
short __stdcall avoidance_expand_obstacle(s_pathfinding_data const *pathfinding, s_avoidance_search *search,
	short node_index, short obstacle_index)
{
	s_avoidance_node *node = &search->nodes[node_index];
	dword visited[2];
	short pending[64];
	short pending_count;
	short added;

	memset(visited, 0, ((search->obstacles->count + 31) >> 5) * sizeof(dword));
	avoidance_bit_set(visited, obstacle_index);
	added = 0;
	pending[0] = obstacle_index;
	pending_count = 1;
	do
	{
		pending_count--;
		short current = pending[pending_count];
		short group = current != NONE ? search->obstacles->obstacles[current].group : NONE;
		point2f directions[2];
		real tangent_length;

		obstacle_tangent_directions(&node->position, search->obstacles, current, search->radius,
			&directions[0], &directions[1], &tangent_length);
		if (search->radius > tangent_length)
		{
			tangent_length = search->radius;
		}
		real distance = search->obstacles->obstacles[current].radius + search->radius + tangent_length;
		for (short side = 0; side < 2; side++)
		{
			s_avoidance_trace trace;

			avoidance_trace_clearance(pathfinding, search->obstacles, current, &node->position, node->sector_index, NONE,
				&directions[side], search->radius, distance, false, false, search->ignores_flagged_obstacles, false, &trace);
			if (trace.obstacle != NONE && !avoidance_bit_test(visited, trace.obstacle))
			{
				avoidance_bit_set(visited, trace.obstacle);
				pending[pending_count++] = trace.obstacle;
			}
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
				if (avoidance_add_node(search, (point2f const *)&sector_trace.point, side > 0,
					((s_sector_trace_result *)&sector_trace)->sector_index, group, obstacle_index,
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

/* Takes the cheapest open node and looks along the line from it to the goal. A clear line ends the search.
   Otherwise nodes that pass the obstacle in the way are added, or the one passed last if a wall is in the
   way; a node that adds none is a dead end. With allow_partial the search may also end in front of an
   obstacle that holds the goal, if the goal lies in the outer half of that obstacle and the point is less
   than the obstacle's radius away from it. True while there is more to do. */
// @retail 0x2c3d40
bool avoidance_search_step(s_avoidance_search *search, s_pathfinding_data const *pathfinding, bool allow_partial)
{
	if (search->heap_count > 0)
	{
		short index = search->heap[0];

		search->heap_count--;
		search->heap[0] = search->heap[search->heap_count];
		avoidance_heap_sift_down(search, 0);
		if ((short)index != NONE)
		{
			s_avoidance_node *node = &search->nodes[(short)index];
			short added = 0;
			s_avoidance_trace trace;

			avoidance_trace_clearance(pathfinding, search->obstacles, NONE, &node->position, node->sector_index,
				search->goal_sector_index, &node->direction, search->radius, node->distance, node->parent == NONE,
				true, search->ignores_flagged_obstacles, false, &trace);
			if (trace.edge == 0xffff)
			{
				if (trace.obstacle == NONE)
				{
					if (trace.sector == search->goal_sector_index || node->distance < 0.2f)
					{
						point2f point;

						avoidance_point_along2d(&node->position, &node->direction, trace.distance, &point);
						search->goal_node_index = avoidance_add_node(search, &point, false, search->goal_sector_index, NONE, NONE,
							node->cost - node->distance + trace.distance, (short)index);
						added = 1;
					}
				}
				else
				{
					point2f const *direction = &node->direction;
					s_obstacle *obstacle = &search->obstacles->obstacles[trace.obstacle];

					if (allow_partial && trace.group == search->goal_obstacle)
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
							added = 1;
						}
					}
					if (!added)
					{
						if (trace.group == search->goal_obstacle && search->best_distance > node->distance &&
							node->obstacle == trace.group)
						{
							search->best_distance = node->distance;
							search->best_index = (short)index;
						}
						added = avoidance_expand_obstacle(pathfinding, search, (short)index, trace.obstacle);
					}
				}
			}
			else if (node->blocker_entry != NONE)
			{
				added = avoidance_expand_obstacle(pathfinding, search, (short)index, node->blocker_entry);
				trace.obstacle = node->blocker_entry;
			}
			node->required_count = added;
			if (!added)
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

/* the path search state (s_path_search_state), seen for the distance from its goal that is still good
   enough */
struct s_avoidance_limits
{
	byte unknown00[0x6c];
	real distance;
};

/* Searches a way from start to goal and returns whether there is one; reached_goal tells whether it goes
   the whole way. If it does not, the node nearest to the goal beside the goal's group serves instead. With
   allow_partial that one counts only if it is close enough to the goal, and the way then goes on straight
   to the goal. */
// @retail 0x2c4030
bool avoidance_search(s_pathfinding_data const *pathfinding, s_avoidance_search *search,
	s_avoidance_limits const *limits, byte value04, s_obstacle_list *obstacles, real radius,
	point2f const *start, long sector, point2f const *goal, long target_sector, bool allow_partial, bool value29)
{
	avoidance_search_begin(search, value04, obstacles, g_loaded_level_section, radius, start, sector, goal, target_sector, value29);
	while (avoidance_search_step(search, pathfinding, allow_partial))
	{
	}
	if (search->goal_node_index != NONE)
	{
		search->reached_goal = true;
	}
	else if (search->best_index != NONE)
	{
		if (allow_partial)
		{
			s_avoidance_node *node = &search->nodes[search->best_index];
			bool accept = limits->distance > 0.0f && limits->distance > node->distance;

			if (!accept)
			{
				s_obstacle *obstacle = &obstacles->obstacles[node->blocker_entry];
				point2f offset;

				offset.x = goal->x - obstacle->center.x;
				offset.y = goal->y - obstacle->center.y;
				accept = obstacle->radius > node->distance &&
					obstacle->radius - avoidance_length2d(&offset) < obstacle->radius * 0.5f;
			}
			if (accept)
			{
				point2f point;

				real distance = node->distance;
                point.x = distance * node->direction.x + node->position.x;
                point.y = node->direction.y * distance + node->position.y;
				search->goal_node_index = avoidance_add_node(search, &point, false, search->goal_sector_index, NONE, NONE,
					node->distance, search->best_index);
			}
		}
		else
		{
			search->goal_node_index = search->best_index;
		}
	}
	return search->goal_node_index != NONE;
}

#include "path.h"
#include "slot_handler.h"
/* a step of a path: type NONE goes over open ground, any other type over a link */
struct s_path_step_view
{
 short type;
 short unknown02;
 long node_index;
 short link_index;
 short unknown0a;
 s_path_node_position point;
};
real vector3f_normalize_get_length(vector3f *vector);
bool path_node_point_to_world(short index, point3f const *point, point3f *output);
bool path_node_point_from_world(short index, point3f const *point, point3f *output);
void __stdcall obstacle_list_collect_nearby(long actor_index, byte flags,
 s_path_settings const *settings, s_obstacle_list *obstacles, s_obstacle_list *blocking_obstacles,
 point3f const *position, real radius, vector3f const *direction, vector3f const *previous_direction, long unit_index, long ignore_index);
void obstacle_list_group(s_obstacle_list *obstacles, real radius);

bool obstacle_list_add(s_obstacle_list *list, word flags, point2f const *center, long object_index, real radius);

/* The obstacles and the searches of a path's steps, kept between calls. search_count stands still while
   is_locked is set. */
struct s_avoidance_cache
{
	byte unknown00[0x147b0];
	bool is_locked;
	byte unknown147b1;
	short search_count;
	s_obstacle_list obstacles[4];
	s_avoidance_search searches[4];
};

/* Leads a path around the obstacles on its way. For every step on open ground it collects the obstacles
   between the last point and the step, searches a way past them and puts out the steps of that way, four
   at most in all; a step of any other type is passed on as it is. complete is cleared when steps had to be
   left out. False when there is no way past; flag is then set if that happened at the last step and an
   obstacle holds the goal. avoid lets the actor deal with obstacles in more ways. A failed search is
   repeated without the obstacles with bit 0 of their flags; with avoid, those are the ones of the blocking
   group that can be shot out of the way. object_index and type report the first object that still blocks
   the result and how to deal with it: 1 jump over it, 2 smash it, 3 vault it, 4 leap onto it, 5 climb it,
   6 shoot it, 7 a friendly vehicle driving ahead. */
// @retail 0x2c41b0
bool __stdcall avoidance_build_path_steps(long actor_index, s_path_search_state *state, short count,
	s_path_step_view const *steps, bool avoid, short *out_count,
	s_path_step_view *out, bool *complete, long *object_index, long *type, bool *flag)
{
	bool result = true;
	s_actor_view *actor = NULL;
	s_pathfinding_data const *pathfinding = (s_pathfinding_data const *)state->pathfinding;
	real radius = state->source.radius > 0.2f ? state->source.radius : 0.2f;
	real maximum_height = 4.0f;
	short first_output = 0;
	long flags = 0;
	point3f previous_point;
	long previous_node;
	bool final_complete = *complete;

	if (actor_index != NONE)
	{
		actor = actor_get(actor_index);
		if (actor->vehicle_index != NONE)
		{
			maximum_height = 20.0f;
		}
	}
	if (object_index)
	{
		*object_index = NONE;
	}
	if (state->cache && !state->cache->is_locked)
	{
		state->cache->search_count = 0;
	}
	if (flag)
	{
		*flag = false;
	}
	if (actor)
	{
		flags = 1;
		if (actor->vehicle_index == NONE)
		{
			flags = 3;
			if (actor->alert_state >= 3 || avoid)
			{
				flags = 7;
				if ((state->settings.flags & 8) && (state->settings.marker_flags & 3))
				{
					flags |= 8;
				}
				if ((state->settings.flags & 0x10) && (state->settings.marker_flags & 0xe0))
				{
					flags |= 0x10;
				}
				if ((state->settings.flags & 0x20) && (state->settings.marker_flags & 0x1800))
				{
					flags |= 0x20;
				}
				if (avoid && g_actor_behavior_handler_table[9]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
					(g_actor_behavior_handler_table[9]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
					(bool)((g_actor_behavior_allowed_types[9 >> 5] >> (9 & 31)) & 1))
				{
					flags |= 0x40;
				}
			}
		}
	}
	short i = 0;
	if (count > 0) do
	{
		s_avoidance_search local_search;
		s_obstacle_list local_obstacles;
		s_obstacle_list blocking;
		s_avoidance_search *search = &local_search;
		s_obstacle_list *obstacles = &local_obstacles;
		bool last = i == count - 1 && final_complete;
		short ignored = NONE;
		point3f const *start;
		long start_node;

		if (*out_count >= 4)
		{
			*complete = false;
			break;
		}
		if (i > 0)
		{
			start = &previous_point;
			start_node = previous_node;
		}
		else
		{
			start = &state->source.point.point;
			start_node = state->source.start_node_index;
		}
		point3f const *goal = &steps[i].point.point;
		long goal_node = steps[i].node_index;
		if (steps[i].type == NONE)
		{
			short frame = steps[i].point.output_index;
			vector3f direction;
			vector3f previous_direction;
			point3f position;

			if (state->cache)
			{
				obstacles = &state->cache->obstacles[i];
				search = &state->cache->searches[i];
			}
			vector3d_from_points3d(start, goal, &direction);
			vector3f_normalize_get_length(&direction);
			if (actor)
			{
				previous_direction = actor->forward;
			}
			if (!path_node_point_to_world(frame, start, &position))
			{
				position = *start;
			}
			obstacles->group_count = 0;
			obstacles->count = 0;
			obstacles->flag0_count = 0;
			obstacles->flag3_count = 0;
			*(short *)obstacles->unknown08 = 0;
			blocking.group_count = 0;
			blocking.count = 0;
			blocking.flag0_count = 0;
			blocking.flag3_count = 0;
			*(short *)blocking.unknown08 = 0;
			obstacle_list_collect_nearby(actor_index, (byte)flags, &state->settings, obstacles, &blocking, &position, maximum_height, &direction,
				actor ? &previous_direction : NULL, state->source.object_index, state->source.ignored_object_index);
			for (short j = 0; j < obstacles->count; j++)
			{
				s_obstacle *obstacle = &obstacles->obstacles[j];
				point3f point;

				point.x = obstacle->center.x;
				point.y = obstacle->center.y;
				point.z = 0.0f;
				path_node_point_from_world(frame, &point, &point);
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
				path_node_point_from_world(frame, &point, &point);
				obstacle->center.x = point.x;
				obstacle->center.y = point.y;
			}
			if (state->source.attractor_valid && state->source.avoids_attractor)
			{
				point3f point;

				path_node_point_from_world(frame, &state->source.attractor_point, &point);
				obstacle_list_add(obstacles, 1, (point2f const *)&point, state->source.attractor_object_index, state->source.attractor_radius);
			}
			obstacle_list_group(obstacles, radius);
			if (state->cache && !state->cache->is_locked)
			{
				state->cache->search_count++;
			}
		}
		if (steps[i].type == NONE && obstacles->count > 0)
		{
			bool found = avoidance_search(pathfinding, search, (s_avoidance_limits const *)state, state->source.can_cross_broken_surfaces, obstacles,
				radius, (point2f const *)start, start_node, (point2f const *)goal, goal_node, last, false);

			if (!found)
			{
				if (!avoid)
				{
					if (obstacles->flag0_count > 0)
					{
						found = avoidance_search(pathfinding, search, (s_avoidance_limits const *)state, state->source.can_cross_broken_surfaces, obstacles,
							radius, (point2f const *)start, start_node, (point2f const *)goal, goal_node, last, true);
					}
				}
				else if ((obstacles->flag3_count > 0 && search->result != NONE) || obstacles->flag0_count > 0)
				{
					for (short j = 0; j < obstacles->count; j++)
					{
						s_obstacle *obstacle = &obstacles->obstacles[j];

						if (obstacle->group == search->result && (obstacle->flags & 8))
						{
							obstacle->flags |= 1;
						}
						else
						{
							obstacle->flags &= ~1;
						}
					}
					ignored = search->result;
					if (i > 0)
					{
						start = &steps[i - 1].point.point;
						start_node = steps[i - 1].node_index;
					}
					found = avoidance_search(pathfinding, search, (s_avoidance_limits const *)state, state->source.can_cross_broken_surfaces, obstacles,
						radius, (point2f const *)start, start_node, (point2f const *)goal, goal_node, last, true);
				}
			}
			if (found)
			{
				s_path_step_view path_steps[64];
				bool truncated = false;
				short path_count = 0;

				if (search->reached_goal)
				{
					previous_point = *goal;
					previous_node = goal_node;
				}
				else
				{
					s_avoidance_node *node = &search->nodes[search->goal_node_index];

					previous_point.x = node->position.x;
					previous_point.y = node->position.y;
					previous_point.z = goal->z;
					previous_node = node->sector_index;
				}
				for (short node_index = search->goal_node_index; node_index != 0;)
				{
					s_path_step_view *step = &path_steps[path_count++];
					s_avoidance_node *node = &search->nodes[node_index];

					step->node_index = node->sector_index;
					step->point.point.x = node->position.x;
					step->point.point.y = node->position.y;
					step->point.point.z = goal->z;
					step->type = NONE;
					step->link_index = NONE;
					step->unknown02 = 0;
					step->point.output_index = steps[i].point.output_index;
					node_index = node->parent;
					if (path_count >= 64)
					{
						truncated = true;
						break;
					}
				}
				short output_count = *out_count;
				for (short j = path_count - 1; j >= 0; j--)
				{
					if (output_count >= 4)
					{
						truncated = true;
						break;
					}
					out[output_count++] = path_steps[j];
				}
				*out_count = output_count;
				if (truncated)
				{
					*complete = false;
					break;
				}
			}
			else
			{
				if (i == count - 1)
				{
					for (short j = 0; j < obstacles->count; j++)
					{
						if ((obstacles->obstacles[j].flags & 2) && flag)
						{
							*flag = true;
						}
					}
				}
				result = false;
				break;
			}
		}
		else
		{
			s_path_step_view *step = &out[*out_count];

			*step = steps[i];
			(*out_count)++;
			previous_point = step->point.point;
			previous_node = step->node_index;
		}
		if (steps[i].type == NONE && object_index && *object_index == NONE && (blocking.count > 0 || ignored != NONE))
		{
			if (ignored != NONE)
			{
				for (short j = 0; j < obstacles->count; j++)
				{
					s_obstacle *obstacle = &obstacles->obstacles[j];

					if (obstacle->group == ignored)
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
			for (short j = first_output; j < *out_count; j++)
			{
				if (out[j].type == NONE)
				{
					point3f const *from;
					long sector;
					vector3f delta;

					if (j == 0)
					{
						from = &state->source.point.point;
						sector = state->source.start_node_index;
					}
					else
					{
						from = &out[j - 1].point.point;
						sector = out[j - 1].node_index;
					}
					delta.i = out[j].point.point.x - from->x;
					delta.j = out[j].point.point.y - from->y;
					real magnitude = avoidance_length2d((point2f const *)&delta);

					if (!(fabs(magnitude) < 0.0001f))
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
					if (last && j == *out_count - 1)
					{
						distance -= 0.25f;
					}
					if (distance > 0.0f)
					{
						s_avoidance_trace trace;

						avoidance_trace_clearance(pathfinding, &blocking, NONE, (point2f const *)from, sector, NONE, (point2f const *)&delta, radius,
							distance, true, false, false, NULL, &trace);
						if (trace.obstacle >= 0 && trace.obstacle < blocking.count)
						{
							s_obstacle *obstacle = &blocking.obstacles[trace.obstacle];

							*object_index = obstacle->object_index;
							if (obstacle->flags & 0x10) *(short *)type = 2;
							else if (obstacle->flags & 0x40) *(short *)type = 3;
							else if (obstacle->flags & 0x20) *(short *)type = 1;
							else if (obstacle->flags & 0x100) *(short *)type = 4;
							else if (obstacle->flags & 0x80) *(short *)type = 5;
							else if (obstacle->flags & 8) *(short *)type = 6;
							else if (obstacle->flags & 0x200) *(short *)type = 7;
							break;
						}
					}
				}
			}
		}
		first_output = *out_count;
		i++;
	}
	while (i < count);
	return result;
}
