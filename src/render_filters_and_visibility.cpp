// @flags /O2 /arch:SSE /Gr
/* Shared parts of the drawing code: setting render states, texture stages and pixel shaders, the visibility
   test slots that measure how much of a lens flare or of the water is hidden, the light that the structure's
   light samples give at a point, and the filters that work on a whole view (blur, bloom, depth of field,
   fade). */

#include "shader_pass_records.h"
#include "bitmap_sequences.h"
#include "shader_pass_state.h"
#include "palette_storage.h"
#include "render_globals_definition.h"
#include "shader_storage.h"
#include "visibility_test_storage.h"
#include "view_context_storage.h"

#include "base_definitions.h"
#include "packed_shader_alpha.h"
#include "frame_storage.h"
#include "depth_parameters_storage.h"
#include "light_coefficients_storage.h"
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "sampler_state.h"
#include "globals.h"
#include "real_math_types.h"
#include "timed_effect.h"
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
#include "flexible_surface.h"
#include "hs_game_evaluators.h"
#include "spherical_harmonics.h"
#include "fullscreen_passes.h"
#include "texture_creation.h"
#include "render_pass_states.h"
#include "object_baked_lighting.h"
#include "render_queue.h"
#include "render_lights_shadows_sky.h"
#include "selected_source_pass.h"
#include "cutscene_state.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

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

/* The animation frame wraps at the bitmap count. Detail levels run from 0 (finest) to 2.
   A stage binds again only for a finer level. */
// @retail 0x1b0a0
void __stdcall shader_state_bind_textures(byte *data)
{
    s_render_reset_state *state = (s_render_reset_state *)data;
    dword remaining = state->texture_stage_mask;
    while (remaining)
    {
        long index;
        __asm
        {
            bsf ecx, remaining
            mov index, ecx
        }
        s_shader_texture_slot *entry = (s_shader_texture_slot *)(data + 0x1320 + index * 0x40);
        if (entry->bitmap_tag != NONE)
        {
            long bitmap = 0;
            real bias = 0.0f;
            if (!(fabs(entry->frame) < 0.0001f))
            {
                long count = g_tag_instances[entry->bitmap_tag & 0xffff].group->bitmap_count;
                bitmap = texture_floor((real)fmod(entry->frame, count));
            }
            if (!(entry->flags & 1))
            {
                real adjusted = 0.0f;
                if (!g_render_view_storage.uses_detail_override)
                    adjusted = PIN(entry->detail_bias + state->scale_bias - 0.5f, 0.0f, 4.0f);
                bias = adjusted;
            }
            real level = (real)texture_floor(bias);
            long level_index = (long)PIN(level, 0.0f, 2.0f);
            if (entry->detail_level > (real)level_index)
            {
                texture_stage_bind_tag_bitmap(entry->bitmap_tag, (short)bitmap, (short)index, bias);
                entry->detail_level = (real)level_index;
            }
        }
        remaining &= ~(1 << index);
    }
}

/* These five fields identify the same test across frames. */
struct s_slot_key
{
	byte for_first_person;
	union
	{
		long player_index;
		real amount; /* water_test_visibility reuses the place for the visible fraction */
	};
	long kind;
	long owner_index;
	long flare_index;
};

struct s_tag_flags
{
	byte unknown00[0x28];
	unsigned short flag0 : 1;
	unsigned short flag1 : 1;
	unsigned short flag2 : 1;
	unsigned short flag3 : 1;
	unsigned short fades_in_faster : 1;
	unsigned short fades_out_faster : 1;
};


hash_table *g_transparent_plane_table;
s_render_depth_layer g_render_current_depth_layer;
real g_visibility_slot_byte_scale;
// Startup copies the constant 1/255 into writable storage for visibility tests.
static bool const initialize_byte_fraction_scale = (g_visibility_slot_byte_scale = g_visibility_byte_fraction_scale, true);
dword g_render_state_cache[0xa6];
D3DPIXELSHADERDEF g_render_pixel_shader_definition;
short g_render_stencil_mode = NONE;

struct s_packed_render_states
{
	byte field_00[0x14];
	byte *data;
};

// Writes a range of the render states of a shader pass to the device. A range holds the first entry in its
// low 9 bits and the count above them; an entry is 5 bytes, the number of the state and its value.
// @retail 0x18900
void __stdcall shader_state_apply_render_states(s_render_reset_state const *source, word const *range)
{
	byte const *entry = source->states->data + (*range & 0x1ff) * 5;
	for (long i = 0; i < (*range >> 9); entry += 5, i++)
		D3DDevice_SetRenderStateNotInline((D3DRENDERSTATETYPE)entry[0], *(dword const *)(entry + 1));
}

// Puts back the render states that the current shader pass changed and forgets the pass and its textures. The
// level 3 is coarser than any real one, so the next use of a stage binds its bitmap.
// @retail 0x16b10
void shader_state_reset(s_render_reset_state *state)
{
    if (state->block)
        shader_state_apply_render_states(state, (word const *)(state->block + 0x11c));
    state->fields[0] = 0;
    state->fields[1] = 0;
    state->fields[2] = 0;
    state->fields[3] = 0;
    state->fields[4] = 0;
    state->states = 0;
    state->block = 0;
    state->index = NONE;
    state->dirty_switch_mask = NONE;
    for (long i = 0; i < 4; i++)
    {
        state->slots[i].bitmap_tag = NONE;
        state->slots[i].detail_level = 3.0f;
    }
}

// Fills the texture slots of a shader pass from the bitmaps of the material: tag, frame and detail bias. A
// material without a bitmap gets the default one of the render globals.
// @retail 0x16f60
void shader_state_load_bitmaps(byte *data, word const *range)
{
    s_render_reset_state *state = (s_render_reset_state *)data;
    long i = 0;
    byte *values = *(byte **)(state->parameter_data + 8);
    byte *entry = *(byte **)(state->tables + 0x24) + (*range & 0x1ff) * 4;
    for (; i < (*range >> 9); entry += 4, ++i)
    {
        s_shader_texture_slot *slot = (s_shader_texture_slot *)(data + 0x320 + entry[0] * 0x40);
        if (*(long *)(values + entry[3] * 12) != NONE)
        {
            long *source = (long *)(values + entry[3] * 12);
            slot->bitmap_tag = source[0];
            slot->frame = (real)source[1];
            slot->detail_bias_bits = source[2];
        }
        else
        {
            slot->bitmap_tag = render_globals_get()->default_bitmap.tag_index;
            slot->frame = 0.0f;
            slot->detail_bias = 0.0f;
        }
        slot->detail_level = 3.0f;
    }
}

