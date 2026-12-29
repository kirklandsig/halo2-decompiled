/* port/graphics/graphics_pixel.c draws one pixel at a time in software.
   Start with port_pixel_begin, which gathers the draw's state.
   port_pixel_triangle sets the triangle's texture levels. When the levels
   vary across the triangle, port_pixel_lods_at calculates them at each pixel.
   port_pixel_shade runs the four texture stages, including the dot products
   and the water effect. graphics_texel_reads.c reads the textures and
   graphics_pixel_colors.c runs the color program.
   port_pixel_finish tests alpha and blends the color with the target pixel.
   This file also compares depth and stencil values. The rasterizer
   interpolates the depth (graphics_raster.c).

   graphics_plan.c and the files it names run the same steps for several
   pixels at once. The checks compare their results with this path.
   Draws the backend declines come here too (graphics_target_draw.c).
   The backend's exact shaders use the same arithmetic (graphics_shader_*.c).
   The lighter shaders can use lower precision and let the card choose texture levels.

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
     the cube map mode (3) and the modes that read a cube map after three
     dot products (11 at the products, 12 at the eye's reflection about
     them) with it.
   - The stencil test: render_state_set_stencil_mode's modes (always or equal or not
     equal to a reference through a mask, keep or replace, a write mask)
     and render_queue.cpp's (always, replace).

   The meaning of the texture modes and dot mappings and the reflection mode's
   arithmetic follow the public, open-source descriptions of the graphics unit and
   the public texture shader specification, said here in the port's own words; every
   value above agrees with them. */

#define _GNU_SOURCE
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graphics_settings.h"
#include "graphics_visibility.h"
#include "graphics_plan.h"
#include "graphics_shader_internal.h"   /* image kinds and indices of port_stage_lod_numbers */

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

/* Set up a dot-product lookup and return 1 only for stage 2 after a dot product on stage 1.
   A flat texture uses both products (fullscreen_passes.cpp's 0x2621). A cube map also
   needs stage 3's product, which port_pixel_begin checks after decoding all stages. */
static inline __attribute__((always_inline)) int port_pixel_begin_dot_lookup(struct port_pixel_state *state,
	DWORD stage, int kind)
{
	if (stage != 2 || state->texture_modes[1] != PORT_MODE_DOT)
		return 0;
	port_sampler_setup(stage, &state->samplers[stage], kind);
	return 1;
}

/* Decode STAGE's texture mode, dot mapping and input stage from the pixel
   program, and set up the sampler the mode reads. A mode the pixel stage does
   not know, or one it does not run on this stage, is counted and set to 0, so
   the stage reads 0. */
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
	case 0: case PORT_MODE_COORDINATES:
		break;
	case PORT_MODE_FLAT:
		port_sampler_setup(stage, &state->samplers[stage], PORT_IMAGE_FLAT);
		break;
	case PORT_MODE_VOLUME:
		/* a volume at the stage's three coordinates: the public descriptions of
		   the graphics unit's texture modes give 2 for it, between the flat
		   texture's 1 and the cube map's 3 */
		port_sampler_setup(stage, &state->samplers[stage], PORT_IMAGE_VOLUME);
		break;
	case PORT_MODE_CUBE:
		port_sampler_setup(stage, &state->samplers[stage], PORT_IMAGE_CUBE);
		break;
	case PORT_MODE_BUMP:
		/* a flat texture at the stage's own place moved by what an earlier
		   stage read (the part headed "the water") */
		known = stage >= 1;
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], PORT_IMAGE_FLAT);
		break;
	case PORT_MODE_DOT:
		/* a dot product alone: stages 1 and 2 */
		known = stage == 1 || stage == 2;
		break;
	case PORT_MODE_DOT_FLAT:
		known = port_pixel_begin_dot_lookup(state, stage, PORT_IMAGE_FLAT);
		break;
	case PORT_MODE_DOT_CUBE:
		known = port_pixel_begin_dot_lookup(state, stage, PORT_IMAGE_CUBE);
		break;
	case PORT_MODE_REFLECTION:
		/* a cube map at the reflection of the eye: stage 3 after dot products
		   on stages 1 and 2 */
		known = stage == 3 && state->texture_modes[1] == PORT_MODE_DOT &&
			(state->texture_modes[2] == PORT_MODE_DOT || state->texture_modes[2] == PORT_MODE_DOT_CUBE);
		if (known)
			port_sampler_setup(stage, &state->samplers[stage], PORT_IMAGE_CUBE);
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

/* Mark each active texture stage that reads a texel with alpha kill
   enabled (D3DTSS_ALPHAKILL 4). Alpha kill discards a pixel when the
   filtered alpha rounds to byte 0, whatever the texture mode.
   Public tests on the console's hardware keep every byte except 0
   and discard filtered values nearest to 0, within half a byte step.
   If exactly one stage has alpha kill, the draw has no alpha test
   and color writes are off, replace the kill with an alpha test.
   The light passes use this case to draw casters into the shadow map.
   One combiner supplies the texel's alpha. The test keeps values
   above byte 0. Every form of the pixel stage runs this test.
   For other draws, port_pixel_shade returns 0 for a discarded pixel.
   Spans and shaders discard it too. */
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
	state->definition.PSFinalCombinerInputsEFG = (PORT_INPUT_ALPHA | (PORT_REG_T0 + stage)) << PORT_FINAL_G_SHIFT;
	state->fog = 0;
	state->alpha_test = 1;
	state->alpha_function = D3DCMP_GREATER;
	state->alpha_reference = 0;
	state->kill = 0;
}

