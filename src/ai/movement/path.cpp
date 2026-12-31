// @flags /O2 /arch:SSE /Gr
/* Finds an actor's route across the level and turns it into steps the actor can follow. The search explores
   sectors (patches of navigable surface) outward from the start, the lowest estimated cost first.
   path_search_heap.cpp holds path_search_initialize, which prepares a search, and path_heap_sift_up and
   path_heap_sift_down, which keep the heap of open nodes in order.
   path_source_assign_origin and path_set_destination set the start and the goal. Start reading at path_search_run
   for the search, at path_finalize_actor_route for the steps and at path_estimate_distance for route lengths.
   path_find_approach_point finds where the last straight stretch of a route begins.
   A link leads from one sector to the next, over an edge or by a special move such as a jump or a climb.
   A search node records one way into a sector. A sector can have several when the entry point matters.
   A retry can leave out links that an earlier attempt saved. s_path_link_exclusions in path.h holds them, and its
   mask selects those to leave out.
   A repeller is a point that makes nearby segments cost more. With zero weight it adds no cost and serves to measure
   how close a route comes. If avoids_repeller is set, it is also an obstacle for walking steps, whatever its weight.
   A point's binding_index selects a binding to the object node it follows, or NONE for world
   coordinates. */
#include "base_definitions.h"
#include "real_math_types.h"
#include "path.h"
#include "globals.h"
#include "path_point_positions.h"
#include "actor_shared_records.h"
#include "actor_path_maneuvers.h"
#include "ai_globals_definition.h"
#include "layout_checks.h"
#include "vector_products.h"
#include "dot_product_jki.h"
#include <float.h>
#include <string.h>
#include "vector_magnitudes.h"
#include "path_node_bindings.h"
#include "path_sector_traces.h"
#include "path_transitions.h"
#include "path_obstacles_and_smoothing.h"
#include "avoidance_search.h"
#include "actor_behavior.h"
#include "value_limits.h"

enum
{
	// Entry 0 of the heap stays unused and path_heap_push fills entries 1 to 1023. One more spare entry lies
	// before the hash table.
	k_path_lookup_heap_entry_count = k_path_search_maximum_nodes + 1,
	k_path_hash_table_size = 4096,
	k_path_reconstructed_maximum_steps = 40,
	k_path_maximum_collected_links = 10, /* of one route, up to three of which a zero-mask attempt saves for retries */
	k_path_maximum_outgoing_links = 64,
	k_path_quantized_cost_limit = 32767, /* The search rejects costs of this many tenths of a unit or more. */
	k_path_transition_steps = 2, /* the start and the end of a jump, a climb or a vertical move */
	k_empty_hash_byte = 0xff, /* fills the hash table with NONE */
	k_shoot_obstacle_request_priority = 3
};

// The hash table has 512 buckets of 8 slots. A full bucket runs over into the next one.
#define k_path_hash_bucket_mask 511
#define k_path_hash_bucket_stride 8
#define k_path_hash_table_mask 4095
// The surface of a wall sector faces along x or y instead of z.
#define k_sector_wall_mask (k_pathfinding_sector_up_positive_y_flag | k_pathfinding_sector_up_negative_y_flag | \
	k_pathfinding_sector_up_positive_x_flag | k_pathfinding_sector_up_negative_x_flag)
// The climb types that a climb link allows, in its transition_flags. The k_climb_marker_ flags in path.h are those
// that the character can use.
#define k_climb_link_0_flag 1
#define k_climb_link_1_flag 2
#define k_climb_link_2_flag 4
#define k_path_minimum_start_height -1000.0f
#define k_direction_lookahead_distance 0.8f
#define k_edge_clearance_radius_scale 1.2f
#define k_maximum_step_distance_squared 1600.0f /* 40 units from the start of the route */
#define k_shoot_obstacle_request_seconds 0.2f
#define k_path_cost_quantization_scale 10.0f
#define k_entry_proximity_squared 0.09f /* 0.3 units */
#define k_path_minimum_clearance_radius 0.2f
#define k_search_cutoff_minimum_distance 5.0f
#define k_search_cutoff_scale 10.0f
#define k_link_projection_minimum_length_squared 16.0f /* 4 units */

// What the caller asks of the search, s_path_source in path.h. can_cross_broken_surfaces and avoids_repeller are
// bytes there and bools here, to match the original's code.
struct s_path_input_view
{
	real radius;
	bool can_cross_broken_surfaces;
	byte unknown05[0xb];
	bool has_point;
	s_path_node_position point;
	long start_sector_index;
	bool repeller_valid;
	point3f repeller_point;
	long repeller_object_index;
	real repeller_radius;
	real repeller_weight;
	bool avoids_repeller;
	bool distance_limit_valid;
	byte unknown46[2];
	real distance_limit;
	real link_penalty;
};

CHECK_SIZE(s_path_input_view, sizeof(s_path_source));
CHECK_OFFSET(s_path_input_view, point, offsetof(s_path_source, point));
CHECK_OFFSET(s_path_input_view, repeller_point, offsetof(s_path_source, repeller_point));

// The goal of the search as path_set_destination writes it into s_path_search_state.
// Without a goal the search still records routes and costs. path_estimate_distance
// uses them to estimate the distance and initial direction to a target.
struct s_path_destination_view
{
	byte unknown00[0x54];
	bool destination_valid;
	s_path_node_position destination;
	long destination_sector_index;
	real destination_radius;
};

/* A search node records a sector, the point where the path enters it and the costs so far.
   s_path_node_heap_view in path.h begins at heap_index instead. */
struct s_path_search_node
{
	short child; /* The next node toward a target. Only path_estimate_distance sets and reads it. */
	short parent; /* The node before this one on the route, NONE for the start. */
	long previous_sector_index; /* The parent's sector. */
	long sector_index;
	bool blocks_same_kind; /* From k_pathfinding_sector_blocks_same_kind_flag. */
	bool is_wall_sector;
	bool uses_entry_position; /* A link whose start is over 0.3 units from this entry needs a separate node. */
	byte unknown0f;
	s_path_link_target target; /* The link that leads here: an edge with type NONE, or a link of the level. */
	s_path_node_position entry_point;
	real entry_distance; /* From the parent's entry point. */
	real repeller_distance; /* Closest sample inside the repeller's radius so far, or FLT_MAX. Unused without one. */
	real path_distance; /* Length of the route so far. */
	real cost; /* path_distance with the additions for the repeller and for special moves. */
	real estimated_cost; /* cost plus the straight distance to the goal, if there is one. */
	short quantized_cost; /* estimated_cost in tenths, truncated. */
	short depth; /* Index of this node's step in the route. A move with two endpoints advances it by two. */
	short heap_index; /* NONE when the node is off the heap. */
	short unknown42;
};

CHECK_SIZE(s_path_search_node, sizeof(s_path_node_heap_view));
CHECK_OFFSET(s_path_search_node, heap_index, 0x40);

// The nodes of a search and two ways to find them. The heap holds the open nodes, those the search has yet to
// explore, by estimated cost in tenths of a unit. The hash table finds nodes by sector and keeps the explored ones too.
struct s_path_lookup_view
{
	byte unknown00[0xb0];
	s_path_search_node nodes[k_path_search_maximum_nodes];
	short heap_count;
	s_path_heap_entry heap[k_path_lookup_heap_entry_count];
	short hash_table[k_path_hash_table_size];
};

CHECK_OFFSET(s_path_search_state, last_node_heap_index, 0x110ac);
CHECK_OFFSET(s_path_lookup_view, heap_count, offsetof(s_path_search_state, heap_count));
CHECK_OFFSET(s_path_lookup_view, hash_table, 0x120b6);

/* A way out of a sector. It gives the next sector and the segment along which the search can enter it. It leads over
   an edge of the sector's boundary or comes from one of the links that the level stores for the sector
   (s_pathfinding_link), such as a jump or a climb. */
