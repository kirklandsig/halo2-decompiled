/* The conversion of a time in seconds to ticks of the game. */

#ifndef GAME_TIME_CONVERSION_H
#define GAME_TIME_CONVERSION_H

#include "base_definitions.h"

enum { k_seconds_per_minute = 60 };

/* Returns the nearest whole number of ticks for a time in seconds, at the tick rate of the game. */
long __fastcall game_time_seconds_to_ticks(real seconds);

#endif
