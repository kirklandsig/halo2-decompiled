/* port/graphics/second_test.cpp: a second thread for the drawing (graphics_second.h). The console's device
   had taken a call's words when the call returned, so the game writes over them at once, for its next
   draw. Here each row of eight rectangles tests one thing the game gives a call and writes over
   afterward, usually at the same address. Every rectangle must have the color
   and the place it was called with, however late the second thread comes to it
   (HALO2_PORT_SECOND_THREAD=late: when the game's thread waits for room or for queued calls to finish).

   Two rows are what the game asks before it writes: vertices after a busy test, texels after a lock.
   Then the states read back, a visibility test's count, other calls that have to find the device's
   work done, a texture released while it is set, a picture rounded another way, and more calls than
   the queue holds.

   next_tick reuses memory after a swap and sixty_pictures measures
   whether a 12 ms tick and a 27 ms draw run together. "pace" times
   300 intervals and "lost" needs the watch to lose the first submission.

   With the word "broken" the game's side writes over vertices after the reader finishes but before
   the device checks the memory. HALO2_PORT_SECOND_THREAD=check has to find that.

   Start with the rows table. It pairs each drawing function with the function that gives the expected
   color of each cell. rows_picture draws and checks those rows. main runs the other tests afterward.

   test.py runs it with the second thread off and on. The sums must match except where SECOND_ROUNDED allows. */
#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480, CELLS = 8, CELL_WIDTH = WIDTH / CELLS, CELL_HEIGHT = 36, EDGE = 4,
	RECT_WIDTH = CELL_WIDTH - 2 * EDGE, RECT_HEIGHT = CELL_HEIGHT - 2 * EDGE,
	SIDE = 16, PICTURES = 3
};
enum { VERTEX_BUFFER_ONE_REFERENCE = 1 };   /* Vertex buffers have type 0 in the Common word. */
enum { PALETTE_ONE_REFERENCE = PORT_COMMON_TYPE_PALETTE | 1, PALETTE_INDEX_FORMAT = 0x0b, PALETTE_INDEX = 7 };
static DWORD const CLEARED = 0xff101010, WHITE = 0xffffffff;

static D3DSurface *back, *depth;

/* Prints PASS or FAIL for one check and counts a failure in test_failures.
   Unlike TEST_CHECK, it leaves the source line number out of the message. */
static void check(char const *what, bool good)
{
	test_failures += !good;
	printf("%s second %s\n", good ? "PASS" : "FAIL", what);
}

/* a cell's color, another in each picture */
static int picture;
static DWORD color_of(int cell)
{
	return 0xff000000u | (DWORD)(30 * cell + 20) << 16 | (DWORD)(255 - 25 * cell) << 8 | (DWORD)(60 * picture + cell + 40);
}

/* Overwrites the caller's data so a queued call that still reads it gets
   the wrong values. */
static void spoil(void *at, unsigned bytes)
{
	memset(at, 0x5a, bytes);
}

/* ---- a rectangle, from calls or from a vertex buffer ---- */

struct corner_words
{
	float place[4], texture_coordinates[4];
	DWORD color, other;
};

/* Give each corner two adjacent color fields so the vertex layout can select either one. */
static void corners(corner_words *to, int cell, int row, DWORD color, DWORD other)
{
	corner_words made = { {}, { 0.5f, 0.5f, 0.0f, 1.0f }, color, other };
	for (int i = 0; i < 4; i++)
	{
		int const right = i == 1 || i == 2, down = i >= 2;
		float const x = (float)(cell * CELL_WIDTH + EDGE + right * RECT_WIDTH);
		float const y = (float)(row * CELL_HEIGHT + EDGE + down * RECT_HEIGHT);
		place_in_window(made.place, x, y, 0.5f, 1.0f);
		to[i] = made;
	}
}

static void begin_rectangle(int cell, int row, DWORD color)
{
	corner_words four[4];
	corners(four, cell, row, color, color);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		float const *coordinates = four[i].texture_coordinates;
		D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, color);
		D3DDevice_SetVertexData4f(texture_program[0].from, coordinates[0], coordinates[1], coordinates[2], coordinates[3]);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, four[i].place[0], four[i].place[1], four[i].place[2], four[i].place[3]);
	}
}

static void given_rectangle(int cell, int row, DWORD color)
{
	begin_rectangle(cell, row, color);
	D3DDevice_End();
}

/* the vertices' layout and the stream, as the game's cache keeps them: at one place for every draw */
static port_attribute_entry layout[PORT_VERTEX_REGISTERS];
static DWORD streams[1][PORT_STREAM_WORDS];
static D3DResource header;
enum { COLOR_AT = offsetof(corner_words, color), OTHER_AT = offsetof(corner_words, other) };

static void use_buffer(corner_words const *vertices, int color_at)
{
	memset(layout, 0, sizeof(layout));
	for (int i = 0; i < PORT_VERTEX_REGISTERS; i++)
		layout[i].format = ATTRIBUTE_EMPTY;
	layout[0].format = layout[texture_program[0].from].format = ATTRIBUTE_FLOAT4;
	layout[texture_program[0].from].offset = offsetof(corner_words, texture_coordinates);
	layout[TEST_COLOR_INPUT].format = ATTRIBUTE_PACKED_COLOR;
	layout[TEST_COLOR_INPUT].offset = color_at;
	header.Common = VERTEX_BUFFER_ONE_REFERENCE;
	header.Data = (DWORD)port_video_physical(vertices);
	streams[0][PORT_STREAM_BUFFER] = (DWORD)&header;
	streams[0][PORT_STREAM_STRIDE] = sizeof(corner_words);
	streams[0][PORT_STREAM_OFFSET] = 0;
	D3DDevice_SetVertexShaderInputDirect((D3DVERTEXATTRIBUTEFORMAT *)layout, 1, (D3DSTREAM_INPUT *)streams);
	spoil(streams, sizeof(streams));
}

