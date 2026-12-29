/* The options that start a game: its map, rules and roster. Begin with s_game_options, the last record here.
   The menus, a network session or the previous campaign level choose them for the next game.
   The running game keeps these options, including the weapons and grenades carried between levels. */

#ifndef GAME_OPTION_RECORDS_H
#define GAME_OPTION_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "machine_address.h"
#include "globals.h"
#include "network_player_limits.h"
#include "player_datum.h"
#include "unit_object_type.h"

enum
{
	k_session_player_name_length = s_player_datum::k_name_capacity, /* includes the terminator */
	k_loadout_weapon_count = 3
};

/* Identifies a player. The roster uses all twelve bytes as a key.
   The fields are named for a player of a local game: session_options_add_local_players uses the slot in the
   roster followed by three 0xff bytes and eight zeros. In a network session the names below do not apply.
   The player's XUID fills all twelve bytes, user_id and user_flags of s_network_session_player.
   The session can use an online ID or one generated locally from the machine address and slot. */
struct s_session_player_id
{
	byte slot_index;
	byte local_id_fill_1;
	byte local_id_fill_2;
	byte local_id_fill_3;
	byte user_id_high_and_flags[2 * sizeof(dword)]; /* session_options_add_local_players fills these with zeros */
};
CHECK_SIZE(s_session_player_id, 12);

/* One weapon that a campaign player takes along to the next level: its damage type, first magazine and remaining
   charge.
   The next level uses the first weapon tag whose first barrel or melee damage matches that type. */
struct s_saved_weapon_state
{
	short weapon_kind; /* damage reporting type, or zero for an empty slot */
	short rounds_unloaded;
	short rounds_loaded;
	short charge_percent;
};
CHECK_SIZE(s_saved_weapon_state, 8);

/* The weapons and grenades that a campaign player starts a level with.
   Each player carries two campaign loadouts. The first starting location selects the alternate loadout
   if its campaign player model (representation_index) is 1. Otherwise, including when there are no
   starting locations, use slot 0. */
struct s_player_loadout
{
	byte valid; /* false leaves the unit's starting equipment alone */
	byte unknown01;
	s_saved_weapon_state weapons[k_loadout_weapon_count]; /* primary, spare, offhand */
	byte grenades[k_unit_grenade_type_count]; /* count of each kind */
};
CHECK_SIZE(s_player_loadout, k_player_loadout_size);
CHECK_OFFSET(s_player_loadout, weapons, 2);
CHECK_OFFSET(s_player_loadout, grenades, 0x1a);

/* One slot in the game's roster. The fields from name through hopper_rating hold the player's
   s_player_properties, copied together when the session builds the roster.
   Two other records have the same layout. The running game keeps its roster as s_game_options_player
   in globals.h. The game results copy id and the settings as bytes from each active slot.
   To add or readmit a player, the simulation fills a byte-packed s_player_creation_record on the stack
   in simulation_player_updates.cpp. It copies the settings as one block of words. */
struct s_session_player
{
	byte active; /* occupied even if the player has left */
	byte has_left_game;
	short machine_user_index; /* user slot on the player's machine. Validation requires 0 to 3 even after departure.
	                             The player pool clears its copy to NONE on departure.
	                             game_options_store_players copies that NONE into the next game's roster. */
	long controller; /* controller on that machine, also cleared to NONE on departure */
	s_machine_address machine; /* must be zero for a player who left */
	s_session_player_id id;
	byte unknown1a[2];
	wchar_t name[k_session_player_name_length];
	byte appearance[s_player_datum::k_appearance_size];
	byte clan_data[0x98 - 0x6c]; /* clan name and clan ID */
	byte team_index; /* 0xff if unassigned */
	byte other_properties[0xa0 - 0x99]; /* handicap, levels, betrayal limit flag, access level and padding */
	long hopper_index; /* the matchmaking playlist (hopper) of the levels and the rating below, or NONE */
	short adjusted_level; /* level used to calculate rating changes, or NONE */
	short hopper_level; /* player's level in that playlist, or NONE */
	long hopper_rating; /* rating in that playlist, or NONE */
	s_player_loadout loadouts[k_loadout_representation_count];
};
CHECK_SIZE(s_session_player, 0xe4);
CHECK_OFFSET(s_session_player, id, 0xe);
CHECK_OFFSET(s_session_player, name, 0x1c);
CHECK_OFFSET(s_session_player, team_index, 0x98);
CHECK_OFFSET(s_session_player, hopper_index, 0xa0);
CHECK_OFFSET(s_session_player, hopper_rating, 0xa8);
CHECK_OFFSET(s_session_player, loadouts, 0xac);

/* The options of a game that is about to start. game_options_apply copies this record into s_current_game,
   starting at game_mode. */
struct s_game_options
{
	long game_mode; /* e_game_mode. Validation also accepts 4 and 5 without a roster. */
	char simulation_mode; /* _simulation_local through _simulation_distributed_authority. Validation also accepts 0. */
	byte network_session_type_plus_one; /* one plus e_network_session_type, or zero without a session */
	short ticks_per_second; /* 1 to 300, normally half the display refresh rate */
	byte game_id[sizeof(__int64)]; /* generated for a new game or supplied by the session */
	long initial_random_state; /* seed shared by all machines */
	long campaign_id; /* NONE until a campaign is selected */
	long map_id; /* NONE until a map is selected */
	char map_path[k_map_path_length];
	short starting_bsp_index; /* first section of the level's geometry (structure BSP) to load, 0 to 15 */
	byte unknown122[2];
	/* The running game never tests this flag. */
	bool unused_option_flag; /* cleared by game_options_apply */
	byte unknown125[3];
	byte script_flag_570; /* defaults to zero. Script function 570 reads the copy in g_current_game->script_flag_570 */
	byte unknown129;
	short selected_difficulty; /* Easy through Legendary in the campaign */
	bool is_cooperative;
	bool is_solo_start; /* set for a solo campaign launched from the menu, cleared on level change */
	byte unknown12e[2];
	long hopper_index; /* matchmaking playlist, or NONE when the session starts without one */
	byte multiplayer_rules[k_game_variant_size]; /* s_game_variant */
	long menu_reason; /* e_menu_open_reason for the main menu */
	long machine_mask; /* bit i marks machines[i] in use */
	s_machine_address machines[k_variant_player_limit];
	byte local_machine_valid;
	s_machine_address local_machine;
	byte unknown2d3;
	s_session_player players[k_variant_player_limit];
	byte unknown1114[4];
};
CHECK_SIZE(s_game_options, 0x1118);
CHECK_OFFSET(s_game_options, map_path, 0x1c);
CHECK_OFFSET(s_game_options, starting_bsp_index, 0x120);
CHECK_OFFSET(s_game_options, selected_difficulty, 0x12a);
CHECK_OFFSET(s_game_options, hopper_index, 0x130);
CHECK_OFFSET(s_game_options, multiplayer_rules, 0x134);
CHECK_OFFSET(s_game_options, menu_reason, 0x264);
CHECK_OFFSET(s_game_options, machine_mask, 0x268);
CHECK_OFFSET(s_game_options, machines, 0x26c);
CHECK_OFFSET(s_game_options, local_machine_valid, 0x2cc);
CHECK_OFFSET(s_game_options, local_machine, 0x2cd);
CHECK_OFFSET(s_game_options, players, 0x2d4);

#endif
