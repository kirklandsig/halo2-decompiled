/* Scripts and gameplay code share the flags set by one-time campaign messages. */

#ifndef HUD_MESSAGES_H
#define HUD_MESSAGES_H

#include "globals.h"

/* The first request enables the modifier even if there is no text to display. */
extern bool g_campaign_modifiers_active[16];

/* Only indices 0 through 14 can be active. Outside the campaign the query always returns false. */
inline bool function_2ac270_get(long index)
{
	if (index >= 0 && index < 15 && g_current_game_options->state == 1)
		return g_campaign_modifiers_active[index];
	return false;
}

#endif
