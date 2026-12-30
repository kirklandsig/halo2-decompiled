// @flags /O2 /arch:SSE /Gr
/* Draws a view. Start at render_view_passes near the end for the order of the passes.
   The functions do not stand in the order of their subjects. These are the subjects, each with places to begin:
     lights and their shadow maps: light_draw_ranked_lights, light_render
     shadows of objects: object_shadows_render, object_shadow_render
     lists that rank lights and shadow casters and fade the ones left over: fade_list_rank_and_fade
     sky: sky_model_render, sky_queue_light_flares
     weather: weather_update_and_render
     lens flares: lens_flare_queue_for_view, lens_flare_render
     flares, beams and liquids attached to objects: object_submit_attachments
     placed models, the small models and shapes that a level repeats: placement_submit_visible
     camouflaged objects and overlays: transparent_objects_render, overlay_object_render
     detail and fades by distance: object_choose_detail_level, object_get_distance_fades
     detail in split screen: render_set_split_screen_detail
     what shaders ask for, and vertex formats: shader_input_get_scalar, vertex_element_get_device_type
     places on the screen: render_project_sphere_to_screen, render_box_is_on_screen
     the animated picture of the loading screen, called the screen transition: screen_transition_render
     the light of an object on its way to a new sample: packed_color_approach, vector3d_approach_direction_and_length
   A cluster is a level region tested for visibility. A portal is an opening between two clusters.
   A marker gives a position and orientation on a model.
   Depth groups keep attachments with their objects for camouflage and overlays.
   Fade lists rank lights and shadow casters by view. Cutscenes skip ranking and fading. */

#include "render_modes.h"
#include "tag_groups.h"
#include "angles.h"
#include "collision_flags.h"
#include "object_kinds.h"
#include "render_model_tag.h"
#include "model_tag.h"
#include "light_beams.h"
#include "weather_particles.h"
#include "sound_random_parameters.h"  // k_maximum_random_word
#include "object_bounds.h"
#include "screen_transition.h"
#include "render_globals_definition.h"
#include "player_datum.h"
#include "object_datum.h"
#include "placement_table.h"
#include "render_state_cache.h"
#include "timed_effect.h"
#include "visible_geometry_list.h"
#include "render_queue_sources.h"
#include "visibility_query_record.h"
#include "visible_clusters.h"
#include "lightmap_object_lookup.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "shader_input_state.h"
#include "object_shadow_markers.h"
#include "screen_transition_drawing.h"
#include "light_visibility_storage.h"
#include "shadow_light_definition.h"
#include "shadow_light_frame.h"
#include "light_datum.h"
#include "scratch_pose.h"
#include "projection_storage.h"
#include "view_context_storage.h"
#include "layout_checks.h"

#include "base_definitions.h"
#include "split_screen_detail.h"
#include "particle_tag_views.h"
#include "globals.h"
#include "depth_groups_layout_checks.h"
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "crc.h"
#include "visibility_slot.h"
#include "geometry_materials.h"
#include "shader_pass_records.h"
#include "screen_quad_parameters.h"
#include "depth_of_field_layers.h"
#include "vertex_inputs.h"
#include "unit_record.h"
#include "structure_geometry.h"
#include "lens_flares.h"
#include "geometry_cache.h"
#include "render_pass_states.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "sound_playback.h"
#include "shader_external_vector.h"
#include "bit_vector.h"
#include "object_tag_definitions.h"

#include "unit_object_type.h"
#include "frustum_projection.h"
#include "matrix4x3.h"
#include "render_light_setup.h"
#include "tag_function.h"
#include "color_conversion.h"
#include "hs_game_evaluators.h"
#include "color_packing.h"
#include "object_queries.h"
#include "render_model_nodes_and_permutations.h"
#include "render_device.h"
#include "render_lights_shadows_sky.h"
#include "scenario_skies.h"
#include "shader_pass_parameters.h"
#include "render_filters_and_visibility.h"
#include "character_physics_walking.h"
#include "physlib_memory_pools.h"
#include "matrix_products.h"
#include "game_time.h"
#include "vector_angle_and_perpendicular.h"
#include "render_visibility_lists.h"
#include "fullscreen_passes.h"
#include "object_render_cache.h"
#include "dynamic_lights.h"
#include "cutscene_state.h"
#include "object_base_type.h"
#include "object_widgets.h"
#include "object_attachment.h"
#include "render_queue.h"
#include "decal_records.h"
#include "frustum_set.h"
#include "real_math_types.h"
#include "visibility_query.h"
#include "contrail_rendering.h"
#include "contrail_points.h"
#include "bitmap_pixels.h"
#include "light_projection_constants.h"
#include "vector_basis_and_quaternion.h"
#include "collision_queries.h"
#include "view_projection_and_weather.h"
#include "render_targets.h"
#include "clamped_arccosine.h"
#include "visible_object_submit.h"
#include "object_transforms.h"
#include "first_person_users.h"
#include "visible_geometry_parts.h"
#include "light_shadow_constants.h"
#include "render_depth_layer.h"
#include "game_engine_shared_rules.h"
#include "fog_sheets.h"
#include "liquids.h"
#include "camera_modes.h"
#include "local_player_lookup.h"
#include "unit_weapon_queries.h"
#include "render_first_person_geometry.h"
#include "swarm_creature_steering.h"
#include "visibility_object_lists.h"
#include "object_memory_and_update.h"
#include "collision_result.h"
#include "vector_magnitudes.h"
#include "port_differences.h"

matrix3x3 g_camera_tumbling_axes = {
	{ 1.0f, 0.0f, 0.0f },
	{ 0.0f, 1.0f, 0.0f },
	{ 0.0f, 0.0f, 1.0f }
};

/* Builds the rotation used to tumble the camera axes. The caller supplies a unit axis and the
   sine and cosine of the angle in radians. */
PRIVATE inline void rotation_matrix_from_axis(matrix3x3 *matrix, vector3f const *axis, real sine, real cosine)
{
	vector3f axis_squares;
	axis_squares.i = axis->i;
	axis_squares.j = axis->j;
	axis_squares.k = axis->k;
	axis_squares.i *= axis_squares.i;
	axis_squares.j *= axis_squares.j;
	axis_squares.k *= axis_squares.k;
	vector3f sine_axis;
	sine_axis.i = axis->i * sine;
	sine_axis.j = axis->j * sine;
	sine_axis.k = axis->k * sine;
	matrix->forward.i = (1.0f - axis_squares.i) * cosine + axis_squares.i;
	matrix->forward.j = (1.0f - cosine) * axis->j * axis->i;
	matrix->left.i = matrix->forward.j - sine_axis.k;
	matrix->forward.j += sine_axis.k;
	matrix->left.j = (1.0f - axis_squares.j) * cosine + axis_squares.j;
	matrix->forward.k = (1.0f - cosine) * axis->k * axis->i;
	matrix->up.i = matrix->forward.k + sine_axis.j;
	matrix->forward.k -= sine_axis.j;
	matrix->up.k = (1.0f - axis_squares.k) * cosine + axis_squares.k;
	matrix->left.k = 1.0f - cosine;
	matrix->left.k *= axis->k;
	matrix->left.k *= axis->j;
	matrix->up.j = matrix->left.k - sine_axis.i;
	matrix->left.k += sine_axis.i;
}

/* Makes a transform of that rotation, with a scale of 1 and no translation. */
PRIVATE inline void rotation_from_axis(transform4x3f *matrix, vector3f const *axis, real sine, real cosine)
{
	matrix->scale = 1.0f;
	rotation_matrix_from_axis(&matrix->rotation, axis, sine, cosine);
	matrix->position.z = 0.0f;
	matrix->position.y = 0.0f;
	matrix->position.x = 0.0f;
}

/* Turns a vector by the axes of the matrix. The components are read first, so result can be the vector itself. */
PRIVATE inline void rotate_axis_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *result)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	real i = matrix->up.i * z;
	i += matrix->left.i * y;
	i += matrix->forward.i * x;
	result->i = i;
	real j = matrix->up.j * z;
	j += matrix->left.j * y;
	j += matrix->forward.j * x;
	result->j = j;
	real k = matrix->up.k * z;
	k += matrix->left.k * y;
	k += matrix->forward.k * x;
	result->k = k;
}

/* Turns g_camera_tumbling_axes about the camera's forward axis by 0.5 radians and about its up axis by 0.3
   radians for each unit of step, which is the elapsed time in seconds. Nothing else in the game uses the axes. */
// @retail 0x39e50
void __stdcall camera_tumbling_axes_update(real step)
{
	transform4x3f first, second;
	real forward_angle = step * 0.5f;
	real up_angle = step * 0.3f;
	real forward_sine = sin(forward_angle);
	real forward_cosine = cos(forward_angle);
	real up_sine = sin(up_angle);
	real up_cosine = cos(up_angle);
	rotation_from_axis(&first, &g_frame_storage.camera.forward, forward_sine, forward_cosine);
	rotation_from_axis(&second, &g_frame_storage.camera.up, up_sine, up_cosine);
	rotate_axis_vector(&first, &g_camera_tumbling_axes.forward, &g_camera_tumbling_axes.forward);
	rotate_axis_vector(&first, &g_camera_tumbling_axes.left, &g_camera_tumbling_axes.left);
	rotate_axis_vector(&first, &g_camera_tumbling_axes.up, &g_camera_tumbling_axes.up);
	rotate_axis_vector(&second, &g_camera_tumbling_axes.forward, &g_camera_tumbling_axes.forward);
	rotate_axis_vector(&second, &g_camera_tumbling_axes.left, &g_camera_tumbling_axes.left);
	rotate_axis_vector(&second, &g_camera_tumbling_axes.up, &g_camera_tumbling_axes.up);
}

/* The distance to weather in a cluster that no portal joins to the viewer's cluster. */
#define k_weather_out_of_reach 32767.0f

void weather_fog_layers_initialize(byte *state);
bool weather_particles_initialize(byte *state);

// Resets every set of fog layers and every particle volume of one weather definition.
// @retail 0x39880
inline void weather_definition_initialize(s_weather_groups *state)
{
	long i = 0;
	if (state->fog_bank_count > 0)
	{
		long offset = 0;
		do
		{
			weather_fog_layers_initialize(state->fog_banks + offset);
			++i;
			offset += sizeof(s_weather_layers);
		} while (i < state->fog_bank_count);
	}
	i = 0;
	if (state->particle_volume_count > 0)
	{
		long offset = 0;
		do
		{
			weather_particles_initialize(state->particle_volumes + offset);
			++i;
			offset += sizeof(s_weather_particle_volume);
		} while (i < state->particle_volume_count);
	}
}

#define k_single_view_detail_scale 0.85f
#define k_two_or_three_view_detail_scale 0.3f
#define k_two_or_three_view_object_scale 0.8f
#define k_four_view_detail_scale 0.25f
#define k_four_view_object_scale 0.7f

/* The detail limits by view count for models that use distance settings without light transfer.
   object_choose_detail_level counts from 0 for the farthest objects to 5 for the nearest. */
enum
{
	k_single_view_object_detail_limit = 4,
	k_two_or_three_view_object_detail_limit = 3,
	k_four_view_object_detail_limit = 2,
};

real g_render_detail_scale = k_single_view_detail_scale;

// Evaluates a curve at 0 or 1. Only numeric output scales the fraction to the header's range.
PRIVATE __forceinline real curve_endpoint(s_function_data const *curve, real input)
{
	real result = tag_function_evaluate_fraction(curve, input, 0.0f);
	s_function_header *data = curve->header;
	if (!(data->flags & k_function_output_kind_mask))
	{
		real lower = data->minimum;
		real upper = data->maximum;
		real clamped = 0.0f > result ? 0.0f : result > 1.0f ? 1.0f : result;
		return (upper - lower) * clamped + lower;
	}
	return result;
}

// Writes both texture scroll speeds and returns true if either offset curve exists.
// Each speed is the change across the last curve for that axis divided by its duration.
// A zero duration counts as 1. A missing curve gives zero speed.
// @retail 0x355e0
bool shader_get_scroll_speeds(long tag, long bitmap_index, real *speed_u, real *speed_v)
{
	long count = 0;
	s_material_shader_data *definition = ((s_material_shader *)g_tag_instances[tag & k_tag_index_mask].bytes)->data;
	*speed_u = 0.0f;
	*speed_v = 0.0f;
	// The curves of the bitmap, by the second number of its pair
	long selection = definition->bitmap_index_table[bitmap_index * 2 + 1];
	if (selection != NONE)
	{
		word const *range = definition->curve_ranges + selection;
		s_shader_curve_reference const *entry = definition->curves + SHADER_RANGE_FIRST(*range);
		for (long i = 0; i < SHADER_RANGE_COUNT(*range); entry += 1, ++i)
		{
			if (entry->texture_value == _shader_texture_offset_u || entry->texture_value == _shader_texture_offset_v)
			{
				s_shader_animated_parameter const *curve = definition->animated_parameters + entry->parameter_index;
				real duration = 1.0f;
				if (curve->period != 0.0f)
					duration = curve->period;
				s_function_data const *function = &curve->function;
				real initial = curve_endpoint(function, 0.0f);
				real final = curve_endpoint(function, 1.0f);
				real slope = (final - initial) / duration;
				switch (entry->texture_value)
				{
				case _shader_texture_offset_u:
					*speed_u = slope;
					break;
				case _shader_texture_offset_v:
					*speed_v = slope;
					break;
				}
				++count;
			}
		}
	}
	return count > 0;
}

// The renderer restores these values from game state when the marker is present.
extern long g_weather_stopped, g_weather_fade_mode;
extern real g_weather_fade_current, g_weather_fade_target, g_weather_fade_rate;

// Advances the weather fade by the elapsed seconds. A target fade stops the weather only
// when falling to a zero target. A zero rate leaves the fade active.
// Reads only marked game state records but updates any existing record.
// @retail 0x398d0
inline void weather_fade_update(real seconds)
{
	// The pointer to seconds and the unused reads stand to match the original's code.
	real const *time_reference = &seconds;
	(void)g_weather_fade_mode;
	(void)g_weather_fade_current;
	(void)g_weather_fade_rate;
	(void)g_weather_fade_target;
	// A marked record restores the fade in progress.
	s_fade_record *record = g_weather_fade_record;
	if (record && record->marker == k_fade_record_marker)
	{
		g_weather_stopped = record->stopped;
		g_weather_fade_current = record->current;
		g_weather_fade_target = record->target;
		g_weather_fade_mode = record->fade_mode;
		g_weather_fade_rate = record->rate;
	}
	// The weather changes strength at the rate set by the script.
	if (g_weather_fade_mode)
	switch (g_weather_fade_mode)
	{
	case _weather_fade_start:
		g_weather_fade_current += g_weather_fade_rate * *time_reference;
		if (g_weather_fade_current >= g_weather_fade_target)
		{
			g_weather_fade_current = g_weather_fade_target;
			g_weather_fade_mode = _weather_fade_none;
		}
		g_weather_stopped = _weather_running;
		break;
	case _weather_fade_stop:
		g_weather_fade_current += g_weather_fade_rate * *time_reference;
		if (g_weather_fade_current <= 0.0f)
		{
			g_weather_fade_current = 0.0f;
			g_weather_fade_mode = _weather_fade_none;
			g_weather_stopped = _weather_stopped;
		}
		break;
	case _weather_fade_to_target:
		g_weather_fade_current += g_weather_fade_rate * *time_reference;
		if (g_weather_fade_rate > 0.0f && g_weather_fade_current >= g_weather_fade_target)
		{
			g_weather_fade_current = g_weather_fade_target;
			g_weather_fade_mode = _weather_fade_none;
		}
		else if (g_weather_fade_rate < 0.0f && g_weather_fade_current <= g_weather_fade_target)
		{
			g_weather_fade_current = g_weather_fade_target;
			g_weather_fade_mode = _weather_fade_none;
			if (g_weather_fade_target == 0.0f)
				g_weather_stopped = _weather_stopped;
		}
		break;
	}
	// The game saves the new strength even when the fade ends.
	if (record)
	{
		record->stopped = g_weather_stopped;
		record->current = g_weather_fade_current;
		record->target = g_weather_fade_target;
		record->fade_mode = g_weather_fade_mode;
		record->rate = g_weather_fade_rate;
		record->marker = k_fade_record_marker;
	}
}

// Tints an instance's color by a step, 0 to 7, between the two setting colors, and fades its light
// toward gray.
// @retail 0x4ca40
void placement_apply_tint(s_placement_variant const *settings, long step, color3f *light, color3f *color)
{
	real blend = step * (1.0f / 7.0f);
	real amount = settings->color_amount < 0.0f ? 0.0f : settings->color_amount > 1.0f ? 1.0f : settings->color_amount;
	real light_amount = settings->light_amount < 0.0f ? 0.0f : settings->light_amount > 1.0f ? 1.0f : settings->light_amount;
	color3f first, second;
	unpack_color3f(settings->first_tint, &first);
	unpack_color3f(settings->second_tint, &second);
	color3f mixed;
	mixed.red = (1.0f - blend) * first.red + second.red * blend;
	mixed.green = (1.0f - blend) * first.green + second.green * blend;
	mixed.blue = (1.0f - blend) * first.blue + second.blue * blend;
	color->red = (color->red * amount + (1.0f - amount)) * mixed.red;
	color->green = (color->green * amount + (1.0f - amount)) * mixed.green;
	color->blue = (color->blue * amount + (1.0f - amount)) * mixed.blue;
	light->red = light->red * light_amount + (1.0f - light_amount) * 0.5f;
	light->green = light->green * light_amount + (1.0f - light_amount) * 0.5f;
	light->blue = light->blue * light_amount + (1.0f - light_amount) * 0.5f;
}

// Unpacks an instance's light and color, fades the light toward gray and tints the color.
// @retail 0x4ca00
void placement_get_instance_colors(s_placement_variant const *settings, s_placement_instance const *instance,
	color3f *light, color3f *color)
{
	// The settings are read through a pointer to the parameter to match the original's code.
	s_placement_variant const *const *settings_reference = &settings;
	unpack_color3f(instance->light, light);
	unpack_color3f(instance->color, color);
	placement_apply_tint(*settings_reference,
		PLACEMENT_TINT(instance->packed), light, color);
}

// Cuts a number down to a byte, limited to its range.
PRIVATE inline byte lens_flare_clamp_to_byte(real value)
{
	real clamped = 0.0f > value ? 0.0f : value > 255.0f ? 255.0f : value;
	return (byte)clamped;
}

// Packing divides the direction range [-1, 1] and the amount range [0, 1] into 256 bins.
// Both upper endpoints clamp to 255.
#define k_flare_direction_scale 128.0f
#define k_flare_amount_scale 256.0f

/* Unpacking maps byte 255 to the top of each range. */
#define k_flare_direction_step (2.0f / 255.0f)
#define k_flare_amount_step (1.0f / 255.0f)

// Packs a flare into a record for a visibility slot. With k_lens_flare_stores_scale_flag the color field holds
// the scale and the amount byte holds alpha. Otherwise the color includes alpha and the amount byte holds
// the flare strength.
// @retail 0x2e230
void lens_flare_record_pack(long tag, point3f const *position, vector3f const *direction,
	color3f const *color, real alpha, real amount, real scale, s_lens_flare_record *record)
{
	s_lens_flare_definition *definition = (s_lens_flare_definition *)g_tag_instances[tag & k_tag_index_mask].bytes;
	record->tag = tag;
	record->position = *position;
	record->direction[0] = lens_flare_clamp_to_byte((direction->i + 1.0f) * k_flare_direction_scale);
	record->direction[1] = lens_flare_clamp_to_byte((direction->j + 1.0f) * k_flare_direction_scale);
	record->direction[2] = lens_flare_clamp_to_byte((direction->k + 1.0f) * k_flare_direction_scale);
	if (definition->flags_low & k_lens_flare_stores_scale_flag)
	{
		record->amount = lens_flare_clamp_to_byte(alpha * k_flare_amount_scale);
		record->color = *(dword *)&scale;
	}
	else
	{
		record->amount = lens_flare_clamp_to_byte(amount * k_flare_amount_scale);
		record->color = pack_alpha_and_color3f(alpha, color);
	}
}

// Unpacks only the requested parts of a flare. With k_lens_flare_stores_scale_flag the color is white and the
// strength 1. The color word then holds the bits of a real scale. Without that flag the scale is 1.
// @retail 0x2e3f0
void lens_flare_record_unpack(s_lens_flare_record const *record, long *tag, point3f *position,
	vector3f *direction, color3f *color, real *alpha, real *amount, real *scale)
{
	s_lens_flare_definition *definition = (s_lens_flare_definition *)g_tag_instances[record->tag & k_tag_index_mask].bytes;
	if (tag)
		*tag = record->tag;
	if (position)
		*position = record->position;
	if (direction)
	{
		direction->i = record->direction[0] * k_flare_direction_step - 1.0f;
		direction->j = record->direction[1] * k_flare_direction_step - 1.0f;
		direction->k = record->direction[2] * k_flare_direction_step - 1.0f;
	}
	if (definition->flags_low & k_lens_flare_stores_scale_flag)
	{
		if (color)
			*color = g_color_argb_white->rgb;
		if (alpha)
			*alpha = record->amount * k_flare_amount_step;
		if (amount)
			*amount = 1.0f;
		if (scale)
			*scale = *(real const *)&record->color;
	}
	else
	{
		if (color)
			unpack_color3f(record->color & k_pixel32_rgb_mask, color);
		if (alpha)
			*alpha = (record->color >> k_flare_alpha_shift) * k_flare_amount_step;
		if (amount)
			*amount = record->amount * k_flare_amount_step;
		if (scale)
			*scale = 1.0f;
	}
}
long g_render_object_detail_level_limit;
byte g_render_shadows_enabled, g_render_split_screen_active;
bool g_render_pass_before_lights_enabled, g_render_pass_after_lights_enabled, g_render_glow_pass_enabled;
byte g_render_placements_enabled;
real g_render_object_screen_size_scale, g_render_split_screen_share;

// Sets detail and drawing passes by view count. Split screen lowers the detail of materials and objects and
// disables shadows, placements, the bloom mask and the passes before and after lighting. First-person models, models of
// fixed detail and models lit by light transfer have detail limits of their own in object_render_setup.cpp.
// @retail 0x2c490
void render_set_split_screen_detail(long view_count)
{
	bool enabled;
	real object_screen_size_scale;
	switch (PORT_OR_CONSOLE(port_model_detail_views(view_count), view_count))
	{
	case 2:
		g_render_detail_scale = k_two_or_three_view_detail_scale;
		g_render_split_screen_share = 0.5f;
		object_screen_size_scale = k_two_or_three_view_object_scale;
		g_render_object_detail_level_limit = k_two_or_three_view_object_detail_limit;
		enabled = false;
		g_render_split_screen_active = true;
		break;
	case 3:
		g_render_detail_scale = k_two_or_three_view_detail_scale;
		g_render_split_screen_share = 0.5f;
		object_screen_size_scale = k_two_or_three_view_object_scale;
		g_render_object_detail_level_limit = k_two_or_three_view_object_detail_limit;
		enabled = false;
		g_render_split_screen_active = true;
		break;
	case 4:
		g_render_detail_scale = k_four_view_detail_scale;
		g_render_split_screen_share = 0.25f;
		object_screen_size_scale = k_four_view_object_scale;
		g_render_object_detail_level_limit = k_four_view_object_detail_limit;
		enabled = false;
		g_render_split_screen_active = true;
		break;
	default:
		g_render_detail_scale = k_single_view_detail_scale;
		object_screen_size_scale = 1.0f;
		enabled = true;
		g_render_split_screen_active = false;
		g_render_split_screen_share = 1.0f;
		g_render_object_detail_level_limit = k_single_view_object_detail_limit;
		break;
	}
	// The port's full-detail option restores only the material and shader scale.
	PORT_SET_IF(split_screen_has_full_detail(), g_render_detail_scale, k_single_view_detail_scale);
	g_render_shadows_enabled = enabled;
	g_render_pass_before_lights_enabled = enabled;
	g_render_glow_pass_enabled = enabled;
	g_render_pass_after_lights_enabled = enabled;
	g_render_placements_enabled = enabled;
	g_render_object_screen_size_scale = object_screen_size_scale;
}

// Walks up from the object to the first biped and returns the strength of its camouflage, 0 to 1, or 0 without
// a biped.
// @retail 0x33670
real object_get_biped_transparency(long index)
{
	s_object_common_datum *object = (s_object_common_datum *)object_try_get(index, NONE);
	real result = 0.0f;
	while (object)
	{
		if (object->object_type == _object_kind_biped)
		{
			s_unit_record *current = (s_unit_record *)OBJECT_DATUM_AT(index);
			result = current->camouflage_strength;
			result = result < 0.0f ? 0.0f : result > 1.0f ? 1.0f : result;
			break;
		}
		long parent = object->parent_index;
		if (parent == NONE)
			break;
		index = parent;
		object = OBJECT_DATUM_AT(index);
	}
	return result;
}

s_screen_transition g_screen_transition = {{0, 0, 0, {0.0f}, {-1.0f}, {0.0f}}};
/* The running average that smooths the progress. delta is its difference from previous, which stays 0. */
struct s_transition_filter
{
	long unused;
	s_transition_scalar previous;
	s_transition_scalar delta;
};
s_transition_filter g_screen_transition_progress_filter;

// Ends the transition and clears both its timing and its drawing state.
// @retail 0x28950
void screen_transition_reset(void)
{
	memset(&g_screen_transition.state, 0, sizeof(g_screen_transition.state));
	memset(g_screen_transition_drawing.data, 0, sizeof(g_screen_transition_drawing.data));
}

// Starts the transition now and clears its duration. A nonzero progress_address points to
// a real that supplies progress from 0 to 1. At 1 the transition stays active until reset.
// A zero address leaves progress at 0 because nothing sets a duration.
// @retail 0x28980
void screen_transition_start(long progress_address)
{
	memset(&g_screen_transition_progress_filter, 0, sizeof(g_screen_transition_progress_filter));
	g_screen_transition.state.first_frame = true;
	g_screen_transition.state.running = true;
	g_screen_transition.state.progress_address = progress_address;
	real now;
	if (g_game_time_globals && g_game_time_globals->active)
		now = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
	else
		now = 0.0f;
	g_screen_transition.state.start.value = now;
	g_screen_transition.state.threshold_time.value = 0.0f;
	g_screen_transition.state.duration.value = 0.0f;
}

enum { k_sky_cache_node_limit = 32, k_sky_pose_capacity = 255 };

