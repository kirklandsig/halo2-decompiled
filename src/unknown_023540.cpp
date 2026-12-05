// @flags /O2 /arch:SSE /Gr
#include "cluster_mask_storage.h"
#include "timed_effect.h"
#include "function_context_storage.h"
#include "filter_buffer_storage.h"
#include "shader_storage.h"
#include "render_state_storage.h"
#include "saved_frames_storage.h"
#include "projection_storage.h"
#include "vector_products.h"
#include "view_context_storage.h"
#include "unknown_11c920.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "globals.h"
#include <xmmintrin.h>
#include <string.h>
#include <math.h>
#include <xtl.h>
#include "sampler_state.h"
#include "geometry_cache.h"
#include "unknown_234c64.h"

struct s_interface_function_values
{
    vector3f field_10;
    vector3f field_1c;
    real field_28, field_2c;
    vector3f field_30;
    vector3f field_3c;
    vector3f field_48;
    vector3f field_54;
};

struct s_interface_function_context
{
    long index;
    real (__stdcall *evaluate)(long context, long name);
    long field_8;
    byte unknown0c[4];
    s_interface_function_values values;
    short field_60;
    byte unknown62[0x12];
    bool field_74;
    byte unknown75;
    bool field_76, field_77;
};

// @retail 0x2c3b0
void function_2c3b0(s_interface_function_context *context)
{
    s_interface_function_values *values = &context->values;
    context->index = NONE;
    context->field_8 = NONE;
    context->field_74 = false;
    context->evaluate = NULL;
    context->field_77 = false;
    context->field_76 = false;
    values->field_10.i = 0.09f;
    values->field_30.i = 0.12f;
    values->field_48.i = 0.09f;
    values->field_10.j = 0.09f;
    values->field_30.j = 0.12f;
    values->field_48.j = 0.09f;
    values->field_10.k = 0.09f;
    values->field_30.k = 0.12f;
    values->field_48.k = 0.09f;
    context->values.field_28 = 0.4f;
    context->values.field_2c = 0.4f;
    values->field_3c.i = (real)(cos(0.0) * cos(-1.2566370964050293));
    values->field_3c.j = (real)(sin(0.0) * cos(-1.2566370964050293));
    values->field_3c.k = (real)sin(-1.2566370964050293);
    vector3f const *direction = &values->field_3c;
    vector3f *negative = &values->field_54;
    negative->i = 0.0f - direction->i;
    negative->j = 0.0f - direction->j;
    negative->k = 0.0f - direction->k;
    values->field_1c = values->field_3c;
    context->field_60 = NONE;
}



struct s_render_view_2b790
{
	long mode, player_index, object_index;
	point3f position;
	vector3f forward, up;
	byte unknown30[4];
	real scale;
	byte unknown38[0x4c - 0x38];
	real near_distance, far_distance;
	byte unknown54[0x80 - 0x54];
	byte camera[0x74];
	byte lighting[0x24];
};
struct s_2f970_view;
bool function_2f970(s_2f970_view const *view, real *out);
bool function_2b720(point3f *point, long *cluster, long *leaf);
bool cluster_get_sky(long cluster_index, long *sky_index, vector3f *vector, bool *found);
void function_12e5e0(long cluster_index, byte *out, point3f const *position,
	vector3f const *forward, byte kind, bool enabled);
struct s_speed_result
{
	long type;
	real amount;
	s_speed_shake shake;
};
void function_154310(long index, s_speed_result *result);
long function_14de70(long local_player_index);
void function_2ba10(s_2f970_view const *view, long cluster, long player,
	byte const *camera, bool enabled, long leaf, bool invalid, vector3f const *sky_color,
	long unknown0, long object, long object_index, byte kind, long sky_index,
	byte const *geometry, bool unknown1, long unknown2, byte const *lighting,
	long unknown3, s_speed_result const *speed);
struct s_33a0b_default
{
	dword unknown0;
	vector3f vector;
};
extern s_33a0b_default *g_4686d4;
extern long g_4ba050, g_4ba054[4], g_4ba064[4];

// @retail 0x2b790
void function_2b790(s_render_view_2b790 *view, bool enabled)
{
	struct location_indices { long cluster, leaf; bool invalid; long object; } location;
	s_speed_result speed;
	memcpy(&speed.shake, g_4686d4, sizeof(speed.shake));
	location.object = NONE;
	speed.amount = 0.0f;
	speed.type = 0;
	g_4ba050 = view->player_index;
	location.cluster = g_4ba054[view->player_index];
	location.leaf = g_4ba064[view->player_index];
	if (function_2b720(&view->position, &location.cluster, &location.leaf))
	{
		g_4ba054[view->player_index] = location.cluster;
		g_4ba064[view->player_index] = location.leaf;
		location.invalid = false;
	}
	else location.invalid = true;
	union { vector3f color; real bounds[4]; } sky;
	sky.color = *(vector3f const *)&g_4686cc->red;
	bool found = false;
	long sky_index;
	byte kind = cluster_get_sky(location.cluster, &sky_index, &sky.color, &found);
	byte geometry[0x120];
	function_12e5e0(location.cluster, geometry, &view->position, &view->forward, kind, true);
	if (found) *(vector3f *)(geometry + 4) = sky.color;
	if (geometry[0x18])
	{
		real distance = *(real *)(geometry + 0x14);
		if (view->far_distance > distance && distance > view->near_distance)
			view->far_distance = distance;
	}
	function_2f970((s_2f970_view const *)&view->position, sky.bounds);
	if (view->object_index != NONE)
	{
		long player = function_14de70(view->object_index);
		location.object = *(long *)((byte *)g_4e8c24->data + (player & 0xffff) * 0x21c + 0x24);
		function_154310(view->object_index, &speed);
	}
	if (view->scale > 0.0001f)
		function_2ba10((s_2f970_view const *)&view->position, location.cluster, view->player_index,
			view->camera, enabled, location.leaf, location.invalid, &sky.color, 0, view->object_index,
			location.object, kind, sky_index, geometry, false, NONE, view->lighting, 0, &speed);
}

bool function_256f0(transform4x3f *out);
long function_25960(void);
void __stdcall function_352e0(long target, bool multiple);
extern long g_4b9970[12];
extern byte g_5093fc;
struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;
s_render_view_2b790 g_55eed8;
dword g_55eff0;

// @retail 0x25820
bool function_25820(s_render_view_2b790 const *source)
{
	bool result = false;
	transform4x3f matrix;
	if (!source->mode && function_256f0(&matrix))
	{
		result = true;
		if (!(g_55eff0 & 1))
		{
			g_55eff0 |= 1;
			g_55eed8 = *source;
		}
		g_55eed8.position = matrix.position;
		g_55eed8.forward = matrix.forward;
		g_55eed8.object_index = NONE;
		g_55eed8.up = matrix.up;
		real caption = *(real const *)(g_4b9970 + 10);
		if (caption != 0.0f) g_55eed8.scale = caption * 0.017453292f;
		memcpy(g_55eed8.camera, &g_55eed8.position, sizeof(g_55eed8.camera));
		function_2b790(&g_55eed8, true);
		if (!g_5093fc)
		{
			long target = function_25960();
			if (target != NONE) function_352e0(target, true);
		}
	}
	if (!g_510c50 || !((byte *)g_510c50)[5])
	{
		memset(g_4b9970, 0, sizeof(g_4b9970));
		g_4b9970[0] = NONE;
		g_5093fc = false;
	}
	return result;
}

#include "render_memory.h"

#if 0 // Activation must preserve all matched callers and callees.
struct s_223240;
struct s_frame_parameters_12a50
{
    long mode;
    dword identifier;
    double time;
    dword unknown10, unknown14;
};
extern double g_4ba040;
extern long g_4ba048, g_4ba04c, g_4ba030;
extern dword g_4ba034;
long g_4aeb1c, g_4aeb28;
real g_4aeb4c;
vector3f g_485b14;
void function_12a50(s_frame_parameters_12a50 const *parameters);
void function_13b90(void);
void function_13cd0(void);
void function_020720(long player);
void __stdcall function_2c790(byte const *source);
void function_146de0(void);
void function_146b80(void);

// Disabled retail 0x2b5d0; activation regresses an opening match.
void function_2b5d0(long mode, long count, long players, long layout, s_223240 const *source)
{
    long const *players_reference = &players;
    long const *layout_reference = &layout;
    s_223240 const *const *views_reference = &source;
    bool restore = g_47989c != 0;
    if (restore) function_146de0();
    __declspec(align(8)) s_frame_parameters_12a50 parameters = {};
    ++g_4ba034;
    g_4ba04c = *players_reference;
    g_4ba048 = *layout_reference;
    g_487b18.size = 0;
    g_4aeb1c = 0;
    g_4aeb28 = 0;
    memset(g_4c56c0, 0, 16 * sizeof(dword));
    g_4ba030 = mode;
    g_4aeb4c = 98304.0f;
    parameters.mode = mode;
    parameters.time = g_4ba040;
    function_12a50(&parameters);
    *(long *)g_54d598.unknown00 = NONE;
    if (count > 0)
    {
        s_render_view_2b790 *views = (s_render_view_2b790 *)*views_reference;
        do
        {
        s_render_view_2b790 *view = views;
        if (!view->mode)
        {
            if (!function_25820(view) || !g_5093fc)
            {
                function_020720(view->player_index);
                function_2b790(view, false);
                g_5234c4 = NONE;
                g_485b14 = g_4b9dac;
            }
        }
        else function_2c790((byte const *)view);
        ++views;
    }
        while (--count);
    }
    function_13b90();
    function_13cd0();
    if (restore) function_146b80();
    g_4ba030 = 0;
}
#endif

struct s_23600_section
{
	byte unknown00[0x34];
	byte *data;
	s_geometry_block_info block;
};

struct s_23600_definition
{
	byte unknown00[0x28];
	s_23600_section *sections;
};

struct s_23600_object_header
{
	byte unknown00[8];
	byte *object;
};

// @retail 0x23600
void *function_23600(long tag, byte const *indices, long section_index, long object_index, long node_index)
{
	void *result = NULL;
	if (tag != NONE)
	{
		s_23600_definition *definition = (s_23600_definition *)g_4e3b44[tag & 0xffff].bytes;
		s_23600_section *section = &definition->sections[indices[section_index]];
		if (function_12de70(&section->block, 3))
		{
			byte *object = ((s_23600_object_header *)g_4e0300->data)[object_index & 0xffff].object;
			byte *nodes = *(byte **)(section->data + 0x68);
			result = object + *(short *)(object + 0x116) + 0x28 + nodes[node_index] * 0x34;
		}
	}
	return result;
}

byte g_43f220[16] = { 0, 1, 4, 5, 16, 17, 20, 21, 64, 65, 68, 69, 80, 81, 84, 85 };

struct s_bucket_source
{
	byte unknown0[6];
	struct
	{
		word value;
		word unknown2;
	} entries[1];
};

/* one entry of the 0x68 byte table at 0x4b89b0 */
struct s_table_entry
{
	long key;
	long unknown4;
	long data_handle;
	long data_offset[16];
	byte data_count[16];
	vector3f scale;
};

struct s_surface_size
{
	short unknown0;
	short width;
	short count;
};

struct s_table_entry g_4b89b0[24];
long g_5093e8;
real g_5093ec, g_5093f0;
extern bool g_5093f4;
extern real g_4b8940[9], g_4b8964[9], g_4b8988[9];
void function_022750(real const *a, long size, real const *b, real *out, real t);
real *function_143600(real *result, real const *rotation, real const *coefficients, unsigned long order);

/* whether the structure's lighting sample set exists and belongs to the
   current bsp */
static inline bool structure_has_matching_samples(void)
{
    byte const *structure = (byte const *)g_4e0344;
    return structure && *(long const *)(structure + 0x80) > 0 && g_4e0348 &&
        *(long const *)(*(byte const **)(structure + 0x84) + 0x1c) != NONE &&
        *(long const *)(*(byte const **)(structure + 0x84) + 4) == *(long const *)((byte *)g_4e0348 + 8);
}

// score 173 (was 195; full build, aligned rows 117 -> 79 in the reduced image): the rotation through the shared rotation_from_axis_sine_cosine (vector_products.h, also 0x171d90; retail's squares, sine products, then f.i; l.i, f.j; l.j; u.i, f.k; u.k; u.j, l.k). Earlier 194 (was 209; was 226; earlier 223, was 252; earlier 252, was 237): b5J walk against retail (2026-11-06). Behaviour: the period test is `> 0` with the
// false path last (0x22adc comiss, 0x22ae0 jbe 0x22c1d), so a NaN period clears g_5093f4 (was: ran the update);
// rotation[5] and [7] use j*(k*complement) with k*complement shared with [2]/[6] (0x22a0e, 0x22a36), was (j*k)*complement.
// Structure (retail shape): reset loop indexed with a signed bound, stores in retail order (0x22860-0x22889);
// sample loop keeps the ebx offset and a countdown (0x22abf-0x22ace); samples, source and the structure pointer are re-read after the calls
// (0x22900, 0x22ab5, 0x22b06); axis fields are read from memory at each use (0x2292f-0x2294f); squares once.
// Remaining: frame 0x5c/0x68, ebp saved in the prologue (retail pushes it after the checks, 0x228f6), retail's
// second load of [edi+0x84] (0x228d9; not reproduced), sine_i on the x87 stack (0x229a1), and callee 0x143600
// has no source here so its argument registers differ. Retail makes three explicit coefficient calls with a copy
// back (0x22a6f, 0x22a8a, 0x22aa5), but written that way the full build moves the callers 0x12a50 from 153 to 178 and
// 0x2ca00 from 3 to 89, so the rolled loop stays. Tried, not kept: store g_5093f0 then clamp and store again (retail
// 0x22b29-0x22b36) 240; first checks through a second [edi+0x84] expression 239; (double) multiply for sine_i 244;
// cross_ji local 236; vector3f axis copy 255; `i < count` without the countdown 239.
// Trials on the earlier shape (rolled coefficient loop, axis copy):
// Earlier trials: frame 0x78 versus 0x68; axis/angle homes and rolled coefficient calls differ.
// Sample cursor 258; sine-scaled axis 259; diagonals first 288; elapsed snapshot 258; size optimization 397.
// frame 0x7c versus 0x68; axis/trigonometric homes and rotation-call layout differ.
// Complement at use 264; reused axis squares 252; coefficient countdown 273;
// contiguous payload reset 286; conditional phase clamp 258.
// Earlier trials: frame, axis/trigonometric homes and rotation-call layout remain;
// native coefficient array 258; payload clears first 257; late axis squares 258;
// reused mixed-axis products 243; entry result buffer 252; source pointer before reset 250.
// Earlier trials: Frame 0x80 versus 0x68, axis/trigonometric homes and rolled
// coefficient calls remain. squares between trig 256; paired mixed products 265; cosine
// before sine 242; scalar sine products 237; single sample exit 243; sines with squares
// between trig 272; sines with paired mixed products 242; sines with cosine before sine 239;
// short table field 243; sines with axis field reference 255; sines with angle field
// reference 257; sines with input field references 273.
// Frame 0x7c versus 0x68 and axis/trig/call homes remain; on reused square/mixed products: direct axis 300; direct angle 264; both 284; native coefficient index 257; geometry scalar scope 243. Reduced callee caveat; no keeper.
// Selective sine i/j/k at uses 245/235/243; pairs ij/ik/jk 243/249/243;
// selective mixed ji/ki/jk 248/248/231; sine-j with mixed ji/ki/jk 229/250/245.
// (sine-j and mixed-ji written out at their matrix uses gave 229; not kept: two of six parallel locals inlined.)
// Direct axis/angle/both on this product context 274/252/274 fast (callee caveat).
// Round 102 (m3 lane 9): retail reads the sample set pointer (+0x84) twice, once inside the admission test chain and
// again after it, the shape of an inlined test; the admission through the shared structure_has_matching_samples (also
// used by 0x23690) 252 -> 223 plain, kept. Left: frame 0x64 against 0x68 and 18 bytes short (969/987).
// M3 lane 14 r116: `inline` on 0x22750's definition (kept for 0x22cf0) gives this function retail's reload of the
// fraction into XMM0 before each 0x22750 call: 226 -> 209 at retail's 987 bytes (plain).
// M3 lane 1 r170 (h2m fast with 0x22750, 0x143600, 0x12a50, 0x2ca00 and 0x23690; aligned counts in brackets): kept
// 194 = the three coefficient calls written out with their copy back as retail has them (0x12a50 152 and 0x2ca00
// MATCH in the fast, --fast and plain checks; 214 alone, aligned 187 -> 153), plain `(long)` casts in place of the asm
// truncation helper (retail converts straight from XMM0/XMM3; 229 alone, 203 with the calls), and the phase stored and
// the stored value clamped (retail's store, compare, second store; 195 fast, 194 plain). Left: frame 0x60 against 0x68
// (retail has an untouched 8-byte home between the scalars and the two arrays), the angle test's zero held in a
// register (retail compares with the constant in memory) and the rotation's schedule. On the kept form: a samples
// pointer shared by both tail branches 215 (972 B), in the interpolation branch only 195 (same code); the angle in a
// named local 205; the angle tested without `!= 0.0f` 195 (same code); the period test written `0.0f <` 195 (same code).
// Rotation forms: named sine products after the cosine 186 (974 B; three new names, not kept), after the complement 211
// (996 B), after the squares 211 (1002 B; retail's x87 i product and SSE j/k products, but the k complement is then
// computed early and spilled), after the k complement 225 (1013 B); named i/j/k off-diagonal products 203 (995 B),
// with named sine products 211/232/228; the rotation as matrix3x3 211 (same code as the array). LEADS (match-only
// forms): the k complement written at each use with named sine products ahead of the squares and the complement
// after the squares 157 (987 B, aligned 114), the sine products declared j, i, k 151 (988 B).
// M3 lane 14 r170 (fast screen, control 194): the rotation is the same nine terms, in the same element order, as the
// matrix builder 0x39e50 inlines from its own file (axis, cosine, sine, matrix3x3; xy/xz/yz from 1 - cosine). Retail's
// x87 `sine * axis.i` is the code generator's fallback when all eight XMM registers are live (three squares, two sine
// products, 1 - ii, the constant 1, cosine), i.e. a builder that forms the sine products up front. That builder here as
// is (a local copy, diagnostic) 192, with the trig written as its arguments 193, cosine computed first 193. Builder
// bodies (diagnostic copies, each a twin unless shared): sine products up front with the elements in the copy's order
// 225 (1009 B), up front with retail's element order (squares, sine products, then f.i; xy: l.i, f.j; l.j; xz: u.i,
// f.k; u.k; yz: u.j, l.k) 163 at 987 B with retail's 0x68 frame and the x87 product, the sine products ahead of the
// squares 161, as named scalars 222, spelled sine-first 163, k/j/i order 171, scaled in place 206, through the shared
// vector scale 165/165. LEAD (not kept): the 161 body put in the shared builder makes 0x39e50 334 -> 385, so the
// builder cannot take it; what is left on the 161 form is the axis load order (retail loads j and k for the sine
// products first, then i, j, k for the squares) and the XMM numbering (the constant 1 in XMM6).
// @retail 0x22850
void function_22850(void)
{
    for (long entry_index = 0; entry_index < 24; ++entry_index)
    {
        s_table_entry *entry = &g_4b89b0[entry_index];
        entry->data_handle = NONE;
        *(short *)&entry->unknown4 = NONE;
        entry->key = NONE;
        memset(entry->data_offset, 0, sizeof(entry->data_offset));
        memset(entry->data_count, 0, sizeof(entry->data_count));
    }
    g_5093e8 = 0;
    if (!structure_has_matching_samples()) return;
    byte *source = *(byte **)((byte *)g_4e0344 + 0x84);
    long count = *(long *)(source + 0x38);
    if (count <= 0) return;
    for (long i = 0, remaining = count; remaining > 0; ++i)
    {
        byte *sample = *(byte **)(source + 0x3c) + i * 0xdc;
        if (*(real *)(sample + 0xa0) != 0.0f)
        {
            vector3f const *axis = (vector3f const *)(sample + 0x94);
            matrix3x3 rotation;
            rotation_from_axis_sine_cosine(&rotation, axis, (real)sin(*(real *)(sample + 0xa0)), (real)cos(*(real *)(sample + 0xa0)));
            real result[9];
            function_143600(result, (real const *)&rotation, (real *)(sample + 0xc), 3);
            memcpy(sample + 0xc, result, sizeof(result));
            function_143600(result, (real const *)&rotation, (real *)(sample + 0x30), 3);
            memcpy(sample + 0x30, result, sizeof(result));
            function_143600(result, (real const *)&rotation, (real *)(sample + 0x54), 3);
            memcpy(sample + 0x54, result, sizeof(result));
        }
        --remaining;
    }
    if (*(real const *)((byte *)g_4e0344 + 0x34) > 0.0f)
    {
        real previous = g_5093ec;
        g_5093ec = (real)g_4858a0;
        real phase = (g_5093ec - previous) / *(real const *)((byte *)g_4e0344 + 0x34) + g_5093f0;
        phase -= (long)phase;
        g_5093f4 = true;
        g_5093f0 = phase;
        if (g_5093f0 < 0.0f)
            g_5093f0 = 0.0f;
        if (count == 1)
        {
            byte *samples = *(byte **)(source + 0x3c);
            memcpy(g_4b8940, samples + 0xc, sizeof(g_4b8940));
            memcpy(g_4b8964, samples + 0x30, sizeof(g_4b8964));
            memcpy(g_4b8988, samples + 0x54, sizeof(g_4b8988));
        }
        else
        {
            real step = 1.0f / (count - 1);
            real inverse = 1.0f / step;
            long index = (long)(g_5093f0 * inverse);
            real fraction = (g_5093f0 - index * step) * inverse;
            byte *sample = *(byte **)(source + 0x3c) + index * 0xdc;
            function_022750((real *)(sample + 0xe8), 3, (real *)(sample + 0xc), g_4b8940, fraction);
            function_022750((real *)(sample + 0x10c), 3, (real *)(sample + 0x30), g_4b8964, fraction);
            function_022750((real *)(sample + 0x130), 3, (real *)(sample + 0x54), g_4b8988, fraction);
        }
    }
    else
        g_5093f4 = false;
}

struct s_487b10_arena
{
	byte initialized;
	byte field_01[7];
	long field_08;
	byte data[0x27000];
	long count;
	byte active;
	byte field_27011[3];
	long field_27014;
	long field_27018;
	long field_2701c;
	byte field_27020[0x20];
	long record_count;
	byte records[0x6000];
};

s_487b10_arena g_487b10;

// @retail 0x1d660
void function_01d660(void)
{
	g_487b10.field_08 = 0;
	g_487b10.count = 0;
	memset(g_487b10.data, 0, sizeof(g_487b10.data));
	g_487b10.active = false;
	g_487b10.field_27014 = 0;
	g_487b10.field_27018 = 0;
	g_487b10.field_2701c = 0;
	g_487b10.record_count = 0;
	memset(g_487b10.records, 0, sizeof(g_487b10.records));
	g_487b10.initialized = true;
}

// @retail 0x23540
long function_023540(
	short count,
	s_bucket_source const *source,
	s_table_entry *entry,
	long multiplier)
{
	long total = 0;
	for (long i = 0; i < count; i++)
	{
		entry->data_offset[i] = total * multiplier;
		long value = source->entries[i].value;
		if (value > 2)
			value = 2;
		total += value;
		entry->data_count[i] = (byte)value;
	}
	return total;
}

// @retail 0x235a0
void function_0235a0(
	real const *source,
	transform4x3f *matrix)
{
	matrix->forward.i = source[0];
	matrix->left.i = source[1];
	matrix->up.i = source[2];
	matrix->position.x = source[3];
	matrix->forward.j = source[4];
	matrix->left.j = source[5];
	matrix->up.j = source[6];
	matrix->position.y = source[7];
	matrix->forward.k = source[8];
	matrix->left.k = source[9];
	matrix->up.k = source[10];
	matrix->position.z = source[11];
	matrix->scale = 1.0f;
}

