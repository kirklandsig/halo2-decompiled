// @flags /O2 /arch:SSE /Gr

/* The particle systems that effects, breakable surfaces and other particles start (g_particle_system_pool):
   how they are created, updated, queued for drawing and deleted. A system has locations, a location has
   emitters and an emitter has particles. A particle can have systems of its own, the child systems. */

#include "cluster_mask_storage.h"
#include "view_context_storage.h"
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
long particle_location_create(void); /* src/particle_locations.cpp */
void particle_system_link_location(s_particle_location_datum *particle_location, long *first_index, long *last_index);
long particle_location_count_particles(s_particle_location_datum *particle_location);
void particle_location_update_emitters(s_particle_location_datum *particle_location, bool field_b4, real unknown, s_particle_system_datum *particle_system, real *values, transform4x3f const *matrix);
real particle_get_property_input(long index, void *a, void *b, void const *c);
bool effect_has_free_event_slot(long effect_index);
void effect_add_event_slot(long effect_index, long unknown0, long unknown4);
color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color3f(const color3f *color);

/* the game tick at which the system pool was found full, noted at most once a minute */
long g_particle_pool_exhausted_time = -1000;
void effect_remove_event_slot(long effect_index, long value);
void particle_system_clear_locations(s_particle_system_datum *particle_system);
bool particle_system_advance_tree(s_particle_system_datum *particle_system, real dt);
void effect_remove_particle_system(long effect_index, long particle_system_index);

/* what the render queue sorts a draw by */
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

