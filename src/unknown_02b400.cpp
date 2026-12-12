// @flags /O2 /arch:SSE /Gr
#include "shader_storage.h"
#include "timed_effect.h"
#include "visibility_storage.h"
/* UNKNOWN_02B400.CPP: vector math and rectangular grid placement */

#include "unknown_11c920.h"
#include "frame_storage.h"
#include "reset_storage.h"
#include "unknown_0259d0.h"
#include <math.h>
#include "globals.h"
#include "vector_products.h"

struct s_masked_list;
typedef void (__stdcall *masked_list_proc)(long value, short mask);
void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc);
void __stdcall function_c3340(long light_index, long unused);
void function_3eec0();

// @retail 0x2c340
void function_2c340(bool enabled)
{
	if (enabled)
	{
		masked_list_iterate(g_547f98, 0xffff, (masked_list_proc)function_c3340);
		function_3eec0();
	}
}

struct s_2f800_source
{
	point3f position;
	byte unknown0c[0x14];
	vector3f forward;
	vector3f up;
	byte unknown38[0x14];
	real angle;
	real scale;
};

struct s_2f800_view
{
	point3f position;
	vector3f forward;
	vector3f up;
	bool flag24;
	byte unknown25[3];
	real angle;
	real scale;
	byte unknown30[0x10];
	real near_distance;
	real far_distance;
	byte unknown48[0x10];
	bool flag58;
};

struct s_2f800_size
{
	short width, height;
};

real g_5234dc;

struct s_2f970_view
{
	byte unknown00[0x30];
	short top, left, bottom, right;
	short outer_top, outer_left, outer_bottom, outer_right;
	byte unknown40[0x18];
	bool crop;
	byte unknown59[3];
	real center_x, center_y, crop_scale;
	bool offset;
	byte unknown69[3];
	real offset_x, offset_y;
};

bool g_4ba019;

struct s_short_bounds_3f660
{
	short top, left, bottom, right;
};

// The volatile crop pointer, the two volatile out[3] reads and the reference that delays the offset arm's out[1]
// store stand for retail's reloads after the g_4ba019 store: in retail the flag lives in a larger address-taken
// aggregate (0x13c20 copies 0x120 bytes to 0x4b9ef0, ending at 0x4ba010), so its store may alias view and out.
// Without each of them: crop pointer 77, crop out[3] 30, offset out[3] 51, reference 19, all four 88 (492 B).
// Earlier forms (score 33 before the match): 0.5f in XMM4 (retail XMM5) and crop arm schedule; caller 0x13c20 passes
// global &g_4b9da0 as view. Tried (22 trials, 14 matched peers MATCH): splitting `new_width = view->crop_scale * width;` and
// `new_height = view->crop_scale * height;` with `out[0..3] = x/y +/- new_w/h * 0.5f` fixes 0.5f in XMM5 and all crop
// arithmetic/stores (6, first +0x106); ordering x before height and dropping crop_scale's volatile and right_result hits
// 0 (MATCH, not kept: still uses main's volatile crop pointer through view); same clean body with zero volatile and a
// diagnostic escaped g_4ba019 hits 0 (MATCH, not kept); clean body without escape 86-88 (492-494 B), only out[3]
// volatile 77 (503 B, +0xbd); early return in crop 40; x-then-y crop 55; inline width/height 74; box2f view 55;
// vertical_scale first 129; inline crop helper 61; local box2f copy 166; scenario helper 123 (loses 0x3f660).
// M3 lane 15 r149 (MATCH): the crop sizes named once (new_width/new_height, each read twice) with the crop_scale volatiles
// dropped 21; the half step parenthesised, `((center + 1.0f) * 0.5f) * size`, 9 (the chain no longer reassociates
// the size ahead of 0.5f); the four outputs in index order 0 (every other order of the four 10-25).
// @retail 0x2f970
bool function_2f970(s_2f970_view const *view, real *out)
{
    real center_x = (view->outer_right + view->outer_left) * 0.5f;
    real center_y = (view->outer_top + view->outer_bottom) * 0.5f;
    real vertical_scale = 2.0f / (view->outer_bottom - view->outer_top);
    real horizontal_scale = (real)(view->bottom - view->top) / (view->right - view->left) * vertical_scale;
    out[0] = (view->left - center_x) * horizontal_scale;
    out[1] = (view->right - center_x) * horizontal_scale;
    out[2] = (center_y - view->bottom) * vertical_scale;
    out[3] = (center_y - view->top) * vertical_scale;
    g_4ba019 = view->crop || view->offset;
    if (g_4e0350)
        g_4ba019 |= *(short *)((byte *)g_4e0350 + 0x10) == 2;
    bool const volatile *crop = &view->crop;
    if (*crop)
    {
        real width = out[1] - out[0];
        real height = *(real const volatile *)&out[3] - out[2];
        real new_width = view->crop_scale * width;
        real new_height = view->crop_scale * height;
        real x = ((view->center_x + 1.0f) * 0.5f) * width + out[0];
        real y = ((view->center_y + 1.0f) * 0.5f) * height + out[2];
        out[0] = x - new_width * 0.5f;
        out[1] = new_width * 0.5f + x;
        out[2] = y - new_height * 0.5f;
        out[3] = new_height * 0.5f + y;
    }
    else if (view->offset)
    {
        real x = (real)((out[1] - out[0]) * (1.0f / 640.0f)) * view->offset_x;
        real y = (real)((*(real const volatile *)&out[3] - out[2]) * (1.0f / 480.0f)) * view->offset_y;
        out[0] += x;
        real right = out[1] + x;
        real const &right_result = right;
        out[2] -= y;
        out[3] -= y;
        out[1] = right_result;
    }
    return true;
}

// @retail 0x2f800
void function_2f800(s_2f800_view *view, s_2f800_source const *source, s_2f800_size const *first, s_2f800_size const *second)
{
	(void)&second;
	if (source)
	{
		view->position = source->position;
		view->forward = source->forward;
		view->up = source->up;
		view->angle = source->angle;
		view->scale = source->scale;
		real factor = 0.785f;
		if (first && second)
		{
			long ratio = first->width * second->height * 100 / (first->height * second->width);
			if (ratio == 200)
				factor = 0.5f;
			else if (ratio == 50)
				factor = 0.8f;
		}
		view->angle *= factor;
		view->scale *= factor;
	}
	else
	{
		view->position = *g_468788;
		view->forward = *g_4687a8;
		view->up = *g_4687b0;
		view->scale = 1.0f;
		view->angle = (real)(2.0 * atan2((double)(tan(g_5234dc * 0.5f) * 0.75f), 1.0));
	}
	view->flag24 = false;
	view->near_distance = g_485ad4.lo;
	view->far_distance = g_485ad4.hi;
	view->flag58 = false;
}

extern byte g_485ac2;
struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;

struct s_projection_scalars
{
	box2f clip;
	real width, height;
	real half_width, half_height;
	real offset_x, offset_y;
	real scale_x, scale_y;
	real left, right, bottom, top;
};

byte function_016a90();

// @retail 0x2fb70
void function_2fb70(s_2f800_view const *view, box2f const *clip, s_projection_scalars *out)
{
    short const *viewport = (short const *)view->unknown30;
    out->width = (real)(viewport[3] - viewport[1]);
    out->height = (real)(viewport[2] - viewport[0]);
    if (!clip)
    {
        out->clip.x0 = out->clip.y0 = -1.0f;
        out->clip.x1 = out->clip.y1 = 1.0f;
    }
    else
        out->clip = *clip;
    out->half_width = (out->clip.x1 - out->clip.x0) * 0.5f;
    out->half_height = (out->clip.y1 - out->clip.y0) * 0.5f;
    out->offset_x = (out->clip.x1 + out->clip.x0) / out->half_width * -0.5f;
    out->offset_y = (out->clip.y0 + out->clip.y1) / out->half_height * -0.5f;
    real tangent = (real)tan((double)(view->angle * 0.5f));
    real aspect = out->width / out->height;
    if (function_016a90())
    {
        aspect *= 4.0f / 3.0f;
        if (g_510c50 && ((byte *)g_510c50)[5])
            tangent = 0.5625f * (tangent * (4.0f / 3.0f));
    }
    else if (g_510c50 && ((byte *)g_510c50)[5])
    {
        real scale = out->height * (1.0f / 480.0f);
        out->clip.y0 = out->clip.y0 * scale;
        out->clip.y1 = scale * out->clip.y1;
    }
    out->scale_x = 1.0f / (out->half_width * aspect * tangent);
    out->scale_y = 1.0f / (out->half_height * tangent);
    out->left = 0.0f - (out->offset_x + 1.0f) * (1.0f / out->scale_x);
    out->right = 0.0f - (out->offset_x - 1.0f) * (1.0f / out->scale_x);
    out->bottom = 0.0f - (out->offset_y + 1.0f) * (1.0f / out->scale_y);
    out->top = 0.0f - (out->offset_y - 1.0f) * (1.0f / out->scale_y);
}

#define k_real_epsilon 0.0001f

/* rounds a real up to a long, from its bits. `inline`: retail's callers get no register summary for this
   function. 0x48ee0 reads the clamped size back from its stack home after the first call (`movss xmm0, [esp + 0xc]`
   at 0x490f5) and takes the aspect from memory at both, and 0x184440 reloads its inverse spacing and both clamp
   constants after each call (0x184f0d, 0x184f68); without the keyword both keep those values in XMM registers
   across the calls. With it 0x48ee0 matches byte for byte. */
// @retail 0x48e70
inline long function_48e70(real value)
{
	long bits = *(long *)&value;
	long exponent = (bits >> 23) & 255;
	long shift = 150 - exponent;
	long mantissa = ((bits & 0x7fffff) | 0x800000) >> shift;
	long sign = bits >> 31;
	long result = ((mantissa ^ sign) - sign) & ~((exponent - 127) >> 31);
	long increment;
	if (!sign && bits && (((exponent - 127) >> 31) || (((1 << shift) - 1) & bits & 0x7fffff)))
		increment = 1;
	else
		increment = 0;
	return result + increment;
}

struct s_sphere_plane_volume
{
	point3f center;
	real radius;
	long count;
	plane3f *planes;
};

// @retail 0x38390
bool function_38390(point3f const *point, s_sphere_plane_volume const *volume)
{
	vector3f delta;
	delta.i = point->x - volume->center.x;
	delta.j = point->y - volume->center.y;
	delta.k = point->z - volume->center.z;
	real distance = delta.i * delta.i;
	distance += delta.k * delta.k;
	distance += delta.j * delta.j;
	bool result = false;
	if (distance < volume->radius * volume->radius)
	{
		bool outside = false;
		for (long i = 0; i < volume->count; ++i)
		{
			plane3f const *plane = &volume->planes[i];
			real distance_to_plane = point->x * plane->i + plane->j * point->y + plane->k * point->z - plane->d;
			if (distance_to_plane > k_real_epsilon)
			{
				outside = true;
				break;
			}
		}
		result = !outside;
	}
	return result;
}

// @retail 0x1c1a0
double __cdecl function_1c1a0(real value)
{
	return fabs(value);
}

// @retail 0x1d6d0
double __stdcall function_1d6d0(real value)
{
	return ceil(value);
}

// @retail 0x2b460
double __cdecl function_2b460(real value)
{
	return floor(value);
}

__declspec(noinline) double __stdcall function_2b480(real value);

// @retail 0x2b480
double __stdcall function_2b480(real value)
{
	return floor(value);
}

/* Preserve the retail call boundary used by 0x2c2a70. */
__declspec(noinline) inline real normalize2d(point2f *v);

// @retail 0x2b400
inline real normalize2d(point2f *v)
{
	real m = (real)sqrt(v->x * v->x + v->y * v->y);
	if (!(fabs(m) < k_real_epsilon))
	{
		real inv = 1.f / m;
		v->x = v->x * inv;
		v->y = inv * v->y;
		return m;
	}
	return 0.f;
}

// @retail 0x4efb0
inline vector3f *function_4efb0(vector3f *v)
{
	real length_squared = v->i * v->i + v->j * v->j + v->k * v->k;
	if (length_squared != 0.0f)
	{
		real inverse = (real)(1.0f / sqrt(length_squared));
		v->i = (real)(v->i * inverse);
		v->j = (real)(v->j * inverse);
		v->k = (real)(v->k * inverse);
	}
	return v;
}

// @retail 0x461c0
long function_461c0(point3f const *a, point3f const *b, real radius)
{
	/* Retail receives the radius on the stack. */
	real const *radius_reference = &radius;
	vector3f delta;
	vector3d_from_points3d(a, b, &delta);
	real distance_squared = delta.i * delta.i;
	distance_squared += delta.k * delta.k;
	distance_squared += delta.j * delta.j;
	if (distance_squared <= *radius_reference * *radius_reference)
		return 1;
	return 0;
}

struct s_grid_pair
{
	short x;
	short y;
};

// @retail 0x2f600
void function_2f600(long count, long mode, s_grid_pair *out)
{
	long x = 1;
	long y = 1;
	bool narrow = mode == 1;
	while (x * y < count)
	{
		bool grow;
		if (narrow)
			grow = x < y;
		else
			grow = x <= y;
		if (grow)
			++x;
		else
		{
			x = 1;
			++y;
		}
	}
	out->x = (short)x;
	out->y = (short)y;
}

// @retail 0x2f640
void function_2f640(long index, s_grid_pair const *dimensions, s_grid_pair *extent,
	long count, long mode, s_grid_pair *out)
{
	extent->x = extent->y = 1;
	long width = dimensions->x;
	long area = width * dimensions->y;
	long offset = 0;
	if (count < area)
	{
		if (mode == 1)
		{
			if (!index)
				extent->x = 2;
			else
				offset = 1;
		}
		else if (!index)
			extent->y = 2;
		else
			offset = index / width;
	}
	long position = index + offset;
	out->x = (short)(position % dimensions->x);
	out->y = (short)(position / dimensions->x);
}


#include <string.h>
void function_141590(transform4x3f const *in, transform4x3f *out);

PRIVATE __forceinline void normalize_projection_axis(vector3f *axis)
{
    real length = (real)sqrt(axis->k * axis->k + axis->j * axis->j + axis->i * axis->i);
    if (!(fabs(length) < 0.0001f))
    {
        real inverse = 1.0f / length;
        axis->i *= inverse;
        axis->j *= inverse;
        axis->k *= inverse;
    }
}

struct s_2fd90_projection
{
    transform4x3f inverse;
    transform4x3f camera;
    real bounds[4];
    real matrix[16];
    real half_width, half_height;
};

