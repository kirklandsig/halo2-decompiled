/* port/graphics/graphics_state.c: the headless device's state: the render
   and texture-stage state tables the game also reads and writes by name,
   the simple render states' method words, the shaders and their
   constants, the textures, palettes and indices set on the stages, the
   scissors, the stipple and the depth clip planes. A state set is kept,
   and read back where the game reads it.

   Each call says above it what its callers rely on. */

#define _GNU_SOURCE
#include <string.h>

#include "graphics.h"

/* the render state table: a dword per state, indexed by the render state
   (sprite_set_default_states clears D3DRS_ALPHATESTENABLE's entry itself); 0x100
   entries, room for every state the game names (the highest is 0x9f) */
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];

/* the texture state table: 32 dwords per stage, four stages
   (sprite_set_default_states clears stage 0's D3DTSS_COLORSIGN itself) */
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][32];

/* the dirty flags (sprite_set_default_states sets bit 0 after it changed stage 0's
   texture state itself) */
DWORD D3D__DirtyFlags;

/* the simple render states' method words, indexed by the render state
   (sprite_set_default_states passes D3DRS_ALPHATESTENABLE's entry, 0x40300, to
   D3DDevice_SetRenderState_Simple). The game shows that one entry; the
   others are the port's own: one word each (count 1 << 18), the method
   moving 4 bytes per state from that one, so that each names its state */
#define PORT_SIMPLE_METHOD(state) (0x300u + 4u * (DWORD)(state) - 4u * 0x3cu)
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
	/* round 375 (lane 7's find of its round 351): and the general stages'
	   constants. Where a draw has the pixel program of the draw before it,
	   shader_submit_changed_pixel_constants sends no program, but each constant that changed as a
	   state of its own: 10 and the stage for the first (the words at
	   + 0x144c, the definition's PSConstant0), 18 and the stage for the
	   second (+ 0x146c, PSConstant1). They go into the program the next
	   draw takes; left in the table alone, the draw kept the constants of
	   the draw before it */
	else if (state >= PORT_STATE_FIRST_CONSTANT && state < PORT_STATE_FIRST_CONSTANT + 8)
		port_graphics.pixel_shader_program.PSConstant0[state - PORT_STATE_FIRST_CONSTANT] = value;
	else if (state >= PORT_STATE_SECOND_CONSTANT && state < PORT_STATE_SECOND_CONSTANT + 8)
		port_graphics.pixel_shader_program.PSConstant1[state - PORT_STATE_SECOND_CONSTANT] = value;
}

/* D3DDevice_SetRenderState(state, value): 15 game files; render_device_initialize
   sets the start-up states (z enable 2, z write 1, z function 0x203, ...),
   and the game reads some back through D3DDevice_GetRenderState and the
   table itself. Stored in the table. */
PORT_GFX_EXPORT(D3DDevice_SetRenderState, "_D3DDevice_SetRenderState@8");
void WINAPI port_D3DDevice_SetRenderState(D3DRENDERSTATETYPE state, DWORD value)
{
	port_render_state_set((DWORD)state, value);
}

/* the out-of-line form (shader_state_apply_render_states): the same */
PORT_GFX_EXPORT(D3DDevice_SetRenderStateNotInline, "_D3DDevice_SetRenderStateNotInline@8");
void WINAPI port_D3DDevice_SetRenderStateNotInline(D3DRENDERSTATETYPE state, DWORD value)
{
	port_render_state_set((DWORD)state, value);
}

/* D3DDevice_GetRenderState(state, out): cloth_draw_pass, shader_apply_animated_render_states,
   shader_apply_input_render_states and hill_ring_draw read a state (the value written
   last) to save it or to test it. */
PORT_GFX_EXPORT(D3DDevice_GetRenderState, "_D3DDevice_GetRenderState@8");
void WINAPI port_D3DDevice_GetRenderState(D3DRENDERSTATETYPE state, DWORD *value)
{
	if (value)
		*value = (DWORD)state < PORT_RENDER_STATE_COUNT ? D3D__RenderState[state] : 0;
}

/* D3DDevice_SetRenderState_Simple(method word, value): sprite_set_default_states
   with D3DSIMPLERENDERSTATEENCODE[state]; it stores the table entry
   itself as well. The method word names the state (see the table). */
PORT_GFX_EXPORT(D3DDevice_SetRenderState_Simple, "_D3DDevice_SetRenderState_Simple@8");
void WINAPI port_D3DDevice_SetRenderState_Simple(DWORD method, DWORD value)
{
	DWORD address = method & 0x3ffff;
	if (address >= PORT_SIMPLE_METHOD(0) && (address - PORT_SIMPLE_METHOD(0)) % 4 == 0)
		port_render_state_set((address - PORT_SIMPLE_METHOD(0)) / 4, value);
}

