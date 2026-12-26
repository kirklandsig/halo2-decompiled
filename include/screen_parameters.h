/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#ifndef SCREEN_PARAMETERS_H
#define SCREEN_PARAMETERS_H

#include "base_definitions.h"

struct s_screen_parameters;

/* type holds the opening flags and user_flags has one bit per controller. window_slot selects
   a controller's window or k_window_channel_shared_window. See screen_widgets.h.
   If id is supplied, copy the request's saved focus out to its three dwords.
   Otherwise clear the request's saved focus to NONE. */
void __fastcall screen_parameters_initialize(
	s_screen_parameters *message, word type, dword *id, short user_flags, long channel, long window_slot,
	long load_proc);

#endif
