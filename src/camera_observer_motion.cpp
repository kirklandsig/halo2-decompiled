// @flags /O2 /arch:SSE /Gr
/* How the camera observer moves a local player's view from one camera command to the next, keeps commands
   within their limits and holds the follow camera clear of walls. Also the search for the clusters that a
   camera sees: view windows spread from cluster to cluster through the portals between them. */
#include "collision_flags.h"
#include "base_definitions.h"
#include "camera_command.h"
#include "player_datum.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"
#include <math.h>
#include <string.h>
#include <float.h>

#include "projection_storage.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "vector_magnitudes.h"
#include "matrix_transform.h"
#include "axis_rotation.h"

#include "fullscreen_passes.h"
#include "view_limits.h"
#include "resource_requests.h"
#include "matrix4x3.h"
#include "orthonormal_vectors.h"
#include "real_math_validity.h"
#include "polygon2d_geometry.h"
#include "frustum_projection.h"
#include "visibility_query.h"
#include "structure_location.h"
#include "vector_dominant_axis.h"
#include "matrix_products.h"
#include "polygon_clip_and_projection.h"
#include "motion_smoothing.h"
#include "collision_queries.h"
#include "collision_result.h"
#include "render_visibility_lists.h"
#include "camera_observer_motion.h"

/* The view moves in six channels: position, offset, screen offset, distance, field of view and orientation.
   The first table has the number of values of each channel in the curves, the second in the state, where the
   orientation is a forward and an up vector instead of a rotation vector. The third has the greatest
   acceleration of each channel. */
short g_camera_observer_curve_stride_table[6] = { 3, 3, 2, 1, 1, 3 };
short g_camera_observer_state_stride_table[6] = { 3, 3, 2, 1, 1, 6 };
real const g_camera_observer_acceleration_limit_table[6] = { 1500.0f, 1500.0f, 1500.0f, 100000.0f, 100000.0f, 100000.0f };

/* Where the values of each channel start in the state of a camera (s_camera_observer_motion::target and current).
   The orientation is a forward and an up vector there. */
enum
{
	_camera_state_position = 0,
	_camera_state_offset = 3,
	_camera_state_screen_shift_x = 6,
	_camera_state_screen_shift_y,
	_camera_state_distance,
	_camera_state_field_of_view,
	_camera_state_forward,
	_camera_state_up = 13,
	k_camera_state_value_count = 16,
	k_camera_curve_value_count = 13
};

/* No point of a camera lies further out than this. */
#define k_world_limit 50000.0f

/* The camera observer of a local player. target has the values that the command asks for and current those of
   now, both in channel order. times holds the seconds left for each channel. fifth to constant are the
   coefficients of each value's curve over the time left, so first_derivative is the velocity with its sign
   turned. */
struct s_camera_observer_motion
{
	byte unknown00[8];
	dword flags;
	real target[k_camera_state_value_count];
	vector3f translation;
	byte unknown58[0x94 - 0x58];
	byte channel_flags[k_camera_channel_count];
	byte unknown9a[2];
	real times[k_camera_channel_count];
	byte unknownb4[2];
	byte follow_matrix;
	byte unknownb7;
	s_view_setup view;
	real current[k_camera_state_value_count];
	transform4x3f matrix;
	real first_derivative[k_camera_curve_value_count];
	real second_derivative[k_camera_curve_value_count];
	real fifth[k_camera_curve_value_count];
	real fourth[k_camera_curve_value_count];
	real third[k_camera_curve_value_count];
	real second[k_camera_curve_value_count];
	real first[k_camera_curve_value_count];
	real constant[k_camera_curve_value_count];
	real delta[k_camera_curve_value_count];
	byte unknown354[4];
};

// Computes the acceleration of each camera channel. A channel that would accelerate too hard ends its blend
// at once, together with the channels that have the same time left.
// @retail 0x1701f0
void camera_observer_step_acceleration(long player_index)
{
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + player_index;
	real *out = state->second_derivative;
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *time = state->times;
	for (long group = 0; group < k_camera_channel_count; ++group)
	{
		real t = *time - g_camera_observer_time_step;
		if (t > 0.0f)
		{
			real t2 = t * t;
			real t3 = t2 * t;
			for (short i = 0; i < g_camera_observer_curve_stride_table[group]; ++i)
			{
				out[i] = fifth[i] * t3 * 20.0f + fourth[i] * t2 * 12.0f + third[i] * t * 6.0f + second[i] * 2.0f;
				if (out[i] > g_camera_observer_acceleration_limit_table[group] || 0.0f - g_camera_observer_acceleration_limit_table[group] > out[i])
				{
					for (short other = 0; other < k_camera_channel_count; ++other)
						if (other != group && state->times[other] == *time)
							state->times[other] = 0.0f;
					*time = 0.0f;
				}
			}
		}
		else
			memset(out, 0, g_camera_observer_curve_stride_table[group] * sizeof(real));
		out += g_camera_observer_curve_stride_table[group];
		fifth += g_camera_observer_curve_stride_table[group];
		fourth += g_camera_observer_curve_stride_table[group];
		third += g_camera_observer_curve_stride_table[group];
		second += g_camera_observer_curve_stride_table[group];
		++time;
	}
}

// Computes the velocity of each channel, stored as the derivative with respect to the time left, so its sign is
// turned. When time runs out under a command that sets a view, it is the velocity of the last step, or zero for a
// cut. Without such a command the previous velocity stays in effect after the blend.
// @retail 0x1703f0
void camera_observer_step_velocity(long player_index)
{
	real inverse_dt = (real)(1.0 / g_camera_observer_time_step);
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + player_index;
	real *delta = state->delta;
	real *out = state->first_derivative;
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *first = state->first;
	real *time = state->times;
	byte *channel = state->channel_flags;
	for (short group = 0; group < k_camera_channel_count; ++group)
	{
		real t = *time - g_camera_observer_time_step;
		if (t > 0.0f)
		{
			real t2 = t * t;
			real t3 = t2 * t;
			real t4 = t3 * t;
			for (short i = 0; i < g_camera_observer_curve_stride_table[group]; ++i)
				out[i] = fifth[i] * t4 * 5.0f + fourth[i] * t3 * 4.0f + third[i] * t2 * 3.0f + second[i] * t * 2.0f + first[i];
		}
		else if ((state->flags & k_camera_command_sets_view_flag) && ((*channel & k_camera_channel_cuts_flag) || (state->flags & k_camera_command_cuts_flag)))
			memset(out, 0, g_camera_observer_curve_stride_table[group] * sizeof(real));
		else if (state->flags & k_camera_command_sets_view_flag)
		{
			for (short i = 0; i < g_camera_observer_curve_stride_table[group]; ++i)
				out[i] = 0.0f - delta[i] * inverse_dt;
		}
		long count = g_camera_observer_curve_stride_table[group];
		delta += count;
		out += count;
		fifth += count;
		fourth += count;
		third += count;
		second += count;
		first += count;
		++time;
		++channel;
	}
}

PRIVATE inline void camera_basis_cross_product(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

PRIVATE inline void camera_basis_set_position(point3f *point, real x, real y, real z)
{
	point->x = x;
	point->y = y;
	point->z = z;
}

PRIVATE inline void camera_observer_build_basis(vector3f const *forward, vector3f const *up, transform4x3f *matrix)
{
	matrix->scale = 1.0f;
	matrix->forward = *forward;
	camera_basis_cross_product(up, forward, &matrix->left);
	matrix->up = *up;
	camera_basis_set_position(&matrix->position, 0.0f, 0.0f, 0.0f);
}

__declspec(noinline) vector3f *axes_get_rotation_between(vector3f const *first_forward, vector3f const *first_up, vector3f const *second_forward, vector3f const *second_up, vector3f *out);

// Computes the rotation from one forward and up pair to another as an axis scaled by its angle.
// @retail 0x170c00
vector3f *axes_get_rotation_between(vector3f const *first_forward, vector3f const *first_up, vector3f const *second_forward, vector3f const *second_up, vector3f *out)
{
	transform4x3f first, second;
	camera_observer_build_basis(first_forward, first_up, &first);
	camera_observer_build_basis(second_forward, second_up, &second);
	return matrix4x3_rotation_between(&first, &second, out);
}

__declspec(noinline) void camera_observer_get_state_difference(real const *second, real const *first, real *out);

/* Gives the change from the state second to the state first: ten plain differences, then the rotation between
   their orientations as an axis scaled by its angle. The order of the parameters and the separate pointer for
   the output match the original's code. */
// @retail 0x170bb0
void camera_observer_get_state_difference(real const *second, real const *first, real *out)
{
	real *difference = out;
	long channel_index = 0;

	do
	{
		*difference++ = *first++ - *second++;
	} while (++channel_index < _camera_state_forward);
	for (; channel_index < _camera_state_forward + 1; channel_index++)
	{
		axes_get_rotation_between((vector3f const *)second, (vector3f const *)(second + 3),
			(vector3f const *)first, (vector3f const *)(first + 3), (vector3f *)difference);
		/* a forward and an up vector in the states, a rotation in the difference */
		second += 6;
		first += 6;
		difference += 3;
	}
}

// Turns two vectors about an axis by an angle equal to the length of the axis.
// @retail 0x170d70
void axes_rotate_by_vector(vector3f const *rotation, vector3f *forward, vector3f *up)
{
	vector3f axis = *rotation;
	real angle = normalize3d(&axis);

	if (angle != 0.f)
	{
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);

		vector3f_rotate_about_axis(forward, &axis, sine, cosine);
		vector3f_rotate_about_axis(up, &axis, sine, cosine);
	}
}

