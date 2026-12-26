/* The options that a game starts with: the kind of game, its map, its rules, the machines and the players. The menus,
   the network session or the level before fill them in, and the game in progress (g_current_game) keeps a copy from
   game_type on. */

#ifndef GAME_OPTION_RECORDS_H
#define GAME_OPTION_RECORDS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "machine_address.h"
#include "globals.h"

struct s_session_player_id
{
	byte index;
	byte unknown1;
	byte unknown2;
	byte unknown3;
	byte unknown4[8];
};

enum { k_session_player_name_length = 32 };  /* with the zero at the end */

/* The weapons and grenades that a player takes along to the next level. There is a set for each of the two
   representations that a campaign plays with, and the starting location of a level says which one is in use there. */
enum
{
	k_loadout_weapon_count = 3,
	k_loadout_representation_count = 2
};

struct s_saved_weapon_state
{
	short weapon_kind;
	short rounds_unloaded;
	short rounds_loaded;
	short charge_percent;
};
CHECK_SIZE(s_saved_weapon_state, 8);

struct s_player_loadout
{
	byte valid;
	byte unknown01;
	s_saved_weapon_state weapons[k_loadout_weapon_count];
	byte grenades[2];               /* how many of each kind */
};
CHECK_SIZE(s_player_loadout, 0x1c);
CHECK_OFFSET(s_player_loadout, weapons, 2);
CHECK_OFFSET(s_player_loadout, grenades, 0x1a);

/* A player in the options of a game */
struct s_session_player
{
	byte active;
	byte has_left_game;
	short index;                    /* which of the players on its machine, 0 to 3 */
	long controller;
	s_machine_address machine;
	s_session_player_id id;
	byte unknown1a[2];
	wchar_t name[k_session_player_name_length];
	byte appearance[16];
	byte unknown6c[0x98 - 0x6c];
	byte team_index;
	byte unknown99[0xa0 - 0x99];
	long matchmaking_list_index;
	short adjusted_level;
	short hopper_level;
	long hopper_rating;
	s_player_loadout loadouts[k_loadout_representation_count];
};
CHECK_SIZE(s_session_player, 0xe4);
CHECK_OFFSET(s_session_player, name, 0x1c);
CHECK_OFFSET(s_session_player, team_index, 0x98);
CHECK_OFFSET(s_session_player, matchmaking_list_index, 0xa0);
CHECK_OFFSET(s_session_player, hopper_rating, 0xa8);
CHECK_OFFSET(s_session_player, loadouts, 0xac);

/* the room for the path of a map's scenario, with the zero at the end */
enum { k_map_path_length = 0x104 };

/* s_current_game keeps these options from its game_type on and names the fields in the same way where it can. */
struct s_game_options
{
	long game_type;                 /* the kind of game, an e_game_loop_state */
	char simulation_mode;           /* _simulation_local through _simulation_distributed_authority */
	byte network_session_kind;      /* one more than the session's e_network_session_type, or 0 without a session */
	short ticks_per_second;
	byte game_id[8];                /* random, for each game anew */
	long initial_random_state;
	long campaign_id;
	long map_id;
	char map_path[k_map_path_length];
	short starting_bsp_index;
	byte unknown122[2];
	bool unknown124;                /* cleared when the game starts, read by nothing */
	byte unknown125[3];
	byte script_flag_570;           /* script function 570 returns it (g_current_game->flag130). Nothing sets it but to 0 */
	byte unknown129;
	short selected_difficulty;
	bool is_cooperative;
	bool is_single_player;          /* one player in a campaign without a session */
	byte unknown12e[2];
	long hopper_index;              /* only for a multiplayer game from matchmaking, otherwise NONE */
	byte multiplayer_rules[0x130];  /* an s_game_variant */
	long menu_reason;               /* only for the main menu, an e_menu_open_reason */
	long machine_mask;              /* a bit for each of the machines in use */
	s_machine_address machines[k_variant_player_limit];  /* as many as players */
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
