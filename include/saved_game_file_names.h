/* Save types determine the file size and the localized prefix shown before each save name. */

#ifndef SAVED_GAME_FILE_NAMES_H
#define SAVED_GAME_FILE_NAMES_H

#include "base_definitions.h"
#include <stddef.h>

/* Tries Halo0001 through Halo4096 on the utility drive and returns the first name that fails to open. */
bool __stdcall saved_game_find_free_name(long type, byte *buffer);

/* Treats any failure to open the formatted save name on the hard disk as evidence that it is free. */
bool __fastcall saved_game_name_is_available(word *display_name, long type);

long __fastcall saved_game_type_size_bytes(long type);

/* Prepends the localized type and a separator to the save name when the type text is available. */
bool __fastcall saved_game_format_display_name(
	long type, wchar_t *name, wchar_t const *display_name, long language);

/* Identifies the language of a save type prefix and copies up to 16 characters of the remaining name. If
   no prefix matches, the language stays at -1 and the copy starts at the first character. */
void __stdcall saved_game_parse_display_name(word const *display_name, long type, char *language, word *name);

#endif
