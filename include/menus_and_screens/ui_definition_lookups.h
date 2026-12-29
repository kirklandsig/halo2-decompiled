/* Screen subtitles and player level icons come from the interface globals. */

#ifndef UI_DEFINITION_LOOKUPS_H
#define UI_DEFINITION_LOOKUPS_H

#include "base_definitions.h"

/* Copy the screen's subtitle into a buffer of 256 words. Types 0 through 22 select string handles
   in the subtitle list. Type 0 uses handle zero. A loaded table copies up to 255 words of text
   and terminates the string. A missing handle gives an empty string. Other types, missing globals
   or list, and an unloaded table leave the buffer alone. */
void __fastcall ui_definition_get_subtitle_text(long subtitle_type, word *buffer);

/* Return the index of the first range containing the player level, both ends inclusive, or NONE. */
long __fastcall ui_definition_find_range(long player_level);

#endif
