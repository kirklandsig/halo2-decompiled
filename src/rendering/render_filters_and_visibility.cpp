// @flags /O2 /arch:SSE /Gr
/* Sets up materials, tests what can be seen and filters the finished picture. The subjects, and where to begin:
   - Materials: the shader_state_ functions choose the textures, the device settings and the pixel program of a pass,
     which draws a material once. shader_pass_apply (shader_pass_parameters.cpp) calls them as needed and applies
     the textures. It sends the program when the pass definition or variant changes or a switch is refreshed.
     Otherwise it sends just the pixel constants marked for upload.
     A sampler controls how a texture is read. Combiner stages
     mix colors or alpha values to make a pixel. The parameter state of these functions, an s_shader_pass_state
     (shader_pass_state.h), is the record of the last material and pass, with their textures and pixel program.
   - Visibility: lens flares and water draw a test shape while the device counts its visible pixels. The renderer
     checks for the count two frames later. It uses the updated fraction for flares, but decides whether to draw
     water before reading the results. Each test has a slot
     (visibility_slot.h), which keeps the data to draw the shape and the visible fraction. The steps of a frame are
     visibility_slots_begin_frame, visibility_slots_begin_view, visibility_slot_find_or_add, visibility_slots_draw
     and visibility_slots_read_results. Begin at visibility_slots_draw.
   - Light: light_samples_evaluate_at_point gives the baked or animated light at a point of the level.
   - Filters: blur, glow (bloom), depth of field and the fade of a saved picture stand at the end. Begin at
     render_filter_blur. timed_effect_get_value reads a value that scripts animate.
     luminance_filter_set_states sets up the brightness measurement.
   - Smaller parts: the stencil, stipple and other device states, the end of a render pass (render_mode_end), the start
     and end of a level section (render_bsp_begin and render_bsp_end), lines (immediate_draw_line_strip)
     and the weather's shader. */

#include <limits.h>
#include "lightmap_object_lookup.h"
#include "render_state_cache.h"
#include "shader_pass_records.h"
#include "geometry_materials.h"
#include "bitmap_sequences.h"
#include "shader_pass_state.h"
#include "default_palette.h"
#include "render_globals_definition.h"
#include "shader_cache_block.h"
#include "visibility_test_storage.h"
#include "view_context_storage.h"

#include "base_definitions.h"
#include "packed_shader_alpha.h"
#include "frame_storage.h"
#include "depth_of_field_layers.h"
#include "animated_light_sample.h"
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "sampler_state.h"
#include "globals.h"
#include "real_math_types.h"
#include "timed_effect.h"
#include "lens_flares.h"
#include "visibility_slot.h"
#include "game_state_memory.h"
#include "crc.h"
#include "data_array.h"

#include "render_device.h"
#include "color_packing.h"
#include "fixed_hash_table.h"
#include "visibility_slots.h"
#include "shader_pass_parameters.h"
#include "render_filters_and_visibility.h"
#include "vertex_inputs.h"
#include "hs_game_evaluators.h"
#include "bloom_overrides.h"
#include "spherical_harmonics.h"
#include "fullscreen_passes.h"
#include "texture_creation.h"
#include "render_pass_states.h"
#include "bit_vector.h"
#include "render_queue.h"
#include "render_lights_shadows_sky.h"
#include "render_mode_pass.h"
#include "cutscene_state.h"
#include "vector_magnitudes.h"
#include "value_limits.h"
#include "pixel_shader_words.h"
#include "device_push_words.h"

#define k_texture_frame_tolerance 0.0001f
#define k_texture_detail_half_level 0.5f
#define k_maximum_texture_detail_bias 4.0f
#define k_maximum_texture_detail_level 2.0f
#define k_line_width_one 0x3f800000  // The device takes the bits of 1.0f.
#define k_shadow_blur_passes 2.0f
#define k_shadow_blur_distortion 2.0f
#define k_shadow_blur_falloff 0.5f
#define k_visibility_pixel_limit 65535
#define k_light_sample_search_distance_squared 1048576.0f
#define k_pixel32_alpha_green_mask 0xff00ff00
// Packed colors have one byte per channel, with green between red and blue.
enum { k_line_red_blue_shift = 2 * CHAR_BIT };
// The argument of D3D::SetFence when a primitive ends. The code does not show what the flag means.
enum { k_primitive_end_fence_flags = 1 };
#define k_luminance_weights 0xff4c961c
#define k_radial_blur_first_weight_scale 0.01666f
#define k_radial_blur_inner_weight 0.33f
#define k_depth_blur_mix_exponent 0.33f
#define k_default_blur_alpha_boost 0.4f

namespace D3D
{
	struct CDevice
	{
		static dword m_PushSegmentSize;
	};

	dword WINAPI SetFence(dword flags);
	dword volatile *WINAPI MakeRequestedSpace(dword fallback_size, dword requested_size);
}

/* Rounds down: truncates, then subtracts one when the value was negative and not whole. */
PRIVATE __forceinline long texture_floor(real value)
{
	__asm
	{
		movss xmm0, value
		cvttss2si eax, xmm0
		cvtsi2ss xmm1, eax
		cmpneqss xmm1, xmm0
		cmpltss xmm0, g_math_real_zero
		andps xmm0, xmm1
		movmskps ecx, xmm0
		sub eax, ecx
	}
}

/* Requests the bitmaps of the stages in texture_stage_mask for the next draw. A stage without a tag is skipped.
   The frame of an animated bitmap wraps at the bitmap count. A negative frame can leave a negative remainder, for
   which the request gives the default bitmap.
   Detail levels run from 0 (finest) to 2. Even a failed request records the level,
   so only a finer level triggers another request. */
// @retail 0x1b0a0
void __stdcall shader_state_bind_textures(s_shader_pass_state *state)
{
	dword remaining = state->texture_stage_mask;
	while (remaining)
	{
		// The lowest stage that is left
		long index;
		__asm
		{
			bsf ecx, remaining
			mov index, ecx
		}
		s_shader_texture_slot *slot = SHADER_STATE_SLOT(state, index);
		if (slot->bitmap_tag != NONE)
		{
			long bitmap_index = 0;
			real bias = 0.0f;
			if (!(fabs(slot->frame) < k_texture_frame_tolerance))
			{
				long count = g_tag_instances[slot->bitmap_tag & k_tag_index_mask].bitmap->bitmap_count;
				bitmap_index = texture_floor((real)fmod(slot->frame, count));
			}
			// A greater bias favors a smaller, coarser image. Taking off half a level favors the finer one.
			if (!(slot->flags & (long)k_shader_texture_skips_detail_bias_flag))
			{
				real adjusted = 0.0f;
				if (!g_render_view_storage.uses_detail_override)
					adjusted = PIN(slot->detail_bias + state->scale_bias - k_texture_detail_half_level,
						0.0f, k_maximum_texture_detail_bias);
				bias = adjusted;
			}
			// The whole level only decides whether to ask again. The request takes the exact bias.
			real level = (real)texture_floor(bias);
			long level_index = (long)PIN(level, 0.0f, k_maximum_texture_detail_level);
			if (slot->detail_level > (real)level_index)
			{
				texture_stage_bind_tag_bitmap(slot->bitmap_tag, (short)bitmap_index, (short)index, bias);
				slot->detail_level = (real)level_index;
			}
		}
		remaining &= ~(1 << index);
	}
}

hash_table *g_transparent_plane_table;
s_render_depth_layer g_render_current_depth_layer;
real g_visibility_slot_byte_scale;
// Startup copies the constant 1/255 into writable storage for visibility tests.
static bool const initialize_byte_fraction_scale = (g_visibility_slot_byte_scale = g_visibility_byte_fraction_scale, true);
dword g_render_state_cache[k_render_state_cache_count];
D3DPIXELSHADERDEF g_render_pixel_shader_definition;
short g_render_stencil_mode = NONE;

// Writes a range of the render states of a shader pass to the device, without a note in g_render_state_cache.
// A range packs the first index in a table and the count into one word (shader_pass_records.h).
// @retail 0x18900
void __stdcall shader_state_apply_render_states(s_shader_pass_state const *state, word const *range)
{
	s_shader_render_state const *entry = TABLE_ENTRY(s_shader_render_state, state->pass_definition->render_states, SHADER_RANGE_FIRST(*range));
	for (long i = 0; i < SHADER_RANGE_COUNT(*range); ++entry, i++)
		D3DDevice_SetRenderStateNotInline((D3DRENDERSTATETYPE)entry->state, entry->value);
}

// Forgets the pass and its texture bindings, so the next shader pass reloads its fixed settings.
// Before that it writes the
// closing render states of the variant, the pass's current version. Those are fixed values from the pass's tag.
// @retail 0x16b10
void shader_state_reset(s_shader_pass_state *state)
{
	if (state->variant)
		shader_state_apply_render_states(state, &state->variant->closing_render_state_range);
	state->material = 0;
	state->tables = 0;
	state->stage_group = 0;
	state->pass = 0;
	state->fixed_values = 0;
	state->pass_definition = 0;
	state->variant = 0;
	state->material_tag = NONE;
	state->dirty_switch_mask = NONE;
	for (long i = 0; i < k_texture_stage_count; i++)
	{
		state->slots[i].bitmap_tag = NONE;
		state->slots[i].detail_level = k_shader_texture_unbound_level;
	}
}