/* The part of g_sky_render_cache in which sky_model_build_nodes saves the node matrices for sky_model_render */
struct s_node_matrix_cache
{
	bool valid;
	long count;
	transform4x3f matrices[k_sky_cache_node_limit];
};
enum { k_sky_node_matrices_offset = 0x20 };
extern byte g_sky_render_cache[k_sky_model_cache_bytes];
CHECK_LAYOUT(k_sky_node_matrices_offset + sizeof(s_node_matrix_cache) == k_sky_model_cache_bytes);
#define SKY_NODE_MATRICES (*(s_node_matrix_cache *)(g_sky_render_cache + (long)k_sky_node_matrices_offset))

extern long g_render_main_target_index;

// Draws the sky model with cached node matrices transformed into sky space.
// A different node count invalidates the cache and skips the draw. Model identity is unchecked.
// @retail 0x3ede0
void sky_model_render(void)
{
	transform4x3f matrices[k_sky_pose_capacity];
	if (g_render_view_storage.view_context.sky_has_render_model && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = NONE;
		s_loaded_scenario *scenario = g_scenario;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < scenario->sky_count)
			index = scenario->skies[(short)g_render_view_storage.view_context.sky_index].tag_index;
		s_sky_model_view *sky = 0;
		if (index != NONE)
			sky = (s_sky_model_view *)g_tag_instances[index & k_tag_index_mask].bytes;
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[sky->render_model_index & k_tag_index_mask].bytes;
		if (definition->node_count != SKY_NODE_MATRICES.count)
		{
			SKY_NODE_MATRICES.count = definition->node_count;
			SKY_NODE_MATRICES.valid = false;
			return;
		}
		if (SKY_NODE_MATRICES.valid)
		{
			sky_transform_matrices(g_real_math_zero_vector3d, SKY_NODE_MATRICES.matrices, matrices, definition->node_count);
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
			render_model_draw_with_nodes(sky->render_model_index, matrices);
		}
	}
}

// Caches the node matrices of the sky model's default pose for sky_model_render. The buffer holds
// k_sky_cache_node_limit nodes, and nothing checks that the model has no more.
// @retail 0x3ea60
void sky_model_build_nodes(void)
{
	struct
	{
		long count;
		rigid_transform_scaled orientations[k_sky_pose_capacity];
	} scratch;
	if (g_render_view_storage.view_context.sky_has_render_model && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = NONE;
		s_loaded_scenario *scenario = g_scenario;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < scenario->sky_count)
			index = scenario->skies[(short)g_render_view_storage.view_context.sky_index].tag_index;
		s_sky_model_view *sky = NULL;
		if (index != NONE)
			sky = (s_sky_model_view *)g_tag_instances[index & k_tag_index_mask].bytes;
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[sky->render_model_index & k_tag_index_mask].bytes;
		scratch.count = definition->node_count;
		render_model_get_default_orientations(definition, scratch.orientations);
		SKY_NODE_MATRICES.valid = true;
		SKY_NODE_MATRICES.count = definition->node_count;
		render_model_build_node_matrices(g_real_math_forward3d, g_real_math_up3d, g_real_math_origin3d,
			definition, SKY_NODE_MATRICES.matrices, scratch.orientations);
	}
}

// Returns the current sky model's scale, or 1 without a model.
// This declaration keeps the scale lookup out of line.
__declspec(noinline) real sky_get_scale(void);

// Gets the scale of the current sky's model, or 1 when there is none.
// @retail 0x3eb70
real sky_get_scale(void)
{
	real result = 1.0f;
	if (g_render_view_storage.view_context.sky_has_render_model && g_render_view_storage.view_context.sky_index != NONE)
	{
		long index = NONE;
		s_loaded_scenario *scenario = g_scenario;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < scenario->sky_count)
			index = scenario->skies[(short)g_render_view_storage.view_context.sky_index].tag_index;
		s_sky_model_view *sky = 0;
		if (index != NONE)
			sky = (s_sky_model_view *)g_tag_instances[index & k_tag_index_mask].bytes;
		result = sky->scale;
	}
	return result;
}

// Places a quad or grid vertex at the given fractions of rectangle (x0, x1, y0, y1).
// Writes projected depth to out[2] and distance relative to the far plane to out[3],
// both scaled and clamped to the range from 0 to k_maximum_depth.
// @retail 0x350e0
void screen_quad_get_vertex_position(real const *rectangle, real const *fractions, real *out, real distance)
{
	real scale;
	real z;
	real w;

	out[0] = (rectangle[1] - rectangle[0]) * fractions[0] + rectangle[0];
	out[1] = (rectangle[3] - rectangle[2]) * fractions[1] + rectangle[2];

	scale = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
	z = (scale * distance - g_render_clip_distances.lo * scale) / distance * k_maximum_depth;
	if (0.0f > z)
		z = 0.0f;
	else if (z > k_maximum_depth)
		z = k_maximum_depth;
	out[2] = z;

	w = distance / g_render_clip_distances.hi * k_maximum_depth;
	if (0.0f > w)
		w = 0.0f;
	else if (w > k_maximum_depth)
		w = k_maximum_depth;
	out[3] = w;
}

// Translates the pass setting stored in a shader into the number of a render mode (_render_mode_*). A shader numbers
// the passes in an order of its own.
// @retail 0x35510
long render_mode_from_shader_setting(long setting)
{
	switch (setting)
	{
	case 0: return _render_mode_offscreen;
	case 1: return _render_mode_before_lights;
	case 2: return _render_mode_last_before_lights;
	case 3: return _render_mode_after_lights;
	case 4: return _render_mode_transparent;
	case 5: return _render_mode_lightmap;
	case 12: return _render_mode_light_transfer;
	case 14: return _render_mode_water;
	case 6: return _render_mode_light_color;
	case 7: return _render_mode_light_second_color;
	case 18: return _render_mode_light_offscreen;
	case 8: return _render_mode_shadow_casters;
	case 9: return _render_mode_shadow_receivers;
	case 10: return _render_mode_bloom_mask;
	case 11: return _render_mode_fog;
	case 13: return _render_mode_transparent_object;
	case 16: return _render_mode_transparent_object_fog;
	case 15: return _render_mode_second_before_lights;
	case 17: return _render_mode_object_overlay;
	default: __assume(0);
	}
}

extern byte g_light_pass_active;

enum { k_light_projection_row_width = 4, k_light_projection_row_count = k_light_projection_reals / k_light_projection_row_width };

// Sends the light's constants to the vertex shader. If shader_tag is _tag_code_shader and shader_index is
// neither NONE nor zero, clears the input context and requests the offscreen passes into _render_target_shader_texture.
// @retail 0x3a550
void light_apply_shader_constants(void)
{
	shader_inputs_mark_light_changed();
	// Nine constants of four numbers each
	D3DDevice_SetVertexShaderConstantFast(_vertex_constant_light, g_shader_input_state.projection_constants, k_light_projection_row_count);
	if (g_shader_input_state.light_projection_tag->shader_index != NONE && g_shader_input_state.light_projection_tag->shader_index != 0 &&
		g_shader_input_state.light_projection_tag->shader_tag == _tag_code_shader)
	{
		g_light_shader_rendering = true;
		shader_inputs_set_context(0);
		shader_draw_to_target(g_shader_input_state.light_projection_tag->shader_index, _render_mode_offscreen, NONE, 0, _render_target_shader_texture, true);
		g_light_shader_rendering = false;
	}
}

// Gives the graphics chip's code for an e_vertex_element_format. The first hex digit counts the components and the
// second is their type. A packed vector counts as one component.
// @retail 0x35790
long vertex_element_get_device_type(long format)
{
	switch (format)
	{
	case _vertex_element_real_1: return 0x12;
	case _vertex_element_real_2: return 0x22;
	case _vertex_element_real_3: return 0x32;
	case _vertex_element_real_4: return 0x42;
	case _vertex_element_byte_1: return 0x14;
	case _vertex_element_byte_2: return 0x24;
	case _vertex_element_byte_3: return 0x34;
	case _vertex_element_byte_4: return 0x44;
	case _vertex_element_short_1: return 0x15;
	case _vertex_element_short_2: return 0x25;
	case _vertex_element_short_3: return 0x35;
	case _vertex_element_short_4: return 0x45;
	case _vertex_element_fraction_1: return 0x11;
	case _vertex_element_fraction_2: return 0x21;
	case _vertex_element_fraction_3: return 0x31;
	case _vertex_element_fraction_4: return 0x41;
	case _vertex_element_packed_vector: return 0x16;
	case _vertex_element_color: return 0x40;
	default: __assume(0);
	}
}

// Gives the size in bytes of an e_vertex_element_format.
// @retail 0x35850
long vertex_element_get_size(long format)
{
	switch (format)
	{
	case _vertex_element_real_3: return 12;
	case _vertex_element_real_4: return 16;
	case _vertex_element_byte_1: return 1;
	case _vertex_element_byte_2: return 2;
	case _vertex_element_byte_3: return 3;
	case _vertex_element_short_3: return 6;
	case _vertex_element_real_2: return 8;
	case _vertex_element_real_1: return 4;
	case _vertex_element_byte_4: return 4;
	case _vertex_element_short_1: return 2;
	case _vertex_element_short_2: return 4;
	case _vertex_element_short_4: return 8;
	case _vertex_element_fraction_1: return 2;
	case _vertex_element_fraction_2: return 4;
	case _vertex_element_fraction_3: return 6;
	case _vertex_element_fraction_4: return 8;
	case _vertex_element_packed_vector: return 4;
	case _vertex_element_color: return 4;
	default: __assume(0);
	}
}

#define k_placement_up_component_mask 15
#define k_placement_up_y_shift 4
#define k_placement_up_z_shift 8
#define k_placement_direction_xy_mask 2047
#define k_placement_direction_y_shift 11
#define k_placement_direction_z_shift 22
#define k_placement_ten_bit_scale (1.0f / 1023.0f)
#define k_placement_eleven_bit_scale (1.0f / 2047.0f)
#define k_placement_twelve_bit_scale (1.0f / 4095.0f)

// Unpacks a vector, each component from -1 to 1, out of three 4-bit fields.
// @retail 0x4dcd0
vector3f *placement_unpack_up_vector(vector3f *out, dword packed)
{
	vector3f value;
	value.i = (packed & k_placement_up_component_mask) * k_placement_four_bit_scale;
	value.j = ((packed >> k_placement_up_y_shift) & k_placement_up_component_mask) * k_placement_four_bit_scale;
	value.k = ((packed >> k_placement_up_z_shift) & k_placement_up_component_mask) * k_placement_four_bit_scale;
	value.i = value.i * 2.0f - 1.0f;
	value.j = value.j * 2.0f - 1.0f;
	value.k = value.k * 2.0f - 1.0f;
	*out = value;
	return out;
}

// Unpacks a vector, each component from -1 to 1, out of fields of 11, 11 and 10 bits.
// @retail 0x4dd70
vector3f *placement_unpack_direction(vector3f *out, dword packed)
{
	vector3f value;
	value.i = (packed & k_placement_direction_xy_mask) * k_placement_eleven_bit_scale;
	value.j = ((packed >> k_placement_direction_y_shift) & k_placement_direction_xy_mask) * k_placement_eleven_bit_scale;
	value.k = (packed >> k_placement_direction_z_shift) * k_placement_ten_bit_scale;
	value.i = value.i * 2.0f - 1.0f;
	value.j = value.j * 2.0f - 1.0f;
	value.k = value.k * 2.0f - 1.0f;
	*out = value;
	return out;
}

// Returns the index of the node that a render model section follows.
// Returns NONE if the model is missing or the section uses the region's range of node matrices.
// @retail 0x4cb80
long render_model_section_get_node(long section_index, long render_model_index)
{
	long result = NONE;
	if (render_model_index != NONE)
	{
		s_render_model_tag_view *model = (s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
		if (model)
			result = model->sections[section_index].node_index;
	}
	return result;
}

__declspec(noinline)
// Tells whether a vertex shader has the variant, with at least one instruction of 16 bytes.
// @retail 0x4cbb0
long vertex_shader_has_variant(long tag_index, dword variant_index)
{
	if (tag_index != NONE)
	{
		s_vertex_shader_tag *shader = (s_vertex_shader_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		if (variant_index < shader->entry_count && (dword)(shader->entries[variant_index].byte_count >> k_vertex_instruction_size_shift) > 0)
			return 1;
	}
	return 0;
}

#define k_square_root_of_three 1.7320508f  /* from the center of a cube to a corner, for half an edge of 1 */

// Returns true if the cube's bounding sphere lies outside a view plane or touches it from outside.
// half_edge is half the cube's edge.
// @retail 0x3fd20
bool cube_is_outside_planes(plane3f const *planes, point3f const *center, real half_edge)
{
	real sphere_radius = half_edge * k_square_root_of_three;
	for (long i = 0; i < (long)k_view_volume_plane_count; ++i)
	{
		if (plane_distance_to_point(&planes[i], center) >= sphere_radius)
			return true;
	}
	return false;
}

#define k_lightmap_color_stream 1
#define k_lightmap_packed_color_bytes 4
#define k_lightmap_other_color_bytes 3

// Finds the baked vertex colors of an instance of level geometry or, without is_instance, of a section of an object.
// Returns the resource's own stream, shared by all that use it, with its offsets changed to the first vertex.
// Stream 1 holds the colors. Each vertex takes four bytes in _vertex_layout_color and three otherwise.
// Returns null if the resource has no colors.
// @retail 0x4dc60
s_geometry_stream *lightmap_get_vertex_color_stream(s_level_lightmap *lightmap, long index, bool is_instance, long section_index)
{
	s_geometry_stream *result = 0;
	s_lightmap_vertex_run *run;
	word const *first_vertex;
	if (is_instance)
	{
		run = &lightmap->instance_runs[index];
		first_vertex = run->first_vertices;
	}
	else
	{
		run = &lightmap->object_runs[index];
		first_vertex = &run->first_vertices[section_index];
	}
	s_lightmap_vertex_resource *resource = &lightmap->resources[run->resource_index];
	if (resource->flags & k_lightmap_has_vertex_colors_flag)
	{
		result = &resource->runtime->streams[k_lightmap_color_stream];
		long offset = result->description.format == _vertex_layout_color ?
			k_lightmap_packed_color_bytes * *first_vertex : k_lightmap_other_color_bytes * *first_vertex;
		result->description.data_offset = offset;
		result->description.offset = offset;
	}
	return result;
}

#define k_transition_smoothing 0.92f
#define k_transition_complete_threshold 0.999f

// Returns a running average of transition progress clamped to [0, 1]. The filter's previous
// value stays at zero. Inputs of 0.999 or more return 1 regardless of the average.
// @retail 0x288e0
real screen_transition_smooth_progress(real value)
{
	real change = value - g_screen_transition_progress_filter.previous.value;
	if (0.0f > change)
		change = 0.0f;
	g_screen_transition_progress_filter.delta.value = g_screen_transition_progress_filter.delta.value * k_transition_smoothing +
		change * (1.0f - k_transition_smoothing);
	real result = g_screen_transition_progress_filter.delta.value + g_screen_transition_progress_filter.previous.value;
	if (value >= k_transition_complete_threshold)
		return 1.0f;
	if (0.0f > result)
		result = 0.0f;
	else if (result > 1.0f)
		result = 1.0f;
	return result;
}

// Returns a random value from mean minus spread to mean plus spread, then clamped to the limits.
// @retail 0x36a40
inline real real_random_step_clamped(real mean, real spread, real minimum, real maximum)
{
	// The pointers to the parameters stand to match the original's code.
	real const *mean_reference = &mean;
	real const *spread_reference = &spread;
	real const *minimum_reference = &minimum;
	dword sample = random_next(&g_random_seeds->local_seed);
	real random = (real)sample * (1.0f / k_maximum_random_word);
	real result = (random + random - 1.0f) * *spread_reference + *mean_reference;
	if (result < *minimum_reference)
		return *minimum_reference;
	if (result > maximum)
		result = maximum;
	return result;
}

// Packed positions use 10 bits each for X and Y and 12 for Z.
real g_placement_unpack_xy_scale = k_placement_ten_bit_scale;
real g_placement_unpack_z_scale = k_placement_twelve_bit_scale;

// Limits the change of one part of a color to the range from lower to upper.
PRIVATE __forceinline real color_delta(real value, real lower, real upper)
{
	return value < lower ? lower : value > upper ? upper : value;
}

// Moves each red, green and blue component toward the target by at most step on a scale from 0 to 1.
// Packing rounds the resulting components to bytes and clears the alpha byte.
// @retail 0x3e4e0
void packed_color_approach(dword *current, dword const *target, real step)
{
	color3f color, target_color;
	unpack_color3f(*current, &color);
	unpack_color3f(*target, &target_color);
	real red_delta = target_color.red - color.red;
	real lower = 0.0f - step;
	color.red += color_delta(red_delta, lower, step);
	color.green += color_delta(target_color.green - color.green, lower, step);
	color.blue += color_delta(target_color.blue - color.blue, lower, step);
	*current = pack_color3f(&color);
}

/* A light or a shadow caster for the ranking in fade_list_rank_and_fade. The input holds full strength and the
   ranked output holds the current strength. */
struct s_fade_list_input
{
	union
	{
		dword data[5];
		struct
		{
			byte first_person;  /* the object belongs to the player's own view (object_is_in_first_person_view) */
			union { byte priority; bool has_priority; };  /* k_light_in_first_person_flag, 0 for a shadow caster */
			byte weapon_attachment;  /* a light on a weapon */
			byte exempt_from_fade;  /* k_light_is_kept_from_fading_flag */
			long source_index;  /* the light, or the object that casts the shadow */
			dword object_index;  /* for a light the root of its object, by which lights are grouped */
			union { dword strength_bits; real strength; };
			real screen_size;  /* diameter in pixels, only for the ranking */
		};
	};
};
CHECK_SIZE(s_fade_list_input, 0x14);
CHECK_OFFSET(s_fade_list_input, first_person, 0);
CHECK_OFFSET(s_fade_list_input, priority, 1);
CHECK_OFFSET(s_fade_list_input, weapon_attachment, 2);
CHECK_OFFSET(s_fade_list_input, exempt_from_fade, 3);
CHECK_OFFSET(s_fade_list_input, source_index, 4);
CHECK_OFFSET(s_fade_list_input, object_index, 8);
CHECK_OFFSET(s_fade_list_input, strength, 0xc);
CHECK_OFFSET(s_fade_list_input, strength_bits, 0xc);
CHECK_OFFSET(s_fade_list_input, screen_size, 0x10);

/* Fading adds strength_delta to current_strength. Creation and last sighting are tracked by frame number. */
struct s_fade_list_entry
{
	s_fade_list_input input;
	real strength_delta;
	real current_strength;
	dword last_seen;
	dword created;
};
CHECK_SIZE(s_fade_list_entry, 0x24);
CHECK_OFFSET(s_fade_list_entry, current_strength, 0x18);

/* What fade_list_sort_range puts first */
enum e_fade_list_order
{
	_fade_list_by_strength = 0,
	_fade_list_by_object = 1,  /* the root object for lights */
	_fade_list_by_screen_size = 2,
};

// Sorts the entries from first to last, both included, so that the largest value comes first. order is an
// e_fade_list_order and names the value.
// @retail 0x4b160
void fade_list_sort_range(long first, s_fade_list_entry *entries, long order, long last)
{
	// The volatile reads and writes stand to match the original's code.
	long const volatile *last_reference = &last;
	long bound = *last_reference;
	long i = first;
	if (i <= bound)
	{
		volatile long begin = first + 1;
		do
		{
			for (long j = begin; j <= bound; ++j)
			{
				s_fade_list_entry *previous = &entries[j - 1];
				s_fade_list_entry *current = &entries[j];
				bool swap;
				switch (order)
				{
				case _fade_list_by_strength:
					swap = current->current_strength > previous->current_strength;
					break;
				case _fade_list_by_object:
					// Object indices sort as signed values even though the input stores a dword.
					swap = (long)previous->input.object_index < (long)current->input.object_index;
					break;
				default:
					swap = current->input.screen_size > previous->input.screen_size;
					break;
				}
				if (swap)
				{
					s_fade_list_entry temporary = *previous;
					*previous = *current;
					*current = temporary;
					bound = *last_reference;
				}
			}
		} while (++i <= bound);
	}
}

real g_weather_elapsed_seconds;

__declspec(noinline)
// Varies wind speed along a fixed direction and adds a gust of varying direction and strength.
// @retail 0x4b3d0
void weather_perturb_wind(s_weather_wind *state)
{
	state->speed_fraction = real_random_step_clamped(state->speed_fraction, state->speed_change_rate * g_weather_elapsed_seconds, 0.0f, 1.0f);
	real speed = (state->speed_maximum - state->speed_minimum) * state->speed_fraction + state->speed_minimum;
	vector3f_scale(&state->direction, speed, &state->velocity);
	state->first_fraction = real_random_step_clamped(state->first_fraction, state->direction_change_rate * g_weather_elapsed_seconds, -1.0f, 1.0f);
	state->second_fraction = real_random_step_clamped(state->second_fraction, state->direction_change_rate * g_weather_elapsed_seconds, -1.0f, 1.0f);
	state->magnitude_fraction = real_random_step_clamped(state->magnitude_fraction, state->magnitude_change_rate * g_weather_elapsed_seconds, 0.0f, 1.0f);
	vector3f_add_scaled(&state->base_direction, &state->first_axis, state->first_fraction * state->direction_scale, &state->perturbation);
	vector3f_add_scaled(&state->perturbation, &state->second_axis, state->second_fraction * state->direction_scale, &state->perturbation);
	vector3f_normalize_get_length(&state->perturbation);
	vector3f_scale(&state->perturbation, state->magnitude * state->magnitude_fraction, &state->perturbation);
	vector3f_add(&state->velocity, &state->perturbation, &state->velocity);
	state->jitter_step = state->jitter_change_rate * g_weather_elapsed_seconds;
}

#include "interface_draw_inputs.h"
real g_screen_effect_primary_weight, g_screen_effect_secondary_weight;

/* The contributions of the three color channels to the brightness of the light. */
#define k_luminance_red 0.299f
#define k_luminance_green 0.587f
#define k_luminance_blue 0.114f

/* The keys of the numbers that a shader can ask for, as in g_shader_input_dependency_table (shader_pass_parameters.cpp).
   They are the places in s_shader_pass_state.scalars. Names with a _layer, _layers or _plane come from the view's fog:
   see s_fog_state in fog_state.h. Several keys give the same number. The keys left out here have no value. */
enum e_shader_external_scalar
{
	_shader_scalar_zero = 0,
	_shader_scalar_second_zero = 2,
	_shader_scalar_plane_amount = 3,
	_shader_scalar_layers_fraction = 4,
	_shader_scalar_first_layer_amount = 10,
	_shader_scalar_one = 12,
	_shader_scalar_third_zero = 13,
	_shader_scalar_limited_shadow_opacity = 16,  /* at most 1 */
	_shader_scalar_shadow_opacity = 17,
	_shader_scalar_first_layer_share = 18,  /* first_layer_amount times layers_fraction */
	_shader_scalar_plane_amount_at_viewer = 19,  /* plane_amount times plane_viewer_depth */
	_shader_scalar_plane_amount_left = 20,  /* plane_amount times what plane_viewer_depth leaves of 1 */
	_shader_scalar_primary_light_scale = 21,
	_shader_scalar_second_one = 22,
	_shader_scalar_object_brightness = 23,  /* ambient plus primary light, 0 to 1 */
	_shader_scalar_first_layer_amount_again = 24,
	_shader_scalar_layers_fraction_again = 25,
	_shader_scalar_plane_share_of_layers = 26,  /* plane_amount times what layers_fraction leaves of 1 */
	_shader_scalar_first_layer_share_again = 27,
	_shader_scalar_second_layer_amount = 28,
	_shader_scalar_first_layer_priority = 29,
	_shader_scalar_second_layer_uncovered = 30,  /* second_layer_amount times what first_layer_priority leaves of 1 */
	_shader_scalar_first_layer_covering = 31,  /* first_layer_amount times first_layer_priority */
	_shader_scalar_third_layer_amount = 32,
	_shader_scalar_plane_amount_again = 33,
	_shader_scalar_plane_viewer_depth = 34,
	_shader_scalar_plane_amount_left_again = 35,
	_shader_scalar_plane_amount_at_viewer_again = 36,
	_shader_scalar_biped_transparency = 37,  /* of the first biped among the object and its parents, or 0 */
	_shader_scalar_fourth_zero = 38,
	_shader_scalar_fog_sheet_offset = 39,  /* where the sheets start, in units of their depth and negative */
	_shader_scalar_hud_opacity = 40,
	_shader_scalar_screen_effect_primary_weight = 41,
	_shader_scalar_screen_effect_secondary_weight = 42,
};

// Returns the number that a shader asks for by its key, an e_shader_external_scalar. Other keys are not allowed.
// The numbers are constants, fog, object lighting, fades, weights of a screen effect and the opacity of the HUD.
// g_shader_input_context supplies the current shader inputs. Without it _shader_scalar_object_brightness is 1.
// _shader_scalar_biped_transparency needs it.
// @retail 0x336f0
real shader_input_get_scalar(long selector)
{
	real result;
	switch (selector)
	{
	case _shader_scalar_zero: result = 0.0f; break;
	case _shader_scalar_second_zero: result = 0.0f; break;
	case _shader_scalar_third_zero: result = 0.0f; break;
	case _shader_scalar_fourth_zero: result = 0.0f; break;
	case _shader_scalar_limited_shadow_opacity: result = 1.0f > g_shader_input_state.shadow_opacity ? g_shader_input_state.shadow_opacity : 1.0f; break;
	case _shader_scalar_object_brightness:
		if (g_shader_input_context)
		{
			vector3f summed;
			vector3f_add(&g_shader_input_context->lighting.ambient_color_vector, &g_shader_input_context->lighting.primary_color_vector, &summed);
			real value = summed.i * k_luminance_red + summed.j * k_luminance_green + summed.k * k_luminance_blue;
			result = 0.0f > value ? 0.0f : value > 1.0f ? 1.0f : value;
		}
		else
			result = 1.0f;
		break;
	case _shader_scalar_one: result = 1.0f; break;
	case _shader_scalar_second_one: result = 1.0f; break;
	case _shader_scalar_shadow_opacity: result = g_shader_input_state.shadow_opacity; break;
	case _shader_scalar_first_layer_amount: result = g_frame_storage.first_layer_amount; break;
	case _shader_scalar_first_layer_amount_again: result = g_frame_storage.first_layer_amount; break;
	case _shader_scalar_plane_amount: result = g_frame_storage.plane_amount; break;
	case _shader_scalar_plane_amount_again: result = g_frame_storage.plane_amount; break;
	case _shader_scalar_layers_fraction: result = g_frame_storage.layers_fraction; break;
	case _shader_scalar_layers_fraction_again: result = g_frame_storage.layers_fraction; break;
	case _shader_scalar_first_layer_share: result = g_frame_storage.layers_fraction * g_frame_storage.first_layer_amount; break;
	case _shader_scalar_first_layer_share_again: result = g_frame_storage.layers_fraction * g_frame_storage.first_layer_amount; break;
	case _shader_scalar_plane_amount_at_viewer: result = g_frame_storage.plane_viewer_depth * g_frame_storage.plane_amount; break;
	case _shader_scalar_plane_amount_at_viewer_again: result = g_frame_storage.plane_viewer_depth * g_frame_storage.plane_amount; break;
	case _shader_scalar_plane_amount_left: result = (1.0f - g_frame_storage.plane_viewer_depth) * g_frame_storage.plane_amount; break;
	case _shader_scalar_plane_amount_left_again: result = (1.0f - g_frame_storage.plane_viewer_depth) * g_frame_storage.plane_amount; break;
	case _shader_scalar_primary_light_scale: result = g_shader_input_state.primary_light_scale; break;
	case _shader_scalar_plane_share_of_layers: result = (1.0f - g_frame_storage.layers_fraction) * g_frame_storage.plane_amount; break;
	case _shader_scalar_second_layer_amount: result = g_frame_storage.second_layer_amount; break;
	case _shader_scalar_first_layer_priority: result = g_frame_storage.first_layer_priority; break;
	case _shader_scalar_second_layer_uncovered: result = (1.0f - g_frame_storage.first_layer_priority) * g_frame_storage.second_layer_amount; break;
	case _shader_scalar_first_layer_covering: result = g_frame_storage.first_layer_priority * g_frame_storage.first_layer_amount; break;
	case _shader_scalar_third_layer_amount: result = g_frame_storage.third_layer_amount; break;
	case _shader_scalar_plane_viewer_depth: result = g_frame_storage.plane_viewer_depth; break;
	case _shader_scalar_biped_transparency: result = object_get_biped_transparency(g_shader_input_context->object_index); break;
	case _shader_scalar_fog_sheet_offset:
		// The offset is the negative start distance in units of the fog sheet's depth.
		if (g_render_view_storage.view_context.sheets_tag_index != NONE && g_render_view_storage.view_context.sheet_end_distance > g_render_view_storage.view_context.sheet_start_distance)
			result = 0.0f - (1.0f / (g_render_view_storage.view_context.sheet_end_distance - g_render_view_storage.view_context.sheet_start_distance)) * g_render_view_storage.view_context.sheet_start_distance;
		else
			result = 0.0f;
		break;
	case _shader_scalar_hud_opacity:
		if (g_render_view_storage.view_context.local_user >= 0 && g_render_view_storage.view_context.local_user < k_local_player_limit)
			result = g_interface_draw_inputs.hud_opacity[g_render_view_storage.view_context.local_user];
		else
			result = 1.0f;
		break;
	case _shader_scalar_screen_effect_primary_weight: result = g_screen_effect_primary_weight; break;
	case _shader_scalar_screen_effect_secondary_weight: result = g_screen_effect_secondary_weight; break;
	default: __assume(0);
	}
	return result;
}

// A flare supplies all five values before visibility_slot_find_or_add packs them into a slot.
CHECK_OFFSET(s_slot_key, for_first_person, 0);
CHECK_OFFSET(s_slot_key, view_index, 4);
CHECK_OFFSET(s_slot_key, kind, 8);
CHECK_OFFSET(s_slot_key, owner_index, 0xc);
CHECK_OFFSET(s_slot_key, flare_index, 0x10);

// Queues a lens flare for this view and returns true if it gets a slot to test how much is visible.
// The view, first-person flag, owner kind (e_visibility_slot_kind), owner index and flare index within the owner
// identify the slot. It keeps the first request's packed flare for the frame. The test can leave nothing to draw.
// A flare with second_test_halvings requests a second slot but can use the first without it.
// @retail 0x2dba0
bool lens_flare_queue_for_view(long tag, bool for_first_person, long kind, long owner_index, long flare_index, point3f const *position, vector3f const *direction, color3f const *color, real alpha, real amount, real scale)
{
	bool result = false;
	if (g_render_view_storage.view_context.view_index != NONE && tag != NONE && alpha > 0.0f)
	{
		s_lens_flare_definition *definition = (s_lens_flare_definition *)g_tag_instances[tag & k_tag_index_mask].bytes;
		if (amount > 0.0f || !(definition->flags_third & k_lens_flare_hidden_without_strength_flag))
		{
			bool hidden = (for_first_person && (definition->flags_low & k_lens_flare_hidden_in_first_person_flag)) || (!for_first_person && (definition->flags_low & k_lens_flare_hidden_in_third_person_flag));
			if (!hidden)
			{
				vector3f delta;
				vector3d_from_points3d(&g_render_view_storage.camera.position, position, &delta);
				if (definition->near_distance == definition->far_distance ||
					definition->far_distance > dot3f(&delta, &g_render_view_storage.camera.forward))
				{
					s_slot_key key;
					memset(&key, 0, sizeof(key));
					key.for_first_person = for_first_person;
					key.view_index = g_render_view_storage.view_context.view_index;
					key.kind = kind;
					key.owner_index = owner_index;
					key.flare_index = flare_index;
					s_lens_flare_record record;
					lens_flare_record_pack(tag, position, direction, color, alpha, amount, scale, &record);
					long index = visibility_slot_find_or_add(&key, &record, sizeof(record));
					if (index != NONE)
					{
						long next = NONE;
						if (definition->second_test_halvings)
						{
							key.kind = _visibility_slot_second_flare_test;
							next = visibility_slot_find_or_add(&key, &record, sizeof(record));
						}
						visibility_slot_set_link(next, index);
						result = true;
					}
				}
			}
		}
	}
	return result;
}

enum
{
	k_shadow_level_without_distance_fade = 4,
	/* the place of detail_distances in s_model_distance_settings, counted in numbers */
	k_detail_distances_index = (long)(offsetof(s_model_distance_settings, detail_distances) / sizeof(real)),
};

#define k_shadow_fade_radii 7.0f
#define k_shadow_fade_threshold 0.095f

// Writes object and shadow opacity from 0 to 255. If both objects have models, the root supplies the fade distances.
// Below shadow level 4 the shadow fades over seven object radii and vanishes at a remaining fraction of 0.095 or less.
// At level 4 or above the fade starts at k_real_max.
// @retail 0x4baf0
void object_get_distance_fades(long object_index, real distance, byte *object_opacity, byte *shadow_opacity)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	// The detail override and the never-fade flag keep both object and shadow opaque.
	// Without either, an object with no model leaves both opacities at zero.
	bool opaque = (bool)((object->object_flags >> (long)_object_never_fades_bit) & 1) | g_render_view_storage.uses_detail_override;
	*object_opacity = 0;
	*shadow_opacity = 0;
	if (opaque)
	{
		*object_opacity = 0xff;
		*shadow_opacity = 0xff;
		return;
	}
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	if (definition->model.tag_index != NONE)
	{
		s_model_distance_settings *settings =
			&((s_model_tag_view *)g_tag_instances[definition->model.tag_index & k_tag_index_mask].bytes)->distance_settings;
		// An attachment can borrow the root model's fade distances.
		long root_index = object_get_root(object_index);
		if (root_index != object_index)
		{
			s_object_common_datum *root = OBJECT_DATUM_AT(root_index);
			s_object_definition *root_definition = (s_object_definition *)g_tag_instances[root->definition_index & k_tag_index_mask].bytes;
			if (root_definition->model.tag_index != NONE)
				settings =
					&((s_model_tag_view *)g_tag_instances[root_definition->model.tag_index & k_tag_index_mask].bytes)->distance_settings;
		}
		// The shadow level selects the detail distance at which the shadow starts to fade.
		long level = k_shadow_level_without_distance_fade - settings->shadow_level;
		real width = object->bounds_radius * k_shadow_fade_radii;
		real shadow_fade = 1.0f;
		real object_fade = 1.0f;
		// Read detail_distances by index from the start of settings to match the original's code.
		real limit = level > 0 ? ((real *)settings)[
			(level > k_shadow_level_without_distance_fade ? k_shadow_level_without_distance_fade : level) + k_detail_distances_index] : k_real_max;
		if (distance >= limit + width)
			shadow_fade = 0.0f;
		else if (distance > limit)
		{
			shadow_fade = 1.0f - (distance - limit) / width;
			if (shadow_fade < 0.0f)
				shadow_fade = 0.0f;
			else if (shadow_fade > 1.0f)
				shadow_fade = 1.0f;
			else if (shadow_fade <= k_shadow_fade_threshold)
				shadow_fade = 0.0f;
		}
		// Without a positive end distance the object stays opaque.
		if (settings->end_distance > 0.0f)
		{
			if (distance >= settings->end_distance)
				object_fade = 0.0f;
			else if (distance > settings->start_distance)
				object_fade = 1.0f - (distance - settings->start_distance) / (settings->end_distance - settings->start_distance);
		}
		*object_opacity = (byte)(object_fade * 255.0f);
		*shadow_opacity = (byte)(shadow_fade * 255.0f);
	}
}

#include "vector_angles.h"

// Adds offset to each position, applies the sky's rotation, scale and share of camera movement and returns true.
// A clear sky model flag or NONE index leaves out untouched and returns false. Otherwise the sky must be loaded.
// If physics holds its scratch pool, the function releases both overflow pools first and restores only the scratch
// pool.
// @retail 0x3ebd0
bool __stdcall sky_transform_matrices(vector3f const *offset, transform4x3f const *matrices, transform4x3f *out, long count)
{
	bool result = false;
	bool restore = g_physlib_scratch_pool != NULL;
	if (restore)
		physlib_overflow_pools_dispose();
	if (g_render_view_storage.view_context.sky_has_render_model && g_render_view_storage.view_context.sky_index != NONE)
	{
		s_loaded_scenario *scenario = g_scenario;
		long index = NONE;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < scenario->sky_count)
			index = scenario->skies[(short)g_render_view_storage.view_context.sky_index].tag_index;
		s_sky_model_view *definition = NULL;
		if (index != NONE)
			definition = (s_sky_model_view *)g_tag_instances[index & k_tag_index_mask].bytes;
		vector3f forward;
		direction_from_angles(&forward, definition->yaw, 0.0f);
		matrix3x3 axes;
		axes.forward = forward;
		axes.left.i = forward.k * g_real_math_up3d->j - forward.j * g_real_math_up3d->k;
		axes.left.j = forward.i * g_real_math_up3d->k - forward.k * g_real_math_up3d->i;
		axes.left.k = forward.j * g_real_math_up3d->i - forward.i * g_real_math_up3d->j;
		axes.up = *g_real_math_up3d;
		transform4x3f transform = *g_real_math_identity_matrix4x3;
		transform.rotation = axes;
		transform.scale = definition->scale;
		transform.position.x = definition->camera_position_scale * g_render_view_storage.camera.position.x;
		transform.position.y = definition->camera_position_scale * g_render_view_storage.camera.position.y;
		transform.position.z = definition->camera_position_scale * g_render_view_storage.camera.position.z;
		for (long i = 0; i < count; ++i)
		{
			memcpy(&out[i], &matrices[i], sizeof(transform4x3f));
			vector3f_add((vector3f const *)&out[i].position, offset, (vector3f *)&out[i].position);
			matrix4x3_concatenate(&transform, &out[i], &out[i]);
		}
		result = true;
	}
	if (restore)
		physlib_scratch_pool_initialize();
	return result;
}

