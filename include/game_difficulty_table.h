/* The difficulty table of the game's global settings: factors that make the game easier or harder, such as
   the time an actor waits before it fires. */

#ifndef GAME_DIFFICULTY_TABLE_H
#define GAME_DIFFICULTY_TABLE_H

#include "base_definitions.h"

/* Returns the factor for a row, or 1 if there is no table. Clamps column to the range from
   Easy (0) through Normal (1) and Heroic (2) to Legendary (3). The row is unchecked. */
real __fastcall game_lookup_difficulty_modifier(short column, short row);

#endif
