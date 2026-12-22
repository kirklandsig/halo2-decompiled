/* UNKNOWN_2C3550.CPP: the search for a way around the obstacles in a path's
   way: its nodes, kept in a binary heap ordered by cost */

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "unknown_2c0d00.h"
#include "unknown_26c380.h"
#include "globals.h"
#include <math.h>
#include <string.h>
#include "vector2f_products.h"

// @flags /O2 /arch:SSE /Gr

/* a node of the search (0x34 bytes) */
struct s_avoidance_node
{
	point2f position;
	long value08;
	/* the direction from the point to the search's goal */
	point2f direction;
	/* the distance from the point to the search's goal */
	real distance;
	short obstacle;
	short value1a;
	bool side;
	byte unknown1d;
	/* the next nodes around the obstacle, on either side */
	short children[2];
	byte unknown22[2];
	real cost;
	short parent;
	/* how many of its children must be reached before it is */
	short required_count;
	short reached_count;
	short value;
	bool marked;
	byte unknown31[3];
};

/* the search's state */
struct s_avoidance_search
{
	real radius;
	bool value04;
	byte unknown05[3];
	s_obstacle_list *obstacles;
	s_match_globals const *value0c;
	point2f goal;
	long value18;
	/* the obstacle that holds the goal */
	short goal_obstacle;
	short value1e;
	short best_index;
	byte unknown22[2];
	real best_distance;
	bool value28;
	bool value29;
	short node_count;
	s_avoidance_node nodes[64];
	short heap_count;
	short heap[64];
	short result;
};

/* moves a heap entry up while its parent costs more */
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

/* moves a heap entry down while a child costs less */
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

/* marks the node and its parents back to the root, as far as each parent
   has had all its children reached; the root's value is the result */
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

/* the z component of a vector given by its components crossed with the direction */
static __forceinline real avoidance_cross2d(point2f const *direction, real x, real y)
{
	return x * direction->y - y * direction->x;
}

/* adds a node at the point, passing the obstacle on the side, unless it
   leads back around an obstacle on its way; returns its index or NONE */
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
		node->value08 = value08;
		node->direction = direction;
		node->value1a = value1a;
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

/* starts a search from the start to the goal around the obstacles, and
   flags the obstacles the goal is within reach of */
