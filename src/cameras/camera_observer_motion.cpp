// @flags /O2 /arch:SSE /Gr
/* The observer checks camera commands and blends each local player's view.
   camera_observer_advance in resource_requests.cpp steps through the blend.
   camera_observer_build_view places the camera, checks for walls unless the command
   disables the check, and predicts which resources the view may need.
   camera_observer_is_near_point tests whether any assigned local camera is within a given radius.

   The second subject of the file is separate from the observer. Visibility searches find
   clusters (regions of the level) a camera may see. visibility_query.cpp and
   view_projection_and_weather.cpp call them.
   visibility_find_potential_clusters uses the level's visibility bits and door positions.
   visibility_find_clusters_through_portals follows portals (flat openings between clusters)
   and records which part of the view reaches each cluster. */
#include "collision_flags.h"
#include "bit_vector.h"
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

#include "view_limits.h"
#include "resource_requests.h"
#include "matrix4x3.h"
#include "orthonormal_vectors.h"
#include "real_math_validity.h"
#include "polygon2d_geometry.h"
#include "frustum_projection.h"
#include "visible_clusters.h"
#include "visibility_query.h"
#include "structure_location.h"
#include "vector_dominant_axis.h"
#include "matrix_products.h"
#include "polygon_clip_and_projection.h"
#include "box2f_include_points.h"
#include "collision_queries.h"
#include "collision_result.h"
#include "render_visibility_lists.h"
#include "camera_observer_motion.h"
#include "structure_geometry.h"
#include "array_sort.h"
#include "value_limits.h"

/* Each channel is a part of the view with its own blend time.
   The channels are position, offset, screen shift, distance, field of view and orientation.
   The first two tables count values per channel in the curves and the state. The state uses
   forward and up vectors instead of a rotation vector. The third limits acceleration per component. */
short g_camera_observer_curve_stride_table[k_camera_channel_count] = { 3, 3, 2, 1, 1, 3 };
short g_camera_observer_state_stride_table[k_camera_channel_count] = { 3, 3, 2, 1, 1, 6 };
real const g_camera_observer_acceleration_limit_table[k_camera_channel_count] = { 1500.0f, 1500.0f, 1500.0f, 100000.0f, 100000.0f,
	100000.0f };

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
	k_camera_state_value_count = 16
};

/* The limit on each coordinate of a camera position or offset. */
#define k_world_limit 50000.0f

/* The camera observer of a local player (s_camera_observer in resource_requests.cpp shows the parts that take a command).
   The step functions and view builder use this layout to read g_camera_observer_cameras.
   command points to the incoming command. Only a command that sets a view replaces the saved one.
   target holds the requested values and current the blended values, both in channel order.
   times holds the seconds left for each channel. fifth through constant hold the coefficients of each
   displacement curve. Its variable is time remaining, so first_derivative is the negative of velocity. */
struct s_camera_observer_motion
{
	dword signature;
	s_observer_command *command;

	/* The saved command, with its target channels laid out for the curve calculations. */
	dword flags;
	real target[k_camera_state_value_count];
	vector3f command_velocity;
	transform4x3f command_object_matrix;
	long command_object_index;
	real command_timer;
	byte channel_flags[k_camera_channel_flag_bytes]; /* One per channel and two spare bytes. */
	real times[k_camera_channel_count];
	bool is_awaiting_command;
	bool has_received_command;
	byte is_following_object;	/* Position and axes in current are relative to object_matrix. The finished view is in world space. */
	byte unknownb7; /* Unidentified byte before the finished view. */
	s_view_setup state; /* The finished view. In the step functions, state is a pointer to the whole record. */
	struct
	{
		point3f position;
		vector3f offset;
		real screen_shift_x, screen_shift_y;
		real distance;
		real field_of_view;
		vector3f forward, up;
	} current;
	transform4x3f object_matrix;
	real first_derivative[k_camera_curve_value_count];
	real second_derivative[k_camera_curve_value_count];
	real fifth[k_camera_curve_value_count];
	real fourth[k_camera_curve_value_count];
	real third[k_camera_curve_value_count];
	real second[k_camera_curve_value_count];
	real first[k_camera_curve_value_count];
	real constant[k_camera_curve_value_count];
	real delta[k_camera_curve_value_count];
	dword end_signature;
};
CHECK_SIZE(s_camera_observer_motion, sizeof(s_camera_observer_state_view));
CHECK_OFFSET(s_camera_observer_motion, flags, 0x8);
CHECK_OFFSET(s_camera_observer_motion, command_object_matrix, 0x58);
CHECK_OFFSET(s_camera_observer_motion, times, 0x9c);
CHECK_OFFSET(s_camera_observer_motion, is_awaiting_command, 0xb4);
CHECK_OFFSET(s_camera_observer_motion, end_signature, 0x354);
CHECK_OFFSET(s_camera_observer_motion, state, 0xb8);
CHECK_OFFSET(s_camera_observer_motion, current, 0x10c);
CHECK_OFFSET(s_camera_observer_motion, current.forward, 0x134);
CHECK_OFFSET(s_camera_observer_motion, current.up, 0x140);

// Computes each channel's acceleration at the end of the step, or zero if time runs out.
// A component over its limit clears this channel's timer and all others with the same time left.
// Accelerations already computed stay unchanged.
// @retail 0x1701f0
void camera_observer_step_acceleration(long user_index)
{
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + user_index;
	real *out = state->second_derivative;
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *time = state->times;
	for (long channel = 0; channel < k_camera_channel_count; ++channel)
	{
		real t = *time - g_camera_observer_time_step;
		if (t > 0.0f)
		{
			real t2 = t * t;
			real t3 = t2 * t;
			for (short i = 0; i < g_camera_observer_curve_stride_table[channel]; ++i)
			{
				out[i] = fifth[i] * t3 * 20.0f + fourth[i] * t2 * 12.0f + third[i] * t * 6.0f + second[i] * 2.0f;
				if (out[i] > g_camera_observer_acceleration_limit_table[channel] ||
					0.0f - g_camera_observer_acceleration_limit_table[channel] > out[i])
				{
					for (short other = 0; other < k_camera_channel_count; ++other)
						if (other != channel && state->times[other] == *time)
							state->times[other] = 0.0f;
					*time = 0.0f;
				}
			}
		}
		else
			memset(out, 0, g_camera_observer_curve_stride_table[channel] * sizeof(real));
		out += g_camera_observer_curve_stride_table[channel];
		fifth += g_camera_observer_curve_stride_table[channel];
		fourth += g_camera_observer_curve_stride_table[channel];
		third += g_camera_observer_curve_stride_table[channel];
		second += g_camera_observer_curve_stride_table[channel];
		++time;
	}
}

