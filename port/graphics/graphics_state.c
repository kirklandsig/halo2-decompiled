/* port/graphics/graphics_state.c keeps the graphics device's state and
   returns the values the game reads back.

   Start at port_render_state_set. It runs pending commands with the old
   state before it changes the render state table. Some state changes also
   update the constants that the next draw takes from the pixel program.

   The port exports the render and texture stage tables by name.
   This file supplies the method words for simple render states and
   handles shaders, their constants, vertex streams, textures, palettes,
   indices, scissors, stipple patterns and depth clip planes.

   The comments above the calls describe what their callers rely on. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics_vertex.h"
#include "graphics_shapes.h"
#include "graphics_passed.h"

/* the render state table: a dword per state, indexed by the render state
   (on the console sprite_set_default_states clears D3DRS_ALPHATESTENABLE's entry
   itself; the port's build of it goes by the calls alone); 0x100 entries, room for
   every state the game names (the highest is 0x9f) */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT] = {
	[D3DRS_LINEWIDTH] = 0x3f800000u   /* one pixel until the game sets a width */
};

/* the texture state table: 32 dwords per stage, four stages
   (on the console sprite_set_default_states clears stage 0's D3DTSS_COLORSIGN
   itself) */
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][PORT_TEXTURE_STATE_COUNT];

/* On the console sprite_set_default_states sets bit 0 when it changes stage 0.
   The port uses the state calls instead. Only device_test.cpp reads and writes this exported word. */
DWORD D3D__DirtyFlags;

/* the simple render states' method words, indexed by the render state
   (sprite_set_default_states passes D3DRS_ALPHATESTENABLE's entry, 0x40300, to
   D3DDevice_SetRenderState_Simple). The game shows that one entry; the
   others are the port's own: one word each (count 1 << 18), the method
   moving 4 bytes per state from that one, so that each names its state */
#define PORT_SIMPLE_METHOD_MASK 0x3ffffu    /* the low 18 bits, below the count in D3DPUSH_ENCODE */
#define PORT_SIMPLE_METHOD(state) (0x300u + 4u * (DWORD)(state) - 4u * D3DRS_ALPHATESTENABLE)
#define PORT_SIMPLE_ENTRY(state) D3DPUSH_ENCODE(PORT_SIMPLE_METHOD(state), 1)
#define PORT_SIMPLE_ROW(s) PORT_SIMPLE_ENTRY(s), PORT_SIMPLE_ENTRY(s + 1), PORT_SIMPLE_ENTRY(s + 2), \
	PORT_SIMPLE_ENTRY(s + 3), PORT_SIMPLE_ENTRY(s + 4), PORT_SIMPLE_ENTRY(s + 5), PORT_SIMPLE_ENTRY(s + 6), \
	PORT_SIMPLE_ENTRY(s + 7)
#define PORT_SIMPLE_ROWS(s) PORT_SIMPLE_ROW(s), PORT_SIMPLE_ROW(s + 8), PORT_SIMPLE_ROW(s + 16), PORT_SIMPLE_ROW(s + 24)
DWORD const D3DSIMPLERENDERSTATEENCODE[PORT_RENDER_STATE_COUNT] = {
	PORT_SIMPLE_ROWS(0x00), PORT_SIMPLE_ROWS(0x20), PORT_SIMPLE_ROWS(0x40), PORT_SIMPLE_ROWS(0x60),
	PORT_SIMPLE_ROWS(0x80), PORT_SIMPLE_ROWS(0xa0), PORT_SIMPLE_ROWS(0xc0), PORT_SIMPLE_ROWS(0xe0)
};

/* the general stages' two constants as states: shader_submit_changed_pixel_constants numbers them
   from 10 (the first, eight stages) and from 18 (the second) */
#define PORT_STATE_FIRST_CONSTANT 10
#define PORT_STATE_SECOND_CONSTANT 18

