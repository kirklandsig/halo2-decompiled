// @flags /O2 /arch:SSE /Gr
/* The path search explores sectors (patches of navigable surface) in order of estimated cost.
   It turns the route into a few steps an actor follows. An optional repeller, a point to keep away
   from, raises the cost of nearby segments.
   Start at path_search_run for the search and path_finalize_actor_route for the steps.
   A finished search also answers questions about distances (path_estimate_distance).
   A sector can have several search nodes when the entry point matters. A point's binding_index
   selects a binding to the object node it follows, or NONE for world coordinates. */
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

// The jump and vertical surface types are shared with actor movement.
enum e_path_surface_type
{
	_path_surface_edge = 0,
	_path_surface_climb = 5,
	_path_surface_perch_jump = 6
};

enum
{
	// The heap starts at 1. This view includes the spare entry before the hash table.
	// path_heap_push admits indices below k_path_search_maximum_nodes.
	k_path_lookup_heap_entry_count = k_path_search_maximum_nodes + 1,
	k_path_hash_table_size = 4096,
	k_path_reconstructed_maximum_steps = 40,
	k_path_maximum_collected_links = 10,
	k_path_maximum_outgoing_links = 64,
	k_path_maximum_quantized_cost = 32767,
	k_path_transition_steps = 2,
	k_empty_hash_byte = 0xff,
	// vertical_mode of a vertical move. _vertical_exit, which is 2, is in actor_path_maneuvers.h.
	_vertical_with_endpoints = 0,
	_vertical_near_entry = 1,
	_vertical_distinct_entry = 3,
	k_shoot_obstacle_request_priority = 3,
	_behavior_insert_after = 3
};

#define k_path_hash_bucket_mask 511
#define k_path_hash_bucket_stride 8
#define k_path_hash_table_mask 4095
#define k_sector_wall_mask 0x3c0 /* the four up directions along x and y */
#define k_sector_blocks_same_kind_bit 12
#define k_sector_blocks_same_kind_flag 0x1000
#define k_climb_marker_0_flag 0x400
#define k_climb_marker_1_flag 0x800
#define k_climb_marker_2_flag 0x1000
#define k_climb_surface_0_flag 1
#define k_climb_surface_1_flag 2
#define k_climb_surface_2_flag 4
#define k_path_minimum_start_height -1000.0f
#define k_direction_lookahead_distance 0.8f
#define k_edge_clearance_radius_scale 1.2f
#define k_maximum_step_distance_squared 1600.0f
#define k_shoot_obstacle_request_seconds 0.2f
#define k_path_cost_quantization_scale 10.0f
#define k_entry_proximity_squared 0.09f
#define k_path_minimum_clearance_radius 0.2f
#define k_search_cutoff_minimum_distance 5.0f
#define k_search_cutoff_scale 10.0f
#define k_link_projection_minimum_length_squared 16.0f

// The search tests can_cross_broken_surfaces and sets avoids_repeller as bools.
// Both are bytes in the source supplied by the caller.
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
   The table is hashed by sector. The parent and child indices refer to search nodes.
   depth is the index of this node's step in the reconstructed route. A move with separate
   start and end points advances it by two.
   s_path_node_heap_view in path.h begins at heap_index instead. */
struct s_path_node_key_view
{
	short child;
	short parent;
	long previous_sector_index;
	long sector_index;
	bool blocks_same_kind;
	bool is_wall_sector;
	bool uses_entry_position;
	byte unknown0f;
	s_path_link_target target;
	s_path_node_position entry_point;
	real entry_distance;
	real repeller_distance;
	real path_distance;
	real cost;
	real estimated_cost;
	short quantized_cost;
	short depth;
	short heap_index;
	short unknown42;
};

CHECK_SIZE(s_path_node_key_view, sizeof(s_path_node_heap_view));
CHECK_OFFSET(s_path_node_key_view, heap_index, 0x40);

// The heap orders open nodes by cost. The hash table finds them again by sector.
struct s_path_lookup_view
{
	byte unknown00[0xb0];
	s_path_node_key_view nodes[k_path_search_maximum_nodes];
	short heap_count;
	path_heap_entry heap[k_path_lookup_heap_entry_count];
	short hash_table[k_path_hash_table_size];
};

CHECK_OFFSET(s_path_search_state, last_node_heap_index, 0x110ac);
CHECK_OFFSET(s_path_lookup_view, heap_count, offsetof(s_path_search_state, heap_count));
CHECK_OFFSET(s_path_lookup_view, hash_table, 0x120b6);

