/* Marks which parts of the entries in the visible geometry list can be seen, or reached by a light, and
   puts these parts in the render queues. */

#ifndef VISIBLE_GEOMETRY_PARTS_H
#define VISIBLE_GEOMETRY_PARTS_H

#include "base_definitions.h"

/* Tests entries that request part checks and have no visible part yet. The camera tests its own entries and each light or
   shadow tests only the entries it added. A sphere query transforms the center but keeps the radius. */
void __fastcall visible_entries_mark_parts(void);

/* Queues visible parts for the camera (group 0) or the later pass. */
void __stdcall visible_entries_queue_parts(
	long group, dword selection_mask, long level, dword and_mask, dword or_mask, dword fallback_and_mask,
	dword fallback_or_mask, bool force_material_override);

#endif
