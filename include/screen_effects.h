#ifndef SCREEN_EFFECTS_H
#define SCREEN_EFFECTS_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_scenario_screen_effect
{
    byte unknown00[0x14];
    long effect_tag;
    byte unknown18[8];
    short interpolators[2];
};
CHECK_SIZE(s_scenario_screen_effect, 0x24);
CHECK_OFFSET(s_scenario_screen_effect, effect_tag, 0x14);
CHECK_OFFSET(s_scenario_screen_effect, interpolators, 0x20);

enum
{
    /* the filter is left out while the first or the second weight of the effect is 0 */
    k_screen_effect_filter_needs_first_weight_flag = 1,
    k_screen_effect_filter_needs_second_weight_flag = 2,
    k_screen_effect_filter_is_radial_flag = 4,  /* blurs along lines from the center */
};

struct s_screen_effect_filter
{
    word flags;
    byte unknown02[0x44 - 2];
    real passes;
    union { real distortion; real radius; };
    real falloff;
    real radial_low;
    real radial_high;
    real target_scale;
};
CHECK_SIZE(s_screen_effect_filter, 0x5c);
CHECK_OFFSET(s_screen_effect_filter, flags, 0x0);
CHECK_OFFSET(s_screen_effect_filter, passes, 0x44);
CHECK_OFFSET(s_screen_effect_filter, distortion, 0x48);
CHECK_OFFSET(s_screen_effect_filter, radius, 0x48);
CHECK_OFFSET(s_screen_effect_filter, falloff, 0x4c);
CHECK_OFFSET(s_screen_effect_filter, radial_low, 0x50);
CHECK_OFFSET(s_screen_effect_filter, radial_high, 0x54);
CHECK_OFFSET(s_screen_effect_filter, target_scale, 0x58);

struct s_filter_coordinates;

/* Where a pass draws: into the frame buffer, or in one of three sizes into _render_target_offscreen */
enum e_screen_effect_resolution
{
    _screen_effect_in_frame_buffer = 0,
    _screen_effect_full_size = 1,
    _screen_effect_half_size = 2,
    _screen_effect_quarter_size = 3,
};

/* What a pass gives the shader as texture coordinates */
enum e_screen_effect_coordinates
{
    _screen_effect_coordinates_of_grid = 0,
    _screen_effect_coordinates_of_view = 1,  /* 0 to 1 across the view */
    _screen_effect_coordinates_view_pixels = 2,  /* from the corner of the view */
    _screen_effect_coordinates_screen_pixels = 3,
    _screen_effect_coordinates_zero = 4,
};

/* A pass uses one of four variants of its shader, by which of the effect's first two weights are not 0. NONE
   leaves the pass out. */
struct s_screen_effect_pass
{
    byte unknown00[8];
    short pass_index;  /* NONE for the pass of the shader with the same number */
    byte unknown0a[2];
    signed char variant_without_weights;
    signed char variant_with_first;
    signed char variant_with_second;
    signed char variant_with_both;
    byte unknown10[0x50 - 0x10];
    word coordinate_modes[4];  /* e_screen_effect_coordinates */
    long coordinate_count;
    s_filter_coordinates *coordinates;
    word resolution;  /* e_screen_effect_resolution */
    byte unknown62[0xa4 - 0x62];
    long filter_count;
    s_screen_effect_filter *filters;
};
CHECK_SIZE(s_screen_effect_pass, 0xac);
CHECK_OFFSET(s_screen_effect_pass, pass_index, 0x8);
CHECK_OFFSET(s_screen_effect_pass, variant_without_weights, 0xc);
CHECK_OFFSET(s_screen_effect_pass, coordinate_modes, 0x50);
CHECK_OFFSET(s_screen_effect_pass, coordinate_count, 0x58);
CHECK_OFFSET(s_screen_effect_pass, coordinates, 0x5c);
CHECK_OFFSET(s_screen_effect_pass, resolution, 0x60);
CHECK_OFFSET(s_screen_effect_pass, filter_count, 0xa4);
CHECK_OFFSET(s_screen_effect_pass, filters, 0xa8);

struct s_screen_effect_definition_view
{
    byte unknown00[0x44];
    long material_tag;
    byte unknown48[0x88 - 0x48];
    long pass_count;
    s_screen_effect_pass *passes;
};
CHECK_SIZE(s_screen_effect_definition_view, 0x90);
CHECK_OFFSET(s_screen_effect_definition_view, material_tag, 0x44);
CHECK_OFFSET(s_screen_effect_definition_view, pass_count, 0x88);
CHECK_OFFSET(s_screen_effect_definition_view, passes, 0x8c);

#endif
