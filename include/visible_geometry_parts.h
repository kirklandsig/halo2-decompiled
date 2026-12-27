/* Marks which parts of the entries in the visible geometry list can be seen, or reached by a light, and
   puts these parts in the render queues. */

#ifndef VISIBLE_GEOMETRY_PARTS_H
#define VISIBLE_GEOMETRY_PARTS_H

#include "base_definitions.h"

/* Marks the visible parts of the entries that request part checks and have none yet. The camera tests its own entries.
   Each light or shadow tests only the entries it added. Sphere queries transform the center but keep the radius. */
void __fastcall visible_entries_mark_parts(void);

/* Queues the parts of marked entries for drawing, without a test whether each subpart is visible.
   It takes entries with nonzero opacity, a flag in selection_mask and a depth group matching depth_group_index.
   Ungrouped entries use k_no_depth_group. Each selected entry must have the shader inputs of an object.
   The separate group argument selects the camera list for zero and the additions for a light or shadow
   otherwise. Draw stages use (flags & and_mask) | or_mask.
   Full camouflage switches to the fallback masks for this and all later entries. An available replacement material is
   used when force_material_override or the entry's override flag is set. */
void __stdcall visible_entries_queue_parts(
	long group, dword selection_mask, long depth_group_index, dword and_mask, dword or_mask, dword fallback_and_mask,
	dword fallback_or_mask, bool force_material_override);

#endif