// Subtracts the object's position from each node position, transforms the matrices into sky space and returns true.
// A clear sky model flag or NONE index leaves out untouched and returns false. Otherwise the sky must be loaded.
// @retail 0x3d480
bool sky_object_transform_nodes(long object_index, long count, transform4x3f const *matrices, transform4x3f *out)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	point3f const *position = &object->position;
	vector3f offset;
	offset.i = g_real_math_origin3d->x - position->x;
	offset.j = g_real_math_origin3d->y - position->y;
	offset.k = g_real_math_origin3d->z - position->z;
	return sky_transform_matrices(&offset, matrices, out, count);
}

#include "quaternion_and_segment_math.h"
#include "box3f_points_and_edges.h"
#include "value_limits.h"

/* A box that can be turned: its place and axes, and half its size along each of them */
struct s_oriented_box
{
	transform4x3f matrix;
	vector3f half_extents;
};

/* A field of the camera, read by its offset where the original's code asks for that */
#define CAMERA_QUERY_FIELD(type, context, field) \
	(*(type *)((byte *)(context) + (long)(offsetof(s_visible_cluster_collection, cameras) + offsetof(s_planar_camera, field))))

// Tells whether a box can be on the screen: whether the bounds of its edges, clipped and projected, overlap the
// view rectangle. Each edge contributes two endpoints before clipping.
// @retail 0x320b0
bool render_box_is_on_screen(s_oriented_box const *box)
{
	s_visible_cluster_collection *context = g_visibility_camera_query.found_clusters;
	box3f bounds;
	bounds.x0 = 0.0f - box->half_extents.i;
	bounds.x1 = box->half_extents.i;
	bounds.y0 = 0.0f - box->half_extents.j;
	bounds.y1 = box->half_extents.j;
	bounds.z0 = 0.0f - box->half_extents.k;
	bounds.z1 = box->half_extents.k;
	// Edge endpoints in box space and world space, respectively.
	box3f_edge edges[k_box3f_edge_count];
	point3f transformed[k_box3f_edge_count * 2];
	box3f_get_edges(&bounds, k_box3f_edge_count, edges);
	// Indices 2 * edge and 2 * edge + 1 are edges[edge][0] and edges[edge][1].
	// The flat point access preserves the original code for the two transforms.
	for (long edge = 0; edge < k_box3f_edge_count; ++edge)
	{
		{
			long i = edge * 2;
			real x = ((point3f *)edges)[i].x;
			real y = ((point3f *)edges)[i].y;
			real z = ((point3f *)edges)[i].z;
			if (box->matrix.scale != 1.0f)
			{
				x = box->matrix.scale * x;
				y = box->matrix.scale * y;
				z = box->matrix.scale * z;
			}
			transformed[i].x = box->matrix.forward.i * x + box->matrix.left.i * y + box->matrix.up.i * z + box->matrix.position.x;
			transformed[i].y = box->matrix.forward.j * x + box->matrix.left.j * y + box->matrix.up.j * z + box->matrix.position.y;
			transformed[i].z = box->matrix.forward.k * x + box->matrix.left.k * y + box->matrix.up.k * z + box->matrix.position.z;
		}
		{
			long i = edge * 2 + 1;
			real x = ((point3f *)edges)[i].x;
			real y = ((point3f *)edges)[i].y;
			real z = ((point3f *)edges)[i].z;
			if (box->matrix.scale != 1.0f)
			{
				x = box->matrix.scale * x;
				y = box->matrix.scale * y;
				z = box->matrix.scale * z;
			}
			transformed[i].x = box->matrix.forward.i * x + box->matrix.left.i * y + box->matrix.up.i * z + box->matrix.position.x;
			transformed[i].y = box->matrix.forward.j * x + box->matrix.left.j * y + box->matrix.up.j * z + box->matrix.position.y;
			transformed[i].z = box->matrix.forward.k * x + box->matrix.left.k * y + box->matrix.up.k * z + box->matrix.position.z;
		}
	}
	s_bounds3d projected;
	bool visible = view_clip_and_project_segments((s_planar_camera_view *)context->cameras,
		CAMERA_QUERY_FIELD(real, context, near_distance), transformed, k_box3f_edge_count * 2,
		NULL, NULL, &projected, true, false);
	visible &= projected.x1 >= context->cameras[0].volume.rectangle.x0 && context->cameras[0].volume.rectangle.x1 >= projected.x0 &&
		projected.y1 >= context->cameras[0].volume.rectangle.y0 && context->cameras[0].volume.rectangle.y1 >= projected.y0;
	return visible;
}

enum
{
	k_weather_layer_position_words = k_weather_layer_count * sizeof(point3f) / sizeof(dword),
	k_weather_motion_prefix_words = offsetof(s_weather_layer_motion, camera) / sizeof(dword),
	k_weather_camera_words = sizeof(point3f) / sizeof(dword),
};

// Resets a set of fog layers: positions, fades, depths and camera position for four views. Randomizes each
// layer's jitter.
// Each layer's initial speed becomes its speed limit. The accumulated offsets are left alone.
// @retail 0x36f50
void weather_fog_layers_initialize(byte *state)
{
	// a random number from -1 to 1
	struct signed_fraction
	{
		static __forceinline real evaluate(s_random_globals *state)
		{
			real fraction = (real)random_next(&state->local_seed) * (1.0f / k_maximum_random_word);
			return fraction * 2.0f - 1.0f;
		}
	};
	s_random_globals *random = g_random_seeds;
	// The cursor stays on motion within each view. The clearing loops write whole 32-bit words.
	s_weather_layer_motion *entry = &((s_weather_layers *)state)->views[0].motion;
	for (long i = 0; i < k_local_player_limit; ++i, entry = (s_weather_layer_motion *)((byte *)entry + sizeof(s_weather_layer_view)))
	{
		// Back up from motion to s_weather_layer_view.positions.
		// Clear the three layer positions, three words each.
		dword *clear = (dword *)((byte *)entry - offsetof(s_weather_layer_view, motion));
		for (long n = 0; n < (long)k_weather_layer_position_words; ++n)
			*clear++ = 0;
		// Clear three fades, three unknown words and three depths.
		// The next two loops clear the three depths again and the three camera coordinates.
		clear = (dword *)entry;
		for (long n = 0; n < (long)k_weather_motion_prefix_words; ++n)
			*clear++ = 0;
		clear = (dword *)entry->depths;
		for (long n = 0; n < (long)NUMBEROF(entry->depths); ++n)
			*clear++ = 0;
		clear = (dword *)&entry->camera;
		for (long n = 0; n < (long)k_weather_camera_words; ++n)
			*clear++ = 0;
		entry->gain = 1.0f;
		entry->weather_fade = 1.0f;
		entry->phase = 0.0f;

		// All views take their speed limits from the same three starting velocities.
		vector3f const *first_velocity = &((s_weather_layers const *)state)->velocities[0];
		vector3f const *second_velocity = &((s_weather_layers const *)state)->velocities[1];
		vector3f const *third_velocity = &((s_weather_layers const *)state)->velocities[2];
		entry->maximum_speeds[0] = (real)sqrt((real)(first_velocity->i * first_velocity->i) +
			(real)(first_velocity->j * first_velocity->j) + (real)(first_velocity->k * first_velocity->k));
		entry->maximum_speeds[1] = (real)sqrt((real)(second_velocity->i * second_velocity->i) +
			(real)(second_velocity->j * second_velocity->j) + (real)(second_velocity->k * second_velocity->k));
		entry->maximum_speeds[2] = (real)sqrt((real)(third_velocity->i * third_velocity->i) +
			(real)(third_velocity->j * third_velocity->j) + (real)(third_velocity->k * third_velocity->k));
		entry->jitter[0].i = signed_fraction::evaluate(random);
		entry->jitter[0].j = signed_fraction::evaluate(random);
		entry->jitter[0].k = signed_fraction::evaluate(random);
		entry->jitter[1].i = signed_fraction::evaluate(random);
		entry->jitter[1].j = signed_fraction::evaluate(random);
		entry->jitter[1].k = signed_fraction::evaluate(random);
		entry->jitter[2].i = signed_fraction::evaluate(random);
		entry->jitter[2].j = signed_fraction::evaluate(random);
		entry->jitter[2].k = signed_fraction::evaluate(random);
	}
}

// The vertex callback receives the address of the draw's s_screen_quad_parameters as a row of reals.
#define SCREEN_QUAD_PARAMETERS ((s_screen_quad_parameters const *)parameters)

// Each offset or scale has two reals. Flat indexing preserves the addressing instructions.
#define SCREEN_QUAD_COMPONENT(field, index, axis) \
	(parameters[offsetof(s_screen_quad_parameters, field) / sizeof(real) + \
		((long)offsetof(point2f, axis) / (long)sizeof(real) + (index) * 2)])

// Writes a screen quad or grid vertex's position, texture coordinates or plain coordinates and returns true.
// Texture coordinates can shift, scale and move toward or away from the center. Half the distortion shifts
// the first texture left and up, the second right and up, the third left and down and the fourth right and down.
// An unknown attribute or a texture index at or above count leaves out untouched and returns false.
// @retail 0x34100
bool __stdcall screen_quad_get_vertex_attribute(long attribute, real const *rectangle, real const *coordinates,
	real *out, real const *parameters)
{
	long index = attribute - _screen_quad_first_texture;
	real center_x = (rectangle[0] + rectangle[1]) * 0.5f;
	real center_y = (rectangle[2] + rectangle[3]) * 0.5f;
	switch (attribute)
	{
	case _screen_quad_position:
		screen_quad_get_vertex_position(rectangle, coordinates, out, SCREEN_QUAD_PARAMETERS->depth);
		{
			real const &multiplier = SCREEN_QUAD_PARAMETERS->scale;
			out[0] *= multiplier;
			out[1] *= multiplier;
		}
		return true;
	case _screen_quad_first_texture:
	case _screen_quad_second_texture:
	case _screen_quad_third_texture:
	case _screen_quad_fourth_texture:
		if (index >= SCREEN_QUAD_PARAMETERS->count)
			return false;
		out[0] = (rectangle[1] - rectangle[0]) * coordinates[0] + rectangle[0];
		out[1] = (rectangle[3] - rectangle[2]) * coordinates[1] + rectangle[2];
		out[2] = 0.0f;
		out[3] = 1.0f;
		if (SCREEN_QUAD_PARAMETERS->weights[index] != 0.0f)
		{
			// Positive weight pulls the sample toward the center and negative weight pushes it away.
			// Unless low equals high, the weight grows from zero at radius low to its full value at radius high.
			real weight = SCREEN_QUAD_PARAMETERS->weights[index];
			if (SCREEN_QUAD_PARAMETERS->low != SCREEN_QUAD_PARAMETERS->high)
			{
				real radius = (real)sqrt(PIN((coordinates[1] * 2.0f - 1.0f) * (coordinates[1] * 2.0f - 1.0f) + (coordinates[0] * 2.0f - 1.0f) * (coordinates[0] * 2.0f - 1.0f), 0.0f, 1.0f));
				real fraction = PIN((radius - SCREEN_QUAD_PARAMETERS->low) /
					(SCREEN_QUAD_PARAMETERS->high - SCREEN_QUAD_PARAMETERS->low), 0.0f, 1.0f);
				weight *= fraction;
			}
			real x_sign = -0.5f;
			if (index & 1)
				x_sign = 0.5f;
			out[0] = ((SCREEN_QUAD_PARAMETERS->distortion * x_sign + weight * center_x) + (1.0f - weight) * out[0]) *
				SCREEN_QUAD_COMPONENT(scales, index, x);
			real y_sign = !(index & ~1) ? -0.5f : 0.5f;
			out[1] = ((1.0f - weight) * out[1] + SCREEN_QUAD_PARAMETERS->distortion * y_sign + weight * center_y) *
				SCREEN_QUAD_COMPONENT(scales, index, y);
		}
		else
		{
			real x_sign = -0.5f;
			if (index & 1)
				x_sign = 0.5f;
			out[0] = (SCREEN_QUAD_PARAMETERS->distortion * x_sign + out[0]) *
				SCREEN_QUAD_COMPONENT(scales, index, x);
			real y_sign = (index & ~1) ? 0.5f : -0.5f;
			out[1] = (SCREEN_QUAD_PARAMETERS->distortion * y_sign + out[1]) *
				SCREEN_QUAD_COMPONENT(scales, index, y);
		}
		out[0] += SCREEN_QUAD_COMPONENT(offsets, index, x);
		out[1] += SCREEN_QUAD_COMPONENT(offsets, index, y);
		return true;
	case _screen_quad_plain_coordinates:
		out[0] = coordinates[0];
		out[1] = coordinates[1];
		return true;
	default:
		return false;
	}
}

#undef SCREEN_QUAD_COMPONENT
#undef SCREEN_QUAD_PARAMETERS

/* Computes (direction x right) x direction. For a unit direction this is the component of
   the camera's right axis perpendicular to that direction. */
PRIVATE inline void camera_right_perpendicular_to_direction(vector3f const *direction, vector3f *perpendicular)
{
	vector3f cross;
	cross.i = direction->j * g_render_view_storage.projection.camera.world_right.k - direction->k * g_render_view_storage.projection.camera.world_right.j;
	cross.j = direction->k * g_render_view_storage.projection.camera.world_right.i - direction->i * g_render_view_storage.projection.camera.world_right.k;
	cross.k = direction->i * g_render_view_storage.projection.camera.world_right.j - direction->j * g_render_view_storage.projection.camera.world_right.i;
	perpendicular->k = direction->j * cross.i - direction->i * cross.j;
	perpendicular->j = direction->i * cross.k - direction->k * cross.i;
	perpendicular->i = direction->k * cross.j - direction->j * cross.k;
}

#define k_half_turns_per_radian 0.31830987f
#define k_radians_per_half_turn 3.1415927f

// Returns the angle that turns the first image of a flare. lens_flare_render uses it as radians.
// For nonzero y, the result is the signed angle in half turns times scale.
// mode (e_lens_flare_angle_mode) chooses a vector and two axes. The vector's parts along them, x and y, give the angle.
// About the flare, x lies along the flare's reversed direction and y along the camera's right axis made perpendicular
// to it. About the view, x lies along the camera's forward axis and y along its right axis.
// No rotation, an unknown mode and a zero y give 0.
// @retail 0x2f2d0
real lens_flare_get_rotation(point3f const *position, vector3f const *direction, long mode, real scale)
{
	real result = 0.0f;
	real y;
	// The sums are ordered to match the original's code.
	real x;
	vector3f perpendicular;
	vector3f reference;
	switch (mode)
	{
	case _lens_flare_angle_none:
		y = 0.0f;
		break;
	case _lens_flare_angle_view_about_flare:
		camera_right_perpendicular_to_direction(direction, &perpendicular);
		reference = g_render_view_storage.camera.forward;
		{
			real k = perpendicular.k;
			real j = perpendicular.j;
			y = j * reference.j + k * reference.k;
		}
		y += reference.i * perpendicular.i;
		x = direction->k * reference.k + direction->j * reference.j;
		x += direction->i * reference.i;
		x = 0.0f - x;
		break;
	case _lens_flare_angle_flare_about_view:
		reference.i = 0.0f - direction->i;
		reference.j = 0.0f - direction->j;
		reference.k = 0.0f - direction->k;
		y = g_render_view_storage.projection.camera.world_right.k * reference.k + g_render_view_storage.projection.camera.world_right.j * reference.j;
		y += g_render_view_storage.projection.camera.world_right.i * reference.i;
		x = g_render_view_storage.projection.camera.world_backward.k * reference.k + g_render_view_storage.projection.camera.world_backward.j * reference.j;
		x += g_render_view_storage.projection.camera.world_backward.i * reference.i;
		x = 0.0f - x;
		break;
	case _lens_flare_angle_sight_line_about_flare:
		camera_right_perpendicular_to_direction(direction, &perpendicular);
		reference.i = position->x - g_render_view_storage.camera.position.x;
		reference.j = position->y - g_render_view_storage.camera.position.y;
		reference.k = position->z - g_render_view_storage.camera.position.z;
		{
			real k = perpendicular.k;
			real j = perpendicular.j;
			y = j * reference.j + k * reference.k;
		}
		y += reference.i * perpendicular.i;
		x = direction->k * reference.k + direction->j * reference.j;
		x += direction->i * reference.i;
		x = 0.0f - x;
		break;
	case _lens_flare_angle_sight_line_about_view:
		reference.i = position->x - g_render_view_storage.camera.position.x;
		reference.j = position->y - g_render_view_storage.camera.position.y;
		reference.k = position->z - g_render_view_storage.camera.position.z;
		y = g_render_view_storage.projection.camera.world_right.k * reference.k + g_render_view_storage.projection.camera.world_right.j * reference.j;
		y += g_render_view_storage.projection.camera.world_right.i * reference.i;
		x = g_render_view_storage.projection.camera.world_backward.k * reference.k + g_render_view_storage.projection.camera.world_backward.j * reference.j;
		x += g_render_view_storage.projection.camera.world_backward.i * reference.i;
		x = 0.0f - x;
		break;
	default:
		y = 0.0f;
		break;
	}
	// A zero y gives zero rotation even when x is negative.
	if (y != 0.0f)
		result = (real)(atan2(y, x) * scale * k_half_turns_per_radian);
	return result;
}

