// @flags /O2 /Gr
// Saved games use localized labels for file types and the built-in player profile.

#include "base_definitions.h"
#include <string.h>

// The length stops at 255 even if the text has no terminator.
// The inline declaration matches the original code in matchmaking_screen_update_gathering.
// Credit goes to andrewnakas for this declaration.
// @retail 0x217b70
inline dword unicode_string_length_bounded(word const *text)
{
	dword length;
	for (length = 0; length < 255; length++)
	{
		if (!text[length])
			break;
	}
	return length;
}

wchar_t const *saved_game_storage_get_default_profile_name(long language);
wchar_t const *saved_game_type_get_profile_name(long language);
wchar_t const *saved_game_type_get_slayer_name(long language);
wchar_t const *saved_game_type_get_king_of_the_hill_name(long language);
wchar_t const *saved_game_type_get_race_name(long language);
wchar_t const *saved_game_type_get_oddball_name(long language);
wchar_t const *saved_game_type_get_juggernaut_name(long language);
wchar_t const *saved_game_type_get_headhunter_name(long language);
wchar_t const *saved_game_type_get_capture_the_flag_name(long language);
wchar_t const *saved_game_type_get_assault_name(long language);
wchar_t const *saved_game_type_get_territories_name(long language);
wchar_t const *saved_game_type_get_playlist_name(long language);

// Copies the localized default profile name or save type label, leaving an empty string for an unknown ID.
// @retail 0x217a80
void saved_game_get_localized_name(long string_handle_2, long language, word *buffer)
{
	const word *text = L"";
	switch (string_handle_2)
	{
	case 0x1b0006e8: text = saved_game_storage_get_default_profile_name(language); break;
	case 0x1b0006e9: text = saved_game_type_get_profile_name(language); break;
	case 0x130006ea: text = saved_game_type_get_slayer_name(language); break;
	case 0x110006eb: text = saved_game_type_get_king_of_the_hill_name(language); break;
	case 0x110006ec: text = saved_game_type_get_race_name(language); break;
	case 0x140006ed: text = saved_game_type_get_oddball_name(language); break;
	case 0x170006ee: text = saved_game_type_get_juggernaut_name(language); break;
	case 0x170006ef: text = saved_game_type_get_headhunter_name(language); break;
	case 0x100006f0: text = saved_game_type_get_capture_the_flag_name(language); break;
	case 0x140006f1: text = saved_game_type_get_assault_name(language); break;
	case 0x180006f2: text = saved_game_type_get_territories_name(language); break;
	case 0x150006f3: text = saved_game_type_get_playlist_name(language); break;
	}
	wcsncpy(buffer, text, 0xff);
	buffer[0xff] = 0;
}
