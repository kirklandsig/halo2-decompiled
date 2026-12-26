/* The water mesh follows the camera horizontally and grows as the camera moves above or below
   the surface. The ripples turn with the view. */

#ifndef WATER_PLANE_H
#define WATER_PLANE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "geometry_cache.h"
#include "real_math_types.h"

enum
{
	k_water_color_components = 3,
	k_water_ripple_count = 3,
	k_water_wave_parameter_count = 4
};

struct s_draw_geometry;

/* The level's first water plane supplies the mesh, shader and depth fade. Angles are in radians. */
struct s_water_plane_view
{
	byte unknown00[4];
	long material_tag;  /* NONE skips the draw */
	byte unknown08[4];
	s_draw_geometry *geometry;
	s_geometry_block_info block;
	real color[k_water_color_components];
	byte unknown40[0x58 - 0x40];
	color3f fog_color;
	real direction_w;  /* read into a temporary. The shader receives 0.497f as the fourth component. */
	real ripple_strength[k_water_ripple_count];  /* one per bump map stage */
	real azimuth;
	real polar_angle;
	real mesh_angle;  /* zero disables the water plane */
	real width_scale;
	real height;  /* world z of the surface */
	real far_distance;  /* world distance used to map the fade interval to depth values */
	real ripple_angle;  /* offset from the camera heading */
	/* The shader gets the second value negated and the reciprocals of the third and fourth
	   wherever those values exceed 0.0001. */
	real wave_parameters[k_water_wave_parameter_count];
	/* World distances. The fade constants are zero unless far_distance, both endpoints and
	   the difference fade_end - fade_start all exceed 0.0001. */
	real fade_start;
	real fade_end;
	real height_offset_scale;  /* lower the mesh by this fraction of the camera distance from the surface */
};
CHECK_SIZE(s_water_plane_view, 0xac);
CHECK_OFFSET(s_water_plane_view, material_tag, 0x4);
CHECK_OFFSET(s_water_plane_view, geometry, 0xc);
CHECK_OFFSET(s_water_plane_view, block, 0x10);
CHECK_OFFSET(s_water_plane_view, color, 0x34);
CHECK_OFFSET(s_water_plane_view, fog_color, 0x58);
CHECK_OFFSET(s_water_plane_view, direction_w, 0x64);
CHECK_OFFSET(s_water_plane_view, ripple_strength, 0x68);
CHECK_OFFSET(s_water_plane_view, azimuth, 0x74);
CHECK_OFFSET(s_water_plane_view, polar_angle, 0x78);
CHECK_OFFSET(s_water_plane_view, mesh_angle, 0x7c);
CHECK_OFFSET(s_water_plane_view, width_scale, 0x80);
CHECK_OFFSET(s_water_plane_view, height, 0x84);
CHECK_OFFSET(s_water_plane_view, far_distance, 0x88);
CHECK_OFFSET(s_water_plane_view, ripple_angle, 0x8c);
CHECK_OFFSET(s_water_plane_view, wave_parameters, 0x90);
CHECK_OFFSET(s_water_plane_view, fade_start, 0xa0);
CHECK_OFFSET(s_water_plane_view, fade_end, 0xa4);
CHECK_OFFSET(s_water_plane_view, height_offset_scale, 0xa8);

#endif
