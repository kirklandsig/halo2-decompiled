/* port/graphics/graphics_pixel.c draws one pixel at a time in software.
   Start with port_pixel_begin, which gathers the draw's state.
   port_pixel_triangle sets the triangle's texture levels. When the levels
   vary across the triangle, port_pixel_lods_at calculates them at each pixel.
   port_pixel_shade runs the four texture stages, including the dot products
   and the water effect. graphics_texel_reads.c reads the textures and
   graphics_pixel_colour.c runs the color program.
   port_pixel_finish tests alpha and blends the color with the target pixel.
   This file also compares depth and stencil values. The rasterizer
   interpolates the depth (graphics_raster.c).

   graphics_plan.c and the files it names run the same steps for several
   pixels at once. The checks compare their results with this path.
   Draws the backend declines come here too (graphics_target_draw.c).
   The backend's shaders use the same arithmetic (graphics_shader_*.c).

   What the game's code shows:
   - Blending: render_state_set_blend_mode's tables give the source factor (g_render_blend_source_factor_table),
     the destination factor (g_render_blend_destination_factor_table) and the operation (g_render_blend_operation_table) of
     each blend mode; mode 0, the text's, is the source alpha, one minus
     the source alpha, added. The values are the public OpenGL
     specification's numbers for those factors and operations, which the
     graphics unit takes as they are.
   - The texture modes: fullscreen_passes.cpp's own program (PSTextureModes
     0x2621, PSDotMapping 0x11) reads a flat texture on stage 0, takes a
     dot product on stage 1 (mode 17) and reads stage 2 at two dot
     products (mode 9), both mapping the texel as signed values (mapping
     1: the flat normal the game clears a normal map's target to,
     0x8080ff, is then 0, 0, 1). So the modes are 5 bits a stage and the
     mappings 4 bits a stage from stage 1. The game's map programs use
     the cube map mode (3) and the reflection modes (11 and 12) with it.
   - The stencil test: render_state_set_stencil_mode's modes (always or equal or not
     equal to a reference through a mask, keep or replace, a write mask)
     and render_queue.cpp's (always, replace).

   The meaning of the texture modes and dot mappings and the reflection modes'
   arithmetic follow the public, open-source descriptions of the graphics unit and
   the public texture shader specification, said here in the port's own words; every
   value above agrees with them. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_plan.h"

/* ---- the draw's state ---- */

/* the device's near and far clip planes as the depth test reads them
   (port_pixel_begin below: depth_range_apply_parameters sets them); 1 when they are a
   pair it takes (the far one past the near one, the near one not below 0),
   0 when it keeps its own (no near plane, the largest depth word as the
   far one) */
static int port_pixel_clip_planes(float *near_plane, float *far_plane)
{
	if (!port_graphics.device)
		return 0;
	memcpy(near_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_NEAR, sizeof(float));
	memcpy(far_plane, (unsigned char const *)port_graphics.device + PORT_DEVICE_CLIP_FAR, sizeof(float));
	return *far_plane > *near_plane && *near_plane >= 0.0f;
}

/* whether a stage's mode reads a texel (0 none, 4 the coordinates
   themselves, 17 a dot product alone) */
static int port_pixel_mode_reads(DWORD mode)
{
	return (mode >= 1 && mode <= 3) || mode == 6 || mode == 9 || mode == 11 || mode == 12;
}

/* a stage of the draw's program: how it reads its texture, and the sampler for
   that; a mode the pixel stage does not know reads 0 */
static void port_pixel_begin_stage(struct port_pixel_state *state, DWORD stage)
{
	DWORD mode = (state->definition.PSTextureModes >> (5 * stage)) & 31;
	int known = 1;
	state->texture_modes[stage] = mode;
	/* the mapping of the texel a dot-product mode reads: 4 bits a stage from
	   stage 1 (fullscreen_passes.cpp's 0x11: stages 1 and 2); the
	   stage it reads: stage 2's choice in bits 16 to 19 and stage 3's in bits
	   20 to 23 of PSInputTexture, stage 1 always stage 0 */
	state->dot_mappings[stage] = stage ? (state->definition.PSDotMapping >> (4 * (stage - 1))) & 7 : 0;
	state->input_textures[stage] = stage == 2 ? (state->definition.PSInputTexture >> 16) & 15 :
		stage == 3 ? (state->definition.PSInputTexture >> 20) & 15 : 0;
	if (state->input_textures[stage] >= stage)
		state->input_textures[stage] = 0;
	switch (mode)
	{
	case 0: case 4:
		break;
	case 1:
		port_sampler_setup(stage, &state->samplers[stage], 0);
		break;
	case 2:
		/* a volume at the stage's three coordinates: the public descriptions of
		   the graphics unit's texture modes give 2 for it, between the flat
		   texture's 1 and the cube map's 3 */
		port_sampler_setup(stage, &state->samplers[stage], 2);
		break;
	case 3:
		port_sampler_setup(stage, &state->samplers[stage], 1);
		break;
	case 6:
		/* a flat texture at the stage's own place moved by what an earlier
		   stage read (the part headed "the water") */
		known = stage >= 1;
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 0);
		break;
	case 17:
		/* a dot product alone: stages 1 and 2 */
		known = stage == 1 || stage == 2;
		break;
	case 9:
		/* a flat texture at two dot products: stage 2 after a dot product on
		   stage 1 (fullscreen_passes.cpp's 0x2621) */
		known = stage == 2 && state->texture_modes[1] == 17;
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 0);
		break;
	case 11:
		/* a cube map at three dot products: stage 2, between a dot product on
		   stage 1 and stage 3's */
		known = stage == 2 && state->texture_modes[1] == 17;
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 1);
		break;
	case 12:
		/* a cube map at the reflection of the eye: stage 3 after dot products
		   on stages 1 and 2 */
		known = stage == 3 && state->texture_modes[1] == 17 &&
			(state->texture_modes[2] == 17 || state->texture_modes[2] == 11);
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], 1);
		break;
	default:
		known = 0;
		break;
	}
	if (!known)
	{
		port_pixel_unread.modes[mode]++;
		state->texture_modes[stage] = 0;
		port_pixel_counts.texture_modes_unknown++;
		port_pixel_note("graphics: a pixel program's texture mode the pixel stage does not run yet: "
			"counted, read as 0");
	}
}

