// @flags /O2 /Gr
// Lets an actor comment on a weapon trade with a player while AI is active.

#include "base_definitions.h"
#include "globals.h"
#include "ai_weapon_trade.h"
#include "actor_lifecycle.h"

// Lets the actor comment on the trade. new_weapon is NONE when the actor has got nothing in return.
// @retail 0x1ca260
void __stdcall ai_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon)
{
	if (g_ai_shared_state->active)
		actor_on_weapon_trade(actor_index, old_weapon, player_index, new_weapon);
}
