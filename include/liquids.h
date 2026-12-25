/* Objects can carry liquid effects whose arcs start at a named marker. */

#ifndef LIQUIDS_H
#define LIQUIDS_H

#include "base_definitions.h"

void __fastcall liquids_initialize();

/* Activation discards any liquids left in the pool. */
void __fastcall liquids_activate();

void __fastcall liquids_deactivate();

/* The game state allocator owns the storage, so disposal only drops the reference. */
void __fastcall liquids_dispose();

void __stdcall liquid_delete(long index);

/* Each liquid has room for three 80-byte noise records. The caller supplies the arc index. An inactive
   pool or a liquid index of NONE gives a null result. */
byte *__fastcall liquid_get_arc_noise(long index, long element_index);

/* The collision test uses this index to ignore the source object. An inactive pool or a liquid index of
   NONE gives NONE. The lookup does not check whether the slot is occupied. */
long __fastcall liquid_get_object(long index);

/* Effects set the opacity of every matching kind 0 liquid on the object. The value stays in the range 0 to
   1 and can follow the fraction of an effect event still to run. */
void __fastcall liquid_set_opacity_on_object(long tag_index, long object_index, real value);

/* Creating a liquid requires a marker name. Kind 2 always returns NONE. On a projectile, kind 2 moves the
   endpoints of kind 1 liquids in the owner's object tree to the projectile's current position and
   restarts their fade. */
long __stdcall liquid_create_or_retarget(long tag_index, long object_index);

/* A hidden object or parent normally hides the liquid too. An item held in hand still shows it. */
void __fastcall liquids_submit_visible();

/* Each active arc advances by the step in seconds. If game time moves backwards, a liquid's fade cannot
   start later than the new game time. */
void __stdcall liquids_update(real step);

#endif
