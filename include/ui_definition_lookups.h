/* Lookups in the user interface globals tag: the text of a screen's subtitle, and the range of player
   levels that a level falls in. */

#ifndef UI_DEFINITION_LOOKUPS_H
#define UI_DEFINITION_LOOKUPS_H

#include "base_definitions.h"

/* Copies subtitle types 0 through 22 into a buffer of 256 UTF-16 code units. Other types, missing UI
   globals, a missing string list or an unloaded language table leave the buffer unchanged. */
void __fastcall ui_definition_get_subtitle_text(long subtitle_type, word *buffer);

/* Finds the first range that holds a player level, both ends included, or NONE. The index of the range
   picks the level's icon. The test compares the value with itself clamped into the range. */
long __fastcall ui_definition_find_range(long level);

#endif