int port_simple_state(DWORD method)
{
	DWORD const address = method & PORT_SIMPLE_METHOD_MASK;
	return address >= PORT_SIMPLE_METHOD(0) && (address - PORT_SIMPLE_METHOD(0)) % 4 == 0 ?
		(int)((address - PORT_SIMPLE_METHOD(0)) / 4) : -1;
}

static void port_render_state_set(DWORD state, DWORD value)
{
	/* the words the game wrote before this call draw with the states
	   they had */
	port_push_run();
	if (state < PORT_RENDER_STATE_COUNT)
		D3D__RenderState[state] = value;
	if (port_passed_asked())
		port_passed_render_state(state, value);
	/* the final combiner's constants, when the game sets them as states
	   after the program (shader_submit_changed_pixel_constants) */
	if (state == D3DRS_PSFINALCOMBINERCONSTANT0)
		port_graphics.final_constants[0] = value;
	else if (state == D3DRS_PSFINALCOMBINERCONSTANT1)
		port_graphics.final_constants[1] = value;
	/* and the general stages' constants. Where a draw has the pixel program of the draw before
	   it, shader_submit_changed_pixel_constants sends no program, but each constant that changed
	   as a state of its own: 10 and the stage for the first (the words at + 0x144c, the
	   definition's PSConstant0), 18 and the stage for the second (+ 0x146c, PSConstant1). They go
	   into the program the next draw takes; left in the table alone, the draw kept the constants
	   of the draw before it */
	else if (state >= PORT_STATE_FIRST_CONSTANT && state < PORT_STATE_FIRST_CONSTANT + 8)
		port_graphics.pixel_shader_program.PSConstant0[state - PORT_STATE_FIRST_CONSTANT] = value;
	else if (state >= PORT_STATE_SECOND_CONSTANT && state < PORT_STATE_SECOND_CONSTANT + 8)
		port_graphics.pixel_shader_program.PSConstant1[state - PORT_STATE_SECOND_CONSTANT] = value;
}

/* D3DDevice_SetRenderState(state, value) is called directly in 15 game files.
   render_device_initialize sets the start-up states (z enable 2, z write 1, z function 0x203, ...),
   and the game reads some back through D3DDevice_GetRenderState.
   Stored in the table. */
PORT_GFX_CALL(D3DDevice_SetRenderState);
void WINAPI port_D3DDevice_SetRenderState(D3DRENDERSTATETYPE state, DWORD value)
{
	port_render_state_set((DWORD)state, value);
}

/* the out-of-line form (shader_state_apply_render_states): the same */
PORT_GFX_CALL(D3DDevice_SetRenderStateNotInline);
void WINAPI port_D3DDevice_SetRenderStateNotInline(D3DRENDERSTATETYPE state, DWORD value)
{
	port_render_state_set((DWORD)state, value);
}

/* D3DDevice_GetRenderState(state, out): cloth_draw_pass, shader_apply_animated_render_states,
   shader_apply_input_render_states and hill_ring_draw read a state (the value written
   last) to save it or to test it. */
PORT_GFX_CALL(D3DDevice_GetRenderState);
void WINAPI port_D3DDevice_GetRenderState(D3DRENDERSTATETYPE state, DWORD *value)
{
	if (value)
		*value = (DWORD)state < PORT_RENDER_STATE_COUNT ? D3D__RenderState[state] : 0;
}

/* D3DDevice_SetRenderState_Simple(method word, value): sprite_set_default_states
   with D3DSIMPLERENDERSTATEENCODE[state]; on the console it stores the
   table entry itself as well. The method word names the state (see the
   table). */
PORT_GFX_CALL(D3DDevice_SetRenderState_Simple);
void WINAPI port_D3DDevice_SetRenderState_Simple(DWORD method, DWORD value)
{
	int const state = port_simple_state(method);
	if (state >= 0)
		port_render_state_set((DWORD)state, value);
}

