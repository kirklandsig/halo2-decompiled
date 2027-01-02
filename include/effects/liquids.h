/* Manages the pool of liquids attached to objects and queues them for drawing.
   A liquid is an effect drawn as strips of sprites along arcs. Objects can carry liquids whose arcs start at a named
   marker. The tag records and the drawing are in liquid_draw.h. The widget table in object_widgets.cpp
   (g_object_widget_type_table) lists the functions that set up the pool and create, update and release liquids. */

#ifndef LIQUIDS_H
#define LIQUIDS_H

#include "base_definitions.h"

/* Creates the pool of liquids in the game state. */
void __fastcall liquids_initialize();

/* Makes the pool ready for use. Any liquids left in it are discarded. */
void __fastcall liquids_activate();

/* Marks the pool inactive. Its records remain until the next activation. */
void __fastcall liquids_deactivate();

/* Drops the reference to the pool. The game state allocator owns the storage. */
void __fastcall liquids_dispose();

/* Releases one liquid. An inactive pool or an index of NONE has no effect. */
void __stdcall liquid_delete(long index);

/* Returns the s_liquid_arc_noise record (liquid_draw.cpp) for arc_index (0 to 2, unchecked) as bytes.
   Returns null for an inactive pool or a liquid index of NONE. */
byte *__fastcall liquid_get_arc_noise(long index, long arc_index);

/* Returns the index of the object that carries the liquid. The collision test of an arc ignores that object. An
   inactive pool or a liquid index of NONE gives NONE. The lookup does not check whether the slot is occupied. */
long __fastcall liquid_get_object(long index);

/* Sets the opacity of every effect-driven liquid with this tag on the object, clamped to 0 through 1. An inactive
   pool or either index set to NONE has no effect. */
void __fastcall liquid_set_opacity_on_object(long tag_index, long object_index, real opacity);

/* Creates a liquid on the object or, with a retarget tag, moves the ends of existing ones. Returns a new liquid
   index or NONE if the pool is unavailable or full, an index is NONE or the tag lacks a marker name. An
   effect-driven liquid starts invisible. A retarget request always returns NONE. On a projectile it sets the
   endpoints of targeted liquids in the owner's object tree to the projectile's current position and restarts their
   one-third-second fade. */
long __stdcall liquid_create_or_retarget(long tag_index, long object_index);

/* Queues the active liquids for drawing. A liquid normally stays hidden if its object or any parent is hidden or
   marked for deletion. An item held in hand skips this restriction. */
void __fastcall liquids_submit_visible();

/* Advances the noise of each active arc by the step in seconds. If game time moves backwards, a liquid's fade cannot
   start later than the new game time. */
void __stdcall liquids_update(real step);

#endif
