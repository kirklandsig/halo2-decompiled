/* An actor can comment on a weapon trade with a player. */

#ifndef AI_WEAPON_TRADE_H
#define AI_WEAPON_TRADE_H

/* While AI is active, request a reply according to whether the actor received a stronger, weaker
   or equally strong weapon. Compare combat strength, counting NONE on either side as zero. */
void __stdcall ai_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon);

#endif