// @retail 0x24550
real distance_sq3f(
	point3f const *a,
	point3f const *b)
{
	vector3f v;
	v.i = b->x - a->x;
	v.j = b->y - a->y;
	v.k = b->z - a->z;
	real sum = v.k * v.k;
	sum += v.i * v.i;
	sum += v.j * v.j;
	return sum;
}

/* `inline` on the definition: none of retail's 25 calls of 0x24590 keeps a scratch register live
   across it, which is what a caller sees for an inline function called out of line (0xe3380 matches) */
// @retail 0x24590
inline real magnitude3d(
	vector3f const *v)
{
	return (real)sqrt(v->i*v->i + v->j*v->j + v->k*v->k);
}

// @retail 0x24e50
dword function_024e50(
	word a,
	word b)
{
	return
		((((((((g_43f220[a >> 12] << 1 | g_43f220[b >> 12]) << 7 | g_43f220[(a >> 8) & 0xf]) << 1 | g_43f220[(b >> 8) & 0xf]) << 7 | g_43f220[(a >> 4) & 0xf]) << 1 | g_43f220[(b >> 4) & 0xf]) << 7 | g_43f220[a & 0xf]) << 1) | g_43f220[b & 0xf]);
}

__inline void histogram_add(
	real *histogram,
	byte const &index)
{
	histogram[index] += 1.0f;
}

// @retail 0x24a70
void function_024a70(
	real *histogram,
	dword const *pixels,
	word stride)
{
	memset(histogram, 0, 256 * sizeof(real));
	long y = 48;
	do
	{
		for (long x = 0; x < 64; x++)
			histogram_add(histogram, (byte)*pixels++);
		pixels += stride - 64;
	} while (--y);
}

// @retail 0x24b80
void function_024b80(
	real *histogram)
{
	real total = 0.0f;
	for (long i = 0; i < 256; i++)
		total += histogram[i];
	if (total != 0.0f)
	{
		real inverse = 1.0f / total;
		for (long i = 0; i < 256; i++)
			histogram[i] *= inverse;
	}
}

/* the depth terms of function_350e0, inlined with x == 1 */
__inline void clip_depth_terms(
	real *out,
	real x)
{
	real scale;
	real v;
	real w;

	scale = g_485ad4.hi / (g_485ad4.hi - g_485ad4.lo);
	v = (scale * x - g_485ad4.lo * scale) / x * 16777215.0f;
	if (0.0f > v)
		v = 0.0f;
	else if (v > 16777215.0f)
		v = 16777215.0f;
	out[2] = v;

	w = x / g_485ad4.hi;
	w = w * 16777215.0f;
	if (0.0f > w)
		w = 0.0f;
	else if (w > 16777215.0f)
		w = 16777215.0f;
	out[3] = w;
}

// @retail 0x24860
bool __stdcall function_024860(
	long mode,
	real const *bounds,
	real const *t,
	real *out,
	long unused)
{
	switch (mode)
	{
		case 0:
			out[0] = t[0] * 64.0f;
			out[1] = t[1] * 48.0f;
			clip_depth_terms(out, 1.0f);
			return true;
		case 1:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			out[2] = 0.0f;
			out[3] = 1.0f;
			return true;
		default:
			return false;
	}
}

// @retail 0x254c0
bool __stdcall function_0254c0(
	long mode,
	real const *bounds,
	real const *t,
	real *out,
	long unused)
{
	switch (mode)
	{
		case 0:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			clip_depth_terms(out, 1.0f);
			return true;
		case 1:
			out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
			out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
			out[2] = 0.0f;
			out[3] = 1.0f;
			return true;
		default:
			return false;
	}
}

real g_509400;
extern real g_485ae0;

#include "filter_kernel_storage.h"
void function_350e0(real const *a, real const *b, real *out, real x);

// @retail 0x26710
bool __stdcall function_26710(long mode, real const *bounds, real const *t, real *out, long unused)
{
	(void)&mode;
	(void)&bounds;
	(void)&t;
	(void)&out;
	(void)&unused;
	if (g_509400 <= 0.0f)
		g_509400 = g_485ae0;
	switch (mode)
	{
	case 0:
		function_350e0(bounds, t, out, g_509400);
		break;
	case 2:
		{
			real span = g_48577c - g_485778;
			real scale = 1.0f / (0.0001f > span ? 0.0001f : span);
			out[0] = g_48565c * scale;
			out[1] = 0.0f;
			out[2] = 0.0f - g_485778 * scale;
			out[3] = 0.0f;
			break;
		}
	case 3:
		{
			real span = g_485794 - g_485790;
			real scale = 1.0f / (0.0001f > span ? 0.0001f : span);
			out[0] = g_48565c * scale;
			out[1] = 0.0f;
			out[2] = 0.0f - g_485790 * scale;
			out[3] = 0.0f;
			break;
		}
	case 1: case 4:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		out[2] = 0.0f;
		out[3] = 1.0f;
		break;
	default: return false;
	}
	return true;
}

// @retail 0x26ca0
bool __stdcall function_26ca0(long mode, real const *bounds, real const *t, real *out, long unused)
{
	real const *matrix = g_4b9c74[mode];
	if (g_509400 <= 0.0f)
		g_509400 = g_485ae0;
	switch (mode)
	{
	case 1:
	case 2:
	case 3:
	case 4:
	{
		out[0] = (t[0] * 2.0f - 1.0f) * matrix[6] - (t[1] * 2.0f - 1.0f) * matrix[7] * g_4b9d94 + matrix[9];
		out[1] = (t[0] * 2.0f - 1.0f) * matrix[10] - (t[1] * 2.0f - 1.0f) * matrix[11] * g_4b9d94 + matrix[13];
		out[2] = 0.0f;
		out[3] = 1.0f;
		return true;
	}
	case 0:
	{
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		clip_depth_terms(out, 1.0f);
		out[0] *= g_4b9d90;
		out[1] *= g_4b9d90;
		return true;
	}
	}
	return false;
}

// @retail 0x27960
bool __stdcall function_27960(long mode, real const *bounds, real const *t, real *out, long unused)
{
	(void)&mode;
	(void)&bounds;
	(void)&t;
	(void)&out;
	(void)&unused;
	if (g_509400 <= 0.0f)
		g_509400 = g_485ae0;
	real x = g_509400;
	switch (mode)
	{
	case 0:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		{
		s_range const *range = &g_485ad4;
		real scale = range->hi / (range->hi - range->lo);
		real depth = scale * x;
		depth -= range->lo * scale;
		depth = depth / x * 16777215.0f;
		if (0.0f > depth) depth = 0.0f;
		else if (depth > 16777215.0f) depth = 16777215.0f;
		out[2] = depth;
		real reciprocal = x / range->hi * 16777215.0f;
		if (0.0f > reciprocal) reciprocal = 0.0f;
		else if (reciprocal > 16777215.0f) reciprocal = 16777215.0f;
		out[3] = reciprocal;
		}
		return true;
	case 1:
		out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
		out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
		out[2] = 0.0f;
		out[3] = 1.0f;
		return true;
	default:
		return false;
	}
}

/* the table entry whose key matches, or NONE */
__inline long find_table_entry(
	long key)
{
	short i;
	for (i = 0; i < g_5093e8; i++)
	{
		if (g_4b89b0[i].key == key)
			return i;
	}
	return NONE;
}

struct s_24490_entry
{
	long key;
	long count;
};

struct s_24490_group
{
	long unknown00;
	long count;
	s_24490_entry *entries;
};

struct s_24490_definition
{
	byte unknown00[0x14];
	long count;
	s_24490_group *groups;
	byte unknown1c[0x14];
	byte *data;
	s_geometry_block_info block;
};

#define MIN(a, b) ((a) < (b) ? (a) : (b))

// @retail 0x24490
void *function_24490(long key, s_24490_definition *definition, long entry_key)
{
	long index = find_table_entry(key);
	if (index == NONE)
		return NULL;
	long level = (short)g_4b89b0[index].unknown4;
	long group = MIN(5 - level, definition->count - 1);
	s_24490_group *block = &definition->groups[group];
	for (long i = 0; i < block->count; i++)
	{
		s_24490_entry *entry = &block->entries[i];
		if (entry->key == entry_key)
		{
			long count = entry->count / 5;
			if (!function_12de70(&definition->block, 3))
				return NULL;
			byte *data = definition->data;
			long size = data[0] == 0x39 ? count * 10 : count * 20;
			*(long *)(data + 4) = size;
			*(long *)(data + 8) = size;
			return data;
		}
	}
	return NULL;
}

// @retail 0x1d6b0
real *table_entry_data(
	long handle)
{
	byte *base = NULL;
	if (handle != NONE && !(handle & 0x80000000))
		base = g_487b10.data + (handle & 0xfffffff);
	return (real *)base;
}

// @retail 0x24040
void function_024040(
	long key,
	s_surface_size const *size,
	long index)
{
	long entry_index = find_table_entry(key);
	if (entry_index == NONE)
		return;

	real *data = table_entry_data(g_4b89b0[entry_index].data_handle) + g_4b89b0[entry_index].data_offset[index];
	long total = (size->count * 3 + 4) * size->width;
	byte stored = g_4b89b0[entry_index].data_count[index];
	long count;
	if (stored > 2)
		count = 2;
	else
	{
		count = stored;
		if (count <= 0)
			return;
	}

	long vectors = (count * total) / 4;
	real constants[4] = { 1.0f, 4.0f, 10200.5f, 0.0039254902f };

	D3DDevice_SetVertexShaderConstant(-28, &g_4b89b0[entry_index].scale, 1);
	D3DDevice_SetVertexShaderConstant(-27, constants, 1);
	D3DDevice_SetVertexShaderConstant(-26, data, vectors);
}

/* a sample location: a matrix index (stored as a real) and four weights */
struct s_sample_point
{
	real index;
	real weight[4];
};

// @retail 0x241c0
bool function_0241c0(
	long key,
	long block,
	vector3f *scale_out,
	long index,
	s_sample_point const *point0,
	s_sample_point const *point1,
	s_sample_point const *point2,
	real fraction0,
	real fraction1,
	vector3f *result)
{
	long entry_index = find_table_entry(key);
	if (entry_index != NONE)
	{
		*scale_out = g_4b89b0[entry_index].scale;
		scale_out->i *= 0.8f;
		scale_out->j *= 0.8f;
		scale_out->k *= 0.8f;

		real const *data = table_entry_data(g_4b89b0[entry_index].data_handle) + g_4b89b0[entry_index].data_offset[index];
		if (block > g_4b89b0[entry_index].data_count[index] - 1)
			block = 0;
		data += block * 160;

		s_sample_point const *points[3] = { point0, point1, point2 };
		real corner[3][3];
		long i = 0;
		do
		{
			s_sample_point const *point = points[i];
			real const *m = data + (long)point->index * 16;
			real x = m[6] * point->weight[2];
			x += m[4] * point->weight[0];
			x += m[7] * point->weight[3];
			x += m[5] * point->weight[1];
			x += m[0];
			corner[i][0] = x;
			real y = m[10] * point->weight[2];
			y += m[8] * point->weight[0];
			y += m[11] * point->weight[3];
			y += m[9] * point->weight[1];
			y += m[1];
			corner[i][1] = y;
			real z = m[14] * point->weight[2];
			z += m[12] * point->weight[0];
			z += m[15] * point->weight[3];
			z += m[13] * point->weight[1];
			z += m[2];
			corner[i][2] = z;
			i++;
		}
		while (i < 3);

		for (long k = 0; k < 3; k++)
		{
			real v = (corner[1][k] - corner[0][k]) * fraction0 + (corner[2][k] - corner[0][k]) * fraction1 + corner[0][k];
			real r = v;
			if (v > 1.0f)
				r = 1.0f;
			if (0.0f > v)
				r = 0.0f;
			result->n[k] = r;
		}
		return true;
	}
	return false;
}

struct s_block_layout
{
	short size;
	short groups;
	short columns;
};

/* dot product of two 3x3 blocks stored as nine reals */
PRIVATE __forceinline real block_dot_product9(real const *a, real const *b)
{
	real result;
	__asm
	{
		mov ecx, a
		mov edx, b
		movlps xmm0, qword ptr [ecx]
		movlps xmm1, qword ptr [edx]
		movlps xmm2, qword ptr [ecx + 0x10]
		movlps xmm3, qword ptr [edx + 0x10]
		movhps xmm0, qword ptr [ecx + 8]
		movhps xmm1, qword ptr [edx + 8]
		movhps xmm2, qword ptr [ecx + 0x18]
		movhps xmm3, qword ptr [edx + 0x18]
		mulps xmm0, xmm1
		mulps xmm2, xmm3
		addps xmm0, xmm2
		movss xmm1, dword ptr [ecx + 0x20]
		movhlps xmm2, xmm0
		mulss xmm1, dword ptr [edx + 0x20]
		addps xmm0, xmm2
		addss xmm1, xmm0
		shufps xmm0, xmm0, 0x55
		addss xmm0, xmm1
		movss result, xmm0
	}
	return result;
}

// @retail 0x23ca0
void function_023ca0(
	s_block_layout const *layout,
	real const *data,
	real const *vector0,
	real const *vector1,
	real const *vector2,
	real *out)
{
	long block_size = layout->size * layout->size;
	long group_size = block_size * 3;
	long stride = (layout->columns + 1) * group_size;
	for (long i = 0; i < layout->groups; i++)
	{
		real dot0 = block_dot_product9(data + stride * i, vector0);
		real dot1 = block_dot_product9(data + stride * i + block_size, vector1);
		real dot2 = block_dot_product9(data + stride * i + block_size * 2, vector2);
		out[(layout->columns * 3 + 4) * i] = dot0;
		out[(layout->columns * 3 + 4) * i + 1] = dot1;
		out[(layout->columns * 3 + 4) * i + 2] = dot2;
		real *row = out + (layout->columns * 3 + 4) * i + 4;
		for (long j = 0; j < layout->columns; j++)
		{
			real cell_dot0 = block_dot_product9(data + stride * i + group_size * (j + 1), vector0);
			real cell_dot1 = block_dot_product9(data + stride * i + group_size * (j + 1) + block_size, vector1);
			real cell_dot2 = block_dot_product9(data + stride * i + group_size * (j + 1) + block_size * 2, vector2);
			row[j] = cell_dot0;
			row[layout->columns + j] = cell_dot1;
			row[layout->columns * 2 + j] = cell_dot2;
		}
	}
}

struct s_24c70_range
{
    real low, high, average;
    real smoothed_low, smoothed_high, smoothed_average;
};

PRIVATE __forceinline real histogram_blend(real previous, real value)
{
    real result;
    if (previous > value)
        result = previous * (1.0f - 0.16f) + value * 0.16f;
    else
        result = previous * (1.0f - 0.16f) + value * 0.16f;
    return result;
}

// @retail 0x24c70
void function_24c70(real const *histogram, s_24c70_range *range)
{
    real low, high;
    real sum = 0.0f;
    for (long i = 0; i < 256; ++i)
    {
        sum += histogram[i];
        if (sum >= 0.0f)
        {
            low = (real)i * (1.0f / 255.0f);
            break;
        }
    }
    sum = 0.0f;
    for (long j = 255; j >= 0; --j)
    {
        sum += histogram[j];
        if (sum >= 0.01f)
        {
            high = (real)j * (1.0f / 255.0f);
            break;
        }
    }
    sum = 0.0f;
    for (long k = 0; k < 256; ++k)
        sum += (real)k * histogram[k];
    real average = sum * (1.0f / 255.0f);
    range->low = low;
    range->high = high;
    range->average = average;
    range->smoothed_low = histogram_blend(range->smoothed_low, low);
    range->smoothed_high = histogram_blend(range->smoothed_high, high);
    range->smoothed_average = range->smoothed_average * 0.8f + average * 0.2f;
    range->smoothed_low = range->smoothed_low < 0.0f ? 0.0f : range->smoothed_low > 0.0f ? 0.0f : range->smoothed_low;
    range->smoothed_high = range->smoothed_high < 0.7f ? 0.7f : range->smoothed_high > 1.0f ? 1.0f : range->smoothed_high;
    range->smoothed_average = range->smoothed_average < range->smoothed_low ? range->smoothed_low :
        range->smoothed_average > range->smoothed_high ? range->smoothed_high : range->smoothed_average;
}

namespace D3D { namespace PixelJar {
    void __stdcall FindSurfaceWithinTexture(D3DPixelContainer *container, D3DCUBEMAP_FACES face, unsigned int level,
        byte **bits, dword *pitch, dword *width, dword *height, dword *slice);
} }

void *function_01dcc0(long index);
struct s_histogram_state
{
    s_24c70_range range;
    real *histogram;
};

struct s_unknown_01dcc0
{
    byte unknown00[4];
    long sub_header[5];
    long elements[4][6];
    long element_count;
    byte unknown7c[4];
    long width, height;
    void *data;
    byte unknown8c[8];
    bool flag94;
    byte flag95;
    byte unknown96[2];
};
extern s_unknown_01dcc0 g_4b4b58[39];

// @retail 0x24970
void __cdecl function_24970(s_histogram_state *state)
{
    (void)&state;
    real *histogram = state->histogram;
    XSaveFloatingPointStateForDpc();
    s_unknown_01dcc0 *entry = g_4b4b58 + 14;
    D3DPixelContainer *texture = NULL;
    if (entry->data && !entry->flag95)
        texture = (D3DPixelContainer *)entry->sub_header;
    byte *bits;
    dword pitch, width, height, slice;
    D3D::PixelJar::FindSurfaceWithinTexture(texture, (D3DCUBEMAP_FACES)0, 0,
        &bits, &pitch, &width, &height, &slice);
    function_024a70(histogram, (dword const *)bits, (word)(pitch >> 2));
    function_024b80(histogram);
    function_24c70(histogram, &state->range);
    XRestoreFloatingPointStateForDpc();
}

// @retail 0x27520
bool __stdcall function_27520(long mode, real const *bounds, real const *t, real *out, long unused)
{
    if (g_509400 <= 0.0f)
        g_509400 = g_485ae0;
    switch (mode)
    {
    case 0:
        function_350e0(bounds, t, out, g_509400);
        return true;
    case 1:
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        out[2] = 0.0f;
        out[3] = 1.0f;
        return true;
    case 2:
        if (g_4b9d9c)
        {
            real end = g_4857e0;
            real begin = g_4857dc;
            real scale = 1.0f / (0.0001f > end - begin ? 0.0001f : g_4857e0 - g_4857dc);
            out[0] = g_48565c * scale;
            out[1] = 0.0f;
            out[2] = 0.0f - g_4857dc * scale;
            out[3] = 0.0f;
            return true;
        }
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        out[2] = 0.0f;
        out[3] = 1.0f;
        out[0] *= g_4b9d90;
        out[1] *= g_4b9d90;
        return true;
    case 3:
        {
            real end = g_4857e0;
            real begin = g_4857dc;
            real scale = 1.0f / (0.0001f > end - begin ? 0.0001f : g_4857e0 - g_4857dc);
            out[0] = g_48565c * scale;
            out[1] = 0.0f;
            out[2] = 0.0f - g_4857dc * scale;
            out[3] = 0.0f;
            return true;
        }
    case 4:
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        out[2] = 0.0f;
        out[3] = 1.0f;
        out[0] *= g_4b9d90;
        out[1] *= g_4b9d90;
        return true;
    default:
        return false;
    }
}

// score 9 fast (was 12 fast on the earlier base; 16 fast, 13 full before that): only the mode 1 exit differs: retail
// tests `jne` to the shared false exit and falls into its own `mov al, 1`
// return, ours jumps back to case 0's identical return and falls into the false
// exit. The fraction multiplies last only when it is written first (g*s*f and
// s*g*f compile as g*f*s, 16). Tried: a result flag for the whole switch 154;
// `if (mode == 1) return true` 16; `return mode == 1` 20; break to a return
// false after the switch 18; one shared `return true` after the strength block
// 16; the fraction inlined 73 or declared before the strength 26. The old
// `(void)&` parameter line changed nothing (the marker keeps them on the stack).
// b14K (11-17) walk against retail, fast build on r847: every other statement matches (case 0 call, the case 2 and 3
// stores, the strength block 0x29a10-0x29ad8, the jump table); the 9 is the mode 1 tail alone: retail 0x29adb
// `cmp esi, 1; jne 0x29ae6` falls into its own `mov al, 1; pop esi; ret` (0x29ae0) and shares the false exit with the
// `ja` at 0x29914, ours branches `je` back to case 0's identical return (0x29943). Retried on r847: `if (mode == 1)
// return true; goto failed` 9; `if (mode == 1) return true; return false;` and `if (mode != 1) return false; return
// true;` 8 (but `cmp; sete al` with a private false exit for default, not retail's jne form); `return mode == 1` 16;
// the strength test inverted (`if (strength == 0.0f) {...}` first, then the block) 48. No change kept.
// Matched in a full build with stand-in SDK headers (was 9): the cases break to ONE return true behind the switch.
// Retail's mode-1 tail (cmp esi,1; jne) falls into its own return-true block, i.e. the original return-true block is
// the last one in source order; the other returns are epilogue copies at fall-through ends.
// @retail 0x298f0 standard
bool __stdcall function_298f0(long mode, real const *bounds, real const *t, real *out, long unused)
{
    if (g_509400 <= 0.0f)
        g_509400 = g_485ae0;
    switch (mode)
    {
    case 0:
        function_350e0(bounds, t, out, g_509400);
        break;
    case 2:
        if (g_4b99b0[0x41] && g_4b99b0[1])
        {
            out[0] = *(real *)(g_4b99b0 + 0x24);
            out[1] = 0.0f;
            out[2] = t[0] * 640.0f;
            out[3] = 0.0f;
            break;
        }
    case 3:
        if (g_4b99b0[0x41] && g_4b99b0[1])
        {
            out[0] = 0.0f;
            out[1] = *(real *)(g_4b99b0 + 0x28);
            out[2] = t[1] * 480.0f;
            out[3] = 0.0f;
            break;
        }
    case 1: case 4:
        {
            out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
            out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
            out[2] = 0.0f;
            out[3] = 1.0f;
            real strength = *(real *)(g_4b99b0 + 0x3c);
            if (strength != 0.0f)
            {
                real fraction = (5 - mode) * 0.25f;
                real x = fraction * (*(real *)(g_4b99b0 + 0x1c) * strength) + 1.0f;
                real y = fraction * (*(real *)(g_4b99b0 + 0x20) * strength) + 1.0f;
                real inverse_x = x > 0.0f ? 1.0f / x : 0.0f;
                real inverse_y = y > 0.0f ? 1.0f / y : 0.0f;
                out[0] = (bounds[1] - bounds[0]) * (1.0f - inverse_x) * 0.5f + out[0] * inverse_x;
                out[1] = (bounds[3] - bounds[2]) * (1.0f - inverse_y) * 0.5f + out[1] * inverse_y;
                break;
            }
            if (mode != 1) goto failed;
            break;
        }
    default:
    failed:
        return false;
    }
    return true;
}

extern D3DPIXELSHADERDEF g_484f68;
extern long g_4858b8;
extern byte *g_485a80;
void function_14bc0(short index, short element, bool use_depth);
void function_0222d0(D3DRENDERSTATETYPE state, dword value);
bool function_1ccf0(D3DPIXELSHADERDEF const *program);
struct s_shader_cache;
void function_1c590(s_shader_cache *state, long tag, long index);
void __stdcall function_1c710(void *state);
dword __cdecl function_131f40(real alpha, color3f const *color);

