// @flags /O1 /arch:SSE /Gr
/* A HUD widget maps part of a bitmap onto four screen corners. Its shader reads the selected
   bitmap from the shared interface inputs. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "bitmap_texture_fetch.h"
#include "ui_widget_base.h"
#include "bitmap_sequences.h"
#include "globals.h"
#include <xtl.h>

struct s_widget_quad;

struct s_interface_function_context;
extern s_interface_function_context g_new_hud_function_context;
struct s_shader_player_values
{
	byte field_0[0x28];
	long bitmap_tag, bitmap_index;
	byte field_30[0x50];
};
extern s_shader_player_values g_interface_draw_inputs;
void shader_inputs_mark_light_changed(void);
void shader_inputs_set_context(void *);
void shader_pass_set(long, long, long, long, long, real);
void texture_stages_apply(void);
dword vertex_shader_select_global(long);
void vertex_shader_apply_current(void);

struct s_widget_bitmap_corner
{
	real screen_x, screen_y, depth, position_w;
	real texture_u, texture_v;
	dword vertex_color;
};

// Draw only when the texture is ready. The sequence selects a bitmap within the tag and color
// selects the shader tag. Bitmap flag 0x10 converts the supplied texture coordinates to pixels.
// @retail 0x22a664
void interface_render_textured_widget(s_widget_quad const *quad, s_float_rect const *coordinates,
	long bitmap_index, long sequence, long color)
{
	s_widget_bitmap_corner vertices[4];
	s_bitmap_sequence_tag_view *tag = (s_bitmap_sequence_tag_view *)g_tag_instances[bitmap_index & 0xffff].bytes;
	s_bitmap_dimensions *bitmap = &tag->bitmaps[sequence];
	if (bitmap_predict_texture((s_bitmap_data *)bitmap))
	{
		real width = (((s_bitmap_predict_view *)bitmap)->flags & 0x10) ? (real)bitmap->width : 1.0f;
		real height = (((s_bitmap_predict_view *)bitmap)->flags & 0x10) ? (real)bitmap->height : 1.0f;
		point2f const *points = (point2f const *)quad;
		// The volatile read keeps the original's order of operations.
		real right = *(real const volatile *)&coordinates->x1;
		vertices[0].screen_x = points[0].x;
		vertices[0].screen_y = points[0].y;
		vertices[1].screen_x = points[1].x;
		vertices[1].screen_y = points[1].y;
		vertices[2].screen_x = points[2].x;
		vertices[2].screen_y = points[2].y;
		vertices[3].screen_x = points[3].x;
		vertices[3].screen_y = points[3].y;
		vertices[0].depth = vertices[1].depth = vertices[2].depth = vertices[3].depth = 16777215.0f;
		vertices[0].position_w = vertices[1].position_w = vertices[2].position_w = vertices[3].position_w = 16777215.0f;
		vertices[0].vertex_color = vertices[1].vertex_color = vertices[2].vertex_color = vertices[3].vertex_color = 0xffffffff;
		vertices[0].texture_u = coordinates->x0 * width;
		vertices[1].texture_v = vertices[0].texture_v = coordinates->y0 * height;
		vertices[2].texture_u = vertices[1].texture_u = right * width;
		vertices[2].texture_v = coordinates->y1 * height;
		vertices[3].texture_u = vertices[0].texture_u;
		vertices[3].texture_v = vertices[2].texture_v;
		g_interface_draw_inputs.bitmap_tag = bitmap_index;
		g_interface_draw_inputs.bitmap_index = sequence;
		shader_inputs_mark_light_changed();
		shader_inputs_set_context(0);
		shader_inputs_set_context(&g_new_hud_function_context);
		shader_pass_set(color, 0, 1, 0, 0, 100.0f);
		texture_stages_apply();
		vertex_shader_select_global(20);
		vertex_shader_apply_current();
		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
		D3DDevice_SetVertexDataColor(9, 0xffffffff);
		s_widget_bitmap_corner const *vertex = vertices;
		bitmap_index = 4;
		do
		{
			D3DDevice_SetVertexData2f(3, vertex->texture_u, vertex->texture_v);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->screen_x,
				vertex->screen_y, vertex->depth, vertex->position_w);
			++vertex;
		} while (--bitmap_index);

		D3DDevice_End();
	}
}
