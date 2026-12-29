// @flags /O2 /arch:SSE /Gr

/* The particle systems that effects, breakable surfaces and other particles start. A system has locations,
   a location has emitters and an emitter has particles, which can have child systems of their own.
   Start at particle_systems_advance_roots for simulation and particle_systems_queue_for_view for drawing.
   Around these two stand the pools of the records, the creation, linking and deletion of systems and the inputs
   (particle_evaluate_inputs) that make the properties of particles vary. particle_location_visit_particles
   passes each particle to the sprite or model renderer. */

#include "tag_groups.h"
#include "game_time_conversion.h"
#include "shader_pass_records.h"
#include "visible_cluster_mask.h"
#include "render_view_storage.h"
#include "base_definitions.h"
#include "layout_checks.h"
#include "bit_vector.h"
#include "visibility_query_record.h"
#include "frame_storage.h"
#include "globals.h"
#include "data_array.h"
#include "effects.h"
#include "random_fraction.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "matrix_transform.h"
#include <math.h>
#include <xtl.h>
#include "particle_properties.h"
#include "particle_records.h"
#include "render_queue.h"
#include "breakable_surface_effects.h"
#include "render_queue_sources.h"
#include "render_modes.h"
#include "render_pass_states.h"
#include "geometry_materials.h"
#include "vertex_inputs.h"
#include "visible_clusters.h"
#include "structure_geometry.h"
#include "string_handles.h"

#include "particle_simulation_and_rendering.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "particle_locations.h"
#include "particle_location_emission.h"
#include "particle_property_inputs.h"
#include "effect_instances.h"
#include "color_conversion.h"
#include "color_packing.h"
#include "record_pool.h"
#include "resource_requests.h"
#include "render_device.h"
#include "render_lights_shadows_sky.h"
#include "particle_spawning.h"
#include "vector_basis_and_quaternion.h"
#include "swarm_creature_steering.h"
#include "vector_magnitudes.h"
#include "vector_angle_and_perpendicular.h"
#include "object_render_cache.h"
#include "frustum_set.h"
#include "frustum_sphere_test.h"
#include "cluster_in_sky.h"
#include "camera_modes.h"
#include "particle_tag_interface.h"

enum
{
	k_particle_system_limit = 0x80,
	k_particle_limit = 0x400,
	k_particle_emitter_limit = 0x100,
	k_particle_location_limit = 0x100,
	k_particle_initial_exhaustion_time = -1000,
	k_shader_constant_components = 4,
	k_particle_first_pass = 0,
	k_particle_first_material_variant = 0
};

#define k_fog_nearly_zero 0.0001f
#define k_particle_sort_depth_unit 0.05f
#define k_particle_tint_scale 0.5f
#define k_opaque_white 0xffffffff

// The game tick when g_particle_system_pool last had no room, noted at most once a minute. The pool of particles
// has no such timer. Only the once-a-minute test reads it.
// The console checker looks it up by its linker name in config/globals.csv.
#define g_particle_system_pool_exhausted_time g_particle_pool_exhausted_time
long g_particle_system_pool_exhausted_time = k_particle_initial_exhaustion_time;

void particle_system_clear_locations(s_particle_system_datum *particle_system);
bool particle_system_advance_tree(s_particle_system_datum *particle_system, real dt);

// Particle tags supply a shader reference. Other materials store the template index in their shader data.
#define TAG_MATERIAL_REFERENCE(tag_index) (&TAG_GET(s_material_shader, tag_index)->data->template_index)

// Fills a particle system's draw record for a shader pass and always returns true so the queue keeps it.
// The render queue calls it for particle_system_queue_tree. context is the number of the queue (e_render_queue),
// which neither this callback nor particle_system_on_material_draw needs.
// @retail 0x173cb0
bool __stdcall particle_fill_sort_record(long tag_index, long context, long stage_group, long stage, long shader_pass,
	short system_index, s_sort_record *record)
{
	/* The copies through pointers match the original's code, here and in the two other callbacks below. */
	long const *tag_argument = &tag_index;
	long const *context_argument = &context;
	long const *stage_group_argument = &stage_group;
	long const *stage_argument = &stage;
	long const *shader_pass_argument = &shader_pass;
	short const *system_argument = &system_index;
	s_sort_record *const *record_argument = &record;
	tag_index = *tag_argument;
	context = *context_argument;
	stage_group = *stage_group_argument;
	stage = *stage_argument;
	shader_pass = *shader_pass_argument;
	system_index = *system_argument;
	record = *record_argument;
	long const *template_index;
	dword group = TAG_GROUP(tag_index);
	if (group == _tag_code_particle_model || group == _tag_code_particle)
		template_index = particle_get_tag_interface(tag_index)->shader_reference();
	else
		template_index = TAG_MATERIAL_REFERENCE(tag_index);
	s_shader_pass_tables *tables = TAG_GET(s_material_shader_template, *template_index)->tables;
	long index = SHADER_RANGE_FIRST(TABLE_ENTRY(s_shader_stage_group, tables->groups, stage_group)->stage_range) + stage;
	index = SHADER_RANGE_FIRST(tables->stage_ranges[index]) + shader_pass;
	long pass_tag = TABLE_ENTRY(s_shader_pass_entry const, tables->passes, index)->pass_tag;
	s_shader_pass_tag *pass_definition = TAG_GET(s_shader_pass_tag, pass_tag);
	s_sort_record *out = record;
	out->pass = pass_definition->definition->variants;
	out->group = _sort_group_effects;
	out->material_variant = k_particle_first_material_variant;
	out->vertex_shader_variant = _vertex_shader_variant_quad;
	out->object = 0;
	out->subkey = system_index;
	out->geometry_key = NONE;
	return true;
}

