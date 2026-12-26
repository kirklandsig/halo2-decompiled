/* The player's timed power-ups. The effect selects one of the two timers in s_player_datum. */

#ifndef PLAYER_POWERUP_TIME_H
#define PLAYER_POWERUP_TIME_H

/* Starts or extends the effect by ticks. Returns false and leaves the timer alone if the player
   tries to pick up camouflage while already camouflaged. */
bool __fastcall player_powerup_add_time(long player_index, short effect, short ticks);

/* Starts a timed power-up if it is not running, and makes it last at least the given number of ticks. */
void __fastcall player_powerup_ensure_time(long player_index, short effect, short ticks);

#endif