/* the one render state the game sets through a call of its own: the z
   enable (fog_sheets_depth_begin, screen_transition_distort_begin) */
PORT_GFX_CALL(D3DDevice_SetRenderState_ZEnable);
void WINAPI port_D3DDevice_SetRenderState_ZEnable(DWORD value)
{
	port_render_state_set(D3DRS_ZENABLE, value);
}

/* D3DDevice_SetTextureStageState(stage, state, value) and its get: four
   game files set a stage's address, filter and coordinate states (stages
   0 to 3: render_device_initialize sets each stage's coordinate index to its
   number); shader_apply_animated_sampler_states and shader_apply_input_sampler_states read one back. Stored in the table. */
PORT_GFX_CALL(D3DDevice_SetTextureStageState);
void WINAPI port_D3DDevice_SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD value)
{
	port_push_run();
	if (stage < PORT_TEXTURE_STAGES && (DWORD)state < PORT_TEXTURE_STATE_COUNT)
		D3D__TextureState[stage][state] = value;
	if (port_passed_asked())
		port_passed_stage_state(stage, (DWORD)state, value);
}

PORT_GFX_CALL(D3DDevice_GetTextureStageState);
void WINAPI port_D3DDevice_GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD *value)
{
	if (value)
		*value = stage < PORT_TEXTURE_STAGES && (DWORD)state < PORT_TEXTURE_STATE_COUNT ? D3D__TextureState[stage][state] : 0;
}

/* D3DDevice_SetShaderConstantMode leaves the device state unchanged.
   render_device_initialize calls it once with 0x11. When tracking is
   enabled, report any other mode. */
PORT_GFX_CALL(D3DDevice_SetShaderConstantMode);
void WINAPI port_D3DDevice_SetShaderConstantMode(DWORD mode)
{
	if (mode != (D3DSCM_192CONSTANTS | D3DSCM_NORESERVEDCONSTANTS) && port_passed_asked())
		port_passed_other(PORT_PASSED_CONSTANT_MODE);
}

/* D3DDevice_SetPixelShader(handle): render_device_unbind_resources clears the
   pixel shader with 0 (the game's shaders go through
   D3DDevice_SetPixelShaderProgram). Run pending commands before clearing the program. */
PORT_GFX_CALL(D3DDevice_SetPixelShader);
void WINAPI port_D3DDevice_SetPixelShader(DWORD handle)
{
	port_push_run();
	if (!handle)
		port_graphics.has_pixel_shader_program = 0;
}

/* D3DDevice_SetPixelShaderProgram copies the pixel program and its final
   combiner constants into the device. NULL disables the program.
   Pending commands run first.
   combiner_program_set, shader_state_apply_pixel_program, pixel_shader_apply
   and other callers supply a 0xf0-byte definition. They often use the stack
   or reuse g_render_pixel_shader_definition for the next draw. The copy
   keeps later changes from affecting earlier draws.
   In software, graphics_pixel_colors.c interprets the combiners for each pixel
   or the rasterizer uses a plan built once per draw. Vulkan generates a fragment shader. */
PORT_GFX_CALL(D3DDevice_SetPixelShaderProgram);
void WINAPI port_D3DDevice_SetPixelShaderProgram(D3DPIXELSHADERDEF const *program)
{
	port_push_run();
	port_graphics.has_pixel_shader_program = program != NULL;
	if (program)
	{
		port_graphics.pixel_shader_program = *program;
		port_graphics.final_constants[0] = program->PSFinalCombinerConstant0;
		port_graphics.final_constants[1] = program->PSFinalCombinerConstant1;
	}
}

/* the vertex shader constants: address -96 to 95, four floats each
   (render_projection_set_constants can write 4 at -96 when the depth scale changes) */
