// Moves the particles of an emitter from tick to tick, removes the dead ones and keeps the bounding sphere of
// their location up to date.

#include "base_definitions.h"
#include "effects.h"
#include <math.h>
#include "record_pool.h"
#include "particle_death_and_bsp_shapes.h"
#include "particle_motion_rules.h"
#include "particle_locations.h"
#include "object_render_cache.h"
#include "particle_records.h"
#include "tag_function_data.h"
#include "particle_tag_interface.h"

// @flags /O2 /arch:SSE /Gr

/* The squared speed at which a particle on a floor comes to rest, equivalent to 0.25 units per second. */
#define k_particle_rest_speed_squared 0.0625f

/* The box around the particles of a location */
struct s_particle_position_bounds
{
	real minimum_x;
	real maximum_x;
	real minimum_y;
	real maximum_y;
	real minimum_z;
	real maximum_z;
};

/* Two views of s_particle_system_datum::flags. They read the flags as a byte and as a word to match the original's
   code. */
struct s_particle_system_activity_flags
{
	byte is_emitting : 1;
	byte : 7;
};

struct s_particle_system_simulation_flags
{
	word : 3;
	word simulates_particles : 1;
	word : 2;
	word recycles_particles : 1;
	word : 9;
};

// Ages and moves the particles of an emitter, removes the dead ones, widens the bounds to hold the others and
// applies the motion rules to them. An expiry can stop simulation for the whole system.
// @retail 0x247140
void particle_emitter_update_particles(s_particle_emitter_datum *emitter, s_particle_system_datum *system,
	s_particle_location_datum *location, s_effect_particle_system_definition const *definition, real dt,
	s_particle_position_bounds *bounds, s_particle_emitter_definition const *emitter_definition)
{
	s_particle_system_activity_flags const *activity_flags =
		(s_particle_system_activity_flags const *)((byte const *)system + offsetof(s_particle_system_datum, flags));
	s_particle_system_simulation_flags const *simulation_flags =
		(s_particle_system_simulation_flags const *)((byte const *)system + offsetof(s_particle_system_datum, flags));
	byte *motion_rules = emitter_definition->motion_rules_index != NONE ?
		g_tag_instances[emitter_definition->motion_rules_index & k_tag_index_mask].bytes : 0;
	c_particle_tag_interface *tag_interface = particle_get_tag_interface(definition->tag_index);
	if (TEST_FIELD_BIT(simulation_flags->simulates_particles))
	{
		long particle_index = emitter->first_particle_index;
		s_particle_datum *previous_particle = 0;
		bool has_expired_particle = false;
		while (particle_index != NONE)
		{
			s_particle_datum *particle = &((s_particle_datum *)g_particle_pool->data)[particle_index & k_record_pool_index_mask];
			long next_particle_index = particle->next_index;
			// Its age. At the end of its life it starts over or dies.
			particle->normalized_age += particle->inverse_lifetime * dt;
			if (particle->normalized_age > 1.0f)
			{
				if (TEST_FIELD_BIT(simulation_flags->recycles_particles) && activity_flags->is_emitting)
				{
					particle->normalized_age -= (real)real_truncate(particle->normalized_age);
				}
				else if ((definition->flags_high & k_particle_system_recycles_while_visible_high_flag) &&
					location->distance_fade > 0.0f)
				{
					particle->normalized_age -= (real)real_truncate(particle->normalized_age);
				}
				else
				{
					particle->flags |= k_particle_dead_flag;
					has_expired_particle = true;
				}
			}

			// A particle that comes to rest here is first tested for death at rest on the next update.
			if (!(particle->flags & (k_particle_dead_flag | k_particle_at_rest_flag)) && particle->normalized_age <= 1.0f)
			{
				if ((particle->flags & k_particle_on_floor_flag) &&
					!(particle->velocity.i * particle->velocity.i +
					particle->velocity.j * particle->velocity.j +
					particle->velocity.k * particle->velocity.k > k_particle_rest_speed_squared))
					particle->flags |= k_particle_at_rest_flag;
				else
				{
					particle->position.x += particle->velocity.i * dt;
					particle->position.y += particle->velocity.j * dt;
					particle->position.z += particle->velocity.k * dt;
					particle->flags &= ~k_particle_on_floor_flag;
					particle->rotation_phase += particle->rotation_rate * dt;
				}
			}
			else if ((bool)((particle->flags >> _particle_at_rest_bit) & 1) && tag_interface->dies_at_rest())
				particle->flags |= k_particle_dead_flag;

			// Include each survivor in the bounds. For a dead particle, repair the link from the last survivor.
			if (!(particle->flags & k_particle_dead_flag))
			{
				previous_particle = particle;
				bounds->minimum_x = bounds->minimum_x > particle->position.x ? particle->position.x : bounds->minimum_x;
				bounds->minimum_y = bounds->minimum_y > particle->position.y ? particle->position.y : bounds->minimum_y;
				bounds->minimum_z = bounds->minimum_z > particle->position.z ? particle->position.z : bounds->minimum_z;
				bounds->maximum_x = bounds->maximum_x > particle->position.x ? bounds->maximum_x : particle->position.x;
				bounds->maximum_y = bounds->maximum_y > particle->position.y ? bounds->maximum_y : particle->position.y;
				bounds->maximum_z = bounds->maximum_z > particle->position.z ? bounds->maximum_z : particle->position.z;
			}
			else
			{
				particle_on_death(system, particle, emitter);
				record_pool_release(g_particle_pool, particle_index);
				if (previous_particle)
					previous_particle->next_index = next_particle_index;
				else
					emitter->first_particle_index = next_particle_index;
			}
			particle_index = next_particle_index;
		}

		// The bounds and removal pass is over. A collision that kills a particle leaves it linked until the next pass.
		if (motion_rules && emitter->first_particle_index != NONE)
			particle_apply_motion_rules((s_particle_motion_rules *)motion_rules, emitter->first_particle_index,
				system, location, dt);
		if ((definition->flags_low & k_particle_system_stops_on_first_expiry_low_flag) && has_expired_particle)
			system->simulates_particles = false;
	}
}

