// @flags /O1 /arch:SSE /Gr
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
	long field_28, field_2c;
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
	real field_0, field_4, field_8, field_c;
	real field_10, field_14;
	dword field_18;
};

// Applies a shader and draws a bitmap region across four supplied screen corners if its texture is ready.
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
		real right = *(real const volatile *)&coordinates->x1;
		vertices[0].field_0 = points[0].x;
		vertices[0].field_4 = points[0].y;
		vertices[1].field_0 = points[1].x;
		vertices[1].field_4 = points[1].y;
		vertices[2].field_0 = points[2].x;
		vertices[2].field_4 = points[2].y;
		vertices[3].field_0 = points[3].x;
		vertices[3].field_4 = points[3].y;
		vertices[0].field_8 = vertices[1].field_8 = vertices[2].field_8 = vertices[3].field_8 = 16777215.0f;
		vertices[0].field_c = vertices[1].field_c = vertices[2].field_c = vertices[3].field_c = 16777215.0f;
		vertices[0].field_18 = vertices[1].field_18 = vertices[2].field_18 = vertices[3].field_18 = 0xffffffff;
		vertices[0].field_10 = coordinates->x0 * width;
		vertices[1].field_14 = vertices[0].field_14 = coordinates->y0 * height;
		vertices[2].field_10 = vertices[1].field_10 = right * width;
		vertices[2].field_14 = coordinates->y1 * height;
		vertices[3].field_10 = vertices[0].field_10;
		vertices[3].field_14 = vertices[2].field_14;
		g_interface_draw_inputs.field_28 = bitmap_index;
		g_interface_draw_inputs.field_2c = sequence;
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
			D3DDevice_SetVertexData2f(3, vertex->field_10, vertex->field_14);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->field_0,
				vertex->field_4, vertex->field_8, vertex->field_c);
			++vertex;
		} while (--bitmap_index);

		D3DDevice_End();
	}
}
