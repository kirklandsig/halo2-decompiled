// @flags /O1 /Oi /arch:SSE /Gr
/* Draws the hud of the local player whose view is being rendered: the widgets, the motion sensor, the game
   mode's own display, the warning icons and the hints. */

#include "view_context_storage.h"
#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include <string.h>

struct s_new_hud_visibility_view;
extern s_new_hud_visibility_view *g_new_hud_state;

/* the parts of the new hud's game state (g_new_hud_state) read here */
struct s_new_hud_scale_view
{
	byte unknown000[0x1bc];
	dword current_status;
	byte unknown1c0[0x1d8 - 0x1c0];
	real scale;
};

/* what the hud shows for a local player at the moment, filled in by hud_player_status_build */
struct s_hud_player_status
{
	byte unknown000[0x3c];
	short magnification_step;
	byte unknown03e[0x270 - 0x3e];
};

/* the status last drawn completely, kept for each local player (new_hud_state_and_layouts.cpp) */
struct s_new_hud_drawn_status
{
	long indices[7];
	byte unknown1c[0x270 - 0x1c];
};
extern s_new_hud_drawn_status g_new_hud_drawn_statuses[4];

/* the colors of the nine motion sensor blip types */
extern color3f const g_motion_sensor_blip_color_table[9] =
{
	{ 0.0f, 0.0f, 0.0f },
	{ 1.0f, 0.5f, 0.0f },
	{ 1.0f, 1.0f, 0.0f },
	{ 1.0f, 0.0f, 0.0f },
	{ 1.0f, 1.0f, 0.0f },
	{ 1.0f, 0.0f, 0.0f },
	{ 0.5f, 0.5f, 1.0f },
	{ 1.0f, 1.0f, 0.3f },
	{ 1.0f, 0.3f, 0.3f },
};

/* the motion sensor's offset in pixels from the bottom left corner of the view, for each layout size */
struct s_screen_offset
{
	short x;
	short y;
};

extern s_screen_offset const g_new_hud_motion_sensor_offset_table[3] = { { 41, -42 }, { 31, -31 }, { 31, -31 } };

bool new_hud_is_shown();
void new_hud_clear_drawn_status(long index);
long player_get_index(long local_player_index);
real game_engine_get_hud_opacity(long local_index);
void new_hud_set_opacity(long user_index, real value);
bool __stdcall render_mode_begin_pass(long mode);
bool game_engine_is_active(void);
bool game_engine_can_draw_hud(long player_index);
void hud_player_status_build(byte *status, long local_player_index);
bool new_hud_status_is_loaded(long local_player_index, byte *status);
void new_hud_status_draw(long local_player_index, byte *status);
bool game_engine_player_has_motion_sensor(long player_index);
long new_hud_get_layout_size(long mode);
void new_hud_get_anchor_position(long a, point2f *point);
void motion_sensor_render(long local_player_index, short const *origin);
void game_engine_render_hud_for_player(long player_index);
void new_hud_warning_icons_draw(long local_player_index);
void player_hint_draw(long local_player_index);
void game_engine_render_overlay(void);
void render_mode_end(void);

#pragma inline_depth(0)
/* Draws the hud of the current view. While the images of the new status are still loading, the last status
   that was drawn completely is shown instead. The motion sensor is hidden while the player zooms.
   Written this way to match the original's code, with "standard" as the kind of its entry. */
// @retail 0x13954b standard
void new_hud_render_current_view(void)
{
	if (new_hud_is_shown())
	{
		long index = g_render_view_storage.view_context.local_user;
		long player = player_get_index(index);
		new_hud_set_opacity(index, game_engine_get_hud_opacity(index) * ((s_new_hud_scale_view *)g_new_hud_state)->scale);
		render_mode_begin_pass(0x18);
		if (!game_engine_is_active() || game_engine_can_draw_hud(player))
		{
			s_hud_player_status hud;
			hud_player_status_build((byte *)&hud, index);
			if (new_hud_status_is_loaded(index, (byte *)&hud))
			{
				new_hud_status_draw(index, (byte *)&hud);
				memcpy(&g_new_hud_drawn_statuses[index], &hud, sizeof(hud));
			}
			else
			{
				new_hud_status_draw(index, (byte *)&g_new_hud_drawn_statuses[index]);
			}
			if (game_engine_player_has_motion_sensor(player) && hud.magnification_step == NONE)
			{
				long mode = new_hud_get_layout_size(4);
				point2f point;
				new_hud_get_anchor_position(2, &point);
				short origin[2];
				origin[0] = (short)(long)((real)g_new_hud_motion_sensor_offset_table[mode].x + point.x - (real)g_render_view_storage.camera.left);
				origin[1] = (short)(long)((real)g_new_hud_motion_sensor_offset_table[mode].y + point.y - (real)g_render_view_storage.camera.top);
				if (index != NONE)
					motion_sensor_render(index, origin);
			}
			game_engine_render_hud_for_player(index);
			new_hud_warning_icons_draw(index);
			player_hint_draw(index);
		}
		game_engine_render_overlay();
		render_mode_end();
		((s_new_hud_scale_view *)g_new_hud_state)->current_status = 0;
	}
	else
	{
		new_hud_clear_drawn_status(g_render_view_storage.view_context.local_user);
	}
}
