// @flags /O2 /Ob1 /arch:SSE /Gr
/* PARTICLE_LOCATIONS.CPP: the particle locations (g_particle_location_pool) and the particle
   emitters chained to each (g_particle_emitter_pool) */

#include "base_definitions.h"
#include "frame_storage.h"
#include "real_math_types.h"
#include "data_array.h"
#include "globals.h"
#include "vector_products.h"

extern s_record_pool *g_particle_pool;
extern s_record_pool *g_particle_emitter_pool;
extern s_record_pool *g_particle_location_pool;

/* the particle emitters (0x4c bytes each): the particles each one owns
   (g_particle_pool) are chained from it */
struct s_particle_emitter_datum
{
	short salt;
	word particle_count;
	long first_particle_index;
	long next_index;
	real unknown0c;
	byte unknown10[0x4c - 0x10];
};

/* the particle locations (0x34 bytes each) */
struct s_particle_location_datum
{
	short salt;
	byte unknown02;
	byte random;
	union
	{
		struct
		{
			long first_emitter_index;
			long last_emitter_index;
			long next_index;
		};
		long link_indices[3];
	};
	point3f position;
	real distance_fade;
	vector3f vector;
	real bounds_radius;
	dword last_visible_frame;
};

dword g_render_frame_number;

/* the particles (0x40 bytes each) */
struct s_particle_datum
{
	short salt;
	word unknown02;
	long next_index;
	byte unknown08[0x40 - 0x08];
};

/* deletes the particles of an emitter */
// @retail 0x2483b0
void particle_emitter_clear_particles(s_particle_emitter_datum *emitter)
{
	long index = emitter->first_particle_index;
	if (index != NONE)
	{
		long next;
		do
		{
			next = ((s_particle_datum *)g_particle_pool->data)[index & 0xffff].next_index;
			record_pool_release(g_particle_pool, index);
			index = next;
		} while (next != NONE);
	}
	emitter->particle_count = 0;
	emitter->first_particle_index = NONE;
}

PRIVATE __forceinline void particle_emitter_list_append(s_particle_emitter_datum *arg_0, long *arg_1, long *arg_2, s_record_pool *arg_3, long arg_4)
{
	long const &ordinal = (arg_0 - (s_particle_emitter_datum *)arg_3->data);
	long local_0 = (arg_4 << 16) | ordinal;
	arg_0->next_index = NONE;
	if (*arg_1 == NONE)
		*arg_1 = local_0;
	if (*arg_2 != NONE)
		((s_particle_emitter_datum *)arg_3->data)[*arg_2 & 0xffff].next_index = local_0;
	*arg_2 = local_0;
}

PRIVATE __forceinline void particle_location_list_append(s_particle_location_datum *arg_0, long *arg_1, long *arg_2, s_record_pool *arg_3, long arg_4)
{
	long const &ordinal = (arg_0 - (s_particle_location_datum *)arg_3->data);
	long local_0 = (arg_4 << 16) | ordinal;
	arg_0->next_index = NONE;
	if (*arg_1 == NONE)
		*arg_1 = local_0;
	if (*arg_2 != NONE)
		((s_particle_location_datum *)arg_3->data)[*arg_2 & 0xffff].next_index = local_0;
	*arg_2 = local_0;
}

// Adds an emitter from the global pool to the end of the emitter list at a location.
// @retail 0x2483f0
void particle_location_link_emitter(s_particle_emitter_datum *emitter, long *first_index, long *last_index)
{
	long local_0 = *(short const volatile *)&emitter->salt;
	particle_emitter_list_append(emitter, first_index, last_index, g_particle_emitter_pool, local_0);
}

// Adds a location from the global pool to the end of the particle system location list.
// @retail 0x248d90
void particle_system_link_location(s_particle_location_datum *particle_location, long *first_index, long *last_index)
{
	long local_0 = *(short const volatile *)&particle_location->salt;
	particle_location_list_append(particle_location, first_index, last_index, g_particle_location_pool, local_0);
}

/* the frame a particle system is drawn in */
struct s_particle_frame
{
	byte unknown00[0x10];
	matrix3x3 rotation;
	point3f position;
};

/* the offset of first person particles: a point, then a forward and an up
   vector */



matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);