// @retail 0x2c3900
void avoidance_search_begin(s_avoidance_search *search, bool value04, s_obstacle_list *obstacles, s_match_globals const *value0c, real radius,
	point2f const *start, long value08, point2f const *goal, long value18, bool value29)
{
	short containing;

	search->radius = radius;
	search->obstacles = obstacles;
	search->value0c = value0c;
	search->value04 = value04;
	search->value28 = false;
	search->goal = *goal;
	search->value18 = value18;
	containing = obstacle_list_find_containing(obstacles, NONE, goal, radius);
	search->goal_obstacle = containing != NONE ? obstacles->obstacles[containing].group : NONE;
	search->value29 = value29;
	search->value1e = NONE;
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

struct s_avoidance_trace
{
	real distance;
	long sector;
	long edge;
	short obstacle;
	short group;
};

struct s_path_location;
bool __stdcall function_26ccb0(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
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

/* Flood the obstacles met by either tangent and add a node on each clear side. */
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

			function_26ccb0(pathfinding, search->obstacles, current, &node->position, node->value08, NONE,
				&directions[side], search->radius, distance, false, false, search->value29, false, &trace);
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
				function_26c590(pathfinding, &origin, node->value08, NONE, &direction, distance, NULL, &sector_trace);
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

			function_26ccb0(pathfinding, search->obstacles, NONE, &node->position, node->value08,
				search->value18, &node->direction, search->radius, node->distance, node->parent == NONE,
				true, search->value29, false, &trace);
			if (trace.edge == 0xffff)
			{
				if (trace.obstacle == NONE)
				{
					if (trace.sector == search->value18 || node->distance < 0.2f)
					{
						point2f point;

						avoidance_point_along2d(&node->position, &node->direction, trace.distance, &point);
						search->value1e = avoidance_add_node(search, &point, false, search->value18, NONE, NONE,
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
							search->value1e = avoidance_add_node(search, &point, false, search->value18, NONE, NONE,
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
			else if (node->value1a != NONE)
			{
				added = avoidance_expand_obstacle(pathfinding, search, (short)index, node->value1a);
				trace.obstacle = node->value1a;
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
	return search->value1e == NONE && search->heap_count > 0;
}

struct s_avoidance_limits
{
	byte unknown00[0x6c];
	real distance;
};

// @retail 0x2c4030
bool avoidance_search(s_pathfinding_data const *pathfinding, s_avoidance_search *search,
	s_avoidance_limits const *limits, bool value04, s_obstacle_list *obstacles, real radius,
	point2f const *start, long sector, point2f const *goal, long target_sector, bool allow_partial, bool value29)
{
	avoidance_search_begin(search, value04, obstacles, g_4e0348, radius, start, sector, goal, target_sector, value29);
	while (avoidance_search_step(search, pathfinding, allow_partial))
	{
	}
	if (search->value1e != NONE)
	{
		search->value28 = true;
	}
	else if (search->best_index != NONE)
	{
		if (allow_partial)
		{
			s_avoidance_node *node = &search->nodes[search->best_index];
			bool accept = limits->distance > 0.0f && limits->distance > node->distance;

			if (!accept)
			{
				s_obstacle *obstacle = &obstacles->obstacles[node->value1a];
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
				search->value1e = avoidance_add_node(search, &point, false, search->value18, NONE, NONE,
					node->distance, search->best_index);
			}
		}
		else
		{
			search->value1e = search->best_index;
		}
	}
	return search->value1e != NONE;
}



#include "path.h"
#include "slot_handler.h"
struct s_path_step_view
{
 short type;
 short unknown02;
 long node_index;
 short link_index;
 short unknown0a;
 s_type_c3b527 point;
};
real function_30bf0(vector3f *vector);
bool function_2104b0(short index, point3f const *point, point3f *output);
bool function_210690(short index, point3f const *point, point3f *output);
void __stdcall function_2c0d60(vector3f const *previous_direction, long actor_index, byte flags,
 s_path_settings const *settings, s_obstacle_list *obstacles, s_obstacle_list *blocking_obstacles,
 point3f const *position, real radius, vector3f const *direction, long unit_index, long ignore_index);
void obstacle_list_group(s_obstacle_list *obstacles, real radius);

bool obstacle_list_add(s_obstacle_list *list, word flags, point2f const *center, long object_index, real radius);

// score 625 (was 675): at retail's length (2986/2986 B, frame 0x1f88), first difference +0xa (the prologue's register homes); the two
// stacked score lines below are merged into this one (m3 lane 11 r102).
// M3 lane 7 r208 (H2M_FAST with 0x270930, MATCH throughout; control 675; aligned = difflib count of differing
// instructions, masked = with registers and esp slots masked; control 601 / 468): the search arm first, `if
// (obstacles->count > 0) { search } else { copy out }` (retail's fall-through order: the copy is out of line) 707
// (2986 B, masked 424); on it retail's retry flow (`avoid` first, the second search assigning `found` in each arm, one
// `if (!found)` failure block) 759 (3025 B, frame changes at +0x1, masked 385); on it the start pair in one if/else ahead of
// the input pointer 751 (2963 B, masked 393); that if/else alone on this body re-measured 750 (2960 B, masked 437); the
// search arm first with `bool last` 740 (2966 B, masked 391); with first_output zeroed at entry 732 (2986 B, masked 425).
// Lane 14 r77's shape patch still applies: 771 (2938 B, aligned 465, masked 244). Body unchanged.
// MiniMax E (11-20): no new form and no lower score (675): retail re-tests the input's type after the obstacle setup,
// so the collision pass is a separate top-level test, and it keeps the success result in a byte at [esp+0x13]; the
// forms tried here (the radius as one ternary 708, the result as a bool 754, the collision pass split out 848 with
// the frame at 0x1f84, a short frame 704, the radius declared before the pathfinding 674, the radius compared against
// the 0.2f literal 675 and the ternary with the reorder 704) all land at or above the baseline, so the body stands.
// MiniMax I (11-20): no new form, no lower score (675): the frame and the length (2986 bytes) are retail's and what is left is the entry's colouring - retail takes the path pointer into EBX after the pushes, keeps the success flag in the byte at [esp+0x13] and loads the source radius before the 0.2f constant, where this build takes the pointer into EAX before the pushes and keeps the result in a dword at [esp+0x64], and the homes of the radius, the maximum height and the count sit at different offsets.
// MiniMax I (11-17, run 103): no new form, no lower score (675): retail still takes the path pointer into EBX after the
// pushes, keeps the success result in the stack byte at [esp+0x13] and loads the source radius before the 0.2f
// constant, where this build takes the path pointer into EAX before the pushes and keeps the result in a dword; the
// frame and the length still agree, and the earlier rounds' frame probes and permutation searches found nothing lower.
// MiniMax R (11-17): no new form, no lower score (675): the frame probe over this body (dead locals of 4, 8,
// 12, 16 and 32 bytes and a long) leaves the count at 675 and the width variants give 674 to 736; an annealed
// permutation search found no variant below 675 and the radius as one ternary gives 708, so none was kept.
// MiniMax D (11-16): 675 (was 675), nothing kept: retail takes the path pointer into ebx after the
// pushes, keeps the success result in the stack byte at [esp+0x13] and loads the source radius before the 0.2f
// constant, this build takes the path pointer into eax before the pushes, keeps the result in a dword and loads
// the constant first, so the obstacle, search and step homes that follow differ from the first step block
// onwards; the frame 0x1f88 and the length agree with retail, and the prologue's forms tried here (the path
// reading after the radius block, the radius as one ternary, the result as a byte or a bool) all score lower.
// MiniMax G (11-18): no new form, no lower score (675): hoisting the settings flags into a local before the
// obstacle block measures 756 against 675 and is restored; the first difference is still at +0x14, where retail
// takes the path pointer into EBX after the pushes, keeps the success result in the stack byte at [esp+0x13] and
// loads the source radius before the 0.2f constant, and this build takes the path pointer into EAX before the
// pushes, keeps the result in a dword and loads the constant first.
// MiniMax A (11-19): no new form, no lower score (675): at retail's length the first difference is still +0x14, the
// prologue's register homes - retail takes the path pointer into ebx after the pushes, keeps the success result in the
// stack byte at [esp+0x13] and puts the actor pointer at +0x4c, the radius at +0x2c and the completion flag at +0x2b,
// where this build takes the pointer into eax before the pushes, keeps the result in a dword at +0x64 and puts the
// actor pointer at +0x54, the radius at +0x24 and the flag at +0x22; the out parameter's short type stays BLOCKED by
// its declaration and the caller in path.cpp.
// MiniMax R (11-14, run 65): no new form, no lower score (675): the retail disassembly of 0x2c41b0 confirms the
// prologue's shape - the path pointer is taken into ebx after the pushes, the success result is kept in the stack
// byte at [esp+0x13] and the source radius is loaded before the 0.2f constant - where this build takes the path
// pointer into eax before the pushes and keeps the result in a dword, so the obstacle, search and step homes that
// follow differ from the first step block onwards. The frame 0x1f88 and the length agree with retail, the
// permutation search over this body never beat its baseline, and no new form was found this round; the body stands.
// MiniMax H (11-14): no new form, no lower score (675): the frame 0x1f88 and the length agree with retail, but the
// prologue's homes do not: retail takes the path pointer into ebx after the pushes and keeps the success result in the
// stack byte at [esp+0x13], where this build takes the path pointer into eax before the pushes and keeps the result in
// a dword; retail also loads the source radius before the 0.2f constant, so the two orders differ before the first
// step block is reached and every later home follows.
// The permuter over this body (300 s, one job, 26 tries over the reduced and the full image) lowers the baseline of 675
// by one point only, to 674, and the form it found is the banned one: the two cache offsets are hoisted into a local
// that holds the constant (tmp0), so it was dropped.
// MiniMax R (11-14): no lower score (675): the permuter ran over this body (300 s, three tries) and
// never beat its baseline; the frame 0x1f88 and the length agree, retail keeps the success result in
// a stack byte where ours keeps a dword, loads the source radius before the 0.2f constant, and the
// path pointer and the obstacle, search and step homes differ.
// MiniMax G (11-10): no new form, no lower score (675).
// Earlier at 675 (was 675): the 675 differing lines are 541 real ones (the rest are the unmatched
// MiniMax I (11-06): retail's prologue interleaves the compare with the pushes and keeps the
// pathfinding read after the radius block; no new form, no lower score.
// MiniMax A (11-04): pathfinding read after the radius block 674, final_complete below the height 697,
// radius as one ternary (retail's load order) 704, pathfinding after the radius with a short frame
// identifier 703, long step counter 764, bool result 736 and 756 with that order, the type guard split
// into three sibling tests as retail does (setup, search-or-copy, object-index pass) 770; the permuter
// (113 tries, annealed) found no variant below 675; no keepable gain.
// callees and the relocated globals); the frame 0x1f88 and the length agree, but retail keeps the
// success result in a stack byte where ours keeps a dword, loads the source radius before the 0.2f
// constant, and the path pointer and the obstacle, search and step homes differ.
// Earlier: the frame 0x1f88 and the length agree, but retail keeps the success result
// in a stack byte where ours keeps a dword, loads the source radius before the 0.2f constant, and
// the path pointer and the obstacle, search and step homes differ.
// Round 134: retail's result is a stack byte (ebx = pathfinding, then NONE): bool result 757; radius as
// one ternary (retail's load order, one store) 744, with bool result 773, with the pathfinding read after
// the radius 740, all three 775.
// Frame 0x1f88 agrees; entry completion/result/path and obstacle/search/step homes differ.
// Earlier 711 from 735: uniform native forward obstacle indices recover the frame.
// Frame 0x1f88 agrees; radius/pathfinding entry schedule, success-result and avoidance-workspace homes differ.
// frame 0x1f88 agrees; result/path pointer and obstacle/search/step homes differ.
// Short/signed byte result 740/788; long/byte inserted count 730/741; word flags 742.
// Long inserted count has retail frame but 2965 bytes; native reverse index 770/2925 bytes; original length preserved.
// Round 121: Byte last-step predicate 735 kept; insertion-only/all avoidance storage scopes 742/763; Boolean enable bit 740; word retry 740; bit plus retry 742; byte-last plus bit/retry/both 735/737/734. Extra one-point combination rejected.
// Shared slot predicate 782; chained list resets 742; complete step memcpy transfers 753;
// unsigned word result 740 (two-point gain rejected); direct search decision 742 (fast).
// Original complete body and existing insertion helper call restored.
// Late constant success 771; early completion observation 740; unsigned-word input ordinal 775;
// word truncation result 754; unsigned-word inserted count 742 (fast). Two-point gain rejected.
// Round 155: double radius/height and short completion storage, then unsigned flags with double height: radius 777; height 728; radius height 797; completion 757; radius completion 795; height completion 758; radius height completion 769; height native mask 728. Double-height forms add qword x87 traffic and frame 0x1f98; all restored.
// Settings mask/cache/both at uses 735/736/736; all five forward obstacle indices 711;
// byte truncation 735; mask with indices 711; cache with indices 719; all observations/indices/byte 719.
// Native index in obstacle-transform/blocking-transform/retry/failure/ignored loops alone
// 735/756/723/735/735. Uniform native forward indices selected; reverse/output/step indices unchanged.
// Initial incompleteness bool/byte/word/long 711/711/752/770; with bool success
// 766/766/773/754. Original saved completion, long result and all native indices restored.
// Round 155 on native forward-index frame: bool/byte success 757/774; radius before pathfinding 710;
// radius with bool/byte result 759/776; later long/bool/byte result 710/777/786. One-point gains rejected.
// Negative failure bool/byte/short/long, original entry order: 774/774/766/766;
// negative failure with radius before pathfinding: 775/775/762/762 (fast).
// Original success result, insertion path and five native forward indices restored.
// Pathfinding at every use 785; one actual transform workspace 760; both 825; paired segment start/node 735;
// paired with live pathfinding/shared scratch/both 777/763/812; complete receiver graph with word frame 810. Original source restored.
// Radius from field or ternary, before/after path and long/bool success:
// 766/773/764/774 and 744/773/740/775; original selection restored.
// Round 354 recovered-frame graph: shared 3D/2D/both difference producers 711/711/711;
// native signed-word frame alone/with 3D/with 2D/with both 709/709/709/709 (two-count gains dropped);
// complete producer graph with Boolean success 750. Original complete body restored.
// Earlier native retry Boolean 675 from 705. Round 282: goal insertion helper, original/short
// forward indices and long/Boolean success [712,795,748,812]; flag-count before count
// publication with the same storage combinations [675,754,737,777]. Original complete body restored.
// Round 171: actual first/retry searches produce the returned result; bool/byte/short/long
// with long retry 773/751/753/727, with bool retry 761/752/748/722.
// Shared slot-enabled predicate on the native forward-index frame 777. Original complete body restored.
// Round 72 (lane 8, plain checks): retail picks start and start_node with one test (an if/else
// assigning both) after the out-count test, then computes the step pointer, keeps the frame index
// as a short ([esp+0x40] word store) and zeroes first_output at entry with flags. The if/else alone
// 707 (2976 B), with the step pointer after it 750 (2960 B); first_output zeroed at entry 700; short
// frame index 704. All restored.
// Round 191: native byte success with completion/ordinal/segment scalar identity groups,
// all eight subsets 754 each. Lexical scalar identities do not recover the byte/word
// homes; original dword success and all original identities restored.
// Round 203: Actual geometry producers: existing point setter, all complete point memcpy transfers,
// prior-direction memcpy, and all seven nonempty combinations 675 each; complete memmove graph 779/2942
// bytes. Geometry transfers canonicalize without recovering byte success, radius/pathfinding ownership or
// scalar homes. Original body, helpers, copies and all five native forward indices restored.
// Round 201: Existing search inline/default and stdcall 675; cdecl variants 680 and lose matched
// 2c4030. Boolean success with inline/cdecl/stdcall 754/753/754. Existing actor getter, exact
// shared magnitude, actual const actor record and all seven native producer combinations 675;
// complete graph with Boolean success 754. Original body, includes, layout assertions and search
// declaration restored. Reduced control 2c39f0 already differs in the unchanged preview; no full-
// image loss accepted.
// Round 232: Once-read radius/options/both, per-use flags alone/with radius/with options/with both, then all with Boolean success
// 754, 748, 773, 675, 754, 768, 773, 786. Original executable source restored.
// T47: Input-step cursor / forward inserted-step cursor / repeated blocking-segment receiver
// subsets 730/728/766/675/730/728/766; all with Boolean success 752. Original body restored.
// Round 260: Six direction/previous-direction/world-start declaration schedules 675/675/675/675/675/675;
// reversed schedule with bool/byte success 754/768. Original evaluations and entire body restored.
// Round 261: all six relative lexical schedules of direction/previous-direction/world-start
// 675/675/675/675/675/675; world/direction/previous with Boolean success and then signed-word frame
// 754/751. Original names, types and complete body restored; byte success and scalar/geometry homes remain.
// Round 481: Independent obstacle/blocking/source transform-output lexical identities, all seven
// subsets 675 each; complete transform graph with travel-direction identity 675. Original body restored.
// Round 115 (lane 7, fast; aligned = difflib count, 601 at 675): bool result re-measured 754 (aligned 609; the
// epilogue is then duplicated and the failure path threads to its own `xor al, al` exit as in retail, but
// inline where retail places it last); the failure path as `return false;` 776 (the result's slot goes, frame
// 0x1f84); bool result with the retry search assigning `found` and one `if (!found)` failure block 746 (2974
// bytes, aligned 590), with retail's flag loop (short index, `flag` tested per obstacle under
// `step == count - 1`) alone 752, both 746 (2969 bytes, aligned 571; the failure block then sits last,
// identical to retail's); the copy loop through a local output count stored once after it 714 (2974 bytes,
// aligned 634), with the previous combination 749 (aligned 583; retail's copy-loop shape, other registers).
// Round 291: conditional/default-high actor-height producers, signed/unsigned flags and
// long/Boolean success, 727/760/727/760/729/750/729/750. Original complete body restored.
// Round 481: Independent obstacle/blocking/source transform-output lexical identities, all seven
// subsets 675 each; complete transform graph with travel-direction identity 675. Original body restored.
// Round 261: all six relative lexical schedules of direction/previous-direction/world-start
// 675/675/675/675/675/675; world/direction/previous with Boolean success and then signed-word frame
// 754/751. Original names, types and complete body restored; byte success and scalar/geometry homes remain.
// DH272: Actual parent-chain node cursor with frame/group/success long-long-long, long-long-bool, long-
// short-long, long-short-bool, short-long-long, short-long-bool, short-short-long, short-short-bool
// 707/761/682/748/707/768/699/755. All regress; original parent ordinal, signed native fields, result,
// copies and body restored. Byte success, radius/pathfinding and scalar/geometry homes remain.
// Round 300: Complete ten-byte obstacle/blocking CRT header resets and whole-step memmove
// subsets 1/2/4/3/5/6/7, then all with Boolean success:
// 749/726/745/768/731/739/743/762. Original complete body restored; success/radius/pathfinding and workspace homes remain.
// AC475: Native outgoing mask byte/signed-byte/word/dword with long success
// 774/774/675/675; with Boolean success 775/775/754/754. Original mask, result and full body restored.
// Round 200 (m3 lane 3, fast control 675): first_output zeroed at the top after flags 700, between actor
// and flags 701, with bool result 773; actor through actor_get with the typed field 675 (same code);
// radius ternary with early first_output 676, plus pathfinding read after the radius (retail's entry
// order) 672, plus bool result 745 (2968 bytes: retail's NONE in EBX and result byte). All restored.
// B384: Single actor-action predicate bool/byte/short/long, original/native shifted global
// bit consumer: 773/773/783/782/773/773/783/782. NOT kept: new predicate storage is established inside a test
// without an exact match. Original actor observations, bit consumer and full body restored.
// m3 lane 11 r63 (fast): actor pointer declared first 757 (2995 B); `*complete` read after the actor/height
// block 673, after the output clears 676, just before the step loop 704; that 673 form with bool result 755;
// `ignored` set after the out-count test 675; `radius < source.radius` 675. All restored.
// B388: Plain two-list transform table, long/short list ordinal, indexed/advancing
// obstacle receiver and long/Boolean success: 827/861/827/861/794/806/794/806.
// All regress and shorten away from retail; original distinct transform loops restored.
// Round 67 (m3 lane 10, fast; aligned difflib counts in brackets, 601 at 675): the enabled-bit test written as the
// matched 0x1b5aa0 writes it, `(bool)((g_557c40[9 >> 5] >> (9 & 31)) & 1)`, 702 [602] (retail's `shr eax, 9; test al,
// 1` shape, ours in EDX); that without the outer parentheses 702 [602]; with the mask test as `(g_4ee4ec & mask)` 702
// [602]; with a bool result 749 [610]; plus the radius ternary ahead of the pathfinding read 777 [607].
// P314: Cache-versus-stack workspace producers, independent conditional/branch/default
// obstacle/search assignments: 743/730/730/730/743/730/730/730. All regress; original
// pointer initialization, once-read cache selection and complete body restored.
// P314 further: Existing normalizer with ordered-positive trace admission, original/shared
// 2D difference: 712/714, frames 0x1f8c against 0x1f88, lengths 2986/2988 against 2986.
// NOT kept: both regress; unordered working-value changes require equality. All restored.
// DH352: Entry radius/height/outgoing-mask lexical identities, seven subsets 675 each;
// complete graph with Boolean success 754. Original entry scalars and full body restored;
// byte success, radius/pathfinding schedule and scalar/geometry homes remain.
// Round 129 (m3 lane 7, fast; aligned/masked control 415/270): entry grid of radius ternary, radius before pathfinding, (bool) enabled bit, final_complete after the actor block, first_output at the top,
// 31 combinations: 674 twice (radius before pathfinding with the ternary and complete moved; gain 1), the rest 675-703. Retail's failure block: retry assigns `found`, one `if (!found)` block, short flag
// loop testing `flag` per obstacle, `goto done` 741 (2968 B, masked 246), with `bool result` 746 (2969, masked 228), with `return false;` 793 (masked 234); on 746: radius ternary first 789 (2953), (bool) bit
// 775 (masked 224); without bool 764. Types seen in retail: `short ignored` 706 (2976), retry-loop index short 744 (2965), ignored-loop index short 675 (same code), `short frame` 704, ignored+frame 701,
// all three index/ignored 724; on `bool result` + failure block: all three 739 at retail's 2986 B (masked 223, the closest yet, but positional), with frame 749 (masked 221). Left there: copy loop and `truncated` in BL.
// B437: Stored passthrough-point producers with four count/receiver contracts
// 738/760/741/744; with bool success 766/783/773/755. NOT kept: all regress;
// byte success, radius/path acquisition and scalar/geometry homes remain.
// Round 148 (m3 lane 6, fast; aligned in brackets, control 675 [601]): short index and entry pointer in both transform loops
// (retail's movsx/lea/cmp si form) 697 [569]; bool result 754; radius ternary 708; first_output zeroed at entry 700;
// inserted count and truncation flag before the value28 test 710 (2976); start and start node if/else 750 (2960); retail's
// retry flow, two calls 779 (3012); all together 789 (2974) [623], without bool result 721 (2965) [596]. Greedy on aligned:
// transform loops plus early count and flag 681 [567]; with short node index 734 (2963) [543]; with the frame re-read 732 [632];
// positive obstacle-count arm first 715 [527]; all four 734 (2964) [631]. `inline` on 0x210690, 0x2104b0, both, or 0x2c4030 675.
// B437: Stored passthrough-point producers with four count/receiver contracts
// 738/760/741/744; with bool success 766/783/773/755. NOT kept: all regress;
// byte success, radius/path acquisition and scalar/geometry homes remain.
// P351: Complementary complete-step truth in bool/byte/short/long with long/Boolean result:
// 675/675/719/705/754/754/713/719. NOT kept: no byte match; radius/path acquisition, success byte and scalar/geometry homes remain.
// Original complete body and existing helpers restored.
// Round 74 (m3 lane 10, fast, caller 0x270930 MATCH in each): count read once into a named short 675; last step index in a long local 732; input pointer after start and start node 675; start node before the start
// point 707 (2976); `bool last` 736 (2959); `ignored` declared at the loop top 675; first_output declared in the for 675.
// Then 20 mechanical spellings through the same check (ternary and if, compare forms, operand order, constant declarations swapped): 675 eighteen times, 676, and `!(a <= b)` for a compare 698.
// w14F walk (r718), statement by statement against retail 0x2c41b0-0x2c4d57: no wrong field, offset, condition direction,
// callee or argument; every block (entry radius/height/actor, flags, step loop, transforms, search/retry/failure, node walk,
// copy-out, object-index pass, type chain 2/3/1/4/5/6/7) agrees in behaviour. What retail shows that this source does not:
// (1) after the radius normalisation retail stores 0.0f at [esp+0x58] (0x2c4ba2), i.e. the segment direction is a three-float
// local with k = 0; `vector3f delta; ... delta.k = 0.0f;` passed as `(point2f const *)&delta` is 676 (2988 B, frame 0x1f8c);
// (2) local types: ignored is a short (0x2c4a13 cmp word [esp+0x3c], -1; stored from the word at +0xdae), frame is a short
// (0x2c4405 word store; the callees take a short), node_index is a short (0x2c48ba test cx,cx), loop indices are shorts
// (0x2c4570 movsx/cmp si), result is a stack byte (0x2c41f1). Alone: ignored 703, frame 707, node_index 676, result 762,
// transform loops 712, retry loop 730. ignored+frame+node_index+(1) is 672 (2986 B, frame 0x1f8c) but the mnemonic
// alignment gets worse (diff 391 against 348), so nothing is kept;
// (3) callee types, not editable here: the out parameter `type` is a short* (retail writes words at 0x2c4c52..0x2c4cc0 and the
// caller 0x270b8f stores the low word of its slot), `short *type` with the casts gone is 675 here, identical code, but
// needs path.cpp's declaration and caller local changed; state->source.unknown04 reaches avoidance_search as a raw
// zero-extended byte (0x2c4741 xor ecx,ecx; mov cl,[eax+4]) where ours emits test/setne, so the field is a bool in retail
// (path.h declares byte); the (byte) cast on flags is codegen-neutral (dropped = 675).
// M3 lane 12 r108 (fast, caller 0x270930 MATCH throughout): `real radius = state->source.radius; if (radius < 0.2f) radius =
// 0.2f;` 754; every `goto done` as its own return (`return false;` on failure) 776 (frame changes: `result` folds away, retail
// keeps it as the stack byte [esp+0x13]); every `goto done` as a `break` out of the step loop 745 (2971 B); that with `bool
// result` 754 (2986 B); the copy-out loop on a `short output_count = *out_count;` local written back after the loop 714 (2974
// B, frame 0x1f8c: the local spills). Retail's three epilogues: the loop end and the truncation share `return result` (the
// byte reloaded), the `*out_count >= 4` test has its own `*complete = false;` epilogue, and the failure path returns 0 (`xor
// al, al`) after the flag loop; retail keeps the out count in AX through the copy-out loop and stores it once after it. Restored.
// MiniMax H (11-13): no new form, no lower score (675); the frame agrees at 0x1f8c, but retail keeps the state
// in EDX and the object index in ESI where ours keeps the count in EBP and the state in EDI, and the out
// parameter's short type is still blocked by the declaration and the caller in path.cpp.
// Earlier at 675 (was 675): retail's result is a stack byte, NONE sits in EBX and the step loop computes start and start_node
// before the input pointer; register homes and the transform loops' short indices differ.
// M3 lane 3 r225 (fast agrees with plain at 675; aligned [exact, stack-masked, register-masked] base [602, 524, 471]): bool result
// 754 [610, 531, 458]; with first_output declared at entry (retail zeroes [esp+0x68] there and stores the word count into it at
// each step's end) 773; bool result with start and start_node computed before the input pointer 724 [608, 513, 437]; all three 745;
// start and start_node before the input alone 675 (same score). The out parameter's short type stays BLOCKED by its declaration and
// caller in a file another lane holds this round.
// Lane 5 r166 (fast alone, control 675; CAVEAT on callee 0x2c0d60). Retail inlines obstacle_list_add (0x2c0d00) for the
// state-point add: it loads the object index and radius before the count test and stores x then y with no spill. The existing
// helper called there 712 (frame 0x1f8c: the helper volatile-reads radius and y to keep its own copy matched, so the inlined radius
// spills); BLOCKED-BY 0x2c0d00 for that form (src/unknown_2c0d00.cpp was another lane's file this round). The source
// record's byte at +4 (passed to both searches) declared bool in include/path.h 729 (2960 bytes); result as an unsigned byte 768 (2958); the radius clamp
// written from the source value (`radius = source; if (radius < 0.2f) radius = 0.2f;`) 754; ignored, frame and node_index
// as shorts together, without the delta change 701 (2976). All restored.
// m3 lane 14 r77 (fast, 0x270930 and 0x2c4030 matched each time; difflib counts with addresses masked / registers and
// offsets and XMM/integer registers masked too, control 418/275): retail passes the end-node local ([esp+0x18], the one carried to the next step) as
// both searches' goal node: previous_node there 735 (2960 B, masked 273). Retail's three sibling `input->type == NONE`
// tests (setup; search-or-copy; object-index pass, the node walk then reading input->point.output_index; MiniMax A's
// listed 770) re-measured 822 (2906 B, masked 237), with that goal 778 (2945 B, 216), with the copy block reading the step back from its output entry (retail's
// `lea edx, [eax + 0xc]` after the rep movsd) 813 (217), both 759 (2945 B, 213). On 759: the start/start_node if/else 769
// (206), short transform-loop indices 764 (203), short frame 752 (211), all three 782 (194). On that: retail's retry flow
// (a second search assigning `found` in each branch, one `if (!found)` failure block), `!avoid` first / `avoid` first
// 730/758 (2937 B, frame 0x1f8c: the byte `last` is normalised into a new slot), with retail's flag loop (short index,
// `flag` tested per obstacle under `step == count - 1`) 730/758 (masked 191/187); plus `bool last` 779/769 (2921 B,
// masked 186/183); plus bool result 741/745 (2938 B, 772 against 775 instructions, masked 178/175: retail's separate
// `xor al, al` and out-count epilogues appear). On 745: obstacle/search pointers set before `last` 754 (168), input after
// start/start_node 772 (162), both 778 (162); on 778: the radius ternary 809, pathfinding after the radius 780,
// first_output zeroed at entry 798, ternary with first_output 771 (plain 771, 2938 B, aligned 357, masked 155; the whole
// form is build/r77/2c41b0-r77-shape.patch in worktree m3-lane14). Left there: ours keeps count in BP and state in EDI
// through the prologue (retail: state EDX, object_index ESI, flag EDI, EBP scratch), and source.unknown04 is a byte here
// (test/setne at both searches) where retail zero-extends a raw byte; that field is assigned in held 0x261280 and lane
// 13's 0x260670, so it was not retyped. Nothing kept: every form scores above 675.
// MiniMax D (11-10): no new form, no lower score: the permuter ran past its time limit without a result.
// MiniMax A (11-12, run 62): no new form, no lower score (675); the prologue already differs at +0x14, where retail
// takes the state argument into EBX and indexes the g_4e0300 pool's data with it (twelve-byte entries) while ours
// takes the actor index into EAX and indexes g_4f55f0's data, and the count stays in EBP where retail keeps the
// state in EDX, so the whole body is laid out differently.
// MiniMax A (11-14): no new form, no lower score (675); retail keeps its result in a stack byte and its pathfinding
// pointer in ebx where ours keeps the result as a word and spills the pathfinding, and the homes of the flags and
// of the type byte differ, so the two bodies stay laid out differently from the first instruction.
// m3 lane 11 r102 (fast, 0x270930 MATCH throughout): `bool result` re-measured 754 (NONE then takes EBX as in retail, but
// our build loads a zero into EDI and compares the out pointers and the cache against it, where retail tests each register
// against itself and keeps the flag pointer in EDI; retail's first_output is a short zeroed at entry with a dword store and
// rewritten with word stores). On bool result: the state-point add through the existing obstacle_list_add 795 (3006 B);
// `flags` declared before `actor` 754; maximum_height declared before `actor` 754; the failure path's flag loop index as
// short 752. On this body: that add through obstacle_list_add with first_output declared at the top 732. Diagnostic: the
// add through a clean non-volatile inline copy of 0x2c0d00 725 (2966 B), so that inlining alone is not the cause.
// MiniMax E (11-17): no new form, no lower score (675): the prologue still differs at +0x14, where retail takes the state
// argument into ebx and indexes the g_4e0300 pool's data with it (twelve-byte entries) while this build takes the actor index
// into eax and indexes g_4f55f0's data, and the count stays in ebp where retail keeps the state in edx, so the two bodies stay
// laid out differently from the first instruction.
// m3 lane 7 r178 (fast, 0x270930 and 0x2c4030 MATCH each time; aligned difflib counts as [exact, addresses masked, stack offsets
// masked too], control 675 [527, 418, 362]): nothing kept. The radius through an inline maximum helper (`a > b ? a : b`, source
// radius first) 754 [528, 420, 364]; the actor's linked index read through a named data base ahead of the record pointer (retail
// loads the pool's data into EBP, reads [eax + ebp + 0x26c] and then adds) 679 [532, 423, 367]. Lane 14 r77's whole shape body
// re-measured on today's tree 771 (2938 B) [480, 357, 276]: closer by alignment, but it keeps the count in BP and the state in EDI
// from the prologue on, where retail reads the count from its stack slot at the loop head and reloads the state inside the loop.
// On that shape: the linked index through the data base 778 [484, 361, 279]; the pathfinding read ahead of the radius 770
// [480, 357, 275]; the radius through the maximum helper 782 [482, 361, 279]. At retail's exact length the positional count only
// falls when the whole frame lines up at once, so single structural fixes all raise it; the next round needs the whole body
// rebuilt against retail by alignment (start from that shape: state left in its stack slot, count unregistered, NONE in EBX).
// MiniMax B (11-18): 675 (was 675): no new form, no lower score. Read the listing again: retail pushes ebx, ebp
// and esi before it stores anything and edi after the radius compare, keeps the pathfinding pointer in ebx and stores it
// at +0x44, writes the success result as a byte at +0x13, keeps the actor pointer at +0x4c (zeroed first), the radius at
// +0x2c and the completion flag at +0x2b, while this build takes the pathfinding pointer into eax before the pushes and
// spills it at +0x50, writes the result as a dword at +0x64, and keeps the actor pointer at +0x54, the radius at +0x24 and
// the completion flag at +0x22; the frame agrees at 0x1f88. The out parameter's short type stays BLOCKED by its
// declaration and the caller in path.cpp.
// M3 lane 4 r218 (fast with 0x270930/0x2c4030, both matched; control 675, aligned 418, masked 276): lane 14 r77's shape body
// re-applied to this file 771 (2938 B, aligned 357, masked 158); on it the enabled bit as `(bool)((g_557c40[9 >> 5] >> (9 &
// 31)) & 1)` 760 (masked 153), `last` as a byte 788 (2922 B). On this body: maximum_height declared ahead of the radius
// 676; `last` computed after the obstacle/search pointers 675 (masked 273); that with the (bool) bit 719. Body unchanged.
// m3 lane 9 r145 (fast, 0x270930 and 0x2c4030 matched each time; control 675, 643 of 778 rows differ with addresses masked):
// retail precomputes `count - 1` into a stack home, keeps the step index in a stack home and out_count's pointer in ESI at the
// loop head, and holds the flag pointer in EDI and NONE in EBX from the prologue on. `last` as `final_complete && step == count -
// 1` 762 (2948 bytes, the frame changes); the out-count test as `!(*out_count < 4)` 675 (same code); `count - 1` named once as
// a short for `last` and the failure path's test 733 (2976 bytes); `object_index != NULL` 675 and `actor != NULL` 675 (same code).
// M3 lane 3 r273 (fast): the two obstacle-list clears through a file-local inline clear helper 675 (same code); the two
// centre-transform loops through a file-local inline helper 1099 (2632 bytes: called out of line), `__forceinline` 846 (2867
// bytes); both helpers 1099 / 846.
// m3 lane 6 r204 (fast, plain agrees; 0x270930 and 0x2c4030 matched each time; difflib counts as [exact, stack offsets masked,
// registers masked too], control 675 [418, 362, 276]; nothing kept, the whole form is build/r204/lead-2c41b0-shape.patch in
// worktree m3-lane6). Lane 14 r77's shape re-applied 771 [357, 276, 158]. On it, each step read off retail's listing: `short
// ignored`, the enabled bit as `(bool)((g_557c40[9 >> 5] >> (9 & 31)) & 1)`, an entry pointer in both transform loops (retail's
// folded first read then `lea`), `!avoid` arm first, inserted count and truncation flag ahead of the value28 test, `short
// node_index`, the copy-out loop on a local output count stored once after it, a short index in the ignored loop, the segment
// direction as a three-float local normalised by the file's avoidance_normalize2d with `k = 0.0f` after it: 764 (3002 B)
// [344, 279, 121]. Plus a named `point3f const *goal = &input->point.point` for the direction, both searches, the point copy
// and the z reads (retail keeps it in ESI after the search call) 808 [283, 219, 95]; plus function_2c0d60's direction pointer
// declared between `direction` and `unit_index` (retail computes that ECX argument right after the last two pushes, i.e. it is
// the ninth parameter; definition, three declarations and three calls changed together, 0x29a190 stays matched, 0x29cbb0 378
// unchanged, 0x2c0d60 920 -> 928 plain) 807 [286, 220, 88]; plus the search's flag as a byte parameter and field (retail pushes
// the source record's byte zero-extended, no test/setne; 0x2c4030 and 0x2c3900 stay matched) 795 [279, 213, 81]; plus `actor =
// NULL` declared ahead of the radius (retail zeroes EAX in the first block) 794 (3018 B, plain 794) [277, 210, 74]. Those last
// two alone on main's body 715 (2960 B) [407, 347, 267]. On the 764 form: without the local output count 743 (2938 B) [294, 225,
// 108] (that local alone moves the prologue's homes), `long ignored` 772, `long node_index` 757, without `k = 0.0f` 739 (2986
// B), inserted count declared late 764 [355, 287, 138], the radius as an if 788, first_output declared before the loop 764. On
// the 794 form: the start pair as two conditionals after or before the input pointer 818/813, the if/else arms' statements
// swapped 815, the input pointer first 813, `last` after `ignored` 794, `last` first 795, search pointer first 794; the actor's
// linked index through actor_get again, an array subscript, a named long read first, a typed view pointer or `data + 0x26c +
// index * 0x888` 794/794/794/795/794 (none gives retail's data base in EBP with `[eax + ebp + 0x26c]`); the state-point add
// through the existing obstacle_list_add 812 [315, 175, 84]; 0x2c0d00 with plain x/y/radius stores (diagnostic) loses its
// match (18) and gives 774 [319, 172, 80]. Left on the 794 form: this build keeps a zero in EBP through the prologue and the
// state in EBX (retail: state EDX, actor index ECX, actor and its zero EAX, NONE EBX, the pool data in EBP), which rotates with
// unrelated edits (`long step` gives state EAX, actor index EDX, actor ECX: retail's three one step round); the two inlined
// obstacle adds (retail loads the arguments ahead of the count test; 0x2c0d00's body reads radius and y through its own
// steering forms, so it inlines with a spill); previous_node carried in ECX to one store after the value28 arms; the node
// walk's parent read placed after the y copy. Positional counts only fall once every block has retail's row count, so the
// next round should finish the alignment on that patch (the adds first), not on this body.
// M3 lane 10 r133 (fast, control 675): first_output declared with the top-level defaults (retail stores its zero in the
// prologue with flags, at +0x68) 700, after maximum_height and ahead of flags 701; `bool result` with it 773, alone 754
// (NONE then takes EBX as retail, but a zero is cached in EDI and the state pointer moves to ESI); `bool result` with the
// radius as one ternary 765 (2968 B; the radius is then stored once, as retail).
// M3 lane 4 r234 (fast with 0x270930 and 0x2c4030, both MATCH; control 675): `flags` as a dword 675; `final_complete` as
// a byte 675; `previous_node` initialised to NONE 731; the actor pointer through the existing actor_get 675; `previous_point`
// declared ahead of `previous_node` 675 (the same code each, apart from the NONE initialiser). Body unchanged.
// M3 lane 14 r129 (fast with 0x270930 and 0x2c4030, MATCH each run; control 675, aligned 601): the step loop under a
// redundant `if (0 < count)` 703 (2961 B, aligned 598: the guard is not free here, the loop's entry test changes); with
// `bool result` 754 (aligned 610); the pathfinding pointer read from the state at both searches and the trace (no entry
// local) 769 (2969 B); `*complete` read in `last` (no entry copy) 769 (2963 B); the actor's linked index read once into
// a named `long linked` for the height and the flags 761 (aligned 606).
// Accumulated actor bits, leaf-selected mask, optional low bit added, separate
// option bits combined with base, or conditionally selected option bits 675/735/675/768/775.
// Accumulated, leaf-selected and separate option bits with Boolean success 754/754/769.
// The accumulated form keeps the old register homes. Boolean success moves the
// entry allocation and keeps the stack homes different from retail's.
// M3 lane 12 r162 (fast with 0x270930 and 0x2c4030 matched; control 675; retail keeps the pathfinding pointer in EBX at
// entry, flag EDI, object_index ESI, NONE EBX, the result in a stack byte and first_output's zero as a dword store): the
// pathfinding pointer declared after the radius 674 (one count, not kept); the step counter as long 764 (2949 B);
// first_output as long 676; `flags` declared first 702; `bool result` with the pathfinding pointer after the radius 756
// (first difference +0xa); the pathfinding pointer after the radius with the actor pointer right after it 697. Body unchanged.
// M3 lane 14 r132 (H2M_FAST with 0x270930/0x2c4030, MATCH each run; control 675): the pathfinding pointer read through a
// const reference at both searches and the trace 675, the source radius bound to a const reference for the clamp 675,
// `result` declared after maximum_height 675 (same code each); `bool result` with either reference 754; `bool result`
// declared after maximum_height 773 (2990 B).
// M3 lane 8 r214 (h2m fast with 0x270930 MATCH; control 675, aligned/masked/frame-blind 601/523/536): the flag bits
// accumulated with `|=` 675 (same code); the node walk reading the parent index before the entry's stores 725 (2960 B);
// the inserted points copied by `while (inserted_count > 0)` from `inserted[--inserted_count]` 727 (2966 B); the state
// point's radius and object read into named locals ahead of the count test (where retail loads them) 725 (2966 B); the
// previous-direction pointer set inside the actor test and passed to 0x2c0d60 725 (2976 B).
// M3 lane 16 r164 (fast with 0x270930/0x2c4030, both MATCH; control 675, aligned 418/362/276): the matching runs of the
// aligned listing sit at row offsets from -5 to +57 (retail lays several blocks out in another order), so single forms only
// reshuffle rows. The enabled bit as `(bool)((g_557c40[0] >> 9) & 1)` 702 (retail's shr/test shape); a short index in both
// centre-transform loops 713 (first difference +0x1); the last-step flag as bool 736 (2959 B); an entry pointer in both
// centre-transform loops 675 (same code); the node index stored before the point copy in the value28 else arm 694. Retail
// computes 0x2c0d60's previous-direction pointer in ECX right after pushing its last two arguments (the ninth parameter in
// declared order); that move needs declaration and call edits in two other lanes' files this round.
// M3 lane 14 r141 (H2M_FAST with 0x270930 and 0x2c4030, MATCH each run; control 675, aligned 601): lane 6 r204's 794 shape
// re-applied to today's tree (0x2c0d60's definition re-edited by hand) 794 (3018 B, aligned 334, slots and registers masked
// 183; 0x2c0d60 933 there against 925 in the full build). On main's body: the segment direction through the file's
// avoidance_normalize2d 712 (+0x1: the frame changes); the node walk's index as short 694; `ignored` as short 706 (2976 B);
// the copy-out loop's index as long 706 (2963 B); the inserted count as long 728 (2960 B). Body unchanged.
// M3 lane 7 r210 (h2m fast with 0x270930 and 0x2c4030, both MATCH each run; control 675): the radius test written
// `radius < state->source.radius` 675 (same code); the source radius read once into a const local for the test and the
// assignment 754; flags left undefined at its declaration and zeroed in a `!actor` arm 759; the step's input pointer
// formed ahead of the output-count test 685; the object-index clear moved ahead of the actor block 761. Body unchanged.
// M3 lane 4 r253 (h2m fast with 0x270930 and 0x2c4030, both MATCH each run; control 675; aligned = difflib count of
// unmatched instructions with addresses, registers and stack offsets masked [and mnemonic only], control 273 [199]):
// a short index in the first centre-transform loop only 717 (2966 B) [267, 214]; in the blocking loop only 714 (first
// difference +0x1) [276, 198]; the failure flag loop on a short index with the flag pointer tested per obstacle under
// `step == count - 1` 694 [273, 199]; the inserted count and truncation flag declared ahead of the value28 test (retail
// zeroes both there) 710 (2976 B) [257, 197]; `maximum_height` declared ahead of `flags` (retail's store order) 676
// [273, 199]. Reading: retail's result is a byte set to 1 at entry and read only at the two kept exits (the failure exit
// returns a literal false with its own epilogue), and the centre-transform loops count a short against the list's short
// count. Body unchanged.
// M3 lane 5 r240 (H2M_FAST with 0x270930 and 0x2c4030, both MATCH each run; control 675): lane 13 r121's 0x2c0d60 order
// (previous direction as the ninth parameter; definition, four declarations, three calls) re-measured 661, with 0x2c0d60
// 925 -> 933 and 0x29a190/0x29cbb0/0x2c2060 unchanged (not kept: the callee rises). On main's body: the segment direction
// as a `vector2f` through include/unknown_11cc90.h's normalize2d_fast 713 (first difference +0x1); the object-index pass
// testing `ignored != NONE` before the blocking count 695; the node walk as a `for` with the parent step inside 675 (same
// code); `flags` as a byte local (no cast at the call) 774 (2960 B); the previous direction's pointer set in the actor
// test and passed as a named pointer 725 (2976 B). Body unchanged.
// M3 lane 4 r258 (H2M_FAST with 0x270930/0x2c4030 MATCH and 0x2c0d60/0x29a190/0x29cbb0 listed, without which 0x2c0d60
// builds differently in the reduced image; control 675, aligned 418): `result` as a byte 768 (2958 B), as a char 768; the
// pathfinding pointer declared after `final_complete` 674 (one count, not kept); after `result` 675, `flags` as a dword
// 675 (same code each). Reading: retail's result byte is stored once (1) and read at two exits, so it is not folded
// because the failure exit's `result = false` is split off into its own literal-false exit; at entry retail colours the
// pathfinding pointer (EBX, then stored) and the flag pointer (EDI), where this build leaves the pointer uncoloured
// (its weighted cost is not above zero) and gives EBX the constant 1 and EDI NONE.
// M3 lane 13 r154 (H2M_FAST with 0x270930, 0x2c4030, 0x2c0d60, 0x29a190 and 0x29cbb0; control 675). Aimed at the entry's
// constant candidates (ours gives EBX the result's 1 and EDI NONE, retail the pathfinding pointer and the flag pointer):
// the failure exit as `return false;` in place of `result = false; goto done;` 776 (2986 B, first difference +0x1,
// aligned 1071), that with `bool result` 776, that with no result variable (`done: return true;`) 776; the actor's
// 0x26c and 0x86 reads through `((s_actor_view *)actor)->` 675 (same code); the actor as an `s_actor_view *` from
// actor_get with those fields 676. Body unchanged.
// M3 lane 12 r188 (h2m fast with 0x270930, 0x2c4030, 0x2c0d60, 0x29a190 and 0x29cbb0; control 675, aligned 418). Tracer
// ledger: the pathfinding pointer is live but unread over 132 blocks (priority -672, only four reading blocks: entry,
// both searches and the trace call), so it is never coloured here, where retail gives it EBX at entry and then stores
// it; the NONE constant ranks -783 in its first pass and takes EDI later at 60. Forms: the actor table bound as a
// `byte *const &` to the clump data (retail loads the table first) 675 (same code); the pathfinding pointer declared
// ahead of `result` 675 (same code); `result` assigned true just ahead of the step loop 757; the radius lines ahead
// of the pathfinding pointer 674 (one count, a declaration move, not kept); the radius read first and raised to 0.2
// (re-measure of round 108's form) 754. Body unchanged.
// M3 lane GB r3 (36 fast trials with 0x270930/0x29a190/0x2c3900/0x2c4030 MATCH and 0x2c0d60 925 / 0x29cbb0 378 unchanged; control 675 [al 358, mask 274]): on main's body separate `long goal_node = input->node_index` + `previous_node = goal_node` + `dest` copy-back 738 (2974 B, mask 252), `vector3f delta` + `vector2d_from_points2d` + `avoidance_normalize2d` + `delta.k = 0.0f` + `if (distance > 0.0f)` 720 (0x1f90), file-local `byte value04` in `s_avoidance_search`/`0x2c3900`/`0x2c4030` 729 (2960 B), `vector3d_from_points3d` 675, separated `dest = &out[*out_count]; *dest = *input; (*out_count)++;` + single `if (i == 0)` 768 (2958 B), plus early `node_index = node->parent` 744 (2986 B), plus retry `(flag3_count > 0 && result != NONE) || flag0_count > 0` 767. Rebuilt retail-aligned 3-sibling `input->type == NONE` shape (without touching 0x2c0d60 or 0x2c0d00): adding separate `goal_node` (recovers retail's `value28` tail-merge `mov ecx,[esp+0x18]; jmp store`), early `node_index = node->parent` after `position.y` (matches 28/30 node-walk lines), `short output_count` (matches 28/28 copy-out lines byte-for-byte), separated `dest` copy-back (matches passthrough 100%), single `if (i == 0)`, `obstacles`/`search` before `last`, `if (distance > 0.0f)` and `avoidance_normalize2d` reaches 847 (3050 B, 0x1f8c, al 186, mask 71) with `obstacle_list_add` on state point and 814 (3021 B, 0x1f88, al 185, mask 69; `actor_data` local 828 al 182 mask 69) with pre-loaded state-point radius/object (saved in `build/gb3/2c41b0-b3-shape.cpp`); remaining 69 masked diffs are prologue `xor ebp, ebp` (18), 0x2c0d60's 9th param (12), 0x2c0d00's volatile spill (21), `avoidance_normalize2d` `fst`/mul order (4), and loop-tail epilogue duplication (8). Body unchanged.
// M3 lane 7 r234 (fast screen with 0x270930/0x2c4030 MATCH and 0x2c0d60, 0x29a190, 0x29cbb0 listed; control 675).
// A forced-ranking search over twelve single decisions found none below 675 (the entry piece of the obstacle-entry
// pointer to EDX 743, the inserted count to EBX 737). Forms: the radius read from the source first and raised to
// 0.2f (`real radius = state->source.radius; if (radius < 0.2f) radius = 0.2f;`) 754; `radius` renamed
// `search_radius` 675 and `actor` renamed `actor_data` 675 (same code: names do not move these homes); the two
// in-loop cache reads into their own block locals 675 (same code); the input pointer formed ahead of the out-count
// test 685.
// M3 lane 3 r317 (H2M_FAST with 0x270930, MATCH each time; control 675, difflib-aligned exact/register-masked 601/468).
// The 0x40 flag's three-part test is the existing slot_type_enabled(9): calling it 777 (2944 B: our link keeps it out
// of line here, `mov ecx, 9; call`, where retail expands it). Rebuilt round 129's closest shape (bool result, the
// retry search assigning `found`, one `if (!found)` block with retail's short flag loop testing `flag` per obstacle,
// short ignored and short retry and ignored loop indices) 739 at 2986 B (aligned 570/380); with slot_type_enabled(9)
// 770, with that and a short frame 778; the enabled bit as `(bool)((g_557c40[0] >> 9) & 1)` on it 734 (retail's
// `shr; test al, 1`, aligned 571/378), with a short frame 744. From there retail sets the two block pointers and the
// last-step flag in another order at the loop head (search, last test, obstacles; `ignored` stored after the
// out-count compare) and keeps the step counter in ECX with a dword home, where ours holds a zero in EDI.
// M3 lane 8 r246 (fast screen with 0x270930 and 0x2c4030, both MATCH each run; control 675): the search node's
// position copied into the previous point's first two members as one point2f 722 (2960 B); the same copy for the
// inserted step's point 675; the failure exit's flag test written pointer first 675; both obstacle transform loops
// through an element pointer 675 (the same code each); the retry flag raised by a guarded `if` in place of the `||`
// assignment 727 (2960 B). Body unchanged.
// Capturing the first unchecked index at step entry with an index, cursor, or cursor and
// predecessor gives 737/773/771. Capturing it in the ordinary-step branch gives 750/739/731.
// Carrying the first unchecked pointer between steps gives 687, or 734 with a predecessor.
// The original short index with both endpoints read through the current record gives 675.
// Selecting start and sector together gives 707, or 770 with ordinary-step index capture.
// M3 lane 12 r209 (H2M_FAST with 0x270930 and 0x2c4030, both MATCH each run; control 675, aligned 418, masked 313): the
// step loop's four work aggregates (both obstacle lists, the search, the inserted steps) declared at function scope 675;
// `blocking` declared ahead of the local obstacle list 675; the inserted steps declared first 675; the actor flags
// built with `|=` (1, 2, 4, 8) 675 (the same code each); the pathfinding pointer read just ahead of the step loop 710
// (first difference +0xa); `bool result` re-measured 754 (retail's byte store of 1 at entry and NONE in EBX, but the
// state pointer then takes ESI and object_index EDX, where retail keeps the state in EDX and object_index in ESI).
// M3 lane 12 r211 (H2M_FAST with 0x270930, 0x2c4030 and 0x29a190 MATCH, 0x2c0d60 and 0x29cbb0 listed; control 675):
// the radius as one conditional initialiser 708 (first difference +0x11); the maximum height set by a conditional
// expression 675 and the cache clear as nested tests 675 (same code each); the 20.0 height set in the later actor
// block's NONE test 750; `final_complete` read just ahead of the step loop 704. Body unchanged.
// M3 lane 14 r181 (fast screen with 0x270930 and 0x2c4030 MATCH, 0x2c0d60 718 and 0x29cbb0 378 unchanged each run; control
// 675, aligned 601): `bool result` re-measured 754 (EBX then takes NONE as retail, the result byte lands at +0x12 for
// retail's +0x13, the state pointer takes ESI where retail keeps it in EDX); `last` written `final_complete && step ==
// count - 1` 762 (2948 B); the actor pointer declared first 757 (2995 B); the search and obstacle pointers formed ahead of
// `last` (retail forms both before it) 675 (aligned 598); `ignored` declared after the out-count test (retail stores its
// NONE there) 675 (same code). Reading of retail's exits: the out-count and truncation exits clear `*complete` and return
// the result byte from its home, the failure exit returns a literal false after the flag loop. Body unchanged.
// M3 lane 5 r273 (fast screen with 0x270930 and 0x2c4030, both MATCH each run; control 675). The two five-store list
// resets through one shared inline list-clear helper (the same reset appears in 0x29cbb0 and 0x29a190) 675 (same
// code); the two obstacle-centre transform loops through one inline per-list helper 1099 (2632 B), with the clear
// helper as well 1099; `bool result` declared after the pathfinding pointer 754 (as declared first); the failure exit
// as `return false;` with the long result 776 and with a bool result 776 (first difference +0x1). Body unchanged.
// M3 lane 4 r292 (fast screen with 0x270930 and 0x2c4030, both MATCH each run; control 675). A forced-ranking search over
// single allocator decisions (ten register moves differ in the head) found nothing below 673. Constant-initialiser
// placements following retail's entry store order: the actor NULL right after the result 757 (2995 B); the maximum
// height right after the completion byte 676; the height, flags and actor declarations reversed 675 (same code); the
// radius ahead of the pathfinding pointer with the height after the completion byte 675; the actor NULL after the
// result with the radius ahead of the pathfinding pointer 762 (2995 B). Body unchanged.
// M3 lane 1 r199 (H2M_FAST with 0x270930 and 0x2c4030, both MATCH each run; control 675): `bool result` re-measured
// 754, renamed `success` 754 and `valid` 754 (same code: the name does not move the byte's home in this 0x1f88 frame);
// `final_complete` declared const 675; the previous node and point declared at the top ahead of the result 675 (same
// code each). Body unchanged.
// M3 lane 3 r347 (H2M_FAST with 0x270930 and 0x2c4030, both MATCH each run; control 675, difflib-aligned exact/masked
// 418/276). Reading: retail's [esp+0x68] is first_output (zeroed at entry from the actor's EAX zero, word-stored at each
// step's end) and the pathfinding pointer's EBX at entry is only the load-to-store scratch, taken because EAX already
// holds that zero. Forms: the step loop under a repeated `if (count > 0)` 731 (2992 B, masked 273); the entry cache
// read into its own local and the in-loop cache as a block local (no reused variable) 675 (same code); the source
// radius named first and compared with the 0.2f radius 754 (aligned 419); that with `bool result` 774 (masked 270);
// the output count through a `short &` bound to the out parameter at every use 675 (same code); `bool result`
// re-measured 754 (aligned 428, masked 270). Body unchanged.
// M3 lane 8 r272 (H2M_FAST with 0x270930 and 0x2c4030, both MATCH each run; control 675). Reading of retail's result:
// its byte home (+0x13) is stored once (1, at entry) and read at the out-count and truncation exits, while the failure
// exit returns a literal false; ours keeps a register 1 (EBX) and a dword home. Forms: the actor through the existing
// actor_get view (its 0x26c, 0x86 and 0x290 members) 675 (same code); `flags` typed dword 675 (same code); `bool
// result` re-measured 754, with the actor view as well 754 (the state pointer's head web then spans 19 references and
// ranks 118 for ESI); `last` typed bool 736 (2959 B); the search pointer declared ahead of `last` and the obstacle
// pointer after it (retail's loop-head order) 675 (same code). Body unchanged.
// M3 lane 4 r305 (fast screen with 0x270930, 0x2c4030 and 0x2c3900, MATCH each run unless said; control 675). Lane 6
// r204's structural form rebuilt on this file only (the 0x2c0d60 parameter move left out: that file is on this round's
// avoid list): 794 (3018 B, first +0xa, 784 instructions against retail's 775). On it: the actor through the pool
// data written out 795; first_output zeroed ahead of the step loop 795; the actor NULL after the completion byte 798;
// the radius as an if 797 (3034 B); a long result 754 (3000 B, first +0x1: the actor then takes EAX but the state
// takes ECX); an 8-bit integer return type on the definition and its one declaration 794 (same code here, and the
// caller 0x270930 loses its match, 173), with a byte result as well 794. Reading of the prologue on that form: the
// result byte's entry-to-return range (the zero-trip path) asks for EAX, and every candidate that overlaps it is
// charged one point for EAX, so the actor pointer takes ECX, the actor index EDX and the state EBX with NONE left to
// EAX. A forced-ranking search confirms it: the one decision actor-to-EAX gives retail's head through +0x36 (state
// EDX, actor index ECX, NONE and the two entry loads through EBX), and so does a result byte that is no register
// candidate at all (a volatile diagnostic, 811 at 3025 B, first +0x36). What is left in the head there is a cached
// zero in EBP (two entry stores, the pointer tests and the word clear use it), where retail stores the two zeros from
// the actor's EAX, tests each register against itself and so has EBP free for the pool data. Nothing kept: every
// form is on a match-only base. Body unchanged.
// The pathfinding pointer and success byte still have different homes at entry. Bounding
// parent collection gives 742, bounding reverse output 704, and bounding both 766.
// Popping a pending record pointer gives 733, consuming the staged count 742, and
// exiting immediately on full output 764. Copying the suffix that fits gives 771,
// and publishing a local count after bounded replay gives 724. A three-way loop result
// gives 771, and clearing completion for the first unfinished input step gives 758.
// M3 lane 13 r195 (fast screen with 0x270930, 0x2c4030 and 0x2c3900, all MATCH each run; control 675, aligned 601).
// Lane 4 r305's structural form rebuilt on today's file (the search's value04 is a bool now): 806 (3018 B, first
// +0xa, 786 instructions against retail's 775, aligned 344, 161 with registers and offsets masked); its no-register
// result diagnostic re-measured 811 (3025 B, first +0x36, aligned 307; a volatile, never kept). Reading: retail's
// three returns are the out-count exit (`*complete = false`, then the result byte read from its home, in its own
// epilogue copy), the failure exit (`xor al, al`) and the shared exit; the result byte's address is never taken (no
// lea of its home anywhere), so it is an ordinary local that the allocator left in memory. Head forms on the
// structural form: the actor pointer declared ahead of the result 806 (aligned 345); the result declared last of the
// entry defaults 803 (aligned 348; its store then leaves the entry block, which retail's does not); the linked-index
// test through the actor pointer just formed 807 (aligned 341); that test ahead of the pointer's assignment 806; the
// pathfinding pointer read after the radius 805; that with the result last 805; the test first with the result last
// 804. In every one the actor pointer still takes ECX with the state in EBX and a cached zero in EBP, where retail
// has the actor in EAX (its zero also stores first_output and flags), the state in EDX and the pool data in EBP. None
// is a gain on this body (675), and the structural form still needs 0x2c0d60's parameter order, whose file is on
// this round's avoid list: BLOCKED-BY 0x2c0d60. Body unchanged.
// M3 lane 4 r308 (H2M_FAST with 0x270930, MATCH each run; control 675): first_output zeroed at the top 730, zeroed
// after flags 700 (as r133) and that with `bool result` 773 (as r133); first_output as an unsigned short 675 (same
// code); the entry clears reordered, the flag clear first 674 and the cache reset after the flag clear 673 - both
// are statement orders worth one or two counts, the first difference stays at +0x14 and our EBX still takes the
// result's 1 where retail's takes NONE, so neither is kept. Body unchanged; still BLOCKED-BY 0x2c0d60.
// M3 lane 12 r231 (H2M_FAST with 0x270930, 0x2c4030, 0x2c3900 and 0x29a190 MATCH each run, 0x2c0d60 and 0x29cbb0
// listed; control 675, 0x2c0d60 718, 0x29cbb0 378). 0x2c0d60 is this machine's now, so its parameter order was tried
// as a consistent reorder (definition, four declarations, three calls): the previous-direction pointer as the ninth
// parameter (after `direction`) 661, with retail's call setup instruction for instruction (the ECX ternary right after
// the last two pushes) and 0x29a190 still matched, but 0x2c0d60 718 -> 764 (3733 B): its entry dot turns retail's,
// while the marker, vehicle, object and difference dots against `direction` flip their product order; as the eighth
// parameter (ahead of `direction`) 667 with 0x2c0d60 720 (the entry dot's i product flips as well); the ninth with an
// unread leading parameter (diagnostic) 661 / 765; the ninth with those dots' helper arguments swapped 661 / 764 (the
// same code: argument order is inert); the ninth with the flag clear ahead of the cache reset 659 / 764. Not kept: the
// ninth position is retail's, but 0x2c0d60 then needs its dots re-fitted (a combination screen of its product orders
// on that order) before the pair is a gain. Body unchanged; still BLOCKED-BY 0x2c0d60.
// M3 lane 13 r198 (fast screen with 0x270930, 0x2c4030, 0x2c3900 and 0x29a190 MATCH unless said, 0x2c0d60 718 and
// 0x29cbb0 378 listed and unchanged; control 675, 360 aligned rows). Lane 4 r305's structural form re-measured on
// today's file: 806 (3018 B, 215 aligned rows by this round's count). On it: the search's flag as a byte parameter 794
// (208 aligned rows; retail's zero-extended push at both searches, but matched 0x2c4030 then reads 108: the search
// record's field is a bool now, so its store normalises the byte); that with the state-point add through the existing
// obstacle_list_add 811 (3022 B, 170 aligned rows, first +0x1); with each transform loop reading the centre's x through
// the index ahead of its element pointer 802 (213 aligned rows); all three 835 (3038 B, 180 aligned rows); the byte
// parameter alone on this body 729 (2960 B, 0x2c4030 108). None is below 675, and the byte parameter is out while the
// record's field stays a bool. The parameter order of 0x2c0d60 was not tried again: it is held for a byte match only.
// Body unchanged; still BLOCKED-BY 0x2c0d60.
// M3 lane 1 r212 (H2M_FAST with 0x270930, 0x2c4030 and 0x2c3900, all MATCH each run; control 675, masked aligned 468).
// Lane 4 r305's structural form rebuilt with the search flag a bool and 0x2c0d60's order as on main: 806 (3018 B,
// masked aligned 129). New on it: the inserted steps appended through `*out_count` with no local output count 659
// (2970 B, first +0x2c, masked 128: the head is then retail's through +0x29 but for the count loaded into BP and the
// zeros of flags and first_output stored from EBX before NONE, where retail stores both from EAX after the height);
// on that, the actor read once from the pool (no second getter read) 659 (masked 129, kept in the lead). Ablations
// of the 659 form back to main's spellings: `long result` 737; the actor declared after the previous point 726;
// first_output declared after the actor block 714; flags declared ahead of the height 659 (kept in the lead); the
// radius as an assignment and an if 715; the enable bit as main's shift 669; `last` a byte 666; `last` first in the
// loop body 746; `ignored` long 679. So the 659 needs three moved declarations (the actor and first_output earlier,
// `last` after the step's aggregates) and is a match-only lead, held as a patch. Body unchanged.
// M3 lane GA r78 (40 fast trials; 0x270930/0x2c4030/0x2c3900/0x29a190 MATCH throughout and 0x2c0d60/0x29cbb0 listed in
// batches 2-3 with zero caveats on 0x2c41b0; control 675, aligned 522, masked 467). On main's 675 body: failure flag
// test moved inside the obstacle loop 675, `(bool)((g_557c40[0] >> 9) & 1)` 702, all five obstacle loop counters short
// 738 (+0x1), three-sibling `input->type == NONE` alone 749 (2972 B), `word entry_flags` before the type chain 675,
// `long first_output` 676, `short *type_out` 675, `dot_product2d` in sqrt 675, direct `*out_count >= 4` return with
// `truncated` break 680 (2992 B), `long step` 775 (2947 B), combined non-order set 746, `bool result` with
// `step < count && result` and break exits 754, `bool result` with `return result` at out-count and failure exits 776
// (fr 0x1f84), `vector3f delta` + `avoidance_normalize2d` + `delta.k = 0.0f` + single `if (i == 0)` 703 (fr 0x1f90).
// On the three-sibling structural shape without local output_count (lane 1 r212's 659 lead, rebuilt here at 671 / fr
// 0x1f8c with separate `goal_node`): `return result` at `*out_count >= 4` with `result = false; break;` and `truncated`
// break 650 (exact 2986/2986 B, fr 0x1f88, +0x2c, 774/775 insns, aligned 223, masked 118); `return result` at both
// out-count and failure 656 (2970 B, fr 0x1f88); reusing `previous_node = input->node_index` as the goal node 650
// (2970 B, fr 0x1f88, +0x2c, exact 775/775 insns, aligned 229, masked 118); on that 650: `maximum_height`,
// `first_output`, `flags` declaration order 650, with `actor_get` 650, with `long first_output` 650, explicit
// `previous_node` in `value28` arm 653, combined with break exits 676 (fr 0x1f8c), local `output_count` 810 (3021 B),
// without `goal` pointer 694 (2938 B), `actors` pool base + `offset` local 747 (drops `mov bp, count` at +0x2c and
// restores retail's height/first_output/flags store order, but rotates state/actor_index), `obstacle_list_add` on state
// point 674 (fr 0x1f90). Other variants on the 671 shape: `step < count && result` 671, without `goal` pointer 678,
// y-first inline normalize2d 694, `while (step < count)` 671, `do/while` step loop 659 (fr 0x1f88). Restoring main's
// declaration order (`actor`, `first_output`, `last`) on the 650 forms raises them to 731/728 (and 778 on 671), so the
// 650 forms remain match-only leads (held as patches); still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged.
// M3 lane GD r15 (41 fast trials across 3 batches; 0x270930/0x29a190/0x2c0d00/0x2c3900/0x2c4030 MATCH throughout,
// 0x2c0d60 718 and 0x29cbb0 378 unchanged; control 675 [2986 B, fr 0x1f88, al 522, mk 467]). On main's body: two-arm
// retry 791 (fr 0x1f90), with dest copy-back 788 (fr 0x1f8c), short frame + vector3d_from_points3d 704, scoped local
// output_count 714 (fr 0x1f8c), actors data pointer 675, scoped frame in first branch 675. On the 3-sibling
// match-only decl order: baseline rebuild 734 (fr 0x1f88, +0x2c), actors data pointer 734, last_step local 764,
// scoped output_count with return result at truncated 772 (fr 0x1f84) / with short obs+early parent+avoidance_normalize2d
// 670 (al 274, mk 188) and all retail body pieces 795 (fr 0x1f88, +0x36, al 237, mk 187: scoped output_count drops
// `mov bp, count` matching prologue lines 1-12 byte-for-byte, but free EBP becomes a zero register `xor ebp, ebp` in
// the prologue even with `actors + offset` 820 / break exits 825 / return false 788 / scoped output_count + break 791);
// scoping `frame` inside the first branch + `input->point.output_index` in the node-walk loop on the 670 form 643
// (2986 B, fr 0x1f8c). Applying the clean retail structural pieces directly on main's own declaration order (zero moved
// declarations, zero statement reorders: `bool result`, `bool last`, `short ignored`, three-sibling `input->type == NONE`
// eliminating the duplicated passthrough copy, `return result` at `*out_count >= 4` and `break` at `truncated`/`!found`
// removing `goto done`, `goal`/`goal_node`, scoped `short frame`, `short` obstacle/node counters with clean `entry`
// pointer, `dest` post-increment copy-back, single `if (i == 0)`, `vector3f delta` + `vector2d_from_points2d` +
// `avoidance_normalize2d` + `delta.k = 0.0f`, `(bool)((g_557c40[9 >> 5] >> (9 & 31)) & 1)`) drops 675 -> 625 (exact
// 2986/2986 B, fr 0x1f88, +0xa, al 383, mk 243; clean ablations: `((g_557c40[0] >> 9) & 1) != 0` 635, plain obs
// indexing 720, no `dest` 683, `point2f delta` 721, `long` loops 725, `long result` 718, ternary radius 773, all breaks
// 696, no `goal` pointer 735). Kept 625 body (plain-confirmed); still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 8 r285 (fast screen with 0x2c0d00, 0x270930 and 0x2c4030 MATCH and 0x2c0d60 718, each run; control 625).
// Retail expands 0x2c0d00 here with no radius spill and gives each byte local (result, truncated, final_complete) its
// own 4-byte cell (+0x13, +0x23, +0x2b); main's 0x2c0d00 reads the radius and y through volatile locals, and that spill
// slot fills this frame to 0x1f88 by accident. Forms: 0x2c0d00 with no volatile (radius plain, y through a plain local,
// x by memcpy; 0x2c0d00 MATCH) 747 (2946 B, frame 0x1f84); that with the state-point add through 0x2c0d00 747; that with
// the ignored-group add from a record copy of the element 762 (3029 B); 0x2c0d00 as `real y = center->y;` and plain x/y/
// radius stores (no memcpy, no volatile; 0x2c0d00 MATCH, held as a patch) with the second form's call 741 (2961 B, frame
// 0x1f84); the copy-out through a local output count on main's 0x2c0d00 797 (3029 B, frame 0x1f88; retail's three byte
// cells appear); both 782 (3009 B). Screened: 0x2c0d00 with plain stores, aggregate, y first or a whole memcpy 18 each
// (the radius then travels in XMM0 with `ret 4`). Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// w5e r1328 (fast with 0x270930/0x2c4030/0x2c3900 MATCH each run; control 625). Every form the note records below 625
// is a held, match-only or blocked form (659 and 650 need moved declarations, 661 and 643 need 0x2c0d60's order), so
// none was rebuilt. Plain forms measured on this body: the pathfinding read after the radius 626; `ignored` declared
// after the out-count test 626; the start node assigned before the start pointer 701; the ignored-group loop as `if
// (group == ignored) add` with no `continue` 625 (same code); the failure exit as `return false;` 750 (2970 B); the
// state point's object and radius read into locals ahead of the count test (retail's load order at 0x2c467e-0x2c468a)
// 683. Reading: the prologue is the first drift (retail loads the source radius before 0.2f, keeps the count off BP),
// so the stack-slot layout (`flags` 0x10 vs 0x14, result 0x17 vs 0x13) shifts most later rows; retail also reloads the
// result byte at the out-count exit where ours folds it to `mov al, 1`. Body unchanged.
// M3 lane 3 r361 (reduced-image screen with 0x2c0d00, 0x270930, 0x2c4030 and 0x2c3900 MATCH and 0x2c0d60 718, each
// run; control 625, aligned 393). Retail's entry zeroes three cells off one cleared register (the actor pointer, the
// flags and the first-output index, a word cell written again after each step) and stores the radius once, after the
// larger value is chosen. Entry forms on the kept body: first_output declared with its zero right after the flags
// 740; after the maximum height 740; the source radius read into a local ahead of the 0.2f default 746; the radius as
// one ternary re-measured 773 (2961 B, aligned 378); first_output declared ahead of the flags with the source radius
// local 719. None lowers the count. Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane GB r83 (19 compiled fast trials with 0x2c0d00, 0x270930, 0x2c4030, 0x2c3900, 0x2c3550, 0x2c35c0 and 0x2c3680
// MATCH unless noted, 0x2c0d60 718; control 625 at 2986/2986 B, +0xa; body unchanged): `step < count && result`, scoped
// `cache`, `vector3d_from_points3d` for `direction`, and `word f = entry->flags` in type chain 625 each; `if (found) ...
// else` 627; `delta.k = 0.0f` before `avoidance_normalize2d` 634; `if (step == count - 1 && flag)` 641 (2975 B);
// `__thiscall` `s_avoidance_search::search` 649 (0x2c4030 5); `y`-first `avoidance_normalize2d` 677 (0x2c3680 144);
// `return result` at `truncated` 704, at `!found` 750 (2970 B), at both 750, with local `output_count` 809 (3020 B);
// hoisted `out_frame` in node walk 712; `if (avoid)` first in retry 713; `final_complete && step == count - 1` 743;
// `obstacle_list_add` for state point 745 (3009 B); `radius = state->source.radius; if (radius < 0.2f)` 746; out-of-line
// `normalize2d` 762 (2929 B). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 2 r206 (H2M_FAST with 0x270930, 0x2c4030, 0x2c3900, 0x2c3550, 0x2c35c0 and 0x2c3680, MATCH each run;
// control 625, aligned 393, masked 182). Allocator reading: our late colouring passes give the entry pieces of `state`,
// `count`, `flag` and `object_index` registers at negative priorities (-24, -61, -13, -2); retail leaves `count` and
// `state` in their parameter homes (re-read 16 times) and keeps the object index in ESI and the flag in EDI. Forms: the
// path data pointer read after the radius clamp 626; the object-index clear moved to the top 722; the actor block after
// the three entry clears 755; the flag clear ahead of the object-index clear 626; the last-step flag after `ignored`,
// ahead of the out-count test 623 (aligned 379, masked 179); that flag between the step's two pointers and `ignored`
// 625. Still BLOCKED-BY 0x2c0d60. Body unchanged.
// M3 lane GB r86 (23 compiled untried fast trials across 2 batches with 0x270930, 0x29a190, 0x2c0d00, 0x2c3550,
// 0x2c35c0, 0x2c3680, 0x2c3900 and 0x2c4030 MATCH and 0x2c0d60 718 throughout; control 625 at 2986/2986 B, +0xa;
// body unchanged): `planar_normalize` (`point2f_normalize.h`), early `node_index = node->parent`, `truncated` before
// `inserted_count` / after `search->value28`, reversed `*out_count < 4` copy-out, `flags |=` (1/2/4/8), nested
// `if (cache)`, `blocking` before `local_obstacles`, inline `obstacle_list_reset`, and inverted `out[i].type == NONE`
// trace body all 625 (2986 B); double `g_4f55f0->data` actor lookup 627, `actors` data + `offset` 628, transform `x`
// ahead of `entry` 628, failure `flag` ahead of bit test 630; explicit `delta.i/j` + `planar_normalize` 683, `last`
// after `*out_count >= 4` 685, combined `planar_normalize` + early `parent` + transform `x` + `actors` offset 688,
// `vector2f_normalize.h` `planar_normalize` / `normalize2d_fast` 689 each, `while (node_index != 0 && inserted_count
// < 64)` 709, `long node_index` + early `parent` 711, `previous_node` as `goal_node` 718, passthrough `&out[(*out_count)++]`
// 738 (3013 B). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged.
// M3 lane GD r28 (69 compiled untried fast trials across 5 batches; all 10 matched peers 0x270930/0x29a190/0x2c0d00/
// 0x2c3550/0x2c35c0/0x2c3680/0x2c3900/0x2c3cc0/0x2c3d40/0x2c4030 MATCH and 0x2c0d60 718 throughout; control 625 at
// 2986/2986 B, fr 0x1f88, +0xa, al 328, mk 178; body unchanged). On main's 625 declaration order: `for (short node_index
// = search->value1e; node_index != 0; )` with early `node_index = node->parent` 625 (exact 2986 B, fr 0x1f88, al 295,
// mk 163; matches all 31 node-walk insns verbatim); existing `avoidance_length2d` + `planar_scale` 665 (2986 B, al 310,
// mk 173, matches all 34 trace-normalize insns verbatim and drops the loop-2 pad); `dot_product2d_stepwise` +
// `planar_scale` 670; file-local `byte value04` in `s_avoidance_search`/0x2c3900/0x2c4030 713 (2986 B, al 318, mk 167,
// drops all 3 `test/setne`s with 0x2c3900/0x2c4030 still MATCH); single-exit `goto done` 696 (2970 B, fr 0x1f8c, al 317,
// mk 167, recovers all 3 retail epilogues); single-store `if/else` `radius` 773 (2961 B, mk 162); `short last_step =
// count - 1` 646; `slot_type_enabled(9)` 787 (2945 B); renamed transform `point3f`s, `radius > 0.2f` literal,
// `s_actor_view`/`actor_get`, `while (step < count)`, `real_point3d_set` all 625 (same code); on the `for` node walk:
// `out_step` ptr, `*(point2f *)&entry->point.point`, `real_point3d_set`, `vector3d_from_points3d`, `actor_get`,
// `found = true` retry, `while (--i >= 0)` copy-out, `input` ref all 625 (al 295, mk 163), `*(point2f *)&previous_point`
// 714, `last` ternary 653, `last` after `ignored` 623 (al 276, mk 160); non-order combos of `avoidance_length2d`+`planar_scale`,
// `byte value04`, `for` node walk, `goto done`, `radius` if/else and local `output_count` score 659..804 (al 225..291,
// mk 118..163). Match-only leads (held as patches, NOT kept: require the 3 retail entry declaration moves `actor`,
// `first_output` and `last`): `byte value04` + `for` node walk + ternary `radius` + retail entry order hits 584 (exact
// 2986/2986 B, fr 0x1f88, +0x2c, al 219, mk 113; ablations: no `actor` move 728, no `first_output` move 632, no `last`
// move 654, no decl moves 753, no `byte value04` 650, no `for` node walk 662, no ternary `radius` 633, + `goto done` 625
// at 2970 B mk 101); adding local `output_count` + `planar_normalize` + `obstacle_list_add` at state-point drops `xor esi,
// esi`, hits al 115 / mk 93 (829 at 3041 B, fr 0x1f8c, 660+ exact insns; + `goto done` mk 91; restored diagnostic with
// hack-free 0x2c0d00 MATCH hits 780 at 2993 B, fr 0x1f84, al 126, mk 86; + `avoidance_length2d`+`planar_scale`+`goto done`
// 780, fr 0x1f80, mk 85, showing `final_complete`/`truncated` still pack into one dword and 0x2c0d00's ignored loop still
// copies center via `edx` instead of `xmm0/1/2`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 8 r289 (fast screens with 0x270930, 0x2c4030, 0x2c3900 and 0x2c0d00 MATCH, 0x2c0d60 718; control 625): the count's
// or the source's address taken at the top as a diagnostic (to leave them in their homes as retail) 625 each and both
// 625 (same code: an address that does not escape is propagated); the failure scan's test with the output flag first
// 630; the entry clear as `flag != NULL` 625 and the completion copy `bool const` 625 (same code). Body unchanged.
// M3 lane GD r30 (18 untried fast trials across 2 batches with 0x2c3550, 0x2c35c0, 0x2c3680, 0x2c3900, 0x2c3cc0,
// 0x2c3d40, 0x2c4030, 0x270930 and 0x2c0d00 MATCH and 0x2c0d60 718 throughout; control 625 at 2986/2986 B, fr 0x1f88,
// +0xa, al 383, mk 245; body unchanged): reversed `radius < state->source.radius`, typed `s_avoidance_cache` struct,
// `current = &out[i]` / `current[-1]` trace, nested trace guard, named `short hit = trace.obstacle`, `search` before
// `obstacles`, typed `s_path_extra_obstacle` view, no-cache in entry only, and `__forceinline` obstacle reset all 625
// (same code; `current` trace al 382); `while` node walk with early `node_index = node->parent` (alone or with `search`
// before `obstacles`) 625 (al 344, mk 228); `input[-1]` in retry 626; no `cache` local across all 3 sites 663 (al 295,
// mk 214, +5 insns from reloads); `result` declared before step loop 659; `ignored` assigned before retry loop 707;
// ternary `actor`/`maximum_height` init 768; `transform_obstacle_list` inline helper 1094 (2611 B, out of line) and
// `__forceinline` 845 (2851 B, fr 0x1f84). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane GA r93 (32 compiled untried fast trials across 4 batches; all 10 matched peers 0x270930/0x29a190/0x2c0d00/
// 0x2c3550/0x2c35c0/0x2c3680/0x2c3900/0x2c3cc0/0x2c3d40/0x2c4030 MATCH and 0x2c0d60 718 unless noted; control 625 at
// 2986/2986 B, fr 0x1f88, +0xa, al 391, mk 177; body unchanged). On HEAD (625 decl order): dropping `mask` local 625
// (same code), flat `if (!avoid && ...) else if (avoid && ...)` retry 625 (same code), `word entry_flags` in retry loop
// 625 (al 402), retry `if (step > 0)` before `ignored = search->result` 625 (al 398), dropping `goal_node` local 712 (fr
// 0x1f84), outer-scoped `bool truncated` + local `output_count` 797 (fr 0x1f88, al 360); with `for` node walk + early
// `parent` (`P3`): `prev = &out[i - 1]` 625 (al 366, mk 162), `short *type_out` + `word f` 625 (al 366, mk 162), `P2`
// (`byte value04`) + `P3` 712 (al 355, mk 150; `while (step < count)` 712, `actors + offset` 715, preloaded state-point
// radius/object 694 al 344 mk 138), `P2+P3+P4` (`goto done`) 718 (fr 0x1f8c, mk 140), + local `output_count` 815 (fr
// 0x1f88, al 322, mk 126), `P3` + state-point `obstacle_list_add` 742, `P3` + `avoidance_length2d`+`planar_scale` (`P1`)
// 685 (al 340, mk 157), full `P1..P6` on HEAD order 799 (fr 0x1f84, mk 119). With hack-free `0x2c0d00` (`real y =
// center->y;` + plain `x`/`y`/`radius` stores, no `volatile`/`memcpy`; `0x2c0d00` MATCH, `0x2c0d60` 718): alone on HEAD
// 747 (fr 0x1f84), + `P3` 744, `real x, y` + state-point add 741, `P2+P3+P4` + state-point add 686 (exact retail fr
// 0x1f88, al 317, mk 125; `y, x` same 686; `point2f_set` inside `0x2c0d00` breaks `0x2c0d00` 30 and `0x2c0d60` 726:
// 805/757/860). Key structural finding on the ignored-group loop (0x2c4a2d-0x2c4ac2): passing a scalar-copied `point2f
// center; center.x = entry->center.x; center.y = entry->center.y;` into hack-free `obstacle_list_add` eliminates the
// `edx` copy and matches all 36 ignored-group insns verbatim (`movzx edi`, `lea ecx, [ebp+0x14]`, `movss xmm0/1/2`, zero
// spill): on `P2+P3+P4` + state-point add 666 (fr 0x1f88, al 306, mk 124; aggregate `point2f center = entry->center;`
// spills 693 fr 0x1f90; `point2f_set` 680 fr 0x1f90; on HEAD 739/742), and on the retail-entry match-only lead hits 775
// (2991 B, fr 0x1f80, al 271, mk 79; `584`-subset 746, fr 0x1f84, mk 87). Still BLOCKED-BY 0x2c0d60 (callers 0x29a190/
// 0x29cbb0 owned by another lane) and 0x2c0d00. Body unchanged.
// M3 lane 5 r305 (fast screen with 0x270930, 0x2c4030, 0x2c3900 and 0x2c0d00, MATCH each run; control 625, aligned 326,
// masked 206). Reading of retail's three exits: the out-count exit reads the result byte from its home after the
// `*complete` store, the loop end and the truncation share that read, and the failure exit returns a literal zero;
// the byte is stored once (1, at entry). So the result is not a known constant at the out-count exit although no
// second store exists, where this build folds that exit to `mov al, 1` and leaves the failure exit as a store and a
// reload. Forms aimed at that: the step loop on `step < count && result` with the failure path as `result = false;
// continue;` 781 (3015 B, frame 0x1f90); on `result && step < count` 714 (2988 B: the latch then tests the byte, which
// retail's does not); each with the out-count exit as a `break` 781 / 717 (2986 B); the failure exit as `return
// false;` with `result = true;` restated at the top of each step 750 or in the pass-through arm 750 (2970 B: the
// restated store folds away and the byte with it); with `result = found;` after the searches 665 (2970 B), that with
// the kept `result = false; break;` 656 (2986 B, first difference +0x1). The frame's slot order (densest first) also
// differs: retail has the result byte below the flags and the truncation byte in a cell of its own between the
// search pointer and the input pointer (ours: the flags, then the truncation and result bytes in one cell). Body
// unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 12 r242 (fast screen with 0x270930, 0x2c4030, 0x2c3900, 0x2c0d00 and seven more neighbours MATCH and
// 0x2c0d60 718 each run; control 625 at 2986/2986 B, aligned 334, 247 with stack offsets masked, 129 with registers
// masked as well). Aim: retail's result byte, stored once and read from its home at the out-count and shared exits
// while the failure exit returns a literal zero. That is the shape of a local whose address-taken mark outlived the
// code that took the address (as recorded for the results of 0x26c590, 0x270d90 and 0x271630). Forms: the result's
// address passed to 0x2c4030 through a new parameter the callee never reads (the link drops it) with the failure exit
// as `return false;` 750 (2970 B, the same code as the plain `return false;`, 750: a dropped argument leaves no
// mark), with the kept `result = false; break;` 624; an address-taking call under a constant-false test (a
// diagnostic, never kept) with `return false;` 649 (2970 B, 774 instructions against 775), with the kept break 688
// (first +0x1); an empty inline helper given the address or a reference (plain, static, forced-inline, unnamed
// parameter): no effect each (same code as without it). On the entry-order lead rebuilt on today's file (actor and
// first_output moved to retail's entry order, `last` after the two pointers, the ternary radius, the search's byte
// passed as a bool, the node walk as a `for`; 666 at 2993 B without the mark): with the mark and `return false;`
// 643 at 2986/2986 B, 775 instructions against 775, first +0x2c (aligned 275, 175, 86). Retail's head then follows
// through the zero-trip test except that the count sits in BP from entry (retail reads it into AX at the loop
// head), the two zero stores come from a zero in EBX (retail: from the actor's EAX) and the pool data has no
// register (retail: EBP). With the walk's parent step after the y copy (retail's order) 599 (2970 B, 774
// instructions; aligned 253, 154, 79), the best form here; the parent step last 653, no `for` 653; plus a local
// output count in the copy-out loop 786 (3020 B); plus the pool data and the offset as locals 608 (first +0x1e);
// plus the count marked the same way 716 (first +0x1: the frame changes); without the ternary 648, without the
// bool argument 659; the mark with the entry order alone 702. On main's body the walk in retail's order 625 (same
// count, aligned 315), with `last` after the pointers as well 625 (aligned 303). Nothing kept: every form below 625
// needs the constant-false address taker and the declaration moves. Left on the 599 form: the count's entry
// register, the cached zeros (EBX at entry, ESI in the step), the previous-direction select computed late, the two
// inlined obstacle adds (0x2c0d00's body), the truncation byte in BL, the copy-out loop's count in AX. Still
// BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged.
// M3 lane GC r39 (16 compiled untried fast trials; all 12 matched peers 0x270930/0x26ccb0/0x29a190/0x2c0d00/0x2c1fb0/
// 0x2c3550/0x2c35c0/0x2c3cc0/0x2c3680/0x2c3900/0x2c3d40/0x2c4030 MATCH and 0x2c0d60 718 every run; control 625 at
// 2986/2986 B, +0xa, fr 0x1f88, al 328, mk 178; body unchanged): `previous_direction` pointer local from `if (actor)` 719
// (fr 0x1f8c, al 308, mk 169; confirms retail passes the inline ternary and its early evaluation is 0x2c0d60's call setup),
// ternary pointer local 625; reading actor +0x26c before `actor` 627, with `actors` data + `offset` 628; reversed ternary
// `0.2f > radius ? 0.2f : radius` 729 (2961 B, al 313, mk 163, flips branch polarity); `dword flags` 625, blocking reset
// before obstacles 625, distinct transform `point3f` names 625, `s_path_source` local 625 (same code each); `s_path_settings`
// local 626; single retry `avoidance_search` via `bool can_retry` 750 (2947 B, fr 0x1f8c); explicit `delta.i`/`delta.j` with
// `avoidance_normalize2d` 683 (al 313, mk 176); `for` node walk with early `parent` + `++inserted_count >= 64` 625 (al 299,
// mk 167); reversed `i == *out_count - 1 && last` 628; combined `prev_dir_ptr`+`veh_first`+`preinc` 725 (al 283, mk 157),
// `data_veh_first`+`settings`+`preinc` 629 (al 310, mk 166). Still BLOCKED-BY 0x2c0d60, 0x2c0d00, and the non-folded result byte.
// M3 lane GD r44 (16 untried fast trials with 0x270930, 0x26ccb0, 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0,
// 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 all MATCH and 0x2c0d60 718 every run; control 625 at 2986/2986 B,
// +0xa, fr=0x1f88, ins=776, al=319, mk=172; body unchanged): `(byte *)state->flags` for cache and aggregate-initialized
// transform `point3f` both 625 (same code); passthrough `previous_node` before `previous_point` 625 (al=317, mk=174);
// `steps[step].type == NONE` at all three guards 689 (fr=0x1f8c); trace ternary `segment_start`/`sector` 690; ignored
// loop with `obs_count` and `s_obstacle const *` (no `continue`) 698; direct post-group cache read 709; `while` copy-out
// with `--inserted_count` 714 (2994 B); shared `node_index = search->value1e` ahead of `if (search->value28)` 714;
// `world_start` fallback via `real_point3d_set` 714 (2986 B, ins=772, al=289, mk=166: raises `start`'s priority into ESI
// and drops the `xor esi, esi` at `if (cache)` and the loop-2 alignment pad, but uses `movss` instead of integer moves);
// state-point add `< 64` with `point2f` center copy and `++count` after `++flag0_count` 720; retry flag ternary 726
// (al=275, mk=164); `src_radius` ternary 746; transform loops via `point2f` copy 748 (2945 B); step `start`/`start_node`
// ternaries 750 (2993 B); hoisted `end_count = *out_count` at trace loop 761 (3025 B, fr=0x1f8c). Still BLOCKED-BY
// 0x2c0d60, 0x2c0d00, and the non-folded result byte.
// M3 lane GC r43 (12 untried clean fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190, 0x2c0d00,
// 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and 0x2c0d60 718 every
// run, 0 caveats; control 625 at 2986/2986 B, +0xa, fr 0x1f88, al 328, mk 178; body unchanged): `word_flags_set` in
// retry loop, `dest` pointer in copy-out loop, `entry` pointer in failure scan, `real_point3d_set` for
// `previous_point`, `bit_vector_test(g_557c40, 9)`, and `s_path_source const *source = &state->source` all tie 625
// (same code each); reversed `if (i > 0)` in trace loop 625 (al 335, mk 185); reversed `if (step == 0)` for `start`
// 627 (al 349, mk 183); ternary `trace_distance` 683 (2986 B); retry `short group = search->result` 715 (2961 B);
// member-by-member `world_start` fallback 715 (2986 B, al 299, mk 173, emits `movss` instead of integer moves); shared
// `point3f transformed` across both transform loops and extra obstacle 744 (2961 B, fr 0x1f70: confirms retail has 3
// distinct `point3f` slots). Still BLOCKED-BY 0x2c0d60, 0x2c0d00, and the non-folded result byte.
// M3 lane 11 r222 (fast screen with the 12 matched peers MATCH and 0x2c0d60 718 each run; control 625, aligned 393,
// masked 178 on this round's measure). The trace loop's normalize written out: the sum as `j*j + i*i` (retail squares
// i first from both stored halves, where the shared helper keeps j on the x87 stack) with the products `inverse * j`
// then `inverse * i` 669 (the sum matches; the products come out i-first); with the products in i, j order 665
// (aligned 371, masked 173: every normalize row but the distance slot matches, and the loop then sits one row off
// retail because ours keeps out_count in EBX across the trace block where retail re-reads the parameter and holds
// pathfinding in EBX); with the root and the returned distance as two variables 695 (the colours swap); the i, j form
// plus a local output count in the copy-out loop 786 (3012 B, the frame changes); the maximum-height test through the
// pool expression written again 627 (folded back into `actor`). Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 16 r252 (fast screen with the 12 matched peers MATCH and 0x2c0d60 718 each run; control 625 at 2986/2986 B,
// +0xa, aligned 393, 182 with registers and stack offsets masked on this round's measure). Same code as the body (625
// each): `goal_node` declared ahead of `goal`; a step-local cache pointer for the two cache reads inside the step loop;
// the ignored-group loop with a positive test in place of the `continue`; the blocking test split into two nested
// `if`s. `last` as a false-initialised bool set under `step == count - 1` 741 (three more instructions, aligned 380).
// Side-by-side reading of the residue: retail keeps the state in EDX from entry and reloads it into EDX at the step
// latch (ours: EDI both times), loads the count into AX at the loop head (ours: BP from entry), reloads the out-count
// parameter at each use in the blocking part (ours holds it in EBX) and has no register holding NONE at the loop top;
// the second transform loop's jump over padding is alignment only (retail's loop head falls on a 16-byte boundary).
// Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 11 r223 (fast screen with the 12 matched peers MATCH and 0x2c0d60 718 each run; control 625 at 2986 B,
// aligned 393, masked 193). One cause followed: at the head retail loads the actor pool's base into EBP, reads the
// vehicle field as `[offset + base + 0x26c]` into ECX and only then adds the base to form the actor pointer; ours folds
// the base into the add and compares the field in memory, which leaves EBP free for `count` and rotates the state,
// object-index and flag registers. Forms, none of which gives retail's two uses of the base (each folds back to this
// body's block): the field read into a local ahead of the pointer, through the pool expression 627, with the pool base
// and the offset named 628, through actor_get with the pointer taken from its result 626; the test first and the
// pointer assigned after it 628; the read through a file-local inline getter of the field 627, that call ahead of the
// pointer 628, a bool getter 627, its result named ahead of the pointer 627; the two sums written with their operands
// the other way round (offset first in the test 627, offset first in the pointer 627, the field offset added to the
// base first 627, to the offset first 627, that read ahead of the pointer 627); the pointer and the test under two
// sibling tests of the actor index with the test's own lookup 627, reading through the pointer 625 (same code), the
// test's statement first 628; the pointer as an address-taken local (a reference declared and unused 625, read through
// it in the step loop 625, stored through it with the test's own lookup 627). Body unchanged; still BLOCKED-BY
// 0x2c0d60 and 0x2c0d00.
// M3 lane GB r119 (12 untried compiled clean single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH,
// 0x2c0d60 718, and 0 caveats on 0x2c41b0; control 625 at 2986/2986 B, +0xa, fr=0x1f88, al=328, mk=178; body
// unchanged): `obstacles->count < 64` in state-point add, `for` node walk with parent step right after `y` copy
// (`al=295, mk=163`), the blocking count cached ahead of blocking guard, nested `if (last)` in trace loop, nested
// `if (flag)` in failure scan, and `previous_node` assigned before `previous_point` (`al=342, mk=181`) all tie 625
// (2986 B); pass-through `previous_point`/`previous_node` from `input` 696 (2986 B); state-point `++obstacles->count`
// at end 702 (2986 B); retry bit-3 via `TEST_FIELD_BIT` 713 (2986 B); single `*(short *)type` store via `hit_type`
// 715 (2945 B); `memcpy` for copy-out and pass-through 736 (3011 B, `al=280, mk=161`); `while` copy-out with local
// output count 797 (3029 B, `al=295, mk=163`). Still BLOCKED-BY 0x2c0d60, 0x2c0d00, and the non-folded result byte.
// M3 lane 1 r228 (fast screen with the 12 matched peers MATCH and 0x2c0d60 718 each run; control 625 at 2986/2986 B,
// +0xa, aligned 247 with stack offsets masked, 141 with registers masked as well). Body unchanged. Forms: `flags` as a
// byte 758 (2961 B); as a word 625 (same code); `last` as `final_complete && step == count - 1` 743 (frame 0x1f84,
// first difference +0x1); the radius test as `radius < state->source.radius` 625 (same code); the cache test as
// `cache[0x147b0] == 0` 625 (same code). Reading of the loop's pre-header: retail reads the count into AX there, keeps
// `count - 1` in a stack home and zeroes a dword beside it from ECX; ours compares the count held in BP from entry
// against a zero in DX and stores first_output's zero from EDX at the same point. Still BLOCKED-BY 0x2c0d60 and
// 0x2c0d00.
// M3 lane 5 r311 (H2M_FAST with 0x2c0d00, 0x270930, 0x2c4030 and 0x2c3900, all MATCH each run; control 625, aligned 393,
// register-masked 178). Entry forms: `final_complete` read first, ahead of the pathfinding pointer, 625 (first
// difference +0xb, masked 177); the cache test as two nested ifs 625 (same code); the flags built with `|= 2`, `|= 4`,
// `|= 8` in place of `= 3`, `= 7`, `= 15` 625 (same code); both transformed points as brace initialisers 625 (same
// code); `long frame` for the output index 716. Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 8 r300 (fast with the 12 matched peers MATCH and 0x2c0d60 718 each run; control 625 at 2986/2986 B). Read
// of the exits on this body: ours folds the out-count exit to a literal 1 and stores then reloads the byte on the
// failure exit; retail reloads the byte at the out-count exit and returns a literal zero on failure. Forms: the result
// as a one-element bool array 625 (promoted like the plain bool), that with `return false;` on failure 750 (2970 B, as
// the plain `return false;`); the out-count test as `*out_count > 3` 625; `step++` 625; both last-step tests as
// `step + 1 == count` 688. Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 11 r228 (H2M_FAST with the 12 matched peers MATCH and 0x2c0d60 718 each run; control 625, aligned 393, masked
// 193). Entry forms: the pathfinding pointer read after the radius clamp 626; the radius as one ternary initialiser 773
// (2961 B); maximum_height declared ahead of flags 625 (same code); the cache read and reset ahead of the object-index
// clear 624 (a statement order, under the bar); the flag clear ahead of the cache lines 626. Body unchanged; still
// BLOCKED-BY 0x2c0d60 (its file is on this round's avoid list) and 0x2c0d00.
// M3 lane 1 r235 (H2M_FAST with 0x2c0d00, 0x270930, 0x2c4030 and 0x2c3900, all MATCH each run; control 625 at 2986 B).
// Forms: the settings mask read from the state at each test (no local) 625; the flags typed short 625 (the same code
// each); the global bit test written `((g_557c40[0] >> 9) & 1) != 0` 635; the slot-table compare written global first
// 626; the start pair's arms swapped with `step == 0` 627. Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 11 r233 (H2M_FAST with 0x2c0d00, 0x270930, 0x2c4030 and 0x2c3900, all MATCH each run; control 625 at 2986 B).
// Reading of the step block: ours holds a zero in ESI from the cache test through the list clears and reuses it as
// the first transform loop's index, so the cache and actor tests compare against it; retail tests both with `test`,
// keeps the start pointer in ESI across the normalize call and the 0x2104b0 call, and makes its zero in EDI only after
// that call, for the clears. Forms: the segment trace through a file-local inline forwarder that supplies the NULL
// location 693; the trace record and the segment delta declared at function scope 625; `count - 1` named once ahead
// of the step loop for both last-step tests 646; the count copied to a local for the loop bound and both tests 625;
// the step loop as a `while` with the increment at its end 625. Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 11 r235 (H2M_FAST with 0x2c0d00, 0x270930, 0x2c4030 and 0x2c3900, all MATCH each run; control 625 at 2986 B).
// Forms: the step counter declared at function scope 625 (the same code); the blocking test with the ignored group
// first 686; the type test named once for its three uses 735 (2993 B, first +0x1); the retry loop's flag update as one
// ternary store 710; the obstacle and search pointers left uninitialised and defaulted in an else arm of the cache
// test 806 (3025 B). Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 F545 (fast, 625 at 2986 B including 9 pad bytes). Still +0xa, state in EDI and count in BP.
// Use the stopped step to decide completion after the loop, capacity in the bound / at the loop head.
// Result and break 759/769, direct failure 769/709, searches writing the result 782/780, separate truncated
// return 680/707. Keep the full-output return and decide chain truncation at exit 710/734 with break/direct
// failure. Shared final-input test for the failure scan and completion 748, completion applied at each use
// 790, at search and trace 781, final record address 763. At 769 with two breaks, count leaves BP and the
// result reaches +0x13 but state is in EBX. The 709 gets state in EDX but count takes BX.
// AC695: At +0xa, count takes BP before the actor tests. Retail takes state in EDX and
// first reads count into AX at 0x2c4350. With actor_get, return the three settings bits
// and base 760, include the slot 659 or update flags in place 625. Nested actor cases
// and early returns into declared flags 627/801, direct initialization 627/801, all cases
// into an output 625. With slot_type_enabled inside the settings calculation or update
// 659/625 (inlined), all actor cases into an output or early returns 787/766 (called).
// point2f_set for both lists, the added obstacle or all three 693/625/625. With
// real_point3d_set on list inputs, both lists or all three 693/625. Also both node
// outputs 625.
// Also vector3d_from_points3d 625. One transform per item, on obstacle, on centre
// or returning centre 625/722/806 with explicit stores or both setters.
// Distinct retry point and node via step index 727, preceding input 728 or optional
// record 731. Each gets start into ESI and clears the lists with EDI. Carry the start
// node into the next step 721, with separate retries via the preceding input 728
// (result at +0x13, frame grows to 0x1f8c). Carry the point pointer 743/732.
// Carry both 666/707 (both frames 0x1f8c, both at 2986 bytes). At 666 the result
// and radius have their retail homes, but count stays in BP.
// Separate retry node alone via step index or preceding input 719/720. Separate
// retry point alone 683/684. All four keep start in ECX. Only separating both gets
// ESI with the EDI clears here. No gain, settings and transform helpers not kept.
// M3 lane GB r121 (12 untried compiled clean single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and
// 0x2c0d60 718 every run; control 625 at 2986/2986 B, +0xa, al=397, mk=182; body unchanged): trace loop `prev` pointer,
// nested `input->type == NONE` on blocking pass, nested extra-obstacle flags, and `0.0f < distance` all tie 625
// (identical code); retry `(entry->flags & 8)` first 625 (`al=410, mk=191`), flipped `!search->value28` arms 625
// (`al=412, mk=199`); `step != 0` at both step tests 626; `trace.obstacle != NONE` 628; unconditional retry bit-0 clear
// then set 684 (`2986 B`); shared `short frame` across setup and node walk 704 (`2961 B, al=371, mk=168`); cached actor
// linked-vehicle local 774 (`2993 B, al=383, mk=167`); early passthrough `continue` on `input->type != NONE` 794
// (`3025 B`). Still BLOCKED-BY 0x2c0d60, 0x2c0d00, and the non-folded result byte.
// M3 lane 13 r231 (fast screens with 0x2c0d00, 0x270930, 0x2c4030 and 0x2c3900, MATCH each run; control 625 at
// 2986 B, aligned 393). Reading: retail's trace loop holds the pathfinding pointer in EBX, the radius in EDI and the
// index in BP and re-reads the output count through its parameter; ours holds the output-count pointer in EBX (52,
// blocks of the copy-out and trace loops), the radius in EBP and the index in DI. Forms: `last` reading the completion
// flag through its parameter (no copy) 774 (2961 B, first +0x1); the retry's previous input step named once for its two
// reads 625 (same code); the copy-out append as a store and a separate count increment 625 (same code); the trace loop's
// passthrough test as a positive block with no `continue` 625 (same code); the first three together 774. Body
// unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00 (their file was another lane's this round).
// M3 lane GB r125 (12 compiled untried clean single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and
// 0x2c0d60 718 every run, 0 caveats; control 625 at 2986/2986 B, +0xa, fr=0x1f88, al=328, mk=178; body unchanged):
// `previous_node` assigned before `previous_point` in the `else` arm 625 (same code); `break` at `*out_count >= 4`
// with `avoidance_length2d` + `planar_scale` 674 (`2970 B, fr=0x1f88, al=307, mk=170`), with `for` node walk + early
// `parent` 696 (`2970 B, fr=0x1f8c, al=284, mk=152`), with both 683 (`2970 B, fr=0x1f88, 772/775 insns, al=274,
// mk=155`), with local `output_count` (direct or via `dest`) 818 (`3023 B, fr=0x1f88, al=311, mk=150`), and with all
// plus ignored-group `point3f` copy 886 (`3083 B, fr=0x1f90, al=265, mk=145`); `current` trace pointer with
// `avoidance_length2d` + `planar_scale` 675 (`al=316, mk=180`); ignored-group `point3f` copy (with `z = 0.0f`) into
// `obstacle_list_add` 733 (`3011 B, fr=0x1f94, al=314, mk=175`), plus state-point `obstacle_list_add` 784 (`3043 B,
// fr=0x1f98`); `goal` scoped into the avoidance block 736 (`2986 B`), plus `break` and `previous_node` first 735
// (`2970 B, fr=0x1f8c`). Still BLOCKED-BY 0x2c0d60, 0x2c0d00, and the non-folded result byte.
// M3 lane GB r127 (14 compiled untried clean single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and
// 0x2c0d60 718 every run, 0 caveats; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=393, mk=179; body
// unchanged): file-local force-inline segment-trace wrapper supplying constant arguments, two-site inline obstacle-list
// clear helper, two-site force-inline per-element obstacle transform helper, two-site inline avoidance-node getter,
// standalone `short *` hit-type pointer, and three-level nested blocking guard all tie 625 (same code each); node-walk
// store order (`output_index` and `parent` step ahead of `type`/`link_index`/`unknown02`) 625 (`al=370, mk=166`);
// nested retry group/flag-8 update 623 (`al=420, mk=187`, -2 under bar); guarded `do/while` step loop 626; inline
// `i*i + j*j` trace normalize with `j`-then-`i` scale 697 (`2986 B, al=380, mk=177`); shared `frame` local across both
// `input->type == NONE` blocks 704 (`2961 B, 774/775 insns`); passthrough without `dest` pointer 707 (`2993 B`);
// three-use `state->source.unknown04` local 726 (`2993 B, fr=0x1f8c`); standalone `for` copy-out with local output
// index written back after the loop 797 (`3029 B, al=363, mk=160`). Still BLOCKED-BY 0x2c0d60, 0x2c0d00, and the
// non-folded result byte. Body unchanged at 625.
// M3 lane GC r65 (14 compiled untried single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 718, and
// 0 caveats every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=383, mk=245; body unchanged):
// `while (--inserted_count >= 0)` copy-out, `for` node walk with `++inserted_count`, `radius < state->source.radius`,
// and `word hit_flags` local in the trace chain all tie 625 (identical code); reading `node->parent` before the
// trailing entry stores 625 (`2986 B, al=344, mk=228`); `short last_step = count - 1` 646 (`2986 B, mk=239`); manual
// `dx`/`dy` in trace loop 683 (`2986 B, al=364`); `break` at `*out_count >= 4` alone 696 (`2970 B, fr=0x1f8c, ins=773,
// al=372, mk=237`); passthrough copying `previous_point`/`previous_node` from `input` 696 (`2986 B`); combined `break`
// + early `node->parent` + passthrough from `input` 707 (`2970 B, fr=0x1f8c, al=341, mk=227`); calling existing
// `obstacle_list_add` directly for the extra obstacle 745 (`3009 B, fr=0x1f8c, al=374, mk=238`); `long` transform-loop
// counters 756 (`2945 B, fr=0x1f8c`); `if (!actor) flags = 0; else` 767 (`2986 B`); `while (--inserted_count >= 0)`
// with local `output_count` written back after the loop 797 (`3029 B, al=350, mk=228`).
// M3 lane GC r67 (13 compiled untried single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 718,
// and 0 caveats every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=383, mk=245; body unchanged):
// `goto done` at all three exits (`*out_count >= 4`, `!found`, `truncated`) and nesting `!found` inside the retry
// `if (!found)` plus `break` at `*out_count >= 4` both reproduce retail's non-folded `[esp+0x13]` `result` byte across
// all three epilogues (`mov byte [esp+0x13], 1` at entry, `[esp+0x13]` reloaded at loop end/truncation and `*out_count
// >= 4`, `xor al, al` on `!found`) at 696 (`2970 B, fr=0x1f8c, ins=773, al=372, mk=237`), clearing the non-folded
// `result` mystery; `return true` at `*out_count >= 4`, nested cache checks, nested `!found` alone, positive blocking
// guards without `continue`, and post-increment on all loops all tie 625 (identical code); `output_frame` local ahead
// of the node walk (alone or with nested `!found` + positive blocking) 712 (`2986 B`); `memset` obstacle-list clears
// 736 (`2945 B, fr=0x1f88, mk=211`); three-use `settings_bits` local 737 (`2961 B, ins=775/775`); `break` at
// `*out_count >= 4` with `return false` on `!found` 750 (`2970 B`); `step < count && result` without failure `break`
// 779 (`3015 B, fr=0x1f90`). (Also tried: typing `s_path_source::unknown04` as `bool` in `include/path.h`, which fails
// to compile against `byte *` callers in `src/unknown_2c0d00.cpp`.) Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GA r133 (20 compiled untried single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH,
// 0x2c0d60 718, and 0 caveats on 0x2c41b0; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=776/775, al=384,
// mk=169; body unchanged): nested `state->settings` flag ifs, nested `if (avoid)` with `g_46eeb8[9]` local,
// brace-initialised `direction`, `memcpy` for `world_start` fallback, flipped retry flag polarity, nested
// `trace.obstacle` bounds checks, and late `++inserted_count` inside the `while` node walk all tie 625 (identical
// code); `!= 0` obstacle counts (`al=389, mk=174`), retry `step != 0` alone (`al=385, mk=170`), and 1-based copy-out
// countdown `i > 0` (`al=387, mk=198`) tie 625; `long first_output` 628, direct `blocking.obstacles[trace.obstacle]`
// hit without `entry` 632, `long` trace loop index 643, `long inserted_count` 707 (`2993 B`), `long ignored` 714,
// direct indexing in retry/ignored loops 718 (`2993 B`), three-use `state->settings.unknown04` local 737 (`2961 B,
// 775/775 insns`), pointer-walk transform loops 752 (`2993 B, fr=0x1f8c`), ternary `actor` init alone with separate
// `if (actor && ...)` height check 769, and `if (inserted_count > 0)` guarding local copy-out count 825 (`3057 B,
// fr=0x1f8c`: confirms retail writes back `*out_count` unconditionally after the copy-out loop). Still BLOCKED-BY
// 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GB r135 (20 compiled untried fast trials across 2 batches with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH,
// 0x2c0d60 718, and 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=399,
// mk=178; body unchanged): on HEAD, typed `s_actor_view *` indexing and function-scoped workspaces tie 625 (same code);
// `first_output = 0` at entry 740 (`al=397, mk=172`), `radius = state->source.radius` clamped to `0.2f` 746, `if (count
// > 0)` loop guard 703, `long step` 720 (`bpCnt=0`), `byte value04` on `avoidance_search`/`avoidance_search_begin` 713
// (`mk=167`, peers MATCH), retail entry order (`actor`/`final_complete`/`maximum_height`/`first_output`/`flags` + ternary
// radius) 750 (`2986 B, fr=0x1f88, bpCnt=0, mk=161`). Combining `goto done` at all 3 exits (`res13=1`) + entry
// `first_output` 765 (`2970 B, fr=0x1f8c, mk=161`), + ternary radius 703 (`mk=157`), + local `output_count` 800
// (`3034 B, fr=0x1f88, bpCnt=0, al=361, mk=153`), + separate retry start/node 778 (`3018 B, mk=151`), + ternary radius
// and `last` after pointers 803 (`3007 B, al=349, mk=140`), + early `node->parent` 800 (`3004 B, al=301, mk=131`), +
// `byte value04` 798 (`al=297, mk=125`), + retail entry order 786 (`3004 B, fr=0x1f88, al=296, mk=121, 783/775 insns`:
// snaps `object_index=ESI`, `flag=EDI`, `result=[esp+0x13]`, `flags=[esp+0x14]`, and loop-head `mov ax, count`, leaving
// `0` in `EBP` / `state` in `EBX`), + `s_actor_view` and scalar ignored-group `point2f` 879 (`fr=0x1f94`); nested
// `!found` + `break` + local `output_count` 818 (with entry `first_output` 800). Still BLOCKED-BY 0x2c0d60 and
// 0x2c0d00. Body unchanged at 625.
// M3 lane GC r73 (14 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and 0x2c0d60
// unchanged every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=329, mk=183; body unchanged):
// `!(distance <= 0.0f)` in the trace loop 624 (`2986 B, mk=184`, -1 under bar); extra-obstacle `obs_count` local,
// `s_obstacle &` references across all five sites, guarded `do/while` node walk, `while (i >= 0)` copy-out loop,
// `point3f const *segment_start`, and step-scoped `s_path_source const *source` all tie 625 (identical code); `== 64`
// / `== 4` caps tie 625 (`al=331, mk=185`); pre-assigning `previous_point = *goal; previous_node = goal_node;` before
// `if (!search->value28)` 697 (`2986 B`); `transformed.z = 0.0f` ahead of `x`/`y` 718 (`2986 B`); separate `in_pt`/
// `out_pt` in transform loops 731 (`2995 B, fr=0x1fa0`); `(word)actor_index` + explicit `unknown04 != 0` 746 (`2986
// B`); `while` and guarded `do/while` transform loops 845 and 846 (`2851 B, fr=0x1f84`). Still BLOCKED-BY 0x2c0d60 and
// 0x2c0d00. Body unchanged at 625.
// M3 lane GD r77 (12 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 702,
// and 0 caveats every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=552, mk=182; body unchanged):
// `memcpy` in passthrough only, `dx`/`dy`/`dz` direction locals, `point3f *` in the node walk, `short &hit_type` in
// the blocking classification chain, `s_path_source const &source`, and `word &obs_flags` in the retry loop all tie
// 625 (identical code); reordered retry `flag0_count || (result != NONE && flag3_count)` 681 (`2986 B`), trace loop
// `prev_index = i - 1` 711 (`2995 B`), `point2f *center` in both transform loops 722 (`2986 B`), `*(point2f *)`
// transformed center copy in both transform loops and extra-obstacle add 725 (`2961 B`), `memcpy` in copy-out only
// 736 (`3011 B, al=519, mk=165`), and shared `should_retry` single `avoidance_search` call 750 (`2947 B, +0x1,
// fr=0x1f8c`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GB r139 (15 untried compiled single-file fast trials across 3 batches with all 12 matched peers 0x270930,
// 0x26ccb0, 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH
// unless noted, 0x2c0d60 702, and 0 caveats every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=776/775,
// al=274, mk=152; body unchanged): writing out the trace-loop 2D normalize by hand via `dot_product2d_stepwise` (`j`-
// then-`i` or `i`-then-`j` scale) or `dot_product2d` (`j`-then-`i` scale) hits 616 (`2986/2986 B, ins=775/775, al=264,
// mk=153`; NOT kept: writes out existing `avoidance_normalize2d`'s body by hand without a match); changing
// `avoidance_normalize2d` itself to `dot_product2d_stepwise` (`y`-then-`x` / `x`-then-`y`) gives 633 / 693 and breaks
// matched `0x2c3680`; shared `point2f_normalize.h` `planar_normalize` (at `0x2c41b0` only or both sites), plain `static
// inline` on `avoidance_normalize2d`, and block-scoped cache pointer locals at all three cache sites all tie 625
// (identical code); `obstacles`/`search` ahead of `last` 625 (`al=255, mk=146`); `input[-1]` retry + `cur[-1]` trace
// pointer 626; preloaded extra-obstacle object/radius 683 (`ins=775`); `avoid`-first retry 713 (`ins=778`); on the
// retail-entry + `goto done` + local `output_count` + `byte value04` base (with `s_avoidance_search::value04` as `byte`,
// all 12 peers MATCH), explicit `else flags = 0;` 788 (`3007 B, fr=0x1f88, bp=0, ebp0=1, res13=1, al=243, mk=122`) and
// actor-data pointer local 788 (`al=237, mk=119`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GD r79 (17 untried compiled single-file fast trials across 2 batches with all 12 matched peers 0x270930,
// 0x26ccb0, 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH,
// 0x2c0d60 702, and 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=393,
// mk=182; body unchanged): typed cache struct view, typed extra-obstacle struct view, direct `actor_get` head,
// `i > 0`-first trace segment arm, copy-out `dest` pointer, and `flags |=` bit-OR actor chain all tie 625 (same length;
// `i > 0`-first trace `al=400, mk=189`; copy-out `dest` / bit-OR `mk=177`); `(g_557c40[...] & (1 << ...)) != 0` 635
// (`2986 B`), `if (step == count - 1 && flag)` failure scan 641 (`2975 B, ins=775/775, mk=175`), `point2f` transform
// input 682 (`2961 B, ins=774/775`), stepped `entry` pointer in the node walk 694 (`2986 B`), extra-obstacle counts
// incremented after field stores (`< 64`) 703 (`2986 B`), default-start `if (step > 0)` override 709 (`2986 B`),
// positive `if (avoid)` retry arm first 713 (`2986 B`), `prev_dir` pointer local ahead of `function_2c0d60` 719 (`2986 B,
// +0x1, fr=0x1f8c, mk=168`), `goal_z` local across the node walk 723 (`2961 B, ins=772/775`), ignored-group `point2f`
// value copy into `obstacle_list_add` 742 (`3009 B, +0x1, fr=0x1f90`), and `actor = NULL` declared before `radius` 745
// (`2986 B, mk=167`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GD r81 (12 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 702,
// and 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=552, mk=177; body
// unchanged): literal `0.2f` radius floor, `bit_vector_test(g_557c40, 9)` on the avoid guard, `memcpy` for the
// previous-direction copy, and a `parent` local in the node walk all tie 625 (identical code); reversed extra-obstacle
// header clear order 625 (`mk=179`); a settings pointer local 626; nested `last` trace loop with `i + 1` 626;
// `flag`-first failure scan guard 630; extra-obstacle count guard on the ignored group 707; dropping `goal_node` 712
// (`2986 B, +0x1, fr=0x1f84`); dropping the `goal` pointer 735; and 10-byte `memset` on the extra-obstacle header 736
// (`2945 B, ins=773/775, al=538, mk=168`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GD r84 (15 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 702,
// and 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body unchanged): flipped `radius <`
// compare, aggregate-initialised `transformed` in both transform loops, and `obstacles->count < 64` all tie 625
// (identical code); `step + 1 == count` 688 (`2986 B`); existing `normalize2d_fast` and `vector2f_normalize.h`'s
// `planar_normalize` both 689 (`2986 B`; `delta.k = 0.0f` before `normalize2d_fast` 694); ternary trace `segment_start`/
// `sector` 690 (`2986 B`); `while (node_index != 0 && !truncated)` 715 (`2986 B, fr=0x1f8c`); `long first_output = 0` at
// entry 740 (`2986 B`); inline ternary retry start/node 745 (`3009 B`); `(word)actor_index` alone 746 (`2986 B`);
// ternary `radius` alone 773 (`2961 B`); `if/else` entry `maximum_height` 774 (`2961 B`); and `!truncated` copy-out loop
// without `break` 797 (`3029 B`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane 5 r325 (H2M_FAST with 0x270930, 0x2c0d00 and 0x2c3550, all MATCH each run, and the reduced-image caveat on
// 0x2c0d60; control 625 at 2986 B). Retail re-reads the state argument from its stack slot at each use after the entry
// (in EDX first, later EBX, EAX or ECX) where ours keeps it in EDI; its header clears use a zero in EDI where ours
// uses ESI. Forms: the state read through its own address for the pathfinding read 625 (same code); the state-point
// add through the existing obstacle_list_add (retail loads the object and radius ahead of the count test) 745 (3009 B,
// first +0x1); the obstacle list and search chosen by an if/else in the type block (no default) 806 (3025 B); the last
// flag computed after the out-count exit 685 (first +0x1); the input step pointer declared at the loop top 630. Body
// unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane GB r148 (13 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH,
// 0x2c0d60 702, and 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775,
// al=328, mk=182; body unchanged): `flags |= 8` alone, `bool found = true; if (!avoidance_search(...))`, `else`
// arm `previous_node` before `previous_point.z`, `short hit = trace.obstacle`, and `state->source.unknown04 != 0`
// at all three searches all tie 625 (identical code); passthrough `++(*out_count)` after `previous_point`/
// `previous_node` ties 625 (`al=327, mk=184`); flat `if (last && i + 1 == *out_count)` 626 (`2986 B`); `delta.k =
// 0.0f` before `avoidance_normalize2d` 634 (`2986 B`); `while (i-- > 0)` copy-out 701 (`2986 B`); `ignored =
// search->result` ahead of the retry loop 707 (`2986 B`); direct trailing cache read without reassigning `cache`
// 709 (`2986 B`); existing `slot_type_enabled(9)` directly 787 (`2945 B, ins=767/775`: stays out of line); and
// `datum_get_inlined(g_4f55f0, actor_index)` 828 (`3029 B`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body
// unchanged at 625.
// M3 lane GB r150 (14 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 702,
// and 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, ins=785/775, al=383, mk=245; body
// unchanged): `actors` base pointer local, `dword flags`, dropping `mask` to read `state->settings.flags` directly,
// existing `vector3d_from_points3d` for `direction`, flat `if/else if` retry, `if (*out_count < 4)` copy-out,
// trace `cur` pointer keeping `out[i - 1]`, early-continue trace `!(distance > 0.0f)`, and nested extra-obstacle guards
// all tie 625 (`2986 B`, identical code); flipped `if (!search->value28)` ties 625 (`al=402, mk=262`); `while
// (node_index != 0 && inserted_count < 64)` node walk 709 (`2986 B`); direct transform-loop indexing without `entry`
// 720 (`2986 B, fr=0x1f90`); `avoid || *(short *)(actor + 0x86) >= 3` 733 (`2986 B`); and one shared `transformed`
// point across all three `function_210690` sites 744 (`2961 B, fr=0x1f70`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// Body unchanged at 625.
// M3 lane 1 r246 (fast screen with 0x26ccb0, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3680, 0x2c3900, 0x2c3cc0,
// 0x2c3d40 and 0x2c4030, MATCH each run; 0x2c39f0 reads 175 in this image in the control too; control 625 at 2986/2986
// B, +0xa, aligned 393, masked 182). The existing out-of-line normalize2d (not its fast or planar relatives) for the
// traced direction 762 (2929 B, masked 206); the out-count exit as `break;`, a local output count written back once
// after the copy-out loop and the existing obstacle_list_add for the state's point 855 (3055 B, masked 167, the closest
// of these once registers are masked); those three with the search's flag as a byte parameter and field and the
// out-of-line normalize2d 777 (2975 B, masked 176); the same with a search-node getter and an obstacle-list clear
// helper 777 (same code); `break;`, the local output count, the byte flag, the out-of-line normalize2d and the failed
// search returning false at once 828 (2924 B); the local output count, the byte flag, the out-of-line normalize2d and
// the node getter 779 (2945 B); obstacle_list_add with the out-of-line normalize2d 740 (2961 B); the failed search
// returning false at once with it 800 (2922 B). Retail's shape read again: the copy-out loop keeps its count in a
// register and writes it back once, the search's flag is pushed as a zero-extended byte, and the state's point loads
// the object and the radius ahead of the count test (what obstacle_list_add expands to), yet each of these costs rows
// while 0x2c0d60 differs. Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GB r159 (14 compiled untried single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 702, and
// 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa; body unchanged): trace loop using `cur` and
// `cur - 1`, existing `real_point3d_set` in both transform loops, typed actor and cache structs replacing raw offsets,
// node-walk `output_index` stored ahead of `type`/`link_index`/`unknown02`, and `TEST_FIELD_BIT` on the slot-9 test all
// tie 625 (`2986 B`); retry start via `input - 1` 626 (`2986 B`); swapped trace guard (`ignored != NONE ||
// blocking.count > 0`) 686 (`2986 B`); `*out_count >= 4` using `break` alone 696 (`2970 B`, `+0x1`); passthrough copy
// reading `previous_point`/`previous_node` from `input` without `dest` 696 (`2986 B`); `short first_output = 0` declared
// ahead of the actor lookup 740 (`2986 B`); `radius = state->source.radius` floored at `0.2f` 746 (`2986 B`); `!found`
// returning `false` directly 750 (`2970 B`); local output count in the copy-out loop alone 797 (`3029 B`); and `break` +
// local output count + `input - 1` combined 818 (`3023 B`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at
// 625.
// M3 lane GB r162 (22 compiled untried single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH, 0x2c0d60 702, and
// 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body unchanged): existing `s_dwords3`
// copies, opposite alphabetical renames on the two transform-loop `point3f` locals, hoisting a separate `point3f` right
// before each transform loop, nesting a block-scoped `found` and failure exit inside `if (!avoidance_search(...))`,
// `while` trace loop, `while` retry and ignored-group loops, and a slot-9 bitfield view on `g_557c40` all tie 625
// (`2986 B`, identical code); `vector3d_from_points3d` with `delta.k = 0.0f` before `avoidance_normalize2d` 634 (`2986
// B`); `if (flag && step == count - 1)` outside the failure scan 641 (`2975 B`); existing `avoidance_length2d` +
// `avoidance_scale2d` in the trace loop 665 (`2986 B`); `flag0_count > 0 || (flag3_count > 0 && result != NONE)` retry
// guard 681 (`2986 B`); existing `normalize3d` (with `vector2d_from_points2d` or `vector3d_from_points3d`) 710 and
// `normalize_inline` 711 (`2993 B` each: `0.0f * 0.0f` does not fold); combined `while (inserted_count > 0 && *out_count
// < 4)` copy-out 712 (`2993 B`); one `point3f` shared across only the two transform loops 716 (`2962 B, +0x1, fr=0x1f7c`:
// confirms retail keeps three distinct `point3f` slots); nested retry setting a local bool in each arm 730 (`2986 B`);
// node-walk local struct copy into `inserted` 747 (`3027 B, +0x1, fr=0x1fa4`); nested retry returning `false` directly
// 750 (`2970 B`); and `byte value04` on `s_avoidance_search`/`0x2c3900`/`0x2c4030` combined with a local `output_count`
// in the `for` or combined `while` copy-out loop 772 (`3012 B`) and 795 (`3026 B`). Still BLOCKED-BY 0x2c0d60 and
// 0x2c0d00. Body unchanged at 625.
// M3 lane GA r161 (15 untried compiled single-file fast trials + 1 re-measure with all 12 matched peers 0x270930,
// 0x26ccb0, 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030
// MATCH, 0x2c0d60 702, and 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body
// unchanged): file-local always-inline cache helpers, three-site always-inline search wrapper, `point2f` assignment
// in the node walk alone, and file-local always-inline ignored-group copy and failure-scan helpers all tie 625
// (`2986 B`, identical code); `if (found) { ... } else { ... break; }` 627 (`2986 B`); dropping the `input` pointer
// local to index `steps[step]` directly 689 (`2986 B, +0x1, fr=0x1f8c`); `if (truncated) { *complete = false; return
// result; }` 704 (`2986 B`); `for` node walk stepping `node_index = search->nodes[node_index].parent` in the loop
// increment 708 (`2986 B`); file-local always-inline flag-to-type helper 715 (`2945 B`); `point2f` assignment in both
// the `else` previous-point fallback and node walk 717 (`2986 B`); file-local always-inline radius-max helper 746
// (`2986 B`); two-site always-inline obstacle-add helper for the state point and ignored group 765 (`2930 B, +0x1,
// fr=0x1f84`); and two-site whole-list obstacle transform loop helper 845 (`2851 B, +0x1, fr=0x1f84`, always-inline)
// and 1094 (`2611 B, +0x1, fr=0x1f6c`, plain inline, stays out of line). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// Body unchanged at 625.
// M3 lane 6 r327 (fast with 0x270930, 0x30bf0, 0x2104b0, 0x210690, 0x26ccb0, 0x29a190, 0x2c0d00, 0x2c1fb0 and the
// file's 0x2c3550 to 0x2c4030, all MATCH): both centre-transform loops on a hoisted short list count 647 (2961 B,
// +0x1); the source radius read into a local first, ahead of the result and pathfinding pointer 746; the copy-out
// walking a pointer down from `&inserted[inserted_count]` 710 (2993 B); `previous_direction` declared at function
// scope and the frame-map result named once for the `world_start` fallback 625 each (same code). Still BLOCKED-BY
// 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// At +0xa the constant still loads ahead of state. State takes EDI and count takes BP before the
// actor checks. Against the shared last-input test at 748, one remaining input 754, successor at the
// end pointer 764, inclusive final index 747, successor available 748. Walking the input range by
// address 805 also costs 0x270930 its match in preview. Both output paths using the admission count
// 824, one common write 778. With that write, read at emission 769 or after list setup 844. Carry
// the count through tracing from admission 802 or emission 836. All six grow the frame.
// Advance first_output in the trace 625, walk records within that step 725, consume an index when
// selecting the record 706, consume a fixed interval 717. The slot through avoidance_bit_test 625.
// Two search attempts in one loop 748, only one call site. Scan the failing list after the step loop
// on a false result 645 or a failure flag 710. Both capacity exits successful with a comparison of
// stopped index to input count 802, separate exhaustion return 738, result assigned after scan 705.
// Skip the final scan on success and return false after it 750. The 710 and 802 delay count to AX
// but take state in EBX and ESI respectively.
// M3 lane 5 r332 (fast screen with 0x270930 MATCH): retail reads the source radius before the pathfinding pointer
// and keeps the state in EDX at entry; the pathfinding pointer read after the radius clamp 626; the radius as one
// conditional expression 773 (2961 B); the `complete` input read first 625 (+0xb); `flags` declared ahead of the
// actor pointer 625 (same code); the actor pointer cleared in an `else` arm in place of its initialiser 711.
// Body unchanged; still BLOCKED-BY 0x2c0d60 and 0x2c0d00.
// M3 lane 6 r327 (fast with 0x270930, 0x30bf0, 0x2104b0, 0x210690, 0x26ccb0, 0x29a190, 0x2c0d00, 0x2c1fb0 and the
// file's 0x2c3550 to 0x2c4030, all MATCH): both centre-transform loops on a hoisted short list count 647 (2961 B,
// +0x1); the source radius read into a local first, ahead of the result and pathfinding pointer 746; the copy-out
// walking a pointer down from `&inserted[inserted_count]` 710 (2993 B); `previous_direction` declared at function
// scope and the frame-map result named once for the `world_start` fallback 625 each (same code). Still BLOCKED-BY
// 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane 15 r236 (fast screen with the 12 matched peers MATCH each run; control 625 at 2986/2986 B, +0xa): the
// state-point obstacle's group stored before its flags 627; the walked node's height stored first in the previous
// point 713; the step's frame index as long 716; the transformed height cleared first in both centre loops 718; the
// segment delta's height cleared before the planar difference 689. Body unchanged; still BLOCKED-BY 0x2c0d60 and
// 0x2c0d00.
// M3 lane 1 r257 (fast screen with 0x270930, 0x2c0d00, 0x2c3900 and 0x2c4030, MATCH each run; control 625 at 2986 B,
// +0xa). Still BLOCKED-BY 0x2c0d60 (702); 0x2c0d00 matches now. At entry retail takes the state into EDX and reads the
// source radius ahead of 0.2, keeps object_index in ESI and the flag in EDI, spills the pathfinding pointer from EBX
// and reuses EBX for NONE, and clears first_output at entry between the 4.0 height and the flags (+0x68); ours keeps
// the state in EDI, the flag in ESI and the count in EBP. The object_index NONE store after the height default 769;
// `*complete` read after the actor block 626; the pathfinding pointer after the radius clamp (re-measured) 626; `result
// = true` after the radius clamp 626; the actor pointer declared first 741; first_output declared at entry between the
// height and the flags (retail's store order) 740. Body unchanged at 625.
// M3 lane GB r179 (14 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and 0 caveats on
// 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body unchanged): `inverse * direction->y` and `*=
// inverse` in `avoidance_normalize2d` (0x2c3680 stays MATCH), separate `++obstacles->count` before `++flag0_count`,
// existing `actor_datum_get`, and `local_search` declared first all tie 625 (same code); `++flag0_count` before
// `++obstacles->count` 624 (-1 under bar); node walk storing `output_index` and stepping `parent` before `type`/
// `link_index`/`unknown02` with late `++inserted_count` 625 (reorders node walk onto `cx`); writing retry searches into
// `result` directly (or all three searches into `result`) 731 (`3004 B, fr=0x1f8c`), with `*out_count >= 4` as `break`
// 686 (`2953 B, fr=0x1f8c`, 775/775 insns, snaps `result` to `[esp+0x13]`), plus the node-walk order 686, plus
// `obstacles`/`search` ahead of `last` 687, and with a local copy-out count 847 (`3048 B, fr=0x1f88`); copy-out loop
// guarding `i >= 0 && !truncated` without `break` 797 (`3029 B`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged
// at 625.
// M3 lane GB r185 (14 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH unless noted and
// 0 caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body unchanged): naming `length_sq` in
// `avoidance_normalize2d`, signed `short hit_flags` in trace classification, unsigned `0xffffu` actor mask, guarded
// `do/while` node walk hoisting `output_index` with early `parent` step, setup-scoped `s_path_source const *` pointer,
// and flipping passthrough ahead of avoidance (`if (input->type != NONE || obstacles->count <= 0)`) all tie 625
// (`2986/2986 B, +0xa, fr=0x1f88`); inner `s_path_settings const *` pointer 626 (`2986 B`); early-return
// `avoidance_normalize2d` 687 (`2986 B`, breaks matched `0x2c3680`); `step + 1 >= count` at both last-step tests 688
// (`2986 B, fr=0x1f88`); explicit `else` fallback on retry `start`/`start_node` 688 (`2986 B, +0x1, fr=0x1f8c`);
// three-use `s_avoidance_limits const *` local 709 (`2993 B`); merging setup and search under one `if (input->type ==
// NONE)` 738 (`3011 B, +0x1, fr=0x1f8c`); `point2f` copy-in and copy-out in both transform loops 748 (`2945 B,
// fr=0x1f88`); and caching `*out_count` across the trace loop 761 (`3025 B, +0x1, fr=0x1f8c`). Still BLOCKED-BY
// 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GA r191 (12 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and 0 caveats on
// 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body unchanged): top-level `const` on non-reassigned
// locals, `vector3f::n[0..2]` on `direction`/`delta.n[2]`, `memcpy` for `previous_point` copies, storing `type`/
// `link_index`/`unknown02` ahead of `node_index`/`point` in the node walk, and `point3f::n[0..2]` in `previous_point`
// and the node walk all tie 625 (`2986/2986 B`, identical code); `y`-before-`x` transform loads and stores 628 (`2986
// B`); two-use `g_4ee4ec` local on slot-9 check 632 (`2986 B`); breaking from failure scan after `*flag = true` 644
// (`2999 B`); outer `(entry->flags & 0x3f8)` guard on trace type chain 663 (`2986 B`); hoisting `search->result` ahead
// of retry loop 703 (`2961 B`); countdown retry loop 715 (`2993 B`); exclusive `if`/`else if`/`else` actor flags 776
// (`2986 B`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged at 625.
// M3 lane GB r194 (14 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0, 0x29a190,
// 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and 0 caveats on
// 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body unchanged): negated retry group/flag branch,
// nested trace obstacle bounds test, and nested outer trace guard tie 625 (`2986/2986 B`, identical code); `radius >=
// 0.2f`, `while (node_index > 0)` with `s_avoidance_node const *`, and `!= 0` retry count tests tie 625 (`2986/2986 B`,
// branch-only diffs); ternary `maximum_height` after the actor lookup 626 (`2986 B`); failure scan testing `flag` ahead
// of `flags & 2` 630 (`2986 B`); pointer-walk failure scan 638 (`2976 B`), retry loop 702 (`2986 B`), and ignored-group
// loop 712 (`2986 B`); existing `copy_vector` across `previous_direction`, `world_start` fallback and `previous_point`
// 727 (`2986 B`); `long` loop counters in both transform loops 756 (`2945 B, +0x1, fr=0x1f8c`); separate post-actor
// `maximum_height` test 764 (`2986 B`). Still BLOCKED-BY 0x2c0d60 (702). Body unchanged at 625.
// M3 F661 found count in BP at entry and state in EDI, versus AX at the loop and EDX in retail. The reverse
// copy increments memory at each step where retail publishes AX once. One flag for admission and truncation
// 751 in either polarity, admission count for reverse copy only 807. Derive the limit from 64 staged nodes
// 625, pending count for overflow 772 or 796 with a local output count. Common arrival or sector 680/685.
// Retry on the ignored group or flag count 749, shared eligibility test 781, failed avoidance first 713.
// Separate search and emission 625, using the result directly 812 or returning false on failure 750. Failure
// before tracing with a step flag or the result 741/730, first call guarding both retries 730. Walk to the
// root address 722, step through the current node's parent in the increment 708.
// Using s_type_c3b527 for the goal 617 in the plain check, also 617 with a second point pointer or the frame
// named before the walk or endpoint choice. Output point alone via real_point3d_set 625. On 617, frame read
// guarded by a nonempty chain 713, parent before height 682 with the count before or after metadata, index
// scoped to the walk 683, frame with height after an early parent step 713. First node selected in each
// endpoint arm 612 with or without real_point3d_set, one early index 734. NOT kept at 617/612 (2961 bytes)
// because both read [esi+0xc] per node where retail saves [eax+0x18] once. The 612 also splits the CX load
// at the join into two AX loads. Split index alone 708, both frame reads through the step 625.
// M3 lane GB r197 (14 untried compiled single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and 0
// caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88; body unchanged): nested retry group/bit
// test 623 (`2986 B`, -2 under bar); testing `object_index` ahead of `input->type == NONE` on the blocking scan 624
// (`2986 B`, -1 under bar); `bool found = false` assigned on first search hit, testing `search->result != NONE` ahead
// of `flag3_count > 0`, per-arm `break` in the blocking type chain, `s_slot_handler const *` for `g_46eeb8[9]`, and
// storing extra-obstacle `radius` ahead of `center` all tie 625 (`2986 B`); `step != 0` at both start selection and
// retry 626 (`2986 B`); `delta.k = 0.0f` inside `if (distance > 0.0f)` 642 (`2986 B`); unconditional retry bit-1 clear
// before conditional set 684 (`2986 B`); component-wise `previous_direction` copy 701 (`2993 B`); flat `if (avoid &&
// ...)` retry arm first 713 (`2986 B`); `if (inserted_count > 0)` guarding `*out_count` copy-out 734 (`3010 B`); and
// `if/else` on `*(long *)(actor + 0x26c) != NONE` in the actor-flags block 764 (`2986 B`). Still BLOCKED-BY 0x2c0d60
// (702) and 0x2c0d00. Body unchanged at 625.
// M3 lane GA r198 (12 untried compiled clean single-file fast trials with all 12 matched peers 0x270930, 0x26ccb0,
// 0x29a190, 0x2c0d00, 0x2c1fb0, 0x2c3550, 0x2c35c0, 0x2c3cc0, 0x2c3680, 0x2c3900, 0x2c3d40 and 0x2c4030 MATCH and 0
// caveats on 0x2c41b0 every run; control 625 at 2986/2986 B, +0xa, fr=0x1f88, al=384, mk=246; body unchanged):
// hoisting `step_frame = input->point.output_index` inside `if (node_index != 0)` (`al=345, mk=229`), `for` node walk
// with early `node_index = node->parent` and late `++inserted_count` (`al=349, mk=233`), three separate block-scoped
// cache locals, bitfield struct on blocking `entry->flags` in the trace type chain, reversed `count > step` / `4 <=
// *out_count`, named `short alert` in actor flags, `i > 0`-first trace `cur`/`prev` pointers, and chained zero
// assignments on both obstacle headers all tie 625 (`2986/2986 B`); passthrough writing `out[*out_count]` before
// incrementing `*out_count` 707 (`2993 B`); retry via `goto` without `found` local 730 (`2986 B, al=312, mk=217`);
// copy-out reading `short n = *out_count` and storing `*out_count = n + 1` 738 (`3013 B`); entry `radius =
// state->source.radius` with `!(radius > 0.2f)` 746 (`2986 B`). Still BLOCKED-BY 0x2c0d60 and 0x2c0d00. Body unchanged
// at 625.
// @retail 0x2c41b0
bool __stdcall function_2c41b0(long actor_index, s_type_f17a25 *state, short count,
 s_path_step_view const *steps, bool avoid, short *out_count,
 s_path_step_view *out, bool *complete, long *object_index, long *type, bool *flag)
{
 bool result = true;
 s_pathfinding_data const *pathfinding = (s_pathfinding_data const *)state->pathfinding;
 real radius = 0.2f;
 if (state->source.radius > radius) radius = state->source.radius;
 bool final_complete = *complete;
 long previous_node;
 point3f previous_point;
 byte *actor = NULL;
 long flags = 0;
 real maximum_height = 4.0f;
 if (actor_index != NONE)
 {
  actor = g_4f55f0->data + (actor_index & 0xffff) * 0x888;
  if (*(long *)(actor + 0x26c) != NONE)
   maximum_height = 20.0f;
 }
 if (object_index) *object_index = NONE;
 byte *cache = *(byte **)((byte *)state + 0x50);
 if (cache && !cache[0x147b0]) *(short *)(cache + 0x147b2) = 0;
 if (flag) *flag = false;
 if (actor)
 {
  flags = 1;
  if (*(long *)(actor + 0x26c) == NONE)
  {
   flags = 3;
   if (*(short *)(actor + 0x86) >= 3 || avoid)
   {
    flags = 7;
    long mask = state->settings.flags;
    if ((mask & 8) && (state->settings.unknown04 & 3)) flags = 15;
    if ((mask & 0x10) && (state->settings.unknown04 & 0xe0)) flags |= 0x10;
    if ((mask & 0x20) && (state->settings.unknown04 & 0x1800)) flags |= 0x20;
    if (avoid && (g_46eeb8[9]->unknown8 != g_46f348 && (g_46eeb8[9]->mask & g_4ee4ec) == g_4ee4ec && (bool)((g_557c40[9 >> 5] >> (9 & 31)) & 1))) flags |= 0x40;
   }
  }
 }
 short first_output = 0;
 for (short step = 0; step < count; ++step)
 {
  bool last = step == count - 1 && final_complete;
  s_obstacle_list local_obstacles;
  s_obstacle_list blocking;
  s_avoidance_search local_search;
  s_path_step_view inserted[64];
  s_obstacle_list *obstacles = &local_obstacles;
  s_avoidance_search *search = &local_search;
  short ignored = NONE;
  if (*out_count >= 4)
  {
   *complete = false;
   return result;
  }
  point3f const *start;
  long start_node;
  if (step > 0)
  {
   start = &previous_point;
   start_node = previous_node;
  }
  else
  {
   start = &state->source.point.point;
   start_node = state->source.unknown24;
  }
  s_path_step_view const *input = &steps[step];
  point3f const *goal = &input->point.point;
  long goal_node = input->node_index;
  if (input->type == NONE)
  {
   short frame = input->point.output_index;
   cache = *(byte **)((byte *)state + 0x50);
   if (cache)
   {
    obstacles = (s_obstacle_list *)(cache + 0x147b4 + step * 0x50c);
    search = (s_avoidance_search *)(cache + 0x15be4 + step * 0xdb0);
   }
   vector3f direction;
   direction.i = goal->x - start->x;
   direction.j = goal->y - start->y;
   direction.k = goal->z - start->z;
   function_30bf0(&direction);
   vector3f previous_direction;
   if (actor) previous_direction = *(vector3f *)(actor + 0x290);
   point3f world_start;
   if (!function_2104b0(frame, start, &world_start)) world_start = *start;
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
   function_2c0d60(actor ? &previous_direction : NULL, actor_index, (byte)flags, &state->settings,
    obstacles, &blocking, &world_start, maximum_height, &direction, state->source.object_index, state->source.unknown0c);
   for (short i = 0; i < obstacles->count; ++i)
   {
    s_obstacle *entry = &obstacles->obstacles[i];
    point3f transformed;
    transformed.x = entry->center.x;
    transformed.y = entry->center.y;
    transformed.z = 0.0f;
    function_210690(frame, &transformed, &transformed);
    entry->center.x = transformed.x;
    entry->center.y = transformed.y;
   }
   for (short i = 0; i < blocking.count; ++i)
   {
    s_obstacle *entry = &blocking.obstacles[i];
    point3f transformed;
    transformed.x = entry->center.x;
    transformed.y = entry->center.y;
    transformed.z = 0.0f;
    function_210690(frame, &transformed, &transformed);
    entry->center.x = transformed.x;
    entry->center.y = transformed.y;
   }
   if (state->source.unknown28[0] && state->source.unknown44)
   {
    point3f transformed;
    function_210690(frame, (point3f const *)((byte *)state + 0x2c), &transformed);
    if (obstacles->count != 64)
    {
     s_obstacle *entry = &obstacles->obstacles[obstacles->count++];
     ++obstacles->flag0_count;
     entry->flags = 1; entry->group = NONE;
     entry->object_index = *(long *)((byte *)state + 0x38);
     entry->center.x = transformed.x; entry->center.y = transformed.y;
     entry->radius = *(real *)((byte *)state + 0x3c);
    }
   }
   obstacle_list_group(obstacles, radius);
   cache = *(byte **)((byte *)state + 0x50);
   if (cache && !cache[0x147b0]) ++*(short *)(cache + 0x147b2);
  }
  if (input->type == NONE && obstacles->count > 0)
  {
   bool found = avoidance_search(pathfinding, search, (s_avoidance_limits const *)state, state->source.unknown04,
    obstacles, radius, (point2f const *)start, start_node, (point2f const *)goal,
    goal_node, last, false);
   if (!found)
   {
    if (!avoid)
    {
     if (obstacles->flag0_count > 0)
      found = avoidance_search(pathfinding, search, (s_avoidance_limits const *)state, state->source.unknown04,
       obstacles, radius, (point2f const *)start, start_node, (point2f const *)goal,
       goal_node, last, true);
    }
    else
    {
     if ((obstacles->flag3_count > 0 && search->result != NONE) || obstacles->flag0_count > 0)
     {
      for (short i = 0; i < obstacles->count; ++i)
      {
       s_obstacle *entry = &obstacles->obstacles[i];
       if (entry->group == search->result && (entry->flags & 8)) entry->flags |= 1;
       else entry->flags &= ~1;
      }
      ignored = search->result;
      if (step > 0)
      {
       start = &steps[step - 1].point.point;
       start_node = steps[step - 1].node_index;
      }
      found = avoidance_search(pathfinding, search, (s_avoidance_limits const *)state, state->source.unknown04,
       obstacles, radius, (point2f const *)start, start_node, (point2f const *)goal,
       goal_node, last, true);
     }
    }
   }
   if (!found)
   {
    if (step == count - 1)
     for (short i = 0; i < obstacles->count; ++i)
      if ((obstacles->obstacles[i].flags & 2) && flag) *flag = true;
    result = false;
    break;
   }
   short inserted_count = 0;
   bool truncated = false;
   if (search->value28)
   {
    previous_point = *goal;
    previous_node = goal_node;
   }
   else
   {
    s_avoidance_node *node = &search->nodes[search->value1e];
    previous_point.x = node->position.x; previous_point.y = node->position.y;
    previous_point.z = goal->z;
    previous_node = node->value08;
   }
   short node_index = search->value1e;
   while (node_index != 0)
   {
    s_avoidance_node *node = &search->nodes[node_index];
    s_path_step_view *entry = &inserted[inserted_count++];
    entry->node_index = node->value08;
    entry->point.point.x = node->position.x;
    entry->point.point.y = node->position.y;
    entry->point.point.z = goal->z;
    entry->type = NONE;
    entry->link_index = NONE;
    entry->unknown02 = 0;
    entry->point.output_index = input->point.output_index;
    node_index = node->parent;
    if (inserted_count >= 64) { truncated = true; break; }
   }
   for (short i = inserted_count - 1; i >= 0; --i)
   {
    if (*out_count >= 4) { truncated = true; break; }
    out[(*out_count)++] = inserted[i];
   }
   if (truncated) { *complete = false; break; }
  }
  else
  {
   s_path_step_view *dest = &out[*out_count];
   *dest = *input;
   ++(*out_count);
   previous_point = dest->point.point;
   previous_node = dest->node_index;
  }
  if (input->type == NONE && object_index && *object_index == NONE && (blocking.count > 0 || ignored != NONE))
  {
   if (ignored != NONE)
   {
    for (short i = 0; i < obstacles->count; ++i)
    {
     s_obstacle *entry = &obstacles->obstacles[i];
     if (entry->group != ignored) continue;
     obstacle_list_add(&blocking, entry->flags, &entry->center, entry->object_index, entry->radius);
    }
   }
   for (short i = first_output; i < *out_count; ++i)
   {
    if (out[i].type != NONE) continue;
    point2f const *segment_start;
    long sector;
    if (i == 0)
    {
     segment_start = (point2f const *)&state->source.point.point;
     sector = state->source.unknown24;
    }
    else
    {
     segment_start = (point2f const *)&out[i - 1].point.point;
     sector = out[i - 1].node_index;
    }
    vector3f delta;
    vector2d_from_points2d(segment_start, (point2f const *)&out[i].point.point, (point2f *)&delta);
    real distance = avoidance_normalize2d((point2f *)&delta);
    delta.k = 0.0f;
    if (last && i == *out_count - 1) distance -= 0.25f;
    if (distance > 0.0f)
    {
     s_avoidance_trace trace;
     function_26ccb0(pathfinding, &blocking, NONE, segment_start, sector, NONE, (point2f const *)&delta, radius,
      distance, true, false, false, NULL, &trace);
     if (trace.obstacle >= 0 && trace.obstacle < blocking.count)
     {
      s_obstacle *entry = &blocking.obstacles[trace.obstacle];
      *object_index = entry->object_index;
      if (entry->flags & 0x10) *(short *)type = 2;
      else if (entry->flags & 0x40) *(short *)type = 3;
      else if (entry->flags & 0x20) *(short *)type = 1;
      else if (entry->flags & 0x100) *(short *)type = 4;
      else if (entry->flags & 0x80) *(short *)type = 5;
      else if (entry->flags & 8) *(short *)type = 6;
      else if (entry->flags & 0x200) *(short *)type = 7;
      break;
     }
    }
   }
  }
  first_output = *out_count;
 }
 return result;
}

