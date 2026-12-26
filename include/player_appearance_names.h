/* String IDs for the colors and emblem choices shown on the player profile screens. */

#ifndef PLAYER_APPEARANCE_NAMES_H
#define PLAYER_APPEARANCE_NAMES_H

#include "base_definitions.h"

/* Player colors run from 0 to 17, with NONE for no color. */
struct s_player_color
{
	char index;
};

/* Colors run from 0 to 17. Returns NONE for an unset or out-of-range color. */
long __fastcall player_color_get_string_id(s_player_color color);

/* The first 18 entries use the player color names. All three emblem lookups return NONE
   for indices of 64 or more. */
long __fastcall player_emblem_list_get_string_id(byte index);

/* Foreground indices run from 0 to 63. */
long __fastcall player_emblem_foreground_get_string_id(byte index);

/* There are only 32 backgrounds, but the index is checked against 64, so 32 to 63 read past the table. */
long __fastcall player_emblem_background_get_string_id(byte index);

#endif
