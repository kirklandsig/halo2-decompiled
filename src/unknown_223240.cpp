// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include "globals.h"
#include "local_players.h"
#include <string.h>
#include <math.h>

struct short_rect
{
	short v0, v1, v2, v3;
};

struct short_rect_pair
{
	short_rect a, b;
};

struct s_223240
{
	long field_0, field_4, field_8;
	byte field_c[0x74];
	byte field_80[0x30];
	short_rect field_b0, field_b8;
	byte field_c0[0xf4 - 0xc0];
	real histogram_range[2][3]; // current and smoothed low, high and average
	real *histogram;
	long histogram_index;
	dword frame_count;
};

struct s_2f800_source;
struct s_2f800_size;
struct s_2f800_view;
struct s_223080;
struct s_223081;
struct s_unknown_13bf00;
struct s_223241
{
	byte field_0[0x358];
};
s_223241 g_4e9c8c[4];
extern s_unknown_13bf00 *g_510c50;
struct s_unknown_485a88
{
    byte flag;
    short_rect_pair rects;
};
extern s_unknown_485a88 g_unknown_485a88;
#define g_485a8a (g_unknown_485a88.rects)
extern long g_4e6470, g_4e64a0;
extern byte g_485ac2;
extern real g_5234dc;
typedef char assert_render_view_size[(sizeof(s_223240) == 0x118) ? 1 : -1];

#define INITIAL_RENDER_VIEW { 0, 0, 0, {0}, {0}, {0}, {0}, {0}, \
	{ { 0.0f, 0.75f, 0.4f }, { 0.0f, 0.75f, 0.4f } }, NULL, 0, 0 }
s_223240 g_47f0f8 = INITIAL_RENDER_VIEW;
s_223240 g_47f210[5] =
{
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW,
	INITIAL_RENDER_VIEW, INITIAL_RENDER_VIEW
};
#undef INITIAL_RENDER_VIEW

void function_2f800(s_2f800_view *, s_2f800_source const *, s_2f800_size const *, s_2f800_size const *);
void __stdcall function_2c8a0(byte const *);
void function_2b5d0(long mode, long count, long players, long layout, s_223240 const *source);
void function_223080(long, long, long, s_223080 *, long, long, s_223081 const *);
bool function_68290(void);
void main_time_wait_for_vblank(void);
void function_13f10(long, long);

// @retail 0x2232a0
void function_2232a0(void)
{
	function_223080(1, NONE, NONE, (s_223080 *)&g_47f0f8, 0, 0, 0);
	function_2c8a0((byte const *)&g_47f0f8);
}

