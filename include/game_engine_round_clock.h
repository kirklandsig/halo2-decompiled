/* The time that a round has left, overtime included, and a time as text. */

#ifndef GAME_ENGINE_ROUND_CLOCK_H
#define GAME_ENGINE_ROUND_CLOCK_H

#include "base_definitions.h"

/* Writes a time as minutes and seconds, with a space in place of 0 minutes. */
void __fastcall game_engine_format_time(long seconds, word *text);

/* Returns the ticks left including overtime. With announce_changes set, updates overtime and
   announces the first adjustment until an unadjusted reading resets the announcement. */
long __fastcall game_engine_round_ticks_remaining(bool announce_changes);

#endif