// The pragmas around the function match the original's code.
#pragma optimize("p", on)

// Draws a location's particles for a shader pass. Planar fog is off for this draw if the
// system's cluster (a region of the level) lacks the view's fog. If the view has no fog tag (plane_tag_index is
// NONE), a cluster with any fog passes the test.
// @retail 0x174f80
void particle_system_draw_with_cluster_fog(s_particle_system_datum *system, s_particle_location_datum *location,
	long stage, long shader_pass)
{
	c_particle_tag_interface *tag_interface = particle_get_tag_interface(system->find_definition()->tag_index);
	bool has_fog = cluster_contains_fog(system->location.cluster_index, g_render_view_storage.view_context.plane_tag_index);
	if (!has_fog)
		fog_set_vertex_constants(false);
	tag_interface->render(system, location, stage, shader_pass);
	if (!has_fog)
	{
		// Gives back the view's fog with the constants that fog_set_vertex_constants(true) sends. They are worked out
		// here to match the original's code.
		real divisor = k_fog_nearly_zero > g_render_view_storage.view_context.plane_full_depth ?
			k_fog_nearly_zero : g_render_view_storage.view_context.plane_full_depth;
		real reciprocal = 1.0f / divisor;
		real depth = 0.0f - g_render_view_storage.view_context.plane_distance * reciprocal;
		real constants[k_shader_constant_components];
		constants[0] = depth < 0.0f ? 0.0f : depth > 1.0f ? 1.0f : depth;
		constants[1] = 0.0f;
		constants[2] = g_render_view_storage.view_context.first_layer_amount;
		constants[3] = g_render_view_storage.view_context.plane_amount;
		D3DDevice_SetVertexShaderConstant(_vertex_constant_fog, constants, 1);
	}
}
#pragma optimize("", on)

/* The transparent queue copies these pointers to draw one particle location. */
struct s_particle_render_request
{
	s_particle_system_datum *system;
	s_particle_location_datum *location;
};

// Draws the location that an item of the transparent queue holds.
// @retail 0x173c90
void __stdcall particle_on_transparent_draw(s_particle_render_request const *request)
{
	// This callback copies its argument through a pointer like particle_fill_sort_record.
	s_particle_render_request const *const *argument = &request;
	request = *argument;
	particle_system_draw_with_cluster_fog(request->system, request->location, _render_mode_transparent, k_particle_first_pass);
}

// Draws every location of the system at system_index for a record of the render queue.
// @retail 0x173d80
void __stdcall particle_system_on_material_draw(long tag_index, long context, long stage_group, long stage,
	long shader_pass, long system_index, s_sort_record *record)
{
	long const *tag_argument = &tag_index;
	long const *context_argument = &context;
	long const *stage_group_argument = &stage_group;
	s_sort_record *const *record_argument = &record;
	tag_index = *tag_argument;
	context = *context_argument;
	stage_group = *stage_group_argument;
	record = *record_argument;
	long const *stage_argument = &stage;
	long const *shader_pass_argument = &shader_pass;
	long const *index_argument = &system_index;
	stage = *stage_argument;
	shader_pass = *shader_pass_argument;
	system_index = *index_argument;
	s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, system_index);
	long index = system->first_location_index;
	while (index != NONE)
	{
		s_particle_location_datum *location = DATUM(g_particle_location_pool, s_particle_location_datum, index);
		particle_system_draw_with_cluster_fog(system, location, stage, shader_pass);
		index = location->next_index;
	}
}

// Returns whether the system uses the sky's scale. A child can inherit this from its parent.
// @retail 0x173b90
long particle_system_is_in_sky(s_particle_system_datum *particle_system)
{
	return particle_system->is_in_sky;
}

// Allocates the pools for particle systems, particles, emitters and locations.
// @retail 0x173de0
void particle_allocate_pools(void)
{
	g_particle_system_pool = data_new_inlined("particle_system", k_particle_system_limit,
		sizeof(s_particle_system_datum), 0, g_game_state_allocator);
	g_particle_pool = data_new_inlined("particles", k_particle_limit,
		sizeof(s_particle_datum), 0, g_game_state_allocator);
	g_particle_emitter_pool = data_new_inlined("particle_emitter", k_particle_emitter_limit,
		sizeof(s_particle_emitter_datum), 0, g_game_state_allocator);
	g_particle_location_pool = data_new_inlined("particle_location", k_particle_location_limit,
		sizeof(s_particle_location_datum), 0, g_game_state_allocator);
}

