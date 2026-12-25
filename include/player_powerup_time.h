/* The time that a player's two timed power-ups have left, in ticks. */

#ifndef PLAYER_POWERUP_TIME_H
#define PLAYER_POWERUP_TIME_H

/* Returns false without adding time if effect 0 is requested while unit flag bit 3 indicates camouflage. */
bool __fastcall player_powerup_add_time(long player_index, short effect, short ticks);

/* Starts a timed power-up if it is not running, and makes it last at least the given number of ticks. */
void __fastcall player_powerup_ensure_time(long player_index, short effect, short ticks);

#endif
