/* The seven playable game types have separate numbers for the save file, the preset that supplies the default
   rules and the engine that runs the match. This file also gives the size and field offsets of a game
   variant stored as bytes by sessions and the lobby. */

#ifndef SAVED_GAME_VARIANT_TYPES_H
#define SAVED_GAME_VARIANT_TYPES_H

/* The low four bits of a file index select the file type. These values also index the tables
   of storage names and localized labels. */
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

/* Indices in g_game_engine_table. Validation rejects engine numbers 5 and 6 and resets the variant
   to Slayer defaults. */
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

/* Indices passed to variant_defaults_initialize, in preset order. */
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

/* Sessions and the lobby keep a game variant (s_game_variant) as plain bytes. The low bit of
   the rule flags enables teams. The engine settings depend on the game type. */
enum
{
	k_game_variant_size = 0x130,
	k_game_variant_engine_offset = 0x44,
	k_game_variant_rule_flags_offset = 0x48,
	k_game_variant_engine_settings_offset = 0xf0,
	k_game_variant_mode_parameter_offset = 0xf4
};

/* Returns the save type for a preset index from 0 through 6. */
long __fastcall game_variant_get_file_type(long defaults_index);

/* Returns the preset index for a playable save type. The caller must exclude profiles, Race, Headhunter
   and playlists. There is no fallback index. */
long __fastcall saved_game_get_variant_index(long file_type);

#endif
