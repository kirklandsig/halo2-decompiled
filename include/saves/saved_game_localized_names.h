/* Looks up localized labels for save types and the built-in player profile.
   Also measures the length of a Unicode string up to a fixed limit. */

#ifndef SAVED_GAME_LOCALIZED_NAMES_H
#define SAVED_GAME_LOCALIZED_NAMES_H

#include "base_definitions.h"

enum
{
	k_localized_type_name_capacity = 256,
	k_localized_name_limit = k_localized_type_name_capacity - 1
};

/* Counts wide characters before the first zero, stopping at 255. */
dword __fastcall unicode_string_length_bounded(word const *text);

/* Writes the default profile name or save type label in the requested language, or an empty string for an
   unknown ID. Use a _saved_game_label_ string handle from string_handles.h. The buffer holds
   k_localized_type_name_capacity wide characters. */
void __fastcall saved_game_get_localized_name(long string_handle, long language, word *buffer);

#endif