/* Returns 1 if a general combiner stage reads the fog register (3) in
   its color or alpha inputs, or if the final combiner reads it.
   port_pixel_begin checks that fog is on and counts these draws.
   The game enables fog at startup in render_device.cpp and sets no fog
   table mode, range or density. The vertex program supplies the fog
   factor. The pixel stage interpolates it across the triangle and
   clamps it to 0 through 1 for the fog register's alpha. */
static int port_pixel_reads_fog(D3DPIXELSHADERDEF const *definition)
{
	DWORD count = definition->PSCombinerCount & 0xff, i, shift;
	for (i = 0; i < count && i < 8; i++)
		for (shift = 0; shift < 32; shift += 8)
			if (((definition->PSRGBInputs[i] >> shift) & 15) == 3 ||
				((definition->PSAlphaInputs[i] >> shift) & 15) == 3)
				return 1;
	for (shift = 0; shift < 32; shift += 8)
		if (((definition->PSFinalCombinerInputsABCD >> shift) & 15) == 3 ||
			(shift && ((definition->PSFinalCombinerInputsEFG >> shift) & 15) == 3))
			return 1;
	return 0;
}

/* a stage's alpha kill (D3DTSS_ALPHAKILL 4): a pixel whose texel's alpha is 0
   is left out, whatever the mode the stage reads it by: 0 as the byte nearest
   to it, after the filter, so half a step of a byte either way (public tests
   on the console's hardware draw every texel but the byte 0, and leave out the
   filtered ones nearest to it). The game's draws with it on that write no
   colour (the light passes' casters into the shadow map) have no alpha test of
   their own, so theirs is the test: one combiner whose alpha is the texel's,
   kept above 0, which every form of the stage runs. For the others,
   port_pixel_shade answers 0 for the pixel, and the spans and shaders
   leave it out too */
static void port_pixel_begin_kill(struct port_pixel_state *state)
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (D3D__TextureState[stage][D3DTSS_ALPHAKILL] == 4 && state->samplers[stage].on &&
			port_pixel_mode_reads(state->texture_modes[stage]))
			state->kill |= 1u << stage;
	if (!state->kill || (state->kill & (state->kill - 1)) || state->alpha_test || D3D__RenderState[D3DRS_COLORWRITEENABLE])
		return;
	stage = (DWORD)__builtin_ctz(state->kill);
	state->definition.PSCombinerCount = (state->definition.PSCombinerCount & ~0xffu) | 1;
	state->definition.PSRGBInputs[0] = state->definition.PSAlphaInputs[0] = 0;
	state->definition.PSRGBOutputs[0] = state->definition.PSAlphaOutputs[0] = 0;
	state->definition.PSFinalCombinerInputsABCD = 0;
	state->definition.PSFinalCombinerInputsEFG = (0x10 | (8 + stage)) << 8;
	state->fog = 0;
	state->alpha_test = 1;
	state->alpha_function = D3DCMP_GREATER;
	state->alpha_reference = 0;
	state->kill = 0;
}

/* the depth offset. The light passes that draw the casters into the shadow map
   turn it on with the depth test on z (shadow_map_states_begin:
   D3DRS_SOLIDOFFSETENABLE 1, the offset 550.0 and the slope 2.0, both floats
   in the state's word) and off after them (shadow_map_states_end). Each
   triangle's depth moves by the offset plus the slope times the largest change
   of its depth across one pixel, in the depth word's steps, before it is
   tested and written: the casters' depths lie a little further from the light
   than the surfaces themselves, so a surface that reads the map is not in its
   own shadow. With the depth test on w the pass that draws what is laid on a
   surface sets it (decal_layer_set_render_state: for every mode but 6 the
   depth test on w, less or equal, not written, and the offset on at -200.0
   with the slope 0.0): a mark lies in its surface's own plane, its depth
   worked out from other triangles than the surface's and so a last bit apart
   from it at every other pixel, and the offset brings it 200 steps of the
   depth word nearer, before the surface everywhere. There the depth word is
   the pixel's w, and the offset is added to that w as it is tested and written
   (graphics_raster.c's loops and the backend's shader, the depth clip planes
   tested on the pixel's own w); the slope is not read on w, where the game
   sets none */
static void port_pixel_begin_offset(struct port_pixel_state *state)
{
	float units, slope;
	if (!D3D__RenderState[D3DRS_SOLIDOFFSETENABLE])
		return;
	memcpy(&units, &D3D__RenderState[D3DRS_POLYGONOFFSETZOFFSET], sizeof(units));
	memcpy(&slope, &D3D__RenderState[D3DRS_POLYGONOFFSETZSLOPESCALE], sizeof(slope));
	if (isfinite(units) && isfinite(slope))
	{
		state->depth_offset = 1;
		state->depth_offset_units = units;
		state->depth_offset_slope = slope;
	}
}

/* the depth test, between the device's clip planes */
static void port_pixel_begin_depth(struct port_pixel_state *state)
{
	float near_plane, far_plane;
	state->depth = (int)D3D__RenderState[D3DRS_ZENABLE];
	state->depth_function = D3D__RenderState[D3DRS_ZFUNC];
	state->writes_depth = D3D__RenderState[D3DRS_ZWRITEENABLE] != 0;
	state->depth_near = 0.0f;
	state->depth_near_test = 0.0f;
	state->depth_far = 16777215.0f;
	if (port_pixel_clip_planes(&near_plane, &far_plane))
	{
		state->depth_near = near_plane;
		state->depth_far = far_plane;
		/* with the clamp set (D3DRS_DEPTHCLIPCONTROL 0x10) a pixel past the far
		   plane is held at the end, not left out: the sky's model
		   (render_model_draw_with_nodes) lies far past it */
		if (state->depth == 2 && !port_depth_culled())
			state->depth_far = 3.0e38f;
		/* the triangles are cut at the near plane before they are drawn
		   (port_clip_near), so no pixel of theirs lies before it; but a pixel's
		   own w, from the triangle's plane, can come out a last bit before it
		   right at the cut, and not the same bit in both paths. The pixels are
		   tested against a plane a 1024th nearer, which none of them reaches
		   either way (the far plane, where nothing is cut, is tested as it
		   is) */
		state->depth_near_test = near_plane - near_plane * (1.0f / 1024.0f);
	}
}

