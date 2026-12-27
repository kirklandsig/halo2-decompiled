// @flags /O2 /arch:SSE /Gr
/* Draws a frame from its views down to the passes that cover a whole view: the fog by depth and in
   drifting sheets, the brightness curve, the screen transition, the picture around the crosshair and copies
   between render targets. It also holds the light that the structure's light samples give to objects.
   Start at draw_all_views for the frame. render_player_view calls render_world_view, at the end, for the scene.
   A render target is the picture a pass writes. screen_quad_draw draws a rectangle on it.
   exposure_update adjusts the brightness curve and depth_ramp_set_pixel_shader turns distance into a fade.
   For object lighting, light_transfer_light_object samples the level's light at model nodes and caches it by region.
   A region is a part of a model. Its nodes give the positions and orientations of its moving pieces.
   draw_all_views also resets the frame memory pool. Other helpers handle vectors and texture addresses. */

#include "angles.h"
#include "depth_ramp.h"
#include "pixel_shader_words.h"
#include "bitmap_pixels.h"
#include "fog_state.h"
#include "render_model_tag.h"
#include "render_model_matrix_set.h"
#include "render_geometry.h"
#include "structure_geometry.h"
#include "bitmap_sequences.h"
#include "effect_beam_shader.h"
#include "visible_cluster_mask.h"
#include "render_globals_definition.h"
#include "player_datum.h"
#include "object_datum.h"
#include "render_state_cache.h"
#include "timed_effect.h"
#include "beam_shader_inputs.h"
#include "screen_transition_drawing.h"
#include "shader_cache_block.h"
#include "visibility_test_storage.h"
#include "saved_frames_storage.h"
#include "projection_storage.h"
#include "vector_products.h"
#include "axis_rotation_matrix.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "split_screen_detail.h"
#include "camera_storage.h"
#include "render_frame_views.h"
#include "frame_storage.h"
#include "shader_input_state.h"
#include "animated_light_sample.h"
#include "globals.h"
#include "lightmap_object_lookup.h"
#include <xmmintrin.h>
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "sampler_state.h"
#include "geometry_cache.h"
#include "window_channels.h"
#include "layout_checks.h"

#include "record_pool.h"
#include "view_projection_and_weather.h"
#include "render_visibility_lists.h"
#include "structure_cluster_portals.h"
#include "fog_view_state.h"
#include "camera_effects.h"
#include "local_player_lookup.h"
#include "shader_external_vector.h"
#include "object_camera.h"
#include "scenario_named_objects.h"
#include "fullscreen_passes.h"
#include "hs_game_evaluators.h"
#include "cutscene_state.h"
#include "render_filters_and_visibility.h"
#include "matrix4x3.h"
#include "object_render_cache.h"
#include "render_device.h"
#include "render_single_views.h"
#include "havok_memory_pools.h"
#include "render_lights_shadows_sky.h"
#include "selected_source_pass.h"
#include "flexible_surface.h"
#include "color_packing.h"
#include "new_hud_anchors.h"
#include "hud_widgets.h"
#include "render_pass_states.h"
#include "matrix_products.h"
#include "spherical_harmonics.h"
#include "object_lighting_cache.h"
#include "dynamic_lights.h"
#include "movie_player.h"
#include "bink_frame_display.h"
#include "hud_prompts_and_item_messages.h"
#include "window_manager.h"
#include "screen_quad_parameters.h"
#include "depth_of_field_layers.h"
#include "vertex_inputs.h"
#include "object_drawing_state.h"
#include "vector_magnitudes.h"
#include "render_depth_state.h"
#include "port_differences.h"

#define k_real_epsilon 0.0001f
#define k_default_ambient_intensity 0.09f
#define k_default_primary_intensity 0.12f
#define k_default_secondary_intensity 0.09f
#define k_default_direction_length 0.4f
#define k_default_shadow_intensity 0.4f
#define k_default_light_elevation_radians -1.2566370964050293
#define k_screen_width_real 640.0f
#define k_screen_height_real 480.0f
#define k_screen_center_x 320.0f
#define k_screen_center_y 240.0f
#define k_exposure_sample_width 64
#define k_exposure_sample_width_real 64.0f
#define k_exposure_sample_height_real 48.0f
#define k_exposure_histogram_bin_count 256
#define k_exposure_update_frame_mask 7
#define k_exposure_range_blend 0.16f
#define k_exposure_maximum_bin_real 255.0f
#define k_exposure_highlight_fraction 0.01f
#define k_exposure_minimum_high 0.7f
#define k_exposure_previous_average_weight 0.8f
#define k_exposure_current_average_weight 0.2f
#define k_exposure_gamma_gain 0.8f
#define k_exposure_reset_high 0.75f
#define k_exposure_reset_average 0.4f
#define k_unused_render_frame_value 98304.0f
#define k_exposure_curve_format 0x06610629
#define k_crosshair_capture_size 64.0f
#define k_object_camera_initialized_flag 1
#define k_transition_zoom_fraction_step 0.25f
#define k_nibble_mask 0xf
#define k_light_transfer_max_detail_level 5
#define k_light_transfer_node_block_reals 160
#define k_light_transfer_group_reals 16
// Each group starts with RGB and a spare slot, then one column of changes per weight for each color.
#define k_light_transfer_color_channels 3
#define k_light_transfer_base_reals 4
#define LIGHT_TRANSFER_GROUP_STRIDE(columns) ((columns) * k_light_transfer_color_channels + k_light_transfer_base_reals)
#define k_light_transfer_direction_scale 0.8f
#define k_light_transfer_shader_z 10200.5f
#define k_light_transfer_shader_w 0.00392549f
#define k_node_matrix_real_count 12

enum
{
	k_nibble_table_size = 16,
	k_light_transfer_object_limit = 24,
	k_light_transfer_max_nodes_per_region = 2,
	k_light_transfer_values_per_vertex = 5,
	k_light_transfer_packed_vertex_bytes = 10,
	k_light_transfer_float_vertex_bytes = 20,
	k_spherical_harmonics_order = 3,
	k_light_transfer_coefficient_capacity = 16, /* Space for up to four bands per color. */
	k_fog_register_count = 6,
	k_exposure_sample_height = 48,
	k_exposure_histogram_max_bin = 255,
	k_exposure_curve_size = 64,
	k_exposure_curve_stride = k_exposure_histogram_bin_count / k_exposure_curve_size,
	k_world_view_clear_request = 2,  /* Activation tests only whether the request is nonzero. */
	k_light_direction_register = -28,
	k_light_transfer_constants_register = -27,
	k_light_coefficients_register = -26,
	k_fog_first_register = -84,
	k_screen_quad_max_attribute = 15,
	k_screen_quad_corner_count = 4,
	k_radial_grid_columns = 20,
	k_radial_grid_rows = 30,
	k_transition_alternate_blend_op = 0xf006,
};

// A depth ramp maps a span of scene depths to a fade from zero to one.
#define k_depth_ramp_units 65536.0f
#define k_depth_ramp_near_scale 256.0f
#define k_depth_ramp_slope_scale 256.0f
#define k_depth_ramp_near_inverse_scale 0.00390625f
#define k_depth_ramp_sprite_slope_limit 512.0f
#define k_depth_ramp_fog_slope_limit 64.0f
#define k_depth_ramp_sheet_slope_limit 128.0f
#define k_depth_ramp_weather_slope_limit 128.0f

// Stage zero splits depth between the two vertex colors. The near range uses both instead of texture alpha.
enum
{
	k_depth_ramp_fraction_bits = 8,
	k_depth_ramp_fraction_mask = 0xff,
	k_depth_ramp_byte_maximum = 255
};

enum e_depth_ramp_mode
{
	_depth_ramp_sprites = 0,
	_depth_ramp_layered_fog = 1,
	_depth_ramp_fog_sheets = 2,
	_depth_ramp_weather = 3,
};

enum e_exposure_mode
{
	_exposure_mode_reset = 0,
	_exposure_mode_table = 1,
	_exposure_mode_texture = 2,
	_exposure_mode_measure_only = 3,
};

enum
{
	_depth_mode_off = 0,
	_cull_mode_none = 0,
};

// Resets the context a model is drawn with: no object, no function source, a default light from above.
// @retail 0x2c3b0
void render_context_initialize(s_shader_input_context *context)
{
	s_lighting_record *light = &context->lighting;
	context->object_index = NONE;
	context->node_matrices_index = NONE;
	context->tint_count = 0;
	context->read_function_value = NULL;
	context->overlay_opacity = 0;
	context->camouflage = 0;
	light->ambient_color_vector.i = k_default_ambient_intensity;
	light->primary_color_vector.i = k_default_primary_intensity;
	light->secondary_color_vector.i = k_default_secondary_intensity;
	light->ambient_color_vector.j = k_default_ambient_intensity;
	light->primary_color_vector.j = k_default_primary_intensity;
	light->secondary_color_vector.j = k_default_secondary_intensity;
	light->ambient_color_vector.k = k_default_ambient_intensity;
	light->primary_color_vector.k = k_default_primary_intensity;
	light->secondary_color_vector.k = k_default_secondary_intensity;
	context->lighting.direction_length = k_default_direction_length;
	context->lighting.shadow_intensity = k_default_shadow_intensity;
	light->primary_direction.i = (real)(cos(0.0) * cos(k_default_light_elevation_radians));
	light->primary_direction.j = (real)(sin(0.0) * cos(k_default_light_elevation_radians));
	light->primary_direction.k = (real)sin(k_default_light_elevation_radians);
	vector3f const *direction = &light->primary_direction;
	vector3f *negative = &light->secondary_direction;
	negative->i = 0.0f - direction->i;
	negative->j = 0.0f - direction->j;
	negative->k = 0.0f - direction->k;
	light->shadow_direction = light->primary_direction;
	context->lighting.unused_lighting_value = NONE;
}

// The frame camera supplies the drawing projection. The visibility camera can have a shorter far distance.
CHECK_LAYOUT(sizeof(s_render_frame_view) - offsetof(s_render_frame_view, histogram_range) == sizeof(s_exposure_state));

void render_world_view(s_camera_storage const *visibility_camera, long cluster, long view_index,
	s_camera_storage const *frame_camera, bool is_object_camera, long leaf, bool invalid, box2f const *clip_rectangle,
	long view_mode, long local_user_index, long controller_index, byte sky_has_render_model, long sky_index,
	byte const *fog_state, bool unused_view_flag, long unused_view_word, s_exposure_state *exposure,
	long unused_effect_flag, s_screen_fade_result const *screen_fade);
extern long g_render_cache_view_index, g_render_last_cluster_indices[k_render_view_limit],
	g_render_last_leaf_indices[k_render_view_limit];

// Draws the world for a player or an object camera if the vertical field of view exceeds 0.0001 radians.
// Finds the cluster (the region of the level around the camera), sky and fog and evaluates the local player's screen fade.
// Fog can shorten the far distance.
// @retail 0x2b790
void render_player_view(s_render_frame_view *view, bool is_object_camera)
{
	struct location_indices
	{
		long cluster, leaf;
		bool invalid;
		long controller_index;
	} location;
	s_screen_fade_result screen_fade;
	memcpy(&screen_fade.color, g_color_argb_black, sizeof(screen_fade.color));
	location.controller_index = NONE;
	screen_fade.amount = 0.0f;
	screen_fade.type = (int)_screen_flash_off;
	g_render_cache_view_index = view->view_index;
	location.cluster = g_render_last_cluster_indices[view->view_index];
	location.leaf = g_render_last_leaf_indices[view->view_index];
	if (camera_find_cluster(&view->camera.position, &location.cluster, &location.leaf))
	{
		g_render_last_cluster_indices[view->view_index] = location.cluster;
		g_render_last_leaf_indices[view->view_index] = location.leaf;
		location.invalid = false;
	}
	else
		location.invalid = true;
	// The union reuses the sky color's space for the four clip bounds once copied into the fog, to match the original's code.
	union
	{
		vector3f color;
		real bounds[4];
	} sky_and_clip_bounds;
	// The sky lookup treats both the white default and the fog background as RGB vectors.
	sky_and_clip_bounds.color = *(vector3f const *)&g_color_argb_white->rgb;
	bool sky_has_clear_color = false;
	long sky_index;
	byte sky_has_render_model = cluster_get_sky(location.cluster, &sky_index, &sky_and_clip_bounds.color,
		&sky_has_clear_color);
	byte fog_state[sizeof(s_fog_state)];
	fog_state_compute_for_view(location.cluster, fog_state, &view->camera.position, &view->camera.forward, sky_has_render_model, true);
	if (sky_has_clear_color)
		*(vector3f *)&((s_fog_state *)fog_state)->background_color = sky_and_clip_bounds.color;
	if (((s_fog_state *)fog_state)->has_far_clip)
	{
		real distance = ((s_fog_state *)fog_state)->far_clip_distance;
		if (view->camera.far_distance > distance && distance > view->camera.near_distance)
			view->camera.far_distance = distance;
	}
	// The viewport is an s_camera_storage with no added fields.
	render_camera_get_clip_bounds((s_render_camera_viewport const *)&view->camera, sky_and_clip_bounds.bounds);
	if (view->local_player_index != NONE)
	{
		long player = player_get_index(view->local_player_index);
		location.controller_index = PLAYER_DATUM_AT(player)->controller_index;
		screen_fade_evaluate(view->local_player_index, &screen_fade);
	}
	// The exposure record begins with the two brightness ranges and runs to the end of the view.
	double const minimum_view_angle = 0.0001;
	if (view->camera.angle > (real)minimum_view_angle)
		render_world_view(&view->camera, location.cluster, view->view_index,
			&view->frame_camera, is_object_camera, location.leaf, location.invalid, (box2f const *)sky_and_clip_bounds.bounds,
			_view_mode_screen, view->local_player_index,
			location.controller_index, sky_has_render_model, sky_index, fog_state,
			false, NONE, (s_exposure_state *)view->histogram_range, 0, &screen_fade);
}

long render_target_get_screen_copy(void);
s_render_frame_view g_render_object_camera_player_view;
dword g_render_object_camera_view_initialized;

/* The renderer sees the camera as an array of longs. These fields follow s_object_camera
   in object_camera.cpp, where scripts set the angle in degrees. */
struct s_object_camera_view
{
	long object_index;
	char name[k_scenario_object_name_length];
	long marker_name; /* The attachment point on the object that supplies the view. */
	real field_of_view_degrees;
	bool missing_marker;
	bool multiple_markers;
	byte padding[2];
};
CHECK_SIZE(s_object_camera_view, sizeof(g_object_camera));
CHECK_OFFSET(s_object_camera_view, marker_name, 0x24);
CHECK_OFFSET(s_object_camera_view, field_of_view_degrees, 0x28);
CHECK_OFFSET(s_object_camera_view, missing_marker, 0x2c);
CHECK_OFFSET(s_object_camera_view, multiple_markers, 0x2d);

// Requests the object camera view and returns true if a player view has a valid object camera transform.
// Copies the screen to an available target unless the object camera replaces the player view. Only the first valid
// view supplies the camera defaults. Outside a cutscene the camera is cleared afterward, so it must be set again each
// frame.
// @retail 0x25820
bool render_object_camera_view(s_render_frame_view const *source)
{
	bool result = false;
	transform4x3f matrix;
	if (!source->is_interface_view && object_camera_get_transform(&matrix))
	{
		result = true;
		if (!(g_render_object_camera_view_initialized & k_object_camera_initialized_flag))
		{
			g_render_object_camera_view_initialized |= k_object_camera_initialized_flag;
			g_render_object_camera_player_view = *source;
		}
		g_render_object_camera_player_view.camera.position = matrix.position;
		g_render_object_camera_player_view.camera.forward = matrix.forward;
		g_render_object_camera_player_view.local_player_index = NONE;
		g_render_object_camera_player_view.camera.up = matrix.up;
		real field_of_view_degrees = ((s_object_camera_view const *)g_object_camera)->field_of_view_degrees;
		if (field_of_view_degrees != 0.0f)
			g_render_object_camera_player_view.camera.angle = field_of_view_degrees * k_radians_per_degree;
		memcpy(&g_render_object_camera_player_view.frame_camera, &g_render_object_camera_player_view.camera,
			sizeof(g_render_object_camera_player_view.frame_camera));
		render_player_view(&g_render_object_camera_player_view, true);
		if (!g_object_camera_replaces_view)
		{
			long target = render_target_get_screen_copy();
			if (target != NONE)
				render_target_copy_screen(target, true);
		}
	}
	if (!g_cutscene_globals || !g_cutscene_globals->is_playing)
	{
		memset(g_object_camera, 0, sizeof(g_object_camera));
		((s_object_camera_view *)g_object_camera)->object_index = NONE;
		g_object_camera_replaces_view = false;
	}
	return result;
}

#include "render_memory.h"

// Returns the world position of a node that a section of the object model is attached to, or null.
// @retail 0x23600
point3f *object_section_get_node_position(
	long render_model_index, byte const *section_indices, long region_index, long object_index, long node_index)
{
	point3f *result = NULL;
	if (render_model_index != NONE)
	{
		s_render_model_tag_view *definition = (s_render_model_tag_view *)g_tag_instances[render_model_index & k_tag_index_mask].bytes;
		s_model_section_record *section = &definition->sections[section_indices[region_index]];
		if (geometry_cache_block_acquire(&section->block, k_geometry_block_read_and_wait))
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			// The section extends the common draw geometry with a map from section nodes to object nodes.
			byte *nodes = ((s_render_model_section_geometry *)section->geometry)->nodes;
			transform4x3f *matrices = (transform4x3f *)((byte *)object + object->node_matrices_offset);
			result = &matrices[nodes[node_index]].position;
		}
	}
	return result;
}

byte g_interleave_nibble_expansion_table[k_nibble_table_size] = { 0, 1, 4, 5, 16, 17, 20, 21, 64, 65, 68, 69, 80, 81, 84, 85 };

/* Each lit object has one handle into render memory. For each model region, data_offset
   gives the lighting offset in reals and data_count the number of nodes, at most two.
   Only static samples replace the stored light direction. */
struct s_light_transfer_entry
{
	long object_index;
	short detail_level;
	byte unknown06[2];
	long data_handle;
	long data_offset[k_model_region_limit];
	byte data_count[k_model_region_limit];
	vector3f light_direction;
};
CHECK_OFFSET(s_light_transfer_entry, detail_level, 4);
CHECK_OFFSET(s_light_transfer_entry, light_direction, 0x5c);
CHECK_SIZE(s_light_transfer_entry, 0x68);

/* The coefficient and vertex stream views share the same model data. Each group has a
   base color and one change per column for each color channel. */
struct s_light_transfer_section
{
	long section_index;
	long first_value_offset;
};

struct s_light_transfer_level
{
	long offset; /* First coefficient for this detail level, in reals. */
	long count;
	s_light_transfer_section *entries;
};

struct s_coefficient_layout
{
	short order, groups, columns;
	byte unknown06[0xe];
	long level_count;
	s_light_transfer_level const *levels;
	long unknown1c;
	real const *data;
};
CHECK_SIZE(s_coefficient_layout, 0x24);
CHECK_OFFSET(s_coefficient_layout, groups, 2);
CHECK_OFFSET(s_coefficient_layout, columns, 4);
CHECK_OFFSET(s_coefficient_layout, level_count, offsetof(s_light_transfer_definition, count));
CHECK_OFFSET(s_coefficient_layout, levels, offsetof(s_light_transfer_definition, groups));

struct s_light_transfer_entry g_light_transfer_objects[k_light_transfer_object_limit];
long g_light_transfer_entry_count;
real g_light_samples_update_time, g_light_samples_phase;

/* Returns true if the loaded structure has baked lighting with a bitmap and a matching checksum.
   The caller checks the sample count separately. */
static inline bool structure_has_matching_samples(void)
{
	s_lightmap_tag_view const *structure = g_level_baked_lighting;
	return structure && structure->count > 0 && g_loaded_level_section &&
		structure->lighting->bitmap_tag_index != NONE &&
		structure->lighting->checksum == g_loaded_level_section->checksum;
}

// Clears the list of lit objects and rotates each light sample by its angle for this frame.
// A positive cycle length makes objects using these samples share the current light coefficients.
// A single sample supplies it directly. Otherwise the phase selects two adjacent samples to blend.
// @retail 0x22850
void light_samples_update(void)
{
	for (long entry_index = 0; entry_index < (int)k_light_transfer_object_limit; ++entry_index)
	{
		s_light_transfer_entry *entry = &g_light_transfer_objects[entry_index];
		entry->data_handle = NONE;
		entry->detail_level = NONE;
		entry->object_index = NONE;
		memset(entry->data_offset, 0, sizeof(entry->data_offset));
		memset(entry->data_count, 0, sizeof(entry->data_count));
	}
	g_light_transfer_entry_count = 0;
	if (!structure_has_matching_samples())
		return;
	s_level_lightmap const *source = g_level_baked_lighting->lighting;
	long count = source->samples.count;
	if (count <= 0)
		return;
	// Turn each sample's lighting around its own axis.
	for (long i = 0; i < count; ++i)
	{
		s_structure_light_sample *sample = &source->samples.entries[i];
		if (sample->angle != 0.0f)
		{
			matrix3x3 rotation;
			axis_rotation_from_sine_cosine(&sample->axis, sinf(sample->angle), cosf(sample->angle), &rotation);
			real result[k_light_sample_coefficient_count];
			// The rotation argument holds the three axes of the matrix as nine consecutive reals.
			spherical_harmonics_rotate(result, (real const *)&rotation, sample->red, (int)k_spherical_harmonics_order);
			memcpy(sample->red, result, sizeof(result));
			spherical_harmonics_rotate(result, (real const *)&rotation, sample->green, (int)k_spherical_harmonics_order);
			memcpy(sample->green, result, sizeof(result));
			spherical_harmonics_rotate(result, (real const *)&rotation, sample->blue, (int)k_spherical_harmonics_order);
			memcpy(sample->blue, result, sizeof(result));
		}
	}
	// With a positive cycle length, all positions share the same lighting.
	// The byte offset preserves the second load of the cycle length for the division below.
	if (*(real const *)((byte *)g_level_baked_lighting + (long)offsetof(s_lightmap_tag_view, sample_cycle_length)) > 0.0f)
	{
		real previous = g_light_samples_update_time;
		g_light_samples_update_time = (real)g_frame_parameters.time;
		real phase = (g_light_samples_update_time - previous) / g_level_baked_lighting->sample_cycle_length + g_light_samples_phase;
		phase -= (long)phase;
		g_light_samples_animated = true;
		g_light_samples_phase = phase;
		if (g_light_samples_phase < 0.0f)
			g_light_samples_phase = 0.0f;
		if (count == 1)
		{
			s_structure_light_sample const *samples = source->samples.entries;
			memcpy(g_animated_light_sample.red, samples->red, sizeof(g_animated_light_sample.red));
			memcpy(g_animated_light_sample.green, samples->green, sizeof(g_animated_light_sample.green));
			memcpy(g_animated_light_sample.blue, samples->blue, sizeof(g_animated_light_sample.blue));
		}
		else
		{
			// Blend the two samples on either side of the current phase.
			real step = 1.0f / (count - 1);
			long index = (long)(g_light_samples_phase / step);
			real fraction = (g_light_samples_phase - index * step) / step;
			s_structure_light_sample const *first = &source->samples.entries[index];
			s_structure_light_sample const *second = &source->samples.entries[index + 1];
			spherical_harmonics_interpolate(first->red, second->red, (int)k_spherical_harmonics_order, fraction, g_animated_light_sample.red);
			spherical_harmonics_interpolate(first->green, second->green, (int)k_spherical_harmonics_order, fraction, g_animated_light_sample.green);
			spherical_harmonics_interpolate(first->blue, second->blue, (int)k_spherical_harmonics_order, fraction, g_animated_light_sample.blue);
		}
	}
	else
		g_light_samples_animated = false;
}

