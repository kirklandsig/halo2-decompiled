/* A HUD widget maps part of a bitmap onto four screen corners. */

#ifndef INTERFACE_BITMAP_QUAD_H
#define INTERFACE_BITMAP_QUAD_H

struct s_widget_quad;
struct s_float_rect;

/* Draw only when the texture is ready. The sequence selects a bitmap within the tag and color selects the
   shader tag. Bitmap flag 0x10 converts the supplied texture coordinates to pixels. */
void __fastcall interface_render_textured_widget(
	s_widget_quad const *quad, s_float_rect const *coordinates, long bitmap_index, long sequence,
	long color);

#endif