static void indexed_rectangle(int first)
{
	static WORD indices[4];
	for (int i = 0; i < 4; i++)
		indices[i] = (WORD)(first + i);
	D3DDevice_DrawIndexedVertices(D3DPT_QUADLIST, 4, indices);
	spoil(indices, sizeof(indices));
}

/* ---- the rows, each with one thing the game writes over ---- */

/* Give the four rows that use the buffer separate vertices so queued draws can still read them. */
enum
{
	CORNERS_PER_ROW = 4 * CELLS,
	INDICES_REGION = 0, LAYOUT_REGION = CORNERS_PER_ROW,
	HEADER_REGION = 2 * CORNERS_PER_ROW, BUSY_REGION = 3 * CORNERS_PER_ROW, BUFFER_CORNERS = 4 * CORNERS_PER_ROW
};
static corner_words *buffer;
static D3DTexture *texture, *numbered;     /* one of colors, one of numbers for a palette's */
static BYTE *texels[2];
static D3DCOLOR *palettes[2];
static D3DTexture *target_textures[2];
static D3DSurface *target_surfaces[2];

static void corner_colors(void)
{
	D3DPIXELSHADERDEF program;
	show_register(&program, 0, VERTEX_COLOR_REGISTER);
}

static void texture_colors(void)
{
	D3DPIXELSHADERDEF program;
	show_register(&program, MODE_FLAT, FIRST_TEXTURE_REGISTER);
}

static void fill(BYTE *to, DWORD color)
{
	for (int i = 0; i < SIDE * SIDE; i++)
		((DWORD *)to)[i] = color;
}

/* Fill the row with each cell's color in the first field and the clear color in the second. */
static inline __attribute__((always_inline)) void fill_row_vertices(corner_words *cells, int row)
{
	for (int cell = 0; cell < CELLS; cell++)
		corners(cells + 4 * cell, cell, row, color_of(cell), CLEARED);
}

static void indices_row(int row)
{
	corner_words *const cells = buffer + INDICES_REGION;
	fill_row_vertices(cells, row);
	use_buffer(cells, COLOR_AT);
	for (int cell = 0; cell < CELLS; cell++)
		indexed_rectangle(4 * cell);
}

static void constants_row(int row)
{
	/* the first cell's corners each time: the constants move them */
	static float constants[8];
	for (int cell = 0; cell < CELLS; cell++)
	{
		float const now[8] = { WIDTH * 0.5f, HEIGHT * -0.5f, DEPTH_STEPS, 0.0f, WIDTH * 0.5f + 0.5f + (float)(cell * CELL_WIDTH),
			HEIGHT * 0.5f + 0.5f, 0.0f, 0.0f };
		memcpy(constants, now, sizeof(constants));
		D3DDevice_SetVertexShaderConstant(WINDOW_SCALE_REGISTER, constants, 2);
		spoil(constants, sizeof(constants));
		given_rectangle(0, row, color_of(cell));
	}
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
}

static void pixel_program_row(int row)
{
	/* a program that shows its own constant */
	static D3DPIXELSHADERDEF program;
	for (int cell = 0; cell < CELLS; cell++)
	{
		memset(&program, 0, sizeof(program));
		program.PSCombinerCount = FINAL_COMBINER_ONLY;
		program.PSFinalCombinerConstant0 = color_of(cell);
		program.PSFinalCombinerInputsABCD = C0;
		program.PSFinalCombinerInputsEFG = (ALPHA_INPUT | C0) << 8;
		D3DDevice_SetPixelShaderProgram(&program);
		spoil(&program, sizeof(program));
		given_rectangle(cell, row, WHITE);
	}
	corner_colors();
}

static void vertex_program_row(int row)
{
	/* Alternate between the usual color input and its neighbor. */
	enum { ALTERNATE_COLOR_INPUT = TEST_COLOR_INPUT + 1 };
	enum { TAIL_INSTRUCTIONS = 4, WORDS_PER_INSTRUCTION = 4 };
	static DWORD program[1 + TAIL_INSTRUCTIONS * WORDS_PER_INSTRUCTION];
	for (int cell = 0; cell < CELLS; cell++)
	{
		int const from = cell & 1 ? ALTERNATE_COLOR_INPUT : TEST_COLOR_INPUT;
		program[0] = TAIL_INSTRUCTIONS << 16;
		own_program_tail(program + 1, from);
		load_and_select_program(program);
		spoil(program, sizeof(program));
		D3DDevice_SetVertexDataColor(ALTERNATE_COLOR_INPUT, from == ALTERNATE_COLOR_INPUT ? color_of(cell) : WHITE);
		given_rectangle(cell, row, from == TEST_COLOR_INPUT ? color_of(cell) : WHITE);
	}
	load_own_program(texture_program, 1);
}

static void layout_row(int row)
{
	corner_words *const cells = buffer + LAYOUT_REGION;
	for (int cell = 0; cell < CELLS; cell++)
		corners(cells + 4 * cell, cell, row, cell & 1 ? WHITE : color_of(cell), cell & 1 ? color_of(cell) : WHITE);
	for (int cell = 0; cell < CELLS; cell++)
	{
		use_buffer(cells, cell & 1 ? OTHER_AT : COLOR_AT);
		indexed_rectangle(4 * cell);
		layout[TEST_COLOR_INPUT].offset = cell & 1 ? COLOR_AT : OTHER_AT;
	}
}

static void buffer_header_row(int row)
{
	corner_words *const cells = buffer + HEADER_REGION;
	fill_row_vertices(cells, row);
	for (int cell = 0; cell < CELLS; cell++)
	{
		use_buffer(cells + 4 * cell, COLOR_AT);
		indexed_rectangle(0);
		header.Data = (DWORD)port_video_physical(buffer);
	}
}

/* (two colors by turns, as there are two textures) */
static DWORD turns_color(int cell)
{
	return color_of(cell & 1);
}

