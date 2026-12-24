// @flags /O1 /Gr
/* HUD_STATE_ALLOCATION.CPP: a caller optimized for size (/O1), which calls
game_state_reserve_block rather than inlining it. */

#include "base_definitions.h"
#include "game_state_memory.h"

/* the hud state pointer at g_hud_state (src/hud_message_display.cpp) is where retail keeps this allocation */
struct s_hud_state;
extern s_hud_state *g_hud_state;

// Allocates the shared HUD state for all local players from game state memory.
// @retail 0x24c819
void hud_state_allocate(void)
{
	g_hud_state = static_cast<s_hud_state *>(game_state_reserve_block("unknown", "unknown", 0x13a8));
}