byte g_lens_flare_depth_test_enabled, g_lens_flare_glow_list_overflowed;
s_saved_lens_flare_list g_lens_flare_glow_list;

/* Limits the factor to the range from 0 to 1. */
PRIVATE inline real lens_flare_clamp_size_factor(real value)
{
	real result = value;
	if (value < 0.0f)
		result = 0.0f;
	else if (value > 1.0f)
		result = 1.0f;
	return result;
}

#define k_flare_seed_shift 5
#define k_flare_initial_crc 0xffffffff
#define k_flare_time_whole_shift 8
#define k_flare_time_byte_mask 0xff
#define k_flare_time_fraction_scale (1.0f / 256.0f)

// Draws flare images from the light toward its reflection across the view axis. Always returns 0.
// context is the flare's s_visibility_slot. Only the first image uses the base rotation and axis scales.
// All images need positive combined attenuation. A flare that passes any required visibility test can still
// enter g_lens_flare_glow_list at zero attenuation if the list has room.
// @retail 0x2e9e0
long __stdcall lens_flare_render(byte const *context, s_lens_flare_record const *record)
{
	long tag = NONE;
	real time = game_time_get_seconds();
	point3f position;
	vector3f direction;
	color3f color;
	real alpha, amount, scale;
	lens_flare_record_unpack(record, &tag, &position, &direction, &color, &alpha, &amount, &scale);
	if (tag == NONE)
		return 0;
	s_lens_flare_definition const *definition = (s_lens_flare_definition const *)g_tag_instances[tag & k_tag_index_mask].bytes;
	if (definition->entry_count <= 0)
		return 0;
	// How much of the light can be seen
	real visibility = 1.0f;
	if (!(definition->flags & k_lens_flare_skips_visibility_test_flag))
	{
		visibility = visibility_slot_get_fraction((s_visibility_slot *)context, false);
		if (!(visibility > 0.0f))
			return 0;
	}
	// Images that ignore the second test use the first slot's visibility, even if the flare skips testing, and leave
	// out the opacity curve.
	real own_slot_visibility = visibility_slot_get_fraction((s_visibility_slot *)context, true);
	color3f animated = { 1.0f, 1.0f, 1.0f };
	real attenuation = 1.0f;
	vector3f delta;
	vector3d_from_points3d(&g_render_view_storage.camera.position, &position, &delta);
	real forward = dot3f(&delta, &g_render_view_storage.camera.forward);
	// Reflect the light across the camera's forward axis.
	vector3f reflected;
	vector3f_scale(&g_render_view_storage.camera.forward, forward, &reflected);
	vector3d_from_points3d(&delta.xyz, &reflected.xyz, &reflected);
	vector3f_scale(&reflected, 2.0f, &reflected);
	// Equal thresholds disable the corresponding depth or projection fade.
	real near_distance = definition->near_distance;
	if (near_distance != definition->far_distance)
	{
		real distance_attenuation = (forward - definition->far_distance) / (near_distance - definition->far_distance);
		distance_attenuation = PIN(distance_attenuation, 0.0f, 1.0f);
		attenuation = distance_attenuation;
	}
	// Project the vector from the flare to the viewer onto the flare direction without normalizing it, so distance
	// affects the fade.
	real full_strength_projection = definition->full_strength_projection;
	if (full_strength_projection != definition->zero_strength_projection)
	{
		real inverse = 1.0f / (full_strength_projection - definition->zero_strength_projection);
		real projection = dot3f(&delta, &direction);
		real projection_attenuation = 0.0f - definition->zero_strength_projection * inverse - projection * inverse;
		attenuation *= PIN(projection_attenuation, 0.0f, 1.0f);
	}
	attenuation *= PIN(alpha, 0.0f, 1.0f);
	real own_slot_alpha = own_slot_visibility * attenuation;
	attenuation *= visibility;
	// Unless the curves start with the level, the place of the slot offsets their time.
	if (!(definition->timing_flags & k_lens_flare_starts_with_level_flag))
	{
		// The slot address in 32-byte units supplies the seed. The low two bytes of the hash
		// give whole seconds and 256ths, with the fractional part in the low byte.
		dword seed = (dword)context >> k_flare_seed_shift;
		dword hash = k_flare_initial_crc;
		crc32_add_bytes(&hash, &seed, (long)sizeof(seed));
		time = ((hash >> k_flare_time_whole_shift) & k_flare_time_byte_mask) +
			((hash & k_flare_time_byte_mask) * k_flare_time_fraction_scale + time);
	}
	if (definition->opacity_curve.count > 0)
		attenuation *= tag_function_evaluate((s_tag_data *)definition->opacity_curve.elements, time, 0.0f);
	if (attenuation > 0.0f)
	{
		// The tint and the first image's rotation share a clock.
		real base_angle = lens_flare_get_rotation(&position, &direction,
			definition->angle_mode, definition->angle_scale);
		real camera_angle = (real)atan2((double)dot3f(&delta, &g_render_view_storage.projection.camera.world_right), (double)dot3f(&delta, &g_render_view_storage.projection.camera.world_up));
		if (definition->tint_curve.count > 0)
		{
			s_tag_data *curve = (s_tag_data *)definition->tint_curve.elements;
			color3f sampled;
			tag_function_get_color(curve, tag_function_evaluate_fraction(curve, time, 0.0f), &sampled);
			animated.red = sampled.red;
			animated.green = sampled.green;
			animated.blue = sampled.blue;
		}
		if (definition->angle_curve.count > 0)
			base_angle += tag_function_evaluate((s_tag_data *)definition->angle_curve.elements, time, 0.0f) * k_radians_per_half_turn;
		// Flare strength sets each image's initial size and opacity.
		for (long i = 0; i < definition->entry_count; ++i)
		{
			s_lens_flare_element const *entry = &definition->entries[i];
			real opacity = 1.0f;
			opacity *= PIN((entry->opacity_upper - entry->opacity_lower) * amount + entry->opacity_lower, 0.0f, 1.0f);
			real size = ((entry->size_upper - entry->size_lower) * amount + entry->size_lower) * scale;
			if (!(entry->flags & LENS_FLARE_ELEMENT_FLAG(_lens_flare_element_ignores_link_bit)))
				opacity *= attenuation;
			else
				opacity *= own_slot_alpha;
			if (opacity > 0.0f && size > 0.0f)
			{
				color3f selected = animated;
				point2f axis_scale = { 1.0f, 1.0f };
				real angle = entry->rotation * k_radians_per_degree;
				if (i == 0)
				{
					axis_scale.x = definition->first_scale_x;
					axis_scale.y = definition->first_scale_y;
					angle += base_angle;
				}
				// An image can keep its tint regardless of the light's color.
				selected.red *= entry->tint.red;
				selected.green *= entry->tint.green;
				selected.blue *= entry->tint.blue;
				if (!(entry->flags & LENS_FLARE_ELEMENT_FLAG(_lens_flare_element_keeps_its_color_bit)))
				{
					selected.red *= color.red;
					selected.green *= color.green;
					selected.blue *= color.blue;
				}
				if (entry->flags & LENS_FLARE_ELEMENT_FLAG(_lens_flare_element_turns_with_angle_bit))
					angle += camera_angle;
				if (entry->flags & LENS_FLARE_ELEMENT_FLAG(_lens_flare_element_shrinks_when_covered_bit))
				{
					size *= lens_flare_clamp_size_factor((visibility + 1.0f) * 0.5f);
				}
				if (entry->flags & LENS_FLARE_ELEMENT_FLAG(_lens_flare_element_scales_by_depth_bit))
					size *= forward;
				// Offset 0 is the light, 0.5 the view axis and 1 the reflected light.
				point3f point;
				vector3f_add_scaled((vector3f const *)&position, &reflected, entry->offset, (vector3f *)&point);
				if (!texture_stage_set_bitmap(definition->image_tag, 0, entry->image, 0))
				{
					if (entry->flags & LENS_FLARE_ELEMENT_FLAG(_lens_flare_element_tests_depth_bit))
					{
						if (!g_lens_flare_depth_test_enabled)
						{
							device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
							g_lens_flare_depth_test_enabled = true;
						}
					}
					else if (g_lens_flare_depth_test_enabled)
					{
						device_state_write_cached(D3DRS_ZENABLE, 0);
						g_lens_flare_depth_test_enabled = false;
					}
					D3DDevice::SetVertexData2f(k_vertex_attribute_opacity, PIN(1.0f - entry->fade, 0.0f, 1.0f), 0.0f);
					real sine = angle == 0.0f ? 0.0f : (real)sin((double)angle);
					real cosine = angle == 0.0f ? 1.0f : (real)cos((double)angle);
					sprite_draw(&point, axis_scale.x * size, axis_scale.y * size, cosine, sine,
						pack_alpha_and_color3f(opacity, &selected));
				}
			}
		}
	}
	// The glow pass follows the last flare in the view.
	if (definition->flags & k_lens_flare_draws_glow_flag)
	{
		if (g_lens_flare_glow_list.count < k_lens_flare_glow_limit)
		{
			s_saved_lens_flare *saved = &g_lens_flare_glow_list.records[g_lens_flare_glow_list.count++];
			saved->tag = tag;
			saved->position = position;
		}
		else if (!g_lens_flare_glow_list_overflowed)
			g_lens_flare_glow_list_overflowed = true;
	}
	return 0;
}

/* An entry of g_frame_storage.projection_matrix, read through projection as world_to_camera is below.
   Rows 0 to 2 multiply the camera's x, y and z, row 3 is added. The columns give clip-space x, y, z and w. */
#define FRAME_PROJECTION_ENTRY(row, column) \
	(g_frame_storage.projection[(long)((offsetof(s_frame_storage, projection_matrix) - \
		offsetof(s_frame_storage, projection)) / sizeof(real)) + (row) * 4 + (column)])

// Projects a sphere to the screen and returns true if its radius and its center's clip-space z are positive.
// Otherwise it writes nothing. screen gets the center in pixels and extent gets the pixel radii at that depth.
// screen[2] and screen[3] scale z/w and w/far_distance by 16777215. Only screen[2] is capped there.
// @retail 0x48b00
bool render_project_sphere_to_screen(point3f const *point, real radius, real *screen, real *extent)
{
	bool result = false;
	if (radius > 0.0f)
	{
		short width = (short)(g_frame_storage.right - g_frame_storage.left);
		short height = (short)(g_frame_storage.bottom - g_frame_storage.top);
		real x = point->x, y = point->y, z = point->z;
		// Read world_to_camera by index (scale, forward, left, up, position) to match the original's code.
		// Its vectors are the world's x, y and z axes in camera space, its position the world's origin there.
		if (g_frame_storage.projection[0] != 1.0f)
		{
			x *= g_frame_storage.projection[0];
			y *= g_frame_storage.projection[0];
			z *= g_frame_storage.projection[0];
		}
		real vx = g_frame_storage.projection[7] * z + g_frame_storage.projection[4] * y + g_frame_storage.projection[1] * x + g_frame_storage.projection[10];
		real vy = g_frame_storage.projection[8] * z + g_frame_storage.projection[5] * y + g_frame_storage.projection[2] * x + g_frame_storage.projection[11];
		real vz = g_frame_storage.projection[9] * z + g_frame_storage.projection[6] * y + g_frame_storage.projection[3] * x + g_frame_storage.projection[12];
		real py = FRAME_PROJECTION_ENTRY(2, 1) * vz + FRAME_PROJECTION_ENTRY(1, 1) * vy + FRAME_PROJECTION_ENTRY(0, 1) * vx + FRAME_PROJECTION_ENTRY(3, 1);
		real pz = FRAME_PROJECTION_ENTRY(2, 2) * vz + FRAME_PROJECTION_ENTRY(1, 2) * vy + FRAME_PROJECTION_ENTRY(0, 2) * vx + FRAME_PROJECTION_ENTRY(3, 2);
		real pw = (real)(FRAME_PROJECTION_ENTRY(1, 3) * vy + FRAME_PROJECTION_ENTRY(2, 3) * vz) + FRAME_PROJECTION_ENTRY(0, 3) * vx + FRAME_PROJECTION_ENTRY(3, 3);
		real rx = FRAME_PROJECTION_ENTRY(0, 0) * radius;
		real ry = FRAME_PROJECTION_ENTRY(1, 1) * radius;
		if (pz > 0.0f)
		{
			real px = FRAME_PROJECTION_ENTRY(2, 0) * vz + FRAME_PROJECTION_ENTRY(1, 0) * vy + FRAME_PROJECTION_ENTRY(0, 0) * vx + FRAME_PROJECTION_ENTRY(3, 0);
			real inverse = 1.0f / pw;
			screen[0] = ((px * inverse + 1.0f) * width + (short)g_frame_storage.left * 2.0f - 1.0f) * 0.5f;
			screen[1] = ((1.0f - py * inverse) * height + (short)g_frame_storage.top * 2.0f - 1.0f) * 0.5f;
			real depth = pz * inverse;
			screen[2] = (depth < 1.0f ? depth : 1.0f) * k_maximum_depth;
			screen[3] = pw / g_frame_storage.camera.far_distance * k_maximum_depth;
			extent[0] = width * inverse * rx * 0.5f;
			extent[1] = height * inverse * ry * 0.5f;
			result = true;
		}
	}
	return result;
}

#include "object_markers.h"
#include "render_mode_pass.h"

/* Gives the vector of length 1 that points along a heading and an elevation, both in radians. */
PRIVATE __forceinline void direction_from_angle_pair(s_angle_pair const *angles, vector3f *direction)
{
	real cosine = (real)cos(angles->elevation);
	direction->i = (real)cos(angles->heading) * cosine;
	direction->j = (real)sin(angles->heading) * cosine;
	direction->k = (real)sin(angles->elevation);
}

enum { k_sky_flare_limit = 64 };
#define k_sky_flare_distance 1023.875f  /* world units */

// Requests flares from the first k_sky_flare_limit sky lights at a fixed camera distance.
// Lights without a flare count toward the limit. Flat fog dims the flares and at full strength leaves them out.
// Resets the shader state before each request.
// @retail 0x3eec0
void sky_queue_light_flares()
{
	if (g_render_view_storage.view_context.sky_has_render_model && g_render_view_storage.view_context.sky_index != NONE && SKY_NODE_MATRICES.valid)
	{
		s_loaded_scenario *scenario = g_scenario;
		long index = NONE;
		if ((short)g_render_view_storage.view_context.sky_index >= 0 && (short)g_render_view_storage.view_context.sky_index < scenario->sky_count)
			index = scenario->skies[(short)g_render_view_storage.view_context.sky_index].tag_index;
		s_sky_tag *definition = NULL;
		if (index != NONE)
			definition = (s_sky_tag *)g_tag_instances[index & k_tag_index_mask].bytes;
		for (long i = 0; i < definition->light_count; ++i)
		{
			s_sky_light *entry = definition->lights + i;
			if (i >= k_sky_flare_limit)
				break;
			if (entry->lens_flare_index == NONE)
				continue;
			// The direction of the light, turned with the sky
			vector3f local;
			direction_from_angle_pair(&entry->angles, &local);
			s_angle_pair facing;
			facing.heading = definition->heading;
			facing.elevation = 0.0f;
			vector3f forward;
			direction_from_angle_pair(&facing, &forward);
			matrix3x3 axes;
			axes.forward = forward;
			axes.left.i = forward.k * g_real_math_up3d->j - forward.j * g_real_math_up3d->k;
			axes.left.j = forward.i * g_real_math_up3d->k - forward.k * g_real_math_up3d->i;
			axes.left.k = forward.j * g_real_math_up3d->i - forward.i * g_real_math_up3d->j;
			axes.up = *g_real_math_up3d;
			vector3f_rotate_into_axes(&axes, &local, &local);
			if (1.0f > g_render_view_storage.view_context.flat_amount)
			{
				g_render_shader_state_dirty = true;
				shader_state_reset((s_shader_pass_state *)g_shader_input_state.data);
				// The flare faces the camera from a point along the rotated direction.
				s_object_marker marker;
				marker.matrix.position.x = local.i * k_sky_flare_distance + g_render_view_storage.camera.position.x;
				marker.matrix.position.y = local.j * k_sky_flare_distance + g_render_view_storage.camera.position.y;
				marker.matrix.position.z = local.k * k_sky_flare_distance + g_render_view_storage.camera.position.z;
				marker.matrix.forward.i = 0.0f - local.i;
				marker.matrix.forward.j = 0.0f - local.j;
				marker.matrix.forward.k = 0.0f - local.k;
				vector3f_get_any_perpendicular(&marker.matrix.forward, &marker.matrix.up);
				vector3f_normalize_get_length(&marker.matrix.up);
				lens_flare_queue_for_view(entry->lens_flare_index, false, _visibility_slot_sky_flare, 0, i,
					&marker.matrix.position, &marker.matrix.forward, &g_color_argb_white->rgb,
					1.0f - g_render_view_storage.view_context.flat_amount, 1.0f, 1.0f);
			}
		}
	}
}

#define k_placement_leaf_radius_tolerance 0.0001f
real g_placement_octree_leaf_radius;
// A placement handle selects one of the visible cells by its low byte.
CHECK_SIZE(s_placement_visible_cell, 0x10);
CHECK_OFFSET(s_placement_visible_cell, center, 4);
CHECK_LAYOUT(k_placement_visible_cell_limit == (1 << 8));

s_placement_visible_cell g_placement_visible_cells[k_placement_visible_cell_limit];

/* The placement tree, s_placement_table_view, as a class whose method walks down its nodes.
   Each branch of this octree divides a cube into eight smaller cubes. */
class c_placement_octree
{
public:
	void octree_gather_visible_leaves(short index, plane3f const *planes, box3f const *bounds, point3f const *center, real half_edge) const;
};
real g_placement_octree_search_radius;
// The two radii are set when the program starts, as in the original.
static bool const initialize_octree_radii =
	(g_placement_octree_leaf_radius = g_placement_default_leaf_radius, g_placement_octree_search_radius = g_placement_default_search_radius, true);

// Collects up to k_placement_visible_cell_limit nearby octree leaves that may contain visible placed models and shapes.
// @retail 0x3f830
void __stdcall placement_octree_find_visible(s_placement_table_view const *tree, point3f const *center)
{
	s_visible_cluster_collection *context = g_visibility_camera_query.found_clusters;
	// Intersect the view bounds with the search cube around the camera.
	box3f original = CAMERA_QUERY_FIELD(box3f, context, volume.bounds);
	box3f bounds = original;
	real radius = g_placement_octree_search_radius;
	real lower = center->x - radius;
	if (lower > original.x0)
		bounds.x0 = lower;
	real upper = center->x + radius;
	if (original.x1 > upper)
		bounds.x1 = upper;
	lower = center->y - radius;
	if (lower > original.y0)
		bounds.y0 = lower;
	upper = radius + center->y;
	if (original.y1 > upper)
		bounds.y1 = upper;
	lower = center->z - radius;
	if (lower > original.z0)
		bounds.z0 = lower;
	upper = center->z + radius;
	if (original.z1 > upper)
		bounds.z1 = upper;
	g_placement_visible_node_count = 0;
	if (tree->node_count > 0)
	{
		// Compute the full width of the tree, then halve it for the root cube's half edge.
		real tree_width = (real)tree->cell_span * k_placement_cell_width;
		// The width passes through its 32-bit representation as in the original.
		dword scaled_bits = *(dword const *)&tree_width;
		real tree_half_edge = *(real const *)&scaled_bits * 0.5f;
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(0, context->cameras[0].volume.planes, &bounds,
			&tree->center, tree_half_edge);
	}
}

// Adds leaves under index to g_placement_visible_cells while space remains. Each leaf must overlap the search
// bounds and its bounding sphere must pass the view plane tests.
// A cube is a leaf if its half edge matches g_placement_octree_leaf_radius within k_placement_leaf_radius_tolerance.
// @retail 0x3f970
void c_placement_octree::octree_gather_visible_leaves(short index, plane3f const *planes, box3f const *bounds, point3f const *center, real half_edge) const
{
	byte const *tree = (byte const *)this;
	if (index == NONE)
		return;
	short const *children = TABLE_ENTRY(s_placement_node const, ((s_placement_table_view const *)tree)->nodes, index)->children;
	if (bounds->x0 > center->x + half_edge || center->x - half_edge > bounds->x1 ||
		bounds->y0 > center->y + half_edge || center->y - half_edge > bounds->y1 ||
		bounds->z0 > center->z + half_edge || center->z - half_edge > bounds->z1) return;
	real delta = half_edge - g_placement_octree_leaf_radius;
	if (k_placement_leaf_radius_tolerance > delta && delta > -k_placement_leaf_radius_tolerance)
	{
		if (cube_is_outside_planes(planes, center, half_edge))
			return;
		long count = g_placement_visible_node_count;
		if (count < k_placement_visible_cell_limit)
		{
			g_placement_visible_cells[count].node = index;
			g_placement_visible_cells[count].center = *center;
			g_placement_visible_node_count = count + 1;
		}
		return;
	}
	real child_half_edge = half_edge * 0.5f;
	// Each of the eight child cells has a center of its own to match the original's code.
	{
		point3f child = { center->x - child_half_edge, center->y - child_half_edge, center->z - child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[0], planes, bounds, &child, child_half_edge);
	}
	{
		point3f child = { center->x - child_half_edge, center->y - child_half_edge, center->z + child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[1], planes, bounds, &child, child_half_edge);
	}
	{
		point3f child = { center->x - child_half_edge, center->y + child_half_edge, center->z - child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[2], planes, bounds, &child, child_half_edge);
	}
	{
		point3f child = { center->x - child_half_edge, center->y + child_half_edge, center->z + child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[3], planes, bounds, &child, child_half_edge);
	}
	{
		point3f child = { center->x + child_half_edge, center->y - child_half_edge, center->z - child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[4], planes, bounds, &child, child_half_edge);
	}
	{
		point3f child = { center->x + child_half_edge, center->y - child_half_edge, center->z + child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[5], planes, bounds, &child, child_half_edge);
	}
	{
		point3f child = { center->x + child_half_edge, center->y + child_half_edge, center->z - child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[6], planes, bounds, &child, child_half_edge);
	}
	{
		point3f child = { center->x + child_half_edge, center->y + child_half_edge, center->z + child_half_edge };
		((c_placement_octree const *)tree)->octree_gather_visible_leaves(children[7], planes, bounds, &child, child_half_edge);
	}
}

/* Returns a random fraction from 0 to 1. The double return type matches the original's code. */
PRIVATE __forceinline double random_unit_fraction(s_random_globals *random)
{
	return (real)random_next(&random->local_seed) * (1.0f / k_maximum_random_word);
}

/* A particle's wind divisor divides the force of the wind on it. Defaults replace a range with both ends below this. */
#define k_weather_wind_divisor_threshold 0.0001f

// Initializes the first particle block if present and always returns true.
// Randomizes each particle's position, size, direction, jitter and response to wind.
// Without a block, initialized stays false.
// The renderer sets unknown88 to 1 even without a block. The game never reads it.
// state is cast at each use: with a typed local the original compiler makes other code.
// @retail 0x39a80
bool weather_particles_initialize(byte *state)
{
	((s_weather_particle_volume *)state)->elapsed = 0.0f;
	((s_weather_particle_volume *)state)->initialized = false;
	if (((s_weather_particle_volume *)state)->block_count > 0)
	{
		s_weather_particle_block *group = ((s_weather_particle_volume *)state)->blocks;
		for (long i = 0; i < group->count; ++i)
		{
			s_weather_particle_vertex *entry = TABLE_ENTRY(s_weather_particle_vertex, group->vertices, i);
			s_weather_particle_motion *motion = TABLE_ENTRY(s_weather_particle_motion, group->particles, i);
			entry->color = NONE;  // opaque white
			// Use defaults for reversed wind bounds or two low bounds.
			if ((k_weather_wind_divisor_threshold > ((s_weather_particle_volume *)state)->minimum_wind_divisor &&
				k_weather_wind_divisor_threshold > ((s_weather_particle_volume *)state)->maximum_wind_divisor) ||
				((s_weather_particle_volume *)state)->minimum_wind_divisor > ((s_weather_particle_volume *)state)->maximum_wind_divisor)
			{
				((s_weather_particle_volume *)state)->minimum_wind_divisor = k_weather_default_minimum_wind_divisor;
				((s_weather_particle_volume *)state)->maximum_wind_divisor = k_weather_default_maximum_wind_divisor;
			}
			motion->wind_divisor = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__,
				((s_weather_particle_volume *)state)->minimum_wind_divisor, ((s_weather_particle_volume *)state)->maximum_wind_divisor);
			// Each axis contributes independently to the particle's starting direction.
			motion->velocity.i = (real)(random_unit_fraction(g_random_seeds) *
				((s_weather_particle_volume *)state)->initial_velocity.i);
			motion->velocity.j = (real)(random_unit_fraction(g_random_seeds) *
				((s_weather_particle_volume *)state)->initial_velocity.j);
			motion->velocity.k = (real)(random_unit_fraction(g_random_seeds) *
				((s_weather_particle_volume *)state)->initial_velocity.k);
			real length = (real)sqrt(length_sq3f(&motion->velocity));
			if (!(fabs(length) < k_real_math_minimum_length))
				for (long component = 0; component < 3; ++component)
					motion->velocity.n[component] *= 1.0f / length;
			entry->size = (real)(random_unit_fraction(g_random_seeds) *
				(((s_weather_particle_volume *)state)->maximum_size - ((s_weather_particle_volume *)state)->minimum_size) +
				((s_weather_particle_volume *)state)->minimum_size);
			motion->age = 0.0f;
			// At spawn each dimension measures from the center to one face.
			if (k_real_math_minimum_length > ((s_weather_particle_volume *)state)->extent.width)
				((s_weather_particle_volume *)state)->extent.width = 1.0f;
			if (k_real_math_minimum_length > ((s_weather_particle_volume *)state)->extent.height)
				((s_weather_particle_volume *)state)->extent.height = 1.0f;
			if (k_real_math_minimum_length > ((s_weather_particle_volume *)state)->extent.depth)
				((s_weather_particle_volume *)state)->extent.depth = 1.0f;
			real sample = (real)random_unit_fraction(g_random_seeds);
			entry->position.x = (sample + sample - 1.0f) * ((s_weather_particle_volume *)state)->extent.depth;
			sample = (real)random_unit_fraction(g_random_seeds);
			entry->position.y = (sample + sample - 1.0f) * ((s_weather_particle_volume *)state)->extent.width;
			sample = (real)random_unit_fraction(g_random_seeds);
			entry->position.z = (sample + sample - 1.0f) * ((s_weather_particle_volume *)state)->extent.height;
			motion->jitter_x = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, -1.0f, 1.0f);
			motion->jitter_y = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, -1.0f, 1.0f);
			motion->jitter_z = random_real_between(&g_random_seeds->local_seed, __FILE__, __LINE__, -1.0f, 1.0f);
		}
		((s_weather_particle_volume *)state)->initialized = true;
	}
	((s_weather_particle_volume *)state)->unknown88 = 1.0f;
	return true;
}

