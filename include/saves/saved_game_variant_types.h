/* The numbers of the multiplayer game types. Each of the seven playable types has one number for the save file,
   one for its default rules and one for the engine that runs the match. A game variant is the rules of a multiplayer
   game. This file also has the choices for its starting weapons, and the size and field offsets of a variant that
   sessions and the lobby store as bytes. */

#ifndef SAVED_GAME_VARIANT_TYPES_H
#define SAVED_GAME_VARIANT_TYPES_H

/* What a saved file holds: a profile, the rules for one game type or a playlist. The low four bits of a file index
   select the file type. These values also index the tables of storage names and localized labels. */
enum e_saved_game_type
{
	_saved_game_type_profile,
	_saved_game_type_slayer,
	_saved_game_type_king_of_the_hill,
	_saved_game_type_race,
	_saved_game_type_oddball,
	_saved_game_type_juggernaut,
	_saved_game_type_headhunter,
	_saved_game_type_capture_the_flag,
	_saved_game_type_assault,
	_saved_game_type_territories,
	_saved_game_type_playlist,

	k_saved_game_file_type_count,

	k_saved_game_file_first_variant_type = _saved_game_type_slayer,
	k_saved_game_file_last_variant_type = _saved_game_type_territories
};

/* Indices in g_game_engine_table. Numbers 0, 5, 6 and 10 have no engine. Validation rejects a variant with
   any of them and resets it to Slayer defaults. */
enum e_match_engine
{
	_match_engine_inactive = 0,
	_match_engine_capture_the_flag = 1,
	_match_engine_slayer = 2,
	_match_engine_oddball = 3,
	_match_engine_king_of_the_hill = 4,
	_match_engine_juggernaut = 7,
	_match_engine_territories = 8,
	_match_engine_assault = 9,
	_match_engine_invalid = 10,
	k_match_engine_table_size = 11
};

/* The default rules of each playable game type, as indices for variant_defaults_initialize. The order differs
   from that of e_saved_game_type. */
enum e_variant_defaults
{
	_variant_defaults_slayer = 0,
	_variant_defaults_oddball = 1,
	_variant_defaults_juggernaut = 2,
	_variant_defaults_king_of_the_hill = 3,
	_variant_defaults_capture_the_flag = 4,
	_variant_defaults_assault = 5,
	_variant_defaults_territories = 6,
	k_variant_defaults_count = 7
};

/* The choices for the two starting weapons of a game variant. 0 keeps the weapon that the map gives.
   1 removes the weapon. 2 chooses one at random. For choices 3 through 20, multiplayer_weapon_from_setting
   looks up the weapon in the weapon list of the multiplayer globals.
   That list has another order (_listed_weapon_* in multiplayer_starting_weapons.h). A choice whose weapon is not
   identified has the name of its slot there. */
enum e_starting_weapon_setting
{
	_starting_weapon_none = 1,
	_starting_weapon_random = 2,
	_starting_weapon_battle_rifle = 3,
	_starting_weapon_pistol = 4,
	_starting_weapon_for_slot_1 = 5,
	_starting_weapon_plasma_pistol = 6,
	_starting_weapon_for_slot_7 = 7,
	_starting_weapon_rocket_launcher = 8,
	_starting_weapon_shotgun = 9,
	_starting_weapon_sniper_rifle = 10,
	_starting_weapon_brute = 11,
	_starting_weapon_needler = 12,
	_starting_weapon_rifle = 13,
	_starting_weapon_for_slot_13 = 14,
	_starting_weapon_for_slot_11 = 15,
	_starting_weapon_for_slot_15 = 16,
	_starting_weapon_sword = 17,
	_starting_weapon_for_slot_8 = 18,
	_starting_weapon_for_slot_16 = 19,
	_starting_weapon_for_slot_17 = 20
};

/* Sessions and the lobby keep a game variant (s_game_variant) as plain bytes. The low bit of
   the rule flags enables teams. The engine settings depend on the game type. The mode parameter is the
   setting four bytes into them: the time between moves of the hill, the speed of the juggernaut, the
   number of balls, the time to capture a territory or the time before a dropped flag or bomb resets. */
enum
{
	k_game_variant_size = 0x130,
	k_game_variant_engine_offset = 0x44,
	k_game_variant_rule_flags_offset = 0x48,
	k_game_variant_engine_settings_offset = 0xf0,
	k_game_variant_mode_parameter_offset = 0xf4
};

/* Returns the e_saved_game_type for an e_variant_defaults index. The index must be from 0 through 6.
   There is no fallback type. */
long __fastcall game_variant_get_file_type(long defaults_index);

/* Returns the e_variant_defaults index for a playable save type. The caller must exclude profiles, Race, Headhunter
   and playlists. There is no fallback index. */
long __fastcall saved_game_get_variant_index(long file_type);

#endif
