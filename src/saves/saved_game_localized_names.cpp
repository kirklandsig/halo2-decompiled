// @flags /O2 /Gr
// Copies localized labels for saved game file types and the built-in player profile.
// Also measures the bounded length of a Unicode string.

#include "string_handles.h"
#include "base_definitions.h"
#include <string.h>
#include "saved_game_storage.h"
#include "saved_game_localized_names.h"

// Returns the length of a Unicode string, stopping at k_localized_name_limit even without a terminator.
// The inline declaration matches the original code in matchmaking_screen_update_gathering.
// @retail 0x217b70
inline dword unicode_string_length_bounded(word const *text)
{
	dword length;
	for (length = 0; length < k_localized_name_limit; length++)
	{
		if (!text[length])
			break;
	}
	return length;
}

// Copies the localized default profile name or save type label, leaving an empty string for an unknown ID.
// @retail 0x217a80
void saved_game_get_localized_name(long string_handle, long language, word *buffer)
{
	const word *text = L"";
	switch (string_handle)
	{
	case _saved_game_label_default_profile:
		text = saved_game_storage_get_default_profile_name(language);
		break;
	case _saved_game_label_profile:
		text = saved_game_type_get_profile_name(language);
		break;
	case _saved_game_label_slayer:
		text = saved_game_type_get_slayer_name(language);
		break;
	case _saved_game_label_king_of_the_hill:
		text = saved_game_type_get_king_of_the_hill_name(language);
		break;
	case _saved_game_label_race:
		text = saved_game_type_get_race_name(language);
		break;
	case _saved_game_label_oddball:
		text = saved_game_type_get_oddball_name(language);
		break;
	case _saved_game_label_juggernaut:
		text = saved_game_type_get_juggernaut_name(language);
		break;
	case _saved_game_label_headhunter:
		text = saved_game_type_get_headhunter_name(language);
		break;
	case _saved_game_label_capture_the_flag:
		text = saved_game_type_get_capture_the_flag_name(language);
		break;
	case _saved_game_label_assault:
		text = saved_game_type_get_assault_name(language);
		break;
	case _saved_game_label_territories:
		text = saved_game_type_get_territories_name(language);
		break;
	case _saved_game_label_playlist:
		text = saved_game_type_get_playlist_name(language);
		break;
	}
	wcsncpy(buffer, text, k_localized_name_limit);
	buffer[k_localized_name_limit] = 0;
}