// Finds the place in the level again for each system that was placed in another level section than the one now
// loaded. The position of its first particle location gives the leaf, the smallest region of the level, and the
// leaf gives the cluster. Both indices are NONE if the lookup fails. Children inherit the place.
// @retail 0x173ee0
void particle_systems_update_locations(void)
{
	s_record_pool_iterator iterator;
	// The structure index has its own two-byte slot during the pool walk to match the original's code.
	union
	{
		short index;
		word bits;
	} bsp_snapshot;
	bsp_snapshot.index = g_scenario_loaded_structure;
	s_particle_system_datum *particle_system;

	iterator.data = g_particle_system_pool;
	iterator.index = NONE;
	while ((particle_system = (s_particle_system_datum *)data_iterator_next_inlined(&iterator)) != 0)
	{
		if (particle_system->location.bsp_index != bsp_snapshot.index)
		{
			s_location location;

			if (particle_system->first_location_index != NONE)
			{
				s_particle_location_datum *particle_location =
					DATUM(g_particle_location_pool, s_particle_location_datum, particle_system->first_location_index);

				// The test is inverted to match the original's code.
				if (!(bsp_snapshot.index != NONE))
				{
					location.leaf_index = NONE;
					location.cluster_index = NONE;
				}
				else
				{
					location.leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0 /* root */, &particle_location->position);
					if (location.leaf_index != NONE)
						location.cluster_index = g_loaded_level_section->leaves[location.leaf_index].cluster_index;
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

// Deletes a system with its particles and child systems. If an effect tag defines the system
// and the system still belongs to an effect, this also frees its slot in s_effect_datum::particle_system_slots,
// the effect's table of the systems that its own events define.
// The caller unlinks the system first.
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
	if (particle_system->effect_index != NONE && TAG_GROUP(particle_system->tag_index) == _tag_code_effect)
		effect_remove_particle_system_slot(particle_system->effect_index, particle_system_index);
	record_pool_release(g_particle_system_pool, particle_system_index);
}

// Returns the first slot in use at or after index, or NONE if there is none or index is negative.
// The upper bound and the bitmap are locals of this forced inline scan to match the original's code.
PRIVATE __forceinline long particle_system_find_used_slot(s_record_pool *system_pool, long index)
{
	if (index >= 0)
	{
		long high_water_index = system_pool->high_water_index;
		if (index < high_water_index)
		{
			dword const *bits = system_pool->bitmap;
			do
			{
				if (bits[index >> k_bit_vector_dword_shift] & (1 << (index & k_bit_vector_dword_mask)))
					return index;
				++index;
			} while (index < high_water_index);
		}
	}
	return NONE;
}

// Advances systems with no parent particle and their children by dt seconds.
// Children still advance after their parent particle dies. Deletes finished systems.
// A record's index holds its slot in the low 16 bits. The high 16 hold the record's salt, by which a checked lookup
// detects an index kept from before the slot was used again.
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
		iterator.cursor.datum_index = (particle_system->salt << k_record_pool_salt_shift) | index;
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
	s_record_pool *system_pool = g_particle_system_pool;
	long particle_system_index = ((dword)particle_system->salt << k_record_pool_salt_shift) |
		(particle_system - (s_particle_system_datum *)system_pool->data);

	particle_system->next_index = NONE;
	if (*first_index == NONE)
		*first_index = particle_system_index;
	if (*last_index != NONE)
	{
		s_particle_system_datum *last = DATUM(system_pool, s_particle_system_datum, *last_index);

		last->next_index = particle_system_index;
		particle_system->previous_index = ((dword)last->salt << k_record_pool_salt_shift) |
			(last - (s_particle_system_datum *)system_pool->data);
		*last_index = particle_system_index;
	}
	else
	{
		*last_index = particle_system_index;
		particle_system->previous_index = NONE;
	}
}

// Takes a system out of a list, given by the indices of its first and last system, and clears its own links.
// @retail 0x175100
void particle_system_unlink(s_particle_system_datum *particle_system, long *first_index, long *last_index)
{
	s_record_pool *system_pool = g_particle_system_pool;
	s_particle_system_datum *elements = (s_particle_system_datum *)system_pool->data;
	long particle_system_index = (particle_system - elements) | (particle_system->salt << k_record_pool_salt_shift);

	if (particle_system->next_index != NONE)
		DATUM(system_pool, s_particle_system_datum, particle_system->next_index)->previous_index = particle_system->previous_index;
	if (particle_system->previous_index != NONE)
		DATUM(system_pool, s_particle_system_datum, particle_system->previous_index)->next_index = particle_system->next_index;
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
	long location_index = particle_system->first_location_index;
	long count = 0;

	if (location_index != NONE)
	{
		s_particle_location_datum *locations = (s_particle_location_datum *)g_particle_location_pool->data;

		do
		{
			s_particle_location_datum *location = &locations[location_index & k_record_pool_index_mask];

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
	long index = particle_system->first_location_index;

	while (index != NONE)
	{
		long next_index = DATUM(g_particle_location_pool, s_particle_location_datum, index)->next_index;

		particle_location_delete(index);
		index = next_index;
	}
	particle_system->first_location_index = NONE;
	particle_system->last_location_index = NONE;
}

// Works out the particle inputs whose bits are set in the mask, bit n for input n, and stores each at its
// index. The assembly finds the lowest set bit.
// @retail 0x173ba0
void __stdcall particle_evaluate_inputs(dword mask, s_particle_system_datum *system, s_particle_location_datum *location,
	s_particle_datum const *particle, real *values)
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
		values[index] = particle_get_property_input(index, system, location, particle);
	}
}

// Calls the callback for each linked particle with its world position and velocity,
// the emitter's color and alpha, and its scale adjusted for the sky.
// Conversion from emitter space leaves the stored position and velocity intact.
// @retail 0x175610
void particle_location_visit_particles(s_particle_input_cache *cache, s_particle_system_datum *system,
	s_particle_location_datum *location, t_particle_draw_callback callback, void *context)
{
	// Invalidate inputs from the system or location that changed.
	s_effect_particle_system_definition *definition = system->find_definition();
	if (system != cache->system)
	{
		cache->system = system;
		cache->mask &= ~k_particle_inputs_of_system;
	}
	if (location != cache->location)
	{
		cache->location = location;
		cache->mask &= ~k_particle_inputs_of_location;
	}

	// The emitters follow their definitions in tag order.
	long emitter_index = location->first_emitter_index;
	long emitter_definition_index = 0;
	while (emitter_index != NONE)
	{
		s_particle_emitter_datum *emitter = DATUM(g_particle_emitter_pool, s_particle_emitter_datum, emitter_index);
		long particle_index = emitter->first_particle_index;
		s_particle_emitter_definition *emitter_definition = &definition->emitters[emitter_definition_index];
		if (particle_index != NONE)
		{
			// Find the sky scale and, if needed, the emitter's world transform.
			real scale = 1.0f;
			real sky_scale = 1.0f;
			if (TEST_FIELD_BIT(system->is_in_sky))
				sky_scale = sky_get_scale();
			matrix3x3 rotation;
			point3f origin;
			matrix3x3 const *rotation_result;
			point3f const *origin_result;
			color4f color;
			s_particle_emitter_datum const *frame = emitter;  /* its transform places the particles */
			dword emitter_mask = emitter_definition->input_mask;
			bool for_first_person = location->for_first_person != 0;
			if (definition->coordinate_system != _particle_world_space)
				particle_get_draw_transform(&rotation, frame, &origin, &rotation_result, &origin_result, for_first_person);

			// Evaluate properties shared by every particle of this emitter once.
			cache->particle_inputs_ensure(emitter_mask & k_particle_inputs_shared);
			if (emitter_definition->shared_flags & k_particle_emitter_alpha_is_shared_flag)
				color.alpha = particle_evaluate_scalar_property(&emitter_definition->alpha, cache->values);
			if (emitter_definition->shared_flags & k_particle_emitter_color_is_shared_flag)
				particle_evaluate_color_property(&emitter_definition->color, cache->values, &color.rgb);
			if ((bool)((emitter_definition->shared_flags >> _particle_emitter_scale_is_shared_bit) & 1))
				scale = particle_evaluate_scalar_property(&emitter_definition->scale, cache->values) * sky_scale;

			// Recompute the remaining properties for each particle.
			dword particle_mask = emitter_mask & k_particle_inputs_of_particle;
			while (particle_index != NONE)
			{
				s_particle_datum *particle = DATUM(g_particle_pool, s_particle_datum, particle_index);
				point3f position = particle->position;
				vector3f velocity = particle->velocity;
				if (particle != cache->particle)
				{
					cache->particle = particle;
					cache->mask &= ~k_particle_inputs_of_particle;
				}
				cache->particle_inputs_ensure(particle_mask);
				particle_index = particle->next_index;
				if (!(emitter_definition->shared_flags & k_particle_emitter_alpha_is_shared_flag))
					color.alpha = particle_evaluate_scalar_property(&emitter_definition->alpha, cache->values);
				if (!(emitter_definition->shared_flags & k_particle_emitter_color_is_shared_flag))
					particle_evaluate_color_property(&emitter_definition->color, cache->values, &color.rgb);
				if (!(bool)((emitter_definition->shared_flags >> _particle_emitter_scale_is_shared_bit) & 1))
					scale = particle_evaluate_scalar_property(&emitter_definition->scale, cache->values) * sky_scale;
				if (definition->coordinate_system != _particle_world_space)
				{
					// Translate only the position. Velocity needs just the rotation.
					// The rotation takes a vector, so the position is treated as an offset from the emitter.
					matrix3x3_rotate_vector(rotation_result, (vector3f *)&position, (vector3f *)&position);
					position.x = origin_result->x + position.x;
					position.y = origin_result->y + position.y;
					position.z = origin_result->z + position.z;
					vector3f *velocity_pointer = &velocity;
					matrix3x3_rotate_vector(rotation_result, velocity_pointer, velocity_pointer);
				}
				callback(particle, cache, &position, &velocity, scale, &color, context);
			}
		}
		emitter_index = emitter->next_index;
		emitter_definition_index++;
	}
}

// Evaluates the requested inputs missing from the cache.
// When a source changes, the caller must clear its bits in the cache mask.
// @retail 0x173c10
void s_particle_input_cache::particle_inputs_ensure(dword mask)
{
	particle_evaluate_inputs(~this->mask & mask, system, location, particle, values);
	this->mask |= mask;
}

// Returns one position or velocity component limited to the allowed range.
PRIVATE inline real particle_spawn_clamp_component(real const &component, real minimum, real maximum)
{
	return component < minimum ? minimum : component > maximum ? maximum : component;
}

/* Farther out or faster than this along an axis, no particle is made. */
#define k_particle_position_limit 100000.0f
#define k_particle_velocity_limit 100.0f /* per second */

// Tries to emit one particle at the given point from the first location, creating it if needed.
// The first emitter sets the speed unless the supplied velocity is nearly zero.
// Emission can fail if a component is out of range or a required pool is full.
// @retail 0x175430
void __stdcall particle_system_emit_particle(s_particle_system_datum *system, point3f const *position, vector3f const *velocity)
{
	if (particle_spawn_clamp_component(position->x, -k_particle_position_limit, k_particle_position_limit) != position->x ||
		particle_spawn_clamp_component(position->y, -k_particle_position_limit, k_particle_position_limit) != position->y ||
		particle_spawn_clamp_component(position->z, -k_particle_position_limit, k_particle_position_limit) != position->z ||
		particle_spawn_clamp_component(velocity->i, -k_particle_velocity_limit, k_particle_velocity_limit) != velocity->i ||
		particle_spawn_clamp_component(velocity->j, -k_particle_velocity_limit, k_particle_velocity_limit) != velocity->j ||
		particle_spawn_clamp_component(velocity->k, -k_particle_velocity_limit, k_particle_velocity_limit) != velocity->k)
		return;
	s_record_pool *locations = g_particle_location_pool;
	if (system->first_location_index == NONE)
	{
		long index = particle_location_create();
		if (index == NONE)
			return;
		s_particle_location_datum *location = DATUM(locations, s_particle_location_datum, index);
		particle_system_link_location(location, &system->first_location_index, &system->last_location_index);
		location->position = *position;
	}
	if (system->first_location_index != NONE)
	{
		s_particle_input_cache cache;
		cache.location = 0;
		cache.particle = 0;
		s_particle_location_datum *location = DATUM(locations, s_particle_location_datum, system->first_location_index);
		cache.system = system;
		cache.mask = 0;
		if (location != cache.location)
		{
			cache.location = location;
			cache.mask = 0;
		}
		cache.particle_inputs_ensure(k_particle_inputs_all);
		particle_location_emit_particle(location, &cache, system, position, velocity);
	}
}

// Creates a particle system from its definition and returns its index, or NONE on failure.
// Any system with an effect needs a free slot in the effect's table, but only systems defined by an effect take one.
// Particle tags of one kind share one interface object, and the lookup here points it at the definition's tag.
// @retail 0x173fd0
long particle_system_create(s_effect_particle_system_definition *definition, long effect_index, long source_tag_index,
	short definition_index, long event_index)
{
	long particle_system_index = NONE;

	if ((bool)((~(definition->flags_low >> _particle_system_is_disabled_bit)) & 1) && definition->tag_index != NONE &&
		particle_get_tag_interface(definition->tag_index) && definition->emitter_count > 0)
	{
		if (effect_index == NONE || effect_has_free_particle_system_slot(effect_index))
		{
			particle_system_index = record_pool_allocate(g_particle_system_pool);
			if (particle_system_index != NONE)
			{
				s_particle_system_datum *particle_system = DATUM(g_particle_system_pool, s_particle_system_datum, particle_system_index);

				particle_system->flags = k_particle_system_emitting_flag | k_particle_system_simulating_flag;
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

				// Draw the random inputs shared by all particles in this system.
				for (long i = 0; i < (long)NUMBEROF(particle_system->random); i++)
				{
					g_random_seeds->local_seed = g_random_seeds->local_seed * k_random_multiplier + k_random_increment;
					particle_system->random[i] = (real)(g_random_seeds->local_seed >> (long)k_random_result_shift) *
						(1.0f / k_random_word_maximum_real);
				}

				// Remember the source definition and start with empty location and child lists.
				particle_system->tag_index = source_tag_index;
				particle_system->effect_index = effect_index;
				particle_system->next_index = NONE;
				particle_system->previous_index = NONE;
				particle_system->first_location_index = NONE;
				particle_system->last_location_index = NONE;
				particle_system->definition_index = definition_index;
				particle_system->event_index = event_index;
				particle_system->first_child_index = NONE;
				particle_system->last_child_index = NONE;
				particle_system->parent = 0;
				particle_system->parent_particle_index = NONE;
				particle_system->color = k_default_effect_color;
			}
			else
			{
				// The pool of systems is full. The time of the failure is noted at most once a minute.
				long game_time = g_game_time_globals->game_time;

				if (game_time - g_particle_system_pool_exhausted_time > g_game_time_globals->ticks_per_second * k_seconds_per_minute)
					g_particle_system_pool_exhausted_time = game_time;
			}
			if (particle_system_index != NONE && effect_index != NONE && TAG_GROUP(source_tag_index) == _tag_code_effect)
				effect_new_slot_for_particle_system(effect_index, (long)definition, particle_system_index);
		}
	}
	return particle_system_index;
}

// Returns the definition this system was made from, or null for an unsupported source tag.
// The definition belongs to an effect, a breakable surface or the particle that the system is attached to.
// @retail 0x1751d0
s_effect_particle_system_definition *s_particle_system_datum::find_definition()
{
	long index = tag_index;
	switch (TAG_GROUP(index))
	{
	case _tag_code_effect:
		return &TAG_GET(s_effect_definition, index)->events[event_index].particle_systems[definition_index];
	case _tag_code_breakable_surface:
		return &TAG_GET(s_breakable_surface_tag, index)->particle_effects[definition_index];
	case _tag_code_particle_model:
	case _tag_code_particle:
	{
		c_particle_tag_interface *parent_tag_interface = particle_get_tag_interface(parent->find_definition()->tag_index);
		long child_index = definition_index;
		return parent_tag_interface->particle_system_at((word)child_index);
	}
	}
	return 0;
}

// Makes a system emit for one step at matrix, the place of a marker or of the particle that a child system follows.
// Moves the location that spawn->location_index selects to that place and updates its emitters. Then sets
// spawn->location_index to the next location in the system's list. NONE requests a new location.
// Failure to allocate a location leaves the index at NONE and the emission flags set.
// Failure to allocate an emitter still advances the index to the next location.
// step_seconds is the step length and elapsed_seconds the start time, both in seconds.
// for_first_person marks a weapon location and skips distance fading even with a world matrix.
// @retail 0x175270
void particle_system_emit_at_transform(s_particle_system_datum *particle_system, s_particle_system_spawn *spawn,
	transform4x3f const *matrix, bool for_first_person)
{
	s_particle_input_cache cache;
	s_particle_location_datum *particle_location;

	particle_system->flags |= k_particle_system_emitting_flag | k_particle_system_current_emission_flag;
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
		particle_system_link_location(particle_location, &particle_system->first_location_index, &particle_system->last_location_index);
		particle_location->position = matrix->position;
	}
	particle_system->normalized_age = (spawn->step_seconds + spawn->elapsed_seconds) * particle_system->inverse_lifetime;
	particle_location = DATUM(g_particle_location_pool, s_particle_location_datum, spawn->location_index);
	if (particle_system != cache.system)
	{
		cache.system = particle_system;
		cache.mask &= ~k_particle_inputs_of_system;
	}
	if (particle_location != cache.location)
	{
		cache.location = particle_location;
		cache.mask &= ~k_particle_inputs_of_location;
	}
	cache.particle_inputs_ensure(k_particle_inputs_all);
	particle_location_update_emitters(particle_location, for_first_person, spawn->step_seconds,
		particle_system, cache.values, matrix);
	spawn->location_index = particle_location->next_index;
}

/* Sets the system's color from the two that its particle tag asks for. With both flags it is the RGB product of
   light_color and surface_color. uses_surface_color alone gives half of surface_color's RGB. Both cases clear alpha.
   uses_light_color alone copies light_color. With neither flag the color stays unchanged. The last test stands apart
   to match the original's code. */
// @retail 0x175a80
void s_particle_system_datum::particle_system_set_tint(dword light_color, dword surface_color, bool uses_light_color,
	bool uses_surface_color)
{
	color3f color;
	color3f tint_color;

	if (!uses_light_color)
	{
		if (uses_surface_color)
		{
			unpack_color3f(surface_color, &color);
			// The three color components form a vector for scaling.
			vector3f_scale((vector3f *)&color, k_particle_tint_scale, (vector3f *)&color);
		}
	}
	else if (uses_surface_color)
	{
		unpack_color3f(light_color, &color);
		unpack_color3f(surface_color, &tint_color);
		color.red *= tint_color.red;
		color.green *= tint_color.green;
		color.blue *= tint_color.blue;
		this->color = pack_color3f(&color);
	}
	else
	{
		this->color = light_color;
	}
	if (!uses_light_color && uses_surface_color)
		this->color = pack_color3f(&color);
}

// Updates a system and its children and returns true if the system must stay alive.
// On false the caller may delete it. Children can outlive the particles they emit from.
// A system whose cluster is not visible loses its particles unless it persists offscreen.
// @retail 0x174a30
bool particle_system_advance_tree(s_particle_system_datum *particle_system, real dt)
{
	// Remember even an empty emission update so the next step can spread births over time.
	if (particle_system->has_current_emission)
		particle_system->has_previous_emission = true;
	else
		particle_system->has_previous_emission = false;
	particle_system->has_current_emission = false;

	if (!particle_system->persists_offscreen &&
		!bit_vector_test(g_visible_cluster_mask.bits, particle_system->location.cluster_index))
		particle_system_clear_locations(particle_system);
	s_effect_particle_system_definition *definition = particle_system->find_definition();
	long location_index = particle_system->first_location_index;
	while (location_index != NONE)
	{
		s_particle_location_datum *location = DATUM(g_particle_location_pool, s_particle_location_datum, location_index);
		definition->particle_location_update_particles(particle_system, dt, location);
		location_index = location->next_index;
	}

	// Each child follows the particle that spawned it while that particle still exists.
	c_particle_tag_interface *tag_interface = particle_get_tag_interface(definition->tag_index);
	long const *marker_names = tag_interface->marker_names();
	long child_index = particle_system->first_child_index;
	while (child_index != NONE)
	{
		transform4x3f matrix;
		s_particle_system_datum *child = DATUM(g_particle_system_pool, s_particle_system_datum, child_index);
		long next_index = child->next_index;
		s_particle_datum *particle = (s_particle_datum *)record_pool_lookup_checked(g_particle_pool, child->parent_particle_index);
		if (particle)
		{
			if (child->source_location_index != NONE && child->source_location_index < tag_interface->marker_name_count())
			{
				// Only the up and down markers override the direction opposite the motion.
				long marker = marker_names[child->source_location_index];
				switch (marker)
				{
				case _marker_effect_up:
					matrix.forward = *g_real_math_up3d;
					matrix.up = *g_real_math_forward3d;
					matrix.left = *g_real_math_left3d;
					break;
				case _marker_effect_down:
					matrix.forward = *g_real_math_down3d;
					matrix.up = *g_real_math_backward3d;
					matrix.left = *g_real_math_left3d;
					break;
				default:
				{
					vector3f_scale(&particle->velocity, -1.0f, &matrix.forward);
					vector3f_normalize_get_length(&matrix.forward);
					vector3f_get_any_perpendicular(&matrix.forward, &matrix.up);
					cross3f(&matrix.forward, &matrix.up, &matrix.left);
					break;
				}
				}
			}
			else
			{
				vector3f_scale(&particle->velocity, -1.0f, &matrix.forward);
				normalize3d(&matrix.forward);
				vector3f_get_any_perpendicular(&matrix.forward, &matrix.up);
				cross3f(&matrix.forward, &matrix.up, &matrix.left);
			}
			(void)matrix.forward.k; /* written this way to match the original's code */
			matrix.position = particle->position;
			matrix.scale = 1.0f;

			// Use the particle's current position and subtract one step from its current age in seconds.
			// The result can be negative after the age wraps.
			dword color = particle_system->color;
			s_particle_system_spawn spawn;
			spawn.elapsed_seconds = particle->normalized_age / particle->inverse_lifetime - dt;
			spawn.step_seconds = dt;
			spawn.location_index = child->first_location_index;
			s_effect_particle_system_definition *child_definition = child->find_definition();
			c_particle_tag_interface *child_tag_interface = particle_object_for_tag(child_definition->tag_index);
			child->particle_system_set_tint(color, k_opaque_white, child_tag_interface->uses_light_color(),
				child_tag_interface->uses_surface_color());
			particle_system_emit_at_transform(child, &spawn, &matrix, false);
		}

		// A child can outlive its parent particle. Remove it when its own tree finishes.
		if (!particle_system_advance_tree(child, dt))
		{
			particle_system_unlink(child, &particle_system->first_child_index, &particle_system->last_child_index);
			particle_system_destroy_tree(child_index);
		}
		child_index = next_index;
	}

	// Clear is_emitting, so the test of it below is never true. The next emission sets it again
	// (particle_system_emit_at_transform). While it is set, the particles of a system with recycles_particles
	// start over at the end of their life instead of dying (particle_emitter_update_particles).
	// The saved emission flag keeps even an empty system alive for another step. A child also keeps
	// its parent alive.
	particle_system->is_emitting = false;
	return particle_system_count_particles(particle_system) > 0 && TEST_FIELD_BIT(particle_system->simulates_particles) ||
		TEST_FIELD_BIT(particle_system->is_emitting) || particle_system->first_child_index != NONE ||
		particle_system->has_previous_emission;
}

/* Two fields by their offsets, to match the original's code */
#define LOCATION_LAST_VISIBLE_FRAME(location) \
	(*(dword *)((byte *)(location) + offsetof(s_particle_location_datum, last_visible_frame)))
#define PARTICLE_SYSTEM_FLAGS(system) \
	(*(word const *)((byte const *)(system) + offsetof(s_particle_system_datum, flags)))

// Queues a system and its children for drawing. first_person_locations selects first-person or
// world locations. camera_relative converts the sort position to world space and bypasses culling.
// For menu effects, force_visible ignores cluster visibility and skips tests against the visible
// volumes (frustums) through the cluster's openings. Distance fading still applies outside the sky.
// @retail 0x174420
void __stdcall particle_system_queue_tree(long system_index, bool first_person_locations,
	bool camera_relative, bool force_visible)
{
	s_particle_system_datum *system = DATUM(g_particle_system_pool, s_particle_system_datum, system_index);
	// Find the shader stages that draw this system.
	if (particle_get_tag_interface(system->find_definition()->tag_index))
	{
		s_effect_particle_system_definition *tag_definition = system->find_definition();
		long const *template_index;
		long tag_index = tag_definition->tag_index;
		dword group = TAG_GROUP(tag_index);
		if (group == _tag_code_particle_model || group == _tag_code_particle)
			template_index = particle_get_tag_interface(tag_index)->shader_reference();
		else
			template_index = TAG_MATERIAL_REFERENCE(tag_index);
		s_shader_pass_tables *tables = TAG_GET(s_material_shader_template, *template_index)->tables;
		dword stage_mask = tables->groups->stage_mask;

		// Read the definition again after the shader lookup, as the original compiler expects.
		s_effect_particle_system_definition *definition = system->find_definition();
		if (!TEST_FIELD_BIT(definition->is_hidden))
		{
			s_particle_render_request request;
			request.system = system;
			long index = system->first_location_index;
			real bias = definition->sort_depth_bias * k_particle_sort_depth_unit;

			// Camera-relative effects need the camera axes to find their sort position.
			matrix3x3 camera_axes;
			/* The volatile read matches the original's code. */
			if (*(volatile bool *)&camera_relative)
			{
				camera_axes.forward = g_render_view_storage.camera.forward;
				cross3f_staged(&g_render_view_storage.camera.up, &g_render_view_storage.camera.forward, &camera_axes.left);
				camera_axes.up = g_render_view_storage.camera.up;
			}

			// The location's flag decides whether it can queue a draw.
			while (index != NONE)
			{
				request.location = DATUM(g_particle_location_pool, s_particle_location_datum, index);
				bool first_person_location = request.location->for_first_person != 0;
				if (first_person_locations == first_person_location)
				{
					// Camera-relative locations bypass the visibility tests.
					bool draw = true;
					point3f position;
					if (camera_relative)
					{
						// Both positions serve as vectors until the camera origin is added.
						vector3f_rotate_into_axes(&camera_axes, (vector3f const *)&request.location->position, (vector3f *)&position);
						position.x = g_render_view_storage.camera.position.x + position.x;
						position.y = g_render_view_storage.camera.position.y + position.y;
						position.z = g_render_view_storage.camera.position.z + position.z;
						LOCATION_LAST_VISIBLE_FRAME(request.location) = g_render_frame_number;
					}
					else
					{
						long cluster = system->location.cluster_index;
						bool in_sky = cluster_is_in_current_sky(cluster) ||
							(bool)(((dword)PARTICLE_SYSTEM_FLAGS(system) >> _particle_system_in_sky_bit) & 1);
						bool cluster_in_view = (g_visibility_camera_query.found_cluster_bits[cluster >> k_bit_vector_dword_shift] &
							(1 << (cluster & k_bit_vector_dword_mask))) != 0;
						if (force_visible || TEST_FIELD_BIT(definition->ignores_cluster_visibility) || cluster_in_view || in_sky)
						{
							// Use the main camera instead of cluster frustums when ignoring cluster visibility.
							if (!in_sky && !force_visible)
							{
								if (!TEST_FIELD_BIT(definition->ignores_cluster_visibility))
								{
									bool contained = false;
									// The original sign-extends the one-byte position of the cluster in the visible
									// cluster list.
									long cluster_position = ((signed char *)g_visibility_camera_query.found_cluster_positions)[cluster];
									draw = frustum_set_test_sphere(g_visibility_camera_query.found_clusters,
										cluster_position,
										&request.location->bounds_center, request.location->bounds_radius, &contained);
								}
								else
									// The sphere test uses the bounds and planes of the main camera's volume.
									draw = frustum_classify_sphere(
										(s_sphere_frustum const *)&g_visibility_camera_query.found_clusters->cameras[0].volume,
										&request.location->bounds_center, request.location->bounds_radius) != _frustum_sphere_outside;
							}
							if (draw)
							{
								// A location that passes culling counts as seen even when it fades out.
								if (in_sky)
									system->is_in_sky = true;
								else
									system->is_in_sky = false;
								vector3f delta =
								{
									request.location->position.x - g_render_view_storage.camera.position.x,
									request.location->position.y - g_render_view_storage.camera.position.y,
									request.location->position.z - g_render_view_storage.camera.position.z
								};
								if (!in_sky)
								{
									real distance = (real)(sqrt(delta.k * delta.k + delta.j * delta.j + delta.i * delta.i) *
										g_render_view_storage.camera.scale);
									draw = particle_get_distance_fade(definition, distance) > 0.0f;
								}
								else
									draw = true;
								LOCATION_LAST_VISIBLE_FRAME(request.location) = g_render_frame_number;
							}
						}
						/* If the cluster fails the outer test, draw keeps its initial value of true. */
						position = request.location->position;
					}
					if (draw)
					{
						// The bias moves only the sort position, along the view.
						position.x += g_frame_storage.camera.forward.i * bias;
						position.y += g_frame_storage.camera.forward.j * bias;
						position.z += g_frame_storage.camera.forward.k * bias;
						// Transparent draws carry one location. Material draws walk the whole system.
						// The material call ignores the part type. Its stage masks keep every requested
						// stage and add none.
						if (stage_mask & RENDER_MODE_FLAG(_render_mode_transparent))
							transparent_queue_add_callback(sizeof(request), &position,
								(t_transparent_draw_callback)particle_on_transparent_draw, &request);
						if (stage_mask & ~RENDER_MODE_FLAG(_render_mode_transparent))
						{
							s_effect_particle_system_definition *record_definition =
								system->find_definition();
							render_queue_add_material(_render_queue_view, record_definition->tag_index,
								0.0f, _material_detail_always_best, NONE, NONE, 0,
								(t_record_fill)particle_fill_sort_record, (dword)particle_system_on_material_draw, (void *)system_index);
						}
					}
				}
				else // Mark the location as seen so the simulation keeps its particles.
					LOCATION_LAST_VISIBLE_FRAME(request.location) = g_render_frame_number;
				index = request.location->next_index;
			}
		}
	}

	// Pass the sky state on to the children even when the parent was hidden.
	for (long child_index = system->first_child_index; child_index != NONE; )
	{
		s_particle_system_datum *child = DATUM(g_particle_system_pool, s_particle_system_datum, child_index);
		if (system->is_in_sky)
			child->is_in_sky = true;
		else
			child->is_in_sky = false;
		particle_system_queue_tree(child_index, first_person_locations, camera_relative, force_visible);
		child_index = child->next_index;
	}
}

// Queues the roots that the current view can see, with their children. The first-person pass takes the effects on
// the viewer's own weapon in first person, the other pass takes the rest. While the viewer zooms,
// draws_when_zoomed selects both passes or neither for that weapon's effects. In first person the effects on the
// viewer's unit that are for third person only stay out.
// @retail 0x174220
void __stdcall particle_systems_queue_for_view(bool first_person_pass)
{
	s_record_pool *systems = g_particle_system_pool;
	long index = data_datum_index(systems, record_pool_get_next_used_index(systems, 0));
	while (index != NONE)
	{
		long weapon_view_index = NONE;
		s_particle_system_datum *system = DATUM(systems, s_particle_system_datum, index);
		// Start at roots with locations. Some tags bypass the cluster visibility test.
		s_effect_particle_system_definition *definition = system->find_definition();
		short cluster = system->location.cluster_index;
		if (cluster != NONE &&
			(TEST_FIELD_BIT(definition->ignores_cluster_visibility) ||
			 bit_vector_test(g_visibility_camera_query.found_cluster_bits, cluster) || cluster_is_in_current_sky(cluster)) &&
			system->parent_particle_index == NONE && system->first_location_index != NONE)
		{
			long effect_index = system->effect_index;
			definition = system->find_definition();
			if (effect_index != NONE)
				weapon_view_index = DATUM(g_effects, s_effect_datum, effect_index)->weapon_view_index;
			bool first_person = false;
			if (g_render_view_storage.view_context.local_user != NONE &&
				camera_get_view_type(g_render_view_storage.view_context.local_user) == _camera_view_first_person)
				first_person = true;
			bool viewer_weapon = weapon_view_index != NONE &&
				g_render_view_storage.view_context.local_user == weapon_view_index && first_person;
			bool on_viewer_unit = first_person ? effect_index != NONE &&
				effect_is_on_user_unit(effect_index, g_render_view_storage.view_context.local_user) : false;
			// A requested zoom level overrides the pass choice for the viewer's own weapon.
			bool draw = viewer_weapon == first_person_pass;
			bool camera_relative = false;
			if (viewer_weapon)
			{
				if (g_render_view_storage.view_context.local_user != NONE &&
					g_player_control_globals->entries[g_render_view_storage.view_context.local_user].desired_zoom_level != NONE)
					draw = definition->draws_when_zoomed;
				if (definition->coordinate_system != _particle_world_space)
					camera_relative = true;
			}
			else if (on_viewer_unit && definition->location_mode == _effect_location_third_person_only)
				draw = false;
			if (draw)
				particle_system_queue_tree(index, viewer_weapon, camera_relative, false);
		}
		long next_index = index == NONE ? 0 : (index & k_record_pool_index_mask) + 1;
		systems = g_particle_system_pool;
		index = data_datum_index(systems, record_pool_get_next_used_index(systems, next_index));
	}
}

/* Reads s_effect_particle_system_definition::recycles_particles from the low byte of the flags.
   The definition declares the same field in a word. The byte read matches the original's code. */
struct s_particle_system_tag_flags
{
	byte bytes_before_flags[offsetof(s_effect_particle_system_definition, flags_low)];
	byte : 2;
	byte recycles_particles : 1;
	byte : 5;
};

// Tells whether an emitter accrues new particles only while its particle list is empty.
// @retail 0x173b80
long particle_definition_accrues_only_when_empty(s_effect_particle_system_definition *definition)
{
	return ((s_particle_system_tag_flags *)definition)->recycles_particles;
}
