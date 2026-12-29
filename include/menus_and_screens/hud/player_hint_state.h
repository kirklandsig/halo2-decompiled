/* The hints that teach a player the controls, one set for each local player. The game remembers recent actions,
   chooses a hint for the HUD and saves in the player's profile how far the player is with each hint. A hint's goal
   is the action it asks for, such as crouching.
   Start at s_player_hint_state, one player's hints. player_hint_update in player_hints.cpp runs them each tick,
   and player_hint_conditions.cpp has the conditions and goals. */

#ifndef PLAYER_HINT_STATE_H
#define PLAYER_HINT_STATE_H

#include "player_action.h"
#include "player_profile_storage.h"
#include "local_players.h"
#include "layout_checks.h"

/* Indices into the HUD hint table. Lower indices normally take precedence. The number in a vehicle hint is
   the hint_type of the vehicle's tag (e_vehicle_hint_type in vehicle_tag_definition.h): type 1 asks for the
   offhand trigger, type 3 for firing and boosting, type 4 for boosting, the B button and tricks. */
enum e_player_hint
{
	_hint_toggle = 0, /* the light or camouflage button */
	_hint_crouch = 1,
	_hint_look_both_ways = 2,
	_hint_unused_3 = 3,
	_hint_leave_seat = 4,
	_hint_use_device = 5,
	_hint_enter_vehicle = 6,
	_hint_take_weapon = 7,
	_hint_take_second_weapon = 8,
	_hint_fire_second_weapon = 9,
	_hint_look_while_driving = 10,
	_hint_drive = 11,
	_hint_look_on_foot = 12,
	_hint_walk = 13,
	_hint_end_zoom = 14,
	_hint_weapon_kill = 15,
	_hint_zoom = 16,
	_hint_grenade_kill = 17,
	_hint_melee_kill = 18,
	_hint_unused_19 = 19,
	_hint_board_vehicle = 20,
	_hint_shield_recharging = 21,
	_hint_low_shield = 22,
	_hint_reload = 23,
	_hint_vehicle_1_offhand_trigger = 24,
	_hint_vehicle_3_fire = 25,
	_hint_vehicle_4_boost = 26,
	_hint_vehicle_4_b_button = 27,
	_hint_vehicle_3_boost = 28,
	_hint_vehicle_4_trick = 29,
	_hint_team_chat = 30,
	_hint_priority_toggle = 31, /* the same button, ahead of all other hints on the tick it first qualifies */
	k_player_hint_count
};

enum
{
	k_player_request_history_count = 4,
	k_hint_progress_complete = 3
};

/* Bits of s_player_hint_state::pending_hint_flags, set when a script asks for a hint. */
enum
{
	_hint_request_toggle_bit = 0,
	_hint_request_crouch_bit = 1,
	_hint_request_priority_toggle_bit = 2,
	k_hint_request_toggle = 1 << _hint_request_toggle_bit,
	k_hint_request_crouch = 1 << _hint_request_crouch_bit,
	k_hint_request_priority_toggle = 1 << _hint_request_priority_toggle_bit
};

/* One request made to a local player's unit, such as to enter or leave a vehicle. The history keeps four
   requests and replaces the oldest when another arrives. */
struct s_player_request_history_entry
{
	long time;  /* Game tick when the unit received the request. */
	short request_type;  /* e_unit_request_type in unit_request_dispatch.h. */
	short result;  /* Nonzero if the unit accepted the request. */
};
CHECK_SIZE(s_player_request_history_entry, 0x8);
CHECK_OFFSET(s_player_request_history_entry, time, 0x0);
CHECK_OFFSET(s_player_request_history_entry, request_type, 0x4);
CHECK_OFFSET(s_player_request_history_entry, result, 0x6);

/* The stages of a hint. The HUD can draw the selected hint during the active and grace periods. */
enum e_player_hint_state
{
	_hint_waiting = 0,
	_hint_display_delay = 1,
	_hint_active = 2,
	_hint_grace_period = 3,
	_hint_pause = 4,
	_hint_complete = 5
};

/* A hint's state in player_hint_update and the ticks left in it. */
struct s_player_hint_transition
{
	short state;  /* e_player_hint_state */
	short ticks;
};
CHECK_SIZE(s_player_hint_transition, 0x4);
CHECK_OFFSET(s_player_hint_transition, state, 0x0);
CHECK_OFFSET(s_player_hint_transition, ticks, 0x2);

/* The first two words of hint_progress in a profile. Bit i in each supplies one bit of hint i's
   progress. A value of 3 means complete, even for a goal that took only one success. */
struct s_hint_progress_bits
{
	dword low;
	dword high;
};
CHECK_SIZE(s_hint_progress_bits, 0x8);
CHECK_OFFSET(s_hint_progress_bits, low, 0x0);
CHECK_OFFSET(s_hint_progress_bits, high, 0x4);

/* The local player's use-button releases. Changing the interaction kind or object resets the count.
   Changing seats or hands on the same target leaves both the count and target_value alone. */
struct s_hint_interaction_state
{
	word type;  /* e_interaction_kind in player_interaction.h. */
	byte unknown02[0x2];
	long object_index;
	short release_count;
	/* Hint conditions never read this word. */
	short unknown0a;  /* Cleared with release_count. */
	short target_value;  /* Weapon flags or the low byte of the seat index. */
	byte unknown0e[0x2];
};
CHECK_SIZE(s_hint_interaction_state, 0x10);
CHECK_OFFSET(s_hint_interaction_state, type, 0x0);
CHECK_OFFSET(s_hint_interaction_state, object_index, 0x4);
CHECK_OFFSET(s_hint_interaction_state, release_count, 0x8);
CHECK_OFFSET(s_hint_interaction_state, unknown0a, 0xa);
CHECK_OFFSET(s_hint_interaction_state, target_value, 0xc);

