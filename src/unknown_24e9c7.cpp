// @flags /O1 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "globals.h"
#include "view_context_storage.h"
#include "bitmap_sequences.h"

struct s_float_rect;
struct s_widget_quad_2b11;
void function_22a664(s_widget_quad_2b11 const *arg_0, s_float_rect const *arg_1,
	long arg_2, long arg_3, long arg_4);
extern real g_4e69c0[4];


struct s_4e6950
{
	color3f field_0;
	point3f field_c;
	real value18;
	real value1c;
	real value20;
	real value24;
	byte unknown28[0x70 - 0x28];
	real user_values[4];
};
extern s_4e6950 g_4e6950;

/* the hud globals' marker kinds (+0x408) */
struct s_24e9c7_kind
{
	long unknown00;
	long bitmap_index;
	long unknown08;
	long shader_index;
	short sequence_index;
	byte unknown12[0x24 - 0x12];
};

struct s_24e9c7_kinds_view
{
	byte unknown00[0x408];
	long count;
	s_24e9c7_kind *entries;
};

struct s_24e9c7_marker
{
	bool use_full_alpha;
	byte unknown01[3];
	long kind;
	byte unknown08[0x24 - 8];
	color3f color;
	point3f point;
	real alpha;
	real value40;
};

struct s_24e9c7_placement
{
	real forward_i;
	real forward_j;
	real x;
	real y;
	real size;
	bool hidden;
	byte unknown15[3];
	real fade;
	real unknown1c;
	real scale;
};

struct s_24e9c7_point
{
	real x, y;
};

struct s_24e9c7_points
{
	s_24e9c7_point n[4];
};

