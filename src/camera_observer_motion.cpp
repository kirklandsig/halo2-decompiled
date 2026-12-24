// @flags /O2 /arch:SSE /Gr
/* How the camera observer moves a local player's view from one camera command to the next, keeps commands
   within their limits and holds the follow camera clear of walls. Also the search for the clusters that a
   camera sees: view windows spread from cluster to cluster through the portals between them. */
#include "base_definitions.h"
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
real magnitude3d(vector3f const *v);

extern real g_camera_default_fov;
extern real g_camera_minimum_fov;
extern real g_camera_maximum_fov;
extern real g_camera_maximum_distance;

extern real g_camera_observer_time_step;

/* The view moves in six channels: position, offset, screen offset, distance, field of view and orientation.
   The first table has the number of values of each channel in the curves, the second in the state, where the
   orientation is a forward and an up vector instead of a rotation vector. The third has the greatest
   acceleration of each channel. */
short g_camera_observer_curve_stride_table[6] = { 3, 3, 2, 1, 1, 3 };
short g_camera_observer_state_stride_table[6] = { 3, 3, 2, 1, 1, 6 };
real const g_camera_observer_acceleration_limit_table[6] = { 1500.0f, 1500.0f, 1500.0f, 100000.0f, 100000.0f, 100000.0f };

/* A view as the camera observer gives it out. scale_x and scale_y shift the view on the screen, as parts of
   half its height, and ratio is the field of view over the default one. */
struct s_view_setup
{
	point3f position;
	s_location location;
	vector3f velocity;
	vector3f forward;
	vector3f up;
	real field_of_view;
	real aspect;
	real scale_x;
	real scale_y;
	real deviation;
	real vertical_field_of_view;
	real ratio;
};

/* The camera observer of a local player. target has the values that the command asks for and current those of
   now, both in channel order. times holds the seconds left for each channel. fifth to constant are the
   coefficients of each value's curve over the time left, so first_derivative is the velocity with its sign
   turned. */
struct s_camera_observer_motion
{
	byte unknown00[8];
	dword flags;
	real target[16];
	vector3f translation;
	byte unknown58[0x94 - 0x58];
	byte channel_flags[6];
	byte unknown9a[2];
	real times[6];
	byte unknownb4[2];
	byte follow_matrix;
	byte unknownb7;
	s_view_setup view;
	real current[16];
	transform4x3f matrix;
	real first_derivative[13];
	real second_derivative[13];
	real fifth[13];
	real fourth[13];
	real third[13];
	real second[13];
	real first[13];
	real constant[13];
	real delta[13];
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
	for (long group = 0; group < 6; ++group)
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
					for (short other = 0; other < 6; ++other)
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

// Stores the derivative with respect to time left, so its sign is opposite to velocity. When time runs
// out, command bit 0 selects the last step's velocity, zeroed by channel bit 1 or command bit 3.
// With command bit 0 clear, the previous velocity stays in effect after the blend.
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
	for (short group = 0; group < 6; ++group)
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
		else if ((state->flags & 1) && ((*channel & 2) || (state->flags & 8)))
			memset(out, 0, g_camera_observer_curve_stride_table[group] * sizeof(real));
		else if (state->flags & 1)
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

vector3f *matrix4x3_rotation_between(transform4x3f const *a, transform4x3f const *b, vector3f *out);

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
	} while (++channel_index < 10);
	for (; channel_index < 11; channel_index++)
	{
		axes_get_rotation_between((vector3f const *)second, (vector3f const *)(second + 3),
			(vector3f const *)first, (vector3f const *)(first + 3), (vector3f *)difference);
		second += 6;
		first += 6;
		difference += 3;
	}
}

// Turns two vectors about an axis by an angle equal to the length of the axis.
// @retail 0x170d70
void axes_rotate_by_vector(vector3f const *rotation, vector3f *a, vector3f *b)
{
	vector3f axis = *rotation;
	real angle = normalize3d(&axis);

	if (angle != 0.f)
	{
		real s = (real)sin(angle);
		real c = (real)cos(angle);

		vector3f_rotate_about_axis(a, &axis, s, c);
		vector3f_rotate_about_axis(b, &axis, s, c);
	}
}

static inline bool real_is_finite(real value)
{
	return (*(long *)&value & 0x7f800000) != 0x7f800000;
}

static inline bool real_in_world_range(real value)
{
	return real_is_finite(value) && value >= -50000.0f && value <= 50000.0f;
}

PRIVATE inline bool camera_axis_error_is_small(real value)
{
	return real_is_finite(value) && fabs(value) < 0.001f;
}

/* Advances each channel along its curve. When time runs out, command bit 0 makes the channel take
   its target value. Otherwise it continues at its stored velocity. The last step corrects drift in
   the forward and up vectors at current[10] and current[13]. */