// Copies the tag, frame and detail bias of material bitmaps into the material's texture slots.
// The range selects entries in fixed_value_targets. Each entry names a source bitmap and a
// destination texture slot. A missing bitmap gets the default from the render globals.
// @retail 0x16f60
void shader_state_load_bitmaps(s_shader_pass_state *state, word const *range)
{
	long i = 0;
	s_material_bitmap *bitmaps = state->material->bitmaps;
	s_shader_value_target *target = TABLE_ENTRY(s_shader_value_target, state->tables->fixed_value_targets, SHADER_RANGE_FIRST(*range));
	for (; i < SHADER_RANGE_COUNT(*range); ++target, ++i)
	{
		s_shader_texture_slot *slot = SHADER_STATE_TEXTURE_SLOT(state, target->texture);
		if (TABLE_ENTRY(s_material_bitmap, bitmaps, target->source)->bitmap_tag_index != NONE)
		{
			s_material_bitmap *source = TABLE_ENTRY(s_material_bitmap, bitmaps, target->source);
			slot->bitmap_tag = source->bitmap_tag_index;
			slot->frame = (real)source->bitmap_index_long;
			slot->detail_bias_bits = source->detail_bias_bits;
		}
		else
		{
			slot->bitmap_tag = render_globals_get()->default_bitmap.tag_index;
			slot->frame = 0.0f;
			slot->detail_bias = 0.0f;
		}
		slot->detail_level = k_shader_texture_unbound_level;
	}
}

enum
{
	k_stencil_no_bits = 0,
	k_stencil_bit_0 = 1,
	k_stencil_bit_1 = 2,
	k_stencil_low_bits = k_stencil_bit_0 | k_stencil_bit_1,
	k_stencil_all_bits = 255,
};

// Sets how drawing uses the stencil, a byte beside the depth of each pixel, and remembers the mode.
// The two write modes put 0 or 255 where something is drawn. The bit modes draw only where bits are set or clear.
// _stencil_mode_bit_0_clear_sets_bit_1 also sets bit 1 where bit 0 is clear and the depth test passes.
// @retail 0x15370
void render_state_set_stencil_mode(short mode)
{
	switch (mode)
	{
	case _stencil_mode_off:
		device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
		g_render_stencil_mode = mode;
		return;
	case _stencil_mode_write_0:
	case _stencil_mode_write_255:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		device_state_write_cached(D3DRS_STENCILREF, mode == _stencil_mode_write_0 ? k_stencil_no_bits : k_stencil_all_bits);
		device_state_write_cached(D3DRS_STENCILMASK, k_stencil_all_bits);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, k_stencil_all_bits);
		g_render_stencil_mode = mode;
		return;
	case _stencil_mode_bit_0_clear:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		device_state_write_cached(D3DRS_STENCILREF, k_stencil_no_bits);
		device_state_write_cached(D3DRS_STENCILMASK, k_stencil_bit_0);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, k_stencil_no_bits);
		g_render_stencil_mode = mode;
		return;
	case _stencil_mode_bit_0_set:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_NOTEQUAL);
		device_state_write_cached(D3DRS_STENCILREF, k_stencil_no_bits);
		device_state_write_cached(D3DRS_STENCILMASK, k_stencil_bit_0);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, k_stencil_no_bits);
		g_render_stencil_mode = mode;
		return;
	case _stencil_mode_bit_0_clear_sets_bit_1:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		device_state_write_cached(D3DRS_STENCILREF, k_stencil_bit_1);
		device_state_write_cached(D3DRS_STENCILMASK, k_stencil_bit_0);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, k_stencil_bit_1);
		g_render_stencil_mode = mode;
		return;
	case _stencil_mode_bits_0_and_1_clear:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		device_state_write_cached(D3DRS_STENCILREF, k_stencil_no_bits);
		device_state_write_cached(D3DRS_STENCILMASK, k_stencil_low_bits);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, k_stencil_no_bits);
		g_render_stencil_mode = mode;
		return;
	}
	g_render_stencil_mode = mode;
}

// Turns the device's stippling on or off. Stippling leaves out pixels by a pattern to stand for opacity.
// _stipple_mode_sample_alpha turns on the device's sample alpha instead. No mode turns on both.
// @retail 0x15680
void render_state_set_stipple_mode(short mode)
{
	switch (mode)
	{
	case _stipple_mode_off:
		device_state_write_cached(D3DRS_STIPPLEENABLE, FALSE);
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
		break;
	case _stipple_mode_on:
		device_state_write_cached(D3DRS_STIPPLEENABLE, TRUE);
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
		break;
	case _stipple_mode_sample_alpha:
		device_state_write_cached(D3DRS_STIPPLEENABLE, FALSE);
		device_state_write_cached(D3DRS_SAMPLEALPHA, k_sample_alpha_on);
		break;
	}
}


// Allocates the settings with which scripts override the bloom of a cutscene (the glow around bright areas), in
// the saved game state. A value of -1 is not set and leaves the usual one in place.
// @retail 0x20eb0
void bloom_overrides_allocate(void)
{
	long size = sizeof(s_bloom_overrides);
	byte *memory = g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;
	g_game_state_globals.cpu_allocation_size += size;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &size, sizeof(size));
	s_bloom_overrides *state = (s_bloom_overrides *)memory;
	g_bloom_overrides = state;
	state->is_enabled = false;
	state->reset_requested = false;
	state->blur_pass_count = -1.0f;
	state->brightness_threshold = -1.0f;
	state->strength = -1.0f;
	state->falloff = -1.0f;
	state->brightness_weight = -1.0f;
	state->source_blending_enabled = true;
	state->discards_destination = false;
	state->composite_alpha = -1.0f;
	state->blur_alpha_boost = -1.0f;
	state->unused_script_flag = false;
}

// Starts a frame's visibility tests: no view is selected and no slot is requested yet. Drawing requests the
// slots it needs, and reading a view's results releases the others.
// A nonnegative frame qualifies if it advances or the saved frame is zero. The unused frame modes also accept
// repeats but read no results. Other frames turn the tests off and leave the requests as they are.
// @retail 0x206a0
void visibility_slots_begin_frame(void)
{
	long frame = g_render_frame_count;
	if (frame >= 0 &&
		(((g_frame_parameters.mode >= k_first_unused_frame_mode && g_frame_parameters.mode <= k_last_unused_frame_mode) &&
			frame == g_visibility_test_storage.frame) ||
			frame > g_visibility_test_storage.frame || !g_visibility_test_storage.frame))
	{
		for (long i = 0; i < k_visibility_slot_count; i++)
			g_visibility_test_storage.visibility.slots[i].is_requested = false;
		g_visibility_test_storage.frame = frame;
		g_visibility_test_storage.active = true;
		// The test goes through a long read as a byte to match the original's code.
		long is_unused_mode = 1;
		if (g_frame_parameters.mode < k_first_unused_frame_mode || g_frame_parameters.mode > k_last_unused_frame_mode)
			is_unused_mode = 0;
		g_visibility_test_storage.can_read_visibility = !(byte)is_unused_mode;
	}
	else
		g_visibility_test_storage.active = false;
	g_visibility_test_storage.view_index = NONE;
}

// Returns one of the 32 effect values that scripts animate, clamped to [0, 1]. The value moves in a straight line from
// its start to its end between two times. Equal times select the start value. Without effect state, or for an
// index out of range, the result is 0.
// @retail 0x20560
real timed_effect_get_value(long index)
{
	real result = 0.0f;

	if (g_timed_effect_globals && index >= 0 && index < k_timed_effect_value_count)
	{
		real fraction = 0.0f;

		if (g_timed_effect_globals->times[index][_timed_effect_value_end] !=
			g_timed_effect_globals->times[index][_timed_effect_value_start])
		{
			fraction = (real)PIN((g_frame_parameters.time - g_timed_effect_globals->times[index][_timed_effect_value_start]) /
				(g_timed_effect_globals->times[index][_timed_effect_value_end] -
					g_timed_effect_globals->times[index][_timed_effect_value_start]), 0.0, 1.0);
		}

		result = (1.0f - fraction) * g_timed_effect_globals->values[index][_timed_effect_value_start] +
			g_timed_effect_globals->values[index][_timed_effect_value_end] * fraction;
		result = PIN(result, 0.0f, 1.0f);
	}

	return result;
}

// Selects the view for the visibility tests that follow. If tests are off or a depth layer draws (the near or far part
// of a view with depth of field), releases all slots instead. Passing NONE does nothing.
// @retail 0x20720
void visibility_slots_begin_view(long view_index)
{
	if (view_index == NONE)
		return;
	if (g_visibility_test_storage.active && !g_render_current_depth_layer.mode)
		g_visibility_test_storage.view_index = view_index;
	else
	{
		for (long index = 0; index < g_visibility_test_storage.visibility.count; index++)
			visibility_slot_release(index);
	}
}