struct s_path_link_view
{
	long sector_index;
	short sector_flags;
	short unknown06;
	s_path_link_target target; /* The edge, with type NONE, or the stored link. */
	s_path_node_position point; /* One end of the segment. */
	vector3f vector; /* From point to the other end, zero for a climb or a vertical move. */
	bool requires_clearance;
	bool is_stored_link; /* Not an edge of the boundary. Such a link is spared the test of its width. */
	bool uses_entry_position;
};

// The node closest to the goal so far, which serves as the fallback if the search misses the goal sector.
// The start is the first one. Only a positive goal radius lets a nearer entry replace it. distance is the remaining
// distance to the goal. estimated_cost adds that distance to the cost of reaching the node.
// Taking a goal sector node off the heap records the goal and zero distance but leaves estimated_cost unchanged.
struct s_path_closest_view
{
	byte unknown00[0x90];
	short node_index;
	short unknown92;
	real distance;
	real estimated_cost;
	s_path_node_position point;
};

CHECK_OFFSET(s_path_closest_view, node_index, offsetof(s_path_search_state, closest_node_index));
CHECK_OFFSET(s_path_closest_view, distance, 0x94);
CHECK_OFFSET(s_path_closest_view, estimated_cost, 0x98);
CHECK_OFFSET(s_path_closest_view, point, 0x9c);

// An edge between two sectors, s_pathfinding_edge in pathfinding_surfaces.h. path_collect_outgoing_links reads the
// low byte of its flags as signed to match the original's stack layout.
// With k_pathfinding_edge_requires_clearance_bit a boundary edge must be as long as the actor is wide, taking its radius
// as at least 0.2 units. A retry can leave such an edge out.
struct s_path_edge_view
{
	word vertices[k_pathfinding_edge_vertex_count];
	signed char flags;
	byte unknown05[3];
	word next_edges[k_pathfinding_edge_side_count];
	word sector_indices[k_pathfinding_edge_side_count];
};
CHECK_SIZE(s_path_edge_view, sizeof(s_pathfinding_edge));
CHECK_OFFSET(s_path_edge_view, flags, offsetof(s_pathfinding_edge, flag_bytes));

// The route that path_finalize_actor_route writes, for an actor at s_actor_view::has_valid_path. The count is signed
// and the index unsigned here. s_flight_path_result and s_actor_route_view are the same bytes with a Boolean index.
// blocking_object_index and obstacle_action name an obstacle that remains on the route and how to deal with it, or
// NONE. An actor that ignores obstacles leaves both untouched.
struct s_path_result_view
{
	bool has_valid_path;
	s_path_node_position path_destination;
	long path_destination_sector_index;
	real path_destination_gap;
	s_path_node_position path_start;
	bool is_path_complete;
	signed char path_count;
	byte path_index;
	s_actor_point_entry path_entries[k_actor_path_step_count];
	long blocking_object_index;
	short obstacle_action;
	bool is_goal_obstructed;
	s_path_link_exclusions link_exclusions;
};
CHECK_OFFSET(s_path_result_view, path_entries, 0x30);
CHECK_SIZE(s_path_result_view, 0xc4);

PRIVATE short path_collect_outgoing_links(s_pathfinding_data const *pathfinding,
	s_path_search_node const *node, s_path_link_view *links, s_path_search_state const *state);
PRIVATE bool path_expand_open_nodes(s_path_search_state *state);
PRIVATE void path_heap_sift_down(s_path_search_state *state, short index);
PRIVATE real path_segment_cost_modifier(s_path_search_state const *state, s_path_node_position const *start,
	point3f const *end, real *distance_out);

PRIVATE void path_heap_sift_up(s_path_search_state *state, short index);
PRIVATE void path_heap_push(s_path_search_state *state, short node_index, short cost);
// Picks the point on a segment where the search measures distance to the repeller.
// The call in path_estimate_distance stays out of line to match the original's code.
PRIVATE __declspec(noinline) void path_repeller_sample_segment(point3f const *repeller,
	point3f const *start, point3f const *end, point3f *out);

// Sets the point where the search starts and the sector that contains it.
// @retail 0x270590
void path_source_assign_origin(s_path_source *source, s_path_node_position const *point, long sector_index)
{
	source->has_point = true;
	source->point = *point;
	source->start_sector_index = sector_index;
}

// Sets the repeller, a point that routes tend to avoid. The search samples one point of each segment. If that lies
// inside the radius, the segment's length counts up to 1 + weight times, before any link penalty.
// avoids_repeller also makes the repeller an obstacle for walking steps, which an ordinary retry of the detour
// search can ignore.
// @retail 0x2705c0
void path_source_set_repeller(s_path_source *source, point3f const *point,
	real radius, long object_index, real weight, bool avoids_repeller)
{
	s_path_input_view *input = (s_path_input_view *)source;
	input->repeller_valid = true;
	input->repeller_point = *point;
	input->repeller_object_index = object_index;
	input->repeller_radius = radius;
	input->repeller_weight = weight;
	input->avoids_repeller = avoids_repeller;
}