// Sets the stencil states for one of seven modes and remembers the mode. 0 turns the test off; 1 and 2 write
// 0 and 255 where something is drawn. 3 draws only where bit 0 is clear, 4 where it is set, 5 where it is
// clear, setting bit 1 there, and 6 where bits 0 and 1 are both clear.
// @retail 0x15370
void render_state_set_stencil_mode(short mode)
{
	switch (mode)
	{
	case 0:
		device_state_write_cached(D3DRS_STENCILENABLE, FALSE);
		g_render_stencil_mode = mode;
		return;
	case 1: case 2:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		device_state_write_cached(D3DRS_STENCILREF, mode == 1 ? 0 : 255);
		device_state_write_cached(D3DRS_STENCILMASK, 255);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, 255);
		g_render_stencil_mode = mode;
		return;
	case 3:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		device_state_write_cached(D3DRS_STENCILREF, 0);
		device_state_write_cached(D3DRS_STENCILMASK, 1);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, 0);
		g_render_stencil_mode = mode;
		return;
	case 4:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_NOTEQUAL);
		device_state_write_cached(D3DRS_STENCILREF, 0);
		device_state_write_cached(D3DRS_STENCILMASK, 1);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, 0);
		g_render_stencil_mode = mode;
		return;
	case 5:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		device_state_write_cached(D3DRS_STENCILREF, 2);
		device_state_write_cached(D3DRS_STENCILMASK, 1);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, 2);
		g_render_stencil_mode = mode;
		return;
	case 6:
		device_state_write_cached(D3DRS_STENCILENABLE, TRUE);
		device_state_write_cached(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		device_state_write_cached(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		device_state_write_cached(D3DRS_STENCILREF, 0);
		device_state_write_cached(D3DRS_STENCILMASK, 3);
		device_state_write_cached(D3DRS_STENCILWRITEMASK, 0);
		g_render_stencil_mode = mode;
		return;
	}
	g_render_stencil_mode = mode;
}

// Mode 0 turns stippling and the sample alpha state off, 1 turns only stippling on, 2 only the sample alpha
// state.
// @retail 0x15680
void render_state_set_stipple_mode(short mode)
{
	switch (mode)
	{
	case 0:
		device_state_write_cached(D3DRS_STIPPLEENABLE, FALSE);
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
		break;
	case 1:
		device_state_write_cached(D3DRS_STIPPLEENABLE, TRUE);
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0);
		break;
	case 2:
		device_state_write_cached(D3DRS_STIPPLEENABLE, FALSE);
		device_state_write_cached(D3DRS_SAMPLEALPHA, 0x110);
		break;
	}
}

struct s_bloom_overrides
{
	bool is_enabled;
	bool reset_requested;
	byte unknown02[2];
	real blur_pass_count;
	real brightness_threshold;
	real strength;
	real falloff;
	real blur_scale;
	bool source_blending_enabled;
	bool discards_destination;
	bool flag1a;
	byte unknown1b;
	real composite_alpha;
	real blur_offset;
};

// Allocates the values with which scripts override the bloom of a cutscene, in the saved game state. -1 means
// that a value is not set.
// @retail 0x20eb0
void bloom_overrides_allocate(void)
{
	long size = sizeof(s_bloom_overrides);
	byte *memory = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	game_state_globals.cpu_allocation_size += size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
	s_bloom_overrides *state = (s_bloom_overrides *)memory;
	g_bloom_overrides = state;
	state->is_enabled = false;
	state->reset_requested = false;
	state->blur_pass_count = -1.0f;
	state->brightness_threshold = -1.0f;
	state->strength = -1.0f;
	state->falloff = -1.0f;
	state->blur_scale = -1.0f;
	state->source_blending_enabled = true;
	state->discards_destination = false;
	state->composite_alpha = -1.0f;
	state->blur_offset = -1.0f;
	state->flag1a = false;
}

// Marks all visibility slots as not asked for in the new frame. A slot that nobody asks for again is released
// by visibility_slots_read_results. The frame modes 4 to 7 may draw the same frame once more and read no
// results.
// @retail 0x206a0
void visibility_slots_begin_frame(void)
{
	long frame = g_render_frame_count;
	if (frame >= 0 && (((g_frame_parameters.mode >= 4 && g_frame_parameters.mode <= 7) && frame == g_visibility_test_storage.frame) || frame > g_visibility_test_storage.frame || !g_visibility_test_storage.frame))
	{
		for (long i = 0; i < 511; i++)
			g_visibility_test_storage.visibility.slots[i].valid = false;
		g_visibility_test_storage.frame = frame;
		g_visibility_test_storage.active = true;
		long special_mode = 1;
		if (g_frame_parameters.mode < 4 || g_frame_parameters.mode > 7)
			special_mode = 0;
		g_visibility_test_storage.can_read_visibility = !(byte)special_mode;
	}
	else
		g_visibility_test_storage.active = false;
	g_visibility_test_storage.player_index = NONE;
}

// Returns the present value, 0 to 1, of one of the 32 timed effect values. It moves in a straight line from
// the start to the end value; with equal start and end times it stays at the start value.
// @retail 0x20560
real timed_effect_get_value(long index)
{
	real result = 0.0f;

	if (g_timed_effect_globals && index >= 0 && index < 32)
	{
		real fraction = 0.0f;

		if (g_timed_effect_globals->times[index][1] != g_timed_effect_globals->times[index][0])
		{
			fraction = (real)PIN((g_frame_parameters.time - g_timed_effect_globals->times[index][0]) / (g_timed_effect_globals->times[index][1] - g_timed_effect_globals->times[index][0]), 0.0, 1.0);
		}

		result = (1.0f - fraction) * g_timed_effect_globals->values[index][0] + g_timed_effect_globals->values[index][1] * fraction;
		result = PIN(result, 0.0f, 1.0f);
	}

	return result;
}

// Names the player whose slots this view uses, or releases all slots when the tests are off or the view is
// drawn in depth layers.
// @retail 0x20720
void visibility_slots_begin_view(long player)
{
	if (player == NONE)
		return;
	if (g_visibility_test_storage.active && !g_render_current_depth_layer.mode)
		g_visibility_test_storage.player_index = player;
	else
	{
		for (long index = 0; index < g_visibility_test_storage.visibility.count; index++)
			visibility_slot_release(index);
	}
}

