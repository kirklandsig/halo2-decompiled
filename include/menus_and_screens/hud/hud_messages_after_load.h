/* After the game state loads, the HUD hides each local player's queued messages. */

#ifndef HUD_MESSAGES_AFTER_LOAD_H
#define HUD_MESSAGES_AFTER_LOAD_H

#include "base_definitions.h"

/* Mark all four slots per player inactive. Ignore the load flags.
   Prompts, event lines and the shared countdown stay in place. */
void __stdcall hud_messages_after_load(dword flags);

#endif