/* the one render state the game sets through a call of its own: the z
   enable (fog_sheets_depth_begin, screen_transition_distort_begin) */
PORT_GFX_EXPORT(D3DDevice_SetRenderState_ZEnable, "_D3DDevice_SetRenderState_ZEnable@4");
void WINAPI port_D3DDevice_SetRenderState_ZEnable(DWORD value)
{
	port_render_state_set(D3DRS_ZENABLE, value);
}

/* D3DDevice_SetTextureStageState(stage, state, value) and its get: eight
   game files set a stage's address, filter and coordinate states (stages
   0 to 3: render_device_initialize sets each stage's coordinate index to its
   number); shader_apply_animated_sampler_states and shader_apply_input_sampler_states read one back. Stored in the table. */
PORT_GFX_EXPORT(D3DDevice_SetTextureStageState, "_D3DDevice_SetTextureStageState@12");
void WINAPI port_D3DDevice_SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD value)
{
	port_push_run();
	if (stage < PORT_TEXTURE_STAGES && (DWORD)state < 32)
		D3D__TextureState[stage][state] = value;
	if (port_passed_asked())
		port_passed_stage_state(stage, (DWORD)state, value);
}

PORT_GFX_EXPORT(D3DDevice_GetTextureStageState, "_D3DDevice_GetTextureStageState@12");
void WINAPI port_D3DDevice_GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD *value)
{
	if (value)
		*value = stage < PORT_TEXTURE_STAGES && (DWORD)state < 32 ? D3D__TextureState[stage][state] : 0;
}

/* D3DDevice_SetShaderConstantMode(mode): render_device_initialize, once, 0x11. */
PORT_GFX_EXPORT(D3DDevice_SetShaderConstantMode, "_D3DDevice_SetShaderConstantMode@4");
void WINAPI port_D3DDevice_SetShaderConstantMode(DWORD mode)
{
	port_graphics.shader_constant_mode = mode;
	if (mode != 0x11 && port_passed_asked())
		port_passed_other(PORT_PASSED_CONSTANT_MODE);
}

/* D3DDevice_SetPixelShader(handle): render_device_unbind_resources clears the pixel
   shader with 0 (the game's shaders go through
   D3DDevice_SetPixelShaderProgram). Kept; lane 7's round 348: and 0 is no
   pixel program from here on (before, the last program went on: a draw
   after it would have read the textures and constants of a program the
   game had taken away), once the words written so far are read. */
PORT_GFX_EXPORT(D3DDevice_SetPixelShader, "_D3DDevice_SetPixelShader@4");
void WINAPI port_D3DDevice_SetPixelShader(DWORD handle)
{
	port_push_run();
	port_graphics.pixel_shader = handle;
	if (!handle)
		port_graphics.has_pixel_shader_program = 0;
}

/* D3DDevice_SetPixelShaderProgram(definition): combiner_program_set,
   shader_state_apply_pixel_program, pixel_shader_apply and others pass a 0xf0-byte definition
   (often on their stack, or the shared g_render_pixel_shader_definition they fill again for the
   next draw), or null. Copied, so later changes to the caller's words do
   not reach the draws already made; its final combiner constants become
   the final combiner's (graphics_pixel.c runs the program per pixel). */
PORT_GFX_EXPORT(D3DDevice_SetPixelShaderProgram, "_D3DDevice_SetPixelShaderProgram@4");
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
   (render_projection_set_constants writes 4 at -96) */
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
PORT_GFX_EXPORT(D3DDevice_SetVertexShaderConstant, "_D3DDevice_SetVertexShaderConstant@12");
void WINAPI port_D3DDevice_SetVertexShaderConstant(int address, void const *data, DWORD count)
{
	port_vertex_constants_set(address, data, count);
}

PORT_GFX_EXPORT(D3DDevice_SetVertexShaderConstantFast, "_D3DDevice_SetVertexShaderConstantFast@12");
void WINAPI port_D3DDevice_SetVertexShaderConstantFast(int address, void const *data, DWORD count)
{
	port_vertex_constants_set(address, data, count);
}

/* D3DDevice_LoadVertexShaderProgram(program, address): vertex_shader_load
   loads a compiled program at address 0 (from the shader tags, or the
   game's built-in g_vertex_shader_builtin_code through vertex_shader_get_program); nothing read back. The
   pointer is kept, and the program's instructions go into the vertex
   stage's program memory (graphics_program.c). */
PORT_GFX_EXPORT(D3DDevice_LoadVertexShaderProgram, "_D3DDevice_LoadVertexShaderProgram@8");
void WINAPI port_D3DDevice_LoadVertexShaderProgram(DWORD const *program, DWORD address)
{
	port_push_run();
	port_draw_held_run();
	port_graphics.vertex_program = program;
	port_graphics.vertex_program_address = address;
	port_program_load(program, address);
}