static void port_pixel_begin_stencil(struct port_pixel_state *state)
{
	state->stencil = 1;
	state->stencil_function = D3D__RenderState[D3DRS_STENCILFUNC];
	state->stencil_reference = D3D__RenderState[D3DRS_STENCILREF] & 0xff;
	state->stencil_mask = D3D__RenderState[D3DRS_STENCILMASK] & 0xff;
	state->stencil_write_mask = D3D__RenderState[D3DRS_STENCILWRITEMASK] & 0xff;
	state->stencil_fail = D3D__RenderState[D3DRS_STENCILFAIL];
	state->stencil_depth_fail = D3D__RenderState[D3DRS_STENCILZFAIL];
	state->stencil_pass = D3D__RenderState[D3DRS_STENCILPASS];
	state->stencil_late = (state->alpha_test || state->kill) && (state->stencil_fail != D3DSTENCILOP_KEEP ||
		state->stencil_depth_fail != D3DSTENCILOP_KEEP);
	port_pixel_counts.stencil_draws++;
}

int port_pixel_begin(struct port_pixel_state *state)
{
	DWORD stage;
	memset(state, 0, sizeof(*state));
	state->counts = &port_pixel_counts;
	state->blend = D3D__RenderState[D3DRS_ALPHABLENDENABLE] != 0;
	state->source_factor = D3D__RenderState[D3DRS_SRCBLEND];
	state->destination_factor = D3D__RenderState[D3DRS_DESTBLEND];
	state->operation = D3D__RenderState[D3DRS_BLENDOP];
	state->blend_color = D3D__RenderState[D3DRS_BLENDCOLOR];
	state->alpha_test = D3D__RenderState[D3DRS_ALPHATESTENABLE] != 0;
	state->alpha_function = D3D__RenderState[D3DRS_ALPHAFUNC];
	state->alpha_reference = D3D__RenderState[D3DRS_ALPHAREF] & 0xff;
	state->program = port_graphics.has_pixel_shader_program;
	if (state->program)
	{
		state->definition = port_graphics.pixel_shader_program;
		state->final_constants[0] = port_graphics.final_constants[0];
		state->final_constants[1] = port_graphics.final_constants[1];
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
			port_pixel_begin_stage(state, stage);
		if (D3D__RenderState[D3DRS_FOGENABLE] && port_pixel_reads_fog(&state->definition))
		{
			state->fog = 1;
			port_pixel_counts.fog_reads++;
		}
		/* stage 2's cube map at three dot products needs stage 3's */
		if (state->texture_modes[2] == 11 && state->texture_modes[3] != 12 && state->texture_modes[3] != 17)
		{
			state->texture_modes[2] = 0;
			port_pixel_counts.texture_modes_unknown++;
			port_pixel_unread.modes[11]++;
		}
	}
	if (state->program)
		port_pixel_begin_kill(state);
	if (state->blend && state->operation != 0x8006 && state->operation != 0x8007 && state->operation != 0x8008 &&
		state->operation != 0x800a && state->operation != 0x800b)
		port_pixel_note("graphics: a blend operation the pixel stage does not know: taken as adding");
	/* the depth test: D3DRS_ZENABLE 1 tests the window z, 2 (D3DZB_USEW,
	   which the game sets for its 3D draws, most of them in
	   render_device.cpp) tests w. The game scales its projection so w is
	   in 24-bit depth units: depth_range_apply_parameters sets the far clip plane to
	   16777215 and the near one to near over far times 16777215, so w at
	   the far plane is the largest depth word; the word holds w as it is.
	   On a depth target the device can read (the formats 0x2a and 0x2e, 24
	   bits of depth above the stencil byte). The stencil test works on that byte:
	   the reference and the byte go through D3DRS_STENCILMASK and are
	   compared (the reference on the left: render_state_set_stencil_mode's modes 3 and 4
	   ask for a byte equal or not equal to 0 under the mask), and one of
	   three operations follows (render_state_set_stencil_mode: keep, or replace with the
	   reference), within D3DRS_STENCILWRITEMASK */
	if (D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == 2 ||
		D3D__RenderState[D3DRS_STENCILENABLE])
	{
		struct port_target depth;
		if (port_graphics.depth_target &&
			port_depth_describe((struct D3DPixelContainer const *)port_graphics.depth_target, &depth))
		{
			state->depth_bits = depth.bits;
			state->depth_physical = depth.physical;
			state->depth_pitch = depth.pitch;
			state->depth_width = depth.width;
			state->depth_height = depth.height;
			if (D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == 2)
			{
				port_pixel_begin_depth(state);
				port_pixel_begin_offset(state);
			}
			if (D3D__RenderState[D3DRS_STENCILENABLE])
				port_pixel_begin_stencil(state);
		}
	}
	state->on = state->program || state->blend || state->alpha_test || state->depth || state->stencil;
	return state->on;
}

int port_pixel_begin_ahead(struct port_pixel_state *state)
{
	struct port_pixel_counts const counts = port_pixel_counts;
	struct port_pixel_unread const unread = port_pixel_unread;
	int on;
	port_pixel_ahead = 1;
	on = port_pixel_begin(state);
	port_pixel_ahead = 0;
	port_pixel_counts = counts;
	port_pixel_unread = unread;
	return on;
}

/* ---- the texture stages ---- */

/* the level of detail of a read whose place is worked out at the pixel
   (a cube map, the dot-product reads), from the stages' coordinates and
   their changes there (the state's point) and the dot products' vectors:
   graphics_lod.h's rho, then the stage's rule as for any other read. 0
   (the magnifying filter, level 0) for a triangle without planes. */