// score 22 (was 47): Terminal stores and lea now match byte-for-byte via split g_47f0f8 + g_47f210[5] with &g_47f210[view_count - 1]; only the 0x2b5d0 dispatch stub's EDX vs EAX count remains (BLOCKED-BY 0x2b5d0).
// M3 lane 7 r208 (H2M_FAST with 0x223240 and 0x2232a0, MATCH throughout; control 47, aligned 20): the terminal record
// indexed `local_0 + 1` (the loop counter, equal to the view count after the loop) 182 (584 B, first difference +0x0); that
// with the stub call's count `local_0 + 1` and no view-count local 99 (575 B); the terminal record indexed `local_2 + 1`
// 183 (583 B); the view count declared after the loop re-measured 40 (the record base still added before the six stores);
// the terminal call given `local_2, local_3` for the two layout arguments its constant-mode path never reads 47 (same code).
// 0x2b5d0's real body is in src/unknown_023540.cpp, a file another lane holds this round: still BLOCKED-BY 0x2b5d0.
// MiniMax D (11-20, run 131): no new form, no lower score (47): retail folds the record base into the six stores' displacement and forms the pointer with a lea after them, where this build materializes the base early, and the tail's 0x2b5d0 call takes its count in another register and lacks the `mov eax, edx` that retail has before the fstp: BLOCKED-BY 0x2b5d0 (its stub is in src/stubs/lane_k.cpp).
// MiniMax A (11-20): no new form, no lower score (47); retail folds the record base into the six stores' displacement and materializes it with a lea after them, where this build folds every use of the address into the displacement, and the tail's 0x2b5d0 call takes its count in another register (BLOCKED-BY 0x2b5d0, whose stub is in src/stubs/lane_k.cpp).
// Earlier first line (47, was 47): Earlier score 79. Terminal stores still materialize the record base early, and 0x2b5d0's stub uses EDX for the count.
// Earlier measurement 47 (was 47; 79 earlier): Terminal stores still materialize the record base early, and 0x2b5d0's stub uses EDX for the count.
// m3 lane 4 r224: a one-object LTCG screen (this file plus the real objects of 0x223080, 0x2f800, 0x2c8a0, 0x13f10,
// 0x68290, 0x2f6b0, 0x2c490, 0x3f450 and the 0x2b5d0 stub) reproduces the full build's listing exactly (0 rows); against
// retail it leaves 9 aligned rows: the terminal record's `add eax, base` before the six stores (retail folds the base into
// the six displacements and forms the pointer with `lea` just before the type store), the `push eax` of the layout,
// scheduled after the record setup (retail pushes it right after the record-array address, before EAX takes the count),
// and the stub's missing `mov eax, edx`; the last two follow the stub's fastcall convention (BLOCKED-BY 0x2b5d0). Screened,
// all the same code as the body (0 rows from it): the terminal record through a pointer local, a pointer assigned in the
// loop and again for the terminal, a NULL-initialised pointer assigned before the call, `g_47f0f8 + view_count`, an
// inline wrapper taking the index and one taking the pointer; in 0x223080's body (still the same out-of-line code there)
// the type store moved after the two sentinel stores and a named view pointer for 0x2f800: same code. Worse: a walking
// record pointer stepped in the loop 67 rows (the terminal uses the stepped register); 0x223080's two rectangle copies as
// one pair copy 16. Diagnostics: without 0x2f800's object (kept out of line) 83 rows, still no fold; without 0x2f6b0's 14.
// Round 192 (m3 lane 8, fast with 0x223240/0x2232a0/0x223080): the view count declared after the loop, right before the
// terminal record 40 (575 B, but aligned 20 -> 25: the two zero byte stores move off a shared register, the record base
// still forms early; a moved declaration, not kept); the stub call's count written as `local_2 + 1` 47 (same code);
// without the found arm's second `local_5 = 0` 110; the source declared and zeroed inside the loop 47 (same code); the
// terminal record through a reference 47 (same code). Still BLOCKED-BY 0x2b5d0 (its stub drops the count).
// MiniMax B (11-19): no new form, no lower score (47): the terminal record's address is still formed differently
// (this build adds the array's base into the register and stores at [eax + 4] and [eax + 8], retail keeps the scaled
// index in the register and folds the base into the displacement), the tail call's arguments still need 0x2b5d0's own
// body, which is stubbed in src/stubs/lane_k.cpp: BLOCKED-BY 0x2b5d0, and part of the reduced-image count is the
// pushed global addresses, which the reduced image places at other addresses than retail's.
// Earlier first line (47, was 79): Terminal stores still materialize the record base early, and 0x2b5d0's stub uses EDX for the count.
// Earlier 47 (was 79): Terminal stores still materialize the record base early, and 0x2b5d0's stub uses EDX for the count.
// MiniMax C (11-19): no new form, no lower score (47): retail folds the record base into the displacement of the terminal stores (eax keeps the scaled index) where this build adds the base to the index register first, and typing the global's element as the callee's own record type (so the cast disappears) does not change it; the tail call still needs 0x2b5d0's own body: BLOCKED-BY 0x2b5d0 (src/stubs/lane_k.cpp).
// Earlier at 47 (was 79): Terminal stores still materialize the record base early, and 0x2b5d0's stub uses EDX for the count.
// MiniMax C (11-15): no new form, no lower score (79, was 79): retail's outer loop carries a pretest our do-while lacks, the slot scan holds its pointer in EDX and its predicate in CL where ours holds them in ECX and AL, the terminal stores fold the record base into the displacement where ours adds it to the index register, and the tail call still needs 0x2b5d0's own body: BLOCKED-BY 0x2b5d0 (src/stubs/lane_k.cpp).
// MiniMax G (11-14), NOT kept at review (the 47 needs local_5 zeroed twice, at its declaration and again in the found
// arm, a doubled store kept only with a match; the pretested while alone 168, local_5 zeroed once 110; code back to
// main at 79): at 47 (was 79): the outer traversal is now a pretested while whose source pointer is cleared at the loop head and whose found arm assigns the pointer only when the global is set, so the prologue and the whole slot scan now match retail byte for byte. Still differs: the terminal record adds the record base to the index register where retail folds the base into the displacement, retail reloads the view count into EAX before fstp st(0), and the tail call still needs 0x2b5d0's own body: BLOCKED-BY 0x2b5d0 (src/stubs/lane_k.cpp).
// MiniMax E (11-14): no new form, no lower score (90 in this lane's measurement set; the earlier note records 79 under
// its own set): retail's call to 0x2b5d0 takes its two long parameters in another order than the stub's declaration in
// src/stubs/lane_k.cpp allows, and the terminal stores still fold the record base into the displacement where this build
// adds the base to the index register; the declaration's order may not change here, so the call stays as it is.
// MiniMax C (11-14): no new form, no lower score (90): the outer pretest is still missing from our do-while (a pretested while measures 150) and the slot scan still holds its pointer and predicate in ECX and AL; the tail call still needs 0x2b5d0's own body, which is stubbed in another file.
// MiniMax C (11-11): NOT kept (coordinator, 11-11): 0x2b5d0 called as (3, view_count, ...) 79 (was 90); both
// parameters are long, so the swap passes different values: a possible fix to 0x2b5d0's parameter order, kept only
// with a match. On that swapped form: no lower score (79): the terminal stores still fold the record base into the
// displacement in retail where our build adds the base to the index register, and giving the shared
// helper the record index instead of the record pointer gives 106 (578 bytes) with that fold still
// missing, so the pointer form stays. The outer pretest and the slot scan's registers are unchanged.
// MiniMax C (11-10): the tail call now passes the mode first (3, the view count, ...), which is how
// retail calls 0x2b5d0; the fast check gives 79 (575 bytes against retail's 575, was 90). Still differs:
// retail's outer loop carries a pretest our do-while lacks, the slot scan keeps the pointer in EDX and
// the predicate in CL, and the terminal stores fold the base into the displacement where ours adds it.
// MiniMax I (11-09): no new form, no lower score; the fast check gives 90 (575 bytes against retail's 575)
// and the listing confirms what the earlier rounds recorded: retail's outer loop carries a pretest
// (`cmp ebp, edi; jle` at the loop's head, with the bottom test `cmp edi, ebp; jl` jumping back into the
// body), our do-while has no pretest; retail holds the slot pointer in EDX (`lea edx, [ecx + esi*4 + 0xc]`)
// and the predicate result in CL (`setne cl`), ours holds both in ECX and AL; and the whole tail after the
// loop still differs because it needs 0x2b5d0's own body: BLOCKED-BY 0x2b5d0 (src/stubs/lane_k.cpp).
// MiniMax I (11-09): no new form, no lower score; the plain and the fast check both give 90, retail's outer pretest (cmp ebp, edi; jle) is still missing from our do-while and the tail call still needs 0x2b5d0's own body, so the function stays blocked by that stub.
// MiniMax I (11-06): no new form, no lower score; retail's outer loop still has a pretest (cmp ebp, edi; jle) that our do-while lacks, the player-scan base pointer is still EDX in retail against ECX in ours, and the tail call still needs 0x2b5d0's own body: BLOCKED-BY 0x2b5d0 (src/stubs/lane_k.cpp).
// MiniMax H (11-05): no new form, no lower score; the tail still needs 0x2b5d0's own body (a stub in
// src/stubs/lane_k.cpp, another file), and the count clamp and the slot test still differ.
// MiniMax H (11-04): no new form, no lower score; the tail still needs 0x2b5d0's own body.
// NOT kept (coordinator review, MiniMax H 11-13): 90 -> 79 came from declaring 0x2b5d0 __fastcall in this file only
// and calling it as (3, view_count, ...), the reverse of its definition's (count, mode) order in
// src/unknown_023540.cpp: a local prototype that disagrees with the definition (and swaps the values passed). Lead:
// retail passes 3 in ECX and the view count in EDX, so 0x2b5d0's real parameter order/convention is the question
// (BLOCKED-BY 0x2b5d0).
// MiniMax C (11-17): at 47 (was 79): the outer traversal is now a pretested while (retail tests the view count at the loop head and the bottom test jumps back into the body), the source pointer is cleared at the loop head and again in the found arm as retail does (its loop head and its found-arm getter each zero the pointer, the getter's default surviving the inline), so the prologue and the whole slot scan now match retail byte for byte. Still differs: the terminal record adds the record base to the index register where retail folds the base into the displacement, retail reloads the view count into EAX before fstp st(0), and the tail call still needs 0x2b5d0's own body: BLOCKED-BY 0x2b5d0 (src/stubs/lane_k.cpp).
// Earlier at 79 (was 90; 109 before the shared view count): M3 lane 8 r165: 0x2b5d0's formals are now (mode, count, players,
// layout, source) at its disabled definition and this call passes (3, view_count, ...): the same values as before, in the
// order retail's own 0x2b5d0 body needs (with these formals it takes the count in EAX and the mode in ECX, lane 11 r50 and
// lane 2 r55 below) and retail's setup implies (count set up first, mode last); plain 79, 0x223240 and 0x2232a0 match.
// What is left: the outer pretest, the loop-entry source zero and the terminal record's folded addressing, and the tail
// call needs 0x2b5d0's own body (the /Gr stub takes the count in EDX where retail passes EAX): BLOCKED-BY 0x2b5d0.
// On 79 (fast): a pretested `for` 168; that with the view count formed after the loop 117 (retail's pretest and loop
// registers); plus the source NULL at the loop top with no else arms 108; the loop-top NULL on the do-while 125; the found
// arm as `g_4686c4 == NONE ? 0 : ...` 77 (two points, not kept).
// Earlier (90, was 90; 109 before the shared view count): one shared view count now feeds terminal indexing and the tail; the outer
// pretest, loop-entry source zero and terminal registers still differ. The tail call still needs 0x2b5d0's
// own body (it takes the mode in EAX and the count on the stack), which is disabled here and stubbed in
// src/stubs/lane_k.cpp: BLOCKED-BY 0x2b5d0.
// Earlier (109): one-dword frame agrees; the count block, the count/layout join and the layout
// arms now have retail's code: the clamp is the ternary the other player-count clamps use, and the
// loop counter's zero assigned before the layout test keeps the join from being jump-threaded (with
// it anywhere later every count-one path threads straight to the layout stores); the slot scan uses
// the shared local-player predicate (retail's setne/test). Still differs: retail's outer loop has a
// pretest (`cmp ebp, edi; jle`) and keeps count + 1 in EDX for the tail call, but a while loop
// (160/123 with a named view count) moves our EBX save after the pretest, since our tail call
// (BLOCKED-BY 0x2b5d0, below) needs no extra register. Round 83: layout default before the test 167,
// with a for loop 173, with the ternary clamp 162; ternary clamp + early loop-counter zero 133 kept;
// with a while loop 152, named view count 139, both 184; shared slot predicate 124 kept; then while
// loop 160, named view count 137, both 123, slot data as a ternary 122, slot data declared after the
// scan 133. Compile-only screens: count helpers taking the table pointer, the short, both pointers or
// a flag helper, a count defaulted to one at entry, MIN/MAX macros: all thread the count-one edges.
// The tail call is BLOCKED-BY 0x2b5d0: its body is disabled and a /Gr stub takes the count in ECX and the
// mode in EDX, where retail passes the count in EAX and the mode in ECX. Round 73: sibling clamp ternary
// 182; pretested for loop 161; both 183; callee formals mode-first 151 (mode reaches ECX, count EDX).
// Round 97: the existing 0x16a90 predicate for the layout test 151 (identical code); inverted count
// condition 151, with the for loop 161; layout as one ternary 151; count defaulted to one before the
// test 187 (543 bytes); count and layout declared before the scan index 151.
// One-dword frame agrees; count/layout join, slot predicate and terminal/tail allocation still differ.
// Earlier: One-dword frame agrees; common count/layout join, terminal registers and tail convention remain.
// Earlier: count-one paths still bypass the common count/layout join; tail call differs.
// Signed-byte count alone/with player value 169; signed-word layout alone/with normalized selection 174;
// native selected-player value, normalized selection and their combination 151; redundant scan test removed 154.
// count-one join, slot predicate and terminal/callee registers differ;
// byte count 169; layout enum 151; completed ordinal at terminal/dispatch/both 151/158/158;
// direct terminal initializer 151; layout refinement 151; world-layout result 151.
// count-one paths skip the common count/layout join;
// slot-predicate materialization and final initializer residences differ.
// Mode/options receivers, mode result, external count/slot references, typed selected
// record, terminal record reference and both record receivers each 151 (575 bytes).
// Earlier: common count/layout join, slot predicate and terminal registers remain.
// common count/layout join, slot predicate and terminal registers remain.
// Total before layout/scan 172/152; total scan bound 162; two-use mode 151;
// conditional slot result 157; separate scan/result 158; mode/total 162; scan-result/total 156.
// the common count/layout join, slot predicate and terminal reset still differ.
// First/second/both conditional countdown expressions 169/161/167;
// signed-byte/unsigned-word layout 189/174; unsigned-word output ordinal 201;
// signed-byte selection 164; dispatch noinline declaration 151. Original body retained.
// One-dword frame agrees; count-one paths bypass the shared count/layout join, with slot and reset
// allocation gaps. unsigned selected slot 151; word selected slot 157; word view ordinal 201; byte
// view ordinal 167; exact scan bound 175; existing initializer inline 151; completed search result
// 180; word scan and ordinal 157; byte selected slot 164.
// Earlier: count/layout join still threads. First/second/both native
// countdown scalars 151/151/151; prefix countdown publication 151/151/151;
// paired countdowns with int count or int ordinals 151/151. Original body retained.
// chained sentinels 151; native rectangle pair 150; rectangle library copies 150; direct source argument 152; live count field 151; search in for test 151; sentinel chain with rectangle value 150; live count with direct source 152 (fast). Gains of one are rejected.
// count/layout join still threads. First/second/both native
// Nested slot admission/sentinel continue/selected-source value 151/151/151; source admission before normalization 158; nested source 151; continued source 158; sole output cursor 232; native entry address 151 (restored).
// sentinels/mode/rectangles 151; rectangles/sentinels/mode 151.
// rectangles/mode/sentinels 151; mode/sentinels/rectangles 151.
// mode/rectangles/sentinels 151; reversed rectangle pair 151.
// sentinels/mode/reversed pair 151; reversed pair/sentinels/mode 151.
// wide source count 138; wide count result 215; wide layout 174;
// wide selected slot 227; wide output ordinal 195; unsigned byte layout 189;
// unsigned native layout 151; immutable native source count 151. Wide source count worsens aligned rows.
// Round 155: post-traversal terminal index from count as long/dword/short/word/byte
// 159/159/156/156/157; from completed ordinal as long/word/short 153/150/150. One-point gains rejected.
// Whole countdown placements before count/layout/scan, first/second phases
// 01/02/10/11/12/20/21/22: 185/159/185/190/190/159/190/164 (fast).
// Original timer order, count/layout producers, shared initializer and body restored.
// Negative world-rejection bool/byte/short/long in multiple-first layout 151 each;
// single-first layout on those negative-result graphs 168 each. All restored.
// Contiguous eight-byte sentinel fill 152; fill with native rectangle value/library rectangle copies 152/152;
// fill with existing slot predicate alone/rectangle value/copies 151/151/151; fill with plain pretest 170; all 178.
// Every sentinel-fill form also loses the matched initializer caller in the reduced image; all restored.
// Complete occupied byte/short/long/signed-byte results 151 each; complete vacant byte/short/long/signed-byte
// results 151 each. Original slot test and body restored.
// Layout field-test orders flag/state/index, index/flag/state, index/state/flag,
// state/flag/index, state/index/flag and three global-first orders 151 each.
// Existing complete layout query 151; query with ordinary pretest/single-first layout 161/168;
// query with exclusive/conditional clamp 182/182; exclusive clamp with pretest 183;
// native byte layout with query/do/pretest 189/177. Original expanded gate and loop retained.
// Round 221: outer completed-count do/for/while 151/161/161; last-ordinal
// do/for/while 152/169/169; actual output-table boundary do/for 179/195.
// Original count producer and traversal restored.
// Round 248: Split lower-bound phase across mode selection, snapshot/live field
// with original/pretested traversal 152/163/152/163; split upper-bound phase
// counterparts 185/195/185/195. Original count producer and loop restored.
// Coherent ordinary inline dispatch/reset/both 151/151/151; each with existing slot predicate 150;
// force-inline reset alone/with slot predicate 151/150 and loses the matched initializer caller. All restored.
// Round 212: shared raw count drives clamp and layout, short/long with nested clamp
// 167/177; exclusive clamp 146/149 (five/two-point gains rejected); the four with plain for
// traversal 177/178/165/168. Original count producer, traversal and tail contract restored.
// DH round 189: Native equality-bound ordinals: short/word/byte do 201/201/167; short/word/byte
// for 180/180/166; short/word while 180/180. Original signed clamp, ordinal, scan, initializer and
// tail restored.
// Round 81: count clamp as one ternary/with the mode test in the same ternary/if-else chain
// 182/185/182; short count 153; long raw count 153 (fast). Compile-only screens of an inline count
// helper (single or multiple returns), a pin helper and a layout helper taking the count: each still
// threads the count-one edges past the layout test. All restored.
// Round 7 (lane 10): count from a single-exit inline helper 182 (count 4 no longer threads, count 1
// still does); helper with pretested for loop 183; if/else-if clamp in retail's branch order 182;
// named view count (count + 1) after the loop 159; count arms swapped (clamp first) 151. All restored.
// Standard clamp producers: short min/max clamp 181; long min/max clamp 176.
// short max/min clamp 181; long max/min clamp 176.
// short min/max with equality join 181; long min/max with equality join 176.
// short max/min with equality join 181; long max/min with equality join 176.
// All executable forms restored.
// Round 67: the slot data assigned in every arm (no initializer; NULL before the NONE store on the
// empty scan) 109 kept: the found arm is now inline as in retail; NULL after the NONE store 117;
// arms inverted 118; NULL arm + ternary found arm 117/109; initializer + ternary 122; found arm as
// NULL then test 124; a default-NULL inline getter 124; with a pretested while loop 138; the
// pointer declared before the outer loop 109. Activating
// 0x2b5d0's disabled body 127 (it takes the mode in EAX and the count on the stack; retail count
// EAX, mode ECX; its frame does not self-align as retail's `and esp, -8`), with formals
// players/layout/source/count/mode 123; reverted.
// Round 213: byte-source exact do/for/while and last-ordinal do [109, 138, 138, 91];
// native-record-source counterparts [109, 138, 138, 91]. Last-ordinal 91 adds an unmatched
// bound calculation and worsens aligned instructions; restored. Pretest, optional-source and
// tail transport remain.
// Round 87 (fast): slot data NULL at the loop top with no else arms 124 (gives retail's loop-top zero,
// in EDX, but not the found arm's second zero); the NONE store then one ternary 117, one if/else 117;
// the first with a pretested for loop 179, the second 166. 0x2b5d0's file is held by another lane.
// Round 152: slot data NULL at the loop top + default-last ternary in the found arm 122 (NULL lands in
// ECX, retail EAX); NULL then an `index != NONE && g_4686c4 != NONE` guard after the scan 121 (the
// NONE test is not threaded); that ternary form with the pretested for loop 158 (EBX save sinks past
// the pretest: our tail needs no EBX because the stub takes count + 1 in ECX); NULL first in both arms
// 124. The one-use record pointer for the initializer dropped (identical code, kept).
// Round 223: Complete shared successor with staged/direct optional source in do/for traversal 319/168/319/168; with twice-used terminal count 268/113/268/113. Original scan, source, traversal and terminal restored.
// Separate candidate/result on the recovered prefix: long/int with original/pretested
// traversal 106/172 each; short/word counterparts 160/192 each. Three-count gains rejected;
// original scan restored. Outer pretest, optional-source homes and tail transport remain.
// Round 208: advancing native output receiver on the recovered source arms:
// scan-boundary acquisition, numeric/pointer terminal, do/for 111/170/141/192;
// layout-boundary counterparts 130/171/158/192. All restored; outer pretest,
// source homes and outside tail transport remain.
// Round 81: combined entry/found source clears in do/for traversal 124/120; entry clear with
// original arms 109/138; entry clear without the empty-arm store 122/158; entry clear without
// the final null-arm store 123/160. Original source assignments and traversal restored.
// Round 284: native multi-use options receiver with a complete positive layout result,
// bool/byte/short/long on the recovered source graph: do 109 each; pretested for 138 each.
// Original complete body restored; outer pretest, optional-source home and tail transport remain.
// Round 50 (m3 lane 11, fast; 0x2b5d0 now ours, activated in src/unknown_023540.cpp with the stub removed, all
// reverted): the disabled body as it is 106 (0x2b5d0 takes mode in EAX, the rest on the stack); without its
// parameter-address reads 106; its loop as a plain for loop over the views (count not modified) 109, two register
// parameters but swapped (mode EAX, count ECX); with its parameters ordered (mode, count, players, layout,
// source) as retail's call setup implies 109, 0x2b5d0 then takes count EAX and mode ECX as retail; on that, a
// named view count (count + 1) for the initializer and the call 94, with a while/for loop 167/170. Every
// activation loses 0x13b90 (33), 0x1dc40 (55, its EBX register parameter) and 0x223240 (19) in the plain check,
// also without 0x2b5d0's calls to 0x13b90 or 0x12a50: BLOCKED-BY those side effects of activating 0x2b5d0.
// Round 42 (lane 14, fast): 0x2b5d0 is now this machine's; activating its disabled body (stub removed) gives
// 0x2234e0 106 (three points), but 0x13b90 stops matching (33: its call to 0x1dc40 pushes the argument
// retail passes in EBX) and 0x223240 too (19: its EBX save moves); with 0x2b5d0's formals as count,
// players, layout, source, mode (retail's own bytes: count EAX, mode ECX, the other three on the stack,
// `ret 0xc`) and only the source's address taken, the same 106 and 0x1dc40 itself also changes (55,
// 121 bytes). Ours still takes the mode in EAX. Both reverted. Retail's 0x2b5d0 self-aligns its frame
// (`and esp, -8`), the case DECOMPILING.md allows `standard` for once it matches. In this body: the
// player scan as `++local_1; while (local_1 < 4 && !local_player_exists(local_1)) ++local_1;` 266 (426
// bytes); as `while (++local_1 < 4 && !local_player_exists(local_1));` 284 (414 bytes); the empty scan
// arm storing the NONE index before the slot data 117. Still BLOCKED-BY 0x2b5d0 (its activation breaks
// the conventions of 0x1dc40/0x13b90, a contributor's file, and 0x223240).
// Round 68 (m3 lane 16, fast; 0x223240 and 0x2232a0 MATCH each time; the two stacked score lines merged):
// the slot data declared outside the outer loop 109; the counter's increment in the loop test 109; the NONE
// store before the empty-scan NULL 117; the scan index declared after count and layout 109; the per-view
// record address as `g_47f0f8 + 1 + index` 109 (identical code where 109). 75 of the differences still sit
// in the tail after the loop (0x2b5d0's convention: count + 1 in EAX, kept in EDX across the record init).
// DL218: Complete dispatch inline and shared-predicate forced expansion, separately/together and
// with optional-source initialization, six forms 109; predicate-only and combined pretested
// traversal 138/138. All controls preserved. Original body, every declaration and initializer
// restored. Exact count/layout prefix, outer pretest, loop-entry source zero and outside tail
// transport remain.
// Round 284: native multi-use options receiver with a complete positive layout result,
// bool/byte/short/long on the recovered source graph: do 109 each; pretested for 138 each.
// Original complete body restored; outer pretest, optional-source home and tail transport remain.
// Round 349: loop-entry source-availability predicate before the pure slot scan,
// bool/byte/short/long with original/pretested traversal 126/177/126/177/125/182/124/181.
// One-use predicate forms require a match; every form and original body restored.
// Round 43 (m3 lane 2, fast): the layout as `if (count <= 1) 0; else if (...) 2; else 1` 146; the
// increment in the do-while test 109 (same code); the g_485ac2 flag tested before the session test
// 121; the clamp with the upper bound first 115; the found arm first with a nested source test 120
// (577 B). Still BLOCKED-BY 0x2b5d0.
// Round 66 (m3 lane 1, fast): found arm's slot data as a default-first ternary 107; one `local_1 < 4 && g_4686c4
// != NONE` test with the NONE store nested in the else 121 (579 bytes); the terminal initializer indexed by the
// loop counter 110, with the tail call's count from it too 128; timer decrements swapped 109 (same code).
// Round 106: shared view count after layout 90 kept; entry declaration and pre-layout assignment 90 each;
// view-count loop bound do/while 177/196; original-bound while after layout 150 each and before layout 164.
// Round 55 (m3 lane 2, plain): why every activation of 0x2b5d0 lost its neighbours, and what is left. 0x2b5d0 itself MATCHES when written
// in a new file with: no alignment attribute on its parameters (retail's `and esp, -8; sub esp, 0x1c` comes by itself from the double member;
// `__declspec(align(8))` gives no realignment and was what lost 0x13b90, 0x1dc40 and 0x1de50), formals (mode, count, players, layout,
// source), a plain `for` with `view = (views)source + i`, and memset(&parameters) after the g_4ba030 and g_4aeb4c stores, then mode, then
// time (with the attribute 104; without it 68; memset before those stores 70/69/8/3; other statement orders 3/3/3/4/2/3/2). 0x223240 then still
// reads 19 (EBX saved at entry): any named `double` local reachable through 0x2b5d0 makes LTCG save at entry up that chain. Probes from a host
// (a one-line function: named double 19; the same expression inline or in a `real` 0): 0x36b50, 0x37260, 0x28580, 0x2d140, 0x3c650, 0x3ca90,
// 0x131030 and 0x143600 flip it, all unmatched; matched double users 0x320b0, 0x132a30, 0x12d2f0, 0x223bb0, 0x1d6d0, 0x2b460, 0x2b480 and
// unmatched 0x27aa0 do not. BLOCKED-BY 0x36b50 0x37260 0x28580 0x2d140 0x3c650 0x3ca90 0x131030 0x143600 (mostly in files held this round),
// then 0x2b5d0 can go in as a real body. Its call is `(3, view_count, ...)`: retail's body takes the mode in ECX and the count in EAX and
// `ret 0xc` pops three stack formals; retail's setup here runs `mov eax, edx` then `mov ecx, 3`.
// On the real callee (keepable form): this body 60 at retail's length. The rest are match-only forms: while loop with the do-while's bound 168 (the slot arms unchanged), `for` 169;
// source zeroed at the loop top and the found arm as `source = 0; if (...)` 28 (575 bytes, masked 15; a redundant statement), the found arm
// as a new one-caller inline default-first getter 28; without the second zero 109; do-while with those 124/124. All 15 left are the terminal record: retail stores
// its first fields as [index + displacement] and then forms `lea eax, [eax + g]` for the rest. The reset helper taking an index 57 (576,
// masked 4: every line right but those three, the pointer folds); a separate finishing helper, `g + index`, the first stores in the caller
// and `__assume(pointer != NULL)` at three places 57 each; a const reference to the pointer 57 (masked 15).
// MiniMax D (11-06): no new form, no lower score; the tail call still needs 0x2b5d0's own body:
// BLOCKED-BY 0x2b5d0 (src/stubs/lane_k.cpp). Giving that stub a real body here drops this function to 60 but
// breaks 0x13b90, 0x1dc40 and 0x223240, so it stays stubbed. Retail's outer loop still has the pretest our
// do-while lacks and the player-scan base pointer is still EDX in retail against ECX in ours.
// Round 159 (m3 lane 6, fast; 0x223240 and 0x2232a0 match each time; aligned counts from an instruction diff, 67 for
// this body): the source zeroed at the loop top with the found arm through a default-first inline getter (the
// `index != NONE && g_4686c4 != NONE` test that 0x1a58b0's file writes in place for the same table) 122 (aligned 60:
// retail's loop body with both zeros, no pretest); that as a for loop 185 (585 bytes, the view count spilled before
// the loop); the for loop with the view count declared after it 83 (575 bytes, aligned 78: retail's pretest, but the
// zero/count/record registers rotate; seven points with a one-caller helper, not kept); as a while loop 83 (same
// code); the counter declared in the for 164, declared early and assigned in the for 164; the for loop with
// `local_2 + 1` at both uses 120 (aligned 63); the do-while with the view count declared after it 135; the getter
// without the loop-top zero 122 (aligned 66). Of the eight functions that block 0x2b5d0, 0x131030 now matches.
// Round 62 (m3 lane 2, fast; 0x223240 and 0x2232a0 match each time): a pretested `for` with the view count computed after
// the loop and the source initialised NULL at the loop top (no else arms) 123 (retail's pretest and loop-top zero, but
// the counter/count/record registers rotate to EBP/EBX/EDI against retail's and the do-while's EDI/EBP/EBX); that with
// the found arm as a default-last conditional 118; with the counter declared first 160; with the source declared before
// the loop and cleared at its top 123; the source looked up after the scan with the in-place `index != NONE &&
// g_4686c4 != NONE` test 179. g_4e9c8c[i] is the same memory as `&g_4e9bd4[i].state` (globals.h). Still BLOCKED-BY 0x2b5d0.
// Round 86 (m3 lane 11, fast; 0x223240 and 0x2232a0 match each time; aligned / register-masked counts 64 / 32 for this
// body): retail's found arm (`xor eax, eax; cmp g_4686c4, -1; je; imul 0x358; add 0x4e9c8c`) is the existing 0x16f3a0
// (`result = 0; if (index != NONE && g_4686c4 != NONE) result = &g_4e9bd4[index].state;`, the same memory) inlined, and
// main declares 0x16f3a0 noinline. New forms: the source cleared at the loop top with the found arm as a default-first
// conditional 119 (masked 31); the found arm calling 0x16f3a0 144 (550 bytes, masked 28: it stays a call), with a
// forceinline declaration here 144 (still a call: the defining file's noinline wins); the scan as `while (++index < 4)`
// with the break inside 264 (428 bytes); the end-of-scan test as `== 4` 125. Re-measures: a pretested for with the view
// count after the loop 170 (aligned 108, as round 106's while); the loop-top clear plus default-first conditional in
// that for 118 (masked 30, round 62's default-last form: retail's pretest, counter/count/record in EBP/EBX/EDI and the
// source in ECX). BLOCKED-BY 0x2b5d0 and 0x16f3a0's noinline declaration.
// MiniMax A (11-12, run 62): no new form, no lower score (90); a pretested `for` over the view count grows the
// body to 589 bytes (150), and the tail is the 0x2b5d0 stub's inline body where retail calls the real function
// (BLOCKED-BY src/stubs/lane_k.cpp).
// m3 lane 11 r102 (fast, 0x223240 and 0x2232a0 MATCH each time): re-measured lane 8 r165's pretested `for` 168, with the view
// count after the loop 117, plus the loop-top NULL 108 (the loop is then retail's but for the source in EDX against EAX and the
// found arm's second `xor eax, eax`, the inlined 0x16f3a0 getter's own default, whose two missing bytes shift the tail). New:
// the pretested loop as `while` with the increment at its end 117; the pretested `for` with the loop-top NULL and the found
// arm first (`if (local_1 < 4) { if (g_4686c4 != NONE) ... } else local_1 = NONE;`) 109; the found arm through
// `&g_4e9bd4[local_1].state` (the getter's own spelling) 79; the do-while with the loop-top NULL and the found arm as
// `g_4686c4 == NONE ? 0 : ...` 122; the pretested `for` with the loop-top NULL and that conditional 108.
// Records from first live entry 183, live record cursor 141, cursor bound 165,
// dispatch base from initializer return 48, initializer inside dispatch argument 48,
// terminal pointer local 47, first entry shared at the tail 183, dispatch base from final cursor 134.
// NOT kept: no qualifying gain or native terminal stores.
// Earlier 47 (was 47): MiniMax D (11-17): no new form, no lower score (47 plain and on the reduced image): the record setup
// MiniMax D (11-17): no new form, no lower score (47 plain and on the reduced image): the record setup
// can be reproduced byte for byte in the reduced image by hoisting the four field stores into the two callers and leaving
// the helper with the field_0 store, the 0x2f800 call and the memcpy - that form matches retail's instructions exactly up
// to +0x17e, and its only difference is that retail materializes the record pointer with `lea eax, [eax + 0x47f0f8]` after
// the six folded stores where this build folds every use of the same address into the displacement, so it scores 56 there
// and is not kept; the pointer's spelling does not steer that choice (pointer parameter, local pointer, `g + index`,
// byte-pointer arithmetic, an intptr cast, a member pointer and a helper returning the pointer all fold the pointer's uses
// the same way). The full build tells a different story: there the block materializes the pointer early with
// `add eax, <base>` and keeps the six stores off that register, so the first difference is at +0x13a and the score is 47
// with the hoisted form as well - the reduced image's shape is not the full build's. BLOCKED-BY 0x2b5d0 and 0x16f3a0's
// noinline declaration (tail stubs in another file).
// Round J264: The terminal record base is formed before the early stores. The tail stub carries the count in EDX.
// shared projection address 47, entry projection address 47, two view buffer addresses 77, rectangle pair field 72.
// projection record with two stores 47, projection record with pair store 72, projection record with shared address 47, three-word descriptor prefix 47.
// NOT kept: separate rectangle stores tie with the typed record. The pair copy shortens the body and the two-buffer form raises the score.
// Y616: Incremented terminal count 47, count from the returned record
// position 144, last player record plus one 183, count declaration at
// entry 47, player count from total 157, both counts from returned record
// position 158, typed optional view pointer 47, role names 47. Terminal
// field addressing and the stub's count register still differ.
// M3 lane 15 r97 (fast, plain confirmed; 0x223240, 0x2232a0 and 0x223080 matched throughout): the terminal record is the
// existing 0x223080 called with constant arguments (1, NONE, NONE, the record, no source), which the compiler inlines here
// and in 0x2232a0 as retail does (the same six stores, the delayed type store, the 0x2f800 defaults and the copy); the
// hand-written copy of that path (the former function_2232a1) is removed from both callers: same code, 47, kept. Retail's
// six folded stores followed by `lea` need the record pointer to stay unforwarded after them. One record pointer assigned
// in the loop and again for the terminal call 47 (same code); the six stores in index form in the callers with a pointer
// helper for the rest 56 (all nine uses fold; a diagnostic); the terminal index written `local_2 + 1` 183, that with the
// count argument written out too 120, as `local_0 + 1` 182; the unused count and layout arguments as the loop's 47 (same
// code). Left: the fold-then-form of the record base, and the 0x2b5d0 stub's count register (BLOCKED-BY 0x2b5d0, whose
// activation still waits on 0x36b50, 0x37260, 0x28580, 0x2d140, 0x3c650, 0x3ca90 and 0x143600, all unmatched today).
// M3 lane 9 r138 (fast with 0x223240/0x2232a0, MATCH each; base 47, aligned 20): the terminal record through a
// reference bound to the element 47, a record pointer declared at the top and assigned after the loop 47, a typed
// element pointer 47, `(byte *)g_47f0f8 + view_count * sizeof` 47 (all the same code); indexed by the loop counter
// `local_0 + 1` 182 (584 bytes), as `&g_47f0f8[1] + local_2` 183 (583 bytes). Retail's own 0x2232a0 (constant record)
// also emits the type store last, just ahead of the 0x2f800 work, so here the six index-form stores come first and
// the record pointer is formed (`lea`) only for the type store and the two copy pointers; the integer and x87 streams
// interleave the same way in both builds, so the difference is in address selection, not scheduling. Still BLOCKED-BY
// 0x2b5d0 (its blockers 0x36b50, 0x37260, 0x28580, 0x2d140, 0x3c650, 0x3ca90 and 0x143600 are all unmatched today).
// M3 lane 14 r122 (fast with 0x223240/0x2232a0 MATCH, 0x223080 2 throughout; control 47): a terminal record pointer local
// `g_47f0f8 + view_count` declared with the view count 163 (598 B); the view count as a `short` 79; the record passed as
// the address of its first field 47; both 0x2b5d0 and terminal records as `g_47f0f8 + n` 47; the loop's records as
// `g_47f0f8 + 1 + local_0` 47 (same code each). The stub still takes the count in EDX where retail passes EAX.
// M3 lane 13 r119 (fast with 0x223240, 0x2232a0 and 0x223080; control 47, aligned 20): the terminal record as
// `(s_223080 *)(g_47f0f8 + view_count)` 47, through a typed table-element local 47, through a `(void *)` cast 47, the
// view count `long const` 47 (all the same code); the terminal record indexed `[local_2 + 1]` with the view count kept for
// the stub call 183 (583 B). Diagnostic: the stub call removed still adds the table base into the register before the
// terminal stores, so the base fold is not the stub's register need. Still BLOCKED-BY 0x2b5d0 for the tail.
// M3 lane 5 r214 (fast with 0x223240/0x2232a0, both MATCH; control 47, aligned 20): view_count declared after the loop
// where it is first used 40 (aligned 23: only the zero-byte stores change, a positional gain of 7 that is a moved
// declaration, so not kept), the same as `long const` 40, with the stub's count written `local_2 + 1` 120; the scan loop
// as a plain `for` 47, the stub's count as `local_2 + 1` alone 47, the layout as one conditional expression 47 (same code
// each); dead longs K = 0..7 at the top 47 each. Still BLOCKED-BY 0x2b5d0 (activation loses 0x223240, 0x12b450 and
// 0x12b690 while 0x36b50, 0x37260, 0x28580, 0x2d140, 0x3c650, 0x3ca90 and 0x143600 stay unmatched).
// M3 lane 8 r202 (fast with 0x223240/0x2232a0 MATCH, 0x223080 2 as before; control 47, aligned 20): the 0x2b5d0 stub and its
// declaration `__stdcall` 56 (aligned 32), with view_count declared just before the terminal call 63; diagnostic, the terminal
// record as a two-definition pointer (NULL, then set under a test) 78: the inlined 0x223080 still adds the base first, so
// the call site's pointer shape does not reach the inlinee's fold.
// M3 lane 3 r280 (fast with 0x223240/0x2232a0 MATCH, 0x223080 2 as before; control 47, aligned rows 12 of 174): the
// tail call's records pointer written from the terminal record (`&g_47f0f8[view_count] - local_2`) 52 (577 B); the
// terminal record addressed from the first view record (`&g_47f0f8[1] + local_2`) 183 (re-measure); the terminal
// record's two sentinel fields stored by this function in index form ahead of the initialiser 52 (586 B: the fast
// build then folds the table base into every later use, the type store and both `lea`s included, where retail folds
// only the six stores and forms the pointer with `lea` before the type store); the view count as a dword 47 (same
// code); one record pointer stepped by the loop and reused for the terminal record 141. Nine of the twelve rows are
// that fold-then-form of the record base; the other three are the stub's count register (BLOCKED-BY 0x2b5d0).
// M3 lane 1 r136 (fast with 0x223240/0x2232a0, MATCH; control 47): what is left besides the 0x2b5d0 tail is the terminal
// record's addressing: retail keeps the scaled index in EAX for the first stores (base folded into the displacement) and forms
// the pointer with a late `lea`, ours adds the base at once. The record address as byte arithmetic 47 (same code); the view
// count formed after the loop 40 (a declaration move, seven points, not kept: the fold stays, only the tail's zero stores
// change); the terminal record indexed by the loop counter 182 (584 B); the count written at both uses with no view_count
// local 120; the count taken back from a terminal pointer (diagnostic) 195. Body unchanged.
// Paired terminal count, paired clamp outcomes, total clamped directly, and
// requested total clamped 172/192/176/174. With layout selected from the total
// 172/187/176/173. NOT kept: all forms grow the function and still form the
// terminal base early. The dispatch count still goes to EDX in the stub.
// M3 lane 4 r236 (fast with 0x223080/0x223240/0x2232a0; control 47; the fast image shows matched 0x223080 at 2, a
// reduced-image artifact): the terminal record passed as `&g_47f0f8[local_0 + 1]` (the record after the loop's last) 182
// (584 B), as `&g_47f0f8[local_2 + 1]` 183 (583 B), as `g_47f0f8 + view_count` 47 (same code); the loop's record as
// `g_47f0f8 + 1 + local_0` 47 (same code), with the terminal through the loop counter 182. Still BLOCKED-BY 0x2b5d0.
// M3 lane 14 r132 (H2M_FAST with 0x223240/0x2232a0, MATCH each run; control 47): view_count declared after the loop 40
// (re-measure; a moved declaration, match-only); on it the terminal record as `g_47f0f8 + view_count` 40, through a typed
// element pointer declared at the call 40, the stub's views as `g_47f0f8 + 1` 40; the count as `1 + local_2` 47 (40 after
// the loop). The base still folds early. 0x2b5d0's parked body is in another lane's file this round and the stub takes
// the count in EDX (retail EAX): still BLOCKED-BY 0x2b5d0.
// Terminal as the final indexed visit, terminal first with saved address or ordinal 251/218,
// player first with saved address or ordinal 239/216, shared record cursor 273.
// One-based player slots with terminal from the cursor 175, also using that cursor as dispatch count 163,
// and terminal address from its predecessor 47. NOT kept: the combined traversal moves the matching prefix.
// M3 lane 2 r127 (fast; control 47): round 55's held activation of 0x2b5d0 (its body in a new file, the stub removed)
// re-measured on today's main: 0x2b5d0 MATCH and this function 28, but 0x223240 0 -> 19, 0x12b450 0 -> 120 and
// 0x12b690 0 -> 23 again (the named `double` locals in the unmatched deep callees round 55 listed, three of them in
// avoid-listed files, still flip 0x223240's EBX save), so not kept. The terminal record indexed as `local_2 + 1` 183
// (583 B); as the address of its first member 47; the view count declared const right after the clamp 47 (both the
// same code); indexed from the loop counter (`local_0 + 1`, equal there) 182 (584 B).
// M3 lane 5 r222 (H2M_FAST with 0x223240/0x2232a0 MATCH, 0x223080 2 as before; control 47, aligned 20): the terminal record
// as `&g_47f0f8[0] + view_count` 47, through its first field 47, through a named record pointer 47, `unsigned long
// view_count` 47 (all the same code: the base still adds before the stores); as `&g_47f0f8[local_2] + 1` 183 (583 B).
// Still BLOCKED-BY 0x2b5d0 for the tail's count register.
// M3 lane 6 r224 (H2M_FAST with 0x223240/0x2232a0, MATCH unless said; control 47; all restored): `inline` on 0x223080's
// definition 47 (the expanded terminal copy unchanged); the terminal record as byte arithmetic on the array with the view
// count times the record size 47 (same code); in 0x223080 the record through a reference to `*arg_3` 47 (same code); its
// three header stores moved to the end of each arm 98 (0x223080 137 at 446 B, 0x2232a0 19); the view count declared after
// the loop 40 (re-measure), with the `inline` on 0x223080 40 (no further fold). Still BLOCKED-BY 0x2b5d0.
// M3 lane 1 r148 (H2M fast with 0x223240/0x2232a0 MATCH, 0x223080 2 on the reduced image as before, check.py --fast agrees;
// control 47): the terminal record indexed `local_2 + 1` with the view count kept for the stub call 183 (583 B, first
// difference +0x0); the outer loop as a `for` with the counter set in its init 161 (first +0x30); the source pointer
// declared inside the loop (no outer declaration, no found-arm clear) 110 (first +0xa8); the view count computed right
// after the player count, ahead of the counter and layout 47 (same code); the view count declared const 47 (same code).
// Body unchanged.
// M3 lane 6 r224 (H2M_FAST with 0x223240/0x2232a0, MATCH unless said; control 47; all restored): `inline` on 0x223080's
// definition 47 (the expanded terminal copy unchanged); the terminal record as byte arithmetic on the array with the view
// count times the record size 47 (same code); in 0x223080 the record through a reference to `*arg_3` 47 (same code); its
// three header stores moved to the end of each arm 98 (0x223080 137 at 446 B, 0x2232a0 19); the view count declared after
// the loop 40 (re-measure), with the `inline` on 0x223080 40 (no further fold). Still BLOCKED-BY 0x2b5d0.
// M3 lane 6 r229 (H2M_FAST with 0x223240 and 0x2232a0; control 47): 0x2b5d0's real body (round 55's recipe) activated in
// place of the disabled copy in src/unknown_023540.cpp, stub removed, 53 (0x2b5d0 95: it no longer aligns its own frame,
// and 0x223240 19 with EBX saved at entry); the same body in a file of its own 53 (the same); with that body the terminal
// record still adds its base early, so that part is not the stub's. The found arm as a default-zero ternary 90; the layout
// as one ternary in the `local_2 > 1` arm 47 (same code); that ternary with the view count declared at the terminal call
// 108. Still BLOCKED-BY 0x2b5d0 (its activation is blocked by the frame-alignment chain round 55 lists).
// M3 lane 2 r141 (H2M_FAST with 0x223240, MATCH; 0x223080 reads 2 on the reduced image even unchanged; control 47): the
// terminal record indexed `local_2 + 1` with the view count kept for the stub call 183 (583 B); the view loop as
// `for (; local_0 < local_2; ++local_0)` 47 (same code); the terminal record through a named pointer local 47 (same code);
// no view-count local, `local_2 + 1` at both uses 120; the view count as a short 79. Re-measured: the view count declared
// just ahead of the terminal call 40 (the flag stores then share a CL zero; a moved declaration, under the bar). Still
// BLOCKED-BY 0x2b5d0.
// M3 lane 6 r237 (H2M_FAST with 0x223240 and 0x2232a0, MATCH each run; control 47): the terminal record as byte
// arithmetic with the scaled index first (`view_count * sizeof + (byte *)array`) 47; the view count in two steps
// (`= local_2; ++view_count;`) 47; the record array given internal linkage 47 (same code each); the terminal record
// pointer formed with the view count ahead of the loop 163 (598 B). One permuter run (600 s, annealed, seed 0, fast
// image, its 6th try reproduced with `--tries 6`): best 31 only by passing the players count where the stub takes the view
// count (wrong values to an unmatched callee, not applied); the rest of that variant (the layout as one ternary, a named
// terminal record pointer) 47. Still BLOCKED-BY 0x2b5d0.
// M3 lane 6 r239 (fast with 0x223240/0x2232a0/0x223080; control 47, aligned 20): a `records` base pointer for the loop
// record, the terminal record and the stub's views 50 (aligned 31), declared at the terminal call 50; the layout as one
// nested conditional 47 (same code); the view count and a named terminal pointer declared at the terminal call 40 (the moved
// declaration's 40; the pointer adds nothing); the counter stepped before the loop call 57. Still BLOCKED-BY 0x2b5d0.
// Roasted-Codes (#1519 comment, 2026-11-26; fast reduced-image scores): the terminal initializer's arguments through
// one-use `const &` locals: the mode 374 (374 B, a second out-of-line call, the expansion is lost); the null source 306
// (442 B); the two sentinels through one reference with the mode literal 47 (575 B, same tail).
// M3 lane 8 r242 (fast screen with 0x223240/0x2232a0, MATCH each run; control 47). A forced-ranking search over 20 single
// allocator decisions leaves 47 everywhere but register picks for the terminal record pointer (35 to 78), so the early
// base add is the pointer's shape, not a pick. Forms: the view loop bounded by `view_count - 1` 132 (578 B); the terminal
// record as `g_47f0f8 + 1 + local_2` 183 (583 B); view_count declared after the source pointer 47 (same code); the stub's
// player count written `view_count - 1` 157 (588 B). Still BLOCKED-BY 0x2b5d0.
// M3 lane 15 r152 (h2m fast with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on the reduced image as before; control 47): the
// terminal record as `g_47f0f8 + view_count` 47; one record type for both files (0x223080's record grown to the full
// 0x118 bytes and taken by 0x223080, no casts at the three calls) 47 (same code); that with the view count declared at
// the terminal call 40 (the listed moved declaration's 40, nothing more); that with the record as `g_47f0f8 + view_count`
// 47; that with `1 + local_2` 47. Diagnostics: 1 to 7 unused locals 47 each (inert); a forced-ranking search over 12
// decisions: best 35 by giving the terminal record pointer EDX, but with a larger instruction distance (17 against 11),
// so not a lead. The tail still needs 0x2b5d0's register convention (count in EAX): BLOCKED-BY 0x2b5d0, whose activation
// is still blocked by the unmatched 0x36b50, 0x37260, 0x28580, 0x2d140, 0x3c650, 0x3ca90 and 0x143600. Body unchanged.
// M3 lane 4 r268 (fast with 0x223240 and 0x2232a0, MATCH each run): `long const view_count` 47 (same code); the view
// loop as a for loop with its counter 161; the terminal record indexed `local_2 + 1` with the count kept 183 (583 B); the
// terminal record as `&g_47f0f8[1] + local_2` 183 (583 B); the source pointer declared without its first clear 47 (same
// code). Still BLOCKED-BY 0x2b5d0 (stub; its disabled body needs unmatched callees). Body unchanged.
// The terminal base addition still precedes the six stores. Last ordinal from the player settings 166,
// inclusive clamped ordinal 157, inclusive last-record pointer 172, terminal sentinel with completed count 195,
// reserving the next slot at initialization 163, saved scan restart slot 128, submission span from layout 184,
// and consuming the selected slot at lookup 153.
// M3 lane 11 r189 (fast screen with 0x223240, 0x2232a0 and 0x223080; control 47; all restored, body unchanged). Retail's other
// fold-then-`lea` sites (0x458d0, 0x45a80, 0x460d0, 0x44720, 0x196d50, 0x13cbf0, 0x541a0, 0x3f970, 0x73a10, all matched) form
// the pointer for uses that reach other blocks or for an aggregate's address; here every use sits in one block, and this build
// either keeps one pointer for all nine uses or folds all nine. The six terminal stores in index form in this function, then a
// record pointer for the type store, the view defaults and the copy 56 (plain 56: every use folds, no `lea`); with one record
// pointer assigned in the loop and again for the terminal 56; through a new inline getter's result 56; with the copy as an
// assignment between two 0x74-byte members 56; the type store through the pointer first, then the six index-form stores 67;
// the six index-form stores ahead of the unchanged initializer call (diagnostic) 191 (632 B); the record array defined in
// 0x223080's file 47 (same code). Still BLOCKED-BY 0x2b5d0.
// M3 lane 4 r286 (fast screen with 0x223080, 0x2232a0 and 0x223240; control 47): 0x2b5d0's real body (round 55's recipe)
// activated in place with the stub removed, re-measured now that 0x3c650 and 0x131030 match: 0x2b5d0 itself MATCH, this body 28,
// but 0x223240 19 (`push ebx` at entry, where retail pushes it after the two calls), 0x12b450 120 and 0x12b690 23 (`push esi` at
// entry); the chain's named-double functions still unmatched are 0x36b50 and 0x37260 (contributor code), 0x28580, 0x2d140, 0x3ca90
// and 0x143600. In 0x223080: the view and copy pointers as `&arg_3->field_80` and `&arg_3->field_c` 47 (same code); the else arm's
// two rectangle copies exchanged 47 (0x223080 and 0x2232a0 then 4). Here: the terminal record and the stub's views through one
// `views = &g_47f0f8[1]` base 183 (583 B); the loop's records through it as well 183. Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 11 r193 (fast screen with 0x223240, 0x2232a0 and 0x223080; control 47): the view count typed `dword` 47;
// declared with the top locals and assigned in place 47; computed ahead of the loop counter's declaration 47; the
// terminal call with an explicit long index and a NULL source 47; the source pointer declared at the loop without
// its first clear 47 (the same code each). 0x2b5d0 is still the stub and the six unmatched functions its activation
// needs are unchanged, so still BLOCKED-BY 0x2b5d0. Body unchanged.
// M3 lane 13 r182 (fast screen with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on the reduced image as before; control 47):
// the terminal record bound to a reference declared with the view count, ahead of the loop, 163 (598 B); the same
// reference declared at the terminal call 47 (same code); the view loop as a `do`/`while` (the player count is at least
// one) 125; the view count declared with the top locals and assigned after the layout 47 (same code); the terminal record
// and the stub's views through one `views = g_47f0f8 + 1` base indexed by the player count 183 (583 B). The base still
// adds before the six stores; the stub (fastcall, count in EDX) cannot take retail's EAX. Still BLOCKED-BY 0x2b5d0.
// M3 lane 8 r265 (fast screen with 0x223240 and 0x2232a0, MATCH each run; control 47). 0x2b5d0's disabled body sits
// in a file another lane holds this round, so the tail stays BLOCKED-BY 0x2b5d0. Forms on the terminal record: indexed
// by the loop counter (`&g_47f0f8[local_0 + 1]`) with the view count kept 182 (584 B); no view count local, `local_2 + 1`
// written at both uses 120; the view count taken from the loop counter after the loop (`local_0 + 1`) 42 (the
// count's `lea` then reads EDI where retail reads EBP; the base is still added before the six stores; not kept, five
// points above 30); the source pointer's clear at the loop top dropped 191 (592 B); the view count declared with the
// top locals and assigned in place 47 (same code). Body unchanged.
// M3 lane 2 r186 (reduced-image screen with 0x223240 and 0x2232a0 MATCH, 0x223080 2 there as every run; control 47):
// the view count written `1 + local_2` 47; the terminal record's index through a block-scoped local 47; the view loop
// as `for (; local_0 < local_2; ++local_0)` 47; the view count declared right after the count clamp 47; the view count
// declared after the source pointer 47 (the same code each: the base still forms early). Still BLOCKED-BY 0x2b5d0.
// M3 lane 12 r225 (fast screen with 0x223240 and 0x2232a0, MATCH each run; control 47): the view count declared after the
// loop 40 (re-measure; a moved declaration, match-only), assigned inside the terminal call's index 40; the player count
// preset to 1 with the else arm as the only test 172 (first +0x11); the layout preset to 0 without its else 169; the
// count clamp as an if/else chain 47 (same code). Retail folds the terminal base into the six store displacements and
// forms it with `lea` after them; the stub still takes the count in EDX (retail EAX). Body unchanged; BLOCKED-BY 0x2b5d0.
// M3 lane 12 r226 (fast screen with 0x2b5d0, 0x223240, 0x2232a0, 0x223080, 0x12b450, 0x12b690 and 0x137ed0; control 47).
// 0x2b5d0's disabled body activated with the stub removed: this body 28, with only the terminal record's base fold and
// `lea` left, and 0x2b5d0 60, but 0x137ed0 42, 0x12b450 120, 0x12b690 23 and 0x223240 19 (their frames pad for its
// alignment need); the older copy in the /arch:SSE file instead: this body 53, the same four losses. On the activation:
// the view count declared after the loop 62; taken from the loop counter 62; the terminal record's two NONE fields
// stored through a pointer ahead of the call 28 (same code). Body unchanged; BLOCKED-BY 0x2b5d0.
// M3 lane 14 r198 (fast screen with 0x223240, 0x2232a0 and 0x223080; control 47, aligned 20; 0x223080 reads 2 on the
// reduced image as before). All in 0x223080's body, aimed at how its link-time expansion here sees the record pointer:
// a local copy of the pointer for the two sentinel stores and the rectangle stores, the parameter kept for the type
// store, the view and the copy 47; the copy for the type store, the view and the copy, the parameter for the six
// stores 47; the copy for all nine uses 47; the arm test reading the stored type back (`if (!arg_3->field_0)`) 47 (the
// same code each, here and in 0x223080); one view pointer declared ahead of the test for both arms and the copy 47
// (0x223080 150 at 421 B). Read from retail's matched fold-then-`lea` sites (0x44720, 0x13cbf0, 0x196d50, 0x3f970):
// each has an index-form access of the array element followed by a pointer to the same element that is used in a later
// block or is a record copy's address, so the scaled index is a shared value and the pointer is formed from it
// afterwards. Here that reads as six index-form stores sharing the scaled index and a pointer formed after them for
// the type store, the view and the copy; in this build's generation order the type store comes first and is only
// scheduled after the six stores. Not tried: the six stores in index form with the rest in a callee expanded at link
// time (with a same-file helper it is the listed 56, every use folded). Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 5 r290 (fast screen with 0x223240, 0x2232a0 and 0x223080, plus 0x12b450, 0x12b690, 0x137ed0, 0x25820 and 0x2b790
// on the activation runs; control 47). 0x2b5d0's disabled body activated with the stub off, re-measured: this body 28,
// 0x2b5d0 60, and the same four losses (0x223240 19, 0x12b450 120, 0x12b690 23, 0x137ed0 42). On the activation, the
// named doubles of three unmatched functions below 0x2b790 narrowed to `real`, one at a time and together (0x37260's
// magnitude, 0x36b50's time, 0x2d140's scale; a diagnostic): the four callers lose identically each time, so those
// three are not what pads them. In 0x223080's body on the stub build: the type store moved into each arm, after the
// rectangle stores 47 and ahead of them 47 (the same code here; 0x223080 32 and 35); the type store removed (a
// diagnostic) 85, with the base still added ahead of the stores, so the type store is not what forms the pointer early;
// 0x223080 defined in this file ahead of its callers 47 (the same code). Retail passes 0x2b5d0 its mode in ECX and its
// count in EAX, so the standard-convention marker cannot go on it before it matches. Body unchanged; still BLOCKED-BY
// 0x2b5d0.
// M3 lane 1 r208 (H2M_FAST with 0x223240, 0x2232a0 MATCH and 0x223080 2 on the reduced image, each run; control 47),
// aimed at the terminal record's address form: `g_47f0f8 + view_count` 47; byte arithmetic on the array with the
// record size 47; a named const record pointer passed to the call 47 (the same code each: the base is still added
// ahead of the six stores); `&g_47f0f8[1 + local_2]` 183 (583 B); the view count and both terminal calls in a block
// of their own after the loop 40 (the moved-declaration lead re-measured; match-only, under the bar). Body unchanged;
// still BLOCKED-BY 0x2b5d0.
// M3 lane GB r69 (12 fast trials with 0x223240 and 0x2232a0, both MATCH; control 47 at 575/575 B, +0x13a, aligned 23 /
// reg-masked 22; body unchanged): `g_47f0f8[6]` wrapped in a struct 47, forward-declared `extern` and defined after
// `function_2234e0` 47, `if (local_2 > 0)` guard ahead of the `while` 47 (same code each); `head + tail[5]` struct
// indexed by `local_2` 183 (583 B); `view_count` assigned in the player-count branches 172 (585 B); separate loop
// record pointer with `&g_47f0f8[view_count]` kept for the terminal call 51 (+0xa7); inner scan as `while (++local_1 <
// 4 && !local_player_exists(local_1))` 309 (439 B); found arm ternary `g_4686c4 != NONE ? ... : 0` on the `while` loop
// 90; nested default-1 layout `if` 144; `short local_2` 146; `local_1` and `local_0` moved before the loop 98 and 161.
// Base still adds ahead of the six terminal stores; still BLOCKED-BY 0x2b5d0.
// M3 lane 6 r292 (fast screen with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on the reduced image, each run; control 47).
// Retail's tail pushes the source, the layout and the player count and copies the view count from EDX into EAX for
// 0x2b5d0 (mode in ECX), a register the stub's convention cannot take; with that left out the difference is the
// terminal record's base, added ahead of the six stores here and folded into their displacements in retail, which forms
// the pointer after them for the type store, the view and the copy. Forms on the two closing calls: the terminal call
// given the player count and the layout for its two unused arguments 47 (same code); its source passed as the loop's
// source pointer cleared just ahead 306 (442 B: 0x223080 is then called there, not expanded); the stub's count written
// `local_2 + 1` 47 (same code); the stub's count from the loop counter 161 (597 B); the terminal's player index as
// `local_1 = NONE` 47 (same code); the terminal record from a typed base pointer plus the view count 50. Body
// unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 11 r211 (fast screen with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on the reduced image, each run; control
// 47 at 575/575 B, +0x13a). The view count written `1 + local_2` 47; the view loop as a `for` 47; the terminal call's
// source as NULL 47; the view count declared after the source pointer 47; the stub's views as `g_47f0f8 + 1` 47 (the
// same code each: the base is still added ahead of the six terminal stores). Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 4 r312 (fast screen; 0x2b5d0's disabled body in src/unknown_02b5a0.cpp switched on in place of its stub): 47 ->
// 28 (575 B; left: the terminal record's base, still added ahead of the six stores), 0x2b5d0 60 with retail's own
// `and esp, -8` frame, but 0x137ed0 42, 0x12b450 120, 0x12b690 23 and 0x223240 19 (each gains an entry pad). Taken apart
// under that switch, the pads come from two 8-byte values below 0x2b790 (0x2b790 -> 0x2ba10 -> 0x13680 -> 0x2bcd0 ->
// 0x36b50 -> 0x37260): 0x36b50's `double now` and the two double parameters of 0x37260's random-step helper. Either one
// written as real keeps all four losses; both written as real clears them, but then 0x2b5d0 loses its aligned frame
// (107), 0x25820 its pad (12: `sub esp, 0x34` against retail's 0x38) and this function goes to 53. So retail carries
// the 8-byte need up to 0x2b5d0 and 0x25820 but not on into 0x223240's callers; the switch stays off. Body unchanged;
// still BLOCKED-BY 0x2b5d0.
// M3 lane GD r15 (13 compiling untried fast trials with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on reduced image; control
// 47 at 575/575 B, +0x13a): s_223080 embedded as first member of s_223240 (no casts) 47, inherited base class 47, embedded
// with view_count after loop 40 (re-measure, moved decl), incomplete `extern g_47f0f8[]` defined after functions 47,
// non-zero-offset wrapper struct 47, function_2232a0 defined after function_2234e0 47, `unsigned long local_0` 47 (same
// `add eax, base` at +0x13a each); local `views` pointer for loop + terminal only 50. Diagnostics in 0x223080 (restored):
// `s_2f800_view` struct assignment in place of memcpy 47, rectangles inside view struct + struct assignment 47, `field_0`
// store moved before/after memcpy 78/78 (breaks 0x2232a0 and 0x223080); cross-TU inline helper for the last 3 uses with
// the 6 stores in index form (lane 14 r198's untried hypothesis) 56 (+0x17e, all 9 uses fold, still no `lea`). Body
// unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 8 r285 (fast screen with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on the reduced image, each run; control 47).
// 0x2b5d0's disabled body switched on with the stub removed (plain check): this body 53, 0x2b5d0 107 (no `and esp, -8`,
// 313 B against 332: mode in EAX and count on the stack where retail has count in EAX and mode in ECX), 0x137ed0 42,
// 0x12b450 120, 0x12b690 23 and 0x223240 19; with 0x223240 also built /GL-, 0x223240 matches but 0x13f10 goes to 150;
// with the standard-convention marker on this function instead, every neighbour matches (0x137ed0, 0x12b450, 0x12b690,
// 0x223240, 0x13f10) and this body is 53 (held as a patch; the marker needs this function's byte match). That reads as
// retail's link knowing no alignment for this entry. Round 286's 0x2b5d0 match was not reproduced on this tree. Forms on
// the stub build: the count clamp tested high first 53 (first +0x4a); the view loop bounded `local_0 + 1 < view_count`
// 161 (598 B); the view count `unsigned long` 47; the source pointer typed as the callee's record pointer, the cast moved
// to the read 47; the layout from one nested conditional expression 47 (the same code each). Body unchanged; still
// BLOCKED-BY 0x2b5d0.
// M3 lane GD r19 (12 compiling fast trials with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on reduced image; control 47 at
// 575/575 B, +0x13a, al 23, mk 22): `PRIVATE` (`static`) `g_47f0f8` 47, C++ reference `s_223240 &view` to terminal
// element 47, explicit `if`/`else if`/`else` clamp 47, loop-scoped `local_5` 47, post-inc/dec 47 (same code each);
// `view_count` before `for (long local_0 = 0; ...)` 161; `long local_3 = 0` without `else` 169; `++local_1; while
// (local_1 < 4 && !local_player_exists(local_1)) ++local_1;` 306 (`442 B`); `s_223240 *base = g_47f0f8` for all three
// sites 50; `PRIVATE g_47f0f8` + `view_count` after loop 40 (moved decl); in-place `local_2` clamp 154. Diagnostic
// (restored, writes 0x223080's terminal body by hand): six index-form stores on `g_47f0f8[view_count]` followed by `term`
// pointer for `field_0`/`0x2f800`/`memcpy` 56 (`575 B, +0x17e, al 18, mk 17`: matches all six folded `[eax+BASE+off]`
// stores verbatim through `0x223658`, then folds the last three uses too instead of emitting `lea eax, [eax+BASE]`). Body
// unchanged at 47; still BLOCKED-BY 0x2b5d0.
// M3 lane 7 r279 (fast with 0x223240, 0x2232a0 and 0x223080; control 47). 0x2b5d0's parked body in 0x2b5a0's file
// switched on (its stub removed) 28, but 0x223240 19, 0x12b450 120, 0x12b690 23 and 0x137ed0 42; with `standard` on
// this marker as well 28 with 0x223240, 0x12b450, 0x12b690, 0x137ed0, 0x223080, 0x2232a0, 0x25820, 0x2b790 and 0x13f10
// all MATCH (0x2b5d0 60). So with that copy the only gap left here is the terminal record's base, added right after the
// multiply where retail folds it into each store; the marker can stay only once that matches. On that base: 0x223080's
// closing copy removed (diagnostic) 104 and its type store moved after the copy (diagnostic) 70, the base still added
// early in both; a forced-ranking search over 12 decisions never folds it (the search's best 53, the record pointer
// kept out of registers 69), so the fold is settled before allocation; the view count declared after the loop 62;
// 0x2b5d0's parameters record cleared after the 98304 store gives 0x2b5d0 69 (that file is built without SSE code, so
// the float store stays an integer immediate). Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane GD r23 (14 compiling untried fast trials + 1 `/G6` flag diag with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on
// the reduced image, each run; control 47 at 575/575 B, +0x13a): retail function order (223240, 2232a0, 2234e0) 47,
// nested typed `s_223240_view` inside `s_223240` 47, `void *` 4th param on 0x223080 47, `s_223080` member method 47,
// `s_223080 &` reference param on 0x223080 47, `__stdcall` on 0x223080 47, `memcpy` for `field_b0`/`field_b8` in
// 0x223080 47, nested typed view struct in `s_223080` keeping `memcpy` 47, `view_count = 1; view_count += local_2;` 47,
// `local_0` declared at top 47, `short local_4` declared at top 47, `++local_1` hoisted ahead of `for` 47, `views =
// &g_47f0f8[1]` for loop and tail only 47, uninitialized `.bss` `g_47f0f8` diagnostic 47, `/G6` diagnostic 47 (same
// `add eax, base` at +0x13a each). Whole-image scan confirms 0x2234e0 is the sole game function with 6 same-block folded
// stores before `lea reg, [reg + base]`; matched 0x298d90 emits folded `+4` then `lea [reg + base]` before `+0` only
// when the zero-offset address also feeds an out-of-line call. Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 16 r244 (fast screens with 0x223240, 0x2232a0, 0x223080, 0x2b5d0, 0x137ed0, 0x12b450, 0x12b690, 0x13f10, 0x25820
// and 0x2b790; control 47). 0x2b5d0's parked body switched on (stub removed) re-measured 28, with 0x137ed0 42, 0x12b450 120,
// 0x12b690 23 and 0x223240 19; with `standard` on this marker as well 28, all of them MATCH (0x2b5d0 60). On that pair: the
// terminal record as `g_47f0f8 + view_count` 28; as the address of its first member 28 (same code each); indexed
// `local_2 + 1` with the view count declared after it 73; 0x223080's three header stores with the type store last 28
// (0x223080 itself 3); its two rectangle copies as one pair copy 88 (0x223080 33). The base is still added ahead of the six
// stores. Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane GD r27 (24 compiled untried fast trials across 2 batches with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on the
// reduced image unless noted; control 47 at 575/575 B, +0x13a): in-file forms on the 47 base — `long` array fields for
// `field_c`/`field_80` 47, `if (local_2 > 0) do ... while` 47 (same code each); `view_count` declared in place and
// assigned `local_2 + 1` after the loop 40 (reproduces the moved-declaration `xor cl, cl` shift with early `add eax,
// base`, under the bar) or `local_0 + 1` 42 (`+0x126`); `g_485ac2` tested first 59 (`+0x68`); `++local_0` after the
// loop or inline in the terminal index (no `view_count`) 84/84 (`+0x9`); `local_1 < 4` first 104 (`576 B`); `local_1 ==
// 4` 113; `bool found` scan 118 (`556 B`); `long local_4` 154 (`+0x3e`). Diagnostics (all restored): `0x223080` with
// `switch (arg_0)` 47 (`0x223080` 117), duplicated `memcpy` in both arms 47, four explicit dword rectangle copies 47,
// `PRIVATE` same-TU `0x223080` 47, `0x2f800` without `(void)&second;` 47, and compiler flag probes `/O2 /Ob1`, `/O2 /Oi`,
// `/O2 /G7`, `/Ox`, `/O2 /Oa`, `/O2 /Ow` and `0x223080` without `/arch:SSE` 47 each (`/O1 /Oi` 416 at `332 B`, breaks
// peers). Every trial still emits `add eax, base` before the six terminal stores rather than six folded stores followed
// by `lea eax, [eax + base]`. Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 6 r299 (fast screen with 0x223080, 0x223240 and 0x2232a0; control 47, 0x223080 2 on the reduced image). Retail's
// inlined terminal call folds the base into the stores at +4, +8 and +0xb0 to +0xbc and forms the pointer with `lea` only
// ahead of the +0 store and the two address uses (+0xc, +0x80). Forms in 0x223080 (which must keep its match): the
// constant arm's view call ahead of its two rectangle copies 69 (0x223080 14, 0x2232a0 19); the non-constant arm's four
// locals declared inside that arm 47 (same code); the type store after the two sentinel stores at the source level 47
// (0x223080 3); the arms swapped under `if (arg_0)` 47 (0x223080 117). Here: the source pointer declared ahead of the
// view count 47 (same code). Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane GD r30 (14 untried fast trials with 0x223240 and 0x2232a0 MATCH, 0x223080 2 on the reduced image; control 47 at
// 575/575 B, +0x13a, al=16, mk=15; kept form plain-checked at 22 with 0x223080/0x223240/0x2232a0 all MATCH): retail .data
// and .text show 0x47f0f8 (single s_223240, used only by 0x2232a0) and 0x47f210 (s_223240[5], used only by 0x2234e0) are
// two separate objects, and 0x2234e0 indexes the terminal view as `&g_47f210[view_count - 1]` so the compiler folds
// `g_47f210 - 0x118` (= 0x47f0f8) into all six `[eax + disp]` stores and emits `lea eax, [eax + 0x47f0f8]` before the +0
// store. Kept: split `s_223240 g_47f0f8` + `s_223240 g_47f210[5]` with `&g_47f210[local_0]`, `&g_47f210[view_count - 1]`
// and `g_47f210` 22 (plain-confirmed; 575/575 B, +0x202, al=5, mk=4, 152/174 exact prefix, 2 trailing int3 bytes matching
// retail's missing 2-byte `mov eax, edx` for 0x2b5d0). Other trials: split + uninitialized `.bss` `g_47f210[5]` 22, byte
// arithmetic `(byte *)g_47f210 + (view_count - 1) * sizeof` 22, `1 + local_2` 22 (same code each); split + `view_count`
// declared after loop 18 (`+0x1dc`, worse al=10/mk=9 from spurious `xor cl, cl`, not kept); split + `&g_47f210[local_2]`
// 183 (`583 B`), `&g_47f210[local_0]` 182 (`584 B`); single-object `{ single; views[5]; }` or `{ single; player[4]; extra; }`
// with `views[view_count - 1]` 47 (`views[local_2]` 183, `view_count` after loop 40), `(&g_47f0f8[1])[view_count - 1]` 47,
// `(&g_47f0f8[1] + (view_count - 1))` 47, `s_223240 *views = &g_47f0f8[1]` 50 (single symbol folds `+0x118 - 0x118 = 0` so
// eager `add eax, base` stays). Kept at 22; still BLOCKED-BY 0x2b5d0.
// M3 lane GD r32 (10 untried fast trials + 2 diagnostics on the split 22 base with 0x223240 and 0x2232a0 MATCH,
// 0x223080 2 on reduced image; control 22 at 575/575 B, +0x202; body unchanged): pointer arithmetic `g_47f210 +
// (view_count - 1)` 22, terminal pointer local 22, `for` view loop 22, passing `local_2, local_3` to terminal call 22,
// `view_count` after `local_5` 22, nested-ternary layout 22, `local_2 + 1` in `0x2b5d0` call 22 (same code each);
// shared `views = g_47f210` local 43 (`577 B`, `+0x148`); `__stdcall` / `__cdecl` on `0x2b5d0` decl+stub 36 / 40
// (`+0x192`). Diagnostics (restored, cross-range `0x2b5d0` outside queue): enabling `0x2b5d0`'s parked body (stub
// off) makes `0x2234e0` MATCH byte-for-byte (`0`, 575/575 B, with `0x223080`/`0x2232a0`/`0x13f10`/`0x25820`/`0x2b790`
// MATCH and `0x2b5d0` 60, but alignment pads regress `0x223240` 19, `0x12b690` 23, `0x12b450` 120, `0x137ed0` 42);
// adding `standard` on `0x2234e0` keeps `0x2234e0` MATCH and restores all 9 peers/callers to MATCH (`0x2b5d0` 60).
// Confirms current body is exact and purely BLOCKED-BY 0x2b5d0.
// M3 lane 12 r241 (reduced-image screens with 0x223240, 0x223080, 0x2232a0, 0x12b450, 0x12b690, 0x137ed0, 0x25820,
// 0x2b790, 0x12190, 0x13f10 and 0x2c790; control 22 at 575/575 B, +0x202; body unchanged). The r32 diagnostic was taken
// to a full check this round: 0x2b5d0's parked body switched on with its stub removed, and the standard-convention word
// on this marker, give this function MATCH with all eleven neighbours MATCH on the reduced image (0x2b5d0 itself 60 at
// 332/332 B). The full check of that tree counts one function more than main: this function and 0x24cf66 gained, the
// layout flipper 0x185be0 lost (2, 3777/3777 B, +0x21c). Held as a patch because of that flipper; main's bodies, stub
// and markers are restored. Three probes of what raises the callers' pads, each with 0x2b5d0 live and no marker word:
// its view loop without the 0x25820 and 0x2b790 calls 125 (298 B) with every caller MATCH; without the direct 0x2b790
// call only 114, no self-aligned frame in 0x2b5d0 but the callers still pad; without the 0x25820 call only 92,
// self-aligned frame, callers still pad. So the alignment need reaches 0x2b5d0 through either callee and travels up
// the whole chain of direct calls (0x12190, 0x12b690, 0x12b450, 0x223240, this function). The marker word on 0x223240
// in place of this function's gives the same all-MATCH reduced image. Retail holds no absolute reference to 0x2234e0,
// 0x2b5d0 or 0x223240 anywhere in its image, so the word has no address escape in retail behind it, and 0x2b5d0 cannot
// carry it (retail passes its mode in ECX and its count in EAX). Still BLOCKED-BY 0x2b5d0; what is open is why
// retail's link saw no alignment need along this chain, not this body.
// M3 lane 12 r242 (reduced-image screens with 0x2b5d0, 0x223240, 0x223080, 0x2232a0, 0x12b450, 0x12b690, 0x137ed0,
// 0x25820, 0x2b790, 0x12190, 0x13f10 and 0x2c790; control 22 at 575/575 B, +0x202; body unchanged). 0x2b5d0 now has a
// body that matches retail byte for byte: in the /arch:SSE file that holds 0x2b790 and 0x25820, a plain `for` over
// `source + i` with the 0x2c790 arm in the `else`, and the parameter block cleared after the 98304.0 store. Live, with
// its stub removed and the standard-convention word on this marker, this function and 0x2b5d0 both MATCH and all eleven
// neighbours keep theirs. The full check of that tree gains 0x2b5d0, 0x2234e0 and 0xc2d00 and loses the layout flippers
// 0x185be0 and 0x24cf66 (2 each), so it is held as a patch again, with the matching body; main's stub, marker and
// game-build draft are kept. Last round's form with the draft in
// its old file re-measured: this function MATCH, 0x2b5d0 60. Without the marker word, the matching 0x2b5d0 live: this
// function and 0x2b5d0 MATCH, 0x223240 19, 0x12b450 120, 0x12b690 23, 0x137ed0 42 (0x223240, 0x12b450 and 0x12b690
// move a register push up to their entry, 0x137ed0 gains a `push ecx`). The word higher up the chain instead: on
// 0x12b450, 0x223240 still pads (19); on 0x12b690, 0x12b450 120, 0x137ed0 42 and 0x223240 19 still pad, with or without
// the word on 0x217c40. So an entry whose address escapes stops the padding only for itself and the functions above
// it, and the lowest point that clears the whole chain is this function (or 0x223240, as measured last round). What
// stays open is the two flippers, not this body or 0x2b5d0's; and retail holds no absolute reference to this function,
// so the marker word has no retail evidence of its own. Still BLOCKED-BY 0x2b5d0 on main.
// M3 lane 2 r210 (reduced-image screen with 0x223240 and 0x2232a0, MATCH each run; control 22, +0x202): the stub call's
// source argument as `&g_47f210[0]` 22; `local_5` declared inside the view loop (no outer reset) 22; the `local_1 >= 4`
// arms swapped behind `local_1 < 4` 111 (583 B); the player scan as `++local_1; while (local_1 < 4 && !exists) ++local_1;`
// 306 (442 B); the two countdowns post-decremented 22 (the 22s the same code). The count still reaches the stub in EDX
// where retail's 0x2b5d0 takes it in EAX. Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 8 r295 (reduced-image screens with 0x2b5d0, 0x223240, 0x12b450, 0x12b690, 0x137ed0, 0x25820, 0x2b790,
// 0x12190, 0x223080 and 0x2232a0; control 22 at 575/575 B, +0x202). Lane 12 r242's matching 0x2b5d0 body switched on
// (stub removed, no marker word) right after the 0x487b10 arena definition: this function and 0x2b5d0 MATCH, 0x137ed0
// 42, 0x12b450 120, 0x12b690 23, 0x223240 19 (unchanged since r242); the same body at the end of its file gives the same
// six results, so its place in the file is not the cause. Probes on that tree (diagnostics, restored), each removing
// calls from 0x2b790's body: the 0x2b720 test, the sky lookup, the 0x12e5e0 call, the 0x2f970 call, the 0x154310 call
// or the 0x2ba10 call one at a time, two at a time, and all six together: the four callers pad the same way in every
// probe (42/120/23/19). So the alignment need reaches 0x2b5d0 from 0x2b790's own frame (0x16c bytes, 16-aligned with
// the return address; no double and no aligned SSE store in it), not from anything below it. Body unchanged; still
// BLOCKED-BY 0x2b5d0.
// M3 lane 12 r245 (reduced-image screen with 0x223240 and 0x2232a0, MATCH each run; control 22, +0x202): the player
// scan through the existing next-local-player helper 313 (430 B); the loop's view argument as a pointer sum 22; the
// g_510c50 byte read as a bool 22; the layout test written out by De Morgan 22 (the 22s the same code); the found arm's
// repeated `local_5 = 0;` removed 103 (+0xa8: retail keeps it). Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 2 r212 (reduced-image screens with 0x2b5d0, 0x223240, 0x12b450, 0x12b690 and 0x137ed0; control 22 at
// 575/575 B, +0x202; every probe a diagnostic, restored). The matching 0x2b5d0 body switched on in a new /arch:SSE
// file, and again at the end of the file that holds 0x2c790: this function and 0x2b5d0 MATCH, 0x223240 19, 0x12b450
// 120, 0x12b690 23, 0x137ed0 42 both times, so neither the file nor its place in the build order is the cause.
// Cuts of that body: without its 0x25820 and 0x2b790 calls it no longer realigns (116, 306 B), the four callers MATCH
// and this function scores 33; without the 0x25820 call only it realigns and the callers pad (0x2b5d0 51); without
// the direct 0x2b790 call only it does not realign and the callers still pad (106); with 0x2b790's body emptied, or
// without 0x2b790's 0x2ba10 call, it realigns and the callers pad (28 and 33). One-call hosts (the body replaced by a
// single call): 0x25820 alone, the host pads around the call with `push ecx`/`pop ecx` and the four callers MATCH;
// 0x2b790 alone, the host pads and the callers pad as well; 0x352e0 alone, no pad anywhere. So the need rises from
// 0x2b790 and from 0x25820 separately, and 0x2b5d0's own `and esp, -8` does not stop it above. Callees of 0x2b790
// with named double locals written inline instead (0x36b50, 0x37260, 0x2d140, then 0x3c650 as well): the callers pad
// the same; 0x3e5a0's shared dot through a float copy (ours spills a double there, retail reloads the float): the
// same. 0x39e50's two named double angles written inline (334 to 381 there): 0x137ed0 returns to MATCH while
// 0x12b450 120, 0x12b690 23 and 0x223240 19 stay, so 0x137ed0's `push ecx` only answers 0x12b450's pad on behalf of
// 0x39e50, and three callers are what is left to explain. Retail under 0x2b790 and 0x25820 keeps no 8-byte stack slot
// in any function that does not realign itself, bar pushed double arguments and 0x13bc00's `movq`; retail's 0x25820
// frame is its 0x34-byte matrix plus 4. In the baseline image the checker's own generated callers of 0x2b790 and of
// 0x25820 already pad with `push ecx`/`pop ecx`, and those of 0x2c790, 0x2ca00 and 0x2c8a0 do not. Not tried: why
// 0x2c790 realigns without its callers padding (no named double, no marker word) where 0x2b5d0 gets both. Body
// unchanged; the activation is HELD as a patch (the flipper losses of r241 stand); still BLOCKED-BY 0x2b5d0.
// M3 lane 14 r214 (reduced-image screens with 0x2b5d0, 0x223240, 0x12b450, 0x12b690, 0x137ed0, 0x2b790, 0x25820,
// 0x2c790 and 0x12190; control 22 at 575/575 B, +0x202; every probe a diagnostic, restored). Lane 12 r242's matching
// 0x2b5d0 body switched on right after the 0x487b10 arena (stub removed, no marker word): this function, 0x2b5d0,
// 0x2b790, 0x25820, 0x2c790 and 0x12190 MATCH; 0x12b450 120, 0x12b690 23, 0x137ed0 42 and 0x223240 19, as in r242.
// On that tree, aimed at what in 0x2b790 makes the need climb past 0x2b5d0's own realignment: its 0x120-byte
// geometry buffer as a dword array; its sky overlay as a record of a vector and a spare float; its shake copy as an
// aggregate assignment; and in 0x2b5d0 the parameter block declared in a block of its own around the 0x12a50 call:
// the same results each time (0x2b790 still MATCH). The chain's root 0x12190 is entered from library startup code in
// retail, which the build already models with an address escape there. Body unchanged; still BLOCKED-BY 0x2b5d0.
// M3 lane 3 r371 (reduced-image screens with 0x2b5d0, 0x223240, 0x12b450, 0x12b690, 0x137ed0 and 0x25820; every probe
// a diagnostic, restored). Lane 12 r242's matching 0x2b5d0 body switched on after the 0x487b10 arena (stub removed, no
// marker word) re-measured: this function, 0x2b5d0 and 0x25820 MATCH, 0x137ed0 42, 0x12b450 120, 0x12b690 23, 0x223240
// 19. On that tree: 0x36b50's double time local as a float 0x36b50 282 (1032 B) and the four callers still pad; the
// random-step helper's two double parameters as floats 0x37260 507 (2014 B) and the callers still pad; both together
// the callers MATCH, 0x25820 12 (its frame pad goes), 0x2b5d0 95 and this function 33. With 0x2b5d0's parameter block
// declared 8-byte aligned (`__declspec(align(8))`) 0x2b5d0 builds an unrealigned EBP frame (105, 317 B) and this
// function MATCHES with either double alone (callers still pad) and with both: then this function and all four callers
// MATCH, while 0x25820 drops to 12, 0x36b50 282 and 0x37260 507. Retail's 0x36b50 and 0x37260 keep no 8-byte stack slot
// (no qword access outside 0x36b50's load of the frame time), so the need retail carries into 0x25820 and 0x2b5d0 comes
// from elsewhere and still stops at 0x2b5d0. Body unchanged; still BLOCKED-BY 0x2b5d0.
// @retail 0x2234e0
void function_2234e0(void)
{
	long local_1 = NONE;
	long local_2;
	long local_3;
	if (g_4e6470 > 0)
		--g_4e6470;
	if (g_4e64a0 > 0)
		--g_4e64a0;
	if (g_510c50 && ((byte const *)g_510c50)[5])
		local_2 = 1;
	else
	{
		short local_4 = *(short const *)((byte const *)g_4e8c20 + 8);
		local_2 = local_4 < 1 ? 1 : local_4 > 4 ? 4 : local_4;
	}
	long local_0 = 0;
	if (local_2 > 1)
	{
		if (!(g_4e6948 && g_4e6948->flag && g_4e6948->index != NONE &&
			g_4e6948->state == 3) && g_485ac2)
			local_3 = 2;
		else
			local_3 = 1;
	}
	else
		local_3 = 0;
	long view_count = local_2 + 1;
	byte const *local_5 = 0;
	while (local_0 < local_2)
	{
		local_5 = 0;
		for (++local_1; local_1 < 4; ++local_1)
		{
			if (local_player_exists(local_1))
				break;
		}
		if (local_1 >= 4)
		{
			local_1 = NONE;
		}
		else
		{
			local_5 = 0;
			if (g_4686c4 != NONE)
				local_5 = g_4e9c8c[local_1].field_0;
		}
		function_223080(0, local_0, local_1, (s_223080 *)&g_47f210[local_0],
			local_2, local_3, (s_223081 const *)local_5);
		++local_0;
	}
	function_223080(1, NONE, NONE, (s_223080 *)&g_47f210[view_count - 1], 0, 0, 0);
	function_2b5d0(3, view_count, local_2, local_3, g_47f210);
}

// @retail 0x223240
void function_223240(void)
{
	if (g_4e6948 && g_4e6948->flag1120 && g_4e6948->index != NONE && !function_68290())
		function_2234e0();
	else
		function_2232a0();
	bool local_0 = g_4e6470 <= 0 && g_4e64a0 <= 0;
	main_time_wait_for_vblank();
	if (local_0)
		function_13f10(0, 0);
}