#define k_approach_maximum_length 10.0f
#define k_approach_parallel_dot 0.9999f

// Turns current toward target and adjusts its length. Divides each vector by its length clamped to
// [0.0001, 10]. The turn is step times the arccosine of the resulting dot product.
// Moves the clamped current length toward the clamped target length by at most step, then multiplies
// the turned vector by that length. Above 10 the angle can differ from the true angle, and the actual
// length can change by more than step. If either length is at most 0.0001 or the dot product has
// magnitude 0.9999 or more, each component changes by at most step instead.
// @retail 0x3e5a0
void vector3d_approach_direction_and_length(vector3f *current, vector3f const *target, real step)
{
	real current_length = PIN(magnitude3d(current), k_real_math_minimum_length, k_approach_maximum_length);
	real target_length = PIN(magnitude3d(target), k_real_math_minimum_length, k_approach_maximum_length);
	vector3f first, second;
	vector3f_scale(current, 1.0f / current_length, &first);
	vector3f_scale(target, 1.0f / target_length, &second);
	real dot = dot3f(&second, &first);
	if (fabs(dot) < k_approach_parallel_dot && current_length > k_real_math_minimum_length &&
		target_length > k_real_math_minimum_length)
	{
		real angle = (real)acos(dot) * step;
		vector3f axis;
		cross3f(&first, &second, &axis);
		vector3f_normalize_get_length(&axis);
		vector3d_rotate_about_axis(&first, &axis, (real)sin(angle), (real)cos(angle));
		sound_apply_limited_delta(&current_length, target_length - current_length, step);
		vector3f_scale(&first, current_length, current);
	}
	else
	{
		sound_apply_limited_delta(&current->i, target->i - current->i, step);
		// The separate delta_j and delta_k values match the original's code.
		real delta_j = target->j - current->j;
		sound_apply_limited_delta(&current->j, delta_j, step);
		real delta_k = target->k - current->k;
		sound_apply_limited_delta(&current->k, delta_k, step);
	}
}

enum { k_fade_list_limit = 32 };

/* A view's lights or shadow casters, including those at full or zero strength. */
struct s_fade_list
{
	s_fade_list_entry entries[k_fade_list_limit];
	long count;
};

void fade_list_update_entries(s_fade_list *state, s_fade_list_input const *inputs, long count);
long __stdcall fade_list_rank_and_fade(s_fade_list *state, s_fade_list_input *output, long limit, real step);
s_fade_list g_light_view_fade_table[k_local_player_limit];

enum
{
	k_visible_light_limit = 128,
	k_full_strength_light_count = 3,  /* Outside cutscenes, extra lights fade out unless exempt. */
	k_full_strength_shadow_count = 4,
};

// The least depth caps the apparent size used to rank nearby lights and shadow casters.
// Each fade update adds or subtracts one step from strength_delta, then adds the delta to strength.
// Ranking can also reset the delta to zero or set it to negative step for a duplicate.
// With depth of field a view ranks twice per frame.
#define k_rank_minimum_depth 0.1f
#define k_light_fade_step 0.01f
#define k_shadow_fade_step 0.005f

// Updates the view's fade list with visible lights, ranks them and writes their current strengths to output.
// Lights seen earlier this frame stay on the list. Cutscenes skip ranking and fading.
// Returns at most k_fade_list_limit lights but needs output space for k_visible_light_limit candidates.
// @retail 0x31910
long __stdcall light_gather_visible(s_fade_list_input *output)
{
	long count = 0;
	long view = g_render_view_storage.view_context.view_index < 0 ? 0 : g_render_view_storage.view_context.view_index > k_local_player_limit - 1 ? k_local_player_limit - 1 : g_render_view_storage.view_context.view_index;
	c_visible_item_list *list = g_visibility_camera_query.lists[_visibility_list_lights];
	long total = list->count;
	for (long i = 0; i < total; ++i)
	{
		long index = list->item_indices[(short)i];
		byte shape[sizeof(s_light_shape)];
		if (index != NONE && light_should_draw(index, (s_light_shape *)shape) && count < k_visible_light_limit)
		{
			s_light_datum *entry = (s_light_datum *)(g_lights->data + (index & k_record_pool_index_mask) * sizeof(s_light_datum));
			s_light_projection_definition *definition = (s_light_projection_definition *)g_tag_instances[entry->tag_index & k_tag_index_mask].bytes;
			// This second lookup of entry preserves the original code.
			long owner_index = ((s_light_datum *)(g_lights->data + (index & k_record_pool_index_mask) * sizeof(s_light_datum)))->owner_index;
			long root_index = object_get_root(owner_index);
			point3f position = entry->centre;
			real radius = entry->radius;
			s_fade_list_input *result = &output[count];
			result->source_index = index;
			result->object_index = root_index;
			result->strength_bits = entry->distance_fade_bits;
			// The size on the screen, from the depth in the view
			real depth = g_render_view_storage.projection.camera.world_y_axis.k * position.y + g_render_view_storage.projection.camera.world_x_axis.k * position.x + g_render_view_storage.projection.camera.world_z_axis.k * position.z + g_render_view_storage.projection.camera.world_origin.z;
			if (!(depth >= 0.0f))
				depth = 0.0f - depth;
			if (!(depth > k_rank_minimum_depth))
				depth = k_rank_minimum_depth;
			real screen_size = (g_render_view_storage.projection.scale.y / depth) * radius * 2.0f;
			result->screen_size = screen_size;
			long is_on_weapon = owner_index != NONE && ((s_object_header_datum *)g_object_headers->data)[owner_index & k_object_pool_index_mask].type == _object_kind_weapon;
			result->weapon_attachment = (byte)is_on_weapon;
			result->first_person = object_is_in_first_person_view(root_index);
			result->priority = (byte)((definition->flags >> _light_in_first_person_bit) & 1);
			result->exempt_from_fade = (byte)((definition->flags >> _light_is_kept_from_fading_bit) & 1);
			++count;
		}
	}
	fade_list_update_entries(&g_light_view_fade_table[view], output, count);
	return fade_list_rank_and_fade(&g_light_view_fade_table[view], output, k_full_strength_light_count, k_light_fade_step);
}

// Updates the fade list by source index, keeping strength and delta for matches.
// Drops entries unseen this frame and adds new ones at input strength while there is room.
// The 32-bit mask can miss a new entry with more than 32 inputs.
// @retail 0x4a7c0
void fade_list_update_entries(s_fade_list *state, s_fade_list_input const *inputs, long count)
{
	dword used = 0;
	s_fade_list_entry *entry = state->entries;
	for (long i = 0; i < state->count; ++i, ++entry)
	{
		for (long j = 0; j < count; ++j)
		{
			if (entry->input.source_index == inputs[j].source_index)
			{
				entry->input = inputs[j];
				entry->last_seen = g_render_frame_number;
				used |= 1 << j;
				break;
			}
		}
	}
	for (long k = 0; k < state->count; ++k)
	{
		if (state->count > 0 && state->entries[k].last_seen != g_render_frame_number)
		{
			state->entries[k] = state->entries[state->count - 1];
			--state->count;
			--k;
		}
	}
	for (long n = 0; n < count; ++n)
	{
		if (state->count < k_fade_list_limit && !(used & (1 << n)))
		{
			state->entries[state->count].input = inputs[n];
			state->entries[state->count].last_seen = g_render_frame_number;
			state->entries[state->count].created = g_render_frame_number;
			state->entries[state->count].current_strength = state->entries[state->count].input.strength;
			state->entries[state->count].strength_delta = 0.0f;
			++state->count;
			used |= 1 << n;
		}
	}
}

/* Exchanges two entries of a fade list. */
static void fade_list_swap_entries(s_fade_list_entry *a, s_fade_list_entry *b)
{
	s_fade_list_entry temporary = *a;
	*a = *b;
	*b = temporary;
}

// Ranks and fades the view's entries, copies them to output and returns their count.
// Cutscenes only copy. Each priority first-person entry before the last slot swaps with slot zero
// and reserves another place, which need not hold a priority entry. Without one, the first
// available first-person entry leads. The remaining candidates rank by decreasing screen size.
// The first limit entries fade up toward input strength. The rest fade out unless exempt.
// A rank change can leave a fade moving the old way until its delta changes sign.
// A lower input strength alone need not lower the current strength.
// The repeated tests stand to match the original's code.
// @retail 0x4ac30
long __stdcall fade_list_rank_and_fade(s_fade_list *state, s_fade_list_input *output, long limit, real step)
{
	if (state->count > 0 && !cutscene_is_playing())
	{
		long first = 0;
		long last = state->count - 1;
		long requested = limit;
		if (limit > state->count)
			limit = state->count;
		bool found = false;
		long i;
		// Each first person light that has priority before the last slot swaps with slot zero
		// and reserves another slot. If none qualify, promote one first person entry.
		for (i = 0; last >= i; ++i)
		{
			s_fade_list_entry *entry = &state->entries[i];
			bool promote = false;
			if (last > i && entry->input.first_person)
				promote = entry->input.has_priority;
			if (promote)
			{
				fade_list_swap_entries(entry, state->entries);
				++first;
				found = true;
			}
		}
		if (!found)
		{
			for (i = first; i <= last; ++i)
			{
				if (state->entries[i].input.first_person)
				{
					fade_list_swap_entries(&state->entries[i], &state->entries[first]);
					++first;
					break;
				}
			}
		}
		// If over budget, move new weapon lights outside the reserved slots to the back at zero strength, even if
		// exempt.
		if (state->count > requested)
		{
			for (i = first; last >= i; ++i)
			{
				s_fade_list_entry *entry = &state->entries[i];
				if (last >= i && entry->input.weapon_attachment && entry->created == g_render_frame_number)
				{
					entry->current_strength = 0.0f;
					fade_list_swap_entries(entry, &state->entries[last--]);
					--i;
				}
			}
		}
		// Move nonexempt adjacent object duplicates to the back. Skip each entry swapped in.
		fade_list_sort_range(first, state->entries, _fade_list_by_object, last);
		for (i = first; i <= last; ++i)
		{
			s_fade_list_entry *entry = &state->entries[i];
			if (i > 0 && entry->input.object_index != NONE && entry->input.object_index == state->entries[i - 1].input.object_index && !entry->input.exempt_from_fade)
			{
				entry->current_strength = 0.0f;
				entry->strength_delta = 0.0f - step;
				fade_list_swap_entries(entry, &state->entries[last--]);
			}
		}
		fade_list_sort_range(first, state->entries, _fade_list_by_screen_size, last);
		if (state->count > 0 && requested < state->count)
		{
			for (i = state->count - 1; i >= limit; --i)
			{
				s_fade_list_entry *entry = &state->entries[i];
				if (!state->entries[i].input.exempt_from_fade && state->entries[i].current_strength > 0.0f)
				{
					state->entries[i].strength_delta -= step;
					entry->current_strength = state->entries[i].strength_delta + state->entries[i].current_strength;
					state->entries[i].current_strength = PIN(state->entries[i].current_strength, 0.0f, state->entries[i].input.strength);
				}
				else
					state->entries[i].strength_delta = 0.0f;
			}
		}
		for (i = 0; i < limit; ++i)
		{
			s_fade_list_entry *entry = &state->entries[i];
			if (state->entries[i].input.strength > state->entries[i].current_strength)
			{
				state->entries[i].strength_delta += step;
				entry->current_strength += entry->strength_delta;
				state->entries[i].current_strength = PIN(state->entries[i].current_strength, 0.0f, state->entries[i].input.strength);
			}
			else
				state->entries[i].strength_delta = 0.0f;
		}
	}
	for (long i = 0; i < state->count; ++i)
	{
		output[i] = state->entries[i].input;
		output[i].strength = state->entries[i].current_strength;
	}
	return state->count;
}

CHECK_OFFSET(s_weather_definition, wind.jitter_step, 0xa8);

/* Takes a point through a matrix's scale, axes and position, as transform4x3f_apply_point does. */
static inline void transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = matrix->forward.i * x + matrix->left.i * y + matrix->up.i * z + matrix->position.x;
	out->y = matrix->forward.j * x + matrix->left.j * y + matrix->up.j * z + matrix->position.y;
	out->z = matrix->forward.k * x + matrix->left.k * y + matrix->up.k * z + matrix->position.z;
}

/* A fog layer's inertia divides the wind only above this. */
#define k_weather_least_inertia 0.0001f

/* Moves the value randomly by up to step in either direction and clamps it to [-1, 1]. */
static inline void jitter_value(real *value, real step)
{
	*value = real_random_step_clamped(*value, step, -1.0f, 1.0f);
}

// Moves three fog layers with the camera and wind and always returns true.
// Cycling layers wrap as the camera moves forward or backward and fade at both ends of the depth range.
// Views share velocities but keep separate offsets.
// @retail 0x37260
bool __stdcall weather_fog_layers_update(byte *state, real step, byte const *definition_data)
{
	s_weather_layers *layers = (s_weather_layers *)state;
	s_weather_definition const *definition = (s_weather_definition const *)definition_data;
	long view_index = g_frame_storage.index;
	layers->views[view_index].motion.weather_fade = g_weather_fade_current;
	bool cycle = layers->flags.cycle;
	bool reset_depth_fractions = layers->flags.reset_depth_fractions;
	bool scale_by_view_radius = layers->flags.scale_by_view_radius;
	point3f previous = layers->views[view_index].motion.camera;
	layers->views[view_index].motion.camera = g_frame_storage.camera.position;
	vector3f moved;
	moved.i = layers->views[view_index].motion.camera.x - previous.x;
	moved.j = layers->views[view_index].motion.camera.y - previous.y;
	moved.k = layers->views[view_index].motion.camera.z - previous.z;
	real travel = g_frame_storage.camera.forward.i * moved.i + g_frame_storage.camera.forward.j * moved.j + g_frame_storage.camera.forward.k * moved.k;
	real range = layers->farthest - layers->nearest;
	if (reset_depth_fractions)
	{
		layers->initial_depth_fractions[0] = 0.25f;
		layers->initial_depth_fractions[1] = 0.5f;
		layers->initial_depth_fractions[2] = 0.75f;
	}
	if (cycle)
	{
		real phase = travel / range + layers->views[view_index].motion.phase;
		phase -= (real)(long)phase;
		layers->views[view_index].motion.phase = phase;
		if (phase < 0.0f)
			layers->views[view_index].motion.phase = phase + 1.0f;
	}
	for (long i = 0; i < k_weather_layer_count; ++i)
	{
		// The depth of the layer and how strong it is there
		real distance;
		if (cycle)
		{
			if (layers->views[view_index].motion.phase > layers->initial_depth_fractions[i])
				layers->views[view_index].motion.depths[i] =
					layers->initial_depth_fractions[i] + 1.0f - layers->views[view_index].motion.phase;
			else
				layers->views[view_index].motion.depths[i] =
					layers->initial_depth_fractions[i] - layers->views[view_index].motion.phase;
			distance = layers->views[view_index].motion.depths[i] * range + layers->nearest;
			real centered = layers->views[view_index].motion.depths[i] * 2.0f - 1.0f;
			real fade = 1.0f - centered * centered;
			layers->views[view_index].motion.fades[i] = fade * layers->strengths[i];
		}
		else
		{
			layers->views[view_index].motion.depths[i] = layers->initial_depth_fractions[i];
			distance = layers->views[view_index].motion.depths[i] * range + layers->nearest;
			layers->views[view_index].motion.fades[i] = layers->strengths[i];
		}
		// Its place in the world, in the middle of the view
		real half_angle = g_frame_storage.camera.angle * 0.5f;
		real radius = (real)(tan(half_angle) * distance);
		point3f *position = &layers->views[view_index].positions[i];
		point3f old = *position;
		vector3f *jitter = &layers->views[view_index].motion.jitter[i];
		point3f center;
		real_point3d_set(&center, 0.0f, 0.0f, 0.0f - distance);
		transform_point(&g_frame_storage.camera_to_world, &center, position);
		// Wind, jitter and gravity move the offsets. The center stays on the view axis.
		real jitter_step = definition->wind.jitter_step;
		jitter_value(&jitter->k, jitter_step);
		jitter_value(&jitter->i, jitter_step);
		jitter_value(&jitter->j, jitter_step);
		vector3f const *jitter_force = &definition->wind.jitter_force;
		vector3f change;
		change.i = jitter_force->i * jitter->i + definition->wind.velocity.i;
		change.j = jitter_force->j * jitter->j + definition->wind.velocity.j;
		change.k = jitter_force->k * jitter->k + definition->wind.velocity.k - definition->wind.gravity;
		if (layers->inertias[i] > k_weather_least_inertia)
			vector3f_scale(&change, 1.0f / layers->inertias[i], &change);
		vector3f *velocity = &layers->velocities[i];
		vector3f_add(velocity, &change, velocity);
		if (magnitude3d(&layers->velocities[i]) > layers->views[view_index].motion.maximum_speeds[i])
		{
			normalize3d(&layers->velocities[i]);
			vector3f_scale(&layers->velocities[i], layers->views[view_index].motion.maximum_speeds[i], &layers->velocities[i]);
		}
		if (scale_by_view_radius)
			layers->views[view_index].motion.texture_scales[i] = layers->texture_scales[i] * radius;
		else
			layers->views[view_index].motion.texture_scales[i] = layers->texture_scales[i];
		// Offset by the new center minus the advanced old center in view space, with y reversed.
		point3f advanced;
		point_offset_along_vector(&old, &layers->velocities[i], step, &advanced);
		point3f from, to;
		transform_point(&g_frame_storage.world_to_camera, &advanced, &from);
		transform_point(&g_frame_storage.world_to_camera, position, &to);
		from.y = 0.0f - from.y;
		to.y = 0.0f - to.y;
		layers->views[view_index].motion.offsets[i].x += to.x - from.x;
		layers->views[view_index].motion.offsets[i].y += to.y - from.y;
	}
	return true;
}

/* Reads the two sides of an s_structure_portal by index.
   clusters[0] is back_cluster_index and clusters[1] is front_cluster_index. The same plane_index follows both.
   Testing the named fields separately changes the generated code. */
struct s_weather_portal
{
	short clusters[2];
	long plane_index;
	byte center_to_vertices[0x1c];  /* the rest of s_structure_portal, which the weather does not read */
};
CHECK_SIZE(s_weather_portal, sizeof(s_structure_portal));
CHECK_OFFSET(s_weather_portal, clusters, offsetof(s_structure_portal, back_cluster_index));
CHECK_OFFSET(s_structure_portal, front_cluster_index, offsetof(s_weather_portal, clusters) + sizeof(short));
CHECK_OFFSET(s_weather_portal, plane_index, offsetof(s_structure_portal, plane_index));

real g_weather_update_time;

// Resets weather in the loaded section's palette and sets it to full strength.
// @retail 0x36ab0
void weather_initialize(void)
{
	s_structure_bsp_tag *map = g_loaded_level_section;
	long i = 0;
	if (map->weather_count > 0)
	{
		do
		{
			s_weather_palette_entry *entry = TABLE_ENTRY(s_weather_palette_entry, map->weathers, i);
			// The volatile read keeps the tag lookup in the loop as in the original.
			long index = *(long const volatile *)&entry->weather_tag_index;
			if (index != NONE)
				weather_definition_initialize(
					&((s_weather_definition *)g_tag_instances[index & k_tag_index_mask].bytes)->groups);
			++i;
		} while (i < map->weather_count);
	}
	g_weather_fade_current = 1.0f;
	g_weather_fade_target = 1.0f;
	g_weather_stopped = _weather_running;
	g_weather_fade_mode = _weather_fade_none;
	g_weather_fade_rate = 0.0f;
	g_weather_update_time = 0.0f;
}

byte g_attached_flares_over_maximum;

/* An s_attachment_definition whose tint_index is read as a signed number. group is an e_tag_code. */
struct s_attached_render_entry
{
	dword group;
	long tag_index;
	long marker_name;
	short tint_index;
	byte unknown_word_and_function_names[10];  /* the first function also scales flares and beams */
};
CHECK_SIZE(s_attached_render_entry, sizeof(s_attachment_definition));

void __stdcall object_submit_attachments(short group, long object_index);

// Submits widgets for this object, its following siblings and their descendants, and attached effects for the view
// queue. group is a _render_queue_* and item_flags the k_visible_item_*_flag bits of the visible object.
// @retail 0x41c20
void __stdcall object_submit_attachments_recursive(short group, long object_index, long item_flags)
{
	while (true)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		object_widgets_submit_for_draw(object_index, group, (dword)item_flags);
		object_submit_attachments(group, object_index);
		long next = object->first_child_index;
		if (next != NONE)
			object_submit_attachments_recursive(group, next, item_flags);
		long sibling = object->next_sibling_index;
		if (sibling == NONE)
			return;
		object_index = sibling;
	}
}

// Submits widgets for the listed objects, their following siblings and descendants, and attached effects for the view queue.
// @retail 0x41c80
void visible_objects_submit_attachments(short group, s_visibility_object_lists const *lists)
{
	c_visible_item_list const *objects = lists->objects;
	long i = 0;
	if (objects->count > 0)
	{
		do
		{
			object_submit_attachments_recursive(group, objects->item_indices[(short)i], objects->item_flags[(short)i]);
			objects = lists->objects;
			++i;
		} while (i < objects->count);
	}
}

enum
{
	k_attachment_marker_limit = 65,
	k_attached_flare_limit = 64,
};

// Queues flares, sprite beams and liquids at attachment markers only for _render_queue_view.
// Only unnamed attachments fall back to the first node if no marker is found.
// Flares count toward the limit even if they fail the visibility checks.
// @retail 0x41980
void __stdcall object_submit_attachments(short group, long object_index)
{
	s_object_marker markers[k_attachment_marker_limit];
	color3f color;

	if (group == _render_queue_view)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		long flare_attempt_count = 0;
		for (long i = 0; i < definition->attachments.count; ++i)
		{
			s_attached_render_entry *entry = ((s_attached_render_entry *)definition->attachments.address) + i;
			if ((entry->group == _tag_code_lens_flare || entry->group == _tag_code_sprite_beam || entry->group == _tag_code_liquid) && entry->tag_index != NONE)
			{
				// Each matching marker gets the full flare or beam strength.
				long marker_name = entry->marker_name;
				long count = object_find_markers(object_index, marker_name, markers, k_attachment_marker_limit, false);
				real amount = object_attachment_get_scale(object_index, i);
				// The white point and the tint output use x, y and z for red, green and blue.
				color = *(color3f const *)g_color_rgb_white;
				if (entry->tint_index)
					object_get_tint_color(object_index, entry->tint_index, (point3f *)&color);
				for (long j = 0; j < count; ++j)
				{
					if (entry->group == _tag_code_lens_flare)
					{
						// All flare attachments on this object share one limit.
						if (flare_attempt_count < k_attached_flare_limit)
						{
							s_lens_flare_definition *flare = (s_lens_flare_definition *)g_tag_instances[entry->tag_index & k_tag_index_mask].bytes;
							real scale = 1.0f;
							if (flare->flags_low & k_lens_flare_stores_scale_flag)
								scale = markers[j].matrix.scale;
							lens_flare_queue_for_view(entry->tag_index, object_is_in_first_person_view(object_index),
								_visibility_slot_object_flare, object_index & k_object_pool_index_mask, flare_attempt_count,
								&markers[j].matrix.position, &markers[j].matrix.forward, &color, 1.0f, amount, scale);
							++flare_attempt_count;
						}
						else
						{
							if (!g_attached_flares_over_maximum)
								g_attached_flares_over_maximum = true;
							break;
						}
					}
					else if (entry->group == _tag_code_sprite_beam)
					{
						// The first beam group decides whether marker scale applies. Only the low byte of its flags is read.
						s_light_beam_definition_view *beam = (s_light_beam_definition_view *)g_tag_instances[entry->tag_index & k_tag_index_mask].bytes;
						real scale = 1.0f;
						if (beam->groups.count > 0 && (*(byte *)&((s_light_beam_group *)beam->groups.address)->flags & k_light_beam_scales_with_marker_flag))
							scale = markers[j].matrix.scale;
						light_beam_queue_draw(object_index, entry->tag_index, &markers[j].matrix.position, &markers[j].matrix.forward,
							&markers[j].matrix.up, scale, amount, (vector3f *)&color);
					}
					else if (entry->group == _tag_code_liquid)
						liquid_queue_draw(false, object_index, entry->tag_index, NONE, &markers[j].matrix.position,
							NULL, &markers[j].matrix.forward, &markers[j].matrix.up, 1.0f);
				}
			}
		}
	}
}

/* Returns the distance from the camera multiplied by its field of view ratio.
   object_get_distance_fades uses this distance to calculate opacity. */
