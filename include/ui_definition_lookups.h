/* Screen subtitles and player level icons come from the interface globals. */

#ifndef UI_DEFINITION_LOOKUPS_H
#define UI_DEFINITION_LOOKUPS_H

#include "base_definitions.h"

/* Look up types 0 through 22 in the subtitle list. Type 0 uses handle zero. A loaded table writes
   up to 255 words and a terminator, or an empty string for a missing handle. Other types, missing
   globals or list, and an unloaded table leave the buffer alone. */
void __fastcall ui_definition_get_subtitle_text(long subtitle_type, word *buffer);

/* Return the index of the first range containing the player level, both ends inclusive, or NONE. */
long __fastcall ui_definition_find_range(long player_level);

#endif
