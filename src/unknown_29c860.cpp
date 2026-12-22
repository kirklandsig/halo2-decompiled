#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "unknown_2c0d00.h"
#include "unknown_11cc90.h"
#include "path.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

real function_30bf0(vector3f *arg_0);
real function_11cc90(vector2f const *a, vector2f const *b);

struct s_29c860
{
	byte field_0[0x30];
	real field_30;
	real field_34;
	real field_38;
};

__forceinline real function_29c8b1(real arg_0)
{
	if (-1.0f > arg_0)
		return -1.0f;
	return arg_0 > 1.0f ? 1.0f : arg_0;
}

__forceinline void function_29c9ee(vector3f const *arg_0, vector3f const *arg_1, real arg_2, vector3f *arg_3)
{
	vector3f const *local_4 = arg_1;
	real local_0 = (real)sin(arg_2);
	real local_1 = (real)cos(arg_2);
	real local_2 = (local_4->i * arg_0->i + arg_0->j * arg_1->j + arg_1->k * arg_0->k) * (1.0f - local_1);
	vector3f local_3;
	local_3.j = local_4->i * arg_0->k - arg_1->k * arg_0->i;
	local_3.k = arg_0->i * arg_1->j - local_4->i * arg_0->j;
	arg_3->i = local_4->i * local_2 + local_1 * arg_0->i - (arg_1->k * arg_0->j - arg_1->j * arg_0->k) * local_0;
	arg_3->j = local_1 * arg_0->j + local_2 * arg_1->j - local_3.j * local_0;
	arg_3->k = arg_1->k * local_2 + local_1 * arg_0->k - local_3.k * local_0;
}

// @retail 0x29c860
void function_29c860(long arg_0, long arg_1, real arg_4, point2f const *arg_2,
	point2f const *arg_3, vector3f *arg_5)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_29c860 const *local_1 = (s_29c860 const *)function_1e5450(arg_0, *(long *)object_get(arg_1));
	real local_3 = function_11cc90((vector2f const *)arg_2, (vector2f const *)arg_3);
	local_3 += arg_4;
	if (local_1->field_38 > 0.0f)
		local_3 *= local_1->field_38;
	real local_4 = local_1->field_30 > 0.0f ? local_1->field_30 * 0.01745329238474369f : 1.5707963705062866f;
	if (-local_4 > local_3)
		local_3 = -local_4;
	else if (local_3 > local_4)
		local_3 = local_4;
	arg_4 = local_3 - *(real *)((byte *)local_0 + 0x654);
	local_4 = 6.2831854820251465f;
	if (local_1->field_34 > 0.0f)
		local_4 = local_1->field_34 * 0.01745329238474369f;
	if (-local_4 > arg_4)
		arg_4 = -local_4;
	else if (arg_4 > local_4)
		arg_4 = local_4;
	arg_4 += *(real *)((byte *)local_0 + 0x654);
	vector3f local_7;
	vector3f local_8 = { arg_2->x, arg_2->y, 0.0f };
	function_29c9ee(&local_8, g_4687b0, arg_4, &local_7);
	*(real *)((byte *)local_0 + 0x65c) = arg_4;
	*arg_5 = local_7;
}

// @retail 0x29cb10
void function_29cb10(long arg_0, long arg_1, point2f const *arg_2, vector3f *arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	vector3f local_1;
	if (*(bool *)((byte *)local_0 + 0x5d1))
	{
		local_1 = *(vector3f *)((byte *)local_0 + 0x5f8);
		local_1.k = 0.0f;
		if (function_30bf0(&local_1) != 0.0f)
			goto local_2;
	}
	local_1 = *(vector3f *)((byte *)local_0 + 0x290);
local_2:
	function_29c860(arg_0, arg_1, 0.0f, arg_2, (point2f *)&local_1, arg_3);
}

struct s_298c30;
struct s_29946c;
struct s_298c46
{
	byte field_0;
	bool field_1;
	byte field_2[2];
	real field_4;
	real field_8;
	point2f field_c;
	byte field_14[4];
	short field_18;
	byte field_1a[0xe];
};

point3f *function_b9dd0(long arg_0, point3f *arg_1);
void function_26c180(long arg_0);
bool function_1f9760(long arg_0, long arg_1, point3f const *arg_2, real arg_3,
	bool *arg_4, bool *arg_5, vector3f *arg_6);
bool function_1f9240(long arg_0, s_path_settings *arg_1);
void obstacle_list_group(s_obstacle_list *arg_0, real arg_1);
void __stdcall function_2c0d60(vector3f const *arg_0, long arg_1, byte arg_2, s_path_settings const *arg_3,
	s_obstacle_list *arg_4, s_obstacle_list *arg_5, point3f const *arg_6, real arg_7, vector3f const *arg_8,
	long arg_9, long arg_10);
real function_1f99d0(long arg_0, long arg_1, short arg_2, point2f const *arg_3,
	point2f const *arg_4, point2f const *arg_5, s_obstacle_list const *arg_6);
real function_1f9e70(long arg_0, long arg_1, point2f const *arg_2, vector2f const *arg_3,
	vector2f const *arg_4, vector2f const *arg_5, vector2f const *arg_6, real arg_7, bool arg_8);
real function_11cd20(vector2f const *arg_0, vector2f const *arg_1);
bool function_299460(long arg_0, s_298c46 *arg_1, s_298c30 const *arg_2,
	point3f const *arg_3, vector3f const *arg_4, vector3f const *arg_5,
	real arg_6, s_29946c const *arg_7);

void function_1e4260(long arg_0);
void function_1e4290(long arg_0, bool arg_1);

/* the planar vector expressed against a forward direction and the left direction perpendicular to it */
__forceinline void planar_vector_in_forward_frame(vector3f const *vector, vector3f const *forward, vector3f *result)
{
	real vector_i = vector->i;
	real vector_j = vector->j;
	real forward_i = forward->i;
	real forward_j = forward->j;
	vector2f left = { -forward_j, forward_i };
	result->i = vector_j * forward_j + vector_i * forward_i;
	result->j = left.i * vector_i + vector_j * left.j;
	result->k = 0.0f;
}

__forceinline real function_29cc7e(vector3f *arg_0)
{
	arg_0->k = 0.0f;
	return normalize3d(arg_0);
}

