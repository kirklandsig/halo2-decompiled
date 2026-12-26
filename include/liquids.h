/* Objects can carry liquid effects whose arcs start at a named marker. */

#ifndef LIQUIDS_H
#define LIQUIDS_H

#include "base_definitions.h"

void __fastcall liquids_initialize();

/* Activation discards any liquids left in the pool. */
void __fastcall liquids_activate();

/* Marks the pool inactive. Its records remain until the next activation. */
void __fastcall liquids_deactivate();

/* The game state allocator owns the storage, so disposal only drops the reference. */
void __fastcall liquids_dispose();

/* Releases one liquid. An inactive pool or an index of NONE has no effect. */
void __stdcall liquid_delete(long index);

/* Returns the noise record for arc_index (0 to 2, unchecked), or null for an inactive pool or a liquid index of
   NONE. */
byte *__fastcall liquid_get_arc_noise(long index, long arc_index);

/* The collision test uses this index to ignore the source object. An inactive pool or a liquid index of
   NONE gives NONE. The lookup does not check whether the slot is occupied. */
long __fastcall liquid_get_object(long index);

/* Clamps opacity to 0 through 1 for every effect-driven liquid with this tag on the object. An inactive pool or
   either index set to NONE has no effect. */
void __fastcall liquid_set_opacity_on_object(long tag_index, long object_index, real opacity);

/* Returns a new liquid index or NONE if the pool is unavailable or full, an index is NONE or the tag lacks
   a marker name. An effect-driven liquid starts invisible. A retarget request always returns NONE.
   On a projectile it sets the endpoints of targeted liquids in the owner's object tree to the projectile's
   current position and restarts their one-third-second fade. */
long __stdcall liquid_create_or_retarget(long tag_index, long object_index);

/* A hidden object or parent normally hides the liquid too. An item held in hand still shows it. */
void __fastcall liquids_submit_visible();

/* Each active arc advances by the step in seconds. If game time moves backwards, a liquid's fade cannot
   start later than the new game time. */
void __stdcall liquids_update(real step);

#endif