// Returns whether this attempt leaves out the edge: whether it is one of the saved ordinary links and its bit in the
// exclusion mask is set.
// @retail 0x270600
PRIVATE bool path_edge_is_excluded(long edge_index, s_path_link_exclusions const *link_exclusions)
{
	// A second pointer to the same record, as in the original.
	s_path_link_exclusions const *view = link_exclusions;
	bool result = false;
	for (short i = 0; i < view->saved_link_count; i++)
	{
		if (view->saved_links[i].type == NONE &&
			view->saved_links[i].index == edge_index && (view->exclusion_mask & (1 << i)))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Finds where the last straight stretch of the route to a target begins. Walks back along the route from the target's
// sector as long as the points share the target's binding and the horizontal line from the target to them is clear.
// is_path_start tells whether the walk came back to the start. Returns false and leaves both outputs unchanged if the
// search found no way into the sector. The lines may cross links that this attempt leaves out.
// @retail 0x270640
PRIVATE bool path_find_approach_point(s_path_search_state *state, s_path_node_position const *target_point,
	long sector_index, bool *is_path_start, s_path_node_position *approach_point_out)
{
	short index = path_find_search_node(state, sector_index);
	bool result = false;
	if (index != NONE)
	{
		s_path_lookup_view *lookup = (s_path_lookup_view *)state;
		s_path_search_node *node = &lookup->nodes[index];
		while (node->parent != NONE)
		{
			s_path_search_node *parent = &lookup->nodes[node->parent];
			if (target_point->binding_index != parent->entry_point.binding_index)
			{
				break;
			}
			s_path_trace_result trace;
			if (path_trace_horizontal_segment(state->pathfinding, target_point, sector_index,
				&parent->entry_point, parent->sector_index, 0, &trace))
			{
				break;
			}
			node = &lookup->nodes[node->parent];
		}
		if (node->parent == NONE)
		{
			*is_path_start = true;
			*approach_point_out = state->source.point;
		}
		else
		{
			*is_path_start = false;
			*approach_point_out = node->entry_point;
		}
		result = true;
	}
	return result;
}

// Measures the route from the start to the target. Returns true if the search found a way into the target's sector.
// buffer holds the s_path_search_state. The last two arguments are optional addresses passed as longs.
// One receives the closest distance to the repeller, zero without one. Samples outside its radius count only on the
// final segment. The other receives the direction to set out in. It aims at the first entry at least 0.8 units
// along the route, or at the target if that entry is the last or the route runs out sooner. It can skip the first turn.
// Failure gives FLT_MAX for both distances and a zero direction.
// @retail 0x270750
bool path_estimate_distance(byte *buffer, long sector_index, s_actor_point_target const *target,
	real *distance, long repeller_distance_out, long direction_out)
{
	s_path_search_state *state = (s_path_search_state *)buffer;
	s_path_source *input = &state->source;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	real *repeller_distance = (real *)repeller_distance_out;
	vector3f *direction = (vector3f *)direction_out;
	bool result = false;
	short index = path_find_search_node(state, sector_index);
	if (index != NONE)
	{
		// Include the final segment in the route length and minimum repeller distance.
		s_path_search_node *node = &lookup->nodes[index];
		real path_distance = path_point_distance(&node->entry_point, target) + node->path_distance;
		real closest_distance;
		if (input->repeller_valid)
		{
			point3f start_point, end_point, sample_point;
			path_point_get_world_position(&node->entry_point, &start_point);
			path_point_get_world_position(target, &end_point);
			point3f const *repeller = &input->repeller_point;
			// Earlier segments contribute only samples strictly inside the repeller radius.
			path_repeller_sample_segment(repeller, &start_point, &end_point, &sample_point);
			vector3f delta;
			vector3d_from_points3d(repeller, &sample_point, &delta);
			closest_distance = (real)sqrt(delta.j * delta.j + delta.i * delta.i + delta.k * delta.k);
			if (closest_distance > node->repeller_distance)
				closest_distance = node->repeller_distance;
		}
		else
		{
			closest_distance = 0.0f;
		}
		if (repeller_distance)
		{
			*repeller_distance = closest_distance;
		}
		*distance = path_distance;
		result = true;
		if (direction)
		{
			// Link the route forward from the start so the direction walk can follow it.
			short child = NONE;
			short current = index;
			real lookahead_distance = 0.0f;
			do
			{
				node = &lookup->nodes[current];
				node->child = child;
				child = current;
				current = node->parent;
			}
			while (current != NONE);

			// Aim at the first entry at least 0.8 units along the route. If that entry is the last
			// or the route runs out sooner, aim at the target itself.
			current = child;
			while (current != NONE && lookahead_distance < k_direction_lookahead_distance)
			{
				node = &lookup->nodes[current];
				current = node->child;
				lookahead_distance += node->entry_distance;
			}
			s_path_node_position const *end = current == NONE ? target : &node->entry_point;
			path_point_vector_between(&input->point, end, direction);
			vector3f_normalize_get_length(direction);
		}
	}
	else
	{
		if (repeller_distance)
		{
			*repeller_distance = FLT_MAX;
		}
		if (direction)
		{
			*direction = *g_real_math_zero_vector3d;
		}
		*distance = FLT_MAX;
	}
	return result;
}

// Writes the route to a node as steps in travel order and returns their count. The node is one in the goal sector
// or the fallback. Also collects up to maximum_links links, going back from that end, that a retry can leave out:
// special moves and edges that require clearance. Links beyond the step limit count too.
// A route cut at that limit or after the first edge crossing over 40 units from the start keeps the steps near the
// start and is incomplete. Special moves can change a node's entry point and its parent's sector.
// @retail 0x270d90
PRIVATE short path_reconstruct_steps(long actor_index, s_path_search_state *state,
	s_path_result_view const *result, short node_index, short maximum_steps,
	s_actor_point_entry *steps, bool *complete_out, short *link_count_out,
	s_path_link_target *links, short maximum_links)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	s_path_source const *input = &state->source;
	long edge_indices[k_path_reconstructed_maximum_steps];
	short child_index = NONE;
	s_path_search_node *child = NULL;
	bool complete = true;
	short link_count = 0;
	s_path_search_node *node = &lookup->nodes[node_index];
	// The number of steps to clear is reused as the scan index to match the original's code.
	short index = MIN(node->depth + 1, maximum_steps);
	for (short i = 0; i < index; i++)
	{
		edge_indices[i] = NONE;
		steps[i].type = NONE;
		steps[i].link_index = NONE;
		steps[i].unused_step_value = 0;
	}

	// Walk parents back to the start, saving excludable links and filling steps in route order.
	short count = 0;
	while (node_index != NONE)
	{
		node = &lookup->nodes[node_index];
		if (link_count < maximum_links)
		{
			s_pathfinding_data const *pathfinding = state->pathfinding;
			bool can_exclude = false;
			if (node->target.type != NONE)
				can_exclude = true;
			else if (node->target.index >= 0 && node->target.index < pathfinding->edge_count)
				// The original reads the low byte as signed. Its sign bit marks edges a retry can skip.
				can_exclude = TEST_FIELD_BIT(((dword)(signed char)pathfinding->edges[node->target.index].flag_bytes[0] >>
					k_pathfinding_edge_requires_clearance_bit) & 1);
			if (can_exclude)
			{
				memcpy(&links[link_count], &node->target, sizeof(*links));
				link_count++;
			}
		}
		if (node->depth >= maximum_steps)
		{
			complete = false;
		}
		else
		{
			bool needs_transition = false;
			if (count == 0)
				count = node->depth + 1;
			steps[node->depth].sector_index = node->sector_index;
			if (child_index == NONE)
				steps[node->depth].point = result->path_destination;
			else
			{
				// The exit from this sector is the entry to its child on the route.
				steps[node->depth].point = child->entry_point;
				if (child->target.type == NONE)
					edge_indices[node->depth] = child->target.index;
			}

			// Only mode 0 vertical moves get separate endpoints like jumps and climbs.
			// The transition treats vertical_mode as an unsigned word, as in s_pathfinding_move_link_view.
			if (node->target.type == _pathfinding_link_vertical &&
				(word)state->pathfinding->links[node->target.index].vertical_mode ==
					_vertical_with_endpoints)
				needs_transition = true;
			if (node->target.type == _pathfinding_link_jump || node->target.type == _pathfinding_link_perch_jump ||
				node->target.type == _pathfinding_link_climb || needs_transition)
			{
				s_path_search_node *parent = &lookup->nodes[node->parent];
				steps[node->depth - 1].type = node->target.type;
				steps[node->depth - 1].link_index = (short)node->target.index;
				// The end goes into the reserved step. The start replaces this node's entry point
				// so the next pass through the loop copies it into the parent's step.
				path_build_transition_endpoints(actor_index, &node->entry_point, state, state->pathfinding,
					node->target.index, &parent->entry_point, parent->sector_index, &parent->sector_index,
					&steps[node->depth - 1].point, &steps[node->depth - 1].sector_index);
			}
			else if (node->target.type == _pathfinding_link_vertical)
			{
				steps[node->depth - 1].type = node->target.type;
				steps[node->depth - 1].link_index = (short)node->target.index;
			}
		}
		child_index = node_index;
		child = node;
		node_index = node->parent;
	}

	// On edges longer than 2.4 radii, move the crossing as close as possible to the previous
	// point while staying at least 1.2 radii from both ends.
	real margin = input->radius * k_edge_clearance_radius_scale;
	for (index = 0; index < count; index++)
	{
		long edge_index = edge_indices[index];
		if (edge_index >= 0 && edge_index < state->pathfinding->edge_count &&
			edge_index != (word)NONE)
		{
			s_path_node_position const *previous_point = index > 0 ? &steps[index - 1].point : &input->point;
			s_pathfinding_edge const *edge = &state->pathfinding->edges[edge_index];
			s_path_node_position *point = &steps[index].point;
			/* The words are unsigned, so this test is always true. Kept as the original has it. */
			if ((long)edge->vertices[0] != NONE && (long)edge->vertices[1] != NONE)
			{
				point3f const *first_vertex = &state->pathfinding->vertices[edge->vertices[0]];
				point3f const *second_vertex = &state->pathfinding->vertices[edge->vertices[1]];
				vector3f edge_vector;
				vector3d_from_points3d(first_vertex, second_vertex, &edge_vector);
				vector3f offset;
				vector3d_from_points3d(first_vertex, &previous_point->point, &offset);
				real length = vector3f_normalize_get_length(&edge_vector);
				if (length > margin * 2.0f)
				{
					real projection = dot3f(&offset, &edge_vector);
					if (margin > projection)
						projection = margin;
					else if (projection > length - margin)
						projection = length - margin;
					// The vector helper adds the offset along the edge to the vertex coordinates.
					vector3f_add_scaled((vector3f const *)first_vertex, &edge_vector, projection, (vector3f *)&point->point);
				}
			}

			// Truncate the route after the first edge crossing beyond 40 units from the start.
			real distance_squared;
			s_path_node_position const *origin = &input->point;
			if (origin->binding_index == point->binding_index)
			{
				vector3f delta;
				vector3d_from_points3d(&origin->point, &point->point, &delta);
				distance_squared = length_sq3f(&delta);
			}
			else
			{
				point3f start, end;
				if (origin->binding_index != NONE)
				{
					if (!path_node_point_to_world(origin->binding_index, &origin->point, &start))
						start = origin->point;
				}
				else
				{
					start = origin->point;
				}
				if (point->binding_index != NONE)
				{
					if (!path_node_point_to_world(point->binding_index, &point->point, &end))
						end = point->point;
				}
				else
				{
					end = point->point;
				}
				vector3f delta;
				vector3d_from_points3d(&start, &end, &delta);
				distance_squared = length_sq3f(&delta);
			}
			if (distance_squared > k_maximum_step_distance_squared && index < count - 1)
			{
				count = index + 1;
				complete = false;
			}
		}
	}
	if (complete_out)
		*complete_out = complete;
	if (link_count_out)
		*link_count_out = link_count;
	return count;
}

// Turns a finished search into the route the actor follows, up to four steps without needless turns. Returns true
// for a usable route, even a partial one, and false without a goal.
// If the search found no way into the goal sector, the fallback must lie strictly inside the goal radius.
// Success can leave an obstacle to handle. If no way around the obstacles is found, the exclusion mask advances
// for the next attempt, wrapping after 32.
// @retail 0x270930
bool path_finalize_actor_route(long actor_index, s_path_search_state *state, s_path_result_view *result)
{
	s_actor_view *actor = NULL;
	if (actor_index != NONE)
		actor = (s_actor_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * (long)sizeof(s_actor_view));
	s_path_source const *input = &state->source;
	s_path_destination_view const *destination = (s_path_destination_view *)state;
	s_path_closest_view const *closest = (s_path_closest_view *)state;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	result->has_valid_path = false;
	result->link_exclusions = state->link_exclusions;
	result->is_goal_obstructed = false;

	// Any node in the goal sector comes before a fallback inside the goal radius, even one still on the heap.
	if (destination->destination_valid)
	{
		short index = path_find_search_node(state, destination->destination_sector_index);
		if (index != NONE)
		{
			// The point, its sector and a distance follow each other in both records.
			memcpy(&result->path_destination, &destination->destination,
				sizeof(destination->destination) + sizeof(destination->destination_sector_index) +
				sizeof(destination->destination_radius));
			result->path_destination_gap = 0.0f;
		}
		else if (destination->destination_radius > closest->distance)
		{
			index = closest->node_index;
			result->path_destination = closest->point;
			result->path_destination_sector_index = lookup->nodes[index].sector_index;
			result->path_destination_gap = closest->distance;
		}
		if (index != NONE)
		{
			// Smoothing reduces the route to at most four steps.
			s_actor_point_entry reconstructed_route[k_path_reconstructed_maximum_steps],
				simplified_route[k_actor_path_step_count], final_steps[k_actor_path_step_count];
			s_path_link_target links[k_path_maximum_collected_links];
			short smoothed_count = 0, final_count = 0, link_count = 0;
			bool complete = true, success = true;
			short raw_count = path_reconstruct_steps(actor_index, state, result, index, k_path_reconstructed_maximum_steps,
				reconstructed_route, &complete, &link_count, links, k_path_maximum_collected_links);
			path_smooth_steps(state, raw_count, reconstructed_route, &smoothed_count, simplified_route, &complete);

			// Actors that ignore obstacles can use the smoothed steps directly.
			if (actor && actor->ignores_obstacles)
			{
				final_count = smoothed_count > k_actor_path_step_count ? k_actor_path_step_count : smoothed_count;
				memcpy(final_steps, simplified_route, final_count * sizeof(*final_steps));
			}
			else
			{
				long object_index = NONE, obstacle_action = NONE;
				// Forced avoidance lets an actor on foot get over obstacles even when it is calm. If it can shoot, a retry
				// can also plan through obstacles it can destroy in the group that blocks the way. The mask bit above the
				// saved links asks for it.
				bool force_avoidance = state->forces_obstacle_avoidance;
				if (!force_avoidance && result->link_exclusions.exclusion_mask > 0)
					force_avoidance = (result->link_exclusions.exclusion_mask /
						(1 << (byte)result->link_exclusions.saved_link_count)) % 2 == 1;
				// The helper writes only the low 16 bits of obstacle_action.
				success = avoidance_build_path_steps(actor_index, state, smoothed_count, simplified_route, force_avoidance,
					&final_count, final_steps, &complete, &object_index, (short *)&obstacle_action, &result->is_goal_obstructed);
				if (success)
				{
					result->blocking_object_index = object_index;
					result->obstacle_action = (short)obstacle_action;

					// For a short time the actor's behaviors can choose to shoot the obstacle. The queue can turn the
					// request down, and the route stands either way.
					if (object_index != NONE && actor_index != NONE && (short)obstacle_action == _obstacle_shoot)
					{
						real duration = (real)g_game_time_globals->ticks_per_second * k_shoot_obstacle_request_seconds;
						long ticks;
						__asm { fld duration }
						__asm { fistp ticks }
						actor_behavior_queue_request(actor_index, _behavior_shoot_obstacle, (short)ticks,
							k_shoot_obstacle_request_priority, _behavior_top, _behavior_cover_group, _insertion_after);
					}
				}
				else
				{
					result->blocking_object_index = NONE;
					result->obstacle_action = NONE;
				}
			}

			// An attempt with a zero mask saves up to three of the collected links for retries: the one nearest the goal,
			// the last one collected and the middle one. Avoidance need not have succeeded.
			if (result->link_exclusions.exclusion_mask == 0)
			{
				s_path_link_exclusions *link_exclusions = &result->link_exclusions;
				if (link_count > 0)
					link_exclusions->saved_links[0] = links[0];
				if (link_count > 1)
					link_exclusions->saved_links[1] = links[link_count - 1];
				if (link_count > 2)
					link_exclusions->saved_links[2] = links[link_count / 2];
				link_exclusions->saved_link_count = link_count < 0 ? 0 :
					link_count > k_path_saved_link_count ? k_path_saved_link_count : link_count;
			}

			// A partial route keeps the destination chosen above. A complete one ends at its last step, or at the start
			// if it has no steps.
			if (success)
			{
				result->is_path_complete = complete;
				result->path_count = (signed char)final_count;
				result->has_valid_path = true;
				result->path_index = 0;
				result->path_start = input->point;
				memcpy(result->path_entries, final_steps, final_count * sizeof(*final_steps));
				if (result->is_path_complete)
				{
					if (result->path_count > 0)
					{
						result->path_destination = result->path_entries[result->path_count - 1].point;
						result->path_destination_sector_index = result->path_entries[result->path_count - 1].sector_index;
					}
					else
					{
						result->path_destination = input->point;
						result->path_destination_sector_index = input->start_sector_index;
					}
					result->path_destination_gap = path_point_distance(&result->path_destination, &destination->destination);
					return result->has_valid_path;
				}
			}
			else if (++result->link_exclusions.exclusion_mask > k_last_path_exclusion_mask)
				result->link_exclusions.exclusion_mask = 0;
		}
	}
	return result->has_valid_path;
}

// Sets the goal point, its sector and the radius for accepting a nearby point. A search that has already run keeps its
// nodes and its fallback. If the search misses the goal sector, it accepts a fallback at or inside the radius.
// path_finalize_actor_route requires the fallback to be strictly inside the radius.
// @retail 0x2713c0
void path_set_destination(s_path_search_state *state, s_path_node_position const *point,
	long sector_index, real radius)
{
	s_path_destination_view *destination = (s_path_destination_view *)state;
	destination->destination_valid = true;
	destination->destination = *point;
	destination->destination_sector_index = sector_index;
	destination->destination_radius = radius;
}

// Makes the start the first node of the search and returns true if it can.
// This requires pathfinding data, a valid starting sector and a starting height above -1000.
// The search stores the initial cost in a short, so any goal must be less than 32767 tenths of a unit away.
// @retail 0x2713f0
PRIVATE bool path_search_seed(s_path_search_state *state)
{
	s_path_source *input = &state->source;
	s_path_destination_view *destination = (s_path_destination_view *)state;
	bool result = false;
	if (!state->pathfinding)
	{
		return false;
	}
	// Reject an invalid starting sector before indexing the sector table.
	long sector_count = state->pathfinding->sector_count;
	if (input->start_sector_index >= 0 && input->start_sector_index < sector_count &&
		input->point.point.z > k_path_minimum_start_height)
	{
		real distance;
		long quantized_cost;
		if (destination->destination_valid)
		{
			distance = path_point_distance(&input->point, &destination->destination);
			quantized_cost = (long)(distance * k_path_cost_quantization_scale);
		}
		else
		{
			distance = 0.0f;
			quantized_cost = 0;
		}

		// The first node has no incoming link or travel cost.
		if (quantized_cost < k_path_quantized_cost_limit)
		{
			s_pathfinding_sector *sector = &state->pathfinding->sectors[input->start_sector_index];
			short index = state->node_count++;
			s_path_lookup_view *lookup = (s_path_lookup_view *)state;
			s_path_search_node *node = &lookup->nodes[index];
			node->parent = NONE;
			node->previous_sector_index = NONE;
			node->sector_index = input->start_sector_index;
			node->entry_point = input->point;
			node->entry_distance = 0.0f;
			node->path_distance = 0.0f;
			node->repeller_distance = FLT_MAX;
			node->cost = 0.0f;
			node->estimated_cost = distance;
			node->quantized_cost = (short)quantized_cost;
			node->depth = 0;
			node->blocks_same_kind = (sector->flags >> k_pathfinding_sector_blocks_same_kind_bit) & 1;
			node->is_wall_sector = (sector->flags & k_sector_wall_mask) != 0;
			node->uses_entry_position = false;
			node->target.type = NONE;
			node->target.index = NONE;

			// The start is the first fallback.
			if (destination->destination_valid)
			{
				state->closest_node_index = index;
				((s_path_closest_view *)state)->distance = distance;
				((s_path_closest_view *)state)->point = input->point;
				((s_path_closest_view *)state)->estimated_cost = distance;
			}
			lookup->hash_table[(node->sector_index & k_path_hash_bucket_mask) * k_path_hash_bucket_stride] = index;
			path_heap_push(state, index, (short)quantized_cost);
			result = true;
		}
	}
	return result;
}

// Runs the search in buffer, an s_path_search_state. Returns true if it comes within the goal radius, or if it starts
// without a goal. Taking a node of the goal sector off the heap counts as distance zero. Just finding one does not.
// Failure changes the exclusion mask from 0 to 32, which excludes nothing, or from 32 back to 0.
// Any other valid mask increases by one. The step from 0 to 32 skips the retries that leave out links.
// Some behaviors take a mask of 32 as the sign to give up the goal.
// @retail 0x2715a0
bool path_search_run(byte *buffer)
{
	s_path_search_state *state = (s_path_search_state *)buffer;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	s_path_closest_view *closest = (s_path_closest_view *)state;
	bool result = false;
	state->node_count = 0;
	state->heap_count = k_path_heap_root;
	memset(lookup->hash_table, k_empty_hash_byte, sizeof(lookup->hash_table));
	closest->node_index = NONE;
	closest->distance = FLT_MAX;
	closest->estimated_cost = FLT_MAX;
	if (path_search_seed(state))
	{
		result = path_expand_open_nodes(state);
	}
	if (!result)
	{
		if (state->link_exclusions.exclusion_mask == 0)
		{
			state->link_exclusions.exclusion_mask = k_last_path_exclusion_mask;
		}
		else
		{
			s_path_link_exclusions *link_exclusions = &state->link_exclusions;
			if (++link_exclusions->exclusion_mask > k_last_path_exclusion_mask)
			{
				link_exclusions->exclusion_mask = 0;
			}
		}
	}
	return result;
}

/* Takes the open node with the lowest estimated cost off the heap and returns its index, or NONE if the heap is empty. */
static __forceinline short path_heap_pop(s_path_search_state *state)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	if (state->heap_count <= k_path_heap_root)
	{
		return NONE;
	}
	short index = state->heap[k_path_heap_root].node;
	// The full node array includes node 1023. The shifted array in state ends one node earlier.
	lookup->nodes[index].heap_index = NONE;
	if (--state->heap_count > k_path_heap_root)
	{
		state->heap[k_path_heap_root] = state->heap[state->heap_count];
		path_heap_sift_down(state, k_path_heap_root);
	}
	return index;
}

