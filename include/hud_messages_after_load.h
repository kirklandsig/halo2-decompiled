/* After the game state loads, the HUD clears each local player's four message slots. */

#ifndef HUD_MESSAGES_AFTER_LOAD_H
#define HUD_MESSAGES_AFTER_LOAD_H

#include "base_definitions.h"

/* Clear each local player's four message slots. Ignore the load flags.
   Prompts, event lines and the shared countdown stay in place. */
void __stdcall hud_messages_after_load(dword flags);

#endif
