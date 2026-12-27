/* port/graphics/levels_test.h: builds and draws the test levels for levels_test.cpp and room_test.cpp.
   Start with build. It writes the tag tables in the game's layout in device memory.
   level_there sets the game's pointers to those tables or clears them while a level loads.
   frame draws the materials and returns a hash of the picture.

   Follow one material through build_material and material_draw. Both use the same rules for
   its program, render states and textures. The backend reads the tables to prepare for the draws.

   Only one file in each program may include this header. It defines the game's pointers to
   loaded tags in place of the weak definitions in graphics_level.c. */
#ifndef PORT_GRAPHICS_LEVELS_TEST_H
#define PORT_GRAPHICS_LEVELS_TEST_H

#include "test_drawing.h"

enum
{
	WIDTH = 640, HEIGHT = 480
};

struct s_tag_instance;
struct s_lightmap_tag_view;
struct s_structure_bsp_tag;
struct s_loaded_scenario;
s_tag_instance *g_tag_instances;                   /* the table of loaded tags */
s_lightmap_tag_view *g_level_baked_lighting;          /* the level's light map */
s_structure_bsp_tag *g_loaded_level_section;                  /* the level's structure */
s_loaded_scenario *g_scenario;         /* the level itself */
unsigned char *g_render_globals_definition;                    /* the globals' bitmaps */

typedef struct port_vulkan_level_counts level_counts;

static void *g_device;
static D3DSurface *back, *depth;
/* the materials' three bitmaps as the game has them in memory: one with a
   level alone; one with six; and the small one the game draws the second
   with until all of it has been read from the disk */
static D3DTexture *pictures[3];
static DWORD g_pixels[WIDTH * HEIGHT];

static int start(void)
{
	D3DPRESENT_PARAMETERS parameters = present_parameters(WIDTH, HEIGHT);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameters, (D3DDevice **)&g_device);
	if (!g_device)
	{
		printf("FAIL no device\n");
		return 0;
	}
	D3DDevice_GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
	D3DDevice_GetDepthStencilSurface(&depth);
	D3DDevice_SetRenderTarget(back, depth);
	load_own_program(texture_program, 1);
	set_window_constants(WIDTH, HEIGHT, DEPTH_STEPS);
	for (int i = 0; i < 3; i++)
	{
		int const side = i == 2 ? 8 : 32, levels = i == 1 ? 6 : 1;
		pictures[i] = D3DDevice_CreateTexture2(side, side, 1, levels, 0, D3DFMT_A8R8G8B8, D3DRTYPE_TEXTURE);
		for (int level = 0; level < levels; level++)
		{
			D3DLOCKED_RECT r;
			int const texels = (side >> level) * (side >> level);
			D3DTexture_LockRect(pictures[i], level, &r, NULL, 0);
			for (int k = 0; k < texels; k++)
				((DWORD *)r.pBits)[k] = i ? 0xff000000 | (DWORD)(k * 40503 + level * 0x283c50 + i * 0x101010) % 0xffffff : 0xff806040;
			D3DTexture_UnlockRect(pictures[i], level);
		}
	}
	return 1;
}

/* ---- a level's materials ---- */

enum { MATERIALS = 24, RECORD = 0x132, TEXTURE_SLOT = 7 };

/* Write the RGB inputs, RGB outputs, alpha inputs and alpha outputs of one
   combiner step, in that order. The level and material numbers determine
   how the first step maps its inputs, so the programs differ. */
static void material_step(int level, int m, int step, DWORD out[4])
{
	int const which = level * MATERIALS + m;
	DWORD const a = 4u | (DWORD)(which & 7) << 5, b = 8u | (DWORD)(which >> 3 & 7) << 5, c = 4u | (DWORD)(which >> 6 & 7) << 5;
	if (step == 0)
	{
		/* r0 = the mapped color by the mapped texture, plus the color mapped separately */
		out[0] = a << 24 | b << 16 | c << 8 | 0x20u;
		out[1] = 0xcu << 8 | (m & 1 ? 0x10000u : 0);
		out[2] = 0x14u << 24 | 0x18u << 16;
		out[3] = 0xcu << 8;
		return;
	}
	/* r0 = r0 by one, plus the color or the texture by constant 1 */
	out[0] = 0xcu << 24 | 0x20u << 16 | (DWORD)(step == 1 ? 4 : 8) << 8 | 2u;
	out[1] = 0xcu << 8;
	out[2] = 0x1cu << 24 | 0x30u << 16;
	out[3] = 0xcu << 8;
}