// Computes each channel's velocity at the end of the step and stores it in first_derivative.
// The sign is reversed because the curve runs in time remaining.
// At expiry, a saved view command uses the remaining displacement divided by the time step.
// A reset flag on either the channel or the saved command gives zero instead.
// If the saved command sets no view, the previous velocity stays in effect at expiry.
// @retail 0x1703f0
void camera_observer_step_velocity(long user_index)
{
	real inverse_dt = (real)(1.0 / g_camera_observer_time_step);
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + user_index;
	real *delta = state->delta;
	real *out = state->first_derivative;
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *first = state->first;
	real *time = state->times;
	byte *channel_flags = state->channel_flags;
	for (short channel = 0; channel < k_camera_channel_count; ++channel)
	{
		real t = *time - g_camera_observer_time_step;
		if (t > 0.0f)
		{
			real t2 = t * t;
			real t3 = t2 * t;
			real t4 = t3 * t;
			for (short i = 0; i < g_camera_observer_curve_stride_table[channel]; ++i)
				out[i] = fifth[i] * t4 * 5.0f + fourth[i] * t3 * 4.0f + third[i] * t2 * 3.0f + second[i] * t * 2.0f + first[i];
		}
		else if ((state->flags & k_camera_command_sets_view_flag) &&
			((*channel_flags & k_camera_channel_resets_blend_flag) || (state->flags & k_camera_command_resets_blend_flag)))
			memset(out, 0, g_camera_observer_curve_stride_table[channel] * sizeof(real));
		else if (state->flags & k_camera_command_sets_view_flag)
		{
			for (short i = 0; i < g_camera_observer_curve_stride_table[channel]; ++i)
				out[i] = 0.0f - delta[i] * inverse_dt;
		}
		long count = g_camera_observer_curve_stride_table[channel];
		delta += count;
		out += count;
		fifth += count;
		fourth += count;
		third += count;
		second += count;
		first += count;
		++time;
		++channel_flags;
	}
}

// Computes the left axis from up and forward. The output must be separate from both.
PRIVATE inline void camera_basis_cross_product(vector3f const *up, vector3f const *forward, vector3f *result)
{
	result->i = up->j * forward->k - up->k * forward->j;
	result->j = up->k * forward->i - up->i * forward->k;
	result->k = up->i * forward->j - up->j * forward->i;
}

// Sets the origin of the camera frame.
PRIVATE inline void camera_basis_set_position(point3f *point, real x, real y, real z)
{
	point->x = x;
	point->y = y;
	point->z = z;
}

// Builds a camera frame at the origin with unit scale. The left axis is up crossed with forward.
PRIVATE inline void camera_observer_build_basis(vector3f const *forward, vector3f const *up, transform4x3f *matrix)
{
	matrix->scale = 1.0f;
	matrix->forward = *forward;
	camera_basis_cross_product(up, forward, &matrix->left);
	matrix->up = *up;
	camera_basis_set_position(&matrix->position, 0.0f, 0.0f, 0.0f);
}

// The separate declarations keep both rotation and state difference calls out of line.
__declspec(noinline) vector3f *axes_get_rotation_between(vector3f const *first_forward, vector3f const *first_up,
	vector3f const *second_forward, vector3f const *second_up, vector3f *out);

// Returns out with the shortest rotation between the two forward and up pairs.
// Its axis is scaled by the angle in radians. Very small rotations give zero.
// @retail 0x170c00
vector3f *axes_get_rotation_between(vector3f const *first_forward, vector3f const *first_up,
	vector3f const *second_forward, vector3f const *second_up, vector3f *out)
{
	transform4x3f first, second;
	camera_observer_build_basis(first_forward, first_up, &first);
	camera_observer_build_basis(second_forward, second_up, &second);
	return matrix4x3_rotation_between(&first, &second, out);
}

__declspec(noinline) void camera_observer_get_state_difference(real const *current, real const *target, real *out);

/* Writes ten target-minus-current differences followed by the shortest rotation from current to target.
   The rotation vector is zero for very small turns.
   The parameter order and separate output pointer match the original's code. */
// @retail 0x170bb0
void camera_observer_get_state_difference(real const *current, real const *target, real *out)
{
	real *difference = out;
	long value_index = 0;

	do
	{
		*difference++ = *target++ - *current++;
	} while (++value_index < _camera_state_forward);

	// The last channel takes one pass. Each state ends in forward and up, the difference in one rotation vector.
	for (; value_index < _camera_state_forward + 1; value_index++)
	{
		axes_get_rotation_between((vector3f const *)current, (vector3f const *)(current + k_vector3f_component_count),
			(vector3f const *)target, (vector3f const *)(target + k_vector3f_component_count), (vector3f *)difference);
		current += 2 * k_vector3f_component_count;
		target += 2 * k_vector3f_component_count;
		difference += k_vector3f_component_count;
	}
}

// Turns forward and up about rotation by its length in radians, ignoring angles below 0.0001.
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

/* Returns true if the value is finite. A finite value has at least one clear exponent bit. */
static inline bool real_is_finite(real value)
{
	return (*(long *)&value & k_real_math_exponent_mask) != k_real_math_exponent_mask;
}

// Tests a single coordinate against the finite world bounds.
static inline bool real_in_world_range(real value)
{
	return real_is_finite(value) && value >= -k_world_limit && value <= k_world_limit;
}

#define k_camera_axis_error_limit 0.001f

// Tests whether a squared length minus one or the dot product of the axes is within tolerance.
PRIVATE inline bool camera_axis_error_is_small(real value)
{
	return real_is_finite(value) && fabs(value) < k_camera_axis_error_limit;
}

/* Advances each camera channel by one time step. A channel with time left follows its curve.
   On expiry it takes its target if the saved command sets a view, or coasts at its stored
   velocity otherwise. The last step checks the forward and up vectors for drift. */
// @retail 0x170630
void camera_observer_step_state(long user_index)
{
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + user_index;
	/* The curve loop walks the channels as consecutive reals. The up and forward pointers
	   refer to state->current.up and state->current.forward. They use scalar offsets
	   because direct member addresses change the generated code. */
	real *current = (real *)&state->current;
	real values[k_camera_curve_value_count];
	real *value = values;
	real *target = state->target;
	real *negative_velocity = state->first_derivative;
	vector3f *up = (vector3f *)((real *)&state->current + _camera_state_up);
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *first = state->first;
	real *constant = state->constant;
	real *time = state->times;
	for (short channel = 0; channel < k_camera_channel_count; ++channel)
	{
		/* Evaluate the displacement at the end of this step. The caller counts down the timers afterward.
		   Read through a const pointer to match the original's code. */
		real t = *time - *(real const *)&g_camera_observer_time_step;
		if (!(t > 0.0f) && (state->flags & k_camera_command_sets_view_flag))
		{
			for (short i = 0; i < g_camera_observer_state_stride_table[channel]; ++i)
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
				for (short i = 0; i < g_camera_observer_curve_stride_table[channel]; ++i)
					value[i] =
						fifth[i] * t5 + fourth[i] * t4 + third[i] * t3 + second[i] * t2 + first[i] * t + constant[i];
			}
			else
			{
				// Coasting requires the saved command to have no view. An incoming command can leave it unchanged.
				for (short i = 0; i < g_camera_observer_curve_stride_table[channel]; ++i)
					value[i] = -(negative_velocity[i] * g_camera_observer_time_step);
			}
			// A single rotation turns the camera's forward and up vectors.
			if (channel < _camera_channel_orientation)
			{
				for (short i = 0; i < g_camera_observer_curve_stride_table[channel]; ++i)
					current[i] = value[i] + current[i];
			}
			else
				axes_rotate_by_vector((vector3f const *)value, (vector3f *)current,
					(vector3f *)(current + k_vector3f_component_count));
		}
		current += g_camera_observer_state_stride_table[channel];
		target += g_camera_observer_state_stride_table[channel];
		long count = g_camera_observer_curve_stride_table[channel];
		value += count;
		negative_velocity += count;
		fifth += count;
		fourth += count;
		third += count;
		second += count;
		first += count;
		constant += count;
		++time;
	}

	// Correct drift beyond tolerance. Parallel axes give a zero up vector.
	vector3f *forward = (vector3f *)((real *)&state->current + _camera_state_forward);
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