// Reads the player's test set from two frames ago. The target is 256 times the visible pixel count
// divided by the whole shape's pixel count, capped at 255. Water uses it directly. Flares move
// halfway down or 1/8 up toward it. Tag flags can increase these steps to 15/16 down or 1/2 up.
// @retail 0x20770
void visibility_slots_read_results(void)
{
	if (g_visibility_test_storage.active && g_visibility_test_storage.can_read_visibility && g_visibility_test_storage.player_index != NONE)
	{
		long frame = g_render_frame_count;
		long player = g_visibility_test_storage.player_index;

		if (frame > g_visibility_test_storage.frames[player])
		{
			long set = (frame + 1) % 3;

			for (long i = 0; i < g_visibility_test_storage.visibility.count; i++)
			{
				s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[i];

				if (player == slot->player_index)
				{
					if (slot->valid)
					{
						long count = 0;
						if ((1 << (i & 0x1f)) & g_visibility_test_storage.visibility.bitsets[set][i >> 5])
						{
							ULONGLONG timestamp;

							if (D3DDevice_GetVisibilityTestResult(i * 3 + set, (UINT *)&count, &timestamp) == S_OK)
							{
								if (slot->total_pixels > 0)
								{
									real ratio = (real)count / (real)slot->total_pixels;
									ratio = PIN(ratio, 0.0f, 1.0f);
									ratio = ratio * 256.0f;
									dword target = (dword)PIN(ratio, 0.0f, 255.0f);

									if (((1 << slot->kind) & 0xf) || slot->kind == 4)
									{
										bool fades_in_faster = false;
										bool fades_out_faster = false;
										dword current;

										if (slot->size >= 24 && *(long *)&slot->data[0] != NONE)
										{
											s_tag_flags *flags = g_tag_instances[*(long *)&slot->data[0] & 0xffff].flags;
											fades_in_faster = TEST_FIELD_BIT(flags->fades_in_faster);
											fades_out_faster = TEST_FIELD_BIT(flags->fades_out_faster);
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
					else
					{
						visibility_slot_release(i);
					}
				}
			}

			g_visibility_test_storage.frames[player] = frame;
		}
	}
}

// Returns the matching slot index or allocates one of 511 slots. Disabled tests, a missing player,
// a scaled frame, a depth layer or a full table with no match give NONE. The first request per frame
// copies the callback data. Callers must fit it in 24 bytes.
// @retail 0x209b0
long visibility_slot_find_or_add(s_slot_key *key, const void *data, long size)
{
	if (!g_visibility_test_storage.active || g_visibility_test_storage.player_index == NONE || g_frame_storage.scaled || g_render_current_depth_layer.mode)
		return NONE;

	long index;
	s_visibility_slot *slot;
	bool found = false;

	for (index = 0; index < g_visibility_test_storage.visibility.count; index++)
	{
		slot = &g_visibility_test_storage.visibility.slots[index];
		if (slot->used && key->for_first_person == slot->for_first_person && key->player_index == slot->player_index && key->kind == slot->kind && key->owner_index == slot->owner_index && key->flare_index == slot->flare_index)
		{
			found = true;
			break;
		}
	}

	if (!found)
	{
		for (index = 0; index < 511; index++)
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
			slot->player_index = key->player_index;
			slot->kind = key->kind;
			slot->owner_index = key->owner_index;
			slot->flare_index = key->flare_index;
			if (index + 1 > g_visibility_test_storage.visibility.count)
				g_visibility_test_storage.visibility.count = index + 1;
		}
	}

	if (!found)
		return NONE;

	slot = &g_visibility_test_storage.visibility.slots[index];
	if (!slot->valid)
	{
		slot->size = size;
		slot->used = 1;
		slot->valid = 1;
		if (size > 0)
			memcpy(slot->data, data, size);
	}

	return index;
}

// Links the slot at index to the one at value, whose visible fraction then multiplies its own; NONE clears
// the link.
// @retail 0x20b40
void visibility_slot_set_link(long value, long index)
{
	if (g_visibility_test_storage.active && g_visibility_test_storage.player_index != NONE)
	{
		long count = g_visibility_test_storage.visibility.count;

		if (PIN(index, 0, count - 1) == index)
		{
			if (PIN(value, 0, count - 1) == value || value == NONE)
			{
				s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[index];

				if (value != NONE)
					slot->linked_slot_index = value;
				else
					slot->linked_slot_index = NONE;
			}
		}
	}
}

// Returns visibility from 0 to 1, or 1 for an unused or invalid slot. Unless skip is set, multiply
// by the linked slot's fraction if it is valid, in use, belongs to the same player and has no link
// of its own. The link value 0x1ff means no link.
// @retail 0x20d80
real visibility_slot_get_fraction(s_visibility_slot *slot, bool skip)
{
	real result = 1.0f;

	if (slot->valid && slot->used)
	{
		result = PIN(slot->visible_fraction * g_visibility_slot_byte_scale, 0.0f, 1.0f);

		if (!skip && slot->linked_slot_index != 0x1ff)
		{
			if (PIN(slot->linked_slot_index, 0, g_visibility_test_storage.visibility.count - 1) == slot->linked_slot_index)
			{
				s_visibility_slot *linked = &g_visibility_test_storage.visibility.slots[slot->linked_slot_index];

				if (linked->linked_slot_index == 0x1ff && linked->player_index == slot->player_index && linked->valid && linked->used)
				{
					real linked_result = PIN(linked->visible_fraction * g_visibility_slot_byte_scale, 0.0f, 1.0f);
					result = linked_result * result;
				}
			}
		}
	}

	return result;
}

// Fills the alpha stages of the blur shader and returns an output setting that its color stages use as well.
PRIVATE __forceinline dword blur_shader_set_alpha_stages(dword inputs, dword stage_outputs)
{
    dword outputs = 0x30c00;
    g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18201920;
    g_render_pixel_shader_definition.PSAlphaOutputs[0] = outputs;
    g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x1a201b20;
    g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0x30d00;
    g_render_pixel_shader_definition.PSAlphaInputs[2] = inputs;
    g_render_pixel_shader_definition.PSAlphaOutputs[2] = stage_outputs;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1c00;
    return outputs;
}

// The shader favors brighter samples as brightness_weight rises and multiplies mean alpha by 1 + alpha_boost.
// @retail 0x20f30
void blur_shader_set(real brightness_weight, real alpha_boost)
{
    dword count;
    dword outputs;
    dword half = 0xc00;

    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 0x8421;

    brightness_weight = PIN(brightness_weight, 0.0f, 1.0f);
    alpha_boost = PIN(alpha_boost, 0.0f, 1.0f);

    if (alpha_boost > 0.0f)
    {
        real value = (alpha_boost + 1.0f) * 0.5f;
        real x;
        if (value < 0.0f) x = 0.0f;
        else
        {
            x = 1.0f;
            if (!(value > 1.0f)) x = value;
        }
        real scale = 255.0f;
        long v = 0;
        __asm
        {
            fld x
            fld scale
            fmulp st(1), st
            fistp v
            shl v, 24
        }
        g_render_pixel_shader_definition.PSConstant1[2] = v;
        outputs = blur_shader_set_alpha_stages(0x1c121d12, half);
    }
    else
        outputs = blur_shader_set_alpha_stages(0x1c201d20, 0x30c00);

    count = 3;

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
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8200940;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x20c00;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0xcc012020;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = outputs;
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc082c09;
        g_render_pixel_shader_definition.PSRGBOutputs[2] = half;
        g_render_pixel_shader_definition.PSRGBInputs[3] = 0xa200b40;
        g_render_pixel_shader_definition.PSRGBOutputs[3] = 0x20d00;
        g_render_pixel_shader_definition.PSRGBInputs[4] = 0xcd012020;
        g_render_pixel_shader_definition.PSRGBOutputs[4] = 0x30d00;
        g_render_pixel_shader_definition.PSRGBInputs[5] = 0xd0a2d0b;
        g_render_pixel_shader_definition.PSRGBOutputs[5] = 0xd00;
        g_render_pixel_shader_definition.PSRGBInputs[6] = 0xc200d40;
        g_render_pixel_shader_definition.PSRGBOutputs[6] = 0x20400;
        g_render_pixel_shader_definition.PSRGBInputs[7] = 0xc4012020;
        g_render_pixel_shader_definition.PSRGBOutputs[7] = 0x30400;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x40c0d00;
        count = 8;
    }
    else
    {
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8200920;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = outputs;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0xa200b20;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0x30d00;
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc200d20;
        g_render_pixel_shader_definition.PSRGBOutputs[2] = outputs;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
    }

    g_render_pixel_shader_definition.PSCombinerCount = count | 0x11000;
    D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
}

// Sets a render state on the device and keeps its value in the table of current states.
// @retail 0x222d0
void device_state_write_cached(D3DRENDERSTATETYPE state, dword value)
{
	g_render_state_cache[state] = value;
	D3DDevice::SetRenderState(state, value);
}

// Sets a texture stage state on the device. Unlike the render states, its value is not kept.
// @retail 0x224f0
void texture_stage_state_write_direct(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value)
{
	D3DDevice_SetTextureStageState(stage, type, value);
}

// Empties the table of transparent planes when a structure bsp is let go.
// @retail 0x226b0
void render_bsp_end(void)
{
	if (g_transparent_plane_table)
		hash_table_initialize(g_transparent_plane_table);
}

struct s_lightmap_checksum_view
{
	long field_00;
	long checksum;
	byte field_08[0x14];
	long handle;
};

struct s_structure_checksum_view
{
	byte field_00[8];
	long checksum;
};

// Tells whether the current lightmap has a bitmap and was made for the current structure bsp.
__declspec(noinline)
// @retail 0x226d0
bool lightmap_matches_structure(void)
{
	bool result = false;
	if (g_level_baked_lighting && g_level_baked_lighting->count > 0 && g_loaded_level_section)
	{
		s_lightmap_checksum_view *block = (s_lightmap_checksum_view *)g_level_baked_lighting->bsp;
		if (block->handle != NONE && block->checksum == ((s_structure_checksum_view *)g_loaded_level_section)->checksum)
			result = true;
	}
	return result;
}

// Tests for a full 640 by 480 viewport with at most one player view.
// @retail 0x22710
bool render_view_is_full_screen(void)
{
	bool result = false;

	if (g_frame_storage.left == 0 && g_frame_storage.top == 0 && g_frame_storage.right == 0x280 && g_frame_storage.bottom == 0x1e0 && g_render_player_view_count <= 1)
		result = true;

	return result;
}

/* Blends two sets of size * size lighting coefficients; t runs from 0, the first set, to 1, the second.
   Inline to match the original's code. */
// @retail 0x22750
inline void spherical_harmonics_interpolate(const real *first, const real *second, long size, real t, real *out)
{
	long count = size * size;

	for (long i = 0; i < count; i++)
		out[i] = (second[i] - first[i]) * t + first[i];
}

/* Returns how far c lies along the line from a, which gives 0, to b, which gives 1. The result is not limited
   to that range, and it is 0 for lengths up to 0.0001. Inline to match the original's code. */
// @retail 0x22c30
inline real segment_get_point_fraction(const point3f *a, const point3f *c, const point3f *b)
{
	vector3f segment, offset;
	vector3f *v1_reference = &segment;
	real result;

	offset.i = a->x - c->x;
	offset.j = a->y - c->y;
	offset.k = a->z - c->z;
	result = 0.0f;
	v1_reference->i = a->x - b->x;
	v1_reference->j = a->y - b->y;
	v1_reference->k = a->z - b->z;

	real length = (real)sqrt(v1_reference->k * v1_reference->k + v1_reference->j * v1_reference->j + v1_reference->i * v1_reference->i);
	if (length > 0.0001f)
	{
		real inverse = 1.0f / length;
		v1_reference->i *= inverse;
		v1_reference->j *= inverse;
		v1_reference->k *= inverse;
		result = (v1_reference->k * offset.k + v1_reference->j * offset.j + v1_reference->i * offset.i) / length;
	}

	return result;
}


struct s_light_sample
{
    point3f position;
    real red[9], green[9], blue[9];
    byte unknown78[0x2c];
    vector3f direction;
    byte unknownb0[0x2c];
};

struct s_light_sample_source
{
    long count;
    s_light_sample *entries;
};

struct s_light_sample_structure
{
    byte unknown00[0x38];
    s_light_sample_source samples;
};

bool g_light_samples_animated;
s_light_coefficients_storage g_light_coefficients_storage;

PRIVATE __forceinline void copy_light_sample(s_light_sample const *sample, byte order, real *red, real *green, real *blue, vector3f *direction)
{
    long bytes = order * order * sizeof(real);
    memcpy(red, sample->red, bytes);
    memcpy(green, sample->green, bytes);
    memcpy(blue, sample->blue, bytes);
    *direction = sample->direction;
}

/* Blends the nearest light sample with the nearest on the opposite side of the point, using the
   point's projection onto their line. Each color has order * order coefficients for order bands.
   Animated lighting and the fallback for missing samples leave direction unchanged. */
// @retail 0x22cf0
void __stdcall light_samples_evaluate_at_point(s_light_sample_source const *source, real *red, real *green, real *blue, byte order,
    vector3f *direction, point3f const *position)
{
    s_light_sample_structure const *structure = (s_light_sample_structure const *)g_level_baked_lighting->bsp;
    if (structure->samples.count > 0)
    {
        long count = structure->samples.count;
        if (!g_light_samples_animated)
        {
            if (count == 1)
            {
                copy_light_sample(source->entries, order, red, green, blue, direction);
                return;
            }
            // Both searches require distances below 1024 units. The first defaults to sample zero.
            real closest_distance = 1048576.0f;
            long nearest = 0;
            for (long i = 0; i < count; ++i)
            {
                real distance = distance_sq3f(&source->entries[i].position, position);
                if (distance < closest_distance)
                {
                    closest_distance = distance;
                    nearest = i;
                }
            }
            real other_distance = 1048576.0f;
            vector3f delta;
            vector3d_from_points3d(&source->entries[nearest].position, position, &delta);
            s_light_sample const *first = &source->entries[nearest];
            long opposite = NONE;
            for (long i = 0; i < count; ++i)
            {
                if (i != nearest)
                {
                    vector3f offset;
                    vector3d_from_points3d(&source->entries[i].position, position, &offset);
                    real projection = delta.k * offset.k;
                    projection += delta.j * offset.j;
                    projection += offset.i * delta.i;
                    if (projection <= 0.0f)
                    {
                        vector3f difference;
                        vector3d_from_points3d(&source->entries[i].position, position, &difference);
                        real distance = difference.k * difference.k;
                        distance += difference.j * difference.j;
                        distance += difference.i * difference.i;
                        if (distance < other_distance)
                        {
                            other_distance = distance;
                            opposite = i;
                        }
                    }
                }
            }
            s_light_sample const *second = opposite != NONE ? &source->entries[opposite] : NULL;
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
            memcpy(red, g_light_coefficients_storage.red, sizeof(g_light_coefficients_storage.red));
            memcpy(green, g_light_coefficients_storage.green, sizeof(g_light_coefficients_storage.green));
            memcpy(blue, g_light_coefficients_storage.blue, sizeof(g_light_coefficients_storage.blue));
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

// Ends a render mode: puts back the stipple, palette and shadow states and clears the current mode. The jumps
// in the last two cases are written this way to match the original's code.
// @retail 0x445d0
void render_mode_end(void)
{
	if (!(fabs(g_stipple_opacity - 1.0f) < 0.0001f))
	{
		D3DDevice_SetStipple(opacity_mask_for_value(1.0f));
		g_stipple_opacity = 1.0f;
	}
	switch (g_render_active_mode)
	{
	case 3:
		D3DDevice_SetPalette(0, g_palette_storage.palette);
		g_lightmap_stage_palette_indices[0] = NONE;
		break;
	case 10:
		shadow_map_states_end();
		break;
	case 11:
		shadow_compare_states_end();
		break;
	case 16: goto reset;
	case 17: goto reset;
	}
reset:
	g_render_active_mode = 0;
	g_render_mode_target = NONE;
}

long g_immediate_primitive_type;
bool g_immediate_draw_active;

__declspec(noinline) void immediate_primitive_end(void);

// Begins lines, a line strip, triangles or quads unless that kind of primitive is open already.
// @retail 0x1ee60
void immediate_primitive_begin(long primitive)
{
	if (g_immediate_primitive_type != primitive)
	{
		immediate_primitive_end();
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, 0x3f800000);
		switch (primitive)
		{
		case 1: D3DDevice::Begin(D3DPT_LINELIST); break;
		case 2: D3DDevice::Begin(D3DPT_LINESTRIP); break;
		case 3: D3DDevice::Begin(D3DPT_TRIANGLELIST); break;
		case 4: D3DDevice::Begin(D3DPT_QUADLIST); break;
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
	if (g_immediate_primitive_type)
	{
		real size = 1.0f;
		dword *device = (dword *)D3D__pDevice;
		dword *push = (dword *)device[0];
		if (push >= (dword *)device[1])
			push = D3DDevice_MakeSpace();
		push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
		push[1] = 0;
		device[0] = (dword)(push + 2);
		dword flags = device[2];
		device[2] = flags & ~0x1800;
		if (flags & 0x1000)
			D3D::SetFence(1);
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)&size);
		g_immediate_primitive_type = 0;
	}
}

struct s_shader_sampler_states
{
	byte filters;
	byte mip_filters;
	byte color_flags;
	byte mip_limits;
	byte address_u, address_v, address_w, unknown07;
	dword border_color;
	dword key_color;
	dword color_sign;
	dword lod_bias;
};

// Writes the sampler states of each texture stage of a shader pass to the device. The range is packed as in
// shader_state_apply_render_states, one entry a stage; the smaller settings share a byte, 4 bits each.
// @retail 0x189a0
void shader_state_apply_samplers(byte const *state, word const *range)
{
	word const *const *range_reference = &range;
	byte *definition = *(byte **)(state + 0x20);
	s_shader_sampler_states *entry = *(s_shader_sampler_states **)(definition + 0x1c) + (**range_reference & 0x1ff);
	for (long stage = 0; stage < (**range_reference >> 9); ++stage)
	{
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSU, entry->address_u);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSV, entry->address_v);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ADDRESSW, entry->address_w);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAGFILTER, (dword)entry->mip_filters & 15);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MINFILTER, entry->filters >> 4);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPFILTER, entry->mip_filters >> 4);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MIPMAPLODBIAS, entry->lod_bias);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAXMIPLEVEL, entry->mip_limits >> 4);
		D3DDevice_SetTextureStageState(stage, D3DTSS_MAXANISOTROPY, (dword)entry->mip_limits & 15);
		D3DDevice_SetTextureStageState(stage, D3DTSS_COLORKEYOP, entry->color_flags >> 4);
		D3DDevice_SetTextureStageState(stage, D3DTSS_COLORSIGN, entry->color_sign);
		D3DDevice_SetTextureStageState(stage, D3DTSS_ALPHAKILL, (dword)entry->color_flags & 15);
		D3DDevice_SetTextureStageState(stage, D3DTSS_BORDERCOLOR, entry->border_color);
		D3DDevice_SetTextureStageState(stage, D3DTSS_COLORKEYCOLOR, entry->key_color);
		++entry;
	}
}