// Updates how much of this view's flares and water can be seen, and releases the slots that nobody requested in this
// frame. Does so at most once per view per frame, while tests and result reads are enabled and a view is selected.
// Three sets of tests, which all views share, take turns by frame. The renderer checks the set from two frames
// ago. A pending test can delay reuse of its number, so the result can be older.
// The target is 256 times the visible pixel count divided by the latest stored area, rounded down and capped
// at 255. The area is capped at 65535. Zero area clears visibility. Otherwise a positive count keeps the
// stored byte at least 1. Water takes the target directly. Flares move halfway down or 1/8 up toward it.
// Tag flags can increase these steps to 15/16 down or 1/2 up. The new fraction rounds down, so a rising flare
// can stop up to 7/255 short of the fraction.
// @retail 0x20770
void visibility_slots_read_results(void)
{
	if (g_visibility_test_storage.active && g_visibility_test_storage.can_read_visibility &&
		g_visibility_test_storage.view_index != NONE)
	{
		// Only once a frame for each view
		long frame = g_render_frame_count;
		long view_index = g_visibility_test_storage.view_index;

		if (frame > g_visibility_test_storage.frames[view_index])
		{
			// The set after this frame's own is the one of two frames ago.
			long set = (frame + 1) % k_visibility_test_frame_count;

			for (long i = 0; i < g_visibility_test_storage.visibility.count; i++)
			{
				s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[i];

				if (view_index == slot->view_index)
				{
					if (slot->is_requested)
					{
						// A pending test leaves the previous visibility unchanged.
						long count = 0;
						if ((1 << (i & (long)k_visibility_slot_bit_mask)) &
							g_visibility_test_storage.visibility.bitsets[set][i >> (long)k_visibility_slot_word_shift])
						{
							ULONGLONG timestamp;

							if (D3DDevice_GetVisibilityTestResult(i * k_visibility_test_frame_count + set, (UINT *)&count, &timestamp) == S_OK)
							{
								// total_pixels is the latest reference area, capped at 65535.
								// The count can belong to an older test.
								if (slot->total_pixels > 0)
								{
									real ratio = (real)count / (real)slot->total_pixels;
									ratio = PIN(ratio, 0.0f, 1.0f);
									ratio = ratio * 256.0f;
									dword target = (dword)PIN(ratio, 0.0f, 255.0f);

									// Each flare can fade in and out at different rates.
									if (((1 << slot->kind) & k_visibility_slots_flares) || slot->kind == _visibility_slot_second_flare_test)
									{
										bool fades_in_faster = false;
										bool fades_out_faster = false;
										dword current;

										if (slot->size >= sizeof(s_lens_flare_record) && ((s_lens_flare_record *)slot->data)->tag != NONE)
										{
											s_lens_flare_definition *definition = (s_lens_flare_definition *)g_tag_instances[
												((s_lens_flare_record *)slot->data)->tag & k_tag_index_mask].bytes;
											fades_in_faster = TEST_FIELD_BIT(definition->fades_in_faster);
											fades_out_faster = TEST_FIELD_BIT(definition->fades_out_faster);
										}

										current = slot->visible_fraction;
										if (current > target)
										{
											if (fades_out_faster)
												slot->visible_fraction = (target * 15 + current) >> 4;
											else
												slot->visible_fraction = (current + target) >> 1;
										}
										else if (current < target)
										{
											if (fades_in_faster)
												slot->visible_fraction = (current + target) >> 1;
											else
												slot->visible_fraction = (current * 7 + target) >> 3;
										}
									}
									else
									{
										slot->visible_fraction = target;
									}

									// Even one visible pixel keeps the fraction above zero.
									if (count > 0)
										slot->visible_fraction = (slot->visible_fraction < 1) ? 1 : slot->visible_fraction;
								}
								else
								{
									slot->visible_fraction = 0;
								}
							}
						}
					}
					else  // nobody asked for it in this frame
					{
						visibility_slot_release(i);
					}
				}
			}

			g_visibility_test_storage.frames[view_index] = frame;
		}
	}
}

// Finds the slot of a visibility test, or takes a free one for it, and returns its index. The key says which flare or
// water of which view is tested. The first request per frame copies the data that the draw callback needs.
// Callers must fit it in 24 bytes.
// Returns NONE if tests are off, no view is selected, the frame is scaled, a depth layer draws or a new test
// finds all 511 slots taken.
// @retail 0x209b0
long visibility_slot_find_or_add(s_slot_key *key, const void *data, long size)
{
	if (!g_visibility_test_storage.active || g_visibility_test_storage.view_index == NONE ||
		g_frame_storage.scaled || g_render_current_depth_layer.mode)
		return NONE;

	long index;
	s_visibility_slot *slot;
	bool found = false;

	// A matching test keeps its visibility across frames.
	for (index = 0; index < g_visibility_test_storage.visibility.count; index++)
	{
		slot = &g_visibility_test_storage.visibility.slots[index];
		if (slot->used && key->for_first_person == slot->for_first_person &&
			key->view_index == slot->view_index && key->kind == slot->kind &&
			key->owner_index == slot->owner_index && key->flare_index == slot->flare_index)
		{
			found = true;
			break;
		}
	}

	// A new test takes the first free slot.
	if (!found)
	{
		for (index = 0; index < k_visibility_slot_count; index++)
		{
			slot = &g_visibility_test_storage.visibility.slots[index];
			if (!slot->used)
			{
				found = true;
				break;
			}
		}
		if (found)
		{
			visibility_slot_release(index);
			slot->for_first_person = key->for_first_person != 0;
			slot->view_index = key->view_index;
			slot->kind = key->kind;
			slot->owner_index = key->owner_index;
			slot->flare_index = key->flare_index;
			if (index + 1 > g_visibility_test_storage.visibility.count)
				g_visibility_test_storage.visibility.count = index + 1;
		}
	}

	if (!found)
		return NONE;

	// Later requests this frame keep the first request's data.
	slot = &g_visibility_test_storage.visibility.slots[index];
	if (!slot->is_requested)
	{
		slot->size = size;
		slot->used = 1;
		slot->is_requested = 1;
		if (size > 0)
			memcpy(slot->data, data, size);
	}

	return index;
}

// Links a flare's slot to the slot of its second, smaller test, so that visibility_slot_get_fraction can multiply their
// visible fractions. Passing NONE as linked_index clears the link.
// Does nothing without active tests and a selected view, or if an index is out of range.
// @retail 0x20b40
void visibility_slot_set_link(long linked_index, long slot_index)
{
	if (g_visibility_test_storage.active && g_visibility_test_storage.view_index != NONE)
	{
		long count = g_visibility_test_storage.visibility.count;

		if (PIN(slot_index, 0, count - 1) == slot_index)
		{
			if (PIN(linked_index, 0, count - 1) == linked_index || linked_index == NONE)
			{
				s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[slot_index];

				// The nine bits of the field turn NONE into k_no_visibility_slot.
				if (linked_index != NONE)
					slot->linked_slot_index = linked_index;
				else
					slot->linked_slot_index = NONE;
			}
		}
	}
}

// Returns the visible fraction of a test shape, from 0 to 1, or 1 for a slot that is unused or not requested in this
// frame. Unless skip_link is set, it multiplies by the linked slot's fraction if that slot is in range, in use and
// requested, belongs to the same view and has no link of its own.
// @retail 0x20d80
real visibility_slot_get_fraction(s_visibility_slot *slot, bool skip_link)
{
	real result = 1.0f;

	if (slot->is_requested && slot->used)
	{
		result = PIN(slot->visible_fraction * g_visibility_slot_byte_scale, 0.0f, 1.0f);

		if (!skip_link && slot->linked_slot_index != k_no_visibility_slot)
		{
			if (PIN(slot->linked_slot_index, 0, g_visibility_test_storage.visibility.count - 1) == slot->linked_slot_index)
			{
				s_visibility_slot *linked = &g_visibility_test_storage.visibility.slots[slot->linked_slot_index];

				if (linked->linked_slot_index == k_no_visibility_slot && linked->view_index == slot->view_index &&
					linked->is_requested && linked->used)
				{
					real linked_result = PIN(linked->visible_fraction * g_visibility_slot_byte_scale, 0.0f, 1.0f);
					result = linked_result * result;
				}
			}
		}
	}

	return result;
}

// Sets the alpha calculation of the blur shader. The first stage averages samples 0 and 1, the second samples 2
// and 3. The third joins the two averages with the given inputs and output setting.
// Returns the output setting of the first stage, which the color calculation uses as well.
PRIVATE __forceinline dword blur_shader_set_alpha_stages(dword inputs, dword stage_outputs)
{
	dword outputs = COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
	g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
		_combiner_texture0 | k_combiner_alpha, _combiner_one, _combiner_texture1 | k_combiner_alpha, _combiner_one);
	g_render_pixel_shader_definition.PSAlphaOutputs[0] = outputs;
	g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(
		_combiner_texture2 | k_combiner_alpha, _combiner_one, _combiner_texture3 | k_combiner_alpha, _combiner_one);
	g_render_pixel_shader_definition.PSAlphaOutputs[1] = COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
	g_render_pixel_shader_definition.PSAlphaInputs[2] = inputs;
	g_render_pixel_shader_definition.PSAlphaOutputs[2] = stage_outputs;
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, 0);
	return outputs;
}

// Sets the blur shader to blend four samples per pixel. brightness_weight favors brighter
// values per channel. The shader multiplies mean alpha by 1 + alpha_boost.
// Both arguments are clamped to [0, 1].
// @retail 0x20f30
void blur_shader_set(real brightness_weight, real alpha_boost)
{
	dword stage_count;
	dword outputs;
	dword unscaled_output = COMBINER_SUM_TO(_combiner_temporary0);

	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_all_four;

	brightness_weight = PIN(brightness_weight, 0.0f, 1.0f);
	alpha_boost = PIN(alpha_boost, 0.0f, 1.0f);

	// The mean alpha is half the sum of the two averages. To make it stronger, the third stage multiplies both by
	// (1 + alpha_boost) / 2 instead, in the alpha byte of its second constant.
	if (alpha_boost > 0.0f)
	{
		real factor = (alpha_boost + 1.0f) * 0.5f;
		real clamped_factor;
		if (factor < 0.0f)
			clamped_factor = 0.0f;
		else
		{
			clamped_factor = 1.0f;
			if (!(factor > 1.0f))
				clamped_factor = factor;
		}
		real scale = 255.0f;
		long packed_factor = 0;
		__asm
		{
			fld clamped_factor
			fld scale
			fmulp st(1), st
			fistp packed_factor
			shl packed_factor, 24
		}
		g_render_pixel_shader_definition.PSConstant1[2] = packed_factor;
		outputs = blur_shader_set_alpha_stages(PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha,
			_combiner_temporary1 | k_combiner_alpha, _combiner_constant1 | k_combiner_alpha), unscaled_output);
	}
	else
		outputs = blur_shader_set_alpha_stages(PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_alpha, _combiner_one,
			_combiner_temporary1 | k_combiner_alpha, _combiner_one),
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved);

	// Averaging two pairs takes three stages. Weighting takes eight plus the final stage.
	stage_count = 3;

	if (brightness_weight > 0.0f)
	{
		color3f color;
		color.red = brightness_weight;
		color.green = brightness_weight;
		color.blue = brightness_weight;
		dword pixel = pack_color3f(&color);
		g_render_pixel_shader_definition.PSConstant0[1] = pixel;
		g_render_pixel_shader_definition.PSConstant0[4] = pixel;
		g_render_pixel_shader_definition.PSConstant0[7] = pixel;
		// Stages 0 to 2 mix samples 0 and 1 into temporary 0 using the first sample's weight
		// (1 + w * clamp(4 * (first - second), -1, 1)) / 2 for each color channel.
		// w is brightness_weight rounded to the nearest 1/255.
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_one, _combiner_texture1, _combiner_minus_one);
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_quadrupled;
		g_render_pixel_shader_definition.PSRGBInputs[1] = PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_signed, _combiner_constant0, _combiner_one, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[1] = outputs;
		g_render_pixel_shader_definition.PSRGBInputs[2] = PS_COMBINERINPUTS(
			_combiner_temporary0, _combiner_texture0, _combiner_temporary0 | k_combiner_inverted, _combiner_texture1);
		g_render_pixel_shader_definition.PSRGBOutputs[2] = unscaled_output;
		// Stages 3 to 5 mix samples 2 and 3 into temporary 1.
		g_render_pixel_shader_definition.PSRGBInputs[3] =
			PS_COMBINERINPUTS(_combiner_texture2, _combiner_one, _combiner_texture3, _combiner_minus_one);
		g_render_pixel_shader_definition.PSRGBOutputs[3] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_quadrupled;
		g_render_pixel_shader_definition.PSRGBInputs[4] = PS_COMBINERINPUTS(
			_combiner_temporary1 | k_combiner_signed, _combiner_constant0, _combiner_one, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[4] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSRGBInputs[5] = PS_COMBINERINPUTS(
			_combiner_temporary1, _combiner_texture2, _combiner_temporary1 | k_combiner_inverted, _combiner_texture3);
		g_render_pixel_shader_definition.PSRGBOutputs[5] = COMBINER_SUM_TO(_combiner_temporary1);
		// Stages 6 and 7 leave the weight for the two results in the vertex color, and the final stage mixes them.
		g_render_pixel_shader_definition.PSRGBInputs[6] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_temporary1, _combiner_minus_one);
		g_render_pixel_shader_definition.PSRGBOutputs[6] =
			COMBINER_SUM_TO(_combiner_vertex_color) | k_combiner_result_quadrupled;
		g_render_pixel_shader_definition.PSRGBInputs[7] = PS_COMBINERINPUTS(
			_combiner_vertex_color | k_combiner_signed, _combiner_constant0, _combiner_one, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[7] =
			COMBINER_SUM_TO(_combiner_vertex_color) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_vertex_color, _combiner_temporary0, _combiner_temporary1, 0);
		stage_count = 8;
	}
	else
	{
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_one, _combiner_texture1, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[0] = outputs;
		g_render_pixel_shader_definition.PSRGBInputs[1] =
			PS_COMBINERINPUTS(_combiner_texture2, _combiner_one, _combiner_texture3, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[1] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSRGBInputs[2] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_temporary1, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[2] = outputs;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
	}

	g_render_pixel_shader_definition.PSCombinerCount = stage_count | (long)k_combiner_constants_per_stage;
	D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
}

