// Makes new particles, at a given point or from the shape of an emitter, together with the particle systems
// that are attached to each particle.

#include "tag_groups.h"
#include "collision_flags.h"
#include "base_definitions.h"
#include "effects.h"
#include "vector_products.h"
#include "particle_spawning.h"
#include "particle_spawn_parameters.h"
#include "particle_simulation_and_rendering.h"
#include "record_pool.h"
#include "particle_locations.h"
#include "matrix_products.h"
#include "particle_motion_rules.h"
#include "particle_effects.h"
#include "particle_property_inputs.h"
#include "particle_records.h"
#include "collision_queries.h"
#include "collision_result.h"

// @flags /O2 /arch:SSE /Gr

#if GAME_BUILD
/* The PC version works in double precision here, because the original keeps the number in a wider register
   until it is cut to a word. */
typedef double t_particle_random_fraction;
PRIVATE __forceinline void particle_spawn_random_fraction(dword *seed, double &fraction)
{
	fraction = (double)_random(seed, 0, 0) * (1.f / 65535.f);
}
#else
typedef real t_particle_random_fraction;
PRIVATE __forceinline void particle_spawn_random_fraction(dword *seed, real &fraction)
{
	fraction = random_next_real(seed, 0, 0);
}
#endif

// Uses the first emitter's speed along the given direction unless the velocity is nearly zero.
// Attached systems get the particle's lifetime. A full particle pool prevents the spawn.
// @retail 0x247fd0
void particle_emitter_spawn_at_point(s_particle_emitter_datum *emitter, s_particle_system_datum *emitting_system,
	point3f const *position, vector3f const *velocity, dword packed_color, s_particle_input_cache *inputs)
{
	long particle_index = record_pool_allocate(g_particle_pool);
	if (particle_index != NONE)
	{
		s_particle_datum *added_particle = &((s_particle_datum *)g_particle_pool->data)[particle_index & 0xffff];
		s_effect_particle_system_definition *system_definition = emitting_system->particle_system_lookup_source_block();
		s_particle_emitter_definition const *spawn_definition = system_definition->emitters;
		added_particle->next_index = emitter->first_particle_index;
		emitter->first_particle_index = particle_index;
		added_particle->flags &= k_particle_collision_countdown_mask | k_particle_created_flag;
		added_particle->flags |= k_particle_created_flag;
		added_particle->collision_countdown = (_random(&g_random_seeds->seed, 0, 0) * k_particle_collision_test_interval) >> 16;
		added_particle->normalized_age = 0.f;
		t_particle_random_fraction random_fraction;
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		added_particle->horizontal_flip_seed = (word)real_truncate(random_fraction * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		added_particle->sequence_seed = (word)real_truncate(random_fraction * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		added_particle->property_seed = (word)real_truncate(random_fraction * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, random_fraction);
		added_particle->mesh_seed = (word)real_truncate(random_fraction * 65535.f);
		added_particle->system_age_at_birth = emitting_system->normalized_age;
		added_particle->rotation_phase = random_real_between(&g_random_seeds->seed, 0, 0, 0.f, 1.f);
		if (added_particle != inputs->particle)
		{
			inputs->particle = added_particle;
			inputs->mask &= ~k_particle_inputs_of_particle;
		}
		particle_evaluate_inputs(~inputs->mask & k_particle_inputs_of_particle, inputs->system, inputs->location, inputs->particle, inputs->values);
		inputs->mask |= k_particle_inputs_of_particle;
		particle_initialize_at_point(spawn_definition, added_particle, position, inputs->values, velocity);
		added_particle->color = packed_color;
		++emitter->particle_count;
		// The systems that go along with the particle
		c_particle_tag_interface *tag_interface = particle_get_tag_interface(system_definition->tag_index);
		for (long child_index = 0; child_index < tag_interface->particle_system_count(); ++child_index)
		{
			long tag_index = system_definition->tag_index;
			long effect_index = emitting_system->effect_index;
			long child_system_index = particle_system_create(tag_interface->particle_system_at((word)child_index), effect_index,
				tag_index, (short)child_index, NONE);
			tag_interface = particle_object_for_tag(system_definition->tag_index);
			if (child_system_index != NONE)
			{
				s_particle_system_datum *child_system = DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index);
				particle_system_link(DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index),
					&emitting_system->first_child_index, &emitting_system->last_child_index);
				child_system->parent = emitting_system;
				child_system->parent_particle_index = particle_index;
				real lifetime = added_particle->inverse_lifetime > 0.f ? 1.f / added_particle->inverse_lifetime : 0.f;
				child_system->is_emitting = true;
				child_system->normalized_age = 0.f;
				if (lifetime > 0.f)
					child_system->inverse_lifetime = 1.f / lifetime;
				else
					child_system->inverse_lifetime = 1.f;
			}
		}
	}
}