// Sets the pixel shader for weather particles: textured points, or plain lines when alternate is set. The
// result is always true.
// @retail 0x39780
bool weather_particles_set_shader(bool alternate)
{
	D3DPIXELSHADERDEF definition;
	memset(&definition, 0, sizeof(definition));
	definition.PSCombinerCount = 0x11101;
	definition.PSTextureModes = (!alternate) << 15;
	definition.PSInputTexture = 0;
	definition.PSDotMapping = 0;
	definition.PSCompareMode = 0;
	definition.PSConstant1[0] = 0;
	definition.PSConstant0[0] = 0;
	definition.PSAlphaOutputs[0] = 0xc0;
	definition.PSRGBOutputs[0] = 0xc0;
	if (!alternate)
	{
		definition.PSRGBInputs[0] = 0xc4cb0000;
		definition.PSAlphaInputs[0] = 0xd4db1010;
	}
	else
	{
		definition.PSRGBInputs[0] = 0xc4200000;
		definition.PSAlphaInputs[0] = 0xd4301010;
	}
	definition.PSFinalCombinerConstant0 = 0;
	definition.PSFinalCombinerConstant1 = 0;
	definition.PSC0Mapping = 0xffffffff;
	definition.PSC1Mapping = 0xffffffff;
	definition.PSFinalCombinerInputsABCD = 0x0c200000;
	definition.PSFinalCombinerInputsEFG = 0x1c80;
	definition.PSFinalCombinerConstants = 0x1ff;
	D3DDevice_SetPixelShaderProgram(&definition);
	return true;
}

