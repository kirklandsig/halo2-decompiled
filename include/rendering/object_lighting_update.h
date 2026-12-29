/* Sampling light around a moving object and blending it into the light the player sees. */

#ifndef OBJECT_LIGHTING_UPDATE_H
#define OBJECT_LIGHTING_UPDATE_H

#include "base_definitions.h"

/* Updates an object's cached lighting by sampling its surroundings and blending toward the sample.
   cache_index is the slot returned by object_cached_state_acquire. Skips objects already sampled this frame
   and objects at rest with both a cached sample and lighting built from it. Larger projected diameters
   (screen_size in pixels) allow shorter intervals between attempts. The minimum ranges from 4 to 61 frames
   and applies even after a failed attempt. While has_light is set, the bounds center must move
   at least 0.05 world units from the last successful sample to take another. Blending can continue
   between samples. The first draw and the first after a missed frame use the target light immediately. */
void __fastcall object_render_state_update_lighting(long cache_index, long object_index, real screen_size);

#endif