static inline void particle_cross_product3d(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - b->j * a->k;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

/* the rotation and position a particle system is drawn at: its own, or
   moved by the first person offset */
// @retail 0x248450
void particle_get_draw_transform(matrix3x3 *rotation, s_particle_frame const *frame, point3f *position, matrix3x3 const **rotation_result, point3f const **position_result, bool field_b4)
{
	if (field_b4)
	{
		matrix3x3 offset;

		*rotation = frame->rotation;
		*position = frame->position;
		offset.forward = g_frame_storage.camera.forward;
		particle_cross_product3d(&g_frame_storage.camera.up, &g_frame_storage.camera.forward, &offset.left);
		offset.up = g_frame_storage.camera.up;
		matrix3x3_concatenate(&offset, rotation, rotation);

		vector3f_rotate_into_axes(&offset, (vector3f const *)position, (vector3f *)position);
		position->x += g_frame_storage.camera.position.x;
		position->y += g_frame_storage.camera.position.y;
		position->z += g_frame_storage.camera.position.z;

		*rotation_result = rotation;
		*position_result = position;
	}
	else
	{
		*rotation_result = &frame->rotation;
		*position_result = &frame->position;
	}
}

/* a new particle location at the origin */
// Matches once g_render_frame_number is treated as address-taken (cloth_get_wind reads it through its address, as retail
// reloads it there): the frame-count load then stays below the float stores.
// @retail 0x248620
long particle_location_create()
{
	long location_index = record_pool_allocate(g_particle_location_pool);

	if (location_index != NONE)
	{
		s_particle_location_datum *particle_location = &((s_particle_location_datum *)g_particle_location_pool->data)[location_index & 0xffff];

		for (long link_index = 0; link_index < 3; link_index++)
			particle_location->link_indices[link_index] = NONE;
		particle_location->position = *g_real_math_origin3d;
		*(point3f *)&particle_location->vector = *g_real_math_origin3d;
		particle_location->bounds_radius = 0.5f;
		particle_location->distance_fade = 1.0f;
		particle_location->last_visible_frame = g_render_frame_number;
		particle_location->random = (byte)random_index(&g_random_seeds->seed, 0xff);
	}

	return location_index;
}

/* deletes a particle location with its emitters */
// @retail 0x2486e0
void __stdcall particle_location_delete(long particle_location_index)
{
	s_particle_location_datum *particle_location = &((s_particle_location_datum *)g_particle_location_pool->data)[particle_location_index & 0xffff];
	long emitter_index = particle_location->first_emitter_index;

	if (emitter_index != NONE)
	{
		s_record_pool *data = g_particle_emitter_pool;
		long next_index;

		do
		{
			next_index = ((s_particle_emitter_datum *)data->data)[emitter_index & 0xffff].next_index;
			particle_emitter_clear_particles(&((s_particle_emitter_datum *)data->data)[emitter_index & 0xffff]);
			record_pool_release(data, emitter_index);
			emitter_index = next_index;
		} while (next_index != NONE);
	}

	record_pool_release(g_particle_location_pool, particle_location_index);
}

/* the particles of a location's emitters */
// @retail 0x248d50
long particle_location_count_particles(s_particle_location_datum *particle_location)
{
	long emitter_index = particle_location->first_emitter_index;
	long count = 0;

	if (emitter_index != NONE)
	{
		s_particle_emitter_datum *emitters = (s_particle_emitter_datum *)g_particle_emitter_pool->data;

		do
		{
			s_particle_emitter_datum *emitter = &emitters[emitter_index & 0xffff];

			count += emitter->particle_count;
			emitter_index = emitter->next_index;
		} while (emitter_index != NONE);
	}

	return count;
}

/* the fade of something drawn between two distances: in over the first
   range, out over the last */
struct s_distance_fade
{
	byte unknown00[0x18];
	real near_distance;
	real near_fade_range;
	real near_fade_scale;
	real far_distance;
	real far_fade_range;
	real far_fade_scale;
};

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

struct s_particle_fade_settings
{
	byte unknown00[5];
	bool fade_disabled;
};

// Computes the near and far fade factor for a viewing distance or returns one when fading is disabled.
// @retail 0x249bb0
real particle_get_distance_fade(s_distance_fade const *fade, real distance)
{
	s_particle_fade_settings *globals = (s_particle_fade_settings *)g_cutscene_globals;
	real result = 0.0f;

	if (globals && globals->fade_disabled)
	{
		result = 1.0f;
	}
	else if (distance > fade->near_distance && fade->far_distance > distance)
	{
		if (fade->near_fade_range + fade->near_distance > distance)
			result = (distance - fade->near_distance) * fade->near_fade_scale;
		else if (distance > fade->far_distance - fade->far_fade_range)
			result = (fade->far_distance - distance) * fade->far_fade_scale;
		else
			result = 1.0f;
	}

	return result;
}