/* Returns whether a node of the search stands for the place that the link leads to. The sector must match. If either
   uses_entry_position flag is set, the stored entry point must also lie within 0.3 units of the start of the link
   segment. */
static __forceinline bool path_node_matches_link(s_path_search_node const *candidate, s_path_link_view const *link)
{
	if (candidate->sector_index != link->sector_index)
	{
		return false;
	}
	if (!candidate->uses_entry_position && !link->uses_entry_position)
	{
		return true;
	}
	real dx = candidate->entry_point.point.x - link->point.point.x;
	real dy = candidate->entry_point.point.y - link->point.point.y;
	real dz = candidate->entry_point.point.z - link->point.point.z;
	real distance_squared = dx * dx;
	distance_squared += dz * dz;
	distance_squared += dy * dy;
	if (distance_squared > k_entry_proximity_squared)
	{
		return false;
	}
	return true;
}

/* Picks the node that records where a link leads and returns its index, or NONE to drop the link. If the place already
   has a node, the first match is used, but only while it is open, still on the heap, and only if the link lowers its
   estimated cost in whole tenths (quantized_cost). A closed match or a cost that does not improve it gives NONE.
   With no match, the search adds a node if fewer than 1024 exist. Otherwise it returns NONE. */
static __forceinline short path_link_child_node(s_path_search_state *state, s_path_link_view const *link,
	long quantized_cost)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	short result = NONE;
	short hash = (short)((link->sector_index & k_path_hash_bucket_mask) * k_path_hash_bucket_stride);
	short next = lookup->hash_table[hash];
	while (next != NONE)
	{
		s_path_search_node *candidate = &lookup->nodes[next];
		if (path_node_matches_link(candidate, link))
		{
			if (quantized_cost < candidate->quantized_cost && candidate->heap_index != NONE)
			{
				result = next;
			}
			return result;
		}
		hash = (short)((hash + 1) & k_path_hash_table_mask);
		next = lookup->hash_table[hash];
	}
	if (state->node_count < k_path_search_maximum_nodes)
	{
		result = state->node_count++;
		lookup->hash_table[hash] = result;
		lookup->nodes[result].heap_index = NONE;
	}
	return result;
}

