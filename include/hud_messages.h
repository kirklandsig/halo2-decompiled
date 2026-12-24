/* HUD_MESSAGES.H: the one-time hud messages a script shows by index
   (src/hud_messages.cpp) */

#ifndef HUD_MESSAGES_H
#define HUD_MESSAGES_H

#include "globals.h"

/* whether each message has been shown (hs_game_evaluators.cpp) */
/* Entry 8 stops player shields from recharging by themselves: hits of one damage type refill them.
   Entry 10 triples the impulse that damage gives to objects in the campaign. */
extern bool g_campaign_modifiers_active[16];

/* whether the message has been shown; outside game state 1 none has */
inline bool function_2ac270_get(long index)
{
	if (index >= 0 && index < 15 && g_current_game_options->state == 1)
		return g_campaign_modifiers_active[index];
	return false;
}

#endif
