// @flags /O2 /Gr
// Convert between the seven game type defaults and their saved file types.
// Profiles, Race, Headhunter and playlists have file types with no corresponding defaults index.

#include "saved_game_variant_types.h"

// Returns the save type for an e_variant_defaults index. The result is undefined outside 0 through 6.
// @retail 0x216ab0
long game_variant_get_file_type(long defaults_index)
{
	switch (defaults_index)
	{
	case _variant_defaults_slayer:
		return _saved_game_type_slayer;
	case _variant_defaults_oddball:
		return _saved_game_type_oddball;
	case _variant_defaults_juggernaut:
		return _saved_game_type_juggernaut;
	case _variant_defaults_king_of_the_hill:
		return _saved_game_type_king_of_the_hill;
	case _variant_defaults_capture_the_flag:
		return _saved_game_type_capture_the_flag;
	case _variant_defaults_assault:
		return _saved_game_type_assault;
	case _variant_defaults_territories:
		return _saved_game_type_territories;
	default:
		__assume(0);
	}
}

// Returns the e_variant_defaults index for a playable save type. The result is undefined for any other value.
// @retail 0x216b00
long saved_game_get_variant_index(long file_type)
{
	switch (file_type)
	{
	case _saved_game_type_slayer:
		return _variant_defaults_slayer;
	case _saved_game_type_oddball:
		return _variant_defaults_oddball;
	case _saved_game_type_juggernaut:
		return _variant_defaults_juggernaut;
	case _saved_game_type_king_of_the_hill:
		return _variant_defaults_king_of_the_hill;
	case _saved_game_type_capture_the_flag:
		return _variant_defaults_capture_the_flag;
	case _saved_game_type_assault:
		return _variant_defaults_assault;
	case _saved_game_type_territories:
		return _variant_defaults_territories;
	default:
		__assume(0);
	}
}
