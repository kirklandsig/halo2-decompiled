// @flags /O2 /Ob1 /arch:SSE /Gr
// The update of a particle location, a place in the world where a particle system emits: its fade by
// distance, and the emitters it needs.

#include "data_array.h"
#include "base_definitions.h"
#include "effects.h"
#include "particle_location_emission.h"
#include "vector_magnitudes.h"
#include "cutscene_state.h"
#include "record_pool.h"
#include "particle_property_inputs.h"
#include "value_limits.h"

// Moves the particle location and updates its emitters in definition order, adding missing ones until the pool
// fills. The distance fade uses the greatest visibility across the first user_count camera slots.
// First person particles bypass the distance test.
// @retail 0x248970
void particle_location_update_emitters(s_particle_location_datum *location, bool for_first_person, real time_step,
	s_particle_system_datum *particle_system, real *input_values, transform4x3f const *source_transform)
{
	long emitter_index = location->first_emitter_index;
	s_effect_particle_system_definition *definition = particle_system->find_definition();
	long emitter_count = definition->emitter_count;
	location->position = source_transform->position;
	location->for_first_person = for_first_person;

	// Test the near and far fade ranges at each sampled camera's zoom level.
	// Sampling a camera requires a loaded structure. Otherwise viewer stays null.
	// During a cutscene or in the sky, each sampled camera contributes full visibility.
	if (!for_first_person)
	{
		location->distance_fade = 0.f;
		for (long viewer_index = 0; viewer_index < g_local_player_assignments->user_count; ++viewer_index)
		{
			s_camera_observer_view const *viewer = 0;
			if (viewer_index != NONE && g_scenario_loaded_structure != NONE)
				viewer = &g_camera_observer_cameras[viewer_index].view;
			vector3f offset;
			vector3d_from_points3d(&viewer->position, &location->position, &offset);
			/* The ratio of current to default field of view makes a zoomed view count as closer. */
			real view_distance = magnitude3d(&offset) * viewer->field_of_view_ratio;
			real fade = 0.f;
			if (g_cutscene_globals && g_cutscene_globals->is_playing)
				fade = 1.f;
			else if (view_distance > definition->near_distance && definition->far_distance > view_distance)
			{
				if (definition->near_fade_range + definition->near_distance > view_distance)
					fade = (view_distance - definition->near_distance) * definition->near_fade_scale;
				else if (view_distance > definition->far_distance - definition->far_fade_range)
					fade = (definition->far_distance - view_distance) * definition->far_fade_scale;
				else
					fade = 1.f;
			}
			location->distance_fade = MAX(location->distance_fade,
				MAX(fade, TEST_FIELD_BIT(particle_system->is_in_sky) ? 1.f : 0.f));
		}
	}
	else
		location->distance_fade = 1.f;
	input_values[_particle_input_distance_fade] = location->distance_fade;

	// Walk the list in definition order, appending missing emitters until the pool fills.
	for (long emitter_definition_index = 0; emitter_definition_index < emitter_count; ++emitter_definition_index)
	{
		s_record_pool *emitter_pool = g_particle_emitter_pool;
		if (emitter_index == NONE)
		{
			long new_index = record_pool_allocate(emitter_pool);
			if (new_index != NONE)
			{
				s_particle_emitter_datum *new_emitter = DATUM(emitter_pool, s_particle_emitter_datum, new_index);
				new_emitter->next_index = NONE;
				new_emitter->particle_count = 0;
				new_emitter->first_particle_index = NONE;
				new_emitter->emission_accumulator = 0.f;
			}
			emitter_index = new_index;
			if (emitter_index == NONE)
				break;

			// Append in definition order. Keep the direct salt read here because
			// particle_location_link_emitter reads it through a volatile pointer.
			s_particle_emitter_datum *linked_emitter = DATUM(emitter_pool, s_particle_emitter_datum, emitter_index);
			long const &salt = linked_emitter->salt;
			long const &ordinal = linked_emitter - (s_particle_emitter_datum *)emitter_pool->data;
			long linked_index = (salt << k_record_pool_salt_shift) | ordinal;
			linked_emitter->next_index = NONE;
			if (location->first_emitter_index == NONE)
				location->first_emitter_index = linked_index;
			if (location->last_emitter_index != NONE)
				DATUM(emitter_pool, s_particle_emitter_datum, location->last_emitter_index)->next_index = linked_index;
			location->last_emitter_index = linked_index;
		}

		// The caller passed cache.values, the first member of s_particle_input_cache.
		// Each emitter also needs the mask and source pointers that follow it.
		s_particle_emitter_datum *emitter = DATUM(emitter_pool, s_particle_emitter_datum, emitter_index);
		emitter->particle_emitter_update_emission(time_step, particle_system, &definition->emitters[emitter_definition_index],
			(s_particle_input_cache *)input_values, source_transform, particle_system->color);
		emitter_index = emitter->next_index;
	}
}
