/* An actor can comment on a weapon trade with a player. */

#ifndef AI_WEAPON_TRADE_H
#define AI_WEAPON_TRADE_H

/* Request the actor's reply to a trade for a stronger, weaker or equally strong weapon.
   old_weapon is the weapon the actor gives the player. new_weapon is the weapon the actor receives
   in return, or NONE if it receives nothing.
   Do nothing while AI is inactive. Compare combat strength, counting NONE on either side as zero. */
void __stdcall ai_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon);

#endif
