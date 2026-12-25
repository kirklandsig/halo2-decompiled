/* A HUD marker shares one screen position and scale across its pointer, icons and border.
   The marker list selects a label for the pointer and border and an image for each icon. */

#ifndef HUD_MARKER_ICONS_H
#define HUD_MARKER_ICONS_H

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

struct s_hud_marker_label_definition
{
	long unknown00;
	long bitmap_index;
	long unknown08;
	long shader_index;
	byte unknown10[0x20 - 0x10];
	long border_bitmap;
};

struct s_hud_marker_definitions
{
	byte unknown00[0x408];
	long label_count;
	s_hud_marker_label_definition *labels;
	long image_count;
	s_hud_marker_icon_definition *images;
};

/* Sprite bounds are fractions of the bitmap's width and height. A whole bitmap instead
   supplies its own pivot in pixels. */
struct s_hud_marker_sprite
{
	byte unknown00[8];
	box2f bounds;
	byte unknown18[0x20 - 0x18];
};

struct s_hud_marker_sequence
{
	byte unknown00[0x20];
	short first_bitmap;
	byte unknown22[0x34 - 0x22];
	long sprite_count;
	s_hud_marker_sprite *sprites;
};

struct s_hud_marker_bitmap
{
	byte unknown00[4];
	short width, height;
	byte unknown08[8];
	short pivot_x, pivot_y;
	byte unknown14[0x74 - 0x14];
};

struct s_hud_marker_bitmap_group
{
	byte unknown00[0x3c];
	long sequence_count;
	s_hud_marker_sequence *sequences;
	long bitmap_count;
	s_hud_marker_bitmap *bitmaps;
};

#include "interface_draw_inputs.h"

struct s_float_rect;
struct s_widget_quad;

/* The returned count sizes the border. It includes every eligible icon even if its bitmap cannot be found
   later. Drawing requires one or two eligible icons. */
long __stdcall hud_marker_draw_icons(
	s_marker_list const *list, s_hud_marker_icon_placement const *placement, real offset);

#endif
