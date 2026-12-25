/* A HUD pointer aims down at an onscreen target or outward at the edge of the view. */

#ifndef HUD_MARKER_POINTER_H
#define HUD_MARKER_POINTER_H

#include "base_definitions.h"

struct s_hud_marker_pointer_view;
struct s_hud_marker_pointer_placement;

/* Draws the pointer of a marker. The result is its scaled height in pixels, or zero if no bitmap is available.
   Even a fully transparent pointer reserves its height. */
real __fastcall hud_marker_draw_pointer(
	s_hud_marker_pointer_view const *marker, s_hud_marker_pointer_placement const *placement);

#endif