// Creates the location's first emitter if needed and emits one particle from it.
// @retail 0x248cc0
void particle_location_emit_particle(s_particle_location_datum *location, s_particle_input_cache *values, s_particle_system_datum *system,
	point3f const *position, vector3f const *velocity)
{
	s_record_pool *emitter_pool = g_particle_emitter_pool;
	if (location->first_emitter_index == NONE)
	{
		long emitter_index = record_pool_allocate(emitter_pool);
		if (emitter_index == NONE)
			return;
		s_particle_emitter_datum *new_emitter = &((s_particle_emitter_datum *)emitter_pool->data)[emitter_index & 0xffff];
		new_emitter->next_index = NONE;
		new_emitter->particle_count = 0;
		new_emitter->first_particle_index = NONE;
		new_emitter->emission_accumulator = 0.f;
		particle_location_link_emitter(&((s_particle_emitter_datum *)emitter_pool->data)[emitter_index & 0xffff],
			&location->first_emitter_index, &location->last_emitter_index);
	}
	if (location->first_emitter_index != NONE)
		particle_emitter_spawn_at_point(&((s_particle_emitter_datum *)emitter_pool->data)[location->first_emitter_index & 0xffff],
			system, position, velocity, system->color, values);
}

/* The blended start point and the system's age. */
struct s_particle_blend_sample
{
	point3f blend;
	real age;
};

