// @flags /O2 /arch:SSE /Gr
#include "cluster_mask_storage.h"
#include "view_context_storage.h"
/* PARTICLE_SIMULATION_AND_RENDERING.CPP: the particle systems effects start (g_particle_system_pool) and
   their particles, emitters and locations */

#include "base_definitions.h"
#include "bit_vector.h"
#include "visibility_storage.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "globals.h"
#include "data_array.h"
#include "effects.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "matrix_transform.h"
#include <xtl.h>
#include "particle_properties.h"

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

struct s_particle_bsp_leaf
{
	short cluster_index;
	byte unknown02[6];
};

struct s_particle_bsp_view
{
	byte unknown00[0x30];
	s_particle_bsp_leaf *leaves;
};

void __stdcall particle_location_delete(long particle_location_index);
long particle_location_create(void); /* particle_locations.cpp */
void particle_system_link_location(s_particle_location_datum *particle_location, long *first_index, long *last_index);
long particle_location_count_particles(s_particle_location_datum *particle_location);
void particle_location_update_emitters(s_particle_location_datum *particle_location, bool field_b4, real unknown, s_particle_system_datum *particle_system, real *values, transform4x3f const *matrix);
real particle_get_property_input(long index, void *a, void *b, void const *c);
bool effect_has_free_event_slot(long effect_index);
void effect_add_event_slot(long effect_index, long unknown0, long unknown4);
color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color3f(const color3f *color);

/* the last time particle systems ran out */
long g_particle_pool_exhausted_time = -1000;
void effect_remove_event_slot(long effect_index, long value);
void particle_system_clear_locations(s_particle_system_datum *particle_system);
bool particle_system_advance_tree(s_particle_system_datum *particle_system, real dt);
void effect_remove_particle_system(long effect_index, long particle_system_index);

struct s_particle_sort_record
{
	long field_0;
	byte material_variant;
	byte group;
	short subkey;
	short vertex_shader_variant;
	short field_a;
	long geometry_key;
	long shader_block;
	long shader_context;
};

// Looks up the requested shader pass and fills its particle sort record.
// @retail 0x173cb0
bool __stdcall particle_fill_sort_record(long tag_index, long unused, long first, long second, long third, short value, s_particle_sort_record *output)
{
	/* This callback is passed at 0x1748f2 with all seven arguments on the stack. */
	long const *tag_argument = &tag_index;
	long const *unused_argument = &unused;
	long const *first_argument = &first;
	long const *second_argument = &second;
	long const *third_argument = &third;
	short const *value_argument = &value;
	s_particle_sort_record *const *output_argument = &output;
	tag_index = *tag_argument;
	unused = *unused_argument;
	first = *first_argument;
	second = *second_argument;
	third = *third_argument;
	value = *value_argument;
	output = *output_argument;
	long const *reference;
	dword group = TAG_GROUP(tag_index);
	if (group == 0x5052544d || group == 'prt3')
		reference = particle_get_tag_interface(tag_index)->particle_get_material_parameters();
	else
		reference = *(long const **)(g_tag_instances[tag_index & 0xffff].bytes + 0x24);
	byte *definition = g_tag_instances[*reference & 0xffff].bytes;
	byte *table = *(byte **)(definition + 0x5c);
	word *entries = *(word **)(table + 4);
	long index = (entries[first * 5] & 0x1ff) + second;
	word *indices = *(word **)(table + 0xc);
	index = (indices[index] & 0x1ff) + third;
	byte *items = *(byte **)(table + 0x14);
	long item_tag = *(long *)(items + index * 10 + 4);
	byte *item = g_tag_instances[item_tag & 0xffff].bytes;
	s_particle_sort_record *out = output;
	out->shader_block = (*(long **)(item + 0x20))[1];
	out->group = 3;
	out->material_variant = 0;
	out->vertex_shader_variant = 7;
	out->shader_context = 0;
	out->subkey = value;
	out->geometry_key = NONE;
	return true;
}

bool cluster_contains_fog(long cluster_index, long value);
void fog_set_vertex_constants(bool enabled);

#pragma optimize("p", on)
// Draws a particle location with fog adjusted for the system cluster and restores the view fog.
// @retail 0x174f80
void particle_system_draw_with_cluster_fog(s_particle_system_datum *system, void *a, void *b, void *c)
{
	c_particle_tag_interface *definition = particle_get_tag_interface(system->particle_system_lookup_source_block()->tag_index);
	bool enabled = cluster_contains_fog(system->location.cluster_index, g_render_view_storage.view_context.planar_fog_index);
	if (!enabled)
		fog_set_vertex_constants(false);
	definition->render(system, a, b, c);
	if (!enabled)
	{
		real divisor = 0.0001f > g_render_view_storage.view_context.planar_fog_depth ? 0.0001f : g_render_view_storage.view_context.planar_fog_depth;
		real reciprocal = 1.0f / divisor;
		real value = 0.0f - g_render_view_storage.view_context.fog_plane_distance * reciprocal;
		real constants[4];
		constants[0] = value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
		constants[1] = 0.0f;
		constants[2] = g_render_view_storage.view_context.primary_fog_intensity;
		constants[3] = g_render_view_storage.view_context.planar_fog_intensity;
		D3DDevice_SetVertexShaderConstant(-81, constants, 1);
	}
}
#pragma optimize("", on)

