#include "unknown_11c920.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
#include "globals.h"
#include "slot_handler.h"
#include "unknown_26c380.h"
#include "unknown_2c0d00.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

struct s_298c30
{
	byte field_0[0x20];
	real field_20;
	real field_24;
};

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

// @retail 0x298c30
void function_298c30(long arg_0, s_298c30 const *arg_1, real arg_2,
	real arg_3, s_298c46 *arg_4, point2f const *arg_5)
{
	s_slot_object_view *local_0 = object_get(arg_0);
	bool local_1 = arg_4->field_4 < 0.0f;
	bool local_2 = arg_3 > 0.0;
	real local_3 = 10.0f;
	real local_4;
	if (local_0->type == 1)
	{
		local_4 = *(real *)(g_4e3b44[(*(long *)local_0) & 0xffff].bytes + 0x1f4);
		if (local_4 <= 0.0f)
			local_4 = 15.0f;
	}
	else
		local_4 = 15.0f;
	if ((local_1 || arg_4->field_1) && local_2)
		local_3 /= (arg_3 / local_4) * 0.5f + 1.0f;
	if (local_1 || arg_4->field_1)
		local_3 /= arg_1->field_20 * arg_2 * 0.03333333507180214f + 1.0f;
	if (arg_4->field_1)
		local_3 *= 0.8f;
	local_3 = (real)(local_3 / (fabs(arg_4->field_4) * 0.2f + 1.0f));
	if (arg_5)
		arg_4->field_8 = (arg_4->field_c.y * arg_5->y + arg_4->field_c.x * arg_5->x + 3.0f) * local_3 * 0.25f;
	else
		arg_4->field_8 = local_3;
}

s_298c46 g_5047f8[8];
short g_504938;

__forceinline real function_298df3(point2f *arg_0)
{
	real local_0 = (real)sqrt(arg_0->x * arg_0->x + arg_0->y * arg_0->y);
	if (!(0.0001f > fabs(local_0)))
	{
		planar_scale((vector2f *)arg_0, 1.0f / local_0, (vector2f *)arg_0);
	}
	return local_0;
}

real function_50650(real cosine);
__forceinline void function_2994a1(point2f const *arg_0, real arg_1, point2f const *arg_2, point2f *arg_3);
inline void point2f_set(point2f *point, real x, real y);
/* the planar distance of 0x298d90's loop; retail rounds the root to a real and holds it at long double width
   before the real it returns (the two differences are popped after the root and the stored distance stays
   loaded for the radius compare) */
static __forceinline real dist2d_298(point2f const *a, point2f const *b)
{
	double dx = (double)a->x - b->x;
	double dy = (double)a->y - b->y;
	long double w = (real)sqrt(dy * dy + dx * dx);
	return (real)w;
}

/* a planar rotation by a given sine and cosine */
static __forceinline void rot2d_sc(point2f const *in, real s, real c, point2f *out)
{
	point2f_set(out, c * in->x - s * in->y, in->y * c + in->x * s);
}


__forceinline void function_2992ba(bool arg_1, real const *arg_2, point2f const *arg_3,
	point2f const *arg_4, long arg_5, s_298c30 const *arg_6, real arg_7, real arg_8, point2f const *arg_9, point2f *arg_10)
{
	point2f &local_0 = *arg_10;
	g_5047f8[g_504938].field_4 = *arg_2;
	g_5047f8[g_504938].field_0 = arg_1;
	if (*arg_2 < 0.0f)
	{
		local_0.x = arg_3->x * -1.0f;
		local_0.y = arg_3->y * -1.0f;
	}
	else
		local_0 = *arg_3;
	g_5047f8[g_504938].field_1 = local_0.y * arg_4->y + local_0.x * arg_4->x < 0.0f;
	g_5047f8[g_504938].field_c = *arg_3;
	function_298c30(arg_5, arg_6, arg_7, arg_8, &g_5047f8[g_504938], arg_9);
	g_5047f8[g_504938].field_18 = g_504938;
	g_504938++;
}