/* Explores the sectors around the start, always from the open node with the lowest estimated cost, and records the
   ways into their neighbors. Stops when a node of the goal sector comes off the heap, when no open node is left or
   when the estimated cost passes a cutoff based on the node closest to the goal. Returns true if that node is within
   the goal radius or if there is no goal. */
// @retail 0x271630
PRIVATE bool path_expand_open_nodes(s_path_search_state *state)
{
	s_path_input_view *input = (s_path_input_view *)&state->source;
	s_path_destination_view *destination = (s_path_destination_view *)state;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	s_path_closest_view *closest = (s_path_closest_view *)state;
	s_path_link_exclusions *link_exclusions = &state->link_exclusions;
	real radius = k_path_minimum_clearance_radius > input->radius ? k_path_minimum_clearance_radius : input->radius;
	// The no-goal return value stays in memory across the search loop to match the original's code.
	bool volatile result = true;
	real link_penalty = input->link_penalty;
	s_path_link_view links[k_path_maximum_outgoing_links];
	short index;
	while ((index = path_heap_pop(state)) != NONE)
	{
		s_path_search_node *node = &lookup->nodes[index];

		// The search ends when a node of the goal sector comes off the heap, not when it first finds a link there.
		// The cutoff is the closest node's estimated cost plus ten times its distance to the goal, taken as at least
		// 5 units.
		if (destination->destination_valid)
		{
			if (node->sector_index == destination->destination_sector_index)
			{
				closest->node_index = index;
				closest->distance = 0.0f;
				closest->point = destination->destination;
				break;
			}
			real limit = k_search_cutoff_minimum_distance > closest->distance ?
				k_search_cutoff_minimum_distance : closest->distance;
			if (node->estimated_cost > limit * k_search_cutoff_scale + closest->estimated_cost)
			{
				break;
			}
		}

		short count = path_collect_outgoing_links(state->pathfinding, node, links, state);
		for (short i = 0; i < count; ++i)
		{
			// A link straight back to the last sector is no use unless entry positions matter. The link must mark the
			// next sector as walkable. Jumps and vertical moves set that bit even for an unwalkable sector.
			// Two sectors with the blocks_same_kind flag do not connect.
			s_path_link_view *link = &links[i];
			if (link->sector_index == node->previous_sector_index && !link->uses_entry_position && !node->uses_entry_position)
			{
				continue;
			}
			if (!(link->sector_flags & k_pathfinding_sector_walkable_flag) ||
				(node->blocks_same_kind && (link->sector_flags & k_pathfinding_sector_blocks_same_kind_flag)))
			{
				continue;
			}

			// A retry can exclude individual links by type and index.
			bool blocked = false;
			if (state->link_exclusions.exclusion_mask > 0)
			{
				for (short j = 0; j < link_exclusions->saved_link_count; ++j)
				{
					if ((link_exclusions->exclusion_mask & (1 << j)) &&
						link->target.type == link_exclusions->saved_links[j].type &&
						link->target.index == link_exclusions->saved_links[j].index)
					{
						blocked = true;
						break;
					}
				}
			}
			if (blocked || (!input->can_cross_broken_surfaces && (link->sector_flags & k_pathfinding_sector_breakable_flag) &&
				pathfinding_sector_has_broken_surface(state->pathfinding,
					&state->pathfinding->sectors[link->sector_index])))
			{
				continue;
			}

			// A marked boundary edge must be as long as the actor is wide. Stored links are exempt.
			real length_squared = link->vector.i * link->vector.i +
				link->vector.j * link->vector.j + link->vector.k * link->vector.k;
			if (link->requires_clearance && !link->is_stored_link && (radius * 2.0f) * (radius * 2.0f) > length_squared)
			{
				continue;
			}
			// The path enters the sector at the middle of the link. The vector helper takes the coordinates as a vector,
			// here and below.
			s_path_node_position point;
			vector3f_add_scaled((vector3f const *)&link->point.point, &link->vector, 0.5f, (vector3f *)&point.point);
			point.binding_index = link->point.binding_index;

			// With a goal and a link longer than both four units and the diameter, the search projects the direction
			// to the goal onto the link, leaving a radius at each end. It uses world coordinates where available
			// for the direction to the goal and stored coordinates for the link.
			if (destination->destination_valid && length_squared > k_link_projection_minimum_length_squared &&
				length_squared > (radius * 2.0f) * (radius * 2.0f))
			{
				// The reference matches the original's code.
				real const &length = (real)sqrt(length_squared);
				vector3f to_destination;
				path_point_vector_between(&link->point, &destination->destination, &to_destination);
				real fraction = dot3f(&link->vector, &to_destination) / length_sq3f(&link->vector);
				real margin = radius / length;
				if (margin > fraction)
				{
					fraction = margin;
				}
				else if (fraction > 1.0f - margin)
				{
					fraction = 1.0f - margin;
				}
				vector3f_add_scaled((vector3f const *)&link->point.point, &link->vector, fraction, (vector3f *)&point.point);
			}

			// The segment costs its length, and more near the repeller. The penalty for special moves comes on top.
			real distance = path_point_distance(&node->entry_point, &point);
			real entry_distance = distance;
			real path_distance = distance + node->path_distance;
			real repeller_distance;
			real entry_cost;
			if (input->repeller_valid)
			{
				real weight = path_segment_cost_modifier(state, &node->entry_point, &point.point, &repeller_distance);
				entry_cost = (weight + 1.0f) * entry_distance;
				repeller_distance = node->repeller_distance > repeller_distance ?
					repeller_distance : node->repeller_distance;
			}
			else
			{
				repeller_distance = 0.0f;
				entry_cost = entry_distance;
			}
			if (link_penalty > 0.0f && link->target.type != NONE)
			{
				switch (link->target.type)
				{
				case _pathfinding_link_jump:
				case _pathfinding_link_vertical:
				case _pathfinding_link_climb:
				case _pathfinding_link_perch_jump:
					entry_cost += link_penalty;
					break;
				}
			}

			// The estimate adds the straight distance to the goal. It must stay below 32767 tenths to fit the heap.
			real cost = node->cost + entry_cost;
			real estimated_cost = cost;
			real destination_distance;
			if (destination->destination_valid)
			{
				destination_distance = path_point_distance(&point, &destination->destination);
				estimated_cost = destination_distance + cost;
			}
			long quantized_cost = (long)(estimated_cost * k_path_cost_quantization_scale);
			if (quantized_cost >= k_path_quantized_cost_limit ||
				(input->distance_limit_valid && path_distance > input->distance_limit))
			{
				continue;
			}

			// The new, cheaper way replaces whatever an open node had recorded.
			short child_index = path_link_child_node(state, link, quantized_cost);
			if (child_index == NONE)
			{
				continue;
			}
			s_path_search_node *child = &lookup->nodes[child_index];
			child->parent = index;
			child->previous_sector_index = node->sector_index;
			child->sector_index = link->sector_index;
			child->entry_point = point;
			child->entry_distance = entry_distance;
			child->repeller_distance = repeller_distance;
			child->path_distance = path_distance;
			child->cost = cost;
			child->estimated_cost = estimated_cost;
			child->quantized_cost = (short)quantized_cost;
			child->blocks_same_kind = ((dword)link->sector_flags >> k_pathfinding_sector_blocks_same_kind_bit) & 1;
			child->is_wall_sector = (link->sector_flags & k_sector_wall_mask) > 0;
			child->uses_entry_position = link->uses_entry_position;
			child->target = link->target;

			// Reserve two steps for moves that need separate start and end points.
			switch (child->target.type)
			{
			case _pathfinding_link_jump:
			case _pathfinding_link_climb:
			case _pathfinding_link_perch_jump:
				child->depth = node->depth + k_path_transition_steps;
				break;
			case _pathfinding_link_vertical:
				if (state->pathfinding->links[child->target.index].vertical_mode ==
					_vertical_with_endpoints)
				{
					child->depth = node->depth + k_path_transition_steps;
				}
				else
				{
					child->depth = node->depth + 1;
				}
				break;
			default:
				child->depth = node->depth + 1;
				break;
			}

			// A cheaper entry can only move up in the heap.
			if (child->heap_index == NONE)
			{
				path_heap_push(state, child_index, (short)quantized_cost);
			}
			else
			{
				state->heap[child->heap_index].cost = (short)quantized_cost;
				path_heap_sift_up(state, child->heap_index);
			}

			// The nearest entry becomes the fallback. With a zero goal radius the start remains it, and sets the cost
			// cutoff, unless a node of the goal sector comes off the heap.
			if (destination->destination_valid)
			{
				s_path_node_position entry_point = child->entry_point;
				if (destination->destination_radius > 0.0f && closest->distance > destination_distance)
				{
					closest->node_index = child_index;
					closest->distance = destination_distance;
					closest->point = entry_point;
					closest->estimated_cost = estimated_cost;
				}
			}
		}
	}
	if (destination->destination_valid)
	{
		if (destination->destination_radius >= closest->distance)
		{
			return true;
		}
		return false;
	}
	return result;
}

