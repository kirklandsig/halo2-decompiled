/* The light frame of object shadows: where the light is, which way it points, its colors and its fades.
   Object shadows reuse the same frame layout as lights in the level.
   For each shadow map, object_shadow_render sets both points to the object's center, aligns the
   axes with its main light and sets the opacity. The other fields keep their initial values. */

#ifndef SHADOW_LIGHT_FRAME_H
#define SHADOW_LIGHT_FRAME_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "light_datum.h"

enum { k_shadow_light_components = 3 };

/* The arrays initialize the points and vectors of s_light_source_frame below.
   The frame starts with s_light_frame. When both points coincide, light_shape_compute_extents
   uses the forward axis as the direction of the light. */
struct s_light_frame_defaults
{
	real position[k_shadow_light_components];
	real endpoint[k_shadow_light_components];
	/* The distance from the light to map_entry_point. If it is positive, light_compute_bounding_sphere centers the
	   bounding sphere at that point. */
	real clip_distance;
	real map_entry_point[k_shadow_light_components];
	/* Both light_shape_build_projections and light_build_projection_constants use these axes.
	   light_shadow_set_constants measures depth along forward and offsets it if the projection
	   mode is _light_depth_from_near_plane. */
	real forward[k_shadow_light_components];
	real up[k_shadow_light_components];
	/* light_shape_compute_extents scales the near and far distances by this factor. */
	real radius_scale;
	/* light_submit_lens_flare uses one minus camouflage_fade and the factor in fraction for flares and beams.
	   Newly placed and attached lights start with scale and fraction both set to one. */
	real camouflage_fade;
	real scale;
	real fraction;
	/* light_begin_rendering copies these into g_shader_input_state.colors.primary_color, g_shader_input_state.colors.secondary_color
	   and g_shader_input_state.intensity for light_build_projection_constants. */
	real primary_color[k_shadow_light_components];
	real secondary_color[k_shadow_light_components];
	real intensity;
	byte texture_offsets[k_light_texture_offset_count * sizeof(real)];  /* U and V */
	real shadow_opacity;  /* object_shadow_render also writes this opacity directly to g_shader_input_state. */
	/* For lights in the pool, light_begin_rendering reads the shadow resolution scale, distance fade,
	   secondary color fade and shadow filter fade from the last four fields. */
	real shadow_resolution_scale;
	real distance_fade;
	real secondary_color_fade;
	real shadow_filter_fade;
};

/* The renderer reads the array defaults above as points and vectors. This view also
   starts at frame in s_light_datum for lights in the level. */
struct s_light_source_frame
{
	point3f position;
	point3f endpoint;
	real clip_distance;
	point3f map_entry_point;
	vector3f forward;
	vector3f up;
	real radius_scale;
	real camouflage_fade;
	real scale;
	real fraction;
	vector3f primary_color;
	vector3f secondary_color;
	real intensity;
	real texture_offsets[k_light_texture_offset_count];
	real shadow_opacity;
	real shadow_resolution_scale;
	real distance_fade;
	real secondary_color_fade;
	real shadow_filter_fade;
};

CHECK_SIZE(s_light_source_frame, sizeof(s_light_frame_defaults));
CHECK_OFFSET(s_light_source_frame, shadow_opacity, 0x74);

/* The renderer initializes the defaults here and reads the same bytes as an s_light_source_frame. */
struct s_shadow_light_frame_data
{
	union
	{
		s_light_frame_defaults defaults;
		byte data[sizeof(s_light_frame_defaults)];
	};
};

CHECK_LAYOUT(offsetof(s_light_frame_defaults, forward) == 0x28 &&
	offsetof(s_light_frame_defaults, radius_scale) == 0x40 &&
	offsetof(s_light_frame_defaults, primary_color) == 0x50 &&
	offsetof(s_light_frame_defaults, shadow_opacity) == 0x74 &&
	sizeof(s_light_frame_defaults) == 0x88);

CHECK_OFFSET(s_shadow_light_frame_data, data, 0x0);
CHECK_SIZE(s_shadow_light_frame_data, 0x88);

extern s_shadow_light_frame_data g_shadow_light_frame_data;

#endif
