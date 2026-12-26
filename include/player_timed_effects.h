/* Counting down power-ups and fading out active camouflage. */

#ifndef PLAYER_TIMED_EFFECTS_H
#define PLAYER_TIMED_EFFECTS_H

/* Call once per tick while the player has a unit. Subtracts one tick from each positive timer
   and starts the unit's fade on the tick camouflage expires. */
void __fastcall player_update_timed_effects(long player_index);

#endif