// Adds a node to the heap of open nodes by cost, its estimated cost in tenths. If the heap is full, the node stays in
// the hash table without a heap entry.
// @retail 0x271fd0
PRIVATE void path_heap_push(s_path_search_state *state, short node_index, short cost)
{
	short index = state->heap_count;
	if (index < k_path_search_maximum_nodes)
	{
		state->heap_count = index + 1;
		state->heap[index].node = node_index;
		state->heap[index].cost = cost;
		path_heap_sift_up(state, index);
	}
}

/* Collects the links that lead out of a node's sector and returns their count. Up to 64 links that the level stores
   for the sector come first. The boundary edges follow if the sector is walkable or if it is the start and has no
   link so far.
   The words of a stored link are unsigned, so the tests of the vertices against NONE never find one missing. The
   sectors have a second test, against NONE as a word. */
// @retail 0x272020
PRIVATE short path_collect_outgoing_links(s_pathfinding_data const *pathfinding,
	s_path_search_node const *node, s_path_link_view *links, s_path_search_state const *state)
{
	short count = 0;
	s_pathfinding_sector const *sectors = pathfinding->sectors;
	long sector_index = node->sector_index;
	short binding_index = node->entry_point.binding_index;

	// The stored links form a chain. Each bit of the settings allows the link type of that number.
	short stored_link_index = sectors[sector_index].first_link_index;
	if (pathfinding->link_count > 0 && stored_link_index != NONE)
	{
		do
		{
			if (count >= k_path_maximum_outgoing_links)
			{
				break;
			}
			// This view names the vertices and flags for each kind of move.
			s_pathfinding_move_link_view const *stored_link =
				(s_pathfinding_move_link_view const *)&pathfinding->links[stored_link_index];
			if (state->settings.flags & (1 << stored_link->type))
			{
				switch (stored_link->type)
				{
				case _pathfinding_link_edge:
				{
					// The link leads to the sector on the other side of the edge.
					long edge_index = stored_link->edge_index;
					s_path_edge_view const *edge = (s_path_edge_view const *)&pathfinding->edges[edge_index];
					word next_sector_index = edge->sector_indices[sector_index != edge->sector_indices[1]];
					if ((long)next_sector_index != NONE && next_sector_index != (word)NONE)
					{
						s_path_link_view *link = &links[count];
						link->sector_index = next_sector_index;
						link->target.index = edge_index;
						link->target.type = NONE;
						link->sector_flags = sectors[next_sector_index].flags;
						point3f const *first_vertex = &pathfinding->vertices[edge->vertices[0]];
						point3f const *second_vertex = &pathfinding->vertices[edge->vertices[1]];
						link->point.point = *first_vertex;
						link->point.binding_index = binding_index;
						vector3d_from_points3d(first_vertex, second_vertex, &link->vector);
						link->requires_clearance = ((dword)edge->flags >> k_pathfinding_edge_requires_clearance_bit) & 1;
						link->is_stored_link = true;
						link->uses_entry_position = false;
						++count;
					}
					break;
				}
				case _pathfinding_link_jump:
				case _pathfinding_link_perch_jump:
				{
					// As in the original, the unsigned vertex indices never compare equal to NONE.
					if ((long)stored_link->takeoff_start_vertex_index == NONE || (long)stored_link->takeoff_end_vertex_index == NONE ||
						(long)stored_link->landing_start_vertex_index == NONE || (long)stored_link->landing_end_vertex_index == NONE)
					{
						break;
					}
					// The actor and the link must have a jump height in common. The setting that skips this test does
					// not skip the trajectory test below.
					if (!state->settings.skips_jump_mask_overlap_test &&
						(state->settings.jump_type_mask & stored_link->jump_type_mask) <= 0)
					{
						break;
					}
					word next_sector_index = stored_link->jump_destination_sector;
					if ((long)next_sector_index == NONE || next_sector_index == (word)NONE)
					{
						break;
					}
					short sector_flags = sectors[next_sector_index].flags;

					// On a wall the route must have entered the sector within 0.3 units of the first takeoff vertex.
					if (node->is_wall_sector)
					{
						vector3f delta;
						vector3d_from_points3d(&pathfinding->vertices[stored_link->takeoff_start_vertex_index],
							&node->entry_point.point, &delta);
						if (delta.i * delta.i + delta.j * delta.j + delta.k * delta.k > k_entry_proximity_squared)
						{
							break;
						}
					}

					// Between different bindings the distance changes as objects move. Unless the link sets
					// k_skip_jump_feasibility_flag, the search tests the jump from the first takeoff vertex to the
					// first landing vertex in world space. A vertex whose conversion fails keeps its
					// stored coordinates. The actor's jump heights are tried from the lowest up to the lowest one that the
					// link allows.
					if (!(stored_link->transition_flags & k_skip_jump_feasibility_flag) &&
						stored_link->source_binding_index != stored_link->destination_binding_index)
					{
						point3f const *from_vertex = &pathfinding->vertices[stored_link->takeoff_start_vertex_index];
						point3f const *end_vertex = &pathfinding->vertices[stored_link->landing_start_vertex_index];
						point3f start, end;
						path_node_point_to_world(stored_link->source_binding_index, from_vertex, &start);
						path_node_point_to_world(stored_link->destination_binding_index, end_vertex, &end);
						bool traversable = false;
						for (short jump_type = 0; jump_type < k_jump_height_count; ++jump_type)
						{
							long bit = 1 << jump_type;
							if ((state->settings.jump_type_mask & bit) && path_is_jump_feasible(jump_type, &start, NULL, &end, NULL))
							{
								traversable = true;
								break;
							}
							if (bit & stored_link->jump_type_mask)
							{
								break;
							}
						}
						if (!traversable)
						{
							break;
						}
					}

					// The path enters the next sector along the landing segment. The added flag lets the search accept a
					// sector that is not walkable.
					point3f const *link_point = &pathfinding->vertices[stored_link->landing_start_vertex_index];
					point3f const *link_end = &pathfinding->vertices[stored_link->landing_end_vertex_index];
					s_path_link_view *link = &links[count];
					link->target.type = stored_link->type;
					link->target.index = stored_link_index;
					link->sector_index = stored_link->jump_destination_sector;
					link->requires_clearance = true;
					link->is_stored_link = true;
					link->sector_flags = sector_flags | k_pathfinding_sector_walkable_flag;
					link->point.point = *link_point;
					link->point.binding_index = stored_link->destination_binding_index;
					link->uses_entry_position = stored_link->type == _pathfinding_link_perch_jump;
					vector3d_from_points3d(link_point, link_end, &link->vector);
					++count;
					break;
				}
				case _pathfinding_link_vertical:
				{
					if ((long)stored_link->first_vertex == NONE || (long)stored_link->second_vertex == NONE)
					{
						break;
					}
					word next_sector_index = stored_link->destination_sector;
					if ((long)next_sector_index == NONE || next_sector_index == (word)NONE)
					{
						break;
					}
					point3f const *point = &pathfinding->vertices[stored_link->first_vertex];
					// In these two modes the route must have entered the sector within 0.3 units of the vertex, measured
					// horizontally.
					if (stored_link->vertical_mode == _vertical_near_entry || stored_link->vertical_mode == _vertical_exit)
					{
						real dx = node->entry_point.point.x - point->x;
						real dy = node->entry_point.point.y - point->y;
						if (dy * dy + dx * dx > k_entry_proximity_squared)
						{
							break;
						}
					}
					s_path_link_view *link = &links[count];
					link->target.index = stored_link_index;
					link->target.type = _pathfinding_link_vertical;
					link->sector_index = stored_link->destination_sector;
					link->sector_flags = sectors[link->sector_index].flags | k_pathfinding_sector_walkable_flag;
					link->point.point = *point;
					link->point.binding_index = binding_index;
					link->vector = *g_real_math_zero_vector3d;
					link->requires_clearance = true;
					link->is_stored_link = true;
					link->uses_entry_position = stored_link->vertical_mode == _vertical_distinct_entry;
					++count;
					break;
				}
				case _pathfinding_link_climb:
				{
					if ((long)stored_link->first_vertex == NONE || (long)stored_link->second_vertex == NONE ||
						(long)stored_link->climb_direction_vertex == NONE)
					{
						break;
					}
					word next_sector_index = stored_link->destination_sector;
					if ((long)next_sector_index == NONE || next_sector_index == (word)NONE)
					{
						break;
					}
					// The actor and the link must allow the same climb type.
					long marker_flags = state->settings.marker_flags;
					if (!(((marker_flags & k_climb_marker_0_flag) && (stored_link->transition_flags & k_climb_link_0_flag)) ||
						((marker_flags & k_climb_marker_1_flag) && (stored_link->transition_flags & k_climb_link_1_flag)) ||
						((marker_flags & k_climb_marker_2_flag) && (stored_link->transition_flags & k_climb_link_2_flag))))
					{
						break;
					}
					point3f const *point = &pathfinding->vertices[stored_link->second_vertex];
					s_path_link_view *link = &links[count];
					link->target.index = stored_link_index;
					link->target.type = _pathfinding_link_climb;
					link->sector_index = stored_link->destination_sector;
					link->sector_flags = sectors[link->sector_index].flags;
					link->point.point = *point;
					link->point.binding_index = binding_index;
					link->vector = *g_real_math_zero_vector3d;
					link->requires_clearance = true;
					link->is_stored_link = true;
					link->uses_entry_position = false;
					++count;
					break;
				}
				}
			}
			stored_link_index = stored_link->next;
		}
		while (stored_link_index != NONE);
	}
	/* The boundary edges form a ring around the sector. The limit is tested only for equality after each edge, so a
	   sector that gets here with 64 links goes past it if its first edge adds another. The original does the same. */
	if ((sectors[sector_index].flags & k_pathfinding_sector_walkable_flag) || (count == 0 && node->parent == NONE))
	{
		long edge_index = sectors[sector_index].first_edge;
		do
		{
			s_path_edge_view const *edge = (s_path_edge_view const *)&pathfinding->edges[edge_index];
			bool on_second_side = sector_index == edge->sector_indices[1];
			long next_sector_index = edge->sector_indices[!on_second_side];
			if (next_sector_index != NONE && next_sector_index != k_pathfinding_invalid_index)
			{
				s_path_link_view *link = &links[count];
				link->target.index = edge_index;
				link->sector_index = next_sector_index;
				link->target.type = NONE;
				link->sector_flags = sectors[next_sector_index].flags;
				link->requires_clearance = ((dword)edge->flags >> k_pathfinding_edge_requires_clearance_bit) & 1;
				link->is_stored_link = false;
				link->uses_entry_position = false;
				point3f const *first_vertex = &pathfinding->vertices[edge->vertices[0]];
				point3f const *second_vertex = &pathfinding->vertices[edge->vertices[1]];
				link->point.point = *first_vertex;
				link->point.binding_index = binding_index;
				vector3d_from_points3d(first_vertex, second_vertex, &link->vector);
				++count;
			}
			if (count == k_path_maximum_outgoing_links)
			{
				break;
			}
			edge_index = edge->next_edges[on_second_side];
		}
		while (edge_index != sectors[sector_index].first_edge);
	}
	return count;
}