static inline bool real_is_finite(real value)
{
	return (*(long *)&value & 0x7f800000) != 0x7f800000;
}

static inline bool real_in_world_range(real value)
{
	return real_is_finite(value) && value >= -k_world_limit && value <= k_world_limit;
}

PRIVATE inline bool camera_axis_error_is_small(real value)
{
	return real_is_finite(value) && fabs(value) < 0.001f;
}

/* Advances each channel along its curve. When time runs out under a command that sets a view, the
   channel takes its target value. Otherwise it continues at its stored velocity. The last step corrects drift in
   the forward and up vectors. */
// @retail 0x170630
void camera_observer_step_state(long player_index)
{
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + player_index;
	real *current = state->current;
	real values[k_camera_curve_value_count];
	real *value = values;
	real *target = state->target;
	real *velocity = state->first_derivative;
	vector3f *up = (vector3f *)(state->current + _camera_state_up);
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *first = state->first;
	real *constant = state->constant;
	real *time = state->times;
	for (short group = 0; group < k_camera_channel_count; ++group)
	{
		/* Read through a const pointer to match the original's code. */
		real t = *time - *(real const *)&g_camera_observer_time_step;
		if (!(t > 0.0f) && (state->flags & k_camera_command_sets_view_flag))
		{
			for (short i = 0; i < g_camera_observer_state_stride_table[group]; ++i)
				current[i] = target[i];
		}
		else
		{
			if (t > 0.0f)
			{
				real t2 = t * t;
				real t3 = t2 * t;
				real t4 = t3 * t;
				real t5 = t4 * t;
				for (short i = 0; i < g_camera_observer_curve_stride_table[group]; ++i)
					value[i] = fifth[i] * t5 + fourth[i] * t4 + third[i] * t3 + second[i] * t2 + first[i] * t + constant[i];
			}
			else
			{
				for (short i = 0; i < g_camera_observer_curve_stride_table[group]; ++i)
					value[i] = -(velocity[i] * g_camera_observer_time_step);
			}
			if (group < _camera_channel_orientation)
			{
				for (short i = 0; i < g_camera_observer_curve_stride_table[group]; ++i)
					current[i] = value[i] + current[i];
			}
			else
				axes_rotate_by_vector((vector3f const *)value, (vector3f *)current, (vector3f *)(current + 3));
		}
		current += g_camera_observer_state_stride_table[group];
		target += g_camera_observer_state_stride_table[group];
		long count = g_camera_observer_curve_stride_table[group];
		value += count;
		velocity += count;
		fifth += count;
		fourth += count;
		third += count;
		second += count;
		first += count;
		constant += count;
		++time;
	}
	vector3f *forward = (vector3f *)(state->current + _camera_state_forward);
	if (!(camera_axis_error_is_small((forward->i * forward->i) + (forward->j * forward->j) + (forward->k * forward->k) - 1.0f) &&
		camera_axis_error_is_small((up->i * up->i) + (up->j * up->j) + (up->k * up->k) - 1.0f) &&
		camera_axis_error_is_small(dot3f(forward, up))))
	{
		vector3f left;
		cross3f_staged(up, forward, &left);
		cross3f_staged(forward, &left, up);
		normalize3d(forward);
		normalize3d(up);
	}
}

// Tells whether a point is finite and within the limits of the world.
// @retail 0x172350
bool point3f_is_in_world_bounds(point3f const *point)
{
	if (real_in_world_range(point->x) && real_in_world_range(point->y) && real_in_world_range(point->z))
		return true;
	return false;
}

// Tells whether a field of view is finite and between the least and the greatest allowed.
// @retail 0x1723e0
bool camera_field_of_view_is_valid(real value)
{
	if (real_is_finite(value) && value >= g_camera_minimum_fov && value <= g_camera_maximum_fov)
		return true;
	return false;
}

// Tells whether a follow distance is finite, not negative and not above the greatest allowed.
// @retail 0x172420
bool camera_distance_is_valid(real value)
{
	if (real_is_finite(value) && value >= g_math_real_zero && value <= g_camera_maximum_distance)
		return true;
	return false;
}

/* one hour */
#define k_longest_transition_seconds 3600.0f

// Tells whether a transition time is finite, not negative and not above the greatest allowed.
// @retail 0x172460
bool camera_transition_time_is_valid(real value)
{
	if (real_is_finite(value) && value >= g_math_real_zero && value <= k_longest_transition_seconds)
		return true;
	return false;
}

// Checks the axes, position, offset, velocity, distance, field of view and transition time. A null command
// fails, and a command that sets no view passes unchecked.
// @retail 0x1724a0
bool camera_command_is_valid(s_observer_command const *command)
{
	if (command && (!(command->flags & k_camera_command_sets_view_flag) ||
		(vectors_are_orthonormal(&command->forward, &command->up) &&
		point3f_is_in_world_bounds(&command->position) && point3f_is_in_world_bounds((point3f const *)&command->offset) &&
		vector3f_is_finite(&command->velocity) && camera_distance_is_valid(command->distance) &&
		camera_field_of_view_is_valid(command->field_of_view) && camera_transition_time_is_valid(command->timer))))
		return true;
	return false;
}

#define CAMERA_VALUE_CLAMP(value, minimum, maximum) \
	((value) = (value) < (minimum) ? (minimum) : (value) > (maximum) ? (maximum) : (value))

// Repairs a camera command by limiting its parts, or resets it if that is not enough.
// @retail 0x172520
void camera_command_make_valid(s_observer_command *command)
{
	if (!camera_command_is_valid(command))
	{
		if (!vectors_are_orthonormal(&command->forward, &command->up))
		{
			command->forward = *g_real_math_forward3d;
			command->up = *g_real_math_up3d;
		}
		CAMERA_VALUE_CLAMP(command->position.x, -k_world_limit, k_world_limit);
		CAMERA_VALUE_CLAMP(command->position.y, -k_world_limit, k_world_limit);
		CAMERA_VALUE_CLAMP(command->position.z, -k_world_limit, k_world_limit);
		CAMERA_VALUE_CLAMP(command->offset.i, -k_world_limit, k_world_limit);
		CAMERA_VALUE_CLAMP(command->offset.j, -k_world_limit, k_world_limit);
		CAMERA_VALUE_CLAMP(command->offset.k, -k_world_limit, k_world_limit);
		if (!vector3f_is_finite(&command->velocity))
			command->velocity = *g_real_math_zero_vector3d;
		CAMERA_VALUE_CLAMP(command->field_of_view, g_camera_minimum_fov, g_camera_maximum_fov);
		CAMERA_VALUE_CLAMP(command->distance, 0.0f, g_camera_maximum_distance);
		if (!camera_command_is_valid(command))
			camera_command_set_defaults((s_camera_command_defaults_view *)command);
	}
}

/* The room that the search for visible clusters has: for the clusters or the portals of a level, for the windows
   through which cameras see them, for the points of all the windows, and for those of one. */
enum
{
	k_visibility_cluster_limit = 512,
	k_visibility_window_limit = 256,
	k_visibility_point_limit = 5120,
	k_portal_maximum_point_count = 64
};

/* The windows of each cluster as a list: a bit for each list that is in use, the first window of each list and the
   window that follows each window. */
struct s_visibility_window_lists
{
	dword valid[k_visibility_cluster_limit / 32];
	short heads[k_visibility_cluster_limit];
	short next[k_visibility_window_limit];
};