/* Draws one marker's sprite at its placement; returns the sprite's height. */
// score 125 (was 125): The result home remains eight bytes high, and the early across-axis product still lacks its retail spill.
// Positive corners before negative corners, all upper vertices first, origins first, or separate components by side:
// in-place negation 149/149/149/154. Separately initialized negative displacement 149/146/148/148.
// MiniMax E (11-20): no new form and no lower score (125): retail computes the across-j product right after the size and
// spills it at once to [ebp-8], later reusing that slot for the side point's y, so its result float sits at [ebp-0x10];
// this build sinks both across products into the side computation, so they never get a stack home, the result stays at
// [ebp-8] and the kind and bitmap homes sit eight bytes above retail's. The forms the earlier rounds recorded (across
// products stored at their definition, the side point set to them, the half-width conversions) all score worse or sit
// under the eight-point bar, so the body is unchanged.
// MiniMax C (11-20): no new form, no lower score (125): the side point declared at function scope instead of inside the
// corner block compiles to the same code, so the frame's homes are not set by the declaration order; the result, kind
// and bitmap homes are still eight bytes above retail's; a permuter run with annealing (18 tries, 301 s, 1 confirming
// build) reached 124, one point, and was not kept.
// MiniMax B (11-20): no new form, no lower score (125): the result, kind and bitmap homes are still eight bytes
// above retail's and the early across-axis product still has no retail spill at [ebp-8]; this build sinks the two
// across products into the side computation, so they never get a stack home and the frame slots stay high. The
// corner sums written with the other operand first give the same code, and `back + (up + origin)` grows the body
// to 749 bytes (137). No form found this round.
// Earlier 125 (was 125): round 112 (m3 lane 12) note at the end. The frame size, the bounds stores and the marker copy agree; what is
// left is the result, kind and bitmap homes eight bytes above retail's, the 1.0 constant in
// xmm4 where retail uses xmm5, and the geometric SSE schedule — no source form found this round.
// MiniMax R (11-17): no new form, no lower score (125): the corner sums written with the other operand first (up + origin, then back + that) compile to the same code, and the same sums written as back + (up + origin) grow the body to 749 bytes (137); retail still computes the two across products right after the size and spills the second to [ebp-8], so the result, kind and bitmap homes stay eight bytes above retail's and the 1.0 constant stays in xmm4 where retail uses xmm5.
// MiniMax S (11-15): no new form, no lower score (125, was 125): the file's /O2 flag measures 279, so it keeps /O1, and a
// permuter run over this body (86 tries) stays at the starting score; a second run with a new seed reaches 121 only by making
// the height volatile, which is not kept; retail computes the two across products right after the size and spills the second to
// [ebp-8], which this build sinks into the side computation, so the result, kind and bitmap homes stay eight bytes above
// retail's and the 1.0 constant stays in xmm4 where retail uses xmm5.
// MiniMax G (11-14): no new form, no lower score (125, was 125): retail's early across-product spill at [ebp-8] still has no counterpart here, so the result, kind and bitmap homes stay eight bytes above retail's and the 1.0 constant stays in xmm4 where retail uses xmm5; the extra room comes from retail's scratch chain of summed values below the marker copy, which this build keeps in registers, and no form listed in the earlier rounds' notes produces that chain.
// MiniMax B (11-12): no new form, no lower score (125, was 125): retail computes the two across products early and
// spills the second one to [ebp-8], which it then reuses for the side vector's y, so its result home is [ebp-0x10];
// this build sinks the products into the side computation, so they never get a stack home and the frame slots stay
// eight bytes above retail's.
// MiniMax G (11-11): no new form, no lower score (125): the result, kind and bitmap homes stay eight bytes above
// retail's, the 1.0 constant stays in xmm4 where retail uses xmm5, and the sprite bounds are copied through esi where
// retail loads the sprite pointer into eax. This round: the corner offsets written as `-side.x` and `-side.y` in place
// of the back vector 167 (722 bytes), the two across products as one point-typed local 144 (746 bytes), the half width
// and side before the height 131, the back vector from the across products 154 (753 bytes), the corner sums written
// out per component 229 (664 bytes), the negation spelled `size * (0.0f - forward_j)` 138 (739 bytes), the across-j
// operand order swapped 125 and the scale read before the size 125 (the same code each). A named sprite pointer for
// the bounds copy gives retail's `mov eax` / `lea esi` staging and 123, but it is a pointer local used once, so it is
// not kept; the across values as one array 142 and the size inlined into the products 141. The permuter (612 s, 103
// tries) also ends at 123, again by swapping two arguments of function_22a664, which changes what that call receives,
// so the body stays.
// M3 lane 1 r96 (fast, 0x22a664 matched): the alpha as one conditional expression stored straight into the global 125;
// the kind test as two nested ifs 125; across i as `-size * forward_j` 125; the half width converted once into a named
// real used for both side products 123 (two points: not kept), with the full width named then halved 123, with the named
// real declared right after the half width 125, with `size * (0.0f - forward_j)` 134 (739 B), with side before up 125;
// the side and back products moved after the first corner's origin copy 138 (740 B; across still sinks). Re-measured:
// constant-first size 125, the bounds as one initializer 125, the marker's kind in a long local 130.
// MiniMax C (11-09): no new form, no lower score (125): the full build's diff shows the group of
// the result, kind and bitmap homes eight bytes above retail's, with retail's spill at -8 and its
// unused slot at -0xc above them, and the 1.0 constant in xmm4 where retail uses xmm5; the bounds
// copy also differs in one instruction pair, retail loading the sprite pointer into eax and taking
// its bounds with lea where ours loads it into esi and adds the offset, so the sprite copy's
// source pointer is a different kind of value here. The permuter was stopped by its time limit
// without a result.
// MiniMax S (11-06): no new form, no lower score (125): nothing new for the eight-byte-higher homes, the 1.0 constant's register or the SSE schedule.
// MiniMax B (11-06): no new form, no lower score (125); the source permuter (240 s) found 123, but it adds a bool set by one test and tested by the next and swaps two arguments of function_22a664, so the original body is restored.
// MiniMax b (11-04): no new form, no lower score; the result/kind/bitmap homes stay eight bytes above retail's, the 1.0 constant stays in xmm4 where retail uses xmm5, and the geometric SSE schedule stays ours.
// MiniMax D (run 46): no new form, no lower score.
// Earlier (125, was 125): reassociating the corner sums and splitting them into two steps both
// canonicalise back to retail's association, so what is left is the SSE schedule itself, the
// eight-byte-higher stack homes and the sprite pointer staging; no source form found.
// Earlier (125, was 125): result/kind/bitmap homes sit 8 bytes above retail's (retail keeps a spill at -8
// and an unused slot at -0xc above them), the 1.0 constant is in xmm4 where retail uses xmm5, and the
// geometric SSE schedule differs. Tried: table read at each use 125 plain (743/743), real half width
// 135f, direct height 135f, sprite pointer 133f, global optimization off 716f. Truncation helper at
// height 194, width 167, both 198; side before upper 139; both sides before upper 138; direct alpha
// stores 125; const metadata 125; native sprite rectangle 125. Round 280: plain quad passes 198; faded
// alpha first 125; lookup scope ended 125; shared bounds value 125; x then y coordinates 130. Upper
// components 125; side components 125; reverse components 133; all components 133; earlier upper
// displacement 123 plain (two points, dropped), with components 123; direct reverse uses 167. shader
// snapshot 174; sequence count snapshot 160; sequence field at use 125; unscaled height/width/both 125;
// shared forward values 161; external bitmap reference 125. upper/side/reverse/all value initialization
// 125; origin/sequence references 125; speed policy 279; frame omission 125. Native input
// direction/center/both 125/125/125; direct quad array 125; span locals 125; early basis / scale /
// basis with spans 125/125/125 (fast). Basis i/j/both product input orders 125; upper or side inputs
// 125; basis with upper / side / both input orders 125. Point origin library copies 252; native
// bitmap/placement/sequence values 215/176/205; bitmap plus sequence 230; placement plus copies 176;
// opacity snapshot 139; placement plus bitmap 183. Origin / upper-copy / upper / positive-side passes
// 188/220/240/204; origin-upper 195; origin-side 206; upper-side 214; lower-copy pass 193. Scalar
// origin x/y/both 194/194/194; scaled height/width/both accumulation 125/125/125; side-product updates
// 125; y capture with side updates 194. upper / negative-side / positive-side addition inputs
// 125/125/125; upper-negative / upper-positive / both sides / all additions 125/125/125/125; all
// additions with constant-first size 125. selected bitmap word 153; bitmap after bounds 125; word
// bitmap/long sequence 169; late word bitmap 153; shared opacity tail 142; tail with word/late bitmap
// 161/142; branch-set tail 142. external group/live count/live shader 125/125/125; live scale/group
// with scale 141/141; count with shader/size accumulator/across component lifetimes 125/125/138. Round
// 132: across as a point struct 144; 0 - forward_j 138; size inline 143; first_bitmap declared before
// bounds 125; result assigned after its declaration 125.
// Entry declarations with in-place assignments: across carriers 125; metadata carriers 125;
// both pairs 125; bounds workspace 125; three displacement workspaces 125; all geometry
// workspaces 125; reversed geometry declarations 125; coupled scalar role names 125.
// Round 193: complete per-use kind/bitmap/group observations 207/182/205;
// kind+bitmap/kind+group/bitmap+group/all 225/223/201/225;
// all with per-use sequence field 326. All original observations restored.
// Round 303: early outer/texture/selected-bitmap admissions 128/127/149;
// outer+texture/outer+bitmap/texture+bitmap/all 130/149/149/183;
// all with returned height declared after admission 183. Original scopes and body restored.
// Round 41 (fast): retail computes size * (0 - forward_j) and size * forward_i before the height
// block, spills the second at -8 and reuses forward_i for the upper vector; ours folds the
// single-use across terms into the side products (computed late, forward_i read twice). Side
// vector scaled in place by the half width 144, with the half width first 144, negated forward
// copied then scaled in place 139 (gives retail's 0 - forward_j); named perpendicular components
// both/one 138/138. Original body restored.
// Round 46: retail computes the across pair right after size as size * (0 - forward_j) and spills
// its j part at -8, the same home later used for the scaled side j (ours sinks both products to the
// side and negates after multiplying). Side vector built then scaled in place 144; perpendicular
// then in-place size scale 139; scale field at each use 141; negated operand first 125; marker
// global stores before the geometry 149. Original body restored.
// Round 313: Shared real half-width, with direct/named full pixel width: current basis 125/125, early
// upper 123/123, deferred basis 129/129, both lifetimes 128/128. Two-count gain rejected; original
// geometry and body restored; early spill and scalar homes remain.
// Round 48: VC rewrites `size * -forward_j` as `-(forward_j * size)` and sinks it (ours); `0.0f -
// forward_j` or a negated-component local keeps retail's early `size * (0 - forward_j)`, yet the
// pair's home stays below result: across built in the side vector and scaled in place by the half
// width, with `0.0f -` 139; with unary minus 144; `0.0f -` alone (a listed form, as a base) 138;
// negated-component locals scaled by size 138; scale read before size with `0.0f -` 137.
// Round 322: Shared upper-origin point copy/value/twice-used coordinates/first vertex at assembly 168/147/190/147; at the height producer 153/146/189/147. Original corner sums, geometry and body restored; early across spill and shifted scalar homes remain.
// Round 454: Complete center point on the live-table entry graph, native copy at corner
// assembly 125, with all corner origins initialized first 129; library move 240/240.
// Basis-boundary counterparts 125/129/195/196. Original point reads, copies and geometry
// restored; the early across spill and shifted scalar homes remain.
// Round 9 (lane 17): a compile-only /O1 /FAs build reproduces this frame and code (with the two pointer
// parameters' registers swapped). An 8-byte point local always homes below the four scalars (ours: the
// back pair at -0x18, its y spilled at -0x14), while a spilled scalar homes above result; retail's -0xc/-8
// are two scalar homes above result (-8 holds size * forward_i, then the scaled side y; -0xc is never
// touched). 144 harness forms (scale read first, across as a point/scalars/scalars scaled in place, up and
// back as points or scalars, `0.0f -` or unary minus, size sum order, named forward components) never
// spill the across pair, so none reaches retail's two homes. Real (fast): back as two scalars 133 (frame
// 0x44: back y at -8 above result -0xc); early across scalars scaled in place, scalar up/back, `0.0f -`
// 155 (735 bytes); the same with separate side scalars 155; across built in the side point and scaled in
// place with scalar back 139 (the listed form; side y spilled at -0x14); that scalar form with scale read
// first 155.
// Round 50 (lane 1, fast): on the in-place side point with `0.0f -` (139), the point renamed across /
// width_offset / lateral / a_side 139 each with every home unchanged (names do not move it above result);
// j component first 138; (0 - forward_j) * size operand order 139; `side.x = (real)half_width * side.x`
// 139; that with both pairs j first 139.
// Round 35 (lane 13, fast): retail's -0xc/-8 pair reads as one 8-byte point (x kept in a register, its home
// unused; y spilled, then scaled in place to the side y); tried: across as a point scaled in place into the
// side vector, declared at function entry 139 (742 bytes) or at its computation 139; a separate across point
// declared at entry 139; an initialised across point 139; size computed before the bitmap pointer 125 (same
// code). Every point local still homes below the scalars.
// Lane 18 round 15 (fast): result renamed to sort first 125 (its home stays at -8: these are spill slots, names
// do not order them); back as scalars re-measured 133; back plus up scalars 133; back plus side scalars 133;
// up, side and back all scalars 133; back scalars with `size * (0.0f - forward_j)` 146 (739 bytes); all scalars
// with it 146 (739 bytes).
// Round 145: a compile-only frame screen shows a spilled scalar homes above result only when the back pair
// is scalar (frame 0x44, one slot short of retail's two). Real (fast): across scaled in place as side
// scalars with scalar up/back and `0.0f -` 155 (735 bytes); scalar back only 146 (739); no back, negated
// side terms at the corners 170 (718); side as a point built from across and scaled in place with scalar
// up/back 139 (742); the half width named and multiplied first 143 (739).
// Round 493: double size/across-pair/scale precision subsets 169/166/166/189/202/201/201;
// complete double graph with double returned-height carrier 211. All real carriers restored;
// early across spill, shifted scalar homes and SSE schedule remain.
// Round 233: y-first coordinate producers upper/side/reverse, each pair and all three
// 137/125/125/139/137/125/139; all three with early upper displacement 122. Original
// geometry, observations and complete body restored; early spill/scalar homes remain.
// Round 71 (lane 12): a compile-only /FAs screen names each home: a spilled 8-byte point always homes below
// bitmap_index, a spilled scalar above result (so retail's -0xc/-8 are two scalar homes, -0xc never used, as if
// two spilled scalars were later merged into one slot), and none of 48 across/side/up/back point-or-scalar shapes
// with unary minus or `0.0f -` gives two such homes (at most one: frame 0x44). Real (fast): across as a point with
// separate side scalars, `0.0f -` 143 (742 bytes, frame 0x44, side y at -8), with unary minus 148 (746); across
// and side as separate points with `0.0f -` 139 (742); that with up as scalars 139 (742); across built in side
// scalars scaled in place with scalar up and a back point, `0.0f -` 138 (739).
// Round 493: double size/across-pair/scale precision subsets 169/166/166/189/202/201/201;
// complete double graph with double returned-height carrier 211. All real carriers restored;
// early across spill, shifted scalar homes and SSE schedule remain.
// Round 233: y-first coordinate producers upper/side/reverse, each pair and all three
// 137/125/125/139/137/125/139; all three with early upper displacement 122. Original
// geometry, observations and complete body restored; early spill/scalar homes remain.
// Round 35 (lane 15, fast): ours spills back's y (pair at -0x18/-0x14), retail side's y (pair at -0xc/-8, above
// result). back renamed reverse_side / away, side renamed width_offset, up renamed upward 125 each (names do not
// order the struct homes either); corners as full sums `x + up.x + back.x` 229 (664 bytes); scale read before size
// 125; result assigned after the half width 131; the full width named, then halved 125.
// Round 19 (lane 18): retail's frame is points 0x20 + bounds 0x10 + six 4-byte spill slots
// (first_bitmap -4, across j then side j -8, never-touched -0xc, result, kind, bitmap index), no 8-byte
// slot; the across i product stays in xmm6. Compile-only frame screens: spill slots follow spill order,
// not names (eight names for the back y, and result renamed, never move); only a scalar back pair puts
// a spill above result (0x44, one slot short); up/side forms do not. Real (fast): side scalars set to the
// across products and scaled in place, `0.0f -`, back scalars, up point 155; same, no back variable, up
// scalars 153 (732 B); same as the first with unary minus 155; separate across scalars, back scalars, up
// point 155; in-place side, back point, up scalars 147 (735 B otherwise); all sink the across products.
// Round 194: a compile-only /FAs frame screen puts an 8-byte side point between the scalars once its
// address goes to an inline pointer helper (side -0x10, between result -8 and kind -0x14; retail's pair
// sits above result); with its address taken first (perpendicular then scale helpers) it stays below them.
// Real (fast), side scaled in place by the half width through a pointer helper 134 (752 bytes), with up
// and back as scalars 134; side from the negated forward scaled by size and then by the half width 145
// (755); up scaled through the helper as well 143 (745); back negated through a helper 172 (766).
// Round 150, each on the early-across form (`size * (0.0f - forward_j)`): side products across-first 138 (739
// bytes); a named real half width for both side products 134; up computed before the half width 134; up as
// `0.0f -` products 147 (735); the across pair declared right after size 138.
// Round 493: double size/across-pair/scale precision subsets 169/166/166/189/202/201/201;
// complete double graph with double returned-height carrier 211. All real carriers restored;
// early across spill, shifted scalar homes and SSE schedule remain.
// Round 233: y-first coordinate producers upper/side/reverse, each pair and all three
// 137/125/125/139/137/125/139; all three with early upper displacement 122. Original
// geometry, observations and complete body restored; early spill/scalar homes remain.
// Round 342: Across scalars scaled into the actual side displacement, upper/reverse scalar-pair and shared real half-width subsets: 125/125/133/133/123/123/132/132.
// Original complete body restored; early across spill, shifted scalar homes and SSE schedule remain.
// Round 301: paired rectangle limit chains, minima/maxima first and either chain direction,
// 131/130/127/129; with explicit zero-minus across 144/143/140/142. Original body restored.
// Round 232: Complete rectangle zero-fill then maxima through memset/zero aggregate, at
// group/selector/bitmap/default-workspace boundaries 211/191/221/191/222/192/222/192.
// Original defaults and body restored; early across spill and shifted scalar homes remain.
// Round 344: separate real geometry height with long/double return carriers at producer, width
// and draw boundaries, late real return carrier, then long carrier with early upper displacement:
// 153/153/147/161/161/150/187/152. Original body restored; early spill and scalar homes remain.
// Round 347: Existing two-component setter at upper/side/both/reverse/upper-reverse/side-
// reverse/all/all-with-direct-across producers: 125/125/125/137/137/137/137/137.
// Original complete body restored; early across spill and shifted scalar homes remain.
// Round 467: One native displacement shared across upper/reverse phases, entry storage,
// all origins first and early upper-production subsets: 144/144/143/143/145/145/144/144.
// Scalar homes remain eight bytes high at frame 0x48; original complete body restored.
// Round 355: reused output-corner receivers for each corner, upper/lower pairs and all
// corners 125/125/125/125/125/125/125; all with early upper displacement 123.
// Two-point reduction rejected; original body restored, early spill/scalar homes remain.
// Round 40 (m3 lane 2, fast; all restored): the perpendicular point scaled by size and then by the half width through an inline scale helper
// 144 (745 bytes, aligned 121); side from the size products, then through that helper 134 (752, aligned 118: the across products stay ahead of
// the height conversions as retail, the pair homes at -0x10 under result -8; retail has result -0x10 under the pair -0xc); scaled in place with
// no helper 139 (742, aligned 116); `0.0f -` early across 138 (739); corner sums written offset first 125 (same code), with those forms 139/134.
// Compile-only frame screen on the helper form: side declared at function top, side or result renamed to sort first or last, result assigned
// late: pair -0x10 and result -8 in all eight.
// Round 40, continued (fast): unnamed values: size written out at both products 143 (739), with `0.0f -` 149 (736), across written into the side products 125, scale
// written out 141 (740), height not named 125, half width at each use 139 (738), several of these 151 (729). Corner copies ahead of the offsets: first corner before up
// 138 (740), all four before up 128 (743, aligned 114), first before size 124, all four before size 131, first before side 138, the points declared earlier 125/125.
// Grid (corner copies in place/all before up/first two before up/all before side, each with unary or `0.0f -` across and unary or `0.0f -` offsets): 125/139/138/147,
// 128/128/138/138, 137/137/138/138, 129/139/138/147; best aligned 111 at the 129.
// P284: Existing shared point type for upper/side/reverse displacements, all seven
// subsets, then the complete graph with native quad point elements: eight at 125.
// Original private record types and full body restored; early across spill,
// eight-byte-high scalar homes and geometric SSE scheduling remain.
// Lane 17 r36 (fast): across as a point local right after size 144 (746 bytes); side assigned the `0.0f -` across
// products and then scaled `side.x = (real)half_width * side.x` 139 (742; retail's -8 slot is that across/side y),
// with unary minus 144, with `*=` 139, with side declared at the top of the inner block 139 (same code). Original
// body restored; side gets no frame home, so result stays at -8 (retail -0x10 under the side pair).
// Round 33 (m3 lane 18, fast; 0x24e59f matched each time): the default bounds as one initializer
// 125 (same code); the kinds table read once into a local 135 (744 bytes); the marker's kind in a
// long local 130; the alpha preset to 0 without the hidden arm 125 (same code); the half width
// computed before the height 131. All restored; early across spill and scalar homes remain.
// Round 390: Actual four-real rectangle array with memcpy/memmove, producer/entry/
// kind/group storage: 194 in all eight forms (760/743 bytes); caller also loses its match.
// Original record, copy and full body restored; early across spill and scalar homes remain.
// Round 82 (m3 lane 12, fast): forward_i named for the across j product and the upper x 140 (742 B); scale
// read before the across products 125 (same code); first_bitmap and bounds declared before the group 125;
// back as `half_width * -across` products 154 (753 B); upper vector before the half width 123 (gain
// under four, not kept). Original body restored.
// Round 129 (m3 lane 8, fast): retail reads placement->y once (EDX, copied to each corner) and x at each
// corner; origin y read once into a local, x per corner 194 (699 bytes); scalar x/y corner copies 191 (695);
// corners 0/1 as `back.x + (up.x + corner.x)` single sums 137 (749); early upper with y-first corner 0 126;
// early upper with `0.0f -` across 134 (739). Original body restored.
// Round 390: Actual four-real rectangle array with memcpy/memmove, producer/entry/
// kind/group storage: 194 in all eight forms (760/743 bytes); caller also loses its match.
// Original record, copy and full body restored; early across spill and scalar homes remain.
// Round 68 (m3 lane 1; "h" = a one-link LTCG harness with unknown_22a664, unknown_24e59f, globals.cpp and the other globals defined and
// their addresses taken, listing equal to the full build's, reads 123 for this body): retail's corner sums copy the offset and add the memory
// corner, which says the corners are defined before the offsets. Grid of across `size * -j`/`size * (0.0f - j)`, up and back unary/`0.0f -`,
// all four corner copies in place/before the height/after the result/after the half width, sums `+=`/`offset + corner`: `+=` and
// `offset + corner` same code, unary and `0.0f -` on up same code; corners after the half width 128 plain (aligned 114 against 119, the
// lowest aligned), after the result 129h, before the height 131h; `0.0f -` across 135h (739 bytes), after the result 133h, after the half width
// 135h. Across in place into side scalars 136h (738 bytes), after the result 129h; separate side scalars and a side point with `0.0f -`
// across 136h; back scalars with those 144h. forward_i named for the across product and up.x (retail's one read in XMM4) with
// `0.0f -` across: scale first or last, half width before or after up, all corner places: best 131h; corners after the result with half width after
// up 143 plain (748 bytes), the first form to put kind and bitmap at retail's -0x14/-0x18 with a 5-reference spill beside result, but
// ours orders result -8, spill -0xc, unused -0x10 where retail has spill -8, unused -0xc, result -0x10. The across pair declared at the function's
// top, ahead of result, in both orders, on all 32 of those forms: every home unchanged, best 131h.
// Round 143 (m3 lane 6, fast): scale read before size and the across products 125 (same code); across_j before
// across_i 125 (same code); across_i as `-forward_j` then `*= size` 138 (739 B: the across products are still
// substituted into their single uses, after the height conversions); result renamed to sort first/last 125/125
// (diagnostic). Retail computes both across products right after size (across_j spilled to -8), so they are not
// single-use temporaries there.
// B413: Reverse/side/upper/full geometry scopes ending at final corner consumption,
// with original/immutable complete scalar inputs: 125/125/125/125/125/125/125/125.
// Original complete body restored; early across spill and shifted scalar homes remain.
// B416: Plain two-coordinate corner traversal, long/int/short/unsigned-short indices
// and successive/original-tree equations: 214/214/214/214/209/209/209/209. NOT kept: frame grows and
// extent shrinks away from retail; original point type, equations and complete body restored.
// B419: Native two-axis fraction/pixel/scaled-pixel/raster-extent values, height-first
// fields then readonly aggregates: 125/125/125/125/125/126/126/131. NOT kept: grouped dimensional values
// do not match. Original scalar owners, integer conversions, corner equations and body restored.
// M376: Signed-int selected-bitmap/height/half-width producer domains, seven subsets,
// then all with signed-int bitmap handle: 125/125/125/125/125/125/125/125. NOT kept: no match or qualifying gain;
// original domains/body restored; early across spill and shifted scalar homes remain.
// M3 lane 13 r63 (fast, restored; retail 9 `addss reg, [corner]` and 1 corner load, ours 7-9 loads whatever the spelling): retail's `mov eax, edx` before each
// corner y is a post-allocation reuse of the first corner's y load, which appears when the first corner is copied before up while EAX still holds the width
// (order height, result, width, first corner, up, side, later corners; early-across products unnamed forward_i) 147 (757 bytes, aligned 110). On it side and back
// as scalars, `0.0f -`, side scaled in place 146 (757): first form with retail's frame 0x48, result -0x10, kind -0x14, bitmap -0x18 (masked aligned 94 -> 85), but the
// across products sink into the side products, so -8/-0xc hold back and the half width. With forward_i named 145 (751, frame 0x4c, result -0xc); side as a point
// 160 (761, frame 0x50: early across as retail, pair below bitmap). Same homes with up scalar, points/side/back declared first or reversed, sums written offset first
// (same code). Corner orders on the `0.0f -` across form, plain/(real)height in up/forward_i unnamed: height width result first-corner 148/142/153; result before width
// 142/142/147; first corner after up 148/133/153; first two corners before up 154/148/164; first corner before result 153/142/161; first corner before up, side
// before the sums 152/146/146; first corner after side 149/148/144; second corner's sums after side 149/143/154; all four before up 151/145/161. Inline scale and add
// helpers (diagnostic) 136-176 (best add helper with named forward_i 136, 749 bytes, frame 0x4c; 142, 738 bytes, without it); corner writes through a walking pointer,
// named pointers or references 139-146. Result only assigned, (real)height for the up products, 142-156. Original body restored.
// On that form the across pair given a second use (back written from the across products, so CSE merges it): side and back scalars 155 (758, frame 0x50), with forward_i named 159, a named real half width 162; no side or back locals 156 (728, frame 0x48, result -8);
// back before side 150; `0.0f -` back 155. Original body restored.
// B435: Existing vector2f component-array upper/side/reverse observations, seven
// subsets, then all with the perpendicular pair: 125/125/125/125/125/125/125/144.
// NOT kept: no exact vector-storage or early-spill recovery; original types/body restored.
// Early across spill, eight-byte-high return/metadata homes and SSE scheduling remain.
// B439: Output-origin transfers from the first real vertex, seven nonempty receiver
// subsets then a successive output-copy chain: 129/129/129/129/129/129/129/129.
// Original complete body restored; early across spill and scalar homes remain.
// B441: Existing early perpendicular setter, separate/reused side ownership,
// direct/pre-scaled complete inputs and unary/zero-minus negative direction:
// 144/139/139/139/144/139/139/139. NOT kept: no equality; original scalar pair, full body and
// declaration set restored. Early spill and eight-byte-shifted scalar homes remain.
// B443: Exhaustive returned-height producers at three admission gates, all eight
// rejection-first/success-first arm masks: 186/186/186/186/186/186/186/186. NOT kept: all grow
// to 748 bytes at frame 0x48; original entry zero/full body restored.
// Early across spill, eight-byte-high scalar homes and SSE scheduling remain.
// B445: Complete opacity producer at global-copy/corner/reverse/side/upper/width/height/basis boundaries:
// 139/173/172/185/166/171/171/172. NOT kept: moved one-use producers do not match; original whole body restored.
// Early across spill and eight-byte-high scalar homes remain.
// Round 130 (m3 lane 7, fast): retail computes the across terms ahead of the height conversion and reuses across j's home for side y:
// a side vector scaled in place, with slots -0xc/-8 above the result. Direct fields scaled in place 144 (746 B), through `real half` 154
// (756 B); named scalars in place 125/125, with `real half` 123, through a copy 123 (2 points, slots unmoved). Pointer helpers: set and
// scale 134 (752 B; kind and bitmap homes become retail's, side at -0x10 below the result), scale only 154/134, unit perpendicular 144.
// Result references lowered: temporary for up 141, named extent 125, with the side 142/143, on the helpers 134/134, assigned last 159;
// up through a helper 134; `0.0f -` forms for up with the scalars 139 (738 B). Retail keeps the y coordinate in EDX and re-reads x: named y 194/186/207, both at each use 191 (684-705 B).
// Round 217 (m3 lane 3, fast, base 125 at 743 B): across products as `size * (0.0f - forward_j)` scaled in place by a `real half` with back as `0.0f - across` 134 (739 B); side and back computed after the first corner's base copy 138 (740 B), and with points declared there too 138;
// back from the across products (`half_width * (0.0f - across)`) 164 (764 B); half_width kept as a real from the division 125 (same positions, other masked code). Slot order unchanged in all: retail's across homes sit above the result.
// M3 lane 11 r72 (fast, control 125, masked 92): side scalars set to `size * (0.0f - forward_j)` / `size * forward_i` and scaled in place by
// the half width, side and back kept as points 138 (739; homes unchanged); the bitmap entry indexed at both uses 144 (746, masked 78); `up.x`
// written `-(placement->forward_i * result)` 125 (same code); `across_i` written `-placement->forward_j * size` 125 (same code, still sunk); bitmap
// at each use with `size * (0.0f - forward_j)` 138 (742, masked 79).
// M397: Immutable actual upper/side/reverse records, masks 1/2/4/3/5/6/7,
// then all with immutable scalar producers: 125/125/125/125/125/125/125/125. NOT kept: no exact or
// eligible gain; original records, observations and complete body restored. Early spill/homes remain.
// DH381: Native scalar-SSE dimension conversion/full-expression producers, height/width
// modes 10/01/11/20/02/22/12/21: 241/241/241/230/229/251/233/242. NOT kept: all force frame alignment absent in retail and expand the body; original restored.
// N396: Signed eight-byte selected ordinal/pixel-height/half-width storage, seven subsets
// then full bitmap-handle graph: 220/125/220/148/235/148/235/238. NOT kept: no native narrow-domain
// equality or gain; original body restored, early across spill and eight-byte-high scalar homes remain.
// M3 lane 16 r97 (fast, 0x24e59f matched each time; body restored): plain two-real arrays in place of the point
// locals, each with `size * (0.0f - forward_j)`: side set to the across products and scaled in place 139 (742 bytes);
// across an array with side a point 139 (742); side and back both arrays 139 (742); the side array with forward_i
// named for the across product and the upper x 141 (741); across and side both arrays 139 (742). The sprite's bounds
// declared as a four-member record and copied from its address 125 (same code: the `mov eax / lea esi` pair of
// retail's bounds copy stays `mov esi / add esi`). An array homes like a point, below the scalars.
// M3 lane 11 r81 (fast): frame map: retail's 8-byte pair (-8 used for across j then side y, -0xc untouched) sits above result,
// ours (-0x14 back y, -0x18 untouched) below kind/bitmap. Side, up or back declared at function top (before or after result) 125 each
// (same code); first corner's base copy after the half width 138 (740 bytes, as round 217); all four corner base copies there 128 (aligned 121 -> 116,
// the across terms still sink: points has not escaped); first corner's base copy right after the across terms 124.
// Round 147 (m3 lane 7, fast with 0x24e59f and 0x22a664, both matched each time; "masked" = aligned count with registers
// and frame offsets masked, 93 for this body): all four corner base copies right after the across terms 131 (masked 95);
// the first two there 125 (93); the first one there re-measured 124 (96); on that, up before the half width 141 (738 B,
// masked 90); the across products as a side point scaled in place by the half width 145 (746 B, masked 86); both 157
// (756 B, masked 92); on the first-copy form, the other three base copies right after the half width 127 (masked 114)
// and the half width computed before the height 131 (masked 94). The in-place side gives retail's shared
// across-j/side-y home but the across products still sink.
// Round 65 (m3 lane 2, fast; 0x24e59f matched each time; register-masked aligned in brackets, control [94]): re-measured lane 17
// r36's in-place side point 144 (746 bytes) [107], with `*=` 144, with `0.0f -` 139 (742) [105], round 33's bounds initializer
// 125, the constant-first size 125. New: size and both across products before the bitmap pointer 125 (same code); the
// shader-index test first 129 [102]; the bounds by chained assignments 131 [107]; height and half_width `long const` 125 (same
// code); `result = height` 125 (same code).
// Lane 5 r166 (fast, 0x24e59f matched each time, control 125): the default bounds as two chained assignments 131; the
// sequence index read from the kind at each use 125 (same code); the bitmap index read from the kind at each use 182 (739 bytes);
// `if (first_bitmap == NONE) return result;` with the drawing block un-nested 149 (first difference +0xe); the two outer
// guards as early returns 130. Body restored.
// m3 lane 14 r77 (fast, 0x24e59f matched each time; masked = difflib count with registers and offsets masked, control 60):
// re-measured listed forms: an initialised across point, `{ size * (0.0f - forward_j), size * forward_i }`, with side
// from it 139 (742 B, masked 64; lane 13 r35's), side initialised with the across products and scaled in place 139 (same
// code; lane 17 r36's). On that initialised across point: forward_i named for the across product and up.x 141 (741 B);
// unary minus in the initialiser 144 (746 B); the scale read right after size 140 (masked 63); up initialised as
// `{ -(result * forward_i), -(forward_j * result) }` 139, back as `{ -side.x, -side.y }` 139, both 139 (all the same code).
// There the across products stay ahead of the height conversions but in XMM registers through that block (retail
// spills across j to -8), so result keeps -8 and side y spills at -0x14 below the scalars. Retail's -8 slot has five
// references (across j stored and reloaded, side y stored, reloaded for back and for the corners), which puts it above
// result by weight.
// Round 91 (m3 lane 1, fast with 0x24e59f and 0x22a664, both matched each time; control 125): the forward pair copied
// into a planar point local (the vector's first two members) for the across products and up 147 (752 bytes), for the
// across products only 151 (755); the negated forward j named (`real perpendicular_i = -forward_j;`) after size 138 (739),
// before size 138; an unscaled perpendicular point `{ -forward_j, forward_i }` scaled by size in place 139 (742).
// Diagnostic: `back` renamed to sort last 125 (same code). In every form the compiler folds the negation out of the
// product (`0 - fj * size`) and sinks it into the side products; retail computes `size * (0 - fj)` right after size
// and spills across j at -8. Body restored.
// M3 lane 3 r231 (fast with 0x24e59f and 0x22a664, both matched each time; control 125): the scale read before size 125 (same
// code); the across j product before across i 125 (same code); the half width halved as a second statement (`half_width /=
// 2;`) 125 (same code); the four marker stores to the view globals before the corner points 131 (retail interleaves them with
// the last corner sums); `up.y` as `-(result * forward_j)` 125 (same code). Close to round 147's half width before the height:
// the result conversion after the half width 131.
// M3 lane 12 r112 (fast with 0x24e59f/0x22a664, both matched; 125, aligned 87, masked 61). Kept (same code, 125, plain
// confirmed): the shared bitmap types from bitmap_sequences.h (tag, sequence, sprite, dimensions) and box2f for the bounds,
// in place of this file's private views and the cast of the sprite's bounds through a private four-real record. Checked:
// our unary minus already compiles to retail's `0 - x` (xorps, subss) for the up and back offsets.
// No other untried natural form: the note covers the across/side/up/back products as points, scalars, arrays and the
// shared point types, in place and through helpers, every corner copy placement, the bounds and opacity spellings, the
// domains of the conversions and the declaration orders; what is left is the early across spill to -8 and its pair's home
// above the result, the 1.0 register and the sprite pointer's `mov eax` / `lea esi` staging.
// M3 lane 12 r114 (fast with 0x24e59f/0x22a664, control 125 [masked aligned 85, register-masked 60]): the sprite's bounds as
// `sequence->sprites[0].bounds` 125 (same code); through a named `box2f const *` to the sprite's bounds 155 (745 B: the staging
// becomes `mov eax, [eax+0x38]; add eax, 8; mov esi, eax`, still not retail's `lea esi, [eax+8]`); `sequence->sprite_count > 0`
// 126 (`jle` for `je`); the named bounds pointer with `size * (0.0f - forward_j)` 155 (741 B); the bounds by memcpy 194 (760 B,
// 0x24e59f then 294, so it is out).
// Also: the alpha's hidden arm first (`else if (placement->hidden) alpha = 0.0f; else ...`) 125 (same code); back as a copy of side
// negated in place 175 (767 B); each corner's x sums before its y sums 137 (749 B).
// M3 lane 5 r177 (fast, 0x24e59f and 0x22a664 matched each time): the up products as `-result * forward_i` and
// `-result * forward_j` 139 (738 B); across i as `-(size * forward_j)` 125 (same code); the bitmap index read inside
// the bitmap/shader test (the test reading the field) 125 (same code); corner 3 before corner 2 125 (masked 60 for 61:
// stores only); the kind pointer `const` 125 (same code).
// M3 lane 9 r118: no trial run. First difference +0x17 is still the result, kind and bitmap homes eight bytes above retail's
// (retail's early across-j spill at -8 sits above them). Lane 12 r112 above records that no untried natural form is left,
// and every lead here (across/side/up/back as points, scalars, arrays, helpers, in-place scaling, corner orders, bounds and
// alpha spellings, conversion domains) is listed; I found no code-changing form outside the note.
// M3 lane 2 r82 (fast with 0x24e59f/0x22a664, both matched; control 125): retail's [ebp-0xc..-8] is the side point computed
// in place (y holds across j, then side y, reloaded for back and the corners; x stays in XMM) and one forward_i load serves
// side y and up x. The four corner base copies right after the result 129 (the across products still come after the
// height, so a store to the corner array does not hold them). Re-measured the in-place side with `size * (0.0f -
// forward_j)` 139 (742 B): there the across products are computed before the height as retail, but ours multiplies into
// the loaded operand where retail multiplies into a copy of size, keeps 1.0 in XMM1 and reloads forward_i. On that form:
// both products written operand-swapped, only x, only y 139/139/139 (same code); forward_i read once into a named local
// for side y and up x 141 (741 B). Diagnostic: one to seven unused `long` locals 139 each (same code, no phase effect).
// M3 lane 11 r99 (fast): the scale read from the placement at both uses (no `scale` local) 141 (740 B); the shader index
// named once (`long shader_index`, test and call) 174 (742 B); the marker's kind named once for the bounds tests and the index
// 130; the sequence index read from the kind at its four uses 125 (same code); the sequence's fields read through
// `group->sequences[sequence_index]` at each use (no `sequence` pointer) 163 (747 B). Body unchanged.
// M3 lane 5 r184 (fast with 0x24e59f/0x22a664, both matched each time; control 125, masked aligned 94): `size += 1.0f;` as
// a second statement 125; the integer dimensions first in both extent products (`(real)bitmap->height * (bounds.y1 -
// bounds.y0) * scale`) 125; size, the across pair and scale as `real const` 125; the forward pair read through one point
// view of the placement for the across products and up 125; the kind, group, sequence and bitmap pointers `const` 125.
// None moves the early across spill or the homes above the result. Body unchanged.
// M3 lane 12 r124 (fast with 0x24e59f/0x22a664, both matched each time; base 125). In-place side = the side point filled right
// after size with the across products (`side.x = size * -forward_j; side.y = size * forward_i;`, no across locals) and later
// scaled by the half width: re-measured 144 (746 B), with `(0.0f - forward_j)` 139 (742 B). New: the size step written y first
// 125 (same code as this body); scaled by `*= (real)half_width` 144; the half-width scaling written y first 123 (743 B: the
// across i product moves up but is still `0 - forward_j * size`; a 2-point statement order, not kept); on that 123 form, the
// size step y first too 144, `(0.0f - forward_j)` 141 (740 B), both 139 (742 B), the scale read before size 123, the half
// width ahead of the height 131. Retail computes `size * (0 - forward_j)` into a copy of size and `size * forward_i` into
// size itself, spilling it to the side point's own home at -8; every in-place form here folds the negation out instead.
// M3 lane 12 r126 (fast with 0x24e59f/0x22a664, matched): up, side and back as aggregate initializers 125 (same
// code). No code-changing form found outside the note. Body unchanged.
// M3 lane 13 r96 (fast with 0x24e59f/0x22a664, both MATCH; control 125): side filled from the across scalars and scaled in place
// (`side.x = across_i; ... side.x *= (real)half_width;`) 139 (746 B); the half width converted once into a named real with
// the side products y first 125 (743 B, other code); in-place side with `size * (0.0f - forward_j)`, the named real half width
// and y-first scaling 141 (740 B); an across point copied into side by aggregate assignment and scaled in place 178 (770 B,
// frame changes); the in-place side with the half-width scaling y first (lane 12 r124's 123 form) re-measured 123, with
// `-forward_j * size` the same code, with the unscaled perpendicular scaled by size in place 141 (752 B). None spills the
// across j product to -8 ahead of the heights, so result keeps -8 (retail -0x10).
// M3 lane 13 r98 (fast with 0x24e59f/0x22a664, both MATCH; control 125): the bitmap's height and width read through
// `group->bitmaps[first_bitmap]` at both uses 144 (746 B); across j and side y as one scalar scaled in place 125; the half
// width converted once into a named real for both side products 125; the returned height assigned straight from the
// conversion (no long local) 125; the default bounds as two chained assignments 131.
// P540: Complete scalar-SSE perpendicular/upper/side products and size addition, 258/264/262/273/282/282/297/321.
// NOT kept: extra stack alignment and larger frame/extent; original complete source restored.
// b8M (11-17) walk against retail, fast build on r836 (125, same as the control; 0x24e59f and 0x22a664 MATCH):
// no logic, structure or behaviour difference found. Walked 0x24e9c7..0x24ecad block by block: every jcc is an
// integer compare (kind 0x24e9ea/0x24e9f6, the -1 tests 0x24ea14/0x24ea1e, sequence_index 0x24ea61/0x24ea6d/0x24ea9d,
// sprite_count 0x24ea7f, fallback 0x24eaa3/0x24eaaf, first_bitmap 0x24eabe), so no NaN direction can differ; field
// offsets, the 1.0 at 0x45dbc0, the xorps zero, the pushes at 0x24ec91-0x24ec9d and the alpha arms (0x24ec3c-0x24ec81:
// full = table * alpha, hidden = 0, else (1 - fade) * table * alpha) agree. The corner sums compile to retail's
// tree: n0 = back + (up + origin), n1 = side + (up + origin), n2 = side + origin, n3 = back + origin.
// Frame: at 0x24eb01 retail stores the across-j product to [ebp-8] although xmm5 (the 1.0) is already dead, so that
// spill is not register pressure; the pair [ebp-0xc/-8] has x untouched and y with five references (0x24eb01,
// 0x24eb75, 0x24eb95, 0x24eba9, 0x24ebcf), like ours' back pair but allocated above result. New (fast): `size *=
// forward_i` as across j with `0.0f -` across i 138 (739 B); the same with unary minus 125 (same code).
// M3 lane 12 r135 (fast with 0x24e59f/0x22a664, both matched each time; control 125): our frame has six 4-byte cells (a
// scalar spill at -0x14) where retail has four and an 8-byte aggregate at -0xc whose y half holds across j and then side y;
// ours forward-substitutes the across products into side. Forms: side filled y first 125 (other code); back filled y first
// 125 (same code); up filled y first 137 (741 B); the alpha computed ahead of the corner points 173 (762 B); the four marker
// stores after the alpha 139 (748 B).
// M3 lane 13 r105 (fast with 0x24e59f/0x22a664, both matched each time; control 125): retail's frame has an 8-byte pair above
// the result (-0xc never touched, -8 with five references: across j, then side y), ours the back pair below the bitmap index
// (-0x18 untouched, -0x14 back y). Forms: the across scalars scaled in place by the half width (`across_i = (real)half_width *
// across_i;`, no side point, corners and back read the across scalars) with `(0.0f - forward_j)` 138 (739 B), with back as
// `0.0f -` 138; the in-place side point declared at the function's top ahead of the result, `(0.0f - forward_j)` 139 (742 B:
// its home stays below the scalars); across j bound as `real &across_j = size; across_j *= forward_i;` with `(0.0f -
// forward_j)` 139 (742 B); both across terms as a copy of size scaled in place with across j a reference to size 144 (746 B).
// The across-Y spill still leaves result, kind and bitmap eight bytes above retail.
// Rectangle span through the existing point difference before bitmap/after bitmap/after size/after across:
// 143/143/125/125. Aggregate span with the same four boundaries gives the same scores.
// NOT kept: the early spans grow to 746 bytes, and the later spans tie at retail length.
// B458: Both scaled pixel extents before conversion, height-first/width-first 125/125; both truncations
// before returned height, or a direct height conversion with separate integer width 125/125; paired signed
// dimension reads/conversions 125/125; paired unscaled pixel products with direct/in-place scaling 125/125.
// Across spill and the result, kind and bitmap homes remain.
// B460: Upper vertices before side scaling, both/first/both with lower origins 165/149/170.
// In-place basis with both/all/first vertices and shared forward component 145/156/154/159.
// Upper-before-width and independent-basis/converted-width variants 176/157/147/163/159.
// The first upper vertex before side scaling recovers the return and metadata slots at frame
// 0x48, but the shallow spill holds the converted half width and the body grows. Early across j
// spill remains. Original body restored.
// The across/side spill above the result still differs. Backward addition of the negated side, with original
// across scalars, a separate pair, a sized side scaled in place, or an in-place two-stage side: 167, 161, 161,
// 163. Backward subtraction on the same four producers: 167, 161, 161, 163. All eight shrink the frame to 0x40.
// Seed the upper displacement with the unscaled forward pair before size,
// after across, after height, or after width. Signed products and separate
// scale/negate stages respectively 129/129, 129/129, 127/127, 125/125.
// All retain 743 bytes but the early across spill and height home stay wrong.
// M3 lane 16 r134 (fast with 0x24e59f/0x22a664, both matched throughout; control 125): the side point set to the across
// products (`size * -forward_j`, `size * forward_i`) and scaled in place by the half width, with the first corner's base copy
// right after that set, 145 (746 B: the across products are then computed early, but the corner copy hoists to the top);
// the same with `size * (0.0f - forward_j)` 141 (742 B); with the copy after the result 139 (742 B); after the half width 143
// (739 B); the copy after the result and up computed after the side scaling 140 (742 B). Re-measured: the first corner's base
// copy right after the across scalars 124 (listed; the across products still sink into the side products).
// The across-Y spill and returned-height home still differ. Height committed between
// upper products, after upper, after side or after back 125 each; after corners 139;
// after draw 187; in-place side with interleaved height 143; first raised origin before
// back 153; shared forward components 142. NOT kept: early commitments tie and the
// later or combined forms miss the original frame, extent or score.
// M3 lane 7 r179 (fast with 0x24e59f/0x22a664, both MATCH each time; control 125, aligned 115, addresses masked 87). Reading:
// retail's 1.0 sits in XMM5 and its across i product is `size-copy * (0 - forward_j)` because the perpendicular pair is set
// before the size is read, and its integer height lives in ESI because the half width is divided before the height is
// converted. The side point set to the perpendicular (`side.x = -forward_j; side.y = forward_i;`) after the scale read and
// ahead of the size, then scaled in place by the size and later by the half width, plain statements: 125 at 745 bytes
// (aligned 102, masked 73): the listing then agrees with retail from the block's top through `mulss xmm1, xmm4` (the across j
// product) except for two swapped loads; retail stores that product to its home there and converts in XMM1 with forward_i
// kept in XMM4, ours keeps it in XMM1 and converts in XMM4. On that form: the half-width scaling through a one-caller
// pointer helper 145 (755 bytes, aligned 100; the side home moves between result and kind in a compile-only frame listing,
// retail has it above result); the result conversion after the half width 141 (aligned 109), with the first corner's base
// copy between them 141 (aligned 106; height in ESI and the corner's x load in EDX after `sub eax, edx` as retail); a
// separate perpendicular point with side from it and up.x from its y 138 (741 bytes, aligned 113); a named copy of the
// perpendicular's y for up.x 138 (744 bytes, aligned 107). A compile-only frame listing orders the 4-byte and helper-taken
// homes by their reference counts (later-declared first on a tie), so retail's side pair sits above result once its y half
// has five references (both products stored); every form above stores only the second product. A form that does store both
// (compile-only listing: the size product stored at its definition, `mulss xmm3, [side y]`, the half-width product stored,
// back y as `0 - [side y]`, as retail): the first corner's base copy and its two up sums written ahead of the side's
// half-width scaling, the back sums after it. In the real build, with the second corner's base copy and up sums also ahead
// 148 (758 bytes, frame larger: back gains a home too, aligned 117); with them after the scaling 173 (770 bytes); either
// with the result conversion after the half width 178; with the helper scaling 188 (778 bytes). Body unchanged.
// M3 lane 4 r218 (fast with 0x24e59f/0x22a664, both matched each time; control 125): by-value inline helpers (new):
// the across pair returned by value with side from it 181 (770 B, frame 0x50), side initialised from it and scaled in
// place 181, side from a by-value scale helper 213 (796 B, frame 0x58), up returned by value 169 (762 B); the in-place
// side filled inside a block scoping size 144 (746 B). Return copies grow the frame. Body unchanged.
// M3 lane 2 r102 (fast; control 125). Reading: retail's -0xc/-8 pair is the side point (x kept in XMM6, y spilled: first
// the across-j product, then the scaled side.y in the same slot), so the side is filled with the across products and
// scaled in place; the plain form of that (no other move) 144 (746 B: across products early as retail, result still at
// -8); with the half width converted before the result 148; with the side declared ahead of the size 144; with
// `size * (0.0f - forward_j)` 139 (742 B); zero to seven dead initialised locals on the control 125 each (diagnostic).
// Body unchanged.
// M3 lane 5 r201 (fast, 0x22a664 matched; control 125): the across products written through references bound to the side
// values and then scaled in place by the half width (keeps them early, as retail: size * (0 - forward_j) and size * forward_i
// right after size), side as two scalars 148 (746 B) / with `0.0f -` 143 (742 B), side as a point 144 / with `0.0f -` 139
// (742 B); on the scalar `0.0f -` form back as scalars, and up too, 143/143 (same code); the first corner's base copy right
// after the half width 146 (739 B) / unary 132; result assigned after the half width, scalar/point 150/146 (`0.0f -`),
// 152/148 (unary). The early products then spill elsewhere and the result home moves to -0xc, not retail's -0x10.
// M3 lane 7 r183 (fast with 0x24e59f/0x22a664, both MATCH each time; control 125). Reading: retail's [ebp-8] is the side
// point's y home (written with the across j product, then with the half-width product, read back three times) and its
// x home [ebp-0xc] is never used, so retail's side point owns the two slots above result. Tried, the corner copies left in
// place: the side point set straight to the across products with no across locals and scaled later by the half width 144
// (746 B), with compound scaling 144 (same code), with `size * (0.0f - forward_j)` 139 (742 B), with the side point
// declared before the size 144 (same code); on main the side point declared at the drawing block's top 125 (same code).
// Quad aggregate from one shared origin before size, after across, after height or after half width:
// 131/131/129/128. Paired chained origin assignments at the same boundaries: 131/131/129/128.
// NOT kept: The across-y spill and the returned-height home remain different at retail length.
// M3 lane 2 r109 (fast, 0x22a664 matched; control 125): forward_i and forward_j read once into named locals for the across
// products and up 161 (767 B); the same with `0.0f - forward_j` 140 (746 B: still `0 - forward_j` after the height chain,
// not before it); the across products written forward first (`-forward_j * size`) 125 (same code); the bounds height and
// width named before the height 125 (same code); the width named before halving 125 (same code). The scheduler still
// computes the across products after the height and width conversions, so across j is never spilled to retail's -8.
// M3 lane 1 r126 (fast with 0x24e59f/0x22a664, both MATCH; control 125, aligned 87): the size read ahead of the bitmap
// pointer 125; the scale read there too, ahead of the size 125; the side point declared ahead of up 125; back, side, up
// declared in that order ahead of the up products 125; the corner record declared ahead of up 125 (all the same code).
// M3 lane 11 r122 (fast with 0x22a664; control 125, register-masked aligned 94; a compile-only /O1 screen reproduces
// this body): re-measured lane 7 r183's side point set to the across products and scaled later 144 (746 B), with `size *
// (0.0f - forward_j)` 139 (742 B, masked 105), with compound scaling 139; new: the back point written as the negated
// half-width products of the across locals (a second use of each) 154 (753 B, masked 109), with `size * (0.0f -
// forward_j)` 137 (749 B, masked 119). Compile-only, forward i and j read into locals for the across and up products
// leaves the products late (same order as main). Each early-product form leaves the result home at [ebp-8].
// M3 lane 14 r121 (control 125; forms screened in a compile-only build with a true-LCS count, registers masked /
// stack slots masked of 197 lines, main 53 / 95, then five measured with `--fast`, 0x24e59f and 0x22a664 MATCH each
// time). Reading: retail loads forward_i once (XMM4) for both the across j product and `result * forward_i`, so the
// across j product has no register and goes to the side point's y home at once, while the across i product stays in
// XMM6; both products copy the size and multiply by the other operand. forward_i read into a local for the across j
// and up x products on main's form 124 (L 50 / 95; one point, not kept); forward_i and forward_j locals with the side
// point set to the across products and scaled in place 126 (51 / 97), only forward_i there 142 (739 B), only
// forward_j 54 / 98; the size written `placement->size + 1.0f` in each across product with across locals 143 (739 B,
// 53 / 95), with the in-place side point 150 (735 B, 54 / 96), with unary minus 56 / 93; the in-place side point
// with `0.0f - forward_j` re-screened 54 / 99, with compound `*=` 54 / 99, with the across operands written the other
// way round 54 / 99 (same code); both forward locals on main's form 57 / 100. Body unchanged.
// AC597: Both lateral components start from size in scalar, per-component scalar, aggregate point or
// field-written point forms, with dimension scale before or after: 125/125/125/125/144/144/143/143.
// M3 lane 16 r152 (fast with 0x24e59f/0x22a664, both MATCH each time; control 125; body unchanged). All on the side point
// set to the across products early (`size * (0.0f - forward_j)`, `size * forward_i`) and scaled in place by the half width:
// with the half width ahead of the result conversion 146 (742 B: the width chain then runs first, its `cdq` ahead of the
// height's load, and the bitmap pointer moves to ESI, where retail keeps the truncated height in ESI across the `cdq`
// and the bitmap pointer in EAX); the width truncated into its own long ahead of `width / 2` 146 (same code); the first
// corner's base copy between the half width and the result 146 (same code); both 146 (same code); that copy there with
// `(real)height` written in both up products and the result assigned after them 144 (738 B). Reading of retail
// (0x24eab8 on): the first corner's base copy loads x into EDX straight after `sub eax, edx` and y into EDX after it,
// and the three later copies take y from EDX (`mov eax, edx`) while reading x again from the placement; ours copies
// through EAX, so nothing is left in a register to reuse. forward_i stays in XMM4 from the across j product to
// `result * forward_i`, which is why the conversions take XMM1 and across j goes to [ebp-8] at once.
// M3 lane 12 r156 (fast; control 125): across j read through a const reference bound to it 125 (same code); that with
// across i as `size * (0.0f - forward_j)` 138 (739 B); both across values through const references with `0.0f -` 139
// (742 B); the size through a const reference 125 (same code); the forward pair copied into a point local first and
// read from it for the across and upper products 147 (752 B, 0x24e59f still MATCH).
// M3 lane 3 r280 (fast with 0x24e59f/0x22a664, both MATCH each time; control 125; body unchanged). One grid of 24 on the
// side point set to the across products and scaled in place by the half width: the first corner's base copy (with the
// corner record declared there) right after the side products / after the scale read / after the result / after the
// half width / after up / after back, each with forward_i read at its two uses or once into a local, and across i as
// `size * -forward_j` or `size * (0.0f - forward_j)`. Scores, in that order of copy position, for (at uses, unary),
// (at uses, `0.0f -`), (local, unary), (local, `0.0f -`): 145/141/145/143, 145/141/145/143, 143/139/143/141,
// 128/143/139/144, 128/143/139/144, 144/139/143/141 (743 B only for the two 128 forms; 738-746 B otherwise). None
// stores the across j product at its definition, so the result home stays at [ebp-8]. Reading of retail's corner
// copies: the first copy goes through EDX while EAX still holds the half width before its `sar`, and EDX keeps the
// placement's y for the three later copies (`mov eax, edx`), x being read again each time.
// Shared external origin pointer or lvalue 125/125; with the first, both upper or all four
// base copies before half-width conversion 123/124/129 for either form. NOT kept: two-point best
// gain. The first copy uses EDX earlier, but the across-Y spill and return home still differ.
// M3 lane 2 r122 (fast with 0x24e59f/0x22a664, both MATCH each time; control 125; body unchanged). Reading of retail's frame:
// two 4-byte float cells sit between the first-bitmap cell and the result ([ebp-8] holds across j and later the side's y, read
// from memory at every use; [ebp-0xc] is never touched), where ours has the result at [ebp-8] and an 8-byte aggregate at the
// bottom ([ebp-0x18]). Tried: the side as two reals set to the across products and scaled in place with `=` or `*=` 133 / 133
// (first difference +0x5); every offset as reals (no aggregates) 133; the across pair as a two-float aggregate 144 (746 B);
// `back` from the across products 154 (753 B); the forward pair read once into locals 142 (740 B); every negation as
// `0.0f -` 147 (735 B).
// M3 lane 2 r124 (fast with 0x24e59f/0x22a664, both MATCH each time; control 125; body unchanged). Reading of retail:
// forward_i is loaded once (XMM4) for the across j product and `result * forward_i`, while forward_j is read from the
// placement again for the upper y product, after the first corner's x has been stored; so one corner store may sit
// between the two upper products. Tried, a position the grids above do not have: the first corner's base copy between
// the upper x and upper y products 138 (740 B); that with the side point set to the across products and scaled in place
// by the half width 128 (743 B); that with `size * (0.0f - forward_j)` 143 (739 B); the first corner's x copied ahead of
// the upper x product and its y between the two 139 (756 B); the copy between the two with the half width taken after
// the upper pair 138 (738 B). In each the across j product is still not stored at its definition, so the result keeps
// [ebp-8].
// Separate signed-width truncation and halving, width or height first, then halve
// after the upper offsets with an early origin, after both upper offsets, after
// the first origin, or after its upper sums: 138/123/124/163 for either order.
// NOT kept: 123 and 124 gain only two and one at 743 bytes. The returned height
// still uses EBP-8 and the early across-axis product has no retail spill.
// M3 lane 4 r239 (fast with 0x24e59f/0x22a664, both MATCH each time; control 125), all on lane 7 r179's form (the side point
// set to the perpendicular ahead of the size, scaled in place by the size and later by the half width; re-measured 125 at 745
// B): forward i read once into a local for the perpendicular and the up product 138 (741 B); the size read ahead of the scale
// and the perpendicular 140 (742 B); the size scaling as `*=` 125 (same code); the result conversion after the half width with
// the first corner's base copy between them re-measured 141, with the copy after the conversion 139 (742 B), with that
// corner's up sums written offset first 141 (same code). A 148-form grid of statement orders on that form (height, half width
// as one statement or as width then `width / 2`, result conversion, first corner's base copy, up, side scaling; every order
// that defines each value before its use with the height first or second): best 122 at 742 B (height, result, half width, then
// the copy and up in either order, then the side scaling; three points, a statement order), 125-148 otherwise. Reading: retail
// keeps the side point's y in its frame home from the across-j product on while its x stays in a register, and keeps forward i
// in XMM4 from that product to `result * forward_i`, so it converts in XMM1; every form here keeps side y in XMM1 and reloads
// forward i.
// M3 lane 14 r140 (h2m fast with 0x24e59f/0x22a664, both MATCH; control 125): the side point set to the across products at
// the across position (before the scale read) and scaled in place by the half width, with the points declared ahead of
// the first corner's base copy (a store into the escaping corner array between the products and their use): that copy
// right after the result 141 (746 B); after the half width 126 (743 B: the across products are then computed early as in
// retail, but negated after the product and kept in XMM2/XMM6, the result still at [ebp-8]); all four copies after the
// result 143 (746 B); the 141 form with `side.x = (real)half_width * side.x` 141; the copy after up 126 (743 B); the 126 form
// with `size * (0.0f - forward_j)` 147 (739 B). Body unchanged.
// M3 lane 6 r222 (H2M_FAST with 0x24e59f/0x22a664, both matched each time; control 125, aligned 119, register-masked
// 94; each run also checked for which float goes to a frame home: every form below still stores only the back
// vector's y at [ebp-0x14], never retail's side y at [ebp-8]; body unchanged). The side point set to `size * (0.0f -
// forward_j)`, `size * forward_i` and scaled in place by the half width, with the height, result and half-width
// statements in the orders height/result/width 139 (742 B) and height/width/result 146; each with the scale read ahead
// of the size 140 / 146; the in-place scaling as `*=` or with the half width on the right 146 (same code). That form
// with forward_i read once into a local (retail keeps it in XMM4 from the across j product to `result * forward_i`
// while forward_j is read from the placement both times): the local declared ahead of the size 148 (739 B), after the
// size or between the two side products 147 (741 B) with height/width/result and 141 with height/result/width;
// between the products with unary minus 149 (745 B). Reading: retail's listing needs forward_i held across the two
// conversions and the side y left in memory from its first product on; with the local, ours holds forward_i but still
// gives side y a register and converts in the freed one.
// M3 lane 15 r128 (H2M_FAST with 0x24e59f/0x22a664, both MATCH; control 125): the side point set to the across products
// with `size * (0.0f - forward_j)` and scaled in place, forward_i read once into a local for side y and up x, 141 (741 B:
// forward i stays in a register but side y does not spill); back as two scalars 133 (frame 0x44: back y's spill cell sorts
// above result, at [ebp-8], result at [ebp-0xc]); side as two scalars set to the across products and scaled in place 125
// (same code); side and back as scalars 133 (frame 0x44); side scalars with `(0.0f - forward_j)` 138 (739 B); side and back
// scalars with it 146 (739 B); back and up as scalars 133 (frame 0x44). Our back point spills its y and sorts below the
// 4-byte cells ([ebp-0x18]); retail's pair above result keeps x untouched and y with five references. Body unchanged.
// M3 lane 14 r140 (h2m fast with 0x24e59f/0x22a664, both MATCH; control 125): the side point set to the across products at
// the across position (before the scale read) and scaled in place by the half width, with the points declared ahead of
// the first corner's base copy (a store into the escaping corner array between the products and their use): that copy
// right after the result 141 (746 B); after the half width 126 (743 B: the across products are then computed early as in
// retail, but negated after the product and kept in XMM2/XMM6, the result still at [ebp-8]); all four copies after the
// result 143 (746 B); the 141 form with `side.x = (real)half_width * side.x` 141; the copy after up 126 (743 B); the 126 form
// with `size * (0.0f - forward_j)` 147 (739 B). Body unchanged.
// M3 lane 15 r130 (H2M_FAST with 0x24e59f/0x22a664, both MATCH each time; control 125): true `__assume(p != NULL)` on
// placement (P), marker (M), kind (K), group (G) and bitmap (B) at their definitions, one or two at a time, PMKG and
// PMKGB 125 each, every set of three (KGB, PMK, MKG, PKG) 139 (738 B: a count effect, the 1.0 constant still in
// XMM4); one bitmap assume at
// each statement of the float block: after the size 125, after across_i 139 (746 B: across_i then evaluates early, but
// as `-(size * forward_j)` where retail computes `size * (0 - forward_j)`), after across_j or any later statement 144
// (746 B); across_i as `size * (0.0f - forward_j)` alone 138 (739 B), with the assume after across_i 140 or after
// across_j 139 (742 B); the side point set to the across products in that form and scaled in place 139 (742 B), with an
// assume after it or three top assumes 139. Across j still gets no frame home. Body unchanged.
// Shared planar scaling from a separate across vector, immutable across or
// in-place side 154/154/154. Two shared in-place scales 144. First corner's
// upper displacement before the shared side scale 175. Scoped perpendicular
// and across inputs 141, side published at the size conversions 142, or signed
// raster width retained to scaling 154. NOT kept: all grow the body and leave
// the result above its retail home or enlarge the frame.
// M3 lane 3 r306 (H2M_FAST with 0x24e59f/0x22a664, both matched each time; control 125): partial aggregate initialisers,
// to keep one member of the side or across point in its frame home as retail keeps side y at [ebp-8] (result stays at
// [ebp-8] in all): the side point as `{ (real)half_width * across_i }` with y assigned after it 148 (750 B); the across
// values as a point initialised `{ size * -forward_j }` with y assigned after, the side from it, 190 (764 B); the side
// point initialised that way and scaled in place by the half width 190 (764 B). Also across i as
// `-placement->forward_j * size` 125 and across j declared ahead of across i 125 (same code each).
// Final-corner interleaving of marker copies before or between offsets, with zero
// or both scalar stores between offsets, or with the origin split into X and Y
// across those stores: 125/125/125/124/152/152/153/153. NOT kept: the across-Y spill and
// returned-height home remain different.
// In-place perpendicular scaling after one upper corner with reverse scalars, direct negation,
// reverse scalars at first use, or subtraction 172/152/163/152. After both upper corners
// 154/151/142/151. NOT kept: the return slot stays high or the frame grows.
// M3 lane 14 r155 (H2M_FAST; control 125; body unchanged). Reading: in this build's code-generation order the two across
// products already come after the height and width chain, so the single-use across locals are forwarded into the side
// computation; retail generates them where they are written (right after the size, across j stored to [ebp-8] at once).
// Diagnostics, match-only: both across products read through `real const &` locals at the side computation 144 (746 B;
// the products are then generated early, as retail); only across j bound 125; the side point set to the across products
// and scaled in place through a reference 139 (742 B); the first form with across i as `size * (0.0f - forward_j)` 139,
// plus forward_i in a local for across j and up x 141, with only across j bound 138; that 139 form with the first
// corner's base copy right after the across terms 141, with the products written forward first 139 (same code). Left
// on the early-product forms: the products formed in forward's register (retail copies the size and multiplies by the
// forward value, with forward_i loaded once for two products) and the result still at [ebp-8].
// Corner origin component copies by memcpy or memmove (X/Y/both) 253/300/337 each.
// Saved Y/whole origin with library copies 333/286. NOT kept: the copies grow the frame
// and body and change the matched caller. The early across-Y spill and return home still differ.
// The across-Y spill and the returned-height home still differ.
// Named upper/lower/all rectangle endpoints live from selection 160/178/197,
// the same endpoint subsets captured at bitmap admission 125/125/125,
// and chained default stores for upper/all endpoints 161/198.
// NOT kept: bitmap-admission reads tie, and the producer forms grow the body.
// M3 lane 11 r169 (h2m fast with 0x22a664 and 0x24e59f, both MATCH; control 125). Retail's [ebp-8] holds the early across
// product `size * forward_i` and later the scaled side's j, so one variable carries both (the side pair built from the
// across products and scaled in place), with the side's i never stored ([ebp-0xc] untouched). Frame packing on main:
// the four 4-byte homes first (first bitmap 4 refs, result 3, kind 2, bitmap index 2), then the 8-byte `back` below
// them; retail's 8-byte cell sits between the first bitmap and the result, so it joins a 4-byte cell made before the
// result's, which none of these forms makes. Forms: across as `size * (0.0f - forward_j)` 138 (739 B, listed); that with
// `back` as two scalars 146; `back` as two scalars alone 133 (frame 0x44); no `back` (the side subtracted) 167 (722 B),
// with `0.0f -` 170; the side pair built from the across products and scaled in place 139 (742 B, listed), its j built
// first 138, `forward_i * size` 139, scaled with `*=` 139, with `back` as scalars 139; the side as two scalars scaled in
// place 138, with `back` as scalars 146. Body unchanged.
// The returned-height home and the early across-Y spill still differ.
// Complete upper/lower/all corner expressions 157/164/229, aggregate 229.
// Native draw quad with staged/full/aggregate corner updates 191/229/229,
// and aggregate with native draw rectangle 243.
// NOT kept: complete expressions shorten the frame and body; the typed
// rectangle also changes the matched caller.
// M3 lane 2 r154 (fast with 0x24e59f and 0x22a664, both MATCH; control 125): the side point set to the across products
// right after the size (`side.x = size * -forward_j; side.y = size * forward_i;`) and scaled in place by the half width
// (`side.x *= ...; side.y *= ...;`) 144 (746 B: our build multiplies `forward_j * size` and negates the product where retail
// negates forward_j first); that with `size * (0.0f - forward_j)` 139 (742 B); the half width converted once into a local
// for both scalings 154 (756 B); side j scaled before side i 123 (743 B; a statement order under the bar, and side j's
// product is then formed late with no spill, where retail stores it at [ebp-8]); that with `0.0f -` 141 (740 B). Body unchanged.
// M3 lane 1 r173 (fast with 0x22a664 and 0x24e59f; control 125): across i written `-forward_j * size` 125, the across
// pair declared after the height 125, the scale read before the size 125, across j declared first 125, across j bound by a
// const reference 125 (all the same code: one-use locals are substituted into the side products). Both across products
// bound by const references keep them computed right after the size, as retail does, 144 (746 B; formed as
// `0 - forward_j * size` and `forward_i * size`); that with `size * (0.0f - forward_j)` 139 (742 B; the negation comes
// first, but the product lands in the negation's register, not in size's copy); across i alone bound, with `0.0f -`, 140.
// M3 lane 1 r175 (fast with 0x22a664 and 0x24e59f, both MATCH; control 125; body unchanged): the size summed
// `1.0f + placement->size` 125, the scale read into a `real const` 125, the across pair declared j first and written
// forward first 125, the size computed ahead of the bitmap pointer 125 (all the same code); the side point computed ahead
// of the up point 139 (738 B).
// M3 lane 8 r248 (fast screen with 0x24e59f/0x22a664, both MATCH each run; control 125; body unchanged). Frame reading: with the
// slots kept in creation order (sizes ascending), retail's 8-byte cell above the result can only come from a 4-byte object
// founding the second slot before the result's and the side pair joining it later; no form here makes such an object.
// On the in-place side form (side set to `size * (0.0f - forward_j)` and `size * forward_i`, scaled by the half width;
// re-measured 139, 742 B): the up products as `-result * forward_i` / `-result * forward_j` 139; the bounds height and width
// named ahead of the height 139; up y as `-(result * forward_j)` 139; back as `0.0f - side.x` / `0.0f - side.y` 139 (all
// the same code); the size step written y first 138 (739 B).
// M3 lane 2 r163 (H2M fast with 0x22a664, MATCH each run; control 125). Retail's cell references: [ebp-4] 4, [ebp-8] 5
// (the early across j product, then the side's j), [ebp-0xc] 0, result [ebp-0x10] 3, kind 2, bitmap index 2; the frame
// packer here founds result's slot second, so retail's second slot needs a 4-byte founder with three or more references
// ahead of result that the side pair then joins. Forms: across j built in two steps (`= size; *= forward_i`) 125 (folded,
// same code); that with side j scaled before side i 125; the height conversion written straight into the result (no
// height local) 125 (same code); the half width computed ahead of the height 131; the sequence index read from the kind
// at each use 125 (re-measured, listed above). Body unchanged.
// M3 lane 6 r259 (reduced-image screens with 0x22a664 and 0x24e59f, MATCH each run; control 125, aligned 119, registers
// and slots masked 94). The frame as this build packs it: the 4-byte cells first, by reference count (first bitmap 4,
// result 3, kind 2, bitmap index 2), then the back point's 8-byte cell (3), the bounds and the points; retail's 8-byte
// cell (the across j product, then the side's j, five references at -8) is the second slot, above the result. A
// forced-ranking search over 40 single decisions found none below 125. Forms: the scale read ahead of the size 125
// (masked 92); across j computed ahead of across i 125; the size written `1.0f + placement->size` 125; up y written
// `-(result * forward_j)` 125; the side products written across first 125 (the last four the same code); the side
// point computed ahead of the up point 139 (738 B). Body unchanged.
// M3 lane 5 r263 (reduced-image screens with 0x22a664 and 0x24e59f, both MATCH; control 125, aligned 87). Frame reading (slots keep
// creation order here): first bitmap 4 refs, result 3, kind 2, bitmap index 2, then the 8-byte back point (only its y
// stored, at -0x14) and the bounds and points; retail's 8-byte cell is the second slot (its y at -8 carries the early
// across j product, then the scaled side's j). Forms: the side pair set to the across products and scaled in place,
// re-measured 139 (742 B); that with the side as a vector2f scaled through planar_scale 134 (752 B); the across pair as
// a vector2f and the side from it through planar_scale 154 (756 B); the across pair as the perpendicular `{ -forward_j,
// forward_i }` scaled by the size through planar_scale (the negation then comes first, as retail) 139 (742 B), with the
// side products written vector first 139 (same code); one side vector set to the perpendicular and scaled twice through
// planar_scale (size, then half width) 144 (745 B). Body unchanged.
// M3 lane 4 r280 (H2M_FAST with 0x24e59f and 0x22a664, both MATCH; control 125). Frame packer reading: an object may
// join a home up to twice its size, so retail's layout fits the side pair (only its j stored) joining a 4-byte home
// founded ahead of the result, where this build gives `back` its own 8-byte home below the 4-byte cells. Forms: the
// across pair as a point local set member by member with across i as `size * (0.0f - forward_j)`, the side from it,
// 139 (742 B); across i as `(0.0f - forward_j) * size` 138 (739 B); the side products with the half width on the
// right 125; the up point as `0.0f - result * forward_i` and `0.0f - forward_j * result` 139 (738 B: an explicit
// `0.0f -` is not the unary minus here); the half width converted to real at its definition 125. Body unchanged.
// Empty-table first 166, outer nonnegative sequence test 165, direct fallback first 174.
// Exhaustive fallback index 141, fallback index set before the sequence lookup 189.
// Optional sequence pointer 166, separate bitmap and bounds selection 173, deferred sprite bounds 186.
// The early across-Y spill and the returned height's home still differ.
// Sequence/fallback arms selecting the bitmap, dimensions before or after the sprite, or
// cropped extents: 167/207/193/242 with initial full bounds, 254/230/270/302 with bounds
// chosen in the arms. The 207 form puts result at -0x10 but spills an integer dimension
// at -8. Both cropped-extent forms also cost the caller's match in preview. Common bitmap
// lookup with short/long dimensions before bounds 211/203, after bounds 186/186.
// M3 lane 7 r249 (variant screen with 0x22a664 and 0x24e59f; control 125). The scale read from the placement at each of
// its two uses (no scale local) 141; the bitmap pointer to const 125; `result = height;` without the cast 125; the bounds
// height and width named ahead of the two conversions 125; the back point as `0.0f - side` 125 (the last four the same
// code). Body unchanged.
// M3 lane 6 r267 (h2m fast with 0x22a664 and 0x24e59f, both MATCH each run; control 125; body unchanged). Retail builds the
// side pair in place: `size * (0 - forward_j)` in a register and `size * forward_i` spilled to [ebp-8], the cell the scaled
// side's j is stored back to. Forms: the side set in place from the size and scaled by `*= (real)half_width` 139 (742 B);
// scaled as `side.x = (real)half_width * side.x` 139 (same code); with the unary minus on forward_j 144 (746 B); with the
// scale read ahead of the size 140; with the size and the in-place side ahead of the bitmap pointer 139 (same code). In
// each the compiler forms the j product first and keeps both in registers, so the spill and the result's home still differ.
// M3 lane 3 r335 (H2M_FAST with 0x22a664 and 0x24e59f, both MATCH; control 125). A store into the address-taken corner
// array between the across products and the side does not keep them early: with corner 0 copied right after the result
// the compiler still sinks them and reads the forward components again after the store. Forms: corner 0's base copy
// right after the result 123 (two points, not kept); that with `size * (0.0f - forward_j)` 138 (739 B); corner 0 copied
// and summed with up ahead of the half width 158 (765 B); corner 0 early with forward_i named for across j and up.x 140
// (742 B); corners 0 and 1 copied early 134 (741 B); the kinds global read once into a typed local 135 (744 B); forward_i
// named, `0.0f -` across, all four corner copies after the result and the half width after up 152 (734 B). Body unchanged.
// M3 lane 7 r255 (fast screen with 0x22a664 and 0x24e59f, both MATCH; control 125, aligned 119 / masked 94). Scheduler
// reading (a cycle view of the block from the bitmap pointer on): the across products rank 25 and 15 (height plus
// successors), far below the bounds and dimension chain (68 to 90), so they are emitted after the up point; the size's
// load ranks 69 under the bounds subtractions' 77 and 78, where retail emits the size load first and the two products
// right after it. Forms: size and both across products declared ahead of the bitmap pointer 125 (same code); the same
// three right after the tag group 181 (738 B); ahead of the first-bitmap test 187 (731 B); the size alone ahead of the
// bitmap pointer 125; across j computed before across i 125 (same code each). Body unchanged.
// M3 lane 11 r197 (H2M_FAST with 0x22a664 and 0x24e59f, both MATCH; control 125). Frame packer reading: the 4-byte homes
// are packed first (refs descending, ties by which object reached the count first), then the 8-byte ones; retail's
// 8-byte second home above the result fits a 4-byte object with three refs that reaches that count before the result
// (the side's j as a scalar: one store, two loads) joined by an object whose j is spilled early (an across pair), which
// needs the across products emitted right after the size as retail does (retail also loads forward_i once and reuses it
// for `result * forward_i`). Forms: the across pair as a point local (`size * -forward_j`, `size * forward_i`) with the
// side from it 144 (746 B); with `0.0f - forward_j` 139 (742 B: across j is then emitted at the head of the block); the
// across point with the side as two scalars 148 (746 B), with `0.0f -` 143 (742 B); across j assigned first 139 (same
// code). Re-measured: the side set in place and scaled by `*= (real)half_width` 139 (742 B). Body unchanged.
// M3 lane GB r58 (20 fast trials with 0x22a664 and 0x24e59f MATCH; control 125, body unchanged): diagnostic `/Oi` (matching
// 0x24e59f/0x24ecae/0x24f0fc) 125 (same code); sibling idioms `point2f points[4]` 125, `g_4e6950.user_values` + direct alpha
// stores 125, `sprite` local 123 (743 B, exact `mov eax; lea esi, [eax+8]`, not kept: -2 & one-use local), all combined 123;
// `up` on corners 0-1 before `side`/`back` on main 146 (750 B); `size`-initialized `across`/`side` multiplied in place,
// anonymous `vector2f` union, `1.0f + placement->size`, no `scale` local, and y-first `side` scaling with `0.0f - forward_j`
// 139-146 (739-752 B, across still lacks an early spill); interleaving `points[0]`/`points[1] += up` ahead of `side`/`back`
// on `0.0f -` `side` 130-166 (with named `forward_i` + y-first 130 at 748 B); on main's scalar across + `sprite` 147 (762 B,
// exact `fr=0x48`, `result=-0x10`, `kind=-0x14`, `bitmap=-0x18`, spilling `(real)half_width` at `-8` while across still sinks).
// M3 lane 6 r279 (fast screen with 0x22a664 and 0x24e59f, both MATCH each run; control 125; body unchanged). Reading of retail's
// float block: at the across j spill seven XMM values are live (zero, both bounds extents, forward i held for the up product,
// across i, the scale and across j itself), so across j goes to [ebp-8]; the 1.0 in XMM5 dies at the size sum (the alpha
// reloads it). On the side pair set in place (`side.x = size * (0.0f - forward_j)`, `side.y = size * forward_i`, then
// `side.x = (real)half_width * side.x` and the same for y; re-measured 139, 742 B; this build forms side j first and
// reloads forward i for the up product): the size summed `1.0f + size` 139; the side declared ahead of the size 139; the
// bounds extents named ahead of the size 139; side j written `forward_i * size` 139 (the four the same code); side i
// written `-forward_j * size` 144 (746 B).
// M3 lane 2 r189 (fast screen with 0x22a664 and 0x24e59f, both MATCH each run; control 125; body unchanged). On main the
// across products fold into the side products before allocation, so their lives are short and back y is the only value
// left without a register. Forms: the across pair as a two-real array 144 (746 B; the products stay ahead of the height
// chain, still unspilled); the side pair as an array 125 (same code); the side array set to the across products and
// scaled in place 144 (746 B); across i as `size * (0.0f - forward_j)` on the across array 139 (742 B), with forward_i
// read once into a local 141 (741 B; it keeps a register as retail does, but eight values still fit, so across j stays
// in a register); the in-place side array with `0.0f -` 139 (742 B).
// M3 lane 13 r192 (fast screen with 0x22a664 and 0x24e59f, both MATCH each run; control 125; body unchanged): the across
// products as `real const` 125; the scale read ahead of the size 125; the across products declared just before the side
// point 125; the height conversion assigned straight to the result (no height local) 125; the bounds set by an aggregate
// initialiser 125 (all five the same code).
// The shared point difference in place on the raised pair, left pair, or both scored 151/167/184.
// Forming the raised pair, lower left, or both directly from the origin scored 178/182/221.
// Projecting the raised pair in a two-vertex loop scored 231. Signed half-widths on both edges
// scored 174, or 183 with planar scaling and 255 with a two-edge loop. Both loop forms changed
// the caller. The early transverse-Y spill and returned-height home still differ.
// Finishing the baseline edge or the raised edge by coordinate scored 184/188. Separate passes for
// the two longitudinal edges scored 201, or 210 for the raised and baseline edges. Copying all four
// origins before accumulation scored 192. Negating the side in the pass, scaling it there, or carrying
// the perpendicular basis for both scales scored 245/251/259. Each enlarged the 0x48 frame and moved
// the first difference to the frame allocation. The caller also differed in each preview.
// M3 lane 13 r194 (fast screen with 0x24e59f and 0x22a664, both MATCH; control 125, 96 of 197 left once registers
// and stack offsets are masked; body unchanged). One side point set to `size * -forward_j`, `size * forward_i`
// ahead of the scale and scaled in place by the half width, re-measured 144 (746 B); with forward_i named once for
// the side and the up product 143 (745 B); that with `0.0f - forward_j` 141 (741 B); the first with `0.0f -
// forward_j` 139 (742 B); the in-place pair as two scalars copied into the side point 143 (738 B). A
// forced-ranking search on main's body (24 single decisions of 453 evaluated) found nothing below 125. Reading of
// the instruction order: it is decided after register assignment (a load is placed early, the rest by the length of
// what depends on it). Retail gives the size sum, across j and the first integer conversion one register (XMM1), so
// the bounds and dimension chain waits behind the across products and the size load comes first; that needs the j
// member of the side pair without a register for both of its definitions (its home is [ebp-8]) while the i member
// keeps registers. In every form here both members get registers.
// M3 lane GD r2 (26 fast trials with 0x24e59f and 0x22a664 MATCH; control 125 at 743/743 B, +0x17; body unchanged).
// New frame-packer finding: an 8-byte struct (`across` initialized to perpendicular before `size` and scaled by `size`)
// paired with 4-byte scalar `side_x`/`side_y` lets scalar `side_y` found `[ebp-8]` above `result` and lets `across`
// expand `[ebp-8]` in place to `[ebp-0xc..-8]` (`-0xc` untouched, `result=-0x10`, `kind=-0x14`, `bitmap=-0x18`, exact
// `fr=0x48`). Forms: `side` struct initialized to perpendicular before `size` with `points[0..1] += up` ahead of
// `half_width` scaling and vector-first sums: scalar `back` 148 (`758 B`, `fr=0x4c`, exact `1.0f` in `xmm5` and early
// `side.y` spill), struct `back` 148 (`758 B`, `fr=0x50`), + `forward_i` local 143 (`751 B`), via existing `planar_scale`
// 155 (`762 B`), via full 2D pointer helpers 187 (`778 B`); only `points[0] += up` early (struct/scalar `side`/`back`,
// late `half_width`, `width` then `width/2`) 147-188 (`T10` hits `fr=0x48`, `result=-0x10` at 159, `765 B`); struct
// `across` (perpendicular before `size`) + scalar `side_x`/`side_y`: plain corners 134 (`745 B`, `fr=0x44`, exact
// 10-insn block `0x24ead9..0x24eafd` with `1.0f` in `xmm5` and `scale` in `xmm7`), scalar `back` 134, `points[0..1]` early
// 165 (`fr=0x4c`), `points[0]` early + scalar `back` 172 (`fr=0x50`), `width/up/half_width` 156, `across` after `size` 159;
// + `forward_i` local (`T18..T21`, `T23`, with `sprite` local, scalar `back`, late `half_width`) 144-146 (`737-742 B`,
// `fr=0x44`); + aggregate `forward` copy (`T22`) 152 (`758 B`, exact `fr=0x48`, `1.0f` in `xmm5`, `result=-0x10`,
// `kind=-0x14`, `bitmap=-0x18`, `[ebp-8]` holding both `across.y` and `side_y`); + scalar `forward_i`/`forward_j` or
// member-copied `forward` (`T24`/`T26`) 141 (`746/743 B`, exact `fr=0x48`, `-0xc` untouched, `[ebp-8]` holding all 5
// `across.y`/`side_y` refs, `result=-0x10`, `kind=-0x14`, `bitmap=-0x18`, only `forward_j` held across `height`/`width`
// where retail reloads it), with `points[0..1]` early (`T25`) 168.
// M3 lane 12 r229 (fast screen with 0x24e59f and 0x22a664, both MATCH; control 125, aligned 119). On lane GD r2's
// frame-exact form (across a point set to the perpendicular ahead of the size and scaled by it, forward_i and forward_j
// read into locals, the side as two scalars; re-measured 141 at 746 B, aligned 109): forward_j read at its two uses
// instead of a local 146 (737 B, frame 0x44); that with the first corner's base copy right after the result 147 (737 B);
// the base copy right after the result with both locals 140 (746 B); forward_j unnamed and the copy after the half width
// 150 (734 B); the forward_j local used only for the perpendicular, the upper y reading the field, 147 (737 B). New: the
// upper x, then the first corner's base copy, then the upper y (retail's order of those three: its forward_j load for the
// upper y comes after that store) on the both-locals form 125 at 743 B, first difference +0x60, aligned 109: the frame
// and the result, kind and bitmap homes are retail's, the 1.0 constant takes XMM7 where retail uses XMM5, and the
// perpendicular's `0 - forward_j` is still formed late from the held forward_j where retail subtracts the field from the
// zero register right after the size; with `-forward_j` 125 (same code); without the forward_j local 150 (734 B); without
// either local 131 (742 B); with the upper y reading the field 150 (734 B). Not kept: a tie, resting on one-use named
// locals and a statement order.
// M3 lane GD r5 (18 real fast trials across b1-b2 with 0x24e59f and 0x22a664 MATCH; control 125 at 743 B, +0x17,
// fr=0x48, al=119; body unchanged): on the `fr=0x48` / `[ebp-8]` 5-ref form (`across` perpendicular struct + scalar
// `side_x`/`side_y` + `points[0]` between `up.x` and `up.y`, re-measured 123 at 743 B, +0x60, al=109): vector-first
// corner sums 123 (same code); + `sprite` ptr 121 (743 B, +0x60, al=107, exact first 96 B and tail, not kept: -4 and
// one-use locals); member-copied `forward` struct + `sprite` ptr 121 (743 B, +0x60, al=107); `dy`/`dx`/`scale` before
// `1.0f + size` + `sprite` ptr 123 (al=107); `side` struct + `back_x`/`back_y` scalars + `sprite` ptr 124 (al=112);
// inline `point2d_add` helper (struct/scalar side) 126/123; `points[0] += up` early 169 (`fr=0x4c`); `width` before
// `up.x` with `half_width = width / 2` after `up.y` 142 (746 B, `fr=0x48`, al=105). Without `forward_j` local (`across`
// after `size` 146, late `forward_i` 148, early `points[0]` 162, early `dy`/`dx`/`scale` with `forward_i` only / no
// `forward_i`/`forward_j` / + `sprite` ptr / size-then-across / late `half_width` 146/131/129/147/158) `across.y` still
// stays in a register (`fr=0x44`).
// M3 lane 14 r200 (H2M_FAST with 0x22a664 and 0x24e59f, both MATCH each run; control 125). Base: lane 12 r229's
// frame-exact form (across set to the perpendicular ahead of the size and scaled by it, forward_i and forward_j
// locals, the side as two scalars, the first corner's base copy between the upper x and y), re-measured 125 at 743 B
// (first difference +0x60, aligned 109). Retail forms across i first, subtracting the forward_j field from the zero
// register right after the size sum, and reloads forward_j for the upper y. Forms: the perpendicular reading the field
// with the forward_j local kept for the upper y 150 (734 B); the size ahead of the perpendicular 139 (741 B); that with
// the forward_j local read after the size 139 (same code); the side formed in place in across (its j then shares
// retail's [ebp-8] home) 128 (743 B); that with the size first 139 (741 B). Body unchanged.
// M3 lane GB r69 (21 fast trials with 0x24e59f and 0x22a664 MATCH each run; control 125, aligned 123, masked 114; body
// unchanged). New finding: without a forward_j local, `forward_i` local + `across` perpendicular before `size` + scalar
// `side_x`/`side_y` + `width` converted ahead of `up.x` + `points[0]` copied between `up.x` and `up.y` + `half_width =
// width / 2` after `up.y` hits exact `fr=0x48`, `result=-0x10`, `kind=-0x14`, `bitmap=-0x18`, untouched `-0xc` and all
// 5 `across.y`/`side_y` refs at `[ebp-8]` while reloading `forward_j` for `up.y`: 142 (747 B, al=121, mk=108), same
// with `planar_scale` (142) or early `point2f points[4]` (142), with `sprite` ptr + `point2f points[4]` 140 (747 B,
// al=119, mk=107), with `points[0].y` updated ahead of `side` 139 (`fr=0x50`). Without early `forward_i` (or `forward_i`
// after `size`, or `half_width` before `result`) `across.y` stays unspilled (`fr=0x44`, 145-157). Also tried: vector-on-
// left corner sums on main / early `point2f points[4]` / inline `v + p` helper 125 each (same code); on `across` before
// `size` + scalar side (with/without `forward_i`, early `scale`, early `points[0]`, `planar_scale`, `real half_width`)
// 134-174; `planar_scale` in place on `across` 145 (`fr=0x48`, `al=109`, `mk=108`, exact `1.0f` xmm5 / `scale` xmm7).
// M3 lane 2 r195 (h2m fast, 0x24e59f matched each time; control 125). The frame packer places every 8-byte point
// after all the 4-byte locals (first_bitmap, result, kind, bitmap index), whatever its reference count, so retail's
// 8-byte pair above result (its y the across j product, then side y) needs a 4-byte object packed second that the
// point then joins. Forms: across i a named `0.0f -` scalar, side y set to the across j product early and both side
// members scaled at the half width (`side.y *=`) 138 (739 B); the same with unary minus 125 (same code as main); the
// across i product written into side x's scaling 138; across j copied into side y beside the half width, then scaled
// in place 138; side y set before the across i scalar 138. Re-measured: across as an early point, side from it 139.
// Body unchanged.
// M3 lane GD r10 (22 compiled fast trials across 2 batches with 0x24e59f and 0x22a664 MATCH; control 125 at 743 B,
// al=119; body unchanged): rebuilt GD r5's 121 form (`121`, 743 B, +0x60, `fr=0x48`, al=115; with `planar_scale` on
// `across` 121, same code). Using `planar_scale` + `negate` for `up` drops aligned diffs to **95** (`135`, 741 B,
// `fr=0x44`, exact `1.0f` in `xmm5`, `across.i` in `xmm6`, `side.y` at `[ebp-8]`, `placement->y` in `edx`; same `135`
// al=95 with vector-on-left corner sums and without `forward_i`/`forward_j` locals; with `scale` ahead of `across`
// **130** at 742 B, **`al=94`**; with split `width`/`half_width` **124** at 750 B, `fr=0x48`, 197/197 insns, al=115;
// on main 123 at 743 B, al=116). Also tried: double in-place `planar_scale` on `across` (no/with `forward_j`, with
// pure 2D `perp`/`negate`/`point_add_vec2f`, early `points[0]`, `dy`/`dx` first) 135..162; early `points[0].y += up.y`
// 131 (`fr=0x50`, al=112); `0.0f -` explicit `up` + `scale` first + split `half_width` 142. Body unchanged.
// M3 lane 3 r356 (fast screen with 0x22a664 and 0x24e59f, both MATCH; control 125, aligned 119, masked 94; the score
// line moved to the head of this note): across i written `-placement->forward_j * size` 125 and `-(placement->forward_j
// * size)` 125, that with across j written `placement->forward_i * size` 125 (all the same code: ours negates the
// product and forward-substitutes both across terms into the side products, retail negates forward j first and
// keeps the terms, spilling across j at [ebp-8]); the height converted straight into the result (no `height` local)
// 125 (same code); the scale read from the placement at both uses 141 (740 B). Body unchanged.
// M3 lane GC r12 (44 compiled fast trials across 3 batches with 0x24e59f and 0x22a664 MATCH; control 125 at 743/743 B,
// +0x17, al=119, mk=94; body unchanged): `point2f_normalize.h` `planar_scale` on both `across` (perp before `size`) and
// `up` (`points[0]` copied between `planar_scale(&forward, result, &up)` and `up = -up`) with `scale` first, `forward`
// `point2f` copy, scalar `side_x`/`side_y`, `back` struct, and `sprite` ptr reaches **121** (743/743 B, `+0x60`, exact
// `fr=0x48`, `first_bitmap=-4`, all 5 `across.y`/`side_y` refs at `-8`, `-0xc` untouched, `result=-0x10`, `kind=-0x14`,
// `bitmap=-0x18`, `placement->y` in `edx`, `al=106, mk=85`, same code with `bitmap_scaled_dims` helper, `dy`/`dx` before
// `across`, or vector-on-left corner sums; `scale` after `across` 121, al=108, mk=88; not kept: -4 under keep bar and
// uses `sprite`/`forward` copies). Also tried: nested pointer-returning 2D helpers (`scale(perp(...))`, `negate(scale(...))`,
// `point2d_add`) with `vector2f forward; point2f position;` placement and struct/in-place/scalar `side` 135-145; `vector2f`
// `planar_scale` + `negate` `up` (`t13`, `b2_01`/`b2_02`, `b2_15`) 135-137 (al=118-120, mk=94-97, `side_y` hits 4 refs and
// moves above `first_bitmap` to `-4`); `half_width` before `result` (`t04` matches retail's 7-insn `size`/`across` block
// `addss xmm1, xmm5 .. mulss xmm1, xmm4` register-for-register but stays `fr=0x44`, 145; on `b2_07` 152 at `fr=0x44`, or
// 127 at `fr=0x48` with `scale` after `across`); `points[0]`/`points[1]` += `up` early 154-171 (`fr=0x4c..0x50`); multi-use
// `origin_y` local 177-191 (`699-704 B`); `size` before `across` 136/143; `forward_i`-only 144-160 (`fr=0x44`). Body unchanged.
// M3 lane 12 r235 (fast screen with 0x24e59f and 0x22a664, both MATCH; control 125, aligned 119, masked 94): the up, side
// and back points as aggregate initialisers, each alone and all three, 125 each (same code); the alpha stored straight
// into the draw state's field in each arm (no alpha local) 125 (same code). Body unchanged.
// M3 lane 1 r216 (fast screen with 0x24e59f and 0x22a664, both MATCH; control 125, aligned 119): retail's statement order
// read off its schedule (the across pair right after the size as `size * (0.0f - forward_j)` and `size * forward_i`, then
// the height, the result and the half width, up x, the first corner's base copy, up y, the first corner's up sums, the
// side as two scalars, then the back pair and the corners) 154 (754 B, frame 0x54: the placement's y is loaded once into
// EDX and copied for the later corners as retail does, and the scalar side y takes [ebp-8], but the up and back pairs get
// homes and across j stays in a register); with unary minus 159 (759 B); the side as a pair 154; across built as the
// perpendicular and then scaled in place 163 (762 B); the back as two scalars 152; a forward_i local 147 (751 B); the
// first corner's y sum ahead of its x sum 143 (745 B). The geometry through the existing planar_scale (across as the
// perpendicular scaled by the size, up as the forward scaled by the result and negated, side as across scaled by the
// half width) 146 (748 B); with unary minus 146; up ahead of across 142 (738 B); the side scaled in place in across 146.
// Body unchanged.
// M3 lane GB r79 (23 clean fast trials + 1 flag diag across 2 batches with 0x24e59f and 0x22a664 MATCH except B2_03;
// control 125 at 743/743 B, +0x17, al=119, mk=95; body unchanged): in-place `planar_scale` on `across` (perp before
// `size`) + `planar_scale` and `0.0f -` on `up` + in-place `planar_scale` on `across` for `side` 132 (750 B, `fr=0x48`,
// `1.0f` in `xmm5`, exact `-4/-0x14/-0x18/-0x28`, `result` stays at `-8` with `s8=1`; + `sprite` ptr 130; + separate
// `side` 132; + `scale` first / `dy,dx,scale` first 132, `mk=95`; + origins first 130, `al=118`; + `points[0..1] += up`
// early 174 at `fr=0x50`; + scalar `side_x`/`side_y` 139 at `fr=0x44`, `s8=3`; + separate `perp` + `sprite` 130; +
// `height`/`width` before `up` 130). Same in-place `across` with direct `up` 145 (`al=103`, `fr=0x48`, `xmm5`; +
// `points[0]` between `up.x`/`up.y` + `sprite` 145, `mk=90`; with `half_width` before `result` 145, + `sprite` 143 at
// `al=101`, + `half_width_f` before `up` 220 at `fr=0x44`, + `planar_scale` `up` 130, + scalar `side` 146, + `forward_i`
// local only 126 at `752 B` / + `points[0]` mid 143, + `size` local first / `height_f,width_f` 142 with `1.0f` in
// `xmm1`, + `origin` local 144 at `fr=0x4c`). Diagnostic `/O1 /Oi /Gr /arch:SSE` (matching siblings 0x24ecae/0x24f0fc)
// on main 125 (same 743 B code). Body unchanged.
// M3 lane GC r18 (20 compiled untried fast trials + 1 `/Op` diag with 0x24e59f and 0x22a664 MATCH; control 125 at
// 743/743 B, +0x17, al=87, mk=61; body unchanged): `scale` first + `point2f across` perpendicular before `size` via
// `planar_scale` + `point2f points[4]` reaches 125 (`745 B`, `al=73, mk=58`, matching all 11 retail instructions
// `0x24ead4..0x24eafd` register-for-register with `1.0f` in `xmm5` and `scale` in `xmm7`; identical with `1.0f`
// offset helper or split `width`/`half_width`); double in-place `planar_scale` on `across` 145 (`755 B, al=71, mk=59`);
// scalar `side` on that base 134 (`fr=0x44`), + aggregate `point2f forward` copy 152 (`758 B, fr=0x48, res=-0x10,
// al=75, mk=58`), + `forward_i` + `half_width` before `result` + mid `points[0]` 155 (`734 B, fr=0x44`). Corner-sum
// trials: explicit nested `back + (up + points[0])` 137 (`749 B`; with `across` perp + scalar `side` + early
// `half_width` 146); 2-pass early `up` on `points[0..1]` 163 (`765 B, fr=0x50`: reproduces retail's `movaps; addss`
// vector-first register sums for `back`/`side`, though memory adds stay memory-first); early `points[0].y/x` before
// `side` 141 (`fr=0x4c`); by-value `point2f` add helper 409 (`947/949 B, fr=0x68`); `operator+` nested 299 (`861 B,
// fr=0x58`); temp-var add helper, `real points[4][2]`, pointer walk `p++`, and `points` before `bounds` all tie 125;
// `half_width` before `result` on main 131 (`743 B`); `union` 2D vector with `planar_scale` + early `half_width` 141
// (`745 B, al=80, mk=61`). Diagnostic `/Op` 144 (`746 B`, does not flip `addss` operand order or spill `across.y`).
// M3 lane 11 r216 (H2M_FAST with 0x24e59f and 0x22a664, both MATCH unless said; control 125 at 743/743 B, +0x17,
// aligned 119, register-masked 94; body unchanged). The frame packer's counts for main's form: the 4-byte homes go
// by counted references (first bitmap 4, result 3, kind 2, bitmap index 2) and the 8-byte `back` (3, its y only)
// follows them all, so retail's cell at -0xc/-8 above result needs a 4-byte home that reaches its third counted
// reference before the result's return load, or two of them; an 8-byte point never sorts there. Tried on that reading:
// across as a point with scalar `side_x`/`side_y` and the first corner copy between `up.x` and `up.y` 132 (743 B,
// +0x5, frame 0x44: the spill homes at -8 above result, but no second cell, and the across products still form late
// with the negation after the product); the perpendicular point with `across.x = size * across.x` 146 (739 B), with
// the half width before the result 152, with the scale read first as well 152; the perpendicular scaled by the size
// through planar_scale ahead of the size statement, scale first, scalar sides 131 (742 B, aligned 127), with the
// half width first 147, with the first corner copy late 134 (745 B), the perpendicular after the size 147 (739 B);
// the side through planar_scale from that point, separate or in place, 147 each (755 B, frame 0x48, aligned 104:
// retail's six across instructions exact, the width conversion then comes after the up products). Diagnostics: 8, 13,
// 16, 24, 32 and 40 dead initialised locals at the top 125 each (same code, so the memory-first corner sums are not a
// symbol-count tie); the corner origin through a reference to the placement pointer 191 (748 B, and 0x24e59f drops
// to 33), through a reference to the point 138 (742 B), through a pointer local 125 (same code).
// M3 lane 11 r217 (H2M_FAST with 0x24e59f and 0x22a664, both MATCH; control 125). Across as one point (retail's -8
// cell holds across.y and then side.y): declared at the top of the drawn block with a separate side 144 (746 B,
// result still at -8); with the side scaled in place in across, back and the corner sums from across, 144 (746 B:
// across is then formed early but stays in registers, no spill); either one with across declared at function scope
// ahead of `result` 144 (746 B); the in-place form with across.x as `size * (0.0f - forward_j)` 139 (742 B: retail's
// subtraction before the multiply, result still at -8). Body unchanged.
// M3 lane 3 r363 (H2M_FAST with 0x24e59f and 0x22a664, both MATCH; control 125, aligned 119, masked 94). Reading:
// retail's -0xc home is never written and -8 holds across j and then side y, as if two 4-byte values carried both the
// across and the side pair; a store to the corner array between them does not keep the across products at their
// definition (the forward loads move past those stores), and the side named as the across scalars scaled in place is
// the same code (homes follow the value webs, not the variables). Forms: the four origin copies ahead of up and side,
// the sums after, 128 (aligned 114, masked 111); the copies after up, ahead of side, 129 (aligned 111); the side as the
// across scalars scaled in place, as `*=` and as `= (real)half_width * x`, 125 each (same code); across i as `size *
// (0.0f - forward_j)` 138 (739 B); that with up and back as `0.0f - x` 147 (735 B). Body unchanged.
// M3 lane GA r91 (22 compiled untried fast trials across 2 batches with 0x24e59f and 0x22a664 all MATCH; control 125 at
// 743/743 B, +0x17; body unchanged): on `scale`-first + `across` perp before `size` via `planar_scale` + `point2f
// points[4]` + `sprite` ptr (123 at 745 B, `1f=xmm5`, exact 11-insn block `0x24ead4..0x24eafd` register-for-register):
// `vector2f_normalize.h` void `planar_scale` + scalar `side_x`/`side_y` 132 (745 B, `fr=0x44`, drops masked diffs to
// `mk=76` vs main's 91, keeping `1f=xmm5` and `0x24ead4..0x24eafd` exact while `forward_i` still dies at `0x24eafd`);
// 2D `point2f dim` scaled via `planar_scale(&dim, scale, &dim)` 133 (`al=132`), `perp_pt2d`/`neg_pt2d`/`offset_pt2d`
// helpers (separate or in-place `side`) 144/144, `planar_scale` + negate `up` + `sprite` 126 (`1f=xmm5`), + scalar
// `side` & split `width`/`half_width` 138 (`fr=0x44`), + `g_4e6950.field_0`/`field_c` before `points[3]` 129 (`al=127`),
// main + `sprite` + `hidden`-first direct `g_4e6950.value1c` alpha 123 (743 B). On GB r69's zero-`forward_j`-local
// `fr=0x48` base (rebuilt 140 at 747 B, `fr=0x48`, `res=-0x10`, `s8=5`, `fj=2`, `1f=xmm6`): `vector2f_normalize.h` void
// `planar_scale`, vector-left corner sums, and `g_4e6950.user_values` all tie 140; separate `up` negate 141 (`al=136`,
// `mk=86`, keeps `fr=0x48`/`s8=5`), `points[0]` after `up.y` with early `points[0].y += up.y` 137 (`fr=0x50`, `s8=5`),
// while moving `scale` ahead of `across` (plain, direct `half_width`, `dim` `planar_scale`, `add_pt2d`, or `neg_pt2d`
// 142-148), collapsing `width`/`half_width` 145 (`mk=84`), or `dim` `planar_scale` 142 all drop `across.y`'s spill
// (`fr=0x44`, `res=-0xc`, `s8=3`) because `result` then reuses `dy`'s register instead of taking `xmm1`.
// M3 lane 7 r284 (fast screen with 0x22a664 MATCH each run; control 125). Frame reading (the compiler's frame packing): the
// packer takes the homed objects by size, then by reference count (equal counts in the order they reached it), and
// gives each its slot top down; here first_bitmap (4 refs) takes -4, result (3 refs, its third at the return) -8,
// kind and bitmap_index (2 each) -0xc/-0x10 and `back` an 8-byte home at -0x18; retail's -8 (across j, later side
// y) and -0xc are two 4-byte homes ranked ahead of result, so two scalars must be spilled with 3 or more references.
// Forms (score, then the homed scalars): back as scalars 133 (frame 0x44: back y at -8, result -0xc); with
// `size * (0.0f - forward_j)` 146 (739 B, the same frame); with side scalars too 146 (739 B); back scalars with
// forward_i read once into a named local for across j and up x 140 (742 B: the 8-byte side point is homed instead);
// that with `(0.0f - forward_j)` 143 (738 B), with the scale read ahead of the size 143 (738 B); back and side scalars
// with the named forward_i 144 (742 B, side y at -8, frame 0x44), with `(0.0f - forward_j)` 147 (738 B). No form here
// homes a second 4-byte scalar. Body unchanged.
// M3 lane GB r92 (25 compiled untried fast trials + 1 flag diag across 2 batches with 0x24e59f and 0x22a664 all MATCH;
// control 125 at 743/743 B, +0x17; body unchanged): on main, `sprite_count > 0` + `sprites[0].bounds` 126, early
// `point2f points[4]` + inline scale/negate helpers + vector-left sums 177 (769 B, `fr=0x50`), chained 3-arg
// `pt_add_vp`/`pt_add_pv` helpers 125/125, `0x24f0fc`-order direct alpha 125, real `point2f position` field in
// `s_24e9c7_placement` 125, `0x24ecae`-style bounds init inside branches 178 (`fr=0x50`, `1.0f` in `xmm5`), early
// `point2f points[4]` at block top or function top with all-scalar `up`/`side`/`back` (`+=` or `vec + pt`) 133 (`fr=0x44`,
// `res=-0xc`) or with struct `up`/`side`/`back` 125. On the zero-`forward_j` `fr=0x48` base (rebuilt 142 at 747 B,
// `res=-0x10`, `s8=5`, `fj=2`): early `points[4]` + chained `pt_add_vp` 142, `bh`/`bw` before `size` 142, `vector2f` +
// `planar_scale` 142, all-scalar `up`/`side`/`back` (+ `side_y` first, or early `points[4]` with `+=`/`vec + pt`/struct
// `back`, or explicit `0.0f -` all negations, or diagnostic `/O1 /Oi /Gr /arch:SSE`) 141 (`fr=0x48`, `res=-0x10`, `s8=5`),
// scalar `up` + early `points[0].y` 139 (`fr=0x50`, `mk=89`), all-scalar + early `points[0].y` (late or early `points[4]`)
// 144 (`fr=0x4c`, `mk=87`); zero-`forward_i`/`forward_j` `dy`/`dx` before `across` + split `width`/`half_width` (struct or
// scalar vectors) 157 (`fr=0x44`, `s8=5`, `1.0f` in `xmm5`, spills `forward_j * result` to `-8`); retail 71-96 order 148
// (`fr=0x44`). Every trial still emits 0 vector-left `addss xmm, [ebp-0x48..-0x2c]` memory sums (vs retail's 10) because
// two-use register webs canonicalize after stack `points` elements under `/O1`.
// @retail 0x24e9c7
real function_24e9c7(s_24e9c7_marker const *marker, s_24e9c7_placement const *placement)
{
	real result = 0.0f;
	if (g_510c94 && marker->kind >= 0 && marker->kind < ((s_24e9c7_kinds_view *)g_510c94)->count)
	{
		s_24e9c7_kind *kind = &((s_24e9c7_kinds_view *)g_510c94)->entries[marker->kind];
		long bitmap_index = kind->bitmap_index;
		if (bitmap_index != NONE && kind->shader_index != NONE)
		{
			s_bitmap_tag_22ae21 *group = (s_bitmap_tag_22ae21 *)g_4e3b44[bitmap_index & 0xffff].bytes;
			short sequence_index = kind->sequence_index;
			box2f bounds;
			long first_bitmap = NONE;
			bounds.x0 = 0.0f;
			bounds.x1 = 1.0f;
			bounds.y0 = 0.0f;
			bounds.y1 = 1.0f;
			if (sequence_index >= 0 && sequence_index < group->sequence_count)
			{
				s_bitmap_sequence_22ae21 *sequence = &group->sequences[sequence_index];
				first_bitmap = sequence->first_bitmap;
				if (sequence->sprite_count)
					bounds = sequence->sprites->bounds;
			}
			else if (sequence_index == 0 && group->sequence_count == 0 && group->bitmap_count > 0)
			{
				first_bitmap = 0;
			}
			if (first_bitmap != NONE)
			{
				s_bitmap_dimensions_22ae21 *bitmap = &group->bitmaps[first_bitmap];
				real size = placement->size + 1.0f;
				real across_i = size * -placement->forward_j;
				real across_j = size * placement->forward_i;
				real scale = placement->scale;
				long height = (long)((bounds.y1 - bounds.y0) * bitmap->height * scale);
				result = (real)height;
				long half_width = (long)((bounds.x1 - bounds.x0) * bitmap->width * scale) / 2;
				s_24e9c7_point up;
				up.x = -(result * placement->forward_i);
				up.y = -(placement->forward_j * result);
				s_24e9c7_point side;
				side.x = (real)half_width * across_i;
				side.y = (real)half_width * across_j;
				s_24e9c7_point back;
				back.x = -side.x;
				back.y = -side.y;
				s_24e9c7_points points;
				points.n[0] = *(s_24e9c7_point const *)&placement->x;
				points.n[0].x += up.x;
				points.n[0].y += up.y;
				points.n[0].x += back.x;
				points.n[0].y += back.y;
				points.n[1] = *(s_24e9c7_point const *)&placement->x;
				points.n[1].x += up.x;
				points.n[1].y += up.y;
				points.n[1].x += side.x;
				points.n[1].y += side.y;
				points.n[2] = *(s_24e9c7_point const *)&placement->x;
				points.n[2].x += side.x;
				points.n[2].y += side.y;
				points.n[3] = *(s_24e9c7_point const *)&placement->x;
				points.n[3].x += back.x;
				points.n[3].y += back.y;
				g_4e6950.field_0 = marker->color;
				g_4e6950.field_c = marker->point;
				g_4e6950.value18 = 0.0f;
				g_4e6950.value24 = marker->value40;
				real alpha;
				if (marker->use_full_alpha)
					alpha = g_4e69c0[g_4b9ed8] * marker->alpha;
				else if (!placement->hidden)
					alpha = (1.0f - placement->fade) * g_4e69c0[g_4b9ed8] * marker->alpha;
				else
					alpha = 0.0f;
				g_4e6950.value1c = alpha;
				function_22a664((s_widget_quad_2b11 const *)&points, (s_float_rect const *)&bounds,
					bitmap_index, first_bitmap, kind->shader_index);
			}
		}
	}
	return result;
}
