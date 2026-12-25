/* Scripts and gameplay code share the flags set by one-time campaign messages. */

#ifndef HUD_MESSAGES_H
#define HUD_MESSAGES_H

#include "globals.h"

/* Modifiers with a message. The rest of the array is unused. */
enum { k_campaign_modifier_message_count = 15 };

/* The first request enables the modifier even if there is no text to display. */
extern bool g_campaign_modifiers_active[16];

/* Outside the campaign the query always returns false. */
inline bool campaign_modifier_is_active(long modifier_index)
{
	if (modifier_index >= 0 && modifier_index < k_campaign_modifier_message_count && g_current_game->game_type == 1)
		return g_campaign_modifiers_active[modifier_index];
	return false;
}

/* Turns on a campaign modifier. The first request clears all local queues, sends the message to the first
   active local player and lets the screen fade in from white. */
void __fastcall hud_message_show_once(long message_index);

#endif