// Sets a render state on the device and keeps its value in the table of current states.
// @retail 0x222d0
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value)
{
	g_render_state_cache[state] = value;
	D3DDevice::SetRenderState(state, value);
}

// Sets a texture stage state without caching it.
// @retail 0x224f0
void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value)
{
	D3DDevice_SetTextureStageState(stage, type, value);
}

// Empties the table of transparent planes, which order transparent surfaces for drawing, when a structure bsp
// (a loaded section of the level) is let go.
// @retail 0x226b0
void render_bsp_end(void)
{
	if (g_transparent_plane_table)
		hash_table_initialize(g_transparent_plane_table);
}

// Tells whether the current lightmap (the baked light of a section) has a bitmap and was made for the loaded section.
__declspec(noinline)
// @retail 0x226d0
bool lightmap_matches_structure(void)
{
	bool result = false;
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_level_lightmap *lightmap = g_level_baked_lighting->lighting;
		if (lightmap->bitmap_tag_index != NONE && lightmap->checksum == g_loaded_level_section->checksum)
			result = true;
	}
	return result;
}

// Tests for a full 640 by 480 viewport with at most one player view.
// @retail 0x22710
bool render_view_is_full_screen(void)
{
	bool result = false;

	if (g_frame_storage.left == 0 && g_frame_storage.top == 0 && g_frame_storage.right == k_screen_width &&
		g_frame_storage.bottom == k_screen_height && g_render_player_view_count <= 1)
		result = true;

	return result;
}

/* Blends two sets of order * order lighting coefficients. The fraction runs from 0, the first set, to 1,
   the second. Inline to match the original's code. */
// @retail 0x22750
inline void spherical_harmonics_interpolate(const real *first, const real *second, long order, real fraction, real *out)
{
	long count = order * order;

	for (long i = 0; i < count; i++)
		out[i] = (second[i] - first[i]) * fraction + first[i];
}

/* Returns how far point lies along the line from start, which gives 0, to end, which gives 1. The result is not
   limited to that range, and it is 0 for lengths up to 0.0001. Inline to match the original's code. */
// @retail 0x22c30
inline real segment_get_point_fraction(const point3f *start, const point3f *point, const point3f *end)
{
	vector3f segment, offset;
	// The segment is written and read through its address to match the original's code.
	vector3f *segment_reference = &segment;
	real result;

	offset.i = start->x - point->x;
	offset.j = start->y - point->y;
	offset.k = start->z - point->z;
	result = 0.0f;
	segment_reference->i = start->x - end->x;
	segment_reference->j = start->y - end->y;
	segment_reference->k = start->z - end->z;

	real length = (real)sqrt(segment_reference->k * segment_reference->k +
		segment_reference->j * segment_reference->j + segment_reference->i * segment_reference->i);
	if (length > k_real_math_minimum_length)
	{
		real inverse = 1.0f / length;
		segment_reference->i *= inverse;
		segment_reference->j *= inverse;
		segment_reference->k *= inverse;
		result = (segment_reference->k * offset.k + segment_reference->j * offset.j + segment_reference->i * offset.i) / length;
	}

	return result;
}


bool g_light_samples_animated;
s_animated_light_sample g_animated_light_sample;

/* Copies order * order coefficients per color and the direction of one light sample. */
PRIVATE __forceinline void copy_light_sample(s_structure_light_sample const *sample, byte order,
	real *red, real *green, real *blue, vector3f *direction)
{
	long bytes = order * order * sizeof(real);
	memcpy(red, sample->red, bytes);
	memcpy(green, sample->green, bytes);
	memcpy(blue, sample->blue, bytes);
	*direction = sample->direction;
}

/* Finds the lighting at a point: order * order coefficients per color, which together describe the light from all
   directions, and a direction that baked lighting copies or blends with the same weights.
   Baked lighting blends the sample nearest to the point with the nearest one on the opposite side, by where the point
   lies along the line between them. It copies a single sample if the level has only one, if none lies on the
   opposite side within 1024 units or if the point lies at or beyond an end of the line. Samples hold nine
   coefficients per color, so order must not exceed 3 here.
   Animated lighting copies the one sample that all points share, always nine coefficients per color. A level
   without samples gets green light from above. Both leave direction unchanged. */
// @retail 0x22cf0
void __stdcall light_samples_evaluate_at_point(s_light_sample_list const *source, real *red, real *green, real *blue, byte order,
	vector3f *direction, point3f const *position)
{
	// Callers pass &lightmap->samples. The count is read through the lightmap, the entries through source.
	s_level_lightmap const *lightmap = g_level_baked_lighting->lighting;
	if (lightmap->samples.count > 0)
	{
		long count = lightmap->samples.count;
		if (!g_light_samples_animated)
		{
			if (count == 1)
			{
				copy_light_sample(source->entries, order, red, green, blue, direction);
				return;
			}
			// Both searches require distances below 1024 units. The first defaults to sample zero.
			real closest_distance_squared = k_light_sample_search_distance_squared;
			long nearest = 0;
			for (long i = 0; i < count; ++i)
			{
				real distance_squared = distance_sq3f(&source->entries[i].position, position);
				if (distance_squared < closest_distance_squared)
				{
					closest_distance_squared = distance_squared;
					nearest = i;
				}
			}
			// delta and offset run from a sample to the point. Their dot product is zero or less if the samples
			// lie on opposite sides of the point or at right angles.
			real other_distance_squared = k_light_sample_search_distance_squared;
			vector3f delta;
			vector3d_from_points3d(&source->entries[nearest].position, position, &delta);
			s_structure_light_sample const *first = &source->entries[nearest];
			long opposite = NONE;
			for (long i = 0; i < count; ++i)
			{
				if (i != nearest)
				{
					vector3f offset;
					vector3d_from_points3d(&source->entries[i].position, position, &offset);
					real dot_product = delta.k * offset.k;
					dot_product += delta.j * offset.j;
					dot_product += offset.i * delta.i;
					if (dot_product <= 0.0f)
					{
						// The same offset, calculated again as in the original's code
						vector3f difference;
						vector3d_from_points3d(&source->entries[i].position, position, &difference);
						real distance_squared = difference.k * difference.k;
						distance_squared += difference.j * difference.j;
						distance_squared += difference.i * difference.i;
						if (distance_squared < other_distance_squared)
						{
							other_distance_squared = distance_squared;
							opposite = i;
						}
					}
				}
			}
			// The projected position sets the blend for both color and direction.
			s_structure_light_sample const *second = opposite != NONE ? &source->entries[opposite] : NULL;
			if (second)
			{
				real fraction = segment_get_point_fraction(&first->position, position, &second->position);
				if (fraction <= 0.0f)
					copy_light_sample(first, order, red, green, blue, direction);
				else if (fraction >= 1.0f)
					copy_light_sample(second, order, red, green, blue, direction);
				else
				{
					spherical_harmonics_interpolate(first->red, second->red, order, fraction, red);
					spherical_harmonics_interpolate(first->green, second->green, order, fraction, green);
					spherical_harmonics_interpolate(first->blue, second->blue, order, fraction, blue);
					direction->i = (second->direction.i - first->direction.i) * fraction + first->direction.i;
					direction->j = (second->direction.j - first->direction.j) * fraction + first->direction.j;
					direction->k = (second->direction.k - first->direction.k) * fraction + first->direction.k;
				}
			}
			else
				copy_light_sample(first, order, red, green, blue, direction);
		}
		else
		{
			// Animated lighting always copies all nine coefficients per color, regardless of order.
			memcpy(red, g_animated_light_sample.red, sizeof(g_animated_light_sample.red));
			memcpy(green, g_animated_light_sample.green, sizeof(g_animated_light_sample.green));
			memcpy(blue, g_animated_light_sample.blue, sizeof(g_animated_light_sample.blue));
		}
	}
	else
	{
		// Without samples, use green light in the negative z direction.
		vector3f fallback = { 0.0f, 0.0f, -1.0f };
		spherical_harmonics_evaluate_directional_light(&fallback, order, 0.0f, 1.0f, 0.0f, red, green, blue);
	}
}