static void texture_header_row(int row)
{
	static D3DTexture own;
	texture_colors();
	for (int i = 0; i < 2; i++)
		fill(texels[i], turns_color(i));
	for (int cell = 0; cell < CELLS; cell++)
	{
		own = *texture;
		own.Data = (DWORD)port_video_physical(texels[cell & 1]);
		D3DDevice_SetTexture(0, &own);
		given_rectangle(cell, row, WHITE);
		own.Data = (DWORD)port_video_physical(texels[~cell & 1]);
	}
	D3DDevice_SetTexture(0, NULL);
	corner_colors();
}

static void palette_header_row(int row)
{
	/* a texture that is number 7 all over, and one header for two palettes by turns */
	static D3DPalette own;
	texture_colors();
	for (int i = 0; i < 2; i++)
		for (int k = 0; k < PORT_PALETTE_ENTRIES; k++)
			palettes[i][k] = k == PALETTE_INDEX ? turns_color(i) : WHITE;
	own.Common = PALETTE_ONE_REFERENCE;
	D3DDevice_SetTexture(0, numbered);
	for (int cell = 0; cell < CELLS; cell++)
	{
		own.Data = (DWORD)port_video_physical(palettes[cell & 1]);
		D3DDevice_SetPalette(0, &own);
		given_rectangle(cell, row, WHITE);
		own.Data = (DWORD)port_video_physical(palettes[~cell & 1]);
	}
	D3DDevice_SetPalette(0, NULL);
	D3DDevice_SetTexture(0, NULL);
	corner_colors();
}

/* (nothing of a rectangle is left where the pattern is empty) */
static DWORD stipple_color(int cell)
{
	return cell & 1 ? CLEARED : color_of(cell);
}

static void stipple_row(int row)
{
	static DWORD pattern[32];
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 1);
	for (int cell = 0; cell < CELLS; cell++)
	{
		memset(pattern, cell & 1 ? 0 : 0xff, sizeof(pattern));
		D3DDevice_SetStipple(pattern);
		given_rectangle(cell, row, color_of(cell));
		memset(pattern, cell & 1 ? 0xff : 0, sizeof(pattern));
	}
	D3DDevice_SetRenderState(D3DRS_STIPPLEENABLE, 0);
	D3DDevice_SetStipple(NULL);
}

static void push_words_row(int row)
{
	/* Sends a rectangle in two push blocks written directly by the game.
	   The first block begins the draw and ends with an incomplete vertex.
	   The device must discard that vertex. The second block starts a fresh
	   array of four vertices in register order and ends the draw. */
	enum { CORNER = OTHER_AT / sizeof(DWORD), WORDS = 1 + 4 * CORNER + 2, STRAY = 4 };
	use_buffer(buffer, COLOR_AT);
	D3DDevice_SelectVertexShaderDirect((D3DVERTEXATTRIBUTEFORMAT *)layout, 0);
	for (int cell = 0; cell < CELLS; cell++)
	{
		corner_words four[4];
		DWORD *const begin = D3DDevice_BeginPush(3 + STRAY);
		begin[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
		begin[1] = D3DPT_QUADLIST;
		begin[2] = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY | D3DPUSH_NOINCREMENT_FLAG, STRAY);
		memset(begin + 3, 0, STRAY * sizeof(DWORD));
		D3DDevice_EndPush(begin + 3 + STRAY);
		DWORD *const push = D3DDevice_BeginPush(WORDS), *word = push;
		corners(four, cell, row, color_of(cell), CLEARED);
		*word++ = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY | D3DPUSH_NOINCREMENT_FLAG, 4 * CORNER);
		for (int i = 0; i < 4; i++, word += CORNER)
			memcpy(word, &four[i], CORNER * sizeof(DWORD));
		*word++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
		*word++ = 0;
		if (cell == CELLS - 1)
		{
			/* Like immediate_primitive_end, advance the pointer without
			   EndPush. The last rectangle must be safe to overwrite as
			   soon as the game gets its memory back. */
			struct port_device_words *device = (struct port_device_words *)PORT_LOAD(void *, D3D__pDevice);
			device->push = PORT_STORE(word);
			if (picture == 0)
				D3DResource_IsBusy(&header);
			else if (picture == 1)
			{
				D3DLOCKED_RECT locked;
				D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
				D3DTexture_UnlockRect(texture, 0);
			}
			else
				D3DDevice_FlushVertexCache();
		}
		else
			D3DDevice_EndPush(word);
		spoil(push, WORDS * sizeof(DWORD));
	}
	D3DDevice_SelectVertexShaderDirect(NULL, 0);
}

static void busy_row(int row)
{
	/* one cell's vertices, written over for the next once the busy test says that nobody needs them */
	corner_words *const cell_of = buffer + BUSY_REGION;
	for (int cell = 0; cell < CELLS; cell++)
	{
		header.Data = (DWORD)port_video_physical(cell_of);
		while (D3DResource_IsBusy(&header))
		{
		}
		corners(cell_of, cell, row, color_of(cell), CLEARED);
		use_buffer(cell_of, COLOR_AT);
		indexed_rectangle(0);
	}
	while (D3DResource_IsBusy(&header))
	{
	}
	spoil(cell_of, 4 * sizeof(*cell_of));
}

static void lock_row(int row)
{
	D3DLOCKED_RECT locked;
	texture_colors();
	for (int cell = 0; cell < CELLS; cell++)
	{
		D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
		fill((BYTE *)locked.pBits, color_of(cell));
		D3DTexture_UnlockRect(texture, 0);
		D3DDevice_SetTexture(0, texture);
		given_rectangle(cell, row, WHITE);
	}
	D3DDevice_SetTexture(0, NULL);
	corner_colors();
}

/* Returns the last clear color of the target this cell reads.
   Even cells read the first target and odd cells read the second. */
static DWORD target_color(int cell)
{
	return color_of(CELLS - 2 + (cell & 1));
}

