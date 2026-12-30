/* port/graphics/twosided_test.cpp: tests which color each side of a triangle shows with
   D3DRS_TWOSIDEDLIGHTING on and off. Each shape turns clockwise on the left and counterclockwise
   on the right. With the state off both show the front color. With it on each side shows
   its own color. The test tries both front faces for every shape, including a triangle with
   a corner behind the eye. It checks culling separately on indexed triangles.

   The game turns the state on for one kind of draw, the small plants (placement_draw_models),
   whose vertex program writes a color for each side of a leaf: output 3 the front's, output 7 the
   back's. With D3DRS_FRONTFACE 0x900 (the value shader_pass_set keeps) a triangle that turns
   clockwise on the screen is a front, with 0x901 one that turns the other way. The plants'
   triangles turn with their normals, so the side a normal faces shows counter-clockwise, and
   output 7 is that side's light.

   The last case is for the run with HALO2_PORT_PLACES=check (places_compared). */

#include "test_drawing.h"
#include "graphics_program_internal.h"

enum { WIDTH = 640, HEIGHT = 480 };
static DWORD const FRONT = 0xff20c040, BACK = 0xffc04020, CLEARED = 0xff101010;

static own_move const sides_program[1] = { { 10, PORT_OUTPUT_BACK_COLOR } };

/* Set the front and back color inputs for both immediate and indexed draws. */
static inline __attribute__((always_inline)) void set_side_colors(void)
{
	D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, FRONT);
	D3DDevice_SetVertexDataColor(sides_program[0].from, BACK);
}

static void vertex(float x, float y, float w)
{
	set_side_colors();
	set_window_vertex(x, y, 0.5f * w, w);
}

enum shape { LIST, STRIP, FAN, QUAD, BEHIND, INDEXED, SHAPES };
static char const *const shape_names[SHAPES] = { "a list", "a strip", "a fan", "a quad", "a corner behind the eye",
	"a list through indices" };

/* Clockwise from the top left. Triangles use the first three corners. */
static float const corner_offsets[4] = { 40, 240, 240, 40 };
static float const corner_heights[4] = { 100, 100, 300, 300 };

/* Reflect the corner across the shape's vertical midline for the opposite winding. */
static inline __attribute__((always_inline)) float corner_position_x(int corner, float left, bool turned)
{
	float const x = left + corner_offsets[corner];
	return turned ? 2 * left + (corner_offsets[0] + corner_offsets[1]) - x : x;
}

/* Draws repeated copies of an indexed triangle with positions from the stream
   and the same front and back colors for every vertex. Each winding uses its own
   block of vertices. */
static void indexed_drawn(float left, bool turned)
{
	static float (*places)[4];
	static D3DResource header;
	static port_attribute_entry table[PORT_VERTEX_REGISTERS];
	static DWORD streams[1][PORT_STREAM_WORDS];
	enum { VERTICES_PER_WINDING = 24 };
	WORD indices[VERTICES_PER_WINDING];
	int const first = turned ? VERTICES_PER_WINDING : 0;
	if (!places)
		places = (float (*)[4])port_video_alloc(PORT_VIDEO_PAGE, PORT_VIDEO_PAGE);
	for (int i = 0; i < VERTICES_PER_WINDING; i++)
	{
		float const at = corner_position_x(i % 3, left, turned);
		place_in_window(places[first + i], at, corner_heights[i % 3], 0.5f, 1.0f);
		indices[i] = (WORD)(first + i);
	}
	header.Common = 1;
	header.Data = (DWORD)port_video_physical(places);
	header.Lock = 0;
	for (int i = 0; i < PORT_VERTEX_REGISTERS; i++)
		table[i].format = ATTRIBUTE_EMPTY;
	table[0].format = ATTRIBUTE_FLOAT4;
	streams[0][PORT_STREAM_BUFFER] = (DWORD)&header;
	streams[0][PORT_STREAM_STRIDE] = sizeof(*places);
	streams[0][PORT_STREAM_OFFSET] = 0;
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)table, 1, (D3DSTREAM_INPUT *)streams);
	D3DDevice_SetIndices(NULL, 0);
	set_side_colors();
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, VERTICES_PER_WINDING, indices);
}

/* Draw one shape in the half of the window that starts at x = left.
   The visible triangles wind clockwise unless turned is true. In that case, reflect
   the shape across its vertical midline to reverse the winding. */