real g_stipple_opacity;
long g_render_active_mode;
long g_render_mode_target;

// Ends the current render pass and forgets its mode and target. A stipple opacity more than 0.0001 away from 1 goes
// back to 1. The lightmap pass puts the default palette back on stage 0, and the two shadow passes end their own
// device states. The last two cases use jumps to match the original's code.
// @retail 0x445d0
void render_mode_end(void)
{
	if (!(fabs(g_stipple_opacity - 1.0f) < k_stipple_opacity_tolerance))
	{
		D3DDevice_SetStipple(stipple_pattern_for_opacity(1.0f));
		g_stipple_opacity = 1.0f;
	}
	switch (g_render_active_mode)
	{
	case _render_mode_lightmap:
		D3DDevice_SetPalette(0, g_default_palette.palette);
		g_lightmap_stage_palette_indices[0] = NONE;
		break;
	case _render_mode_shadow_casters:
		shadow_map_states_end();
		break;
	case _render_mode_shadow_receivers:
		shadow_compare_states_end();
		break;
	case _render_mode_fog: goto reset;
	case _render_mode_bloom_mask: goto reset;
	}
reset:
	g_render_active_mode = _render_mode_none;
	g_render_mode_target = NONE;
}

long g_immediate_primitive_type;
bool g_immediate_draw_active;

__declspec(noinline) void immediate_primitive_end(void);

// Begins lines, a line strip, triangles or quads unless that kind of primitive is open already. This is immediate
// drawing: the caller then sends the vertices to the device one by one.
// @retail 0x1ee60
void immediate_primitive_begin(long primitive)
{
	if (g_immediate_primitive_type != primitive)
	{
		immediate_primitive_end();
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, k_line_width_one);
		switch (primitive)
		{
		case _immediate_primitive_lines: D3DDevice::Begin(D3DPT_LINELIST); break;
		case _immediate_primitive_line_strip: D3DDevice::Begin(D3DPT_LINESTRIP); break;
		case _immediate_primitive_triangles: D3DDevice::Begin(D3DPT_TRIANGLELIST); break;
		case _immediate_primitive_quads: D3DDevice::Begin(D3DPT_QUADLIST); break;
		default: __assume(0);
		}
		g_immediate_primitive_type = primitive;
	}
}

// Ends the open primitive and leaves the immediate drawing mode.
// @retail 0x1ee50
void immediate_draw_finish(void)
{
	immediate_primitive_end();
	g_immediate_draw_active = false;
}

// Ends the open primitive, if there is one, and sets the line width back to one.
// @retail 0x1ef70
void immediate_primitive_end(void)
{
	if (g_immediate_primitive_type != _immediate_primitive_none)
	{
		real line_width = 1.0f;
		dword *device = (dword *)D3D__pDevice;
		dword *push = (dword *)device[_device_push_current];
		if (push >= (dword *)device[_device_push_limit])
			push = D3DDevice_MakeSpace();
		// The command with the value 0 ends the primitive.
		push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
		push[1] = 0;
		device[_device_push_current] = (dword)(push + 2);
		dword flags = device[_device_draw_flags];
		device[_device_draw_flags] = flags & ~k_device_primitive_flags;
		// A fence marks this place in the device's work (device_push_words.h).
		if (flags & k_device_fence_wanted_flag)
			D3D::SetFence(k_primitive_end_fence_flags);
		// The device takes the bits of the floating-point width in a 32-bit word.
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)&line_width);
		g_immediate_primitive_type = _immediate_primitive_none;
	}
}

#define k_sampler_field_mask 15
#define k_sampler_field_bits 4

// Applies the selected sampler entries to consecutive texture stages starting at zero.
// @retail 0x189a0
void shader_state_apply_samplers(s_shader_pass_state const *state, word const *range)
{
	// The argument is read through its address to match the original's code.
	word const *const *range_reference = &range;
	s_shader_pass_contents *definition = state->pass_definition;
	s_shader_sampler_states *entry = definition->sampler_states + SHADER_RANGE_FIRST(**range_reference);
	for (long stage = 0; stage < SHADER_RANGE_COUNT(**range_reference); ++stage)
	{
		// Several settings share a byte, four bits for each.
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, entry->address_u);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, entry->address_v);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSW, entry->address_w);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, (dword)entry->mip_filters & k_sampler_field_mask);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, entry->filters >> k_sampler_field_bits);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, entry->mip_filters >> k_sampler_field_bits);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, entry->lod_bias);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, entry->mip_limits >> k_sampler_field_bits);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, (dword)entry->mip_limits & k_sampler_field_mask);
		D3DDevice_SetTextureStageState(stage, D3DTSS_COLORKEYOP, entry->color_flags >> k_sampler_field_bits);
		D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, entry->color_sign);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, (dword)entry->color_flags & k_sampler_field_mask);
		D3DDevice_SetTextureStageState(stage, D3DTSS_BORDERCOLOR, entry->border_color);
		D3DDevice_SetTextureStageState(stage, D3DTSS_COLORKEYCOLOR, entry->key_color);
		++entry;
	}
}

// The program for the weather reads no constants, and these words assign none to its stages.
#define k_weather_stage_constant_mapping 0xffffffff
#define k_weather_final_constant_mapping 0x1ff
#define k_texture3_mode_shift 15

// Selects the pixel shader for weather particles and always returns true.
// Lines use the vertex color alone. Points multiply it by the color of the texture.
// @retail 0x39780
bool weather_particles_set_shader(bool lines)
{
	D3DPIXELSHADERDEF definition;
	memset(&definition, 0, sizeof(definition));
	definition.PSCombinerCount = 1 | k_combiner_constants_per_stage | k_combiner_choose_by_high_bit;
	definition.PSTextureModes = (!lines) << k_texture3_mode_shift; // Points read a flat image through texture 3.
	definition.PSInputTexture = 0;
	definition.PSDotMapping = 0;
	definition.PSCompareMode = 0;
	definition.PSConstant1[0] = 0;
	definition.PSConstant0[0] = 0;
	definition.PSAlphaOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	definition.PSRGBOutputs[0] = COMBINER_PRODUCT_TO(_combiner_temporary0);
	if (!lines)
	{
		// The vertex color times the image
		definition.PSRGBInputs[0] = PS_COMBINERINPUTS(
			_combiner_vertex_color | k_combiner_signed, _combiner_texture3 | k_combiner_signed, 0, 0);
		definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_vertex_color | k_combiner_signed | k_combiner_alpha,
			_combiner_texture3 | k_combiner_signed | k_combiner_alpha,
			_combiner_zero | k_combiner_alpha, _combiner_zero | k_combiner_alpha);
	}
	else
	{
		// The vertex color alone
		definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_vertex_color | k_combiner_signed, _combiner_one, 0, 0);
		definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_vertex_color | k_combiner_signed | k_combiner_alpha, _combiner_one | k_combiner_alpha,
			_combiner_zero | k_combiner_alpha, _combiner_zero | k_combiner_alpha);
	}
	definition.PSFinalCombinerConstant0 = 0;
	definition.PSFinalCombinerConstant1 = 0;
	definition.PSC0Mapping = k_weather_stage_constant_mapping;
	definition.PSC1Mapping = k_weather_stage_constant_mapping;
	definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, 0, 0);
	definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_temporary0 | k_combiner_alpha, k_combiner_clamp_color_sum);
	definition.PSFinalCombinerConstants = k_weather_final_constant_mapping;
	D3DDevice_SetPixelShaderProgram(&definition);
	return true;
}

// Draws a line strip of one color through a list of screen points. The device takes the color with red and
// blue exchanged.
// @retail 0x1ed70
void immediate_draw_line_strip(color4f const *color, short_point2d const *points, short count)
{
	// The points and count are read through their addresses to match the original's code.
	short_point2d const *const *points_reference = &points;
	short const *count_reference = &count;
	short vertex_count = *count_reference;
	dword packed = pack_color4f(color);
	immediate_primitive_begin(_immediate_primitive_line_strip);
	dword *device = (dword *)D3D__pDevice;
	dword volatile *push = (dword *)device[_device_push_current];
	if (push >= (dword *)device[_device_push_limit])
		push = D3DDevice_MakeSpace();
	dword swapped = (packed & k_pixel32_alpha_green_mask) | ((packed & UCHAR_MAX) << k_line_red_blue_shift) |
		((packed >> k_line_red_blue_shift) & UCHAR_MAX);
	push[0] = D3DPUSH_ENCODE(k_push_four_bytes + k_vertex_attribute_color * (long)sizeof(dword), 1);
	push[1] = swapped;
	device[_device_push_current] = (dword)(push + 2);
	if (vertex_count > 0)
	{
		short_point2d const *point = *points_reference;
		long remaining = (word)vertex_count;
		do
		{
			D3DDevice_SetVertexData2s(k_vertex_attribute_position, point->x, point->y);
			++point;
		}
		while (--remaining);
	}
	immediate_primitive_end();
}