s_render_memory_arena g_render_memory_arena;

extern long g_render_split_screen_layout, g_render_player_view_count, g_render_active_frame_mode;

// Resets render memory and draws the frame's player and interface views. Each view selects its own kind.
// The mode argument applies to the whole frame. Drawing can change the source views' far distances and exposure.
// If the physics scratch pool is in use, drawing releases both overflow pools and restores only the scratch pool.
// @retail 0x2b5d0
void draw_all_views(long mode, long count, long players, long layout, s_render_frame_view const *source)
{
	bool restore = g_havok_scratch_pool != 0;
	if (restore)
		havok_overflow_pools_dispose();
	s_render_frame_parameters parameters;
	++g_render_frame_number;
	g_render_player_view_count = players;
	g_render_split_screen_layout = layout;
	g_render_memory_arena.workspace.size = 0;
	g_render_memory_arena.unused_frame_count = 0;
	g_render_memory_arena.unused_frame_value = 0;
	memset(g_visible_cluster_mask.bits, 0, sizeof(g_visible_cluster_mask.bits));
	g_render_active_frame_mode = mode;
	// The last real of the frame state is set each frame and never read.
	*(real *)&g_render_memory_arena.frame_state_bytes[(long)sizeof(g_render_memory_arena.frame_state_bytes) -
		(long)sizeof(real)] = k_unused_render_frame_value;
	memset(&parameters, 0, sizeof(parameters));
	parameters.mode = mode;
	parameters.time = g_render_time;
	frame_apply_parameters(&parameters);
	// The window manager stores the index as four bytes.
	*(long *)g_window_manager.render_window_index = NONE;
	for (long i = 0; i < count; i++)
	{
		// Drawing can shorten the far distance and update the player's exposure in place.
		s_render_frame_view *view = (s_render_frame_view *)source + i;
		if (!view->is_interface_view)
		{
			if (!render_object_camera_view(view) || !g_object_camera_replaces_view)
			{
				visibility_slots_begin_view(view->view_index);
				render_player_view(view, false);
				g_visibility_test_storage.view_index = NONE;
				g_shader_input_state.last_view_forward = g_render_view_storage.camera.forward;
			}
		}
		else
			render_interface_view(view);
	}
	saved_screen_fade_draw();
	render_device_unbind_resources();
	if (restore)
		havok_scratch_pool_initialize();
	g_render_active_frame_mode = 0;  // No frame is active (k_no_active_frame in render_single_views.cpp).
}

// Clears the render memory, which is handed out in pieces during a frame, and its counts.
// @retail 0x1d660
void render_memory_initialize(void)
{
	g_render_memory_arena.workspace.size = 0;
	g_render_memory_arena.unused_frame_count = 0;
	memset(g_render_memory_arena.workspace.data, 0, sizeof(g_render_memory_arena.workspace.data));
	g_render_memory_arena.unused_initial_active = false;
	g_render_memory_arena.unused_initial_value_a = 0;
	g_render_memory_arena.unused_frame_value = 0;
	g_render_memory_arena.unused_initial_value_b = 0;
	g_render_memory_arena.unused_initial_record_count = 0;
	memset(g_render_memory_arena.unused_initial_records, 0, sizeof(g_render_memory_arena.unused_initial_records));
	g_render_memory_arena.initialized = true;
}

// Gives each region its offset and its number of lit nodes, at most two, and returns the total.
// @retail 0x23540
long light_transfer_set_region_offsets(
	short count,
	s_render_model_matrix_set const *matrix_set,
	s_light_transfer_entry *entry,
	long reals_per_node)
{
	long total = 0;
	for (long i = 0; i < count; i++)
	{
		entry->data_offset[i] = total * reals_per_node;
		// The second short holds an unsigned count, as in light_transfer_light_object.
		long node_count = (word)matrix_set->region_matrix_ranges[i][1];
		if (node_count > k_light_transfer_max_nodes_per_region)
			node_count = k_light_transfer_max_nodes_per_region;
		total += node_count;
		entry->data_count[i] = (byte)node_count;
	}
	return total;
}

// Builds a transform with scale 1 from three rows of four numbers.
// @retail 0x235a0
void transform_from_matrix_rows(
	real const *source,
	transform4x3f *matrix)
{
	matrix->forward.i = source[0];
	matrix->left.i = source[1];
	matrix->up.i = source[2];
	matrix->position.x = source[3];
	matrix->forward.j = source[4];
	matrix->left.j = source[5];
	matrix->up.j = source[6];
	matrix->position.y = source[7];
	matrix->forward.k = source[8];
	matrix->left.k = source[9];
	matrix->up.k = source[10];
	matrix->position.z = source[11];
	matrix->scale = 1.0f;
}

// Returns the squared distance between two points.
// @retail 0x24550
real distance_sq3f(
	point3f const *first,
	point3f const *second)
{
	vector3f delta;
	delta.i = second->x - first->x;
	delta.j = second->y - first->y;
	delta.k = second->z - first->z;
	real sum = delta.k * delta.k;
	sum += delta.i * delta.i;
	sum += delta.j * delta.j;
	return sum;
}

// Returns the length of a vector.
// The definition is inline to match the code of its callers in the original.
// @retail 0x24590
inline real magnitude3d(
	vector3f const *vector)
{
	return (real)sqrt(vector->i*vector->i + vector->j*vector->j + vector->k*vector->k);
}

// Interleaves the bits of two words, the first in the odd places, to address a swizzled texture.
// In this layout the row and column bits alternate in the pixel address.
// @retail 0x24e50
dword interleave_word_bits(
	word odd_bits,
	word even_bits)
{
	return
		((((((((g_interleave_nibble_expansion_table[odd_bits >> 12] << 1 |
			g_interleave_nibble_expansion_table[even_bits >> 12]) << 7 |
			g_interleave_nibble_expansion_table[(odd_bits >> 8) & k_nibble_mask]) << 1 |
			g_interleave_nibble_expansion_table[(even_bits >> 8) & k_nibble_mask]) << 7 |
			g_interleave_nibble_expansion_table[(odd_bits >> 4) & k_nibble_mask]) << 1 |
			g_interleave_nibble_expansion_table[(even_bits >> 4) & k_nibble_mask]) << 7 |
			g_interleave_nibble_expansion_table[odd_bits & k_nibble_mask]) << 1) |
			g_interleave_nibble_expansion_table[even_bits & k_nibble_mask]);
}

// Counts one more pixel at this brightness.
__inline void histogram_add(
	real *histogram,
	byte const &index)
{
	histogram[index] += 1.0f;
}

// Counts how often each of the 256 brightness values occurs in a picture of 64 by 48 pixels.
// @retail 0x24a70
void exposure_histogram_count_pixels(
	real *histogram,
	dword const *pixels,
	word stride)
{
	memset(histogram, 0, k_exposure_histogram_bin_count * sizeof(real));
	long y = k_exposure_sample_height;
	do
	{
		for (long x = 0; x < k_exposure_sample_width; x++)
			histogram_add(histogram, (byte)*pixels++);
		pixels += stride - k_exposure_sample_width;
	} while (--y);
}

// Divides the 256 entries of the histogram by their sum.
// @retail 0x24b80
void exposure_histogram_normalize(
	real *histogram)
{
	real total = 0.0f;
	for (long i = 0; i < k_exposure_histogram_bin_count; i++)
		total += histogram[i];
	if (total != 0.0f)
	{
		real inverse = 1.0f / total;
		for (long i = 0; i < k_exposure_histogram_bin_count; i++)
			histogram[i] *= inverse;
	}
}

/* Gives the depth (out[2]) and the depth without perspective (out[3]) of a point at the given distance,
   each from 0 to 16777215, the range of the 24 bit depth buffer. */
__inline void clip_depth_terms(
	real *out,
	real distance)
{
	real scale;
	real depth;
	real linear_depth;

	scale = g_render_clip_distances.hi / (g_render_clip_distances.hi - g_render_clip_distances.lo);
	depth = (scale * distance - g_render_clip_distances.lo * scale) / distance * k_maximum_depth;
	if (0.0f > depth)
		depth = 0.0f;
	else if (depth > k_maximum_depth)
		depth = k_maximum_depth;
	out[2] = depth;

	linear_depth = distance / g_render_clip_distances.hi;
	linear_depth = linear_depth * k_maximum_depth;
	if (0.0f > linear_depth)
		linear_depth = 0.0f;
	else if (linear_depth > k_maximum_depth)
		linear_depth = k_maximum_depth;
	out[3] = linear_depth;
}

// Maps the view onto a 64 by 48 brightness image and returns true for position or the first texture.
// Both components of t run from 0 to 1 within bounds (left, right, top, bottom).
// In screen_quad_draw callbacks, mode 0 asks for position and modes 1 to 4 for texture
// coordinates. This callback returns false for every other request.
// @retail 0x24860
bool __stdcall exposure_sample_vertex(
	long mode,
	real const *bounds,
	real const *t,
	real *out,
	long unused)
{
	switch (mode)
	{
		case _screen_quad_position:
			out[0] = t[0] * k_exposure_sample_width_real;
			out[1] = t[1] * k_exposure_sample_height_real;
			clip_depth_terms(out, 1.0f);
			return true;
		case _screen_quad_first_texture:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			out[2] = 0.0f;
			out[3] = 1.0f;
			return true;
		default:
			return false;
	}
}

// Returns true when it supplies the position or first texture coordinate of a point in the rectangle.
// The rectangle and grid draws use this callback when the caller supplies none.
// @retail 0x254c0
bool __stdcall screen_quad_default_vertex(
	long mode,
	real const *bounds,
	real const *t,
	real *out,
	long unused)
{
	switch (mode)
	{
		case _screen_quad_position:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			clip_depth_terms(out, 1.0f);
			return true;
		case _screen_quad_first_texture:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			out[2] = 0.0f;
			out[3] = 1.0f;
			return true;
		default:
			return false;
	}
}

real g_fullscreen_pass_depth;
extern real g_render_far_depth;

#include "layered_fog.h"

// Returns true when it supplies a corner's position or one of the four fog layer texture attributes.
// The second and third texture attributes map depth to the two fog layers.
// @retail 0x26710
bool __stdcall fog_layers_vertex(long mode, real const *bounds, real const *t, real *out, long unused)
{
	/* The addresses are taken to match the original's code. */
	(void)&mode;
	(void)&bounds;
	(void)&t;
	(void)&out;
	(void)&unused;
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	switch (mode)
	{
	case _screen_quad_position:
		screen_quad_get_vertex_position(bounds, t, out, g_fullscreen_pass_depth);
		break;
	case _screen_quad_second_texture:
		{
			real span = g_frame_storage.first_layer_end - g_frame_storage.first_layer_start;
			real scale = 1.0f / (k_real_epsilon > span ? k_real_epsilon : span);
			out[0] = g_frame_storage.camera.far_distance * scale;
			out[1] = 0.0f;
			out[2] = 0.0f - g_frame_storage.first_layer_start * scale;
			out[3] = 0.0f;
			break;
		}
	case _screen_quad_third_texture:
		{
			real span = g_frame_storage.second_layer_end - g_frame_storage.second_layer_start;
			real scale = 1.0f / (k_real_epsilon > span ? k_real_epsilon : span);
			out[0] = g_frame_storage.camera.far_distance * scale;
			out[1] = 0.0f;
			out[2] = 0.0f - g_frame_storage.second_layer_start * scale;
			out[3] = 0.0f;
			break;
		}
	case _screen_quad_first_texture:
	case _screen_quad_fourth_texture:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		out[2] = 0.0f;
		out[3] = 1.0f;
		break;
	default:
		return false;
	}
	return true;
}

// The sheet's texture transform has a row of four reals for each coordinate.
enum
{
	k_fog_sheet_u_row = offsetof(s_layered_fog_sheet, coordinates) / sizeof(real),
	k_fog_sheet_v_row = k_fog_sheet_u_row + 4
};

// Returns true when it supplies a corner's half-size position or the coordinates of one of four fog sheets.
// Each sheet moves and scales its texture independently.
// @retail 0x26ca0
bool __stdcall fog_sheets_blend_vertex(long mode, real const *bounds, real const *corner, real *attribute, long unused)
{
	// The callback forms the row address for every attribute, but only modes 1 to 4 read it.
	// Indexing the original real array preserves the generated code for this transform.
	real const *row = g_layered_fog.rows[mode];
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	switch (mode)
	{
	case _screen_quad_first_texture:
	case _screen_quad_second_texture:
	case _screen_quad_third_texture:
	case _screen_quad_fourth_texture:
		{
			attribute[0] = (corner[0] * 2.0f - 1.0f) * row[k_fog_sheet_u_row]
				- (corner[1] * 2.0f - 1.0f) * row[k_fog_sheet_u_row + 1] * g_layered_fog.aspect
				+ row[k_fog_sheet_u_row + 3];
			attribute[1] = (corner[0] * 2.0f - 1.0f) * row[k_fog_sheet_v_row]
				- (corner[1] * 2.0f - 1.0f) * row[k_fog_sheet_v_row + 1] * g_layered_fog.aspect
				+ row[k_fog_sheet_v_row + 3];
			attribute[2] = 0.0f;
			attribute[3] = 1.0f;
			return true;
		}
	case _screen_quad_position:
		{
			attribute[0] = (bounds[1] - bounds[0]) * corner[0] + bounds[0];
			attribute[1] = (bounds[3] - bounds[2]) * corner[1] + bounds[2];
			clip_depth_terms(attribute, 1.0f);
			attribute[0] *= g_layered_fog.scale;
			attribute[1] *= g_layered_fog.scale;
			return true;
		}
	}
	return false;
}

// Returns true when it supplies a corner's position or first texture coordinate for drawing the saved fog sheets.
// @retail 0x27960
bool __stdcall fog_sheets_composite_vertex(
	long mode, real const *bounds, real const *corner, real *attribute, long unused)
{
	/* The addresses are taken to match the original's code. */
	(void)&mode;
	(void)&bounds;
	(void)&corner;
	(void)&attribute;
	(void)&unused;
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	real distance = g_fullscreen_pass_depth;
	switch (mode)
	{
	case _screen_quad_position:
		attribute[0] = (bounds[1] - bounds[0]) * corner[0] + bounds[0];
		attribute[1] = (bounds[3] - bounds[2]) * corner[1] + bounds[2];
		{
			s_range const *range = &g_render_clip_distances;
			real scale = range->hi / (range->hi - range->lo);
			real depth = scale * distance;
			depth -= range->lo * scale;
			depth = depth / distance * k_maximum_depth;
			if (0.0f > depth)
				depth = 0.0f;
			else if (depth > k_maximum_depth)
				depth = k_maximum_depth;
			attribute[2] = depth;
			real linear_depth = distance / range->hi * k_maximum_depth;
			if (0.0f > linear_depth)
				linear_depth = 0.0f;
			else if (linear_depth > k_maximum_depth)
				linear_depth = k_maximum_depth;
			attribute[3] = linear_depth;
		}
		return true;
	case _screen_quad_first_texture:
		attribute[0] = (bounds[1] - bounds[0]) * corner[0] + bounds[0];
		attribute[1] = (bounds[3] - bounds[2]) * corner[1] + bounds[2];
		attribute[2] = 0.0f;
		attribute[3] = 1.0f;
		return true;
	default:
		return false;
	}
}

/* Returns the place of an object in g_light_transfer_objects, or NONE. */
__inline long find_light_transfer_entry(
	long object_index)
{
	short i;
	for (i = 0; i < g_light_transfer_entry_count; i++)
	{
		if (g_light_transfer_objects[i].object_index == object_index)
			return i;
	}
	return NONE;
}

/* Takes the light of an object out of the table if it is for another level of detail, and returns whether it did. The last
   entry takes its place. */
PORT_ONLY(static bool light_transfer_forget_other_detail(long object_index, long detail_level)
{
	s_light_transfer_entry *entry = &g_light_transfer_objects[find_light_transfer_entry(object_index)];

	if (entry->detail_level == detail_level)
		return false;
	*entry = g_light_transfer_objects[--g_light_transfer_entry_count];
	return true;
})

CHECK_SIZE(s_sample_point, k_light_transfer_float_vertex_bytes);
CHECK_LAYOUT(k_light_transfer_values_per_vertex * sizeof(short) == k_light_transfer_packed_vertex_bytes);

#define MIN(a, b) ((a) < (b) ? (a) : (b))

// Sets the shared vertex stream's offsets for a lit object's model section and returns the stream, or null.
// first_value_offset counts values. Both offsets in the stream count bytes.
// Each vertex has a group index and four weights, occupying 10 bytes as packed shorts
// or 20 bytes as floats (s_sample_point).
// @retail 0x24490
void *light_transfer_get_vertex_stream(long object_index, s_light_transfer_definition *definition, long section_index)
{
	long index = find_light_transfer_entry(object_index);
	if (index == NONE)
		return NULL;
	long level = g_light_transfer_objects[index].detail_level;
	long group = MIN(k_light_transfer_max_detail_level - level, definition->count - 1);
	s_light_transfer_level *block = &definition->groups[group];
	for (long i = 0; i < block->count; i++)
	{
		s_light_transfer_section *entry = &block->entries[i];
		if (entry->section_index == section_index)
		{
			long first_vertex = entry->first_value_offset / k_light_transfer_values_per_vertex;
			if (!geometry_cache_block_acquire(&definition->block, k_geometry_block_read_and_wait))
				return NULL;
			s_stream_description *data = (s_stream_description *)definition->data;
			long byte_offset = data->format == _vertex_layout_packed_light_transfer ?
				first_vertex * k_light_transfer_packed_vertex_bytes : first_vertex * k_light_transfer_float_vertex_bytes;
			data->data_offset = byte_offset;
			data->offset = byte_offset;
			return data;
		}
	}
	return NULL;
}

// Returns a pointer to the data for a render memory handle, or null if the sign bit is set.
// The low 28 bits give the byte offset into render memory.
// @retail 0x1d6b0
real *table_entry_data(
	long handle)
{
	byte *base = NULL;
	if (handle != NONE && !(handle & k_render_memory_invalid_bit))
		base = g_render_memory_arena.workspace.data + (handle & k_render_memory_handle_offset_mask);
	return (real *)base;
}

// Loads the lighting for one region of an object into the vertex shader.
// @retail 0x24040
void light_transfer_set_shader_constants(
	long object_index,
	s_coefficient_layout const *layout,
	long region_index)
{
	long entry_index = find_light_transfer_entry(object_index);
	if (entry_index == NONE)
		return;

	real *data = table_entry_data(g_light_transfer_objects[entry_index].data_handle)
		+ g_light_transfer_objects[entry_index].data_offset[region_index];
	long node_stride = LIGHT_TRANSFER_GROUP_STRIDE(layout->columns) * layout->groups;
	byte stored = g_light_transfer_objects[entry_index].data_count[region_index];
	long count;
	if (stored > k_light_transfer_max_nodes_per_region)
		count = k_light_transfer_max_nodes_per_region;
	else
	{
		count = stored;
		if (count <= 0)
			return;
	}

	long vectors = (count * node_stride) / 4;
	// Each vertex selects a group of coefficients and supplies four weights. Only the vertex
	// shader uses Z and W here. The triangle sampler works with unpacked values.
	real constants[4] = { 1.0f, 4.0f, k_light_transfer_shader_z, k_light_transfer_shader_w };

	D3DDevice_SetVertexShaderConstant(k_light_direction_register, &g_light_transfer_objects[entry_index].light_direction, 1);
	D3DDevice_SetVertexShaderConstant(k_light_transfer_constants_register, constants, 1);
	D3DDevice_SetVertexShaderConstant(k_light_coefficients_register, data, vectors);
}

// The triangle sampler assumes ten groups of 16 reals per node. Each group has four
// weight columns. The writer, light_transfer_apply_coefficients, takes the group and
// column counts from the model. Each vertex weight adjusts all three color channels.
struct s_light_transfer_group
{
	color3f base;
	real unused;
	real red_changes[4];
	real green_changes[4];
	real blue_changes[4];
};
CHECK_SIZE(s_light_transfer_group, k_light_transfer_group_reals * sizeof(real));