// Returns true for a nonnull command that sets no view or passes all the view checks.
// Only the common transition time is checked, not the individual channel timers.
// @retail 0x1724a0
bool camera_command_is_valid(s_observer_command const *command)
{
	if (command && (!(command->flags & k_camera_command_sets_view_flag) ||
		(vectors_are_orthonormal(&command->forward, &command->up) &&
		point3f_is_in_world_bounds(&command->position) &&
		point3f_is_in_world_bounds(&command->offset.xyz) &&
		vector3f_is_finite(&command->velocity) && camera_distance_is_valid(command->distance) &&
		camera_field_of_view_is_valid(command->field_of_view) && camera_transition_time_is_valid(command->timer))))
		return true;
	return false;
}

#define CAMERA_VALUE_CLAMP(value, minimum, maximum) \
	((value) = (value) < (minimum) ? (minimum) : (value) > (maximum) ? (maximum) : (value))

// Repairs a nonnull camera command in place or resets it to request no view.
// Replaces invalid axes with the defaults, zeros nonfinite velocity and clamps position,
// offset, field of view and distance. A remaining error, such as an invalid common timer,
// clears the command and restores the default axes and field of view.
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
			/* The defaults view derives from s_observer_command and adds no fields. */
			camera_command_set_defaults((s_camera_command_defaults_view *)command);
	}
}

/* ---- the window lists and the queue of the portal search ---- */

/* A window is the part of the screen through which a cluster can be seen.
   Each camera has separate point pools for projected portals and clipped windows.
   Each projection and clipped window reserves 64 points. The full view uses its outline size. */
enum
{
	k_visibility_window_limit = 256,
	k_visibility_point_limit = 5120,
	k_portal_maximum_point_count = 64
};

/* Each cluster has a list of windows. A bit in valid marks the list as in use.
   heads holds the first window index for each list and next links the windows together. */
struct s_visibility_window_lists
{
	dword valid[k_game_cluster_mask_words];
	short heads[k_maximum_clusters];
	short next[k_visibility_window_limit];
};

// Returns true if this cluster has a window list.
PRIVATE __forceinline bool visibility_list_is_used(dword const *valid, long index)
{
	return (valid[index >> k_bit_vector_dword_shift] & (1 << (index & k_bit_vector_dword_mask))) != 0;
}

// Marks the cluster as having a window list.
PRIVATE __forceinline void visibility_list_mark_used(dword *valid, long index)
{
	valid[index >> k_bit_vector_dword_shift] |= 1 << (index & k_bit_vector_dword_mask);
}

/* Adds a window to the head of a cluster's list.
   The original calls this helper even when a window starts a new list. */
__declspec(noinline) void short_list_table_push(s_visibility_window_lists *table, short cluster_index, short window_number);

// Puts the window first in the list of views into this cluster.
// @retail 0x173b00
void short_list_table_push(s_visibility_window_lists *table, short cluster_index, short window_number)
{
	if (!visibility_list_is_used(table->valid, cluster_index))
	{
		table->next[window_number] = NONE;
		table->heads[cluster_index] = window_number;
		visibility_list_mark_used(table->valid, cluster_index);
	}
	else
	{
		table->next[window_number] = table->heads[cluster_index];
		table->heads[cluster_index] = window_number;
	}
}

struct s_visibility_window_queue
{
	long head; /* index of the next value to take out */
	long tail; /* where the next value goes */
	short values[k_visibility_window_limit];
};

// Queues a window for the portal search. The caller must leave one slot empty
// in the circular queue because equal indices mean empty.
// @retail 0x173b60
void visibility_window_queue_push(s_visibility_window_queue *buffer, short window_number)
{
	long index = buffer->tail++;

	if (buffer->tail == k_visibility_window_limit)
		buffer->tail = 0;
	buffer->values[index] = window_number;
}

/* ---- the local players ---- */

/* Returns the next assigned local user index after index, or NONE if none remains.
   Pass NONE to start with the first assigned user.
   This file keeps its own loop to match the original's code. */
static inline long local_player_next(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < k_local_player_limit; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// Tests whether any local camera is strictly inside the radius. With _camera_distance_with_zoom the distance
// shrinks with the field of view, so a zoomed-in camera counts as nearer.
// A structure must be loaded when there are local players.
// @retail 0x172750
bool camera_observer_is_near_point(long mode, point3f const *point, real radius)
{
	bool result = false;
	real limit = radius * radius;

	for (long i = local_player_next(NONE); i != NONE; i = local_player_next(i))
	{
		s_camera_observer_view *view = NULL;
		real distance_squared;

		if (i != NONE && g_scenario_loaded_structure != NONE)
			view = &g_camera_observer_cameras[i].view;
		vector3f delta;
		vector3d_from_points3d(point, &view->position, &delta);
		distance_squared = delta.j * delta.j + delta.k * delta.k + delta.i * delta.i;
		if (mode == _camera_distance_with_zoom)
			distance_squared = view->field_of_view_ratio * view->field_of_view_ratio * distance_squared;
		if (limit > distance_squared)
		{
			result = true;
			break;
		}
	}
	return result;
}

/* ---- the windows of a camera ---- */

/* A window and a projected portal each hold this outline starting at their rectangle.
   Both records keep the fields flat because nesting the outline changes the generated code. */
struct s_visibility_window_outline
{
	box2f bounds;
	short count;
	short padding12;
	point2f *points;
};

#define k_portal_polygon_tolerance 0.0001f

// Clips a portal's outline to a window and tells whether at least three corners are left. The branch for NONE
// never runs, as polygon2d_clip_to_polygon does not return it.
// @retail 0x173380
long visibility_window_clip(s_visibility_window_outline const *polygon, s_visibility_window_outline const *clip,
	s_visibility_window_outline *output)
{
	output->count = polygon2d_clip_to_polygon(polygon->count, polygon->points, clip->count,
		clip->points, k_portal_maximum_point_count, output->points, k_portal_polygon_tolerance);
	if (output->count == NONE)
	{
		output->count = clip->count;
		memcpy(output->points, clip->points, clip->count * sizeof(point2f));
	}
	return output->count >= 3;
}

/* The corners lie on the view plane one unit ahead of the camera. previous_index links
   to the window that revealed this one and portal_index names the opening between them. */
struct s_visibility_window
{
	long camera_index;
	short previous_index;
	short portal_index;
	short cluster_index;
	short volume_index;
	box2f rect;
	short corner_count;
	short padding1e;
	point2f *corners;
	real nearest_depth; /* Last portal depth, zero for the full view. Merges keep the minimum. */
	long merged_into_index;
	byte visited_portal_bits[k_machine_portal_limit / 8];
};

/* Projected portals and clipped windows each have their own pool of points on the view plane. */
struct s_visibility_point_pool
{
	long count;
	point2f points[k_visibility_point_limit];
};

struct s_visibility_window_pool
{
	long count;
	s_visibility_window entries[k_visibility_window_limit];
	s_visibility_point_pool storage;
};

// Adds the camera's first window and returns its index in the pool.
// The window covers the whole screen for the starting cluster of the search.
// @retail 0x172bb0
short visibility_window_add_full_view(s_visibility_window_pool *pool, s_planar_camera const *camera,
	short cluster_index, long camera_index)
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
	entry->rect = camera->volume.rectangle;

	point2f *corners = &pool->storage.points[pool->storage.count];
	pool->storage.count += camera->outline.count;
	entry->corners = corners;
	memcpy(corners, camera->outline.points, camera->outline.count * (long)sizeof(point2f));
	entry->corner_count = (short)camera->outline.count;
	entry->nearest_depth = 0.0f;
	memset(entry->visited_portal_bits, 0, sizeof(entry->visited_portal_bits));
	return index;
}