static float port_lookup_lod(struct port_pixel_state const *state, DWORD stage, DWORD mode,
	float const vectors[PORT_TEXTURE_STAGES][3])
{
	float numbers[8], rho, lod;
	if (!state->point_set)
		return 0.0f;
	port_stage_lod_numbers(&state->samplers[stage], numbers);
	rho = port_lodc_lookup_rho(stage, mode, (float const (*)[3][4])state->point, vectors, numbers[0], numbers[1]);
	lod = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	if (lod > 0.0f && !port_level_free(&state->samplers[stage]))
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

/* Converts one texel channel to a signed component of a dot-product
   vector. port_dot_vector takes RGB as x, y, z unchanged for mapping 0.
   Mapping 1 maps byte 128 to 0 and 255 to 1. screen_transition_distort_begin
   in fullscreen_passes.cpp uses it so the flat normal 0x8080ff gives
   (0, 0, 1). Mappings 2 and 3 read a two's complement byte b and return
   (b + 0.5) / 127.5 and b / 127 respectively.

   Mappings 4 through 7 pack two 16-bit values, alpha above red and green
   above blue. Mapping 4 divides each by 65535 and sets z to 1. The others
   divide signed values by 32767 and take the nonnegative z that gives
   unit length, or 0 if x and y alone exceed it. */
static float port_signed_byte(float value, DWORD mapping)
{
	float byte = port_floorf(port_clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
	switch (mapping)
	{
	case 1: return (byte - 128.0f) / 127.0f;
	case 2: return byte >= 128.0f ? (byte - 255.5f) / 127.5f : (byte + 0.5f) / 127.5f;
	default: return byte >= 128.0f ? (byte - 256.0f) / 127.0f : byte / 127.0f;
	}
}

void port_dot_vector(float const texel[4], DWORD mapping, float out[3])
{
	int c;
	if (mapping == 0)
	{
		for (c = 0; c < 3; c++)
			out[c] = texel[c];
		return;
	}
	if (mapping < 4)
	{
		for (c = 0; c < 3; c++)
			out[c] = port_signed_byte(texel[c], mapping);
		return;
	}
	{
		float high = port_floorf(port_clamp(texel[3], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			port_floorf(port_clamp(texel[0], 0.0f, 1.0f) * 255.0f + 0.5f);
		float low = port_floorf(port_clamp(texel[1], 0.0f, 1.0f) * 255.0f + 0.5f) * 256.0f +
			port_floorf(port_clamp(texel[2], 0.0f, 1.0f) * 255.0f + 0.5f);
		if (mapping == 4)
		{
			out[0] = high / 65535.0f;
			out[1] = low / 65535.0f;
			out[2] = 1.0f;
			return;
		}
		/* signed 16-bit values, the third part completing the length */
		out[0] = (high >= 32768.0f ? high - 65536.0f : high) / 32767.0f;
		out[1] = (low >= 32768.0f ? low - 65536.0f : low) / 32767.0f;
		{
			float rest = 1.0f - out[0] * out[0] - out[1] * out[1];
			out[2] = rest > 0.0f ? sqrtf(rest) : 0.0f;
		}
	}
}

/* what a pixel's dot-product stages have worked out so far: each one's product, and
   the vector it made of the texel it read (all 0 before the first) */
struct port_dots
{
	float product[PORT_TEXTURE_STAGES], vector[PORT_TEXTURE_STAGES][3];
};

/* STAGE's first three coordinates times the vector that TEXEL maps to */
static float port_dot_product(struct port_pixel_state const *state, DWORD stage, float const place[4], float const texel[4],
	struct port_dots *dots)
{
	float *vector = dots->vector[stage];
	port_dot_vector(texel, state->dot_mappings[stage], vector);
	return place[0] * vector[0] + place[1] * vector[1] + place[2] * vector[2];
}

/* a dot-product stage (modes 17, 9, 11 and 12): its product, and the PLACE at which it
   reads its own texture; 0 when it reads none. TEXEL is what the earlier stage it
   names has read, THIRD what the stage that stage 3 names has.
   Mode 17 keeps the product for the stages after it and gives no colour (the
   register stays 0); mode 9 reads a flat texture at stage 1's and its own product;
   mode 11 reads a cube map at the three products of stages 1, 2 and 3, stage 3's
   ahead of its turn; mode 12 reads one at the eye's reflection about that vector,
   the eye being the fourth coordinates of the three stages: twice the vector times
   its product with the eye over its own length squared, less the eye. Each read is
   at its own level of detail at the pixel (port_lookup_lod) */
static int port_dot_place(struct port_pixel_state const *state, DWORD stage, float const texture[4][4], float const texel[4],
	float const third[4], struct port_dots *dots, float place[3])
{
	DWORD const mode = state->texture_modes[stage];
	dots->product[stage] = port_dot_product(state, stage, texture[stage], texel, dots);
	if (mode == 17)
		return 0;
	state->counts->dot_lookups++;
	if (!state->samplers[stage].on)
		return 0;
	place[0] = dots->product[1];
	place[1] = dots->product[2];
	place[2] = mode == 11 ? port_dot_product(state, 3, texture[3], third, dots) : dots->product[3];
	if (mode == 12)
	{
		float const eye[3] = { texture[1][3], texture[2][3], texture[3][3] };
		float const length_squared = place[0] * place[0] + place[1] * place[1] + place[2] * place[2];
		float along = place[0] * eye[0] + place[1] * eye[1] + place[2] * eye[2];
		int c;
		along = length_squared > 0.0f ? 2.0f * along * (1.0f / length_squared) : 0.0f;
		for (c = 0; c < 3; c++)
			place[c] = place[c] * along - eye[c];
	}
	return 1;
}

/* the fog colour of a queued draw. A draw reads the fog register's colour
   from the device's render state (D3DRS_FOGCOLOR) when it is drawn; a
   queued draw is drawn after the game has gone on, and may have set
   another colour since. graphics_queue.c keeps the word as it stood when
   the draw was queued and holds it on each thread that draws the draw
   (port_pixel_fog_hold), so the draw reads the colour it would have read
   drawn at once. A thread holding none reads the render state */
static __thread int port_pixel_fog_held;
static __thread DWORD port_pixel_fog_held_word;

void port_pixel_fog_hold(int held, DWORD word)
{
	port_pixel_fog_held = held;
	port_pixel_fog_held_word = word;
}

int port_pixel_fog_holding(DWORD *word)
{
	*word = port_pixel_fog_held_word;
	return port_pixel_fog_held;
}

DWORD port_pixel_fog_word(void)
{
	return port_pixel_fog_held ? port_pixel_fog_held_word : D3D__RenderState[D3DRS_FOGCOLOR];
}

/* ---- the water: texture mode 6 ----

   The game draws its water with a program whose stage 0 reads a texture
   of pairs of signed bytes (format 0x28) at two parts, and whose stages 1
   to 3 are of mode 6. What the mode does shows in what the game gives
   it: water_set_ripple_matrices (render_queue.cpp) sets four numbers on each of
   the stages 1, 2 and 3, D3DTSS_BUMPENVMAT00 to 11, which are a rotation
   about the world's up axis by the view's heading plus the ripple angle, times a strength of
   the stage's own from the water's definition (stage 2's with its sign
   turned: the picture above the water and the one below it move apart).
   So the pair is a push in the world's plane, the four numbers turn it
   into the view's, and the stage reads its texture at its own
   coordinates moved by it:

       u = s + m00 * a + m10 * b,   v = t + m01 * a + m11 * b

   for the pair (a, b). With no ripple angle this turns the view's own
   forward direction to (0, 1), straight away from the viewer (heading h
   has it at (sin h, cos h), and 00 is cos h, 01 sin h, 10 -sin h, 11 cos
   h); the other way round (m01 and m10 changed over) would turn it by
   twice the heading. a is the texel's low byte and b the next one: the
   game's own reading of a bitmap of format 22 (bitmap_decode_pixel) gives
   the low byte as its first part, the high one as its second. Public
   tests on the console's hardware agree with both (the first part is the
   texel's blue, by 00 across), and find a part's push its signed byte over
   128, where the same part read as a colour is over 127.5: so the four
   numbers are taken times 255 / 256. They also find the byte taken as
   signed whether the colour sign asks for it or not; the game's water
   always asks, and here a part without the sign is its byte over 255.
   Choices: the stage's coordinates are over q as a flat read's are; and
   its level of detail is that of its own coordinates, without the push.

   A queued draw is drawn after the game has gone on and may have set
   other numbers, so graphics_queue.c keeps the four of each stage as
   they stood and holds them on each thread that draws the draw
   (port_pixel_push_hold), as the fog colour's word above. A thread
   holding none reads the device's state. */
static __thread DWORD const (*port_pixel_push_held)[4];

/* the four numbers of every stage as the device has them, in the order 00,
   01, 10, 11, times 255 / 256 (a part's push is its signed byte over 128),
   as words. Both paths take them from here */
void port_pixel_push_words(DWORD words[PORT_TEXTURE_STAGES][4])
{
	DWORD stage;
	int i;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		words[stage][0] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT00];
		words[stage][1] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT01];
		words[stage][2] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT10];
		words[stage][3] = D3D__TextureState[stage][D3DTSS_BUMPENVMAT11];
		for (i = 0; i < 4; i++)
		{
			float number;
			memcpy(&number, &words[stage][i], sizeof(number));
			number *= 255.0f / 256.0f;
			memcpy(&words[stage][i], &number, sizeof(number));
		}
	}
}

