/* String IDs for the colors and emblem choices shown on the player profile screens. */

#ifndef PLAYER_APPEARANCE_NAMES_H
#define PLAYER_APPEARANCE_NAMES_H

#include "base_definitions.h"

/* Player colors run from 0 to 17, with NONE for no color. */
struct s_player_color
{
	char index;
};

/* Returns the string ID of a player color's name, or NONE for an unset or out-of-range color. */
long __fastcall player_color_get_string_id(s_player_color color);

/* Returns the string ID for a row of the list where a player picks an emblem foreground or background.
   The appearance settings screen uses the two functions below instead. The first 18 entries share the numbered
   string IDs of player_color_get_string_id. All three emblem lookups return NONE for indices of 64 or more. */
long __fastcall player_emblem_list_get_string_id(byte index);

/* Returns the string ID of an emblem foreground for the appearance settings screen.
   Foreground indices run from 0 to 63. */
long __fastcall player_emblem_foreground_get_string_id(byte index);

/* Returns the string ID of an emblem background for the appearance settings screen. There are only
   32 backgrounds, but the index is checked against 64, so 32 to 63 read past the table. */
long __fastcall player_emblem_background_get_string_id(byte index);

#endif
