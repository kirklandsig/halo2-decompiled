/* The time that a round has left, overtime included, and a time as text. */

#ifndef GAME_ENGINE_ROUND_CLOCK_H
#define GAME_ENGINE_ROUND_CLOCK_H

#include "base_definitions.h"

/* Writes a time as minutes and seconds into a buffer of 256 wide characters, with a space in place of 0 minutes.
   The last slot in the buffer is always cleared. */
void __fastcall game_engine_format_time(long seconds, word *text);

/* Returns the ticks left in the round, overtime included. The game mode can change this number for overtime.
   With announce_changes set, the mode also updates its overtime. The first call in which the mode changes the
   number is announced, except on distributed clients. A later call with announce_changes set, in which the mode
   leaves the number as it is, allows the next announcement. */
long __fastcall game_engine_round_ticks_remaining(bool announce_changes);

#endif