static void target_header_row(int row)
{
	/* Reuse one header to clear alternate targets, then read both as textures. */
	static D3DSurface own;
	for (int cell = 0; cell < CELLS; cell++)
	{
		own = *target_surfaces[cell & 1];
		D3DDevice_SetRenderTarget(&own, NULL);
		set_viewport(0, 0, SIDE, SIDE);
		D3DDevice_Clear(0, NULL, CLEAR_COLOR, color_of(cell), 1.0f, 0);
		own = *target_surfaces[~cell & 1];
	}
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	texture_colors();
	for (int cell = 0; cell < CELLS; cell++)
	{
		D3DDevice_SetTexture(0, target_textures[cell & 1]);
		given_rectangle(cell, row, WHITE);
	}
	D3DDevice_SetTexture(0, NULL);
	corner_colors();
}

static struct
{
	char const *what;
	void (*draw)(int row);
	DWORD (*color)(int cell);
} const rows[] = {
	{ "the indices", indices_row, color_of },
	{ "the vertex constants", constants_row, color_of },
	{ "the pixel program", pixel_program_row, color_of },
	{ "the vertex program", vertex_program_row, color_of },
	{ "the vertices' layout", layout_row, color_of },
	{ "a vertex buffer's header", buffer_header_row, color_of },
	{ "a texture's header", texture_header_row, turns_color },
	{ "a palette's header", palette_header_row, turns_color },
	{ "the stipple pattern", stipple_row, stipple_color },
	{ "the push words", push_words_row, color_of },
	{ "vertices after a busy test", busy_row, color_of },
	{ "texels after a lock", lock_row, color_of },
	{ "a target's header", target_header_row, target_color }
};
enum { ROWS = sizeof(rows) / sizeof(rows[0]) };

/* Returns true if every pixel in the row has the expected RGB color.
   Each cell has its assigned color inside the rectangle and the clear color
   around it. The comparison ignores alpha. */
static bool row_is_right(DWORD const *pixels, int row)
{
	for (int y = row * CELL_HEIGHT; y < (row + 1) * CELL_HEIGHT; y++)
		for (int x = 0; x < WIDTH; x++)
		{
			int const cell = x / CELL_WIDTH, across = x % CELL_WIDTH, down = y % CELL_HEIGHT;
			bool const within = across >= EDGE && across < CELL_WIDTH - EDGE && down >= EDGE && down < CELL_HEIGHT - EDGE;
			if ((pixels[y * WIDTH + x] | 0xff000000u) != (within ? rows[row].color(cell) : CLEARED))
				return false;
		}
	return true;
}

/* ---- a picture ---- */

/* Sets the viewport to the whole picture, clears the back buffer and restores the starting drawing state. */
static void begin_picture(void)
{
	D3DDevice_SetRenderTarget(back, depth);
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, CLEAR_ALL, CLEARED, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	stage_states(D3DTEXF_POINT, D3DTADDRESS_WRAP);
	corner_colors();
}

static void rows_picture(void)
{
	static DWORD pixels[WIDTH * HEIGHT];
	begin_picture();
	for (int row = 0; row < ROWS; row++)
		rows[row].draw(row);
	keep(back, pixels, WIDTH, HEIGHT);
	for (int row = 0; row < ROWS; row++)
	{
		char what[80];
		sprintf(what, "%s, picture %d", rows[row].what, picture);
		check(what, row_is_right(pixels, row));
	}
	printf("picture %d %08lx\n", picture, (unsigned long)checksum((unsigned char const *)pixels, sizeof(pixels)));
	D3DDevice_Swap(0);
}

/* what the game reads back of what it set without waiting for queued calls */
static void states_picture(void)
{
	D3DVIEWPORT8 viewport;
	DWORD value[4];
	begin_picture();
	D3DDevice_SetTextureStageState(2, D3DTSS_MAGFILTER, D3DTEXF_POINT);
	given_rectangle(0, 0, WHITE);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &value[0]);
	D3DDevice_SetRenderState_Simple(D3DSIMPLERENDERSTATEENCODE[D3DRS_ALPHATESTENABLE], 1);
	D3DDevice_GetRenderState(D3DRS_ALPHATESTENABLE, &value[1]);
	D3DDevice_SetTextureStageState(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	D3DDevice_GetTextureStageState(2, D3DTSS_MAGFILTER, &value[2]);
	D3DDevice_GetTextureStageState(0, D3DTSS_ADDRESSU, &value[3]);
	set_viewport(16, 24, 100, 50);
	D3DDevice_GetViewport(&viewport);
	check("render states read back", value[0] == D3DCULL_CCW && value[1] == 1);
	check("texture stage states read back", value[2] == D3DTEXF_LINEAR && value[3] == D3DTADDRESS_WRAP);
	check("the viewport read back", viewport.X == 16 && viewport.Y == 24 && viewport.Width == 100 && viewport.Height == 50);
	D3DDevice_Swap(0);
}

/* Returns the visibility test's pixel count, or ~0u if the result call fails. */
static UINT count_of(DWORD index)
{
	UINT pixels = 0;
	ULONGLONG timestamp;
	return D3DDevice_GetVisibilityTestResult(index, &pixels, &timestamp) == S_OK ? pixels : ~0u;
}

/* Draw the requested number of white rectangles in one visibility test and store its result at INDEX. */
static void draw_counted_cells(DWORD index, int cells)
{
	enum { VISIBILITY_WORDS = 3 };  /* One header covers both commands. */
	DWORD *const push = D3DDevice_BeginPush(VISIBILITY_WORDS);
	write_visibility_commands(push);
	D3DDevice_EndPush(push + VISIBILITY_WORDS);
	for (int cell = 0; cell < cells; cell++)
		given_rectangle(cell, 3, WHITE);
	D3DDevice_EndVisibilityTest(index);
}

/* Checks a visibility test's count two pictures later. This read can return without waiting.
   Then it repeats the test and reads the new count in the picture where it ends. */
static void visibility_pictures(void)
{
	enum { VISIBILITY_INDEX = 6, PIXELS_PER_CELL = RECT_WIDTH * RECT_HEIGHT };
	begin_picture();
	draw_counted_cells(VISIBILITY_INDEX, 1);
	D3DDevice_Swap(0);
	begin_picture();
	D3DDevice_Swap(0);
	begin_picture();
	given_rectangle(0, 0, WHITE);
	check("a visibility test's count, two pictures later", count_of(VISIBILITY_INDEX) == PIXELS_PER_CELL);
	draw_counted_cells(VISIBILITY_INDEX, 3);
	check("a visibility test's count in the picture that ended it", count_of(VISIBILITY_INDEX) == 3 * PIXELS_PER_CELL);
	D3DDevice_Swap(0);
}