void port_pixel_push_hold(DWORD const (*words)[4])
{
	port_pixel_push_held = words;
}

DWORD const (*port_pixel_push_holding(void))[4]
{
	return port_pixel_push_held;
}

/* a stage's four numbers: those this thread holds, or else the device's */
void port_pixel_push_numbers(DWORD stage, float numbers[4])
{
	DWORD now[PORT_TEXTURE_STAGES][4];
	DWORD const (*words)[4] = port_pixel_push_held;
	if (!words)
	{
		port_pixel_push_words(now);
		words = (DWORD const (*)[4])now;
	}
	memcpy(numbers, words[stage], 4 * sizeof(float));
}

/* the place mode 6 reads: the stage's coordinates over q moved by the
   texel's pair */
static void port_pixel_push(DWORD stage, float const texture[4], float const texel[4], float place[2])
{
	float m[4], over = texture[3] != 0.0f ? 1.0f / texture[3] : 1.0f;
	port_pixel_push_numbers(stage, m);
	place[0] = texture[0] * over + (m[0] * texel[2] + m[2] * texel[1]);
	place[1] = texture[1] * over + (m[1] * texel[2] + m[3] * texel[1]);
}

/* Load the vertex colours and fog factor into the pixel program's registers. */
static inline __attribute__((always_inline)) void port_pixel_load_colours(struct port_pixel_state const *state,
	float const diffuse[4], float const specular[4], float fog, float registers[16][4])
{
	int c;
	for (c = 0; c < 4; c++)
	{
		registers[PORT_REG_V0][c] = port_clamp(diffuse[c], 0.0f, 1.0f);
		registers[PORT_REG_V1][c] = port_clamp(specular[c], 0.0f, 1.0f);
	}
	/* the fog register: the fog colour (D3DRS_FOGCOLOR: render_queue.cpp
	   sets it from the scene's fog) and, in its alpha, the fog factor: the
	   vertex program's fog output weighed across the triangle, within 0 to
	   1, where 1 leaves the pixel as it is (the program's final combiner
	   mixes by it); 1 without fog */
	port_word_color(port_pixel_fog_word() | 0xff000000u, registers[PORT_REG_FOG]);
	if (state->fog)
		registers[PORT_REG_FOG][3] = port_clamp(fog, 0.0f, 1.0f);
}

/* Run one texture stage, keeping its colour and dot products for later stages. */
static inline __attribute__((always_inline)) void port_pixel_run_stage(struct port_pixel_state const *state,
	DWORD stage, float const texture[4][4], float registers[16][4], struct port_dots *dots)
{
	float place[3];
	float *t = registers[PORT_REG_T0 + stage];
	struct port_sampler const *s = &state->samplers[stage];
	DWORD mode = state->texture_modes[stage];
	switch (mode)
	{
	case 1:
		if (s->on)
		{
			/* a 2D texture: the coordinates over q (a depth texture: the
			   shadow compare) */
			float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
			if (s->kind == PORT_TEXEL_DEPTH24)
				port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
			else
				port_sample_flat(state, s, stage, texture[stage][0] * over, texture[stage][1] * over, t);
		}
		break;
	case 2:
		if (s->on)
		{
			/* a volume: the three coordinates over q; a depth texture:
			   the shadow compare, as the game's light passes read their
			   map (PSTextureModes 0x22: the map on stage 0 under this
			   mode) */
			float over = texture[stage][3] != 0.0f ? 1.0f / texture[stage][3] : 1.0f;
			if (s->kind == PORT_TEXEL_DEPTH24)
				port_sample_shadow(state, s, texture[stage], state->lods[stage], t);
			else
				port_sample_volume(state, s, texture[stage][0] * over, texture[stage][1] * over, texture[stage][2] * over,
					state->lods[stage], t);
		}
		break;
	case 3:
		/* a cube map at the direction the coordinates give */
		if (s->on)
			port_sample_cube(state, stage, texture[stage],
				port_lookup_lod(state, stage, mode, (float const (*)[3])dots->vector), t);
		break;
	case 4:
	{
		int c;
		/* the coordinates themselves, as a colour */
		for (c = 0; c < 4; c++)
			t[c] = port_clamp(texture[stage][c], 0.0f, 1.0f);
		break;
	}
	case 6:
		if (s->on)
		{
			port_pixel_push(stage, texture[stage], registers[PORT_REG_T0 + state->input_textures[stage]], place);
			port_sample_lod(state, s, 0, place[0], place[1], state->lods[stage], t);
		}
		break;
	case 17: case 9: case 11: case 12:
		if (port_dot_place(state, stage, texture, registers[PORT_REG_T0 + state->input_textures[stage]],
			registers[PORT_REG_T0 + state->input_textures[3]], dots, place))
		{
			float const lod = port_lookup_lod(state, stage, mode, (float const (*)[3])dots->vector);
			if (mode == 9)
				port_sample_lod(state, s, 0, place[0], place[1], lod, t);
			else
				port_sample_cube(state, stage, place, lod, t);
		}
		break;
	default:
		break;
	}
}

