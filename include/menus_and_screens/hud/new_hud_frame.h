/* Draws the local player's HUD for the current view: widgets, motion sensor, game mode display, warnings
   and hints. Also defines the motion sensor blip types and color table. */

#ifndef NEW_HUD_FRAME_H
#define NEW_HUD_FRAME_H

// The kinds of blip on the motion sensor. _sensor_blip_pulse is a marker without an object, and its size pulses.
// These indices select colors in g_motion_sensor_blip_color_table.
enum e_sensor_blip_type
{
	_sensor_blip_none,
	_sensor_blip_self,
	_sensor_blip_ally,
	_sensor_blip_enemy,
	_sensor_blip_allied_vehicle,
	_sensor_blip_enemy_vehicle,
	_sensor_blip_pulse,
	_sensor_blip_speaking_ally,
	_sensor_blip_speaking_enemy,
	k_sensor_blip_type_count
};

struct color3f;

/* Indexed by e_sensor_blip_type, including the empty blip. */
extern color3f const g_motion_sensor_blip_color_table[k_sensor_blip_type_count];

/* Draws the HUD of the local player whose view is being rendered.
   Reuses the last loaded status while images or text load. Current zoom still hides the motion sensor.
   Hiding the HUD clears the saved status for this view. A fully open scoreboard skips the player's
   HUD but keeps the saved status and still draws the game mode's overlay. */
void __fastcall new_hud_render_current_view(void);

#endif