// score 115 (was 136): both normalizations and the first rotation match. First +0x25f, the forward
// copy precedes the left stores. The +0x44 load follows the facing dot. The side test subtracts
// the forward j product instead of adding the stored left i product. The second rotation, path
// setup and tail differ. EBX carries the actor offset instead of two reloads at the setters.
// At 146 (was 162) the left and avoidance vectors swapped +0x78 and +0x84, shortening the branch at +0xab by six bytes.
// Earlier 162 (was 352, m3 lane 5 r319). Earlier 352 (was 378; m3 lane 13 r225: frame 0x5b4 as retail). Earlier 378 (was 378; m3 lane 2 r141 unchanged): earlier 393; the extra frame word (0x5b8 against 0x5b4) is the side test's `local_9.i * local_13.i`
// CSE'd with the 0.9 block's `local_9.i * left_i`: the left vector's store is forwarded to the side test (likely because LTCG
// sees our 0x299460 leave its sixth parameter alone; round 148's no-LTCG probe gives retail's frame), where retail reads the
// left vector's home (+0x84) and keeps only
// local_25 (+0x60) for the 0.9 block. Retail stores the one negation to both left_i (+0x54) and the vector (+0x84); with the
// temp gone the vectors would sit in retail's +0x78/+0x84 (ours +0x7c/+0x88). 0x299460 (629, src/unknown_298c30.cpp,
// avoid-listed this round) is the likely lever: BLOCKED-BY 0x299460 (untested). Round 170 (m3 lane 5; T1 plain, the rest fast, file-mates
// matched): local_10 through the existing magnitude3d 378 (same code; retail's block is 0x24590's); the 0.9 block's
// `local_9.i * local_13.i` 378; `real const left_i` 378; `vector3f const local_13` 378; local_25 as `local_9.j * local_13.j`
// 378 (same code each, aligned 107, masked 30). Left besides the frame: the second normalize's j product, the steering
// block's left_i load, the early 0x44 load, and the tail, where retail reloads the actor offset from +0x64 at both setters
// and pops before the last one (ours keeps it in EBX).
// Earlier 393 (was 393): the steering block's loads and product order differ (it now loads i, j first); the left vector and the avoidance
// 393 earlier; the steering block's loads and product order differ (it now loads i, j first); the left vector and the avoidance
// 378, 393 earlier; the steering block's loads and product order differ (it now loads i, j first); the left vector and the avoidance
// vector swap their 12-byte slots; the 0x5d0 flag store now matches; the early 0x44 load and the local_16 dot's x87 order differ.
// 393 before m3 lane 13 r75. The left vector is built from the named left_i (`{left_i, local_8.i, 0.0f}`): 393 -> 378 plain at retail's 2825
// bytes, but mostly positional: the compiler now propagates left_i into the side test and shares its product with the 0.9 block (a new
// temp, frame 0x5b8 against retail's 0x5b4; masked aligned 53 -> 107, with stack offsets masked 44 -> 49), while retail reads the left
// vector's home there. The avoidance vector, local_7 and the left vector now sit in retail's order, 4 bytes high. Undo it when working on
// the frame. M3 lane 13 r75 (fast): on the 393 form, left_i as `0.0f - local_8.j` 393, normalize_inline inside 0x29cc7e 393, 0x29cc7e plain
// `inline` 393, the side-test sum written local_25 first 393 (all the same code); on the 378 form, the local_16 dot through dot_product2d
// 380, local_12 scaled through vector3f_scale 419 (2804 bytes), the velocity dot through dot3f 378, left_i as `0.0f - j` 378, the side
// test through dot_product2d 378.
// M3 lane 13 r77 (fast, on the 378 form; masked+stack aligned count in brackets, base [49]): the left vector as `{-local_8.j,
// local_8.i}` (k left to the initializer) 388 (k stored as an integer zero, slots unchanged); the path offset of the 0x1f99d0
// call named as matched sibling 0x29a190 writes it (`long path_offset = *(char *)(local_0 + 0x53a) * 0x1c;`) 378 [44] (lead:
// that call's whole setup becomes retail's, but positional scoring hides it); on that, left_i and the left vector's i set by
// one chained assignment 378 [44], the steering block's left row through local_13.i/local_13.j 378 [44] (both propagate to
// the same code), local_16 as one bool expression (`flag && !(dot / length > 0.5)`) 421 (2833 bytes); re-measured on this
// base: the 0.9 block's `left_i * local_9.i` 378 (canonicalised). Retail pops EBX/ESI/EDI/EBP before the last flag setter
// and reloads the actor offset from its home at both tail setters; ours reloads it into EBX at the end of the main arm.
// MiniMax I (11-05, run 37): no new form, no lower score (277); the 0.9 steering block is still one instruction short and the left and avoidance vectors still swap their slots.
// Walk b5A (11-06, statement by statement against retail 0x29cbb0, every block, field offset, constant value, call argument and branch
// direction): no behaviour difference found. The body now calls the helpers it had written out: length_sq3f for local_10 (277, same code),
// vector3f_scale for the 3x store to 0x5ec (393; 2815 bytes; retail's flag store between the first product and its store now matches and
// the aligned hunks drop 36 -> 32, the score rises because the steering block then schedules differently and shifts the rest).
// Kept written out on purpose: the +-0x50 speed clamp (PIN_126660 gives the same code but needs a new include, unknown_124f90.h,
// and new includes have cost the fragile matched 0xc2d00 in full builds), the local_12 scale
// (vector3f_scale takes its address and moves every stack slot: 356 alone, 432 with the 3x store, 66 hunks; retail never takes 0x3c's
// address), the velocity dot (retail adds k, j, then i; dot3f adds i, j, k) and the local_16 dot (j product first; dot_product2d is i first).
// Steering block under the new base: i-sum first, old-i temp, one-expression sums, di/dj locals: 393 each (same code).
// Before: at 393 (from 277): the steering block's loads and product order differ (it now loads i, j first); the left vector and the avoidance
// vector swap their 12-byte slots; the 0x5d0 flag store now matches; the early 0x44 load and the local_16 dot's x87 order differ.
// Older notes follow, written against the 277 form. at 277 (from 277): the 0.9 steering block is one instruction short (145 of the count); the left and avoidance vectors swap their
// 12-byte slots; the second normalize's j product, the 0x5d0 flag store, the early 0x44 load and the local_16 dot's x87 order differ.
// MiniMax B (11-04): no lower score; the new forms tried and dropped are the avoidance vector's
// declaration placed before the left vector (277, identical code) and the flag store's order.
// Earlier note, 277 from 300: the 11cd20 result is held in a local and written into the struct after the
// side test, so the store lands in the 299460 setup where retail puts it; left: the left vector and
// the avoidance vector still swap their 12-byte slots, the 0.9f steering block's left_i load, the
// second normalize's j product, the 0x5d0 flag store and the local_16 dot's x87 order differ.
// MiniMax I (11-01), not kept in review: the 0x44 setting read into a one-use local before the local_16
// test (retail keeps it in xmm1 across the branch) 291 from 300, and with the left vector declared before
// the other two vectors 288. The early read is a one-use local, kept only with a match; the declaration
// order alone is under the 8-point bar. Also tried, all worse or identical: the steering sums and the
// local_16 dot with their terms swapped (291, identical code), the left vector's i taken from the left
// component (339), the other two vectors swapped (306). Left: the second normalize's j product, the left
// vector's stores and 12-byte slot, the 0x5d0 flag store, the side test's dot order and the local_16 dot's
// x87 order.
// Earlier note, 645 from 645, coordinator review: the body is back to its earlier form. The lane's 628 needed two one-use
// locals (the 0x44 setting read early, the 0x11cd20 result held until after the side test), kept only with a match;
// without them the sum splits and store reorders below score 643 (fast), under the 8-point bar. Its tried forms:
// Earlier note, 268 from 271: the left vector is built before the forward copy, so the three stores
// land where retail puts them; left: the second normalize's j product keeps the other operand
// order, the avoidance vector and the left vector still swap their 12-byte slots, the 0x5d0
// flag store, the steering block's sums and the local_16 dot's x87 order differ.
// Earlier note, 271 from 291: the distance from the side test is held in a local and written into the
// struct after the test, so its value stays in a register across the test; left: the left vector
// and the avoidance vector still swap their 12-byte slots, the steering block's sums, the local_16
// dot's x87 order, the 0x5d0 flag store and the second normalize's j product differ.
// Earlier note, 291 from 300: the settings word at local_2+0x44 is read before the local_16 branch, as
// retail does (it keeps it in xmm1 across the branch); left: the left vector and the avoidance
// vector still swap their 12-byte slots, the steering block's sums, the local_16 dot's x87 order,
// the 0x5d0 flag store and the second normalize's j product differ.
// Earlier note, 300 from 300: the actor flag updates are the existing setters 0x1e4290 (clear 0x800)
// and 0x1e4260 (set 2), which retail inlines here (they are `inline` at their definitions), and the
// side test reads the left vector, which is initialised from local_8 as sibling 0x29a190 writes it
// (retail reads the left vector's home there and the scalar's home in the two direction sums).
// Left: the left vector and the avoidance vector (local_14) swap their 12-byte slots (ours 0x78/0x84,
// retail 0x84/0x78): VC orders them by reference count and they tie here (one avoidance store more,
// or one left-vector store fewer, gives retail's slots as a diagnostic); the steering block's sums,
// the second normalize's j product, the 0x5d0 flag store and the local_16 dot's x87 order and early
// field_44 load still differ. Tried: the dot sums swapped 360; the velocity dot written i/j/k, j/k/i
// and through dot3f either way 360 each; the projection test's terms swapped 360; the flags written
// through the actor struct field 365. Round 148: the left vector stored before the local_11 copy 297
// (retail's store order); also before local_12 297; left_i after the vector 300; the local_16 dot in
// three other operand orders 300 each; direction.i/direction.j operands reordered 300-322 (canonical);
// the side test as the full 2-D dot with the left vector 328; the left vector through vector3f_assign
// 321; declared in the steering block 377; the avoidance vector at function scope 322; a separate
// velocity temporary for the early vehicle block 415. Round 177: behavioural names for the left
// and avoidance vectors (the avoidance name sorting first) 300 (same code: names do not break this
// slot tie); the velocity dot grouped i + (k + j) 300 (our terms j, k, then i; retail k, j, then i);
// the velocity dot through the existing dot3f either way 300 (j, k, then i); the 3x direction store
// through the existing vector3f_scale 386 (retail's flag-store order exactly, aligned 101 -> 95, but
// the steering rotation's XMM registers move and the body ends 10 bytes short), on it the rotation
// terms swapped in either or both sums 386 (canonical), the dot3f forms 386; a no-op `* 1.f` on the
// speed 300 (folded) and `* 1.0001f` 390 as reassociation diagnostics (no sum order moved).
// velocity temporary for the early vehicle block 415.
// Round 12 (m3 lane 2): local_13/local_14 renamed left/avoidance 300 (slots unchanged: names do not
// break the tie); left_i defined right after the forward vector's normalization 358, with the left
// vector too 357, the left vector alone there 356; the 0x5d0 flag stored after the three scaled
// components 301 (still after them: retail stores it between the first product and its store);
// the scaled components through vector3f_scale with the flag after/before 394/386 (2815 bytes).
// Diagnostic (not kept): one extra avoidance store moves the slots but changes the code 319 (2827).
// Much of the count is a one-instruction shift after the steering-direction block, where retail
// loads local_9.i, left_i and local_9.j first and interleaves the two sums.
// Round 213 (m3 lane 3, fast): 145 of the 277 lines are one missing instruction in the 0.9 steering block: retail keeps the component in xmm2, loads left_i
// (`mulss xmm0, xmm2`), then `movaps xmm3, xmm2; mulss xmm3, [local_8.i]`; ours multiplies the component in place by left_i's home. In retail every product's
// destination is its first source operand (j*8j, i*8i, left*i, j*8i) in both steering blocks. Tried: left_i first in the product 277 (same code); direction.j first 278;
// through two named sums either order 277; the component in a named local 277; one-expression sums 277, 278; first block's sums reordered 277, one expression 279; left_i
// declared ahead of local_9, local_8, local_7, at the top, beside local_10, or with local_8 and local_9 declared together 277 each (same code); left_i written out at each use
// 583 (three spellings); left_i from the left vector 543 (2814 bytes); the left vector built from left_i 343 (2829), built first 277; a separate early velocity vector with
// direction declared in five places 422 (2815); dead pointer locals and identity pointer chains of 1-8 (diagnostic) 277 each (no period here).
// Round 67 (m3 lane 13, fast): the 0.9 block's `left_i * local_9.i` 277 (same code, canonicalised); its direction.j statements
// first 278; the left/avoidance vectors renamed so either name sorts first (zz_left/aa_avoid, aa_left/zz_avoid) 277/277 (slots
// unchanged); the local_16 test's 2-D dot through the existing dot_product2d 279 (lead: retail's x87 order exactly, j product
// first, aligned 81 -> 77; the count rises because the early 0x44 load still shifts that stretch), on it the 0x44 setting read
// before the local_16 test (diagnostic, a one-use local) 264 (aligned 73).
// Round 178 (m3 lane 4, fast; aligned = difflib count with addresses masked, 53 here): the 10 bytes of length are the
// slot swap (retail's left vector at 0x84 takes 32-bit displacements, ours at 0x78 8-bit), and the 393 is that shift;
// the aligned differences are the slots, the second normalize's j product, the early 0x44 load and local_16 dot, the
// two steering blocks' operand loads, and the tail (retail reloads the actor offset from its slot and pops before
// the last flag store; ours holds it in EBX through the tail). Tried: the left vector built before the local_11 copy
// 390 (aligned 51); local_9 through normalize_inline with k cleared 393 (same code); the 0x1f9760 success arm as
// if/else with the rest in the else (no goto) 393 (same code); the local_16 dot through the existing dot_product2d
// 395 (aligned 51); with the left vector first 392 (aligned 49); dot_product2d plus the 0x44 setting read before the
// local_16 test (a one-use local, diagnostic) 380 (aligned 49); the left vector first without the goto 390.
// Round 148 (m3 lane 7, fast; [stack+register masked, register masked] aligned counts, this body [45, 120]): the 393 form
// (`{-local_8.j, local_8.i, 0.0f}`) re-measured 393 [41, 56] (frame 0x5b4 as retail, 2815 bytes). A compile-only frame probe
// (no LTCG) gives both forms retail's 0x5b4 frame and retail's slots (avoidance vector 0x78, left vector 0x84), so the frame
// and the slot tie come from LTCG: on this body the callee summaries let the side test's `local_9.i * left_i` be CSE'd into
// the 0.9 block across 0x299460 (the extra 4-byte temp; retail reads the left vector's home there), and on the 393 form the
// tie between the two 12-byte vectors falls the other way only in the LTCG build. On the 393 form: the left vector stored by
// components 393 (same code); its 0.9-block term read from local_13.i 376 [49, 123] (2825 bytes and frame 0x5b4, but the slots
// do not move and the product CSE comes back at another temp; gain 2, not kept); the left vector declared const 393 (same
// code); the avoidance k cleared ahead of the local_4 test (`if (local_4 && function_30bf0(...) == 0.0f)`) 480, the same on
// this body 481; the left vector declared const on this body 378 (same code); the left vector built from the local_8 copy
// (`{-local_11.j, local_11.i, 0.0f}`) 537 [79, 281] (2836 bytes); re-measured: the side-test sum written local_25 first on the
// 393 form 393. No unlisted natural form left for the slot tie.
// M3 lane 16 r106 (fast with 0x29c860/0x29cb10, both stay matched; [register-masked aligned] counts): the 393 form (the left vector
// as matched sibling 0x29a190 writes it, `{-local_8.j, local_8.i, 0.0f}`) re-measured 393 [56] (frame 0x5b4, 2815 B; this body [120]).
// The two 12-byte vectors there tie at five references each (left: three stores, the side-test read, the 0x299460 address;
// avoidance: the 0x1f9760 output, the k store, three addresses). On the 393 form: the avoidance vector declared at function scope
// ahead of the left vector 393 [56] (same code); the left vector built at the top of the main else arm 446 [60] (2825 B, its stores
// move into the arm, slots unchanged); built just before the 0x5d1 flag read 477 [121] (2827 B); the two vectors renamed `left` and
// `avoidance` 393 [56] (same code); left_i dropped, the left vector's i read at its three uses 573 [119] (2809 B). Body unchanged at 378.
// M3 lane 13 r83 (fast; fully masked aligned count in brackets, control 378 [30]). Diagnostic, reverted at once: the call to
// 0x299460 made opaque (through a volatile function pointer) stops the left vector's store forwarding into the side test,
// which then reads the vector's home as retail does and the 4-byte product temp goes, so the frame word is BLOCKED-BY 0x299460
// (unmatched: its summary for the left vector argument). The same probe on 0x2c0d60 or 0x1f9760 leaves the temp. Kept, same
// code: the speed as the existing magnitude3d(arg_2) (retail's block is 0x24590's body). Tried: local_26 as one ternary
// initializer 378 [36]; the local_17 selection with its arms swapped and the test negated 378 (same code); the path offset named
// as 0x29a190 writes it plus the local_16 dot through dot_product2d 380 [25] (both blocks then retail's); those two on the left
// vector built `{-local_8.j, local_8.i, 0.0f}` 395 (2815 B) [21: frame 0x5b4 as retail, the two 12-byte vectors still swapped].
// M3 lane 3 r255 (fast with 0x29c860/0x29cb10, both still matched; control 378): the left vector declared and built inside
// the 0x299460 block just before the angle call 549 (2842 B); the side test written local_25 first 378; local_25 computed
// before the 0x11cd20 call 378 (2814 B, first difference +0xab: frame 0x5b4 as retail, but the side test still reads
// left_i's home, now +0x5c against retail's +0x54, and the products move); the side test through left_i itself 378; the
// left vector stored component by component 378. Retail evidence: its side test reads the left vector's own home (+0x84),
// so retail does not forward left_i into local_13 there (0x299460 receives &local_13; its retail body only reads it and
// passes it to the matched 0x210770, as ours does).
// m3 lane 10 r121 (fast, control 378; screen = this file compiled alone for LTCG and linked with chosen objects, which prints the
// frame and each home by name, build/r121/lt29c.sh). The extra frame word is the side test's product kept across the 0x299460
// call (named temporary in the screen; local_25 then loses the slot it shares with local_22 in retail), and it exists exactly when
// the linker can see 0x210770 from 0x299460: the screen with every object of the fast image gives 0x5b8, and the same link with
// only 0x210770 left out of its file gives retail's 0x5b4 at the same instruction count; leaving out only 0x2108a0 keeps 0x5b8.
// So BLOCKED-BY 0x210770 as 0x299460 sees it (0x299460's own entry is BLOCKED-BY 0x2108a0 the same way: with 0x2108a0 opaque
// 0x299460 is retail's 3372 bytes with its first difference at +0xd0). Both callees are matched LTCG code with register
// arguments, so retail knew their conventions but not their summaries; what gives that is not found. Tried, all reverted:
// 0x2108a0 declared __stdcall (retail's shape: its one caller pushes the argument and it ends `ret 4`) 378, 0x299460 unchanged;
// 0x2108a0 in its own file without SSE 378; in a file that links after its caller 378; __stdcall in a file built without LTCG
// 378 here (0x299460 gets retail's length, 0x2108a0 itself 36 as native code, so retail's is not native); the whole 0x20fe20 file
// without LTCG: frame 0x5b4, first difference +0xab (626: every call into that file changes). Screen: 0x299460's vector parameter
// non-const 0x5b8; 0x299460's file with /Ob1, /Ob0, /Oy-, /Oa or /Ow 0x5b8 each; a call from the 0x20fe20 file back into
// 0x299460's file, or that object first on the link line: the callee is still known. The inlined flag setter 0x1e4290 is not
// the cause: a plain body for it (the parameter re-assigned and re-tested, no pointer to it) leaves this function at 378 and
// costs 0x1e4290 its own match (44: the flag then arrives in CL, where retail keeps it on the stack and stores back to it).
// Retail's slot counts (stack-tracked) agree with ours everywhere else below +0x90; the actor offset's home has three
// references in retail (one store, a reload at each tail setter) and two in ours (one reload into EBX).
// M3 lane 6 r202 (fast with 0x29c860/0x29cb10, both stay matched; control 378 [aligned 107]): retail 0x299460 hands the
// left vector only to 0x210770 as its read-only input (vector in EBX, out in EDI, as ours), so no retail write explains the
// reload. Diagnostic, reverted at once: the 0x299460 call through a volatile function pointer 473 [124] (2837 B: the call's
// convention changes). On the `{-local_8.j, local_8.i, 0.0f}` form (393 [53] re-measured, 2815 B): the side test through
// dot_product2d 393 (same code); left_i declared after the left vector 393 (same code); with local_25 computed ahead of
// the angle call 402 [102] (2825 B). Body unchanged at 378.
// M3 lane 1 r140 (fast with 0x29c860/0x29cb10, both matched in every run; control 378, aligned lines with registers and offsets
// masked [45]). The left vector through the existing vector3f_assign or real_point3d_set from left_i 378 [45], from `-local_8.j`
// 393 [41] (the same code as the two initializers: the setters do not change the vectors' reference tie). Combined lead, match-only
// (it needs the 0x44 setting read into a local ahead of the local_16 test): the left vector as `{-local_8.j, local_8.i, 0.0f}`, the
// local_16 dot through dot_product2d, that early read and the path offset named: 380 (2815 B, frame 0x5b4 as retail) [29], with five
// sites left: the second normalize's j product (retail loads j and multiplies by the inverse, ours copies the inverse), the two
// 12-byte vectors' slots (ours left 0x78 / avoidance 0x84, retail the reverse) with the left vector's stores behind the fsqrt, the
// left_i product in both steering blocks (retail loads left_i and multiplies by the component, ours copies the component and
// multiplies by left_i's home), and the tail (retail reloads the actor offset from its home at each setter and pops before the last
// one, ours reloads it once into EBX). On that lead: unused initialised locals 1-8 (diagnostic) 380 each but 382 at three, so the
// sides are not a symbol phase; the first block's left term, both terms or all four products as accumulate statements (`x = a;
// x *= b;`), the 0.9 block's left term that way, written left_i first, or both sums as one expression: 380 each (same code).
// Diagnostic, reverted at once: 0x299460 called through a plain pointer global (no summary for the call) 471 on the lead and 483 on
// this body, both at frame 0x5b4, but the two normalizes ahead of it then differ too (retail agrees with ours there) and the left_i
// products do not move: retail's view of that call lies between ours and no summary. Body unchanged.
// M3 lane 13 r132 (fast with 0x29c860/0x29cb10, both matched each time; control 378, 78 aligned lines with stack offsets
// masked). `inline` on the definition of 0x210770 378 (same code here; its eight matched callers still match, 0x1f99d0 goes
// 226 -> 194 and 0x299460's first difference moves from +0x14 to +0xd0 at 3349 B with its count up 569 -> 726, so not kept:
// lead for those two, build/r132/lead-0x210770-inline.patch); with `inline` on 0x2108a0 as well 378; `inline` on 0x29cb10
// 378; on 0x29c860 378; on both 378 (same code each: the keyword hides nothing this function reads). Diagnostics, reverted
// at once: `inline` on 0x299460 378 (same code, so the frame word is not that keyword either); the second tail setter
// removed: the actor offset is still reloaded into EBX at the end of the main arm, so the count of tail uses is not what
// keeps it in a register; the 0x1f9760-success arm calling 0x29c860 directly (an EBX argument on that path) gives retail's
// whole tail (the offset read from its home at both setters, the four pops ahead of the last one), the same change on the
// `!0x5d0 || 0x5d2` arm alone does not, both arms likewise. Reading: retail's tail follows from EBX not surviving the
// 0x1f9760-success arm, whose only instruction that could take it is the call to 0x29cb10 (it saves and restores EBX
// around its own EBX argument for 0x29c860), so retail compiled this function without knowing that 0x29cb10 preserves
// EBX, as it compiled it without knowing what 0x299460 does with the left vector: both are facts about callees that this
// build has and retail's lacked. BLOCKED-BY 0x29cb10 and 0x210770 as this function sees them (no source form found).
// Also tried on the 0x1f9760-success arm: `*arg_7 = true` ahead of the 0x660 store and the call 520 (2799 B, the two
// short arms merge); that arm setting the flag and jumping into the other short arm's block 530 (2788 B).
// M3 lane 4 r239 (fast with 0x29c860, 0x29cb10 and 0x210770, MATCH each time, and 0x299460 unchanged; control 378): 0x210770's
// three fallback copies through memcpy (callee body, reverted) 378; the left vector's address taken into a pointer local at
// its definition and passed to 0x299460 378, with the side test read through that pointer 378; the side test from `left_i`
// and the 0.9 block's term from the vector 378 (same code each); the left vector stored member by member just before the
// obstacle list is built 550 (2842 B). None of 0x29cbb0, 0x299460, 0x210770, 0x2108a0, 0x29cb10, 0x29c860, 0x1427f0 or
// 0x210d10 lies on a direct-call cycle in retail's call graph, so the missing callee knowledge is not a cycle-entry effect.
// M3 lane 11 r152 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378): the 0.9 block's j as one
// expression (`local_9.i * left_i + local_25`, or local_25 first) 403 at 2800 B: the frame is then retail's 0x5b4, but the
// whole side-test sum is shared with the block (its +0x60 home holds the sum, where retail keeps local_25 there and
// multiplies left_i's own home by local_9.i); the i as one expression 376, either term order (same code), with the j
// form 403. Body unchanged.
// M3 lane 2 r141 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378): the 0x299460 block tested as
// `if (local_17)` 379; the 0x664 store ahead of `*arg_6 = false` 377 (-1, not kept); local_12 declared after local_11 393;
// the three output stores with `*arg_4 = 0` last 378; the local_26 test as `local_17 == 1 && local_4` 378. Still BLOCKED-BY
// 0x210770 as 0x299460 sees it (the left vector's store forwarding). Body unchanged.
// M3 lane 6 r237 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378, aligned/masked 107/30 by a difflib
// count): the side test reading the left vector through a `vector3f const &` 378; `local_25` declared at the arm's top
// 378; the left vector through the existing vector3f_assign 378; `{left_i, local_8.i, 0}` 378 (same code each); the left
// vector built from `local_11` (the copy of local_8) 630 (2833 B); re-measured the component stores 378 and the 0.9
// block's `left_i * local_9.i` 378. Lead (not kept, the count rises): the initializer without k, `{left_i, local_8.i}`
// (k zeroed implicitly), 388 at 2825 B with the first difference at +0xab: frame 0x5b4 as retail and the side test
// reads the vector's own home as retail (no forwarding, no product kept across 0x299460), aligned/masked 58/31; left
// there: k stored as an integer zero (`mov dword [..], 0`, retail `movss` from XMM5) and the two 12-byte vectors (the
// left vector and local_14, five references each) in swapped slots; renaming the vector or declaring local_14 ahead of
// it leaves the swap (388 each).
// M3 lane 3 r305 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378). Frame reading: the two 12-byte
// vectors tie at five references; on a tie the one that reaches the count first packs first, and the left vector
// reaches five at the 0x299460 address, ahead of local_14's fifth (the 0x1f9e70 argument), so it takes the lower slot
// where retail has local_14 there. Forms: the left vector as a three-real array 378 (still forwarded); left_i and the
// left vector declared ahead of local_12 and local_11 375 (retail's store order: left_i, i, j, k from XMM5, then the
// copies; -3, not kept), stored component by component there 375 (same code), with the 2-D dot of the 0x5d1 test
// through the existing dot_product2d 377; the k-less initializer with that order 385 (store order as retail, k still an
// integer zero); the declaration order plus local_25 computed ahead of the angle call 373 (2814 B, frame 0x5b4, but the
// small homes move four bytes down: left_i +0x5c against retail's +0x54), on it the k-less initializer 398, the
// dot_product2d test 375, left_i const 373 (same code), local_11 declared ahead of local_12 391, the left vector built
// right after local_8's normalization 422. Body unchanged.
// Round 251 (m3 lane 5, fast with 0x29c860/0x29cb10, both MATCH; control 378). Readings: 0x299460's sixth parameter
// captured inside it (a diagnostic global store) gives this body retail's frame and the side test's read of the left
// vector's home (393 at 2815 B, first +0xab; aligned rows 132 -> 76, register-masked 119 -> 56), but nothing natural in
// 0x299460 does that: an opaque call inside it, `inline` on 0x2108a0's or 0x210770's definition, `inline` on 0x299460's
// own definition, or the parameter made non-const all leave this body at 378. The left vector's slot follows the frame
// packer's density sort: with the side test reading the vector (the 393 form, or the k left to the initializer) both
// 12-byte vectors have 5 references and sort as here; a model of the sort gives retail's slots once the actor offset's
// home has one more reference, which is retail's tail (it reloads that home at both flag setters and pops before the
// second; this build keeps it in EBX there). Forms: the side test and local_25 ahead of the angle call 380; the 0.9
// block's sum written local_25 first 378 (same code); the angle stored straight into the field after the side test 380;
// the left vector's k left to the initializer (`{left_i, local_8.i}`) 388 (2825 B, first +0xab: frame 0x5b4 as retail,
// the side test reads the vector, the two vectors still exchanged and k an integer store); the tail's flag test written
// flag first 378 (same code), with the 393 form 393.
// M3 lane 12 r196 (fast screen with 0x29c860 and 0x29cb10, MATCH each run; control 378). Frame reading: the extra word is a
// slot of its own for the side test's `local_9.i * local_13.i`: with local_13.i forwarded from left_i, that product is
// one value with the 0.9 block's `local_9.i * left_i` and is kept across 0x299460 beside local_25, where retail reads the
// vector's home in the test, keeps only local_25 (in local_22's slot) and multiplies again after the call. With the
// k-less initialiser (re-measured 388) local_25 shares local_22's slot as retail does, and the left vector and local_14
// then tie at five references each and pack in the other order. Forms: that initialiser with `local_13.k = 0.0f;` after
// it 434 (first +0x53); `= {0}` then the i and j stores 420 (2837 B); memset then the i and j stores 559 (2832 B); the
// vector built from `{-local_8.j, local_8.i}` with `left_i` read from its i 571 (2811 B), with k given 573 (2809 B).
// Still BLOCKED-BY 0x299460 (unmatched; whether the vector's address escapes decides the forwarding). Body unchanged.
// M3 lane 16 r213 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378). Frame reading (the packer's list on
// the k-less initializer form, which has retail's 0x5b4 frame): the left vector and local_14 both reach five references
// and both cells have the same density, so their order comes from the packing list, where on equal counts the one that
// reached its count first goes first; the left vector reaches five at the 0x299460 address, local_14 only at the 0x1f9e70
// argument after it, and a model of the back end's density sort gives retail's order (local_14 below the left vector,
// everything else unchanged) exactly when local_14's cell is listed first. Forms: the k-less initializer re-measured 388
// (2825 B, first +0xab); on it a named `local_4 ? &local_14 : NULL` pointer right after the local_4 block for the
// 0x1f9e70 argument 402 (2837 B), for both 0x1f99d0 and 0x1f9e70 402 (2834 B), for 0x1f99d0 only 402 (2834 B); the same
// pointer on this body for 0x1f9e70 410 (2835 B), for both 404 (2838 B); the k-less initializer with the side test read
// from left_i 380 (2826 B, frame 0x5b8 again). Still BLOCKED-BY 0x299460 (frame word) and 0x29cb10 (tail). Body unchanged.
// M3 lane 15 r174 (fast screen with 0x29c860 and 0x29cb10, MATCH each run; control 378). Reading of 0x299460's retail
// code: its sixth parameter is read at the entry, passed to 0x210770 (matched, which only reads it) and read in the
// obstacle loop; nothing stores the pointer, so a capture inside the callee does not explain retail's reload of the
// left vector here. Forms: the left vector filled member by member from left_i 378 (same code); built as
// `{-local_8.j, local_8.i, 0.0f}` beside left_i 393 (2815 B, first +0xab: the side test then reads the vector's home
// as retail, the round-75 form); the same with the vector declared first 393; the side test's product written
// vector-first 378 (same code); left_i and the vector declared ahead of local_12 375 (-3). Body unchanged.
// M3 lane 5 r291 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378, aligned 107/49/30 exact, stack-masked,
// fully masked). The steering blocks and the side test as the 2-D dots they are, through the existing dot_product2d
// (vector2f_products.h included): the first block's two rows as dot(direction, local_8) and dot(direction, local_13) 378
// in either order (same code); with the 0.9 block's i row as dot(local_9, local_8) 376 (-2); the side test and the 0.9
// block's j row as dot(local_9, local_13) with that i row 385 at 2801 B (first +0x18f, aligned 56/49/28: frame 0x5b4 as
// retail and no product kept across 0x299460, but the side test's whole dot is then shared with the 0.9 block, where
// retail recomputes `local_9.i * left_i` and adds the kept local_25), all three blocks 597 (2813 B); the side test alone
// through the helper with the 0.9 block's j written `local_9.i * left_i + local_9.j * local_8.i` 380 (2812 B, first
// +0xab: left_i then shares the vector's i home and its own +0x54 store goes; retail stores both), with the i row as a
// dot as well 378 (2812 B), with the j row as the shared dot 403 (2800 B), plus the first block's dots 602. Body unchanged.
// M3 lane 7 r275 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378): the 0x44 setting read into a
// local ahead of the flag test 370 (a one-use field read moved up: match-only, not kept); the 0.9 block's state store
// first 379; the angle stored ahead of the side-test flag 395 (2814 B, first +0xab: retail's 0x5b4 frame, but local_25
// is then computed ahead of the angle call and the side test and both steering rows re-shape); the 0.9 block's
// direction.k first 380; local_25 computed ahead of the angle call 378 (2814 B, first +0xab, frame 0x5b4; retail
// computes it after the call, so an order against retail). Reading: the extra frame word goes whenever local_25 is
// formed before the angle call. Body unchanged.
// M3 lane 1 r215 (fast screen with 0x29c860 and 0x29cb10, MATCH each run; control 378). Diagnostic, reverted at once: a
// write through a pointer loaded from the obstacle list at the head of 0x2c0d60 (called between the left vector's store
// and the side test) leaves 378 and the 0x5b8 frame, so the forwarding does not hinge on that call. Forms: the k-less
// initialiser re-measured 388; on it local_14 moved to function scope ahead of left_i 388, declared right after the
// left vector 388 (same code: the packing order does not follow declaration order); on this body local_14 at function
// scope 378 (same code); the side test written `local_25 + local_9.i * local_13.i` 378 (same code); the left vector
// filled member by member with its k from the zero vector's k 510 (2826 B). Body unchanged.
// w2d r1318 (fast 378 = full): re-read against retail, structure identical (aligned diff is the extra frame word plus its
// stack-offset shifts); no new form tried beyond the lanes above. Still BLOCKED-BY 0x299460/0x29cb10.
// M3 lane 12 r238 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378, aligned 133/78/45 exact, stack-masked,
// register-masked; 0x299460 now matches and the frame word stays). The left vector from a one-member initialiser
// (`{left_i}`) with j and k assigned after 545 at 2831 B (aligned 111/98/55): frame 0x5b4 and the side test reads the
// vector's home as retail, as with the k-less initialiser, but j and k are first zeroed by integer stores; any whole-vector
// initialiser that leaves members to the compiler stops the forwarding, member stores alone never do. The path entry
// address through the entry base (`0x53c + index * 0x1c + 0xc`) 378 (identical code); the speed magnitude computed ahead
// of the second normalisation 626; the 0x44 speed test held in a bool ahead of the 0x5d1 test 487 (2834 B); that test
// written speed-first 378 (identical code). Allocator reading: the actor offset is one candidate from the entry to the
// tail setters (priority 64: +192 from the entry block, -154 for 58 blocks live and unreferenced) and takes EBX; a
// forced-ranking search (20 decisions) stops at the frame word, which no allocator decision moves. Body unchanged.
// M3 lane 1 r219 (H2M_FAST with 0x29c860, 0x29cb10, 0x210770, 0x2108a0 and 0x29a190, MATCH each run; control 378, aligned
// 133/45 exact/register-masked by a difflib count). Operand-rank reading: in both steering blocks retail's left product
// has the left scalar as its destination (`movss xmm0, [left]; mulss xmm0, xmm2`), so the left scalar outranks the
// direction and forward-copy components there; the named `left_i` has the lowest number of the group, and where it is
// declared in the outer scopes does not change that. A value that is the shared negation itself does outrank them: with
// the left vector built `{-local_8.j, local_8.i, 0.0f}` and `real left_i = -local_8.j;` declared inside each steering
// block (two one-use block locals, match-only) 353 at retail's 2825 B and frame 0x5b4 (first +0xab; aligned 88/47): both
// left products then have retail's sides and the scalar keeps its own home (+0x54) as retail. On that: the i sum first
// in the first block 353 (same code); the 0.9 block's statements ordered first i product, j row, second i product 389
// (retail's interleave but for one register copy), j row first 387, through two named sums 353 (same code); the left
// vector declared ahead of local_12 and local_11 350 (retail's store order); both blocks through the existing
// vector3f_assign 348, with the negation written in the argument 484 (2814 B: it folds into a subtraction), the first
// block alone 350, the 0.9 block alone 348; the i rows through the existing dot_product2d 348 (same code), with the 0.9
// block's j row first 386; both blocks through one always-inline rotation helper (result, vector, forward; the negation
// a local inside it) 346 (the first block's four loads then in retail's order), its stores through vector3f_assign 346,
// on the first block only 346, with the left vector passed and read through a pointer 573 (2809 B), without the
// declaration move 349; that helper plus the earlier lead parts above (the 0x5d1 test's dot through dot_product2d, the
// path offset named, the 0x44 setting read ahead of that test) 336 with the dot written speed-first, 338 vector-first,
// 351 without the early read (336: aligned 64/30, 15 hunks; held as a patch, match-only: one-use locals, a new helper, a
// declaration move); the helper's rows as accumulate statements, either row first, interleaved, or stored through
// vector3f_assign 338-340; the rotation built in a temporary vector and copied 538-539 (2896 B). Left on the 336 lead:
// the second normalize's j product (retail multiplies the loaded j in place), one register copy in each steering block
// (retail computes both i-row products before the left product; this build sinks the i row to its store), and the tail
// with the two vectors' slots. Other placements of the scalar on the negation-built vector: declared at the head of the
// main arm 440 (2815 B), beside local_17 482 (2831 B: a second home), the negation written at each use 582 (it folds
// into subtractions). The existing vector3f_assign on this body: both blocks 403 (2800 B), with the negation-built
// vector 393, the 0.9 block alone 403. Diagnostic, reverted at once: 0x299460 reading its sixth parameter through the
// parameter's own address gives this body the 393 form's code (frame 0x5b4, the side test reading the vector's home)
// but moves 0x299460 and costs matched 0x29a190 in the screen, so it is not usable. Allocator reading on the 393 form:
// the actor offset's tail piece (priority 64) takes EBX after local_0 takes the last free register; one priority step
// either way changes nothing, two steps down 427, a cut ahead of one use 364, and a forced-ranking search over that
// piece's cut points (14 decisions) never gives retail's tail (the home read at both setters). Body unchanged.
// M3 lane 2 r208 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378). Diagnostic, reverted at once: 0x210770
// keeping its vector pointer in a function-scope static gives this body retail's 0x5b4 frame (486, first +0xab) but moves
// 0x299460 (154) and 0x29a190 (127), so retail's left vector does not escape through that chain either. Forms: the left
// vector's planar part as an aggregate copy of a 2-D left vector `{left_i, local_8.i}` with k stored after 570 (2843 B), with
// k stored first 570 (2843 B); the side test as the full 2-D dot of local_9 with the left vector (`local_9.i * local_13.i
// + local_9.j * local_13.j`) and the 0.9 block adding `local_9.j * local_8.i` itself 378 at 2812 B (first +0xab: retail's
// frame, but both products are then shared with the 0.9 block across 0x299460, retail keeps only the j product and
// multiplies the left scalar by a fresh local_9.i load after the call); the 0.9 block reading the left vector's i 378 (same
// code); that with the side test reading left_i 378 (same code). Body unchanged.
// M3 lane 5 r310 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378). Diagnostic: local_14 (0x1f9760's
// out vector) and the left vector local_13 as one two-vector local array, left second, 392 (2812 B, first +0xab,
// aligned 133 -> 69): the frame word goes and the side test reads the left vector's home as retail does, so the cause
// is a call that may write that memory between the left vector's stores and the side test (a grouping of unrelated
// locals, not kept). On that array: the local_16 dot through dot_product2d 394; the left vector first 388 (2816 B). On
// main: the +0x50 clamp limit read once into a named local 352 (positional only: aligned 133 -> 136, retail reads the
// field at each use; not kept); the +0x60 step limit named 379; the +0x68/+0x6c pair read inside one if/else 378 (same
// code); the 0x660 store as an if/else 381 (2828 B); local_12.i set ahead of the 0x1f9e70 call 380 (2827 B); the two
// arg_8 copies in the other order 382; the two k clears in the local_17 == 0 arm swapped 380. Body unchanged.
// M3 lane 11 r226 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378, aligned 133, register-masked 45).
// Capture readings (diagnostics, restored): 0x299460 holding its sixth parameter through a const reference (or storing
// it to a global) gives this body 393 at 2815 B (aligned 76, masked 41), as round 251 found; capturing its fifth
// parameter instead (the forward vector, also passed to 0x210770) gives 478, both 486, and a global store of the
// pointer inside 0x210770 486, so retail's capture is of the left vector alone and not through 0x210770. A pointer
// array holding the parameter (removed before the summary) captures nothing (378); a dead intrinsic load or a
// self-copy through the parameter (a write mark, not a capture) leaves 378. Forms: the 0x5f8 avoidance vector through
// a named const pointer for the 0x5d1 dot and the copy 438 (2828 B); that dot through dot_product2d with the avoidance
// vector first 380; the 0x44 setting bound by const reference ahead of the 0x5d1 test 378 (same code); the speed
// magnitude computed after the left vector 378 (same code); the two arg_8 copies as one 2-D aggregate copy 378 (same
// code). Still BLOCKED-BY 0x299460 (its summary for the left vector). Body unchanged.
// M3 lane 3 r374 (H2M_FAST with 0x29c860, 0x29cb10 and 0x29a190, MATCH each run; control 378, aligned 132, masked 44).
// 0x299460 now matches; the difference left is the frame word (masked rows are 44). Forms: the 0.9 block's j row as
// one statement `direction.j = local_9.i * left_i + local_25;` 403 (2800 B, first +0xab: retail's frame, aligned 75;
// the i product is then shared from the side test and local_25 is not kept), written local_25 first 403 (same code),
// with the i row as one statement too 403 (aligned 73); the i row alone as one statement 376; the side test ahead of
// the 0x11cd20 call 380; local_25 alone ahead of that call 378 (2814 B, first +0xab); no `left_i` (the left vector
// built from the negation, its i component read at both uses) 573 (2809 B). Body unchanged.
// M3 lane 16 r260 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378, aligned 133, masked 68). Reading:
// the side test's left-vector read is copy-propagated to left_i, and that product is then shared with the 0.9 block
// across 0x299460 (the frame word); no call between the vector's stores and the side test can write the vector while
// 0x299460 does not capture it, and none of this function's callees sits on a call cycle (so no callee summary is
// missing). Forms: the local_16 dot written i product first 378; the 0.9 block reading left_i through a `real const &`
// 378; the left vector built by three member stores 378; the side test reading the vector through a named pointer 378
// (the same code each: the forwarding and the shared product survive every spelling); local_25 ahead of the 0x11cd20
// call re-measured 378 (2814 B, first +0xab). Diagnostic, restored: 0x299460 reading its sixth parameter once through the
// parameter's own address gives this body 393 (2815 B, retail's frame, aligned 76) but 0x299460 844 and 0x29a190 112.
// Body unchanged.
// M3 lane 13 r225 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 378). 378 -> 352 (2825 B, first
// difference +0x2 -> +0xab, frame 0x5b4 as retail): the two steering rotations (the first steering block and the 0.9
// block) through one forceinline helper, planar_vector_in_forward_frame(vector, forward, result), which builds the left
// direction as a planar vector `{-forward->j, forward->i}` and reads both its components (as 0x1f8640 writes the same
// rotation); the function's left vector built `{-local_8.j, local_8.i, 0.0f}` with no outer left_i; the 0x1f9760
// success arm's goto replaced by an else around the rest of the arm (the same code alone). The side test now reads the
// left vector's home as retail does. The left direction as a 3-D vector gives the same 352. Forms: the left scalar as a
// planar 2-D left vector in the function (the 3-D vector from its members) 391 (frame still 0x5b8); the helper with a
// one-use negation local in place of the left vector 349 (match-only: without that local, `-forward->j * vector->i` in
// the j row, 484 at 2814 B), its negation declared after the i row or its i row i product first 349 (same code), the
// result-first parameter order 349 too; the j row as a subtraction 484; the helper taking the function's left vector as
// a parameter 573 (2809 B); on 349, the side test without local_25 355, the 0x5d1 test's dot through
// dot_product2d(arg_2, avoidance) 351 (its four x87 instructions are then retail's, only the early 0x44 load stays
// behind the test). Left: the left vector's stores against the local_11 copy, the slot pair with local_14, the early
// 0x44 load, the first block's schedule, the second normalize's j product and the tail's EBX.
// M3 lane 5 r319 (H2M_FAST with 0x29c860 and 0x29cb10, MATCH each run; control 352, aligned 74). 352 -> 162 (2825 B,
// first difference +0xab): the helper reads the input vector's two components into named locals (each used twice) ahead
// of its left vector and writes each row straight to the result. At the in-place first call (the result is the input)
// the earlier form computed one row's product in place, one instruction short of retail, which shifted ~250 rows.
// Forms: the helper's row operands swapped in either or both rows, or the j row first, 352 each (same code); the input
// copied as a whole vector 548 (2889 B), as a planar vector 456 (2868 B); 16 declaration and operand orders of the kept
// form 162-163; behavioural names for local_13, local_14 and the helper's left vector 162 each (same code); the 0x5d1
// test's dot through dot_product2d with either operand first 164; the steering rows written stepwise 162; local_14
// declared at function scope 162; local_13 built ahead of the local_11 copy 159 (under the bar), with local_14 at
// function scope too 159. Diagnostic: unused initialised locals at the top 352/353. Left: the tail keeps the actor
// offset in EBX where retail reloads it from its home at both setters, local_13 and local_14 swap their 12-byte
// slots, the left vector's stores against the local_11 copy, the early 0x44 load and the second normalize's j product.
// F609 (plain 146, 2825 bytes, frame 0x5b4): use dot_product2d_stepwise on the requested and left vectors at the
// side test. The left vector's j is local_8.i. The product still uses +0x24 and survives 0x299460 at +0x60. The second
// normalization now loads j at +0x4c and multiplies by the inverse in XMM0, as retail does.
// From 162, vector_normalize_in_place, item_axis_normalize, actor_looking_normalize3d, contact_normalize,
// z_relevance_normalize, direction_normalize_c0840 and projectile_normalize 162 each, normalize_decoded_direction
// 174, sound_vector_normalize 651 (excluded, returns a tiny length unchanged). Typed settings, vehicle, actor with
// s_actor_point_entry or s_actor_path_point, paired turn and speed fields 162 each, +0x5d1 as byte converted to bool
// 462 (SETNE). The +0x5d1 projection through dot_product2d_stepwise 162. The three output limits through
// function_29bab2 or PIN_126660 162, the speed bounds through function_29bab2 205.
// real_pin on the components or speed 162/205 with its definition linked (unresolved previews 555/545).
// The second rotation and normalization through 0x1f8510 698 (out of line).
// On 146, dot_product2d_components in both rotations 142 (164 alone), for the +0x5d1 test 140 (162 alone), for the
// side test with the original scalar inputs 146. The +0x5d1 test through unit_dot_product2d 148, dot_product2d_j_first
// 142. Both rotations through cross_product2d with dot_product2d or dot_product2d_stepwise 479/478. Both rows through
// dot_product2d_stepwise into vector3f_assign 346 (353 alone), naming both projections first 137 (held as a patch,
// match only for the two one-use locals). The left vector through horizontal_left_set 578, function_244de0_perpendicular
// 175, the latter in the rotations 146. The requested vector through vector3f_assign 598. Setting the valid bit from
// the normalized length 465, carrying a non-null direction on success into both path calls 497.
// F616 from 146. Native +0x5d1 byte, s_actor_view, word mode, s_slot_object_view fields and the +0x50c path
// record 146 each. Long mode 159, byte mode 515. The combined facing condition 470, assigning the projection
// test result 465, taking the selected facing without the second +0x4d5 test 431. Side through dot3f 354.
// For both rotations, scalar rows through vector3f_assign or point2f_set 140, dot_product2d through either
// setter 345, dot_product2d_stepwise through point2f_set 346. With cross_product2d, vector3f_assign 136.
// The component dot from 0x29ab90 in the rotations alone, with vector3f_assign or with the +0x5d1 projection
// 142 each, in the projection alone 140. The +0x5d1 dot through dot_product2d 148, with cross_product2d 138.
// F616 kept cross_product2d(forward, requested) for the side test, 136 alone or with the component dot at +0x5d1.
// The left vector is (-forward.j, forward.i), so the sign is the same. Avoidance now occupies +0x78 and left
// +0x84. The +0xab displacement is 0x1f8 as in retail. The 2825 bytes include seven bytes of trailing fill.
// copy_vector on the requested input 602, on both normalization inputs 658, on all requested copies 602,
// on the forward copy 136 or both outputs 198. Fixed-size memcpy for both normalization inputs 136.
// Component limit loop 259, scaling in the loop 261, vector3f_scale before the loop 259, vector3f_assign
// on the limited products 220. Descending velocity loop 210, explicit path modes 136, s_actor_moving path
// and s_ai_object status 136 each. Copying the input only for an in-place rotation gave 484 with scalar
// rows, 484 with dot_product2d and 486 with dot_product2d_stepwise. The scalar copy grew the frame to 0x5c4.
// AC761. Both forward components read once in planar_vector_in_forward_frame 130.
// The second normalization now squares i first. Only those six instructions change,
// first remaining difference +0x25f. Held as a patch for a gain below eight.
// Boolean success from function_29cc7e 136, function_30bf0 inside it 854 (caller
// 0x1f38c0 loses), more clear-and-normalize pairs through function_29cc7e 991.
// Named projection fraction with dot_product2d 138, planar inputs 136, ordinary
// and stepwise rotation rows 338. Both query flags output-only 667, one optional
// obstacle pointer throughout 520, nullable facing source 499. Control record at
// +0x654, short path selector local, final status byte and memcpy outputs 136 each.
// Component dot on the left axis 162 (left moves to +0x78), on the basis components
// in both rotations 333. Shared rot2d_sc 153. Left through point2f_set 142, forward
// through vector3f_assign 538, output through scale_particle_vector_2b 195.
// Both rows through vector3f_assign with the forward components read once and the
// moving vector read directly 332, with all four components read once 130.
// F636. Both planar inputs through dot_product2d in both rows 131, first +0x25f. Held as a patch,
// five below the starting score. Scaled columns 365, cosine and perpendicular parts 288, scaled axes 392.
// Including the facing projection 133, stepwise 132, direct forward reads 133. With the left axis for
// the side test too, ordinary dots 143 and stepwise dots 142. Shared stationary path 538, arrival
// result 553, combined contact or tilt 650, velocity validity from the stored flag 513 or length 516,
// nested path permission 136. Shared path mode 365, selected entry 265, mode from both conditions 161,
// heading eligibility 449, terminal setter return 136. The offset still survives the facing call in EBX.
// Both projections with left stores first and the speed threshold before the facing dot 111, first
// +0x2a3. Selecting the path entry on that form 246, the node directly 120. Held as patches, NOT kept:
// order and one-use reads. The rotation products, side test and both offset loads still differ.
// F646. A distinct result for both rotations 121, with both forward components read once 115.
// Separate request 323, rotate into the final output 409, separate result with direct planar
// dots 121. DATUM, OBJECT_DATUM_GET, both together or object_header_get 136 each on the old body.
// From 115 the side dot 125 swaps the slots, the facing dot 117, direct path correction 136.
// Facing dot with left stores first and early threshold 95, first +0x2a3. Held as a patch,
// NOT kept: store order and a one-use field read.
// M3 lane 5 r333 (fast screen, control 115). The parts: left stores first alone 109 (+0x2a3), the
// early threshold alone 105, both 99, with the facing dot 95 (re-measured; the dot's arguments in
// either order 95). Left on 95: the side test, the 1f99d0 argument setup (index in ECX, retail EAX),
// the 0.9 block's store schedule, and the tail (the actor offset reloaded once into EBX for both
// setters where retail reloads it into EDX at each and pops before the last). On 95: the side test as
// a dot of the left vector with the request (either argument order) 108: the side test becomes
// retail's, but the left and avoidance vectors swap homes (+0x78/+0x84); with the avoidance vector
// declared beside the left one 108; the side test written out as left.i * request.i + left.j *
// request.j 137. Body unchanged at 115.
// m3 lane 5 r336 (fast screen, control 115). The path entry's offset named where it is computed, as
// the sibling 0x29a190 writes it, 107 (first +0x25f; one-use part); the mode cleared ahead of the 0.9
// block's rotation 110; both 102. On r333's 95 with both 88 (first +0x18f): the second normalisation
// now stores j before i. Adding the left-vector side dot 101 (the homes swap again). The tail's actor
// offset is coloured EBX at a low priority where retail leaves the tail piece in memory; a
// forced-ranking search on the 88 form found no single decision below 88. The three flags declared
// ahead of the lookups 124; the setter's test with a braced body 115 (same code). Body unchanged.
// M3 lane 15 r241 (reduced-image screens with 0x29c860 and 0x29cb10 MATCH; control 115 at 2825 B, +0x25f): the path
// correction as one ternary initialiser 136 (2814 B); the object's +0x88 vector dotted with local_11 as one expression
// 119 (2825 B); the speed vector declared after the left vector 131 (first +0x218); the request's length read ahead of
// its copy and normalisation 600 (2814 B); the turn angle call written into its store after the side test 124
// (2825 B); local_12 through vector3f_scale re-measured 180 (2798 B). Body unchanged.
// F654. Normalizing the output heading before taking the fixed basis 610, with the left dot 616.
// Selecting the basis by value 280 or 296 with that dot. Separate settings and candidate scopes
// with the left dot 125, still swapping +0x78 and +0x84. Distinct early and requested directions
// 126 or 136 with the dot. One normalization after choosing the heading by priority, by path mode
// or by pointer 623, 591, 577. Both rotations through function_1f8510 711. Correction inside the
// path arm 229, rotation or correction there 480, explicit terminal and intermediate types 115.
// Rotating on leaving path mode restores the second rotation 110. NOT kept: five gained and
// the mode is tested just after the candidate can clear it. Both final setters still use EBX.
// F660. Active arm first with the left stores first, early +0x44 read, both planar dots,
// earlier mode reset, named path offset and in-place rate limit 2 at 2825 bytes. NOT kept:
// arm and statement order, one-use names and scope. Only the two reloads after obstacle_list_group
// differ. Retail reloads the short mode into EDI from +0x5c before the list in ESI from +0x60.
// On that form a read-only list, the candidate input type or testing the pointer after clearing
// it 2 each. Fill through the pointer 8, separate consumer views 8 each, build first 61, publish
// after grouping 429, guard with the selected list 329 or select it at the join 397.
// Initial path or local mode 430/426, enum 41, turn eligibility before the list 395. Separate
// requested and resulting modes at the join 249 or before setup 403, after the turn or correction
// 8. Typed location fields with a separate or conditional refresh 135. Exit before the last setter
// 2, tilt arm first 205. Inactive arm first or a flat four-way branch 95 restores EDI first but
// swaps +0x78 and +0x84 and keeps EBX for both setters. Positive settings gate 518, shared idle
// reset 523, steering eligibility first 544/554.
// Read the disable flag just before taking the address 8 or with the heading inputs 433.
// Conditional location refresh on the Boolean flag 2, still ESI before EDI.
// M3 lane 16 r290 (115, unchanged). NOT kept, a 2 form (2825 B, 0x29c860 and 0x29cb10 still match): it needs
// statement order, swapped arms and one-use names, which stay only with a match. Steps: left vector stored ahead of
// the forward copy, +0x44 read ahead of the flag, facing dot through dot_product2d, the path entry's byte offset
// named, mode cleared ahead of the 0.9 rotation 88; on that the outer test as `+0x5d0 && !+0x5d2` with the main arm
// first 36 (the tail is then retail's); the side test as dot_product2d of the left vector with the request 8; the
// +0x60 rate limit applied to the speed itself, without its own local, 2. Left over: retail reloads the mode (EDI)
// ahead of the obstacle pointer (ESI) before the `mode == 1 && +0x278` block, ours the reverse; a forced-ranking
// search closes it with one tie at that block, so nothing else differs. The three parts that are no steering, on
// main's body: rate limit 115, side dot 125, facing dot 117; rate and side 125, rate and facing 117, side and
// facing 127, all three 127. On the 88 form: 0x1f9760's success arm last 431, both arm pairs swapped 461. On the 36
// form: side test as left.i with forward.i 60. On the 8 form: no named path offset 10, +0x44 in place 18, facing
// dot written out in five orders 6 each, arguments swapped or stepwise 8, side test named 276, angle first 26,
// length after the velocity copy 8, avoidance pointer named 8, forward copy first 14, mode store late 13, scale
// declared ahead of the drag call 318, mode arms swapped 97. On the 2 form, 2 each: mode, movement, obstacle
// pointer or flag declared at the top or at the arm's top, other names for the mode and the obstacle pointer, the
// bytes at +0x44d, +0x478, +0x4d5, +0x5d0, +0x5d2, +0x278 and +0x53a in other spellings, nested flag tests, the
// speed sum split two ways, `x == NULL`, component stores, a const left vector. Higher on the 2 form: outer test
// against `true` and `false` 481, status flag from `!= 0` 444, side dot written out 58, 58, 52, dot named 8, side
// test as `!(x <= 0)` 270, flags in another order 5, direction local to each block 15, velocity pointer 8, +0x50
// limit named 114, turning test named 8, +0x660 store as an if/else 20, the tilt test named and stored 506, mode
// set first in its arm 624, the arm's fallback taken from the forward copy 81, the direction copied later 5, the
// speed error named 8, path result as an if/else 45, path entry pointer 208, scaling through vector3f_scale 153,
// scale and clamp in one statement 105, paired per component 99, counts cleared in one chain 6, `*arg_7` set ahead
// of the call 487, first flags reversed 4, tag getter after the flags 8. Const reference to the mode or the
// obstacle pointer, six forms, and one read of a parameter through its address, seven of eight forms, 8 each; the
// eighth, the movement parameter, 23.
// M3 lane 13 r260 (reduced-image screens with 0x29c860 and 0x29cb10 MATCH; control 115). On the 2 form (NOT kept,
// see above: statement order, swapped arms and one-use names). The path settings and the avoidance record each
// declared in its own block, no shared storage 8 (+0x18f), both in one block 8; separate blocks with the resulting speed kept
// in one variable from the call to the store 2, the cleanest 2 form so far. On the 2 form: the rotation helper
// normalising its own result 2, with separate records 8; the flattening of both headings written out ahead of
// normalize3d 8; the speed clamp from 0.0f minus the limit 2, as a ternary 2, with separate records 8; the rate
// limit as one expression 22, as a ternary 22, as a ternary then added in place 2, with separate records 28, with
// the clamp 22; one speed variable 2, also with `+=` 2, with the rate limit and the clamp 22; the drag limits set in
// each arm 4. On separate records with one speed variable: the turn bit set with `|=` 2, cleared through a local 8,
// cleared with a plain assignment 2, either or both through bit-fields 2 each; the component clamp as a ternary 2,
// set in place 106 (2807 B); the planar rotation reading members directly 8, its left vector from the pointer 2, a
// full left vector 8; the path entry as an indexed array 10, the +0x290 vector through one pointer 8, both 10;
// 0x2c0d60's first parameter moved to ninth 2 (0x2c0d60 itself 702 -> 738). Reading: the two reloads flip if one
// more value number is free, or one fewer split value is made, before the mode is split. Body unchanged at 115.
// F668. Separate settings and avoidance scopes with one resulting speed 2. Only the
// reloads before the mode test differ. Retail saves the mode on both heading paths,
// reads +0x478 before storing the list address and reloads EDI before ESI after grouping.
// NOT kept: arm and statement order, early threshold and named offset require a match.
// On 2, typed vehicle, settings, actor or all three 2 each. Facing flag before the
// threshold 2, direct or conditional facing result 437/432, vehicle status by result 661.
// In-place rotation on the direction or movement 17/73, tilt in the movement slot 288.
// copy_vector on both +0x290 fallbacks 8, on both facing inputs 399. Omit the second
// +0x4d5 test 386 (retail reads twice). Mode before heading selection 453, control
// history as turn and speed pairs 135, paired flag or height clears 2 each.
// Clear the five words together 335 or in pairs 6. Settings beside the list 2, address
// on enable 10. Validity from normalization 446, optional path heading 516, direct
// angle store 26. Typed location 2, signed index into the actor points 2 or direct
// subscript 10. Inactive arm first 95 (right reloads but swapped vector slots and EBX
// at both final flag writes). Shared fallback 500 (one fewer call).
// Request via length_sq3f 2, unit speed in its own arm 12, projected speed divided in
// place or previous speed added in place 2 each. Step limit read once 29 or on positive
// speed 28, prior speed once 30, dot3f in the speed expression 30.
// On 115, one speed through drag, through drag and rate, or the typed path without
// the named offset 115 each. Step limit read once 128. Body unchanged.
// @retail 0x29cbb0
void function_29cbb0(long arg_0, long arg_1, vector3f const *arg_2, vector3f *arg_3,
	short *arg_4, vector3f *arg_5, bool *arg_6, bool *arg_7, short arg_8)
{
	byte *local_0 = (byte *)actor_get(arg_0);
	s_slot_object_view *local_1 = object_get(arg_1);
	byte const *local_2 = (byte const *)function_1e5450(arg_0, *(long *)local_1);
	bool local_3 = false;
	bool local_4 = false;
	bool local_5 = true;
	vector3f direction;
	*(bool *)(local_0 + 0x6d1) = false;
	if (arg_8 == 0)
	{
		*(real *)(local_0 + 0x654) = *(real *)(local_0 + 0x65c);
		*(real *)(local_0 + 0x658) = *(real *)(local_0 + 0x660);
	}
	if (local_1->type == 1)
	{
		if (*(byte *)((byte *)local_1 + 0x34c) > 0)
		{
			local_3 = true;
			*(bool *)(local_0 + 0x5d0) = false;
		}
		else if (0.7f > *(real *)((byte *)local_1 + 0x370))
		{
			local_3 = true;
			if (0.8f > *(real *)((byte *)local_1 + 0x84))
			{
				direction = *(vector3f *)((byte *)local_1 + 0x7c);
				direction.k = 0.0f;
				if (function_30bf0(&direction) > 0.0f)
				{
					*(bool *)(local_0 + 0x5d0) = true;
					vector3f_scale(&direction, 3.0f, (vector3f *)(local_0 + 0x5ec));
				}
				else
					*(bool *)(local_0 + 0x5d0) = false;
			}
		}
	}
	point3f local_7;
	function_b9dd0(arg_1, &local_7);
	vector3f local_8 = *(vector3f *)(local_0 + 0x290);
	if (function_29cc7e(&local_8) == 0.0f)
		local_8 = *g_4687a8;
	if (*(bool *)(local_0 + 0x44d))
		*(bool *)(local_0 + 0x6d2) = true;
	vector3f local_9 = *arg_2;
	if (function_29cc7e(&local_9) == 0.0f)
		*(bool *)(local_0 + 0x5d0) = false;
	real local_10 = magnitude3d(arg_2);
	vector3f local_12 = *g_4687a4;
	vector3f local_11 = local_8;
	vector3f local_13 = {-local_8.j, local_8.i, 0.0f};
	if (!local_2)
		*(real *)(local_0 + 0x660) = 0.0f;
	else if (!*(bool *)(local_0 + 0x5d0) || *(bool *)(local_0 + 0x5d2))
	{
		*(real *)(local_0 + 0x660) = 0.0f;
		function_29cb10(arg_0, arg_1, (point2f *)&local_8, &local_11);
	}
	else
	{
		vector3f local_14;
		if (function_1f9760(arg_0, arg_1, &local_7, local_10, &local_5, &local_4, &local_14))
		{
			*(real *)(local_0 + 0x660) = 0.0f;
			function_29cb10(arg_0, arg_1, (point2f *)&local_8, &local_11);
			*arg_7 = true;
		}
		else
		{
			if (local_4)
			{
				local_14.k = 0.0f;
				if (function_30bf0(&local_14) == 0.0f)
					local_4 = false;
			}
			bool local_16 = *(bool *)(local_0 + 0x5d1);
			if (local_16 && (((vector3f *)(local_0 + 0x5f8))->j * arg_2->j + arg_2->i * ((vector3f *)(local_0 + 0x5f8))->i) / local_10 > 0.5)
				local_16 = false;
			vector3f movement;
			short local_17;
			if (!local_16 && !(*(real *)(local_2 + 0x44) > local_10 && *(bool *)(local_0 + 0x4d5)))
			{
				local_11 = *arg_2;
				local_11.k = 0.0f;
				if (function_30bf0(&local_11) == 0.0f)
					local_11 = *(vector3f *)(local_0 + 0x290);
				local_17 = 1;
			}
			else
			{
				direction = *arg_2;
				local_17 = 0;
				if (local_16)
					local_11 = *(vector3f *)(local_0 + 0x5f8);
				else if (*(bool *)(local_0 + 0x4d5))
					local_11 = *(vector3f *)(local_0 + 0x4d8);
				direction.k = 0.0f;
				local_11.k = 0.0f;
				if (function_30bf0(&local_11) == 0.0f)
					local_11 = *(vector3f *)(local_0 + 0x290);
				if (function_30bf0(&direction) == 0.0f)
					direction = local_11;
				planar_vector_in_forward_frame(&direction, &local_8, &movement);
				function_30bf0(&movement);
			}
			s_obstacle_list local_21;
			s_obstacle_list *local_22 = &local_21;
			union
			{
				s_path_settings local_23;
				s_298c46 local_24;
			};
			if (*(bool *)(local_0 + 0x478))
				local_22 = NULL;
			else
			{
				function_1f9240(arg_0, &local_23);
				local_21.group_count = 0;
				local_21.count = 0;
				local_21.flag0_count = 0;
				local_21.flag3_count = 0;
				*(short *)local_21.unknown08 = 0;
				function_2c0d60(0, arg_0, true, &local_23, &local_21, 0, &local_7, 20.0f, arg_2, arg_1, NONE);
				obstacle_list_group(&local_21, *(real *)(local_2 + 0x14));
			}
			if (local_17 == 1)
			{
				function_26c180(arg_0);
				if (*(bool *)(local_0 + 0x278) && *(long *)(local_0 + 0x28c) != NONE)
				{
					real local_angle = function_11cd20((vector2f *)&local_8, (vector2f *)&local_9);
					local_24.field_0 = cross_product2d((vector2f const *)&local_8, (vector2f const *)&local_9) > 0.0f;
					local_24.field_4 = local_angle;
					local_24.field_1 = false;
					local_24.field_8 = 1.0f;
					local_24.field_1a[10] = true;
					function_299460(arg_0, &local_24, (s_298c30 const *)local_2, &local_7, &local_8, &local_13,
						*(real *)(local_2 + 0x20), (s_29946c const *)local_22);
					if (0.9f > local_24.field_8)
					{
						planar_vector_in_forward_frame(&local_9, &local_8, &movement);
						local_17 = 0;
						function_30bf0(&movement);
						function_1e4290(arg_0, false);
					}
				}
			}
			real local_26 = 0.0f;
			if (local_4 && local_17 == 1)
				local_26 = function_1f99d0(arg_0, arg_1, (short)!local_5,
					(point2f const *)(local_0 + 0x548 + *(char *)(local_0 + 0x53a) * 0x1c),
					(point2f const *)&local_7, (point2f const *)&local_14, local_22);
			function_29c860(arg_0, arg_1, local_26, (point2f *)&local_8, (point2f *)&local_11, &local_11);
			real local_27 = 1.0f;
			if (local_17 == 0)
				local_12 = movement;
			else
			{
				real local_28 = function_1f9e70(arg_0, arg_1, (point2f *)&local_7, (vector2f *)&local_9,
					(vector2f *)&local_11, (vector2f *)&local_8, local_4 ? (vector2f *)&local_14 : NULL, local_10, local_17 != 1);
				real local_29 = *(real *)((byte *)local_1 + 0x90) * local_11.k;
				local_29 += *(real *)((byte *)local_1 + 0x8c) * local_11.j;
				local_29 += *(real *)((byte *)local_1 + 0x88) * local_11.i;
				real local_30 = *(real *)(local_2 + 0x68);
				real local_31;
				if (local_30 > 0.0f)
					local_31 = *(real *)(local_2 + 0x6c);
				else
				{
					local_31 = 4.019999980926514f;
					local_30 = 6.0f;
				}
				local_27 = (local_28 - local_29 / local_30) * local_31 + local_28;
				if (local_27 > 0.0f && *(real *)(local_2 + 0x60) > 0.0f)
				{
					real local_33 = local_27 - *(real *)(local_0 + 0x658);
					if (local_33 > *(real *)(local_2 + 0x60))
						local_33 = *(real *)(local_2 + 0x60);
					local_27 = *(real *)(local_0 + 0x658) + local_33;
				}
				*(real *)(local_0 + 0x660) = 0.0f > local_27 ? 0.0f : local_27;
				if (-*(real *)(local_2 + 0x50) > local_27)
					local_27 = -*(real *)(local_2 + 0x50);
				else if (local_27 > *(real *)(local_2 + 0x50))
					local_27 = *(real *)(local_2 + 0x50);
				local_12.i = 1.0f;
			}
			local_12.i *= local_27;
			local_12.j *= local_27;
			local_12.k *= local_27;
			local_12.i = function_29c8b1(local_12.i);
			local_12.j = function_29c8b1(local_12.j);
			local_12.k = function_29c8b1(local_12.k);
			*arg_6 = false;
			*(short *)(local_0 + 0x664) = local_17;
		}
	}
	*arg_4 = 0;
	*arg_3 = local_11;
	*arg_5 = local_12;
	if (*arg_6 || !*(bool *)(local_0 + 0x5d0))
		function_1e4290(arg_0, false);
	if (local_3)
		function_1e4260(arg_0);
}
