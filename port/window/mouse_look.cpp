/* port/window/mouse_look.cpp: turning the view by an angle, with the mouse
   itself (HALO2_PORT_WINDOW_MOUSE_AIM=1; docs/mouse_aim.md) or by tilting a phone
   (HALO2_PORT_TILT_AIM; port/android/host/tilt.c), the half that knows the game.
   window_player.c adds up the mouse's motion between two of the game's reads, and
   port/compat/not_x86/app.c adds up the phone's. tilt.c reads and scales the phone's turn.
   Here that becomes a part of the turn of the picture that
   the read was for, under the game's own rules for when a player may turn.

   The game's source calls the two functions at the end (include/players/mouse_aim.h).
   The file is built as a game file is, so it uses the game's own records. */

#include "base_definitions.h"
#include "globals.h"
#include "gamepad_preferences.h"
#include "mouse_aim.h"
#include "player_control_gamepad_input.h"
#include "player_control_view.h"
#include "player_datum.h"
#include "unit_record.h"
#include "unit_view_scaling.h"
#include "window.h"
#include "window_manager.h"
#include "../runtime/host_input.h"
#include <string.h>

/* the players' rules in the globals tag, as far as they are read here */
struct s_mouse_look_player_rules
{
	byte unknown00[0x7c];
	real turn_and_jump_stun_penalty; /* the part of a turn that being stunned takes at most */
};

/* A picture's input, as player_control_read_gamepad fills it. The turn is in
   radians, left and up positive. uninverted_pitch holds the vertical stick input
   before inversion. For the mouse it holds the vertical turn before the game's
   look inversion. For the phone it holds the turn after the phone's own
   inversion setting takes effect. The sign sets the up or down flag that scripts read.

   This record and s_player_menu_buttons are the types that
   player_control_update_action_flags takes. Only the fields used here have
   names. src/players/player_control_view.cpp has both records whole. */
struct s_player_input_sample_view
{
	byte unknown00[offsetof(s_player_input_sample, yaw_delta)];
	real yaw_delta;
	real pitch_delta;
	byte unknown18[offsetof(s_player_input_sample, uninverted_pitch) - offsetof(s_player_input_sample, action_buttons)];
	real uninverted_pitch;
};
/* how long the start and back buttons have been down */
struct s_player_menu_buttons
{
	byte unknown00[_gamepad_action_start];
	byte start_frames_down;
	byte back_frames_down;
};
bool input_is_using_flight_controls(long gamepad_index);

static s_player_datum const *mouse_look_player(long player_index)
{
	return (s_player_datum const *)g_player_records->data + (player_index & k_player_slot_mask);
}

/* whether the player's own setting in the game's menu turns up and down round
   now: always, or while steering a hover or flight vehicle */
static bool mouse_look_is_inverted(long gamepad_index)
{
	s_player_gamepad_storage const *gamepads = (s_player_gamepad_storage const *)g_input_gamepad_globals;
	s_gamepad_preferences const &preferences = gamepads->preferences[gamepad_index];
	return preferences.is_look_inverted ||
		(preferences.is_flight_look_inverted && input_is_using_flight_controls(gamepad_index));
}

/* the player's zoom level, or NONE */
static short mouse_look_zoom_level(s_player_datum const *player)
{
	return player->unit_index == NONE ? NONE : g_player_control_globals->entries[player->user_index].desired_zoom_level;
}

/* What part of the turn is left, as for the sticks: zoomed, the turn is as much
   smaller as the picture is magnified, and being stunned slows it. */
static real mouse_look_turn_scale(s_player_datum const *player)
{
	if (player->unit_index == NONE)
		return 1.0f;

	real scale = 1.0f;
	short zoom_level = mouse_look_zoom_level(player);
	if (zoom_level != NONE)
		scale /= unit_zoom_level_scale(player->unit_index, zoom_level);

	s_unit_record const *unit = UNIT_RECORD_AT(player->unit_index);
	s_mouse_look_player_rules const *rules = (s_mouse_look_player_rules const *)g_globals_tag->player_information;
	real stun_slowing = unit->stun_strength * rules->turn_and_jump_stun_penalty;
	return scale * (1.0f - stun_slowing);
}

/* Adds a turn of the player's hand to the turn of a picture, all in radians.
   A script may block it or wait for it. inverted turns the view up as the hand
   goes down. */
static void mouse_look_add_turn(s_player_datum const *player, real right, real down, bool inverted,
	real *yaw_delta, real *pitch_delta)
{
	real scale = mouse_look_turn_scale(player);
	s_player_input_sample_view look;
	memset(&look, 0, sizeof(look));
	look.yaw_delta = -right * scale;
	look.uninverted_pitch = -down * scale;
	look.pitch_delta = inverted ? -look.uninverted_pitch : look.uninverted_pitch;

	/* Let scripts record the turn and restrict its direction. A lesson waits
	   until the player looks up, and a scene may allow only one direction.
	   This sample has no buttons, so the game can mistake it for a release
	   and clear shared button locks. Restore the mask so this sample
	   leaves those locks unchanged. */
	s_player_menu_buttons const no_buttons = {};
	dword waiting = g_player_control_globals->input_lock_mask;
	player_control_update_action_flags(&look, &no_buttons);
	g_player_control_globals->input_lock_mask = waiting;

	*yaw_delta += look.yaw_delta;
	*pitch_delta += look.pitch_delta;
}

/* whether this is a player of this machine: one of another PC has no user here */
static bool mouse_look_is_local(long player_index)
{
	return player_index != NONE && mouse_look_player(player_index)->user_index != NONE;
}

bool port_mouse_aims(long player_index)
{
	return mouse_look_is_local(player_index) && port_window_mouse_aims(mouse_look_player(player_index)->controller_index);
}

void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta)
{
	if (!mouse_look_is_local(player_index))
		return;

	/* a script holds the view still, or the game stands in a pause: the
	   sticks turn nothing then either (player_control_read_gamepad).
	   The mouse's turn and the phone's are spent even then. */
	bool may_turn = !(g_player_control_globals->look_restrictions & k_restrict_look) &&
		!(g_game_time_globals->active && g_game_time_globals->is_paused);
	s_player_datum const *player = mouse_look_player(player_index);
	real right, down;
	if (port_mouse_aims(player_index))
	{
		port_window_mouse_turn(&right, &down);
		if (may_turn)
			mouse_look_add_turn(player, right, down, mouse_look_is_inverted(player->controller_index), yaw_delta, pitch_delta);
	}

	/* Tell the phone whether it may turn the view, and add its turn.
	   With several players a menu may stand over a game that goes on. The
	   game drops this player's turn then (player_control_build_action). The
	   phone is told all the same, so that the app stops the gyroscope and
	   hides the hints where to drag.
	   The phone's own settings say which way it turns the view. The look
	   inversion of the game's menu is the stick's and does not count. */
	bool phone_may_turn = may_turn && !window_manager_is_input_captured(player->controller_index);
	if (port_gamepad_tilt(player->controller_index, phone_may_turn, mouse_look_zoom_level(player) != NONE, &right, &down))
		mouse_look_add_turn(player, right, down, false, yaw_delta, pitch_delta);
}
