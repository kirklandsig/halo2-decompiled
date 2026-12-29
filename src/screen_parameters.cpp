// @flags /O1 /Oi /Ob1 /Gr
/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "screen_parameters.h"

/* Sets the opening flags, controllers, channel, window slot and load procedure for a screen.
   Copies the request's saved focus out if the caller supplies a buffer for it. Otherwise clears it to NONE. */
// @retail 0x149f49
void screen_parameters_initialize(s_screen_parameters *request, word open_flags, s_screen_focus *saved_focus_out,
	short user_flags, long channel, long window_slot, long load_proc)
{
	// The screen parameters are written through a separate pointer to match the original's code.
	s_screen_parameters *parameters = (s_screen_parameters *)request;

	parameters->open_flags = open_flags;
	parameters->user_flags = user_flags;
	parameters->channel = channel;
	parameters->window_slot = window_slot;

	if (saved_focus_out)
	{
		memcpy(saved_focus_out, &parameters->saved_focus, sizeof(parameters->saved_focus));
	}
	else
	{
		memset(&parameters->saved_focus, 0xff, sizeof(parameters->saved_focus));
	}

	parameters->load = (screen_load_proc)load_proc;
}
