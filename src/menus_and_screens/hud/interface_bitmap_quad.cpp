// @flags /O1 /arch:SSE /Gr
/* A HUD widget maps part of a bitmap onto four screen corners. Its shader reads the selected
   bitmap from the shared interface inputs. */

#include "base_definitions.h"
#include "interface_draw_inputs.h"
#include "real_math_types.h"
#include "bitmap_texture_fetch.h"
#include "ui_widget_base.h"
#include "bitmap_sequences.h"
#include "globals.h"
#include <xtl.h>
#include "interface_bitmap_quad.h"
#include "user_interface_hud_functions.h"
#include "shader_pass_parameters.h"
#include "render_device.h"
#include "depth_of_field_layers.h"
#include "render_globals_definition.h"
#include "vertex_inputs.h"

#define k_opaque_white 0xffffffff

// One corner of the bitmap, with its screen position in pixels and its texture coordinates.
// The draw ignores vertex_color and sets opaque white once for all four corners.
struct s_widget_bitmap_corner
{
	real screen_x, screen_y, depth, position_w;
	real texture_u, texture_v;
	dword vertex_color;
};

// Draws a region of a bitmap across the four corners of a widget using the supplied shader.
// The caller gives the region in fractions of the bitmap. Only a linear bitmap needs pixel coordinates.
// @retail 0x22a664
void interface_render_textured_widget(s_widget_quad const *quad, s_float_rect const *coordinates,
	long bitmap_tag_index, long bitmap_index, long shader_tag_index)
{
	s_widget_bitmap_corner vertices[k_quad_corner_count];
	s_bitmap_tag *tag = g_tag_instances[bitmap_tag_index & k_tag_index_mask].bitmap;
	s_bitmap_element *bitmap = &tag->bitmaps[bitmap_index];
	// Request the texture and draw nothing until it is loaded. The request takes the bitmap element
	// through its opaque data type.
	if (bitmap_predict_texture((s_bitmap_data *)bitmap))
	{
		// The prediction view reads the same flags as bitmap->flags. It keeps the compiler
		// from recomputing the bitmap address for the flag test.
		real width = (((s_bitmap_predict_view *)bitmap)->flags & k_bitmap_linear_flag) ? (real)bitmap->width : 1.0f;
		real height = (((s_bitmap_predict_view *)bitmap)->flags & k_bitmap_linear_flag) ? (real)bitmap->height : 1.0f;
		point2f const *points = quad->corners;

		// The volatile read keeps the original's order of operations.
		real right = *(real const volatile *)&coordinates->x1;
		vertices[_quad_top_left].screen_x = points[_quad_top_left].x;
		vertices[_quad_top_left].screen_y = points[_quad_top_left].y;
		vertices[_quad_top_right].screen_x = points[_quad_top_right].x;
		vertices[_quad_top_right].screen_y = points[_quad_top_right].y;
		vertices[_quad_bottom_right].screen_x = points[_quad_bottom_right].x;
		vertices[_quad_bottom_right].screen_y = points[_quad_bottom_right].y;
		vertices[_quad_bottom_left].screen_x = points[_quad_bottom_left].x;
		vertices[_quad_bottom_left].screen_y = points[_quad_bottom_left].y;
		vertices[_quad_top_left].depth = vertices[_quad_top_right].depth =
			vertices[_quad_bottom_right].depth = vertices[_quad_bottom_left].depth = k_maximum_depth;
		vertices[_quad_top_left].position_w = vertices[_quad_top_right].position_w =
			vertices[_quad_bottom_right].position_w = vertices[_quad_bottom_left].position_w = k_maximum_depth;
		vertices[_quad_top_left].vertex_color = vertices[_quad_top_right].vertex_color =
			vertices[_quad_bottom_right].vertex_color = vertices[_quad_bottom_left].vertex_color = k_opaque_white;

		// Map the bitmap region clockwise from its top left.
		vertices[_quad_top_left].texture_u = coordinates->x0 * width;
		vertices[_quad_top_right].texture_v = vertices[_quad_top_left].texture_v = coordinates->y0 * height;
		vertices[_quad_bottom_right].texture_u = vertices[_quad_top_right].texture_u = right * width;
		vertices[_quad_bottom_right].texture_v = coordinates->y1 * height;
		vertices[_quad_bottom_left].texture_u = vertices[_quad_top_left].texture_u;
		vertices[_quad_bottom_left].texture_v = vertices[_quad_bottom_right].texture_v;

		// The shader reads the current bitmap through the shared interface inputs.
		g_interface_draw_inputs.bitmap_tag = bitmap_tag_index;
		g_interface_draw_inputs.bitmap_index = bitmap_index;
		// The widget's colors are among the shader inputs that a change of light marks for refresh.
		shader_inputs_mark_light_changed();
		// Clearing the context forces a refresh even if the previous widget used the same HUD context.
		shader_inputs_set_context(0);
		shader_inputs_set_context(&g_new_hud_function_context);
		shader_pass_set(shader_tag_index, k_widget_shader_stage_group, k_widget_shader_stage, k_widget_shader_pass,
			k_widget_shader_variant, k_widget_shader_scale);
		texture_stages_apply();
		vertex_shader_select_global(_global_vertex_shader_bitmap_quad);
		vertex_shader_apply_current();

		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
		D3DDevice_SetVertexDataColor(k_vertex_attribute_color, k_opaque_white);
		s_widget_bitmap_corner const *vertex = vertices;
		long vertices_remaining = k_quad_corner_count;
		do
		{
			D3DDevice_SetVertexData2f(k_vertex_attribute_texture_coordinates, vertex->texture_u, vertex->texture_v);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->screen_x,
				vertex->screen_y, vertex->depth, vertex->position_w);
			++vertex;
		} while (--vertices_remaining);

		D3DDevice_End();
	}
}
