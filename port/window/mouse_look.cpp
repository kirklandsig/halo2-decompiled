/* port/window/mouse_look.cpp: aiming with the mouse itself, the half that
   knows the game (HALO2_PORT_WINDOW_MOUSE_AIM=1; docs/mouse_aim.md, "Aiming with the
   mouse itself"). window_player.c adds up the mouse's motion between two of the
   game's reads; here it becomes a part of the turn of the picture that read
   was for, under the game's own rules for when a player may turn. The game's
   source calls the two functions at the end (include/mouse_aim.h). Built as
   a game file is, so the game's records and functions have their own names. */

#include "base_definitions.h"
#include "globals.h"
#include "mouse_aim.h"
#include "window.h"
#include <string.h>

/* a player's record (0x21c bytes) */
struct s_mouse_look_player
{
	byte unknown00[0x24];
	long gamepad_index;
	short user_index; /* NONE for a player of another PC */
	byte unknown2a[2];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

/* A picture's input, as player_control_read_gamepad fills it. The turn is in
   radians, left and up positive; the last field is the way the hand went, for
   a player who has up and down turned round. */
struct s_player_input_sample_view
{
	byte unknown00[0x10];
	real yaw_delta;
	real pitch_delta;
	byte unknown18[0x24 - 0x18];
	real uninverted_pitch;
};
/* how long the start and back buttons have been down */
struct s_player_menu_buttons
{
	byte unknown00[0xa];
};
void player_control_update_action_flags(s_player_input_sample_view *action, s_player_menu_buttons const *triggers);
real unit_zoom_level_scale(long unit_index, short zoom_level);
bool input_is_using_flight_controls(long gamepad_index);

static s_mouse_look_player const *mouse_look_player(long player_index)
{
	return (s_mouse_look_player const *)g_player_records->data + (player_index & 0xffff);
}

/* whether the player's own setting in the game's menu turns up and down
   round now: always, or while flying (s_gamepad_preferences) */
static bool mouse_look_is_inverted(long gamepad_index)
{
	byte const *preferences = g_input_gamepad_globals + gamepad_index * 0x1c;
	return preferences[0x1a] || (preferences[0x1b] && input_is_using_flight_controls(gamepad_index));
}

/* What part of the turn is left, as for the sticks: zoomed, the turn is as
   much smaller as the picture is magnified, and being stunned slows it. */
static real mouse_look_turn_scale(s_mouse_look_player const *player)
{
	if (player->unit_index == NONE)
		return 1.0f;

	real scale = 1.0f;
	short zoom_level = g_player_control_globals->entries[player->user_index].desired_zoom_level;
	if (zoom_level != NONE)
		scale /= unit_zoom_level_scale(player->unit_index, zoom_level);

	byte const *unit = *(byte *const *)(g_object_headers->data + (player->unit_index & 0xffff) * 12 + 8);
	byte const *player_globals = *(byte *const *)((byte const *)g_globals_tag + 0x134);
	real stun_slowing = *(real const *)(unit + 0x2e4) * *(real const *)(player_globals + 0x7c);
	return scale * (1.0f - stun_slowing);
}

bool port_mouse_aims(long player_index)
{
	return player_index != NONE && mouse_look_player(player_index)->user_index != NONE &&
		port_window_mouse_aims(mouse_look_player(player_index)->gamepad_index);
}

void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta)
{
	if (!port_mouse_aims(player_index))
		return;

	s_mouse_look_player const *player = mouse_look_player(player_index);
	real right, down;
	port_window_mouse_turn(&right, &down);

	/* a script holds the view still, or the game stands in a pause: the
	   sticks turn nothing then either (player_control_read_gamepad) */
	if ((g_player_control_globals->look_restrictions & 1) || (g_game_time_globals->active && g_game_time_globals->is_paused))
		return;

	real scale = mouse_look_turn_scale(player);
	s_player_input_sample_view look;
	memset(&look, 0, sizeof(look));
	look.yaw_delta = -right * scale;
	look.uninverted_pitch = -down * scale;
	look.pitch_delta = mouse_look_is_inverted(player->gamepad_index) ? -look.uninverted_pitch : look.uninverted_pitch;

	/* The scripts' part: a lesson waits until the player has looked up, and
	   a scene may allow one direction alone. The buttons it waits to be let
	   go of stay as they were, as this input has none. */
	s_player_menu_buttons const no_buttons = {{0}};
	dword waiting = g_player_control_globals->input_lock_mask;
	player_control_update_action_flags(&look, &no_buttons);
	g_player_control_globals->input_lock_mask = waiting;

	*yaw_delta += look.yaw_delta;
	*pitch_delta += look.pitch_delta;
}
