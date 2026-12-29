/* A depth layer is the part of a view that one pass draws, bounded by distance from the camera.
   A view with depth blur draws the far layer first and the near layer second.
   Each layer starts its own queue of transparent items. */

#ifndef RENDER_DEPTH_LAYER_H
#define RENDER_DEPTH_LAYER_H

#include "base_definitions.h"

struct s_render_depth_layer;
struct s_transparent_queue_item;

/* The queue holds transparent items for sorting before they are drawn. */
struct s_transparent_queue_state
{
	long count;
	dword first_draw_index; /* Where sorting and drawing begin. The first-person draw sets it to count, which
	                           leaves out the items that the world queued before. Those items stay in the queue. */
	s_transparent_queue_item *records;
	word *sorted_indices; /* Places in records in the order of drawing, sorted by type first. Within a type, a plane
	                         determines the order if either item has one. Otherwise items draw from far to near
	                         after any sort bias adjusts their depth. Flags break depth ties. */
	byte is_depth_layer_active; /* Set even for an unsplit view, cleared by scene_restore_main_target. */
	bool has_not_overflowed; /* Set at the start of a layer, cleared on the first request when the queue is full. */
	byte unknown12[2];
};

/* Sets the depth planes, empties the transparent queue and returns true.
   The near layer also selects and clears the screen copy target. */
bool __fastcall depth_range_apply_parameters(s_render_depth_layer const *parameters);

#endif
