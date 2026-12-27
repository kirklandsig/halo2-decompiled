/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#ifndef SCREEN_PARAMETERS_H
#define SCREEN_PARAMETERS_H

#include "base_definitions.h"

struct s_screen_parameters;

/* Fills in the request for a new screen. The caller must first clear request->unused0c.
   type holds the opening flags (e_screen_open_flags) and user_flags has one bit per controller.
   window_slot selects a controller's window or k_window_channel_shared_window. See screen_widgets.h.
   If saved_focus_out is supplied, its three dwords, an s_screen_focus, receive the request's saved focus.
   Otherwise the request's saved focus is cleared to NONE. */
void __fastcall screen_parameters_initialize(
	s_screen_parameters *request, word type, dword *saved_focus_out, short user_flags, long channel, long window_slot,
	long load_proc);

#endif