// score 122 (was 206; my stand-in image): right through the existing cross3f of the forward and up vectors and backward
// through vector3f_negate_ab (the hand-written copies removed). Earlier: score 206 (was 221): the cutting plane's distance is now accumulated on the member in three statements (221 -> 206
// in the plain check). Held lead (layout flipper): right through the existing cross3f_staged of the forward and up
// vectors and backward through the existing vector3f_negate_ab of the forward vector (this body writes both out)
// 137, with the accumulation 122, at 1278 B in the plain check, but the full check then loses the matched 0x1c4590
// (0 -> 5) and 0x24cf66 (0 -> 2), so main's hand-written right and backward stay. Still differs from +0x11 (the right
// vector's three components take xmm0..xmm2 in another order; the helper form fixes that and leaves +0x28a: the bounds
// copy and the half sizes interleave in another order, the near-plane block's registers, retail keeping the plane's
// i, j, k, d in xmm2, xmm3, xmm0, xmm1, and the scaling's shared factor). Tried (M3 lane 15 r158, plain check; the
// reduced image builds this body differently; a forced-ranking search over 40 single decisions on the helper form,
// with its callees kept, finds nothing below 122), each on the helper form: the half sizes computed before the bounds
// copy 123, 107 with the next two (lead, not kept: a statement order); the fabs sum written i then j 136, 121 with the
// accumulation (gain under the bar); the plane rotation through the existing matrix_transform_vector with its header
// included earlier 147 (first +0x30: the earlier include flips the second cross product's operand order); the bounds
// typed as the existing box2f and copied by aggregate assignment 122 (same code); the flip through
// vector3f_negate_ab on the plane's normal 124; the near-plane branch storing d first 122; the scaling written
// `reciprocal * plane.i * scale` 122 and as `*=` 122.
// Earlier 221 in a full build with stand-in SDK headers (was 256): up is the shared cross3f of right and the forward
// vector (retail loads each field and multiplies by a register), and the half sizes multiply size by scale.
// Roasted-Codes (draft #1563, released 2026-11-27; body left as above, 221 at 1278 of 1278 bytes): the half sizes
// computed before the bounds copy, the fabs sum written i then j and plane.d accumulated on the member in three
// statements 191 at 1278 B (first difference +17; whole-image checks lose no matched function). Adding the existing
// cross3f_staged for right and vector3f_negate_ab for backward on that base 107 at 1278 B (first difference +738), but
// that combination loses the matched 0x1c4590 (0 -> 5) and 0x24cf66 (0 -> 2) on two of three bases, so it is not a
// stable base. A fixed two-component plane-scaling loop (reduced image) 102 at 1279 B, 105 on the member-accumulator
// base: it puts i before j and worsens the prefix and output stores, where retail wants j first with the reciprocal
// as the destination. A whole-image permuter run from the 191 form (141 tries) found nothing lower.
// M3 lane 5 r259 (H2M_FAST; plain where noted): right through the existing cross3f of the forward and up vectors and
// backward through the externally linked vector3f_negate of src/unknown_0b7740.cpp 122 at +0x28a in the plain check,
// 0x1c4590 and 0x24cf66 still matched; through the header's vector3f_negate_ab instead the same 122, but the plain check
// then loses 0x1c4590 (0 -> 5) and 0x24cf66 (0 -> 2) (a new header-helper instance in this file). Held under the layout
// flipper rule (which of the two helpers is called would be chosen by the flippers), so main's hand-written right and
// backward stay. On the 122 form the allocator ranks right.i, j and k equal (164) and colours them in creation order;
// retail's colours need right.i coloured last, which cross3f gives. It still differs from +0x28a: the bounds copy and
// the half sizes interleave in another order, the near-plane block's colours and its sum's operand order (retail keeps
// plane.d as the destination), and the scaling block. Also tried: right through cross3f alone 216 (colours retail's,
// three products load the other operand first), with the `f` pointer as cross3f's first operand 204, `f` for both
// crosses 288 (1258 B), named `forward` for both 288; with 1-7 unused initialised locals (diagnostic) 202, 198, 194, 194,
// 194, 196, 198; that with 1-3 redundant parentheses on backward's first negation 194 each; the vector3f_negate_ab form
// with 1-7 unused locals (diagnostic) 122, 122, 124, 126, 146, 140, 126. On the 122 form: the near-plane else arm's
// zeroes as two statements 126, chained j first 126; plane.d's last two products written plane first 122 (same code);
// the cutting plane read k, j, i 128; the fabs sum written i then j 121.
// M3 lane 6 r258 (fast screen with the callees 0x2fb70 and 0x141590 listed, which reproduces the plain 206; 0x1c4590 and
// 0x24cf66 still MATCH): right through the existing cross3f with the `f` pointer as its first operand 204 (re-measure),
// through cross3f_staged the same way 204, through cross3f of the view's forward and up 216 (right's colours become
// retail's; the j and k products then load up first where retail loads forward); `f` used for every forward read
// (both crosses and backward) 288 (1258 B); backward as a copy of the forward vector negated in place 340 on the
// cross3f form, 349 on this body (1305-1308 B, the copy goes through memory). Body unchanged.
// M3 lane 3 r326 (h2m fast with 0x2fb70 and 0x141590; control 206). The held helper form re-measured 122 (aligned 93,
// first +0x28a; the reduced image needs a function of 0xb7740's file listed, or the negate stays a call: 315). Forms
// on this body: the scaling's shared factor named once 206 (same code); the scaling written `scale * reciprocal *
// plane.i` 206 (same code); the near-plane else arm storing d first 206 (same code); the cutting plane's fields read
// at each use with no i/j/k locals 244; the far distance read after the reciprocal 206 (same code).
// M3 lane 6 r263 (h2m fast with 0x2fb70 and 0x141590; control 206). Allocator reading: right.i, j and k rank equal (164)
// and colour by creation stamp (i 75, j 68, k 62: the first statement is stamped last), so i takes XMM0; retail needs
// j, k, then i (XMM0, XMM1, XMM2). Forms: the `f` pointer for every forward read of right 206 (same code); an up
// pointer for right's up reads 208, with the `f` pointer for every forward read 208; right's rows written j, k, i 206
// (the schedule follows the statement order, so the rows move with the colours); the forward read directly in every
// row (no pointer) 208.
// M3 lane 6 r275 (h2m fast with 0x2fb70, 0x141590 and 0x3f660; control 206). A forced-ranking search names the lever:
// right's i, j and k rank equal (164: 154 from the entry block and 10 from the scaling block) and colour by creation
// order; one point less for right.i alone (164 -> 163) gives retail's colours (j XMM0, k XMM1, i XMM2) and 182 with the
// first difference at +0x11e, so the target is a form that drops right.i's weight below j's and k's (one reference
// fewer, or one block where it is live but not read) without moving the rows' statement order. Forms, none of which
// moves right.i's weight: right as a three-value initialiser 206 (same code); backward as a three-value initialiser 206
// (same code); the header normalize3d for all three axes 250; up's cross through the `f` pointer 221; the normalizer's
// length through dot3f 206 (same code); its scaling through the existing vector3f_scale 206.
// M3 lane 14 r214 (h2m fast with 0x2fb70, 0x141590 and 0x2c790; control 122 at 1278 B, +0x28a, aligned 93). A
// forced-ranking search over 90 single decisions finds one gain: plane.j coloured XMM3 120 (retail's j XMM3, d XMM1;
// ours j XMM1, d XMM3, the three rows tying at 146 and colouring by stamp, j first). Forms: the scaling written j then i 120;
// as `plane.i *= reciprocal * scale` for both 122; plane.d's last product written plane first 122 (same code); the
// bounds copied as four element assignments 324 (1300 B), interleaved with the half sizes 323. Lead (a statement
// order, not kept): half_width computed before the bounds copy and half_height after it 110 at 1278 B (first +0x2c9,
// aligned 85; the copy and half-size rows then match), 108 with the scaling written j then i, 110 with the plane-first
// product; half_height before the copy and half_width after 115. On the 108 form a forced-ranking search over 40
// decisions finds nothing lower: what is left is the j/d colours, retail's copy of the reciprocal out of the divide's
// register (`divss xmm7, xmm0; movaps xmm0, xmm7`, scale then in XMM7) and the scaling's unshared reciprocal-times-scale
// product (computed once per row in retail). Body unchanged.
// M3 lane 2 r213 (fast screen with 0x2fb70, 0x141590 and 0x2c790; control 122, aligned 93, register-masked 46). Retail
// does not share the scaling's reciprocal-times-scale product between the rows (j row first; the reciprocal copied to
// a second register for it), which also gives the scale its extra references. Forms: the rows j then i 120 (an order
// move); with either row spelled scale first 120 (same code), i first with the j row spelled scale first 122 (same
// code: commuted spellings are still shared); the two rows as a counted loop over the normal's array 119 ascending,
// 121 descending, ascending with `*=` 119 (1279 B each, first +0x12: the product is then computed per row, but the
// first cross product's operand sides flip); on the held half-size order (110), the descending loop 109 and the
// ascending loop 107 (1279 B, +0x12, register-masked 33), its counter declared at the top or first 107 (same code),
// a `short` counter 259 (1321 B). Diagnostic: 1-7 unused initialised locals at the top of the 107 form 109, 111,
// 111, 129, 129, 109, 107, the +0x12 flip in each. Body unchanged.
// M3 lane 14 r216 (fast screen with 0x2fb70, 0x141590 and 0x2c790; control 122 at 1278 B, +0x28a). Retail divides into
// the 1.0 register and copies the reciprocal out to XMM0 (its own colour, ranked above the divide's temporary: one more
// reference from the unshared second row product); ours keeps it in the divide's register. Forms: the scale stored
// straight into plane.k and read from there by the rows and the d row 138 (1263 B, first +0x30), with the j row first
// 138; the reciprocal written over plane.k (and read from it) 205 (frame 0x70); the far distance read from the view
// at each use 198 (1264 B, +0x2); the inverse matrix read through the projection at each use (no pointer local) 126
// (+0x30); the plane copied whole from the cutting plane and its normal rotated through a copied vector 372 (1324 B).
// Body unchanged.
// M3 lane 14 r217 (fast screen with 0x2fb70, 0x141590 and 0x2c790; control 122 at 1278 B, +0x28a, aligned 93). The near
// plane written as matched 0x168b40 writes the same transform (a position pointer, a distance local summed z, then d
// times scale, then y, then plane-first x) 137 (aligned 118: the rows' colours move away from retail's); the same with no
// position pointer 137; the position pointer alone on this body's sums 122 (same code); a distance local with this
// body's operand order 137; the flip through the existing plane_negate_168b40 122 (same code); the scaling rows j
// first as `plane.j * (reciprocal * scale)` 120 (still one shared product; an order move). Body unchanged.
// M3 lane 5 r313 (fast screen with 0x2fb70, 0x141590 and 0x2c790, MATCH each run; control 122 at 1278 B, +0x28a,
// aligned 76, masked 27). Allocator reading: the near-plane block's plane.i, j and k rank 146 and colour j, i, k by
// their stamps (the else arm read backwards: d, k, i, j), plane.d ranks 134 and comes last; retail needs k (XMM0)
// ahead of d (XMM1) ahead of i (XMM2) ahead of j (XMM3). Retail also keeps plane.d as the destination of each
// addition (one register through the whole sum); ours adds the last two products into the product's register, which
// cuts d's range to the last product. Forms: plane.d in four statements (the scaled distance first) 126 (every plane
// row rises by the same amount); that with the else arm's zeroes chained j first 130; plane.d as one expression in
// retail's order 137 (d then stays in one register as retail, but ranks 160 and takes XMM0 first; the j row's loads
// move), the same with the last two products written plane first 137 (same code); the distance's last two products as
// one `plane.d = plane.d + ...` statement 138; one expression with the else arm storing k first 138; the else arm
// storing k first alone 123. Body unchanged.
// M3 lane 8 r302 (reduced-image screen with 0x2fb70, 0x141590 and 0x2c790, MATCH each run; control 122 at 1278 B,
// +0x28a). Retail's scaling rows: the reciprocal (XMM0) is the destination of the j row's `reciprocal * scale` and a
// copy of it made earlier (XMM1) the destination of the i row's, so there are two reciprocal values and no shared
// product. Forms: the inverse-transform pointer formed at the top 122; the plane declared at the top 122; the far
// distance read at the top 309; the near test as `!view->near_distance` 122; the transform call given
// `&projection->inverse` with the pointer formed after it 122 (the four 122s the same code). Diagnostics (one-use
// copies, not kept): a second reciprocal local for the i row unshares the product (each row then multiplies a copy of
// the scale by the reciprocal) 112 (1279 B: the near-plane block's operand order moves), declared beside the
// reciprocal 112, with the i row first 110, after the near value 112, the copy used by the j row 112; the rows through
// a new forceinline term helper j first 120, i first 122 (still shared); `1.0f / plane.k` written at every use (no
// reciprocal local) 138, rows j first 138, only in the rows 137 (the reciprocal is then copied out of the divide's
// register as in retail, but the product stays shared). Body unchanged.
// M3 lane 8 r303 (fast screen with 0x2fb70, 0x141590 and 0x2c790, MATCH each run; control 122 at 1278 B, +0x28a,
// aligned 93). The two held statement-order and copy leads combine: half_width before the bounds copy and half_height
// after it with a second reciprocal local (declared after the near value) for the i row 98 (1279 B, first +0x2c9,
// aligned 112), with the j row first 100; on that, the else arm storing k ahead of the i/j zeroes 87 (aligned 83: the
// near-plane block's colours come back to this body's, j and d still swapped). Retail computes `reciprocal * scale` per
// row with the i row's reciprocal a register copy and the j row the reciprocal's last use; the copy local here is
// coalesced, so the rows multiply a copy of the scale instead. Also on the 98 form: plane.d as one expression in
// retail's order 95, with the else arm k first 91; the copy declared beside the reciprocal, just before the rows, or
// used by the j row 98 each (same code); the else arm k, d, then the zeroes 87 (same code). On the half-size order
// with the else arm k first: the rows as an ascending two-step loop 95 (+0x12, the first cross product's operands
// flip), descending 98; the plain rows 111. Body unchanged (each lead form is match-only).
// M3 lane 1 r234 (fast screen with 0x2fb70, 0x141590 and 0x2c790, MATCH each run; control 122 at 1278 B, +0x28a).
// Forms: the near-plane rows summed forward first (`forward.i * i + left.i * j + up.i * k`) 122 (same code); the
// cutting plane's distance read into a local beside i, j and k 122 (same code); its normal copied into a vector local
// first 355 (1313 B, first +0x3); the plane as four scalar locals 195 (1278 B, first +0x2: the frame grows to 0x78 and
// the entry's loads move), declared k, d, i, j 195 (the same code). Body unchanged.
// M3 lane 5 r318 (fast screen with 0x2fb70, 0x141590 and 0x2c790, MATCH each run unless noted; control 122 at 1278 B,
// +0x28a). Forms: the view's +0x48 bytes typed as a plane3f member read directly (no cast, no plane pointer) 126 (first
// +0x30); the near-plane transform (normal rows and distance) as a new inline helper taking the inverse, the
// cutting plane and the output plane 128 (+0x3e); the matrix fill as a new inline helper 320 (1262 B, and the
// matched 0x2c790 moves 0 -> 83); the near test as `!= 0.0f` with its arms swapped 147; `plane.k = scale` stored ahead
// of the two scaled rows 122. Body unchanged.
// M3 lane 1 r238 (H2M_FAST with 0x2fb70, 0x141590 and 0x2c790, MATCH each run; control 122 at 1278 B, +0x28a). Forms:
// the scaling rows through the existing vector3f_scale of the normal by `reciprocal * scale` (its header included)
// with plane.k set after 124 (the product stays shared); that header included alone 122 (same code); the half sizes
// written `0.5f * (size * scale)` 122 (same code); the scalars declared ahead of the projection pointer 122 (same
// code); the reciprocal computed ahead of the far distance 122 (same code). Body unchanged.
// F542: the frame and inverse call match. At +0x28a the bounds load precedes the width product, then the
// two rows share one reciprocal times scale. Separate slopes 184, a slope point 188, divide in place 184,
// separate planes 122, vector3f_assign for scaled rows 124, vector3f_rotate_into_axes 355 (0x2c790 to 83).
// Direct d/k and fabs(i/k), fabs(j/k), with scale * component / k in each row, reproduce the reciprocal
// copy and both pairs of multiplies (j extent first 95, i first 93). Scale after the quotient 186, original
// reciprocal in the rows 121. One distance sum 64, split bounds and matrix by index 40, separate default
// zero stores 27, vector3f_assign for the default 19. Both half sizes before the copy and i extent first 13,
// far after near 10, position pointer 9, both 6. Also 6 with the distance accumulated as in 0x168b40.
// NOT kept: order and length. At 1279 B the last x product loads [ebx+28h] then multiplies by xmm2.
// Retail copies xmm2 to xmm4 and multiplies by memory, saving the byte that moves the branch at +0x2e2.
// On the quotients, dot3f 10, matrix_transform_vector with one sum 12, with dot3f 30. A plane transform
// helper saving d before matrix_transform_vector and using dot3f 23 at 1278 B, with the right x product
// but y before z and the rows multiplied early. Saving d in the caller 48, using the destination d 114.
// With that helper, vector3f_assign on the scaled normal 156, separate i and j zero stores on the default
// plane 2 at 1278 B. Only +0x3e differs: movss loads up.i before mulss by forward.k, retail the reverse.
// On 2, cross3f_staged for right 14, up 8, both 24. A shared forward pointer 14, both axis pointers 18.
// Original zero chain 18, i written first in the chain 2, distance first 2, a plane member in the view 2,
// a source plane pointer 10, named depth range 10, inverse field directly 6 (the long x multiply returns),
// a shared normal pointer 8, scaling the saved distance before rotating 2.
// A view up pointer 6, camera pointer 168, rotation pointer 196, camera pointer and direct inverse 165,
// matrix pointer 325, camera and matrix pointers 324 (both matrix forms cost 0x2c790), camera helper 902.
// NOT kept: one-caller helper and order. The two-difference form is held as a patch.
// @retail 0x2fd90
void function_2fd90(s_2f800_view const *view, box2f const *clip, byte *out)
{
    s_2fd90_projection *projection = (s_2fd90_projection *)out;
    s_projection_scalars scalars;
    function_2fb70(view, clip, &scalars);
    vector3f right, up, backward;
    cross3f(&view->forward, &view->up, &right);
    cross3f(&right, &view->forward, &up);
    vector3f_negate_ab(&view->forward, &backward);
    normalize_projection_axis(&right);
    normalize_projection_axis(&up);
    normalize_projection_axis(&backward);
    projection->camera.forward = right;
    projection->camera.left = up;
    projection->camera.up = backward;
    projection->camera.position = view->position;
    projection->camera.scale = 1.0f;
    transform4x3f *inverse = &projection->inverse;
    function_141590(&projection->camera, inverse);
    memcpy(projection->bounds, &scalars.left, 16);
    projection->half_width = scalars.width * scalars.scale_x * 0.5f;
    projection->half_height = scalars.height * scalars.scale_y * 0.5f;
    plane3f plane;
    if (view->near_distance == 0.0f)
    {
        plane3f const *cutting_plane = (plane3f const *)view->unknown48;
        real i = cutting_plane->i;
        real j = cutting_plane->j;
        real k = cutting_plane->k;
        plane.i = inverse->up.i * k + inverse->left.i * j + inverse->forward.i * i;
        plane.j = inverse->up.j * k + inverse->left.j * j + inverse->forward.j * i;
        plane.k = inverse->up.k * k + inverse->left.k * j + inverse->forward.k * i;
        plane.d = cutting_plane->d * inverse->scale + inverse->position.z * plane.k;
        plane.d += inverse->position.y * plane.j;
        plane.d += inverse->position.x * plane.i;
    }
    else
    {
        plane.i = plane.j = 0.0f;
        plane.k = 1.0f;
        plane.d = 0.0f - view->near_distance;
    }
    real far_distance = view->far_distance;
    real reciprocal = 1.0f / plane.k;
    real near_value = 0.0f - reciprocal * plane.d;
    real scale = (real)(far_distance / ((far_distance - near_value) *
        (fabs(reciprocal * plane.j) + fabs(reciprocal * plane.i) + 1.0f)));
    plane.i = reciprocal * scale * plane.i;
    plane.j = reciprocal * scale * plane.j;
    plane.k = scale;
    plane.d = 0.0f - scale * near_value;
    if (plane.d > 0.0f && view->near_distance == 0.0f)
    {
        plane.i = 0.0f - plane.i;
        plane.j = 0.0f - plane.j;
        plane.k = 0.0f - plane.k;
        plane.d = 0.0f - plane.d;
    }
    memset(projection->matrix, 0, 64);
    projection->matrix[0] = scalars.scale_x;
    projection->matrix[5] = scalars.scale_y;
    projection->matrix[8] = 0.0f - scalars.offset_x;
    projection->matrix[9] = 0.0f - scalars.offset_y;
    projection->matrix[2] = 0.0f - plane.i;
    projection->matrix[6] = 0.0f - plane.j;
    projection->matrix[10] = 0.0f - plane.k;
    projection->matrix[11] = -1.0f;
    projection->matrix[14] = plane.d;
}