// Makes a particle from the shape of an emitter, unless the system's effect is hidden. step_fraction is the
// fraction of the step before emission, from 0 to 1. Only world space uses it to interpolate the emitter's
// position. Both particle interfaces return NONE for the birth effect, so none is triggered.
// @retail 0x247950
void particle_emitter_spawn_from_shape(s_particle_system_datum *emitting_system, s_particle_emitter_definition const *spawn_definition,
	dword packed_color, real step_fraction, real step_time, real position_scale, s_particle_emitter_datum *emitter, s_particle_input_cache *inputs)
{
	bool is_hidden = false;
	long source_effect_index = emitting_system->effect_index;
	if (source_effect_index != NONE)
	{
		s_effect_datum const *effect = DATUM(g_effects, s_effect_datum, source_effect_index);
		s_effect_datum const *const &effect_reference = effect; // written this way to match the original's code
		is_hidden = ((effect_reference->flags_low >> _effect_is_hidden_bit) & 1) != 0;
	}
	if (is_hidden)
		return;
	long particle_index = record_pool_allocate(g_particle_pool);
	if (particle_index != NONE)
	{
		s_particle_blend_sample blend_sample;
		s_particle_datum *added_particle = DATUM(g_particle_pool, s_particle_datum, particle_index);
		s_effect_particle_system_definition *system_definition = emitting_system->particle_system_lookup_source_block();
		added_particle->next_index = emitter->first_particle_index;
		emitter->first_particle_index = particle_index;
		added_particle->flags &= k_particle_collision_countdown_mask | k_particle_created_flag;
		added_particle->flags |= k_particle_created_flag;
		added_particle->collision_countdown = random_index(&g_random_seeds->seed, k_particle_collision_test_interval);
		added_particle->normalized_age = 0.f;
		t_particle_random_fraction last_sample;
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		added_particle->horizontal_flip_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		added_particle->sequence_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		added_particle->property_seed = (word)real_truncate(last_sample * 65535.f);
		particle_spawn_random_fraction(&g_random_seeds->seed, last_sample);
		added_particle->mesh_seed = (word)real_truncate(last_sample * 65535.f);
		blend_sample.age = emitting_system->normalized_age;
		added_particle->system_age_at_birth = blend_sample.age;
		if (added_particle != inputs->particle)
		{
			inputs->particle = added_particle;
			inputs->mask &= ~k_particle_inputs_of_particle;
		}
		particle_evaluate_inputs(~inputs->mask & k_particle_inputs_of_particle, inputs->system, inputs->location, inputs->particle, inputs->values);
		inputs->mask |= k_particle_inputs_of_particle;
		particle_initialize_from_shape(inputs->values, added_particle, spawn_definition, emitting_system);
		added_particle->position.x = position_scale * added_particle->position.x;
		added_particle->position.y = position_scale * added_particle->position.y;
		added_particle->position.z = position_scale * added_particle->position.z;
		// The age gains the part of the step before the particle leaves; in the emitter's own space its
		// motion gains the part after.
		added_particle->normalized_age += step_fraction * step_time * added_particle->inverse_lifetime;
		short const coordinate_system = system_definition->coordinate_system;
		short const &coordinate_system_reference = coordinate_system; // written this way to match the original's code
		if (coordinate_system_reference == 0)
		{
			vector3f const *velocity;
			if (source_effect_index != NONE)
			{
				s_effect_datum const *effect = DATUM(g_effects, s_effect_datum, emitting_system->effect_index);
				s_effect_datum const *const &effect_reference = effect;
				velocity = &effect_reference->velocity;
			}
			else
				velocity = g_real_math_zero_vector3d;
			real remaining = 1.f - step_fraction;
			blend_sample.blend.x = emitter->position.x * step_fraction;
			blend_sample.blend.x += emitter->previous_position.x * remaining;
			blend_sample.blend.y = emitter->previous_position.y * remaining;
			blend_sample.blend.y += emitter->position.y * step_fraction;
			blend_sample.blend.z = emitter->previous_position.z * remaining;
			blend_sample.blend.z += emitter->position.z * step_fraction;
			matrix3x3_apply_to_vector(&emitter->rotation, (vector3f *)&added_particle->position, (vector3f *)&added_particle->position);
			added_particle->position.x = blend_sample.blend.x + added_particle->position.x;
			added_particle->position.y = blend_sample.blend.y + added_particle->position.y;
			added_particle->position.z = blend_sample.blend.z + added_particle->position.z;
			matrix3x3_apply_to_vector(&emitter->rotation, &added_particle->velocity, &added_particle->velocity);
			if (spawn_definition->shape == _particle_emitter_shape_disc)
			{
				// The particle rests on the surface found in the one unit above it, or dies if there is none.
				point3f probe_point = added_particle->position;
				vector3f probe_dir;
				s_collision_test_result collision;
				vector3f_assign(&probe_dir, 0.f, 0.f, -1.f);
				collision.material_type = NONE;
				probe_point.z += 1.f;
				if (collision_trace_line(k_collision_level_geometry_mask, &probe_point, &probe_dir, NONE, NONE, &collision))
				{
					vector3f const *surface_normal = &collision.plane.n;
					vector3f_add_scaled((vector3f const *)&collision.point, surface_normal, k_particle_distance_from_surface, (vector3f *)&added_particle->position);
					added_particle->flags |= k_particle_at_rest_flag | k_particle_touches_surface_flag;
					added_particle->velocity = *surface_normal;
				}
				else
					added_particle->flags |= k_particle_dead_flag;
			}
			if (TEST_FIELD_BIT(system_definition->inherits_velocity))
			{
				added_particle->velocity.i += velocity->i;
				added_particle->velocity.j = velocity->j + added_particle->velocity.j;
				added_particle->velocity.k = velocity->k + added_particle->velocity.k;
			}
		}
		else
		{
			real remaining_time = (1.f - step_fraction) * step_time;
			added_particle->position.x = added_particle->velocity.i * remaining_time + added_particle->position.x;
			added_particle->position.y = added_particle->velocity.j * remaining_time + added_particle->position.y;
			added_particle->position.z = added_particle->velocity.k * remaining_time + added_particle->position.z;
		}
		added_particle->color = packed_color;
		++emitter->particle_count;
		// The systems that go along with the particle, and the effect of its birth
		c_particle_tag_interface *tag_interface = particle_get_tag_interface(system_definition->tag_index);
		{
			s_particle_impact birth;
			birth.material_index = NONE;
			for (long child_index = 0; child_index < tag_interface->particle_system_count(); ++child_index)
			{
				long tag_index = system_definition->tag_index;
				long effect_index = emitting_system->effect_index;
				long child_system_index = particle_system_create(tag_interface->particle_system_at((word)child_index),
					effect_index, tag_index, child_index, NONE);
				long system_tag_index = system_definition->tag_index;
				c_particle_tag_interface *tag_obj = 0;
				byte const *group_bytes = (byte const *)&g_tag_instances[(short)system_tag_index];
				byte const *const &tag_ref = group_bytes;
				switch (*(dword const *)tag_ref)
				{
				case _tag_code_particle: tag_obj = (c_particle_tag_interface *)&g_particle_tag_interface; break;
				case _tag_code_particle_model: tag_obj = (c_particle_tag_interface *)&g_particle_model_tag_interface; break;
				}
				if (tag_obj)
					tag_obj->initialize(system_tag_index);
				tag_interface = tag_obj;
				if (child_system_index != NONE)
				{
					s_particle_system_datum *child_system = DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index);
					particle_system_link(DATUM(g_particle_system_pool, s_particle_system_datum, child_system_index),
					&emitting_system->first_child_index, &emitting_system->last_child_index);
					child_system->parent = emitting_system;
					child_system->parent_particle_index = particle_index;
					real lifetime = added_particle->inverse_lifetime > 0.f ? 1.f / added_particle->inverse_lifetime : 0.f;
					child_system->is_emitting = true;
					child_system->normalized_age = 0.f;
					if (lifetime > 0.f)
						child_system->inverse_lifetime = 1.f / lifetime;
					else
						child_system->inverse_lifetime = 1.f;
				}
			}
			if (tag_interface->birth_effect_index() != NONE)
			{
				particle_impact_set(&birth, &added_particle->position, &added_particle->velocity, g_real_math_up3d, 0);
				system_definition = emitting_system->particle_system_lookup_source_block();
				long definition_tag_index = system_definition->tag_index;
				long birth_effect_index = tag_interface->birth_effect_index();
				dword birth_effect_group = tag_interface->birth_effect_group();
				particle_trigger_effect(added_particle, definition_tag_index, birth_effect_group, birth_effect_index, &birth);
			}
		}
	}
}
