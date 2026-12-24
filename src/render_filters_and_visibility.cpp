// @flags /O2 /arch:SSE /Gr
/* Shared parts of the drawing code: setting render states, texture stages and pixel shaders, the visibility
   test slots that measure how much of a lens flare or of the water is hidden, the light that the structure's
   light samples give at a point, and the filters that work on a whole view (blur, bloom, depth of field,
   fade). */

#include "palette_storage.h"
#include "shader_storage.h"
#include "render_state_storage.h"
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

bool texture_stage_bind_tag_bitmap(long tag, short index, short stage, real priority);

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

/* Binds the bitmaps of the texture stages that the shader pass marks at +0x1420, one bit a stage. A stage's
   slot holds the bitmap tag, the detail level it was last bound with (+0x10), a detail bias (+0x14) and the
   frame of an animated bitmap (+0x18), which wraps around at the tag's bitmap count. Levels run from 0, the
   finest, to 2, and a stage is bound again only for a finer level than before. */
// @retail 0x1b0a0
void __stdcall shader_state_bind_textures(byte *state)
{
    dword remaining = *(dword *)(state + 0x1420);
    while (remaining)
    {
        long index;
        __asm
        {
            bsf ecx, remaining
            mov index, ecx
        }
        byte *entry = state + 0x1320 + index * 0x40;
        if (*(long *)entry != NONE)
        {
            long bitmap = 0;
            real bias = 0.0f;
            if (!(fabs(*(real *)(entry + 0x18)) < 0.0001f))
            {
                long count = *(long *)(g_tag_instances[*(long *)entry & 0xffff].bytes + 0x44);
                bitmap = texture_floor((real)fmod(*(real *)(entry + 0x18), count));
            }
            if (!(entry[4] & 1))
            {
                real adjusted = 0.0f;
                if (!g_render_view_storage.uses_detail_override)
                    adjusted = PIN(*(real *)(entry + 0x14) + *(real *)(state + 0x2c) - 0.5f, 0.0f, 4.0f);
                bias = adjusted;
            }
            real level = (real)texture_floor(bias);
            long level_index = (long)PIN(level, 0.0f, 2.0f);
            if (*(real *)(entry + 0x10) > (real)level_index)
            {
                texture_stage_bind_tag_bitmap(*(long *)entry, (short)bitmap, (short)index, bias);
                *(real *)(entry + 0x10) = (real)level_index;
            }
        }
        remaining &= ~(1 << index);
    }
}

/* What a visibility slot belongs to: a tells a first-person flare, b is the player index, c the kind (0 to 3
   the flares of objects, effects, lights and the sky, 4 the second test of a flare, 5 the water), d the index
   of the owner and e the number of the flare on it. */
struct s_slot_key
{
	byte a;
	union
	{
		long b;
		real amount; /* water_test_visibility reuses the place for the visible fraction */
	};
	long c;
	long d;
	long e;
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

dword __cdecl pack_color3f(const color3f *color);

struct hash_table;
void hash_table_initialize(hash_table *table);
void visibility_slot_release(long index);


hash_table *g_transparent_plane_table;
extern __int64 g_render_frame_count;
s_render_depth_layer g_render_current_depth_layer;
extern real const g_visibility_byte_fraction_scale;
real g_visibility_byte_scale;
// 1 / 255, copied when the program starts. Written this way to match the original's code.
static bool const initialize_byte_fraction_scale = (g_visibility_byte_scale = g_visibility_byte_fraction_scale, true);
dword g_render_state_cache[0xa6];
D3DPIXELSHADERDEF g_render_pixel_shader_definition;
short g_render_stencil_mode = NONE;

void device_state_write_cached(D3DRENDERSTATETYPE state, dword value);

struct s_packed_render_states
{
	byte field_00[0x14];
	byte *data;
};

struct s_render_state_source
{
	byte field_00[0x20];
	s_packed_render_states *states;
};

// Writes a range of the render states of a shader pass to the device. A range holds the first entry in its
// low 9 bits and the count above them; an entry is 5 bytes, the number of the state and its value.
// @retail 0x18900
void __stdcall shader_state_apply_render_states(s_render_state_source const *source, word const *range)
{
	byte const *entry = source->states->data + (*range & 0x1ff) * 5;
	for (long i = 0; i < (*range >> 9); entry += 5, i++)
		D3DDevice_SetRenderStateNotInline((D3DRENDERSTATETYPE)entry[0], *(dword const *)(entry + 1));
}

struct s_render_reset_state
{
    long index;
    byte unknown04[8];
    long fields[5];
    s_packed_render_states *states;
    byte *block;
    byte unknown28[0x40 - 0x28];
    long dirty_switch_mask;
    byte unknown44[0x1320 - 0x44];
    struct { long index; byte unknown04[12]; real value; byte unknown14[0x2c]; } slots[4];
};

// Puts back the render states that the current shader pass changed and forgets the pass and its textures. The
// level 3 is coarser than any real one, so the next use of a stage binds its bitmap.
// @retail 0x16b10
void shader_state_reset(s_render_reset_state *state)
{
    if (state->block)
        shader_state_apply_render_states((s_render_state_source const *)state, (word const *)(state->block + 0x11c));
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
        state->slots[i].index = NONE;
        state->slots[i].value = 3.0f;
    }
}