/* One local player's hint history. The selected goal uses the last union to track movement,
   changes in view angle (radians) or consecutive ticks spent zoomed in. */
struct s_player_hint_state
{
	s_player_hint_transition transitions[k_player_hint_count];
	long current_hint_index;  /* NONE when no hint is selected. */
	long elapsed_ticks;  /* Time in the active and grace periods, excluding the display delay. */
	s_player_action action;
	s_player_action previous_action;
	/* Hint conditions also read these bytes by offset. Keeping the two views in a union
	   preserves the address calculation when the compiler inlines player_hint_track_interaction. */
	union
	{
		s_hint_interaction_state interaction;
		byte interaction_bytes[sizeof(s_hint_interaction_state)];
	};
	s_player_request_history_entry requests[k_player_request_history_count];
	dword hint_progress[k_hint_progress_word_count];
	long profile_index;  /* File to receive this progress, or NONE. */
	byte pending_hint_flags;  /* the k_hint_request_ flags of hints that a script has asked for */
	/* Recent actions count down from one second. Each counted weapon switch starts a two-second timer again,
	   and the count returns to zero when the timer runs out. */
	byte device_use_ticks;
	byte weapon_switch_reset_ticks;
	byte weapon_switch_count;
	byte grenade_kill_ticks;
	byte melee_kill_ticks;
	byte weapon_kill_ticks;
	byte grenade_pickup_ticks;
	byte unknown19c;
	byte progress_unsaved;  /* A change still needs to be written to the profile file. */
	byte unknown19e[2];
	byte goal_initialized;  /* The current goal has recorded its starting values. */
	byte unknown1a1[0x3];
	union  /* What the current goal measures from. */
	{
		point3f start_position;
		point2f start_angles;
		long zoom_ticks;
		struct
		{
			real start_yaw;
			real start_pitch;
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
CHECK_OFFSET(s_player_hint_state, progress_unsaved, 0x19d);
CHECK_OFFSET(s_player_hint_state, start_angles, 0x1a4);
CHECK_OFFSET(s_player_hint_state, start_yaw, 0x1a4);
CHECK_OFFSET(s_player_hint_state, start_pitch, 0x1a8);
CHECK_OFFSET(s_player_hint_state, goal_initialized, 0x1a0);
CHECK_OFFSET(s_player_hint_state, start_position, 0x1a4);
CHECK_OFFSET(s_player_hint_state, zoom_ticks, 0x1a4);
CHECK_OFFSET(s_player_hint_state, turned_negative, 0x1ac);
CHECK_OFFSET(s_player_hint_state, turned_positive, 0x1ad);

/* The states of the four local players and what the scripts set for all of them. */
struct s_player_hint_globals
{
	s_player_hint_state players[k_local_player_limit];
	long scripted_hint_string_id;
	bool is_hint_overridden;
	bool hints_enabled;
	byte unknown6c6[0x2];
};
CHECK_SIZE(s_player_hint_globals, 0x6c8);
CHECK_OFFSET(s_player_hint_globals, players, 0x0);
CHECK_OFFSET(s_player_hint_globals, scripted_hint_string_id, 0x6c0);
CHECK_OFFSET(s_player_hint_globals, is_hint_overridden, 0x6c4);
CHECK_OFFSET(s_player_hint_globals, hints_enabled, 0x6c5);

/* A hint in the HUD settings tag. Times are in seconds. */
struct s_player_hint_definition
{
	long hint_string_id;
	word display_limit_seconds; /* Zero removes the time limit on display. */
	word completion_limit; /* 1 to 3 successes. Other values let the hint repeat indefinitely. */
	word grace_period_time; /* how long it stays after its conditions end */
	short pause_seconds; /* the pause after the player followed it */
	real display_delay_time;
	byte flags; /* k_hint_exclude_multiplayer in player_hint_conditions.cpp. */
	byte unknown11[0x3];
};
CHECK_SIZE(s_player_hint_definition, 0x14);
CHECK_OFFSET(s_player_hint_definition, hint_string_id, 0x0);
CHECK_OFFSET(s_player_hint_definition, display_limit_seconds, 0x4);
CHECK_OFFSET(s_player_hint_definition, completion_limit, 0x6);
CHECK_OFFSET(s_player_hint_definition, grace_period_time, 0x8);
CHECK_OFFSET(s_player_hint_definition, pause_seconds, 0xa);
CHECK_OFFSET(s_player_hint_definition, display_delay_time, 0xc);
CHECK_OFFSET(s_player_hint_definition, flags, 0x10);

extern s_player_hint_globals *g_player_hint_globals;

/* Allocates the state in the game state, so that it is saved with the game. */
void player_hint_state_initialize(void);

/* Clears the hint state for the new map, including the progress, and enables hints. Each player starts with no
   current hint and no link to a profile. player_hint_state_load_profiles restores the progress after player
   creation. */
void player_hint_state_initialize_for_new_map(void);

/* Saves each local player's changed hint progress to the profile file that it came from. Nothing is saved if
   another profile, or none, is signed in on the controller by then. */
void player_hint_state_dispose_from_old_map(void);

#endif
