// @flags /O2 /arch:SSE /Gr
#include "view_context_storage.h"
/* UNKNOWN_033A0B.CPP: vector getters */

#include "unknown_11c920.h"
#include "camera_storage.h"
#include "frame_storage.h"
#include "unknown_0259d0.h"
#include "unknown_033a0b.h"
#include "globals.h"
#include "normalize3d.h"
#include "reset_storage.h"

struct s_33a0b_default
{
	dword unknown0;
	vector3f vector;
};

struct s_dwords3 { dword a, b, c; };

inline PRIVATE void copy_vector(vector3f *dest, vector3f const *src)
{
	s_dwords3 *d = (s_dwords3 *)dest;
	s_dwords3 const *s = (s_dwords3 const *)src;
	d->a = s->a;
	d->b = s->b;
	d->c = s->c;
}

/* two vectors of the view result block g_48597c (include/reset_storage.h), which 0x4a1e0 passes to 0x497a0 to fill:
   its reals 24 to 26 and 28 to 30 (0x4859dc and 0x4859ec, verified at 0x33a0d and 0x33a27, inside 0x48597c's 36) */
#define g_4859dc (*(vector3f *)&g_48597c[24])
#define g_4859ec (*(vector3f *)&g_48597c[28])
s_33a0b_view *g_485a58;
s_33a0b_default *g_4686d4 = (s_33a0b_default *)&g_440a00;

inline PRIVATE real pin_unit(real value)
{
	if (value < 0.0f)
	{
		value = 0.0f;
	}
	else if (value > 1.0f)
	{
		value = 1.0f;
	}
	return value;
}

color3f *unpack_color3f(dword pixel, color3f *color);
real function_33670(long selector);

struct s_4e6950
{
	byte unknown00[0x70];
	real user_values[4];
};
extern s_4e6950 g_4e6950;