// Builds the pixel program of a pass from parts. Each part offers one or more blocks of combiner stages. A switch,
// one of the shader's inputs, selects the block. A part without a switch takes its first block.
// part_first_stages records the stage at which each part starts. The last stage of a block can be the program's final stage,
// which is kept apart and does not count as one of the stages. The last final stage found wins.
// Without one, the program outputs the first temporary register's color, fully opaque.
// @retail 0x1ba00
void shader_state_build_combiners(s_shader_pass_state *state)
{
	unsigned long program_stage = 0;
	s_shader_pass_contents *definition = state->pass_definition;
	s_shader_combiner_block *blocks = definition->combiner_blocks;
	s_shader_combiner_stage *stages = definition->combiner_stages;
	s_shader_pass_variant *variant = state->variant;
	state->program.PSTextureModes = variant->texture_modes;
	state->program.PSInputTexture = variant->input_texture;
	state->program.PSDotMapping = variant->dot_mapping;
	bool has_final_stage = false;
	for (long i = 0; i < SHADER_RANGE_COUNT(state->variant->combiner_part_range); ++i)
	{
		s_shader_combiner_part *part = TABLE_ENTRY_BY(short, s_shader_combiner_part,
			state->pass_definition->combiner_parts, SHADER_RANGE_FIRST(state->variant->combiner_part_range) + i);
		state->part_first_stages[i] = (byte)program_stage;
		short switch_index = part->switch_index;
		s_shader_combiner_block *block;
		if (switch_index == NONE)
			block = TABLE_ENTRY(s_shader_combiner_block, blocks, SHADER_RANGE_FIRST(part->block_range));
		else
			block = TABLE_ENTRY(s_shader_combiner_block, blocks, SHADER_RANGE_FIRST(part->block_range) + state->switches[switch_index]);
		s_shader_combiner_stage *stage = TABLE_ENTRY_BY(dword, s_shader_combiner_stage, stages, SHADER_RANGE_FIRST(block->stage_range));
		for (long j = 0; j < SHADER_RANGE_COUNT(block->stage_range); ++stage, ++j)
		{
			if ((block->flags & k_combiner_block_has_final_stage) && j + 1 == SHADER_RANGE_COUNT(block->stage_range))
			{
				state->program.PSFinalCombinerInputsABCD = stage->color_inputs;
				state->program.PSFinalCombinerInputsEFG = stage->alpha_inputs;
				state->program.PSFinalCombinerConstant0 = stage->constant0;
				state->program.PSFinalCombinerConstant1 = stage->constant1;
				has_final_stage = true;
				break;
			}
			state->program.PSRGBInputs[program_stage] = stage->color_inputs;
			state->program.PSRGBOutputs[program_stage] = stage->color_outputs;
			state->program.PSAlphaInputs[program_stage] = stage->alpha_inputs;
			state->program.PSAlphaOutputs[program_stage] = stage->alpha_outputs;
			state->program.PSConstant0[program_stage] = stage->constant0;
			state->program.PSConstant1[program_stage] = stage->constant1;
			++program_stage;
		}
	}
	if (!has_final_stage)
	{
		state->program.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
		state->program.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(0, 0, _combiner_one, 0);
	}
	state->program.PSCombinerCount =
		(program_stage < 1 ? 1 : program_stage) | (long)(k_combiner_constants_per_stage | k_combiner_choose_by_high_bit);
}

// Sets up the brightness measurement and always returns true so the screen quad draws.
// The pixel shader makes gray from about 30 percent red, 59 percent green and 11 percent blue.
// @retail 0x246a0
bool __stdcall luminance_filter_set_states(void *context)
{
	device_state_write_cached(D3DRS_COLORWRITEENABLE, k_color_write_all);
	device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
	device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
	device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
	device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
	device_state_write_cached(D3DRS_CULLMODE, 0);  // Both sides of the screen quad draw.
	device_state_write_cached(D3DRS_STENCILENABLE, 0);
	sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
	sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
	sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_BORDER);
	sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
	sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	sampler_clear_adjustments(0);
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constant0_per_stage;
	g_render_pixel_shader_definition.PSConstant0[0] = k_luminance_weights; // 0.30, 0.59 and 0.11 as bytes
	g_render_pixel_shader_definition.PSRGBInputs[0] = PS_COMBINERINPUTS(_combiner_constant0, _combiner_texture0, 0, 0);
	g_render_pixel_shader_definition.PSRGBOutputs[0] =
		COMBINER_PRODUCT_TO(_combiner_temporary0) | k_combiner_dot_product;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(0, 0, _combiner_one, 0);
	D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
	vertex_shader_load((s_shader_cache *)g_shader_cache.binding_cache,
		render_globals_get()->vertex_shaders[_global_vertex_shader_screen_filter].tag_index, 0);
	vertex_shader_apply(g_shader_cache.binding_cache);
	return true;
}

// Draws the test shape of a slot, or the lens flare itself, from the data that the slot keeps. For a test it returns how
// many pixels full visibility would give.
typedef long (__stdcall *visibility_draw_callback)(s_visibility_slot *slot, byte *data);

// Calls draw for the slots of a view that were requested in this frame and whose kind is in mask. indices holds the
// count slots to look at, or is null for all. Does nothing unless tests are active and the view is the selected one.
// With query set, the device counts the visible pixels of each test shape that draw puts on the screen. The slot
// keeps the count for full visibility, which draw returns, up to 65535. Water returns the pixels of the whole
// screen, so water over about a fifth of it already counts as fully visible.
// Three sets of tests take turns by frame. A query skips a slot whose earlier result in this frame's set is not
// available yet.
// @retail 0x20bb0
void __stdcall visibility_slots_draw(long view_index, dword mask, long const *indices, long count, bool query,
	visibility_draw_callback draw)
{
	long frame = (long)g_render_frame_count;
	if (g_visibility_test_storage.active && g_visibility_test_storage.frame == frame &&
		g_visibility_test_storage.view_index != NONE && g_visibility_test_storage.view_index == view_index)
	{
		long set = frame % k_visibility_test_frame_count;
		if (!indices)
			count = g_visibility_test_storage.visibility.count;
		for (long i = 0; i < count; ++i)
		{
			long index = indices ? indices[i] : i;
			s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[index];
			if (slot->is_requested && view_index == slot->view_index && (mask & (1 << slot->kind)))
			{
				if (query)
				{
					long test = index * k_visibility_test_frame_count + set;
					HRESULT status = S_OK;
					// A pending result prevents reuse of this test number.
					if (bit_vector_has_bit(g_visibility_test_storage.visibility.bitsets[set], index))
					{
						UINT pixels;
						ULONGLONG timestamp;
						status = D3DDevice_GetVisibilityTestResult(test, &pixels, &timestamp);
						if (status != S_OK)
							continue;
					}
					long total = 0;
					if (status == S_OK)
					{
						dword *device = (dword *)D3D__pDevice;
						dword volatile *push = (dword *)device[_device_push_current];
						if (push >= (dword *)device[_device_push_limit])
						{
							dword full_size = D3D::CDevice::m_PushSegmentSize;
							push = D3D::MakeRequestedSpace(full_size >> 1, full_size);
						}
						// The device starts a fresh pixel count for this draw.
						push[0] = D3DPUSH_ENCODE(k_push_start_pixel_count, 2);
						push[1] = 1;
						push[2] = 1;
						device[_device_push_current] = (dword)(push + 3);
						total = draw(slot, slot->data);
						status = D3DDevice_EndVisibilityTest(test);
					}
					// visibility_slots_read_results divides the visible pixels by this.
					slot->total_pixels = PIN(total, 0, k_visibility_pixel_limit);
					if (status == S_OK)
					{
						dword *bitset = g_visibility_test_storage.visibility.bitsets[set];
						bitset[index >> (long)k_visibility_slot_word_shift] |= 1 << (index & (long)k_visibility_slot_bit_mask);
					}
				}
				else
					draw(slot, slot->data);
			}
		}
	}
}


extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Requests a visibility test for the water plane and returns true if the renderer should draw the water.
// water_state is the address of the water plane. The draw callback gets a pointer to the saved address.
// When the test runs, it clears stencil at visible pixels. A pending result can prevent a new test.
// Without a slot the water is hidden. A requested slot hides it only if its test bit from two
// frames ago is set and its stored visible fraction is zero. The bit stays set until release.
// The renderer decides before reading this view's results.
// @retail 0x3c270
bool __stdcall water_test_visibility(dword water_state)
{
	s_slot_key key;
	memset(&key, 0, sizeof(key));
	long view_index = g_render_view_storage.view_context.view_index;
	key.for_first_person = 0;
	key.view_index = view_index;
	key.kind = _visibility_slot_water;
	key.owner_index = 0;
	key.flare_index = 0;
	long index = visibility_slot_find_or_add(&key, &water_state, sizeof(water_state));
	if (index != NONE)
	{
		bool is_requested = false;
		bool test_bit_clear;
		if (g_visibility_test_storage.active)
		{
			/* The barrier keeps the counter's read ahead of the slot's, to match the original's code. */
			long counter = (long)g_render_frame_count;
			_ReadWriteBarrier();
			s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[index];
			if (slot->is_requested)
			{
				// This is the set that visibility_slots_read_results checks, two frames behind the draw.
				long set = (counter + 1) % k_visibility_test_frame_count;
				// The key has done its work. Its amount shares the place of view_index.
				key.amount = PIN(slot->visible_fraction * g_visibility_slot_byte_scale, 0.0f, 1.0f);
				is_requested = true;
				test_bit_clear = (g_visibility_test_storage.visibility.bitsets[set][index >> (long)k_visibility_slot_word_shift] &
					(1 << (index & (long)k_visibility_slot_bit_mask))) == 0;
			}
			else
			{
				key.amount = 0.0f;
				test_bit_clear = false;
			}
		}
		else
		{
			key.amount = 0.0f;
			test_bit_clear = false;
		}
		visibility_slots_draw(view_index, k_visibility_slots_water, &index, 1, true, water_draw_visibility_quad);
		if (is_requested && !test_bit_clear && !(key.amount > 0.0f))
			return false;
		return true;
	}
	return false;
}

// Prepares a structure bsp (a section of the level) that was just loaded: its lightmap palettes, the planes that
// order its transparent surfaces and its weather. It resets the weather and its fade.
// @retail 0x226a0
void render_bsp_begin(void)
{
	lightmap_palettes_load();
	transparent_planes_load();
	weather_initialize();
}

bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);

