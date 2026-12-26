/* A view with depth blur draws the far layer first and the near layer second.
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
	dword first_draw_index; /* First-person draws leave earlier items in the queue. */
	s_transparent_queue_item *records;
	void *buffer; /* Word indices into records, sorted back to front. */
	byte is_depth_layer_active;
	bool available; /* Cleared on the first failed request for a full queue. */
	byte unknown12[2];
};

/* Sets the depth planes, empties the transparent queue and returns true.
   The near layer also selects and clears the screen copy target. */
bool __fastcall depth_range_apply_parameters(s_render_depth_layer const *parameters);

#endif