PRIVATE __forceinline bool visibility_list_is_used(dword const *valid, long index)
{
	return (valid[index >> 5] & (1 << (index & 31))) != 0;
}

PRIVATE __forceinline void visibility_list_mark_used(dword *valid, long index)
{
	valid[index >> 5] |= 1 << (index & 31);
}

__declspec(noinline) void short_list_table_push(s_visibility_window_lists *table, short list_index, short value);

// Puts a value at the head of one list in a table of short lists.
// @retail 0x173b00
void short_list_table_push(s_visibility_window_lists *table, short list_index, short value)
{
	if (!visibility_list_is_used(table->valid, list_index))
	{
		table->next[value] = NONE;
		table->heads[list_index] = value;
		visibility_list_mark_used(table->valid, list_index);
	}
	else
	{
		table->next[value] = table->heads[list_index];
		table->heads[list_index] = value;
	}
}

struct s_ring_buffer
{
	long head; /* the next value to take out */
	long index; /* where the next value goes */
	short values[k_visibility_window_limit];
};

// Appends a window index to the ring of windows still to be spread.
// @retail 0x173b60
void visibility_window_queue_push(s_ring_buffer *buffer, short value)
{
	long index = buffer->index++;

	if (buffer->index == k_visibility_window_limit)
		buffer->index = 0;
	buffer->values[index] = value;
}

/* ---- the local players ---- */