// Draws the saved copy of the screen over the view. Nonpositive strength skips the draw.
// The opacity is strength, capped at 1, to the power of exponent. A negative exponent counts as zero.
// @retail 0x22070
void __stdcall render_filter_fade_saved_frame(real strength, real exponent)
{
	strength = strength > 0.0f ? PIN(pow(strength > 1.0f ? 1.0f : strength,
		exponent > 0.0f ? exponent : 0.0f), 0.0f, 1.0f) : 0.0f;
	if (strength > 0.0f)
	{
		texture_stage_bind_render_target(0, _render_target_screen_copy);
		sampler_clear_adjustments(0);
		sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
		sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
		sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		// The picture times the opacity, with the opacity as alpha
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = (dword)packed_shader_alpha(strength);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0 | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			PS_COMBINERINPUTS(0, 0, _combiner_constant0 | k_combiner_alpha, 0);
		pixel_shader_apply(&g_render_pixel_shader_definition);
		// The arguments after the color channels: test depth, write depth, the depth, the spread of the samples in
		// target pixels, the scale, the number of textures, draw the whole target instead of the view's window, and
		// read only that window of each texture. The later calls use the same order.
		screen_quad_draw_textures(g_render_main_target_index, _blend_mode_premultiplied_alpha, k_color_write_all, false, false,
			1.0f, 0.0f, 1.0f, 1, false, false);
	}
}

// Supplies one vertex attribute and returns true when the device should receive it. The arguments are the attribute
// number, the bounds, the corner from 0 to 1 across them, the place for the result and a value that the draw
// passes on. The grid asks for attributes 15 through 0. The default callback supplies position at 0, texture
// coordinates at 1 through 4 and plain coordinates at 5.
// render_filter_radial_blur passes null to use the default callback.
typedef bool (__stdcall *t_screen_quad_vertex)(long, real const *, real const *, real *, long);
void screen_grid_draw_radial(long target, real const *weights, long blend, dword color_write,
	bool use_depth, bool depth_write, real depth, real low, real high,
	bool full_surface, t_screen_quad_vertex vertex);

// Sets one render target as the texture of all four stages, clamped at the edges and smoothly filtered.
PRIVATE __forceinline void configure_filter_textures(long const &source)
{
	for (long stage = 0; stage < k_texture_stage_count; ++stage)
	{
		texture_stage_bind_render_target(stage, (short)source);
		sampler_clear_adjustments(stage);
		sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
		sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
		sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
	}
}

// Blurs along lines through the center and returns the target holding the result. Each pass doubles the spread.
// Spread rises from zero at low to full at high. Equal limits give full spread. Distance from the center
// reaches 1 at each edge midpoint and stays at 1 farther out. Passes draw to target and alternate in turn.
// An alternate of NONE reuses source. Unless output is NONE or already holds the result, the function copies
// the result there, even with zero passes.
// With configure set, the blur shader mixes the samples and brightness_weight favors the brighter ones.
// Without it the current pixel shader mixes them.
// @retail 0x21360
long render_filter_radial_blur(long pass_count, long source, real radius, real low, real high, long target,
	long alternate, long output, bool configure, bool full_surface, real brightness_weight)
{
	// Each weight moves one of the four samples by that fraction of its distance to the center of the picture,
	// inward if it is positive.
	real current_radius = radius * k_radial_blur_first_weight_scale;
	if (alternate == NONE)
		alternate = source;
	if (configure)
		blur_shader_set(brightness_weight, 0.0f);
	for (long pass = 0; pass < pass_count; ++pass)
	{
		real weights[k_texture_stage_count];
		weights[0] = current_radius;
		weights[1] = current_radius * k_radial_blur_inner_weight;
		weights[2] = current_radius * -k_radial_blur_inner_weight;
		weights[3] = 0.0f - current_radius;
		configure_filter_textures(source);
		screen_grid_draw_radial(target, weights, _blend_mode_off, k_color_write_all, false, false,
			1.0f, low, high, full_surface, NULL);
		source = target;
		target = alternate;
		alternate = source;
		current_radius *= 2.0f;
	}
	if (output != NONE && output != source)
	{
		render_target_copy(source, output);
		source = output;
	}
	return source;
}

// Blurs a picture and returns the target holding the result. Each pass mixes four samples from the corners of a
// square around the pixel. Its side is distortion in target pixels at first and grows by the factor 1 + falloff
// from pass to pass. A fractional last pass narrows the square. An alternate of NONE reuses source.
// The targets alternate and the output copy follows the same rules as in render_filter_radial_blur.
// With configure set, the blur shader mixes the samples. brightness_weight then favors the brighter ones, and mean
// alpha is multiplied by 1 + alpha_boost. Without it the current pixel shader mixes them.
// @retail 0x211a0
long render_filter_blur(long source, real passes, real distortion, real falloff,
	long target, long alternate, long output, long configure, long full_surface,
	real brightness_weight, real alpha_boost)
{
	(void)&output; // Taking the address keeps the argument on the stack to match the original's code.
	real pass = 0.0f;
	if (alternate == NONE)
		alternate = source;
	if ((byte)configure)
		blur_shader_set(brightness_weight, alpha_boost);
	if (passes > 0.0f)
	{
		real growth = (1.0f - falloff) + falloff * 2.0f;
		do
		{
			real fraction = PIN(passes - pass, 0.0f, 1.0f);
			if (fraction > 0.0f)
			{
				configure_filter_textures(source);
				/* full_surface is read as a bool from its place, to match the original's code. */
				screen_quad_draw_textures(target, _blend_mode_off, k_color_write_all, false, false,
					1.0f, fraction * distortion, 1.0f, (long)k_texture_stage_count, *(bool const *)&full_surface, false);
				source = target;
				target = alternate;
				alternate = source;
			}
			distortion *= growth;
			pass += 1.0f;
		} while (pass < passes);
	}
	if (output != NONE && output != source)
	{
		render_target_copy(source, output);
		source = output;
	}
	return source;
}

// Blurs the shadow of an object with two passes to give it soft edges.
// @retail 0x222a0
void shadow_map_blur(void)
{
	render_filter_blur(_render_target_object_shadow, k_shadow_blur_passes, k_shadow_blur_distortion, k_shadow_blur_falloff,
		_render_target_object_shadow_blur, NONE, _render_target_object_shadow,
		k_configure_blur_shader, k_blur_whole_target, 0.0f, 0.0f);
}

// Sets the pixel shader that copies the color and alpha of the first texture.
PRIVATE __forceinline void configure_filter_copy(void)
{
	memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
	g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
	g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
	g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_texture0);
	g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
		PS_COMBINERINPUTS(0, 0, _combiner_texture0 | k_combiner_alpha, 0);
	pixel_shader_apply(&g_render_pixel_shader_definition);
}

// Blurs the near and far layers separately and joins them using the near layer's alpha. The near layer lies in the
// screen copy, the far layer in the main target. depth is the positive split distance in world units.
// A layer stays sharp unless its pass count is positive. If neither count is, this draws nothing.
// For pass counts between 0 and 1, the blurred image's share of the mix is the count raised to the power 0.33.
// @retail 0x21a80
void __stdcall render_filter_depth_of_field(real near_passes, real far_passes, real depth)
{
	if (near_passes > 0.0f || far_passes > 0.0f)
	{
		// The screen copy's alpha becomes one where the scene is nearer than depth, which the negative sign selects.
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = PS_COMBINERINPUTS(0, 0, _combiner_one, 0);
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
		screen_quad_draw_textures(_render_target_screen_copy, _blend_mode_off, k_color_write_alpha, true, false, 0.0f - depth,
			0.0f, 1.0f, 0, false, false);
		if (near_passes > 0.0f)
		{
			// Shrink the near layer to half size, blur it there and draw it back over itself.
			texture_stage_bind_render_target(0, _render_target_screen_copy);
			sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
			sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
			sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
			sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
			sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
			sampler_clear_adjustments(0);
			sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
			configure_filter_copy();
			screen_quad_draw_textures(_render_target_half_size_first, _blend_mode_off, k_color_write_all, false, false,
				1.0f, 0.0f, 1.0f, 1, false, false);
			long filtered = render_filter_blur(_render_target_half_size_first, near_passes, 1.0f, 0.0f,
				_render_target_half_size_second, NONE, NONE, k_configure_blur_shader, k_blur_window_only, 0.0f, 0.0f);
			real amount = PIN(pow(near_passes > 1.0f ? 1.0f : near_passes, k_depth_blur_mix_exponent), 0.0f, 1.0f);
			texture_stage_bind_render_target(0, (short)filtered);
			texture_stage_set_sampling_mode(0, _texture_sampling_clamp_one_level);
			// These calls stay out of line.
#pragma inline_depth(0)
			if (amount < 1.0f)
			{
				device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
				device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTALPHA);
				device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVCONSTANTALPHA);
				device_state_write_cached(D3DRS_BLENDCOLOR, pack_alpha(amount));
				device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			}
			else
				device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
			configure_filter_copy();
			screen_quad_draw_textures(_render_target_screen_copy, NONE, k_color_write_all, false, false,
				1.0f, 0.0f, 1.0f, 1, false, false);
		}
		if (far_passes > 0.0f)
		{
			// The far layer goes the same way in the main target.
			texture_stage_bind_render_target(0, (short)g_render_main_target_index);
			texture_stage_set_sampling_mode(0, _texture_sampling_clamp_one_level);
			configure_filter_copy();
			screen_quad_draw_textures(_render_target_half_size_first, _blend_mode_off, k_color_write_all, false, false,
				1.0f, 0.0f, 1.0f, 1, false, false);
			long filtered = render_filter_blur(_render_target_half_size_first, far_passes, 1.0f, 0.0f,
				_render_target_half_size_second, NONE, NONE, k_configure_blur_shader, k_blur_window_only, 0.0f, 0.0f);
			real amount = PIN(pow(far_passes > 1.0f ? 1.0f : far_passes, k_depth_blur_mix_exponent), 0.0f, 1.0f);
			texture_stage_bind_render_target(0, (short)filtered);
			texture_stage_set_sampling_mode(0, _texture_sampling_clamp_one_level);
#pragma inline_depth(0)
			if (amount < 1.0f)
			{
				device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
				device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTALPHA);
				device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVCONSTANTALPHA);
				device_state_write_cached(D3DRS_BLENDCOLOR, pack_alpha(amount));
				device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
			}
			else
				device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
			configure_filter_copy();
			screen_quad_draw_textures(g_render_main_target_index, NONE, k_color_write_all, false, false,
				1.0f, 0.0f, 1.0f, 1, false, false);
		}
		// Lay the near layer over the far one.
		texture_stage_bind_render_target(0, _render_target_screen_copy);
		texture_stage_set_sampling_mode(0, _texture_sampling_clamp_unsmoothed);
		configure_filter_copy();
		screen_quad_draw_textures(_render_target_frame_buffer, _blend_mode_premultiplied_alpha, k_color_write_all,
			false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
	}
}

