// @flags /O2 /arch:SSE /Gr
/* The path search explores sectors in order of estimated cost and turns the route into a few
   steps an actor follows. An optional attractor changes the cost of nearby segments. */
#include "base_definitions.h"
#include "real_math_types.h"
#include "path.h"
#include "globals.h"
#include "path_point_positions.h"
#include "actor_shared_records.h"
#include "vector_products.h"
#include "dot_product_jki.h"
#include <float.h>
#include <string.h>

#define MIN(a, b) ((a) > (b) ? (b) : (a))

real vector3f_normalize_get_length(vector3f *v);

bool path_trace_horizontal_segment(s_pathfinding_data *pathfinding, s_path_node_position const *start, long start_node_index,
	s_path_node_position const *end, long end_node_index, long flags, s_path_trace_result *result);

/* This view of s_path_source exposes the attractor settings and the starting path point. */
struct s_path_input_view
{
	real radius;
	bool can_cross_broken_surfaces;
	byte unknown05[0xb];
	bool start_valid;
	s_path_node_position start;
	long start_node_index;
	bool attractor_valid;
	point3f attractor_point;
	long attractor_object_index;
	real attractor_radius;
	real attractor_weight;
	bool avoids_attractor;
	bool distance_limit_valid;
	byte unknown46[2];
	real distance_limit;
	real link_penalty;
};

/* The goal occupies part of s_path_search_state. */
struct s_path_destination_view
{
	byte unknown00[0x54];
	bool destination_valid;
	s_path_node_position destination;
	long destination_node_index;
	real destination_radius;
};

/* What a link crosses: its type and an index. Type NONE is a sector edge, with the edge's index. The other
   types are surface records, with the surface's index: 1 a jump, 2 a vertical movement, 5 a climb and 6 a
   jump onto a perch. A node keeps the target it was entered through. */
struct s_path_link_target
{
	short type;
	short unknown02;
	long index;
};

/* A node of the search: a sector, the point where the path enters it and the costs so far. The table is
   hashed by node_index, the sector. s_path_node_heap_view in path.h begins at heap_index instead. */
struct s_path_node_key_view
{
	short child;
	short parent;
	long previous_sector_index;
	long node_index;
	bool blocks_same_kind;
	bool is_wall_sector;
	bool uses_entry_position;
	byte unknown0f;
	s_path_link_target target;
	s_path_node_position entry_point;
	real entry_distance;
	real attractor_distance;
	real path_distance;
	real cost;
	real estimated_distance;
	short quantized_cost;
	short depth;
	short heap_index;
	short unknown42;
};

/* The heap in s_path_search_state starts at entry 1. Its entries and the hash table index nodes. */
struct s_path_lookup_view
{
	byte unknown00[0xb0];
	s_path_node_key_view nodes[1024];
	short heap_count;
	path_heap_entry heap[1025];
	short hash_table[4096];
};

/* Each entry identifies a link the next search may exclude by type and edge or surface index. */
struct s_path_location_entry_view
{
	short link_type;
	short unknown02;
	long node_index;
};

/* Bit i of flags excludes entry i for the first count bits (up to three). The next bit lets
   avoidance retry by ignoring destructible obstacles in the blocking group. A failed search
   or avoidance attempt changes flags for the next try. */
struct s_path_location_view
{
	short flags;
	short count;
	s_path_location_entry_view entries[3];
};

/* A link gives the next sector and the segment along which the search can enter it. */
struct s_path_link_view
{
	long node_index;
	short flags;
	short unknown06;
	s_path_link_target target;
	s_path_node_position point;
	vector3f vector;
	bool requires_clearance;
	bool is_surface_link;
	bool uses_entry_position;
};

/* The search keeps the closest point found so far as a fallback if the goal sector is unreachable. */
struct s_path_closest_view
{
	byte unknown00[0x90];
	short node_index;
	short unknown92;
	real distance;
	real estimated_distance;
	s_path_node_position point;
};

/* Only edges with bit 7 set can be saved for exclusion. The search also checks their width
   against the actor's diameter unless it found the edge through a surface record. */
struct s_path_edge_view
{
	word vertices[2];
	signed char flags;
	byte unknown05[3];
	word next_edges[2];
	word nodes[2];
};

/* A surface record as a jump (types 1 and 6) lays it out: a segment to leave from and one to land on. The
   other types use the same words differently, see path_collect_outgoing_links. */
struct s_path_surface_link_view
{
	short type;
	short next;
	word takeoff_start_vertex_index;
	word takeoff_end_vertex_index;
	word landing_start_vertex_index;
	word landing_end_vertex_index;
	byte transition_flags;
	signed char jump_type_mask;
	word destination_node_index;
	short source_output_index;
	short destination_output_index;
};

/* This view of s_pathfinding_data uses the edge and surface layouts above. */
struct s_path_links_data_view
{
	long node_count;
	s_pathfinding_node *nodes;
	long edge_count;
	s_path_edge_view *edges;
	byte unknown10[0x2c - 0x10];
	point3f *vertices;
	byte unknown30[8];
	long surface_count;
	s_path_surface_link_view *surfaces;
};

/* A step gives the point to reach and the link that leads there. Type NONE means walking. */
struct s_path_step_view
{
	short type;
	short unknown02;
	long node_index;
	short link_index;
	short unknown0a;
	s_path_node_position point;
};

/* On an actor's route, object_index and type identify a remaining obstacle and how to deal with it. */
struct s_path_result_view
{
	bool valid;
	s_path_node_position destination;
	long destination_node_index;
	real destination_distance;
	s_path_node_position start;
	bool complete;
	signed char step_count;
	byte step_index;
	s_path_step_view steps[4];
	long object_index;
	short type;
	bool is_goal_obstructed;
	s_path_location_view location;
};