/* D3DDevice_SelectVertexShaderDirect(attributes, address) and
   D3DDevice_SetVertexShaderInputDirect(attributes, streams, inputs):
   vertex_shader_apply passes its own buffers (the attribute table, which the
   inline arrays and the stream draws read, graphics_draw.c) and the
   address its last load used (field_84, set to 0 by vertex_shader_load). Kept;
   the address selects the program the vertex stage runs. */
PORT_GFX_EXPORT(D3DDevice_SelectVertexShaderDirect, "_D3DDevice_SelectVertexShaderDirect@8");
void WINAPI port_D3DDevice_SelectVertexShaderDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, DWORD address)
{
	port_push_run();
	port_draw_held_run();
	port_graphics.vertex_attributes = attributes;
	port_graphics.vertex_program_address = address;
	port_program_select(address);
	port_inline_attributes(attributes);
}

/* vertex_shader_apply passes the streams only when it has some (a count
   above 0, else NULL): s_shader_cache's 12-byte entries, the buffer word,
   the stride and the offset (vertex_stream_add). They are copied, since the
   game fills the same entries again for the next draw; the stream draws
   (graphics_draw.c) read the vertices through them. */
PORT_GFX_EXPORT(D3DDevice_SetVertexShaderInputDirect, "_D3DDevice_SetVertexShaderInputDirect@12");
void WINAPI port_D3DDevice_SetVertexShaderInputDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, UINT stream_count,
	D3DSTREAM_INPUT *streams)
{
	port_push_run();
	port_graphics.vertex_attributes = attributes;
	port_inline_attributes(attributes);
	if (streams && stream_count)
	{
		if (stream_count > 16)
			stream_count = 16;
		memcpy(port_graphics.streams, streams, (size_t)stream_count * 12);
		port_graphics.stream_count = stream_count;
	}
}

/* D3DDevice_SetStipple(pattern): the game passes one of its own patterns
   (opacity_mask_for_value's, g_reset_storage.layout.texture_masks's), which stay; kept. */
PORT_GFX_EXPORT(D3DDevice_SetStipple, "_D3DDevice_SetStipple@4");
void WINAPI port_D3DDevice_SetStipple(DWORD *pattern)
{
	port_graphics.stipple = pattern;
}

/* D3DDevice_SetScissors(count, exclusive, rectangles): every caller
   clears them (0, FALSE, null). Kept. */
PORT_GFX_EXPORT(D3DDevice_SetScissors, "_D3DDevice_SetScissors@12");
void WINAPI port_D3DDevice_SetScissors(DWORD count, BOOL exclusive, void const *rectangles)
{
	(void)rectangles;
	port_graphics.scissor_count = count;
	port_graphics.scissor_exclusive = exclusive;
	if (count && port_passed_asked())
		port_passed_other(PORT_PASSED_SCISSORS);
}

/* D3DDevice_SetDepthClipPlanes(near, far, flags): three game files pass
   g_render_near_depth and g_render_far_depth (scaled for the first person view) with the
   vertex program flag. Stored where the game's build stores them, at the
   device's +0x1c10 and +0x1c14 with the flag ORed into +0x1c18
   (depth_range_apply_parameters's inline form), once the words written before are read
   (lane 7's round 348: what they draw is cut by the planes before). */
PORT_GFX_EXPORT(D3DDevice_SetDepthClipPlanes, "_D3DDevice_SetDepthClipPlanes@12");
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

/* D3DDevice_SetTexture(stage, texture) and D3DDevice_SetPalette(stage,
   palette): stages 0 to 3 (texture_stages_apply and texture_stages_apply_all set
   textures; render_device_initialize sets g_palette_storage.palette on all four palettes,
   lightmap_palette_select and lightmap_palettes_load a map's); nothing read back. Kept,
   without a reference (the game keeps its own; one it releases while it
   is set stays until the stage gets another, port_resource_unset of
   graphics_resources.c); the pixel stage reads the texture's level 0 at
   each pixel, and a palette texture through the stage's palette
   (graphics_pixel.c). */
void port_resource_unset(void *header);
PORT_GFX_EXPORT(D3DDevice_SetTexture, "_D3DDevice_SetTexture@8");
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

PORT_GFX_EXPORT(D3DDevice_SetPalette, "_D3DDevice_SetPalette@8");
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

/* D3DDevice_SetIndices(indices, base): render_device_unbind_resources clears them (0, 0). */
PORT_GFX_EXPORT(D3DDevice_SetIndices, "_D3DDevice_SetIndices@8");
void WINAPI port_D3DDevice_SetIndices(struct D3DResource *indices, UINT base)
{
	port_graphics.indices = indices;
	port_graphics.index_base = base;
}