static void shape_drawn(int kind, float left, bool turned)
{
	static int const orders[SHAPES][4] = { { 0, 1, 2, -1 }, { 0, 1, 3, 2 }, { 0, 1, 2, 3 }, { 0, 1, 2, 3 },
		{ 0, 1, 2, -1 }, { 0 } };
	static D3DPRIMITIVETYPE const primitives[SHAPES] = { D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLEFAN,
		D3DPT_QUADLIST, D3DPT_TRIANGLELIST, D3DPT_TRIANGLELIST };
	int const count = orders[kind][3] < 0 ? 3 : 4;
	if (kind == INDEXED)
	{
		indexed_drawn(left, turned);
		return;
	}
	D3DDevice_Begin(primitives[kind]);
	for (int i = 0; i < count; i++)
	{
		int c = orders[kind][i];
		float const at = corner_position_x(c, left, turned);
		if (kind == BEHIND && i == 2)
			/* With negative w the visible edges extend away from this projected
			   corner. Put it above the top edge so the triangle extends down. */
			vertex(at, corner_heights[0] - 200.0f, -1.0f);
		else
			vertex(at, corner_heights[c], 1.0f);
	}
	D3DDevice_End();
}

/* Compare RGB at the left (clockwise) and right (counter-clockwise) sample points.
   A culled side must still have the clear color. */
static void check(char const *what, D3DSurface *back, DWORD clockwise, DWORD counterclockwise)
{
	DWORD const left = surface_word_at(back, 200, 130) | 0xff000000;
	DWORD const right = surface_word_at(back, 400, 130) | 0xff000000;
	bool const good = left == clockwise && right == counterclockwise;
	test_failures += !good;
	printf("%s twosided %s: clockwise %08lx (wanted %08lx), counter-clockwise %08lx (wanted %08lx)\n",
		good ? "PASS" : "FAIL", what, (unsigned long)left, (unsigned long)clockwise, (unsigned long)right,
		(unsigned long)counterclockwise);
}

/* Set up the drawing state for one case and return the cleared back buffer.
   Pass the buffer to case_ended to display it and release it. */
static D3DSurface *case_begun(D3DSurface *depth, int cull, int front, int two_sided)
{
	D3DSurface *back = NULL;
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, CLEARED, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, cull);
	D3DDevice_SetRenderState(D3DRS_FRONTFACE, front);
	load_own_program(sides_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	D3DDevice_SetRenderState(D3DRS_TWOSIDEDLIGHTING, two_sided);
	return back;
}

static void case_ended(D3DSurface *back)
{
	D3DDevice_SetRenderState(D3DRS_TWOSIDEDLIGHTING, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_Swap(0);
	D3DResource_Release(back);
}

/* Tests that HALO2_PORT_PLACES=check finds no difference after culling removes every triangle from a draw.
   That setting makes the first draw's triangles twice, from their corners' vertex numbers (their places) and
   written out whole, and compares them. The next draw turns on two-sided lighting and supplies more
   vertices. It skips the places check and must have no comparison pending from the first draw. */
static void places_compared(D3DSurface *depth)
{
	unsigned long counts[PORT_PLACES_COUNTS];
	D3DSurface *back = case_begun(depth, D3DCULL_CCW, D3DCULL_CW, 0);
	shape_drawn(LIST, 0, true);
	D3DDevice_SetRenderState(D3DRS_TWOSIDEDLIGHTING, 1);
	shape_drawn(INDEXED, 0, false);
	port_target_places_counts(counts);
	test_failures += counts[PORT_PLACES_DIFFERENT] != 0;
	printf("%s twosided the check of the triangles' places: %lu draws compared, %lu different\n",
		counts[PORT_PLACES_DIFFERENT] ? "FAIL" : "PASS", counts[PORT_PLACES_COMPARED], counts[PORT_PLACES_DIFFERENT]);
	case_ended(back);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	void *device = NULL;
	D3DSurface *back, *depth = NULL;
	char what[160];
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters,
		(D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL twosided no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	for (int two_sided = 0; two_sided < 2; two_sided++)
		for (int face = D3DCULL_CW; face <= D3DCULL_CCW; face++)
			for (int kind = 0; kind < SHAPES; kind++)
			{
				DWORD const clockwise = two_sided && face == D3DCULL_CCW ? BACK : FRONT;
				DWORD const counterclockwise = two_sided && face == D3DCULL_CW ? BACK : FRONT;
				back = case_begun(depth, 0, face, two_sided);
				shape_drawn(kind, 0, false);
				shape_drawn(kind, 320, true);
				sprintf(what, "%s, the state %s, front face %x", shape_names[kind], two_sided ? "on" : "off", face);
				check(what, back, clockwise, counterclockwise);
				case_ended(back);
			}
	/* Keep two-sided lighting on and the clockwise face in front. Cull each winding in turn. */
	for (int cull = D3DCULL_CW; cull <= D3DCULL_CCW; cull++)
	{
		back = case_begun(depth, cull, D3DCULL_CW, 1);
		shape_drawn(INDEXED, 0, false);
		shape_drawn(INDEXED, 320, true);
		sprintf(what, "a list through indices, the state on, cull mode %x", cull);
		check(what, back, cull == D3DCULL_CW ? CLEARED : FRONT, cull == D3DCULL_CW ? BACK : CLEARED);
		case_ended(back);
	}
	places_compared(depth);
	D3DResource_Release(depth);
	printf("done %d failures\n", test_failures);
	return test_end();
}
