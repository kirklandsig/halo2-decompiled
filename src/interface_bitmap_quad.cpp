// @flags /O1 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "unknown_03bcb0.h"
#include "unknown_19b516.h"
#include "bitmap_sequences.h"
#include "globals.h"
#include <xtl.h>

struct s_widget_quad_2b11;

struct s_interface_function_context;
extern s_interface_function_context g_5021d0;
struct s_4e6950
{
	byte field_0[0x28];
	long field_28, field_2c;
	byte field_30[0x50];
};
extern s_4e6950 g_4e6950;
void function_1be50(void);
void function_1bd50(void *);
void function_1bbf0(long, long, long, long, long, real);
void function_1cf50(void);
dword function_1cc30(long);
void function_1cd90(void);

struct s_22a664
{
	real field_0, field_4, field_8, field_c;
	real field_10, field_14;
	dword field_18;
};

// @retail 0x22a664
void function_22a664(s_widget_quad_2b11 const *quad, s_float_rect const *coordinates,
	long bitmap_index, long sequence, long color)
{
	s_22a664 vertices[4];
	s_bitmap_tag_22ae21 *tag = (s_bitmap_tag_22ae21 *)g_4e3b44[bitmap_index & 0xffff].bytes;
	s_bitmap_dimensions_22ae21 *bitmap = &tag->bitmaps[sequence];
	if (function_3bcb0((s_bitmap_data *)bitmap))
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
		g_4e6950.field_28 = bitmap_index;
		g_4e6950.field_2c = sequence;
		function_1be50();
		function_1bd50(0);
		function_1bd50(&g_5021d0);
		function_1bbf0(color, 0, 1, 0, 0, 100.0f);
		function_1cf50();
		function_1cc30(20);
		function_1cd90();
		D3DDevice_Begin(D3DPT_TRIANGLEFAN);
		D3DDevice_SetVertexDataColor(9, 0xffffffff);
		s_22a664 const *vertex = vertices;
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