struct s_particle_render_request
{
	s_particle_system_datum *system;
	s_particle_location_datum *location;
};

// Draws the system and location saved in a transparent queue entry.
// @retail 0x173c90
void __stdcall particle_on_transparent_draw(s_particle_render_request const *request)
{
	s_particle_render_request const *const *argument = &request;
	request = *argument;
	particle_system_draw_with_cluster_fog(request->system, request->location, (void *)15, 0);
}

// Draws every location of the queued system for the requested material pass.
// @retail 0x173d80
void __stdcall particle_system_on_material_draw(long a, long b, long c, void *first, void *second, long system_index, void *unused)
{
	long const *a_argument = &a;
	long const *b_argument = &b;
	long const *c_argument = &c;
	void *const *unused_argument = &unused;
	a = *a_argument;
	b = *b_argument;
	c = *c_argument;
	unused = *unused_argument;
	void *const *first_argument = &first;
	void *const *second_argument = &second;
	long const *index_argument = &system_index;
	first = *first_argument;
	second = *second_argument;
	system_index = *index_argument;
	s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, system_index);
	long index = system->location_index;
	while (index != NONE)
	{
		s_particle_location_datum *location = DATUM(g_particle_location_pool, s_particle_location_datum, index);
		particle_system_draw_with_cluster_fog(system, location, first, second);
		index = location->next_index;
	}
}

// Reports whether the system uses the sky scale for its emitters and particles.
// @retail 0x173b90
long particle_system_is_in_sky(s_particle_system_datum *particle_system)
{
	return particle_system->is_in_sky;
}

// Allocates the pools for particle systems, particles, emitters and locations.
// @retail 0x173de0
void particle_allocate_pools(void)
{
	g_particle_system_pool = data_new_inlined("particle_system", 0x80, sizeof(s_particle_system_datum), 0, g_game_state_allocator);
	g_particle_pool = data_new_inlined("particles", 0x400, 0x40, 0, g_game_state_allocator);
	g_particle_emitter_pool = data_new_inlined("particle_emitter", 0x100, 0x4c, 0, g_game_state_allocator);
	g_particle_location_pool = data_new_inlined("particle_location", 0x100, sizeof(s_particle_location_datum), 0, g_game_state_allocator);
}

// @retail 0x173ee0
void particle_systems_update_locations(void)
{
	s_record_pool_iterator iterator;
	union { short index; word bits; } bsp_snapshot;
	bsp_snapshot.index = g_scenario_loaded_structure;
	s_particle_system_datum *particle_system;

	iterator.data = g_particle_system_pool;
	iterator.index = NONE;
	while ((particle_system = (s_particle_system_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (particle_system->location.bsp_index != bsp_snapshot.index)
		{
			s_location location;

			if (particle_system->location_index != NONE)
			{
				s_particle_location_datum *particle_location = DATUM(g_particle_location_pool, s_particle_location_datum, particle_system->location_index);

				if (!(bsp_snapshot.index != NONE))
				{
					location.leaf_index = NONE;
					location.cluster_index = NONE;
				}
				else
				{
					location.leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &particle_location->position);
					if (location.leaf_index != NONE)
						location.cluster_index = ((s_particle_bsp_view *)g_loaded_level_section)->leaves[location.leaf_index].cluster_index;
					else
						location.cluster_index = NONE;
				}
			}
			else
			{
				location.leaf_index = NONE;
				location.cluster_index = NONE;
			}
			location.bsp_index = bsp_snapshot.index;
			particle_system->set_location(&location);
		}
	}
}

// Releases the locations, child systems and effect slot before freeing the system.
// @retail 0x174180
void __stdcall particle_system_destroy_tree(long particle_system_index)
{
	s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, particle_system_index);
	long child_index;

	particle_system_clear_locations(particle_system);
	child_index = particle_system->first_child_index;
	while (child_index != NONE)
	{
		s_particle_system_datum *child = DATUM(g_particle_system_pool, s_particle_system_datum, child_index);
		long next_index = child->next_index;

		particle_system_unlink(child, &particle_system->first_child_index, &particle_system->last_child_index);
		particle_system_destroy_tree(child_index);
		child_index = next_index;
	}
	if (particle_system->effect_index != NONE && TAG_GROUP(particle_system->tag_index) == 'effe')
		effect_remove_event_slot(particle_system->effect_index, particle_system_index);
	record_pool_release(g_particle_system_pool, particle_system_index);
}

PRIVATE __forceinline long particle_system_find_used_slot(s_record_pool *data, long index)
{
	if (index >= 0)
	{
		long count = data->high_water_index;
		if (index < count)
		{
			dword const *bits = data->bitmap;
			do
			{
				if (bits[index >> 5] & (1 << (index & 31)))
					return index;
				++index;
			} while (index < count);
		}
	}
	return NONE;
}

