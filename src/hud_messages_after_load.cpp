// @flags /O1 /Gr
// After a load, the HUD clears each local player's four message slots.
// The callback leaves action prompts and the shared countdown alone.

#include "base_definitions.h"
#include "game_state_module_callbacks.h"
#include "hud_messages_after_load.h"
#include "hud_message_display.h"

// @retail 0x24c829
void __stdcall hud_messages_after_load(dword flags)
{
	hud_messages_clear_all();
}