/* A link gives the next sector and the segment along which the search can enter it. */
struct s_path_link_view
{
	long sector_index;
	short sector_flags;
	short unknown06;
	s_path_link_target target;
	s_path_node_position point;
	vector3f vector;
	bool requires_clearance;
	bool is_surface_link;
	bool uses_entry_position;
};

// Records the fallback point for a route that misses the goal sector. With a positive goal radius,
// the search keeps the nearest entry it finds, starting with the origin. With a zero radius it keeps
// the origin until it reaches the goal sector. distance is the remaining distance to the goal.
// estimated_cost is the cost to reach the fallback plus its remaining distance to the goal.
// Reaching the goal sector replaces the node, point and distance but leaves this estimate unchanged.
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

// A sector edge, s_pathfinding_edge, with the low byte of its flags read as a signed number. An edge with
// k_pathfinding_edge_requires_clearance_bit can be left out on a retry. Only crossings from the sector ring also test
// its width against the actor's diameter. Both scans in path_collect_outgoing_links need this
// signed-byte view to match the original stack layout.
struct s_path_edge_view
{
	word vertices[k_pathfinding_edge_vertex_count];
	signed char flags;
	byte unknown05[3];
	word next_edges[k_pathfinding_edge_side_count];
	word nodes[k_pathfinding_edge_side_count];
};
CHECK_SIZE(s_path_edge_view, sizeof(s_pathfinding_edge));
CHECK_OFFSET(s_path_edge_view, flags, offsetof(s_pathfinding_edge, flag_bytes));

// The route that path_finalize_actor_route writes, for an actor at s_actor_view::has_valid_path. The count is signed
// and the index unsigned here. s_flight_path_result and s_actor_move_request reset the index as a Boolean.
// On an actor's route, blocking_object_index and obstacle_action identify a remaining obstacle and how to deal with it.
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
	s_path_location location;
};
CHECK_OFFSET(s_path_result_view, path_entries, 0x30);
CHECK_SIZE(s_path_result_view, 0xc4);

PRIVATE short path_collect_outgoing_links(s_pathfinding_data const *pathfinding,
	s_path_node_key_view const *node, s_path_link_view *links, s_path_search_state const *state);
PRIVATE bool path_expand_open_nodes(s_path_search_state *state);
PRIVATE void path_heap_sift_down(s_path_search_state *state, short index);
PRIVATE real path_segment_cost_modifier(s_path_search_state const *state, s_path_node_position const *start,
	point3f const *end, real *distance_out);

PRIVATE void path_heap_sift_up(s_path_search_state *state, short index);
PRIVATE void path_heap_push(s_path_search_state *state, short node_index, short cost);
// Picks the point on a segment where the search measures distance to the repeller.
// Sampling stays out of line in path_estimate_distance to match the original's code.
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