struct s_view_setup;
struct s_view_collection_1733e0;
struct s_predicted_resource_block;
struct s_planar_camera_source;
struct s_planar_camera
{
    bool disabled;
    byte unknown01[3];
    transform4x3f inverse;
    transform4x3f matrix;
    bool has_plane;
    byte unknown6d[3];
    real offset;
    plane3f plane;
    byte unknown84[4];
    real depth;
    bool valid;
    byte unknown8d[3];
    byte frustum[0x108];
    long count;
    point2f corners[4];
};
void function_441b0(s_planar_camera_source const *source, s_planar_camera *state, byte const *view);
void function_1726d0(s_view_setup *view, point3f const *position, vector3f const *forward, vector3f const *up);
void __stdcall function_173130(long camera_count, byte *cameras, long cluster_index, s_view_collection_1733e0 *collection);
bool function_16e5e0(s_predicted_resource_block const *block, short mode);
void function_146de0(void);
void function_146b80(void);
extern byte *g_510c44;
extern bool g_510c48;

// Matched in a full build with stand-in SDK headers (was 97), without the five volatile reads: the rectangle is
// copied as a struct and the cluster index is a named local behind a barrier reference.
// @retail 0x3f660
void function_3f660(transform4x3f const *matrix)
{
    bool restore = g_47989c != NULL;
    if (restore)
        function_146de0();
    byte *collection = g_510c44;
    g_510c48 = true;
    byte setup[0x54];
    function_1726d0((s_view_setup *)setup, &matrix->position,
        &matrix->forward, &matrix->up);
    s_2f970_view view;
    function_2f800((s_2f800_view *)&view, (s_2f800_source const *)setup, NULL, NULL);
    view.top = view.left = 0;
    view.right = 640;
    view.bottom = 480;
    *(s_short_bounds_3f660 *)&view.outer_top = *(s_short_bounds_3f660 const *)&view.top;
    view.outer_left = (short)(view.outer_left + 48.0f);
    view.outer_top = (short)(view.outer_top + 48.0f);
    view.outer_right = (short)(view.outer_right - 48.0f);
    view.outer_bottom = (short)(view.outer_bottom - 48.0f);
    view.crop = false;
    view.center_x = view.center_y = 0.0f;
    view.offset = false;
    view.offset_x = view.offset_y = 0.0f;
    box2f clip;
    function_2f970(&view, (real *)&clip);
    byte projection[0xc0];
    function_2fd90((s_2f800_view *)&view, &clip, projection);
    s_planar_camera camera;
    long cluster_index = *(short *)(setup + 0x10);
    long const &kept = cluster_index;
    function_441b0((s_planar_camera_source const *)&view, &camera, projection);
    function_173130(1, (byte *)&camera, kept, (s_view_collection_1733e0 *)collection);
    byte *structure = (byte *)g_4e0348;
    for (long i = 0; i < *(short *)(collection + 0xa6c); ++i)
    {
        short cluster = *(short *)(collection + 0xa6e + i * 0x1a);
        byte *entry = *(byte **)(structure + 0xa0) + cluster * 0xb0;
        function_16e5e0((s_predicted_resource_block *)(entry + 0x84), 0);
    }
    g_510c48 = false;
    if (restore)
        function_146b80();
}

struct s_28580_view
{
    bool initialized;
    byte field_01[3];
    transform4x3f previous;
    long ring;
    real angle;
    real phase;
    real previous_time;
    point2f points[4];
    point2f direction;
    point2f target_direction;
    real speed;
    real target_speed;
    real changed_time;
    real duration;
};

struct s_28580_definition
{
    byte field_00[0x2c];
    real speed_low, speed_high;
    real duration_low, duration_high;
    real blend;
    real turn;
};

static __forceinline dword random_next_28580(dword *seed)
{
    *seed = *seed * 1664525 + 1013904223;
    return *seed >> 16;
}

static __forceinline real random_real_28580(void)
{
    return (real)random_next_28580(&g_4e7408->seed) * (1.0f / 65535.0f);
}


static __forceinline real random_real_range_28580(real lower, real upper)
{
    real random = random_real_28580();
    return lower + (upper - lower) * random;
}

long g_4b9a00;
s_28580_view g_4b9a04[5];

// Matched (was 151): M3 lane 12 r224, finishing lane 4 r288's held form at 13 (its turn block read by lanes 16 r216, 3
// r339 and 8 r268, and GB r45's changed_time move). What its bytes need: the first normalize written out with its own
// result (`length` scaled in place or zeroed, then copied into `magnitude` for the test at the join, as retail's zero
// arm copies 0.0f into the result register; the second stays a call to 0x2b400); `target` taken after the x read (the x
// blend row then loads the target ahead of the frame push); the x blend product parenthesized (it ranks the speed
// lerp's blend above the target speed load); the perpendicular's y member written through a pointer to that member
// ahead of `side`, so the member is numbered at its later direct use: the allocator then sees it live with the sign and
// gives the sign xmm2, and the y product puts the member ahead of `side` while the x product puts `side` ahead of the x
// member; the two members scaled in place (retail copies `side` before the x product); changed_time stored after the
// new target speed.
// @retail 0x28580
void function_28580(long tag, real time, vector3f *out)
{
    s_28580_definition const *definition =
        (s_28580_definition const *)g_4e3b44[tag & 0xffff].data;
    long view_index = g_4b9a00;
    point2f *direction = &g_4b9a04[view_index].direction;
    real delta = time - g_4b9a04[view_index].previous_time;
    g_4b9a04[view_index].previous_time = time;
    if (definition->speed_high > 0.0f)
    {
        real x = direction->x;
        point2f *target = &g_4b9a04[view_index].target_direction;
        real y = direction->y;
        real keep = 1.0f - definition->blend;
        x *= keep;
        y *= keep;
        direction->x = x;
        direction->y = y;
        real blend = definition->blend;
        direction->x = (target->x * blend) + x;
        direction->y = target->y * blend + y;
        real length = (real)sqrt(direction->x * direction->x +
            direction->y * direction->y);
        if (!(fabs(length) < k_real_epsilon))
        {
            real inverse = 1.0f / length;
            direction->x *= inverse;
            direction->y *= inverse;
        }
        else length = 0.0f;
        real magnitude = length;
        if (magnitude == 0.0f)
        {
            direction->x = 1.0f;
            direction->y = 0.0f;
        }
        real speed_blend = definition->blend;
        g_4b9a04[view_index].speed = (1.0f - speed_blend) * g_4b9a04[view_index].speed + speed_blend * g_4b9a04[view_index].target_speed;
        if (time - g_4b9a04[view_index].changed_time >= g_4b9a04[view_index].duration)
        {
            real turn = (real)pow(random_real_28580(), 1.0f - definition->turn);
            g_4e7408->seed = g_4e7408->seed * 1664525 + 1013904223;
            real sign = (g_4e7408->seed & 0x80000000) > 0 ? -1.0f : 1.0f;
            point2f perpendicular;
            perpendicular.x = 0.0f - direction->y;
            real *perpendicular_y = &perpendicular.y;
            *perpendicular_y = direction->x;
            real side = sign * turn;
            perpendicular.x *= side;
            perpendicular.y *= side;
            real straight = 1.0f - turn;
            target->x = direction->x * straight + perpendicular.x;
            target->y = direction->y * straight + perpendicular.y;
            if (normalize2d(target) == 0.0f)
            {
                target->x = 1.0f;
                target->y = 0.0f;
            }
            g_4b9a04[view_index].target_speed = random_real_range_28580(definition->speed_low, definition->speed_high);
            g_4b9a04[view_index].changed_time = time;
            g_4b9a04[view_index].duration = random_real_range_28580(definition->duration_low, definition->duration_high);
        }
    }
    out->i = direction->x * g_4b9a04[view_index].speed * delta;
    out->j = direction->y * g_4b9a04[view_index].speed * delta;
    out->k = 0.0f;
}

#include <string.h>
extern transform4x3f *g_4687d0;

void function_141590(transform4x3f const *in, transform4x3f *out);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

struct s_27aa0_record
{
    long bitmap;
    real fraction;
    real weights[4];
    real coordinates[8];
};
#include "filter_kernel_storage.h"
#include "matrix_transform.h"
s_filter_kernel_storage g_filter_kernel_storage;
byte g_55e6c4;

PRIVATE __forceinline double filter_random_fraction(void)
{
    g_4e7408->seed = g_4e7408->seed * 1664525 + 1013904223;
    return (double)(g_4e7408->seed >> 16) * (1.0f / 65535.0f);
}

inline void point2f_set(point2f *point, real x, real y);

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

/* standard (frame alignment): retail's prologue realigns this frame itself
   (and esp, -8), which our build does for such a function only when its
   address escapes. It takes no arguments, so the marker changes no call. */
/* The weights and the two coordinate rows of each record are filled through
   a four-real setter: retail evaluates each row's values right to left, keeps
   the weight clamps inside each arm, and loads the point's coordinates as reals
   ahead of the stores. The floor results are converted through parenthesized
   casts; with `(real)floor(...)` the fraction clamp's second test pops the
   floor call's argument ahead of the 1.0f load, which retail does after it. */
PRIVATE __forceinline void vector4f_set(real *vector, real i, real j, real k, real l)
{
    vector[0] = i;
    vector[1] = j;
    vector[2] = k;
    vector[3] = l;
}

// @retail 0x27aa0 standard
void function_27aa0(void)
{
    if (g_4857b8 == NONE || !g_4857b8) return;
    real time = (real)g_4858a0;
    s_28580_view *state = g_4b9a04 + g_4b9a00;
    s_27aa0_record *records = (s_27aa0_record *)g_4b9c74 + 1;
    byte *definition = g_4e3b44[g_4857b8 & 0xffff].bytes;
    byte *bitmap = g_4e3b44[*(long *)(definition + 0x18) & 0xffff].bytes;
    g_4b9a00 = g_485600;
    if (g_485607) g_4b9a00 = 4;
    /* retail takes the cosine of the unrounded product */
    real blend = (cosf(g_485618.forward.k * 3.1415927f) + 1.0f) * 0.5f;
    g_4b9d8c = 19;
    g_4b9d90 = 0.5f;
    g_4b9d94 = *(real *)(definition + 0x20) * (1.0f - blend) + *(real *)(definition + 0x1c) * blend;
    g_4b9d98 = *(real *)(definition + 0x24) * (1.0f - blend) + blend;
    g_4b9d9c = (definition[0] & 1) != 0;
    transform4x3f identity = *g_4687d0;
    transform4x3f *previous = &state->previous;
    if (!state->initialized)
    {
        memset(state, 0, sizeof(*state));
        point2f_set(&state->points[0], random_real_28580(), random_real_28580());
        point2f_set(&state->points[1], random_real_28580(), random_real_28580());
        point2f_set(&state->points[2], random_real_28580(), random_real_28580());
        point2f_set(&state->points[3], random_real_28580(), random_real_28580());
        *previous = *(transform4x3f *)g_48568c;
        state->initialized = true;
    }
    vector3f motion;
    function_28580(g_4857b8, time, &motion);
    identity.position.x = *(real *)(definition + 0x44) + motion.i;
    identity.position.y = *(real *)(definition + 0x48) + motion.j;
    identity.position.z = *(real *)(definition + 0x4c) + motion.k;
    transform4x3f relative;
    function_141590(previous, &relative);
    function_142a60(&identity, &relative, &relative);
    function_142a60((transform4x3f *)g_48568c, &relative, &relative);
    *previous = *(transform4x3f *)g_48568c;
    real_bounds const *bounds = &g_frame_storage.field_1dc_bounds.value;
    if (!(bounds->hi > bounds->lo)) return;
    real step = (bounds->hi - bounds->lo) * 0.25f;
    real inverse_span = 1.0f / (0.0001f > bounds->hi - bounds->lo ? 0.0001f : bounds->hi - bounds->lo);
    real aspect = ((real)(short)g_48564c - (real)(short)g_485648) /
        ((real)(short)g_48564e - (real)(short)g_48564a);
    real largest_distance = 0.0001f > bounds->hi ? 0.0001f : bounds->hi;
    real radius = (real)(*(real *)(definition + 0x10) * 0.5f /
        (tan(g_485640 * 0.5f) * largest_distance * aspect));
    vector3f forward_axis = { 1.0f, 0.0f, 0.0f };
    vector3f heading;
    matrix_transform_vector(&relative, &forward_axis, &heading);
    real *angle = &state->angle;
    /* retail keeps the turned angle unrounded for the cosine and sine */
    double turned = *angle - -(atan2(heading.j, heading.i) * *(real *)(definition + 4));
    *angle = (real)turned;
    real cosine = (real)cos(turned);
    real sine = (real)sin(turned);
    real stepped_phase = state->phase - *(real *)(definition + 0xc) / (step < 0.0001f ? 0.0001f : step) * relative.position.z;
    state->phase = stepped_phase;
    real crossing = (real)(floor((double)stepped_phase));
    state->phase = (real)((double)state->phase - crossing);
    long *ring = &state->ring;
    *ring -= (long)crossing;
    while (*ring < 0) *ring += 4;
    while (*ring >= 4) *ring -= 4;
    if (crossing < 0.0f)
    {
        long wrapped = (*ring + 3) % 4;
        point2f_set(&state->points[wrapped], random_real_28580(), random_real_28580());
    }
    else if (crossing > 0.0f) point2f_set(&state->points[*ring], random_real_28580(), random_real_28580());
    if (state->phase < 0.0f || state->phase >= 1.0f) return;
    long i = 0;
    real offsets[4] = { 0.0f, 0.7135000228881836f, 0.34220001101493835f, 0.579800009727478f };
    for (; i < 4; ++i)
    {
        if (*(real *)(definition + 0x28) > 0.0f)
        {
            real rounded = *(long *)(bitmap + 0x44) * offsets[i] +
                state->previous_time / *(real *)(definition + 0x28);
            double value = rounded;
            records[i].bitmap = (long)floor(value) % *(long *)(bitmap + 0x44);
            records[i].fraction = PIN(rounded - (real)(floor(value)), 0.0f, 1.0f);
            if (records[i].bitmap < 0)
            {
                if (!g_55e6c4) g_55e6c4 = 1;
                records[i].bitmap = 0;
            }
        }
        else
        {
            records[i].bitmap = i % *(long *)(bitmap + 0x44);
            records[i].fraction = 0.0f;
        }
    }
    for (long j = 0; j < 4; ++j)
    {
        long index = (*ring + j) % 4;
        real distance = (j + state->phase) * step + bounds->lo;
        real fraction = (distance - bounds->lo) * inverse_span;
        real centered = fraction * 2.0f - 1.0f;
        real offset_from_center = centered >= 0.0f ? centered : 0.0f - centered;
        real cubed_offset = (real)pow((double)offset_from_center, 3.0);
        real weight = (real)pow((double)(1.0f - cubed_offset), 2.0);
        weight *= g_4b9d98;
        real size = *(real *)(definition + 0x10) / (bounds->hi < 0.0001f ? 0.0001f : bounds->hi) * distance;
        point3f pt;
        real_point3d_set(&pt, 0.0f, 0.0f, 0.0f - distance);
        real x = pt.x, y = pt.y, z = pt.z;
        if (relative.scale != 1.0f) { x *= relative.scale; y *= relative.scale; z *= relative.scale; }
        real dx = relative.up.i * z + relative.left.i * y + relative.forward.i * x + relative.position.x;
        real dy = relative.up.j * z + relative.left.j * y + relative.forward.j * x + relative.position.y;
        state->points[index].x -= (dy * sine * g_4b9d94 + dx * cosine) * *(real *)(definition + 8) * radius * 0.5f;
        state->points[index].y -= (dy * cosine * g_4b9d94 - dx * sine) * *(real *)(definition + 8) * radius * 0.5f;
        if (*(real *)(definition + 0x28) != 0.0f)
        {
            real t = ((s_27aa0_record *)g_4b9c74 + 1)[index].fraction;
            real bounded = PIN(fraction, 0.0f, 1.0f);
            real weight_third = PIN(t * t * weight, 0.0f, 1.0f);
            real weight_second = PIN((t * 2.0f) * (1.0f - t) * weight, 0.0f, 1.0f);
            real weight_first = PIN(((1.0f - t) * (1.0f - t)) * weight, 0.0f, 1.0f);
            vector4f_set(((s_27aa0_record *)g_4b9c74 + 1)[index].weights, weight_first, weight_second, weight_third,
                bounded);
        }
        else
        {
            real bounded = PIN(fraction, 0.0f, 1.0f);
            real clamped = PIN(weight, 0.0f, 1.0f);
            vector4f_set(((s_27aa0_record *)g_4b9c74 + 1)[index].weights, 0.0f, clamped, 0.0f, bounded);
        }
        vector4f_set(&((s_27aa0_record *)g_4b9c74 + 1)[index].coordinates[0], size * cosine * 0.5f,
            size * sine * aspect * 0.5f, 0.0f, state->points[index].x);
        vector4f_set(&((s_27aa0_record *)g_4b9c74 + 1)[index].coordinates[4], size * sine * -0.5f,
            size * cosine * aspect * 0.5f, 0.0f, state->points[index].y);
    }
}

#include <xmmintrin.h>
#include "geometry_cache.h"
extern real g_509418, g_4670fc;

struct s_38450_vertex
{
    point3f position;
    real size;
    dword color;
};
struct s_38450_particle
{
    vector3f velocity;
    real jitter_x, jitter_y, jitter_z;
    real lifetime, age;
};
struct s_38450_records
{
    long count;
    s_38450_vertex *vertices;
    long field_08;
    s_38450_particle *particles;
};

PRIVATE __forceinline real particle_inverse_sqrt(real magnitude)
{
    real result;
    __asm
    {
        rsqrtss xmm0, magnitude
        movss result, xmm0
    }
    return result;
}

