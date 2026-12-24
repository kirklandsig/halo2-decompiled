/* port/graphics/twosided_test.cpp: D3DRS_TWOSIDEDLIGHTING. The game turns it
   on for one kind of draw, the small plants (placement_draw_models), whose vertex
   program writes a colour for each side of a leaf: output 3 the front's,
   output 7 the back's. With D3DRS_FRONTFACE 0x900 (the value shader_pass_set
   keeps) a triangle that turns clockwise on the screen is a front, with
   0x901 one that turns the other way. The models and their light directions
   agree: their triangles turn with their normals, so the side the normal
   faces shows counter-clockwise, and output 7 is that side's light.

   Every case draws two triangles, one of each turn, with a front colour and
   a back colour, and reads a pixel inside each. The checks: with the state
   off both have the front colour; with it on the back has the back colour,
   for a list, a strip, a fan, a quad and an indexed list, for both values
   of the front face, with the cull on, and with a corner behind the eye. */
#include <xtl.h>
#include <stdio.h>
#include <string.h>

extern "C" char const *__cdecl port_backend_name(void);
extern "C" void __cdecl port_vulkan_end(void);

enum { WIDTH = 640, HEIGHT = 480 };
static DWORD const FRONT = 0xff20c040, BACK = 0xffc04020, CLEARED = 0xff101010;

static D3DPRESENT_PARAMETERS present_parameters(void)
{
	D3DPRESENT_PARAMETERS parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.FullScreen_RefreshRateInHz = 60;
	parameters.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;
	parameters.SwapEffect = D3DSWAPEFFECT_DISCARD;
	parameters.EnableAutoDepthStencil = true;
	parameters.AutoDepthStencilFormat = D3DFMT_D24S8;
	parameters.BackBufferFormat = D3DFMT_A8R8G8B8;
	parameters.BackBufferWidth = WIDTH;
	parameters.BackBufferHeight = HEIGHT;
	parameters.FullScreen_PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;
	return parameters;
}

/* stipple_test.cpp's program, with v10 to output 7 (the back colour) put in
   after v9 to output 3 */
static void use_program(void)
{
	static DWORD own[1 + 5 * 4];
	DWORD *words = own + 1;
	float constants[48];
	own[0] = 5u << 16;
	words[0] = 0;
	words[1] = (1u << 21) | (9u << 9) | 0x1bu;
	words[2] = 2u << 26;
	words[3] = (0xfu << 12) | (1u << 11) | (3u << 3);
	words[4] = 0;
	words[5] = (1u << 21) | (10u << 9) | 0x1bu;
	words[6] = 2u << 26;
	words[7] = (0xfu << 12) | (1u << 11) | (7u << 3);
	words += 4;
	words[4] = 0;
	words[5] = (1u << 21) | (0u << 9) | 0x1bu;
	words[6] = 2u << 26;
	words[7] = (0xfu << 24) | (12u << 20);
	words[8] = 0;
	words[9] = (3u << 25) | (2u << 21) | (10u << 13) | 0x1bu;
	words[10] = (12u << 28) | (1u << 26) | (3u << 11) | (0x1bu << 17) | (0xffu << 2) | 3u;
	words[11] = (1u << 28) | (1u << 16) | (0xeu << 12) | (1u << 11) | (0u << 3);
	words[12] = 0;
	words[13] = (4u << 21) | (11u << 13) | 0x1bu;
	words[14] = (12u << 28) | (1u << 26) | (1u << 11) | (1u << 13) | (0xffu << 17) | (0x1bu << 2);
	words[15] = (3u << 28) | (0xeu << 12) | (1u << 11) | (0u << 3) | 1u;
	D3DDevice_LoadVertexShaderProgram(own, 0);
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
	for (int i = 0; i < 48; i++)
		constants[i] = 0.0f;
	constants[40] = WIDTH * 0.5f;
	constants[41] = HEIGHT * -0.5f;
	constants[42] = 16777215.0f;
	constants[44] = WIDTH * 0.5f + 0.5f;
	constants[45] = HEIGHT * 0.5f + 0.5f;
	D3DDevice_SetVertexShaderConstant(-96, constants, 12);
}

static void vertex(float x, float y, float w)
{
	D3DDevice_SetVertexDataColor(9, FRONT);
	D3DDevice_SetVertexDataColor(10, BACK);
	D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (x - 320.5f) * w / 320.0f, (y - 240.5f) * w / -240.0f, 0.5f * w, w);
}

enum shape { LIST, STRIP, FAN, QUAD, BEHIND, INDEXED, SHAPES };
static char const *const shape_names[SHAPES] = { "a list", "a strip", "a fan", "a quad", "a corner behind the eye",
	"a list through indices" };

extern "C" void *__cdecl port_video_alloc(unsigned long size, unsigned long alignment);
extern "C" unsigned long __cdecl port_video_physical(void const *address);

/* the same triangle eight times over from a stream, as the game draws a
   plant: the places from the stream, the two colours the same for every
   vertex (frames_test.cpp's stream_quad) */
