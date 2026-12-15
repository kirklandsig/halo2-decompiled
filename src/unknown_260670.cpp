// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_260670.CPP: scoring an actor's candidate positions and choosing the
   reference to follow */

#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "unknown_0259a0.h"
#include "unknown_0259d0.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "unknown_2626b0.h"
#include <float.h>
#include "unknown_25fc30.h"

bool function_260160(long actor_index, s_prop_search *search, s_261d20_entry *entry);
#include "props.h"
#include <string.h>
typedef bool (__stdcall *t_reference_compare)(long, long, const void *);
#include "array_sort.h"
bool __stdcall function_2600e0(long a, long b, void *unused);
void __stdcall function_25f7b0(long actor_index, s_type_967e20 *context, s_type_b36ac5 *position);
void function_270590(s_path_source *source, s_type_c3b527 const *point, long node_index);

struct firing_position_post_evaluator
{
	short flags;
	bool (__stdcall *proc)(long, s_type_967e20 *, s_type_b36ac5 *);
};
extern firing_position_post_evaluator g_44adf0[12];
extern s_type_b36ac5 *g_51eca0;
short g_51ec9c;

struct s_reference_candidate_view;
struct s_reference_direction_request;
real function_30bf0(vector3f *vector);
void function_260530(s_reference_candidate_view *entry, s_reference_direction_request const *request);
void function_260060(long actor_index, short count, s_type_967e20 *context, s_type_b36ac5 *position);
bool function_2600a0(long actor_index, s_type_967e20 *context, s_type_b36ac5 *position);
long function_1e4a50(long index);
long function_262a30(s_reference reference);
real function_11e000(point3f const *b, point3f const *a, vector3f const *d);