PRIVATE __forceinline real object_view_distance(point3f const *position)
{
	real x = position->x - g_render_view_storage.camera.position.x;
	real y = position->y - g_render_view_storage.camera.position.y;
	real z = position->z - g_render_view_storage.camera.position.z;
	return (real)sqrt(z * z + y * y + x * x) * g_render_view_storage.camera.scale;
}

/* These lightmap_shadow_mode values let objects cast their own shadows. Attachments can inherit the root's shadow
   opacity. */
enum
{
	_object_shadow_if_biped_or_vehicle = 0,
	_object_shadow_always = 2,
};
enum { k_object_shadow_disabled_in_third_byte = k_object_shadow_disabled >> 16 };  /* of an object's flags */

/* The strength of a biped's camouflage, read from the object each time to match the original's code */
#define OBJECT_CAMOUFLAGE(index) (((s_unit_record *)OBJECT_DATUM_AT(index))->camouflage_strength)

#define k_dead_biped_shadow_delay 2.0f  /* seconds */

// Writes shadow opacity and returns true if positive. Only creatures set out_is_round.
// A dead biped replaces positive distance opacity with a fade from 1 to 0 between two and
// three seconds after last_active_time. A biped applies camouflage before the root lookup.
// An attachment tries its root if distance or time leaves it without a shadow, or if it casts none.
// Unit camouflage then dims the object's own or inherited shadow.
// @retail 0x3d7f0
bool __stdcall object_get_shadow_opacity(long object_index, real *out_alpha, bool *out_is_round)
{
	bool result;
	s_object_header_datum *header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_object_common_datum **object_slot = &header->object;
	s_object_common_datum *object = *object_slot;
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	long kind = object->signed_object_type;
	real alpha = 0.0f;
	// The shadow mode determines which objects cast their own shadows.
	if (!(((byte *)&object->object_flags)[2] & k_object_shadow_disabled_in_third_byte))
	{
		byte object_opacity, opacity;
		switch (definition->lightmap_shadow_mode)
		{
		case _object_shadow_if_biped_or_vehicle:
			if (kind == _object_kind_biped || kind == _object_kind_vehicle)
			{
				point3f position;
				long radius_bits;
				object_center_and_radius(object_index, &position, &radius_bits);
				object_get_distance_fades(object_index, object_view_distance(&position), &object_opacity, &opacity);
				alpha = opacity * (1.0f / 255.0f);
			}
			break;
		case _object_shadow_always:
		{
			point3f position = (*object_slot)->bounds_center;
			object_get_distance_fades(object_index, object_view_distance(&position), &object_opacity, &opacity);
			alpha = opacity * (1.0f / 255.0f);
			break;
		}
		}
	}
	result = alpha > 0.0f;
	// A dead biped's shadow fades with time since its last activity.
	if (result && kind == _object_kind_biped)
	{
		if (TEST_FIELD_BIT(object->body_depleted))
		{
			real elapsed = (g_game_time_globals->game_time - object->last_active_time) * g_game_time_globals->seconds_per_tick - k_dead_biped_shadow_delay;
			alpha = 1.0f - elapsed;
			if (alpha < 0.0f)
				alpha = 0.0f;
			else if (alpha > 1.0f)
				alpha = 1.0f;
			result = alpha > 0.0f;
		}
		if (PIN(OBJECT_CAMOUFLAGE(object_index), 0.0f, 1.0f) == OBJECT_CAMOUFLAGE(object_index))
			alpha *= 1.0f - OBJECT_CAMOUFLAGE(object_index);
	}
	// An attachment can inherit the root's shadow opacity.
	if (!result && object->parent_index != NONE)
		result = object_get_shadow_opacity(object_get_root(object_index), &alpha, out_is_round);
	header = &((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	// Camouflage also dims shadows inherited from the root.
	if ((1 << header->type) & k_object_unit_mask)
	{
		bool active = false;
		real fade = 0.0f;
		// The pointers and the references to them stand to match the original's code.
		real *fade_target = &fade;
		real *const &kept_fade = fade_target;
		bool *active_out = &active;
		bool *const &kept_active = active_out;
		// This function writes camouflage_strength clamped to [0, 1] to fade, also read directly above for bipeds.
		unit_get_function_value(object_index, _unit_function_camouflage, kept_fade, kept_active);
		alpha *= 1.0f - fade;
		if (alpha <= 0.0f)
			result = false;
	}
	*out_alpha = alpha;
	*out_is_round = kind == _object_kind_creature;
	return result;
}

s_fade_list g_shadow_view_fade_table[k_local_player_limit];

// Gathers a depth layer's casters and returns the number written with their current strengths.
// Includes casters seen earlier this frame. Cutscenes skip ranking and fading.
// Leaves exempt_from_fade unwritten, so ranking can read an uninitialized byte.
// @retail 0x33400
long shadow_gather_casters(c_visible_item_list const *list, s_fade_list_input *output, long layer_mode)
{
	long selected = 0;
	long view = g_render_view_storage.view_context.view_index < 0 ? 0 : g_render_view_storage.view_context.view_index > k_local_player_limit - 1 ? k_local_player_limit - 1 : g_render_view_storage.view_context.view_index;
	long count = list->count;
	for (long i = 0; i < count; ++i)
	{
		long object_index = list->item_indices[(short)i];
		word flags = ((word const *)list->item_flags)[(short)i];
		// The far layer lies in front of the query's plane and the near layer behind it.
		if (layer_mode == _depth_layer_none || (layer_mode == _depth_layer_far && (flags & k_visible_item_is_in_front_flag)) || (layer_mode == _depth_layer_near && (flags & k_visible_item_is_behind_flag)))
		{
			real alpha;
			bool is_round;
			if (object_get_shadow_opacity(object_index, &alpha, &is_round) && selected < k_fade_list_limit)
			{
				s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
				point3f position = object->bounds_center;
				real radius = object->bounds_radius;
				s_fade_list_input *entry = &output[selected];
				entry->source_index = object_index;
				entry->object_index = object_index;
				entry->strength = alpha;
				real depth = g_render_view_storage.projection.camera.world_y_axis.k * position.y + g_render_view_storage.projection.camera.world_x_axis.k * position.x + g_render_view_storage.projection.camera.world_z_axis.k * position.z + g_render_view_storage.projection.camera.world_origin.z;
				if (!(depth >= 0.0f))
					depth = 0.0f - depth;
				if (!(depth > k_rank_minimum_depth))
					depth = k_rank_minimum_depth;
				entry->screen_size = (g_render_view_storage.projection.scale.y / depth) * radius * 2.0f;
				entry->first_person = object_is_in_first_person_view(object_index);
				entry->weapon_attachment = 0;
				entry->priority = 0;
				++selected;
			}
		}
	}
	fade_list_update_entries(&g_shadow_view_fade_table[view], output, selected);
	return fade_list_rank_and_fade(&g_shadow_view_fade_table[view], output, k_full_strength_shadow_count, k_shadow_fade_step);
}

typedef void (__stdcall *t_placement_draw)(long, long, long, long, long, dword, byte *);

// Draws _placement_quads_third. It does the same as placement_draw_second_quads.
void __stdcall placement_draw_third_quads(long tag, long context, long group, long stage,
	long pass, dword handle, byte *sort_record);

t_placement_distance_table g_placement_draw_distance_table;

enum { k_placement_type_count = _placement_quads_third + 1 };

// Queues placed models, flat shapes and quads in visible octree cells with loaded geometry and a visible cluster and sphere.
// The distance to the sphere's center minus its radius must be below the limit for its class.
// @retail 0x41640
void placement_submit_visible(void)
{
	// Functions by e_placement_type.
	t_record_fill fill[k_placement_type_count] = {
		(t_record_fill)placement_model_fill_record, (t_record_fill)placement_flat_shapes_fill_record,
		(t_record_fill)placement_flat_shapes_fill_record, (t_record_fill)placement_quads_fill_record,
		(t_record_fill)placement_quads_fill_record, (t_record_fill)placement_quads_fill_record };
	t_placement_draw draw[k_placement_type_count] = {
		placement_draw_models, placement_draw_flat_shapes, placement_draw_flat_shapes,
		placement_draw_quads, placement_draw_second_quads, placement_draw_third_quads };
	s_placement_table_view const *table = placement_table_get();
	if (!g_render_placements_enabled)
		return;
	s_loaded_scenario *scenario = g_scenario;
	union
	{
		dword value;
		struct { dword cell_index : 8; dword batch : 22; dword distance_class : 2; } fields;  /* PLACEMENT_HANDLE_* */
	} handle;
	for (long cell_index = 0; cell_index < g_placement_visible_node_count; ++cell_index)
	{
		s_placement_visible_cell *cell = &g_placement_visible_cells[cell_index];
		s_placement_node const *range = TABLE_ENTRY(s_placement_node const, table->nodes, cell->node);
		handle.fields.cell_index = cell_index;
		for (long i = 0; i < range->batch_count; ++i)
		{
			long batch_index = range->first_batch + i;
			s_placement_batch const *batch = TABLE_ENTRY(s_placement_batch const, table->batches, batch_index);
			s_geometry_block_info *block = &TABLE_ENTRY(s_placement_block, table->pages, batch->page)->block;
			signed char reference_index = batch->tag_reference_index;
			if (reference_index < 0 || reference_index >= scenario->placement_definition_count
				|| batch->count <= 0 || !geometry_cache_block_acquire(block, k_geometry_block_read_and_wait)) continue;
			s_tag_reference const *reference = &scenario->placement_definitions[batch->tag_reference_index];
			if (reference->tag_index == NONE)
				continue;
			long group_index = batch->group_index;
			s_placement_definition const *definition = (s_placement_definition const *)g_tag_instances[reference->tag_index & k_tag_index_mask].bytes;
			if (group_index >= definition->group_count)
				continue;
			s_placement_group const *group = TABLE_ENTRY(s_placement_group const, definition->groups, group_index);
			long variant_index = batch->variant_index;
			if (variant_index >= group->variant_count)
				continue;
			s_placement_variant const *variant = TABLE_ENTRY(s_placement_variant const, group->variants, variant_index);
			long material_index = variant->material_index;
			if (material_index >= definition->material_count)
				continue;
			long material = definition->materials[material_index].tag_index;
			if (material == NONE)
				continue;
			// The sphere around the batch must be visible and near enough. Its center is packed as a place in the
			// eight-unit cell, counted from the corner, with 10 bits for x, 10 for y and 12 for z.
			dword packed = batch->packed_position;
			point3f decoded;
			point3f position = *placement_unpack_position(packed & k_placement_xy_mask,
				(packed >> k_placement_y_shift) & k_placement_xy_mask, packed >> k_placement_z_shift, &decoded);
			real radius = batch->packed_radius * (k_placement_cell_width / 255.0f);
			position.x = cell->center.x - k_placement_cell_half_width + position.x;
			position.y = cell->center.y - k_placement_cell_half_width + position.y;
			position.z = cell->center.z - k_placement_cell_half_width + position.z;
			short cluster_index = batch->cluster_index;
			if (cluster_index == NONE || !visibility_cluster_is_visible(cluster_index, (s_visible_cluster_bits_view const *)&g_visibility_camera_query))
				continue;
			// The query packs a signed byte per cluster into its longs, with -1 for an absent cluster.
			long cluster_position = ((signed char *)g_visibility_camera_query.found_cluster_positions)[cluster_index];
			bool contained = false;
			if (frustum_set_test_sphere(g_visibility_camera_query.found_clusters, cluster_position,
					&position, radius, &contained))
			{
				long distance_class = variant->distance_class;
				if (g_placement_draw_distance_table[distance_class] > distance3d(&g_render_view_storage.camera.position, &position) - radius)
				{
					handle.fields.batch = range->first_batch + i;
					handle.fields.distance_class = distance_class;
					// Detail level 0, no part type and every stage of the selected material group
					render_queue_add_material(_render_queue_view, material, k_shader_scale_for_full_detail, 0, NONE,
						k_keep_all_pass_flags, k_add_no_pass_flags,
						fill[group->type], (dword)draw[group->type], (void *)handle.value);
				}
			}
		}
	}
}

#define k_ground_shadow_lift 0.001f
#define k_ground_shadow_minimum_opacity 0.05f
#define k_ground_shadow_radius_scale 0.35f

// Orients a corner with the object and lifts it 0.001 units above its position relative to the hit point.
PRIVATE __forceinline void shadow_corner(transform4x3f const *matrix, point3f const *offset, point3f const *origin,
	point3f *corner)
{
	real x = offset->x;
	real y = offset->y;
	real z = offset->z;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	real rx = matrix->forward.i * x;
	rx += matrix->up.i * z;
	rx += matrix->left.i * y;
	corner->x = rx + matrix->position.x;
	real ry = matrix->up.j * z;
	ry += matrix->left.j * y;
	ry += matrix->forward.j * x;
	corner->y = ry + matrix->position.y;
	real rz = matrix->up.k * z;
	rz += matrix->left.k * y;
	rz += matrix->forward.k * x;
	corner->z = rz + matrix->position.z;
	vector3f_add((vector3f const *)corner, (vector3f const *)origin, (vector3f *)corner);
	corner->z += k_ground_shadow_lift;
}

// Draws the round shadow of an object as a quad on the ground, for an opacity above 0.05. A ray one unit down from
// the object's center finds the ground, and the quad fades with the distance to it. It follows the
// object's orientation. As in the original, the second and third corners use the height of the fourth.
// @retail 0x32ce0
void shadow_draw_ground_quad(long object_index, real opacity)
{
	s_collision_test_result collision;
	s_object_common_datum const *object = OBJECT_DATUM_AT(object_index);
	collision.material_type = NONE;
	if (opacity > k_ground_shadow_minimum_opacity && collision_trace_line(k_collision_ground_shadow_mask, &object->bounds_center,
			g_real_math_down3d, NONE, NONE, &collision))
	{
		real radius = object->bounds_radius * k_ground_shadow_radius_scale;
		transform4x3f matrix;
		matrix4x3_from_forward_and_up(&matrix, &object->forward,
			&object->up);
		point2f const offsets[4] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
		point3f corners[4];
		long i = 0;
		while (i < 4)
		{
			corners[i].x = offsets[i].x * radius;
			corners[i].y = offsets[i].y * radius;
			corners[i].z = 0.0f;
			shadow_corner(&matrix, &corners[i], &collision.point, &corners[i]);
			++i;
		}
		color4f color;
		color.red = 1.0f;
		color.green = 1.0f;
		color.blue = 1.0f;
		color.alpha = (1.0f - collision.t) * opacity;
		D3DDevice::Begin(D3DPT_QUADLIST);
		D3DDevice_SetVertexData4f(k_vertex_attribute_color, color.red, color.green, color.blue, color.alpha);
		D3DDevice_SetVertexData2f(k_vertex_attribute_texture_coordinates, 0.0f, 0.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[0].x, corners[0].y, corners[0].z, 1.0f);
		D3DDevice_SetVertexData2f(k_vertex_attribute_texture_coordinates, 0.0f, 1.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[1].x, corners[1].y, corners[3].z, 1.0f);
		D3DDevice_SetVertexData2f(k_vertex_attribute_texture_coordinates, 1.0f, 1.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[2].x, corners[2].y, corners[3].z, 1.0f);
		D3DDevice_SetVertexData2f(k_vertex_attribute_texture_coordinates, 1.0f, 0.0f);
		D3DDevice_SetVertexData4f(D3DVSDE_POSITION, corners[3].x, corners[3].y, corners[3].z, 1.0f);
		D3DDevice::End();
	}
}

/* Turn a place in the view rectangle, which lies one unit ahead of the camera, into pixels of screen. */
PRIVATE inline real clip_to_screen_x(short_rectangle2d const *screen, s_visible_cluster_collection const *context, real x)
{
	return (screen->right - screen->left) * (x - context->cameras[0].volume.rectangle.x0) / (context->cameras[0].volume.rectangle.x1 - context->cameras[0].volume.rectangle.x0) + screen->left;
}

PRIVATE inline real clip_to_screen_y(short_rectangle2d const *screen, s_visible_cluster_collection const *context, real y)
{
	return (screen->bottom - screen->top) * (y - context->cameras[0].volume.rectangle.y0) / (context->cameras[0].volume.rectangle.y1 - context->cameras[0].volume.rectangle.y0) + screen->top;
}

// Gives the whole screen and the whole depth of the view as the bounds of a light.
PRIVATE inline void screen_light_bounds(real *bounds, short_rectangle2d const *screen, s_visible_cluster_collection const *context)
{
	bounds[0] = screen->left;
	bounds[1] = screen->right;
	bounds[2] = screen->top;
	bounds[3] = screen->bottom;
	bounds[4] = 0.0f - context->cameras[0].far_distance;
	bounds[5] = 0.0f - context->cameras[0].near_distance;
}

// Sets the light's colors, constants and screen bounds and draws its shader, if any, to a texture.
// Missing lights or unusable projections give the full display bounds, including other players' views.
// Game lights need s_light_datum.frame for the opacity, resolution scale and fades beyond s_light_frame_view.
// @retail 0x4a1e0
void light_begin_rendering(long light_index, s_light_frame_view *light_frame, s_light_shape_view *light_shape,
	s_light_projection_definition *light_projection_tag, real unused_scale, bool casts_shadow, real light_strength)
{
	// Nothing uses this pointer. It stands to match the original's code.
	real *unused_scale_reference = &unused_scale;
	s_light_datum *light;
	if (light_index == NONE)
		light = 0;
	else
		light = (s_light_datum *)(g_lights->data + (light_index & k_record_pool_index_mask) * sizeof(s_light_datum));
	s_visible_cluster_collection const *context = g_visibility_camera_query.found_clusters;
	g_light_pass_active = true;
	g_shader_input_state.light_projection_tag = light_projection_tag;
	if (light && light->attachment_index != NONE)
		g_shader_input_state.attached_object_index = light->owner_index;
	else
		g_shader_input_state.attached_object_index = NONE;
	// Only the primary color takes light_strength. The secondary uses the smaller of its two distance fades.
	// Without a light record both colors stay as they are.
	s_light_source_frame const *input = (s_light_source_frame const *)light_frame;
	g_shader_input_state.colors.primary_color = input->primary_color;
	copy_vector(&g_shader_input_state.colors.secondary_color, &input->secondary_color);
	g_shader_input_state.intensity = input->intensity;
	g_shader_input_state.unused_light_value = 0.0f;
	g_shader_input_state.light_kind = light_shape->kind_low;
	if (light)
	{
		g_shader_input_state.shadow_opacity = input->shadow_opacity;
		g_shader_input_state.primary_color_fade = input->distance_fade * light_strength;
		g_shader_input_state.secondary_color_fade = input->secondary_color_fade > input->distance_fade
			? input->distance_fade : input->secondary_color_fade;
		g_shader_input_state.shadow_resolution_scale = input->shadow_resolution_scale;
		g_shader_input_state.shadow_filter_fade = input->shadow_filter_fade;
		g_shader_input_state.colors.primary_color.i *= g_shader_input_state.primary_color_fade;
		g_shader_input_state.colors.primary_color.j *= g_shader_input_state.primary_color_fade;
		g_shader_input_state.colors.primary_color.k *= g_shader_input_state.primary_color_fade;
		g_shader_input_state.colors.secondary_color.i *= g_shader_input_state.secondary_color_fade;
		g_shader_input_state.colors.secondary_color.j *= g_shader_input_state.secondary_color_fade;
		g_shader_input_state.colors.secondary_color.k *= g_shader_input_state.secondary_color_fade;
	}
	else
	{
		g_shader_input_state.secondary_color_fade = g_shader_input_state.primary_color_fade = g_shader_input_state.shadow_resolution_scale = g_shader_input_state.shadow_opacity = 1.0f;
		g_shader_input_state.shadow_filter_fade = 0.0f;
	}
	// The shader arrays hold the projection record and two unshifted rows of four reals each.
	light_build_projection_constants(light_shape,
		&g_shader_input_state.projection,
		light_frame, light_projection_tag,
		&g_shader_input_state.colors.primary_color, &g_shader_input_state.colors.secondary_color,
		g_shader_input_state.intensity, &g_shader_input_state.color_halvings,
		(vector4f *)g_shader_input_state.unshifted_projection_rows,
		(vector4f *)(g_shader_input_state.unshifted_projection_rows + (long)k_light_projection_row_width));

	// The rectangle of the screen that it can reach
	s_bounds3d bounds;
	short_rectangle2d const *screen = &g_render_display_setup.screen_rectangles.display;
	if (light)
	{
		if (view_project_sphere((s_planar_camera_view const *)&context->cameras[0],
				&light->fade_centre, &bounds, light->fade_radius)
			&& context->cameras[0].volume.rectangle.x1 != context->cameras[0].volume.rectangle.x0 && context->cameras[0].volume.rectangle.y1 != context->cameras[0].volume.rectangle.y0
			&& context->cameras[0].volume.rectangle.x1 >= bounds.x0 && bounds.x1 >= context->cameras[0].volume.rectangle.x0
			&& context->cameras[0].volume.rectangle.y1 >= bounds.y0 && bounds.y1 >= context->cameras[0].volume.rectangle.y0)
		{
			real saved_y0 = bounds.y0;
			bounds.x0 = PIN(bounds.x0, context->cameras[0].volume.rectangle.x0, context->cameras[0].volume.rectangle.x1);
			bounds.x1 = PIN(bounds.x1, context->cameras[0].volume.rectangle.x0, context->cameras[0].volume.rectangle.x1);
			bounds.y0 = PIN(0.0f - bounds.y1, context->cameras[0].volume.rectangle.y0, context->cameras[0].volume.rectangle.y1);
			bounds.y1 = PIN(0.0f - saved_y0, context->cameras[0].volume.rectangle.y0, context->cameras[0].volume.rectangle.y1);
			bounds.x0 = clip_to_screen_x(screen, context, bounds.x0);
			bounds.x1 = clip_to_screen_x(screen, context, bounds.x1);
			bounds.y0 = clip_to_screen_y(screen, context, bounds.y0);
			bounds.y1 = clip_to_screen_y(screen, context, bounds.y1);
			memcpy(g_shader_input_state.light_screen_bounds, &bounds, sizeof(g_shader_input_state.light_screen_bounds));
		}
		else
		{
			screen_light_bounds(g_shader_input_state.light_screen_bounds, screen, context);
		}
	}
	else
	{
		screen_light_bounds(g_shader_input_state.light_screen_bounds, screen, context);
	}
	// Its sphere, whether it casts a shadow, and the constants of the shaders
	if (!light)
		g_shader_input_state.has_bounding_sphere = false;
	else
	{
		g_shader_input_state.has_bounding_sphere = true;
		g_shader_input_state.bounding_center = light->centre;
		g_shader_input_state.light_radius = light->radius;
	}
	g_shader_input_state.casts_shadow = casts_shadow;
	light_apply_shader_constants();
}

enum { k_weather_palette_limit = 16 };

// Updates and draws weather in visible regions of the level (clusters). The first view updates the fade and, while
// the weather runs, the wind of each weather that it sees.
// Particles use -1 for weather in the viewer's cluster. Otherwise they use the distance to the nearest
// portal plane leading directly to that weather, up to k_weather_out_of_reach or that limit if none leads there.
// @retail 0x36b50
void weather_update_and_render()
{
	// The seconds since the last update of the first view and the fade
	long view_index = g_frame_storage.index;
	if (view_index == 0)
	{
		double now = g_frame_parameters.time;
		if (g_weather_update_time != 0.0f)
		{
			g_weather_elapsed_seconds = (real)(now - g_weather_update_time);
			if (g_weather_elapsed_seconds < 0.0f)
				g_weather_elapsed_seconds = 0.0f;
		}
		else
			g_weather_elapsed_seconds = 0.0f;
		g_weather_update_time = (real)now;
		weather_fade_update(g_weather_elapsed_seconds);
	}
	if (!g_weather_stopped)
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		// By the place of the weather in the level's palette
		real distances[k_weather_palette_limit];
		bool visible[k_weather_palette_limit];
		memset(visible, 0, sizeof(visible));
		for (long i = 0; i < k_weather_palette_limit; ++i)
			distances[i] = k_weather_out_of_reach;
		// Which weathers can be seen, and how far away each begins
		if (structure->weather_count > 0)
		{
			long camera_cluster_index = g_visibility_camera_query.location.cluster_index;
			if (camera_cluster_index != NONE)
			{
				c_visible_item_list const *clusters = g_visibility_camera_query.lists[_visibility_list_clusters];
				s_level_cluster const *camera_cluster = &structure->clusters[camera_cluster_index];
				for (long i = 0; i < clusters->count; ++i)
				{
					long cluster_index = clusters->item_indices[(short)i];
					s_level_cluster const *cluster = &structure->clusters[cluster_index];
					if (cluster->weather_index != NONE && structure->weathers[cluster->weather_index].weather_tag_index != NONE)
					{
						visible[cluster->weather_index] = true;
						if (cluster_index == g_visibility_camera_query.location.cluster_index)
							distances[cluster->weather_index] = -1.0f;
						else
						{
							// The portals that lead there straight from the cluster of the viewer
							real nearest = k_weather_out_of_reach;
							for (long j = 0; j < camera_cluster->portal_count; ++j)
							{
								short portal_index = camera_cluster->portal_indices[j];
								if (portal_index != NONE)
								{
									s_weather_portal const *portal = (s_weather_portal const *)&structure->portals[portal_index];
									for (long side = 0; side < 2; ++side)
									{
										if (portal->clusters[side] == cluster_index)
										{
											// The level stores a normal and distance in the same order as plane3f.
											real distance = 0.0f - plane_distance_to_point(
												(plane3f const *)&structure->bsp->planes[portal->plane_index],
												&g_frame_storage.camera.position);
											if (0.0f > distance)
												distance = 0.0f - distance;
											if (nearest > distance)
												nearest = distance;
											break;
										}
									}
								}
							}
							if (distances[cluster->weather_index] > nearest)
								distances[cluster->weather_index] = nearest;
						}
					}
				}
				// Those are moved on and drawn: the fog layers and the particles.
				for (long i = 0; i < k_weather_palette_limit; ++i)
				{
					if (visible[i])
					{
						s_weather_palette_entry *weather_entry = &structure->weathers[i];
						if (weather_entry->weather_tag_index != NONE)
						{
							s_weather_definition *definition = (s_weather_definition *)g_tag_instances[weather_entry->weather_tag_index & k_tag_index_mask].bytes;
							if (view_index == 0)
								weather_perturb_wind(&definition->wind);
							real distance = distances[i];
							bool updated = true;
							long j;
							for (j = 0; j < definition->groups.fog_bank_count; ++j)
							{
								byte *layer = definition->groups.fog_banks + j * sizeof(s_weather_layers);
								updated = updated && weather_fog_layers_update(layer, g_weather_elapsed_seconds, (byte const *)definition);
							}
							for (j = 0; j < definition->groups.particle_volume_count; ++j)
							{
								byte *particles = definition->groups.particle_volumes + j * sizeof(s_weather_particle_volume);
								updated = updated && weather_particles_update(particles, (byte const *)definition, distance);
							}
							bool rendered = true;
							for (j = 0; j < definition->groups.fog_bank_count; ++j)
							{
								byte *layer = definition->groups.fog_banks + j * sizeof(s_weather_layers);
								rendered = rendered && weather_layer_draw(layer);
							}
							for (j = 0; j < definition->groups.particle_volume_count; ++j)
							{
								byte *particles = definition->groups.particle_volumes + j * sizeof(s_weather_particle_volume);
								rendered = rendered && weather_particles_render(particles);
							}
						}
					}
				}
			}
		}
	}
}

__declspec(noinline) bool lightmap_matches_structure();
__declspec(noinline) byte object_shadows_are_enabled();
bool __stdcall object_shadow_render(long object_index, real alpha);
byte g_object_shadow_round_setup_due;

/* The size that the large shadow map gets while the shadows of objects are drawn */
enum { k_reduced_shadow_map_size = 256 };

// Draws the object shadows of a depth layer. Each starts at its current strength times its opacity.
// Projected shadows also use the shadow intensity from the object's lighting record.
// Ground shadows fade with distance to the ground.
// New casters start at their opacity, so the same opacity can apply twice.
// @retail 0x335e0
void __stdcall object_shadows_render(long layer_mode)
{
	if (!lightmap_matches_structure() || !object_shadows_are_enabled())
		return;
	s_fade_list_input records[k_fade_list_limit];
	g_object_shadows_rendering = true;
	render_target_set_size(_render_target_shadow_map, k_reduced_shadow_map_size, k_reduced_shadow_map_size);
	g_object_shadow_round_setup_due = true;
	long count = shadow_gather_casters(g_visibility_camera_query.lists[_visibility_list_objects], records, layer_mode);
	for (long i = 0; i < count; ++i)
		object_shadow_render(records[i].object_index, records[i].strength);
	g_object_shadow_round_setup_due = 0;
	g_object_shadows_rendering = 0;
}

// Reads the level saved by object_render_state_set_detail_level. An invalid view index returns -1.
// A player view requires a cache slot.
// cached_level_get does the same, but only this form matches the original's code here.
PRIVATE inline signed char object_get_cached_detail_level(long object_index)
{
	signed char result = -1;
	if (g_render_cache_view_index >= 0 && g_render_cache_view_index < k_render_view_limit)
	{
		signed char *levels = NULL;
		long cache_index = object_cached_state_acquire(object_index);
		if (cache_index != NONE)
			levels = OBJECT_RENDER_STATE_AT(cache_index)->detail_levels;
		result = levels[g_render_cache_view_index];
	}
	return result;
}

#define k_maximum_detail_fraction 0.9999f
#define k_nearer_detail_retention_limit 0.8f
#define k_farther_detail_retention_limit 0.2f

// Chooses detail from 0 (farthest) to 5 (nearest) using the model's distances or defaults of 10, 8, 6, 4, 2 and 0.
// The fraction rises from 0 at the far end of a band to 0.9999 near the next threshold. An open far band gives 0.9999.
// An adjacent cached level can win over the new one. The fraction still belongs to the new band.
// @retail 0x4c450
long object_choose_detail_level(long object_index, real distance, s_model_distance_settings const *settings, real *fraction)
{
	real defaults[k_render_model_level_count] = { 10.0f, 8.0f, 6.0f, 4.0f, 2.0f, 0.0f };
	real thresholds[k_render_model_level_count];
	real upper;
	*fraction = k_maximum_detail_fraction;
	real const *distances = settings->detail_distances;
	// The model's distances count if the first is positive, the first five never rise and the last is 0.
	bool valid = settings && distances[0] > 0.0f && distances[0] >= distances[1]
		&& distances[1] >= distances[2] && distances[2] >= distances[3]
		&& distances[3] >= distances[4] && distances[5] == 0.0f;
	if (valid)
	{
		memcpy(thresholds, distances, sizeof(thresholds));
		upper = settings->end_distance;  /* the far end of level 0 */
	}
	else
	{
		memcpy(thresholds, defaults, sizeof(thresholds));
		upper = 0.0f;
	}
	long level = 0;
	while (level < k_render_model_level_count)
	{
		real lower = thresholds[level];
		if (distance > lower || lower == 0.0f)
		{
			if (level == 0)
			{
				if (!(upper > lower))
				{
					*fraction = k_maximum_detail_fraction;
					break;
				}
			}
			else
				upper = thresholds[level - 1];
			real offset = upper - distance;
			real range = upper - lower;
			real value = offset / range;
			if (value < 0.0f)
				value = 0.0f;
			else if (value > k_maximum_detail_fraction)
				value = k_maximum_detail_fraction;
			*fraction = value;
			break;
		}
		++level;
	}
	// Keep an adjacent cached level according to the fraction of the new distance band.
	// Keep the nearer level below 0.8 and the farther level above 0.2.
	// Just past a threshold the fraction is near 1 or 0, so the level changes at once. Only a jump deeper into
	// the new band keeps the old level.
	signed char previous = object_get_cached_detail_level(object_index);
	long previous_level = previous;
	if (previous_level != NONE)
	{
		long difference = previous_level - level;
		long absolute = abs(difference);
		if (absolute == 1)
		{
			if (difference == absolute && *fraction < k_nearer_detail_retention_limit)
				++level;
			else if (difference == -1 && *fraction > k_farther_detail_retention_limit)
				--level;
		}
	}
	return level;
}

/* The angle of a beam to the view goes from 0 looking along it to 1 looking across it, a quarter turn.
   The stretch starts below 1 so that the range up to 1 is never empty. */
#define k_quarter_turns_per_radian 0.63661975f
#define k_maximum_stretch_start 0.9999f

// Blends a beam sprite's base scale toward the width and height sampled at its position along the beam.
// group_data points to an s_light_beam_group. request points to an s_light_beam_request.
// The first sprite sets the blend by viewing angle and aligns the strip with the projected beam if both are nonzero.
// Later sprites reuse the blend and rotation. A null stretch curve leaves the scales unchanged.
// @retail 0x4ff50
void beam_get_facing_stretch(byte const *group_data, byte const *request, bool is_first_sprite, real position,
	real absolute_view_cosine, real *stretch_weight, real *rotation_cosine, real *rotation_sine, real *size_scales)
{
	s_light_beam_group const *definition = (s_light_beam_group const *)group_data;
	if (definition->stretch_count > 0)
	{
		s_light_beam_stretch_view const *curve = definition->stretch;
		if (is_first_sprite)
		{
			real angle = PIN(arccosine_clamped(absolute_view_cosine) * k_quarter_turns_per_radian, 0.0f, 1.0f);
			real lower = PIN(curve ? curve->start_angle * k_quarter_turns_per_radian : 0.0f, 0.0f, k_maximum_stretch_start);
			real value = PIN((angle - lower) / (1.0f - lower), 0.0f, 1.0f);
			*stretch_weight = value;
			if (value > 0.0f)
			{
				if (curve && curve->exponent > 0.0f)
					*stretch_weight = (real)pow(value, curve->exponent);
				else
					*stretch_weight = 1.0f;
			}
		}
		if (is_first_sprite && *stretch_weight > 0.0f)
		{
			point2f projected;
			if (render_project_displacement(&((s_light_beam_request const *)request)->direction,
				&((s_light_beam_request const *)request)->position, &g_render_view_storage.projection.camera,
				&g_render_view_storage.projection.scale, true, true, &projected) && (projected.x != 0.0f || projected.y != 0.0f))
			{
				*rotation_cosine = (real)cos(atan2(projected.y, projected.x));
				*rotation_sine = (real)sin(atan2(projected.y, projected.x));
			}
		}
		if (curve)
		{
			if (*stretch_weight > 0.0f)
			{
				real value = tag_function_evaluate(&curve->width, position, 0.0f);
				size_scales[0] = curve->base_scale - (curve->base_scale - value) * *stretch_weight;
				value = tag_function_evaluate(&curve->height, position, 0.0f);
				size_scales[1] = curve->base_scale - (curve->base_scale - value) * *stretch_weight;
			}
			else
			{
				size_scales[0] = curve->base_scale;
				size_scales[1] = curve->base_scale;
			}
		}
	}
}

s_frame_storage g_frame_storage;

/* The shadow light starts pointing down with y up. Its cone angle is 1/180 radian.
   Each projected shadow replaces both axes, the cone width and both clipping distances. */
s_shadow_light_frame_data g_shadow_light_frame_data = {{{
	{0}, {0}, 0.0f, {0},  /* position, endpoint, clip_distance, map_entry_point */
	{0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f}, 1.0f,  /* forward, up, radius_scale */
	0.0f, 1.0f, 1.0f,  /* camouflage_fade, scale, fraction */
	{0.9f, 0.9f, 0.8f}, {0}, 2.0f, {0},  /* primary_color, secondary_color, intensity, texture_offsets */
	1.0f, 1.0f,  /* shadow_opacity, shadow_resolution_scale */
	1.0f, 0.0f, 0.0f  /* distance_fade, secondary_color_fade, shadow_filter_fade */
}}};

s_shadow_light_definition_data g_shadow_light_definition_data = {{{
	k_light_without_second_color_flag | k_light_casts_no_shadow_flag | k_light_without_level_shadows_flag, _light_kind_widening,
	{0}, 0.0f, 0, {0},  /* unknown06, shadow_size_bias, shadow_filter_mode, unknown16 */
	{2.0f, 1.0f, 1.0f / 180.0f, 1.5f, 2.0f}, {0},  /* cone (width, height to width, angle, near, far), unknown34 */
	{1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f},  /* primary_colors_and_intensities */
	NONE, NONE, 1, 1.0f, {0},  /* index78, bitmap_index, shader_switch_3_long, value84, unknown88 */
	_light_depth_from_near_plane, {NONE, NONE}, 0.0f, {NONE, NONE},  /* then flare, minimum_radius, beam */
	{0}, 1.0f, {0}  /* unknowna4, valueac, unknownb0 */
}}};

s_screen_transition_drawing g_screen_transition_drawing;

extern byte g_transparent_objects_rendering, g_first_person_rendering;
extern long g_render_active_mode, g_render_mode_target;

// Sets up the mode from g_render_mode_pass_table and draws its queue if enabled.
PRIVATE __forceinline void render_mode_draw_configured(long mode)
{
	if (render_mode_begin_pass(mode))
	{
		render_mode_draw_queue();
		render_mode_end();
	}
}

// Gets the place in a list of visible items of the item with this index, or NONE.
PRIVATE inline short visible_item_list_find(c_visible_item_list const *list, long item_index)
{
	long i;
	for (i = 0; i < list->unsigned_count; i++)
	{
		if (list->item_indices[i] == item_index)
		{
			return (short)i;
		}
	}
	return NONE;
}

// Draws finer cutscene shadows at scripted markers on lit objects. Only spheres wholly behind
// the light's camera fail projection. Each marker gets a fitted shadow map and two pass requests.
// Reuses the light's casters and rebuilds its queues afterward.
// @retail 0x30ed0
void light_render_marked_object_shadows()
{
	bool queues_need_rebuild = false;
	s_visibility_query *query = g_visible_geometry.list.query;
	c_visible_item_list *list = query->lists[_visibility_list_objects];
	long first_group = g_visible_geometry.list.depth_group_count;
	long overlay_group_count = 0;
	for (long i = 0; i < g_object_shadow_marker_count; ++i)
	{
		s_object_shadow_marker const *entry = &g_object_shadow_markers.entries[i];
		long index = visible_item_list_find(list, entry->object_index);
		if (index == NONE || !(list->item_flags[(short)index] & k_visible_item_is_lit_flag))
			continue;
		s_object_marker marker;
		s_planar_camera *camera = &query->found_clusters->cameras[0];
		long marker_name = entry->marker_name;
		long object_index = entry->object_index;
		if (object_find_markers(object_index, marker_name, &marker, 1, false) <= 0)
			continue;
		s_bounds3d bounds3d;
		if (!view_project_sphere((s_planar_camera_view *)camera, &marker.matrix.position, &bounds3d, entry->radius))
			continue;
		s_record_sources &group = g_render_queues.groups[_render_queue_lit];
		group.saved_flags = group.flags;
		group.flags = 0;
		group.first = group.count;
		// Clip to the light's view without testing overlap. The bounds can end up reversed.
		s_bounds3d *projected = &bounds3d;
		box2f *clip = &camera->volume.rectangle;
		if (!(projected->x0 > clip->x0))
			projected->x0 = clip->x0;
		if (projected->x1 > camera->volume.rectangle.x1)
			projected->x1 = camera->volume.rectangle.x1;
		if (!(projected->y0 > camera->volume.rectangle.y0))
			projected->y0 = camera->volume.rectangle.y0;
		if (projected->y1 > camera->volume.rectangle.y1)
			projected->y1 = camera->volume.rectangle.y1;
		visibility_submit_object(query, index, false, &overlay_group_count, first_group + i, true);
		visible_entries_queue_marked_parts(_render_queue_lit_only, VISIBLE_ENTRY_FLAG(_visible_entry_is_lit_bit), first_group + i);
		// Both records start with the two x bounds and the two y bounds.
		shadow_map_fit_window((real const *)&bounds3d, (real const *)clip);
		render_mode_draw_configured(_render_mode_shadow_casters);
		draw_render_mode(_render_mode_shadow_receivers);
		group.flags = group.saved_flags;
		group.first = 0;
		queues_need_rebuild = true;
	}
	g_visible_geometry.list.depth_group_count = first_group;
	if (queues_need_rebuild)
		render_queues_build(_depth_layer_none);
}

#include "visible_geometry_entries.h"
extern long g_first_person_light_count;
void light_render(long light_tag_index, s_light_shape_view *light_shape, long light_index, s_light_frame_view *light_frame, bool casts_shadow, real light_strength);

/* Ranked lights must exceed this strength. */
#define k_least_light_strength 0.07f

// Draws the ranked lights that are strong enough. Finds the geometry that each one reaches and draws its shadow
// map if needed and its lighting passes.
// @retail 0x31c80
void light_draw_ranked_lights()
{
	s_fade_list_input records[k_visible_light_limit];
	long count = light_gather_visible(records);
	for (long i = 0; i < count; ++i)
	{
		long light_index = records[i].source_index;
		if (!(records[i].strength > k_least_light_strength))
			continue;
		s_light_datum *light = (s_light_datum *)(g_lights->data + (light_index & k_record_pool_index_mask) * sizeof(s_light_datum));
		long parent = NONE, root = NONE;
		s_light_projection_definition *definition = (s_light_projection_definition *)g_tag_instances[light->tag_index & k_tag_index_mask].bytes;
		// Find the owner's root. A missing first-person weapon marker leaves the old pose in use.
		if (light->attachment_index != NONE)
		{
			parent = light->owner_index;
			long top = NONE;
			for (long current = parent; current != NONE; current = OBJECT_DATUM_AT(current)->parent_index)
				top = current;
			root = top;
			if ((definition->flags & k_light_in_first_person_flag) && !(definition->flags & k_light_follows_camera_flag))
			{
				vector3f *forward = (vector3f *)((byte *)light + offsetof(s_light_datum, frame.forward)); // this form matches the original's code
				point3f *position = &light->frame.position;
				long marker_name = object_definition_attachment_marker(parent, light->attachment_index);
				first_person_weapon_get_marker(parent, marker_name, position, forward, &light->frame.up);
				point3f *endpoint = &light->frame.endpoint;
				endpoint->x = position->x + forward->i;
				endpoint->y = position->y + forward->j;
				endpoint->z = position->z + forward->k;
				vector3f_make_perpendicular_to_axis(forward, &light->frame.up);
			}
		}
		byte shape[sizeof(s_light_shape)];
		s_planar_camera projections[k_search_camera_limit];
		light_prepare_for_render(light_index, (s_light_shape *)shape, true);
		// The first-person models get their light later (first_person_geometry_draw_lights).
		if (g_first_person_light_count < k_first_person_light_limit)
			FIRST_PERSON_LIGHT_RECORDS[g_first_person_light_count++].light_index = light_index;
		s_visibility_query *parent_visibility = g_render_view_storage.is_interface_scene ? 0 : &g_visibility_camera_query;
		// What the light reaches
		bool casts_shadow = !(definition->flags & k_light_casts_no_shadow_flag) && g_render_shadows_enabled && light->shadow_opacity > 0.0f && ((s_light_shape_view *)shape)->kind_low != _light_kind_sphere;
		long cluster_index = light->location.cluster_index;
		if (cluster_index == NONE && (definition->flags & k_light_in_first_person_flag) && (definition->flags & k_light_follows_camera_flag))
			cluster_index = g_render_view_storage.view_context.cluster;
		// k_light_marks_its_carrier_flag, moved to its place in the flags of a query
		long query_flags = (definition->flags >> k_light_carrier_query_shift) &
			k_visibility_query_only_colliding_machines_flag;
		short projection_count;
		light_shape_build_projections(&light->frame, (s_light_shape *)shape, projections, &projection_count);
		s_visibility_query *visibility = visibility_query_run(_visibility_query_light, query_flags, projections, projection_count,
			&light->centre, light->radius, parent_visibility, false, 0.0f, cluster_index);
		light_mark_shadow_casters(light_index, light->tag_index, (s_visibility_object_lists *)visibility, parent, root,
			((s_light_shape_view *)shape)->kind_low == _light_kind_sphere, &casts_shadow);
		if (definition->flags & k_light_marks_its_carrier_flag)
			visibility_object_lists_add_light_carrier(visibility, casts_shadow, parent);
		// Its geometry, then its passes
		s_visibility_query *query = g_visible_geometry.list.query;
		visible_geometry_reset();
		visibility_submit_clusters(query);
		visibility_submit_instances(query);
		visibility_submit_objects(query, true);
		visible_entries_mark_parts();
		light_render(light->tag_index, (s_light_shape_view *)shape, light_index,
			(s_light_frame_view *)&light->frame, casts_shadow, records[i].strength);
	}
}

// Draws one depth-sorted object group with an overlay shader over a copy of the scene.
// payload holds the group index and the view's depth-layer mask.
// @retail 0x423c0
void __stdcall overlay_object_render(void *payload)
{
	s_overlay_draw_request const *selection = (s_overlay_draw_request const *)payload;
	// The marked bit passes the mask test on either side of the plane.
	dword selection_mask = (dword)selection->selection_mask |
		~(VISIBLE_ENTRY_FLAG(_visible_entry_is_behind_plane_bit) | VISIBLE_ENTRY_FLAG(_visible_entry_is_in_front_of_plane_bit));
	long depth_group_index = selection->depth_group_index;
	s_record_sources &group = g_render_queues.groups[_render_queue_view];
	group.saved_flags = group.flags;
	group.flags = 0;
	group.first = group.count;
	render_target_copy_screen(NONE, true);
	visible_entries_queue_parts(_render_queue_view, selection_mask, depth_group_index,
		k_keep_all_pass_flags, k_add_no_pass_flags, k_keep_all_pass_flags, k_add_no_pass_flags, true);
	draw_render_mode(_render_mode_offscreen);
	draw_render_mode(_render_mode_lightmap);
	draw_render_mode(_render_mode_before_lights);
	draw_render_mode(_render_mode_last_before_lights);
	draw_render_mode(_render_mode_after_lights);
	draw_render_mode(_render_mode_fog);
	render_mode_draw_configured(_render_mode_transparent);
	render_mode_draw_configured(_render_mode_object_overlay);
	group.first = 0;
	group.flags = group.saved_flags;
}

/* At least one component must exceed this for a second color. */
#define k_least_second_color 0.01f

// Draws the light's shadow map if enabled and queued for a nonspherical light, then runs the
// lighting passes selected by the light's shape, colors and flags.
// @retail 0x31170
void light_render(long light_tag_index, s_light_shape_view *light_shape, long light_index, s_light_frame_view *light_frame, bool casts_shadow, real light_strength)
{
	s_light_projection_definition *light_projection_tag = (s_light_projection_definition *)g_tag_instances[light_tag_index & k_tag_index_mask].bytes;
	render_queues_build(_depth_layer_none);
	if (casts_shadow)
		casts_shadow = (g_render_queues.groups[_render_queue_shadow_casters].flags & RENDER_MODE_FLAG(_render_mode_shadow_casters)) != 0;
	// The constants of the light, and the flags that choose the variants of its passes
	light_begin_rendering(light_index, light_frame, light_shape, light_projection_tag, k_unused_light_render_scale, casts_shadow, light_strength);
	g_render_view_storage.is_rendering_light = 1;
	g_render_view_storage.flags = 0;
	if ((!g_cutscene_globals || !g_cutscene_globals->is_playing) && light_projection_tag->kind == _light_kind_sphere)
		g_shader_input_state.colors.secondary_color.k = g_shader_input_state.colors.secondary_color.j = g_shader_input_state.colors.secondary_color.i = 0.0f;
	g_render_view_storage.flags = light_shape->kind_low == _light_kind_sphere ? 1 << _view_light_is_omnidirectional_bit : 0;
	bit_vector_set(&g_render_view_storage.flags, _view_light_has_second_color_bit, g_shader_input_state.colors.secondary_color.i > k_least_second_color || g_shader_input_state.colors.secondary_color.j > k_least_second_color || g_shader_input_state.colors.secondary_color.k > k_least_second_color);
	if (casts_shadow && !(bool)((g_render_view_storage.flags >> _view_light_is_omnidirectional_bit) & 1))
	{
		g_render_view_storage.flags |= (1 << _view_light_casts_shadow_bit) | (1 << _view_light_uses_full_shadow_map_bit);
		bit_vector_set(&g_render_view_storage.flags, _view_light_filters_shadow_bit, g_shader_input_state.shadow_filter_fade > 0.0f && light_projection_tag->shadow_filter_mode != k_shadow_filter_mode_none);
	}
	else
		g_render_view_storage.flags &= ~((1 << _view_light_casts_shadow_bit) | (1 << _view_light_filters_shadow_bit) | (1 << _view_light_uses_full_shadow_map_bit));
	g_render_view_storage.flags = g_render_view_storage.flags & ~(1 << _view_light_is_object_shadow_bit);
	// The passes
	if ((bool)((g_render_view_storage.flags >> _view_light_casts_shadow_bit) & 1))
	{
		light_shadow_set_constants(light_frame, light_shape, light_projection_tag);
		render_mode_draw_configured(_render_mode_shadow_casters);
	}
	if ((bool)((g_render_view_storage.flags >> _view_light_casts_shadow_bit) & 1) || (bool)((g_render_view_storage.flags >> _view_light_has_second_color_bit) & 1) || (light_projection_tag->flags_low & k_light_in_first_person_flag))
		draw_render_mode(_render_mode_shadow_receivers);
	if (g_cutscene_globals && g_cutscene_globals->is_playing && (bool)((g_render_view_storage.flags >> _view_light_casts_shadow_bit) & 1) && g_object_shadow_marker_count > 0)
		light_render_marked_object_shadows();
	draw_render_mode(_render_mode_light_offscreen);
	draw_render_mode(_render_mode_light_color);
	if ((g_render_view_storage.flags & (1 << _view_light_is_omnidirectional_bit)) && (bool)((g_render_view_storage.flags >> _view_light_has_second_color_bit) & 1))
		draw_render_mode(_render_mode_light_second_color);
	g_light_pass_active = 0;
	g_render_state_cache[_render_state_stencil_enabled] = 0;
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, FALSE);
	D3DDevice_SetScissors(0, false, 0);
	render_depth_planes_apply(0, 0);
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	g_render_view_storage.is_rendering_light = 0;
	g_render_view_storage.flags = 0;
}