// Sets the repeller, a point that routes keep away from. Inside its radius the search multiplies
// the segment length by up to 1 + weight before adding any link penalty.
// Setting avoids_repeller also makes the repeller an obstacle to steer around.
// @retail 0x2705c0
void path_source_configure_influence(s_path_source *source, point3f const *point,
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
PRIVATE bool path_location_has_blocked_edge(long edge_index, s_path_location const *location)
{
	// The original keeps a separate pointer to the saved links during this scan.
	s_path_location const *view = location;
	bool result = false;
	for (short i = 0; i < view->entry_count; i++)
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

// Returns true if the search reached the target sector and supplies a point to approach the target from.
// Starts at the sector's entry point and walks back through parents. It stops before the first parent
// whose binding differs from the target's or whose horizontal line to the target is blocked.
// is_path_start tells whether the approach begins at the start of the path.
// An unreached sector gives false and leaves both outputs unchanged.
// @retail 0x270640
PRIVATE bool path_find_approach_point(s_path_search_state *state, s_path_node_position const *point,
	long sector_index, bool *is_path_start, s_path_node_position *out)
{
	short index = path_find_search_node(state, sector_index);
	bool result = false;
	if (index != NONE)
	{
		s_path_lookup_view *lookup = (s_path_lookup_view *)state;
		s_path_node_key_view *node = &lookup->nodes[index];
		while (node->parent != NONE)
		{
			s_path_node_key_view *parent = &lookup->nodes[node->parent];
			if (point->binding_index != parent->entry_point.binding_index)
			{
				break;
			}
			s_path_trace_result trace;
			if (path_trace_horizontal_segment(state->pathfinding, point, sector_index,
				&parent->entry_point, parent->sector_index, 0, &trace))
			{
				break;
			}
			node = &lookup->nodes[node->parent];
		}
		if (node->parent == NONE)
		{
			*is_path_start = true;
			*out = state->source.point;
		}
		else
		{
			*is_path_start = false;
			*out = node->entry_point;
		}
		result = true;
	}
	return result;
}

// Returns true if the search has a node for the target sector and supplies the estimated route length.
// The two optional outputs are addresses passed as longs. They receive the minimum repeller distance sampled inside
// its radius or on the final segment (zero without a repeller) and the direction in which the route sets out.
// A missing sector gives false, FLT_MAX for both distances and a zero direction.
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
		s_path_node_key_view *node = &lookup->nodes[index];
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

// Turns the search nodes from the goal back to the start into steps in route order, and collects the links that a
// later attempt can leave out. Returns the step count and marks the route incomplete if it exceeds the step limit or
// is cut after the first edge crossing more than 40 units from the start. Transitions, the jumps, climbs and vertical
// moves between sectors, can change the search nodes.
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
	s_path_node_key_view *child = NULL;
	bool complete = true;
	short link_count = 0;
	s_path_node_key_view *node = &lookup->nodes[node_index];
	// The number of steps to clear is reused as the scan index to match the original's code.
	short index = MIN(node->depth + 1, maximum_steps);
	for (short i = 0; i < index; i++)
	{
		edge_indices[i] = NONE;
		steps[i].type = NONE;
		steps[i].surface_index = NONE;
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

			// Build explicit entry and exit endpoints for jumps, climbs and vertical entries.
			// The transition treats vertical_mode as an unsigned word, as in s_path_surface_link_view.
			if (node->target.type == _path_surface_vertical &&
				(word)state->pathfinding->surfaces[node->target.index].vertical_mode ==
					_vertical_with_endpoints)
				needs_transition = true;
			if (node->target.type == _path_surface_jump || node->target.type == _path_surface_perch_jump ||
				node->target.type == _path_surface_climb || needs_transition)
			{
				s_path_node_key_view *parent = &lookup->nodes[node->parent];
				steps[node->depth - 1].type = node->target.type;
				steps[node->depth - 1].surface_index = (short)node->target.index;
				// The end goes into the reserved step. The start replaces this node's entry point
				// so the next pass through the loop copies it into the parent's step.
				path_build_transition_endpoints(actor_index, &node->entry_point, state, state->pathfinding,
					node->target.index, &parent->entry_point, parent->sector_index, &parent->sector_index,
					&steps[node->depth - 1].point, &steps[node->depth - 1].sector_index);
			}
			else if (node->target.type == _path_surface_vertical)
			{
				steps[node->depth - 1].type = node->target.type;
				steps[node->depth - 1].surface_index = (short)node->target.index;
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

// Builds the actor's steps and returns true for a usable route, even a partial one.
// The route aims for the goal or the closest point strictly inside its radius.
// Smooths the route, leads it around obstacles unless the actor ignores them and keeps up to four steps.
// If avoidance fails, the exclusion mask advances by one and wraps to zero after 32.
// Its low bits select saved links to leave out. The next bit changes how avoidance handles destructible obstacles.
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
	result->location = state->location;
	result->is_goal_obstructed = false;

	// The search prefers the goal sector to a fallback point inside the goal radius.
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
				// The bit above the saved links also enables forced avoidance through destructible obstacles.
				bool force_avoidance = state->forces_obstacle_avoidance;
				if (!force_avoidance && result->location.exclusion_mask > 0)
					force_avoidance = (result->location.exclusion_mask / (1 << (byte)result->location.entry_count)) % 2 == 1;
				// The helper writes only the low 16 bits of obstacle_action.
				success = avoidance_build_path_steps(actor_index, state, smoothed_count, simplified_route, force_avoidance,
					&final_count, final_steps, &complete, &object_index, (short *)&obstacle_action, &result->is_goal_obstructed);
				if (success)
				{
					result->blocking_object_index = object_index;
					result->obstacle_action = (short)obstacle_action;

					// The actor gets a short chance to shoot through the obstruction.
					if (object_index != NONE && actor_index != NONE && (short)obstacle_action == _obstacle_shoot)
					{
						real duration = (real)g_game_time_globals->ticks_per_second * k_shoot_obstacle_request_seconds;
						long ticks;
						__asm { fld duration }
						__asm { fistp ticks }
						actor_behavior_queue_request(actor_index, _behavior_shoot_obstacle, (short)ticks,
							k_shoot_obstacle_request_priority, _behavior_top, _behavior_cover_group, _behavior_insert_after);
					}
				}
				else
				{
					result->blocking_object_index = NONE;
					result->obstacle_action = NONE;
				}
			}

			// With no exclusions, the actor saves the first, last and middle links from the
			// eligible links collected in reverse order (up to ten).
			if (result->location.exclusion_mask == 0)
			{
				s_path_location *location = &result->location;
				if (link_count > 0)
					location->saved_links[0] = links[0];
				if (link_count > 1)
					location->saved_links[1] = links[link_count - 1];
				if (link_count > 2)
					location->saved_links[2] = links[link_count / 2];
				location->entry_count = link_count < 0 ? 0 :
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
			else if (++result->location.exclusion_mask > k_last_path_exclusion_mask)
				result->location.exclusion_mask = 0;
		}
	}
	return result->has_valid_path;
}

// Sets the goal point, its sector and the radius for accepting a nearby point.
// If the search misses the goal sector, it accepts a fallback at or inside the radius.
// Only a positive radius lets a nearer entry replace the start as the fallback.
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

// Returns true if the start enters the search as its first node.
// This requires pathfinding data, a valid starting sector and a starting height above -1000.
// The distance to the goal in tenths of a unit must be below 32767. The search stores that cost in a short.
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
	long node_count = state->pathfinding->node_count;
	if (input->start_sector_index >= 0 && input->start_sector_index < node_count &&
		input->point.point.z > k_path_minimum_start_height)
	{
		real distance;
		long quantized;
		if (destination->destination_valid)
		{
			distance = path_point_distance(&input->point, &destination->destination);
			quantized = (long)(distance * k_path_cost_quantization_scale);
		}
		else
		{
			distance = 0.0f;
			quantized = 0;
		}

		// The first node has no incoming link or travel cost.
		if (quantized < k_path_maximum_quantized_cost)
		{
			s_pathfinding_node *sector = &state->pathfinding->nodes[input->start_sector_index];
			short index = state->node_count++;
			s_path_lookup_view *lookup = (s_path_lookup_view *)state;
			s_path_node_key_view *node = &lookup->nodes[index];
			node->parent = NONE;
			node->previous_sector_index = NONE;
			node->sector_index = input->start_sector_index;
			node->entry_point = input->point;
			node->entry_distance = 0.0f;
			node->path_distance = 0.0f;
			node->repeller_distance = FLT_MAX;
			node->cost = 0.0f;
			node->estimated_cost = distance;
			node->quantized_cost = (short)quantized;
			node->depth = 0;
			node->blocks_same_kind = (sector->flags >> k_sector_blocks_same_kind_bit) & 1;
			node->is_wall_sector = (sector->flags & k_sector_wall_mask) != 0;
			node->uses_entry_position = false;
			node->target.type = NONE;
			node->target.index = NONE;

			// The start is also the fallback until a closer point is found.
			if (destination->destination_valid)
			{
				state->closest_node_index = index;
				((s_path_closest_view *)state)->distance = distance;
				((s_path_closest_view *)state)->point = input->point;
				((s_path_closest_view *)state)->estimated_cost = distance;
			}
			lookup->hash_table[(node->sector_index & k_path_hash_bucket_mask) * k_path_hash_bucket_stride] = index;
			path_heap_push(state, index, (short)quantized);
			result = true;
		}
	}
	return result;
}

