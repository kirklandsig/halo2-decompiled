/* The main loop and the caches use the HUD string list to tell local players
   about loading, saving and changes of structure BSP. */

#ifndef MAIN_MESSAGES_H
#define MAIN_MESSAGES_H

#include "base_definitions.h"
#include "globals.h"

void localized_text_copy(long tag_index, long string_handle, word *buffer);
void hud_message_queue_text(long player_index, word const *text);
void __fastcall hud_messages_clear_all(void);

/* Both helpers are inlined at every call to match the original's code.
   The result is the first occupied slot from 0 to 3, or NONE if all four are empty. */
static __forceinline long local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* The HUD queue ignores empty text and skips messages addressed to NONE. */
static __forceinline void main_print_message(long local_player_index, long string_handle)
{
	word text[0x100];

	text[0] = 0;
	if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
		localized_text_copy(g_hud_tag_settings->string_list, string_handle, text);
	hud_message_queue_text(local_player_index, text);
}

#endif
