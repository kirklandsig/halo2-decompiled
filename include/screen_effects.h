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

struct s_screen_effect_pass
{
    byte unknown00[8];
    short pass_index;
    byte unknown0a[2];
    byte unknown0c[4];
    byte unknown10[0x50 - 0x10];
    word coordinate_modes[4];
    long coordinate_count;
    s_filter_coordinates *coordinates;
    word resolution;
    byte unknown62[0xa4 - 0x62];
    long filter_count;
    s_screen_effect_filter *filters;
};
CHECK_SIZE(s_screen_effect_pass, 0xac);
CHECK_OFFSET(s_screen_effect_pass, pass_index, 0x8);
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
