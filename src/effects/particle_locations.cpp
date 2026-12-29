// @flags /O2 /Ob1 /arch:SSE /Gr
/* Creates and deletes the locations where a particle system emits (g_particle_location_pool).
   Links locations to systems and emitters (g_particle_emitter_pool) to locations.
   Counts and releases particles, finds their drawing transform and computes their fade with distance.
   particle_location_emission.cpp creates the emitters that the system's definition lists.
   particle_spawning.cpp creates a missing first emitter when it emits a particle at a given point. */

#include "data_array.h"
#include "frame_storage.h"
#include "vector_products.h"
#include "particle_locations.h"
#include "effects.h"
#include "record_pool.h"
#include "matrix_products.h"
#include "cutscene_state.h"

#define k_particle_location_initial_radius 0.5f

enum
{
	k_particle_location_random_range = 0xff,
};

// The renderer advances this counter once per frame. A new particle location counts as visible
// in the frame that creates it.
dword g_render_frame_number;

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
			next = DATUM(g_particle_pool, s_particle_datum, index)->next_index;
			record_pool_release(g_particle_pool, index);
			index = next;
		} while (next != NONE);
	}
	emitter->particle_count = 0;
	emitter->first_particle_index = NONE;
}

/* Puts an emitter at the end of a list. Both append functions combine the slot number
   in the low 16 bits of the index with a salt in the high 16 bits. The salt lets a lookup
   detect an index left over from an earlier use of the slot. */
PRIVATE __forceinline void particle_emitter_list_append(s_particle_emitter_datum *emitter,
	long *first_index, long *last_index, s_record_pool *pool, long salt)
{
	long const &ordinal = (emitter - (s_particle_emitter_datum *)pool->data);
	long emitter_index = (salt << k_record_pool_salt_shift) | ordinal;
	emitter->next_index = NONE;
	if (*first_index == NONE)
		*first_index = emitter_index;
	if (*last_index != NONE)
		DATUM(pool, s_particle_emitter_datum, *last_index)->next_index = emitter_index;
	*last_index = emitter_index;
}

PRIVATE __forceinline void particle_location_list_append(s_particle_location_datum *particle_location,
	long *first_index, long *last_index, s_record_pool *pool, long salt)
{
	long const &ordinal = (particle_location - (s_particle_location_datum *)pool->data);
	long location_index = (salt << k_record_pool_salt_shift) | ordinal;
	particle_location->next_index = NONE;
	if (*first_index == NONE)
		*first_index = location_index;
	if (*last_index != NONE)
		DATUM(pool, s_particle_location_datum, *last_index)->next_index = location_index;
	*last_index = location_index;
}

// Adds an emitter to the end of a location's list.
// Both link functions read the salt through a volatile pointer to match the original's code.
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

// Computes the cross product of first and second. The factors stay in this order to match the original's code.
// cross3f reverses two products.
static inline void particle_cross_product3d(vector3f const *first, vector3f const *second, vector3f *result)
{
	result->i = first->j * second->k - second->j * first->k;
	result->j = first->k * second->i - first->i * second->k;
	result->k = first->i * second->j - first->j * second->i;
}

/* Sets rotation_result and position_result to point to the emitter's rotation and position in world space.
   For first person models (for_first_person), it converts the camera-relative transform into the caller's
   rotation and position and points the results there. Otherwise they point to the emitter's own transform. */
// @retail 0x248450
void particle_get_draw_transform(matrix3x3 *rotation, s_particle_emitter_datum const *emitter, point3f *position,
	matrix3x3 const **rotation_result, point3f const **position_result, bool for_first_person)
{
	if (for_first_person)
	{
		matrix3x3 camera_rotation;

		*rotation = emitter->rotation;
		*position = emitter->position;
		camera_rotation.forward = g_frame_storage.camera.forward;
		particle_cross_product3d(&g_frame_storage.camera.up, &g_frame_storage.camera.forward, &camera_rotation.left);
		camera_rotation.up = g_frame_storage.camera.up;
		matrix3x3_concatenate(&camera_rotation, rotation, rotation);

		vector3f_rotate_into_axes(&camera_rotation, (vector3f const *)position, (vector3f *)position);
		position->x += g_frame_storage.camera.position.x;
		position->y += g_frame_storage.camera.position.y;
		position->z += g_frame_storage.camera.position.z;

		*rotation_result = rotation;
		*position_result = position;
	}
	else
	{
		*rotation_result = &emitter->rotation;
		*position_result = &emitter->position;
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
		s_particle_location_datum *particle_location = DATUM(g_particle_location_pool, s_particle_location_datum, location_index);

		for (long link_index = 0; link_index < (long)NUMBEROF(particle_location->link_indices); link_index++)
			particle_location->link_indices[link_index] = NONE;
		particle_location->position = *g_real_math_origin3d;
		particle_location->bounds_center = *g_real_math_origin3d;
		particle_location->bounds_radius = k_particle_location_initial_radius;
		particle_location->distance_fade = 1.0f;
		particle_location->last_visible_frame = g_render_frame_number;
		particle_location->random = (byte)random_index(&g_random_seeds->local_seed, k_particle_location_random_range);
	}

	return location_index;
}

/* Releases a particle location with its emitters and their particles. It does not take the location out of
   its particle system's list. */
// @retail 0x2486e0
void __stdcall particle_location_delete(long particle_location_index)
{
	s_particle_location_datum *particle_location =
		DATUM(g_particle_location_pool, s_particle_location_datum, particle_location_index);
	long emitter_index = particle_location->first_emitter_index;

	if (emitter_index != NONE)
	{
		s_record_pool *emitter_pool = g_particle_emitter_pool;
		long next_index;

		do
		{
			next_index = DATUM(emitter_pool, s_particle_emitter_datum, emitter_index)->next_index;
			particle_emitter_clear_particles(DATUM(emitter_pool, s_particle_emitter_datum, emitter_index));
			record_pool_release(emitter_pool, emitter_index);
			emitter_index = next_index;
		} while (next_index != NONE);
	}

	record_pool_release(g_particle_location_pool, particle_location_index);
}

/* Sums the emitters' stored counts without walking their particle lists. */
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
			s_particle_emitter_datum *emitter = &emitters[emitter_index & k_record_pool_index_mask];

			count += emitter->particle_count;
			emitter_index = emitter->next_index;
		} while (emitter_index != NONE);
	}

	return count;
}

// Returns particle visibility at the distance from the camera in world units, adjusted for zoom
// by the caller. Visibility is 0 at or beyond the near and far limits
// and 1 between the two fade ranges. While a cutscene plays it is always 1.
// @retail 0x249bb0
real particle_get_distance_fade(s_effect_particle_system_definition const *definition, real distance)
{
	s_cutscene_globals *cutscene = g_cutscene_globals;
	real result = 0.0f;

	if (cutscene && cutscene->is_playing)
	{
		result = 1.0f;
	}
	else if (distance > definition->near_distance && definition->far_distance > distance)
	{
		if (definition->near_fade_range + definition->near_distance > distance)
			result = (distance - definition->near_distance) * definition->near_fade_scale;
		else if (distance > definition->far_distance - definition->far_fade_range)
			result = (definition->far_distance - distance) * definition->far_fade_scale;
		else
			result = 1.0f;
	}

	return result;
}
