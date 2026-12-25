/* The difficulty table of the game's global settings: factors that make the game easier or harder, such as
   the time an actor waits before it fires. */

#ifndef GAME_DIFFICULTY_TABLE_H
#define GAME_DIFFICULTY_TABLE_H

#include "base_definitions.h"

/* Returns the factor of a row for a difficulty (column, limited to 0 to 3), or 1 if there is no table. The
   row is not checked. */
real __fastcall game_lookup_difficulty_modifier(short column, short row);

#endif
