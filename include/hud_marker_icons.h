/* A HUD marker shares one screen position and scale across its pointer, icons and border.
   The marker list selects a label for the pointer and border and an image for each icon. */

#ifndef HUD_MARKER_ICONS_H
#define HUD_MARKER_ICONS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "map_marker_lists.h"

/* The forward direction points down for a target inside the view and outward at the edge.
   The hidden flag marks an edge placement. The alternate flag marks a blocked line of sight. */
struct s_hud_marker_icon_placement
{
	real forward_i, forward_j;
	point2f position;
	real size;
	bool hidden;
	byte is_offscreen;
	bool alternate;
	bool fading;
	real fade;
	real camera_distance;
	real scale;
};

/* Each image needs a normal sequence. A missing alternate or hidden sequence suppresses
   the icon when the target is behind an obstacle or outside the view, respectively. */
struct s_hud_marker_icon_definition
{
	long unknown00;
	long bitmap_index;
	long unknown08;
	long shader_index;
	short sequence_index;
	short alternate_sequence;
	short hidden_sequence;
	short unknown16;
};
CHECK_SIZE(s_hud_marker_icon_definition, 0x18);
CHECK_OFFSET(s_hud_marker_icon_definition, bitmap_index, 0x4);
CHECK_OFFSET(s_hud_marker_icon_definition, shader_index, 0xc);
CHECK_OFFSET(s_hud_marker_icon_definition, sequence_index, 0x10);
CHECK_OFFSET(s_hud_marker_icon_definition, alternate_sequence, 0x12);
CHECK_OFFSET(s_hud_marker_icon_definition, hidden_sequence, 0x14);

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

struct s_float_rect;
struct s_widget_quad;

/* The returned count sizes the border. It includes every eligible icon even if its bitmap cannot be found
   later. Drawing requires one or two eligible icons. */
long __stdcall hud_marker_draw_icons(
	s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset);

#endif