// score 822 (was 832): the duration read from the definition at each use and the volume scan written as a search
// loop (`while (k < nearby_count && !function_38390(...)) ++k; inside = k < nearby_count;`), m3 lane 3 r356, at
// retail's 3483 B. Left: the 0x38390 call still expands, so the state stays on the stack where retail passes it in
// EBX. Earlier at 832: the 0xd0 frame agrees. Retail uses XMM2 for zero and receives the state
// in EBX, while the build uses XMM3 and loads the state into EBP. Named fade progress 832; fade
// from separate progress branches 833; geometry-success scope 850; promoted player divisor 857;
// radius through the extent view 832; horizontal radius local 860 at retail length; partition-relative
// index 832; volume count initialized after the lock 860. The state parameter remains on the stack.
// Active fade initialized to zero 832, fade before the snapshots 832, explicit fade results 845
// (zero in XMM2, still a stack-passed state), named extent and camera 832, typed emitter 832,
// shared volume distance with a local camera sample 962, shared exclusion distance 891,
// absolute partition end 863. The opening extent and camera homes still differ.
// Extent copy through memcpy 832, scalar camera snapshot 846, camera-first copy 833,
// named live extent axes 858, explicit player divisor 857, explicit extent maximum 832,
// shared scaled velocity update 831, staged velocity increment 885, array element
// references 832. The scaled update gains one at the same extent; the stacked state remains.
// M3 lane 5 r247 (fast screen; aligned rows against retail in brackets, main 745): retail references no double constant
// here (one double global load) where ours has 41; its random fraction runs in x87 with float constants and doubles
// by `fadd st0, st0` after the 1/65535 multiply. The file's random fraction returning real with float call sites
// 854 (816; ours folds the doubling into the constant); the header's existing random real for every draw 853 (814);
// the float helper dividing by 65535 854 (816, still folded); `2.0f * r` 854 (816); only the three jitter draws through
// the header's random real 832 (736). Registers: retail keeps the state in EBX (register argument, `ret 4`), the
// vertex ESI, the seed pointer EDI and the particle EBP; the link-time colouring here ranks the seed pointer 1272,
// the particle 682, the vertex 492 and the state 185 (left with EBP, so it is passed on the stack), while a
// compile-only first pass of this file already gives the state EBX.
// M3 lane 13 r162 (h2m fast with 0x27aa0 and 0x22bbca; control 832, masked-aligned 462). The convention lever: the
// vertex pointer declared in each arm of the age test (no shared web) drops it below the state, which then takes EBX
// and the function returns `ret 4` as retail does: 858 (3504 B, masked 424; the extent and camera cells sit 8 and 4
// bytes higher than retail's; a declaration moved into the branches, held as a lead). Retail's jitter draws are float
// x87 math with the doubling as `fadd st0, st0` after the 1/65535 multiply: the file's existing
// random_real_range_28580(-1.0f, 1.0f) gives exactly that block, 839 for the three jitter draws, 842 for all nine
// plus-or-minus-one draws (3503 B, masked 431); the jitter field read into `varied` before the draw is added (retail
// loads it ahead of the seed step) with the helper 869 (block exact, 3507 B); those with the per-arm vertex 908 (3532 B,
// masked 381). The maximum speed read from the state at both uses 832 (same code). Body unchanged.
// M3 lane 11 r175 (h2m fast with 0x36b50, 0x38390, 0x27aa0, 0x22bbca): retail's draws are x87 float with the random value
// complete first (scale by 1/65535, then `fadd st0, st0` or `fld high; fsub low; fmulp; fadd low` on float memory
// operands, low read twice); ours folds the scale into the following product. The draws in float (the fraction helper
// returning real, 2.0f, no double casts) 854 (3506 B; the doubling still folds), the helper returning the header's
// random real 854 (same code); the double helper returning the header's random real 852 (3504 B); the float draws with
// the vertex pointer declared in each arm 849 (3498 B, 0x36b50 258 -> 286), plus the clamp into a long divisor 832
// (3514 B, 0x36b50 286). Re-measured: the long divisor alone 857. Body unchanged.
// M3 lane 7 r237 (h2m fast with 0x36b50, 0x38390, 0x27aa0 and 0x22bbca; control 832): the particle loop as a plain
// `j < start + count` loop 863; the tick delta read once ahead of the loop 852 (3507 B); the drift read once ahead of
// the loop 881 (3523 B); the limit as `g_4670fc * count` 832 (same code); the admission test as `!inside && active <=
// limit` 844 at retail's 3483 B (state still on the stack), with the vertex pointer declared in each arm of the age
// test as well 851 (3492 B: the state takes EBX and the function returns `ret 4` as retail, but 0x36b50 258 -> 286).
// M3 lane GB r36 lead, HELD (a build-flag change, kept only on a byte match): with /Ob1 on this file 0x38390 stays
// out of line as retail calls it, the state takes EBX and the function returns `ret 4` (/Ob1 alone 985, 3321 B, all
// four loop registers as retail's). On that base the lane's form reaches 742 (3431/3483 B, al=595, mk=163; every matched
// function in this file and the layout flippers 0x185be0/0x1c4590/0x24cf66 MATCH; 0x36b50 258 -> 286 from the `ret 4`):
// the existing random_real_range_28580 at all 15 draws (no double constants), the body inside
// `if (function_12de70(...)) { ... } return true;` as 0x391f0 writes it, a plain player divisor and `j < start + count`
// loop, the volume scan reading g_4e0348 directly, each jitter field loaded before its draw, the lifetime scale per
// branch through a two-use local, the existing vector3f_add_scaled and vector3f_rotate_into_axes for the first
// transform, and retail's `if (!wrapped)` branch order. Writing the scale with vector3f_scale (normalize3d.h) gives 741
// but flips 0x1c4590 and 0x24cf66. Left: the fade product folds 25.0f * 256.0f, the two lifetime arms tail-merge, and
// transform 2's operand order.
// M3 lane 1 r183 (fast screens with 0x36b50, 0x38390, 0x27aa0, 0x22bbca and 0x25a10; body unchanged), combinations of forms
// measured alone above: the three jitter draws through random_real_range_28580(-1.0f, 1.0f) with the admission test as
// `!inside && active <= limit` 844 at retail's 3483 B (aligned rows 565 -> 562); all nine plus-or-minus-one draws through
// it 842 (3503 B), with the admission order 844 (3486 B); that with the vertex pointer declared in each arm 866 (3504 B:
// the state in EBX and `ret 4` as retail, but the frame 0xd4 against 0xd0 and 0x36b50 258 -> 286); the spawn arm then
// reading the vertex element at each use 888. Every register after the entry follows from the state's register.
// M3 lane 1 r186 (h2m fast with 0x36b50, 0x38390, 0x27aa0 and 0x22bbca; control 832, 305 of 856 rows equal once aligned
// with stack offsets masked; body unchanged): every draw through the file's random helpers (the nine plus-or-minus-one
// draws, the two state ranges and the 0.1 to 0.8 lifetime through random_real_range_28580, the three velocity draws as
// random_real_28580() times the state's scale, no double constant left) 874 at 3512 B (aligned 335, the most so far);
// with the admission test as `!inside && active <= limit` 843 (3494 B, aligned 246); with the plain `j < start + count`
// loop as well 855; with the vertex pointer declared in each arm instead 900 (3528 B: the state in EBX, 0x36b50 258 ->
// 286); the admission order alone re-measured 844 at retail's 3483 B (aligned 211); the structure global read at both
// uses with no local 832 (same code); the body under `if (function_12de70(...))` with one `return true` 850 (3504 B).
// Retail's latch keeps both element offsets and the down counter in memory, pushes only ESI, EDI and EBP, and never
// writes EBX: the state arrives there and stays for the whole function.
// M3 lane 12 r208 (one-file link-time builds searching for the smallest inlining threshold that expands the 0x38390
// call here, without the ballast, which pins the link's threshold; then fast screens with 0x38390, 0x36b50, 0x391f0,
// 0x27aa0 and 0x22bbca). The call's cost is 56 in a small link (the palette call of 0x15b10 reads 72 there and 92 in
// the full image, so this one sits under the build's 81 and is expanded) and no call-site or callee form moves it: all
// fifteen draws through the file's float helpers 56, those helpers plain `inline` 56 (no inline budget runs out); the
// body under `if (function_12de70(...))` 56; the volume loop with the test nested under `if (!inside)` and no break,
// with `!inside` in the loop condition (either side), as `inside = inside || ...`, as an assignment with a separate
// break test, or with a leading `if (inside) break` 56 each; a second caller of 0x38390 56; 0x38390 in another source
// file of the same options 56; 0x38390 written with the existing point-difference, squared-length and plane-distance
// helpers 57 (56 with the plane helper alone). LEAD, HELD as a patch (a body moved for its file's inline level, kept
// only with a byte match of this function): 0x38390 moved alone into src/unknown_01cf50.cpp, the /Ob1 file that
// already holds its address neighbours 0x37a60 and 0x36880. It still matches there, stays a call here as in retail
// (retail's `call 0x38390` at 0x38ec8 with the vertex in ESI and the volume in ECX, in a loop two deep, is the
// evidence for that inline level), the state arrives in EBX and this function returns `ret 4`: 985 at 3321 B (aligned
// 408), 0x391f0 still MATCH, 0x36b50 258 -> 286. On that base: the float helpers at all fifteen draws 980 (3341 B,
// aligned 365); plus the body under the geometry test 956 (3353 B, aligned 362); plus the player divisor as the
// matched 0x391f0 writes it 916 (3369 B, aligned 352; the held patch); plus the plain `j < start + count` loop 923
// (aligned 367); plus the volume scan reading g_4e0348 directly 927 (3402 B, aligned 383). Body unchanged.
// M3 lane GA r47 (22 fast trials across 3 batches with 0x38390, 0x391f0, 0x25a10, 0x12de70 and 0x22bbca MATCH; control
// 832 at 3491/3483 B; body unchanged). In-place without /Ob1 (8 trials): (dword) alpha pack 832; (byte) alpha pack 845;
// distance / (0.2f * 0.2f) * fade * 256.0f 851 (3507 B); vector3f_add_scaled + vector3f_rotate_into_axes on transform 1
// 937; !wrapped + (dword) color 857; vector3f_rotate_into_axes on transform 2 849; guarded direct volume scan 926; full
// clean body without /Ob1 980. Under /Ob1 (14 trials, NOT kept: flag without byte match): writing the alpha product as
// `(distance / (0.2f * 0.2f)) * fade * 256.0f` stops MSVC from folding 25.0f * 256.0f and matches retail's x87 alpha
// block (0x38d4a..0x38d81: fld, fmul 24.999998f, fmul fade, fmul 256.0f, call __ftol2) instruction-for-instruction;
// separate `rotated_pos` output in transform 1 restores the 0xd0 frame (in-place grew it to 0xe8: 806..851); adding a
// local `volume_count > 0` guard fixes the late `push edi`, `camera` at [esp+0x3c..0x44], `fade` at [esp+0x1c] and
// `[esp+0x10]=0` (830 at 3433 B, aligned 354; with transform 2 through `vector3f_rotate_into_axes` 829, aligned 337;
// through `transform4x3f const *` 838 at 3420 B, aligned 328, masked 194).
// M3 lane 11 r190 (h2m fast with 0x36b50, 0x38390, 0x391f0, 0x27aa0 and 0x22bbca; control 832, 0x36b50 242 here):
// the volume scan through a `volume` pointer to the element (four uses) 832 (same code); the exclusion scan as
// `for (k = 0; !inside && k < nearby_count; ++k) inside = function_38390(...)` 848 (3470 B); the exclusion distance
// from the camera copy 841, with the volume scan from it as well 866; the player clamp through PIN 832 (same code).
// Still the expanded 0x38390 call (retail calls it, the state then arrives in EBX); body unchanged.
// M3 lane 11 r192 (fast screen with 0x36b50, 0x38390, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745, masked 367):
// the velocity's squared length through the existing length_sq3f and the position step through the existing
// vector3f_add_scaled, in place of their bodies written out, 832 (same code; kept); the inverse lifetime applied with
// `*=` 832 and the player clamp as an if/else chain 832 (same code each). Still the expanded 0x38390 call.
// M3 lane 1 r192 (h2m fast with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, 305 of 856 rows equal once
// aligned with stack offsets masked): one more test around the volume loop keeps 0x38390 a call as retail does:
// `if (!inside && nearby_count > 0)` (match-only, it repeats the loop's own test) 985 at 3321 B (aligned 455, the same
// code as the inline-level leads above); on the initialised index (`long k = 0; if (!inside && k < nearby_count)`) 990
// (the index store still follows the entry test). The scan as a search loop (`while (k < nearby_count &&
// !function_38390(...)) ++k; inside = k < nearby_count;`) 827 at retail's 3483 B but aligned 211 (a length coincidence,
// the call still expands); with `k` declared ahead and `if (k < nearby_count) inside = true;` 883; a for loop with a bare
// break and `inside = k < nearby_count;` 849; the search with `!inside && active <= limit` 839; the search with the three
// jitter draws through random_real_range_28580(-1.0f, 1.0f) 829 (aligned 215), with all nine plus-or-minus-one draws 858,
// with every draw through the file's helpers 891. Body unchanged.
// M3 lane 7 r257 (h2m fast with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745): the volume
// loop in the else arm of `if (exclusion > 0.0f && exclusion * exclusion > distance) inside = true;` (retail's hit jumps
// straight to the flag store) 845; the flag set in a nested `if` instead of assigned from the comparison 845; the file's
// random fraction helper plain `inline` 832 (same code: its fifteen sites spend no inline budget); 0x38390's definition
// placed below this function 832 (same code); the exclusion distance through the existing vector3d_from_points3d and
// length_sq3f 833. The 0x38390 call still expands in every form. Body unchanged.
// M3 lane 7 r259 (fast screen with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745). Ranking:
// the hoisted seed pointer 1272, the particle 682, the vertex 492, the state 185 (EBP, so it stays on the stack); the
// zero constant (12) loses XMM2 to the duration (16) because retail loads the definition pointer in the entry block.
// Forms: the volume test as `z*z + y*y + x*x < combined * combined` 853 (aligned 686: the volume block then loads and
// orders as retail's); the scan as an inline search helper returning true on a hit 846 (3483 B); the exclusion test
// and the scan in one inline helper with early returns 1186 (the helper stays out of line); `!inside` in the scan's
// loop condition with no outer test 839; the duration read ahead of the remaining test 832 (same code). The 0x38390
// call still expands in every form. Body unchanged.
// M3 lane GB r57 (65 fast trials across 7 batches with 0x38390 and 0x391f0 MATCH; control 832 at 3491/3483 B; body
// unchanged): on the plain file without /Ob1, combining `if (volume_count > 0)` (which keeps `call 0x38390` out of
// line with `state` in EBX and `ret 4`), `z*z+y*y+x*x < combined*combined` (exact 4x-unrolled volume loop),
// `random_real_range_28580` draws, `(distance / (0.2f*0.2f)) * fade * 256.0f` alpha, `dz*dz+dy*dy+dx*dx < exclusion*exclusion`,
// a `real_bounds const *` helper for the spawn lifetime/size draws (eliminates all 20 x87 `fld`/`fxch`/`fstp` diffs),
// inline `*(real *)(state + 0x18)` max-speed reads, `point3f local` via a point-transform helper for transform 1, and
// inline `m1` on `local` for transform 2 reaches aligned 315 and masked 68 (850/856 insns, 3451/3483 B, raw 839; exact
// 0xd0 frame with `extent` at [esp+0x24] and `limit` at [esp+0x34], exact wrap, alpha, transform-2 rows, exclusion,
// `call 0x38390` loop, and spawn arm; held as a patch; match-only because of the repeated volume guard and one-caller
// helpers; dropping the volume guard inlines 0x38390 at 950/3644 B). Also tried on that base: calling the existing
// `transform4x3f_apply_point` (0x142570) 1200 (3085 B, stays a call because its file is /Ob1); single point helper for
// both transforms 838 (masked 82); transform 1 with forward-left-up, named terms, 2-step accumulators, and
// `vector3f_rotate_into_axes` 839-877 (masked 70-108); inline/helper/local-xyz/real-s transform 2 838-839 (masked 68-76);
// lifetime split via 3-way `/`, single-if `/`, per-use `1.0f/`, `vector3f` scale helper, `vz - grav` in arms, velocity
// updates in arms, arm-1 `/` vs arm-2 `1.0f/`, `accel` struct, and inline `g_509418` 825-854 (masked 68-95: MSVC still
// tail-merges `vx*inv` and `vz*inv` after the join in every form); typed definition struct 839 (masked 77); /Ob1 without
// the volume guard 799 (3452 B, aligned 331, masked 84) and with it 839 (masked 68, identical to no-/Ob1). Left in the
// held patch: entry definition preload, non-tail-merged lifetime scaling, transform 1 row 2/3 scheduling, and 5 extra
// `movaps` in transform 2's scale guard.
// M3 lane GB r59 (23 untried fast trials across 2 batches with 0x38390, 0x391f0, 0x27aa0 and 0x22bbca MATCH; control
// 832 at 3491/3483 B, mk=68 held lead re-measured 839 at 3451/3483 B, autojunk-free al=134, mk=68; body unchanged):
// on the mk=68 lead: `vy = inv * vy` after `vz -= gravity` drops al 134 -> 126 (852, 3437 B, mk=71: snaps all 6
// pre-lifetime SSE regs `xmm2..xmm7` and puts `vy * inv` after gravity, while MSVC still tail-merges `vx*inv`/`vz*inv`);
// scalar `sx, sy, sz` copy in transform 2 838 (3452 B, al=220, mk=78: eliminates 3 of 5 `movaps` but recolors T2);
// `real s = m1->scale` 839 (al=138, mk=72); T2 helper 838 (al=224); staged/2-step/forward-first T1 rows 838/840/839
// (al=224/228/134); inline scalar T1 852 (3419 B, al=229; + /Ob1 no-guard 832 at 3420 B, al=252); entry fade helper
// 839 (al=138; on T01 837), `fade_ptr` 838, early `duration` 836 (none preloads `definition` ahead of `push esi`);
// local `mass` 839 (al=152), single-if `inv` 848 (al=147), arm1 `/` + post-grav `vy` 834, `vector3f_add_scaled`
// velocity update 834, swapped spawn velocity mul 839 (al=134, same code). Replacing `if (volume_count > 0)` with
// `if (g_4e0348)` also keeps `call 0x38390` out of line without `/Ob1` at 798 (3453 B, al=239, mk=90; not kept:
// retail does not null-check `g_4e0348`). Clean main combo (alpha + exclusion + volume compare + inline max-speed,
// no `/Ob1` or guard) 867 (3491 B, 0x38390 still inlined). Body unchanged.
// M3 lane 11 r204 (fast screen with 0x38390, 0x391f0 and 0x36b50; control 832). One-file link-time builds searching
// for the smallest inlining threshold that expands the 0x38390 call (as lane 12 r208): 56 on this body; the forms that
// keep it a call in the full image read 57 (`if (volume_count > 0)` around the volume loop) and 58 (`!inside &&
// nearby_count > 0`, or a count test around the particle loop), so the image's limit sits between 56 and 57. At 56 (no
// change): the body under the geometry test, the velocity clamp's two tests nested, the exclusion flag set in a nested
// if, the admission tests swapped, the structure read without a local, the volume list read from the global inside the
// scan, an extra test at the top; the exclusion hit with the scan in an else arm 55, a capacity break in the volume
// loop 55. Retail has a zero-trip `test ebp, ebp; jle` ahead of the unrolled volume loop that this build lacks; the
// volume-count test reproduces it. Forms: the volume list read from the global inside the scan (no locals; retail
// re-reads the list pointer in each loop version) 863 (3507 B); the volume-count test alone 951 (3337 B: the call out
// of line, the state in EBX, `ret 4`); that with the scan in the else arm of the exclusion hit 851 (3491 B, the call
// expands again); with the plain `j < start + count` loop 974 (3322 B); the vertex position named once for the
// exclusion test and the scan 832 (same code), with the volume-count test 951. Body unchanged.
// M3 lane 4 r302 (fast screen with 0x36b50, 0x38390, 0x391f0, 0x27aa0, 0x22bbca and 0x25a10; control 832, aligned 745):
// the volume loop on a down counter (`for (i = 0, left = volume_count; left > 0; ++i, --left)`, as the particle loop)
// 858 at retail's 3483 B (aligned 872; no zero-trip test, the 0x38390 call still expands); 0x38390 written with the
// existing point-difference, squared-length and plane-distance helpers 832 here (still expanded; 0x38390 itself 11);
// with the point-difference and plane-distance helpers only 832 (0x38390 2); the admission written inverted (`if (active
// > limit || inside) age = -1; else ++active;`) 832 and as `active = active + 1` 832 (same code each: retail's
// `mov eax, edx; inc eax` reuses the compare's load because its flag load goes to AL while the count sits in EDX, an
// allocator pick that follows the state's register). Body unchanged.
// M3 lane 12 r227 (fast screen with 0x38390, 0x36b50, 0x391f0, 0x27aa0 and 0x22bbca; control 832, aligned 745 of 856;
// 0x36b50 stays 242, the others MATCH). Retail reads the structure global three times around the volume scan: once for
// the count (EBP, with the zero-trip `test ebp, ebp; jle` to the end of both loop versions), and again with the list
// pointer in the entry of the unrolled version and of the remainder version. The count read once and the list read
// from the global for each element (`volume = list + i`) 863 (3507 B, aligned 740: both versions then load the list
// pointer and walk two pointers with the index in memory as retail, but the global is not read again and there is no
// zero-trip test); the count read in the loop condition too 863 and the count through a structure local 863 (same
// code); the element fields read through the list expression at each use, no element pointer, 1004 (3603 B). On the
// 863 form: the admission test as `!inside && active <= limit` 836 (3490 B, aligned 751); the three jitter draws
// through random_real_range_28580(-1.0f, 1.0f) 884 (3523 B, aligned 687); the volume test as `z*z + y*y + x*x <
// combined * combined` 878 (aligned 676), that with the jitter draws 899 (3523 B, aligned 623) or with the admission
// order 851 (3490 B, aligned 687). The 0x38390 call expands in every form and the state stays on the stack. Body
// unchanged.
// Inactive-first or continuing after optional spawn scored 837, live-first continuation 832, early quota
// rejection 837. Remaining quota scored 838, or 848 with either inactive-first form. Dispatching a cached
// live or spawn decision scored 843/846, immediate live rejection 832. Scanning nearby volumes by pointer,
// stopping at the first hit, or publishing the end before the particle loop scored 868/873/874. Appending by
// end pointer scored 853 with a break, 848 with a first-hit search, and 864 with a derived count at 3483
// bytes. All forms still inline the volume test, zero XMM3 and return with ret 8.
// A positive source-volume range with a one-past end scored 1470, with an inclusive last element 1014,
// or with the base as the empty end 1244. Candidate indices scored 869 and a null-terminated list 873.
// An empty player partition returned before the gather at 978. Rejecting over-quota particles before
// containment scored 1003, gathering on the first live query 966. The positive ranges and the empty-
// partition return produce the volume call and ret 4, but shorten the body and raise the caller's score.
// M3 lane GC r1 (46 fast trials across 4 batches with 0x38390, 0x391f0 and 0x28580 MATCH; control 832 at 3491/3483 B,
// al=565, mk=235; body unchanged). Solved the entry definition preload (`0x38464`): dropping the one-use `duration`
// local and reading `*(real *)(definition + 0xac)` directly snaps `xorps xmm2, xmm2`, `comiss xmm0, xmm2`, `mov eax,
// [esp+0xd4]` before `push esi`, and `movss xmm3, [eax+0xac]` to retail (`827` at `+0x17` on clean HEAD, -5 under the
// keep bar; same with ternary fade `827`, with `point_offset_along_vector` `827`, with `fade` declared between `extent`
// and `camera` `827`). Direct `g_4e0348` volume scan under `if (volume_count > 0)` alone `946` (`ret 4`). On the
// match-pursuit lead (held as a patch, match-only because of the repeated volume guard and one-caller helpers):
// combining the direct duration read, `fade` declared between `extent` and `camera`, direct `g_4e0348` volume scan,
// jitter preloads, `if (particle->lifetime > 0.0001f)` arms with `vz -= gravity` inside, `point_offset_along_vector`,
// forward-first row-2/3 Transform 1 helper, `real s = m1->scale` Transform 2, `if (exclusion > 0.0f && ... < ...)
// inside = true`, `r * (hi - lo) + lo` bounds helper, `random_real_range_28580(0.0f, ...)` spawn velocities, and
// `if (function_12de70(...)) { ... } return true;` reaches `first=+0xbe` (first 42 insns / 190 B byte-exact), `855/856`
// insns (`3463/3483 B`), `score=795`, `al=104`, **`mk=39`** (with `vector3f accel` in lifetime arms **`al=88`**, `mk=45`,
// `795`; with scalar `px, py, pz` Transform 2 **`score=699`**, `856/856` insns, `mk=44`; without `two_ret` `807`,
// `mk=43`; direct `*(long *)((byte *)g_4e0348 + 0x8c)` `795`, `mk=39`; ternary lifetime `849`, `mk=101`; `/Ob1` no-guard
// diag `768`, `856/856` insns, `mk=59`). Remaining in the held patch: lifetime tail-merge (`delta` in `xmm5` vs `xmm3`),
// 6 Transform 1 scheduling insns, and 5 Transform 2 scale-guard `movaps`.
// M3 lane 11 r209 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 832, aligned 745, masked
// 367). The allocator still ranks the seed pointer 1272, the particle 682, the vertex 492 and the state 185, so the
// state takes EBP and is passed on the stack; retail's order is vertex (ESI), seed pointer (EDI), state (EBX), particle
// (EBP). Forms: the duration read from the definition at each use 827 (aligned 732: the entry preload as retail; five
// lower, under the keep bar of eight); on it, the particle pointer declared in each arm of the age test 827 (the state
// stays on the stack); the spawn ranges without the double conversion 849 (3506 B); the velocity scaled with `*=` 827
// and the frame delta read from its global at each use 827 (same code each); the wrap test as `if (!wrapped)` with the
// alpha arm first 852 (3507 B, aligned 707, masked 327: retail's block order, but the alpha product still folds its two
// constants). Body unchanged.
// M3 lane 4 r309 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 832, aligned 745): the
// duration read from the definition at each use 827 (aligned 732); on it, the position update through the existing
// point_offset_along_vector (the vertex position is a point, so no casts) 827, the particle pointer declared ahead of
// the vertex pointer 841, the three jitter clamps through PIN 827 (same code); the point helper alone 832 (same code).
// Body unchanged.
// M3 lane GD r10 (31 compiled fast trials across 3 batches with 0x38390/0x391f0/0x28580 MATCH and 0x36b50 listed;
// control 832 at 3491/3483 B, +0x8; body unchanged): on the `if (volume_count > 0)` + direct-duration + `fade`-first
// match-pursuit lead (`+0xbe`, 0xd0 frame), capturing `real life = random_real_range_28580(0.1f, 0.8f); particle->lifetime
// = life;` before `1.0f / life` matches Arm 2's `fst [esp+0xc]; divss xmm, [esp+0xc]; fstp [ebp+0x18]` verbatim; per-arm
// `vector3f_scale` + `accel.k -= gravity` + `vector3f_add_scaled` snaps all eight lifetime SSE registers (`xmm0..xmm7`)
// and Arm 1's `divss xmm0, [ebp+0x18]` (`807`, `al=98, mk=60`), while MSVC still tail-merges `vx*inv` and `vz*inv` even
// with per-arm `/` by `particle->lifetime` vs `life` (`807`, `al=114..130`), scalar `vx/vy/vz` per-arm velocity updates
// (`825`), or separate `inv` in both arms (`689`, `3483/3483 B`, `al=213`). Direct `g_48568c[13]` eliminates all five
// extra `movaps` in Transform 2's scale guard (`798`, `3419 B`, `al=160`; `transforms` pointer `869`, inline T1 `820`,
// `vector3f_rotate_into_axes` / `matrix_transform_vector` T1 `818` each, T2 `vector3f_scale`/`vector3f_rotate_into_axes`
// `816`/`809`, `px/py/pz` copy `811..842`), though raw `g_48568c[14..25]` folds Transform 2 row loads where `m1->` matches
// them; capturing `real r = random_real_28580()` in the bounds helper and spawn velocities matches the entire spawn block
// verbatim (clean main + direct duration + float spawn velocities `827`, -5 under the keep bar, `0x38390` still inlined).
// M3 lane 3 r356 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 832, aligned 745): the
// duration read at each use 827 and the search loop alone 827 (3483 B) re-measured; together 822 (3483 B, aligned
// 741; plain check 822, kept); the lifetime test written `<= 0.0001f` 846, with the duration form 841. On the kept
// form: the three jitter draws through random_real_range_28580(-1.0f, 1.0f) 824 (aligned 726); all nine plus-or-minus-
// one draws through it 853 (3495 B); every draw through the float helpers 886 (3519 B); the 0.1 to 0.8 lifetime
// through random_real_range_28580 824; that with the jitter draws 856 (3499 B); the three spawn velocities as
// random_real_28580() times the scale 822 (same score).
// M3 lane 16 r237 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 822, aligned 741): the
// volume count read from the structure in the loop condition 822 (same code); the scan as `for (k ...) if (call) {
// inside = true; break; }` under `if (!inside)` 827 (3491 B); the wrap test as `if (!wrapped) { alpha } else {
// transform }`, retail's block order, 839 (3499 B, aligned 715), with the alpha product as `distance / (0.2f * 0.2f)
// * fade * 256.0f` 839 (same code); the structure pointer read ahead of the radius (retail reads the global there)
// 822, with the count as well 822. The 0x38390 call expands in every form (`ret 8`). Body unchanged.
// M3 lane GD r13 (32 fast trials across 4 batches with 0x38390, 0x391f0 and 0x28580 MATCH; control 822 at 3483/3483 B,
// +0x17; body unchanged): on clean HEAD (822): combined point_offset_along_vector + `<` volume/exclusion + `/(0.2f*0.2f)`
// alpha 869 (3499 B), split lifetime arms 854 (3499 B), direct g_509418 + point_offset_along_vector 822 (same code). On the
// `if (volume_count > 0)` lead (`b3_t06`: `al=75, mk=43`; `b4_t01`: `al=74, mk=53`; `3435..3451/3483 B`, `+0xbe`,
// `0x38390` out-of-line, `3/3` calls): `1.0f / (particle->lifetime = random_real_range_28580(0.1f, 0.8f))` drops `al`
// `90 -> 84` (`mk 58 -> 52`); direct `g_509418` + `vector3f_scale(&particle->velocity, scale, &particle->velocity)` +
// `r * *(real *)(state + 0x30..0x38)` eliminates all 11 spawn diffs and reaches **0 masked diffs across the entire
// second half (`R[498..855]`, 358 insns)** (`al=75, mk=43`, `825`); `vector3f_scale(&accel, g_509418, &accel)` +
// `vector3f_add` snaps `length_sq3f`, velocity clamp `.j`, and position step `.j` verbatim (`al=74`, `809`); raw `g_48568c`
// Transform 1 sinks `pz` past the extent guard (`798`, `al=185, mk=97`); Arm 1/2 `vz * inv`, `vz` before `vy`, `/=`,
// post-gravity `vector3f_scale`, outside `inv`, and ternary `inv` all still tail-merge `vx*inv`/`vz*inv` (`791..841`,
// `mk=54..101`); dropping the volume guard still inlines `0x38390` (`942`, `3596 B`). Body unchanged.
// M3 lane 2 r201 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x36b50; control 822): the particle loop as `for (j = start;
// j < start + count; ++j)` (retail's `lea; cmp; jge` entry) with the scan as a for loop that breaks on a hit under
// `if (!inside)` 831 (3491 B); the volume element read through the structure global per element, with that loop, 866
// (3499 B); the structure global read ahead of the radius with the for-break scan 827 (3491 B), with the loop as well
// 830, alone 822 (same code); the element per global read, the loop and the for-break scan 863 (3507 B). The 0x38390
// call expands in every form. Body unchanged.
// M3 lane GA r80 (13 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x142570 MATCH;
// control 822 at 3483/3483 B, +0x17; body unchanged): cross-TU transform4x3f_apply_point stays out of line (1171 at
// 3141 B, + !wrapped + for/break 1152); main + long divisor + for(j=start; j<start+count; ++j) 831 (3483 B). Full clean
// retail bundle without if(volume_count>0) (long divisor, direct g_4e0348, for-j, random_real_28580/range, split
// lifetime, vector3f_scale/add, point_offset_along_vector, if(!wrapped), for/break scan): 1ret 969 (3605 B), 2ret 949
// (3591 B), direct g_48568c[13..25] 941 (al=367, mk=141), vector3f_rotate_into_axes 1057 (3687 B, fr=0xe8), bool
// geometry_ready 979, else-scan exclusion 941 -- all still inline 0x38390 (c=2, ret 8) despite exceeding retail size,
// confirming the volume-loop zero-trip branch itself stops inlining. On if(volume_count>0) diag (c=3, ret 4, fr=0xd0),
// moving accel.k -= gravity outside if/else collapses /=, vector3f_scale and asymmetric inv*k vs k*inv to identical
// 825 (3437 B, al=177, mk=82; + vector3f_rotate_into_axes 794, fr=0xe8). Body unchanged.
// M3 lane GC r17 (20 untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 MATCH; control 822 at
// 3483/3483 B, +0x17; body unchanged): on clean HEAD (no volume guard): `if (!outside) result = true;` in 0x38390 840
// (breaks 0x38390, still inlines); pre-radius `volume_count` + direct `g_4e0348` volume loop 870 (`c=2`). On the
// `if (volume_count > 0)` match-pursuit lead (`c=3, ret 4, fr=0xd0, +0xbe`): refined base (GC r1 + GD r13) 784 (`al=124,
// mk=44`); pre-radius `volume_count` 698 (`3483 B`, `al=159, mk=52`); direct `g_4e0348` in `if`/`for` 791 (`mk=40`);
// Transform 1 left-first row 2/3 (`left*y + forward*x + up*z`) + no-`s` Transform 2 787 (`mk=42`), + raw `g_48568c[13]`
// scale guard with `m1->` rows 809 (`mk=40`, eliminates all 5 extra `movaps` while keeping Transform 2 row loads);
// single-if `/=` lifetime 795 (`al=87, mk=44`); Arm 1 `inv*` + Arm 2 `/= life` 809 (`mk=40`); both-arms full velocity
// update (`vector3f_scale` + `accel.k -= grav` + `vector3f_scale` + `vector3f_add`, both operand orders) 804 (**`al=59,
// mk=34`**); `g_509418 * accel + velocity` inside both arms 818 (**`mk=33`**, `al=72`, 0 masked diffs across `R[642..855]`
// and `R[500..605]`; outside 818 `al=89`; `lo`-first bounds 818 `mk=33`; no-`r` bounds + inline jitter 841; `z*up` T1 +
// `local.x*forward` T2 818 `mk=39`; `real life; inv=1/life; lifetime=life` 818 `mk=41`; + direct `g_4e0348` 824);
// ternary `vector3f_scale` 828 (`mk=59`); mixed Arm 2 `k*inv` 809 (`mk=40`). Still blocked by `0x38390` inlining and
// lifetime-arm tail-merging. Body unchanged.
// M3 lane 3 r362 (fast screen with 0x38390, 0x391f0, 0x28580, 0x27aa0 and 0x36b50; control 822). The volume loop
// written as `long i = 0; while (i < volume_count) { ...; ++i; }` keeps the 0x38390 call out of line with no extra
// test (the `for` ahead of the particle loop is what makes the site hot enough to expand): 986 at 3316 B, but the state
// is still passed on the stack (`ret 8`): the allocator ranks the seed pointer 1378, the particle 788, the vertex 428
// and the state 279, where retail's registers (vertex ESI, seed EDI, state EBX, particle EBP) need the state above the
// particle. On the while loop: each volume read through the structure global 998; the maximum speed read from the state
// at both uses (retail reads it twice) 983; the particle loop as `for (j = start; j < start + count; ++j)` 989; the
// structure and count read ahead of the radius 986; the particle pointer declared in each arm 995; the vertex pointer
// declared in each arm 972 (3337 B), with the two-use maximum and the plain particle loop 970; both pointers per arm 968.
// Body unchanged.
// M3 lane GC r19 (18 compiled untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 MATCH unless noted;
// control 822 at 3483/3483 B, +0x17; body unchanged): on clean HEAD (no volume guard): `vector3d_from_points3d` +
// `basis_dot_xzy` in `0x38390` (with/without `plane_distance_to_point`) 822 (`0x38390` 2, still `c=2`); `result`-only /
// early-return `0x38390` 840 (`0x38390` 51/74, `c=2`); no-`break` `for (... && !outside)` `0x38390` 1026 (`c=3`,
// `0x38390` 381); `vector3d_from_points3d` + `length_sq3f` volume loop 858 (`c=2`); `real_truncate` wrap 906 (`fr=0xdc`,
// same with typed `g_4e0348` struct); per-arm asymmetric velocity update without volume guard 873 (`c=2`; + vol/excl vec
// helpers 868, `c=2`). On the `if (volume_count > 0)` lead (`c=3, ret 4, fr=0xd0, +0xbe`): velocity clamp `*= scale` 818
// (`al=74, mk=35`, fixes clamp load order); Arm 1 `inv*k` vs Arm 2 `k*inv` with per-arm `g_509418 * accel + velocity`
// (and with `real life` local or direct `g_4e0348` count) 798 (`3435 B`, `al=81/84, mk=38/34`; scalar `vx/vy/vz` 815);
// both-arm `/=` (`particle->lifetime` vs `life`) outside 815 (`mk=35`), inside 818 (`mk=35`), Arm 1 `/=` vs Arm 2
// `vector3f_scale` 815 (`mk=35`) -- all still tail-merge `vx*inv`/`vz*inv`. Still blocked by `0x38390` inlining and
// lifetime-arm tail-merging. Body unchanged.
// M3 lane GA r87 (23 compiled untried fast trials across 3 batches with 0x38390, 0x391f0 and 0x28580 MATCH throughout;
// control 822 at 3483/3483 B, +0x17; body unchanged): on clean HEAD (no volume guard): `nearby_count < 32` in volume
// `for` / `if` 883/865 (`c=2, ret 8`), `for/break` exclusion 827 (`c=2`), single `for (!inside && k < nearby_count)` 844
// (`c=2`), direct `g_4e0348` volume loop + `for/break` 865 (`c=2`). Clean guard-free `while (i < volume_count)`
// breakthrough (solves lane 3 r362's `ret 8`): pairing `while (i < volume_count)` + `for/break` exclusion + two-read
// `*(real *)(state + 0x18)` keeps `0x38390` out of line (`c=3`), 4x-unrolls the volume loop, puts `state` in EBX
// (`ret 4`), and hits exact `fr=0xd0` with zero extra guard and no `/Ob1` (`975`, `3321 B`, `al=373, mk=236`; without
// `extent` copy `1069, fr=0xbc, ret 8`; with direct `g_4e0348` inside `while` `971, al=368, mk=229`, identical to `/Ob1`
// no-guard diag `971`); adding `random_real_28580`/`random_real_range_28580` `956 (mk=197)`, + `if (!wrapped)` `945
// (mk=178)`, + `for (j = start; j < start + count; ++j)` + `long divisor` `900 (al=296)`, + split lifetime +
// `point_offset_along_vector` + `vector3f_scale` + direct `g_509418` `845 (3391 B, +0x52, al=285, mk=190; single life
// 900; m0/m1 879)`, + direct `g_4e0348` volumes inside `while` reaches **`al=233, mk=121`** (`901`, `3405 B, fr=0xd0,
// ret 4, c=3, 842/856 insns` — closest clean guard-free build; `m0/m1` `884`, + alpha `/(0.2f*0.2f)` `884`, pre-radius
// `volume_count` `889`, `remaining_count` `922`; unaligned score stays above 822 only from the -14 insn shift due to
// missing `test ebp, ebp; jle` and lifetime tail-merge). On `if (volume_count > 0)` diag: Arm 1 `inv*` vs Arm 2 `/= life`
// `901`, double `0.7/0.1` + `vector3f_add_scaled` `910`, `inv` before `particle->lifetime = life` `910` (all still
// tail-merge). Still blocked by volume zero-trip branch and lifetime-arm tail-merge. Body unchanged.
// M3 lane 5 r302 (H2M_FAST with 0x38390 and 0x391f0 MATCH; control 822): the spawn arm's vertex writes through the
// records' vertex element at each use 885 (3544 B); its particle writes the same way 996 (3621 B, frame 0xd8); both
// 957 (3599 B); the exclusion radius read from the state at each use 849 (3499 B); the wrapped position copied as one
// point3f aggregate ahead of the transform 866 (3509 B). Still the expanded 0x38390 call. Body unchanged.
// M3 lane 11 r219 (fast screen with 0x38390, 0x391f0 and 0x36b50; control 822): retail's scan block clears the inside
// byte, jumps from the exclusion hit straight to the flag store, and otherwise runs a zero-trip-tested for loop over the
// nearby list with the index in memory. That shape (`if (exclusion > 0.0f && exclusion * exclusion >
// length_sq3f(&offset)) inside = true; else for (k ...) if (function_38390(...)) { inside = true; break; }`, the offset
// through vector3d_from_points3d) 841 (3491 B, the call still expands); with 0x38390's plane test through
// plane_distance_to_point 841 (same code); with the gather test as `z*z + y*y + x*x < combined * combined` 862; with the
// plain `j < start + count` particle loop 845; with the gather as `while (i < volume_count) { ...; ++i; }` 991 (3305 B:
// the call out of line, the state in EBX and `ret 4`, but no zero-trip test ahead of the unrolled gather and the cells
// 4 bytes off). Body unchanged.
// M3 lane GC r26 (25 compiled untried fast trials across 3 batches with 0x38390, 0x391f0 and 0x28580 MATCH throughout;
// control 822 at 3483/3483 B, +0x17; body unchanged): clean guard-free `while (i < *(long *)((byte *)g_4e0348 + 0x8c))`
// with direct `g_4e0348` volumes, `if (function_12de70(...))`, `fade`-before-`camera`, `for (j = start; ...)`, jitter
// preloads, `random_real_28580`/`random_real_range_28580`, two-read max speed, `point_offset_along_vector`, `!wrapped`
// alpha, `for/break` exclusion and raw `g_48568c` transforms reaches `al=168, mk=71` (`833`, `3420 B, fr=0xd0, ret 4,
// c=3`; with `m0`/`m1` `836, al=193, mk=79`; with `point3f local` `803` at `3452 B, fr=0xdc`; with `while` count local
// `815` at `3439 B, fr=0xdc`; with single-if lifetime `819` at `3404 B, fr=0xd0`; with `while` exclusion `933, ret 8`;
// minimal `while` + two-read max on `822` `983, ret 8`; typed `s_vol_bsp` + `point3f const *cam` `for` `881, c=2`).
// Lifetime tail-merge breakthrough on the `if (volume_count > 0)` lead (`c=3, ret 4, fr=0xd0`): writing
// `particle->lifetime = life;` after `vz = vz * inv - gravity;` in Arm 2 stops MSVC from tail-merging `vx*inv` and
// `vz*inv` while keeping `vy*inv` at the join (`828, mk 68 -> 64`; scalar `vx/vy/vz` + `g_509418 * v + vel` `811,
// al=164, mk=55`, also restoring `divss [ebp+0x18]`; + 2-site transform helper `791, al=138, mk=38`; store after full
// velocity update `777` at `3483 B, al=161, mk=62`; on clean `while` `806` at `3452 B, al=171, mk=73`, NOT kept: length
// off 3483 B and parts regress; on `822` `874, c=2`; store after mul without gravity inside `817`, mid-store `824`,
// `x,z,y` arms `820`, direct vel `818`, `/=` + gravity `820`, single-if `mass` `835`, `accel.k -= grav` inside `833`,
// vel-in-arms mid-store `840` still tail-merge). Retail's `0x385a3 test ebp, ebp; jle` before `cmp ebp, 4` is unique in
// retail outside `0x16dce0`'s explicit `else if (count > 1)`. Body unchanged.
// M3 lane GC r29 (20 compiled untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 all MATCH;
// control 822 at 3483/3483 B, +0x17, fr=0xd0, ins=864/856, al=869, mk=611, c=2, ret 8; body unchanged). Testing whether
// full retail particle-loop complexity or alternative volume loops keep `0x38390` out of line or emit `test ebp, ebp;
// jle` (`zt=1`) without a volume guard: on full retail particle body (`for j=start..`, two-arm post-gravity lifetime,
// `random_real_range_28580`, `/(0.2f*0.2f)` alpha, two-read max speed, `for/break` exclusion): plain `for`, outer-`i`
// `for`, unsigned `dword i` `for`, and a block-record `for` all 1012 (`3607 B, c=2, ret 8, zt=0`); pointer-range volume
// `for` 907 (`3575 B, c=2, ret 8, zt=0`; on HEAD 883 at `3451 B`, with `end` local 883); `while` with `i++` at top
// 1297 (`2989 B, c=3, ret 4, zt=0`, disables 4x unroll); clean `while` (with/without `real_bounds` helper) 884/884
// (`3440 B, c=3, ret 4, zt=0`); guarded `if (volume_count > 0)` control 807 (`3453 B, c=3, ret 4, zt=1`). On HEAD 822:
// `static inline` volume-gather helper 1630 (`2703 B, c=4`, stays out of line); `transform4x3f`,
// `point_offset_along_vector`, and `real_bounds` spawn 822 each (same length); `max_real` radius helper 871; `!wrapped`
// first 839 (`mk=576`); `if (function_12de70)` + plain `for (j = start; ...)` 849 (`c=2`; + `while` vol loop 964 at
// `c=3, ret 8, zt=0`); two-arm post-gravity lifetime 874 (`c=2`). Body unchanged.
// M3 lane GA r96 (19 compiled untried fast trials across 2 batches with 0x38390, 0x391f0 and 0x28580 MATCH unless noted;
// control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8; body unchanged): on HEAD 822: `radius` from `extent` fields
// 821 (3468 B, -1 under keep bar), `radius` if-chain 871, typed `s_38450_state` struct 822 (same code), sibling
// `0x391f0`-style `bool result = true; bool geometry_ready = function_12de70(...); if (geometry_ready)` and bare
// `if (function_12de70(...))` block 840 each (3496 B, `c=2`; + `long divisor` + `for j=start` + `for/break` 849 `c=2`),
// `for (i = 0; i != volume_count; ++i)` 1281 (`fr=0xd4`), `camera` copy + direct `g_4e0348` volumes 853,
// `vector3d_from_points3d` + direct `g_4e0348` volumes 861, `if (!inside && nearby_count > 0)` around `while` scan 859
// (`c=2`), asymmetric `inv*vz`/`vz*inv` lifetime arms and `vector3f accel` per-arm `/=` (gravity outside) 854 each
// (`c=2`). Clean `while` volume loop combos: + `bool geometry_ready` 973 (`fr=0xcc, c=3, ret 8, zt=0`), + `for j` +
// `for/break` + two-read max speed 919 (`3349 B, fr=0xd0, c=3, ret 4, zt=0`), typed `s_38450_state` + `while` +
// `for/break` + two-read max speed 975 (`3321 B, fr=0xd0, c=3, ret 4, zt=0`). Equivalent `0x38390` spellings: `planes +
// i` and `while (i < volume->count)` keep `0x38390` MATCH and stay 822 (`c=2`); single-expression `distance` and
// `radius_sq` local break `0x38390` while leaving `0x38450` 822 (`c=2`). Body unchanged at 822.
// M3 lane GC r33 (34 compiled untried fast trials across 4 batches with 0x38390, 0x391f0 and 0x28580 all MATCH;
// control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8; body unchanged). On the `if (volume_count > 0)` match-pursuit
// lead (`c=3, ret 4, fr=0xd0, zt=1`, held as a patch; match-only because of the repeated guard and one-caller helpers):
// combining GC r26's post-gravity `particle->lifetime = life;` with raw `g_48568c[13]` scale guard + `m1->` rows, direct
// `point3f local`, `*= scale` clamp (no `normalize3d.h`), and `real r` spawn velocities reaches `804` (`3453 B, +0xbe,
// al=95, mk=44`, 0 masked diffs across the first 68 insns, `R[498..600]`, and the last 250 insns `R[605..855]`; with
// `px/py/pz` copy `810`, `al=181, mk=70`; `vy` after join `824`; `vector3f accel` scale `810`; full velocity in arms
// `802..808`; `structure` before `radius` `810`; raw T1+T2 `809`; `vector3f_scale`+`vector3f_add` `790`; mid-store `x,z,y`
// `829`); moving `vz -= gravity` outside `if/else` with `particle->lifetime = life;` after `vz * inv`, after `vx/vy/vz`,
// or with Arm-2 `/=` all tail-merge again (`797`, `3435 B, al=94..106, mk=48..49`), proving MSVC hoists the lifetime store
// past register-only `mulss` unless a memory read (`*(real *)(definition + 0x9c)`) sits ahead of it. On clean guard-free
// `while` (`c=3, ret 4, fr=0xd0, zt=0`, `0x36b50 242 -> 249`): with helper/one-use combos `753..799` (`3450..3468 B, +0x9,
// al=223..300, mk=97..124`); spotless (no one-caller helpers, no one-use locals, consistent transforms): plain jitter
// `873..909` (`mk=130..238`), `varied = particle->jitter_*; varied += ...;` + post-gravity store `792` (`raw12`, `3466 B,
// al=281, mk=117`) / `802` (`m01`, `3451 B`), single-if lifetime `809` (`3434 B, al=270, mk=133`) -- NOT kept (length off
// retail's 3483 B, early `push edi` regresses entry `+0x17 -> +0x9`, `0x36b50` rises `242 -> 249`, and post-gravity store
// is non-retail). `__forceinline` volume gather helper keeps `0x38390` out of line without a guard (`785`, `3450 B, +0x26,
// c=3, ret 4, zt=0, mk=120`), still lacking `test ebp, ebp; jle`. HEAD-based clamp/bounds combos stay `842..881` (`c=2,
// fr=0xd4`). Body unchanged at 822.
// M3 lane GC r35 (14 compiled untried fast trials with 0x38390, 0x391f0 and 0x28580 all MATCH throughout; control 822 at
// 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8, 0x36b50 242; body unchanged). Binary scan of all 11,159 matched game functions
// confirms 0 of 12 matched 4x-unrolled loops emit `test r, r; jle` before `cmp r, 4`. On HEAD: pre-radius typed volume
// block `for` `856` (`c=2, zt=0`) and `while` `998` (`fr=0xcc, c=3, ret 8, zt=0`); `if (volume_count > 0) do ... while`
// `1472` (`2863 B`, disables 4x unroll); `point3f const *cam` + direct `g_4e0348` `for` `882` (`c=2, zt=0`); both-arm
// `/= particle->lifetime` (scalar or `vector3f accel`) `893`/`893` (`3531 B, c=2`). On the `if (volume_count > 0)` lead
// (`c=3, ret 4, fr=0xd0, 0x36b50 249`, without one-caller helpers): both-arm `/= particle->lifetime`, Arm-1 `/=` vs Arm-2
// `1/life`, `vector3f accel` mixed `/=`, mid-store `particle->lifetime = life` between `vx` and `vy/vz`, and direct
// `particle->lifetime = ...; inv = 1/particle->lifetime` all collapse to identical tail-merged `828` (`3433 B, zt=1`,
// proving MSVC hoists `fstp [ebp+0x18]` past register-only `vx * inv` whenever `vz -= gravity` sits outside `if/else`);
// post-gravity lead + `real delta` local `814` (`3449 B, zt=1, mk=108`), + `vector3f scaled` + `vector3f_add` `797`
// (`3465 B, zt=1, mk=123`), + pre-radius `volume_count` + grouped T1/T2 `713` (`3465 B, zt=0`, spills `volume_count` to
// `[esp+8]` and reloads `g_4e0348` into `eax` at both preheaders). Body unchanged at 822.
// M3 lane GC r38 (21 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 all MATCH
// throughout; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8, 0x36b50 242; body unchanged): on HEAD (`c=2, ret 8`),
// `PIN` macro `822` (same code), `vector3f_scale` (+ `vector3f_add_scaled` or direct velocity) `827`/`827` (`3483 B`),
// `random_real_28580`/`random_real_range_28580` `887` (`+ for j=start + PIN 864`), direct `g_4e0348` in `for` header `894`
// (`1064` on full retail body with or without `particle_direction_squared_2b`, still `c=2`). On `if (volume_count > 0)`
// (`c=3, ret 4, zt=1, fr=0xd0, 0x36b50 249`): `x, z-grav, y` in both arms `771` (`3497 B`; re-read lifetime `803`; full
// velocity `799`; Arm-2 `/=` `781`; `store-after-div` `781`; `vector3f_scale`+`/=` `773`; `vector3f_scale` both `788` at
// `3483 B`; ternary `inv` `789`; ternary `mass` `789` at `3483 B`; diag `vx/vz` in arms with `vy` in join `744` at `3484 B`)
// -- every one still tail-merges `vx*inv` and `vz*inv` into the join unless `particle->lifetime = life` follows `vz -=
// gravity` (`832`). On clean guard-free `while` (`c=3, ret 4, zt=0, 0x36b50 249`): `x, z-grav, y` `838` (`3483 B`),
// `vector3f_scale` both `776` (`3466 B, +0x9`, NOT kept: off length, `+0x9` entry and `0x36b50 249`). Body unchanged at 822.
// M3 lane GA r104 (33 compiled untried fast trials across 3 batches + full-check confirmation with 12630 matched,
// 0 lost, 0x38390/0x391f0/0x28580/0x12de70/0x142570/0xc2d00 and flippers 0x1c4590/0x24cf66/0x214ac0/0x214b80 all MATCH,
// 0x2fd90 122, 0x185be0 2; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8, 0x36b50 242): HELD 822 -> 691 (-131,
// 3449/3483 B, +0x26, exact fr=0xd0, exact 856/856 insns, ret 4, c=3, al=331, mk=268, 0x36b50 249): file-scope
// `s_38450_vol_block`/`s_38450_bsp` + guard-free `while (i < block->count)` + `nearby_count` next to `nearby[32]`
// (clearing early `push edi`), `if (function_12de70(...))`, `for (j = start; j < start + count; ++j)`,
// `random_real_range_28580`/`random_real_28580`/`PIN`, `vector3f accel` scaled by shared `inv` (direct `inv *` without
// `#include "normalize3d.h"`, which triggers a 2-pt LTCG flip on `0xc2d00`) + `vector3f_add_scaled`,
// `point_offset_along_vector`, `!wrapped` alpha `/(0.2f*0.2f)`, and `for/break` exclusion (`fade`-before-`camera` 688,
// kept HEAD `camera`-first 691). Other untried trials: cross-TU `transform4x3f_apply_point` (0x142570) stays out of line
// (`1171` both / `1012` T1 / `1152` combo on HEAD, `1209` on `while`, `1138` on `ifvol`); `matrix_transform_vector` on
// HEAD `878`; on `if (volume_count > 0)` lead (`c=3, ret 4`), asymmetric Arm-1 `inv*vz`/Arm-2 `vz*inv` (`x,y,z` 799,
// `x,z,y` 801), Arm-2 post-mul `801`, Arm-2 `/= life` (`x,z,y`, gravity outside) `801`, `mass` local `801`, `vector3f
// accel` + `vector3f_scale` / `/=` + `vector3f_add_scaled` `786`/`786` (`3483 B`), and full velocity in both arms `798`
// (`+0xbe`) all still tail-merge `vx`/`vz`; clean `s_38450_vol_block` `for` `987` (`c=2`), `while` early `nearby_count`
// `800` (`+0x9`; + `vector3f_scale` clamp `800`, + `accel` `816`, + `remaining_count` `897`); clean direct-`g_4e0348`
// `for` / outer-`i` `for` `1050`/`1050` (`c=2`); clean late-`nearby_count` `while` variants: split arms `784` (`al=399`),
// scalar shared `inv` block/raw `774`/`821` (+ `vector3f_scale` clamp `774`), single-if `807`, `accel` raw `792` (`3483
// B`), flat `s_38450_bsp` with/without `normalize3d.h` `885`/`885`; HEAD `vector3f_scale` clamp +
// `point_offset_along_vector` `822` (same code), HEAD `accel` `vector3f_scale` + `vector3f_add_scaled` `827`.
// HELD by machine 3 (GA r104 review): the 691 bundle mixes real forms (existing helpers) with match-only ones (the
// while loop, moved declarations, the early return turned into a block) and a partial struct over the structure block;
// saved as a lead, body back at 822.
// M3 lane GC r42 (21 compiled untried fast trials across 2 batches; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2,
// ret 8; 4/4 matched peers 0x38390/0x391f0/0x28580/0x12de70 MATCH every run): on clean HEAD (c=2, ret 8): volume loop
// `continue`, `transform4x3f const *m0, *m1`, and `real progress = remaining / ...` all tie `822` (same code; `m0/m1`
// identical 3483 B); `extent.field_14` for `exclusion` `827` (3483 B); `short k` scan `836` (3491 B); single-expr
// ternary `fade` `837` (3483 B, `+0x8`); inactive-first + `continue` `840` (3483 B); `if/else` `for/break` exclusion
// (`>` kept) `840` (3491 B); `vector3d_from_points3d` + `length_sq3f` `<` volume & exclusion `859` (3499 B); clean
// retail combo (`long divisor` + `<` vol + `for j=start` + `if/else for/break` exclusion) `865` (3491 B, `al=758,
// mk=317`, still `c=2, ret 8`); stepped `volume` ptr in body `886` (3435 B); direct `records->particles[j]` in live
// arm `1001` (3622 B); `short i` volume loop `1268` (3066 B, `fr=0xd4`). Diagnostic on `if (volume_count > 0)` lead
// (`c=3, ret 4, fr=0xd0, 3449 B`): base `inv*` (`x,y,z`), both `/=` (`x,y,z`), and `particle->lifetime = life` after
// multiplies (`x,y,z`) all emit identical tail-merged `814` (`al=377, mk=101`, 6 `divss`); Arm-1 `/=` vs Arm-2 `inv*`,
// Arm-1 `inv*` vs Arm-2 `/=`, both `/=`, `inv` before store + `vz * inv`, and `particle->lifetime = life` after
// multiplies (all `x,z,y`) all collapse to identical tail-merged `811` (`al=413, mk=106`, 6 `divss`), proving MSVC
// tail-merges all three scales regardless of `/=` vs `inv*` or store placement. Body unchanged at 822.
// M3 lane 5 r308 (reduced-image screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at
// 3483/3483 B, +0x17). Bottom-tested loops and one-caller helpers, none listed above: the volume loop as `if
// (volume_count > 0) { long i = 0; do { ... } while (++i < volume_count); }` 1468 (2865 B, +0x2: retail's zero-trip
// test appears, but the loop is no longer unrolled by four, which retail's is); that with the volume list read from
// the global at each pass and no `structure` or `volumes` local 1472 (2863 B); the exclusion scan as `if (!inside &&
// nearby_count > 0) { long k = 0; do { if (function_38390(...)) { inside = true; break; } } while (++k <
// nearby_count); }` 838 (3500 B, the call still expands); both do-while loops 1419 (2879 B, +0x26), with the list read
// from the global 1436 (2863 B); the exclusion scan in a file-local inline helper returning bool (a for loop with an
// early `return true`) 841 (3483 B, same length, the call expands inside it); the volume collection in a file-local
// inline helper returning the count 1633 (2703 B, +0x2); both helpers 1668 (2666 B). A do-while spelling costs the
// four-way unrolling, so retail's zero-trip test over an unrolled loop is a top-tested loop under a guard, as the
// volume-count leads above have it. Body unchanged.
// M3 lane 13 r215 (reduced-image screens with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at
// 3483/3483 B, +0x17; body unchanged). Two readings of retail's bytes. Its exclusion scan is one if/else: the
// exclusion test's hit and the scan's hit share the store that sets the flag (0x38ef2; the scan's hit reaches it
// through the reload at 0x38eeb), and the scan is a counted loop with the index in a frame cell around the 0x38390
// call. Its volume loop reads the count through the structure global ahead of the radius select, tests it for zero
// (`test ebp, ebp; jle`), and reads the global again for the volume list inside that test, so the list is not a local
// read beside the count. Forms: the hit written as `if (...) inside = true;` with the scan as a for with a break under
// `if (!inside)` 840 (3491 B, re-measure of the recorded form); the flag assigned from the compare with that for scan
// 827 (3491 B); the volume list read from the global in the loop body with the count in a local 856 (3499 B, first
// difference +0x9: the unrolled loop then steps retail's two cursors, `lea edx, [ecx + 8]; add ecx, 0x20`, but there
// is still no zero test and the global is read once); the count read from the global in the loop test as well 856
// (3499 B, the volume loop is the same code); the list form with the first scan form 864 (3507 B), with the second
// 864, the global-count form with the first scan form 865. 0x38390 expands in every one and the state stays a stack
// argument. Not kept: all are above 822.
// M3 lane GA r118 (22 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580 and 0x12de70 all
// MATCH unless noted, 0x36b50 242 on HEAD / 249 on ret-4 leads; control 822 at 3483/3483 B, +0x17, fr=0xd0, c=2,
// ret 8; body unchanged): on HEAD (c=2, ret 8): equivalent `0x38390` spellings -- swapped parameter order (`volume,
// point`) keeps `0x38390` MATCH and ties 822 (`c=2`), `vector3d_from_points3d`+`real radius` (`0x38390` 2) 822 (`c=2`),
// hoisted `count`/`planes` (`0x38390` 23) 855 (`c=2`), and value-copied `plane3f plane` (`0x38390` 105) stops inlining
// (`c=3`, 993 at 3318 B, `fr=0xcc, ret 8, zt=0`); clean HEAD forms (`structure` before `radius` + direct `g_4e0348`
// volumes 871, `vector3f_scale`+`vector3f_add`+`point_offset_along_vector` 827, `vector3d_from_points3d`+`length_sq3f`
// direct-global `for` 877, spawn `r * (hi - lo) + lo` 842 at `fr=0xd4`, `extent` radius + `point3f local` T1 + `m1->`
// T2 854 at `856/856`) all stay `c=2, ret 8`. On the `if (volume_count > 0)` match-pursuit lead (`c=3, ret 4, fr=0xd0,
// zt=1`, match-only): pre-radius `structure` + direct `g_4e0348` volumes 806 (`3453 B, +0x26, 853/856`, same without
// `volume_count` local and with `0x142570` `scale*x`/rows, matching all 4 unrolled volume iterations reg-for-reg);
// dropping `structure` + `g_509418 * v + velocity` + `point3f local` T1 + `m1->` T2 + spawn `r * (hi - lo) + lo`
// (`random_real_28580()`, eliminating spawn `fxch`/`fstp st(0)` and matching `R[403..434]` verbatim) 828 (`3439 B,
// al=226, mk=92`, `extent` radius 900); lifetime split: separate `vector3f force`/`accel` 830, inline-normalize-style
// `k = force.k * inv` (both arms or Arm 2 only, with `vector3f_scale`+`vector3f_add` inside both arms) 822 (`al=184,
// mk=111`), and `x,z,y` without duplicated velocity update 841..842 all still tail-merge `vx`/`vz`; duplicating the full
// velocity update with `x,z-grav,y` in Arm 2 stops tail-merging (`825`, `3517 B`, `867/856`). Body unchanged at 822.
// M3 lane GB r116 (16 compiled untried fast source trials + 1 inline-depth diag across 2 batches with 0x38390,
// 0x391f0, 0x28580 and 0x12de70 MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at
// 3483/3483 B, +0x17, fr=0xd0, c=2, ret 8; body unchanged): moving `function_38390` below `function_38450` in this file
// ties `822` (`c=2`, same code, `0x38390` MATCH); `_mm_store_ss`/`_mm_rsqrt_ss` realigns the frame (`896`, `3517 B`;
// + `if/else` inverse lifetime `915`), confirming inline asm `rsqrtss` for `particle_inverse_sqrt`; clean `if/else`
// single-`inverse` lifetime (`random_real_range_28580(0.1f, 0.8f)` `fst`/`divss`/`fstp`) `873` (`3515 B`), asymmetric
// per-arm `inv_a`/`inv_b` `848` each (`3499 B`, still tail-merges `vx`/`vz`); `for (j = start; j < start + count; ++j)`
// alone `831` (`3483 B`), + single `if/else` exclusion `for/break` `845` (`3491 B, al=920, mk=595`); single `if/else`
// exclusion `for/break` alone `841` (`3491 B, al=923`, same with `vector3d_from_points3d`+`length_sq3f` `841`, or
// `else if (nearby_count > 0)` `841`); `for (k < nearby_count && !inside)` `840` (`3501 B`); clean bundle of all real
// retail forms (`PIN` divisor, `for (j = start)`, `random_real_range_28580`/`random_real_28580`/`PIN`,
// `point_offset_along_vector`, `/(0.2f*0.2f)`, single `if/else` exclusion) `897` (`3527 B, al=919, mk=577`, same with
// `function_38390` moved below; + asymmetric lifetime `909` at `mk=557`), all keeping `0x38390` inlined (`c=2, ret 8`).
// Adding `nearby_count > 0` to `if (!inside)` around `for/break` stops `0x38390` inlining without touching the volume
// loop (`975` at `3321 B, fr=0xd0, ret 4, c=3, al=755, mk=547, 0x36b50 249`; match-only repeated guard). Diagnostic
// `#pragma inline_depth(1)` around the function ties `822` (`c=2`). Body unchanged at 822.
// M3 lane GC r54 (20 compiled untried fast trials across 2 batches with 0x38390, 0x391f0, 0x28580, 0x12de70 and
// 0x259d0 MATCH throughout, 0x36b50 242 on ret-8 / 249 on ret-4, 0 caveats; control 822 at 3483/3483 B, +0x17,
// fr=0xd0, c=2, ret 8; body unchanged): on HEAD (`c=2, ret 8`): cross-TU `function_259d0`+`function_x82e52f` 886
// (`3519 B, mk=393`), `function_x82e52f` alone 875 (`3511 B`), `function_259d0` for spawn velocities too 904 (`3531 B`);
// inline `1.0f / particle->lifetime` per component and single-if `/=` both tie 822 (`3483 B`); `real mass` local +
// `/=` 850 and flipped `if (particle->lifetime <= 0.0001f)` 850 (`3499 B`); `reciprocal_normalize.h`
// (`particle_direction_squared_2b`+`inverse_sqrt_2b96`+`scale_particle_vector_2b`) 827 (`3483 B, 858/856`, +
// `scale_particle_vector_2b` lifetime 834, + outer `k` & `bool hit` 833); outer `k` & `bool hit` alone 827 (`3491 B`).
// On `if (volume_count > 0)` lead (`zt=1`): with `if/else` exclusion `0x38390` still inlines (`c=2, fr=0xd8`, inline
// `1.0f /` 1012, flipped `<=` 1015, single `/=` 963, `double life` 998, `function_259d0` 1012); with `if (!inside)`
// (`c=3, ret 4, fr=0xd0`) `reciprocal_normalize.h` + `scale_particle_vector_2b` (both arms or asymmetric) 814 (`3423 B,
// mk=152`, + `function_259d0` 815), `vector3f *` pointer alias around mid-arm lifetime store 830 (`3407 B`, still
// hoists store and tail-merges `vx`/`vz`). Body unchanged at 822.
// M3 lane 12 r247 (reduced-image screens with 0x38390 MATCH; control 822 at 3483/3483 B, +0x17; body unchanged):
// the state parameter as `void *` with a `byte *` local cast from it, as the matched draw function 0x391f0 takes it,
// 822 (same code); the parameters as (remaining, state, definition), the order retail's caller setup implies (EBX
// set before XMM0), with the declaration and the one call changed together, 822 (same code), as (definition, state,
// remaining) 821; the exclusion hit and the search loop as one if/else (`exclusion > 0 && within` sets the flag, the
// search in the else arm, the three deltas computed ahead) 822 (same code); the maximum speed read ahead of the
// magnitude 822 (same code); the search as `for (k = 0; !inside && k < nearby_count; ++k) inside = 0x38390(...)`
// 844 (3470 B). Retail's call to 0x38390 passes the point in ESI and the volume in ECX; its vertex stays in ESI for
// that call. All five keep 0x38390 expanded and the state on the stack.
// M3 lane 16 r255 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, all MATCH; control 822 at 3483 B; still
// expands 0x38390, the inliner calibration the notes above record): the admission count declared at the top beside
// the volume count 848 (+0x9); the nearby-volume array declared at the top 822; the nearby append as a store and a
// separate increment 822; the player count clamped by two ifs 822 (the three 822s the same code); the exclusion radius
// read from the state at each use with no local 849 (3499 B). Body unchanged.
// M3 lane 12 r249 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, all MATCH; control 822 at 3483 B): the
// player count as a `long` local 817 (not kept: under the bar, and retail keeps it a short, `cmp ax, 1` and `movsx ecx,
// ax` ahead of the divide); the gather's volume centre through a named point pointer 821; the exclusion deltas from a
// named vertex position pointer 822; the three jitter draws in their own named locals 822; the alpha test as
// `distance < 0.04f` 822 (the last three the same code). The 0x38390 call still expands in every form. Body unchanged.
// M3 lane 8 r302 (reduced-image screen with 0x38390, 0x391f0 and 0x2fd90; control 822 at 3483 B; 0x38390 still
// expanded in every form). Retail's only calls here are 0x12de70, the float-to-integer helper and 0x38390, and its
// jitter draws keep the doubling as `fadd st0, st0` on float constants. Forms: the velocity clamp's scale as one
// product (`particle_inverse_sqrt(magnitude) * maximum`) 822; `active` declared at the top beside the nearby count 848;
// the lifetime scaling as `vx *= inverse` (three) 822; the gather reading each volume through a named element pointer
// used four times 821; the drift read from the definition at each of its three draws 832. Body unchanged.
// M3 lane 8 r303 (reduced-image screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at
// 3483 B, +0x17; 0x38390 still expanded in every form, the inliner calibration recorded above). Forms: the partition
// start as `count * g_485600` 822 (same code); `inside` declared at the top of the live arm 822 (same code); the
// particle pointer formed ahead of the vertex pointer 827; the age test as `!(particle->age < 0.0f)` 827; the tick
// delta read into its local ahead of the age test (inside the loop) 846 (3499 B, +0x2). Body unchanged.
// M3 lane 3 r376 (fast screen with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at 3483 B,
// 0x38390 still expanded in every form). Forms: the culling radius from the extent copy's three fields 821 (3468 B);
// the gather's deltas from the camera copy 838; the exclusion deltas from the camera copy 823; the fade's ratio in a
// local 822; the clamp test with the small-magnitude compare first 822. Body unchanged.
// M3 lane 8 r305 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x12de70 MATCH, 0x36b50 242, each run; control 822
// at 3483 B). Retail calls 0x38390 (184 B) and still measures 3483 B, so its other code is about 160 B longer than
// ours. Forms: the extent read through a const pointer to the state's fields 868 (3469 B); each jitter row's draw
// named as a real offset ahead of the add, all three rows, 820 (-2); the culling radius's inner maximum named 871
// (3467 B); the exclusion distance named ahead of its compare 822 (same code); the spawn positions from the camera
// global with no camera copy 877 (3457 B). Body unchanged.
// M3 lane 16 r264 (H2M_FAST with 0x38390, 0x391f0, 0x28580 and 0x12de70, MATCH each run; control 822 at 3483 B,
// aligned 741): the three jitter rows through a file-local helper taking the drift and the three fields' addresses
// (z, x, y) 826 (aligned 739); through a value helper called once per field 858 (3499 B); the exclusion hit and the
// scan as one if/else (deltas computed ahead, the scan a for loop that sets the flag and breaks on a hit) 840 (3491
// B); that with the three-address helper 835 (3483 B); the nearby count declared beside the array, after the radius,
// 855. The 0x38390 call expands in every form (`ret 8`, the state on the stack). Body unchanged.
// Compare each axis loop on the original and on a while loop collecting volumes, a for loop
// breaking at the first hit, two speed-limit reads, zero-based partition and float draws.
// Initial velocity 822/956, speed clamp 822/956,
// scale acceleration 823/885, add to velocity 854/887, both 823/887, reciprocal inside
// the loop 854/887, inverse transform 822/948, all velocity loops 823/887. The gather with
// spawn, clamp or transform keeps EBX and the 0x38390 call but is 142 bytes short and raises
// 0x36b50 to 249. Acceleration loops restore the extra stack argument and expand the call.
// M3 lane 5 r321 (fast screen with 0x38390, 0x391f0, 0x27aa0 and 0x22bbca MATCH, 0x36b50 242 each run; control 822).
// Retail's 0x38390 has this function as its only caller and still calls it. Forms: the scan under `if (!inside &&
// volume_count > 0)` (implied by the scan's own count) 879 (3499 B, frame 0xd4; 0x38390 still expands, unlike the
// nearby-count guard above); the exclusion distance computed ahead of one `if (exclusion > 0.0f && ...) inside = true;
// else` with the scan as a `for` that sets the flag and breaks 840 (3491 B); the spawn arm's lifetime and size draws
// through random_real_range_28580 847 (3491 B); `inside` initialised from the whole exclusion test 822; the scan
// index declared at the top of the particle loop 822. Body unchanged.
// @retail 0x38450
bool __stdcall function_38450(byte *state, byte const *definition, real remaining)
{
    struct s_extent { real width, height, depth, field_14; };
    s_extent extent = *(s_extent *)(state + 8);
    point3f camera = g_485618.position;
    real fade = 1.0f;
    long nearby_count = 0;
    if (remaining > 0.0f)
    {
        if (*(real *)(definition + 0xac) > 0.0f)
            fade = 1.0f - (remaining / *(real *)(definition + 0xac) < 1.0f ? remaining / *(real *)(definition + 0xac) : 1.0f);
        else fade = 0.0f;
    }
    *(real *)(state + 0x80) += g_509418;
    if (!function_12de70((s_geometry_block_info *)(state + 0x40), 3)) return true;
    s_38450_records *records = *(s_38450_records **)(state + 0x68);
    short players = *(short *)((byte *)g_4e8c20 + 8);
    players = players < 1 ? 1 : players > 4 ? 4 : players;
    long count = records->count / players;
    long start = g_485600 * count;
    long limit = (long)(count * g_4670fc);
    real radius = (*(real *)(state + 8) > *(real *)(state + 0xc) ? *(real *)(state + 8) : *(real *)(state + 0xc)) > *(real *)(state + 0x10) ? (*(real *)(state + 8) > *(real *)(state + 0xc) ? *(real *)(state + 8) : *(real *)(state + 0xc)) : *(real *)(state + 0x10);
    s_sphere_plane_volume *nearby[32];
    byte *structure = (byte *)g_4e0348;
    long volume_count = *(long *)(structure + 0x8c);
    s_sphere_plane_volume *volumes = *(s_sphere_plane_volume **)(structure + 0x90);
    for (long i = 0; i < volume_count; ++i)
    {
        real x = volumes[i].center.x - g_485618.position.x;
        real y = volumes[i].center.y - g_485618.position.y;
        real z = volumes[i].center.z - g_485618.position.z;
        real combined = volumes[i].radius + radius;
        if (combined * combined > z * z + y * y + x * x)
            nearby[nearby_count++] = volumes + i;
    }
    long active = 0;
    for (long j = start, remaining_count = count; remaining_count > 0; ++j, --remaining_count)
    {
        s_38450_vertex *vertex = records->vertices + j;
        s_38450_particle *particle = records->particles + j;
        if (particle->age >= 0.0f)
        {
            real delta = g_509418;
            particle->age += delta;
            real drift = *(real *)(definition + 0xa8);
            real varied = particle->jitter_z + (filter_random_fraction() * 2.0 - 1.0f) * drift;
            particle->jitter_z = (real)(varied < -1.0f ? -1.0f : varied > 1.0f ? 1.0f : varied);
            varied = particle->jitter_x + (filter_random_fraction() * 2.0 - 1.0f) * drift;
            particle->jitter_x = (real)(varied < -1.0f ? -1.0f : varied > 1.0f ? 1.0f : varied);
            varied = particle->jitter_y + (filter_random_fraction() * 2.0 - 1.0f) * drift;
            particle->jitter_y = (real)(varied < -1.0f ? -1.0f : varied > 1.0f ? 1.0f : varied);
            real vx = *(real *)(definition + 0x90) * particle->jitter_x + *(real *)(definition + 0x30);
            real vy = *(real *)(definition + 0x94) * particle->jitter_y + *(real *)(definition + 0x34);
            real vz = *(real *)(definition + 0x98) * particle->jitter_z + *(real *)(definition + 0x38);
            if (!(particle->lifetime > 0.0001f))
                particle->lifetime = (real)(filter_random_fraction() * 0.7f + 0.1f);
            real inverse = 1.0f / particle->lifetime;
            vx = inverse * vx; vy = inverse * vy; vz = inverse * vz;
            vz -= *(real *)(definition + 0x9c);
            particle->velocity.i += delta * vx;
            particle->velocity.j += delta * vy;
            particle->velocity.k += delta * vz;
            real magnitude = length_sq3f(&particle->velocity);
            real maximum = *(real *)(state + 0x18);
            if (magnitude > maximum * maximum && magnitude > 9.99999905104687e-09f)
            {
                real scale = particle_inverse_sqrt(magnitude);
                scale *= maximum;
                particle->velocity.i *= scale;
                particle->velocity.j *= scale;
                particle->velocity.k *= scale;
            }
            vector3f_add_scaled((vector3f const *)&vertex->position, &particle->velocity, delta, (vector3f *)&vertex->position);
            real x = vertex->position.x, y = vertex->position.y, z = vertex->position.z;
            if (g_48568c[0] != 1.0f) { x *= g_48568c[0]; y *= g_48568c[0]; z *= g_48568c[0]; }
            real px = z * g_48568c[7] + y * g_48568c[4] + x * g_48568c[1] + g_48568c[10];
            real py = g_48568c[5] * y + g_48568c[2] * x + g_48568c[8] * z + g_48568c[11];
            real pz = g_48568c[6] * y + g_48568c[3] * x + g_48568c[9] * z + g_48568c[12];
            if (extent.width > 0.0001f && extent.height > 0.0001f && extent.depth > 0.0001f)
            {
                bool wrapped = false;
                px /= extent.width;
                px -= (long)px;
                if (px < -0.5f) { px += 1.0f; wrapped = true; }
                else if (px > 0.5f) { px -= 1.0f; wrapped = true; }
                px *= extent.width;
                py /= extent.height;
                py -= (long)py;
                if (py < -0.5f) { py += 1.0f; wrapped = true; }
                else if (py > 0.5f) { py -= 1.0f; wrapped = true; }
                py *= extent.height;
                if (pz < 0.0f - extent.depth) wrapped = true;
                pz /= extent.depth;
                pz -= (long)pz;
                if (pz > 0.0f) { pz -= 1.0f; wrapped = true; }
                pz *= extent.depth;
                if (wrapped)
                {
                    if (g_48568c[13] != 1.0f) { px *= g_48568c[13]; py *= g_48568c[13]; pz *= g_48568c[13]; }
                    vertex->position.x = g_48568c[20] * pz + g_48568c[17] * py + g_48568c[14] * px + g_48568c[23];
                    vertex->position.y = g_48568c[21] * pz + g_48568c[18] * py + g_48568c[15] * px + g_48568c[24];
                    vertex->position.z = g_48568c[22] * pz + g_48568c[19] * py + g_48568c[16] * px + g_48568c[25];
                }
                else if (*(short *)(state + 0x6c) != 2)
                {
                    real distance = pz * pz + py * py + px * px;
                    if (0.04000000283122063f > distance)
                        vertex->color = ((long)(distance * 24.999998092651367f * fade * 256.0f) << 24) | 0xffffff;
                }
            }
            bool inside = false;
            real exclusion = *(real *)(state + 0x14);
            if (exclusion > 0.0f)
            {
                real dx = g_485618.position.x - vertex->position.x;
                real dy = g_485618.position.y - vertex->position.y;
                real dz = g_485618.position.z - vertex->position.z;
                inside = exclusion * exclusion > dz * dz + dy * dy + dx * dx;
            }
            if (!inside)
            {
                long k = 0;
                while (k < nearby_count && !function_38390(&vertex->position, nearby[k]))
                    ++k;
                inside = k < nearby_count;
            }
            if (active <= limit && !inside) ++active;
            else particle->age = -1.0f;
        }
        else if (active < limit)
        {
            vertex->color = 0xffffffff;
            particle->lifetime = (real)(filter_random_fraction() *
                ((double)*(real *)(state + 0x20) - *(real *)(state + 0x1c)) + *(real *)(state + 0x1c));
            particle->velocity.i = (real)(filter_random_fraction() * *(real *)(state + 0x30));
            particle->velocity.j = (real)(filter_random_fraction() * *(real *)(state + 0x34));
            particle->velocity.k = (real)(filter_random_fraction() * *(real *)(state + 0x38));
            vertex->size = (real)(filter_random_fraction() *
                ((double)*(real *)(state + 0x28) - *(real *)(state + 0x24)) + *(real *)(state + 0x24));
            particle->age = 0.0f;
            vertex->position.x = (real)((filter_random_fraction() * 2.0 - 1.0f) * extent.depth + camera.x);
            vertex->position.y = (real)((filter_random_fraction() * 2.0 - 1.0f) * extent.width + camera.y);
            vertex->position.z = (real)((filter_random_fraction() * 2.0 - 1.0f) * extent.height + camera.z);
            particle->jitter_x = (real)(filter_random_fraction() * 2.0 - 1.0f);
            particle->jitter_y = (real)(filter_random_fraction() * 2.0 - 1.0f);
            particle->jitter_z = (real)(filter_random_fraction() * 2.0 - 1.0f);
        }
    }
    return true;
}


