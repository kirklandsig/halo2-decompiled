/* The text for a place in the standings of a multiplayer game, as the results after a game show it. */

#ifndef GAME_ENGINE_STANDING_TEXT_H
#define GAME_ENGINE_STANDING_TEXT_H

#include "base_definitions.h"

/* Gets the localized text for a place: index 0 is the first place and 15 the sixteenth. For any other
   index it looks up the string handle 0. Without the tag or its string list, the buffer stays as it is. */
void __fastcall game_engine_get_standing_text(long index, word *buffer);

#endif
