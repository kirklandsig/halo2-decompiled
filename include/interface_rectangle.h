/* A solid interface rectangle uses four corners of one color and a bitmap from the globals tag.
   These records describe the tag data and the drawing request passed to interface_quad_draw. */

#ifndef INTERFACE_RECTANGLE_H
#define INTERFACE_RECTANGLE_H

#include <stddef.h>
#include "base_definitions.h"

/* Each corner pairs a screen position with texture coordinates and a packed ARGB color. */
struct s_interface_quad_vertex
{
	point2f position;
	point2f texture;
	dword color;
};
typedef char assert_interface_quad_vertex_size[(sizeof(s_interface_quad_vertex) == 0x14) ? 1 : -1];

/* The rectangle fill skips the first 0x74-byte bitmap and samples the second. */
struct s_interface_bitmap
{
	byte unknown00[0x74];
};
typedef char assert_interface_bitmap_size[(sizeof(s_interface_bitmap) == 0x74) ? 1 : -1];

struct s_interface_bitmap_tag
{
	byte unknown00[0x48];
	s_interface_bitmap *bitmaps;
};
typedef char assert_interface_bitmap_tag_bitmaps[(offsetof(s_interface_bitmap_tag, bitmaps) == 0x48) ? 1 : -1];

/* The block at offset 0x108 of g_globals_tag must have a first entry to supply the fill bitmap tag. */
struct s_interface_rectangle_globals_entry
{
	byte unknown00[0x60];
	dword bitmap_group_tag;
	long bitmap_tag_index;
};
typedef char assert_interface_rectangle_globals_entry_tag[(offsetof(s_interface_rectangle_globals_entry, bitmap_tag_index) == 0x64) ? 1 : -1];

struct s_interface_rectangle_globals
{
	byte unknown000[0x108];
	long entry_count;
	s_interface_rectangle_globals_entry *entries;
};
typedef char assert_interface_rectangle_globals_count[(offsetof(s_interface_rectangle_globals, entry_count) == 0x108) ? 1 : -1];
typedef char assert_interface_rectangle_globals_entries[(offsetof(s_interface_rectangle_globals, entries) == 0x10c) ? 1 : -1];

/* A 0x98-byte request supplies scales, shader constants and a blend mode for up to three
   texture stages. Each stage takes one bitmap. All stages share the choice of point sampling
   or linear filtering. */
struct s_interface_quad_request
{
	dword flags;
	byte unknown04[8];
	s_interface_bitmap *bitmaps[3];
	byte unknown18[0x10];
	real shader_scale_x;
	real shader_scale_y;
	byte unknown30[0x10];
	real transform_scale_x;
	real transform_scale_y;
	byte unknown48[0x4c];
	short blend_mode;
	bool point_sampled;
	byte unknown97;
};
typedef char assert_interface_quad_request_bitmaps[(offsetof(s_interface_quad_request, bitmaps) == 0xc) ? 1 : -1];
typedef char assert_interface_quad_request_shader_scale[(offsetof(s_interface_quad_request, shader_scale_x) == 0x28) ? 1 : -1];
typedef char assert_interface_quad_request_transform_scale[(offsetof(s_interface_quad_request, transform_scale_x) == 0x40) ? 1 : -1];
typedef char assert_interface_quad_request_blend_mode[(offsetof(s_interface_quad_request, blend_mode) == 0x94) ? 1 : -1];
typedef char assert_interface_quad_request_point_sampled[(offsetof(s_interface_quad_request, point_sampled) == 0x96) ? 1 : -1];
typedef char assert_interface_quad_request_size[(sizeof(s_interface_quad_request) == 0x98) ? 1 : -1];

struct short_rectangle2d;

/* All four corners use the same packed ARGB color and sample the top left of the second bitmap in the fill
   tag. Without a loaded scenario the game skips the draw. */
void __fastcall interface_rectangle_fill(short_rectangle2d const *bounds, dword color);

#endif
