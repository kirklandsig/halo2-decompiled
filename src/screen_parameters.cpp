// @flags /O1 /Oi /Ob1 /Gr
/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "screen_parameters.h"

/* If the caller supplies an ID buffer, copy the existing screen ID out to it. Otherwise set every part
   of the screen ID to NONE. */
// @retail 0x149f49
void screen_parameters_initialize(s_screen_parameters *message, word type, dword *id, short user_flags,
	long channel, long window_slot, long load_proc)
{
	// Keep the separate pointer used for the stores by the original compiler.
	s_screen_parameters *parameters = (s_screen_parameters *)message;

	parameters->type = type;
	parameters->user_flags = user_flags;
	parameters->channel = channel;
	parameters->window_slot = window_slot;

	if (id)
	{
		memcpy(id, parameters->id, sizeof(parameters->id));
	}
	else
	{
		memset(parameters->id, 0xff, sizeof(parameters->id));
	}

	parameters->load = (screen_load_proc)load_proc;
}
