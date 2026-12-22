// @flags /O2 /arch:SSE /Gr
#include "palette_storage.h"
#include "shader_storage.h"
#include "render_state_storage.h"
#include "view_context_storage.h"
/* UNKNOWN_020560.CPP: the timed effect values, the table of visibility
   slots, a pixel shader and the render state wrappers */

#include "unknown_11c920.h"
#include "frame_storage.h"
#include "depth_parameters_storage.h"
#include "light_coefficients_storage.h"
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "sampler_state.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "timed_effect.h"
#include "visibility_slot.h"
#include "unknown_123b30.h"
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

bool function_143c0(long tag, short index, short stage, real priority);

/* Rounds toward negative infinity: truncates, then subtracts one when the
   value was negative and not already whole. */
PRIVATE __forceinline long texture_floor(real value)
{
    __asm
    {
        movss xmm0, value
        cvttss2si eax, xmm0
        cvtsi2ss xmm1, eax
        cmpneqss xmm1, xmm0
        cmpltss xmm0, g_45dbd8
        andps xmm0, xmm1
        movmskps ecx, xmm0
        sub eax, ecx
    }
}

/* The mip level is an integer index: the floored bias pinned to 0..2 and truncated. Comparing
   and storing it as that index, converted where the float is needed, is what matches. */
// @retail 0x1b0a0
void __stdcall function_1b0a0(byte *state)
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
                long count = *(long *)(g_4e3b44[*(long *)entry & 0xffff].bytes + 0x44);
                bitmap = texture_floor((real)fmod(*(real *)(entry + 0x18), count));
            }
            if (!(entry[4] & 1))
            {
                real adjusted = 0.0f;
                if (!g_4ba019)
                    adjusted = PIN(*(real *)(entry + 0x14) + *(real *)(state + 0x2c) - 0.5f, 0.0f, 4.0f);
                bias = adjusted;
            }
            real level = (real)texture_floor(bias);
            long level_index = (long)PIN(level, 0.0f, 2.0f);
            if (*(real *)(entry + 0x10) > (real)level_index)
            {
                function_143c0(*(long *)entry, (short)bitmap, (short)index, bias);
                *(real *)(entry + 0x10) = (real)level_index;
            }
        }
        remaining &= ~(1 << index);
    }
}

struct s_slot_key
{
	byte a;
	union
	{
		long b;
		real amount; /* 0x3c270 keeps its clamped amount here once the lookup is done */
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
	unsigned short flag4 : 1;
	unsigned short flag5 : 1;
};

dword __cdecl pack_color3f(const color3f *color);

struct hash_table;
void hash_table_initialize(hash_table *table);
void function_20e50(long index);


hash_table *g_51f400;
extern __int64 g_485aa0;
s_depth_parameters_13450 g_4850c4;
extern real const g_45dbb4;
real g_5234c8;
// Retail startup at 0x376310 copies the byte normalization scale.
static bool const initialize_byte_fraction_scale = (g_5234c8 = g_45dbb4, true);
dword g_4b81fc[0xa6];
D3DPIXELSHADERDEF g_484f68;
short g_467010 = NONE;

void function_0222d0(D3DRENDERSTATETYPE state, dword value);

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

// @retail 0x18900
void __stdcall function_18900(s_render_state_source const *source, word const *range)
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
    long index40;
    byte unknown44[0x1320 - 0x44];
    struct { long index; byte unknown04[12]; real value; byte unknown14[0x2c]; } slots[4];
};

// @retail 0x16b10
void function_16b10(s_render_reset_state *state)
{
    if (state->block)
        function_18900((s_render_state_source const *)state, (word const *)(state->block + 0x11c));
    state->fields[0] = 0;
    state->fields[1] = 0;
    state->fields[2] = 0;
    state->fields[3] = 0;
    state->fields[4] = 0;
    state->states = 0;
    state->block = 0;
    state->index = NONE;
    state->index40 = NONE;
    for (long i = 0; i < 4; i++)
    {
        state->slots[i].index = NONE;
        state->slots[i].value = 3.0f;
    }
}

extern byte *g_485a80;

// @retail 0x16f60
void function_16f60(byte *state, word const *range)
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
            *(long *)slot = *(long *)(g_485a80 + 0x64);
            *(real *)(slot + 0x18) = 0.0f;
            *(real *)(slot + 0x14) = 0.0f;
        }
        *(real *)(slot + 0x10) = 3.0f;
    }
}

