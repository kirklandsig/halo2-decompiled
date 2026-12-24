// @flags /O1 /Gr
#include "base_definitions.h"
#include "game_state_module_callbacks.h"

// Discards queued messages for all local players after a game state load.
// @retail 0x24c829
void __stdcall hud_messages_after_load(dword flags)
{
	hud_messages_clear_all();
}
