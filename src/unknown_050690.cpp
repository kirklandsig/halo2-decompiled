// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_050690.CPP: random seeds drawn from the game's random generator
   (lane D) */

#include "unknown_11c920.h"
#include "globals.h"
#include "impacts.h"
#include "camera_storage.h"
#include "reset_storage.h"
#include "sound_sources.h"
#include "unknown_0259d0.h"
#include "vector_products.h"
#include "slot_handler.h"
#include "unknown_1765e0.h"
#include <xtl.h>
#include <string.h>
#include <math.h>

/* nine random words and two random reals in [0, 1] (0x50 bytes) */
struct s_random_draw
{
	dword words[9];
	real phases[9];
	real reals[2];
};

static inline dword random_draw_next(dword *seed)
{
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return *seed >> 16;
}

static inline real random_draw_real(dword *seed)
{
	return (real)random_draw_next(seed) * (1.f / 65535.f);
}

// @retail 0x50690
void function_50690(s_random_draw *draw)
{
	memset(draw, 0, sizeof(*draw));
	dword *seed = &g_4e7408->seed;
	for (long i = 0; i < 9; i++)
		draw->words[i] = random_draw_next(seed);
	draw->reals[0] = random_draw_real(seed);
	draw->reals[1] = random_draw_real(seed);
}

struct s_random_draw_definition
{
	short unknown00;
	short additional_word_count;
	byte unknown04[12];
	real period;
	byte unknown14[0x90 - 0x14];
	real rates[9];
};

s_random_draw g_4c9828;
bool g_50944d;

static __forceinline void random_draw_advance(real *value, real elapsed)
{
	elapsed += *value;
	*value = elapsed;
}

// @retail 0x507e0
void __stdcall function_507e0(s_random_draw *draw, const s_random_draw_definition *definition, real elapsed)
{
	long count = definition->additional_word_count + 2;
	if (!draw)
	{
		draw = &g_4c9828;
		if (g_50944d)
		{
			function_50690(draw);
			g_50944d = true;
		}
	}
	if (elapsed > 0.f)
	{
		for (long i = 0; i < count; i++)
		{
			if (definition->rates[i] > 0.f)
			{
				draw->phases[i] += definition->rates[i] * elapsed;
				if (draw->phases[i] >= 1.f)
				{
					draw->phases[i] -= (real)floor(draw->phases[i]);
					draw->words[i]++;
				}
			}
		}
		if (definition->period != 0.f)
			draw->reals[0] += elapsed / definition->period;
		random_draw_advance(&draw->reals[1], elapsed);
	}
}

struct s_noise_curve
{
	long size;
	const byte *data;
};

struct s_noise_draw_definition
{
	short unknown00;
	short exponent;
	byte unknown04[0x34 - 4];
	s_noise_curve horizontal_curve;
	s_noise_curve vertical_curve;
	real bias;
	s_noise_curve weight_curve;
	byte unknown50[0xd0 - 0x50];
	word active_levels;
};

struct s_noise_basis
{
	real scale;
	real forward[3];
	real left[3];
	real up[3];
	real origin[3];
};

struct s_noise_pair
{
	real x;
	real y;
};

struct s_noise_point
{
	real position[3];
	real width;
	real amount;
	dword flags;
};

real function_13b390(void const *function, real input, real range);

/* the liquid draw callback (0x508d0): the types it reads; see docs/unknown_0508d0.md */

/* the payload of a queued liquid record (unknown_01cf50.cpp's 0x429a0) */
struct s_liquid_draw_payload
{
	bool type;
	byte opacity;
	byte unknown02[2];
	long a;
	long definition_index;
	long liquid_index;
	point3f position;
	point3f endpoint;
	vector3f first;
	vector3f second;
};

/* a sub-element of a liquid element (0x38 bytes): one strip */
struct s_liquid_strip
{
	byte unknown00[0xc];
	short sequence;
	byte unknown0e[2];
	s_noise_curve amount_curve;
	s_noise_curve colour_curve;
	s_noise_curve index_curve;
	s_noise_curve facing_curve;
	s_noise_curve width_curve;
};

/* an element of a liquid definition (0xec bytes), read here as copies of an arc */
struct s_liquid_arc
{
	byte flags;
	byte unknown01;
	short exponent;
	real length;
	short copies;
	byte unknown0a[2];
	real cone_angle;
	real period;
	byte unknown14[0x20 - 0x14];
	long effect_tag_index;
	byte unknown24[4];
	long bitmap_tag_index;
	byte unknown2c[0xd4 - 0x2c];
	long strip_count;
	s_liquid_strip *strips;
	s_noise_curve amplitude_curve;
	s_noise_curve alpha_curve;
};

struct s_liquid_arc_definition
{
	short unknown00;
	short kind;
	byte unknown04[0x40 - 4];
	real near_distance;
	real far_distance;
	byte unknown48[0x68 - 0x48];
	long arc_count;
	s_liquid_arc *arc_list;
};

/* the collision result of 0x1697c0 (0x5c bytes), as read here */
struct s_liquid_collision
{
	long type;
	real t;
	point3f point;
	dword start_location[2];
	s_location end_location;
	short material;
	byte unknown26[2];
	plane3f plane;
	byte unknown38[0x5c - 0x38];
};

typedef char assert_liquid_strip_size[(sizeof(s_liquid_strip) == 0x38) ? 1 : -1];
typedef char assert_liquid_arc_size[(sizeof(s_liquid_arc) == 0xec) ? 1 : -1];
typedef char assert_liquid_collision_size[(sizeof(s_liquid_collision) == 0x5c) ? 1 : -1];

struct s_render_reset_state;
struct s_collision_result_1697c0;
struct s_tag_data;
struct s_501e0;
extern byte g_46713c;
extern byte g_4670bc;
extern short g_47d8e0;
real function_30bf0(vector3f *v);
void function_16b10(s_render_reset_state *state);
byte *function_c4210(long index, long element_index);
long function_c4250(long index);
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *collision);
void function_1883e0(long tag_index, bool ignore_distance, point3f const *point, c_type_47f957 element_index,
	c_type_47f957 entry_element_index, long index, long variant, long *first_value04, long *second_value04,
	long *first_value, long *second_value, long *first_value0c, long *second_value0c);
dword vector3d_compress(vector3f const *vector);
long function_1895f0(s_sound_position const *position, real scale, long tag_index);
real function_13bb90(s_tag_data const *function, real input, real range);
dword function_13bc00(s_tag_data const *function, real input);
void function_13be80(s_tag_data const *function, real input, color3f *color);
color3f *unpack_color3f(dword pixel, color3f *color);
dword __cdecl pack_color4f(const color4f *color);
bool __stdcall function_4f7e0(long tag, s_501e0 const *points, long count, short bitmap,
	real cosine, real sine, bool segments, bool perspective, bool filtered);
