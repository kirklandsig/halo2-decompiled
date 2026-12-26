/* A saved variant has a file type, a preset index for its defaults and an engine for play.
   saved_game_variant_types.cpp and saved_game_storage_blocks.cpp convert between them. */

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

/* Indices in g_game_engine_table. Validation rejects slots 5 and 6 by writing 10. */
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

/* Sessions and the lobby keep a game variant (s_game_variant) as plain bytes. They read these two
   fields of it: the engine (e_match_engine) and the rule flags, of which the lowest turns teams on. */
enum
{
	k_game_variant_size = 0x130,
	k_game_variant_engine_offset = 0x44,
	k_game_variant_rule_flags_offset = 0x48
};

long __fastcall game_variant_get_file_type(long defaults_index);
long __fastcall saved_game_get_variant_index(long file_type);

#endif
