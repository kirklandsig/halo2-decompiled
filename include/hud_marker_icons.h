/* A HUD marker is the sign on the screen that shows where a player, an objective or a scripted waypoint is.
   This file has its placement, its artwork in the HUD globals and the function that draws its icons.
   The pointer, icons and border share one screen position and scale.
   The marker selects a label for the pointer and border and an image for each icon.
   Bitmap and shader references follow the layout of s_tag_reference, a group code and an index. */

#ifndef HUD_MARKER_ICONS_H
#define HUD_MARKER_ICONS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "hud_marker.h"
#include "interface_draw_inputs.h"

/* Space allowed for one icon at a scale of 1, in pixels. The bitmap sets the size actually drawn. */
#define k_marker_icon_size 32.0f
#define k_marker_icon_half_size 16.0f
#define k_marker_icon_half_diagonal_squared 512.0 /* Twice the square of the half size. */

/* The space between the icons and the border, in pixels. */
#define k_marker_border_padding 1.0f

/* hud_marker_draw projects the target once for the pointer, icons and border. The forward
   direction points down inside the view and outward at the edge. */
struct s_hud_marker_placement
{
	real forward_i;
	real forward_j;
	point2f position; /* Pointer tip in screen pixels. */
	real extra_width_fraction; /* Zero inside the view, one at the edge to double the pointer width. */
	bool is_at_edge;
	byte is_offscreen; /* Projection sets this to 1 exactly when it sets is_at_edge. */
	bool is_blocked; /* The camera trace hit an obstacle before the target. */
	bool fading; /* Apply fade to icons with no edge sequence. Projection leaves this false. */
	real fade; /* Fraction of opacity lost. Projection starts this at zero. */
	real camera_distance; /* World units to the target before lifting the marker. */
	real scale; /* Shrinks from 24/32 to 16/32 over the first ten world units. */
};

CHECK_OFFSET(s_hud_marker_placement, camera_distance, 0x1c);
CHECK_OFFSET(s_hud_marker_placement, scale, 0x20);

/* One image in the HUD globals. The bitmap, shader and normal sequence indices must differ from NONE.
   NONE in either alternate sequence hides the icon in that state. With no sequences, index zero
   selects the first whole bitmap. */
struct s_hud_marker_icon_definition
{
	long bitmap_group_tag;
	long bitmap_index;
	long shader_group_tag;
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

/* A label in the HUD globals supplies the pointer and an optional border using the same shader. */
struct s_hud_marker_label_definition
{
	long bitmap_group_tag;
	long bitmap_index;
	long shader_group_tag;
	long shader_index;
	short sequence_index;
	byte unknown12[0x20 - 0x12];
	long border_bitmap; /* NONE disables the frame. */
};
CHECK_SIZE(s_hud_marker_label_definition, 0x24);
CHECK_OFFSET(s_hud_marker_label_definition, bitmap_index, 0x4);
CHECK_OFFSET(s_hud_marker_label_definition, shader_index, 0xc);
CHECK_OFFSET(s_hud_marker_label_definition, sequence_index, 0x10);
CHECK_OFFSET(s_hud_marker_label_definition, border_bitmap, 0x20);

/* Draw icons above the pointer, side by side if there are two. At the edge of the view they
   share a center inward from the pointer. The pointer height is in pixels.
   Return the count for the border. Count icons with bitmap, shader and required sequence indices
   even if the bitmap lookup later fails. */
long __stdcall hud_marker_draw_icons(
	s_hud_marker const *marker, s_hud_marker_placement const *placement, real pointer_height);

#endif