// @retail 0x15370
void function_15370(short mode)
{
	switch (mode)
	{
	case 0:
		function_0222d0(D3DRS_STENCILENABLE, FALSE);
		g_467010 = mode;
		return;
	case 1: case 2:
		function_0222d0(D3DRS_STENCILENABLE, TRUE);
		function_0222d0(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		function_0222d0(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
		function_0222d0(D3DRS_STENCILREF, mode == 1 ? 0 : 255);
		function_0222d0(D3DRS_STENCILMASK, 255);
		function_0222d0(D3DRS_STENCILWRITEMASK, 255);
		g_467010 = mode;
		return;
	case 3:
		function_0222d0(D3DRS_STENCILENABLE, TRUE);
		function_0222d0(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		function_0222d0(D3DRS_STENCILREF, 0);
		function_0222d0(D3DRS_STENCILMASK, 1);
		function_0222d0(D3DRS_STENCILWRITEMASK, 0);
		g_467010 = mode;
		return;
	case 4:
		function_0222d0(D3DRS_STENCILENABLE, TRUE);
		function_0222d0(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILFUNC, D3DCMP_NOTEQUAL);
		function_0222d0(D3DRS_STENCILREF, 0);
		function_0222d0(D3DRS_STENCILMASK, 1);
		function_0222d0(D3DRS_STENCILWRITEMASK, 0);
		g_467010 = mode;
		return;
	case 5:
		function_0222d0(D3DRS_STENCILENABLE, TRUE);
		function_0222d0(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
		function_0222d0(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		function_0222d0(D3DRS_STENCILREF, 2);
		function_0222d0(D3DRS_STENCILMASK, 1);
		function_0222d0(D3DRS_STENCILWRITEMASK, 2);
		g_467010 = mode;
		return;
	case 6:
		function_0222d0(D3DRS_STENCILENABLE, TRUE);
		function_0222d0(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
		function_0222d0(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
		function_0222d0(D3DRS_STENCILREF, 0);
		function_0222d0(D3DRS_STENCILMASK, 3);
		function_0222d0(D3DRS_STENCILWRITEMASK, 0);
		g_467010 = mode;
		return;
	}
	g_467010 = mode;
}

// @retail 0x15680
void function_15680(short mode)
{
	switch (mode)
	{
	case 0:
		function_0222d0(D3DRS_STIPPLEENABLE, FALSE);
		function_0222d0(D3DRS_SAMPLEALPHA, 0);
		break;
	case 1:
		function_0222d0(D3DRS_STIPPLEENABLE, TRUE);
		function_0222d0(D3DRS_SAMPLEALPHA, 0);
		break;
	case 2:
		function_0222d0(D3DRS_STIPPLEENABLE, FALSE);
		function_0222d0(D3DRS_SAMPLEALPHA, 0x110);
		break;
	}
}

struct s_5093e4
{
	bool flag0;
	bool flag1;
	byte unknown02[2];
	real value4;
	real value8;
	real valuec;
	real value10;
	real value14;
	bool flag18;
	bool flag19;
	bool flag1a;
	byte unknown1b;
	real value1c;
	real value20;
};

extern s_5093e4 *g_5093e4;

// @retail 0x20eb0
void function_020eb0(void)
{
	long size = sizeof(s_5093e4);
	byte *memory = game_state_globals.base_address + game_state_globals.cpu_allocation_size;
	game_state_globals.cpu_allocation_size += size;
	function_163ba0(&game_state_globals.allocation_size_checksum, &size, sizeof(size));
	s_5093e4 *state = (s_5093e4 *)memory;
	g_5093e4 = state;
	state->flag0 = false;
	state->flag1 = false;
	state->value4 = -1.0f;
	state->value8 = -1.0f;
	state->valuec = -1.0f;
	state->value10 = -1.0f;
	state->value14 = -1.0f;
	state->flag18 = true;
	state->flag19 = false;
	state->value1c = -1.0f;
	state->value20 = -1.0f;
	state->flag1a = false;
}

// @retail 0x206a0
void function_0206a0(void)
{
	long frame = g_485aa0;
	if (frame >= 0 && (((g_485898 >= 4 && g_485898 <= 7) && frame == g_5234b0) || frame > g_5234b0 || !g_5234b0))
	{
		for (long i = 0; i < 511; i++)
			g_51f40c.slots[i].valid = false;
		g_5234b0 = frame;
		g_51f408 = true;
		long special_mode = 1;
		if (g_485898 < 4 || g_485898 > 7)
			special_mode = 0;
		g_51f409 = !(byte)special_mode;
	}
	else
		g_51f408 = false;
	g_5234c4 = NONE;
}

// @retail 0x20560
real function_020560(long index)
{
	real result = 0.0f;

	if (g_5093e0 && index >= 0 && index < 32)
	{
		real fraction = 0.0f;

		if (g_5093e0->times[index][1] != g_5093e0->times[index][0])
		{
			fraction = (real)PIN((g_4858a0 - g_5093e0->times[index][0]) / (g_5093e0->times[index][1] - g_5093e0->times[index][0]), 0.0, 1.0);
		}

		result = (1.0f - fraction) * g_5093e0->values[index][0] + g_5093e0->values[index][1] * fraction;
		result = PIN(result, 0.0f, 1.0f);
	}

	return result;
}

// @retail 0x20720
void function_020720(long player)
{
	if (player == NONE)
		return;
	if (g_51f408 && !g_4850c8)
		g_5234c4 = player;
	else
	{
		for (long index = 0; index < g_51f40c.count; index++)
			function_20e50(index);
	}
}

// @retail 0x20770
void function_020770(void)
{
	if (g_51f408 && g_51f409 && g_5234c4 != NONE)
	{
		long frame = g_485aa0;
		long player = g_5234c4;

		if (frame > g_5234b4[player])
		{
			long set = (frame + 1) % 3;

			for (long i = 0; i < g_51f40c.count; i++)
			{
				s_slot *slot = &g_51f40c.slots[i];

				if (player == slot->b)
				{
					if (slot->valid)
					{
						long count = 0;
						if ((1 << (i & 0x1f)) & g_51f40c.bitsets[set][i >> 5])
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
											s_tag_flags *flags = g_4e3b44[*(long *)&slot->data[0] & 0xffff].flags;
											slow = TEST_FIELD_BIT(flags->flag4);
											fast = TEST_FIELD_BIT(flags->flag5);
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
						function_20e50(i);
					}
				}
			}

			g_5234b4[player] = frame;
		}
	}
}

// @retail 0x209b0
long function_0209b0(s_slot_key *key, const void *data, long size)
{
	if (!g_51f408 || g_5234c4 == NONE || g_485607 || g_4850c8)
		return NONE;

	long index;
	s_slot *slot;
	bool found = false;

	for (index = 0; index < g_51f40c.count; index++)
	{
		slot = &g_51f40c.slots[index];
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
			slot = &g_51f40c.slots[index];
			if (!slot->used)
			{
				found = true;
				break;
			}
		}
		if (found)
		{
			function_20e50(index);
			slot->a = key->a != 0;
			slot->b = key->b;
			slot->c = key->c;
			slot->d = key->d;
			slot->e = key->e;
			if (index + 1 > g_51f40c.count)
				g_51f40c.count = index + 1;
		}
	}

	if (!found)
		return NONE;

	slot = &g_51f40c.slots[index];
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

// @retail 0x20b40
void function_020b40(long value, long index)
{
	if (g_51f408 && g_5234c4 != NONE)
	{
		long count = g_51f40c.count;

		if (PIN(index, 0, count - 1) == index)
		{
			if (PIN(value, 0, count - 1) == value || value == NONE)
			{
				s_slot *slot = &g_51f40c.slots[index];

				if (value != NONE)
					slot->j = value;
				else
					slot->j = NONE;
			}
		}
	}
}

// @retail 0x20d80
real function_020d80(s_slot *slot, bool skip)
{
	real result = 1.0f;

	if (slot->valid && slot->used)
	{
		result = PIN(slot->f * g_5234c8, 0.0f, 1.0f);

		if (!skip && slot->j != 0x1ff)
		{
			if (PIN(slot->j, 0, g_51f40c.count - 1) == slot->j)
			{
				s_slot *linked = &g_51f40c.slots[slot->j];

				if (linked->j == 0x1ff && linked->b == slot->b && linked->valid && linked->used)
				{
					real linked_result = PIN(linked->f * g_5234c8, 0.0f, 1.0f);
					result = linked_result * result;
				}
			}
		}
	}

	return result;
}

PRIVATE __forceinline dword function_20f32(dword inputs, dword stage_outputs)
{
    dword outputs = 0x30c00;
    g_484f68.PSAlphaInputs[0] = 0x18201920;
    g_484f68.PSAlphaOutputs[0] = outputs;
    g_484f68.PSAlphaInputs[1] = 0x1a201b20;
    g_484f68.PSAlphaOutputs[1] = 0x30d00;
    g_484f68.PSAlphaInputs[2] = inputs;
    g_484f68.PSAlphaOutputs[2] = stage_outputs;
    g_484f68.PSFinalCombinerInputsEFG = 0x1c00;
    return outputs;
}

// @retail 0x20f30
void function_020f30(real b, real a)
{
    dword count;
    dword outputs;
    dword half = 0xc00;

    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 0x8421;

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
        g_484f68.PSConstant1[2] = v;
        outputs = function_20f32(0x1c121d12, half);
    }
    else
        outputs = function_20f32(0x1c201d20, 0x30c00);

    count = 3;

    if (b > 0.0f)
    {
        color3f color;
        color.red = b;
        color.green = b;
        color.blue = b;
        dword pixel = pack_color3f(&color);
        g_484f68.PSConstant0[1] = pixel;
        g_484f68.PSConstant0[4] = pixel;
        g_484f68.PSConstant0[7] = pixel;
        g_484f68.PSRGBInputs[0] = 0x8200940;
        g_484f68.PSRGBOutputs[0] = 0x20c00;
        g_484f68.PSRGBInputs[1] = 0xcc012020;
        g_484f68.PSRGBOutputs[1] = outputs;
        g_484f68.PSRGBInputs[2] = 0xc082c09;
        g_484f68.PSRGBOutputs[2] = half;
        g_484f68.PSRGBInputs[3] = 0xa200b40;
        g_484f68.PSRGBOutputs[3] = 0x20d00;
        g_484f68.PSRGBInputs[4] = 0xcd012020;
        g_484f68.PSRGBOutputs[4] = 0x30d00;
        g_484f68.PSRGBInputs[5] = 0xd0a2d0b;
        g_484f68.PSRGBOutputs[5] = 0xd00;
        g_484f68.PSRGBInputs[6] = 0xc200d40;
        g_484f68.PSRGBOutputs[6] = 0x20400;
        g_484f68.PSRGBInputs[7] = 0xc4012020;
        g_484f68.PSRGBOutputs[7] = 0x30400;
        g_484f68.PSFinalCombinerInputsABCD = 0x40c0d00;
        count = 8;
    }
    else
    {
        g_484f68.PSRGBInputs[0] = 0x8200920;
        g_484f68.PSRGBOutputs[0] = outputs;
        g_484f68.PSRGBInputs[1] = 0xa200b20;
        g_484f68.PSRGBOutputs[1] = 0x30d00;
        g_484f68.PSRGBInputs[2] = 0xc200d20;
        g_484f68.PSRGBOutputs[2] = outputs;
        g_484f68.PSFinalCombinerInputsABCD = 0xc;
    }

    g_484f68.PSCombinerCount = count | 0x11000;
    D3DDevice_SetPixelShaderProgram(&g_484f68);
}

// @retail 0x222d0
void function_0222d0(D3DRENDERSTATETYPE state, dword value)
{
	g_4b81fc[state] = value;
	D3DDevice::SetRenderState(state, value);
}

// @retail 0x224f0
void function_0224f0(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value)
{
	D3DDevice_SetTextureStageState(stage, type, value);
}

// @retail 0x226b0
void function_0226b0(void)
{
	if (g_51f400)
		hash_table_initialize(g_51f400);
}

struct s_0226d0_block
{
	long field_00;
	long checksum;
	byte field_08[0x14];
	long handle;
};

struct s_0226d0_structure
{
	byte field_00[8];
	long checksum;
};

__declspec(noinline)
// @retail 0x226d0
bool function_0226d0(void)
{
	bool result = false;
	if (g_4e0344 && g_4e0344->count > 0 && g_4e0348)
	{
		s_0226d0_block *block = (s_0226d0_block *)g_4e0344->bsp;
		if (block->handle != NONE && block->checksum == ((s_0226d0_structure *)g_4e0348)->checksum)
			result = true;
	}
	return result;
}

// @retail 0x22710
bool function_022710(void)
{
	bool result = false;

	if (g_48564a == 0 && g_485648 == 0 && g_48564e == 0x280 && g_48564c == 0x1e0 && g_4ba04c <= 1)
		result = true;

	return result;
}

/* inline: both retail callers (0x22850, 0x22cf0) keep the fraction in memory and reload XMM0 before every call */
// @retail 0x22750
inline void function_022750(const real *first, const real *second, long size, real t, real *out)
{
	long count = size * size;

	for (long i = 0; i < count; i++)
		out[i] = (second[i] - first[i]) * t + first[i];
}

// @retail 0x22c30
real function_022c30(const point3f *a, const point3f *c, const point3f *b)
{
	vector3f v1, v2;
	vector3f *v1_reference = &v1;
	real result;

	v2.i = a->x - c->x;
	v2.j = a->y - c->y;
	v2.k = a->z - c->z;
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
		result = (v1_reference->k * v2.k + v1_reference->j * v2.j + v1_reference->i * v2.i) / length;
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
    long unknown00;
    s_light_sample *entries;
};

bool g_5093f4;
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

// score 417 (was 418; 439 earlier): The 0x1c frame lacks the second scan's offset spill and pass counter at retail's 0x2c.
// M3 lane GB r3 (fast with 0x22750, 0x22c30, 0x24550, all MATCH unless noted; control 418, 2094/2122 B, +0x2, frame 0x1c; 18 compiled trials, body unchanged): real_point3d_set for delta/offset on 418 base 418/418 (same code), for delta on source->entries + first ahead 554 (2112 B, frame 0x20); union .n[0..2] for delta on entries 554, for offset on 418 base 433 (2122 B, frame 0x28); direct delta members on entries + first ahead 554; entries + first ahead + second=NULL then if 554; shared 2-caller forwarding helper point3f_difference with 0x22c30 (breaks 0x22c30 at 36, diagnostic only) on entries + first ahead 401 (2124 B, +0x9, frame 0x2c, al 119), with samples for delta/first/second and entries in scan 2 401 (same code), with late first 564 (2130 B, +0x9, frame 0x2c, al 117), on 418 base 417 (2112 B, frame 0x28), with length_sq3f of second diff 550 (frame 0x20: loses offset home when distance_sq3f is replaced by local length_sq3f); nested count==1 else + vector3f_assign fallback 419; typed s_light_sample_source count read 418; first from entries before samples 439; opposite before scan 1 on 418 572; consistent samples before count==1 625; entries + distance_sq3f(position, sample) 561.
// MiniMax A (11-20): no new form, no lower score (418): the fast check's reduced image leaves two of this function's calls unresolved, so it builds 1121 bytes against retail's 2122 and cannot measure the body at all - the plain score stays 418 with the 0x18 frame against retail's 0x2c (retail's homes: the opposite sample, the nearest index, a pass counter, the sample list, the offset vector and the delta vector), the query input, the native vector and ordinal and the fraction homes, and the scans' registers; the position input still arrives in EAX where retail's caller sets it in EDX, a parameter order that may not change here.
// Earlier (418, was 418; 439 earlier):
//
// Frame 0x1c/0x2c (r116); scan 2 walks one sample pointer where retail walks two with a spilled pass counter, and the
// offset vector has no home (retail stores offset.x at +0x24 each pass); delta takes XMM6/spill/XMM7 where retail has XMM5-7.
// Frame 0x18/0x2c; query input, native vector/ordinal and fraction homes remain.
// MiniMax A (11-18): no new form, no lower score (547): retail opens a 0x2c frame with homes for the opposite sample,
// the nearest index, a pass counter, the sample list, the offset vector and the delta vector, where this build opens
// 0x18 and keeps the count in edx with no home, and retail takes the position pointer as its third parameter (edx)
// while this build takes it in eax - a parameter order that may not change here.
// Earlier (547): Frame 0x18/0x2c; query input, native vector/ordinal and fraction homes remain.
// Earlier header (merged r139): Frame 0x18/0x2c; query input, native vector/ordinal and fraction homes remain.
// MiniMax S (11-17): no new form, no lower score (547): retail opens a 0x2c frame with homes for the opposite sample, the nearest index, a pass counter, the sample list, the offset vector and the delta vector, where ours opens 0x18 and keeps the count in edx with no home; retail's nearest scan is a four-wide unrolled pass over the samples with two induction pointers and the closest index in edi, where ours walks a pointer and keeps the closest sample.
// MiniMax D (11-17): no new form, no lower score (547, was 547); retail's 0x2c frame still needs its
// offset.x home at +0x24, the dead store each pass, the pass counter at +0x18 and the hoisted entries
// pointer in scan 2, and retail's EBX/EAX pair against our ECX/EDX stays. The permuter (30 tries,
// annealed) found no better form.
// MiniMax D (11-05): no new form, no lower score; the argument slots agree with retail's (the source
// pointer in the first stack slot, the order byte in the fifth), so the whole difference is the frame,
// 0x18 against retail's 0x2c.
// MiniMax E (11-06): no lower score; retail takes the position pointer as its third parameter (EDX)
// and pops six stack arguments, so retail's declaration has nine parameters against our seven; the
// call sites are in another file and the parameter order may not change, so this cannot be reached here.
// b6O (11-06) walk against retail, block by block, all scores fast build with 0x24550 in the image (BASE 547, 2122 bytes):
// block 1 (0x22cf0-0x22d18, count from the structure bsp and the override flag), the count == 1 copy (0x22d26-0x22d95),
// the override copies (0x234b6-0x234ec) and the fallback call (0x234ef-0x23537: direction (0, 0, -1), colour (0, 1, 0)):
// same fields, directions, constants and arguments as the draft. Nearest scan (0x22da0-0x22f6b): z*z + x*x + y*y,
// strict `distance < closest`, 1048576.0f start, matches. Opposite scan (0x22f6f-0x232e0): delta = position - first
// (z, y, x subtracted then read), projection (z*dk + y*dj) + x*di tested `<= 0.0f` (retail's `comiss 0, p; jb skip` at
// 0x23010), distance (z*z + y*y) + x*x, strict `<`: matches. Blend (0x23440-0x234b3): (second - first) * fraction +
// first per component, fraction `<= 0` copies first (0x2330c), `>= 1.0f` copies second (0x2337d): matches. No behaviour
// difference found in the arithmetic or the branches.
// Tried, not kept (same behaviour, retail's shape): both scans count an index (`i`, with `nearest` and `opposite` as
// indices) instead of walking sample pointers: retail keeps the nearest index in EDI and tests `i != nearest` as
// `cmp eax, edi` (0x22fd0, 0x23250), and turns `opposite` into a pointer only after the scan (0x232e9 imul), where the
// old pointer scans made VC divide the pointer difference by 0xdc (a magic multiply); `second` is a pointer that is NULL
// for opposite == NONE and tested again before the call, which is retail's `cmp esi, -1; je` followed by `add esi, ecx;
// je` (0x232e4-0x232f3), the position pointer now arrives in EDX as retail's caller sets it (0x239a1) where the old body
// had it in EAX; and the entries field is read at each use (retail reloads it at 0x22db5, 0x22f0d and 0x22f6f, caches it
// only for the second scan at 0x22faa and reads it again at 0x2322a). Scores: old body 547; index shape written out 639
// (2057 bytes); with the nearest distance as the existing distance_sq3f (0x24550, its body was written out in the draft)
// 583 (2085 bytes; the scan is then byte for byte retail's); delta through vector3d_from_points3d 583 (same
// code). In the full build on r803 that body also moves the caller 0x23690 330 -> 354, and with this batch's
// unknown_01cf50.cpp changes it costs the matched 0x41640 (the link-time coin flip), so the pointer body stays; the shape is
// retail's, and the old body scores lower only by accident.
// Also tried: scan 2's distance through distance_sq3f with samples read through a local after the first scan
// 458 (2070 bytes, Round 130's body): it adds x*x before y*y (z*z + x*x + y*y), but retail adds (z*z + y*y) + x*x
// (0x23021-0x2303a), a rounding difference, so it is not retail's evaluation order; scan 2 through offset =
// vector3d_from_points3d + dot3f with the distance written k, j, i 652 (2033 bytes), with a samples local after scan 1
// used by the scan, `first` and `second` 671, by the scan alone 582 (1995 bytes; no gain), by the scan and `second` 671; a
// vector3f offset in scan 2 639 (same code as scalars). Still missing: the 0x2c frame (retail homes offset.x at +0x24, a
// dead store at 0x23013 each pass, and delta.k at +0x38), nearest kept in EDI in the unrolled part, one pass counter
// at +0x18, and the hoisted entries pointer in scan 2; dot3f/length_sq3f are not used for the projection and distance
// because their sums run i, j, k where retail's run k, j, i.
// Earlier: Frame 0x18/0x2c; query input, native vector/ordinal and fraction homes remain.
// Earlier: Frame 0x18/0x2c, input/selection homes and scan registers differ (override layout and
// fraction retention now as retail).
// Native point-difference producer subsets nearest/anchor/both/opposite/nearest+opposite/
// anchor+opposite/all: 626/627/626/685/668/685/668; all plus shared dot 668 (exact-only).
// The one-point nearest gains are ineligible; original scalar producers and arithmetic restored.
// Frame 0x1c versus 0x2c; count/selection/projection and fraction homes differ.
// Round 428: complete squared products in both searches, projection products and both 627 each;
// actual selected-record common copy tail, with either/both products and common distance storage,
// 748 each at 1944/2122 bytes. All original sums, copy paths and body restored.
// Round 44: nearest/opposite real cursors with ordinal bounds, alone/both, 646/750/765;
// actual pointer-end traversal alone/both 696/629/798; nearest ordinal/opposite pointer
// 604 (kept, plain; 2138/2122 bytes), inverse 618. Frame shrinks to 0x18; the position
// input arrives in EAX rather than EDX; search/fraction homes remain.
// Round 450: one sample-table observation on cursor/end traversal 594; complete query
// value 729; both 727; live count 604, with table/query/both 594/729/727; entry delta 604.
// Singleton/multi-record shared table scope 589 (kept, plain; 2127/2122 bytes).
// Round 248: pointer-end scans with direct ordinals, pointer/ordinal exclusions and shared
// table ends 736/723/713/737/679/693/735/850; all original traversals restored.
// Round 62 (m3 lane 16): the override copies as the else arm of `if (!g_5093f4)` (retail places them after the
// blend) 581; with the implied `|| opposite == NONE` dropped from the copy-first test 570 (kept, plain); fraction
// assigned under `if (opposite != NONE)` 570; `second` as `opposite != NONE ? samples + opposite : NULL` tested
// before the call (retail's `add esi, ecx; je`) 576; the fraction pieces alone 584; index second scan
// (`j != nearest`) 726, with the fraction pieces 731. Retail-shaped body (index scans over
// `source->entries[i]` with `i != nearest`, ternary `second`, override else arm): 661 at 2033 bytes (LCS-aligned
// 564 against the old body's 987): position stays in EDX as retail, but VC shares one zero register for the
// count test, `nearest` and `i` (`xor eax, eax; cmp ebx, eax` where retail has `test ebx, ebx` and separate
// `xor edi, edi`/`xor eax, eax`) and keeps `nearest` in memory; with that body's first scan declaring y, x, z
// (retail's x, y, z load order) 661; with vector3d_from_points3d/dot3f/length_sq3f in the second scan 661; a short
// `nearest` (diagnostic: no zero merge, `nearest` in EDI, loop 1's registers as retail, but a movsx) 651, aligned
// 294. Retail's 0x2c frame holds two vector3f homes (an x spill at +0x24 and delta.k at +0x38, which shares the
// fallback vector's slots); every vector spelling here scalarizes fully (frame 0x20).
// On the kept 570 body: first scan indexed (`samples + i`) 583; entries read inside the count == 1 arm (aligned 961 ->
// 602, but source and position then arrive in EAX/ECX) 597; both 612; the retail-shaped body with the kept tail 664
// (aligned 425); that body with one `samples` local 715.
// Round 261: Coherent interpolation inline declaration, alone/with fraction-provider inline, each with
// original/unsigned selected ordinals/zero-default fraction/both result forms: 608 each (2145/2122
// bytes). All declarations and original body restored; count/selection/fraction homes and frame
// remain.
// Round 74 (m3 lane 12, fast): the existing cross-file distance_sq3f (0x24550) for scan 1 on this body 570 (same
// code). Retail-shaped index body (scan 1 through distance_sq3f, delta/offset through vector3d_from_points3d, dot3f,
// length_sq3f, `second` ternary then `fraction = 0; if (second) fraction = ...`) 654 (2033 bytes, aligned 307);
// one shared index 654; scan 2's distance through distance_sq3f 576 (2094 bytes, aligned 253: retail's y, z, x loads
// and projection order); with delta assigned k, i, j 608 (2062 bytes, aligned 246: retail's delta loads); either
// dot3f argument order same code; offset written out 583/831 (frame 0x30, entries re-read per component); offset at
// block scope 576/608; `nearest` declared before the count == 1 test 575/607. Still missing there: offset's own
// 12-byte home at +0x14 (retail stores x into it each iteration), delta.k at +0x28, nearest in EDI, and the
// fraction reloaded around 0x22750 (ours keeps it in xmm2 in every form).
// Round 297: Nearest/opposite/both ordinal-first candidate publications 570 each; native unsigned selected ordinals with all four publication pairs 570 each; shared true distance reduction 570. Original state updates, ordinal domains, reductions and complete body restored; frame/input and selected-sample/fraction homes remain.
// Round 299: Nearest/opposite/both selected pointer results 547/803/745; zero-default fraction pairs
// 547/803/745; both pointers with indexed nearest traversal 763/763. One-use nearest-result aliases restored.
// Direct actual selected-record state, no alias, 547; keep this ninth form, plain at exact 2122 bytes with
// all 11610 matches preserved. Original opposite ordinal, traversal, scalar trees and copy/blend paths
// retained. Frame/input, scan and fraction homes remain.
// Round 301: Direct opposite ordinal on nearest-pointer result, counter/pointer-end bounds 815/700; nearest
// indexed 782/685; complete query value 654/614, with indexed nearest 623/602. Original visits, float
// trees and body restored; frame 0x18/0x2c, position transport and scan expansion remain.
// Round 464: actual fallback-vector entry declaration/entry initialization/branch const/
// branch setter with common-exit/nested singleton joins: 547/594/547/547/547/594/547/547.
// Frame remains 0x18 versus 0x2c; original fallback, singleton exit and full body restored.
// Round 506: final direction scaled-difference shared/native producers with late/entry vector,
// dead search-delta reuse or shared setter 557/557/557/547/557/557/557/557. Original
// vector/scalar producers and entire body restored; frame/input and fraction homes remain.
// Round 511: complete sample-position captures nearest/anchor/opposite subsets through
// memcpy 742/589/781/701/873/729/900; all through memmove 1483. Original
// body restored; native frame/input, scan and fraction homes remain.
// Round 136 (m3 lane 6, fast): second scan loading y, z, x 592 (2112 B); the fraction as `= 0; if (opposite !=
// NONE)` 547 (same code); opposite declared after its distance 547 (same code); entries read at the count == 1
// call with the samples local after it 592 (2127 B); y, z, x loads with the if-form fraction 592.
// Also round 136: delta through vector3d_from_points3d 547; scan 2's offset through vector3d_from_points3d, dot3f
// and length_sq3f 547 (both same score at 2122 B).
// DH294: Joint count/selected-ordinal/blend-fraction lexical priorities, seven subsets and all
// with native vector-owner names, 547 each. Original names and complete body restored.
// DH313: Single own-input first-consumer lvalues source/red/green/blue/order/direction/position
// 547 each; entry-owned query-parameter pointer 563. NOT kept: exact-only own-address/alias
// forms fail byte agreement. Original body restored; frame/input, scan and fraction homes remain.
// J242: Existing nearest-distance producer with native anchor/opposite/dot/length consumers, eight
// complete forms 552 each at 2111/2122 bytes. NOT kept: all regress and shorten the exact-length
// starting body. Original searches, scalar groups, copy/interpolation paths and temporary
// declaration restored; frame 0x18/0x2c, query/selection and fraction homes remain.
// Round 140 (m3 lane 6, plain): index body reading `source->entries[i]` at each use, `nearest` index,
// delta assigned k, i, j, `second` ternary then `fraction = 0; if (second)`: 639 (2057 B); scan 1's sum
// as `z*z + y*y + x*x` 639 (same code: VC orders the terms itself); scan 1 through the cross-file
// distance_sq3f 583 (2085 B: retail's x, y, z loads and the esi/ecx pointer pair); with scan 2 through
// vector3d_from_points3d/dot3f/length_sq3f 654 (2033 B, aligned 301); offset declared before scan 2 654
// (same code); scan 2's distance through distance_sq3f with the projection through
// vector3d_from_points3d/dot3f 609 (2062 B, aligned 239: projection and distance share the
// subtractions as in retail, source in ESI); dot3f arguments swapped 609 (same code). Lead: that 609 body
// still lacks the 0x2c frame's offset home (+0x24, retail stores x there each pass) and delta's home
// (delta.k reloaded from +0x38), and `nearest` stays in memory where retail keeps EDI.
// Round 78 (m3 lane 9, fast): the count test inverted with the fallback first 591; delta declared
// at function scope 547 (same code); scan 1 as a pointer-end loop 609 (2143 bytes); `second`
// named before the fraction and passed to 0x22c30 599 (2133 bytes); scan 1's pointer step in the
// for header 547 (same code). Retail's 0x2c frame: opposite +0x10, nearest +0x14, a pass counter
// +0x18, count +0x1c, samples +0x20, a vector home at +0x24 (x stored each pass) and delta.k +0x38.
// Round 144 (m3 lane 6, fast with 0x24550's source in the reduced image, which reproduces the plain check;
// [LCS-aligned] this body [961]): `inline` on 0x22750's definition 560 [943] (2137 bytes): both retail callers
// spill the blend fraction and reload XMM0 before every 0x22750 call (0x22850: `movss xmm0, [esp+0x14]`) and with
// `inline` ours does too (the direction blend then takes retail's XMM1/XMM0 roles), but it is not keepable alone:
// 0x22850 went 237 -> 244 (fast, CAVEAT). With `inline`: scan 2 indexed (`samples + i != first`, `opposite = i`)
// 736 (1958 bytes); both scans indexed 739; the retail-shaped index body (`source->entries[i]` at each use, scan 1
// through distance_sq3f, a `nearest` index, delta/offset through vector3d_from_points3d, dot3f/length_sq3f,
// `i != nearest`) plain 642 [406] (2048 bytes; 1036 without `inline` and distance_sq3f unresolved); distance_sq3f
// given (sample, position) 636 [283]; scan 2's distance through distance_sq3f 561 [217] (2109 bytes); then `second`
// as `opposite != NONE ? &entries[opposite] : NULL`, `fraction = 0; if (second) fraction = ...` 554 [216] (2112
// bytes); on that `nearest` after the closest distance 555, the index declared first 554, `nearest` before the count
// == 1 test 553, `offset` outside scan 2 554, `delta` at function scope 554; per-loop indices on the 636 form 636.
// The 554 form is off by one from the top: VC shares one zero register for the count test, `nearest` and the index
// (`xor eax, eax; cmp ebx, eax`, retail `test ebx, ebx` and later `xor edi, edi`/`xor eax, eax`), keeps `nearest` in
// memory (retail EDI with a home), and the frame is 0x20 against 0x2c (retail's offset and delta vector homes).
// Y556: One point-difference workspace reused across both searches, entry/positive/enabled/
// multiple-record scope, shared setter/point-difference producers: 552/552/552/552/552/552/552/552.
// NOT kept: no byte match or qualifying retail frame/shape recovery; original body restored.
// Round 130 (m3 lane 8, fast; LCS-aligned counts in brackets, this body [506]): retail-shaped index scans with
// `source->entries[i]` at each use 639 [406]; with a samples local read after scan 1 705 [351]; scan 1 through
// distance_sq3f (0x24550) on `source->entries[i]` and scan 2's offset through vector3d_from_points3d + dot3f and
// its distance through distance_sq3f, with the samples local after scan 1 for first, scan 2 and second, `second`
// as a ternary then `fraction = 0; if (second)`: 457 [225] (2070 B, scan 1 byte-identical to retail, position
// in EDX as retail's caller sets it; not kept: the entries field read directly in scan 1 and through the local
// after it is a reload mix), plain check agreed, caller 0x23690 481 -> 490. Consistent forms of it: entries
// read directly everywhere 577 [207] (2094 B, retail's scan-2 pass counter and ESI/ECX pointers, but a shared
// zero register and nearest in memory), the local before scan 1 651 [265], before the count == 1 test 656.
// On the 457 form: scan 2's distance as length_sq3f(&offset) 549; delta assigned k, i, j 479, j, k, i 478;
// dot3f either order or its sum written k, j, i 457 (same code); offset/delta declared at function scope,
// jointly, after first or before samples 457 each (same code); one shared index 457; nearest declared before
// closest_distance 459; `if (i == nearest) continue;` 457. Retail's 0x2c frame keeps delta.i/j in XMM5/6
// with delta.k at +0x38 and stores offset.i to its own home at +0x24; the 457 form spills delta.j/k instead.
// F362: Existing sample copy as const input member, forced/ordinary expansion,
// byte/dword order and pointer/reference direction: 547/799/547/719/547/799/547/719.
// NOT kept: frame/query/search homes stay wrong; outlined copies shrink away from retail.
// Round 404: Actual coefficient-count long/dword/word/size_t producers 547/547/601/547; with separate
// byte extents 547/547/605/547. Original copy span/helper and body restored; frame/input,
// vector/selection and fraction homes remain.
// B410: Existing copier direction memcpy/memmove 547/601; coefficient memmove with
// aggregate/memcpy/memmove direction 649/649/662; native sample reference with direction
// memcpy/memmove or coefficient memmove 547/601/649. NOT kept: neutral or nonretail CRT
// transfer shape and shorter extent. Original copier, all calls and complete body restored.
// P308: Direct failing-candidate skips at nearest/projection/opposite-distance reductions,
// all seven subsets 547 each; all with count/override guard exits 570 at 2109 bytes.
// NOT kept: ties/regression; original searches, guards, helpers and complete body restored.
// P310: Existing coefficient copier returns native direction pointer/reference or sample
// pointer/reference: forced 547/547/547/547; ordinary 621/621/620/620. NOT kept: ties or
// outlining regressions; original full copier, direction consumer and complete body restored.
// Y572: Complete scalar query inputs at nearest/anchor/opposite boundaries, seven
// subsets then immutable full inputs: 605/547/615/605/585/615/585/585. NOT kept:
// no byte match; native query reloads and 0x2c frame remain. Original full body restored.
// Y574: Existing component-array unit-scale difference at nearest/anchor/opposite, seven subsets
// then early uninitialized native vector declarations: 922/547/1247/922/1634/1247/1634/1634. NOT
// kept: anchor ties; search forms suppress native four-wide expansion and regress or shrink;
// native 0x2c frame/query/ordinal/fraction homes remain. Original complete body and helpers
// restored.
// J250: Sole-caller fraction formal orders a/b/c, c/a/b, c/b/a, b/a/c, b/c/a
// 587/547/547/587/587; original-order stdcall/cdecl/inline 547/547/547. NOT kept:
// the 587 forms lose the matched fraction provider and move away from native extent.
// Query/frame/fraction homes remain; pointer-to-ordinal quotient also consumes EDX.
// Original provider contract and target body restored; prior ordinal-loop forms not repeated.
// M3 lane 4 r165 (fast, 0x24550's source in the image; count/aligned/bytes): index scans through distance_sq3f with (position, sample)
// 503/a306/2084, (sample, position) in scan 1 473/a276/2084, in both 457/a225/2070 (round 130's form, a reload mix), in scan 2 only
// 487/a255/2070; entries read at each use everywhere 577/a207/2094: delta orders kij and kji 609/a212/2062, jik and jki 608/a206/2062, ikj
// 578/a210/2094; nearest declared first 576/a207; length_sq3f 654/a287/2033, with dot3f written out 652/a277, with dot3f swapped 654/a287;
// vector3d_from_points3d with a written-out length 652/a277; offset written out with length_sq3f or written out 583/a350/2085, with
// distance_sq3f 761/a375/2289; scalars 583/a350/2085, with distance_sq3f 760/a339/2286. Const references bound to temporaries (the form
// that matched 0x45560): samples 577/a207 (same code as at each use), first 476/a254/2052, both 610/a221/2062, samples with jik/kij
// 608/a206, 609/a212, at-each-use first 610/a221, with jik 579/a221/2094. Nearest indexed at each use with no first pointer 610/a379/2156,
// kij 610/a382, jik 610/a379, delta through vector3d_from_points3d 657/a302/2018, first kept beside it 598/a395/2162, kij 599/a395. Scan 2
// reading offset as above with 1 to 7 dead locals at the top 577/a207 each (no numbering effect). Retail's two vector homes come from two
// spills (offset.x +0x24, stored each pass, about 28 B of the length gap; delta.k +0x38); ours spills delta.j and k, or nothing with
// length_sq3f (delta in xmm3-5 where retail colours xmm5-7). Its `lea ebp, [eax + ecx]` keeps the scaled index in a scratch register.
// J255: Coordinate-range subtraction at nearest/anchor/opposite producers, seven
// standard transform subsets 876/598/1237/912/1533/1362/1554; direct loops throughout 1471.
// NOT kept: all regress and shorten away from 2122 bytes. Original scalar/vector
// producers, reduction trees, includes and full body restored; frame/query/ordinal/fraction homes remain.
// F390: Existing three-use coefficient copier standard forward range copies at red/green/blue,
// seven subsets, then complete backward copies: 615/676/569/580/672/572/579/622. NOT kept: all
// regress; partial forms retain frame 0x18, complete forms shrink it to 0x14 versus native 0x2c.
// Original CRT copies, direction, helper and complete body restored; native
// P335: Standard component-array inner products at nearest/projection/opposite distance,
// seven subsets then complete graph with anchor transform: 845/1136/1138/1444/1417/1088/1402/1438. NOT kept:
// all regress and suppress native scan expansion. Original reductions, includes and complete body restored.
// P342: Standard binary component transforms at nearest/anchor/opposite producers, seven subsets then
// scan-phase output declarations: 876/598/1237/912/1533/1362/1554/1554. NOT kept: no native frame/scan
// recovery or byte match; original producers, includes and whole body restored. Frame 0x18 versus 0x2c,
// query/vector/ordinal/fraction homes remain.
// M380: Actual offset/delta aggregate initializers at nearest/anchor/opposite,
// seven subsets then immutable full vectors: 547 each at 2122 bytes. NOT kept: native
// frame/query/search homes remain; original scalar producers and complete body restored.
// Round 151 (fast; body restored): the index body re-measured: entries direct everywhere 576 (2094 bytes), samples local read after scan 1 459 (2070); a mix, kept only on a match; the local
// used by scan 2 is what gives retail's head and nearest in EDI (ldd/ddl 576; lld/dll/dld 459). On the direct body: `count >= 1` 532 (2096; no shared zero, but `cmp ebx, 1; jl` where retail has
// `test ebx, ebx; jle`: not kept), with `opposite` declared first 527 (2091), other_distance first 543, `source->entries + nearest` 532, delta or first at the top 532, a plain second pointer with
// `opposite != NONE` 533 (2089), length_sq3f(&offset) 610; nearest at function top 575, at the arm 575, after closest 577; one shared index 576; `1 == count` 576. Offset fields written j, k, i 779
// (2335; frame 0x2c, but the subtractions no longer share with the distance), jki/opposite first 772, kji 779. A cross-file difference (function_28e774) for delta, offset or both 459 (same code).
// Retail's frame: opposite +0x10, nearest +0x14, pass counter +0x18, samples +0x20, offset home +0x24 (x spilled before each `jb`), delta home +0x30 (k spilled at +0x38).
// T60: Actual source/query/direction object-reference contracts, seven subsets and
// all with the existing copier sample reference: eight at 547/2122. NOT kept:
// native query register, vector/ordinal homes and frame 0x2c are not recovered.
// Original interfaces, both caller sites, copier and complete body restored.
// Round 75 (m3 lane 10, fast with 0x24550/0x22750/0x22c30/0x146020/0x23690; [difflib-aligned]): index scans reading
// `source->entries[i]` at each use with scalar offsets 639 [406] (2057 B), the scan-2 offset as a vector3f 639; round
// 130's mix (scan 1 through distance_sq3f, a samples local after it) 457 [225] (2070 B; scan 1 byte for byte retail's,
// nearest in EDI), its consistent direct form 577 [207] (2094 B): VC reuses the remainder loop's `source->entries` load
// for `first` and the second scan, so that register costs `nearest` its EDI in scan 1 (hence the shared zero and the
// memory nearest); retail reloads the field after scan 1. On the mix: scan 2 as y, z, x scalars with the kji
// projection and distance 551 [280] (119 bytes short), the vector offset with a kji distance 549 [267], with length_sq3f 549,
// with delta assigned k, i, j as well 549 [271] (all 2005 B: the distance no longer shares the subtractions).
// Y602: Coordinate/reduction/minimum scalar lexical identities, then immutable original-site scratch:
// 547/547/547/547/547/547/547/547.
// NOT kept: no byte match or qualifying native-shape repair; original complete body and helpers restored.
// Y607: Existing scalar coordinate scratch shared across both searches, x/y/z subsets
// then all with shared candidate distance: 547/547/547/547/547/547/547/547. NOT kept: shared
// lifetime forms do not match. Original complete body restored; native frame/query/ordinal/fraction homes remain.
// M403: Native sample position/coefficient-triplet/direction readonly members,
// seven subsets then readonly table input: eight at 547/2122. NOT kept: native
// frame/query/vector/ordinal/fraction homes unchanged; original record and body restored.
// N391: Nearest/opposite cutoffs and paired candidate distances in double, seven subsets:
// 593/630/706/648/692/716/714; all plus projection 820. NOT kept: all regress;
// original scalar domains, expressions and full body restored. Native vector/query homes remain.
// N393: Native nearest/anchor/opposite coordinate-difference double residency, seven
// subsets 648/640/730/645/731/665/753; all plus projection 753. NOT kept: larger,
// unmatched storage domains; original scalar graph restored. Frame/query/vector homes remain.
// M3 lane 12 r136 (fast with 0x24550, 0x22c30, 0x22750, 0x146020 and the caller 0x23690; the plain check agrees on the kept form):
// kept at the same count, 547 (2122 B): delta through the existing vector3d_from_points3d, and scan 2's offset, projection and
// distance through vector3d_from_points3d, dot3f and length_sq3f, in place of their bodies written out as scalars (the emitted sums
// are (y*dj + z*dk) + x*di and (z*z + y*y) + x*x, the same values as retail's; 0x23690 stays 330). Scan 1 through distance_sq3f on
// this body 552 (2111 B), with the other three as well 552; the delta alone 547; scan 2 alone 547 (other registers).
// The retail-shaped index body re-measured 654 (2033 B; register-masked aligned 118 against this body's 397): its first differences
// are `nearest` kept in memory (retail EDI with a home at +0x14) and one zero register shared by the count test, `nearest` and the
// index. On it: `nearest` and `opposite` as a two-long array 654 (same code, frame 0x18); `if (0 < count)` around scan 1 635
// (2039 B); `nearest` through a reference 654 (same code); scan 1 in an inline helper returning the index 1130 (1572 B, the scans
// are no longer unrolled); dot3f with its arguments swapped 654 (same code).
// F417: Remaining-count cursor in nearest/opposite/both passes 575/594/662.
// Postfix admission in nearest/opposite/both 922/1279/1633. Shared remaining count
// 662, shared count and cursor 662. NOT kept: the 0x18 frame remains and postfix
// admission removes the four-wide expansion. Original passes and body restored.
// Round 622: inclusive nearest cursor 590; inclusive indexed nearest 614; opposite ordinal with cursor 792;
// indexed opposite result 727; shared inclusive bound with cursors 770; shared inclusive bound with indices 699;
// cursor searches with ordinal exclusion 779; index searches with ordinal exclusion 684.
// All eight inclusive-bound forms regress. Each inclusive opposite scan shortens the body by at least 130 bytes.
// Two indexed scans with ordinal exclusion get a 0x1c frame and retain four-wide strides at 1992 bytes. The
// baseline query register, vector homes and 0x18 frame remain.
// Round 625: typed sample-position copies at nearest/anchor/opposite and nearest+anchor/
// nearest+opposite/anchor+opposite/all 742/589/701/781/873/729/900; nearest copy through the
// squared-distance helper 892. Existing sample record for active BSP count 547.
// Opposite distance with current bound as conditional/default/explicit fallback 605/645/605.
// NOT kept: the native copies expand the extent or remove the four-wide scan, and the
// candidate-result forms add work to the rejected projection path. The 0x18 frame remains.
// Fraction inside opposite-ordinal/resolved-pointer admission; lower-then-upper tests
// 560/568, upper-then-lower 561/562, partial-before-endpoint 560/569,
// shared selected-endpoint copy 673/672. Frame stays 0x18.
// M3 lane 15 r99 (fast with 0x24550, 0x22c30, 0x22750, 0x146020 and the caller 0x23690; [n] = aligned differing lines, this
// body 547 [961]). The index body re-measured (entries read at each use, scan 1 and scan 2's distance through distance_sq3f
// with the sample first, delta and offset through vector3d_from_points3d, dot3f, a `nearest` index, the ternary second, then
// `fraction = 0; if (second)`): 577 (2094 B) [234], 0x23690 330 -> 354. On it: scan 2's offset through the by-value
// vector3f_assign with the three differences as arguments 761 (2289 B, frame 0x30) [623]: the offset gets a home, but the
// subtractions are no longer shared with the distance (the same code as the offset written out); the delta through
// vector3f_assign as well 761 (same code); the delta alone 577 (same code as the index body); the fallback vector through
// vector3f_assign 578 [247] (on this body 547, same code: the fallback is already float stores); `dword` indices 484 (2110 B)
// [244], a positional accident (unsigned jb/jae where retail has jl/jge), not kept; an index per loop 577 (same code); `first`
// as `&source->entries[nearest]` 577 (same code). Retail read again for the homes: nearest is written to +0x14 only after
// each part of scan 1 and reloaded in scan 2 (once inside the remainder loop's update, at 0x232c3), opposite is stored at
// every update, the offset's x is stored each pass and never read, and the delta's k is the only delta component with a
// store (reloaded into XMM7 after each unrolled pass); the fallback vector is float stores with two `push 0` immediates,
// so the integer zero our index body shares between the count test, nearest and the index does not come from the fallback.
// Round 630: direct opposite winner with indexed records, nearest pointer/ordinal 742/712;
// with a count-bounded cursor 830/781. Convert the winning pointer once after the walk,
// pointer-bounded 711/735, count-bounded 766/762. The frame and query register differences remain.
// M3 lane 12 r146 (fast with 0x24550, 0x22c30, 0x22750, 0x146020 and the caller 0x23690, which stays 330): on this
// pointer body the entries field read at each use (no samples local) 592 (2150 B); only in scan 2 and for the second
// sample 615 (2145 B); the samples local read again after scan 1 547 (same code); the first sample's position in a named
// pointer for the delta 547 (same code); the position's components read into locals before scan 1 605 (2081 B). A `/Gd`
// first-pass compile (the pass LTCG takes register arguments from) keeps the position pointer in a callee-saved register
// in each of these, where retail's EDX needs a scratch register there.
// M3 lane 1 r123 (fast with 0x23690, 0x24550, 0x22750, 0x22c30, 0x146020): retail's two calls push source, red, green,
// blue, order and direction and pass the position last in EDX; the position parameter first, second or sixth (the
// definition, the declaration in src/unknown_023540.cpp and both calls together) 547 each (same code, still EAX), so the
// arrival register follows the body (the index-scan bodies receive it in EDX), not the slot. The fallback as an early
// return 591; the override copies as an early return 584. All restored.
// Round 262 (m3 lane 3, fast with 0x24550, 0x22c30, 0x22750 and the caller 0x23690): the index body (entries read at each
// use, both distances through distance_sq3f, delta and offset through vector3d_from_points3d, dot3f, the ternary second,
// `fraction = 0; if (second)`) re-measured 576 (2094 B): scan 1 is retail's but `nearest` stays in memory (retail EDI,
// stored to +0x14 at the loop exits) and the limit takes EDI; on it the count == 1 copy as an if/else arm with no return
// 576 (same code); `opposite` declared with `nearest` before scan 1 564 (2089 B: the limit moves to retail's EBP, but
// red is then loaded into EDI at the entry and `nearest` stays in memory); that with scan 2's distance as
// length_sq3f(&offset) 660 (2020 B). On this body: `opposite` declared before scan 1 634 (2159 B); the count == 1 copy
// as an if/else arm 547 (same code).
// M3 lane 16 r139 (fast with 0x24550 and the caller 0x23690): the index body (`source->entries[i]` at each use, scan 1 and
// scan 2's distance through distance_sq3f(sample, position), delta and offset through vector3d_from_points3d, dot3f, the
// ternary `second`, `fraction = 0; if (second)`) re-measured 576 (2094 B, frame 0x20; 0x23690 330 -> 354). Its head is
// retail's but for the frame and the shared zero; scan 2 matches retail's shape except that delta.j and delta.k are spilled
// where retail spills only delta.k and gives the offset its own 12-byte home (offset.i stored each pass, never read): that
// home is the 0x2c frame's missing 12 bytes (retail: opposite +0, nearest +4, pass counter +8, count +0xc, samples +0x10,
// offset +0x14, delta +0x20 shared with the fallback vector; other_distance reuses the source argument's slot). On it: the
// offset through a pointer local to it with length_sq3f 654 (2033 B), with distance_sq3f 576 (same code: the pointer folds
// and the offset still has no home); the nearest index renamed so that it sorts after `opposite` 576 (same code: names do
// not move these slots); the fraction as a ternary on `second` 576 (same code); opposite and its distance declared ahead
// of `first` 576 (same code).
// M3 lane 14 r116 (fast with 0x22750, 0x22c30, 0x24550, 0x23690 and 0x22850; kept body confirmed plain): retail's index
// shape with scan 1 through distance_sq3f (0x24550), `nearest` from 0, delta through vector3d_from_points3d, scan 2 on
// `i != nearest` with offset through vector3d_from_points3d and dot3f, `second` as a ternary and the fraction under
// `if (second)`: with the distance as length_sq3f(&offset) 550 (2005 B; the dot then sums (k + i) + j, retail (k + j) + i);
// with the distance as distance_sq3f(sample, position) 459 (2070 B, not kept: it sums (k + i) + j where retail's scan 2 sums
// (k + j) + i, a rounding difference); the distance staged k, j, i on offset 550; the distance as length_sq3f of a second
// difference vector 455 (2070 B: the dot and the distance both sum (k + j) + i as retail, position in EDX as retail's
// caller passes it); then `inline` on 0x22750's definition 435 (2088 B; kept: both retail callers spill the fraction and
// reload XMM0 before every 0x22750 call, and 0x22850 also falls, 226 -> 209 at retail's 987 B). On that body: dot3f
// operands swapped 435 (same code); both difference vectors formed before the dot test 451; the dot written out i, j, k
// 439 (diagnostic); scan 2, first and second through `source->entries` 571 (retail's two-pointer scan 2 and pass counter
// at +0x18, but one shared zero register at the top and `nearest` in memory); scan 2 alone through `source->entries` 549
// (same, frame 0x20); that with `opposite` defined before scan 1 533; offset declared before scan 2 435 (same code);
// delta assigned k, i, j 457 (diagnostic); a named sample pointer in scan 2 456. The caller 0x23690 moves 330 -> 354
// because both its calls now set EDX as retail's do (the only change in its code).
// Self-review: the same body with the distance as length_sq3f(&offset) (no second vector) 531 (2023 B), but its projection
// then sums (k + i) + j where retail and the previous pointer body sum (k + j) + i, so the second vector stays.
// Coordinator review (11-19): the second difference vector (435) recomputes offset by hand, so scan 2's distance goes
// through distance_sq3f(&samples[i].position, position) like scan 1 instead: 439 in the fast and the full check (2088 B),
// 0x22850 209, nothing lost. Retail's scan 2 still sums (k + j) + i, as a vector's length_sq3f would.
// M3 lane 14 r118 (fast with 0x22750, 0x22c30, 0x24550; difflib-aligned counts in brackets, this body 439 [285]):
// scan 2's distance as dot3f(&offset, &offset) 531 [317] (2023 B, the same code as length_sq3f(&offset)); as
// length_sq3f(&offset) 531 (its distance sums (k + j) + i as retail's, its dot (k + i) + j); that with
// dot3f(&offset, &delta) 531 (same code); scan 2 through `source->entries` 554 [220] (2112 B: retail's two pointers,
// pass counter at +0x18 and loop latch, but `nearest` lives in memory in both scans and delta.j is spilled); that with
// length_sq3f(&offset) 635 [296]; that with `if (i == nearest) continue;` 554 (same code). Dead-local scan K = 1..12 on
// the length_sq3f form: 531 at every K, so its dot order is not a symbol-count tie.
// The frame remains 0x1c versus 0x2c, with two induction addresses and the offset spill still missing.
// First sample at the scan exit 439, after the second sample 418 (kept, plain), nearest position
// reference 439, late first record reference 439, candidate position reference/pointer 439/439,
// candidate reference with late first sample 460, with nearest position reference 439.
// Opposite-scan record cursor for projection/distance/both with a count bound
// 590/591/513, or an end bound 1234/1234/1187. A direct winning pointer with
// a count-bounded projection or distance cursor 605/605. NOT kept: all regress;
// the offset spill and independent induction addresses still differ.
// M3 lane 4 r228 (fast with 0x22750, 0x22c30, 0x24550, all MATCH; control 418 at 2094 B; masked aligned rows in brackets,
// control [276]): scan 2's distance as length_sq3f(&offset) 646 (2039 B) [310], with the dot named `projection` 646 [310],
// with a named sample pointer 646 [298]; the dot named on this body 418 (same code). Scan 2 reading source->entries for
// the offset and the distance: 549 at retail's 2122 B [149]: retail's two pointers, pass counter at +0x18 and latch, but
// nearest then leaves EDI in both scans (spilled at +0x10, opposite at +0x14, retail the reverse), delta takes y, z, x
// with y spilled (retail z, x, y with z spilled), no offset.x store, and the distance sums (k + i) + j (0x24550's order,
// retail (k + j) + i). On that body: the distance as length_sq3f(&offset) 628 (2057 B) [139], as dot3f(&offset, &offset)
// 628 [139], as length_sq3f of a second difference vector (diagnostic only, the reverted hand recompute) 544 (2122 B)
// [129]; on that last body opposite declared before scan 1 583 (2097 B) [137], the delta from source->entries with
// samples named after scan 2 561 [341], the delta declared before scan 1 544 (same code). Lead: the two-pointer scan 2
// needs source->entries, and nearest has to keep EDI across both scans.
// Nearest/opposite/both pre-tested while loops 418 each. Positive-domain do loops
// in the nearest/opposite/both scans 971/1092/1612. With the other scan pre-tested
// while, 971/1092. NOT kept: the post-test forms suppress four-wide expansion,
// shorten the body and leave the vector spill and extra induction address unresolved.
// Nearest, opposite and both cutoff scopes 418 each. Reset shared cutoff 418 or 419 before the delta.
// The reset cutoff or separate scopes with live table reads in scan two 549/549. One table snapshot
// across both scans 623. NOT kept: the live table forms reach retail length but retain a short frame
// and miss the candidate x store. The snapshot shortens the body, and the other forms tie or regress.
// M3 lane 3 r280 (fast with 0x22750, 0x22c30, 0x24550, all MATCH each time; control 418 at 2094 B, frame 0x1c; [n] =
// aligned differing rows, control [273]). Reading: retail computes the scan-2 offset y, z, x and stores only x to the
// offset's 12-byte home each pass, loads the delta k, i, j and stores only k (at +8 of the home it shares with the
// fallback vector), so both vectors keep their homes; the i product of retail's projection is `delta.i * offset.i`
// where the j and k products have the offset first. A difference helper returning its output pointer (a local
// one-caller copy of the difference helper, diagnostic), chained into dot3f, as a statement or through a pointer local:
// 418 each with the helper distance, 646 with length_sq3f (all the same code as the void helper: the pointer folds, no
// home). The offset's fields assigned directly in place of the difference helper (match-only, a helper body written
// out), with dot3f and the helper distance: i, j, k 433 [255]; j, i, k 435 [253]; j, k, i 435 [265]; i, k, j 427 [268]
// (all 2122 B, frame 0x28: the offset then has its home and its x is stored each pass whatever the field order, the
// delta loads k, i, j with only k stored as retail, the samples pointer keeps its home; still one induction pointer
// and the pass counter in ESI, which is the missing frame dword); k, j, i 469 [241] and k, i, j 469 [251] (2086 B).
// With the distance as length_sq3f(&offset) every order 649 (2039 B, the home is gone again). On the j, k, i form: the
// delta's fields assigned directly too 422 [222] (2094 B); the projection written `offset.k * delta.k + offset.j *
// delta.j + delta.i * offset.i` 428 [268]; the distance written k, j, i on the offset 649; both 649. On the helper
// offset: that written projection 575 (2135 B), with the written distance 646. Scan 2 through `source->entries[i]`:
// helper offset 549 [219] (2122 B, frame 0x20, listed; no samples local at all gives the same code), with length_sq3f
// 628 [286]; with the offset's fields assigned directly 848-859 (2357-2366 B: each field store makes the entries field
// be read again), with length_sq3f 572 (2109 B) in all six orders. Lead: the offset keeps its home when its fields are
// stored directly and the distance repeats the subtractions through the helper; no form here combines that with
// retail's two induction pointers.
// Later in r280 (a compile-only screen first, then the fast check): the induction pointers follow the base's kind, a
// named samples local gives one pointer in either scan, the entries field read gives two; the samples bound as
// `s_light_sample const *const &` to the entries field (same code as the field at each use, 549) with the offset's
// fields assigned directly and the helper distance reaches retail's frame 0x2c with two pointers, the pass counter
// and the offset's x stored each pass, but the distance then repeats its subtractions from the second pointer: 691
// (2228 B) for j, k, i and i, j, k, with dot3f's arguments swapped 691 (same code), with the written projection 696
// (2233 B); with length_sq3f(&offset) 650 (2038 B, frame 0x1c), the helper offset with length_sq3f 628 (2057 B).
// On the samples local, dot3f(&offset, &delta) with the j, k, i fields 435 (same code as the other order).
// Nearest or opposite distance scratch at scan scope 418/418, projection scratch at scan scope 418,
// offset declared before ordinal exclusion 418. Nearest cutoff, zero projection limit, or opposite cutoff
// on the left of its comparison 418/418/418. Both opposite-scan scratch values at scan scope 418.
// All tie. The 0x2c retail frame, second induction address and offset.i store remain unresolved.
// Reused offset norm as square accumulation or grouped sum 646/646. Candidate setter with either
// norm 649/649. Both setters with either norm 649/649. Anchor setter and accumulated norm 646.
// Candidate setter with offset-first dot and accumulated norm 649. NOT kept: 2039-byte extent
// and 0x1c frame, with the candidate-X store still missing.
// Conditional nearest/opposite state assignments, alone or paired, and named projection
// alone or with nearest 418 each. Named projection with opposite or both 1236 each.
// Filtered distance with the current cutoff for a rejected candidate 417. NOT kept:
// one-point gain, extent grows past retail, and the separate frame homes remain.
// Opposite scan with projection continue inside the ordinal arm, separate ordinal/projection guards,
// all rejecting guards, grouped rejection in the ordinal arm, or distance continue inside either
// set of admission arms: 418 each. Split ordinal ranges with positive or rejecting projection 600/600.
// NOT kept: the single scans retain the missing offset and pass-counter homes, and the two ranges regress.
// M3 lane 3 r284 (h2m fast screen with 0x22750, 0x22c30, 0x24550, all MATCH; [n] = aligned rows, control [205]): after
// scan 2 retail threads opposite == NONE straight to the first sample's copy (`cmp esi, -1; je 0x2330c`) and tests
// `second` on the add's flags (`add esi, ecx; mov ebx, esi; je`), where ours materialises the NULL (`xor ebx, ebx` ...
// `test ebx, ebx`). `second = NULL; if (opposite != NONE) second = ...;` 422 [208] (2092 B); `if (opposite != NONE) {
// second = ...; if (second) fraction = ...; }` 440 [205] (2088 B: retail's tail exactly, but a repeated test); `first`
// and `fraction` declared ahead of the ternary `second` 439 [208] (2088 B, plain fast check agrees: retail's threaded tail
// without the repeated test, but `opposite` then takes ESI through the remainder loop where retail keeps it at +0x10);
// `fraction` ahead of `first` 418 (same code); `second` as an if/else 418 (same code), with `first` and `fraction` ahead
// of it 439. The threaded tail needs nothing between `second` and its test.
// Search-role names for the vectors, winning ordinals and pass counters in all seven subsets,
// then all with both cutoffs renamed: 418 each. These names leave the frame and second induction unchanged.
// One direction workspace for anchor and fallback 419, with scan-scope offset or a shared candidate
// position 419/419. One candidate position with aggregate or shared setter offset 433/418. Shared
// direction and aggregate or setter offset 433/419, or with a candidate read from the live table 550.
// The aggregate recovers retail length and the candidate-X spill, with a 0x28 frame.
// The aggregate recovers the candidate-X spill and retail length. Candidate offset named before
// delta 433, reset distance limit 433, separate scan indices 433, named nearest/opposite ordinals
// 433, named sample count 433, opposite scan state declared before delta 417, loop-top ordinal
// skip 433, candidate point pointer 433. NOT kept: the best form gains one, keeps the 0x28 frame
// and lacks retail's second induction address.
// M3 lane 4 r240 (fast with 0x22750, 0x22c30, 0x24550; control 418): scan 2 with the samples bound as a const reference to
// the entries field and the distance taken from the offset: helper offset with length_sq3f 628 (2057 B); fields assigned
// directly i, j, k with dot3f and length_sq3f 650 (2038 B), with the projection and distance written in retail's k, j, i
// order 650 (same code), fields assigned j, k, i 650 each way; helper offset with the written sums 626; plain samples
// local with length_sq3f 646. Retail's distance `(k*k + j*j) + i*i` reuses the offset registers; distance_sq3f sums k, i, j.
// M3 lane 15 r123 (h2m fast screen with 0x22750, 0x22c30, 0x24550, all MATCH each time; control 418, [276] aligned rows).
// Reading: scan 1 of this body is retail's byte for byte. In the all-direct form (549, 2122 B [223]: retail's scan-2 pointer
// pair and pass counter home) `opposite` owns EDI outside scan 2, scan 1's unroll limit takes EDI (`lea edi, [ebx - 3]`,
// retail EBP) and `nearest` has no register in either scan; retail keeps `nearest` in EDI through both scans and spills it
// only around the scan-2 latch, as this body does. Diagnostic: with scan 2's skip test removed `nearest` gets EBP in scan 1
// (628), so its scan-2 use is what costs it the register there. On the all-direct form: every entries read through a
// file-local inline accessor 549 (same code); the accessor with `first` ahead of the delta, a named scan-2 sample pointer,
// dot3f(&offset, &delta) and length_sq3f(&offset) 635 (2051 B), the same without the accessor 635 (same code), the accessor
// with length_sq3f only 628 (2057 B); scan 1 in a file-local helper returning the index, `inline` 1018 (1649 B, stays a
// call), forceinline 549 (same code); scan 2 in a helper taking the nearest index by value, `inline` 1413 (1251 B),
// forceinline 584 (2086 B); both helpers, `inline` 1969 (726 B), forceinline 584, with length_sq3f(&offset) 628;
// `opposite` and its distance declared ahead of or right after `nearest` 583/583 (2097 B); `second` as NULL then
// `if (opposite != NONE)` 541 (2122 B [268]: the count moves to EDI, `nearest` still in memory); the skip as
// `if (i == nearest) continue;` 549 (same code); a second, redundant `i != nearest` in the update 549 (folded,
// diagnostic); `second` kept as a pointer set in the loop 563 (2122 B [339]); `first` ahead of the delta with the delta
// through it 554 (2112 B [216]); that with the skip as a pointer compare against `first` 593 (2066 B). Re-measured: the
// offset's fields assigned directly 433 (2122 B [259]), with a const reference to the entries field 691 (2228 B), with
// length_sq3f(&offset) 649/650. Body unchanged.
// Anchor record bound once 439, candidate position before ordinal test 593, both 439,
// or both with live entry-field indexing 554. Opposite scan unequal or preincrement
// latch 1236/418. Complete distance before the projection gate 668, or through the
// live candidate position with bound anchor 665. NOT kept: the last form reaches
// frame 0x2c but grows to 2218 bytes and regresses. The second induction and its
// offset.i spill remain unresolved at the opening extent.
// M3 lane 5 r226 (h2m fast screen with 0x22750, 0x22c30, 0x24550, all MATCH each time; control 418; "pass" = scan 2's
// first unrolled pass compared instruction by instruction with retail's 29, registers included; control 7 of 28).
// Reading: in retail's pass the y and z products have the offset first, the x product the delta first, both sums end
// on x, x is stored to the offset's home just ahead of the `jb` and never read back, and delta.j keeps XMM6: the
// offset's x behaves as a member stored directly into an address-taken vector, its y and z as values stored through
// a pointer. Diagnostic (a pointer to the whole local that the body writes through, not kept): `offset.i = ...`
// written directly with j and k through `vector3f *out = &offset`, dot3f(&delta, &offset) and the helper distance:
// 417 (2112 B, frame 0x28), pass 18 of 29: the whole dot block is retail's, registers included (offset XMM2/XMM3/
// XMM1, delta XMM5-7, temporaries XMM4/XMM0, the x store ahead of the `jb`); the 11 left are the distance, which sums
// (k + i) + j as 0x24550 does where retail sums (k + j) + i, and it still walks one pointer. The same with x stored
// last 559 (2122 B). With length_sq3f(&offset) both lose the home again (649, 2039 B, frame 0x1c), though both sums
// then run k, j, i with retail's operand sides: the store survives only while nothing after the `jb` reads the
// offset. With the delta's i direct as well 418 (the helper form's code: the store is gone). Forms that do not give
// the mix: all three members through the pointer local 418 (same code as the helper); the difference helper as a
// local copy that is plain, forceinline, takes a reference, returns its pointer (statement or chained into dot3f)
// 418 each, stores j, k, i 422, returns the vector by value 654 (2306 B, frame 0x30); `(&offset)->i` spellings 433
// and a `real n[3]` local indexed 0..2 433 (both the same code as direct members, pass 3 of 29); direct members in
// the orders ijk/ikj/jik/jki/kij/kji 433/427/435/435/469/469 (pass 3/3/3/2/3/0: all three products delta first).
// Reads do not matter: the dot and the length written out with `offset.i` direct and j, k through the pointer, on
// direct, mixed or helper stores, 649/649/646 (418 with the helper distance). On the entries-field scan (549, 2122 B,
// two pointers, pass 8 of 28): the mixed stores with the helper distance 760 (2320 B, frame 0x2c: each direct x
// store makes the entries field and the samples be read again), with length_sq3f(&offset) 572 (2109 B); direct
// members 859 (2366 B) / 572; three named differences then the members 859 / 572. Lead: retail's scan 2 needs a
// direct store of the offset's first member that does not make the entries field be read again, with j and k as
// plain values; no source form here gives both.
// Exclude nearest by sample or position address, winner bound before/after anchor
// delta, captured/indexed candidate forms 615/615/639/615 for either address.
// All shorten the body and reserve 0x14. The second induction address and offset.i
// spill remain unresolved.
// Candidate offset squared directly, accumulated, or as three named squares
// inside or before the projection test: 646 each with either square-sum order.
// NOT kept: the second scan shortens to 2039 bytes and still omits the offset
// spill and second induction address.
// Absolute four-record chunks for nearest/opposite/both 626/577/669, relative chunks 635/669/761.
// Advance the next ordinal before the nearest/opposite reduction 947/1190. NOT kept: the closest
// chunk frame is 0x28 at 2224 bytes, and advancing the ordinal suppresses unrolling.
// M3 lane 12 r170 (h2m fast with 0x24550 in the image; control 418): `vector3f offset` declared beside `delta` outside
// scan 2 with the distance as length_sq3f(&offset) 646 (2039 B), with the distance helper kept 418 (same code); scan 2
// inside a redundant `if (0 < count)` 585 (2100 B); on the entries-read scan 2 (549 re-measured) that guard 557; scan 2's
// skip test through a const reference to `nearest` 549 there and 418 here (same code each). Body unchanged.
// M3 lane 2 r133 (h2m fast with 0x24550, 0x22750, 0x22c30, all MATCH; control 418): the distance from a second
// difference vector (`vector3d_from_points3d(&samples[i].position, position, &difference)` then length_sq3f) 416
// (2094 B: the distance now sums (k + j) + i as retail, but the dot keeps delta.j/k spilled and its i product
// offset-first, and the offset.i store and second pointer are still missing); that with dot3f(&offset, &delta)
// 416 (same code); that with `first` declared ahead of the delta and the delta formed from it 435 (2088 B); the
// dot test as `if (dot3f(...) > 0.0f) continue;` 432 (2099 B); the outer tests as early returns (count <= 0
// fallback, then the flag copies, then the main path unnested) 606 (2082 B). Body unchanged.
// M3 lane 16 r174 (h2m fast with 0x24550, 0x22750, 0x22c30, all MATCH; [n] = aligned rows, control 418 [273]): scan 2's
// candidate read from the entries field (both reads) 549 [219] (2122 B: retail's two induction pointers and the pass
// counter at +0x18, frame 0x20, but `nearest` in memory and delta.j/k spilled); on it `first` formed ahead of the delta
// and the delta built from it 554 [216] (2112 B), the projection compare written `0.0f >= dot` 549 [219], the skip as
// `nearest != i` 548 [216]; on it the delta written out in all six component orders (diagnostic) 549 to 581 [219 to
// 233], none gives retail's delta.i/j in XMM5/XMM6 with only delta.k spilled. Body unchanged.
// M3 lane 12 r173 (h2m fast with 0x24550; control 418): the vector difference and dot as plain functions in another
// of this machine's files, so only link-time code generation inlines them (diagnostic, helpers removed) 418 (same code:
// the homes retail keeps do not come from link-time inlining); the offset read through a `vector3f const &` in the dot
// 418; the delta the same way 418; one `long i` shared by both scans 418; that with the delta declared beside it 418
// (all the same code). Retail's delta home is the fallback direction's slot (frame offset 0x20 in both paths). Body unchanged.
// Both strict reductions through one updater. Reference/pointer state outputs 419/419,
// accepted-result outputs 418/418, returned ordinal 608/608, returned cutoff 545/545.
// The 0x2c frame and separate candidate spill still differ.
// The second scan still needs its first-coordinate offset spill and second induction address. Horizontal
// pair written before or after the depth component 563/460, horizontal pair with aggregate or setter
// 433/437, depth pair before or after the first component 540/540, and depth pair with aggregate or setter
// 601/557. NOT kept: the 433 form reaches 2122 bytes and frame 0x24 but raises the score and still lacks
// eight frame bytes.
// M3 lane 8 r223 (h2m fast with 0x22750, 0x22c30, 0x24550, all MATCH; control 418): the entries field read at each
// use (549 re-measured, 2122 B: in scan 2 `nearest` sits at frame 0 and is reloaded into EBX for each skip test with EDI
// as the pass temporary, where retail keeps `nearest` in EDI with its home at frame 4 and `opposite` at frame 0); that
// with `opposite` renamed to sort ahead of `nearest` 549 (same code: names do not move these slots); that with the delta
// written out k, i, j (retail's load order) 624 (2182 B); the compare sides swapped (`0.0f >= dot`, `other_distance >
// distance`, both scans' `closest > distance`) 418/418/418 here and 549 on the entries-at-each-use form (same code).
// M3 lane 12 r176 (h2m fast with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, aligned 273): the fraction as one
// conditional expression 418; `first` declared ahead of `second` 439 (2088 B); the opposite scan's update as `other_distance >
// distance` 418; one scan index declared once for both scans 418 (same code each); `nearest` declared after the closest
// distance 416 (a declaration move under the bar, not kept). Retail's scan 2 runs four passes with a second index (i + 2)
// in a stack cell and two record pointers, and sums both the projection and the distance from the offset registers.
// Body unchanged.
// M3 lane 6 r231 (h2m fast with 0x24550, 0x22750 and 0x22c30, all MATCH; control 418, aligned 273): scan 2 reading the
// entries field at both uses 549 (2122 B, aligned 219); that with the distance as length_sq3f of a second difference vector
// 544 (2122 B, aligned 194, masked 103: retail's (k + j) + i sum and both induction pointers, frame 0x20 against 0x2c,
// `nearest` in memory); with length_sq3f(&offset) instead 628 (2057 B); the 544 form with `dot3f(&offset, &delta)` 544 and
// with the offset declared ahead of scan 2 544 (same code each). Body unchanged.
// M3 lane 7 r218 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418): scan 2's distance through a
// file-local inline helper that forms the difference vector and takes its length_sq3f (the form several other files use)
// 417 (2094 B; its distance then sums (k + j) + i as retail; a one-caller helper, one point, not kept); that with dot3f's
// arguments swapped 417 (same code); that with scan 2 reading `source->entries[i]` 545 (2122 B, two induction pointers,
// frame 0x20). Diagnostics, not keepable (a pointer to the whole offset written through): lane 5 r226's mixed store (x
// direct, y and z through the pointer) with that helper distance 417 (2112 B, frame 0x28: delta loads k, i, j and the
// distance's (k + j) + i are retail's, x stored before the `jb`; the projection sums (j + k) + i where retail sums
// (k + j) + i, one pointer, no pass counter); with the entries-field scan 761 (2320 B, frame 0x2c, every x store makes the
// entries field be read again). Body unchanged.
// M3 lane 6 r235 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, aligned 273, masked 262): scan 2's
// distance as distance_sq3f(position, sample) 541 (2122 B, frame 0x18, `nearest` then lives in memory); scan 1's the same
// way 448 (2094 B); both 553 (2122 B); scan 2's distance as length_sq3f(&offset) re-measured 646 (2039 B); scan 2's
// distance from `source->entries[i]` with the offset from the samples local 645 (2199 B, masked 191: two induction
// pointers as retail); the offset from `source->entries[i]` with the distance from the local 644 (2193 B). Body unchanged.
// M3 lane 3 r303 (h2m fast with 0x24550, 0x22750 and 0x22c30 in the image, all MATCH unless noted; control 418, aligned 273;
// a run that lists only this address leaves 0x24550 out of line and reads 1676 to 1794 B, so those are not counted): the
// shared 0x24550's sum written as one expression in four term orders (i, j, k; j, i, k; k, i, j; through length_sq3f) 461
// each (aligned 227: scan 2 then sums (k + j) + i as retail, scan 1 too where retail has (k + i) + j; 0x24550 itself 9 and
// matched 0x19ec40 11, so not kept: retail's scan 2 does not go through 0x24550); scan 2's distance through a plain
// squared-length function defined in another file, so only the link step inlines it, on the offset 646 (2039 B), with the
// entries field read per use 628 (2057 B) (the header helper's counts: no vector home either way). On the listed
// entries-per-use form with a second difference vector (544 re-measured at 2122 B, aligned 198; its scan 1 keeps
// `nearest` in memory with the loop limit in EDI): the skip as `nearest != i` 543 (aligned 195); `first` formed ahead of
// the delta and the delta built from it 549 (2112 B, aligned 191); no `samples` local 544 and the opposite pair declared
// ahead of the delta 544 (same code each); the delta read from `source->entries[nearest]` 619 (2180 B). Reading of retail's
// scan-2 latch: the pass counter and the count are reloaded into EDI and EBX for the step and `nearest` is then reloaded
// into EDI from its home ahead of the back jump, so `nearest` keeps EDI through both scans; on the 544 form our build
// loads it at the loop top into EBX instead and never gives it a register in scan 1. Body unchanged.
// M3 lane 16 r184 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, aligned 273). The caller passes
// the structure's sample block (count at +0, address at +4), so the entries field read at each use is the block's
// element read; that form (549 re-measured, 2122 B, aligned 223, masked 122) has retail's scan-2 loop skeleton. Reading
// of the register allocator's ranking on that form: the whole-range `nearest` candidate scores below zero once the
// scan-1 index has its register (its five scan-1 updates then count nothing, and it is charged for every block it only
// passes through), so it is dropped; the part of `opposite` that spans the remainder loop and the tail (29) then takes
// EDI ahead of the pass temporaries (26) and of the four scan-2 compares of `nearest` (18, EBX). In the kept body the
// same candidate scores 24 with its scan-1 updates counted and takes EDI. A forced ranking of `nearest` ahead of them
// (diagnostic, not source) brings that form to 346. The offset's x store: with the offset's members stored directly the
// 12-byte home and retail's frame order appear (opposite, nearest, count, samples, offset, delta; the squared limit in
// the source argument's cell), but any member store that stays in memory makes the entries field be read again, with or
// without the offset's address taken. Scan 2 on a const reference to the samples local: with member stores 433 (same
// code as the local), with the difference helper 418 (same code), with length_sq3f(&offset) 649. Scan 2 on the entries
// field at each use (diagnostics, helper bodies written out): member stores with the dot written out and the helper
// distance 859 (2366 B, frame 0x30), the same with a `real[3]` local 859, with dot3f on a cast of that array 859; with
// the length written out from the members as well 572 (2109 B) for the vector and for the array. Body unchanged.
// M3 lane 6 r240 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH each time; control 418; [n] = aligned rows by this
// round's count, control [208], the entries-per-use scan 2 (549) [193]). Reading: retail's dot block (the y and z products
// offset-first, the x product delta-first), the offset's x store ahead of the `jb`, frame 0x2c, both scan-2 pointers and the
// pass counter all follow from one ordering of the forwarded member values: the offset's first member has to be created ahead
// of the delta's first member, and the delta's j and k ahead of the offset's j and k. A helper store at offset 0 of a local is
// resolved one pass ahead of the stores at +4 and +8, so with both vectors through vector3d_from_points3d the order is
// delta.i, offset.i, delta.j, delta.k, offset.j, offset.k (all three products offset-first); members stored directly in this
// function are numbered by first reference and rank below every forwarded value (all three products delta-first).
// Diagnostic (a dead store, not keepable): `offset.i = 0.0f` ahead of the delta on the 549 form 564 (2130 B, frame 0x2c,
// [101]: scan 2 is retail's row for row but for `nearest` in memory, the opposite and nearest homes exchanged and the distance
// summing (k + i) + j); the same idea with both vectors by member stores on the samples local 417 (2112 B, frame 0x28).
// Lead (a new one-caller helper, so match-only; patch build/r240/lead-22cf0-401.patch): the delta through a file-local
// forceinline wrapper taking (sample, position, out) that calls vector3d_from_points3d, which delays the delta's first
// member by that one pass, with `first` formed ahead of the delta and passed to it, no samples local and scan 2 on
// `source->entries[i]`: 401 (2124 B, frame 0x2c, [102]). Around it: the wrapper without `first` ahead 564 (2130 B, [101], the
// dead-store code); the wrapper for both vectors 554 and no wrapper with `first` ahead 554 (2112 B, frame 0x20, same code).
// On the lead: `second` as NULL then `if (opposite != NONE)` 401 (same code); opposite declared with nearest 502; nearest
// after the closest distance 402; one index for both scans 401 (same code); the distance as length_sq3f of a second
// difference 550 (2112 B, frame 0x20, the home is gone). On the 564 form: length_sq3f(&offset) 628 (2057 B); a second
// difference through the wrapper or the helper 545/545 (frame 0x20); opposite declared with nearest 511; `second` as NULL
// then if 547 (2125 B). Still differing on the lead: the count test shares a zero register with the scan-1 start
// (`xor eax, eax; cmp ebx, eax`), `nearest` has no register in either scan (retail EDI with its home at +0x14; ours home
// +0x10 and EBX loaded per pass), the unroll limit takes EDI for EBP, and the distance sums (k + i) + j; 70 forced single
// register picks leave it at 395 or more.
// Also measured: both vectors by member stores with the offset declared first 418 (same code as the helpers); the offset by
// member stores declared at function scope 433 (as in the loop); the delta alone by member stores 418 (same code); on the 549
// form one vector for the fallback and the offset 593 (2146 B), scan 1 through that shared offset with length_sq3f in both
// scans 635 (2057 B), the offset declared at function scope 549 (same code), a dead `offset = delta` 549 (same code), the
// delta formed in the offset and copied 584 (2139 B); the projection as one expression of the point differences 788 (2311 B)
// on the entries field and 530 (2032 B) on the samples local; the candidate test in a forceinline helper with its own offset
// (members assigned, length_sq3f) 628, the projection alone in one 575 (2135 B); the delta formed inside scan 2 after the
// offset 571 (2198 B, not hoisted) on either base; offset and delta as one two-element array, offset first, 593 (2146 B) on
// the entries field and 433 on the samples local; the delta at +4 of a local aggregate 549 (diagnostic). Body unchanged.
// The 0x2c frame, second induction address and first-component spill are still missing. Reusing the candidate
// with the ordered dot product, nested/skip: shared difference 646/646, live entries 623/623,
// scan-scope offset 646/646, aggregate difference 649/649. The original second scan is restored.
// M3 lane GB r1 (fast with 0x22750, 0x22c30 and 0x24550, all MATCH each run; control 418, 2094/2122 B, frame 0x1c).
// Tried 15 forms: 3-pass component loops for delta on samples 766 (2286 B, 0x24), on source->entries with first ahead
// 807 (2317 B, 0x2c), with threaded second tail 807, with samples kept 789 (0x28), with reversed distance_sq3f 879;
// 3-pass component loop for offset on samples 1184 (1467 B, suppresses 4x unroll), on entries 1239, both 1126, delta
// loop + dvec loop on entries/samples 1148/1112; delta via existing vector3f_assign on samples 418 (2094 B, al 266/255),
// on entries with first ahead 554 (2112 B, 0x20, al 162/115), aggregate init on entries 554 (same code), assign + second
// vector3d_from_points3d + length_sq3f on entries 558 (al 196/116) and on samples 416 (2094 B, al 249/247; 2 pts, NOT
// kept). Body unchanged.
// The second scan still lacks its separate candidate-X store and alternating induction addresses.
// Shared offset with the two squared-length helpers 646/646; separate offset in opening sum order 418/418
// with either dot operand order; separate offset in k/j/i sum order 416/416, NOT kept: changed grouping and
// two-point gain. Squared-length helper for nearest alone or both scans 418/418.
// The 0x1c frame still lacks the candidate-X home and second induction address. Exact-count bounds
// suppress the unrolling of the affected scans. Branch and candidate-position forms shorten the body and
// raise the score. first exact count 924; second exact count 1236; both exact counts 1609; three-way
// sample branch 606; four-way sample branch 606; shared initial distance limit 418; winner-first
// comparisons 418; shared candidate position 593.
// M3 lane 2 r149 (h2m fast with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, aligned 197, registers and frame
// masked 134). Retail reads: the source parameter's stack cell is reused for the opposite distance after the samples
// pointer is loaded, `first` (the nearest sample's address) is formed ahead of scan 2 and held in EBP for the fraction
// call, the count has a home re-read at each unrolled step, and offset.i is stored to its home each pass and never read.
// Forms: the opposite distance declared ahead of the samples local and the delta 419 (masked 133); the delta declared at
// the top of the sample branch 418 (same code); the samples local declared ahead of scan 1 and used there too 623 (2071 B);
// scan 2's offset built through the existing vector3f_assign 418, the delta through it 418 (same code each). A forced-
// decision search (14 links) gives at best 409 (one pick), the frame staying 16 bytes short.
// M3 lane GA r7 (fast with 0x22750, 0x22c30, 0x24550, all MATCH; control 418 at 2094 B, fr 0x1c, al 137, masked 197; 22
// real trials). New structural findings: (1) nested `if (opposite != NONE) { second = &samples[opposite]; if (second)
// fraction = ...; }` matches retail's exact double-`je` tail block (eliminating `xor ebx, ebx; test ebx, ebx`): 440 (2088 B,
// al 137, masked 181), with `closest_distance` before `nearest` 438 (al 136, masked 179). (2) Existing `scaled_difference3f`
// (vector_products.h) for `delta` naturally delays delta.i without a one-caller wrapper, recovering retail's `delta` k/i/j
// loads, single delta.k spill, `other_distance` in the source arg slot, and `offset.i` store before `jb`: on `samples` 443
// (2111 B, fr 0x24, nearest stays in EDI), with `first` ahead + nested second 438 (2112 B, fr 0x28, masked 178, nearest in
// EDI), + second diff + length_sq3f 440 (2112 B, fr 0x28, masked 179: also retail's (k+j)+i sum with nearest in EDI), +
// `closest_distance` before `nearest` 442 (fr 0x24); on `source->entries[i]` + `first` ahead 582 (2140 B, +0x9, exact fr
// 0x2c with both scan-2 pointers and spilled pass counter, but nearest drops off EDI), with ternary second 582, with
// `samples` outside scan 2 582, with second diff + dot3f(&d,&d) 584 (fr 0x2c), mixed entries/samples 702/693. Also tried:
// `dot3f(&offset, &offset)` on samples 646, on entries 635, reversed dot + self-dot + nested second 655; `first` after
// `samples` 439, + delta k/i/j 463, + offset j/k/i 436 (2128 B, fr 0x28, masked 184); `opposite` before `samples` 596;
// `fraction` ternary 439; `sample` ptr in scan 2 439; `vector3f_add_scaled` for delta 418 (same code). Body unchanged.
// Opposite result using the count as sentinel 420/438, the nearest ordinal as
// sentinel 418/443, a one-based ordinal 281/407, or the distance improvement
// 427/426 (late/early anchor). NOT kept: the one-based form changes the retail
// NONE test and ordinal, and all forms retain frame 0x1c without the X spill.
// The second scan still needs the 0x2c frame and the candidate X store. Short-circuit projection and retained
// displacement norm 646, with the squared-length helper 646 or a second dot 646; cutoff on rejection 590;
// conditional winner and cutoff updates 646; named squares 646, named projection products 646; nearest skip
// and named projection 646. NOT kept: the reused displacement shortens the loop and drops the needed home.
// The second scan still lacks its candidate-X store and second induction address. Shared nearest and fallback
// direction with component stores, setter, entry default or initialized value 418/419/593/389. Earlier anchor
// with component stores or setter 439/439, also with a scoped opposite search 439/439. NOT kept: the 389
// form reaches retail length and frame 0x28, but adds a second fallback vector and copy absent in retail.
// The second scan still lacks the 0x2c frame and its distinct offset X spill.
// Anchor X before two- coordinate subtraction with the cached sample array 433, anchor X before two-
// coordinate subtraction with live entries in the opposite scan 555, anchor X after two-coordinate
// subtraction with the cached sample array 433, anchor X after two-coordinate subtraction with live
// entries in the opposite scan 555, complete anchor setter from X and pair with the cached sample array
// 579, complete anchor setter from X and pair with live entries in the opposite scan 578, complete
// anchor initializer from X and pair with the cached sample array 433, complete anchor initializer from
// X and pair with live entries in the opposite scan 555.
// NOT kept: The cached-entry forms retain 0x1c. Live entries reach 0x20 and one family reaches 2122
// bytes, with higher scores.
// M3 lane GA r11 (fast with 0x22750, 0x22c30, 0x24550, all MATCH; control 418 at 2094/2122 B, fr 0x1c; 14 trials):
// struct-copying delta (`delta_raw` -> `delta`) on samples 439 (2122 B, fr 0x24, mk 152; recovers retail's `offset.i`
// dead store before `jb` without a one-caller helper, though all 3 delta components spill), with first ahead + nested
// second + closest first 443 (fr 0x24, mk 143), on entries + first ahead (copy/assign) 572/572 (fr 0x28), member copy
// on samples/entries 439/554 (folds); `point3f first_pos = first->position` copy on samples/entries 417 (fr 0x28)/572
// (fr 0x2c, +0x9); `*position` copy for delta on samples/entries 418 (fr 0x28)/575 (fr 0x2c, +0x9); existing
// `vector3f_negate_ab` on samples/entries 400 (2122 B, mk 119, non-retail `0.0f -` ops)/569; existing
// `particle_direction_squared_2b` on offset 646, on dvec + delta_raw copy 442 (fr 0x24). Body restored at 418.
// M3 lane GA r13 (40 compiled trials across 3 batches, fast with 0x22750, 0x22c30, 0x24550, all MATCH; control 418 at
// 2094/2122 B, fr 0x1c, al=256, mk=255; body unchanged): short-circuit `if (!second || (fraction = ...) <= 0.0f)` 426 on
// base, 425 first ahead, 545 on entries (fr 0x20, 2p); `scaled_difference3f` for offset 1231/1203 (suppresses unroll), for
// delta on entries 582 (fr 0x2c); `s1_samples` in scan 1 + entries in scan 2 602 (fr 0x24, edi=1 & 2p=1, changes ABI to
// ret 0x14); `vector3f_scale(1.0f)` after delta 545; `basis_dot_xzy` 449. New lead (zero new helpers, NOT kept unmatched
// because `(vector3f const *)` casts with `-1.0f` only steer): existing `vector3f_add_scaled(position, &first->position,
// -1.0f, &delta)` delays `delta.i` by one pass (folding `-1.0f` to `subss`) and on `source->entries[i]` + `first` ahead
// matches retail's exact `0x2c` frame, `delta` k/i/j loads (`xmm7/5/6`, only `delta.k` spilled at +0x38), scan-2 dot
// operand sides, dead `offset.i` store at +0x24 before `jb`, dual induction pointers, and spilled pass counter: 401
// (2124/2122 B, +0x9, al=169, mk=75; nested/one-idx/frac-before-second/count1-else 401 each; short-circuit 530; closest
// first 402; first after 549; `count >= 1` 345 at mk=65; `length_sq3f(&offset)` 635), with second diff + `length_sq3f` 402
// (al=139, mk=60: entire scan 2 and tail match retail except `nearest` staying off EDI; `nearest != i` / `if (opposite !=
// NONE)` / while / `count1` else / `samples` for first+second / `if (count > 0)` / dot swap 402 each; late assign 403
// mk=58; mixed offset/diff 644/661); on `samples` + `first` ahead 406 (2108 B, fr 0x28, mk=65, edi=1, ox=1; nested 429;
// with second diff 399, mk=50; first after 418); `opp` before scan 1 502 (2122 B, fr 0x2c, edi=0 in unrolled scan 1).
// M3 lane 7 r230 (h2m fast with 0x22750, 0x22c30, 0x24550, all MATCH, and the caller 0x23690 at 354; control 418):
// scan 2 skipping the nearest sample with `continue` 418; scan 1's distance declared once ahead of the loop 418; the
// offset declared once with delta ahead of scan 2 418; both 418 (same code each); scan 1's distance as
// distance_sq3f(position, sample) 448. A forced-ranking search (diagnostic, 12 decisions) moved the aligned distance only
// 448 -> 433, so no single allocator decision gives retail's 0x2c frame. Body unchanged.
// M3 lane 16 r193 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, 2094/2122 B, frame 0x1c, aligned
// 273, masked 262): scan 2's dot as dot3f(&offset, &delta) 418 (same code); delta from source->entries[nearest] 418 (same
// code); scan 2's distance as distance_sq3f(position, sample) 541 (2122 B but frame 0x18); a per-sample pointer local
// in scan 2 for the offset and the distance 593 (2076 B); scan 1's distance as distance_sq3f(position, sample) 448.
// M3 lane 3 r314 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, masked-aligned 262): reading
// `source->entries` at every use as scan 1 does (no `samples` local) 549 at retail's 2122 B (masked-aligned 122, scan 2
// gets retail's two induction pointers; frame 0x20 against retail's 0x2c, where offset and delta are two 12-byte homes
// with delta.k spilled and offset.i stored each pass, and `nearest` leaves EDI in scan 1); that with `first` formed ahead
// of scan 2 and the delta taken from it 554 (2112 B, masked 116); with `dot3f(&offset, &delta)` 549 and with `offset`
// declared beside `delta` 549 (both the same code); with the scan-2 distance as `length_sq3f(&offset)` 628 (2057 B). A
// forced-ranking search on the first form (30 single decisions) moved neither the frame nor the count. Body unchanged.
// M3 lane 4 r269 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418). Retail forms scan 2's x address
// from one induction pointer and the y/z addresses from the other, as scan 1 does; the planar idiom tried for that split:
// the offset's (x, y) through vector2d_from_points2d on the planar views with k written 563 (2095 B); x written with
// (j, k) through vector2d_from_points2d on the (y, z) pairs 540 (2125 B, frame 0x18), that with length_sq3f(&offset) 646
// (2039 B); on the entries-per-use scan 2 (re-measured 549): the planar (x, y) 458 (2122 B, frame 0x20, `nearest` loses
// its scan-1 register), x written with the (y, z) pair 856 (2367 B, frame 0x30). Body unchanged.
// M3 lane GB r35 (24 valid fast trials with 0x22750, 0x22c30, 0x24550, all MATCH; control 418, 2094/2122 B, +0x2, fr 0x1c,
// al 256, mk 255; body unchanged): non-const samples 418; first before samples 439; copy_light_sample plain inline 826
// (1869 B); direction lerp via vector3d_from_points3d 418; scan-2 `(k*k + j*j) + i*i` on offset on samples 646 (2039 B),
// on entries + first ahead 635 (2051 B, fr 0x20, mk 99); entries + first ahead + brace-init delta 554 (2112 B, fr 0x20,
// mk 115); count via s_light_sample_source pointer 418; reversed distance compares on samples 418, on entries + first ahead
// 554; nested `if (opposite != NONE)` on samples 440, on entries + first ahead 554, on entries + late first 554 (mk 114);
// scan-1 while on entries + first ahead 554; scan-1 entry pointer 418; const entries pointer in s_light_sample_source 418;
// samples for delta/first/second with source->entries in scan 2 549 (2122 B, fr 0x20, mk 121: entries in scan 2 still
// drops nearest off EDI); offset via vector3f_assign or real_point3d_set on entries + first ahead 781 each (2307 B, fr
// 0x30); copy_light_sample long order 418, const sample ref 418; `fraction > 0` / `< 1` nesting 416 (2111 B, al 418, -2
// under bar); fallback via vector3f_assign 419; local bsp pointer for count 418.
// M3 lane 12 r200 (H2M_FAST with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418). Allocator reading: scan 2's
// three dot products are live together here (the i product formed before the first add), so only delta.i and
// delta.k get XMM registers and delta.j is read from memory; retail adds the j and k products before it forms the i
// product, keeps all three delta members in XMM5-7, and that pressure spills offset.i and the pass counter into its
// 0x2c frame. Forms: one best-distance variable for both scans 418 (same code); scan 1 as a do-while 971 (1724 B,
// not unrolled); the count == 1 copy as an if/else around the scans 418 (same code); scan 2 under a redundant
// `if (0 < count)` 585 (2100 B); `first` formed ahead of scan 2 on the samples local with the delta from it 439
// (2088 B). Body unchanged.
// M3 lane 11 r181 (fast screen with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418; body unchanged): scan 2's
// offset through vector3f_add_scaled(position, sample, -1.0f) 418, with the delta the same way 418 (same code each);
// the first with scan 2's distance through particle_direction_squared_2b(&offset) (retail's k, j, i sum order) 646
// (2039 B). Lane GA r13's 402 form rebuilt (402 at 2124 B, frame 0x2c); on it scan 1's distance as
// distance_sq3f(position, sample) 408. Ranking read on the 402 form: the first-sample pointer ranks 288 for EBP and a
// zero constant takes EAX for the count test, so scan 1's nearest index never gets retail's EDI.
// M3 lane 16 r204 (fast with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418; body unchanged): scan 2's dot
// written on the members in retail's sum order, `delta.k * offset.k + delta.j * offset.j + delta.i * offset.i` 593
// (2076 B), with the j product first 595 (2076 B), with the offset's members on the left 583 (2144 B), as
// `delta.i * offset.i + (delta.j * offset.j + delta.k * offset.k)` 418 (same code); the k, j, i dot with scan 2's
// distance from the offset's members (j, k, i squares) 646 (2039 B).
// M3 lane 11 r186 (fast screen with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, aligned 273). Scan 2's offset as a
// brace-initialised `vector3f offset = { position->x - samples[i].position.x, ... }` (the helper's body written out, so
// match-only) 433 at retail's 2122 B (aligned 259): the offset then has a home and its x is stored before each `jb` as
// retail's dead store, delta.k is spilled, frame 0x28 against retail's 0x2c (the pass counter stays in ESI where retail
// spills it to +0x18, one induction pointer for retail's two); with a `point3f const *sample = &samples[i].position;` for
// the offset and the distance 433 (aligned 254; a forced-ranking search's best single pick 299); with the delta written
// the same way too 418 (the homes go again); with the distance as length_sq3f(&offset) 649 (2039 B); with scan 2 reading
// source->entries[i] 859 (2366 B). Also: the offset filled by a component loop 1184 (1467 B, scan 2 no longer unrolled);
// `samples` taken before scan 1 and used by both scans 623 (2071 B). Body unchanged.
// A shared bounded search with an optional axis scored 1911. Specializing by pass with an ordinal, a winning
// record or a range cursor scored 1900/1896/1914. With __forceinline, the optional-axis, specialized ordinal
// and range searches scored 1623/1900/1914. Returning eligibility with an independent distance or the retained
// offset norm scored 418/646. Returning the bound on rejection scored 570 and sharing its update scored 1609. A
// K/J planar dot for projection alone or with distance scored 593/646, and the I/J versions scored 418/646.
// Both ties kept the 0x1c frame.
// M3 lane GA r47 (14 untried fast trials across 2 batches with 0x22750, 0x22c30 and 0x24550 MATCH; control 418 at
// 2094/2122 B, frame 0x1c; body unchanged): by-value point3f_diff_val for delta + offset with k,j,i dot and squared magnitude on
// entries 892 (fr 0x28, 2404 B) / on samples 725 (fr 0x24, 2382 B) / with distance_sq3f on entries 832 (fr 0x34); for
// delta only on samples 439 (exact 2122 B, fr 0x24: reproduces offset.i store before jb via delta's return temporary,
// though delta copies through memory); for offset only on samples 649 (fr 0x24, 2318 B) / entries 814 (fr 0x28);
// pointer-returning point3f_diff_ptr nested in k,j,i dot and squared-magnitude helpers on entries 635 (fr 0x20, 2051 B) / in dot3f +
// distance_sq3f on samples 418; brace-init offset + k,j,i on samples 649 (fr 0x1c, 2039 B); brace-init delta and offset
// + k,j,i on entries 562 (fr 0x20, 2103 B); 0x22c30-style k,j,i dot + squared magnitude on samples 646 (2039 B), k,j,i dot +
// distance_sq3f on samples 418; k,i,j delta + dot3f + distance_sq3f on samples 596; early-return fallback on entries 886.
// M3 lane 16 r211 (reduced-image screen with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418). Allocator reading on lane GA r13's
// 401 form: scan 1's nearest index is never coloured (weighted cost <= 0: its unrolled assignments add nothing, the
// loop's blocks subtract), and scan 2's nearest is a separate web (EBX), so retail's EDI for both scans needs the two
// webs joined. Forms: that 401 form re-measured 401 (2124 B, +0x9, masked 75); with `count >= 1` 345 (2126 B, masked
// 65, but the test becomes `cmp ebx, 1; jl` where retail has `test; jle`: not retail's spelling); scan 2 and the tail on
// `source->entries` with `first` ahead and the plain vector3d_from_points3d delta, with `count >= 1`, 506 (2122 B,
// masked 116); `count >= 1` alone 424; the delta written through a pointer local as 0x22c30 writes its difference, on
// the entries form, 582 (2140 B), with `count >= 1` 535. Body unchanged.
// M3 lane 6 r269 (reduced-image screens with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418; body unchanged): the samples local
// as a const pointer 418 (same code); the delta and scan 2 in their own block with the opposite state declared ahead
// 419; scan 1 and its closest distance in their own block 418 (same code); a named scan-2 sample pointer for the offset
// and the distance 593 (2076 B); the first-sample pointer formed right after the samples local and used for the delta
// 439 (2088 B).
// M3 lane 2 r178 (reduced-image screens with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418; body unchanged). Reading: retail's
// scan 2 sums its dot as (k + j) + i and its distance as (k*k + j*j) + i*i, the sum order of the matched 0x22c30, while
// scan 1 keeps distance_sq3f's (k, i, j); written with those terms on the offset's members the products still sort i,
// j, k by symbol rank. Forms: the dot and distance on the offset's members in k, j, i order 646 (2039 B); the count
// read through a named sample-source pointer at bsp + 0x38 418; the dot as dot3f(&offset, &delta) with the delta from
// source->entries 418 (same code each); scan 1 under a redundant `if (0 < count)` 424 (2098 B); the scan-2 samples read
// through a const reference 418 (same code).
// M3 lane 2 r180 (reduced-image screens with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418; body unchanged).
// Allocator reading on lane GA r13's add-scaled form (401, frame 0x2c): the nearest index's first-pass priority is -15
// against main's -6 (the same references, but one more candidate in each scan-2 block, the second induction pointer,
// adds live-but-unreferenced weight); both fail that pass, and where main's next pass rebuilds one web over both scans
// (EDI), this form splits scan 1's assignments off and gives the scan-2 piece EBX. A forced-ranking search over all 46
// nearest priorities gives nothing below 400. Forms on the entries body (scan 2, delta, first and second on
// source->entries, first ahead, plain delta; 554): scan 2 skipping the nearest by a pointer compare 593 (2066 B);
// nearest declared at the top of the function 554; scan 1's update written index first 554; both scans' updates index
// first 554. On main: both updates index first 428; scan 1's alone 428.
// M3 lane GB r54 (13 fast trials with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x3ea30, all MATCH each run; control 418
// at 2094/2122 B, fr=0x1c, al=256, mk=255; body unchanged): cross-TU existing `subtract_points3f` on `samples` for delta
// 418, offset 418, both 418, chained into `dot3f` 418 (all same code as `vector3d_from_points3d`); with `first` ahead
// and nested `if (opposite != NONE)` 440 (2088 B, mk=253); on `source->entries` + `first` ahead for delta 554, both 554,
// chained into `dot3f` 554, with nested `second` 554 (all 2112 B, fr=0x20, mk=115), with `length_sq3f(&offset)` 635
// (2051 B, mk=97); on `vector3f_add_scaled(-1.0f)` delta lead with `subtract_points3f` offset + nested `second` 401
// (2124 B, fr=0x2c, mk=75); direction lerp through `vector3d_from_points3d` + `vector3f_add_scaled` 418 (al=274);
// direction lerp through `scaled_difference3f` + `vector3f_add` 407 (2106 B, NOT kept: adds 3 loop insns that worsen
// aligned/masked distance 256->277 / 255->270).
// M3 lane 7 r260 (fast screen with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418). Retail's 0x2c frame holds
// two 12-byte vectors, offset at +0x14 (only its x stored, each pass, never read) and delta at +0x20 (its k spilled at
// +0x28). Scan 2's offset written out (not through the inline difference helper) gives that dead x store and retail's
// length: by fields 433, through the array member 433, with only the position or only the sample side read through the
// array member 433 (2122 B each, frame 0x28, 259 aligned rows against 273); with the dot then written through the
// array member for either vector 433 (same code). Delta written out as well, by fields or through the array member,
// 418 (both vectors scalarised again, frame 0x1c); delta alone written out 418 (same code). The offset difference
// through a file-local inline helper that returns its output, passed straight to the dot (either argument order),
// 418; with scan 2's distance as length_sq3f of the offset 646 (2039 B). Unused initialised locals (1 to 8) at the top
// (diagnostic) 418 each; a dead difference into an unused vector at the top or ahead of scan 2 (diagnostic) 418 each, at
// the top with the written-out offset 433 (no numbering effect). Left with the written-out offset: delta's home, the pass counter in its cell and the second
// sample walker. Body unchanged.
// M3 lane GA r62 (29 valid untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550 and 0x146020, all
// MATCH; control 418 at 2094/2122 B, fr=0x1c, al=266, mk=255; body unchanged): on HEAD: second diff + `length_sq3f` in
// scan 2 416 (2094 B, al=249, mk=247, -2 under bar; on `source->entries` 544 at 2122 B, fr=0x20, mk=106); dropping
// `first` local (`&samples[nearest]` everywhere) 439 (2088 B, mk=208), on `source->entries` 640 (2036 B, fr=0x24; with
// nested second 641; keeps `nearest` in EDI in scan 1 alongside scan 2's dual induction pointers and spilled pass
// counter because `first` spills and frees EBP); early-return `count <= 0` + `g_5093f4` 606 (2082 B); shared `long i`
// 418 (same code; on `entries` 554); written-out `offset` fields + `first` ahead + nested second on `samples` 438
// (fr=0x28; + `scaled_difference3f` 438), on `entries` 851 (fr=0x30; + `scaled_difference3f` 832, fr=0x2c); `samples`
// after `delta` 438; no `samples` local + `first` ahead 554. On GA r13's `402` lead (2124 B, fr=0x2c, 580/580 insns,
// al=88, mk=60): `count >= 1` 346 (al=76, mk=50: removes hoisted zero compare only, `nearest` stays off EDI); dropping
// `first` 665 (2006 B, fr=0x24, `nearest` returns to EDI, loses offset.x spill); late `first` on `entries` or `samples`
// 549 (fr=0x20, loses offset.x spill); `g_5093f4` early return 578 (2122 B); `0 < count` 403 (mk=58); shared `long i`,
// `count == 1` else, `continue`, `dot3f(&diff, &diff)`, `nearest` first in scan 1, `(k+j)+i`/`j+k+i` diff 402 each.
// M3 lane 6 r280 (h2m fast with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, aligned 273): the blend tail (the
// three channel blends and the direction blend) as a same-file inline helper beside copy_light_sample 440 (2111 B,
// aligned 251: scan 1 swaps XMM4/XMM5, scan 2 keeps one pointer); the fallback vector declared at the function's top
// 593 (2082 B); the fallback `const` 418 (same code); the direction blend written base first 418 (same code); scan 2's
// distance computed ahead of the projection test 668 (2220 B). Body unchanged.
// M3 lane 16 r229 (fast screen with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418, aligned 205): scan 2's
// distance from the offset's members summed k, j, i (retail's order) 646 (2039 B: nearest is then spilled in scan 1);
// `samples` declared at the top of the selection block with scan 1 left on `source->entries` 678 (1996 B); the closest
// distance declared ahead of `nearest` 416; scan 2's offset declared ahead of the `i != nearest` test 418 (same code);
// the other distance declared ahead of `opposite` 419. Body unchanged.
// M3 lane 13 r193 (reduced-image screens with 0x22750, 0x22c30 and 0x24550, all MATCH unless named; control 418,
// aligned 168 rows). "wrapper" = a file-local forceinline (sample, position, out) calling vector3d_from_points3d (one
// caller, match-only); S = a samples local after scan 1, E = `source->entries[...]` at each use. A 72-cell grid {S, E}
// x {first ahead, late} x delta {helper, wrapper} x offset {helper, wrapper, fields} x distance {distance_sq3f,
// length_sq3f(&offset), a second difference vector + length_sq3f}: best 401 (E, first ahead, delta wrapper, offset
// helper, distance_sq3f: 2124 B, frame 0x2c, aligned 95), 406 with S (2108 B, frame 0x28); the length_sq3f(&offset)
// cells 531-649 (2021-2057 B, no vector homes). New cells: scan 2's distance from a second difference vector (wrapper)
// + length_sq3f S/late/helper 416 (2094 B), S/ahead 434-456, E/late/helper 544 (2122 B, aligned 104: retail's k, j, i
// products but no dead store of offset.i), E/ahead 549-586; the wrapper for both delta and offset S 418 / 439, E 549 /
// 554 (the vector homes appear only when the delta alone goes through the wrapper); S + delta wrapper with the offset
// through samples and the distance through source->entries 661 (2209 B), the reverse 644 (2198 B); a loop-local sample
// pointer with the delta wrapper 632 (2191 B), on samples 438; scan 2's distance through a file-local helper holding
// its own vector (vector3d_from_points3d + length_sq3f) with the delta wrapper E 402 (2124 B, aligned 85), S 402 (2108
// B, aligned 144), with the delta through the plain helper E 550 / S 435 (the helper taking two points: the same four
// counts); `dot3f(&offset, &offset)` for the distance E 635 / S 531 (the length_sq3f(&offset) code); opposite and its
// distance declared ahead of the delta (E, wrapper) 401 (aligned 94); S for delta/first/second with entries in scan 2
// 401 (same code as E), first late 564 (2130 B); distance-helper bodies on E + delta wrapper: `sum = k*k; sum += j*j;
// sum += i*i` 402 (aligned 85), one expression k, j, i 402 (aligned 120), `dot3f(&v, &v)` 402 (aligned 85), the sum i,
// j, k 402 (aligned 120), three scalars 401 (aligned 95); best structure: the helper's own vector written field by
// field and summed by length_sq3f (E, delta wrapper, offset plain helper, first ahead) 402 (2124 B, frame 0x2c, aligned
// 65; S the same code; first late 565, 2130 B, aligned 64). Diagnostic on another function: 0x24550 written through
// vector3d_from_points3d + length_sq3f (or dot3f) still matches, but this function is then 471 on main (scan 1 loads k
// first and is no longer retail's) and the best cell on that basis is 406 (2122 B, retail's length, aligned 105); not
// kept. Reading (allocator traces and a forced-ranking search over 171 single decisions on the 402 form, the search's
// best 401): on that form scan 2's XMM code is retail's except the k square (`mulss xmm0, xmm3` where retail squares
// the copy in place, after the j square) and the frame is retail's (offset +0x24, delta +0x30); what is left is integer
// colouring: retail keeps the scan-1 index in EDI through both scans and gives scan 2's index ESI outside the loop,
// while every two-cursor form ranks the scan-1 index below zero (first pass -15 against -6 on main, later -23 against
// +24), so scan 1's bound takes EDI, scan 2's index takes EDI afterwards, the scan-1 index lives in its frame cell
// (homes +0x10/+0x14 exchanged) and the zero for `nearest = 0` is shared from the function's top; more than one ranking
// has to move. The 402 form rests on two one-caller helpers and is held as a patch. Body unchanged.
// M3 lane 12 r228 (reduced-image screens with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418 at 2094 B; body
// unchanged). Lane GA r13's add-scaled lead rebuilt: 401 with distance_sq3f, 402 with a second difference vector
// (2124 B, frame 0x2c, 91 aligned rows of 580 against the control's 273). Allocator reading on the 402 form against
// main: on main the nearest index is one range over both scans ranked +24 and takes EDI last, after which the opposite
// index's outside-the-loop piece (46) takes ESI as in retail; on the 402 form the nearest index's whole range ranks
// -23 (references +82: the zero start 12, the block between the scans 22, the five skip tests 8 to 12 each, the
// unrolled assignments 0; live but unreferenced -105 over 22 blocks, each scan-2 block one candidate heavier for the
// second walker), so it is skipped, the opposite index's piece (37: the block between the scans 22, the selection 32)
// takes EDI, and the nearest index is cut to the unrolled skip tests (18) in EBX with scan 1 on its frame cell; the
// zero for that cell's start is then shared from the function's top (`xor eax, eax; cmp ebx, eax`, `push eax` in the
// fallback). Retail keeps the nearest index in EDI in both scans with a frame copy written after each scan-1 loop and
// read back at the scan-2 latch, where EDI is lent to the pass counter. Forms on the 402 lead: the second sample
// cleared and then set under the opposite test 402 (same code); the closest distance declared ahead of the nearest
// index 403; the opposite index and its distance declared ahead of the first-sample pointer and the delta 402; the
// delta formed from the indexed sample with the first-sample pointer named after it 549 (2112 B, the vector homes go);
// the opposite index declared with the nearest index ahead of scan 1 491 (2122 B, retail's length: the opposite index
// then starts in a frame cell and the nearest index still has no register in scan 1). None moves the nearest index's
// whole range above zero; it needs about +24, one more counted reference in the block between the scans.
// M3 lane GC r1 (24 fast trials across 2 batches with 0x22750, 0x22c30, 0x24550 and 0x146020 MATCH; control 418 at
// 2094/2122 B, fr=0x1c, al=205, mk=142; body unchanged). Clean `source->entries` + `first` ahead with `delta` also
// indexing `source->entries[nearest]` (via `vector3d_from_points3d`, member writes, or `vector3f_add_scaled(-1.0f)` on
// offset) 618 each (2180 B, fr=0x18; with inline second `vector3f diff` 676 at 2208 B, fr=0x1c; with `0x22c30`'s
// `vector3f *delta_ref = &delta;` 678 at fr=0x18 / 739 with inline `diff`); `delta_ref` on `samples` grows the frame to
// 0x28 with `nearest` in EDI (434, 2128 B) and on `entries` + distance helper reaches fr=0x2c (584, 2140 B). On the
// `401`/`402` (`fr=0x2c`, 580/580 insns, 2124 B) lead (re-measured 401 al=99/mk=44, 402 al=69/mk=34): existing
// `point_offset_along_vector` with `-1.0f` reproduces the exact 401 code; passing `&source->entries[nearest].position`
// to `function_022c30` reaches 402 (`al=65`, `mk=33`, `nearest` still off EDI because CSE merges it with `first`);
// indexing `source->entries[nearest]` in `copy_light_sample` (or both) 617 (fr=0x30); `samples` declared after scan 2
// 402 (same code); `i < nearest || i > nearest` 574 (fr=0x2c, still off EDI); `(i - nearest) != 0` lifts `nearest`
// into EDI alongside dual scan-2 walkers (497 at 2138 B, fr=0x28, 5 extra subs); inline `diff` on the 402 lead 801
// (fr=0x30), `delta` before `first` 776, `samples` after `delta` 773, `&source->entries[nearest]` inside `delta` 676
// (drops fr=0x2c to 0x1c). Body unchanged.
// M3 lane 12 r229 (reduced-image screens with 0x22750, 0x22c30 and 0x24550, all MATCH; control 418 at 2094 B, 273
// aligned rows of 580; body unchanged), all on main's body: the second scan's skip as `if (i == nearest) continue;` 418
// (same code); the dot product named `projection` before its test 418 (same code); the opposite index and its distance
// declared ahead of the delta 419 (275 aligned rows); the distance declared ahead of the opposite index 419; the delta
// declared ahead of the samples pointer 418 (same code). Reading of retail's second scan: the distance is the offset's
// own squared length (k + j + i), offset.i is stored to its frame home each pass and never read back, delta.i and
// delta.j stay in XMM5/XMM6 with only delta.k in the frame, and the opposite's best distance lives in the source
// argument's dead home; ours keeps delta.j and delta.k in the frame and has no offset home.
// M3 lane GC r5 (24 compiled fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and caller 0x23690
// all MATCH each run; control 418 at 2094/2122 B, +0x2, fr=0x1c, al=205, mk=142; body unchanged): `dword nearest = 0`
// alone (keeping `i`/`count` signed) 440 on clean `entries` (2128 B, 580/580 insns, fr=0x20, mk=75, edi=0) and 588 on
// the 402 lead (2148 B, fr=0x2c); `0x22c30`'s `vector3f *offset_ref = &offset;` idiom 418 on `samples` (folds), 764 on
// `entries` + `distance_sq3f` (2299 B, fr=0x2c), and 562 with `offset_ref` k,j,i squares (2103 B, fr=0x20); symmetric
// `vector3f_add_scaled(-1.0f)` or `point_offset_along_vector(-1.0f)` for both `delta` and `offset` on `entries` 554 each
// (2112 B, fr=0x20: cancels the 1-pass delay). On the `402` (`fr=0x2c`, 580/580 insns, 2124 B) lead: `opposite` and
// `other_distance` ahead of `first` 402 (al=64, mk=33); `count > 1` first 551; `nearest_pos` ptr 402 (al=69); shared
// `real distance` 402; `while` loops 402; nested `second` + `else` 402; `opposite = i` before `other_distance` 403
// (mk=38); `if (dot > 0) continue` 540 (2133 B); scan-2 distance helper spellings (`jj`/`kk` locals, `vp->k/j/i`, `j,k,i`
// expression, scalar `j,k,i`/`k,j,i`, `sum = k*k; += j*j; += i*i`) all 402 at al=64..65, mk=33 (`yzx` assign 402 al=90,
// `sum = j*j` first 402 al=84, `vector3d_from_points3d` inside helper 402 al=119), still `mulss xmm0, xmm3` before
// `mulss xmm3, xmm2` and `nearest` off EDI.
// M3 lane 14 r200 (H2M_FAST with 0x22750, 0x22c30, 0x24550 and 0x146020, all MATCH each run; control 418): the offset
// written out by fields re-measured 433 (2122 B, frame 0x28), with the distance as length_sq3f of the offset 649
// (2039 B), written k, j, i from the offset 649 (same code); on main the distance as length_sq3f of the offset 646
// (2039 B); the projection as dot3f(&offset, &delta) 418 (same code). Body unchanged.
// M3 lane GA r72 (21 compiled untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// caller 0x23690 MATCH unless noted; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged). Testing two
// `samples[nearest]` references between scans (`delta` and `first`, scan 2 on `source->entries[i]`): CSE merges the
// multiplies, so `nearest` stays off EDI (`fr=0x20`, `554` for `first` after/before `delta`, field writes,
// `vector3f_assign`, brace-init, or nested `second`; `549` with 2nd diff + `length_sq3f`; `590`/`586` with `k,i,j`
// delta or fields + 2nd diff; `611` with `source->entries[nearest]` in `delta`; `591` with `&samples[nearest]` in
// `copy_light_sample`). On `samples`: both `delta` and `offset` field-written with `first` ahead 439 (`fr=0x1c`,
// `edi=1`), 2nd diff + `basis_dot_xzy` 594 (`2076 B`, `edi=0`), `source->entries[nearest]` for `delta`/`first` with
// `samples` in scan 2 418 (same code). On the `401`/`402` (`fr=0x2c`) lead: passing `&samples[nearest].position` to
// `vector3f_add_scaled(-1.0f)` loses the 1-pass delay and drops `fr=0x2c` to `0x20` (`554`/`554`/`549`, with tail
// `samples[nearest]` `586`), proving `delta` must read `&first->position`; `scaled_difference3f` on `samples[nearest]`
// + 2nd diff 594 (`fr=0x2c`, `edi=0`); `point_offset_along_vector(-1.0f)` + `dot3f(&offset, &delta)` + `basis_dot_xzy`
// 402 (`fr=0x2c`, `580/580` insns, `edi=0`); early `s1 = source->entries` ahead of scan 1 restores `edi=1` (`577`,
// `fr=0x30`, `al=187`, `mk=104`) but shifts ABI (`0x23690` lost). Body unchanged.
// M3 lane GC r9 (16 compiled untried fast trials with 0x22750, 0x22c30, 0x24550, 0x146020 and caller 0x23690 all MATCH
// each run; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged). On the `402` (`fr=0x2c`, `580/580` insns,
// `al=64, mk=33`) lead: `point3f const *nearest_pos` ahead with late `first` (on `entries` / `samples`) 565 / 562
// (`fr=0x2c`, `al=67/98`, `nearest` still off EDI); direct `delta` `k,i,j` with `light_sample_dist_sq` 585 (`fr=0x20`);
// `__forceinline` sample getter, BSP count helper, shared `closest_distance` cutoff, `>` compares, `s_light_sample const
// &` in scan 2, and field-by-field `fallback` all tie `402` (`al=64, mk=33`, `edi=0`); 4-arm `if/else if` outer chain
// 586 (`2106 B`, `fr=0x2c`); `&source->entries[nearest]` in blend 620 (`fr=0x30`). Scan-2 distance `z *= z` (`y2` first),
// `sq(x)` helper (k-first or j-first), and `y,z,x` scalar `z *= z` all tie `402` (`al=64, mk=33`, still `mulss xmm0,
// xmm3` before `mulss xmm3, xmm2`); `z,y,x` scalar `z *= z` gives `y*y` left (`402`, `al=98, mk=52`, shifting `esi/ecx`
// by -4). Body unchanged.
// M3 lane 6 r293 (fast screen with 0x23690, 0x22750, 0x22c30, 0x24550 and 0x146020, all MATCH; control 418, 2094/2122
// B): scan 2's offset filled into a difference vector and then copied 654 (2306 B); that with the distance as the
// length of the difference vector 640 (2302 B); the position copied into a point3f local ahead of scan 2 for the
// offset and the distance 461 (2152 B); the distance as the offset's dot with itself 646 (2039 B); the offset
// brace-initialised from the three differences 433 (2122 B); the distance computed ahead of the projection test 668
// (2220 B). Body unchanged.
// M3 lane GB r74 (40 valid compiled untried fast trials across 3 batches with 0x23690, 0x22750, 0x22c30, 0x24550 and
// 0x146020 all MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c, al=276, mk=364, ms=265; body unchanged):
// on HEAD (`samples`), `vector3f_add_scaled(-1.0f)` for `delta` or `offset` alone 418/418 (same code); shared 2-caller
// `dot3f_kji` + `length_sq3f_kji` (shared with 0x22c30, which stays MATCH) 646 (2039 B, fr=0x1c), on `source->entries`
// 635 (2051 B, fr=0x20); dual `delta_ref` + `offset_ref` pointer writes with 2-caller `k,j,i` helpers 562 on `entries`
// (2103 B, fr=0x20) and 533 on `samples` (2021 B, fr=0x1c, `edi=1`); `vector3f *`-returning `vector3d_from_points3d`
// chained into `dot3f` on `entries` 554 (`distance_sq3f`, fr=0x20) and 635 (`length_sq3f(op)`, fr=0x20, `ms=77`: emits
// retail's exact `j*j` then in-place `k*k` (`mulss reg, reg`) then `i*i` scan-2 distance sequence). On the `402`
// (`fr=0x2c`, 580/580 insns, 2124 B, `al=94, mk=68, ms=63`) lead: `opposite`/`other_distance` ahead of `first` 402
// (`al=93, mk=67, ms=63`), ahead of scan 1 561 (2111 B, fr=0x2c, 575 insns); 2-caller `dot3f_kji`, `v.i/j/k` expr,
// `i != nearest && dot3f(..., ret)` combined `if`, `first = NULL` pre-scan-1, `second = NULL` pre-scan-2, and
// early-return tail all tie 402 (`al=94, mk=68, ms=63`); `v` field-write orders (`j,k,i` 402 `al=134`, `k,j,i` 402
// `al=148`, `k,i,j` 402 `al=138`, `i,k,j` 402 `al=128`, `j,i,k` 401 `al=124`), `vector3f_add_scaled`/`point_offset_along_vector`
// distance helpers 402 (`al=114, ms=73`), and `scaled_difference3f` delta 584 (2140 B, fr=0x2c) all leave `mulss xmm0,
// xmm3` before `j*j` and `nearest` off EDI; reading `offset` directly via `length_sq3f(&offset)` or field copy recovers
// retail's in-place `k*k` square after `j*j` (`ms=77`) but collapses `fr=0x2c` to `0x20` (635; same with symmetric
// `vector3f_add_scaled(-1.0f)` on `offset`), while by-value/copy-struct `offset` blows up to 751 (2284 B, fr=0x28);
// `opposite != NONE && opposite != nearest` 565 (2130 B, fr=0x2c, still `edi=0`); dual `source->entries[nearest]`
// between scans drops `fr=0x2c` to `0x18` (618, 2180 B). Body unchanged at 418.
// M3 lane 3 r358 (H2M_FAST with 0x24550, 0x22750, 0x22c30, 0x23690 and 0x146020, MATCH each run; control 418 at 2094 B).
// Reading from a colouring trace: in the second scan each pass's offset components and products colour ahead of the
// delta, so the delta's i and k take XMM6/XMM7 and its j is left uncoloured, where retail colours all three delta
// components and leaves the offset's i to its home (the store at +0x14 each pass). Forms: the count as a const local
// 418; the interpolation call reading the nearest sample's position directly 418; the second scan's index unsigned 431
// (2097 B); the fraction's zero declared ahead of the second scan 418; the fraction declared beside the opposite index
// 418. Body unchanged.
// M3 lane GC r15 (22 untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690 all
// MATCH throughout; control 418 at 2094/2122 B, fr=0x1c, al=205, mk=142; body unchanged): forward-declared same-TU
// `static` `vfp`/`dot`/`len` (void or `vector3f *`-returning, `i,j,k` or `k,j,i`), cross-TU `extern` LTCG `vfp`/`dot`/
// `len`, and `__forceinline` `k,j,i` helpers all scalar-replace completely (`531`, fr=0x1c, edi=1, `ms=5` on `samples`
// with early `first`; `439`, fr=0x1c, `mk=124` with `distance_sq3f`), showing cross-TU LTCG inlining of those helpers is
// not what creates retail's 0x2c vector homes; outer-scope `offset` 531 (`length_sq3f`) / 439 (`distance_sq3f`); by-value
// `vfp` 724 (2380 B, fr=0x24); early `samples` ahead of scan 1 709 (1992 B, fr=0x1c, edi=0). With `source->entries[i]`
// in scan 2 + `(k+j)+i` dot + `length_sq3f(&offset)`, zero-helper inline reaches `633` (2051 B, fr=0x20, `mk=60`, `ms=5`,
// `edi=0`; cross-TU `k,j,i` `635`, `mk=55`), reproducing retail's exact scan-2 dual walkers, `y,z,x` loads, `(k+j)+i` dot
// and in-place `k*k` square while still missing the 12-byte `offset` spill (`fr=0x20` vs `0x2c`) and `nearest` in EDI.
// M3 lane 3 r360 (H2M_FAST with 0x24550, 0x22750 and 0x22c30, all MATCH; control 418 at 2094 B): dead zero initialisers
// (every path assigns the vector through the difference call before reading it) on `delta` 418 (same code); on scan 2's
// `offset` 433 at retail's 2122 B (frame 0x28 against retail's 0x2c, the two delta/xmm4-xmm5 colours exchanged in
// scan 1); on both 418 (2094 B: the delta initialiser undoes the offset one); the zero `offset` declared once ahead of
// scan 2 433 (2122 B, same code as in the loop); the in-loop dead offset with `samples` read ahead of scan 1 and used
// there 588 (2110 B). Body unchanged.
// M3 lane 15 r201 (H2M_FAST with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH each run; control 418 at
// 2094 B): scan 2's offset as a one-element vector array passed without `&` 418 (same code); the delta the same way 418
// (same code: array locals are scalar-replaced like plain vectors); the delta recomputed inside scan 2 ahead of each
// offset 640 (2264 B); the offset computed ahead of the `i != nearest` test 665 (2024 B); the samples pointer itself
// `const` 418 (same code). Body unchanged.
// M3 lane GD r20 (18 compiling untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// 0x23690 all MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c, al=273, mk=262; body unchanged): plain
// non-union `struct` for `delta`/`offset` (samples 418, entries+length_sq 635 at fr=0x20, offset-only 418) matches
// union `vector3f` identically; inline count helper 418, inline direction-lerp helper 418, post-increment `i++` 418,
// `const` max distance before `count == 1` 418, `dword` byte count in `copy_light_sample` 418 (all same code);
// `delta` copied from `*position` then subtracted in-place 418 on samples (`2122 B, fr=0x1c`), 608 on entries +
// `length_sq3f` (`fr=0x20, mk=93`), 576 on entries + `distance_sq3f` (`fr=0x20`); outer `fraction < 1.0f` 426. On the
// `402` (`fr=0x2c`, `580/580` insns, `al=91, mk=60`) lead: `samples[nearest]` in `first` and `0x22c30` 402 (`al=87,
// mk=59, edi=0`); early-return `count <= 0` fallback 583 (`2122 B, fr=0x2c, edi=0`); post-inc + const max, inline
// count+lerp, and `const &` `first` all 402 (`edi=0`); `source->entries[nearest]` in both `0x22c30` and
// `copy_light_sample` 617 (`fr=0x30`). Body unchanged.
// M3 lane GA r85 (32 compiled untried fast trials across 3 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// caller 0x23690 MATCH unless noted; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): `point3f const
// *sample_pos = &source->entries[i].position;` ahead of direct `offset.i/j/k` field stores avoids the `source->entries`
// reload blowup and recovers exact `fr=0x2c`, `delta` `k,i,j` loads (only `delta.k` spilled), `offset.i` dead store
// before `jb`, and dual scan-2 walkers without `vector3f_add_scaled(-1.0f)` or one-caller helpers: 582 with
// `distance_sq3f` (`2140 B, al=229, mk=165, edi=0`), 584 with 2nd diff `length_sq3f`, 635 with `length_sq3f(&offset)`
// (`fr=0x20`), 593/595 with late `first`, and 453 with `vector2d_from_points2d` for `j,k` (`fr=0x1c`); loop-local
// `entries` ptr inside scan 2 599 (`fr=0x18`); existing `particle_direction_squared_2b` on 2nd diff 416 on HEAD (`-2`
// under bar), 549 on clean `entries` (`fr=0x20`), 572 on `first_pos` copy (`fr=0x2c`; 615 on `&offset`), and 402 on
// the `402` lead (`580/580` insns, `fr=0x2c`, `al=92, mk=77`, dropping the one-caller distance helper; 635 on `&offset`);
// `add_scaled(-1.0f)` on `samples[nearest]` + late `first` + 2nd diff 416 (`fr=0x1c`); on `402`, inline `j2/k2/i2`
// 801 (`fr=0x30`), `entries` ref inside scan 2 628 (`fr=0x1c`), `j2` before `k2` in distance helper 402 (`al=92`),
// in-place `v.j*=v.j` helper 619 (`fr=0x28`), `if (nearest >= 0)` diag around scan 2 586 (`edi=0`), BSP count re-read
// in scan 2 / both / all 402 each (`edi=0`). Splitting scan 2's bound to `source->unknown00` lifts `nearest` into EDI
// across BOTH scans (including retail's `0x232c3` remainder reload) alongside `fr=0x2c`, dual walkers and `offset.i`
// dead store on `402` (`484`, `2137 B, al=81, mk=35` with `dist_sq_fields_22` or `particle_direction_squared_2b`,
// `484` `mk=65` with `distance_sq3f`, `628` breaking `0x23690` with `length_sq3f(&offset)`, `510` in both scans), on
// `sample_pos` `519` (`fr=0x2c`), on HEAD `552`, and on clean `entries` `320` at `2122/2122 B` (`fr=0x20, edi=1, w2=1`,
// NOT kept: retail reads `count` once from `g_4e0344->bsp + 0x38` into `[esp+0x14]` and never reloads `source->unknown00`).
// Body unchanged.
// M3 lane 1 r220 (H2M_FAST with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH unless noted; control 418
// at 2094 B): scan 2's winner kept as a sample pointer instead of an index 564 (2112 B); scan 1's winner as a sample
// pointer with scan 2 skipping by pointer compare 635 (2040 B; 0x23690 220); the override copies as the first arm of a
// positive `if (g_5093f4)` 591 (2083 B); `count < 2` for the single-sample copy 420; the `fraction >= 1.0f` copy tested
// before the `<= 0.0f` copy 418 (2098 B, different code). Body unchanged.
// M3 lane GB r86 (17 compiled untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// caller 0x23690 all MATCH each run; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on HEAD, removing
// `__stdcall` 418, `position` as 1st or 2nd parameter (caller updated) 418/418, `point_offset_along_vector(-1.0f)`
// for `delta` 418 (all same code), early-return `!second` 420 (2103 B), `vector3f_negate_ab` + `vector3f_add` for
// `delta` 439 (2094 B) / for `offset` 685 (2244 B); on clean `entries` + `first` ahead, `vector3f_negate_ab` +
// `vector3f_add` for `delta` 550 (2110 B, fr=0x20) / with `length_sq3f(&offset)` 628 (2059 B); on the `401` (`fr=0x2c`)
// lead, removing `__stdcall`, `position` as 1st or 2nd parameter, and `sample_count = count` local all tie 401
// (2124 B, fr=0x2c), early-return `!second` 461 (2128 B, fr=0x2c), `scaled_difference3f(..., 1.0f)` for `delta` 582
// (2140 B, fr=0x2c), `first` before `samples` + `delta` from `samples[nearest]` 618 (2180 B, fr=0x18), and
// `vector3f_negate_ab` + `vector3f_add` for `offset` 691 (2232 B). Body unchanged.
// M3 lane GA r90 (12 compiled untried fast trials + 1 repro with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690 all
// MATCH each run; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on the `402` (`2124 B, fr=0x2c, 580/580
// insns, al=89, edi=0, ox=1`) lead, `dword opposite = NONE` 588 (`2148 B, fr=0x2c, edi=0`, same with nested `second`);
// splitting `first`/`delta` across `samples[nearest]` and `source->entries[nearest]` 619 / 611 (`fr=0x1c, edi=0`);
// `(i ^ nearest) != 0` 612 (`2163 B, fr=0x2c, edi=0`); non-const `samples`, shared `real const max_distance`, and
// pointer-returning `vfp` chained into `length_sq3f` for the 2nd diff all tie 402 (`al=89, edi=0`); shared `long i` +
// `opposite` ahead + nested `second` 402 (`al=88, edi=0`). On clean `sample_pos` + `particle_direction_squared_2b`
// (alone or with `dot3f(&offset, &delta)` + nested `second`): 584 (`2140 B, fr=0x2c, edi=0`). On HEAD: `dword
// opposite` + nested `second` 432 (`2091 B, fr=0x1c, al=158, edi=1`). Body unchanged.
// M3 lane 12 r240 (5 fast trials with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690 all MATCH each run; control 418
// at 2094/2122 B, +0x2): scan 2's `offset` declared at the loop body's top 418 (same code); `closest_distance` declared
// ahead of `nearest` 416 (only a scheduler tie at scan 1's entry, the nearest store after the `movaps`; declaration
// order, not kept); `opposite`/`other_distance` ahead of `samples` 593 (2095 B); delta members written k, i, j in place
// of the difference helper 596 (2076 B); `first` named ahead of the delta, delta from `&first->position` 439 (2088 B).
// A forced-ranking search over 24 single allocator decisions: the search's best 409 (one scratch pick EAX -> ECX), and
// the frame stays 16 B short in every decision, so the gap is retail's offset-vector home and pass-counter cell, not
// a ranking. Body unchanged.
// M3 lane GB r91 (36 compiled untried fast trials across 3 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// caller 0x23690 all MATCH each run; control 418 at 2094/2122 B, +0x2, fr=0x1c, al=276, mk=364; body unchanged):
// on the `402` (`fr=0x2c, 580/580, edi=0, ox=5`) lead, `if (i == nearest) continue;`, `if (count == 1) ... else`,
// and `while (i < count)` loops all tie `402` (`edi=0`); `if (count > 1)` 551 (`fr=0x2c, ox=4`); `source->entries[nearest]`
// in both `delta` and `first` 618 (`fr=0x18, m00=5`) or with late `first` 544 (`2122 B, fr=0x20`); `dot3f(&offset, &offset)`
// 635 (`fr=0x20`). Moving `first = &samples[nearest]` ahead on `samples` with `vector3f_add_scaled(-1.0f)` +
// `particle_direction_squared_2b` (or `dist_sq_402`, zero one-caller helpers) hits a new record held lead of **`399`**
// (held as a patch; match-only due to `-1.0f` scale cast and second diff; `2108/2122 B, fr=0x28, al=155, edi=1, ox=5`,
// matching Scan 1 verbatim, `delta` `k,i,j` loads with only `delta.k` spilled, and all five dead `offset.i` stores
// while keeping `nearest` in `EDI`; with `length_sq3f(&offset)` 531 `fr=0x1c, edi=1`; mixing `entries` and `samples`
// across `offset`/`diff` 644/661 `fr=0x20, m00=5`). Without `-1.0f` on `samples` + early `first`: `particle_direction_squared_2b`
// 435 (`fr=0x1c, al=188, mk=160, edi=1`), `distance_sq3f` 439, `sample_pos` + `pds`/`distance_sq3f` 433/434 (`fr=0x28,
// edi=1`). On clean HEAD (`418`): `vector3f_assign` for `delta`/`offset`, `if (i == nearest) continue;`, and brace-initialized
// `delta`/`offset` all tie `418` (`edi=1`); `dot3f(&offset, &offset)` and `dot3f(&offset, &delta)` + `length_sq3f(&offset)`
// 646. On clean `entries` + early `first`: `dot3f(&offset, &offset)` (alone or with `sample_pos`), single `delta_ref` +
// `length_sq3f`, and loop-local `sample` pointer + `length_sq3f` 635 (`fr=0x20`); `sample` pointer + `distance_sq3f` 554;
// `sample_pos` + `continue` + `distance_sq3f` 582 (`fr=0x2c`); `vector3f_assign` + `distance_sq3f`/`length_sq3f` 781
// (`fr=0x30, m00=4`) / 562 (`fr=0x20`); brace-initialized `delta`/`offset` + `length_sq3f`/`kji`/`distance_sq3f` 562/562/781
// (on `samples` + `length_sq3f` 533 `edi=1`); single `offset_ref` + `length_sq3f` 562; by-value `sub_pts_byval` +
// `length_sq3f`/`distance_sq3f` 892/854 (`fr=0x28/0x34, m00=4`).
// M3 lane 14 r210 (H2M_FAST with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH; control 418). The held
// 399 lead (scan 1's delta through vector3f_add_scaled(-1) from a `first` sample pointer, scan 2's distance as a
// vector3d_from_points3d difference squared by particle_direction_squared_2b) rebuilds at 399 (2108/2122 B, frame
// 0x28 vs 0x2c). Retail's scan 2 walks two induction pointers (one for the element, one for the next elements' y/z)
// and keeps its pass counter in the frame; the lead keeps one pointer. On the lead: scan 2 through distance_sq3f
// again 406; scan 2 read through `source->entries[i]` 402 (2124 B); the offset through vector3f_add_scaled(-1) 435
// (2088 B); the difference through it 399 (same code); both 435. Body unchanged.
// M3 lane GC r33 (24 compiled untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and caller
// 0x23690 all MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): clean HEAD combos with
// `particle_direction_squared_2b` on 2nd diff: + `closest_distance` first + `fraction > 0` / `< 1` nesting 412 (`2111 B,
// fr=0x1c, edi=1`, `-6` under bar and worse `al=347, mk=337`; + nested `second` 417), + `first_pos` copy 413 (`2122 B,
// fr=0x28, edi=1`, one-use copy), + `scaled_difference3f` + `closest_distance` first 432 (`fr=0x28`); on clean `entries`
// + early `first`: BSP count re-read in scan 2 549 (`2112 B, fr=0x20, edi=0, w2=1`, CSE'd with scan 1 so `nearest` stays
// off EDI), `entries_ref` 611 (`fr=0x1c`), `closest_distance` first + nested `second` 550 (`fr=0x20, mk=98`). On the
// `402` (`fr=0x2c, w2=1, 580/580 insns`, repro `402, al=88, mk=60`) lead: `nearest` declared pre-`count == 1` 401
// (`al=88, mk=60`), `__forceinline` scan-1 helper 402 (same code), `__forceinline` scan-2 or both helpers 586 / 587
// (`fr=0x20`), `offset.n[0..2]` + `sample_pos` 584 (`fr=0x2c`), `offset.n[2..0]` self-distance 633 (`fr=0x20`),
// `(nearest != NONE)` ternary `first` 636 (`fr=0x18`), `closest_distance` first + nested `second` 403 (`al=87, mk=58`),
// inline `(diff.k^2 + diff.j^2) + diff.i^2` 402 (`al=108, mk=77`), `pos = *position` copy 616 (`w2=0`), `(dword)i <
// (dword)count` 402 (`al=90, mk=62`), inline offset-first dot 568 (`fr=0x20`) -- `nearest` stays off EDI in every dual-
// walker form. On the held `399` (`samples, fr=0x28, edi=1`) lead: `closest_distance` first + `opposite`/`other_distance`
// ahead of `first` + ternary `second` reaches `397` (`2108/2122 B, fr=0x28, edi=1, al=82, mk=48`, match-only due to
// `-1.0f` cast and 2nd diff; with nested `second` 427 at `mk=39`), `__forceinline` scan-2 helper 456 (`fr=0x1c`),
// `source->entries[opposite]` in tail 399 (`al=82, mk=50`). Body unchanged at 418.
// M3 lane GC r35 (14 compiled untried fast trials with 0x22750, 0x22c30, 0x24550, 0x146020 and caller 0x23690 all MATCH
// throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on the `402` (`fr=0x2c, w2=1, 580/580 insns`)
// lead, loop-local `sample` pointer in scan 2 or scan 1, named `dot` local, and `bsp` pointer local all tie `402`
// (`al=88, mk=60, edi=0`); `nearest != i` `402` (`al=85, mk=60, edi=0`); swapped `nearest`/`closest_distance` assigns
// `402` (`al=93, mk=62`; + `nearest != i` + nested `second` `402`, `al=90, mk=62`); swapped `distance_sq3f(position, ...)`
// in scan 1 `408` (`al=221, mk=90`); `samples` used only for `second` `628` (`fr=0x1c, w2=1, edi=0`); `vector3f diff =
// offset;` copy + `particle_direction_squared_2b` `751` (`2284 B, fr=0x28, w2=1, edi=0`; on clean `entries` without `-1.0f`
// `740` at `2277 B, fr=0x28`). On the held `397` (`samples, fr=0x28, edi=1, w2=0`) lead: loop-local `sample` pointer in
// scan 2 ties `397` (`al=82, mk=48, edi=1, w2=0`); swapped assigns + `nearest != i` `409` (`al=97, mk=63`). On HEAD: `bsp`
// local + swapped assigns + `nearest != i` `428` (`2094 B, fr=0x1c, edi=1, w2=0`). Body unchanged at 418.
// M3 lane GC r38 (37 compiled fast trials across 3 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and caller 0x23690
// MATCH unless noted; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on HEAD, nested `if (opposite != NONE)`
// 444 (`2086 B, fr=0x1c`), `particle_direction_squared_2b(&offset)` 646 (`2039 B`); dual `delta_ref`+`offset_ref` with
// `pds` 580 (`entries`) / 533 (`samples`, `fr=0x1c`); `add_scaled(-1.0f)` delta with `first` after `delta` + `pds` 549
// (`entries, fr=0x20, mk=99`; same pre-decl `first` 549, `closest_first`+`opp_first` 550, +`continue` 550, `distance_sq3f`
// 555) / 433 (`samples, fr=0x1c`) / 633 (`samples` pre-`count == 1`, `fr=0x1c`) / 604 (non-const `samples` pre-scan-2,
// `0x23690` lost) / 635 & 530 (1-diff `add_scaled` offset + `pds(&offset)` on `entries`/`samples`). Rebuilt held `402`
// (`fr=0x2c, p2s2=2, edi=0, 2124 B, al=88, mk=60`) and `397` (`fr=0x28, p2s2=1, edi=1, 2108 B, al=82, mk=48`, match-only
// `-1.0f` cast); on `402`, `samples` before `count == 1` 620 (`fr=0x28, edi=0`), `samples` in scan 1 + `entries` in scan
// 2 577 (`2099 B, fr=0x30, edi=1, p2s2=2, al=82, mk=60`, achieves both `edi=1` and dual scan-2 walkers + `ebx=[esp+0x18]`
// but breaks `0x23690` via `ret 0x14` as `source` dies before scan 1), direct `second` ptr in scan 2 574 (`fr=0x2c`),
// 1-diff `pds(&offset)` (with `add_scaled` or `v3dfp` offset) 635 (`fr=0x20`), `delta` directly from
// `source->entries[nearest]` (before `first`, with `first` after scan 2, or via `vector3d_from_points3d`) 611 (`fr=0x1c`),
// `first` ahead + `vector3d_from_points3d` delta 549 (`fr=0x20`), mixed `samples`/`entries` across `offset`/`diff`
// 661 / 644 (`fr=0x20`), reusing `closest_distance` 403 (`mk=58`), `a_opposite`/`z_nearest` rename / `count == 1` `else` /
// `add_scaled(-1.0f)` diff / shared `i`+`continue` / no `samples` 402 each, `opp_first`+`closest_first` 403, `dot3f(&offset,
// &delta)` + `closest_first` + `nearest != i` 403 (`al=84, mk=58`), and `nearest` before `count == 1` 401 (`fr=0x2c,
// edi=0`). Body unchanged at 418.
// M3 lane 3 r368 (H2M_FAST with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH; control 418 at 2094 B).
// Frame view on HEAD: 0x1c (opposite, nearest, count, samples, then delta shared with the fallback); the offset never
// gets a home. With the offset brace-initialised it does get one (12 B, 10 refs) but packs after the four 4-byte cells
// and ahead of the delta (frame 0x28), where retail has 0x2c with a spilled pass counter. Forms: offset brace-initialised
// 433 (2122 B, repeat of the earlier reading); opposite/other_distance declared ahead of the samples pointer 593
// (2095 B); delta declared ahead of the samples pointer 418 (same code); a `real const` far distance for both
// initialisers 418 (same code); one function-scope distance for both scans 418 (same code). Body unchanged at 418.
// M3 lane 7 r287 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH; control 418 at 2094 B).
// Retail's homes from its listing: opposite +0x10, nearest +0x14, pass counter +0x18, count +0x1c, samples +0x20,
// the offset at +0x24 (only its x is stored, each pass, never read), the delta's k at +0x38, and the far distance and
// later the fraction in the first parameter's slot. Forms: the fraction as a conditional expression 418 (same code);
// the fraction's call tested on `opposite != NONE` 417 (2095 B); scan 2's `i != nearest` and the dot in one
// condition with the offset built first 665 (2024 B); the first sample's pointer formed ahead of the second's 439
// (2088 B); the fallback direction by member stores 418 (same code). Body unchanged.
// M3 lane GC r44 (18 compiled untried fast trials + 1 repro across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020
// and caller 0x23690 all MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on HEAD 418:
// union-mixed `offset.n[2..0]` self-distance 646 (`2039 B, fr=0x1c`), direct `offset.n[0..2]` + `dot3f` + `length_sq3f`
// 649 / + `distance_sq3f` 433 (`2122 B, fr=0x28`), `point3f` `delta`/`offset` with `real_point3d_set` 649,
// `vector3f_assign` direction lerp 418 (same code), separate `second = NULL; if (opposite != NONE)` 422 (`2092 B,
// mk=209`), `entries` `delta`/`first` with `samples` scan 2 418, `add_scaled(-1.0f)` `delta` + late `first` +
// `length_sq3f(&offset)` 646; on clean `entries` + early `first`: union-mixed `offset.n[2..0]` self-distance 635
// (`fr=0x20, p2=1, mk=97`), direct `offset.n[0..2]` + `dot3f` + `length_sq3f` 562 (`fr=0x20`). On rebuilt `402`
// (`fr=0x2c, p2=1, edi=0, al=88, mk=60`): `pos` ptr in scan 2, separate `second = NULL`, and `samples` for `second`
// only all tie 402; `closest_distance`/`nearest` before `count == 1` + separate `second` 403; `vector3f_assign` lerp
// 422 (`mk=72`); union-mixed `offset.n[]` self-distance 635 (`fr=0x20`) and `delta.n[]*offset.n[]` dot 550 (`fr=0x20`);
// `397` with `entries` 2nd diff 661 (`fr=0x20`). Body unchanged at 418.
// M3 lane 2 r211 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH unless noted; control 418
// at 2094/2122 B, frame 0x1c, 208 lines apart by a masked line alignment; body unchanged). Reading: retail's two
// cursors per scan and its dead store of offset.i are one effect, a member at +0 reached through a helper's pointer
// parameter is kept as a read or store through that pointer while the members at +4 and +8 fold onto the object, so
// the cursor for the +0 member and the stored-only i member both appear where the sample pointer is a value the
// compiler cannot fold; retail still loads the sample list once ahead of scan 2 and keeps it at +0x20. Forms
// re-measured with the aligned count: no `samples` local at all 549 (2122 B, retail's length, frame 0x20, aligned
// 193); scan 2 alone through source->entries 549 (same code); `first` formed ahead of scan 2 and used for the delta
// 439 (2088 B, aligned 211), with either of the two before 554 (2112 B, frame 0x20, 192); `samples` loaded after the
// delta 438 (aligned 208). New forms: scan 2 as a file-local inline function returning the opposite index, taking the
// sample list 1372 (1319 B: it stays out of line; 0x23690 lost at 208), taking the source 1364 (1305 B, 0x23690 208),
// either with `first` ahead 1378 / 1370, with scan 1 as a second one 1902 / 1893 / 1907 (779-793 B, 0x23690 228); the
// same declared __forceinline (diagnostic): sample list 593 (2076 B, aligned 235), source 584 (2086 B, frame 0x20,
// 207), both scans 584 (same code), with `first` ahead 460 (2070 B, 240) / 591 (2080 B, 206). None is a gain; the
// nearest index keeps EDI only on main's form, as the earlier ranking readings say.
// M3 lane GC r50 (21 compiled untried fast trials + 1 repro across 3 batches with 0x22750, 0x22c30, 0x24550, 0x146020
// and caller 0x23690 all MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on HEAD 418:
// `if (count > 1) ... else` 591 (`2100 B`), early-return fallback+override / override-only 606 / 591, explicit k-j-i
// dot product 575 (`fr=0x28, ox=0`) and with `particle_direction_squared_2b(&offset)` 646 (`fr=0x1c`), `copy_light_sample`
// as plain `inline` 826 (`1869 B`, outlines), `first + (second - first) * fraction` 418 (same code), tail `first`/`second`
// from `source->entries` 438 (`2094 B`), `samples` + `sample_pos` ptr + direct `offset.i/j/k` + 2nd-diff
// `particle_direction_squared_2b` 433 (`2128 B, fr=0x28, edi=1, w2=1, ox=0`). On rebuilt `402` (`2124 B, fr=0x2c,
// 580/580 insns, al=89, w2=2, ox=5`, where `count - 3` takes `EDI` in scan 1 and `nearest` spills across both scans):
// `nearest` before `count == 1` used in single-sample copy 401 (`al=89`), `first_pos` ptr, empty `if (i == nearest)`,
// split `count` decl, `samples` for `first`+`second`, and pointer-returning subtraction helper chained into `dot3f` all
// tie 402 (`edi=0`); `nearest` before `if (!g_5093f4)` 559 (`al=84`), unified `if (opposite != NONE)` 554 (`2122 B`),
// explicit k-j-i dot 561 (`2122 B, ox=0`), `delta` before `first` 549 (`fr=0x20, ox=0`), inline scan 1 549 (`fr=0x20`),
// and plain `inline` `copy_light_sample` 798 (`1897 B`, outlines).
// M3 lane GA r120 (24 compiled untried fast trials across 2 batches with all 5 matched peers/caller 0x22750, 0x22c30,
// 0x24550, 0x146020 and 0x23690 MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c, al=273, mk=253; body
// unchanged): on HEAD 418: non-const `s_light_sample *samples`, swapped `dot3f(&offset, &delta)`, and `>` distance
// compares all tie 418; inline `(offset.k^2 + offset.j^2) + offset.i^2` 646 (`2039 B`); inline 2-point k-j-i distance
// 589 (`2076 B`); explicit retail-order dot `(offset.k*delta.k + offset.j*delta.j) + delta.i*offset.i` 440 (`2111 B`);
// 2nd `vector3d_from_points3d` + `length_sq3f(&diff)` on `samples` 416 (`-2` under keep bar, `2094 B, fr=0x1c, al=182,
// mk=245`; identical with `count == 1` `else`; + `first` from `source->entries` 435, + `k,i,j` `delta` 590, + `j,k,i`
// `offset` 435 at `2122 B, fr=0x28`, + both 418). On pure `vector3d_from_points3d` + `length_sq3f(&diff)` with
// `source->entries` in scan 2 (`fr=0x20`, zero `-1.0f` casts): early `first` 549 (`2112 B, al=191, mk=102`, identical
// with non-const `samples`, `while` in scan 1/2, `continue`, and stack-slot renames); late `first` 544 (`2122 B,
// al=198, mk=108`; + explicit retail dot 571); `k,i,j` `delta` 586; `j,k,i` `offset` 830 (`fr=0x2c, +0x9, 2351 B`; +
// `k,i,j` `delta` 764 at `fr=0x2c, +0x9`). Body unchanged at 418.
// M3 lane 6 r305 (fast screens with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH each run; control 418 at
// 2094 B, 197/205 rows apart by a masked line alignment; body unchanged). The two-helper lead rebuilt from the
// descriptions above (source->entries in scan 2, the first-sample pointer formed ahead of the delta, the delta through
// a file-local forwarding wrapper of vector3d_from_points3d, scan 2's distance through a file-local helper that fills
// its own vector member by member and returns length_sq3f of it): 402 (2124 B, frame 0x2c, 580/580 rows, 69 apart:
// every SSE row but the k square is retail's, the rest is integer colouring). Neighbours: the same on the `samples`
// local 399 (2108 B, 132/137 apart, frame 0x1c again); the first-sample pointer formed late 565 (2130 B, 68/65
// apart); the delta through the plain helper 549 (2112 B, 160/164 apart); the wrapper with the shared distance_sq3f
// 401 (2124 B, 99 apart). None is kept: each rests on a helper with one caller. Allocator reading on the 402 form
// (ranking ledgers of it and of main): the opposite index's piece over all of scan 2 (37) is coloured EDI before the
// nearest index is reached, because the second walker leaves it no other register (main gives it ESI); the nearest
// index is then cut, its scan-2 piece takes EBX (18) and its scan-1 piece has a cost of 0 or less (-23: its five
// assignments count +8 each in the first pass, 0 once it must also be stored) and stays in its frame cell, so scan
// 1's bound takes EDI (-2) where retail has EBP. Retail has the nearest index in EDI in both scans, the opposite
// index in its cell through scan 2 and in ESI after it, and the count reloaded into EBX at the scan-2 latch. A
// forced-ranking search over 96 single decisions on the 402 form: no priority move of the nearest or the opposite
// index changes the code (the nearest index fails on cost, not on order); a forced cut of the nearest index's range
// before its fifth use gives 343, three other cut points 385, so where that range is cut is the open count.
// M3 lane 8 r297 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690; control 418 at 2094 B, aligned rows
// 197/205). Retail's float constants here are the ones this body already reads the same way (the zeros in registers,
// 1.0 and -1.0 from memory), so no named constant is missing. Tried on this body: a local copy of the position used by
// both scans and the fraction 637 (2190 B; the caller 0x23690 then 208 in the screen); the dot product in a named local
// ahead of its test 418 (same code); the fraction as one conditional expression 418 (same code); the second sample
// set to NULL and assigned under an `if` 422 (2092 B); the opposite index and its distance declared ahead of the delta
// 593 (2095 B). Body unchanged.
// M3 lane 14 r215 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH unless noted; control 418
// at 2094 B, frame 0x1c, 273 rows apart by a line alignment): the samples local declared ahead of scan 1 and used there
// too 623 (2071 B; the caller 0x23690 then 220 in the screen); the scan-2 dot with its arguments swapped 418 (the same
// code); scan 2's nearest skip as `if (i == nearest) continue;` 418 (the same code); the first-sample pointer declared
// ahead of the second 439 (2088 B, 215 rows apart with registers and offsets masked against 262); the upper fraction
// test written `1.0f <= fraction` 418 (the same code). Body unchanged.
// M3 lane 4 r324 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH; control 418 at 2094 B,
// aligned 273, masked 262). Retail's scan-2 distance reuses the offset's differences summed k, j, i (not the
// distance helper's k, i, j) and addresses the samples through the same two walking pointers as scan 1, where ours walks
// one. Forms: the distance as `length_sq3f(&offset)` 646 (2039 B: the loop is then laid out differently), as
// `dot3f(&offset, &offset)` 646 (same code), that with the dot's arguments swapped 646 (same code); the offset declared
// ahead of the `i != nearest` test 418 (same code), with the length form 646; delta declared ahead of the samples local
// 418 (same code). Body unchanged.
// M3 lane 13 r219 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH; control 418 at 2094 B,
// aligned 273, masked 255). Scan 2's offset and distance read through `source->entries[i]` (scan 1's own spelling,
// samples kept for the delta and the two picks) 549 at retail's 2122 B, frame 0x20, masked rows 117 (scan 2's
// address and loop shape then follow retail; the nearest index then lives in memory through scan 1 where retail keeps
// it in EDI); that with no samples local at all 549 (same code), with the samples local declared after scan 2 565
// (2111 B); the distance computed ahead of the dot test, both tests joined by `&&`, 668 (2220 B); one index variable
// for both scans 418 (same code). Body unchanged.
// M3 lane 1 r231 (fast screens with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690): retail's 0x2c frame keeps the
// opposite and nearest indices, a scan-2 step counter, the limit, the entries pointer and full homes for the offset and
// delta vectors (offset.i is stored each pass and never read, delta.k is read back from its home), so both vectors act
// as memory objects whose fields the back end caches. Forms: scan 2's offset and distance through `source->entries[i]`
// 549 (2122/2122 B, frame 0x20; the allocator leaves scan 1's nearest index uncoloured, so it lives in memory where
// retail keeps EDI); that with the distance as `length_sq3f(&offset)` 628 (2057 B; the distance then sums k, j, i as
// retail, but the dot becomes (k + i) + j and the subtractions run x, z, y); the offset vector declared once ahead of
// scan 1 418 (same code), and on the 549 form 549 (same code); the 549 form with opposite and its distance declared
// ahead of the samples local and delta 549 (same code). Body unchanged.
// M3 lane 14 r219 (fast screens with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH; control 418 at
// 2094 B). Retail's scan 2 walks entries[i] through two pointers: every x read and pass 0's y and z through one, the
// y and z of passes 1-3 through a second one an element further on. Forms: scan 2's distance alone through
// `source->entries[i]` 645 (2199 B); scan 2's offset alone through it 644 (2193 B); the offset brace-initialised with
// the dot's arguments swapped 433 (same code as the brace form); the first-sample pointer formed ahead of a
// brace-initialised delta, with the brace-initialised offset, 439 (2088 B); the brace-initialised offset with its
// distance computed ahead of the dot test (nested tests) 644 (2195 B); the offset built ahead of a joined
// `i != nearest &&` dot test 665 (2024 B, a repeat of an earlier reading). Body unchanged.
// M3 lane 6 r311 (fast screens with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH; control 418 at
// 2094 B). Retail has one copy of the first sample, reached three ways (no opposite index, a null second sample, a
// fraction of 0 or less). Forms: the tail as `if (second) { fraction ...; three-way pick } else` the first sample's copy
// 416 (2099 B: the copy appears twice in source, ours still materialises the null second sample before its test);
// that with the first-sample pointer formed ahead of the second 423 (2103 B), with the ternary written `opposite ==
// NONE ? NULL : ...` 416 (same code), with scan 2's distance as length_sq3f(&offset) 646 (2039 B); that tail on the
// scan-2 `source->entries[i]` form 544 (2122 B, frame 0x20; the form alone is 549). Body unchanged.
// M3 lane 11 r230 (fast screens with 0x22750, 0x22c30 and 0x23690, all MATCH each run; control 418 at 2094 B).
// Lane 13 r219's scan-2 `source->entries[i]` form rebuilt 549 (2122 B, aligned 223, masked 122: the nearest index
// stays in memory through both scans where retail keeps it in EDI). On it: the first-sample pointer formed after
// scan 1 and used for the delta 554 (2112 B); the delta read through `source->entries[nearest]` 619 (2180 B);
// `opposite` and its distance declared ahead of the samples local 549 (same code). On main: the first-sample pointer
// formed after scan 1 and used for the delta 439 (2088 B); `nearest` and its distance declared ahead of the
// single-sample test 461. Body unchanged.
// M3 lane 3 r377 (fast screens with 0x22750, 0x22c30, 0x24550 and 0x146020, all MATCH each run; control 418 at
// 2094 B). Lane 13 r219's scan-2 `source->entries[i]` form rebuilt 549 (2122 B, frame 0x20). Allocator log on it:
// the nearest index's function-wide piece is left uncoloured (its weighted cost falls to 0 or less) and scan 2's step
// pieces take EDI, where main colours the index into EDI (rank 24). Forms on that form: the scan-2 test written
// `nearest != i` 548 (2122 B, one row under); delta declared ahead of the nearest index 549 (same code); scan 1's
// update storing the index before the distance 549 (same code); scan 2's update storing the index first 549 (same
// code); on main, scan 1's update storing the index first 428 (2094 B). Body unchanged.
// M3 lane 11 r234 (fast screens with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH each run; control 418
// at 2094 B). Forms: the default-light test the other way round (the three table copies first) 591 (2083 B); the
// fraction pick as `<= 0` first copy, `< 1` interpolate, else second copy 419 (2102 B); scan 2's dot test as `0.0f >=
// dot` 418 (same code); both scans' distance tests written best-first 418 (same code); the first-sample pointer formed
// ahead of the second, its ternary as `opposite == NONE ? NULL : ...`, 440 (2088 B). Body unchanged.
// M3 lane 3 r380 (fast screens with 0x22750, 0x22c30, 0x24550 and 0x23690, all MATCH each run; control 418 at
// 2094 B). Reading: after scan 2 most rows differ only by the frame (0x1c against 0x2c shifts every argument and
// home offset), so the tail copies and the blend are retail's instructions. Forms: the sample list local formed ahead
// of scan 1 and read by it 623 (2071 B; 0x23690 220); the first sample formed right after the sample list with the
// delta taken from it 439 (2088 B); a point3f pointer to the scan-2 sample's position for the offset and the distance
// 593 (2076 B); the offset declared at the top of scan 2's loop body 418 (same code); the closest distance declared
// ahead of the nearest index 416 (2094 B, a score-picked order under the bar); the opposite distance declared ahead
// of the opposite index 419. Body unchanged.
// M3 lane 8 r309 (fast screens with 0x22750, 0x22c30, 0x24550 and 0x23690, all MATCH each run; control 418 at
// 2094/2122 B). On the tail after scan 2 (retail threads `opposite == NONE` to the first sample's copy and tests the
// second sample on the add's flags): the first sample formed first, then the second preset NULL and set with the
// fraction under one `if (opposite != NONE)` 444 (2086 B); the fraction as a conditional on the second sample 418
// (same code); the fraction set in an if/else 418 (same code); the test written `second != NULL` 418 (same code);
// the second sample as `samples + opposite` 418 (same code). Body unchanged.
// M3 lane 2 r226 (reduced-image screens with 0x22750, 0x22c30, 0x24550, 0x23690 and 0x146020, all MATCH each run;
// control 418 at 2094/2122 B, frame 0x1c). Retail's 0x2c frame holds the opposite index, the nearest index's home,
// the pass counter, the count, the sample list, a 12-byte offset whose first member is stored each pass and never
// read, and a 12-byte delta; its scan-2 dot is (offset.k * delta.k + offset.j * delta.j) + delta.i * offset.i and
// its distance (k * k + j * j) + i * i from the offset's registers, where this body sums (k * k + i * i) + j * j
// through the distance helper. Forms: scan 2 reading `source->entries[i]` for the offset and the distance 549
// (2122 B, frame 0x20: two walking pointers and the pass counter in memory as retail, the nearest index in memory
// too); that with the distance as the offset's squared length 628 (2057 B); the squared length alone 646 (2039 B).
// A file-local difference helper returning its output pointer and nested in the dot call, a two-level forwarding
// helper, and named pointers to the offset and delta each build the same code as the direct forms in every
// combination tried (418/549/628/646). The offset written through the array member of the vector
// (`offset.n[0] = position->x - samples[i].position.x;` and so on) 433 at 2122 B, frame 0x28: it gives the offset
// retail's 12-byte home and the first-member store ahead of each pass's test, the only form here that does, but
// keeps one scan pointer, the dot delta-first and the helper's sum order. On that form: the dot's arguments
// swapped 433 (same code); the offset declared ahead of the nearest index 433 (same code); the stores in j, k, i
// order 435; the distance as the squared length or written out through the array member 649 (2039 B); the dot
// written out through the array members too 649; with `source->entries[i]` and the distance helper 859 (2366 B);
// with `source->entries[i]` and the squared length 572 (2109 B); the delta through the array member as well 418
// (main's code). Aligned instruction distance: main 205, the entries form 190, the array-member form 235, so the
// larger home does not bring the instructions nearer. Body unchanged.
// M3 lane 6 r317 (H2M_FAST with 0x22750, 0x22c30, 0x24550 and 0x23690, all MATCH each run; control 418 at 2094 B).
// Forms: the fraction's zero declared at the top of the scans, beside the nearest index, 418 (same code); the
// single-sample copy as the if arm of an if/else around the scans, no return, 418 (same code); scan 2's offset and
// distance through `source->entries[i]` with the first-sample copy in the null-second arm and the fraction's zero
// at the top of the scans 544 (2122 B); every sample address (scan 1, the delta, scan 2, first and second) through a
// file-local inline element getter 549 (2122 B, the same code as the `source->entries[i]` form); that with one best
// distance for both scans, reset ahead of scan 2, 549 (same code). Body unchanged.
// M3 lane GC r57 (19 compiled untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// caller 0x23690 all MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): declaring
// `long opposite = NONE;` ahead of scan 1 kicks `opposite` out of `EDI` into memory on dual-walker `source->entries`
// forms, but the pass counter takes `EDI` while `nearest` still stays in memory: on clean `source->entries` + 2nd-diff
// `particle_direction_squared_2b` `533` (`2107 B, fr=0x20, mk=106`; ahead of `count == 1` `532`; with `distance_sq3f`
// `545`, `mk=121`; with 1-diff `particle_direction_squared_2b` + late `first` `644`, `2042 B, mk=77`); on `sample_pos`
// + direct `offset.i/j/k` (`fr=0x2c, 579/580`) `422` with `distance_sq3f` and `423` with 2nd-diff
// `particle_direction_squared_2b` (1-diff `639`, `2038 B`, same with `offset.n[]`); on the `402` (`fr=0x2c`) lead
// `492` (`2122/2122 B, mk=75`; ahead of `count == 1` `491`; + `if (second) ... else` copy `519`; + `dot3f(&offset,
// &delta)` `492`); uninitialized `opposite` before scan 1, split `best`/`nearest`, and `&samples[nearest]` in the
// first-sample copy all tie `402` (`2124 B, mk=59..60`; split `best`/`nearest` on clean `entries` `549`). On
// `samples`: `offset.n[0..2]` + 2nd-diff `particle_direction_squared_2b` `435` (`2122/2122 B, fr=0x28`); `delta.n[]` +
// `offset.n[]` on `entries` `782` (`2307 B, fr=0x30`); `if (second) { ... } else copy_light_sample(first, ...)` +
// 2nd-diff `particle_direction_squared_2b` `415` (`2112 B, fr=0x28, mk=123`, `-3` under keep bar). Body unchanged at 418.
// M3 lane 3 r383 (H2M_FAST with 0x22750, 0x22c30, 0x24550 and 0x23690, all MATCH each run; control 418 at 2094 B,
// aligned 273, masked 262). A parenthesised pair keeps its grouping, so retail's (k + j) + i was pinned in scan 2: the
// distance as `offset.i * offset.i + (offset.k * offset.k + offset.j * offset.j)` 646 (2039 B); the projection as
// `delta.i * offset.i + (offset.k * delta.k + offset.j * delta.j)` 440 (2111 B); both 646; both with scan 2's offset from
// `source->entries[i]` 628 (2057 B, masked 76: two walking pointers, the pass counter at +0x18 and both sums grouped as
// retail; left are `nearest` in memory in scan 1, no spill of delta.k or of the offset's first member, and a zero
// register shared from the top that also feeds the fallback's zero pushes); that with the distance as
// length_sq3f(&offset) 628 (same code); the grouped distance with dot3f on that form 628 (masked 116); the offset through
// the vector's array member with both grouped sums 572 (2109 B), with the delta through it too 572. Body unchanged.
// M3 lane GC r61 (14 compiled untried fast trials + 1 repro with all 5 matched peers/caller 0x22750, 0x22c30,
// 0x24550, 0x146020 and 0x23690 MATCH throughout; control 418 at 2094/2122 B, +0x2, fr=0x1c, al 273, mk 262; body
// unchanged): forming `s_light_sample const *sample = &source->entries[i]` ahead of `if (i != nearest)` with late
// `first` gives 591 (`2080 B, fr=0x20`), + shared `best_distance` + early `fraction` + `if (second) ... else`
// copy gives 546 (`2122/2122 B, fr=0x20`) with `distance_sq3f` and 635 (`2051 B, mk 113`) with
// `particle_direction_squared_2b(&offset)`, + direct `j,k,i` offset + `particle_direction_squared_2b(&offset)` 635
// (`2051 B`), + direct `i,j,k` offset + 2nd-diff `particle_direction_squared_2b` 584 (`2140 B, fr=0x2c`). On
// `samples`: shared `best_distance` + late `first` 439 (`2088 B, fr=0x1c`). On `point3f const *sample_pos` with
// early `first`: direct `j,k,i` offset gives 635 (`2051 B`, 1-diff) and 584 (`2140 B, fr=0x2c`, 2nd-diff);
// `opposite` ahead of scan 1 + late `first` + direct `i,j,k` offset + 2nd-diff gives 465 (`2129 B, fr=0x2c,
// 579/580 insns`, dead store at `[esp+0x28]`, `nearest` still in memory). On the rebuilt 402 lead (`2124 B,
// fr=0x2c, 580/580, al 91, mk 60`): shared `best_distance`, early `fraction`, and `sample` ahead of `if (i !=
// nearest)` all tie 402 (same code); shared `best_distance` + early `fraction` + `if (second) ... else` copy 408
// (`2124 B, mk 87`); `opposite` ahead of scan 1 + late `first` 539 (`2107 B, fr=0x20, mk 111`, `nearest` still in
// memory). Body unchanged at 418.
// M3 lane 6 r318 (reduced-image screen with 0x22750/0x22c30/0x24550/0x23690, all MATCH each run; control 418 at
// 2094 B): scan 2 skipping the nearest with `continue` 418; scan 2's dot as `dot3f(&offset, &delta)` 418; scan 2's
// distance as `dot3f(&offset, &offset)` 646 (2039 B), with the swapped dot 646; the offset declared at the top of the
// scan-2 body 418 (the 418s the same code). Body unchanged.
// M3 lane GB r128 (20 compiled untried fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// caller 0x23690 all MATCH unless noted, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c, al=266, mk=233; body
// unchanged): reordering parameters to `(position, source, red, green, blue, order, direction)` with the caller
// declaration and both calls updated together ties 418 on HEAD (same code, 0x23690 MATCH) and 635 on `source->entries`
// with k,j,i dot and squared length (`2051 B, fr=0x20, mk=167`, same as `while` scan 2 635); an inline structure
// getter + component-wise fallback ties 418 on HEAD; a pointer local to `offset` with k,j,i dot and squared length on
// `source->entries` gives 546 (`2122/2122 B, fr=0x1c, mk=168`); a file-local value-returning point difference helper (or
// `point3f` `operator-`) emits struct-copy temporaries (687/712 on HEAD at `2335/2370 B, fr=0x30/0x24`; 845/879/883 on
// `source->entries` at `2362..2398 B, fr=0x28..0x34`; 1115/1201 with value vector arguments, the HEAD form moving
// 0x23690 to 220); three-iteration component loops disable scan-2 unrolling (1168/1178 on HEAD, 1194..1227 on
// `source->entries` at `1427..1483 B, fr=0x10..0x14`). Body unchanged at 418.
// M3 lane GC r66 (19 clean untried fast trials + 1 pragma diagnostic across 2 batches with 0x22750, 0x22c30, 0x24550,
// 0x146020 and caller 0x23690 all MATCH throughout, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body
// unchanged): typing `s_light_sample_source::entries` as `byte *` and `#pragma inline_depth(1)` (diagnostic) both tie
// `418` (identical code); early-return `if (!second)` tail gives `420` (`2103 B`, ternary `second`) / `435` (`2097 B`,
// `second = NULL` + `if (opposite != NONE)`) and `426` at `2122/2122 B` (`fr=0x28`, `578/580` insns) with `offset.n[]`;
// nested `if (opposite != NONE)` tail without materializing `NULL` gives `440` (`2088 B`, early or late `first`), `438`
// (`2112 B, fr=0x28`) with `offset.n[]`, `554` (`2112 B, fr=0x20`) on `source->entries`, `683` (`mk=165`) with late
// `samples`, `849` with `offset.n[]` + `entries`, and `633` (`2051 B`) with a 6-site file-local element getter + `k,j,i`
// distance; `offset.n[]` + `k,j,i` distance gives `645` on `samples` and `560` (`2122/2122 B, fr=0x20`) on `entries`;
// explicit `k,i,j` `delta` gives `594` alone, `421` (`2098 B`) with `j,k,i` `offset`, and `645` with `k,j,i` dot and
// distance; byte-stride or typed loop-local sample pointers in both scans give `582` (`2086 B, fr=0x20`; `622` with
// `k,j,i` distance). Body unchanged at 418.
// M3 lane GB r132 (18 untried compiled fast trials across 2 batches with 0x22750, 0x22c30, 0x24550, 0x146020 and
// caller 0x23690 all MATCH throughout, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): replacing
// scan 1's `distance_sq3f` with `vector3d_from_points3d` + existing `particle_vector_squared_2b` produces identical
// code on HEAD (`418`), with `particle_direction_squared_2b(&offset)` (`646` on `samples`, `628` on `source->entries`
// or with a shared scan-1/scan-2 `offset`), and with a second scan-2 diff (`544` at `2122/2122 B, fr=0x20`); dropping
// `copy_light_sample` for inline `memcpy` blocks with a `count == 1` sample pointer ties `418` on HEAD (also with
// `if (second) ... else` copy) and `402` on the `0x2c` lead (`628` with `particle_vector_squared_2b` +
// `particle_direction_squared_2b` on `entries`), while reading `source->entries` directly per `memcpy` reloads it 4x
// (`566` on HEAD; `393` at `2129 B, +0x9, fr=0x2c` on `402` with `if (second) ... else`, positional tail reorder);
// direct `memcpy` + `fraction = 0.0f` before scan 1 + reset `best_distance` before `delta` + `sample` before
// `i != nearest` gives `606` on `samples` and `641` on `entries` (same with `particle_vector_squared_2b` or
// `s_light_sample_source::operator[]`); `s_light_sample_source::operator[]` alone gives `549` (`2122 B, fr=0x20`); a
// file-local globals getter ties `418`; `if (count != 1) ... else` gives `591` (`2100 B`). Body unchanged at 418.
// M3 lane GC r70 (13 untried compiled fast trials + 1 repro with all 5 matched peers/caller 0x22750, 0x22c30, 0x24550,
// 0x146020 and 0x23690 MATCH throughout, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged):
// `0x22c30`-style local pointer to `offset` with direct `i,j,k` differences and `k,j,i` dot and length-squared gives
// 649 (`2039 B, fr=0x1c`) on `samples` and 562 (`2103 B, fr=0x20`) on `source->entries` with early `first` (same 562
// with a second pointer to `delta`), 764 (`2299 B, fr=0x2c`) with `distance_sq3f` on `source->entries`, and ties 418
// with `dot3f` + `distance_sq3f` on `samples`; unparenthesized `k,j,i` dot and length-squared on `source->entries` +
// early `first` gives 633 (`2051 B, fr=0x20`), and file-local `__forceinline` `k,j,i` dot and length-squared helpers
// give 646 (`2039 B`) on `samples` and 635 (`2051 B, fr=0x20`) on `source->entries`; a symmetric 2-site `__forceinline`
// minimum-update helper taking distance and index pointers gives 419 on HEAD, 555 (`2112 B, fr=0x20`) on
// `source->entries` + early `first`, and ties the rebuilt 402 lead (`2124 B, fr=0x2c`, both scans or scan 2 alone);
// direction interpolation via `vector3d_from_points3d` + `point_offset_along_vector` ties 418 on HEAD. Body unchanged
// at 418.
// M3 lane 1 r244 (fast screen with 0x22750, 0x22c30, 0x24550 and the caller 0x23690, MATCH each run; control 418 at
// 2094/2122 B, frame 0x1c). A forced-ranking search (16 single decisions): best 409 (one scratch pick), every one
// keeps the frame 0x10 short of retail's. Forms: the offset declared at the top of scan 2's loop body 418; the delta
// declared at function scope 418; scan 2's index named `j` 418 (the three the same code); the fallback vector declared
// at function scope 593 (2082 B); the opposite index and distance declared ahead of the samples local and the delta
// 593 (2095 B). Body unchanged.
// M3 lane GB r137 (16 untried compiled fast trials checking 0x22750, 0x22c30, 0x24550, 0x146020 and caller 0x23690 all
// MATCH unless noted, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on HEAD, stepping a sample
// pointer in scan 1 alone gives 641 (`2054 B, fr=0x20`, breaks `0x23690` `220`), in scan 2 alone gives 513 (`2025 B`)
// with `distance_sq3f` and 562 (`1988 B`) with `length_sq3f`; `vector3f_assign` on `fallback` alone 419 (`2094 B`);
// shared `closest_distance` reset ahead of `delta` (keeping `first` after `second`) 419 (`2094 B`); `first` ahead of
// `second` with ternary `fraction` 439 (`2088 B`); short-circuit `!second || (fraction = ...) <= 0.0f` tail 425 (`2100 B`);
// `do...while` loops disable 4x unrolling (scan 1 alone 971 at `1724 B` and both scans 1612 at `1088 B`, both breaking
// `0x23690` `204`; scan 2 alone 1092 on HEAD, 1093 on `source->entries`, 1119 on the `0x2c` lead with or without early
// `opposite`); a 3-argument byte-stride inline element getter at all 6 sites with `k,j,i` dot and length-squared gives
// 640 (`2043 B, fr=0x20`, dual scan-2 walkers, `nearest` in memory); on the `0x2c` lead, `offset.n[0..2]` with single-
// diff `k,j,i` distance drops the `offset` home (`562`, `2103 B, fr=0x20`), and short-circuit `!second || ...` keeps
// `fr=0x2c` and 580 insns at 531 (`2136 B, +0x9`, `nearest` still in memory). Body unchanged at 418.
// M3 lane GA r139 (18 untried compiled fast trials with 0x22750, 0x22c30, 0x24550, 0x146020 and caller 0x23690 all
// MATCH throughout, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): double-guard tail
// (`if (opposite == NONE)` copy, `else` null-check `second` then copy) eliminates `xor ebx, ebx` but flips the branch
// to `jne` above the copy: 437 (`2092 B`) on HEAD (436 with early `fraction` and shared `best_distance` reset), 546
// (`2122/2122 B, fr=0x20`) on `source->entries` (547 with early `fraction` and reset), 455 (`2128 B, fr=0x2c`) on the
// `402` lead, and 422 (`2110 B, fr=0x28`) on the `397` lead; statement-by-statement `+=` `k, j, i` dot gives 427
// (`2122/2122 B, fr=0x1c`) with `distance_sq3f` on HEAD and 646 / 635 with `particle_direction_squared_2b(&offset)` on
// `samples` / `source->entries`; loop-local `sample` pointer inside `if (i != nearest)` gives 593 on HEAD, 582 on
// `source->entries` with late `first` (same 582 with a `point3f const &` position reference), and 628 with
// `particle_direction_squared_2b(&offset)`; early-return `count <= 0` fallback alone gives 597 (`2099 B`); direction
// lerp via `vector3d_from_points3d` + `vector3f_add_scaled` and `vector3f_add_scaled(-1.0f)` on `offset` alone both tie
// 418 on HEAD; `point_offset_along_vector(-1.0f)` for `delta` on `source->entries` + early `first` + 2nd-diff
// `particle_direction_squared_2b` reproduces the exact match-only 402 lead (`2124 B, fr=0x2c`, all 5 `offset.i` stores,
// `nearest` off EDI); shared static-inline `k, j, i` dot and squared-length helpers called by both `0x22c30` and
// `0x22cf0` keep `0x22c30` matched and give 635 (`2051 B, fr=0x20`) on `source->entries`. Body unchanged at 418.
// M3 lane 13 r233 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and the caller 0x23690, MATCH each run;
// control 418 at 2094/2122 B, frame 0x1c). Reading: retail's second scan keeps all three delta components in XMM5-7 and
// spills only the offset's i component (the 0x24 home), with the squared length summed k, j, i; ours keeps delta.i in
// XMM6 and reads delta.j and delta.k from their homes, with distance_sq3f's k, i, j sum. Forms on main: the delta's
// members assigned k, j, i 596 (2076 B); the dot test written out in retail's product order (offset.k * delta.k +
// offset.j * delta.j + delta.i * offset.i) 575 (2135 B, frame 0x28); that with the squared length of the offset summed
// k, j, i 646 (2039 B); the offset as three scalar locals with both sums 649 (2039 B); the delta as scalars as well 649
// (2039 B). Body unchanged at 418.
// M3 lane GC r80 (20 compiled untried fast trials + 1 repro across 2 batches with all 5 matched peers/caller 0x22750,
// 0x22c30, 0x24550, 0x146020 and 0x23690 MATCH throughout, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body
// unchanged). Structural SSE breakthrough: marking `function_022c30` `inline` (matching sibling `function_022750`,
// keeping `0x22c30` MATCH) fixes all 5 scan-2 `mulss xmm0, xmm0` squares (`movaps xmm3, xmm2; mulss xmm3, xmm2; mulss
// xmm0, xmm0` instead of `mulss xmm0, xmm3`): on HEAD ties `418` (`2094 B, m00=5`, same with `opposite` renamed ahead
// of `nearest`); on clean `source->entries` drops `549 -> 548` (`2122/2122 B, fr=0x20`, `m00=4`); on the `402` lead
// (`point_offset_along_vector(-1.0f)` + `source->entries` + early `first` + 2nd-diff `particle_direction_squared_2b`,
// repro `402` at `d1=88, d2=60, m00=0, ox=5`) eliminates every remaining SSE diff across all 580 instructions (`402` at
// `2124 B, +0x9, fr=0x2c, d1=78, d2=50, m00=5, ox=5`; same with `opposite` renamed ahead of `nearest`; late `first`
// `548` at `2112 B, fr=0x20, m00=5`). Other untried forms: single-exit `if (count <= 0) ... else if (g_5093f4) ... else
// if (count == 1) ... else` chain `606` on HEAD, `597` on `source->entries`, `587` (`fr=0x2c`) on `sample_pos` +
// `second`-pointer tail; `second = NULL; if (opposite != NONE) second = ...; if (second) { ... } else copy_light_sample` tail
// `439` on HEAD, `635` (`fr=0x20`, with or without `inline` `0x22c30`) on `source->entries` + 1-diff
// `particle_direction_squared_2b(&offset)`, and `408` (`2124 B, fr=0x2c, ox=5`) on the `402` lead; scoping scan 1 in
// its own block ties `418` on HEAD and `549` on `source->entries`; on clean `sample_pos` (`fr=0x2c`, zero `-1.0f`
// casts), explicit retail dot `(offset.k * delta.k + offset.j * delta.j) + delta.i * offset.i` `582` (`2140 B, fr=0x2c`;
// `635` at `fr=0x20` with 1-diff `particle_direction_squared_2b(&offset)`), `sample_pos` before `if (i != nearest)`
// `582`, symmetric `first_pos` for `delta` `554` (`2112 B, fr=0x20`), and `s_light_sample const *sample` +
// `offset.n[0..2]` + `distance_sq3f` `582` (`2140 B, fr=0x2c, +0x9, ox=5`). Left on `402` + `inline` `0x22c30`: only
// `nearest` vs `opposite` integer colouring (`EDI` vs `[esp+0x10]/[esp+0x14]`). Body unchanged at 418.
// M3 lane GA r145 (42 untried compiled fast trials + 1 repro across 3 batches with all 5 matched peers/caller 0x22750,
// 0x22c30, 0x24550, 0x146020 and 0x23690 MATCH throughout, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body
// unchanged): moving `position` first in `0x22cf0` and both `0x23690` call sites (`__stdcall` or default `/Gr`) keeps
// `0x23690` MATCH and ties `418` on HEAD, `402` on the `402` lead, `548` on clean `source->entries`, and `398` below;
// `if (second) { real fraction = ...; ... } else copy_light_sample(first, ...)` gives `416` (`2099 B`) on HEAD (same
// with `inline` `0x22c30`), `408` (`2124 B, fr=0x2c, ox=5`) on the `402` lead, and on `source->entries` + late `first`
// ahead of `second` + second difference `length_sq3f` (or `particle_direction_squared_2b`) reaches `398` (`2124/2122 B,
// +0x9, fr=0x2c, 580/580 insns, al=193, m00=5` with `inline` `0x22c30`, `m00=0` without, spilling `offset.j` at
// `[esp+0x28]` and matching `lea ebp, [eax+ecx]` without any `-1.0f` workaround; held as a patch, NOT kept: match-only
// moved `first` ahead of `second` and second difference vector in body; `second` before `first` gives `561`,
// `distance_sq3f` gives `545`/`546`, `length_sq3f(&offset)` / `particle_direction_squared_2b(&offset)` gives `635`,
// file-local inline point-distance helper gives `540`, `early_first` gives `540`, inline `memcpy` copy gives `537`,
// early-return `count <= 0` gives `583`, direct `delta` gives `610`, explicit retail dot gives `567`, `offset.n[0..2]`
// gives `851`, and `dot3f(&offset, &delta)` / `basis_dot_xzy` / `count == 1` `else` / single loop index / null-init
// `second` / early `opposite` all tie `398`; reused `closest_distance` + early `fraction` gives `399`). Typed BSP
// pointer on HEAD ties `418`; pointer-returning file-local point-difference helper on `offset` or `delta` gives `548`;
// `vector3f_add_scaled(-1.0f)` for `delta` ties `402` (`ox=5`). Body unchanged at 418.
// M3 lane 16 r271 (fast with 0x22750, 0x22c30, 0x24550, 0x146020 and the caller 0x23690, MATCH each run; control
// 418 at 2094/2122 B): the 398 form (scan 2 and the tail on `source->entries`, a second difference vector summed by
// length_sq3f, `if (second) ... else` tail, `inline` on 0x22c30) re-measured 398 (2124 B, frame 0x2c, scan 2 walks
// two sample pointers as retail does); on it, the best-update assignments swapped in both scans 399, `nearest != i`
// 398, one `distance` local shared by both scans 398, both vectors declared together 398, scan 2 skipping the nearest
// sample with `continue` 398; the one-vector form on `source->entries` 635 (2051 B, frame 0x20). The 399 form (samples
// local, second vector, add_scaled delta) re-measured 399 at 2108 B. Reading: the two-pointer scan is what costs
// `nearest` its register (in memory on every `source->entries` form): the allocator ranks it -15 in its first pass
// (+122 referenced, -137 live but unreferenced over 25 blocks), where this body's one-pointer scan leaves it at 24 with
// EDI (its loop-end reload counts +9 where the two-pointer loop end counts -14); a forced-ranking search on the 398
// form (16 single decisions) found nothing better than 397. Body unchanged at 418.
// M3 lane 1 r245 (fast screen with 0x22750, 0x22c30, 0x24550, 0x146020 and the caller 0x23690, MATCH each run; control
// 418 at 2094/2122 B, +0x2, frame 0x1c, aligned 273, masked 262; body unchanged). On the earlier direct-field offset
// form (`offset.i = position->x - samples[i].position.x;` and so on, re-measured 433 at 2122 B, frame 0x28): the
// fields read from `source->entries[i]` with the distance from it too 859 (2366 B, frame 0x30: the entries pointer is
// read again for each component); that with the tail's two samples from `source->entries` 859 (same code); the fields
// from `samples[i]` with the distance from `source->entries[i]` 662 (2210 B, frame 0x20); the fields from
// `source->entries[i]` with the distance from `samples[i]` 857 (2366 B, frame 0x2c); a per-pass `sample` pointer to
// `source->entries[i]` for the fields and the distance 593 (2146 B, frame 0x2c, first difference +0x9, aligned 225:
// retail's two walked pointers and a stored offset field, but the stored field is j at +0x28 where retail stores i at
// +0x24, the i product is still offset-first, and scan 1's nearest index sits in memory where retail has EDI). Retail's
// projection forms the j and k products offset-first and the i product delta-first after the first add, which is how a
// product reads when the offset's i is the one field kept in memory; no form here gives that with the nearest index
// in EDI.
// M3 lane GD r92 (14 untried compiled fast trials + 1 repro with all 5 matched peers/caller 0x22750, 0x22c30, 0x24550,
// 0x146020 and 0x23690 MATCH every run, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on HEAD,
// `scaled_difference3f` + `vector3f_add` direction lerp scores `389` (`2122/2122 B, fr=0x1c`, NOT kept: splits retail's
// fused `subss; mulss; addss; movss` lerp into store+reload padding); `copy_vector` in `copy_light_sample` `571`
// (`2101 B`), `dot_product2d` + `.k` or `dot_product2d_stepwise` + `.k` `593`/`593` (`2076 B`), and `inline 0x22c30`
// with `offset.k * delta.k + dot_product2d` `562` (`2095 B`). With `inline 0x22c30` on `source->entries` forms:
// `dot_product2d` + `length_sq3f(&offset)` `635` (`2051 B`); `scaled_difference3f(..., 1.0f)` `delta` `582` (`2140 B`);
// `vector3d_from_points3d` + `vector3f_negate_ab` `delta` `572` (`2134 B`); on the `398` lead (`source->entries` + late
// `first` + 2nd-diff `length_sq3f` + `if (second) ... else`), `offset.k * delta.k + dot_product2d` `585` (`2142 B`),
// `copy_vector` in `copy_light_sample` `544` (`2131 B`), `scaled_difference3f` + `vector3f_add` lerp `589` (`2156 B`),
// and `sample` local ahead of `if (i != nearest)` `559` (`2109 B`); on the `402` lead (repro `402` at `2124 B, +0x9`),
// `if (count > 1) ... else` `551` (`2126 B`) and `if (g_5093f4)` first `578` (`2122 B`). Body unchanged at 418.
// M3 lane GB r156 (16 compiled untried fast trials + 1 repro across 2 batches with all 5 matched peers/caller
// 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690 MATCH every run, 0 caveats; control 418 at 2094/2122 B, +0x2,
// fr=0x1c; body unchanged): with `inline 0x22c30` (`m00=5`, 0x22c30 MATCH) on HEAD: `count == 1` `if/else`, direct
// `delta` fields, and typed BSP count read each tie `418` (`2094 B, m00=5`), `continue` + early-return `!second` `420`
// (`2103 B`), shared `best_distance` + `fraction = 0.0f` before scan 1 + `if (second) ... else` `421` (`2103 B`),
// nested `if (opposite != NONE)` without `NULL` `second` `425` (`2101 B`), loop-local `sample` pointer + `length_sq3f`
// `646` (`2039 B`), direct `offset` fields + `length_sq3f` `649` (`2039 B`), and `copy_light_sample` taking `long
// order` on HEAD ties `418`. On rebuilt `398` (`2124/2122 B, +0x9, fr=0x2c, 580/580 insns, m00=5, ox=0`): `best_index`
// copy for scan 2 and `vector3f_add_scaled(-1.0f)` on late-`first` `delta` both tie `398` (still spilling `offset.j` at
// `[esp+0x28]` and leaving `nearest` in memory), shared `best_distance` + early `fraction` `399` (`2124 B`), `dot3f(&diff,
// &diff)` `540` (`2122 B, fr=0x20`), `sample` before `if (i != nearest)` `559` (`2109 B, fr=0x20`; with 1-diff
// `length_sq3f(&offset)` `641`), and `vector3f_assign` `offset` `802` (`2322 B, fr=0x30`). Body unchanged at 418.
// M3 lane GB r158 (14 untried compiled fast trials with all 5 matched peers/caller 0x22750, 0x22c30, 0x24550, 0x146020
// and 0x23690 MATCH every run, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): on the `402` +
// `inline 0x22c30` lead (`fr=0x2c, m00=5, ox=5`, 8 trials): component-written `fallback` + `color3f`, `vector3f_assign`
// `fallback` + named `zero`/`one` (both still emit entry `xor eax, eax; cmp ebx, eax`, confirming the zero-CSE comes
// from spilled `nearest = 0` rather than the fallback pushes), `count == 1` `if/else`, and scan-1 swapped update order
// all tie `402` (`2124 B`); `closest_distance` ahead of `nearest` `403` (`2124 B`); late `first` + `if (second) ... else`
// `398` (`2124 B, ox=0`); nested `if (opposite != NONE)` `560` (`2122 B, ox=5`); `if (count <= 0)` fallback first `583`
// (`2122 B, ox=5`). On `398` + `inline 0x22c30` (2 trials): direct `j, k, i` `offset` + 2nd-diff `length_sq3f` `832`
// (`2351 B`); blend-first tail + `closest_distance` first `584` (`2158 B`). On HEAD + `inline 0x22c30` (4 trials):
// `closest_distance` ahead of `nearest` `416` (`2094 B`, -2 under bar, decl order), component `fallback` + `color3f`
// ties `418`, `samples` bound after `delta` `438`, and blend-first tail `378` (`2122 B`, NOT kept: arm swap against
// retail's `<= 0` / `>= 1` / blend order). Body unchanged at 418.
// M3 lane GD r97 (25 compiled untried fast trials across 2 batches with all 5 matched peers/caller 0x22750, 0x22c30,
// 0x24550, 0x146020 and 0x23690 MATCH unless noted, 0 caveats; control 418 at 2094/2122 B, +0x2; body unchanged): on
// HEAD, `dot3f(&offset, &delta)`, `0.0f >= dot3f(&offset, &delta)`, `size_t bytes` in `copy_light_sample`,
// `first + (second - first) * fraction` direction lerp, direct `k,i,j` `delta` + `j,k,i` `offset` + `dot3f(&offset,
// &delta)`, and 2nd-diff `length_sq3f` with `inline 0x22c30` all tie `418` (`2094 B`); 2nd-diff `length_sq3f` without
// `inline 0x22c30` `416` (`2094 B`); early `opposite == NONE` return `423` (`2105 B`); `dword nearest` `431` (`2097
// B`); `first = &samples[nearest]` right after `delta` `439` (`2088 B`); reversed `distance_sq3f(position, &samples[i].position)`
// in scan 2 `541` (`2122 B`); flat early returns `606` (`2082 B`); `samples` hoisted after `count == 1` `623` (`2071 B`,
// breaks `0x23690`); `dot3f(&offset, &delta)` + `length_sq3f(&offset)` `646` (`2039 B`). On `samples` + 2nd-diff
// `length_sq3f` + `if (second) ... else` (match-only 2nd difference vector + moved `first`): `404` (`2108 B`) without
// `inline 0x22c30`, `405` (`2108 B`) with `inline 0x22c30`, `416` (`2103 B`) with early `first`. On `source->entries`
// forms: early `first` before `delta` or dual `nearest` refs with `distance_sq3f` `546` each (`2122 B`); on the `398`
// base (`inline 0x22c30` + 2nd-diff `length_sq3f`), dual `nearest` refs before scan 2 (with `dot3f(&delta, &offset)` or
// `0.0f >= dot3f(&offset, &delta)`) tie `398` (`2124 B, +0x9`), reversed 2nd-diff `577` (`2138 B`), `dword nearest` `586`
// (`2148 B`), single-diff `length_sq3f(&offset)` `635` (`2051 B`), and direct `k,i,j` `delta` + `j,k,i` `offset` `675`
// (`2208 B`, breaks `0x23690`). Body unchanged at 418.
// M3 lane GD r99 (16 untried compiled fast trials + 1 repro checking all 5 matched peers/caller 0x22750, 0x22c30,
// 0x24550, 0x146020 and 0x23690 MATCH every run, 0 caveats; control 418 at 2094/2122 B, +0x2, fr=0x1c; repro of held
// 398 lead 398 at 2124/2122 B, +0x9; body unchanged): reordering `function_022c30` to `(position, first, second)`
// (plain or `inline`) keeps `0x22c30` MATCH and produces identical code on HEAD (`418`), on `398` (`398`), and on
// `source->entries` + 1-diff `length_sq3f` (`635` at `2051 B`); existing `dot3f_kij` (`include/vector_products.h`,
// with `inline 0x22c30`) scores `592` (`2076 B`, either argument order) on HEAD, `635` on `source->entries` + 1-diff
// `length_sq3f`, and ties `398` on the `398` base; reversing Scan 1 to `distance_sq3f(position, &source->entries[i].position)`
// gives `448` (`2094 B`) on HEAD, `404` (`2124 B`) on `398`, and `641` (`2051 B`) on `source->entries` + 1-diff;
// `s_dwords3` direction copy in `copy_light_sample` (`418` HEAD, `398` on `398`) and component-initialized `fallback`
// (`418` HEAD) produce identical code; `offset.n[0..2]` + `inline 0x22c30` gives `562` (`2103 B`) on `source->entries` +
// `length_sq3f` and `433` (`2128 B`) on HEAD + `if (second) ... else`. Body unchanged at 418.
// M3 lane GA r161 (24 untried compiled fast trials + 2 repros across 2 batches checking all 5 matched peers/caller
// 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690 MATCH unless noted, 0 caveats; control 418 at 2094/2122 B, +0x2,
// fr=0x1c; body unchanged): on HEAD (10 trials): reusing `closest_distance` in scan 2, `real fraction = 0.0f` before
// scan 1, both together, `direction->n[c]` lerp loop, `vector3f_assign` direction lerp, and `copy_light_sample` without
// a `bytes` local all tie 418 (`2094 B`); dropping `first` local 439 (`2088 B`); `if (opposite != NONE && (second =
// &samples[opposite]) != NULL)` 440 (`2088 B`); inverted `samples` in scan 1 with `source->entries` in scan 2 760
// (`2286 B, fr=0x2c`); `do...while` scan 2 1092 (`1455 B, fr=0x14`, stops 4x unrolling). On rebuilt `402` + `inline
// 0x22c30` (`2124 B, +0x9, fr=0x2c, 580/580 insns, al=112, mk=32`; 9 trials): reusing `closest_distance`, early
// `fraction`, `if (i == nearest) continue`, outer `i` + reused `closest_distance`, early `opposite`, `copy_light_sample`
// without `bytes`, and `opposite != NONE && (second = ...) != NULL` all tie 402; dropping `first` local gives 661
// (`2008 B, fr=0x24`) or 753 with `if/else` tail (`2323 B`, breaks `0x23690`). On rebuilt `398` + `inline 0x22c30`
// (`2124 B, +0x9, fr=0x2c, al=153, mk=51`; 5 trials): reusing `closest_distance` and `opposite != NONE && (second =
// ...) != NULL` tie 398; dropping `first` (or both `first` and `second`) gives 766/550 (both break `0x23690`);
// `do...while` scan 2 1117 (`1431 B`). Body unchanged at 418.
// M3 lane 16 r276 (reduced-image screen with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH each run;
// control 418 at 2094 B, +0x2, frame 0x1c): the count read as the source record's first member at the bsp's +0x38 (the
// address the caller passes as `source`) 418 (same code); the closest distance declared ahead of `nearest` 416 (a
// declaration order under the bar); the other distance declared ahead of `opposite` 419; `first` declared ahead of
// `second` 439 (2088 B); the upper blend test as `!(fraction < 1.0f)` 425 (2098 B). Body unchanged.
// M3 lane 6 r327 (fast with 0x24550, 0x22750, 0x22c30 MATCH): scan 2 reading `source->entries[i]` with the samples
// local kept for delta, first and second 549 (2122 B, frame 0x20, retail's two walking pointers and spilled pass
// counter, `nearest` in memory); on that, delta through `source->entries[nearest]` with samples named after scan 2 565
// (2111 B), `first` through `source->entries[nearest]` 565 (2111 B), scan 2's distance as length_sq3f(&offset) 628
// (2057 B); the fallback vector through vector3f_assign 419. Body unchanged at 418.
// M3 lane GB r169 (48 compiled untried fast trials across 4 batches with all 5 matched peers/caller 0x22750, 0x22c30,
// 0x24550, 0x146020 and 0x23690 MATCH unless noted, 0 caveats on 0x22cf0; control 418 at 2094/2122 B, +0x2, fr=0x1c;
// body unchanged). Retail caller setup breakthrough: reordering `function_022750` (`0x22750`) to `(first, second, size,
// t, out)` (or `(first, second, size, out, t)`) keeps `0x22750` MATCH, matches all three `0x22750` call setups in
// `0x22cf0` verbatim (`lea edx, [ebp+0x30/0x54]; lea ecx, [ebx+0x30/0x54]; push edx`), and improves sibling caller
// `0x22850` (`84 -> 80` in fast screen): on HEAD gives `417` (`2094 B`, `-1` under bar; `417` at `al=268, m00=5` with
// `inline 0x22c30`, `415` at `2099 B` with `if (second) ... else`); on the held `398` base (`source->entries` + late
// `first` + 2nd-diff `length_sq3f` + `if (second) ... else` + `inline 0x22c30`) reaches `393` (`2124/2122 B, +0x9,
// fr=0x2c, 580/580 insns, al=188, m00=5, ox28=5`; `392` with `nearest` before `count == 1`), making the entire tail
// (`0x232f5..0x234ec`) byte-exact; on the held `402` base (`point_offset_along_vector(-1.0f)` +
// `particle_direction_squared_2b` + `inline 0x22c30`) reaches `397` (`2124/2122 B, +0x9, fr=0x2c, 580/580 insns,
// al=132, m00=5, ox24=5, w2=1`; `403` with `if (second) ... else`; `408` at `2122/2122 B` with `memcpy` written out),
// matching every SSE instruction and the entire tail verbatim (only line-7 `mov ecx, [eax+0x84]` and `nearest` vs
// `opposite` integer colouring remain). Other untried forms: shared 2-caller subtraction helpers in all six component
// orders on the `393` base (`i,j,k` `393`, `j,i,k` `396`, `j,k,i` `389`, `k,j,i` `389`, `i,k,j` `397`, `k,i,j` `396`;
// `j,i,k` on `delta` alone `393`; all break `0x22c30` at `13..16`, diagnostic) keep `fr=0x2c` and spill `offset.j`
// (`+0x28`) or `offset.k` (`+0x2c`), never `offset.i` (`+0x24`), confirming `offset.i`'s `+0` spill requires `delta`'s
// `+0` store to resolve after `offset`'s; `(to, from, out)` subtraction helper `540` (`fr=0x20`); `j,i,k` on 1-diff
// `length_sq3f(&offset)` `635` (`fr=0x20`); shared 2-caller `k,j,i` dot expression (either arg order) or two-stage
// `jk + i` dot tie `398`/`393`, while stepwise `k,j,i` or `j,k,i` dot drop to `540`/`556` (`fr=0x20`, spilling
// `delta.j`); moving `0x22cf0` into the same translation unit as `0x23690` and `0x24550` emits identical code (`393` /
// `418`); marking `distance_sq3f` (`0x24550`) `inline` ties `418`/`398` and breaks `0x1ca690` (`1`), and rewriting
// `0x24550` as `inline` difference plus squared length gives `579`/`549` (`fr=0x20`, breaking `0x1ca690` / `0x24550` /
// `0x19ec40`); on `393`, a 3-arg byte-stride element getter `540` (`fr=0x20`), pre-loop `fraction` + shared best-distance
// reset + pre-`if` sample pointer `560` (`fr=0x20`), `samples`-based direct `delta` (`k,i,j` `589`, `i,j,k` `553`,
// `fr=0x20`), Scan 1 without a `distance` local `760`, combined `&&` with pointer-returning subtraction `393`
// (`0x22c30:10`), short-circuit dot and two-point distance `703` (`fr=0x1c`), writing out `memcpy` directly `537`
// (`fr=0x20`), `if (g_5093f4) ... else if (count == 1) ... else` `578` (`577` on `402`), explicit `__cdecl` with
// `position` first `491` (`0x23690:202`), a loop-local position pointer + direct `offset.j/k/i` `586` (either dot order,
// spills `offset.k`), typed BSP struct count read, non-const parameters, and `inline` on `0x22cf0` all tie `393`;
// `i != count` loops disable 4x unrolling (`1687` both, `1215` Scan 2, `898` Scan 1 with `edi=1, w2=1, 0x23690:220`).
// Body unchanged at 418.
// M3 lane 16 r281 (H2M_FAST with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH each run; control 418 at
// 2094 B): scan 2's offset formed at the loop body's top, ahead of the `i != nearest` test, 665 (2024 B); scan 2's
// distance computed ahead of the dot test inside the skip test 668 (2220 B); `opposite` and `other_distance` declared
// ahead of the samples local and the delta 593 (2095 B); the interpolation chain as `<= 0`, then `< 1` with the blend,
// the second sample's copy last 419 (2102 B); the opposite scan's update storing the index first 418 (same code). Body
// unchanged.
// M3 lane GB r176 (16 untried compiled fast trials + 1 repro across 2 batches checking all 5 matched peers/caller
// 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690 MATCH every run, 0 caveats; control 418 at 2094/2122 B, +0x2,
// fr=0x1c; body unchanged): on HEAD (4), union-member `offset.n[0..2]` dot read with `inline 0x22c30`, dropping
// `__stdcall` (plain fastcall with `0x23690` decl updated), and a file-local force-inline block-element getter for
// `g_4e0344->bsp + 0x38` with `inline 0x22c30` all tie 418 (`2094 B, fr=0x1c`); `first` ahead of `second = NULL` with
// nested `if (opposite != NONE)` fraction setup and single `copy_light_sample(first)` (`inline 0x22c30`) gives 440
// (`2088 B`). On clean `source->entries` + single `offset` + `inline 0x22c30` + `if (second) ... else` (3): reading
// `offset.n[0..2]` in both dot and squared length 633 (`2051 B, fr=0x20, m00=5`), in squared length only 635, and
// reading `delta.n[0..2]` in dot with `length_sq3f(&offset)` 635 (union-member reads on one `offset` do not pin
// `offset.i`). On the rebuilt 393 base (`source->entries` + late `first` + 2nd-diff `length_sq3f` + `if (second) ...
// else` + `inline 0x22c30` + retail `0x22750` order, repro 393 at `2124 B, +0x9, fr=0x2c, m00=5, ox28=5`; 9): `while`
// loops in Scan 1 or Scan 2 tie 393 (`2124 B, fr=0x2c`); `nearest` and `closest_distance` ahead of `count == 1` 394
// (`2124 B, fr=0x2c`); early `first` with `vector3f_negate_ab` `delta` 455 (`2144 B, fr=0x20`); inline `k, i, j`
// Scan 1 dropping `distance_sq3f` 540 (`2122 B, fr=0x20`, showing Scan 1's `distance_sq3f` is what keeps `fr=0x2c`);
// nested `if (opposite != NONE)` fraction setup 548 (`2112 B, fr=0x20`); loop-local `sample` pointer inside
// `if (i != nearest)` 559 (`2109 B, fr=0x20`); `samples` before `delta` used for `second` only 639 (`2196 B,
// fr=0x1c`); `vector3f_negate_ab` on `offset` 800 (`2328 B, fr=0x20`). Body unchanged at 418.
// M3 lane 5 r341 (fast screens with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH each run; control 418
// at 2094/2122 B, +0x2, frame 0x1c against retail's 0x2c, aligned rows 205, register-masked 135): the direction blend
// written first-plus (`first + (second - first) * fraction`) 418 (same code); the fraction set in an if/else with no
// initialiser 418 (same code); the samples pointer declared `const *const` 418 (same code); the single sample passed as
// `&source->entries[0]` 418 (same code); scan 1's update as `if (distance >= closest_distance) continue;` 428 (2094 B).
// Body unchanged.
// M3 lane 16 r287 (fast and plain checks with 0x22750, 0x22c30, 0x24550, 0x146020 and 0x23690, all MATCH): KEPT 418 ->
// 417, the blend 0x22750 declared (first, second, size, t, out), r169's lead: 0x22750 still matches, the three call
// setups here are then retail's (`lea edx, [ebp + ..]; lea ecx, [ebx + ..]; push edx`: the second sample's address is
// formed ahead of the first's push, which the old order (second, size, first, out, t) could not give), and the other
// caller 0x22850 falls by six. Only the three call lines changed in this body.
// M3 lane GB r178 (12 untried compiled fast trials checking all 5 matched peers/caller 0x22750, 0x22c30, 0x24550,
// 0x146020 and 0x23690 MATCH every run, 0 caveats; control 417 at 2094/2122 B, +0x2, fr=0x1c; body unchanged): with
// `inline` on `function_022c30`, negated `if (!second) copy_light_sample(first, ...); else { ... }` tail (with `first`
// ahead of `second`) scores `420` (`2107 B, fr=0x1c`) on HEAD (same `420` with single-exit `if (count == 1) ... else`,
// reused `closest_distance`, and early `fraction = 0.0f`), `542` at exact `2122/2122 B` (`fr=0x20`) on `source->entries`
// with `distance_sq3f` (identical `542` with early `first`, with single-exit + reused `closest_distance`, or keeping
// `samples` for `delta`/tail), `630` (`2055 B, fr=0x20`) on `source->entries` with `length_sq3f(&offset)` (identical
// `630` with `sample` ahead of `if (i != nearest)`, early `first`, or single-exit + reused `closest_distance`), and
// `447` (`2128 B, +0x9, fr=0x2c`) on the held `393` base (identical `447` with single-exit + reused `closest_distance`);
// changing `copy_light_sample` to plain `inline` (without `__forceinline`) leaves it out of line at `826` (`1869 B,
// fr=0x1c`). Body unchanged at 417.
// M3 lane GB r182 (20 untried compiled fast trials + 2 base repros checking all 5 matched peers/caller 0x22750,
// 0x22c30, 0x24550, 0x146020 and 0x23690 MATCH every run, 0 caveats; control 417 at 2094/2122 B, +0x2, fr=0x1c,
// al=267, mk=253; body unchanged): on clean HEAD (8 trials): reading `g_4e0344` through `byte *bsp = *(byte **)((byte
// *)g_4e0344 + 0x84)`, `memcpy(direction, &sample->direction, sizeof(vector3f))` in `copy_light_sample`, 36-byte
// struct assignment in the `g_5093f4` override branch, and `void *entries` on `s_light_sample_source` all tie `417`
// (`2094 B, fr=0x1c`, identical code); `inline` `__stdcall` and `inline` `__cdecl` on `function_022c30` both keep
// `0x22c30` MATCH, fix all 5 scan-2 `mulss xmm0, xmm0` squares (`mk 253 -> 81`), and tie `417` (`2094 B`);
// `function_022c30(position, first, second)` (`inline`) + `byte *bsp` + `if (second) ... else` gives `415` (`2099 B,
// mk=91`, -2 under bar); `if (dot3f(&delta, &offset) > 0.0f) continue;` with `inline 0x22c30` gives `432` (`2099 B,
// mk=103`). On the rebuilt `393` (`source->entries` + late `first` + 2nd-diff `length_sq3f` + `if (second) ... else` +
// `inline 0x22c30`, repro `393` at `2124 B, +0x9, fr=0x2c, al=134, mk=75, m00=5, ox28=5`; 5 trials): `void *entries`
// ties `393`; reused `best_distance` + early `fraction = 0.0f` + `second = NULL; if (opposite != NONE) second = ...`
// gives `394` (`2124 B, al=131, mk=71`); scan-1 `if (distance >= closest_distance) continue;` gives `394` (`2124 B,
// al=144, mk=80`); scan-2 `dot > 0.0f` `continue` gives `547` (`2133 B`); all three scan-2 guards inverted to `continue`
// gives `544` (`2122/2122 B`). On the rebuilt `397` (`point_offset_along_vector(-1.0f)` + early `first` + 2nd-diff
// `particle_direction_squared_2b` + `inline 0x22c30`, repro `397` at `2124 B, +0x9, fr=0x2c, al=74, mk=46, m00=5,
// ox24=5`, all SSE insns and tail exact, only `mov ecx, [eax+0x84]` and `nearest` vs `opposite` integer colouring left;
// 7 trials): `byte *bsp`, `function_022c30(position, first, second)` + `memcpy` direction, and `s_tag_array` at
// `g_4e0344 + 0x80` + member-assigned `fallback` all tie `397` (`al=74, mk=46`); scan-1 `distance >= closest_distance`
// `continue` `398` (`al=84, mk=51`); reused `best_distance` + early `fraction = 0.0f` + `second = NULL; if (opposite !=
// NONE)` + `if (second) ... else` `401` (`al=146, mk=80`); `vector3d_from_points3d` + `vector3f_add_scaled` direction
// lerp `414` (`al=90, mk=54`); scan-2 `dot > 0.0f` `continue` `539` (`2133 B`). Body unchanged at 417.
// M3 lane GB r187 (28 untried compiled fast trials across 3 batches checking all 5 matched peers/caller 0x22750,
// 0x22c30, 0x24550, 0x146020 and 0x23690 MATCH unless noted, 0 caveats; control 417 at 2094/2122 B, +0x2, fr=0x1c;
// body unchanged): moving `position` first in the `__stdcall` parameter list (matching retail `0x23690`'s `push esi;
// mov edx, eax` call setup; both caller sites updated) keeps all 5 peers MATCH and ties `417` on HEAD, `397` on the
// `397` base (`point_offset_along_vector(-1.0f)` + early `first` + 2nd-diff `particle_direction_squared_2b` + `inline
// 0x22c30`), and `548` with late `first`. On clean HEAD (`inline 0x22c30`): aggregate-initialized `delta` (`417`),
// aggregate-initialized `delta` and `offset` (`417`), a plain-inline BSP count getter (`417`), and reading the count
// through a `long const *` BSP view (`417`) all tie HEAD; aggregate `delta` and `offset` + `particle_direction_squared_2b`
// scores `649` (`2039 B`); `nearest = 0` declared ahead of `count == 1` (`&source->entries[nearest]`) scores `460`. On
// the rebuilt `397` base (`2124 B, +0x9, fr=0x2c, al=74, mk=44, ox24=5, m00=5`): `nearest = 0` ahead of `count == 1`
// reaches `396` (`2124 B, +0x9, fr=0x2c`, NOT kept: match-only); `if (count == 1) ... else`, scan-1 or scan-2 sample
// and position pointer locals, combined scan-2 distance assignment, and `samples` for `second` only all tie `397`;
// scan-1 `!(distance >= closest_distance)` scores `398`; early-return `if (count <= 0)` and `if (g_5093f4)` scores
// `586` (`2106 B`); dual `nearest` references ahead of scan 2 (`548`), late `first` after scan 2 (`548`, `549` with
// reused distance and early `fraction`), and aggregate `delta` (`548`) drop to `fr=0x20` (`782` at `fr=0x30` with
// aggregate `offset`); late `first` + `if (second) ... else` scores `393` (`2124 B, fr=0x2c, ox24=0`); `samples` in
// scan 1 with `source->entries` in scan 2 suppresses the entry zero-register hoist (`test ebx, ebx`), puts `nearest`
// in `edi` (`xor edi, edi`), and makes all 141 scan-2 unrolled and 161 tail instructions byte-exact (`576` at `2099 B,
// fr=0x30`, breaking `0x23690` via `ret 0x14`; `537` at exact `2122/2122 B, fr=0x2c, al=81, mk=96`, all 5 peers MATCH
// when `source` is kept on stack via a diagnostic address read, NOT kept). Body unchanged at 417.
// M3 lane GB r189 (12 valid untried compiled fast trials checking all 6 matched peers/caller 0x22750, 0x22c30, 0x24550,
// 0x146020, 0x23690 and 0x226d0 MATCH every run, 0 caveats; control 417 at 2094/2122 B, +0x2, fr=0x1c; body unchanged):
// on clean HEAD with `inline` on `function_022c30` (4 trials): reading `count` through `s_0226d0_block` ties `417`
// (`2094 B, fr=0x1c`); reusing `closest_distance` with early `fraction = 0.0f` and `if (second) ... else` scores `421`
// (`2103 B, fr=0x1c`), and adding a pre-guard `sample` local with single-difference `particle_direction_squared_2b`
// scores `530` (`2023 B, fr=0x1c`); `if (count != 1) ... else` scores `591` (`2100 B, fr=0x1c`). On the `397`/`399`
// held leads with `inline` on `function_022c30` (8 trials): `samples` after scan 1 (`399` updated for retail `0x22750`
// order and `inline 0x22c30`) scores `400` (`2108 B, fr=0x28, al=73, edi=1`, all 5 `offset.i` stores and `mulss xmm0,
// xmm0` exact, still 1 scan-2 pointer; same `400` with `first` from `source->entries` and `samples` for scan 2 +
// `second`); `samples` for `first` + `second` with `source->entries` in scan 2, `color3f` local in the fallback, and
// swapped `dot3f(&offset, &delta)` all tie `397` (`2124 B, fr=0x2c, al=75, edi=0`); `if (count != 1) ... else` `551`
// (`2126 B, fr=0x2c`); flat `if/else if` entry chain `586` (`2106 B, fr=0x2c`); inline `(j, k, i)` dot + 1-diff
// `particle_direction_squared_2b` `635` (`2051 B, fr=0x20`). Body unchanged at 417.
// M3 lane GB r193 (12 genuinely untried compiled fast trials checking all 6 matched peers/caller 0x22750, 0x22c30,
// 0x24550, 0x146020, 0x23690 and 0x226d0 MATCH unless noted, 0 caveats; control 417 at 2094/2122 B, +0x2, fr=0x1c;
// body unchanged): on clean HEAD with `inline` on `function_022c30` (3 trials): single-diff
// `particle_direction_squared_2b(&offset)` with `dot3f(&delta, &offset)` `646` (`2039 B, fr=0x1c`) on `samples` and
// `635` (`2051 B, fr=0x20`) on `source->entries` with early `first`; `if (count > 1) ... else` + `real_point3d_set`
// fallback `591` (`2100 B, fr=0x1c`). On the `397` structural base (`point_offset_along_vector(-1.0f)` from early
// `first` + `source->entries` + 2nd-diff `particle_direction_squared_2b` + `inline 0x22c30`; 9 trials):
// `real_point3d_set` fallback, outer `long i` shared by both scans, scan-2 `if (i == nearest) continue;` with `samples`
// for `first` + `second`, and a scan-1 `sample` pointer local all tie `397` (`2124/2122 B, +0x9, fr=0x2c, ret=0x18,
// edi=0, ox24=5, m00=5`); expanding `copy_light_sample` inline at all three sites (removing `__forceinline`) `408`
// (`2122/2122 B, +0x9, fr=0x2c, edi=0, ox24=5, m00=5`); `if (count > 1) ... else` `551` (`2126 B, +0x9, fr=0x2c`);
// binding `samples = source->entries` before scan 1 (keeping `source->entries` in `first`, `delta`, scan 2 and
// `second`) still promotes `source` to a register at `576` (`2099 B, fr=0x30, ret=0x14, edi=1`, breaks `0x23690`);
// splitting scan 2's two reads between `samples` and `source->entries` drops to `fr=0x20` (`661` at `2209 B` with
// `samples` on `offset`, `633` at `2200 B` with `samples` on the 2nd diff). Body unchanged at 417.
// M3 lane GB r195 (14 untried compiled fast trials checking all 6 matched peers/caller 0x22750, 0x22c30, 0x24550,
// 0x146020, 0x23690 and 0x226d0 MATCH every run, 0 caveats; control 417 at 2094/2122 B, +0x2, fr=0x1c; body
// unchanged): on HEAD with `inline` on `function_022c30` (8 trials): 2nd-diff `particle_direction_squared_2b` on
// `samples` (`al=111`) and `s_tag_array` at `g_4e0344 + 0x80` (`al=156`) tie `417` (`2094 B, fr=0x1c, edi=1,
// m00=5`); Scan 1 inline `k,i,j` distance `437` (`2094 B, edi=1`); swapped `distance_sq3f(position, ...)` in both
// scans `561` (`2128 B, fr=0x18, edi=0`); separate `order * order` count in `copy_light_sample` `579` (`2094 B`);
// `if (g_5093f4)` first `590` (`2083 B`); 1-diff inline `k,j,i` (`m00=5`) or `length_sq3f` (`m00=0`) on `samples`
// `646` each (`2039 B, edi=0`). On the `397`/`393` structural bases with `inline 0x22c30` (6 trials): `s_tag_array`
// ties `397` (`2124 B, fr=0x2c, edi=0, ox24=5`); swapped update order in both scans `398` (`2124 B, fr=0x2c`);
// swapped `distance_sq3f(position, ...)` `403` (`2124 B, fr=0x2c`); late `first` with 2 or 3 tail `nearest`
// references drops to `fr=0x20`/`0x24` (`548` at `2112 B`, `720` at `2263 B`, `672` on `393` at `2219 B`, `edi=0`).
// Body unchanged at 417.
// M3 lane GA r196 (26 untried compiled fast trials plus 2 controls across 2 batches checking all 6 matched peers/caller
// 0x22750, 0x22c30, 0x24550, 0x146020, 0x23690 and 0x226d0 MATCH unless noted, 0 caveats; control 417 at 2094/2122 B,
// +0x2, fr=0x1c, edi=1; body unchanged): on main, `if (second) { ... } else copy_light_sample(first, ...)` scores
// `415` (`2099 B, fr=0x1c, edi=1`, -2 under keep bar, NOT kept); moving `position` to first parameter in both
// `0x22cf0` and its caller `0x23690` (matching `0x23690`'s retail argument setup, `0x23690` stays MATCH) ties `417`
// (`2094 B, fr=0x1c, edi=1`); `dot3f_kij` + 2nd-diff `particle_direction_squared_2b` `589` (`2076 B, fr=0x1c`);
// changing `copy_light_sample` from `__forceinline` to plain `static inline` outlines it at `826` (`1869 B, fr=0x1c`).
// On the `397` structural base (`point_offset_along_vector(-1.0f)` + `source->entries` + 2nd-diff `k,j,i` distance +
// `inline function_022c30`; controls without/with `inline function_022c30` both `397` at `2124/2122 B, +0x9, fr=0x2c,
// edi=0, ox24=5`, `m00=0`/`5`): combining `delta` from `source->entries[nearest]` and `first = &source->entries[nearest]`
// with `if (second) ... else` scores `393` (`2124 B, fr=0x2c, edi=0, ox24=0, m00=5`, matching retail's dual `nearest`
// indexing and `lea ebp, [eax + ecx]` verbatim; NOT kept: relies on match-only `397` base), and ties `393` with
// `position` first (`0x23690` MATCH), `dot3f(&offset, &delta)`, `particle_direction_squared_2b` or `dot3f_kij` (`824`
// at `1872 B, fr=0x20` with plain `static inline copy_light_sample`). Also on `397`: scan-1 `while`, local renames,
// and `position` first (`0x23690` MATCH) tie `397`; `if (second) ... else` scores `403` (`402` with `nearest` declared
// before `count == 1`); `vector3d_from_points3d` delta, dual `nearest` (`point_offset_along_vector` or
// `vector3d_from_points3d`), and `opposite` ahead of `delta` drop to `fr=0x20` at `555` (`2112 B`, `556` with
// `dot3f_kij`, `592` at `2080 B` with inline `k,i,j` delta); explicit `((j*j+k*k)+i*i)` dot `571` (`2110 B, fr=0x2c`);
// `dword` loop/nearest index `588` (`2148 B, fr=0x2c`); plain `static inline copy_light_sample` `798` (`1897 B,
// fr=0x2c`); `do/while` on scan 1 `951` (`1743 B, fr=0x30`, breaks `0x23690` `204`) and both scans `1647` (`1054 B,
// fr=0x14`, breaks `0x23690` `204`). Body unchanged at 417.
// @retail 0x22cf0
void __stdcall function_22cf0(s_light_sample_source const *source, real *red, real *green, real *blue, byte order,
    vector3f *direction, point3f const *position)
{
    long count = *(long *)((byte *)g_4e0344->bsp + 0x38);
    if (count > 0)
    {
        if (!g_5093f4)
        {
            if (count == 1)
            {
                copy_light_sample(source->entries, order, red, green, blue, direction);
                return;
            }
            long nearest = 0;
            real closest_distance = 1048576.0f;
            for (long i = 0; i < count; ++i)
            {
                real distance = distance_sq3f(&source->entries[i].position, position);
                if (distance < closest_distance)
                {
                    closest_distance = distance;
                    nearest = i;
                }
            }
            s_light_sample const *samples = source->entries;
            vector3f delta;
            vector3d_from_points3d(&samples[nearest].position, position, &delta);
            long opposite = NONE;
            real other_distance = 1048576.0f;
            for (long i = 0; i < count; ++i)
            {
                if (i != nearest)
                {
                    vector3f offset;
                    vector3d_from_points3d(&samples[i].position, position, &offset);
                    if (dot3f(&delta, &offset) <= 0.0f)
                    {
                        real distance = distance_sq3f(&samples[i].position, position);
                        if (distance < other_distance)
                        {
                            other_distance = distance;
                            opposite = i;
                        }
                    }
                }
            }
            s_light_sample const *second = opposite != NONE ? &samples[opposite] : NULL;
            s_light_sample const *first = &samples[nearest];
            real fraction = 0.0f;
            if (second)
                fraction = function_022c30(&first->position, position, &second->position);
            if (fraction <= 0.0f)
                copy_light_sample(first, order, red, green, blue, direction);
            else if (fraction >= 1.0f)
                copy_light_sample(second, order, red, green, blue, direction);
            else
            {
                function_022750(first->red, second->red, order, fraction, red);
                function_022750(first->green, second->green, order, fraction, green);
                function_022750(first->blue, second->blue, order, fraction, blue);
                direction->i = (second->direction.i - first->direction.i) * fraction + first->direction.i;
                direction->j = (second->direction.j - first->direction.j) * fraction + first->direction.j;
                direction->k = (second->direction.k - first->direction.k) * fraction + first->direction.k;
            }
        }
        else
        {
            memcpy(red, g_4b8940, sizeof(g_4b8940));
            memcpy(green, g_4b8964, sizeof(g_4b8964));
            memcpy(blue, g_4b8988, sizeof(g_4b8988));
        }
    }
    else
    {
        vector3f fallback = { 0.0f, 0.0f, -1.0f };
        spherical_harmonics_evaluate_directional_light(&fallback, order, 0.0f, 1.0f, 0.0f, red, green, blue);
    }
}

real g_4b8494;
long g_467130;
long g_4858b4;
extern long g_484dc0[4];
dword *function_1c290(real value);
void function_0496a0(void);
void function_049740(void);

// @retail 0x445d0
void function_445d0(void)
{
	if (!(fabs(g_4b8494 - 1.0f) < 0.0001f))
	{
		D3DDevice_SetStipple(function_1c290(1.0f));
		g_4b8494 = 1.0f;
	}
	switch (g_467130)
	{
	case 3:
		D3DDevice_SetPalette(0, g_484dbc);
		g_484dc0[0] = NONE;
		break;
	case 10:
		function_0496a0();
		break;
	case 11:
		function_049740();
		break;
	case 16: goto reset;
	case 17: goto reset;
	}
reset:
	g_467130 = 0;
	g_4858b4 = NONE;
}

long g_4b6298;
bool g_4b6294;

__declspec(noinline) void function_1ef70(void);

// @retail 0x1ee60
void function_1ee60(long primitive)
{
	if (g_4b6298 != primitive)
	{
		function_1ef70();
		D3DDevice_SetRenderState(D3DRS_LINEWIDTH, 0x3f800000);
		switch (primitive)
		{
		case 1: D3DDevice::Begin(D3DPT_LINELIST); break;
		case 2: D3DDevice::Begin(D3DPT_LINESTRIP); break;
		case 3: D3DDevice::Begin(D3DPT_TRIANGLELIST); break;
		case 4: D3DDevice::Begin(D3DPT_QUADLIST); break;
		default: __assume(0);
		}
		g_4b6298 = primitive;
	}
}

// @retail 0x1ee50
void function_1ee50(void)
{
	function_1ef70();
	g_4b6294 = false;
}

// @retail 0x1ef70
void function_1ef70(void)
{
	if (g_4b6298)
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
		g_4b6298 = 0;
	}
}

struct s_189a0_stage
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

// @retail 0x189a0
void function_189a0(byte const *state, word const *range)
{
	word const *const *range_reference = &range;
	byte *definition = *(byte **)(state + 0x20);
	s_189a0_stage *entry = *(s_189a0_stage **)(definition + 0x1c) + (**range_reference & 0x1ff);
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

// @retail 0x39780
bool function_39780(bool alternate)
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

struct s_1ed70_point
{
    short x, y;
};

// @retail 0x1ed70
void function_1ed70(color4f const *color, s_1ed70_point const *points, short count)
{
    s_1ed70_point const *const *points_reference = &points;
    short const *count_reference = &count;
    short vertex_count = *count_reference;
    dword packed = pack_color4f(color);
    function_1ee60(2);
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
        s_1ed70_point const *point = *points_reference;
        long remaining = (word)vertex_count;
        do
        {
            D3DDevice_SetVertexData2s(0, point->x, point->y);
            ++point;
        }
        while (--remaining);
    }
    function_1ef70();
}

// @retail 0x1ba00
void function_1ba00(byte *state)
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
void function_1c590(s_shader_cache *state, long tag, long index);
void __stdcall function_1c710(void *state);

// @retail 0x246a0
bool __stdcall function_246a0(void *context)
{
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x1010101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    function_0222d0(D3DRS_ZWRITEENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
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
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    g_484f68.PSCombinerCount = 0x1001;
    g_484f68.PSConstant0[0] = 0xff4c961c;
    g_484f68.PSRGBInputs[0] = 0x1080000;
    g_484f68.PSRGBOutputs[0] = 0x20c0;
    g_484f68.PSFinalCombinerInputsABCD = 0xc;
    g_484f68.PSFinalCombinerInputsEFG = 0x2000;
    D3DDevice_SetPixelShaderProgram(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}

typedef long (__stdcall *visibility_draw_callback)(s_slot *slot, byte *data);
bool function_0bfe60(dword const *flags, long bit);

// @retail 0x20bb0
void __stdcall function_20bb0(long player, dword mask, long const *indices, long count, bool query, visibility_draw_callback draw)
{
    long frame = (long)g_485aa0;
    if (g_51f408 && g_5234b0 == frame && g_5234c4 != NONE && g_5234c4 == player)
    {
        long set = frame % 3;
        if (!indices)
            count = g_51f40c.count;
        for (long i = 0; i < count; ++i)
        {
            long index = indices ? indices[i] : i;
            s_slot *slot = &g_51f40c.slots[index];
            if (slot->valid && player == slot->b && (mask & (1 << slot->c)))
            {
                if (query)
                {
                    long test = index * 3 + set;
                    HRESULT status = S_OK;
                    if (function_0bfe60(g_51f40c.bitsets[set], index))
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
                        dword *bitset = g_51f40c.bitsets[set];
                        bitset[index >> 5] |= 1 << (index & 31);
                    }
                }
                else
                    draw(slot, slot->data);
            }
        }
    }
}


long __stdcall function_3bf20(s_slot *slot, byte *data);
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// @retail 0x3c270
bool __stdcall function_3c270(dword value)
{
    s_slot_key key;
    memset(&key, 0, sizeof(key));
    long player = g_4b9ed4;
    key.a = 0;
    key.b = player;
    key.c = 5;
    key.d = 0;
    key.e = 0;
    long index = function_0209b0(&key, &value, 4);
    if (index != NONE)
    {
        bool valid = false;
        bool available;
        if (g_51f408)
        {
            /* the frame counter is read before the slot is looked at */
            long counter = (long)g_485aa0;
            _ReadWriteBarrier();
            s_slot *slot = &g_51f40c.slots[index];
            if (slot->valid)
            {
                long frame = (counter + 1) % 3;
                key.amount = PIN(slot->f * g_5234c8, 0.0f, 1.0f);
                valid = true;
                available = (g_51f40c.bitsets[frame][index >> 5] & (1 << (index & 31))) == 0;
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
        function_20bb0(player, 0x20, &index, 1, true, function_3bf20);
        if (valid && !available && !(key.amount > 0.0f)) return false;
        return true;
    }
    return false;
}

void function_015b70(void);
void function_1e1c0(void);
void function_36ab0(void);

// @retail 0x226a0
void function_226a0(void)
{
    function_015b70();
    function_1e1c0();
    function_36ab0();
}

extern long g_4858b8;
void function_14f60(short stage, short index);
bool function_1ccf0(D3DPIXELSHADERDEF const *program);
void __stdcall function_34a90(long target, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real distortion, real scale,
    long count, bool full_surface, bool viewport_textures);

// @retail 0x22070
void __stdcall function_22070(real strength, real exponent)
{
    strength = strength > 0.0f ? PIN(pow(strength > 1.0f ? 1.0f : strength,
        exponent > 0.0f ? exponent : 0.0f), 0.0f, 1.0f) : 0.0f;
    if (strength > 0.0f)
    {
        function_14f60(0, 18);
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
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11001;
        real alpha_scale = 255.0f;
        long alpha = 0;
        __asm
        {
            fld strength
            fld alpha_scale
            fmulp st(1), st(0)
            fistp alpha
            shl alpha, 24
        }
        g_484f68.PSFinalCombinerConstant0 = (dword)alpha;
        g_484f68.PSFinalCombinerInputsABCD = 0x8110000;
        g_484f68.PSFinalCombinerInputsEFG = 0x1100;
        function_1ccf0(&g_484f68);
        function_34a90(g_4858b8, 7, 0x1010101, false, false,
            1.0f, 0.0f, 1.0f, 1, false, false);
    }
}

typedef bool (__stdcall *t_211a0_vertex)(long, real const *, real const *, real *, long);
void function_34d90(long target, real const *weights, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real low, real high,
    bool full_surface, t_211a0_vertex vertex);
void __stdcall function_351a0(long texture, long target);

PRIVATE __forceinline void configure_filter_textures(long const &source)
{
    for (long stage = 0; stage < 4; ++stage)
    {
        function_14f60(stage, (short)source);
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

// score 4 (was 4): the source and pass-count incoming registers are reversed. Pass-count snapshot 4;
// const pass parameter 4; output snapshot 4; aggregate weights 4; pretested while 4; nested output tests 4;
// alternate/configure/radius order 33; scoped favor-size 139.
// @retail 0x21360
long function_21360(long count, long source, real radius, real low, real high, long target,
    long alternate, long output, bool configure, bool full_surface, real scale)
{
    real current_radius = radius * 0.01666f;
    if (alternate == NONE)
        alternate = source;
    if (configure)
        function_020f30(scale, 0.0f);
    for (long pass = 0; pass < count; ++pass)
    {
        real weights[4];
        weights[0] = current_radius;
        weights[1] = current_radius * 0.33f;
        weights[2] = current_radius * -0.33f;
        weights[3] = 0.0f - current_radius;
        configure_filter_textures(source);
        function_34d90(target, weights, 10, 0x1010101, false, false,
            1.0f, low, high, full_surface, NULL);
        source = target;
        target = alternate;
        alternate = source;
        current_radius *= 2.0f;
    }
    /* Copy the final pass to the requested output buffer. */
    if (output != NONE && output != source)
    {
        function_351a0(source, output);
        source = output;
    }
    return source;
}

// @retail 0x211a0
long function_211a0(long source, real passes, real distortion, real falloff,
    long target, long alternate, long output, long configure, long full_surface,
    real scale, real offset)
{
    (void)&output;
    real pass = 0.0f;
    if (alternate == NONE)
        alternate = source;
    if ((byte)configure)
        function_020f30(scale, offset);
    if (passes > 0.0f)
    {
        real growth = (1.0f - falloff) + falloff * 2.0f;
        do
        {
            real fraction = PIN(passes - pass, 0.0f, 1.0f);
            if (fraction > 0.0f)
            {
                configure_filter_textures(source);
                /* callers pass full_surface as a bool in its dword slot;
                   0x34a90 gets that bool as it is */
                function_34a90(target, 10, 0x1010101, false, false,
                    1.0f, fraction * distortion, 1.0f, 4, *(bool const *)&full_surface, false);
                source = target;
                target = alternate;
                alternate = source;
            }
            distortion *= growth;
            pass += 1.0f;
        } while (pass < passes);
    }
    /* Copy the final pass to the requested output buffer. */
    if (output != NONE && output != source)
    {
        function_351a0(source, output);
        source = output;
    }
    return source;
}

// @retail 0x222a0
void function_222a0(void)
{
    function_211a0(10, 2.0f, 2.0f, 0.5f, 11, NONE, 10, 1, 1, 0.0f, 0.0f);
}

void function_15780(long stage, long mode);
dword __cdecl function_131fc0(real alpha);

PRIVATE __forceinline void configure_filter_copy(void)
{
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    g_484f68.PSCombinerCount = 0x11001;
    g_484f68.PSFinalCombinerInputsABCD = 8;
    g_484f68.PSFinalCombinerInputsEFG = 0x1800;
    function_1ccf0(&g_484f68);
}

// @retail 0x21a80
void __stdcall function_21a80(real first, real second, real depth)
{
    if (first > 0.0f || second > 0.0f)
    {
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSFinalCombinerInputsEFG = 0x2000;
        g_484f68.PSCombinerCount = 0x11001;
        D3DDevice_SetPixelShaderProgram(&g_484f68);
        function_34a90(18, 10, 0x1000000, true, false, 0.0f - depth,
            0.0f, 1.0f, 0, false, false);
        if (first > 0.0f)
        {
            function_14f60(0, 18);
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
            function_34a90(5, 10, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
            long filtered = function_211a0(5, first, 1.0f, 0.0f, 6, NONE, NONE, 1, 0, 0.0f, 0.0f);
            real amount = PIN(pow(first > 1.0f ? 1.0f : first, 0.33f), 0.0f, 1.0f);
            function_14f60(0, (short)filtered);
            function_15780(0, 4);
#pragma inline_depth(0)
            if (amount < 1.0f)
            {
                function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
                function_0222d0(D3DRS_SRCBLEND, D3DBLEND_CONSTANTALPHA);
                function_0222d0(D3DRS_DESTBLEND, D3DBLEND_INVCONSTANTALPHA);
                function_0222d0(D3DRS_BLENDCOLOR, function_131fc0(amount));
                function_0222d0(D3DRS_BLENDOP, D3DBLENDOP_ADD);
            }
            else function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
            configure_filter_copy();
            function_34a90(18, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
        }
        if (second > 0.0f)
        {
            function_14f60(0, (short)g_4858b8);
            function_15780(0, 4);
            configure_filter_copy();
            function_34a90(5, 10, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
            long filtered = function_211a0(5, second, 1.0f, 0.0f, 6, NONE, NONE, 1, 0, 0.0f, 0.0f);
            real amount = PIN(pow(second > 1.0f ? 1.0f : second, 0.33f), 0.0f, 1.0f);
            function_14f60(0, (short)filtered);
            function_15780(0, 4);
#pragma inline_depth(0)
            if (amount < 1.0f)
            {
                function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
                function_0222d0(D3DRS_SRCBLEND, D3DBLEND_CONSTANTALPHA);
                function_0222d0(D3DRS_DESTBLEND, D3DBLEND_INVCONSTANTALPHA);
                function_0222d0(D3DRS_BLENDCOLOR, function_131fc0(amount));
                function_0222d0(D3DRS_BLENDOP, D3DBLENDOP_ADD);
            }
            else function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
            configure_filter_copy();
            function_34a90(g_4858b8, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
        }
        function_14f60(0, 18);
        function_15780(0, 3);
        configure_filter_copy();
        function_34a90(0, 7, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
    }
}

struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;
bool g_485a74;
void function_14bc0(short index, short element, bool use_depth);

// @retail 0x214f0
void __stdcall function_214f0(real passes, real distortion, real strength, real falloff,
    real scale, bool blend, bool preserve)
{
    real first_factor, second_factor, alpha;
    color4f color;
    first_factor = 1.0f;
    second_factor = 0.4f;
    if (g_510c50 && ((byte *)g_510c50)[5])
    {
        s_5093e4 *state = g_5093e4;
        if (state->flag1)
        {
            state->flag0 = false;
            state->flag1 = false;
            state->value4 = -1.0f;
            state->value8 = -1.0f;
            state->valuec = -1.0f;
            state->value10 = -1.0f;
            state->value14 = -1.0f;
            state->flag18 = true;
            state->flag19 = false;
            state->value1c = -1.0f;
            state->value20 = -1.0f;
            state->flag1a = false;
        }
        else if (state->flag0)
        {
            if (state->value4 != -1.0f) passes = state->value4;
            if (state->value8 != -1.0f) distortion = state->value8;
            if (state->valuec != -1.0f) strength = state->valuec;
            if (state->value10 != -1.0f) falloff = state->value10;
            if (state->value14 != -1.0f) scale = state->value14;
            blend = state->flag18;
            preserve = state->flag19;
            if (state->value1c != -1.0f) first_factor = state->value1c;
            if (state->value20 != -1.0f) second_factor = state->value20;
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
        configure_filter_textures(g_4858b8);
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 0x8421;
        g_484f68.PSCombinerCount = 0x11004;
        g_484f68.PSAlphaInputs[0] = 0x18201920;
        g_484f68.PSAlphaOutputs[0] = 0x30c00;
        g_484f68.PSAlphaInputs[1] = 0x1a201b20;
        g_484f68.PSAlphaOutputs[1] = 0x30d00;
        g_484f68.PSAlphaInputs[2] = 0x1c201d20;
        g_484f68.PSAlphaOutputs[2] = 0x30c00;
        g_484f68.PSRGBInputs[0] = 0x8200920;
        g_484f68.PSRGBOutputs[0] = 0x30c00;
        g_484f68.PSRGBInputs[1] = 0xa200b20;
        g_484f68.PSRGBOutputs[1] = 0x30d00;
        g_484f68.PSRGBInputs[2] = 0xc200d20;
        g_484f68.PSRGBOutputs[2] = 0x30c00;
        color.alpha = 0.125f;
        color.red = distortion;
        color.green = distortion;
        color.blue = distortion;
        g_484f68.PSConstant0[3] = pack_color4f(&color);
        g_484f68.PSRGBInputs[3] = 0xc200140;
        g_484f68.PSRGBOutputs[3] = 0x20d00;
        g_484f68.PSAlphaInputs[3] = 0x1c110000;
        g_484f68.PSAlphaOutputs[3] = 0x10d00;
        // Retail clears the alpha conversion slot before rounding.
        alpha = 0.0f;
        real alpha_scale = 255.0f;
        long &packed = *(long *)&distortion;
        packed = 0;
        __asm
        {
            fld alpha
            fld alpha_scale
            fmulp st(1), st(0)
            fistp distortion
            shl distortion, 24
        }
        g_484f68.PSFinalCombinerConstant0 = (dword)packed;
        g_484f68.PSFinalCombinerInputsABCD = ((g_485a74 ? 0x1c : 0) << 24) | 0xf000d;
        g_484f68.PSFinalCombinerInputsEFG = ((g_485a74 ? 0x1d : 0) | 0xc1100) << 8;
        function_1ccf0(&g_484f68);
        function_34a90(7, 10, 0x1010101, false, false, 1.0f, 0.5f, 1.0f, 4, false, false);
        long filtered = function_211a0(7, passes, 1.0f, falloff, 8, NONE, NONE, 1, 0, scale, second_factor);
        function_14f60(0, (short)filtered);
        function_15780(0, 4);
#pragma inline_depth(0)
        function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
        function_0222d0(D3DRS_SRCBLEND, blend ? 0x307 : 1);
        function_0222d0(D3DRS_DESTBLEND, !preserve);
        function_0222d0(D3DRS_BLENDOP, 0x8006);
#pragma inline_depth(255)
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11001;
        color.alpha = first_factor;
        color.red = strength;
        color.green = strength;
        color.blue = strength;
        g_484f68.PSConstant0[0] = pack_color4f(&color);
        g_484f68.PSRGBOutputs[0] = 0x10c00;
        g_484f68.PSFinalCombinerInputsABCD = 0xc;
        g_484f68.PSRGBInputs[0] = (g_485a74 ? 0x11 : 0) | 0x8011800;
        function_1ccf0(&g_484f68);
        function_34a90(g_4858b8, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
        if (g_4858b4 != NONE)
            function_14bc0((short)g_4858b4, 0, true);
        else
            function_14bc0((short)g_4858b8, 0, true);
    }
}
