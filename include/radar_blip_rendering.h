/* Draws the motion sensor. */

#ifndef RADAR_BLIP_RENDERING_H
#define RADAR_BLIP_RENDERING_H

#include "base_definitions.h"

struct point2f;
struct color3f;

/* Starts the image of the sensor: clears its render target and sets the states for the blips, whose colors
   add up. If a bitmap of the blips is not loaded yet, g_motion_sensor_blips_ready stays false and
   nothing is drawn. */
void __fastcall motion_sensor_begin_blips(void);

/* Draws one blip as a square around a point of the sensor's image. scale dims the color, the square's
   sides are four times size long, and pulse selects the bitmap of a blip that pulses. */
void __stdcall motion_sensor_draw_blip_quad(
	point2f const *point, real scale, real size, color3f const *color, bool pulse);

/* Draws the pulse, in the player's marker color, and the mask over the blips, then the finished image on
   the screen around center, with the opacity of the HUD. */
void __stdcall motion_sensor_finish_and_composite(point2f const *center, real scale);

#endif
