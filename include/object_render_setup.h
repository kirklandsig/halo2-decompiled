/* Decides how an object is drawn in the current view: its detail level, and the overlay effects for
   shields, camouflage and object functions. */

#ifndef OBJECT_RENDER_SETUP_H
#define OBJECT_RENDER_SETUP_H

#include "base_definitions.h"

/* Returns the number of models to draw, or zero when hidden. force bypasses the cached first-person
   models. */
short __fastcall object_render_batch_setup(
	byte *output, long object_index, real distance, long override, bool *cached, bool force,
	signed char *level);

#endif