/* Take the depth offset and its slope from the render states if the offset is
   on and both are finite. Either depth mode uses the offset. Only the z
   calculation uses the slope.

   The light passes that draw the casters into the shadow map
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
   tested on the pixel's own w). The game sets the slope to 0 for w. */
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

/* ---- Equal depths across pixel programs ----

   With automatic correction the drawing thread checks the active shading
   path once per device with floating-point depth, and on Intel's cards
   with either format. Either path can miss equal pixels. The exact path
   writes whole depth steps and the lighter path can keep fractions of a
   step. */
static int port_layer_steps;   /* -1 while the check is pending */
static int port_layer_least;   /* the steps that the device takes whatever the check finds */
static float port_pixel_layers_nearer = -1.0f;   /* -1 unread, -2 use the device's result */

/* The software rasterizer also builds on its own. Only an open Vulkan device
   supplies a way to draw and read back the test layers. */
static int (*port_layer_device_on)(void);
static int (*port_layer_misses)(int steps, int *equal, int *less_equal);

void port_pixel_layers_device(int (*on)(void), int (*misses)(int, int *, int *))
{
	port_layer_device_on = on;
	port_layer_misses = misses;
	port_layer_steps = misses ? -1 : 0;
}

void port_pixel_layers_least(int steps)
{
	port_layer_least = steps;
}

/* Override the setting for a test. The caller restores the returned value. */
float port_pixel_layers_nearer_choose(float steps)
{
	float const before = port_pixel_layers_nearer;
	port_pixel_layers_nearer = steps;
	return before;
}

enum { PORT_LAYER_LIMIT = 200 };

/* Return zero for a clean draw, the smallest confirmed positive offset
   for a repeatable miss, or -1 if the check fails or is inconclusive.
   EQUAL and LESS_EQUAL count misses on the first unadjusted draw.
   Before searching, require both layers to cover every pixel with the
   depth test set to ALWAYS, then reproduce the miss without an offset.
   Otherwise a gap in coverage, a discard or a transient could look like a depth error. */
static int port_layer_measure(int *equal, int *less_equal)
{
	int trial_equal, trial_less_equal, low = 0, high = PORT_LAYER_LIMIT;
	int const missed = port_layer_misses(0, equal, less_equal);
	if (missed <= 0)
		return missed;
	if (port_layer_misses(-1, &trial_equal, &trial_less_equal) != 0 ||
		port_layer_misses(0, &trial_equal, &trial_less_equal) <= 0 ||
		port_layer_misses(high, &trial_equal, &trial_less_equal) != 0)
		return -1;
	while (high - low > 1)
	{
		int const middle = (low + high) / 2;
		int const misses = port_layer_misses(middle, &trial_equal, &trial_less_equal);
		if (misses < 0)
			return -1;
		if (misses)
			low = middle;
		else
			high = middle;
	}
	return port_layer_misses(high, &trial_equal, &trial_less_equal) == 0 ? high : -1;
}

static int port_layer_check(void)
{
	int equal = -1, less_equal = -1;
	int const steps = port_layer_measure(&equal, &less_equal);
	if (equal < 0)
		fprintf(stderr, "graphics: layer depth: check incomplete, nearer by 0 steps\n");
	else
		fprintf(stderr, "graphics: layer depth: missed equal %d, less or equal %d of %d, nearer by %d step%s%s\n",
			equal, less_equal, PORT_LAYER_SAMPLES, steps > 0 ? steps : 0, steps == 1 ? "" : "s",
			steps < 0 ? " (check inconclusive)" : "");
	if (port_layer_least > (steps > 0 ? steps : 0))
		fprintf(stderr, "graphics: layer depth: this card takes at least %d step%s\n", port_layer_least,
			port_layer_least == 1 ? "" : "s");
	return steps > 0 ? steps : 0;
}

/* Move read-only w layers with EQUAL or LESSEQUAL nearer and test both
   with LESSEQUAL. This lets a layer pass when rounding puts it just beyond
   its surface. Leave layers with a polygon offset alone.
   In automatic mode the first w draw on an active device can run the check
   outside shape preparation, visibility counts and stipple patterns. Apply
   the result only while that device is active and ZBIAS is zero.
   An explicit setting bypasses the check and the ZBIAS guard. Zero disables the move. */