// Advances each root system and detaches and deletes systems that have finished.
// @retail 0x174990
void __stdcall particle_systems_advance_roots(real dt)
{
	struct
	{
		s_particle_system_datum *current;
		s_record_pool_iterator cursor;
	} iterator;
	iterator.cursor.data = g_particle_system_pool;
	iterator.cursor.index = NONE;

	for (;;)
	{
		long index = particle_system_find_used_slot(iterator.cursor.data, iterator.cursor.index + 1);
		if (index == NONE)
			break;

		iterator.current = (s_particle_system_datum *)(iterator.cursor.data->data + iterator.cursor.data->size * index);
		s_particle_system_datum *particle_system = iterator.current;
		iterator.cursor.datum_index = (particle_system->salt << 16) | index;
		iterator.cursor.index = index;

		if (particle_system->parent_particle_index == NONE && !particle_system_advance_tree(particle_system, dt))
		{
			if (particle_system->effect_index != NONE)
			{
				effect_remove_particle_system(particle_system->effect_index, iterator.cursor.datum_index);
				particle_system->effect_index = NONE;
			}
			particle_system_destroy_tree(iterator.cursor.datum_index);
		}
	}
}

// @retail 0x175070
void particle_system_link(s_particle_system_datum *particle_system, long *first_index, long *last_index)
{
	s_record_pool *data = g_particle_system_pool;
	long particle_system_index = ((dword)particle_system->salt << 16) | (particle_system - (s_particle_system_datum *)data->data);

	particle_system->next_index = NONE;
	if (*first_index == NONE)
		*first_index = particle_system_index;
	if (*last_index != NONE)
	{
		s_particle_system_datum *last = DATUM(data, s_particle_system_datum, *last_index);

		last->next_index = particle_system_index;
		particle_system->previous_index = ((dword)last->salt << 16) | (last - (s_particle_system_datum *)data->data);
		*last_index = particle_system_index;
	}
	else
	{
		*last_index = particle_system_index;
		particle_system->previous_index = NONE;
	}
}

// @retail 0x175100
void particle_system_unlink(s_particle_system_datum *particle_system, long *first_index, long *last_index)
{
	s_record_pool *data = g_particle_system_pool;
	s_particle_system_datum *elements = (s_particle_system_datum *)data->data;
	long particle_system_index = (particle_system - elements) | (particle_system->salt << 16);

	if (particle_system->next_index != NONE)
		DATUM(data, s_particle_system_datum, particle_system->next_index)->previous_index = particle_system->previous_index;
	if (particle_system->previous_index != NONE)
		DATUM(data, s_particle_system_datum, particle_system->previous_index)->next_index = particle_system->next_index;
	if (*first_index == particle_system_index)
		*first_index = particle_system->next_index;
	if (*last_index == particle_system_index)
		*last_index = particle_system->previous_index;
	particle_system->next_index = NONE;
	particle_system->previous_index = NONE;
}

// @retail 0x175180
void s_particle_system_datum::set_location(s_location const *location)
{
	long child_index = first_child_index;

	this->location = *location;
	while (child_index != NONE)
	{
		s_particle_system_datum *child = DATUM(g_particle_system_pool, s_particle_system_datum, child_index);

		child->set_location(location);
		child_index = child->next_index;
	}
}

// Sums the live particle counts across all emitters at all locations of the system.
// @retail 0x1753a0
long particle_system_count_particles(s_particle_system_datum *particle_system)
{
	long location_index = particle_system->location_index;
	long count = 0;

	if (location_index != NONE)
	{
		s_particle_location_datum *locations = (s_particle_location_datum *)g_particle_location_pool->data;

		do
		{
			s_particle_location_datum *location = &locations[location_index & 0xffff];

			count += particle_location_count_particles(location);
			location_index = location->next_index;
		} while (location_index != NONE);
	}
	return count;
}

// Frees all locations and their emitters and resets both ends of the location list.
// @retail 0x1753f0
void particle_system_clear_locations(s_particle_system_datum *particle_system)
{
	long index = particle_system->location_index;

	while (index != NONE)
	{
		long next_index = DATUM(g_particle_location_pool, s_particle_location_datum, index)->next_index;

		particle_location_delete(index);
		index = next_index;
	}
	particle_system->location_index = NONE;
	particle_system->last_location_index = NONE;
}

// Computes the particle property inputs selected by a mask and stores them in the corresponding slots.
// @retail 0x173ba0
void __stdcall particle_evaluate_inputs(dword mask, void *a, void *b, void const *c, real *values)
{
	long index = 0;
	while (mask)
	{
		__asm
		{
			bsf ecx, mask
			mov index, ecx
		}
		mask &= ~(1 << index);
		values[index] = particle_get_property_input(index, a, b, c);
	}
}

struct s_particle_value_cache
{
	real values[17];
	dword mask;
	void *system;
	void *location;
	void const *particle;

	void particle_inputs_ensure(dword mask);
};

struct s_particle_emitter_view
{
	short salt;
	word count;
	long first_particle_index;
	long next_index;
	byte unknown0c[0x40];
};

struct s_particle_motion_view
{
	short salt;
	word flags;
	long next_index;
	byte unknown08[0x14];
	point3f position;
	vector3f velocity;
	byte unknown34[0xc];
};

struct s_particle_emitter_appearance
{
	byte unknown00[0x48];
	s_particle_property scale;
	s_particle_property color;
	s_particle_property alpha;
	byte unknown78[0x38];
	dword flags;
	dword mask;
};

struct s_particle_frame;
void particle_get_draw_transform(matrix3x3 *rotation, s_particle_frame const *frame, point3f *position, matrix3x3 const **rotation_result, point3f const **position_result, bool field_b4);
void particle_evaluate_color_property(s_particle_property const *property, real const *values, color3f *color);
real sky_get_scale(void);
typedef void (__stdcall *t_particle_draw_callback)(s_particle_motion_view *, s_particle_value_cache *, point3f const *, vector3f const *, real, color4f const *, void *);


