/* Save types determine the file size and the localized prefix on each save name. The game checks for unused names
   before creating a save. */

#ifndef SAVED_GAME_FILE_NAMES_H
#define SAVED_GAME_FILE_NAMES_H

#include "base_definitions.h"
#include <stddef.h>

/* Flags passed to XCreateSaveGame when creating or opening a save. */
enum { k_saved_game_no_flags = 0 };

/* Tries Halo0001 through Halo4096 with the type prefix on the utility drive. Writes the first name that
   fails to open, without the prefix. Supply k_saved_game_full_name_capacity wide characters.
   Returns false with an empty buffer if the drive is absent or all names are taken. */
bool __stdcall saved_game_find_free_name(long type, byte *buffer);

/* Requires a nonempty name, the cache and a drive letter. Returns true on any failure to open the formatted name
   on the hard disk. */
bool __fastcall saved_game_name_is_available(word *display_name, long type);

/* Returns the profile, variant or playlist size in bytes before the signature. */
long __fastcall saved_game_type_size_bytes(long type);

/* Writes the display name with a type prefix and separator if the map has the label in the current language.
   The prefix uses the requested language. NONE skips it. Supply k_saved_game_full_name_capacity wide
   characters. Always returns true. */
bool __fastcall saved_game_format_display_name(
	long type, wchar_t *full_name, wchar_t const *display_name, long language);

/* Tries the current language first. Removes a recognized type prefix and records its language, or sets language
   to NONE. Copies up to 16 remaining characters and a terminator. */
void __stdcall saved_game_parse_display_name(word const *full_name, long type, char *language, word *display_name);

#endif
