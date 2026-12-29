/* A HUD marker can frame one or two icons above its pointer. */

#ifndef HUD_MARKER_BORDER_H
#define HUD_MARKER_BORDER_H

#include "base_definitions.h"

struct s_hud_marker;
struct s_hud_marker_placement;

/* Frame the icons counted by hud_marker_draw_icons when has_border is set and the HUD label
   selected by label_index supplies a pointer bitmap, a shader and a border bitmap.
   Skip markers at the edge of the view and a count of zero.
   The pointer height is in pixels. */
void __fastcall hud_marker_draw_border(
	s_hud_marker const *marker, s_hud_marker_placement const *placement,
	real pointer_height, long icon_count);

#endif