static void port_pixel_begin_layer(struct port_pixel_state *state)
{
	float steps;
	if (state->depth != D3DZB_USEW)
		return;
	if (port_pixel_layers_nearer == -1.0f)
	{
		char const *asked = getenv("HALO2_PORT_LAYERS_NEARER");
		int const value = asked ? atoi(asked) : 0;
		port_pixel_layers_nearer = !asked || !*asked ? -2.0f : value > 0 ? (float)value : 0.0f;
	}
	steps = port_pixel_layers_nearer;
	if (steps < 0.0f)
	{
		if (port_layer_steps < 0 && !port_pixel_ahead && !port_visibility_serial() && port_layer_device_on())
		{
			DWORD rows[32];
			if (!port_stipple_rows(rows))
				port_layer_steps = port_layer_check();
		}
		/* (the least counts while the check is pending too, so that shapes made ahead are those that the draws need) */
		steps = (float)(port_layer_steps > port_layer_least ? port_layer_steps : port_layer_least);
		/* A separate ZBIAS already moves the corners in port_target_bias. */
		if (steps <= 0.0f || D3D__RenderState[D3DRS_ZBIAS] || !port_layer_device_on())
			return;
	}
	if (steps == 0.0f || state->writes_depth || state->depth_offset ||
		(state->depth_function != D3DCMP_LESSEQUAL && state->depth_function != D3DCMP_EQUAL))
		return;
	state->depth_function = D3DCMP_LESSEQUAL;
	state->depth_offset = 1;
	state->depth_offset_units = -steps;
}

/* Set up the draw's depth test, depth writes and clip limits.
   Use the full depth range if the device supplies no valid pair of planes. */