// walks the location's emitters by index into the definition's emitter array; each emitter frame call takes the
// location flag as a named bool and the emitter cast to its frame, and the motion vector is rotated in place through
// a pointer to it passed as both the input and the output of matrix3x3_rotate_vector
// @retail 0x175610
void particle_location_visit_particles(s_particle_value_cache *cache, s_particle_system_datum *system, s_particle_location_datum *location, t_particle_draw_callback callback, void *context)
{
	s_effect_particle_system_definition *definition = system->particle_system_lookup_source_block();
	if (system != cache->system)
	{
		cache->system = system;
		cache->mask &= 0xfffff98f;
	}
	if (location != cache->location)
	{
		cache->location = location;
		cache->mask &= 0xfffecf7f;
	}
	long emitter_index = *(long *)((byte *)location + 4);
	long emitter_definition_index = 0;
	while (emitter_index != NONE)
	{
		s_particle_emitter_view *emitter = DATUM(g_particle_emitter_pool, s_particle_emitter_view, emitter_index);
		long particle_index = emitter->first_particle_index;
		s_particle_emitter_appearance *emitter_definition =
			&(*(s_particle_emitter_appearance **)((byte *)definition + 0x34))[emitter_definition_index];
		if (particle_index != NONE)
		{
			real scale = 1.0f;
			real multiplier = 1.0f;
			if (TEST_FIELD_BIT(system->is_in_sky))
				multiplier = sky_get_scale();
			matrix3x3 rotation;
			point3f origin;
			matrix3x3 const *rotation_result;
			point3f const *origin_result;
			color4f color;
			s_particle_frame const *frame = (s_particle_frame const *)emitter;
			dword emitter_mask = emitter_definition->mask;
			bool location_flag = *((byte *)location + 2) != 0;
			if (definition->coordinate_system)
				particle_get_draw_transform(&rotation, frame, &origin, &rotation_result, &origin_result, location_flag);
			cache->particle_inputs_ensure(emitter_mask & 0x107f0);
			if (emitter_definition->flags & 1)
				color.alpha = particle_evaluate_scalar_property(&emitter_definition->alpha, cache->values);
			if (emitter_definition->flags & 2)
				particle_evaluate_color_property(&emitter_definition->color, cache->values, (color3f *)&color.red);
			if ((bool)((emitter_definition->flags >> 2) & 1))
				scale = particle_evaluate_scalar_property(&emitter_definition->scale, cache->values) * multiplier;
			dword particle_mask = emitter_mask & 0xf80f;
			while (particle_index != NONE)
			{
				s_particle_motion_view *particle = DATUM(g_particle_pool, s_particle_motion_view, particle_index);
				point3f translated_position = particle->position;
				vector3f motion = particle->velocity;
				if (particle != cache->particle)
				{
					cache->particle = particle;
					cache->mask &= 0xffff07f0;
				}
				cache->particle_inputs_ensure(particle_mask);
				particle_index = particle->next_index;
				if (!(emitter_definition->flags & 1))
					color.alpha = particle_evaluate_scalar_property(&emitter_definition->alpha, cache->values);
				if (!(emitter_definition->flags & 2))
					particle_evaluate_color_property(&emitter_definition->color, cache->values, (color3f *)&color.red);
				if (!(bool)((emitter_definition->flags >> 2) & 1))
					scale = particle_evaluate_scalar_property(&emitter_definition->scale, cache->values) * multiplier;
				if (definition->coordinate_system)
				{
					matrix3x3_rotate_vector(rotation_result, (vector3f *)&translated_position, (vector3f *)&translated_position);
					translated_position.x = origin_result->x + translated_position.x;
					translated_position.y = origin_result->y + translated_position.y;
					translated_position.z = origin_result->z + translated_position.z;
					vector3f *motion_vector = &motion;
					matrix3x3_rotate_vector(rotation_result, motion_vector, motion_vector);
				}
				callback(particle, cache, &translated_position, &motion, scale, &color, context);
			}
		}
		emitter_index = emitter->next_index;
		emitter_definition_index++;
	}
}

// Computes the requested particle inputs that the cache does not hold yet and marks them as held.
// @retail 0x173c10
void s_particle_value_cache::particle_inputs_ensure(dword mask)
{
	particle_evaluate_inputs(~this->mask & mask, system, location, particle, values);
	this->mask |= mask;
}

struct s_particle_location_emitters;
struct s_particle_spawn_inputs;
void particle_location_emit_particle(s_particle_location_emitters *location, s_particle_spawn_inputs *values, s_particle_system_datum *system,
	point3f const *position, vector3f const *velocity);

PRIVATE inline real particle_spawn_clamp_component(real const &value, real minimum, real maximum)
{
	return value < minimum ? minimum : value > maximum ? maximum : value;
}

