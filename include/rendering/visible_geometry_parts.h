/* Marks which parts of the entries in the visible geometry list can be seen, or reached by a light. Also queues
   the entries of one depth group for drawing, with all their parts. */

#ifndef VISIBLE_GEOMETRY_PARTS_H
#define VISIBLE_GEOMETRY_PARTS_H

#include "base_definitions.h"

/* Marks the visible parts of the entries that request part checks and have none yet. The camera tests its own entries.
   Each light or shadow tests only the entries it added. Sphere queries transform the center but keep the radius. */
void __fastcall visible_entries_mark_parts(void);

/* Queues the parts of marked entries for drawing, without a test whether each subpart is visible.
   It takes entries with nonzero opacity, a flag in selection_mask and a depth group matching depth_group_index.
   Ungrouped entries use k_no_depth_group. Each selected entry must have the shader inputs of an object.
   render_queue is an e_render_queue (render_queue_sources.h). _render_queue_view selects the entries of the camera, any
   other value those added for a light or shadow. A part is drawn in the stages (stages of its material & and_mask) |
   or_mask. An entry at full camouflage switches to the camouflaged masks for itself and all later entries. An
   available replacement material is used when force_material_override or the entry's override flag is set. */
void __stdcall visible_entries_queue_parts(
	long render_queue, dword selection_mask, long depth_group_index, dword and_mask, dword or_mask,
	dword camouflaged_and_mask, dword camouflaged_or_mask, bool force_material_override);

#endif