bool g_bloom_mask_pass_started;

// Lets the bright areas of the view glow. Blurs color above each channel's threshold together with the glow mask in
// the view's alpha, if the mask was drawn. strength scales the color and composite_alpha scales the mask, which can
// glow at zero strength. If both are zero, nothing is drawn. Zero passes skip the blur.
// Adds the glow to the view or replaces the view with it if discard_destination is set. blend weakens the glow where
// the view is bright. In a cutscene its script can override all of these settings.
// @retail 0x214f0
void __stdcall render_filter_bloom(real passes, real brightness_threshold, real strength, real falloff,
	real brightness_weight, bool blend, bool discard_destination)
{
	real composite_alpha, blur_alpha_boost;
	color4f color;
	composite_alpha = 1.0f;
	blur_alpha_boost = k_default_blur_alpha_boost;
	// A cutscene reset takes precedence over script overrides.
	if (g_cutscene_globals && g_cutscene_globals->is_playing)
	{
		s_bloom_overrides *state = g_bloom_overrides;
		if (state->reset_requested)
		{
			state->is_enabled = false;
			state->reset_requested = false;
			state->blur_pass_count = -1.0f;
			state->brightness_threshold = -1.0f;
			state->strength = -1.0f;
			state->falloff = -1.0f;
			state->brightness_weight = -1.0f;
			state->source_blending_enabled = true;
			state->discards_destination = false;
			state->composite_alpha = -1.0f;
			state->blur_alpha_boost = -1.0f;
			state->unused_script_flag = false;
		}
		else if (state->is_enabled)
		{
			// A real value of -1 keeps the incoming setting. Both Boolean settings always apply.
			if (state->blur_pass_count != -1.0f)
				passes = state->blur_pass_count;
			if (state->brightness_threshold != -1.0f)
				brightness_threshold = state->brightness_threshold;
			if (state->strength != -1.0f)
				strength = state->strength;
			if (state->falloff != -1.0f)
				falloff = state->falloff;
			if (state->brightness_weight != -1.0f)
				brightness_weight = state->brightness_weight;
			blend = state->source_blending_enabled;
			discard_destination = state->discards_destination;
			if (state->composite_alpha != -1.0f)
				composite_alpha = state->composite_alpha;
			if (state->blur_alpha_boost != -1.0f)
				blur_alpha_boost = state->blur_alpha_boost;
		}
	}
	// Only the number of blur passes can exceed one.
	passes = passes > 0.0f ? passes : 0.0f;
	brightness_threshold = PIN(brightness_threshold, 0.0f, 1.0f);
	strength = PIN(strength, 0.0f, 1.0f);
	falloff = PIN(falloff, 0.0f, 1.0f);
	brightness_weight = PIN(brightness_weight, 0.0f, 1.0f);
	real unclamped_alpha = composite_alpha;
	if (unclamped_alpha < 0.0f)
		composite_alpha = 0.0f;
	else if (unclamped_alpha > 1.0f)
		composite_alpha = 1.0f;
	blur_alpha_boost = PIN(blur_alpha_boost, 0.0f, 1.0f);
	if (strength > 0.0f || composite_alpha > 0.0f)
	{
		// Shrink to 160 by 120, keeping four times the excess color and about a quarter of the mask.
		configure_filter_textures(g_render_main_target_index);
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_all_four;
		g_render_pixel_shader_definition.PSCombinerCount = 4 | k_combiner_constants_per_stage;
		g_render_pixel_shader_definition.PSAlphaInputs[0] = PS_COMBINERINPUTS(
			_combiner_texture0 | k_combiner_alpha, _combiner_one, _combiner_texture1 | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[0] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSAlphaInputs[1] = PS_COMBINERINPUTS(
			_combiner_texture2 | k_combiner_alpha, _combiner_one, _combiner_texture3 | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[1] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSAlphaInputs[2] = PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_alpha, _combiner_one,
			_combiner_temporary1 | k_combiner_alpha, _combiner_one);
		g_render_pixel_shader_definition.PSAlphaOutputs[2] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			PS_COMBINERINPUTS(_combiner_texture0, _combiner_one, _combiner_texture1, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSRGBInputs[1] =
			PS_COMBINERINPUTS(_combiner_texture2, _combiner_one, _combiner_texture3, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[1] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_halved;
		g_render_pixel_shader_definition.PSRGBInputs[2] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_temporary1, _combiner_one);
		g_render_pixel_shader_definition.PSRGBOutputs[2] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_halved;
		// The fourth stage multiplies the mask by an eighth and doubles it, and the color less the threshold by four.
		color.alpha = 0.125f;
		color.red = brightness_threshold;
		color.green = brightness_threshold;
		color.blue = brightness_threshold;
		g_render_pixel_shader_definition.PSConstant0[3] = pack_color4f(&color);
		g_render_pixel_shader_definition.PSRGBInputs[3] =
			PS_COMBINERINPUTS(_combiner_temporary0, _combiner_one, _combiner_constant0, _combiner_minus_one);
		g_render_pixel_shader_definition.PSRGBOutputs[3] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_quadrupled;
		g_render_pixel_shader_definition.PSAlphaInputs[3] = PS_COMBINERINPUTS(
			_combiner_temporary0 | k_combiner_alpha, _combiner_constant0 | k_combiner_alpha, 0, 0);
		g_render_pixel_shader_definition.PSAlphaOutputs[3] =
			COMBINER_SUM_TO(_combiner_temporary1) | k_combiner_result_doubled;
		// The final stage makes the color A * B + D and takes the alpha from G (pixel_shader_words.h). B is a product
		// with the alpha of constant 0, which is zero, so only D counts, the color above the threshold.
		// G is the reduced alpha if the bloom mask pass started, or zero otherwise.
		g_render_pixel_shader_definition.PSFinalCombinerConstant0 = (dword)packed_shader_alpha(0.0f);
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD =
			((g_bloom_mask_pass_started ? (long)(_combiner_temporary0 | k_combiner_alpha) : 0) << 24) |
			(long)PS_COMBINERINPUTS(0, _combiner_product_ef, 0, _combiner_temporary1);
		// The word with E, F and G is built one byte too low and then shifted, to match the original's code.
		g_render_pixel_shader_definition.PSFinalCombinerInputsEFG =
			((g_bloom_mask_pass_started ? (long)(_combiner_temporary1 | k_combiner_alpha) : 0) |
			(long)PS_COMBINERINPUTS(0, _combiner_temporary0, _combiner_constant0 | k_combiner_alpha, 0)) << 8;
		pixel_shader_apply(&g_render_pixel_shader_definition);
		// The four samples lie half a pixel of the smaller picture apart.
		screen_quad_draw_textures(_render_target_quarter_size_first, _blend_mode_off, k_color_write_all, false, false,
			1.0f, 0.5f, 1.0f, (long)k_texture_stage_count, false, false);
		// Each blur pass spreads the glow across the smaller picture.
		long filtered = render_filter_blur(_render_target_quarter_size_first, passes, 1.0f, falloff,
			_render_target_quarter_size_second, NONE, NONE, k_configure_blur_shader, k_blur_window_only,
			brightness_weight, blur_alpha_boost);
		// blend scales the glow by one minus each destination channel, even when discarding the view.
		// The destination's own factor is one, or zero to discard it.
		texture_stage_bind_render_target(0, (short)filtered);
		texture_stage_set_sampling_mode(0, _texture_sampling_clamp_one_level);
#pragma inline_depth(0)
		device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
		device_state_write_cached(D3DRS_SRCBLEND, blend ? k_blend_factor_inverse_target_color : D3DBLEND_ONE);
		device_state_write_cached(D3DRS_DESTBLEND, !discard_destination);
		device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
#pragma inline_depth(255)
		memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
		// Twice the glow times strength, plus twice the mask times composite_alpha if it was drawn
		g_render_pixel_shader_definition.PSTextureModes = k_texture_modes_first_only;
		g_render_pixel_shader_definition.PSCombinerCount = 1 | k_combiner_constants_per_stage;
		color.alpha = composite_alpha;
		color.red = strength;
		color.green = strength;
		color.blue = strength;
		g_render_pixel_shader_definition.PSConstant0[0] = pack_color4f(&color);
		g_render_pixel_shader_definition.PSRGBOutputs[0] =
			COMBINER_SUM_TO(_combiner_temporary0) | k_combiner_result_doubled;
		g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = PS_COMBINERINPUTS(0, 0, 0, _combiner_temporary0);
		g_render_pixel_shader_definition.PSRGBInputs[0] =
			(g_bloom_mask_pass_started ? (long)(_combiner_constant0 | k_combiner_alpha) : 0) |
			(long)PS_COMBINERINPUTS(_combiner_texture0, _combiner_constant0, _combiner_texture0 | k_combiner_alpha, 0);
		pixel_shader_apply(&g_render_pixel_shader_definition);
		screen_quad_draw_textures(g_render_main_target_index, NONE, k_color_write_all, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
		// Drawing goes back to the current pass's target or, without one, to the main target.
		if (g_render_mode_target != NONE)
			surface_select_with_viewport((short)g_render_mode_target, 0, true);
		else
			surface_select_with_viewport((short)g_render_main_target_index, 0, true);
	}
}
