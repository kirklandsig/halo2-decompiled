/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#ifndef SCREEN_PARAMETERS_H
#define SCREEN_PARAMETERS_H

#include "base_definitions.h"

struct s_screen_focus;
struct s_screen_parameters;

/* Fills in the request for a new screen (s_screen_parameters in screen_widgets.h). The caller must first clear
   request->unused0c.
   open_flags holds e_screen_open_flags or the special k_screen_reload_type while a screen is unloaded.
   user_flags has one bit per controller. channel is an e_window_channel. window_slot selects a controller's
   window or k_window_channel_shared_window. load_proc is a screen_load_proc passed as a long, or 0 if the
   caller sets request->load afterwards.
   If saved_focus_out is supplied, it receives the request's saved focus. Otherwise the request's saved focus
   is cleared to NONE. */
void __fastcall screen_parameters_initialize(
	s_screen_parameters *request, word open_flags, s_screen_focus *saved_focus_out, short user_flags, long channel,
	long window_slot, long load_proc);

#endif