// Disabled: the shared camera is a 0x24-byte prefix, but 0x12fa0 reads through +0x36; shared addresses prohibited.
#if 0
#include <xtl.h>
extern byte g_4670bc;
extern byte *g_485a80;
extern long g_4858b8;
struct s_render_reset_state;
struct s_shader_cache;
void function_16b10(s_render_reset_state *);
void function_1c590(s_shader_cache *, long, long);
void function_12fa0(bool, byte const *, real const *, long);
bool function_39780(bool);
void function_1cf80();
bool function_143c0(long, short, short, real);

// Retail 0x391f0
bool __stdcall function_391f0(byte *state)
{
    bool lines = *(short *)(state + 0x6c) == 2;
    if (!function_12de70((s_geometry_block_info *)(state + 0x40), 3)) return true;
    s_38450_records *records = *(s_38450_records **)(state + 0x68);
    g_4670bc = 1;
    function_16b10((s_render_reset_state *)g_485b48);
    function_1c590((s_shader_cache *)g_51f0f0, *(long *)(*(byte **)(g_485a80 + 0x5c) + 0xb4), 0);
    function_12fa0(false, (byte *)&g_485618, g_48568c, g_4858b8);
    bool result = function_39780(lines);
    if (!lines)
    {
        D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_POINTSCALE_A, 0);
        D3DDevice_SetRenderState(D3DRS_POINTSCALE_B, 0);
        real scale = 1.0f;
        D3DDevice_SetRenderState(D3DRS_POINTSCALE_C, *(dword *)&scale);
    }
    dword first_alpha = (dword)(long)(*(real *)(state + 0x70) * 256.0f) << 24;
    dword second_alpha = (dword)(long)(*(real *)(state + 0x74) * 256.0f) << 24;
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
    D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
    D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
    D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
    D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    if (!lines) function_143c0(*(long *)(state + 4), 0, 3, 0.0f);
    function_1cf80();
    if (lines) D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)(state + 0x7c));
    D3DDevice_Begin(lines ? D3DPT_LINELIST : D3DPT_POINTLIST);
    short players = *(short *)((byte *)g_4e8c20 + 8);
    long divisor = players < 1 ? 1 : players > 4 ? 4 : players;
    long count = records->count / divisor;
    long first = g_485600 * count;
    for (long i = first; i < first + count; ++i)
    {
        s_38450_vertex *vertex = records->vertices + i;
        s_38450_particle *particle = records->particles + i;
        if (!(particle->age > 0.0f)) continue;
        if (!lines)
        {
            D3DDevice_SetVertexDataColor(1, vertex->color);
            D3DDevice_SetVertexData4f(0, vertex->position.x, vertex->position.y,
                vertex->position.z, vertex->size * 16777215.0f);
        }
        else
        {
            real scale = g_509418;
            point3f previous;
            previous.x = vertex->position.x - particle->velocity.i * scale * *(real *)(state + 0x78);
            previous.y = vertex->position.y - particle->velocity.j * scale * *(real *)(state + 0x78);
            previous.z = vertex->position.z - particle->velocity.k * scale * *(real *)(state + 0x78);
            D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | first_alpha);
            D3DDevice_SetVertexData4f(0, previous.x, previous.y, previous.z, 1.0f);
            D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | second_alpha);
            D3DDevice_SetVertexData4f(0, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
        }
    }
    D3DDevice_End();
    D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    g_4670bc = 1;
    function_16b10((s_render_reset_state *)g_485b48);
    return result;
}
#endif


