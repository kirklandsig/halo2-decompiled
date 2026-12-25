/* A HUD marker can frame one or two icons above its pointer. */

#ifndef HUD_MARKER_BORDER_H
#define HUD_MARKER_BORDER_H

#include "base_definitions.h"

struct s_marker_list;
struct s_hud_marker_icon_placement;

/* Draws a frame around the icons of a marker, if its list asks for one (b1). offset is the height of the
   pointer below the icons and count the number of icons. */
void __fastcall hud_marker_draw_border(
	s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset, long count);

#endif
