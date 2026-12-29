// @flags /O1 /Oi /arch:SSE /Gr
/* Draws the hud of the local player whose view is being rendered: the widgets, the motion sensor, the game
   mode's own display, the warning icons and the hints. */

#include "hud_status.h"
#include "hud_widgets.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include <string.h>

#include "new_hud_frame.h"
#include "hs_game_evaluators.h"
#include "new_hud_state_and_layouts.h"
#include "local_player_lookup.h"
#include "game_engine_shared_rules.h"
#include "render_device.h"
#include "game_engine_scoreboard.h"
#include "hud_player_status.h"
#include "new_hud_anchors.h"
#include "radar_blips.h"
#include "new_hud_warning_icons.h"
#include "player_hint_drawing.h"
#include "render_filters_and_visibility.h"
#include "render_modes.h"

/* The colors of the motion sensor's blips as red, green and blue, one row for each e_sensor_blip_type in its order.
   motion_sensor_draw_blip in radar_blips.cpp reads them. */
extern color3f const g_motion_sensor_blip_color_table[k_sensor_blip_type_count] =
{
	{ 0.0f, 0.0f, 0.0f }, /* _sensor_blip_none */
	{ 1.0f, 0.5f, 0.0f }, /* _sensor_blip_self */
	{ 1.0f, 1.0f, 0.0f }, /* _sensor_blip_ally */
	{ 1.0f, 0.0f, 0.0f }, /* _sensor_blip_enemy */
	{ 1.0f, 1.0f, 0.0f }, /* _sensor_blip_allied_vehicle */
	{ 1.0f, 0.0f, 0.0f }, /* _sensor_blip_enemy_vehicle */
	{ 0.5f, 0.5f, 1.0f }, /* _sensor_blip_pulse */
	{ 1.0f, 1.0f, 0.3f }, /* _sensor_blip_speaking_ally */
	{ 1.0f, 0.3f, 0.3f }, /* _sensor_blip_speaking_enemy */
};

/* the motion sensor's offset in pixels from the bottom left corner of the safe area, for each layout size */
extern short_point2d const g_new_hud_motion_sensor_offset_table[k_hud_layout_size_count] =
	{ { 41, -42 }, { 31, -31 }, { 31, -31 } };

/* The original puts no function in line from here on. */
#pragma inline_depth(0)

// Draws the local player's HUD for the current view. While textures or text are loading, it draws the last
// fully loaded status but still uses the current zoom step to decide whether to hide the motion sensor.
// A fully open scoreboard hides the player's HUD but keeps the saved status. The game mode still draws
// its overlay of player names, the black fade and the scoreboard.
// Turning off the HUD clears the saved status.
// @retail 0x13954b standard
void new_hud_render_current_view(void)
{
	if (new_hud_is_shown())
	{
		long user_index = g_render_view_storage.view_context.local_user;
		long player_index = player_get_index(user_index);
		new_hud_set_opacity(user_index,
			game_engine_get_hud_opacity(user_index) * g_new_hud_state->opacity);
		render_mode_begin_pass(_render_mode_interface);
		if (!game_engine_is_active() || game_engine_can_draw_hud(player_index))
		{
			s_hud_player_status status;
			hud_player_status_build(&status, user_index);
			// Both layout passes take the status as a byte buffer and make it current.
			if (new_hud_status_is_loaded(user_index, (byte *)&status))
			{
				new_hud_status_draw(user_index, (byte *)&status);
				memcpy(&g_new_hud_drawn_statuses[user_index], &status, sizeof(status));
			}
			else
			{
				new_hud_status_draw(user_index, (byte *)&g_new_hud_drawn_statuses[user_index]);
			}
			if (game_engine_player_has_motion_sensor(player_index) && status.magnification_step == NONE)
			{
				long layout_size = new_hud_get_layout_size(_hud_anchor_center);
				point2f corner;
				new_hud_get_anchor_position(_hud_anchor_bottom_left, &corner);
				short origin[2];
				origin[0] =
					(short)(long)((real)g_new_hud_motion_sensor_offset_table[layout_size].x + corner.x - (real)g_render_view_storage.camera.left);
				origin[1] =
					(short)(long)((real)g_new_hud_motion_sensor_offset_table[layout_size].y + corner.y - (real)g_render_view_storage.camera.top);
				if (user_index != NONE)
					motion_sensor_render(user_index, origin);
			}
			game_engine_render_hud_for_player(user_index);
			new_hud_warning_icons_draw(user_index);
			player_hint_draw(user_index);
		}
		game_engine_render_overlay();
		render_mode_end();
		g_new_hud_state->current_status = 0;
	}
	else
	{
		new_hud_clear_drawn_status(g_render_view_storage.view_context.local_user);
	}
}