#include <xtl.h>
#include "geometry_cache.h"
#include "shader_storage.h"
extern byte g_4670bc;
extern byte *g_485a80;
extern long g_4858b8;
struct s_render_reset_state;
struct s_shader_cache;
void function_16b10(s_render_reset_state *);
void function_1c590(s_shader_cache *, long, long);
void function_12fa0(bool, byte const *, real const *, long);
bool function_39780(bool);
void function_1cf80();
bool function_143c0(long, short, short, real);


dword function_1cbe0(long mode, dword index, long slot_index);

/* a real's bits passed by value: the point-scale zeroes go to the device
   straight from the SSE register, as retail stores them */
static __forceinline dword real_bits_391f0(real value)
{
    return *(dword *)&value;
}

// MATCH (M3 lane 6 r263, built on lane 3's 348 form; landed together with the 0x58ee0 and 0x146320 matches): the
// shader slot is set through the existing 0x1cbe0(0, 0, 22); point-scale A and B take a float zero's bits by value
// (retail stores the zero straight from an SSE register); the begin arms test the mode word again (`!= 2`, point arm
// first); the player count is a short; and the geometry call's result is named in a bool ahead of its test. Without
// any one of these pieces the function did not match (the earlier notes, in git history, list each form's score).
// Alone this form drops the matched 0x185be0 and 0x24cf66 in the whole-image link; with the 0x58ee0 and 0x146320
// matches in the same build all of them stay matched (0 lost).
/* draws the weather particles of one state as points or as lines
   (lines from each particle's previous position, faded by two alphas) */