// @retail 0x170630
void camera_observer_step_state(long player_index)
{
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + player_index;
	real *current = state->current;
	real values[13];
	real *value = values;
	real *target = state->target;
	real *velocity = state->first_derivative;
	vector3f *up = (vector3f *)(state->current + 13);
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *first = state->first;
	real *constant = state->constant;
	real *time = state->times;
	for (short group = 0; group < 6; ++group)
	{
		/* Read through a const pointer to match the original's code. */
		real t = *time - *(real const *)&g_camera_observer_time_step;
		if (!(t > 0.0f) && (state->flags & 1))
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
			if (group < 5)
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
	vector3f *forward = (vector3f *)(state->current + 10);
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

// Tells whether a transition time is finite and between zero and one hour.
// @retail 0x172460
bool camera_transition_time_is_valid(real value)
{
	if (real_is_finite(value) && value >= g_math_real_zero && value <= 3600.0f)
		return true;
	return false;
}

bool vectors_are_orthonormal(vector3f const *forward, vector3f const *up);
bool vector3f_is_finite(vector3f const *vector);

/* an s_observer_command, as the checks read it */
struct s_checked_camera_command
{
	dword flags;
	point3f position;
	point3f target; /* the offset from the position */
	byte unknown1c[8];
	real scale; /* the follow distance */
	real radius; /* the field of view */
	vector3f forward;
	vector3f up;
	vector3f velocity;
	byte unknown50[0x38];
	real duration; /* the transition time */
};

// Checks the axes, position, offset, velocity, distance, field of view and transition time.
// A null command fails. A command with flag bit 0 clear bypasses the checks.
// @retail 0x1724a0
bool camera_command_is_valid(s_checked_camera_command const *placement)
{
	if (placement && (!(placement->flags & 1) ||
		(vectors_are_orthonormal(&placement->forward, &placement->up) &&
		point3f_is_in_world_bounds(&placement->position) && point3f_is_in_world_bounds(&placement->target) &&
		vector3f_is_finite(&placement->velocity) && camera_distance_is_valid(placement->scale) &&
		camera_field_of_view_is_valid(placement->radius) && camera_transition_time_is_valid(placement->duration))))
		return true;
	return false;
}

struct s_observer_command;
struct s_camera_command_defaults_view;
void camera_command_set_defaults(s_camera_command_defaults_view *state);

#define CAMERA_PLACEMENT_CLAMP(value, minimum, maximum) \
	((value) = (value) < (minimum) ? (minimum) : (value) > (maximum) ? (maximum) : (value))

// Repairs a camera command by limiting its parts, or resets it if that is not enough.
// @retail 0x172520
void camera_command_make_valid(s_observer_command *command)
{
	s_checked_camera_command *placement = (s_checked_camera_command *)command;
	if (!camera_command_is_valid(placement))
	{
		if (!vectors_are_orthonormal(&placement->forward, &placement->up))
		{
			placement->forward = *g_real_math_forward3d;
			placement->up = *g_real_math_up3d;
		}
		CAMERA_PLACEMENT_CLAMP(placement->position.x, -50000.0f, 50000.0f);
		CAMERA_PLACEMENT_CLAMP(placement->position.y, -50000.0f, 50000.0f);
		CAMERA_PLACEMENT_CLAMP(placement->position.z, -50000.0f, 50000.0f);
		CAMERA_PLACEMENT_CLAMP(placement->target.x, -50000.0f, 50000.0f);
		CAMERA_PLACEMENT_CLAMP(placement->target.y, -50000.0f, 50000.0f);
		CAMERA_PLACEMENT_CLAMP(placement->target.z, -50000.0f, 50000.0f);
		if (!vector3f_is_finite(&placement->velocity))
			placement->velocity = *g_real_math_zero_vector3d;
		CAMERA_PLACEMENT_CLAMP(placement->radius, g_camera_minimum_fov, g_camera_maximum_fov);
		CAMERA_PLACEMENT_CLAMP(placement->scale, 0.0f, g_camera_maximum_distance);
		if (!camera_command_is_valid(placement))
			camera_command_set_defaults((s_camera_command_defaults_view *)command);
	}
}

/* A table of 512 lists of numbers below 256: a bit for each list that is in use, the first value of each list
   and the value that follows each value. The visibility search keeps the windows of each cluster in one. */
struct s_short_list_table
{
	dword used[16];
	short first[512];
	short next[256];
};

PRIVATE __forceinline bool visibility_list_is_used(dword const *used, long index)
{
	return (used[index >> 5] & (1 << (index & 31))) != 0;
}

PRIVATE __forceinline void visibility_list_mark_used(dword *used, long index)
{
	used[index >> 5] |= 1 << (index & 31);
}

__declspec(noinline) void short_list_table_push(s_short_list_table *table, short list_index, short value);

// Puts a value at the head of one list in a table of short lists.
// @retail 0x173b00
void short_list_table_push(s_short_list_table *table, short list_index, short value)
{
	if (!visibility_list_is_used(table->used, list_index))
	{
		table->next[value] = NONE;
		table->first[list_index] = value;
		visibility_list_mark_used(table->used, list_index);
	}
	else
	{
		table->next[value] = table->first[list_index];
		table->first[list_index] = value;
	}
}

struct s_ring_buffer
{
	long head; /* the next value to take out */
	long index; /* where the next value goes */
	short values[256];
};

// Appends a window index to the ring of windows still to be spread.
// @retail 0x173b60
void visibility_window_queue_push(s_ring_buffer *buffer, short value)
{
	long index = buffer->index++;

	if (buffer->index == 256)
		buffer->index = 0;
	buffer->values[index] = value;
}

struct s_flag_holder
{
	byte unknown00[0x16];
	byte flag16_0 : 1;
	byte flag16_1 : 1;
	byte emits_only_when_empty : 1;
};

// Tells whether an emitter makes no new particles while earlier ones are still alive.
// @retail 0x173b80
long particle_definition_emits_only_when_empty(s_flag_holder *holder)
{
	return holder->emits_only_when_empty;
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
		s_player_state *player = NULL;
		real distance_squared;

		if (i != NONE && g_scenario_loaded_structure != NONE)
			player = &g_camera_observer_cameras[i].state;
		vector3f delta;
		vector3d_from_points3d(point, &player->position, &delta);
		distance_squared = delta.j * delta.j + delta.k * delta.k + delta.i * delta.i;
		if (mode == 1)
			distance_squared = player->radius * player->radius * distance_squared;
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

short polygon2d_clip_to_polygon(short count, point2f const *points, short clip_count,
	point2f const *clip, short capacity, point2f *output, real epsilon);

// Clips a portal's outline to a window and tells whether at least three corners are left. The branch for NONE
// never runs, as polygon2d_clip_to_polygon does not return it.
// @retail 0x173380
long visibility_window_clip(s_visibility_window_outline const *polygon, s_visibility_window_outline const *clip, s_visibility_window_outline *output)
{
	output->count = polygon2d_clip_to_polygon(polygon->count, polygon->points, clip->count,
		clip->points, 64, output->points, 0.0001f);
	if (output->count == NONE)
	{
		output->count = clip->count;
		memcpy(output->points, clip->points, clip->count * sizeof(point2f));
	}
	return output->count >= 3;
}

/* A window: the outline on the view plane through which a camera sees a cluster. next is the window it was
   reached through and portal_index the portal between the two. data has the corners. */
struct s_pool_entry
{
	long key; /* the number of the camera */
	short next;
	short portal_index;
	short cluster_index;
	short volume_index;
	s_rect4 rect;
	short count;
	short unknown1e;
	real *data;
	real distance;
	long merged_into_index;
	byte visited_portal_bits[0x40];
};

struct s_pool
{
	long count;
	s_pool_entry entries[256];
	long data_used;
	real data[10240];
};

/* the screen of a camera, inside its view volume data: bounds and corners */
struct s_pool_source
{
	byte unknown00[0xa0];
	s_rect4 rect;
	byte unknown_b0[0x198 - 0xb0];
	long count;
	real data[1];
};

// Adds the first window of a camera: its whole screen, for the cluster (value) that the camera is in.
// @retail 0x172bb0
short visibility_window_add_full_view(s_pool *pool, s_pool_source *source, short value, long key)
{
	long count = pool->count++;
	short index = (short)count;
	s_pool_entry *entry = &pool->entries[index];

	entry->key = key;
	entry->next = NONE;
	entry->portal_index = NONE;
	entry->volume_index = NONE;
	entry->merged_into_index = NONE;
	entry->cluster_index = value;
	entry->rect = source->rect;

	real *data = &pool->data[pool->data_used * 2];
	pool->data_used += source->count;
	entry->data = data;
	memcpy(data, source->data, source->count * 8);
	entry->count = (short)source->count;
	entry->distance = 0.0f;
	memset(entry->visited_portal_bits, 0, 0x40);
	return index;
}

// Walks back along the windows that a window was reached through to the one behind a given portal (value), or
// returns NONE.
// @retail 0x173350
short visibility_window_find_portal(s_pool *pool, short index, short value)
{
	while (index != NONE)
	{
		s_pool_entry *entry = &pool->entries[index];

		if (entry->portal_index == value)
			break;
		index = entry->next;
	}
	return index;
}

/* ---- the clusters of the windows ---- */

/* The windows of each cluster, the same table as s_short_list_table: bit i of valid tells whether list i has
   a head, and next chains the windows. */
struct s_pool_lists
{
	dword valid[16];
	short heads[512];
	short next[256];
};

static inline short list_head(s_pool_lists const *lists, short list)
{
	return (lists->valid[list >> 5] & (1 << (list & 31))) ? lists->heads[list] : NONE;
}

/* The walk along the list has no effect on the result. */
static inline short list_next(s_pool_lists const *lists, short list, short index)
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

/* the result of the search: the cameras, the clusters they see and the view volumes */
struct s_visible_cluster_collection
{
	short active; /* the number of cameras */
	byte unknown02[2];
	byte camera[0x1bc];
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
struct s_cluster_visibility_bits_view;
bool frustum_build_from_camera(s_frustum_camera_view const *camera, long identifier, box2f const *rectangle, s_view_frustum *result);
void cluster_get_visible_clusters(short index, s_cluster_visibility_bits_view const *table, dword *output);
bool __stdcall visibility_cluster_sort_compare(long a, long b, void const *context);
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
		s_match_globals const *bits = g_loaded_level_section;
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
					frustum_build_from_camera((s_frustum_camera_view const *)camera, 0, (box2f const *)(camera + 0xa0), (s_view_frustum *)volume);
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
bool visibility_windows_add_cluster(long *cluster_map, s_pool_lists const *lists, s_pool *pool, byte const *cameras,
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
		s_match_globals const *geometry = g_loaded_level_section;
		do
		{
			short volume_index = collection->volume_count;
			if (volume_index >= 512)
			{
				result = false;
				break;
			}
			s_pool_entry *entry = &pool->entries[entry_index];
			if (entry->merged_into_index == NONE)
			{
				collection->volume_count = volume_index + 1;
				s_portal_view_volume *volume = &collection->volumes[volume_index];
				s_frustum_camera_view const *camera = (s_frustum_camera_view const *)(cameras + entry->key * 0x1bc);
				if (frustum_build_from_camera(camera, entry->key, (box2f const *)&entry->rect, (s_view_frustum *)volume))
				{
					volume->cluster_index = cluster_slot;
					volume->distance = entry->distance;
					entry->volume_index = volume_index;
					short portal_index = entry->portal_index;
					if (portal_index != NONE)
						volume->plane_index = *(long *)(*(byte **)((byte *)geometry + 0x60) + portal_index * 0x24 + 4);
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

PRIVATE __forceinline long visibility_cluster_get_first_window(s_pool_lists const *lists, short index)
{
	if (visibility_list_is_used(lists->valid, index))
		return lists->heads[index];
	return NONE;
}

// Adds each reached cluster once, at the head of its window list. Stops when the result runs out of room.
// @retail 0x1730a0
void visibility_windows_add_all_clusters(s_pool_lists const *lists, s_pool *pool, long *cluster_map,
	byte const *cameras, long group, s_visible_cluster_collection *collection)
{
	long count = pool->count;
	s_pool_entry *entry = pool->entries;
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

// Joins two windows of a cluster when the rectangle around both has less than 1.5 times their summed area.
// The second window takes over the rectangle and the shorter distance.
// @retail 0x172c70
void visibility_windows_merge(s_pool_lists *lists, s_pool *pool)
{
	for (long list = 0; list < g_loaded_level_section->list_count; list++)
	{
		long index = list_head(lists, (short)list);

		while (index != NONE)
		{
			s_pool_entry *entry = &pool->entries[index];
			long next = list_next(lists, (short)list, (short)index);

			while (next != NONE)
			{
				s_pool_entry *other = &pool->entries[next];
				s_rect4 merged = other->rect;

				rect4_union(&merged, &entry->rect);
				if (rect4_area(&merged) < (rect4_area(&other->rect) + rect4_area(&entry->rect)) * 1.5f)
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

struct s_rotation_matrix
{
	real m00, m01, m02;
	real m10, m11, m12;
	real m20, m21, m22;
};

static inline void rotation_matrix_from_axis_angle(s_rotation_matrix *m, vector3f const *axis, real angle)
{
	real s = (real)sin(angle);
	real c = (real)cos(angle);
	real i2 = axis->i * axis->i;
	real j2 = axis->j * axis->j;
	real k2 = axis->k * axis->k;
	real one_minus_c = 1.f - c;
	real tij = one_minus_c * axis->i * axis->j;
	real tik = one_minus_c * axis->k * axis->i;
	real tjk = one_minus_c * axis->k * axis->j;

	m->m00 = (1.f - i2) * c + i2;
	m->m01 = tij - s * axis->k;
	m->m10 = tij + s * axis->k;
	m->m11 = (1.f - j2) * c + j2;
	m->m20 = tik - s * axis->j;
	m->m02 = tik + s * axis->j;
	m->m22 = (1.f - k2) * c + k2;
	m->m12 = tjk - s * axis->i;
	m->m21 = tjk + s * axis->i;
}

static inline void rotation_matrix_transform(s_rotation_matrix const *m, vector3f const *in, vector3f *out)
{
	vector3f copy;

	if (in == out)
	{
		copy = *in;
		in = &copy;
	}
	out->i = in->i * m->m00 + m->m02 * in->k + m->m01 * in->j;
	out->j = in->k * m->m12 + m->m11 * in->j + in->i * m->m10;
	out->k = in->j * m->m21 + in->k * m->m22 + in->i * m->m20;
}

/* Computes the vertical field of view from the field of view and the aspect, and turns the forward and up
   vectors by the screen offset, about the world's up and then about the view's right. deviation becomes how
   far this moves the forward vector, measured on the plane one unit in front of the view. */
// @retail 0x171d90
void camera_view_update_projection(s_view_setup *view)
{
	vector3f original = view->forward;

	view->ratio = view->field_of_view / g_camera_default_fov;
	view->vertical_field_of_view = 2.0f * atan2((double)(tan(view->field_of_view * 0.5f) / view->aspect), 1.0);

	point2f angles;
	angles.x = (real)(atan((real)(tan(view->vertical_field_of_view * 0.5f) * view->scale_x)));
	angles.y = (real)(atan((real)(tan(view->vertical_field_of_view * 0.5f) * view->scale_y)));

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

void location_find_for_position(s_location *location, point3f const *point);

// Fills a view from a position and axes, with the default field of view and a 4 to 3 screen.
// @retail 0x1726d0
void camera_view_build_from_axes(s_view_setup *view, point3f const *position, vector3f const *forward, vector3f const *up)
{
	memset(view, 0, sizeof(*view));
	view->position = *position;
	view->forward = *forward;
	view->up = *up;
	view->field_of_view = g_camera_default_fov;
	view->aspect = 1.3333334f;
	location_find_for_position(&view->location, position);
	camera_view_update_projection(view);
}

struct s_portal_polygon_view
{
	long field_0;
	long plane_index;
	byte unknown08[0x14];
	long count;
	point3f const *points;
};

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

short vector3f_get_dominant_axis(vector3f const *v);
bool polygon2d_is_point_inside(point2f const *points, short count, point2f const *point, real epsilon);

// Tells whether the view's origin, moved straight onto a portal's plane, lies inside the portal. The test
// leaves out the axis that the plane faces most. The side is computed this way to match the original's code.
// @retail 0x173910
bool portal_contains_view_origin(s_portal_view_context const *context, s_portal_polygon_view const *polygon)
{
	point2f points[128];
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

/* With at least three clipped points (state), returns 1 behind the plane or 2 in front. One or two
   points or a distance of at most 1/64 give 3. With no points, returns 0 unless *inside is true,
   meaning the origin is within 1/64 of the plane and projects inside the portal. */
// @retail 0x173890
long portal_get_view_side(s_portal_view_context const *context, s_portal_polygon_view const *polygon, long state, bool *inside)
{
	plane3f const *plane = &context->geometry->planes[polygon->plane_index];
	s_portal_view_context::s_origin const *origin = context->origin;
	real distance = plane_distance_to_point(plane, &origin->position);
	long result;
	if (fabs(distance) > 0.015625)
	{
		*inside = false;
		if (state <= 0)
		{
			result = 0;
		}
		else if (state >= 3)
		{
			result = distance < 0.0f ? 1 : 2;
		}
		else
		{
			result = 3;
		}
	}
	else
	{
		*inside = portal_contains_view_origin(context, polygon);
		if (!*inside && state <= 0)
		{
			result = 0;
		}
		else
		{
			result = 3;
		}
	}
	return result;
}

/* a portal as a camera sees it; state is the result of portal_get_view_side */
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
	dword visited[16];
	s_portal_projection polygons[512];
	long point_count;
	point2f points[5120];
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
int __stdcall matrix4x3_apply_to_point_array(transform4x3f const *matrix, long count, point3f const *source, point3f *destination);
long polygon_clip_to_plane(plane3f const *plane, bool keep_inside, real tolerance, long point_count, point3f const *points, long maximum_count, point3f *out);

struct s_portal_point_pool
{
	long count;
	point2f points[5120];
};

// Caches each portal projection per view. Returns null if fewer than 64 point slots remain for a new
// projection. In state 3 the portal covers the screen if the origin is inside, or uses its bounds
// expanded by 1/256 on each side. A depth limit can hide the portal by setting state 0.
// @retail 0x173520
s_portal_projection *portal_get_projection(long polygon_index, s_portal_projection_cache *cache)
{
	point3f transformed[64];
	point3f clipped[64];
	s_portal_projection *result = &cache->polygons[polygon_index];
	dword bit = 1 << (polygon_index & 31);
	long word_index = polygon_index >> 5;
	if (!(cache->visited[word_index] & bit))
	{
		if (5120 - cache->point_count >= 64)
		{
			s_portal_polygon_view const *polygon = &cache->geometry->polygons[polygon_index];
			matrix4x3_apply_to_point_array((transform4x3f const *)(cache->view + 4), polygon->count, polygon->points, transformed);
			long count = polygon_clip_to_plane(&cache->camera_plane, true, 0.0078125f, polygon->count, transformed, 64, clipped);
			bool inside;
			result->state = (byte)portal_get_view_side((s_portal_view_context const *)cache, polygon, count, &inside);
			result->back_cluster_index = ((short const *)polygon)[0];
			result->front_cluster_index = ((short const *)polygon)[1];
			result->distance = FLT_MAX;
			box2f &bounds = result->bounds;
			bounds = *g_real_math_empty_bounds2d;
			s_portal_point_pool *pool = (s_portal_point_pool *)&cache->point_count;
			point2f *allocated = &pool->points[pool->count];
			pool->count += 64;
			result->points = allocated;
			result->count = (short)count;
			result->flags = *(long const *)((byte const *)polygon + 0x18);
			if (result->state)
			{
				long index = result->state == 1 ? count - 1 : 0;
				long step = result->state == 1 ? -1 : 1;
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
				if (result->state == 3)
				{
					if (inside)
					{
						real const &distance = result->distance;
						result->distance = (real)(distance > 0.015625 ? 0.015625 : result->distance);
						result->bounds = *(box2f *)(cache->view + 0xa0);
						result->count = *(short *)(cache->view + 0x198);
						memcpy(result->points, cache->view + 0x19c, *(long *)(cache->view + 0x198) * sizeof(point2f));
					}
					else
					{
						bounds.x0 -= 0.00390625f;
						bounds.x1 += 0.00390625f;
						bounds.y0 -= 0.00390625f;
						bounds.y1 += 0.00390625f;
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
				if (cache->view[0x84] && result->distance > *(real *)(cache->view + 0x88))
					result->state = 0;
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

void box2f_include_points(box2f *bounds, point2f const *points, long count);

/* the end of s_pool as visibility_flood_through_portals reads it: the used count and the points after it */
struct s_window_point_storage
{
	long used;
	point2f points[5120];
};

struct s_visibility_window_pool_view
{
	long count;
	s_pool_entry entries[256];
	s_window_point_storage storage;
};

#define VISIBILITY_WINDOW_POINT_STORAGE(pool) (&((s_visibility_window_pool_view *)(pool))->storage)

// Extends each window through open portals at most once per portal along each path. Bits 1 and 4
// block views from behind (state 1) and in front (state 2) respectively. State 3 allows either side.
// If storage runs out, the search continues with the remaining windows and returns false.
// @retail 0x172840
bool __stdcall visibility_flood_through_portals(long key, s_pool *pool, s_short_list_table *lists,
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
		if (queue->head == 256)
			queue->head = 0;
		long index = queue->values[head];
		s_pool_entry *entry = &pool->entries[(short)index];
		word cluster_index = entry->cluster_index;
		s_cluster_portal_list_view const *cluster =
			&(*(s_cluster_portal_list_view **)((byte *)g_loaded_level_section + 0xa0))[(short)cluster_index];
		for (long portal = 0; portal < cluster->portal_count; ++portal)
		{
			long portal_index = cluster->portals[portal];
			s_portal_projection *polygon = portal_get_projection(portal_index, cache);
			if (polygon)
			{
				dword bit = 1 << (portal_index & 31);
				long word_index = portal_index >> 5;
				if (((dword *)entry->visited_portal_bits)[word_index] & bit)
					continue;
				if (!(((dword *)g_machine_portal_open_bits)[word_index] & bit))
					continue;
				if ((polygon->state == 1 && (polygon->flags & 2)) ||
					(polygon->state == 2 && (polygon->flags & 0x10)))
					continue;
				if (!((polygon->state == 1 && polygon->back_cluster_index == (short)cluster_index) ||
					(polygon->state == 2 && polygon->front_cluster_index == (short)cluster_index) ||
					(polygon->state == 3 && visibility_window_find_portal(pool, (short)index, (short)portal_index) == NONE)))
					continue;
				box2f const *polygon_bounds = &polygon->bounds;
				s_rect4 const *entry_rect = &entry->rect;
				if (!(polygon_bounds->x1 >= entry_rect->x0 && entry_rect->x1 >= polygon_bounds->x0 &&
					polygon_bounds->y1 >= entry_rect->y0 && entry_rect->y1 >= polygon_bounds->y0))
					continue;
				long new_index = pool->count;
				if (new_index == 256 || 5120 - storage->used < 64)
				{
					pool_full = true;
					continue;
				}
				++pool->count;
				s_pool_entry *next = &pool->entries[(short)new_index];
				point2f *allocated = &storage->points[storage->used];
				storage->used += 64;
				next->data = (real *)allocated;
				if ((byte)visibility_window_clip((s_visibility_window_outline *)&polygon->bounds,
					(s_visibility_window_outline *)&entry->rect, (s_visibility_window_outline *)&next->rect))
				{
					long other_cluster = polygon->back_cluster_index == (short)cluster_index ? polygon->front_cluster_index : polygon->back_cluster_index;
					next->key = key;
					next->next = (short)index;
					next->portal_index = (short)portal_index;
					next->cluster_index = (short)other_cluster;
					next->merged_into_index = NONE;
					next->volume_index = NONE;
					next->rect = *(s_rect4 *)g_real_math_empty_bounds2d;
					next->distance = polygon->distance;
					dword *portal_bits = (dword *)next->visited_portal_bits;
					memcpy(portal_bits, entry->visited_portal_bits, sizeof(next->visited_portal_bits));
					portal_bits[word_index] |= bit;
					long const &count = next->count;
					storage->used = ((point2f *)next->data - storage->points) + count;
					box2f_include_points((box2f *)&next->rect, (point2f *)next->data, next->count);
					short_list_table_push(lists, (short)other_cluster, (short)new_index);
					if ((queue->index + 1) % 256 != queue->head)
						visibility_window_queue_push(queue, (short)new_index);
					else
						queue_full = true;
				}
				else
				{
					storage->used = (point2f *)next->data - storage->points;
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
	s_pool pool;
	s_portal_projection_cache cache;
	long cluster_map[512];
	s_short_list_table lists;
	s_ring_buffer queue;
	collection->active = (short)camera_count;
	if (cameras != collection->camera)
		memcpy(collection->camera, cameras, camera_count * 0x1bc);
	collection->cluster_count = 0;
	collection->volume_count = 0;
	if (cluster_index != NONE)
	{
		memset(cluster_map, 0xff, sizeof(cluster_map));
		byte *geometry = (byte *)g_loaded_level_section;
		for (long group = 0; group < camera_count; ++group)
		{
			byte *camera = cameras + group * 0x1bc;
			cache.geometry = (s_portal_projection_cache::s_geometry *)geometry;
			cache.planes = *(s_portal_view_context::s_planes **)(geometry + 0x18);
			cache.view = camera;
			memset(cache.visited, 0, ((*(long *)(geometry + 0x5c) + 31) >> 5) * sizeof(dword));
			memset(lists.used, 0, ((*(long *)(geometry + 0x9c) + 31) >> 5) * sizeof(dword));
			pool.count = 0;
			pool.data_used = 0;
			cache.point_count = 0;
			cache.camera_plane.i = 0.0f;
			cache.camera_plane.j = 0.0f;
			cache.camera_plane.k = -1.0f;
			cache.camera_plane.d = 0.0f;
			queue.head = 0;
			short index = visibility_window_add_full_view(&pool, (s_pool_source *)camera, (short)cluster_index, group);
			short_list_table_push(&lists, (short)cluster_index, index);
			queue.index = 1;
			queue.values[0] = index;
			visibility_flood_through_portals(group, &pool, &lists, &queue, &cache);
			visibility_windows_merge((s_pool_lists *)&lists, &pool);
			visibility_windows_add_all_clusters((s_pool_lists *)&lists, &pool, cluster_map, cameras, group, collection);
		}
	}
	{
		c_array_sorter sorter;
		sorter.sort_4byte(collection->order, collection->cluster_count, visibility_cluster_sort_compare, collection);
	}
}

struct s_segment_collision
{
    long kind;
    real fraction;
    point3f point;
    byte field_14[0x24 - 0x14];
    short material;
    byte field_26[0x5c - 0x26];
};
struct s_collision_test_result;
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);

// Writes the clear fraction on a hit and returns false on a miss. The narrow test skips fog planes
// when the starting point is inside fog.
// @retail 0x171d00
bool camera_trace_obstruction(point3f const *start, point3f const *end, real *fraction, bool narrow)
{
    s_segment_collision collision;
    collision.material = NONE;
    unsigned long flags = 0x808c0f;
    bool result = false;
    if (narrow) flags = 0x808c0d;
    vector3f direction;
    direction.i = end->x - start->x;
    direction.j = end->y - start->y;
    direction.k = end->z - start->z;
    if (collision_trace_line(flags, start, &direction, NONE, NONE,
        (s_collision_test_result *)&collision))
    {
        *fraction = collision.fraction;
        result = true;
    }
    return result;
}

struct s_camera_cluster_fog_view
{
	byte field_0[0x70];
	byte reference;
	byte field_71[0xb0 - 0x71];
};

struct s_camera_fog_plane_view
{
	short field_0;
	short index;
	plane3f plane;
	byte field_14[4];
};

/* Shortens the follow distance using traces to the centre and four points 0.174 times the distance
   from it. The offset extends the traces without increasing the follow distance.
   The order of the parameters and the extra parentheses match the original's code. */
// @retail 0x171830
void camera_shorten_distance_for_walls(point3f const *point, real *distance, vector3f const *forward, vector3f const *up, real offset)
{
	real center_fraction = 1.0f;
	s_location location;
	location_find_for_position(&location, point);
	bool narrow = false;
	if (location.cluster_index != NONE)
	{
		byte *geometry = (byte *)g_loaded_level_section;
		s_camera_cluster_fog_view *clusters = *(s_camera_cluster_fog_view **)(geometry + 0xa0);
		s_camera_cluster_fog_view *cluster = &clusters[location.cluster_index];
		if (cluster->reference != 0xff)
		{
			s_camera_fog_plane_view *entry =
				&(*(s_camera_fog_plane_view **)(geometry + 0x68))[cluster->reference & 0x7f];
			if (entry->index != NONE)
			{
				if (cluster->reference & 0x80)
				{
					real plane_distance = (plane_distance_to_point(&entry->plane, point));
					if (plane_distance < 0.0f)
						narrow = true;
				}
				else
					narrow = true;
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
	real radius = *distance * 0.174f;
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
	for (short sample = 0; sample < 4; ++sample)
	{
		s_segment_collision collision;
		collision.material = NONE;
		real sign = (real)((sample & 2) ? 1 : -1);
		vector3f const *displacement = &offsets[sample & 1];
		point3f target;
		target.x = displacement->i * sign + center.x;
		target.y = displacement->j * sign + center.y;
		target.z = displacement->k * sign + center.z;
		long flags = 0x808c0f;
		if (narrow) flags = 0x808c0d;
		vector3f direction;
		vector3d_from_points3d(point, &target, &direction);
		if (collision_trace_line(flags, point, &direction, NONE, NONE,
			(s_collision_test_result *)&collision) && collision.fraction < best_fraction)
		{
			best_fraction = collision.fraction;
			best_offset = displacement;
			best_sign = sign;
		}
	}
	real fraction;
	/* If an outer trace has a smaller clear fraction than the centre, ten bisections estimate
	   the obstacle's edge. Its position sets the blend between the two original fractions. */
	if (best_offset)
	{
		real lower = 0.0f;
		real upper = best_sign;
		real lower_fraction = center_fraction;
		real upper_fraction = best_fraction;
		for (long remaining = 10; remaining; --remaining)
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
			direction = lower;
		else
			direction = (real)(upper >= 0.0f);
		real blend;
		if (direction != 0.0f)
			blend = upper_fraction > lower_fraction ? lower : upper;
		else
			blend = 0.0f - (upper_fraction > lower_fraction ? lower : upper);
		fraction = (1.0f - blend) * best_fraction + blend * center_fraction;
	}
	else
	{
		fraction = center_fraction;
	}
	*distance *= fraction;
}

void cluster_predict_adjacent_resources(long cluster_index);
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
// attach the camera to, and keeps the view clear of walls unless bit 4 of the flags is set. When the view
// enters another cluster, the resources of the clusters next to it are requested.
// @retail 0x170fd0
void __stdcall camera_observer_build_view(long user_index)
{
	s_camera_observer_motion *state = (s_camera_observer_motion *)g_camera_observer_cameras + user_index;
	point3f position = *(point3f *)&state->current[0];
	transform4x3f const *matrix = &state->matrix;
	real distance;
	if (0.0f > state->current[8]) distance = 0.0f;
	else if (state->current[8] > 3.4028235e38f) distance = 3.4028235e38f;
	else distance = state->current[8];
	vector3f *up = (vector3f *)&state->current[13];
	vector3f *forward = (vector3f *)&state->current[10];
	if (!vectors_are_orthonormal(forward, up))
	{
		*forward = *g_real_math_forward3d;
		*up = *g_real_math_up3d;
	}
	real field_of_view;
	if (g_camera_minimum_fov > state->current[9]) field_of_view = g_camera_minimum_fov;
	else if (state->current[9] > g_camera_maximum_fov) field_of_view = g_camera_maximum_fov;
	else field_of_view = state->current[9];
	state->current[9] = field_of_view;
	if (-50000.0f > position.x) position.x = -50000.0f;
	else if (position.x > 50000.0f) position.x = 50000.0f;
	if (-50000.0f > position.y) position.y = -50000.0f;
	else if (position.y > 50000.0f) position.y = 50000.0f;
	if (-50000.0f > position.z) position.z = -50000.0f;
	else if (position.z > 50000.0f) position.z = 50000.0f;
	if (0.0f > distance) distance = 0.0f;
	else if (distance > g_camera_maximum_distance) distance = g_camera_maximum_distance;
	vector2f direction;
	direction.i = forward->i;
	direction.j = state->current[11];
	normalize2d_fast(&direction);
	position.x += state->current[4] * direction.j + state->current[3] * direction.i;
	position.y = state->current[3] * direction.j - state->current[4] * direction.i + position.y;
	position.z = state->current[5] + position.z;
	vector3f *view_forward = &state->view.forward;
	state->view.forward = *(vector3f *)&state->current[10];
	state->view.velocity.i = 0.0f - state->first_derivative[0];
	state->view.velocity.j = 0.0f - state->first_derivative[1];
	state->view.velocity.k = 0.0f - state->first_derivative[2];
	vector3f *view_up = &state->view.up;
	state->view.up = *(vector3f *)&state->current[13];
	state->view.field_of_view = field_of_view;
	state->view.scale_x = state->current[6];
	state->view.scale_y = state->current[7];
	state->view.aspect = 1.33333337f;
	camera_view_update_projection(&state->view);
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
	if (!(state->flags & 0x10) && distance != 0.0f)
		camera_shorten_distance_for_walls(&position, &distance, view_forward, view_up, 0.02f);
	state->view.position.x = position.x - state->view.forward.i * distance;
	state->view.position.y = position.y - state->view.forward.j * distance;
	state->view.position.z = position.z - state->view.forward.k * distance;
	CAMERA_PLACEMENT_CLAMP(state->view.position.x, -50000.0f, 50000.0f);
	CAMERA_PLACEMENT_CLAMP(state->view.position.y, -50000.0f, 50000.0f);
	CAMERA_PLACEMENT_CLAMP(state->view.position.z, -50000.0f, 50000.0f);
	s_location location;
	location_find_for_position(&location, &state->view.position);
	if (location.cluster_index != NONE)
	{
		if (location.cluster_index != state->view.location.cluster_index)
		{
			long new_cluster = location.cluster_index;
			if (new_cluster >= 0 && new_cluster < *(long *)((byte *)g_loaded_level_section + 0x9c))
				cluster_predict_adjacent_resources(new_cluster);
		}
		state->view.location = location;
	}
	long player_index = NONE;
	if (user_index != NONE)
		player_index = g_local_player_assignments->entries[user_index];
	/* A player that has spawned but has no unit now also asks for the resources around its saved cluster. */
	byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
	if (*(long *)(player + 0x2c) == NONE && !(player[2] & 8) && *g_camera_observer_saved_clusters == g_scenario_loaded_structure)
	{
		long cluster_index = g_camera_observer_saved_clusters[user_index + 1];
		if (cluster_index >= 0 && cluster_index < *(long *)((byte *)g_loaded_level_section + 0x9c))
			cluster_predict_adjacent_resources(cluster_index);
	}
	/* The initial guard value is the lowest float, so the original height test fails at that value. */
	if ((real)fabs(g_camera_height_adjustment_guard) < 0.05f)
		state->view.position.z -= 3.4028235e38f;
}