/* Does nothing. asking_picture passes it to D3DDevice_InsertCallback. */
static void __cdecl called_back(DWORD)
{
}

/* Checks the calls that have to find the device's work done.
   Draw before each call and check that no calls remain queued
   when it returns (port_calls_away is 0). */
static void asking_picture(void)
{
	static D3DCubeTexture *cube;
	static D3DVolumeTexture *volume;
	static D3DPalette *palette;
	static D3DSurface *surface;
	static D3DLOCKED_RECT locked;
	static D3DLOCKED_BOX box;
	static struct
	{
		char const *what;
		void (*ask)(void);
	} const asks[] = {
		{ "D3DDevice_IsBusy", [] { D3DDevice_IsBusy(); } },
		{ "D3DDevice_FlushVertexCache", [] { D3DDevice_FlushVertexCache(); } },
		{ "D3DDevice_InsertCallback", [] { D3DDevice_InsertCallback(D3DCALLBACK_WRITE, called_back, 0); } },
		{ "D3DResource_BlockUntilNotBusy", [] { D3DResource_BlockUntilNotBusy(texture); } },
		{ "D3DSurface_LockRect", [] { D3DSurface_LockRect(back, &locked, NULL, 0); } },
		{ "D3DSurface_UnlockRect", [] { D3DSurface_UnlockRect(back); } },
		{ "D3DTexture_UnlockRect", [] { D3DTexture_UnlockRect(texture, 0); } },
		{ "D3DDevice_CreateTexture2, a cube", [] { cube = (D3DCubeTexture *)D3DDevice_CreateTexture2(8, 8, 1, 1, 0, D3DFMT_A8R8G8B8,
			D3DRTYPE_CUBETEXTURE); } },
		{ "D3DCubeTexture_LockRect", [] { D3DCubeTexture_LockRect(cube, (D3DCUBEMAP_FACES)0, 0, &locked, NULL, 0); } },
		{ "D3DCubeTexture_UnlockRect", [] { D3DCubeTexture_UnlockRect(cube, (D3DCUBEMAP_FACES)0, 0); } },
		{ "D3DResource_Release", [] { D3DResource_Release(cube); } },
		{ "D3DDevice_CreateTexture2, a volume", [] { volume = (D3DVolumeTexture *)D3DDevice_CreateTexture2(8, 8, 4, 1, 0,
			D3DFMT_A8R8G8B8, D3DRTYPE_VOLUMETEXTURE); } },
		{ "D3DVolumeTexture_LockBox", [] { D3DVolumeTexture_LockBox(volume, 0, &box, NULL, 0); } },
		{ "D3DVolumeTexture_UnlockBox", [] { D3DVolumeTexture_UnlockBox(volume, 0); } },
		{ "D3DResource_Release, a volume", [] { D3DResource_Release(volume); } },
		{ "D3DDevice_CreatePalette2", [] { palette = D3DDevice_CreatePalette2(D3DPALETTE_256); } },
		{ "D3DPalette_Lock2", [] { D3DPalette_Lock2(palette, 0); } },
		{ "D3DPalette_Unlock", [] { D3DPalette_Unlock(palette); } },
		{ "D3DResource_Release, a palette", [] { D3DResource_Release(palette); } },
		{ "D3DTexture_GetSurfaceLevel2", [] { surface = D3DTexture_GetSurfaceLevel2(texture, 0); } },
		{ "D3DResource_Release, a surface", [] { D3DResource_Release(surface); } },
		{ "D3DDevice_GetBackBuffer2", [] { surface = D3DDevice_GetBackBuffer2(0); } },
		{ "D3DResource_Release, the back buffer", [] { D3DResource_Release(surface); } }
	};
	int late = 0;
	begin_picture();
	for (unsigned i = 0; i < sizeof(asks) / sizeof(asks[0]); i++)
	{
		given_rectangle(0, 0, WHITE);
		asks[i].ask();
		if (port_calls_away)
		{
			printf("%s came back before the draws were done\n", asks[i].what);
			late++;
		}
	}
	check("every call that asks for the device's work", !late);
	D3DDevice_Swap(0);
}

/* Makes the calling thread round floats down, or as usual when DOWN is false.
   On x86 bits 0x6000 of MXCSR choose the SSE rounding mode, and 0x2000 is down.
   On ARM bits 22 and 23 choose it, and the value 2 is down. As usual is 0 on both. */
static void round_down(bool down)
{
#if defined(__i386__) || defined(__x86_64__)
	unsigned word;
	__asm__ volatile("stmxcsr %0" : "=m"(word));
	word = (word & ~0x6000u) | (down ? 0x2000u : 0);
	__asm__ volatile("ldmxcsr %0" : : "m"(word));
#else
	unsigned long long word;
	__asm__ volatile("mrs %0, fpcr" : "=r"(word));
	word = (word & ~(3ull << 22)) | (down ? 2ull << 22 : 0);
	__asm__ volatile("msr fpcr, %0" : : "r"(word));
#endif
}

/* Draw slanted triangles while the game's thread rounds down.
   The drawing thread must round down too. Except for the modes in
   SECOND_ROUNDED, second_tests.py compares this picture's checksum
   with the checksum from the run with the second thread off. */
