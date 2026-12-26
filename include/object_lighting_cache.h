/* The lighting an object is drawn with, kept from frame to frame in a cache of 256 records, and the choice
   of the unit through whose eyes the view is drawn. */

#ifndef OBJECT_LIGHTING_CACHE_H
#define OBJECT_LIGHTING_CACHE_H

#include "base_definitions.h"

struct s_lighting_record;

/* Finds the unit through whose eyes the view is drawn and collects its first-person models, four at most.
   A unit named by the camera script or by g_first_person_fallback_unit_index goes first, without
   models. */
void __fastcall first_person_render_models_update();

/* Returns the lighting to draw the object with: the scripted lighting, a record stored in the level, or
   that of its topmost parent, which attached objects share. Without a cache record it is worked out on
   the spot. screen_size is the size of the object on the screen in pixels. */
s_lighting_record *__fastcall object_lighting_for_drawing(long object_index, real screen_size);

/* Reuses the object's render state or takes a free slot. */
long __stdcall object_cached_state_acquire(long object_index);

#endif
