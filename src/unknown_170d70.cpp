#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "object_queries.h"
#include <math.h>
#include <string.h>
#include <float.h>

// @flags /O2 /arch:SSE /Gr
#include "projection_storage.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "unknown_11cc90.h"
#include "matrix_transform.h"
#include "axis_rotation.h"
real magnitude3d(vector3f const *v);

extern real g_54e854;
extern real g_54e858;
extern real g_54e85c;
extern real g_54e860;

extern real g_4e9bd0;
short g_468d3c[6] = { 3, 3, 2, 1, 1, 3 };
short g_468d30[6] = { 3, 3, 2, 1, 1, 6 };
real const g_4449c0[6] = { 1500.0f, 1500.0f, 1500.0f, 100000.0f, 100000.0f, 100000.0f };

struct s_view_setup
{
	point3f position;
	s_location location;
	vector3f unknown14;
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

struct s_motion_channels_1701f0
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

// @retail 0x1701f0
void function_1701f0(long player_index)
{
	s_motion_channels_1701f0 *state = (s_motion_channels_1701f0 *)g_4e9bd4 + player_index;
	real *out = state->second_derivative;
	real *fifth = state->fifth;
	real *fourth = state->fourth;
	real *third = state->third;
	real *second = state->second;
	real *time = state->times;
	for (long group = 0; group < 6; ++group)
	{
		real t = *time - g_4e9bd0;
		if (t > 0.0f)
		{
			real t2 = t * t;
			real t3 = t2 * t;
			for (short i = 0; i < g_468d3c[group]; ++i)
			{
				out[i] = fifth[i] * t3 * 20.0f + fourth[i] * t2 * 12.0f + third[i] * t * 6.0f + second[i] * 2.0f;
				if (out[i] > g_4449c0[group] || 0.0f - g_4449c0[group] > out[i])
				{
					for (short other = 0; other < 6; ++other)
						if (other != group && state->times[other] == *time)
							state->times[other] = 0.0f;
					*time = 0.0f;
				}
			}
		}
		else
			memset(out, 0, g_468d3c[group] * sizeof(real));
		out += g_468d3c[group];
		fifth += g_468d3c[group];
		fourth += g_468d3c[group];
		third += g_468d3c[group];
		second += g_468d3c[group];
		++time;
	}
}

// @retail 0x1703f0
void function_1703f0(long player_index)
{
	real inverse_dt = (real)(1.0 / g_4e9bd0);
	s_motion_channels_1701f0 *state = (s_motion_channels_1701f0 *)g_4e9bd4 + player_index;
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
		real t = *time - g_4e9bd0;
		if (t > 0.0f)
		{
			real t2 = t * t;
			real t3 = t2 * t;
			real t4 = t3 * t;
			for (short i = 0; i < g_468d3c[group]; ++i)
				out[i] = fifth[i] * t4 * 5.0f + fourth[i] * t3 * 4.0f + third[i] * t2 * 3.0f + second[i] * t * 2.0f + first[i];
		}
		else if ((state->flags & 1) && ((*channel & 2) || (state->flags & 8)))
			memset(out, 0, g_468d3c[group] * sizeof(real));
		else if (state->flags & 1)
		{
			for (short i = 0; i < g_468d3c[group]; ++i)
				out[i] = 0.0f - delta[i] * inverse_dt;
		}
		long count = g_468d3c[group];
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

PRIVATE inline void cross_product_170c00(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

PRIVATE inline void point_set_170c00(point3f *point, real x, real y, real z)
{
	point->x = x;
	point->y = y;
	point->z = z;
}

PRIVATE inline void placement_basis_170c00(vector3f const *forward, vector3f const *up, transform4x3f *matrix)
{
	matrix->scale = 1.0f;
	matrix->forward = *forward;
	cross_product_170c00(up, forward, &matrix->left);
	matrix->up = *up;
	point_set_170c00(&matrix->position, 0.0f, 0.0f, 0.0f);
}

__declspec(noinline) vector3f *function_170c00(vector3f const *first_forward, vector3f const *first_up, vector3f const *second_forward, vector3f const *second_up, vector3f *out);

// @retail 0x170c00
vector3f *function_170c00(vector3f const *first_forward, vector3f const *first_up, vector3f const *second_forward, vector3f const *second_up, vector3f *out)
{
	transform4x3f first, second;
	placement_basis_170c00(first_forward, first_up, &first);
	placement_basis_170c00(second_forward, second_up, &second);
	return matrix4x3_rotation_between(&first, &second, out);
}

__declspec(noinline) void function_170bb0(real const *second, real const *first, real *out);

/* Retail's one caller (0x16fe90) forms the output address first, then first, then second (0x16feb0, 0x16feb6,
   0x16feb9): right to left over (second, first, out). The output is walked through its own cursor; with the
   parameter itself stepped, this order moves the three incoming registers (round 191). */
// @retail 0x170bb0
void function_170bb0(real const *second, real const *first, real *out)
{
	real *difference = out;
	long channel_index = 0;

	do
	{
		*difference++ = *first++ - *second++;
	} while (++channel_index < 10);
	for (; channel_index < 11; channel_index++)
	{
		/* the subtracted state's basis goes first */
		function_170c00((vector3f const *)second, (vector3f const *)(second + 3),
			(vector3f const *)first, (vector3f const *)(first + 3), (vector3f *)difference);
		second += 6;
		first += 6;
		difference += 3;
	}
}

// @retail 0x170d70
void function_170d70(vector3f const *rotation, vector3f *a, vector3f *b)
{
	vector3f axis = *rotation;
	real angle = normalize3d(&axis);

	if (angle != 0.f)
	{
		real s = (real)sin(angle);
		real c = (real)cos(angle);

		rotate_vector_170d70(a, &axis, s, c);
		rotate_vector_170d70(b, &axis, s, c);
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

PRIVATE inline bool motion_near_zero_170630(real value)
{
	return real_is_finite(value) && fabs(value) < 0.001f;
}

/* advances the player's motion channels by the elapsed time, then rebuilds the forward and up
   vectors at current[10] and current[13] as an orthonormal pair when they drift */
// @retail 0x170630
void function_170630(long player_index)
{
	s_motion_channels_1701f0 *state = (s_motion_channels_1701f0 *)g_4e9bd4 + player_index;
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
		/* retail reads the time step from memory at each use; a const read keeps the compiler from hoisting it */
		real t = *time - *(real const *)&g_4e9bd0;
		if (!(t > 0.0f) && (state->flags & 1))
		{
			for (short i = 0; i < g_468d30[group]; ++i)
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
				for (short i = 0; i < g_468d3c[group]; ++i)
					value[i] = fifth[i] * t5 + fourth[i] * t4 + third[i] * t3 + second[i] * t2 + first[i] * t + constant[i];
			}
			else
			{
				for (short i = 0; i < g_468d3c[group]; ++i)
					value[i] = -(velocity[i] * g_4e9bd0);
			}
			if (group < 5)
			{
				for (short i = 0; i < g_468d3c[group]; ++i)
					current[i] = value[i] + current[i];
			}
			else
				function_170d70((vector3f const *)value, (vector3f *)current, (vector3f *)(current + 3));
		}
		current += g_468d30[group];
		target += g_468d30[group];
		long count = g_468d3c[group];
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
	if (!(motion_near_zero_170630((forward->i * forward->i) + (forward->j * forward->j) + (forward->k * forward->k) - 1.0f) &&
		motion_near_zero_170630((up->i * up->i) + (up->j * up->j) + (up->k * up->k) - 1.0f) &&
		motion_near_zero_170630(dot3f(forward, up))))
	{
		vector3f left;
		cross3f_staged(up, forward, &left);
		cross3f_staged(forward, &left, up);
		normalize3d(forward);
		normalize3d(up);
	}
}

// @retail 0x172350
bool function_172350(point3f const *point)
{
	if (real_in_world_range(point->x) && real_in_world_range(point->y) && real_in_world_range(point->z))
		return true;
	return false;
}

// @retail 0x1723e0
bool function_1723e0(real value)
{
	if (real_is_finite(value) && value >= g_54e858 && value <= g_54e85c)
		return true;
	return false;
}

// @retail 0x172420
bool function_172420(real value)
{
	if (real_is_finite(value) && value >= g_45dbd8 && value <= g_54e860)
		return true;
	return false;
}

// @retail 0x172460
bool function_172460(real value)
{
	if (real_is_finite(value) && value >= g_45dbd8 && value <= 3600.0f)
		return true;
	return false;
}

bool function_a74c0(vector3f const *forward, vector3f const *up);
bool function_a7570(vector3f const *vector);

struct s_checked_placement_1724a0
{
	dword flags;
	point3f position;
	point3f target;
	byte unknown1c[8];
	real scale;
	real radius;
	vector3f forward;
	vector3f up;
	vector3f velocity;
	byte unknown50[0x38];
	real duration;
};

// @retail 0x1724a0
bool function_1724a0(s_checked_placement_1724a0 const *placement)
{
	if (placement && (!(placement->flags & 1) ||
		(function_a74c0(&placement->forward, &placement->up) &&
		function_172350(&placement->position) && function_172350(&placement->target) &&
		function_a7570(&placement->velocity) && function_172420(placement->scale) &&
		function_1723e0(placement->radius) && function_172460(placement->duration))))
		return true;
	return false;
}

struct s_observer_command;
struct s_16f460;
void function_16f460(s_16f460 *state);

#define PLACEMENT_CLAMP_172520(value, minimum, maximum) \
	((value) = (value) < (minimum) ? (minimum) : (value) > (maximum) ? (maximum) : (value))

// @retail 0x172520
void function_172520(s_observer_command *command)
{
	s_checked_placement_1724a0 *placement = (s_checked_placement_1724a0 *)command;
	if (!function_1724a0(placement))
	{
		if (!function_a74c0(&placement->forward, &placement->up))
		{
			placement->forward = *g_4687a8;
			placement->up = *g_4687b0;
		}
		PLACEMENT_CLAMP_172520(placement->position.x, -50000.0f, 50000.0f);
		PLACEMENT_CLAMP_172520(placement->position.y, -50000.0f, 50000.0f);
		PLACEMENT_CLAMP_172520(placement->position.z, -50000.0f, 50000.0f);
		PLACEMENT_CLAMP_172520(placement->target.x, -50000.0f, 50000.0f);
		PLACEMENT_CLAMP_172520(placement->target.y, -50000.0f, 50000.0f);
		PLACEMENT_CLAMP_172520(placement->target.z, -50000.0f, 50000.0f);
		if (!function_a7570(&placement->velocity))
			placement->velocity = *g_4687a4;
		PLACEMENT_CLAMP_172520(placement->radius, g_54e858, g_54e85c);
		PLACEMENT_CLAMP_172520(placement->scale, 0.0f, g_54e860);
		if (!function_1724a0(placement))
			function_16f460((s_16f460 *)command);
	}
}

/* a table of 512 short lists: a bit per list that is in use, the first value
   of each list and the next value after each value */
struct s_short_list_table
{
	dword used[16];
	short first[512];
	short next[256];
};

PRIVATE __forceinline bool short_list_used_173b00(dword const *used, long index)
{
	return (used[index >> 5] & (1 << (index & 31))) != 0;
}

PRIVATE __forceinline void short_list_mark_used_173b00(dword *used, long index)
{
	used[index >> 5] |= 1 << (index & 31);
}

__declspec(noinline) void function_173b00(s_short_list_table *table, short list_index, short value);

// @retail 0x173b00
void function_173b00(s_short_list_table *table, short list_index, short value)
{
	if (!short_list_used_173b00(table->used, list_index))
	{
		table->next[value] = NONE;
		table->first[list_index] = value;
		short_list_mark_used_173b00(table->used, list_index);
	}
	else
	{
		table->next[value] = table->first[list_index];
		table->first[list_index] = value;
	}
}

struct s_ring_buffer
{
	long unknown00;
	long index;
	short values[256];
};

// @retail 0x173b60
void function_173b60(s_ring_buffer *buffer, short value)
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
	byte flag16_2 : 1;
};

// @retail 0x173b80
long function_173b80(s_flag_holder *holder)
{
	return holder->flag16_2;
}

/* ---- the local players ---- */

static inline long local_player_next(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_4e8c20->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

// @retail 0x172750
bool function_172750(long mode, point3f const *point, real radius)
{
	bool result = false;
	real limit = radius * radius;

	for (long i = local_player_next(NONE); i != NONE; i = local_player_next(i))
	{
		s_player_state *player = NULL;
		real distance_squared;

		if (i != NONE && g_4686c4 != NONE)
			player = &g_4e9bd4[i].state;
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

/* ---- the rectangle pool ---- */

struct s_rect4
{
	real x0, x1, y0, y1;
};

struct s_polygon_clip_173380
{
	s_rect4 bounds;
	short count;
	short unknown12;
	point2f *points;
};

short function_23a2b0(short count, point2f const *points, short clip_count,
	point2f const *clip, short capacity, point2f *output, real epsilon);

// @retail 0x173380
long function_173380(s_polygon_clip_173380 const *polygon, s_polygon_clip_173380 const *clip, s_polygon_clip_173380 *output)
{
	output->count = function_23a2b0(polygon->count, polygon->points, clip->count,
		clip->points, 64, output->points, 0.0001f);
	if (output->count == NONE)
	{
		output->count = clip->count;
		memcpy(output->points, clip->points, clip->count * sizeof(point2f));
	}
	return output->count >= 3;
}

struct s_pool_entry
{
	long key;
	short next;
	short unknown06;
	short value08;
	short unknown0a;
	s_rect4 rect;
	short count;
	short unknown1e;
	real *data;
	real unknown24;
	long unknown28;
	byte unknown2c[0x40];
};

struct s_pool
{
	long count;
	s_pool_entry entries[256];
	long data_used;
	real data[10240];
};

struct s_pool_source
{
	byte unknown00[0xa0];
	s_rect4 rect;
	byte unknown_b0[0x198 - 0xb0];
	long count;
	real data[1];
};

// @retail 0x172bb0
short function_172bb0(s_pool *pool, s_pool_source *source, short value, long key)
{
	long count = pool->count++;
	short index = (short)count;
	s_pool_entry *entry = &pool->entries[index];

	entry->key = key;
	entry->next = NONE;
	entry->unknown06 = NONE;
	entry->unknown0a = NONE;
	entry->unknown28 = NONE;
	entry->value08 = value;
	entry->rect = source->rect;

	real *data = &pool->data[pool->data_used * 2];
	pool->data_used += source->count;
	entry->data = data;
	memcpy(data, source->data, source->count * 8);
	entry->count = (short)source->count;
	entry->unknown24 = 0.0f;
	memset(entry->unknown2c, 0, 0x40);
	return index;
}

// @retail 0x173350
short function_173350(s_pool *pool, short index, short value)
{
	while (index != NONE)
	{
		s_pool_entry *entry = &pool->entries[index];

		if (entry->unknown06 == value)
			break;
		index = entry->next;
	}
	return index;
}

/* ---- merging the rectangles ---- */

/* lists of pool entries: bit i of the first 16 words says whether list i
   has a head (heads[i]); the entries are chained through next[] */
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

static inline short list_next(s_pool_lists const *lists, short list, short index)
{
	short current = lists->heads[list];

	while (current != NONE && current != index)
		current = lists->next[current];
	return lists->next[index];
}

struct s_view_cluster_1733e0
{
	short index;
	short counts[6];
	short heads[6];
};

struct s_view_volume_1733e0
{
	long identifier;
	long cluster_index;
	long plane_index;
	byte unknown0c[0x20 - 0xc];
	real distance;
	byte unknown24[0x108 - 0x24];
};

struct s_view_collection_1733e0
{
	short active;
	byte unknown02[2];
	byte camera[0x1bc];
	byte unknown1c0[0xa6c - 0x1c0];
	short cluster_count;
	s_view_cluster_1733e0 clusters[128];
	byte unknown176e[2];
	long order[128];
	short volume_count;
	byte unknown1972[2];
	s_view_volume_1733e0 volumes[512];
};

struct s_frustum_1648d0;
struct s_camera_163db0;
struct s_16e150_bits;
bool function_163db0(s_camera_163db0 const *camera, long identifier, box2f const *rectangle, s_frustum_1648d0 *result);
void function_16de20(short index, s_16e150_bits const *table, dword *output);
bool __stdcall function_134950(long a, long b, void const *context);
#include "array_sort.h"

// score 9 (was 11): the only differences are the register order of the loop bound reload (ours ecx then eax,
// retail eax then ecx) and the call to sort_4byte, where retail sets the register argument (`lea ecx,[ebx+0x1770]`)
// before the last stack push (`push edx` holding &camera) and ours after it. Tried: a local for the context, a local
// for the count, a local loop counter, none changed it. Permuter (25 min on r621): best 9 (full image 10), only with
// a volatile store to the cluster's first count; not kept.
// Round 98 (m3 lane 2, plain): parameters ordered (cluster_index, collection, camera) from the setup at retail's only call
// (0x13214b sets the collection's ebx before the cluster's eax; caller 0x1320f0 then matches): 9 (same code here).
// only the register order of the loop bound reload differs (ours ecx then eax, retail eax then ecx;
// retail's `mov eax, [abs]` is a byte shorter, hence 320/319). Earlier, the call to sort_4byte also differed, where
// retail sets the register argument (`lea ecx,[ebx+0x1770]`) before the last stack push (`push edx` holding &camera)
// and ours after it; that agrees since sort_4byte takes its scratch pointer first. Tried: a local for the context, a local
// M3 lane 8 r182 (fast), all 9 (same latch): the bound written `g_4e0348->list_count > i` (only the compare flips);
// the loop as `while` with `++i` at its foot; a local copy of g_4e0348 read by the bound (the global is still reloaded),
// or passed to 0x16de20; `cluster->counts[0]++` and `+= 1`; `collection->cluster_count++`; a `short` cluster index;
// the step `i++`.
// @retail 0x1733e0
void function_1733e0(long cluster_index, s_view_collection_1733e0 *collection, byte const *camera)
{
	memcpy(collection->camera, camera, sizeof(collection->camera));
	collection->active = 1;
	collection->cluster_count = 0;
	collection->volume_count = 0;
	if (cluster_index != NONE)
	{
		dword visible[16];
		s_match_globals const *bits = g_4e0348;
		function_16de20(cluster_index, (s_16e150_bits const *)bits, visible);
		for (long i = 0; i < bits->list_count; ++i)
		{
			if ((visible[i >> 5] & (1 << (i & 31))) && collection->cluster_count < 128)
			{
				long index = collection->cluster_count;
				s_view_cluster_1733e0 *cluster = &collection->clusters[index];
				collection->order[index] = index;
				cluster->index = (short)i;
				cluster->counts[0] = 0;
				cluster->heads[0] = NONE;
				++collection->cluster_count;
				short volume_index = collection->volume_count;
				if (volume_index < 512)
				{
					s_view_volume_1733e0 *volume = &collection->volumes[volume_index];
					collection->volume_count = volume_index + 1;
					function_163db0((s_camera_163db0 const *)camera, 0, (box2f const *)(camera + 0xa0), (s_frustum_1648d0 *)volume);
					++cluster->counts[0];
					if (cluster->heads[0] == NONE)
						cluster->heads[0] = volume_index;
				}
			}
		}
		c_array_sorter sorter;
		sorter.sort_4byte(collection->order, collection->cluster_count, function_134950, collection);
	}
}

// @retail 0x172ee0
bool function_172ee0(long *cluster_map, s_pool_lists const *lists, s_pool *pool, byte const *cameras,
	long group, s_view_collection_1733e0 *collection, long entry_index, long cluster_index)
{
	bool result = true;
	long cluster_slot = cluster_map[cluster_index];
	s_view_cluster_1733e0 *cluster;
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
		s_match_globals const *geometry = g_4e0348;
		do
		{
			short volume_index = collection->volume_count;
			if (volume_index >= 512)
			{
				result = false;
				break;
			}
			s_pool_entry *entry = &pool->entries[entry_index];
			if (entry->unknown28 == NONE)
			{
				collection->volume_count = volume_index + 1;
				s_view_volume_1733e0 *volume = &collection->volumes[volume_index];
				s_camera_163db0 const *camera = (s_camera_163db0 const *)(cameras + entry->key * 0x1bc);
				if (function_163db0(camera, entry->key, (box2f const *)&entry->rect, (s_frustum_1648d0 *)volume))
				{
					volume->cluster_index = cluster_slot;
					volume->distance = entry->unknown24;
					entry->unknown0a = volume_index;
					short portal_index = entry->unknown06;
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

PRIVATE __forceinline long list_head_index_1730a0(s_pool_lists const *lists, short index)
{
	if (short_list_used_173b00(lists->valid, index))
		return lists->heads[index];
	return NONE;
}

// @retail 0x1730a0
void function_1730a0(s_pool_lists const *lists, s_pool *pool, long *cluster_map,
	byte const *cameras, long group, s_view_collection_1733e0 *collection)
{
	long count = pool->count;
	s_pool_entry *entry = pool->entries;
	for (long index = 0; index < count; ++index, ++entry)
	{
		long cluster_index = entry->value08;
		if (index == (short)list_head_index_1730a0(lists, (short)cluster_index))
		{
			if (!function_172ee0(cluster_map, lists, pool, cameras, group, collection, index, cluster_index))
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

// @retail 0x172c70
void function_172c70(s_pool_lists *lists, s_pool *pool)
{
	for (long list = 0; list < g_4e0348->list_count; list++)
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
					entry->unknown28 = next;
					other->unknown24 = MIN(entry->unknown24, other->unknown24);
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

// score 172 (was 199): the shared rotation_from_axis_sine_cosine (vector_products.h, this function's two calls are its
// only ones) stores each product of two components in the matrix and raises it there by the sine term, as the matched
// 0x22850's helper does, and the closing dot product is the existing dot3f_kij (1468/1464 B, +0x2a; aligned rows off
// 139 -> 105, registers masked 76 -> 64). Earlier 199 (was 278): vector3f squares in shared rotation_from_axis_sine_cosine (vector_products.h; 0x22850 unchanged at 177) + point2f angles + sinf/cosf for both rotations (1468/1464 B, exact frame 0x50, +0x2a, al 135, mk 76, plain-confirmed; 170 of the first 174 insns match verbatim; remaining: second cross3f xmm0 forwarding/register choice, second rotation squares/sine_axis slot swap, and tail [eax+4]/[eax+8] + diff order). Earlier 278 (was 287): second axis through existing cross3f (non-aliasing &axis; retail computes i, j, k; 1476/1464 B, 360/359 insns, frame 0x4c against 0x50, plain-confirmed). Earlier 287 (was 325; full build): both rotations through the shared rotation_from_axis_sine_cosine (vector_products.h, also 0x22850) in place of a local copy. Earlier 325 (was 334): GB r44 kept 334 -> 325 (1464/1464 B, frame 0x50, +0x5d first diff, al 311 vs 378): matrix3x3 + 0x1544e0-style squares-first builder + existing function_2477b1 + cross3f_staged + magnitude3d without projected_half. Unity now starts in XMM5 and opening matches through +0x5c; two first-axis squares still spill before fptan and second-axis rotation still differs.
// Earlier (346, was 346): Logic walked block by block against retail: every call, constant and field offset agrees.
// The sums' grouping differs: retail adds the rotation terms in a different order in each of the four
// rotations (first-axis forward 0x171f17, first-axis up 0x171fb2, second-axis forward 0x17219e, second-axis up
// 0x172233). For i it uses ((i,k),j) / ((k,j),i) / ((k,j),i) / ((i,k),j), for j ((k,j),i) / ((i,k),j) / ((k,j),i) /
// ((i,k),j), and for k ((j,k),i) / ((i,j),k) / ((j,k),i) / ((i,j),k); the helper uses the first form everywhere.
// A helper that picks the grouping per call reproduces all four (checked in our output) but scores 361.
// What still differs is register choice and scheduling: retail holds the constant 1.0 in xmm5 for the whole
// function and computes axis i2/j2/k2 before the first fptan, ours spills them; retail multiplies s*axis.i on the
// x87 stack (fld/fmul/fstp 0x171e56-0x171e6d) and the other products in SSE; the deviation sum is fld/fmul-per-term
// in retail, ours loads all three first.
// Tried (no gain, all 356-383): sk/sj/si locals before or after the squares (357-383), ratio/original/vertical
// statements moved (360-361), deviation as float sum (367), per-term (double)(a*a) (372), double locals (419).
// The first unity load and original-axis squares keep their opening registers. The frame still agrees.
// Shared cross 346; staged cross 350; unconditional input vector 370; input scalars 413;
// staged output scalars 465; complete output vector 396; native three-axis matrix 346; reciprocal-bound ternary 346.
// NOT kept: the four alias-free transforms also demote the matched view initializer in preview.
// Unity remains in XMM3, while retail uses XMM5 and carries the squares through the tangent.
// Squared-axis vector 387; squared axis in matrix diagonal 361; shared weighted k 376;
// weighted-axis vector 343; retained original forward scalars 378; one horizontal field read 379;
// vertical field result reused for the half-angle 363; sin and cos passed to the matrix builder 350.
// NOT kept: the weighted-axis vector gains three at 1453 bytes and leaves the unity register different.
// Unity and the first axis squares still have different registers.
// Tried second angle after the first matrix 367, second angle after the first complete rotation 386,
// second angle evaluated first 339, both atan results used at their matrix calls 402, earlier scaled
// vertical tangent with deferred arctangent 352, shared axis-angle builder for the world axis 391, shared
// axis-angle builder for the rotated axis 331, shared axis-angle builder for both axes 347.
// NOT kept: The common builder for the rotated axis reaches retail length but combines two axis components
// before the cosine factor where retail scales one component first. Reversing the angle definitions gains
// seven and shortens the body.
// Matrix returned by value 471 (initializer loses its match); shared alias-safe transform 361; staged basis transform 368.
// Axis-square diagonal accumulators 346; staged diagonal 363; separate scaled cosine terms 363.
// Original direction copied by memcpy 346; separate transform source pointer 383. Unity still starts in XMM3.
// Forced alias-safe transform 346; descriptive axis-square names 346; pair-local sine products 376;
// retained rotated-forward address 350; staged dot 346; staged double squares or interleaved deltas
// and squares 349 each; double deviation vector 392. NOT kept: the first unity register remains
// different, and the new deviation forms shorten the function away from retail.
// Shared sine-axis scale after or before cosine 360/358. Cosine-complement scale 331.
// Cross terms staged per pair 366. Grouped common builder for the rotated axis 351,
// with shared sine contributions 516. Rescaled original forward 349, with shared point difference 395.
// NOT kept: cosine-complement scaling holds the axis components live where retail reads them again.
// The retail second rotation scales j before multiplying by i. Preserving that grouping still differs.
// The first-axis squares still spill and unity still starts in XMM3. Squares passed as a vector before
// vertical calculation 343, before the half-angle 333, between angles 330; scalar square inputs
// before the half-angle 392, between angles 389; double angles 348; shared double-factor
// sine-axis scale 374; double diagonals 397.
// NOT kept: the 330 vector form reaches 1464 bytes but uses frame 0x4c and still spills two
// squares. The double-angle form also demotes the matched initializer.
// Named square inputs together 381 or paired with products 379. Sine products before or after
// complement products 354/343. Row aggregate 492; symmetric coefficients then aggregate 469.
// Early horizontal axis 381; named double vertical tangent 368.
// NOT kept: the 343 form gains three at 1465 bytes with frame 0x54, and unity moves to XMM6.
// Both aggregate forms also demote the matched view initializer. The original square spills remain.
// Original forward captured after the ratio, vertical field, both angles or first matrix
// 345/345/345/358. Forward component capture split around the ratio after i or j 367/367.
// Ratio computed before and stored after the capture 349. Shared forward address through both rotations 365.
// NOT kept: the one-point gains leave unity in XMM3. Split captures and the shared forward address
// change the matched initializer. The opening body is restored.
// The two axis squares still spill before the tangent. Float sine/cosine/both
// 362/362/372; float horizontal tangent 372; float vertical arctangent 337;
// float half-angle tangent 371; float scale arctangents 346; float tangent
// and arctangent in both scale paths 336. NOT kept: the float paths admit
// different precision boundaries. The two lower scores still spill two
// squares, and the 337 form adds a move while using XMM7 for unity.
// Common real unity for the two matrix expansions and inverse 363, also for the vertical
// arctangent 333, or separate matrix-local unity 345. Shared unity with staged cosine
// complement 339, grouped diagonal complements 402, symmetric field initialization 370,
// diagonal field accumulation 370, or separate cosine conversion 361.
// NOT kept: 333 still spills two axis squares and uses XMM7 for unity. The extra unity local
// and helper argument change allocation only. The separate cosine conversion loses the initializer.
// Sine j/k before cosine and i after; double i sine intermediate; descriptive trig names
// Axis reference, matrix output reference, immutable original forward, symmetric matrix
// with signed corrections, and the builder returning its output pointer: 370/364/346/346/346/346/395/346.
// NOT kept: Two first-axis squares still spill across the half-angle tangent and unity starts in XMM3.
// Unity and the first-axis squares still have different registers. Indexed axis squares 414,
// with a component local 354; scalar squares with a diagonal loop 403; both loops 365;
// complement loop before or after cosine 370/373; three loops 382; in-place diagonal loop 406.
// NOT kept: the new forms all change the 0x50 frame and raise the score.
// One-argument vertical field arctangent 351. Explicit denominators at
// horizontal/vertical/both scaled angles 373/373/368. With the one-argument
// vertical field these score 377/377/372. Naming that vertical ratio on
// the combined form gives 339. NOT kept: seven points, with unity in XMM2
// at entry against XMM5 and FLD1 replacing the vertical unity memory load.
// Unity still starts in XMM3. Forward-field pointer through deviation or only the rotations 355/357.
// Up-field pointer at first rotation or entry 362/361. Both pointers early or up bound later 360/360.
// Both field references or both pointers at first rotation 361/359. NOT kept: all regress, and six
// forms also demote the matched initializer.
// Named horizontal half-angle 346, projected half-angle before doubling 337 reduced and 334 plain,
// named vertical field with a following field read 349, both fields before publication 363,
// published half-angle expression at each use 337, scaled tangent accumulators 345, referenced
// horizontal field 356, shared original-direction setter 380.
// NOT kept: the repeated half-angle is 1454 bytes and duplicates a computed value. The original-direction
// setter demotes the matched initializer.
// Saved forward, rotation workspace, second axis and unrotated-copy names 337 each.
// Horizontal/vertical angle names, deviation component names, late matrix declaration,
// and second axis declared beside matrix 337 each (reduced control 337).
// The square spills and early EDI save survive all eight forms.
// Scaled k with compound scaling 349, after the first diagonal 361, or at each mixed pair 355.
// Separate sine conversion 364 or delayed past cosine 365. Component-first sine products 337.
// Signed pair accumulators 349; sine products at diagonal boundaries 343.
// NOT kept: two axis squares still spill. The separate sine conversions also demote the view initializer.
// The ratio publication and projected slope still do not recover the unity register.
// Named tangent before/after ratio 385/385, named slope before/after ratio 363/363,
// compound aspect correction with ratio before tangent or between stages 385/385,
// ratio store after projected angle 337 reduced, and retained ratio through slope 392.
// NOT kept: the best ties the 337 reduced control at retail length, still spills
// two squares, and leaves unity in XMM7. The other forms shorten the body.
// Axis-square constants 337; component square accumulators 339; staged diagonal contributions 381;
// pair-local cross products after their diagonal 357; square as first diagonal summand 337;
// diagonal-first publication 384; cosine bound to diagonal scope 384; joint trig declaration 337.
// NOT kept: reduced control 337, full 334. Unity and two axis-square homes remain different.
// Saved forward, rotation workspace, second axis and unrotated-copy names 337 each.
// Horizontal/vertical angle names, deviation component names, late matrix declaration,
// and second axis declared beside matrix 337 each (reduced control 337).
// The square spills and early EDI save survive all eight forms.
// M3 lane 3 r282 (H2M_FAST, reduced control 337 against full 334): 1 to 7 dead longs at the top
// 337/370/353/365/356/358/357 (the length moves, unity and the square spills stay); sine and cosine through
// an inline out-pointer helper 337 (one row's operand order moves); the squares written at their uses with
// no named squares 364 (1449 B); the axis components read once into locals 377 (1427 B); the second axis
// through cross3f_staged 339 (1456 B). KEPT: the second axis through the shared cross3f in place of the
// file's private copy of it (same code, 337 reduced; the copy removed).
// Paired sine/cosine fields or aggregate 364/364, staged scalar assignments 337,
// trig values rounded together 355. A scoped half-angle leaves each score unchanged.
// NOT kept: reduced control 337, full 334. The pair shrinks the frame and delayed rounding
// changes the matched initializer. Unity and two square homes still differ.
// Angle pair by aggregate or fields 378/378, with shared tangent 361 or produced vertical field 390.
// Horizontal or vertical conversion at the matrix call 368/395, double half-angle 345,
// and doubled projection by addition 337. NOT kept: the addition ties the reduced control.
// Pair forms enlarge the frame and all other forms shorten the body.
// Shared diagonal calculation direct, with a named complement, with a named scaled
// complement, or with a complement accumulator 339/356/386/386. With a shared
// signed-pair store 380/402/367/367. NOT kept: every form shortens the matrix
// construction and leaves the unity register and square spill different.
// M3 lane 13 r139 (main re-measured 334 plain): the axis rotation rewritten in the shape of the code base's other axis
// rotation (sine and cosine first, then the squares, a sine-axis vector, each off-diagonal pair after its diagonal, the
// (1-c)*k product shared) 302 fast; with retail's (1-c)*i*j grouping 299 fast but 367 plain (1487 B, frame 0x4c, the EDI
// save scheduled before the first rotation); with the complement declared before the first diagonal 298 fast, 376 plain
// (1493 B); with the matrix stored as forward/left/up (retail keeps tij - s*k at +0xc) 291 fast. In the fast image unity
// then takes XMM5 and the first rotation's squares stay in XMM0/XMM2/XMM7 as retail; the second rotation and the deviation
// tail differ. Dead initialised locals on the 291 form 282/277/346/352/274/274/291 for 1..7 (diagnostic; uninitialised ones
// and their position change nothing). Fast, on the 291 form: `limit` folded 367, with the vertical-angle local 356, the
// vertical-angle local alone 355, `limit` and `half` 321, both angle intermediates 291; helper locals tk 317, tij 380,
// one_minus_c 309; sine products j, k, i 341; squares as a vector 339; sine-axis vector before the squares 337. On main's
// body: the deviation as a component vector squared from its fields 361 fast (1438 B; retail's interleaved store, fld,
// fmul tail but in i, j, k order), the float sum of the named differences 339 fast.
// Vector diagonal complements: separate or in-place scale 395/408, separate or in-place
// scale and sum 407/382, scaled-add 396, complements before trig 390, aggregate
// complements 369, retained scalar squares with vector scaling 415. NOT kept: all enlarge
// the 0x50 frame and regress from the 337 reduced control. Unity and square homes still differ.
// Pass rounded sine at the matrix call, named there or named at angle production
// 363/330/378 against the 337 reduced control. Cosine counterparts 367/358/351.
// Pass cosine and its complement at the call or angle producer 350/376.
// NOT kept: the 330 form shortens to 1445 bytes, loads unity into XMM3 and
// still spills two squares. Cosine inputs grow the frame to 0x54.
// Diagonal-field squares before/after trig 370/337. Diagonal-field complements or cosine products 370/383.
// Symmetric positive-field sine or cosine contributions 345/350. Square plus sine fields 358, diagonal and
// symmetric cosine fields 380 (reduced control 337). NOT kept: the tied form grows to 1473 bytes, and the other
// allocations score higher. Unity and the two square spills still differ.
// M3 lane 8 r225 (h2m fast, reduced control 337): retail squares each difference as fld/fmul from its own spill,
// interleaved with the SSE rows; ours converts each once and squares on the x87 stack. The differences held in a
// vector with stores k, j, i / i, j, k / k, i, j and the squares summed k, j, i, or summed i, j, k: 353 each (1444 B,
// the tail still loads all three first); both sides cast to double 337; the differences as doubles 396 (1417 B);
// the squares summed x, y, z 337; the rows computed x, y, z 337. The matrix stored transposed (tij - s*k at +0xc as
// retail) with the transform reading it transposed 358 (1453 B); a second matrix for the second rotation, declared
// there or at the top, 344 (1442 B).
// M3 lane 5 r237 (H2M_FAST, reduced control 337): the file's other axis-angle builder and transform (the unused inline
// pair above the view-setup helpers) for the first rotation only 386 (1425 B), both builders 360 (1455 B), the four
// transforms 368 (1441 B), builders and transforms 359 (1473 B), the second builder only 352 (1464 B). Body unchanged.
// Scalar square complements before sine or between sine and cosine 349/349.
// Cosine-seeded diagonal accumulators 385; cosine-first products 337; early
// complement accumulators 389; early complements in diagonal fields 354;
// square-seeded cosine accumulators 381; early axis-derived complements 388.
// NOT kept: cosine-first ties the reduced control. The square spills and unity
// register remain different, and early field staging changes the frame.
// M3 lane 5 r243 (reduced image, control 337): the residue is mostly code shape: ours evaluates three diagonal terms
// `(1 - square) * c + square` on the x87 stack from spilled squares (fld unity, fsub, fmul, fadd) where retail keeps the
// squares in XMM0/XMM2/XMM7 and uses subss/mulss/addss; the unity constant's register alone moves it to 325. In the
// axis-angle helper: sine and cosine ahead of the squares 364, ahead of the squares with the complement before them
// 364, the squares in k, j, i order 368, cosine ahead of sine 361 (each with a 4-byte larger frame); the diagonals as
// `c * (1 - square) + square` 337 (the same code: the product order is canonical).
// Builder inline or automatic 761/761, automatic transform 337, both automatic 761
// (reduced control 337). Symmetric pairs before diagonals 359, negative or positive
// partners first 368/373, late second and third squares 375. NOT kept: the builder
// needs forced expansion in this image, and the coefficient forms change the frame.
// Transform row accumulators 390; partial sums 346; terms formed one row at a time 356; all terms before output 453; partial and final terms before output 395.
// Bounded alignment 337; separate reciprocal arms 352; named squared deviation 337. Reduced control 337.
// NOT kept: the tied forms leave the opening unity register and two squares spilled. The staged row terms increase the frame.
// M3 lane 3 r308 (H2M_FAST with 0x1726d0 and 0x170fd0, MATCH throughout; control 337, aligned 250): 50 forced XMM
// rankings and picks give 333 at best. The file's generic builder at both calls 360 (1455 B), the generic transform at
// the four calls 368 (1441 B), both 359 (1473 B); this builder's rows in retail's order (diagonal, complement, each
// pair's product beside its rows) 357 (1448 B), with the sine products named right after the sine 337 (frame 0x54).
// M3 lane 8 r238 (H2M_FAST with 0x1726d0 and 0x170fd0, MATCH each run; reduced control 337): the builder's sine and
// cosine as `sinf`/`cosf` 339 (1450 B); the two scale angles as `atanf(tanf(half) * scale)` 380 (1429 B); the matrix
// declared after the second angle 337 (same code); the transform's in-place copy taken from `*out` 351; the builder's
// three sine products named after the complement products 339 (1466 B).
// The fixed-axis unity register and two square spills still differ. Existing general builder for the fixed axis 386;
// general forward/up/both transforms on the fixed axis 385/364/379, or general builder and both transforms 356;
// general forward/up/both transforms on the moving axis 360/346/348. NOT kept: every form shortens the rotation and regresses.
// M3 lane 14 r157 (fast screens with 0x1726d0, 0x170fd0, 0x172c70, 0x173910, 0x171d00 and 0x1701f0, all MATCH; reduced
// control 337, plain 334, difflib-aligned 378 plain). Forms: the closing dot through dot3f 342 (1453 B); the matrix as
// the existing matrix3x3 (forward, left, up) with the existing function_2477b1 transform 367 (1441 B), with
// vector3f_rotate_into_axes 377 (1426 B); the matrix as matrix3x3 with this file's transform and sums unchanged 337 fast,
// 334 plain (aligned 357 against 378: every matrix element then sits at retail's offset, tij - s * k at +0xc, but the
// code is otherwise the same; held as a patch); on it tij formed first 348
// (1455 B), with the shared (1 - c) * k named 357 (1431 B); tij first on main's matrix 348. Body unchanged.
// M3 lane 12 r192 (H2M_FAST with 0x1726d0 and 0x170fd0, MATCH each run; control 337): the limit written as two
// literals (no `limit` local) 338 (1456 B); the deviation as `sqrt(dot3f(&difference, &difference))` of a difference
// vector stored k, j, i 361 (1438 B); the clamp as a ternary 337 (same code); the deviation's squares accumulated into
// a double local 341 (1448 B); the scaled original through vector3f_scale before the differences 354 (1448 B). The
// allocator's first-rotation block has about forty XMM candidates in one ranking (a tracer run), not a single tie.
// M3 lane 11 r173 (H2M_FAST with 0x171830/0x1726d0/0x170fd0/0x172c70/0x173910/0x171d00/0x1701f0, all MATCH but 0x171830;
// reduced control 337 with a builds-differently caveat, so the best forms were re-measured plain; plain control 334).
// Forms: the forward copy taken right before the first rotation (after both angles) 336 fast, 333 plain; the ratio
// computed and stored ahead of the forward copy 336 fast, 333 plain; both together 336 fast; the copy declared const 337
// (same code); the deviation terms written `dz * (double)dz` 337 fast, 334 plain (same code). Re-measured listed forms:
// the ratio stored after the vertical field 337, the shared tangent named 385 (1428 B), the second axis declared beside
// the matrix 337, the squares accumulated into a double 341 (1448 B). Retail's tail squares each difference as
// `fld [d]; fmul [d]` right after storing it; ours loads all three and squares register copies.
// M3 lane 13 r166 (reduced-image screens, control 337): the rotation matrix declared ahead of the forward copy 337 (same
// code); the builder's (1 - c) * k shared by its two products, tik and tjk written at each use, 356 (aligned distance
// 377 -> 323, unity then in XMM2); the clamp as `dot <= limit` 337; the forward copy taken after the vertical field of
// view 337 (same code); the transform's sums unparenthesised 368. Body unchanged.
// M3 lane 15 r159 (reduced-image screens with 0x1726d0 and 0x170fd0, both MATCH each run; control 337, aligned
// distance 377). Operand-order reading of the first rotation: retail multiplies the complement first and reads the
// axis from memory at each use ((1 - c) * i * j; (1 - c) * k shared by the two k products), ours loads the axis
// components into registers ahead of the tangent, which leaves no register for two squares (they spill and their
// diagonals fall back to the x87 stack). A named complement never sorts ahead of a read through the axis pointer.
// Forms: the builder's three products ungrouped 374 (aligned 346); the transform's sums ungrouped 368 (372); both 361
// at 1451 B (aligned 320; the written order of the sums' terms then changes nothing); the complement written at each
// use, `(1.f - c) * axis->k * axis->j`, with ungrouped sums 335 (aligned 387: the complement then sorts first, but
// the j and k reads rank equal and the first pair comes out (1 - c), j, i against retail's (1 - c), i, j), with
// grouped sums 364 (354); every element as one expression with no pair locals 367 (347), with grouped sums 385 (359);
// the six orders of the three square declarations with the complement unnamed or named and the sums ungrouped or
// grouped 335-380 (24 builds; best aligned 320, the named ungrouped form). Body unchanged.
// M3 lane 7 r247 (reduced-image screens with 0x1726d0 and 0x170fd0, both MATCH each run; control 337 reduced, 334 plain;
// difflib-aligned 372 reduced, 378 plain). Reading: retail's builder runs in the statement order of the matched 0x1544e0
// builder (squares and the three sine products ahead of the first matrix store, then forward.i, the complement,
// `(t * i) * j`, left.i and forward.j, left.j, the shared `t * k`, ...); every axis read that follows a matrix store stays a
// memory operand, which leaves XMM0/XMM2/XMM7 to the squares and XMM5 to unity. LEAD (held as a patch; the plain count
// rises): the builder rewritten that way on matrix3x3 (sine and cosine first, scalar squares, a sine-axis vector, named
// `t`, shared `t * k`) with this file's transform on forward/left/up: 299 reduced at 1483 B and frame 0x4c (the first
// rotation is retail's instruction for instruction but for four schedule swaps), 367 plain at 1487 B (aligned 242 against
// 378). On it: the squares ahead of sine and cosine 344 (1453 B, frame 0x50); the squares as a vector 333 (1481 B, frame
// 0x54), both 347 (1464 B); squares, sine, the sine-axis vector, then cosine 379, with vector squares 358; the transform's
// sums flat 325 (1500 B); three named sine products for the vector 336 (1444 B), with flat sums 299 (1485 B); the builder
// taking sine and cosine from the caller 295 (1472 B), with flat sums 326. What the lead lacks: one 4-byte cell (retail
// keeps the second rotation's squares in the 12-byte cell the copies share and its sine products in three low cells).
// The reduced/plain disagreement is one placement: the aggregate copies take EDI in a late pass (the first dead register);
// a small reduced image saves it where retail does (`push edi` ahead of the second transform's copy, `pop edi` ahead of the
// deviation tail) and the full image saves it in the entry block. Cause: the `double` projected half-angle local. In a
// reduced image that holds the game's main call closure (0x1c3770, 0x1d1b60, 0xdb760, 0xdb5c0, 0xd6800 or 0xd8a40 listed
// with this function) the code is the full link's (334, no builds-differently caveat), and there the doubling written in
// one expression with no double local puts the save back at retail's place: 346 at 1448 B (plain-confirmed 346, aligned 327
// against 378), `2.0 *` written first 346 (same code), the arctangent rounded into a real local and doubled 348 (1437 B),
// `(real)atan2(...) * 2.0f` 371 (1430 B). So the listed "projected half-angle before doubling ... 334 plain" is that
// save's positional effect, not structure; retail has no entry-block save. The lead's forms without the double local, in
// the large image: the lead itself 353 (1476 B, aligned 366), squares first 352 (1472 B), vector squares 361, both 363,
// squares, sine, vector, cosine 373, `(t * j) * i` 360, flat sums 348 (1484 B), named sine products 348 (1472 B), both 343
// (1469 B), sine and cosine from the caller 351, with flat sums 351, the real-local doubling on the lead 363; the lead
// with the double local there 367 (the plain number). Adding the callers' callers (0x3f660, 0x16f280) or the file's other
// 32 functions to the small image, or moving this definition next to 0x170fd0 in the file (a plain check), moves nothing.
// M3 lane GB r41 (38 fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH; control 334 at 1464 B,
// frame 0x50, aligned 378). LEAD, not kept (frame 0x4c vs 0x50, length 1478 vs 1464 B; held as a patch): 0x1544e0-style
// matrix3x3 builder (s, c, scalar squares, vector3f sine_axis, named t, (t * axis->i) * axis->j, shared tk) + flat sums +
// no projected_half local + inlined existing magnitude3d(&diff) gives 289 (aligned 279, masked 171; matches opening and
// first rotation verbatim with XMM5=1.0f, XMM0/XMM2/XMM7 squares, retail push/pop edi, divss xmm5,xmm0, and retail's
// interleaved store/fld/fmul tail in i,j,k order; diff.i/j/k same 289). Also on that builder without projected_half:
// vector3f squares + vector3f sine_axis + float sqrt((diff.k*diff.k + diff.j*diff.j) + diff.i*diff.i) 286 (1478 B, fr 0x54,
// al 272, mk 142); scalar squares + vector3f sine_axis + scalar dz/dy/dx float sqrt((dz*dz+dy*dy)+dx*dx) 284 (1477 B, fr
// 0x4c, al 244, mk 173; unparenthesised 333, grouped 316); vector3f squares + scalar si/sj/sk + magnitude3d 303 (grouped 319)
// or + scalar float sqrt 291/334/319; magnitude3d + grouped transform 310 (1464 B, fr 0x4c); vector3f_scale(axis, s,
// &sine_axis) + magnitude3d 345/335 (1464 B, fr 0x50); inlined existing distance3d on scaled/in-place original (reproduces
// retail's interleaved store/fld/fmul tail in i,j,k order): on HEAD 347/357 (without projected_half 369), on matrix3x3
// builder 338-356 (with vector3f_scale sine_axis 334 at fr 0x50, sin/cos from caller 328-360); magnitude3d on HEAD 345;
// dot3f + vector3d_from_points3d + magnitude3d 344-354. Body unchanged.
// M3 lane GB r44 (34 fast trials across 3 batches with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH;
// control 334 at 1464 B, frame 0x50, +0x1c, al=378): KEPT 334 -> 325 (1464/1464 B, frame 0x50, +0x5d, al=311, mk=232):
// matrix3x3 + 0x1544e0-style squares-first builder + existing function_2477b1 + cross3f_staged + natural i/j/k diff with
// existing magnitude3d and no projected_half local (first 26 insns including XMM5=1.0f and push/pop edi match retail
// verbatim; plain-confirmed in full check). Also tried on function_2477b1 without projected_half: squares-first + cross3f
// + magnitude3d 326 (1468 B, fr 0x50, ins 359/359, +0x5d; with flat local transform 326; with (t*j)*i 331; with dot3f 331;
// with vector3f_scale + vector3d_from_points3d 349; without limit local 344; with projected_half 351; with
// vector3f_rotate_into_axes 381; with float sqrt 331 at 1464 B, fr 0x50, mk 196; with distance3d(&view->forward, &scaled)
// or in-place 348/337); s,c-first + function_2477b1 + magnitude3d 289 (1478 B, fr 0x4c, al 268, mk 173; with distance3d
// right/in-place 345/339, mk 165/203; with dot3f + vector3f_scale + vector3d_from_points3d 346 at 1464 B, fr 0x4c);
// vector3f squares + scalar si/sj/sk + function_2477b1 302-356 (fr 0x4c); existing decal_matrix3x3_rotation_17fd20 +
// function_2477b1 + magnitude3d/float sqrt/double dev/projected_half/distance3d 363/396/389/357/341 (fr 0x54; distance3d
// hits 1464 B and mk 158); vector3f_scale sine_axis + function_2477b1 + magnitude3d 345 (1464 B, fr 0x50).
// M3 lane 2 r173 (reduced-image screens with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH; control 325). Frame
// reading from the allocator's slot packing: retail's 0x50 frame keeps one 12-byte slot at +0x8 that the second
// rotation's sine products, the deviation difference and the stored second angle (+0xc) share, and the second
// rotation's squares at +4/+8 of the copies' slot (+0x20). Ours puts the difference in the original's slot and the
// squares in 4-byte cells. Forms: the builder in the matched 0x1544e0 order (sine and cosine first) 286 (1478 B,
// frame 0x4c); with the squares as a vector 315 (frame 0x54); with distance3d on the original scaled in place 354,
// on a scaled copy 340, both with vector squares 337; the difference declared at the top 286 (same code); vector
// squares plus the two angles as one two-element array 306 at 1464 B with retail's frame 0x50 (as a vector2f 310),
// scalar squares with the array 335 (frame 0x54). LEAD (held as a patch, match-only: the builder order, the vector
// squares and the angle pair only move homes): that form with cross3f for the second axis 259 (1471 B, frame 0x50,
// aligned 236 against 311): the opening and first rotation are retail's but for the ratio store scheduled ahead
// of the original copy, the half-angle fmul one slot late and the sine-k/cosine registers swapped (XMM4/XMM6), and
// the tail's differences land in retail's +0x8 cells. Still different: each transform's sum order (ours (k, j), i
// in all four), the cross product's operand order, the tail reading forward.j/k through ESI where retail uses the
// forward pointer in EAX. On the lead: the dot through dot3f either way round 325/324; the differences written
// k, j, i 261, with dot3f 325; distance3d tails 352/344/335; a forward pointer for the tail 332, for the whole body
// 376 (both callers then differ); the ratio stored ahead of the copy 260; the angle array declared at the top 259
// (same code); the matrix builder squares-first with vector squares and the array 347 (frame 0x5c), plus cross3f
// 345, scalar squares with the array and cross3f 343 (frame 0x58). A forced-ranking search of 24 single decisions
// on the lead gives 258 at best. A local copy of the transform with its three terms written i, j, k / i, k, j /
// k, j, i gives 259 each (the same code): the emitted sum order does not follow the written one. Body unchanged.
// M3 lane 4 r287 (fast screen with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH; control 325). Retail
// loads each axis component and squares it in place (`mulss xmm0, xmm0`) and keeps the three squares in XMM0/XMM2/XMM7;
// ours squares copies and spills two. Forms: the builder's squares read into their locals and then squared in place
// (`ii *= ii`) 345 (1466 B); the complement declared right after the cosine 336; the difference vector built by an
// aggregate initialiser 325 (same code); the builder's parameters as (axis, angle, matrix) 325 (same code); the second
// axis through the plain cross3f 326 (1468 B). The allocator ranks the first-rotation block's XMM candidates in one
// long list (no single tie to flip). Body unchanged.
// M3 lane GB r50 (27 fast trials across 2 batches with 0x1726d0/0x170fd0/0x3ea30/0x24590/0x1c3770, all MATCH, no
// caveat; control 325 at 1464/1464 B, frame 0x50, aligned 322; body unchanged). Float math entries `sinf`/`cosf` on
// HEAD 324 (1446 B); all `atan2f`/`tanf`/`atanf`/`sinf`/`cosf` 347; `cross_product_170c00` 326; capturing
// `function_2477b1`'s returned forward pointer for the tail 342 (351 on s,c-first, 343 with k,j,i diff); 0x3c650-style
// builder (`sinf`/`cosf`, `vector3f squares`, inline `1-c`, no `t`/`tk`) 334 (346 with `cross3f`/`cross_product_170c00`,
// 349 with `sin`/`cos`, 340 squares-first). On s,c-first with `sinf`/`cosf` and `cross3f` (held leads, not kept: frame
// or match-only forms): scalar squares 289 at exact 1464/1464 B and 359/359 insns (aligned 219, frame 0x4c; `(t*j)*i`
// 290, no `t` 356, no `tk` 350, double `half` 384, all `atanf`/`tanf` 332); `vector3f squares` 292 (1466 B, frame 0x54,
// masked 180; swapped decls / renamed / top decls 292 each, `sine_axis` first 348, `(t*j)*i` 291, `cross3f_staged` 293);
// `vector3f squares` + `sinf`/`cosf` + `real angles[2]` + `cross3f` 274 at exact 1464/1464 B, frame 0x50, 359/359 insns
// (aligned 216, first diff +0x2a; `(t*j)*i` 276).
// M3 lane 14 r185 (reduced-image screens with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH; control 325, aligned 311,
// masked 232). On this body: the tail's dot and differences through a forward pointer declared before the dot 342 (1469
// B); one forward pointer for the copy, the four transforms, the cross and the tail 366 (1479 B); the differences
// assigned k, j, i 325 (same code). LEAD (held as a patch; a declaration moved, so match-only): the builder's sine and
// cosine declared ahead of the squares, the helper's order as first written and the matched 0x1544e0 builder's, 286
// (plain-confirmed; 1478 B, frame 0x4c, first +0x2, aligned 272, masked 167): the first rotation is then retail's
// instruction for instruction but for stack offsets and three schedule swaps (squares in XMM0/XMM2/XMM7, unity in XMM5
// through the closing divide). Left on it: one 4-byte cell (retail keeps the difference vector in a 12-byte cell at +0x8
// shared with the stored second angle and the second rotation's sine products), each transform's sum order, the second
// rotation's spills (ours two squares, retail the sine products) and the tail's forward reads (retail through the
// transform's output pointer). On the lead: the second axis through cross3f 289, through the file's cross product helper
// 289 (aligned 274); the closing dot through dot3f 336 (1479 B); the tail forward pointer 359 (aligned 286); the
// deviation as distance3d from the scaled original to the forward 344 (1468 B). Body unchanged.
// M3 lane 4 r294 (reduced-image screens with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH; control 325).
// The four transforms' sum and load order is a symbol-count state, not canonical: 1 to 32 dead initialised longs
// (diagnostic; at the top or just before the second axis they give the same states) give each transform another row
// order per count: retail's second transform at 2, its fourth at 21 and 22, the control's state again at 24 and 32,
// never all four at once (best 318 at 27). On the held 259 lead the best is 253 at 25 (masked aligned 199 at 24).
// Forms: the closing dot written i, j, k or with the original first 325 (same code); the clamp as `dot < limit` 344
// (1469 B); the limit as a literal 344 (1471 B); the half angle written at both uses 343 (1481 B). Body unchanged.
// M3 lane 2 r184 (H2M_FAST with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH; control 325). Builder
// statement order: the complement `t` formed right after the sine-axis vector 343 (1445 B); both k products formed
// before the up-row stores 342 (1467 B); the up.k diagonal ahead of the k products 363 (1449 B). The clamp's `limit`
// declared at the top 325 and the three squares as `real const` 325 (same code each). A forced-ranking search of three
// single decisions on main's body gives 325/326 (one long ranking, as listed above). Body unchanged.
// M3 lane GC r2 (20 fast trials on the 287 rotation_from_axis_sine_cosine baseline with 0x1726d0, 0x170fd0, 0x3ea30,
// 0x24590 and 0x1c3770 all MATCH, no caveat; control 287 at 1480/1464 B, frame 0x4c, al 164, mk 95): KEPT 287 -> 278
// plain-confirmed (1476/1464 B, 360/359 insns, al 162, all 30 matched peers in file MATCH): cross3f(&view->forward,
// &view->up, &axis) in place of cross3f_staged (non-aliasing &axis; retail computes i, j, k). Also tried on 287/278:
// cross_product_170c00 278 (same code); k,j,i diff stores 278 (al 161); inv*original 278 (same code); sinf/cosf 291
// (exact 1464 B, mk 92); real angles[2] 334 (fr 0x54); no limit local 338; vector3f_scale+sub 336; dot3f(&view->forward,
// &original) / swapped 332 each (1469 B, recovers retail's [eax+4]/[eax+8] forward reads); + vector3d_from_points3d +
// magnitude3d 344 (1464 B; without dot3f 346); + scale in-place/separate + distance3d 350/344 (cross3f_staged 362;
// recovers retail's interleaved store/fld/fmul via [eax] but in i,j,k order); vector3f squares inside
// rotation_from_axis_sine_cosine (0x22850 unchanged at 173) 308 (fr 0x54), + cross3f 287 (359/359 insns, fr 0x54, mk 94),
// + distance3d with/without dot3f 337/338 (fr 0x54). Left: frame 0x4c vs 0x50 (4 B cell for diff/2nd sine_axis), the four
// transform sum orders, and tail [eax+4]/[eax+8] forward reads.
// M3 lane GA r68 (18 fast trials on 278 with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x1c3770 all MATCH, no caveat; body
// unchanged): original initialized after ratio/vertical_field_of_view 275/275 (1477 B, mk 168, under bar), + sinf/cosf
// 290 (exact 1464 B, mk 164); vector3f_scale + distance3d without dot3f (in-place/swapped/separate) 337/345/338 (1469-1481 B,
// recovers interleaved subss [eax]/fld/fmul in i,j,k order, fr 0x4c); vector3f_scale + vector3d_from_points3d + magnitude3d
// without dot3f 346; k,j,i diff + inline sqrt 333, scalar dk/dj/di + inline sqrt 336; diff/axis declared at top 278/278
// (same code); separate matrix3x3 m1/m2 335; vector3f_rotate_into_axes 348 (+ dot3f/distance3d 357); forward pointer 370
// (+ k,j,i sqrt 367), forward+up pointers 378, chained cross3f(function_2477b1...) 364. All 18 keep fr 0x4c (diff still
// packs onto original once original's components enter XMM for dot).
// M3 lane 13 r196 (fast with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x1c3770 all MATCH; control 278; body unchanged):
// the two angles as one point2f pair 333 (1481 B, fr 0x54); + original copied after the field-of-view lines 330; + the
// difference vector in its own block 333 (same code); that block alone 278 (same code); angle_b computed just before
// the cross product 345 (1448 B); the shared rotation helper's squares as one vector3f (0x22850 unchanged at 173) 287
// (fr 0x54); that + the point2f pair 283 (1465 B, fr 0x50 = retail's, first diff +0x2a). Frame reading: retail's
// 12-byte cell at +8 is founded by an 8-byte object whose second word is the second angle (+0xc) and shared with the
// second rotation's sine-axis vector and the difference; the second rotation's squares j/k sit at +0x24/+0x28 inside
// the copies' cell, so they are a vector's fields. Left on the 283 form: the first rotation's XMM4/XMM6 choice for the
// sine products and the transforms' sum orders.
// M3 lane 12 r232 (fast with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH; control 278): the second
// rotation (cross axis, builder and both transforms) in its own block 278, the matrix declared at the first builder
// call 278, the difference vector under a name that sorts after the original copy 278, the deviation as the square
// root of length_sq3f 278 (all the same code); both angles through `atan2((double)(tan(half) * scale), 1.0)` as the
// field-of-view line 323 (1494 B). Body unchanged.
// M3 lane GC r11 (43 fast trials across 3 batches + plain full-LTCG confirmation over 0x171d90, 0x22850, 0x1726d0,
// 0x170fd0, 0x3ea30, 0x24590, 0x1c3770, 0x185be0, 0x1c4590, 0x24cf66; all 7 matched peers/flippers MATCH, 0x22850
// unchanged at 177; control 278 at 1476/1464 B, fr=0x4c, +0x2): KEPT 278 -> 199 (-79 pts, 1468/1464 B, exact fr=0x50,
// +0x2a, al=135, mk=76): vector3f squares in shared rotation_from_axis_sine_cosine (include/vector_products.h) +
// point2f angles + sinf/cosf on both rotations (matches 170 of the first 174 insns verbatim). Ablations & other trials
// on vector3f squares + point2f angles (283 at 1465 B, fr=0x50, +0x2a, al=188, mk=94): original at top/mid/late
// 283/284/284, dot3f + vector3f_scale + distance3d 315/314 (exact 1464 B; without dot3f 322; scaled copy 320;
// vector3d_from_points3d + magnitude3d 312), fwd return ptr + kji diff / distance3d 333/319, cross3f_staged 305,
// vector3f_rotate_into_axes 324. On the kept 199 form: original mid/late 200 (al=133, mk=74), tanf+atanf 315 (1464 B),
// atanf only 319 (1464 B), dot3f + scale + distance3d 346 (without dot3f 344; vector3d_from_points3d 335), dot3f only
// 302/302 (1464 B), scale + magnitude3d 307, kji diff 201, standard a*b cross3f diag 199 (same code; + distance3d 346),
// cross3f_staged 205 (al=134), fwd return ptr 289, ternary dot clamp 275, chained cross3f(function_2477b1) 309/367,
// sinf/cosf 1st-only/2nd-only/sin-only/cos-only 294/318/339/339; rotation builder diags: (t*axis->j)*axis->i 208,
// sine_axis first 341 (1464 B), jki squares 344 (1464 B), scalar squares 334 (fr=0x54).
// M3 lane 7 r275 (H2M_FAST with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH each run; control 199):
// the ratio stored after the vertical field of view 199; a forward pointer local for the closing dot and difference
// 288 (1475 B); the second angle's sine and cosine named ahead of the cross product 280 (1464 B); the second rotation's
// up transform ahead of the forward one 196 (retail transforms forward first); the second axis in its own block 199.
// Reading: the second cross product takes the up transform's just-stored k from XMM0 where retail reloads it from
// memory, which re-colours the whole second rotation (retail's cross components XMM0/XMM1/XMM2, ours XMM2/XMM0/XMM1).
// M3 lane GA r79 (23 untried fast trials across 3 batches checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x1c3770 and
// 0x22850, all MATCH unless noted, 0x22850 unchanged at 177; control 199 at 1468/1464 B, fr=0x50, +0x2a; body and header
// unchanged): on 199 base: vector3f *forward at top (all 6 sites) 371 (1481 B, recovers [eax+4]/[eax+8] in dot and diff
// but shifts 1.0f to xmm4; + dot3f 367, + kji diff 371); + up ptr at top / late 375/379 (up ptr alone 350; all 3 break
// 0x1726d0 and 0x170fd0); vector3f_scale + vector3d_from_points3d without dot3f (into diff / original) 332/332 (1467 B,
// recovers retail [eax]-first cross3f operand order and [eax+4]/[eax+8] in diff, shifts 1.0f to xmm4); scaled point3f +
// vector3d_from_points3d (no &original) 292 (1474 B, fr=0x50); cross_product_170c00 199 (same code); shared
// rotation_from_axis_sine_cosine renames (z_squares/a_sine_axis, a_squares/z_sine_axis) and sine_axis decl before squares
// 199 each (same code). Local axis-angle builder (sinf/cosf inside helper): static inline squares-first stays out of line
// 760-778 (1048 B); __forceinline squares-first 336 (1443 B, fr=0x5c; no-t 333 at 1464 B; sin/cos 364); static inline
// sc-first 284 (1464 B, fr=0x50, +0x2a; no-t 356 at fr=0x5c). Body unchanged.
// M3 lane 1 r217 (fast screen with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH each run, 0x22850 177;
// control 199, aligned 176, masked 141). Reading: the allocator ranks the second axis's components j 840 (12 refs),
// k 770 (11), i 700 (10) in that block, so they colour j, k, i into XMM0 to XMM2 where retail has i, j, k; a
// forced-ranking search of 92 single decisions gives 190 at best (i ranked above j), so no one tie explains the second
// rotation. Forms on the 199 body: the second axis, the difference vector or the angle pair declared at the top, the
// matrix declared at the first builder call 199 each (same code); the second angle's sine and cosine named just before
// the second builder call 280 (1464 B). Body unchanged.
// M3 lane GC r17 (12 untried fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x1c3770 all MATCH unless noted
// and 0x22850 checked every run; control 199 at 1468/1464 B, +0x2a, al=176, mk=141; body and header unchanged):
// retail-order inline cross3f 365 (breaks 0x1726d0/0x170fd0); kji/ijk diff + inline `sqrt(k*k+j*j+i*i)` 303/303
// (`1466 B`, `mk=102/104`); `vector3f_scale` + `distance3d(&view->forward, &original)` 293 (`359/359` insns, `mk=98`;
// swapped args 312; scaled copy 345; + `dot3f(&original, &view->forward)` 330, `mk=92`); `vector3f_rotate_into_axes`
// on 199 base 361 (`1445 B`); separate `matrix3x3 m1, m2` 212 (`al=155, mk=78`); `rotated_up` return pointer passed
// to `cross3f` 246 (`1464 B`, `mk=86`); shared `rotation_from_axis_sine_cosine` with early `real t = 1.0f - cosine`
// + `t * (axis->i * axis->j)` 196 (`1474 B`, `al=145, mk=78`, -3 under keep bar; `0x22850` `177 -> 157`, NOT kept);
// `squares` j,k,i order 337 (`0x22850` `189`). Body unchanged.
// M3 lane 3 r362 (fast screen with 0x1726d0, 0x170fd0 MATCH and 0x22850 177 each run; control 199). Retail's tail
// reads all three forward components through one register (`[eax]`, `[eax+4]`, `[eax+8]`) and computes the difference
// k, j, i; ours reads j and k through the view and i through the forward address. Forms: the dot through dot3f with
// the forward first 302 (1464 B), with the original first 302; a forward pointer for the dot and the difference 288
// (1475 B); the original scaled in place through vector3f_scale and the difference through vector3d_from_points3d 345
// (1475 B); the difference written k, j, i 201. Each moves the register choice of the whole body. Body unchanged.
// M3 lane GC r19 (12 compiled untried fast trials across 2 batches checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590,
// 0x1c3770 all MATCH and 0x22850; control 199 at 1468/1464 B, fr=0x50, +0x2a, al=139, mk=76; body and header
// unchanged): by-value `point3f scaled` (no `&original`) + `vector3d_from_points3d`+`magnitude3d` 292 (`mk=91`), +
// `distance3d` (fwd/rev) 306/325 (`mk=89/93`); `basis_dot_xzy(&view->forward, &original)` 302 (`1464 B`, `mk=83`);
// `k,j,i` diff with `inv * original.i` 201 (`al=142, mk=76`); drop `limit` local 330; `dot <= limit` 303; `double
// tan_half` 328; 2nd-rotation `fwd` return pointer + `k,j,i` `inv*original.i` 290; both 1st-rotation return pointers
// passed to `cross3f` 289 (`1455 B`); shared `rotation_from_axis_sine_cosine` with early `tk = t * axis->k` 342
// (`1464 B`, `0x22850` 177), + early `t` and `t * (axis->i * axis->j)` 365 (`0x22850` 157). Body and header unchanged.
// M3 lane GA r87 (19 compiled untried fast trials across 2 batches checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590,
// 0x1c3770 all MATCH and 0x22850=177 unless noted; control 199 at 1468/1464 B, fr=0x50, +0x2a, ins=359/359, al=135,
// mk=76; body and header unchanged): on 199: `real angles[2]` 275 (`1465 B, mk=93`), no `half` local 326 (`1464 B`),
// `real tan_half` 326 (`1464 B`), separated `original = view->forward` 199 (same code), `dot3f(&view->forward, &original)`
// + `k,j,i` diff 302 (`1464 B, mk=92`), `sqrt(length_sq3f(&diff))` 199 (same code), block-scoped `matrix3x3 m` per
// rotation 212 (`1475 B, al=149, mk=78`), `view->ratio` after `angles` 199 (same code), `vector3f_add_scaled(&view->forward,
// &original, 0.0f - inv, &diff)` 290 (+ `dot3f` 341, `point_offset_along_vector` + `dot3f` 341), `dot3f` + by-value
// `point3f scaled` + `vector3d_from_points3d` + `magnitude3d` 321, `sinf`/`cosf` locals both rotations 280 (`1464 B`),
// inline `/ dot` without `inv` local 330 (+ `dot3f` + `k,j,i` diff 332). Shared `rotation_from_axis_sine_cosine`
// (include/vector_products.h): `squares + (1-squares)*cosine` 199 (same code, `0x22850` 177), `(axis->i*axis->j)*t` 210
// (`0x22850` 177), no shared `tk` 348 (`0x22850` 193), early `real t = 1.0f - cosine` before `forward.i` 186 (`0x22850`
// 158, NOT kept: contradicts both retail bodies and worsens `ins=360/359`, `al=144`, `mk=93` via accidental block shift).
// M3 lane 16 r245 (reduced-image screen with 0x1726d0 and 0x170fd0, MATCH each run; control 199): the dot's floor as a
// conditional expression 303 (1466 B); the matrix declared ahead of the forward copy 199; the difference as the
// original scaled through vector3f_scale less the forward in place 307 (1466 B, +0x1c); the half angle in a block of
// its own around the two angles 199; the second axis in a block with only the cross and the builder (transforms
// outside) 199 (the 199s the same code). Body unchanged.
// M3 lane 13 r209 (reduced-image screen with 0x1726d0 and 0x170fd0, MATCH each run; control 199). Re-measured the up
// transform's returned pointer passed to the cross 246 (1464 B: the forwarded register moves to the transform's last
// add, XMM1, so the cross still reads one component from a register). Forms: the original `vector3f const` 199; the
// closing dot written i, j, k 199 (both the same code); the two angles as named reals in place of the pair 287 (1465 B);
// the half angle `real const` 199; a const pointer to the second axis for the builder 287 (1474 B). Body unchanged.
// M3 lane GC r27 (16 compiled untried fast trials across 2 batches with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770
// MATCH unless noted, and 0x22850=177; control 199 at 1468/1464 B, +0x2a, fr=0x50, ins=359/359, al=176, mk=139; body
// unchanged). Full-function `vector3f *forward = &view->forward` 371 (`352/359`, puts `squares` ahead of `fstp [esp+8]`
// and `sine_axis` at `+0xc/+0x10`); both `forward` and `up` pointers 375 (+ `k,j,i` diff 375, + retail `a*b` cross 374,
// + `cross3f_staged` 375, all moving `view` from `esi` to `eax` and breaking 0x1726d0/0x170fd0); `sinf(angles.y)` before
// `cross3f` 219 (+ full `forward` ptr 371); scoped `forward` ptr after 1st rotation + `k,j,i` diff 324 (`359/359`);
// 2nd-rotation `function_2477b1` return ptr with `i,j,k` diff 288 (`359/359`); 2-site `inline` rotation helpers stay out
// of line (`1414`/`1406`) and `__forceinline` 2-site helpers (own `m`, shared `m`, `sin`/`cos` args, + `a*b` cross) score
// `364`/`369`/`365`/`372` (`352..354/359`, breaking 0x1726d0/0x170fd0 via `view` in `eax`). Diagnostic volatile `up.k`
// reload 337 (breaks 0x1726d0/0x170fd0, but confirms blocking `up.k` forwarding snaps `cross3f` outputs to retail's
// `xmm0/xmm1/xmm2`). Body unchanged.
// M3 lane GA r95 (12 compiled untried fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770 all MATCH
// and 0x22850=177 throughout; control 199 at 1468/1464 B, fr=0x50, +0x2a; body and header unchanged): union `n[0..2]`
// in `cross3f` 199, union `out->n[0..2]` in `function_2477b1` 199, plain `static inline` `function_2477b1` 199,
// `0x143070`-order `function_2477b1` 199, `__forceinline` `cross3f` 199, `__forceinline` `rotation_from_axis_sine_cosine`
// 199 (all six same code, still forwarding `up.k`); `vector * matrix` `function_2477b1` (`out == vector`) 201 (`1468 B`);
// by-value `cross(a, b, &axis)` 402 (`1538 B, fr=0x5c`); return-by-value `axis = cross(&fwd, &up)` 414 (`1522 B,
// fr=0x5c`, stops `up.k` forwarding via hidden return copy while keeping `view` in `esi`); shared `rotation_from_axis_sine_cosine`
// with `tk` moved right after `tij` 342 (`1464/1464 B`, `0x22850=177`, forwards `up.k` in `xmm1` into both products);
// inline tail helper taking `(&view->forward, &original)` 320 (`1472 B`); `2.0 * atan2(...)` + `double half` 374 (`1498 B`).
// Body unchanged.
// M3 lane GA r97 (10 compiled untried fast trials checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x1c3770 all MATCH
// unless noted and 0x22850=177 unless noted; control 199 at 1468/1464 B, +0x2a; body and header unchanged): `real fov`
// 2-use local 375 (`1484 B`), `vertical_field_of_view` before `ratio` 199 (same code), direct in-body retail-order
// cross 365 (`1478 B`, breaks 0x1726d0/0x170fd0), `__forceinline` retail-order and `a*b`-order cross helpers both
// tie 199 (same code, still forwarding `up.k`), tail-only `fwd` ptr + `k,j,i` `inv*original.i` diff 290 (`1475 B`),
// `vector3f scaled` + `vector3f_scale` + `vector3d_from_points3d` with `j,k,i` dot 326 (`1468 B`), `__forceinline`
// `dot3f_jki(&view->forward, &original)` + `k,j,i` diff 302 (`1464/1464 B`, matches all 16 `dot`/`clamp`/`divss`
// insns and `[eax]/[eax+4]/[eax+8]` verbatim while shifting 2nd rotation via `&original`); shared
// `rotation_from_axis_sine_cosine` with `ai/aj/ak` locals 384 (`0x22850` 209), with `t` before `sine_axis` 331
// (`0x22850` 148). Body and header unchanged.
// M3 lane GA r100 (17 compiled untried fast trials across 2 batches checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590,
// 0x1c3770 [and 0x16ebf0 in batch 1] all MATCH unless noted, and 0x22850=177 unless noted; control 199 at 1468/1464 B,
// fr=0x50, +0x2a; body and header unchanged): shared `rotation_from_axis_sine_cosine` in `0x1546f0`/`0x17fd20`
// no-locals form (`(1-c)*j*i`, `(1-c)*k*i`, `(1-c)*k*j`) 356 (`1481 B`; same 356 with `i*j`/`i*k`/`j*k`, with `k,j,i`
// diff, or with retail-order `cross3f`; + `dot3f`/`vector3f_scale`/`distance3d` 318 at `1464/1464 B`); keeping `real t`
// only (`t*j*i`, `t*k*i`, `t*k*j`) 331 (`1464/1464 B, fr=0x5c`, matches 2nd-rotation `squares.j/k` and `sine_axis.i/j`
// slots and lowers `0x22850` `177 -> 159` at `987/987 B`, still forwarding `up.k`/`up.j`); `cross3f` returning
// `vector3f *` chained into `rotation_from_axis_sine_cosine` 199 (`1468 B`, flips `cross3f` loads to retail's `[eax]`-
// first operand order while still forwarding `up.k`); `rotation_from_axis_sine_cosine` returning `matrix3x3 *` chained
// into `function_2477b1` 199 (same code); `i,j,k`-staged `cross3f` 205 (`1472 B`); temp-struct copy `cross3f` 401
// (`1531 B, fr=0x5c`, breaks `0x16ebf0`; + no-locals rot 416). Body-only batch: 2-use `vfov` local 269 (`1477 B`),
// `double half` 374 (`1498 B`), local rot with `(axis->j*t)*axis->i` + `tk = axis->k*t` 208 (`1469 B`), parenthesized
// `((k+j)+i)`/`((i+k)+j)`/`((i+j)+k)` transform 222 (`1481 B`), `scaled = original` + `vector3f_scale` + inline `k,j,i`
// diff 386 (`1491 B`, breaks `0x1726d0`/`0x170fd0`), ternary dot clamp + `k,j,i` diff 332 (`1468 B`). Body and header
// unchanged.
// M3 lane 15 r208 (reduced-image screen with 0x1726d0 and 0x170fd0, MATCH each run; control 199, 0x22850 177): the
// second axis declared at the top 199; the original copied just before the angles 200 (1469 B); the first rotation's
// transforms up then forward 372 (1484 B, +0x4, also moves 0x1726d0/0x170fd0); the second rotation's transforms up
// then forward 196 (both orders 372; not kept: the inlined transforms then run against retail's order and the three
// points are positional); the reciprocal and the difference declared at the top 199; the floor written as a literal
// without the limit local 330. Body unchanged.
// M3 lane GA r104 (14 compiled untried fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770 all MATCH
// and 0x22850 unchanged at 177 throughout; control 199 at 1468/1464 B, fr=0x50, +0x2a, ins=359/359; body and header
// unchanged): local `rotation_from_axis_sine_cosine` layout/factorization screens: `sine * axis->*` 199 (same code);
// diagonals-first (`f.i, l.j, u.k` ahead of off-diagonals) 271 (`1451 B`); row-major (`forward`, `left`, `up`) 325
// (`1465 B`); retail Rot-2 op order (`(t*j)*i`, `f.k` before `u.i`, `l.k` before `u.j`) 269 (`1465 B`); `squares`
// `j,k,i` + early `tk` + Rot-2 op order 346 (`1474 B`); `ti = t * axis->i` factor 371 (`fr=0x5c`); `tj = t * axis->j`
// factor 368 (`fr=0x5c`); `real squares[3], sine_axis[3]` arrays 333 (`1472 B`); `vector3f_scale` for both `sine_axis`
// and `t_axis` 308 (`1464 B, fr=0x5c`), for `sine_axis` alone 352 (`1454 B`). Transform `k+j+i` single-expression copy
// 199 (same code). Existing-helper tail forms: `vector3f_scale(&original, inv, &diff)` + `diff -= view->forward` 307
// (`1466 B, +0x1c`); `vector3f_negate_ab(&view->forward, &diff)` + `vector3f_add_scaled(&diff, &original, inv, &diff)`
// 318 (`1485 B`, recovers `[eax]/[eax+4]/[eax+8]` in diff while `&original` shifts `1.0f` to `xmm4`), + `dot3f` 358
// (`1483 B`). Body unchanged.
// M3 lane GA r108 (12 compiled untried fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770 all MATCH
// and 0x22850 unchanged at 177 throughout; control 199 at 1468/1464 B, fr 0x50, +0x2a, ins 359/359; body unchanged):
// unstaged `k,j,i` / `k,i,j` / `j,k,i` direct cross helpers 199/199/197 (1469 B, 359/359 insns; all three eliminate
// `up.k` `xmm0` forwarding cleanly with 0 peer diffs, yet `axis.j/k/i` still color to `xmm0/xmm1/xmm2` by allocator
// weight, showing `up.k` forwarding is not what decides the second rotation's register order); reference-taking cross
// 199, `half_fov` local 199, `memcpy` `original` 199, and anonymous `forward`/`up` sub-struct in `s_view_setup` 199
// (all four same code); `tanf` only (keeping `atan`/`atan2`) 319 (1464 B, 358/359 insns); inline `real_max` dot clamp
// 275 (1465 B); 2nd-rotation `fwd` return ptr + `k,j,i` `original.c * inv` diff 290 (1475 B, same 290 with
// `particle_cross_product3d`-order cross); staged-local `function_2477b1` copy 369 (1534 B). Body unchanged.
// M3 lane 15 r209 (reduced-image screens with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH each run, and
// 0x22850 at 177; control 199 at 1468 B, aligned 176). Symbol count on today's body (diagnostic, 1 to 32 unused
// initialised locals at the top): 206, 282, 274 (1464 B), 319, 313, 310 (1464 B), 221, 200, 228, 281, 280, 323, 317,
// 313, 210, 213, 234, 280, 277, 332, 330, 275, 275, 199, 206, 280, 274 (1464 B), 319, 330, 275, 275, 199: the body
// already sits on its best count (24 and 32 give the same code back), so the transforms' sum orders are not reachable
// by the count alone on this form. Forms: the second angle's sine and cosine named ahead of the second builder call
// 280 (1464 B, retail's length; re-measured); the first angle's named 205 (1468 B); both pairs named 280 (1464 B);
// only the second sine named 219; only the second cosine named 222. Body unchanged.
// M3 lane GA r114 (14 compiled untried fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770 all
// MATCH unless noted and 0x22850 unchanged at 177 throughout, 0 caveats; control 199 at 1468/1464 B, +0x2a,
// fr=0x50, ins=359/359; body unchanged): commuted `view->scale_* * tan(half)`, `2.0 * atan2(...)`, `0.5f * ...`,
// `k,j,i` dot, `original`-first dot, and `inv * original.*` on `i,j,k` diff all tie 199 (same code); tail-only
// `vector3f const &fwd = view->forward` and `vector3f const &fwd = *function_2477b1(...)` (keeping `i,j,k` diff)
// 288 each (1475 B); `dot < limit` 303 (1466 B); `vector3f const *z_axis = g_4687b0` 332 (1464 B); tail `fi/fj/fk`
// locals 348 (1474 B); explicit `(double)` `atan` args 369 (1493 B); field-wise `original` copy 376 and local
// `fwd`/`up` rotation copies 488 (`fr=0x68`, both break `0x1726d0`/`0x170fd0`). Body unchanged at 199.
// M3 lane GC r49 (26 compiled untried fast trials across 2 batches with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and
// 0x1c3770 all MATCH throughout and 0x22850 checked every run; control 199 at 1468/1464 B, +0x2a, fr=0x50,
// ins=359/359; body and header unchanged): shared `rotation_from_axis_sine_cosine` forms: `0x3c650`-style inline
// `1.0f - cosine` with `xy/xz/zy` locals (no `t`/`tk`) `i*j, i*k, k*j` 356 (`fr=0x5c, 0x22850=157` at `987/987 B`),
// `j*i, k*i, k*j` 256 (`1464/1464 B, fr=0x50, 359/359, 0x22850=177`) and local `i*j, k*i, k*j` 253 (`1464/1464 B,
// fr=0x50, 359/359`) both snap `axis.i/j/k` to retail's `xmm0/xmm1/xmm2`, `sine_axis.k` to `xmm6`, and Rot-1 `up`
// row `i` verbatim while spilling `forward.i` instead of `t`/`left.i` (+ `dot3f`/`kji` diff 343, + `dot3f`/scale/
// `distance3d` 328, + `vector3f_assign` 266, + `j,k,i` cross 273); no `t` with `tk = (1-c)*k` (`i*j`/`j*i`) 355/357
// (`1427 B, 0x22850=177`); `t` only (`i*j, k*i, k*j`) 331 (`1464 B, fr=0x5c, 0x22850=159` at `987 B`); `t` + `tk`
// without `tij/tki/tkj` (`i*j`/`j*i`/early `t`) 322/328/348 (`0x22850=177/177/158`); local `t` + `xy/xz/zy` no `tk`
// (`j*i`, normal/early `t`) 324/333 (+ `dot3f`/`kji` diff 343); param orders `(m,axis,cos,sin)` 216 (puts `fcos`
// before `fsin`), `(axis,sin,cos,m)` 282, `(axis,cos,sin,m)` 296 (all `0x22850=177`); aggregate-init `squares`/
// `sine_axis` 199 (same code). Body-only forms on 199: aggregate-init `angles` 199 and `!(limit < dot)` 199 (same
// code); existing `vector3f_assign(&diff, ...)` 274 (`1464/1464 B, 359/359`); `limit >= dot` 303; accumulated
// `dot +=` 303; by-value `original` `dot` helper + `kji` diff 379. Body and header unchanged at 199.
// M3 lane GB r115 (17 compiled untried fast trials across 2 batches checking 5 matched peers 0x1726d0, 0x170fd0,
// 0x3ea30, 0x24590 and 0x1c3770 all MATCH plus 0x22850, 0 caveats on 0x171d90; control 199 at 1468/1464 B, +0x2a,
// fr=0x50, 359/359 insns; body and header unchanged): body-only forms: `tanf` on vertical_field_of_view only 306 (1475 B),
// `tanf` on angle ratios only 305 (1475 B), negated `a*b +` cross helper 246 (1489 B), existing `dot3f` +
// `vector3f_assign` diff 332 (1464 B), `j,k,i` cross helper + `vector3f_assign` diff 275 (1465 B), existing
// `vector3f_scale` with the difference written in place 332 (1467 B), `j,k,i` cross helper + `(u,l,f)` transform order
// 197 (1469 B, al=182, mk=153, -2 under keep bar), `(u,l,f)` transform order alone 199 (1468 B), `j,k,i` cross
// helper + `k,j,i` diff 199 (1469 B). Shared `rotation_from_axis_sine_cosine` (vector_products.h) forms: `forward.k`/
// `left.k` written first 260 (1464 B, 0x22850=177), `forward.j`/`forward.k`/`left.k` first 266 (1469 B, 0x22850=178),
// dropping `tij` local 317 (1481 B, 0x22850=177), dropping `tki`/`tkj` locals 239 (1472 B, 0x22850=177), `t * (i * j)`
// or `t * (j * i)` 210 each (1470 B, 0x22850=177), early `t = 1 - cosine` + `t * (i * j)` + `forward.k`/`left.k` first
// 266 (1470 B, 0x22850=158), early `t = 1 - cosine` + `t * (i * j)` + `j,k,i` cross helper 194 (1475 B, -5 under keep
// bar and +11 B over retail, 0x22850=157). Body and header unchanged at 199.
// M3 lane GC r54 (16 compiled untried fast trials across 2 batches checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590,
// 0x1c3770 and 0x16ebf0 all MATCH plus 0x22850, 0 caveats; control 199 at 1468/1464 B, +0x2a, fr=0x50, 359/359
// insns; body and header unchanged): body-only forms: `point3f scaled` + existing `distance3d` without taking
// `&original` 306 (`1469 B, +0x1c, 358/359`, same 306 with `inv * original.*`, 310 with `k,j,i` fill, 309 with
// `original` after `ratio`, 307 with `j,k,i` cross, 334 with `vector3f_scale(&original, inv, &scaled)`) and
// `vector3d_from_points3d` + `magnitude3d` without `&original` 292 (`1474 B, +0x1c`, same 292 with `k,j,i` fill),
// showing any `&view->forward` pointer pass in the tail shifts `1.0f` off `xmm5`; `original` declared or assigned
// right after `view->ratio` 200 each (`1469 B, +0x2a`); `diff` in `k,j,i` order alone 201 (`1468 B, 359/359`);
// Rot-1 `(real)sin`/`(real)cos` 318 (`1464/1464 B`). Shared `rotation_from_axis_sine_cosine` (`vector_products.h`):
// `(t * axis->j) * axis->i` alone 208 (`1469 B, 0x22850=177`; + `distance3d` 311, `0x22850=177`; + `forward.k`/
// `left.k` first 269 at `1465 B, 0x22850=177`); `squares` in `j,k,i` order 337 (`1466 B, 0x22850=189`). Body and
// header unchanged at 199.
// M3 lane 7 r290 (fast with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH, and 0x22850 177 each run;
// control 199). Retail's tail reads forward.j and .k through the forward address formed at entry (`[eax + 4]`); ours
// through the view. Forms: the tail's dot and differences read through `(&view->forward)->` 199, the differences
// only 199, the dot only 199 (all three the same code: the front end folds the address back into a field access);
// the matrix declared after the angles 199, the difference vector declared at the top 199, the second axis declared
// at the top 199 (all the same code). Body unchanged.
// M3 lane 14 r216 (fast screen with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH unless named, and 0x22850 177
// each run; control 199 at 1468 B). The second rotation applied to up before forward 196 (1468 B; a statement order, under
// the bar); the first rotation so 372 (1484 B, first +0x4; 0x1726d0 1 and 0x170fd0 442), both rotations so 372; the cross
// product taking the two transforms' returned pointers as its operands 367 (1482 B; 0x1726d0 1, 0x170fd0 442); the
// ratio stored ahead of the original forward's copy 200 (1469 B). Body unchanged.
// M3 lane 14 r217 (fast screen with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH unless named, and 0x22850 177
// each run; control 199 at 1468 B). The floor limit `real const` 199; the original copied through vector3f_assign of
// the three forward components 393 (1503 B, first +0x4; 0x1726d0 1 and 0x170fd0 442); the second axis through
// cross3f_staged 205 (1472 B); the half angle as `/ 2.0f` 199; the deviation as the root of dot3f of the difference
// with itself 199 (the 199s the same code). Body unchanged.
// M3 lane 5 r313 (fast screen with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH each run, and 0x22850 177
// each run; control 199 at 1468 B, aligned 176, masked 141). The second axis as up cross forward with the sine negated
// 307 (1471 B, first +0x1c; the same matrix bit for bit); the first rotation's forward transformed from the original
// copy 295 (1474 B; removes the alias copy); both 348; the world axis copied into a local vector 419 (1519 B, first
// +0x2); the difference written as the negated forward plus the scaled original 199; the floor limit declared at the
// top 199 (both the same code). Body unchanged.
// M3 lane 1 r232 (fast screens; control 199 at 1468/1464 B, +0x2a): 76 register-masked rows differ, all scheduling or
// allocation (the ratio store's slot, the up-row sum grouping, up.k kept in XMM0 where retail reloads it, the second
// rotation's spill slots, the tail's read order); a forced-ranking search of 16 single decisions gives 196 at best, so
// no single allocator decision is the lever. Forms: the second rotation's sine and cosine named ahead of the cross
// product 280 (1464 B); the up vector's transform result kept as a pointer for the cross product and the second up
// transform 320 (1485 B); the tail dot read through a `vector3f const *` 288 (1475 B); `vector3f const original` 199;
// the difference vector brace-initialised 199 (both the same code). Body unchanged.
// M3 lane AO r14 (fast with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, all MATCH each run; 0x22850 now 124 in
// the control and in every trial; control 199 at 1468 B, +0x2a). The floor as `1.f / (dot > limit ? dot : limit)` 303
// (1466 B); the deviation as `sqrt` of the written-out squared sum 303 (1466 B); the differences divided by the dot (no
// reciprocal) 330; the second angle copied into a local for its sine and cosine 287 (1474 B); the original direction
// assigned in its own statement after the matrix declaration 199 (same code); the floor as a literal at both places
// (no local) 330; the deviation through length_sq3f 199 (same code); the half angle's tangent in a named double 328
// (1477 B). Body unchanged.
// M3 lane 15 r216 (fast screens with 0x1726d0, 0x170fd0 and 0x22850; control 199 at 1468 B, 0x22850 124). The second
// rotation's products differ because the cross product's j and k come out of the promoted axis vector with late symbol
// numbers (i keeps an early one), so they outrank the cosine complement and its k product: ours multiplies k by the
// complement and j by the k product in place (two extra references each, so j and k colour ahead of i), where retail
// keeps the complement as each product's destination and computes (complement * j) * i. Forms: the axis as three named
// reals with an aggregate-initialised vector 350 (1465 B; 0x1726d0 1 and 0x170fd0 442: the names number the components
// early but move the view pointer); the cross product written out into the axis fields (diagnostic) 365 (1478 B, the
// same two peers lost); the second rotation's sine and cosine through `(real)sin`/`(real)cos` 294 (1464 B); the axis
// zero-initialised at its declaration, or at the top, 315 each (1470 B). Body unchanged.
// M3 lane 2 r219 (fast screens with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH each run, and 0x22850 124;
// control 199 at 1468 B, aligned 176). Opening statement orders with the vertical field of view computed first: then
// the ratio, the original copy after both 200 (1469 B, aligned 165); then the original copy, then the ratio 200 (1469
// B, aligned 165); the ratio first, the vertical field of view, then the copy 200 (1469 B, aligned 165); the copy, the
// vertical field of view, then the ratio 199; the ratio after the half angle 199 (both the same code). The early ratio
// store stays ahead of the copy's loads; the aligned gain is the tail's forward reads (i through the forward address,
// j and k still through the view). With the differences written k, j, i on the two 200 forms 202 each (aligned 174).
// Body unchanged.
// M3 lane 2 r221 (fast screens with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH each run; control 199 at
// 1468 B). The second axis's cross product uses up.k from the register the up transform's last store wrote (one load
// fewer), where retail reloads it; its j and k components number late. Bare declarations moved to the top: the axis
// after the matrix 199; the axis first 199; the axis and the difference vector after the matrix 199; the axis between
// the copy and the matrix 199; the difference vector after the matrix 199 (all the same code: a local numbers at its
// first use, not at its declaration). Body unchanged.
// M3 lane 16 r263 (H2M_FAST with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH each run unless noted, and
// 0x22850 126 each run; control 199 at 1468/1464 B, first +0x2a, aligned 176). Retail's tail reads all three forward
// components through the address the last forward transform wrote (EAX); ours reads i there and j, k from the view.
// Forms: the differences written k, j, i 201 (the stores reorder, the reads stay); a forward pointer local used for
// the copy, the transforms, the cross product and the tail 371 (1481 B); that pointer for the tail only (dot and
// differences) 288 (1475 B); forward and up pointer locals everywhere 383 (1491 B; 0x1726d0 1 and 0x170fd0 442); the
// ratio computed into a local ahead of the copy and stored after it 206 (1471 B), the same with the vertical field of
// view stored between 206 (the ratio store stays ahead of the copy's loads in both). Body unchanged.
// M3 lane 5 r319 (H2M_FAST with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH each run, and 0x22850 124 each
// run; control 199 at 1468/1464 B, aligned 176, masked 141). Retail's tail reads all three forward components through
// the forward address; the second forward transform's returned pointer as a `vector3f const *` read by the dot and the
// differences 288 (1475 B); that with the differences written k, j, i 290 (1475 B); the returned pointer read by the dot
// only 288 (1475 B); the first forward transform's returned pointer as the cross product's first operand 218 (1467 B);
// both returned pointers 335 (1467 B). Body unchanged.
// F542: the +0x2a ratio store still splits the original copy. Using the view scales as the input to the
// angle point 377, separate input and output points 373, read with the original direction 367 (ratio at
// the right instruction but the frame grows to 0x58), with the half angle 375. Both projected slopes
// before atan 344, scales multiplied in place 363, paired half angles 303. Existing planar_scale on the
// input pair 396 in place, 406 with a separate output.
// An inline helper applying the two in-place transforms at both turns 281, the first transform pair and
// cross together 283. Building the moving-axis matrix from the view and angle 282, from the view and sine
// and cosine 284. Both 283 and 284 reach 1464 B with 358 instructions against 359, still forwarding up.k.
// With the whole second turn in its own helper 281 or 279.
// Both turns from a projected angle point 350. Project the two angles through an output pointer 353
// (with or without the field-of-view updates), return them by value 383 or 384. Measuring deviation
// from the two directions in a helper 327, both turns and deviation from a projected point 351.
// NOT kept: one-caller helpers, no gain. The second axis still needs i, j, k in xmm0, xmm1, xmm2.
// M3 lane 1 r240 (H2M_FAST with 0x1726d0, 0x170fd0, 0x3ea30 and 0x24590, MATCH unless noted, and 0x22850 124 each run;
// control 199 at 1468/1464 B, first +0x2a). Retail's second-axis cross product reads up.k from memory where ours reuses
// the register the up transform's last store wrote, and it computes i, j and k each in full. Forms: the second-turn up
// transform's returned pointer as the cross product's second operand only 246 (1464 B); the cross operands through
// `vector3f const &` locals for forward and up 283 (1464 B); a one-caller inline returning the axis by value 426 (1533 B,
// first +0x2); the cross product written out in retail's operand order (k as up.j * forward.i - forward.j * up.i) 365
// (1478 B, first +0x4; 0x1726d0 1 and 0x170fd0 442); the closing dot with the original's components first 199 (1468 B).
// Body unchanged.
// M3 lane 2 r226 (reduced-image screens with 0x1726d0, 0x170fd0, 0x3ea30 and 0x24590, MATCH each run, and 0x22850
// unchanged; control 199 at 1468/1464 B, +0x2a, aligned 139). The opening block's two swaps (the ratio store against
// the original copy's first store, the half-angle multiply against the fixed axis's second load) do not follow the
// statement order on this body: the ratio, the original copy and the vertical field of view in that order 200
// (1469 B); the ratio, the vertical field of view, then the copy 200; the copy after the half angle 200; the copy
// after the two angles 200; the vertical field of view, the ratio, then the copy 200; the vertical field of view,
// the copy, then the ratio 200 (all six the same opening rows as main, the ratio store still ahead of the copy's
// first store); the ratio assigned last, after the angles 199 (same code as main). Body unchanged.
// M3 lane 16 r267 (H2M_FAST with 0x1726d0, 0x170fd0 and 0x22850, the first two MATCH each run, 0x22850 124 unless
// named; control 199 at 1468/1464 B, +0x2a). Reading from the allocator's priority ledger: the second axis's three
// components rank j (12 refs) > k (11) > i (10), so they colour xmm0, xmm1, xmm2 as j, k, i, and the up.k reuse follows
// from i not taking xmm0. The extra refs come from the rotation helper's tail: `tk = t * k` is formed in k's register
// with t folded from its home, and `tkj` in j's register; retail reloads t into a register for tk, forms tki from a
// copy and tkj in tk's own register, which leaves i = j > k and, by creation order, retail's i, j, k. Retail also
// multiplies tij as t * j, then i. Forms in the shared helper: `axis->k * t`, `axis->j * tk` or both 199 (the same
// code: the operands are put in order by the compiler); tij as `(t * axis->j) * axis->i` 208 (1469 B, 0x22850 142;
// retail's arithmetic there, the colours unchanged); tki and tkj each from `t * axis->k` without the tk local
// (diagnostic) 333 (1436 B, 0x22850 142), with that tij 333; t computed ahead of the squares 329 (1466 B, first +0x2,
// 0x22850 149), with that tij 331; tij, tk, tki and tkj computed ahead of the matrix stores 351 (0x22850 218). Body
// unchanged.
// M3 lane GC r57 (15 compiled untried fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770 all MATCH
// unless noted, plus 0x22850 checked on every shared header trial; control 199 at 1468/1464 B, +0x2a, fr=0x50; body
// and header unchanged): shared `rotation_from_axis_sine_cosine` (`include/vector_products.h`, restored): dropping
// named `real t` while keeping `tk` forms `tk` in `t`'s register instead of folding `[esp+8]` into `axis.k`, but keeps
// `t` live in `xmm4` and spills `forward.i` to `[esp+0x30]` (and raises `0x22850` `126 -> 144`): `j*i`/`i*j`/`i*j`-
// first `tij` with `tki`/`tkj` 321/321/321 (`1472 B`), without `tki`/`tkj` 333 (`1464 B`), with retail Rot-2 store
// order 353 (`1483 B`), without `tij` 351 (`1456 B`); compound `tk = t; tk *= axis->k;` 339 (`1443 B`, `0x22850` 126)
// and compound `tij`/`tk`/`tki`/`tkj` 280 (`1466 B`, `0x22850` 144) still fold `[esp+8]` into `axis.k`; scalar
// `sine_axis` 335 (`1471 B, fr=0x58, 0x22850` 126). Body-only forms on 199: `atan2(..., 1.0)` for `angles.x`/`angles.y`
// 295 (`1473 B`), `fwd` pointer from copy through Rot-2 only 370 (`1481 B`, breaks 0x1726d0 1 and 0x170fd0 442), `up`
// pointer for `cross3f` and Rot-2 only 307 (`1466 B`), `fwd` pointer for `k,j,i` `diff` only 289 (`1474 B`), zero-
// initialised `m = { 0 }` 281 (`1471 B`), zero-initialised `diff = { 0, 0, 0 }` 199 (same code). Body unchanged at 199.
// F569: frame 0x50 agrees. At +0x2a the ratio store still splits the saved forward copy.
// In-place cross3f_staged from up/forward copies 367/381, transform results 367/378,
// vector3f_assign 368/311, transforming into the axis first 391/420. The up setter and both
// axis outputs lost both callers. In rotation_from_axis_sine_cosine, vector3f_assign for
// squares, sine vector or both 202/354/364. Symmetric terms in a vector as each pair is used
// 202, before all pairs 350, via vector3f_assign 342, all three vectors that way 353,
// aggregate 300. The last four raise 0x22850. The second cross still forwards up.k.
// Dot and difference via the n array, with individual differences or a loop going up/down:
// member 332/332/274, transform result 336/260/258, pointer to the member 336/262/259.
// Read the default angle, aspect, both divisors or horizontal angle and aspect before the
// copy 326/326/319/361. Divide the ratio in place 313. An inline for the vertical angle 326,
// updating both fields 199, also returning the half angle 199.
// M3 lane 3 r383 (H2M_FAST with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770, MATCH each run, and 0x22850 126 each
// run; control 199 at 1468/1464 B, aligned 176). The closing dot as dot3f(&view->forward, &original) 302 (1464 B, aligned
// 251: the tail then reads the forward components through EAX as retail, but the helper renumbers the first rotation);
// with the arguments swapped 302 (same code); either one with the differences written k, j, i 302 (aligned 253); the
// clamp's `limit` declared at the top, after the forward copy or ahead of the cross product 199 each (same code). Body
// unchanged.
// AC707. The ratio store still splits the forward copy at +0x2a. Using the first matrix's up row
// for the cross in place, cross3f / cross3f_staged 205/211. With separate matrices and the cross
// in the first one's up, left or forward row 211/222, 212/223, 210/204. Pairing the two k products
// in rotation_from_axis_sine_cosine at use / together / scaled in place / planar_scale to another
// point 204/305/323/350, beside the i-j product 364/365/395/376. Only 204 kept 0x22850 at 124.
// The two up.k reads can agree while the cross still ends in XMM2/0/1 instead of XMM0/1/2.
// Ratio / vertical / both outputs by pointer 217/361/368, memcpy 360/380/362, reference 344/337/324.
// Projection pair 324, half angle from the pair 309. With the ratio pointer, angle before / after
// the direction copy 370/371, tangent input only 282/281, angle and aspect 374/375, tangent / slope 342/301.
// Binding forward / up / both addresses from the first turn 364/361/363 or the cross 344/341/332.
// For dot / differences / both, binding the field address 333/338/330 or transform result 335/338/335.
// NOT kept: no gain. Both closing bindings recover the EAX reads but disturb the rotation.
// F575. The ratio store still splits the forward copy at +0x2a. The second cross
// reuses up.k and ends in XMM2/0/1. Project each angle from half angle, full angle,
// shared tangent or double precision full angle 319/340/339/312. Output pointer
// 310/336/368, in place 332. Both shared tangent forms lose both callers.
// In rotation_from_axis_sine_cosine, loops for squares, sine or both separately
// 374/352/330. Paired products square first,
// sine first or one input local 354/355/340, named components 335/354.
// Ungrouped tij with tk 324, with vector3f_scale 318. Staging tij alone from
// t*i or t*j 199/208. Only t*i ties. Starting with t*j raises 0x22850 to 142.
// real_point3d_set before or inside vector3d_from_points3d / distance3d
// 326/334 with the direct dot, 319/335 with dot3f. No gain.
// M3 lane 1 r243 (fast screens with 0x1726d0 and 0x170fd0, MATCH each run, and 0x22850 124 each run; control 199 at
// 1468/1464 B, +0x2a, aligned 176, masked 141). The second axis's components still rank j 840, k 770, i 700 in the
// float class. A forced-ranking search: i raised to the top 190, k above j 196, j below k 196, i lowered 205 to 244;
// 99 single decisions in all (ranks, register picks, cut points) give 190 at best, so no one decision reaches retail
// from this body. Symbol-count diagnostic on this base (1 to 8 dead initialised longs at the top, restored):
// 206/282/274/319/313/310/221/200 (3 and 6 give retail's 1464 B but more rows differ; 8 is the control's state again).
// Forms: the floor `real const` 199; the angle pair brace-initialised 199 (both the same code); the second angle
// computed ahead of the first 319 (1466 B); the vertical field of view in a named real stored to the view and halved
// 269 (1477 B, masked 123). Body unchanged.
// F577. The ratio store still splits the saved direction at +0x2a. The second cross ends in
// XMM2/0/1. In rotation_from_axis_sine_cosine, scale the complement in place by k 330, continue
// through j 318, copy before multiplying both branches 330, reuse the pair product 310.
// Separate forward and up arguments for the transforms / first / second / both turns 366/363/374/373.
// Include deviation with a local / saved original and pass the angle pair 374/371, two angles 374/368
// or two scales 380/374. NOT kept: one-caller helpers, both callers lost in all ten previews.
// Subtract forward with vector3f_add_scaled after vector3f_scale or vector3f_assign 284, aggregate
// projection 211, saved vector scaled in place 284, nested scale into either vector 284/284.
// Start from the negative forward via vector3f_scale 330, also via its return 330. The subtractions
// use EAX but unity moves to XMM4 and the dot still reads through ESI.
// M3 lane GD r72 (12 untried compiled fast trials with matched peers 0x1726d0, 0x170fd0, 0x3ea30 and 0x24590 MATCH
// throughout, plus 0x1c3770 MATCH on T01..T03 and 0x22850 checked on all shared-header trials, 0 caveats on 0x171d90;
// control 199 at 1468/1464 B, +0x2a, 359/359 insns; body and header unchanged): dropping `half` local (inlining
// `view->vertical_field_of_view * 0.5f` in both angles) 326 (`1464 B, +0x1c, 357/359`); `view->ratio` moved after
// first rotation 342 (`+0x9`), after second rotation 347 (`+0x9`), or at very end 347 (`+0x9`); `i,j,k` dot on 199
// base 199 (`al=185`); two-step `diff -= view->forward` 303 (`1466 B`); a file-local inline cross helper with retail's
// operand order 199 (same code); `!(limit < dot)` 199 (same code); in shared `rotation_from_axis_sine_cosine`
// (`include/vector_products.h`, restored): `cosine * (1.0f - squares.*)` 199 (`0x22850` 124), `squares.* + ...` 199
// (`0x22850` 124), `tk` declared right after `tij` 342 (`1464 B, 0x22850` 123), `real const one = 1.0f` 297 (`1482 B,
// 0x22850` 124). Body and header unchanged at 199.
// M3 lane GA r134 (11 untried compiled fast trials with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770 all MATCH
// throughout, plus 0x22850 checked on every shared-header trial, 0 caveats on 0x171d90; control 199 at 1468/1464 B,
// +0x2a, frame 0x50, 0x22850 126; body and header unchanged): body-only forms: row-i-only `(u+l)+f` transform copy
// 369 (1440 B), named scaled `i/j/k` locals before `diff` 329 (1467 B), tail `fwd` pointer for `i,j,k` `diff` only
// 287 (1474 B), and naming `sinf(angles.x)` alone 199 (same code). Shared `rotation_from_axis_sine_cosine`
// (`include/vector_products.h`, restored): passing `axis` by value 451 (1553 B, frame 0x64, `0x22850` 207) or by const
// reference 199 (same code, `0x22850` 126); moving `up.k` after `tkj` with `forward.j`/`forward.k`/`left.k` first 305
// (1476 B, `0x22850` 127) and with `j*t*i`/`k*t`/`j*tk` operand order 308 (1477 B, `0x22850` 145); `squares` in
// `k,j,i` order 346 (1482 B, `0x22850` 200); `sine_axis` in `k,j,i` order 217 (1477 B, frame 0x5c, `0x22850` 178);
// `one_minus_squares` vector 320 (1464 B, frame 0x68, `0x22850` 222). Body and header unchanged at 199.
// M3 lane 1 r244 (fast screen with 0x1726d0 and 0x170fd0, MATCH each run, and 0x22850 124 each run; control 199 at
// 1468/1464 B, +0x2a): the floor declared ahead of the closing dot 199; the angle pair declared beside the matrix 199;
// the difference vector declared ahead of the closing dot 199 (the three the same code); the first rotation's sine
// and cosine named ahead of the builder 205; that with the floor ahead of the dot 205. Body unchanged.
// M3 lane GB r137 (15 untried compiled fast trials across 2 batches checking 0x1726d0, 0x170fd0, 0x3ea30 and 0x24590
// all MATCH plus 0x1c3770 MATCH and 0x22850=126 on shared-header runs, 0 caveats on 0x171d90; control 199 at
// 1468/1464 B, +0x2a, fr=0x50, 359/359 insns; body and header unchanged): body-only forms: `vector2f angles` 199 (same
// code); `vector3f_rotate_into_axes` on Rot-2 only 227 (`1451 B, 356/359`) and on Rot-1 only 278 (`1464 B, 361/359`);
// literal `dot < 0.0001f` `if` or ternary (no `limit` local) 275 each (`1465 B, 359/359`); `1.f / (dot < limit ? limit
// : dot)` 303 (`1466 B`); branched `inv` without mutating `dot` 324 (`1441 B`); parenthesized `i + (j + k)` or
// `i + (k + j)` closing dot 303 each (`1466 B`); `vector3f_add_scaled(&view->forward, &original, -inv, &diff)` 290
// (`1471 B`); `atan(...)` in place of `atan2(..., 1.0)` 196 (`1464/1464 B, -3` under keep bar; drops retail's
// `fld qword ptr [0x45dcc0]` for `fld1`); non-aliasing Rot-2 `fwd` copy 382 (`1503 B, fr=0x5c`). Shared
// `rotation_from_axis_sine_cosine` (`include/vector_products.h`, restored): unparenthesized `axis->i * axis->j * t` or
// `axis->j * axis->i * t` 324 each (`1470 B, 0x22850=144`); moving `tkj = tk * axis->j` ahead of `matrix->up.k` alone
// 313 (`1464 B, 364/359, 0x22850=188`). Body and header unchanged at 199.
// M3 lane GA r139 (16 untried compiled fast trials + 1 repro across shared-header and single-file batches with
// 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and 0x1c3770 MATCH throughout and 0x22850 checked on header trials, 0 caveats
// on 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50, 359/359 insns; body and header unchanged): shared
// `rotation_from_axis_sine_cosine` (`include/vector_products.h`, restored): `0x1546f0`-style no-locals `i*j, k*i, k*j`
// 356 (`1481 B, 0x22850=144`); `real t` + `i*j, k*i, k*j` without `tk` 323 (`1445 B, 0x22850=126`). Single-file
// rotation-helper variants (restored): early `t` + `i*j, k*i, k*j` without `tk` 326 (`1464 B`); dropping `tki` alone
// 300; dropping `tkj` alone 312; `forward.k` before `up.i` alone 249 (`1464 B`); `left.k` before `up.j` alone 219
// (`1468 B`); no-`t` parenthesized axis pairs 353; `t * (k * i)`/`t * (k * j)` 345; `t` on `tij` with inline
// `1.0f - cosine` on `tki`/`tkj` 264 (`1456 B`); angle-taking forced-inline `xy/xz/zy` helper 253 (`1464 B, mk=128`,
// repro of `253` confirms `up.k` still forwards in `xmm0` while `t` stays in `xmm4` and spills `forward.i`). Body-only
// tail forms: `limit > dot` 303 (`1466 B`); `MAX(dot, limit)` 303 (`1466 B`); `k, j, i` `inv * original.*` diff 201
// (`1468 B`); in-place scalar `original.* *= inv` diff (`i, j, k` or `k, j, i`) 307 each (`1466 B`). Body unchanged
// at 199.
// M3 lane GC r79 (20 untried compiled real fast trials across 2 batches with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and
// 0x1c3770 MATCH unless noted, plus 0x22850 checked on every shared-header run, 0 caveats on 0x171d90; control 199 at
// 1468/1464 B, +0x2a, fr=0x50, 359/359 insns, al=187, mk=152; body and header unchanged): shared
// `rotation_from_axis_sine_cosine` (`include/vector_products.h`, restored): renaming `squares` ahead of `sine_axis`,
// `sine_axis` after `squares`, or both ahead of `diff` all tie 199 (`1468 B, 0x22850=126`, identical bytes, confirming
// the second-rotation slot swap comes from scalar spill interference under `j, k, i` axis coloring rather than
// alphabetical local names); `0x1544e0`-style scalar `ii, jj, kk` + `vector3f sine_axis` on the `199` base 334 (`1471
// B, fr=0x54, 0x22850=126`); `(t * axis->j) * axis->i` 208 (`1469 B, 0x22850=144`); unparenthesized `axis->j * t *
// axis->i` and `t * axis->i * axis->j` 324 each (`1470 B, 0x22850=144`, confirming parens prevent reassociation);
// two-step `tj = t * axis->j; tij = tj * axis->i;` 221 (`1480 B, 0x22850=144`); `vector3f t_axis` 351 (`1473 B,
// fr=0x5c, 0x22850=200`). Body-only forms: `original` component-wise copy 376 (`1493 B, +0x4`) and `vector3f_assign`
// 393 (`1503 B, +0x4`, both break `0x1726d0` 1 and `0x170fd0` 442 by moving `view` off `ESI`); `k, j, i` `original.*
// * inv - view->forward.*` 201 (`1468 B`); Rot-1 forward return pointer into `cross3f` 218 (`1467 B`); renaming `diff`
// and naming `horizontal_half` both tie 199 (same code); naming `sin_y`/`cos_y` after or before `cross3f` 280 (`1464
// B`, `sin_y` alone before `cross3f` 219); `cross3f_staged` on the `199` base 205 (`1472 B`); dividing directly by
// `dot` (`original.* / dot`) 330 (`1468 B`). Body and header unchanged at 199.
// F602. The ratio store still splits the saved direction at +0x2a. The second cross uses XMM2/0/1.
// g_45dbc0 for the reciprocal 325. Double dot, double reciprocal or scale_vector_by_double 383/360/345.
// vector3f_negate_ab and vector3f_add with an aggregate projection, separate or in-place vector3f_scale,
// nested scale or three distinct vectors 325/351/365/365/362. Only subtraction reads j and k via EAX.
// In rotation_from_axis_sine_cosine, widen t, tk, both, the three mixed products or all five
// 388/424/733/744/744. The last three lose both callers. Weight j,k or i,k by the cosine complement
// at use, with planar_scale to a separate vector or in place 341/352/343 or 327/352/361.
// All eleven raise 0x22850. Copy the final forward from the field or transform result 382/382,
// with dot3f 374/374. Start the residual with that direction 347, with dot3f and vector3f_scale 331.
// M3 lane GA r146 (23 untried compiled fast trials across 2 batches checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and
// 0x1c3770 MATCH every run plus 0x22850 on shared-header trials, 0 caveats on 0x171d90; control 199 at 1468/1464 B,
// +0x2a, fr=0x50, 359/359 insns, al=195, mk=129; body and header unchanged): in shared `rotation_from_axis_sine_cosine`
// (`include/vector_products.h`, restored): `axis->i * (t * axis->j)` 208 (`0x22850` 144), `axis->j * (t * axis->i)`
// 199 (`0x22850` 126), `t * (axis->i * axis->j)` 210 (`0x22850` 144), `axis->n[0..2]` 199 (`0x22850` 126),
// `forward.j` before `left.i` 201 (`1470 B, 0x22850` 126; + `axis->i/j * tk` 201, `0x22850` 126), and moving
// `real tk = t * axis->k` ahead of `matrix->left.j` with `forward.j` before `left.i` 191 (`1472 B, al=183, mk=98,
// 0x22850` 126; NOT kept: match-only statement order and +4 B away from retail). Single-file follow-ups on a file-local
// copy of `rotation_from_axis_sine_cosine`: moving `real tk = t * axis->k` ahead of `matrix->left.j` alone 179 (`1470 B,
// 360/359, al=173, mk=86`: fixes the second-rotation `squares`/`sine_axis` stack-slot swap while keeping the first
// rotation's `left.i`-first order; NOT kept: match-only declaration move and +2 B away from retail, held as a patch);
// adding `forward.k` before `up.i` 249 (`1464 B`), `left.k` before `up.j` 199 (`1470 B, mk=92`), all three store swaps
// 257 (`1471 B`), `tk` and `tki` before `left.j` 226, `tkj` before `up.k` 310 (`+ forward.j` first 307), and `k,j,i`
// diff on the 191 form 193. Body-only forms: two scalar angles instead of `point2f angles` 287 (`1465 B, fr=0x54`),
// double `tan((double)(...)) / view->aspect` 357 (`1494 B`), Rot-2 `(real)sin`/`(real)cos` 294 (`1464 B`),
// `vector3f_assign` for `diff` 274 (`1464 B`), a file-local inline deviation helper taking the saved forward vector by
// value 376 (`1495 B`), a file-local matrix-vector helper summing `up`, `left`, then `forward` 199 (same code), and one
// taking the matrix by const reference 282 (`1472 B`). Body and header unchanged at 199.
// M3 lane GA r148 (19 untried compiled fast trials across 2 batches checking 0x1726d0, 0x170fd0, 0x3ea30, 0x24590 and
// 0x1c3770 MATCH every run plus 0x22850 on all shared-header trials, 0 caveats on 0x171d90; control 199 at 1468/1464 B,
// +0x2a, fr=0x50, 359/359 insns; body and header unchanged): in shared `rotation_from_axis_sine_cosine`
// (`include/vector_products.h`, restored): `real tk = t * axis->k` before `matrix->left.j` alone 179 (`1470 B,
// 0x22850` 126, NOT kept: match-only declaration move + length away from retail, held as a patch); unparenthesized
// `t * axis->j * axis->i` 324 (`1470 B, 0x22850` 144); parenthesized `(t * axis->k) * axis->i`/`j` without `tk` 323
// (`1445 B, 0x22850` 126) and with `(t * axis->j) * axis->i` 324 (`1446 B, 0x22850` 144); direct parenthesized
// `(t * k) * i/j` without `tij/tk/tki/tkj` 343 (`1455 B, 0x22850` 144) and `((1.0f - cosine) * ...)` 367 (`1489 B,
// 0x22850` 144); `(axis->i * t) * axis->j` and `squares + (1.0f - squares) * cosine` diagonals tie 199 (`1468 B,
// 0x22850` 126). Single-file trials: a file-local cross-return helper chained into the early-`tk` rotation helper and
// early-`tk` with `k,j,i` diff (`inv * original.i`) both tie 179 (`1470 B`); `vector3f &forward = view->forward` from
// the top 371 (`1481 B, +0x6`); file-local `+=` matrix-vector helpers summing `up/left/fwd` 333 (`1438 B`) and
// `fwd/left/up` 329 (`1474 B`); `squares` `j,k,i` 337 (`1466 B`) and `k,j,i` 346 (`1482 B`); inline `(1.0f - cosine)`
// with `tk` 355 (`1427 B`); a file-local force-inline angle wrapper calling `rotation_from_axis_sine_cosine` 323
// (`1470 B, +0x21`); swapped off-diagonal `+` operands and `vector3f const &axis` tie 199 (`1468 B`). Body and header
// unchanged at 199.
// M3 lane GA r150 (17 valid compiled untried fast trials checking 13 matched peers 0x1726d0, 0x170fd0, 0x3ea30,
// 0x24590, 0x1c3770, 0x1701f0..0x171d00 MATCH every run plus 0x22850, 0 caveats on 0x171d90; control 199 at
// 1468/1464 B, +0x2a, fr=0x50, 359/359 insns; body and header unchanged): in shared `rotation_from_axis_sine_cosine`
// (`include/vector_products.h`, restored): compound `tij *= axis->j` ties `199` (`0x22850` `126`), compound
// `tki *= axis->i` or `tkj *= axis->j` `339` each (`1443 B, 0x22850` `126`), `(axis->j * axis->i) * t` `210` (`1470 B,
// 0x22850` `144`), early `t` before `forward.i` + early `tk` before `left.j` `186` (`1469 B, 0x22850` `129`), early
// `tk` + `(t * axis->j) * axis->i` `183` (`1471 B, 0x22850` `144`), and early `tk` + commuted `axis->i/j * tk` or
// compound `tij *= axis->j` tie `179` (`1470 B, al=164, mk=137, 0x22850` `126`). On the held early-`tk` (`179`) base:
// a file-local `j,k,i` cross helper `177` (`1471 B, al=162, mk=138, 0x22850` `126`; NOT kept: match-only declaration
// move, one-caller helper and +7 B over retail, held as a patch), a file-local retail-operand-order cross helper ties
// `179`, `cross3f_staged` `187` (`1474 B`), `vector3f_assign` diff `276` (`1466 B`), and `dot3f` `298` (`1464 B`).
// Body-only on `199`: a file-local two-site `sinf`/`cosf` out-pointer helper `327` (`1474 B`), `atan2(..., 1.0f) *
// 2.0f` `327` (`1471 B`), and `copy_vector` for `original` (before or after `view->ratio`) `358`/`356` (`1474`/`1475
// B`). Body and header unchanged at 199.
// M3 lane GC r89 (16 genuinely untried compiled fast trials across shared-header and single-file batches checking 12
// matched peers 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x1c3770, 0x16ebf0, 0x1701f0..0x170630 MATCH every run plus
// 0x22850, 0 caveats on 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50, 359/359 insns, al=187, mk=141, 0x22850=126;
// body and header unchanged): shared `rotation_from_axis_sine_cosine` (`include/vector_products.h`, restored): `tk`
// before `left.j` + `tkj` right after `tki` 281 (`1464/1464 B, fr=0x50, 361/359, 0x22850=188`). Single-file
// rotation-helper variants (restored): `tk` right after `tij` + `tkj` right after `tki` 287 (`1465 B, mk=146`), with
// early `t` before `forward.i` 333 (`1479 B`); `tk` before `left.j` dropping `tki`/`tkj` 222 (`1474 B, mk=119`), also
// dropping `tij` 319 (`1471 B, +0x26`), with unparenthesized `t * axis->j * axis->i` or `t * axis->i * axis->j` 324 each
// (`1470 B, 357/359`); all `t`/`tij`/`tk`/`tki`/`tkj` right after `forward.i` 327 (`1464 B, +0x26, 366/359`);
// interleaved per-diagonal scalar squares 352 (`1435 B, 353/359`); `sine_axis` in `j,k,i` order 230 (`1474 B, fr=0x5c`)
// and with early `tk` 251 (`1476 B, fr=0x5c, mk=124`); `t` before `sine_axis` + early `tk` 331 (`1469 B, fr=0x5c`);
// early `tk` + file-local `i,k,j` transform helper 179 (`1470 B, al=175, mk=117`; NOT kept: match-only declaration move,
// one-caller helpers and +6 B over retail, held as a patch). Body-only on 199: `real angles[2]` array 275 (`1465 B,
// 359/359`), file-local `i,k,j` transform helper ties 199 (same code), and parenthesized `(j + k) + i` dot with `k,j,i`
// `inv * original.i` diff 303 (`1466 B, 358/359`). Body and header unchanged at 199.
// M3 lane GB r155 (15 genuinely untried compiled fast trials + 1 repro checking 14 local matched peers 0x1726d0,
// 0x170fd0, 0x3ea30, 0x24590, 0x1c3770, 0x16ebf0, 0x1701f0..0x171d00 MATCH every run, 0 caveats on 0x171d90; control
// 199 at 1468/1464 B, +0x2a, fr=0x50, 359/359 insns, al=169, mk=152; body and headers unchanged): file-local
// `function_2477b1` variants: vector-first products, `void` return, and plain `static inline` all tie `199` (same
// code); staged `i/j/k` locals `369` (`1534 B, 371/359`); right-parenthesized `a + (b + c)` `211` (`1477 B, 360/359`).
// File-local `rotation_from_axis_sine_cosine` variants: `__forceinline` ties `199`; sharing `tj = t * axis->j` across
// `tij`/`tkj` `368` (`1486 B, fr=0x5c`); sharing `ti = t * axis->i` across `tij`/`tki` `371` (`1487 B, fr=0x5c`);
// scalar `ax, ay, az` entry copies `384` (`1505 B, fr=0x5c`); all three diagonals first `271` (`1451 B, +0x43`);
// `(matrix, axis, cosine, sine)` parameter order `216` (`1468 B`). File-local unstaged `cross3f` variants: `a`-first
// and `b`-first in all six products both tie `199` (still forwarding `up.k`). Tail `diff` via scaled `point3f` +
// `vector3d_from_points3d` `292` (`1474 B`). Combined early-`tk` + vector-first transform + `a`-first cross `179`
// (`1470 B, 360/359, al=162, mk=137`, NOT kept: match-only declaration move + 6 B over retail, held as a patch). Body
// and headers unchanged at 199.
// M3 lane GD r94 (15 compiled fast trials checking all 9 matched peers 0x24590, 0x3ea30, 0x16ebf0, 0x1701f0, 0x170630,
// 0x170fd0, 0x171d00, 0x1726d0 and 0x1c3770 MATCH every run plus 0x22850, 0 caveats on 0x171d90; control 199 at
// 1468/1464 B, +0x2a, fr=0x50, 0x22850=86 fast; body and headers unchanged): in shared `rotation_from_axis_sine_cosine`
// (`include/vector_products.h`, restored): `0x1546f0`/`0x17fd20`-exact unparenthesized `(1.0f - cosine) * axis->j *
// axis->i` / `k*i` / `k*j` (no `t`/`tij`/`tk`/`tki`/`tkj`) 356 (`1481 B, 0x22850=116`); `tk = t * axis->k` ahead of
// `tij` 325 (`1464/1464 B, +0x1c, 0x22850=86`) and with `(t * axis->j) * axis->i` 324 (`1464 B, 0x22850=115`); `tk`
// between `left.i` and `forward.j` 182 (`1473 B, 0x22850=84`, fixes Rot-1 `mulss xmm1, [ecx+8]` and Rot-2 `squares`/
// `sine_axis` slots while lowering `0x22850`, NOT kept: match-only declaration move and +9 B over retail, held as a
// patch); `tk` before `left.j` re-checked on new `0x22850` 179 (`1470 B, 0x22850=86`, NOT kept); `sine * axis->*`
// ties 199 (`0x22850=86`); `real t = 1.0f - cosine` before `forward.i` alone 186 (`1469 B, 0x22850=89`, regresses
// `0x22850` and match-only move); matrix row pointers `f`/`l`/`u` 318 (`0x22850=86`); `(t * axis->j) * axis->i` +
// `axis->*`-LHS `tk`/`tki`/`tkj` 208 (`0x22850=116`); early `tk` + `(t * axis->j) * axis->i` + `forward.j` first 195
// (`1473 B, 0x22850=116`). Body-only forms: two-use `real fov = view->field_of_view;` 375 (`1484 B, +0x3`); `k,j,i`
// `diff` + inline `(real)sqrt(diff.k*diff.k + diff.j*diff.j + diff.i*diff.i)` 303 (`1466 B`); `vector3f_rotate_into_axes`
// on all four rotations 361 (`1445 B`, + early `tk` 358 at `1447 B, 0x22850=86`); `if (dot <= limit)` 303 (`1466 B`).
// Body and headers unchanged at 199.
// M3 lane GA r157 (17 genuinely untried compiled fast trials + 1 repro checking 9 matched peers 0x1726d0, 0x170fd0,
// 0x3ea30, 0x24590, 0x1c3770, 0x16ebf0, 0x1701f0, 0x170630 and 0x171d00 MATCH every run, plus 0x22850=86 on control
// and first 4 runs, 0 caveats on 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50, 359/359 insns; body and header
// unchanged): non-inline static file-local rotation helper, non-inline static rotation and cross helpers, typed
// `point2f scale` in `s_view_setup` (updating `0x170fd0` too, MATCH), and real-rounded `atan2` quotient all tie `199`
// (`1468 B`, identical code); `real tan_half = (real)tan(half)` `326` (`1464 B, +0x1c, 357/359`). File-local rotation
// variants: `real t = 1.0f - cosine` between `squares` and `sine_axis` `331` (`1469 B, fr=0x5c`); `tk` between
// `forward.j` and `left.i` (`forward.j` first) `196` (`1475 B`); `tk` between `left.i` and `forward.j` with
// `(t * axis->j) * axis->i` `185` (`1474 B`), with `forward.k`/`left.k` first `259` (`1464 B`), with early `tkj`
// `317` (`1472 B`), and with a `j,k,i` cross helper `180` (`1474 B`, NOT kept: match-only move, one-caller helper and
// +10 B over retail); inline `1.0f - cosine` in `tij` with late `real t` before `tk` `367` (`1416 B`); inline
// `1.0f - cosine` `xy/xz/zy` form (repro `253` at `1464/1464 B`, confirming `axis.i/j/k` color to `xmm0/xmm1/xmm2`
// while `t` stays in `xmm4` and spills `forward.i`): `j*i, i*k, j*k` `362` (`1477 B, fr=0x5c`), dropping `xz`/`zy`
// `323` (`1456 B`), `forward.j`/`forward.k`/`left.k` first `260` (`1472 B`), diagonals last `325` (`1474 B`), and
// `forward.i`/`left.j` ahead of `xy` `306` (`1464 B`). Body and header unchanged at 199.
// M3 lane GD r99 (20 untried compiled fast trials across 3 batches checking all 9 matched peers 0x1726d0, 0x170fd0,
// 0x3ea30, 0x24590, 0x1c3770, 0x16ebf0, 0x1701f0, 0x170630 and 0x171d00 MATCH unless noted, plus 0x22850=86 on the
// first two runs, 0 caveats on 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50; body and header unchanged).
// Stepwise force-inline dot lead: calling existing `dot3f_kij(&view->forward, &original)` (or reversed) scores `202`
// (`1464/1464 B`), and a file-local force-inline stepwise `j, k, i` `+=` dot helper scores `201` (`1464/1464 B`), each
// recovering all three `[eax]`/`[eax+4]`/`[eax+8]` loads in the closing dot and switching `diff` into retail's `k, j, i`
// interleaved `mulss; subss; movss; fld; fmul` schedule without disturbing ROT-1, whereas single-expression `j, k, i`
// and `i, j, k` force-inline dot helpers score `302` (`1464 B`) and inline stepwise `+=` dot scores `303` (`1466 B`,
// same with `k, j, i` `diff`). Combining the held early-`tk` move (`179`) with the force-inline stepwise `j, k, i` dot
// helper reaches `159` (`1465/1464 B`, matching the dot through `diff.j` except two `[esi]` reads; with existing
// `dot3f_kij` `166` at `1465 B`; with inline stepwise `+=` dot `295`; adding a file-local scaled-subtract helper `323`;
// NOT kept: match-only early-`tk` declaration move and one-caller helper, held as a patch; ROT-2 still colors `j, k, i`
// to `xmm0/1/2`). Other body-only forms on HEAD: `original`-first `dot` and `(real)tan(half) * view->scale_*` tie `199`
// (`1468 B`); `dot3f_kij` + scaled `vector3d_from_points3d` `322` (`1472 B`); force-inline stepwise `j, k, i` dot +
// scaled-subtract helper `332` (`1464 B`); inline retail-operand-order cross `365` (`1478 B`, breaks `0x1726d0` and
// `0x170fd0`). File-local rotation-helper variants on HEAD: `squares` in `i, k, j` order `203` (`1468 B`), all three
// off-diagonal store pairs swapped `266` (`1469 B`), dropping `tij` with `(t * axis->j) * axis->i` `323` (`1483 B`),
// and interleaved `squares`/`sine_axis` `335` (`1465 B`). Body and header unchanged at 199.
// M3 lane 16 r274 (fast screens with 0x1726d0 and 0x170fd0, MATCH each run; control 199 at 1468/1464 B, +0x2a; the
// shared helper's trials also with 0x22850, 84 on the control): the second axis through the staged cross product 205
// (1472 B; `tk` still folds the spilled `t` into k's register), with `axis` declared beside the matrix 205; the closing
// dot with `original` on the left 199 (same code); `1.0f / dot` with the deviation named before the store 206; the
// difference assigned k, j, i 201. A dead zero initialiser on `axis` (the 0x1161f0 form) 315 (1470 B): the second axis
// then colours i, j, k into XMM0/1/2 as retail and `tk` forms in t's register with `tki` from its copy (retail's), but
// the three new member symbols renumber every expanded symbol, so the first rotation's squares move to XMM4/XMM6 and
// `tij` stays `(t*i)*j` where retail has `(t*j)*i`; the same on `diff` 315, beside the matrix 315; `angles` zeroed 199
// (same code). On that form the helper's `tij` as `(t * axis->j) * axis->i` 315, unparenthesised `t * axis->i *
// axis->j` 316 (1456 B; 324 without the initialiser; 0x22850 114 on all three); dropping `limit`, `half` or `inv` (one,
// two or all three) 308-349. Helper and body unchanged at 199.
// M3 lane 5 r330 (fast screen with 0x1726d0 and 0x170fd0, both MATCH each run; control 199 at 1468/1464 B, +0x2a): the
// half angle as `0.5f * view->vertical_field_of_view` 199; the first tangent's argument as `0.5f * view->field_of_view`
// 199; the matrix declared ahead of the forward copy 199 (the three the same code); the ratio stored at the very end,
// after the deviation, 347 (+0x9); re-measured on this base: the deviation through `sqrt(length_sq3f(&diff))` 199 (same
// code), the clamp as `dot = dot > limit ? dot : limit;` 303 (1466 B). Body unchanged.
// M3 lane GB r166 (58 compiled untried fast trials + 2 diagnostics across 6 batches checking all 8 matched peers
// 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x16ebf0, 0x1701f0, 0x170630 and 0x171d00 MATCH every run plus 0x22850 on
// shared-header runs, 0 caveats on 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50; body and header unchanged).
// Shared `rotation_from_axis_sine_cosine` lead (held as a patch, NOT kept because raw 0x22850 score rises 86 -> 88
// fast): the matched 0x39e50-style matrix-field accumulator form with unparenthesized `(1.0f - cosine)` products
// (`matrix->forward.j = (1.0f - cosine) * axis->i * axis->j; matrix->left.i = matrix->forward.j - sine_axis.k;
// matrix->forward.j += sine_axis.k;` and matching `forward.k`/`up.i` and `left.k`/`up.j` pairs, no `t`/`tk` locals)
// reaches 181 alone (`1473/1464 B`, matching 109 consecutive instructions verbatim through both first-turn transforms
// including up row `i` and all 15 instructions of `cross3f` with `axis.i/j/k` in `xmm0/1/2` and zero `up.k` forwarding,
// plus retail's `(t*i)*j` on the first turn and `(t*j)*i`, `tk = t*k`, `tki = tk*i`, `tkj = tk*j` on the second) and
// 172 at `1468/1464 B` with existing `dot3f_kij(&view->forward, &original)` (same 172 reversed, 174 with `k, j, i`
// `diff`, 171 with a file-local force-inline stepwise `j, k, i` `+=` dot helper matching 27/29 closing tail
// instructions; explicit `= a +/- b` and `axis->j * axis->i` both tie 181). On `0x22850` that same shared form fixes
// 24 rotation-block instructions (`68 -> 44` diffs, snapping squares to `xmm1/2/3` and sine products to `xmm0/4`) but
// restores retail's 20-byte `(t*j)*i` sequence (+1 B to `988/987 B`), shifting post-rotation relocations by +1 B;
// parenthesizing only `forward.j` (`((1.0f - cosine) * axis->i) * axis->j`) keeps `0x22850` at `987/987 B` and drops
// `0x22850` to `60` fast (`352`/`349` on `0x171d90`), while parenthesizing `forward.k`/`left.k` (`359`, `0x22850=88`)
// or `(axis->i * axis->j)` (`350`, `0x22850=90`) regresses. Still differing on the 181/172 lead: CSE `1.0f - cosine`
// still beats `matrix->forward.i` for `xmm4`, spilling `forward.i` (`[esp+0x30]`) and `up.j` (`[esp+0x4c]`). Other
// accumulator variants: exact `0x39e50` split `left.k` 355 (`1444 B`), parenthesized `((1-c)*...)` 258 (`1477 B`),
// other 6 off-diagonal accumulator choices 182 (`left.i`/`forward.k`/`left.k`), 201, 202, 257, 261, 272, 276; copy-
// then-square `squares` 209; `vector3f_scale` `sine_axis` 202; 2-step or 3-step `+=`/`*=` diagonals 328 each; adding
// `real t` alone 330 (`0x22850=194`) or `real t` + `real tk` 317 (`0x22850=88`); on the 181 form, `dot3f` /
// `basis_dot_xzy` 349 each, `vector3f_assign` diff 308, `vector3f_add_scaled` 277, and `vector3f_scale`/`point3f` +
// `vector3d_from_points3d`/`distance3d` 319-357. Inline `1.0f - cosine` with `xy/xz/zy` locals: unparenthesized `i*j`/
// `k*i`/`k*j` (or `j*i`) 193 at `1464/1464 B` (`0x22850=114`, + `dot3f_kij` / stepwise `j, k, i` dot / `k, j, i` diff
// 205 each, + file-local pointer-returning cross helper 195, + `dot3f` 306, + `vector3f_assign` 276, + `distance3d`
// 333, + only `xy` unparenthesized 349, + 2/3-step diagonals 338); parenthesized `xy/xz/zy` + `dot3f_kij` / stepwise
// `j, k, i` dot 271 each, + `vector3f_scale` `sine_axis` 338, + `axis->i/j` LHS or `axis * (1-c)` 253 each, + single
// reused temp 309, + copy-then-square `squares` 281. Diagnostic symbol-count balance (`axis` zero-initialised +
// `vector3f_assign` diff on HEAD) drops `315 -> 196` (`1464/1464 B`; unparenthesized `tij` 318) while still spilling
// `forward.i`. Body and header unchanged at 199.
// M3 lane 15 r237 (H2M_FAST with 0x1726d0, 0x170fd0, 0x3ea30, 0x24590, 0x16ebf0, 0x1701f0, 0x170630 and 0x171d00,
// all MATCH; control 199). Retail stores the ratio after the forward copy's loads; the other differences sit in the
// second rotation and its transforms. Forms: the ratio statement ahead of the forward copy 200 (1469 B); each
// rotation's sine and cosine named ahead of its call (one pair for both) 308 (1481 B); the dot clamp as
// `if (dot <= limit)` 303 (1466 B); the angle pair declared at the top with the matrix 199 (same score); the closing
// dot through the existing `dot3f(&view->forward, &original)` 302 (1464 B). Body unchanged at 199.
// M3 lane GB r171 (16 compiled untried fast trials across 2 batches checking all 8 matched peers 0x1726d0, 0x170fd0,
// 0x3ea30, 0x24590, 0x16ebf0, 0x1701f0, 0x170630 and 0x171d00 MATCH unless noted plus 0x22850=84 fast on shared-header
// runs, 0 caveats on 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50; body and header unchanged): adding `real tk
// = (1.0f - cosine) * axis->k` to the shared `0x39e50`-style matrix-field accumulator form in
// `rotation_from_axis_sine_cosine` (no `t` local) scores 322 (`1464/1464 B`, `0x22850=88`; + `dot3f_kij` 331; `up.i`/
// `up.j` accumulators 341, `0x22850=92`; `left.i` accumulator 333, `0x22850=114`; axis-first operands 322; `tk` ahead
// of `left.j` 323, `0x22850=101`; scalar `squares` 347; scalar `sine_axis` 349; copy-then-square `squares` 326 at
// `1456 B`, lowering `0x22850` to `80` fast); adding unparenthesized `real t` + `real tk` to the accumulator form 317
// (`1468 B`, `0x22850=88`; + `dot3f_kij` 318 at `1464 B`; `t` ahead of `forward.i` 340, `0x22850=100`); a file-local
// angle-taking helper computing `squares` ahead of `sinf`/`cosf` stays out of line as plain `inline` (`770`/`771`,
// breaking `0x1726d0` and `0x170fd0`) and as `__forceinline` scores 336 (`1443 B`, HEAD body) / 329 (`1464/1464 B`,
// accumulator body, `+0x2`). Body and header unchanged at 199.
// M3 lane GB r176 (13 untried compiled fast trials + 1 re-measure checking all 8 matched peers 0x1726d0, 0x170fd0,
// 0x3ea30, 0x24590, 0x16ebf0, 0x1701f0, 0x170630 and 0x171d00 MATCH every run plus 0x22850=84 fast, 0 caveats on
// 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50; body and header unchanged): carrying `(1.0f - cosine) * axis->k`
// directly in a matrix field inside shared `rotation_from_axis_sine_cosine` (no `t`/`tk` locals) regresses `0x171d90`
// across all carrier fields: in `forward.k` 333 (`1464 B`, `0x22850=116`), in `left.k` 356 (`1485 B`, `0x22850=88`; +
// `dot3f_kij` 349; with `axis->j * axis->i` 356; with `left.i` first 345, `0x22850=114`; with parenthesized
// `((1.0f - cosine) * axis->i) * axis->j` 382 at `1426 B`, dropping `0x22850` to `60` at `987/987 B`), and in `up.j`
// 357 (`1486 B`, `0x22850=92`); carrying `1.0f - cosine` itself in a matrix field scores 351 in `left.k` (+ `dot3f_kij`
// 345, `0x22850=114`), 336 in `up.j` (`0x22850=115`), and 340 in `forward.k` with early `left.k` (+ `dot3f_kij` 330,
// `+0x1c`, `0x22850=121`). On HEAD, `dot3f_kij` + `k, j, i` `diff` scores 202 (`1464/1464 B`, `0x22850=84`), and
// re-measuring `view->ratio` after `vertical_field_of_view` ties 199. Body and header unchanged at 199.
// M3 lane AO r20 (reduced-image screens with 0x1726d0, 0x170fd0 and 0x171d00 MATCH each run, 0x22850 84; control 199 at
// 1468 B, +0x2a). Read: the first difference is the ratio's store, which retail makes after the original direction's
// copy; retail's second cross product reloads the up vector's k where ours forwards it from the transform's store,
// and the closing differences are stored k, j, i through the forward pointer. Forms: the ratio statement ahead of the
// copy 200 (1469 B); the differences written k, j, i 201; the second axis declared beside the matrix 199; the
// reciprocal, the original direction, the differences and the half angle each renamed to sort the other way among
// same-size cells 199 each (same code); the floor test as `limit >= dot` 303 (1466 B). Body unchanged.
// M3 lane 16 r288 (fast screens with 0x1726d0, 0x170fd0 and 0x171d00 MATCH unless noted; control 199 at 1468/1464
// B, +0x2a): the ratio statement moved to the end 347 (+0x9); the original direction copied just ahead of the first
// rotation 200 (1469 B); the floor test without the `limit` local 330; the second rotation transforming the up
// vector before the forward vector 196 (its forward and up pointers trade EAX and ECX against retail, which
// transforms the forward vector first: register noise, and a statement-order form under the keep bar); the same
// swap in the first rotation 372 (1484 B; 0x1726d0 1, 0x170fd0 442); the original copy `const` 199, the differences
// as `inv * original.*` 199 and the matrix declared ahead of the copy 199 (all the same code); a function-scope
// pointer to the forward vector at every use 371 (1481 B). Body unchanged at 199.
// M3 lane GB r178 (13 untried compiled fast trials + 1 repro checking all 9 matched peers 0x1726d0, 0x170fd0, 0x3ea30,
// 0x24590, 0x16ebf0, 0x1701f0, 0x170630, 0x171d00 and 0x1c3770 MATCH every run plus 0x22850=78 fast, 0 caveats on
// 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50; body and header unchanged): on the held 0x39e50-style matrix-
// field accumulator form in shared `rotation_from_axis_sine_cosine` (repro 181 at 1473/1464 B, `0x22850=83` vs 78
// fast, held as a patch), putting `(1.0f - cosine)` middle or last, making the helper `__forceinline`, and diagonal
// `squares + (1.0f - squares) * cosine` all tie 181 (`1473 B, 0x22850=83`); splitting off-diagonal accumulators with
// `*=` scores 352 on `forward.j` (`1448 B, 0x22850=54` at exact `987/987 B`), 355 on `forward.k` or `axis->j * axis->i`
// (`1448 B, 0x22850=83`), and 258 on `forward.j`/`forward.k` or all three (`1477 B, 0x22850=54` at `987/987 B`); all
// three diagonals first 236 (`1468 B, +0x43, 0x22850=199`); scalar squares 222 (`1464/1464 B, +0x2, 0x22850=83`);
// scalar `sine_axis` 236 (`1464/1464 B, +0x2, 0x22850=85`); late `real t` after `left.j` 301 (`1464 B, 0x22850=97`).
// Body and header unchanged at 199.
// M3 lane GB r183 (16 untried compiled fast trials checking all 9 matched peers 0x1726d0, 0x170fd0, 0x3ea30, 0x24590,
// 0x16ebf0, 0x1701f0, 0x170630, 0x171d00 and 0x1c3770 MATCH every run plus 0x22850=78 fast, 0 caveats on 0x171d90;
// control 199 at 1468/1464 B, +0x2a, fr=0x50; body and header unchanged): single-file on HEAD (10 trials): existing
// `cross_product_170c00` ties 199 (`1468 B`, same code); existing `dot3f_kij(&view->forward, &original)` alone or with
// `cross_product_170c00` scores 202 (`1464/1464 B, al=175, mk=123`); separate `matrix3x3 m2` for the second rotation
// 212 (`1475 B`); `(real)sin`/`(real)cos` on `point2f angles` 283 (`1465 B`); using the second `function_2477b1`
// forward return pointer across `dot` and `diff` 288 (`1475 B`; + `k, j, i` `diff` 290); existing `basis_dot_xzy`
// alone 302 (`1464 B`); named `real` or `double` `tan(half)` local 326 (`1464 B`) / 328 (`1477 B`). Shared
// `rotation_from_axis_sine_cosine` header trials (6 trials, restored): `cosine + t * squares.*` diagonals on HEAD 397
// (`fr=0x5c, 0x22850=204`) and `cosine + (1.0f - cosine) * squares.*` on the `0x39e50`-style accumulator form 382
// (`fr=0x5c, 0x22850=205`); on the `0x39e50`-style accumulator form (`0x22850=83` at `988 B`, raising `0x22850` so NOT
// kept): `axis->i * axis->k` / `axis->j * axis->k` order and returning `matrix3x3 *` both tie 181 (`1473 B, al=141,
// mk=125`), + `cross_product_170c00` and `dot3f_kij` 172 (`1468 B, al=131, mk=118`), and + the second `function_2477b1`
// return pointer 335 (`1464 B`). Body and header unchanged at 199.
// M3 lane GB r188 (14 valid untried compiled fast trials checking all 9 matched peers 0x1726d0, 0x170fd0, 0x3ea30,
// 0x24590, 0x16ebf0, 0x1701f0, 0x170630, 0x171d00 and 0x1c3770 MATCH every run plus 0x22850=78 fast, 0 caveats on
// 0x171d90; control 199 at 1468/1464 B, +0x2a, fr=0x50, al=189, mk=141; body and header unchanged): single-file on
// HEAD (6 trials): `vertical_field_of_view` first ahead of `original`/`ratio` or `ratio`/`original` 200 each (`1469 B,
// al=179, mk=139`); `dot3f_kij` with a `vector3f const *` forward pointer for `dot` and `diff` 207 (`1465 B, al=201,
// mk=114`); `dot3f_kij` + ternary clamp 302 (`1464 B`); `dot3f_kij` + `vector3f_scale` + `vector3d_from_points3d`
// `diff` 336 (`1464 B`); `double half` 374 (`1498 B`). Shared `rotation_from_axis_sine_cosine` header trials (8
// trials, restored): `sine_axis` ahead of `squares` on HEAD 343 (`1464 B, 0x22850=190`) and on the `0x39e50`-style
// accumulator form 335 (`1467 B, 0x22850=180`, + `dot3f_kij` 325 at `1464 B`); carrying `tk = t * axis->k` in
// `forward.k` 341 (`1464 B, 0x22850=111`) or `left.k` 317 (`1464 B, 0x22850=83`); early `tk` before `left.j` on the
// accumulator form 349 (`1474 B, 0x22850=96`); hybrid `forward.j` accumulator keeping `tk`/`tki`/`tkj` 336 (`1479 B,
// 0x22850=83`); row-ordered accumulator 302 (`1477 B, 0x22850=96`). Body and header unchanged at 199.
// M3 lane 16 r290 (199, unchanged): the half-angle tangent named once 326 (1464 B). The limit through MAX 330. The
// scaled forward vector named ahead of the difference 292 (1474 B). The forward copied by component 376 (1493 B;
// 0x1726d0 loses its match and 0x170fd0 rises). The field of view named 375 (1484 B). The limit test as `limit >=
// dot` 303 (1466 B).
// M3 lane 16 r292 (fast screens with 0x1726d0 and 0x170fd0 MATCH each run unless named; 172 kept, above). On the
// way to it: the in-place helper alone 181 (1473 B); its sine products through vector3f_scale 202, with dot3f_kij
// 190; the complement of the cosine named 182 to 191, its product with k named too 308 to 367;
// axis_rotation_from_sine_cosine (0x22850's helper) 276 (1465 B), with dot3f_kij 284, dot3f or basis_dot_xzy 335.
// NOT kept, on the kept form: a file-local j, k, i dot product 171 (aligned 93/60), its best rows with the
// complement named after forward.i 170 and the squares taken j, i, k 169 (a new one-caller helper each time);
// cross_product_170c00 172 (same code); cross3f_staged 196 (1455 B, aligned 101/50); a cross product naming only
// its i 196 (aligned 88/42, the closest rows); closing differences k, j, i 174; vector3f_scale and
// vector3d_from_points3d for them 320; the angle taken inside the helper 284 to 287; its 24 parameter orders 191 to
// 333; the squares, sine and complement products as three vectors 323 to 361; one more local in the helper 322 to
// 329. In the body: the second turn's cosine named 305, its sine 306, both 328, a second matrix 321, the forward
// through a pointer 334. Allocator reading: retail keeps forward.i in xmm4 and spills the complement of the cosine,
// ours the reverse (490 against 396). The order of each transform's three terms follows the vector pointer's symbol
// number modulo eight: the first two transforms agree here, the third needs one more symbol ahead of it and the
// fourth two, none of them ahead of the second.
// M3 lane 16 r295 (fast screens, every matched peer MATCH each run; control 172 at 1468 B, +0x2a), all in the rotation
// helper: the sine terms declared before the squares 172, the diagonals with the square first 172, the k products with
// j first or with i and j first 172 each, the sine as the left factor of its products 172 (all the same code); the
// first diagonal written after its pair 200 (1466 B, +0x26); the lower member stored and then lowered in place 352
// (1477 B); the diagonals as square less square times cosine, plus cosine 359 (1440 B, +0x19); the sine terms from a
// copy of the axis scaled in place 440 (1543 B, +0x2). Body unchanged.
// AC799 (fast, 172 at 1468/1464 B). The ratio still stores at +0x2a against +0x34. The second matrix spills
// forward.i here. Retail spills the cosine complement. Using axis_rotation_from_sine_cosine for the moving
// axis only (343) puts the complement in retail's slot and keeps forward.i in XMM6, but leaves the second pair's sums
// unchanged. The file's scalar axis-angle builder and transforms on the moving / world turn alone 333/354.
// s_view_angles 172, point2f_set for both angles / both slopes 322/355, for sine and cosine at each turn /
// both turns up front 293/345. Two intermediate directions 390, one shared output temporary 481 (none of the
// four alias copies taken, both lose 0x170fd0). A pair transform taking forward and up by value / const
// reference 802/884, both lose the two callers. A whole-view turn taking its axis by value / const reference
// 1378/1427. All four shared operations stay out of line. Body unchanged.
// M3 lane GA r199 (193 compiled fast trials across 13 batches checking 0x1726d0 and 0x170fd0 MATCH each run, 0
// caveats on 0x171d90; control 172 at 1468/1464 B, +0x2a, fr=0x50, al=135, mk=118; permute --fast exited at 330
// vs full 169): existing dot3f_jki (path.cpp / path_transitions.cpp) alone 171 (1468 B, al=123, mk=111, matching
// the closing dot verbatim; swapped args or b*a tie 171; NOT kept: -1 under keep bar), + existing vector3f_scale
// or scale_vector3d_bx in rotation_from_axis_sine_cosine 189 (fixes first-rotation movaps xmm2, xmm1; mulss xmm2,
// [ecx], regresses second transform), + existing copy_vector 371, + inline 1.f/dot 274, + ternary clamp 349, + no
// limit 315. Structural lead on the tail: scaling original in place before existing
// vector3f_subtract(&original, &view->forward, &diff) (unknown_109a00.cpp) or vector3d_from_points3d with
// dot3f_jki snaps the second rotation (61-63/65 insns: forward.i in xmm4, complement spilled to [esp+8], squares
// at +0x28/+0x2c, sine_axis at +0xc/+0x10, left.i at +0x3c, up.j in xmm1), fourth transform (33/33) and tail
// [eax+8]/[eax+4]/[eax] (41/43) verbatim: with inv 314 (1456 B, al=137; distance3d 342; in-place subtract 331;
// direct diff without subtract helper still spills forward.i at 287), + vector3f_scale or scale_vector3d_bx in the
// rotation helper 206 (1467 B, 358/359 insns, al=162, mk=111; dot3f_kij 218; dot3f 320; distance3d 334; ternary
// clamp, point2f scale, cross_product_170c00, sqrt(length_sq3f) and opening moves all tie 206; first rotation
// hoists [ecx+4]/[ecx+8] loads). Dropping the inv local (original.* *= 1.f / dot + vector3f_subtract +
// vector3f_scale in the rotation helper) bridges both halves at exact 1464/1464 B (252, al=112, mk=108; k,j,i
// scaling 265, al=103, mk=102; vector3d_from_points3d 252; distance3d 220; dot3f_kij 265; without vector3f_scale
// 318; without limit 330/324), matching opening, first rotation, second transform, cross3f, second rotation and
// fourth transform verbatim while dropping the up.j spill before the first transform (1-line shift in raw diff).
// Using a three-parameter scale helper with inline 1.f/dot without limit (vector3f_scale or scale_vector3d_bx on
// original or diff + vector3f_subtract or vector3d_from_points3d, or a void scale helper) reproduces retail's
// entire 43-insn tail verbatim including movaps xmm0, inv; mulss xmm0, xmm3 (300, 1449 B, mk=92; with
// vector3f_scale in rotation 339; with limit 332/313; with inv 319/296/308; ternary or < clamp 305/306; distance3d
// 308/313; existing two-parameter vector_scale_in_place 303-343, 1446 B without movaps xmm0), but every
// three-parameter scale call in the tail spills second-rotation forward.i and moves 1.0f from xmm5 to xmm4. Other
// untried trials: non-mutating scaled diff + vector3f_subtract 286-360, a file-local scaled-subtract helper
// 308-309; alias-safe cross3f (two-temp/one-temp) 449/450 (fr=0x5c, breaks 0x16ebf0, 0x1726d0, 0x170fd0), chained
// cross3f 172, chained function_2477b1 into cross3f 338, inline cross3f 337 (breaks both callers); 0x39e50-style
// copy-square 200/319/325 and split left.k 359/352; real t + (t*k) / t*=k 318-359; all off-diagonal accumulator
// combos on baseline 172-278 and on scaled-subtract 324-354; rotation parameter orders on scaled-subtract 208-316,
// angle-inside helper 322/327, axis_rotation_from_sine_cosine 283/338, 0x1544e0/0x1546f0 rotation forms 335/337,
// two-step *= off-diagonals 245, squares orders 171-341; function_2477b1 copy=*out 279, param orders 293-332,
// return-pointer binding 322/342, vector3f_rotate_into_axes 306/358; transform4x3f m 305/316 (fr=0x60), real
// angles[2] 265/331, (real)sin/cos on scaled-subtract 344-364, double half / tan_half on scaled-subtract 367/307,
// cross3f_staged on scaled-subtract 320/338, separate m2 on scaled-subtract 322. Body and header unchanged at 172.
// @retail 0x171d90
void function_171d90(s_view_setup *view)
{
	vector3f original = view->forward;
	matrix3x3 m;

	view->ratio = view->field_of_view / g_54e854;
	view->vertical_field_of_view = (real)(atan2((double)(tan(view->field_of_view * 0.5f) / view->aspect), 1.0) * 2.0);

	real half = view->vertical_field_of_view * 0.5f;
	point2f angles;
	angles.x = (real)atan(tan(half) * view->scale_x);
	angles.y = (real)atan(tan(half) * view->scale_y);

	rotation_from_axis_sine_cosine(&m, g_4687b0, sinf(angles.x), cosf(angles.x));
	function_2477b1(&m, &view->forward, &view->forward);
	function_2477b1(&m, &view->up, &view->up);

	vector3f axis;
	cross3f(&view->forward, &view->up, &axis);
	rotation_from_axis_sine_cosine(&m, &axis, sinf(angles.y), cosf(angles.y));
	function_2477b1(&m, &view->forward, &view->forward);
	function_2477b1(&m, &view->up, &view->up);

	real dot = dot3f_kij(&view->forward, &original);
	real limit = 0.0001f;
	if (!(dot > limit))
		dot = limit;
	real inv = 1.f / dot;
	vector3f diff;
	diff.i = original.i * inv - view->forward.i;
	diff.j = original.j * inv - view->forward.j;
	diff.k = original.k * inv - view->forward.k;
	view->deviation = magnitude3d(&diff);
}

void function_11bed0(s_location *location, point3f const *point);

// @retail 0x1726d0
void function_1726d0(s_view_setup *view, point3f const *position, vector3f const *forward, vector3f const *up)
{
	memset(view, 0, sizeof(*view));
	view->position = *position;
	view->forward = *forward;
	view->up = *up;
	view->field_of_view = g_54e854;
	view->aspect = 1.3333334f;
	function_11bed0(&view->location, position);
	function_171d90(view);
}

struct s_polygon_173910
{
	long field_0;
	long plane_index;
	byte unknown08[0x14];
	long count;
	point3f const *points;
};

struct s_polygon_context_173910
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

short function_120850(vector3f const *v);
bool function_23a220(point2f const *points, short count, point2f const *point, real epsilon);

// Retail makes the side a 0/1 integer, tests its low byte at once and forms the table index from that test
// later (`mov eax, 1` / `xor eax, eax`, `test al, al`, `setne cl`): a one-byte 0/1 converted to bool.
// @retail 0x173910
bool function_173910(s_polygon_context_173910 const *context, s_polygon_173910 const *polygon)
{
	point2f points[128];
	plane3f const *plane = &context->geometry->planes[polygon->plane_index];
	short axis = function_120850(&plane->n);
	bool use_positive_side = (byte)(plane->n.n[axis] > 0.0f ? 1 : 0) != 0;
	s_polygon_context_173910::s_origin const *origin = context->origin;
	real distance = 0.0f - plane_distance_to_point(plane, &origin->position);
	point3f projected;
	projected.x = plane->n.i * distance + origin->position.x;
	projected.y = distance * plane->n.j + origin->position.y;
	projected.z = plane->n.k * distance + origin->position.z;
	point2f point;
	point.x = projected.n[g_440b94[axis * 2 + use_positive_side][0]];
	point.y = projected.n[g_440b94[axis * 2 + use_positive_side][1]];
	for (long i = 0; i < polygon->count; ++i)
	{
		point2f *destination = &points[i];
		point3f const *vertex = &polygon->points[i];
		destination->x = vertex->n[g_440b94[axis * 2 + use_positive_side][0]];
		destination->y = vertex->n[g_440b94[axis * 2 + use_positive_side][1]];
	}
	return function_23a220(points, (short)polygon->count, &point, 0.0001f) != false;
}

/* how the context's origin sees a polygon that keeps `state` points after clipping: 0 = nothing to show,
   1 = from behind its plane, 2 = from in front, 3 = from within 1/64 of the plane or with fewer than three
   points left; *inside is set when the origin is that close and lies in the polygon */
// @retail 0x173890
long function_173890(s_polygon_context_173910 const *context, s_polygon_173910 const *polygon, long state, bool *inside)
{
	plane3f const *plane = &context->geometry->planes[polygon->plane_index];
	s_polygon_context_173910::s_origin const *origin = context->origin;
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
		*inside = function_173910(context, polygon);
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

struct s_projected_polygon_173520
{
	long field_0;
	byte state;
	byte unknown05;
	short field_6;
	short field_8;
	short unknown0a;
	real distance;
	box2f bounds;
	short count;
	short unknown22;
	point2f *points;
};

struct s_polygon_cache_173520
{
	struct s_geometry
	{
		byte unknown00[0x60];
		s_polygon_173910 *polygons;
	} *geometry;
	s_polygon_context_173910::s_planes *planes;
	byte *view;
	plane3f field_c_8;
	dword visited[16];
	s_projected_polygon_173520 polygons[512];
	long point_count;
	point2f points[5120];
};

box2f g_5476cc;
box2f *g_4687dc = &g_5476cc;
int __stdcall function_1429d0(transform4x3f const *matrix, long count, point3f const *source, point3f *destination);
long function_11fc80(plane3f const *plane, bool keep_inside, real tolerance, long point_count, point3f const *points, long maximum_count, point3f *out);

struct s_point_pool_173520
{
	long count;
	point2f points[5120];
};

// Matches (m3 lane 14 r154, on rounds 286 and 237's lead). Each part is needed; the count beside it is this body
// without it: the clipped vertices indexed by an ascending index beside the down-counter (with a walking source
// pointer its address is set up ahead of the destination stride's spill, 2); the reservation staged through
// `allocated` (retail commits the pool count and tests the state before it publishes the pointer; 4); the cap's
// compare read through a reference to the distance (retail reloads the winner; 15); the corners read through a
// second reference to the bounds (retail copies the inflated bounds back out of memory; 9); the recount's count
// widened through `long const &` (retail's points in ESI and count in ECX; 156).
// @retail 0x173520
s_projected_polygon_173520 *function_173520(long polygon_index, s_polygon_cache_173520 *cache)
{
	point3f transformed[64];
	point3f clipped[64];
	s_projected_polygon_173520 *result = &cache->polygons[polygon_index];
	dword bit = 1 << (polygon_index & 31);
	long word_index = polygon_index >> 5;
	if (!(cache->visited[word_index] & bit))
	{
		if (5120 - cache->point_count >= 64)
		{
			s_polygon_173910 const *polygon = &cache->geometry->polygons[polygon_index];
			function_1429d0((transform4x3f const *)(cache->view + 4), polygon->count, polygon->points, transformed);
			long count = function_11fc80(&cache->field_c_8, true, 0.0078125f, polygon->count, transformed, 64, clipped);
			bool inside;
			result->state = (byte)function_173890((s_polygon_context_173910 const *)cache, polygon, count, &inside);
			result->field_6 = ((short const *)polygon)[0];
			result->field_8 = ((short const *)polygon)[1];
			result->distance = FLT_MAX;
			box2f &bounds = result->bounds;
			bounds = *g_4687dc;
			s_point_pool_173520 *pool = (s_point_pool_173520 *)&cache->point_count;
			point2f *allocated = &pool->points[pool->count];
			pool->count += 64;
			result->points = allocated;
			result->count = (short)count;
			result->field_0 = *(long const *)((byte const *)polygon + 0x18);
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


struct s_cluster_portals_172840
{
	byte unknown00[0x8c];
	long portal_count;
	short const *portals;
	byte unknown94[0xb0 - 0x94];
};

void function_11f5f0(box2f *bounds, point2f const *points, long count);

/* the pool's point storage as 0x172840 addresses it: the used count and the points after it */
struct s_point_storage_172840
{
	long used;
	point2f points[5120]; /* the pool's real data[10240] */
};

struct s_pool_view_172840
{
	long count;
	s_pool_entry entries[256];
	s_point_storage_172840 storage;
};

#define POINT_STORAGE_172840(pool) (&((s_pool_view_172840 *)(pool))->storage)

// Matches (m3 lane 14 r154, on round 160's store-order lead): the new entry's key, link, portal and cluster are
// stored in the record's field order (retail loads the key ahead of the link; in the order link, key, cluster,
// portal: 55 at 870 B), and the recount's count is widened through `long const &` as in 0x173520 (retail's points in
// EDX and count in ECX; read directly: 17, with the stores, the copy's set-up and the recount pair out of order).
// score 55 (was 134): The 0x30 frame and flag homes agree. The link and key scratch registers, signed cluster publication and sentinel encoding still differ.
// Earlier at 55 (was 134).
// Earlier at 134 (was 134). The result and capacity byte homes, signed cluster spill and sentinel publication still differ.
// The selected cluster and portal stores exchange scratch registers with the link and key, and
// the sentinel load adds two bytes to the publication block.
// The 0x30 frame and all four entry flag homes agree. The first difference at +0x24 is the
// empty-queue branch span. The successful clip publication uses CX for the predecessor where retail uses DX and
// leaves ECX for the key. The retail listing carries the destination rectangle address across clipping,
// template publication and bounds calculation. The trials test whether that address and the existing input
// rectangle bindings change the scratch-register allocation at the first stores.
// Earlier at 134 (was 134): The result and capacity byte homes, signed cluster spill and sentinel publication still differ.
// only the publication block differs (870 B against 868): its first scratch load takes CX where retail's
// takes DX (the link value; the key then ECX), so the stores reorder and the sentinel is a five-byte load. Earlier (134,
// was 205): The result and capacity byte homes, signed cluster spill and sentinel publication still differ.
// The 0x30 frame and early AL/ESI setup agree. The result and flag homes, signed cluster spill and false return
// still differ.
// Earlier comparison at 221.
// the block-by-block walk against retail 0x172840-0x172ba1 found no behaviour difference
// (ring-buffer pop and wrap, cluster/portal loop, the four skip tests, both rectangle tests, the pool/point limits,
// the 173380 clip, the stores into the new entry in retail's order, the 173b00/173b60 calls, the flag tail).
// Remaining: retail saves esi at entry (we push all four registers at the loop), so every [esp+N] differs; retail's
// spill slot for the other cluster (movsx'd, [esp+0x3c]) is the last one while ours is the second ([esp+0x18], with a
// zero-extending xor/mov); the g_4687dc rectangle copy is scheduled earlier in retail. Tried: other_cluster as long
// (236), as a ternary short/long (240/246), no variable with next->value08 reused for the 173b00 call (257/259),
// an extra short copy widened to long (246).
// b8A (11-17) walk against retail, fast build on r836: no logic difference found. Field offsets, the four skip tests,
// the four rectangle jb (0x1729a1-0x1729cd skip on below or unordered, as ours), the pool/point limits, the store
// order, the flag tail and the register arguments left from earlier instructions (173380: eax/ecx from 0x17299b and
// 0x17299e, ebx from 0x172a20; 173b60: esi from 0x172add) agree; there are no float constants or x87 rounding here.
// Not matched: the entry block (push esi at 0x172849 before the cmp, `mov al, 1` at 0x17284d feeding the result
// store, the zero-iteration je landing at 0x172b9d past the reload). Three forms together give every stack slot and
// the size (868) of retail: `if (polygon) { ... } else projection_full = true` (retail's block order 0x172b20,
// 0x172b39, 0x172b40); a `dword *` for next->unknown2c (retail reuses the lea at 0x172a9b as the base of the or at
// 0x172aae); `long other_cluster = field_6 == cluster ? field_8 : field_6` (widened once: movsx 0x172a62, spill
// 0x172a6d).
// Together 241 (opcode alignment 0.875, was 0.792); alone 248, 221 and 246. The row score drifts after retail's push
// esi, so they are not kept. An early `return true` before the flags: 139, frame 0x34 and a branchless tail (setne/
// dec/and) against retail's three test/je, not kept. result as byte/long, flags reordered, storage declared later: no
// change.
// single result from the three failure tests 205;
// Plain check: 205.
// Chained failure-byte initialization after the result 205.
// Chained failure-byte initialization before the result 205. Positive polygon path 143.
// Separate exclusion masks 205. State-specific cluster tests 205. Separate pool capacity guards 210.
// Positive pool capacity branch 205. Queue failure first 205.
// Positive polygon with signed cluster result (NOT kept, 873 bytes) 149.
// Positive polygon with shared bit-array base 134.
// Plain confirmation gives 134 at 868 bytes. The null-projection branch now reaches its own late failure
// store, and the copy and bit set reuse the same destination base as at retail 0x172a9b–0x172aae. All 36
// checked functions preserve their status, with no score rise elsewhere. The flag homes and false-return
// tail still differ.
// Independent pool/projection assignments with direct queue failure or success return 221/221;
// conditional return 226; pool/projection else-if with direct queue failure 215; carried result with
// queue predicate 227; combined pool/projection with direct queue failure 219; independent tests
// with projection before queue or first-write initialization 221/221; four flag names reordered 205.
// NOT kept: the return variants lose the early ESI save, and renaming leaves the flag homes in place.
// Independent failure stores with wide selected cluster 151/151, selection at publication 57,
// list insertion from the published field 150, wide-to-narrow sentinel read 49, selection
// after link/key 152, narrow selection with late extension 55, narrow-to-wide sentinel read 151.
// NOT kept: the 49 form adds a sentinel reload and five bytes. The 55 and 57 forms add two bytes.
// The independent failure stores recover the initial flag homes, but the publication schedule differs.
// Queue return first 246; boolean AND result 208; positive pool, projection or queue predicate 236 each.
// Three independent assignments 152; combined geometry failures 150; geometry within queue branch 148.
// Two geometry assignments and direct queue return 243. Widened cluster at publication 86 with the chain, 55 with independent tests.
// Chained sentinels 55/57; native portal width 239; portal ID local 55; widen at branch join 55.
// Native queue index, named point index or earlier bounds pointer 55 each.
// NOT kept: widening with independent tests restores the flag and spill homes at 870 bytes. Portal store first reaches
// 19 at 868 bytes, with the portal and cluster stores reversed from retail.
// The result and flag homes differ, and the widened cluster must stay live through the ordered entry stores. Short
// field plus separate extension 152, early predecessor store 60, key after both identifiers 31, rectangle memcpy
// 55, narrow predecessor local 55, widen after both identifiers 152, entry pointer before count 60, clipped count
// first 55, common bounds destination 55, key before predecessor 53. NOT kept: the 31 form publishes the cluster
// before the key. The 60 forms move the link or reservation sequence and the 53 and 55 forms grow to 870 bytes.
// Independent failure stores with widened publication and reused polygon, entry, or both clip bounds 55/55/55.
// Clipped end pointer 124. Shared clipped count 115. Shared clipped points 54. Parent bitset base 203.
// Signed allocated entry index 55. NOT kept: shared count removes a retail reload, while the shared point
// base and the 55 forms grow the body. The sentinel producer and publication schedule still differ.
// Completion or all capacity names 134/134. Count committed from the checked index 55,
// scoped storage receiver 55, native pool fields 254, rollback from allocation 249,
// shared point index 60, explicit cluster selection arms 55.
// NOT kept: the 55 forms recover the four flag homes but add two bytes and still
// schedule the cluster store and sentinel differently. The body stays at retail length.
// With independent failure stores, widen selected cluster after key or after link 55/55;
// narrow explicit arms 133; box-typed template copy 55; native predecessor or published index 55/55;
// reservation subscript postincrement 228; unsigned selection with signed publication 55.
// NOT kept: the 55 forms recover the flag homes at 870 bytes but still place the sign extension
// ahead of the retail link and key schedule and load the sentinel with a five-byte mov.
// With independent failures and signed publication, template reference after predecessor,
// key or both identifiers 55/55/55; direct buffer publication before reservation 140;
// named wrapped enqueue index 55; full queue arm first 59; arena reference 55;
// unsigned portal bit 55. NOT kept: the 55 forms recover the flag homes at 870 bytes,
// with the key and list-index schedule still different and a five-byte sentinel load.
// One state read 153, separate exclusions 153, branch admission 196, both sets separate 196, grouped per state 153.
// Selected exclusion mask 217, traversability conditional 207, one state read with independent limit results 249.
// Chained narrow publication then signed index 134, signed index first 86, with independent limits 243/241.
// NOT kept: the 86 form shrinks to 860 B and retains the displaced flag homes. Independent limits recover 868 B at 241.
// Pool/queue/projection failures as bytes 134/134/134, all unsigned or signed failure bytes 134/134,
// widened cluster producers and independent result tests 145, signed ring entry with original result
// tests 134, shared pool entry base 266. The widened form restores the result and flag byte homes, then
// grows to 873 bytes and changes the cluster select.
// Separate queue result store 146; separate pool result store 150; return the failure complement
// 241. With independent failure stores and signed list index: signed current cluster 145;
// select the cluster field before its signed read 128; published entry reference 145;
// separate head capture and increment 145; read-only projection 145. NOT kept: the field
// selection gains six, grows by one byte and loads through the selected address where retail
// selects the short value before extending it.
// flags before result 59, byte result 241, result before storage 55, conditional cluster selection 55,
// allocation pointer before reservation 140, single queue-wrap store 235, head shared with guard 251, wrap
// branch before increment 90.
// NOT kept: The 55 forms recover the flag homes at 870 bytes, with a different cluster store schedule and five-
// byte sentinel load.
// With independent failure stores and a signed destination: reserved index for success,
// rollback or both 142/135/255. Reserved address for success or both 149/260.
// Committed reservation end 260. Joined bitset rejection 55. Point-capacity upper bound 248.
// NOT kept: the 55 form grows to 870 bytes with the key scheduled late and a five-byte
// sentinel. Keeping the reservation index for rollback removes a retail pointer reload.
// M3 lane 12 r160 (fast; control 134): the result flag renamed to sort first or last (five names) 134 each. Re-measured:
// independent failure tests 152, the long ternary selection 86, both 55 (870 bytes; every home and the flag tail then
// agree, only the publication block's schedule differs). On the 55 form, all 60 orders of the selection and the next,
// key, cluster and portal stores (selection first among the cluster store's inputs): best 17 at 868 bytes (key, next,
// portal, cluster), retail's store order 55; the field order of the matched 0x172bb0 (key, next, 06, 0a, 28, cluster)
// with the selection at each position, best 19. On the 17 form: the bit-set copy without its pointer local 109, the
// pointer taken from memcpy's return value 17 (same code), the storage-used sum count-first or with casts 17; the
// permuter (600 s from the 17 form) found nothing lower. Left on 17: the key/next load order, the copy's esi/edi setup
// order and the data/count scratch pair in the storage-used sum. Nothing kept (width and store order match-only).
// With independent failure stores and signed publication, dequeued-entry, selected-cluster,
// projection, or both traversal references 55 each. Implicit cluster narrowing 55. Direct widened
// ring subscript 226, retained portal count 230, shared portal bit tests or tests and set 55 each.
// NOT kept: the 55 forms still grow to 870 bytes and keep the long sentinel load and
// displaced key store.
// With signed list publication: native short cluster store 152, queue failure or
// success return 241 each, queue result AND 250, pool then grouped projection/queue
// result 78, geometry chain then queue 72, positive capacity return 255, and
// direct pool-derived result 261.
// NOT kept: the 72 form recovers the flag homes, but shares a geometry false
// store that retail emits twice. The 78 form groups projection with queue handling.
// With independent failures and signed publication, failed clip first or rollback with continue 96/96;
// incoming cluster on the left of the comparison 56; captured short selection by equal or unequal arm
// 55/133; positive reservation block 55; continue on full queue 59; named publication key 55. NOT kept:
// the 96 forms reorder the clip arms and grow one byte; the 55–59 forms grow two bytes and retain the
// five-byte sentinel load.
// Independent failure stores with the link after the first cluster read and key after/before
// short selection, branch/conditional: 133/57 and 133/57. Link before the read: 60/60 and
// 129/60. NOT kept: the 57 forms grow to 870 bytes. The 60 forms recover the short sentinel
// at 868 bytes but publish the link and cluster ahead of their retail positions.
// Separate x/y overlaps, four independent edges, leading edge guard, or trailing edge guard:
// 134 each. With independent failure stores and signed cluster publication: 55 each.
// NOT kept: The 55 forms restore the flag and traversal homes but grow to 870 bytes,
// publish the key late and retain the five-byte sentinel load.
// M3 lane 13 r131 (fast, then plain with the file's 33 functions; base 134): KEPT the three failure tests as independent
// `if`s (retail's tail is three separate test/store sequences: pool, projection, queue) with the other cluster chosen by
// one ternary into a `long` (retail widens it once, spills the dword and reloads it for the list call): 55 (870 B); every
// row outside the publication block is then retail's but for jump targets. Alone: independent tests 152 (878 B); with a
// long set by an `if` 151; a short ternary 150; a short `if` selection widened right after it 55; widened after the key
// store with value08 from the long 55 (ternary or `if`), value08 from the short and widened after it 150/152; the key
// store written ahead of the link store 53 (leaves retail's store order); an inline other-cluster helper (ternary or `if`
// form, into a short or a long) 55/55/55; a second read of field_6 in the compare 55; the cluster on the left of the
// compare 56; a named bool then a ternary 55; inline by-value setters for link/key and cluster/portal 152 (short
// cluster) / 55 (long), one setter for all four 55 / 152; the key read into a local ahead of the link store 55 (both
// selection forms; propagated). Diagnostics (restored): one extra load/store statement between the selection and the
// link store gives retail's DX link, ECX key and `or eax, -1` sentinel (126, the stores then reorder); ahead of the
// selection it changes nothing (138). So retail has one more scratch temporary at the start of the publication block.
// Parent and reservation names 55, camera and destination names 55, selected short from shared
// side 150, ordered member receivers 55, signed parent and camera 55, bit copy return 55,
// early rectangle value 271, clipped-end recount 124. NOT kept: The 55 forms retain the
// two extra bytes and the publication schedule. The other forms grow the code.
// Widen selected short after rectangle/distance or bitset 150/150;
// narrow linkage sentinel after rectangle/distance 54. On the portal-before-cluster form:
// widen after rectangle/distance 150; shared source bitset 201; shared clipped points 41;
// shared clipped count 108. NOT kept: 41 reaches 868 bytes but reverses the retail cluster
// and portal stores and shares a point pointer retail reloads. The one-point gain leaves the
// five-byte sentinel.
// Default rectangle snapshot before linking or before the key store 272/271.
// NOT kept: both grow the frame and body.
// Carried rectangle pointer/reference 55/55, clip bounds receiver 55, clip bounds and point receiver 58, both
// carried input rectangles 55, entry or polygon input with the destination pointer 55/55, and both inputs with
// the clip output 55. NOT kept: the first publication scratches and five-byte sentinel stay different at 870
// bytes.
// Bounds template memcpy 55; byte-array bit map 55; complete clipped end index 55. On the
// short-sentinel form: template memcpy 17; byte-array map 17; scalar-pair recount 115;
// read-only point difference 17; named parent bitmap source 17. NOT kept: the 17 forms
// reach retail length with the short sentinel but retain the reordered publication,
// reversed copy setup and exchanged scratch registers in the recount.
// M3 lane 3 r290 (H2M_FAST, control 55; round 160's 17 form, key/next/portal/cluster store order, rebuilt 17 at 868 B with
// retail's key ECX, link DX, portal CX and `or eax, -1`; left: the stores' order, the copy's esi/edi set-up order and the
// recount's points ECX / count EDX for retail's EDX / ECX, the same swap as 0x173520's recount). Reading: the five-byte
// sentinel is `mov eax, -1` because EAX was last written by the 16-bit portal load; with the portal in CX the last write is
// the `movsx` and the short `or` follows. On the 17 form the recount as `pool->data_used = (next->data - pool->data) / 2 +
// next->count` 115 (878 B, cdq), with `>> 1` 42 (871 B: sar 3, but the base formed as `sub 0x6c08`); on this body the `/ 2`
// form 128 (880 B). On this body, read ahead of the link store and used at its place: the polygon distance 62 (874 B), the
// default rectangle pointer 55, the new entry's portal-bit pointer 55.
// Key and predecessor staged together 55/55, shared signed predecessor 55, bound predecessor bitmap
// array 203. On the reordered short-sentinel form: signed byte-offset recount 17, native arena origin
// 42, staged key and predecessor 17, earlier predecessor bitmap pointer 22. NOT kept: the 17 and 22
// forms reach retail length but keep the reordered publication and the exchanged recount registers.
// M3 lane 12 r172 (H2M_FAST, control 55; round 160's 17 form rebuilt, 17 at 868 B): the rectangle copy written ahead of
// the link and key stores 34 (868 B; the copy is then emitted first and the link store last); the two NONE stores first
// 34; the distance store first 49; with the copy first, all 24 orders of the link, key, cluster and portal stores, best
// 30 (868 B, same reading). The bit vector set through next->unknown2c directly 121 (on the 17 form 109); its pointer
// declared after the copy 55 (17 form 17, same code); the 64-byte vector copied as an aggregate 17 on the 17 form (same
// code); the copy through a forced-inline memcpy wrapper that sets up the source first (the form of the copy helper in
// src/unknown_1932c0.cpp) 55 / 17 (same code: `mov edi, eax` still precedes `add esi, 0x2c`). NOT kept: store orders
// are match-only.
// cluster field selection reused for list insertion 153; explicit cluster field cases 143; box-typed
// default copy 55; bound box used for default and update 55; clip output bounds member 55; recount by
// subtracting the reverse displacement 122; commit entry count from captured index 55; named clipped
// count 55.
// NOT kept: The bounds views, captured entry count and named clipped count reproduce 55. The signed-
// field selection changes the frame and removes the retail list argument lifetime. The reverse
// displacement grows to 872 bytes. The predecessor/key allocation and long sentinel encoding remain on
// the opening body.
// Read-only dequeued entry 55; allocated entry reference 55; narrow opposite endpoint update 55;
// const narrow endpoint with late widening 55; named clip result 55; native clip views for both
// inputs and output count/points 256; reservation counter postincrement after capacities 55;
// default bounds by native fields 56. NOT kept: the native clip views move the frame. The native
// bounds fields remove one byte and still load the link and key into exchanged scratch registers.
// The successful-clip publisher still widens the cluster before the key store and gives AX to the portal.
// Signed cluster from its field immediately after its store 19, after both IDs 71, or after both unset
// links 71; direct field selection 59, branch field selection 137, chained short 150, and signed branch
// join with a named predecessor or insertion short 151/151. NOT kept: the 19 form uses a one-use field
// binding and emits cluster first and key after portal, whereas retail publishes link, key, cluster,
// portal.
// M3 lane 3 r299 (H2M_FAST, control 55; round 160's key/next/portal/cluster store order rebuilt, 17). Reading of the
// publication block: the scratch registers go round EAX, ECX, EDX in evaluation order, so retail evaluates the key before
// the link, the portal before the widening, the copy's source before its destination and the entry count before the point
// difference; ours takes each pair the other way round. Two by-value forced-inline setters (link and key, cluster and
// portal) 55 (same code). 1-10, 12, 14, 16, 20, 24, 28, 32 and 40 dead initialised locals after the flags on the 17 form:
// 17 at every count; 4, 8, 12, 16 and 24 ahead of the storage pointer: 17 each (not a symbol-count state). The recount on
// the 17 form: storage through the macro at both uses 42 (871 B, the base folds to `sub 0x6c08`); the point difference
// named first 17; the count named first 17; `(data + count) - points` 106 (872 B, shl and lea); the difference stored and
// the count added by `+=` 105 (871 B); the count first with the difference cast 17; a byte-pointer difference shifted by
// 3 17; the difference or the count cast to unsigned 17/17/17; `data - (points - count)` 106; the difference, the whole
// recount (long count, short count or the entry as its argument) and the count or the count and points through
// forced-inline helpers 17 each (same code). Nothing kept.
// M3 lane 7 r220 (H2M_FAST, control 55; round 160's key/link/portal/cluster store order re-measured 17 at 868 B, with the
// two sentinel stores in field order 19). Reading of retail's block: the key is loaded (ECX) ahead of the link (DX); the
// link store goes out when EDX is taken for the default rectangle pointer and the key store when ECX is taken for the
// portal index; the selected cluster is widened only before its own store. A forced-inline by-value setter for the link and
// the key with parameters (entry, key, link) or (entry, link, key), the link passed as a short or as a long narrowed in
// the setter, the key parameter unsigned (a converting argument), or both by `const &`: 55 each (same code). A short copy
// of the dequeued value made where it is read, used for the link store, 55; the key parameter typed unsigned 55. The
// rectangle copy at each place among the six scalar stores (first to sixth; last is the order itself), for the orders
// (link, key, cluster, portal) 34 34 34 56 34 52; (key, link, portal, cluster) 34 33 32 32 28 29, copy last 17; (key,
// link, cluster, portal) 34 33 32 54 32 50, copy last 53; (link, key, portal, cluster) 34 34 34 34 30 31, copy last 19:
// none below the 17 lead (all 868 B but the 50 to 56 forms, 869 or 870 B).
// Native or positive clip status 56/56, short clip status 57; publish points through
// the clip output record 150, or use that record through rollback 256. Capture the
// bounds template before opposite-cluster selection or before clipping 55/55;
// snapshot the rectangle value before selection 152. NOT kept: the tying forms
// retain the 870-byte extent, exchanged scratch registers and long sentinel.
// M3 lane 5 r243 (reduced image, control 55; round 160's key/next/portal/cluster store order re-measured 17). Reading:
// in this block the stores follow the scratch registers' reuse (the key's ECX is reused for the portal, so the key store
// precedes the portal load); on the 17 form no single register or scheduling choice on its own goes below 17
// (diagnostic), so the store pair, the copy's ESI/EDI set-up and the recount's EDX/ECX pair are separate causes. On the 17 form: the cluster store ahead of the portal store 53 (870 B, five-byte sentinel); the
// bit-array pointer named ahead of the stores 33; the distance store ahead of the rectangle copy 53; the two sentinel
// stores swapped 19; the recount count-first through `&storage->points[0]` 17 (same code); the queue test written
// `== unknown00` with the arms swapped 22.
// Count-first recount and native successful or rollback point difference 55/55/55.
// Clipped base or count live across the bit copy 128/126, shared arena origin 275,
// immutable wide cluster 55, shared short list index 150. The key and predecessor
// allocation and long sentinel remain in the tying forms.
// Reserved pointer for recount 149, bounds 155, or both 148. Saved point start for commit 142 or both outcomes 255.
// Shared post-clip offset 235; recount through clip record 256; explicit inherited-bit assignment 55.
// NOT kept: retaining the reservation enlarges the frame, and the tied assignment still leaves the long sentinel.
// @retail 0x172840
bool __stdcall function_172840(long key, s_pool *pool, s_short_list_table *lists,
	s_ring_buffer *queue, s_polygon_cache_173520 *cache)
{
	s_point_storage_172840 *storage = POINT_STORAGE_172840(pool);
	bool result = true;
	bool pool_full = false;
	bool queue_full = false;
	bool projection_full = false;
	while (queue->unknown00 != queue->index)
	{
		long head = queue->unknown00++;
		if (queue->unknown00 == 256)
			queue->unknown00 = 0;
		long index = queue->values[head];
		s_pool_entry *entry = &pool->entries[(short)index];
		word cluster_index = entry->value08;
		s_cluster_portals_172840 const *cluster =
			&(*(s_cluster_portals_172840 **)((byte *)g_4e0348 + 0xa0))[(short)cluster_index];
		for (long portal = 0; portal < cluster->portal_count; ++portal)
		{
			long portal_index = cluster->portals[portal];
			s_projected_polygon_173520 *polygon = function_173520(portal_index, cache);
			if (polygon)
			{
				dword bit = 1 << (portal_index & 31);
				long word_index = portal_index >> 5;
				if (((dword *)entry->unknown2c)[word_index] & bit)
					continue;
				if (!(((dword *)g_4f93a4)[word_index] & bit))
					continue;
				if ((polygon->state == 1 && (polygon->field_0 & 2)) ||
					(polygon->state == 2 && (polygon->field_0 & 0x10)))
					continue;
				if (!((polygon->state == 1 && polygon->field_6 == (short)cluster_index) ||
					(polygon->state == 2 && polygon->field_8 == (short)cluster_index) ||
					(polygon->state == 3 && function_173350(pool, (short)index, (short)portal_index) == NONE)))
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
				if ((byte)function_173380((s_polygon_clip_173380 *)&polygon->bounds,
					(s_polygon_clip_173380 *)&entry->rect, (s_polygon_clip_173380 *)&next->rect))
				{
					long other_cluster = polygon->field_6 == (short)cluster_index ? polygon->field_8 : polygon->field_6;
					next->key = key;
					next->next = (short)index;
					next->unknown06 = (short)portal_index;
					next->value08 = (short)other_cluster;
					next->unknown28 = NONE;
					next->unknown0a = NONE;
					next->rect = *(s_rect4 *)g_4687dc;
					next->unknown24 = polygon->distance;
					dword *portal_bits = (dword *)next->unknown2c;
					memcpy(portal_bits, entry->unknown2c, sizeof(next->unknown2c));
					portal_bits[word_index] |= bit;
					long const &count = next->count;
					storage->used = ((point2f *)next->data - storage->points) + count;
					function_11f5f0((box2f *)&next->rect, (point2f *)next->data, next->count);
					function_173b00(lists, (short)other_cluster, (short)new_index);
					if ((queue->index + 1) % 256 != queue->unknown00)
						function_173b60(queue, (short)new_index);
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

// score 3 (was 3): the same sort_4byte call as function_1733e0: retail computes &scratch in edx, then `lea ecx` for
// the order array, then `push edx`; ours uses ecx for &scratch and pushes it first. Tried: locals for the order
// pointer, the count, the unused pointer, any combination (no change); dropping the block around `scratch` (42).
// Permuter (25 min on r621, about 1150 variants): nothing below 3.
// @retail 0x173130
void __stdcall function_173130(long camera_count, byte *cameras, long cluster_index,
	s_view_collection_1733e0 *collection)
{
	s_pool pool;
	s_polygon_cache_173520 cache;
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
		byte *geometry = (byte *)g_4e0348;
		for (long group = 0; group < camera_count; ++group)
		{
			byte *camera = cameras + group * 0x1bc;
			cache.geometry = (s_polygon_cache_173520::s_geometry *)geometry;
			cache.planes = *(s_polygon_context_173910::s_planes **)(geometry + 0x18);
			cache.view = camera;
			memset(cache.visited, 0, ((*(long *)(geometry + 0x5c) + 31) >> 5) * sizeof(dword));
			memset(lists.used, 0, ((*(long *)(geometry + 0x9c) + 31) >> 5) * sizeof(dword));
			pool.count = 0;
			pool.data_used = 0;
			cache.point_count = 0;
			cache.field_c_8.i = 0.0f;
			cache.field_c_8.j = 0.0f;
			cache.field_c_8.k = -1.0f;
			cache.field_c_8.d = 0.0f;
			queue.unknown00 = 0;
			short index = function_172bb0(&pool, (s_pool_source *)camera, (short)cluster_index, group);
			function_173b00(&lists, (short)cluster_index, index);
			queue.index = 1;
			queue.values[0] = index;
			function_172840(group, &pool, &lists, &queue, &cache);
			function_172c70((s_pool_lists *)&lists, &pool);
			function_1730a0((s_pool_lists *)&lists, &pool, cluster_map, cameras, group, collection);
		}
	}
	{
		c_array_sorter sorter;
		sorter.sort_4byte(collection->order, collection->cluster_count, function_134950, collection);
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
struct s_collision_result_1697c0;
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);

// Matches with the collision flags as an unsigned long declared before `result` (found by the permuter). The
// start then arrives in EAX, the end in ESI and `narrow` in DL, as retail's callers 0x171830 and 0x16ebf0 set them
// up (ret 4). Before (19), narrow stayed on the stack and the end came in EDX; `long narrow` gave 14, other spellings
// of the flag, the result and the direction 19-42.
// @retail 0x171d00
bool function_171d00(point3f const *start, point3f const *end, real *fraction, bool narrow)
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
    if (function_1697c0(flags, start, &direction, NONE, NONE,
        (s_collision_result_1697c0 *)&collision))
    {
        *fraction = collision.fraction;
        result = true;
    }
    return result;
}

struct s_camera_cluster_171830
{
	byte field_0[0x70];
	byte reference;
	byte field_71[0xb0 - 0x71];
};

struct s_camera_reference_171830
{
	short field_0;
	short index;
	plane3f plane;
	byte field_14[4];
};

/* Keeps the follow camera clear of geometry: traces from the point back along forward, samples four offsets beside
   the centre, bisects towards the clear side and scales *distance by the clear fraction.
   The parameter order is the one this body needs. Retail forms the depth sum once, unnamed, and multiplies it by
   forward->i from memory with the depth on the left (0x171906), by forward->j with the load on the left and by
   forward->k in place; the compiler orders a product's sides by rank, and a read through a parameter ranks by the
   parameter's place in the list, so the depth comes first in the i row only with forward declared after distance.
   The call in 0x170fd0 keeps retail's set-up (forward in ECX, up in EAX; point, distance and offset pushed).
   The grouped call result and the grouped products below are part of the match: the compiler numbers each grouped
   float expression, and the classes of the forward and up reads (which side of each product loads first) follow
   that count. */
// @retail 0x171830
void function_171830(point3f const *point, real *distance, vector3f const *forward, vector3f const *up, real offset)
{
	real center_fraction = 1.0f;
	s_location location;
	function_11bed0(&location, point);
	bool narrow = false;
	if (location.cluster_index != NONE)
	{
		byte *geometry = (byte *)g_4e0348;
		s_camera_cluster_171830 *clusters = *(s_camera_cluster_171830 **)(geometry + 0xa0);
		s_camera_cluster_171830 *cluster = &clusters[location.cluster_index];
		if (cluster->reference != 0xff)
		{
			s_camera_reference_171830 *entry =
				&(*(s_camera_reference_171830 **)(geometry + 0x68))[cluster->reference & 0x7f];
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
	/* the camera sits behind the point, along the view's forward vector
	   (retail: ecx, kept in edi, scales the distance at 0x171909-0x171911);
	   the samples beside it go along up (eax, kept in ebx) and up x forward.
	   With forward and up the other way round the ray went straight down from
	   a vehicle's camera marker into the vehicle, and the follow camera was
	   pulled in to the hood */
	vector3f back;
	back.i = 0.0f - ((*distance + offset) * forward->i);
	back.j = 0.0f - ((*distance + offset) * forward->j);
	back.k = 0.0f - ((*distance + offset) * forward->k);
	point3f center;
	center.x = point->x + back.i;
	center.y = point->y + back.j;
	center.z = point->z + back.k;
	function_171d00(point, &center, &center_fraction, narrow);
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
		if (function_1697c0(flags, point, &direction, NONE, NONE,
			(s_collision_result_1697c0 *)&collision) && collision.fraction < best_fraction)
		{
			best_fraction = collision.fraction;
			best_offset = displacement;
			best_sign = sign;
		}
	}
	real fraction;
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
			bool hit = function_171d00(point, &target, &found_fraction, narrow);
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

void function_3f500(long cluster_index);
double g_45e4c8 = -3.4028234663852886e+38;

/* the point (or vector) scaled by the matrix's scale, when it is not 1, then carried by its axes */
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

// Publishes one user's camera: clamps the motion channels, follows the attached matrix, keeps the view clear of
// geometry and updates the view's cluster.
// @retail 0x170fd0
void __stdcall function_170fd0(long user_index)
{
	s_motion_channels_1701f0 *state = (s_motion_channels_1701f0 *)g_4e9bd4 + user_index;
	point3f position = *(point3f *)&state->current[0];
	transform4x3f const *matrix = &state->matrix;
	real distance;
	if (0.0f > state->current[8]) distance = 0.0f;
	else if (state->current[8] > 3.4028235e38f) distance = 3.4028235e38f;
	else distance = state->current[8];
	vector3f *up = (vector3f *)&state->current[13];
	vector3f *forward = (vector3f *)&state->current[10];
	if (!function_a74c0(forward, up))
	{
		*forward = *g_4687a8;
		*up = *g_4687b0;
	}
	real field_of_view;
	if (g_54e858 > state->current[9]) field_of_view = g_54e858;
	else if (state->current[9] > g_54e85c) field_of_view = g_54e85c;
	else field_of_view = state->current[9];
	state->current[9] = field_of_view;
	if (-50000.0f > position.x) position.x = -50000.0f;
	else if (position.x > 50000.0f) position.x = 50000.0f;
	if (-50000.0f > position.y) position.y = -50000.0f;
	else if (position.y > 50000.0f) position.y = 50000.0f;
	if (-50000.0f > position.z) position.z = -50000.0f;
	else if (position.z > 50000.0f) position.z = 50000.0f;
	if (0.0f > distance) distance = 0.0f;
	else if (distance > g_54e860) distance = g_54e860;
	vector2f direction;
	direction.i = forward->i;
	direction.j = state->current[11];
	normalize2d_fast(&direction);
	position.x += state->current[4] * direction.j + state->current[3] * direction.i;
	position.y = state->current[3] * direction.j - state->current[4] * direction.i + position.y;
	position.z = state->current[5] + position.z;
	vector3f *view_forward = &state->view.forward;
	state->view.forward = *(vector3f *)&state->current[10];
	state->view.unknown14.i = 0.0f - state->first_derivative[0];
	state->view.unknown14.j = 0.0f - state->first_derivative[1];
	state->view.unknown14.k = 0.0f - state->first_derivative[2];
	vector3f *view_up = &state->view.up;
	state->view.up = *(vector3f *)&state->current[13];
	state->view.field_of_view = field_of_view;
	state->view.scale_x = state->current[6];
	state->view.scale_y = state->current[7];
	state->view.aspect = 1.33333337f;
	function_171d90(&state->view);
	if (state->follow_matrix)
	{
		follow_matrix_point(matrix, &position);
		follow_matrix_vector(&state->matrix, &state->view.unknown14);
		follow_matrix_vector(&state->matrix, view_forward);
		follow_matrix_vector(&state->matrix, view_up);
		vector3f const *translation = &state->translation;
		vector3f *view_motion = &state->view.unknown14;
		vector3f_add(view_motion, translation, &state->view.unknown14);
	}
	if (!(state->flags & 0x10) && distance != 0.0f)
		function_171830(&position, &distance, view_forward, view_up, 0.02f);
	state->view.position.x = position.x - state->view.forward.i * distance;
	state->view.position.y = position.y - state->view.forward.j * distance;
	state->view.position.z = position.z - state->view.forward.k * distance;
	/* the same ternary clamp as function_172520: retail keeps the value in a register and stores it once */
	PLACEMENT_CLAMP_172520(state->view.position.x, -50000.0f, 50000.0f);
	PLACEMENT_CLAMP_172520(state->view.position.y, -50000.0f, 50000.0f);
	PLACEMENT_CLAMP_172520(state->view.position.z, -50000.0f, 50000.0f);
	s_location location;
	function_11bed0(&location, &state->view.position);
	if (location.cluster_index != NONE)
	{
		if (location.cluster_index != state->view.location.cluster_index)
		{
			long new_cluster = location.cluster_index;
			if (new_cluster >= 0 && new_cluster < *(long *)((byte *)g_4e0348 + 0x9c))
				function_3f500(new_cluster);
		}
		state->view.location = location;
	}
	long player_index = NONE;
	if (user_index != NONE)
		player_index = g_4e8c20->entries[user_index];
	byte *player = g_4e8c24->data + (player_index & 0xffff) * 0x21c;
	if (*(long *)(player + 0x2c) == NONE && !(player[2] & 8) && *g_510c70 == g_4686c4)
	{
		long cluster_index = g_510c70[user_index + 1];
		if (cluster_index >= 0 && cluster_index < *(long *)((byte *)g_4e0348 + 0x9c))
			function_3f500(cluster_index);
	}
	/* the cast keeps 0.05f a float constant (retail: fld dword); the global holds -FLT_MAX, so this never fires */
	if ((real)fabs(g_45e4c8) < 0.05f)
		state->view.position.z -= 3.4028235e38f;
}