/* a material's bitmap, and how its stage reads it: the filters (the
   smaller one's, the larger one's, the one between levels), the address
   mode, and the most reads along a slant for the anisotropic filter */
enum { ANISOTROPIC_FILTER = 3 };
struct stage_kind { int bitmap; DWORD smaller, larger, between, address, most; };
static stage_kind const kinds[4] = {
	{ 0, D3DTEXF_POINT, D3DTEXF_POINT, D3DTEXF_NONE, D3DTADDRESS_CLAMP, 0 },
	{ 1, D3DTEXF_POINT, D3DTEXF_POINT, D3DTEXF_NONE, D3DTADDRESS_WRAP, 0 },
	{ 1, ANISOTROPIC_FILTER, D3DTEXF_LINEAR, D3DTEXF_LINEAR, D3DTADDRESS_WRAP, 4 },
	{ 1, D3DTEXF_LINEAR, D3DTEXF_POINT, D3DTEXF_POINT, D3DTADDRESS_WRAP, 0 }
};

/* Returns true for the last four materials, whose programs have two parts
   of one step each. The material selects the first part's block. The second
   part has two possible blocks, so the backend tries both. */
static bool of_parts(int m) { return m >= MATERIALS - 4; }

static void material_program(int level, int m, int way, D3DPIXELSHADERDEF *p)
{
	int const steps = of_parts(m) ? 2 : 1;
	memset(p, 0, sizeof(*p));
	p->PSTextureModes = 1;
	p->PSCombinerCount = 0x11100 | steps;
	for (int i = 0; i < steps; i++)
	{
		DWORD v[4];
		material_step(level, m, i ? 1 + way : 0, v);
		p->PSRGBInputs[i] = v[0];
		p->PSRGBOutputs[i] = v[1];
		p->PSAlphaInputs[i] = v[2];
		p->PSAlphaOutputs[i] = v[3];
	}
	p->PSFinalCombinerInputsABCD = 0xc;
	/* (with no last part of its own a program from parts has an alpha of one) */
	p->PSFinalCombinerInputsEFG = of_parts(m) ? 0x2000 : 0x1c00;
}

/* the render states a pass has of its own, five bytes each in its table */
struct own_state { DWORD state, value; };
static int material_states(int m, own_state out[5])
{
	int n = 0;
	own_state const fog = { D3DRS_FOGENABLE, 0 };
	out[n++] = fog;
	if (m % 3 == 1)
	{
		own_state const blend[3] = {
			{ D3DRS_ALPHABLENDENABLE, 1 },
			{ D3DRS_SRCBLEND, D3DBLEND_SRCALPHA },
			{ D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA }
		};
		for (int i = 0; i < 3; i++)
			out[n++] = blend[i];
	}
	if (m % 3 == 2)
	{
		own_state const no_write = { D3DRS_ZWRITEENABLE, 0 };
		out[n++] = no_write;
	}
	return n;
}

static DWORD base;                          /* the level's tables */
static DWORD at;
static BYTE *place(DWORD address) { return (BYTE *)address; }
static void word_at(DWORD address, DWORD value) { memcpy(place(address), &value, 2); }
static void dword_at(DWORD address, DWORD value) { memcpy(place(address), &value, 4); }
static DWORD take(DWORD bytes)
{
	DWORD const here = at;
	at += (bytes + 15) & ~15u;
	return here;
}
/* a table: how many and where */
static void table_at(DWORD address, DWORD count, DWORD where)
{
	dword_at(address, count);
	dword_at(address + 4, where);
}