void function_0222d0(D3DRENDERSTATETYPE state, dword value);
long __stdcall function_516d0(bool reduced, dword seed,
	const s_noise_draw_definition *definition, const s_random_draw *draw,
	const s_noise_basis *basis, real amplitude, s_noise_point *points);

/* draws one queued liquid record: up to eight copies of an arc of noise-displaced points
   for each element of the liquid definition, faded by the distance from the
   camera, each arc cut short where it hits something */
// score 560 (was 649): M3 lane 4 r323. Retail expands existing functions here that main wrote out by hand: the
// curve evaluator 0x13bb90 at seven sites (main had a file-local copy of its body), the colour-curve evaluator
// 0x13be80 in the point loop (main tested the curve by hand through a bool) and the colour packer 0x131e50 in the
// point loop (24 bytes of its locals make retail's frame 0x19a4; ours is 0x198c and calls it). Kept this round:
// 0x13bb90 and 0x13be80 called; the two bases typed as the shared transform record; the up copy written in each arm
// of the flag test, as retail has it (written once above the test: 829); the arc end and the three cone steps
// through the shared point-offset helper, the cone reading the forward and left members directly. Other forms
// measured on this body: the cone reading them through the setup's pointer locals 711; no pointer locals at all 724
// (the cross product is then computed i, j, k with each store in place, where retail computes k, j, i and stores at
// the end); only forward as a pointer 752; only up and left 733; the strip sequence parameter of 0x4f7e0 as a long
// 652 (retail pushes it sign-extended; three lines better aligned, three points worse, 0x4f7e0 itself unchanged at
// 317: not kept); the scale stored after the origin copy, same code. On an intermediate body the facing dot through
// the shared dot helper gave 716 against 754, a positional gain only (an SSE sum where retail's is on the x87
// stack): not kept. Still differs: the packer call and what its expansion moves (frame, EBX holding the 0xf0 mask
// constant, which curve address stays in EBP across the point loop); the colour unpack 0x131bb0, which retail calls
// from inside the expanded 0x13be80 and ours expands too; retail tests arc->flags, arc->length and the effect tag
// ahead of the three-word copies that precede them in our source; the collision material word is stored before
// the ray; the facing dot loads the camera vector first; the first cone step multiplies a copy of the length by
// first->i from memory; the squares of the endpoint distance are summed in another order.
// BLOCKED-BY 0x131e50: its declaration is noinline on main because 0x19ca0 and 0x224550 (both matched) expand it
// without that where retail calls it. With the declaration removed this body is 560 at 3694 bytes (main's body:
// 911) and those two lose their match (625 and 598), so the declaration stays; writing 0x19ca0's channel clamps
// through its file's clamp helper does not stop the expansion there.
// M3 lane 13 r218 (fast with 0x507e0, 0x50690, 0x516d0, 0x13bb90 and 0x13be80, all MATCH each run; control 649 at
// 3565/3578 B, +0x1, aligned 137 with registers and slots masked): the material word stored ahead of the ray 649
// (aligned 135), the effect tag read ahead of the fraction and end-point stores 649 (131), both together 649 (129:
// retail's order at both places, no positional gain, so a lead only); the end-point distance with its points swapped
// 649 (137); the facing dot through `payload->first` in place of the `first` pointer 653 (3562 B; the i term's load
// order is a rank question: our first->i load is folded into the payload base, retail's goes through the pointer);
// the `first` pointer declared first in the arc body 649 (same code). Body unchanged.
// M3 lane 4 r325 (H2M_FAST with 0x516d0, 0x507e0, 0x50690, 0x13bb90, 0x131bb0, 0x13be80 and 0x13bc00, all MATCH;
// control 649 at 3565/3578 B, 529 rows aligned with addresses masked). Diagnostic: the packer expanded through a
// file-local always-inline copy of its asm body (the ribbon writer's file keeps such a copy) 560 at 3694 B, 678 rows
// aligned, retail's 0x19a4 frame; a second copy of the helper, a lead only. On it what still differs is mostly slot
// homes, plus the colour unpack 0x131bb0, which ours expands inside the expanded 0x13be80 (27 rows of x87 code) where
// retail calls it, so this body is also BLOCKED-BY 0x131bb0's expansion here (every other caller calls it). Forms on
// main: both crosses through cross3f 672; the arc length read once into a named local for the end point, the cone and
// the kind-1 fraction 640 (3581 B, 564 aligned: the local's cell grows the frame toward retail's; on the expanded
// packer form it gives 886 with 548 aligned, so a positional gain only, not kept); the first-direction pointer declared
// ahead of the arc loop 649 (same code); the facing dot spelled direction-first 649 (same code). Body unchanged.
// M3 lane 13 r220 (fast screen with 0x507e0, 0x50690 and 0x516d0, MATCH each run; control 649 at 3565/3578 B, 391
// rows differ once aligned, nearly all of them stack offsets: retail's homes follow the slot order of a function
// holding inline asm, which the expanded packer brings in). Forms: the copy count clamped by an if 735; the draw
// chosen by a conditional 649 (same code); the arc skip test written as a block around the arc body 649 (same
// code); the point time written `step * k` 649 (same code); the point fields stored through a pointer to the point
// 649 (same code). Body unchanged; still BLOCKED-BY 0x131e50.
// M3 lane AO r15 (fast with 0x507e0, 0x50690, 0x516d0, 0x13bb90 and 0x13be80, MATCH each run; control 649 at
// 3565/3578 B). With stack offsets and addresses masked 527 rows still differ, most of them homes moved by the
// packer's missing locals; the rest is order: retail tests the arc's flag bit ahead of the scale store, loads the arc
// length ahead of the basis copy, and computes the in-loop first cone step j, k, then i (the i term from a copy of
// the length times `first->i` in memory) where ours goes i, j, k. Kept: the collision's material typed as the short
// it is read as (with its pad), cleared as `NONE` in place of a word cast (same code, 649). Forms: the copy clamp as
// `copies < 8 ? copies : 8` 652; the fraction clamp tested `fraction < 0.0f` 649; the strip seed as `j * 256` 649;
// the strip pointer dropped for `arc->strips[m]` at each use 871 (3492 B); the strip draw flag as `== 0` 649; the arc
// skip test as two `if`s 649 (all three the same code); the 0x507e0 call moved into the default draw's arm 790.
// Still BLOCKED-BY 0x131e50.
// M3 lane 8 r304 (H2M_FAST with 0x507e0, 0x50690, 0x516d0 and 0x13be80 MATCH each run; control 649 at 3565/3578 B).
// The allocator ranks the payload's first-direction pointer above the arc in the basis setup (74 against 36), so the
// pointer takes EBX and the arc EBP where retail has them the other way round. Forms: the scale and origin stores moved
// after the flag test 746, into each arm 779 (3597 B); the four pointer locals declared ahead of those stores 649
// (same code); the first-direction pointer declared only at the strip loop, the setup reading `payload->first` 649
// (same code); no first-direction pointer at all 701 (3562 B). Body unchanged; still BLOCKED-BY 0x131e50.
// M3 lane 8 r305 (H2M_FAST with 0x507e0, 0x50690, 0x516d0, 0x13be80 and 0x13bb90, MATCH each run; control 649 at
// 3565/3578 B). Forms: the arc walked by a pointer stepped with the index 773; the strip-invariant opacity product
// named ahead of the strip loop 677 (3595 B); the facing dot computed ahead of the strip loop 639 (3578 B: positional
// only, retail computes it inside the strip loop just before its curve call; not kept); the cone radius as a real 649
// (same code); the point block under `if (count > 1)` in place of the continue 649 (same code). Retail expands the
// packer only here, four loops deep, and calls it at top level in 0x224550 and 0x19ca0. Body unchanged; still
// BLOCKED-BY 0x131e50.
// M3 lane 6 r314 (H2M_FAST with 0x507e0, 0x50690, 0x516d0, 0x13bb90 and 0x13be80, MATCH each run; control 649 at
// 3565/3578 B). Retail's frame is this one plus the packer's 24 bytes of locals, so the stack offsets follow from the
// packer alone. Diagnostics, restored at once: both noinline declarations of the packer dropped 560 (3694 B; 0x19ca0 625
// and 0x224550 598); only the packer's own file's declaration dropped, the same (so the attribute follows the
// declaration each calling file sees); an inline depth of 1 around this function 649 (the same code: 0x131bb0 is still
// expanded inside the expanded 0x13be80). Forms: the colour local declared at function scope 649 (same code); the
// packed colour stored after the width and amount 702 (3536 B, 0x131bb0 still expanded). Still BLOCKED-BY 0x131e50
// and the 0x131bb0 expansion. Body unchanged.
// M3 lane 2 r225 (H2M_FAST, then the fast and plain checks with every retail caller of the packer: 0x176a0, 0x19ca0,
// 0x1ed70, 0x214f0, 0x25e50, 0x26e50, 0x35b90, 0x3a5c0, 0x40890, 0x135ca0, 0x157020, 0x224550 and 0x24cf66, plus
// 0x507e0, 0x50690, 0x516d0, 0x13bb90, 0x13be80, 0x131bb0 and 0x131e50, all MATCH). Kept: the packer's own noinline
// declaration removed, so it expands here as in retail (frame 0x19a4, 3694 B): 560. The two matched callers that
// expanded it without the declaration were each one step hotter than retail at the call: by the call-site rule a
// `for` loop ahead of a site makes the later code hotter and a `while` loop does not, and 0x224550's channel clamp
// loop and 0x19ca0's two remap loops precede their packer calls; with those loops written as `while` loops both call
// it and keep their match (0x224550 alone as a `while`: 0x224550 matches, 0x19ca0 625). The noinline declaration in
// the other file that calls it stays (its two callers there keep calling). This resolves the BLOCKED-BY 0x131e50
// above. What still differs: the colour unpack 0x131bb0, which ours expands inside the expanded 0x13be80 at the
// colour-curve site where retail calls it, and the homes and offsets that follow from it. Diagnostics: one extra test
// around the colour-curve call 496 at retail's 3578 B (the unpack then stays a call), two extra tests 515 (3587 B),
// so that site is one halving hotter than retail's; an empty positive arc test ahead of the arc skip 560. Forms on
// the kept body: the effect-value loop as a `while` 560; the arc skip test as two `if ... continue` 560; 0x13be80's
// curve test as nested ifs with an early return 560 (0x13be80 still matches); the point loop as a `while` 560; the
// copies and strip loops as `while` loops with the point block under `if (count > 1)` 560 (all five the same code).
// BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// The frame is 0x19a4, but unpack_color3f still expands at 0x5147b and the definition spills to +0x3c for
// +0x34. PIN_516D0 on the fade with a positive block or early exit, on the hit fraction or on both 560.
// Positive arc count, valid tag, both nested, nested strip and copy tests, or those tests in a while loop 560.
// Post-tested points 629, copies 794, both 768. Both bounds on the strip loop 711. The rgb member 560,
// a separate color3f sample 632 (frame 0x19b0).
// M3 lane 6 r317 (H2M_FAST with 0x507e0, 0x50690, 0x516d0, 0x13bb90 and 0x13be80, all MATCH each run; control 560
// at 3694 B). Forms: the two flag stores chained in retail's store order (`g_4670bc = g_46713c = true;`) 560 (the
// scorer masks the addresses); the colour curve named once in the strip loop for both of its calls 629 (3671 B, the
// unpack still expanded); the point fields stored through a pointer to the point 560 (same code); the point time
// written `(real)k * step` at its three uses 560 (same code, so more code in the point loop does not stop the
// expansion); 0x13be80 with its arms swapped (the white copy under the negated test, the unpack in the else arm) 560
// (0x13be80, 0x246d80, 0x13bc00 and 0x131bb0 still MATCH, 0x2e9e0 281 as before). Body unchanged.
// M3 lane 2 r227 (reduced-image screen with 0x507e0, 0x50690, 0x516d0, 0x13bb90 and 0x13be80, MATCH each run; control
// 560 at 3694 B). The call sequence differs from retail's only by 0x131bb0 (24 calls against 25). Diagnostic, not kept
// (a test that repeats the `count` test the `continue` already made): the colour-curve call under `if (count > 1)` 286
// at 3580 B (the unpack stays a call; 109 rows differ once aligned, 46 with stack offsets masked: mostly the order of
// the 4-byte homes, retail's fade at +0x28, camera offset at +0x48, definition at +0x34, copy count at +0x24, draw at
// +0x30). Forms: the colour time named ahead of the colour-curve call 560; the colour declared at the strip body's top
// 560; the strip pointer as `arc->strips + m` 560 (the three the same code); the alpha stored ahead of the colour-curve
// call 570. Body unchanged; still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GB r123 (10 untried single-file fast trials with 0x507e0, 0x50690, 0x516d0, 0x13bb90, 0x13be80, 0x131bb0 and
// 0x131e50, all MATCH each run; control 560 at 3694/3578 B, +0x19, fr=0x19a4): calling unpack_color3f directly under
// `if (data && size > 0)` (as in 0x4f010 and 0x157020) 630 (3671 B, fr=0x19a0: proves 0x13be80's parameter cell gives
// retail's 0x19a4 frame, and 0x131bb0 still expands); that with nested `if (data) { if (size > 0) ... }` 681 (3746 B,
// fr=0x19a0); outer `i` loop as `while` 940 (3698 B); all five loops as `while` 956 (3703 B), + direct unpack 934
// (3679 B); `if (count > 1)` wrapping the strip `for` loop 560 (same code); all structured blocks (no early returns or
// continues) with exact fade 560 (same code), with a `ratio` local 896 (3646 B), + direct unpack 879 (3623 B); cone
// steps via `vector3f_add_scaled` 560 (same code). All 10 single-file trials keep 0x131bb0 expanded (24/25 calls).
// Restored diagnostic (`NOT kept: flag`): `/Ob1` on 0x131bb0's file keeps all six functions there MATCH (retail calls
// all six out of line everywhere, including 38 B 0x1318a0 and all 24 callers of 0x131bb0) and drops 0x508d0 to 286
// (3580/3578 B, 843/842 insns; only 83 non-offset diff rows remain, plus the 2-byte `short` vs `long` sequence arg
// to 0x4f7e0 and 4-byte stack-slot order). Body unchanged; still BLOCKED-BY 0x131bb0's expansion.
// M3 lane 16 r268 (H2M_FAST with 0x507e0, 0x50690, 0x516d0, 0x13bb90, 0x13be80, 0x131bb0 and 0x4f7e0 317, the others
// MATCH each run; control 560 at 3694/3578 B). The strip sequence parameter of 0x4f7e0 as a long on main 557 (3692 B,
// retail's movsx push in place of our zero-extending word load; a 3-point gain, not kept). Diagnostic base, restored
// (`/Ob1` on 0x131bb0's file, 286 as in r123): with the long sequence parameter 230 at 3578 B, 53 rows differ once
// aligned with registers and offsets masked. On that base: the scale stored after the origin copy 232; the material
// word stored ahead of the ray 230 (51 rows); the effect tag read ahead of the fraction and end-point stores 230 (47);
// both 230 (45, retail's order at both places, positional only); the copy count clamped ahead of the draw selection
// 244. What still differs there is mostly the order of the 4-byte homes below the transform pair: retail keeps the
// copy count at the same cell as ours, then the fade and the definition, with the to-camera vector and the ray (one
// shared 12-byte cell in both) last, just below the transforms; ours puts that cell first (13 references, density
// above the 4-reference homes), so retail's count for that cell is at most 12. Body unchanged; still BLOCKED-BY
// 0x131bb0's expansion at the colour-curve site.
// M3 lane GC r64 (13 untried compiled fast trials + 1 restored diagnostic with 0x50690, 0x507e0, 0x516d0, 0x131bb0,
// 0x131e50, 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, fr=0x19a4, 24/25 calls):
// scoping `ray` alone inside `else if (arc->flags & 4)` drops `to_camera`/`ray` to retail's `[esp+0x48]` and snaps
// every 4-byte stack slot below `0xc8` verbatim, reaching 520 (3694 B, al=133, mk=89; same 520 when also scoping
// `collision`/`values`/`sound_position` or `bases`/`points`; NOT kept: declaration moved later into a branch is
// match-only, held as a patch). Other forms on main (all keep 0x131bb0 expanded, 24/25 calls): direct component-wise
// subtraction for `to_camera` and `ray` 609 (with scoped ray/collision 578); kind-1 distance via `sqrt(dx*dx + dz*dz +
// dy*dy)` or `sqrt(j*j + (i*i + k*k))` 558 each (-2, under bar); facing dot with `(double)first->i` or all-double
// operands 560 each; `b->i * a->j` inline cross 560; cone passing `&payload->first` 770; cone written as combined or
// 3-step `scale * vector` sums 750 / 782. Restored diagnostic (NOT kept: flag + match-only scoped `ray`/order): `/Ob1`
// on 0x131bb0's file (all 6 functions there + 0x4f010 MATCH, 0x4f7e0 unchanged at 317) + scoped `ray` + `long`
// sequence param on 0x4f7e0 + material/effect order hits 176 at exact 3578/3578 B, first diff +0x1df (al=59, mk=45,
// 25/25 calls: every stack slot in the 0x19a4 frame including `sound_position` `[esp+0xd0]` and the entire tail from
// the `n` loop to `ret 4` match retail verbatim except the 2-insn `facing` dot load order). Body unchanged; still
// BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GC r66 (12 clean single-file untried compiled fast trials + 4 restored `/Ob1` diagnostics with 0x50690,
// 0x507e0, 0x516d0, 0x131bb0, 0x131e50, 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19,
// fr=0x19a4, 24/25 calls, al=376, mk=89; body unchanged): single-file trials (all keep 0x131bb0 expanded, 24/25 calls):
// scale-first point-offset (`t * vector + point`), `a->i * b->j - b->i * a->j` staged cross, `(double)first->i` facing
// dot, a file-local double-dot helper (on `first` or `&payload->first`), `m` loop as `while`, named colour-curve input
// local with `&colour.rgb`, and `const` `payload`/`definition` pointers all tie 560; scale-first offset + `b->i * a->j`
// cross + `(dx*dx + dz*dz) + dy*dy` distance 558 (-2, under keep bar); `j, k, i` point-offset 829 (3710 B); `arc_len`
// local ahead of endpoint copy 789 (3710 B, fr=0x19a8); `j` loop as `while` 727 (3683 B). Restored `/Ob1` diagnostics
// on 0x131bb0's file (`3580/3578 B, 25/25 calls`, NOT kept: flag + match-only scoped `ray`/order): scoped `ray` +
// material/effect order alone 242 (`al=207, mk=48`), + scale-first offset + `b->i * a->j` cross + xzy distance 240,
// + `j, k, i` offset + `first` double-dot 674, + `bases[0].position` before `scale` + `&payload->first` double-dot 235
// (recovers retail's exact `fld [g_4b9dac]; lea eax, [ebp+0x28]; fmul [eax]` facing load order while swapping `j`/`k`).
// Body unchanged; still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GB r132 (13 untried compiled single-file fast trials + 1 pragma diagnostic with 0x50690, 0x507e0, 0x516d0,
// 0x131bb0, 0x131e50, 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, 24/25 calls,
// al=384, mk=124; body unchanged): all 13 trials and `#pragma inline_depth(1)` (560, diagnostic) keep 0x131bb0
// expanded inside 0x13be80 (24/25 calls). Tail `g_46713c = true` inside `if (!g_46713c)`, scoped `sound_position`,
// opacity `(1/255)`-first order, and `alpha *=` compound assignments all tie 560 (identical code); `-sin(angle) *
// radius` 559 (-1, worse aligned 397/137); `(6.2831855f / copies)` grouping 566; existing `cross3f` on 560 606;
// `pack_color4f` after width/amount 747 (3642 B); dropping `effect_tag` local 764; `*up = *first` hoisted above flag
// test 803 (3630 B); `function_507e0` inside draw `else` 843; `if (copies > 8)` clamp 902; fade `range` local 939
// (3678 B). Body unchanged at 560; still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GC r71 (17 untried compiled single-file fast trials across 2 batches with 0x50690, 0x507e0, 0x516d0,
// 0x131bb0, 0x131e50, 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, fr=0x19a4,
// 24/25 calls, al=144, mk=118; body unchanged): all 17 trials keep 0x131bb0 expanded inside 0x13be80 (24/25 calls).
// Cone `-(real)(sin(angle) * radius)` scores 499 at 3694 B (NOT kept: positional only, al=144, mk=118 unchanged;
// fuses `fmul st(1)` + `fstp st(0)` into `fmulp st(1)` where retail keeps both). Other trials: `m`/`k` as `while`,
// cone cos/sin locals, cone temporary point, sibling 0x4f010 fade spelling, and `n` as `do`/`while` all tie 560
// (same code); kind-1 distance via `vector3d_from_points3d` + xzy `sqrt` 558 (-2); `bases[0].position` before `scale`
// 562; `k`-loop amount before width 562; `alpha` op order + double-cast facing on `payload->first` 600; `k`-loop width
// before colour before amount 634 (3684 B); `bases[0].scale` after flag test 646; zero-initialized scoped
// `sound_position` 690; `j`/`m`/`k` as `while` 727 (3683 B); no `first` pointer on 560 738; `switch (definition->kind)`
// 774; `i`/`j`/`m`/`k` as `while` 956 (3703 B). Body unchanged at 560; still BLOCKED-BY 0x131bb0's expansion.
// M3 lane GC r73 (14 untried compiled single-file fast trials with 0x50690, 0x507e0, 0x516d0, 0x131bb0, 0x131e50,
// 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, fr=0x19a4, 24/25 calls, al=133, mk=89;
// body unchanged): all 14 trials keep 0x131bb0 expanded inside 0x13be80 (24/25 calls). Real `s_tag_data` fields on
// `s_liquid_strip`/`s_liquid_arc`, `vector3f_add_scaled` on all four point offsets, `k`-loop `colour_curve` + point
// pointer, `g_4b9dac.i * (double)first->i`, `vector3f const *` camera pointer, positive nested `arc` + `count > 1`
// blocks (2-level or 3-level, keeping top early returns), and pre-increment on all five loops all tie 560 (same code);
// `collision.material = NONE` before ray + `effect_tag` before fraction/endpoint ties 560 (`al=125, mk=81`); `&payload->first`
// on both `point_offset_along_vector` calls 562; `j` alone as `while` 727 (`3683 B`); `kind == 1` two-use `length`
// local 789 (`3710 B, al=131, mk=87`); `short copies`/`j` 872 (`3703 B`); `i` and `j` as `while` 956 (`3703 B`).
// Body unchanged at 560; still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GA r138 (12 untried compiled single-file fast trials with 0x50690, 0x507e0, 0x516d0, 0x131bb0, 0x131e50,
// 0x13bb90 and 0x13be80 all MATCH every run, 0 caveats; control 560 at 3694/3578 B, +0x19, fr=0x19a4, 24/25 calls,
// al=236, mk=90; body unchanged): all 12 trials keep 0x131bb0 expanded inside 0x13be80 (24/25 calls). Hoisting
// `colour.alpha = alpha` ahead of the `k` loop 557 (`3680 B, al=232, mk=92`, -3 under keep bar); component-wise `ray`
// subtraction, separate `g_46713c`/`g_4670bc` stores, ternary `draw` selection, `s_liquid_arc` bitfield flag union,
// and two-use `second_val`/`first_val` locals in the `n` loop all tie 560 (`3694 B`, identical code); `i` `do...while`
// 579 (`3694 B`); component-wise `to_camera` subtraction 609 (`3694 B`); `m` `do...while` 638 (`3678 B`); upper-first
// `fraction` clamp with `const` arc/strip/draw pointers 742 (`3694 B`); `k`-loop width and amount ahead of colour/pack
// 761 (`3677 B`); fade `far_d`/`near_d` multi-use locals 924 (`3662 B`). Body unchanged at 560; still BLOCKED-BY
// 0x131bb0's expansion at the colour-curve site.
// M3 lane GA r140 (14 untried compiled single-file fast trials with 0x50690, 0x507e0, 0x516d0, 0x131bb0, 0x131e50,
// 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, fr=0x19a4, 24/25 calls, al=133, mk=89;
// body unchanged): all 14 trials keep 0x131bb0 expanded inside 0x13be80 (or outline the loop body). `real radius` on
// the 560 body scores 561 (`3694 B, al=129, mk=84`); `memcpy` for `bases[1]`, commuted `radius`-first trig with
// `angle +=`, a file-local inline colour-curve helper, a file-local staged cross with `b`-first subtractions plus
// `memcpy`, and `fade` `if/else if/else` with an inner return all tie 560 (`3694 B`, identical code); `k != count`
// (`al=135, mk=91`) and all four `!=` loops (`al=141, mk=97`) tie 560 (still 24/25 calls); direct all-double
// `payload->first` facing dot 600; kind-1 distance ahead of endpoint copy 717 (`3661 B`); nested `arc->effect_tag_index`
// without local 764; dropping `up`/`left`/`forward` pointer locals on 560 865 (`3678 B`); plain `static inline`
// point-loop and strip-loop body helpers stay out of line at 1315 (`3038 B`) and 1796 (`2585 B`). Body unchanged at
// 560; still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GA r142 (15 untried compiled single-file fast trials with 0x50690, 0x507e0, 0x516d0, 0x131bb0, 0x131e50,
// 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, fr=0x19a4, 24/25 calls, al=376, mk=88;
// body unchanged): all 15 trials keep 0x131bb0 expanded inside 0x13be80 (or outline the new helper). `0.0001f >
// function_30bf0(forward)`, two-use `two_pi` with `angle +=`, `arc->length * tan(arc->cone_angle)`, `angle +=` alone,
// a 4-use `hit_point` pointer local, and `step * (real)k` all tie 560 (`3694 B`, identical code); `fade <= 0.0f` 561;
// `bases[0].position` before `scale` 562; direct `payload->first` facing dot with leading `(double)` cast 598;
// `dot3f(&g_4b9dac, first)` 659 (`3726 B`); hoisting `base_alpha` and `facing` ahead of the `m` loop 704 (`3727 B`);
// 3-use `liquid_index` local 725; `denom = far_distance - near_distance` 939 (`3678 B`); plain `inline` impact-loop
// and basis-setup helpers stay out of line at 737 (`3436 B`) and 1160 (`3230 B`). Body unchanged at 560; still
// BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GC r83 (12 compiled untried single-file fast trials with 0x50690, 0x507e0, 0x516d0, 0x131bb0, 0x131e50,
// 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, fr=0x19a4, 24/25 calls; body
// unchanged): all 12 trials keep 0x131bb0 expanded inside 0x13be80 (24/25 calls). Existing `vector3d_from_points3d` +
// `basis_dot_xzy` in `kind == 1` distance (23 insns changed), `n`-loop two-use `effect_index`/`sound_index` locals,
// cone `sin(angle) * -radius`, `TEST_FIELD_BIT` on `arc->flags` bits 0/2/3, and `(real)payload->opacity * (1/255)`-
// first alpha all tie 560 (`3694 B`); unsigned `dword n` loop 561 (`3694 B`); `bases[0].up` in facing dot 659
// (`3699 B`); `&bases[1].position` self-offset before `j` loop 738 (`3694 B`); `function_13bb90` inside
// `function_13be80` 786 (`3805 B, fr=0x19a8`); `&bases[0].up` in both `point_offset_along_vector` calls 853
// (`3646 B`); `c_type_47f957 material` in `s_liquid_collision` 950 (`3710 B`); multi-use `arc_count` local 974
// (`3694 B, fr=0x19a8`). Body unchanged at 560; still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane GB r148 (13 untried compiled single-file fast trials with 0x50690, 0x507e0, 0x516d0, 0x131bb0,
// 0x131e50, 0x13bb90 and 0x13be80 all MATCH every run; control 560 at 3694/3578 B, +0x19, fr=0x19a4, 24/25
// calls, al=133, mk=89; body unchanged): all 13 trials keep 0x131bb0 expanded inside 0x13be80 (24/25 calls).
// `definition->near_distance < definition->far_distance`, explicit `!= 0`/`== 0` on `arc->flags` bits 0/2/3,
// kind-1 `end_pos` pointer, nested `if (effect_tag != NONE)` collision guard, `0.0001f < function_30bf0(&ray)`,
// and fade-first `alpha` with `draw->reals[1] + (real)m` all tie 560 (`3694 B`, identical code); cone `cos_r`/
// `sin_r` real locals ties 560 (`al=132, mk=87`); facing dot in `k, j, i` order 559 (`3694 B, al=135, mk=91`,
// -1 under bar); `base0`/`base1` pointers 665 (`3678 B`); all four outer/inner loops as `do...while` 714
// (`3643 B`, still `24/25` calls); 2-use cone `cone_length` local 786 (`3710 B, fr=0x19a8`); 2-use `strip_count`
// local 836 (`3695 B, fr=0x19a8`); and dropping `up`/`left` pointers on the 560 base 874 (`3694 B`). Body
// unchanged at 560; still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// M3 lane 6 r322 (H2M_FAST with 0x507e0, 0x50690, 0x516d0, 0x13bb90, 0x13be80, 0x131bb0 and 0x131e50, all MATCH
// each run; control 560 at 3694/3578 B, +0x19). Forms: the copy clamp as `copies = arc->copies; if (copies > 8)
// copies = 8;` 902; the kind test as `kind != 1` with the hit test nested and the endpoint arm under `else` 598; the
// draw defaulted to the shared draw and overridden under the liquid test 608; the facing products with the point's
// component first 560 (same code); the kind-1 length test as `0.0f < arc->length` 560 (same code). Body unchanged;
// still BLOCKED-BY 0x131bb0's expansion at the colour-curve site.
// andrewnakas lane FK (full builds against upstream f05948587, 12616 matched in our image, nothing lost in any trial
// below): the 0x131bb0 blocker lifts with `/Ob1` on src/unknown_1317a0.cpp (its `@flags` line). Retail calls 0x131bb0 at
// all 24 callers; without /Ob1 ours expands it only at this hot colour-curve site (same pattern for 0x1fdd90@0x298370,
// 0x1fe0e0@0x1fc7e0, 0x11bed0@0x21a100, 0x5b080@0x71730, 0x28fa60@0x262ba0, 0x106030@0xcd7b0, 0xccd20@0x14f820). With
// that flag alone 560 -> 286 (3580/3578 B); every other function in our image unchanged. On top: 0x4f7e0's `bitmap`
// parameter `long` (retail pushes it with `movsx`; 0x4f7e0 stays 317, 0x4f010 still matches) 230; plus the GC r64 form
// (`vector3f ray` declared in the `flags & 4` arm, `collision.material = NONE` before the ray subtraction,
// `effect_tag` read before the fraction/end-point stores) 176; plus both `cross3f_staged` calls taking
// `&bases[0].left` as second argument 174 at retail size 3578 B, frame and every stack home as retail. Left at 174
// (order/rank rows only): retail tests `arc->flags & 1` before the `bases[0].scale` store; `left.i*up.j` operand order
// inside the shared `cross3f_staged` (both arms); `arc->length` loaded before the `bases[1] = bases[0]` copy; each cone
// step keeps one component in memory (step 1 j,k,i with i = length * [payload+0x28]); kind-1 `length > 0` compare ahead
// of the end-point copy; facing dot loads `g_4b9dac.i` first. Tried on 174 (reduced image with the flag; reduced = full
// at 286/176): `&payload->first` cone step 1 598 (gives retail's j,k,i order but forms `payload+0x28` early), both
// offset calls through it 178, scale after the position copy 178, `left` before `up` in arm 1 195, `bases[0].up =
// *first` both arms 219, facing dot through `payload->first` 220, one-use `length` 727 / `own_left` 778 locals, all
// cross arguments as `&bases[0].x` 742, first cross argument `&bases[0].up` 713. /Ob1 on unit_object_type.cpp +
// weapons.cpp (for 0x14f820 / 0xcd7b0) loses 42. The flag is match-only, so nothing is applied here.
// Lane FM on 174 (full build 165, nothing lost): `vector3f const *first = &payload->first;` at the top of the j-loop
// body, both arms `*up = payload->first;`, both `point_offset_along_vector` calls through `&payload->first` (retail's
// ebp CSE and `[eax+0x28]` load) give retail's whole facing dot (`g_4b9dac.i` first). Left at 165: `left.i*up.j` in the
// shared `cross3f_staged` (needs `left.i`'s id right after the late `up` fields; no caller spelling found), cone-step
// operand ranks, and `arc->` reads ahead of the stack stores (`const` arc/definition: same code). Without the flag the
// colour-curve site of 0x13be80 expands 0x131bb0 (cost 87, freq 3.777, final 65 < 71); retail has no extra test around
// that call inside the `k` loop, so a missing guard, if any, sits above it.
// Lane FS on 165 (full build 149, nothing lost): both arms `cross3f_staged(up, &bases[0].left, &bases[0].forward)`
// (cone step 2 then reads forward.i from memory as retail) and cone step 1 back on `first` (retail's j,k,i order with
// `mulss [eax+0x28]`). Other cross twins (`cross3f`, `particle_cross_product3d`) store i before computing j: 211; staged
// twins give the same code. Left at 149: flags&1 test and `arc->length` ahead of the stores, cross k `left.i*up.j`
// (left.k would need a chunk-3 id), cone steps 1-3 ranks/schedule, kind-1 compare order and dx2+dz2+dy2 sum.
// M3 lane 2 r232 (fast screen with 0x50690, 0x507e0, 0x516d0, 0x13be80 and 0x131bb0, MATCH each run; control 560 at
// 3694/3578 B): every form keeps 0x131bb0 expanded at the colour-curve site. The point-count skip as `if (count < 2)
// continue;` 561; the point time as `step * (real)k` 560 (same code); `colour.alpha = alpha;` stored ahead of the
// colour-curve call 570; the width and amount curves evaluated ahead of the colour 761 (3677 B); the index and
// facing factors as `alpha *= ...` 560 (same code). Body unchanged; still BLOCKED-BY 0x131bb0's expansion at the
// colour-curve site.
// @retail 0x508d0
void __stdcall function_508d0(void *payload_data)
{
	s_liquid_draw_payload *payload = (s_liquid_draw_payload *)payload_data;
	if (payload->definition_index == NONE)
		return;
	s_liquid_arc_definition *definition =
		(s_liquid_arc_definition *)g_4e3b44[payload->definition_index & 0xffff].bytes;
	if (definition->arc_count <= 0)
		return;

	vector3f to_camera;
	real fade = 1.0f;
	vector3d_from_points3d(&payload->position, &g_4b9da0, &to_camera);
	real distance = function_30bf0(&to_camera);
	if (definition->far_distance > definition->near_distance)
	{
		if (0.0f > (definition->far_distance - distance) / (definition->far_distance - definition->near_distance))
			return;
		if ((definition->far_distance - distance) / (definition->far_distance - definition->near_distance) > 1.0f)
			fade = 1.0f;
		else
		{
			fade = (definition->far_distance - distance) / (definition->far_distance - definition->near_distance);
			if (!(fade > 0.0f))
				return;
		}
	}

	g_46713c = g_4670bc = true;
	function_16b10((s_render_reset_state *)g_485b48);

	transform4x3f bases[2];
	s_noise_point points[257];
	s_liquid_collision collision;
	s_sound_position sound_position;
	long first_values[3];
	long second_values[3];
	vector3f ray;

	for (long i = 0; i < definition->arc_count; i++)
	{
		s_liquid_arc *arc = &definition->arc_list[i];
		if (arc->strip_count <= 0 || arc->copies <= 0)
			continue;
		s_random_draw *draw;
		if (payload->liquid_index != NONE)
			draw = (s_random_draw *)function_c4210(payload->liquid_index, i);
		else
			draw = &g_4c9828;
		long copies = arc->copies > 8 ? 8 : arc->copies;
		if (payload->liquid_index == NONE)
			function_507e0(NULL, (const s_random_draw_definition *)arc, 1.0f / 30.0f);

		bases[0].scale = 1.0f;
		bases[0].position = payload->position;
		vector3f *up = &bases[0].up;
		vector3f *left = &bases[0].left;
		vector3f *forward = &bases[0].forward;
		vector3f const *first = &payload->first;
		if (arc->flags & 1)
		{
			*up = *first;
			*left = payload->second;
			cross3f_staged(up, left, forward);
		}
		else
		{
			*up = *first;
			*left = *g_4687b0;
			cross3f_staged(up, left, forward);
			if (function_30bf0(forward) < 0.0001f)
			{
				*forward = *g_4687a4;
				*left = *g_4687a4;
			}
		}
		bases[1] = bases[0];
		point_offset_along_vector(&bases[0].position, first, arc->length, &bases[1].position);

		for (long j = 0; j < copies; j++)
		{
			real fraction = 1.0f;
			if (arc->cone_angle != 0.0f)
			{
				real angle = (real)j * 6.2831855f / (real)copies;
				if (arc->period != 0.0f)
					angle = draw->reals[0] * 6.2831855f + angle;
				double radius = tan(arc->cone_angle) * arc->length;
				point_offset_along_vector(&bases[0].position, first, arc->length, &bases[1].position);
				point_offset_along_vector(&bases[1].position, &bases[0].forward, (real)(cos(angle) * radius), &bases[1].position);
				point_offset_along_vector(&bases[1].position, &bases[0].left, (real)(-(sin(angle) * radius)), &bases[1].position);
			}
			if (definition->kind == 1)
			{
				bases[1].position = payload->endpoint;
				if (arc->length > 0.0f)
					fraction = distance3d(&bases[0].position, &bases[1].position) / arc->length;
			}
			else if (arc->flags & 4)
			{
				vector3d_from_points3d(&bases[0].position, &bases[1].position, &ray);
				collision.material = NONE;
				if (function_1697c0(0x680000d, &bases[0].position, &ray,
					function_c4250(payload->liquid_index), NONE, (s_collision_result_1697c0 *)&collision))
				{
					fraction = collision.t;
					bases[1].position = collision.point;
					long effect_tag = arc->effect_tag_index;
					if (effect_tag != NONE && function_30bf0(&ray) > 0.0001f)
					{
						function_1883e0(effect_tag, false, &collision.point, c_type_47f957(g_47d8e0),
							c_type_47f957(collision.material), 15, 0, &first_values[0], &second_values[0],
							&first_values[1], &second_values[1], &first_values[2], &second_values[2]);
						for (long n = 0; n < 3; n++)
						{
							if (second_values[n] != NONE)
								function_1765e0(&collision.point, &ray, &collision.plane.n, second_values[n], 0, 0);
							if (first_values[n] != NONE)
							{
								memset(&sound_position, 0, sizeof(sound_position));
								sound_position.position = collision.point;
								sound_position.compressed_forward = vector3d_compress(&ray);
								sound_position.velocity = *g_4687a4;
								sound_position.location = collision.end_location;
								function_1895f0(&sound_position, 1.0f, first_values[n]);
							}
						}
					}
				}
			}
			if (0.0f > fraction)
				fraction = 0.0f;
			else if (fraction > 1.0f)
				fraction = 1.0f;

			real amplitude = function_13bb90((s_tag_data const *)&arc->amplitude_curve, fraction, 0.0f);
			real alpha_scale = function_13bb90((s_tag_data const *)&arc->alpha_curve, fraction, 0.0f);
			long count = function_516d0(payload->type, j << 8, (const s_noise_draw_definition *)arc,
				draw, (const s_noise_basis *)bases, amplitude, points);
			if (count <= 1)
				continue;
			real step = 1.0f / (real)(count - 1);
			for (long m = 0; m < arc->strip_count; m++)
			{
				s_liquid_strip *strip = &arc->strips[m];
				real alpha = (real)payload->opacity * alpha_scale * fade * (1.0f / 255.0f);
				alpha = function_13bb90((s_tag_data const *)&strip->index_curve, (real)m + draw->reals[1], 0.0f) * alpha;
				real facing = (real)fabs((double)g_4b9dac.i * first->i + g_4b9dac.j * first->j +
					g_4b9dac.k * first->k);
				alpha = function_13bb90((s_tag_data const *)&strip->facing_curve, facing, 0.0f) * alpha;
				for (long k = 0; k < count; k++)
				{
					real t = (real)k * step;
					color4f colour;
					function_13be80((s_tag_data const *)&strip->colour_curve,
						function_13b390(&strip->colour_curve, t, 0.0f), (color3f *)&colour.red);
					colour.alpha = alpha;
					points[k].flags = pack_color4f(&colour);
					points[k].width = function_13bb90((s_tag_data const *)&strip->width_curve, t, 0.0f);
					points[k].amount = function_13bb90((s_tag_data const *)&strip->amount_curve, t, 0.0f);
				}
				function_4f7e0(arc->bitmap_tag_index, (s_501e0 const *)points, count, strip->sequence,
					1.0f, 0.0f, true, !(arc->flags & 8), false);
			}
		}
	}

	if (!g_46713c)
		function_0222d0(D3DRS_SAMPLEALPHA, 0);
	g_46713c = true;
}