enum
{
	/* the passes in which a transparent object draws as other objects do */
	k_render_modes_of_transparent_objects = RENDER_MODE_FLAG(_render_mode_offscreen) | RENDER_MODE_FLAG(_render_mode_after_lights) |
		RENDER_MODE_FLAG(_render_mode_lightmap) | RENDER_MODE_FLAG(_render_mode_last_before_lights) | RENDER_MODE_FLAG(_render_mode_before_lights) |
		RENDER_MODE_FLAG(_render_mode_transparent) | RENDER_MODE_FLAG(_render_mode_fog) | RENDER_MODE_FLAG(_render_mode_second_before_lights),
};

// Returns true if transparent objects need a separate fog pass.
// The sheets must have a tag and some positive fog amount, with early drawing off.
PRIVATE __forceinline bool transparent_fog_pass_is_enabled()
{
	if (g_render_view_storage.view_context.sheets_tag_index != NONE && !g_render_view_storage.view_context.draws_sheets_early)
	{
		real maximum = g_render_view_storage.view_context.minimum_sheet_amount > g_render_view_storage.view_context.maximum_sheet_amount ? g_render_view_storage.view_context.minimum_sheet_amount : g_render_view_storage.view_context.maximum_sheet_amount;
		return maximum > 0.0f;
	}
	return false;
}

// Draws depth groups whose screen bounds do not overlap over a copy of the scene.
// transparent_queue_add_merged_groups starts the batch with a camouflage group and can add groups of any type.
// payload holds the number of groups and then the index of each, one byte apiece.
// @retail 0x41cc0
void __stdcall transparent_objects_render(void *payload)
{
	s_merged_depth_groups const *depth_groups = (s_merged_depth_groups const *)payload;
	long depth_group_count = depth_groups->count;
	dword mask = RENDER_MODE_FLAG(_render_mode_transparent_object);
	if (transparent_fog_pass_is_enabled())
		mask = RENDER_MODE_FLAG(_render_mode_transparent_object) | RENDER_MODE_FLAG(_render_mode_transparent_object_fog);
	s_record_sources &group = g_render_queues.groups[_render_queue_view];
	g_transparent_objects_rendering = 1;
	group.saved_flags = group.flags;
	group.flags = 0;
	group.first = group.count;
	render_target_copy_screen(NONE, true);
	// Indexing from the first byte keeps the loop increment before the call in the original order.
	for (long i = 0; i < depth_group_count; ++i)
		visible_entries_queue_parts(_render_queue_view, NONE,
			((byte const *)depth_groups)[i + (long)offsetof(s_merged_depth_groups, indices)],
			k_render_modes_of_transparent_objects, mask,
			RENDER_MODE_FLAG(_render_mode_transparent), RENDER_MODE_FLAG(_render_mode_transparent_object), false);
	draw_render_mode(_render_mode_offscreen);
	draw_render_mode(_render_mode_lightmap);
	draw_render_mode(_render_mode_before_lights);
	draw_render_mode(_render_mode_second_before_lights);
	draw_render_mode(_render_mode_last_before_lights);
	render_mode_draw_configured(_render_mode_after_lights);
	render_mode_draw_configured(_render_mode_fog);
	render_mode_draw_configured(_render_mode_transparent_object);
	if (transparent_fog_pass_is_enabled())
		render_mode_draw_configured(_render_mode_transparent_object_fog);
	render_mode_draw_configured(_render_mode_transparent);
	group.first = 0;
	g_transparent_objects_rendering = 0;
	group.flags = group.saved_flags;
}

