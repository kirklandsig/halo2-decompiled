/* Saved and active hints for each local player. */

#ifndef PLAYER_HINT_STATE_H
#define PLAYER_HINT_STATE_H

#include "player_action.h"
#include "layout_checks.h"

struct s_hint_screen_bounds
{
	short top, left, bottom, right;
};

/* A unit request recorded at the current tick. */
struct s_player_request_history_entry
{
	long time;
	short request_type;
	short result;
};
CHECK_SIZE(s_player_request_history_entry, 0x8);
CHECK_OFFSET(s_player_request_history_entry, time, 0x0);
CHECK_OFFSET(s_player_request_history_entry, request_type, 0x4);
CHECK_OFFSET(s_player_request_history_entry, result, 0x6);

/* A hint's state in player_hint_update and the ticks left in it. */
struct s_player_hint_transition
{
	short state;
	short ticks;
};
CHECK_SIZE(s_player_hint_transition, 0x4);
CHECK_OFFSET(s_player_hint_transition, state, 0x0);
CHECK_OFFSET(s_player_hint_transition, ticks, 0x2);

struct s_flag_pair
{
	dword low;
	dword high;
};
CHECK_SIZE(s_flag_pair, 0x8);
CHECK_OFFSET(s_flag_pair, low, 0x0);
CHECK_OFFSET(s_flag_pair, high, 0x4);

/* The interaction target of a local player and the number of button releases at that target.
   The value selects the hands for a weapon or the seat for a vehicle. */
struct s_hint_interaction_state
{
	word type;
	byte unknown02[0x2];
	long object_index;
	short count;
	short unknown0a;
	short value;
	byte unknown0e[0x2];
};
CHECK_SIZE(s_hint_interaction_state, 0x10);
CHECK_OFFSET(s_hint_interaction_state, type, 0x0);
CHECK_OFFSET(s_hint_interaction_state, object_index, 0x4);
CHECK_OFFSET(s_hint_interaction_state, count, 0x8);
CHECK_OFFSET(s_hint_interaction_state, unknown0a, 0xa);
CHECK_OFFSET(s_hint_interaction_state, value, 0xc);

/* One local player's hints. The conditions compare the current and previous actions and read
   interaction bits at +0xa4. Once initialized, the data at +0x1a4 holds starting angles, a starting
   position or the number of consecutive zoom ticks for the active hint. */
struct s_player_hint_state
{
	s_player_hint_transition transitions[32];
	long current_hint_index;
	long elapsed_ticks;
	s_player_action action;
	s_player_action previous_action;
	/* Hint conditions also read these bytes by offset. Keeping the two views in a union
	   preserves the address calculation when Clang inlines player_hint_track_interaction. */
	union
	{
		s_hint_interaction_state interaction;
		byte interaction_bytes[0x10];
	};
	s_player_request_history_entry requests[4];
	dword hint_progress[8];
	long profile_index;
	byte pending_hint_flags;
	byte device_use_ticks;
	byte weapon_switch_reset_ticks;
	byte weapon_switch_count;
	byte grenade_kill_ticks;
	byte melee_kill_ticks;
	byte weapon_kill_ticks;
	byte grenade_pickup_ticks;
	byte unknown19c[4];
	byte initialized;
	byte unknown1a1[0x3];
	union
	{
		point3f start_position;
		long zoom_ticks;
		struct
		{
			byte unknown1a4[8];
			byte turned_negative;
			byte turned_positive;
		};
	};
};
CHECK_SIZE(s_player_hint_state, 0x1b0);
CHECK_OFFSET(s_player_hint_state, transitions, 0x0);
CHECK_OFFSET(s_player_hint_state, current_hint_index, 0x80);
CHECK_OFFSET(s_player_hint_state, elapsed_ticks, 0x84);
CHECK_OFFSET(s_player_hint_state, action, 0x88);
CHECK_OFFSET(s_player_hint_state, previous_action, 0xe4);
CHECK_OFFSET(s_player_hint_state, interaction, 0x140);
CHECK_OFFSET(s_player_hint_state, interaction_bytes, 0x140);
CHECK_OFFSET(s_player_hint_state, requests, 0x150);
CHECK_OFFSET(s_player_hint_state, hint_progress, 0x170);
CHECK_OFFSET(s_player_hint_state, profile_index, 0x190);
CHECK_OFFSET(s_player_hint_state, pending_hint_flags, 0x194);
CHECK_OFFSET(s_player_hint_state, device_use_ticks, 0x195);
CHECK_OFFSET(s_player_hint_state, weapon_switch_reset_ticks, 0x196);
CHECK_OFFSET(s_player_hint_state, weapon_switch_count, 0x197);
CHECK_OFFSET(s_player_hint_state, grenade_kill_ticks, 0x198);
CHECK_OFFSET(s_player_hint_state, melee_kill_ticks, 0x199);
CHECK_OFFSET(s_player_hint_state, weapon_kill_ticks, 0x19a);
CHECK_OFFSET(s_player_hint_state, grenade_pickup_ticks, 0x19b);
CHECK_OFFSET(s_player_hint_state, initialized, 0x1a0);
CHECK_OFFSET(s_player_hint_state, start_position, 0x1a4);
CHECK_OFFSET(s_player_hint_state, zoom_ticks, 0x1a4);
CHECK_OFFSET(s_player_hint_state, turned_negative, 0x1ac);
CHECK_OFFSET(s_player_hint_state, turned_positive, 0x1ad);

