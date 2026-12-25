/* Saved games use localized labels for file types and the built-in player profile. */

#ifndef SAVED_GAME_LOCALIZED_NAMES_H
#define SAVED_GAME_LOCALIZED_NAMES_H

#include "base_definitions.h"

dword __fastcall unicode_string_length_bounded(word const *text);

/* Copies the localized default profile name or save type label, leaving an empty string for an unknown ID. */
void __fastcall saved_game_get_localized_name(long string_handle_2, long language, word *buffer);

#endif
