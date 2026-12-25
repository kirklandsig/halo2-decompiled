/* The names, as string ids, of the choices for a player's appearance that the profile screens list: the
   player colors, the emblems, and the emblem foregrounds and backgrounds. */

#ifndef PLAYER_APPEARANCE_NAMES_H
#define PLAYER_APPEARANCE_NAMES_H

#include "base_definitions.h"

struct s_player_color;

long __fastcall player_color_get_string_id(s_player_color color);

/* The first 18 of the 64 entries have the names of the player colors. */
long __fastcall player_emblem_list_get_string_id(byte index);

long __fastcall player_emblem_foreground_get_string_id(byte index);

/* There are only 32 backgrounds, but the index is checked against 64 as in the original, so 32 to 63 read
   past the table. */
long __fastcall player_emblem_background_get_string_id(byte index);

#endif