/* The states of the four local players and what the scripts set for all of them. */
struct s_player_hint_globals
{
	s_player_hint_state signed_in_players[4];
	long scripted_hint_string_id;
	union
	{
		byte is_hint_overridden;
		bool override_enabled;
	};
	union
	{
		byte hints_enabled;
		bool show_hints;
	};
	byte unknown6c6[0x2];
};
CHECK_SIZE(s_player_hint_globals, 0x6c8);
CHECK_OFFSET(s_player_hint_globals, signed_in_players, 0x0);
CHECK_OFFSET(s_player_hint_globals, scripted_hint_string_id, 0x6c0);
CHECK_OFFSET(s_player_hint_globals, is_hint_overridden, 0x6c4);
CHECK_OFFSET(s_player_hint_globals, override_enabled, 0x6c4);
CHECK_OFFSET(s_player_hint_globals, hints_enabled, 0x6c5);
CHECK_OFFSET(s_player_hint_globals, show_hints, 0x6c5);

/* A hint in the HUD settings tag. Times are in seconds. */
struct s_player_hint_definition
{
	long value; /* its text */
	word display_limit_seconds; /* Zero removes the time limit on display. */
	word limit; /* how often the player must follow it to complete it, 1 to 3 */
	word grace_period_time; /* how long it stays after its conditions end */
	short duration; /* the pause after the player followed it */
	real display_delay_time;
	byte flags; /* Bit 0 excludes multiplayer. */
	byte unknown11[0x3];
};
CHECK_SIZE(s_player_hint_definition, 0x14);
CHECK_OFFSET(s_player_hint_definition, value, 0x0);
CHECK_OFFSET(s_player_hint_definition, display_limit_seconds, 0x4);
CHECK_OFFSET(s_player_hint_definition, limit, 0x6);
CHECK_OFFSET(s_player_hint_definition, grace_period_time, 0x8);
CHECK_OFFSET(s_player_hint_definition, duration, 0xa);
CHECK_OFFSET(s_player_hint_definition, display_delay_time, 0xc);
CHECK_OFFSET(s_player_hint_definition, flags, 0x10);

struct s_player_hint_table
{
	byte unknown00[0x420];
	long count;
	s_player_hint_definition *entries;
};
CHECK_SIZE(s_player_hint_table, 0x428);
CHECK_OFFSET(s_player_hint_table, count, 0x420);
CHECK_OFFSET(s_player_hint_table, entries, 0x424);

/* Allocates the state in the game state, so that it is saved with the game. */
void player_hint_state_initialize(void);

/* Clears the state for a new map, with the hints on. No player has a hint or a profile yet. */
void player_hint_state_initialize_for_new_map(void);

/* Saves the changed hint progress of the players to their profile files. */
void player_hint_state_dispose_from_old_map(void);

extern s_player_hint_globals *g_player_hint_globals;

#endif