// Returns true if the object has a lighting entry this frame and writes the light color at a point in its triangle.
// Each color component ranges from 0 to 1. direction_out gets the stored light direction multiplied by 0.8.
// Animated and fallback lighting can leave an old direction. Without an entry the function returns false.
// @retail 0x241c0
bool light_transfer_sample_triangle(
	long object_index,
	long node_index,
	vector3f *direction_out,
	long region_index,
	s_sample_point const *point0,
	s_sample_point const *point1,
	s_sample_point const *point2,
	real fraction0,
	real fraction1,
	vector3f *result)
{
	long entry_index = find_light_transfer_entry(object_index);
	if (entry_index != NONE)
	{
		*direction_out = g_light_transfer_objects[entry_index].light_direction;
		direction_out->i *= k_light_transfer_direction_scale;
		direction_out->j *= k_light_transfer_direction_scale;
		direction_out->k *= k_light_transfer_direction_scale;

		// If the node lacks lighting, use the region's first node.
		real const *data = table_entry_data(g_light_transfer_objects[entry_index].data_handle)
			+ g_light_transfer_objects[entry_index].data_offset[region_index];
		if (node_index > g_light_transfer_objects[entry_index].data_count[region_index] - 1)
			node_index = 0;
		data += node_index * k_light_transfer_node_block_reals;

		// Each corner's four weights adjust its base light color.
		s_sample_point const *points[3] = { point0, point1, point2 };
		real corner[NUMBEROF(points)][k_light_transfer_color_channels];
		long i = 0;
		do
		{
			s_sample_point const *point = points[i];
			// The vertex stores its group index as a real.
			s_light_transfer_group const *coefficients = (s_light_transfer_group const *)
				(data + (long)point->index * k_light_transfer_group_reals);
			real red = coefficients->red_changes[2] * point->weight[2];
			red += coefficients->red_changes[0] * point->weight[0];
			red += coefficients->red_changes[3] * point->weight[3];
			red += coefficients->red_changes[1] * point->weight[1];
			red += coefficients->base.red;
			corner[i][0] = red;
			real green = coefficients->green_changes[2] * point->weight[2];
			green += coefficients->green_changes[0] * point->weight[0];
			green += coefficients->green_changes[3] * point->weight[3];
			green += coefficients->green_changes[1] * point->weight[1];
			green += coefficients->base.green;
			corner[i][1] = green;
			real blue = coefficients->blue_changes[2] * point->weight[2];
			blue += coefficients->blue_changes[0] * point->weight[0];
			blue += coefficients->blue_changes[3] * point->weight[3];
			blue += coefficients->blue_changes[1] * point->weight[1];
			blue += coefficients->base.blue;
			corner[i][2] = blue;
			i++;
		}
		while (i < (long)NUMBEROF(points));

		// Blend the corner colors at the point inside the triangle.
		for (long k = 0; k < k_light_transfer_color_channels; k++)
		{
			real interpolated = (corner[1][k] - corner[0][k]) * fraction0 + (corner[2][k] - corner[0][k]) * fraction1 + corner[0][k];
			real clamped = interpolated;
			if (interpolated > 1.0f)
				clamped = 1.0f;
			if (0.0f > interpolated)
				clamped = 0.0f;
			result->n[k] = clamped;
		}
		return true;
	}
	return false;
}

/* Returns the dot product of two rows of nine numbers. The 0x55 shuffle copies lane 1 into all four lanes
   for the last addition. The port recognizes the assembly by its text. */
PRIVATE __forceinline real block_dot_product9(real const *a, real const *b)
{
	real result;
	__asm
	{
		mov ecx, a
		mov edx, b
		movlps xmm0, qword ptr [ecx]
		movlps xmm1, qword ptr [edx]
		movlps xmm2, qword ptr [ecx + 0x10]
		movlps xmm3, qword ptr [edx + 0x10]
		movhps xmm0, qword ptr [ecx + 8]
		movhps xmm1, qword ptr [edx + 8]
		movhps xmm2, qword ptr [ecx + 0x18]
		movhps xmm3, qword ptr [edx + 0x18]
		mulps xmm0, xmm1
		mulps xmm2, xmm3
		addps xmm0, xmm2
		movss xmm1, dword ptr [ecx + 0x20]
		movhlps xmm2, xmm0
		mulss xmm1, dword ptr [edx + 0x20]
		addps xmm0, xmm2
		addss xmm1, xmm0
		shufps xmm0, xmm0, 0x55
		addss xmm0, xmm1
		movss result, xmm0
	}
	return result;
}

// Computes each group's base color and the changes that the vertex weights apply to it.
// Each result is the dot product of a stored model vector and nine light coefficients for one channel.
// The first three slots hold the base RGB color. The fourth stays untouched. The remaining slots
// hold all the red changes, then green, then blue. light_transfer_sample_triangle reads this layout.
// @retail 0x23ca0
void light_transfer_apply_coefficients(
	s_coefficient_layout const *layout,
	real const *data,
	real const *red_coefficients,
	real const *green_coefficients,
	real const *blue_coefficients,
	real *out)
{
	long block_size = layout->order * layout->order;
	long group_size = block_size * k_light_transfer_color_channels;
	long stride = (layout->columns + 1) * group_size;
	for (long i = 0; i < layout->groups; i++)
	{
		real base_red = block_dot_product9(data + stride * i, red_coefficients);
		real base_green = block_dot_product9(data + stride * i + block_size, green_coefficients);
		real base_blue = block_dot_product9(data + stride * i + block_size * 2, blue_coefficients);
		out[LIGHT_TRANSFER_GROUP_STRIDE(layout->columns) * i] = base_red;
		out[LIGHT_TRANSFER_GROUP_STRIDE(layout->columns) * i + 1] = base_green;
		out[LIGHT_TRANSFER_GROUP_STRIDE(layout->columns) * i + 2] = base_blue;
		real *row = out + LIGHT_TRANSFER_GROUP_STRIDE(layout->columns) * i + k_light_transfer_base_reals;
		for (long j = 0; j < layout->columns; j++)
		{
			real column_red = block_dot_product9(data + stride * i + group_size * (j + 1), red_coefficients);
			real column_green = block_dot_product9(data + stride * i + group_size * (j + 1) + block_size, green_coefficients);
			real column_blue = block_dot_product9(data + stride * i + group_size * (j + 1) + block_size * 2, blue_coefficients);
			row[j] = column_red;
			row[layout->columns + j] = column_green;
			row[layout->columns * 2 + j] = column_blue;
		}
	}
}

/* Moves a smoothed value 16 percent of the way to a new one. Both branches are the same in the original. */
PRIVATE __forceinline real histogram_blend(real previous, real value)
{
	real result;
	if (previous > value)
		result = previous * (1.0f - k_exposure_range_blend) + value * k_exposure_range_blend;
	else
		result = previous * (1.0f - k_exposure_range_blend) + value * k_exposure_range_blend;
	return result;
}

// Measures the brightness range and average. The high end is the first bin to reach a cumulative 1%
// counting from the brightest bin down. The low test succeeds at once, so the low end is always zero.
// The smoothed low is fixed at zero and the smoothed high is limited to 0.7 through 1.
// @retail 0x24c70
void exposure_histogram_measure_range(real const *histogram, s_exposure_range *range)
{
	real low, high;
	real sum = 0.0f;
	for (long i = 0; i < k_exposure_histogram_bin_count; ++i)
	{
		sum += histogram[i];
		if (sum >= 0.0f)
		{
			low = (real)i * (1.0f / k_exposure_maximum_bin_real);
			break;
		}
	}
	sum = 0.0f;
	for (long j = k_exposure_histogram_max_bin; j >= 0; --j)
	{
		sum += histogram[j];
		if (sum >= k_exposure_highlight_fraction)
		{
			high = (real)j * (1.0f / k_exposure_maximum_bin_real);
			break;
		}
	}
	sum = 0.0f;
	for (long k = 0; k < k_exposure_histogram_bin_count; ++k)
		sum += (real)k * histogram[k];
	real average = sum * (1.0f / k_exposure_maximum_bin_real);
	range->low = low;
	range->high = high;
	range->average = average;
	range->smoothed_low = histogram_blend(range->smoothed_low, low);
	range->smoothed_high = histogram_blend(range->smoothed_high, high);
	range->smoothed_average = range->smoothed_average * k_exposure_previous_average_weight +
		average * k_exposure_current_average_weight;
	range->smoothed_low = range->smoothed_low < 0.0f ? 0.0f : range->smoothed_low > 0.0f ? 0.0f : range->smoothed_low;
	range->smoothed_high = range->smoothed_high < k_exposure_minimum_high ? k_exposure_minimum_high :
		range->smoothed_high > 1.0f ? 1.0f : range->smoothed_high;
	range->smoothed_average = range->smoothed_average < range->smoothed_low ? range->smoothed_low :
		range->smoothed_average > range->smoothed_high ? range->smoothed_high : range->smoothed_average;
}

namespace D3D
{
	namespace PixelJar
	{
		void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *container, D3DCUBEMAP_FACES face, unsigned int level,
			byte **bits, dword *pitch, dword *width, dword *height, dword *slice);
	}
}

void *render_target_get_texture(long index);

#include "render_targets.h"

// Counts pixels at each brightness level and measures the brightness range and average.
// The graphics device calls this function with the view's exposure record after it draws the brightness picture.
// @retail 0x24970
void __cdecl exposure_histogram_read_back(s_exposure_state *state)
{
	// Taking the address keeps the parameter on the stack for the original compiler.
	(void)&state;
	real *histogram = state->curve.histogram;
	XSaveFloatingPointStateForDpc();
	s_render_target *entry = &g_render_targets[_render_target_exposure_sample];
	D3DPixelContainer *texture = NULL;
	if (entry->data && !entry->is_pending_release)
		texture = (D3DPixelContainer *)entry->sub_header;
	byte *bits;
	dword pitch, width, height, slice;
	D3D::PixelJar::FindSurfaceWithinTexture(texture, (D3DCUBEMAP_FACES)0, 0,
		&bits, &pitch, &width, &height, &slice);
	// The device gives the row pitch in bytes. Each pixel takes one dword.
	exposure_histogram_count_pixels(histogram, (dword const *)bits, (word)(pitch >> 2));
	exposure_histogram_normalize(histogram);
	exposure_histogram_measure_range(histogram, &state->curve.range);
	XRestoreFloatingPointStateForDpc();
}

// Returns true when it supplies a corner's position or one of the four texture attributes for cutting fog by depth.
// The second texture attribute maps depth when the sheets are cut separately.
// Otherwise it locates the combined sheets in the half-size texture.
// @retail 0x27520
bool __stdcall fog_sheets_depth_vertex(long mode, real const *bounds, real const *corner, real *attribute, long unused)
{
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	switch (mode)
	{
	case _screen_quad_position:
		screen_quad_get_vertex_position(bounds, corner, attribute, g_fullscreen_pass_depth);
		return true;
	case _screen_quad_first_texture:
		attribute[0] = (bounds[1] - bounds[0]) * corner[0] + bounds[0];
		attribute[1] = (bounds[3] - bounds[2]) * corner[1] + bounds[2];
		attribute[2] = 0.0f;
		attribute[3] = 1.0f;
		return true;
	case _screen_quad_second_texture:
		// Separate sheets use this texture stage for the depth mapping.
		if (g_layered_fog.cuts_sheets_separately)
		{
			real end = g_frame_storage.sheet_distances.hi;
			real begin = g_frame_storage.sheet_distances.lo;
			real scale = 1.0f / (k_real_epsilon > end - begin ? k_real_epsilon : g_frame_storage.sheet_distances.hi - g_frame_storage.sheet_distances.lo);
			attribute[0] = g_frame_storage.camera.far_distance * scale;
			attribute[1] = 0.0f;
			attribute[2] = 0.0f - g_frame_storage.sheet_distances.lo * scale;
			attribute[3] = 0.0f;
			return true;
		}
		attribute[0] = (bounds[1] - bounds[0]) * corner[0] + bounds[0];
		attribute[1] = (bounds[3] - bounds[2]) * corner[1] + bounds[2];
		attribute[2] = 0.0f;
		attribute[3] = 1.0f;
		attribute[0] *= g_layered_fog.scale;
		attribute[1] *= g_layered_fog.scale;
		return true;
	case _screen_quad_third_texture:
		{
			real end = g_frame_storage.sheet_distances.hi;
			real begin = g_frame_storage.sheet_distances.lo;
			real scale = 1.0f / (k_real_epsilon > end - begin ? k_real_epsilon : g_frame_storage.sheet_distances.hi - g_frame_storage.sheet_distances.lo);
			attribute[0] = g_frame_storage.camera.far_distance * scale;
			attribute[1] = 0.0f;
			attribute[2] = 0.0f - g_frame_storage.sheet_distances.lo * scale;
			attribute[3] = 0.0f;
			return true;
		}
	case _screen_quad_fourth_texture:
		attribute[0] = (bounds[1] - bounds[0]) * corner[0] + bounds[0];
		attribute[1] = (bounds[3] - bounds[2]) * corner[1] + bounds[2];
		attribute[2] = 0.0f;
		attribute[3] = 1.0f;
		attribute[0] *= g_layered_fog.scale;
		attribute[1] *= g_layered_fog.scale;
		return true;
	default:
		return false;
	}
}

// Returns true when it supplies a corner's position or a texture attribute for the screen transition.
// Position and the first texture coordinate are always available. Warp supplies the second and third
// attributes. Zoom supplies the remaining texture coordinates. Unused requests return false.
// @retail 0x298f0 standard
bool __stdcall screen_transition_vertex(long mode, real const *bounds, real const *corner, real *attribute, long unused)
{
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	switch (mode)
	{
	case _screen_quad_position:
		screen_quad_get_vertex_position(bounds, corner, attribute, g_fullscreen_pass_depth);
		break;
	case _screen_quad_second_texture:
		if (g_screen_transition_drawing.state.uses_warp_coordinates && g_screen_transition_drawing.state.is_distortion_enabled)
		{
			attribute[0] = g_screen_transition_drawing.state.distortion_scale_x;
			attribute[1] = 0.0f;
			attribute[2] = corner[0] * k_screen_width_real;
			attribute[3] = 0.0f;
			break;
		}
		/* Falls through when warp is off. */
	case _screen_quad_third_texture:
		if (g_screen_transition_drawing.state.uses_warp_coordinates && g_screen_transition_drawing.state.is_distortion_enabled)
		{
			attribute[0] = 0.0f;
			attribute[1] = g_screen_transition_drawing.state.distortion_scale_y;
			attribute[2] = corner[1] * k_screen_height_real;
			attribute[3] = 0.0f;
			break;
		}
		/* Falls through to the ordinary texture coordinates. Without zoom, only mode 1 succeeds.
		   Texture coordinate modes 1 through 4 use the full zoom, three quarters, half and one quarter. */
	case _screen_quad_first_texture:
	case _screen_quad_fourth_texture:
		{
			attribute[0] = (bounds[1] - bounds[0]) * corner[0] + bounds[0];
			attribute[1] = (bounds[3] - bounds[2]) * corner[1] + bounds[2];
			attribute[2] = 0.0f;
			attribute[3] = 1.0f;
			real strength = g_screen_transition_drawing.state.zoom_strength;
			if (strength != 0.0f)
			{
				real fraction = ((long)_screen_quad_fourth_texture + 1 - mode) * k_transition_zoom_fraction_step;
				real scale_x = fraction * (g_screen_transition_drawing.state.zoom_step_x * strength) + 1.0f;
				real scale_y = fraction * (g_screen_transition_drawing.state.zoom_step_y * strength) + 1.0f;
				real inverse_x = scale_x > 0.0f ? 1.0f / scale_x : 0.0f;
				real inverse_y = scale_y > 0.0f ? 1.0f / scale_y : 0.0f;
				attribute[0] = (bounds[1] - bounds[0]) * (1.0f - inverse_x) * 0.5f + attribute[0] * inverse_x;
				attribute[1] = (bounds[3] - bounds[2]) * (1.0f - inverse_y) * 0.5f + attribute[1] * inverse_y;
				break;
			}
			if (mode != _screen_quad_first_texture)
				goto failed;
			break;
		}
	default:
	failed:
		return false;
	}
	return true;
}

// For a dot lookup, stages 1 and 2 supply the two coordinates of texture 2.
// Distortion uses signed offsets. Fog uses depth and can also sample the sheets on stage 3.
// The texture modes occupy five bits per stage, the dot mappings four each starting at stage 1.
enum
{
	k_texture_modes_dot_lookup = 0x2621,
	k_texture_modes_exposure_curve = 0x41e1,
	k_texture_modes_fog_sheets = 0xa621,
	k_dot_mapping_distortion = 0x11,
	k_dot_mapping_depth = 0x44
};

// A combiner is a shader stage that multiplies and adds colors or alpha values.
enum
{
	k_combiner_red_mask = 0xff0000,
	k_combiner_green_mask = 0xff00,
	k_combiner_blue_mask = 0xff,
	k_combiner_alpha_shift = 24,
	k_combiner_input_g_shift = 8, /* Final alpha input above the flags in the EFG word. */
	k_combiner_second_dot_product = 0x1000, /* Dot product of C and D. */
	k_combiner_subtract_half = 0x80 /* Subtracts one half from an input. */
};

// Each pass builds a pixel shader in this shared record. The packed input words select
// colors and alpha for each stage. The output words select the registers that receive them.
// pixel_shader_words.h describes how a stage (combiner) multiplies and adds its four inputs.
// In a packed input word the bytes run from A to D, high to low. For example, 0x08200000
// multiplies texture 0 by one. In the output word 0xc0 sends that product to temporary 0.
extern D3DPIXELSHADERDEF g_render_pixel_shader_definition;
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);

// Sets up the flat fog pass and returns true to draw it if the fog amount is positive.
// The flat color combines the third layer and the plane fog.
// @retail 0x26520
bool __stdcall fog_flat_begin(void *context)
{
	g_fullscreen_pass_depth = g_render_far_depth;
	if (g_frame_storage.flat_amount > 0.0f)
	{
		surface_select_with_viewport((short)g_render_main_target_index, 0, true);
		device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_all);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		device_state_write_cached(D3DRS_BLENDCOLOR, k_pixel32_rgb_mask);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
		device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
		device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
		device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
		device_state_write_cached(D3DRS_ZWRITEENABLE, FALSE);
		device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		device_state_write_cached(D3DRS_ZBIAS, 0);
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_alpha_and_color3f(g_frame_storage.flat_amount, &g_frame_storage.flat_color);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_constant0, _combiner_one, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_constant0 | k_combiner_alpha, 0);
		pixel_shader_apply(&g_render_pixel_shader_definition);
		vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
		vertex_shader_apply(g_shader_cache.binding_cache);
		return true;
	}
	return false;
}

void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);

// Sets up a smoothed copy of the screen into the small crosshair texture and returns true to draw it.
// @retail 0x2b000
bool __stdcall crosshair_capture_begin(void *context)
{
	g_fullscreen_pass_depth = g_render_far_depth;
	surface_select_with_viewport(_render_target_small_first, 0, false);
	texture_stage_bind_render_target(0, (short)g_render_main_target_index);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_texture0;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
	D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}

// Sets up a plain copy between render targets and returns true to draw it if blur or distortion is on.
// Returns false when both are off.
// @retail 0x296c0 standard
bool __stdcall screen_transition_copy_begin(long context)
{
	if (!g_screen_transition_drawing.state.is_blur_enabled && !g_screen_transition_drawing.state.is_distortion_enabled)
		return false;
	g_fullscreen_pass_depth = g_render_far_depth;
	surface_select_with_viewport(g_screen_transition_drawing.state.output_target, 0, false);
	texture_stage_bind_render_target(0, g_screen_transition_drawing.state.primary_target);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_texture0;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
	D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}

// Sets up blending by the saved fog sheet coverage and returns true to draw the fog color on screen.
// @retail 0x276d0
bool __stdcall fog_sheets_composite_begin(void *context)
{
	g_fullscreen_pass_depth = g_render_far_depth;
	surface_select_with_viewport((short)g_render_main_target_index, 0, false);
	texture_stage_bind_render_target(0, _render_target_depth_as_color);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);

	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_all);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
	device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
	device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_BLENDCOLOR, k_pixel32_rgb_mask);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
	// The alpha calculation takes coverage from the texture's blue channel.
	// The final stage scales the fog color by coverage and uses coverage as the output alpha.
	g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_one, 0, 0);
	g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color3f(&g_frame_storage.sheet_color);
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
		PS_COMBINERINPUTS(_combiner_temporary0 | k_combiner_alpha, _combiner_constant0, 0, 0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}



// Sets up the screen tint and returns true to draw it if blur or distortion is on.
// Distortion uses the offset picture to move the samples. Returns false when both effects are off.
// @retail 0x29080 standard
bool __stdcall screen_transition_distort_begin(long context)
{
	if (!g_screen_transition_drawing.state.is_blur_enabled && !g_screen_transition_drawing.state.is_distortion_enabled)
		return false;

	/* Select the output target and bind the source and optional offset textures. */
	g_fullscreen_pass_depth = g_render_far_depth;
	surface_select_with_viewport(g_screen_transition_drawing.state.output_target, 0, false);
	// This pass selects a full target index before narrowing it to the low word (alternate_target).
	texture_stage_bind_render_target(0, (short)(g_screen_transition_drawing.state.is_distortion_enabled ?
		g_screen_transition_drawing.state.alternate_target_index : _render_target_frame_buffer));
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);

	if (g_screen_transition_drawing.state.is_distortion_enabled)
	{
		texture_stage_bind_render_target(2, _render_target_frame_buffer);
		sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(2, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(2, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(2, D3DTSS_COLORSIGN, 0);
		sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
	}

	/* Set blending and disable depth, stencil and alpha tests. */
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, g_screen_transition_drawing.state.is_blur_enabled);
	device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
	device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_CONSTANTCOLOR);
	color3f const &blend = g_screen_transition_drawing.state.blend;
	device_state_write_cached(D3DRS_BLENDCOLOR, pack_color3f(&blend));
	device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	g_render_state_cache[_render_state_depth_mode] = _depth_mode_off;
	// The inline_depth pairs keep these calls out of line to match the original code.
#pragma inline_depth(0)
	D3DDevice_SetRenderState_ZEnable(_depth_mode_off);
#pragma inline_depth(255)
	device_state_write_cached(D3DRS_ZBIAS, 0);

	/* Build the pixel shader for tinted distortion or plain tinting and apply the quad vertex shader. */
	color3f const &color = g_screen_transition_drawing.state.color;
	dword constant;
	if (g_screen_transition_drawing.state.is_distortion_enabled)
	{
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_dot_lookup;
		g_render_pixel_shader_definition.PSDotMapping = k_dot_mapping_distortion;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		constant = pack_color3f(&color);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture2, _combiner_constant0, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = constant;
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
		pixel_shader_apply(&g_render_pixel_shader_definition);
	}
	else
	{
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		constant = pack_color3f(&color);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = constant;
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
		pixel_shader_apply(&g_render_pixel_shader_definition);
	}
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}

