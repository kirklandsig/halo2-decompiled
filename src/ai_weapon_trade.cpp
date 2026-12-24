#include "base_definitions.h"
#include "globals.h"
// @flags /O2 /Gr

void __fastcall actor_on_weapon_trade(long arg_0, long arg_1, long arg_2, long arg_3);

// Notifies the actor of a weapon trade with a player if AI is active.
// @retail 0x1ca260
void __stdcall ai_on_weapon_trade(long arg_0, long arg_1, long arg_2, long arg_3)
{
 if (g_ai_shared_state->active)
  actor_on_weapon_trade(arg_0, arg_1, arg_2, arg_3);
}
