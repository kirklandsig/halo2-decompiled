// @flags /O2 /Gr /arch:SSE
// Keeps the cached lighting of an object up to date: when it is sampled, and how it blends to a new sample.
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "object_lighting_update.h"
#include "real_math_types.h"
#include "object_tag_definitions.h"
#include "object_render_cache.h"
#include "object_surface_lighting.h"
#include "object_queries.h"
#include "fullscreen_passes.h"
#include "render_lights_shadows_sky.h"

/* The larger the object is on the screen (screen_size, in pixels), the sooner its light is sampled again:
   after 4 to 61 frames. An object that has not moved by 0.05 units keeps its sample, and nothing changes
   while the physics of a lit object is at rest. */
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
	// Decide whether it is time for a new sample.
	bool sample;
	// Both branches set the sample flag to match the original's code.
	if (is_new)
	{
		sample = true;
		takes_target_at_once = true;
	}
	else if (object->motion_state_flags & 1)  // the physics is at rest
		return;
	else
		sample = true;
	if (state->last_sample_frame != (dword)NONE)
	{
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
	// Sample the light around an object that has moved.
	if (sample)
	{
		bool stationary = false;
		if (state->has_light)
		{
			vector3f delta;
			vector3d_from_points3d(&state->sample_position, &object->bounds_center, &delta);
			stationary = dot3f(&delta, &delta) < 0.002500000176951289f;  // 0.05 squared
		}
		if (!stationary)
		{
			state->last_sample_frame = g_render_frame_number;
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
		real blend = (magnitude3d(&velocity) - 0.15000000596046448f) * 0.03350083902478218f;
		if (blend < 0.0f)
			blend = 0.0f;
		else if (blend > 1.0f)
			blend = 1.0f;
		// The repeated blend test matches the original's code.
		if (blend > 0.0f ||
			(distance3d(&state->sample_position, &object->bounds_center) > 0.05000000074505806f && blend > 0.0f) ||
			object_try_get(object_index, k_object_machine_flag))
		{
			real half = blend * 0.5f;
			vector3d_approach_direction_and_length(&light->direction, &target->direction, blend * 0.009999999776482582f);
			packed_color_approach(&light->light_color, &target->light_color, half);
			packed_color_approach(&light->surface_color, &target->surface_color, half);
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
		s_object_definition *definition = (s_object_definition *)g_tag_instances[lit_object->definition_index & 0xffff].bytes;
		type = definition->object_type;
		if ((bool)((lit_object->object_flags >> _object_takes_several_light_samples_bit) & 1))
			takes_several_samples = 1;
		if ((bool)((definition->flags >> _object_definition_takes_several_light_samples_bit) & 1))
			takes_several_samples |= 1;
	}
	object_lighting_build_record(type, &state->light, takes_several_samples, &state->inputs.lighting);
	state->has_lighting = true;
}
