/* port/window/mouse_look.cpp: turning the view by an angle, with the mouse
   itself (HALO2_PORT_WINDOW_MOUSE_AIM=1; docs/mouse_aim.md) or by tilting a phone
   (HALO2_PORT_TILT_AIM; port/android/host/tilt.c), the half that knows the game.
   window_player.c adds up the mouse's motion between two of the game's reads, and
   port/compat/not_x86/app.c adds up the phone's. tilt.c reads and scales the phone's turn.
   Here that becomes a part of the turn of the picture that
   the read was for, under the game's own rules for when a player may turn.

   The same call reports who has the buttons and, for a player who
   binds actions, which buttons do them. Only this side sees game records.
   The game calls port_mouse_aims and port_mouse_look (include/players/mouse_aim.h). */

#include "base_definitions.h"
#include "globals.h"
#include "gamepad_preferences.h"
#include "object_kinds.h"
#include "vehicle_tag_definition.h"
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

/* Follow the local control's desired level, even before the unit
   catches up. Without a unit a level left in the controls is stale. */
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

#ifndef __ANDROID__
/* Return the offhand button for the main gun's secondary input or
   the second gun's primary input. Otherwise return the B button for
   a third input outside multiplayer, or NONE if neither applies.
   The trigger inputs follow unit_update_weapon_control. */
static int vehicle_secondary_button(long vehicle_index, int offhand, int third)
{
	enum { primary_input = 0, secondary_input = 1, third_input = 2 };
	/* The mounted gun may belong to a child that shares its weapons. */
	long holder = vehicle_index;
	long primary = unit_find_usable_weapon(vehicle_index, &holder);
	auto unit = UNIT_RECORD_AT(holder);
	int slot = unit->secondary_weapon_slot;
	long weapons[] = {primary, slot == NONE ? NONE : unit->weapon_object_indices[slot]};
	bool uses_third = false;
	for (int hand = 0; hand < k_unit_hand_count; hand++)
	{
		long index = weapons[hand];
		if (index == NONE)
			continue;
		long tag = OBJECT_DATUM_AT(index)->definition_index;
		auto weapon = (s_weapon_definition const *)g_tag_instances[tag & k_tag_index_mask].bytes;
		for (long i = 0; i < weapon->trigger_count; i++)
		{
			int input = weapon->triggers[i].input_index;
			if (input == (hand == _unit_hand_primary ? secondary_input : primary_input))
				return offhand;
			if (input == third_input)
				uses_third = true;
		}
	}
	return uses_third && g_current_game->game_mode != _game_mode_multiplayer ? third : NONE;
}

/* Fill in the vehicle actions available to this rider as driver,
   gunner or both. vehicle_update_controls reads the boost and
   handbrake flags from different parts of the tag. Jump is the brake
   on the ground, ascent in hover and the trick button in flight. */
static void vehicle_actions(port_window_actions &actions, long vehicle_index, long rider,
	int offhand, int jump, int third)
{
	enum { can_boost = 1 << 28, has_handbrake = 1 << 17 };
	auto vehicle = UNIT_RECORD_AT(vehicle_index);
	if (vehicle->gunner_index == rider)
		actions.button[PORT_WINDOW_SECONDARY] = vehicle_secondary_button(vehicle_index, offhand, third);
	if (vehicle->driver_index != rider)
		return;

	long tag = vehicle->definition_index;
	auto definition = (s_vehicle_tag_definition const *)g_tag_instances[tag & k_tag_index_mask].bytes;
	if (definition->type == _vehicle_no_drive)
		return;
	if (definition->unit.flags & can_boost)
		actions.button[PORT_WINDOW_BOOST] = offhand;
	if (definition->flags & has_handbrake)
		actions.button[PORT_WINDOW_HANDBRAKE] = offhand;
	switch (definition->type)
	{
	case _vehicle_differential_drive:
	case _vehicle_wheel_drive:
	case _vehicle_skating:
		actions.button[PORT_WINDOW_BRAKE] = jump;
		break;
	case _vehicle_flight:
		actions.button[PORT_WINDOW_TRICK] = jump;
		break;
	}
}

/* Return the player's seat and available action buttons, with -1 for
   each missing entry. input_apply_layouts identifies the action on the
   trigger opposite primary fire. It can be melee even with grenades on B. */
static port_window_actions play_actions(s_player_datum const *player)
{
	port_window_actions actions;
	memset(&actions, -1, sizeof(actions));
	if (player->unit_index == NONE)
		return actions;

	auto gamepads = (s_player_gamepad_storage const *)g_input_gamepad_globals;
	auto const &mapped = gamepads->mapped[player->controller_index];
	auto buttons = gamepads->preferences[player->controller_index].button_map;
	int offhand = buttons[mapped.dual_fire_action_index];
	auto unit = UNIT_RECORD_AT(player->unit_index);
	actions.seat = unit->parent_seat_index;
	if (unit->parent_index != NONE)
	{
		if (actions.seat != NONE && OBJECT_DATUM_AT(unit->parent_index)->object_type == _object_kind_vehicle)
			vehicle_actions(actions, unit->parent_index, player->unit_index, offhand,
				buttons[_gamepad_action_jump], buttons[mapped.b_button_action_index]);
	}
	else if (unit->primary_weapon_slot != NONE && unit->secondary_weapon_slot != NONE)
		actions.button[PORT_WINDOW_LEFT_WEAPON] = offhand;
	else
	{
		actions.button[PORT_WINDOW_ZOOM] = buttons[_gamepad_action_zoom];
		actions.button[PORT_WINDOW_GRENADE] = buttons[_gamepad_action_throw_grenade];
	}
	return actions;
}

static void report_window_controls(s_player_datum const *player, bool menu_or_pause)
{
	if (port_window_report_input_mode(player->controller_index, menu_or_pause))
	{
		port_window_actions actions = play_actions(player);
		port_window_set_actions(&actions);
	}
}
#else
/* The Android app supplies its own controls. */
static void report_window_controls(s_player_datum const *, bool)
{
}
#endif

void port_mouse_look(long player_index, real *yaw_delta, real *pitch_delta)
{
	if (!mouse_look_is_local(player_index))
		return;

	/* a script holds the view still, or the game stands in a pause: the
	   sticks turn nothing then either (player_control_read_gamepad).
	   The mouse's turn and the phone's are spent even then. */
	bool paused = g_game_time_globals->active && g_game_time_globals->is_paused;
	bool may_turn = !paused && !(g_player_control_globals->look_restrictions & k_restrict_look);
	s_player_datum const *player = mouse_look_player(player_index);
	bool zoomed = mouse_look_zoom_level(player) != NONE;
	real right, down;
	if (port_window_mouse_turn(player->controller_index, zoomed, &right, &down) && may_turn)
		mouse_look_add_turn(player, right, down, mouse_look_is_inverted(player->controller_index), yaw_delta, pitch_delta);

	/* A script can hold the view still while the player walks. Only a
	   pause or a menu taking this controller's input gets the menu keys. */
	bool captured = window_manager_is_input_captured(player->controller_index);
	report_window_controls(player, paused || captured);

	/* The phone still needs to know whether to run the gyroscope and
	   show where to drag. It uses its own look inversion setting. */
	bool player_may_turn = may_turn && !captured;
	if (port_gamepad_tilt(player->controller_index, player_may_turn, zoomed, &right, &down))
		mouse_look_add_turn(player, right, down, false, yaw_delta, pitch_delta);
}