/* Pack a table range as port_level_range_of reads it. */
static DWORD range_of(DWORD first, DWORD count)
{
	enum { FIRST_INDEX_BITS = 9 };
	return first | count << FIRST_INDEX_BITS;
}

static DWORD handle_of(DWORD i) { return 0xe1740000u | i; }
static void tag_at(DWORD tags, DWORD i, DWORD group, DWORD data)
{
	dword_at(tags + i * 16, group);
	dword_at(tags + i * 16 + 4, handle_of(i));
	dword_at(tags + i * 16 + 8, data);
	dword_at(tags + i * 16 + 12, 0);
}

enum { TAG_BITMAP, TAG_LEVELS, TAG_MATERIALS };         /* (three tags a material after the two bitmaps) */
enum { ROOM = 256 * 1024 };

/* the two bitmaps: 32 by 32, eight bits a channel, the second with five smaller levels */
static void build_bitmaps(DWORD tags)
{
	for (int i = 0; i < 2; i++)
	{
		DWORD const bitmap = take(0x4c), one = take(0x74);
		table_at(bitmap + 0x44, 1, one);
		word_at(one + 4, 32);
		word_at(one + 6, 32);
		place(one + 8)[0] = 1;
		word_at(one + 0xc, 11);
		word_at(one + 0x14, i * 5);
		tag_at(tags, TAG_BITMAP + i, 0x6269746d, bitmap);
	}
}

/* Build the pass's program as two parts in its record and tables.
   Each part has two alternative blocks of one step each. The material
   selects one block of the first part. It leaves the second choice open,
   so the backend tries both blocks of the second part. */
static void build_parts(int level, int m, DWORD record, DWORD tables)
{
	enum { FIRST_MATERIAL_SWITCH = 4, EXTERNAL_SWITCH = 1 };
	enum { PART_BYTES = 4, BLOCK_BYTES = 6, STEP_BYTES = 32 };
	DWORD const parts = take(2 * PART_BYTES), blocks = take(4 * BLOCK_BYTES), steps = take(4 * STEP_BYTES);
	dword_at(record + 0xde, 1);     /* the stages' modes */
	word_at(record + 0xf6, range_of(0, 2));
	table_at(tables + 0x20, 2, parts);
	word_at(parts, FIRST_MATERIAL_SWITCH);
	word_at(parts + 2, range_of(0, 2));
	word_at(parts + PART_BYTES, EXTERNAL_SWITCH);
	word_at(parts + PART_BYTES + 2, range_of(2, 2));
	table_at(tables + 0x28, 4, blocks);
	table_at(tables + 0x30, 4, steps);
	for (int k = 0; k < 4; k++)
	{
		DWORD v[4];
		material_step(level, m, k < 2 ? 0 : k - 1, v);
		if (k < 2 && k != (m & 1))
			v[0] ^= 0x20;
		for (int i = 0; i < 4; i++)
			dword_at(steps + k * STEP_BYTES + i * 4, v[i]);
		word_at(blocks + k * BLOCK_BYTES + 4, range_of(k, 1));
	}
}

/* material M's pass and its one implementation */
static void build_pass(int level, int m, DWORD pass, DWORD tables, DWORD record, DWORD reads, DWORD states, DWORD stages)
{
	own_state own[5];
	int const count = material_states(m, own);
	stage_kind const &kind = kinds[m % 4];
	dword_at(pass + 0x20, tables);
	table_at(tables, 1, record);
	table_at(tables + 8, 1, reads);
	place(reads)[0] = TEXTURE_SLOT;
	table_at(tables + 0x10, count, states);
	for (int i = 0; i < count; i++)
	{
		place(states + i * 5)[0] = (BYTE)own[i].state;
		dword_at(states + i * 5 + 1, own[i].value);
	}
	table_at(tables + 0x18, 1, stages);
	place(stages)[0] = (BYTE)(kind.smaller << 4);
	place(stages)[1] = (BYTE)(kind.larger | kind.between << 4);
	place(stages)[3] = (BYTE)kind.most;
	place(stages)[4] = place(stages)[5] = place(stages)[6] = (BYTE)kind.address;
	word_at(record, range_of(0, 1));
	word_at(record + 2, range_of(0, count));
	word_at(record + 4, range_of(0, 1));
	if (of_parts(m))
		build_parts(level, m, record, tables);
	else
	{
		D3DPIXELSHADERDEF program;
		material_program(level, m, 0, &program);
		memcpy(place(record + 6), &program, sizeof(program));
	}
}