static void rounded_picture(void)
{
	static DWORD pixels[WIDTH * HEIGHT];
	begin_picture();
	round_down(true);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 1);
	seed = 0x51f15eedu;
	for (int i = 0; i < 200; i++)
	{
		D3DDevice_Begin(D3DPT_TRIANGLELIST);
		for (int k = 0; k < 3; k++)
		{
			D3DDevice_SetVertexDataColor(TEST_COLOR_INPUT, next() | 0xff000000u);
			D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, between(-1.0f, 1.0f), between(-1.0f, 1.0f), between(0.0f, 1.0f), between(0.5f, 1.0f));
		}
		D3DDevice_End();
	}
	round_down(false);
	keep(back, pixels, WIDTH, HEIGHT);
	printf("picture rounded %08lx\n", (unsigned long)checksum((unsigned char const *)pixels, sizeof(pixels)));
	D3DDevice_Swap(0);
}

/* a texture the game releases while it is set: drawn with, then gone */
static void release_picture(void)
{
	size_t before, after, free_bytes;
	DWORD pixel;
	D3DLOCKED_RECT locked;
	begin_picture();
	texture_colors();
	port_video_usage(&before, &free_bytes);
	D3DTexture *const own = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	D3DTexture_LockRect(own, 0, &locked, NULL, 0);
	fill((BYTE *)locked.pBits, color_of(4));
	D3DTexture_UnlockRect(own, 0);
	D3DDevice_SetTexture(0, own);
	given_rectangle(0, 0, WHITE);
	D3DResource_Release(own);
	given_rectangle(0, 0, WHITE);
	D3DDevice_SetTexture(0, NULL);
	port_video_usage(&after, &free_bytes);
	pixel = surface_word_at(back, CELL_WIDTH / 2, CELL_HEIGHT / 2);
	check("a texture released while it is set", (pixel | 0xff000000u) == color_of(4) && before == after);
	D3DDevice_Swap(0);
}

/* Checks that drawing still works when one picture has more calls than the queue holds.
   Before each row it sets 96 constants 400 times, 614,400 bytes in all. The queue has
   room for 2 MB (PORT_SECOND_ROOM in graphics_second.c).
   Every row draws with constants_row, so only rows whose expected color function
   is color_of have the right comparison in the rows table. */
static void full_picture(void)
{
	enum { CONSTANTS_PER_CALL = 96, CALLS_PER_ROW = 400 };
	static float constants[CONSTANTS_PER_CALL * 4];
	static DWORD pixels[WIDTH * HEIGHT];
	begin_picture();
	for (int row = 0; row < ROWS; row++)
	{
		for (int i = 0; i < CALLS_PER_ROW; i++)
		{
			constants[0] = (float)i;
			D3DDevice_SetVertexShaderConstant(0, constants, CONSTANTS_PER_CALL);
		}
		constants_row(row);
	}
	keep(back, pixels, WIDTH, HEIGHT);
	bool good = true;
	for (int row = 0; row < ROWS; row++)
		good = good && (rows[row].color != color_of || row_is_right(pixels, row));
	check("more calls than the queue holds", good);
	D3DDevice_Swap(0);
}

/* Put one known-length draw in the real queue. The test has the game's
   calling convention, the queue and the callback have the host's. */
extern "C" void *__cdecl port_second_call(void (__cdecl *run)(void const *), __SIZE_TYPE__ bytes);
extern "C" int __cdecl port_second_ready(void);
extern "C" void __cdecl port_second_wait(void);
extern "C" void __cdecl port_gamepad_film(int shown);

static void swap_picture(void)
{
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
	D3DDevice_Swap(0);
	D3DDevice_SetBackBufferScale(1.0f, 1.0f);
}

/* A tick overlaps the previous draw if it ends after that draw started
   and starts before that draw ended. Check both orders across threads. */
static int started, finished;
static void __cdecl draw_for_27_ms(void const *number)
{
	int const n = *(int const *)number;
	__atomic_store_n(&started, n, __ATOMIC_RELEASE);
	usleep(27000);
	__atomic_store_n(&finished, n, __ATOMIC_RELEASE);
}

static bool sixty_pictures(bool queued)
{
	bool ordered = true;
	int overlapped = 0;
	double const start = now_ms();
	for (int n = 1; n <= 60; n++)
	{
		bool const pending = __atomic_load_n(&finished, __ATOMIC_ACQUIRE) < n - 1;
		usleep(12000);
		if (pending && __atomic_load_n(&started, __ATOMIC_ACQUIRE) == n - 1)
			overlapped++;
		D3DDevice_Clear(0, NULL, CLEAR_ALL, CLEARED, 1.0f, 0);
		ordered &= __atomic_load_n(&finished, __ATOMIC_ACQUIRE) == n - 1;
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		if (port_calls_away)
			*(int *)port_second_call(draw_for_27_ms, sizeof(n)) = n;
		else
			draw_for_27_ms(&n);
		swap_picture();
		ordered &= !!port_calls_away == queued;
	}
	D3DDevice_IsBusy();
	printf("60 pictures %.1f ms, %d ticks overlapped the previous draw\n", now_ms() - start, overlapped);
	return ordered && started == 60 && finished == 60 && (queued ? overlapped > 0 : !overlapped);
}

/* Read the front buffer after reusing a resource. The first call of
   each new tick must protect the old draw by itself. No test helper
   that drains the queue comes between Swap and the reuse. */
static bool front_is(DWORD color, int cell = 0)
{
	D3DSurface *front = D3DDevice_GetBackBuffer2(-1);
	DWORD const pixel = surface_word_at(front, cell * CELL_WIDTH + CELL_WIDTH / 2, CELL_HEIGHT / 2);
	D3DResource_Release(front);
	return (pixel | 0xff000000u) == color;
}

static void reuse_vertices(bool queued)
{
	for (int i = 0; i < 3; i++)
	{
		begin_picture();
		corners(buffer, 0, 0, color_of(i), CLEARED);
		use_buffer(buffer, COLOR_AT);
		indexed_rectangle(0);
		swap_picture();
		bool const open = !!port_calls_away == queued;
		layout[TEST_COLOR_INPUT].offset = OTHER_AT;
		if (i == 0)
			D3DDevice_FlushVertexCache();
		else if (i == 1)
			D3DResource_IsBusy(&header);
		else
			D3DResource_BlockUntilNotBusy(&header);
		spoil(buffer, 4 * sizeof(*buffer));
		check(i == 0 ? "decal vertices after the flush" : i == 1 ? "geometry after the busy test" :
			"geometry after the block wait", open && !port_calls_away && front_is(color_of(i)));
	}
}