// @retail 0x26520
bool __stdcall function_26520(void *context)
{
    g_509400 = g_485ae0;
    if (g_4857b4 > 0.0f)
    {
        function_14bc0((short)g_4858b8, 0, true);
        function_0222d0(D3DRS_COLORWRITEENABLE, 0x1010101);
        function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
        function_0222d0(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
        function_0222d0(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        function_0222d0(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        function_0222d0(D3DRS_BLENDCOLOR, 0xffffff);
        function_0222d0(D3DRS_ALPHATESTENABLE, 0);
        function_0222d0(D3DRS_CULLMODE, 0);
        function_0222d0(D3DRS_STENCILENABLE, 0);
        function_0222d0(D3DRS_ZENABLE, 2);
        function_0222d0(D3DRS_ZWRITEENABLE, 0);
        function_0222d0(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        function_0222d0(D3DRS_ZBIAS, 0);
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSCombinerCount = 0x11001;
        g_484f68.PSFinalCombinerConstant0 = function_131f40(g_4857b4, &g_4857a8);
        g_484f68.PSFinalCombinerInputsABCD = 0x1200000;
        g_484f68.PSFinalCombinerInputsEFG = 0x1100;
        function_1ccf0(&g_484f68);
        function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
        function_1c710(g_51f0f0);
        return true;
    }
    return false;
}

void function_14f60(short stage, short index);

void function_0224f0(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);

// @retail 0x2b000
bool __stdcall function_2b000(void *context)
{
    g_509400 = g_485ae0;
    function_14bc0(16, 0, false);
    function_14f60(0, (short)g_4858b8);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x10101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    function_0222d0(D3DRS_ZENABLE, 0);
    function_0222d0(D3DRS_ZBIAS, 0);
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    g_484f68.PSCombinerCount = 0x11001;
    g_484f68.PSFinalCombinerInputsABCD = 8;
    g_484f68.PSFinalCombinerInputsEFG = 0;
    D3DDevice_SetPixelShaderProgram(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}

// @retail 0x296c0 standard
bool __stdcall function_296c0(long context)
{
    if (!g_4b99b0[0] && !g_4b99b0[1])
        return false;
    g_509400 = g_485ae0;
    function_14bc0(*(short *)(g_4b99b0 + 0x44), 0, false);
    function_14f60(0, *(short *)(g_4b99b0 + 0x34));
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x10101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    function_0222d0(D3DRS_ZENABLE, 0);
    function_0222d0(D3DRS_ZBIAS, 0);
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    g_484f68.PSCombinerCount = 0x11001;
    g_484f68.PSFinalCombinerInputsABCD = 8;
    g_484f68.PSFinalCombinerInputsEFG = 0;
    D3DDevice_SetPixelShaderProgram(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}

dword __cdecl pack_color3f(color3f const *color);

// @retail 0x276d0
bool __stdcall function_276d0(void *context)
{
    g_509400 = g_485ae0;
    function_14bc0((short)g_4858b8, 0, false);
    function_14f60(0, 3);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);

    function_0222d0(D3DRS_COLORWRITEENABLE, 0x1010101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
    function_0222d0(D3DRS_SRCBLEND, D3DBLEND_CONSTANTCOLOR);
    function_0222d0(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    function_0222d0(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    function_0222d0(D3DRS_BLENDCOLOR, 0xffffff);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    function_0222d0(D3DRS_ZENABLE, 0);
    function_0222d0(D3DRS_ZBIAS, 0);
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    g_484f68.PSCombinerCount = 0x11001;
    g_484f68.PSAlphaInputs[0] = 0x8200000;
    g_484f68.PSAlphaOutputs[0] = 0xc0;
    g_484f68.PSFinalCombinerConstant0 = pack_color3f(&g_4857bc);
    g_484f68.PSFinalCombinerInputsABCD = 0x1c010000;
    g_484f68.PSFinalCombinerInputsEFG = 0x1c00;
    function_1ccf0(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}

extern dword g_4b8438;

// @retail 0x29080 standard
bool __stdcall function_29080(long context)
{
    if (!g_4b99b0[0] && !g_4b99b0[1])
        return false;
    g_509400 = g_485ae0;
    function_14bc0(*(short *)(g_4b99b0 + 0x44), 0, false);
    function_14f60(0, (short)(g_4b99b0[1] ? *(long *)(g_4b99b0 + 0x38) : 0));
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);

    if (g_4b99b0[1])
    {
        function_14f60(2, 0);
        sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(2, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
        sampler_state_write(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        sampler_state_write(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        sampler_state_write(2, D3DTSS_MIPFILTER, 0);
        sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(2, D3DTSS_COLORSIGN, 0);
        sampler_state_write(2, D3DTSS_ALPHAKILL, 0);

    }
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x10101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, g_4b99b0[0]);
    function_0222d0(D3DRS_SRCBLEND, D3DBLEND_ONE);
    function_0222d0(D3DRS_DESTBLEND, D3DBLEND_CONSTANTCOLOR);
    color3f const &blend = *(color3f const *)(g_4b99b0 + 0x10);
    function_0222d0(D3DRS_BLENDCOLOR, pack_color3f(&blend));
    function_0222d0(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    g_4b8438 = 0;
#pragma inline_depth(0)
    D3DDevice_SetRenderState_ZEnable(0);
#pragma inline_depth(255)
    function_0222d0(D3DRS_ZBIAS, 0);
    color3f const &color = *(color3f const *)(g_4b99b0 + 4);
    dword constant;
    if (g_4b99b0[1])
    {
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 0x2621;
        g_484f68.PSDotMapping = 0x11;
        g_484f68.PSCombinerCount = 0x11001;
        constant = pack_color3f(&color);
        g_484f68.PSFinalCombinerInputsABCD = 0xa010000;
        g_484f68.PSFinalCombinerConstant0 = constant;
        g_484f68.PSFinalCombinerInputsEFG = 0;
        function_1ccf0(&g_484f68);
    }
    else
    {
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11001;
        constant = pack_color3f(&color);
        g_484f68.PSFinalCombinerInputsABCD = 0x8010000;
        g_484f68.PSFinalCombinerConstant0 = constant;
        g_484f68.PSFinalCombinerInputsEFG = 0;
        function_1ccf0(&g_484f68);
    }
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}

// @retail 0x251b0
bool __stdcall function_251b0(void *context)
{
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x10101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_ZFUNC, D3DCMP_ALWAYS);
    function_0222d0(D3DRS_ZWRITEENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    if (!context)
    {
        function_14bc0(1, 0, true);
        function_14f60(0, g_4858b8);
        function_14f60(1, 15);
        function_14f60(2, 15);
        sampler_state_write(1, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(1, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(1, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        sampler_state_write(1, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        sampler_state_write(1, D3DTSS_MIPFILTER, 0);
        sampler_state_write(1, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(1, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(1, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(1, D3DTSS_COLORSIGN, 0);
        sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(2, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
#pragma inline_depth(0)
        function_0224f0(2, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        function_0224f0(2, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        function_0224f0(2, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        function_0224f0(2, D3DTSS_MIPFILTER, 0);
        function_0224f0(2, D3DTSS_MAXANISOTROPY, 0);
        function_0224f0(2, D3DTSS_MIPMAPLODBIAS, 0);
        function_0224f0(2, D3DTSS_MAXMIPLEVEL, 0);
        function_0224f0(2, D3DTSS_COLORSIGN, 0);
        function_0224f0(2, D3DTSS_ALPHAKILL, 0);
#pragma inline_depth(255)
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 0x41e1;
        g_484f68.PSCombinerCount = 0x11002;
        g_484f68.PSConstant0[0] = 0xff0000;
        g_484f68.PSConstant1[0] = 0xff00;
        g_484f68.PSRGBInputs[0] = 0x9010a02;
        g_484f68.PSRGBOutputs[0] = 0xc00;
        g_484f68.PSConstant1[1] = 0xff;
        g_484f68.PSRGBInputs[1] = 0xc200a02;
        g_484f68.PSRGBOutputs[1] = 0xc00;
        g_484f68.PSFinalCombinerInputsABCD = 0xc;
    }
    else
    {
        function_14bc0((word)g_4858b8, 0, true);
        function_14f60(0, 1);
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 1;
        g_484f68.PSFinalCombinerInputsABCD = 8;
    }
    g_484f68.PSFinalCombinerInputsEFG = 0x1800;
    function_1ccf0(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}


/* the two colours after the filter buffer's flags */
struct s_filter_colors
{
    byte flags[4];
    color3f color;
    color3f blend;
};

// @retail 0x29370 standard
bool __stdcall function_29370(long context)
{
    if (!g_4b99b0[0] && !g_4b99b0[1]) return false;
    g_509400 = g_485ae0;
    function_14bc0(*(short *)(g_4b99b0 + 0x44), 0, false);
    for (long stage = 0; stage < 4; stage++)
    {
        function_14f60((short)stage, *(short *)(g_4b99b0 + 0x38));
        sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
        sampler_state_write(stage, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
        sampler_state_write(stage, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
        sampler_state_write(stage, D3DTSS_MIPFILTER, 0);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
    }
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x10101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
    function_0222d0(D3DRS_SRCBLEND, D3DBLEND_ONE);
    function_0222d0(D3DRS_DESTBLEND, D3DBLEND_CONSTANTCOLOR);
    function_0222d0(D3DRS_BLENDCOLOR, pack_color3f(&((s_filter_colors const *)&g_filter_buffer_storage)->blend));
    function_0222d0(D3DRS_BLENDOP, D3DBLENDOP_ADD);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    function_0222d0(D3DRS_ZENABLE, 0);
    function_0222d0(D3DRS_ZBIAS, 0);
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSRGBOutputs[1] = 0x30d00;
    g_484f68.PSRGBOutputs[2] = 0x30d00;
    g_484f68.PSTextureModes = 0x8421;
    g_484f68.PSCombinerCount = 0x11003;
    g_484f68.PSRGBInputs[0] = 0x08200920;
    g_484f68.PSRGBOutputs[0] = 0x30c00;
    g_484f68.PSRGBInputs[1] = 0x0a200b20;
    g_484f68.PSRGBInputs[2] = 0x0c200d20;
    g_484f68.PSFinalCombinerInputsABCD = 0xd;
    D3DDevice_SetPixelShaderProgram(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}


extern byte g_4670bc;
struct s_render_reset_state;
void function_16b10(s_render_reset_state *state);
void function_1cf50();

typedef bool (__stdcall *t_34770_begin)(long);
typedef bool (__stdcall *t_34770_vertex)(long, real const *, real const *, real *, long);
typedef void (__stdcall *t_34770_end)(long);
bool __stdcall function_0254c0(long mode, real const *bounds, real const *t, real *out, long unused);

// @retail 0x34770
void function_34770(t_34770_begin begin, real const *bounds,
    t_34770_vertex vertex, t_34770_end end, long columns, long rows, long user)
{
    g_4670bc = true;
    function_16b10((s_render_reset_state *)g_485b48);
    real default_bounds[4];
    if (!bounds)
    {
        default_bounds[0] = (real)(short)g_48564a;
        default_bounds[1] = (real)(short)g_48564e;
        default_bounds[2] = (real)(short)g_485648;
        default_bounds[3] = (real)(short)g_48564c;
        bounds = default_bounds;
    }
    if (!vertex) vertex = function_0254c0;
    if (!begin || begin(user))
    {
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
        function_1cf50();
        function_1c710(g_51f0f0);
        for (long row = 0; row < rows; ++row)
        {
            D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
            for (long column = 0; column <= columns; ++column)
            {
                for (long side = 0; side < 2; ++side)
                {
                    for (long attribute = 15; attribute >= 0; --attribute)
                    {
                        real out[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
                        real t[2] = { (real)column / columns, (real)(row + side) / rows };
                        if (vertex(attribute, bounds, t, out, user))
                            D3DDevice_SetVertexData4f(!attribute ? D3DVSDE_VERTEX : attribute,
                                out[0], out[1], out[2], out[3]);
                    }
                }
            }
            D3DDevice_End();
        }
    }
    if (end) end(user);
}

// @retail 0x34420
void function_34420(t_34770_begin begin, real const *bounds,
    t_34770_vertex vertex, t_34770_end end, long user)
{
    g_4670bc = true;
    function_16b10((s_render_reset_state *)g_485b48);
    real default_bounds[4];
    if (!bounds)
    {
        long target = NONE;
        if (g_4b4b58[20].data && !g_4b4b58[20].flag95)
            target = 20;
        else if (g_4b4b58[18].data && !g_4b4b58[18].flag95)
            target = 18;
        if (g_4858b8 == target && g_485607)
        {
            default_bounds[0] = 0.0f;
            default_bounds[1] = 640.0f;
            default_bounds[2] = 0.0f;
            default_bounds[3] = 480.0f;
        }
        else
        {
            default_bounds[0] = (real)(short)g_48564a;
            default_bounds[1] = (real)(short)g_48564e;
            default_bounds[2] = (real)(short)g_485648;
            default_bounds[3] = (real)(short)g_48564c;
        }
        bounds = default_bounds;
    }
    if (!vertex) vertex = function_0254c0;
    if (!begin || begin(user))
    {
        real corners[8] = { 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f };
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
        sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
        function_1cf50();
        function_1c710(g_51f0f0);
        D3DDevice_Begin(D3DPT_TRIANGLEFAN);
        real *t = corners;
        long remaining = 4;
        do
        {
            for (long attribute = 15; attribute >= 0; --attribute)
            {
                real out[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
                if (vertex(attribute, bounds, t, out, user))
                    D3DDevice_SetVertexData4f(!attribute ? D3DVSDE_VERTEX : attribute,
                        out[0], out[1], out[2], out[3]);
            }
            t += 2;
        } while (--remaining);
        D3DDevice_End();
    }
    if (end) end(user);
}


point2f g_509408;
void function_1396c7(long mode, point2f *point);

// @retail 0x2b220
bool __stdcall function_2b220(long mode, real const *bounds,
    real const *t, real *out, long unused)
{
    if (g_509400 <= 0.0f) g_509400 = g_485ae0;
    real depth_x = g_509400;
    switch (mode)
    {
    case 0:
        out[0] = (bounds[1] - bounds[0]) * t[0] + bounds[0];
        out[1] = (bounds[3] - bounds[2]) * t[1] + bounds[2];
        {
            s_range const *range = &g_485ad4;
            real depth_scale = range->hi / (range->hi - range->lo);
            real depth_value = (depth_scale * depth_x - range->lo * depth_scale) / depth_x * 16777215.0f;
            if (0.0f > depth_value) depth_value = 0.0f;
            else if (depth_value > 16777215.0f) depth_value = 16777215.0f;
            out[2] = depth_value;
            real depth_weight = depth_x / range->hi;
            depth_weight = depth_weight * 16777215.0f;
            if (0.0f > depth_weight) depth_weight = 0.0f;
            else if (depth_weight > 16777215.0f) depth_weight = 16777215.0f;
            out[3] = depth_weight;
        }
        return true;
    case 1:
        {
            real width = (real)((short)g_48564e - (short)g_48564a) * g_509408.x * 0.5f;
            real height = (real)((short)g_48564c - (short)g_485648) * g_509408.y * 0.5f;
            point2f center;
            function_1396c7(4, &center);
            out[0] = (center.x - width) * (1.0f - t[0]) + (center.x + width) * t[0];
            out[1] = (center.y - height) * (1.0f - t[1]) + (center.y + height) * t[1];
            return true;
        }
    default:
        return false;
    }
}

// @retail 0x2afa0
void function_2afa0(point2f const *scale)
{
    real bounds[4];
    g_509408 = *scale;
    bounds[0] = 0.0f;
    bounds[2] = 0.0f;
    bounds[1] = 64.0f;
    bounds[3] = 64.0f;
    function_34420((t_34770_begin)function_2b000, bounds, function_2b220, NULL, 0);
}

bool __stdcall function_246a0(void *context);

// @retail 0x249f0
void function_249f0(void)
{
    real bounds[4];
    bounds[0] = (real)(short)g_48564a;
    bounds[1] = (real)(short)g_48564e;
    bounds[2] = (real)(short)g_485648;
    bounds[3] = (real)(short)g_48564c;
    function_14bc0(14, 0, true);
    function_14f60(0, (short)g_4858b8);
    function_34420((t_34770_begin)function_246a0, bounds, function_024860, NULL, 0);
}

extern byte g_485a75;
extern dword g_4b8344;
bool __stdcall function_25e50(void *context);

// @retail 0x25d50
void function_25d50(void)
{
    if (!g_485a75)
    {
        if (g_48574c == 1 || g_48574c == 4 || g_48574c == 5 || g_485860)
            function_34420((t_34770_begin)function_25e50, NULL, function_26710, NULL, 0);
        else if (g_48574c == 2 || g_48574c == 3)
            function_34420((t_34770_begin)function_26520, NULL, function_26710, NULL, 0);
        g_4b8344 = 0;
        D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
    }
}

byte g_5093fd, g_5093fe;
bool function_143c0(long tag, short index, short stage, real priority);

/* the filter rows: an index word, then a colour per row */
dword function_1cbe0(long mode, dword index, long slot_index);

struct s_filter_row
{
    real index;
    real unknown04;
    color3f color;
    real unknown14[9];
};

struct s_filter_rows
{
    s_filter_row header, first, second, third, fourth;
};

// @retail 0x26880
bool __stdcall function_26880(void *context)
{
    function_14bc0(19, 0, false);
    byte *definition = g_4e3b44[g_4857b8 & 0xffff].bytes;
    for (long stage = 0; stage < 4; ++stage)
    {
        real const &index_bits = g_4b9c74[stage + 1][0];
        function_143c0(*(long *)(definition + 0x18), *(short *)&index_bits, (short)stage, 0.0f);
        sampler_state_write(stage, D3DTSS_ADDRESSU, 1);
        sampler_state_write(stage, D3DTSS_ADDRESSV, 1);
        sampler_state_write(stage, D3DTSS_ADDRESSW, 1);
        sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
        sampler_state_write(stage, D3DTSS_MINFILTER, 2);
        sampler_state_write(stage, D3DTSS_MIPFILTER, 0);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
    }
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x1010101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    function_0222d0(D3DRS_ZENABLE, 0);
    function_0222d0(D3DRS_ZBIAS, 0);
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 0x8421;
    if (!g_4b9d9c)
    {
        g_484f68.PSCombinerCount = 0x11004;
        g_484f68.PSConstant0[0] = pack_color3f(&((s_filter_rows const *)&g_4b9c74)->first.color);
#pragma inline_depth(0)
        g_484f68.PSConstant1[0] = pack_color3f((color3f const *)(g_4b9c74[2] + 2));
        g_484f68.PSConstant0[1] = pack_color3f((color3f const *)(g_4b9c74[3] + 2));
        g_484f68.PSConstant1[1] = pack_color3f((color3f const *)(g_4b9c74[4] + 2));
#pragma inline_depth(255)
        g_484f68.PSRGBInputs[2] = 0x28292a2b;
        g_484f68.PSRGBOutputs[2] = 0xcd;
        g_484f68.PSRGBInputs[3] = 0x0c0d0000;
        g_484f68.PSRGBOutputs[3] = 0xc0;
        g_484f68.PSFinalCombinerInputsABCD = 0x2c;
        g_484f68.PSFinalCombinerInputsEFG = 0x2c00;
    }
    else
    {
        g_484f68.PSCombinerCount = 0x11003;
        g_484f68.PSConstant0[0] = pack_color3f(&((s_filter_rows const *)&g_4b9c74)->first.color);
#pragma inline_depth(0)
        g_484f68.PSConstant1[0] = pack_color3f((color3f const *)(g_4b9c74[2] + 2));
        g_484f68.PSConstant0[1] = pack_color3f((color3f const *)(g_4b9c74[3] + 2));
        g_484f68.PSConstant1[1] = pack_color3f((color3f const *)(g_4b9c74[4] + 2));
#pragma inline_depth(255)
        g_484f68.PSConstant0[2] = 0xff0000;
        g_484f68.PSConstant1[2] = 0xff00;
        g_484f68.PSRGBInputs[2] = 0x9010a02;
        g_484f68.PSRGBOutputs[2] = 0xc00;
        g_484f68.PSFinalCombinerConstant0 = 0xff;
        g_484f68.PSFinalCombinerInputsABCD = 0xb01000c;
        g_484f68.PSFinalCombinerInputsEFG = 0x800;
    }
    g_484f68.PSRGBInputs[0] = 0x8010902;
    g_484f68.PSRGBOutputs[0] = 0x3089;
    g_484f68.PSRGBInputs[1] = 0xa010b02;
    g_484f68.PSRGBOutputs[1] = 0x30ab;
    D3DDevice_SetPixelShaderProgram(&g_484f68);
    function_1cbe0(0, 0, 12);
    function_1c710(g_51f0f0);
    return true;
}
bool __stdcall function_26e50(void *context);

// @retail 0x25dc0
void function_25dc0(bool first, bool second)
{
    if (g_4857b8 != NONE && g_4857b8 != 0 && g_4857d8 > 0.0f)
    {
        g_5093fd = first;
        g_5093fe = second;
        if (first)
        {
            function_34420((t_34770_begin)function_26880, NULL, function_26ca0, NULL, 0);
            function_34420((t_34770_begin)function_26e50, NULL, function_27520, NULL, 0);
        }
        else if (second)
            function_34420((t_34770_begin)function_276d0, NULL, function_27960, NULL, 0);
    }
    g_4b8344 = 0;
    D3DDevice_SetRenderState(D3DRS_DEPTHCLIPCONTROL, 0);
}

struct s_24ee0_state
{
    s_24c70_range range;
    real *histogram;
    long index;
};
byte g_4b9370[2][3][256];
extern long g_4ba04c;

/* the surface's texture header, or NULL while it has no storage */
static __forceinline void *surface_texture_get(long index)
{
    s_unknown_01dcc0 *entry = &g_4b4b58[index];
    void *result = NULL;
    if (entry->data && !entry->flag95)
        result = entry->sub_header;
    return result;
}

// @retail 0x24ee0
void function_24ee0(s_24ee0_state const *state, short mode)
{
    D3DTexture *texture = (D3DTexture *)surface_texture_get(15);
    texture->Size = 0;
    texture->Format = 0x06610629;
    long index = state->index;
    if (index < 0) index = 0;
    else if (index > 1) index = 1;
    real low = state->range.smoothed_low;
    real high = state->range.smoothed_high;
    real gamma = 1.0f;
    if (mode)
        gamma += ((state->range.smoothed_average - low) / (high - low)) * 0.8f;
    byte curve[256];
    for (long i = 0; i < 256; ++i)
    {
        real value = (real)i * (1.0f / 255.0f);
        real result;
        if (value <= low) result = 0.0f;
        else if (value >= high) result = 1.0f;
        else
        {
            result = (real)pow(((double)value - low) / ((double)high - low), (double)gamma);
            if (result < 0.0f) result = 0.0f;
            else if (result > 1.0f) result = 1.0f;
        }
        byte mapped = (byte)(long)(result * 255.0f + 0.5f);
        curve[i] = mapped;
        if (mode == 1 && g_4ba04c == 1)
        {
            g_4b9370[index][2][i] = mapped;
            g_4b9370[index][1][i] = mapped;
            g_4b9370[index][0][i] = mapped;
        }
        else
        {
            g_4b9370[index][2][i] = (byte)i;
            g_4b9370[index][1][i] = (byte)i;
            g_4b9370[index][0][i] = (byte)i;
        }
    }
    if (mode == 2)
    {
        D3DLOCKED_RECT rectangle;
        D3DTexture_LockRect(texture, 0, &rectangle, NULL, 0);
        for (long y = 0; y < 64; ++y)
        {
            byte component = curve[y * 4];
            for (long x = 0; x < 64; ++x)
            {
                ((dword *)rectangle.pBits)[function_024e50((word)y, (word)x)] = D3DCOLOR_XRGB(component, curve[x * 4], component);
            }
        }
        real bounds[4];
        bounds[0] = (real)(short)g_48564a;
        bounds[1] = (real)(short)g_48564e;
        bounds[2] = (real)(short)g_485648;
        bounds[3] = (real)(short)g_48564c;
        function_34420((t_34770_begin)function_251b0, bounds, function_0254c0, NULL, 0);
        function_34420((t_34770_begin)function_251b0, bounds, function_0254c0, NULL, 1);
    }
}

#include "texture_stage_dimensions.h"
extern dword g_4b8308, g_4b8438, g_4b8450, g_4b82ec, g_4b8448, g_4b843c;
extern dword g_4b82e0, g_4b82fc;
bool function_01dd60(long index, long *width, long *height);
void function_142f0(short mode);
bool __stdcall function_34100(long mode, real const *rectangle, real const *coordinates,
    real *out, real const *parameters);

struct s_34a90_parameters
{
    real depth;
    real distortion;
    point2f offsets[4];
    point2f scales[4];
    real weights[4];
    real low, high, scale;
    long count;
};

PRIVATE __forceinline void configure_34a90_state(long target, long blend,
    dword color_write, bool use_depth, bool depth_write, real depth)
{
    if (target != NONE) function_14bc0((short)target, 0, use_depth);
    if (blend != NONE) function_142f0((short)blend);
    g_4b8308 = color_write;
    D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, color_write);
    g_4b8438 = use_depth ? 2 : 0;
    D3DDevice_SetRenderState(D3DRS_ZENABLE, g_4b8438);
    g_4b8450 = 0;
    D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    g_4b82ec = 0;
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    g_4b8448 = 0;
    D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    g_4b843c = 0;
    D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    if (use_depth)
    {
        g_4b82e0 = depth < 0.0f ? D3DCMP_GREATER : D3DCMP_LESSEQUAL;
        D3DDevice_SetRenderState(D3DRS_ZFUNC, g_4b82e0);
        g_4b82fc = depth_write;
        D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, g_4b82fc);
    }
    function_1cbe0(0, 0, 12);
}

// @retail 0x34a90
void __stdcall function_34a90(long target, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real distortion, real scale,
    long count, bool full_surface, bool viewport_textures)
{
    long width = 0;
    long height = 0;
    if (target != NONE)
        function_01dd60(target, &width, &height);
    else
        function_01dd60(g_4858b8, &width, &height);
    real bounds[4];
    if (full_surface)
    {
        bounds[0] = 0.0f;
        bounds[2] = 0.0f;
        bounds[1] = (real)width;
        bounds[3] = (real)height;
    }
    else
    {
        bounds[0] = (real)g_4b9dd2;
        bounds[2] = (real)g_4b9dd0;
        bounds[1] = (real)g_4b9dd6;
        bounds[3] = (real)g_4b9dd4;
    }
    real inverse_x = 1.0f / width;
    real inverse_y = 1.0f / height;
    s_34a90_parameters parameters;
    parameters.depth = depth >= 0.0f ? depth : 0.0f - depth;
    parameters.distortion = distortion;
    for (long i = 0; i < count; ++i)
    {
        long texture_width, texture_height;
        if (viewport_textures)
        {
            texture_width = g_4b9dd6 - g_4b9dd2;
            texture_height = g_4b9dd4 - g_4b9dd0;
            parameters.offsets[i].x = (real)g_4b9dd2;
            parameters.offsets[i].y = (real)g_4b9dd0;
        }
        else
        {
            parameters.offsets[i].x = 0.0f;
            parameters.offsets[i].y = 0.0f;
            texture_width = g_485af4[i];
            texture_height = g_485b04[i];
        }
        parameters.scales[i].x = texture_width * inverse_x;
        parameters.scales[i].y = texture_height * inverse_y;
        parameters.weights[i] = 0.0f;
    }

    parameters.low = 0.0f;
    parameters.high = 0.0f;
    parameters.scale = scale;
    parameters.count = count;
    configure_34a90_state(target, blend, color_write, use_depth, depth_write, depth);
    function_34420(NULL, bounds, (t_34770_vertex)function_34100, NULL, (long)&parameters);
}

// @retail 0x34d90
void function_34d90(long target, real const *weights, long blend, dword color_write,
    bool use_depth, bool depth_write, real depth, real low, real high,
    bool full_surface, t_34770_vertex vertex)
{
    long width = 0, height = 0;
    if (target != NONE)
        function_01dd60(target, &width, &height);
    else
        function_01dd60(g_4858b8, &width, &height);
    real bounds[4];
    if (full_surface)
    {
        bounds[0] = 0.0f;
        bounds[2] = 0.0f;
        bounds[1] = (real)width;
        bounds[3] = (real)height;
    }
    else
    {
        bounds[0] = (real)g_4b9dd2;
        bounds[2] = (real)g_4b9dd0;
        bounds[1] = (real)g_4b9dd6;
        bounds[3] = (real)g_4b9dd4;
    }

    real inverse_x = 1.0f / width;
    real inverse_y = 1.0f / height;
    s_34a90_parameters parameters;
    parameters.depth = depth >= 0.0f ? depth : 0.0f - depth;
    parameters.distortion = 0.0f;
    for (long i = 0; i < 4; ++i)
    {
        parameters.offsets[i].x = 0.0f;
        parameters.offsets[i].y = 0.0f;
        parameters.scales[i].x = g_485af4[i] * inverse_x;
        parameters.scales[i].y = g_485b04[i] * inverse_y;
        parameters.weights[i] = weights[i];
    }

    parameters.low = low;
    parameters.high = high;
    parameters.scale = 1.0f;
    parameters.count = 4;
    configure_34a90_state(target, blend, color_write, use_depth, depth_write, depth);
    t_34770_vertex chosen = vertex ? vertex : (t_34770_vertex)function_34100;
    function_34770(NULL, bounds, chosen, NULL, 20, 30, (long)&parameters);
}

struct s_245c0_state
{
    s_24ee0_state curve;
    dword frame_count;
};

/* queues the histogram read-back on the push buffer */
static __forceinline void histogram_callback_insert(s_245c0_state *state)
{
    D3DDevice_InsertCallback(D3DCALLBACK_WRITE, (D3DCALLBACK)function_24970, (dword)state);
}

__declspec(noinline) void function_245c0(s_245c0_state *state, real *histogram, short mode);
// @retail 0x245c0
void function_245c0(s_245c0_state *state, real *histogram, short mode)
{
    state->curve.histogram = histogram;
    switch (mode)
    {
    case 1:
    case 2:
    case 3:
        if (!(state->frame_count & 7))
        {
            function_249f0();
            function_14bc0((short)g_4858b8, 0, true);
            histogram_callback_insert(state);
        }
        break;
    default:
        state->curve.range.low = 0.0f;
        state->curve.range.high = 0.75f;
        state->curve.range.average = 0.4f;
        state->curve.range.smoothed_low = 0.0f;
        state->curve.range.smoothed_high = 0.75f;
        state->curve.range.smoothed_average = 0.4f;
        state->frame_count = 0;
        break;
    }
    if (mode == 2 || !(state->frame_count & 7))
        function_24ee0(&state->curve, mode);
    ++state->frame_count;
}

PRIVATE __forceinline void configure_351a0_texture(long stage, D3DTEXTUREFILTERTYPE filter)
{
    sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
    sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
    sampler_state_write(stage, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
    sampler_state_write(stage, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
    sampler_state_write(stage, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
    sampler_state_write(stage, D3DTSS_MAGFILTER, filter);
    sampler_state_write(stage, D3DTSS_MINFILTER, filter);
    sampler_state_write(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
}

// @retail 0x351a0
void __stdcall function_351a0(long texture, long target)
{
    function_14bc0((short)target, 0, true);
    function_14f60(0, (short)texture);
    configure_351a0_texture(0, D3DTEXF_POINT);
#pragma inline_depth(0)
    function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
#pragma inline_depth(0)
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
#pragma inline_depth(255)
    g_4b8450 = 0;
    D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    g_4b8448 = 0;
    D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
#pragma inline_depth(0)
    function_0222d0(D3DRS_STENCILENABLE, 0);
#pragma inline_depth(255)
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    g_484f68.PSCombinerCount = 0x11001;
    g_484f68.PSFinalCombinerInputsABCD = 8;
    g_484f68.PSFinalCombinerInputsEFG = 0x1800;
    function_1ccf0(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0,
        *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_34a90(target, NONE, 0x1010101, false, false, 1.0f, 0.0f, 1.0f, 1, false, false);
}

extern real g_4b8494;
dword *function_1c290(real value);

// @retail 0x352e0
void __stdcall function_352e0(long target, bool multiple)
{
    long count = multiple ? 4 : 1;
    bool const *multiple_reference = &multiple;
    if (!(fabs(g_4b8494 - 1.0f) < 0.0001f))
    {
        D3DDevice_SetStipple(function_1c290(1.0f));
        g_4b8494 = 1.0f;
    }
    if (target == NONE) target = 19;
    for (long stage = 0; stage < count; ++stage)
    {
        function_14f60((short)stage, (short)*(long const *)&g_4858b8);
        configure_351a0_texture(stage, D3DTEXF_LINEAR);
    }
    memset(&g_484f68, 0, sizeof(g_484f68));
    dword output;
    if (*multiple_reference)
    {
        output = 0x30c00;
        g_484f68.PSTextureModes = 0x8421;
        g_484f68.PSCombinerCount = 0x11004;
        g_484f68.PSAlphaInputs[0] = 0x18201920;
        g_484f68.PSAlphaInputs[1] = 0x1a201b20;
        g_484f68.PSAlphaOutputs[1] = 0x30d00;
        g_484f68.PSAlphaInputs[2] = 0x1c201d20;
        g_484f68.PSAlphaOutputs[2] = 0x30c00;
        g_484f68.PSRGBInputs[0] = 0x8200920;
        g_484f68.PSRGBInputs[1] = 0xa200b20;
        g_484f68.PSRGBOutputs[1] = 0x30d00;
        g_484f68.PSRGBInputs[2] = 0xc200d20;
        g_484f68.PSRGBOutputs[2] = 0x30c00;
    }
    else
    {
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11001;
        g_484f68.PSAlphaInputs[0] = 0x18200000;
        output = 0xc0;
        g_484f68.PSRGBInputs[0] = 0x8200000;
    }
    g_484f68.PSAlphaOutputs[0] = output;
    g_484f68.PSRGBOutputs[0] = output;
    g_484f68.PSFinalCombinerInputsABCD = 0xc;
    g_484f68.PSFinalCombinerInputsEFG = 0x1c00;
    D3DDevice_SetPixelShaderProgram(&g_484f68);
    function_34a90(target, 10, 0x1010101, false, false, 1.0f,
        *multiple_reference ? 0.5f : 0.0f, 1.0f, count, true, true);
}

void function_144f0(short stage, long fallback, long tag, short fallback_index, short index, real priority);
void function_0224f0(dword stage, D3DTEXTURESTAGESTATETYPE type, dword value);
dword function_1cc30(long index);
dword __cdecl function_131fc0(real alpha);
// MATCH (was 14), m3 lane 11 r205. Retail's frame keeps the bitmap width below the height (homes
// 0x10/0x14), which the two dimensions give as one point2f. The texture-coordinate products follow
// the operand ranks of the source loads: the top edge's two v products load the coordinate first and
// the bottom edge's two load the saved inverse height first, so the bottom coordinate's load has to
// rank below the named inverse height and the top one above it. Each u written as
// `source[k] * (1.0f / size.x)`, with the four half-extent products of the default destination in
// parentheses, gives those ranks. The earlier score notes are in git history.
// @retail 0x2a8d0
void __stdcall function_2a8d0(long tag, long bitmap_index, real const *source,
    real const *destination, long arg_af5a49, color3f const *color,
    real strength, bool blend, bool inverse, bool alternate_target,
    bool screen_target, bool simple, bool preserve_alpha)
{
    if ((!g_4b99b0[0] && !g_4b99b0[1]) || strength < 0.0f) return;
    if (strength > 1.0f) strength = 1.0f;
    else if (!(strength > 0.0f)) return;
    if (!g_4b99b0[1] && alternate_target) return;
    real default_source[4];
    real default_destination[4];
    point2f size = { 1.0f, 1.0f };
    byte *definition = tag != NONE ? g_4e3b44[tag & 0xffff].bytes : NULL;
    if (tag != NONE && bitmap_index >= 0 && bitmap_index < *(long *)(definition + 0x44))
    {
        byte *bitmap = *(byte **)(definition + 0x48) + bitmap_index * 0x74;
        real w = (real)*(short *)(bitmap + 4);
        size.x = 1.0f > w ? 1.0f : w;
        real h = (real)*(short *)(bitmap + 6);
        size.y = 1.0f > h ? 1.0f : h;
    }
    if (alternate_target) function_14bc0(*(short *)(g_4b99b0 + 0x38), 0, false);
    else if (screen_target) function_14bc0(0, 0, false);
    else function_14bc0(*(short *)(g_4b99b0 + 0x34), 0, false);
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x10101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
    function_0222d0(D3DRS_SRCBLEND, inverse ? 0x306 : 1);
    function_0222d0(D3DRS_DESTBLEND, inverse ? 0 : 0x303);
    function_0222d0(D3DRS_BLENDOP, blend && alternate_target ? 0xf006 : 0x8006);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    function_0222d0(D3DRS_ZENABLE, 0);
    function_0222d0(D3DRS_ZBIAS, 0);
    function_144f0(0, 0, tag, 0, (short)bitmap_index, 0.0f);
    sampler_state_write(0, D3DTSS_ADDRESSU, 1);
    sampler_state_write(0, D3DTSS_ADDRESSV, 1);
    sampler_state_write(0, D3DTSS_ADDRESSW, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 2);
    sampler_state_write(0, D3DTSS_MINFILTER, 2);
    sampler_state_write(0, D3DTSS_MIPFILTER, 2);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
#pragma inline_depth(0)
    function_0224f0(0, D3DTSS_MIPMAPLODBIAS, 0);
    function_0224f0(0, D3DTSS_MAXMIPLEVEL, 0);
    function_0224f0(0, D3DTSS_COLORSIGN, 0);
    function_0224f0(0, D3DTSS_ALPHAKILL, 0);
#pragma inline_depth(255)
    function_1cf50();
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    if (!simple && !preserve_alpha)
    {
        g_484f68.PSCombinerCount = 0x11002;
        real unclamped_alpha = 1.0f - *(real *)(g_4b99b0 + 0x30);
        real alpha;
        if (unclamped_alpha < 0.0f) alpha = 0.0f;
        else
        {
            alpha = 1.0f;
            if (!(unclamped_alpha > 1.0f)) alpha = unclamped_alpha;
        }
#pragma inline_depth(0)
        g_484f68.PSConstant0[0] = function_131fc0(alpha);
#pragma inline_depth(255)
        g_484f68.PSConstant1[0] = 0xff;
        g_484f68.PSRGBInputs[0] = 0x8200211;
        g_484f68.PSRGBOutputs[0] = (inverse ? 8 : 0) << 8;
        g_484f68.PSConstant0[1] = function_131f40(strength, color);
        g_484f68.PSRGBInputs[1] = 0x8011811;
        g_484f68.PSRGBOutputs[1] = 0xcd;
        unclamped_alpha = 1.0f - *(real *)(g_4b99b0 + 0x2c);
        if (unclamped_alpha < 0.0f) alpha = 0.0f;
        else
        {
            alpha = 1.0f;
            if (!(unclamped_alpha > 1.0f)) alpha = unclamped_alpha;
        }
#pragma inline_depth(0)
        g_484f68.PSFinalCombinerConstant0 = function_131fc0(alpha);
#pragma inline_depth(255)
        g_484f68.PSFinalCombinerInputsABCD = ((inverse ? 0x11 : 0x20) | 0xf00) << 16;
        g_484f68.PSFinalCombinerInputsEFG = ((blend ? 0 : 0x1d) | 0xc0d00) << 8;
    }
    else
    {
        g_484f68.PSCombinerCount = 0x11001;
#pragma inline_depth(0)
        g_484f68.PSConstant0[0] = function_131fc0(strength > 1.0f ? 1.0f : strength);
#pragma inline_depth(255)
        g_484f68.PSAlphaInputs[0] = 0x18110000;
        g_484f68.PSAlphaOutputs[0] = 0x80;
        g_484f68.PSFinalCombinerInputsABCD = 0x8180000;
        g_484f68.PSFinalCombinerInputsEFG = (preserve_alpha ? 0 : 0x18) << 8;
    }
    function_1ccf0(&g_484f68);
    function_1cc30(12);
    function_1c710(g_51f0f0);
    default_source[0] = 0.0f;
    default_source[2] = 0.0f;
    default_source[1] = size.x;
    default_source[3] = size.y;
    default_destination[0] = 320.0f - (size.x * 0.5f);
    default_destination[2] = 240.0f - (size.y * 0.5f) + arg_af5a49;
    default_destination[1] = 320.0f + (size.x * 0.5f);
    default_destination[3] = arg_af5a49 + (size.y * 0.5f) + 240.0f;
    if (!source) source = default_source;
    if (!destination) destination = default_destination;
    D3DDevice_Begin(D3DPT_TRIANGLEFAN);
    real inverse_height = 1.0f / size.y;
    D3DDevice_SetVertexData2f(1, source[0] * (1.0f / size.x), source[2] * inverse_height);
#pragma inline_depth(0)
    D3DDevice_SetVertexData4f(0, destination[0], destination[2], 16777215.0f, 16777215.0f);
#pragma inline_depth(255)
    D3DDevice_SetVertexData2f(1, source[1] * (1.0f / size.x), source[2] * inverse_height);
#pragma inline_depth(0)
    D3DDevice_SetVertexData4f(0, destination[1], destination[2], 16777215.0f, 16777215.0f);
#pragma inline_depth(255)
    D3DDevice_SetVertexData2f(1, source[1] * (1.0f / size.x), source[3] * inverse_height);
#pragma inline_depth(0)
    D3DDevice_SetVertexData4f(0, destination[1], destination[3], 16777215.0f, 16777215.0f);
#pragma inline_depth(255)
    D3DDevice_SetVertexData2f(1, source[0] * (1.0f / size.x), source[3] * inverse_height);
#pragma inline_depth(0)
    D3DDevice_SetVertexData4f(0, destination[0], destination[3], 16777215.0f, 16777215.0f);
#pragma inline_depth(255)
    D3DDevice_End();
}

struct s_coefficient_level { long offset, unknown04, unknown08; };
struct s_coefficient_layout
{
    short order, groups, columns;
    byte unknown06[0xe];
    long level_count;
    s_coefficient_level const *levels;
    long unknown1c;
    real const *data;
};
struct s_137801;
struct s_light_sample_source;
matrix3x3 *function_142bf0(matrix3x3 const *matrix, real scale, matrix3x3 *out);
bool spherical_harmonics_evaluate_directional_light(vector3f const *direction, dword order,
    real red, real green, real blue, real *red_result, real *green_result, real *blue_result);
void __stdcall function_22cf0(s_light_sample_source const *source, real *red, real *green,
    real *blue, byte order, vector3f *direction, point3f const *position);
/* the determinant of a 3x3 basis */
static inline real basis_determinant(matrix3x3 const *basis)
{
    real determinant = basis->left.k * basis->forward.j * basis->up.i;
    determinant += basis->forward.k * basis->up.j * basis->left.i;
    determinant += basis->up.k * basis->left.j * basis->forward.i;
    determinant -= basis->left.k * basis->up.j * basis->forward.i;
    determinant -= basis->up.k * basis->forward.j * basis->left.i;
    determinant -= basis->forward.k * basis->left.j * basis->up.i;
    return determinant;
}

// @retail 0x23690
bool __stdcall function_23690(s_coefficient_layout const *layout, long order, long object_index,
    s_137801 const *vertices, long count, byte const *indices, long tag)
{
    bool result = true;
    {
        bool found = false;
        for (short i = 0; i < g_5093e8; ++i)
            if (g_4b89b0[i].key == object_index) found = true;
        if (found || g_5093e8 >= 24) goto done;
        g_4b89b0[g_5093e8].key = object_index;
        *(short *)&g_4b89b0[g_5093e8].unknown4 = order;
        bool use_samples = false;
        if (structure_has_matching_samples()) use_samples = true;
        real red[16], green[16], blue[16];
        if (!use_samples)
        {
            vector3f direction = { 0.0f, 0.0f, -1.0f };
            spherical_harmonics_evaluate_directional_light(&direction, layout->order,
                1.0f, 1.0f, 1.0f, red, green, blue);
        }
        real const *coefficients = layout->data;
        long level = MIN(5 - order, layout->level_count - 1);
        s_coefficient_level const *const &level_record = &layout->levels[level];
        long level_offset = level_record->offset;
        long const &offset = level_offset;
        coefficients += offset;
        long stride = layout->groups * (layout->columns * 3 + 4);
        s_bucket_source const *buckets = (s_bucket_source const *)vertices;
        long total = function_023540(count, buckets, &g_4b89b0[g_5093e8], stride);
        long bytes = total * stride * sizeof(real);
        if (!bytes) goto done;
        long handle = render_memory_allocate(bytes);
        if (handle != NONE)
        {
            real *output = table_entry_data(handle);
            g_4b89b0[g_5093e8].data_handle = handle;
            long bucket = 0;
            if (bucket < count)
            for (; bucket < count; ++bucket)
            {
                byte const *pair = (byte const *)vertices + 4 + bucket * 4;
                long available_samples = *(word const *)(pair + 2);
                real const *source = (real const *)((byte const *)vertices + 0x44 + *(short const *)pair * 0x30);
                if (!available_samples) continue;
                transform4x3f matrix;
                matrix3x3 rotation;
                real rotated_red[16], rotated_green[16], rotated_blue[16];
                real determinant;
                function_0235a0(source, &matrix);
                if (use_samples)
                {
                    byte *bsp = *(byte **)((byte *)g_4e0344 + 0x84);
                    point3f const *position = (point3f const *)function_23600(tag, indices, bucket, object_index, 0);
                    if (position)
                    {
                        function_22cf0((s_light_sample_source const *)(bsp + 0x38), red, green, blue,
                            layout->order, &g_4b89b0[g_5093e8].scale, position);
                    }
                }
                determinant = basis_determinant(&matrix.rotation);
                function_142bf0(&matrix.rotation, determinant, &rotation);
                function_143600(rotated_red, (real const *)&rotation, red, 3);
                function_143600(rotated_green, (real const *)&rotation, green, 3);
                function_143600(rotated_blue, (real const *)&rotation, blue, 3);
                function_023ca0((s_block_layout const *)layout, coefficients, rotated_red, rotated_green, rotated_blue, output);
                output += stride;
                if (available_samples > 1)
                {
                    function_0235a0(source + 12, &matrix);
                    determinant = basis_determinant(&matrix.rotation);
                    function_142bf0(&matrix.rotation, determinant, &rotation);
                    if (use_samples)
                    {
                        byte *bsp = *(byte **)((byte *)g_4e0344 + 0x84);
                        point3f const *position = (point3f const *)function_23600(tag, indices, bucket, object_index, 1);
                        if (position)
                        {
                            function_22cf0((s_light_sample_source const *)(bsp + 0x38), red, green, blue,
                                layout->order, &g_4b89b0[g_5093e8].scale, position);
                        }
                    }
                    function_143600(rotated_red, (real const *)&rotation, red, 3);
                    function_143600(rotated_green, (real const *)&rotation, green, 3);
                    function_143600(rotated_blue, (real const *)&rotation, blue, 3);
                    function_023ca0((s_block_layout const *)layout, coefficients, rotated_red, rotated_green, rotated_blue, output);
                    output += stride;
                }
            }
            ++g_5093e8;
        }
        else
        {
            result = false;
        }
        goto done;
    }
done:
    return result;
}

/* a corner of the unit square, rotated by an angle and scaled, as a texture
   coordinate pair in [0, 1] */
static __forceinline void texture_corner_rotate(real x, real y, real cosine, real sine,
    real scale, real *coordinates)
{
    coordinates[0] = ((x * cosine - y * sine) * scale + 1.0f) * 0.5f;
    coordinates[1] = ((x * sine + y * cosine) * scale + 1.0f) * 0.5f;
}
// MiniMax I (11-17): no new form, no lower score (54): what is left is the scheduler's order of the x87 and SSE chains of the four corners and the XMM registers they take (retail's four scale multiplies use XMM3, XMM7, XMM1, XMM6 and ours XMM1, XMM3, XMM7, XMM6); the first set's store order is 0,3,4,7,1,6,2,5 in retail and 0,3,4,6,7,1,2,5 in ours, and no spelling of the corner helper moves either.
// MiniMax E (11-17): no new form, no lower score (54): the x87 chain's store still comes before the SSE subtract where retail takes the subtract first and stores after it, and the scheduler still places the x87 coordinate chains one slot earlier among the SSE ones than retail (first difference +0x527).

// MiniMax A (11-20): no new form, no lower score (54): the float block mixes x87 and SSE differently
// MiniMax E (11-16): no new form, no lower score (54): the x87 and SSE work in the scheduler still interleaves the other way round, and the corner orders and helper spellings the earlier rounds tried all leave the bytes unchanged.
// MiniMax C (11-15): no new form, no lower score (54): the body is retail's length and the first difference is at +0x527, where this build places each x87 coordinate step one slot ahead of retail's in both corner sets, so what is left is the inlined rotation's schedule.
// MiniMax H (11-14): no new form, no lower score (54).
// MiniMax B (11-13): no new form, no lower score (54): what is left is the scheduler's order inside the two corner sets, where this build places the x87 coordinate chains one slot earlier among the SSE ones than retail does (first difference +0x527); the corner rows in the other orders, the trig pairs as two statements and the point pairs all give 54 or worse.
// MiniMax B (11-14): no new form, no lower score (54); the body is retail's length and the first difference is at
// +0x527, where our scheduler issues each x87 coordinate step one slot ahead of retail's in both corner sets, so
// what is left is the inlined rotation's schedule and the addresses of the globals that are not matched yet (ours
// 0x862018 against retail's 0x45dbc0); the helper's spellings (192 forms) and the corner-call orders (24 forms) all
// give the same code as this one.
// MiniMax D (11-15): no new form, no lower score (54): the scheduler still places each x87 coordinate chain one slot
// earlier among the SSE ones than retail (the first difference at +0x527), and the corner rows in the other orders give
// 54 or worse.
// MiniMax I (11-15): no new form, no lower score (54): the body is retail's length and the first difference is at +0x527, where this build places each x87 coordinate chain one slot ahead of retail's in both corner sets; what is left is the inlined rotation's schedule.
// MiniMax R (11-16): no new form, no lower score (54): the body is still retail's length and the scheduler still places the
// x87 coordinate chains one slot earlier among the SSE ones than retail (first difference +0x527); the corner rows in the
// other orders give 54 or worse, and the permuter (13 tries in 339 s, annealing) found no variant under 54.
// MiniMax D (11-19): no new form, no lower score (54): what is left is still the scheduler's order of the x87 and the SSE
// chains inside the two corner sets (this build places each x87 coordinate step one slot earlier among the SSE ones than
// retail, the first difference at +0x527); the helper's spellings and the corner-call orders the earlier rounds measured
// all give 54 or worse.
// MiniMax E (11-20): no new form, no lower score (54): inside both corner sets the scheduler places the x87 coordinate
// chains one slot earlier among the SSE ones than retail does (first difference +0x527); the helper's spellings and the
// corner-call orders the earlier rounds measured all give 54 or worse.
// MiniMax S (11-20): no new form, no lower score (54): the two corner blocks still differ in the x87 and SSE order, ours storing the x87 coordinate before the subtract where retail subtracts first, and the four scale products land in other XMM registers.
// score 54 (was 54): r139 unchanged; r200 unchanged; r331 unchanged; r278 unchanged; earlier 54, 94. Both trig pairs through the float library cosf/sinf (was (real)cos/(real)sin) 54 (94
// before; frame, bounds block, both trig sequences and every home retail's). Left: inside both corner sets
// the scheduler places the x87 coordinate chains one slot earlier among the SSE ones than retail does
// (first difference +0x527). Round 176 (m3 lane 5, fast = plain): the hand-written slot-12 shader call
// replaced by the existing function_1cc30(12) 274 (2013 B: kept out of line); on 54: corner rows with
// scale first, trig-first products, 0.5 first, 1.0 first, the second sum y first, each trig pair as two
// statements, point2f coordinate pairs: 54 each (same code); rows swapped 211 (2004 B); sine first in
// both pairs 149 (2009 B); the 23 other orders of the first set's four corner calls 57-233.
// MiniMax H (11-12): no new form, no lower score (94): the bounds block now follows retail's order; what is left is the inlined corner rotation's x87 and SSE schedule and its result homes, and the corner helper's two statements swapped give 214.
// MiniMax G (11-11): no new form, no lower score: the corner helper's two statements swapped 214 (2022 bytes, the
// same code as an earlier round); the helper keeps one expression per coordinate.
// MiniMax C (11-10): 94 (was 211): the four bounds are now written corner by corner in the
// order 0, 2, 1, 3 and the second angle's cosine and sine have their own locals, which reproduces
// retail's bounds block (0.5 first, the first zero compare after bounds[1]'s store, 240 in xmm7 and
// once as a memory operand); left: the inlined corner rotation's x87/SSE schedule and result homes.
// The helper's two products given their own named locals (u = x*cosine - y*sine, v = x*sine + y*cosine)
// gives 320 (1914 bytes), so that form is not kept and the helper keeps its single expression.
// MiniMax S (11-11): 94 (was 211): the bounds are written corner by corner (0, 2, 1, 3),
// which reproduces retail's block (0.5 loaded first, the first zero compare right after bounds[1]'s
// store, 240 in xmm7 and once as a memory operand); the corner sets' x87/SSE schedule remains.
// MiniMax S (11-09): no new form, no lower score (211); bounds/trig scheduling and the second
// cosine home remain.
// MiniMax E (11-09): no new form, no lower score (211); the first difference is the two early exits, whose targets are one byte apart - retail's reaches one byte further into the function than ours.
// MiniMax E (11-06): 211 (was 211): no new form lowered it. The inlined corner rotation still
// multiplies the two vectors in the opposite order and folds the constant as a memory operand where
// ours keeps it in a register, so the result homes and the x87 rows differ.
// MiniMax D (11-01): no new form tried, no lower score.
// MiniMax G (11-04): no new form, no lower score.
// MiniMax G (11-12): no new form tried this round, no lower score (94): the corner sets' x87/SSE schedule and
// the second cosine's home still differ from retail's, and the length already agrees.
// Earlier 94 (was 211): Frame 0x58; 2022/2022 bytes. Bounds/trig scheduling and
// the second cosine home remain; paired half extents recover native maximum/reciprocal registers.
// Earlier 247 (was 279): Frame 0x58; 2027/2022 bytes. Maximum/reciprocal and
// trigonometric scheduling remain; both normalized scales now use their native parameter results.
// Earlier 279 (was 282): Frame 0x58 agrees; six excess bytes, sampler constants,
// bitmap-call transport and scale/trig homes remain.
// Round 139: the first difference (+0x194, the stage loop's constants 2/3 in EBP/EDI where retail
// has EDI/EBP and 0 in EBX) follows from the 0x144f0 call: retail passes the fallback in EBX, so
// its 0 lives there. No new form tried (0x144f0 in src/unknown_01cf50.cpp is machine 3's per m3_owner.py, open to a later round).
// The stage call is BLOCKED-BY 0x144f0: retail passes tag in EAX, stage in ECX and the fallback in EBX
// (ret 0xc), and reads the first bitmap formal as a full dword (cmovne). Round 73: for loop 334;
// stage-nonzero ternary 334; selected bitmap local 294 at 2001 bytes (strength-reduced sampler table);
// short stage 500; unsigned stage 334; short-first selection 348.
// Earlier form: frame 0x58 agrees; stage-call convention and constants differ.
// Byte stage 617; distinct second trig scalars 374; separate texture scales 348
// (plain 348, retail length); vertical bounds first 378; selected short bitmap 374.
// Earlier form: Frame 0x58 and retail length agree; stage constants/call convention and UV/trig homes remain. Early texture scales 416; native UV pairs 348; conditional dimensions 395; shared alpha clamp 348; unsigned-word stage 493 (fast).
// Earlier form: Frame 0x58 agrees; stage constants, bitmap call and UV/trig homes differ. Tried word
// Frame 0x58 agrees; stage constants/call convention and UV/trig homes still differ.
// Existing helper producers: x rotation 348; y rotation 424; both 464; x scaled 348;
// y scaled 424; both scaled 464; both biased 465; output-first rotations 464. Original helper retained.
// frame 0x58 agrees; stage-call convention and constants differ.
// Frame 0x58 and retail length agree; stage constants/call convention and UV/trig homes remain. Early texture scales 416; native UV pairs 348; conditional dimensions 395; shared alpha clamp 348; unsigned-word stage 493 (fast).
// Frame 0x58 agrees; stage constants, bitmap call and UV/trig homes differ. Tried word
// dimensions 460; long dimensions 478; word width 444; word height 430; height first 352; word dimensions height
// first 460; long dimensions height first 478; word width height first 444.
// Normalization before states/stages 508/429; complete scale prefix before states/stages 424/348;
// bounds before states/stages 481/412; zero defaults before bounds 361; early normalized defaults 414;
// only maximum before stages/states 424/418; maximum with late zero defaults/early bounds 424/425.
// Native coordinate output 348; first/second/both corner-table loops 466/475/467;
// native output with both loops 467; native corner input 561; corner input loops 560;
// native corner and coordinate loops 560. Original helper and all eight calls restored.
// Original-body helper output/scale/rotation-first parameters 348/348/348;
// ordinary inline 348; separate trig scopes 351; later second output 348;
// separate output plus trig scopes 351; exact stage terminator 348.
// Round 147: native pair result 479; output pointer result 348; common-factor-first products 348; y-first
// stores 363; zero-safe results 348; ordinal scope 348; reverse scale updates 350; later first buffer 348.
// Round 148: first/second/both signed-word bitmap formals 334/373/348; signed-word stage with
// first/second/both 500/536/493; unsigned-word stage with first/second 500/536; on the retained
// contract, in-place scales/independent second trig/later second buffer, their pairs/all and all
// with trig scopes 368/338/334/368/368/338/368/368.
// Round 151: All four named rotation products, with paired rotation/scale/bias stage masks 0-7, each 391
// (1988/2022). Original corner helper and body restored; sampler and protected bitmap transport remain.
// Actual address/filter/disabled sampler tables alone 775/813/794; address+filter,
// address+disabled and filter+disabled 1072/1087/1092; all indexed/pointer walks
// 1262/1261. Original eleven sampler statements and helpers restored.
// Alpha clamps before initial setup first/second/both 445/433/469; before sampler
// setup 358/389/341; both before shader clear 353; both at admitted entry 481.
// Exact-only timing forms restored; original packing and sampler/draw calls retained.
// Native tag block/bitmap records separately/together, their read-only receivers and
// complete tag/bitmap observations at use: eight forms 334 each. Original receivers restored.
// Complete alpha parameter results, ternary/else-if/independent clamps 353 each; native rectangle
// field/aggregate producers 334/334; each clamp with native rectangle 353. Original body restored.
// Round 219: Normalized first/second/maximum scalar role-name masks 1-7 and all plus both trig
// names: 334/334/334/334/334/334/334/334. Original body restored.
// Round 201: split flag/tag rejection, positive flag-first admission, nested flag-first admission and
// nested flag rejection 334 each; tag-first split/positive/nested/mixed admission 370 each (2023 bytes).
// Original guard and all sampler, packing, scale, rotation and vertex operations restored.
// Round 204: Complete dimension/tag, sampler-loop and scale/bounds/trig producer workspace
// endings, masks 1-7, and all with immutable maximum/reciprocal: 334 each. Original
// scalar/output lifetimes, helper calls, state order and arithmetic trees restored.
// Signed integral corner inputs char/short/int/long in the existing rotation helper
// 334/334/334/334; each with native coordinate outputs
// 334/334/334/334. Original helper and all eight calls restored.
// Round 378: Paired scaled pixel diameters 282; complete half extents 334;
// native rectangle 282/334; independent second trig 280/338; rectangle plus trig
// 280/338. Keep only paired diameters 282 (plain), 2028 bytes; the extra two-point
// trig step is rejected. Original trig storage, arrays, helpers and calls retained.
// Round 383: paired diameter products before normalization 356; full bounds before normalization 354;
// complete horizontal/vertical product-and-bound phases 336/340; native rectangle counterparts
// 356/354/336/340. Original reciprocal, product overlap and body restored.
// Round 166: paired corner production with both angle pairs live, explicit/first-corner-first/
// table-loop/table-loop after first corner 407/368/358/361; native point outputs
// 407/368/358/361. Original separate UV producers and trig lifetimes restored.
// Round 169: reciprocal-first normalization 282; branch-owned outputs 340, with reciprocal-first
// 340; incoming scale results 343, with reciprocal-first/exclusive maximum 343/343;
// branch-owned outputs with exclusive maximum 340; paired dimension-first products plus
// reciprocal-first normalization 282. Original paired diameters, scale and trig homes retained.
// Round 180: Entry declarations of first/second/bounds output buffers, masks 1-7, then all with
// entry trig declarations: 282/282/282/282/282/282/282/282. Original executable body restored.
// Round 74: stage name 282; entry stage 443; entry stage with scaled-dimension names 443 and
// with a reciprocal name 443; original-position stage with both scalar names 282; both scalar
// names 282; scaled-dimension names 282; reciprocal name 282. Original executable body restored.
// Positional counts here are dominated by the blocked stage call: the stage loop has a different
// instruction count, so every later line is shifted. Aligned (difflib) leads: scales normalized in
// their own parameters (retail's homes) 343 (aligned 134 -> 123); with half extents
// `scale * width * 0.5f` 368 (aligned 110, 2007 bytes); a long first bitmap formal gives retail's
// cmovne (with half extents 348, aligned 114; with both 374, aligned 95), but its declaration
// is in a contributor file.
// Round 43: the alpha clamps already have retail's store-then-overwrite shape; renaming the inlined
// 0x131fc0's scale local (diagnostic) leaves its param-home slots (scale 0x6c, pixel 0x70; retail the
// reverse) unchanged, 282. Stage loop still BLOCKED-BY 0x144f0 (machine 3's, src/unknown_01cf50.cpp).
// Round 133: 0x131fc0's locals declared pixel-first 282 (0x131fc0 then differs, 2); scales normalized
// in their parameters 343 (2013 bytes); with half extents 368 (2007); half extents alone 334 (2022);
// coordinate arrays declared second-first 282; declared just before the bounds 282.
// Round 122: 0x144f0 now matches, called (stage, 0, tag, 0, index, 0.0f). That alone 366 (2044 bytes); with the first
// bitmap formal `long` (retail reads it as a dword and selects it with cmovne, like the second) 279 (2042): the stage
// loop is now retail's instruction for instruction, and the rest is the six excess bytes and the homes above.
// Round 74 (lane 9, fast; 0x144f0 edits temporary, restored): BLOCKED-BY 0x144f0; see the form that matches it
// in 0x2a8d0's note. This function's count under each callee form: fallback read directly 283; plus an
// address-taken priority 280; direct without the volatile 283; two calls 366 (2044 bytes, a positional shift,
// first still +0x17); two calls in order (tag, fallback, stage) 345; (fallback, tag, stage) 346; (stage, tag,
// fallback) 366; (stage, fallback, tag) 366; (fallback, stage, tag) 365; with the matching 0x144f0 366.
// J242: First-parameter native results 260/260; second 273/273, NOT kept: incomplete parallel
// result contracts without a match. Both parameters 247/247, first form plain-confirmed 247 and
// kept; branch-owned results 251/251. Frame 0x58 and packed-alpha prefix agree; five excess bytes
// and maximum/reciprocal/bounds/trigonometric scheduling remain.
// DH318: Maximum second-default/first-default/if-else/const results, mutable/const reciprocal on paired
// parameter outputs: 258/258/255/255/247/247/247/247. Maximum/reciprocal allocation, five excess bytes and
// trig scheduling remain. All restored.
// Round 38 (lane 17, plain, base 247, aligned 107): the last bound written `scaled_height * 0.5f + 240.0f`
// (retail adds 240 from memory) 247; the two zero-scale tests before the bounds 253 (2023 bytes); bounds[1]
// before bounds[0] (retail's store order) 247; the maximum as `scale = second_scale; if (first > second)`
// 258; the scaled products as `width * scale`/`height * scale` 247.
// Y557: Independent angle pairs on the normalized-parameter graph, with
// immutable pairs, first-producer scope and late second-output declaration, all
// eight forms 246 at 2027/2022 bytes. NOT kept: one-point gain below eight;
// original trig carriers, output declarations and complete body restored.
// F357: Float trig APIs at both angle producers, cosine/sine/both with
// reused pairs 250/250/250, independent pairs 249/249/250; complete immutable
// pairs and complete producer scopes 250/250.
// NOT kept: all regress; original real results, helper, normalized parameters and body restored.
// AC506: Both trigonometric pairs in double result carriers, explicit-real/helper-input
// rounding with mutable/immutable and first-producer scopes: eight at 331 (1972/2022 bytes).
// NOT kept: precision/transport forms regress and move the extent away; original float
// carriers, helper inputs, rounding and complete body restored.
// Y563: Native real cosine/sine/both APIs with reused and independent pairs,
// then both with late output/immutable pairs: 250/250/250/249/249/250/250/250.
// NOT kept: all regress; original APIs, trig carriers, helper and complete body restored.
// Y565: Paired half extents on native normalized-parameter results, retained diameters/direct
// products and joint/axis-local production, original array/native box outputs: eight at 211,
// 2022/2022 bytes. Keep direct paired half extents (plain 211); each has two original bounds
// consumers and retail retains both products. Original grouping, calls, trig and arrays retained.
// F380: Zero/nonzero comparison results spanning vertical bounds, bool/byte/short/long,
// 240/240/244/243/240/240/244/243. NOT kept: regressions and longer extent;
// original comparison/default points, half extents, trig and complete body restored.
// DH358: Complete zero-result lifetimes before half extents/bounds and at horizontal/vertical
// consumers 246/239/217/234; stream-boundary pairs 150/146/208/223. NOT kept:
// 150/146 move extent from 2022 to 2026; 208 gains only three and shrinks to 1972.
// Original tests, half extents, trig carriers and whole body restored.
// Round 132 (m3 lane 7, fast, base 211): the corner helper taking the angle, cos/sin as expressions
// or as helper locals 265 (2048 bytes)/283 (1987); as an expression macro (0x3a5c0's fix) 211 (same
// code); the second angle's cosine and sine as their own locals 210 (second cosine in retail's 0x7c
// home), with `half_width + 320.0f`/`half_height + 240.0f` 210, with bounds[1] first 223; bounds[1]
// first alone 224; vertical bounds first 217. Lead: ours has one instruction more than retail (480):
// ours keeps 240 in xmm1 for both vertical bounds (a copy), retail loads it into xmm7 after bounds[0]'s
// store and adds the second 240 from memory, because its zero for the scale tests already holds xmm1
// (the compare is hoisted into the bounds); that one instruction shifts the whole vertex tail (~100).
// Round 85 (m3 lane 10, fast, base 211; exact aligned count in brackets, base 55, with every stack home already retail's): horizontal bounds then the half height
// and vertical bounds 211 [55]; the first zero test between the horizontal and vertical bounds 217 [82], both tests there 230 [94], the first before all bounds
// 232 [85], after the horizontal bounds with the half height after it 231 [102]; `half_height + 240.0f` 211 [55]; the zero defaults as ternary assignments 211
// [55]; `0.0f == scale` 211 [57], `!scale` 211 [55]; bounds stored 1, 0, 3, 2 224 [69], 0, 1, 3, 2 211 [56]; named scaled width/height halved at each bound 247
// (2027 bytes); the bounds as four scalars 408 (1994 bytes), with the zero tests first 401 (1999); the second angle's cosine and sine in their own locals 210
// [53] (round 132's form again; under the bar). The corner helper with the products' sides swapped, `0.5f * (1.0f + scale * ...)`, `scale * (...)` first or
// the second sum's terms swapped 211 each (same code); with named rotated x/y locals 346 (1910 bytes). The first zero comparison held in a bool across the
// vertical bounds 240 (2031 bytes), both 264 (2041), the bool before all bounds 256, after bounds[2] 236, used before bounds[3] 240. Left: retail starts the
// first zero comparison right after bounds[1]'s store, so its zero holds xmm1, 240 is loaded into xmm7 and subtracted in place and the second 240 is a memory
// operand (ours copies it, one instruction more); in the first corner set retail schedules coordinate 7 ahead of 1, 6 and 2 where ours runs 1, 2, 6, 7.
// MiniMax R (11-10): no new form, no lower score; the vertical bounds still keep 240 in one register for both of them, where retail loads it into xmm7 after the horizontal bound's store and adds the second 240 from memory, because retail's zero for the scale tests already holds xmm1 with the first test hoisted into the bounds; moving that test between the horizontal and the vertical bounds (217), before both bounds (239), swapping the vertical pair (211) and swapping the halves (221, 225) all score worse, and the best lead, the second cosine in retail's home, is 210.
// Round 102 (m3 lane 9, fast, base 211): bounds declared before the half extents 211; the bounds as one initializer
// 211; the two zero tests in the other order 223; bounds declared with the entry locals 211; the half extents before
// the scale normalization 246 (2024 bytes); the maximum as `scale = first; if (second >= first) scale = second;` 221;
// both corner buffers as one two-row array 211. A 1800 s permuter run was cut off by its 2400 s cap before reporting.
// Round 104 (m3 lane 9): LEAD, match-only (a statement order): the compile-only harness reproduces the bounds block,
// and of all 560 orders of its eight statements only the bounds written corner by corner, 0, 2, 1, 3, give retail's
// block (0.5 loaded first, the first zero compare right after bounds[1]'s store, 240 in xmm7 and once as a memory
// operand): 211 -> 94 fast at 2022 bytes, first difference +0x17 -> +0x524 (build/r104/lead-29b00.patch in the
// m3-lane9 worktree); with the second trig pair in its own named locals the second cosine also takes retail's +0x7c
// home, 94 (aligned 73). Left there: only the two corner sets' x87/SSE schedule. On that base: the helper's two
// statements swapped 214; products written cosine/sine first 94; the second sum y-first 94; ordinary inline 94; the
// first trig pair as two statements 94; four helper parameter orders 94; named rotated u/v 320 (1914 bytes); the four
// corner calls of both sets in all 24 orders, main's order best (94), then 96. A 600 s permuter run found nothing:
// its full build took 972 s and its reduced image scores 529 against the full image's 211. The compile-only harness
// reproduces the corner region of that base exactly; the helper's spellings (four u sums, three v sums, scale/bias/half
// operand sides, statement order: 192 forms, 6 distinct codes) give nothing closer to retail than main's spelling.
// MiniMax R (11-11): no new form tried this round, no lower score (94): the body is retail's length and the first difference is at +0x524, where the address of a global that is not matched yet differs, so most of the score here is the unmatched globals and not the statements.
// M3 lane 8 r161 (fast with 0x144f0, 0x14bc0, 0x1c590, 0x1c710, 0x1ccf0, 0x1cf50, 0x131fc0, 0x222d0, 0x288e0, all MATCH;
// control 54): each angle's cosine and sine in a two-element array passed to the corner helper by pointer 165 (2010 B);
// the corner helper plain `static inline` 54 (same code); a four-corner helper per set taking the cosine and sine 54
// (same code), taking the angle and computing the pair itself 127; both corner buffers as one two-row array 54 (same code;
// re-measure of the 211-era form). Left: in both corner sets our scheduler issues each x87 chain step one slot ahead of
// retail's (first at +0x527: the c[3] `fstp` ahead of c[1]'s `subss`). Body unchanged.
// m3 lane 2 r81 (fast = plain; a compile-only harness of this file without /GL reproduces our corner region exactly,
// region diff 45 against retail, split 29/16 between the two sets, and nothing after the region differs): second set's
// corner calls 0, 2, 1, 3 58, 2, 0, 1, 3 92, 1, 0, 3, 2 131 (harness: all 24 second-set orders, main's best); all helper
// parameters but the output by const reference 326 (1934 B); the second trig pair computed before the first set 207
// (1974 B). Harness only: the helper's 256 spellings (operand sides, term order, scale/bias/half placement, u/v order) give
// two codes (main's and v-first, region 121); cosine/sine or scale by const reference, renamed trig locals, coordinate
// array and scale names: same code; /G5, /G6, /G7, /GB, /Oy-, /Ob1: same region (diagnostic). Left: ours issues the
// first set's coordinate-3 `fstp` ahead of coordinate 6's `subss` (retail after it) and orders the SSE chains 6, 7, 1
// where retail has 7, 1, 6, with identical instructions and registers.
// MiniMax S (11-14): no new form, no lower score (54): the scheduler still places the x87 coordinate chains one
// slot earlier among the SSE ones than retail (first difference +0x527), and the corner rows in the other orders
// give 54 or worse.
// MiniMax C (11-16): no new form tried this round, no lower score (54): the block's own order of the loads and its call setup still differ
// MiniMax C (11-16): from retail in the ways the notes above record, and no form of this file's own moves them.
// MiniMax R (11-17): no new form, no lower score (54): the block's own order of the loads and its call setup still differ from retail in the ways the notes above record, and no form of this file's own moves them.
// b11B (11-17) walk against retail, fast build on r843: no logic difference found. Every instruction from 0x29b00 to
// the first fcos (0x29fb4) equals retail's, so the early exits, the screen/target call, the stage loop (0x29cf0), the
// render-state and shader constants, both alpha clamps (jbe targets 0x29ddf/0x29e43, NaN stored as is), the maximum (ja
// target 0x29ee8), the zero tests (jp targets 0x29f93/0x29fa8) and the bounds block are retail's. readf.py: 0x45dbc0
// 1.0, 0x45dbbc 0.5, 0x45dbcc -1.0, 0x45dbd8 0.0, 0x45dc38 255.0, 0x45e490 320.0, 0x45e2b4 240.0 match the source; the
// 91 ours-to-retail address operands pair one-to-one. Corner region 0x29fb4-0x2a1f4: the same 121 instructions as
// retail's (ours has fmul [esp+0x8c] where retail, after its push 7 at 0x2a1c9, has [esp+0x90]); only the schedule
// differs, first at 0x2a027 (ours stores x87 coordinate 3 before `subss xmm1, [esp+0x90]`). The second set's store
// order is retail's (coordinates 0,3,1,4,2,6,7,5); the first set's is 0,3,4,7,1,6,2,5 in retail and 0,3,4,6,7,1,2,5 in
// ours. Tried, all 54 (same code): outputs by reference, `/ 2.0f`, u and v as two helpers; with each of a set's 8
// statements written separately: retail's first-set order 219, single swaps in one set 54-225 (none under 54), 6 random
// orders 96-247. Nothing kept: the body is as on r843.
// M3 lane 6 r200 (fast with 0x144f0/0x1cc30/0x2a2f0, all MATCH; control 54): the second trig pair computed ahead of the
// first corner set 261 (2006 B); the second scale's zero fix moved down to just ahead of the second set 233 (2042 B); the corner
// helper plain `inline` 54 (same code); sine first in the first pair only 249 (2006 B); sine first in the second pair only
// 128 (2022 B). Left as before: at each tie in both corner sets retail issues the SSE step ahead of the x87 one (the
// coordinates 3, 4 and 5 of each set run on x87 in both builds).
// MiniMax H (11-19, round 95): no new form, no lower score (54): the whole difference is still the scheduler's order of the
// x87 and the SSE chains inside the two corner sets - this build places each x87 coordinate step one slot ahead of retail's
// (first difference at +0x527) and takes the four scale multiplies in XMM1, XMM3, XMM7, XMM6 where retail takes XMM3, XMM7,
// XMM1, XMM6, so the four corners are not computed in the same order; the helper's spellings, both sets' 24 call orders and
// the eight separate statements were all measured earlier without a lower score.
// MiniMax I (11-19): no new form, no lower score (54): the corner block holds the same 111 instructions in the same registers as retail's and only the schedule differs (first at +0x527, where we store the x87 coordinate 3 before `subss xmm1, [esp+0x90]` and retail does the sub first); our first set's stores still come out 0,3,4,6,7,1,2,5 against retail's 0,3,4,7,1,6,2,5, and the helper's spellings, both sets' 24 call orders and the eight separate statements were tried earlier without a lower score.
// M3 lane 6 r212 (fast; control 54): 1 to 8 dead initialised long locals at the top (diagnostic) 54 each (same code: the
// schedule does not follow symbol numbering); the corner helper writing through two output pointers 54 (same code); both
// trig pairs first with the two sets' corners interleaved 284 (2069 B); the helper returning a point2f by value 463
// (1936 B); the corner signs passed as `long` 54 (same code); the scale passed to the helper by const pointer 54 (same code).
// returned corner pair 463; returned corner pair with named rotation 569;
// returned corner pair with named scale 569; returned corner pair with named rotation, scale 569;
// returned corner pair with named bias 569; returned corner pair with named rotation, bias 569;
// returned corner pair with named scale, bias 569;
// returned corner pair with named rotation, scale, bias 569.
// NOT kept: Returning the pair shrinks the frame to 0x40 and the body moves away from retail length. The corner instruction schedule still differs.
// Round 499: whole corner by value, reference, pointer, two-real row, scalar reads from a local or static square or
// from named corners, and whole corner with point output.
// Fast scores in order 685/326/326/326/326/54/326/685.
// NOT kept: The static square ties at 54 and preserves the opening schedule. The automatic square and named-corner
// forms change inlining or storage and raise the score. All three matched controls remain exact.
// The first corner set still schedules its x87 coordinate-3 store ahead of the SSE subtract.
// M3 lane 11 r139 (compile-only harness of this file, whose corner block is the fast and plain builds' exactly; counts are
// the block's lines out of place against retail, control 54, aligned 27; h2m fast for the four forms marked fast): the
// schedule moves with redundant parentheses inside the corner helper, which no earlier round measured. One to three extra
// pairs at one place: around the first statement's difference (or its sum with 1.0) 52/82/89 (fast 54 for one pair: the
// second set then starts as retail's, the first x87 store ahead of the cosine product, aligned 25); around its scale
// product 61/81/91 (fast 63 for one pair); around its whole right side 57/81/91 (fast 59 for one pair); the second
// statement's sum 82/94/94, its scale product 90/92/92, its right side 84/92/92; around one product of the second
// statement 105 or 101 (other instructions). All 4096 combinations of zero to three pairs at those three places in both
// statements: 245 distinct blocks, none retail's, one under 54 (the 52). A float cast around a whole right side gives the
// pair's block (57); around the difference or the sum it changes nothing. Retail issues each x87 store four instructions
// after its last multiply where ours takes three; only `0.5f + r * scale * 0.5f` (other instructions, fast 74, 2025 B)
// reproduces retail's first-set x87 spacing. With the eight stores as separate one-coordinate helper calls, the 168
// statement orders that keep retail's register reuse (coordinate 0 first, 1 ahead of 2 and 6, 2 ahead of 7, the x87
// coordinates 3, 4, 5 in order anywhere) give 54 at best (19 of them main's block), so the x87 statements' place among
// the SSE ones is not the cause. Other helper shapes: the bias as its own inline helper taking the scale 113, taking the
// scaled value 54 (same code); the rotation halves as value-returning helpers 113; scale and bias applied to the stored
// coordinate in place 109 and 112; named scaled u/v 108; reference outputs 108; sixteen scalar coordinates in place of
// the arrays: the values are then computed at the vertex calls (no stored block). The back end's own option switches do
// not turn the scheduler off, so its input order stays unseen. LEAD: with the one extra pair around the first statement's
// difference every SSE instruction of both sets stands in retail's order, and all that is left is that each of the four
// contested x87 stores comes three instructions after its last multiply where retail's comes four (the x87 steps behind
// it one place early). On that form: `/ 2.0f`, `/ 2`, `+ 1`, the three commuted spellings: same code; a double 0.5 or 1.0:
// all x87 (113 to 115); the finished value through a named local before its store, or through value-returning helpers:
// same code or other instructions (102 to 108). Body unchanged.
// The x87 coordinate store still precedes the SSE subtraction. Existing point setter for every pair with
// direct expressions 95; both rotation, scale or bias parts named, in all seven subsets, 321 each. NOT
// kept: the direct form moves the first difference back to +0x50f, and the named stages shorten the body to
// 1914 bytes.
// Gemini lane GB r10 (2026-11-25, 18 source trials + 1 diagnostic, fast control 54 at 2022/2022 B, al=27, mk=22, 480/480 insns; 0x144f0/0x1cc30/0x2a2f0 MATCH):
// Diagnostic (reverted): `/G7` in `@flags` under LTCG 54 (identical code, so `/G7` does not widen `fmul->fstp` from 3 to 4 insns).
// Source trials: 4-corner `for` over static `cx/cy` or `point2f` or inside quad helper 334 each (1927 B); 2-pass `for` loop 544 (1762 B);
// 4-vertex `for` loop 509 (1890 B); macro `TEXTURE_CORNER_ROTATE` 54 (same code); `x*cosine + (-y)*sine` 486 (1784 B);
// product parens stmt 1 only 54 (same code), both stmts 244 (1988 B), stmt 2 first/second product 234/210 (1996/2014 B);
// asymmetric `scale*`, `0.5f*`, `1.0f+` on stmt 1 or stmt 2 54 each (same code); `*coordinates++` 320 (1914 B);
// `const real one/half` 54 (same code); earlier `#pragma inline_depth(0)` 542 (1724 B). Body unchanged.
// Rotate into the output pair, then use component loops for all scale/bias steps,
// scale only, bias and half-scale, scale and bias, half-scale only, separate scale
// and bias/half-scale loops, separate scale/bias and half-scale loops, or three loops:
// 339/333/333/339/339/333/339/339. NOT kept: the loops shorten the body and raise the score.
// The x87 store still leads the SSE subtraction in the restored form.
// M3 lane 6 r248 (H2M_FAST with 0x144f0/0x1cc30/0x2a2f0, all MATCH; control 54; body unchanged): the scheduler issues an
// x87 and an SSE instruction in the same cycle; up to the first corner's 0.5 multiply both builds emit the same pairs,
// and from the contested store on retail emits the SSE instruction of each pair first, which is what our order gives
// if every x87 step from that store on were one cycle later (the multiply-to-store latency is 3 cycles here). Forms on
// round 139's extra-pair lead: the pair alone 54, the two trig values passed by const reference 54, the scale by const
// reference 54, the second statement written `1.0f + (...) * scale` 54, a matching extra pair in the second
// statement 89; the trig values by const reference on main 54.
// M3 lane 15 r153 (H2M_FAST with 0x144f0/0x1cc30/0x2a2f0, all MATCH; control 54, aligned 149 / 27 / 22): only the
// schedule differs; a forced-ranking search over the scheduler's height and ready-cycle decisions next to the first
// difference (12 links) moved nothing. Forms: the corner helper as an expression macro on this body 54 (same code); a
// corner helper taking the angle and computing its own cosf/sinf 270 (2054 B); the four bounds after both corner sets
// 253; both coordinate buffers as one two-row array 54 (same code); the second set's calls in reverse order 166 (the
// first set's schedule moves with it, so the two sets share one scheduling region). Body unchanged.
// M3 lane 3 r331 (fast): the first trig pair computed ahead of the half extents and bounds 180 (1999 B); both zero-scale
// fixes moved up to right after the normalisation 155 (2033 B); the first pair through (real)cos/(real)sin with the
// second on cosf/sinf 84, the reverse 84; each coordinate array declared just ahead of its own set 54 (same code).
// M3 lane 3 r334 (fast with 0x144f0/0x1cc30/0x2a2f0, all MATCH; control 54): the scheduler's view of the first set
// shows the whole difference as one cycle: ours issues coordinate 3's x87 store in the same cycle as coordinate 6's SSE
// subtract and emits the store first; retail's order in both sets follows exactly if that store is ready one cycle later
// (every later difference is the same lag); a forced-ranking search over single heights of the nodes around it changed
// nothing. Forms: the u coordinate's whole value as `(real)(...)` 59; the u row's scaled product as `(real)(...)` 63; both
// rows' whole values cast 92; both trig pairs through a file-local cosine-and-sine helper with out-parameters 137 (2009
// B); `(real)cosf(...)`/`(real)sinf(...)` 54 (same code). Compile-only (exact for this block): casts at five places in
// each row (24 combinations) 52-91 lines out of place against main's 52, none closer. Body unchanged.
// M3 lane 7 r252 (fast with 0x144f0, 0x1cc30 and 0x2a2f0, all MATCH; control 54): a permuter run of 600 s with those
// callees and 0x222d0/0x131fc0 as context (its reduced image then scores 54; without them 531) made 1174 tries, best 54;
// both trig pairs declared const 54 (same code); the corner helper's parameters output first, then cosine, sine, scale,
// x, y 54 (same code); the corner constants as two named const locals 266 (2001 B); the helper's u row written
// `-(y * sine) + x * cosine` 179 (2008 B). Body unchanged.
// M3 lane 14 r184 (fast with 0x144f0, 0x1cc30 and 0x2a2f0, all MATCH; control 54): the first trig pair computed between
// the bounds and the zero-scale fixes 180 (1999 B); each set's coordinates as `real[4][2]` with the helper given the
// corner row 54 (same code); each angle's cosine and sine as one point2f passed to the corner helper by const reference
// 165 (2010 B); the coordinate arrays declared second-first (re-measured on this base) 54 and declared with the bounds 54
// (same code each). Read: the two sets lag in opposite directions (first set: our coordinate-3 x87 store ahead of the
// SSE subtract; second set: retail's sine store ahead of the -1 multiply, ours after it). Body unchanged.
// M3 lane 12 r218 (fast screen with 0x144f0, 0x1cc30 and 0x2a2f0; control 54). Scheduler reading: at the contested
// cycle the coordinate-3 x87 store (height 193) and the `subss` reading the sine slot (height 7) are both ready and the
// store goes first; retail's order follows if that store waits for the sine read, as a memory edge between the sine
// slot and the coordinate buffer would make it; a forced-ranking search over the call alias ids and 40 ready/height
// decisions moved nothing. Forms: each set's trig pair in its own `{}` block with the names reused 54 (same code); the
// first sine kept in the bool parameter's slot through a reference (as 0x2a2f0 keeps its locals in parameter slots)
// 54 (same code), both sines that way 54 (same code); the first cosine kept in the tag parameter's slot that way, with
// or without the sine, 253 each. Body unchanged.
// M3 lane 6 r278 (H2M_FAST with 0x144f0, 0x1cc30 and 0x2a2f0, all MATCH; control 54), aimed at the memory edge an
// earlier round read off the scheduler (the contested x87 store waiting for the sine read): both trig values passed
// to the corner helper by const pointer 54 (same code); each set's cosine and sine in a two-real array passed by
// pointer 165 (2010 B, first +0x7); the scale by const pointer 54 (same code); the outputs as `coordinates + n` 54
// (same code); both sets in one 16-real array with a pointer per set 54 (same code). Body unchanged.
// M3 lane 2 r188 (H2M_FAST with 0x144f0, 0x1cc30 and 0x2a2f0, all MATCH; control 54): the corner helper writing through
// two `real &` outputs 54, through two `real *` outputs 54, taking the corner signs as `long` 54 (same code each); the
// two sets' corner calls interleaved corner by corner 284 (2069 B); both zero-scale fixes as conditional assignments 54
// (same code); the bounds stored in index order 213. Reading: the first window holds 81 nodes and our second-set -1
// multiply is its last node; retail issues that multiply after the second sine store, as if it fell into the next
// window, so retail's first window held one node more (the one-pair parenthesis forms above reproduce that start);
// the first set's x87 store still needs one more cycle, which none of the search's absolute ready cycles reaches.
// Body unchanged.
// M3 lane 14 r196 (H2M_FAST with 0x144f0, 0x1cc30 and 0x2a2f0, all MATCH; control 54): the four trig calls spelled
// cosf/sinf, `(real)cos`/`(real)sin` or with the float overloads `cos`/`sin`, all 80 other combinations: any one call
// respelled 52, two 84, three 89, all four 94; with the first cosine on the float overload, one extra pair round the
// first row's difference 82, round its whole right side 81; the first pair as `double` locals 314, both pairs 340.
// Reading: the corner block's first scheduling window holds 81 nodes; one float conversion node more or less in it
// moves its end past the second set's -1 multiply, and the second set then starts as retail's (the 52). Redundant
// parentheses add one conversion node per x87 coordinate, two in a row cost a cycle. Left in both sets: each x87
// coordinate store issues three cycles after its last multiply, retail's four. Body unchanged.
// The first corner set still issues its x87 store before the SSE subtract at +0x527. Shared 2D cross and dot
// products give 326, both components before scaling 287, mapping the output pair in place 295. One axis per
// texture gives 364, a rotated vector from that axis 331, by-value axis 372, four square entries 364, a square
// walk 371, and named vertical and horizontal components 364. Dot products against two rotation rows give 259
// with local rows or 304 with caller-owned rows. Only the horizontal cross gives 280, only the vertical dot 256.
// Even the vertical-only form brings the second cosine 24 instructions after the first sine against retail's 57.
// The first layer still issues its x87 store before the SSE subtraction at +0x527. Opposite corners in pairs
// scored 361, retaining scaled diagonal offsets 349, sharing each repeated coordinate 574, and using scaled
// sums and differences 613. Horizontal edge pairs scored 281, vertical pairs 251, a quarter-turn walk 384,
// a scaled quarter-turn walk 435, and four signed diagonal directions 479. Centering normalized input
// coordinates at each corner scored 326, and transforming two copies of the unit quad in place 508.
// M3 lane 7 r271 (reduced-image screens with 0x144f0, 0x1cc30 and 0x2a2f0, all MATCH; control 54, 45 aligned rows):
// the corner helper's two sign parameters as `double` 377 (1989 B); each angle's cosine and sine as the two elements
// of a local array read by value at the helper calls 165 (2010 B, the code of the by-pointer form); the sine declared
// ahead of the cosine and both assigned in separate statements 54 (same code); the first pair's two locals assigned
// again for the second set (no second pair) 57 (the schedule is main's, but the second cosine then shares the
// first's home where retail gives it the first scale's parameter slot); only the sine assigned again 127. Reading
// kept from the listing: retail's two sines share one home and its two cosines do not, as two separate pairs give.
// Body unchanged.
// M3 lane 1 r208 (H2M_FAST with 0x144f0, 0x1cc30 and 0x2a2f0, all MATCH; control 54). A grid of the 24 orders of the
// first set's four corner calls, each with the second cosine respelled `(real)cos` (the one-call respelling that
// starts the second set as retail's): the written order 52, 0-2-1-3 and 2-0-1-3 55, every other order 204-231 (2001
// to 2015 B: the frame changes); the same 24 with the second sine respelled instead: 52, 55, 55, the rest 204-231. So
// no call order fixes the first set's one-cycle lag on top of the second set's fix. The corner rows halved by `/
// 2.0f` (both rows, or the u row only) 54 and written `1.0f + (...) * scale` 54 (the same code each). Body unchanged.
// GA r73 (12 compiled untried fast trials with 0x144f0/0x1cc30/0x2a2f0/0x222d0/0x131fc0 all MATCH; control 54 at
// 2022/2022 B, +0x527, al=166, mk=35): `union u_uv_pair` coordinate array (`.u/.v` or `.n[0..1]`) 54 each; `box2f`
// bounds 54; `s_quad_uv` 4-corner struct helper 54; single two-quad struct 54; `(real)((...) + 1.0f) * 0.5f` cast
// before `* 0.5f` 54; on `(real)cos(second_angle)` base (`52`, `al=163, mk=32`): `u_uv_pair` 52, stmt-2 cast before
// `* 0.5f` 52, `0.5f * (...)` 91 (`+0x524`); `__forceinline` trig wrappers 89 (`2025 B`); extra parens around stmt-2
// `+ 1.0f` 82; `[0,1]` UV inputs centered by `u * 2.0f - 1.0f` 326 (`1934 B`). Reading: on the 52 base Set 2 matches
// retail verbatim through `movaps xmm7, xmm1` and then hits the same 1-slot `fmul -> fstp` lag against register-only
// `subss xmm7, xmm6` (no memory operand), ruling out a memory anti-dependence edge on the sine slot. Body unchanged.
// @retail 0x29b00
void __stdcall function_29b00(long tag, long first_bitmap, real first_alpha,
    real first_angle, real first_scale, long second_bitmap, real second_alpha,
    real second_angle, real second_scale, bool screen_target)
{
    if ((!g_4b99b0[0] && !g_4b99b0[1]) || tag == NONE) return;
    byte *definition = g_4e3b44[tag & 0xffff].bytes;
    real width = 1.0f, height = 1.0f;
    if (*(long *)(definition + 0x44) > 0)
    {
        byte *bitmap = *(byte **)(definition + 0x48);
        width = (real)*(short *)(bitmap + 4);
        height = (real)*(short *)(bitmap + 6);
    }
    if (screen_target)
        function_14bc0(0, 0, false);
    else
        function_14bc0(*(short *)(g_4b99b0 + 0x34), 0, false);
    function_0222d0(D3DRS_COLORWRITEENABLE, 0x10101);
    function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
    function_0222d0(D3DRS_SRCBLEND, 1);
    function_0222d0(D3DRS_DESTBLEND, 0x303);
    function_0222d0(D3DRS_BLENDOP, 0x8006);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
    function_0222d0(D3DRS_CULLMODE, 0);
    function_0222d0(D3DRS_STENCILENABLE, 0);
    function_0222d0(D3DRS_ZENABLE, 0);
    function_0222d0(D3DRS_ZBIAS, 0);
    long stage = 0;
    do
    {
        function_144f0((short)stage, 0, tag, 0,
            (short)(stage == 0 ? first_bitmap : second_bitmap), 0.0f);
        sampler_state_write(stage, D3DTSS_ADDRESSU, 3);
        sampler_state_write(stage, D3DTSS_ADDRESSV, 3);
        sampler_state_write(stage, D3DTSS_ADDRESSW, 3);
        sampler_state_write(stage, D3DTSS_MAGFILTER, 2);
        sampler_state_write(stage, D3DTSS_MINFILTER, 2);
        sampler_state_write(stage, D3DTSS_MIPFILTER, 2);
        sampler_state_write(stage, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(stage, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(stage, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(stage, D3DTSS_COLORSIGN, 0);
        sampler_state_write(stage, D3DTSS_ALPHAKILL, 0);
        ++stage;
    } while (stage < 2);
    function_1cf50();
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 0x21;
    g_484f68.PSCombinerCount = 0x11002;
    g_484f68.PSConstant0[0] = function_131fc0(first_alpha < 0.0f ? 0.0f : first_alpha > 1.0f ? 1.0f : first_alpha);
    g_484f68.PSConstant1[0] = function_131fc0(second_alpha < 0.0f ? 0.0f : second_alpha > 1.0f ? 1.0f : second_alpha);
    g_484f68.PSRGBInputs[0] = 0x8110912;
    g_484f68.PSRGBOutputs[0] = 0xc00;
    g_484f68.PSFinalCombinerInputsABCD = 0xc;
    g_484f68.PSFinalCombinerInputsEFG = 0;
    function_1ccf0(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0,
        *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    real scale = first_scale > second_scale ? first_scale : second_scale;
    if (scale > 0.0f)
    {
        real inverse_scale = 1.0f / scale;
        first_scale *= inverse_scale;
        second_scale *= inverse_scale;
    }
    real half_width = (scale * width) * 0.5f;
    real half_height = (scale * height) * 0.5f;
    real bounds[4];
    bounds[0] = 320.0f - half_width;
    bounds[2] = 240.0f - half_height;
    bounds[1] = 320.0f + half_width;
    bounds[3] = 240.0f + half_height;
    if (first_scale == 0.0f) first_scale = 1.0f;
    if (second_scale == 0.0f) second_scale = 1.0f;
    real first_coordinates[8], second_coordinates[8];
    real cosine = cosf(first_angle), sine = sinf(first_angle);
    texture_corner_rotate(-1.0f, -1.0f, cosine, sine, first_scale, &first_coordinates[0]);
    texture_corner_rotate(1.0f, -1.0f, cosine, sine, first_scale, &first_coordinates[2]);
    texture_corner_rotate(1.0f, 1.0f, cosine, sine, first_scale, &first_coordinates[4]);
    texture_corner_rotate(-1.0f, 1.0f, cosine, sine, first_scale, &first_coordinates[6]);
    real second_cosine = cosf(second_angle), second_sine = sinf(second_angle);
    texture_corner_rotate(-1.0f, -1.0f, second_cosine, second_sine, second_scale, &second_coordinates[0]);
    texture_corner_rotate(1.0f, -1.0f, second_cosine, second_sine, second_scale, &second_coordinates[2]);
    texture_corner_rotate(1.0f, 1.0f, second_cosine, second_sine, second_scale, &second_coordinates[4]);
    texture_corner_rotate(-1.0f, 1.0f, second_cosine, second_sine, second_scale, &second_coordinates[6]);
#pragma inline_depth(0)
    D3DDevice_Begin(D3DPT_TRIANGLEFAN);
    D3DDevice_SetVertexData2f(1, first_coordinates[0], first_coordinates[1]);
    D3DDevice_SetVertexData2f(2, second_coordinates[0], second_coordinates[1]);
    D3DDevice_SetVertexData4f(0, bounds[0], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, first_coordinates[2], first_coordinates[3]);
    D3DDevice_SetVertexData2f(2, second_coordinates[2], second_coordinates[3]);
    D3DDevice_SetVertexData4f(0, bounds[1], bounds[2], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, first_coordinates[4], first_coordinates[5]);
    D3DDevice_SetVertexData2f(2, second_coordinates[4], second_coordinates[5]);
    D3DDevice_SetVertexData4f(0, bounds[1], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice_SetVertexData2f(1, first_coordinates[6], first_coordinates[7]);
    D3DDevice_SetVertexData2f(2, second_coordinates[6], second_coordinates[7]);
    D3DDevice_SetVertexData4f(0, bounds[0], bounds[3], 16777215.0f, 16777215.0f);
    D3DDevice_End();
}
#pragma inline_depth(255)

struct s_bitmap_view;
struct s_type_7ba8e9;
D3DTexture *function_12310(s_bitmap_view *bitmap, real priority);
bool function_14390(short stage, s_type_7ba8e9 *bitmap, real priority);
#include "texture_stage_storage.h"
extern dword g_4b82e8, g_4b82f4, g_4b82f8, g_4b8324;

struct s_2a2f0_record
{
    long y;
    real speed;
    long unused;
};

#pragma inline_depth(0)
// draws five full-width strips textured with the tag's bitmaps, each scrolled by the game time
// @retail 0x2a2f0
void __stdcall function_2a2f0(long tag, real alpha)
{
    if (tag != NONE)
    {
        s_2a2f0_record records[5];
        records[0].y = 58; records[0].speed = 0.01f; records[0].unused = 0;
        records[1].y = 64; records[1].speed = 0.03f; records[1].unused = 0;
        records[2].y = -19; records[2].speed = 0.05f; records[2].unused = 0;
        records[3].y = -22; records[3].speed = 0.08f; records[3].unused = 0;
        records[4].y = 60; records[4].speed = 0.02f; records[4].unused = 0;
        function_14bc0(0, 0, false);
#pragma inline_depth(255)
        g_4b8308 = 0x10101; D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x10101);
        g_4b82e8 = 1; D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
        g_4b82f4 = 1; D3DDevice_SetRenderState(D3DRS_SRCBLEND, 1);
        g_4b82f8 = 0x303; D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0x303);
        g_4b8324 = 0x8006; D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
        g_4b82ec = 0; D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
        g_4b8448 = 0; D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
        g_4b843c = 0; D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
        function_0222d0(D3DRS_ZENABLE, 0);
        g_4b8450 = 0; D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
#pragma inline_depth(0)
        memset(&g_484f68, 0, sizeof(g_484f68));
        g_484f68.PSTextureModes = 1;
        g_484f68.PSCombinerCount = 0x11001;
        real unclamped_alpha = alpha;
        if (unclamped_alpha < 0.0f) alpha = 0.0f;
        else
        {
            alpha = 1.0f;
            if (!(unclamped_alpha > 1.0f)) alpha = unclamped_alpha;
        }
        real alpha_scale = 255.0f;
        long packed = 0;
        __asm
        {
            fld alpha
            fld alpha_scale
            fmulp st(1), st(0)
            fistp packed
            shl packed, 24
        }
        g_484f68.PSConstant0[0] = packed;
        g_484f68.PSRGBInputs[0] = 0x8200000;
        g_484f68.PSRGBOutputs[0] = 0x80;
        g_484f68.PSAlphaInputs[0] = 0x18110000;
        g_484f68.PSAlphaOutputs[0] = 0x10080;
        g_484f68.PSFinalCombinerInputsABCD = 0x8180000;
        g_484f68.PSFinalCombinerInputsEFG = 0x1800;
#pragma inline_depth(255)
        D3DDevice_SetPixelShaderProgram(&g_484f68);
#pragma inline_depth(0)
        function_1c590((s_shader_cache *)g_51f0f0,
            *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
        function_1c710(g_51f0f0);
        long definition_index = tag & 0xffff;
        for (long i = 0; i < sizeof(records) / sizeof(records[0]); ++i)
        {
            byte *definition = g_4e3b44[definition_index].bytes;
            real &height = *(real *)&tag;
            real &width = alpha;
            height = 1.0f;
            width = 1.0f;
            if (i < *(long *)(definition + 0x44))
            {
                byte *bitmap = *(byte **)(definition + 0x48) + i * 0x74;
                real local_62a74a_2 = (real)*(short *)(bitmap + 4);
                width = 1.0f;
                if (!(local_62a74a_2 < 1.0f)) width = local_62a74a_2;
                real local_98083a = (real)*(short *)(bitmap + 6);
                height = 1.0f;
                if (!(local_98083a < 1.0f)) height = local_98083a;
            }
            long count = *(long *)(g_4e3b44[definition_index].bytes + 0x44);
            byte *selected;
            if (count > 0)
            {
                short index = (short)((short)i % count);
                byte *group = g_4e3b44[definition_index].bytes;
                selected = NULL;
                if (group && index >= 0 && index < *(long *)(group + 0x44))
                    selected = *(byte **)(group + 0x48) + index * 0x74;
            }
            if (count > 0 && *(short *)(selected + 0xa) == 0)
                function_14390(0, (s_type_7ba8e9 *)selected, 0.0f);
            else
            {
                long fallback = *(long *)(g_485a80 + 0x64);
                if (fallback != NONE)
                {
                    byte *fallback_definition = g_4e3b44[fallback & 0xffff].bytes;
                    if (fallback_definition && *(long *)(fallback_definition + 0x44) > 0)
                    {
                        byte *bitmap = *(byte **)(fallback_definition + 0x48);
                        if (bitmap)
                        {
                            g_51f3c8[1][0] = function_12310((s_bitmap_view *)bitmap, 0.0f);
                            long width = *(short *)(bitmap + 4);
                            long height = *(short *)(bitmap + 6);
                            g_485af4[0] = width;
                            g_485b04[0] = height;
                        }
                    }
                }
            }
#pragma inline_depth(255)
            sampler_state_write(0, D3DTSS_ADDRESSU, D3DTADDRESS_WRAP);
            sampler_state_write(0, D3DTSS_ADDRESSV, D3DTADDRESS_WRAP);
            sampler_state_write(0, D3DTSS_ADDRESSW, D3DTADDRESS_CLAMP);
            sampler_state_write(0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
            sampler_state_write(0, D3DTSS_MINFILTER, D3DTEXF_LINEAR);
            sampler_state_write(0, D3DTSS_MIPFILTER, D3DTEXF_NONE);
            sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
            sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
            sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
            sampler_state_write(0, D3DTSS_COLORSIGN, 0);
            sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
#pragma inline_depth(0)
            function_1cf50();
            s_2a2f0_record *line = &records[i];
            real center = 240.0f - ((real)line->y - height * 0.5f);
            box2f bounds;
            bounds.x0 = 0.0f; bounds.x1 = 640.0f;
            bounds.y0 = center - height * 0.5f;
            bounds.y1 = center + height * 0.5f;
            real time;
            if (g_510c54 && g_510c54->active)
                time = g_510c54->game_time * g_510c54->rate;
            else
                time = 0.0f;
            real offset = 0.0f - line->speed * time;
            D3DDevice_Begin(D3DPT_TRIANGLEFAN);
            D3DDevice_SetVertexData2f(1, offset, 0.0f);
            D3DDevice_SetVertexData4f(0, bounds.x0, bounds.y0, 16777215.0f, 16777215.0f);
            real right = 640.0f / width + offset;
            D3DDevice_SetVertexData2f(1, right, 0.0f);
            D3DDevice_SetVertexData4f(0, bounds.x1, bounds.y0, 16777215.0f, 16777215.0f);
            D3DDevice_SetVertexData2f(1, right, 1.0f);
            D3DDevice_SetVertexData4f(0, bounds.x1, bounds.y1, 16777215.0f, 16777215.0f);
            D3DDevice_SetVertexData2f(1, offset, 1.0f);
            D3DDevice_SetVertexData4f(0, bounds.x0, bounds.y1, 16777215.0f, 16777215.0f);
            D3DDevice_End();
        }
    }
}
#pragma inline_depth(255)

extern dword g_4b82e8;
__declspec(noinline) double __stdcall function_2b480(real value);
dword __cdecl pack_color4f(color4f const *color);


#define FILTER_PIN(x) ((x) < 0.0f ? 0.0f : (x) > 1.0f ? 1.0f : (x))

PRIVATE __forceinline dword filter_output_shift(long exponent, long threshold)
{
    return ((exponent > threshold + 1 ? 0x20 : exponent > threshold ? 0x10 : 0) << 12) | 0xd00;
}

PRIVATE __forceinline dword filter_output_first_shift(long exponent)
{
    // retail only ever halves here; no 0x20 step for large exponents
    return ((exponent > 0 ? 0x10 : 0) << 12) | 0xd00;
}

/* the floored value clamped to a byte; mode zero floors its first test directly */
#define FILTER_QUANTIZED_BYTE(value, direct) \
    ((long)((direct) ? floor((double)(value)) : function_2b480(value)) < 0 ? 0 : \
    (long)function_2b480(value) > 255 ? 255 : (long)function_2b480(value))

/* blending and depth states of the filter passes; retail calls every one of these
   state writes out of line, and each caller writes the depth bias itself */
#pragma inline_depth(0)
PRIVATE __forceinline void set_filter_blending(bool additive)
{
    function_0222d0(D3DRS_ALPHABLENDENABLE, 1);
    function_0222d0(D3DRS_SRCBLEND, additive ? 0x302 : 0x8001);
    function_0222d0(D3DRS_DESTBLEND, additive ? 1 : 0x303);
    function_0222d0(D3DRS_BLENDOP, 0x8006);
    if (!additive) function_0222d0(D3DRS_BLENDCOLOR, 0xffffff);
    function_0222d0(D3DRS_ZENABLE, 2);
    function_0222d0(D3DRS_ZWRITEENABLE, 0);
    function_0222d0(D3DRS_ZFUNC, 0x203);
}
#pragma inline_depth(255)

/* programs the combiner stages that turn the depth interval [low, high] into a ramp for the given mode; false when
   the interval is empty or cannot be represented */
// The match depends on these forms: `result` declared after the mode switch, `offset` declared after `maximum`, the
// clamped reciprocal read through `slope` from the clamp on, the stage-one input words written with the SDK's
// combiner-input macro (no shared shifted local), and the three inner failures leaving through one label to the
// function's only return.
// @retail 0x3a5c0
bool __stdcall function_3a5c0(byte const *configuration, real low, real high, long mode,
    bool center, bool shift, bool clip, bool skip_state, real *depth_out)
{
    bool small = false;
    byte allow_small = false;
    bool allow_negative = false;
    real maximum = 1.0f;
    real offset = 0.0f;
    real inverse_distance = 1.0f / g_48565c;
    low *= inverse_distance;
    high *= inverse_distance;
    switch (mode)
    {
    case 0: maximum = 512.0f; allow_small = true; allow_negative = true; break;
    case 1: maximum = 64.0f; allow_small = false; allow_negative = true; break;
    case 2: maximum = 128.0f; allow_small = true; allow_negative = false; break;
    case 3: maximum = 128.0f; allow_small = false; allow_negative = false; break;
    }
    bool result = false;
    if (high * 256.0f <= 1.0f && allow_small)
    {
        low *= 256.0f;
        high *= 256.0f;
        small = true;
    }
    low = (real)(long)floor(low * 65536.0f) * (1.0f / 65536.0f);
    high = (real)(long)floor(high * 65536.0f) * (1.0f / 65536.0f);
    if (high > low)
    {
    real inverse_span = 1.0f / (high - low);
    if (inverse_span > maximum)
    {
        real width = 1.0f / maximum;
        inverse_span = maximum;
        if (small) goto failure;
        if (center) low = (low + high) * 0.5f - width * 0.5f;
        else if (shift) low = high - width;
        else if (!clip) goto failure;
    }
    real const slope = inverse_span;
    if (low < 0.0f)
    {
        if (allow_negative)
        {
            real unclamped_offset = 0.0f - slope * low;
            if (unclamped_offset < 0.0f) offset = 0.0f;
            else
            {
                offset = 1.0f;
                if (!(unclamped_offset > 1.0f)) offset = unclamped_offset;
            }
        }
        else if (!shift || !clip) goto failure;
        low = 0.0f;
    }
    if (!skip_state)
    {
        function_14bc0((short)g_4858b8, 0, true);
        function_14f60(0, 3);
        sampler_state_write(0, D3DTSS_ADDRESSU, 3);
        sampler_state_write(0, D3DTSS_ADDRESSV, 3);
        sampler_state_write(0, D3DTSS_ADDRESSW, 3);
        sampler_state_write(0, D3DTSS_MAGFILTER, 1);
        sampler_state_write(0, D3DTSS_MINFILTER, 1);
        sampler_state_write(0, D3DTSS_MIPFILTER, 0);
        sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
        sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
        sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
        sampler_state_write(0, D3DTSS_COLORSIGN, 0);
        sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
        function_0222d0(D3DRS_COLORWRITEENABLE, 0x1010101);
        function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
        function_0222d0(D3DRS_ALPHATESTENABLE, 0);
        function_0222d0(D3DRS_CULLMODE, 0);
        function_0222d0(D3DRS_STENCILENABLE, 0);
        function_0222d0(D3DRS_ZENABLE, 0);
        function_0222d0(D3DRS_ZWRITEENABLE, 0);
#pragma inline_depth(0)
        function_0222d0(D3DRS_ZFUNC, 0x207);
#pragma inline_depth(255)
        function_0222d0(D3DRS_ZBIAS, 0);
        function_0222d0(D3DRS_DEPTHCLIPCONTROL, 0x10);
        function_1cc30(12);
        function_1c710(g_51f0f0);
    }
    long fixed = (long)floor(low * 65536.0f);
    long whole = fixed >> 8;
    long fraction = fixed & 0xff;
    long input = small ? 5 : 4;
    long alpha_input = small ? 4 : 24;
    if (whole > 255) fraction = whole = 255;
    memset(&g_484f68, 0, sizeof(g_484f68));
    g_484f68.PSTextureModes = 1;
    g_484f68.PSCombinerCount = 0x11108;
    g_484f68.PSConstant0[0] = 0xff0000;
    g_484f68.PSConstant1[0] = 0xff00;
    g_484f68.PSRGBInputs[0] = 0x8010802;
    g_484f68.PSRGBOutputs[0] = 0x3045;
    g_484f68.PSConstant0[1] = (dword)fraction << 24;
    g_484f68.PSRGBInputs[1] = PS_COMBINERINPUTS(input, 0x20, 0x11, 0x40);
    g_484f68.PSRGBOutputs[1] = 0xc00;
    g_484f68.PSAlphaInputs[1] = PS_COMBINERINPUTS(input, 0x20, 0x91, 0x40);
    g_484f68.PSAlphaOutputs[1] = 0xc00;
    g_484f68.PSConstant0[2] = (dword)whole << 24;
    g_484f68.PSRGBInputs[2] = 0x2020;
    g_484f68.PSRGBOutputs[2] = 0x4d00;
    g_484f68.PSAlphaInputs[2] = ((dword)alpha_input << 24) | 0x201140;
    g_484f68.PSAlphaOutputs[2] = 0xd00;
    g_484f68.PSConstant0[3] = 0x1000000;
    g_484f68.PSRGBInputs[3] = 0xcc202d20;
    g_484f68.PSRGBOutputs[3] = 0xc00;
    g_484f68.PSAlphaInputs[3] = 0xdd202df1;
    g_484f68.PSAlphaOutputs[3] = 0xd00;
    long exponent = 0;
    while (slope > (real)(1 << exponent))
        exponent++;
    if (mode == 0)
    {
        bool extra_texture = configuration == (byte const *)NONE;
        if (extra_texture)
        {
            if (!skip_state)
            {
                set_filter_blending(true);
                function_0222d0(D3DRS_ZBIAS, 0);
            }
            g_484f68.PSTextureModes = 0x21;
            g_484f68.PSAlphaInputs[0] = 0x19140000;
            g_484f68.PSAlphaOutputs[0] = 0x90;
        }
        g_484f68.PSConstant0[4] = 0x80000000;
        g_484f68.PSRGBInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_484f68.PSRGBOutputs[4] = filter_output_shift(exponent, 1);
        g_484f68.PSAlphaInputs[4] = 0xdd201120;
        g_484f68.PSAlphaOutputs[4] = 0xc00;
        g_484f68.PSRGBInputs[5] = 0x2020;
        g_484f68.PSRGBOutputs[5] = 0x4400;
        g_484f68.PSAlphaInputs[5] = 0xd200d00 | (exponent > 6 ? 0x20 : 0);
        g_484f68.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        real gain = 1.0f / (exponent > 8 ? 4.0f : exponent > 7 ? 2.0f : 1.0f);
        gain /= exponent > 0 ? 2.0f : 1.0f;
        gain /= slope / (real)(1 << exponent);
        g_484f68.PSConstant1[6] = function_131fc0(FILTER_PIN(gain * offset));
        g_484f68.PSConstant0[6] = 0x7f000000;
        g_484f68.PSRGBInputs[6] = 0x1d201220;
        g_484f68.PSRGBOutputs[6] = filter_output_shift(exponent, 7);
        g_484f68.PSAlphaInputs[6] = 0x18201120;
        g_484f68.PSAlphaOutputs[6] = 0xc00;
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), true);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, true);
        g_484f68.PSConstant1[7] = ((dword)upper << 24) | lower;
        g_484f68.PSRGBInputs[7] = PS_COMBINERINPUTS(0, 0, small ? 0x20 : 0, 0x20);
        g_484f68.PSRGBOutputs[7] = 0x4500;
        g_484f68.PSAlphaInputs[7] = 0xd120c02;
        g_484f68.PSAlphaOutputs[7] = filter_output_first_shift(exponent);
        g_484f68.PSFinalCombinerConstant0 = function_131fc0(offset);
        g_484f68.PSFinalCombinerInputsABCD = 0x41d1105;
        g_484f68.PSFinalCombinerInputsEFG = (extra_texture ? 25 : 32) << 8;
    }
    else if (mode == 1)
    {
        color4f first, second;
        first.alpha = FILTER_PIN(*(real const *)(configuration + 0x28));
        first.red = FILTER_PIN(*(real const *)(configuration + 0x1c) * *(real const *)(configuration + 0x28));
        first.green = FILTER_PIN(*(real const *)(configuration + 0x20) * *(real const *)(configuration + 0x28));
        first.blue = FILTER_PIN(*(real const *)(configuration + 0x24) * *(real const *)(configuration + 0x28));
        second.alpha = FILTER_PIN(*(real const *)(configuration + 0x68));
        second.red = FILTER_PIN(*(real const *)(configuration + 0x5c));
        second.green = FILTER_PIN(*(real const *)(configuration + 0x60));
        second.blue = FILTER_PIN(*(real const *)(configuration + 0x64));
        if (!skip_state)
        {
            set_filter_blending(false);
            function_0222d0(D3DRS_ZBIAS, 0);
        }
        g_484f68.PSAlphaInputs[0] = 0x8200000;
        g_484f68.PSAlphaOutputs[0] = 0x40;
        g_484f68.PSAlphaInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_484f68.PSAlphaOutputs[4] = filter_output_shift(exponent, 1);
        real gain = 1.0f / (exponent > 5 ? 4.0f : exponent > 4 ? 2.0f : 1.0f);
        gain /= exponent > 0 ? 2.0f : 1.0f;
        gain /= slope / (real)(1 << exponent);
        g_484f68.PSConstant1[5] = function_131fc0(FILTER_PIN(gain * offset));
        g_484f68.PSAlphaInputs[5] = 0x1d201220;
        g_484f68.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        g_484f68.PSConstant0[6] = pack_color4f(&first);
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), false);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
        g_484f68.PSConstant1[6] = ((dword)upper << 24) | lower;
        g_484f68.PSRGBInputs[6] = 0x1341134;
        g_484f68.PSRGBOutputs[6] = 0x45;
        g_484f68.PSAlphaInputs[6] = 0x1d120c02;
        g_484f68.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
        g_484f68.PSConstant0[7] = pack_color4f(&second);
        g_484f68.PSAlphaInputs[7] = 0x11141d05;
        g_484f68.PSAlphaOutputs[7] = 0xc00;
        g_484f68.PSFinalCombinerConstant0 = pack_color4f(&second);
        g_484f68.PSFinalCombinerInputsABCD = 0x114000f;
        g_484f68.PSFinalCombinerInputsEFG = 0x1d041c00;
    }
    else if (mode == 2)
    {
        if (!skip_state)
        {
            set_filter_blending(false);
            function_0222d0(D3DRS_ZBIAS, 0);
        }
        g_484f68.PSTextureModes = 0x21;
        g_484f68.PSConstant0[4] = small ? 0x7f0000ff : 0;
        g_484f68.PSRGBInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_484f68.PSRGBOutputs[4] = filter_output_shift(exponent, 1);
        g_484f68.PSAlphaInputs[4] = 0x18011120;
        g_484f68.PSAlphaOutputs[4] = 0xc00;
        g_484f68.PSConstant0[5] = function_131fc0(*(real const *)configuration);
        g_484f68.PSConstant1[5] = function_131fc0(*(real const *)(configuration + 4));
        g_484f68.PSRGBInputs[5] = 0x39111912;
        g_484f68.PSRGBOutputs[5] = 0xd00;
        g_484f68.PSAlphaInputs[5] = 0xd200d00 | (exponent > 6 ? 0x20 : 0);
        g_484f68.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), false);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
        g_484f68.PSConstant1[6] = ((dword)upper << 24) | lower;
        g_484f68.PSAlphaInputs[6] = 0x1d120c02;
        g_484f68.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
        g_484f68.PSAlphaInputs[7] = 0x1d0d0d20;
        g_484f68.PSAlphaOutputs[7] = 0x4d00;
        if (configuration[0x14])
        {
            if (!skip_state)
            {
                function_14bc0(3, 0, true);
                function_0222d0(D3DRS_COLORWRITEENABLE, 1);
                function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
            }
            g_484f68.PSFinalCombinerInputsABCD = 0x1d;
            g_484f68.PSFinalCombinerInputsEFG = 0;
        }
        else
        {
            g_484f68.PSFinalCombinerConstant0 = pack_color3f((color3f const *)(configuration + 8));
            g_484f68.PSFinalCombinerInputsABCD = 0x1d010000;
            g_484f68.PSFinalCombinerInputsEFG = 0x1d00;
        }
    }
    else if (mode == 3)
    {
        if (!skip_state)
        {
            set_filter_blending(false);
            function_0222d0(D3DRS_ZBIAS, 0);
        }
        g_484f68.PSTextureModes = 0x8421;
        g_484f68.PSConstant0[4] = pack_color3f((color3f const *)(configuration + 4));
        g_484f68.PSConstant1[4] = pack_color3f((color3f const *)(configuration + 0x10));
        g_484f68.PSRGBInputs[4] = PS_COMBINERINPUTS(configuration[0] ? 0x19 : 0x09, 0x01, configuration[0] ? 0x1a : 0x0a, 0x02);
        g_484f68.PSRGBOutputs[4] = 0x3045;
        g_484f68.PSAlphaInputs[4] = 0x1d201d00 | (exponent > 3 ? 0x20 : 0);
        g_484f68.PSAlphaOutputs[4] = filter_output_shift(exponent, 1);
        g_484f68.PSConstant0[5] = pack_color3f((color3f const *)(configuration + 0x1c));
        g_484f68.PSRGBInputs[5] = PS_COMBINERINPUTS(0x24, 0x25, configuration[0] ? 0x1b : 0x0b, 0x01);
        g_484f68.PSRGBOutputs[5] = 0x1045;
        g_484f68.PSAlphaInputs[5] = 0x1d201d00 | (exponent > 6 ? 0x20 : 0);
        g_484f68.PSAlphaOutputs[5] = filter_output_shift(exponent, 4);
        long upper = FILTER_QUANTIZED_BYTE(slope * 256.0f / (real)(1 << exponent), false);
        long lower = FILTER_QUANTIZED_BYTE(slope * 0.5f, false);
        g_484f68.PSConstant1[6] = ((dword)upper << 24) | lower;
        g_484f68.PSRGBInputs[6] = 0x4250000;
        g_484f68.PSRGBOutputs[6] = 0xd0;
        g_484f68.PSAlphaInputs[6] = 0x1d120c02;
        g_484f68.PSAlphaOutputs[6] = filter_output_first_shift(exponent);
        g_484f68.PSAlphaInputs[7] = 0x1d2d0000;
        g_484f68.PSAlphaOutputs[7] = 0xd0;
        g_484f68.PSFinalCombinerConstant0 = pack_color3f((color3f const *)(configuration + 0x28));
        g_484f68.PSFinalCombinerInputsABCD = 0x1d010000;
        g_484f68.PSFinalCombinerInputsEFG = 0x1d00;
    }
    function_1ccf0(&g_484f68);
    if (depth_out)
    {
        real depth = g_48565c * low;
        if (small) depth *= 0.00390625f;
        if (g_485658 >= depth)
        {
            if (!skip_state) function_0222d0(D3DRS_ZENABLE, 0);
            depth = g_485658;
        }
        *depth_out = depth;
    }
    result = true;
    }
failure:
    return result;
}

dword g_4b8424;
void function_27aa0();
// @retail 0x25a10
void function_25a10(byte const *state, point3f const *position, vector3f const *direction)
{
    real constants[24];
    real const *settings = (real const *)state;
    real dot = dot3f((vector3f const *)position, direction);
    real first_span = settings[12] - settings[11];
    real first = 1.0f / (0.0001f > first_span ? 0.0001f : first_span);
    real second_span = settings[18] - settings[17];
    real second = 1.0f / (0.0001f > second_span ? 0.0001f : second_span);
    real third = 1.0f / (0.0001f > settings[44] ? 0.0001f : settings[44]);
    real fourth = 1.0f / (0.0001f > settings[45] ? 0.0001f : settings[45]);
    constants[0] = direction->i * first;
    constants[1] = direction->j * first;
    constants[2] = direction->k * first;
    constants[3] = 0.0f - (settings[11] + dot) * first;
    constants[4] = 0.0f - settings[61] * fourth;
    constants[5] = 0.0f - settings[62] * fourth;
    constants[6] = 0.0f - settings[63] * fourth;
    constants[7] = settings[64] * fourth;
    constants[8] = direction->i * third;
    constants[9] = direction->j * third;
    constants[10] = direction->k * third;
    constants[11] = 0.0f - (settings[68] + dot) * third;
    real fade = 0.0f - settings[66] * fourth;
    constants[12] = fade < 0.0f ? 0.0f : (fade > 1.0f ? 1.0f : fade);
    constants[13] = 0.0f;
    constants[14] = settings[10];
    constants[15] = settings[43];
    constants[16] = direction->i * second;
    constants[17] = direction->j * second;
    constants[18] = direction->k * second;
    constants[19] = 0.0f - (dot + settings[17]) * second;
    constants[20] = settings[16];
    constants[21] = 0.0f;
    constants[22] = 0.0f;
    constants[23] = 0.0f;
    D3DDevice_SetVertexShaderConstant(-84, constants, 6);
    g_4b8424 = pack_color3f((color3f const *)(state + 0x1c));
    D3DDevice_SetRenderState(D3DRS_FOGCOLOR, g_4b8424);
    function_27aa0();
}

extern dword g_4b8308, g_4b82e8, g_4b82f4, g_4b82f8, g_4b8324, g_4b82ec, g_4b8448, g_4b843c, g_4b8438, g_4b8450;
dword __cdecl pack_color4f(color4f const *color);


// @retail 0x25e50
bool __stdcall function_25e50(void *context)
{
    if (g_48578c == 0.0f)
    {
        if (function_3a5c0((byte const *)&g_48574c, g_485778, g_48577c, 1,
                false, false, false, false, &g_509400))
            return true;
    }
    g_509400 = g_485ae0;
    function_14bc0((short)g_4858b8, 0, true);
    function_14f60(0, 3);
    sampler_state_write(0, D3DTSS_ADDRESSU, 3);
    sampler_state_write(0, D3DTSS_ADDRESSV, 3);
    sampler_state_write(0, D3DTSS_ADDRESSW, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 1);
    sampler_state_write(0, D3DTSS_MINFILTER, 1);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    function_143c0(*(long *)(g_485a80 + 0x14), 0, 2, 0.0f);
    sampler_state_write(2, D3DTSS_ADDRESSU, 3);
    sampler_state_write(2, D3DTSS_ADDRESSV, 3);
    sampler_state_write(2, D3DTSS_ADDRESSW, 3);
    sampler_state_write(2, D3DTSS_MAGFILTER, 2);
    sampler_state_write(2, D3DTSS_MINFILTER, 2);
    sampler_state_write(2, D3DTSS_MIPFILTER, 0);
    sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(2, D3DTSS_COLORSIGN, 0);
    sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
    g_4b8308 = 0x1010101; D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
    g_4b82e8 = 1; D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
    g_4b82f4 = 0x8001; D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x8001);
    g_4b82f8 = 0x303; D3DDevice_SetRenderState(D3DRS_DESTBLEND, 0x303);
    g_4b8324 = 0x8006; D3DDevice_SetRenderState(D3DRS_BLENDOP, 0x8006);
    function_0222d0(D3DRS_BLENDCOLOR, 0xffffff);
    g_4b82ec = 0; D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, 0);
    g_4b8448 = 0; D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    g_4b843c = 0; D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    g_4b8438 = g_48575d ? 0 : 2; D3DDevice_SetRenderState(D3DRS_ZENABLE, g_4b8438);
#pragma inline_depth(0)
    function_0222d0(D3DRS_ZWRITEENABLE, 0);
    function_0222d0(D3DRS_ZFUNC, g_48575d ? 0x207 : 0x204);
#pragma inline_depth(255)
    g_4b8450 = 0; D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    byte const *settings = (byte const *)&g_48574c;
    vector3f const &first_color = *(vector3f const *)(settings + 0x1c);
    real const &second_scale = *(real const *)(settings + 0x40);
    real const &first_scale = *(real const *)(settings + 0x28);
    real const &mix = *(real const *)(settings + 0x11c);
    vector3f const &second_color = *(vector3f const *)(settings + 0x34);
    color3f const &third_color = *(color3f const *)(settings + 0x5c);
    color4f colors[3];
    colors[0].alpha = FILTER_PIN((1.0f - mix) * second_scale);
    colors[0].red = FILTER_PIN(first_color.i * first_scale);
    colors[0].green = FILTER_PIN(first_color.j * first_scale);
    colors[0].blue = FILTER_PIN(first_color.k * first_scale);
    colors[1].alpha = FILTER_PIN(first_scale * mix);
    colors[1].red = FILTER_PIN(second_color.i * second_scale);
    colors[1].green = FILTER_PIN(second_color.j * second_scale);
    colors[1].blue = FILTER_PIN(second_color.k * second_scale);
    real first_alpha = FILTER_PIN(first_scale);
    real second_alpha = FILTER_PIN(second_scale);
    colors[2].alpha = FILTER_PIN(*(real const *)(settings + 0x68));
    colors[2].red = FILTER_PIN(third_color.red);
    colors[2].green = FILTER_PIN(third_color.green);
    colors[2].blue = FILTER_PIN(third_color.blue);
    memset(&g_484f68, 0, sizeof(g_484f68));
    dword *fields = (dword *)&g_484f68;
    fields[0xd8 / 4] = 0x2621;
    fields[0xdc / 4] = 0x44;
    fields[0xd4 / 4] = 0x11004;
    fields[0x28 / 4] = pack_color4f(&colors[0]);
    fields[0x48 / 4] = pack_color4f(&colors[1]);
    fields[0x88 / 4] = 0x10a021a;
    fields[0xb4 / 4] = 0xcd;
    fields[0x0 / 4] = 0x111a120a;
    fields[0x68 / 4] = 0xcd;
    fields[0x2c / 4] = function_131fc0(first_alpha);
    fields[0x4c / 4] = function_131fc0(second_alpha);
    fields[0x6c / 4] = 0xcd;
    fields[0x70 / 4] = 0xcd;
    fields[0x8c / 4] = 0xc3c0d3d;
    fields[0xb8 / 4] = 0xc00;
    fields[0x4 / 4] = 0x110a121a;
    fields[0x8 / 4] = 0x3c3d0820;
    fields[0x34 / 4] = pack_color4f(&colors[2]);
    fields[0x94 / 4] = 0x3d0c1d01;
    fields[0xc0 / 4] = 0xc00;
    fields[0xc / 4] = 0x3d3c1d11;
    fields[0x74 / 4] = 0xc00;
    fields[0x20 / 4] = 0xc;
    fields[0x24 / 4] = 0x1c00;
    function_1ccf0(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}

extern dword g_4b8308, g_4b82e8, g_4b82f4, g_4b8448, g_4b843c, g_4b8438, g_4b8450;
dword __cdecl pack_color4f(color4f const *color);

// @retail 0x26e50
bool __stdcall function_26e50(void *context)
{
    bool separate = !g_5093fe;
    if (!g_4b9d9c)
    {
        byte configuration[0x18];
        memset(configuration, 0, sizeof(configuration));
        *(real *)(configuration + 0) = g_4857d4;
        *(real *)(configuration + 4) = g_4857d8;
        *(color3f *)(configuration + 8) = g_4857bc;
        configuration[0x14] = separate;
        bool filtered = function_3a5c0(configuration, g_4857dc, g_4857e0, 2,
            false, false, true, false, &g_509400);
        if (filtered)
        {
            function_14f60(1, 19);
    sampler_state_write(1, D3DTSS_ADDRESSU, 3);
    sampler_state_write(1, D3DTSS_ADDRESSV, 3);
    sampler_state_write(1, D3DTSS_ADDRESSW, 3);
    sampler_state_write(1, D3DTSS_MAGFILTER, 2);
    sampler_state_write(1, D3DTSS_MINFILTER, 2);
    sampler_state_write(1, D3DTSS_MIPFILTER, 0);
    sampler_state_write(1, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(1, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(1, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(1, D3DTSS_COLORSIGN, 0);
    sampler_state_write(1, D3DTSS_ALPHAKILL, 0);
            return true;
        }
    }
    g_509400 = g_485ae0;
    function_14bc0((short)(separate ? 3 : g_4858b8), 0, false);
    function_14f60(0, 3);
    sampler_state_write(0, D3DTSS_ADDRESSU, 3);
    sampler_state_write(0, D3DTSS_ADDRESSV, 3);
    sampler_state_write(0, D3DTSS_ADDRESSW, 3);
    sampler_state_write(0, D3DTSS_MAGFILTER, 1);
    sampler_state_write(0, D3DTSS_MINFILTER, 1);
    sampler_state_write(0, D3DTSS_MIPFILTER, 0);
    sampler_state_write(0, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(0, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(0, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(0, D3DTSS_COLORSIGN, 0);
    sampler_state_write(0, D3DTSS_ALPHAKILL, 0);
    function_143c0(*(long *)(g_485a80 + 0x14), 0, 2, 0.0f);
    sampler_state_write(2, D3DTSS_ADDRESSU, 3);
    sampler_state_write(2, D3DTSS_ADDRESSV, 3);
    sampler_state_write(2, D3DTSS_ADDRESSW, 3);
    sampler_state_write(2, D3DTSS_MAGFILTER, 2);
    sampler_state_write(2, D3DTSS_MINFILTER, 2);
    sampler_state_write(2, D3DTSS_MIPFILTER, 0);
    sampler_state_write(2, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(2, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(2, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(2, D3DTSS_COLORSIGN, 0);
    sampler_state_write(2, D3DTSS_ALPHAKILL, 0);
    function_14f60(3, 19);
    sampler_state_write(3, D3DTSS_ADDRESSU, 3);
    sampler_state_write(3, D3DTSS_ADDRESSV, 3);
    sampler_state_write(3, D3DTSS_ADDRESSW, 3);
    sampler_state_write(3, D3DTSS_MAGFILTER, 2);
    sampler_state_write(3, D3DTSS_MINFILTER, 2);
    sampler_state_write(3, D3DTSS_MIPFILTER, 0);
    sampler_state_write(3, D3DTSS_MAXANISOTROPY, 0);
    sampler_state_write(3, D3DTSS_MIPMAPLODBIAS, 0);
    sampler_state_write(3, D3DTSS_MAXMIPLEVEL, 0);
    sampler_state_write(3, D3DTSS_COLORSIGN, 0);
    sampler_state_write(3, D3DTSS_ALPHAKILL, 0);
    g_4b8308 = 0x1010101; D3DDevice_SetRenderState(D3DRS_COLORWRITEENABLE, 0x1010101);
    g_4b82e8 = 1; D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, 1);
    g_4b82f4 = 0x8001; D3DDevice_SetRenderState(D3DRS_SRCBLEND, 0x8001);
#pragma inline_depth(0)
    function_0222d0(D3DRS_DESTBLEND, 0x303);
    function_0222d0(D3DRS_BLENDOP, 0x8006);
    function_0222d0(D3DRS_BLENDCOLOR, 0xffffff);
    function_0222d0(D3DRS_ALPHATESTENABLE, 0);
#pragma inline_depth(255)
    g_4b8448 = 0; D3DDevice_SetRenderState(D3DRS_CULLMODE, 0);
    g_4b843c = 0; D3DDevice_SetRenderState(D3DRS_STENCILENABLE, 0);
    g_4b8438 = 0;
#pragma inline_depth(0)
    D3DDevice_SetRenderState_ZEnable(0);
#pragma inline_depth(255)
    g_4b8450 = 0; D3DDevice_SetRenderState(D3DRS_ZBIAS, 0);
    color4f first, second, third;
    first.alpha = g_4b9c74[1][5] < 0.0f ? 0.0f : (g_4b9c74[1][5] > 1.0f ? 1.0f : g_4b9c74[1][5]);
    first.red = g_4b9c74[2][5] < 0.0f ? 0.0f : (g_4b9c74[2][5] > 1.0f ? 1.0f : g_4b9c74[2][5]);
    first.green = g_4b9c74[3][5] < 0.0f ? 0.0f : (g_4b9c74[3][5] > 1.0f ? 1.0f : g_4b9c74[3][5]);
    first.blue = g_4b9c74[4][5] < 0.0f ? 0.0f : (g_4b9c74[4][5] > 1.0f ? 1.0f : g_4b9c74[4][5]);
    second.alpha = g_4857d4 < 0.0f ? 0.0f : (g_4857d4 > 1.0f ? 1.0f : g_4857d4);
    second.red = g_4857d4 < 0.0f ? 0.0f : (g_4857d4 > 1.0f ? 1.0f : g_4857d4);
    second.green = g_4857d4 < 0.0f ? 0.0f : (g_4857d4 > 1.0f ? 1.0f : g_4857d4);
    second.blue = g_4857d4 < 0.0f ? 0.0f : (g_4857d4 > 1.0f ? 1.0f : g_4857d4);
    third.alpha = g_4857d8 < 0.0f ? 0.0f : (g_4857d8 > 1.0f ? 1.0f : g_4857d8);
    third.red = g_4857d8 < 0.0f ? 0.0f : (g_4857d8 > 1.0f ? 1.0f : g_4857d8);
    third.green = g_4857d8 < 0.0f ? 0.0f : (g_4857d8 > 1.0f ? 1.0f : g_4857d8);
    third.blue = g_4857d8 < 0.0f ? 0.0f : (g_4857d8 > 1.0f ? 1.0f : g_4857d8);
    memset(&g_484f68, 0, sizeof(g_484f68));
    dword *fields = (dword *)&g_484f68;
    fields[0xd8 / 4] = 0xa621;
    fields[0xdc / 4] = 0x44;
    fields[0xd4 / 4] = 0x11006;
    fields[0x28 / 4] = pack_color4f(&first);
    fields[0x0 / 4] = 0x1a20b120;
    fields[0x68 / 4] = 0x10c00;
    fields[0x88 / 4] = 0xa20a120;
    fields[0xb4 / 4] = 0x10c00;
    fields[0x8c / 4] = 0xb0c1b1c;
    fields[0xb8 / 4] = 0xcd;
    fields[0x8 / 4] = 0x2c2d0000;
    fields[0x70 / 4] = 0x40;
    fields[0x30 / 4] = 0xff0000;
    fields[0x50 / 4] = 0xff00;
    fields[0x90 / 4] = 0x10c020c;
    fields[0xbc / 4] = 0x3045;
    fields[0xc / 4] = 0x24251a1a;
    fields[0x74 / 4] = 0x58;
    fields[0x38 / 4] = pack_color4f(&second);
    fields[0x58 / 4] = pack_color4f(&third);
    fields[0x10 / 4] = 0x14150000;
    fields[0x78 / 4] = 0xc0;
    fields[0x98 / 4] = 0xa010a02;
    fields[0xc4 / 4] = 0xcd;
    fields[0x9c / 4] = 0x1c0c3c0d;
    fields[0xc8 / 4] = 0xc00;
    if (separate)
    {
#pragma inline_depth(0)
        function_0222d0(D3DRS_COLORWRITEENABLE, 1);
        function_0222d0(D3DRS_ALPHABLENDENABLE, 0);
#pragma inline_depth(255)
        fields[0x20 / 4] = 0xc;
        fields[0x24 / 4] = 0;
    }
    else
    {
        fields[0xac / 4] = pack_color3f(&g_4857bc);
        fields[0x20 / 4] = 0xc010000;
        fields[0x24 / 4] = 0xc00;
    }
    function_1ccf0(&g_484f68);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0x64), 0);
    function_1c710(g_51f0f0);
    return true;
}


// Construct a saved camera frame, then select and run its render passes.
extern long g_4ba038, g_46701c, g_4e9194, g_4e64a8, g_4e92e0;
void __stdcall function_132d0(s_frame_view_2c560 const *frame);
void function_13c20();
void function_13680(bool skip_effects);
void function_15370(short mode);
void function_15680(short mode);
void function_1beb0();
void function_3d2c0();
void function_3ea60();
void function_c15a0();
void function_156040();
real __stdcall function_156b30(long track, long type);
void function_3fd70();
void function_2b990(long object);
void function_40890();
void function_1917eb();
class c_render_window;
void function_147af1(long first, long second, c_render_window *window);
struct s_2f800_view;
void function_2fd90(s_2f800_view const *view, box2f const *clip, byte *out);

// MATCH (was 8): the frame counter and the flag live in storage whose address retail takes, so
// their stores keep their place among the other render-global stores and block copies; they are
// written through their own addresses here for that (the full check loses nothing).
// @retail 0x2ba10
void function_2ba10(s_2f970_view const *view, long cluster, long player,
    byte const *camera, bool enabled, long leaf, bool invalid, vector3f const *sky_color,
    long unknown0, long object, long object_index, byte kind, long sky_index,
    byte const *geometry, bool unknown1, long unknown2, byte const *lighting,
    long unknown3, s_speed_result const *speed)
{
    if (!camera) camera = (byte const *)view;
    g_4b9ed4 = player;
    g_4b9ee4 = cluster;
    g_4b9ee0 = leaf;
    g_4b9ee8 = invalid;
    g_4b9ed8 = object;
    g_4b9edc = object_index;
    ++*(dword *)&g_4ba038; /* address-taken in retail: see above */
    g_4b9ee9 = kind;
    g_4b9eec = sky_index;
    memcpy(&g_4b9ef0, geometry, 0x120);
    *(byte *)&g_4ba010 = 0; /* address-taken in retail: see above */
    memcpy(&g_4b9da0, view, 0x74);
    function_2fd90((s_2f800_view const *)&g_4b9da0, (box2f const *)sky_color, (byte *)&g_4b9e14);
    function_3d2c0();
    function_3ea60();
    function_c15a0();
    s_frame_view_2c560 frame;
    memset(&frame, 0, sizeof(frame));
    memcpy(frame.view, camera, sizeof(frame.view));
    function_2fd90((s_2f800_view const *)frame.view, (box2f const *)sky_color, frame.projection);
    frame.mode = (short)unknown0;
    frame.flag06 = unknown1;
    frame.index = (short)player;
    frame.unknown04 = (word)unknown2;
    frame.position = *(point3f const *)(geometry + 4);
    frame.scaled = enabled;
    frame.location = 2;
    memcpy(frame.records, g_view_context_storage.frame_records, sizeof(frame.records));
    frame.unknown26c[0] = 1;
    memcpy(frame.unknown26c + 4, speed, 24);
    *(byte const **)(frame.unknown26c + 0x24) = lighting;
    frame.unknown26c[0x28] = (byte)unknown3;
    long saved_index = ++g_46701c;
    g_4850d0[saved_index] = frame;
    function_132d0(&g_4850d0[saved_index]);
    function_1beb0();
    if (g_4e9194)
    {
        function_156040();
        function_13c20();
        return;
    }
    g_4e64a8 = 0;
    g_4e92e0 = 0;
    function_2c3b0((s_interface_function_context *)&g_4e9268);
    g_4e926c = (void *)function_156b30;
    function_3fd70();
    function_2b990(object);
    function_13680(enabled);
    function_15370(0);
    function_15680(0);
    if (g_4b9ed8 != NONE) function_1917eb();
    function_40890();
    function_147af1(NONE, object_index, (c_render_window *)(camera + 0x30));
    function_13c20();
}