void port_pixel_textures(struct port_pixel_state const *state, float const texture[4][4], float registers[16][4])
{
	struct port_dots dots;
	DWORD stage;
	memset(&dots, 0, sizeof(dots));
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		port_pixel_run_stage(state, stage, texture, registers, &dots);
}

/* Return 0 if any stage with alpha kill enabled has an alpha that rounds to zero. */
static inline __attribute__((always_inline)) int port_pixel_survives_kill(struct port_pixel_state const *state,
	float const registers[16][4])
{
	DWORD stage;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if ((state->kill & (1u << stage)) && registers[PORT_REG_T0 + stage][3] < PORT_ALPHA_KILLED &&
			registers[PORT_REG_T0 + stage][3] >= -PORT_ALPHA_KILLED)
			return 0;
	return 1;
}

/* Shade one pixel, leaving OUT untouched if a texture stage kills the pixel. */
int port_pixel_shade(struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog, float out[4])
{
	float registers[16][4];
	if (!state->program)
	{
		/* no program: the vertex colour alone */
		memcpy(out, diffuse, 4 * sizeof(float));
		return 1;
	}
	memset(registers, 0, sizeof(registers));
	port_pixel_load_colours(state, diffuse, specular, fog, registers);
	port_pixel_textures(state, texture, registers);
	if (!port_pixel_survives_kill(state, (float const (*)[4])registers))
		return 0;
	/* R0 starts with stage 0's alpha */
	registers[PORT_REG_R0][3] = registers[PORT_REG_T0][3];
	port_combine(state, registers, out);
	state->counts->shaded++;
	return 1;
}

/* ---- the alpha test and the blend ---- */

/* a blend factor's four parts, from the source colour, the destination's
   and the blend colour */
static void port_factor(DWORD factor, float const s[4], float const d[4], float const k[4], float out[4])
{
	int c;
	for (c = 0; c < 4; c++)
	{
		float v;
		switch (factor)
		{
		case 0: v = 0.0f; break;
		case 1: v = 1.0f; break;
		case 0x300: v = s[c]; break;
		case 0x301: v = 1.0f - s[c]; break;
		case 0x302: v = s[3]; break;
		case 0x303: v = 1.0f - s[3]; break;
		case 0x304: v = d[3]; break;
		case 0x305: v = 1.0f - d[3]; break;
		case 0x306: v = d[c]; break;
		case 0x307: v = 1.0f - d[c]; break;
		case 0x308: v = c == 3 ? 1.0f : (s[3] < 1.0f - d[3] ? s[3] : 1.0f - d[3]); break;
		case 0x8001: v = k[c]; break;
		case 0x8002: v = 1.0f - k[c]; break;
		case 0x8003: v = k[3]; break;
		case 0x8004: v = 1.0f - k[3]; break;
		default: v = 1.0f; break;
		}
		out[c] = v;
	}
}

unsigned port_pixel_alpha_close(struct port_pixel_state const *state, float const color[4])
{
	long apart;
	if (!state->alpha_test)
		return 0;
	apart = port_whole_of(port_clamp(color[3], 0.0f, 1.0f) * 255.0f) - (long)state->alpha_reference;
	if (apart < 0)
		apart = -apart;
	return apart <= 1 ? PORT_CLOSE_ALPHA : apart <= 4 ? PORT_CLOSE_ALPHA_FOUR : 0;
}

int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)port_whole_of(port_clamp(color[3], 0.0f, 1.0f) * 255.0f);
		if (!port_compare(state->alpha_function, alpha, state->alpha_reference))
		{
			state->counts->alpha_tested_out++;
			return 0;
		}
	}
	if (state->blend)
	{
		float d[4], k[4], sf[4], df[4];
		int c;
		port_word_color(destination, d);
		port_word_color(state->blend_color, k);
		port_factor(state->source_factor, color, d, k, sf);
		port_factor(state->destination_factor, color, d, k, df);
		for (c = 0; c < 4; c++)
		{
			float s = color[c] * sf[c], t = d[c] * df[c], v;
			switch (state->operation)
			{
			case 0x8007: v = color[c] < d[c] ? color[c] : d[c]; break;   /* min */
			case 0x8008: v = color[c] > d[c] ? color[c] : d[c]; break;   /* max */
			case 0x800a: v = s - t; break;                                /* subtract */
			case 0x800b: v = t - s; break;                                /* reverse subtract */
			default: v = s + t; break;                                    /* add (0x8006) */
			}
			color[c] = port_clamp(v, 0.0f, 1.0f);
		}
		state->counts->blended++;
	}
	return 1;
}

/* Gathers the sampler settings used to calculate a stage's level of
   detail. Software drawing and the backend's shader share these settings.
   The level is log2 of the larger coordinate change across or down one
   pixel, in level 0 texels, plus the stage's bias. port_lookup_lod works
   this out per pixel for cube maps and dot-product reads.

   A level at or below 0 selects magnification at level 0. A stage with
   multiple levels and a mip filter clamps the level between its largest
   allowed texture and the last level. If the first allowed level is past
   0, the stage always uses minification. Linear mip filtering blends
   adjacent levels. Point filtering rounds to the nearest level.

   Without mip reads or with point mip filtering, 0.25 means level 0
   alone under the minifying filter. port_pixel_lods returns 1 if any
   stage's level for the triangle exceeds 0.25, otherwise 0. */
void port_stage_lod_numbers(struct port_sampler const *s, float numbers[8])
{
	int mip_reads = s->on && s->mip_reads;
	float last = (float)(s->mip_levels - 1);
	numbers[0] = s->linear ? 1.0f : (float)s->width;
	numbers[1] = s->linear ? 1.0f : (float)s->height;
	numbers[2] = s->on ? s->lod_bias : 0.0f;
	numbers[3] = last;
	numbers[4] = s->max_level < s->mip_levels ? (float)s->max_level : last;
	numbers[5] = mip_reads ? 1.0f : 0.0f;
	numbers[6] = mip_reads && s->max_level > 0 ? 1.0f : 0.0f;
	numbers[7] = s->mip_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
}

