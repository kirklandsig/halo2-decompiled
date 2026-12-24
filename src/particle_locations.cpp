// @flags /O2 /Ob1 /arch:SSE /Gr
/* The places where a particle system emits (g_particle_location_pool) and the emitters chained to each of
   them (g_particle_emitter_pool): creating, linking, counting and deleting them, where their particles are
   drawn, and how they fade with distance. */

#include "base_definitions.h"
#include "frame_storage.h"
#include "real_math_types.h"
#include "data_array.h"
#include "globals.h"
#include "vector_products.h"

extern s_record_pool *g_particle_pool;
extern s_record_pool *g_particle_emitter_pool;
extern s_record_pool *g_particle_location_pool;

/* a particle emitter; the particles it owns (g_particle_pool) are chained from it */
struct s_particle_emitter_datum
{
	short salt;
	word particle_count;
	long first_particle_index;
	long next_index;
	real unknown0c;
	byte unknown10[0x4c - 0x10];
};

/* A particle location. random is a value of its own from 0 to 254 that particle properties can use; vector is
   the center of the sphere around its particles and bounds_radius the radius of that sphere. */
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

/* a particle, as far as its place in the emitter's chain */
struct s_particle_datum
{
	short salt;
	word unknown02;
	long next_index;
	byte unknown08[0x40 - 0x08];
};

/* Releases all particles of an emitter without starting their death effects. */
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

/* Puts an emitter at the end of a list. Its index is made of the salt and its place in the pool. */
PRIVATE __forceinline void particle_emitter_list_append(s_particle_emitter_datum *emitter, long *first_index, long *last_index, s_record_pool *pool, long salt)
{
	long const &ordinal = (emitter - (s_particle_emitter_datum *)pool->data);
	long emitter_index = (salt << 16) | ordinal;
	emitter->next_index = NONE;
	if (*first_index == NONE)
		*first_index = emitter_index;
	if (*last_index != NONE)
		((s_particle_emitter_datum *)pool->data)[*last_index & 0xffff].next_index = emitter_index;
	*last_index = emitter_index;
}

/* the same for a particle location */
PRIVATE __forceinline void particle_location_list_append(s_particle_location_datum *particle_location, long *first_index, long *last_index, s_record_pool *pool, long salt)
{
	long const &ordinal = (particle_location - (s_particle_location_datum *)pool->data);
	long location_index = (salt << 16) | ordinal;
	particle_location->next_index = NONE;
	if (*first_index == NONE)
		*first_index = location_index;
	if (*last_index != NONE)
		((s_particle_location_datum *)pool->data)[*last_index & 0xffff].next_index = location_index;
	*last_index = location_index;
}

// Adds an emitter to the end of a location's list. The volatile read here and in
// particle_system_link_location is written this way to match the original's code.
// @retail 0x2483f0
void particle_location_link_emitter(s_particle_emitter_datum *emitter, long *first_index, long *last_index)
{
	long emitter_salt = *(short const volatile *)&emitter->salt;
	particle_emitter_list_append(emitter, first_index, last_index, g_particle_emitter_pool, emitter_salt);
}

// Adds a location to the end of a particle system's list.
// @retail 0x248d90
void particle_system_link_location(s_particle_location_datum *particle_location, long *first_index, long *last_index)
{
	long location_salt = *(short const volatile *)&particle_location->salt;
	particle_location_list_append(particle_location, first_index, last_index, g_particle_location_pool, location_salt);
}

/* a particle emitter, as far as the place it has in the world or relative to the camera */
struct s_particle_frame
{
	byte unknown00[0x10];
	matrix3x3 rotation;
	point3f position;
};

matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);

static inline void particle_cross_product3d(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - b->j * a->k;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

/* Gives the rotation and position that an emitter's particles are drawn with. field_b4 is true for a first
   person model: the emitter's place is then relative to the camera, so it is worked out in rotation and
   position and the results point there. Otherwise the results point at the emitter's own values. */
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

/* Creates a particle location at the origin with no emitters, fully visible, and gives its index, or NONE
   when the pool is full. */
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

/* Releases a particle location with its emitters and their particles. It does not take the location out of
   its particle system's list. */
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

/* how many particles the emitters of a location have together */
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

/* A particle system definition, as far as its fade: in over the range after the near distance, out over the
   range before the far distance. A scale is what the depth inside its range is multiplied by. */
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

/* the cutscene state; fade_disabled is its flag that a cutscene is playing */
struct s_particle_fade_settings
{
	byte unknown00[5];
	bool fade_disabled;
};

// How visible particles are at a distance: 0 outside the near and far distances, 1 between the two fade
// ranges. While a cutscene plays it is always 1.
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
