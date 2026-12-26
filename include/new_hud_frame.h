/* Each local player's HUD includes the motion sensor, game mode display, warnings and hints. */

#ifndef NEW_HUD_FRAME_H
#define NEW_HUD_FRAME_H

enum { k_sensor_blip_type_count = 9 };

struct color3f;

/* Indexed by e_sensor_blip_type, including the empty blip. */
extern color3f const g_motion_sensor_blip_color_table[k_sensor_blip_type_count];

/* Reuses the last loaded status while images or text load. Current zoom still hides the motion sensor.
   Hiding the HUD clears the saved status for this view. A fully open scoreboard skips the player's
   HUD but keeps the saved status and still draws the game mode's overlay. */
void __fastcall new_hud_render_current_view(void);

#endif
