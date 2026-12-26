/* An actor can comment on a weapon trade with a player. */

#ifndef AI_WEAPON_TRADE_H
#define AI_WEAPON_TRADE_H

/* While AI is active, compare the weapons to choose a reply. new_weapon is NONE if the actor got nothing. */
void __stdcall ai_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon);

#endif