static void indexed_drawn(float left, bool turned)
{
	static float (*places)[4];
	static D3DResource header;
	static struct { long stream, offset, format; unsigned char flags[2]; short unused; } table[16];
	static DWORD streams[1][3];
	WORD indices[24];
	float const x[3] = { left + 40, left + 240, left + 240 }, y[3] = { 100, 100, 300 };
	int const first = turned ? 24 : 0;
	if (!places)
		places = (float (*)[4])port_video_alloc(4096, 4096);
	for (int i = 0; i < 24; i++)
	{
		float const at = turned ? 2 * left + 280 - x[i % 3] : x[i % 3];
		places[first + i][0] = (at - 320.5f) / 320.0f;
		places[first + i][1] = (y[i % 3] - 240.5f) / -240.0f;
		places[first + i][2] = 0.5f;
		places[first + i][3] = 1.0f;
		indices[i] = (WORD)(first + i);
	}
	header.Common = 1;
	header.Data = (DWORD)port_video_physical(places);
	header.Lock = 0;
	for (int i = 0; i < 16; i++)
		table[i].format = 2;
	table[0].format = 0x42;
	streams[0][0] = (DWORD)&header;
	streams[0][1] = 16;
	streams[0][2] = 0;
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)table, 1, (D3DSTREAM_INPUT *)streams);
	D3DDevice_SetIndices(NULL, 0);
	D3DDevice_SetVertexDataColor(9, FRONT);
	D3DDevice_SetVertexDataColor(10, BACK);
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, 24, indices);
}

/* one shape in the left half turning clockwise, in the right half the same
   turned over */
static void shape_drawn(int kind, float left, bool turned)
{
	/* top left, top right, bottom right, bottom left: clockwise */
	float const x[4] = { left + 40, left + 240, left + 240, left + 40 }, y[4] = { 100, 100, 300, 300 };
	static int const orders[SHAPES][4] = { { 0, 1, 2, -1 }, { 0, 1, 3, 2 }, { 0, 1, 2, 3 }, { 0, 1, 2, 3 }, { 0, 1, 2, -1 }, { 0 } };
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
		/* turned over: left and right changed */
		float const at = turned ? 2 * left + 280 - x[c] : x[c];
		if (kind == BEHIND && i == 2)
			/* behind the eye: the edges to it go on away from its window place, up here, so past the bottom */
			vertex(at, y[0] - 200.0f, -1.0f);
		else
			vertex(at, y[c], 1.0f);
	}
	D3DDevice_End();
}

static DWORD pixel(D3DSurface *surface, int x, int y)
{
	D3DLOCKED_RECT locked;
	DWORD value;
	D3DSurface_LockRect(surface, &locked, NULL, 0);
	value = *(DWORD const *)((BYTE const *)locked.pBits + y * locked.Pitch + 4 * x);
	D3DSurface_UnlockRect(surface);
	return value;
}

static unsigned failures;

static void check(char const *what, D3DSurface *back, DWORD clockwise, DWORD other)
{
	DWORD const left = pixel(back, 200, 130) | 0xff000000, right = pixel(back, 400, 130) | 0xff000000;
	bool const good = left == clockwise && right == other;
	failures += !good;
	printf("%s twosided %s: clockwise %08lx (wanted %08lx), counter-clockwise %08lx (wanted %08lx)\n", good ? "PASS" : "FAIL",
		what, (unsigned long)left, (unsigned long)clockwise, (unsigned long)right, (unsigned long)other);
}

int main()
{
	D3DPRESENT_PARAMETERS parameters = present_parameters();
	void *device = NULL;
	D3DSurface *back = NULL, *depth = NULL;
	D3DVIEWPORT8 whole = { 0, 0, WIDTH, HEIGHT, 0.0f, 1.0f };
	char what[160];
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&device);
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
	for (int on = 0; on < 2; on++)
		for (int face = 0x900; face <= 0x901; face++)
			for (int kind = 0; kind < SHAPES; kind++)
			{
				DWORD const clockwise = on && face == 0x901 ? BACK : FRONT, other = on && face == 0x900 ? BACK : FRONT;
				D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
				D3DDevice_SetRenderTarget(back, depth);
				D3DDevice_SetViewport(&whole);
				D3DDevice_Clear(0, NULL, 0xf3, CLEARED, 1.0f, 0);
				D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
				D3DDevice_SetRenderState(D3DRS_FRONTFACE, face);
				use_program();
				D3DDevice_SetRenderState(D3DRS_TWOSIDEDLIGHTING, on);
				shape_drawn(kind, 0, false);
				shape_drawn(kind, 320, true);
				sprintf(what, "%s, the state %s, front face %x", shape_names[kind], on ? "on" : "off", face);
				check(what, back, clockwise, other);
				D3DDevice_SetRenderState(D3DRS_TWOSIDEDLIGHTING, 0);
				D3DDevice_Swap(0);
				D3DResource_Release(back);
			}
	/* the cull drops by the turn, whatever the state: what is left has its own side's colour */
	for (int cull = 0x900; cull <= 0x901; cull++)
	{
		D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
		D3DDevice_SetRenderTarget(back, depth);
		D3DDevice_SetViewport(&whole);
		D3DDevice_Clear(0, NULL, 0xf3, CLEARED, 1.0f, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, cull);
		D3DDevice_SetRenderState(D3DRS_FRONTFACE, 0x900);
		use_program();
		D3DDevice_SetRenderState(D3DRS_TWOSIDEDLIGHTING, 1);
		shape_drawn(INDEXED, 0, false);
		shape_drawn(INDEXED, 320, true);
		sprintf(what, "a list through indices, the state on, cull mode %x", cull);
		check(what, back, cull == 0x900 ? CLEARED : FRONT, cull == 0x900 ? BACK : CLEARED);
		D3DDevice_SetRenderState(D3DRS_TWOSIDEDLIGHTING, 0);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
		D3DDevice_Swap(0);
		D3DResource_Release(back);
	}
	D3DResource_Release(depth);
	printf("done %u failures\n", failures);
	port_vulkan_end();                   /* (as test.h's test_end) */
	return failures != 0;
}