// Sets up the tone curve texture or the copy back to the screen and returns true to draw the pass.
// @retail 0x251b0
bool __stdcall exposure_curve_apply_begin(void *context)
{
	/* Set common render states and point sampling on stage 0. */
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	device_state_write_cached(D3DRS_ZWRITEENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);

	/* Pass 0 maps RGB channels through the tone curve into the scratch target; pass 1 copies it back. */
	if (!context)
	{
		surface_select_with_viewport(_render_target_offscreen, 0, true);
		texture_stage_bind_render_target(0, g_render_main_target_index);
		texture_stage_bind_render_target(1, _render_target_exposure_curve);
		texture_stage_bind_render_target(2, _render_target_exposure_curve);
		sampler_state_write(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(1, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(1, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(1, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		sampler_state_write(1, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(1, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(1, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(1, D3DTSS_COLORSIGN, 0);
		sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
		sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
#pragma inline_depth(0)
		texture_stage_state_write_direct(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		texture_stage_state_write_direct(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		texture_stage_state_write_direct(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		texture_stage_state_write_direct(2, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		texture_stage_state_write_direct(2, D3DTSS_MAXANISOTROPY, 0);
		texture_stage_state_write_direct(2, D3DTSS_MIPMAPLODBIAS, 0);
		texture_stage_state_write_direct(2, D3DTSS_MAXMIPLEVEL, 0);
		texture_stage_state_write_direct(2, D3DTSS_COLORSIGN, 0);
		texture_stage_state_write_direct(2, D3DTSS_ALPHAKILL, 0);
#pragma inline_depth(255)
		// Reassemble the corrected red, green and blue channels.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_exposure_curve;
		g_render_pixel_shader_definition.PSCombinerCount = 2 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSConstant0[0] = k_combiner_red_mask;
		g_render_pixel_shader_definition.PSConstant1[0] = k_combiner_green_mask;
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture1, _combiner_constant0,
				_combiner_texture2, _combiner_constant1);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSConstant1[1] = k_combiner_blue_mask;
		g_render_pixel_shader_definition.PSRGBInputs[1] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one,
				_combiner_texture2, _combiner_constant1);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_temporary0;
	}
	else
	{
		// Copy the corrected picture back to the player's view.
		surface_select_with_viewport((word)g_render_main_target_index, 0, true);
		texture_stage_bind_render_target(0, _render_target_offscreen);
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_texture0;
	}

	/* Apply the pixel shader and the fullscreen quad vertex shader. */
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_texture0 | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}

// Sets up the blur pass and returns true to draw it if blur or distortion is on.
// All four texture stages read the copy on the alternate target at different zooms.
// The first two shader stages average one pair of samples each. The third averages those results.
// The blender adds that average to the primary target's color multiplied by the blend color.
// Returns false when both effects are off.
// @retail 0x29370 standard
bool __stdcall screen_transition_blur_begin(long context)
{
	if (!g_screen_transition_drawing.state.is_blur_enabled && !g_screen_transition_drawing.state.is_distortion_enabled)
		return false;
	g_fullscreen_pass_depth = g_render_far_depth;
	surface_select_with_viewport(g_screen_transition_drawing.state.output_target, 0, false);
	for (long stage = 0; stage < (long)k_screen_quad_texture_count; stage++)
	{
		texture_stage_bind_render_target((short)stage, g_screen_transition_drawing.state.alternate_target);
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
		sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
	}
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
	device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
	device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_CONSTANTCOLOR);
	device_state_write_cached(D3DRS_BLENDCOLOR, pack_color3f(&g_screen_transition_drawing.state.blend));
	device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSRGBOutputs[1] =
		COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
	g_render_pixel_shader_definition.PSRGBOutputs[2] =
		COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_all_four;
	g_render_pixel_shader_definition.PSCombinerCount = 3 | k_combiner_constants_per_stage;
	g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_one,
		_combiner_texture1, _combiner_one);
	g_render_pixel_shader_definition.PSRGBOutputs[0] =
		COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
	g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(_combiner_texture2, _combiner_one,
		_combiner_texture3, _combiner_one);
	g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one,
		_combiner_temporary1, _combiner_one);
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_temporary1;
	D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}


typedef bool (__stdcall *t_screen_quad_begin)(long);
typedef bool (__stdcall *t_screen_quad_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_screen_quad_end)(long);
bool __stdcall screen_quad_default_vertex(long mode, real const *bounds, real const *t, real *out, long unused);

// Draws a rectangle as a grid of columns by rows, so that the vertex callback can bend it. The callbacks are
// those of screen_quad_draw.
// @retail 0x34770
void screen_grid_draw(t_screen_quad_begin begin, real const *bounds,
	t_screen_quad_vertex vertex, t_screen_quad_end end, long columns, long rows, long user)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_shader_input_state.data);
	real default_bounds[4];
	if (!bounds)
	{
		default_bounds[0] = (real)(short)g_frame_storage.left;
		default_bounds[1] = (real)(short)g_frame_storage.right;
		default_bounds[2] = (real)(short)g_frame_storage.top;
		default_bounds[3] = (real)(short)g_frame_storage.bottom;
		bounds = default_bounds;
	}
	if (!vertex)
		vertex = screen_quad_default_vertex;
	if (!begin || begin(user))
	{
		sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
		sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
		sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
		sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
		texture_stages_apply();
		vertex_shader_apply(g_shader_cache.binding_cache);
		for (long row = 0; row < rows; ++row)
		{
			D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
			for (long column = 0; column <= columns; ++column)
			{
				for (long side = 0; side < 2; ++side)
				{
					for (long attribute = k_screen_quad_max_attribute; attribute >= 0; --attribute)
					{
						real out[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
						real t[2] = { (real)column / columns, (real)(row + side) / rows };
						if (vertex(attribute, bounds, t, out, user))
							D3DDevice_SetVertexData4f(!attribute ? D3DVSDE_VERTEX : attribute,
								out[0], out[1], out[2], out[3]);
					}
				}
			}
			D3DDevice_End();
		}
	}
	if (end)
		end(user);
}

// Draws a rectangle, the whole view by default. begin sets the states and returns false to draw nothing,
// vertex gives the attributes of each corner, and end is called afterward in any case. All three get user.
// @retail 0x34420
void screen_quad_draw(t_screen_quad_begin begin, real const *bounds,
	t_screen_quad_vertex vertex, t_screen_quad_end end, long user)
{
	g_render_shader_state_dirty = true;
	shader_state_reset((s_render_reset_state *)g_shader_input_state.data);
	real default_bounds[4];
	if (!bounds)
	{
		// A scaled screen copy uses the whole 640 by 480 picture.
		long target = NONE;
		if (g_render_targets[_render_target_second_screen_copy].data && !g_render_targets[_render_target_second_screen_copy].is_pending_release)
			target = _render_target_second_screen_copy;
		else if (g_render_targets[_render_target_screen_copy].data && !g_render_targets[_render_target_screen_copy].is_pending_release)
			target = _render_target_screen_copy;
		if (g_render_main_target_index == target && g_frame_storage.scaled)
		{
			default_bounds[0] = 0.0f;
			default_bounds[1] = k_screen_width_real;
			default_bounds[2] = 0.0f;
			default_bounds[3] = k_screen_height_real;
		}
		else
		{
			default_bounds[0] = (real)(short)g_frame_storage.left;
			default_bounds[1] = (real)(short)g_frame_storage.right;
			default_bounds[2] = (real)(short)g_frame_storage.top;
			default_bounds[3] = (real)(short)g_frame_storage.bottom;
		}
		bounds = default_bounds;
	}
	if (!vertex)
		vertex = screen_quad_default_vertex;
	if (!begin || begin(user))
	{
		real corners[k_screen_quad_corner_count * 2] = { 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f };
		sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
		sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
		sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
		sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
		texture_stages_apply();
		vertex_shader_apply(g_shader_cache.binding_cache);
		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
		real *t = corners;
		long remaining = k_screen_quad_corner_count;
		do
		{
			// Send the position last because it completes the vertex.
			for (long attribute = k_screen_quad_max_attribute; attribute >= 0; --attribute)
			{
				real out[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
				if (vertex(attribute, bounds, t, out, user))
					D3DDevice_SetVertexData4f(!attribute ? D3DVSDE_VERTEX : attribute,
						out[0], out[1], out[2], out[3]);
			}
			t += 2;
		} while (--remaining);
		D3DDevice_End();
	}
	if (end)
		end(user);
}


point2f g_crosshair_capture_scale;

// Returns true when it supplies a corner's position in the capture texture or its first texture coordinate.
// The texture coordinate selects a point on the screen around the crosshair.
// @retail 0x2b220
bool __stdcall crosshair_capture_vertex(long mode, real const *bounds,
	real const *t, real *out, long unused)
{
	if (g_fullscreen_pass_depth <= 0.0f)
		g_fullscreen_pass_depth = g_render_far_depth;
	real distance = g_fullscreen_pass_depth;
	switch (mode)
	{
	case _screen_quad_position:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		{
			s_range const *range = &g_render_clip_distances;
			real depth_scale = range->hi / (range->hi - range->lo);
			real depth_value = (depth_scale * distance - range->lo * depth_scale) / distance * k_maximum_depth;
			if (0.0f > depth_value)
				depth_value = 0.0f;
			else if (depth_value > k_maximum_depth)
				depth_value = k_maximum_depth;
			out[2] = depth_value;
			real linear_depth = distance / range->hi;
			linear_depth = linear_depth * k_maximum_depth;
			if (0.0f > linear_depth)
				linear_depth = 0.0f;
			else if (linear_depth > k_maximum_depth)
				linear_depth = k_maximum_depth;
			out[3] = linear_depth;
		}
		return true;
	case _screen_quad_first_texture:
		{
			real half_width = (real)((short)g_frame_storage.right - (short)g_frame_storage.left) *
				g_crosshair_capture_scale.x * 0.5f;
			real half_height = (real)((short)g_frame_storage.bottom - (short)g_frame_storage.top) *
				g_crosshair_capture_scale.y * 0.5f;
			point2f center;
			new_hud_get_anchor_position((int)_hud_anchor_center, &center);
			out[0] = (center.x - half_width) * (1.0f - t[0]) + (center.x + half_width) * t[0];
			out[1] = (center.y - half_height) * (1.0f - t[1]) + (center.y + half_height) * t[1];
			return true;
		}
	default:
		return false;
	}
}

// Copies the part of the screen around the crosshair, at the given scale, into a 64 by 64 texture.
// @retail 0x2afa0
void crosshair_capture_draw(point2f const *scale)
{
	real bounds[4];
	g_crosshair_capture_scale = *scale;
	bounds[0] = 0.0f;
	bounds[2] = 0.0f;
	bounds[1] = k_crosshair_capture_size;
	bounds[3] = k_crosshair_capture_size;
	screen_quad_draw((t_screen_quad_begin)crosshair_capture_begin, bounds, crosshair_capture_vertex, NULL, 0);
}

// Requests a 64 by 48 brightness picture of the view, but the target has no surface.
// @retail 0x249f0
void exposure_sample_draw(void)
{
	real bounds[4];
	bounds[0] = (real)(short)g_frame_storage.left;
	bounds[1] = (real)(short)g_frame_storage.right;
	bounds[2] = (real)(short)g_frame_storage.top;
	bounds[3] = (real)(short)g_frame_storage.bottom;
	surface_select_with_viewport(_render_target_exposure_sample, 0, true);
	texture_stage_bind_render_target(0, (short)g_render_main_target_index);
	screen_quad_draw((t_screen_quad_begin)luminance_filter_set_states, bounds, exposure_sample_vertex, NULL, 0);
}

bool __stdcall fog_layers_begin(void *context);

// Draws the fog over the view: layers by depth, or one plain color, as the fog mode asks.
// @retail 0x25d50
void fog_layers_draw(void)
{
	if (!g_transparent_objects_rendering)
	{
		if (g_frame_storage.fog_mode == _fog_mode_layers ||
			g_frame_storage.fog_mode == _fog_mode_plane_as_first_layer ||
			g_frame_storage.fog_mode == _fog_mode_plane_as_second_layer ||
			g_frame_storage.draws_layers_with_plane)
			screen_quad_draw((t_screen_quad_begin)fog_layers_begin, NULL, fog_layers_vertex, NULL, 0);
		else if (g_frame_storage.fog_mode == _fog_mode_flat || g_frame_storage.fog_mode == _fog_mode_plane)
			screen_quad_draw((t_screen_quad_begin)fog_flat_begin, NULL, fog_layers_vertex, NULL, 0);
		g_render_state_cache[_render_state_depth_clip_control] = _depth_clip_control_default;
		D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, _depth_clip_control_default);
	}
}

byte g_fog_sheets_blend_requested, g_fog_sheets_draw_to_screen;

/* The bitmap tag comes from s_layered_fog_definition in view_projection_and_weather.cpp.
   Each sheet selects a frame of that bitmap. */
struct s_layered_fog_bitmap_view
{
	byte unknown00[0x18];
	long bitmap_index;
};
CHECK_SIZE(s_layered_fog_bitmap_view, 0x1c);
CHECK_OFFSET(s_layered_fog_bitmap_view, bitmap_index, 0x18);

// Blending skips row zero. The other four rows each hold one s_layered_fog_sheet.
struct s_filter_rows
{
	s_layered_fog_sheet unused_row, first, second, third, fourth;
};
CHECK_SIZE(s_filter_rows, sizeof(g_layered_fog.rows));

// Sets up the four moving fog bitmaps and returns true to blend them into the half-size target.
// @retail 0x26880
bool __stdcall fog_sheets_blend_begin(void *context)
{
	/* Select the half-size target and bind the four fog sheet bitmaps with wrap and linear filtering. */
	surface_select_with_viewport(_render_target_fog_sheets, 0, false);
	s_layered_fog_bitmap_view const *definition =
		(s_layered_fog_bitmap_view const *)g_tag_instances[g_frame_storage.sheets_tag_index & k_tag_index_mask].bytes;
	for (long stage = 0; stage < (long)k_screen_quad_texture_count; ++stage)
	{
		s_layered_fog_sheet const &sheet = ((s_layered_fog_sheet const *)g_layered_fog.rows)[stage + 1];
		texture_stage_bind_tag_bitmap(definition->bitmap_index, (short)sheet.bitmap, (short)stage, 0.0f);
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_WRAP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
		sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
	}

	/* Disable blending, depth, stencil and culling for the fog sheet draw. */
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_all);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
	device_state_write_cached(D3DRS_ZBIAS, 0);

	/* Combine the four sheets into one value, or pack them into separate channels when cut separately. */
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_all_four;
	if (!g_layered_fog.cuts_sheets_separately)
	{
		g_render_pixel_shader_definition.PSCombinerCount = 4 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSConstant0[0] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->first.color);
#pragma inline_depth(0)
		g_render_pixel_shader_definition.PSConstant1[0] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->second.color);
		g_render_pixel_shader_definition.PSConstant0[1] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->third.color);
		g_render_pixel_shader_definition.PSConstant1[1] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->fourth.color);
#pragma inline_depth(255)
		// Each sheet lets through one minus its coverage. The product gives the fraction
		// still visible through all four sheets. The final stage inverts it to get coverage.
		g_render_pixel_shader_definition.PSRGBInputs[2] =
			PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_inverted, _combiner_texture1 | k_combiner_inverted,
				_combiner_texture2 | k_combiner_inverted, _combiner_texture3 | k_combiner_inverted);
		g_render_pixel_shader_definition.PSRGBOutputs[2] =
			COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
		g_render_pixel_shader_definition.PSRGBInputs[3] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_temporary1, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[3] = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_temporary0 | k_combiner_inverted;
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_inverted, 0);
	}
	else
	{
		g_render_pixel_shader_definition.PSCombinerCount = 3 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSConstant0[0] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->first.color);
#pragma inline_depth(0)
		g_render_pixel_shader_definition.PSConstant1[0] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->second.color);
		g_render_pixel_shader_definition.PSConstant0[1] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->third.color);
		g_render_pixel_shader_definition.PSConstant1[1] = pack_color3f(&((s_filter_rows const *)&g_layered_fog.rows)->fourth.color);
#pragma inline_depth(255)
		g_render_pixel_shader_definition.PSConstant0[2] = k_combiner_red_mask;
		g_render_pixel_shader_definition.PSConstant1[2] = k_combiner_green_mask;
		g_render_pixel_shader_definition.PSRGBInputs[2] =
			PS_COMBINERINPUTS(_combiner_texture1, _combiner_constant0,
				_combiner_texture2, _combiner_constant1);
		g_render_pixel_shader_definition.PSRGBOutputs[2] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = k_combiner_blue_mask;
		// Textures 1, 2 and 3 supply red, green and blue. Texture 0 supplies the output alpha.
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture3, _combiner_constant0, 0, _combiner_temporary0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(0, 0, _combiner_texture0, 0);
	}
	g_render_pixel_shader_definition.PSRGBInputs[0] =
		PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0,
			_combiner_texture1, _combiner_constant1);
	g_render_pixel_shader_definition.PSRGBOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_texture0) | COMBINER_SECOND_PRODUCT_TO(_combiner_texture1) |
			k_combiner_dot_product | k_combiner_second_dot_product;
	g_render_pixel_shader_definition.PSRGBInputs[1] =
		PS_COMBINERINPUTS(_combiner_texture2, _combiner_constant0,
			_combiner_texture3, _combiner_constant1);
	g_render_pixel_shader_definition.PSRGBOutputs[1] =
		COMBINER_PRODUCT_TO(_combiner_texture2) | COMBINER_SECOND_PRODUCT_TO(_combiner_texture3) |
			k_combiner_dot_product | k_combiner_second_dot_product;
	D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
	vertex_shader_select_global_variant(0, 0, _global_vertex_shader_screen_filter);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}

byte g_exposure_curve_table[2][3][k_exposure_histogram_bin_count];
extern long g_render_player_view_count;

/* Returns the render target's texture header, or null if the target has no memory or is pending release. */
static __forceinline void *surface_texture_get(long index)
{
	s_render_target *entry = &g_render_targets[index];
	void *result = NULL;
	if (entry->data && !entry->is_pending_release)
		result = entry->sub_header;
	return result;
}

// Stretches the smoothed brightness range to the full range. Outside mode 0, a higher average raises gamma.
// Mode 1 with one player writes the curve to g_exposure_curve_table. Other cases store an identity mapping.
// Mode 2 applies the curve through a texture and copies the result back.
// @retail 0x24ee0
void exposure_curve_build(s_exposure_curve_state const *state, short mode)
{
	D3DTexture *texture = (D3DTexture *)surface_texture_get(_render_target_exposure_curve);
	texture->Size = 0;
	texture->Format = k_exposure_curve_format;
	long index = state->histogram_index;
	if (index < 0)
		index = 0;
	else if (index > 1)
		index = 1;
	// A brighter average raises gamma except during a reset.
	real low = state->range.smoothed_low;
	real high = state->range.smoothed_high;
	real gamma = 1.0f;
	if (mode)
		gamma += ((state->range.smoothed_average - low) / (high - low)) * k_exposure_gamma_gain;
	// Map the darkest and brightest values to black and white.
	byte curve[k_exposure_histogram_bin_count];
	for (long i = 0; i < k_exposure_histogram_bin_count; ++i)
	{
		real value = (real)i * (1.0f / k_exposure_maximum_bin_real);
		real result;
		if (value <= low)
			result = 0.0f;
		else if (value >= high)
			result = 1.0f;
		else
		{
			result = (real)pow(((double)value - low) / ((double)high - low), (double)gamma);
			if (result < 0.0f)
				result = 0.0f;
			else if (result > 1.0f)
				result = 1.0f;
		}
		byte mapped = (byte)(long)(result * k_exposure_maximum_bin_real + 0.5f);
		curve[i] = mapped;
		// In split screen the shared table leaves every shade unchanged.
		if (mode == _exposure_mode_table && g_render_player_view_count == 1)
		{
			g_exposure_curve_table[index][2][i] = mapped;
			g_exposure_curve_table[index][1][i] = mapped;
			g_exposure_curve_table[index][0][i] = mapped;
		}
		else
		{
			g_exposure_curve_table[index][2][i] = (byte)i;
			g_exposure_curve_table[index][1][i] = (byte)i;
			g_exposure_curve_table[index][0][i] = (byte)i;
		}
	}
	if (mode == _exposure_mode_texture)
	{
		D3DLOCKED_RECT rectangle;
		D3DTexture_LockRect(texture, 0, &rectangle, NULL, 0);
		// Texture rows supply red and blue while columns supply green.
		for (long y = 0; y < k_exposure_curve_size; ++y)
		{
			byte component = curve[y * k_exposure_curve_stride];
			for (long x = 0; x < k_exposure_curve_size; ++x)
			{
				((dword *)rectangle.pBits)[interleave_word_bits((word)y, (word)x)] =
					D3DCOLOR_XRGB(component, curve[x * k_exposure_curve_stride], component);
			}
		}
		// Apply the curve only inside this player's window.
		real bounds[4];
		bounds[0] = (real)(short)g_frame_storage.left;
		bounds[1] = (real)(short)g_frame_storage.right;
		bounds[2] = (real)(short)g_frame_storage.top;
		bounds[3] = (real)(short)g_frame_storage.bottom;
		screen_quad_draw((t_screen_quad_begin)exposure_curve_apply_begin, bounds, screen_quad_default_vertex, NULL, 0);
		screen_quad_draw((t_screen_quad_begin)exposure_curve_apply_begin, bounds, screen_quad_default_vertex, NULL, 1);
	}
}

#include "texture_stage_dimensions.h"
bool render_target_get_size(long index, long *width, long *height);


/* Sets the target, the blending and the depth test. With use_depth, a positive depth draws only where the
   scene is no nearer than that, and a negative one only where it is nearer. */
PRIVATE __forceinline void screen_quad_set_target_states(long target, long blend,
	dword color_write, bool use_depth, bool depth_write, real depth)
{
	if (target != NONE)
		surface_select_with_viewport((short)target, 0, use_depth);
	if (blend != NONE)
		render_state_set_blend_mode((short)blend);
	g_render_state_cache[_render_state_color_write_mask] = color_write;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, color_write);
	g_render_state_cache[_render_state_depth_mode] = use_depth ? D3DZB_USEW : _depth_mode_off;
	D3DDevice_SetRenderState(D3DRS_ZENABLE, g_render_state_cache[_render_state_depth_mode]);
	g_render_state_cache[_render_state_depth_bias] = 0;
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
	g_render_state_cache[_render_state_alpha_test_enabled] = FALSE;
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	g_render_state_cache[_render_state_cull_mode] = _cull_mode_none;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, _cull_mode_none);
	g_render_state_cache[_render_state_stencil_enabled] = FALSE;
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, FALSE);
	if (use_depth)
	{
		g_render_state_depth_function = depth < 0.0f ? D3DCMP_GREATER : D3DCMP_LESSEQUAL;
		D3DDevice_SetRenderState(D3DRS_ZFUNC, g_render_state_depth_function);
		g_render_state_depth_write_enabled = depth_write;
		D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, g_render_state_depth_write_enabled);
	}
	vertex_shader_select_global_variant(0, 0, _global_vertex_shader_screen_filter);
}