// score 257 (was 266): frame 0x8a0 agrees (3038/3077 B, +0x2a); opposite inlining at site 2 (0x2600a0) and owner lookup (0x262a30) remains.
// Earlier 421 (was 440): r216 unchanged. The frame and flag homes differ, and the sorted evaluator and owner lookup have opposite inlining decisions (round 196's forms at the end of this note).
// M3 lane 15 r124 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, all MATCH each run; control 440): the within-limit test
// named once for both uses 582 (3081 B; the flags then pack at +0xe/+0xf, in the order opposite to retail's, frame 0x8a4);
// that with the sort scratch in a block of its own 565 (3081 B, frame 0x8a0 as retail, first difference +0x2a); the two
// flags tested as one negated `||` 440 (same code); the finite flag read again ahead of its set in the loop 544 (frame
// 0x8a4); the flags declared ahead of the result 440 (same code). Body unchanged.
// MiniMax E (11-20): no new form, no lower score (440): re-read against retail, the frame stays 0x8a8 against retail's
// 0x8a0 because the two flags take a dword each here and share one dword in retail (our bytes at 0xb and 0x13 against
// retail's adjacent pair at 0x6 and 0x7), so every home above them and the sorted array's start move with the frame;
// the sorted loop still calls 0x2600a0 where retail inlines 0x262a30's owner lookup, and the evaluator loop still tests
// the running result before the table's proc. The body stands.
// MiniMax B (11-19): score 440 (tried 416, NOT kept: a 510-entry sort array gives retail's 0x8a0 frame, but callers pass up to
// 0x200 entries, so it can overflow and only steers the frame): with 510 the first
// difference moves to +0x3b; the early homes still differ (the reference at 0x18 against retail's 0xc, the two flag bytes
// eight apart at 0xb and 0x13 against retail's adjacent pair at 0xe and 0xf) and the sorted loop still calls 0x2600a0
// where retail inlines 0x262a30's owner lookup.
// MiniMax G (11-18): no new form, no lower score (440): the frame stays 0x8a8 against retail's 0x8a0 and the two
// flag bytes still take homes eight bytes apart (ours 0xb and 0x13, retail 0x6 and 0x7), so every home above
// them moves with the frame; the sorted loop still calls 0x2600a0 where retail inlines 0x262a30's owner lookup
// and the other way round, and the two flags written as bytes still give each its own home (439, one point,
// below the bar); all restored.
// Earlier 440 (was 528): earlier 611, 700 (was 700). Enabled from the draft: first difference +0x2a, 3148 bytes against 3077. The draft's two `goto done` as returns 700 (697 with them). Enabling it lets callers keep
// MiniMax H (11-18): no new form, no lower score (440): the frame stays 0x8a8 against retail's 0x8a0 and the early
// homes keep their order (ours the reference at 0x18, the flag bytes at 0xb and 0x13, the index offset at 0x20 and
// the score at 0x24; retail the reference at 0xc, the flag bytes at 0xe and 0xf, the offset at 0x1c and the score at
// 0x20), so the gap is not one local's size: dropping the one-use distance_squared local changes no home and no
// frame (the value stays in an xmm register), and the two call sites still differ (retail calls 0x2600a0 in the sorted
// loop and inlines 0x262a30's owner lookup, this build does the opposite); the body stands.
// MiniMax I (11-17): no new form, no lower score (440): the frame stays 0x8a8 against retail's 0x8a0 and this build
// cannot pack the two flag bytes into one home, so every home sits four bytes above retail's (the reference at 0x18 where
// retail has 0xc) and the tail's length follows from that; the two call sites still differ (retail calls 0x2600a0 in the
// sorted loop and inlines 0x262a30's owner lookup, ours does the opposite) and the x87 and SSE operand orders in the loops
// differ, so the body stands;
// Earlier 528 (was 528, 611, 700): enabled from the draft: first difference +0x2a, 3148 bytes against 3077. The draft's two `goto done` as returns 700 (697 with them). Enabling it lets callers keep
// earlier 700 (was 700). Enabled from the draft: first difference +0x2a, 3148 bytes against 3077. The draft's two `goto done` as returns 700 (697 with them). Enabling it lets callers keep
// (the merged second note line: was 528, 611, 700): enabled from the draft: first difference +0x2a, 3148 bytes against 3077. The draft's two `goto done` as returns 700 (697 with them). Enabling it lets callers keep
// frame 0x8a8 against 0x8a0, 3097 bytes against 3077; site 2 inlines 0x2600a0 where retail calls it, and 0x262a30 is
// called where retail inlines it around a call to 0x13e2d0 (see the r111 lines below the notes).
// Earlier 700 (was 700): enabled from the draft: first difference +0x2a, 3148 bytes against 3077. The draft's two `goto done` as returns 700 (697 with them). Enabling it lets callers keep
// Earlier 528 (was 528, 611, 700): enabled from the draft: first difference +0x2a, 3148 bytes against 3077. The draft's two `goto done` as returns 700 (697 with them). Enabling it lets callers keep
// a bool output in a register across a later call, as retail (0x1b0540 matched with plain output locals).
// Round 178 (m3 lane 4, plain checks; aligned = difflib count with addresses masked, 293 here): the call sequence is
// retail's except two callees: retail calls 0x2600a0 in the sorted loop and 0x13e2d0 for the owner, ours inlines both
// (the first evaluator pass is inline in both). The aggregate of five locals keeps retail's frame; as plain locals
// the result/bool/word stores take retail's forms but the frame grows to 0x8a4 (840), with the sort scratch word
// scoped to its block 0x8a0 again (832, aligned 272). Tried: plain locals with the 4c store before 0x270590, the
// first evaluator pass as a 0x2600a0 call and the owner store as if/else 847; those three without plain locals 719;
// plain locals and the evaluator call 832; scoped scratch with the four 841 (aligned 251); plus the history reset as
// an inline helper used twice, the segment test through the existing 0x11e000 and a float fabs 862 (frame 0x8ac,
// the helper outlined at one site); the helper __forceinline 849; without 0x11e000 856 (aligned 248); then the tail
// nested under `selected != NONE`, a position pointer and the pathfinding select as an if 854 (aligned 255); the
// sorted loop's body nested under the continue test 854. 0x2600a0 and 0x13e2d0 stay inlined in every form.
// 700 before r75. M3 lane 13 r77: 611 -> 528 plain (3097 bytes) by two changes together: the five state values as
// plain locals (the grouping aggregate removed), and 0x260060's second parameter as `short` (retail's call pushes count's raw dword with no
// movsx, and 0x260060 hands it to the pre-evaluator procs, whose typedef takes `short`; every 16-bit count load here then becomes
// retail's 32-bit load). Before r77: the owner is read through the existing 0x262a30 (its file is /Ob1, so the hash lookup 0x13e2d0 stays a call
// as in retail; the private copy of its lookup let 0x13e2d0 inline here): 700 -> 611 plain at 3072 bytes. Left: the five state values'
// stack homes (retail: bools 0x6/0x7, result 0x8, a dword-stored selected at 0xc, best score 0x18; ours keep them in one aggregate at
// 0x4..0x10), 0x2600a0 still inlined at the sorted-loop call where retail calls it, retail inlines 0x262a30's body (with 0x13e2d0
// called) where ours calls it, the random path's jump to the shared `selected == NONE` test, and x87/SSE operand orders in the loops.
// Round 75 (m3 lane 13, fast; aligned count in brackets, masked+stack, base 610 [205-270 masked]): first evaluator pass as a call to
// 0x2600a0 708 (613 with the owner call; retail's `result && proc` loop shape, but site 2 stays inlined); perpendicular distance through the
// existing 0x11e000 752 (frame 0x8ac); all three 629; `inline` on 0x262a30's definition 726 (0x13e2d0 inlines with it), with the evaluator
// call 721, with 0x11e000 756, both 750; the `selected == NONE` test after the if/else (retail's flow) 623 [262], the tail nested under
// `selected != NONE` 628, both with the inline 724/737; the sorted loop as a while 610, its call test nested 610, the 25f7b0/score/
// 2600a0 steps as an inline helper 610 (same code: site 2 stays inlined in every form); the five state values as plain locals 742
// (frame 0x8a4, retail's dword store for selected and best at 0x18), in another order 742, with the sort scratch word declared in its
// block 734 [240] (frame 0x8a0), with the sorted array there too 730, plus the shared selected test 752 [238], plus normalize3d and the
// evaluator call 766 [230]; normalize3d for the unknown40 loop 610 [268] (retail's x87 length order exactly; only the scale products
// differ). Earlier: score 700 (was 697): enabled from the draft: first difference +0x2a, 3148 bytes against 3077. The draft's two `goto done`
// as returns 700 (697 with them). Enabling it lets callers keep
// Round 77 (m3 lane 13, fast unless noted; masked aligned count, then masked+stack, in brackets; base 528 [278/168], frame 0x8a8 against
// 0x8a0, 3097 bytes): the short parameter alone 707 [226/172] (3083), plain locals alone 742 (the r75 form). Retail packs the two
// bools into one dword (0x6/0x7) and the sort scratch word into the actor offset's dead slot (0x14); ours gives each its own dword.
// The bools declared first 528 (same code); the sort scratch word declared in its block 528 [277/171] (frame 0x8a4); the first
// evaluator pass as the existing 0x2600a0 610 [243/162] (frame 0x8a4: the written-out loop's `possible` bool had split the two bools,
// which now pack at 0x2/0x3; 3057 bytes, site 2 still inlined, the loop head padded where retail's is not); both 605 [198/156] (frame
// 0x8a0 as retail, 3041 bytes); the `selected == NONE` test after the if/else on the 528 base 567 [271/161] (3045), on the 605 form
// 624 [197/155] (3021). The score is lockstep by instruction, so these structural gains read as rises while the body stays short of
// retail's length: retail inlines 0x262a30 (calling 0x13e2d0) and calls 0x2600a0 at site 2; ours does the opposite (file flags).
// (v2-v6 above are forms of the r75 list re-measured on the new base.) New on the 528 base: both squared lengths through the
// existing length_sq3f 528 (same code), the projection dot and both perpendicular squared lengths through dot3f/length_sq3f 632
// [274/164], the projection update through vector3f_add_scaled 528, the delta's scale through vector3f_scale 528, the reported
// entry as an aggregate assignment in place of memcpy 528 (all same code but the second). Aligned counts of the kept change,
// plain: exact 393 -> 413, masked 266 -> 278, masked+stack 205 -> 168; frame 0x8a0 -> 0x8a8, length 3072 -> 3097 (retail 3077).
// MiniMax S (11-10): no new form, no lower score (700): retail keeps the two flags as separate byte locals at F+6/F+7,
// the reference at F+8 and the selection in a four-byte slot at F+0xc (a dword -1 store with word compares), while our
// state aggregate puts the flags at F+0xc/F+0xd and the selection in a word at F+0xe. Splitting the aggregate into
// standalone locals gives retail's F+8 and F+0xc but leaves the flags at F+2/F+3 and the frame at 0x8a4 against retail's
// 0x8a0 (841), the same split with a four-byte selection scores 836, and an aggregate whose flags come first is kept
// in registers by the compiler (836), so the aggregate stays.
// M3 lane 12 r111 (plain; 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0 and the other users of 0x11e000/0x2600a0 stay matched;
// aligned = difflib count, then with registers masked, base 278/106). The perpendicular block is 0x11e000's body: calling
// `function_11e000(target, actor position, &delta)` inside the sqrt 629 (3097 B, 284/108; it inlines, but with the contributor's
// unmatched statement order and a spill); with the first evaluator pass as `function_2600a0(actor_index, context, NULL)` as well 529
// (3072 B, frame 0x8b0, 246/100: site 1 then compiles to retail's inline `call edx` loop); plus the random pick through the existing
// random_index 529 (246/99); site-1 call and random_index without 0x11e000 543 (3056 B, frame 0x8a4, 240/101); on the base, the
// delta's length block (normalize3d's body with its arms swapped) as `position->unknown18 = normalize3d(&delta)` 576 (frame 0x8ac,
// 277/103: the block itself becomes retail's, float constant, `ja` and the zero store). Diagnostic, not kept: /Ob1 on this file
// 624 (site 2 still inlined: LTCG inlines by the callee's file, so retail's site-2 call needs 0x2600a0's file built without
// auto-inlining, a flags decision). Next: the helper calls together (0x2600a0, random_index, normalize3d, and 0x11e000 once
// 0x11e000 matches, BLOCKED-BY 0x11e000) on one base; most of the positional count is the frame size moving every parameter
// offset. Body restored.
// m3 lane 2 r69 (plain checks; aligned/masked in brackets, base 528 [341/174], frame 0x8a8): the segment block is
// the existing 0x11e000's body written out (retail's clamp `0 > t ... else if (t > 1)` joins in one register, and
// 0x11e000 is inlined here in retail), and the length block is normalize3d's (retail's float epsilon and its
// scale-first arm order). normalize3d for the length 576 [346/173] (frame 0x8ac: the squared length gets two homes);
// with the squared length as dot3f(&delta, &delta) 547 [347/160]; with that and 0x11e000 for the segment 577
// [316/144] (3097 bytes, frame 0x8a8; next round's base: the blocks then take retail's shape); 0x11e000 alone 629
// [351/176]; 0x11e000 + normalize3d 579 [338/154]; 0x11e000 + dot3f 622 [349/171]. The lockstep score rises because
// retail keeps count in EBX from the main loop through the random pick (`test bx, bx`, `movsx ecx, bx`) and loads
// scratch from memory in the loop, where ours keeps scratch in EBX and reads count from memory: retail's loop head
// then pads with a jmp and every line to 0x260e3c shifts by one.
// M3 lane 8 r152 (fast, base 528, masked aligned 105): retail's first evaluator pass is 0x2600a0's body inlined with a NULL
// position, its sorted-loop site calls 0x2600a0, and its owner lookup is 0x262a30 inlined (0x13e2d0 called, an inlined NULL test
// of the output pointer, `rep movsd`). Re-measured: round 77's first pass through 0x2600a0 with the sort scratch in its block 605
// (3041 B, frame 0x8a0). Diagnostic on it: `inline` on 0x262a30's definition 611 (3155 B: 0x262a30 and 0x13e2d0 both inline and
// the sorted-loop site stays inlined, so that site is not an inline-budget effect of the owner lookup; reverted). New: the
// path-data select as an if-assignment through a NULL-initialised local 528 (masked 104: retail's `xor` before the test), on
// round 77's form 606; the owner store as if/else with two stores 638 (3102 B), with the if-assignment select 638. Body unchanged.
// m3 lane 11 r90 (plain; callers 0x2605d0/0x2613d0 matched throughout): kept 528 -> 440 by calls to existing functions in place of
// their bodies written out: the random pick through random_index (alone 624: same pick code, but the inline call flips two
// normalize_inline products and drops a loop-head jmp), plus 0x11e000 for the perpendicular block (inlined, as retail), normalize3d
// for the length and dot3f for the squared length 515, plus dot3f for the target squared length 440 (aligned 341 -> 292, masked 298
// -> 256; both squared lengths now sum in retail's order, the first line for line, the second but for register names). On 440: the tail's path-state setup as the existing 0x271300 (retail inlines it: its `xor ecx, ecx` pathfinding select
// and store order) 576 (aligned 288; the normalize products flip again); with normalize3d in the unknown40 loop 566; the first pass
// as 0x2600a0 (re-measured) 605 at 3072 bytes (aligned 249, masked 216); that with the 0x271300 tail 528 (3072, aligned 240, masked
// 208); plus the sort scratch in its block 519 (3056 bytes, frame 0x8a0, first difference +0x3b, aligned 195, masked 161). Left on
// that last form: retail calls 0x2600a0 at the sorted-loop site and inlines 0x262a30 (0x13e2d0 called; its `&reference` key read
// keeps the result in memory, loaded once at a shared exit), ours the reverse, so it is 21 bytes short and the lockstep score stays
// above 440. Diagnostic (flags, not kept): `inline` on 0x262a30 with 0x13e2d0's file /Ob1 inlines 0x262a30 as retail but the
// sorted-loop site stays inlined (564 on the 528 base). On 440, the two history resets through the actor view's typed fields
// (`unknown3fe`, `unknown400[i].reference` in a counted loop, 0x262800's view) 773 at 3098 bytes.
// M3 lane 2 r72 (fast with 0x2605d0/0x261280/0x2600a0/0x262a30/0x260060/0x2613d0, all matched throughout; aligned/masked in
// brackets, base 528 [343/179]): retail's main loop keeps count in EBX (dword load, `test bx, bx`) through the random pick and
// reads scratch from its stack slot at the 0x270750 call; ours keeps scratch in EBX there and compares count in memory. The
// main loop index as `long` 555 [360/193]; the two flags declared bare and cleared by one chained `= false` after the
// declarations 581 [346/184]; result declared after the four state values 528 (same code: frame slots do not follow
// declaration order); the length test with a float epsilon (`fabs(length) < 0.0001f` or `0.0001f > fabs(length)`) 632
// [347/182] (retail's `fld dword` constant, one instruction shorter), that with the arms swapped as in normalize3d (`if
// (!(fabs(length) < 0.0001f))` scale, else zero) 624 [345/179]. Diagnostics (not kept): scratch read once through
// `byte *const *` to it at the loop call 528 (same code); a global in place of scratch at that call 555 (the global takes
// EBX instead: count never gets a register in our main loop). Compile-only (no /GL) packs the two flags at adjacent bytes
// as retail does; our LTCG build gives each its own dword.
// M3 lane 10 r106 (P1 fast, rest plain; masked aligned count in brackets, base 130; 0x2605d0/0x2613d0 matched throughout):
// the sort scratch declared in its block 440 [137] (frame 0x8a4); the `selected == NONE` test after the if/else (retail's
// random path ends `je exit; jmp shared-test`) 548 [115] (3061 B, 775 instructions as retail); that with the scratch in
// its block 569 [117]; that with the first evaluator pass as `function_2600a0(actor_index, context, NULL)` 618 [118] (3052
// B, frame 0x8a4); the unknown40 normalize through the existing function_30bf0 (retail's inlined block has 0x30bf0's load
// order k, j, i and its `i * inv`, `inv * j` products; normalize_inline loads k, i, j and multiplies `inv * i`) 860 [193]
// (it stays a call, 2985 B). Retail's 8-byte smaller frame fits its inlining: 0x262a30 inlined (its 4-byte result at
// frame 0) and 0x2600a0 called at the sorted-loop site, ours the reverse.
// MiniMax D (MM-DD) round: score 440 (was 440): no form found that lowers the lockstep score by the review bar, so the
// body is unchanged. Read from retail: the frame is 0x8a0 with the locals at fixed homes (the two bools 0x6/0x7, the
// result 0x8, the dword-stored selected 0xc, the actor 0x10, the count 0x14, the best score 0x18, the source at 0x34,
// the settings at 0x84, the sorted array at 0xa0); ours is 0x8a8 with the two bools in their own dwords (0x3/0xb), the
// result 0x14, the count 0x18, the best score 0x1c, the settings below the source and the array at 0xa8, so every
// parameter offset moves with the frame. Retail's evaluator loop tests the table's proc pointer at its head and
// calls through it (`call edx`), with the `possible` test after the index advance; the `selected == NONE` test (0x2610b9)
// and the exit (0x261264) are one each, the random path jumping to the shared test. Trials (fast, base 440): the
// source's unknown4c stored before the 0x270590 call as retail does 439 (one point, below the bar, reverted); the two flags
// as bytes 439 (same code, our LTCG build still gives each its own dword); the evaluator loop with the proc test at its
// head 460; the `selected == NONE` test moved after the if/else (retail's flow, re-measured from round 75) 547; one delta
// for both deltas 630. The permuter (300 s) found no variant better than the base.
// Probe source/probe settings/fallback source scope, seven nonempty subsets, then all with search-local records: 577/442/442/577/577/442/577/577.
// NOT kept: phase-local records regress and keep the 0x8a8 frame and 3097-byte extent.
// Original executable body restored.
// Indexed callback with explicit result or direct rejection 654/440, with sort-local scratch
// 634/440. Single callback read in those two forms 542/420, with sort-local scratch 507/412.
// Single callback read with row advance before testing result 543, with sort-local scratch 505.
// NOT kept: the 420/412 forms grow to 3113 bytes and change the callback register. The explicit
// result forms at the 0x8a0 frame and 3077-byte extent score 507 and 505.
// Range flags and two call boundaries still differ. Existing request admission, direction/bypass
// and published evaluator members, seven subsets at 440. All with branch-local sort scratch 440
// (frame 0x8a4). NOT kept: the frame is four bytes closer, with the same score and extent.
// M3 lane 15 r97 (fast; 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30 matched unless noted; aligned = LCS count in brackets, base
// 440 [119]): where 0x2600a0 inlines is decided by its size at the inliner. With the first pass written as the call
// (604 at 3077 B, both sites inline) every form of 0x2600a0 that still matches inlines at both sites: an indexed loop 526, a
// named mask, a while loop, copied parameters and an inline flag-test helper 604 each (same code); the sorted-loop argument
// as `&positions[index]` 529, as `&positions[(short)sorted_indices[i]]` 595, the call's result in a named bool 604 (same
// code). Diagnostics (0x2600a0 then unmatched, removed): one extra byte store in 0x2600a0 inlines both sites, two stores of
// one value (65 B) give retail's decisions (the NULL-position pass inline, the sorted-loop site a call: 445 at 3049 B), a
// byte result under the bool return (65 B) the same (656 at 3026 B), one constant store more calls both; a third call site
// outside the loop and sixteen more all inline (no budget, no loop bonus), so retail's 0x2600a0 weighs about two
// instructions more at the inliner than ours at the same 60 bytes, and a NULL argument earns the discount. A threshold
// option on this file's flags (80, 78, 70) changes nothing in the reduced image. The 0x270590 store order (`unknown4c`
// before the call, as retail) 439. Grid on that store order (A first pass as 0x2600a0, C tail as 0x271300, D sort scratch
// in its block, B1 the `selected == NONE` test after the if/else, B2 plus `selected = NONE` when the random pick's
// 0x260160 fails, B3 plus the tail nested under `selected != NONE`): D 439, C 575, CD 577, A 602, AD 600, AC 525, ACD 515
// [105], B1 547, B1D 568, B1C 567, B1CD 537, AB1 615, AB1D 613, AB1C 537, AB1CD 529 [107], B2 549, B2D 559, B2C 553, B2CD
// 548, AB2 598, AB2D 579, AB2C 520, AB2CD 494 [103], B3 559, B3D 569, B3C 565, B3CD 560, AB3 635, AB3D 616, AB3C 560,
// AB3CD 531 [101, frame 0x8a0, 3034 B]. normalize3d for the unknown40 loop on the 440 base 626 (retail's x87 order, the
// scale products one instruction short). In the frame-0x8a0 forms the lockstep count is lost at two places: the unknown40
// loop's `inv * i` product is one byte short of retail's `i * inv`, which turns the main loop's pad `jmp; lea ecx` into
// one `lea ebx`, and the random path keeps its own epilogue where retail has `je exit; jmp shared test`.
// m3 lane 14 r113 (fast; 0x2605d0, 0x2613d0, 0x2600a0 matched throughout; aligned/masked in brackets, base 440 [290/254]):
// retail's first evaluator pass tests the running result before the table's proc (0x2600a0's own `result && e->proc`
// order: proc load at the head, `test al, al; jne` at the foot). The first pass's test as `possible && proc` 526 [248/216]
// (3077 bytes, retail's length; that loop becomes retail's, the frame stays 0x8a4, site 2 still inlined and the owner
// lookup still a call); that with the sort scratch in its block 518 [199/165] (3057 bytes, frame 0x8a0, first difference
// +0x3b); the first pass as a pointer walk, `possible && e->proc` 604 [252/219] (3077 bytes), `e->proc && possible` 440
// (same code); the pointer walk with the sorted index as long 611 [252/218] (3069 bytes). Lockstep score rises: not kept.
// Finite-distance OR/logical OR/conditional accumulation 585/610/440. Range OR
// after/before invalidation 576/581. Both OR 556, logical finite with range OR 558,
// logical range 791. NOT kept: smallest frame 0x8a4 still exceeds retail's 0x8a0
// and every smaller-frame form raises the score. The call boundaries still differ.
// m3 lane 9 r145 (plain control 440; trials fast unless noted, 0x2600a0 checked each time): retail passes the sort's unused first
// argument as the address of frame 0x14 (the actor offset's dead slot); ours puts that word at 0x88. Retail's 0x2600a0 weighs more at
// the link-time inliner than ours (lane 15 r97), so spellings of 0x2600a0 that keep its 60 bytes were tried, each with the first
// pass here as `function_2600a0(actor_index, context, NULL)`: `!= 0` on the mask test 604, the mask in a named local 604, the
// iterator declared before the loop 604, `&g_44adf0[0]` with `!= NULL` 604, the result through a named local 604 (all 3077 bytes,
// both sites still inlined), an indexed loop 526 (re-measured); spellings that change 0x2600a0's bytes: `!= false` on the proc
// result 705 (plain; 0x2600a0 65 bytes, 15), `result ? true : false` 656 (0x2600a0 65 bytes), `result && proc(...)` 704 (74 bytes).
// None moves the sorted-loop site to a call. Both files restored.
// m3 lane 1 r129 (fast with 0x2605d0, 0x2613d0 and 0x2600a0, all matched throughout; control 440, frame 0x8a8 here against
// retail's 0x8a0; aligned 244/233 = unmatched instructions ours/retail, masked 86/75; body unchanged). Retail packs the two
// flags in one dword (+0xe/+0xf after the two entry pushes) and gives the sort's unused first argument the actor offset's
// dead slot; ours keeps each flag in a dword of its own (+0xb and +0x13) and the sort scratch in a slot of its own. The sort
// scratch declared in the sort's block 440 (same frame, aligned 244/233); the two flags renamed so that their names sort
// together 440 (aligned 246/237: names do not pack them); both 440; the selected index as a long 563 (3084 B); that with
// the scratch in its block 561. The frame's two extra dwords and the two opposite expansion decisions remain.
// M3 lane 14 r125 (fast with 0x2605d0, 0x2613d0 and 0x2600a0, all MATCH; control 440, aligned 292, frame 0x8a8): the sort
// scratch in a block of its own around just the sort call 439 (aligned 291, frame 0x8a4: the scratch then takes retail's
// dead actor-offset slot, `lea ecx, [esp + 0x2c]` as retail); the scratch declared first 440; the two flags declared the
// other way round 440; on the tight-block form the flags as `char` 439 (same code). Diagnostic (a grouping form, match-only):
// on the tight-block form the two flags as one two-element bool array 510 at 3081 B (frame 0x8a0 as retail, aligned 204,
// first difference +0x2a): retail keeps the two flags as adjacent bytes of one cell (+6/+7), ours spreads them over two
// cells (+3 and +0xb), which is the frame's last extra dword. Left there: the small-cell order (flags +0/+1 against +6/+7,
// actor and result swapped) and the two opposite inlining decisions. Body restored.
// M3 lane 12 r154 (fast with 0x2605d0/0x2613d0/0x2600a0/0x262a30, all MATCH each time; control 440, aligned 538 equal): the
// tail's path-data select as a NULL-initialised local and an if 442; that with the sort scratch in its own block 441 (frame
// 0x8a4); the two history resets through one forced-inline helper taking the actor index 628, as a plain inline helper 793
// (3049 B: one site stays a call); the reported owner as `if (owner == actor_index) owner = NONE;` and one store 632.
// Diagnostic (reverted): 1, 2 or 3 dead initialised locals ahead of the flags 442 each (the flags keep their own dwords,
// frame 0x8a8). Read from retail: the unknown40 normalize loads k, j, i and scales `i * inv`, `inv * j`, `k * inv`, where
// normalize_inline loads k, i, j and scales `inv * i` (both sum (i*i + k*k) + j*j); retail calls 0x271300 at its first two
// sites and expands it only in the tail.
// M3 lane 7 r196 (fast with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0; control 440 at
// 3097 B, aligned 246, register/offset-masked 84; body unchanged). Read from retail: 0x262a30 is called out of line only
// from 0x2623a0 and expanded here (0x13e2d0 called); 0x2600a0 is called from 0x260160 and here at the sorted loop. The
// expanded owner lookup takes the address of its by-value reference, which is why retail keeps `result` in memory (frame
// +8, `mov eax, [esp + 0x18]` at the exit) where this build keeps it in EBX. The perpendicular block's remaining operand
// orders are inside the expansion of 0x11e000 (a contributor's finished function: BLOCKED-BY 0x11e000). Tried: the two
// flags declared just before the main loop 772 (3081 B, frame 0x8a4: they are then enregistered, retail clears them in
// memory at entry); the sorted-loop evaluator call and the score test as nested ifs 440 (same code); the sorted loop's
// two break tests as separate ifs 440 (same code); the range read from the field at both multiplication operands, no
// `range` local 632; the random path's history reset through the entry `actor` pointer 786 (3049 B: retail recomputes
// the actor from the saved index offset); `*has_path = false` ahead of the random pick 449. Diagnostic (removed): the
// owner lookup through a file-private copy of the find-and-copy helper 663 (3191 B: 0x13e2d0 is then expanded here,
// where the matched 0x140b20 keeps it a call with the same helper shape).
// M3 lane 14 r131 (fast with 0x2605d0, 0x2613d0, 0x2600a0, all MATCH; fast CAVEATs this function; control 440): the
// written-out first evaluator pass in a block of its own 440 (same code); the two flags in one declaration 440 (same
// code); the sort scratch in a block of its own with the first pass in its own block 439 (frame 0x8a4), with `possible`
// declared ahead of the flags 439; `__forceinline` on 0x262a30's definition 499 (3191 B: 0x13e2d0 expands with it, as
// with `inline`) and 0x2623a0 65 -> 182 (diagnostic, restored at once).
// M3 lane 1 r137 (H2M_FAST with 0x2605d0/0x2613d0 MATCH, 0x1af160 12): the two flags declared and cleared just before the
// main loop 772 (3081 bytes, frame 0x8a4: they then pack into one dword at retail's 0x6/0x7, swapped, and the offset and
// best score take retail's homes; the late clears are positional misses); the sort scratch word in its block 440 (same
// code); `possible` declared with the flags at the top 491 (3113 bytes); the flags declared after the sort scratch 441;
// that with selected and best score assigned after them 440. Retail's low frame: a temporary at 0x0, the flags at 0x6/0x7,
// the result at 0x8; ours a flag at 0x3, the temporary at 0x4, the other flag at 0xb.
// M3 lane 6 r211 (fast with 0x2605d0/0x2613d0/0x2600a0/0x1af160/0x1e1f20; all matched but 0x1af160, which stays 12;
// control 440): re-measured the sort scratch in a block of its own around the sort call 439 (frame 0x8a4); on it the two
// flags in one declaration 439 (same code), declared after the best score 440, the evaluator loop's flag declared at the
// function's top and set before the loop 439 (same code); on main's body the sorted index as `long index =
// sorted_indices[i]` 619 (3085 bytes). The flags still take a dword each (+3 and +0xb against retail's +6/+7).
// M3 lane 6 r216 (fast with 0x2605d0/0x2613d0/0x2600a0/0x262a30, all MATCH; control 440): `source.unknown4c = 0.0f` stored
// before the 0x270590 call (retail's order; 0x270590 writes only the start fields) 439; that with the sort scratch in a block of
// its own around the sort call 438 (frame 0x8a4); the range local read once at the loop top and reused for the limit test
// 810 (3113 B); the final test as `!finite_distance && !within_limit && ...` 440; the chosen position named once for the
// reported copy, the reference and the unknown5b test 796 (3059 B). A two-second LTCG frame lab (this file's unit with the
// callers' and callees' objects) reproduces the 0x8a8 frame and names its homes: within_limit +3, a 4-byte cell shared by
// the loop counters and the normalize spill +4, finite_distance +0xb; the flags pack into one cell (frame 0x8a0 with the
// scoped scratch) when within_limit loses one reference or finite_distance gains one (probes, 575 and 796: the lockstep
// count follows the length, not the frame).
// M3 lane 12 r163 (H2M_FAST with 0x2605d0/0x2613d0 MATCH; control 440): the range read once into `range` for the limit
// test as well (main mixes the local and a field re-read) 810 (3113 B); the two flags' declarations exchanged 440 (same
// code); `within_limit` alone declared just before the scoring loop 758 (3065 B), `finite_distance` alone there 615
// (3081 B); the sort scratch declared at the top ahead of the result 440 (same code). Body unchanged.
// MiniMax R (11-20): score 440 (was 440): no new form; the frame stays 0x8a8 against retail's 0x8a0, the two flags still
// take their own dwords eight bytes apart where retail packs them adjacently at 0x6/0x7, the result still takes the slot
// above the actor where retail puts it at 0x8, and the source and settings still sit four bytes above retail's, so every
// parameter offset moves with the frame.
// M3 lane 1 r146 (H2M_FAST with 0x2600a0/0x2605d0, MATCH; control 440, register- and stack-masked aligned 116; two
// callees flagged as building differently in the reduced image): the sorted loop's break test as two separate `if ...
// break;` statements 440 (same code); the first evaluator pass as `parameters[0x67c] = function_2600a0(actor_index,
// context, NULL);` 604 (3077 bytes, retail's length; masked 117; site 2 still expanded); that with the split break 604;
// the `selected == NONE` return moved after the if/else (retail's random-pick path jumps into the same test as the
// sorted loop's exits) 548 (3061 B, masked 103), with the first pass as the call 617 (3053 B, masked 106). Diagnostics,
// restored: 1-3 folded `count > 0` guards around the sorted loop on this body 440 each (no change); on the first-pass call
// three 607, four 602 (3026 B, masked 86: site 2 then calls 0x2600a0 as retail, leaving retail's inlined owner lookup as
// the length gap), so retail's site 2 sits about four frequency levels lower than ours.
// M3 lane 11 r149 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, all MATCH; control 440): the path state's queued
// count read through the path type's field 440 (same code); the `selected == NONE` test moved after the if/else 548
// (3061 B, re-measured); the first evaluator pass tested `possible && proc` 526 (3077 B, re-measured); both 539 (3053
// B); both with the sort scratch in a block of its own around the sort call 531 (3037 B, first difference +0x3b).
// Body unchanged.
// M3 lane 15 r128 (H2M_FAST with 0x2600a0 MATCH; control 440). Reading of retail: the sorted loop's counter lives in the
// low temporary cell (`inc eax; cmp ax, count` through [esp+0x10]) because 0x2600a0 is called there; that cell then sorts
// ahead of both flags, which pack at +0x6/+0x7. Tried: the chosen position named after the reported copy for the
// reference and the unknown5b test 577 (3096 B); `__forceinline` on this file's declaration of 0x262a30 440 (no effect);
// the sorted loop's body nested under the negated break test with `else break;` 440 (same code), with the first pass as
// the 0x2600a0 call 604 (same as the call alone). Diagnostic, restored: `inline` on 0x262a30's definition 499 (3191 B,
// 0x13e2d0 expands too; 0x2623a0 stays 65). Retail's expanded owner lookup with 0x13e2d0 still a call fits an
// auto-inlined 0x262a30, which its /Ob1 file prevents (a flags question). Body unchanged.
// M3 lane 14 r148 (H2M_FAST with 0x2600a0, 0x2605d0, 0x2613d0, all MATCH; control 440): on lane 15's packed form (the
// within-limit test named once for its two uses, the sort scratch in its own block; re-measured 565, frame 0x8a0, the flags
// at +6/+7 in the opposite order): the flags renamed so their alphabetical order flips 565 (same code, four name pairs);
// the two flag declarations exchanged 563 (3081 B: both flag bytes at retail's +6/+7; `result` still sorts above the
// scalar cells, +0x14 against retail's +0x8); that with the `selected == NONE` return after the if/else 563 (3061 B); with
// the first evaluator pass as `function_2600a0(actor_index, context, NULL)` 489 (3057 B, first +0x3b); both 503 (3037 B).
// Diagnostic (held form, restored): the exchanged form with `inline` on 0x262a30's definition 519 (3191 B; 0x13e2d0
// expands too, 0x2623a0 65): the actor takes retail's home and only result/selected stay swapped, so retail's slot order
// fits the owner lookup's expansion adding references to `result`.
// M3 lane 12 r181 (H2M_FAST with 0x2605d0/0x2613d0 MATCH; control 440): `result` declared at the chosen reference's
// read, the two early returns returning g_470fa0 622 (3082 B); the best score declared at the top of the sorted path
// 636; the count-0 history reset as a counted `for` over the six-byte slots 800 (3114 B); both history resets through
// one file-local helper, forceinline 628 (3097 B), plain inline 793 (3049 B). Still BLOCKED-BY 0x262a30 (retail
// expands the owner lookup here; its /Ob1 file allows that only with `inline` on its definition, a held form).
// M3 lane 7 r224 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, all MATCH each run; control 440 at 3097 B, aligned 292,
// register-and-slot-masked 132). Read from retail: every failing path ends in one shared exit (`mov eax, [result]` and
// the epilogue), and the random path's success jumps into the sorted path's `selected` test while its failure jumps to
// that exit, the jump-threaded shape of a failure that clears the selection ahead of one shared test. Forms: the random
// path's failure as `selected = NONE;` with the `selected == NONE` return after the if/else 550 at retail's 3077 B
// (aligned 283, masked 121); plus the first evaluator pass as the existing 0x2600a0 call 600 (3050 B, 244/115); plus the
// sort scratch in a block of its own 583 (3050 B, frame 0x8a0 as retail, first difference +0x2a, 197/110); plus the
// within-limit test named once for both uses (lane 15 r124's form) 418 (3050 B, 210/114), with the flag declarations
// exchanged 418 (same code); without the inline expansion of 0x262a30 the length gap is the owner lookup's. Leave one
// out of those five (clear, shared test, call, scoped scratch, named test): without the clear 503 (3037 B), without the
// shared test 473, without the call 528 (3077 B), without the scoped scratch 456 (frame 0x8a4), without the named test
// 583; subsets: shared test, call and named test 515; call, scratch and named test 489; call and named test 505 (3077
// B); named test alone 582; shared test and named test 582. Not kept: the 418 needs all five, and the scoped scratch (a
// declaration moved into a block) and the cleared selection tested later are match-only forms; the named test is a
// `sete` byte where retail branches directly. Diagnostic (held form, restored): `inline` on 0x262a30's definition on
// the 418 form 519 (3144 B; 0x13e2d0 expands with it, 0x2623a0 stays 65). Frame map of the 583 form (allocator view):
// the flags pack at +0/+1 with the scalar cell above them, where retail has the loop counter's cell at +0 and the flags
// at +6/+7; retail's cell needs more references than either flag (retail's owner-lookup expansion puts its result local
// in that cell). Left on the 418 form: the unknown4c store's place, two x87 square orders in the unknown40 loop, the
// scale operand sides, the perpendicular block's subtract order, and the named test's `sete`. Body unchanged.
// M3 lane 11 r165 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x2623a0,
// 0x260160 and 0x25f7b0; control 440 at 3097 B, aligned 246). Retail's first evaluator pass is 0x2600a0's own loop
// (proc in EDX, `call edx`, the result tested at the bottom) with `push 0`, so it is the 0x2600a0 call expanded by the
// link, and its tail is 0x271300 with two NULL arguments expanded; main's body writes both out by hand. Re-measured: the
// first pass as that call 604 (3077 B, aligned 214); with the tail as the 0x271300 call too 527 (3077 B, aligned 209).
// On that two-call form: the random-pick test held in a named bool 527 (same code); the index fill counted by a `long`
// 537 (3057 B); the selection as `if (!evaluate) continue; if (score > best)` 527 (same code); the two break tests as
// separate ifs 527 (same code). On main's body the index fill counted by a `long` 575. Diagnostics with folded
// `count > 0` guards on the first-pass call form (removed at once): around the sorted-loop call's own block (1 to 3)
// nothing changes; around the sorted loop 2 or 3 keep the expansion and 4 make it a call (602 at 3026 B); without the
// index-fill loop 2 are enough, so a counted loop ahead of a site raises it by about one and a third levels; around
// both evaluator sites 3 keep both expanded, 4 call both, and 3 plus one three-way `||` guard expand the first and call
// the second as retail does: retail's sorted path sits between 3 and 3.4 levels colder than ours. Guards around the
// whole body turn the vector helpers into calls (2682 B), so the difference is in the sorted path only. Retail's two
// flag bytes have 4 and 3 references, as ours; what packs them is the sorted loop counter's cell gaining the owner
// lookup's result. Still BLOCKED-BY 0x262a30. Body unchanged.
// In round 641, the flags still take distinct frame words. Result and selected index names 440; index, score and sort
// workspace names 440; sorted array scoped to selection 440; path records after the empty-count return 440; in-range
// continue 440; finite comparison before invalidation 480; default reference as two members 780; chosen reference as
// two member assignments 577. The sorted evaluator still expands and the owner lookup remains a call. Body restored.
// M3 lane 16 r187 (h2m fast with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30 and 0x13e2d0, all MATCH each run; control 440 at
// 3097 B, aligned 293, register-and-slot-masked 136; lane 7 r224's five-piece lead rebuilt 418 at 3050 B, aligned 211 /
// 116; body unchanged). Frame view: the loop counter's cell (the sorted loop's `i` with three short-lived temporaries,
// 13 references) has a density between the two flag bytes' (4 and 3 references), which is what keeps them a dword
// apart; retail's cell also holds the expanded owner lookup's result and sorts ahead of both. The owner lookup written
// in place (0x262a30's two statements, with a copy of its file-local table helper; a helper body by hand, diagnostic)
// on main 645 (3175 B), on the lead 519 (3144 B): the link then expands 0x13e2d0 as well, exactly as with `inline` on
// 0x262a30's definition, where retail keeps it a call, so the in-place form is no way round the held inline. The owner
// store as an if/else (retail stores in each arm through a reloaded pointer) on main 639 (3102 B), on the lead 443
// (3055 B, aligned 209 / 113), on the lead with the in-place lookup 535 (3158 B, aligned 208 / 96). Still BLOCKED-BY
// 0x262a30, and the expansion would also need 0x13e2d0 to stay a call at that site.
// M3 lane GB r10 (fast with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, all MATCH; control 440, 3097 B, frame 0x8a8):
// wrapping the body after `if (count == 0)` in `else` 755 (3081 B); that with the first evaluator pass as `function_2600a0(..., NULL)`
// 533 (3057 B, frame 0x8a4, `count` then takes EBX in the main loop as retail), plus single-exit `selected = NONE` / `if (selected != NONE)`
// 797 (3050 B, 0x8a4), plus `0x271300` tail 781 (3050 B, 0x8a4); `count == 0` else + first pass call + `0x271300` tail 608 (3057 B, 0x8a4);
// `count == 0` else + single exit + `unknown4c` before `0x270590` 788 (3058 B, `count` in EBX); `if (count != 0) ... else` 767 (3072 B);
// sorted-loop break conditions in the `for` header 595 (3113 B), with first pass call 530 (3081 B, 0x8a4, `count` in EBX), with `count == 0`
// else + flipped main test + first pass call 603 (3065 B, 0x8a4); nested post-loop check 706 (3081 B, 0x8a4), with first pass call 728
// (3057 B, 0x8a4); pointer-stepped main loop 582 (3097 B); flipped main-loop test, `length_sq3f` in main loop, typed `s_type_967e20` fields,
// `distance_squared < range * range`, flipped post-loop `if`/`else`, flipped random/sorted `if`/`else` 440 each (same code; flipped
// random/sorted + first pass call 604, 3077 B, 0x8a4). Site 2 still expands 0x2600a0 in every form. Body unchanged.
// M3 lane 5 r250 (fast with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30 and 0x13e2d0; control 440, frame 0x8a8): the sorted
// loop's index as a `long` 617; the limit test reading the range local instead of the field again 810; one `delta`
// vector for both distance blocks of the main loop 631; the range read at each use of its square (no local) 632; the
// owner store as `if (owner == actor_index) owner = NONE;` then one store 632. Body unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 3 r315 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, all MATCH each run; control 440): the owner select
// as `owner == actor_index ? NONE : owner` 440; the range read ahead of the squared distance 440; the score test spelled
// `position->score + context->unknown680 <= best_score` 440 (same code each); `best_score` declared ahead of `selected` 441;
// the squared range named once (`range_squared`) 578. Body unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 15 r153 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30 and 0x13e2d0, all MATCH; control 422, frame
// 0x8a8): the path state's count read through the typed `unknownae` member 422 (same code); the finite flag tested
// before it is set (diagnostic of the packing lever) 544 (frame 0x8a4), with the sort scratch in its own block 524
// (frame 0x8a0: the two flags then share one cell at +2/+3 where retail has +6/+7 above the inlined owner lookup's
// four-byte temporary, which this build lacks); the within-limit flag tested before it is set 475 (3113 B), with the
// scoped scratch 475 (frame 0x8a4). Retail keeps `count` in EBX across the main loop where this build keeps `scratch`
// there. Body unchanged; still BLOCKED-BY 0x262a30.
// M3 lane GA r28 (16 fast trials with 0x2605d0/0x2613d0/0x2600a0/0x262a30/0x13e2d0/0x260060/0x2600e0 all MATCH; control
// 422 at 3097/3077 B, frame 0x8a8, aligned 156, masked 111): `+0x4c` read ahead of `0x270590` 421 (-1, under bar); drop
// `distance_squared` local 422 (same code), drop `length` too 630; inline `dot` in `if` without range 632; range after
// `dot` test 422; first evaluator pass via existing `function_2600a0(actor_index, context, NULL)` 606 (3077 B, frame
// 0x8a4, packs bool flags at +0xa/+0xb and moves `count` into EBX); tail `0x271300` before `if (selected != NONE)` 578
// (masked 107); first pass + tail + early `+0x4c` 527 (3077 B, frame 0x8a4, masked 101); `if (selected != NONE)` return
// tail 538 (3056 B, 775/775 insns), with helper calls 550 (3048 B, frame 0x8a4, masked 95); sorted nested breaks 531;
// sorted bool stop 541; `if (count == 0)` else helpers 550; `if (count > 0)` main loop 575; second evaluator nested `if`
// 527; `+0x55` via `normalize3d` 626. Remaining -29 B gap is opposite cross-file inlining (retail inlines 0x262a30 and
// calls 0x2600a0 at site 2; this build does the reverse). Body unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 2 r162 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, all MATCH; control
// 422 at 3097 B): the main loop's range read once ahead of the loop 812 (3113 B); `selected` and the sorted index as
// long 565 (3084 B); the identity fill's index as long 577; the two sort globals set in the other order 422 (same code);
// the reported entry copied by aggregate assignment in place of memcpy 422 (same code). Re-read: with the first pass
// as the existing 0x2600a0 call (606, 3077 B) site 2 still expands 0x2600a0 and 0x262a30 stays a call, so the length
// match there is not retail's inlining. Body unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 5 r258 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, all MATCH each run; control 422; the screen
// CAVEATs this function, so read these as relative): the target object chosen by a ternary 469; the sorted entry as
// `positions + index` 422 (same code); `*has_path = function_2715a0(scratch);` 754 (3081 B); the first evaluator pass
// in the helper's own pointer-walk text (`possible && e->proc`, e++) 606 (3077 B, the same code as the 0x2600a0 call);
// the random pick handed to 0x260160 through `positions` 422 (same code). The tail block is 0x271300's body with NULL
// location and settings plus the 0xb6-byte copy (the call measured 578 earlier). Body unchanged; still BLOCKED-BY
// 0x262a30 (its /Ob1 file keeps it a call where retail expands it; the extra frame cell is its result).
// M3 lane 4 r276: 422 -> 421 from the sort call alone: the sort is now a member of the sorter object of
// include/array_sort.h, which takes no frame word (frame 0x8a4 from 0x8a8, retail 0x8a0).
// M3 lane 14 r175 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0 and 0x30bf0, all MATCH each run;
// control 421 at 3097 B, aligned 279, stack-masked aligned 156). Reading of retail's per-site expansion: it calls the
// vector normalise 0x30bf0 in the first direction loop (the else-if arm) and expands it in the second, expands 0x2600a0
// for the NULL-position pass and calls it in the sorted loop, expands 0x262a30 and 0x271300 (two NULL arguments) in the
// tail and leaves 0x13e2d0 a call; this build is one step more eager at every site it can expand. Tried: the first
// evaluator pass as the 0x2600a0 call re-measured on the member-sort base 605 (3057 B, masked 156); diagnostic, 0x2600a0's
// definition moved into this file (same flags) with that call 605, with the hand-written pass 421 (same code both: the
// sites' expansion does not depend on the evaluator sharing a file with this function); the second direction loop
// through the existing 0x30bf0 860 (2985 B: it stays a call under its no-inline declaration), without the loop's flag
// test 842 (3001 B), without the count-0 block 895, with the count-0 block reduced to its return 909 (still a call each
// time); diagnostic, 0x30bf0 without its no-inline declaration 884 at 3154 B, with the second loop calling it 887 at
// 3154 B (both direction loops then expand it, where retail expands only the second); the second loop through the
// header's normalize3d 628 (masked 159). The second loop's block needs 0x30bf0's own text expanded there, which its
// no-inline declaration rules out: BLOCKED-BY 0x30bf0 for that block, with 0x262a30's expansion still the length gap.
// GB41 (28 fast trials + plain check with 0x2605d0/0x2613d0/0x2600a0/0x262a30/0x13e2d0/0x260060/0x2600e0/0x25f7b0/0x260160
// all MATCH): kept 421 -> 311 plain (310 fast, 3061/3077 B, +0x3b, frame 0x8a0, al 176 -> 135, mk 121 -> 98) by calling
// existing helpers `normalize3d` in the 0x55 loop (all 35 insns match retail verbatim once frame reaches 0x8a0),
// `function_2600a0(actor_index, context, NULL)` at pass 1 (packs bool flags, fixes frame 0x8a4 -> 0x8a0, puts count in EBX),
// `function_271300(path, NULL, NULL, &source, 0)` in the tail (all 52 tail insns match verbatim), and retail's `if/else`
// owner store. Ablations (fast): `normalize3d` alone 628, pass-1 call alone 605, both 313 (3057 B, 0x8a0), + `unknown4c`
// before `0x270590` 310, + `0x271300` tail 596, + `if/else` owner 307 (3062 B, al 133, mk 96; without `unknown4c` reorder
// 310); single-exit `if (selected != NONE)` with `selected = NONE` on `!0x260160` reaches 269 fast (272 without `unknown4c`
// reorder; al 116, mk 76, exact `je epilogue; jmp cmp selected, -1`, NOT kept: 3039 B moves length further from retail
// while 0x262a30 stays out of line); `chosen` pointer on HEAD 578, inline `dot3f` in `if` 434, diagnostic inlined owner
// lookup on the single-exit form 531 (3101 B, al 104, mk 64; site 2 still inlines 0x2600a0).
// GA45 (19 fast trials + 1 pragma diag + plain confirm with 0x2605d0/0x2613d0/0x2600a0/0x262a30/0x13e2d0/0x260060/0x2600e0/0x25f7b0/0x260160
// and flippers 0x185be0/0x1c4590/0x24cf66 MATCH; control 311 plain / 310 fast): KEPT 311 -> 298 plain (297 fast, 3061/3077 B,
// +0x3b, frame 0x8a0, al 135 -> 125, mk 90 -> 84) by calling existing `basis_dot_xzy(&delta, &delta)` (`include/vector_products.h`)
// in the `parameters[0x618]` squared-distance block (matches all 15 retail x*x+z*z+y*y instructions verbatim). Other trials on 311/298
// (fast): `length_sq3f` at 0x618 or both 310/310; `basis_dot_xzy` at both 440 (3078 B, breaks CSE with 0x11e000); direct range square
// 509 (with `basis_dot_xzy` both 499, with `length_sq3f` inline 509); `chosen` pointer after `reported_entry` 595, across all three 790;
// single return via `else` + `goto done` 811 (3030 B); `early_out` bool local for pass 1 543 (3078 B); diagnostic inlined owner lookup
// via `0x13e2d0` 621 (3189 B, `0x13e2d0` expands too, confirms owner slot puts result/bools/selected/best_score at retail homes and
// auto-tail-merges both early returns; + xzy + early `unknown4c` 611). On 297: `distance_squared < range * range` 297 (same code),
// `< direct * direct` 511, split sorted breaks 297, nested sorted `if` 297, direct `positions[index]` 503, `unknown4c` before `0x270590`
// 294 (-3, statement order, not kept), diag `#pragma inline_depth(1)` 297.
// M3 lane 7 r250 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x25f7b0 and
// 0x260160; control 297 fast, 298 plain). Retail has two epilogues (the count-0 exit and one shared by every other exit),
// and its random path jumps on success to a `selected == NONE` test shared with the sorted path. Kept: the sorted path's
// NONE return replaced by one `if (selected != NONE)` block around the tail after the if/else, 298 -> 266 plain (3036 B,
// first difference +0x2a); the shared test written as an early return there 289 (3041 B). Still differing: the random
// failure keeps an epilogue of its own because our final result sits in EBX where retail's lives in memory (0x262a30
// expanded, its key's address taken), so the two returns do not merge, and the frame homes follow from that. Tried on the
// kept form: the squared range named 609; the range read twice in the test 527; the 0x260160 test as an empty success arm
// with the return in the else 265 (same code); the owner store as one conditional expression 618; the history reset as a
// forceinline helper shared by the count-0 and random paths 265 (same code). Diagnostic: the failed check setting
// `selected = NONE` (a flag) with the shared test 252 fast.
// M3 lane GA r52 (14 untried fast trials on the 266 base with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0,
// 0x260060 and 0x2600e0 MATCH; control 265 fast / 266 plain, al 154, mk 104, 3036/3077 B): random pick in a local
// `random_selected` assigned to `selected` inside `if (0x260160)` 336 (3023 B, al 147, mk 100: drops the duplicate
// epilogue, moves `selected` to retail's +0x1c, emits `je epilogue; jmp selected_check`, plus one `mov [esp+0x1c], edi`);
// `return g_470fa0` on random failure 292 (3053 B, al 151, mk 109: also moves `selected` to +0x1c); flipped random/sorted
// if/else 265; double-nested break ifs in sorted loop 316 (3033 B, site 2 still expands 0x2600a0); post-count0 body in
// `else` 265, with `random_selected` local 336; shared `delta` across 0x618 and main range check 355; flipped
// `within_limit` branch 527; renamed 4-byte locals 265; split break ifs + `continue` on !0x2600a0 265; `range` read
// before `delta` 265; direct x*x+y*y+z*z in main loop 458 (3021 B); sorted loop as `while` 265; `long i` in index fill
// 321. Body unchanged.
// M3 lane 16 r215 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0, all MATCH;
// control 265 fast, 266 plain): `source.unknown4c` stored before the 0x270590 call 262 (-3); the owner looked up from
// `positions[selected].reference` 314; both 311. Diagnostic: the sorted path (index fill, sort, first pass, sorted loop)
// as a file-local helper returning the pick stays out of line when plain `inline` (1188) and, as `__forceinline`, gives
// 781 with the sorted-loop site still expanded, so a helper boundary does not explain retail's call there. 0x11e000 now
// matches; its expansion here still subtracts and sums i, k, j where retail's goes j, k, i. Body unchanged; still
// BLOCKED-BY 0x262a30.
// M3 lane GA r55 (15 valid fast trials with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0
// MATCH; control 265 fast / 266 plain, 3037/3077 B): length_sq3f at main loop only (keeping basis_dot_xzy at 0x618) 265;
// renaming result/selected/best_score 265; s_actor_view local 265; typed context-> bools 588 (3046 B, frame grows to
// 0x8a4 and unpacks flags); scoping sorted_indices + sorter in else 609 (3037 B); scoping settings in both path blocks
// 265; `<` comparisons for within_limit/finite_distance 265; dropping one-use length local 265 (262 with early
// source.unknown4c); reusing range at both tests 609 (3053 B, frame 0x8a4); normalize_inline in 0x55 loop 615 / main loop
// 525 (3069 B); random pick local with else return result 343 (3023 B); long index in sorted loop 536 (3032 B). Body
// unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 2 r181 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0, all MATCH;
// control 265 fast, 266 plain): the main loop's test as `distance_squared < range * range` 265 and the squared distance
// computed in the test without its local 265 (same code each: retail loads the range after the three squares, ours
// before them); the sorted loop as a positive test around the evaluation with the break in its else 316 (3033 B, the
// evaluator still expanded there). Diagnostics: a guard on the sorted loop's own count 302 (3053 B, the site stays
// expanded, so it is not that site's frequency); `inline` on 0x262a30's definition on this base 626 (3182 B, 0x13e2d0
// expands with it; 0x2623a0 and 0x261280 stay matched). Body unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 2 r183 (fast screen with 0x2600a0, 0x262a30, 0x2623a0 and 0x13e2d0, all MATCH each run; control 265 fast).
// Both opposite expansions are site-frequency decisions: with `inline` on 0x262a30's definition (held form), four
// nested `count > 0` guards around the sorted loop and the owner test as `reported_owner && ...` repeated five times
// (diagnostics, match-only), the sorted-loop site becomes a 0x2600a0 call and 0x13e2d0 stays a call inside the
// expanded owner lookup: retail's 3077 B, 252; with the random failure as `selected = NONE;` 136; plus `unknown4c`
// stored before 0x270590 133 (left: result's frame home, the range load after the squares, the expanded 0x11e000's
// row order, the sorted loop head and two scheduling ties). The owner site needs both (four guards alone 628, the
// repeated test alone 626). Frame: retail's result sits at +8 below selected, so it has as many packing references
// as selected (7): `if (selected == NONE) return result;` after the if/else and the tail's 0x56 step as `if
// (!parameters[0x56]) return result;` with the random failure kept as `return result;` give every home retail's
// (first difference +0x568, 243 at 3080 B: the random return then keeps its own epilogue); with `selected = NONE;`
// there 197 (result 6 references, below selected). The count-0 path setting and returning result 197, returning it
// 769; guards around the whole sorted arm instead 239 (both evaluator sites then calls) or 642; three loop guards
// 650 (site expanded); the 0x55 normalize loop dropped (diagnostic) 900 or in an always-inlined helper 326, the index
// fill dropped with two guards 635 or with the sort in an always-inlined helper 326/630: loops ahead of the site do not
// set its level. Result as a long (diagnostic) 439. Body unchanged; the guards and repeated test are steering, so a
// natural source shape for the colder sorted path is still open (BLOCKED-BY 0x262a30 for the held inline).
// M3 lane 11 r201 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0, all
// MATCH each run; control 265 fast, aligned 173): the target point named once for its six uses 781 (3053 B); the
// actor position named once for the main loop's two uses 269 (the expanded 0x11e000 still sums i, k, j where retail
// goes k, j, i); both 784; the two direction loops through an element pointer like the main loop 609;
// `source.unknown4c` set ahead of 0x270590 (the order of matched 0x261280 and 0x1b3590) with the named actor
// position 266. Body unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 7 r263 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0 and 0x262a30, all MATCH each run; control 265 fast,
// aligned 173, masked 98). The count-0 path returning `result` (same value) 807 (first difference +0x7: `actor` moves
// home); that with the random failure as `selected = NONE;` 803; that with `source.unknown4c` stored ahead of 0x270590
// 808; the picked entry through a named pointer for its reference and its +0x5b flag (retail keeps that pointer at
// +0x24) 609; the reported entry copied by aggregate assignment in place of memcpy 265 (same code). Body unchanged;
// still BLOCKED-BY 0x262a30 (its /Ob1 file keeps it out of line here) and the sorted-loop 0x2600a0 site (expanded here,
// called in retail).
// M3 lane 1 r204 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0 and 0x262a30, all MATCH each run; control 265 fast):
// `source.unknown4c` stored ahead of 0x270590 alone 262; the range field read at each use in the main loop's test 527,
// with that store 524; the sorted loop's exit test as two `if (...) break;` statements 265 (same code, the 0x2600a0
// site stays expanded); `if (selected == NONE) return result;` ahead of the selected block alone 288 (3042 B). Body
// unchanged; still BLOCKED-BY 0x262a30.
// M3 lane 11 r208 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30 and 0x11e000, all MATCH each run; control
// 266 at 3036/3077 B, aligned 171, register-and-stack-masked 95; body unchanged). Worked the two main-loop differences
// that do not come from the blocked expansions. (1) The expanded 0x11e000 block: retail loads the target's j and k,
// then i, and sums the projection k, j, i; this build loads i and k, then j, and sums i, k, j. The compiler's operand
// ranks (read from two builds) show the sum is ordered by product rank, highest first, and a product's rank is
// (higher operand + 2 * lower operand + 0x30) mod 0x10000 on the operands' symbol numbers. The i product pairs the
// first members of the helper's difference (0x15860) and of this function's delta (0x13f00), stays under the wrap
// (0xd690) and sorts first; the j and k products pair members split off later (0x15a80 and up), wrap (0x1030,
// 0x10f0) and sort after it. Retail's order is the i product wrapped as well, so that block's order is a symbol-count
// effect and not a spelling of the call; the squared length just above it (i, k, j in both builds) limits how far
// the delta's own number can move. Tried: one delta declared at the loop top for both blocks 356 (aligned 195, masked
// 111), declared at the function's top after the sorter or ahead of the result 356 (the same code); the outer delta
// declared ahead of the 0x618 block with the block's own kept, and the two as separately named vectors declared at
// the loop top in either order, 266 (same code each: where a local is declared does not number it). Diagnostics
// (unused locals ahead of the body, removed at once): 20, 110, 150 or 200 uninitialised ones 266 (same code, they
// take no number); initialised to zero, 1 to 12 of them 266 (same code), 16 and 24 289 (aligned 193, masked 107: the
// expansion's perpendicular rows and its fallback arm's rows leave retail's order), 26 275 (aligned 181), 28 266 (the
// control's code again), 30, 32, 40, 110 and 140 529 (3046 B, frame 0x8a4, first difference +0x2: the projection rows
// take retail's j, k, i loads and k, j, i sum, but the frame and the delta's own rows move), 170 and 220 535. With 24
// the delta's number is 0xf00 higher and the helper's locals 0x900 lower, so the numbers move in blocks with the
// whole body's count and no plain offset suits every row; the count will change again with the two expansions below.
// (2) The range load: retail computes the three squares with XMM1 as their scratch and loads the range into XMM1
// after them; here the range is loaded first and the squares use XMM2. The square through a file-local inline helper
// (`square_real(range)`), the same with the field read as its argument and no local, and that with the comparison
// turned round 266 (same code each); `!(distance_squared >= range * range)` 268. Still BLOCKED-BY 0x262a30 (retail
// expands the owner lookup here) and the sorted-loop 0x2600a0 site (expanded here, called in retail).
// M3 lane 16 r234 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0, all MATCH
// each run; control 266 at 3036/3077 B, aligned 171, masked 95). Retail's expanded owner lookup stores its NONE result
// in a stack cell, calls 0x13e2d0 (key pushed, table in EBX), keeps the `&result != NULL` test unfolded and copies the
// node's data with `rep movsd`/`movsb`; its random failure jumps to the one shared epilogue. Forms on today's tree: the
// tail as `if (selected == NONE) return result;` plus `if (!parameters[0x56]) return result;` ahead of the path step
// (round 183's frame form) 302 (3050 B); the NONE early return alone 289 (3041 B); the 0x56 early return alone inside
// the selected block 307 (3048 B); one `short i` declared beside the best score for all seven loops 275 (same length,
// aligned 181); one shared index for the index fill and the sorted loop only 528. Body unchanged. Still BLOCKED-BY
// 0x262a30's expansion with 0x13e2d0 left a call (with `inline` on 0x262a30 this link expands 0x13e2d0 too: the
// link-time inliner's limit, not a source form) and the sorted-loop 0x2600a0 site (its file is another lane's this
// round).
// M3 lane 15 r192 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30 and 0x13e2d0, all MATCH; control 266 at
// 3036/3077 B). Frame packer reading: our two flag bytes pack first (4 and 3 references) and the result home sits at
// the top of the 4-byte group (4 references), where retail has the flags at +6/+7 and the result at +8, so retail's
// result carries more references (the expanded owner lookup, BLOCKED-BY 0x262a30, as before). Forms in the owner
// block: `*reported_owner = owner != actor_index ? owner : NONE;` 619 (3031 B); `if (owner == actor_index) owner =
// NONE;` then one store 318 (3031 B); the lookup stored through the out pointer and compared there 315 (3034 B);
// `selected` as long 356 (3027 B); the two history resets through one two-caller file-local inline 855 (2988 B).
// Body unchanged.
// M3 lane GB r68 (12 compiled trials, fast with 0x2605d0/0x2613d0/0x2600a0/0x262a30/0x13e2d0/0x260060/0x2600e0/
// 0x11e000/0x260160 all MATCH; control 266 at 3036/3077 B, +0x2a, al=173, mk=152): swapped if/else in main loop
// (0x11e000 first) 266 and nested post-loop `actor[0x5e8]` guard 266 (same code each); swapped 0x618/0x53 loop
// if/else + early `source.unknown4c = 0.0f` 263 (al=171, mk=150; -3 from statement order, under bar); dropping
// `path` local in `parameters[0x56]` tail 270; `entries[selected]` memcpy + nested `actor[0x3f2]` guard 270;
// `bool stop` sorted loop 304 (3054 B); deep-nested sorted loop (`if (position->score > best_score)` inside
// `if (function_2600a0(...))`) 317 (3032 B, site 2 still expands 0x2600a0); `basis_dot_xzy` in main loop 458
// (3052 B); ternary `target_object` + `*has_path = function_2715a0(scratch)` 588; 2-use `score` local in sorted
// loop 610; `for (long i = 0; i < 4; i++)` history resets 726 (3078 B); reusing `actor` in history resets 858
// (2988 B). Still BLOCKED-BY 0x262a30 and site-2 0x2600a0 inlining. Body unchanged.
// GA r73 (12 compiled untried fast trials with 0x2605d0/0x2613d0/0x2600a0/0x262a30/0x13e2d0/0x260060/0x2600e0/0x11e000/
// 0x260160/0x2623a0/0x261280 all MATCH; control 266 at 3036/3077 B): post-count0 `else` + nested positive sorted loop
// 317 (3032 B, site 2 still expands 0x2600a0), + `unknown4c` in `for` condition 312 (3048 B); split `0x67c` nested break
// 266 (same code, with post-count0 `else` 266); direct `i*i + k*k + j*j` distance_squared (`>` or `<`) 462 (3020 B),
// inline without `distance_squared` 396; `for (short i = 0; i < 4; i++)` history resets 590 (3046 B); nested post-loop
// `0x5e8` guard 266 (same code); `while` sorted loop 266 (same code); diagnostic `inline` on `0x262a30` + post-count0
// `else` + nested sorted loop 610 (3169 B, `0x13e2d0` still expands), + `selected == NONE`/`!parameters[0x56]` early
// returns 364 (3155 B, `al=283, mk=80`, snaps `result`/`within_limit`/`finite_distance`/`selected`/`best_score` homes to
// retail, `0x13e2d0` and site-2 `0x2600a0` still expand). Still BLOCKED-BY 0x262a30 and site-2 0x2600a0. Body unchanged.
// M3 lane 4 r310 (fast with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x11e000, 0x260160,
// 0x2623a0 and 0x261280, all MATCH; control 266 at 3036/3077 B, aligned 171, masked 93): the sorted index as `long
// index = (short)sorted_indices[i];` 322 (3032 B); read without the cast 266 (same code); the sorted loop's counter
// `long` 320 (3045 B); the index fill loop's counter `long` 322; the position as `positions + index` 266 (same code).
// Retail keeps the sorted loop's counter in a stack cell and the index in SI (stored to `selected` with a dword store);
// ours keeps the counter in EAX and spills the index. Still BLOCKED-BY 0x262a30 and site-2 0x2600a0. Body unchanged.
// M3 lane GA r76 (12 untried clean fast trials + plain confirm with 0x2605d0/0x2613d0/0x2600a0/0x262a30/0x13e2d0/
// 0x260060/0x2600e0/0x11e000/0x260160/0x2623a0/0x261280 and all 3 layout flippers MATCH; control 266 at 3036/3077 B,
// al=310, mk=85): KEPT 266 -> 257 (-9 plain, 3038/3077 B, frame 0x8a0, al=285, mk=65): setting `selected = NONE;` on
// `!function_260160(...)` removes the 16-byte duplicate epilogue and matches retail's `je 0x261264; jmp 0x2610b9` plus
// 48 consecutive instructions verbatim (alone 260, al=287, mk=67), combined with setting `source.unknown4c = 0.0f;` ahead
// of `function_270590(...)` as retail does at 0x2607d0 (alone 263, `0x270590` only writes +0x10..+0x27). Also tried:
// direct `dot3f < range * range` 530 (with `selected = NONE` 530); `distance_squared < range * range` 266 (same code);
// `chosen` pointer after / before `memcpy` 610 / 744 (with `selected = NONE` 610 / 744, + early `unknown4c` 607);
// `short candidate` assigned on positive `function_260160` 338 (3022 B); `return result` in `count == 0` 804; `while`
// sorted loop with `short i = 0;` 260 (same code as `selected = NONE`). Still BLOCKED-BY 0x262a30 and site-2 0x2600a0.
// M3 lane 13 r200 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0, all MATCH;
// control 257 at 3038/3077 B, aligned 73). Forms: the finite-distance test as `position->unknown18 < FLT_MAX` 257;
// the reported entry copied by aggregate assignment 257; the idle-flag clear as nested ifs (selected entry's flag
// inner) 257; the two flags declared in one statement 257 (the 257s the same code); the empty-count history reset
// through the entry actor pointer 804 (first +0xd). Still BLOCKED-BY 0x262a30 (its file is /Ob1, retail expands the
// owner lookup here) and the site-2 0x2600a0 call. Body unchanged.
// M3 lane 2 r200 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0 and 0x262a30, all MATCH each run; control 257).
// Diagnostic, restored: 0x262a30 moved unchanged into the neighbouring /O2 file (no /Ob1) 585 at 3166 B (it and
// 0x2623a0, 0x2628f0, 0x13e2d0 still MATCH): the owner lookup then expands here as in retail, but 0x13e2d0 expands
// inside it as well, while the out-of-line 0x262a30 keeps 0x13e2d0 a call at its top level, so that call is not set by
// this site's nesting alone; with the source's distance pair through an inline setter on top 661 (same decisions).
// Forms: the source's `unknown45`/`unknown48` pair through one file-local inline setter at both sites 257 (same code);
// the source's goal block through one two-site inline helper 605 (the second arm's +0x14/+0x10 store order is lost);
// the random seed as `&g_4e7408->unknown0` 257 (same code); both history resets through the actor view's typed
// `unknown3fe` and `unknown400[]` entries in the same walk 607 (3039 B). Body unchanged.
// M3 lane 7 r277 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0, all MATCH
// each run; control 257 at 3038/3077 B, aligned 144). The hash-table find 0x13e2d0 is called by all five of its retail
// callers, so retail never expands it. Diagnostic (flags, restored): `inline` on 0x262a30's definition with `/Ob1` on the
// hash table's file 625 at 3115 B: the owner lookup then compiles to retail's block exactly (the 0x13e2d0 call, the
// unfolded `lea ecx; test ecx, ecx`, `rep movsd`/`movsb`) while 0x1e280, 0x140b20, 0x2628f0 and 0x2623a0 still MATCH;
// the 38 bytes over retail's length are the sorted-loop 0x2600a0 site, still expanded. Forms: the direction block's
// source set-up through 0x1f90f0's path-source initialiser (a file-local copy for the screen) 266 (one squared-length
// product row of the expanded 0x11e000 flips); `if (selected == NONE) return result;` with `if (!parameters[0x56])
// return result;` for the tail 253 (3050 B, aligned 159), with the initialiser as well 262; the NONE return alone 250
// (3054 B, aligned 164); the 0x56 return alone inside the selected block 246 (3050 B, aligned 152: a second epilogue
// with the result in EBX, where retail jumps to one shared exit, so not kept); both returns with the random failure
// as `return result;` 299; the count-0 path returning `result` 805. Body unchanged; still BLOCKED-BY 0x262a30 and the
// sorted-loop 0x2600a0 site.
// M3 lane GB r79 (20 clean untried fast trials with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060,
// 0x2600e0, 0x11e000, 0x260160, 0x2623a0 and 0x261280 all MATCH; control 257 at 3038/3077 B, +0x2a, al=141, mk=114):
// passing `positions[selected].reference` directly to `function_262a30` 254 (3041 B, `al=135, mk=111`, under keep bar:
// matches retail's `mov edx, ecx; push edx` setup), + positive direct-line branch first 254, + `const` range 254, +
// store-first `*reported_owner` 256 (`al=137, mk=113`), + `selected == NONE` early return 261 (`al=142, mk=116`), +
// `!parameters[0x56]` early return 245 (3052 B, `al=147, mk=119`, second epilogue: not kept), + `result` assigned after
// `if (reported_owner)` 238 (3057 B, `al=161, mk=132`, duplicates `imul 0x78` index math: not kept). Other forms on 257:
// `range *= range` 607 (`al=146`, flips `0x55` normalize `inv * j`), drop `(double)` cast and `length` local 261
// (`al=146`), `sqrtf` for `unknown2c` 607, `basis_dot_xzy` in main loop 450 (3054 B, `al=230`), positive direct-line
// branch first 257 (`al=139, mk=112`), `unknown4c` test in sorted `for` header 250 (3050 B, `al=159, mk=125`, extra
// sorted-loop load: not kept), `!0x2600a0` `continue` / `bool valid` / nested `0x5e8` / all-nested sorted `if`s 257
// (`al=139, mk=112`), positive nested sorted `else break` 260 (3034 B), drop `path` local in `0x56` tail 261 (`al=146`),
// `position` pointer in `0x54`/`0x55` setup loops 607 (`al=146`). Site-2 `0x2600a0` stays expanded in all 20 trials.
// Body unchanged; still BLOCKED-BY 0x262a30 and site-2 0x2600a0.
// M3 lane GC r18 (16 compiled untried fast trials across 2 batches with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30,
// 0x13e2d0, 0x260060, 0x2600e0, 0x11e000, 0x260160, 0x2623a0 and 0x261280 all MATCH; control 257, 3038/3077 B, +0x2a,
// al=113, mk=41): `positions[selected].reference` directly to `function_262a30` alone, with dropped `length` local
// (keeping `(double)`), with `range` loaded before `delta`, with split/nested sorted `break` + nested `function_2600a0`,
// and with `else if` split `break` all score 254 (3041 B, `al=109, mk=40`, -3, under keep bar); swapped
// `g_51eca0`/`g_51ec9c` store order + `positions[selected].reference` 256 (`al=110, mk=41`); flipped `0x5e8` condition,
// `positions[selected]` in `0x260160`, typed `context->unknown51..618` bools, pre-increment `++i` in all 7 loops, and
// `<=` + swapped `best_score`/`selected` assign all tie 257 (`al=113, mk=41..42`); `result` assigned before
// `if (reported_entry)` 272 (3023 B, `al=118, mk=55`); `prop_index` two-use local 525 (`al=117, mk=45`); direct
// `*has_path = function_2715a0(scratch)` 529 (3022 B, `al=141, mk=53`); scoped `s_path_source` in its 3 blocks 607
// (`al=119, mk=45`); reversed ternary `*reported_owner = owner == actor_index ? NONE : owner` + direct reference 609
// (3036 B, `al=117, mk=47`). Site-2 `0x2600a0` stays expanded and main-loop `range` load stays hoisted above the three
// squares in all 16 trials. Body unchanged; still BLOCKED-BY 0x262a30 and site-2 0x2600a0.
// M3 lane 5 r300 (H2M_FAST with the evaluator, owner-lookup and hash-table peers, all MATCH each run; control 257).
// Call-site rating: the main loop and the 0x54 loop as `while` give retail's evaluator call pattern (first pass
// expanded, sorted-loop site a call) 622 (2998 B); the index fill as `while` alone 257, the main loop alone 257, both
// 661 (2951 B), with the 0x55 loop instead of 0x54 661. On 622: `inline` on 0x262a30's definition 600 (3118 B: 0x13e2d0
// then expands inside the owner lookup); plus `/Ob1` on 0x13e2d0's file (retail calls it at all five sites) 163 at
// retail's 3077 B with every peer matched; plus `if (selected == NONE) return result;` ahead of the tail 42, `if
// (!parameters[0x56]) return result;` ahead of the path step 42, both 37 (frame retail's except result/selected/actor:
// result has 6 counted references against selected's 7). On 37: the random failure as `return result;` 239/250 (own
// epilogue); the count-0 path as `return result;` 767; result assigned ahead of the reported-entry copy 170; the lookup
// key through the selected position 495; one delta for both blocks 41; the range unnamed 479, read ahead of the dot 37,
// compared with field reads 481; length_sq3f for the distance 37. The 37 form is held as a patch (its `inline` on
// 0x262a30 and the flag are match-only). Left on it: result's frame rank, the range load hoisted above the squares
// (our XMM2 against retail's XMM1), the expanded 0x11e000's product orders and the `mov al, 1` against the 0x680
// store order. Body unchanged.
// M3 lane GA r86 (25 fast trials across 3 batches with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060,
// 0x2600e0, 0x261280, 0x2623a0, 0x2628f0, 0x1e280, 0x140b20, 0x260160, 0x25f7b0, 0x11e000 and 0x1e1c0; control 257
// at 3038/3077 B, +0x2a): verified on the held 37 lead (`T00` 37, 3077/3077 B, `mk=4`) that `/Ob1` on
// `src/fixed_hash_table.cpp` breaks matched `0x1e1c0` (`179`, `75/191 B`, because retail `0x1e1c0` inlines `0x13e270`),
// so bare `/Ob1` on the hash-table file is not viable. On the 37 lead: `if (count <= 0) return result;` fixes all 17
// frame-slot diffs (`fd=+0x568`, first 349 insns byte-exact, 186 at 3077 B from 2-insn `test ax, ax` shift); manual
// `i,j,k` `delta` subtraction recovers retail's `0x11e000` `j,k,i` load and `k,j,i` dot order (`405`, swaps
// `xmm3`/`xmm6`); `distance_squared < range * range` 37; renaming `result` to `a_result` 37 (confirms ref-count 6 vs
// 7, not name order); `goto done` for all three exits 163; `if (!0x260160) return result;` 239 (`+0x568`, 3078 B,
// second epilogue); `short candidate` 275; `delta` `i,k,j` 404; `basis_dot_xzy` 438; `*(real *)(parameters + 0x680)`
// or `context->unknown67c[0]` 479/479; `range_sq` local 562; `chosen` pointer after `reported_entry` 685 (with
// `candidate`/`<`/`basis_dot`/`p680`/`range_sq`/`i,k,j` 637-765). On HEAD (257, all 16 peers MATCH): `chosen`+`p680`
// 257; `0x54` loop as `while` alone or with `0x56` loop as `while` 257/257; `if (count <= 0) return result;` 244
// (3054 B, NOT kept: redundant test of sorted loop's own bound). Body unchanged at 257.
// M3 lane GC r22 (12 compiled untried fast trials with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060,
// 0x2600e0, 0x261280, 0x2623a0, 0x2628f0, 0x11e000, 0x260160 and 0x25f7b0 all MATCH; control 257 at 3038/3077 B,
// +0x2a, al 155, off 119, mk 92; body unchanged): reusing `range` at the post-if `unknown18` compare 629 (3038 B,
// fr 0x8a4: spills `range` across the inner calls; with `length_sq3f` 629); `range * range > dot3f(&delta, &delta)`
// 257 (same code); `delta.i*i + delta.j*j + delta.k*k` 440 (3022 B); shared `s_type_f17a25 *path` across both
// `0x271300` sites 257 (same code); `while` loop subsets: `0x56`+main 257, `0x53`+main 257 (site-2 still expanded),
// all 5 pre-sort loops 661 (2951 B), all 7 loops 997 (2832 B), `0x54`+main + early tail exits 611 (3010 B, fr 0x8a4,
// off 84, mk 77; + reused `range` + shared `path` 541), `0x54`+main + direct `positions[selected].reference` +
// `selected == NONE` early return 620 (3001 B, fr 0x8a4, off 70, mk 69: sorted loop including `call 0x2600a0` matches
// retail except the +4 frame). Still BLOCKED-BY 0x262a30 and Opus-owned 0x13e2d0.
// M3 lane GB r87 (21 compiled untried fast trials across 2 batches with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30,
// 0x13e2d0, 0x260060, 0x2600e0, 0x261280, 0x2623a0, 0x2628f0, 0x11e000, 0x260160 and 0x25f7b0 all MATCH every run;
// control 257 at 3038/3077 B, +0x2a, fr=0x8a0, al=123, mk=77; body unchanged): `0x54`+main `while` with scoped or
// unscoped `i` both 622 (`2998 B`, `fr=0x8a4`, `al=71, mk=48`: sorted loop and `call 0x2600a0` match retail, but
// `sorted_i` merges into the 4-byte cell between `within_limit` and `finite_distance`, splitting the two bools to
// `+0xb`/`+0x13`), + early `selected == NONE`/`!parameters[0x56]` returns + direct `positions[selected].reference`
// 609 (`3012 B`, `fr=0x8a4`, `al=79, mk=57`); `0x54`+`0x56`+main and `0x54`+`0x53`+main `while` 661 each (`2951 B`,
// both `0x2600a0` sites called); `0x54`+sorted, `0x54`+`0x55`, `0x54`+`0x53`, `0x54`+`0x56` `while` (without main)
// and `memcpy` for `position->unknown1c` all 257 (same code); positive direct-line + dropped `length` + direct
// `positions[selected].reference` 254 (`3041 B`, `al=117, mk=78`, -3 under keep bar); `!(range * range <= d)` 259;
// `selected == NONE` early return + random failure returning `g_470fa0` 289 (`3070 B`); `target_object` `if/else`
// 353; `*(real *)(parameters + 0x680)` + swapped sort globals 524; `context->unknown67c[0]` 525; manual `i,j,k` /
// `i,k,j` `delta` 563/563 (`3032 B`, `fr=0x8a4`); `s_actor_view` tail 567 (`fr=0x8a4`); `const` `request` range 607;
// `if/else` setting `parameters[0x67c]` 239 (`3058 B`, `al=129, mk=83`: NOT kept, adds an extra branch absent in
// retail). Still BLOCKED-BY 0x262a30 and Opus-owned 0x13e2d0.
// M3 lane 7 r283 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x11e000,
// 0x260160, 0x2623a0, 0x261280, 0x2628f0 and 0x25f7b0, all MATCH each run; control 257 at 3038/3077 B, 65 rows with
// registers and offsets masked, the first the main loop's range load ahead of the three squares, retail's after
// them). Forms on this body: the range bound by const reference 257; the compare written `distance_squared < range *
// range` 257; the range read at the loop top, ahead of the delta 257 (the same code each: the load stays above the
// squares); one delta declared ahead of the 0x618 block and shared by both blocks 358; the distance through
// length_sq3f 257 (same code). Body unchanged; still BLOCKED-BY 0x262a30 and 0x13e2d0 (another lane's).
// M3 lane 8 r291 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30 and 0x13e2d0, all MATCH; control 257). Frame
// reading: with the frame over 0x80 the slots sort by density; the result (3 references) lands at +0x2a, where retail
// keeps it at the bottom beside the inlined owner lookup's NONE default and copy buffer. Forms: the sorted loop's index
// read as a `long` 518 (3033 B); the reported owner through one conditional expression 613 (3033 B); the result declared
// just ahead of the selection block 579; the sorted loop's break as two tests 257; the reported entry copied by
// aggregate assignment 257 (same code each). Body unchanged.
// M3 lane 6 r301 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060 and 0x2600e0, all MATCH
// each run; control 257, aligned 142, register-and-stack-masked 73). The main loop's range load: retail evaluates the
// three squares first and loads the range after them, the order of a test with the squared distance on its left and
// the field read on its right. A diagnostic second use of `distance_squared` (a dummy store, removed) 496 puts the
// load after the squares, so in main's form the one-use distance is folded into the test behind the range local's
// load. Forms: `distance_squared` and `range` declared bare and assigned in two statements 257; the range assigned
// inside the test 257 (same code each); the field read at both operands with no range local 525, with the distance
// written in the test as well 525 (the load then moves ahead of the last delta row); the test turned round with the
// field read at both operands, `dot3f(&delta, &delta) < r * r`, 527 with or without the distance local (the main
// loop's block is then retail's row for row, but the 0x55 loop's `inv * j` product flips and the main loop's head pad
// follows it); that with an element pointer in the 0x54 loop 527, in the 0x55 loop 248 (aligned 134, masked 71), in
// both 248; the field reads with the 0x55 element pointer but the test not turned round 257; the turned test through
// a const reference to the field 248 (no element pointer needed); the 248 form with the 0x680 clear written inside
// the first-pass call's context argument 248 (same code: retail's `mov al, 1` ahead of that store stays). LEAD 248,
// not kept: the gain needs the test's operands exchanged, an operand order, which is match-only, and the reference
// form is match-only as well. Body unchanged; still BLOCKED-BY 0x262a30 and the sorted-loop 0x2600a0 site.
// M3 lane 16 r249 (fast screens with the 15 peers above, 0x1e1c0, 0x13e270, 0x140b80, 0x13e210, 0x13e1a0, 0x13e320,
// 0x226b0 and 0x1c79e0; control 257; body unchanged). Lane 5's held 37 form rebuilt: 37 at 3077/3077 B, 43 rows
// different once aligned, 13 masked, 0x1e1c0 lost (179) as GA r86 found. New: with `inline` on 0x13e270's
// definition as well, 0x1e1c0 matches again under the hash-table file's `/Ob1` and all 23 peers match (0x260670
// still 37), so the flag's one known loss has a remedy; the flag and both `inline` keywords stay match-only. The
// frame on that form: the frame packer orders the 4-byte cells by reference count, selected 7, the actor 6 and
// result 6, where retail has result lowest, then selected, then the actor. The random failure as `return result;`
// (one more reference) gives retail's frame at once (first difference +0x568, aligned 37) but its own epilogue
// (239 at 3078 B, where retail has `je` to the shared return and `jmp` to the tail, the `selected = NONE` shape).
// Other spellings: a copy of result as the lookup key 562 (aligned 51); `return result;` at the end of the path
// block 37, the tail with its test un-nested and two returns 37 (same code, adjacent returns merge and count
// once); the chosen position through a pointer after the reported-entry copy 685 (3057 B); the 0x5b flag read
// through the entries parameter 479 (aligned 47). So what is missing is one counted reference to result that
// leaves no code. HELD as a patch, not kept. Still BLOCKED-BY 0x262a30 and 0x13e2d0 (their expansion here needs
// the keyword and the file flag).
// M3 lane GD r42 (13 compiled untried clean-main fast trials with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0,
// 0x260060, 0x2600e0, 0x260160 and 0x25f7b0, all 9 MATCH each run; control 257 at 3038/3077 B, +0x2a, fr=0x8a0,
// ins=769, al=104, mk=61; body unchanged): reversed `<` comparisons for `unknown18`, negated `0x5e8` counter branch,
// `0x56`+`0x54`+`0x55` `while`, and `0x53`+`0x54`+`0x55` `while` all tie 257 (same code each); swapped random/sorted
// arms 256 (3036 B, al=125, mk=79, -1 under bar and worse aligned); positive `if/else break` in sorted loop 260
// (3034 B); direct `sqrt` + `normalize3d(&delta)` without `length` local 261 (3038 B); 2-use `prop_ref` + ternary
// `target_object` 590 (3038 B); scoped `sorted_indices`+`sorter` inside `else` 607 (3038 B); all 4 pre-main loops
// as `while` (keeping `main` as `for`) 622 (2998 B, fr=0x8a4, al=68, mk=37: turns site-2 `0x2600a0` into a call);
// `chosen` pointer at top of `if (selected != NONE)` 744 (3022 B); plain `for` history resets 751 (3080 B); reusing
// `actor` in history resets without `actor_get` 874 (2972 B, fr=0x898). Still BLOCKED-BY 0x262a30 and 0x13e2d0.
// M3 lane 13 r214 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x11e000,
// 0x260160, 0x2623a0, 0x261280, 0x2628f0 and 0x25f7b0, all MATCH each run; control 257 at 3038/3077 B, +0x2a, aligned
// 143, masked 76). Forms on main's body: the scoring loop reading `positions[i]` at each use with no element pointer
// 624 (3048 B, first +0x2); the count-0 arm fetching the actor again into the entry `actor` local 261; the tail's path
// step with the scratch cast written at both uses (no `path` local) 261 (the same code as the one before: one local
// fewer turns the 0x55 loop's j and k scale products round, so those two products follow the function's local count);
// the 0x54 loop through an element pointer 257 (same code); the 0x55 loop through an element pointer 607. Body
// unchanged; still BLOCKED-BY 0x262a30 and the sorted-loop 0x2600a0 site (both are expansion decisions).
// M3 lane GC r45 (15 untried compiled single-file fast trials with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0,
// 0x260060, 0x2600e0, 0x11e000, 0x260160, 0x2623a0, 0x261280, 0x2628f0 and 0x25f7b0, all 13 MATCH each run; control
// 257 at 3038/3077 B, +0x2a, fr=0x8a0, al=164, mk=64; body unchanged): reversed `owner == actor_index` two-store
// `if/else`, `selected == NONE` and/or `!parameters[0x56]` `goto done;` tails, and `while` subsets `main`+`sorted`,
// `0x54`+`0x55`+`0x56`, and `0x53`+`0x55`+`0x56` all tie 257 (site 2 stays expanded); direct
// `positions[selected].reference` to `0x262a30` + `owner ==` + `goto done;` 254 (`3041 B`, -3 under keep bar);
// `parameters` cast directly from `request` 525 (`3038 B`, flips `0x55` `inv * j`); named `real d2 = function_11e000(...)`
// 607 (`3038 B`); `while` subsets `0x55`+`main` and `0x54`+`0x55`+`idx` both 661 (`2951 B`, `fr=0x8a4`, cool both
// `0x2600a0` sites); single-return `if (count == 0) ... else ...` 790 (`3038 B, +0x25`); `0x54`+`main` `while` or all 4
// pre-main `while` combined with `r301`'s `dot3f < r * r` + `0x55` ptr both 622 (`2998 B, fr=0x8a4, al=202, mk=35`:
// leaves only the unexpanded `0x262a30` block, 2 loop-head pads, 1 `0x55` `inv * j` flip and 1 `mov al, 1` swap). Still
// BLOCKED-BY 0x262a30 and 0x13e2d0.
// M3 lane GC r47 (12 untried compiled single-file fast trials with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0,
// 0x260060, 0x2600e0, 0x11e000, 0x260160, 0x2623a0, 0x261280, 0x2628f0 and 0x25f7b0, all 13 MATCH each run; control
// 257 at 3038/3077 B, +0x2a, fr=0x8a0, al=164, mk=64; body unchanged): sorted-loop `continue` on `!function_2600a0`
// and `position->score + context->unknown680 <= best_score` tie 257 (same code); `if (selected == NONE) return result;`
// 250 (`3054 B, al=184, mk=75`, -7 under keep bar and worse aligned/adds epilogue, moves `result` `+0x30 -> +0x20`);
// `*reported_owner = NONE;` default 258 (`3036 B`); random failure `return result;` 263 (`3036 B`, moves `result` to
// `+0x20`); random history `= result` 327 (`3022 B`); `chosen` pointer after `reported_entry` copy 607 (`3038 B`, +
// `count == 0` `return result;` 472); `count == 0` `return result;` 805 (`3038 B, +0x7`, keeps `result` in `EDI` across
// `count == 0`, ruling it out as the missing counted reference), history `= result` 789, both 819 (`3022 B`), `count ==
// 0` + random `return result;` 809. Still BLOCKED-BY 0x262a30 and Opus-owned 0x13e2d0. Body unchanged at 257.
// M3 lane 5 r309 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x11e000,
// 0x260160, 0x2623a0, 0x261280, 0x2628f0 and 0x25f7b0, all MATCH each run; control 257 at 3038/3077 B, aligned 113,
// masked 82). Reading: matched 0x260160 evaluates one position with the sorted loop's own sequence (0x618 test and
// 0x25f7b0, the 0x50 store, then 0x2600a0), and retail's sorted loop keeps that order with the position in EBX, the
// counter in a stack cell and the index in SI. Forms on the sorted arm's declarations: one counter shared by the
// index fill and the sorted loop 525; the best score declared at the sorted arm's top 387 (+0x16); declared just
// ahead of the sorted loop 342 (3047 B); the index and position declared at the arm's top and assigned in the loop
// 257 (same code); the shared counter with the arm-scope best score 596. Body unchanged; still BLOCKED-BY 0x262a30
// and the sorted-loop 0x2600a0 site (both expansion decisions).
// M3 lane GB r119 (15 untried compiled clean single-file fast trials across 2 batches with all 13 matched peers
// 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x11e000, 0x260160, 0x2623a0, 0x261280,
// 0x2628f0 and 0x25f7b0 MATCH and 0 caveats every run; control 257 at 3038/3077 B, +0x2a, fr=0x8a0, al=106, mk=67;
// body unchanged): direct `positions[selected].reference` to `function_262a30` alone 254 (3041 B, al=100, mk=66, -3
// under keep bar; with swapped `!within_limit && parameters[0x15]` 260); typed 6-byte history slot struct, existing
// named `s_type_967e20` context flags, inverted 0x64c loop `if`, positive direct-line branch alone, `+= 1` fail
// counter, nested sorted-loop `function_2600a0` `if`, `best_score < position->score` with `best_score` stored first
// (mk=68), block-scoped `settings`, and nested `actor[0x3f2]` clear all tie 257 (3038 B); swapped `parameters[0x618]
// && parameters[0x46]` 260 (3038 B); block-scoped `source` (alone or with `settings`) 607 (3038 B, al=114, mk=73);
// reusing `actor` in `count == 0` reset alone 804 (3038 B, +0xd). Still BLOCKED-BY 0x262a30 and Opus-owned 0x13e2d0.
// M3 lane 15 r211 (reduced-image fast trials with the same 13 matched peers MATCH every run; control 256 at
// 3039 B, al=144, mk=78): sorted-loop test as `if (position->unknown4c && !(...)) { ... } else break;` 257 (3038
// B, same code); owner as one `*reported_owner = owner != actor_index ? owner : NONE;` 613 (3033 B); `result` read
// before the `reported_entry` copy 272 (3023 B); `long index = (short)sorted_indices[i];` 262 (3034 B); the two
// sorted-input globals stored in the other order 259 (3038 B); `context->unknown680` cleared before the sort 267
// (3038 B). Body unchanged; still BLOCKED-BY 0x262a30 and the sorted-loop 0x2600a0 site.
// M3 lane 8 r299 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x261280,
// 0x2623a0, 0x2628f0, 0x1e280, 0x140b20, 0x260160, 0x25f7b0, 0x11e000, 0x1e1c0 and 0x13e270, all MATCH each run;
// control 257). Lane 5 r300's held 37 form rebuilt (main and 0x54 loops as `while`, `inline` on 0x262a30 and 0x13e270,
// `/Ob1` on the hash-table file, both early `return result;` exits): 37 at 3077/3077 B, aligned 44. On it: the path
// step nested with its own `return result;` ahead of the final one 37 (same code); the main loop's range test turned
// round through a const reference to the field, `dot3f(&delta, &delta) < range * range` (r301's 248 form on main), 28
// (aligned 36: the range load moves below the three squares as in retail, all peers still MATCH). On 28: the nested
// path return 28, the distance kept as a named local 28 (same code each), the delta written as three subtractions 402
// (3061 B), the result declared first 32 (+0xd), the selection declared ahead of the result 30. Frame reading on 37
// (the same rows at 28): result counts 6 references (its initialiser, the result store, the key read and three
// returns) where the selection counts 7 and the actor 6, so the packer orders selection, actor, result where retail has
// result, selection, actor; result needs one more counted reference with the selection at six, or two more. Left on
// 28: those three homes, 0x11e000's expanded load and dot order (retail loads j, k, i and sums k, j, i), and the
// `mov al, 1` ahead of the 0x680 clear. The 28 form is HELD as a patch (r299): its loops, both `inline` keywords, the
// file flag and the reference are match-only. Body unchanged; still BLOCKED-BY 0x262a30 and the sorted-loop 0x2600a0
// site.
// M3 lane 4 r326 (H2M_FAST with 0x2605d0, 0x2613d0, 0x2600a0, 0x262a30, 0x13e2d0, 0x260060, 0x2600e0, 0x260160,
// 0x25f7b0 and 0x11e000, all MATCH each run; control 257 at 3038/3077 B, aligned 142, masked 73). Forms: the result
// declared and set to the null reference just ahead of the tail 579 (+0x2); the selection as a long 326 (3031 B); the
// random arm's path flag cleared after the history reset 342 (3022 B); the 0x46 arm's target fields written through a
// byte pointer to the source's target block 260 (3039 B); the source radius read into a local ahead of the memset 257
// (same code). Body unchanged; still BLOCKED-BY 0x262a30 and the sorted-loop 0x2600a0 site.
// M3 lane 2 r220 (fast screen with 0x2605d0, 0x2613d0, 0x2600a0 and 0x262a30, all MATCH each run; control 257): both
// 0x270750 location arguments cast after the conditional, `(long)(flag ? &field : NULL)`, 257; the two 12-byte delta
// vectors given distinct names (the 0x618 block's alone, the main block's alone) 257/257 (the same code each: a name
// does not renumber the expanded 0x11e000's operands); `selected` declared just ahead of the random/sorted test 795
// (3022 B, first +0x2); `result` declared ahead of the actor 261 (first +0xd). Body unchanged; still BLOCKED-BY
// 0x262a30 and the sorted-loop 0x2600a0 site.
// andrewnakas lanes HC-HF (reduced image with r299's peers 0x2605d0, 0x2613d0, 0x2600e0, 0x261280, 0x25f7b0, 0x11e000
// and 0x140b80; without 0x25f7b0 the sorted loop passes `context` in EAX and the same source reads 44): every inline
// decision is retail's with both loops as `while` (the sorted-loop 0x2600a0 site final 71, a call; the first-pass site
// 70, expanded), `inline` on 0x262a30 (final 56) and `#pragma auto_inline(off)/(on)` around 0x13e2d0 alone (retail
// calls 0x13e2d0 at all six sites; interchangeable with r299's /Ob1 plus inline 0x13e270), with the eight peers
// matching; with the const-reference range test and two early `return result;` this is 28 (first difference +0x27).
// Forcing three decisions on that form gives a byte MATCH (frame + rank alone 2): (1) frame homes: result needs a
// seventh reference that emits no code, a fourth `return result;` merged into the shared load at +0xbf4 on the
// 0x260160-failure edge, which retail lays out as a branch to the shared return (`je 0xbf4; jmp 0xa49`); written as `if
// (!function_260160(..)) return result;` the frame homes are retail's but the return is laid out as the fall-through
// with its own epilogue (230); (2) rank: the v.i*delta.i product must rank below the other two so the expanded 0x11e000
// dot sorts k, j, i (respelling the sum j, k, i gives that order but moves the colouring, 394); (3) schedule: the 0x680
// store, the inlined `mov al, 1` and `mov edi` tie at priority 3 and code order puts the store first. No natural form
// found yet for any of the three.
// @retail 0x260670
s_reference __stdcall function_260670(long actor_index, s_2605d0_request const *request,
	s_261d20_entry *entries, short count, s_261d20_entry *reported_entry, long *reported_owner, byte *scratch, bool *has_path)
{
	byte *actor = (byte *)actor_get(actor_index);
	s_type_967e20 *context = (s_type_967e20 *)request;
	byte *parameters = (byte *)context;
	s_type_b36ac5 *positions = (s_type_b36ac5 *)entries;
	s_reference result = g_470fa0;
	bool within_limit = false;
	bool finite_distance = false;
	short selected = NONE;
	real best_score = 0.0f;
	s_path_source source;
	s_path_settings settings;
	long sorted_indices[512];
	c_array_sorter sorter;
	*has_path = false;
	((byte *)g_4f55d0)[3] = true;
	if (count == 0)
	{
		byte *history_actor = (byte *)actor_get(actor_index);
		*(short *)(history_actor + 0x3fe) = 3;
		byte *history = history_actor + 0x402;
		long remaining = 4;
		do
		{
			*(s_reference *)history = g_470fa0;
			history += 6;
		} while (--remaining);
		return g_470fa0;
	}
	if (parameters[0x618] && parameters[0x53])
	{
		if (parameters[0x56])
		{
			for (short i = 0; i < count; i++)
				function_260530((s_reference_candidate_view *)&positions[i], (s_reference_direction_request *)parameters);
		}
		else if (*(long *)(parameters + 0x64c) != NONE)
		{
			memset(&source, 0, sizeof(source));
			source.radius = *(real *)((byte *)function_1e4a50(*(long *)(actor + 0x54)) + 4);
			source.unknown04 = actor[0x3e4];
			source.object_index = NONE;
			source.unknown0c = NONE;
			source.unknown4c = 0.0f;
			function_270590(&source, (s_type_c3b527 *)(parameters + 0x650), *(long *)(parameters + 0x64c));
			source.unknown45 = true;
			source.unknown48 = 20.0f;
			function_1f9240(actor_index, &settings);
			byte *buffer = ai_scratch_buffer_get();
			function_271300((s_type_f17a25 *)buffer, NULL, &settings, &source, 0);
			function_2715a0(buffer);
			for (short i = 0; i < count; i++)
			{
				s_type_b36ac5 *position = &positions[i];
				if ((position->unknown58 && parameters[0x5a]) || (position->unknown59 && parameters[0x58]))
					function_260530((s_reference_candidate_view *)position, (s_reference_direction_request *)parameters);
				else
					function_270750(buffer, position->definition->unknown14, (s_actor_point_target *)position->definition,
						&position->unknown28, 0, parameters[0x54] ? (long)&position->unknown34 : 0);
			}
			ai_scratch_buffer_release(buffer);
		}
	}
	else if (parameters[0x54])
	{
		for (short i = 0; i < count; i++)
		{
			vector3d_from_points3d((point3f *)(parameters + 0x620), &positions[i].position, &positions[i].unknown34);
			function_30bf0(&positions[i].unknown34);
		}
	}
	if (parameters[0x55])
	{
		for (short i = 0; i < count; i++)
		{
			vector3d_from_points3d((point3f *)(parameters + 0x620), &positions[i].position, &positions[i].unknown40);
			normalize3d(&positions[i].unknown40);
		}
	}
	if (!parameters[0x56])
	{
		function_1f90f0(actor_index, &source);
		source.unknown45 = true;
		source.unknown48 = *(real *)(parameters + 0x1c);
		if (parameters[0x46] && parameters[0x618])
		{
			long target_object = NONE;
			if (*(long *)(parameters + 0x664) != NONE)
				target_object = prop_ref_get(*(long *)(parameters + 0x664))->object_index;
			source.unknown28[0] = true;
			*(point3f *)(source.unknown28 + 4) = *(point3f *)(parameters + 0x620);
			*(long *)(source.unknown28 + 0x10) = target_object;
			*(real *)(source.unknown28 + 0x14) = *(real *)(parameters + 0x4c);
			source.unknown44 = !parameters[0x50];
			*(real *)(source.unknown28 + 0x18) = *(real *)(parameters + 0x48);
		}
		else if (*(short *)(actor + 0x358) > 0)
		{
			source.unknown28[0] = true;
			*(point3f *)(source.unknown28 + 4) = *(point3f *)(actor + 0x370);
			*(real *)(source.unknown28 + 0x14) = *(real *)(actor + 0x36c);
			*(long *)(source.unknown28 + 0x10) = *(long *)(actor + 0x360);
			source.unknown44 = true;
			*(real *)(source.unknown28 + 0x18) = 10.0f;
		}
		function_1f9240(actor_index, &settings);
		function_271300((s_type_f17a25 *)scratch, NULL, &settings, &source, 0);
		if (function_2715a0(scratch))
			*has_path = true;
	}
	for (short i = 0; i < count; i++)
	{
		s_type_b36ac5 *position = &positions[i];
		if (parameters[0x618])
		{
			vector3f delta;
			vector3d_from_points3d((point3f *)(parameters + 0x620), &position->position, &delta);
			position->unknown30 = basis_dot_xzy(&delta, &delta);
		}
		vector3f delta;
		vector3d_from_points3d((point3f *)(actor + 0x238), &position->position, &delta);
		real distance_squared = dot3f(&delta, &delta);
		real range = *(real *)(parameters + 0x1c);
		if (range * range > distance_squared)
		{
			if (!parameters[0x56] && !(position->unknown58 && parameters[0x5a]) && !(position->unknown59 && parameters[0x58]))
				function_270750(scratch, position->definition->unknown14, (s_actor_point_target *)position->definition,
					&position->unknown18, (long)&position->unknown2c, parameters[0x51] ? (long)&position->unknown1c : 0);
			else
			{
				position->unknown2c = (real)sqrt((double)function_11e000((point3f *)(parameters + 0x620), (point3f *)(actor + 0x238), &delta));
				real length = normalize3d(&delta);
				position->unknown18 = length;
				if (parameters[0x51])
					position->unknown1c = delta;
			}
		}
		if (*(real *)(parameters + 0x1c) > position->unknown18)
			within_limit = true;
		else
		{
			position->unknown4c = false;
			if (FLT_MAX > position->unknown18)
				finite_distance = true;
		}
	}
	if (!within_limit && !finite_distance && !parameters[0x56] && !actor[0x264] &&
		(*(long *)(actor + 0x28c) == NONE || (*has_path && count > 0 && *(short *)(scratch + 0xae) < 8)))
		++*(short *)(actor + 0x5e8);
	else
		*(short *)(actor + 0x5e8) = 0;
	if (parameters[0x15] && !within_limit)
	{
		selected = random_index((dword *)g_4e7408, count);
		*has_path = false;
		byte *history_actor = (byte *)actor_get(actor_index);
		*(short *)(history_actor + 0x3fe) = 3;
		byte *history = history_actor + 0x402;
		long remaining = 4;
		do
		{
			*(s_reference *)history = g_470fa0;
			history += 6;
		} while (--remaining);
		if (!function_260160(actor_index, (s_prop_search *)context, &entries[selected]))
			selected = NONE;
	}
	else
	{
		function_260060(actor_index, count, context, positions);
		for (short i = 0; i < count; i++)
			sorted_indices[i] = i;
		g_51ec9c = count;
		g_51eca0 = positions;
		sorter.sort_4byte(sorted_indices, count, (t_reference_compare)function_2600e0, NULL);
		context->unknown680 = 0.0f;
		parameters[0x67c] = function_2600a0(actor_index, context, NULL);
		for (short i = 0; i < count; i++)
		{
			short index = (short)sorted_indices[i];
			s_type_b36ac5 *position = &positions[index];
			if (!position->unknown4c || (parameters[0x67c] && best_score >= position->score + context->unknown680))
				break;
			if (parameters[0x618])
				function_25f7b0(actor_index, context, position);
			position->unknown50 = position->score;
			if (function_2600a0(actor_index, context, position) && position->score > best_score)
			{
				selected = index;
				best_score = position->score;
			}
		}
	}
	if (selected != NONE)
	{
		if (reported_entry)
			memcpy(reported_entry, &positions[selected], sizeof(s_type_b36ac5));
		result = positions[selected].reference;
		if (reported_owner)
		{
			long owner = function_262a30(result);
			if (owner != actor_index)
				*reported_owner = owner;
			else
				*reported_owner = NONE;
		}
		if (actor[0x3f2] && !actor[0x220] && !positions[selected].unknown5b)
			actor[0x3f2] = false;
		if (parameters[0x56])
		{
			function_1f90f0(actor_index, &source);
			s_type_f17a25 *path = (s_type_f17a25 *)scratch;
			function_271300(path, NULL, NULL, &source, 0);
			memcpy(path->unknown140d4, parameters + 0x6a0, 0xb6);
			*has_path = true;
		}
	}
	return result;
}
