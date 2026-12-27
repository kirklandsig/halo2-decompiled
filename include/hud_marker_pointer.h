/* A HUD pointer aims down at an onscreen target or outward at the edge of the view. */

#ifndef HUD_MARKER_POINTER_H
#define HUD_MARKER_POINTER_H

#include "base_definitions.h"

struct s_marker_list;
struct s_hud_marker_icon_placement;

/* Draws the pointer and returns its scaled height in whole pixels. A missing label, bitmap
   or shader gives zero. At the screen edge only pointers with never_fades stay visible.
   A transparent pointer still reserves space. */
real __fastcall hud_marker_draw_pointer(
	s_marker_list const *marker, s_hud_marker_icon_placement const *placement);

#endif