static void port_vertex_constants_set(int address, void const *data, DWORD count)
{
	DWORD i;
	if (!data)
		return;
	port_push_run();
	port_draw_held_run();
	for (i = 0; i < count; i++)
	{
		long slot = (long)address + 96 + (long)i;
		if (slot >= 0 && slot < PORT_VERTEX_CONSTANTS)
			memcpy(port_graphics.vertex_constants[slot], (float const *)data + 4 * i, 4 * sizeof(float));
	}
}

/* D3DDevice_SetVertexShaderConstant(address, data, count) and its fast
   form: count vectors of four floats, from the caller's stack or globals.
   Copied. */
PORT_GFX_CALL(D3DDevice_SetVertexShaderConstant);
void WINAPI port_D3DDevice_SetVertexShaderConstant(int address, void const *data, DWORD count)
{
	port_vertex_constants_set(address, data, count);
}

PORT_GFX_CALL(D3DDevice_SetVertexShaderConstantFast);
void WINAPI port_D3DDevice_SetVertexShaderConstantFast(int address, void const *data, DWORD count)
{
	port_vertex_constants_set(address, data, count);
}

/* D3DDevice_LoadVertexShaderProgram(program, address): vertex_shader_load loads a compiled program at
   address 0 (from the shader tags, or the game's built-in g_vertex_shader_builtin_code through
   vertex_shader_get_program); nothing read back. The program's instructions go into the vertex
   stage's program memory (graphics_program.c).
   The load and select calls also keep the supplied address just after the vertex constants.
   host/limits_test.c checks that a write past the last constant leaves that word intact. */
PORT_GFX_CALL(D3DDevice_LoadVertexShaderProgram);
void WINAPI port_D3DDevice_LoadVertexShaderProgram(DWORD const *program, DWORD address)
{
	port_push_run();
	port_draw_held_run();
	port_graphics.vertex_program_address = address;
	port_program_load(program, address);
}

/* D3DDevice_SelectVertexShaderDirect selects the vertex program at ADDRESS
   and sets its attribute table. D3DDevice_SetVertexShaderInputDirect
   also sets the table and can supply vertex streams.
   Both calls keep the table pointer they receive. NULL leaves the previous
   table in place. Keep the table valid while inline arrays and stream
   draws read it (graphics_push.c and graphics_streams.c). For queued
   draws graphics_calls.c copies changes before each draw.
   vertex_shader_apply supplies its own table and the address of its
   last load (program_start, set to 0 by vertex_shader_load). */
PORT_GFX_CALL(D3DDevice_SelectVertexShaderDirect);
void WINAPI port_D3DDevice_SelectVertexShaderDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, DWORD address)
{
	port_push_run();
	port_draw_held_run();
	port_graphics.vertex_program_address = address;
	port_program_select(address);
	port_inline_attributes(attributes);
}

/* vertex_shader_apply passes the streams only when it has some (a count
   above 0, else NULL): s_shader_cache's 12-byte entries, the buffer word,
   the stride and the offset (vertex_stream_add). They are copied, since the
   game fills the same entries again for the next draw; the stream draws
   (graphics_streams.c) read the vertices through them. A count of 0 leaves the old streams set. */
PORT_GFX_CALL(D3DDevice_SetVertexShaderInputDirect);
void WINAPI port_D3DDevice_SetVertexShaderInputDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, UINT stream_count,
	D3DSTREAM_INPUT *streams)
{
	port_push_run();
	port_inline_attributes(attributes);
	if (streams && stream_count)
	{
		UINT const room = sizeof(port_graphics.streams) / sizeof(port_graphics.streams[0]);
		if (stream_count > room)
			stream_count = room;
		memcpy(port_graphics.streams, streams, (size_t)stream_count * sizeof(port_graphics.streams[0]));
		port_graphics.stream_count = stream_count;
	}
}

/* D3DDevice_SetStipple keeps the pattern pointer it receives.
   Keep the pattern valid while the device uses it. For queued draws
   graphics_calls.c copies changes before each draw.
   The game supplies patterns from stipple_pattern_for_opacity
   or g_shader_input_state.stipple_patterns. */
