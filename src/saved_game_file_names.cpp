// @flags /O2 /Gr
/* Save types determine the file size and the localized prefix shown before each save name. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "game_variant_validation.h"
#include "player_profile_storage.h"
#include "input_gamepads.h"
#include "saved_game_storage.h"
#include <string.h>
#include <xtl.h>
#include "saved_game_directory_scan.h"
#include "saved_game_file_names.h"
#include "string_format_and_virtual_memory.h"
#include "unicode_strings.h"
#include "version_compatibility.h"
#include "localized_string_tables.h"
#include "saved_game_localized_names.h"

/* Tries Halo0001 through Halo4096 on the utility drive and returns the first name that fails to open. */
// @retail 0x215f40
bool __stdcall saved_game_find_free_name(long type, byte *buffer)
{
	word *name = (word *)buffer;
	name[0] = 0;
	s_saved_game_drive drive = g_input_globals.saved_game_drive;
	if (TEST_FIELD_BIT(drive.utility_drive))
	{
		char root[k_drive_root_capacity] = "";
		char path[k_saved_game_path_capacity] = "";
		char letter = TEST_FIELD_BIT(g_input_globals.saved_game_drive.utility_drive) ? 'u' : 0;
		string_format_bounded(root, sizeof(root), "%c:\\", letter);
		long index = 0;
		do
		{
			unicode_string_snprintf(name, k_saved_game_full_name_capacity, L"Halo%04d", index + 1);
			s_saved_game_name full_name;
			full_name.text[0] = 0;
			full_name.fill(type, name, g_saved_game_storage_globals.language);
			if (XCreateSaveGame(root, full_name.text, OPEN_EXISTING, 0, path, sizeof(path)) != 0)
				break;
			index++;
		}
		while (index < k_saved_game_location_count);
		if (index == k_saved_game_location_count)
		{
			g_saved_game_storage_globals.last_error = _saved_game_error_too_many_files;
			name[0] = 0;
		}
	}
	return name[0] != 0;
}

// Treats any failure to open the formatted save name on the hard disk as evidence that it is free.
// @retail 0x216120
bool saved_game_name_is_available(word *string, long type)
{
	(void)&type;
	bool result = false;
	char drive;
	if (string && *string && g_saved_game_storage_cache && memory_unit_get_drive_letter(0, &drive))
	{
		char path[k_saved_game_path_capacity] = "";
		s_saved_game_name name;
		char root[k_drive_root_capacity];
		name.text[0] = 0;
		if (name.fill(type, string, g_saved_game_storage_globals.language))
		{
			if (XCreateSaveGame(saved_game_storage_get_root(0, root, k_drive_root_capacity), name.text, OPEN_EXISTING, 0, path, sizeof(path)) != 0)
				result = true;
		}
	}
	return result;
}

__declspec(noinline) long saved_game_type_size_bytes(long type);

// The size of the data in a save file. Types that are neither a profile nor a variant count as a playlist.
// @retail 0x217480
long saved_game_type_size_bytes(long type)
{
	if (type != _saved_game_type_profile)
	{
		return type > k_saved_game_file_last_variant_type ? k_saved_playlist_size : sizeof(s_game_variant);
	}
	return sizeof(s_player_profile);
}

word const *g_saved_game_name_separator = g_saved_game_type_separator_literal;
char const *g_saved_game_hdmu_map_path = g_saved_game_hdmu_path_literal;
char const *const *g_saved_game_hdmu_map_path_ref = &g_saved_game_hdmu_map_path;

enum { k_localized_type_name_capacity = 256 };

/* The name of a type of save, or of the default profile, in a language */
struct s_localized_text
{
	word text[k_localized_type_name_capacity];

	void fill(long string_handle, long language)
	{
		saved_game_get_localized_name(string_handle, language, text);
	}
};

// Prepends the localized type and a separator to the save name when the type text is available.
// @retail 0x216da0
bool saved_game_format_display_name(long type, wchar_t *name, wchar_t const *display_name, long language)
{
	(void)&display_name;
	(void)&language;
	s_localized_text text;
	name[0] = 0;
	text.text[0] = 0;
	if (language != NONE && g_saved_game_storage_globals.type_names_index != NONE)
	{
		long string_handle = saved_game_type_get_name_id(type);
		if (unicode_string_list_has_string(g_saved_game_storage_globals.type_names_index, string_handle))
		{
			text.fill(string_handle, language);
			wcsncpy(name, text.text, k_saved_game_full_name_capacity - 1);
			name[k_saved_game_full_name_capacity - 1] = 0;
			unicode_string_append(name, g_saved_game_name_separator, k_saved_game_full_name_capacity);
			name[k_saved_game_full_name_capacity - 1] = 0;
		}
	}
	unicode_string_append(name, display_name, k_saved_game_full_name_capacity);
	name[k_saved_game_full_name_capacity - 1] = 0;
	return true;
}

// Identifies the language of a save type prefix and copies the remaining name.
// If no prefix matches, the language stays at -1 and the copy starts at the first character.
// @retail 0x216e50
void __stdcall saved_game_parse_display_name(word const *display_name, long type, char *language, word *name)
{
	(void)&display_name;
	(void)&type;
	(void)&language;
	(void)&name;
	*language = NONE;
	wcsncpy(name, display_name, k_saved_game_name_length);
	name[k_saved_game_name_length] = 0;
	long string_handle = saved_game_type_get_name_id(type);
	long first_language = g_saved_game_storage_globals.language;
	for (long i = 0; i < k_saved_game_name_language_count; i++)
	{
		long current_language = (first_language + i) % k_saved_game_name_language_count;
		s_localized_text prefix;
		prefix.text[0] = 0;
		prefix.fill(string_handle, current_language);
		unicode_string_append(prefix.text, g_saved_game_name_separator, k_localized_type_name_capacity);
		prefix.text[k_localized_type_name_capacity - 1] = 0;
		long length = unicode_string_length_bounded(prefix.text);
		if (!wcsncmp(display_name, prefix.text, length))
		{
			*language = (char)current_language;
			wcsncpy(name, display_name + length, k_saved_game_name_length);
			name[k_saved_game_name_length] = 0;
			break;
		}
	}
}
