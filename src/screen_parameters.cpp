// @flags /O1 /Oi /Ob1 /Gr
/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "screen_parameters.h"

/* Sets the opening flags, controllers, channel, window slot and load procedure for a screen.
   Copies the saved focus out of the id array if the caller supplies a buffer. Otherwise clears it to NONE. */
// @retail 0x149f49
void screen_parameters_initialize(s_screen_parameters *request, word open_flags, dword *saved_focus_out, short user_flags,
	long channel, long window_slot, long load_proc)
{
	// The screen parameters are written through a separate pointer to match the original's code.
	s_screen_parameters *parameters = (s_screen_parameters *)request;

	parameters->open_flags = open_flags;
	parameters->user_flags = user_flags;
	parameters->channel = channel;
	parameters->window_slot = window_slot;

	if (saved_focus_out)
	{
		memcpy(saved_focus_out, parameters->id, sizeof(parameters->id));
	}
	else
	{
		memset(parameters->id, 0xff, sizeof(parameters->id));
	}

	parameters->load = (screen_load_proc)load_proc;
}
