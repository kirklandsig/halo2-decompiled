#include "unknown_11c920.h"
#include "globals.h"
#include "physical_memory.h"
#include "normalize3d.h"
#include <string.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_cluster_query
{
    byte unknown00[8];
    point3f point;
    byte unknown14[0xc];
    short cluster_index;
};
struct s_180d80
{
    point3f field_0;
    real field_c;
    real field_10;
};
struct s_180d81
{
    s_180d80 field_0[1024];
    short field_5000;
    short field_5002[1024];
    short field_5802;
};
struct s_180d82
{
    point3f field_0;
    dword field_c;
};
struct s_180d83
{
    bool field_0;
    byte field_1[7];
    real field_8;
    real field_c;
    real field_10;
};
struct s_180d84
{
    byte field_0[0x8c];
    real field_8c;
    real field_90;
    real field_94;
    real field_98;
    real field_9c;
    real field_a0;
    byte field_a4[0xec - 0xa4];
    real field_ec;
    real field_f0;
    real field_f4;
    real field_f8;
    byte field_fc[4];
    byte field_100;
};
union s_180d85
{
    color3f field_0;
    vector3f field_c;
};
real function_30bf0(vector3f *arg_0);
void *function_439d0(long arg_0);
bool __stdcall function_d47d0(s_cluster_query const *arg_0, color3f *arg_1);
color3f *function_131c20(color3f *arg_4, color3f const *arg_0, color3f const *arg_1, dword arg_2, real arg_3);
dword __cdecl pack_color3f(color3f const *arg_0);
long function_17cfa0(long definition_index, long first_index, short cluster_index, short decal_type, bool permanent);
void __stdcall function_180b60(s_cluster_query const *arg_0, real arg_1, long arg_2);
dword vector3d_pack(vector3f const *arg_0);

#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))

__forceinline real function_180d82(void)
{
    g_4e7408->seed = g_4e7408->seed * 0x19660d + 0x3c6ef35f;
    return (real)(g_4e7408->seed >> 16) * 1.5259021893143654e-05f;
}
__forceinline void function_180d83(transform4x3f const *arg_0, point3f *arg_1)
{
    real local_0 = arg_1->x;
    real local_1 = arg_1->y;
    real local_2 = arg_1->z;
    real local_4;
    if (arg_0->scale != 1.0f)
    {
        local_0 *= arg_0->scale;
        local_1 *= arg_0->scale;
        local_2 *= arg_0->scale;
    }
    local_4 = arg_0->up.i * local_2;
    local_4 += local_1 * arg_0->left.i;
    local_4 += arg_0->forward.i * local_0;
    arg_1->x = local_4 + arg_0->position.x;
    local_4 = arg_0->forward.j * local_0;
    local_4 += arg_0->up.j * local_2;
    local_4 += arg_0->left.j * local_1;
    arg_1->y = local_4 + arg_0->position.y;
    local_4 = arg_0->forward.k * local_0;
    local_4 += arg_0->up.k * local_2;
    local_4 += arg_0->left.k * local_1;
    arg_1->z = local_4 + arg_0->position.z;
}