/* the next local player in the game after index, or the first for NONE */
static inline long local_player_next(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Tests whether any local camera is strictly inside the radius. Mode 1 scales the distance by the
// ratio of the current field of view to the default, so a zoomed-in camera counts as nearer.
// A structure must be loaded when there are local players.
// @retail 0x172750
bool camera_observer_is_near_point(long mode, point3f const *point, real radius)
{
	bool result = false;
	real limit = radius * radius;

	for (long i = local_player_next(NONE); i != NONE; i = local_player_next(i))
	{
		s_camera_observer_view *player = NULL;
		real distance_squared;

		if (i != NONE && g_scenario_loaded_structure != NONE)
			player = &g_camera_observer_cameras[i].state;
		vector3f delta;
		vector3d_from_points3d(point, &player->position, &delta);
		distance_squared = delta.j * delta.j + delta.k * delta.k + delta.i * delta.i;
		if (mode == 1)
			distance_squared = player->field_of_view_ratio * player->field_of_view_ratio * distance_squared;
		if (limit > distance_squared)
		{
			result = true;
			break;
		}
	}
	return result;
}

/* ---- the windows of a camera ---- */

struct s_rect4
{
	real x0, x1, y0, y1;
};

/* the part that a window and a portal's projection share: bounds and corners on the view plane */
struct s_visibility_window_outline
{
	s_rect4 bounds;
	short count;
	short unknown12;
	point2f *points;
};

// Clips a portal's outline to a window and tells whether at least three corners are left. The branch for NONE
// never runs, as polygon2d_clip_to_polygon does not return it.
// @retail 0x173380
long visibility_window_clip(s_visibility_window_outline const *polygon, s_visibility_window_outline const *clip, s_visibility_window_outline *output)
{
	output->count = polygon2d_clip_to_polygon(polygon->count, polygon->points, clip->count,
		clip->points, k_portal_maximum_point_count, output->points, 0.0001f);
	if (output->count == NONE)
	{
		output->count = clip->count;
		memcpy(output->points, clip->points, clip->count * sizeof(point2f));
	}
	return output->count >= 3;
}

/* A window: the outline on the view plane through which a camera sees a cluster. previous_index is the window it was
   reached through and portal_index the portal between the two. The corners are pairs of numbers. */
struct s_visibility_window
{
	long camera_index;
	short previous_index;
	short portal_index;
	short cluster_index;
	short volume_index;
	s_rect4 rect;
	short corner_count;
	short unknown1e;
	real *corners;
	real distance;
	long merged_into_index;
	byte visited_portal_bits[k_visibility_cluster_limit / 8];
};

struct s_visibility_window_pool
{
	long count;
	s_visibility_window entries[k_visibility_window_limit];
	long corners_used;
	real corners[2 * k_visibility_point_limit];
};

/* the screen of a camera, inside its view volume data: bounds and corners */
struct s_visibility_camera_screen
{
	byte unknown00[0xa0];
	s_rect4 rect;
	byte unknown_b0[0x198 - 0xb0];
	long corner_count;
	real corners[1];
};

// Adds the first window of a camera: its whole screen, for the cluster that the camera is in.
// @retail 0x172bb0
short visibility_window_add_full_view(s_visibility_window_pool *pool, s_visibility_camera_screen *screen, short cluster_index, long camera_index)
{
	long count = pool->count++;
	short index = (short)count;
	s_visibility_window *entry = &pool->entries[index];

	entry->camera_index = camera_index;
	entry->previous_index = NONE;
	entry->portal_index = NONE;
	entry->volume_index = NONE;
	entry->merged_into_index = NONE;
	entry->cluster_index = cluster_index;
	entry->rect = screen->rect;

	real *corners = &pool->corners[pool->corners_used * 2];
	pool->corners_used += screen->corner_count;
	entry->corners = corners;
	memcpy(corners, screen->corners, screen->corner_count * (long)sizeof(point2f));
	entry->corner_count = (short)screen->corner_count;
	entry->distance = 0.0f;
	memset(entry->visited_portal_bits, 0, sizeof(entry->visited_portal_bits));
	return index;
}

// Walks back along the windows that a window was reached through to the one behind a given portal, or returns
// NONE.
// @retail 0x173350
short visibility_window_find_portal(s_visibility_window_pool *pool, short index, short portal_index)
{
	while (index != NONE)
	{
		s_visibility_window *entry = &pool->entries[index];

		if (entry->portal_index == portal_index)
			break;
		index = entry->previous_index;
	}
	return index;
}

/* ---- the clusters of the windows ---- */

static inline short list_head(s_visibility_window_lists const *lists, short list)
{
	return (lists->valid[list >> 5] & (1 << (list & 31))) ? lists->heads[list] : NONE;
}

/* The window after index. The walk along the list has no effect on the result. */
static inline short list_next(s_visibility_window_lists const *lists, short list, short index)
{
	short current = lists->heads[list];

	while (current != NONE && current != index)
		current = lists->next[current];
	return lists->next[index];
}

/* a visible cluster: the number of view volumes it is seen through and the first of them, for each camera */
struct s_visible_cluster_volumes
{
	short index;
	short counts[6];
	short heads[6];
};

struct s_portal_view_volume
{
	long identifier;
	long cluster_index;
	long plane_index;
	byte unknown0c[0x20 - 0xc];
	real distance;
	byte unknown24[0x108 - 0x24];
};

/* A camera as the search for visible clusters gets it, and the parts of it that are read here by their offsets:
   the part of the screen it fills, the points that bound it, and a distance beyond which it sees nothing. */
enum
{
	k_camera_view_size = 0x1bc,
	k_camera_view_has_far_limit_offset = 0x84,
	k_camera_view_far_limit_offset = 0x88,
	k_camera_view_screen_bounds_offset = 0xa0,
	k_camera_view_point_count_offset = 0x198,
	k_camera_view_points_offset = 0x19c
};

/* The parts of the loaded level's structure that the search reads by their offsets. */
enum
{
	k_structure_planes_offset = 0x18,
	k_structure_portal_count_offset = 0x5c,
	k_structure_portals_offset = 0x60,
	k_structure_fog_planes_offset = 0x68,
	k_structure_cluster_count_offset = 0x9c,
	k_structure_clusters_offset = 0xa0,

	k_structure_portal_size = 0x24,
	k_structure_portal_plane_offset = 4
};

/* the result of the search: the cameras, the clusters they see and the view volumes */
struct s_visible_cluster_collection
{
	short active; /* the number of cameras */
	byte unknown02[2];
	byte camera[k_camera_view_size];
	byte unknown1c0[0xa6c - 0x1c0];
	short cluster_count;
	s_visible_cluster_volumes clusters[128];
	byte unknown176e[2];
	long order[128];
	short volume_count;
	byte unknown1972[2];
	s_portal_view_volume volumes[512];
};

struct s_view_frustum;
struct s_frustum_camera_view;
#include "array_sort.h"

// Lists all clusters that may be seen from a cluster, by the visibility bits stored with the level, each with
// the whole view volume of the camera.
// @retail 0x1733e0
void visibility_find_potential_clusters(long cluster_index, s_visible_cluster_collection *collection, byte const *camera)
{
	memcpy(collection->camera, camera, sizeof(collection->camera));
	collection->active = 1;
	collection->cluster_count = 0;
	collection->volume_count = 0;
	if (cluster_index != NONE)
	{
		dword visible[16];
		s_structure_bsp_tag const *bits = g_loaded_level_section;
		cluster_get_visible_clusters(cluster_index, (s_cluster_visibility_bits_view const *)bits, visible);
		for (long i = 0; i < bits->list_count; ++i)
		{
			if ((visible[i >> 5] & (1 << (i & 31))) && collection->cluster_count < 128)
			{
				long index = collection->cluster_count;
				s_visible_cluster_volumes *cluster = &collection->clusters[index];
				collection->order[index] = index;
				cluster->index = (short)i;
				cluster->counts[0] = 0;
				cluster->heads[0] = NONE;
				++collection->cluster_count;
				short volume_index = collection->volume_count;
				if (volume_index < 512)
				{
					s_portal_view_volume *volume = &collection->volumes[volume_index];
					collection->volume_count = volume_index + 1;
					frustum_build_from_camera((s_frustum_camera_view const *)camera, 0, (box2f const *)(camera + k_camera_view_screen_bounds_offset), (s_view_frustum *)volume);
					++cluster->counts[0];
					if (cluster->heads[0] == NONE)
						cluster->heads[0] = volume_index;
				}
			}
		}
		c_array_sorter sorter;
		sorter.sort_4byte(collection->order, collection->cluster_count, visibility_cluster_sort_compare, collection);
	}
}

// Starting at entry_index, reserves a volume for each unmerged window. A failed frustum build uses
// a slot but does not count toward the cluster's volumes. Returns false if either table fills up
// before the list is complete.
// @retail 0x172ee0
bool visibility_windows_add_cluster(long *cluster_map, s_visibility_window_lists const *lists, s_visibility_window_pool *pool, byte const *cameras,
	long group, s_visible_cluster_collection *collection, long entry_index, long cluster_index)
{
	bool result = true;
	long cluster_slot = cluster_map[cluster_index];
	s_visible_cluster_volumes *cluster;
	if (cluster_slot != NONE)
		cluster = &collection->clusters[cluster_slot];
	else
	{
		short count = collection->cluster_count;
		if (count < 128)
		{
			cluster_slot = count;
			collection->cluster_count = count + 1;
			collection->order[cluster_slot] = cluster_slot;
			cluster_map[cluster_index] = cluster_slot;
			cluster = &collection->clusters[cluster_slot];
			cluster->index = (short)cluster_index;
			memset(cluster->counts, 0, sizeof(cluster->counts));
			memset(cluster->heads, 0xff, sizeof(cluster->heads));
		}
		else
			result = false;
	}
	if (result)
	{
		s_structure_bsp_tag const *geometry = g_loaded_level_section;
		do
		{
			short volume_index = collection->volume_count;
			if (volume_index >= 512)
			{
				result = false;
				break;
			}
			s_visibility_window *entry = &pool->entries[entry_index];
			if (entry->merged_into_index == NONE)
			{
				collection->volume_count = volume_index + 1;
				s_portal_view_volume *volume = &collection->volumes[volume_index];
				s_frustum_camera_view const *camera = (s_frustum_camera_view const *)(cameras + entry->camera_index * k_camera_view_size);
				if (frustum_build_from_camera(camera, entry->camera_index, (box2f const *)&entry->rect, (s_view_frustum *)volume))
				{
					volume->cluster_index = cluster_slot;
					volume->distance = entry->distance;
					entry->volume_index = volume_index;
					short portal_index = entry->portal_index;
					if (portal_index != NONE)
						volume->plane_index = *(long *)(*(byte **)((byte *)geometry + k_structure_portals_offset) + portal_index * k_structure_portal_size + k_structure_portal_plane_offset);
					else
						volume->plane_index = NONE;
					if (cluster->heads[group] == NONE)
						cluster->heads[group] = volume_index;
					++cluster->counts[group];
				}
			}
			entry_index = list_next(lists, (short)cluster_index, (short)entry_index);
		} while (entry_index != NONE);
	}
	return result;
}

PRIVATE __forceinline long visibility_cluster_get_first_window(s_visibility_window_lists const *lists, short index)
{
	if (visibility_list_is_used(lists->valid, index))
		return lists->heads[index];
	return NONE;
}

// Adds each reached cluster once, at the head of its window list. Stops when the result runs out of room.
// @retail 0x1730a0
void visibility_windows_add_all_clusters(s_visibility_window_lists const *lists, s_visibility_window_pool *pool, long *cluster_map,
	byte const *cameras, long group, s_visible_cluster_collection *collection)
{
	long count = pool->count;
	s_visibility_window *entry = pool->entries;
	for (long index = 0; index < count; ++index, ++entry)
	{
		long cluster_index = entry->cluster_index;
		if (index == (short)visibility_cluster_get_first_window(lists, (short)cluster_index))
		{
			if (!visibility_windows_add_cluster(cluster_map, lists, pool, cameras, group, collection, index, cluster_index))
				break;
		}
	}
}

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

static inline void rect4_union(s_rect4 *rect, s_rect4 const *other)
{
	real value;

	value = MIN(rect->x0, other->x0);
	rect->x0 = value;
	value = MAX(rect->x1, other->x1);
	rect->x1 = value;
	value = MIN(rect->y0, other->y0);
	rect->y0 = value;
	value = MAX(rect->y1, other->y1);
	rect->y1 = value;
}

static inline real rect4_area(s_rect4 const *rect)
{
	return (rect->y1 - rect->y0) * (rect->x1 - rect->x0);
}

/* Two windows become one when the rectangle around both is no more than this much larger than the two together. */
#define k_window_merge_area_ratio 1.5f

// Joins windows of a cluster that lie close together. The second window takes over the rectangle around both and
// the shorter distance.
// @retail 0x172c70
void visibility_windows_merge(s_visibility_window_lists *lists, s_visibility_window_pool *pool)
{
	for (long list = 0; list < g_loaded_level_section->list_count; list++)
	{
		long index = list_head(lists, (short)list);

		while (index != NONE)
		{
			s_visibility_window *entry = &pool->entries[index];
			long next = list_next(lists, (short)list, (short)index);

			while (next != NONE)
			{
				s_visibility_window *other = &pool->entries[next];
				s_rect4 merged = other->rect;

				rect4_union(&merged, &entry->rect);
				if (rect4_area(&merged) < (rect4_area(&other->rect) + rect4_area(&entry->rect)) * k_window_merge_area_ratio)
				{
					entry->merged_into_index = next;
					other->distance = MIN(entry->distance, other->distance);
					other->rect = merged;
					break;
				}
				next = list_next(lists, (short)list, (short)next);
			}
			index = list_next(lists, (short)list, (short)index);
		}
	}
}

/* ---- the view setup ---- */

/* the width of the screen over its height */
#define k_standard_aspect 1.3333334f

/* Computes the vertical field of view from the field of view and the aspect, and turns the forward and up
   vectors by the screen offset, about the world's up and then about the view's right. deviation becomes how
   far this moves the forward vector, measured on the plane one unit in front of the view. */
// @retail 0x171d90
void camera_view_update_projection(s_view_setup *view)
{
	vector3f original = view->forward;

	view->field_of_view_ratio = view->field_of_view / g_camera_default_fov;
	view->vertical_field_of_view = 2.0f * atan2((double)(tan(view->field_of_view * 0.5f) / view->aspect), 1.0);

	point2f angles;
	angles.x = (real)(atan((real)(tan(view->vertical_field_of_view * 0.5f) * view->screen_shift_x)));
	angles.y = (real)(atan((real)(tan(view->vertical_field_of_view * 0.5f) * view->screen_shift_y)));

	matrix3x3 rotation;
	real sine = (real)sin(angles.x);
	real cosine = (real)cos(angles.x);
	rotation_from_axis_sine_cosine(&rotation, g_real_math_up3d, sine, cosine);
	matrix3x3_rotate_vector(&rotation, &view->forward, &view->forward);
	matrix3x3_rotate_vector(&rotation, &view->up, &view->up);

	vector3f const *up = &view->up;
	vector3f right;
	cross3f_staged(&view->forward, up, &right);
	real right_sine = (real)sin(angles.y);
	rotation_from_axis_sine_cosine(&rotation, &right, right_sine, (real)cos(angles.y));
	matrix3x3_rotate_vector(&rotation, &view->forward, &view->forward);
	matrix3x3_rotate_vector(&rotation, &view->up, &view->up);

	real depth = dot3f(&view->forward, &original);
	vector3f_scale(&original, 1.0f / (depth > 0.0001f ? depth : 0.0001f), &original);
	vector3f difference;
	vector3d_from_points3d((point3f const *)&view->forward, (point3f const *)&original, &difference);
	view->deviation = magnitude3d(&difference);
}

// Fills a view from a position and axes, with the default field of view and a 4 to 3 screen.
// @retail 0x1726d0
void camera_view_build_from_axes(s_view_setup *view, point3f const *position, vector3f const *forward, vector3f const *up)
{
	memset(view, 0, sizeof(*view));
	view->position = *position;
	view->forward = *forward;
	view->up = *up;
	view->field_of_view = g_camera_default_fov;
	view->aspect = k_standard_aspect;
	location_find_for_position(&view->location, position);
	camera_view_update_projection(view);
}

/* A portal of the loaded level: an opening between the clusters behind and in front of its plane. */
struct s_portal_polygon_view
{
	short back_cluster_index;
	short front_cluster_index;
	long plane_index;
	byte unknown08[0x10];
	long flags;
	long count;
	point3f const *points;
};
CHECK_OFFSET(s_portal_polygon_view, flags, 0x18);
CHECK_SIZE(s_portal_polygon_view, k_structure_portal_size);

/* s_portal_polygon_view::flags: nothing is seen through the portal from this side. */
enum
{
	k_portal_blocks_view_from_behind_flag = 1 << 1,
	k_portal_blocks_view_from_front_flag = 1 << 4
};

/* From where a view sees a portal (s_portal_projection::state). At the plane of a portal both sides count. */
enum e_portal_view_side
{
	_portal_not_seen = 0,
	_portal_seen_from_behind,
	_portal_seen_from_front,
	_portal_seen_from_both_sides
};

enum { k_portal_test_point_limit = 128 };

/* A view this close to a portal's plane is at the portal, in world units. */
#define k_portal_touch_distance 0.015625

struct s_portal_view_context
{
	long field_0;
	struct s_planes
	{
		byte unknown00[0xc];
		plane3f const *planes;
	} *geometry;
	struct s_origin
	{
		byte unknown00[0x60];
		point3f position;
	} *origin;
};

// Tells whether the view's origin, moved straight onto a portal's plane, lies inside the portal. The test
// leaves out the axis that the plane faces most. The side is computed this way to match the original's code.
// @retail 0x173910
bool portal_contains_view_origin(s_portal_view_context const *context, s_portal_polygon_view const *polygon)
{
	point2f points[k_portal_test_point_limit];
	plane3f const *plane = &context->geometry->planes[polygon->plane_index];
	short axis = vector3f_get_dominant_axis(&plane->n);
	bool use_positive_side = (byte)(plane->n.n[axis] > 0.0f ? 1 : 0) != 0;
	s_portal_view_context::s_origin const *origin = context->origin;
	real distance = 0.0f - plane_distance_to_point(plane, &origin->position);
	point3f projected;
	projected.x = plane->n.i * distance + origin->position.x;
	projected.y = distance * plane->n.j + origin->position.y;
	projected.z = plane->n.k * distance + origin->position.z;
	point2f point;
	point.x = projected.n[g_projection_axis_order_table[axis * 2 + use_positive_side][0]];
	point.y = projected.n[g_projection_axis_order_table[axis * 2 + use_positive_side][1]];
	for (long i = 0; i < polygon->count; ++i)
	{
		point2f *destination = &points[i];
		point3f const *vertex = &polygon->points[i];
		destination->x = vertex->n[g_projection_axis_order_table[axis * 2 + use_positive_side][0]];
		destination->y = vertex->n[g_projection_axis_order_table[axis * 2 + use_positive_side][1]];
	}
	return polygon2d_is_point_inside(points, (short)polygon->count, &point, 0.0001f) != false;
}

/* Finds the e_portal_view_side of a portal from the number of points that are left of it in the view. One or two
   points, or a view at the plane, count as both sides. Without a point the portal is not seen, unless *inside
   comes back true: the view is at the plane and inside the portal. */
// @retail 0x173890
long portal_get_view_side(s_portal_view_context const *context, s_portal_polygon_view const *polygon, long point_count, bool *inside)
{
	plane3f const *plane = &context->geometry->planes[polygon->plane_index];
	s_portal_view_context::s_origin const *origin = context->origin;
	real distance = plane_distance_to_point(plane, &origin->position);
	long result;
	if (fabs(distance) > k_portal_touch_distance)
	{
		*inside = false;
		if (point_count <= 0)
		{
			result = _portal_not_seen;
		}
		else if (point_count >= 3)
		{
			result = distance < 0.0f ? _portal_seen_from_behind : _portal_seen_from_front;
		}
		else
		{
			result = _portal_seen_from_both_sides;
		}
	}
	else
	{
		*inside = portal_contains_view_origin(context, polygon);
		if (!*inside && point_count <= 0)
		{
			result = _portal_not_seen;
		}
		else
		{
			result = _portal_seen_from_both_sides;
		}
	}
	return result;
}

/* a portal as a camera sees it; state is an e_portal_view_side */
struct s_portal_projection
{
	long flags;
	byte state;
	byte unknown05;
	short back_cluster_index;
	short front_cluster_index;
	short unknown0a;
	real distance;
	box2f bounds;
	short count;
	short unknown22;
	point2f *points;
};

struct s_portal_projection_cache
{
	struct s_geometry
	{
		byte unknown00[0x60];
		s_portal_polygon_view *polygons;
	} *geometry;
	s_portal_view_context::s_planes *planes;
	byte *view;
	plane3f camera_plane;
	dword visited[k_visibility_cluster_limit / 32];
	s_portal_projection polygons[k_visibility_cluster_limit];
	long point_count;
	point2f points[k_visibility_point_limit];
};

/* The empty bounds: readers of g_real_math_empty_bounds2d take the first four values, readers of
   g_real_math_empty_bounds3d (frustum_projection.cpp) all six. */
struct s_bounds3d
{
	real x0, x1, y0, y1, z0, z1;
};

s_bounds3d g_math_empty_bounds;
box2f *g_real_math_empty_bounds2d = (box2f *)&g_math_empty_bounds;
#if GAME_BUILD
/* The bounds are zero until the program starts, which sets every minimum to the largest number and every
   maximum to the lowest, so that the first point added sets both. */
extern real const g_real_math_lowest_float, g_real_math_highest_float;
struct c_empty_bounds_initializer
{
	c_empty_bounds_initializer()
	{
		g_math_empty_bounds.x0 = g_real_math_highest_float;
		g_math_empty_bounds.x1 = g_real_math_lowest_float;
		g_math_empty_bounds.y0 = g_real_math_highest_float;
		g_math_empty_bounds.y1 = g_real_math_lowest_float;
		g_math_empty_bounds.z0 = g_real_math_highest_float;
		g_math_empty_bounds.z1 = g_real_math_lowest_float;
	}
};
static c_empty_bounds_initializer initialize_empty_bounds;
#endif

struct s_portal_point_pool
{
	long count;
	point2f points[k_visibility_point_limit];
};

/* What a portal seen from both sides gains around its bounds on the view plane. */
#define k_portal_bounds_margin 0.00390625f

/* The points of a portal are clipped at this distance in front of the camera. */
#define k_portal_clip_distance 0.0078125f

// Gets a portal as the camera sees it, worked out once for each camera. Returns NULL when there is no more room for
// points. A portal seen from both sides covers the screen if the camera is inside it, or else its bounds with a
// margin. One beyond the distance to which the camera sees is not seen.
// @retail 0x173520
s_portal_projection *portal_get_projection(long polygon_index, s_portal_projection_cache *cache)
{
	point3f transformed[k_portal_maximum_point_count];
	point3f clipped[k_portal_maximum_point_count];
	s_portal_projection *result = &cache->polygons[polygon_index];
	dword bit = 1 << (polygon_index & 31);
	long word_index = polygon_index >> 5;
	if (!(cache->visited[word_index] & bit))
	{
		if (k_visibility_point_limit - cache->point_count >= k_portal_maximum_point_count)
		{
			/* clip the portal and see from which side it shows */
			s_portal_polygon_view const *polygon = &cache->geometry->polygons[polygon_index];
			matrix4x3_apply_to_point_array((transform4x3f const *)(cache->view + 4), polygon->count, polygon->points, transformed);
			long count = polygon_clip_to_plane(&cache->camera_plane, true, k_portal_clip_distance, polygon->count, transformed, k_portal_maximum_point_count, clipped);
			bool inside;
			result->state = (byte)portal_get_view_side((s_portal_view_context const *)cache, polygon, count, &inside);
			/* back_cluster_index, front_cluster_index and flags are read by their offsets to keep the code of the port. */
			result->back_cluster_index = ((short const *)polygon)[0];
			result->front_cluster_index = ((short const *)polygon)[1];
			result->distance = FLT_MAX;
			box2f &bounds = result->bounds;
			bounds = *g_real_math_empty_bounds2d;

			/* take room for as many points as a portal can have; what is left over goes back below */
			s_portal_point_pool *pool = (s_portal_point_pool *)&cache->point_count;
			point2f *allocated = &pool->points[pool->count];
			pool->count += k_portal_maximum_point_count;
			result->points = allocated;
			result->count = (short)count;
			result->flags = *(long const *)((byte const *)polygon + (long)offsetof(s_portal_polygon_view, flags));
			if (result->state)
			{
				/* project the points, in the opposite order for a view from behind */
				long index = result->state == _portal_seen_from_behind ? count - 1 : 0;
				long step = result->state == _portal_seen_from_behind ? -1 : 1;
				long vertex_index = 0;
				long remaining = count;
				if (remaining > 0)
				for (; remaining != 0; --remaining)
				{
					point3f const *vertex = &clipped[vertex_index];
					point2f *point = result->points + index;
					real inverse = -1.0f / vertex->z;
					point->x = vertex->x * inverse;
					point->y = vertex->y * inverse;
					if (bounds.x0 > point->x)
						bounds.x0 = point->x;
					if (point->x > bounds.x1)
						bounds.x1 = point->x;
					if (bounds.y0 > point->y)
						bounds.y0 = point->y;
					if (point->y > bounds.y1)
						bounds.y1 = point->y;
					real distance = 0.0f - vertex->z;
					result->distance = result->distance > distance ? distance : result->distance;
					++vertex_index;
					index += step;
				}

				if (result->state == _portal_seen_from_both_sides)
				{
					if (inside)
					{
						real const &distance = result->distance;
						result->distance = (real)(distance > k_portal_touch_distance ? k_portal_touch_distance : result->distance);
						result->bounds = *(box2f *)(cache->view + k_camera_view_screen_bounds_offset);
						result->count = *(short *)(cache->view + k_camera_view_point_count_offset);
						memcpy(result->points, cache->view + k_camera_view_points_offset, *(long *)(cache->view + k_camera_view_point_count_offset) * sizeof(point2f));
					}
					else
					{
						bounds.x0 -= k_portal_bounds_margin;
						bounds.x1 += k_portal_bounds_margin;
						bounds.y0 -= k_portal_bounds_margin;
						bounds.y1 += k_portal_bounds_margin;
						box2f const &inflated = result->bounds;
						point2f *corners = result->points;
						corners[0].x = inflated.x0;
						corners[0].y = inflated.y0;
						corners[1].x = inflated.x1;
						corners[1].y = inflated.y0;
						corners[2].x = inflated.x1;
						corners[2].y = inflated.y1;
						corners[3].x = inflated.x0;
						corners[3].y = inflated.y1;
						result->count = 4;
					}
				}
				if (cache->view[k_camera_view_has_far_limit_offset] && result->distance > *(real *)(cache->view + k_camera_view_far_limit_offset))
					result->state = _portal_not_seen;
				long const &used = result->count;
				pool->count = (result->points - pool->points) + used;
			}
			cache->visited[word_index] |= bit;
		}
		else
			return 0;
	}
	return result;
}

struct s_cluster_portal_list_view
{
	byte unknown00[0x8c];
	long portal_count;
	short const *portals;
	byte unknown94[0xb0 - 0x94];
};

/* the end of s_visibility_window_pool as visibility_flood_through_portals reads it: the used count and the corners
   after it */
struct s_window_point_storage
{
	long used;
	point2f points[k_visibility_point_limit];
};

struct s_visibility_window_pool_view
{
	long count;
	s_visibility_window entries[k_visibility_window_limit];
	s_window_point_storage storage;
};

#define VISIBILITY_WINDOW_POINT_STORAGE(pool) (&((s_visibility_window_pool_view *)(pool))->storage)

// Follows each window in the queue through the open portals of its cluster: each portal that shows in the window
// gives a new window into the cluster behind it. A path goes through a portal only once. If the room for windows,
// points or the queue runs out, the search goes on with what is left and returns false.
// @retail 0x172840
bool __stdcall visibility_flood_through_portals(long camera_index, s_visibility_window_pool *pool, s_visibility_window_lists *lists,
	s_ring_buffer *queue, s_portal_projection_cache *cache)
{
	s_window_point_storage *storage = VISIBILITY_WINDOW_POINT_STORAGE(pool);
	bool result = true;
	bool pool_full = false;
	bool queue_full = false;
	bool projection_full = false;
	while (queue->head != queue->index)
	{
		long head = queue->head++;
		if (queue->head == k_visibility_window_limit)
			queue->head = 0;
		long index = queue->values[head];
		s_visibility_window *entry = &pool->entries[(short)index];
		word cluster_index = entry->cluster_index;
		s_cluster_portal_list_view const *cluster =
			&(*(s_cluster_portal_list_view **)((byte *)g_loaded_level_section + k_structure_clusters_offset))[(short)cluster_index];
		for (long portal = 0; portal < cluster->portal_count; ++portal)
		{
			long portal_index = cluster->portals[portal];
			s_portal_projection *polygon = portal_get_projection(portal_index, cache);
			if (polygon)
			{
				/* the portal must be new to the path, open, clear from this side and in the window */
				dword bit = 1 << (portal_index & 31);
				long word_index = portal_index >> 5;
				if (((dword *)entry->visited_portal_bits)[word_index] & bit)
					continue;
				if (!(((dword *)g_machine_portal_open_bits)[word_index] & bit))
					continue;
				if ((polygon->state == _portal_seen_from_behind && (polygon->flags & k_portal_blocks_view_from_behind_flag)) ||
					(polygon->state == _portal_seen_from_front && (polygon->flags & k_portal_blocks_view_from_front_flag)))
					continue;
				if (!((polygon->state == _portal_seen_from_behind && polygon->back_cluster_index == (short)cluster_index) ||
					(polygon->state == _portal_seen_from_front && polygon->front_cluster_index == (short)cluster_index) ||
					(polygon->state == _portal_seen_from_both_sides && visibility_window_find_portal(pool, (short)index, (short)portal_index) == NONE)))
					continue;
				box2f const *polygon_bounds = &polygon->bounds;
				s_rect4 const *entry_rect = &entry->rect;
				if (!(polygon_bounds->x1 >= entry_rect->x0 && entry_rect->x1 >= polygon_bounds->x0 &&
					polygon_bounds->y1 >= entry_rect->y0 && entry_rect->y1 >= polygon_bounds->y0))
					continue;

				/* the new window: the part of the portal that shows in the old one */
				long new_index = pool->count;
				if (new_index == k_visibility_window_limit || k_visibility_point_limit - storage->used < k_portal_maximum_point_count)
				{
					pool_full = true;
					continue;
				}
				++pool->count;
				s_visibility_window *next = &pool->entries[(short)new_index];
				point2f *allocated = &storage->points[storage->used];
				storage->used += k_portal_maximum_point_count;
				next->corners = (real *)allocated;
				if ((byte)visibility_window_clip((s_visibility_window_outline *)&polygon->bounds,
					(s_visibility_window_outline *)&entry->rect, (s_visibility_window_outline *)&next->rect))
				{
					long other_cluster = polygon->back_cluster_index == (short)cluster_index ? polygon->front_cluster_index : polygon->back_cluster_index;
					next->camera_index = camera_index;
					next->previous_index = (short)index;
					next->portal_index = (short)portal_index;
					next->cluster_index = (short)other_cluster;
					next->merged_into_index = NONE;
					next->volume_index = NONE;
					next->rect = *(s_rect4 *)g_real_math_empty_bounds2d;
					next->distance = polygon->distance;
					dword *portal_bits = (dword *)next->visited_portal_bits;
					memcpy(portal_bits, entry->visited_portal_bits, sizeof(next->visited_portal_bits));
					portal_bits[word_index] |= bit;
					long const &count = next->corner_count;
					storage->used = ((point2f *)next->corners - storage->points) + count;
					box2f_include_points((box2f *)&next->rect, (point2f *)next->corners, next->corner_count);
					short_list_table_push(lists, (short)other_cluster, (short)new_index);
					if ((queue->index + 1) % k_visibility_window_limit != queue->head)
						visibility_window_queue_push(queue, (short)new_index);
					else
						queue_full = true;
				}
				else
				{
					storage->used = (point2f *)next->corners - storage->points;
					--pool->count;
				}
			}
			else
				projection_full = true;
		}
	}
	if (pool_full)
		result = false;
	if (projection_full)
		result = false;
	if (queue_full)
		result = false;
	return result;
}

// Finds the clusters each camera sees through portals and the view volumes they are seen through.
// @retail 0x173130
void __stdcall visibility_find_clusters_through_portals(long camera_count, byte *cameras, long cluster_index,
	s_visible_cluster_collection *collection)
{
	s_visibility_window_pool pool;
	s_portal_projection_cache cache;
	long cluster_map[512];
	s_visibility_window_lists lists;
	s_ring_buffer queue;
	collection->active = (short)camera_count;
	if (cameras != collection->camera)
		memcpy(collection->camera, cameras, camera_count * k_camera_view_size);
	collection->cluster_count = 0;
	collection->volume_count = 0;
	if (cluster_index != NONE)
	{
		memset(cluster_map, 0xff, sizeof(cluster_map));
		byte *geometry = (byte *)g_loaded_level_section;
		for (long group = 0; group < camera_count; ++group)
		{
			byte *camera = cameras + group * k_camera_view_size;
			cache.geometry = (s_portal_projection_cache::s_geometry *)geometry;
			cache.planes = *(s_portal_view_context::s_planes **)(geometry + k_structure_planes_offset);
			cache.view = camera;
			memset(cache.visited, 0, ((*(long *)(geometry + k_structure_portal_count_offset) + 31) >> 5) * sizeof(dword));
			memset(lists.valid, 0, ((*(long *)(geometry + k_structure_cluster_count_offset) + 31) >> 5) * sizeof(dword));
			pool.count = 0;
			pool.corners_used = 0;
			cache.point_count = 0;
			cache.camera_plane.i = 0.0f;
			cache.camera_plane.j = 0.0f;
			cache.camera_plane.k = -1.0f;
			cache.camera_plane.d = 0.0f;
			queue.head = 0;
			short index = visibility_window_add_full_view(&pool, (s_visibility_camera_screen *)camera, (short)cluster_index, group);
			short_list_table_push(&lists, (short)cluster_index, index);
			queue.index = 1;
			queue.values[0] = index;
			visibility_flood_through_portals(group, &pool, &lists, &queue, &cache);
			visibility_windows_merge((s_visibility_window_lists *)&lists, &pool);
			visibility_windows_add_all_clusters((s_visibility_window_lists *)&lists, &pool, cluster_map, cameras, group, collection);
		}
	}
	{
		c_array_sorter sorter;
		sorter.sort_4byte(collection->order, collection->cluster_count, visibility_cluster_sort_compare, collection);
	}
}

// Writes the clear fraction on a hit and returns false on a miss. The narrow test skips fog planes
// when the starting point is inside fog.
// @retail 0x171d00
bool camera_trace_obstruction(point3f const *start, point3f const *end, real *fraction, bool narrow)
{
	s_collision_test_result collision;
	collision.material_type = NONE;
	unsigned long flags = k_collision_camera_obstruction_with_fog_mask;
	bool result = false;
	if (narrow)
	{
		flags = k_collision_camera_obstruction_mask;
	}
	vector3f direction;
	direction.i = end->x - start->x;
	direction.j = end->y - start->y;
	direction.k = end->z - start->z;
	if (collision_trace_line(flags, start, &direction, NONE, NONE,
		&collision))
	{
		*fraction = collision.t;
		result = true;
	}
	return result;
}

/* A cluster of the loaded level with its fog (k_fog_reference_plane_flag in structure_location.h) */
struct s_camera_cluster_fog_view
{
	byte unknown00[0x70];
	byte fog_reference;
	byte unknown71[0xb0 - 0x71];
};

struct s_camera_fog_plane_view
{
	short unknown00;
	short fog_index;
	plane3f plane;
	byte unknown14[4];
};

/* The four places around the camera that camera_shorten_distance_for_walls looks at stand this part of the distance
   away from it, about the sine of ten degrees. The edge of what is in the way is found by this many halvings. */
#define k_wall_probe_fraction 0.174f
/* The traces go this much further than the camera. */
#define k_wall_trace_extra_length 0.02f
enum
{
	k_wall_probe_count = 4,
	k_wall_edge_halvings = 10
};

/* Shortens the follow distance using traces to the centre and to four places around it. The offset extends the traces
   without increasing the follow distance. The order of the parameters and the extra parentheses match the original's
   code. */
// @retail 0x171830
void camera_shorten_distance_for_walls(point3f const *point, real *distance, vector3f const *forward, vector3f const *up, real offset)
{
	real center_fraction = 1.0f;

	/* In fog, the view meets the fog itself: leave it out of the traces. */
	s_location location;
	location_find_for_position(&location, point);
	bool narrow = false;
	if (location.cluster_index != NONE)
	{
		byte *geometry = (byte *)g_loaded_level_section;
		s_camera_cluster_fog_view *clusters = *(s_camera_cluster_fog_view **)(geometry + k_structure_clusters_offset);
		s_camera_cluster_fog_view *cluster = &clusters[location.cluster_index];
		if (cluster->fog_reference != k_cluster_without_fog)
		{
			s_camera_fog_plane_view *entry =
				&(*(s_camera_fog_plane_view **)(geometry + k_structure_fog_planes_offset))[cluster->fog_reference & k_fog_reference_index_mask];
			if (entry->fog_index != NONE)
			{
				if (cluster->fog_reference & k_fog_reference_plane_flag)
				{
					real plane_distance = (plane_distance_to_point(&entry->plane, point));
					if (plane_distance < 0.0f)
					{
						narrow = true;
					}
				}
				else
				{
					narrow = true;
				}
			}
		}
	}
	/* The camera sits behind the point, against the forward vector. The places around it lie along up and
	   along up x forward. */
	vector3f back;
	back.i = 0.0f - ((*distance + offset) * forward->i);
	back.j = 0.0f - ((*distance + offset) * forward->j);
	back.k = 0.0f - ((*distance + offset) * forward->k);
	point3f center;
	center.x = point->x + back.i;
	center.y = point->y + back.j;
	center.z = point->z + back.k;
	camera_trace_obstruction(point, &center, &center_fraction, narrow);
	vector3f const *best_offset = NULL;
	real best_sign;
	real best_fraction = center_fraction;
	real radius = *distance * k_wall_probe_fraction;
	vector3f offsets[2];
	offsets[0] = *up;
	vector3f side;
	side.i = up->j * forward->k - forward->j * up->k;
	side.j = forward->i * up->k - up->i * forward->k;
	side.k = forward->j * up->i - up->j * forward->i;
	offsets[0].i *= radius;
	offsets[0].j *= radius;
	offsets[0].k *= radius;
	offsets[1].i = side.i * radius;
	offsets[1].j = side.j * radius;
	offsets[1].k = side.k * radius;
	for (short sample = 0; sample < k_wall_probe_count; ++sample)
	{
		s_collision_test_result collision;
		collision.material_type = NONE;
		real sign = (real)((sample & 2) ? 1 : -1);
		vector3f const *displacement = &offsets[sample & 1];
		point3f target;
		target.x = displacement->i * sign + center.x;
		target.y = displacement->j * sign + center.y;
		target.z = displacement->k * sign + center.z;
		long flags = k_collision_camera_obstruction_with_fog_mask;
		if (narrow)
		{
			flags = k_collision_camera_obstruction_mask;
		}
		vector3f direction;
		vector3d_from_points3d(point, &target, &direction);
		if (collision_trace_line(flags, point, &direction, NONE, NONE,
			&collision) && collision.t < best_fraction)
		{
			best_fraction = collision.t;
			best_offset = displacement;
			best_sign = sign;
		}
	}
	real fraction;
	/* If an outer trace has a smaller clear fraction than the centre, halvings estimate the obstacle's edge. Its
	   position sets the blend between the two original fractions. */
	if (best_offset)
	{
		real lower = 0.0f;
		real upper = best_sign;
		real lower_fraction = center_fraction;
		real upper_fraction = best_fraction;
		for (long remaining = k_wall_edge_halvings; remaining; --remaining)
		{
			real middle = (upper + lower) * 0.5f;
			point3f target;
			target.x = (best_offset->i * middle) + center.x;
			target.y = (best_offset->j * middle) + center.y;
			target.z = (best_offset->k * middle) + center.z;
			real found_fraction;
			bool hit = camera_trace_obstruction(point, &target, &found_fraction, narrow);
			if (hit)
			{
				if (fabs(found_fraction - upper_fraction) < 0.1f)
				{
					upper = middle;
					upper_fraction = found_fraction;
					continue;
				}
			}
			lower = middle;
			lower_fraction = hit ? found_fraction : 1.0f;
		}
		real direction;
		if (upper_fraction > lower_fraction)
		{
			direction = lower;
		}
		else
		{
			direction = (real)(upper >= 0.0f);
		}
		real blend;
		if (direction != 0.0f)
		{
			blend = upper_fraction > lower_fraction ? lower : upper;
		}
		else
		{
			blend = 0.0f - (upper_fraction > lower_fraction ? lower : upper);
		}
		fraction = (1.0f - blend) * best_fraction + blend * center_fraction;
	}
	else
	{
		fraction = center_fraction;
	}
	*distance *= fraction;
}

/* the lowest float, and nothing changes it */
double g_camera_height_adjustment_guard = -3.4028234663852886e+38;

/* The point or vector is scaled by the matrix's scale, when that is not 1, and turned by its axes; the point
   is moved by its position as well. */
PRIVATE __forceinline void follow_matrix_point(transform4x3f const *matrix, point3f *point)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	point->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	point->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	point->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
}

