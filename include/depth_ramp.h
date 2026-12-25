#ifndef DEPTH_RAMP_H
#define DEPTH_RAMP_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

struct s_fog_sheet_ramp
{
	real minimum_sheet_amount;
	real maximum_sheet_amount;
	color3f sheet_color;
	byte separate;
	byte unknown15[3];
};
CHECK_SIZE(s_fog_sheet_ramp, 0x18);
CHECK_OFFSET(s_fog_sheet_ramp, minimum_sheet_amount, 0x0);
CHECK_OFFSET(s_fog_sheet_ramp, maximum_sheet_amount, 0x4);
CHECK_OFFSET(s_fog_sheet_ramp, sheet_color, 0x8);
CHECK_OFFSET(s_fog_sheet_ramp, separate, 0x14);

struct s_weather_layer_ramp
{
	byte alternate_inputs;
	byte unknown01[3];
	color3f layer_colors[3];
	color3f final_color;
};
CHECK_SIZE(s_weather_layer_ramp, 0x34);
CHECK_OFFSET(s_weather_layer_ramp, alternate_inputs, 0x0);
CHECK_OFFSET(s_weather_layer_ramp, layer_colors, 0x4);
CHECK_OFFSET(s_weather_layer_ramp, final_color, 0x28);

#endif