static void lock_movie_texture(void)
{
	D3DLOCKED_RECT locked;
	begin_picture();
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	fill((BYTE *)locked.pBits, color_of(3));
	D3DTexture_UnlockRect(texture, 0);
	texture_colors();
	D3DDevice_SetTexture(0, texture);
	given_rectangle(0, 0, WHITE);
	swap_picture();
	D3DTexture_LockRect(texture, 0, &locked, NULL, 0);
	fill((BYTE *)locked.pBits, CLEARED);
	D3DTexture_UnlockRect(texture, 0);
	check("movie texels after the next lock", !port_calls_away && front_is(color_of(3)));
}

static void reuse_bitmap_page(void)
{
	static struct
	{
		char const *what;
		bool after_swap, protect;
	} const uses[] = {
		{ "a bitmap page after the cache tests it", true, false },
		{ "a page lent for a screen capture during the picture", false, true },
		{ "a page lent for a movie after the swap", true, true }
	};
	static D3DTexture cached;
	for (unsigned i = 0; i < sizeof(uses) / sizeof(uses[0]); i++)
	{
		begin_picture();
		cached = *texture;
		cached.Data = (DWORD)port_video_physical(texels[0]);
		fill(texels[0], color_of(4));
		texture_colors();
		D3DDevice_SetTexture(0, &cached);
		given_rectangle(0, 0, WHITE);
		if (uses[i].after_swap)
			swap_picture();
		fill(texels[1], CLEARED); /* a different page is free immediately */
		if (uses[i].protect)
			XPhysicalProtect(texels[0], SIDE * SIDE * 4, PAGE_READWRITE);
		else
			D3DResource_IsBusy(&cached);
		bool const ready = !port_calls_away;
		fill(texels[0], color_of(6));
		if (!uses[i].after_swap)
		{
			given_rectangle(1, 0, WHITE);
			swap_picture();
			check("the new bitmap at the same address without a lock", front_is(color_of(6), 1));
		}
		check(uses[i].what, front_is(color_of(4)) && ready);
	}

	begin_picture();
	cached.Data = (DWORD)port_video_physical(texels[1]);
	fill(texels[1], color_of(7));
	texture_colors();
	D3DDevice_SetTexture(0, &cached);
	begin_rectangle(0, 0, WHITE);
	/* immediate_primitive_end advances the push pointer without EndPush. */
	DWORD *end = D3DDevice_MakeSpace();
	end[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	end[1] = 0;
	((struct port_device_words *)PORT_LOAD(void *, D3D__pDevice))->push = PORT_STORE(end + 2);
	XPhysicalProtect(texels[1], SIDE * SIDE * 4, PAGE_READWRITE);
	fill(texels[1], CLEARED);
	swap_picture();
	check("the last push command reads the bitmap before its page changes hands", front_is(color_of(7)));
}

static void rewrite_palette(void)
{
	begin_picture();
	D3DPalette *palette = D3DDevice_CreatePalette2(D3DPALETTE_256);
	D3DPalette_Lock2(palette, 0)[PALETTE_INDEX] = color_of(5);
	D3DPalette_Unlock(palette);
	texture_colors();
	D3DDevice_SetTexture(0, numbered);
	D3DDevice_SetPalette(0, palette);
	given_rectangle(0, 0, WHITE);
	swap_picture();
	D3DPalette_Lock2(palette, 0)[PALETTE_INDEX] = CLEARED;
	D3DPalette_Unlock(palette);
	check("a palette written again", !port_calls_away && front_is(color_of(5)));
	D3DDevice_SetPalette(0, NULL);
	D3DDevice_SetTexture(0, NULL);
	D3DResource_Release(palette);
}

static void read_visibility(void)
{
	begin_picture();
	draw_counted_cells(9, 2);
	swap_picture();
	check("read a test from the swap still in the queue", count_of(9) == 2 * RECT_WIDTH * RECT_HEIGHT && !port_calls_away);
}

static void clear_new_back_buffer(void)
{
	begin_picture();
	given_rectangle(0, 0, WHITE);
	swap_picture();
	D3DDevice_Clear(0, NULL, CLEAR_ALL, CLEARED, 1.0f, 0);
	check("clear only the new back buffer", !port_calls_away && front_is(WHITE));
}

/* Flip the white rectangle from clear_new_back_buffer back into reach. */
static void read_old_front_buffer(void)
{
	D3DLOCKED_RECT locked;
	swap_picture();
	D3DSurface_LockRect(back, &locked, NULL, 0);
	check("read back the old front buffer after the flip", !port_calls_away &&
		(((DWORD *)((BYTE *)locked.pBits + CELL_HEIGHT / 2 * locked.Pitch))[CELL_WIDTH / 2] | 0xff000000u) == WHITE);
	D3DSurface_UnlockRect(back);
}

static void swap_without_clear(void)
{
	swap_picture();
	swap_picture();
	check("a second swap without a clear waits", !port_calls_away);
}

static void finish_film_picture(void)
{
	port_gamepad_film(1);
	begin_picture();
	given_rectangle(0, 0, WHITE);
	/* A skip can close the decoder right after the quad, before Swap. */
	bool const movie_drawn = !port_calls_away;
	port_gamepad_film(0);
	swap_picture();
	check("the last film picture finishes before the loan can be returned",
		movie_drawn && !port_calls_away && front_is(WHITE));
}

static void resize_after_swap(void)
{
	D3DPRESENT_PARAMETERS smaller = present_parameters(WIDTH / 2, HEIGHT / 2);
	D3DPRESENT_PARAMETERS original = present_parameters(WIDTH, HEIGHT);
	D3DSURFACE_DESC description;
	begin_picture();
	given_rectangle(0, 0, WHITE);
	swap_picture();
	D3DDevice_Reset(&smaller);
	bool const drained = !port_calls_away;
	D3DSurface_GetDesc(back, &description);
	check("resize keeps the surface and waits before replacing its pixels",
		drained && description.Width == WIDTH / 2 && description.Height == HEIGHT / 2);
	D3DDevice_Reset(&original);
}

static void next_tick(bool queued)
{
	reuse_vertices(queued);
	lock_movie_texture();
	reuse_bitmap_page();
	rewrite_palette();
	read_visibility();
	clear_new_back_buffer();
	read_old_front_buffer();
	swap_without_clear();
	finish_film_picture();
	resize_after_swap();
}

/* 60 Hz and two blanks a picture. Let the first swap establish the
   pace, then measure 300 intervals including one deliberately late tick. */
static void paced_pictures(void)
{
	double start = 0;
	for (int i = 0; i <= 300; i++)
	{
		if (i == 1)
			start = now_ms();
		if (i == 150)
			usleep(85000);
		D3DDevice_Clear(0, NULL, CLEAR_ALL, CLEARED, 1.0f, 0);
		D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
		swap_picture();
	}
	double const elapsed = now_ms() - start;
	printf("300 paced pictures %.1f ms\n", elapsed);
	check("two blanks per picture over ten seconds", elapsed >= 10000.0);
}

static void lost_picture(void)
{
	unsigned long losses[3];
	begin_picture();
	given_rectangle(0, 0, WHITE);
	swap_picture();
	bool const open = port_calls_away;
	D3DDevice_Clear(0, NULL, CLEAR_ALL, CLEARED, 1.0f, 0);
	port_vulkan_loss_counts(losses);
	check("loss during the queued picture is settled before the clear",
		open && !port_calls_away && losses[0] == 1 && port_frames_kept_back() == 1);
}

/* Change the vertices after the draw. The memory check must catch the overwrite. */
static void broken_picture(void)
{
	begin_picture();
	corners(buffer, 0, 0, color_of(0), CLEARED);
	use_buffer(buffer, COLOR_AT);
	indexed_rectangle(0);
	swap_picture();
	/* Make the bad write deterministic and avoid a data race in the test.
	   The reader has finished, but the game has yet to ask for the device. */
	port_second_wait();
	corners(buffer, 1, 1, color_of(1), CLEARED);
}

int main(int argc, char **argv)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	bool const paced = argc > 1 && !strcmp(argv[1], "pace");
	if (paced)
		parameters.FullScreen_PresentationInterval = 2;
	void *device = NULL;
	struct port_second_counts counts;
	unsigned long kept[2];
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&device);
	if (!device)
	{
		printf("FAIL second no device\n");
		return 1;
	}
	printf("backend %s\n", port_backend_name());
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	buffer = (corner_words *)port_video_alloc(BUFFER_CORNERS * sizeof(corner_words), PORT_VIDEO_PAGE);
	texture = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
	numbered = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, PALETTE_INDEX_FORMAT, D3DRTYPE_TEXTURE);
	D3DLOCKED_RECT locked;
	D3DTexture_LockRect(numbered, 0, &locked, NULL, 0);
	memset(locked.pBits, PALETTE_INDEX, SIDE * SIDE);
	D3DTexture_UnlockRect(numbered, 0);
	for (int i = 0; i < 2; i++)
	{
		texels[i] = (BYTE *)port_video_alloc(SIDE * SIDE * 4, PORT_VIDEO_PAGE);
		palettes[i] = (D3DCOLOR *)port_video_alloc(PORT_PALETTE_ENTRIES * sizeof(D3DCOLOR), PORT_VIDEO_PAGE);
		target_textures[i] = D3DDevice_CreateTexture2(SIDE, SIDE, 1, 1, 0, LINEAR_ARGB, D3DRTYPE_TEXTURE);
		target_surfaces[i] = D3DTexture_GetSurfaceLevel2(target_textures[i], 0);
	}
	char const *mode = getenv("HALO2_PORT_SECOND_THREAD");
	bool const requested = port_vulkan_on() && mode && *mode && strcmp(mode, "0");
	bool const queued = requested && port_second_ready();
	if (requested && !queued)
		printf("second thread unavailable\n");
	if (argc > 1 && requested && !queued)
		;   /* The extra runs exercise queued calls only. Still check release below. */
	else if (paced)
		paced_pictures();
	else if (argc > 1 && !strcmp(argv[1], "lost"))
		lost_picture();
	else if (argc > 1 && !strcmp(argv[1], "broken"))
		broken_picture();
	else
	{
		for (picture = 0; picture < PICTURES; picture++)
			rows_picture();
		states_picture();
		visibility_pictures();
		asking_picture();
		release_picture();
		rounded_picture();
		full_picture();
		next_tick(queued);
		bool const compare = port_vulkan_on() && (!queued || !strcmp(mode, "1"));
		if (compare)
			check("one picture at most behind the game, and the next tick beside the drawing", sixty_pictures(queued));
		else
		{
			begin_picture();
			swap_picture();
			check("only Vulkan can leave the swap with the reader", !!port_calls_away == queued);
		}
	}
	port_calls_finish();
	port_second_counts_get(&counts);
	port_calls_check_counts(kept);
	printf("queued %lu waits %lu full %lu most %lu\n", counts.calls, counts.waits, counts.full, counts.most);
	printf("kept %lu changed %lu\n", kept[0], kept[1]);
	for (int i = 0; i < 2; i++)
	{
		D3DResource_Release(target_surfaces[i]);
		D3DResource_Release(target_textures[i]);
	}
	D3DResource_Release(texture);
	D3DResource_Release(numbered);
	D3DResource_Release(back);
	D3DResource_Release(depth);
	bool const open = port_vulkan_on() && queued;
	D3DDevice_Clear(0, NULL, CLEAR_ALL, CLEARED, 1.0f, 0);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, 0);
	swap_picture();
	bool const pending = port_calls_away;
	D3DDevice_Release();
	check("release drains the final swap", pending == open && !port_calls_away);
	printf("done %d failures\n", test_failures);
	return test_end();
}