PRIVATE __forceinline void follow_matrix_vector(transform4x3f const *matrix, vector3f *vector)
{
	real i = vector->i;
	real j = vector->j;
	real k = vector->k;
	if (matrix->scale != 1.0f)
	{
		i = matrix->scale * i;
		j = matrix->scale * j;
		k = matrix->scale * k;
	}
	vector->i = matrix->up.i * k + matrix->left.i * j + matrix->forward.i * i;
	vector->j = matrix->up.j * k + matrix->left.j * j + matrix->forward.j * i;
	vector->k = matrix->up.k * k + matrix->left.k * j + matrix->forward.k * i;
}

// Builds a local player's view from the camera channels: limits them, follows the matrix that the command may
// attach the camera to, and keeps the view clear of walls unless the command ignores them. When the view
// enters another cluster, the resources of the clusters next to it are requested.
// @retail 0x170fd0
void __stdcall camera_observer_build_view(long user_index)
{
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + user_index;

	/* The values of the channels, brought into their limits. */
	point3f position = *(point3f *)&state->current[_camera_state_position];
	transform4x3f const *matrix = &state->matrix;
	real distance;
	if (0.0f > state->current[_camera_state_distance])
		distance = 0.0f;
	else if (state->current[_camera_state_distance] > 3.4028235e38f)
		distance = 3.4028235e38f;
	else
		distance = state->current[_camera_state_distance];
	vector3f *up = (vector3f *)&state->current[_camera_state_up];
	vector3f *forward = (vector3f *)&state->current[_camera_state_forward];
	if (!vectors_are_orthonormal(forward, up))
	{
		*forward = *g_real_math_forward3d;
		*up = *g_real_math_up3d;
	}
	real field_of_view;
	if (g_camera_minimum_fov > state->current[_camera_state_field_of_view])
		field_of_view = g_camera_minimum_fov;
	else if (state->current[_camera_state_field_of_view] > g_camera_maximum_fov)
		field_of_view = g_camera_maximum_fov;
	else
		field_of_view = state->current[_camera_state_field_of_view];
	state->current[_camera_state_field_of_view] = field_of_view;
	if (-k_world_limit > position.x)
		position.x = -k_world_limit;
	else if (position.x > k_world_limit)
		position.x = k_world_limit;
	if (-k_world_limit > position.y)
		position.y = -k_world_limit;
	else if (position.y > k_world_limit)
		position.y = k_world_limit;
	if (-k_world_limit > position.z)
		position.z = -k_world_limit;
	else if (position.z > k_world_limit)
		position.z = k_world_limit;
	if (0.0f > distance)
		distance = 0.0f;
	else if (distance > g_camera_maximum_distance)
		distance = g_camera_maximum_distance;

	/* The offset lies in the direction of the view, seen from above. */
	vector2f direction;
	direction.i = forward->i;
	direction.j = state->current[_camera_state_forward + 1];
	normalize2d_fast(&direction);
	position.x += state->current[_camera_state_offset + 1] * direction.j + state->current[_camera_state_offset] * direction.i;
	position.y = state->current[_camera_state_offset] * direction.j - state->current[_camera_state_offset + 1] * direction.i + position.y;
	position.z = state->current[_camera_state_offset + 2] + position.z;

	/* The axes, the speed and the lens of the view. */
	vector3f *view_forward = &state->view.forward;
	state->view.forward = *(vector3f *)&state->current[_camera_state_forward];
	/* the derivative is over the time left, so its sign is turned */
	state->view.velocity.i = 0.0f - state->first_derivative[0];
	state->view.velocity.j = 0.0f - state->first_derivative[1];
	state->view.velocity.k = 0.0f - state->first_derivative[2];
	vector3f *view_up = &state->view.up;
	state->view.up = *(vector3f *)&state->current[_camera_state_up];
	state->view.field_of_view = field_of_view;
	state->view.screen_shift_x = state->current[_camera_state_screen_shift_x];
	state->view.screen_shift_y = state->current[_camera_state_screen_shift_y];
	state->view.aspect = k_standard_aspect;
	camera_view_update_projection(&state->view);

	/* A command can give all this in the space of something that moves. */
	if (state->follow_matrix)
	{
		follow_matrix_point(matrix, &position);
		follow_matrix_vector(&state->matrix, &state->view.velocity);
		follow_matrix_vector(&state->matrix, view_forward);
		follow_matrix_vector(&state->matrix, view_up);
		vector3f const *translation = &state->translation;
		vector3f *view_motion = &state->view.velocity;
		vector3f_add(view_motion, translation, &state->view.velocity);
	}

	/* Step back from the point by the distance, or as far as the walls allow. */
	if (!(state->flags & k_camera_command_ignores_walls_flag) && distance != 0.0f)
		camera_shorten_distance_for_walls(&position, &distance, view_forward, view_up, k_wall_trace_extra_length);
	state->view.position.x = position.x - state->view.forward.i * distance;
	state->view.position.y = position.y - state->view.forward.j * distance;
	state->view.position.z = position.z - state->view.forward.k * distance;
	CAMERA_VALUE_CLAMP(state->view.position.x, -k_world_limit, k_world_limit);
	CAMERA_VALUE_CLAMP(state->view.position.y, -k_world_limit, k_world_limit);
	CAMERA_VALUE_CLAMP(state->view.position.z, -k_world_limit, k_world_limit);

	/* Where in the level the view is now. */
	s_location location;
	location_find_for_position(&location, &state->view.position);
	if (location.cluster_index != NONE)
	{
		if (location.cluster_index != state->view.location.cluster_index)
		{
			long new_cluster = location.cluster_index;
			if (new_cluster >= 0 && new_cluster < *(long *)((byte *)g_loaded_level_section + k_structure_cluster_count_offset))
				cluster_predict_adjacent_resources(new_cluster);
		}
		state->view.location = location;
	}
	long player_index = NONE;
	if (user_index != NONE)
		player_index = g_local_player_assignments->entries[user_index];
	/* A player that has spawned but has no unit now also asks for the resources around its saved cluster. */
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->unit_index == NONE && !(player->flags & k_player_initial_spawn_flag) && *g_camera_observer_saved_clusters == g_scenario_loaded_structure)
	{
		long cluster_index = g_camera_observer_saved_clusters[user_index + 1];
		if (cluster_index >= 0 && cluster_index < *(long *)((byte *)g_loaded_level_section + k_structure_cluster_count_offset))
			cluster_predict_adjacent_resources(cluster_index);
	}
	/* The guard never comes near zero, so this never runs. */
	if ((real)fabs(g_camera_height_adjustment_guard) < 0.05f)
		state->view.position.z -= 3.4028235e38f;
}