PORT_GFX_CALL(D3DDevice_SetStipple);
void WINAPI port_D3DDevice_SetStipple(DWORD *pattern)
{
	port_push_run(); /* a draw that the game has written already keeps its pattern */
	port_graphics.stipple = pattern;
}

/* D3DDevice_SetScissors(count, exclusive, rectangles): every game caller
   clears them (0, FALSE, null). Count nonempty requests if HALO2_PORT_PASSED_OVER is on. */
PORT_GFX_CALL(D3DDevice_SetScissors);
void WINAPI port_D3DDevice_SetScissors(DWORD count, BOOL exclusive, void const *rectangles)
{
	(void)rectangles;
	(void)exclusive;
	if (count && port_passed_asked())
		port_passed_other(PORT_PASSED_SCISSORS);
}

/* D3DDevice_SetDepthClipPlanes(near, far, flags): three game files pass
   g_render_near_depth and g_render_far_depth (only the near depth is scaled for the first person view) with the
   vertex program flag. Stored where the game's build stores them, at the
   device's +0x1c10 and +0x1c14 with the flag ORed into +0x1c18
   (depth_range_apply_parameters's inline form), once the words written before are read. */
PORT_GFX_CALL(D3DDevice_SetDepthClipPlanes);
void WINAPI port_D3DDevice_SetDepthClipPlanes(float near_plane, float far_plane, DWORD flags)
{
	unsigned char *device = port_graphics.device;
	if (!device || !port_graphics.exists)
		return;
	port_push_run();
	memcpy(device + PORT_DEVICE_CLIP_NEAR, &near_plane, sizeof(float));
	memcpy(device + PORT_DEVICE_CLIP_FAR, &far_plane, sizeof(float));
	*(DWORD *)(device + PORT_DEVICE_CLIP_FLAGS) |= flags;
}

/* D3DDevice_SetTexture and D3DDevice_SetPalette bind a texture or palette
   to stage 0 through 3. The device keeps the pointer without taking a
   reference. The game reads neither binding back.
   If the game releases a device-created resource while it is bound, it
   stays alive. When a binding changes, port_resource_unset in graphics_resources.c
   can free the old resource if no reference or binding remains and it is
   not a frame buffer.
   texture_stages_apply and texture_stages_apply_all set the textures.
   render_device_initialize and lightmap_palettes_load set
   g_default_palette.palette on all four stages. lightmap_palette_select
   sets a map's palette.
   graphics_texel_reads.c reads the texture at the pixel's level of detail.
   For a texture with a palette, it uses the palette bound to that stage. */
PORT_GFX_CALL(D3DDevice_SetTexture);
void WINAPI port_D3DDevice_SetTexture(DWORD stage, struct D3DBaseTexture *texture)
{
	port_push_run();
	if (stage < PORT_TEXTURE_STAGES && port_graphics.textures[stage] != texture)
	{
		void *before = port_graphics.textures[stage];
		port_graphics.textures[stage] = texture;
		port_resource_unset(before);
	}
}

PORT_GFX_CALL(D3DDevice_SetPalette);
void WINAPI port_D3DDevice_SetPalette(DWORD stage, struct D3DPalette *palette)
{
	port_push_run();
	if (stage < PORT_TEXTURE_STAGES && port_graphics.palettes[stage] != palette)
	{
		void *before = port_graphics.palettes[stage];
		port_graphics.palettes[stage] = palette;
		port_resource_unset(before);
	}
}

/* D3DDevice_SetIndices(indices, base): render_device_unbind_resources clears them (0, 0).
   Indexed draws use the base but supply their own indices. */
PORT_GFX_CALL(D3DDevice_SetIndices);
void WINAPI port_D3DDevice_SetIndices(struct D3DResource *indices, UINT base)
{
	(void)indices;
	port_graphics.index_base = base;
}
