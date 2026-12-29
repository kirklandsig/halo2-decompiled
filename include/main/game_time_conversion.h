/* Conversions between seconds and the ticks of the game and of scripts. */

#ifndef GAME_TIME_CONVERSION_H
#define GAME_TIME_CONVERSION_H

#include "base_definitions.h"

enum { k_seconds_per_minute = 60 };

/* Script durations use a fixed clock even if the simulation tick rate changes. */
#define k_script_ticks_per_second 30.0f
#define k_seconds_per_script_tick (1.0f / k_script_ticks_per_second)

/* Converts seconds to whole ticks at the current game tick rate.
   The floating-point unit's current rounding mode determines how fractional ticks round. */
long __fastcall game_time_seconds_to_ticks(real seconds);

#endif