// Emits one particle at the given position and velocity if both are within bounds.
// @retail 0x175430
void __stdcall particle_system_emit_particle(s_particle_system_datum *system, point3f const *position, vector3f const *velocity)
{
	if (particle_spawn_clamp_component(position->x, -100000.0f, 100000.0f) != position->x ||
		particle_spawn_clamp_component(position->y, -100000.0f, 100000.0f) != position->y ||
		particle_spawn_clamp_component(position->z, -100000.0f, 100000.0f) != position->z ||
		particle_spawn_clamp_component(velocity->i, -100.0f, 100.0f) != velocity->i ||
		particle_spawn_clamp_component(velocity->j, -100.0f, 100.0f) != velocity->j ||
		particle_spawn_clamp_component(velocity->k, -100.0f, 100.0f) != velocity->k)
		return;
	s_record_pool *locations = g_particle_location_pool;
	if (system->location_index == NONE)
	{
		long index = particle_location_create();
		if (index == NONE)
			return;
		s_particle_location_datum *location = DATUM(locations, s_particle_location_datum, index);
		particle_system_link_location(location, &system->location_index, &system->last_location_index);
		location->position = *position;
	}
	if (system->location_index != NONE)
	{
		s_particle_value_cache cache;
		cache.location = 0;
		cache.particle = 0;
		s_particle_location_datum *location = DATUM(locations, s_particle_location_datum, system->location_index);
		cache.system = system;
		cache.mask = 0;
		if (location != cache.location)
		{
			cache.location = location;
			cache.mask = 0;
		}
		cache.particle_inputs_ensure(0x1ffff);
		particle_location_emit_particle((s_particle_location_emitters *)location, (s_particle_spawn_inputs *)&cache, system, position, velocity);
	}
}

// Creates a system from a valid definition and registers it with its effect when applicable.
// @retail 0x173fd0
long particle_system_create(s_effect_particle_system_definition *definition, long effect_index, long tag_index, short definition_index, long event_index)
{
	long particle_system_index = NONE;

	if ((bool)((~(((byte *)definition)[0x16] >> 3)) & 1) && definition->tag_index != NONE && particle_get_tag_interface(definition->tag_index) && definition->emitter_count > 0)
	{
		if (effect_index == NONE || effect_has_free_event_slot(effect_index))
		{
			particle_system_index = record_pool_allocate(g_particle_system_pool);
			if (particle_system_index != NONE)
			{
				s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, particle_system_index);

				*((word *)particle_system + 6) = 9;
				if (TEST_FIELD_BIT(definition->stops_on_first_expiry))
					particle_system->flag4 = true;
				else
					particle_system->flag4 = false;
				if (TEST_FIELD_BIT(definition->persists_offscreen))
					particle_system->persists_offscreen = true;
				else
					particle_system->persists_offscreen = false;
				if (TEST_FIELD_BIT(definition->recycles_particles))
					particle_system->recycles_particles = true;
				else
					particle_system->recycles_particles = false;
				for (long i = 0; i < 2; i++)
				{
					g_random_seeds->seed = g_random_seeds->seed * 1664525 + 1013904223;
					particle_system->random[i] = (real)(g_random_seeds->seed >> 16) * (1.0f / 65535.0f);
				}
				particle_system->tag_index = tag_index;
				particle_system->effect_index = effect_index;
				particle_system->next_index = NONE;
				particle_system->previous_index = NONE;
				particle_system->location_index = NONE;
				particle_system->last_location_index = NONE;
				particle_system->definition_index = definition_index;
				particle_system->event_index = event_index;
				particle_system->first_child_index = NONE;
				particle_system->last_child_index = NONE;
				particle_system->parent = 0;
				particle_system->parent_particle_index = NONE;
				particle_system->color = 0xff808080;
			}
			else
			{
				long game_time = g_game_time_globals->game_time;

				if (game_time - g_particle_pool_exhausted_time > g_game_time_globals->ticks_per_second * 60)
					g_particle_pool_exhausted_time = game_time;
			}
			if (particle_system_index != NONE && effect_index != NONE && TAG_GROUP(tag_index) == 'effe')
				effect_add_event_slot(effect_index, (long)definition, particle_system_index);
		}
	}
	return particle_system_index;
}

// Returns the block this system was made from, in an effect, a breakable surface or a parent particle.
// @retail 0x1751d0
s_effect_particle_system_definition *s_particle_system_datum::particle_system_lookup_source_block()
{
	long index = tag_index;
	switch (TAG_GROUP(index))
	{
	case 'effe':
		return &TAG_GET(s_effect_definition, index)->events[event_index].particle_systems[definition_index];
	case 'bsdt':
		return (s_effect_particle_system_definition *)(*(byte **)(g_tag_instances[index & 0xffff].bytes + 0x18) + definition_index * sizeof(s_effect_particle_system_definition));
	case 'PRTM':
	case 'prt3':
		{
		c_particle_tag_interface *definition = particle_get_tag_interface(parent->particle_system_lookup_source_block()->tag_index);
		long element = definition_index;
		return definition->particle_system_lookup_source_block((word)element);
	}
	}
	return 0;
}