// Draws a rectangle on a target with up to four textures, their samples spread by a distance.
// @retail 0x34a90
void __stdcall screen_quad_draw_textures(long target, long blend, dword color_write,
	bool use_depth, bool depth_write, real depth, real distortion, real scale,
	long count, bool full_surface, bool viewport_textures)
{
	long width = 0;
	long height = 0;
	if (target != NONE)
		render_target_get_size(target, &width, &height);
	else
		render_target_get_size(g_render_main_target_index, &width, &height);
	// The rectangle covers the whole target or just this view.
	real bounds[4];
	if (full_surface)
	{
		bounds[0] = 0.0f;
		bounds[2] = 0.0f;
		bounds[1] = (real)width;
		bounds[3] = (real)height;
	}
	else
	{
		bounds[0] = (real)g_render_view_storage.camera.left;
		bounds[2] = (real)g_render_view_storage.camera.top;
		bounds[1] = (real)g_render_view_storage.camera.right;
		bounds[3] = (real)g_render_view_storage.camera.bottom;
	}
	real inverse_x = 1.0f / width;
	real inverse_y = 1.0f / height;
	s_screen_quad_parameters parameters;
	// Negative depth selects pixels nearer than the given distance.
	parameters.depth = depth >= 0.0f ? depth : 0.0f - depth;
	parameters.distortion = distortion;
	// Map target pixels into each texture or its window.
	for (long i = 0; i < count; ++i)
	{
		long texture_width, texture_height;
		if (viewport_textures)
		{
			texture_width = g_render_view_storage.camera.right - g_render_view_storage.camera.left;
			texture_height = g_render_view_storage.camera.bottom - g_render_view_storage.camera.top;
			parameters.offsets[i].x = (real)g_render_view_storage.camera.left;
			parameters.offsets[i].y = (real)g_render_view_storage.camera.top;
		}
		else
		{
			parameters.offsets[i].x = 0.0f;
			parameters.offsets[i].y = 0.0f;
			texture_width = g_texture_stage_dimensions.width[i];
			texture_height = g_texture_stage_dimensions.height[i];
		}
		parameters.scales[i].x = texture_width * inverse_x;
		parameters.scales[i].y = texture_height * inverse_y;
		parameters.weights[i] = 0.0f;
	}

	parameters.low = 0.0f;
	parameters.high = 0.0f;
	parameters.scale = scale;
	parameters.count = count;
	screen_quad_set_target_states(target, blend, color_write, use_depth, depth_write, depth);
	screen_quad_draw(NULL, bounds, (t_screen_quad_vertex)screen_quad_get_vertex_attribute, NULL, (long)&parameters);
}

// Draws a 20 by 30 grid with four textures. The default callback pulls samples toward the center for positive
// weights and pushes them away for negative weights. If low and high differ, the weight varies with radius.
// @retail 0x34d90
void screen_grid_draw_radial(long target, real const *weights, long blend, dword color_write,
	bool use_depth, bool depth_write, real depth, real low, real high,
	bool full_surface, t_screen_quad_vertex vertex)
{
	long width = 0, height = 0;
	if (target != NONE)
		render_target_get_size(target, &width, &height);
	else
		render_target_get_size(g_render_main_target_index, &width, &height);
	real bounds[4];
	if (full_surface)
	{
		bounds[0] = 0.0f;
		bounds[2] = 0.0f;
		bounds[1] = (real)width;
		bounds[3] = (real)height;
	}
	else
	{
		bounds[0] = (real)g_render_view_storage.camera.left;
		bounds[2] = (real)g_render_view_storage.camera.top;
		bounds[1] = (real)g_render_view_storage.camera.right;
		bounds[3] = (real)g_render_view_storage.camera.bottom;
	}

	real inverse_x = 1.0f / width;
	real inverse_y = 1.0f / height;
	s_screen_quad_parameters parameters;
	parameters.depth = depth >= 0.0f ? depth : 0.0f - depth;
	parameters.distortion = 0.0f;
	for (long i = 0; i < (long)k_screen_quad_texture_count; ++i)
	{
		parameters.offsets[i].x = 0.0f;
		parameters.offsets[i].y = 0.0f;
		parameters.scales[i].x = g_texture_stage_dimensions.width[i] * inverse_x;
		parameters.scales[i].y = g_texture_stage_dimensions.height[i] * inverse_y;
		parameters.weights[i] = weights[i];
	}

	parameters.low = low;
	parameters.high = high;
	parameters.scale = 1.0f;
	parameters.count = k_screen_quad_texture_count;
	screen_quad_set_target_states(target, blend, color_write, use_depth, depth_write, depth);
	t_screen_quad_vertex chosen = vertex ? vertex : (t_screen_quad_vertex)screen_quad_get_vertex_attribute;
	screen_grid_draw(NULL, bounds, chosen, NULL, k_radial_grid_columns, k_radial_grid_rows, (long)&parameters);
}

/* Has the graphics device call exposure_histogram_read_back once it has drawn everything up to this point. */
static __forceinline void histogram_callback_insert(s_exposure_state *state)
{
	D3DDevice_InsertCallback(D3DCALLBACK_WRITE, (D3DCALLBACK)exposure_histogram_read_back, (dword)state);
}

// Updates the exposure curve and schedules brightness measurements.
// This declaration keeps exposure_update out of line for the original compiler.
__declspec(noinline) void exposure_update(s_exposure_state *state, real *histogram, short mode);
// Updates the exposure curve and schedules brightness measurements. The frame renderer resets the range
// and rebuilds the curve. Measuring modes sample every eighth frame and rebuild the curve then, except
// that texture mode rebuilds it every frame. Measurements use state and histogram after the draw.
// @retail 0x245c0
void exposure_update(s_exposure_state *state, real *histogram, short mode)
{
	state->curve.histogram = histogram;
	switch (mode)
	{
	case _exposure_mode_table:
	case _exposure_mode_texture:
	case _exposure_mode_measure_only:
		if (!(state->frame_count & k_exposure_update_frame_mask))
		{
			exposure_sample_draw();
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
			histogram_callback_insert(state);
		}
		break;
	default:
		state->curve.range.low = 0.0f;
		state->curve.range.high = k_exposure_reset_high;
		state->curve.range.average = k_exposure_reset_average;
		state->curve.range.smoothed_low = 0.0f;
		state->curve.range.smoothed_high = k_exposure_reset_high;
		state->curve.range.smoothed_average = k_exposure_reset_average;
		state->frame_count = 0;
		break;
	}
	if (mode == _exposure_mode_texture || !(state->frame_count & k_exposure_update_frame_mask))
		exposure_curve_build(&state->curve, mode);
	++state->frame_count;
}

// Clamps samples to the texture edges and uses the given filter at the base level.
PRIVATE __forceinline void screen_quad_set_sampler(long stage, D3DTEXTUREFILTERTYPE filter)
{
	sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
	sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
	sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(stage, D3DTSS_MAGFILTER, filter);
	sampler_state_write(stage, D3DTSS_MINFILTER, filter);
	sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
}

// Copies one render target to another without filtering, within the camera rectangle.
// @retail 0x351a0
void __stdcall render_target_copy(long texture, long target)
{
	surface_select_with_viewport((short)target, 0, true);
	texture_stage_bind_render_target(0, (short)texture);
	screen_quad_set_sampler(0, D3DTEXF_POINT);
#pragma inline_depth(0)
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
#pragma inline_depth(255)
	device_state_write_cached(D3DRS_ZBIAS, 0);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
#pragma inline_depth(0)
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
#pragma inline_depth(255)
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_texture0;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_texture0 | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
		render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	screen_quad_draw_textures(target, NONE, k_color_write_all, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
}

// Copies the camera rectangle of the current screen target to another.
// The stipple mask selects which pixels to draw. Sets its opacity to 1, drawing every pixel,
// unless the opacity already differs from 1 by less than 0.0001.
// With multiple set, the shader averages the first two samples and the last two, then averages those
// results for both color and alpha. Otherwise it copies one sample.
// @retail 0x352e0
void __stdcall render_target_copy_screen(long target, bool multiple)
{
	long count = multiple ? (long)k_screen_quad_texture_count : 1;
	/* The address keeps multiple on the stack to match the original's code. */
	bool const *multiple_reference = &multiple;
	if (!(fabs(g_stipple_opacity - 1.0f) < k_real_epsilon))
	{
		D3DDevice_SetStipple(opacity_mask_for_value(1.0f));
		g_stipple_opacity = 1.0f;
	}
	// All samples read the same picture. In the four-sample case the draw offsets their coordinates.
	if (target == NONE)
		target = _render_target_fog_sheets;
	for (long stage = 0; stage < count; ++stage)
	{
		texture_stage_bind_render_target((short)stage, (short)g_render_main_target_index);
		screen_quad_set_sampler(stage, D3DTEXF_LINEAR);
	}
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	dword output;
	if (*multiple_reference)
	{
		output = COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_all_four;
		g_render_pixel_shader_definition.PSCombinerCount = 4 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSAlphaInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_one,
				_combiner_texture1 | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaInputs[1] =
			PS_COMBINERINPUTS(_combiner_texture2 | k_combiner_alpha, _combiner_one,
				_combiner_texture3 | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[1] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSAlphaInputs[2] =
			PS_COMBINERINPUTS(_combiner_temporary0 | k_combiner_alpha, _combiner_one,
				_combiner_temporary1 | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[2] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_one,
			_combiner_texture1, _combiner_one);
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(_combiner_texture2, _combiner_one,
			_combiner_texture3, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[1] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one,
			_combiner_temporary1, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[2] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
	}
	else
	{
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSAlphaInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_one, 0, 0);
		output = COMBINER_PRODUCT_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_one, 0, 0);
	}
	g_render_pixel_shader_definition.PSAlphaOutputs[0] = output;
	g_render_pixel_shader_definition.PSRGBOutputs[0] = output;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_temporary0;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
	screen_quad_draw_textures(target, _blend_mode_off, k_color_write_all, false, false, 1.0f,
		*multiple_reference ? 0.5f : 0.0f, 1.0f, count, true, true);
}

void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);
// Draws a bitmap on the screen or a transition target. Either simple or zero_simple_alpha skips the tint.
// The simple shader scales the bitmap's alpha by strength. With zero_simple_alpha it sends zero alpha
// to the blender, so the usual inverse source alpha factor leaves the destination color at full strength.
// zero_tinted_alpha sets the tinted shader's output alpha to zero. On the alternate target
// it also selects the alternate blend operation with either shader.
// Without rectangles it draws the whole bitmap in the middle of the 640 by 480 screen, moved down by
// center_shift_y.
// @retail 0x2a8d0
void __stdcall screen_transition_draw_bitmap(long tag, long bitmap_index, real const *source,
	real const *destination, long center_shift_y, color3f const *color,
	real strength, bool zero_tinted_alpha, bool inverse, bool alternate_target,
	bool screen_target, bool simple, bool zero_simple_alpha)
{
	/* Check whether the transition is active and find the bitmap's pixel size. */
	if ((!g_screen_transition_drawing.state.is_blur_enabled && !g_screen_transition_drawing.state.is_distortion_enabled) || strength < 0.0f)
		return;
	if (strength > 1.0f)
		strength = 1.0f;
	else if (!(strength > 0.0f))
		return;
	if (!g_screen_transition_drawing.state.is_distortion_enabled && alternate_target)
		return;
	real default_source[4];
	real default_destination[4];
	point2f size = { 1.0f, 1.0f };
	s_bitmap_tag *definition = tag != NONE ? g_tag_instances[tag & k_tag_index_mask].bitmap : NULL;
	if (tag != NONE && bitmap_index >= 0 && bitmap_index < definition->bitmap_count)
	{
		s_bitmap_element *bitmap = &definition->bitmaps[bitmap_index];
		real bitmap_width = (real)bitmap->width;
		size.x = 1.0f > bitmap_width ? 1.0f : bitmap_width;
		real bitmap_height = (real)bitmap->height;
		size.y = 1.0f > bitmap_height ? 1.0f : bitmap_height;
	}

	/* Select the target surface, set blend states and bind the bitmap. */
	if (alternate_target)
		surface_select_with_viewport(g_screen_transition_drawing.state.alternate_target, 0, false);
	else if (screen_target)
		surface_select_with_viewport(_render_target_frame_buffer, 0, false);
	else
		surface_select_with_viewport(g_screen_transition_drawing.state.primary_target, 0, false);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
	device_state_write_cached(D3DRS_SRCBLEND, inverse ? (int)k_blend_factor_target_color : D3DBLEND_ONE);
	device_state_write_cached(D3DRS_DESTBLEND, inverse ? (int)k_blend_factor_zero : D3DBLEND_INVSRCALPHA);
	device_state_write_cached(D3DRS_BLENDOP, zero_tinted_alpha && alternate_target ?
		(int)k_transition_alternate_blend_op : D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
	device_state_write_cached(D3DRS_ZBIAS, 0);
	texture_stage_bind_typed_bitmap(0, _bitmap_type_flat, tag, 0, (short)bitmap_index, 0.0f);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
#pragma inline_depth(0)
	texture_stage_state_write_direct(0, D3DTSS_MIPMAPLODBIAS, 0);
	texture_stage_state_write_direct(0, D3DTSS_MAXMIPLEVEL, 0);
	texture_stage_state_write_direct(0, D3DTSS_COLORSIGN, 0);
	texture_stage_state_write_direct(0, D3DTSS_ALPHAKILL, 0);
#pragma inline_depth(255)
	texture_stages_apply();

	/* Build the pixel shader for tinted fade or simple alpha scaling and bind the quad vertex shader.
	   In the tinted shader, inverse sends the first stage's sum back to texture register 0.
	   The next stage reads that register. */
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	if (!simple && !zero_simple_alpha)
	{
		g_render_pixel_shader_definition.PSCombinerCount = 2 | k_combiner_constants_per_stage;
		real unclamped_alpha = 1.0f - g_screen_transition_drawing.state.initial_fade;
		real alpha;
		if (unclamped_alpha < 0.0f)
			alpha = 0.0f;
		else
		{
			alpha = 1.0f;
			if (!(unclamped_alpha > 1.0f))
				alpha = unclamped_alpha;
		}
		g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(alpha);
		g_render_pixel_shader_definition.PSConstant1[0] = k_combiner_blue_mask;
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_one,
			_combiner_constant1, _combiner_constant0 | k_combiner_alpha);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_SUM_TO(inverse ? (long)_combiner_texture0 : 0);
		g_render_pixel_shader_definition.PSConstant0[1] = pack_alpha_and_color3f(strength, color);
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0,
			_combiner_texture0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha);
		g_render_pixel_shader_definition.PSRGBOutputs[1] =
			COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
		// The inverse blend fades the rings as the transition ends.
		unclamped_alpha = 1.0f - g_screen_transition_drawing.state.final_fade;
		if (unclamped_alpha < 0.0f)
			alpha = 0.0f;
		else
		{
			alpha = 1.0f;
			if (!(unclamped_alpha > 1.0f))
				alpha = unclamped_alpha;
		}
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_alpha(alpha);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(_combiner_product_ef,
			inverse ? (_combiner_constant0 | k_combiner_alpha) : _combiner_one, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(_combiner_temporary0,
			_combiner_temporary1, zero_tinted_alpha ? 0 : (_combiner_temporary1 | k_combiner_alpha), 0);
	}
	else
	{
		// The simpler shader scales the bitmap's alpha without tinting it.
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
#pragma inline_depth(0)
		g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(strength > 1.0f ? 1.0f : strength);
#pragma inline_depth(255)
		g_render_pixel_shader_definition.PSAlphaInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha,
				0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_texture0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_texture0 | k_combiner_alpha,
				0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(0, 0,
			zero_simple_alpha ? 0 : (_combiner_texture0 | k_combiner_alpha), 0);
	}
	pixel_shader_apply(&g_render_pixel_shader_definition);
	vertex_shader_select_global(_global_vertex_shader_screen_filter);
	vertex_shader_apply(g_shader_cache.binding_cache);

	/* Fill in default centered rectangles if none were supplied and emit the quad. */
	default_source[0] = 0.0f;
	default_source[2] = 0.0f;
	default_source[1] = size.x;
	default_source[3] = size.y;
	default_destination[0] = k_screen_center_x - (size.x * 0.5f);
	default_destination[2] = k_screen_center_y - (size.y * 0.5f) + center_shift_y;
	default_destination[1] = k_screen_center_x + (size.x * 0.5f);
	default_destination[3] = center_shift_y + (size.y * 0.5f) + k_screen_center_y;
	if (!source)
		source = default_source;
	if (!destination)
		destination = default_destination;
	D3DDevice_Begin(D3DPT_TRIANGLEFAN);
	real inverse_height = 1.0f / size.y;
#pragma inline_depth(0)
	D3DDevice_SetVertexData2f(1, source[0] * (1.0f / size.x), source[2] * inverse_height);
	D3DDevice_SetVertexData4f(0, destination[0], destination[2], k_maximum_depth, k_maximum_depth);
	D3DDevice_SetVertexData2f(1, source[1] * (1.0f / size.x), source[2] * inverse_height);
	D3DDevice_SetVertexData4f(0, destination[1], destination[2], k_maximum_depth, k_maximum_depth);
	D3DDevice_SetVertexData2f(1, source[1] * (1.0f / size.x), source[3] * inverse_height);
	D3DDevice_SetVertexData4f(0, destination[1], destination[3], k_maximum_depth, k_maximum_depth);
	D3DDevice_SetVertexData2f(1, source[0] * (1.0f / size.x), source[3] * inverse_height);
	D3DDevice_SetVertexData4f(0, destination[0], destination[3], k_maximum_depth, k_maximum_depth);
#pragma inline_depth(255)
	D3DDevice_End();
}

// Returns the determinant used to invert a node rotation.
static inline real basis_determinant(matrix3x3 const *basis)
{
	real determinant = basis->left.k * basis->forward.j * basis->up.i;
	determinant += basis->forward.k * basis->up.j * basis->left.i;
	determinant += basis->up.k * basis->left.j * basis->forward.i;
	determinant -= basis->left.k * basis->up.j * basis->forward.i;
	determinant -= basis->up.k * basis->forward.j * basis->left.i;
	determinant -= basis->forward.k * basis->left.j * basis->up.i;
	return determinant;
}

// Caches lighting in each node's coordinates and returns true even if the object needs no new entry.
// The table holds 24 objects per frame. A full table skips new objects and also returns true.
// Only a failed render memory allocation returns false. Each region uses up to two node positions
// to sample the light. The center parameter is unused.
// @retail 0x23690
bool __stdcall light_transfer_light_object(s_coefficient_layout const *layout, long detail_level, long object_index,
	s_render_model_matrix_set const *matrix_set, long region_count, byte const *section_indices,
	long render_model_index, point3f const *center)
{
	bool result = true;
	{
		/* Skip objects already cached at a usable detail level or when the table is full. */
		bool found = false;
		for (short i = 0; i < g_light_transfer_entry_count; ++i)
		{
			if (g_light_transfer_objects[i].object_index == object_index)
				found = true;
		}
		// The light fits one level of detail alone. An earlier window may have shown the object at another one. The
		// original then leaves the object without light in this window, a flat shape.
		PORT_SET_IF(found && split_screen_has_full_detail() && light_transfer_forget_other_detail(object_index, detail_level), found, false);
		if (found || g_light_transfer_entry_count >= k_light_transfer_object_limit)
			goto done;
		g_light_transfer_objects[g_light_transfer_entry_count].object_index = object_index;
		g_light_transfer_objects[g_light_transfer_entry_count].detail_level = (short)detail_level;

		/* Prepare fallback overhead light when the structure has no matching baked samples. */
		bool use_samples = false;
		if (structure_has_matching_samples())
			use_samples = true;
		real red[k_light_transfer_coefficient_capacity], green[k_light_transfer_coefficient_capacity],
			blue[k_light_transfer_coefficient_capacity];
		// Unmatched lighting gives white light from above. A matching structure with no samples
		// gives green light from above in light_samples_evaluate_at_point.
		if (!use_samples)
		{
			vector3f direction = { 0.0f, 0.0f, -1.0f };
			spherical_harmonics_evaluate_directional_light(&direction, layout->order,
				1.0f, 1.0f, 1.0f, red, green, blue);
		}

		/* Locate the detail level's transfer coefficients and allocate frame memory for all regions. */
		real const *coefficients = layout->data;
		long level = MIN(k_light_transfer_max_detail_level - detail_level, layout->level_count - 1);
		// The references keep the level pointer and its offset separate for the original compiler.
		s_light_transfer_level const *const &level_record = &layout->levels[level];
		long level_offset = level_record->offset;
		long const &offset = level_offset;
		coefficients += offset;
		long stride = layout->groups * LIGHT_TRANSFER_GROUP_STRIDE(layout->columns);
		// The separate pointer for counting nodes matches the original's code.
		s_render_model_matrix_set const *region_matrices = matrix_set;
		long total = light_transfer_set_region_offsets(region_count, region_matrices,
			&g_light_transfer_objects[g_light_transfer_entry_count], stride);
		long bytes = total * stride * sizeof(real);
		if (!bytes)
			goto done;
		long handle = render_memory_allocate(bytes);
		if (handle != NONE)
		{
			/* Sample and rotate the light into node space for up to two nodes per region. */
			real *output = table_entry_data(handle);
			g_light_transfer_objects[g_light_transfer_entry_count].data_handle = handle;
			long region_index = 0;
			if (region_index < region_count)
				for (; region_index < region_count; ++region_index)
				{
					short const *pair = matrix_set->region_matrix_ranges[region_index];
					long region_node_count = (word)pair[1];
					// The transform reader takes the matrix as three consecutive rows of four reals.
					// Byte indexing reaches transforms[pair[0]].rows[0] with the original's code.
					real const *source = (real const *)((byte const *)matrix_set->transforms +
						pair[0] * (long)sizeof(s_node_matrix));
					if (!region_node_count)
						continue;
					transform4x3f matrix;
					matrix3x3 rotation;
					real rotated_red[k_light_transfer_coefficient_capacity], rotated_green[k_light_transfer_coefficient_capacity],
						rotated_blue[k_light_transfer_coefficient_capacity];
					real determinant;
					transform_from_matrix_rows(source, &matrix);
					if (use_samples)
					{
						s_level_lightmap const *lightmap = g_level_baked_lighting->lighting;
						point3f const *position = object_section_get_node_position(
							render_model_index, section_indices, region_index, object_index, 0);
						if (position)
						{
							light_samples_evaluate_at_point(&lightmap->samples, red, green, blue,
								layout->order, &g_light_transfer_objects[g_light_transfer_entry_count].light_direction, position);
						}
					}
					// Undo the node's rotation before applying the model's coefficients.
					determinant = basis_determinant(&matrix.rotation);
					matrix3x3_adjugate_over_determinant(&matrix.rotation, determinant, &rotation);
					spherical_harmonics_rotate(rotated_red, (real const *)&rotation, red, k_spherical_harmonics_order);
					spherical_harmonics_rotate(rotated_green, (real const *)&rotation, green, k_spherical_harmonics_order);
					spherical_harmonics_rotate(rotated_blue, (real const *)&rotation, blue, k_spherical_harmonics_order);
					light_transfer_apply_coefficients(layout, coefficients, rotated_red, rotated_green, rotated_blue, output);
					output += stride;
					// A second node uses its own position and orientation.
					if (region_node_count > 1)
					{
						transform_from_matrix_rows(source + k_node_matrix_real_count, &matrix);
						determinant = basis_determinant(&matrix.rotation);
						matrix3x3_adjugate_over_determinant(&matrix.rotation, determinant, &rotation);
						if (use_samples)
						{
							s_level_lightmap const *lightmap = g_level_baked_lighting->lighting;
							point3f const *position = object_section_get_node_position(
								render_model_index, section_indices, region_index, object_index, 1);
							if (position)
							{
								light_samples_evaluate_at_point(&lightmap->samples, red, green, blue,
									layout->order, &g_light_transfer_objects[g_light_transfer_entry_count].light_direction, position);
							}
						}
						spherical_harmonics_rotate(rotated_red, (real const *)&rotation, red, k_spherical_harmonics_order);
						spherical_harmonics_rotate(rotated_green, (real const *)&rotation, green, k_spherical_harmonics_order);
						spherical_harmonics_rotate(rotated_blue, (real const *)&rotation, blue, k_spherical_harmonics_order);
						light_transfer_apply_coefficients(layout, coefficients, rotated_red, rotated_green, rotated_blue, output);
						output += stride;
					}
				}
			++g_light_transfer_entry_count;
		}
		else
		{
			result = false;
		}
		goto done;
	}
done:
	return result;
}

