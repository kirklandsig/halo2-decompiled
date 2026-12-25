/* A HUD marker shares one screen position and scale across its pointer, icons and border.
   The marker list selects a label for the pointer and border and an image for each icon. */

#ifndef HUD_MARKER_ICONS_H
#define HUD_MARKER_ICONS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "map_marker_lists.h"

/* The size of an icon on the screen at a scale of 1, in pixels. */
#define k_marker_icon_size 32.0f
#define k_marker_icon_half_size 16.0f

/* Where a marker stands on the screen. The forward direction points down for a target inside the view and
   outward at the edge of the view, where markers go whose target is outside. is_blocked tells that something
   stands in the line of sight. */
struct s_hud_marker_icon_placement
{
	real forward_i, forward_j;
	point2f position;
	real size;
	bool is_at_edge;
	byte is_offscreen;
	bool is_blocked;
	bool fading;
	real fade;
	real camera_distance;
	real scale;
};

/* An icon's bitmap, with a sequence for each state. Without a sequence for a target behind an obstacle, or for
   one outside the view, the icon does not show then. */
struct s_hud_marker_icon_definition
{
	long unknown00;
	long bitmap_index;
	long unknown08;
	long shader_index;
	short sequence_index;
	short blocked_sequence;
	short edge_sequence;
	short unknown16;
};
CHECK_SIZE(s_hud_marker_icon_definition, 0x18);
CHECK_OFFSET(s_hud_marker_icon_definition, bitmap_index, 0x4);
CHECK_OFFSET(s_hud_marker_icon_definition, shader_index, 0xc);
CHECK_OFFSET(s_hud_marker_icon_definition, sequence_index, 0x10);
CHECK_OFFSET(s_hud_marker_icon_definition, blocked_sequence, 0x12);
CHECK_OFFSET(s_hud_marker_icon_definition, edge_sequence, 0x14);

struct s_hud_marker_label_definition
{
	long unknown00;
	long bitmap_index;
	long unknown08;
	long shader_index;
	short sequence_index;
	byte unknown12[0x20 - 0x12];
	long border_bitmap;
};
CHECK_SIZE(s_hud_marker_label_definition, 0x24);
CHECK_OFFSET(s_hud_marker_label_definition, bitmap_index, 0x4);
CHECK_OFFSET(s_hud_marker_label_definition, shader_index, 0xc);
CHECK_OFFSET(s_hud_marker_label_definition, sequence_index, 0x10);
CHECK_OFFSET(s_hud_marker_label_definition, border_bitmap, 0x20);

#include "interface_draw_inputs.h"

/* Draws the icons of a marker above its pointer, whose height is the offset, and returns how many it has. The
   count includes every icon that can show in this place even if its bitmap cannot be found later. */
long __stdcall hud_marker_draw_icons(
	s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset);

#endif
