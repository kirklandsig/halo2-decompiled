// @flags /O2 /Gr /arch:SSE
/* the render state constants of a projected source: built without /Op, which
   keeps sqrt and tan inline (src/unknown_0494b0.cpp is /Op) */

#include "unknown_11c920.h"
#include "reset_storage.h"
#include "globals.h"
#include "render_source_storage.h"
#include "texture_stage_storage.h"
#include "unknown_0494b0.h"
#include <xtl.h>
#include <math.h>

void function_1cf50(void);
void function_01ddd0(long index, dword width, dword height);
long function_48e70(real value);
/* byte +0x183 of the reset storage (0x485a47, include/reset_storage.h; verified at 0x4914b) */
#define g_485a47 (g_reset_storage.unknown_485a45[2])
extern real g_4c9798[36];

// MiniMax E (11-20): no new form, no lower score (174): the mode bit still loads the flags into EDX where retail shifts
// them in EAX (`mov eax, [0x4c1a80]`, `shr eax, 0xa`, `not al`, `test al, 1`), and the size still stays in a register
// across the two rounding calls where retail reloads it from the lowest slot, and that reload is what sets the frame's
// slots: BLOCKED-BY 0x48e70 (its xmm clobber set is set in src/unknown_02b400.cpp, another lane's file, where it is
// held). Retail's own slots were read off its listing - the size in the lowest slot, the mode above it, the maximum and
// the extent above those and the aspect next - while ours keeps the mode lowest and the size in the extent's old place,
// and the declaration order does not move them. The body stands.
// MiniMax G (11-19): no new form, no lower score (174): the mode bit still loads the flags into EDX where retail uses
// EAX, and the homes are still permuted (ours keeps the mode in the lowest slot at 0x8 and the offset at 0x14 where
// retail keeps the mode at 0xc and the offset at 0x10). This round the declaration order was tried with the mode
// declared at the top (174), with the mode declared before the offset (174), with the extent before the offset (333)
// and with the whole mode block moved to the top (333): the homes do not follow the declaration order, and the size
// still stays in a register across the two rounding calls where retail reloads it, which is BLOCKED-BY 0x48e70's
// link-time register summary in another lane's file. Retail's own slots were read off its listing to aim the rest: it
// keeps the size in the lowest slot, the mode above it, the maximum and the extent above those and the aspect next,
// while ours keeps the mode lowest and the size in the extent's old place, so the size's declaration was hoisted to the
// top of the function (174), with the maximum hoisted with it (174) and with the extent hoisted too (174): the homes do
// not move at all, and the mode's test was also written without its casts (174), with the cast dropped from the test
// (174) and through a dword local (174). Body unchanged.
// MiniMax G (11-19): no new form, no lower score (174): the mode bit still loads the flags into EDX where retail uses
// EAX, the mode's home still sits one slot lower than retail's (retail keeps the clamped size in the lowest slot and
// the mode above it, ours keeps the mode in the lowest slot and reuses the distance's slot for the size), and
// retail's clamps write the clamped value back through the size's slot in both arms where ours assigns it in one
// arm; the nested-ternary clamp, the limit as a long and the mode's placements all score the same or worse.
// Body unchanged.
// MiniMax E (11-15): no new form, no lower score (174): the mode bit still loads the flags into EDX where retail
// keeps them in EAX, so that load stays a byte longer and every later address field drifts, and the size still
// stays in a register across the two rounding calls where retail reloads it from the lowest slot, which sets the
// frame's slots: BLOCKED-BY 0x48e70 (its xmm clobber set, in another lane's file). A 30-try permuter run found
// no better form (best 168 differing instructions = the baseline); the height limit read as a dword 250, the size
// and the aspect volatile 251 (a banned form, reverted) and the mode as a ternary chain 174 (the same code) all
// leave the flags in EDX.
// MiniMax R (11-14): no new form, no lower score (174): retail's mode test reads the flags with the five-byte
// `mov eax, [flags]` form and shifts them in EAX, where this build reads them into EDX and shifts them there, so
// every later offset drifts; the mode sits at [esp+0xc] and the extent at [esp+0x14] where ours keeps them at
// [esp+8] and [esp+0x10], retail's maximum height is a full dword where ours sign-extends a short, and the size
// still stays in a register across the two rounding calls where retail reloads it from the lowest slot, which
// needs the xmm clobber set of 0x48e70 in another lane's file: BLOCKED-BY 0x48e70.
// MiniMax I (11-11): no new form, no lower score (174); the mode flag still loads the flags into EDX where retail
// uses EAX, the size still stays in a register across the two rounding calls where retail reloads it from its
// slot, and the frame's slots still run from the mode up where retail's start with the size.
// MiniMax B (11-12): no lower score than 174: the mode flag in a byte local gives retail's exact length (1479 bytes)
// but scores 176, and it in an int local, in a bool local or in one ternary gives 174, 174 and 174.
// MiniMax A (11-13): no new form, no lower score (174): the mode bit loads the flags into EDX where retail uses EAX,
// the size stays in a register across the two rounding calls where retail reloads it from its slot, and the frame's
// slots still run from the mode up where retail's start with the size; the rounding callee now matches.
// MiniMax A (11-18): no new form, no lower score (174): the five source variants tried this round score 250, 280, 264, 258
// and 258; the frame's homes still run mode, maximum, extent, size, distance, aspect, border where retail's start with
// the size, and the mode bit still loads the flags into EDX where retail uses EAX.
// score 144 (was 155): Frame 0x28 and entry/rows/flags (EAX) agree verbatim through +0xe9, at retail's 1479 B. Mode/size homes, rounding reloads (BLOCKED-BY 0x48e70) and second plane differ.
// r275 unchanged. The far plane's near distance goes into a named local so the three
// point components share one load; the mode bit still loads the flags into edx where retail
// uses eax, and the size stays in a register across the rounding calls where retail reloads it.
// The earlier score was 178.
// MiniMax I (11-09): no new form, no lower score (174); the permuter's best form (153) needs the height limit in a byte, which turns 128 into -128 and 512 into 0 and so changes what the limit means, and its other six changes (the aspect declared before the border, the height limit's type, a cast on the width, the second limit test as an equality, the dot helper's arguments swapped, the plane's scale written as a product and the plane's distance kept in a local) are neutral (174); a height limit read as a 32-bit value (250), a byte flag for the two limits (280), the size declared at the top of the function (174) or just before the mode (174) and the size in a local of its own (174) all score worse; the frame's slots, read off the listings, run from the lowest up as the size, the mode, the maximum, the extent, the distance, the aspect and the border in retail, and as the mode, the maximum, the extent, the size, the distance, the aspect and the border in ours, because retail keeps the aspect and the size in memory across the two rounding calls and ours keeps them in registers, which needs the xmm clobber set of 0x48e70, in another lane's file.
// MiniMax I (11-09): no new form, no lower score (174); the height limit read as a 32-bit value matches retail's dword read of that limit (250) but moves the size and the two limits to other slots, and with the far plane's point in three scalars it keeps retail's far plane and its transport (255); the border's condition as a plain test (175), the mode's value in a byte (176) or a short (223), the mode zeroed at its branch (180), the extent folded into the size's expression (389) or split into a square of its own (287), the mode's store moved after the branch (339), a local before the mode (360) and the mode's block moved before the first stores (326) all score worse; retail keeps the size in the lowest slot, then the mode, the maximum, the extent (reused by the width limit), the distance (reused by the height limit), the aspect and the border, while ours keeps the mode, the maximum, the extent, the size, the distance, the aspect and the border in that order, and that difference follows from retail's store-back of the clamped size and its reloads after the rounding calls, which need the xmm clobber set of 0x48e70, in another lane's file.
// MiniMax I (11-09): no new form, no lower score (174); the far plane still takes its dot product from the local normal while retail copies the direction into the plane and reads the plane's three components back, and every form that reads them back (the plane's members, a dot helper on the plane, the point as three scalars, the point's components in retail's order) moves the state out of ecx and the matrix onto the stack, 339, 343, 346, 347; the size still stays in a register across the two rounding calls where retail reloads it from its slot, the mode bit still loads the flags into edx where retail uses eax, the width limit, the height limit and the size sit in other slots than retail's, the height limit is read as a sign-extended word where retail reads a dword (a 32-bit limit moves the two limits and the size to other slots, 250), and the border's product still follows the divide where retail multiplies first (the border's product and divide in two statements, with and without a carrier of its own, score 180).
// MiniMax R (11-09): no new form, no lower score (174); the mode bit still loads the flags into edx where retail uses eax and the size stays in a register across the rounding calls where retail reloads it; retail passes the state in ecx and the matrix in ebx, the order src/unknown_0350e0.cpp already declares, so the definition's own parameter names stay as they are.
// MiniMax H (11-07): no new form, no lower score; the extent, the width limit and the size sit one slot lower than retail's, which reuses the distance's and the extent's slots for the two limits, and the mode flag still loads the flags into edx where retail uses eax; the mode block moved after the sizing block, the flags written without the bool cast, the flags compared with one, the mode as a ternary chain and the flags in a named local all leave the flags in edx, and the moved block changes the convention and scores 245.
// MiniMax I (11-06): the flags and mode placements were tried again and the original body restored;
// the permuter produced no variant and the mode flag still loads the flags into edx where retail
// uses eax; no lower score.
// MiniMax B (11-04): no lower score; the new forms tried and dropped are the flags and mode
// placements, the width and height limit types and the mode's own block, all worse or identical.
// Round 112: direct far-plane output 343; scaled-add far point 174, near point 169 (five-point
// form not kept), both 222; long height limit 250; sequential border multiply/divide 180 (the
// border order is fixed but the body regresses); early size declaration and dimension rename
// 174 each. Original executable body restored; mode/size homes and rounding reloads remain.
// Earlier 178 (was 197): the width is rounded before the height, the overflow fix-up compares
// the width against the height the other way round and the near-plane distance is read from
// the tag; the mode bit still loads the flags into edx where retail uses eax.
// Earlier 197 (was 197): the mode bit loads the flags into edx where retail uses eax, so
// Earlier form (178 from 197): the width is rounded before the height, the overflow fix-up compares
// Earlier form (197 from 197): the mode bit loads the flags into edx where retail uses eax, so
// MiniMax lane E (11-01): no new form, no lower score.
// Earlier: the mode bit loads the flags into edx where retail uses eax, so
// the mode bit loads the flags into edx where retail uses eax, so
// every later offset drifts; the mode takes the frame's lowest slot where retail keeps
// the size, and the size and the aspect stay in registers across the rounding calls.
// Earlier frame: 0x24 versus 0x28; state in EAX/EDI (retail ECX), the size home across the rounding calls and the far-plane copies differ.
// Earlier form: frame 0x20 versus 0x28; input registers and rounding-call scalar reloads differ.
// Branch-defined extent 321; two-vector copy loop 311; frame pointer 372; size policy 497; inline depth one 311.
// Global optimization off 1009; expansion depth zero 349; late mode 350;
// near normal first 309; height clamp first 311; sample y/z first 313, plus normal first 311.
// Earlier form: Frame 0x20 versus 0x28 and input/rounding homes remain. Near normal input 313; far normal copy 295 kept (plain, retail length); integer maximum reuse 311; far point before scale 313; height rounding first 311 (fast).
// Earlier form: Frame 0x20 versus 0x28 and input/rounding homes remain.
// Frame 0x20 versus 0x28; state/matrix and protected rounding/dimension carriers remain.
// frame 0x20 versus 0x28; input registers and rounding-call scalar reloads remain.
// frame 0x20/0x28 and state/matrix/rounding homes remain.
// Radius/scaled-radius/padded-radius parts 295/295/295; size accumulation 295;
// width/height/both producers 295/295/295; consecutive clamp bounds 301.
// The one-use radius call result is restored; matched storage-provider root resolves all trials.
// frame 0x20 versus 0x28; input registers and rounding-call scalar reloads differ.
// Frame 0x20 versus 0x28 and input/rounding homes remain. Near normal input 313; far normal copy 295 kept (plain, retail length); integer maximum reuse 311; far point before scale 313; height rounding first 311 (fast).
// Frame 0x20 versus 0x28 and input/rounding homes remain.
// Distinct normals 295; scoped near normal 295; local near-normal dot 301; point setters 305;
// late pixel area 295; origin pointer 295; clamp result 295; fallback-first far scale 296 (plain).
// Frame 0x20 versus 0x28, input registers and rounding reloads remain. Tried texture row
// memset 300; whole table memcpy 361; two vector memcpy calls 295; row clear and whole copy 366; row clear and
// vector copies 300; near normal memcpy 295; far normal memcpy 295; both normal memcpy calls 295.
// Distance before aspect 296; aspect after offset 296; reciprocal before aspect 300;
// conditional/branch offset 309 each; branch reciprocal 295; complete size result 295; combined entry/results 313.
// Five consistent formal permutations 295 each; native byte mode 332; unsigned mode 295;
// signed-byte mode 331.
// Direction/origin/both value snapshots 376/329/411; far output dot 311;
// point component loops 303; normal loop 295; plane scaling loops 295; combined loops 300.
// Native width/height/both result arms 295/295/295; shared sizing predicate 331;
// height limit first 303; complete mode result 295; initial projection/opposite loops 295/295.
// Shared near/far/both/projection/all scaling 295/295/295/295/295; near/far/both point accumulation 295/295/295.
// Round 188 complete sizing scope, unsigned-word mode, depth-bound scope, their
// pairs/all, and signed-word mode with sizing scope: 300/291/295/297/300/291/297/297.
// All original scalar lifetimes, native mode, geometry and protected interfaces retained.
// Round 167: Individual or mixed bounded dimension carriers:
// width short 296; width word 296; height short 324; height word 324;
// short/word 325; word/short 325; short/int 296; int/word 324.
// Original native limits, far-normal copy and all protected call interfaces restored.
// Round 213: direct lower/upper/both depth fields 294/295/294; each with distinct far normal
// 294/295/294; both with distinct far point 302, with distinct far point and normal 294.
// One-point gains rejected; original field snapshots and captured far normal restored.
// Round 194: Native projection/dimension/border-identity row combinations 297/295/297/295/297/295/297; all
// rows with projection scope 298. Original body restored.
// Round 375: Complete near/far/shared-pair/distinct-pair plane outputs on the
// retained far-normal graph 322/335/361/364; CRT copies 322/335/361/364.
// Frame 0x30 versus 0x28; all exact-only output-record forms restored.
// Round 139: Repeated ratio/angle inputs captured once separately/together 316/305/316; each with
// real shared pixel area 321/326/321; joint input home names without/with area 316/321. Frame
// 0x20/0x28, state/matrix and protected rounding homes remain. Original executable source, every
// float tree and accepted far-normal copy restored.
// Round 96: retail takes the camera-like record (read at +8/+0x64/+0x28) in ECX and keeps the source
// record (origin +0, direction +0x28) in EBX across the calls; ours takes the first in EAX and leaves the
// second on the stack. The two pointer parameters were named crossed against both callers (kept: now
// swapped, data flow as retail, 295). Direction/origin fields read at each use 328; tag test as a
// one-case switch 295; origin/direction references at entry 300.
// Round 60: maximum width/height written through pointers by an inline helper 295; flag test as
// a shifted bool, its negated-bool and its compare-with-zero spellings 311/337/295; offset as a
// ternary 309.
// Lane 10 r13: kept 252: the first block reads the direction through the record and the direction
// reference is declared with the origin for the planes (292: the record now arrives in EBX and
// stays there, with retail's lea/mixed [ebx+0x2c]/[ebp] direction reads); the mode bit tested as
// (bool)((~(flags >> 10)) & 1) (252: retail's shr/not al/test al,1). Also tried: size clamp as one
// ternary 295 (identical); !(bool) bit 299; (~flags >> 10) & 1 295; ~(flags >> 10) & 1 253; an
// inline declaration of 0x48e70 252 (identical); height declared first 252; far plane copied
// straight into the output 344; depth fields read at each use 253; 0.75 first in the border 252.
// Retail reloads the size after each 0x48e70 call (ours keeps it in xmm0: LTCG knows the callee
// leaves xmm alone; BLOCKED-BY 0x48e70, in a file this lane does not edit).
// ternary 309. Round 103: retail stores 0.0 to a frame slot at entry and loads it as the border's
// else value: `real border = 0.0f;` at the top (or after the distance/offset) with `if (mode > 0)
// border = ...` reproduces those entry stores and holds matrix in one register as retail does, but
// 318 (1489; aligned 223 -> 214), with the origin reference at entry 318, declared after the mode
// 314. Ours keeps size and aspect in xmm registers across the 0x48e70
// calls where retail reloads them; the tag test's constant 1 (ecx, reused for mode = 1) puts the state
// record in esi where retail tests with movsx/dec and passes it in ecx.
// Round 245: short/word mode with short-width/long-height limits 269/269;
// with long-width/short-height limits 239/239; both short limits 267/267;
// both word limits 267/267. Original long mode with short/word height 243/243.
// Short mode and short height limit kept: 239 plain, 1483/1479 bytes; all call values unchanged.
// Frame 0x24/0x28, state transport and protected rounding reloads remain.
// Round 208 on the late-direction/complemented-mode graph: early zero border 322 (frame 0x28);
// complete bounded-size result 252; reused native pixel area 342; zero+size 322; zero+area 354;
// size+area 342; all three 354; all with zero declared after mode 353. All restored; state
// transport, protected rounding reloads and far-plane stores remain.
// Round 219: short mode/height/both/all limit role names 239 each; entry halfword declarations 239;
// readonly mode/height/both 239 each. Original restored.
// Round 166: Existing native state fields 239; shared width-first/height-first bounded dimensions
// 298/306; with native fields 298/306; native fields with reused signed pixel capacity 333; shared
// width/capacity without/with native fields 322/322. Original short mode/height, scalar
// observations and far-normal copy restored.
// Round 279: both category-admission predicates kept for publication and border, each
// with multiple consumers: bool [363,348]; byte [363,348]; short [383,393];
// long [373,388] (each pair late/entry zero border). Original body restored; state transport,
// rounding reloads and the missing frame word remain.
// Round 249: Existing native tag/direction/both field views 239 each;
// early border zero alone/with tag/direction/both 342 each, zero after mode
// with both views 297. Border forms recover frame 0x28 but regress; original
// short mode/height, observations, copies and protected call inputs restored.
// Round 109: the tag test as a one-case switch gives retail's `movsx eax; dec eax` and frees ECX
// but LTCG still passes the state in EAX, 246; mode as a bool-valued arm 239; mode through
// if/else 239; mode computed first 328; the inverse before the offset 333.
// Round 222: Existing native projection/opposite/near-normal vector setters, all seven
// subsets 252/255/264/239/252/255/264; all with both point setters 264. Frame
// 0x24/0x28 and state/rounding homes remain; complete original body restored.
// Round 174: entry tag category captured as short/long 239/239; complete raw sizing flags
// 237; short/long tag with raw flags 237/237; tag short/long with entry border zero
// 342/342; short tag, raw flags and zero 335. Two-count gains and exact-only tag copies
// restored; frame 0x24/0x28, state transport and protected rounding reloads remain.
// Round 72 (lane 8): the cause of the state transport is the tag test: ours compares the word
// against a constant 1 it shares with `mode = 1` (ECX), so state arrives in EAX and moves to EDI;
// retail loads the word with movsx and tests it with `dec eax`, which leaves ECX for the state
// record (the entry then matches retail but for the frame). Only the steering spelling
// `... - 1 == 0` gives that here (319, 1479 B; with an entry border zero 240/238), not kept.
// Also tried: the tag word in a named local 239; long mode 243; offset as a ternary 335; distance
// read before the aspect 240. Retail also passes width/height to 0x1ddd0 in ESI/EDI (ours: EAX
// and the stack; 0x1ddd0's other callers are in a contributor file).
// Round 191: distance field at every use with saved/lower-live/upper-live/both-live
// depth observations 330/323/330/324; with entry-owned border zero 267/268/267/268.
// All regress; original distance/depth snapshots and border restored.
// Round 280 (lane E, run 14): the overflow fix-up compares the height against the width
// and the height is rounded first, so the fix-up block matches retail instruction for
// instruction (cmp esi, edi; cdq; jle; idiv; the & ~63 masks). 230, kept.
// Round 289: On the retained height-first overflow graph, long-mode/long-height/short-width carrier subsets 1 through 7; positive word counterpart:
// [231, 250, 250, 274, 280, 268, 265, 274]. All executable source and temporary types restored.
// Round 299: pixel-size declaration at entry/before mode/before extent 230 each;
// each with coordinated pixel-size/mode names 230; coordinated names alone and
// diameter lexical rank 230. Original declarations, names and body restored.
// Round 491: complete mode producers zero-default/nested/exhaustive/two-default, short 232/229/226/280,
// long 203/200/197/286. Long exhaustive result retained at 197 plain, 1484/1479; every input, float tree
// and call tuple unchanged; mode/size homes and rounding reloads remain.
// Round 283: width-first rounding on the retained overflow graph, full-word mode/height
// and shared capacity subsets 0/1/2/3/4/6/7: 231/232/250/250/343/353/355; native short width 278.
// Original height-first producers, bounds, mode, capacity expressions and complete body restored.
// Round 279: Complete immediate scalar results for projection/near/far row families,
// seven nonempty subsets and all with both plane-distance results, 230 each. Original
// compound updates and entire body restored; mode/size homes and rounding reloads remain.
// Round 44 (lane 14): retail rounds the width (size / aspect) first into ESI and the height into EDI
// and passes them to 0x1ddd0 in ESI/EDI with the index in ECX; ours keeps 0x1ddd0's width on the stack
// (BLOCKED-BY 0x1ddd0). Width rounded first with the fix-up on the width 238; with long mode and height
// limit 250; with long mode only 239; border as 0.75 * width / maximum or width / maximum * 0.75 230
// each (every spelling compiles to the divide first; retail multiplies by 0.75 first). With 0x1ddd0 in
// retail's convention (not kept: 0x1ddd0 21 -> 24, its caller 0x2d140 637 -> 686): 226; width first
// 218; width first with long mode 189 (fast); with long mode and height limit 245; long height limit 240.
// Round 325: Entry declaration families for both dimension results, all integer/real limits and
// the actual point/normal workspaces, seven subsets and complete role identities, all eight
// 230 at 1487 bytes. Original declarations restored; flags/mode/sizing and rounding homes remain.
// Round 491: complete mode producers zero-default/nested/exhaustive/two-default, short 232/229/226/280,
// long 203/200/197/286. Long exhaustive result retained at 197 plain, 1484/1479; every input, float tree
// and call tuple unchanged; mode/size homes and rounding reloads remain.
// Round 283: width-first rounding on the retained overflow graph, full-word mode/height
// and shared capacity subsets 0/1/2/3/4/6/7: 231/232/250/250/343/353/355; native short width 278.
// Original height-first producers, bounds, mode, capacity expressions and complete body restored.
// Y499: retained long-mode graph, size/mode/both/extent/size-extent/all/bounds/aspect
// scalar role families 197 each; original names and body restored. Mode/size homes and protected rounding reloads remain.
// Round 516: Complete raw/bounded size producers on exhaustive long-mode graph;
// branch/conditional clamp, height/width-first rounding and native/full height-limit
// combinations. Mode/size homes and rounding reloads remain.
// Scores 197/197/196/196/245/245/245/245; original executable body restored.
// Round 72 (m3 lane 1; harness exact against the listing, masked aligned in brackets, base [58]): BLOCKED-BY 0x48e70: retail reloads size and aspect around the rounding calls because it does not see that callee's XMM use, which takes `inline` on
// its definition (machine 1's file, scratch copy only; the same reload pattern is in 0x184440). On that scratch copy [51]: long height limit, the border product in parentheses, `real raw = size;` with one ternary clamp [43]; plus the near plane's
// normal copied directly into the plane and the dot on the plane [11]; plus `__assume(near_distance >= 0.0f)` after the named near distance **[0], 9 differing instructions at retail's length**: distance and extent slots swapped, and the mode flags in EDX. Other near-point forms on it: read at
// each use [9], reference or tag struct [9], y, z, x statement order [6], origin first, swapped products, casts, const, earlier declaration [11], shared forced-inline point helper [36]. For the last 9: `__assume` on extent, distance, aspect, offset, inverse, the global, the half cone [0] (no change);
// six renamings of distance and extent [0] (no change); square helper, `extent = extent + ...`, `... + extent`, other product orders [0] (no change); named half cone or area, mode test without `~`, `== 1` or a switch for the tag test, swapped or moved declarations all [2]-[19], higher.
// Real `--fast` without the scratch `inline`, all 32 subsets of long height, border, raw clamp, direct normal, near at each use: base 174, raw clamp alone 174 (same code), near 178 (1489 bytes), border 180 (1491), long height 250, height with border 243, direct normal 255-337 (under 1465); none under 174, so nothing is kept. The known 0x1ddd0 match form leaves this at 174.
// Round 59 (m3 lane 15, fast, base 174; BLOCKED-BY 0x48e70 for the size/aspect reloads around the rounding calls, machine 1's file): sqrtf/tanf
// for the aspect, size root and tangent 180 (1491 B); `g_485a47 = (byte)mode` right after the mode is chosen 339 (1488 B); the three
// small-target tests as one inline predicate 380 (1514 B); `mode` declared first 174 (same code); the first plane's dot as dot3f(point,
// normal) 174. Retail's max_height is a full dword (`mov eax, [h]; imul eax, [w]`, `cvtsi2ss xmm0, [h]`), ours sign-extends a short.
// AC551: Complete immediate projection/near-point/far-point multiplication nodes in subsets
// 1/2/4/3/5/6/7, then the complete homogeneous projection on all three families:
// 174/180/174/180/174/180/180/180. NOT kept: no qualifying supported improvement; complete
// executable source restored. Mode-flag register and protected rounding-call reloads remain.
// DL268: Native sqrtf aspect/size, tanf cone, all root/tangent pairs and all three,
// then a double half-angle at its producer: 180/180/180/180/180/180/180/180. NOT kept:
// no supported improvement; original math and body restored, stacked score headings merged.
// Mode/size homes and the protected rounding-call reload boundary remain.
// DL270: Published far-normal dot control 343; native near/far scale-helper
// subsets, published dot pairs, complete graph, dead snapshot removal and complete
// projection/plane scale graph 174/343/174/343/174/343/343/343. NOT kept:
// ties or nonnative frame/short extent; original copies, normal consumers and body restored.
// M396: Actual mode/width-limit/height-limit enum domains, subsets 1/2/4/3/5/6/7,
// 174/174/250/174/250/250/250; complete immutable limit graph 250. NOT kept:
// ties/regressions; original body restored. Mode/size homes and rounding reloads remain.
// M402: Complete reciprocal/depth-scale/offset result arms, seven subsets, then
// complete fallback-first reciprocal: 174/174/323/174/323/323/323/323. NOT kept:
// offset default moves after its branch; original scalar results and whole body restored.
// Round 82 (m3 lane 10, fast, control 174, aligned 89): `size` renamed `dimension` or `buffer_size`, `mode`
// renamed `technique`, `extent` renamed `radius` 174 each (identical: retail keeps the clamped size in the
// lowest slot below the mode, ours the mode lowest, and names move no slot here); `maximum` written as
// `(real)max_width` at each use 179 (1490 bytes, aligned 86); border stores [13] before [12] 178; the first
// plane's `d` scaled before its normal 178; the four g_51f3c8 clears before the mode byte store 172 (two
// points, not kept), with the mode byte after function_1cf50 178, with the clears in reverse order 172. The
// 0x1ddd0 call now matches retail (width/height in ESI/EDI, 0x1ddd0 matched). Still BLOCKED-BY 0x48e70
// (machine 1's file): retail spills the clamped size across its calls, which sets the frame slots.
// Round 98 (m3 lane 16, fast, agrees with the plain 174; aligned count in brackets, control 174 [70]): the tag test as a plain
// `switch` with one case or as `== 1` 336/336 [73]/[77] (the state arrives in EAX and moves to EDI, the tag takes ECX); the
// flags through an inline accessor taking the group index, returning the flags or the group 174/174 (same code). With the
// switch, all 24 orders of border, aspect, distance and offset ahead of it 334 to 336; the offset and switch first 341;
// the selector in a short or long local 336/336; the offset as a ternary or an if/else 336/336; a switch with a default
// 336; a `(long)` selector with `== 1` 336; the direction reference (and the origin's) declared at the top 333. Only an
// order with one of the two state reads after the switch keeps the state in ECX: aspect after it 176 [63]; distance
// after it 171 [61], and then the mode flags load into EAX as retail's do (not kept: three points, by a declaration
// moved by score; the distance's load then sits after the branch where retail has it ahead). On that form: a long
// height limit 240 [59]; the near plane's normal assigned straight into the plane with the dot on the plane 338 [95];
// both 249 [30] (1463 bytes): the plane blocks, both limits and every register are then retail's, and the 30 left are
// the distance's load and the size, which retail keeps in the frame's lowest slot and reloads around the two rounding
// calls (BLOCKED-BY 0x48e70). The same two forms on this body 255 [32], on the plain switch 219 [41], with the aspect
// after the switch 254 [32]; the first plane's dot on the local normal 202 [117]. Nothing kept: every count but 171
// is higher. Next, once 0x48e70's definition is `inline`: start from the switch with the long limit and the direct normal.
// MiniMax E (11-10): the parameter layout is retail's, confirmed from the compiled prologue, which matches
// retail opcode for opcode: `fld dword ptr [ecx + 8]` for the aspect, `mov edi, [esp + 0x34]` for
// the tag and the matrix read through EBX. So ECX is the state, EBX the matrix and [E+4] the tag in both, and
// nothing here is blocked by the declaration. Most of the 174 is the reduced image's relocated globals (ours
// 0x4efb28 against retail 0x4c9798).
// MiniMax E (11-10): no lower score (174). A 20-minute permuter (107 tries) found one improving form, a
// `volatile short` store to g_51f3c8[1][2], which is a banned form and was reverted; the same run's dot3f
// argument swap is byte-neutral here (174 with and without) and was reverted too. What is left is the mode
// flag's register (retail keeps g_4c1a80 in EAX and shifts it there, ours in EDX) and the mode/extent homes
// (+0xc/+0x14 in retail, +8/+0x10 in ours); the EAX form needs the distance local declared after the switch,
// a declaration moved by score, which the round above records as not kept. Nothing kept.
// MiniMax R (11-10): no new form, no lower score (174): the mode flag stays in EDX in all 16 expression forms and 5 position variants tried, where retail keeps it in EAX; the reduced image also forces the global address fields, which are most of the 174.
// Round 109 (m3 lane 12, fast; 174): the flag test through a file-local forceinline predicate returning the bool 174
// (same code); the distance read after the tag test on this if form 333 (1488 B, the state leaves ECX); the far plane's
// normal copied straight into the plane with the dot on the direction 339 (1459 B); the direction and origin read through
// the matrix at each use 331 (1491 B); the border as `width / maximum * 0.75f` 174 (same code: both spellings divide
// first, retail multiplies first). Most of the 174 is one byte of drift: retail's `mov eax, [flags]` is the 5-byte form
// and ours `mov edx, [flags]` the 6-byte one, so every later address field sits one byte off and counts.
// MiniMax C (11-14): no new form, no lower score (174); the mode flag still loads into edx where retail
// keeps it in eax, and that one byte of drift offsets every later address field; a 300-second permuter
// run (3 tries) found no better form.
// MiniMax I (11-14): no new form, no lower score (174): the mode bit still loads the flags into edx where retail uses
// eax, so that load is a byte longer and every later address drifts, and the mode and the size still take the frame's
// slots in the other order.
// m3 lane 11 r102 (fast, 0x1ddd0 MATCH each time; still BLOCKED-BY 0x48e70, machine 1's file this round): one named bool
// for the small-target test at its three uses 333 (1489 B); the size clamp with the upper bound tested first 248 (1479 B,
// retail's length, but the clamp then stays in XMM where retail stores it to the frame and reloads it around the rounding
// calls); both limits from one if/else 346 (1458 B); the clamp as two independent ifs 258 (1484 B); the direction reference
// declared ahead of the first plane rows and used there too 326 (1483 B). Same code: `maximum` declared ahead of the limits,
// the two rounding results named before their 64-alignment.
// b7E (11-17) walk against retail, fast build on r829 (174, 1486 B vs 1479; no source change, so no other function
// moves): no logic, field, condition, loop or constant difference found; walked block by block. Fields and offsets:
// aspect state+8 (0x48ee3), distance state+0x64 (0x48eeb), offset state+0x28 under tag word +0x8e == 1
// (0x48ef6-0x48f13), extent state+4 and cone state+0xc (0x48ff4-0x4901c), tag+0x14 for mode 1 (0x48fdd), tag+0x10 for
// the size, tag+0x2c/+0x30 for the near plane, direction matrix+0x28 and origin matrix+0 (ebp = ebx+0x28), all as the
// draft. Constants read from retail and equal: 1.0, 0.5, -FLT_MAX (distance 0 fallback), 1/3, 0.125, 128, 16777215,
// 0.75, 0.01, 100, -100 and 1000. Order and rounding: aspect rounds to float at 0x48f0d, the extent stays on the x87
// stack unrounded to 0x4901c (ours compiles the same), the size rounds at 0x490a7 and the maximum at 0x49071, then
// width = size / aspect is rounded first and height = size * aspect second, the fix-up compares the width with the
// height (0x4912e) and divides by the other side, the border is width * 0.75 / maximum (0x49230-0x49238) and both
// planes' dot sums run k, then j, then i, all as ours. The callers pass the second argument in ECX (state) and the
// first in EBX (matrix) at 0x3129a and 0x32905, the tag on the stack, so the parameter order is retail's. Two things
// retail shows that the source keeps for a reason: the border's zero is stored to its frame slot at entry (0x48efe,
// read back at 0x49240) and the offset's zero is copied to xmm3 before the tag test (0x48f0a) and overwritten at
// 0x48f13, so `border = 0.0f` and `offset = 0.0f` ahead of their tests are retail's own shape, not a steering value; as
// ternaries with no earlier zero they score offset 323, border 320 and both 187 (1479 B, but a 0x24 frame against
// retail's 0x28), not kept. The one real type difference: retail's maximum height is a full dword (0x49116, 0x49194),
// ours a short; both hold only 128 or 512, so it changes no behaviour, and the long form scores 250, so it stays a
// short (a type change that only raises the score). No include, helper or double added; the parameter conventions of
// 0x48ee0 and its callees are unchanged.
// M405: Source flags/bit sampled before projection slots 0/1/2/4.
// Scores 174/174/174/174/174/174/174/174. NOT kept: ties or regressions; original body restored.
// MiniMax D (11-17): no new form, no lower score (174 in both images); retail's frame homes (size, mode, maximum and
// extent one slot further down than ours), the mode flag's register (EAX there, EDX here) and the near plane's dot
// product (retail reads the published normal back) still differ, and the permuter found nothing in 300 s.
// m3 lane 7 r178 (fast; control 174, of which 81 lines are real and the rest only a relocated address): nothing kept, body unchanged.
// HELD (needs machine 1's OK): `inline` on 0x48e70's definition in src/unknown_02b400.cpp, measured in the real linker for the first
// time (a diagnostic, restored after each trial; full diff with the body below in build/r178/held-48ee0.patch). With it 0x48e70 still
// matches, this body is 175 (1496 B) with retail's reloads around both rounding calls and the size in the frame's lowest slot, and
// the only other caller 0x184440 reloads its scale and both clamp constants after each call as retail does (0x184f0d, 0x184f68;
// positional 965 -> 1014, aligned with addresses masked 710 -> 699). On that diagnostic: long height limit, border product in
// parentheses, `raw` with one nested ternary clamp and the near normal straight into the plane with the dot on the plane 148 at
// retail's 1479 B; that with the near distance read at each use 130 (plain 130; aligned 16, the held form); with lane 1's
// `__assume` on the named near distance instead 102 = 9 real lines: the flags in EDX (4) and the distance/extent slots swapped (5).
// Tag test on the 102 form: a one-case switch, a switch with a default, a named long selector, `== 1`, `(long)x == 1`, an enum
// compare, an enum switch, `== (short)1`, `(word)x == 1` 327 each (the named long selector with `== 1` 314): every compare of the
// word with the literal 1 loads the flags into EAX as retail does but blocks ECX (`== 1` shows `mov ecx, 1; cmp [tag + 0x8e], cx`
// and stores the mode from ECX), so the state arrives in EAX and moves to EDI; the diagnostic `case 5` gives state ECX, tag EDI and
// flags EAX at once. Subtract spellings (`- 1 == 0`, `!(x - 1)`, a switch on `x - 1` with case 0, a ternary, an empty then-arm, a
// long accessor) 102 each: state ECX, flags EDX. `long type = x - 1; if (!type)` 321, `if (--type == 0)` 321, `x >= 1 && x <= 1`
// 327, `x > 0 && x < 2` 343, `(dword)(x - 1) < 1` 334, a short accessor with `- 1 == 0` 330.
// With the switch: depth-bound reads through a second pointer 327 (same code); far distance named 327; near distance named ahead
// of the scale 339, both named 339; the mode's middle value changed to 3 (diagnostic) 327; the three limit tests as mask tests
// (diagnostic) 307, with the mode flag test too 323, with the mode value too 323 (the state then arrives in EDX, ECX stays
// blocked); short mode 244; parameters declared (tag, matrix, state) or (matrix, tag, state) with both callers 327 each; the member
// form with the state as `this` 327 (with the subtract test 104).
// Slots on the 102 form (retail gives the upper of the two reused limit slots to the distance, ours to the extent): limits renamed
// 102, distance renamed 102, extent renamed 102, height limit declared ahead of the width limit 102, extent declared ahead of the
// distance 102, `x + extent` 102, distance ahead of the aspect 104, extent as one ternary sum 329, extent copied into a second
// variable ahead of the limits 102 (same code), the raw size through an inline helper taking the extent by value 102 (same code),
// limits, maximum and clamp through one inline helper with reference outputs 441 (1317 B). On the inline-only form: long height
// limit 255 (it alone sets the two limit slots), border parentheses 180, raw clamp 244, direct near normal 338, long limit with the
// raw clamp 157. Accessors between the tag test and the flags on the 102 form: forward vector accessor for the rows, group pointer
// accessor, group flags accessor, bool mode-off predicate, state offset accessor 102 each (same code); a negated mode-on predicate 290.
// Left under the held change: a source form for the named near distance (retail loads the three direction components and
// multiplies each by the distance in XMM0, as the first plane does with its constant), the flags' register and that slot order.
// M419: shared first sizing bit 180; sampled sizing word and first bit 180; separate size-limit branches 180;
// first bit with dword height limit 243; reused pixel cap before height alignment 323, with dword height 351;
// pixel cap between rounding calls 323; cap with separate width alignment 323.
// NOT kept: every form regressed. Mode flag register, mode and size homes, and rounding reloads still differ.
// M3 lane 4 r218 (fast with 0x48e70/0x1cf50, both matched; control 174, aligned 70, masked 36): the border expression is
// reassociated here (divide, then 0.75) where retail multiplies first: `0.75f * (real)width / maximum`, `0.75f / maximum *
// (real)width` and `(real)width / maximum * 0.75f` 174 each (same code); `(real)width * (0.75f / maximum)` 232 (1495 B);
// the product and the divide as two statements 180 (1491 B, retail's mul-then-div, aligned 63, masked 31), with the
// width converted first 180. On base / on that form, the second plane set from the direction with the dot through the
// plane, the direction, or the read-back normal: 343/339/343 and 337/329/337 (state leaves ECX). Body unchanged.
// m3 lane 9 r145 (fast with 0x48e70 and 0x1cf50, both matched; control 174, 105 rows with addresses masked): retail reads the size and
// the aspect back from their homes after each 0x48e70 call (our build keeps both in XMM registers across it: the link-time code
// generator knows 0x48e70 leaves them alone), and its clamp stores the size to its home in both arms. On this body: the height
// limit as a long (retail's dword load at the product) 250 (217 masked: the limit slots move); the clamp as one nested ternary 174
// (same code); both 250; the clamp through a reference-bound `real &` to the size 180 (1491 bytes); the mode as one ternary chain
// 174 (same code). BLOCKED-BY 0x48e70's link-time register summary (held `inline` on its definition, machine 1's file).
// M3 lane 1 r129 (fast with 0x48e70, 0x1cf50 and 0x1ddd0, all matched, and 0x184440 965 throughout; control 174, aligned
// 70/68 = unmatched instructions ours/retail, masked 36/34; body unchanged). Retail's second plane copies the direction
// straight into the plane, reads the three normal components back from it for the dot and keeps them in XMM3/XMM4/XMM6
// for the scale products, with the point's three direction components loaded into registers first (y, z, then x).
// Re-measured in this tree: the direction straight into the plane with the dot through the plane 343 (1458 B, frame
// and entry change at +0x2), the same keeping the normal local 343 (same code), the dot through the direction 339
// (1459 B); new: the first plane's dot through the local normal instead of the plane 213 (retail's 1479 B, aligned
// 123/122); the second point's rows in retail's y, z, x order 178 (1489 B, aligned 66/63); the normal copied first and
// the point's rows read from it 337 (1469 B, entry changes at +0x2); the rows written origin first 174 (same code).
// Still BLOCKED-BY 0x48e70's link-time register summary (machine 1's file): with our build keeping the size
// and the aspect in XMM registers across its two calls, the true second-plane form moves the parameters' registers.
// M3 lane 3 r275 (fast with 0x48e70/0x1ddd0/0x1cf50 MATCH; control 174): the border written `w / maximum * 0.75f` and
// `0.75f * w / maximum` 174/174 (same code: the compiler divides first either way); `(real)((real)w * 0.75f) / maximum`
// 180 (1491 B): retail's multiply-then-divide, and the second point's direction rows then load into xmm2/xmm3/xmm4
// as retail's do, but the second plane's tail grows; that with the second plane's dot through the plane 337 (1463 B,
// entry changes at +0x2); the near distance named ahead of the depth scale and used in it 189 (1484 B).
// M3 lane 1 r132 (fast with 0x48e70 MATCH; control 174): retail's clamp compares the upper bound on both paths (the
// lower arm jumps to the comiss) and stores the size back in both of its arms, so it is two separate bounds on a size
// held in memory; written as two ifs (no else) 258 (1484 B: the size still stays in XMM0, BLOCKED-BY 0x48e70); with the
// border product in parentheses as well 265; the border product in parentheses alone 180 (1491 B: the multiply then
// comes first, as retail); that with the height limit as a long (retail's dword) 243 (1481 B); the mode as one nested
// ternary 174 (same code).
// M3 lane 11 r133 (fast; control 174, aligned 89, register-masked 77; body unchanged). The fixed-size test named once as a
// bool for both limits and the later branch 333 (1489 B, the entry changes at +0x2); that with the height limit as a long
// 295 (1461 B); both limits set in one if/else 346 (1458 B); the two rounded sizes as a call statement and a rounding
// statement each 174, with both calls ahead of both roundings 174 (same code each); the border test as `mode != 0` 175.
// Frame reading (two pushes down): retail has the size at +8, the mode at +0xc, the converted width limit at +0x10 and the
// extent, later the width limit, at +0x14; ours has the mode, the converted limit and the extent one cell lower each and the
// size at +0x14, because retail's size lives in memory across the two 0x48e70 calls and ours in XMM0. Still BLOCKED-BY
// 0x48e70 (machine 1's file).
// M3 lane 14 r128 (fast with 0x48e70 and 0x1ddd0, both MATCH): the border as `0.75f * (real)width / maximum` 174,
// `(real)width / maximum * 0.75f` 174, `0.75f * width / maximum` 174 (all the same divide-then-multiply code); the border
// scaled in one statement and divided in the next 227 (1489 B); the mode defaulted to 0 at its declaration with the two
// set arms 180. Still BLOCKED-BY 0x48e70 (its file is machine 1's again this round).
// M3 lane 16 r157 (fast with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 174, aligned 70, masked 33; body unchanged).
// Screened without touching 0x48e70's file: as a diagnostic the two rounding calls went to an undefined stand-in declared
// in this file (the reduced link leaves it unresolved, so this caller treats it as opaque; restored after every trial).
// Stand-in alone 181 (1501 B, aligned 50). With lane 7 r178's held forms (long height limit, the raw size and one nested
// ternary clamp, the border product in parentheses) and the near distance read at each use with the second plane's normal
// copied straight in and its dot taken on the plane 128 (1479 B, aligned 17, masked 7: that round's 130). With the near
// distance kept in its named local instead (those forms, the second plane straight in, the dot on the plane) 100 at
// 1481 B, aligned 9, masked 0: only the flags in EDX for retail's EAX (4 instructions) and the distance and extent homes
// exchanged (5), the state lane 7 reached with an `__assume`; with the real callee defined inline that round measured the
// same forms at 148, so the near products' operand order moves with the symbol count. On the 100 form: the products
// written near distance first 100 (same code); the inverse read from the state field instead of the distance local at
// both uses, at the quotient only, at the test only 335/328/335 (the entry reloads the field); 1/2/3 redundant paren
// pairs in the first block 100/146/100 (two pairs: 1479 B, but the later planes' registers move and the flags and homes
// stay). Slot reading on that form: retail shares the extent's home with the width limit and the distance's with the
// height limit, ours the other way round. Still BLOCKED-BY 0x48e70 (machine 1's file; lane 7 r178's held patch).
// Mode bit as unsigned or signed storage with Boolean, zero comparison, positive arm,
// or Boolean tag result 302/299/190/299 and 299/299/307/299. NOT kept: the EAX forms
// use an early high-byte test, and the remaining forms keep the EDX load.
// M3 lane 3 r283 (fast, control 174; body unchanged): the mode declared at the top with the border 174 (same code); the
// two limits' product named once and used three times 174 (same code); the depth and w constants stored once after the
// if/else instead of in both arms 254 (1443 B); near and far distances named ahead of the scale 189 (1484 B); the four
// texture-slot clears as one memset 173 (only the mode byte's store moves among the clears; one point, not kept).
// Still BLOCKED-BY 0x48e70 (machine 1's file).
// M3 lane 15 r119 (control 174 fast and plain; the reduced image builds the far-plane point block differently for this
// function, so a gain needs the plain check): the distance test as `0.0f != distance` 175; the border's product kept
// ahead of the divide by a cast on the product 180 (1491 B, plain: retail's multiply-then-divide, but the far-plane point
// loads then reorder); the half-angle test, the second mode test and the two clamp tests with the constant on the left
// 174 each.
// Mode-bit or full flag-word reads before projection stores 0/1/4/7: 174/174/174/174 in each form.
// NOT kept: these observations leave the score, length and EDX load unchanged.
// M3 lane 5 r224 (h2m fast with 0x48e70 and 0x1cf50, both matched; control 174; still BLOCKED-BY 0x48e70 for the homes and
// reloads): aimed at the flags register (EDX for retail's EAX): the mode chain ahead of the first plane's stores 326 (1479 B,
// entry changes at +0x2); the inverse by if/else 174 (same code); the mode test as `!((flags >> 10) & 1)` 299 (1485 B);
// `long mode = 2;` with the other two values from a ternary under the negated flag test 291 (1484 B); the offset block
// read ahead of the distance 333 (1488 B).
// M3 lane 13 r137 (h2m fast; control 174): the height limit as a long with the size clamp as two separate ifs 251
// (1484 B); the mode byte stored right after the mode chain 339 (1488 B); the float width limit declared ahead of the
// height limit 253 (1484 B); the border as a conditional at its assignment 320 (1479 B, entry changes at +0x2); the
// offset as a conditional initialiser 323 (1488 B). Still BLOCKED-BY 0x48e70 (machine 1's file): retail keeps the
// size and aspect in memory across its two calls.
// M3 lane 5 r229 (h2m fast with 0x48e70/0x1cf50/0x1ddd0, all MATCH; control 174; still BLOCKED-BY 0x48e70): the mode-1
// tag test as `!*(short const *)(tag + 0x14)` 174; the overflow product written `height * width` 174 (same code each);
// the overflow test as `max_width * max_height < width * height` 176; `real border = 0.0f;` declared just ahead of its
// `mode > 0` test 316 (1479 B: the entry's zero store moves); the width limit's test without the `(bool)` casts 278
// (1479 B: the state then arrives in EDX).
// M3 lane 16 r170 (h2m fast with 0x48e70, 0x1cf50, 0x1ddd0, all MATCH; control 174): the offset as one conditional
// expression at its declaration 323 (1488 B, first +0x2a); the mode defaulted to 0 at its declaration with the two set arms
// 180 (re-measured); the forward vector at matrix+0x28 named once for the first block's seven reads 321 (1479 B, the entry
// changes at +0x2); the render flags word read once into a `dword` for the two limits 180 (1491 B); the upper clamp as a
// conditional expression in the else arm 174 (same code). Still BLOCKED-BY 0x48e70.
// M3 lane 1 r159 (H2M_FAST with 0x48e70 and 0x1cf50, both MATCH; control 174): the mode test as a mask (`!(g_4c1a80 &
// 0x400)`) 299 (1485 B); the offset test as `== 1` 336 (1491 B); the mode's else arm as one boolean assignment 174 (same
// code); `maximum` converted ahead of the height limit 253 (1484 B); the size's first term named for the product 174 (same
// code). Still BLOCKED-BY 0x48e70 (its file is on this round's avoid list). Body unchanged.
// M3 lane 11 r163 (H2M_FAST with 0x48e70 and 0x1cf50, both MATCH; control 174; body unchanged; still BLOCKED-BY 0x48e70,
// whose file is on this round's avoid list). Lane 16 r157's diagnostic base rebuilt (the two rounding calls to an
// undefined stand-in, the long height limit, the raw size with one nested conditional clamp, the border product in
// parentheses, the second plane's normal copied straight in with its dot on the plane) 100 at 1481 B, aligned 9: the
// flags word in EDX for retail's EAX and the distance and extent homes exchanged. Reading of the flags register: the
// flags word and the tag word are scratch temporaries, handed out by a cursor that rotates EAX, ECX, EDX; the tag word
// takes EAX and leaves the cursor on ECX, which the state pointer holds, so the flags word gets EDX. Retail's EAX needs
// one more integer scratch temporary between the two (or the tag word coloured as a variable). On that base: the offset
// read through a pointer local 100 (same code); through a file-local inline accessor returning a reference 100 (same
// code); the inverse through a file-local inline function taking the distance by reference 100 (same code): pointer
// temporaries fold away before the scratch registers are handed out. The tag test as a one-case switch 315 (1479 B,
// first +0x3), as `== 1` 315 (the state then arrives in EAX, as listed above). The extent renamed `breadth` or
// `a_extent`, the distance renamed `range` or `z_distance` 100 each (same code: the two homes do not follow the names).
// M3 lane 12 r185 (h2m fast with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 174; body unchanged; still BLOCKED-BY
// 0x48e70, whose file is on this round's avoid list). Aimed at the flags word's register (EDX for retail's EAX), each
// the same code, 174: the flags global read into a named dword ahead of the mode chain; the shifted flags named; the
// negated bit named as a bool ahead of the chain; the bit test written `!= 0` without the bool cast; the tag word read
// into a named long ahead of its test; the same as a short. Reading of the scratch registers (handed out in code order
// from a cursor that steps EAX, ECX, EDX and skips a busy one): the tag word takes EAX and leaves the cursor on ECX,
// the state pointer holds ECX, so the flags word gets EDX and the cursor returns to EAX for the size-limit bits, which
// already sit where retail has them. Retail has the tag word, the flags word and the first size-limit bit all in EAX,
// which needs the cursor back on EAX twice: one more integer temporary ahead of the flags word and one more ahead of
// the size-limit bits, or neither the tag word nor the flags word taken from the cursor. Named locals fold away before
// the scratch registers are handed out, so none of the six forms adds one.
// Stage both rounding operands before either call, width-first or height-first,
// with direct alignment, separate height alignment, delayed width alignment, or
// both delayed, 174 each. NOT kept: the EDX load and size/aspect homes agree with
// the opening body.
// Initial direction captured once 378 or per row 399; whole scaled/negated/both row values 185/183/190;
// scale/negate/both helper results before publication 323/321/323. The row values retain the 0x28 frame. The EDX
// flag load and held rounding reloads remain.
// M3 lane 12 r187 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 174, aligned unmatched rows [exact,
// stack masked, registers masked] 70/55/36; body unchanged; still BLOCKED-BY 0x48e70, whose file is on this round's
// avoid list). Same code, 174 each: the aspect's root, the cone's tangent, the size's root, all three, the border's
// width and the maximum written without their `(real)` casts; the extent's sum with the cone term first. Reading of the
// flags register: the tag word's temporary takes EAX from the scratch cycle and leaves its cursor on ECX, which the
// state holds, so the flags word gets EDX; retail's flags word in EAX means its tag word did not come from that cycle,
// as a switch selector does not. The tag test as a one-case switch (on the short, or on a `(long)` cast of it) 336
// (1491 B) [73/58/37]: the flags word is then in EAX as retail's, but the tag is coloured ECX and the state EDI (it
// arrives in EAX), where retail has the state in ECX and the tag in EDI from the entry. Next, once 0x48e70 is
// `inline`: the switch with a form that ranks the tag above the state for the saved register.
// M3 lane 16 r189 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 174; 0x48e70's file is open this round,
// but `inline` on its definition stays held). The allocator reading of the scratch cycle: the tag word's temporary takes
// EAX and leaves the cursor on ECX (the state), so the flags word takes EDX. Forms: one direction reference declared after
// the inverse for every direction read 326 (1483 B, first +0x2); the mode started at 0 with the else arm dropped 180; the
// mode test as `!(bool)((flags >> 10) & 1)` 302 (1489 B); the mode's tag test as `!*(short const *)(tag + 0x14)` 174
// (same code); the border as one conditional initialiser at its use 320 (1479 B, first +0x2). Still BLOCKED-BY 0x48e70.
// M3 lane 5 r252 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 174; still BLOCKED-BY 0x48e70, whose
// file is on this round's avoid list): the inverse preset to the negative limit and set under `distance != 0.0f` 315
// (1484 B, first +0x38); the aspect's root taken just ahead of the two rounding calls 328 (1479 B, first +0x2); the two
// constant stores after the size block's if/else instead of in each arm 254 (1443 B); the first plane's dot taken on
// `normal` as the second plane's is 213 (1479 B, later blocks shifted); the origin reference declared ahead of the
// direction reference 174 (same code). Reading: retail calls 0x48e70 from four sites only (here twice and 0x184440
// twice, no address taken) and reloads the size and the aspect after each call, while this build keeps both in XMM
// registers across the calls because the link sees 0x48e70's integer-only body; retail's link did not, as if 0x48e70
// were built outside the link-time code generation (a lead for 0x48e70's own file). Body unchanged.
// M3 lane 14 r163 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 174): 0x48e70's marker given the
// standard word (it matches either way) 174, 0x184440 965 (same code: an escaped address leaves the callers' register
// assumption as it was); 0x48e70's file without /arch:SSE (diagnostic) 174; the rounded width and height aligned in a
// second statement each 174; the size clamp as one conditional expression 174; the inverse as an if/else 174 (all the
// same code); the small-target test named once for its three sites 333 (1489 B). Still BLOCKED-BY 0x48e70.
// Capturing border eligibility after mode selection, before rounding, or at publication scored
// 360, 351 and 264. Computing the border after the dimension fit scored 238. Clearing stages
// by index scored 180, by chained assignment 174, and by an advancing texture pointer 173.
// A provisional mode 1 scored 174, using the tag comparison as the mode 285, and writing
// the border constants in separate mode arms 340. The rounding calls still keep the size live.
// M3 lane 3 r331 (fast; control 174, aligned 89): the far plane's dot taken on the stored plane normal 343 (frame and
// register parameters change: state arrives in EAX and the matrix on the stack); the far normal copied straight from
// the direction 343 (same); the near normal through vector_products.h's vector3f_negate_ab 174 (same code); both
// planes through src/unknown_17d9a0.cpp's plane-through-point helper (copied in for the trial) 343; the size clamp as
// two separate tests 258; the height limit a long (retail's dword slot and cvtsi2ss from it) 250 (aligned 80). The
// flags load is the ninth scratch temporary: it meets ECX busy with the rotation cursor there and takes EDX, where
// retail's cursor stood at EAX. Still BLOCKED-BY 0x48e70 for the size reloads and homes. Body unchanged.
// M3 lane 3 r334 (fast with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 172): the first plane's normal through
// normalize3d.h's vector3f_scale 322 (1479 B, first +0x2: the entry convention moves); that with the second row through
// vector_products.h's vector3f_negate_ab 326 (1484 B); the second row through vector3f_negate_ab alone 327 (1484 B); the
// second row stored ahead of the first row's distance term 183; the mode declared at the top beside the border 172
// (same code). Body unchanged; still BLOCKED-BY 0x48e70 (its file is on this round's avoid list).
// M3 lane 2 r177 (H2M_FAST; control 172): one to three unread parameters more, at the front, between the
// pointers or at the end (diagnostic for the parameter numbering behind operand order) 172 each (same code); the
// mode defaulted to 0 ahead of its two tests 178; the inverse defaulted to the negative maximum and set under the
// distance test 313 (1481 B); the negated direction rows as unary minus 172 (same code); mode, size and extent
// renamed to sort elsewhere 172 each (same homes). Still BLOCKED-BY 0x48e70 (its file is on this round's avoid list).
// As a member of a record standing for the state, with the state as `this` (diagnostic) 172 (same code).
// M3 lane 3 r338 (fast screen; control 172; still BLOCKED-BY 0x48e70, whose file is on this round's avoid list). Reading:
// the distance test's `ucomiss`/`lahf` uses AH between the tag word (EAX) and the flags load in both builds, so the
// flags register is decided by the scratch cursor, not by that test. Forms: the far plane's scale computed ahead of the
// first plane block 222 (1489 B); the two planes through their own pointers (no reused `plane`) 172 (same code); both
// limits set by one if over the 512 defaults 336 (1463 B, the entry changes at +0x3); the four stage clears as a loop
// 180 (1491 B); the limits' product named once as a capacity for the test and both quotients 172 (same code). Body
// unchanged.
// M3 lane 1 r196 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 172; 0x48e70's file is on this round's
// avoid list, still BLOCKED-BY 0x48e70): `inline` on this file's own declaration of 0x48e70 (diagnostic) 172 (same code:
// the caller still keeps size and aspect in XMM0/XMM1 across both calls, where retail keeps them in memory); the mode as
// one nested conditional expression 172 (same code); the mode started at 2 with the other two cases nested under the
// negated flag test 289; the inverse as an if/else 172 (same code); the reduced-size test held in a bool for both limits
// 335 (1487 B); the size clamp as two separate ifs 256. Body unchanged.
// M3 lane 6 r278 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 172). Lane 7 r178's held body forms
// (long height limit, raw size with one nested conditional clamp, border product in parentheses, near distance at
// each use, second normal straight into the plane with the dot on the plane) re-measured on today's body: with
// `inline` on 0x48e70's definition (diagnostic, restored) 143 at 1488 B; without it 247 (1472 B). Read: retail
// loads the near distance once into XMM0 and keeps the three direction components in registers for the point,
// then reads the stored normal back for the dot (k, j, i) and scales the read-back registers (normal first). On
// that body, with/without the inline: the near distance named and the dot taken on the direction 138 (1472 B) /
// 264; the near point through vector_products.h's vector3f_add_scaled 164 / 248; the mode test as
// `!(bool)((flags >> 10) & 1)` 292 / 288; the second d as `-(d * scale)` 143 / 247 (same code). On this body: the
// second plane's normal and dot taken straight from the direction (no normal copy) 342 (1456 B, first +0x2). The
// first 16 forced decisions of a forced-ranking search on this body found nothing under 172. Still BLOCKED-BY
// 0x48e70. Body unchanged.
// M3 lane 2 r188 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 172; still BLOCKED-BY 0x48e70, whose
// file is on this round's avoid list). Aimed at the scratch cursor (the tag word is its first integer temporary, EAX,
// and leaves it on ECX; the flags word is its next one and takes EDX): the tag word assigned to a declared local inside
// its test 172; the flags word assigned to a declared local inside the bit test 172; both 172 (same code each: the
// unread locals fold away); the bit test as `((flags >> 10) & 1) == 0` 299 (1482 B); the distance read after the
// offset test 330 (1485 B, the entry convention moves). Body unchanged.
// M3 lane 16 r231 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 172; 0x48e70 is machine 3's and its
// file was open this round). LEAD (match-only, restored): `inline` on 0x48e70's definition alone 173 (1493 B: the size
// and aspect are then read back from their homes after each rounding call, as retail); with lane 7 r178's held forms
// (long height limit, the raw size and one nested conditional clamp, the border product in parentheses, the near
// distance read at each use, the second normal straight into the plane with the dot on the plane) 143 (1488 B: the
// clamp, both rounding calls and the limits' product are then retail's instruction for instruction); that with the near
// distance in its named local 164 (1482 B: the first plane's rows take retail's load-first shape but one XMM register
// higher, the 1.0 constant in XMM2 where retail keeps XMM6). Left on the 143 form: the flags in EDX (4 rows), the
// distance and extent homes exchanged (5 rows) and the second plane's rows. Frame reading on the 143 form: locals pack
// by reference count, so the extent (3 references: its store, the tangent arm's add, the other arm's load) goes ahead of
// the distance (2) and joins the newest free slot, the height limit's; retail's pairing (extent with the width limit,
// distance with the height limit) needs the extent packed ahead of the height limit (4 references) or the distance ahead
// of the extent, which no form here gives with retail's instructions. On the 143 form: the distance declared const and
// the tangent sum written tangent-first leave the frame as it is; the height limit computed ahead of the width limit 345
// (1493 B, the entry changes at +0x2); the fixed-size arm converting the width limit for its first constant 349 (1501 B).
// A forced-ranking search on the 143 form (20 builds): nothing below 143, and no single decision moves the flags to
// EAX. Body unchanged.
// M3 lane 16 r233 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 172; body unchanged). The tag test
// as a one-case switch re-measured 335 (1488 B). Allocator reading of it (own words): the selector becomes a coloured
// value of the entry block (EAX), not a scratch pick, so the flags word finds the scratch cursor still on EAX, as
// retail. The price is the entry block's count of referenced values, 3 (the three parameters) to 4: a reference there
// is worth twice that count, so the state's two references gain 4 and the tag's one gains 2, and the state ranks -2
// against the tag's entry piece at -4 (the if form: -6 each, the tag taking the tie). Whichever of the two is ranked
// first takes EDI and the other ECX. A forced-ranking run that puts the state just under the tag on the switch form
// gives 155 with the first 0xe6 bytes retail's (entry, rows, flags in EAX); left there are the mode and extent homes,
// the clamp and the reloads round the two rounding calls (BLOCKED-BY 0x48e70). So the switch needs two points for the
// tag (or off the state) from the blocks between the entry and the size expression, where a block costs each live
// value the number of values it references: the state pays for the mode's three stores and the limit blocks' flag
// copies in the first pass, the tag's piece (ranked a pass later) no longer does. Forms on the switch, with the
// state/tag ranks read from the allocator: a default arm zeroing the offset 335; an empty default 335; the mode as
// one conditional expression (-2/-4) 335; the tag half nested under the scale test (-1/-2) 340; the else arm as one
// conditional expression (-2/-4) 335; the mode preset to 2 with the rest under the negated flag test (-2/-3) 216
// (1486 B, the roles still exchanged); a three-step else chain (-1/-2) 340; the negated flag test first (-2/-4) 334
// (1490 B); the else arm presetting 0 (-2/-3) 335; the mode preset to 0 (-1/-3) 335; the inverse as an if/else
// (-2/-4) 335; the distance read ahead of the aspect 335; a long height limit (-2/-4) 250; both limits through one
// inline function, with a short or a long height (-2/-4 each); the small-target test of the two limits through an
// inline predicate (+4/-6); the maximum converted between the two limits (-3/-5); the limits on the negated test
// (-2/-4). Diagnostic: `case 5` compiles to a compare on the tag word in memory (no selector, count 3, -6/-6, the
// roles and the flags right, the test itself not retail's); `case 2` gives the state +1.
// M3 lane GB r65 (44 untried compiled fast trials across 3 batches + 2 diagnostics with 0x48e70/0x1cf50/0x1ddd0 MATCH;
// plain confirmed 172 -> 155 at 1486/1479 B, first +0x5c -> +0xe9, callers 0x31170/0x32350 unchanged, peers and
// flippers 0x185be0/0x1c4590 MATCH). KEPT: one-case `switch (*(short const *)(tag + 0x8e))` replacing `- 1 == 0`, with
// `else if (g_485a40 > 0.0f) { mode = 1; if (*(short const *)(tag + 0x14) != 0) mode = 0; } else mode = 0;` (155 fast
// and plain, first 53 instructions and all four flag-bit ops verbatim retail: state ECX, tag EDI, g_4c1a80 in EAX).
// Putting `mode = 1;` in the `tag + 0x14` test block gives `tag` the +2 rank points over `state` that lane 16 r233's
// switch form needed, while matching retail's `cmp; mov 1; je; mov 0` CFG. Other switch forms tried (fast): `mode = 0;
// if (tag+0x14 == 0) mode = 1;` (nested or `else if`) 158 (state ECX, tag EDI, flags EAX); nested `if/else` or ternary
// under `g_485a40 > 0.0f` 340 each (state/tag flipped); `cone` named 280 (with `mode = 2` preset 182, with nested
// `mode = 0` 283; all keep state ECX, tag EDI, flags EAX); `aspect_sq` named 325 (+ `cone` 343); `tag + 0x10` first in
// size 335; `tag_bias` before limits 348; `small` bool for limits 327; limits in one `if/else` 334; `mode = 0` preset +
// nested 335; `tag + 0x14` before `g_485a40` 335 (with `mode = 2` preset 218); `mode = 2` preset + `else` 216 (nested
// 326, + long height 322); `extent` before mode 325; depth locals 332. On the kept 155 body: `default: break;` /
// `default: offset = 0.0f;` 155/155 (same code); `raw` ternary clamp 155 (same code); border parens or cast 155/155;
// `y, z, x` second-point order 155 (aligned 89); stage `memset` 156 (aligned 82); long `max_height` 222 (1481 B); two
// clamp `if`s 245; direct `plane->n = direction` (dot on plane or direction, with/without `near_distance` or `y, z, x`)
// 334/336/335/334 (frame 0x24, entry moves); lane 7 r178 body forms on the kept switch (long height, `raw` clamp,
// border parens, direct second plane) 227 (with `near_distance` at each use 227). Diagnostic (restored): opaque
// stand-in for 0x48e70 + kept switch + lane 7 r178 body forms scores 122 (1480 B) and with `near_distance` at each use
// 88 (1486 B, first 264 instructions match retail except swapped mode/size and distance/extent homes). Left: mode/size
// homes, clamp store-back and rounding reloads (still BLOCKED-BY 0x48e70's LTCG register summary) and second plane.
// M3 lane GB r67 (39 compiled fast trials across 3 batches + 1 in-file opaque-0x48e70 diagnostic with 0x48e70/0x1cf50/
// 0x1ddd0 MATCH; control 155 at 1486/1479 B, +0xe9, fr=0x28, al=105, mk=100; body unchanged). Clean lead (held as a
// patch, positional 234 at 1463 B while blocked on 0x48e70 reloads, al=32, mk=31): existing vector3f_negate_ab(&direction,
// &normal) for plane 1 + long max_height + border = (0.75f * (real)width) / maximum + direct plane->n = direction and
// dot3f(&plane->n, (vector3f const *)&point) in plane 2 recovers frame 0x28 and matches all 53 entry instructions (0..52)
// and all 122 second-half instructions (202..325: border mul-before-div, plane 1, plane 2 with scale in XMM5 and
// read-back plane->k/j/i, g_485a0c copy, and tail) verbatim (same with vector3f_scale or PIN clamp 234; without
// near_distance 236, al=41). On HEAD (short max_height): vector3f_negate_ab alone 156 (al=80, mk=68, scale XMM5; + yzx
// or vector3f_scale 156; + no near_distance + mul-first border 153); no near_distance alone 152 (1484 B, + mul-first
// border 151, under keep bar); border mul-first / 2-stmt / raw PIN / vector3f_scale / d-first all 155; border * (0.75/max)
// 207; width <= height flip 162; direct plane 2 on short max_height shrinks frame to 0x24 (334..352, + memcpy tail 411).
// Diagnostic (restored): opaque 0x48e70 pointer on the clean lead hits exact retail 1479 B with mode/size/maximum/limits
// all in retail slots (only distance/extent swap, PIN clamp, and indirect-call XMM shift left). Still BLOCKED-BY 0x48e70.
// M3 lane 7 r272 (fast screens with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH each run; control 155). LEAD (held as a
// patch, match-only): `inline` on 0x48e70's definition (diagnostic, restored) with lane GB r67's held body forms (the
// near normal through vector3f_negate_ab, a long height limit, the border product first, the far plane straight from
// the direction) 219 at 1479 B; that with the computed size in its own `raw_size` local and the clamped size as one
// nested conditional of it 16 at 1479 B: the clamp is then retail's (maximum stored ahead of `ja`, the 128 arm
// joining the stored-size store), and only two pairs of homes stay exchanged, mode/size and distance/extent. Frame
// reading (own words): homes pack by reference count, newest compatible slot first. Mode carries four stores in the
// intermediate code (both zero arms) against retail's three, so it packs ahead of the size (5 references, the raw
// size 3 more); extent (3) packs ahead of distance (2) and takes the height limit's slot. Forms on the 16 lead: the
// mode chain with one zero store (`else if (g > 0 && !tag14) mode = 1; else mode = 0;`) 328, `else { mode = 0; if
// (...) mode = 1; }` 328, an inner conditional 330, the else arm presetting 1 with one combined zero test 328, an
// initialised mode 332, a nested zero preset 276 (each with one zero store the size packs first, but the state and
// tag exchange registers at entry: the allocator ranks state -2 against tag -4 there, -4 against -3 on the kept chain;
// a forced-ranking search with tag above state leaves only the distance/extent rows, 5); the offset test as a plain if, a
// switch with a default arm, or a conditional, on the one-zero-store chain 328/328/330; the clamp through a file-local
// pin helper 16 (or 219 in place); the raw size built in two statements 16; the near distance read into `distance`
// 16; the tangent sum spelled distance-first, 2-first, extent-last or as one conditional assignment 16 each; the field
// of view named 273. Without the `inline` the 16 body scores 234 (1463 B) and the clamp alone on today's body 155.
// Still BLOCKED-BY 0x48e70 (its `inline` also moves 0x184440).
// M3 lane GB r71 (19 untried HEAD fast trials + 8 restored inline-0x48e70 diagnostics across 2 batches with 0x48e70,
// 0x1cf50, 0x1ddd0 MATCH; control 155 at 1486/1479 B, +0xe9, fr 0x28, al 105, mk 72; body unchanged). On HEAD:
// existing point_offset_along_vector on plane 1 / plane 2 / both / both + vector3f_negate_ab 194 / 155 / 199 / 177
// (plane 2 + vector3f_negate_ab 156 at 1489 B, al 73, mk 66); vector3f_negate_ab directly into plane->n 239 (1436 B);
// max_width/max_height renamed to per-axis names 155 (+ distance/extent renamed 155, same code); 3-use long max_area =
// max_width * max_height 155 (+ long max_height 222); near_distance reused in scale 168 (+ clean lead 335, fr 0x24);
// 2-use far_distance local 155 (same code); typed state/tag struct views 157; switch on tag+0x14 340; 3-store mode
// tag-first or g-first 335/335; clean lead + point_offset_along_vector + max_area 253 (1445 B, mk 58); HEAD +
// vector3f_negate_ab + point_offset_along_vector + near_distance reused + mul-first border 182 (1479 B). Restored
// diagnostics on lane 7 r272's 16-point inline-0x48e70 lead (re-measured 16 at 1479 B, al 17, mk 17): per-axis names 16,
// max_area 16, max_area + per-axis names 16 (+ z_distance/a_extent 16, all same code: max_width/max_height slot order is
// driven by first-use order, not name tie-break); max_area + max_height declared first 327 (fr 0x24); typed structs on
// 3-store mode 328 (still flips state/tag); point_offset_along_vector on both planes 158 (1461 B). Still BLOCKED-BY 0x48e70.
// M3 lane 15 r196 (fast screens with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH each run; control 155; body unchanged; still
// BLOCKED-BY 0x48e70, whose file is on this round's avoid list): 0x48e70 declared `inline` in this file only 155 (same
// code: the size and the aspect still stay in XMM registers across both calls where retail reloads them); the two
// rounding inputs named ahead of the first call 155, or each just ahead of its call 155; the clamp as a three-arm chain
// from a raw size local 155; the overflow test written `height < width` 157.
// M3 lane 7 r275 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH each run; control 155; 0x48e70's file is on
// this round's avoid list). The border as `(real)((real)width * 0.75f) / maximum` 155 (the border then multiplies
// before it divides, as retail; held as a lead); the near plane's normal copied straight into the plane with the dot
// on the plane 334 (1470 B, first +0x2); the raw size with one nested conditional clamp plus that border 155; with
// those, the height limit as a long 222 (1481 B); the two size limits computed ahead of the extent 185 (first +0x29).
// Still BLOCKED-BY 0x48e70. Body unchanged.
// M3 lane 5 r296 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH each run; control 155; 0x48e70's file is on
// this round's avoid list): the height limit copied from the width limit 281 (1457 B, first +0x2); the far plane's
// normal copied member by member from the direction 328 (retail's 1479 B, first +0x2: the entry convention moves);
// the far plane's dot with the point first 155; the depth scale as an if/else 155; the extent read as element 1 of
// the state's real array 155 (the same code each). Still BLOCKED-BY 0x48e70. Body unchanged.
// M3 lane 8 r284 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH each run; control 155; 0x48e70's file is on
// this round's avoid list). Kept 155 -> 144 (plain confirmed, retail's 1479 B; callers 0x31170 and 0x32350 unchanged):
// the far plane's point in its own local `far_point` instead of reusing the near plane's `point`. Other forms: the
// two constant stores of the 8..11 block written once after the if/else 237 (1443 B); the far plane through its own
// plane pointer 155 (same code); each plane in its own block with its own pointer, point and normal 155; the far
// normal in its own local 155. On the 144 body: a far normal local 155; the far normal straight into the plane with
// the dot on the plane 343 (1458 B, first +0x2); the stored normal kept and the dot taken on the plane 343 (1458 B);
// the border product cast first 144 (rows in retail's order, a steering cast, held as a lead); the near normal
// through vector3f_negate_ab with its header 156 (1489 B); the near point renamed 144 (same code); a long height limit
// 228 (1469 B); the near distance read at each use 152 (1472 B); the far plane pointer 144; the far point declared
// ahead of the near distance 144; the near point in a block of its own 144. Retail's far plane copies the direction
// into the plane and reads it back for the dot, which needs the near plane's normal homes and the size slot of the
// rounding reloads: still BLOCKED-BY 0x48e70.
// M3 lane 3 r360 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH each run; control 144). `inline` on 0x48e70's
// one definition is a match-only form, so every trial carries it: alone 136 (1484 B; retail's reloads of the size and
// aspect after each rounding call appear; 0x184440 965 -> 1014); with a long height limit, the raw size with one nested
// conditional clamp, the border product first and the near normal through vector3f_negate_ab 98 (1500 B); plus the
// far normal straight into the plane with the dot on the plane 82 (1470 B); lane 7's r272 form (the far plane on the
// near point) re-measures 16 at retail's 1479 B, held as a lead. On that lead: the extent assigned in both arms 340
// (1487 B); the extent as one conditional 340; the clamp written back into one size local 219; the mode chain with one
// zero store (`&&` in the else-if, or one `||` test in the else) 328 each (1481 B), with the offset switch as an if
// 328 each, as `- 1 == 0` 148/151 (1479 B; state and tag homes right, the flags word leaves EAX). Reading: the 16 rows
// are frame homes only. Retail puts the size (with the raw size) in the lowest slot, mode next, the extent with the
// width limit and the distance with the height limit. Ours orders mode (six refs, four stores before merging) ahead of
// the size (five), and the extent (three) behind both limits (four each), so it joins the newer height-limit slot.
// Retail's order needs mode at no more than the size's count and the extent counted ahead of the width limit, without
// moving the state/tag colours. Body unchanged.
// M3 lane GC r18 (31 compiled untried fast trials across 3 batches with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH each run;
// control 144 at 1479/1479 B, +0xe9, al=67, mk=35; body unchanged): clean main (no inline on 0x48e70): two-statement
// `border = (real)width * 0.75f; border /= maximum;` 144 (`al=67, mk=34`: fixes retail's mul-before-div without a
// cast); `0.75f * (real)width / maximum` 144; inline `compute_shadow_mode` helper 144; inline `plane_from_point_normal`
// + `point_offset_along_vector` 354 (`1446 B`); inline limits helpers 361 (`1497 B`); 2-step clamp + 2-stmt border 245
// (`1472 B, al=65, mk=32`). On `inline` 0x48e70 lead (re-measured 16 at 1479 B, +0x29, al=16, mk=0; both files restored):
// 2-stmt `border` keeps exact `16` (`1479 B, al=16, mk=0`, no cast); inline `mode` helper, early `size` decl, local
// renames, early `extent` decl, and `+ extent` on right all tie `16`; 2-step `size` clamp (`raw_size < 128 ? 128 :
// raw_size; if (size > maximum) size = maximum;` or 2-step ternary) 108 (`1483 B, al=12, mk=5`: raises `size` to 6
// refs and fixes all 11 `mode`/`size` homes while keeping `state`/`tag` exact); `mode = 2` + nested `if` 63 (`1479 B,
// al=20, mk=6`: fixes `mode`/`size` homes, swaps `state`/`tag`); `mode = 0` + `&&` (with/without default switch) 328;
// `mode` ternary 330 (`1481 B`); `else { size = maximum; if (!(raw_size > maximum)) size = raw_size; }` 32 (`1479 B,
// al=31, mk=2, fr=0x2c`, with `<=` 34); `else { size = raw_size; if (size/raw_size > maximum) size = maximum; }` 226
// (`1485 B, al=18, mk=2`); `size = raw_size` + `if/else if` 235 (`1484 B`); early `extent_sq` 276 (`1496 B, +0xe9`,
// fixes `distance` at `[esp+0x18]`; + `else size > max` 283); inline limits helpers 379 (`1514 B`); `512`+`if` limits
// 344 (`1491 B`); `distance` after switch 337 (`1488 B`). Still BLOCKED-BY 0x48e70.
// M3 lane 11 r216 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH each run; control 144; 0x48e70's file is on
// this round's avoid list, so each lead trial carried its `inline` for the screen only and both files were restored).
// Lane 7 r272's lead re-measures 16 at 1479 B (aligned 16): only the mode/size and distance/extent homes are exchanged.
// Reading of the frame packing, reference by reference: the mode has four stores and two loads (6), the size three
// stores and two loads (5), the raw size 3 (its store, an x87 reload that later folds into `fst`, one SSE load), the
// extent 3, the distance 2. New forms on the lead: the clamp with the size expression written out in each arm (no raw
// local) 16 (same code; the shared value is then an unnamed temporary in the size's slot); the mode chain with one
// zero store written as a `goto` past the zero store 328, as a do/while(0) with a break 328, as
// `!(g > 0) || (mode = 1, word != 0)` 328, with the inner test as a conditional expression 330, through a file-local
// helper with three returns 328 (each 1481 B: the mode then has 5 references and the size packs first as retail, but
// the state and tag exchange registers). Allocator ranks for those: the state gains 2 (the separate else block with
// its zero store no longer subtracts 2 from it) and the tag loses 1 (a new edge block), -2 against -4, where the kept
// chain has -4 against -3. The tie that puts the tag first again needs the entry block to reference three candidates
// instead of four (the state earns 4 for each candidate there, the tag 2). The helper chain with the offset test as
// `- 1 == 0` 148 (1479 B: state, tag, mode and size homes all right, but the flags word moves to EDX and the far
// plane's products reorder; aligned 56); the conditional-expression chain with it 285. The limit test through a
// file-local bool helper raises the state's rank by 6 (ranks read only, not screened); a named bool for the first bit
// leaves both ranks. The one-variable clamp re-measured 219 (size and mode slots right, the raw arm's store folds away).
// Distance/extent: retail's order needs the distance packed ahead of the extent's home, which a home with one store
// and two loads (3 references against 2) cannot give. The base extent and the widened extent as two locals (a
// conditional expression, or a by-value helper returning one) 266 each (1485 B): the distance and the base then take
// retail's slots, but the else arm copies the base through a second home. Packing order read only, unchanged: the
// inverse as an if/else or as a preset, the tangent term in a named local added twice, the extent reassigned by a
// conditional, a by-value helper with `+=` (its parameter packs as the extent did). The inverse read from the state
// field moves the width limit into the maximum's slot. Still BLOCKED-BY 0x48e70. Body unchanged.
// M3 lane GD r24 (10 untried clean-main fast trials + 9 restored `inline 0x48e70` diagnostics with 0x48e70, 0x1cf50
// and 0x1ddd0 all MATCH throughout; control 144 at 1479/1479 B, +0xe9; body unchanged): on clean 144 main, `raw_size`
// + nested conditional clamp 144, plus two-statement `border` 144, plus `vector3f_negate_ab` 156 (1489 B), plus `long
// max_height` and direct far plane with `far_point` 242 (1454 B); `if/else` `inverse`, `if/else` `max_width`/`max_height`,
// `switch` `default: offset = 0.0f` and `safe_reciprocal` inline helper all tie 144; `else if (g <= 0) mode = 0; else
// if (tag+0x14 != 0) mode = 0; else mode = 1;` 327 (1472 B, +0x3); `dword`/`word` limits 249 (1489 B). Restored
// diagnostics on the `inline 0x48e70` 16-lead (rebuilt 16 at 1479 B, +0x29): `if/else` `inverse`, `safe_reciprocal`,
// `if/else` limits, 3-arm `if/else-if/else` clamp from `raw_size` and `shadow_extent` inline helper all tie 16;
// `distance` declared before `aspect` and `border` 19 (1479 B, +0x21); 1-zero-store `mode` + `default: offset = 0.0f`
// 328 (1481 B, `mode` at `[esp+0xc]`, swaps `state`/`tag`), plus `border` declared before `if (mode > 0)` 209 (1470 B,
// frame 0x24). Still BLOCKED-BY 0x48e70. Body unchanged.
// M3 lane GC r23 (12 untried clean-main fast trials + 12 restored `inline 0x48e70` diagnostics with 0x48e70, 0x1cf50
// and 0x1ddd0 MATCH each run; control 144 at 1479/1479 B, +0xe9; body unchanged): on clean 144 main,
// `point_offset_along_vector` on plane 2, `max_area` local and `y, z, x` `far_point` tie 144; `point_offset_along_vector`
// on both planes 199 (`1468 B`); dropping `distance` local 333 (`1467 B`); `aspect_ratio` local 332 (`1468 B`); `fov`
// local 264 (`1481 B`); `else mode = (g_485a40 > 0.0f && tag14 == 0) ? 1 : 0` and full nested ternary 325/325 (`1479 B`);
// `plane_from_point_normal` helper 343 (`1458 B`); `vector3f_negate_ab` on row 1 332 (`1470 B`); `memcpy` for `g_485a0c`
// 291 (`1401 B`). Restored diagnostics on the `inline 0x48e70` 16-lead (rebuilt 16 at 1479 B, +0x29): `&&` / full
// ternary `mode` (+ `case 0` / `if (tag8e == 1)`) 328 each (`1481 B`); `else mode = (g <= 0 || tag14 != 0) ? 0 : 1` and
// `else if (g <= 0 || tag14 != 0) mode = 0; else mode = 1` 150 each (exact `1479 B`, swaps `state`/`tag`); `mode = 2`
// preset + `&&`-ternary 63 (`1479 B`); dropping `distance` 322 (`1482 B`); `distance == 0.0f` reversed ternary 20
// (`1479 B`); `size = raw_size` + `if (raw_size < ...)` 235 (`1484 B`); 2-step `raw_size` clamp 229 (`1485 B`). Still
// BLOCKED-BY 0x48e70. Body unchanged.
// M3 lane 7 r283 (fast screen with 0x48e70, MATCH each run; control 144; every form below on lane 7 r272's lead, `inline`
// on 0x48e70, rebuilt at 16 and 1479 B, both files restored after each run). Frame view of the lead: the 4-byte homes
// pack by counted references (ties to the one that reached its count first), and the extent (3) is packed ahead of the
// distance (2), so it joins the newer height-limit slot and the distance the width limit's; retail's layout needs the
// distance packed first. Forms: the tangent term as `distance * tan * 2.0f` 16, `2.0f * distance * tan` 16, `tan *
// distance + tan * distance` 16 (same code, counts unchanged each), `tan * (distance * 2.0f)` 263 (1481 B); the mode
// chain as `else if (g_485a40 > 0.0f && *(short const *)(tag + 0x14) == 0) mode = 1; else mode = 0;` 328 (1481 B: the
// mode then counts 5 and packs above the size as retail, but the state ranks 2 above the tag and takes EDI, the tag ECX);
// on that chain the offset switch with a `default: break;` 328, switching on a `(long)` 328, the offset test as `== 1`
// 328, as `- 1 == 0` 148 (1479 B: state and tag rank equal and the tag takes EDI as retail, but the flags word moves to
// EDX and the far plane's XMM numbering changes). A forced-ranking search on the `&&` chain: the tag ranked 3 higher
// leaves 5 rows, the distance and extent homes. Still BLOCKED-BY 0x48e70. Body unchanged.
// M3 lane 8 r291 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 144). Lane 7 r272's lead (its
// `inline` on 0x48e70 a match-only diagnostic) rebuilt on today's body 82 (1470 B), with the far plane on the near point
// 16 (1479 B). Frame reading of the 16 lead: homes pack by reference count (equal counts: whoever reached it first),
// each into the newest compatible slot; mode counts 6 (four stores before the two zero stores merge) against the
// size's 5, the extent 3 against the distance's 2, hence both swapped pairs. On it: `else if (g_485a40 > 0.0f &&
// tag14 == 0) mode = 1; else mode = 0;` 328 (1481 B: the mode chain's code and the mode/size homes are then retail's,
// one zero store, but the state ranks -2 against the tag's -4 and takes EDI); that with the field of view in a named
// local 270 (1486 B: state and tag right, the field of view gets a home), with `!tag14` 328, with the tag term first
// in the size sum 328. Left on the one-zero-store form: the tag ranked at least level with the state, and the
// distance counted ahead of the extent. Body unchanged.
// M3 lane 5 r305 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH each run, 0x184440 965; control 144). Measured 144 ->
// 130 (match-only, body left at 144 by machine 3; fast and plain confirmed, retail's 1479 B, first difference +0x11e; callers 0x31170, 0x32350 and 0x184440
// unchanged): the base extent, the widened extent and the size computed from it are one local `size` (read from the
// state, widened by the field of view, then overwritten by the size it yields), where there were two (`extent` and
// `size`). Frame reading: that home then counts the extent's three references with the size's, reaches six ahead of
// the mode's sixth and packs first, so the size and the mode take retail's slots; and the distance, with no extent
// home packed ahead of it, joins the height limit's slot as retail's does. Left in the frame: the base extent's three
// rows (store, add, load), which retail keeps in the width limit's slot and this body in the size's. Same score from
// the merge with the clamp as a nested conditional into a second local, as a nested conditional assigned in place, or
// clamped in place and then copied; the size copied out first and then clamped 144 (the old code).
// On lane 7 r272's lead (`inline` on 0x48e70 a match-only diagnostic, both files restored after each run; rebuilt 16
// at 1479 B): the same merge, the clamped size a nested conditional of it in its own local, 3 at 1479 B (aligned 3:
// only the base extent's three rows, at the size's slot for retail's width-limit slot). HELD as a patch in this
// lane's round scratch: 0x48e70's file is on this round's avoid list. On that 3 form: the one-zero-store mode chain
// 328 (1481 B), the clamp in place 217, a short height limit 333. On the 16 lead: the distance reused for the raw size
// 16; the small arm's width written `(real)max_width` 343 (1492 B: no longer shared with the maximum); the limit
// flags read once into a local 326. On the 16 lead with the one-zero-store chain (328, 1481 B: state and tag
// exchanged): the inverse as an if/else 328, with the zero test first 328, the limits as if/else statements 328, the
// limit flags in a local 326 (1479 B), the clamp as a three-arm chain 328, `(real)max_width` in the small arm 343,
// the widening as one conditional assignment 328. Rank reading for that chain: the state is ranked in the first pass
// (-2) and the tag in the second (-4); the entry block counts four candidates (state, tag and the switch value twice),
// and the blocks that cost the state there are the three mode stores and the tag test. None of the spellings above
// moves either rank by the two points a tie needs.
// What retail's layout still needs on the lead: the extent home packed behind the distance, or between the two
// limits. With the counts read here (extent 3, distance 2, each limit 4) no order gives that; it would take the
// distance at three before the extent's third reference, the extent at two, or the height limit at three, and no
// source form found gives any of them with this code.
// On the 130 body, without the `inline`: a long height limit 218 (1468 B), with the clamped size in a second
// local 218; the border in two statements 129 (not kept, one point); the near normal through vector3f_negate_ab 142
// (1489 B); the far plane on the near point 335 (1469 B); every lead form together 224 (1463 B); the one-zero-store
// chain 326. `inline` on 0x48e70 with the merge on the old body 205 (1490 B). Still BLOCKED-BY 0x48e70 (its `inline`
// also moves 0x184440, 965 -> 1014).
// M3 lane 12 r242 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH each run, callers 0x31170 210, 0x32350 370 and
// 0x184440 965 unchanged except as said; control 144; every form below sits on the earlier leads, `inline` on 0x48e70 a
// match-only diagnostic in a file on this round's avoid list, restored after each run). Leads rebuilt on today's body:
// the merged one 3 (1479 B, +0x11e), the unmerged one with the clamp in its own local 16 (1479 B), the unmerged one
// with main's if/else clamp 219; 0x184440 reads 1014 with the `inline` each time. Frame view of the unmerged 16 lead,
// in packing order: mode 6, the clamped size 5, the maximum 5, the width limit 4, the height limit 4, the extent 3,
// the raw size 3 (joins the clamped size), the aspect 3, the distance 2, the border 2. The extent joins the newest
// slot it fits, the height limit's, and the distance then takes the width limit's; retail has the pairs the other
// way and the size slot below the mode's. Retail's final code has the same references as ours (extent store, add and
// load; distance store and multiply; four for each limit), so its frame was laid out from counts that later merging
// changed, as the mode's four stores show here. New forms on the unmerged lead: the clamp as a nested conditional
// assigned in place 219 (the size then counts 7 and takes the lowest slot ahead of the mode, but the clamp loses
// retail's shape, the maximum stored first and overwritten unless the size is greater: that shape needs the clamp in
// its own local); the widened extent as its own local from a conditional expression 266 (1485 B: the extent then
// counts 2, the distance reaches two first and takes the height limit's slot, the extent the width limit's, retail's
// pairing; but the widened value gets a home and the field-of-view compare moves ahead of the extent store); that
// local copied from the extent and then overwritten under the test 272 (1485 B); the one-zero-store `&&` chain
// re-measured 328 (the clamped size and the mode both count 5, the clamped size reaches it first: retail's two low
// slots, state and tag exchanged as recorded); the conditional-expression local with that chain 331 (1487 B). Frame
// views only, not screened: both limits from one inline predicate, with or without the later test through it, and
// from one bool local; each shares the test's result, drops the width limit to 2 references and changes the code.
// So both slot pairs follow from two counts, the mode at five and the extent behind the distance, and no form here
// reaches either with retail's code. Body unchanged. Still BLOCKED-BY 0x48e70.
// M3 lane 11 r220 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0, all MATCH; control 144; every form on the held lead,
// `inline` on 0x48e70 a match-only diagnostic, both files restored after each run). The merged lead rebuilt 3 (1479 B,
// +0x11e). Frame reading: homes pack by counted references, each into the newest slot it does not overlap; on the
// unmerged form the extent (store, add, load: 3) packs ahead of the distance (store, multiply: 2) and joins the height
// limit's slot, so retail's pairing needs the distance at three references by the tangent's multiply, or the extent at
// two. Forms: the extent read from the state in each arm of an if/else, merged into the size, 340 (1487 B); the base
// extent in its own local, copied into the size and widened there, 3 (same code); the base extent in its own local and
// the size assigned from it in an if/else 266 (1485 B); `real const distance` 3 (same code); the tangent term named
// and added to itself 3 (same code). Body unchanged. Still BLOCKED-BY 0x48e70.
// M3 lane GB r102 (43 compiled untried fast trials across 3 batches: 20 on clean HEAD + 23 restored `inline 0x48e70`
// diagnostics with 0x48e70/0x1cf50/0x1ddd0 MATCH and 0x31170 210, 0x32350 370 throughout; control 144 at 1479/1479 B,
// +0xe9; body unchanged): on clean HEAD (0x184440 965), removing plane 2's redundant intermediate `plane->d = dot3f(...)`
// store (`plane->d = 0.0f - dot3f(&normal, (vector3f const *)&far_point) * scale;` after scaling `plane->i/j/k`, or via
// `far_d` / both `near_d` & `far_d` locals) drops to `138` (`-6`, exact `1479 B, +0xe9`, under keep bar, NOT kept; same
// `138` with two-statement `border` (`mk=30`), `0.75f * (real)width` border, `raw_size` clamp, `shadow_test_bit`,
// `max_area` local, or reversed `dot3f`; `140` with `y,z,x` `far_point` or `* (0.0f - scale)`; `153` before scale; `193`
// / `201` with plane 1 single-stmt `d`; `326` with `!(g_485a40 > 0.0f) || tag14 != 0`); `round_up_64` helper `144`;
// `vector4f` rows `156`; `compute_mode` helpers `214`/`322`; 8-real `g_485a0c` struct copy `291`. On restored `inline
// 0x48e70` 16-lead (rebuilt `16` at `1479 B, +0x29, mk=0`, `0x184440` `1014`): `else if (!(g_485a40 > 0.0f) || tag14 != 0)
// mode = 0; else mode = 1;` + `real cone` reaches `mk=1` (`270`, `1486 B, +0x29, al=126`, matching the entire `mode` block
// verbatim with `state=ECX, tag=EDI, flags=EAX`, `size` at `+0x00` and `mode` at `+0x04`; `g <= 0.0f || tag14 != 0` +
// `cone` `102`, `1482 B, mk=4`; `mode = 1` preset + `!(g > 0) || tag14 != 0` + `cone` `273`, `mk=2`); without `cone`,
// `!(g > 0) || tag14 != 0` (bare, `shadow_test_bit`, `extent` ternary, `tag_type`, merged, `cone` ref, `s_view_flags`,
// `tag+0x10` first) all give `328` (`1481 B`, `state`/`tag` swapped; `aspect_sq` `329`, no `near_distance` `275`, `mode`
// helper `150`); `if`+ternary clamp, `tan_half`, `round_up_64`, `dist_copy`, `both_d_locals`, and `shadow_test_bit` all
// tie `16`; `2z` + `cone` `273` (`mk=1`). Still BLOCKED-BY 0x48e70.
// M3 lane GA r109 (12 valid compiled untried clean single-file fast trials + 10 restored `inline 0x48e70` diagnostics
// across 2 batches with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH and 0x31170 210, 0x32350 370 throughout; control 144 at
// 1479/1479 B, +0xe9, al=93, st=78, mk=60; body unchanged): on clean HEAD (0x184440 965), split overflow `&= ~63`,
// 2-step round-up-64, `(state+8) * (extent * extent)` in `sqrt`, and unary `-` rows + `0.5f + border` all tie 144
// (identical code); `min_real(max_real(raw_size, 128.0f), maximum)` 148 (`1479 B`); `for`-loop zeroing `g_51f3c8[1]`
// 150 (`1472 B`); `if (tag+0x8e == 1)` 170 (`1479 B, +0x4`); no `(bool)` casts on bit tests 331 (`1450 B`); late
// `border = 0.0f` 332 (`1463 B`); hoisted `direction` ref at top 334 (`1467 B, +0x2`, + plane-2 no intermediate `d` 334);
// 2-caller `shadow_build_plane` 354 (`1443 B`). On restored `inline 0x48e70` 16-lead (rebuilt 16 at `1479/1479 B, +0x29,
// al=16`, `0x184440 1014`, both files restored): `sq_real(extent)` ties 16; `distance` before `aspect` 18 (`1479 B`);
// `min_real(max_real(...))` 102 (`1481 B`, breaks PIN branch), `max_real(min_real(...))` 318 (`+0x2`); 2-caller
// `shadow_build_plane` 158 (`1461 B`); `size = 128.0f; if (!(raw_size < 128.0f)) ...` 247 (`1487 B`); `tan * (distance +
// distance)` 263 (`1481 B`, leaves `distance`/`extent` swapped); 1-zero-store `mode` + `distance` first 328 (`1481 B`),
// + hoisted `direction` ref 340 (`1488 B`). Still BLOCKED-BY 0x48e70.
// M3 lane 11 r222 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH and 0x31170 210, 0x32350 370 and 0x184440 965
// each run; control 144, aligned 93, masked 60). On the dropped intermediate far-plane `d` store (re-measured 138,
// under the bar): the near distance read at each use 151 (1472 B); the height limit as a long 227 (1469 B); the near
// normal through `vector3f_negate_ab` 153 (1489 B); the depth scale as an if/else 138 (same code); the far dot taken
// on the direction with the normal copy kept 336 (first +0x2). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 4 r321 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH each run, callers 0x31170 210, 0x32350 370 and
// 0x184440 965 unchanged; control 144; 0x48e70's file is on this round's avoid list, so its `inline` lead was not
// rebuilt). Clean-main forms: the offset row's product as `offset * inverse` 144 (same code); the 32..35 constant
// block moved ahead of the 8..11 if/else 254 (1431 B); the inverse as a reversed conditional (`distance == 0.0f ?`
// the negative limit `: 1.0f / distance`) 148 (first +0x3f); the distance declared ahead of the aspect 146; the
// maximum converted ahead of the height limit 241 (1472 B). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 5 r309 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH each run, callers 0x31170 210, 0x32350 370 and
// 0x184440 965 unchanged; control 144 at 1479/1479 B, +0xe9, aligned 93, masked 60). Reading: past the frame-slot
// rows, retail keeps the clamped size and the aspect in their stack homes across both rounding calls (stores in both
// clamp arms, reloads after each call) where this body holds them in XMM0/XMM1, and the far plane is retail's
// direction copied into the plane with the dot and the scale read back from it. Forms: the two rounding arguments
// named where they are computed 144 (same code); that with the height limit as a long 228 (1469 B); the size declared
// bare at the top beside the border 144 (same code); the width and height declared bare ahead of the calls 144 (same
// code); the two limits and the maximum as const locals 144 (same code); the field-of-view local re-measured 264
// (1481 B, as listed). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane GC r55 (10 compiled untried clean single-file fast trials + 8 restored `inline 0x48e70` diagnostics with
// 0x48e70, 0x1cf50 and 0x1ddd0 MATCH and 0 caveats on 0x48ee0 every run; control 144 at 1479/1479 B, +0xe9, fr=0x28;
// body unchanged): on clean HEAD (0x31170 210, 0x32350 370, 0x184440 965), combining the dropped plane-2 intermediate
// `plane->d` store (`138`, -6 under keep bar) with `vector3f_scale` on plane 2 or both planes, `512`-first De Morgan
// limit ternaries, or flipped `g_4ba014` `if`/`else` all tie `138` (`1479 B, +0xe9, al=69, mk=60`); with `mode != 0`
// `139`; with `dword max_width` `249` (`1489 B`); with plane-1 dot after scaling `194` (`1466 B`); with plane-2 dot
// after scaling `355` (`1442 B, fr=0x24`, moving `0x31170`/`0x32350` to `211`/`379`); on HEAD `144`, a 2-site inline
// plane-scaling helper and `switch ((long)...)` both tie `144` (identical code). On restored `inline 0x48e70`
// diagnostics (both files restored, `0x184440` `1014`): `16`-lead rebuilt `16` (`1479 B, +0x29`), merged `3`-lead
// rebuilt `3` (`1479 B, +0x11e`); on the `16`-lead, naming `added = extent + ...`, passing `(extent, fov, distance)`
// by ref to a widen helper, and a 2-site inline limit helper all tie `16` (identical); passing `fov` by value with
// `real &extent` `273` (`1486 B`, adds a `fov` home); upper-clamp-first `size` `315` (`1479 B, fr=0x24`) and reversed
// nested ternary `284` (`1479 B, fr=0x24`, both move `0x31170`/`0x32350` to `211`/`379`). Still BLOCKED-BY 0x48e70.
// Body unchanged.
// M3 lane 15 r211 (fast screen with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH each run, callers 0x31170 210 and 0x32350
// 370 unchanged; control 144; every form on the held leads, `inline` on 0x48e70 a match-only diagnostic, both files
// restored after each run; merged lead rebuilt 3, unmerged 16). The frame packer read directly (objects in packing
// order with their counted references): on the unmerged lead the mode (6) packs ahead of the clamped size (5), and the
// extent (3, reaching its count at the widening's join) packs ahead of the distance (2), so it takes the height
// limit's slot; with the one-zero-store mode chain the clamped size and the mode both count 5 and the clamped size
// packs first (retail's two low slots), leaving only the extent/distance pair in the frame. Retail's pairing needs the
// distance packed ahead of the extent: three references reached before the extent's third, or the extent at two.
// Forms: the separate extent with the clamp in place as a nested conditional 219 (size and mode slots right, but the
// clamp loses retail's speculative maximum store); the same with `if (size < 128) size = 128; else size = size >
// maximum ? maximum : size;` 219 (same code); the extent assigned in an if/else reading the state field in each arm
// 340 (1487 B); a dead zero initialiser on the extent 16 (no count change); the square as `extent * state[8] *
// extent` 16 (same code); on the merged lead, a base-extent local copied into the size and the size widened 3 (same
// code), the size widened as `extent + term` or `term + extent` 272 (1485 B, the copy gets a home); the inverse
// through a file-local helper taking the distance by const reference, read on the frame only: distance still 2.
// Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 8 r299 (H2M_FAST with 0x48e70, 0x1cf50 and 0x1ddd0 MATCH each run, callers 0x31170 210 and 0x32350 370
// unchanged; control 144; every form on the held leads with `inline` on 0x48e70 as a restored match-only diagnostic,
// 0x184440 1014 under it; merged lead rebuilt 3, unmerged 16). Forms: the one-zero-store mode chain (a jump to the
// join after `mode = 1`) on the unmerged lead 328 (1481 B) and on the merged lead 328; the zero test as a comparison
// result cleared by the tag test 16 (same code); the clamp in place on the size 219 (re-measured, size and mode slots
// right, speculative maximum store lost); the clamp as an if/else into a separate local 16 (same code). Reading new
// this round: the one-zero-store chain drops the else block the state and tag pointers both span unreferenced, so the
// state's register priority rises from -4 to -2 past the tag's (-3 to -4) and the state takes EDI where retail keeps
// it in ECX; the mode count therefore has to stay at six, and the clamped size has to reach six references before
// the mode's last read instead. Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 4 r326 (H2M_FAST with 0x48e70, 0x1cf50, 0x1ddd0, 0x31170, 0x32350 and 0x184440; control 144). On lane 8
// r299's held lead (the merged size local plus lane 7 r272's forms) with a scratch `inline` on 0x48e70's definition:
// the lead 3 (1479 B; the base extent is stored, added and reloaded in the size's slot where retail uses the width
// limit's slot). Forms on it: the widened value as the base read again plus the tangent term 327 (1480 B; the add
// re-reads the state and the size drops to five counted references, so the mode packs first); the extent as a ternary
// or an if/else on two state reads 340/340 (1487 B); a named extent for the base and its widening, with size and clamp
// in one local, 219; that with the widening in a static inline helper taking the extent's address 133 (1480 B); the
// base in a local of its own, the widened value in a second local copied from it ahead of the test, size and clamp in
// one local 59 (1479 B, aligned 7, masked 3), and the same with an if/else clamp 59 (same code): the base then has two
// counted references, packs after the distance and joins the width limit's slot as retail's does; left are the copy's
// own store, the else arm's load from the copy's slot (retail loads the base) and the clamp's compare order; that with
// the lead's separate clamp local 272 (1485 B); the base named with the size as an if/else on it 266 (1485 B), with
// `size = base` ahead of the test 272 (1485 B). Without the scratch `inline`: the 59 body on main 154 (1469 B); main
// with only the base split from the extent 260. Retail's base home is stored, added and reloaded (three uses) yet packs
// after the distance, which here needs the base at two counted references; no form gives both. Body unchanged; still
// BLOCKED-BY 0x48e70.
// @retail 0x48ee0
void function_48ee0(byte const *matrix, byte const *state, byte const *tag)
{
    real border = 0.0f;
    real aspect = (real)sqrt(*(real const *)(state + 8));
    real distance = *(real const *)(state + 0x64);
    real offset = 0.0f;
    switch (*(short const *)(tag + 0x8e))
    {
    case 1:
        offset = *(real const *)(state + 0x28);
        break;
    }
    real inverse = distance != 0.0f ? 1.0f / distance : -3.4028234663852886e38f;
    g_4c9798[0] = ((vector3f const *)(matrix + 0x28))->i * inverse;
    g_4c9798[1] = ((vector3f const *)(matrix + 0x28))->j * inverse;
    g_4c9798[2] = ((vector3f const *)(matrix + 0x28))->k * inverse;
    g_4c9798[3] = 0.0f - inverse * offset;
    g_4c9798[4] = 0.0f - ((vector3f const *)(matrix + 0x28))->i;
    g_4c9798[5] = 0.0f - ((vector3f const *)(matrix + 0x28))->j;
    g_4c9798[6] = 0.0f - ((vector3f const *)(matrix + 0x28))->k;
    g_4c9798[7] = 0.0f;
    long mode;
    if ((bool)((~(g_4c1a80 >> 10)) & 1))
        mode = 2;
    else if (g_485a40 > 0.0f)
    {
        mode = 1;
        if (*(short const *)(tag + 0x14) != 0)
            mode = 0;
    }
    else
        mode = 0;
    real extent = *(real const *)(state + 4);
    if (*(real const *)(state + 0xc) > 0.0f)
        extent += (real)tan(*(real const *)(state + 0xc) * 0.5f) * distance * 2.0f;
    long max_width = (bool)((g_4ba014 >> 4) & 1) && !(bool)((g_4ba014 >> 5) & 1) ? 128 : 512;
    short max_height = (bool)((g_4ba014 >> 4) & 1) && !(bool)((g_4ba014 >> 5) & 1) ? 128 : 512;
    real maximum = (real)max_width;
    real size = ((real)sqrt(extent * extent * *(real const *)(state + 8)) * 0.33333334f + *(real const *)(tag + 0x10) * 0.125f) *
        (maximum - 128.0f) * g_485a34 + 128.0f;
    if (size < 128.0f) size = 128.0f;
    else if (size > maximum) size = maximum;
    long width = (function_48e70(size / aspect) + 63) & ~63;
    long height = (function_48e70(size * aspect) + 63) & ~63;
    if (width * height > max_width * max_height)
    {
        if (width > height) width = (max_width * max_height / height) & ~63;
        else height = (max_width * max_height / width) & ~63;
    }
    g_485a47 = (byte)mode;
    g_51f3c8[1][0] = 0;
    g_51f3c8[1][1] = 0;
    g_51f3c8[1][2] = 0;
    g_51f3c8[1][3] = 0;
    function_1cf50();
    if ((bool)((g_4ba014 >> 4) & 1) && !(bool)((g_4ba014 >> 5) & 1))
    {
        g_4c9798[8] = maximum;
        g_4c9798[9] = (real)max_height;
        g_4c9798[10] = 16777215.0f;
        g_4c9798[11] = 1.0f;
    }
    else
    {
        function_01ddd0(9, width, height);
        g_4c9798[8] = (real)width;
        g_4c9798[9] = (real)height;
        g_4c9798[10] = 16777215.0f;
        g_4c9798[11] = 1.0f;
    }
    g_4c9798[32] = 1.0f;
    g_4c9798[33] = 1.0f;
    g_4c9798[34] = 0.0f;
    g_4c9798[35] = 0.0f;
    if (mode > 0)
        border = (real)width * 0.75f / maximum;
    g_4c9798[12] = border + 0.5f;
    g_4c9798[13] = 0.5f - border;
    g_4c9798[15] = 0.0f;
    vector3f const &direction = *(vector3f const *)(matrix + 0x28);
    point3f const &origin = *(point3f const *)matrix;
    plane3f *plane = (plane3f *)&g_4c9798[16];
    vector3f normal;
    point3f point;
    point.x = direction.i * 0.01f + origin.x;
    point.y = direction.j * 0.01f + origin.y;
    point.z = direction.k * 0.01f + origin.z;
    normal.i = 0.0f - direction.i;
    normal.j = 0.0f - direction.j;
    normal.k = 0.0f - direction.k;
    plane->n = normal;
    plane->d = dot3f(&plane->n, (vector3f const *)&point);
    plane->i *= 100.0f;
    plane->j *= 100.0f;
    plane->k *= 100.0f;
    plane->d *= -100.0f;
    real scale = *(real const *)(tag + 0x30) > *(real const *)(tag + 0x2c)
        ? 1.0f / (*(real const *)(tag + 0x30) - *(real const *)(tag + 0x2c))
        : 1000.0f;
    plane = (plane3f *)&g_4c9798[20];
    real near_distance = *(real const *)(tag + 0x2c);
    point3f far_point;
    far_point.x = direction.i * near_distance + origin.x;
    far_point.y = direction.j * near_distance + origin.y;
    far_point.z = direction.k * near_distance + origin.z;
    normal = direction;
    plane->n = normal;
    plane->d = dot3f(&normal, (vector3f const *)&far_point);
    plane->i *= scale;
    plane->j *= scale;
    plane->k *= scale;
    plane->d = 0.0f - plane->d * scale;
    ((vector4f *)&g_4c9798[24])[0] = ((vector4f const *)g_485a0c)[0];
    ((vector4f *)&g_4c9798[24])[1] = ((vector4f const *)g_485a0c)[1];
    D3DDevice_SetVertexShaderConstantFast(-56, g_4c9798, 9);
}