// Follows the chain of previous windows and returns the index of the first window
// reached through the given portal, or NONE. The search includes the starting window.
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

// Returns the first window index for the cluster, or NONE for an unused list.
static inline short list_head(s_visibility_window_lists const *lists, short list)
{
	return (lists->valid[list >> k_bit_vector_dword_shift] & (1 << (list & k_bit_vector_dword_mask))) ?
		lists->heads[list] : NONE;
}

/* Returns the index of the next window, or NONE at the end of the list.
   The walk along the list has no effect on the result. */
static inline short list_next(s_visibility_window_lists const *lists, short list, short index)
{
	short current = lists->heads[list];

	while (current != NONE && current != index)
		current = lists->next[current];
	return lists->next[index];
}

// Lists potentially visible clusters using visibility bits and door positions, up to the collection limit.
// A frustum is the volume of space seen through a rectangle. Each cluster counts one
// full view volume even if an empty rectangle prevents the builder from filling it in.
// A starting cluster of NONE gives an empty list.
// @retail 0x1733e0
void visibility_find_potential_clusters(long cluster_index, s_visible_cluster_collection *collection,
	s_planar_camera const *camera)
{
	memcpy(collection->cameras, camera, sizeof(collection->cameras[0]));
	collection->camera_count = 1;
	collection->cluster_count = 0;
	collection->volume_count = 0;
	if (cluster_index != NONE)
	{
		dword visible[k_game_cluster_mask_words];
		s_structure_bsp_tag const *structure = g_loaded_level_section;
		// The visibility view reads the structure's rows of bits, doors and clusters.
		cluster_get_visible_clusters(cluster_index, (s_cluster_visibility_bits_view const *)structure, visible);
		for (long i = 0; i < structure->cluster_count; ++i)
		{
			if ((visible[i >> k_bit_vector_dword_shift] & (1 << (i & k_bit_vector_dword_mask))) &&
				collection->cluster_count < k_visible_cluster_limit)
			{
				long index = collection->cluster_count;
				s_visible_cluster_volumes *cluster = &collection->clusters[index];
				collection->order[index] = index;
				cluster->index = (short)i;
				cluster->counts[0] = 0;
				cluster->heads[0] = NONE;
				++collection->cluster_count;
				short volume_index = collection->volume_count;
				if (volume_index < k_view_volume_limit)
				{
					s_view_volume *volume = &collection->volumes[volume_index];
					collection->volume_count = volume_index + 1;
					// The frustum builder uses its own layouts for the same camera and volume.
					frustum_build_from_camera((s_frustum_camera_view const *)camera, 0,
						&camera->volume.rectangle, (s_view_frustum *)volume);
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

// Adds this camera's view volumes to the cluster and returns true if it finishes the window list.
// Starts at entry_index and reserves a volume for each unmerged window. If the camera and window
// fail to define a view volume, the slot stays used but the cluster does not count it.
// Returns false if the cluster or volume table runs out of room before the list is complete.
// @retail 0x172ee0
bool visibility_windows_add_cluster(long *cluster_map, s_visibility_window_lists const *lists,
	s_visibility_window_pool *pool, s_planar_camera const *cameras,
	long camera_index, s_visible_cluster_collection *collection, long entry_index, long cluster_index)
{
	bool result = true;
	// All cameras share one entry for each visible cluster.
	long cluster_slot = cluster_map[cluster_index];
	s_visible_cluster_volumes *cluster;
	if (cluster_slot != NONE)
		cluster = &collection->clusters[cluster_slot];
	else
	{
		short count = collection->cluster_count;
		if (count < k_visible_cluster_limit)
		{
			cluster_slot = count;
			collection->cluster_count = count + 1;
			collection->order[cluster_slot] = cluster_slot;
			cluster_map[cluster_index] = cluster_slot;
			cluster = &collection->clusters[cluster_slot];
			cluster->index = (short)cluster_index;
			memset(cluster->counts, 0, sizeof(cluster->counts));
			memset(cluster->heads, NONE, sizeof(cluster->heads));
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
			if (volume_index >= k_view_volume_limit)
			{
				result = false;
				break;
			}
			// The bounding rectangle sets the view. It can still cover the whole screen.
			s_visibility_window *entry = &pool->entries[entry_index];
			if (entry->merged_into_index == NONE)
			{
				collection->volume_count = volume_index + 1;
				s_view_volume *volume = &collection->volumes[volume_index];
				s_frustum_camera_view const *camera =
					(s_frustum_camera_view const *)&cameras[entry->camera_index];
				if (frustum_build_from_camera(camera, entry->camera_index, &entry->rect,
					(s_view_frustum *)volume))
				{
					volume->cluster_position = cluster_slot;
					volume->distance = entry->nearest_depth;
					entry->volume_index = volume_index;
					// Keep the plane of the portal that revealed this cluster.
					short portal_index = entry->portal_index;
					if (portal_index != NONE)
						volume->plane_index = geometry->portals[portal_index].plane_index;
					else
						volume->plane_index = NONE;
					if (cluster->heads[camera_index] == NONE)
						cluster->heads[camera_index] = volume_index;
					++cluster->counts[camera_index];
				}
			}
			entry_index = list_next(lists, (short)cluster_index, (short)entry_index);
		} while (entry_index != NONE);
	}
	return result;
}

// Returns the first window index in the cluster list, or NONE if the list is unused.
// The collection pass forces this lookup inline. The merge pass uses list_head.
PRIVATE __forceinline long visibility_cluster_get_first_window(s_visibility_window_lists const *lists, short index)
{
	if (visibility_list_is_used(lists->valid, index))
		return lists->heads[index];
	return NONE;
}

// Adds each reached cluster and its view volumes to the collection.
// Processes a cluster only when the scan reaches the first window in its list.
// Stops when the collection runs out of room.
// @retail 0x1730a0
void visibility_windows_add_all_clusters(s_visibility_window_lists const *lists, s_visibility_window_pool *pool,
	long *cluster_map,
	s_planar_camera const *cameras, long camera_index, s_visible_cluster_collection *collection)
{
	long count = pool->count;
	s_visibility_window *entry = pool->entries;
	for (long index = 0; index < count; ++index, ++entry)
	{
		long cluster_index = entry->cluster_index;
		if (index == (short)visibility_cluster_get_first_window(lists, (short)cluster_index))
		{
			if (!visibility_windows_add_cluster(cluster_map, lists, pool, cameras, camera_index, collection, index,
				cluster_index))
				break;
		}
	}
}

// Expands rect to the smallest rectangle that encloses both windows.
static inline void box2f_union(box2f *rect, box2f const *other)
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

// Returns the area of the window's bounding rectangle on the view plane.
static inline real box2f_area(box2f const *rect)
{
	return (rect->y1 - rect->y0) * (rect->x1 - rect->x0);
}

/* Merge when the enclosing rectangle's area is less than this multiple of the sum of the two areas. */
#define k_window_merge_area_ratio 1.5f

// Merges each window into the first later window in its cluster that passes the area test.
// Combines bounds and keeps the nearer depth. Corners and list links stay unchanged.
// @retail 0x172c70
void visibility_windows_merge(s_visibility_window_lists *lists, s_visibility_window_pool *pool)
{
	for (long list = 0; list < g_loaded_level_section->cluster_count; list++)
	{
		long index = list_head(lists, (short)list);

		while (index != NONE)
		{
			s_visibility_window *entry = &pool->entries[index];
			long next = list_next(lists, (short)list, (short)index);

			while (next != NONE)
			{
				s_visibility_window *other = &pool->entries[next];
				box2f merged = other->rect;

				box2f_union(&merged, &entry->rect);
				if (box2f_area(&merged) < (box2f_area(&other->rect) + box2f_area(&entry->rect)) * k_window_merge_area_ratio)
				{
					entry->merged_into_index = next;
					other->nearest_depth = MIN(entry->nearest_depth, other->nearest_depth);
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
#define k_camera_minimum_projection_depth 0.0001f

/* Completes a view that has its axes, horizontal field of view, aspect ratio and screen shift.
   Computes the vertical field of view and the ratio to the default angle, and turns forward and up
   in place by the screen shift. The turn is about the current coordinate system's up axis, then
   the view's right axis. If the axes are relative to an object, the caller converts them to world
   space afterward. deviation measures how far the old forward direction projects
   from the center of a plane one unit ahead of the new view, with a lower limit on projection depth. */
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
	vector3f_scale(&original, 1.0f /
		(depth > k_camera_minimum_projection_depth ? depth : k_camera_minimum_projection_depth), &original);
	vector3f difference;
	vector3d_from_points3d(&view->forward.xyz, &original.xyz, &difference);
	view->deviation = magnitude3d(&difference);
}

// Fills a view from a position and axes, with the default field of view and a 4 to 3 screen.
// @retail 0x1726d0
void camera_view_build_from_axes(s_view_setup *view, point3f const *position, vector3f const *forward,
	vector3f const *up)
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

/* ---- the portals and the search through them ---- */

/* The side from which the camera sees a portal (s_portal_projection::state). */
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

/* The camera that looks at the portals, and the level that they belong to */
struct s_portal_view_context
{
	s_structure_bsp_tag const *structure;
	/* The level's partition tree stores each plane as normal and distance, in the same order
	   as n and d in the plane3f used by plane_distance_to_point. */
	s_bsp3d const *bsp;
	s_planar_camera const *camera;
};

// Tests whether the camera projects inside the portal, allowing a small error outside each edge.
// The projection follows the plane normal.
// Drops the coordinate with the largest absolute component of the plane normal and uses its sign
// to keep the corners in order. The side is computed this way to match the original's code.
// @retail 0x173910
bool portal_contains_view_origin(s_portal_view_context const *context, s_structure_portal const *portal)
{
	point2f points[k_portal_test_point_limit];
	s_bsp3d_plane const *plane = &context->bsp->planes[portal->plane_index];
	short axis = vector3f_get_dominant_axis(&plane->normal);
	bool use_positive_side = (byte)(plane->normal.n[axis] > 0.0f ? 1 : 0) != 0;
	s_planar_camera const *camera = context->camera;
	real distance = 0.0f - plane_distance_to_point((plane3f const *)plane, &camera->matrix.position);
	point3f projected;
	projected.x = plane->normal.i * distance + camera->matrix.position.x;
	projected.y = distance * plane->normal.j + camera->matrix.position.y;
	projected.z = plane->normal.k * distance + camera->matrix.position.z;
	point2f point;
	point.x = projected.n[g_projection_axis_order_table[axis * 2 + use_positive_side][0]];
	point.y = projected.n[g_projection_axis_order_table[axis * 2 + use_positive_side][1]];
	for (long i = 0; i < portal->vertex_count; ++i)
	{
		point2f *destination = &points[i];
		point3f const *vertex = &portal->vertices[i];
		destination->x = vertex->n[g_projection_axis_order_table[axis * 2 + use_positive_side][0]];
		destination->y = vertex->n[g_projection_axis_order_table[axis * 2 + use_positive_side][1]];
	}
	return polygon2d_is_point_inside(points, (short)portal->vertex_count, &point, k_portal_polygon_tolerance) != false;
}

/* Returns the side from which the camera sees the portal after clipping.
   point_count is the number of vertices left after portal_get_projection clips the portal in front of the camera.
   Within touch distance, *inside records whether the camera projects inside the opening.
   Both sides show if it does or if any vertex survives. Otherwise neither side shows.
   Farther away, *inside is false. The portal is hidden if no vertices survive.
   One or two show both sides. With three or more the sign of the distance selects the side. */
// @retail 0x173890
long portal_get_view_side(s_portal_view_context const *context, s_structure_portal const *portal, long point_count,
	bool *inside)
{
	s_bsp3d_plane const *plane = &context->bsp->planes[portal->plane_index];
	s_planar_camera const *camera = context->camera;
	real distance = plane_distance_to_point((plane3f const *)plane, &camera->matrix.position);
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
		*inside = portal_contains_view_origin(context, portal);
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
	byte padding05;
	short back_cluster_index;
	short front_cluster_index;
	short padding0a;
	real nearest_depth; /* Starts at FLT_MAX. The minimum clipped depth (-z) is capped at touch distance if inside. */
	box2f bounds;
	short count;
	short padding22;
	point2f *points;
};

struct s_portal_projection_cache
{
	s_portal_view_context context;
	plane3f camera_plane;
	dword visited[k_machine_portal_limit / k_bit_vector_dword_bits];
	s_portal_projection projections[k_machine_portal_limit];
	s_visibility_point_pool storage;
};

/* The empty bounds: readers of g_real_math_empty_bounds2d take the first four values, readers of
   g_real_math_empty_bounds3d (frustum_projection.cpp) all six. */
s_bounds3d g_math_empty_bounds;
box2f *g_real_math_empty_bounds2d = (box2f *)&g_math_empty_bounds;

CHECK_SIZE(s_visibility_window_outline, 0x18);
CHECK_OFFSET(s_visibility_window, rect, 0xc);
CHECK_OFFSET(s_visibility_window, corners, 0x20);
CHECK_OFFSET(s_portal_projection, bounds, 0x10);
CHECK_OFFSET(s_portal_projection, points, 0x24);
CHECK_SIZE(s_visibility_window, 0x6c);
CHECK_SIZE(s_portal_projection, 0x28);

/* Margin for a portal seen from both sides with the camera outside it. */
#define k_portal_bounds_margin 0.00390625f

/* The points of a portal are clipped at this distance in front of the camera. */
#define k_portal_clip_distance 0.0078125f

// Projects a portal onto the view plane once per camera and caches the result even for an unseen portal.
// A new projection needs room for k_portal_maximum_point_count points or returns NULL.
// For a portal seen from both sides, an outside camera gets an expanded rectangle.
// An inside camera gets the full view and caps the nearest depth at touch distance.
// The optional far plane test uses that stored depth.
// @retail 0x173520
s_portal_projection *portal_get_projection(long portal_index, s_portal_projection_cache *cache)
{
	point3f transformed[k_portal_maximum_point_count];
	point3f clipped[k_portal_maximum_point_count];
	s_portal_projection *result = &cache->projections[portal_index];
	dword bit = 1 << (portal_index & k_bit_vector_dword_mask);
	long word_index = portal_index >> k_bit_vector_dword_shift;
	if (!(cache->visited[word_index] & bit))
	{
		if (k_visibility_point_limit - cache->storage.count >= k_portal_maximum_point_count)
		{
			/* clip the portal and see from which side it shows */
			s_structure_portal const *portal = &cache->context.structure->portals[portal_index];
			matrix4x3_apply_to_point_array(&cache->context.camera->inverse, portal->vertex_count,
				portal->vertices, transformed);
			long count = polygon_clip_to_plane(&cache->camera_plane, true, k_portal_clip_distance,
				portal->vertex_count, transformed, k_portal_maximum_point_count, clipped);
			bool inside;
			result->state = (byte)portal_get_view_side(&cache->context, portal, count, &inside);
			/* The three offset reads give portal->back_cluster_index, portal->front_cluster_index
			   and portal->flags. Reading them by offset keeps the code of the port. */
			result->back_cluster_index =
				*(short const *)((byte const *)portal + (long)offsetof(s_structure_portal, back_cluster_index));
			result->front_cluster_index =
				*(short const *)((byte const *)portal + (long)offsetof(s_structure_portal, front_cluster_index));
			result->nearest_depth = FLT_MAX;
			box2f &bounds = result->bounds;
			bounds = *g_real_math_empty_bounds2d;

			/* Reserve a full portal. Only a portal that passed the side test returns its unused points below. */
			s_visibility_point_pool *pool = &cache->storage;
			point2f *allocated = &pool->points[pool->count];
			pool->count += k_portal_maximum_point_count;
			result->points = allocated;
			result->count = (short)count;
			result->flags = *(long const *)((byte const *)portal + (long)offsetof(s_structure_portal, flags));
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
						real vertex_depth = 0.0f - vertex->z;
						result->nearest_depth = result->nearest_depth > vertex_depth ? vertex_depth : result->nearest_depth;
						++vertex_index;
						index += step;
					}

				if (result->state == _portal_seen_from_both_sides)
				{
					// From inside the portal, the whole view passes through.
					// With no clipped vertices the cap brings FLT_MAX down to touch distance.
					if (inside)
					{
						real const &portal_depth = result->nearest_depth;
						result->nearest_depth = (real)(portal_depth > k_portal_touch_distance ?
							k_portal_touch_distance : result->nearest_depth);
						result->bounds = cache->context.camera->volume.rectangle;
						result->count = (short)cache->context.camera->outline.count;
						memcpy(result->points, cache->context.camera->outline.points,
							cache->context.camera->outline.count * sizeof(point2f));
					}
					else
					{
						// Otherwise, widen the rectangle around the portal slightly.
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
				// Beyond the far plane the portal stays cached with its points, marked unseen.
				if (cache->context.camera->has_far_plane &&
					result->nearest_depth > cache->context.camera->far_distance)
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

// Follows open portals through queued windows. Each path crosses a portal at most once.
// If only one side shows, it must belong to the current cluster and allow sight through.
// Overlapping rectangles lead to a new window if clipping leaves at least three corners.
// The search continues but returns false if it runs out of windows, window points,
// projection points or queue slots. Clipping can silently drop excess corners.
// @retail 0x172840
bool __stdcall visibility_flood_through_portals(long camera_index, s_visibility_window_pool *pool,
	s_visibility_window_lists *lists,
	s_visibility_window_queue *queue, s_portal_projection_cache *cache)
{
	s_visibility_point_pool *storage = &pool->storage;
	bool result = true;
	bool pool_full = false;
	bool queue_full = false;
	bool projection_full = false;
	while (queue->head != queue->tail)
	{
		long head = queue->head++;
		if (queue->head == k_visibility_window_limit)
			queue->head = 0;
		long index = queue->values[head];
		s_visibility_window *entry = &pool->entries[(short)index];
		word cluster_index = entry->cluster_index;
		s_level_cluster const *cluster =
			&g_loaded_level_section->clusters[(short)cluster_index];
		for (long portal = 0; portal < cluster->portal_count; ++portal)
		{
			long portal_index = cluster->portal_indices[portal];
			s_portal_projection *projection = portal_get_projection(portal_index, cache);
			if (projection)
			{
				/* the portal must be new to the path, open and in the window. A view from both sides ignores side blocks. */
				dword bit = 1 << (portal_index & k_bit_vector_dword_mask);
				long word_index = portal_index >> k_bit_vector_dword_shift;
				/* Both masks store bytes. The search tests the same word in each. */
				if (((dword *)entry->visited_portal_bits)[word_index] & bit)
					continue;
				if (!(((dword const *)g_machine_portal_open_bits->open_bits)[word_index] & bit))
					continue;
				if ((projection->state == _portal_seen_from_behind &&
					(projection->flags & k_portal_blocks_view_from_behind_flag)) ||
					(projection->state == _portal_seen_from_front &&
						(projection->flags & k_portal_blocks_view_from_front_flag)))
					continue;
				if (!((projection->state == _portal_seen_from_behind &&
					projection->back_cluster_index == (short)cluster_index) ||
					(projection->state == _portal_seen_from_front &&
						projection->front_cluster_index == (short)cluster_index) ||
					(projection->state == _portal_seen_from_both_sides &&
						visibility_window_find_portal(pool, (short)index, (short)portal_index) == NONE)))
					continue;
				box2f const *portal_bounds = &projection->bounds;
				box2f const *entry_rect = &entry->rect;
				if (!(portal_bounds->x1 >= entry_rect->x0 && entry_rect->x1 >= portal_bounds->x0 &&
					portal_bounds->y1 >= entry_rect->y0 && entry_rect->y1 >= portal_bounds->y0))
					continue;

				/* the new window: the part of the portal that shows in the old one */
				long new_index = pool->count;
				if (new_index == k_visibility_window_limit ||
					k_visibility_point_limit - storage->count < k_portal_maximum_point_count)
				{
					pool_full = true;
					continue;
				}
				++pool->count;
				s_visibility_window *next = &pool->entries[(short)new_index];
				point2f *allocated = &storage->points[storage->count];
				storage->count += k_portal_maximum_point_count;
				next->corners = allocated;
				/* Each rectangle starts an s_visibility_window_outline. */
				if ((byte)visibility_window_clip((s_visibility_window_outline *)&projection->bounds,
					(s_visibility_window_outline *)&entry->rect, (s_visibility_window_outline *)&next->rect))
				{
					long other_cluster = projection->back_cluster_index == (short)cluster_index ?
						projection->front_cluster_index : projection->back_cluster_index;
					next->camera_index = camera_index;
					next->previous_index = (short)index;
					next->portal_index = (short)portal_index;
					next->cluster_index = (short)other_cluster;
					next->merged_into_index = NONE;
					next->volume_index = NONE;
					next->rect = *g_real_math_empty_bounds2d;
					next->nearest_depth = projection->nearest_depth;
					// Keep this path from crossing the same portal again.
					dword *portal_bits = (dword *)next->visited_portal_bits;
					memcpy(portal_bits, entry->visited_portal_bits, sizeof(next->visited_portal_bits));
					portal_bits[word_index] |= bit;
					long const &count = next->corner_count;
					storage->count = (next->corners - storage->points) + count;
					box2f_include_points(&next->rect, next->corners, next->corner_count);
					// Keep the window even if the search queue fills up.
					short_list_table_push(lists, (short)other_cluster, (short)new_index);
					if ((queue->tail + 1) % k_visibility_window_limit != queue->head)
						visibility_window_queue_push(queue, (short)new_index);
					else
						queue_full = true;
				}
				else
				{
					// Reclaim the space if clipping leaves fewer than three corners.
					storage->count = next->corners - storage->points;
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
// The collection holds up to k_search_camera_limit cameras. A starting cluster of NONE
// gives an empty list. Running out of room during the search silently leaves a partial result.
// @retail 0x173130
void __stdcall visibility_find_clusters_through_portals(long camera_count, s_planar_camera const *cameras,
	long cluster_index,
	s_visible_cluster_collection *collection)
{
	s_visibility_window_pool pool;
	s_portal_projection_cache cache;
	long cluster_map[k_maximum_clusters];
	s_visibility_window_lists lists;
	s_visibility_window_queue queue;
	collection->camera_count = (short)camera_count;
	if (cameras != collection->cameras)
		memcpy(collection->cameras, cameras, camera_count * (long)sizeof(s_planar_camera));
	collection->cluster_count = 0;
	collection->volume_count = 0;
	if (cluster_index != NONE)
	{
		// Share the cluster map but project portals separately for each camera.
		memset(cluster_map, NONE, sizeof(cluster_map));
		s_structure_bsp_tag const *structure = g_loaded_level_section;
		for (long camera_index = 0; camera_index < camera_count; ++camera_index)
		{
			s_planar_camera const *camera = &cameras[camera_index];
			cache.context.structure = structure;
			cache.context.bsp = structure->bsp;
			cache.context.camera = camera;
			memset(cache.visited, 0,
				((structure->portal_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
			memset(lists.valid, 0,
				((structure->cluster_count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
			pool.count = 0;
			pool.storage.count = 0;
			cache.storage.count = 0;
			cache.camera_plane.i = 0.0f;
			cache.camera_plane.j = 0.0f;
			cache.camera_plane.k = -1.0f;
			cache.camera_plane.d = 0.0f;
			// The starting cluster gets the camera's entire view.
			queue.head = 0;
			short index = visibility_window_add_full_view(&pool, camera,
				(short)cluster_index, camera_index);
			short_list_table_push(&lists, (short)cluster_index, index);
			queue.tail = 1;
			queue.values[0] = index;
			visibility_flood_through_portals(camera_index, &pool, &lists, &queue, &cache);
			// The merge uses rectangle areas. Only the surviving windows supply view volumes.
			visibility_windows_merge(&lists, &pool);
			visibility_windows_add_all_clusters(&lists, &pool, cluster_map, cameras, camera_index,
				collection);
		}
	}
	// Sort the order array by level cluster index. The clusters stay in the order they entered the collection.
	{
		c_array_sorter sorter;
		sorter.sort_4byte(collection->order, collection->cluster_count, visibility_cluster_sort_compare, collection);
	}
}

/* ---- the walls and the finished view of the observer ---- */

// Returns true if an obstruction blocks the camera's path from start to end.
// A hit writes the fraction of the line clear before impact. A miss leaves it unchanged.
// The two masks differ only in whether fog planes count.
// @retail 0x171d00
bool camera_trace_obstruction(point3f const *start, point3f const *end, real *fraction, bool exclude_fog_planes)
{
	s_collision_test_result collision;
	collision.material_type = NONE;
	unsigned long flags = k_collision_camera_obstruction_with_fog_mask;
	bool result = false;
	if (exclude_fog_planes)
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

/* The probe offsets use the up vector and its cross product with forward, each scaled
   by this fraction of the follow distance (about the sine of ten degrees).
   Both vectors retain any scale from the command's frame. */
#define k_wall_probe_fraction 0.174f
/* Extra trace length along the backward axis. */
#define k_wall_trace_extra_length 0.02f
/* A midpoint joins the outer side only if its hit fraction differs from the current
   outer endpoint's by less than this amount. */
#define k_wall_edge_fraction_tolerance 0.1f
enum
{
	k_wall_probe_count = 4,
	k_wall_probe_axis_mask = 1,
	k_wall_probe_positive_flag = 2,
	/* Bisections between the center and a blocked probe to find the obstacle's edge. */
	k_wall_edge_halvings = 10
};

/* Shortens the follow distance where something blocks the camera. One trace runs from the followed point to the
   center, the place behind the point at the full distance plus offset. Four more run to places around the center.
   The offset extends the traces without increasing the follow distance. The order of the parameters and the extra
   parentheses match the original's code. */
// @retail 0x171830
void camera_shorten_distance_for_walls(point3f const *point, real *distance, vector3f const *forward,
	vector3f const *up, real offset)
{
	real center_fraction = 1.0f;

	/* Fog planes are ignored when the fog plane at the cluster's fog index has a material and the fog
	   either fills the cluster or has the followed point on the negative side of its plane.
	   For a fog that fills the cluster, the index names a planar fog of the scenario, but the code
	   still looks it up in the fog planes of the structure.
	   The unsigned byte preserves 0xff for no fog and the high bit for a plane. */
	s_location location;
	location_find_for_position(&location, point);
	bool exclude_fog_planes = false;
	if (location.cluster_index != NONE)
	{
		s_structure_bsp_tag const *structure = g_loaded_level_section;
		s_level_cluster const *clusters = structure->clusters;
		s_level_cluster const *cluster = &clusters[location.cluster_index];
		if ((byte)cluster->fog_reference != k_cluster_without_fog)
		{
			s_bsp_fog_plane *entry =
				&structure->fog_planes[(byte)cluster->fog_reference & k_fog_reference_index_mask];
			if (entry->material_type != NONE)
			{
				if ((byte)cluster->fog_reference & k_fog_reference_plane_flag)
				{
					real plane_distance = (plane_distance_to_point(&entry->plane, point));
					if (plane_distance < 0.0f)
					{
						exclude_fog_planes = true;
					}
				}
				else
				{
					exclude_fog_planes = true;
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
	camera_trace_obstruction(point, &center, &center_fraction, exclude_fog_planes);
	vector3f const *best_offset = NULL;
	real best_sign;
	real best_fraction = center_fraction;
	real probe_scale = *distance * k_wall_probe_fraction;
	vector3f offsets[2];
	offsets[0] = *up;
	vector3f side;
	side.i = up->j * forward->k - forward->j * up->k;
	side.j = forward->i * up->k - up->i * forward->k;
	side.k = forward->j * up->i - up->j * forward->i;
	offsets[0].i *= probe_scale;
	offsets[0].j *= probe_scale;
	offsets[0].k *= probe_scale;
	offsets[1].i = side.i * probe_scale;
	offsets[1].j = side.j * probe_scale;
	offsets[1].k = side.k * probe_scale;

	// Start with the center and keep the first trace with the smallest clear fraction.
	for (short sample = 0; sample < k_wall_probe_count; ++sample)
	{
		s_collision_test_result collision;
		collision.material_type = NONE;
		/* The low bit selects up or sideways. The next bit selects the sign. */
		real sign = (real)((sample & k_wall_probe_positive_flag) ? 1 : -1);
		vector3f const *displacement = &offsets[sample & k_wall_probe_axis_mask];
		point3f target;
		target.x = displacement->i * sign + center.x;
		target.y = displacement->j * sign + center.y;
		target.z = displacement->k * sign + center.z;
		long flags = k_collision_camera_obstruction_with_fog_mask;
		if (exclude_fog_planes)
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
	/* If an outer trace has a smaller clear fraction than the center, halve the interval between
	   them to estimate the obstacle's edge. Its position sets the blend between the two original
	   fractions. lower is the end toward the center and upper the end toward the outer probe.
	   These are signed offsets, so upper starts at either 1 or -1. */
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
			bool hit = camera_trace_obstruction(point, &target, &found_fraction, exclude_fog_planes);
			// A similar hit puts the midpoint on the obstacle's side.
			if (hit)
			{
				if (fabs(found_fraction - upper_fraction) < k_wall_edge_fraction_tolerance)
				{
					upper = middle;
					upper_fraction = found_fraction;
					continue;
				}
			}
			lower = middle;
			lower_fraction = hit ? found_fraction : 1.0f;
		}

		// blend is the weight of the center's fraction. It is the offset of the end with the smaller
		// clear fraction, or of upper if both are equal. The blend uses signed lower offsets but
		// absolute upper offsets. A negative lower gives the center a negative weight only when lower is chosen.
		real keep_offset_sign;
		if (upper_fraction > lower_fraction)
		{
			keep_offset_sign = lower;
		}
		else
		{
			keep_offset_sign = (real)(upper >= 0.0f);
		}
		real blend;
		if (keep_offset_sign != 0.0f)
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

#define k_camera_height_adjustment_threshold 0.05f
/* the lowest float, and nothing changes it */
double g_camera_height_adjustment_guard = -3.4028234663852886e+38;

/* Converts a point or vector from the command's frame to world coordinates.
   The frame may follow only part of an object's motion. Both helpers scale and rotate
   their input. Only the point also moves by the matrix's position. */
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

// Transforms an axis or velocity into world space without adding the frame's position.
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

// Builds a local player's view from the blended camera channels. A nonzero follow distance
// triggers wall checks unless the saved command disables them. A change to a valid cluster
// triggers resource prediction there. From clusters seen in the last draw, it looks
// for potentially visible neighbors missing from that draw's visibility mask.
// It requests geometry and lighting, skips bitmaps
// and checks the sound cache without starting sound reads.
// @retail 0x170fd0
void __stdcall camera_observer_build_view(long user_index)
{
	s_camera_observer_motion *observer = (s_camera_observer_motion *)g_camera_observer_cameras + user_index;

	/* The values of the channels, brought into their limits. */
	point3f position = observer->current.position;
	transform4x3f const *matrix = &observer->object_matrix;
	real distance;
	if (0.0f > observer->current.distance)
		distance = 0.0f;
	else if (observer->current.distance > k_real_max)
		distance = k_real_max;
	else
		distance = observer->current.distance;
	vector3f *up = &observer->current.up;
	vector3f *forward = &observer->current.forward;
	if (!vectors_are_orthonormal(forward, up))
	{
		*forward = *g_real_math_forward3d;
		*up = *g_real_math_up3d;
	}
	real field_of_view;
	if (g_camera_minimum_fov > observer->current.field_of_view)
		field_of_view = g_camera_minimum_fov;
	else if (observer->current.field_of_view > g_camera_maximum_fov)
		field_of_view = g_camera_maximum_fov;
	else
		field_of_view = observer->current.field_of_view;
	observer->current.field_of_view = field_of_view;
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

	/* The offsets move the point forward and right horizontally, then along z.
	   A horizontal direction shorter than 0.0001 stays unscaled, so both horizontal
	   offsets shrink near vertical and vanish at vertical. */
	vector2f direction;
	direction.i = forward->i;
	direction.j = observer->current.forward.n[1];
	normalize2d_fast(&direction);
	position.x += observer->current.offset.n[1] * direction.j + observer->current.offset.n[0] * direction.i;
	position.y =
		observer->current.offset.n[0] * direction.j - observer->current.offset.n[1] * direction.i + position.y;
	position.z = observer->current.offset.n[2] + position.z;

	/* The axes, the speed and the lens of the view. */
	vector3f *view_forward = &observer->state.forward;
	observer->state.forward = observer->current.forward;
	/* the derivative is over the time left, so its sign is turned */
	observer->state.velocity.i = 0.0f - observer->first_derivative[0];
	observer->state.velocity.j = 0.0f - observer->first_derivative[1];
	observer->state.velocity.k = 0.0f - observer->first_derivative[2];
	vector3f *view_up = &observer->state.up;
	observer->state.up = observer->current.up;
	observer->state.field_of_view = field_of_view;
	observer->state.screen_shift_x = observer->current.screen_shift_x;
	observer->state.screen_shift_y = observer->current.screen_shift_y;
	observer->state.aspect = k_standard_aspect;
	camera_view_update_projection(&observer->state);

	/* The command's frame takes position, velocity and both axes into world space.
	   The saved velocity is added afterward. The lens settings stay unchanged. */
	if (observer->is_following_object)
	{
		follow_matrix_point(matrix, &position);
		follow_matrix_vector(&observer->object_matrix, &observer->state.velocity);
		follow_matrix_vector(&observer->object_matrix, view_forward);
		follow_matrix_vector(&observer->object_matrix, view_up);
		vector3f const *command_velocity = &observer->command_velocity;
		vector3f *view_motion = &observer->state.velocity;
		vector3f_add(view_motion, command_velocity, &observer->state.velocity);
	}

	/* Step back from the point by the distance, or as far as the walls allow. */
	if (!(observer->flags & k_camera_command_ignores_walls_flag) && distance != 0.0f)
		camera_shorten_distance_for_walls(&position, &distance, view_forward, view_up, k_wall_trace_extra_length);
	observer->state.position.x = position.x - observer->state.forward.i * distance;
	observer->state.position.y = position.y - observer->state.forward.j * distance;
	observer->state.position.z = position.z - observer->state.forward.k * distance;
	CAMERA_VALUE_CLAMP(observer->state.position.x, -k_world_limit, k_world_limit);
	CAMERA_VALUE_CLAMP(observer->state.position.y, -k_world_limit, k_world_limit);
	CAMERA_VALUE_CLAMP(observer->state.position.z, -k_world_limit, k_world_limit);

	/* Where in the level the view is now. Outside the clusters the old location stays. */
	s_location location;
	location_find_for_position(&location, &observer->state.position);
	if (location.cluster_index != NONE)
	{
		if (location.cluster_index != observer->state.location.cluster_index)
		{
			long new_cluster = location.cluster_index;
			if (new_cluster >= 0 &&
				new_cluster < g_loaded_level_section->cluster_count)
				cluster_predict_adjacent_resources(new_cluster);
		}
		observer->state.location = location;
	}

	long player_index = NONE;
	if (user_index != NONE)
		player_index = g_local_player_assignments->players_by_user[user_index];
	/* A player without a unit also uses the saved camera cluster for prediction if the
	   initial spawn flag is clear and the cluster is valid in the same level structure.
	   The structure index precedes the local camera clusters, hence the + 1. */
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->unit_index == NONE && !(player->flags & k_player_initial_spawn_flag) &&
		*g_camera_observer_saved_clusters == g_scenario_loaded_structure)
	{
		long cluster_index = g_camera_observer_saved_clusters[user_index + 1];
		if (cluster_index >= 0 &&
			cluster_index < g_loaded_level_section->cluster_count)
			cluster_predict_adjacent_resources(cluster_index);
	}
	/* The guard never comes near zero, so this never runs. */
	if ((real)fabs(g_camera_height_adjustment_guard) < k_camera_height_adjustment_threshold)
		observer->state.position.z -= k_real_max;
}