// Creates or reuses a location, updates its emitters from the transform and advances the spawn cursor.
// @retail 0x175270
void particle_system_emit_at_transform(s_particle_system_datum *particle_system, s_particle_system_spawn *spawn, transform4x3f const *matrix, bool field_b4)
{
	s_particle_value_cache cache;
	s_particle_location_datum *particle_location;

	*((word *)particle_system + 6) |= 0x101;
	cache.mask = 0;
	cache.system = 0;
	cache.location = 0;
	cache.particle = 0;
	if (spawn->location_index == NONE)
	{
		spawn->location_index = particle_location_create();
		if (spawn->location_index == NONE)
			return;
		particle_location = DATUM(g_particle_location_pool, s_particle_location_datum, spawn->location_index);
		particle_system_link_location(particle_location, &particle_system->location_index, &particle_system->last_location_index);
		particle_location->position = matrix->position;
	}
	particle_system->normalized_age = (spawn->unknown + spawn->scale) * particle_system->inverse_lifetime;
	particle_location = DATUM(g_particle_location_pool, s_particle_location_datum, spawn->location_index);
	if (particle_system != cache.system)
	{
		cache.system = particle_system;
		cache.mask &= 0xfffff98f;
	}
	if (particle_location != cache.location)
	{
		cache.location = particle_location;
		cache.mask &= 0xfffecf7f;
	}
	cache.particle_inputs_ensure(0x1ffff);
	particle_location_update_emitters(particle_location, field_b4, spawn->unknown, particle_system, cache.values, matrix);
	spawn->location_index = particle_location->next_index;
}

/* sets a particle system's colour from its two packed colours: their product when multiplied and tinted, the
   first colour when only multiplied, half the second when only tinted. The half tint is packed after the arms:
   retail takes the product's pack argument before the half tint's (`mov ecx, eax; push ecx` there) and ends the
   untinted path at the half tint's own epilogue. */
// @retail 0x175a80
void s_particle_system_datum::particle_system_set_tint(dword color_a, dword color_b, bool multiplied, bool tinted)
{
	color3f color;
	color3f other;

	if (!multiplied)
	{
		if (tinted)
		{
			unpack_color3f(color_b, &color);
			vector3f_scale((vector3f *)&color, 0.5f, (vector3f *)&color);
		}
	}
	else if (tinted)
	{
		unpack_color3f(color_a, &color);
		unpack_color3f(color_b, &other);
		color.red *= other.red;
		color.green *= other.green;
		color.blue *= other.blue;
		this->color = pack_color3f(&color);
	}
	else
	{
		this->color = color_a;
	}
	if (!multiplied && tinted)
		this->color = pack_color3f(&color);
}

extern vector3f *g_real_math_down3d;
extern vector3f *g_real_math_backward3d;
real vector3f_normalize_get_length(vector3f *vector);
vector3f *vector3f_get_any_perpendicular(vector3f const *vector, vector3f *out);
long particle_system_count_particles(s_particle_system_datum *system);

class c_particle_location_updater : public s_effect_particle_system_definition
{
public:
	void particle_location_update_particles(s_particle_system_datum *system, real dt, byte *location);
};

class c_particle_tag_attachments
{
public:
	virtual void v0() = 0;
	virtual void v1() = 0;
	virtual void v2() = 0;
	virtual void v3() = 0;
	virtual void v4() = 0;
	virtual void v5() = 0;
	virtual void v6() = 0;
	virtual void v7() = 0;
	virtual long count() = 0;
	virtual long const *names() = 0;
};
// Advances locations and child systems and reports whether the system should stay alive.
// @retail 0x174a30
bool particle_system_advance_tree(s_particle_system_datum *particle_system, real dt)
{
	if (particle_system->has_current_emission)
		particle_system->has_previous_emission = true;
	else
		particle_system->has_previous_emission = false;
	particle_system->has_current_emission = false;
	if (!particle_system->persists_offscreen && !bit_vector_test((*(dword (*)[64])g_cluster_mask_storage.bits), particle_system->location.cluster_index))
		particle_system_clear_locations(particle_system);
	s_effect_particle_system_definition *definition = particle_system->particle_system_lookup_source_block();
	long location_index = particle_system->location_index;
	while (location_index != NONE)
	{
		s_particle_location_datum *location = DATUM(g_particle_location_pool, s_particle_location_datum, location_index);
		((c_particle_location_updater *)definition)->particle_location_update_particles(particle_system, dt, (byte *)location);
		location_index = location->next_index;
	}
	c_particle_tag_attachments *tag = (c_particle_tag_attachments *)particle_get_tag_interface(definition->tag_index);
	long const *names = tag->names();
	long child_index = particle_system->first_child_index;
	while (child_index != NONE)
	{
		transform4x3f matrix;
		s_particle_system_datum *child = DATUM(g_particle_system_pool, s_particle_system_datum, child_index);
		long next_index = child->next_index;
		byte *particle = record_pool_lookup_checked(g_particle_pool, child->parent_particle_index);
		if (particle)
		{
			if (child->source_location_index != NONE && child->source_location_index < tag->count())
			{
				long name = names[child->source_location_index];
				switch (name)
				{
				case 0x20000ca:
					matrix.forward = *g_real_math_up3d;
					matrix.up = *g_real_math_forward3d;
					matrix.left = *g_real_math_left3d;
					break;
				case 0x70000c0:
					matrix.forward = *g_real_math_down3d;
					matrix.up = *g_real_math_backward3d;
					matrix.left = *g_real_math_left3d;
					break;
				default:
				{
					vector3f_scale((vector3f *)(particle + 0x28), -1.0f, &matrix.forward);
					vector3f_normalize_get_length(&matrix.forward);
					vector3f_get_any_perpendicular(&matrix.forward, &matrix.up);
					cross3f(&matrix.forward, &matrix.up, &matrix.left);
					break;
				}
				}
			}
			else
			{
				vector3f_scale((vector3f *)(particle + 0x28), -1.0f, &matrix.forward);
				normalize3d(&matrix.forward);
				vector3f_get_any_perpendicular(&matrix.forward, &matrix.up);
				cross3f(&matrix.forward, &matrix.up, &matrix.left);
			}
			(void)matrix.forward.k; /* no-code read: retail keeps forward.k live here; match-only form */
			matrix.position = *(point3f *)(particle + 0x1c);
			matrix.scale = 1.0f;
			dword color = particle_system->color;
			s_particle_system_spawn spawn;
			spawn.scale = *(real *)(particle + 8) / *(real *)(particle + 0xc) - dt;
			spawn.unknown = dt;
			spawn.location_index = child->location_index;
			s_effect_particle_system_definition *child_definition = child->particle_system_lookup_source_block();
			c_particle_tag_interface *child_tag = particle_object_for_tag(child_definition->tag_index);
			child->particle_system_set_tint(color, 0xffffffff, child_tag->multiplied(), child_tag->tinted());
			particle_system_emit_at_transform(child, &spawn, &matrix, false);
		}
		if (!particle_system_advance_tree(child, dt))
		{
			particle_system_unlink(child, &particle_system->first_child_index, &particle_system->last_child_index);
			particle_system_destroy_tree(child_index);
		}
		child_index = next_index;
	}
	particle_system->is_emitting = false;
	return particle_system_count_particles(particle_system) > 0 && TEST_FIELD_BIT(particle_system->simulates_particles) ||
		TEST_FIELD_BIT(particle_system->is_emitting) || particle_system->first_child_index != NONE || particle_system->has_previous_emission;
}


