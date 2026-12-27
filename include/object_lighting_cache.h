/* Choosing the first-person unit and finding the light for each object in the view. The drawing cache
   keeps light samples between frames. */

#ifndef OBJECT_LIGHTING_CACHE_H
#define OBJECT_LIGHTING_CACHE_H

#include "base_definitions.h"

struct s_lighting_record;

/* Selects the first-person unit and collects the models for the view.
   A scripted unit takes precedence over the fallback unit. Neither supplies models here.
   Otherwise a local first-person view supplies the unit and up to four models for the arms, weapons and body. */
void __fastcall first_person_render_models_update();

/* Returns scripted light first, then light stored in the level, then the root object's cached light.
   The root is the object itself or its topmost parent. Only the root updates the sample using the
   projected diameter in pixels. A child copies the root's light into its own slot when possible.
   Without a root slot, the result uses shared temporary storage. */
s_lighting_record *__fastcall object_lighting_for_drawing(long object_index, real screen_size);

/* Returns the index of the object's drawing cache slot, or NONE if no slot is available.
   Keeps the slot if the object still owns it. Otherwise takes a free slot or reuses the one drawn
   longest ago, counting negative ages as 1000 frames. For a new owner, each view starts with no
   detail level and the object's current permutations (which version of each model region to draw). */
long __stdcall object_cached_state_acquire(long object_index);

#endif