struct s_screen_point
{
    short x, y;
};

// Draws a line strip of one color through a list of screen points. The device takes the color with red and
// blue exchanged.
// @retail 0x1ed70
void immediate_draw_line_strip(color4f const *color, s_screen_point const *points, short count)
{
    s_screen_point const *const *points_reference = &points;
    short const *count_reference = &count;
    short vertex_count = *count_reference;
    dword packed = pack_color4f(color);
    immediate_primitive_begin(2);
    dword *device = (dword *)D3D__pDevice;
    dword volatile *push = (dword *)device[0];
    if (push >= (dword *)device[1])
        push = D3DDevice_MakeSpace();
    dword swapped = (packed & 0xff00ff00) | ((packed & 0xff) << 16) | ((packed >> 16) & 0xff);
    push[0] = 0x41964;
    push[1] = swapped;
    device[0] = (dword)(push + 2);
    if (vertex_count > 0)
    {
        s_screen_point const *point = *points_reference;
        long remaining = (word)vertex_count;
        do
        {
            D3DDevice_SetVertexData2s(0, point->x, point->y);
            ++point;
        }
        while (--remaining);
    }
    immediate_primitive_end();
}

// Puts the pixel shader of a pass together from the combiner blocks that its current options select, and
// notes at +0x1520 of the state the stage each block starts at. A block can end in the final stage; without
// one the shader puts out the color of its first temporary register, fully opaque.
// @retail 0x1ba00
void shader_state_build_combiners(byte *data)
{
    s_render_reset_state *state = (s_render_reset_state *)data;
    unsigned long output = 0;
    byte *definition = state->records;
    byte *blocks = *(byte **)(definition + 0x2c);
    dword *values = *(dword **)(definition + 0x34);
    s_shader_pass_program_view *selection = (s_shader_pass_program_view *)state->block;
    state->program.PSTextureModes = selection->texture_modes;
    state->program.PSInputTexture = selection->input_texture;
    state->program.PSDotMapping = selection->dot_mapping;
    bool final = false;
    for (long i = 0; i < (state->variant->combiner_range >> 9); ++i)
    {
        short *entry = *(short **)(state->records + 0x24) + ((state->variant->combiner_range & 0x1ff) + i) * 2;
        data[0x1520 + i] = (byte)output;
        short source = entry[0];
        s_shader_combiner_block *block;
        if (source == NONE)
            block = (s_shader_combiner_block *)(blocks + ((word)entry[1] & 0x1ff) * 6);
        else
            block = (s_shader_combiner_block *)(blocks + (((word)entry[1] & 0x1ff) + state->switches[source]) * 6);
        dword *value = values + (block->stage_range & 0x1ff) * 8;
        for (long j = 0; j < (block->stage_range >> 9); value += 8, ++j)
        {
            if ((block->flags & 1) && j + 1 == (block->stage_range >> 9))
            {
                state->program.PSFinalCombinerInputsABCD = value[0];
                state->program.PSFinalCombinerInputsEFG = value[2];
                state->program.PSFinalCombinerConstant0 = value[4];
                state->program.PSFinalCombinerConstant1 = value[5];
                final = true;
                break;
            }
            state->program.PSRGBInputs[output] = value[0];
            state->program.PSRGBOutputs[output] = value[1];
            state->program.PSAlphaInputs[output] = value[2];
            state->program.PSAlphaOutputs[output] = value[3];
            state->program.PSConstant0[output] = value[4];
            state->program.PSConstant1[output] = value[5];
            ++output;
        }
    }
    if (!final)
    {
        state->program.PSFinalCombinerInputsABCD = 0xc;
        state->program.PSFinalCombinerInputsEFG = 0x2000;
    }
    state->program.PSCombinerCount = (output < 1 ? 1 : output) | 0x11100;
}

