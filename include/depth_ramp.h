/* How fog sheets and weather layers fade with distance in the depth ramp pixel shader. */

#ifndef DEPTH_RAMP_H
#define DEPTH_RAMP_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "weather_particles.h"

/* The fog pass takes the sheet color and opacity limits from the current frame.
   Both limits are in [0, 1], with the maximum at least as large as the minimum. */
struct s_fog_sheet_ramp
{
	real minimum_sheet_amount;
	real maximum_sheet_amount;
	color3f sheet_color;
	byte separate;  /* Write the fade to the blue channel of the depth target for a separate pass. */
	byte unknown15[3];
};
CHECK_SIZE(s_fog_sheet_ramp, 0x18);
CHECK_OFFSET(s_fog_sheet_ramp, minimum_sheet_amount, 0x0);
CHECK_OFFSET(s_fog_sheet_ramp, maximum_sheet_amount, 0x4);
CHECK_OFFSET(s_fog_sheet_ramp, sheet_color, 0x8);
CHECK_OFFSET(s_fog_sheet_ramp, separate, 0x14);

/* The weather pass puts each layer's strength in green, clamped to [0, 1], then supplies the final tint. */
struct s_weather_layer_ramp
{
	byte use_texture_alpha;  /* All three layers use texture alpha when set and RGB when clear. */
	byte unknown01[3];
	color3f layer_colors[k_weather_layer_count];
	color3f final_color;
};
CHECK_SIZE(s_weather_layer_ramp, 0x34);
CHECK_OFFSET(s_weather_layer_ramp, use_texture_alpha, 0x0);
CHECK_OFFSET(s_weather_layer_ramp, layer_colors, 0x4);
CHECK_OFFSET(s_weather_layer_ramp, final_color, 0x28);

#endif
