/* A HUD marker can frame one or two icons above its pointer. */

#ifndef HUD_MARKER_BORDER_H
#define HUD_MARKER_BORDER_H

#include "base_definitions.h"

struct s_marker_list;
struct s_hud_marker_icon_placement;

/* Frame the icons counted by hud_marker_draw_icons when has_border is set and the label has
   a pointer bitmap, a shader and a border bitmap. Skip edge markers and a count of zero.
   The pointer height is in pixels. */
void __fastcall hud_marker_draw_border(
	s_marker_list const *list, s_hud_marker_icon_placement const *placement,
	real pointer_height, long icon_count);

#endif