extern byte *g_render_globals_definition;

// Fills the texture slots of a shader pass from the bitmaps of the material: tag, frame and detail bias. A
// material without a bitmap gets the default one of the render globals.
// @retail 0x16f60
void shader_state_load_bitmaps(byte *state, word const *range)
{
    long i = 0;
    byte *values = *(byte **)(*(byte **)(state + 0xc) + 8);
    byte *entry = *(byte **)(*(byte **)(state + 0x10) + 0x24) + (*range & 0x1ff) * 4;
    for (; i < (*range >> 9); entry += 4, ++i)
    {
        byte *slot = state + 0x320 + entry[0] * 0x40;
        if (*(long *)(values + entry[3] * 12) != NONE)
        {
            long *source = (long *)(values + entry[3] * 12);
            *(long *)slot = source[0];
            *(real *)(slot + 0x18) = (real)source[1];
            *(long *)(slot + 0x14) = source[2];
        }
        else
        {
            *(long *)slot = *(long *)(g_render_globals_definition + 0x64);
            *(real *)(slot + 0x18) = 0.0f;
            *(real *)(slot + 0x14) = 0.0f;
        }
        *(real *)(slot + 0x10) = 3.0f;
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
	real distortion;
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

extern s_bloom_overrides *g_bloom_overrides;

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
	state->distortion = -1.0f;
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
	if (frame >= 0 && (((g_frame_parameters.mode >= 4 && g_frame_parameters.mode <= 7) && frame == g_render_state_storage.frame) || frame > g_render_state_storage.frame || !g_render_state_storage.frame))
	{
		for (long i = 0; i < 511; i++)
			g_render_state_storage.visibility.slots[i].valid = false;
		g_render_state_storage.frame = frame;
		g_render_state_storage.active = true;
		long special_mode = 1;
		if (g_frame_parameters.mode < 4 || g_frame_parameters.mode > 7)
			special_mode = 0;
		g_render_state_storage.can_read_visibility = !(byte)special_mode;
	}
	else
		g_render_state_storage.active = false;
	g_render_state_storage.player_index = NONE;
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
	if (g_render_state_storage.active && !g_render_current_depth_layer.mode)
		g_render_state_storage.player_index = player;
	else
	{
		for (long index = 0; index < g_render_state_storage.visibility.count; index++)
			visibility_slot_release(index);
	}
}

// Reads the player's pixel counts of two frames ago and moves the visible fraction f (0 to 255) of each slot
// toward count / k, k being the pixels of the whole shape. In a frame a flare falls by half of the way and
// rises by an eighth, or by 15/16 and a half when its tag asks for it; the water follows at once. Any visible
// pixel gives at least 1.
// @retail 0x20770
void visibility_slots_read_results(void)
{
	if (g_render_state_storage.active && g_render_state_storage.can_read_visibility && g_render_state_storage.player_index != NONE)
	{
		long frame = g_render_frame_count;
		long player = g_render_state_storage.player_index;

		if (frame > g_render_state_storage.frames[player])
		{
			long set = (frame + 1) % 3;

			for (long i = 0; i < g_render_state_storage.visibility.count; i++)
			{
				s_slot *slot = &g_render_state_storage.visibility.slots[i];

				if (player == slot->b)
				{
					if (slot->valid)
					{
						long count = 0;
						if ((1 << (i & 0x1f)) & g_render_state_storage.visibility.bitsets[set][i >> 5])
						{
							ULONGLONG timestamp;

							if (D3DDevice_GetVisibilityTestResult(i * 3 + set, (UINT *)&count, &timestamp) == S_OK)
							{
								if (slot->k > 0)
								{
									real ratio = (real)count / (real)slot->k;
									ratio = PIN(ratio, 0.0f, 1.0f);
									ratio = ratio * 256.0f;
									dword target = (dword)PIN(ratio, 0.0f, 255.0f);

									if (((1 << slot->c) & 0xf) || slot->c == 4)
									{
										bool slow = false;
										bool fast = false;
										dword current;

										if (slot->size >= 24 && *(long *)&slot->data[0] != NONE)
										{
											s_tag_flags *flags = g_tag_instances[*(long *)&slot->data[0] & 0xffff].flags;
											slow = TEST_FIELD_BIT(flags->fades_in_faster);
											fast = TEST_FIELD_BIT(flags->fades_out_faster);
										}

										current = slot->f;
										if (current > target)
										{
											if (fast)
												slot->f = (target * 15 + current) >> 4;
											else
												slot->f = (current + target) >> 1;
										}
										else if (current < target)
										{
											if (slow)
												slot->f = (current + target) >> 1;
											else
												slot->f = (current * 7 + target) >> 3;
										}
									}
									else
									{
										slot->f = target;
									}

									if (count > 0)
										slot->f = (slot->f < 1) ? 1 : slot->f;
								}
								else
								{
									slot->f = 0;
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

			g_render_state_storage.frames[player] = frame;
		}
	}
}

// Finds the slot with a key or takes a free one and returns its index, or NONE with the tests off or all 511
// slots taken. The data for the draw callback, at most 24 bytes, is stored on the first call in a frame.
// @retail 0x209b0
long visibility_slot_find_or_add(s_slot_key *key, const void *data, long size)
{
	if (!g_render_state_storage.active || g_render_state_storage.player_index == NONE || g_frame_storage.scaled || g_render_current_depth_layer.mode)
		return NONE;

	long index;
	s_slot *slot;
	bool found = false;

	for (index = 0; index < g_render_state_storage.visibility.count; index++)
	{
		slot = &g_render_state_storage.visibility.slots[index];
		if (slot->used && key->a == slot->a && key->b == slot->b && key->c == slot->c && key->d == slot->d && key->e == slot->e)
		{
			found = true;
			break;
		}
	}

	if (!found)
	{
		for (index = 0; index < 511; index++)
		{
			slot = &g_render_state_storage.visibility.slots[index];
			if (!slot->used)
			{
				found = true;
				break;
			}
		}
		if (found)
		{
			visibility_slot_release(index);
			slot->a = key->a != 0;
			slot->b = key->b;
			slot->c = key->c;
			slot->d = key->d;
			slot->e = key->e;
			if (index + 1 > g_render_state_storage.visibility.count)
				g_render_state_storage.visibility.count = index + 1;
		}
	}

	if (!found)
		return NONE;

	slot = &g_render_state_storage.visibility.slots[index];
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
	if (g_render_state_storage.active && g_render_state_storage.player_index != NONE)
	{
		long count = g_render_state_storage.visibility.count;

		if (PIN(index, 0, count - 1) == index)
		{
			if (PIN(value, 0, count - 1) == value || value == NONE)
			{
				s_slot *slot = &g_render_state_storage.visibility.slots[index];

				if (value != NONE)
					slot->j = value;
				else
					slot->j = NONE;
			}
		}
	}
}

// Returns the visible fraction of a slot, 0 to 1, multiplied by that of its linked slot unless told to skip
// it. A slot that is not in use counts as fully visible. The link 0x1ff stands for none, and only one link is
// followed.
// @retail 0x20d80
real visibility_slot_get_fraction(s_slot *slot, bool skip)
{
	real result = 1.0f;

	if (slot->valid && slot->used)
	{
		result = PIN(slot->f * g_visibility_byte_scale, 0.0f, 1.0f);

		if (!skip && slot->j != 0x1ff)
		{
			if (PIN(slot->j, 0, g_render_state_storage.visibility.count - 1) == slot->j)
			{
				s_slot *linked = &g_render_state_storage.visibility.slots[slot->j];

				if (linked->j == 0x1ff && linked->b == slot->b && linked->valid && linked->used)
				{
					real linked_result = PIN(linked->f * g_visibility_byte_scale, 0.0f, 1.0f);
					result = linked_result * result;
				}
			}
		}
	}

	return result;
}

// Fills the alpha stages of the blur shader and returns an output setting that its color stages use as well.
// Written this way to match the original's code.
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

// Builds and sets the pixel shader that makes one color of four samples. With b at 0 the color is their mean;
// the larger b is, the more the brighter sample of each pair counts. The alpha is the mean alpha times 1 + a.
// Both b and a are 0 to 1.
// @retail 0x20f30
void blur_shader_set(real b, real a)
{
    dword count;
    dword outputs;
    dword half = 0xc00;

    memset(&g_render_pixel_shader_definition, 0, sizeof(g_render_pixel_shader_definition));
    g_render_pixel_shader_definition.PSTextureModes = 0x8421;

    b = PIN(b, 0.0f, 1.0f);
    a = PIN(a, 0.0f, 1.0f);

    if (a > 0.0f)
    {
        real value = (a + 1.0f) * 0.5f;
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

    if (b > 0.0f)
    {
        color3f color;
        color.red = b;
        color.green = b;
        color.blue = b;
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

// Tells whether the view is the only one and covers the whole 640 by 480 screen.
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
   to that range, and it is 0 when a and b are closer than 0.0001. Inline to match the original's code. */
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

/* The structure's light samples. */
struct s_light_sample_structure
{
    byte unknown00[0x38];
    s_light_sample_source samples;
};

bool g_light_samples_animated;
s_light_coefficients_storage g_light_coefficients_storage;
bool spherical_harmonics_evaluate_directional_light(vector3f const *direction, dword order, real red, real green, real blue,
    real *red_result, real *green_result, real *blue_result);

real distance_sq3f(point3f const *a, point3f const *b);
PRIVATE __forceinline void copy_light_sample(s_light_sample const *sample, byte order, real *red, real *green, real *blue, vector3f *direction)
{
    long bytes = order * order * sizeof(real);
    memcpy(red, sample->red, bytes);
    memcpy(green, sample->green, bytes);
    memcpy(blue, sample->blue, bytes);
    *direction = sample->direction;
}

/* The light at a position, from the structure's light samples: the nearest sample, or the nearest one blended
   with the nearest sample on the other side of the position, along the line between them. While the samples
   are animated (g_light_samples_animated) the current coefficients are used, and without samples a pure green
   light from above; direction is not set in these two cases. order is the number of bands, order * order the
   coefficients a color. */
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
            memcpy(red, g_light_coefficients_storage.red, sizeof(g_light_coefficients_storage.red));
            memcpy(green, g_light_coefficients_storage.green, sizeof(g_light_coefficients_storage.green));
            memcpy(blue, g_light_coefficients_storage.blue, sizeof(g_light_coefficients_storage.blue));
        }
    }
    else
    {
        vector3f fallback = { 0.0f, 0.0f, -1.0f };
        spherical_harmonics_evaluate_directional_light(&fallback, order, 0.0f, 1.0f, 0.0f, red, green, blue);
    }
}

real g_stipple_opacity;
long g_render_active_mode;
long g_render_mode_target;
extern long g_lightmap_stage_palette_indices[4];
dword *opacity_mask_for_value(real value);
void shadow_map_states_end(void);
void shadow_compare_states_end(void);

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

dword __cdecl pack_color4f(color4f const *color);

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
void shader_state_build_combiners(byte *state)
{
    unsigned long output = 0;
    byte *definition = *(byte **)(state + 0x20);
    byte *blocks = *(byte **)(definition + 0x2c);
    dword *values = *(dword **)(definition + 0x34);
    byte *selection = *(byte **)(state + 0x24);
    *(dword *)(state + 0x14fc) = *(dword *)(selection + 0xde);
    *(dword *)(state + 0x1504) = *(dword *)(selection + 0xe6);
    *(dword *)(state + 0x1500) = *(dword *)(selection + 0xe2);
    bool final = false;
    for (long i = 0; i < (*(word *)(*(byte **)(state + 0x24) + 0xf6) >> 9); ++i)
    {
        short *entry = *(short **)(*(byte **)(state + 0x20) + 0x24) + ((*(word *)(*(byte **)(state + 0x24) + 0xf6) & 0x1ff) + i) * 2;
        state[0x1520 + i] = (byte)output;
        short source = entry[0];
        byte *block;
        if (source == NONE)
            block = blocks + ((word)entry[1] & 0x1ff) * 6;
        else
            block = blocks + (((word)entry[1] & 0x1ff) + *(long *)(state + 0x300 + source * 4)) * 6;
        dword *value = values + (*(word *)(block + 4) & 0x1ff) * 8;
        for (long j = 0; j < (*(word *)(block + 4) >> 9); value += 8, ++j)
        {
            if ((block[2] & 1) && j + 1 == (*(word *)(block + 4) >> 9))
            {
                *(dword *)(state + 0x1444) = value[0];
                *(dword *)(state + 0x1448) = value[2];
                *(dword *)(state + 0x14d0) = value[4];
                *(dword *)(state + 0x14d4) = value[5];
                final = true;
                break;
            }
            *(dword *)(state + 0x14ac + output * 4) = value[0];
            *(dword *)(state + 0x14d8 + output * 4) = value[1];
            *(dword *)(state + 0x1424 + output * 4) = value[2];
            *(dword *)(state + 0x148c + output * 4) = value[3];
            *(dword *)(state + 0x144c + output * 4) = value[4];
            *(dword *)(state + 0x146c + output * 4) = value[5];
            ++output;
        }
    }
    if (!final)
    {
        *(dword *)(state + 0x1444) = 0xc;
        *(dword *)(state + 0x1448) = 0x2000;
    }
    *(dword *)(state + 0x14f8) = (output < 1 ? 1 : output) | 0x11100;
}

struct s_shader_cache;
void vertex_shader_load(s_shader_cache *state, long tag, long index);
void __stdcall vertex_shader_apply(void *state);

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
    vertex_shader_load((s_shader_cache *)g_shader_storage.binding_cache, *(long *)(*(byte **)(g_render_globals_definition + 0x5c) + 0x64), 0);
    vertex_shader_apply(g_shader_storage.binding_cache);
    return true;
}

typedef long (__stdcall *visibility_draw_callback)(s_slot *slot, byte *data);
bool bit_vector_has_bit(dword const *flags, long bit);

// Draws the slots of a player whose kind has its bit in the mask through a callback; indices names the slots,
// or is null for all. With query set the device counts the visible pixels, for visibility_slots_read_results
// to read, and the callback returns the pixel count of the whole shape. A slot whose last test is not
// finished is left out.
// @retail 0x20bb0
void __stdcall visibility_slots_draw(long player, dword mask, long const *indices, long count, bool query, visibility_draw_callback draw)
{
    long frame = (long)g_render_frame_count;
    if (g_render_state_storage.active && g_render_state_storage.frame == frame && g_render_state_storage.player_index != NONE && g_render_state_storage.player_index == player)
    {
        long set = frame % 3;
        if (!indices)
            count = g_render_state_storage.visibility.count;
        for (long i = 0; i < count; ++i)
        {
            long index = indices ? indices[i] : i;
            s_slot *slot = &g_render_state_storage.visibility.slots[index];
            if (slot->valid && player == slot->b && (mask & (1 << slot->c)))
            {
                if (query)
                {
                    long test = index * 3 + set;
                    HRESULT status = S_OK;
                    if (bit_vector_has_bit(g_render_state_storage.visibility.bitsets[set], index))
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
                    slot->k = PIN(total, 0, 65535);
                    if (status == S_OK)
                    {
                        dword *bitset = g_render_state_storage.visibility.bitsets[set];
                        bitset[index >> 5] |= 1 << (index & 31);
                    }
                }
                else
                    draw(slot, slot->data);
            }
        }
    }
}


long __stdcall water_draw_visibility_quad(s_slot *slot, byte *data);
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Starts the visibility test of the water plane and tells whether it may be visible. It counts as visible
// until a finished test finds no pixel of it, but as hidden when it gets no slot. value is handed to the draw
// callback.
// @retail 0x3c270
bool __stdcall water_test_visibility(dword value)
{
    s_slot_key key;
    memset(&key, 0, sizeof(key));
    long player = g_render_view_storage.view_context.player_index;
    key.a = 0;
    key.b = player;
    key.c = 5;
    key.d = 0;
    key.e = 0;
    long index = visibility_slot_find_or_add(&key, &value, 4);
    if (index != NONE)
    {
        bool valid = false;
        bool available;
        if (g_render_state_storage.active)
        {
            /* The barrier keeps the counter's read ahead of the slot's, to match the original's code. */
            long counter = (long)g_render_frame_count;
            _ReadWriteBarrier();
            s_slot *slot = &g_render_state_storage.visibility.slots[index];
            if (slot->valid)
            {
                long frame = (counter + 1) % 3;
                key.amount = PIN(slot->f * g_visibility_byte_scale, 0.0f, 1.0f);
                valid = true;
                available = (g_render_state_storage.visibility.bitsets[frame][index >> 5] & (1 << (index & 31))) == 0;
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

void lightmap_palettes_load(void);
void transparent_planes_load(void);
void weather_initialize(void);

// Loads lightmap palettes and transparent planes and resets the weather for a new structure bsp.
// @retail 0x226a0
void render_bsp_begin(void)
{
    lightmap_palettes_load();
    transparent_planes_load();
    weather_initialize();
}

extern long g_render_main_target_index;
void texture_stage_bind_render_target(short stage, short index);
bool pixel_shader_apply(D3DPIXELSHADERDEF const *program);
void __stdcall screen_quad_draw_textures(long target, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real distortion, real scale,
    long count, bool full_surface, bool viewport_textures);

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
void __stdcall render_target_copy(long texture, long target);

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

void texture_stage_set_sampling_mode(long stage, long mode);
dword __cdecl pack_alpha(real alpha);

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

// Blurs the near layer, render target 18, by first and the far layer, the main target, by second, then draws
// the near layer over the far one. The amounts are blur passes; below 1 the blurred layer is also mixed with
// the sharp one. The first rectangle, at the depth that parts the layers, sets the alpha where the near layer
// drew something.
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
            // Written this way to match the original's code: these calls stay out of line.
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

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
bool g_bloom_mask_drawn;
void surface_select_with_viewport(short index, short element, bool use_depth);

// Takes the parts of the view brighter than distortion into a small target, blurs them and adds them to the
// view, scaled by strength. With blend set, bright places of the view take up less of it; with preserve set
// the result replaces the view. Scripts can override the values in a cutscene. first_factor scales the glow
// mask of render mode 17, which lies in the view's alpha.
// @retail 0x214f0
void __stdcall render_filter_bloom(real passes, real distortion, real strength, real falloff,
    real scale, bool blend, bool preserve)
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
            state->distortion = -1.0f;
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
            if (state->distortion != -1.0f) distortion = state->distortion;
            if (state->strength != -1.0f) strength = state->strength;
            if (state->falloff != -1.0f) falloff = state->falloff;
            if (state->blur_scale != -1.0f) scale = state->blur_scale;
            blend = state->source_blending_enabled;
            preserve = state->discards_destination;
            if (state->composite_alpha != -1.0f) first_factor = state->composite_alpha;
            if (state->blur_offset != -1.0f) second_factor = state->blur_offset;
        }
    }
    passes = passes > 0.0f ? passes : 0.0f;
    distortion = PIN(distortion, 0.0f, 1.0f);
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
        color.red = distortion;
        color.green = distortion;
        color.blue = distortion;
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
        device_state_write_cached(D3DRS_DESTBLEND, !preserve);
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
