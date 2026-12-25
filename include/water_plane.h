#ifndef WATER_PLANE_H
#define WATER_PLANE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "geometry_cache.h"
#include "real_math_types.h"

struct s_draw_geometry;

struct s_water_plane_view
{
    byte unknown00[4];
    long material_tag;
    byte unknown08[4];
    s_draw_geometry *geometry;
    s_geometry_block_info block;
    real color[3];
    byte unknown40[0x58 - 0x40];
    color3f fog_color;
    real direction_w;
    real ripple_strength[3];
    real azimuth;
    real polar_angle;
    real mesh_angle;
    real width_scale;
    real height;
    real far_distance;
    real ripple_angle;
    real wave_parameters[4];
    real fade_start;
    real fade_end;
    real height_offset_scale;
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
