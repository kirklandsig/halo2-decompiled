// Keeps the light in the render state of an object up to date.
#ifndef OBJECT_LIGHTING_UPDATE_H
#define OBJECT_LIGHTING_UPDATE_H
#include "base_definitions.h"

/* The larger the object is on the screen (screen_size, in pixels), the sooner its light is sampled again:
   after 4 to 61 frames. */
void __fastcall object_render_state_update_lighting(long cache_index, long object_index, real screen_size);

#endif