// Converts a distance on the two-unit square to a distance on the unit texture.
static inline real halve_coordinate(real value)
{
	return value * 0.5f;
}

/* Turns and scales a corner of the square from -1 to 1 and gives it as a texture coordinate, where the square
   is 0 to 1. */
static inline void texture_corner_rotate(real x, real y, real cosine, real sine,
	real scale, real *coordinates)
{
	coordinates[0] = halve_coordinate((x * cosine - y * sine) * scale + 1.0f);
	coordinates[1] = halve_coordinate((x * sine + y * cosine) * scale + 1.0f);
}

// Draws two bitmaps from one tag at screen center, each with its own rotation and scale.
// The shader adds their colors weighted by first_alpha and second_alpha. It sends zero alpha
// to the blender, so the picture underneath keeps its full strength.
// @retail 0x29b00
void __stdcall screen_transition_draw_rotating_layers(long tag, long first_bitmap, real first_alpha,
	real first_angle, real first_scale, long second_bitmap, real second_alpha,
	real second_angle, real second_scale, bool screen_target)
{
	if ((!g_screen_transition_drawing.state.is_blur_enabled && !g_screen_transition_drawing.state.is_distortion_enabled) || tag == NONE)
		return;

	/* Look up the base bitmap size and set the target and blend states. */
	s_bitmap_tag *definition = g_tag_instances[tag & k_tag_index_mask].bitmap;
	real width = 1.0f, height = 1.0f;
	if (definition->bitmap_count > 0)
	{
		s_bitmap_element *bitmap = definition->bitmaps;
		width = (real)bitmap->width;
		height = (real)bitmap->height;
	}
	if (screen_target)
		surface_select_with_viewport(_render_target_frame_buffer, 0, false);
	else
		surface_select_with_viewport(g_screen_transition_drawing.state.primary_target, 0, false);
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
	device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
	device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
	device_state_write_cached(D3DRS_ZBIAS, 0);

	/* Bind both layer bitmaps with clamped linear filtering. */
	long stage = 0;
	do
	{
		texture_stage_bind_typed_bitmap((short)stage, _bitmap_type_flat, tag, 0,
			(short)(stage == 0 ? first_bitmap : second_bitmap), 0.0f);
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
		sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
		sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
		sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
		sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
		++stage;
	} while (stage < 2);
	texture_stages_apply();

	/* Set the pixel shader to sum the two weighted layers and apply the quad vertex shader. */
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_two;
	g_render_pixel_shader_definition.PSCombinerCount = 2 | k_combiner_constants_per_stage;
	g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(first_alpha < 0.0f ? 0.0f : first_alpha > 1.0f ? 1.0f : first_alpha);
	g_render_pixel_shader_definition.PSConstant1[0] = pack_alpha(second_alpha < 0.0f ? 0.0f : second_alpha > 1.0f ? 1.0f : second_alpha);
	g_render_pixel_shader_definition.PSRGBInputs[0] =
		PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0 | k_combiner_alpha,
			_combiner_texture1, _combiner_constant1 | k_combiner_alpha);
	g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_temporary0;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
	pixel_shader_apply(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
		render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);

	/* Compute the centered screen quad and each layer's rotated texture coordinates. */
	real scale = first_scale > second_scale ? first_scale : second_scale;
	if (scale > 0.0f)
	{
		real inverse_scale = 1.0f / scale;
		first_scale *= inverse_scale;
		second_scale *= inverse_scale;
	}
	real half_width = (scale * width) * 0.5f;
	real half_height = (scale * height) * 0.5f;
	real bounds[4];
	bounds[0] = k_screen_center_x - half_width;
	bounds[2] = k_screen_center_y - half_height;
	bounds[1] = k_screen_center_x + half_width;
	bounds[3] = k_screen_center_y + half_height;
	if (first_scale == 0.0f)
		first_scale = 1.0f;
	if (second_scale == 0.0f)
		second_scale = 1.0f;
	real first_coordinates[8], second_coordinates[8];
	real cosine = (real)cos(first_angle), sine = (real)sin(first_angle);
	texture_corner_rotate(-1.0f, -1.0f, cosine, sine, first_scale, &first_coordinates[0]);
	texture_corner_rotate(1.0f, -1.0f, cosine, sine, first_scale, &first_coordinates[2]);
	texture_corner_rotate(1.0f, 1.0f, cosine, sine, first_scale, &first_coordinates[4]);
	texture_corner_rotate(-1.0f, 1.0f, cosine, sine, first_scale, &first_coordinates[6]);
	real second_cosine = (real)cos(second_angle), second_sine = (real)sin(second_angle);
	texture_corner_rotate(-1.0f, -1.0f, second_cosine, second_sine, second_scale, &second_coordinates[0]);
	texture_corner_rotate(1.0f, -1.0f, second_cosine, second_sine, second_scale, &second_coordinates[2]);
	texture_corner_rotate(1.0f, 1.0f, second_cosine, second_sine, second_scale, &second_coordinates[4]);
	texture_corner_rotate(-1.0f, 1.0f, second_cosine, second_sine, second_scale, &second_coordinates[6]);

	/* Emit the quad with both sets of texture coordinates. */
	D3DDevice_Begin(D3DPT_TRIANGLEFAN);
	D3DDevice_SetVertexData2f(1, first_coordinates[0], first_coordinates[1]);
	D3DDevice_SetVertexData2f(2, second_coordinates[0], second_coordinates[1]);
	D3DDevice_SetVertexData4f(0, bounds[0], bounds[2], k_maximum_depth, k_maximum_depth);
	D3DDevice_SetVertexData2f(1, first_coordinates[2], first_coordinates[3]);
	D3DDevice_SetVertexData2f(2, second_coordinates[2], second_coordinates[3]);
	D3DDevice_SetVertexData4f(0, bounds[1], bounds[2], k_maximum_depth, k_maximum_depth);
	D3DDevice_SetVertexData2f(1, first_coordinates[4], first_coordinates[5]);
	D3DDevice_SetVertexData2f(2, second_coordinates[4], second_coordinates[5]);
	D3DDevice_SetVertexData4f(0, bounds[1], bounds[3], k_maximum_depth, k_maximum_depth);
	D3DDevice_SetVertexData2f(1, first_coordinates[6], first_coordinates[7]);
	D3DDevice_SetVertexData2f(2, second_coordinates[6], second_coordinates[7]);
	D3DDevice_SetVertexData4f(0, bounds[0], bounds[3], k_maximum_depth, k_maximum_depth);
	D3DDevice_End();
}

struct s_bitmap_view;
#include "texture_stage_storage.h"


/* A strip of screen_transition_draw_scrolling_strips. y is the height of its top edge above the middle
   of the screen in pixels, and speed the bitmap widths it moves in a second. */
struct s_scrolling_strip
{
	long y;
	real speed;
	long unused;
};

// Draws the bitmaps of a tag as five strips across the whole screen that scroll with the game time.
// @retail 0x2a2f0
void __stdcall screen_transition_draw_scrolling_strips(long tag, real alpha)
{
	if (tag != NONE)
	{
		/* Set the vertical positions and scroll speeds of the five strips. */
		s_scrolling_strip records[5];
		records[0].y = 58;
		records[0].speed = 0.01f;
		records[0].unused = 0;
		records[1].y = 64;
		records[1].speed = 0.03f;
		records[1].unused = 0;
		records[2].y = -19;
		records[2].speed = 0.05f;
		records[2].unused = 0;
		records[3].y = -22;
		records[3].speed = 0.08f;
		records[3].unused = 0;
		records[4].y = 60;
		records[4].speed = 0.02f;
		records[4].unused = 0;

		/* Select the back buffer and set blend, pixel shader and vertex shader states. */
		surface_select_with_viewport(_render_target_frame_buffer, 0, false);
		device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_rgb);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
		device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
		device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
		device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
		device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
		device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
		device_state_write_cached(D3DRS_ZBIAS, 0);
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		real unclamped_alpha = alpha;
		if (unclamped_alpha < 0.0f)
			alpha = 0.0f;
		else
		{
			alpha = 1.0f;
			if (!(unclamped_alpha > 1.0f))
				alpha = unclamped_alpha;
		}
		g_render_pixel_shader_definition.PSConstant0[0] = pack_alpha(alpha);
		g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_one, 0, 0);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_texture0);
		g_render_pixel_shader_definition.PSAlphaInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha,
				0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] =
			COMBINER_PRODUCT_TO(_combiner_texture0) | k_combiner_result_doubled;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_texture0 | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_texture0 | k_combiner_alpha, 0);
		D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
		vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
			render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
		vertex_shader_apply(g_shader_cache.binding_cache);

		/* Bind each strip's bitmap and draw it tiled horizontally across the screen. */
		long definition_index = tag & k_tag_index_mask;
		for (long i = 0; i < sizeof(records) / sizeof(records[0]); ++i)
		{
			s_bitmap_tag *definition = g_tag_instances[definition_index].bitmap;
			/* The sizes reuse the memory of the parameters to match the original's code. */
			real &height = *(real *)&tag;
			real &width = alpha;
			height = 1.0f;
			width = 1.0f;
			if (i < definition->bitmap_count)
			{
				s_bitmap_element *bitmap = &definition->bitmaps[i];
				real raw_width = (real)bitmap->width;
				width = 1.0f;
				if (!(raw_width < 1.0f))
					width = raw_width;
				real raw_height = (real)bitmap->height;
				height = 1.0f;
				if (!(raw_height < 1.0f))
					height = raw_height;
			}
			// Extra strips reuse earlier bitmaps in one-pixel tiles.
			long count = g_tag_instances[definition_index].bitmap->bitmap_count;
			s_bitmap_element *selected;
			if (count > 0)
			{
				short index = (short)((short)i % count);
				s_bitmap_tag *group = g_tag_instances[definition_index].bitmap;
				selected = NULL;
				if (group && index >= 0 && index < group->bitmap_count)
					selected = &group->bitmaps[index];
			}
			if (count > 0 && selected->type == _bitmap_type_flat)
				texture_stage_bind_bitmap(0, selected, 0.0f);
			else
			{
				// Use the default bitmap if no flat image is available.
				long fallback = render_globals_get()->default_bitmap.tag_index;
				if (fallback != NONE)
				{
					s_bitmap_tag *fallback_definition = g_tag_instances[fallback & k_tag_index_mask].bitmap;
					if (fallback_definition && fallback_definition->bitmap_count > 0)
					{
						s_bitmap_element *bitmap = fallback_definition->bitmaps;
						if (bitmap)
						{
							g_texture_stage_storage.textures[_texture_stage_row_next_draw][0] =
								bitmap_get_texture_wait((s_bitmap_view *)bitmap, 0.0f);
							long width = bitmap->width;
							long height = bitmap->height;
							g_texture_stage_dimensions.width[0] = width;
							g_texture_stage_dimensions.height[0] = height;
						}
					}
				}
			}
			sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
			sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
			sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
			sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
			sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
			sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
			sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
			sampler_state_write(0, D3DTSS_COLORSIGN, 0);
			sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
			texture_stages_apply();
			// The strip stays fixed while its picture scrolls.
			s_scrolling_strip *line = &records[i];
			real center = k_screen_center_y - ((real)line->y - height * 0.5f);
			box2f bounds;
			bounds.x0 = 0.0f;
			bounds.x1 = k_screen_width_real;
			bounds.y0 = center - height * 0.5f;
			bounds.y1 = center + height * 0.5f;
			real time;
			if (g_game_time_globals && g_game_time_globals->active)
				time = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
			else
				time = 0.0f;
			real offset = 0.0f - line->speed * time;
#pragma inline_depth(0)
			D3DDevice_Begin(D3DPT_TRIANGLEFAN);
			D3DDevice_SetVertexData2f(1, offset, 0.0f);
			D3DDevice_SetVertexData4f(0, bounds.x0, bounds.y0, k_maximum_depth, k_maximum_depth);
			real right = k_screen_width_real / width + offset;
			D3DDevice_SetVertexData2f(1, right, 0.0f);
			D3DDevice_SetVertexData4f(0, bounds.x1, bounds.y0, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2f(1, right, 1.0f);
			D3DDevice_SetVertexData4f(0, bounds.x1, bounds.y1, k_maximum_depth, k_maximum_depth);
			D3DDevice_SetVertexData2f(1, offset, 1.0f);
			D3DDevice_SetVertexData4f(0, bounds.x0, bounds.y1, k_maximum_depth, k_maximum_depth);
#pragma inline_depth(255)
			D3DDevice_End();
		}
	}
}

// Returns the value rounded down to a whole number.
// This declaration keeps the rounding call out of line in the depth ramp.
__declspec(noinline) double __stdcall real_whole_part_below(real value);


// The ramp subtracts the start depth from the scene depth in two parts.
// If the fractional difference is negative, the shader borrows one step from
// the whole part and adds one to the fraction. These words select the inputs
// that make both corrections in the two temporary registers.
#define k_depth_ramp_fraction_inputs 0xcc202d20
#define k_depth_ramp_whole_inputs 0xdd202df1
#define k_depth_ramp_sprite_bias_inputs 0xdd201120
#define k_depth_ramp_sprite_bias 0x80000000

enum
{
	k_depth_ramp_one_alpha_step = 0x1000000,
	k_depth_ramp_alpha_127 = 0x7f000000,
	k_depth_ramp_near_sheet_channels = 0x7f0000ff,
	k_depth_ramp_output_shift = 12,
	k_depth_ramp_double = k_combiner_result_doubled >> k_depth_ramp_output_shift,
	k_depth_ramp_quadruple = k_combiner_result_quadrupled >> k_depth_ramp_output_shift
};

#define FILTER_PIN(x) ((x) < 0.0f ? 0.0f : (x) > 1.0f ? 1.0f : (x))

/* Returns the combiner output word for one part of the slope.
   The stage multiplies its result by 1 at or below threshold, by 2 one step above it and by 4 beyond that. */
PRIVATE __forceinline dword filter_output_shift(long exponent, long threshold)
{
	return ((exponent > threshold + 1 ? k_depth_ramp_quadruple : exponent > threshold ? k_depth_ramp_double : 0)
		<< k_depth_ramp_output_shift) | COMBINER_SUM_TO(_combiner_temporary1);
}

// Encodes the first factor of the slope, either one or two.
PRIVATE __forceinline dword filter_output_first_shift(long exponent)
{
	// This stage has no step for a factor of 4.
	return ((exponent > 0 ? k_depth_ramp_double : 0) << k_depth_ramp_output_shift) |
		COMBINER_SUM_TO(_combiner_temporary1);
}

/* The value rounded down and limited to 0 to 255. direct only changes how the first test rounds, to match the
   original's code. */
#define FILTER_QUANTIZED_BYTE(value, direct) \
	((long)((direct) ? floor((double)(value)) : real_whole_part_below(value)) < 0 ? 0 : \
	(long)real_whole_part_below(value) > k_depth_ramp_byte_maximum ? k_depth_ramp_byte_maximum : \
	(long)real_whole_part_below(value))

/* Sets the blending and depth states of a depth ramp, but for the depth bias, which each caller sets itself.
   The pragmas match the original's code. */