bool path_build_transition_endpoints(long actor_index, s_path_node_position const *entry, s_path_search_state *state,
	s_pathfinding_data *pathfinding, long surface_index, s_path_node_position const *parent_point, long parent_node_index,
	long *parent_node_index_out, s_path_node_position *out, long *out_node_index);
void __stdcall path_smooth_steps(s_path_search_state *state, short count, s_path_step_view const *steps,
	short *out_count, s_path_step_view *out, bool *complete);
bool __stdcall avoidance_build_path_steps(long actor_index, s_path_search_state *state, short count,
	s_path_step_view const *steps, bool avoid, short *out_count,
	s_path_step_view *out, bool *complete, long *object_index, long *type, bool *flag);
bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);

bool path_is_jump_feasible(short type, point3f const *start, point3f const *alternate_start,
	point3f const *end, point3f const *alternate_end);

PRIVATE short path_collect_outgoing_links(s_pathfinding_data const *pathfinding,
	s_path_node_key_view const *node, s_path_link_view *links, s_path_search_state const *state);
PRIVATE bool path_expand_open_nodes(s_path_search_state *state);
PRIVATE void path_heap_sift_down(s_path_search_state *state, short index);
PRIVATE real path_segment_cost_modifier(s_path_search_state const *state, s_path_node_position const *start,
	point3f const *end, real *distance_out);

PRIVATE void path_heap_sift_up(s_path_search_state *state, short index);
PRIVATE void path_heap_push(s_path_search_state *state, short node_index, short cost);
short path_find_search_node(s_path_search_state *state, long node_index);
PRIVATE __declspec(noinline) void path_attractor_sample_segment(point3f const *attractor,
	point3f const *start, point3f const *end, point3f *out);

// @retail 0x270590
void path_source_assign_origin(s_path_source *source, s_path_node_position const *point, long node_index)
{
	s_path_input_view *input = (s_path_input_view *)source;
	input->start_valid = true;
	input->start = *point;
	input->start_node_index = node_index;
}

// Sets the attractor. Inside its radius a segment costs up to 1 + weight times its length, so a positive
// weight keeps the path away. The last parameter also makes the attractor an obstacle to steer around.
// @retail 0x2705c0
void path_source_configure_influence(s_path_source *source, point3f const *point,
	real radius, long object_index, real weight, bool unknown)
{
	s_path_input_view *input = (s_path_input_view *)source;
	input->attractor_valid = true;
	input->attractor_point = *point;
	input->attractor_object_index = object_index;
	input->attractor_radius = radius;
	input->attractor_weight = weight;
	input->avoids_attractor = unknown;
}

// Whether the location leaves out this edge. node_index is an edge index, as path_trace_sectors passes it.
// @retail 0x270600
PRIVATE bool path_location_has_blocked_edge(long node_index, s_path_location const *location)
{
	s_path_location_view const *view = (s_path_location_view const *)location;
	bool result = false;
	for (short i = 0; i < view->count; i++)
	{
		if (view->entries[i].link_type == NONE &&
			view->entries[i].node_index == node_index && (view->flags & (1 << i)))
		{
			result = true;
			break;
		}
	}
	return result;
}