/* material M: the material, its template and its pass, a tag each */
static void build_material(int level, int m, DWORD tags)
{
	DWORD const mine = TAG_MATERIALS + 3 * m;
	DWORD const material = take(0x4c), parameters = take(0x40), bitmaps = take(12);
	DWORD const material_template = take(0x60), template_tables = take(0x28),
		lods = take(10), layers = take(4), passes = take(10), layouts = take(6), places = take(4), pass = take(0x24),
		tables = take(0x38), record = take(RECORD), reads = take(4), states = take(5 * 5), stages = take(0x18);
	/* its parameters, and which of the first part's ways it is */
	dword_at(material + 0x24, parameters);
	word_at(material + 0x3e, m & 1);
	word_at(material + 0x40, 0);
	tag_at(tags, mine, 0x73686164, material);
	dword_at(parameters, handle_of(mine + 1));
	table_at(parameters + 4, 1, bitmaps);
	dword_at(bitmaps, handle_of(TAG_BITMAP + kinds[m % 4].bitmap));
	/* its template: one level of detail. The pass is in layer 0,
	   or in layer 1 for the materials drawn with the stencil */
	dword_at(material_template + 0x5c, template_tables);
	tag_at(tags, mine + 1, 0x7374656d, material_template);
	table_at(template_tables, 1, lods);
	word_at(lods, range_of(0, m % 8 ? 1 : 2));
	table_at(template_tables + 8, 2, layers);
	word_at(layers + (m % 8 ? 0 : 2), range_of(0, 1));
	table_at(template_tables + 0x10, 1, passes);
	dword_at(passes + 4, handle_of(mine + 2));
	word_at(passes + 8, range_of(0, 1));
	table_at(template_tables + 0x18, 1, layouts);
	word_at(layouts, range_of(0, 1));
	table_at(template_tables + 0x20, 1, places);
	place(places)[0] = TEXTURE_SLOT;
	tag_at(tags, mine + 2, 0x73706173, pass);
	build_pass(level, m, pass, tables, record, reads, states, stages);
}

/* level LEVEL's tables replace the previous level's. Returns the tag table
   (past its end no entry has its own number) */
static DWORD build(int level)
{
	DWORD tags;
	memset(place(base), 0, ROOM);
	at = base;
	tags = take((TAG_MATERIALS + 3 * MATERIALS + 1) * 16);
	build_bitmaps(tags);
	for (int m = 0; m < MATERIALS; m++)
		build_material(level, m, tags);
	return tags;
}

/* the game's pointers to a level, or none of them. Even with no level,
   write its kind in the word at base + ROOM + 32 */
static int level_kind;
static void level_there(DWORD tags)
{
	word_at(base + ROOM + 16 + 0x10, level_kind);
	g_tag_instances = (s_tag_instance *)tags;
	g_loaded_level_section = (s_structure_bsp_tag *)(tags ? base + ROOM : 0);
	g_scenario = (s_loaded_scenario *)(tags ? base + ROOM + 16 : 0);
}

/* ---- drawing ---- */

static void clear_all(DWORD color)
{
	set_viewport(0, 0, WIDTH, HEIGHT);
	D3DDevice_Clear(0, NULL, 0xf3, color, 1.0f, 0);
}

struct cell_corners { float x[4], y[4]; };

/* Return the four corners clockwise from the top left, leaving an eight-pixel gap between cells. */
static inline __attribute__((always_inline)) cell_corners corners_of_cell(int cell)
{
	float const x = (float)(cell % 8 * 80), y = (float)(cell / 8 * 120);
	return { { x, x + 72, x + 72, x }, { y, y, y + 112, y + 112 } };
}