// Runs the search and returns true if it reaches the goal's sector or radius, or if it can start without a goal.
// Failure changes the exclusion mask from 0 to 32, which leaves out nothing, or from 32 back to 0.
// Any other value increases by one.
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
		if (state->location.exclusion_mask == 0)
		{
			state->location.exclusion_mask = k_last_path_exclusion_mask;
		}
		else
		{
			s_path_location *location = &state->location;
			if (++location->exclusion_mask > k_last_path_exclusion_mask)
			{
				location->exclusion_mask = 0;
			}
		}
	}
	return result;
}

/* Removes the cheapest open node and returns its index, or NONE if the heap is empty. */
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
static __forceinline bool path_node_matches_link(s_path_node_key_view const *candidate, s_path_link_view const *link)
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

/* Returns the node to use for the place that a link leads to. Reuses a matching open node only for a lower cost. With
   no match, allocates a node if there is room. Returns NONE for a closed match, a cost that does not improve the match
   or a full table with no match. A node is open while it waits in the heap and closed after that. */
static __forceinline short path_link_child_node(s_path_search_state *state, s_path_link_view const *link, long quantized)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	short result = NONE;
	short hash = (short)((link->sector_index & k_path_hash_bucket_mask) * k_path_hash_bucket_stride);
	short next = lookup->hash_table[hash];
	while (next != NONE)
	{
		s_path_node_key_view *candidate = &lookup->nodes[next];
		if (path_node_matches_link(candidate, link))
		{
			if (quantized < candidate->quantized_cost && candidate->heap_index != NONE)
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

/* Expands open nodes and returns true if the closest distance is at most the goal radius or there is no goal.
   Takes the cheapest node first. Stops at the goal sector, when the heap empties or when the estimated
   cost exceeds the cutoff based on the closest node. */
// @retail 0x271630
PRIVATE bool path_expand_open_nodes(s_path_search_state *state)
{
	s_path_input_view *input = (s_path_input_view *)&state->source;
	s_path_destination_view *destination = (s_path_destination_view *)state;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	s_path_closest_view *closest = (s_path_closest_view *)state;
	s_path_location *location = &state->location;
	real radius = k_path_minimum_clearance_radius > input->radius ? k_path_minimum_clearance_radius : input->radius;
	// The no-goal return value stays in memory across the search loop to match the original's code.
	bool volatile result = true;
	real link_penalty = input->link_penalty;
	s_path_link_view links[k_path_maximum_outgoing_links];
	short index;
	while ((index = path_heap_pop(state)) != NONE)
	{
		s_path_node_key_view *node = &lookup->nodes[index];

		// Stop on reaching the goal sector or when the cheapest open node exceeds the cost cutoff.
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

		// Reject immediate returns unless entry positions matter, and sectors this actor cannot cross.
		short count = path_collect_outgoing_links(state->pathfinding, node, links, state);
		for (short i = 0; i < count; ++i)
		{
			s_path_link_view *link = &links[i];
			if (link->sector_index == node->previous_sector_index && !link->uses_entry_position && !node->uses_entry_position)
			{
				continue;
			}
			if (!(link->sector_flags & k_pathfinding_sector_walkable_flag) ||
				(node->blocks_same_kind && (link->sector_flags & k_sector_blocks_same_kind_flag)))
			{
				continue;
			}

			// A retry can exclude individual links by type and index.
			bool blocked = false;
			if (state->location.exclusion_mask > 0)
			{
				for (short j = 0; j < location->entry_count; ++j)
				{
					if ((location->exclusion_mask & (1 << j)) &&
						link->target.type == location->saved_links[j].type &&
						link->target.index == location->saved_links[j].index)
					{
						blocked = true;
						break;
					}
				}
			}
			if (blocked || (!input->can_cross_broken_surfaces && (link->sector_flags & k_pathfinding_sector_breakable_flag) &&
				pathfinding_sector_has_broken_surface(state->pathfinding,
					&state->pathfinding->nodes[link->sector_index])))
			{
				continue;
			}

			// A narrow edge can still be reached through a special surface link.
			real length_squared = link->vector.i * link->vector.i +
				link->vector.j * link->vector.j + link->vector.k * link->vector.k;
			if (link->requires_clearance && !link->is_surface_link && (radius * 2.0f) * (radius * 2.0f) > length_squared)
			{
				continue;
			}
			s_path_node_position point;
			// Both the midpoint and the projection below use the point coordinates as vectors.
			vector3f_add_scaled((vector3f const *)&link->point.point, &link->vector, 0.5f, (vector3f *)&point.point);
			point.binding_index = link->point.binding_index;

			// With a goal and a link longer than both four units and the diameter, project the world
			// direction to the goal onto the stored link vector, leaving a radius at each end.
			// Otherwise use the midpoint.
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

			// Apply the repeller weight and link penalty to the cost of reaching this entry.
			// Add the straight-line distance to the goal to estimate the whole route's cost.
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
				case _path_surface_jump:
				case _path_surface_vertical:
				case _path_surface_climb:
				case _path_surface_perch_jump:
					entry_cost += link_penalty;
					break;
				}
			}
			real cost = node->cost + entry_cost;
			real estimated_cost = cost;
			real destination_distance;
			if (destination->destination_valid)
			{
				destination_distance = path_point_distance(&point, &destination->destination);
				estimated_cost = destination_distance + cost;
			}
			long quantized = (long)(estimated_cost * k_path_cost_quantization_scale);
			if (quantized >= k_path_maximum_quantized_cost ||
				(input->distance_limit_valid && path_distance > input->distance_limit))
			{
				continue;
			}

			// A cheaper route can replace the entry point of a node still in the heap.
			short next = path_link_child_node(state, link, quantized);
			if (next == NONE)
			{
				continue;
			}
			s_path_node_key_view *child = &lookup->nodes[next];
			child->parent = index;
			child->previous_sector_index = node->sector_index;
			child->sector_index = link->sector_index;
			child->entry_point = point;
			child->entry_distance = entry_distance;
			child->repeller_distance = repeller_distance;
			child->path_distance = path_distance;
			child->cost = cost;
			child->estimated_cost = estimated_cost;
			child->quantized_cost = (short)quantized;
			child->blocks_same_kind = ((dword)link->sector_flags >> k_sector_blocks_same_kind_bit) & 1;
			child->is_wall_sector = (link->sector_flags & k_sector_wall_mask) > 0;
			child->uses_entry_position = link->uses_entry_position;
			child->target = link->target;

			// Reserve two steps for moves that need separate start and end points.
			switch (child->target.type)
			{
			case _path_surface_jump:
			case _path_surface_climb:
			case _path_surface_perch_jump:
				child->depth = node->depth + k_path_transition_steps;
				break;
			case _path_surface_vertical:
				if (state->pathfinding->surfaces[child->target.index].vertical_mode ==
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
				path_heap_push(state, next, (short)quantized);
			}
			else
			{
				state->heap[child->heap_index].cost = (short)quantized;
				path_heap_sift_up(state, child->heap_index);
			}

			// A positive goal radius lets a nearer entry replace the start as the fallback.
			// With a zero radius the start stays the closest node and sets the cost cutoff above.
			if (destination->destination_valid)
			{
				s_path_node_position entry_point = child->entry_point;
				if (destination->destination_radius > 0.0f && closest->distance > destination_distance)
				{
					closest->node_index = next;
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

// Adds a node to the heap of open nodes in order of cost. If the heap is full, the node stays
// in the hash table without a heap entry.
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

/* Collects links out of a node's sector and returns the number collected.
   First come the allowed surface links (jumps, climbs and the like), then the edges around a walkable
   sector or a start sector with no other exits. The surface scan stops at 64 links.
   The vertex words are unsigned, so comparisons with long NONE cannot reject them. Destination sectors
   also get a word-sized check. */
// @retail 0x272020
PRIVATE short path_collect_outgoing_links(s_pathfinding_data const *pathfinding,
	s_path_node_key_view const *node, s_path_link_view *links, s_path_search_state const *state)
{
	short count = 0;
	s_pathfinding_node const *nodes = pathfinding->nodes;
	long sector_index = node->sector_index;
	short binding_index = node->entry_point.binding_index;

	// Special exits come first. The settings select allowed surface types by bit.
	short surface_index = nodes[sector_index].first_surface;
	if (pathfinding->surface_count > 0 && surface_index != NONE)
	{
		do
		{
			if (count >= k_path_maximum_outgoing_links)
			{
				break;
			}
			// This view names the vertices and flags for each kind of move.
			s_path_surface_link_view const *surface =
				(s_path_surface_link_view const *)&pathfinding->surfaces[surface_index];
			if (state->settings.flags & (1 << surface->type))
			{
				switch (surface->type)
				{
				case _path_surface_edge:
				{
					long edge_index = surface->edge_index;
					s_path_edge_view const *edge = (s_path_edge_view const *)&pathfinding->edges[edge_index];
					word next_sector_index = edge->nodes[sector_index != edge->nodes[1]];
					if ((long)next_sector_index != NONE && next_sector_index != (word)NONE)
					{
						s_path_link_view *link = &links[count];
						link->sector_index = next_sector_index;
						link->target.index = edge_index;
						link->target.type = NONE;
						link->sector_flags = nodes[next_sector_index].flags;
						point3f const *first_vertex = &pathfinding->vertices[edge->vertices[0]];
						point3f const *second_vertex = &pathfinding->vertices[edge->vertices[1]];
						link->point.point = *first_vertex;
						link->point.binding_index = binding_index;
						vector3d_from_points3d(first_vertex, second_vertex, &link->vector);
						link->requires_clearance = ((dword)edge->flags >> k_pathfinding_edge_requires_clearance_bit) & 1;
						link->is_surface_link = true;
						link->uses_entry_position = false;
						++count;
					}
					break;
				}
				case _path_surface_jump:
				case _path_surface_perch_jump:
				{
					// As in the original, the unsigned vertex indices never compare equal to NONE.
					if ((long)surface->takeoff_start_vertex_index == NONE || (long)surface->takeoff_end_vertex_index == NONE ||
						(long)surface->landing_start_vertex_index == NONE || (long)surface->landing_end_vertex_index == NONE)
					{
						break;
					}
					// This first test asks whether the actor and surface have a jump height in common.
					if (!state->settings.skips_jump_mask_overlap_test &&
						(state->settings.jump_type_mask & surface->jump_type_mask) <= 0)
					{
						break;
					}
					word next_sector_index = surface->jump_destination_sector;
					if ((long)next_sector_index == NONE || next_sector_index == (word)NONE)
					{
						break;
					}
					short sector_flags = nodes[next_sector_index].flags;

					// On a wall the entry must already be near the takeoff point.
					if (node->is_wall_sector)
					{
						vector3f delta;
						vector3d_from_points3d(&pathfinding->vertices[surface->takeoff_start_vertex_index],
							&node->entry_point.point, &delta);
						if (delta.i * delta.i + delta.j * delta.j + delta.k * delta.k > k_entry_proximity_squared)
						{
							break;
						}
					}

					// For a jump between different frames, test the endpoints in world space unless the surface skips the test.
					if (!(surface->transition_flags & k_skip_jump_feasibility_flag) &&
						surface->source_binding_index != surface->destination_binding_index)
					{
						point3f const *from_vertex = &pathfinding->vertices[surface->takeoff_start_vertex_index];
						point3f const *end_vertex = &pathfinding->vertices[surface->landing_start_vertex_index];
						point3f start, end;
						path_node_point_to_world(surface->source_binding_index, from_vertex, &start);
						path_node_point_to_world(surface->destination_binding_index, end_vertex, &end);
						bool traversable = false;
						for (short jump_type = 0; jump_type < k_jump_height_count; ++jump_type)
						{
							long bit = 1 << jump_type;
							if ((state->settings.jump_type_mask & bit) && path_is_jump_feasible(jump_type, &start, NULL, &end, NULL))
							{
								traversable = true;
								break;
							}
							if (bit & surface->jump_type_mask)
							{
								break;
							}
						}
						if (!traversable)
						{
							break;
						}
					}

					// The next sector starts along the landing segment.
					point3f const *link_point = &pathfinding->vertices[surface->landing_start_vertex_index];
					point3f const *link_end = &pathfinding->vertices[surface->landing_end_vertex_index];
					s_path_link_view *link = &links[count];
					link->target.type = surface->type;
					link->target.index = surface_index;
					link->sector_index = surface->jump_destination_sector;
					link->requires_clearance = true;
					link->is_surface_link = true;
					link->sector_flags = sector_flags | k_pathfinding_sector_walkable_flag;
					link->point.point = *link_point;
					link->point.binding_index = surface->destination_binding_index;
					link->uses_entry_position = surface->type == _path_surface_perch_jump;
					vector3d_from_points3d(link_point, link_end, &link->vector);
					++count;
					break;
				}
				case _path_surface_vertical:
				{
					if ((long)surface->first_vertex == NONE || (long)surface->second_vertex == NONE)
					{
						break;
					}
					word next_sector_index = surface->destination_sector;
					if ((long)next_sector_index == NONE || next_sector_index == (word)NONE)
					{
						break;
					}
					point3f const *point = &pathfinding->vertices[surface->first_vertex];
					// Only horizontal separation matters for these two modes.
					if (surface->vertical_mode == _vertical_near_entry || surface->vertical_mode == _vertical_exit)
					{
						real dx = node->entry_point.point.x - point->x;
						real dy = node->entry_point.point.y - point->y;
						if (dy * dy + dx * dx > k_entry_proximity_squared)
						{
							break;
						}
					}
					s_path_link_view *link = &links[count];
					link->target.index = surface_index;
					link->target.type = _path_surface_vertical;
					link->sector_index = surface->destination_sector;
					link->sector_flags = nodes[link->sector_index].flags | k_pathfinding_sector_walkable_flag;
					link->point.point = *point;
					link->point.binding_index = binding_index;
					link->vector = *g_real_math_zero_vector3d;
					link->requires_clearance = true;
					link->is_surface_link = true;
					link->uses_entry_position = surface->vertical_mode == _vertical_distinct_entry;
					++count;
					break;
				}
				case _path_surface_climb:
				{
					if ((long)surface->first_vertex == NONE || (long)surface->second_vertex == NONE ||
						(long)surface->climb_direction_vertex == NONE)
					{
						break;
					}
					word next_sector_index = surface->destination_sector;
					if ((long)next_sector_index == NONE || next_sector_index == (word)NONE)
					{
						break;
					}
					// The actor and the surface must allow the same climb type.
					long marker_flags = state->settings.marker_flags;
					if (!(((marker_flags & k_climb_marker_0_flag) && (surface->transition_flags & k_climb_surface_0_flag)) ||
						((marker_flags & k_climb_marker_1_flag) && (surface->transition_flags & k_climb_surface_1_flag)) ||
						((marker_flags & k_climb_marker_2_flag) && (surface->transition_flags & k_climb_surface_2_flag))))
					{
						break;
					}
					point3f const *point = &pathfinding->vertices[surface->second_vertex];
					s_path_link_view *link = &links[count];
					link->target.index = surface_index;
					link->target.type = _path_surface_climb;
					link->sector_index = surface->destination_sector;
					link->sector_flags = nodes[link->sector_index].flags;
					link->point.point = *point;
					link->point.binding_index = binding_index;
					link->vector = *g_real_math_zero_vector3d;
					link->requires_clearance = true;
					link->is_surface_link = true;
					link->uses_entry_position = false;
					++count;
					break;
				}
				}
			}
			surface_index = surface->next;
		}
		while (surface_index != NONE);
	}
	/* A walkable sector still enters the ring with 64 links. The equality test after each edge
	   can miss the limit if the first edge adds another link. The original does the same. */
	if ((nodes[sector_index].flags & k_pathfinding_sector_walkable_flag) || (count == 0 && node->parent == NONE))
	{
		long edge_index = nodes[sector_index].first_edge;
		do
		{
			s_path_edge_view const *edge = (s_path_edge_view const *)&pathfinding->edges[edge_index];
			bool reverse = sector_index == edge->nodes[1];
			long next_sector_index = edge->nodes[!reverse];
			if (next_sector_index != NONE && next_sector_index != k_pathfinding_invalid_index)
			{
				s_path_link_view *link = &links[count];
				link->target.index = edge_index;
				link->sector_index = next_sector_index;
				link->target.type = NONE;
				link->sector_flags = nodes[next_sector_index].flags;
				link->requires_clearance = ((dword)edge->flags >> k_pathfinding_edge_requires_clearance_bit) & 1;
				link->is_surface_link = false;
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
			edge_index = edge->next_edges[reverse];
		}
		while (edge_index != nodes[sector_index].first_edge);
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

// Returns the squared length of a vector.
// The sums of squares use i, j, k order for sampling and k, i, j order for cost to match the original's code.
static inline real squared_length_ijk(vector3f const *vector)
{
	real sum = vector->i * vector->i;
	sum += vector->j * vector->j;
	sum += vector->k * vector->k;
	return sum;
}

// Picks the point of the segment from which the distance to the repeller is measured. The offset runs from
// the repeller to the start, so the projection has the opposite sign of the nearest point's. Outside the
// segment the end is used, on either side. The original does the same.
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

// Returns the squared length for the repeller cost, adding the vertical component first.
static inline real squared_length_kij(vector3f const *vector)
{
	real sum = vector->k * vector->k;
	sum += vector->i * vector->i;
	sum += vector->j * vector->j;
	return sum;
}

// Returns the repeller's weight for the segment's cost, falling from full weight at the center to zero
// at the radius. distance_out gets the distance, or FLT_MAX at or beyond the radius. It treats the end as
// a world point and the projection has the same reversed sign as in path_repeller_sample_segment.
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
