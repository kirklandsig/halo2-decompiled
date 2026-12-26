/* Marks which parts of the entries in the visible geometry list can be seen, or reached by a light, and
   puts these parts in the render queues. */

#ifndef VISIBLE_GEOMETRY_PARTS_H
#define VISIBLE_GEOMETRY_PARTS_H

#include "base_definitions.h"

/* Test entries that request part checks and have no visible part yet. The camera tests its own entries.
   Each light or shadow tests only the entries it added. Sphere queries transform the center but keep
   the radius. */
void __fastcall visible_entries_mark_parts(void);

/* Queue marked entries with nonzero opacity, a flag in selection_mask and depth group level. Group zero
   draws the camera list, other groups draw the light or shadow additions. Full camouflage switches to the
   fallback draw masks for the rest of the call. force_material_override selects any available replacement. */
void __stdcall visible_entries_queue_parts(
	long group, dword selection_mask, long level, dword and_mask, dword or_mask, dword fallback_and_mask,
	dword fallback_or_mask, bool force_material_override);

#endif
