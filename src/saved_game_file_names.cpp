// @flags /O2 /Gr
/* Finds available save names on the hard disk and formats and parses display names for saved games.
   Save types determine the file size and the localized prefix used when available. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "languages.h"
#include "game_variant_validation.h"
#include "player_profile_storage.h"
#include "input_gamepads.h"
#include "saved_game_storage.h"
#include <string.h>
#include <xtl.h>
#include "saved_game_directory_scan.h"
#include "saved_game_file_names.h"
#include "string_format.h"
#include "unicode_strings.h"
#include "version_compatibility.h"
#include "localized_string_tables.h"
#include "saved_game_localized_names.h"

#define k_saved_game_hard_disk_letter 'u'

/* Finds a free name for a new save, from Halo0001 through Halo4096, and returns true if there is one.
   A name counts as free if opening a save under it fails, for whatever reason.
   Drive U is the hard disk's save drive. The search tries each name with the save type prefix
   if available and writes the first free name into the buffer without the prefix.
   Returns false with an empty buffer if the drive is absent or all the names are taken.
   If all the names are taken, it also sets last_error to _saved_game_error_too_many_files.
   The buffer must hold k_saved_game_full_name_capacity wide characters. */
// @retail 0x215f40
bool __stdcall saved_game_find_free_name(long type, byte *buffer)
{
	word *name = (word *)buffer;
	name[0] = 0;
	s_saved_game_drive drive = g_input_globals.saved_game_drive;
	if (TEST_FIELD_BIT(drive.is_hard_disk_mounted))
	{
		char root[k_drive_root_capacity] = "";
		char path[k_saved_game_path_capacity] = "";
		char letter = TEST_FIELD_BIT(g_input_globals.saved_game_drive.is_hard_disk_mounted) ? k_saved_game_hard_disk_letter : 0;
		string_format_bounded(root, sizeof(root), "%c:\\", letter);
		long index = 0;
		do
		{
			unicode_string_snprintf(name, k_saved_game_full_name_capacity, L"Halo%04d", index + 1);
			s_saved_game_name full_name;
			full_name.text[0] = 0;
			full_name.fill(type, name, g_saved_game_storage_globals.language);
			if (XCreateSaveGame(root, full_name.text, OPEN_EXISTING, k_saved_game_no_flags,
				path, sizeof(path)) != ERROR_SUCCESS)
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

// Returns true if the hard disk seems to have no save of this type and name.
// It tries to open a save under the full name, and any open error counts as a free name.
// A null or empty name, a missing cache or an unavailable drive returns false without an open attempt.
// @retail 0x216120
bool saved_game_name_is_available(word *display_name, long type)
{
	// Taking the address keeps the type in its stack slot.
	(void)&type;
	bool result = false;
	char drive;
	if (display_name && *display_name && g_saved_game_storage_cache &&
		memory_unit_get_drive_letter(k_saved_game_hard_disk, &drive))
	{
		char path[k_saved_game_path_capacity] = "";
		s_saved_game_name full_name;
		char root[k_drive_root_capacity];
		full_name.text[0] = 0;
		if (full_name.fill(type, display_name, g_saved_game_storage_globals.language))
		{
			if (XCreateSaveGame(saved_game_storage_get_root(k_saved_game_hard_disk, root, k_drive_root_capacity),
				full_name.text, OPEN_EXISTING, k_saved_game_no_flags, path, sizeof(path)) != ERROR_SUCCESS)
				result = true;
		}
	}
	return result;
}

// Returns the size in bytes of a profile, variant or playlist before its signature.
// The file task calls the size lookup out of line when truncating a save to match the original's code.
__declspec(noinline) long saved_game_type_size_bytes(long type);

// @retail 0x217480
long saved_game_type_size_bytes(long type)
{
	if (type != _saved_game_type_profile)
	{
		return type > k_saved_game_file_last_variant_type ? k_saved_playlist_size : sizeof(s_game_variant);
	}
	return sizeof(s_player_profile);
}

/* The text between the type prefix and the display name, and the path of hdmu.map. Startup tries to create the
   directory of that path (saved_game_storage_initialize). Nothing reads the path itself. */
word const *g_saved_game_name_separator = g_saved_game_type_separator_literal;
char const *g_saved_game_hdmu_map_path = g_saved_game_hdmu_path_literal;
char const *const *g_saved_game_hdmu_map_path_ref = &g_saved_game_hdmu_map_path;

/* The prefix of a save's name: the name of its type in one language. */
struct s_localized_text
{
	word text[k_localized_type_name_capacity];

	void fill(long string_handle, long language)
	{
		saved_game_get_localized_name(string_handle, language, text);
	}
};

// Writes the full save name and always returns true.
// Prepends the localized save type and a separator when the label is available.
// Checks for the label in the current language but writes the prefix in the requested language.
// @retail 0x216da0
bool saved_game_format_display_name(long type, wchar_t *full_name, wchar_t const *display_name, long language)
{
	// Keep the addressed arguments on the stack for the original compiler.
	(void)&display_name;
	(void)&language;
	s_localized_text prefix;
	full_name[0] = 0;
	prefix.text[0] = 0;
	if (language != NONE && g_saved_game_storage_globals.type_names_index != NONE)
	{
		long string_handle = saved_game_type_get_name_id(type);
		if (unicode_string_list_has_string(g_saved_game_storage_globals.type_names_index, string_handle))
		{
			prefix.fill(string_handle, language);
			wcsncpy(full_name, prefix.text, k_saved_game_full_name_capacity - 1);
			full_name[k_saved_game_full_name_capacity - 1] = 0;
			unicode_string_append(full_name, g_saved_game_name_separator, k_saved_game_full_name_capacity);
			full_name[k_saved_game_full_name_capacity - 1] = 0;
		}
	}
	unicode_string_append(full_name, display_name, k_saved_game_full_name_capacity);
	full_name[k_saved_game_full_name_capacity - 1] = 0;
	return true;
}

// Takes the display name out of a full save name. Removes a recognized save type prefix and records its language.
// Tries the storage language first. Without a match, copies from the start and leaves the language at NONE.
// @retail 0x216e50
void __stdcall saved_game_parse_display_name(word const *full_name, long type, char *language, word *display_name)
{
	// Keep the addressed arguments on the stack for the original compiler.
	(void)&full_name;
	(void)&type;
	(void)&language;
	(void)&display_name;
	*language = NONE;
	wcsncpy(display_name, full_name, k_saved_game_name_length);
	display_name[k_saved_game_name_length] = 0;
	long string_handle = saved_game_type_get_name_id(type);
	long first_language = g_saved_game_storage_globals.language;
	for (long i = 0; i < k_language_count; i++)
	{
		long current_language = (first_language + i) % k_language_count;
		s_localized_text prefix;
		prefix.text[0] = 0;
		prefix.fill(string_handle, current_language);
		unicode_string_append(prefix.text, g_saved_game_name_separator, k_localized_type_name_capacity);
		prefix.text[k_localized_type_name_capacity - 1] = 0;
		long length = unicode_string_length_bounded(prefix.text);
		if (!wcsncmp(full_name, prefix.text, length))
		{
			*language = (char)current_language;
			wcsncpy(display_name, full_name + length, k_saved_game_name_length);
			display_name[k_saved_game_name_length] = 0;
			break;
		}
	}
}