/* Calculates the texture level and selects the filter for one stage.
   A result of 0 selects magnification. Without linear mip interpolation,
   0.25 selects level 0 alone with the minifying filter.
   If the first allowed level is past level 0 (numbers[6]), the stage
   always uses the minifying filter and reads no earlier level. */
float port_stage_lod(float rho, float half_log, float const numbers[8])
{
	float exact = half_log + numbers[2], nearest;
	int minified = numbers[6] > 0.5f || (numbers[2] != 0.0f ? exact > 0.0f : rho > 1.0f);
	if (!minified)
		return 0.0f;
	if (!(numbers[5] > 0.5f))
		return 0.25f;
	if (!(exact < numbers[3]))
		exact = numbers[3];
	if (exact < numbers[4])
		exact = numbers[4];
	if (numbers[7] > 0.5f)
		return exact;
	nearest = port_floorf(exact + 0.5f);
	return nearest >= 1.0f ? nearest : 0.25f;
}

/* HALO2_PORT_RASTER_SETUP (graphics_planes.c, "the two forms"):
   unset or 1, a triangle's levels take the base 2 logarithm only
   where the stage's rule reads it (port_stage_lod reads half_log where the
   level bias is not 0, for the minifying test, and where a stage that
   reads its levels is minified; for any other stage, a stage that is off
   among them, the level is 0 or 0.25 whatever it is); 0, at every stage
   whose level is worked out for the triangle;
   check, both, compared (the counts on the error output, "graphics:
   triangle levels check: ...") */
static int port_lods_mode_value = -1;
static unsigned long port_lods_counts[3];   /* triangles compared, different, logs left out */

static void port_lods_last_report(void);

static __attribute__((noinline)) int port_lods_mode_read(void)
{
	static int told;
	char const *asked = getenv("HALO2_PORT_RASTER_SETUP");
	int mode = asked && strcmp(asked, "0") == 0 ? 0 : asked && strcmp(asked, "check") == 0 ? 2 : 1;
	port_lods_mode_value = mode;
	if (mode == 2)
		port_at_end(port_lods_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_lods_mode(void)
{
	int mode = port_lods_mode_value;
	return mode >= 0 ? mode : port_lods_mode_read();
}

static void port_lods_report(char const *when)
{
	fprintf(stderr, "graphics: triangle levels check: %s%lu triangles' levels worked out both ways, %lu different; "
		"%lu stages' logarithms left out\n", when, port_lods_counts[0], port_lods_counts[1], port_lods_counts[2]);
}

static void port_lods_last_report(void)
{
	if (port_lods_mode_value == 2 && port_lods_counts[0])
		port_lods_report("at the end, ");
}

static int port_pixel_lods_one(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES]);

/* Calculates the triangle's texture levels and returns 1 if any exceeds
   0.25. It takes the logarithm only where the result matters and adds
   the number of logarithms it skips to *skipped. */
static inline __attribute__((always_inline)) int port_pixel_lods_read(struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES], unsigned *skipped)
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], ux, vx, uy, vy, rho, half_log = 0.0f;
		if (port_pixel_mode_looks_up(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		ux = dtdx[stage][0] * numbers[0];
		vx = dtdx[stage][1] * numbers[1];
		uy = dtdy[stage][0] * numbers[0];
		vy = dtdy[stage][1] * numbers[1];
		rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		/* port_stage_lod's reads of half_log: the bias's test, then the
		   level of a minified stage that reads its levels */
		if (numbers[2] != 0.0f || (numbers[5] > 0.5f && (numbers[6] > 0.5f || rho > 1.0f)))
			half_log = rho == 0.0f ? -INFINITY : 0.5f * log2f(rho);
		else
			++*skipped;
		lods[stage] = port_stage_lod(rho, half_log, numbers);
		if (lods[stage] > 0.25f)
			past = 1;
	}
	return past;
}

/* Calculates the triangle's texture levels with the plain method and
   returns 1 if any exceeds 0.25. Mode 0 uses this method alone.
   Mode 2 also compares both methods and keeps the plain result.
   The default path skips this function. */
static __attribute__((noinline)) int port_pixel_lods_other(int mode, struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES])
{
	int past = port_pixel_lods_one(state, dtdx, dtdy, lods);
	if (mode == 2)
	{
		unsigned skipped = 0;
		float read[PORT_TEXTURE_STAGES];
		int past_read = port_pixel_lods_read(state, dtdx, dtdy, read, &skipped);
		unsigned long compared = __atomic_add_fetch(&port_lods_counts[0], 1, __ATOMIC_RELAXED), different = 0;
		__atomic_add_fetch(&port_lods_counts[2], skipped, __ATOMIC_RELAXED);
		if (past_read != past || memcmp(read, lods, sizeof(read)) != 0)
			different = __atomic_add_fetch(&port_lods_counts[1], 1, __ATOMIC_RELAXED);
		if ((different && different <= 20) || (compared & 0xfffffu) == 0)
			port_lods_report("");
	}
	return past;
}

int port_pixel_lods(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES])
{
	int mode = port_lods_mode();
	unsigned skipped = 0;
	if (mode == 1)
		return port_pixel_lods_read(state, dtdx, dtdy, lods, &skipped);
	return port_pixel_lods_other(mode, state, dtdx, dtdy, lods);
}

/* Calculates a triangle's texture levels and returns 1 if any exceeds
   0.25. Each stage uses the logarithm of the texture coordinate change.
   Cube map and dot-product lookups get zero here because their levels
   are calculated at each pixel. */
static int port_pixel_lods_one(struct port_pixel_state const *state, float const dtdx[4][4], float const dtdy[4][4],
	float lods[PORT_TEXTURE_STAGES])
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], ux, vx, uy, vy, rho;
		/* a cube map or a dot-product read has its level at each pixel
		   (port_lookup_lod) */
		if (port_pixel_mode_looks_up(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		ux = dtdx[stage][0] * numbers[0];
		vx = dtdx[stage][1] * numbers[1];
		uy = dtdy[stage][0] * numbers[0];
		vy = dtdy[stage][1] * numbers[1];
		rho = ux * ux + vx * vx > uy * uy + vy * vy ? ux * ux + vx * vx : uy * uy + vy * vy;
		/* log2f of 0 is minus infinity, given at once (the library's way to it
		   is a slow path that sets the error flags; rho is never -0, a sum of
		   squares) */
		lods[stage] = port_stage_lod(rho, rho == 0.0f ? -INFINITY : 0.5f * log2f(rho), numbers);
		if (lods[stage] > 0.25f)
			past = 1;
	}
	return past;
}