// score 0 (was 342): MATCH. The scale coefficients are members of the reset storage aggregate
// (include/reset_storage.h, since andrewnakas's #1591), so the three scaled cases (23, 35, 24)
// read them again after every store through out, as retail does; the aggregate copies and the
// common switch exit stay as they were.
// score 342 (was 342): Retail length recovered; scaled cases still hoist coefficients rather than reload after stores.
// Round 291: Native component loops for case subsets 23/35/23+35/24/23+24/35+24/all:
// 351/351/381/351/381/381/381; all with four global-scale loops 381 (fast control 351).
// Round 300: Existing clamp upper-first branches, independent lower/upper and upper/lower stores,
// lower/upper-first returns, lower/upper-first conditionals and upper-first result exit:
// 390/351/390/351/390/351/390/351 (fast control 351). Original clamp and body restored.
// Round 435: Existing scaler then clamps in cases 23/35/24/all 342/384/343/413;
// case 23 kept, plain 342 at 1756 bytes. Multi-use coefficients in 23/35/24/all
// 351/351/386/386. Original clamp, other cases and all game-call tuples retained.
// Round 443: Native publication then existing scaler in cases 26/28/30/32, paired 26+28/30+32
// and all four 418/414/411/385/416/411/445; retained case-23 scaler from selected input 360.
// All regress; original body restored at retail length, coefficient reload/clamp scheduling
// remains.
// Round 445: Clamp-only component walk after retained scaler 367; symmetric first-product
// lifetimes 342; both 367; symmetric biased-product lifetimes 342; walk/biased 367;
// first/biased 342; all 357; all with forced existing clamp 357. Original body/helper restored.
// Round 451: Existing complete-vector setter for clamped case subsets
// 23/35/23+35/24/23+24/35+24/all, then forced clamp on all: 360/343/337/344/389/388/352/352.
// Five-point form rejected; original publications restored.
// @retail 0x33980
void function_33980(long selector, vector3f *out)
{
	switch (selector)
	{
	case 0:
		out->i = g_485618.forward.i;
		out->j = g_485618.forward.j;
		out->k = g_485618.forward.k;
		break;
	case 3:
	case 4:
	case 21:
	case 22:
	{
		long index;
		switch (selector)
		{
		case 3: index = 0; break;
		case 4: index = 1; break;
		case 21: index = 2; break;
		case 22: index = 3; break;
		default: __assume(0);
		}
		byte *view = (byte *)g_485a58;
		if (view && index >= 0 && index < view[0x74])
			unpack_color3f(((dword *)(view + 0x64))[index], (color3f *)out);
		else *out = (*(vector3f *)g_468710);
		break;
	}
	case 5:
		copy_vector(out, &g_4859dc);
		break;
	case 6:
		copy_vector(out, &g_4859ec);
		break;
	case 14:
	{
		vector3f *vector = !g_485a58 ? &g_4686d4->vector : &g_485a58->vector3c;
		copy_vector(out, vector);
		break;
	}
	case 15:
	{
		vector3f *vector = !g_485a58 ? &g_4686d4->vector : &g_485a58->vector30;
		copy_vector(out, vector);
		break;
	}
	case 16:
	{
		vector3f *vector = !g_485a58 ? &g_4686d4->vector : &g_485a58->vector54;
		copy_vector(out, vector);
		break;
	}
	case 17:
	{
		vector3f *vector = !g_485a58 ? &g_4686d4->vector : &g_485a58->vector48;
		copy_vector(out, vector);
		break;
	}
	case 18:
		copy_vector(out, &g_485768);
		break;
	case 19:
		copy_vector(out, &g_4857ec);
		break;
	case 23:
	{
		vector3f *vector = !g_485a58 ? &g_4686d4->vector : &g_485a58->vector30;
		*out = *vector;
		/* the scale is a member of the reset storage aggregate: it is read again after every store through out */
		out->i = pin_unit(out->i * g_485a6c);
		out->j = pin_unit(out->j * g_485a6c);
		out->k = pin_unit(out->k * g_485a6c);
		break;
	}
	case 35:
	{
		vector3f *vector = !g_485a58 ? &g_4686d4->vector : &g_485a58->vector30;
		*out = *vector;
		/* the scale is a member of the reset storage aggregate: it is read again after every store through out */
		out->i = pin_unit(out->i * g_485a6c * 0.5f);
		out->j = pin_unit(out->j * g_485a6c * 0.5f);
		out->k = pin_unit(out->k * g_485a6c * 0.5f);
		break;
	}
	case 24:
	{
		vector3f *vector = !g_485a58 ? &g_4686d4->vector : &g_485a58->vector10;
		*out = *vector;
		/* the scale is a member of the reset storage aggregate: it is read again after every store through out */
		out->i = pin_unit((g_485a70 + 1.0f) * out->i);
		out->j = pin_unit((g_485a70 + 1.0f) * out->j);
		out->k = pin_unit((g_485a70 + 1.0f) * out->k);
		break;
	}
	case 25:
		copy_vector(out, &g_485768);
		break;
	case 26:
		out->i = g_485774 * g_485768.i;
		out->j = g_485774 * g_485768.j;
		out->k = g_485774 * g_485768.k;
		break;
	case 27:
		copy_vector(out, &g_485780);
		break;
	case 28:
		out->i = g_48578c * g_485780.i;
		out->j = g_48578c * g_485780.j;
		out->k = g_48578c * g_485780.k;
		break;
	case 29:
		copy_vector(out, &g_485798);
		break;
	case 30:
		out->i = g_4857a4 * g_485798.i;
		out->j = g_4857a4 * g_485798.j;
		out->k = g_4857a4 * g_485798.k;
		break;
	case 31:
		copy_vector(out, &g_4857ec);
		break;
	case 32:
		out->i = g_4857f8 * g_4857ec.i;
		out->j = g_4857f8 * g_4857ec.j;
		out->k = g_4857f8 * g_4857ec.k;
		break;
	case 33: copy_vector(out, (vector3f *)(g_4e6950.unknown00 + 0x00)); break;
	case 34: copy_vector(out, (vector3f *)(g_4e6950.unknown00 + 0x0c)); break;
	case 36: copy_vector(out, (vector3f *)(g_4e6950.unknown00 + 0x40)); break;
	case 37: copy_vector(out, (vector3f *)(g_4e6950.unknown00 + 0x4c)); break;
	case 38: copy_vector(out, (vector3f *)(g_4e6950.unknown00 + 0x58)); break;
	case 39: copy_vector(out, (vector3f *)(g_4e6950.unknown00 + 0x64)); break;
	case 40:
	{
		real value = function_33670(*(long *)g_485a58);
		out->i = value;
		out->j = value;
		out->k = value;
		break;
	}
	case 41:
		if (g_4b9f5c != NONE && g_4b9f84 > g_4b9f80)
		{
			real inverse = 1.0f / (g_4b9f84 - g_4b9f80);
			out->i = 0.0f - g_4b9dac.i * inverse;
			out->j = 0.0f - g_4b9dac.j * inverse;
			out->k = 0.0f - g_4b9dac.k * inverse;
		}
		else *out = g_4686d4->vector;
		break;
	default: __assume(0);
	}
}