#define MIN_516D0(a, b) ((a) > (b) ? (b) : (a))
#define FLOOR_516D0(a, b) ((a) < (b) ? (b) : (a))
#define PIN_516D0(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))

/* builds a multi-octave displaced point strip between two basis endpoints */
// @retail 0x516d0
long __stdcall function_516d0(bool reduced, dword seed,
	const s_noise_draw_definition *definition, const s_random_draw *draw,
	const s_noise_basis *basis, real amplitude, s_noise_point *points)
{
	long exponent = reduced ? FLOOR_516D0(definition->exponent - 2, 0) : definition->exponent;
	long count = (4 << exponent) + 1;
	long level_count = exponent + 2;
	real inverse_count = 1.0f / (real)(count - 1);
	s_noise_pair noise[257];
	s_noise_pair sums[257];
	real weights[257];
	memset(sums, 0, sizeof(sums));
	memset(weights, 0, sizeof(weights));
	for (long level = 0; level < level_count; level++)
	{
		if (!(definition->active_levels & (1 << level)))
			continue;
		real phase = draw->phases[level];
		long stride = (count - 1) >> level;
		dword base_seed = draw->words[level] + level * 3;
		const real coeffs[3][3] = {
			{ 0.5f, -1.0f, 0.5f },
			{ -1.0f, 1.0f, 0.5f },
			{ 0.5f, 0.0f, 0.0f }
		};
		real factors[3];
		for (long k = 0; k < 3; k++)
			factors[k] = coeffs[k][0] * ((phase - 0.0f) * (phase - 0.0f)) + coeffs[k][1] * phase + coeffs[k][2];
		dword level_seed = base_seed + seed;
		dword state = level_seed;
		long i;
		for (i = 0; i < count; i += stride)
		{
			noise[i].x = function_259d0(&state, NULL, 0, -1.0f, 1.0f) * factors[0];
			noise[i].y = function_259d0(&state, NULL, 0, -1.0f, 1.0f) * factors[0];
		}
		state = level_seed + 1;
		for (i = 0; i < count; i += stride)
		{
			noise[i].x += function_259d0(&state, NULL, 0, -1.0f, 1.0f) * factors[1];
			noise[i].y += function_259d0(&state, NULL, 0, -1.0f, 1.0f) * factors[1];
		}
		state = level_seed + 2;
		for (i = 0; i < count; i += stride)
		{
			noise[i].x += function_259d0(&state, NULL, 0, -1.0f, 1.0f) * factors[2];
			noise[i].y += function_259d0(&state, NULL, 0, -1.0f, 1.0f) * factors[2];
		}
		if (stride > 1)
		{
			real inverse_stride = 1.0f / (real)stride;
			for (i = stride / 2; i < count; i += stride)
			{
				noise[i].x = (noise[i + stride / 2].x + noise[i - stride / 2].x) * 0.5f;
				noise[i].y = (noise[i + stride / 2].y + noise[i - stride / 2].y) * 0.5f;
			}
			if (stride > 2)
			{
				real wx[3];
				real wy[3];
				wx[0] = noise[0].x;
				wx[1] = noise[0].x;
				wx[2] = noise[0].x;
				wy[0] = noise[0].y;
				wy[1] = noise[0].y;
				wy[2] = noise[0].y;
				for (i = 0; i < count; i += stride)
				{
					long right_index = MIN_516D0(i + stride / 2, count - 1);
					wx[0] = wx[2];
					wy[0] = wy[2];
					wx[1] = noise[i].x;
					wy[1] = noise[i].y;
					wx[2] = noise[right_index].x;
					wy[2] = noise[right_index].y;
					for (long j = 0; j < stride; j++)
					{
						long index = i - stride / 2 + j;
						if (PIN_516D0(index, 0, count - 1) != index)
							continue;
						real remaining = 1.0f - (real)j * inverse_stride;
						real fraction = (real)j * inverse_stride;
						real start = (1.0f - (real)j * inverse_stride) * (1.0f - (real)j * inverse_stride);
						real middle = fraction * remaining * 2.0f;
						real end = fraction * fraction;
						noise[index].x = end * wx[2] + middle * wx[1] + start * wx[0];
						noise[index].y = end * wy[2] + middle * wy[1] + start * wy[0];
					}
				}
			}
		}
		for (i = 0; i < count; i++)
		{
			real value = function_13bb90((s_tag_data const *)&definition->weight_curve, (real)i * inverse_count, 0.0f);
			real weight = (real)pow(2.0, -(double)((1.0f - value) * (real)level));
			sums[i].x += weight * noise[i].x;
			sums[i].y += weight * noise[i].y;
			weights[i] += weight;
		}
	}
	long i;
	for (i = 0; i < count; i++)
	{
		if (weights[i] > 0.0f)
		{
			real inverse_weight = 1.0f / weights[i];
			sums[i].x *= inverse_weight;
			sums[i].y *= inverse_weight;
		}
		else
		{
			sums[i].x = 0.0f;
			sums[i].y = 0.0f;
		}
	}
	vector3f delta;
	vector3d_from_points3d((point3f const *)basis[0].origin, (point3f const *)basis[1].origin, &delta);
	for (i = 0; i < count; i++)
	{
		real fraction = (real)i * inverse_count;
		s_noise_pair const *sum = &sums[i];
		real horizontal = sum->x;
		real vertical = sum->y;
		if (definition->bias != 1.0f)
		{
			vertical = ((definition->bias + 1.0f) * 0.5f + vertical * ((1.0f - definition->bias) * 0.25f)) * vertical + (1.0f - definition->bias) * 0.25f;
		}
		vector3f_add_scaled((vector3f const *)basis[0].origin, &delta, fraction, (vector3f *)points[i].position);
		vector3f_add_scaled((vector3f const *)points[i].position, (vector3f const *)basis[0].forward,
			function_13bb90((s_tag_data const *)&definition->horizontal_curve, fraction, 0.0f) * horizontal * amplitude,
			(vector3f *)points[i].position);
		real vertical_scale = function_13bb90((s_tag_data const *)&definition->vertical_curve, fraction, 0.0f) * vertical * amplitude;
		vector3f_add_scaled((vector3f const *)points[i].position, (vector3f const *)basis[0].left, vertical_scale,
			(vector3f *)points[i].position);
		points[i].width = 1.0f;
		points[i].amount = 1.0f;
		points[i].flags = 0;
	}
	return count;
}