/* Draw one material as a rectangle in its cell. Set the states common to all passes first,
   then the pass's own states. When small is set, use the small bitmap in place of the
   six-level bitmap to simulate loading the full bitmap from disk. */
static void material_draw(int level, int m, int way, int cell, int small)
{
	stage_kind const &kind = kinds[m % 4];
	D3DPIXELSHADERDEF program;
	own_state own[5];
	int const count = material_states(m, own), stencil = m % 8 == 0;
	cell_corners const corners = corners_of_cell(cell);
	D3DDevice_SetRenderState(D3DRS_ZENABLE, D3DZB_USEW);
	D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, 1);
	D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
	D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
	D3DDevice_SetRenderState(D3DRS_SOLIDOFFSETENABLE, 0);
	D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
	D3DDevice_SetRenderState(D3DRS_STENCILENABLE, stencil);
	if (stencil)
	{
		D3DDevice_SetRenderState(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		D3DDevice_SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		D3DDevice_SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		D3DDevice_SetRenderState(D3DRS_STENCILREF, 1);
		D3DDevice_SetRenderState(D3DRS_STENCILMASK, 255);
		D3DDevice_SetRenderState(D3DRS_STENCILWRITEMASK, 255);
	}
	for (int i = 0; i < count; i++)
		D3DDevice_SetRenderState((D3DRENDERSTATETYPE)own[i].state, own[i].value);
	D3DDevice_SetTexture(0, pictures[kind.bitmap && small ? 2 : kind.bitmap]);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSU, kind.address);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSV, kind.address);
	D3DDevice_SetTextureStageState(0, D3DTSS_ADDRESSW, kind.address);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAGFILTER, kind.larger);
	D3DDevice_SetTextureStageState(0, D3DTSS_MINFILTER, kind.smaller);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPFILTER, kind.between);
	D3DDevice_SetTextureStageState(0, D3DTSS_MIPMAPLODBIAS, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXMIPLEVEL, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_MAXANISOTROPY, kind.most);
	D3DDevice_SetTextureStageState(0, D3DTSS_COLORSIGN, 0);
	D3DDevice_SetTextureStageState(0, D3DTSS_ALPHAKILL, 0);
	material_program(level, m, way, &program);
	D3DDevice_SetPixelShaderProgram(&program);
	D3DDevice_Begin(D3DPT_QUADLIST);
	for (int i = 0; i < 4; i++)
	{
		/* (smaller across than down, so that levels come into it) */
		D3DDevice_SetVertexData4f(2, i == 1 || i == 2 ? 7.0f : 0.0f, i >= 2 ? 3.0f : 0.0f, 0.0f, 1.0f);
		D3DDevice_SetVertexDataColor(9, 0xffc08050);
		D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, (corners.x[i] - 320.0f) / 320.0f, (240.0f - corners.y[i]) / 240.0f, 0.5f, 1.0f);
	}
	D3DDevice_End();
}

static void level_draw(int level, int small)
{
	int cell = 0;
	for (int m = 0; m < MATERIALS; m++)
	{
		material_draw(level, m, 0, cell++, small);
		if (of_parts(m))
			material_draw(level, m, 1, cell++, small);
	}
}

/* Hash the RGB channels of the last picture read back, ignoring alpha. */
static DWORD hash_level_pixels(void)
{
	DWORD hash = 2166136261u;
	for (DWORD i = 0; i < WIDTH * HEIGHT; i++)
		hash = (hash ^ (g_pixels[i] & 0xffffff)) * 16777619u;
	return hash;
}

/* a frame of the level, and its picture's hash */
static DWORD frame(int level, int small)
{
	clear_all(0xff203040);
	level_draw(level, small);
	port_backend_read_back_buffer((unsigned char *)g_pixels, sizeof(g_pixels));
	D3DDevice_Swap(0);
	return hash_level_pixels();
}

#endif
