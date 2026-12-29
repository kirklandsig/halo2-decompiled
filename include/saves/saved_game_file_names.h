/* Finds free display names, adds or removes the localized type prefix and gives file sizes.
   For names on disk see saved_game_type_get_storage_name in saved_game_storage.cpp. */

#ifndef SAVED_GAME_FILE_NAMES_H
#define SAVED_GAME_FILE_NAMES_H

#include "base_definitions.h"
#include <stddef.h>

/* The flags passed to XCreateSaveGame when creating or opening a save. */
enum { k_saved_game_no_flags = 0 };

/* Finds a free name for a new save on the hard disk and returns true if there is one.
   A name counts as free if opening a save under it fails, for whatever reason.
   Tries Halo0001 through Halo4096, each with the type prefix if the map has one.
   Writes the first free name without the prefix. buffer holds k_saved_game_full_name_capacity
   wide characters. Returns false with an empty buffer if the drive is absent or all names are taken.
   If all names are taken, it also sets last_error to _saved_game_error_too_many_files. */
bool __stdcall saved_game_find_free_name(long type, byte *buffer);

/* Returns true if the hard disk seems to have no save of this type and name. Any failure to open the save counts
   as a free name. Returns false for a null or empty name and without the cache or the drive. */
bool __fastcall saved_game_name_is_available(word *display_name, long type);

/* Returns the profile, variant or playlist size in bytes before the signature. */
long __fastcall saved_game_type_size_bytes(long type);

/* Writes the full save name and always returns true. Adds a type prefix and separator if the map
   has the label in the current language. The prefix uses the requested language. NONE skips it.
   Supply k_saved_game_full_name_capacity wide characters. */
bool __fastcall saved_game_format_display_name(
	long type, wchar_t *full_name, wchar_t const *display_name, long language);

/* Removes the prefix of the given type and records its language. Tries the language used for new saves
   (g_saved_game_storage_globals.language) first, then the other languages. Without a match, sets language
   to NONE and copies from the start. Copies up to k_saved_game_name_length characters and a terminator. */
void __stdcall saved_game_parse_display_name(word const *full_name, long type, char *language, word *display_name);

#endif
