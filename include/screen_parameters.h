/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#ifndef SCREEN_PARAMETERS_H
#define SCREEN_PARAMETERS_H

#include "base_definitions.h"

struct s_screen_parameters;

/* Set the opening flags, controller mask, destination and load procedure. If id is supplied,
   copy the request's saved focus out to it. Otherwise clear all three focus words to NONE. */
void __fastcall screen_parameters_initialize(
	s_screen_parameters *message, word type, dword *id, short user_flags, long channel, long window_slot,
	long load_proc);

#endif