// score 0 (was 305): matches (m3 lane 14 r200). GB r66's lead below (score 3, held as a patch: the global count
// kept in g_504938 through the body, the distance and rotation helpers, the normalisation through planar_scale and
// the quarter-turn arms written per side) with the distance helper rounding the root to a real held in a long double
// local before its real return: retail's root comes before the pops of the two differences and its distance store
// keeps the value loaded for the radius compare (the header float root left those pops ahead of the root, 3; the
// root returned straight as a real, as a double or through a real local stores and reloads the distance, 191; the
// root in a double local compared directly gives the pops and the kept store but a frame rounded to 0x68, 131;
// in a long double local compared directly, 18: the distance home then has four references and sorts after the
// two arc-cosine argument homes). Earlier notes follow.
// Earlier first line (305): m3 lane 1 r129 lead 310 plain / 284 fast below, not kept. The 0x64 frame and seven-argument cleanup agree. Unity uses XMM1 here and XMM2 in retail. The cosine spill and candidate ordinal still differ.
// GB r11 lead, held as a patch (not kept: the forms are kept only with a byte match): 256 against 305: frame 0x64, `ret 0x1c`, entry through +0x163 (unity in XMM2, global count in BP, outer counter in EBX) now match retail; loop-head distance compare/order, near cosine/sine spill slots (+0x14/+0x28 vs +0x28/+0x1c) and `cos*y` operand order, second normalization store order, and emitter angle load remain.
// MiniMax G (11-20): no new form, no lower score (305, 1732 bytes, retail 1732): the near arm's y row written as one
// expression (arg_3->x * local_12 + arg_3->y * local_11) takes the y row in SSE as retail does, but the cosine goes into
// the register and the facing y into the memory operand (retail the other way round), the y*cos product moves after the
// sine branch (retail hoists it before) and the two field_c stores come out reversed: 365 (1745 bytes), the same code with
// the sum staged or written with the y term first. Copying the facing vector into two locals keeps the products on x87 at
// 374 and 375, and holding the trig pair in a local point2f measures 382; the staged x*sin first form measures 365. The
// first difference is still the constant 1.0f in XMM1 where retail keeps it in XMM2, and the candidate count is still a
// byte against a short.
// MiniMax R (11-20): no new form, no lower score (305, 1732 bytes, retail 1732): the first difference is still the
// register that carries the constant 1.0f, which this build loads into XMM1 where retail loads it into XMM2, and the
// reciprocal copy and the two product registers follow that one choice, so the float register assignment of the whole
// function turns on it; the near arm also keeps the cosine on the x87 stack where retail spills it to a float slot and
// takes the y row in SSE, and the candidate count is a byte here against a short in retail. A permutation search over
// the body (four tries in 399 s) reached 301 only by naming the constant and the index, a form not kept.
// MiniMax D (11-20): no new form, no lower score (305, 1732 bytes, retail 1732). The first difference is still the constant
// 1.0f, which this build loads into XMM1 where retail loads it into XMM2; the reciprocal copy and the radius load then swap
// with it, so the whole float register assignment of the function turns on that one constant. Four source-order trials moved
// the negation of the radius ahead of the normalization (342, the negation materialised early), moved the endpoint block ahead
// of it (368, the frame restructures and the first difference moves to +0x3), swapped the y row's addend order (305, identical
// code, MSVC canonicalises the commutative add) and copied the facing vector's two components into locals (387, the frame
// grows to 0x70). Swapping the two multiplications in the normalizing helper measures 307.
// The near arm still differs in kind: this build keeps the cosine on the x87 stack and computes y*cos on x87 into a float
// slot, while retail spills the cosine to a float slot and computes y*cos with mulss (the y row in SSE) and keeps the x row
// on x87; the cosine's float rounding is what decides which of the two rows is evaluated in SSE.
// The candidate count is a byte here (the count in BL, the endpoint index in BP) where retail has the count in BP and the
// index in BX; as a short the count measures 469 at 1686 bytes (the length no longer matches retail and the caller
// 0x29a190 regresses), as earlier rounds recorded. Body restored to the kept form.
// Earlier header (305, was 305), merged into the note's first line: the 0x64 frame and seven-argument cleanup agree. Unity uses XMM1 here and XMM2 in retail. The cosine spill and candidate ordinal still differ.
// Earlier score 305 (was 305): The 0x64 frame and seven-argument cleanup agree. Unity uses XMM1 here and XMM2 in retail. The cosine spill and candidate ordinal still differ.
// MiniMax B (11-14): no new form, no lower score (382): retail carries the constant at +0x57 in xmm2 where this build
// carries it in xmm1, which then swaps the product registers, retail's counter is in BX where this build's is in BP, and
// the body is still 40 bytes shorter than retail's (1692 against 1732); the normalizer's two products follow the source
// order (x then y), and swapping them moves the x product into the copy register for 384, so the register choice is the
// whole difference there.
// MiniMax S (11-11): the far arm's rotated point now has storage of its own, as retail keeps it at +0x44/+0x48 while the
// difference vector stays at +0x3c/+0x40, and the sine argument is negated in double, which is retail's `fld` of the wrapped
// angle followed by `fchs`. The frame is now 0x64 as retail's and the score falls to 382. Still differs: the entry schedule,
// the normalized XY/magnitude homes and 40 bytes of length.
// MiniMax B (11-13): no new form, no lower score (382): the first difference is the carrier of the constant at +0x57
// (xmm1 here, xmm2 in retail), which then swaps the product registers, and the function is 40 bytes short of retail;
// the normalizer's two products follow the source order (x then y, as here) and swapping them moves the x product into
// the copy register for 384, so the difference is the register choice alone; the entry schedule, the normalized XY and
// magnitude homes and the candidate width are the rest.
// MiniMax I (11-15): no new form, no lower score (382): a permutation search over this body (4 tries in 327 s) found nothing
// better than its own baseline, and writing the far arm's difference vector as two statements measures 382 again (same code);
// what is left in the near arm is that retail keeps the loop distance on the x87 stack for its compare (`fst` of the magnitude,
// then `fld` of the threshold and `fcompi st(1)`) while this build pops it (`fstp` of the magnitude) and compares a reloaded
// float, and the body is still 40 bytes shorter than retail's.
// MiniMax R (11-16): no new form, no lower score (382): the first sum still lands in xmm3 where retail keeps it in xmm0, retail keeps the normalized XY in xmm1 and xmm3 where ours uses xmm2 and xmm4, and the inner cursor, the wrapped angle and the candidate width still take other homes.
// 1732 bytes, frame 0x64 and `ret 0x1c` as retail. First +0x57
// loads unity into XMM1 instead of XMM2. Near cosine precision, inner cursor,
// wrapped-angle homes and candidate width differ.
// Earlier 382 (1692 bytes), after 393, 408, and 395 before the two fixes below.
// Earlier 393 (was 393; 408, and 395 before the two retail-evidenced fixes of b3C below): entry schedule and normalized XY/magnitude homes differ,
// frame 0x60 against retail's 0x64.
// MiniMax S (11-06): The first arg_7 plus arg_8 sum lands in xmm3 where retail keeps it in xmm0, so the
// two byte streams part company at the third instruction and the rest of the function is compared out of
// step; retail also keeps the normalized XY in xmm1 and xmm3 where ours uses xmm2 and xmm4. Splitting the
// sum into two statements or two scalar locals did not move the register choice.
// M3 lane 10 r86 (fast with 0x299460, 0x298c30, 0x29a190, 0x29cbb0; kept form confirmed plain, 0x29a190 MATCH): retail takes the loop
// distance's differences on x87 unrounded (`fld [centre.x]; fsub [point.x]`, both rows, no store between subtract and square); ours
// subtracted x in SSE from a register copy of the centre and rounded it. `(double)` on the centre in the root's differences 393 (kept,
// 1711 bytes, aligned 556 -> 373, masked 169 -> 145; the centre x stays in memory as retail). On it: the sine argument as `-(double)a : (double)a`
// 432 (1683); the near arm's y rows written cosine-first or x-first 393 (same code); the cast on the point side instead 393 (same code);
// `(real)` on both near-arm rows 393 (same code); the near arm's sine before its cosine 393 (aligned 374); the root's y term first 393
// (same code). On the old body: the emission helper in retail's
// store order (angle, side, facing, direction) 416 (1718) and 0x29a190 falls to 362; with the `(double)` root 420 (1698); the sine form
// alone 416 (1714); all three 440 (1678). Left: retail stores the near arm's cosine and sine as floats and takes the y row in SSE, the
// 16-bit candidate count in BP (byte here; a short count breaks 0x29a190), and one more frame slot.
// b3C (11-06), statement walk against retail 0x298d90..0x299451, fast with callers/callees (0x29a190, 0x298c30 stay MATCH):
// FIXED (behaviour): both 0x298c30 calls pass the endpoint distance local_9 (`mov edx, [esp+0x20]; push edx` at 0x29933d/0x2993ec reads the slot of
// `fst [esp+0x1c]` at 0x298f28; the ratio local_13 is stored at 0x29906d (`fst [esp+0x18]`) and is dead after the arccosine), ours passed the clamped ratio: 395 -> 414.
// FIXED (type): the outer endpoint counter is 16-bit in retail (`movsx esi, bx` 0x298ef4, `cmp bx, 1` 0x298f0a, `cmp bx, 2` 0x299435): short 414 -> 408.
// NOT fixed (precision): retail keeps dx/dy of the loop's distance unrounded on the x87 stack (`fld [esp+0x54]; fsub [esp+esi*8+0x64]`, 0x298ef0-0x298f22);
// ours subtracts x with `subss` and rounds it to a float slot. `double dx, dy` gives that head (400) but 0x29a190's frame grows to 0x588 (45).
// NOT fixed (precision): retail rounds the near arm's cosine/sine to float (`fstp [esp+0x28]` 0x298f66, `fstp [esp+0x1c]` 0x298f82) and takes the y row in SSE
// (`mulss xmm1, [esp+0x28]`); ours keeps both on x87. NOT fixed (type): candidate count is a short in retail (`inc bp`, `mov [0x504938], bp`), short 476, 0x29a190 684.
// Emitter stores in retail's order (angle, side, facing, direction) 427, 0x29a190 362; dropping the `&arg_0` read 401, 0x29a190 345.
// Earlier: Frame 0x64 agrees; entry loads, normalization homes and 0x18 versus 0x1c cleanup differ.
// The pointer-to-parameter trick for arg_3 is gone and the score is unchanged; the parameter's own use
// still differs from retail's stack home.
// frame 0x64 agrees; entry loads, parameter cleanup and normalization/trig homes differ.
// Earlier frame 0x68 forms: shared normalizer 433, unsigned count 437, unsigned endpoint 433, both 437, angle end pointer 457.
// Frame 0x64 agrees; entry loads, normalization homes and 0x18 versus 0x1c cleanup differ.
// Earlier shared normalizer 433; unsigned count 437; unsigned endpoint 433; both 437; angle end pointer 457.
// frame now 0x64; entry load schedule, point/magnitude homes
// and candidate arithmetic differ. Byte candidate count 417; byte endpoint 427;
// later center sum 444; early facing result 441; short angle count 433; both byte counts 408.
// Separate trig pairs 408; byte angle countdown 408; retained candidate entry 441;
// angle result from branches 408; separate evaluation scratches 425; general arm first 441.
// Signed byte candidate/endpoint/both 408/408/408; quarter-turn table loop 481;
// short facing result 430. Entry loads and 0x18 versus 0x1c return cleanup remain.
// Helper-owned/returned evaluation 425/425; native endpoint result 443; endpoint value 455;
// ratio value result 408; consuming angle cursor 416; side before distance 408; angle pair initialization 414.
// Native real fixed cosine/sine/pairs 409/430/420; general cosine/sine/pair 408/408/409;
// all cosines 408; all sines 430; all real trig 430. Original double APIs restored.
// On recovered frame: unused/direction/both formal carrier removals 409/408/409; normalized-point
// name/all point homes 408/408; early evaluation/angle workspace 408/408; dead-carrier removal with
// point names 409.
// Existing endpoint helper at negative/positive/both outputs 408/409/409; rounded distance/projection/ratio
// in double 442/444/445; native velocity fields 408; indexed endpoint observations 458. Entry loads,
// XY/magnitude homes and 0x18 versus 0x1c cleanup remain.
// Normalizer input snapshots 448; native normalizer/distance/both roots 443/408/448; snapshots with
// native distance root 448; void normalizer alone/with snapshots/with native roots 408/448/448.
// Original helper and body restored; entry loads, XY/magnitude homes and return cleanup remain.
// Round 341: Persistent endpoint displacement with separate workspace, shared magnitude and word counters 447/465/447/462; existing direction workspace 474/483/474/483. Original body/helpers restored.
// Native normalization-input/evaluation/candidate-direction library copies, pair/all combinations,
// plus native endpoint-array initialization 408/408/408/408/408/408/408/408. Original body and helpers restored.
// Complementary facing bool/byte/short/long 408/408/430/420; with complementary first endpoint
// 442/442/413/411. All restored; incoming object and normalized homes remain.
// Round 138: existing inline vector normalizer at input/direction/both 408/408/408;
// shared endpoint magnitude alone/with input/with direction/with both 407 each
// (frame 0x6c); existing outlined normalizer at both 549. One-point forms rejected;
// original helpers, calls and includes restored. Entry/XY homes and cleanup remain.
// Sum/direction/evaluation point-name order, eight combinations 408.
// Round 240: Shared normalizer factor-first, early uninitialized factor and role names,
// all seven combinations 408; native epsilon-rejection return 408. Internal magnitude/
// reciprocal lifetime forms do not recover entry/XY homes or cleanup; helper restored.
// Round 153 (fast): nullable point through its address (diagnostic) 427; short counters 471, with the point
// through its address 471 (the facing argument moves to EBX); point and facing through their addresses 427
// (ret 0x1c), with short counters 433.
// Round 68: split center around the object lookup with the unused carrier removed 409;
// shared displacement helper 438; direction declared first 409; component direction copy 450;
// entry/both magnitude captures 409/409; object-index address at entry 409 and at all uses 405
// (three-point gain rejected); unused input moved behind the stack inputs at definition/caller 444.
// DH round 234: complete cosine products/all sine products, with reused/separate second
// trig producers 442/408/442/408; those graphs with native word ordinals 471/471/471/472.
// All restored; entry/normalized homes and cleanup differ on the retail-size frame.
// Round 237: arccosine inline declaration, ordinary inline normalizer and ordinary inline
// candidate emitter, all seven nonempty combinations 408 each; all with queued-function
// noinline declaration 408. Original helper bodies and declarations restored;
// matched scoring and the shared-normalizer/caller controls stay 0/749/445.
// Round 240: Direct two-angle array indexing with angle/candidate/endpoint
// byte-byte-byte, short-byte-byte, long-byte-byte, short-short-byte,
// short-byte-short, short-short-short, long-long-byte and long-long-long
// domains: 408/408/409/458/417/471/463/495. Original cursor, counts and body restored.
// Round 251: candidate point/scalar snapshots 401/488; early direction publication 407/459; candidate plus facing snapshots 487/450; early publication with both 487/453. Seven-point best rejected; original helper and body restored.
// The 401 point-snapshot form gives 0x1c cleanup with frame 0x74 at 1733/1732 bytes; restored.
// Round 424: candidate snapshot with helper-owned point/returned point/scalar evaluation
// 445/445/431; each with void normalizer 445/445/431; point/scalar with ordinary inline
// emitter 713/431. All restored; nullable-input residency, XY homes and cleanup remain.
// DL201: optional scoring-input point captured at entry/after projection, by aggregate or
// library copy, direct selection 474/455/474/455; meaningful shared input receiver
// 445/466/445/466. All actual inputs, candidate order, helpers, source fields and
// inherited formal storage restored; entry/XY homes and 0x18/0x1c cleanup remain.
// Round 31 (lane 11): retail keeps the nullable point on the stack because its 16-bit counters
// (loop in bx, index in bp) take EBX/EBP and ESI holds the endpoint pointer; our byte counters
// free ESI, so the point comes in EAX (ret 0x18). Retail also takes the loop's point distance on
// x87 from the centre point's stack home; ours keeps the centre in XMM3/XMM4 (SSE difference,
// two extra homes). Short counters 471 (point back on the stack, facing pointer moves to EBX,
// 1680 bytes, frame 0x68); per-file two-point distance helper with dx/dy locals 411; both 450;
// separate rotated point in the angle loop 430, with short counters 473; the unused first
// parameter's address read removed 409 (and the caller 0x29a190 445 -> 699: LTCG drops the argument).
// Round 246: complete candidate-direction snapshot before publication with
// candidate/endpoint short-byte, word-byte, long-byte, byte-short, byte-word,
// byte-long, short-short and word-word counts 443/443/442/409/409/415/438/438.
// Byte/short gives 1736 bytes and 0x1c cleanup but frame 0x78. Original helper and body restored.
// Round 260: Double endpoint differences with byte-byte/short-byte/word-byte/long-byte/byte-short/byte-
// word/short-short/word-word carriers 437/513/513/510/451/451/515/515. Original distance, counters,
// helpers and body restored.
// Round 479: complete normalizer-square/distance-square/dot product parts,
// masks 1/2/4/3/5/6/7: 407/408/407/407/406/407/406; all plus named
// squared sums 402. One/two/six-point reductions rejected; helpers and body restored.
// Candidate input retained on normalizer/dot, all-part and named-sum graphs
// 405/405/405; named-sum graph with signed-word counters 444. Original input
// observations, helpers, counters and complete body restored.
// Lane 18 round 24 (fast): the two-angle loop as a plain index loop instead of the hand-written cursor and count-down
// 408 (identical code; kept: retail's cursor and count-down are MSVC's strength reduction of this loop); with retail's
// 16-bit counters (`inc bp`, `cmp bx, 2`): both short 471 (0x29a190 445 -> 699), endpoint index only 417 (1720 bytes),
// candidate count only 458 (0x29a190 699); named dx/dy for the loop's point distance 411 (1738 bytes).
// DH round 266: actual two-angle emission table with emission/candidate/endpoint byte-or-short
// ordinals, all eight combinations 562/543/578/564/562/543/578/564. Plain emission
// induction shrinks to 1556-1594 bytes and misses frame/entry/cleanup; original restored.
// DH269: Existing emitter side/angle/direction publication phase subsets 1/2/4/3/5/6/7,
// 404/412/408/409/404/412/411; evaluation followed by angle/direction/side/facing 395 kept,
// plain 395 at 1732/1732 bytes; caller 0x29a190 445 -> 389, no other user regresses.
// Entry stack load and 0x1c cleanup recover; first +0xa and normalized XY/magnitude homes remain.
// DH272: On the retained publication graph, center scalar/paired dot/distance-difference subsets
// 1/2/3/4/5/6/7 give 395/401/401/451/451/449/449; complete graph with named squared sum 449. Original point
// storage, expressions and every helper restored. Frame and cleanup agree; normalized XY/magnitude homes and
// center retention remain.
// Round 44 (lane 15, fast): retail takes the loop's distance on x87 from the centre point's memory home, with dx and
// dy live on the x87 stack, and keeps the outer counter in EBX with a dword spill compared through bx. Double dx/dy
// 437 (1712 bytes, aligned 243, masked 111, against 235 and 111); with both 16-bit counters 488 (1669, masked 108);
// centre built through an output-pointer inline 395 (same code), with double dx/dy, dy first 437; the difference
// through a named point 450 (1751); centre built from the input copy 398.
// Round 331: Inner-angle word with byte-byte/short-byte/byte-short/short-short outer counts
// 395/464/402/471; with scalar center 472; inner-angle long with byte-byte/short-byte/byte-short
// 411/486/409. Original counters, center, helpers and complete body restored; normalized XY/magnitude
// homes remain.
// DH295: Retained evaluation-first emitter with candidate/endpoint short-byte, byte-short,
// short-short, long-byte, byte-long, short-long, long-short and long-long ordinals:
// 464/402/471/442/420/481/444/457. All restored; normalized homes and entry sum remain.
// Round 318: Native endpoint-pointer traversal with ordered/equality end tests and
// byte/short/word/long candidate counts; 432/457/457/435/432/457/457/435. Original whole body and
// helpers restored.
// N324: Raw/bounded projection split with ternary/branch/ceiling-default/independent-bound producers,
// original then test-produced wrapped-angle sum 395/395/404/421/400/400/407/411. Original complete body
// restored; entry and normalized XY/magnitude homes remain.
// DL249: Center-before-object, copy-before-object, both, split-center around object,
// split-center plus input copy, normalization-before-object, normalization before center,
// and split center around both: 395/397/407/395/397/407/415/413. All original producers restored.
// AC486: Double magnitude sum/product/pair/full-product intermediates 395/453/395/453;
// matching endpoint-distance intermediates 402/442/402/442. NOT kept: precision/grouping
// forms do not match; original normalizer, distance, helper and whole body restored.
// N328: Object receiver after sum/normalization/endpoints/at projection, original then native velocity
// fields on the retained emitter graph: 395/407/434/436/397/407/434/448. Original receiver timing and
// body restored; entry sum and normalized XY/magnitude homes remain.
// DH310: Complete normalized scalar outputs/native point/library copy/component point, original/early-reject guard,
// 395/467/467/385/395/467/467/385. NOT kept: the unmatched 385 groups outputs in another point record;
// only SSE ranks improve, native XY/magnitude homes remain. Original helper and entire body restored.
// AC492: Emitter direction after facing/exhaustive facing/direct output formal
// 412/398/395; their three pairs 408/412/398, all 408; native signed evaluation point 402.
// Original emitter and whole body restored; entry sum and normalized XY/magnitude homes remain.
// M3 lane 13 r54 (fast): the normalizer helper's locals named magnitude/inverse 395 (same code); the loop distance
// through the existing vector2d_from_points2d + magnitude2d 450 (1751 bytes); the distance declared at function
// scope 395; the negated radius written inline in the first endpoint 436 (1711 bytes); the centre assigned by
// component 395. Retail keeps the loop distance in a stack home (fst, then fdiv from memory) and 16-bit counters.
// F348: Existing shared 2D dot at input-facing, velocity, endpoint and signed-facing
// consumers, then input pairs and all consumers: 410/395/395/395/410/410/410/410.
// NOT kept: shared real-result/operand-order forms do not match; original expressions,
// helpers and full body restored; entry sum and normalized XY/magnitude homes remain.
// Round 554: On evaluation-first emission and recovered seven-word cleanup, complete
// normalizer input/native-root/void-contract subsets 437/437/395/395/437/437/395;
// all with complementary early rejection 395. Original helper and body restored; every
// shared user unchanged. Entry sum and normalized XY/magnitude homes remain.
// Round 44 (m3 lane 2, fast with caller 0x29a190 at 389): both now return with `ret 0x1c`. Retail stores the
// centre's x at once (`movss [esp+0x50]`), takes dx/dy on x87 from it, and keeps 16-bit counters (outer in
// EBX, compared through bx; candidate count in BP, stored as a word). The loop differences as `(double)c - p`
// in the root 418 (1698 bytes); short candidate count 464 (1689; caller 699), with double dx/dy locals 445
// (1694; caller 698), with the `(double)` differences 513 (1646), plus a short outer counter 504 (1651); short
// inner-angle counter 395 (same code), with the short candidate count 464; all three short with double dx/dy
// 488 (1669; caller 698).
// M3 lane 9 r83 (fast): the point locals renamed by role (center/direction/endpoints/offset/angles/candidate) 395
// (same code: names move no slot here); the far branch's difference through the existing vector2d_from_points2d 407
// (1743 bytes); the loop distance through a file-local accumulating distance2d 451 (1751); the root summed y-first
// 395 (same code). Retail negates the inner sine's angle on x87 (`fld [angle]; fchs`), ours with SSE `0 - x`: the
// sine argument as `-(double)a : (double)a` 425 (1709 bytes, fchs as retail but the entry moves to +0x2); the sine
// as an if/else of two calls 419 (1715 bytes).
// M3 lane 6 r142 (fast; both now `ret 0x1c`): local_2 renamed `direction` 395 (same code); the loop distance's
// squared sum built in two statements before the root 395 (same code); a pointer to the emission entry in the
// first arm 431 (1695 bytes); each emission's y written before x 421 (1743 bytes); diagnostic: the arg_0 address
// read removed 401 (1728 bytes, cleanup 0x18, caller 0x29a190 697). Retail spills the first arm's cosine to
// [esp+0x28] and takes the y product in SSE before the sine; ours keeps both on x87. Original body restored.
// Lane 14 r60 (fast with caller 0x29a190, base 395/389; "no-home" = aligned count ignoring stack offsets, base 277): the first
// arm's y product named before the sine in both emissions 412 (1743 bytes, no-home 265); double difference locals in the
// root, y-first or x-first, 437 (1712 bytes, no-home 284, frame moved); both counters short 471 (1680 bytes, no-home 262;
// caller 699); short candidate count alone 464 (no-home 273; caller 699); short outer counter alone 402 (no-home 305);
// double differences with both short 488 (no-home 312; caller 698); all three 464 (no-home 292; caller 698); short counters
// with the named y product 449 (1695 bytes, no-home 243, the closest structure; caller 699).
// AC507: Existing point setter at sum/endpoint/fixed-rotation producers, subsets
// 1/2/4/3/5/6/7 then general rotation too: 457/458/489/485/524/541/561/593.
// NOT kept: all regress and grow; original producers, setter declaration and full body restored.
// Unified endpoint-side predicate for all orientation consumers, second/first polarity
// as bool/byte/short/long: 415/436/437/436/438/438/446/430. All regress;
// original predicates, counters, helpers, publication and whole body restored.
// P305: Twice-used fixed-turn sine angle, double/real, near-arm/endpoint lifetime,
// conditional/test-produced: 414/414/417/417/407/410/408/411. All regress; original
// whole body, normalizer, emitter and double trig inputs restored; native XY homes remain.
// M352: First-trig product pairs before second trig at positive/negative/general rotations,
// masks 1/2/3/4/5/6/7 397/399/414/395/397/399/414; complete paired products 497.
// NOT kept: early one-use products and changed real rounding do not match; original whole body restored.
// M359: Fixed-pair sine-first/general-pair cosine-first producer subsets 1-7,
// then all with a separate negative fixed pair: 405/405/405/421/403/403/419/419.
// NOT kept: unmatched schedules regress; original trig producers and complete body restored.
// DH324: Whole native output-record references at first/second/repeated emission,
// seven subsets then all native pointers: 413/413/431/432/450/450/468/468. Original destinations,
// helper, publication graph and complete body restored; entry/normalized homes remain.
// DH326: Positive-default evaluation output; negative arm from original/stored input,
// pointer/reference output formals and void/ignored-pointer result contracts:
// 420/420/420/420/434/434/434/434. Original emitter and complete body restored;
// entry sum and normalized XY/magnitude homes remain.
// M374: Existing emitter returns next ordinal, byte/short/word/long result with
// byte/short candidate count: 428/428/428/428/419/464/464/464. NOT kept: all regress;
// short/word/long results on short count regress caller 389 to 699. Original emitter,
// counters and whole body restored; entry and native XY/magnitude homes remain.
// Round 134 (m3 lane 8, fast with caller 0x29a190): the first arm's rows through a pointer-output rotate inline, field_4 stored first 418 (1743
// bytes), stored after 421; with the loop's rows through it too, named or inline 416/418; double sine/cosine parameters 439 (caller 405); rows
// written operand-first 418; y row first 416. Retail stores the centre's x before computing y (x and y share XMM0), ours keeps x in XMM3 with 1.0
// and the temporaries rotated one register against retail's.
// DH361: Existing normalizer epsilon decision as rejection/normalization bool/byte/short/long,
// eight at 395; the other normalizer user stays 719 and scoring stays exact. NOT kept: no match
// or native XY/magnitude-home recovery; original comparison, shared helper and full body restored.
// DH363: Actual candidate-record flags bool/bool, byte/byte, bool/byte, signed-char/bool, byte/signed-char,
// bool/signed-char, signed-char/byte, signed-char/signed-char: 395/401/401/395/401/401/401/401. NOT kept: no match;
// original byte/Boolean declarations, record layout, publications and complete body restored.
// DH365: Original-site complete endpoint-distance admission, bool/byte/char/signed-char/
// short/word/int/long: 395/395/395/395/395/395/395/395. NOT kept: nonexact one-use predicate forms; original
// body restored. Frame 0x64 and cleanup agree; entry and normalized XY/magnitude homes remain.
// DH368: Forward/backward standard copies at original input/positive-evaluation boundaries,
// eight non-original pairs: 410/494/517/410/494/517/517/517. NOT kept: all regress;
// five additional candidate-publication copy graphs excluded for added shared-global addresses.
// Original input/evaluation copies, global assignment, emitter and complete body restored.
// Round 57 (m3 lane 15, fast; brackets are aligned counts with stack homes and registers masked, base [180]; 0x29a190 now matches and must stay
// matched): (source error since fixed by b3C, see the note at the top of this block) retail passes the distance local_9 to 0x298c30 (`mov edx, [esp+0x20]; push edx` reads
// the slot of `fst [esp+0x1c]`), ours passes the clamped ratio local_13. Corrected alone 414 [174] (1727 bytes). On it: short outer counter, `(double)`
// differences in the root, y product named before the sine 374 [129] (1711), alone 408/424/414 [169/160/159]; short candidate count 509 [134] (1652), but
// the facing pointer then comes in EBX and 0x29a190 falls to 684; `&arg_3` read to stop that 436 [135] (0x29a190 127). Named `double dx, dy` locals give retail's
// loop head (`fsub [esi + 4]`, `fld st(0); fmul st(1); fld st(2); fmul st(3)`) 375 [129], but their alignment grows 0x29a190's frame to 0x588 (45). Emission
// helper in retail's store order (angle, side, facing test, direction, call, ordinal) on the 374 form 367 [98] (1711), the best here, with 0x29a190 still
// matched; without the y product and casts 416 and 0x29a190 362. Near arm on 367: (real) casts on both rows 366; dir fields in locals first 430, after the cosine
// 394, no product named 416; y row stored first 458; rotation in a point2f 367; sine as if/else 443. Retail stores the near arm's cosine and sine as floats and
// takes the y row in SSE; ours keeps both on x87. Inline distance through point pointers 395 (same code); dx/dy locals in it 451, delta point 450; 2-D normalizer
// with `fabs < eps`, else-zero and return 395 (same code), `local_1 * x` 395.
// M3 lane 10 r88 (fast with 0x29a190, 0x299460, 0x298c30, 0x29cbb0; base 393, aligned 373, masked 145): one sine/cosine pair
// declared at the loop top and used by both arms 393 (same code); the distance assigned without the `(real)` cast 393 (same code); the
// test written `field_24 > distance` 393 (same code); on a separate rotated point in the angle loop (re-measured 399, aligned 382): the
// emitter's stores in retail's order (angle, side, facing test, direction) 452 (1698 bytes, masked 124; 0x29a190 362: the entry no
// longer reads the object index first and the frame grows to 0x6c); that with the short candidate count 502 (1657, masked 140; 0x29a190
// 684). Re-measured on this base: cosf/sinf in the near arm 398; short candidate count 510 (1651, 0x29a190 684); separate rotated point
// with the short count 502 (aligned 267). Retail's far arm stores the rotated point to its own temporaries (0x44/0x48, not the
// difference's 0x3c/0x40) and keeps its x bits in EBX across the emitter, so the outer counter's EBX is spilled and arg_3's EDI is
// reloaded after the emitter; with a short count ours gives arg_3 EBX for the whole body and LTCG then passes it in EBX.
// M3 lane 10 r90 (fast with 0x299460, 0x29a190, 0x298c30; 0x29a190 MATCH throughout): nothing kept. Lead, 382 (plain-confirmed; frame 0x64 as
// retail, first difference +0x2 -> +0x57, aligned 373 -> 239, masked 144 -> 140): a separate rotated point for the far arm (the difference
// vector no longer reused) together with the sine argument as `-(double)a : (double)a` (retail's `fld [angle]; fchs` on x87 frees the negated
// angle's slot). Not kept: the casts change no value (a float negation and its promotion are exact), so they only steer; without them the
// separate point alone is 399 (re-measured), a rise, and the casts alone were 432 on an earlier body. With the pair, homes agree except
// one: retail keeps the wrapped angle at +0x14 and the clamp/normalizer/loop-cursor group at +0x18, ours the other way round. On 382:
// the angle element read at each use instead of local_21 (retail reads `[eax]` at every use) 381 (aligned 278; 400 on the old body); the
// wrapped angle as if/else 382, the near arm's or the far arm's sine/cosine without the `(real)` casts 382 each, the side selection as one
// nested ternary 382 (all same code); the root's differences as `(double)(a - b)` 417; descriptive names for the wrapped angle and the
// rotated point 382 (same code: names do not order the pair). Re-measured: the short candidate count 520 (0x29a190 684: its own entry
// convention changes).
// m3 lane 7 r150 (fast with 0x29a190, which stays MATCH, 0x29cbb0, 0x299460, 0x298c30; a one-link LTCG harness entered
// through 0x29a190/0x29cbb0 reproduces this body exactly: 393, and lane 10's 382/399/502/520): retail's extra frame dword is the
// wrapped angle, kept as a memory float at +0x14 and negated on x87 (`fld; fchs`) for the sine; every small slot below +0x30 sits
// 4 bytes lower here. Retail's second side (no ratio arm) lays the `2pi - x` arm first, here and in 0x299460. The wrapped angle
// tested as `local_21 >= 0.0f ? local_21 - 2pi : local_21 + 2pi` (retail's `comiss angle, 0; jb`) 393 (register-masked aligned
// 342 -> 330); the second side's ternary with the facing test negated 399; both 399; on lane 10's 382 lead (separate rotated
// point, double sine argument) the compare 382 (masked 169 -> 159), the compare and the negated test 388.
// Then: the side flag as `local_7 != 0` 397 (1700 bytes), as `local_7 > 0` 397 (other code); the outer loop tested `local_7 != 2` 393
// (new code); the facing test against `0.0f` 403; the inner loop tested `!= 2` and the second clamp as one nested ternary 393 (same code).
// M3 lane 10 r92 (fast with 0x29a190, 0x299460, 0x298c30; base 393, aligned 373, masked 145; 0x29a190 MATCH throughout): nothing
// kept. Retail spills the near arm's cosine to +0x28 before the sine argument's branch, forms `y * cos` in SSE ahead of that branch,
// stores the sine to +0x1c (the distance's slot) and takes the x row on x87 from the two float slots; ours keeps both values on the
// x87 stack across the branch (one frame slot fewer). Near x rows as `(double)local_11 * x - (double)local_12 * y` 391, only the
// cosine term cast 391, the y rows cast `(real)(...)` 393 (same code); field_4 stored between the cosine and the sine (retail's
// store position) or first 393 (masked 130, the same code as each other); all four near-arm trig values computed before the two
// emissions 365 (1743 bytes, masked 163: only the first pair then spills to float slots; hoisted declarations, not kept).
// Variants of that (re-measured 365): both cosines first, each sine at its emission 397 (masked 144); both sines first 372 (1713
// bytes, masked 148); the second pair before the first 365 (masked 155); cosines then sines 365 (masked 163). The positional drops
// (372/365/365/365) come with masked 148/155/163/163 against the base's 145 (shifted alignment, not retail's float-slot cosine).
// Other blocks: the wrapped angle as
// `local_21 >= 0.0f ? local_21 - 2pi : local_21 + 2pi` (retail's `comiss x, 0; jb` to the add) 393 (masked 140), the same as an
// if/else 393 (same code); the far arm's facing dot written x term first 393 (same code); both 393 (masked 140); the ratio clamp
// written `1.0 < local_13` 393 (same code).
// M3 lane 10 r97 (fast with 0x29a190 MATCH, 0x298c30 MATCH, 0x299460 569 throughout; base 382; both builds `ret 0x1c` with the same
// argument setup at 0x29a190's call): nothing kept. The positive endpoint computed before the negative one 396; both near-arm y rows
// written sine term first 382 (same code; a listed form, r86's x-first); the sine assigned inside the y row with the x row after it (diagnostic, an embedded
// assignment) 382, same code: the cosine and sine stay on x87 across the sine argument's branch, where retail spills the cosine to
// +0x28 and forms `y * cos` in SSE before the branch; the emitter's facing output declared inside the inner loop 382, the rotated
// point declared outside it 382 (same code); the sine's angle selected into a named double after the cosine, so the branch is
// its own statement, 412 (0x29a190 45: the double local aligns the frame).
// MiniMax A (11-12): no new form, no lower score (382): retail loads its entries in another order and keeps the normalized
// point and the magnitude in homes of their own, while ours still shares them with the entry loads.
// P435: immutable projection, endpoint distance, opening/direction/candidate/wrapped
// angles and facing decision, plus direct complete rotated-point initialization, all 382.
// NOT kept: no gain. Entry and first-normalization homes agree; inner cursor and wrapped
// angle exchange +0x14/+0x18. Caller and scoring sibling stay matched in all eight trials.
// T97: Complete upper-turn wrap truth in bool/byte/char/signed-char/short/word/int/long:
// eight at 382. NOT kept: byte-neutral decision lifetimes; original array wrap,
// shared producers, all call tuples and whole body restored. Unity/XY/wrapped-angle homes remain.
// P455: Isolated function storage for evaluation output, endpoint array, fixed
// cosine/sine, endpoint distance, projection ratio, directional/wrapped angle:
// eight at 382. NOT kept: no match or native unity/angle-home repair; all
// producers, shared helpers, call inputs and original complete body restored.
// T102: Delegated radius/direction/both caller clamps 422/437/470;
// direct ratio/dot/both inputs 422/437/470; complete shared dot/normalizer
// with delegated bounds 470/470. NOT kept: no exact unity/angle-home
// repair; original caller clamps, inputs, helpers and whole body restored.
// M3 lane 12 r121 (one-file LTCG harness with the callee files, 1692 bytes, 341 for the plain 382; fast where given): ours
// returns with `ret 0x1c` as retail; candidate count `short` 520 (1638 bytes; EBX then goes unused and the caller 0x29a190
// changes its own convention, 684); the near arm's rotation through a forceinline helper taking cosine and sine by value,
// same code (parameters do not round); `cosf`/`sinf` with float angles 407; a short candidate count with a `long` outer
// counter 420 harness (1627 bytes); the near arm's cosine and sine declared at loop scope, same code.
// P467: Current ordinal consumed at first/second/both emission calls, byte count,
// then both with char/short/word/long/dword count: 382/382/382/382/520/520/430/430.
// NOT kept: no gain; short/word also lose the matched caller. Original whole body restored.
// Complete fixed-turn point producers, positive/negative/both, aggregate and
// component forms: 363/364/367/363/364/367; complete scalar rows at both fixed
// turns, then all rotations: 365/365. NOT kept: point forms grow frame 0x64
// to 0x6c or 0x74; scalar forms are nonexact one-use producers (1745 bytes).
// Original whole body restored; unity, wrapped-angle/cursor homes and count width remain.
// P494: negative radius before object/sum/motion-copy/normalization producers
// 420/420/419/419; immutable negative radius 382; normalizer magnitude/reciprocal
// immutable 382/382; existing shared magnitude interface inside normalizer 382.
// NOT kept: ties or regressions. Original whole body and shared normalizer restored;
// native unity carrier, wrapped-angle/cursor homes and near trig spills remain.
// M3 lane 7 r162 (fast with 0x29a190 and 0x298c30 matched; aligned 239 on the base): the emitter's stores in retail's
// order (angle, side, facing, direction) 391 (aligned 295); the wrapped angle as `>= 0.0f ? x - 2pi : x + 2pi` 382 (aligned 239,
// same code); both 391; the wrapped angle renamed to sort before the distance (the pair's slots do not move) 382; retail's
// store order with the angle element read at each use 389 (1691 bytes, aligned 228); the element at each use alone 381
// (aligned 278, re-measured).
// M3 lane 3 r246 (fast with 0x29a190 and 0x298c30, both matched unless noted; difflib ratio of the two listings in brackets,
// base 0.621): the candidate count `short` re-measured 520 at 1638 bytes (0x29a190 684; ours then returns `ret 0x18` and
// leaves EBX unused) [0.282]; the candidate entry through a named pointer in the near arm 434 (1649) [0.612], in 0x2992ba 419
// (1662) [0.600], in both 462 (1619) [0.591]; the near arm's `y * cos` named right after each cosine, ahead of the sine and
// the field_4 store, 349 (1693) [0.619]: positional only, the product stays on x87 (retail's is SSE from the spilled float
// cosine) and the form is match-only, not kept; the outer counter declared ahead of the count 382 (same code); the count
// declared at the function's top 433 (0x29a190 3); the inner counter `long` 411 (1671), `short` 382 (same code); the wrapped
// angle as `>= 0.0f ? x - 2pi : x + 2pi` 382 (same code, re-measured). The 40 missing bytes are the near arm's: retail
// rounds both trig values to float slots there and takes the y rows in SSE.
// P519: complete emitter-facing result at its original scoring boundary,
// bool/byte/short/long away truth then aligned complement: 391/389/381/383/389/389/381/383.
// NOT kept: no exact result-carrier match; original emitter, operands,
// publication graph and complete body restored. Native unity/angle homes remain.
// M3 lane 11 r106 (fast with 0x29a190 and 0x298c30, both MATCH throughout; base 382): diagnostic, the near arm's cosine and
// sine through a forceinline helper with two output pointers 382 (same code: the outputs are scalar-replaced and stay on
// x87, no float slots); field_8 stored right after field_4 in both entries 382; side/facing flags stored before the
// direction 381; the x rows written point first (`x * c - y * s`) 382; the second entry with its own cosine/sine locals 382.
// Endpoint-side sine test and unit-turn coefficients 382/382. Shared planar
// products 350, NOT kept: both rows stay on x87 and add sine negation.
// Reused cosine 406; one signed sine 390; captured direction 393. Staged y
// 305; widened x 305; staged y with cosf/sinf/both 305/360/360; y scaled
// in place 305. Staged y keeps the angle store and first product before the
// sine and rounds the sine contribution into SSE. Cosine still stays on x87.
// Round 615: unity still lands in XMM1, and retail spills the cosine before its y product.
// Signed candidate count with staged y 469 (caller 684); scored calls postincrement 305;
// separate fixed-turn scopes 305; captured x inputs 379; selected entry pointer 342;
// upper angle published after wrap 309; two-arm endpoint side 355; role names 305.
// Endpoint root compared wide with an immediate real distance 352; explicit wide numerator 305; wide
// radius quotient through the upper bound 348; wide tangent dot through both bounds 350; float outer
// bounds 398; wide near comparison with distant-arm rounding 384, with wide numerator 384; wide
// quotient and dot with bounded real results 353. Near cosine still stays on x87 and the candidate
// ordinal is still a byte.
// Table-driven fixed turns, real paired angles with component/point stores 481/505,
// real separate tables 491/510, double paired angles 592/610, double separate tables
// 578/591. NOT kept: length shrinks by at least 98 bytes and the unity register still differs.
// Complete central-angle selection using the endpoint ordinal or its existing
// positive-endpoint Boolean: four-way assignments 305/314, initial angle with
// quadrant adjustments 307/322, endpoint-first conditional initializer 305/314,
// facing-first conditional initializer 322/319. Unity remains in XMM1.
// Lane N round 411 (fast control 305).
// Shared displacement input 396.
// Sum from displacement copy 438.
// Componentwise displacement use 419.
// Shared input before object 368 (NOT kept: matched caller rose to 2 in the reduced image).
// Named facing projection 305.
// Projections before endpoints 379 (NOT kept: entry repaired through +0x9e but body score and extent regressed).
// Angle pair then wrap 304 (NOT kept: one-point gain without a match).
// Far endpoint workspace 368.
// Facing before endpoints 333.
// Facing between endpoints 336.
// Facing after first coordinate 332.
// Unity and radius still exchange XMM1/XMM2. Endpoint writes interleaved x first 309.
// y first 318.
// all endpoint products staged 305.
// products staged per axis 313.
// indexed signed-radius pair, short with component or point stores 396/416.
// indexed signed-radius pair, long with component or point stores 393/463.
// M3 lane 5 r197 (fast with 0x29a190 and 0x298c30, both MATCH unless noted; aligned exact / register-masked counts in
// brackets, base [257/123]): the candidate count `short` re-measured 469 (1686 B; ours then saves no EBX, takes the facing
// pointer in EBX, `ret 0x18`, and keeps the outer counter in EDI; 0x29a190 684). Near arm: both trig values as locals with
// the y row as one expression ahead of the x row (`turned_y = y * cos + x * sin;` after the sine) 365 (1745 B) [249/126]:
// the cosine and sine are then rounded to float slots, the y row is SSE and the x row x87 from the slots as retail, but
// `y * cos` and the load of x come after the sine where retail has them before the sine argument's branch (`movss xmm1,
// [y]; movss xmm0, [x]; fstp [cos]; mulss xmm1, [cos]; jne`), and ours multiplies the loaded cosine by [y]; the same with
// the y row written x term first 365 (same code); the rotated point through a new inline setter taking the two rows by
// value 365 (1745 B) [221/125]; the y term loaded and then scaled (`turned_y = y; turned_y *= cos;`) 305 (same code as the
// staged form). Compile-only (the screen reproduces this arm; 55 spellings): the sine written out in both rows is
// recomputed with a second branch and puts the y row on x87; an embedded sine assignment in the y row is evaluated before
// the row; rows passed by value to an inline setter (either parameter order), or the vector, cosine and sine passed to an
// inline rotation (either parameter order, four row orders, with none, one or both trig locals): none starts the y row
// before the sine's branch. Left as before: the short count (blocked by the EBX convention above), the constant's
// XMM1/XMM2 and the near arm's order.
// The cosine and unity still use different homes, and the candidate ordinal and far cursor keep their
// opening widths.
// Tried fixed turns retain their y input between both products 413, fixed turns snapshot their headings
// after angle publication 386, fixed turns name the wide cosine contribution to x 349, fixed turns select
// the sine result after the staged y product 405, distant arm first with a complementary distance test
// 354, distant arm exits the endpoint before fixed turns 354, distant arm first with retail candidate
// width 480, orientation tests reuse the shared endpoint side 364.
// NOT kept: The wide cosine term grows the body and leaves the first unity load different. The distant-
// first form with a signed candidate also changes the matched caller convention.
// Real radial upper bound 365, tangent upper/lower 366/361, lower-first
// tangent clamp 342. One real quarter turn 360, separate y products 305,
// near continue 305, complete signed endpoint initializer 305.
// NOT kept: the real radial bound restores the first unity load but shortens
// the body by 15 bytes. Near cosine and candidate ordinal homes remain.
// Signed candidate total with earlier projections (both, velocity, facing, facing between
// endpoints, velocity between, both between, both before radius sign) 471/469/468/469/469/469/471.
// Earlier projections with a cached positive radius 384. NOT kept: signed total shortens
// the body and changes the caller convention. The unity register remains on the cached-radius form.
// Unity still uses XMM1, and the near cosine still lacks the retail spill. Conditional radial cap 305, in-place
// radial quotient 305, conditional tangent cap 305, separate tangent bound tests 330, branch-specific radial angle
// call 331, shared signed endpoint writer 305, normalization before translated sum 359, unit score first 313.
// NOT kept: the clamp and normalization forms leave the unity allocation unresolved.
// Shared signed sine argument at admission or first use 329/323. Shared turn sign 316.
// Endpoint-address sine choice 332. Byte slots consumed separately or reserved together 355/370.
// Signed consumed slots 313. Shared sine argument with separately consumed byte slots 420.
// Unity, cosine spill and persistent candidate ordinal still differ.
// M3 lane 1 r122 (fast with 0x29a190 and 0x298c30; base 305, aligned 171; nothing kept). Lead: retail's count is the
// global itself. `g_504938 = 0;` with `g_504938` indexed, stored and incremented directly (no local) gives retail's
// `xor bp, bp`, a 16-bit `inc bp` at every increment (a short local gives `inc ebp`) and the store back between the
// exit pops: 468 (1688 bytes, aligned 234), because the facing pointer then arrives in EBX (`ret 0x18`, 0x29a190 684).
// On the global count: the emitter taking the direction by value 355 (frame 0x74, 0x29a190 MATCH); the emitter's
// stores in retail's order 469; both 373 (0x29a190 MATCH); the emitter's body written out at both calls with the
// rotated point read directly 468 (same bytes, diagnostic); the direction as two reals 469 (1634 bytes); field by
// field copies 469; the direction stored first 486; the direction copied to the facing point first and negated in
// place 390 (1673 bytes, frame 0x64, first +0x2e, aligned 179, 0x29a190 MATCH; by value the same bytes): that one has
// retail's registers (outer counter in EBX with its +0x28 spill and the `lea ebx, [ebx]` pad, facing pointer in EDI
// reloaded at the inner loop's bottom, the direction's x bits in EBX, `ret 0x1c`) but copies in both arms; the
// wrapped angle as `>= 0.0f ? x - 2pi : x + 2pi` 468; the far y row sine term first 468; the angle element passed to
// the first emission 470; those three 470, and with retail's store order 470 (0x29a190 684 in all five). The facing
// pointer leaves EBX only when the direction's x bits get a callee-saved register; here that needs an unconditional
// aggregate read of the direction at the top of each emission, and retail has the register (`mov ebx, [esp+0x44]`
// right after the x row) with the copy still in the non-negative arm only. The short count re-measured 469. An
// aggregate copy of the rotated point into the shared facing point in the caller, once per inner iteration ahead of
// both emissions, 468 (removed as a dead store: same bytes); the same with the angle element 470.
// Near arm, compile-only (the screen reproduces it; 30 shapes, none with retail's order): a product is SSE only when
// its vector component already sits in an XMM register, and x87 when its operands are memory and x87 values. The sine
// as an if/else of two calls on the staged y: cosine in a float slot, `y * cos` still x87, x row SSE; the y row as
// one expression after both locals, either operand order, or with the sine assigned inside it: cosine in a float
// slot and the y row SSE, but the sine's branch first; the sine argument in a float or double variable with sin and
// cos written in both rows: the repeated calls merge into float temps (y row SSE, x row x87 as retail), branch
// first; the sine with its ternary written in both rows: computed twice; cos written twice with a sine local;
// scaled by cos and then the perpendicular added, through a point or two scalars: all x87; x and y copied to locals:
// `y * cos` SSE with the cosine spilled as retail, the rest x87 from stack copies; x and y by value to an inline
// rotation, two parameter orders: all SSE; a by-value scale helper: same code as now; x and y scaled in place: x87.
// MiniMax E (11-19): score 305 (was 305): this round's function was 0x299460, so nothing was changed here; the body stands
// as the earlier rounds left it (the count is still a byte local where retail uses the global itself, and the facing pointer
// still leaves EBX in one arm only), and 0x298c30 and 0x29a190 still match.
// M3 lane 15 r104 (fast with 0x29a190 and 0x298c30, both matched throughout, and 0x29cbb0 378; control 305, all restored):
// the candidate count `short` (retail's 16-bit BP) 469 (1686 B, `ret 0x18`: arg_3 then arrives in a register and lives in
// EBX, the outer counter takes EDI; 0x29a190 684); that with arg_3 read once through its address into a local used at
// every arg_3 use 411 (1704 B, `ret 0x1c`; the magnitude then takes arg_3's dead home; 0x29a190 127); that with the outer
// counter `long` 483 (1675 B, `ret 0x18`); one shared inline rotation of the facing direction (cos x - sin y, cos y + sin x)
// for both near-arm emissions and the far arm 382 (1692 B); the existing normalize2d_fast for both normalizations (their
// results are unused) 305 (same code).
// Cosine from published angles 305, with shared direction components 387. Shared direction
// components before both turns / after each angle 387/426. Y stored before x 346.
// Named wide distance components 316. Planar normalizer at entry / tangent 391/305.
// NOT kept: entry normalization recovers unity in XMM2 through +0x9e, then schedules
// the y projection ahead of x and shortens the body to 1722 bytes.
// Round 436. Planar entry normalizer with named double or real projection products
// 319/316; accumulated double or real projection 320/315; products before endpoints
// 319/316; complete double or original predicate before endpoints 382/333.
// NOT kept: the six product forms retain 1732 bytes but keep unity in XMM1. The
// early predicates disrupt the entry. Original body restored.
// Staged near-turn y rows previously lowered the score from 382 to 305.
// Signed candidate word with cursor latch in pre-test or post-test loop 469/469, cursor consumed at read 479/479.
// Signed candidate word with end-pointer latch or read advance 489/493, byte or short countdown at latch 469/469.
// NOT kept: every signed-count form shortens the body and changes the matched caller.
// M3 lane 8 r199 (fast with 0x29a190 and 0x298c30, both MATCH throughout): lane 1 r129's lead rebuilt (global count, near rows in
// per-side arms, emitter storing angle and side first) 310 (1716 B, first difference +0x163, aligned 127, masked 89 against this
// body's 260 / 159). On it: the wrapped angle as `x >= 0.0f ? x - 2pi : x + 2pi` 311 (aligned 117, masked 84); the angle element
// read at each use 315 (1714 B, aligned 116, masked 79); both 314 (1717 B, aligned 104, masked 71); the near y row as
// `local_11 * arg_3->y` or y term first 310 (same code); the loop root summed y-first 310, on both 314 (same code); no `(real)` on
// the root 310 / 314 (same code). Diagnostic dead locals 1..7 on both: 314/316/314/314/314/314/313 (the loop head never moves).
// Our loop head stores the root and reloads it for the radius compare (`fstp`, two pops, `fld`) where retail keeps it on the x87
// stack (`fstp st(2); fstp st(0); fst`): one instruction more, shifting the near arm by a line.
// Near direction point per candidate 372, at near-arm scope 372, at endpoint scope 372, or shared
// with the far arm 370. Facing-copy point per candidate, per near arm, or shared 410/449/437.
// Separate pre-sine and completed y values 305. NOT kept: The point workspaces grow the body and
// some grow the frame. The separate y values tie and leave the cosine spill unchanged.
// M3 lane 1 r129 (fast with 0x29a190 and 0x298c30, both MATCH unless noted; base 305, aligned 171/167 = unmatched instructions
// ours/retail in an LCS-aligned diff; plain where said; nothing kept). Four retail-evidenced forms that work only together:
// (a) the emitter's stores in retail's order (angle, side, facing test, direction) 314 (aligned 140/136; plain 314);
// (b) the near arm's side as an if/else with one sine local assigned in each arm and the two rows written in both arms
// (retail forms `y * cos` in SSE and loads x ahead of the sine's branch, which only the rows inside the arms give; the
// cosine then goes to a float slot and unity to XMM2 as retail) 353 alone (1745 B, first difference +0x147);
// (c) r122's global count used directly; (d) the distance compared unrounded through a double local with a float copy
// for the later uses (retail's `fst` and compare on the x87 value) 352 alone (frame 0x68).
// (a)+(b)+(c) 310 fast and 310 plain (1716 B, first difference +0x163, aligned 72/76; count in BP, outer counter in
// EBX with its spill, x bits in EBX, `ret 0x1c`, caller MATCH: with the rows in the arms the count no longer sends the
// facing pointer to EBX); (a)+(b)+(c)+(d) 284 fast (aligned 70/75) but 334 plain: the plain build's frame is 0x68 (one
// unused dword at the bottom) wherever the double local is present (plain: (d) alone 352, (a)+(b)+(d) 351, (b)+(c)+(d)
// 334, (a)+(c)+(d) 473 with the caller 684). Saved as build/r129/lead-298d90-plain310.patch and
// lead-298d90-fast284-plain334.patch. Other sums (fast): (b)+(c) 315; (b)+(d) 327; (a)+(b) 342; (b)+(c)+(d) 283;
// (a)+(b)+(d) 310 (1741 B).
// On the four together (284 fast): wrapped angle as `>= 0.0f ? x - 2pi : x + 2pi` 284 (aligned 64/69); the emitter's
// angle through a pointer 291, the array element by value 286, the element read at each use with `>=` and no copy 284
// (aligned 56/60), that through a pointer 288 (aligned 53/57), the element with `<` 283; emitter dot x first 284; the
// second side's ternary negated 283 (aligned 52/56); six operand orders of the arm rows 284 (same code); the cosine
// assigned inside both arms 284 (same code); the angle store inside the arms 455 (caller 684); the second normalizer's
// dot, the root's sum or the velocity dot in the other order 284 (same code); the sine argument selected by an if/else
// into a double 284; float negation of the sine argument 310 (frame 0x68).
// Float dx/dy locals for the distance on (a)+(b)+(c) 426 (1746 B, frame differs, caller 362), alone 432.
// On the old body: the emitter's angle through a pointer or reference 325 (1736 B; first emission then reads the
// element from memory at each use as retail does, but the wrapped angle loses XMM7), the element by value with
// retail's store order 321; pointer forms without the `(double)` sine casts 373 (frame 0x68, SSE negation);
// y and x read into locals after the angle store with the x row through the pointer 378 (frame 0x6c, all x87), all
// through the locals 445; arms calling a two-real setter with `sin()`/`cos()` written in the rows 411 (1789 B, arms
// not merged), with temporaries 360, with the ternary in both rows 411 (frame 0x68); sine by if/else or ternary and one
// setter call 360; staged y with `cos()` written twice and the sine's angle in a double or float 306/360.
// Left on the 310 plain form: the unrounded distance compare without a double local, the near arm's `y * cos`
// (retail loads y and multiplies by the cosine's slot, ours loads the cosine), the first emission's angle read from
// the element at each use, the wrapped angle's slot (+0x14 in retail) and its per-arm x87 loads.
// Unity still uses XMM1 instead of XMM2. The fixed-turn cosine spill and candidate register still differ.
// Fixed x accumulator 306, separate products 306, wide fixed x 306.
// Distant x accumulator 305, distant y 320, both distant rows 320, all x rows 306, all rows 321.
// NOT kept: The distant x form ties. The other forms raise the score or leave the fixed-turn spill unchanged.
// M3 lane 16 r154 (fast with 0x29a190 and 0x298c30, both MATCH throughout; control 305; plain where said; nothing kept):
// the near arm's y row staged as `turned_y = arg_3->y; turned_y *= local_11;` 305 (same code); the side flag declared
// ahead of the distance 305 (same code); the facing x and y read into two locals at the near arm's top 387 (+0x2, 1740 B).
// Why unity takes XMM1: retail keeps 1.0f in XMM2 from the entry normalizer through the near arm's field_8 stores to the
// far arm's ratio clamp, because retail's near arm forms `y * cos` in XMM1; ours forms it on x87, so XMM1 is free for
// unity. On lane 1 r129's 310 lead (re-measured 310 fast): the loop distance with named `double dx, dy` (each used twice)
// 300 fast but 346 plain (frame padded: a double local); the same through a file-local inline helper with double locals
// 300 fast; through an inline helper taking the two differences as double parameters 310 (dy computed first), with the
// parameters (dy, dx) so that dx is computed first as retail 300 fast and 300 plain (1716 B, frame 0x64: a double
// parameter does not pad the frame). Left on that form: the root is still stored and reloaded at the loop head (retail
// `fstp st(2); fstp st(0); fst`), the near arm's cosine/sine slots (+0x18/+0x14 against retail's +0x28/+0x1c) and its
// `cos * y` operand order, and the far arm's normalizer, dot order, wrapped-angle compare and per-arm loads; the helper
// and the lead's forms need a match, so nothing is kept (build/r154/lead-298d90-plain300.patch in m3-lane16). On main's
// body the named double differences measure 316 (1740 B), as the note already records.
// shared scale with native admission 305, reciprocal at shared scale call 305, shared magnitude with native
// admission 305, shared magnitude and scale 305, shared facing dot 396, shared tangent dot 305, typed
// velocity projection 305, shared planar projections 396.
// The unity register, near cosine spill and candidate ordinal remain. All eight previews retain retail
// length.
// M3 lane 5 r216 (fast screen, plain where noted; 0x29a190 MATCH unless noted): the 2-D normalize helper with an early
// `return 0.0f` 305, in 0x2b400's shape (`x = x * inv; y = inv * y;`) 305, with the reciprocal first in both products 305,
// with both components divided by the length 305 (all the same code); the arg_0 read through its address removed 316
// (1726 B; plain agrees, 0x29a190 MATCH -> 345).
// M3 lane 15 r122 (fast with 0x29a190 and 0x298c30, both MATCH; control 305): lane 16 r154's lead rebuilt 300 (1716 B,
// first difference +0x194; left: the loop head stores the root and reloads it for the radius compare where retail keeps
// it on the x87 stack with `fst`, the near arm's cosine slot (+0x18 against retail's +0x28, the outer counter's spill
// slot) with `cos * y` where retail loads y and multiplies by the cosine's slot, and the second emitter's argument setup).
// On that lead: the near y row written `y * cos + x * sin` or `sin * x + cos * y` 300/300; the distance helper returning
// double with the cast at the call 300; the side flag computed ahead of the distance 300; the radius test written
// `field_24 > distance` 300 (all the same code). Body unchanged.
// M3 lane 4 r236 (fast with 0x298c30/0x29a190; control 305; the return is `ret 0x1c` in both builds): the negated radius
// written at its two uses instead of the named local 418 (1708 B); the distance's two differences named as double locals
// 316 (1740 B); the distance's y term ahead of its x term 305 (same code: retail subtracts x first, ours y first); the
// differences as a point2f local then sqrt of their squares 431 (1775 B); that through magnitude2d 431. The first
// difference is still the 1.0f/radius pair (ours 1.0f XMM1 and the radius XMM2, retail the reverse).
// M3 lane 9 r146 (fast with 0x29a190/0x298c30, both MATCH unless noted; base 305): the facing x and y read into two
// locals in each near emission 423 (1772 B); the facing point copied once at entry and read everywhere 435 (1728 B,
// 0x29a190 351); the near rotated point built in a named point2f and stored as one aggregate 375 (1725 B); the near side
// and hit flags stored right after the angle, ahead of the rows, 313; only the facing y named in each near emission 413
// (1772 B). All restored.
// M3 lane 12 r165 (fast screen with 0x29a190 and 0x298c30, both MATCH throughout; control 305, aligned 171/167 = unmatched
// instructions ours/retail in an LCS-aligned diff; "lead" = lane 1 r129's 310 form rebuilt on today's file, 310 at 1716 B,
// aligned 72/76; body unchanged, nothing kept). The far arm's difference vector declared at function scope, at the loop
// body's top, or declared in place and assigned by member 305 each (same code), on the lead at function or loop scope 310
// (same code): retail's second normalization stores x before it loads y (`movss [x], xmm2; movss xmm2, [y]; mulss xmm2,
// xmm0`), ours forms both products first at either scope. The distance assigned inside its own test (`if ((d = (real)sqrt(
// ...)) < field_24)`, with and without the cast; a diagnostic) 305 each, on the lead 310 each (same code: the root is
// still popped to its home ahead of the two dead differences and reloaded, where retail drops the differences with
// `fstp st(2); fstp st(0)` and keeps the root on the x87 stack behind one `fst`). On the lead, the distance through a
// file-local inline taking the differences as double parameters (dy, dx) with a real result, with a double result, or
// taking the two points with double locals, each as its own statement and assigned inside the test: 300 each (six forms,
// one code; aligned 67/71, lane 16 r154's count): the store and reload at the loop head stay in all of them. 1 to 8
// initialised unused locals (diagnostic): on this body 305 each (same code), on the lead 310/312/310/310/310/315/315/315
// (aligned 72/74/72/72/72/70/70/70; 6 to 8 locals shorten it to 1714 B). The lead's remaining blocks by the aligned
// diff: the loop head's subtraction order and root store, the near rows' `y * cos` operand sides and cosine/sine slots
// (+0x18/+0x14 for retail's +0x28/+0x1c), the second normalization's store order, the tangent dot's term order, the
// second side's arm order, the wrapped angle's compare and slot, and the emitter reading the angle element at each use.
// M3 lane 4 r241 (H2M_FAST with 0x298c30/0x29a190; control 305, aligned 175): retail's emission counter is a 16-bit BP
// (`movsx eax, bp`, the word store from BP), the outer counter BX and arg_3 EDI loaded after `push edi`. `short local_6` 469
// (1686 B, `ret 0x18`, arg_3 in EBX; 0x29a190 684); with a dead read of arg_3 through its address (the arg_0 idiom) after the
// arg_0 read 410 (1706 B, `ret 0x1c`, `movsx eax, bp` as retail, but arg_3 EBX and the outer counter DI; 0x29a190 127), ahead
// of the arg_0 read 410, the address read used in the side test 410. Body unchanged.
// Facing products staged across negative x, the negative endpoint or positive x, with real
// or double products, 316 in all six forms. Full facing test after negative x or after the
// negative endpoint 332/336. The 0x64 frame agrees and unity still uses XMM1 in the staged forms.
// M3 lane 15 r128 (H2M_FAST with 0x29a190 and 0x298c30, both MATCH; control 305, `ret 0x1c` in both): the radius test on a
// second unrounded `sqrt` of the same sum 411 (1756 B, the roots are not merged); the squared sum named as a `double` local
// 305 (same code); the near rows' y staged in the output element (`field_c.y = y * cos; field_c.y += x * sin;`) 392 (1745 B);
// separate cosine/sine/turned-y locals for the second near emission 305 (same code); the root summed y-first with
// `field_24 > distance` 305 (same code). Body unchanged.
// M3 lane 14 r141 (H2M_FAST with 0x29a190 and 0x298c30, both MATCH throughout; control 305, aligned 257; aligned = LCS-aligned
// differing instructions). Lane 16 r154's 300 lead rebuilt 300 (1716 B, aligned 98). LEAD, match-only, 229 (1732 B, aligned 59;
// build/r141/lead-298d90-229.patch in m3-lane14): on that lead the second side's ternary as `!local_4 ? 2pi - x : x`, the wrapped
// angle as `x >= 0.0f ? x - 2pi : x + 2pi` with the array element read at each use (no element local) 247 (1732 B, aligned 65);
// the emitter's angle taken by `real const &` 251 (1728 B, aligned 61: the first emission then reads the element from memory at
// each use and copies it through ECX as retail); the sine argument as `(double)-x : (double)x` 229 (aligned 59: retail's `fld`
// in each arm, where `-(double)x` hoists one load ahead of the branch). Also on 251: the sine as `-x : x` in float 309 (+0x2,
// 1747 B), an if/else with a sine call in each arm 251 (same code), the rotated y row's terms swapped 251 (same code). On 229:
// the far arm's trig pair renamed (sine/cosine) or the names swapped 229 (same code); cosine declared ahead of the sine 229;
// the rotated y row stored ahead of the x row 166 (positional only: aligned 70, retail stores x first); the rows' products
// written point-first 229; the sine, the cosine or both kept as double 242/240/246; the tangent dot, the emitter's facing dot or
// both through the existing dot_product2d 229 (same code). Left on 229: the loop head stores the root and reloads it (retail
// `fstp st(2); fstp st(0); fst`), the near arm's `cos * y` (retail `y * cos`, the cosine in +0x28 and the sine in +0x1c; ours
// +0x18/+0x14), the distance slot (+0x14 against +0x1c) and the wrapped angle's (+0x1c against +0x14), the second
// normalization (retail stores x before it forms `y * inv`), the tangent dot and the rotated y row taking the x product first
// where retail takes the y product first (every source order gives the same code), the emitter copy's x/y registers and its
// field_c stores after the first push.
// M3 lane 4 r247 (fast, 0x29a190 listed): the candidate count as short re-measured 469 (1686 B, 0x29a190 684), with the inner
// endpoint counter short 469, long 492; the read of arg_0 through its address removed 316 (0x29a190 345); `-arg_6` written at
// both uses 418 (1708 B); the count as the global itself with that read removed 476 (0x29a190 702); the near arm's two
// quarter-turn candidates through one forced-inline helper called twice 313 (1732 B, y times cosine still on x87), with a short
// count 469. Body unchanged.
// M3 lane 2 r134 (H2M_FAST with 0x29a190 and 0x298c30, both MATCH throughout; main 305): lane 14 r141's 229 lead rebuilt
// 229 (1734 B, first +0x194). On it, match-only: the distance helper returning double, held in a double local that the
// radius test compares, with local_9 its float copy, 249 fast (1722 B): the loop head is then retail's (`fstp st(2); fstp
// st(0); fst`, the root compared on the x87 stack) and the code is retail's length through +0x320, but the far arm's
// second normalization is 4 bytes short (retail stores x before it forms `y * inv`) and the inner loop's alignment pad
// goes; the double result cast at the call with no double local 229 (same code); on the 249 form one to three redundant
// paren pairs around the near rows' `y * cos` 249 each. Body unchanged.
// M3 lane 14 r147 (H2M_FAST with 0x29a190 and 0x298c30, both MATCH throughout; control 305): the normalizer as two
// divisions by the length 305 (same code: one reciprocal); its products as `x * inv` and `inv * y` 305; its reciprocal
// declared bare at the helper's top 305; the far arm's difference point set member by member 305 (all four the same
// code); that point copied from the sum and decremented in place 368 (1745 B). All restored.
// M3 lane 16 r180 (H2M_FAST with 0x29a190, MATCH throughout; main 305; all on lane 2 r134's p1 lead rebuilt, 249 at 1722 B,
// aligned 59): the shared normalizer's products as `y = inv * y`, both `inv *` or both `* inv` 249 each (same code: the far
// arm still forms both products before its stores); the near rows' `cos * y` or y term first in all four arms 249 (same
// code); the far difference through the existing vector2d_from_points2d 160 (1734 B, aligned 61: the inner loop's pad comes
// back with the code address, but the y difference is stored and reloaded and the normalization still differs); the far
// arm through the existing normalize2d_fast (cast or a vector2f local) 249 (same code); the float distance copy declared
// ahead of the double root 249 (same code). Body unchanged.
// M3 lane 4 r254 (H2M_FAST with 0x29a190 and 0x298c30, MATCH throughout; control 305, aligned 212 with stack offsets
// masked): the emitter facing dot written `arg_3->x * f.x + f.y * arg_3->y` 305 (same code); the side test against
// `0.0f` 361 (1740 B); both clamps against float constants 398 (1685 B); the first clamp as `!(local_13 <= 1.0)` 317
// (1727 B); the outer counter typed long 367; the endpoint pointer typed `point2f const *` 305 (same code); the radius
// test `field_24 > local_9` re-measured 305. Body unchanged.
// M3 lane 15 r141 (fast screen with 0x29a190, MATCH each time; control 305, aligned 271 rows, 57 of them order rows). The
// first difference read from the allocator's ranking: in the entry block the unity constant is one candidate living to
// the loop's end with six uses (the first normalisation, the near arm's two stores, the first clamp's copy, compare and
// store) and scores 38; the first normalisation's scaled component scores 24 and the two would tie in its favour.
// Retail colours the scaled component (and after it the turn radius) ahead of unity, XMM1 then XMM2; ours colours unity
// first. With the same six uses retail's unity must lose 14, or the entry block must reference eight float candidates
// where ours references four (the component's score is six per candidate there, unity's two). Forms, all with the
// entry otherwise unchanged: the negated radius declared ahead of the first normalisation 342, ahead of the direction
// copy 342, ahead of the centre 343, first in the function 343 (first difference +0x4b); the direction copy and its
// normalisation ahead of the centre 359 (first +0x7), with the negated radius first as well 366. Body unchanged.
// Unity stays in XMM1 and the near cosine product stays on x87 in the tied forms. Distance narrowed only in
// the distant arm 384, narrowed at each distant use 384, named wide differences with distant narrowing 380,
// named wide squares with distant narrowing 384. Fixed-turn cosine, sine, both names, and both with y renamed
// 305 each. NOT kept: raw-root comparisons grow the frame and require a byte match at the boundary.
// M3 lane 4 r260 (h2m fast with 0x29a190 and 0x298c30, both MATCH each run; control 305, aligned 171; body unchanged; all
// on lane 2 r134's p1 lead, rebuilt 249 at 1722 B, aligned 47 by this round's count). Diagnostic: 1 to 7 unused longs at
// the top of p1 give aligned 47, 49, 47, 34, 34, 46, 46 (positional 249 to 252): four or five more symbols put the
// emitter's copies and dot in retail's registers and order, so that group is a symbol-count phase. Left on p1 then:
// (1) the frame's 4-byte cells: retail's first cell holds the wrapped angle, its third the root and the sine, and the
// cosine joins a later cell; retail's sine and cosine cells have three references per quarter turn (one store, one SSE
// product, one x87 load), p1's duplicated rows give six and five, which puts them first; (2) the near arm: retail
// loads y, stores the cosine and multiplies y by the stored cosine, loads x, and only then branches for the sine's
// argument, so the y row holds the sine's evaluation and the x row reuses its stored value; (3) the far arm's second
// normalization (retail loads x and multiplies by the reciprocal, stores it, then forms y) and the inner loop's pad
// that follows from its four bytes. Forms on p1's near arm, none lower: both trig calls written inside the y row and
// again in the x row 446 (1739 B, aligned 234: no `push ebx`, the whole colouring moves); the cosine named and the
// sine written in both rows 443; a file-local inline taking (in, sine, cosine, out) with the calls as arguments 450
// (1709 B); a file-local inline taking the side and the angle with the calls in both rows 440 (1728 B); main's split y
// row with the sine assigned by an if/else 418 (1738 B), by the ternary 464 (1693 B). In each the unity constant goes
// back to XMM1: p1's duplicated arms are what lower its rank (four more blocks where it is live and unread).
// M3 lane 2 r149 (H2M_FAST with 0x29a190 and 0x298c30, MATCH each run; control 305, aligned 175, masked 93). Allocator
// reading of the first difference: unity (six references, priority 38) is placed ahead of the first normalisation's
// scaled x (24) and takes XMM1; a forced XMM2 for unity alone gives 293 with the first difference at +0x147. Forms: the
// direction copy as `point2f local_2 = { arg_8->x, arg_8->y };` 391 (1722 B, aligned 170, masked 100): the entry block
// is then retail's row for row (unity XMM2, the scaled x XMM1), but the facing dot loads y first and the near arm
// shortens; the same with the dot written y first 391, with the copy as two member assignments 391 (same code each);
// lane 2 r134's p1 lead rebuilt 249 (1722 B), with the member copy 412 (1706 B); local_1 as two member assignments 305,
// the negated radius as `0.0f - arg_6` 305 (same code each).
// Planar scaler for the cosine products on positive/negative/distant turns
// 356/352/360, positive-negative/positive-distant/negative-distant 370/403/399,
// all 445, cosine and sine on all 478. NOT kept: each grows the 0x64 frame and
// regresses. Unity, rounded cosine and candidate ordinal still differ.
// M3 lane GB r11 (fast with 0x29a190 and 0x298c30 MATCH, then plain-confirmed with 0x29a190/0x298c30 MATCH and 0x299460 569;
// control 305, 36 trials): lead 305 -> 256, held as a patch (not kept: a new one-caller helper, store and condition order and rereads are kept only with a byte match; the counter and sine forms alone give 460) (1738/1732 B, frame 0x64, first difference +0x57 -> +0x163, aligned 175 -> 51,
// register-masked 479 -> 57): alias-safe `rotate_vector2d_298d90` (y staged before x/y stores, called in both near `if/else`
// arms and the far arm, replacing staged `turned_y`), direct `g_504938` counter, retail `function_2992ba` store order
// (field_4, field_0, field_1, field_c), `!local_4` second-side branch, `>= 0.0f` wrapped angle reading `local_19[local_20]`
// directly, and `(real)(local_7 == 0 ? sin(-local_22) : sin(local_22))`. Not kept (fast): clean far+emit alone 302 (+vec2d 347),
// clean far alone 317 (+vec2d 362), global count with staged `turned_y` 457 (+vec2d 440, caller 684), near `if/else` without
// staged y 400 (1674 B, caller MATCH), sine-only `if/else` 379 (caller 684), whole-near `if/else` 451 (caller 684), `rotate_vector2d`
// with ternary sine 432 (caller 684), inline `cos()` args 363, with `byte local_6` 373, `emit_near_298d90` helper 257 (+vec2d 333),
// x-first rotate helper 328, (cos, sin) param order 332, emitter member stores 435 (caller 684), emitter `real const *arg_2` 253
// (1734 B, al 36; pointer to local, match-only), kept `local_21` 290, old `-(double)local_22` 272 (1732 B), old emitter order 267,
// in-place rotate helper 555, diagnostic double distance local 284 (224 with vec2d).
// M3 lane 16 r190 (fast screen with 0x29a190 and 0x298c30, both MATCH each run; control 305, aligned 260; body unchanged).
// The near arm's y row only. Retail keeps each quarter turn's cosine and sine in float cells read by both an SSE
// product and an x87 load, forms y times cosine in SSE and loads x before it branches for the sine's argument, and
// keeps that product in XMM1 across the branch; main's staged `turned_y = y * cosine` is an x87 product on the cosine
// still on the stack. Forms: the staged y as one sum after the sine, `x * sine + y * cosine`, 365 (1745 B, aligned
// 253: both cells and both SSE products as retail, but the y product comes after the sine and is formed cosine
// first), written `y * cosine + x * sine` 365 (same code), with the sine assigned inside the sum 365 (same code: the
// sine's branch is still evaluated ahead of the whole sum); the sine written inside the staged sum and again in
// the x row 389 (1756 B, aligned 273); the staged product kept and the later sum written `x * sine + turned_y`
// 305 (same code as the body); no staging, the x row then the y row as plain sums after the sine 382 (1692 B,
// aligned 242). So the SSE y product follows from the y row being one sum; what moves it ahead of the sine's
// branch is not found here (an identical product in both arms of a side test, hoisted, would give it).
// M3 lane 16 r191 (h2m fast with 0x29a190 and 0x298c30, both MATCH unless noted; control 305, aligned 257, masked 123).
// Ranking read for the first difference: the 1.0f constant is one float candidate live over the whole body (priority
// 38: the normalization block plus six uses in the outer loop at weight 2), so it is coloured before the normalization's
// product copy (24) and takes XMM1; retail has the copy in XMM1 and the constant in XMM2. Retail also keeps the candidate
// count a short in BP (`movsx`, `inc bp`) and the outer counter in BX, and compares the near-test distance with the
// unrounded sqrt still on the x87 stack (`fstp st(2); fstp st(0); fst`) where this build stores, pops and reloads it.
// Forms: the entry's read of arg_0 through its address removed 316 (1726 B, 0x29a190 345); the 0x88 pair read through
// the object cast at each use instead of the pointer local 307; both normalizations through the header's existing
// normalize2d_fast 305 (same code); the facing test's dot through the existing dot_product2d 396; with the far arm's
// dot through it too 396.
// M3 lane 4 r264 (h2m fast with 0x29a190 and 0x298c30, both MATCH each run; control 305; body unchanged). Ranking read:
// unity (38) is coloured ahead of the first normalisation's scaled x (24); the near arm's two scale stores give unity
// 8 each (loop weight 2, two float candidates in each block), and without them (wrong code, diagnostic) unity drops
// under the scaled x and the entry is retail's to +0x147 (348 at 1713 B). Forms: each quarter turn's stores through
// one entry pointer 342 (1693 B); the scale stored as a double literal 305 (same code); the scale store right after
// the angle store 313; the side, flag, scale and ordinal stores together after the angle store 313; the scale store
// after the ordinal store 305 (same code).
// M3 lane 1 r175 (fast screen with 0x29a190 and 0x298c30, both MATCH each run; control 305; body unchanged). Near arm, aimed at
// retail's float cosine cell and SSE `y * cos` ahead of the sine's branch: the cosine read through a `real const &` in the
// rows 305 and each quarter turn's cosine call bound to its own `real const &` 305 (both the same code: the references fold);
// the staged y declared double 378 (1697 B); the angle store ahead of the cosine 305 (same code); each `y * cos` bound to a
// `real const &` temporary, the y row then `x * sin + that`, 305 (only the staged product's home moves; it stays x87).
// M3 lane 11 r176 (fast screen with 0x29a190 and 0x298c30, both MATCH; control 305): the facing y read into a local just
// ahead of the first quarter turn's cosine and used for that entry's y product 349 (1741 B), but the entry then is
// retail's (unity in XMM2, first difference +0x57 -> +0x147; lead only, a one-use local); the same copy after the
// cosine 358 (1740 B); the facing y copy at every near-arm y read 392 (1756 B), with the candidate count as a short
// 377 (1714 B, 0x29a190 still MATCH here), the facing x and y both copied 387; the candidate count as a long 376
// (1698 B); the outer counter as a long 367; the negated radius written at each use 418 (1708 B). Body unchanged.
// M3 lane 1 r179 (h2m fast with 0x29a190 and 0x298c30, both MATCH unless noted; control 305). Ranking read: unity's 38 is
// +8 for the normalisation block, +8 for each near-arm scale store (two blocks), +8 for the far arm's `local_13 = 1.0f`,
// +8 and +4 for the arccosine clamp's compare and store, less 6 for two live-only blocks; the first normalisation's
// product copy has 24 and would win a tie (it is the later candidate). A forced-ranking search putting unity at 23 gives
// 293 with the entry exact to +0x147 (only a priority change on unity moves it; no range cut on it does). Retail's near
// arm stores each cosine to a float cell at once and forms `y * cos` in SSE ahead of the sine's branch (facing y and x
// loaded before it), ours keeps the cosine on the x87 stack. Forms: both quarter turns through one forceinline helper
// (two call sites) 364 (1745 B: the y row moves as in the 365 forms above), as a static inline 364; the cosines and sines
// through float-returning wrappers 336 (frame 0x68, the near arm unchanged; 0x29a190 45), near and far arms alike 336, as
// plain inline 336, the cosines alone 305 (same code). Body unchanged.
// M3 lane GB r33 (16 compiled fast trials across 2 batches with 0x298c30 and 0x29a190 MATCH unless noted; control 305 at
// 1732/1732 B, +0x57; body unchanged): per-quarter-turn `if (local_7 == 0) ... else ...` writing `field_c.y`/`field_c.x`
// directly (no staged `turned_y`, no helper) merges arms onto x87 at 382 (1692 B, y-first or x-first) on `byte local_6`,
// 402 (1674 B, al=139, mk=81, 0x29a190 MATCH) with direct `g_504938`, retail emitter order and far-arm `!local_4`/`>= 0.0f`/
// direct element/`(double)-x` (same 402 with separate per-arm sine locals, 399 with `real const &` emitter angle and double
// distance compare); `point2f dir` inside per-quarter-turn `if/else` 387/382 (frame 0x6c, 1706 B); whole-near `if/else`
// 455/446 (0x29a190 684); `function_298df3` staging `nx = arg_0->x * local_1` 305 on main / 402 on global-count form;
// far-arm fixes alone on main 317 (1746 B). Lead without any new helper: per-quarter-turn `if/else` staging `real rx, ry;`
// before `field_c` stores with direct `g_504938`, retail emitter order and far-arm fixes reaches 248 (1738/1732 B, frame
// 0x64, first difference +0x57 -> +0x163, al=76, mk=59, 0x29a190 MATCH; rx-first or ry-first identical; on `byte local_6`
// 353/367, +0x147), hoisting the SSE `y * cos` product before `jne` and placing unity in XMM2 without a helper, but not
// kept (match-only one-use locals, store/condition order and element reread; loop-head `fstp; fld`, `cos * y` operand
// order, second normalizer store order and tangent dot order remain).
// M3 lane 3 r322 (fast screen with 0x29a190 and 0x298c30, both MATCH each run; control 305; body unchanged): the loop
// distance's sum written y term first 305 (same code: ours still forms dy first on x87 where retail forms dx first,
// and the order does not follow the spelling); the ratio clamp against `1.0f` 365 (1717 B, first difference +0xab);
// the arccosine clamp against `1.0f`/`-1.0f` 385 (1692 B); both 398 (1685 B); the facing test against `0.0f`
// re-measured 361 (1740 B).
// M3 lane 4 r274 (fast screen with 0x29a190 and 0x298c30, both MATCH each run; control 305): both near-arm sine selections
// with the condition inverted 307; the near rows' x value named beside `turned_y` 305; the near arm's cosine, sine and
// turned y declared together at its top 305, with the named x row 305; the side flag written `1 == local_7` 305 (same
// code each). Body unchanged.
// M3 lane 11 r183 (h2m fast with 0x298c30 and 0x29a190, both MATCH unless noted; control 305, aligned 257, masked 166
// of 420 rows). GB r33's lead rebuilt 248 (1738 B, aligned 73, masked 38). On it, one remaining difference at a time:
// the emitter's angle parameter as a const reference 244 (1734 B, aligned 69: the angle is then copied as an integer and
// compared from memory as retail does); the distance kept as a double for the near test with a real copy for the rest
// 276 (1725 B); the distance's `(real)` cast dropped 248 (same code); the x and y deltas named (double) with the sum
// written y squared first 233 (aligned 63: dx is then formed first and dy squared first, as retail; with the unnamed
// sum written y term first 244, dy still first); named deltas with the double distance 245 (1726 B, aligned 63); that
// with the reference angle 249 (1722 B, aligned 59, masked 30: retail's `fstp st(2); fstp st(0); fst` head, but the
// distance, cosine and wrapped-angle cells then sit at +0x14/+0x18/+0x1c for retail's +0x1c/+0x28/+0x14); on that the
// cosine and sine locals declared at the function's top or the loop body's top 249 and the y row written trig value
// first 249 (same code each); the facing y read into a local ahead of each quarter turn's cosine 422 (0x29a190 684:
// the incoming registers change), read once at the near arm's top 234 (1734 B, aligned 60); `y * cosine` staged ahead
// of the side test 464 (0x29a190 684). Best: the reference angle with the named deltas 229 (1734 B, first difference
// +0x194, aligned 59, masked 31; held as a patch, match-only like the lead). Left on it: the near arm's `y * cosine`
// (retail loads the facing y into XMM1 ahead of each cosine store and multiplies by the cosine's cell; here the
// cosine is loaded and multiplied by the field, and the facing y's field load carries the lowest rank a leaf can
// have, so only a local copy of y comes first), the second normalisation's in-place scale, the far arm's tangent-dot
// register pair, the ordinal store's place and the loop pad. Body unchanged.
// M3 lane 4 r279 (fast screen with 0x29a190 and 0x298c30, both MATCH each run; control 305): the side flag written
// `local_7 != 0` 303 (1728 B); the facing dot written x term first 305; the far arm's delta and the target point each
// set member by member instead of an aggregate initialiser 305 and 305 (same code each); the arccosine clamp's `else
// if` as a second plain `if` 330 (1740 B). Body unchanged.
// Initializing both fixed-turn candidates in one table loop leaves unity in XMM1. After the turns, weight
// alone, weight with clear status, weight with both flags, and all metadata including ordinal score
// 379/391/381/377. Before the turns the same groups score 389/388/375/369.
// M3 lane GB r40 (38 fast trials across 4 batches with 0x298c30 and 0x29a190 MATCH unless noted; control 305 at
// 1732/1732 B, +0x57; body unchanged): on main: `local_9 < (double)arg_2->field_24` 305 (same code), `function_29b32b`-style
// scale in `function_298df3` 305 (same code), `cos`/`sin` declared inside per-quarter-turn `if/else` writing `field_c`
// directly 382 (1692 B), emitter reading/incrementing `g_504938` directly 468 (1688 B, 0x29a190 diff), double-returning
// distance out-param helper `dist_298d90_out` in `if` 348 (1726 B, frame 0x68). On lane 11 r183's 229 lead rebuilt
// (229 at 1734 B, +0x194, mk 51; with `field_c` stores outside `if/else` 351/355 at 1718 B, +0x57, mk 76-79): emitter
// reading/incrementing `g_504938` directly (`T12`) recovers retail's `field_18` store placement between the loop reloads
// (235 at 1734 B, mk 51 -> 35); `dist_298d90_out` directly in `if` (`T08`, zero `double` locals in 0x298d90) recovers
// retail's `fstp st(2); fstp st(0); fst` loop head on frame 0x64 (249 at 1722 B, +0x19b, mk 50); `T08` + `T12` together
// 249 (1722 B, +0x19b, mk 34; 347/mk 56 with `field_c` outside `if/else`), + `vector2d_from_points2d` (with `function_298df3`
// or `normalize2d_fast`) 166 (1734/1732 B, +0x19b, mk 33, 0x298c30/0x29a190 MATCH; match-only lead, not kept); on `T08` +
// `T12`: staging only `ry` (no `rx`), `vector2f local_15` + `normalize2d_fast` + `dot_product2d`, inline 2nd normalize,
// `local_22` outer decl, separate `local_11b` 249 each (same code); `cos` inside arms 255; `fy` local 240; `local_15.y`
// first 258 (mk 40); `local_15 = local_1; -=` 279; far `double` trig 176 (1726 B, mk 42). Only 3 tiny masked diffs remain
// on the 166/249 leads (`arg_3->y * cos` operand sides, 2nd normalize + tangent dot `y` rank, 1 `fxch` in far y row).
// Stepping the ordinal after the fixed pair, tangent pair or both scored 354/410/440.
// Reserving both pairs before emission scored 434. With a signed word ordinal, stepping
// after or reserving before scored 368/458. Writing the fixed pair through its first table
// entry scored 404, or 415 with a word ordinal and paired tangent emission. None recovered
// the unity register at entry while preserving both the byte extent and the caller.
// M3 lane GB r43 (140 fast trials + 1 plain check, control 305 at 1732/1732 B, +0x57, fr=0x64; 0x298c30 and 0x29a190
// MATCH unless noted; body unchanged, held as match-only lead): drove GB r40's 166 lead down to 50 on 3-VA (1732/1732 B,
// +0x19b, 431/431 insns, fr=0x64, al=48, mk=8) and 54 on 4-VA (with 0x22bbca, full-LTCG-faithful frame, 1732/1732 B,
// +0x19b, 431/431 insns, fr=0x64, al=52, mk=8; 0x298c30/0x29a190/0x22bbca MATCH), plain-confirmed 121 with inline
// double dist_d (1732/1732 B, 431/431 insns, fr=0x68, 0x298c30/0x29a190 MATCH, 0x299460 569). Key findings:
// (1) existing same-file `function_2994a1` for `local_3[0..1]` flips near-arm `arg_3->y * cos` to retail's `movss xmm1,
// [edi+4]; movss xmm0, [edi]; mulss xmm1, [cos]` without any `fy` copy; (2) existing `planar_scale((vector2f *)arg_0,
// 1.0f / local_0, (vector2f *)arg_0)` inside `function_298df3` fixes the 2nd normalization to exact `movaps xmm2, xmm0;
// mulss xmm2, [esp+0x3c]` and recovers retail's `jmp; lea ebx, [ebx]` alignment; (3) a 3-site `(in, c, s, out)` rotate
// helper calling existing `point2f_set` (with `rot2d_cs(arg_3, (real)cos(local_22), local_7 == 0 ? (real)sin(-local_22)
// : (real)sin(local_22), &local_32)` in the far arm) drops the last far-arm `fxch st(1)`, matching all 259 far-arm
// instructions op-for-op and register-for-register (`mk 16 -> 11 -> 8`) and eliminating one-use `rx`/`ry` locals;
// (4) inline `double dx/dy/dist_d` keeps `fr=0x64` on 3-VA (113 without `planar_scale`, 50 with `rot2d_cs` +
// `planar_scale`) but grows to `fr=0x68` under full LTCG / 4-VA (121 plain, 147 without `real const &arg_2`), whereas
// an out-ref/out-ptr/bool distance helper keeps `fr=0x64` on 4-VA (54, `al=52, mk=8`; `dist2d` returning without
// `dist_d` recovers exact `[esp+0x1c/+0x20/+0x24/+0x28]` spill slots at 193, `al=45`, differing only by `fstp; fld`).
// Left on the 50/54 lead: 4+4 near-arm schedule swap (`fld c; mulss; fmul; addss; fld s; fmul`) and 4 spill-slot swaps
// (`+0x14/+0x18/+0x1c/+0x20/+0x24/+0x28`). Not kept without a byte match (`real const &arg_2`, `local_19[local_20]`
// rereads, duplicated near `if/else`, emitter/condition order, one-caller distance helper); without `real const &` 116
// (3-VA) / 147 (4-VA), keeping `local_21` 201 (3-VA) / 232 (4-VA), non-duplicated near `point2f_set` / `turned_y` /
// `emit_near_turn` 345..452 (`0x29a190` 684), `rot2d` by-value `point2f` return 517/519 (`fr=0x8c`).
// M3 lane 15 r168 (fast with 0x298c30, 0x29a190 and 0x22bbca, all MATCH unless noted; control 305): on main, the two
// endpoints through the existing endpoint helper (function_2994a1) 305, the normaliser's scale through the existing
// planar_scale 305, both 305 (same code each); the candidate count as a short (retail's `xor bp, bp`, `movsx`, word
// store) 469 at 1686 B: the facing pointer is then held in EBX through the whole body and the link passes it there
// (`ret 0x18`, 0x29a190 684), where retail reloads it into EDI after each emission. GB r43's b13 lead rebuilt on
// today's main: 54 fast and 54 plain (1732 B, +0x19b; 0x299460 569). On it: the rotation rows' operand spellings 54
// (same code); the second quarter turn's cosine in its own local 54; the near sine passed as `sin(ternary)` or named
// 434/435, one sine and one cosine object per quarter turn 443/444 (all-SSE near arm, facing pointer in EBX); GB's
// other distance forms 125/164/193/54. The 193 form (the float distance compared in double) puts the distance, both
// clamp values and every far cell in retail's place: the frame packer orders the 4-byte cells by references, and the
// distance then has five and goes ahead of the clamp values as retail's layout needs, but the loop head becomes
// `fstp; fld` (retail `fstp st(2); fstp st(0); fst`). Frame reading on the 54 lead: the near cosine is one object
// with ten references (two per if/else arm), so it founds the first cell; retail keeps it in the outer counter's cell
// and the near sine in the distance cell, which needs three references per cosine and four per sine. Diagnostic
// only: two unused initialised locals anywhere ahead of the near arm flip its y row to retail's registers (y in XMM1,
// x in XMM0; the sine product then follows the cosine's x product, a schedule tie), so that row follows the symbol
// count (one or eight such locals 193, four 364). Body unchanged.
// M3 lane GB r49 (43 valid fast trials across 4 batches with 0x298c30, 0x29a190 and 0x22bbca, all MATCH unless noted;
// control 305 at 1732/1732 B, +0x57, fr=0x64; body unchanged, held as a match-only lead): drove GB r43's 4-VA lead
// from 54 down to 50 (1732/1732 B, +0x19b, 431/431 insns, fr=0x64, al=155, mk=10, all peers MATCH) and eliminated its
// reference-bound-to-local (`real const &arg_2` -> clean `real const *arg_2` ties 54 on `rot2d_cs` and hits 50 on
// `rot2d_sc`). Passing `(real)cos(...)` directly inside both near `if/else` arms to a `(in, s, c, out)` helper
// (`rot2d_sc`, right-to-left args keep `fcos` before `fsin`, giving 3 refs per cosine and 4 per sine) solves lane 15
// r168's cell grouping: near cosine lands in retail's `[esp+0x28]` counter cell and near sine shares the `local_9`
// distance cell (50 with far `locals` or `s_local`, with outer `local_9`/`local_22`, with `local_9`/`local_22` renames,
// or with local `y`/`x,y` stores inside `rot2d_sc`; `rot2d_cs` with direct `cos` 83, `fsin` before `fcos`). Remaining on
// the 50 lead: near-arm `y` row `xmm0`/`xmm1` schedule tie and 5-cell permutation (`local_9` at `+0x24` vs `+0x1c`,
// `local_22`/`far_chain` swapped `+0x18`/`+0x14`; `cmp_dbl` 193 puts `[+0x1c/+0x20/+0x24/+0x28]` in retail's places but
// emits `fstp; fld`). Other trials: direct `out->x/y` or `out->y` first 392/389 (`1668 B`, all-SSE); `ix`/`iy` locals
// 404 (`fr=0x6c`); `double d` return without `&local_9` 125 (`fr=0x68`, `0x29a190` 45; with `real arg_2` by value 151,
// with `local_10` first 125, renames 125/151); `real arg_2` by value with `&local_9` 252 (`1724 B`); inline `double`
// distance 188-209 (`fr=0x68`); `field_4` after `rot2d_sc` 434/425 (`1720 B`, `0x29a190` diff); ternary `cos` 434;
// `rot2d_dir` 446/397/182 (`fr=0x68`, `0x29a190` diff); `s_298c46 *entry` 337/284/207 (`bad=[]`).
// M3 lane GB r51 (78 fast trials across 6 batches with 0x298c30, 0x29a190 and 0x22bbca, all MATCH unless noted;
// control 305 at 1732/1732 B, +0x57, fr=0x64; body unchanged, held as a match-only lead): drove GB r49's 4-VA lead
// from 50 (`mk=10`) down to `18` (`1732/1732 B`, `+0x19b`, `431/431` insns, `fr=0x64`, `al=125`, `mk=0`, all
// peers MATCH): (1) far-arm `if (local_7 == 0) rot2d_sc(..., sinf(-local_22), cosf(local_22), &local_32); else ...`
// raises `local_22` to 5 pre-merge refs and lands `local_22` at retail's `[esp+0x14]` and `far_chain` at `[esp+0x18]`
// (30, `mk=10`); (2) `sinf`/`cosf` in both near and far matches the exact near-arm x87/SSE interleaving (24, `mk=0`,
// 44 without far `if`); (3) inline `{ real _c = cosf(...); real _s = sinf(...); point2f_set(..., _c * x - _s * y,
// x * _s + y * _c); }` in both near `if/else` arms flips the near `y` row to retail's `movss xmm1, [edi+4]; movss
// xmm0, [edi]` (`18`, `mk=0`), leaving ONLY 18 displacement bytes (`local_9`+near `_s` at `[esp+0x24]` vs `[esp+0x1c]`,
// `value#1` at `+0x1c` vs `+0x20`, `value#2` at `+0x20` vs `+0x24`). Proved that last 18-byte diff is a 4-ref vs 5-ref
// cell-sort boundary: moving `real _s` outside `if/else` (6/12 refs) jumps `local_9` to `[esp+0x14]` (`20` shared
// `mk=0` putting `value#1`/`value#2` at exact `+0x20`/`+0x24`, `36` separate `mk=0`); returning `real` from `dist2d`
// or `(local_9 = ...)` in `if` gives `local_9` 5 refs and exact `[+0x14..+0x30]` stack slots but emits `fstp; fld`
// (191/193, `mk=6`). Other trials: `dot_product2d` at `local_4` 391, at `local_5` / `point2f_set` at `local_1` / drop
// `local_31` / `local_22` `if/else` / `short local_20` / `real const *arg_7` / `local_9` renames & ref-out / `rot2d_sc`
// y-orders all tie 50/24; `sin(ternary)` 179; `long local_20` 205; pointer loop 215; `local_27` inside emitter 70/90
// (`fr=0x6c`); `local_0->velocity` direct 52; inline `double` / `float` dist 209..479; helper-free far `point2f_set`
// 131 (`1734 B`, `fxch`); near `for` loop 484; clean subset without `dist2d`/`if`-dup 445-449 (`0x29a190` diff).
// M3 lane 15 r173 (fast screen with 0x29a190 and 0x298c30, MATCH unless noted; control 305). Ranking ledger for the first
// difference: unity 38 = normalisation block 8 (four candidates) + near-arm stores 8 + 8 + far clamp 8 + 8 + 4, less 6
// for two live-only blocks; the scaled x 24 (normalisation block only, cost 6 x four candidates). Unity needs 24 or less
// (the tie then goes to the later-created scaled x). With the count a short, the count takes EBP as retail but the
// facing pointer is one candidate from the entry to the end (priority 103, only EBX left), so it is passed in EBX.
// Forms: the count and the inner far-arm counter both short 469 (1686 B, 0x29a190 684); the count as a signed char
// 305 (same code); the direction copy member-initialised with the count short 474 (1684 B, 0x29a190 684); the side
// flag declared ahead of the loop distance 305, as the loop body's first statement 305 (same code each). Body unchanged.
// M3 lane 15 r174 (fast screen with 0x298c30, 0x29a190 and 0x22bbca, all MATCH; control 305). GB r51's 18 lead rebuilt on
// today's main: 18 (1732 B, +0x19b). Frame reading on it (the frame is under 0x80 bytes, so cells keep creation order):
// the 4-byte objects enter in order local_22 (6 references), local_17 (5), the two arc-cosine argument homes (4 each,
// complete at the first and second clamp), the distance (4, complete only at the second emitter), so the distance's cell
// (which the near sines join, 3 references each) is created after both argument homes; retail's order needs the
// distance or a near sine to complete four references ahead of the first clamp, or the distance at five. Forms on the
// lead: one sine object per quarter turn assigned in each arm and one point store after the branch 366 (1764 B, the
// near arm all SSE); the emitter taking the distance as `real const &` 18 (same code); the distance test written
// threshold first 18 (same code); the rotation helper in the near arm as well re-measured 24; the near sine bound to a
// `real const &` for its two products, passed by `real const &` or by pointer to a rotation helper 18 each (same code,
// cells unchanged). Body unchanged.
// M3 lane GA r60 (58 fast trials across 5 batches with 0x298c30, 0x29a190 and 0x22bbca, all MATCH unless noted; control
// 305 at 1732/1732 B, +0x57, fr=0x64; body unchanged). Tested untried 4-ref near-sine and 5-ref distance mechanisms on
// GB r51's match-only lead family (f01: 30 at 1732 B, al=6, mk=6; g00c: 194 at 1720 B, mk=32; r01: 228 at 1720 B):
// sharing `real _s1` across quarter-turn 1 only moves `_s1` to `+0x14` (6 refs) while leaving `local_9` and quarter-turn 2
// `_s` at `+0x24` (233 vs 228, or 206 vs 194 with ternary clamp on `local_16`; 413 with `rot2d_sc`, `0x29a190` diff);
// hoisting `point2f_set` after `if/else` or ternary `sinf` with `turned_y` ahead of the branch (inline or via a two-site
// helper) turns the near arm all-SSE (394..411 at 1779..1795 B; double `sin` ternary 274 at 1763 B; without `turned_y`
// 331/334); `local_13` clamp repeating `arg_6 / local_9` as `if/else` or ternary (CSE collapses before cell counting,
// tying 194; double ternary 272); `dist2d` returning `double` with `&local_9` out (ties 194; without `&local_9` 284,
// `0x29a190` diff), taking `real &` (ties 194/228), or storing `*out_dist` inside both `if/else` arms (318 at 1736 B:
// MSVC sinks `fstp` into the far arm, confirming retail's unconditional `fst` before `jbe`); `local_9` declared at function
// top or before `for` (ties 194); `div_by_ptr` + `real const *` emitter distance (ties 194/228); mixed `rot2d_sc`/inline
// near turns (194/228/324); `field_c` stored member-by-member (201 at 1712 B) or before `field_1`/`if` (120/123/194).
// M3 lane 11 r202 (fast screen with 0x298c30, 0x29a190 and 0x22bbca, all MATCH; control 305): both arc-cosine clamps and
// the far clamp compared with float literals 398 (1685 B, first +0x6a); the far clamp alone so 365 (1717 B, +0xab); the
// facing test against `0.0f` 361 (1740 B, first +0x57); the far clamp written as a 1.0 default lowered by `if (arg_6 /
// local_9 < 1.0f)` 364 (1717 B, +0xab); the negated half width as `0.0f - arg_6` 305 (same code). Body unchanged.
// Forward direction read directly, scratch only for reverse 470. Facing projection in each sign branch
// 438, signed unit scale 434, testing the forward projection's sign 414, orienting the reference instead
// 392. Keeping a reversed vector for both candidates 473, one forward projection for both 414. Emitting
// the two angles from a list 536, with reverse-only scratch 605. Every form kept unity in XMM1. Retail
// copies the forward components and takes a separate signed projection before each weight call.
// M3 lane GB r62 (25 untried fast trials across 3 batches with 0x298c30, 0x29a190 and 0x22bbca, all MATCH unless
// noted; control 305 at 1732/1732 B, +0x57, fr=0x64; body unchanged): on main, `sinf`/`cosf` 382 (1759 B, fr=0x70), +
// `planar_scale`/`function_2994a1`/`vector2d_from_points2d`/`dot_product2d` 404 (1759 B, fr=0x70). On GB r51's `18`
// (`mk=0`) lead: `dist2d_298` returning `real` or `double` with plain `local_9 < arg_2->field_24` (no `(double)` cast),
// `arg_2->field_24 > local_9`, `local_9` before `local_10`, and `(local_9 = dist2d_298(...)) < arg_2->field_24` all still
// emit `fstp [esp+0x1c]; fld` at 191 (exact `[+0x14..+0x28]` slots; inline/single-expr/dy-first `sqrt` 335 at `+0x163`);
// inline `double dx, dy, d; real local_9 = (real)d;` (no `dist2d_298` helper) with `d < arg_2->field_24` hits `mk=0`
// (`431/431` insns, `1732/1732 B`) at 131 (`fr=0x68`, `local_9` at `+0x28`; with `local_9 <` 271 `fstp`; `dist2d_298`
// returning `double` into `double d` 131 `fr=0x68`, `0x29a190` diff); ternary `arg_6 / local_9` (with or without
// `local_13`), `real const *arg_7` in emitter, outer `local_9`, bool `dist2d_lt`, `real local_9 = 0.0f`, and `real &out`
// all tie 18 (`local_9` stays at 4 refs / `+0x24`); repeated `arg_6 / local_9` in `if` 329 (`fr=0x68`); inverted far-first
// `>=` / `!(<)` arms 334 / 333. Body unchanged.
// M3 lane 1 r207 (H2M_FAST with 0x29a190, 0x298c30 and 0x22bbca, all MATCH each run; control 305 at 1732/1732 B, first
// difference +0x57, aligned 257, masked 123): the side flag typed `byte` 320 (1740 B); the far arm's sine argument chosen
// by the side flag (`local_10 ? angle : -angle`) 313 (1728 B); both near-arm sine selections chosen by the side flag 307
// (1732 B, aligned 343); the angle difference `local_19[1]` formed ahead of the sum's wrap test 304 (aligned 264, masked
// 127; a gain of 1, not kept); the facing flag typed `byte` 305 (same code); the side selection with the facing flag
// as the outer test and the side in each arm 322 (1740 B). Unity stays in XMM1 in each. Body unchanged.
// M3 lane GB r66 (52 untried fast trials across 4 batches with 0x298c30, 0x29a190 and 0x22bbca, all MATCH unless
// noted; control 305 at 1732/1732 B, +0x57, fr=0x64; body unchanged, held as a match-only lead): drove GB r51's `18`
// lead (`mk=0`) down to **`3`** (`1732/1732 B`, `+0x192`, `431/431` insns, `fr=0x64`, `mk=2`, all 3 peers `MATCH`,
// held as a patch): returning `sqrtf(dy * dy + dx * dx)` (or `(real)sqrt((real)(dy * dy + dx * dx))` or `real sq =
// (real)(dy * dy + dx * dx); return (real)sqrt(sq);`, with `dx * dx + dy * dy`, plain `inline` or `__forceinline`,
// or `< (double)arg_2->field_24`) from `dist2d_298` with `bool local_10 = local_7 == 1;` ahead of `real local_9 =
// dist2d_298(...)` emits non-popping `fst dword ptr [esp + 0x1c]` with 5 references on `local_9`, matching every stack
// slot (`+0x14..+0x28`) and 428/431 instructions (1729/1732 B) byte for byte -- leaving ONLY `fstp st(2); fstp st(0);
// fsqrt` vs retail `fsqrt; fstp st(2); fstp st(0)` (3 bytes at `+0x192`). Without `dist2d_298`, inline `sqrtf` of the
// `(double)` differences hits `46` (`1732/1732 B`, `+0x163`, `fr=0x64`, exact stack slots, `dy` before `dx` + 3-byte
// `fsqrt`; inline `double dx, dy` + `sqrtf` `142` `fr=0x68`); `rot2d_sc` at all 6 near+far sites on the `3` lead hits
// `11` (`+0x192`); `local_9` ahead of `local_10` reverts to `fstp; fld` (`193`); `sqdist2d`, `void` out, `double` return
// without cast, `real r` local, `double sq`, `*out < limit`, `to_real_r(double const &)`, and `(real)(float)d` all emit
// `fstp; fld` (`191`; `to_real_d` by value `271` `fr=0x68`, `0x29a190` diff); `(real)(dy*dy)+(real)(dx*dx)` `346`;
// `real dx, dy` in `dist2d_298` `447`/`462` (`fr=0x74`, `0x29a190` diff); on the `18` lead: `planar_normalize` `18`,
// `sinf(local_7==0?...)` near/rot/far `287`/`289`/`237`, `q1`/`both` shared `_s` with inner `_c` `38` (`mk=0`), `arg_6 >
// local_9` / `local_9 > arg_6` `318`, far `if` duplicating emit1/both `700`/`450` (confirmed 5/6 pre-merge refs move
// `local_9` to `+0x18`/`+0x14`). On main (`305`): `real dx, dy` `distance2d` `432`, inline `sqrtf` `307`, ternary
// clamps `305`. Body unchanged.
// @retail 0x298d90
void function_298d90(long arg_0, long arg_1, s_298c30 const *arg_2, point2f const *arg_3,
	point2f const *arg_4, point2f const *arg_5, real arg_6, point2f const *arg_7, point2f const *arg_8)
{
	long const *const local_28 = &arg_0;
	long local_29 = *local_28;
	(void)local_29;
	s_slot_object_view *local_0 = object_get(arg_1);
	point2f local_1 = { arg_7->x + arg_8->x, arg_7->y + arg_8->y };
	point2f local_2 = *arg_8;
	function_298df3(&local_2);
	point2f local_27;
	point2f local_3[2];
	real local_30 = -arg_6;
	function_2994a1(arg_7, local_30, arg_4, &local_3[0]);
	function_2994a1(arg_7, arg_6, arg_4, &local_3[1]);
	bool local_4 = local_2.x * arg_3->x + local_2.y * arg_3->y >= 0.0;
	point2f const *local_31 = (point2f const *)((byte *)local_0 + 0x88);
	real local_5 = local_31->y * arg_3->y + arg_3->x * local_31->x;
	g_504938 = 0;
	for (short local_7 = 0; local_7 < 2; local_7++)
	{
		point2f *local_8 = &local_3[local_7];
		bool local_10 = local_7 == 1;
		real local_9 = dist2d_298(&local_1, local_8);
		if (local_9 < arg_2->field_24)
		{
			g_5047f8[g_504938].field_4 = 1.5707963705062866f;
			if (local_7 == 0)
				{
					real _c = cosf(1.5707963705062866f);
					real _s = sinf(-1.5707963705062866f);
					point2f_set(&g_5047f8[g_504938].field_c, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			else
				{
					real _c = cosf(1.5707963705062866f);
					real _s = sinf(1.5707963705062866f);
					point2f_set(&g_5047f8[g_504938].field_c, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			g_5047f8[g_504938].field_0 = local_10;
			g_5047f8[g_504938].field_1 = false;
			g_5047f8[g_504938].field_8 = 1.0f;
			g_5047f8[g_504938].field_18 = g_504938;
			g_504938++;
			g_5047f8[g_504938].field_4 = -1.5707963705062866f;
			if (local_7 == 0)
				{
					real _c = cosf(-1.5707963705062866f);
					real _s = sinf(1.5707963705062866f);
					point2f_set(&g_5047f8[g_504938].field_c, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			else
				{
					real _c = cosf(-1.5707963705062866f);
					real _s = sinf(-1.5707963705062866f);
					point2f_set(&g_5047f8[g_504938].field_c, _c * arg_3->x - _s * arg_3->y, arg_3->x * _s + arg_3->y * _c);
				}
			g_5047f8[g_504938].field_0 = local_10;
			g_5047f8[g_504938].field_1 = false;
			g_5047f8[g_504938].field_8 = 1.0f;
			g_5047f8[g_504938].field_18 = g_504938;
			g_504938++;
		}
		else
		{
			real local_13 = arg_6 / local_9;
			if (local_13 > 1.0)
				local_13 = 1.0f;
			real local_14 = function_50650(local_13);
			point2f local_15;
			vector2d_from_points2d(local_8, &local_1, &local_15);
			function_298df3(&local_15);
			real local_16 = dot_product2d((vector2f const *)&local_15, (vector2f const *)arg_4);
			if (local_16 > 1.0)
				local_16 = 1.0f;
			else if (local_16 < -1.0)
				local_16 = -1.0f;
			real local_17 = function_50650(local_16);
			real local_18;
			if (local_7 != 0)
				local_18 = local_4 ? 3.1415927410125732f - local_17 : local_17 + 3.1415927410125732f;
			else
				local_18 = !local_4 ? 6.2831854820251465f - local_17 : local_17;
			real local_19[2];
			local_19[0] = local_18 + local_14;
			if (local_19[0] > 6.2831854820251465f)
				local_19[0] -= 6.2831854820251465f;
			local_19[1] = local_18 - local_14;
			for (byte local_20 = 0; local_20 < 2; local_20++)
			{
				real local_22 = local_19[local_20] >= 0.0f ? local_19[local_20] - 6.2831854820251465f : local_19[local_20] + 6.2831854820251465f;
				point2f local_32;
				if (local_7 == 0)
					rot2d_sc(arg_3, sinf(-local_22), cosf(local_22), &local_32);
				else
					rot2d_sc(arg_3, sinf(local_22), cosf(local_22), &local_32);
				function_2992ba(local_10, &local_19[local_20], &local_32, &local_2, arg_1, arg_2, local_9, local_5, arg_5, &local_27);
				function_2992ba(local_10, &local_22, &local_32, &local_2, arg_1, arg_2, local_9, local_5, arg_5, &local_27);
			}
		}
	}
}

struct s_299460
{
	long field_0;
	long field_4;
	point2f field_8;
	real field_10;
};

struct s_29946c
{
	short field_0;
	short field_2;
	byte field_4[8];
	s_299460 field_c[64]; // 0x2c0d00 adds no more than 64; verified at 0x2c0d04
};

short function_2108a0(long arg_0);

__forceinline s_pathfinding_data *function_29962f()
{
	s_pathfinding_data *local_0 = NULL;
	if (*(long *)((byte *)g_4e0348 + 0xc4) > 0)
		local_0 = *(s_pathfinding_data **)((byte *)g_4e0348 + 0xc8);
	return local_0;
}

__forceinline real function_299a36(point3f const *arg_0, point3f const *arg_1, vector3f *arg_2)
{
	arg_2->i = arg_1->x - arg_0->x;
	arg_2->j = arg_1->y - arg_0->y;
	arg_2->k = arg_1->z - arg_0->z;
	real local_0 = (real)sqrt(arg_2->j * arg_2->j + (arg_2->i * arg_2->i + arg_2->k * arg_2->k));
	if (!(0.0001f > fabs(local_0)))
	{
		real local_1 = 1.0f / local_0;
		vector3f_scale(arg_2, local_1, arg_2);
	}
	else
		local_0 = 0.0f;
	return local_0;
}

__forceinline real function_299ae9(point3f const *arg_0, point3f const *arg_1)
{
	real local_0 = arg_0->x - arg_1->x;
	real local_1 = arg_0->y - arg_1->y;
	real local_2 = arg_0->z - arg_1->z;
	return (real)sqrt(local_0 * local_0 + (local_1 * local_1 + (local_2 * local_2)));
}

__forceinline void function_29991b(point2f const *arg_0, real arg_1, real arg_2,
	point3f const *arg_3, real arg_4, point2f *rot, point3f *arg_5)
{
	rot->x = arg_0->x * arg_2 - arg_0->y * arg_1;
	rot->y = arg_0->y * arg_2 + arg_0->x * arg_1;
	arg_5->x = rot->x + arg_3->x;
	arg_5->y = rot->y + arg_3->y;
	arg_5->z = arg_4;
}

__forceinline void function_2994a1(point2f const *arg_0, real arg_1,
	point2f const *arg_2, point2f *arg_3)
{
	arg_3->x = arg_1 * arg_2->x + arg_0->x;
	arg_3->y = arg_1 * arg_2->y + arg_0->y;
}

// sweeps a candidate turn arc against pathfinding sectors and obstacles
// @retail 0x299460
bool function_299460(long arg_0, s_298c46 *arg_1, s_298c30 const *arg_2,
	point3f const *arg_3, vector3f const *arg_4, vector3f const *arg_5,
	real arg_6, s_29946c const *arg_7)
{
	bool local_0 = true;
	s_actor_view *local_1 = actor_get(arg_0);
	point2f local_2;
	if (arg_1->field_0)
	{
		function_2994a1((point2f const *)arg_3, arg_6, (point2f const *)arg_5, &local_2);
	}
	else
	{
		function_2994a1((point2f const *)arg_3, -arg_6, (point2f const *)arg_5, &local_2);
	}
	real local_3 = *(real *)((byte const *)arg_2 + 0x14);
	short local_4 = function_2108a0(*(long *)((byte *)local_1 + 0x28c));
	point3f *local_5 = (point3f *)((byte *)local_1 + 0x27c);
	vector3f local_6;
	vector3f forward;
	function_210770(local_4, arg_4, &forward);
	function_210770(local_4, arg_5, &local_6);
	point3f local_7;
	if (arg_1->field_0)
	{
		function_2994a1((point2f const *)local_5, arg_6, (point2f const *)&local_6, (point2f *)&local_7);
	}
	else
	{
		real reverse_radius = -arg_6;
		function_2994a1((point2f const *)local_5, reverse_radius, (point2f const *)&local_6, (point2f *)&local_7);
	}
	vector3f local_8;
	vector3f_scale(&local_6, -1.0f, &local_8);
	bool local_9 = false;
	bool local_10 = false;
	long local_11 = *(long *)((byte *)local_1 + 0x28c);
	if (local_11 != NONE)
	{
		s_path_trace_result local_12, local_13, local_14;
		function_26c590(function_29962f(), local_5, local_11, NONE, &local_6, local_3, NULL, &local_12);
		long local_15 = ((s_sector_trace_result *)&local_12)->sector_index;
		function_26c590(function_29962f(), local_5, local_11, NONE, &local_8, local_3, NULL, &local_13);
		long local_16 = ((s_sector_trace_result *)&local_13)->sector_index;
		point2f local_17, local_18, local_19;
		if (arg_1->field_0)
		{
			real scale = -(arg_6 - local_12.distance);
			planar_scale((vector2f const *)&local_6, scale, (vector2f *)&local_17);
			scale = -(local_13.distance + arg_6);
			planar_scale((vector2f const *)&local_6, scale, (vector2f *)&local_18);
			scale = -arg_6;
			planar_scale((vector2f const *)&local_6, scale, (vector2f *)&local_19);
		}
		else
		{
			real forward_scale = local_12.distance + arg_6;
			real reverse_scale = arg_6 - local_13.distance;
			real center_scale = arg_6;
			planar_scale((vector2f const *)&local_6, forward_scale, (vector2f *)&local_17);
			planar_scale((vector2f const *)&local_6, reverse_scale, (vector2f *)&local_18);
			planar_scale((vector2f const *)&local_6, center_scale, (vector2f *)&local_19);
		}
		point3f local_20 = *local_5;
		point3f local_21;
		function_2994a1((point2f const *)local_5, local_12.distance, (point2f const *)&local_6, (point2f *)&local_21);
		local_21.z = local_5->z;
		point3f local_22;
		real reverse_offset = -local_13.distance;
		function_2994a1((point2f const *)local_5, reverse_offset, (point2f const *)&local_6, (point2f *)&local_22);
		local_22.z = local_5->z;
		short local_23 = (short)ceil(fabs(arg_1->field_4) * 1.2732394933700562f);
		real angle_cosine;
		point2f rotated;
		point3f local_24, local_25, local_26;
		for (short local_27 = 1; local_27 <= local_23; local_27++)
		{
			real local_28 = arg_1->field_4 < 0.0f ? -local_27 * 0.7853981852531433f : local_27 * 0.7853981852531433f;
			if (local_27 == local_23)
				local_28 = arg_1->field_4;
			if (!arg_1->field_0)
				local_28 *= -1.0f;
			real local_29 = sinf(local_28);
			angle_cosine = cosf(local_28);
			if (!local_10)
				function_29991b(&local_17, local_29, angle_cosine, &local_7, arg_3->z, &rotated, &local_24);
			function_29991b(&local_19, local_29, angle_cosine, &local_7, arg_3->z, &rotated, &local_25);
			if (!local_9)
				function_29991b(&local_18, local_29, angle_cosine, &local_7, arg_3->z, &rotated, &local_26);
			real local_31 = function_299a36(&local_20, &local_25, &local_6);
			if (!local_10)
			{
				real local_32 = function_299ae9(&local_21, &local_24);
				local_10 = function_26c590(function_29962f(), &local_21, local_15, NONE, &local_6, local_32, NULL, &local_12);
				if (!local_10)
					local_15 = ((s_sector_trace_result *)&local_12)->sector_index;
				else
					arg_1->field_8 *= 0.8f;
			}
			bool local_33 = function_26c590(function_29962f(), &local_20, local_11, NONE, &local_6, local_31, NULL, &local_14);
			if (!local_33)
				local_11 = ((s_sector_trace_result *)&local_14)->sector_index;
			if (!local_9)
			{
				real local_34 = function_299ae9(&local_22, &local_26);
				local_9 = function_26c590(function_29962f(), &local_22, local_16, NONE, &local_6, local_34, NULL, &local_13);
				if (!local_9)
					local_16 = ((s_sector_trace_result *)&local_13)->sector_index;
				else
					arg_1->field_8 *= 0.8f;
			}
			if (local_33 || (local_10 && local_9))
			{
				arg_1->field_4 = arg_1->field_0 ? local_28 : -local_28;
				arg_1->field_8 *= (real)(local_27 - 1) / local_23;
				local_0 = false;
				break;
			}
			local_20 = local_25;
			local_21 = local_24;
			local_22 = local_26;
		}
		if (local_0 && arg_7)
		{
			short local_35 = NONE;
			real local_36 = 0.0f;
			for (short local_37 = 0; local_37 < arg_7->field_2; local_37++)
			{
				s_299460 const *local_38 = &arg_7->field_c[local_37];
				s_slot_object_view *local_39 = object_get(local_38->field_4);
				if (local_39->type == 0)
				{
					long local_40 = *(long *)((byte *)local_39 + 0x12c);
					if (local_40 != NONE)
					{
						s_actor_view *owner = actor_get(local_40);
						if (function_1df560(local_1->unknown024, owner->unknown024))
							continue;
					}
				}
				real local_41 = local_2.x - local_38->field_8.x;
				real local_42 = local_2.y - local_38->field_8.y;
				real local_43 = (real)sqrt(local_41 * local_41 + local_42 * local_42);
				real local_44 = local_38->field_10 + local_3 + arg_6;
				real local_45 = arg_6 - local_3 - local_38->field_10;
				if (!(local_44 > local_43 && local_43 > local_45))
					continue;
				point2f local_46;
				vector2d_from_points2d(&local_2, &local_38->field_8, &local_46);
				function_298df3(&local_46);
				bool local_47 = dot_product2d((vector2f const *)&local_46, (vector2f const *)arg_4) >= 0.0f;
				real local_48 = dot_product2d((vector2f const *)&local_46, (vector2f const *)arg_5);
				real local_49 = function_50650(local_48 > 1.0 ? 1.0 : local_48 < -1.0 ? -1.0 : local_48);
				real local_50;
				if (arg_1->field_0)
					local_50 = local_47 ? 3.1415927410125732f - local_49 : local_49 + 3.1415927410125732f;
				else
					local_50 = !local_47 ? 6.2831854820251465f - local_49 : local_49;
				real local_51;
				if (arg_1->field_4 > 0.0 ? arg_1->field_4 > local_50 :
					local_50 > arg_1->field_4 + 6.2831854820251465f)
					local_51 = arg_6 > local_43 ? local_43 - local_45 : local_44 - local_43;
				else
				{
					point2f local_55;
					if (arg_1->field_0)
					{
						real local_52 = arg_1->field_4 + 3.1415927410125732f;
						rot2d_sc((point2f const *)arg_5, sinf(local_52), cosf(local_52), &local_55);
					}
					else
					{
						rot2d_sc((point2f const *)arg_5, sinf(-arg_1->field_4), cosf(-arg_1->field_4), &local_55);
					}
					point2f local_56;
					function_2994a1(&local_2, arg_6, &local_55, &local_56);
					vector2d_from_points2d(&local_38->field_8, &local_56, &local_56);
					local_51 = local_3 + local_38->field_10 - magnitude2d((vector2f const *)&local_56);
					if (!(local_51 > 0.0f))
						continue;
				}
				local_51 /= local_3;
				if (local_35 == NONE || local_51 > local_36)
				{
					local_35 = local_37;
					local_36 = local_51;
				}
			}
			if (local_35 != NONE)
			{
				local_0 = false;
				if (local_36 > 1.0)
					arg_1->field_8 = 0.0f;
				else
					arg_1->field_8 *= 1.0f - local_36;
			}
		}
		return local_0;
	}
	return true;
}
union vector2f;
real function_11cc90(vector2f const *a, vector2f const *b);
extern vector2f *g_468778;
real function_30bf0(vector3f *arg_0);
real normalize2d(point2f *arg_0);
point3f *function_b9dd0(long arg_0, point3f *arg_1);
void function_26c180(long arg_0);
bool function_1f9760(long arg_0, long arg_1, point3f const *arg_2, real arg_3,
	bool *arg_4, bool *arg_5, vector3f *arg_6);
bool function_1f9240(long arg_0, s_path_settings *arg_1);
void obstacle_list_group(s_obstacle_list *arg_0, real arg_1);
void __stdcall function_2c0d60(long arg_1, byte arg_2, s_path_settings const *arg_3,
	s_obstacle_list *arg_4, s_obstacle_list *arg_5, point3f const *arg_6, real arg_7, vector3f const *arg_8,
	vector3f const *arg_0, long arg_9, long arg_10);
real function_1f99d0(long arg_0, long arg_1, short arg_2, point2f const *arg_3,
	point2f const *arg_4, point2f const *arg_5, s_obstacle_list const *arg_6);
real function_1f9e70(long arg_0, long arg_1, point2f const *arg_2, vector2f const *arg_3,
	vector2f const *arg_4, vector2f const *arg_5, vector2f const *arg_6, real arg_7, bool arg_8);

__forceinline void function_29a20e(vector3f *arg_0)
{
	arg_0->k = 0.0f;
	real local_0 = (real)sqrt(arg_0->i * arg_0->i + arg_0->j * arg_0->j);
	if (!(0.0001f > fabs(local_0)))
	{
		real local_1 = 1.0f / local_0;
		arg_0->i *= local_1;
		arg_0->j *= local_1;
		arg_0->k *= local_1;
	}
}

// @retail 0x29a190
void function_29a190(long arg_0, long arg_1, vector3f const *arg_2, vector3f *arg_3,
	short *arg_4, real *arg_5, bool *arg_6, bool *arg_7, short arg_8)
{
	byte *local_0 = (byte *)actor_get(arg_0);
	s_slot_object_view *local_1 = object_get(arg_1);
	s_298c30 const *local_2 = (s_298c30 const *)function_1e5450(arg_0, *(long *)local_1);
	bool local_3 = false;
	bool local_4 = false;
	if (arg_8 == 0)
	{
		real const *local_rate = (real const *)(local_0 + 0x670);
		*(real *)(local_0 + 0x674) = *local_rate;
	}
	vector3f const *facing_axis = (vector3f const *)(local_0 + 0x290);
	vector3f local_5 = *facing_axis;
	bool *local_turning = (bool *)(local_0 + 0x6d1);
	*local_turning = false;
	function_29a20e(&local_5);
	point2f const *axis = (point2f const *)g_468778;
	real local_6 = function_11cc90((vector2f const *)axis, (vector2f const *)&local_5);
	if (!*(bool *)(local_0 + 0x5d0) || *(bool *)(local_0 + 0x5d2) || !local_2)
	{
		*(real *)(local_0 + 0x670) = 0.0f;
		*(bool *)(local_0 + 0x678) = false;
	}
	else
	{
		point3f local_7;
		function_b9dd0(arg_1, &local_7);
		real local_8 = local_2->field_20;
		real local_9 = (real)sqrt(arg_2->i * arg_2->i + arg_2->j * arg_2->j + arg_2->k * arg_2->k);
		function_26c180(arg_0);
		vector3f local_10;
		if (function_1f9760(arg_0, arg_1, &local_7, local_9, &local_4, &local_3, &local_10))
		{
			*arg_7 = true;
		}
		else
		{
			if (local_3)
			{
				local_10.k = 0.0f;
				if (function_30bf0(&local_10) == 0.0f)
					local_3 = false;
			}
			vector3f local_11 = {-local_5.j, local_5.i, 0.0f};
			s_obstacle_list local_12;
			s_obstacle_list *local_13 = &local_12;
			s_path_settings local_14;
			if (*(bool *)(local_0 + 0x478))
				local_13 = NULL;
			else
			{
				function_1f9240(arg_0, &local_14);
				local_12.group_count = 0;
				local_12.count = 0;
				local_12.flag0_count = 0;
				local_12.flag3_count = 0;
				*(short *)local_12.unknown08 = 0;
				function_2c0d60(arg_0, true, &local_14, &local_12, 0, &local_7, local_8 * 3.0f, arg_2, 0, arg_1, NONE);
				obstacle_list_group(&local_12, *(real *)((byte const *)local_2 + 0x14));
			}
			s_298c46 *local_15 = (s_298c46 *)(local_0 + 0x654);
			bool local_16 = true;
			bool local_21 = true;
			if (!*(bool *)(local_0 + 0x40) && *(bool *)(local_0 + 0x678))
			{
				real local_17 = dot_product2d((vector2f const *)&local_15->field_c, (vector2f const *)&local_5);
				if (!(local_17 > 0.0f))
					local_16 = false;
				else if (!(local_17 > 0.93f))
				{
					bool local_18 = dot_product2d((vector2f const *)&local_15->field_c, (vector2f const *)&local_11) > 0.0f;
					if (local_15->field_0)
						local_16 = (local_15->field_4 > 0.0f && !local_18) || (local_15->field_4 < 0.0f && local_18);
					else
						local_16 = (local_15->field_4 > 0.0f && local_18) || (local_15->field_4 < 0.0f && !local_18);
				}
			}
			if (local_16)
			{
				function_298d90(arg_0, arg_1, local_2, (point2f *)&local_5, (point2f *)&local_11,
					local_3 ? (point2f *)&local_10 : NULL, local_8, (point2f *)&local_7, (point2f const *)arg_2);
				short local_19 = *(short *)(local_0 + 0x66c);
				if (local_19 >= 0 && local_19 < g_504938)
					g_5047f8[local_19].field_8 *= 1.25f;
				short local_20 = 0;
				local_21 = false;
				for (;;)
				{
					short local_22 = NONE;
					real local_23 = 0.0f;
					for (short local_24 = 0; local_24 < g_504938; local_24++)
					{
						if (g_5047f8[local_24].field_8 > local_23)
						{
							local_23 = g_5047f8[local_24].field_8;
							local_22 = local_24;
						}
					}
					if (local_22 == NONE)
						break;
					if (local_20 & (1 << local_22))
					{
						if (!(g_5047f8[local_22].field_8 > 0.0f))
							break;
						local_21 = true;
					}
					if (function_299460(arg_0, &g_5047f8[local_22], local_2, &local_7,
						&local_5, &local_11, local_8, (s_29946c const *)local_13))
						local_21 = true;
					else
					{
						local_20 |= 1 << local_22;
						if (!local_21)
							continue;
					}
					local_15->field_0 = g_5047f8[local_22].field_0;
					local_15->field_1 = g_5047f8[local_22].field_1;
					local_15->field_4 = g_5047f8[local_22].field_4;
					local_15->field_8 = g_5047f8[local_22].field_8;
					local_15->field_c = g_5047f8[local_22].field_c;
					local_15->field_18 = g_5047f8[local_22].field_18;
					*(bool *)(local_0 + 0x678) = true;
					break;
				}
			}
			else
			{
				if (local_15->field_0)
					local_15->field_4 -= local_6 - *(real *)(local_0 + 0x668);
				else
					local_15->field_4 += local_6 - *(real *)(local_0 + 0x668);
				local_15->field_4 = -3.1415927410125732f > local_15->field_4 ? -3.1415927410125732f :
					(local_15->field_4 > 3.1415927410125732f ? 3.1415927410125732f : local_15->field_4);
			}
			if (local_21)
			{
				real local_27 = 0.0f;
				if (local_3 && local_15->field_4 > 0.0f && !local_15->field_1)
				{
					long path_offset = *(char *)(local_0 + 0x53a) * 0x1c;
					local_27 = function_1f99d0(arg_0, arg_1, (short)!local_4,
						(point2f const *)(local_0 + 0x548 + path_offset),
						(point2f const *)&local_7, (point2f const *)&local_10, local_13);
				}
				real local_28 = *(real *)((byte const *)local_2 + 0x30) * 0.01745329238474369f;
				real local_29 = *(real *)((byte const *)local_2 + 0x38);
				real local_30;
				if (local_15->field_0)
				{
					local_30 = (local_27 + local_15->field_4) * local_29;
					if (local_15->field_4 < 0.0f && local_15->field_1)
						local_30 = -local_28;
				}
				else
				{
					local_30 = (local_27 - local_15->field_4) * local_29;
					if (local_15->field_4 < 0.0f && local_15->field_1)
						local_30 = local_28;
				}
				if (-local_28 > local_30)
					local_30 = -local_28;
				else if (local_30 > local_28)
					local_30 = local_28;
				real local_31 = (real)sin(local_30);
				real local_32 = (real)cos(local_30);
				arg_3->k = 0.0f;
				arg_3->i = local_5.i * local_32 - local_31 * local_5.j;
				arg_3->j = local_31 * local_5.i + local_32 * local_5.j;
				if (function_30bf0(arg_3) == 0.0f)
					*arg_3 = *facing_axis;
				real local_33;
				if (local_15->field_4 >= 0.0f)
				{
					point2f local_34 = *(point2f const *)arg_2;
					normalize2d(&local_34);
					local_33 = function_1f9e70(arg_0, arg_1, (point2f *)&local_7, (vector2f *)&local_34,
						(vector2f *)arg_3, (vector2f *)&local_5, local_3 ? (vector2f *)&local_10 : NULL, local_9, false);
				}
				else
					local_33 = -1.0f;
				vector3f const *velocity = (vector3f const *)((byte *)local_1 + 0x88);
				real local_35 = velocity->j * local_5.j;
				local_35 += velocity->k * local_5.k;
				local_35 += velocity->i * local_5.i;
				real local_36 = *(real *)((byte const *)local_2 + 0x68);
				real local_37;
				if (local_36 > 0.0f)
					local_37 = *(real *)((byte const *)local_2 + 0x6c);
				else
				{
					local_37 = 4.019999980926514f;
					local_36 = 6.0f;
				}
				real local_38 = (local_33 - local_35 / local_36) * local_37 + local_33;
				if (local_38 > 0.0f && *(real *)((byte const *)local_2 + 0x60) > 0.0f)
				{
					real local_40 = local_38 - *(real *)(local_0 + 0x674);
					if (local_40 > *(real *)((byte const *)local_2 + 0x60))
						local_40 = *(real *)((byte const *)local_2 + 0x60);
					local_38 = *(real *)(local_0 + 0x674) + local_40;
				}
				*(real *)(local_0 + 0x670) = 0.0f > local_38 ? 0.0f : local_38;
				*arg_5 = local_38;
				*arg_5 = *arg_5 > *(real *)((byte const *)local_2 + 0x50) ?
					*(real *)((byte const *)local_2 + 0x50) :
					(-*(real *)((byte const *)local_2 + 0x50) > *arg_5 ?
						-*(real *)((byte const *)local_2 + 0x50) : *arg_5);
				*arg_5 = *arg_5 > 1.0f ? 1.0f : (-1.0f > *arg_5 ? -1.0f : *arg_5);
				*arg_6 = false;
			}
			else
			{
				*(bool *)(local_0 + 0x5d0) = false;
				*(short *)(local_0 + 0x5d6) = 0;
				*local_turning = false;
				*arg_6 = true;
			}
			*arg_4 = 0;
		}
	}
	*(real *)(local_0 + 0x668) = local_6;
}