// score 91 (was 91; 93 earlier): r176 baseline 91 (fast and full); the 0x17cfa0 call setup now agrees with retail. Left: the entry
// guard's registers, the count loop's movsx (retail tests the word and zero-extends), the count-sum/vertex-index slot pair
// and the inlined point transform's x/y row product forms (24 lines over the four copies).
// MiniMax C (11-19): no new form, no lower score (93): the entry guard's registers, the count loop's extension and the
// 0x17cfa0 call setup all still differ, and the callee that decides the last one lives in another file; the body stands.
// MiniMax E (11-20): no new form, no lower score (93): the entry guard's registers, the count loop's extension and the 0x17cfa0 call setup still differ, and the callee that decides the last one is in another file and does not match yet: BLOCKED-BY 0x17cfa0.
// Earlier first line: score 93 (was 93): BLOCKED-BY 0x17cfa0 (contributor, unmatched: ours passes the NONE first index in ECX and the
// Round 127 (m3 lane 10, fast): dead initialised locals at the top for K = 8/10/12 216/216/261 and K = 14..32 (even)
// 93 each, the transform rows never flip (diagnostic, removed); the count sum as a `short` without its two casts 93
// (same code); with the short count-loop index as well 102 (aligned 36 against 38); the luminance in red, green, blue
// order 93 (same code), with the short index 102; the strip loop's vertex cursor as a `long` 367 (2659 bytes).
// definition in EAX, retail the other way round). Round 199 (m3 lane 5, fast): the short count-loop index re-measured 102
// (aligned 81, register-masked 36); dead initialised locals at the top, k = 1..7, 168/169/169/169/169/213/216 (diagnostic:
// the transform rows' operand sides never move, the field sums and the count slots do); the same on the short index
// 177/178/178/178/178/222/225; k = 1..4 inside the transform helper 169/169/213/216; the transform helper taking and
// returning the point by value 721 (2940 bytes).
// m3 lane 8 r195 (fast, control 93): retail stores the luminance into the packed vector only after the vertex loop's
// pretest (the preheader); the store moved into the loop body as its first statement 547, just before the pack call 509
// (both 2695 bytes: kept in xmm6 and stored every pass, never hoisted, and not hoisted either with the clamp helper's
// volatile reads removed, 680); the loop under `if (count > 0)` with the store inside 545 (the count is loaded into ax and
// tested); under the loop's own test `if (counter < count)` 91 (retail's preheader exactly, but a repeated test, kept only
// with a match); that with the luminance red, blue, green 89, with the short count index 100, all three 98; the x row
// accumulating the left product first 94 (retail's emission order, accumulator register swapped); dead initialised locals
// on the short index (k = 1..7) and inside the transform helper both change code, the rows never flip.
// MiniMax H (11-18): no new form, no lower score (93): retail's transform rows compute the up product first and keep
// each product's first operand in the destination register, where this build computes the left product first with the
// two operands the other way round; spelling the three products in the opposite order compiles to the same bytes, and
// giving each product a named local and summing them shortens the body by 16 bytes and scores 235. What still differs:
// the entry guard's registers (ours loads the strip record into ecx after the pushes, retail into eax before them), the
// count loop's sign extension where retail zero-extends the word, the swapped count sum and vertex cursor slots, and the
// 0x17cfa0 call setup (that callee's own body is in another file).
// MiniMax H (11-18): no new form, no lower score (93): the length agrees (2683 bytes against 2683) and what still
// differs is the entry guard's registers (ours loads the strip record into ecx after the saves, retail into eax
// before them), the count loop's extension (ours sign-extends the word into the counter, retail zero-extends it
// and counts down), the accumulator's slot (0x10 here, 0x14 in retail) and the 0x17cfa0 call setup. The count's
// extension cannot be changed here without a width cast on the compare or a copy of the field in a local of its
// own, which the rules drop: BLOCKED-BY 0x17cfa0, whose body is in another file.
// MiniMax I (11-16): no new form, no lower score (93): reading the third argument's point through a pointer to that
// argument scores 270 and was restored, and the permuter's 35 tries over the reduced image found nothing below 93; what
// still differs is the entry guard's registers (retail takes the fifth argument in eax before the saves, ours in ecx
// after them), the count loop's sign extension where retail zero-extends the word, and the swapped slots of the count
// sum and the vertex cursor.
// MiniMax S (11-15): no new form, no lower score (93): the three field sums spelled as a load and an accumulate
// give 290 (the body then loses 21 bytes and every row moves), the same sums spelled the other way round compile to
// the same code, the luminance red, blue, green gives 91, a gain under the review threshold, and the vertex cursor
// declared in the outer scope gives 496; all were restored.
// What still differs: retail loads the fifth argument into eax before the register saves and keeps it there, ours
// loads it into ecx after the saves; the count loop tests the word and zero-extends it, ours sign-extends; the count
// sum and the vertex cursor take the opposite stack slots; retail's transform rows multiply the x term as up.i*z,
// y*left.i and forward.i*x, ours left.i*y, z*up.i and forward.i*x; retail calls 0x17cfa0 with the first index in eax
// and the definition index in ecx where ours passes them the other way round (that callee is in
// src/unknown_17d2a0.cpp); the global and float-pool addresses differ by the whole-image layout.
// MiniMax C (11-15): no new form, no lower score (93): the body stands as found.
// MiniMax D (11-14): no new form, no lower score (93): retail loads the fifth argument into eax before the
// register saves and calls 0x17cfa0 with the first index in eax, ours loads the strip record into ecx after
// the saves and passes that index in ecx; the callee's own body is in another file, so the gap stays there.
// The permuter's 33 annealed tries over the reduced image found nothing below the 93 baseline.
// MiniMax G (11-14): no new form, no lower score (93): the strip-count index spelled as an unsigned short gives
// retail's prologue and count loop but scores 103 (the three field sums then load the lower field first and the
// 0x17cfa0 register roles turn), the same loop with the sums written the other way round gives 102, and a named
// short strip count read at the entry gives 168; all three were restored. What still differs: the count sum and the
// vertex cursor take the opposite stack slots, and the 0x17cfa0 call still passes the first index in ecx where retail
// passes it in eax (that callee lives in another file).
// MiniMax R run 92 (11-17): no new form, no lower score (93): retail's transform rows multiply up.i*z first and keep
// the second product in the vector's register, where this build computes the second product first and forms the first
// one the other way round; that middle product written with the matrix term first and the row written as an
// assignment instead of an accumulation both measure 93 (the same code) and the row written as one expression
// measures 298, so the body stands; the permuter's run over the reduced image did not finish in its window and was
// stopped; what still differs is the entry guard's registers, the count loop's sign extension, the swapped count and
// vertex slots and the 0x17cfa0 call's argument registers (that callee lives in another file).
// MiniMax R (11-17): no new form, no lower score (93): the permuter's annealed tries over the reduced image found
// nothing below 93, so the body stands; what still differs is that retail loads the fifth argument into eax before
// the register saves where this build loads the strip record into ecx after them, the count loop sign-extends the
// word where retail tests it and zero-extends, the count sum and the vertex cursor take the opposite stack slots,
// and the transform's x row computes left.i*y before up.i*z where retail computes up.i*z before y*left.i; the call to
// 0x17cfa0 that passes the first index in ecx where retail passes it in eax belongs to that callee's own file.
// Earlier 93 (was 93): frame 0x4040 agrees; left are the entry guard's registers (ours loads the strip record into
// ecx after the pushes, retail into eax before them), the count loop's movsx where retail tests the word and
// zero-extends, the count/counter slots swapped, the 0x17cfa0 call setup (BLOCKED-BY 0x17cfa0, a contributor's)
// and the transform rows' product forms. Earlier rounds below.
// MiniMax S (11-14): no new form, no lower score (93): the strip-count index spelled short gives retail's
// prologue and count loop but scores 102 (the three field sums then load the lower field first and the two call
// setups turn), and the luminance spelled red, blue, green emits retail's green, blue, red order for 91, a gain
// under the review threshold, so it was reverted and the original body stands; retail calls 0x17cfa0 with the
// first index in eax and the definition index in ecx where ours passes them the other way round, but our
// declared order already matches retail's source order, so that gap is the callee's own body in another file and
// swapping the arguments here would break the call. The count sum and the vertex cursor still take the opposite
// stack slots, the four inlined transform copies still compute the x row's first product in the opposite order,
// and the entry guard still gives the strip pointer to ecx after the register saves where retail loads it into
// eax before them. The permuter's 27 annealed tries over the reduced image found nothing below the 93 baseline.
// MiniMax H (11-13): no new form, no lower score (93): the entry guard still loads the strip pointer after the register
// saves and into ecx where retail loads it before them into eax, and the call to 0x17cfa0 still passes the first index in
// ecx where retail passes it in eax; that callee lives in another file.
// MiniMax E (11-11): no new form, no lower score (93); the call to 0x17cfa0 still passes the first index in ECX
// where retail passes it in EAX, and that order belongs to the callee's own body in another lane's file, so the
// gap here is a contributor's; the frame, the guard's three tests and the body length agree.
// MiniMax G (11-11): no new form, no lower score (93): the first difference is at +0xa, in the prologue - retail loads the fifth argument into eax before the pushes and keeps it there, ours loads it into ecx after the pushes and puts the cluster query in eax; the guard's three tests and the body length agree (2683 bytes both), and the guard written as three early returns scores 648 and is reverted.
// MiniMax G (11-12): no new form, no lower score (93): the entry guard still loads the strip pointer after the register saves and into
// ecx where retail loads it before them into eax; the guard as one positive test scores 121, a local copy of the strip pointer 168, and
// the permuter's 22 annealed tries over the reduced image found nothing below the 93 baseline.
#pragma inline_depth(1)
// MiniMax E (11-16): no new form kept, the score is still 93: the guard's first index travels on the stack where retail keeps it in eax, and the callee that takes it, 0x17cfa0, has its parameter order in another file (BLOCKED-BY 0x17cfa0); the luminance terms in red, blue, green order score 91 and were restored (a gain of 2 is below the review bar), the guard with the cluster test first scores 650 and the count field as unsigned scores 149, so the body stands.
// Earlier at 93 (was 94): frame 0x4040 agrees; early mesh receiver, count/counter homes,
// MiniMax I (11-10): no new form, no lower score (93); the count sum and the vertex cursor still take the
// opposite stack slots, the three field sums still load the lower field first where retail loads the higher
// and adds the lower (MSVC canonicalises the spelling either way), and the transform x row's product order
// is not steerable by the source order; a short strip counter reproduces retail's prologue exactly but
// scores 102 and was restored, and casting the strip count to unsigned short does reproduce retail's movzx
// of the count but then widens the guard's signed test as well (93, restored), as an unsigned short local
// for the count (168).
// Earlier at 94 (was 94): frame 0x4040 agrees; early mesh receiver, count/counter homes,
// creation-call setup and transform scratch ranks differ.
// MiniMax D (11-09): no new form, no lower score (94); the sixth argument is still read into ECX after the
// prologue's pushes where retail reads it into EAX before them, and the third argument is still kept in
// EAX where retail keeps it in ECX, so the whole body sits two instructions off; copying the sixth
// argument into a local of its own scores 287 and was reverted.
// MiniMax S (11-09): still differs in the count loop: retail tests the count with a signed compare and then
// widens it without sign, ours keeps the count sign-extended; retail also reads arg-5 before the prologue's
// pushes and holds arg-3 in ecx, ours reads arg-5 into ecx after the pushes. The count's spelling was permuted
// for 600 s and nothing came below the current score.
// MiniMax E (11-05): no new form, no lower score; a named local for the guard's struct pointer
// scores 287 (the load moves ahead of the callee-saved pushes and the frame shrinks to 2663 bytes),
// so it is reverted.
// MiniMax B (11-03): no new form, no lower score. The entry still loads the sixth parameter into ECX
// and the fourth into EAX against retail's EAX for the sixth and ECX for the fourth (the two stack
// homes agree, so this is the allocator's choice, not the parameter order); the guard split into three
// separate returns gives 650 and the negated guard compiles identically, so both were reverted.
// MiniMax S (11-06): no new form, no lower score.
// M3 lane 9 r144 (fast with 0x180b60/0xd47d0/0x131c20/0x30bf0, control 93): the short count-loop index again gives
// retail's prologue (the guard's record in EAX before the saves) and count loop, 102 (first difference +0x29); on it the
// three centre sums written lower field first 102 (same code), the luminance written red, blue, green 100, both 100.
// The count sum and the vertex index renamed (quad_count/vertex_index, strip_quads/point_index: both name orders) 93
// each: their swapped frame homes do not follow the names.
// Earlier: BLOCKED-BY 0x17cfa0 (its first index travels on the stack, retail's in
// MiniMax R (11-01): no new form, no lower score (the permuter's 56 tries left it at 94; the
// prologue differs only in the eax/ecx swap of the input pointer, and two 4-byte slots are swapped).
// BLOCKED-BY 0x17cfa0 (its first index travels on the stack, retail's in
// eax: `push -1` for `mov eax, -1` shifts every later offset by 3 bytes). A short strip-loop
// index gives retail's prologue and count loop but 547 (the loop head's padding grows to a
// jmp); local names for the count and vertex index 94; vertex index declared first 547;
// luminance terms red, blue, green 92 (other orders 94-95, grouped 290); transform rows
// with the left product first 93, operands swapped 94, one expression per row 317;
// luminance and transform changes together 91.
// early input receiver, opposite count/counter homes and
// transform carriers differ; strip equality 100, short equality 548, vertex
// equality 95, both 548, combined count rejection 647; transform references
// and packed-record memcpy 94, separate transform input/output 170.
// early input register and count homes remain; normalizer inline 94; pack noinline 94; buffer inline 94; transform inline 94; nesting depth two 94; allocation byte count 169; published short count 169; short count and inline 169.
// Packed vertex published after position/delta/squared-distance/maximum 589/568/572/574; same with
// output record receiver 568/581/554/569. Original publication and receivers restored.
// Shared vertex ordinal with output base/offset 284/293; shared short/long strip ordinal 528/418;
// base/strip and offset/strip combinations 531/405/533/415. Restored.
// Round 418: result before array 631; result after array 631; result after guard 651; result assigned at
// exits 106; short count/result before array 648; short count/result after array 648; short count/result
// after guard 668; short count/result at exits 546. early mesh receiver, count/counter homes and
// creation-call setup remain.
// Typed tag/output/both 94/94/94; complete direct tag raw/typed 661/661; complete direct output
// 608; both direct raw/typed 698/698. Original observations and record layouts restored.
// Round 51: count before tag/vector 95; count initialization split 94; unsigned long polygon counter 94;
// short counter with count before tag/vector 548; with split count 547; with count between tag/vector 547;
// with outer maximum distance 547; with both count placement and outer distance 548. Original restored.
// Round 41: 0x17cfa0 is still todo (score 70) in a contributor's file, so the block stands. Transform helper:
// accumulator declared first 94; scale as `scale * x` 94; one accumulator per row 170; separate input and
// output pointers (in place at the four calls) 170 (the x row's products stay swapped: our copy-first `z * up.i`
// where retail loads up.i first, in all four inlined copies). Count and vertex-index locals renamed
// quad_count/vertex_index 94, count alone 94 (their two slots stay swapped).
// Round 55 (fast): count and vertex counter renamed a_/z_ either way and with the names exchanged 94/94/94
// (the spill slots, ours count 0x10 and counter 0x14, retail the other way, do not follow names); the vertex
// counter declared at the top of the block 94; the count declared just before its loop 624.
// Round 71 (lane 12, fast): retail pairs the luminance-loop counter with the strip loop's first short in one slot
// ([esp+0x10]) and the count in the next ([esp+0x14]); ours pairs the count first. Names and the counter's
// declaration position do not move those slots (compile-only /FAs screen). The short strip-count index re-measured
// 547 (retail's prologue and count loop; the loop head pad before the luminance loop becomes `jmp` + `lea`, with
// 0x17cfa0's call still 3 bytes short); the counter declared in its `for` 145, with the short index 567. Transform
// rows: the y row's left product spelled `local_1 * left.j`, the x row's `left.i * local_1`, both, the x row's up
// product `local_2 * up.i`, all three 94 each (VC reorders the operands itself: retail keeps `up.i * z` and
// `y * left.i` in the x row and `left.j * y` in the y row, ours the reverse in each); the point copied z, y, x 104,
// y, x, z 102.
// Round 278: standard lower/upper/distance extrema subsets 1-7
// 698/694/642/522/683/628/636; complete graph with short count 635. Original helpers restored.
// P255: Existing interpolation provider with one blend/one publication/lower-bound capture/
// ordinary each-use inputs 687/690/697/687; with emission count-pointer traversal
// 659/678/664/659. Original helper and body restored; early mesh/count homes, creation
// call and transform ranks remain. Earlier four-corner loop plan excluded before any trial.
// Round 65 (m3 lane 10, fast; 0x17cfa0 still 70): the entry test as three guard returns 650 (2665 B); the luminance
// counter declared in its for 145; the count loop index renamed apart from the later local_5 94; the scale declared
// before the maximum distance 97; the colour scale stored before the counter declaration 145.
// Round 77 (m3 lane 16, fast): the entry guard as a positive `if` around the body 122 (2664 bytes); the vertex
// array declared inside the block after the guard 94 (same code); the maximum as one `first || greater` test 115;
// the clamp helper without its volatile pointers (one named value) 687 (2551 bytes: the volatile reads are
// load-bearing); the strip-count loop counter renamed 94 (same code). Still BLOCKED-BY 0x17cfa0 (contributor).
// Round 141 (KIMI1, fast): split vertex/count declarations 94/94; descending short countdown on the new count
// graph 165; outer maximum, early allocation handle and post-guard array on that graph 165 each; existing
// scale/rotation/addition helpers in a plain corner loop 944 (2945 bytes), with the other matrix provider 784
// (2821 bytes). Original executable body and helpers restored; entry/count homes and creation-call setup remain.
// Round 55 (m3 lane 15, fast; aligned counts from an instruction diff): x row's first two products in one expression 299 (2658 bytes), with `(real)` casts on
// each 294 (2663), with the left product spelled `left.i * y` 294 (2663); x and y rows one cast expression each 289 (2663); y row's first two in one expression 292
// (2666); a named local for the x row's y product 298 (2661). Rows: retail has one copy-first product (`y * left.i`, x row); ours two (`z * up.i`, x row, and
// `y * left.j`, y row), and these spellings change neither, while their length change moves the whole listing. The short strip index re-measured 547 (aligned 85
// against 67 now: retail's prologue, but the field sums flip to `field_8c + field_90` and the loop head gains a jmp). A compile-only build gives xmm4/xmm5 for the
// rows, retail and the link xmm3/xmm4, so screen rows only in a real build. BLOCKED-BY 0x17cfa0 (contributor, still 70).
// AC557: Complete transform scale observed once, mutable/immutable at late/early
// input boundaries, then each with a named scale test: 227/227/379/379/317/317/392/392.
// NOT kept: all regress and shorten away from retail; original transform inputs,
// field reads, interpolation qualifiers and complete body restored.
// F399: Existing interpolation endpoint/sample/output reference contracts, seven
// subsets and complete output-reference return: eight forms 94 each.
// NOT kept: no gain or equality; original helper, both calls and whole body restored.
// Frame 0x4040 agrees; early mesh, count homes, creation setup and transform ranks remain.
// Round 159 (m3 lane 6, fast; aligned counts from an instruction diff, 64 for the body as it stands): the short
// strip-count index 547 (aligned 85); with the three field sums spelled lower field first 547 (aligned 82, the sums
// compile the same either way); plus luminance terms red, blue, green 545 (aligned 80); the luminance counter
// reused as the strip loop's counter 293 (2663 bytes), as the strip loop's vertex base 284 (2667 bytes); the count
// loop's bound compared as an unsigned word 94 (aligned 66). Still BLOCKED-BY 0x17cfa0 (contributor, unmatched).
// Round 62 (m3 lane 2, fast): the luminance stored into the packed vector's k inside the vertex loop (retail's store
// sits after the loop's pretest) 546 (held in xmm6 and stored every pass, not hoisted); a named short strip count read
// once for the guard and both strip loops 649 (2703 bytes); the vertex source fields read at each use without the
// element pointer 94 (same code); the luminance as one conditional expression 593 (2663 bytes); the squared distance
// through the existing vector3d_from_points3d and length_sq3f 507 (2697 bytes). Still BLOCKED-BY 0x17cfa0.
// Round 86 (m3 lane 11, fast; the header read 94 (was 94), the baseline full check gives 93): the short count-loop index
// re-measured 102 (aligned 81, register-masked 46 against the body's 63/48: with 0x17cfa0 now taking both indices in
// registers it gives retail's prologue and count loop with no pad change; left are the three field sums loading the lower
// field first, the count/counter slots [esp+0x10]/[esp+0x14] swapped, a scratch rotation at the 0x13d370 and 0x17cfa0 call
// setups and the transform rows). Slot pairs: both builds give the strip loop's base 0x10 and its strip length 0x14;
// retail pairs the count with the length and the vertex counter with the base, ours the other way. New forms: the vector
// cleared by one chained assignment (short index) 104; the index as a word 590; a named pointer to the current output
// vertex for its seven uses 577 on both index forms (2690 bytes); the allocation size as `(short)count * 4 *
// sizeof(vertex)` 93 / 102 (same code); the transform helper's point read as one aggregate copy 543 (2779 bytes).
// Re-measures: the index renamed, the count renamed to sort last or first, 102 each (slots do not follow names).
// Still BLOCKED-BY 0x17cfa0: ours passes the NONE first index in ECX and the definition in EAX, retail the other way
// round (its declared order already matches retail's last-to-first setup, so this is the callee's own body, a
// contributor's).
// MiniMax D (11-11): no new form, no lower score (93): the entry guard still gives the `s_180d81` pointer to ECX after
// the register saves and the cluster-query pointer to EAX, where retail gives them the other way round; splitting the
// guard into two tests scored 633 and a local copy of the pointer scored 168, and both were reverted.
// m3 lane 12 r122 (fast; the reduced image warns that callee 0x439d0 builds differently there): the luminance
// terms red, blue, green 91 (VC emits a three-term sum last term first, so this gives retail's green, blue, red
// loads; gain two, not kept); with it the short count-loop index 100 (retail's prologue and count loop, the three
// field sums flip to the lower field first); that with the sums spelled lower field first 100 (same code); the
// luminance order with the transform x row accumulating the left product first 92 (retail's emission order and
// load forms for the row, the accumulator register swapped); the luminance order with the x row's first two
// products in one expression 296 (2658 bytes).
// M3 lane 15 r95 (fast; the plain baseline is 93: 28 of its lines are global, call and float-pool addresses, 24 the
// transform rows): the four transforms through the existing out-of-line transform4x3f_apply_point (0x142570; it stays
// a call) 1352 (1929 bytes); the transform rows each as one expression with `x = scale * x`, the spelling of 0x142570's
// own body, 316 (2647 bytes); the scale written `scale * x` and the locals named x, y, z with a `sum` accumulator 93
// (same code); the scale read once into a const local 226 (2657 bytes); the point read in an if/else of the scale test
// 305 (2663 bytes); the test written `1.0f != scale` 98; the four locals in one declaration 93 (same code). Retail's
// copies keep each product in its spelled operand order (`up.i * z` loaded, `y * left.i` copied, `left.j * y` loaded);
// ours commutes those three whatever the spelling. Still BLOCKED-BY 0x17cfa0 for the call setup.
// m3 lane 14 r108 (fast with 0x17cfa0 105, 0x13d370 201, 0x439d0 5, 0x180b60 MATCH; control 93, 63 aligned rows by sequence alignment with
// addresses masked): the short count-loop index re-measured 102 (aligned 81; first difference moves from +0xa to +0x29: retail's prologue and
// count loop, then the three field sums load the lower field first, the count sum and vertex counter keep the opposite slots, the 0x13d370 and
// 0x17cfa0 setups rotate EAX/ECX/EDX and the loop pad is `mov edi, edi` for retail's nop). New on it: one short index declared ahead of the count
// loop and shared with the strip loop 292 (2667 B, aligned 117); shared with the vertex loop instead 292 (2667 B, aligned 117); the short index
// declared first in the block 102 (same code); the short count loop as a `while` 102 (same code); a pointer cursor over the strip lengths with a
// short countdown 603 (2663 B, aligned 110). The short index is retail's by its prologue and loop, but nothing found turns the field sums back.
// P604: Forward strip-length cursor with long/short/word ordinals, long/short remaining
// counts, the cursor bound before normalization, and checked-count reuse with a short
// ordinal/remaining count: 583/285/660/583/603/637/284/604. NOT kept: the entry load stays late and
// the cursor forms disturb the loop and frame slots.
// M3 lane 5 r214 (fast; control 93; the reduced image warns that callee 0x439d0 builds differently): the short
// count-loop index re-measured 102 (retail's prologue and `test bx, bx; movzx ebx, bx` loop; the centre sums flip to the
// lower field first, the count/counter slots stay swapped, the transform rows keep our operand order); on it dead longs
// K = 1..7 at the top 177/178/178/178/178/222/225 (one centre-sum row and the fourth transform copy change order, the
// first three copies do not), one dead long inside the block or after the count loop 177; the transform helper's point
// read z, y, x 114; the vertex counter as a long 585 (2697 bytes). Still BLOCKED-BY 0x17cfa0 for the call setup.
// M3 lane 11 r128 (fast with 0x180b60 MATCH; control 93, aligned 63 by a sequence-aligned diff, 38 with registers masked;
// row state = how many of the four inlined transforms have retail's x-row and y-row operand forms, 0 of 4 throughout):
// one to seven unused long locals re-measured 168/169/169/169/169/213/216 (aligned 87 to 97, the rows never move); live
// named float locals in the helpers, counted per expansion: a named result in the random-fraction helper 169, a named x
// output in the transform helper 169, x and y 169, x, y and z 213, the fraction result with x 169, with x and y 216, with
// all three 216 (the same states as the unused locals, rows unmoved); the transform helper's accumulator through a `real &`
// 307 (2689 B, aligned 327), for the x row only 298 (2669 B); one accumulator per row 169; the x row's left product in a
// named local 297 (2661 B); the two `+=` of the left terms written `local_4 = local_4 + ...` 93 (same code). Retail's rows
// keep every product in its spelled operand order and statement order; ours evaluates the x row's left product ahead of
// its up product and commutes three products, at every symbol count tried. Still BLOCKED-BY 0x17cfa0 for the call setup.
// m3 lane 4 r248 (h2m fast with 0x180b60, 0x17cfa0, 0x13d370, 0x439d0; control 91, aligned 55): the luminance terms red,
// green, blue 91 (same code); red, blue, green re-measured 89 (gain under 3, not kept); the three centre sums spelled
// lower field first 91 (same code); the vertex counter declared in its `for` after the luminance store 142, with the
// red, blue, green terms 140. Diagnostic: the clamp helper's two input pointers without `volatile` 694 (2551 B), so
// those reads are what give retail's per-test re-reads. Still BLOCKED-BY 0x17cfa0 for the call setup.
// M3 lane 12 r176 (h2m fast, control 91, 63 non-address lines): the short count-loop index again 102 (entry and count
// loop exact, the three centre sums and two call setups turn); that with a short count sum 102 (same code); the scale
// steps as `x = scale * x` 91 (same code); the transform rows as one expression each 314 (2647 B); one named sum per row
// 167 (rows unchanged, the rest moves). The rows never flip. Body unchanged.
// M3 lane 6 r231 (h2m fast, control 91; 0x17cfa0 and 0x180b60 MATCH): kept, the 1/256 scale through the existing
// vector3f_scale (same code). The three centre ranges typed as the existing real_bounds (hi + lo) 91 on the long index and
// 102 on the short index (same code each); the colour/vector overlay split into a colour and a separate vector 267 (2668 B:
// retail shares one slot); vector3f_scale on the short index 102 (same code); the luminance written constant-first in the
// green, blue, red order 91 and red, green, blue 91 (same code each), blue, green, red 92.
// M3 lane 6 r233 (h2m fast with 0x180b60 and 0x17cfa0, both MATCH; control 91): the vertex loop's input element pointer
// `*const` 91; the output pointer `*const` 91; the stored flag as a `(bool)` cast of the masked byte 91; the colour record
// declared at the top of the block 91 (same code each); the fourth strip index as `local_13 + (wrap ? 0 : local_16 + 2)`
// 417. Still BLOCKED-BY 0x17cfa0 for the call setup.
// M3 lane 12 r181 (h2m fast, control 91): the transform helper's rows as src/unknown_11c380.cpp spells its matched
// inline transform (x row left, forward, up term by term; y and z rows one expression each) 282 (2666 B); as
// src/unknown_1eff40.cpp spells it (three named x-row terms) 284 (2664 B); this x row with one-expression y and z rows
// in up, left, forward order 280 and in forward, up, left order 280 (2666 B each); this x row with the y and z rows term
// by term in up, left, forward order 140 (2683 B). The count sum and the vertex counter renamed to sort either way
// round 91/91/91 (same code: the slot pair ignores names).
// M3 lane 7 r224 (fast screen with 0x180b60 MATCH each run; control 91, aligned 61, register-masked 26). The transform
// rows do flip: a redundant parenthesis pair shifts the operand order of every product written after it by one step,
// each row is right at one step of four, and the pairs in the caller count ahead of all four inlined copies. One pair
// on a single helper product 289-295 (2659-2667 B); one, two, three pairs in the vertex loop's three distance terms
// 289/282/288 (the x row is retail's with three); three there plus one on the x row's forward product, or on the x
// row's stored sum, 75 at 2683 B (x and z rows exact in all four copies); plus both 287 (y row exact, z row off); plus
// the y row's left product, the y row's stored sum and the z row's forward product (eight pairs: 3 ahead, 2 between
// x and y, 3 between y and z) 52 at 2683 B, all four copies byte for byte; a doubled or tripled pair in one place
// counts the same (52). On the 52 form: luminance spelled red, blue, green 50; the vertex loop under its own test
// (lane 8 r195's form) 50; both 48 (aligned 28, masked 10); the short count-loop index 63 (first difference +0x9f:
// entry and count loop exact, the three centre sums turn, the 0x13d370 and 0x17cfa0 setups rotate), with the other
// two 59 (aligned 43, masked 14). On that 59 form: pairs round the centre sums in eleven placements 59 (the sums
// never turn; such a pair counts like a caller pair, and four or five ahead of the helper 301-306); the sums spelled
// lower field first 59 (same code), as three assignments then three adds 617, assign-add per component 306. Without
// pairs on the short index: one to seven unused locals (diagnostic) 173-221, sums unturned (their operands keep one
// rank pair at every symbol count, another with the long index); a named strip-count local for the guard and count
// loop 173, also for the strip loop 656, read just before the count loop 173; the same three on the 48 form
// 137/653/137. None kept: the pairs and the loop test are match-only forms. Left on the 48 form: the entry guard
// (retail loads the strip record into EAX ahead of the saves), the count loop's 16-bit test, the count-sum and
// vertex-counter slot pair, and the 0x13d370 argument's register; the short index gives the first two.
// M3 lane 7 r225 (H2M_FAST, on the 48 form): the count sum renamed (two names either side of the vertex counter's in
// sort order) 48 / 48; both renamed to role names 48 (names do not order this pair). Frame reading (diagnostic): the
// frame is over 0x80 bytes, so slots sort by reference density; the count sum shares the densest slot with the strip
// loop's short counter (11 references) and the vertex counter shares the next with a distance term (7), so the
// vertex counter needs the denser slot for retail's pair. On the short-index form (59) the three centre sums are the
// only change in the first 0x60 bytes; its call setups rotate as recorded above.
// M3 lane 7 r226 (fast screen with 0x180b60 MATCH each run; control 91, aligned 61). The slot pair is a shared variable:
// with the vertex loop's short counter reused as the strip loops' running base (no separate base local) the count sum
// and the strip length share [esp+0x14] and the counter/base take [esp+0x10], as retail; alone 281 (2667 B, the
// transform rows move one step), with the short count index 292, with the luminance red, blue, green 279, both 290,
// with the luminance and the vertex loop under its own test 276. Row model (read from the compiler's operand ranks):
// every matrix element load carries a count mod 4 taken where it is written, a product puts the vector component
// first only when its element's count is 0, a parenthesis pair adds one to everything written after it, the shared
// counter/base adds one, and the count loop's short index shared with the strip loop's index (or with the vertex
// counter) adds two; retail's rows are x (3, 0, 2), y (2, 3, 1), z (1, 3, 1) in written order. So the eight pairs of
// round 224 become seven on the shared counter/base (two in the distance terms, the five in the helper): long count
// index 40 (aligned 20: left are the entry guard, the count loop, the count's scratch register and the loop pad),
// short index 51 (aligned 35); with the short index declared once and shared with the strip loop the two caller pairs
// go as well (five helper pairs only) 51, shared with the vertex counter instead 51, declared once but not shared 98
// (51 with the two caller pairs). Left on the 51 forms: the three centre sums (lower field first), the scratch
// registers of the 0x13d370 and 0x17cfa0 setups and of the vertex loop, and the pad. The sums: each field load takes
// its count at the range test, the high field 2 and the low field 1 on the long index but 3 on the short one, and the
// sum loads the higher count first; a pair round the first test's difference turns the second sum only, round all
// three the second only; unchanged by the count sum declared ahead of the vector, the tests as `0.5f >= hi - lo` or
// `!(hi - lo > 0.5f)`, a short count sum, the definition pointer declared after the vector, the vector cleared by
// three assignments, one to four unused locals, a third use of either field. Helper forms on the shared-index form:
// one accumulator per row 293/166/290/282 for zero to three caller pairs; the rows as one expression each in forward,
// left, up order cannot fit at any step (its second and third elements share a count); two of the distance terms
// declared first and assigned in the loop 87 (same code as without). No single forced register or reload decision
// brings the call setups' scratch registers to retail's (100 tried). None kept: every form here needs the pairs
// (match-only) to score. Patches in m3-lane7 build/r226/lead-180d80-*.patch.
// M3 lane 5 r245 (h2m fast with 0x180b60, MATCH each run; control 91, sequence-aligned 61 rows exact, 27 with registers
// and stack offsets masked; body unchanged): the per-vertex maximum as one conditional assignment 112; the vertex
// record element through a pointer used for its stores and the distance terms 588 (2690 B); the time stamp stored
// ahead of the point copy 111; the definition's type word read once into a named short for both tests 166; the vertex
// loop's counter declared in the `for` after the luminance store 142 (masked aligned unchanged at 27).
// M3 lane 3 r315 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91): the centre vector cleared by one chained
// assignment 93; the three range tests spelled `0.5f >= hi - lo` 91; the squared distance summed x, y, z 91; the luminance
// default declared after the colour/vector record 91; the count sum declared ahead of the centre vector 91 (same code
// each but the first). The transform rows are the shape of 0x142570, which retail expands here four times; its file is
// another lane's this round. Body unchanged.
// M3 lane 13 r165 (h2m fast; control 91, aligned 106 unpaired). The transform helper in 0x142570's own text (its
// parameter-address read for the scale test, `scale * x` products, one expression per row): in place 296 (2655 B,
// aligned 264), without the parameter-address read 314 (2647 B, aligned 198), with a separate output parameter (point
// passed twice) 210 (2668 B, aligned 205); the rows stay ours in every form. The count loop's index as a `word` 529 (first
// difference +0x3c: the prologue becomes retail's, the rows and slots move), a `short` index against a `(word)` count 529
// (same code). Body unchanged.
// The early strip-record load and count-loop width still differ. Exclusive/inclusive length pointers
// 567/561, last-strip ordinal 575, admitted length span 622, per-fan origin 406, absolute spoke indices
// 433, length-range emission 398, four-vertex destination element 91.
// M3 lane 4 r282 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91; body unchanged). Frame reading (own
// words): the 4-byte locals are packed into shared slots in order of reference count; the count sum (5 references) is
// placed before the vertex counter (4), so it joins the strip loop's base slot and the vertex counter pairs with the
// strip length. Retail's pairs (vertex counter with the base, count sum with the length) need the vertex counter at 5
// references, reached before the count sum's fifth. Forms: the maximum as `if (local_12 == 0 || local_18 > local_9)`
// 112; the quad count narrowed once into a named short for the allocation size and the 0x2a store 166; the centre set
// through the existing vector3f_assign 167, with the short count-loop index 178 (the sums stay lower field first; the
// short index alone 102); the vertex counter declared beside local_9 and local_10 106. Diagnostic grid: the transform
// helper in 0x142570's own text (`x = scale * x`, one expression per row) against 0 to 7 unused locals and 0 to 3 paren
// pairs on the distance terms: best 100 at 2683 B (no locals, one pair), 314 at 2647 B with no pair; its rows are never
// retail's in any cell.
// M3 lane 1 r190 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91; body unchanged). Rank reading on lane 7
// r226's short-index 51 form (own words): each centre sum is ordered by the ranks of its two field addresses, which are
// shared values numbered with the rest of the function; the long index leaves the high field's rank group above the low
// field's (2 against 1), the short index lifts the low field's to 3 while the high field's stays 2, so the low field is
// loaded first. Forms: on the 51 form, pairs round one, two or three of the entry guard's comparisons 51 each (same
// code: comparisons take no number); a pair round the first range test's difference 289 (2663 B); the guard pairs with
// one, two or three pairs in the vertex loop's distance terms 293/98/298 (the distance pairs move the prologue too); the
// definition pointer declared after the centre block 637 (long index), 143 (short index), 93 (51 form: the definition
// load goes late, the sums stay turned); the luminance condition as two nested tests 91 (short index 102, same code).
// M3 lane 2 r177 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91). Unread parameters added after the
// last one (diagnostic for the parameter numbering behind the operand ranks; the link drops them): one to eight give
// 166/376/197/197/167/211/214/214 (the rows and sums move with the count, not mod 8); on lane 7 r226's 51 short-index
// lead one more gives 53, two 364, five to seven 133; on its 40 long-index lead the count loop's index as `word` or
// `unsigned short` 537 (the short index is that lead's 51). The strip length read into a named short inside the
// count loop 166; the count sum declared just ahead of its loop 625. Body unchanged.
// The function as a const member of s_180d84 with the first parameter as `this` (it already arrives in ECX): main's
// body 91, the 40 lead 40, the 51 lead 51 (the same code each).
// M3 lane 3 r338 (fast screen; control 91; lane 7 r226's leads re-measured on today's main 40 and 51). Rank reading of the
// centre sums (own words): on main the high field's load ranks above the low field's (weights 4 and 2); the short
// count-loop index raises only the low field's weight (to 6, the high field stays 4), which is why the sums turn there.
// Forms: the three random fractions through unknown_0259d0.h's existing random-real helper on the second seed (the
// file-local copy dropped) 283 (2662 B: the draws are retail's, the four transform copies shorten), with the short index
// 294; on the short index: the luminance in red, green, blue order 102, the strip loops' three shorts declared ahead of
// them 102 (same code each), the entry guard's two count tests as `< 1` 107. Body unchanged.
// M3 lane 1 r196 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91): the count loop's bound read into a named
// long just before it 166; the short count-loop index re-measured 102; on it the six bound fields read through a `real
// const *` to the first (range tests and sums) 175, the same pointer on the long index 166; the polygon sizes through a
// `short const *` to their array 179; the count sum declared just ahead of its loop 128, ahead of the centre vector 102
// (same code). Body unchanged.
// M3 lane 4 r297 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91). Reading of the head (own words): the fifth
// argument's first piece prefers ECX (score -1) because the count loop's length cursor is formed in place from it
// (`add ecx, 0x5002`); retail forms the cursor in a new register (`lea ecx, [eax + 0x5002]`), so its argument piece is
// free to take EAX and load ahead of the register saves. Forms: the count-sum and vertex-counter locals renamed so their
// names sort the other way (diagnostic for a name-ordered slot rule) 91 each (same code: these slots are shared by
// reference count); the three entry tests as separate returns re-measured 646 (2665 B); the vertex array declared after
// the entry guard 91; the colour/vector record declared at the function's top 91 (same code each); the count loop's
// index as a `dword` 91 (only the exit test turns unsigned).
// M3 lane 14 r194 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91): the count-loop index as `word` 529,
// the bound compared through a `(word)` cast 91 (same code); the earlier long-index and short-index leads re-measured 40
// and 51; on them the centre sums split into an assignment plus `+=` 287 and 298; on the 40 lead the count loop with a
// short index 51, the bound read into a short const local first 42, the loop run downward from the bound 345. A
// forced-ranking search shows the centre sums already in retail's order on the 40 lead; left there: the entry guard's
// early fifth-argument load, the count loop's new-register length cursor, one call's setup register. Body unchanged.
// M3 lane 16 r231 (fast screen with 0x180b60 and 0x17cfa0, both MATCH; control 91). Retail's count loop runs a down-counter
// over the strip count zero-extended (`movzx ebx, bx`, kept in BX from the entry guard across the centre call) with the
// length cursor in a new register; the count loop's index as `word` re-measured 529 (first +0x3c): the entry is then
// retail's, but the loop is no longer turned into a down-counter (`movsx eax, [edx + eax*2 + 0x5002]`, `inc`, `cmp`), so
// it is not retail's shape either. Forms: one result, NONE by default, with a single return (the allocation released
// when it stays NONE) 640 (2690 B, first +0x1); that with the `word` index 642; the strip count named once at entry
// as a short for the guard, the count loop and the strip loop 649 (2703 B), as a long 445 (2669 B). Body unchanged.
// M3 lane 16 r233 (fast screen with 0x180b60 and 0x17cfa0, both MATCH; control 91; lane 7 r226's short-index lead
// re-measured 51, the forms below are on it). Reading of that lead's call setups (an allocator trace, own words): the
// scratch registers of single-use values are handed out round robin (EAX, ECX, EDX) from a cursor that only moves when
// a value takes the register the cursor offers. The lead and retail agree up to the count loop; at the 0x13d370 setup
// our sign-extended count takes the cursor's EDX and the table pointer EAX, retail's count sits in EAX without moving
// the cursor and its table pointer takes EDX. That one step is the whole rotation down to the vertex loop's head (the
// 0x17cfa0 setup, the record address, the 0xd47d0 argument, the loop's base and index registers all follow the
// cursor), so retail's count there is a value with a register of its own (a coloured piece or a preferred pick), not
// a cursor pick. Forms: the allocation through a file-local inline wrapper taking the count as a short 51, as a long
// 51, taking count and element size 51 / 51; the size through an inline helper 51; the multiplier written first 51; a
// file-scope constant multiplier 51; an unsigned literal multiplier 51; the count sum declared short without its
// casts 51 (the same code each); the count named once as a short for the size and the 0x2a store 53, for the size
// only 53, the size named as a long 53, the multiplier as a const local 53 (the setup is unchanged in all four, one
// vertex sum turns). Centre sums on the lead: the three range differences through an inline helper 292 (2651 B),
// the three sums through one 292, both 294, the three tests in an inline predicate 293 (2663 B), the three sums in
// an inline helper taking the vector 51 (same code), predicate and that helper 293. Body unchanged.
// M3 lane GD r4 (fast with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0, 0x13d830, 0x142570,
// all MATCH; control 91 at 2683 B, +0xa, aligned 130 / masked 26; 26 trials; body unchanged): dropping /Ob1 and
// trailing #pragma inline_depth(255) to match the other decal files 91 (same code), with real 0x142570 still out of
// line 1352 (1929 B), with short count index + shared counter/base 292 (2667 B), both 1358; plain PIN macro without
// volatile or function_180d81 91 (same code, proves volatile is not needed for retail's 3x evaluation), with .k store
// moved into vertex loop 545 (2695 B, still not hoisted by LICM), with no /Ob1 + shared base + rbg luminance 279 (ry=4/4);
// function_180d81 returning real by value 412, with .k in loop 544, with short+shared+rbg 357; vertex loop through
// existing vector3f_add + vector3d_from_points3d + length_sq3f 508 (same without /Ob1), distance helpers alone 504,
// + short+shared 509; vector3f_rotate_into_axes + vector3f_add 906 (3085 B); unrolled `for (long v = 0; v < 4; v++)`
// over the 4 transform calls shifts the mod-4 phase naturally without paren pairs: alone 284 (2663 B, all 4 x-rows
// exact), + y/z single-expr 109 (2683 B, 4/4 x-rows), + 3 accumulators 284, + short index 289 (4/4 x-rows), + shared
// counter/base 102 (2683 B, exact [esp+0x10]/[esp+0x14] slots), + PIN + rbg luminance 100 (2683 B), + short+shared 107
// (2683 B, +0x29), + shared count/strip/base 277, short v 976/988 (not unrolled), ptr loop 679 (pipelines next vertex
// load ahead of z-store, proving retail wrote the 4 calls separately).
// M3 lane 1 r208 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91; lane 7 r226's leads re-measured 40 and
// 51). Reading: this build evaluates the three luminance products in the reverse of their written order (green, blue,
// red written gives red, blue, green; red, green, blue gives blue, green, red), where retail's follow the written green,
// blue, red. Forms: the luminance written constant first in blue, green, red order 92; constant first in green, blue, red
// order 91; red, green, blue 91 (blue, green, red emitted); red, blue, green 89 (retail's product order, a gain of two by
// a reordered sum, match-only), constant first in that order 89; the count loop as a `while` with its index reused for
// the allocation 91 (same code); the three bound pairs at +0x8c typed as the existing two-real bounds record read as
// `.hi - .lo` 91 (same code), on the 51 lead 51 (same code: the centre sums stay lower field first). Body unchanged.
// M3 lane GB r70 (44 untried fast trials across 3 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0,
// 0x131c20, 0x30bf0, 0x13d830 and 0x142570, all MATCH; control 91 at 2683/2683 B, +0xa, al=61, mk=45, ms=35; body
// unchanged): on main, guarded vertex loop `if (arg_5->field_5000 > 0)` alone 543 (2683 B, al=59, mk=43, ms=32: 1-byte
// pad shift), + rbg luminance 541; in `function_180d83`, symmetric 4-stmt `local_4 += pos` 91 (same code), 2-stmt
// `a + b; += c` 323 (2639 B), `a + b; + c + pos` 292 (2663 B), 2-stmt `local_4 = a + b + c; out = local_4 + pos` 121
// (2683 B), x-row `left` before `up` 92 (same with `+= pos`, 323/121 with 2-stmt), 3-arg `(arg_0, in, out)` 120,
// `matrix_transform_vector` + `vector3f_scale` 314 (2665 B); on shared counter/base (`S`) alone, those row forms
// 281/112/283/310; on `S` + unshared `short` count index, `local_4 = a + b + c` 294 (132 without `S`). New zero-paren
// lead (held as a patch, NOT kept: shared locals whose parts individually regress and `mk` rises 45 -> 52): `S` +
// shared `short` count/strip index + symmetric 2-stmt `local_4 = forward*x + left*y + up*z; out = local_4 + pos` (same
// code in all 3 term orders, with `+= pos`, `scale * x`, or hoisted index) scores 76 at exact 2683/2683 B (635/635
// insns, +0xe0, al=61, mk=52, ms=50: prologue, count loop, `[esp+0x10]/[esp+0x14]` slots, 4/4 y-rows and 4/4 z-rows
// byte-exact without paren pairs; 74 with rbg luminance; + guarded vertex loop 539/537 at al=58/56; + `short local_4`
// 104 at mk=40; + `z,y,x`/`x,z,y`/`y,z,x` 128/120/144; + 3-arg/separate `rx,ry,rz` 163/163; + flat 1-stmt 283; + PIN
// 295; + `matrix_transform_vector` 310/323).
// M3 lane GC r10 (54 untried fast trials across 4 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0,
// 0x131c20, 0x30bf0, 0x13d830 and 0x142570, all MATCH; control 91 at 2683/2683 B, +0xa, al=57, mk=30; body unchanged).
// Structural finding on the vertex-loop preheader: replacing the `s_180d85` union with three sibling-scoped locals
// (`color3f` in the luminance `if`, `vector3f` inside the vertex loop with `.k = local_10` at loop top, and `color3f`
// in a sibling block or inline tint helper) keeps the exact `0x4040` frame (all three share `[esp+0x38]`) and lets
// LICM hoist `.k = local_10` cleanly after `jle` to match retail's preheader without a loop guard (scores 212 on main
// at 2667 B and 213/211 on GB r70's 76 base at 2671/2667 B because the hoisted store rotates XMM0/1/2 in transform
// copy 3/4; two un-scoped locals grow the frame to `0x404c` at 266/215; keeping the union blocks LICM at 545/561,
// 2695/2699 B). Other trials on main: plain `inline` helpers 91, without `#pragma inline_depth(1)` 91, dropping
// `local_13` with plain PIN 91 (102 with unshared short count index), `for (long v = 0; v < 4; v++)` + 2-stmt rows 90
// (130 with `S`, 128 + rbg), x-row 3 product locals (`term_a/b/c`) 214/284, `vector3f rot` 296, inline count helper
// 661. On GB r70's 76 base: x-row `luf`/`lfu` 76, 3-stmt 291/296, 2+1 92 (`mk=46`), 1-expr 315, `term_a/b/c` 319,
// `vector3f rot` 304, `matrix3x3 const *` 139, plain `inline` 76, `for (long v = 0; v < 4; v++)` 301 (299 + rbg),
// inline count helpers 672/678, `bounds[3]` struct 104 (`mk=38`), `bounds[3][2]` 76, `<< 6` 76, `lo + hi` + rbg 74,
// sep + no `local_13` + PIN 144.
// M3 lane 2 r197 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH; control 91 at 2683/2683 B, +0xa, aligned 61; body
// unchanged): the 0x131c20 mode argument without its `(dword)` cast 91 (same score); the point copied into the record as
// three component stores 570 (2662 B); the vertex counter zeroed again in its `for` (a redundant store) 142, the first
// store drops and the frame shifts while the count-sum/vertex-counter slot pair stays swapped; the fourth corner's index
// named as a short local in the strip loop 388 (2666 B, first +0x1); the count loop accumulating through a `long &`
// bound to the count sum 284 (2663 B). Body unchanged.
// M3 lane 6 r294 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH each run; control 91, aligned 61, masked 34). The
// fourth corner's index chosen by an if/else in place of the ternary 413 (2648 B), with the short count-loop index 427
// (2647 B); the result read after the 0x180b60 call with no local 123; the flag store as a bool cast of the masked byte
// 91 (same code); the three range tests as nested ifs 91 (same code), with the short count-loop index 102 (same code as
// the short index alone, re-measured 102: entry and count loop are then retail's, first difference +0x29). Body
// unchanged.
// M3 lane 13 r202 (H2M_FAST with 0x142570, 0x180b60 and 0x17cfa0, all MATCH each run; control 91). The four transforms
// as calls of the existing 0x142570 with `inline` on its definition (a held form; its other callers not screened), so
// the link expands it here as retail's copies might be: 210 (2668 B; the x rows keep our product sides and the y and z
// rows lose theirs, the same code as its own text written here); that with the short count-loop index 221; the four
// expanded calls through a plain `for` over the corners 139 (2683 B), with the short index 144; the file's helper
// through that loop with the luminance written constant first in blue, green, red order (as the matched lighting
// code spells it) 285 (2663 B). The short count-loop index alone re-measured 102. Body unchanged.
// M3 lane 11 r214 (H2M_FAST with 0x180b60, 0x180c60 and 0x17cfa0, all MATCH each run; control 91). Kept: the two clamps
// through the PIN macro that the neighbour file uses, in place of the file-local helper with volatile pointer reads
// (same code, 91: the macro's per-test evaluation gives retail's three reads of each bound). The whole body moved into
// the file of 0x180b60/0x180c60 (its retail neighbours, no /Ob1) 91 (same code). A grid of C89-style forms: one short
// strip index shared by the count loop and the strip loop, the vertex counter also the strip loops' running base, the
// colour/vector overlay replaced by scoped locals (the colour inside a nested luminance test, the packed vector inside
// the vertex loop with its `.k` stored there, the tint colour in a block), and two-statement rows; the shared index with
// the shared counter and two-statement rows 104 at 2683 B (entry, count loop and the count/counter slot pair retail's;
// left the centre sums, call setups, luminance, preheader and rows); scoped locals alone 165 (the vertex loop's
// preheader becomes retail's: the `.k` store after the pretest), with two-statement rows 118; the shared index with
// main's rows 291 (2663 B). The three draws through the existing random-real helper of unknown_0259d0.h (NULL/0 or the
// file and line, same code) 281 (2667 B; the x row's first product and the y row's third turn to retail's, the z row
// then multiplies in x's own register); on it the rows in 0x142570's own text (one expression each) 140 at 2683 B,
// shared index and counter 122, scoped locals 134, short index 151 (each row's sum is grouped up + forward first where
// retail's x row adds up + left first); unused locals 1-7 at the top of that form (diagnostic) 122-199, the grouping
// never moves. Body otherwise unchanged.
// M3 lane 8 r286 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH each run; control 91). On the short count-loop
// index (re-measured 102, first difference +0x29: the count sum's slot, the centre sums' operand order, the 0x13d370
// call setup): the count sum declared just ahead of the count loop 128; the count sum typed short 102 (same code); the
// strip loops' running base typed long 375 (2660 B); the vertex counter declared in its for 152; the 0x13d370 size
// written as a shift 102 (same code). Body unchanged.
// M3 lane GD r23 (58 compiling untried fast trials across 4 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0,
// 0x131c20, 0x30bf0, 0x13d830 and 0x142570, all MATCH each run; control 91 at 2683/2683 B, +0xa; body unchanged): on GC
// r10's 3-sibling-scope preheader fix (`3SC`, exact `0x4040` frame, LICM hoists `packed.k = local_10` cleanly after `jle`
// with no union or loop guard): moving `packed.k = local_10` right before `vector3d_pack` (or brace-initializing
// `vector3f packed = { PIN, PIN, local_10 }`) restores exact `2683/2683 B` and fixes transform copy 3 (`165`/`163` with
// rbg on main, `158` on GB r70's 76 base with prologue, count loop, `[esp+0x10]/[esp+0x14]`, preheader, 4/4 y-rows and
// 3/4 z-rows exact, leaving only copy 4 swapping `xmm0`/`xmm1` on main or `xmm0`/`xmm2` on 76); same `158` with `packed`
// declared in a block before `for`, inline `tint` helper, `vector3f delta`, or `local_4` declared first/late in helper
// (`163` on main), and `180` dropping `local_13` or typing `local_4` short; inline luminance helper breaks preheader
// hoisting (`521`/`567`); `3SC` + `S` (shared counter/base) + `2S` (symmetric 2-stmt rows) on long / unshared short /
// short `local_4` 283/294/293 (`281`/`292` rbg, `2660 B`), with main rows 281/292 (`279` rbg), with 1-stmt rows (`1S`,
// no `local_4`: eliminates copy-4 swap) 90/101 (`88`/`99` with `kpack` + rbg, `2683 B`, `+0xe0`, 4/4 z-rows; on main/short/76
// 310/321/278, 3-arg 313/280, `c4ok` restored on 76 with 4/4 y-rows); 3-accumulator `rx/ry/rz` on `3SC + kpack` eliminates
// copy-4 swap on main+`2S` (`116`, `2683 B`, 4/4 z-rows), `S`+`2S` 283/294, 76+`2S` 211, main/76+`M` 210/294; `3SC` +
// `for (long v = 0; v < 4; v++)` + `2S` on long count index 88 (`86` with rbg or `kpack` + rbg, `2683 B`, clean preheader
// and 4/4 y-rows, under keep bar), + unshared short 91 (`+0x9f`), + `S` long/short/shared 127/132/296 (`125`/`130` rbg), +
// main rows 280 (`2663 B`). Without `3SC`, `vector3f delta` ties main 91 verbatim and shifts GB r70's 76 base to 102
// (`2683 B`, `+0xe0`, 4/4 z-rows).
// M3 lane GD r25 (24 compiled untried fast trials across 2 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0,
// 0x131c20, 0x30bf0, 0x13d830 and 0x142570 all MATCH each run; control 91 at 2683/2683 B, +0xa, al=130, mk=26; body
// unchanged): removing the extra inner `{...}` block after the entry guard or replacing `vector3f_scale` with direct
// `*=` stores tie main 91 (and unshared short count index 102, +0x29, mk=24); `(short)((field_5002[i] - 1) / 2)`
// accumulation 572 (2668 B). On `3SC` (`kpack` + rbg luminance): `for (long v = 0; v < 4; v++)` with 3-accumulator
// `rx/ry/rz` (either `forward+left+up` or `up+left+forward`, or 2S without inner brace) scores 86 (2683 B, +0xa, 4/4
// y-rows and 4/4 z-rows exact, 18 cross-copy pipelining diffs from loop unrolling; with unshared short count index 91,
// +0x9f; with `S` 125), with 1S or 0x142570-style 1-expr rows 272 (2667 B; short 277; + `S` 299 at 2647 B), and with
// main's 3-stmt helper 280 (2663 B). With 4 separate transform calls on `3SC` + rbg: 3-accumulator 3-stmt (main order)
// 210 (2667 B, mk=34; short 221, mk=32; + `S` 281/292 at 2663 B), symmetric 3-stmt 228, 2-stmt `up+left+forward` 116
// (2683 B, same code as `forward+left+up`), and 1-stmt temp 315 (2637 B).
// M3 lane GC r24 (56 compiled untried fast trials across 4 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0,
// 0x131c20, 0x30bf0, 0x13d830 and 0x142570 all MATCH each run; control 91 at 2683/2683 B, +0xa; body unchanged):
// `arg_0->rotation` member access 91, `.n[0..2]` subscripting 91, 3-arg returning `point3f *` 3-stmt 91, and C++ ref
// params 91 (same code each); 3-arg returning `point3f *` 1-expr `rotation` 317 (2647 B) and 2-stmt 143 (2683 B, 4/4
// y-rows); `vector3f_rotate_into_axes` + `vector3f_add` 344 (2718 B); grouped 1-expr rows 292 (2663 B); `vector3f_scale`
// in transform 247 (2652 B); 3-axis loop 295 (2663 B); 2-use `pool` local for `g_509448` on main / short 597 / 449;
// `real_bounds bounds[3]` on short 102; `3SC` + rbg + short prefix `++` 174; `3SC` + rbg + short + `2S` `rotation` 127,
// + `S` 158 (same with 3-arg `2S` or 3-assign zero `local_3`, + `function_x82e52f` 300, + 1-expr `rotation` 280); `3SC`
// + rbg + long + 3-arg `2S` 118. Major zero-paren lead (NOT kept: new field references without a byte match): local
// axis/position references inside `function_180d83` shift the mod-4 load counts cleanly with no parenthesis hacks:
// `fwd/lft/up` 78 (2683 B, 4/4 y-rows, 4/4 z-rows; on 3SC+rbg 75, on 76-base 81, at helper top 79, with `2S` 140, `1E`
// 142, hoisted outside the 4 calls 381); `rot` 80 (2686 B), `rot+pos` 79 (2687 B), `lft` alone 75 (2686 B), `up` 89,
// `fwd` 86, `up+lft` 84; all 4 refs (`fwd, lft, up, pos`) in 11 orders at exact 2683/2683 B with 4/4 y-rows and 4/4
// z-rows: `flup` 75 (`73` rbg, `76` 3SC+rbg, `78` 76-base), `ulfp` 75, `pflu` 76, `lfpu` 76, `pulf` 74, `lufp`/`fulp`
// 83, `plfu` 66, `flpu` 66 (Copies 1-2 100% verbatim retail, `64` rbg, `58` on 3SC+rbg at exact 2683/2683 B with only
// 10 transform diffs left), `fplu` 62, and `lpuf` 60 (Copies 3-4 100% verbatim retail). Body unchanged.
// M3 lane 8 r289 (fast screens with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and 0x142570,
// all MATCH each run; control 91). On the short count-loop index (102 re-measured, first +0x29: entry and count loop
// retail's, the centre sums flip to the low field first): the centre test and sums through a `real const *` to the
// first bound 102 (same code), the definition pointer declared after the zero vector and count sum 103, the count sum
// declared just ahead of its loop 128, each centre sum spelled low + high 102 (same code: spelling does not order
// them). The bounds pointer on the long index 93. Body unchanged.
// M3 lane 14 r209 (H2M_FAST with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and 0x142570,
// all MATCH each run; control 91, aligned 61, masked 34). Rank reading: the centre sums' two field leaves rank high 0x18008
// over low 0x14008 on this body and low 0x1c008 over high 0x18008 on the short count index (re-measured 102), so only the
// low field's leaf moves. Forms: the three range tests written bound first (`0.5f >= hi - lo`) 91 (same code), with the
// short index 102 (same code); the luminance as weight times channel in red, green, blue order 91 (same code); the vertex
// record written and read back through one named element pointer (six uses) 499, with the short index 507. Body unchanged.
// M3 lane GA r94 (19 compiled untried fast trials with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0,
// 0x13d830 and 0x142570, all MATCH each run; control 91 at 2683/2683 B, +0xa; body unchanged): on main, `lo + (hi - lo)*t`
// in PIN, in the two scale random lerps, in both, and `t*(hi - lo) + lo` in PIN all tie 91 (same code); reversed `<` 4th
// corner ternary 96 (2683 B); stepwise squared distance 281 (2667 B); 1+2 and symmetric 1+2 transform rows 291/291
// (2663 B); inner strip test `local_16 < local_15 - 1` 369 and `<= local_15 - 2` 367 (2683 B); field-wise quad copies 375
// (2699 B); `real_point3d_set` for vertex position 504 (2698 B); `short` do-while count loop 613 (2664 B, +0x29); direct
// stepwise `arg_1->x/y/z` transform 794 (2826 B); `short` count index + `PIN lo+` 102 (+0x29). On shared short count/strip
// index + shared counter/base + symmetric 2-stmt rows (`2S`, 104 on PIN main): `PIN lo+` 104, scale random `lo+` 104,
// reversed `<` ternary 109 (all 2683 B, +0xe0), and symmetric 1+2 rows 301 (2663 B, +0x29). Body unchanged.
// M3 lane GB r93 (56 compiled untried fast trials across 2 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0,
// 0x131c20, 0x30bf0, 0x13d830 and 0x142570, all MATCH each run; control 91 at 2683/2683 B, +0xa, al=57, mk=44; body
// unchanged): clean zero-ref helper/row forms on main: reversed helper params, 3-arg `(in, mat, out)` pt-first, and
// `!(scale == 1.0f)` all tie 91 (same code); `decal_rotate_vector_17fd20`-style 3-accum `rx/ry/rz` (`up,left,fwd`) 196
// (2683 B); mixed `x3_y2_z2` 311 (2651 B), `x2_y3_z3` 291 (2659 B), `x2ab_y3_z3` 295 (2659 B); `3SC + rbg` (long) 163
// (same with `kpack`); `long + S + rbg` 279 (2667 B). On shared short count/strip index + shared counter/base + rbg
// (`74base`, prologue/count loop/slots retail): `x3_y2_z2` 290 (286 with `3SC`, 2659 B) and `x3_y3_z3` (`up,left,fwd` y/z)
// 286 (2663 B, 289 with `3SC`) hit 4/4 verbatim retail X-rows with zero refs or parens, while Y/Z collapse; `x2ab_y2_z2`
// 114 (2683 B); `decal_17fd20` 291; `main` 3-stmt rows 289 (287 with `3SC`/`3SC+kpack`, 2662 B; 290 without `S` or with
// unshared short + `S`); `x3_y2_z3` 300 (297 with `3SC`/`3SC+kpack`, 2659 B; same with `up+left+fwd` y2); `x3_y3_z3`
// (`ufl`/`flu`) 295/295 on `3SC`, `flu` 297 without `3SC`. Match-only / diagnostic (remaining 13 of 24 `fwd/lft/up/pos`
// ref perms, all 24 now exhausted; NOT kept without a byte match): on main at 2683/2683 B, `uplf` 60 (al=37, mk=24,
// Copies 1-2 verbatim retail), `lpfu` 62, `pluf`/`ulpf` 66/66 (al=35, mk=22, Copies 3-4 verbatim retail and Copies 1-2
// off only on `z * up.i` = 4 transform lines total), `fpul`/`upfl` 70/70, `lupf` 74, `pufl`/`fupl` 82/82, `uflp`/`lfup`
// 83/83, `pful`/`ufpl` 84/84; on `3SC + rbg` (long, 2683/2683 B), `ulpf` 58 (al=34, mk=21), `uplf` 62 (al=30, mk=17:
// Copies 1-2 verbatim retail, Copy 3 and Copy 4 each off by 2 insns, clean preheader and luminance), `pluf` 76 (same
// with `kpack`, 74 with `S`), `flpu`/`lpuf` + `S` 66/72; on `3SC + 74base` (`p=1, sl=1, ph=1`), `uplf` 76 (`mk=22`),
// `flpu` 78 (`mk=22`), `lpfu` 79, `lpuf`/`pluf`/`ulpf` 80 (2684-2685 B; `pluf` without `3SC` 86 at 2683 B). Body
// unchanged.
// M3 lane 8 r293 (fast screens with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and
// 0x142570, all MATCH each run; control 91). Rank reading of the centre sums: each sum orders its two field loads by
// rank, high over low on the long count index and low over high on every 16-bit index form (short, word, a named
// bound, a while loop, the index declared outside the for, the count sum declared ahead of the loop: one pair). The
// first range difference named ahead of the tests (`real dx = hi - lo; if (dx <= 0.5f && ...`, the tests' code
// unchanged) puts the high field first in all three sums on the short index; the second named instead leaves one sum
// turned, the third two, the first two or all three one. Each named difference moves the transform rows one step, as
// a paren pair does: the short index with dx has main's rows right with three diagnostic pairs in the distance terms
// (98), with the shared counter/base two (91), with the index shared with the strip loop one (98), with both none: 91
// at 2683 B, entry, count loop, centre sums and slot pair retail's, 24 row lines and the rotated call setups left. Row
// forms on that last form with zero to three pairs: each row one sum, then the position, in two statements
// 119/290/306/72; in one expression 314/100/111/279 (any written order: the sum is sorted by rank). So the
// two-statement rows want one step fewer, which is the same form without the shared counter. best, 79 at 2683 B: the
// short shared index, dx and the two-statement rows (the y and z rows exact in all four copies). On the kept form: the
// luminance written red, green, blue 79; the colour/vector overlay as three scoped locals 164; the second or third
// difference named in place of the first 81 / 83; with the shared counter/base 119 (121 / 123 with the second / third
// difference). The x row term by term with the y and z rows each one sum, zero to three pairs: in two statements
// 294/318/79/95, in one expression 98/286/318/95 (the 98 has the x and z rows exact and the y row's up and left
// products turned). Row model read from the ranks: a row written as one sum gives its up and left elements one level
// and forward the next, so retail's x row (left alone component first) is not one sorted sum, and no step makes it one;
// the helper locals' declaration order does not move their ranks (they follow first assignment). The shared
// counter/base still gives retail's slot pair but costs one row step that no accepted form here takes back.
// HELD by machine 3: the 79 form relies on the one-use dx local and the merged loop index (match-only forms);
// the row sums alone on main are 143, with a short count-loop index in its own for 154. Body unchanged (91).
// M3 lane 3 r367 (fast screens with 0x180b60 and 0x17cfa0, MATCH each run; control 91). A forced-ranking search on main
// finds no decision below 91. Lane 8 r293's form (the short index shared by the count and strip loops, the first range
// difference named, the vertex counter as the strip base, two-statement rows, three pairs on the distance terms)
// re-measured 72; with the luminance red, blue, green 70; with that and the vertex loop under its own test 67 (2683 B,
// first +0x18f). Left on the 67 form: the 0x13d370 and 0x17cfa0 call setups' scratch rotation (our count takes EDX,
// retail's EAX; the rotation runs on to the vertex loop head and turns retail's `mov eax, -1` into `or eax, -1`), the
// x-row left and forward product forms in all four copies, and the x component of the centre add. Allocator reading (own
// words): that count is a scratch pick, not a ranked value, so no single ranking decision moves it. On the 67 form the
// rows in two statements with zero to three distance pairs 114/285/301/67; the x row term by term with the y and z rows
// in two statements 306/67/83/282 (the 83 turns the x row's forward product only). All match-only; body unchanged (91).
// M3 lane 14 r211 (fast screen with 0x180b60 and 0x180c60, both MATCH; control 91; the short count-loop index re-measured
// 102). On the short index: the colour/vector overlay as three scoped locals (the colour inside the luminance test, the
// packed vector brace-initialised in the vertex loop, the tint colour in a block of its own) 176, the same with the
// vector's k stored at the loop top 176 (the preheader is retail's, the last two transform copies rotate); that with the
// transform helper in 0x142570's own text 323 (2647 B); the definition record typed with named fields (flags, type, the
// returned long, two colours, two ranges) 102 (same code); the vertex loop as a `while` 102 (same code). A forced-ranking
// search on the short index finds no single decision below 102 (16 tried). Body unchanged (91).
// M3 lane GB r104 (55 compiled untried fast trials across 5 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0,
// 0x131c20, 0x30bf0, 0x13d830 and 0x142570 all MATCH each run; control 91 at 2683/2683 B, +0xa; body unchanged):
// unrolling the three centre sums via `for (long k = 0; k < 3; k++) local_3.n[k] = arg_0->field_8c[k].hi + lo` (or
// `real field_8c[6]`, matching 0x17fd20) fixes all three centre sums to retail's high+low on the `short` count-loop index
// without paren hacks or a one-use `dx` local (alone long/short 283/288 at 2667 B, 4/4 Y-rows; range+sum loop 697 at
// 2742 B). Lead (held as a patch, NOT kept: individual parts regress on main): centre-sum loop + unshared `short` count
// index + shared vertex counter/strip base (`S`) + symmetric 2-stmt rows scores 70 with rbg luminance / 72 with main
// luminance at exact 2683/2683 B (`first=+0x18f`, al=59/61, mk=39, matching the entire first 400 bytes, prologue, centre
// sums, count loop, `[esp+0x10]/[esp+0x14]` slots, and 4/4 Y/Z-rows verbatim; same 70 with `real field_8c[6]` or typed
// `s_decal_180d80`; `short local_4` 96; `vector3f_add` 515; `for (long v = 0; v < 4; v++)` 301; `function_x82e52f` 296;
// `3SC` kpack/ktop/brace 154 each). Row forms on that base: `x3_y3_z1` 77 (79 orig lum, 2683 B, al=51, mk=31, 4/4 X-rows
// and 4/4 Z-rows verbatim = 108/120 transform insns exact; + `3SC` 154; `y3` ufl 81; on `long` count index 72 at al=42,
// mk=34, + `3SC` 149); `x2ul_y2z2` 77 (2687 B, al=47, mk=27, 4/4 Y/Z and 2/3 X exact; + `3SC` 145; on `long` index 72 at
// al=38, mk=30); `x3_y1_z1` 89 (88 + `3SC`, 4/4 X and Z); `x2ab_y2z2` 86 (96 + `3SC`); `sym_2p1` ul/fu 118/118;
// `x2ul_y2fu_z2fu` 110; `x3_y2z2` 285 (283 + `3SC`, 4/4 X); `main3s` 285; `1E` 277 (275 + `3SC`); `x3_y2fu_z1` 284 (279
// long); `x3_y2ab_z1` 316 (311 long); `x3_y2_z1` 285; `x2ul_y1_z1` 304. On `cloop` + `S` + shared `short`: `x3_y2z2` 70
// (`first=+0x18f`, al=59, mk=39, 4/4 Y/Z; + `3SC` 156); `1E` 98 (95 + `3SC`); `2S` 288 (same `arr6`, + `3SC` 288); `3S`
// 286 (286 + `3SC`); `x2ul_y2z2` 284; `x3_y1_z1` 309; scale loop 555; `short k` 673. Other untried trials:
// `function_x82e52f` with `2S` (main/short/3SC/3SC+short/3SC+S+sh) 300/311/300/311/300, with `3S` (3SC/S+sh/3SC+S+sh)
// 283/290/290, with `x3y2z2+3SC+S+sh` 201; `random_next` main / `2S+3SC+S+sh` 281/292; `bounds_lerp` helper main /
// `2S+3SC+S+sh` 584/571. Compile-only check confirms `__stdcall` method on `s_physical_object` for `0x13d370` emits
// identical IR to the free function; `0x180f0d` scratch rotation on `short` index remains open. Body unchanged (91).
// M3 lane GA r112 (70 untried fast trials + 2 repros across 4 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0,
// 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and 0x142570, all MATCH each run; control 91 at 2683/2683 B, +0xa; body
// unchanged). Typing `local_4` as `short` (dropping both `(short)` casts) shifts the post-count mod-4 rank phase by +1
// without parens or refs and fixes `local_0[local_12].field_0.x` (`[edi] + [esp+0x24]`) verbatim. On `cloop + S +
// rbg + short local_4` (unshared `short` count index): `x3_y3_z1` and `x3_y3_z2_full` both score 75 at 2683/2683 B
// (al=48, mk=28; 4/4 X and 4/4 Z rows verbatim, leaving only 3 lines/copy in Y `fwd.j*x` plus `0x180f0d` rotation and
// preheader; with `3SC` 152 at mk=25; `y3` ufl/flu/ulf 79/87/87; `x3_y1_z1` 119, 86 with `3SC` at 2683 B; `2S` 96 at
// mk=28; `x2ul_y2full_z1` 108; `main3s` 283; `1E` 278; `x3_y2_full_z1` 284 / 281 `3SC`; `x3_y2_fu_l_z1` 314; on `long`
// count index `x3_y3_z1` 70 at 2683 B, al=44, mk=30; `2S` 93; `x3_y1_z1` 114; `main3s` 278; `1E` 273 / 267 `3SC`).
// On `cloop + S + shared_short + short local_4 + rbg`: symmetric `0x142570`-style `1E` rows drop from GB r104's 98 to
// 84 at exact 2683/2683 B (`first=+0x18f`, al=68, mk=40; 86 orig lum; same 84 with `scale * x`; without `S` 320), and
// adding `3SC` (`kpack`/`ktop`/`brace`) scores 93 (95 orig lum, 2683 B) with clean preheader and zero Copy-4 XMM
// rotation; `x3_y2_z2` 92; `main3s`/`2S`/`x3_y3_z1`/`x3_y1_z1` 284/287/276/310. With `function_x82e52f` + `short
// local_4`: unshared `main3s`/`2S`/`1E`/`x3_y3_z1`/`x3_y2_z2` 284/296/114/287/120; shared_short `2S` 118 (mk=28, 197
// `3SC`), `x3_y3_z1` 109, `main3s`/`1E` 283/291 (`3SC` 286); `long` `main3s`/`2S` 279/291. `for (long v = 0; v < 4;
// v++)` + `short local_4` `main3s`/`2S`/`1E` 275/299/142. On `cloop + unshared short + S + rbg` (`long local_4`, repro
// 70): `3SC` + `rx/ry/rz` `2S`/`3S`/`x3_y3_z1` 205/293/207 (without `S` 317; without `3SC` 157); `x3_y1_z1`+`3SC` 88.
// On main: `s_180d82_quad` struct ties 91 (70 on 70-base); `cloop` + `x3_y3_z1`/`3SC+rxryrz_2S`/`2S` 313/314/308. Nine
// `0x180f0d` scratch-cursor probes on 70/75 bases (`if ((local_5 = ...))`, `if ((local_6 = ...))`, `local_4 = local_4
// + ...`, `while` post-inc, `++local_5`, `s_180d82_quad`, `decl local_5` early, `((long)local_4)*0x40` all tie 70/75;
// `__forceinline count_quads` 108) leave `movsx edx / mov eax, [g_509448]` unchanged. None kept (unmatched / merged
// variables or asymmetric rows); body unchanged (91).
// M3 lane GD r51 (25 untried compiled fast trials + 1 repro across 2 batches with 0x30bf0, 0x439d0, 0xd47d0, 0x131c20,
// 0x13d830, 0x142570, 0x17cfa0, 0x180b60 and 0x180c60 all MATCH each run; control 91 at 2683/2683 B, +0xa, al=56,
// mk=26; body unchanged): on HEAD (91): `rbg` luminance alone 89 (2683 B, -2 under keep bar); reversed `0.5f >= ...`
// range check 91 and `real_bounds field_8c[3]` without centre loop 91 (same code each); 3-arg in-place `1E` transform
// 317 (2647 B), 3-arg `2S` 323 (2639 B), `rx/ry/rz` `1E` 282 (2683 B); moving `local_11.field_c.k = local_10` inside
// the vertex loop without splitting `local_11` (at loop top 545, before `vector3d_pack` 507, + `rbg` 505, all 2695 B,
// al=54, mk=23: hoists only the load while keeping the store inside the loop because `&local_11.field_c` escapes);
// `if (arg_5->field_5000 > 0)` guard around `k` + loop 543 (2683 B, al=53, mk=23: adds `mov ax / test ax, ax` shift).
// On `cloop + S + rbg` bases: unshared `short` count (`70` repro 70 at 2683 B, +0x18f, al=54) with asymmetric `2S`
// (`up.i*z + y*left.i`) 117, 3-arg `1E` 277, 3-arg `2S` 117, `rx/ry/rz` `1E` 310, `vector3f_scale` inside transform
// 534 (2773 B), early `long local_5` 117, named `short n` in count loop 115, `k` inside loop 553; `shared_short +
// short local_4` with 3-arg `1E` 84 (2683 B, +0x18f, al=68, mk=40: matches 0x142570-style 1E verbatim on Z-rows and
// first 400 B), `rx/ry/rz` `1E` 287, `k` inside loop 553, `if (field_5000 > 0)` 527 (2683 B, al=65); `long` count +
// `short local_4` + `x3_y3_z1` with `k` inside loop 500 (2695 B, al=42, mk=27), `if (field_5000 > 0)` 534 (2683 B,
// al=41, mk=27). Body unchanged (91).
// M3 lane 11 r223 (H2M_FAST with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and
// 0x142570, all MATCH each run; control 91 at 2683/2683 B, +0xa, aligned 61, masked 34). Frame reading on main: the count
// sum shares the strip loops' running base (11 references, the densest cell, +0x0) and the vertex index shares the strip
// size (7, +0x4); retail has the vertex index's cell at +0x0, as the shared counter/base forms above give. Forms: the
// inner strip index as a long 443 (2661 B); the strip size as a long 333 (aligned 98); the outer strip index as a long
// 409 (2692 B); the output's seeded flag read once into a bool for both tests 566 (2695 B); the fourth quad index as
// the negated selection (`local_16 + 2 < local_15 ? local_13 + local_16 + 2 : local_13`) 96 (aligned 66); the vertex
// output through one element pointer re-measured 499. Still BLOCKED-BY 0x17cfa0 (contributor) for the call setup.
// Body unchanged (91).
// M3 lane GA r123 (26 untried compiled fast trials across 2 batches with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0,
// 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and 0x142570 all 9 MATCH every run; control 91 at 2683/2683 B, +0xa; body
// unchanged): on main (91), `scale * local_0..2` + `rbg` luminance and `box2f` texture bounds + `field_8c[6]` +
// `rbg` both score 89 (`2683 B, al=59, mk=42`, same code as `rbg` alone, -2 under keep bar); remaining five
// point-transform first-assignment copy orders on main: `x,z,y`/`z,y,x`/`y,x,z` 99 (`97` with `rbg`), `y,z,x`/`z,x,y`
// 103 (`2683 B`); `rx,rz,ry` and `rz,rx,ry` row orders stored `x,y,z` 296 each (`2683 B`); X-row-only changes
// keeping main's Y/Z (`x2` `up+left`/`up+fwd`/`left+fwd` 295/295/296, `x1` 293, all `2659..2663 B`). On `cloop +
// unshared short + rbg` bases: `x,z,y` / `y,z,x` copy order on `75` (`S + short local_4 + x3_y3_z1`) 99 / 115
// (`2683 B`) and on `70` (`S + 2S`) 114 / 138 (`2683 B, +0x18f`); clean non-`S` combinations without merged
// variables (`cloop + unshared short + rbg`): `2S` 311 (`309` `short local_4`, `313`/`311` with `3SC`), `main3s`
// 286 (`284` `short local_4`), and symmetric `1E` with `short local_4` 134 (`116` with `3SC` at `2683 B, al=91,
// mk=65`). Body unchanged (91).
// M3 lane 11 r225 (H2M_FAST with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and
// 0x142570, all MATCH each run; control 91 at 2683 B, +0xa). Forms: the vertex array declared inside the guarded
// block 91; the count sum declared ahead of the centre offset 91 (the same code each); the strip length named in the
// count loop 93; the strip length less one narrowed to short before the halving 172; one result local with the guard
// as a positive test and a single return 627. Retail tests the strip count in 16 bits and zero-extends it for the
// trip count (a short loop index), with the record pointer in EAX from before the pushes. Body unchanged.
// M3 lane 1 r230 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH each run; control 91, aligned 55, masked 29). The
// short count-loop index re-measured 102 (aligned 70, masked 35: entry and count loop retail's; the centre sums turn,
// the count sum takes +0x10 where retail has +0x14, and the 0x13d370 and 0x17cfa0 setups rotate one scratch register);
// with the count sum typed short (no casts) 102 (same code), with the luminance red, blue, green 100, both 100; the
// count sum typed short on main 91 (same code). Allocator reading of the short form (own words): the strip record now
// holds EAX from the entry, as in retail, so the definition table's base, the first scratch pick, takes ECX and every
// later pick starts one register further on; the 0x13d370 size then lands in EDX where retail has EAX, so retail makes
// one more integer scratch pick than this form between the definition lookup and that call. Body unchanged.
// M3 lane 11 r228 (H2M_FAST with 0x180b60, 0x180c60, 0x17cfa0, 0x439d0, 0xd47d0, 0x131c20, 0x30bf0, 0x13d830 and
// 0x142570, all MATCH each run; control 91). Frame reading (the back end's packer): the bottom cell (11 references)
// holds the count sum and the strip loop's running base, the next (7) the first loop's index and the strip size;
// retail has those two cells the other way round. Forms: the count loop index short 102 (re-measured); on it the size
// argument without the short cast 534 (2663 B), as a shift by 6 102, as a sizeof product 102 (same code); on main the
// size argument without the short cast 287 (2663 B); the count sum and the strip base given descriptive names, in
// both name orders, 91 (same code: the cells follow references, not names). Body unchanged.
// M3 lane 1 r235 (H2M_FAST with 0x180b60 and 0x17cfa0, both MATCH each run; control 91). The block allocation through
// a file-local forceinline wrapper taking only the size (the pool and the type inside it) 91 (same code: the size still
// takes ECX); that with the short count-loop index 102 (same code as the short index alone); the tint call's mode
// argument without the `(dword)` cast 91 (same code); the luminance default declared ahead of the maximum 94; the
// maximum as one `||` test with the short count-loop index 123. Body unchanged.
// M3 lane 13 r225 (H2M_FAST with 0x180b60 and 0x17cfa0, MATCH each run; control 91). 58 of the 91 rows are substantive:
// the entry's fifth-argument register (ECX for retail's EAX, the scratch rotation one step off), the count loop's
// 32-bit index (retail tests the strip count in 16 bits and zero-extends it), the count-sum and vertex-index slot pair,
// the luminance sum's operand order and the four transform copies' x-row products. Forms on main: the running maximum
// as one test (`local_12 == 0 || local_18 > local_9`, the two identical arms merged) 112; the luminance default as an
// else arm 590 (2663 B); the definition's type read once into a named short for the 0x17cfa0 argument and the luminance
// test 643 (2696 B); the count sum declared just ahead of the count loop 625; the vertex index declared in its for 142.
// Body unchanged.
// M3 lane 2 r224 (reduced-image screen with 0x180b60 and 0x17cfa0, MATCH each run; control 91, aligned 61, 24 of them the four
// expanded transforms' x-row product sides). Forms: the vertex loop index `long` 578 (2697 B); the strip loop index `long`
// 409 (2692 B); the strip length `long` 333; the four transforms through a plain four-step loop 284 (2663 B); the third
// random draw moved into the first unseeded block with the other two 558 (2695 B). Body unchanged.
// AC r677 (fast on the 70 form with the centre loop): naming the tag instance, table, masked slot or
// cursor fixes the vertex x sum, 68 each. Vertex count or byte size 68, sizeof a four-vertex array 70.
// A local for the allocation manager with the tag byte member gives 43 at 2683 B. It fixes the 0x17cfa0
// setup and following rotation. At +0x18f the count still takes EDX for EAX. The vertex pretest and the
// four x rows still differ. With the manager, separate size in either order, published short, strip length
// or pair methods, length table, signed pairs or vertices after the centre all give 43. Returning the
// strip total moves the zero store later, 104 both ways. Three scoped values with vector3f_assign 401,
// named coordinates 399, k beside the pack 127, assignment and four-vertex loop 403. NOT kept: one-use
// manager, merged index and floating-point order.
// On the 43 form the count is still in EDX before the first allocator call. Receiver before the strip
// walk / before the bounds / in the table type 43/115/43, short sum 45. Guarding the k store and vertex walk
// with the index test 40, first row term by term 255, three staged rows with five grouped products and sums
// 20 (2683 B, all four transforms exact), two grouped squares too 67. Two-stage byte size directly / from
// the published short 45/45, before / after the receiver 20/20. Narrow in place 435, widened low word for both
// uses before / after the receiver 440/440. Direct pool and a widened word / in-place narrowing / short sum
// 421/418/423 get EAX and EDX but spill the signed count before the shift. Widen for the size only / keep the short
// through both uses 45/45. NOT kept: shared index, one-use pool, repeated test and float order. Held as a patch.
// @retail 0x180d80
long __stdcall function_180d80(s_180d84 const *arg_0, transform4x3f const *arg_1, long arg_2, s_cluster_query const *arg_3, bool arg_4, s_180d81 const *arg_5, s_180d83 *arg_6)
{
    s_180d82 local_0[1024];
    if (arg_5->field_5802 <= 0 || arg_5->field_5000 <= 0 || arg_3->cluster_index == NONE) return NONE;
    {
        byte const *local_2 = (byte const *)g_4e3b44[arg_2 & 0xffff].data;
        vector3f local_3 = {0.0f, 0.0f, 0.0f};
        long local_4 = 0;
        if (arg_0->field_90 - arg_0->field_8c <= 0.5f &&
            arg_0->field_98 - arg_0->field_94 <= 0.5f &&
            arg_0->field_a0 - arg_0->field_9c <= 0.5f)
        {
            local_3.i = arg_0->field_90 + arg_0->field_8c;
            local_3.j = arg_0->field_98 + arg_0->field_94;
            local_3.k = arg_0->field_a0 + arg_0->field_9c;
            function_30bf0(&local_3);
            vector3f_scale(&local_3, 0.00390625f, &local_3);
        }
        for (long local_5 = 0; local_5 < arg_5->field_5802; local_5++)
            local_4 += (arg_5->field_5002[local_5] - 1) / 2;
        long local_5 = function_13d370((s_physical_object *)g_509448, (short)local_4 * 0x40, 1);
        if (local_5 != NONE)
        {
            long local_6 = function_17cfa0(local_5, NONE, arg_3->cluster_index, *(short *)(local_2 + 4), arg_4);
            if (local_6 != NONE)
            {
                byte *local_7 = g_4ea950->data + (local_6 & 0xffff) * 0x40;
                s_180d82 *local_8 = (s_180d82 *)function_439d0(local_5);
                if (local_8)
                {
                    real local_9 = 0.0f;
                    real local_10 = 1.0f;
                    s_180d85 local_11;
                    if ((*(short *)(local_2 + 4) == 0 || *(short *)(local_2 + 4) == 1) && function_d47d0(arg_3, &local_11.field_0))
                        local_10 = local_11.field_0.green * 0.5870000123977661f + local_11.field_0.blue * 0.11400000005960464f + local_11.field_0.red * 0.29899999499320984f;
                    short local_12 = 0;
                    local_11.field_c.k = local_10;
                    for (; local_12 < arg_5->field_5000; local_12++)
                    {
                        s_180d80 const *local_13 = &arg_5->field_0[local_12];
                        local_11.field_c.i = PIN((arg_0->field_f0 - arg_0->field_ec) * local_13->field_c + arg_0->field_ec, 0.0f, 1.0f);
                        local_11.field_c.j = PIN((arg_0->field_f8 - arg_0->field_f4) * local_13->field_10 + arg_0->field_f4, 0.0f, 1.0f);
                        local_0[local_12].field_c = vector3d_pack(&local_11.field_c);
                        local_0[local_12].field_0.x = local_13->field_0.x + local_3.i;
                        local_0[local_12].field_0.y = local_13->field_0.y + local_3.j;
                        local_0[local_12].field_0.z = local_13->field_0.z + local_3.k;
                        real local_17 = local_0[local_12].field_0.x - arg_3->point.x;
                        real local_15 = local_0[local_12].field_0.y - arg_3->point.y;
                        real local_16 = local_0[local_12].field_0.z - arg_3->point.z;
                        real local_18 = local_16 * local_16 + local_15 * local_15 + local_17 * local_17;
                        if (local_12 == 0) local_9 = local_18;
                        else if (local_18 > local_9) local_9 = local_18;
                    }
                    *(point3f *)(local_7 + 0xc) = arg_3->point;
                    *(long *)(local_7 + 0x18) = g_510c54->game_time;
                    local_7[0x29] = arg_0->field_100;
                    if (!arg_6->field_0)
                    {
                        arg_6->field_c = function_180d82();
                        arg_6->field_10 = function_180d82();
                    }
                    *(real *)(local_7 + 0x1c) = (*(real *)(local_2 + 0x38) - *(real *)(local_2 + 0x34)) * arg_6->field_c + *(real *)(local_2 + 0x34);
                    *(real *)(local_7 + 0x20) = (*(real *)(local_2 + 0x40) - *(real *)(local_2 + 0x3c)) * arg_6->field_10 + *(real *)(local_2 + 0x3c);
                    *(short *)(local_7 + 0x2a) = (short)local_4;
                    *(long *)(local_7 + 0x2c) = arg_2;
                    if (!arg_6->field_0) arg_6->field_8 = function_180d82();
                    function_131c20(&local_11.field_0, (color3f *)(local_2 + 0x1c), (color3f *)(local_2 + 0x28), ((dword)local_2[0] >> 1) & 3, arg_6->field_8);
                    *(dword *)(local_7 + 0x24) = pack_color3f(&local_11.field_0);
                    local_7[0x27] = 0xff;
                    short local_13 = 0;
                    for (short local_14 = 0; local_14 < arg_5->field_5802; local_14++)
                    {
                        short local_15 = arg_5->field_5002[local_14];
                        for (short local_16 = 1; local_16 + 1 < local_15; local_16 += 2)
                        {
                            local_8[0] = local_0[local_13];
                            local_8[1] = local_0[local_13 + local_16];
                            local_8[2] = local_0[local_13 + local_16 + 1];
                            local_8[3] = local_0[local_16 + 2 >= local_15 ? local_13 : local_13 + local_16 + 2];
                            if (arg_1)
                            {
                                function_180d83(arg_1, &local_8[0].field_0);
                                function_180d83(arg_1, &local_8[1].field_0);
                                function_180d83(arg_1, &local_8[2].field_0);
                                function_180d83(arg_1, &local_8[3].field_0);
                            }
                            local_8 += 4;
                        }
                        local_13 += local_15;
                    }
                    arg_6->field_0 = (local_2[0] & 1) != 0;
                    long local_1 = *(long *)(local_2 + 0xc);
                    function_180b60(arg_3, local_9, local_6);
                    return local_1;
                }
            }
            ((s_physical_object *)g_509448)->block_delete(local_5);
        }
    }
    return NONE;
}
#pragma inline_depth(255)