// Fills the sort record of a particle system for a shader pass. particle_system_queue_tree hands it to the
// render queue. first is the entry of the material, second the stage and third the pass within the stage.
// @retail 0x173cb0
bool __stdcall particle_fill_sort_record(long tag_index, long unused, long first, long second, long third, short value, s_particle_sort_record *output)
{
	/* The copies through pointers match the original's code, here and in the two other callbacks below. */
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

// The pragmas around the function match the original's code.
#pragma optimize("p", on)

// Draws a location (a) of a system in a shader pass (stage b, pass c). When the system's cluster does not
// have the view's planar fog, that fog is off for the draw and the view's fog values are set again
// afterwards.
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

/* the entry that a location gets in the transparent queue */
struct s_particle_render_request
{
	s_particle_system_datum *system;
	s_particle_location_datum *location;
};

// Draws the location saved in a transparent queue entry, at stage 15.
// @retail 0x173c90
void __stdcall particle_on_transparent_draw(s_particle_render_request const *request)
{
	s_particle_render_request const *const *argument = &request;
	request = *argument;
	particle_system_draw_with_cluster_fog(request->system, request->location, (void *)15, 0);
}

// Draws every location of the system at system_index. The stage is first and the pass is second.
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

// Returns whether the system was last seen as part of the sky, where emitters and particles have the sky's
// scale.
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

// After a change of the loaded structure, finds the cluster of each system again from its first location.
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

// Deletes a system with its particles and child systems and gives back its slot in the effect.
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

// Returns the first used slot of the pool at or after the index, or NONE.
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

// Updates all systems, starting from those that belong to no particle, and deletes the ones that have
// finished.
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

// Adds a system to the end of a list, given by the indices of its first and last system.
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

// Sets the location of the system and of all its child systems.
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

// Sums the particle counts of this system's emitters, excluding child systems. A particle marked dead
// still counts until it is removed.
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

// Deletes all locations of the system, with their emitters and particles.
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

// Works out the particle inputs whose bits are set in the mask, bit n for input n, and stores each at its
// index. a is the system, b the location and c the particle. The assembly finds the lowest set bit.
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

/* The 17 particle inputs. A set bit in mask says that the value is up to date for the system, location and
   particle. The inputs fall into groups by what they come from, and a change of the source clears the bits of
   its group: 0x670 the system, 0x13080 the location, 0xf80f the particle. 0x107f0 is all that is not of the
   particle. */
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

/* The part of an emitter's definition (0xb8 bytes) that sets how its particles look. Bits 0, 1 and 2 of flags
   say that alpha, color and scale are the same for all particles; mask holds the inputs they need. */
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

// Calls the callback for each particle at a location, with its position and velocity in the world, its scale
// and its color. Particles that are kept in the space of their emitter are moved to the world first.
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

// Brings the inputs in the mask up to date.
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

// Emits at the given point from the first location, creating it if needed. The emitter sets the speed
// unless the supplied velocity is nearly zero.
// Ignores positions beyond 100000 units and velocities beyond 100 units per second on any axis.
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

// Only systems defined by an effect take an event slot, but any system with an effect needs a free slot.
// Creation returns NONE if no slot is available, flag3 is set, the particle tag is missing or unsupported,
// there are no emitters or the system pool is full.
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

				/* the flags: is_emitting and simulates_particles */
				*((word *)particle_system + 6) = 9;
				if (TEST_FIELD_BIT(definition->stops_on_first_expiry))
					particle_system->stops_on_first_expiry = true;
				else
					particle_system->stops_on_first_expiry = false;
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

// Returns the definition this system was made from, in the tag of an effect, a breakable surface or the
// particle that the system is attached to.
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

// Emits from the location that spawn points at, or from a new one, and moves spawn on to the next location.
// spawn->step_seconds is the length of the step and spawn->scale the time before it, both in seconds. field_b4
// says that the matrix is relative to the first person view.
// @retail 0x175270
void particle_system_emit_at_transform(s_particle_system_datum *particle_system, s_particle_system_spawn *spawn, transform4x3f const *matrix, bool field_b4)
{
	s_particle_value_cache cache;
	s_particle_location_datum *particle_location;

	/* the flags: is_emitting and has_current_emission */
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
	particle_system->normalized_age = (spawn->step_seconds + spawn->scale) * particle_system->inverse_lifetime;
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
	particle_location_update_emitters(particle_location, field_b4, spawn->step_seconds, particle_system, cache.values, matrix);
	spawn->location_index = particle_location->next_index;
}

/* Sets the system's color from two packed colors: their product when multiplied and tinted, the first when
   only multiplied, half the second when only tinted; otherwise the color stays. The last test stands apart to
   match the original's code. */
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

/* The interface of a particle tag, read for the names that its attached systems are placed by. */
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

// Updates the particles of a system and its child systems, which emit from the particle they are attached to.
// Returns false when the system can be deleted. A system whose cluster is not visible loses its particles,
// unless it persists offscreen.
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
				/* Two string ids stand for up and down. A child under any other name, or under none, faces
				   against the motion of the particle. */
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
			(void)matrix.forward.k; /* written this way to match the original's code */
			matrix.position = *(point3f *)(particle + 0x1c);
			matrix.scale = 1.0f;
			dword color = particle_system->color;
			s_particle_system_spawn spawn;
			spawn.scale = *(real *)(particle + 8) / *(real *)(particle + 0xc) - dt;
			spawn.step_seconds = dt;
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

// Queues a system and its children for the first person pass when view_pass is true, or the world pass
// otherwise. Camera-relative locations bypass culling. For menu effects, force_visible bypasses cluster
// and frustum checks but still applies distance fading outside the sky.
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
            /* The volatile read matches the original's code. */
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
                        /* If the cluster fails the outer test, draw keeps its initial value of true. */
                        position = request.location->position;
                    }
                    if (draw)
                    {
                        /* the bias moves only the sort position, along the view */
                        position.x += g_frame_storage.camera.forward.i * bias;
                        position.y += g_frame_storage.camera.forward.j * bias;
                        position.z += g_frame_storage.camera.forward.k * bias;
                        /* bit 15 is the transparent stage; the others go to the render queue */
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
                /* counted as seen, so that its particles are not removed */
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

// Selects the viewer's first person weapon systems for view_pass and other systems for the world pass.
// While zoomed, draws_when_zoomed decides whether both calls queue the weapon systems or neither does.
// Other effects on the viewer's unit are skipped in first person when location_mode is 2.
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
