/* motion_sensor_render starts a 64 by 64 image with motion_sensor_begin_blips.
   Each blip goes through motion_sensor_draw_blip_quad. Finally, motion_sensor_finish_and_composite
   adds the pulse and mask and draws the image on the HUD. */

#ifndef RADAR_BLIP_RENDERING_H
#define RADAR_BLIP_RENDERING_H

#include "base_definitions.h"

struct point2f;
struct color3f;

/* Clears the sensor image and sets up additive blending only when both blip textures are ready.
   Otherwise g_motion_sensor_blips_ready stays false and the whole sensor is skipped. */
void __fastcall motion_sensor_begin_blips(void);

/* Draws a square centered at point in sensor pixels, with sides of 4 times size. brightness multiplies
   the color and is_pulsing_blip selects the pulsing blip's bitmap. Both blip textures must be ready. */
void __stdcall motion_sensor_draw_blip_quad(
	point2f const *point, real brightness, real size, color3f const *color, bool is_pulsing_blip);

/* Adds the pulse in the player's marker color and masks the sensor. pulse_scale is the span of
   texture coordinates across the image, so larger values shrink the pulse.
   Draws at HUD opacity around center in screen pixels, 84 pixels across or 64 in split screen.
   If the pulse or mask is missing, restores the render target without drawing the sensor. */
void __stdcall motion_sensor_finish_and_composite(point2f const *center, real pulse_scale);

#endif