// Finds the search node of a sector. Returns the first one, or NONE. Several nodes can have the same sector
// when the search distinguishes their entry points. This lookup ignores the entry point.
// @retail 0x272700
short path_find_search_node(s_path_search_state *state, long sector_index)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	short hash_index = (sector_index & k_path_hash_bucket_mask) * k_path_hash_bucket_stride;
	short result;
	do
	{
		result = lookup->hash_table[hash_index];
		hash_index = (hash_index + 1) & k_path_hash_table_mask;
	}
	while (result != NONE && lookup->nodes[result].sector_index != sector_index);
	return result;
}

// Returns the squared length of a vector. path_repeller_sample_segment needs the sum in this order to match the
// original's code.
static inline real squared_length_ijk(vector3f const *vector)
{
	real sum = vector->i * vector->i;
	sum += vector->j * vector->j;
	sum += vector->k * vector->k;
	return sum;
}

// Picks the point on the segment from which to measure distance to the repeller. As in the original, the offset runs
// from the repeller to the start, so the fraction has the opposite sign of the nearest point's. A fraction outside
// [0, 1] gives the end, so a segment that heads toward the repeller is measured at its end.
// A segment of zero length gives the start.
// @retail 0x272740
PRIVATE void path_repeller_sample_segment(point3f const *repeller,
	point3f const *start, point3f const *end, point3f *out)
{
	vector3f delta;
	vector3d_from_points3d(start, end, &delta);
	real length_squared = squared_length_ijk(&delta);
	if (length_squared > 0.0f)
	{
		vector3f offset;
		vector3d_from_points3d(repeller, start, &offset);
		real fraction = dot3f_jki(&offset, &delta) / length_squared;
		if (fraction < 0.0f || fraction > 1.0f)
		{
			*out = *end;
		}
		else
		{
			out->x = delta.i * fraction + start->x;
			out->y = delta.j * fraction + start->y;
			out->z = delta.k * fraction + start->z;
		}
	}
	else
	{
		*out = *start;
	}
}