#pragma inline_depth(0)
PRIVATE __forceinline void set_filter_blending(bool additive)
{
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
	device_state_write_cached(D3DRS_SRCBLEND, additive ? D3DBLEND_SRCALPHA : D3DBLEND_CONSTANTCOLOR);
	device_state_write_cached(D3DRS_DESTBLEND, additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
	device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	if (!additive)
		device_state_write_cached(D3DRS_BLENDCOLOR, k_pixel32_rgb_mask);
	device_state_write_cached(D3DRS_ZENABLE, D3DZB_USEW);
	device_state_write_cached(D3DRS_ZWRITEENABLE, FALSE);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
}
#pragma inline_depth(255)

// Returns true when it sets up the pixel shader to map scene depths from low to high onto a fade from 0 to 1.
// Modes 0 to 3 select sprites, layered fog, fog sheets and weather. For sprites, configuration of NONE
// selects an extra texture. An empty or unusable range returns false. On success, depth_out, if supplied,
// receives the adjusted start distance clamped to the camera's near plane.
// The other modes interpret configuration as s_fog_state, s_fog_sheet_ramp or s_weather_layer_ramp.
// @retail 0x3a5c0
bool __stdcall depth_ramp_set_pixel_shader(byte const *configuration, real low, real high, long mode,
	bool center, bool shift, bool clip, bool skip_state, real *depth_out)
{
	/* Normalize the depth bounds against the far plane and select mode-specific limits. */
	// The declaration order and single exit match the original's code.
	bool magnified_depth_range = false;
	byte allows_depth_magnification = false;
	bool allows_negative_start = false;
	real maximum = 1.0f;
	real offset = 0.0f;
	real inverse_distance = 1.0f / g_frame_storage.camera.far_distance;
	low *= inverse_distance;
	high *= inverse_distance;
	switch (mode)
	{
	case _depth_ramp_sprites:
		maximum = k_depth_ramp_sprite_slope_limit;
		allows_depth_magnification = true;
		allows_negative_start = true;
		break;
	case _depth_ramp_layered_fog:
		maximum = k_depth_ramp_fog_slope_limit;
		allows_depth_magnification = false;
		allows_negative_start = true;
		break;
	case _depth_ramp_fog_sheets:
		maximum = k_depth_ramp_sheet_slope_limit;
		allows_depth_magnification = true;
		allows_negative_start = false;
		break;
	case _depth_ramp_weather:
		maximum = k_depth_ramp_weather_slope_limit;
		allows_depth_magnification = false;
		allows_negative_start = false;
		break;
	}
	bool result = false;
	// Magnify short ranges near the camera before rounding the endpoints.
	if (high * k_depth_ramp_near_scale <= 1.0f && allows_depth_magnification)
	{
		low *= k_depth_ramp_near_scale;
		high *= k_depth_ramp_near_scale;
		magnified_depth_range = true;
	}
	low = (real)(long)floor(low * k_depth_ramp_units) * (1.0f / k_depth_ramp_units);
	high = (real)(long)floor(high * k_depth_ramp_units) * (1.0f / k_depth_ramp_units);
	if (high > low)
	{
		/* Clamp steep ramps to the mode's slope limit and fold allowed negative starts into an offset. */
		real inverse_span = 1.0f / (high - low);
		if (inverse_span > maximum)
		{
			real width = 1.0f / maximum;
			inverse_span = maximum;
			// A narrow ramp in the magnified range fails. Otherwise center preserves the midpoint,
			// shift preserves the far end and clip permits widening from the near end.
			if (magnified_depth_range)
				goto failure;
			if (center)
				low = (low + high) * 0.5f - width * 0.5f;
			else if (shift)
				low = high - width;
			else if (!clip)
				goto failure;
		}
		real const slope = inverse_span;
		// Sprites and layered fog can start partly faded at zero depth.
		if (low < 0.0f)
		{
			if (allows_negative_start)
			{
				real unclamped_offset = 0.0f - slope * low;
				if (unclamped_offset < 0.0f)
					offset = 0.0f;
				else
				{
					offset = 1.0f;
					if (!(unclamped_offset > 1.0f))
						offset = unclamped_offset;
				}
			}
			else if (!shift || !clip)
				goto failure;
			low = 0.0f;
		}

		/* Bind the depth buffer on stage 0 and initialize common render states unless skipped. */
		if (!skip_state)
		{
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
			texture_stage_bind_render_target(0, _render_target_depth_as_color);
			sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
			sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
			sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
			sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
			sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
			sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
			sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
			sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
			sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
			sampler_state_write(0, D3DTSS_COLORSIGN, 0);
			sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
			device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_all);
			device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
			device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
			device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
			device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
			device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
			device_state_write_cached(D3DRS_ZWRITEENABLE, FALSE);
#pragma inline_depth(0)
			device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
#pragma inline_depth(255)
			device_state_write_cached(D3DRS_ZBIAS, 0);
			device_state_write_cached(D3DRS_DEPTHCLIPCONTROL, k_depth_clip_control_clamp);
			vertex_shader_select_global(_global_vertex_shader_screen_filter);
			vertex_shader_apply(g_shader_cache.binding_cache);
		}

		/* Build stages 0 through 3 to unpack scene depth and subtract the quantized start value. */
		long fixed = (long)floor(low * k_depth_ramp_units);
		long whole = fixed >> k_depth_ramp_fraction_bits;
		long fraction = fixed & k_depth_ramp_fraction_mask;
		long input = magnified_depth_range ? _combiner_second_vertex_color : _combiner_vertex_color;
		long alpha_input = magnified_depth_range ? _combiner_vertex_color : (_combiner_texture0 | k_combiner_alpha);
		if (whole > k_depth_ramp_byte_maximum)
			fraction = whole = k_depth_ramp_byte_maximum;
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 8 | k_combiner_constants_per_stage | k_combiner_choose_by_high_bit;
		g_render_pixel_shader_definition.PSConstant0[0] = k_combiner_red_mask;
		g_render_pixel_shader_definition.PSConstant1[0] = k_combiner_green_mask;
		// The red and green masks put the two depth channels into separate vertex color registers.
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0,
				_combiner_texture0, _combiner_constant1);
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_PRODUCT_TO(_combiner_vertex_color) | COMBINER_SECOND_PRODUCT_TO(_combiner_second_vertex_color) |
				k_combiner_dot_product | k_combiner_second_dot_product;
		g_render_pixel_shader_definition.PSConstant0[1] = (dword)fraction << k_combiner_alpha_shift;
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(input, _combiner_one,
			_combiner_constant0 | k_combiner_alpha, _combiner_minus_one);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(input, _combiner_one,
			_combiner_constant0 | k_combiner_alpha | k_combiner_subtract_half, _combiner_minus_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSConstant0[2] = (dword)whole << k_combiner_alpha_shift;
		g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(0, 0, _combiner_one, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[2] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_choose_product;
		g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(alpha_input, _combiner_one,
			_combiner_constant0 | k_combiner_alpha, _combiner_minus_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[2] = COMBINER_SUM_TO(_combiner_temporary1);
		g_render_pixel_shader_definition.PSConstant0[3] = k_depth_ramp_one_alpha_step;
		g_render_pixel_shader_definition.PSRGBInputs[3] = k_depth_ramp_fraction_inputs;
		g_render_pixel_shader_definition.PSRGBOutputs[3] = COMBINER_SUM_TO(_combiner_temporary0);
		g_render_pixel_shader_definition.PSAlphaInputs[3] = k_depth_ramp_whole_inputs;
		g_render_pixel_shader_definition.PSAlphaOutputs[3] = COMBINER_SUM_TO(_combiner_temporary1);
		// Split the slope between power-of-two shifts and a remaining factor.
		long exponent = 0;
		while (slope > (real)(1 << exponent))
			exponent++;

		/* Configure stages 4 through 7 and the final combiner for the selected pass mode.
		   For sprites, stages 4 through 6 multiply by powers of two. Stage 7 applies
		   the remaining factor and the first doubling, if needed. The gain adjusts
		   the offset for a ramp that starts below zero before the later multiplications.

		   In the magnified range, stages 6 and 7 also test the original depth's high
		   byte. A depth beyond that range adds one to the fade.
		   The final stage takes alpha from the extra texture or uses 1.
		   The extra texture's alpha first gets multiplied by the vertex alpha.
		   PSConstant0[4] supplies the half-unit bias for the sign test.
		   PSConstant1[6] supplies the adjusted starting offset.
		   PSConstant1[7] supplies the factors for the whole and fractional parts.
		   PSFinalCombinerInputsABCD selects the fade or the starting offset
		   and adds the correction for depths beyond the magnified range. */
		if (mode == _depth_ramp_sprites)
		{
			bool extra_texture = configuration == (byte const *)NONE;
			if (extra_texture)
			{
				if (!skip_state)
				{
					set_filter_blending(true);
					device_state_write_cached(D3DRS_ZBIAS, 0);
				}
				g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_two;
				g_render_pixel_shader_definition.PSAlphaInputs[0] =
					PS_COMBINERINPUTS(_combiner_texture1 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha,
						0, 0);
				g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_texture1);
			}
			g_render_pixel_shader_definition.PSConstant0[4] = k_depth_ramp_sprite_bias;
			g_render_pixel_shader_definition.PSRGBInputs[4] =
				(int)PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_one,
					_combiner_temporary1 | k_combiner_alpha, 0) | (exponent > 3 ? (int)_combiner_one : 0);
			g_render_pixel_shader_definition.PSRGBOutputs[4] = filter_output_shift(exponent, 1);
			g_render_pixel_shader_definition.PSAlphaInputs[4] = k_depth_ramp_sprite_bias_inputs;
			g_render_pixel_shader_definition.PSAlphaOutputs[4] = COMBINER_SUM_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSRGBInputs[5] = PS_COMBINERINPUTS(0, 0, _combiner_one, _combiner_one);
			g_render_pixel_shader_definition.PSRGBOutputs[5] =
				COMBINER_SUM_TO(_combiner_vertex_color) | k_combiner_choose_product;
			g_render_pixel_shader_definition.PSAlphaInputs[5] =
				(int)PS_COMBINERINPUTS(_combiner_temporary1, _combiner_one, _combiner_temporary1, 0) |
					(exponent > 6 ? (int)_combiner_one : 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
			real gain = 1.0f / (exponent > 8 ? 4.0f : exponent > 7 ? 2.0f : 1.0f);
			gain /= exponent > 0 ? 2.0f : 1.0f;
			gain /= slope / (real)(1 << exponent);
			g_render_pixel_shader_definition.PSConstant1[6] = pack_alpha(FILTER_PIN(gain * offset));
			g_render_pixel_shader_definition.PSConstant0[6] = k_depth_ramp_alpha_127;
			g_render_pixel_shader_definition.PSRGBInputs[6] =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_one,
					_combiner_constant1 | k_combiner_alpha, _combiner_one);
			g_render_pixel_shader_definition.PSRGBOutputs[6] = filter_output_shift(exponent, 7);
			g_render_pixel_shader_definition.PSAlphaInputs[6] =
				PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_one,
					_combiner_constant0 | k_combiner_alpha, _combiner_one);
			g_render_pixel_shader_definition.PSAlphaOutputs[6] = COMBINER_SUM_TO(_combiner_temporary0);
			long upper = FILTER_QUANTIZED_BYTE(slope * k_depth_ramp_slope_scale / (real)(1 << exponent), true);
			long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, true);
			g_render_pixel_shader_definition.PSConstant1[7] = ((dword)upper << k_combiner_alpha_shift) | lower;
			g_render_pixel_shader_definition.PSRGBInputs[7] =
				PS_COMBINERINPUTS(0, 0, magnified_depth_range ? _combiner_one : 0, _combiner_one);
			g_render_pixel_shader_definition.PSRGBOutputs[7] =
				COMBINER_SUM_TO(_combiner_second_vertex_color) | k_combiner_choose_product;
			g_render_pixel_shader_definition.PSAlphaInputs[7] =
				PS_COMBINERINPUTS(_combiner_temporary1, _combiner_constant1 | k_combiner_alpha,
					_combiner_temporary0, _combiner_constant1);
			g_render_pixel_shader_definition.PSAlphaOutputs[7] = filter_output_first_shift(exponent);
			g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_alpha(offset);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
				PS_COMBINERINPUTS(_combiner_vertex_color, _combiner_temporary1 | k_combiner_alpha,
					_combiner_constant0 | k_combiner_alpha, _combiner_second_vertex_color);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				(extra_texture ? (_combiner_texture1 | k_combiner_alpha) : _combiner_one) << k_combiner_input_g_shift;
		}
		else if (mode == _depth_ramp_layered_fog)
		{
			// Combine the first distance layer with the flat fog.
			// Stage 0 saves the blue channel of the depth texture as the flat fog's weight.
			// Stages 4 through 6 finish the depth fade. Stage 6 also scales the distance
			// layer's color and opacity by the fraction left after the flat fog.
			// Stage 7 adds the two contributions to opacity. The final stage adds their colors.
			color4f distance_layer, flat_fog;
			distance_layer.alpha = FILTER_PIN(((s_fog_state const *)configuration)->first_layer_amount);
			distance_layer.red = FILTER_PIN(((s_fog_state const *)configuration)->first_layer_color.red *
				((s_fog_state const *)configuration)->first_layer_amount);
			distance_layer.green = FILTER_PIN(((s_fog_state const *)configuration)->first_layer_color.green *
				((s_fog_state const *)configuration)->first_layer_amount);
			distance_layer.blue = FILTER_PIN(((s_fog_state const *)configuration)->first_layer_color.blue *
				((s_fog_state const *)configuration)->first_layer_amount);
			flat_fog.alpha = FILTER_PIN(((s_fog_state const *)configuration)->flat_amount);
			flat_fog.red = FILTER_PIN(((s_fog_state const *)configuration)->flat_color.red);
			flat_fog.green = FILTER_PIN(((s_fog_state const *)configuration)->flat_color.green);
			flat_fog.blue = FILTER_PIN(((s_fog_state const *)configuration)->flat_color.blue);
			if (!skip_state)
			{
				set_filter_blending(false);
				device_state_write_cached(D3DRS_ZBIAS, 0);
			}
			g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(_combiner_texture0, _combiner_one, 0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_vertex_color);
			g_render_pixel_shader_definition.PSAlphaInputs[4] =
				(int)PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_one,
					_combiner_temporary1 | k_combiner_alpha, 0) | (exponent > 3 ? (int)_combiner_one : 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[4] = filter_output_shift(exponent, 1);
			real gain = 1.0f / (exponent > 5 ? 4.0f : exponent > 4 ? 2.0f : 1.0f);
			gain /= exponent > 0 ? 2.0f : 1.0f;
			gain /= slope / (real)(1 << exponent);
			g_render_pixel_shader_definition.PSConstant1[5] = pack_alpha(FILTER_PIN(gain * offset));
			g_render_pixel_shader_definition.PSAlphaInputs[5] =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_one,
					_combiner_constant1 | k_combiner_alpha, _combiner_one);
			g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
			g_render_pixel_shader_definition.PSConstant0[6] = pack_color4f(&distance_layer);
			long upper = FILTER_QUANTIZED_BYTE(slope * k_depth_ramp_slope_scale / (real)(1 << exponent), false);
			long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
			g_render_pixel_shader_definition.PSConstant1[6] = ((dword)upper << k_combiner_alpha_shift) | lower;
			g_render_pixel_shader_definition.PSRGBInputs[6] =
				PS_COMBINERINPUTS(_combiner_constant0, _combiner_vertex_color | k_combiner_alpha | k_combiner_inverted,
					_combiner_constant0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha | k_combiner_inverted);
			g_render_pixel_shader_definition.PSRGBOutputs[6] =
				COMBINER_PRODUCT_TO(_combiner_vertex_color) | COMBINER_SECOND_PRODUCT_TO(_combiner_second_vertex_color);
			g_render_pixel_shader_definition.PSAlphaInputs[6] =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha,
					_combiner_temporary0, _combiner_constant1);
			g_render_pixel_shader_definition.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
			g_render_pixel_shader_definition.PSConstant0[7] = pack_color4f(&flat_fog);
			g_render_pixel_shader_definition.PSAlphaInputs[7] =
				PS_COMBINERINPUTS(_combiner_constant0 | k_combiner_alpha, _combiner_vertex_color | k_combiner_alpha,
					_combiner_temporary1 | k_combiner_alpha, _combiner_second_vertex_color);
			g_render_pixel_shader_definition.PSAlphaOutputs[7] = COMBINER_SUM_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color4f(&flat_fog);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
				PS_COMBINERINPUTS(_combiner_constant0, _combiner_vertex_color | k_combiner_alpha,
					0, _combiner_product_ef);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_vertex_color,
					_combiner_temporary0 | k_combiner_alpha, 0);
		}
		else if (mode == _depth_ramp_fog_sheets)
		{
			// The sheet texture sets opacity between the two limits.
			if (!skip_state)
			{
				set_filter_blending(false);
				device_state_write_cached(D3DRS_ZBIAS, 0);
			}
			g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_two;
			g_render_pixel_shader_definition.PSConstant0[4] = magnified_depth_range ? k_depth_ramp_near_sheet_channels : 0;
			g_render_pixel_shader_definition.PSRGBInputs[4] =
				(int)PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_one,
					_combiner_temporary1 | k_combiner_alpha, 0) | (exponent > 3 ? (int)_combiner_one : 0);
			g_render_pixel_shader_definition.PSRGBOutputs[4] = filter_output_shift(exponent, 1);
			g_render_pixel_shader_definition.PSAlphaInputs[4] =
				PS_COMBINERINPUTS(_combiner_texture0 | k_combiner_alpha, _combiner_constant0,
					_combiner_constant0 | k_combiner_alpha, _combiner_one);
			g_render_pixel_shader_definition.PSAlphaOutputs[4] = COMBINER_SUM_TO(_combiner_temporary0);
			g_render_pixel_shader_definition.PSConstant0[5] = pack_alpha(((s_fog_sheet_ramp const *)configuration)->minimum_sheet_amount);
			g_render_pixel_shader_definition.PSConstant1[5] = pack_alpha(((s_fog_sheet_ramp const *)configuration)->maximum_sheet_amount);
			g_render_pixel_shader_definition.PSRGBInputs[5] =
				PS_COMBINERINPUTS(_combiner_texture1 | k_combiner_alpha | k_combiner_inverted, _combiner_constant0 | k_combiner_alpha,
					_combiner_texture1 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha);
			g_render_pixel_shader_definition.PSRGBOutputs[5] = COMBINER_SUM_TO(_combiner_temporary1);
			g_render_pixel_shader_definition.PSAlphaInputs[5] =
				(int)PS_COMBINERINPUTS(_combiner_temporary1, _combiner_one, _combiner_temporary1, 0) |
					(exponent > 6 ? (int)_combiner_one : 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
			long upper = FILTER_QUANTIZED_BYTE(slope * k_depth_ramp_slope_scale / (real)(1 << exponent), false);
			long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
			g_render_pixel_shader_definition.PSConstant1[6] = ((dword)upper << k_combiner_alpha_shift) | lower;
			g_render_pixel_shader_definition.PSAlphaInputs[6] =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha,
					_combiner_temporary0, _combiner_constant1);
			g_render_pixel_shader_definition.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
			g_render_pixel_shader_definition.PSAlphaInputs[7] =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_temporary1,
					_combiner_temporary1, _combiner_one);
			g_render_pixel_shader_definition.PSAlphaOutputs[7] =
				COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_choose_product;
			// A later pass can take coverage from the blue channel.
			if (((s_fog_sheet_ramp const *)configuration)->separate)
			{
				if (!skip_state)
				{
					surface_select_with_viewport(_render_target_depth_as_color, 0, true);
					device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_blue);
					device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
				}
				g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = _combiner_temporary1 | k_combiner_alpha;
				g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0;
			}
			else
			{
				g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color3f(&((s_fog_sheet_ramp const *)configuration)->sheet_color);
				g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
					PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_constant0, 0, 0);
				g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
					PS_COMBINERINPUTS(0, 0, _combiner_temporary1 | k_combiner_alpha, 0);
			}
		}
		else if (mode == _depth_ramp_weather)
		{
			if (!skip_state)
			{
				set_filter_blending(false);
				device_state_write_cached(D3DRS_ZBIAS, 0);
			}
			// Each layer's tint carries its strength in green. The texture supplies alpha or RGB.
			// Stages 4 and 5 find the coverage of each of the three weather layers.
			// Multiply the uncovered fractions to find how much of the scene shows through.
			// Stage 7 multiplies the combined coverage by the depth fade. The final stage
			// uses that result as opacity and scales the weather color by it.
			g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_all_four;
			g_render_pixel_shader_definition.PSConstant0[4] = pack_color3f(&((s_weather_layer_ramp const *)configuration)->layer_colors[0]);
			g_render_pixel_shader_definition.PSConstant1[4] = pack_color3f(&((s_weather_layer_ramp const *)configuration)->layer_colors[1]);
			g_render_pixel_shader_definition.PSRGBInputs[4] = PS_COMBINERINPUTS(
				((s_weather_layer_ramp const *)configuration)->use_texture_alpha ?
					(_combiner_texture1 | k_combiner_alpha) : _combiner_texture1, _combiner_constant0,
				((s_weather_layer_ramp const *)configuration)->use_texture_alpha ?
					(_combiner_texture2 | k_combiner_alpha) : _combiner_texture2, _combiner_constant1);
			g_render_pixel_shader_definition.PSRGBOutputs[4] =
				COMBINER_PRODUCT_TO(_combiner_vertex_color) | COMBINER_SECOND_PRODUCT_TO(_combiner_second_vertex_color) |
					k_combiner_dot_product | k_combiner_second_dot_product;
			g_render_pixel_shader_definition.PSAlphaInputs[4] =
				(int)PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_one,
					_combiner_temporary1 | k_combiner_alpha, 0) | (exponent > 3 ? (int)_combiner_one : 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[4] = filter_output_shift(exponent, 1);
			g_render_pixel_shader_definition.PSConstant0[5] = pack_color3f(&((s_weather_layer_ramp const *)configuration)->layer_colors[2]);
			g_render_pixel_shader_definition.PSRGBInputs[5] = PS_COMBINERINPUTS(
				_combiner_vertex_color | k_combiner_inverted, _combiner_second_vertex_color | k_combiner_inverted,
				((s_weather_layer_ramp const *)configuration)->use_texture_alpha ?
					(_combiner_texture3 | k_combiner_alpha) : _combiner_texture3, _combiner_constant0);
			g_render_pixel_shader_definition.PSRGBOutputs[5] =
				COMBINER_PRODUCT_TO(_combiner_vertex_color) | COMBINER_SECOND_PRODUCT_TO(_combiner_second_vertex_color) |
					k_combiner_second_dot_product;
			g_render_pixel_shader_definition.PSAlphaInputs[5] =
				(int)PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_one,
					_combiner_temporary1 | k_combiner_alpha, 0) | (exponent > 6 ? (int)_combiner_one : 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
			long upper = FILTER_QUANTIZED_BYTE(slope * k_depth_ramp_slope_scale / (real)(1 << exponent), false);
			long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
			g_render_pixel_shader_definition.PSConstant1[6] = ((dword)upper << k_combiner_alpha_shift) | lower;
			g_render_pixel_shader_definition.PSRGBInputs[6] =
				PS_COMBINERINPUTS(_combiner_vertex_color, _combiner_second_vertex_color | k_combiner_inverted,
					0, 0);
			g_render_pixel_shader_definition.PSRGBOutputs[6] = COMBINER_PRODUCT_TO(_combiner_temporary1);
			g_render_pixel_shader_definition.PSAlphaInputs[6] =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha,
					_combiner_temporary0, _combiner_constant1);
			g_render_pixel_shader_definition.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
			g_render_pixel_shader_definition.PSAlphaInputs[7] =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_temporary1 | k_combiner_inverted,
					0, 0);
			g_render_pixel_shader_definition.PSAlphaOutputs[7] = COMBINER_PRODUCT_TO(_combiner_temporary1);
			g_render_pixel_shader_definition.PSFinalCombinerConstant0 = pack_color3f(&((s_weather_layer_ramp const *)configuration)->final_color);
			g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
				PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha, _combiner_constant0, 0, 0);
			g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
				PS_COMBINERINPUTS(0, 0, _combiner_temporary1 | k_combiner_alpha, 0);
		}

		/* Apply the pixel shader and return the start depth clamped to the near plane. */
		pixel_shader_apply(&g_render_pixel_shader_definition);
		if (depth_out)
		{
			real depth = g_frame_storage.camera.far_distance * low;
			if (magnified_depth_range)
				depth *= k_depth_ramp_near_inverse_scale;
			if (g_frame_storage.camera.near_distance >= depth)
			{
				if (!skip_state)
					device_state_write_cached(D3DRS_ZENABLE, _depth_mode_off);
				depth = g_frame_storage.camera.near_distance;
			}
			*depth_out = depth;
		}
		result = true;
	}
failure:
	return result;
}


// Loads the fog ranges, amounts and plane into the vertex shader, sets the device fog color and updates
// the moving fog sheets.
// @retail 0x25a10
void fog_set_shader_constants(byte const *state, point3f const *position, vector3f const *direction)
{
	real constants[k_fog_register_count * 4];
	// The caller passes the fog record starting at the frame's fog_mode.
	s_fog_state const *settings = (s_fog_state const *)state;
	real dot = dot3f((vector3f const *)position, direction);
	real first_span = settings->first_layer_end - settings->first_layer_start;
	real first_scale = 1.0f / (k_real_epsilon > first_span ? k_real_epsilon : first_span);
	real second_span = settings->second_layer_end - settings->second_layer_start;
	real second_scale = 1.0f / (k_real_epsilon > second_span ? k_real_epsilon : second_span);

	// Plane fog reaches full strength plane_full_distance past its start along the view
	// and at plane_full_depth below the plane.
	real distance_scale = 1.0f / (k_real_epsilon > settings->plane_full_distance ? k_real_epsilon : settings->plane_full_distance);
	real depth_scale = 1.0f / (k_real_epsilon > settings->plane_full_depth ? k_real_epsilon : settings->plane_full_depth);

	// Six groups of four reals go to consecutive vertex shader registers.
	// The first three map positions to the first layer, plane depth and plane distance.
	constants[0] = direction->i * first_scale;
	constants[1] = direction->j * first_scale;
	constants[2] = direction->k * first_scale;
	constants[3] = 0.0f - (settings->first_layer_start + dot) * first_scale;
	constants[4] = 0.0f - settings->plane.n.i * depth_scale;
	constants[5] = 0.0f - settings->plane.n.j * depth_scale;
	constants[6] = 0.0f - settings->plane.n.k * depth_scale;
	constants[7] = settings->plane.d * depth_scale;
	constants[8] = direction->i * distance_scale;
	constants[9] = direction->j * distance_scale;
	constants[10] = direction->k * distance_scale;
	constants[11] = 0.0f - (settings->plane_start_distance + dot) * distance_scale;

	// The last three supply the viewer's depth fraction, fog amounts and second layer mapping.
	real fade = 0.0f - settings->plane_distance * depth_scale;
	constants[12] = fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
	constants[13] = 0.0f;
	constants[14] = settings->first_layer_amount;
	constants[15] = settings->plane_amount;
	constants[16] = direction->i * second_scale;
	constants[17] = direction->j * second_scale;
	constants[18] = direction->k * second_scale;
	constants[19] = 0.0f - (dot + settings->second_layer_start) * second_scale;
	constants[20] = settings->second_layer_amount;
	constants[21] = 0.0f;
	constants[22] = 0.0f;
	constants[23] = 0.0f;
	D3DDevice_SetVertexShaderConstant(k_fog_first_register, constants, k_fog_register_count);
	g_render_state_cache[_render_state_fog_color] = pack_color3f(&settings->first_layer_color);
	D3DDevice_SetRenderState(D3DRS_FOGCOLOR, g_render_state_cache[_render_state_fog_color]);
	layered_fog_update();
}