#include <math.h>
struct c_entry_list;


extern dword g_render_frame_number;

struct s_frustum_set_view;
struct s_sphere_frustum;
struct s_distance_fade;
bool frustum_set_test_sphere(s_frustum_set_view const *, long, point3f const *, real, bool *);
long frustum_classify_sphere(s_sphere_frustum const *, point3f const *, real);
real particle_get_distance_fade(s_distance_fade const *, real);
bool cluster_is_in_current_sky(long cluster_index);
typedef void (__stdcall *t_1e4e0_callback)(void *);
bool transparent_queue_add_callback(long, point3f const *, t_1e4e0_callback, void const *);
struct s_sort_record;
typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);
void render_queue_add_material(short, long, real, long, long, dword, dword, t_record_fill, dword, void *);

// Checks visibility and distance, queues locations for drawing and repeats for child systems.
// @retail 0x174420
void __stdcall particle_system_queue_tree(long system_index, bool view_pass, bool camera_relative, bool force_visible)
{
    s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, system_index);
    if (particle_get_tag_interface(system->particle_system_lookup_source_block()->tag_index))
    {
        s_effect_particle_system_definition *tag_definition = system->particle_system_lookup_source_block();
        long const *reference;
        long tag_index = tag_definition->tag_index;
        dword group = TAG_GROUP(tag_index);
        if (group == 0x5052544d || group == 'prt3')
            reference = particle_get_tag_interface(tag_index)->particle_get_material_parameters();
        else reference = *(long const **)(TAG_GET(byte, tag_index) + 0x24);
        byte *table = *(byte **)(TAG_GET(byte, *reference) + 0x5c);
        dword render_flags = *(dword *)(*(byte **)(table + 4) + 2);
        s_effect_particle_system_definition *definition = system->particle_system_lookup_source_block();
        if (!TEST_FIELD_BIT(definition->is_hidden))
        {
            s_particle_render_request request;
            request.system = system;
            long index = system->location_index;
            real bias = *(short *)definition->sort_depth_bias * 0.05f;
            matrix3x3 camera;
            /* volatile: retail's load order for the rotation's products (0x17462c, 0x174675, 0x174692) needs this load */
            if (*(volatile bool *)&camera_relative)
            {
                camera.forward = g_render_view_storage.camera.forward;
                cross3f_staged(&g_render_view_storage.camera.up, &g_render_view_storage.camera.forward, &camera.left);
                camera.up = g_render_view_storage.camera.up;
            }
            while (index != NONE)
            {
                request.location = DATUM(g_particle_location_pool, s_particle_location_datum, index);
                bool in_view = ((byte *)request.location)[2] != 0;
                if (view_pass == in_view)
                {
                    bool draw = true;
                    point3f position;
                    if (camera_relative)
                    {
                        vector3f_rotate_into_axes(&camera, (vector3f const *)&request.location->position, (vector3f *)&position);
                        position.x = g_render_view_storage.camera.position.x + position.x;
                        position.y = g_render_view_storage.camera.position.y + position.y;
                        position.z = g_render_view_storage.camera.position.z + position.z;
                        *(dword *)((byte *)request.location + 0x30) = g_render_frame_number;
                    }
                    else
                    {
                        long cluster = system->location.cluster_index;
                        bool visible = cluster_is_in_current_sky(cluster) || (bool)(((dword)*(word const *)((byte const *)system + 0xc) >> 10) & 1);
                        bool in_pool = (g_visibility_camera_query.flags[cluster >> 5] & (1 << (cluster & 31))) != 0;
                        if (force_visible || TEST_FIELD_BIT(definition->ignores_cluster_visibility) || in_pool || visible)
                        {
                            if (!visible && !force_visible)
                            {
                                if (!TEST_FIELD_BIT(definition->ignores_cluster_visibility))
                                {
                                    bool contained = false;
                                    long frustum = ((signed char *)g_visibility_camera_query.indices)[cluster];
                                    draw = frustum_set_test_sphere((s_frustum_set_view const *)g_visibility_camera_query.context,
                                        frustum,
                                        (point3f const *)((byte *)request.location + 0x20), *(real *)((byte *)request.location + 0x2c), &contained);
                                }
                                else
                                    draw = frustum_classify_sphere((s_sphere_frustum const *)((byte *)g_visibility_camera_query.context + 0x94),
                                        (point3f const *)((byte *)request.location + 0x20), *(real *)((byte *)request.location + 0x2c)) != 0;
                            }
                            if (draw)
                            {
                                if (visible)
                                    system->is_in_sky = true;
                                else
                                    system->is_in_sky = false;
                                vector3f delta = {request.location->position.x - g_render_view_storage.camera.position.x,
                                    request.location->position.y - g_render_view_storage.camera.position.y, request.location->position.z - g_render_view_storage.camera.position.z};
                                if (!visible)
                                {
                                    real distance = (real)(sqrt(delta.k * delta.k + delta.j * delta.j + delta.i * delta.i) * g_render_view_storage.camera.scale);
                                    draw = particle_get_distance_fade((s_distance_fade const *)definition, distance) > 0.0f;
                                }
                                else draw = true;
                                *(dword *)((byte *)request.location + 0x30) = g_render_frame_number;
                            }
                        }
                        position = request.location->position;
                    }
                    if (draw)
                    {
                        position.x += g_frame_storage.camera.forward.i * bias;
                        position.y += g_frame_storage.camera.forward.j * bias;
                        position.z += g_frame_storage.camera.forward.k * bias;
                        if (render_flags & 0x8000)
                            transparent_queue_add_callback(sizeof(request), &position, (t_1e4e0_callback)particle_on_transparent_draw, &request);
                        if (render_flags & ~0x8000)
                        {
                            s_effect_particle_system_definition *record_definition = system->particle_system_lookup_source_block();
                            render_queue_add_material(0, record_definition->tag_index, 0.0f, 5, NONE, NONE, 0,
                                (t_record_fill)particle_fill_sort_record, (dword)particle_system_on_material_draw, (void *)system_index);
                        }
                    }
                }
                else *(dword *)((byte *)request.location + 0x30) = g_render_frame_number;
                index = request.location->next_index;
            }
        }
    }
    for (long child_index = system->first_child_index; child_index != NONE; )
    {
        s_particle_system_datum *child = DATUM(g_particle_system_pool, s_particle_system_datum, child_index);
        if (system->is_in_sky)
            child->is_in_sky = true;
        else
            child->is_in_sky = false;
        particle_system_queue_tree(child_index, view_pass, camera_relative, force_visible);
        child_index = child->next_index;
    }
}



