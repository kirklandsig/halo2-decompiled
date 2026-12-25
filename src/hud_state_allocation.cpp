// @flags /O1 /Gr
/* Reserves game state memory for the local players' HUD messages and prompts
   and the countdown they share. hud_reset_for_map clears this block. */

#include "base_definitions.h"
#include "game_state_memory.h"
#include "hud_state_allocation.h"
#include "hud_message_display.h"

// The size matches s_hud_state in hud_message_display.cpp.
// @retail 0x24c819
void hud_state_allocate(void)
{
	g_hud_state = static_cast<s_hud_state *>(game_state_reserve_block("unknown", "unknown", 0x13a8));
}