// @retail 0x391f0
bool __stdcall function_391f0(void *state_address)
{
    byte *state = (byte *)state_address;
    bool result = true;
    bool lines = *(short *)(state + 0x6c) == 2;
    bool geometry_ready = function_12de70((s_geometry_block_info *)(state + 0x40), 3);
    if (geometry_ready)
    {
        s_38450_records *records = *(s_38450_records **)(state + 0x68);
        g_4670bc = 1;
        function_16b10((s_render_reset_state *)g_485b48);
        function_1cbe0(0, 0, 22);
        function_12fa0(false, (byte *)&g_485618, g_48568c, g_4858b8);
        result = function_39780(lines);
        if (!lines)
        {
            D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, TRUE);
            D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, TRUE);
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_A, real_bits_391f0(0.0f));
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_B, real_bits_391f0(0.0f));
            real scale = 1.0f;
            D3DDevice_SetRenderState(D3DRS_POINTSCALE_C, *(dword *)&scale);
        }
        dword first_alpha = (dword)(long)(*(real *)(state + 0x70) * 256.0f) << 24;
        dword second_alpha = (dword)(long)(*(real *)(state + 0x74) * 256.0f) << 24;
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        D3DDevice_SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
        D3DDevice_SetRenderState(D3DRS_ALPHAREF, 0);
        D3DDevice_SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
        D3DDevice_SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ZENABLE, 2);
        D3DDevice_SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
        if (!lines) function_143c0(*(long *)(state + 4), 0, 3, 0.0f);
        function_1cf80();
        if (*(short *)(state + 0x6c) != 2)
        {
            D3DDevice::Begin(D3DPT_POINTLIST);
        }
        else
        {
            real width = *(real *)(state + 0x7c);
            D3DDevice_SetRenderState(D3DRS_LINEWIDTH, *(dword *)&width);
            D3DDevice::Begin(D3DPT_LINELIST);
        }
        short players = *(short *)((byte *)g_4e8c20 + 8);
        long divisor = players < 1 ? 1 : players > 4 ? 4 : players;
        long count = records->count / divisor;
        long first = g_485600 * count;
        for (long i = first; i < first + count; ++i)
        {
            s_38450_vertex *vertex = records->vertices + i;
            s_38450_particle *particle = records->particles + i;
            if (!(particle->age > 0.0f)) continue;
            if (!lines)
            {
                D3DDevice_SetVertexDataColor(1, vertex->color);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y,
                    vertex->position.z, vertex->size * 16777215.0f);
            }
            else
            {
                real scale = g_509418;
                point3f previous;
                previous.x = vertex->position.x - (particle->velocity.i * scale) * *(real *)(state + 0x78);
                previous.y = vertex->position.y - (particle->velocity.j * scale) * *(real *)(state + 0x78);
                previous.z = vertex->position.z - (particle->velocity.k * scale) * *(real *)(state + 0x78);
                D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | first_alpha);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, previous.x, previous.y, previous.z, 1.0f);
                D3DDevice_SetVertexDataColor(1, (vertex->color & 0xffffff) | second_alpha);
                D3DDevice_SetVertexData4f(D3DVSDE_VERTEX, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
            }
        }
        D3DDevice_End();
        D3DDevice_SetRenderState(D3DRS_POINTSPRITEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_POINTSCALEENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        D3DDevice_SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        g_4670bc = 1;
        function_16b10((s_render_reset_state *)g_485b48);
    }
    return result;
}
