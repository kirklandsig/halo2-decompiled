/* The main loop and the geometry cache use the HUD string list to tell local players
   about saving, switches between sections of a map (structure BSPs) and recovery from a failed geometry load.
   The file also finds the first local player. The first player camera and the player control use that too. */

#ifndef MAIN_MESSAGES_H
#define MAIN_MESSAGES_H

#include "base_definitions.h"
#include "globals.h"
#include "localized_string_tables.h"
#include "hud_message_display.h"

/* String handles (string_handles.h) of the messages that the main loop and the geometry cache show.
   The HUD's string list supplies the text. In the campaign, the game requests _hud_string_bsp_switch_or_cache_recovery
   when a BSP switch ends, when a request for the current BSP cancels a pending switch, and when the geometry
   cache starts to recover from a failed load. */
enum
{
	_hud_string_checkpoint_saving = 0x120006a0,
	_hud_string_checkpoint_saved = 0x100006a1,
	_hud_string_bsp_switch_started = 0x110006a2,
	_hud_string_bsp_switch_or_cache_recovery = 0xf0006a3,
	_hud_string_profile_saving = 0x100006a4,
	_hud_string_profile_saved = 0xe0006a5
};

/* Returns the first occupied local player slot from 0 to 3, or NONE if all four are empty.
   Both helpers here are inlined at every call to match the original's code. */
static __forceinline long local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < k_local_player_limit; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* Looks up a message in the HUD's string list and queues it on one local player's HUD.
   The queue ignores empty text and skips messages addressed to NONE. */
static __forceinline void main_print_message(long local_player_index, long string_handle)
{
	word text[k_localized_text_capacity];

	text[0] = 0;
	if (g_hud_tag_settings && g_hud_tag_settings->string_list != NONE)
		localized_text_copy(g_hud_tag_settings->string_list, string_handle, text);
	hud_message_queue_text(local_player_index, text);
}

#endif
