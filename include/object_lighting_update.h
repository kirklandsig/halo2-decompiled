/* Sampling light around a moving object and blending it into the light the player sees. */

#ifndef OBJECT_LIGHTING_UPDATE_H
#define OBJECT_LIGHTING_UPDATE_H

#include "base_definitions.h"

/* Skips objects sampled this frame and lit objects at rest. Projected diameter in pixels sets the interval
   between samples to 4 through 61 frames. Movement under 0.05 world units keeps the last sample.
   The first draw and the first after a missed frame use the target light immediately. */
void __fastcall object_render_state_update_lighting(long cache_index, long object_index, real screen_size);

#endif
