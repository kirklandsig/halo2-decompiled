/* The text for a place in the standings of a multiplayer game, as the results after a game show it. */

#ifndef GAME_ENGINE_STANDING_TEXT_H
#define GAME_ENGINE_STANDING_TEXT_H

#include "base_definitions.h"

/* Writes the localized place into a buffer of 256 wide characters. Index 0 is first and 15 is sixteenth.
   Other indices use string handle 0. A missing string gives empty text. Without the multiplayer globals
   tag, its string list or a loaded language table, the buffer stays as it is. */
void __fastcall game_engine_get_standing_text(long index, word *buffer);

#endif
