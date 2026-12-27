// @flags /O2 /Gr /arch:SSE
// Keeps the cached lighting of an object up to date: when it is sampled, and how it blends to a new sample.
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "object_lighting_update.h"
#include "real_math_types.h"
#include "object_tag_definitions.h"
#include "tag_links.h"
#include "object_render_cache.h"
#include "object_surface_lighting.h"
#include "object_queries.h"
#include "vector_magnitudes.h"
#include "render_lights_shadows_sky.h"

#define k_light_resample_distance 0.05f
#define k_light_resample_distance_squared 0.0025000002f
#define k_light_blend_minimum_speed 0.15f
#define k_light_blend_speed_scale 0.03350084f  // Reciprocal of the speed range from 0.15 to 30.
#define k_light_direction_blend_scale 0.01f

/* Updates the object's cached lighting by sampling its surroundings and blending toward the sample.
   The projected diameter sets the minimum interval between attempts. A lit object at rest skips the
   update. A moving object can keep blending even when it is too near the last sample to take another. */
// @retail 0x3dfe0
void object_render_state_update_lighting(long cache_index, long object_index, real screen_size)
{
	s_object_drawing_state *state = OBJECT_RENDER_STATE_AT(cache_index);
	long frames_since_sample = g_render_frame_number - state->last_sample_frame;
	if (!frames_since_sample)
		return;
	bool takes_target_at_once = false;
	long frames_since_drawn = g_render_frame_number - state->last_drawn_frame;
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	bool is_new = !state->has_lighting || !state->has_light;
	if (frames_since_sample < 0)
		frames_since_sample = 1;

	// The first sample can be taken even at rest. Both branches set sample to true to match the original's code.
	bool sample;
	if (is_new)
	{
		sample = true;
		takes_target_at_once = true;
	}
	else if (object->motion_state_flags & k_motion_at_rest)
		return;
	else
		sample = true;
	if (state->last_sample_frame != (dword)NONE)
	{
		// Each diameter threshold in pixels gives the number of frames to skip after an attempt.
		if (screen_size > 400.0f)
			sample = frames_since_sample > 3;
		else if (screen_size > 200.0f)
			sample = frames_since_sample > 6;
		else if (screen_size > 100.0f)
			sample = frames_since_sample > 9;
		else if (screen_size > 50.0f)
			sample = frames_since_sample > 15;
		else if (screen_size > 10.0f)
			sample = frames_since_sample > 45;
		else
			sample = frames_since_sample > 60;
	}
	if (state->last_drawn_frame == (dword)NONE || frames_since_drawn > 1)
		takes_target_at_once = true;

	// Measure from the last successful sample. A failed attempt still restarts the frame interval.
	if (sample)
	{
		bool near_last_sample = false;
		if (state->has_light)
		{
			vector3f delta;
			vector3d_from_points3d(&state->sample_position, &object->bounds_center, &delta);
			near_last_sample = dot3f(&delta, &delta) < k_light_resample_distance_squared;
		}
		if (!near_last_sample)
		{
			state->last_sample_frame = g_render_frame_number;
			// is_new also serves as hits_objects. If the cache lacks a sample or the lighting built from it,
			// the rays can hit any object with lightmap models. Otherwise they hit only the level, scenery
			// and machines.
			if ((byte)object_lighting_sample_environment(object_index, is_new, &state->target_light))
			{
				state->has_light = true;
				state->sample_position = object->bounds_center;
			}
		}
	}
	if (!state->has_light)
		return;
	// Move the light toward the sample. The rate grows with the speed of the object, from 0 at a speed of 0.15
	// to its full value at 30. An object that is new or was not drawn in the last frame takes the sample at
	// once.
	if (state->has_lighting && g_object_lighting_blend_enabled && !takes_target_at_once)
	{
		s_light_sample *light = &state->light;
		s_light_sample const *target = &state->target_light;
		vector3f velocity;
		object_root_read_velocities(object_index, &velocity, 0);
		real blend = (magnitude3d(&velocity) - k_light_blend_minimum_speed) * k_light_blend_speed_scale;
		if (blend < 0.0f)
			blend = 0.0f;
		else if (blend > 1.0f)
			blend = 1.0f;
		// The repeated blend test matches the original's code. Machines enter this block even at zero blend.
		if (blend > 0.0f ||
			(distance3d(&state->sample_position, &object->bounds_center) > k_light_resample_distance && blend > 0.0f) ||
			object_try_get(object_index, k_object_machine_flag))
		{
			real color_blend = blend * 0.5f;
			vector3d_approach_direction_and_length(&light->direction, &target->direction,
				blend * k_light_direction_blend_scale);
			packed_color_approach(&light->light_color, &target->light_color, color_blend);
			packed_color_approach(&light->surface_color, &target->surface_color, color_blend);
		}
	}
	else
		state->light = state->target_light;
	// Build the lights that the object is drawn with.
	long takes_several_samples = 0;
	long type = NONE;
	if (state->object_index != NONE)
	{
		s_object_common_datum *lit_object = OBJECT_DATUM_AT(state->object_index);
		s_object_definition *definition =
			(s_object_definition *)g_tag_instances[lit_object->definition_index & k_tag_index_mask].bytes;
		type = definition->object_type;
		if ((bool)((lit_object->object_flags >> _object_takes_several_light_samples_bit) & 1))
			takes_several_samples = 1;
		if ((bool)((definition->flags >> _object_definition_takes_several_light_samples_bit) & 1))
			takes_several_samples |= 1;
	}
	object_lighting_build_record(type, &state->light, takes_several_samples, &state->inputs.lighting);
	state->has_lighting = true;
}
