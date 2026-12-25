/* Screen parameters tell the menu system which controllers share a screen, where to open it and how to
   load it. */

#ifndef SCREEN_PARAMETERS_H
#define SCREEN_PARAMETERS_H

#include "base_definitions.h"

struct s_screen_parameters;

/* If the caller supplies an ID buffer, copy the existing screen ID out to it. Otherwise set every part of
   the screen ID to NONE. */
void __fastcall screen_parameters_initialize(
	s_screen_parameters *message, word type, dword *id, short user_flags, long channel, long window_slot,
	long load_proc);

#endif