long camera_get_view_type(long index);
bool effect_is_on_user_unit(long effect_index, long value);

// The owner (the effect's unknown58) is defaulted to NONE at the loop body's top and read only for a valid effect
// index; same_view is the plain owner/view/availability conjunction, and the attachment query runs only when the
// view is available. This gives retail's allocation: NONE and the owner share EBP, the effect index is in EDI, the
// availability in BL, and same_view in its stack byte with 1 and 0 stored on the conjunction's two exits.
// @retail 0x174220
void __stdcall particle_systems_queue_for_view(bool view_pass)
{
    s_record_pool *systems = g_particle_system_pool;
    long index = data_datum_index(systems, record_pool_get_next_used_index(systems, 0));
    while (index != NONE)
    {
        long owner = NONE;
        s_particle_system_datum *system = DATUM(systems, s_particle_system_datum, index);
        s_effect_particle_system_definition *definition = system->particle_system_lookup_source_block();
        short cluster = system->location.cluster_index;
        if (cluster != NONE &&
            (TEST_FIELD_BIT(definition->ignores_cluster_visibility) ||
             bit_vector_test(g_visibility_camera_query.flags, cluster) || cluster_is_in_current_sky(cluster)) &&
            system->parent_particle_index == NONE && system->location_index != NONE)
        {
            long effect_index = system->effect_index;
            definition = system->particle_system_lookup_source_block();
            if (effect_index != NONE)
                owner = DATUM(g_effects, s_effect_datum, effect_index)->weapon_view_index;
            bool available = false;
            if (g_render_view_storage.view_context.local_user != NONE && camera_get_view_type(g_render_view_storage.view_context.local_user) == 0)
                available = true;
            bool same_view = owner != NONE && g_render_view_storage.view_context.local_user == owner && available;
            bool attached = available ? effect_index != NONE && effect_is_on_user_unit(effect_index, g_render_view_storage.view_context.local_user) : false;
            bool draw = same_view == view_pass;
            bool camera_relative = false;
            if (same_view)
            {
                if (g_render_view_storage.view_context.local_user != NONE && *(short *)((byte *)g_player_control_globals + g_render_view_storage.view_context.local_user * 0x94 + 0x42) != NONE)
                    draw = definition->draws_when_zoomed;
                if (definition->coordinate_system != 0) camera_relative = true;
            }
            else if (attached && definition->location_mode == 2) draw = false;
            if (draw) particle_system_queue_tree(index, same_view, camera_relative, false);
        }
        long next_index = index == NONE ? 0 : (index & 0xffff) + 1;
        systems = g_particle_system_pool;
        index = data_datum_index(systems, record_pool_get_next_used_index(systems, next_index));
    }
}
