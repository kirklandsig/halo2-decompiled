/* A HUD pointer aims down at an onscreen target or outward at the edge of the view. */

#ifndef HUD_MARKER_POINTER_H
#define HUD_MARKER_POINTER_H

#include "base_definitions.h"

/* The pointer reads these views of s_marker_list and s_hud_marker_icon_placement respectively. */
struct s_hud_marker_pointer_view;
struct s_hud_marker_pointer_placement;

/* Return the scaled height in whole pixels or zero without a usable label, bitmap and shader.
   At the edge only a marker marked never_fades stays visible. A transparent pointer still reserves space. */
real __fastcall hud_marker_draw_pointer(
	s_hud_marker_pointer_view const *marker, s_hud_marker_pointer_placement const *placement);

#endif
