/* After a load, the HUD clears each local player's four message slots. */

#ifndef HUD_MESSAGES_AFTER_LOAD_H
#define HUD_MESSAGES_AFTER_LOAD_H

#include "base_definitions.h"

/* Ignore the load flags. Leave prompts, event lines and the shared countdown in place. */
void __stdcall hud_messages_after_load(dword flags);

#endif