// Goes back along the route from the sector while a straight line from the point still reaches the waypoint,
// and returns the last one reached. is_path_start tells whether that is the start of the path.
// False when the search never came to the sector.
// @retail 0x270640
PRIVATE bool path_find_approach_point(s_path_search_state *state, s_path_node_position const *point,
	long node_index, bool *is_path_start, s_path_node_position *out)
{
	short index = path_find_search_node(state, node_index);
	bool result = false;
	if (index != NONE)
	{
		s_path_lookup_view *lookup = (s_path_lookup_view *)state;
		s_path_node_key_view *node = &lookup->nodes[index];
		while (node->parent != NONE)
		{
			s_path_node_key_view *parent = &lookup->nodes[node->parent];
			if (point->output_index != parent->entry_point.output_index)
			{
				break;
			}
			s_path_trace_result trace;
			if (path_trace_horizontal_segment((s_pathfinding_data *)state->pathfinding, point, node_index,
				&parent->entry_point, parent->node_index, 0, &trace))
			{
				break;
			}
			node = &lookup->nodes[node->parent];
		}
		if (node->parent == NONE)
		{
			*is_path_start = true;
			*out = ((s_path_input_view *)&state->source)->start;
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

// Estimates the route length to the target in the sector given by the second parameter.
// Optional pointers a and b receive the minimum sampled attractor distance (zero without one) and direction.
// A missing sector gives false, FLT_MAX for both distances and a zero direction.
// @retail 0x270750
bool path_estimate_distance(byte *buffer, long unknown, s_actor_point_target const *target,
	real *distance, long a, long b)
{
	s_path_search_state *state = (s_path_search_state *)buffer;
	s_path_input_view *input = (s_path_input_view *)&state->source;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	real *attractor_distance = (real *)a;
	vector3f *direction = (vector3f *)b;
	bool result = false;
	short index = path_find_search_node(state, unknown);
	if (index != NONE)
	{
		s_path_node_key_view *node = &lookup->nodes[index];
		real path_distance = path_point_distance(&node->entry_point, target) + node->path_distance;
		real closest_distance;
		if (input->attractor_valid)
		{
			point3f start_point, end_point, closest;
			path_point_get_world_position(&node->entry_point, &start_point);
			path_point_get_world_position(target, &end_point);
			point3f const *attractor = &input->attractor_point;
			// Earlier segments contribute only samples strictly inside the attractor radius.
			path_attractor_sample_segment(attractor, &start_point, &end_point, &closest);
			vector3f delta;
			vector3d_from_points3d(attractor, &closest, &delta);
			closest_distance = (real)sqrt(delta.j * delta.j + delta.i * delta.i + delta.k * delta.k);
			if (closest_distance > node->attractor_distance)
				closest_distance = node->attractor_distance;
		}
		else
		{
			closest_distance = 0.0f;
		}
		if (attractor_distance)
		{
			*attractor_distance = closest_distance;
		}
		*distance = path_distance;
		result = true;
		if (direction)
		{
			short child = NONE;
			short current = index;
			real accumulated = 0.0f;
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
			while (current != NONE && accumulated < 0.8f)
			{
				node = &lookup->nodes[current];
				current = node->child;
				accumulated += node->entry_distance;
			}
			s_path_node_position const *end = current == NONE ? target : &node->entry_point;
			path_point_vector_between(&input->start, end, direction);
			vector3f_normalize_get_length(direction);
		}
	}
	else
	{
		if (attractor_distance)
		{
			*attractor_distance = FLT_MAX;
		}
		if (direction)
		{
			*direction = *g_real_math_zero_vector3d;
		}
		*distance = FLT_MAX;
	}
	return result;
}

// Follows parents back from the goal, collecting links for later exclusions and filling steps in route
// order. Returns the step count and marks the route incomplete if it exceeds the step limit or is cut
// after the first edge crossing more than 40 units from the start.
// @retail 0x270d90
PRIVATE short path_reconstruct_steps(long actor_index, s_path_search_state *state,
	s_path_result_view const *result, short node_index, short maximum_steps,
	s_path_step_view *steps, bool *complete_out, short *link_count_out,
	s_path_location_entry_view *links, short maximum_links)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	s_path_input_view const *input = (s_path_input_view *)&state->source;
	long edge_indices[40];
	short previous_index = NONE;
	s_path_node_key_view *previous = NULL;
	bool complete = true;
	short link_count = 0;
	s_path_node_key_view *node = &lookup->nodes[node_index];
	/* The number of steps to clear, later the index of the scan over them.
	   Written this way to match the original's code. */
	short index = MIN(node->depth + 1, maximum_steps);
	for (short i = 0; i < index; i++)
	{
		edge_indices[i] = NONE;
		steps[i].type = NONE;
		steps[i].link_index = NONE;
		steps[i].unknown02 = 0;
	}
	short count = 0;
	while (node_index != NONE)
	{
		node = &lookup->nodes[node_index];
		if (link_count < maximum_links)
		{
			s_path_links_data_view const *data = (s_path_links_data_view const *)state->pathfinding;
			bool usable = false;
			if (node->target.type != NONE)
				usable = true;
			else if (node->target.index >= 0 && node->target.index < data->edge_count)
				usable = TEST_FIELD_BIT(((dword)data->edges[node->target.index].flags >> 7) & 1);
			if (usable)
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
			bool special = false;
			if (count == 0)
				count = node->depth + 1;
			steps[node->depth].node_index = node->node_index;
			if (previous_index == NONE)
				steps[node->depth].point = result->destination;
			else
			{
				steps[node->depth].point = previous->entry_point;
				if (previous->target.type == NONE)
					edge_indices[node->depth] = previous->target.index;
			}
			if (node->target.type == 2 &&
				((s_path_links_data_view const *)state->pathfinding)->surfaces[node->target.index].landing_end_vertex_index == 0)
				special = true;
			if (node->target.type == 1 || node->target.type == 6 ||
				node->target.type == 5 || special)
			{
				s_path_node_key_view *parent = &lookup->nodes[node->parent];
				steps[node->depth - 1].type = node->target.type;
				steps[node->depth - 1].link_index = (short)node->target.index;
				path_build_transition_endpoints(actor_index, &node->entry_point, state, (s_pathfinding_data *)state->pathfinding,
					node->target.index, &parent->entry_point, parent->node_index, &parent->node_index,
					&steps[node->depth - 1].point, &steps[node->depth - 1].node_index);
			}
			else if (node->target.type == 2)
			{
				steps[node->depth - 1].type = node->target.type;
				steps[node->depth - 1].link_index = (short)node->target.index;
			}
		}
		previous_index = node_index;
		previous = node;
		node_index = node->parent;
	}
	// On edges longer than 2.4 radii, move the crossing as close as possible to the previous
	// point while staying at least 1.2 radii from both ends.
	real margin = input->radius * 1.2f;
	for (index = 0; index < count; index++)
	{
		long edge_index = edge_indices[index];
		if (edge_index >= 0 && edge_index < ((s_path_links_data_view const *)state->pathfinding)->edge_count && edge_index != 0xffff)
		{
			s_path_node_position const *previous_point = index > 0 ? &steps[index - 1].point : &input->start;
			s_path_edge_view const *edge = &((s_path_links_data_view const *)state->pathfinding)->edges[edge_index];
			s_path_node_position *point = &steps[index].point;
			/* The words are unsigned, so this test is always true. Kept as the original has it. */
			if ((long)edge->vertices[0] != NONE && (long)edge->vertices[1] != NONE)
			{
				point3f const *a = &((s_path_links_data_view const *)state->pathfinding)->vertices[edge->vertices[0]];
				point3f const *b = &((s_path_links_data_view const *)state->pathfinding)->vertices[edge->vertices[1]];
				vector3f edge_vector;
				vector3d_from_points3d(a, b, &edge_vector);
				vector3f offset;
				vector3d_from_points3d(a, &previous_point->point, &offset);
				real length = vector3f_normalize_get_length(&edge_vector);
				if (length > margin * 2.0f)
				{
					real projection = dot3f(&offset, &edge_vector);
					if (margin > projection)
						projection = margin;
					else if (projection > length - margin)
						projection = length - margin;
					vector3f_add_scaled((vector3f const *)a, &edge_vector, projection, (vector3f *)&point->point);
				}
			}
			real distance;
			s_path_node_position const *origin = &input->start;
			if (origin->output_index == point->output_index)
			{
				vector3f v;
				vector3d_from_points3d(&origin->point, &point->point, &v);
				distance = length_sq3f(&v);
			}
			else
			{
				point3f start, end;
				if (origin->output_index != NONE)
				{
					if (!path_node_point_to_world(origin->output_index, &origin->point, &start))
						start = origin->point;
				}
				else
				{
					start = origin->point;
				}
				if (point->output_index != NONE)
				{
					if (!path_node_point_to_world(point->output_index, &point->point, &end))
						end = point->point;
				}
				else
				{
					end = point->point;
				}
				vector3f v;
				vector3d_from_points3d(&start, &end, &v);
				distance = length_sq3f(&v);
			}
			if (distance > 1600.0f && index < count - 1)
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

// Smooths the route to the goal or to the closest point strictly inside its radius. Keeps up to four
// steps, with obstacle avoidance unless the actor bypasses it. Failed avoidance advances the flags
// to try another combination of excluded links.
// @retail 0x270930
bool path_finalize_actor_route(long actor_index, s_path_search_state *state, s_path_result_view *result)
{
	byte *actor = NULL;
	if (actor_index != NONE)
		actor = g_actors->data + (actor_index & 0xffff) * 0x888;
	s_path_input_view const *input = (s_path_input_view *)&state->source;
	s_path_destination_view const *destination = (s_path_destination_view *)state;
	s_path_closest_view const *closest = (s_path_closest_view *)state;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	result->valid = false;
	result->location = *(s_path_location_view *)&state->location;
	result->is_goal_obstructed = false;
	if (destination->destination_valid)
	{
		short index = path_find_search_node(state, destination->destination_node_index);
		if (index != NONE)
		{
			memcpy(&result->destination, &destination->destination, 24);
			result->destination_distance = 0.0f;
		}
		else if (destination->destination_radius > closest->distance)
		{
			index = closest->node_index;
			result->destination = closest->point;
			result->destination_node_index = lookup->nodes[index].node_index;
			result->destination_distance = closest->distance;
		}
		if (index != NONE)
		{
			s_path_step_view reconstructed_route[40], simplified_route[4], final_steps[4];
			s_path_location_entry_view links[10];
			short smoothed_count = 0, final_count = 0, link_count = 0;
			bool complete = true, success = true;
			short raw_count = path_reconstruct_steps(actor_index, state, result, index, 40,
				reconstructed_route, &complete, &link_count, links, 10);
			path_smooth_steps(state, raw_count, reconstructed_route, &smoothed_count, simplified_route, &complete);
			if (actor && actor[0x478])
			{
				final_count = smoothed_count > 4 ? 4 : smoothed_count;
				memcpy(final_steps, simplified_route, final_count * sizeof(*final_steps));
			}
			else
			{
				long object_index = NONE, type = NONE;
				bool avoid = state->forces_obstacle_avoidance;
				if (!avoid && result->location.flags > 0)
					avoid = (result->location.flags / (1 << (byte)result->location.count)) % 2 == 1;
				success = avoidance_build_path_steps(actor_index, state, smoothed_count, simplified_route, avoid,
					&final_count, final_steps, &complete, &object_index, &type, &result->is_goal_obstructed);
				if (success)
				{
					result->object_index = object_index;
					result->type = (short)type;
					if (object_index != NONE && actor_index != NONE && (short)type == 6)
					{
						real duration = (real)g_game_time_globals->ticks_per_second * 0.2f;
						long ticks;
						__asm { fld duration }
						__asm { fistp ticks }
						actor_behavior_queue_request(actor_index, 9, (short)ticks, 3, 1, 42, 3);
					}
				}
				else
				{
					result->object_index = NONE;
					result->type = NONE;
				}
			}
			// With no exclusions yet, save the first, last and middle links among the eligible
			// links collected in reverse order (up to ten).
			if (result->location.flags == 0)
			{
				s_path_location_view *location = &result->location;
				if (link_count > 0)
					location->entries[0] = links[0];
				if (link_count > 1)
					location->entries[1] = links[link_count - 1];
				if (link_count > 2)
					location->entries[2] = links[link_count / 2];
				location->count = link_count < 0 ? 0 : link_count > 3 ? 3 : link_count;
			}
			if (success)
			{
				result->complete = complete;
				result->step_count = (signed char)final_count;
				result->valid = true;
				result->step_index = 0;
				result->start = input->start;
				memcpy(result->steps, final_steps, final_count * sizeof(*final_steps));
				if (result->complete)
				{
					if (result->step_count > 0)
					{
						result->destination = result->steps[result->step_count - 1].point;
						result->destination_node_index = result->steps[result->step_count - 1].node_index;
					}
					else
					{
						result->destination = input->start;
						result->destination_node_index = input->start_node_index;
					}
					result->destination_distance = path_point_distance(&result->destination, &destination->destination);
					return result->valid;
				}
			}
			else if (++result->location.flags > 32)
				result->location.flags = 0;
		}
	}
	return result->valid;
}

// If the goal sector is unreachable, the search accepts a point at or inside the radius.
// Finalizing the route requires that fallback point to be strictly inside.
// @retail 0x2713c0
void path_set_destination(s_path_search_state *state, s_path_node_position const *point,
	long node_index, real radius)
{
	s_path_destination_view *destination = (s_path_destination_view *)state;
	destination->destination_valid = true;
	destination->destination = *point;
	destination->destination_node_index = node_index;
	destination->destination_radius = radius;
}

// Puts the start into the search as its first node. Fails when the start has no valid sector, lies at or
// below -1000 or is too far from the goal for a cost, which is kept in tenths of a unit in a short.
// @retail 0x2713f0
PRIVATE bool path_search_seed(s_path_search_state *state)
{
	s_path_input_view *input = (s_path_input_view *)&state->source;
	s_path_destination_view *destination = (s_path_destination_view *)state;
	bool result = false;
	if (!state->pathfinding)
	{
		return false;
	}
	long node_count = *(long *)state->pathfinding;
	if (input->start_node_index >= 0 && input->start_node_index < node_count &&
		input->start.point.z > -1000.0f)
	{
		real distance;
		long quantized;
		if (destination->destination_valid)
		{
			distance = path_point_distance(&input->start, &destination->destination);
			quantized = (long)(distance * 10.0f);
		}
		else
		{
			distance = 0.0f;
			quantized = 0;
		}
		if (quantized < 32767)
		{
			s_pathfinding_node *sector = &((s_pathfinding_data *)state->pathfinding)->nodes[input->start_node_index];
			short index = state->node_count++;
			s_path_lookup_view *lookup = (s_path_lookup_view *)state;
			s_path_node_key_view *node = &lookup->nodes[index];
			node->parent = NONE;
			node->previous_sector_index = NONE;
			node->node_index = input->start_node_index;
			node->entry_point = input->start;
			node->entry_distance = 0.0f;
			node->path_distance = 0.0f;
			node->attractor_distance = FLT_MAX;
			node->cost = 0.0f;
			node->estimated_distance = distance;
			node->quantized_cost = (short)quantized;
			node->depth = 0;
			node->blocks_same_kind = (sector->flags >> 12) & 1;
			node->is_wall_sector = (sector->flags & 0x3c0) != 0;
			node->uses_entry_position = false;
			node->target.type = NONE;
			node->target.index = NONE;
			if (destination->destination_valid)
			{
				state->closest_node_index = index;
				*(real *)((byte *)state + 0x94) = distance;
				*(s_path_node_position *)((byte *)state + 0x9c) = input->start;
				*(real *)((byte *)state + 0x98) = distance;
			}
			lookup->hash_table[(node->node_index & 511) * 8] = index;
			path_heap_push(state, index, (short)quantized);
			result = true;
		}
	}
	return result;
}

// Runs the search from the start. A failure moves the exclusion mask on: from 0 to 32, which leaves out
// nothing, from 32 back to 0, and any other value to the next one.
// @retail 0x2715a0
bool path_search_run(byte *buffer)
{
	s_path_search_state *state = (s_path_search_state *)buffer;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	s_path_closest_view *closest = (s_path_closest_view *)state;
	bool result = false;
	state->node_count = 0;
	state->heap_count = 1;
	memset(lookup->hash_table, 0xff, sizeof(lookup->hash_table));
	closest->node_index = NONE;
	closest->distance = FLT_MAX;
	closest->estimated_distance = FLT_MAX;
	if (path_search_seed(state))
	{
		result = path_expand_open_nodes(state);
	}
	if (!result)
	{
		if (state->location.exclusion_mask == 0)
		{
			state->location.exclusion_mask = 32;
		}
		else
		{
			s_path_location *location = &state->location;
			if (++location->exclusion_mask > 32)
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
	if (state->heap_count <= 1)
	{
		return NONE;
	}
	short index = state->heap[1].node;
	lookup->nodes[index].heap_index = NONE;
	if (--state->heap_count > 1)
	{
		state->heap[1] = state->heap[state->heap_count];
		path_heap_sift_down(state, 1);
	}
	return index;
}

/* The sector must match. If either uses_entry_position flag is set, the stored entry point
   must also lie within 0.3 units of the start of the link segment. */
static __forceinline bool path_node_matches_link(s_path_node_key_view const *candidate, s_path_link_view const *link)
{
	if (candidate->node_index != link->node_index)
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
	if (distance_squared > 0.09f)
	{
		return false;
	}
	return true;
}

/* Reuses a matching open node only for a lower cost. With no match, allocates a node if there is room.
   Returns NONE for a closed match, a cost that does not improve the match or a full table with no match. */
static __forceinline short path_link_child_node(s_path_search_state *state, s_path_link_view const *link, long quantized)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	short result = NONE;
	short hash = (short)((link->node_index & 511) * 8);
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
		hash = (short)((hash + 1) & 4095);
		next = lookup->hash_table[hash];
	}
	if (state->node_count < 1024)
	{
		result = state->node_count++;
		lookup->hash_table[hash] = result;
		lookup->nodes[result].heap_index = NONE;
	}
	return result;
}

/* Expands the cheapest open node until it reaches the goal sector or its estimated cost exceeds the
   cutoff based on the closest node. With a goal, succeeds if the closest distance is at most the goal
   radius. Without a goal, always succeeds. */
// @retail 0x271630
PRIVATE bool path_expand_open_nodes(s_path_search_state *state)
{
	s_path_input_view *input = (s_path_input_view *)&state->source;
	s_path_destination_view *destination = (s_path_destination_view *)state;
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	s_path_closest_view *closest = (s_path_closest_view *)state;
	s_path_location_view *location = (s_path_location_view *)&state->location;
	real radius = 0.2f > input->radius ? 0.2f : input->radius;
	bool volatile result = true;
	real link_penalty = input->link_penalty;
	s_path_link_view links[64];
	short index;
	while ((index = path_heap_pop(state)) != NONE)
	{
		s_path_node_key_view *node = &lookup->nodes[index];
		if (destination->destination_valid)
		{
			if (node->node_index == destination->destination_node_index)
			{
				closest->node_index = index;
				closest->distance = 0.0f;
				closest->point = destination->destination;
				break;
			}
			real limit = 5.0f > closest->distance ? 5.0f : closest->distance;
			if (node->estimated_distance > limit * 10.0f + closest->estimated_distance)
			{
				break;
			}
		}
		short count = path_collect_outgoing_links((s_pathfinding_data *)state->pathfinding, node, links, state);
		for (short i = 0; i < count; ++i)
		{
			s_path_link_view *link = &links[i];
			if (link->node_index == node->previous_sector_index && !link->uses_entry_position && !node->uses_entry_position)
			{
				continue;
			}
			if (!(link->flags & 1) || (node->blocks_same_kind && (link->flags & 0x1000)))
			{
				continue;
			}
			bool blocked = false;
			if (state->location.exclusion_mask > 0)
			{
				for (short j = 0; j < location->count; ++j)
				{
					if ((location->flags & (1 << j)) &&
						link->target.type == location->entries[j].link_type &&
						link->target.index == location->entries[j].node_index)
					{
						blocked = true;
						break;
					}
				}
			}
			if (blocked || (!input->can_cross_broken_surfaces && (link->flags & 2) &&
				pathfinding_sector_has_broken_surface((s_pathfinding_data *)state->pathfinding,
					&((s_pathfinding_data *)state->pathfinding)->nodes[link->node_index])))
			{
				continue;
			}
			real length_squared = link->vector.i * link->vector.i +
				link->vector.j * link->vector.j + link->vector.k * link->vector.k;
			if (link->requires_clearance && !link->is_surface_link && (radius * 2.0f) * (radius * 2.0f) > length_squared)
			{
				continue;
			}
			s_path_node_position point;
			vector3f_add_scaled((vector3f const *)&link->point.point, &link->vector, 0.5f, (vector3f *)&point.point);
			point.output_index = link->point.output_index;
			// With a goal and a link longer than both four units and the diameter, project the
			// goal onto the link, leaving a radius at each end. Otherwise use the midpoint.
			if (destination->destination_valid && length_squared > 16.0f &&
				length_squared > (radius * 2.0f) * (radius * 2.0f))
			{
				real const &length = (real)sqrt(length_squared);
				vector3f to_destination;
				path_point_vector_between(&link->point, &destination->destination, &to_destination);
				real t = dot3f(&link->vector, &to_destination) / length_sq3f(&link->vector);
				real margin = radius / length;
				if (margin > t)
				{
					t = margin;
				}
				else if (t > 1.0f - margin)
				{
					t = 1.0f - margin;
				}
				vector3f_add_scaled((vector3f const *)&link->point.point, &link->vector, t, (vector3f *)&point.point);
			}
			real distance = path_point_distance(&node->entry_point, &point);
			real entry_distance = distance;
			real path_distance = distance + node->path_distance;
			real attractor_distance;
			real entry_cost;
			if (input->attractor_valid)
			{
				real weight = path_segment_cost_modifier(state, &node->entry_point, &point.point, &attractor_distance);
				entry_cost = (weight + 1.0f) * entry_distance;
				attractor_distance = node->attractor_distance > attractor_distance ?
					attractor_distance : node->attractor_distance;
			}
			else
			{
				attractor_distance = 0.0f;
				entry_cost = entry_distance;
			}
			if (link_penalty > 0.0f && link->target.type != NONE)
			{
				switch (link->target.type)
				{
				case 1: case 2: case 5: case 6:
					entry_cost += link_penalty;
					break;
				}
			}
			real cost = node->cost + entry_cost;
			real estimated_distance = cost;
			real destination_distance;
			if (destination->destination_valid)
			{
				destination_distance = path_point_distance(&point, &destination->destination);
				estimated_distance = destination_distance + cost;
			}
			long quantized = (long)(estimated_distance * 10.0f);
			if (quantized >= 32767 || (input->distance_limit_valid && path_distance > input->distance_limit))
			{
				continue;
			}
			short next = path_link_child_node(state, link, quantized);
			if (next == NONE)
			{
				continue;
			}
			s_path_node_key_view *child = &lookup->nodes[next];
			child->parent = index;
			child->previous_sector_index = node->node_index;
			child->node_index = link->node_index;
			child->entry_point = point;
			child->entry_distance = entry_distance;
			child->attractor_distance = attractor_distance;
			child->path_distance = path_distance;
			child->cost = cost;
			child->estimated_distance = estimated_distance;
			child->quantized_cost = (short)quantized;
			child->blocks_same_kind = ((dword)link->flags >> 12) & 1;
			child->is_wall_sector = (link->flags & 0x3c0) > 0;
			child->uses_entry_position = link->uses_entry_position;
			child->target = link->target;
			switch (child->target.type)
			{
			case 1: case 5: case 6:
				child->depth = node->depth + 2;
				break;
			case 2:
				if (*(short *)((byte *)&((s_pathfinding_data *)state->pathfinding)->surfaces[child->target.index] + 0xa) == 0)
				{
					child->depth = node->depth + 2;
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
			if (child->heap_index == NONE)
			{
				path_heap_push(state, next, (short)quantized);
			}
			else
			{
				state->heap[child->heap_index].cost = (short)quantized;
				path_heap_sift_up(state, child->heap_index);
			}
			if (destination->destination_valid)
			{
				s_path_node_position entry_point = child->entry_point;
				if (destination->destination_radius > 0.0f && closest->distance > destination_distance)
				{
					closest->node_index = next;
					closest->distance = destination_distance;
					closest->point = entry_point;
					closest->estimated_distance = estimated_distance;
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

// Adds a node to the open heap. When the heap is full, the node is dropped.
// @retail 0x271fd0
PRIVATE void path_heap_push(s_path_search_state *state, short node_index, short cost)
{
	short index = state->heap_count;
	if (index < 1024)
	{
		state->heap_count = index + 1;
		state->heap[index].node = node_index;
		state->heap[index].cost = cost;
		path_heap_sift_up(state, index);
	}
}

/* Lists allowed surface links, then walks the edge ring of a walkable sector (bit 0) or a start
   sector with no other exits. The vertex words are unsigned, so comparisons with long NONE cannot
   reject them. Destination sectors also get a word-sized check. */
// @retail 0x272020
PRIVATE short path_collect_outgoing_links(s_pathfinding_data const *pathfinding,
	s_path_node_key_view const *node, s_path_link_view *links, s_path_search_state const *state)
{
	short count = 0;
	s_pathfinding_node const *nodes = pathfinding->nodes;
	long node_index = node->node_index;
	short output_index = node->entry_point.output_index;
	short surface_index = nodes[node_index].first_surface;
	if (pathfinding->surface_count > 0 && surface_index != NONE)
	{
		do
		{
			if (count >= 64)
			{
				break;
			}
			s_path_surface_link_view const *surface =
				(s_path_surface_link_view const *)&pathfinding->surfaces[surface_index];
			if (state->settings.flags & (1 << surface->type))
			{
				switch (surface->type)
				{
				case 0:
				{
					// Type 0 stores one edge index across the first two vertex words.
					long edge_index = *(long const *)&surface->takeoff_start_vertex_index;
					s_path_edge_view const *edge = (s_path_edge_view const *)&pathfinding->edges[edge_index];
					word next_node = edge->nodes[node_index != edge->nodes[1]];
					if ((long)next_node != NONE && next_node != (word)NONE)
					{
						s_path_link_view *link = &links[count];
						link->node_index = next_node;
						link->target.index = edge_index;
						link->target.type = NONE;
						link->flags = nodes[next_node].flags;
						point3f const *first_vertex = &pathfinding->vertices[edge->vertices[0]];
						point3f const *second_vertex = &pathfinding->vertices[edge->vertices[1]];
						link->point.point = *first_vertex;
						link->point.output_index = output_index;
						vector3d_from_points3d(first_vertex, second_vertex, &link->vector);
						link->requires_clearance = ((dword)edge->flags >> 7) & 1;
						link->is_surface_link = true;
						link->uses_entry_position = false;
						++count;
					}
					break;
				}
				case 1:
				case 6:
				{
					if ((long)surface->takeoff_start_vertex_index == NONE || (long)surface->takeoff_end_vertex_index == NONE ||
						(long)surface->landing_start_vertex_index == NONE || (long)surface->landing_end_vertex_index == NONE)
					{
						break;
					}
					if (!state->settings.ignores_jump_mask &&
						(state->settings.jump_type_mask & surface->jump_type_mask) <= 0)
					{
						break;
					}
					word next_node = surface->destination_node_index;
					if ((long)next_node == NONE || next_node == (word)NONE)
					{
						break;
					}
					short flags = nodes[next_node].flags;
					if (node->is_wall_sector)
					{
						vector3f delta;
						vector3d_from_points3d(&pathfinding->vertices[surface->takeoff_start_vertex_index],
							&node->entry_point.point, &delta);
						if (delta.i * delta.i + delta.j * delta.j + delta.k * delta.k > 0.09f)
						{
							break;
						}
					}
					if (!(surface->transition_flags & 1) && surface->source_output_index != surface->destination_output_index)
					{
						point3f const *from_vertex = &pathfinding->vertices[surface->takeoff_start_vertex_index];
						point3f const *end_vertex = &pathfinding->vertices[surface->landing_start_vertex_index];
						point3f start, end;
						path_node_point_to_world(surface->source_output_index, from_vertex, &start);
						path_node_point_to_world(surface->destination_output_index, end_vertex, &end);
						bool traversable = false;
						for (short type = 0; type < 6; ++type)
						{
							long bit = 1 << type;
							if ((state->settings.jump_type_mask & bit) && path_is_jump_feasible(type, &start, NULL, &end, NULL))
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
					point3f const *link_point = &pathfinding->vertices[surface->landing_start_vertex_index];
					point3f const *link_end = &pathfinding->vertices[surface->landing_end_vertex_index];
					s_path_link_view *link = &links[count];
					link->target.type = surface->type;
					link->target.index = surface_index;
					link->node_index = surface->destination_node_index;
					link->requires_clearance = true;
					link->is_surface_link = true;
					link->flags = flags | 1;
					link->point.point = *link_point;
					link->point.output_index = surface->destination_output_index;
					link->uses_entry_position = surface->type == 6;
					vector3d_from_points3d(link_point, link_end, &link->vector);
					++count;
					break;
				}
				// Types 2 and 5 store the destination sector first, then vertex indices.
				// Type 2 ends with a mode. Modes 1 and 2 require the entry point to be
				// within 0.3 units of the first vertex in the horizontal plane.
				case 2:
				{
					if ((long)surface->takeoff_end_vertex_index == NONE || (long)surface->landing_start_vertex_index == NONE)
					{
						break;
					}
					word next_node = surface->takeoff_start_vertex_index;
					if ((long)next_node == NONE || next_node == (word)NONE)
					{
						break;
					}
					point3f const *point = &pathfinding->vertices[surface->takeoff_end_vertex_index];
					if (surface->landing_end_vertex_index == 1 || surface->landing_end_vertex_index == 2)
					{
						real dx = node->entry_point.point.x - point->x;
						real dy = node->entry_point.point.y - point->y;
						if (dy * dy + dx * dx > 0.09f)
						{
							break;
						}
					}
					s_path_link_view *link = &links[count];
					link->target.index = surface_index;
					link->target.type = 2;
					link->node_index = surface->takeoff_start_vertex_index;
					link->flags = nodes[link->node_index].flags | 1;
					link->point.point = *point;
					link->point.output_index = output_index;
					link->vector = *g_real_math_zero_vector3d;
					link->requires_clearance = true;
					link->is_surface_link = true;
					link->uses_entry_position = surface->landing_end_vertex_index == 3;
					++count;
					break;
				}
				case 5:
				{
					if ((long)surface->takeoff_end_vertex_index == NONE || (long)surface->landing_start_vertex_index == NONE ||
						(long)surface->landing_end_vertex_index == NONE)
					{
						break;
					}
					word next_node = surface->takeoff_start_vertex_index;
					if ((long)next_node == NONE || next_node == (word)NONE)
					{
						break;
					}
					long flags = state->settings.marker_flags;
					if (!(((flags & 0x400) && (surface->transition_flags & 1)) ||
						((flags & 0x800) && (surface->transition_flags & 2)) ||
						((flags & 0x1000) && (surface->transition_flags & 4))))
					{
						break;
					}
					point3f const *point = &pathfinding->vertices[surface->landing_start_vertex_index];
					s_path_link_view *link = &links[count];
					link->target.index = surface_index;
					link->target.type = 5;
					link->node_index = surface->takeoff_start_vertex_index;
					link->flags = nodes[link->node_index].flags;
					link->point.point = *point;
					link->point.output_index = output_index;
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
	if ((nodes[node_index].flags & 1) || (count == 0 && node->parent == NONE))
	{
		long edge_index = nodes[node_index].first_edge;
		do
		{
			s_path_edge_view const *edge = (s_path_edge_view const *)&pathfinding->edges[edge_index];
			bool reverse = node_index == edge->nodes[1];
			long next_node = edge->nodes[!reverse];
			if (next_node != NONE && next_node != 0xffff)
			{
				s_path_link_view *link = &links[count];
				link->target.index = edge_index;
				link->node_index = next_node;
				link->target.type = NONE;
				link->flags = nodes[next_node].flags;
				link->requires_clearance = ((dword)edge->flags >> 7) & 1;
				link->is_surface_link = false;
				link->uses_entry_position = false;
				point3f const *first_vertex = &pathfinding->vertices[edge->vertices[0]];
				point3f const *second_vertex = &pathfinding->vertices[edge->vertices[1]];
				link->point.point = *first_vertex;
				link->point.output_index = output_index;
				vector3d_from_points3d(first_vertex, second_vertex, &link->vector);
				++count;
			}
			if (count == 64)
			{
				break;
			}
			edge_index = edge->next_edges[reverse];
		}
		while (edge_index != nodes[node_index].first_edge);
	}
	return count;
}

// Finds the search's node for a sector in the hash table, or NONE when the search has not reached it.
// @retail 0x272700
short path_find_search_node(s_path_search_state *state, long node_index)
{
	s_path_lookup_view *lookup = (s_path_lookup_view *)state;
	short hash_index = (node_index & 511) * 8;
	short result;
	do
	{
		result = lookup->hash_table[hash_index];
		hash_index = (hash_index + 1) & 4095;
	}
	while (result != NONE && lookup->nodes[result].node_index != node_index);
	return result;
}

static inline real squared_length_ijk(vector3f const *v)
{
	real sum = v->i * v->i;
	sum += v->j * v->j;
	sum += v->k * v->k;
	return sum;
}

// Picks the point of the segment from which the distance to the attractor is measured. The offset runs from
// the attractor to the start, so the projection has the opposite sign of the nearest point's. Outside the
// segment the end is used, on either side. The original does the same.
// @retail 0x272740
PRIVATE void path_attractor_sample_segment(point3f const *attractor,
	point3f const *start, point3f const *end, point3f *out)
{
	vector3f delta;
	vector3d_from_points3d(start, end, &delta);
	real length_squared = squared_length_ijk(&delta);
	if (length_squared > 0.0f)
	{
		vector3f offset;
		vector3d_from_points3d(attractor, start, &offset);
		real t = dot3f_jki(&offset, &delta) / length_squared;
		if (t < 0.0f || t > 1.0f)
		{
			*out = *end;
		}
		else
		{
			out->x = delta.i * t + start->x;
			out->y = delta.j * t + start->y;
			out->z = delta.k * t + start->z;
		}
	}
	else
	{
		*out = *start;
	}
}

static inline real squared_length_kij(vector3f const *v)
{
	real sum = v->k * v->k;
	sum += v->i * v->i;
	sum += v->j * v->j;
	return sum;
}

// How much the attractor adds to a segment's cost: its weight at the center, falling to zero at its radius.
// distance_out gets the distance, or FLT_MAX at or beyond the radius. The projection has the same
// reversed sign as in path_attractor_sample_segment.
// @retail 0x272810
PRIVATE real path_segment_cost_modifier(s_path_search_state const *state, s_path_node_position const *start,
	point3f const *end, real *distance_out)
{
	s_path_input_view const *input = (s_path_input_view const *)&state->source;
	real weight = 0.0f;
	real distance = FLT_MAX;
	point3f local_end;
	point3f local_attractor;
	path_node_point_from_world(start->output_index, end, &local_end);
	path_node_point_from_world(start->output_index, &input->attractor_point, &local_attractor);
	vector3f delta;
	vector3d_from_points3d(&start->point, &local_end, &delta);
	real length_squared = squared_length_kij(&delta);
	point3f closest;
	if (length_squared > g_math_real_zero)
	{
		vector3f offset;
		vector3d_from_points3d(&local_attractor, &start->point, &offset);
		real t = dot3f(&offset, &delta) / length_squared;
		if (t < 0.0f || t > 1.0f)
		{
			closest = local_end;
		}
		else
		{
			closest.x = delta.i * t + start->point.x;
			closest.y = delta.j * t + start->point.y;
			closest.z = delta.k * t + start->point.z;
		}
	}
	else
	{
		closest = start->point;
	}
	vector3d_from_points3d(&local_attractor, &closest, &delta);
	real distance_squared = length_sq3f(&delta);
	if (input->attractor_radius * input->attractor_radius > distance_squared)
	{
		distance = (real)sqrt(distance_squared);
		weight = (1.0f - distance / input->attractor_radius) * input->attractor_weight;
	}
	*distance_out = distance;
	return weight;
}