bool screen_transition_render();
void __stdcall object_shadows_render(long layer_mode);

/* Width and height around the crosshair as fractions of the view. Either zero skips the 64 by 64 pixel capture. */
struct s_weapon_crosshair_view
{
	byte unknown00[0x314];
	point2f crosshair_scale;
};

enum { k_view_hides_water_flag = 0x10 };  /* in s_view_context_storage.flags */

// Runs the view's passes from depth and lighting through weather and filters.
// queue_layer_mode selects geometry. layer_mode sets the depth range, shadow casters and passes.
// Both use e_depth_layer_mode. A running transition or blackout skips the queues and the scene.
// Otherwise _view_passes_none builds the queues without drawing the scene.
// split_distance divides near and far geometry. The near layer skips the sky, scene fog layers
// and sheets, lens flares and screen effects.
// @retail 0x2bcd0
void __stdcall render_view_passes(long passes, bool draw_transparent_queue, bool show_lens_flares, bool draw_bloom,
	long queue_layer_mode, long layer_mode, real split_distance)
{
	long identifier = ++g_render_layer_identifier;
	s_render_depth_layer parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.identifier = identifier;
	parameters.mode = layer_mode;
	parameters.distance = split_distance;
	depth_range_apply_parameters(&parameters);
	if (!screen_transition_render() && !game_engine_view_is_blacked_out())
	{
		render_queues_build(queue_layer_mode);
		if (passes != _view_passes_none)
		{
			if (passes != _view_passes_world && passes != _view_passes_interface_scene)
			{
				render_mode_draw_configured(_render_mode_offscreen);
				render_mode_draw_configured(_render_mode_lightmap);
				render_mode_draw_configured(_render_mode_light_transfer);
				render_mode_draw_configured(_render_mode_after_lights);
			}
			else
			{
				draw_render_mode(_render_mode_offscreen);
				draw_render_mode(_render_mode_lightmap);
				draw_render_mode(_render_mode_light_transfer);
				draw_render_mode(_render_mode_before_lights);
				draw_render_mode(_render_mode_second_before_lights);
				// The decals of each layer follow the passes that they lie on.
				decals_draw_layer(_decal_layer_before_lights);
				object_shadows_render(layer_mode);
				render_mode_draw_configured(_render_mode_last_before_lights);
				light_draw_ranked_lights();
				decals_draw_layer(_decal_layer_after_lights);
				render_mode_draw_configured(_render_mode_after_lights);
				decals_draw_layer(_decal_layer_double_multiply);
				decals_draw_layer(_decal_layer_multiply);
				decals_draw_layer(_decal_layer_maximum);
				decals_draw_layer(_decal_layer_inverse_alpha);
				decals_draw_layer(_decal_layer_test);
			}
			// Sky, fog and water. The first flag of fog_sheets_draw builds the sheets, the second puts them on screen.
			// Early sheets do both here. With depth groups, other sheets are built here and reach the screen after the
			// transparent queue. Without depth groups they do both after that queue.
			if (passes != _view_passes_interface_scene)
			{
				if (g_frame_storage.is_sky_visible && layer_mode != _depth_layer_near)
				{
					render_state_set_stencil_mode(_stencil_mode_write_255);
					sky_model_render();
					render_state_set_stencil_mode(_stencil_mode_off);
				}
				if (layer_mode != _depth_layer_near)
				{
					fog_layers_draw();
					render_mode_draw_configured(_render_mode_fog);
				}
				g_water_refraction_capture_checked = 0;
				if (!((byte)g_render_view_storage.view_context.flags & k_view_hides_water_flag))
				{
					bool clear_alpha = render_queue_stage_is_empty(_render_mode_water, &g_render_queues.groups[_render_queue_view]);
					render_mode_draw_configured(_render_mode_water);
					water_render(true, clear_alpha);
				}
				else
					water_render(false, false);
				if (layer_mode != _depth_layer_near)
				{
					if (g_render_view_storage.view_context.draws_sheets_early)
						fog_sheets_draw(true, true);
					else if (g_visible_geometry.list.depth_group_count > 0)
						fog_sheets_draw(true, false);
					lens_flares_submit_for_view(show_lens_flares);
				}
			}
			// The transparent pass precedes the sorted transparent queue.
			liquids_submit_visible();
			weather_update_and_render();
			render_mode_draw_configured(_render_mode_transparent);
			game_engine_render_world_for_player();
			// Allow all ribbon orientations except _contrail_flat_second (2) and unnamed mode 3.
			contrails_queue_all_ribbons(~((1 << (long)_contrail_flat_second) | (1 << 3)));
			if (draw_transparent_queue)
				transparent_queue_draw();
			if (passes != _view_passes_interface_scene)
			{
				if (layer_mode != _depth_layer_near && !g_render_view_storage.view_context.draws_sheets_early)
				{
					if (g_visible_geometry.list.depth_group_count > 0)
						fog_sheets_draw(false, true);
					else
						fog_sheets_draw(true, true);
				}
				// The first-person models, with a picture of what lies behind the crosshair for weapons that show it
				g_first_person_rendering = 1;
				long local_user = g_render_view_storage.view_context.local_user;
				if (local_user != NONE && camera_get_view_type(local_user) == _camera_view_first_person &&
					local_player_is_active(local_user))
				{
					long player = player_get_index(local_user);
					long unit = PLAYER_DATUM_AT(player)->unit_index;
					if (unit != NONE)
					{
						s_unit_record *unit_data = (s_unit_record *)OBJECT_DATUM_AT(unit);
						long weapon = unit_inventory_weapon_index(unit, (signed char)unit_data->primary_weapon_slot);
						if (weapon != NONE)
						{
							s_object_common_datum const *weapon_object = OBJECT_DATUM_AT(weapon);
							if (weapon_object->definition_index != NONE)
							{
								s_weapon_crosshair_view *definition =
									(s_weapon_crosshair_view *)g_tag_instances[weapon_object->definition_index & k_tag_index_mask].bytes;
								if (definition->crosshair_scale.x != 0.0f && definition->crosshair_scale.y != 0.0f)
									crosshair_capture_draw(&definition->crosshair_scale);
							}
						}
					}
				}
				first_person_geometry_draw(queue_layer_mode, false);
				first_person_geometry_draw_lights(queue_layer_mode);
				first_person_geometry_draw(queue_layer_mode, true);
				if (draw_transparent_queue)
					transparent_queue_draw_and_empty();
				g_first_person_rendering = 0;
				// Lens flares, bloom and the other effects over the finished picture
				if (layer_mode != _depth_layer_near && show_lens_flares)
					lens_flares_test_visibility();
				if (draw_bloom && layer_mode != _depth_layer_near)
					render_mode_draw_configured(_render_mode_bloom_mask);
				if (layer_mode != _depth_layer_near)
				{
					visibility_slots_read_results();
					screen_effects_draw(show_lens_flares, draw_bloom);
				}
			}
		}
	}
	scene_restore_main_target();
}

typedef bool (__stdcall *t_screen_quad_begin)(long);
typedef bool (__stdcall *t_screen_quad_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_screen_quad_end)(long);
void screen_quad_draw(t_screen_quad_begin begin, real const *bounds, t_screen_quad_vertex vertex, t_screen_quad_end end, long user);
/* Returns game time in seconds, or 0 if there is no active game. */
PRIVATE __forceinline real screen_transition_get_game_time()
{
	real result;
	if (g_game_time_globals && g_game_time_globals->active)
		result = (real)g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
	else
		result = 0.0f;
	return result;
}

// Each pair turns in opposite directions. The angles are radians per unit of phase before scaling.
enum { k_transition_layer_pairs = 3 };
#define k_transition_rotation_threshold 0.15f
#define k_transition_acceleration_scale 1.1f
#define k_transition_extra_seconds_per_pair 0.5f
#define k_transition_first_layer_alpha 0.20392157f
#define k_transition_second_layer_alpha 0.26666668f
#define k_transition_first_layer_angle 0.41887903f
#define k_transition_second_layer_angle -0.62831855f
#define k_transition_angle_scale 1.1f
#define k_transition_initial_layer_size 0.71999997f
#define k_transition_layer_growth 0.7f

#define k_transition_color_blend 0.7f
#define k_transition_zoom_step 0.05f
#define k_transition_midpoint_dimming 0.66f
#define k_transition_final_fade_exponent 3.0f
#define k_transition_final_fade_offset 0.25f
#define k_transition_slide_y (-14)  /* pixels from the center */
#define k_transition_screen_width 640.0f
#define k_transition_screen_height 480.0f
#define k_transition_distortion_clear_color 0x8080ff

// Draws the screen transition if render globals exist and returns true if it remains active.
// Timed transitions reset at full progress. External progress keeps the transition active even at 1.
// screen_transition_start clears the duration, so progress normally stays at 0 without an external value.
// @retail 0x289e0
bool screen_transition_render()
{
	// The running flag stays set throughout the transition. Drawing clears first_frame.
	bool active = g_screen_transition.state.running;
	if (active && g_render_globals_definition)
	{
		s_render_globals_definition *settings = render_globals_get();
		long background_tag = settings->transition_background.tag_index, rings_tag = settings->transition_rings.tag_index;
		long turning_layers_tag = settings->transition_turning_layers.tag_index, slide_tag = settings->transition_slide.tag_index;
		long strips_tag = settings->transition_scrolling_strips.tag_index;
		// The settings of the effect
		g_screen_transition_drawing.state.is_blur_enabled = 1;
		g_screen_transition_drawing.state.is_distortion_enabled = 0;
		g_screen_transition_drawing.state.color = g_color_argb_white->rgb;
		g_screen_transition_drawing.state.blend_red = k_transition_color_blend;
		g_screen_transition_drawing.state.blend_green = k_transition_color_blend;
		g_screen_transition_drawing.state.blend_blue = k_transition_color_blend;
		g_screen_transition_drawing.state.zoom_step_x = k_transition_zoom_step;
		g_screen_transition_drawing.state.zoom_step_y = k_transition_zoom_step;
		g_screen_transition_drawing.state.distortion_scale_x = 0.0f;
		g_screen_transition_drawing.state.distortion_scale_y = 0.0f;
		if (g_screen_transition.state.first_frame)
		{
			// The first frame starts with an empty primary target.
			g_screen_transition_drawing.state.primary_target_index = _render_target_offscreen;
			g_screen_transition_drawing.state.alternate_target_index = _render_target_depth_as_color;
			surface_select_with_viewport(_render_target_offscreen, 0, false);
			render_target_clear(k_clear_color, 0, 1.0f, 0);
			if (g_screen_transition_drawing.state.is_distortion_enabled)
			{
				surface_select_with_viewport((short)g_screen_transition_drawing.state.alternate_target_index, 0, false);
				if (g_frame_storage.scaled && !g_render_main_target_index)
					render_target_clear_full_screen();
				D3DDevice_Clear(0, 0, k_device_clear_color, k_transition_distortion_clear_color, 1.0f, 0);
			}
		}
		// The progress, from the value that the starter gave or from the time
		real fraction = 0.0f;
		real *override_value = (real *)g_screen_transition.state.progress_address;
		if (override_value)
		{
			if (*override_value < 0.0f)
				fraction = 0.0f;
			else if (*override_value > 1.0f)
				fraction = 1.0f;
			else
				fraction = *override_value;
		}
		else if (g_screen_transition.state.duration.value > 0.0f)
		{
			real elapsed = screen_transition_get_game_time() - g_screen_transition.state.start.value;
			if (elapsed < 0.0f)
				elapsed = 0.0f;
			else
				elapsed = game_time_get_seconds() - g_screen_transition.state.start.value;
			real ratio = elapsed / g_screen_transition.state.duration.value;
			if (ratio < 0.0f)
				fraction = 0.0f;
			else if (ratio > 1.0f)
				fraction = 1.0f;
			else
				fraction = ratio;
		}
		g_screen_transition_drawing.state.progress = screen_transition_smooth_progress(fraction);
		if (g_screen_transition_drawing.state.progress > k_transition_rotation_threshold &&
			g_screen_transition.state.threshold_time.value == 0.0f)
			g_screen_transition.state.threshold_time.value = screen_transition_get_game_time();
		// The whole screen, and the part of the rings bitmap to sample. That part slides to the left, so the
		// rings move to the right.
		real slide_x = (1.0f - g_screen_transition_drawing.state.progress) * k_transition_screen_width;
		real fade_raw = 1.0f - g_screen_transition_drawing.state.progress * g_screen_transition_drawing.state.progress;
		real fade;
		if (fade_raw < 0.0f)
			fade = 0.0f;
		else if (fade_raw > 1.0f)
			fade = 1.0f;
		else
			fade = fade_raw;
		real rectangle[4];
		rectangle[0] = 0.0f;
		rectangle[2] = 0.0f;
		rectangle[1] = k_transition_screen_width;
		rectangle[3] = k_transition_screen_height;
		real sliding[4];
		sliding[0] = slide_x;
		sliding[2] = 0.0f;
		sliding[1] = slide_x + k_transition_screen_width;
		sliding[3] = k_transition_screen_height;
		g_screen_transition_drawing.state.final_fade = pow(g_screen_transition_drawing.state.progress,
			k_transition_final_fade_exponent) - k_transition_final_fade_offset;
		real centered_progress = g_screen_transition_drawing.state.progress * 2.0f - 1.0f;
		real midpoint_weight = 1.0f - centered_progress * centered_progress;
		g_screen_transition_drawing.state.initial_fade = 1.0f - midpoint_weight * midpoint_weight * k_transition_midpoint_dimming;
		// Draw the background, three pairs of turning layers and the moving rings.
		// Turning starts above 0.15 smoothed progress. A zero start time means unset.
		// The first pair accelerates for 1.1 times the delay before turning. Each later pair accelerates half a second
		// longer.
		screen_transition_draw_bitmap(background_tag, 0, rectangle, rectangle, 0, &g_color_argb_white->rgb, 1.0f, false, false, false, false, false, false);
		real second_alpha = fade * k_transition_second_layer_alpha, first_alpha = fade * k_transition_first_layer_alpha;
		for (long i = 0; i < k_transition_layer_pairs; ++i)
		{
			real phase = 0.0f;
			real started = g_screen_transition.state.threshold_time.value;
			if (started != 0.0f)
			{
				phase = screen_transition_get_game_time() - started < 0.0f ? 0.0f : screen_transition_get_game_time() - started;
				real acceleration_duration = (started - g_screen_transition.state.start.value) * k_transition_acceleration_scale +
					(real)i * k_transition_extra_seconds_per_pair;
				if (acceleration_duration > 0.0f)
				{
					if (acceleration_duration >= phase)
						phase = (real)pow((double)phase / (double)acceleration_duration, 2.0);
					else
						phase = (phase - acceleration_duration) / acceleration_duration * 2.0f + 1.0f;
				}
				else
					phase *= 2.0f;
			}
			real size = k_transition_initial_layer_size /
				(1.0f - g_screen_transition_drawing.state.progress * k_transition_layer_growth) /
				(1.0f + (real)i * g_screen_transition_drawing.state.progress * 2.0f);
			screen_transition_draw_rotating_layers(
				turning_layers_tag,
				0,
				first_alpha,
				(phase * k_transition_first_layer_angle) * ((real)i + 1.0f) * k_transition_angle_scale,
				size,
				1,
				second_alpha,
				(phase * k_transition_second_layer_angle) * ((real)i + 1.0f) * k_transition_angle_scale,
				size,
				false);
		}
		screen_transition_draw_bitmap(rings_tag, 0, sliding, rectangle, 0, &g_color_argb_white->rgb, 1.0f, false, true, false, false, false, false);
		// Blend the frame buffer into the picture and copy the result to the screen.
		// Draw the slide 14 pixels above center and the scrolling strips on screen only.
		// Zoom and blur the picture for the next frame.
		if (g_screen_transition_drawing.state.is_blur_enabled || g_screen_transition_drawing.state.is_distortion_enabled)
		{
			g_screen_transition_drawing.state.zoom_strength = 0.0f;
			g_screen_transition_drawing.state.is_blur_pass = 0;
			g_screen_transition_drawing.state.uses_warp_coordinates = g_screen_transition_drawing.state.is_distortion_enabled;
			g_screen_transition_drawing.state.output_target_index = g_screen_transition_drawing.state.primary_target_index;
			screen_quad_draw(screen_transition_distort_begin, 0, screen_transition_vertex, 0, 0);
			g_screen_transition_drawing.state.zoom_strength = 0.0f;
			g_screen_transition_drawing.state.is_blur_pass = 0;
			g_screen_transition_drawing.state.uses_warp_coordinates = 0;
			g_screen_transition_drawing.state.output_target_index = _render_target_frame_buffer;
			screen_quad_draw(screen_transition_copy_begin, 0, screen_transition_vertex, 0, 0);
			screen_transition_draw_bitmap(slide_tag, 0, 0, 0, k_transition_slide_y,
				&g_color_argb_white->rgb, fade, true, false, false, true, true, false);
			screen_transition_draw_scrolling_strips(strips_tag, fade);
			if (g_screen_transition_drawing.state.is_blur_enabled)
			{
				g_screen_transition_drawing.state.zoom_strength = 1.0f;
				g_screen_transition_drawing.state.is_blur_pass = 0;
				g_screen_transition_drawing.state.uses_warp_coordinates = 0;
				g_screen_transition_drawing.state.output_target_index = g_screen_transition_drawing.state.alternate_target_index;
				screen_quad_draw(screen_transition_copy_begin, 0, screen_transition_vertex, 0, 0);
				g_screen_transition_drawing.state.zoom_strength = 2.0f;
				g_screen_transition_drawing.state.is_blur_pass = 1;
				g_screen_transition_drawing.state.uses_warp_coordinates = 0;
				g_screen_transition_drawing.state.output_target_index = g_screen_transition_drawing.state.primary_target_index;
				screen_quad_draw(screen_transition_blur_begin, 0, screen_transition_vertex, 0, 0);
			}
		}
		active = g_screen_transition.state.running;
		g_screen_transition.state.first_frame = 0;
	}
	if (!g_screen_transition.state.progress_address && g_screen_transition_drawing.state.progress == 1.0f)
	{
		memset(&g_screen_transition.state, 0, sizeof(g_screen_transition.state));
		memset(g_screen_transition_drawing.data, 0, sizeof(g_screen_transition_drawing.data));
		return g_screen_transition.state.running;
	}
	return active;
}

byte g_simple_shadow_states_ready;
byte *g_object_shadow_light_settings;

// The macro repeats the sign test at each use to match the original's code.
#define object_shadow_absolute_value(value) ((value) >= 0.0f ? (value) : 0.0f - (value))

/* A projected shadow is drawn only if its scaled opacity exceeds this value. */
#define k_least_shadow_opacity 0.09f
#define k_minimum_shadow_radius 0.0002f
#define k_shadow_up_alignment_limit 0.9f
#define g_shadow_light (*(s_light_source_frame *)g_shadow_light_frame_data.data)
#define g_shadow_light_definition (*(s_light_settings *)g_shadow_light_definition_data.data)

// Tries to draw a root object's shadow. Returns true if its projection box passes the screen test,
// even if no shadow passes run. Projection uses the cached shadow direction.
// Creatures draw a round spot on a ground quad and always return false.
// @retail 0x32350
bool __stdcall object_shadow_render(long object_index, real input_alpha)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	bool result = false;
	real alpha = 0.0f;
	bool is_round;
	bool eligible = object_get_shadow_opacity(object_index, &alpha, &is_round);
	alpha *= input_alpha;
	if (eligible && object->parent_index == NONE && g_render_shadows_enabled)
	{
		bool is_first_person_unit;
		bool can_be_rendered = object_can_be_rendered(object_index, &is_first_person_unit);
		if (can_be_rendered)
		{
			if (!is_round)
			{
				real axial = object->bounds_radius > k_minimum_shadow_radius ? object->bounds_radius : k_minimum_shadow_radius;
				real radial = axial;
				s_lighting_record const *lighting = object_render_state_get_lighting(object_index);
				bool includes_children = object->object_type != _object_kind_vehicle;
				if (lighting && lighting->shadow_intensity > 0.0f)
				{
					alpha *= lighting->shadow_intensity;
					if (alpha > k_least_shadow_opacity)
					{
						// Fit a cylinder around the object and its attachments along the shadow direction.
						// The far distance comes to twice axial and the near distance to axial. Both add the larger
						// absolute horizontal component of the normalized direction.
						vector3f const *direction = &lighting->shadow_direction;
						object_shadow_bounds_extend(object_index, &object->bounds_center, direction, &radial, &axial);
						g_shadow_light.position = g_shadow_light.endpoint = object->bounds_center;
						g_shadow_light.forward = *direction;
						vector3f_normalize_get_length(&g_shadow_light.forward);
						real largest_horizontal_component =
							object_shadow_absolute_value(g_shadow_light.forward.i) > object_shadow_absolute_value(g_shadow_light.forward.j)
							? object_shadow_absolute_value(g_shadow_light.forward.i) : object_shadow_absolute_value(g_shadow_light.forward.j);
						real cylinder_length = axial * 2.0f;
						real far_distance = (cylinder_length + largest_horizontal_component) + axial;
						real near_distance = (cylinder_length + largest_horizontal_component);
						g_shadow_light_definition.cone.far_distance = far_distance - axial;
						g_shadow_light_definition.cone.near_distance = near_distance - axial;
						real cone_width = radial * 2.0f;
						g_shadow_light_definition.cone.width = cone_width;
						// Nearly parallel axes give a poor cross product for the light's up direction.
						if (fabs(dot3f_kij(&g_shadow_light.forward, g_real_math_left3d)) < k_shadow_up_alignment_limit)
							cross3f_staged(&g_shadow_light.forward, g_real_math_left3d, &g_shadow_light.up);
						else
							cross3f_staged(&g_shadow_light.forward, g_real_math_backward3d, &g_shadow_light.up);
						vector3f_normalize_get_length(&g_shadow_light.up);
						// The screen test box keeps the cone's width and height at the light's position.
						s_light_shape shape;
						light_shape_from_definition(&g_shadow_light_definition, &shape);
						light_shape_compute_extents((s_light_frame *)&g_shadow_light, &shape, &g_shadow_light_definition);
						s_oriented_box box;
						vector3f_assign(&box.half_extents, g_shadow_light_definition.cone.far_distance * 0.5f, shape.cone_render.width * 0.5f, shape.cone_render.height * 0.5f);
						box.matrix.forward = g_shadow_light.forward;
						cross3f_staged(&g_shadow_light.up, &g_shadow_light.forward, &box.matrix.left);
						box.matrix.up = g_shadow_light.up;
						// Position and endpoint coincide, so the box center lies half a length ahead.
						point3f point_behind_endpoint;
						point_offset_along_vector(&g_shadow_light.endpoint, &box.matrix.forward,
							0.0f - box.half_extents.i, &point_behind_endpoint);
						vector3f offset;
						vector3f_assign(&offset, g_shadow_light.position.x - point_behind_endpoint.x,
							g_shadow_light.position.y - point_behind_endpoint.y,
							g_shadow_light.position.z - point_behind_endpoint.z);
						point_offset_along_vector(&g_shadow_light.endpoint, &offset, 1.0f, &box.matrix.position);
						box.matrix.scale = 1.0f;
						bool visible = render_box_is_on_screen(&box);
						if (visible)
						{
							// What the shadow can fall on
							s_planar_camera projections[k_search_camera_limit];
							short projection_count;
							g_light_pass_active = 0;
							g_shadow_light.shadow_opacity = alpha;
							light_shape_build_projections((s_light_frame *)&g_shadow_light, &shape, projections, &projection_count);
							visibility_query_run(_visibility_query_shadow, 0, projections, projection_count, &box.matrix.position,
								(real)sqrt(box.half_extents.i * box.half_extents.i + box.half_extents.j * box.half_extents.j + box.half_extents.k * box.half_extents.k),
								&g_visibility_camera_query, false, 0, object->location.cluster_index);
							s_visibility_object_lists *lists = (s_visibility_object_lists *)&g_visibility_light_query;
							visibility_object_lists_update_flags(lists, object_index, false, 0);
							visible_geometry_collect(includes_children);
							visible_entries_mark_parts();
							g_render_view_storage.is_rendering_light = 1;
							g_render_view_storage.flags = 0;
							short cluster_count = g_visibility_light_query.lists[_visibility_list_clusters]->count;
							if (cluster_count > 0)
							{
								g_object_shadow_light_settings = g_shadow_light_definition_data.data;
								// The constants of this light, then the pass of the caster and that of the receivers
								g_render_view_storage.flags = (1 << _view_light_casts_shadow_bit) | (1 << _view_light_is_object_shadow_bit);
								light_pass_flag_set(_view_light_uses_full_shadow_map_bit, false);
								light_begin_rendering(NONE, (s_light_frame_view *)&g_shadow_light, (s_light_shape_view *)&shape,
									(s_light_projection_definition *)&g_shadow_light_definition, 1.0f, true, 1.0f);
								light_shadow_set_constants((s_light_frame_view const *)&g_shadow_light, (s_light_shape_view const *)&shape, (s_light_projection_definition const *)&g_shadow_light_definition);
								g_shader_input_state.shadow_opacity = alpha;
								render_queues_build(_depth_layer_none);
								dword caster_modes = g_render_queues.groups[_render_queue_shadow_casters].flags;
								dword lit_modes = g_render_queues.groups[_render_queue_lit].flags;
								// Both queues must ask for their mode. The double negatives stand to match the original's code.
								if (!(bool)((~(caster_modes >> _render_mode_shadow_casters)) & 1) && !(bool)((~(lit_modes >> _render_mode_shadow_receivers)) & 1))
								{
									render_mode_draw_configured(_render_mode_shadow_casters);
									shadow_map_blur();
									draw_render_mode(_render_mode_shadow_receivers);
								}
								light_pass_end();
							}
							g_render_view_storage.is_rendering_light = 0;
							g_render_view_storage.flags = 0;
							result = true;
						}
					}
				}
				g_object_shadow_round_setup_due = 1;
				g_simple_shadow_states_ready = 0;
			}
			else
			{
				if (g_object_shadow_round_setup_due)
				{
					if (simple_shadow_begin())
					{
						g_simple_shadow_states_ready = 1;
						g_object_shadow_round_setup_due = 0;
					}
					else
						g_simple_shadow_states_ready = 0;
				}
				if (g_simple_shadow_states_ready)
					shadow_draw_ground_quad(object_index, alpha);
			}
		}
	}
	return result;
}
