/* Tells the ai that an actor and a player have traded weapons. */

#ifndef AI_WEAPON_TRADE_H
#define AI_WEAPON_TRADE_H

/* Lets the actor comment on the trade. new_weapon is NONE when the actor has got nothing in return. */
void __stdcall ai_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon);

#endif
