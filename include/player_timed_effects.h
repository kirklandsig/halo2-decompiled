/* Counting down power-ups and fading out active camouflage. */

#ifndef PLAYER_TIMED_EFFECTS_H
#define PLAYER_TIMED_EFFECTS_H

/* Subtracts one tick from each positive power-up timer and starts the unit's fade on the tick
   camouflage expires. Call once per tick while the player has a unit. */
void __fastcall player_update_timed_effects(long player_index);

#endif
