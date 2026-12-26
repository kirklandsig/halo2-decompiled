#ifndef LIGHT_BEAMS_H
#define LIGHT_BEAMS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "particle_properties.h"
#include "tag_links.h"

struct s_light_beam_stretch_view
{
    s_tag_data width;
    s_tag_data height;
    real base_scale;
    real start_angle;
    real exponent;
};
CHECK_SIZE(s_light_beam_stretch_view, 0x1c);
CHECK_OFFSET(s_light_beam_stretch_view, width, 0x0);
CHECK_OFFSET(s_light_beam_stretch_view, height, 0x8);
CHECK_OFFSET(s_light_beam_stretch_view, base_scale, 0x10);
CHECK_OFFSET(s_light_beam_stretch_view, start_angle, 0x14);
CHECK_OFFSET(s_light_beam_stretch_view, exponent, 0x18);

struct s_light_beam_position
{
    real start;
    real end;
};
CHECK_SIZE(s_light_beam_position, 0x8);
CHECK_OFFSET(s_light_beam_position, start, 0x0);
CHECK_OFFSET(s_light_beam_position, end, 0x4);

enum
{
    /* in flags */
    _light_beam_reads_scene_depth_bit = 3,  /* fades where it meets the scene */
    k_light_beam_keeps_color_flag = 0x10,  /* it does not fade with the event of its effect */
    k_light_beam_scales_with_marker_flag = 0x20,

    /* in spacing_flags: how the sprites lie along the beam. With neither the positions of the group count. */
    k_light_beam_spacing_follows_width_flag = 1,  /* closer where the beam is narrow */
    k_light_beam_spacing_is_even_flag = 2,
};

/* A light beam that is to be drawn, the payload of light_beam_queue_draw */
struct s_light_beam_request
{
    long object_index, tag_index;
    point3f position;
    vector3f direction, up;
    real scale, opacity;
    vector3f color;
};
CHECK_OFFSET(s_light_beam_request, direction, 0x14);

struct s_light_beam_group
{
    dword flags;
    byte unknown04[4];
    long sprite_tag;
    long point_count;
    s_tag_data length;
    s_tag_data width;
    s_tag_data opacity;
    s_tag_data color;
    s_tag_data angle_to_time;
    long stretch_count;
    s_light_beam_stretch_view *stretch;
    byte unknown40[0x5c - 0x40];
    dword spacing_flags;
    s_tag_array positions;
    byte unknown68[0x98 - 0x68];
};
CHECK_SIZE(s_light_beam_group, 0x98);
CHECK_OFFSET(s_light_beam_group, flags, 0x0);
CHECK_OFFSET(s_light_beam_group, sprite_tag, 0x8);
CHECK_OFFSET(s_light_beam_group, point_count, 0xc);
CHECK_OFFSET(s_light_beam_group, length, 0x10);
CHECK_OFFSET(s_light_beam_group, width, 0x18);
CHECK_OFFSET(s_light_beam_group, opacity, 0x20);
CHECK_OFFSET(s_light_beam_group, color, 0x28);
CHECK_OFFSET(s_light_beam_group, angle_to_time, 0x30);
CHECK_OFFSET(s_light_beam_group, stretch_count, 0x38);
CHECK_OFFSET(s_light_beam_group, stretch, 0x3c);
CHECK_OFFSET(s_light_beam_group, spacing_flags, 0x5c);
CHECK_OFFSET(s_light_beam_group, positions, 0x60);

struct s_light_beam_definition_view
{
    real fade_start;
    real fade_end;
    s_tag_array groups;
};
CHECK_SIZE(s_light_beam_definition_view, 0x10);
CHECK_OFFSET(s_light_beam_definition_view, fade_start, 0x0);
CHECK_OFFSET(s_light_beam_definition_view, fade_end, 0x4);
CHECK_OFFSET(s_light_beam_definition_view, groups, 0x8);

#endif