static void port_pixel_begin_depth(struct port_pixel_state *state)
{
	float near_plane, far_plane;
	state->depth = (int)D3D__RenderState[D3DRS_ZENABLE];
	state->depth_function = D3D__RenderState[D3DRS_ZFUNC];
	state->writes_depth = D3D__RenderState[D3DRS_ZWRITEENABLE] != 0;
	state->depth_near = 0.0f;
	state->depth_near_test = 0.0f;
	state->depth_far = (float)PORT_DEPTH_MAX;
	if (port_pixel_clip_planes(&near_plane, &far_plane))
	{
		state->depth_near = near_plane;
		state->depth_far = far_plane;
		/* with the clamp set (D3DRS_DEPTHCLIPCONTROL 0x10) a pixel past the far
		   plane is held at the end, not left out: the sky's model
		   (render_model_draw_with_nodes) lies far past it */
		if (state->depth == D3DZB_USEW && !port_depth_culled())
			state->depth_far = 3.0e38f;
		/* the triangles are cut at the near plane before they are drawn
		   (port_clip_near), so no pixel of theirs lies before it; but a pixel's
		   own w, from the triangle's plane, can come out a last bit before it
		   right at the cut, and not the same bit in both paths. The pixels are
		   tested against a plane a 1024th nearer, which none of them reaches
		   either way. The far plane needs no such adjustment because no
		   triangle is cut there. The clamp on w can still raise the far
		   limit as shown above. */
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
		if (state->texture_modes[2] == PORT_MODE_DOT_CUBE && state->texture_modes[3] != PORT_MODE_REFLECTION)
		{
			state->texture_modes[2] = 0;
			port_pixel_counts.texture_modes_unknown++;
			port_pixel_unread.modes[PORT_MODE_DOT_CUBE]++;
		}
		port_pixel_begin_kill(state);
	}
	if (state->blend && !port_pixel_blend_known(state->operation))
		port_pixel_note("graphics: a blend operation the pixel stage does not know: taken as adding");
	/* the depth test: D3DRS_ZENABLE 1 tests the window z, 2 (D3DZB_USEW,
	   which the game sets for its 3D draws, most of them in
	   render_device.cpp) tests w. The game scales its projection so w is
	   in 24-bit depth units: depth_range_apply_parameters starts with the far clip plane at
	   16777215 and the near one at near over far times 16777215. For split layers,
	   the scaled split distance replaces the near plane of the far layer or the far
	   plane of the near layer. The rasterizer adds any depth offset to w,
	   clamps it to the 24-bit range and rounds it to an integer.
	   On a depth target the device can read (the formats 0x2a and 0x2e, 24
	   bits of depth above the stencil byte). The stencil test works on that byte:
	   the reference and the byte go through D3DRS_STENCILMASK and are
	   compared (the reference on the left: render_state_set_stencil_mode's modes 3 and 4
	   ask for a byte equal or not equal to 0 under the mask), and one of
	   three operations follows (render_state_set_stencil_mode: keep, or replace with the
	   reference), within D3DRS_STENCILWRITEMASK */
	int const depth_enabled = D3D__RenderState[D3DRS_ZENABLE] == 1 || D3D__RenderState[D3DRS_ZENABLE] == D3DZB_USEW;
	if (depth_enabled || D3D__RenderState[D3DRS_STENCILENABLE])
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
			if (depth_enabled)
			{
				port_pixel_begin_depth(state);
				port_pixel_begin_offset(state);
				port_pixel_begin_layer(state);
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
	float numbers[PORT_LOD_FIELDS], rho, lod;
	if (!state->point_set)
		return 0.0f;
	port_stage_lod_numbers(&state->samplers[stage], numbers);
	rho = port_lodc_lookup_rho(stage, mode, (float const (*)[3][4])state->point, vectors,
		numbers[PORT_LOD_U_SCALE], numbers[PORT_LOD_V_SCALE]);
	lod = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	if (lod > 0.0f && !port_level_free(&state->samplers[stage]))
	{
		state->counts->lookups_minified++;
		if (lod > 0.25f)
			state->counts->lookups_past_level0++;
	}
	return lod;
}

/* Round a dot-product input to a byte, taking a half step up. */
static inline __attribute__((always_inline)) float port_pixel_channel_byte(float value)
{
	return port_floorf(port_clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

/* Convert one texel channel to a signed component of a dot-product vector, for
   mappings 1 to 3. Mapping 1 maps byte 128 to 0 and 255 to 1.
   screen_transition_distort_begin in fullscreen_passes.cpp uses it so the flat
   normal 0x8080ff gives (0, 0, 1). Mappings 2 and 3 read a two's complement
   byte b and return (b + 0.5) / 127.5 and b / 127 respectively. */
static float port_signed_byte(float value, DWORD mapping)
{
	float byte = port_pixel_channel_byte(value);
	switch (mapping)
	{
	case 1: return (byte - 128.0f) / 127.0f;
	case 2: return byte >= 128.0f ? (byte - 255.5f) / 127.5f : (byte + 0.5f) / 127.5f;
	default: return byte >= 128.0f ? (byte - 256.0f) / 127.0f : byte / 127.0f;
	}
}

/* Turn TEXEL into the vector of a dot product, as MAPPING (PSDotMapping) says.
   Mapping 0 takes red, green and blue as x, y and z unchanged. Mappings 1 to 3
   convert each of the three with port_signed_byte.

   Mappings 4 through 7 pack two 16-bit values, alpha above red and green
   above blue. Mapping 4 divides each by 65535 and sets z to 1. The others
   divide signed values by 32767 and take the nonnegative z that gives
   unit length, or 0 if x and y alone exceed it. */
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
		float high = port_pixel_channel_byte(texel[3]) * 256.0f + port_pixel_channel_byte(texel[0]);
		float low = port_pixel_channel_byte(texel[1]) * 256.0f + port_pixel_channel_byte(texel[2]);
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

/* Return the dot product of STAGE's first three coordinates (PLACE) and the
   vector that TEXEL maps to. The vector is saved in DOTS, where
   port_lookup_lod reads it. */
static float port_dot_product(struct port_pixel_state const *state, DWORD stage, float const place[4], float const texel[4],
	struct port_dots *dots)
{
	float *vector = dots->vector[stage];
	port_dot_vector(texel, state->dot_mappings[stage], vector);
	return port_lodc_dot3(place, vector);
}

/* Save this stage's dot product and calculate where to read its texture.
   Return 1 with the coordinates in PLACE if the caller should read it.
   Return 0 for PORT_MODE_DOT or a sampler that is off.
   TEXEL is the input texel selected by this stage. THIRD is the input
   texel selected by stage 3. Both come from earlier texture stages.
   PORT_MODE_DOT saves the product for later stages and leaves its color
   register at 0. PORT_MODE_DOT_FLAT uses stage 1's product and its own as
   the two coordinates of a flat texture.
   PORT_MODE_DOT_CUBE uses the products of stages 1, 2 and 3 as a cube map
   direction. It computes stage 3's product early using THIRD.
   PORT_MODE_REFLECTION reflects the eye vector about that direction to read
   a cube map.
   The eye vector holds the fourth coordinates of stages 1, 2 and 3.
   For direction n and eye vector e, the reflection is
   2 * n * dot(n, e) / dot(n, n) - e. A zero direction gives -e.
   port_lookup_lod calculates each read's level of detail at the pixel. */
static int port_dot_place(struct port_pixel_state const *state, DWORD stage, float const texture[4][4], float const texel[4],
	float const third[4], struct port_dots *dots, float place[3])
{
	DWORD const mode = state->texture_modes[stage];
	dots->product[stage] = port_dot_product(state, stage, texture[stage], texel, dots);
	if (mode == PORT_MODE_DOT)
		return 0;
	state->counts->dot_lookups++;
	if (!state->samplers[stage].on)
		return 0;
	place[0] = dots->product[1];
	place[1] = dots->product[2];
	place[2] = mode == PORT_MODE_DOT_CUBE ? port_dot_product(state, 3, texture[3], third, dots) : dots->product[3];
	if (mode == PORT_MODE_REFLECTION)
	{
		float const eye[3] = { texture[1][3], texture[2][3], texture[3][3] };
		float const length_squared = port_lodc_dot3(place, place);
		float along = port_lodc_dot3(place, eye);
		int c;
		along = length_squared > 0.0f ? 2.0f * along * (1.0f / length_squared) : 0.0f;
		for (c = 0; c < 3; c++)
			place[c] = place[c] * along - eye[c];
	}
	return 1;
}

/* the fog color of a queued draw. A draw reads the fog register's color
   from the device's render state (D3DRS_FOGCOLOR) when it is drawn; a
   queued draw is drawn after the game has gone on, and may have set
   another color since. graphics_queue.c keeps the word as it stood when
   the draw was queued. graphics_bands.c holds it on each thread that draws
   the draw (port_pixel_fog_hold), so the draw reads the color it would have read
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
   128, where the same part read as a color is over 127.5: so the four
   numbers are taken times 255 / 256. They also find the byte taken as
   signed whether the color sign asks for it or not; the game's water
   always asks, and here a part without the sign is its byte over 255.
   Choices: the stage's coordinates are over q as a flat read's are; and
   its level of detail is that of its own coordinates, without the push.

   A queued draw is drawn after the game has gone on and may have set
   other numbers, so graphics_queue.c keeps the four of each stage as
   they stood. graphics_bands.c holds them on each thread that draws the
   draw (port_pixel_push_hold), as the fog color's word above. A thread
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

/* Return 1/q to divide the texture coordinates by q.
   Return 1 when q is zero so the coordinates stay unchanged. */
static inline __attribute__((always_inline)) float port_pixel_over_q(float q)
{
	return q != 0.0f ? 1.0f / q : 1.0f;
}

/* the place mode 6 reads: the stage's coordinates over q moved by the
   texel's pair */
static void port_pixel_push(DWORD stage, float const texture[4], float const texel[4], float place[2])
{
	float m[4], over = port_pixel_over_q(texture[3]);
	port_pixel_push_numbers(stage, m);
	place[0] = texture[0] * over + (m[0] * texel[2] + m[2] * texel[1]);
	place[1] = texture[1] * over + (m[1] * texel[2] + m[3] * texel[1]);
}

/* Load the vertex colors and fog factor into the pixel program's registers. */
static inline __attribute__((always_inline)) void port_pixel_load_colors(struct port_pixel_state const *state,
	float const diffuse[4], float const specular[4], float fog, float registers[16][4])
{
	int c;
	for (c = 0; c < 4; c++)
	{
		registers[PORT_REG_V0][c] = port_clamp(diffuse[c], 0.0f, 1.0f);
		registers[PORT_REG_V1][c] = port_clamp(specular[c], 0.0f, 1.0f);
	}
	/* the fog register: the fog color (D3DRS_FOGCOLOR: render_queue.cpp
	   sets it from the scene's fog) and, in its alpha, the fog factor: the
	   vertex program's fog output weighed across the triangle, within 0 to
	   1, where 1 leaves the pixel as it is (the program's final combiner
	   mixes by it); 1 without fog */
	port_word_color(port_pixel_fog_word() | 0xff000000u, registers[PORT_REG_FOG]);
	if (state->fog)
		registers[PORT_REG_FOG][3] = port_clamp(fog, 0.0f, 1.0f);
}

/* Return 1 if the caller should read the stage's flat or volume texture.
   Return 0 if nothing is left to read: the sampler is off, or the texture is
   a depth texture, which this function has read into OUT through the shadow
   comparison. Both modes read depth textures this way, including the light
   passes' map on stage 0 in mode 2 (PSTextureModes 0x22). */
static inline __attribute__((always_inline)) int port_pixel_regular_read(struct port_pixel_state const *state,
	DWORD stage, float const coordinates[4], float out[4])
{
	struct port_sampler const *s = &state->samplers[stage];
	if (!s->on)
		return 0;
	if (s->kind != PORT_TEXEL_DEPTH24)
		return 1;
	port_sample_shadow(state, s, coordinates, state->lods[stage], out);
	return 0;
}

/* Run one texture stage, keeping its color and dot products for later stages.
   Keep the flat and volume cases separate so the mode is tested only once. */
static inline __attribute__((always_inline)) void port_pixel_run_stage(struct port_pixel_state const *state,
	DWORD stage, float const texture[4][4], float registers[16][4], struct port_dots *dots)
{
	float place[3];
	float *t = registers[PORT_REG_T0 + stage];
	struct port_sampler const *s = &state->samplers[stage];
	DWORD mode = state->texture_modes[stage];
	switch (mode)
	{
	case PORT_MODE_FLAT:
		if (port_pixel_regular_read(state, stage, texture[stage], t))
		{
			float over = port_pixel_over_q(texture[stage][3]);
			port_sample_flat(state, s, stage, texture[stage][0] * over, texture[stage][1] * over, t);
		}
		break;
	case PORT_MODE_VOLUME:
		if (port_pixel_regular_read(state, stage, texture[stage], t))
		{
			float over = port_pixel_over_q(texture[stage][3]);
			port_sample_volume(state, s, texture[stage][0] * over, texture[stage][1] * over, texture[stage][2] * over,
				state->lods[stage], t);
		}
		break;
	case PORT_MODE_CUBE:
		/* a cube map at the direction the coordinates give */
		if (s->on)
			port_sample_cube(state, stage, texture[stage],
				port_lookup_lod(state, stage, mode, (float const (*)[3])dots->vector), t);
		break;
	case PORT_MODE_COORDINATES:
	{
		int c;
		/* the coordinates themselves, as a color */
		for (c = 0; c < 4; c++)
			t[c] = port_clamp(texture[stage][c], 0.0f, 1.0f);
		break;
	}
	case PORT_MODE_BUMP:
		if (s->on)
		{
			port_pixel_push(stage, texture[stage], registers[PORT_REG_T0 + state->input_textures[stage]], place);
			port_sample_lod(state, s, 0, place[0], place[1], state->lods[stage], t);
		}
		break;
	case PORT_MODE_DOT: case PORT_MODE_DOT_FLAT: case PORT_MODE_DOT_CUBE: case PORT_MODE_REFLECTION:
		if (port_dot_place(state, stage, texture, registers[PORT_REG_T0 + state->input_textures[stage]],
			registers[PORT_REG_T0 + state->input_textures[3]], dots, place))
		{
			float const lod = port_lookup_lod(state, stage, mode, (float const (*)[3])dots->vector);
			if (mode == PORT_MODE_DOT_FLAT)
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

/* Shade one pixel and return 1 with its color in OUT.
   Without a pixel program, copy the diffuse color to OUT.
   If a texture stage kills the pixel, return 0 and leave OUT untouched. */
int port_pixel_shade(struct port_pixel_state const *state, float const diffuse[4], float const specular[4],
	float const texture[4][4], float fog, float out[4])
{
	float registers[16][4];
	if (!state->program)
	{
		/* no program: the vertex color alone */
		memcpy(out, diffuse, 4 * sizeof(float));
		return 1;
	}
	memset(registers, 0, sizeof(registers));
	port_pixel_load_colors(state, diffuse, specular, fog, registers);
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

/* a blend factor's four parts, from the source color, the destination's
   and the blend color */
static void port_factor(DWORD factor, float const source[4], float const destination[4], float const constant[4], float out[4])
{
	int c;
	for (c = 0; c < 4; c++)
	{
		float value;
		switch (factor)
		{
		case PORT_BLEND_ZERO: value = 0.0f; break;
		case D3DBLEND_ONE: value = 1.0f; break;
		case PORT_BLEND_SRC_COLOR: value = source[c]; break;
		case PORT_BLEND_INV_SRC_COLOR: value = 1.0f - source[c]; break;
		case D3DBLEND_SRCALPHA: value = source[3]; break;
		case D3DBLEND_INVSRCALPHA: value = 1.0f - source[3]; break;
		case PORT_BLEND_DEST_ALPHA: value = destination[3]; break;
		case PORT_BLEND_INV_DEST_ALPHA: value = 1.0f - destination[3]; break;
		case PORT_BLEND_DEST_COLOR: value = destination[c]; break;
		case PORT_BLEND_INV_DEST_COLOR: value = 1.0f - destination[c]; break;
		case PORT_BLEND_SRC_ALPHA_SAT:
			value = c == 3 ? 1.0f : (source[3] < 1.0f - destination[3] ? source[3] : 1.0f - destination[3]);
			break;
		case D3DBLEND_CONSTANTCOLOR: value = constant[c]; break;
		case PORT_BLEND_INV_CONSTANT_COLOR: value = 1.0f - constant[c]; break;
		case D3DBLEND_CONSTANTALPHA: value = constant[3]; break;
		case D3DBLEND_INVCONSTANTALPHA: value = 1.0f - constant[3]; break;
		default: value = 1.0f; break;
		}
		out[c] = value;
	}
}

/* The alpha test rounds to a byte in the current rounding mode, including at ties. */
static inline __attribute__((always_inline)) long port_pixel_alpha_byte(float alpha)
{
	return port_whole_of(port_clamp(alpha, 0.0f, 1.0f) * 255.0f);
}

unsigned port_pixel_alpha_close(struct port_pixel_state const *state, float const color[4])
{
	long apart;
	if (!state->alpha_test)
		return 0;
	apart = port_pixel_alpha_byte(color[3]) - (long)state->alpha_reference;
	if (apart < 0)
		apart = -apart;
	return apart <= 1 ? PORT_CLOSE_ALPHA : apart <= 4 ? PORT_CLOSE_ALPHA_FOUR : 0;
}

int port_pixel_finish(struct port_pixel_state const *state, float color[4], DWORD destination)
{
	if (state->alpha_test)
	{
		DWORD alpha = (DWORD)port_pixel_alpha_byte(color[3]);
		if (!port_compare(state->alpha_function, alpha, state->alpha_reference))
		{
			state->counts->alpha_tested_out++;
			return 0;
		}
	}
	if (state->blend)
	{
		float destination_color[4], constant_color[4], source_factor[4], destination_factor[4];
		int c;
		port_word_color(destination, destination_color);
		port_word_color(state->blend_color, constant_color);
		port_factor(state->source_factor, color, destination_color, constant_color, source_factor);
		port_factor(state->destination_factor, color, destination_color, constant_color, destination_factor);
		for (c = 0; c < 4; c++)
		{
			float const weighted_source = color[c] * source_factor[c];
			float const weighted_destination = destination_color[c] * destination_factor[c];
			float result;
			/* Min and max compare the original channels before weighting. */
			switch (state->operation)
			{
			case PORT_BLEND_OP_MIN: result = color[c] < destination_color[c] ? color[c] : destination_color[c]; break;
			case PORT_BLEND_OP_MAX: result = color[c] > destination_color[c] ? color[c] : destination_color[c]; break;
			case PORT_BLEND_OP_SUBTRACT: result = weighted_source - weighted_destination; break;
			case PORT_BLEND_OP_REVERSE_SUBTRACT: result = weighted_destination - weighted_source; break;
			default: result = weighted_source + weighted_destination; break; /* add (0x8006) */
			}
			color[c] = port_clamp(result, 0.0f, 1.0f);
		}
		state->counts->blended++;
	}
	return 1;
}

/* Gathers the sampler settings that port_stage_lod uses to calculate a
   stage's level of detail. Software drawing and the backend's shader share
   these settings. */
void port_stage_lod_numbers(struct port_sampler const *s, float numbers[PORT_LOD_FIELDS])
{
	int mip_reads = s->on && s->mip_reads;
	float last = (float)(s->mip_levels - 1);
	numbers[PORT_LOD_U_SCALE] = s->linear ? 1.0f : (float)s->width;
	numbers[PORT_LOD_V_SCALE] = s->linear ? 1.0f : (float)s->height;
	numbers[PORT_LOD_BIAS] = s->on ? s->lod_bias : 0.0f;
	numbers[PORT_LOD_LAST] = last;
	numbers[PORT_LOD_FIRST] = s->max_level < s->mip_levels ? (float)s->max_level : last;
	numbers[PORT_LOD_MIP_READS] = mip_reads ? 1.0f : 0.0f;
	numbers[PORT_LOD_HELD] = mip_reads && s->max_level > 0 ? 1.0f : 0.0f;
	numbers[PORT_LOD_MIP_LINEAR] = s->mip_filter == D3DTEXF_LINEAR ? 1.0f : 0.0f;
}

/* Calculates the texture level and selects the filter for one stage.
   The level is log2 of the larger coordinate change across or down one
   pixel, in level 0 texels, plus the stage's bias. RHO is that change squared.
   HALF_LOG is half the base 2 logarithm of RHO. port_lookup_lod works this out
   per pixel for cube maps and dot-product reads.

   A result of 0 selects magnification at level 0. A result above 0 selects
   the minifying filter. For a minified stage, return 0.25 if the stage
   reads no mip levels or point mip filtering rounds to level 0.
   With linear mip filtering and two available levels, 0.25 instead gives
   level 1 a quarter of the weight and level 0 the rest.
   A stage that reads mip levels keeps the level between its first allowed
   level and the last level. Linear mip filtering blends adjacent levels.
   Point filtering rounds to the nearest level.
   If the first allowed level is past level 0 (numbers[PORT_LOD_HELD]), the stage
   always uses the minifying filter and reads no earlier level. */
float port_stage_lod(float rho, float half_log, float const numbers[PORT_LOD_FIELDS])
{
	float exact = half_log + numbers[PORT_LOD_BIAS], nearest;
	int minified = numbers[PORT_LOD_HELD] > 0.5f || (numbers[PORT_LOD_BIAS] != 0.0f ? exact > 0.0f : rho > 1.0f);
	if (!minified)
		return 0.0f;
	if (!(numbers[PORT_LOD_MIP_READS] > 0.5f))
		return 0.25f;
	if (!(exact < numbers[PORT_LOD_LAST]))
		exact = numbers[PORT_LOD_LAST];
	if (exact < numbers[PORT_LOD_FIRST])
		exact = numbers[PORT_LOD_FIRST];
	if (numbers[PORT_LOD_MIP_LINEAR] > 0.5f)
		return exact;
	nearest = port_floorf(exact + 0.5f);
	return nearest >= 1.0f ? nearest : 0.25f;
}

/* HALO2_PORT_RASTER_SETUP controls which triangle levels need a logarithm.
   With 1 or the default, compute it for a nonzero bias or a minified stage
   that reads mip levels. Otherwise port_stage_lod can choose 0 or 0.25
   without it, even for an inactive stage. With 0, compute it for every
   stage whose level is set here. With check, compare both results and
   report the counts on stderr under "graphics: triangle levels check".
   The plane checks in graphics_planes.c register their own report on
   first use so either check can run alone. */
static int port_lods_mode_value = -1;
static unsigned long port_lods_counts[3];   /* triangles compared, different, logs left out */

static void port_lods_last_report(void);

static __attribute__((noinline)) int port_lods_mode_read(void)
{
	static int told;
	int mode = port_graphics_check_mode(getenv("HALO2_PORT_RASTER_SETUP"));
	__atomic_store_n(&port_lods_mode_value, mode, __ATOMIC_RELAXED);
	if (mode == 2)
		port_at_end(port_lods_last_report, &told);
	return mode;
}

static inline __attribute__((always_inline)) int port_lods_mode(void)
{
	int mode = __atomic_load_n(&port_lods_mode_value, __ATOMIC_RELAXED);
	return mode >= 0 ? mode : port_lods_mode_read();
}

static void port_lods_report(char const *when)
{
	fprintf(stderr, "graphics: triangle levels check: %s%lu triangles' levels worked out both ways, %lu different; "
		"%lu stages' logarithms left out\n", when, port_lods_counts[0], port_lods_counts[1], port_lods_counts[2]);
}

static void port_lods_last_report(void)
{
	if (__atomic_load_n(&port_lods_mode_value, __ATOMIC_RELAXED) == 2 && port_lods_counts[0])
		port_lods_report("at the end, ");
}

/* Scale a triangle's texture gradients to level 0 texels and take the larger squared length. */
static inline __attribute__((always_inline)) float port_triangle_rho(float const dx[4], float const dy[4],
	float const numbers[PORT_LOD_FIELDS])
{
	return port_lodc_rho(dx[0] * numbers[PORT_LOD_U_SCALE], dx[1] * numbers[PORT_LOD_V_SCALE],
		dy[0] * numbers[PORT_LOD_U_SCALE], dy[1] * numbers[PORT_LOD_V_SCALE]);
}

/* Calculate the triangle's levels and return 1 if any exceeds 0.25.
   Cube maps and dot-product reads get zero here and a level at each pixel.
   With SKIPPED, count and omit logarithms that cannot affect the result.
   With NULL, evaluate the logarithm for every stage whose level is set here. */
static inline __attribute__((always_inline)) int port_pixel_lods_read(struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES], unsigned *skipped)
{
	DWORD stage;
	int past = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		float numbers[PORT_LOD_FIELDS], rho, half_log = 0.0f;
		if (port_pixel_mode_uses_lookup_lod(state->texture_modes[stage]))
		{
			lods[stage] = 0.0f;
			continue;
		}
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		rho = port_triangle_rho(dtdx[stage], dtdy[stage], numbers);
		/* port_stage_lod's reads of half_log: the bias's test, then the
		   level of a minified stage that reads its levels */
		if (!skipped || numbers[PORT_LOD_BIAS] != 0.0f ||
			(numbers[PORT_LOD_MIP_READS] > 0.5f && (numbers[PORT_LOD_HELD] > 0.5f || rho > 1.0f)))
			/* Supply log2(0) directly to avoid the library's slow path and error flags. */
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
   Mode 2 also compares both methods and keeps the plain result. It reports
   at each of the first 20 differences and at every 1048576th comparison.
   The default path skips this function. */
static __attribute__((noinline)) int port_pixel_lods_other(int mode, struct port_pixel_state const *state,
	float const dtdx[4][4], float const dtdy[4][4], float lods[PORT_TEXTURE_STAGES])
{
	int past = port_pixel_lods_read(state, dtdx, dtdy, lods, NULL);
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
	/* Keep coordinates and changes for cube maps, dot products and reads along a slant. */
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
		float numbers[PORT_LOD_FIELDS], uv[2][3], rho;
		int k;
		if (!(planes->stages & (1u << stage)))
			continue;
		port_stage_lod_numbers(&state->samplers[stage], numbers);
		for (k = 0; k < 2; k++)
			port_lodc_value(planes->p[stage][k], across, down, w, planes->q[1], planes->q[2], uv[k]);
		rho = port_lodc_rho(uv[0][1] * numbers[PORT_LOD_U_SCALE], uv[1][1] * numbers[PORT_LOD_V_SCALE],
			uv[0][2] * numbers[PORT_LOD_U_SCALE], uv[1][2] * numbers[PORT_LOD_V_SCALE]);
		lods[stage] = port_stage_lod(rho, 0.5f * port_log2(rho), numbers);
	}
}

/* Return the number of texture reads for STAGE under the anisotropic filter,
   from 1 to MOST. Write their level of detail to *lod and their direction
   and extent in u and v to STEP. For one read, set STEP to zero.
   Use the coordinate changes across and down one pixel that
   port_pixel_lods_at saves. Measure both lengths in level 0 texels.
   If the longer length exceeds one texel, divide it by the shorter
   length and round up to get the read count, up to MOST. A zero shorter
   length gives MOST in this case. Otherwise take one read.
   Spread multiple reads along the longer change. Choose the level from
   the shorter length or the longer length divided by MOST, whichever
   is greater. The code compares squared lengths to avoid square roots.
   A triangle without planes gets one read at the stage's level.
   NUMBERS holds the settings from port_stage_lod_numbers.
   port_pixel_spreads identifies the stages that may take several reads. */
unsigned port_spread_of(struct port_pixel_state const *state, DWORD stage, float const numbers[PORT_LOD_FIELDS], DWORD most,
	float *lod, float step[2])
{
	float const *x = state->point[stage][1], *y = state->point[stage][2];
	float ux, vx, uy, vy, a, b, rho, shorter, least;
	unsigned count = 1, k;
	*lod = state->lods[stage];
	step[0] = step[1] = 0.0f;
	if (!state->point_set)
		return 1;
	ux = x[0] * numbers[PORT_LOD_U_SCALE];
	vx = x[1] * numbers[PORT_LOD_V_SCALE];
	uy = y[0] * numbers[PORT_LOD_U_SCALE];
	vy = y[1] * numbers[PORT_LOD_V_SCALE];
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
	case PORT_PIXEL_STENCIL_INCREMENT_SATURATE: value = old < 255 ? old + 1 : 255; break;
	case PORT_PIXEL_STENCIL_DECREMENT_SATURATE: value = old > 0 ? old - 1 : 0; break;
	case PORT_PIXEL_STENCIL_INVERT: value = ~old; break;
	case PORT_PIXEL_STENCIL_INCREMENT_WRAP: value = old + 1; break;
	case PORT_PIXEL_STENCIL_DECREMENT_WRAP: value = old - 1; break;
	default: return word;                       /* keep (D3DSTENCILOP_KEEP), and any other */
	}
	return (word & ~state->stencil_write_mask) | (value & state->stencil_write_mask);
}