// Sets up fog by depth and returns true to draw it. A second layer or an unusable depth ramp
// calls for a lookup texture.
// @retail 0x25e50
bool __stdcall fog_layers_begin(void *context)
{
	/* Try the single-layer depth ramp when the second layer is inactive. */
	if (g_frame_storage.second_layer_amount == 0.0f)
	{
		if (depth_ramp_set_pixel_shader((byte const *)&g_frame_storage.fog_mode, g_frame_storage.first_layer_start, g_frame_storage.first_layer_end, _depth_ramp_layered_fog,
				false, false, false, false, &g_fullscreen_pass_depth))
			return true;
	}

	/* Bind the depth buffer and the depth lookup bitmap on stages 0 and 2. */
	g_fullscreen_pass_depth = g_render_far_depth;
	surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	texture_stage_bind_render_target(0, _render_target_depth_as_color);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
	texture_stage_bind_tag_bitmap(render_globals_get()->depth_lookup_bitmap.tag_index, 0, 2, 0.0f);
	sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(2, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(2, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(2, D3DTSS_COLORSIGN, 0);
	sampler_state_write(2, D3DTSS_ALPHAKILL, 0);

	/* Set blending and depth test states, skipping pixels at far depth unless fog covers the sky. */
	g_render_state_cache[_render_state_color_write_mask] = k_color_write_all;
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, k_color_write_all);
	g_render_state_cache[_render_state_alpha_blend_enabled] = TRUE;
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
	g_render_state_cache[_render_state_source_blend] = D3DBLEND_CONSTANTCOLOR;
	D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
	g_render_state_cache[_render_state_destination_blend] = D3DBLEND_INVSRCALPHA;
	D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	g_render_state_cache[_render_state_blend_operation] = D3DBLENDOP_ADD;
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_BLENDCOLOR, k_pixel32_rgb_mask);
	g_render_state_cache[_render_state_alpha_test_enabled] = FALSE;
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
	g_render_state_cache[_render_state_cull_mode] = _cull_mode_none;
	D3DDevice_SetRenderState(D3DRS_CULLMODE, _cull_mode_none);
	g_render_state_cache[_render_state_stencil_enabled] = FALSE;
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, FALSE);
	// The depth test spares the sky unless fog covers it.
	g_render_state_cache[_render_state_depth_mode] = g_frame_storage.covers_sky ? _depth_mode_off : D3DZB_USEW;
	D3DDevice_SetRenderState(D3DRS_ZENABLE, g_render_state_cache[_render_state_depth_mode]);
#pragma inline_depth(0)
	device_state_write_cached(D3DRS_ZWRITEENABLE, FALSE);
	device_state_write_cached(D3DRS_ZFUNC, g_frame_storage.covers_sky ? D3DCMP_ALWAYS : D3DCMP_GREATER);
#pragma inline_depth(255)
	g_render_state_cache[_render_state_depth_bias] = 0;
	D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);

	/* Pack the two depth-layer colors and the flat fog color into the four-stage combiner shader. */
	// The pointer stays at fog_mode for the original addressing. s_fog_state gives the two
	// layer vectors RGB names in the same order as the frame's i, j, k components.
	s_fog_state const *settings = (s_fog_state const *)&g_frame_storage.fog_mode;
	color3f const &first_color = settings->first_layer_color;
	real const &second_scale = settings->second_layer_amount;
	real const &first_scale = settings->first_layer_amount;
	real const &mix = settings->first_layer_priority;
	color3f const &second_color = settings->second_layer_color;
	color3f const &flat_color = settings->flat_color;
	color4f colors[3];
	// Layer priority decides which fog shows through the other. Each color's alpha holds
	// the amount of the other layer that can hide it. At priority 1 the first layer wins.
	// Stage 0 applies the depth lookup to the colors and these weights. Stage 1 reduces
	// each color by the other layer's weight and adds the colors. It also finds each
	// layer's opacity. Stage 2 multiplies the two fractions of the scene still visible.
	colors[0].alpha = FILTER_PIN((1.0f - mix) * second_scale);
	colors[0].red = FILTER_PIN(first_color.red * first_scale);
	colors[0].green = FILTER_PIN(first_color.green * first_scale);
	colors[0].blue = FILTER_PIN(first_color.blue * first_scale);
	colors[1].alpha = FILTER_PIN(first_scale * mix);
	colors[1].red = FILTER_PIN(second_color.red * second_scale);
	colors[1].green = FILTER_PIN(second_color.green * second_scale);
	colors[1].blue = FILTER_PIN(second_color.blue * second_scale);
	real first_alpha = FILTER_PIN(first_scale);
	real second_alpha = FILTER_PIN(second_scale);
	colors[2].alpha = FILTER_PIN(settings->flat_amount);
	colors[2].red = FILTER_PIN(flat_color.red);
	colors[2].green = FILTER_PIN(flat_color.green);
	colors[2].blue = FILTER_PIN(flat_color.blue);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	D3DPIXELSHADERDEF *program = &g_render_pixel_shader_definition;
	program->PSTextureModes = k_texture_modes_dot_lookup;
	program->PSDotMapping = k_dot_mapping_depth;
	program->PSCombinerCount = 4 | k_combiner_constants_per_stage;
	program->PSConstant0[0] = pack_color4f(&colors[0]);
	program->PSConstant1[0] = pack_color4f(&colors[1]);
	program->PSRGBInputs[0] =
		PS_COMBINERINPUTS(_combiner_constant0, _combiner_texture2,
			_combiner_constant1, _combiner_texture2 | k_combiner_alpha);
	program->PSRGBOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
	program->PSAlphaInputs[0] =
		PS_COMBINERINPUTS(_combiner_constant0 | k_combiner_alpha, _combiner_texture2 | k_combiner_alpha,
			_combiner_constant1 | k_combiner_alpha, _combiner_texture2);
	program->PSAlphaOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
	program->PSConstant0[1] = pack_alpha(first_alpha);
	program->PSConstant1[1] = pack_alpha(second_alpha);
	program->PSAlphaOutputs[1] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
	program->PSAlphaOutputs[2] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
	program->PSRGBInputs[1] =
		PS_COMBINERINPUTS(_combiner_temporary0, _combiner_temporary0 | k_combiner_alpha | k_combiner_inverted,
			_combiner_temporary1, _combiner_temporary1 | k_combiner_alpha | k_combiner_inverted);
	program->PSRGBOutputs[1] = COMBINER_SUM_TO(_combiner_temporary0);
	program->PSAlphaInputs[1] =
		PS_COMBINERINPUTS(_combiner_constant0 | k_combiner_alpha, _combiner_texture2,
			_combiner_constant1 | k_combiner_alpha, _combiner_texture2 | k_combiner_alpha);
	program->PSAlphaInputs[2] =
		PS_COMBINERINPUTS(_combiner_temporary0 | k_combiner_alpha | k_combiner_inverted, _combiner_temporary1 | k_combiner_alpha | k_combiner_inverted,
			_combiner_texture0, _combiner_one);
	// Mix in the flat fog after both distance layers.
	program->PSConstant0[3] = pack_color4f(&colors[2]);
	program->PSRGBInputs[3] =
		PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha | k_combiner_inverted, _combiner_temporary0,
			_combiner_temporary1 | k_combiner_alpha, _combiner_constant0);
	program->PSRGBOutputs[3] = COMBINER_SUM_TO(_combiner_temporary0);
	program->PSAlphaInputs[3] =
		PS_COMBINERINPUTS(_combiner_temporary1 | k_combiner_alpha | k_combiner_inverted, _combiner_temporary0 | k_combiner_alpha | k_combiner_inverted,
			_combiner_temporary1 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha);
	program->PSAlphaOutputs[3] = COMBINER_SUM_TO(_combiner_temporary0);
	program->PSFinalCombinerInputsABCD = _combiner_temporary0;
	program->PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}


// Sets up clipping of the fog sheets by scene depth and returns true to draw the pass.
// The pass draws directly to the screen or saves the coverage for later.
// @retail 0x26e50
bool __stdcall fog_sheets_depth_begin(void *context)
{
	/* Try the depth ramp when all four sheets share one combined channel. */
	bool save_coverage = !g_fog_sheets_draw_to_screen;
	if (!g_layered_fog.cuts_sheets_separately)
	{
		byte configuration[sizeof(s_fog_sheet_ramp)];
		s_fog_sheet_ramp *sheets = (s_fog_sheet_ramp *)configuration;
		memset(configuration, 0, sizeof(configuration));
		sheets->minimum_sheet_amount = g_frame_storage.minimum_sheet_amount;
		sheets->maximum_sheet_amount = g_frame_storage.maximum_sheet_amount;
		sheets->sheet_color = g_frame_storage.sheet_color;
		sheets->separate = save_coverage;
		bool filtered = depth_ramp_set_pixel_shader(configuration, g_frame_storage.sheet_distances.lo, g_frame_storage.sheet_distances.hi, _depth_ramp_fog_sheets,
			false, false, true, false, &g_fullscreen_pass_depth);
		if (filtered)
		{
			texture_stage_bind_render_target(1, _render_target_fog_sheets);
			sampler_state_write(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
			sampler_state_write(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
			sampler_state_write(1, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
			sampler_state_write(1, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			sampler_state_write(1, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			sampler_state_write(1, D3DTSS_MIPFILTER, D3DTEXF_NONE);
			sampler_state_write(1, D3DTSS_MAXANISOTROPY, 0);
			sampler_state_write(1, D3DTSS_MIPMAPLODBIAS, 0);
			sampler_state_write(1, D3DTSS_MAXMIPLEVEL, 0);
			sampler_state_write(1, D3DTSS_COLORSIGN, 0);
			sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
			return true;
		}
	}

	/* Bind the output target, depth buffer, lookup bitmap and half-screen sheet texture. */
	g_fullscreen_pass_depth = g_render_far_depth;
	surface_select_with_viewport((short)(save_coverage ? _render_target_depth_as_color : g_render_main_target_index), 0, false);
	texture_stage_bind_render_target(0, _render_target_depth_as_color);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(0, D3DTSS_COLORSIGN, 0);
	sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
	texture_stage_bind_tag_bitmap(render_globals_get()->depth_lookup_bitmap.tag_index, 0, 2, 0.0f);
	sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(2, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(2, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(2, D3DTSS_COLORSIGN, 0);
	sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
	texture_stage_bind_render_target(3, _render_target_fog_sheets);
	sampler_state_write(3, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
	sampler_state_write(3, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
	sampler_state_write(3, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
	sampler_state_write(3, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(3, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(3, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_state_write(3, D3DTSS_MAXANISOTROPY, 0);
	sampler_state_write(3, D3DTSS_MIPMAPLODBIAS, 0);
	sampler_state_write(3, D3DTSS_MAXMIPLEVEL, 0);
	sampler_state_write(3, D3DTSS_COLORSIGN, 0);
	sampler_state_write(3, D3DTSS_ALPHAKILL, 0);

	/* Set blending and disable depth, stencil and culling. */
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_all);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, TRUE);
	device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
#pragma inline_depth(0)
	device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
	device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	device_state_write_cached(D3DRS_BLENDCOLOR, k_pixel32_rgb_mask);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, FALSE);
#pragma inline_depth(255)
	device_state_write_cached(D3DRS_CULLMODE, _cull_mode_none);
	device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
	g_render_state_cache[_render_state_depth_mode] = _depth_mode_off;
#pragma inline_depth(0)
	D3DDevice_SetRenderState_ZEnable(_depth_mode_off);
#pragma inline_depth(255)
	device_state_write_cached(D3DRS_ZBIAS, 0);

	/* Clamp each sheet's relative depth and the minimum and maximum coverage limits. */
	color4f sheet_depths, minimum_amount, maximum_amount;
	sheet_depths.alpha = FILTER_PIN(((s_filter_rows const *)&g_layered_fog.rows)->first.relative_depth);
	sheet_depths.red = FILTER_PIN(((s_filter_rows const *)&g_layered_fog.rows)->second.relative_depth);
	sheet_depths.green = FILTER_PIN(((s_filter_rows const *)&g_layered_fog.rows)->third.relative_depth);
	sheet_depths.blue = FILTER_PIN(((s_filter_rows const *)&g_layered_fog.rows)->fourth.relative_depth);
	minimum_amount.alpha = FILTER_PIN(g_frame_storage.minimum_sheet_amount);
	minimum_amount.red = FILTER_PIN(g_frame_storage.minimum_sheet_amount);
	minimum_amount.green = FILTER_PIN(g_frame_storage.minimum_sheet_amount);
	minimum_amount.blue = FILTER_PIN(g_frame_storage.minimum_sheet_amount);
	maximum_amount.alpha = FILTER_PIN(g_frame_storage.maximum_sheet_amount);
	maximum_amount.red = FILTER_PIN(g_frame_storage.maximum_sheet_amount);
	maximum_amount.green = FILTER_PIN(g_frame_storage.maximum_sheet_amount);
	maximum_amount.blue = FILTER_PIN(g_frame_storage.maximum_sheet_amount);

	/* Compare the depth lookup with the four sheet depths and weight the sheets by the result.
	   Stages 2 and 3 multiply the uncovered fractions in pairs, blue with alpha and red
	   with green. Stage 4 multiplies the two products to get the fraction still visible.
	   It also scales both coverage limits by the depth lookup. Stage 5 blends between
	   those limits, using the minimum where the scene is fully visible.
	   Save the coverage in blue or use it to blend the fog color directly onto the screen. */
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	D3DPIXELSHADERDEF *fields = &g_render_pixel_shader_definition;
	fields->PSTextureModes = k_texture_modes_fog_sheets;
	fields->PSDotMapping = k_dot_mapping_depth;
	fields->PSCombinerCount = 6 | k_combiner_constants_per_stage;
	fields->PSConstant0[0] = pack_color4f(&sheet_depths);
	fields->PSAlphaInputs[0] =
		PS_COMBINERINPUTS(_combiner_texture2 | k_combiner_alpha, _combiner_one,
			_combiner_constant0 | k_combiner_alpha | k_combiner_half_minus, _combiner_one);
	fields->PSAlphaOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_doubled;
	fields->PSRGBInputs[0] =
		PS_COMBINERINPUTS(_combiner_texture2, _combiner_one,
			_combiner_constant0 | k_combiner_half_minus, _combiner_one);
	fields->PSRGBOutputs[0] = COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_doubled;
	fields->PSRGBInputs[1] =
		PS_COMBINERINPUTS(_combiner_texture3, _combiner_temporary0,
			_combiner_texture3 | k_combiner_alpha, _combiner_temporary0 | k_combiner_alpha);
	fields->PSRGBOutputs[1] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
	fields->PSAlphaInputs[2] =
		PS_COMBINERINPUTS(_combiner_temporary0 | k_combiner_inverted, _combiner_temporary1 | k_combiner_inverted,
			0, 0);
	fields->PSAlphaOutputs[2] = COMBINER_PRODUCT_TO(_combiner_vertex_color);
	fields->PSConstant0[2] = k_combiner_red_mask;
	fields->PSConstant1[2] = k_combiner_green_mask;
	fields->PSRGBInputs[2] =
		PS_COMBINERINPUTS(_combiner_constant0, _combiner_temporary0,
			_combiner_constant1, _combiner_temporary0);
	fields->PSRGBOutputs[2] =
		COMBINER_PRODUCT_TO(_combiner_vertex_color) | COMBINER_SECOND_PRODUCT_TO(_combiner_second_vertex_color) |
			k_combiner_dot_product | k_combiner_second_dot_product;
	fields->PSAlphaInputs[3] =
		PS_COMBINERINPUTS(_combiner_vertex_color | k_combiner_inverted, _combiner_second_vertex_color | k_combiner_inverted,
			_combiner_texture2 | k_combiner_alpha, _combiner_texture2 | k_combiner_alpha);
	fields->PSAlphaOutputs[3] =
		COMBINER_PRODUCT_TO(_combiner_second_vertex_color) | COMBINER_SECOND_PRODUCT_TO(_combiner_texture0);
	fields->PSConstant0[4] = pack_color4f(&minimum_amount);
	fields->PSConstant1[4] = pack_color4f(&maximum_amount);
	fields->PSAlphaInputs[4] =
		PS_COMBINERINPUTS(_combiner_vertex_color | k_combiner_alpha, _combiner_second_vertex_color | k_combiner_alpha,
			0, 0);
	fields->PSAlphaOutputs[4] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	fields->PSRGBInputs[4] =
		PS_COMBINERINPUTS(_combiner_texture2, _combiner_constant0,
			_combiner_texture2, _combiner_constant1);
	fields->PSRGBOutputs[4] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | COMBINER_SECOND_PRODUCT_TO(_combiner_temporary1);
	fields->PSRGBInputs[5] =
		PS_COMBINERINPUTS(_combiner_temporary0 | k_combiner_alpha, _combiner_temporary0,
			_combiner_temporary0 | k_combiner_alpha | k_combiner_inverted, _combiner_temporary1);
	fields->PSRGBOutputs[5] = COMBINER_SUM_TO(_combiner_temporary0);
	if (save_coverage)
	{
		device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_blue);
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, FALSE);
		fields->PSFinalCombinerInputsABCD = _combiner_temporary0;
		fields->PSFinalCombinerInputsEFG = 0;
	}
	else
	{
		fields->PSFinalCombinerConstant0 = pack_color3f(&g_frame_storage.sheet_color);
		fields->PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(_combiner_temporary0, _combiner_constant0, 0, 0);
		fields->PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(0, 0, _combiner_temporary0, 0);
	}
	pixel_shader_apply(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache, render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}


extern long g_render_world_view_count, g_render_view_stack_top, g_geometry_cache_missing_structure_count, g_effect_beam_queue_count;

// Sets the state of a view, puts its frame on the view stack and draws the world and the player's interface.
// The visibility camera and the drawing camera use the same clip rectangle.
// A null frame_camera uses the visibility camera for drawing too.
// The object camera flag skips bloom, lens flares and depth blur.
// The HUD requires a local user. render_object_camera_view clears that user.
// While a movie plays, only the movie is drawn.
// @retail 0x2ba10
void render_world_view(s_camera_storage const *visibility_camera, long cluster, long view_index,
	s_camera_storage const *frame_camera, bool is_object_camera, long leaf, bool invalid, box2f const *clip_rectangle,
	long view_mode, long local_user_index, long controller_index, byte sky_has_render_model, long sky_index,
	byte const *fog_state, bool unused_view_flag, long unused_view_word, s_exposure_state *exposure,
	long unused_effect_flag, s_screen_fade_result const *screen_fade)
{
	/* Populate the view context, camera and projection, then update view-dependent models and lights. */
	if (!frame_camera)
		frame_camera = visibility_camera;
	g_render_view_storage.view_context.view_index = view_index;
	g_render_view_storage.view_context.cluster = cluster;
	g_render_view_storage.view_context.leaf = leaf;
	g_render_view_storage.view_context.invalid = invalid;
	g_render_view_storage.view_context.local_user = local_user_index;
	g_render_view_storage.view_context.controller_index = controller_index;
	++*(dword *)&g_render_world_view_count; /* This form matches the original's code. */
	g_render_view_storage.view_context.sky_has_render_model = sky_has_render_model;
	g_render_view_storage.view_context.sky_index = sky_index;
	memcpy(g_render_view_storage.view_context.frame_records, fog_state, sizeof(s_fog_state));
	*(byte *)&g_render_view_storage.is_interface_scene = 0; /* This form matches the original's code. */
	memcpy(&g_render_view_storage.camera, visibility_camera, sizeof(s_camera_storage));
	// Both camera views use s_camera_storage. Projection takes the four bounds as a box and writes bytes.
	view_compute_projection_matrices((s_view_camera_fields const *)&g_render_view_storage.camera,
		clip_rectangle, (byte *)&g_render_view_storage.projection);
	first_person_render_models_update();
	sky_model_build_nodes();
	lights_update_distance_fades();

	/* Push a saved frame record onto the view stack and activate it. */
	s_saved_frame_view frame;
	memset(&frame, 0, sizeof(frame));
	memcpy(frame.view, frame_camera, sizeof(frame.view));
	view_compute_projection_matrices((s_view_camera_fields const *)frame.view, clip_rectangle, frame.projection);
	frame.mode = (short)view_mode;
	frame.unused_view_flag = unused_view_flag;
	frame.index = (short)view_index;
	// This word becomes s_frame_storage::unused_view_word when the saved frame is activated.
	frame.unknown04 = (word)unused_view_word;
	// The saved frame stores RGB in the three coordinates of a point.
	frame.clear_color = *(point3f const *)&((s_fog_state const *)fog_state)->background_color;
	frame.scaled = is_object_camera;
	frame.clears_target = k_world_view_clear_request;
	memcpy(frame.fog_state, g_render_view_storage.view_context.frame_records, sizeof(frame.fog_state));
	frame.effects.sets_fog = true;
	// The fade spans flash_blend_mode, flash_amount and flash_color.
	memcpy(&frame.effects.flash_blend_mode, screen_fade, sizeof(*screen_fade));
	frame.effects.exposure = exposure;
	frame.effects.unused_effect_flag = (byte)unused_effect_flag;
	long saved_index = ++g_render_view_stack_top;
	g_saved_frames_storage.frames[saved_index] = frame;
	view_stack_activate_frame(&g_saved_frames_storage.frames[saved_index]);
	material_detail_update_scales();

	/* Present only the Bink movie frame while a movie is playing. */
	if (g_movie_player_state.movie)
	{
		bink_playback_present_frame();
		view_stack_pop();
		return;
	}

	/* Build visibility and draw the scene, HUD, screen flash and windows for this view. */
	g_geometry_cache_missing_structure_count = 0;
	g_effect_beam_queue_count = 0;
	// Beams use the object shader context with a beam index in the object slot.
	render_context_initialize((s_shader_input_context *)&g_beam_shader_inputs);
	g_beam_shader_inputs.read_function_value = (void *)effect_beam_on_shader_input;
	first_person_geometry_reset();
	render_view_build_visibility(local_user_index);
	render_view_draw_scene(is_object_camera);
	render_state_set_stencil_mode(_stencil_mode_off);
	render_state_set_stipple_mode(_stipple_mode_off);
	if (g_render_view_storage.view_context.local_user != NONE)
		hud_draw_for_current_player();
	screen_flash_draw();
	// The four viewport edges start at top and form the window's rectangle.
	window_manager_render(NONE, controller_index, (c_render_window *)&frame_camera->top);
	view_stack_pop();
}