/* the steps are kept as written: no multiply joined with an add (the
   shader's NoContraction decoration is the same rule) */
#pragma STDC FP_CONTRACT OFF

float port_log2(float x)
{
	uint32_t bits, mantissa_bits;
	float exponent, m, x1, p;
	memcpy(&bits, &x, sizeof(bits));
	exponent = (float)((int32_t)((bits >> 23) & 0xffu) - 127);
	mantissa_bits = (bits & 0x7fffffu) | 0x3f800000u;
	memcpy(&m, &mantissa_bits, sizeof(m));
	/* log2(m) for m in [1, 2), by the polynomial (graphics_pixel.h) */
	x1 = m - 1.0f;
	p = PORT_LOG2_P6;
	p = p * x1 + PORT_LOG2_P5;
	p = p * x1 + PORT_LOG2_P4;
	p = p * x1 + PORT_LOG2_P3;
	p = p * x1 + PORT_LOG2_P2;
	p = p * x1 + PORT_LOG2_P1;
	p = p * x1 + PORT_LOG2_P0;
	return exponent + x1 * p;
}

void port_pixel_lods_at(struct port_pixel_state *state, struct port_lod_planes const *planes, float column,
	float row, float lods[PORT_TEXTURE_STAGES])
{
	float across = column - planes->q[3], down = row - planes->q[4];
	/* (one quotient a pixel: w, and every place and change a product with
	   it; the shader has its w for the depth from the same steps) */
	float w = 1.0f / ((planes->q[0] + planes->q[1] * across) + planes->q[2] * down);
	DWORD stage;
	/* the coordinates a cube map or a dot-product read needs at the pixel,
	   with their changes (graphics_lod.h's value: the steps below) */
	state->point_set = 0;
	if (planes->needs)
	{
		for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		{
			int c;
			if (!(planes->needs & (1u << stage)))
				continue;
			for (c = 0; c < 4; c++)
			{
				float value[3];
				port_lodc_value(planes->p[stage][c], across, down, w, planes->q[1], planes->q[2], value);
				state->point[stage][0][c] = value[0];
				state->point[stage][1][c] = value[1];
				state->point[stage][2][c] = value[2];
			}
		}
		state->point_set = 1;
	}
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[8], change[2][2], ux, vx, uy, vy, a, b, rho;
		int k;
		if (!(planes->stages & (1u << stage)))
			continue;
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		for (k = 0; k < 2; k++)
		{
			float const *plane = planes->p[stage][k];
			float p = (plane[0] + plane[1] * across) + plane[2] * down;
			float t = p * w;
			change[k][0] = (plane[1] - t * planes->q[1]) * w;
			change[k][1] = (plane[2] - t * planes->q[2]) * w;
		}
		ux = change[0][0] * numbers[0];
		vx = change[1][0] * numbers[1];
		uy = change[0][1] * numbers[0];
		vy = change[1][1] * numbers[1];
		a = ux * ux + vx * vx;
		b = uy * uy + vy * vy;
		rho = a > b ? a : b;
		lods[stage] = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	}
}

/* how a pixel reads a stage of port_pixel_spreads: the count, their level
   and the step they lie along, from the coordinates' changes
   port_pixel_lods_at left at the pixel; one read at the stage's level for
   a triangle without planes */
unsigned port_spread_of(struct port_pixel_state const *state, DWORD stage, float const numbers[8], DWORD most,
	float *lod, float step[2])
{
	float const *x = state->point[stage][1], *y = state->point[stage][2];
	float ux, vx, uy, vy, a, b, rho, shorter, least;
	unsigned count = 1, k;
	*lod = state->lods[stage];
	step[0] = step[1] = 0.0f;
	if (!state->point_set)
		return 1;
	ux = x[0] * numbers[0];
	vx = x[1] * numbers[1];
	uy = y[0] * numbers[0];
	vy = y[1] * numbers[1];
	a = ux * ux + vx * vx;
	b = uy * uy + vy * vy;
	rho = a > b ? a : b;
	shorter = a > b ? b : a;
	if (rho > 1.0f)
		for (k = 1; k < most; k++)
			count += rho > (float)(k * k) * shorter;
	least = rho * (1.0f / (float)(most * most));
	least = shorter > least ? shorter : least;
	*lod = port_stage_lod(least, 0.5f * port_log2(least), numbers);
	if (count > 1)
	{
		step[0] = a > b ? x[0] : y[0];
		step[1] = a > b ? x[1] : y[1];
	}
	return count;
}

#pragma STDC FP_CONTRACT DEFAULT

int port_pixel_triangle(struct port_pixel_state *state, float const dtdx[4][4], float const dtdy[4][4])
{
	state->point_set = 0;
	return port_pixel_lods(state, dtdx, dtdy, state->lods);
}

/* the depth test: the compare functions the alpha test has, the pixel's
   depth against the 24 bits above the stencil byte */
int port_pixel_depth_passes(struct port_pixel_state const *state, DWORD depth, DWORD word)
{
	return port_compare(state->depth_function, depth, word >> 8);
}

/* the stencil test: the reference against the word's low byte, both
   through the mask, the reference on the compare's left */
int port_pixel_stencil_passes(struct port_pixel_state const *state, DWORD word)
{
	return port_compare(state->stencil_function, state->stencil_reference & state->stencil_mask,
		word & state->stencil_mask);
}

/* a stencil operation: the game's two (render_state_set_stencil_mode: keep, 0x1e00, and
   replace with the reference, 0x1e01) and the others of the public OpenGL
   numbers the graphics unit takes as they are (zero; one more or less,
   stopping at the ends or going round; every bit turned) */
DWORD port_pixel_stencil_word(struct port_pixel_state const *state, DWORD operation, DWORD word)
{
	DWORD old = word & 0xff, value;
	switch (operation)
	{
	case D3DSTENCILOP_REPLACE: value = state->stencil_reference; break;
	case 0: value = 0; break;
	case 0x1e02: value = old < 255 ? old + 1 : 255; break;
	case 0x1e03: value = old > 0 ? old - 1 : 0; break;
	case 0x150a: value = ~old; break;
	case 0x8507: value = old + 1; break;
	case 0x8508: value = old - 1; break;
	default: return word;                       /* keep (D3DSTENCILOP_KEEP), and any other */
	}
	return (word & ~state->stencil_write_mask) | (value & state->stencil_write_mask);
}