// Returns the squared length of a vector, adding the vertical component first. path_segment_cost_modifier needs this
// order for the length of its segment to match the original's code.
static inline real squared_length_kij(vector3f const *vector)
{
	real sum = vector->k * vector->k;
	sum += vector->i * vector->i;
	sum += vector->j * vector->j;
	return sum;
}

// Returns how much the repeller adds to the segment's cost, as a multiple of its length. It is the full weight for a
// sample at the center and falls linearly to zero at the radius. A zero radius always gives zero.
// distance_out gets the distance of a sample inside the radius or FLT_MAX otherwise.
// It picks the sample as path_repeller_sample_segment does, in the coordinates of the start's binding.
// The search passes stored coordinates, but the original treats end as a world point. When both ends are
// local to the same moving object node, this converts end to the node's coordinates a second time.
// @retail 0x272810
PRIVATE real path_segment_cost_modifier(s_path_search_state const *state, s_path_node_position const *start,
	point3f const *end, real *distance_out)
{
	s_path_source const *input = &state->source;
	real weight = 0.0f;
	real distance = FLT_MAX;
	point3f local_end;
	point3f local_repeller;
	path_node_point_from_world(start->binding_index, end, &local_end);
	path_node_point_from_world(start->binding_index, &input->repeller_point, &local_repeller);
	vector3f delta;
	vector3d_from_points3d(&start->point, &local_end, &delta);
	real length_squared = squared_length_kij(&delta);
	point3f sample_point;
	if (length_squared > g_math_real_zero)
	{
		vector3f offset;
		vector3d_from_points3d(&local_repeller, &start->point, &offset);
		real fraction = dot3f(&offset, &delta) / length_squared;
		if (fraction < 0.0f || fraction > 1.0f)
		{
			sample_point = local_end;
		}
		else
		{
			sample_point.x = delta.i * fraction + start->point.x;
			sample_point.y = delta.j * fraction + start->point.y;
			sample_point.z = delta.k * fraction + start->point.z;
		}
	}
	else
	{
		sample_point = start->point;
	}
	vector3d_from_points3d(&local_repeller, &sample_point, &delta);
	real distance_squared = length_sq3f(&delta);
	if (input->repeller_radius * input->repeller_radius > distance_squared)
	{
		distance = (real)sqrt(distance_squared);
		weight = (1.0f - distance / input->repeller_radius) * input->repeller_weight;
	}
	*distance_out = distance;
	return weight;
}