// Sets the states and the pixel shader that turn the view into gray levels to measure its brightness: 0.30 of
// the red, 0.59 of the green and 0.11 of the blue.
// @retail 0x246a0
bool __stdcall luminance_filter_set_states(void *context)
{
    device_state_write_cached(D3DRS_COLORWRITEENABLE, 0x1010101);
    device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
    device_state_write_cached(D3DRS_ALPHATESTENABLE, 0);
    device_state_write_cached(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    device_state_write_cached(D3DRS_ZWRITEENABLE, 0);
    device_state_write_cached(D3DRS_CULLMODE, 0);
    device_state_write_cached(D3DRS_STENCILENABLE, 0);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_BORDER);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_BORDER);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_BORDER);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 0x1001;
    g_render_pixel_shader_definition.PSConstant0[0] = 0xff4c961c;
    g_render_pixel_shader_definition.PSRGBInputs[0] = 0x1080000;
    g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x20c0;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x2000;
    D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, render_globals_get()->vertex_shaders[12].tag_index, 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}

typedef long (__stdcall *visibility_draw_callback)(s_visibility_slot *slot, byte *data);

// Calls draw for the player's selected slot kinds, using all slots if indices is null. With query set,
// the device counts visible pixels and draw returns the whole shape's pixel count. The three test sets
// rotate by frame. A pending result in the set being reused skips that slot.
// @retail 0x20bb0
void __stdcall visibility_slots_draw(long player, dword mask, long const *indices, long count, bool query, visibility_draw_callback draw)
{
    long frame = (long)g_render_frame_count;
    if (g_visibility_test_storage.active && g_visibility_test_storage.frame == frame && g_visibility_test_storage.player_index != NONE && g_visibility_test_storage.player_index == player)
    {
        long set = frame % 3;
        if (!indices)
            count = g_visibility_test_storage.visibility.count;
        for (long i = 0; i < count; ++i)
        {
            long index = indices ? indices[i] : i;
            s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[index];
            if (slot->valid && player == slot->player_index && (mask & (1 << slot->kind)))
            {
                if (query)
                {
                    long test = index * 3 + set;
                    HRESULT status = S_OK;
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
                        dword volatile *push = (dword *)device[0];
                        if (push >= (dword *)device[1])
                        {
                            dword full_size = D3D::CDevice::m_PushSegmentSize;
                            push = D3D::MakeRequestedSpace(full_size >> 1, full_size);
                        }
                        push[0] = 0x817c8;
                        push[1] = 1;
                        push[2] = 1;
                        device[0] = (dword)(push + 3);
                        total = draw(slot, slot->data);
                        status = D3DDevice_EndVisibilityTest(test);
                    }
                    slot->total_pixels = PIN(total, 0, 65535);
                    if (status == S_OK)
                    {
                        dword *bitset = g_visibility_test_storage.visibility.bitsets[set];
                        bitset[index >> 5] |= 1 << (index & 31);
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

// Passes value to the water draw callback for a new test. Without a slot the water is hidden.
// Otherwise it counts as visible unless the slot is valid, its test bit is set in the set read this
// frame and its stored visible fraction is zero.
// @retail 0x3c270
bool __stdcall water_test_visibility(dword value)
{
    s_slot_key key;
    memset(&key, 0, sizeof(key));
    long player = g_render_view_storage.view_context.player_index;
    key.for_first_person = 0;
    key.player_index = player;
    key.kind = 5;
    key.owner_index = 0;
    key.flare_index = 0;
    long index = visibility_slot_find_or_add(&key, &value, 4);
    if (index != NONE)
    {
        bool valid = false;
        bool available;
        if (g_visibility_test_storage.active)
        {
            /* The barrier keeps the counter's read ahead of the slot's, to match the original's code. */
            long counter = (long)g_render_frame_count;
            _ReadWriteBarrier();
            s_visibility_slot *slot = &g_visibility_test_storage.visibility.slots[index];
            if (slot->valid)
            {
                long frame = (counter + 1) % 3;
                key.amount = PIN(slot->visible_fraction * g_visibility_slot_byte_scale, 0.0f, 1.0f);
                valid = true;
                available = (g_visibility_test_storage.visibility.bitsets[frame][index >> 5] & (1 << (index & 31))) == 0;
            }
            else
            {
                key.amount = 0.0f;
                available = false;
            }
        }
        else
        {
            key.amount = 0.0f;
            available = false;
        }
        visibility_slots_draw(player, 0x20, &index, 1, true, water_draw_visibility_quad);
        if (valid && !available && !(key.amount > 0.0f)) return false;
        return true;
    }
    return false;
}

// Loads lightmap palettes and transparent planes and resets the weather for a new structure bsp.
// @retail 0x226a0
void render_bsp_begin(void)
{
    lightmap_palettes_load();
    transparent_planes_load();
    weather_initialize();
}

bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);

// Draws the saved frame, render target 18, over the view. Its opacity is strength, 0 to 1, raised to
// exponent.
// @retail 0x22070
void __stdcall render_filter_fade_saved_frame(real strength, real exponent)
{
    strength = strength > 0.0f ? PIN(pow(strength > 1.0f ? 1.0f : strength,
        exponent > 0.0f ? exponent : 0.0f), 0.0f, 1.0f) : 0.0f;
    if (strength > 0.0f)
    {
        texture_stage_bind_render_target(0, 18);
        sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(0, D3DTSS_COLORSIGN, 0);
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
        sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
        sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
        sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = (dword)packed_shader_alpha(strength);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0x8110000;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1100;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        screen_quad_draw_textures(g_render_main_target_index, 7, 0x1010101, false, false,
            1.0f, 0.0f, 1.0f, 1, false, false);
    }
}

typedef bool (__stdcall *t_211a0_vertex)(long, real const *, real const *, real *, long);
void screen_grid_draw_radial(long target, real const *weights, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real low, real high,
    bool full_surface, t_211a0_vertex vertex);

// Sets one render target as the texture of all four stages, clamped at the edges and smoothly filtered.
PRIVATE __forceinline void configure_filter_textures(long const &source)
{
    for (long stage = 0; stage < 4; ++stage)
    {
        texture_stage_bind_render_target(stage, (short)source);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
    }
}

// Blurs a target in passes along lines from its center, doubling the distance each time. The passes draw to
// target and alternate in turn (NONE uses source itself), and the result can be copied to output. Returns the
// target that holds it.
// @retail 0x21360
long render_filter_radial_blur(long count, long source, real radius, real low, real high, long target,
    long alternate, long output, bool configure, bool full_surface, real scale)
{
    real current_radius = radius * 0.01666f;
    if (alternate == NONE)
        alternate = source;
    if (configure)
        blur_shader_set(scale, 0.0f);
    for (long pass = 0; pass < count; ++pass)
    {
        real weights[4];
        weights[0] = current_radius;
        weights[1] = current_radius * 0.33f;
        weights[2] = current_radius * -0.33f;
        weights[3] = 0.0f - current_radius;
        configure_filter_textures(source);
        screen_grid_draw_radial(target, weights, 10, 0x1010101, false, false,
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

// Blurs a target in passes of four samples, spread by distortion and 1 + falloff times wider in each further
// pass. passes can have a fraction, which narrows the last pass. The targets work as in
// render_filter_radial_blur.
// @retail 0x211a0
long render_filter_blur(long source, real passes, real distortion, real falloff,
    long target, long alternate, long output, long configure, long full_surface,
    real scale, real offset)
{
    (void)&output;
    real pass = 0.0f;
    if (alternate == NONE)
        alternate = source;
    if ((byte)configure)
        blur_shader_set(scale, offset);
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
                screen_quad_draw_textures(target, 10, 0x1010101, false, false,
                    1.0f, fraction * distortion, 1.0f, 4, *(bool const *)&full_surface, false);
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

// Blurs the shadow of an object, render target 10, with two passes to give it soft edges.
// @retail 0x222a0
void shadow_map_blur(void)
{
    render_filter_blur(10, 2.0f, 2.0f, 0.5f, 11, NONE, 10, 1, 1, 0.0f, 0.0f);
}

// Sets the pixel shader that copies the color and alpha of the first texture.
PRIVATE __forceinline void configure_filter_copy(void)
{
    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 1;
    g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
    g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 8;
    g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x1800;
    pixel_shader_apply(&g_render_pixel_shader_definition);
}

// The near layer (target 18) uses first as its blur pass count. The far layer (main target) uses second.
// The depth test marks pixels nearer than the split in alpha so the near layer can cover the far one.
// For amounts between 0 and 1, each layer mixes its blurred and sharp images.
// @retail 0x21a80
void __stdcall render_filter_depth_of_field(real first, real second, real depth)
{
    if (first > 0.0f || second > 0.0f)
    {
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = 0x2000;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        D3DDevice_SetPixelShaderProgram(&g_render_pixel_shader_definition);
        screen_quad_draw_textures(18, 10, 0x1000000, true, false, 0.0f - depth,
            0.0f, 1.0f, 0, false, false);
        if (first > 0.0f)
        {
            texture_stage_bind_render_target(0, 18);
            sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
            sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
            sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
            sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
            sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
            sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
            sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
            sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
            sampler_state_write(0, D3DTSS_COLORSIGN, 0);
            sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
            sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
            configure_filter_copy();
            screen_quad_draw_textures(5, 10, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
            long filtered = render_filter_blur(5, first, 1.0f, 0.0f, 6, NONE, NONE, 1, 0, 0.0f, 0.0f);
            real amount = PIN(pow(first > 1.0f ? 1.0f : first, 0.33f), 0.0f, 1.0f);
            texture_stage_bind_render_target(0, (short)filtered);
            texture_stage_set_sampling_mode(0, 4);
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
            else device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
            configure_filter_copy();
            screen_quad_draw_textures(18, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
        }
        if (second > 0.0f)
        {
            texture_stage_bind_render_target(0, (short)g_render_main_target_index);
            texture_stage_set_sampling_mode(0, 4);
            configure_filter_copy();
            screen_quad_draw_textures(5, 10, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
            long filtered = render_filter_blur(5, second, 1.0f, 0.0f, 6, NONE, NONE, 1, 0, 0.0f, 0.0f);
            real amount = PIN(pow(second > 1.0f ? 1.0f : second, 0.33f), 0.0f, 1.0f);
            texture_stage_bind_render_target(0, (short)filtered);
            texture_stage_set_sampling_mode(0, 4);
#pragma inline_depth(0)
            if (amount < 1.0f)
            {
                device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
                device_state_write_cached(D3DRS_SRCBLEND, D3DBLEND_CONSTANTALPHA);
                device_state_write_cached(D3DRS_DESTBLEND, D3DBLEND_INVCONSTANTALPHA);
                device_state_write_cached(D3DRS_BLENDCOLOR, pack_alpha(amount));
                device_state_write_cached(D3DRS_BLENDOP, D3DBLENDOP_ADD);
            }
            else device_state_write_cached(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
            configure_filter_copy();
            screen_quad_draw_textures(g_render_main_target_index, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
        }
        texture_stage_bind_render_target(0, 18);
        texture_stage_set_sampling_mode(0, 3);
        configure_filter_copy();
        screen_quad_draw_textures(0, 7, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
    }
}

bool g_bloom_mask_drawn;

// Blurs color above the brightness threshold and adds it back at the given strength. The glow mask
// in the view's alpha is scaled by first_factor when enabled. Cutscene scripts can override the settings.
// Blending reduces bloom over bright colors.
// @retail 0x214f0
void __stdcall render_filter_bloom(real passes, real brightness_threshold, real strength, real falloff,
    real scale, bool blend, bool discard_destination)
{
    real first_factor, second_factor;
    color4f color;
    first_factor = 1.0f;
    second_factor = 0.4f;
    if (g_cutscene_globals && ((byte *)g_cutscene_globals)[5])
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
            state->blur_scale = -1.0f;
            state->source_blending_enabled = true;
            state->discards_destination = false;
            state->composite_alpha = -1.0f;
            state->blur_offset = -1.0f;
            state->flag1a = false;
        }
        else if (state->is_enabled)
        {
            if (state->blur_pass_count != -1.0f) passes = state->blur_pass_count;
            if (state->brightness_threshold != -1.0f) brightness_threshold = state->brightness_threshold;
            if (state->strength != -1.0f) strength = state->strength;
            if (state->falloff != -1.0f) falloff = state->falloff;
            if (state->blur_scale != -1.0f) scale = state->blur_scale;
            blend = state->source_blending_enabled;
            discard_destination = state->discards_destination;
            if (state->composite_alpha != -1.0f) first_factor = state->composite_alpha;
            if (state->blur_offset != -1.0f) second_factor = state->blur_offset;
        }
    }
    passes = passes > 0.0f ? passes : 0.0f;
    brightness_threshold = PIN(brightness_threshold, 0.0f, 1.0f);
    strength = PIN(strength, 0.0f, 1.0f);
    falloff = PIN(falloff, 0.0f, 1.0f);
    scale = PIN(scale, 0.0f, 1.0f);
    real first_input = first_factor;
    if (first_input < 0.0f) first_factor = 0.0f;
    else if (first_input > 1.0f) first_factor = 1.0f;
    second_factor = PIN(second_factor, 0.0f, 1.0f);
    if (strength > 0.0f || first_factor > 0.0f)
    {
        configure_filter_textures(g_render_main_target_index);
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 0x8421;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11004;
        g_render_pixel_shader_definition.PSAlphaInputs[0] = 0x18201920;
        g_render_pixel_shader_definition.PSAlphaOutputs[0] = 0x30c00;
        g_render_pixel_shader_definition.PSAlphaInputs[1] = 0x1a201b20;
        g_render_pixel_shader_definition.PSAlphaOutputs[1] = 0x30d00;
        g_render_pixel_shader_definition.PSAlphaInputs[2] = 0x1c201d20;
        g_render_pixel_shader_definition.PSAlphaOutputs[2] = 0x30c00;
        g_render_pixel_shader_definition.PSRGBInputs[0] = 0x8200920;
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x30c00;
        g_render_pixel_shader_definition.PSRGBInputs[1] = 0xa200b20;
        g_render_pixel_shader_definition.PSRGBOutputs[1] = 0x30d00;
        g_render_pixel_shader_definition.PSRGBInputs[2] = 0xc200d20;
        g_render_pixel_shader_definition.PSRGBOutputs[2] = 0x30c00;
        color.alpha = 0.125f;
        color.red = brightness_threshold;
        color.green = brightness_threshold;
        color.blue = brightness_threshold;
        g_render_pixel_shader_definition.PSConstant0[3] = pack_color4f(&color);
        g_render_pixel_shader_definition.PSRGBInputs[3] = 0xc200140;
        g_render_pixel_shader_definition.PSRGBOutputs[3] = 0x20d00;
        g_render_pixel_shader_definition.PSAlphaInputs[3] = 0x1c110000;
        g_render_pixel_shader_definition.PSAlphaOutputs[3] = 0x10d00;
        g_render_pixel_shader_definition.PSFinalCombinerConstant0 = (dword)packed_shader_alpha(0.0f);
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = ((g_bloom_mask_drawn ? 0x1c : 0) << 24) | 0xf000d;
        g_render_pixel_shader_definition.PSFinalCombinerInputsEFG = ((g_bloom_mask_drawn ? 0x1d : 0) | 0xc1100) << 8;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        screen_quad_draw_textures(7, 10, 0x1010101, false, false, 1.0f, 0.5f, 1.0f, 4, false, false);
        long filtered = render_filter_blur(7, passes, 1.0f, falloff, 8, NONE, NONE, 1, 0, scale, second_factor);
        texture_stage_bind_render_target(0, (short)filtered);
        texture_stage_set_sampling_mode(0, 4);
#pragma inline_depth(0)
        device_state_write_cached(D3DRS_ALPHABLENDENABLE, 1);
        device_state_write_cached(D3DRS_SRCBLEND, blend ? 0x307 : 1);
        device_state_write_cached(D3DRS_DESTBLEND, !discard_destination);
        device_state_write_cached(D3DRS_BLENDOP, 0x8006);
#pragma inline_depth(255)
        memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
        g_render_pixel_shader_definition.PSTextureModes = 1;
        g_render_pixel_shader_definition.PSCombinerCount = 0x11001;
        color.alpha = first_factor;
        color.red = strength;
        color.green = strength;
        color.blue = strength;
        g_render_pixel_shader_definition.PSConstant0[0] = pack_color4f(&color);
        g_render_pixel_shader_definition.PSRGBOutputs[0] = 0x10c00;
        g_render_pixel_shader_definition.PSFinalCombinerInputsABCD = 0xc;
        g_render_pixel_shader_definition.PSRGBInputs[0] = (g_bloom_mask_drawn ? 0x11 : 0) | 0x8011800;
        pixel_shader_apply(&g_render_pixel_shader_definition);
        screen_quad_draw_textures(g_render_main_target_index, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
        if (g_render_mode_target != NONE)
            surface_select_with_viewport((short)g_render_mode_target, 0, true);
        else
            surface_select_with_viewport((short)g_render_main_target_index, 0, true);
    }
}