// Updates the particles of a location while the system simulates them and estimates the sphere around them.
// A location last counted as visible before the previous frame loses its particles, unless the system persists
// offscreen.
// @retail 0x248750
void s_effect_particle_system_definition::particle_location_update_particles(s_particle_system_datum *system, real dt,
	s_particle_location_datum *location)
{
	s_effect_particle_system_definition const *definition = this;
	real maximum_scale = 0.0f;
	s_particle_position_bounds bounds;
	bounds.minimum_x = bounds.maximum_x = location->position.x;
	bounds.minimum_y = bounds.maximum_y = location->position.y;
	bounds.minimum_z = bounds.maximum_z = location->position.z;
	long emitter_definition_index = 0;
	long emitter_index = location->first_emitter_index;
	while (emitter_index != NONE)
	{
		s_particle_emitter_datum *emitter =
			&((s_particle_emitter_datum *)g_particle_emitter_pool->data)[emitter_index & k_record_pool_index_mask];
		if (emitter_definition_index < definition->emitter_count)
		{
			s_particle_emitter_definition *emitter_definition = &definition->emitters[emitter_definition_index];
			real emitter_maximum_scale = ((s_function_data *)&emitter_definition->scale.function)->get_range_maximum();
			if (emitter_maximum_scale > maximum_scale)
				maximum_scale = emitter_maximum_scale;
		}
		particle_emitter_update_particles(emitter, system, location, definition, dt, &bounds,
			&definition->emitters[emitter_definition_index]);
		emitter_index = emitter->next_index;
		++emitter_definition_index;
	}
	if (location->signed_last_visible_frame + 1 < (long)g_render_frame_number && !TEST_FIELD_BIT(definition->persists_offscreen))
	{
		for (long cleared_emitter_index = location->first_emitter_index; cleared_emitter_index != NONE; )
		{
			s_particle_emitter_datum *cleared_emitter =
				&((s_particle_emitter_datum *)g_particle_emitter_pool->data)[cleared_emitter_index & k_record_pool_index_mask];
			particle_emitter_clear_particles(cleared_emitter);
			cleared_emitter_index = cleared_emitter->next_index;
		}
	}

	// The sphere encloses the box of the particles, with room for the largest one. The box was measured before the
	// clearing above. It starts at the location and takes in each position as the particle stores it, also where that
	// position is relative to the emitter and not in world space.
	location->bounds_center.x = (bounds.minimum_x + bounds.maximum_x) * 0.5f;
	location->bounds_center.y = (bounds.minimum_y + bounds.maximum_y) * 0.5f;
	location->bounds_center.z = (bounds.minimum_z + bounds.maximum_z) * 0.5f;
	vector3f half_extents;
	half_extents.i = bounds.maximum_x - location->bounds_center.x;
	half_extents.j = bounds.maximum_y - location->bounds_center.y;
	half_extents.k = bounds.maximum_z - location->bounds_center.z;
	c_particle_tag_interface *tag_interface = particle_object_for_tag(definition->tag_index);
	location->bounds_radius = tag_interface->maximum_size() * maximum_scale +
		(real)sqrt(half_extents.i * half_extents.i + half_extents.j * half_extents.j + half_extents.k * half_extents.k);
}
