#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_default_placement.h"
#include "object_tag_definitions.h"
#include "unknown_293070.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
// @flags /O2 /arch:SSE /Gr

struct s_scenario_flock;
struct s_294050;
struct s_294051;
struct s_295600_state
{
    short duration;
    short elapsed;
    vector3f current;
    vector3f previous;
};
struct s_orientation_request_118f90
{
    long name0;
    long name4;
    bool enabled;
    byte unknown09[2];
    bool force;
    byte unknown0c[0xc];
    vector3f forward;
    vector3f up;
};
void function_118f90(s_orientation_request_118f90 *arg_0);
void function_118fe0(long arg_0, bool arg_1);
void function_b9fc0(long arg_0, vector3f *arg_1, vector3f *arg_2);
point3f *function_b9dd0(long arg_0, point3f *arg_1);
real function_30bf0(vector3f *arg_0);
vector3f *function_11d090(vector3f const *arg_0, vector3f *arg_1);
void function_293d30(s_scenario_flock const *arg_0, point3f *arg_1,
    real *arg_2, vector3f *arg_3, bool arg_4, bool *arg_5);
void function_294050(s_294050 const *arg_0, s_294051 const *arg_1,
    point3f const *arg_2, vector3f *arg_3, real *arg_4, real *arg_5);
void function_295600(s_295600_state *arg_0, bool arg_1, real arg_2,
    real arg_3, real arg_4, vector3f *arg_5);
extern s_record_pool *g_51ecb4;

struct s_294380
{
    short field_0;
    short field_2;
    long field_4;
    byte field_8[0x20];
};
struct s_294381
{
    point3f field_0;
    real field_c;
};
struct s_294382
{
    byte field_0[0x14];
    long field_14;
    s_294381 *field_18;
    byte field_1c[0x18];
    real field_34, field_38, field_3c, field_40, field_44, field_48;
    real field_4c, field_50, field_54, field_58, field_5c, field_60;
    real field_64, field_68, field_6c, field_70, field_74, field_78, field_7c;
    long field_80;
};
struct s_294383
{
    byte field_0[0x354];
    s_294382 *field_354;
};
struct s_294384
{
    long field_0;
    short field_4;
    byte field_6[2];
    long field_8;
    bool field_c;
    bool field_d;
    byte field_e[0xa];
    s_295600_state field_18;
};

inline void flock_add_direction(vector3f *direction, vector3f const *axis, real scale);
PRIVATE __forceinline void function_2949aa(s_294384 *arg_0, vector3f const *arg_1)
{
    if (dot3f(&arg_0->field_18.current, arg_1) < 0.0f)
        arg_0->field_18.current = *(vector3f *)g_468788;
    if (dot3f(&arg_0->field_18.previous, arg_1) < 0.0f)
        arg_0->field_18.previous = *(vector3f *)g_468788;
}
PRIVATE __forceinline void function_294b56(vector3f *arg_0, vector3f *arg_1,
    real *arg_2, real *arg_3)
{
    if (*arg_2 + *arg_3 > 3.0f) *arg_3 = 3.0f - *arg_2;
    function_30bf0(arg_1);
    flock_add_direction(arg_0, arg_1, *arg_3);
    *arg_2 += *arg_3;
}

__forceinline void object_get_forward(long object_index, vector3f *forward);

// score 164 (was 212): flock_add_direction replaces the private scaled add. The walk now multiplies
// the alignment weight by forward.i in memory, giving retail's 3716 bytes. All stack slots agree with
// separate directions and strengths. The first store order at +0x14c, the reloads after the walk,
// both previous-direction dots, the scaled centre and the request stores still differ. Earlier:
// three slot pairs swapped against retail (walk position/offset, record spill/centroid sum, object spill/nearest distance).
// MiniMax C (11-11): no new form, no lower score; the fast check scores this function 280 at 3717 bytes, where the
// note's 252 is the full build's count, and retail's dead store of zero to the speed vector's i is still missing, so
// the walk head keeps its pad and every later slot stays off; the three-member local struct lead (274 on the fast
// check) stays under the keep bar, and two permuter runs over this function (the second with the fast image and
// annealing) were stopped at their time limits without producing any candidate.
// MiniMax H (11-06): no new form, no lower score; retail's dead store of zero to the speed vector's i
// (0x29454d, one of three consecutive stores into the slots 0x88/0x8c/0x90) is still missing, and the value
// retail reads at 0x294a1e for the 0x294050 argument list comes from the slot 0x84 after one push, not from
// the stored one; in the scaled-centre block ours reloads the scalar into xmm0 where retail reuses the value it
// already holds, so ours is one instruction longer there and every later slot offset stays off.
// Earlier, score 252 (was 446): the walk's self test is an if-block around the body and the centroid is scaled into its own point; that
// brings back retail's dead store of zero to the speed vector's i and retail's walk head (no pad), and the length is retail's 3716.
// Left (masked aligned 25): three slot pairs swapped against retail (record spill/centroid sum, object spill/nearest distance,
// walk position/offset), the local_13 copy against the 3.4e38 store, load folding at the walk's alignment i term and both
// 0x2949aa dot i terms, the scaled centre's y/z loads, one product at +0x598. Before round 141: 446 (was 446; before r98 523): entry and registers now retail's (first difference +0x72, masked aligned 25 lines; fast check 465 at 3712 bytes, full build 446). Left: retail's
// dead store of zero to the speed vector's i (0x294552, overwritten at 0x294feb) is missing, 9 bytes, so the walk head gets
// a pad and every later line is two off; the walk's position and offset vector take each other's homes (position at 0x94,
// retail shares 0x20 with the post-walk vector); the character and shortest-distance slots are swapped (0x6c/0x74);
// x-operand forms at five products and the scaled centre (retail loads y and z first). The dead store stays gone in every
// plain-field form tried (compile-only, stores counted; vector3f_assign in the real build too): chain 7 of 8, vector3f_assign 7, vector3f_scale by zero 7, pointer
// or reference at either store 7, array index 7, memcpy at init/final copy 7, dead reads 7, 256
// extra locals 7, the later store through a cast/index/assign/memcpy 7 or fewer; a struct with unused extra members 7. Round 64 forms, real build (fast
// control 465, plain 446): temp vector for the two-arm copy 713 (3716 bytes); the walk with `while (next != NONE)` and the
// step inside 768 (3717 bytes, worse); the maximum as a ternary or if/else 591 (3709 bytes); object_get_forward 922
// (stays out of line, 3517 bytes); vector3f_assign for the zeros 706 (plain, 3719 bytes); offset or position
// declared at the walk's block or at function scope and the post-walk vector declared early, same code in all
// combinations (scopes don't move homes under LTCG); component-wise closest-point copy 743; the sum through vector3f_add
// 728; vector3f_add_scaled for the walk's terms 720/720/720; for every add 714 (3716 bytes); the reciprocal passed
// straight to vector3f_scale 463 fast (3716 bytes); scaling into a separate point 465 fast; a private pointer helper with
// either x operand order, same code; named y and z before the block 664; the sum copied first 741; the centre by named
// components 657; a chain of k identity pointers at the centre 714/721/731/466/449/720/463/465 (period 8, not kept).
// Lead, not kept (a struct that groups locals counts only with a match): the speed vector, the walk's offset and the value passed to 0x294050 as one
// three-member local struct bring the dead store and the position's shared home back together: plain 274 at 3717 bytes, masked 29, frame 0xc0
// (a struct over 16 bytes joins the request record's slot; retail keeps 0xdc). The store survives only in an aggregate over 16 bytes: speed + offset (24
// bytes) 294 fast, frame 0xc4; speed + that value (16 bytes) 733, store still gone. Offset + that value (16 bytes) 725 fast at 3716, frame 0xdc and the
// position's home right; one-member wrappers 465 (no effect); the speed vector or offset as real[3] 720/463; array + pair 478. So both puzzles are aggregate
// membership and size, not scopes or names: find the real record over 16 bytes that holds the speed vector and still leaves frame 0xdc.
// Earlier first line: score 523 (was 523): Frame 0xdc agrees; early ESI ownership and neighbor/steering homes differ.
// MiniMax B (11-04): no new form, no lower score.
// Statement walk against retail (f1B, 2026-11-05; every block from 0x294380 to the ret at 0x295201): no behaviour difference
// found. Entry (pool +0x44 with 40-byte records, definition +0x84 via the record's short at +2, object table +0x44, flock
// member = +0x13a when the +0x134 state is 1, parent at +0x14 tested against -1 then the member), the walk (head-tested
// iterator, self skipped by datum pointer, cos(+0x50) test on the normalised offset dot forward, +0x34/dist/zero tests,
// +0x40/+0x38/+0x44 terms into the +0x54 and +0x60 vectors, position sum, nearest else-arm with the 3.4e38 start), the
// 0x295600/0x293d30/0x294050/0x0b75a0/0x0b9fc0 calls (argument order and register/stack split read from the push sequence),
// the five 3.0 clamps (0x294814 and the four 0x294b56 inlines), the +0x5c/+0x60/+0x64 centre block (its scaled centre is not stored back in retail, dead in ours too), the
// +0x58/+0x34*0.5 blend, the waypoint block (+0x14/+0x18, 16-byte records, radius defaulting to 1.0), the maximum with
// local_18, the 0.7 (0x45dd1c) hysteresis on +0xd, the inlined forward getter and the 0x30-byte request copy to +0x13c all
// agree with the source, and the constants (0.5, 1.0, 3.0, 0.7, 3.4e38) read from the XBE agree. A multiset comparison of
// instruction text (registers kept) leaves only: the walk's two vector homes (0x94/0x20 swapped), the 0x6c/0x74 pair, x-operand
// order at five products, the missing dead store, and ESI/ECX choices; nothing is a logic, offset or condition difference.
// Earlier first line, after MiniMax B: score 523 (was 523): Frame 0xdc agrees; early ESI ownership and neighbor/steering homes differ.
// Earlier score 523 (was 581): frame 0xdc agrees; since round 67 the neighbour walk is the shared inline member
// step (retail's head-tested loop) and 0x118fe0 stays out of line as in retail. Left: retail keeps the
// walk's position at 0x20 sharing its slot with the post-walk vector (ours shares the offset vector,
// position at 0x94), and pushes ESI only after the early return (ours uses ESI for the definition-table
// temporary). Round 67: the walk through the existing out-of-line step 837 (call kept, frame 0xe4);
// 0x118fe0 noinline alone 792 (3718 bytes); the inline step alone 794; both 510 with a private step copy,
// 523 with the shared one (kept); on that: the second index read plainly 676 (entry, ESI push and frame
// exactly as retail, but registers/slots after it move); the scaled forward through vector3f_scale 728;
// the forward scale as a named local 642; the walk offset declared before the position 523; the offset
// declared at the walk's enclosing block 523.
// Tried: the flock-state getter as if/else 731 (fast); without the stack read of the second index 679
// (fast; the first index then arrives in ECX); 0x118fe0 noinline with the arms swapped 792 (3718 bytes);
// the scaled forward through vector3f_scale 742 (fast), with noinline 726; the walk as a for loop 1022;
// names for the walk's two vectors 734 (fast, no change); the drop term or the dot helper's i term
// with its operands swapped 581 each.
// Round 448: Complete point/vector home roles and early uninitialized steering workspace,
// all seven nonempty combinations, then alternate complete home ranking 521/521/521/521/521/521/521/521.
// Reduced preview is 521/3707 versus full 523/3706; every trial ties that preview.
// Original body and helpers restored; Frame 0xdc agrees; early ESI ownership and neighbor/steering homes remain.
// Round 65 (m3 lane 14, fast, control 465): the private copy of the forward getter replaced by the existing object_get_forward with a
// `__forceinline` declaration here 465 (same code, kept; plain 446); the speed vector as a local union with a real[3] 465 (vector3f is
// already a union); the three-member struct re-measured 293 (3718, frame 0xc0, store back, masked 39); with the request declared first 293;
// with the value read after the request's init 374 (3734, frame still 0xc0: the struct overlaps the request even then); with the request's
// +0xc copy after the +0x24 call 293.
// Permuter, 30 minutes (11-06): full image 348 from 442, only with a flag set inside a test and a temporary pointer.
// Lead: the pointer alone (`vector3f *tmp0 = &local_19;` passed to vector3f_scale) gives 400 fast from 465, at the
// same size and frame and without the dead store at 0x294552; the same form's declaration moves and statement orders
// give 453 without it. How local_19 reaches vector3f_scale sways the whole function's registers, so vector3f_scale's
// own form may be the place to look. Not kept (an alias with no other use).
// Round 135 (m3 lane 7, plain checks with 0x293b30, which stays matched; masked aligned difference 70 lines on 446):
// the object pointer and the nearest distance renamed (object / shortest_distance, the object sorting first) 446, same
// homes (names do not order these slots); the walk position declared as a vector3f (casts at its three uses) 446, it still
// takes 0x94; the nearest distance declared first (constant initializer) 516 (scheduling from +0xf, homes unchanged); the
// centre scaled through the existing scale_particle_vector_2b (retail's s*x, y*s, z*s operand pattern) 446, same code (the
// operand order canonicalises; retail's early y/z loads are scheduling). Lead, not kept (a gain of 4): the request's speed
// vector stored before its forward vector 442 (aligned 68: the tail stores then interleave exactly as retail); with that, the
// nearest fallback's add through vector3f_add_scaled 442 (same code). Matched callees 0x293d30/0x294050/0x295600 take (direction, strength)
// as separate pointers, so no real record for the speed/offset aggregate exists among them.
// Lane 9 r98 (fast, control 465; the fast image carries the "builds differently" caveat, as before): the walk's two vectors named
// member_position/member_offset 465 (homes unchanged: position 0x94, offset 0x20, retail the reverse); 0x294669 with every product
// written scale-first 465 (same code); the speed zeros as one chain `i = j = k = 0.0f` 464 (store still gone, j/k order swapped); the walk
// dot as dot3f(forward, offset) 465 (same code); the neighbour count as a long 712 (retail tests it with `test si, si`, so short is
// right). Retail's slots also show the object pointer at 0x6c and the nearest distance at 0x74 (ours the reverse), the same reversal
// as the walk's two vectors. Body restored.
// Round 161 (m3 lane 6; fast control 465, plain 446): the speed vector's i set with `+=` the speed 465 fast, 446 plain (the
// zero folds, the store stays gone); the three speed zeros before the forward scale 468 fast, 449 plain; the nearest distance
// and point declared after the zeros 481 fast, 458 plain. Lead: the walk's self test as an if-block around the rest of the body instead of `continue` 462 fast, 455
// plain (3712 bytes): retail's dead store of zero to the speed vector's i at 0x88 comes back, the walk head's pad goes and
// the walk's jumps are retail's (masked aligned 25 -> 22), but the pool record's spill moves below the centroid sum (record
// 0x78, sum 0x7c-0x84, retail sum 0x78-0x80, record 0x84), so the body is 4 bytes short and every later jump differs. On
// that form: the record or the centroid sum renamed to sort last or first 462 (homes unchanged); one exit for the early
// test (the body inside `if (parent == NONE && member)`) 462 fast, 455 plain (same code); plain, on the if-block form: the
// request's speed vector stored before its forward vector 458 (aligned 84 -> 82, masked 22); the nearest point copied before
// its distance 458; the neighbour count raised before the position sums 456 (the record's spill stays at 0x78 in all three).
// Next: the if-block form plus whatever puts the record's spill (shared with the cohesion block's 3 - total) back above the
// centroid sum.
// Round 141 (m3 lane 7, plain unless marked fast): the if-block form 455 (3712); on it, 18 fast forms (sum through vector3f_add, count
// first, nearest point first, iterator fields swapped, self test operands swapped, speed zeros first, reciprocal inline, mixes)
// 462-483 fast, record slot unchanged; diagnostics (not kept): one or three extra reads of the sum flip the record/sum slots, an
// extra object read moves the object spill to 0xa0, an extra position read leaves the position at 0x94. The centroid scaled into
// a separate point 280 fast, 252 plain at 3716 (kept); on it `3 - total` unnamed 462 fast; 30 fast forms (the options above,
// dot3f inputs swapped, the self test through the walk pointer, the nearest test operands, mixes) 280-552, slots unchanged;
// the nearest distance declared first 334 fast (slots unchanged); the offset declared before the position 280 fast (same code);
// the centroid scaled in place through scale_particle_vector_2b 462 fast, copied then scaled 785 fast (3766). Diagnostic on 252
// (plain, not kept): three extra reads of the sum put the record spill at 0x80 as retail but move the object spill to 0x78 (470, 3734).
// Round 142 (m3 lane 7, fast; control 280 at 3717, aligned 104): diagnostic, the walk's position as a reference to the
// post-walk vector (one variable for both) 525 at 3716, aligned 78: the walk block then matches, position at 0x20
// sharing the post-walk vector's slot as retail, so retail's position (not the offset) shares that slot; the sum adds
// then load the position first. Not kept (a reference that only renames). The offset in a nested block to the end of
// the walk body 280 (same code); the sum scaled in place by vector3f_scale and the vector taken to it 462 (aligned
// 101), with the reciprocal written into the call 466; the centroid, nearest-fallback and waypoint steps each with
// their own block-local vector instead of the shared one 755/756/755 (3737-3738 B), all three 764 (3734 B): retail
// reuses one vector. Re-measured (Round 64 lists it): the position, the offset or both declared at the walk body's top
// 280 each (same code).
// Round 226 (m3 lane 3, fast, control 280): the walk's position, offset and the post-walk vector renamed so the post-walk vector
// sorts after both and the position after the offset (member_position/member_offset/steering, neighbour_point/neighbour_offset/
// steering, position/away/steering), the post-walk vector alone (adjustment), position/offset as point/offset: 280 each, identical
// code; names do not order these slots.
// M3 lane 16 r102 (plain checks with 0x293b30, which stays matched; `--fast` builds this function differently, control 280 there;
// aligned / registers-masked / registers-and-slots-masked counts on the 252 body: 62 / 59 / 14): the scalar reused for four strengths
// split into one named local per use: the waypoint strength 338 (3717 B), the wander (0x295600) strength 253 (same shape), the path
// (0x294050) strength 355 (3723 B), all three 280 (3716 B; the object spill / nearest distance pair becomes retail's), waypoint + wander
// 341, wander + path 372 (3722 B), waypoint + path 340; the cohesion strength apart from the alignment weight sum 293 (3717 B); all four
// 522 at 3716 B but aligned 57 / masked 55: object / nearest pair and the second 0x2949aa site's dots as retail, record / sum and
// position / offset pairs, the first 0x2949aa site, the walk's 1.0 load and the centroid's y/z loads still differ (lead, not kept).
// A `vector3f const *` forward pointer for the scale, the walk dot and the k drop 614 (3708 B). Body unchanged at 252.
// M3 lane 9 r110 (plain with 0x293b30, which stays matched; `--fast` still builds it differently, 280): the speed vector
// declared without its copy of the default vector 797 (3683 B: retail keeps that copy). Re-measured on this 252 body: the
// request's speed vector stored before its forward vector 248 (the four tail stores then are retail's; a statement order,
// kept only with a match). Frame slots read from the spills (frame offsets): retail object 0x5c, count 0x60, nearest
// distance 0x64, centroid sum 0x68-0x70, pool record 0x74; ours nearest 0x5c, count 0x60, object 0x64, record 0x68, sum
// 0x6c-0x74. On that 248 form (plain): the waypoint radius as a ternary initializer 269; the hysteresis as one compare
// against a ternary threshold 369 (3704 B); the wander/steer sum written steer first 248 (same code); the speed zeros
// through vector3f_assign re-measured 452 (3712 B).
// M3 lane 16 r104 (plain with 0x293b30, which stays matched): the waypoint radius as a ternary 273; the hysteresis threshold
// as a named local 387 (3705 B); the waypoint index read once into a short local used three times 281 (3717 B); the 3.0 clamp
// after the wander call as a ternary 252 (same code); the separation weight passed as `0.0f - local_29` 252 (same code).
// m3 lane 11 r90 (plain with 0x293b30, which stays matched; masked = registers and stack slots masked, aligned, 25 on 252): both 0x2949aa
// dots with their operands swapped (`dot3f(arg_1, &...current)` and previous) 455 at 3712 bytes, masked 22: the first site's previous-dot
// i term folds its load (`mulss xmm3, [ebx+0x28]`) as retail, the second site's still loads first; only the previous dot swapped 455
// (same code, the current dot's order is free); that plus the four reused strengths as named locals (wander, volume, path, waypoint) 280
// (3716 bytes, masked 41); 0x294669's i term vector-first like j and k 252 (same code). Diagnostic: two of the walk position's reads
// dropped 643 at 3693 bytes (the position moves to 0x9c, not to retail's 0x20). Left with slots masked: the walk's alignment i term,
// the second 0x2949aa site's fold, the scaled centre's early y/z loads and the nearest fallback's i product.
// M3 lane 2 r72 (plain with 0x293b30/0x293d30/0x294050/0x295600, all matched throughout; aligned/masked in brackets, base
// [90/25]): the walk's position and offset declared at the top of the walk's if-block (outside the loop) 252 (same code);
// the post-walk vector declared at the top of the function 252 (same code): neither scope moves the shared slot (retail's
// position shares the post-walk vector's slot, ours the offset); the neighbour test as `local_26 > 0.0f && field_34 >
// local_26` 256 [95/30]; the squared distance named once and used for the reciprocal and the separation test 281 (3717
// bytes) [106/38]; the nearest point copied before its distance 255 [91/27].
// M3 lane 3 r255 (plain with 0x293b30, which stays matched; with offsets masked and registers kept only 22 hunks differ, so
// nearly all of 252 is the three swapped slot pairs): the centroid scaled in place by vector3f_scale and taken from the sum
// 455 (3712 B); the sum's adds written position-first 252 (same code); the first 3.0 clamp after 0x295600 through
// function_294b56 with the still-zero total 252 (same code: the zero folds, so retail's lone clamp is that helper too);
// the nearest distance and point declared before the sum 252 (same code); the sum through vector3f_add 533 (3725 B).
// m3 lane 5 r192 (plain with 0x293b30/0x293d30/0x294050/0x295600, all unchanged; control 252, aligned 90, masked 25): the
// centroid sum typed as a vector (no casts) 252, the post-walk vector and its scalar in a block ending after the waypoint
// step 252, the nearest test as `local_26 < local_10` 252, the scalar declared at the top uninitialised 252 (all the same code:
// neither scope nor type moves the swapped slot pairs); the half radius computed where the cohesion arm uses it 500 (3703 B);
// the walk test as `cos(...) < dot` 628; the steer flag's declaration moved to the top 772 (3730 B); the path step's maximum
// declared just before the 0x294050 call 726 (3718 B); the strength total declared after the walk 785 (3731 B). Body unchanged.
// M3 lane 9 r133 (plain with 0x293b30/0x293d30/0x294050/0x295600, all matched throughout; control 252): the early exit as two
// returns (parent, then member) 252; the neighbour count declared ahead of the nearest distance and point 252; the self test
// on the iterator's flock pointer (`local_21 != (s_flock_object *)local_2`) 252; the walk iterator brace-initialised from the
// record's head 252 (all four identical code: declaration order does not move the object/nearest or record/sum spill
// pairs); the walk guarded by the head as well (`field_34 > 0 && head != NONE`) 721 (3731 B). Body unchanged.
// m3 lane 13 r109 (fast screens, which carry the "builds differently" caveat (control 280 fast, 252 plain); plain for the one
// that changed code in the right place): the object lookup declared ahead of the record lookup 813 fast (3736 B); the nearest
// distance declared ahead of the centroid sum 280 fast and the post-walk vector declared before the walk 280 fast (both the
// same code); the inline steering helper's second dot written vector-first (`dot3f(arg_1, &previous)`) 455 plain (3712 B,
// 462 fast): it gives retail's `mulss xmm3, [ebx + 0x28]` at the first call site (the i product taking the vector's register
// as destination ahead of the j and k products), but not at the second (after 0x294050), and the rest shifts; both dots
// vector-first 462 fast (the first dot's code does not change). Lead: retail's second dot at both sites multiplies the
// vector's i register in place before the other products; ours loads the stored i and multiplies after the first add.
// m3 lane 10 r121 (a one-object LTCG screen linked with the callees' real objects, build/r121/lt294.sh: it reproduces this build's
// frame and prints each home by name, 1.2 s a variant; plain where marked): the frame is ordered by references per cell (72 over
// 12 bytes down to 9 over 48), and all three swapped pairs are exact ties in both builds: object + centroid distance, count,
// nearest, sum and record + `3 - total` have 4 references per cell each (retail's order object, count, nearest, sum, record; ours
// nearest, count, object, record, sum), and the walk's position and offset 10 each (the post-walk vector shares with one of them).
// The tie order did not move for: sum/nearest/count declared at the top in all six orders; their first assignments in five
// orders; either walk vector or both at function scope, or the post-walk vector declared first; the count raised before the sums
// or with `+= 1`; the nearest test first with the arms swapped; the nearest point copied first; the object through its accessor in
// the early part; the record re-derived at the 0x294050 call; `3 - total` or the reciprocal unnamed; no neighbour alias; the
// waypoint record read without a pointer; a named squared distance; the alignment weight written out; the centroid scaled in
// place; the two later distances as one variable; a separate cohesion strength; the speed vector stored first; both 0x2949aa
// dots swapped (576 combinations of these: same homes in every one). It moves only when the set of variables that have homes
// changes: the wander, path and waypoint strengths as three named locals (they share the old slot) give retail's object, count,
// nearest order (plain 280, as r102 found); on that, one variable for the walk's position and the post-walk vector puts the
// position/offset homes right too (7 of 8 homes in the screen) but drops four instructions: plain 623 (3693 B, aligned 100
// against this body's 90). No form found for the record/sum pair (diagnostic: one extra read of the sum puts the record at 0x84
// and adds code). Compile-only synthetic functions: equal-count spill homes are laid out in order of first load, address-taken
// locals in order of last use, and neither declaration nor first-assignment order moves them.
// M3 lane 16 r144 (fast, control 280 at 3717 B; 0x293d30 reads DIFF in every fast image here, control included):
// unused initialised locals at the top (diagnostic only) 1-7: 301 (3718 B)/300/543/535/270/466/462, the 270 with one
// more aligned difference than the control. The separation radius squared named for the test and the reciprocal 685
// (3708 B); the neighbour's position summed before the alignment and separation terms 630 (3712 B); the neighbour view
// alias dropped (cast at its two uses) 462; the alignment weight written reciprocal-first 280 (same code); the
// alignment total accumulated before its weighted forward 682 (3720 B). Body unchanged.
// M3 lane 16 r146 (plain with 0x293b30, 0x293d30, 0x294050 and 0x295600, all matched each time; screens with lane 10's
// one-object frame screen copied to build/r146): the 0x293d30 strength (an output only: that callee zeroes it first) as
// its own named local, alone 356 (3723 B), with the path strength 397 (3722 B), with wander and path 280 (3716 B), with
// path and waypoint 280 (3716 B); all four strengths named and the shared scalar dropped 280 (3716 B). Screen: any three
// or four of the strengths named give retail's object, count, nearest homes, any one or two do not; the pool record still
// sits below the centroid sum and the walk's offset (not its position) shares the post-walk vector's slot in every one,
// also with `3 - total` or the reciprocal unnamed, the scaled centre written per component, the sum assigned after its
// declaration or added through a pointer, and with 1-10 unused locals (no home moves). Body unchanged.
// M3 lane 5 r218 (plain with 0x293b30, 0x293d30, 0x294050 and 0x295600, all matched each time; control 252; [aligned, masked] =
// difflib counts with addresses masked / registers and stack offsets masked too): 0x294669's scale taken as `real const &` (each
// row reads the caller's strength from its home) 469 at 3712 B [101, 33]; the four strengths named with the centroid scaled in
// place 270 at 3716 B [88, 30]; the four strengths named with the reference scale 453 at 3717 B [97, 36]; the four strengths
// named with the request's speed vector stored ahead of its forward vector 276 [100, 41]; the reference scale with the speed
// vector stored first 469 at 3712 B. Slot reference counts recounted from both listings: the object spill, the count, the nearest
// distance, each centroid cell and the record spill have four references a cell in retail and here, so the three pairs are ties in
// the emitted code too. Body unchanged.
// m3 lane 13 r132 (plain with 0x293b30/0x293d30/0x294050/0x295600, all matched; screens with a one-object build compared
// against retail, build/r132/scr.py, counting aligned differing lines with stack offsets masked, 47 on this body): the scaled
// centre written per component in the scale helper's operand pattern (s*x, y*s, z*s) 259; the nearest fallback's strength as a
// named local 266 (3718 B). Screen only: the centre's components all vector-first 46; divided by the count 47 (804 instructions,
// the dead store goes); the sum's y and z read into named locals first 41 (804); the centre and its difference as one
// expression per component 66; the reciprocal passed unnamed 41 (804). Diagnostic (not kept): 0 to 8 extra referenced locals
// give 47/63/65/47/47/46/43/41/47, period 8 and the same wherever they are declared, homes unchanged in each; naming or
// un-naming a value only moves that phase, and none of the eight phases has retail's operand sides at the walk's alignment i
// term, the second 0x2949aa site and the scaled centre together. Frame study on synthetic functions: in a frame over 128 bytes
// equal-weight homes are permuted by a rule that takes in every home's reference count (deleting the waypoint step here flips
// local_13/local_14 and local_32/local_16), and neither declaration order nor the order addresses are taken moves a home, so
// the three swapped pairs follow the whole set of homes and their counts, not the tied locals themselves.
// M3 lane 4 r239 (plain with 0x293b30, 0x293d30, 0x294050 and 0x295600, MATCH each time; control 252; a one-file frame screen
// first, build/r239/lt294.sh): the walk's neighbour position (declared at function scope) reused for the scaled centroid 455
// (3712 B); the nearest point reused for the scaled centroid 455 (3712 B); the centroid scaled into the post-walk vector and
// differenced in place 455 (3712 B, the listed in-place code); three strengths named with the nearest point reused 270 (3716 B);
// one variable for the walk's position and the post-walk vector declared just before the walk 607 (3690 B). Screen only: that
// shared vector declared at twelve places from the function's top to the walk, 844/845 instructions each (its earlier first
// reference flips the scale helper's product operands, so retail's position is its own variable that only shares the slot);
// whole-word renames of the record, object, count, nearest and sum locals to sort first or last, nine forms, every home
// unchanged. Frame-order study (compile-only synthetic functions, 468 layouts, all reproduced by build/r239/model/zmodel.py): a
// frame over 128 bytes is a stable sort of its homes by references per cell from a base order of last use, and ties are then
// permuted by a fixed recursion (m = (lo + hi) / 2, the element at m swapped to the front of its equal run, both sides
// recursed), so a tie follows every other home's count and place and never a name or a declaration. On this frame that model
// gives every tie group from last-use order except the five 4-reference cells, whose base order here is record, nearest,
// count, object, sum (record, object, count, nearest, sum with three strengths named); retail's layout needs sum, object,
// count, nearest, record. What orders register spill homes against address-taken locals in that base list is not found.
// M3 lane 2 r135 (a one-object frame screen, lane 4 r239's kit, printing each home by name; identical code is scored by
// identity): the 3.0 guard moved inside the clamp helper 0x294b56 with the callers' guards dropped 252 (identical code:
// the jumps thread); the flock-flag test as `(flags & 0x10) == 0` 252 (identical code); the speed vector and the steering
// direction as one two-member local aggregate, +2 instructions (the direction then lives in memory, frame 0xdc kept);
// 0x2949aa taking the wander state member instead of the record, +5 instructions; 0x2949aa taking the steering vector by
// value, +9 instructions. Slot map read off the listing: retail and this build agree at every frame offset except the three
// pairs (retail's walk position, not the offset, shares the post-walk vector's slot); on the three-strengths form the
// four-reference group reads object, count, nearest, record, sum (retail object, count, nearest, sum, record), and lane 4's
// tie model reaches retail's group from no input order with that home set. Body unchanged.
// M3 lane 8 r223 (h2m fast, control 280 at 3717 B; the plain build stays 252): the neighbour count as `long` 526 (3716 B);
// compare sides swapped at the nearest-distance test (`local_26 < local_10`) 280, at the cone test (cosine on the left)
// 638 (3716 B), at the radius test (`local_26 < radius && 0.0f < local_26`) 280, at the separation test (squared
// distance on the left) 280 (same code where 280). Body unchanged.
// M3 lane 12 r176 (plain with 0x293b30, 0x293d30, 0x294050 and 0x295600, all MATCH; control 252, aligned 90, masked 32;
// operand-side sites read from both listings: the field_70 product, the k/j/i preload before 0x295600, the xmm0/xmm3 reload
// after 0xb75a0, the second dot of both 0x2949aa copies, the scaled centre's y/z and the nearest fallback's i row): the
// helper's second dot as `dot3f(arg_1, &previous)` 455 (3712 B, aligned 84, masked 26: the first copy's dot becomes retail's
// `mulss xmm3, [ebx + 0x28]`, the second copy's stays a fresh load); on it the add-scaled helper's i row as `v * s`, its j
// and k rows as `s * v`, and the first dot swapped as well, 462 fast each (same code). Diagnostic (removed): 1-7 initialised
// dead locals on the swapped form move the first copy, the second copy (right at 5 and 6) and the field_70 product (right
// at 5) but never the preload, the reload, the centre or the fallback row. Body unchanged.
// M3 lane 6 r231 (plain with 0x293b30, MATCH each time; control 252): the nearest-distance arm first under the negated
// radius test 252 (identical code); the walk's member pointer declared in the `while` condition 252 (identical code); the
// separation total accumulated before its scaled offset is added 655 (3719 B); the two k clears as one chained assignment
// 254; 0x2949aa reading through a pointer to the member's wander state 583 (3734 B). Body unchanged.
// M3 lane 16 r179 (plain with 0x293b30, 0x293d30, 0x294050 and 0x295600, all MATCH; the fast image builds this body at 280,
// so fast only screened): the walk radius read into a named local at its five uses, fast 780 (3744 B); the centroid
// block's inner and outer limits named, fast 543 (3719 B); the walk's separation limit named, fast 685 (3708 B); the
// object's forward through a named pointer at its three reads, fast 630 (3709 B). Lead (statement order, match-only):
// the request's second vector assigned before its forward, plain 248 (fast 276): the tail stores then follow retail's
// order. Body unchanged.
// M3 lane 6 r235 (plain with 0x293b30, 0x293d30, 0x294050 and 0x295600, all MATCH; control 252, aligned 90, masked 25;
// the fast image builds this body at 280): one, two and three redundant pairs around the half radius product 252 each,
// one pair around the centroid block's strength product 252 (same code each: these pairs move no operand side here);
// lane 12 r176's `dot3f(arg_1, &previous)` with one pair 455 (3712 B, the pair inert); the speed vector declared without
// its `*g_4687a4` initialiser 797 (3683 B: the copy is not dead code here) and as `{ 0.0f, 0.0f, 0.0f }` with the three
// zero stores dropped 797 (3683 B). Body unchanged.
// M3 lane 2 r143 (h2m fast with 0x293b30, 0x293d30, 0x294050 and 0x295600; this body builds at 280 there, 252 plain,
// so equal scores were compared listing by listing): the final nearest test as `local_10 < 3.402823466e38f` 280 (same
// code); the count incremented ahead of the three centroid sums 281; the sums written `local_9.x = local_24.x +
// local_9.x` 280 (same code); the nearest arm storing the point before the distance 283; the centroid test as `local_15
// != 0` 280 (`je` for `jle`, otherwise the same code). Body unchanged.
// M3 lane 12 r183 (h2m fast listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130 with this function:
// with the last two the reduced image builds it at 252 like the full build; control 252; body unchanged). Frame reading:
// the five density-1000 slots are created count, nearest, object (+ centroid distance), record (+ `3 - total`), centroid
// sum, and the back end's unstable density sort leaves them nearest, count, object, record, sum (retail object, count,
// nearest, sum, record); with this slot set no creation order that keeps the packing order gives retail's, so retail's
// slot set differs. The walk's position and offset tie at 10 references and the one whose tenth reference comes first
// shares the post-walk vector's slot (ours the offset, last read by the separation term; retail the position). Forms: the
// centroid sum and count ahead of the separation block 770 (3771 B); between the alignment and separation terms 770; the
// nearest arm first under the negated radius test 252 (same code), with the sum ahead of the separation block 770; the
// nearest point copied by components 275 (3727 B).
// M3 lane 2 r146 (h2m fast listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130 with this function, all
// MATCH each run; control 252, aligned 62, 14 with registers and stack offsets masked; body unchanged): the final speed
// floor as a select that stores on both paths 252 (same code); the wander strength cap as a select 252 (same code); the
// speed vector's three zero stores through the existing vector3f_assign 449 (3712 B, aligned 58, masked 12: retail's dead
// store goes); the centroid's reciprocal written inside the scale call 455 (3712 B, aligned 59); the centroid offset in a
// vector of its own instead of the shared steering vector 745 (3736 B); the walk's self test as an early `continue` 704
// (first +0x72, aligned 53); the target block's default radius as a select 273.
// M3 lane 3 r311 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130 with this function,
// all MATCH; control 252; body unchanged). Frame reading: every frame offset carries the same instruction references in
// retail and here (the five four-reference cells 4 each, the speed vector 11, the lone walk vector 10, the rest equal
// line for line), and a model of the back end's density sort (an unstable quicksort, middle pivot) over the slots in
// creation order reproduces this build's whole layout; with these counts no creation order that follows the packing rule
// (size, then references, ties by the one that reached its count first) gives retail's layout, so retail's counts or
// counting order at packing time differ. Model leads: the object spill reaching its second reference before the walk's
// neighbour-pointer spill (both 2) gives retail's object, count, nearest order; the speed vector at 10 references (or the
// lone walk vector at 11, created ahead of it) gives retail's sum, record order; both together with the object-index temp
// ahead of the path maximum give retail's layout. Forms: both steering-helper dots tested as `0.0f > dot` 252 (same
// code); the clamp helper's test as `3.0f < total + strength` 252 (same code); the half radius as `0.5f * radius` 252
// (same code); the count raised ahead of the three sums 253; the nearest arm with the point copied first and its test as
// `local_26 < local_10` 255.
// M3 lane 7 r233 (fast screen listing the same six with this function; control 252): the centroid sum through the existing
// vector3f_add 533 (3725 B), with its operands the other way 533; the nearest arm's point copy ahead of the distance
// 255; the two k zeros as one chained assignment 254; the speed vector's i store after the k zeros 260. Body unchanged.
// M3 lane 1 r175 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130 with this function, all
// MATCH; control 252; body unchanged): the walk's facing dot as `dot3f(&local_2->forward, &local_25)` 252 (same code); the
// separation test as `local_26 > 0.0f && local_1->field_34 > local_26` 256; the self test on the iterator's object 252 (same
// code); the count raised ahead of the three sums re-measured 253; the nearest point declared ahead of the nearest distance
// 252 (same code).
// M3 lane 16 r201 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130 with this function,
// all MATCH; control 252; body unchanged): the wander (0x295600) output in its own vector 746 (3736 B); the avoidance
// (0x293d30) output in its own vector 744 (3736 B); the path (0x294050) output in its own vector 743 (3736 B); the waypoint
// index read once into a `long` local used three times 456 (3711 B); the walk's cone test as an early `continue` 704 (first
// +0x72); the request's +0xc member typed as a vector (no cast at the copy) 252 (same code). Frame model (the back end's
// density quicksort re-run over this build's packing list): retail's layout needs the walk position packed ahead of the
// offset and the speed vector one reference lower, and even then the object spill and the nearest distance stay swapped;
// no change of one to three objects' counts by up to two references reaches retail's layout, so retail's set of homes differs.
// M3 lane 7 r244 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130 with this function,
// all MATCH; control 252, aligned 90, 34 with stack offsets masked; body unchanged). Reading of the scaled centre: retail
// loads the centroid sum's y and z into two registers at the head of the innermost block, ahead of the remaining-strength
// subtraction, and multiplies them in place by the reciprocal, where ours copies the reciprocal and folds each component
// from memory. Forms: the sum copied into the point at the head of that block and scaled in place 775 (3765 B, masked
// 45); copied just ahead of the scale and scaled in place 775 (3765 B, masked 46); the reciprocal named ahead of the
// remaining strength 281 (3721 B, masked 45); the whole scale ahead of the remaining strength 285 (3721 B, masked 45); the
// sum scaled in place with no point of its own 455 (3712 B, aligned 84, masked 28: retail's y and z loads come back but
// the dead zero store to the speed vector's i goes again, as round 141 found).
// M3 lane 8 r256 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130 with this function,
// all MATCH; fast control 280 at 3717 B). Records holding the speed vector, as the round-64 lead asks: with the steering
// vector (the request's first two members, either order) 761 (3741 B); with the speed value and the 0x294050 minimum
// (20 bytes, vector first or second) 597 each. The orientation request declared at the top of the function 252 fast at
// 3716 B, plain 252 (the same code as the full build's main). Body unchanged.
// M3 lane 16 r213 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run; plain for
// the kept form). Frame reading: the packer creates one cell per variable in order of first reference and sorts the cells by
// references per byte; retail's whole layout follows when the shared scalar's cell is made by small strength variables (three
// references each) and the post-walk vector's cell comes after the walk's offset, i.e. when each steering step keeps its own
// vector and strength. KEPT: the wander, avoidance, path, centroid, nearest and waypoint steps each with their own direction
// vector and the wander, avoidance, path and waypoint steps with their own strength (the shared vector and scalar gone)
// 212 at 3717 B, plain 212, first difference +0x96: all three swapped slot pairs and the walk's dead zero store are then
// retail's. On that form (not kept unless noted): the steering helper's second dot vector-first 408 (3716 B; its first site
// then retail's, the second not); the centroid scaled in place 408; the request's speed vector stored before its forward
// 208 (tail stores retail's; statement order, match-only); the centroid sum through vector3f_add with the reciprocal
// unnamed and that store order 389 at 3720 B (aligned 10 lines: the walk's alignment i term and the scaled centre retail's;
// the extra 4 bytes are the second helper site's fresh load); on that, the waypoint radius as a ternary 388, the `3 - total`
// unnamed 419, the nearest strength named 490, the neighbour alias dropped 419, the wander clamp through the clamp helper
// 468, the speed maximum as a ternary 335, the helper through a wander-state pointer 522, the forward scale's factor named
// 415, the separation's negated strength named 424 (the wander add's and the k drop's operands swapped, the centroid
// distance assigned after its declaration: same code); the initialisers ordered count, the two zero vectors, nearest
// distance, speed 385 (aligned 6: the entry block retail's), seven other orders 387-393; the forward scale written per
// component in six orders 447-451 (i, j, k fixes the reload order after the walk but moves the walk and centre sites); a
// 32-form grid of both helper dots' spellings, the sum through vector3f_add, the reciprocal unnamed and the per-component
// scale 204-523. Reading: these operand sides follow the numbers of the compiler's address and load temporaries (a load at
// offset 0 from a pointer ranks by that pointer's number mod 8); the two helper sites are four numbers apart, and in every
// form and diagnostic phase (1-8 unused locals) one of them has the wrong side, so the second site needs a different count
// of temporaries numbered between the two sites, not a different phase.
// M3 lane 15 r174 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212). Reading (the compiler's operand ranks): each steering-helper site numbers four temporaries (the record and
// direction arguments, then the current and previous vector addresses), so the second site's pair is always the first's
// plus four; retail needs the first site's pair at 0/1 (mod 8) and the second's at 7/0 with this spelling, or with the
// previous dot vector-first the first at 1/0 and the second two lower, a relative shift no global count supplies
// (1-8 unused locals, diagnostic: the first site is right at 6-8, the second at 2-4, the walk term only at 5). Forms: the
// object read straight from the object pool (the flock files' spelling) 212 (same code, ranks unchanged); the wander clamp
// through the clamp helper with the still-zero total 215 (3718 B; it renumbers the first site, which breaks); the path
// step's add through vector3f_add_scaled 212 (same code); that clamp with the previous dot vector-first 410 (3716 B); the
// previous dot vector-first re-measured 408 (3716 B). Body unchanged.
// M3 lane 5 r291 (fast screen listing the same six, all MATCH; control 212, aligned 17 rows). Diagnostic scan, unused
// initialised locals (removed): on this body the walk's alignment i term is retail's only at 5 extra, the first steering
// site at 6-8, the second at 2-4, the scaled centre at none; 1-7 placed after the walk instead of at the top give the
// same codes as 6-12 at the top, so the phase follows the count wherever the locals sit, not their place. Ranks: the
// first site's current/previous loads take grid slots 1/2 and the second's 5/6, with nothing numbered between them;
// retail's operand sides need 0/1 and 7/0, i.e. three more numbered temporaries between the two sites (or five fewer).
// Lane 16 r213's form (centroid sum through vector3f_add, reciprocal unnamed, request's speed vector stored first)
// re-measured 389 at 3720 B (aligned 10); on it the walk term and first site are retail's only at 0 extra, the second
// site only at 3-4. With the initialisers ordered count, the two zero vectors, nearest distance, speed: 385 (aligned 6),
// left only the second site and the reload of the scaled forward vector after the walk (retail i, k, j; ours k, j, i).
// On that 385 form: the k drop written field-first 385 and the path add through vector3f_add_scaled 385 (same code
// each: neither adds a numbered temporary), the path strength summed before the add 422, the second site called before
// the strength sum 419, the scaled forward copied then scaled in place 778 (3731 B). Body unchanged.
// M3 lane 8 r278 (fast screen listing the same six, all MATCH; control 212). Statements between the two steering helper
// sites, to change the temporaries numbered there: the k drop as `local_19.k = local_19.k - ...` 212, the path strength
// summed as `local_5 = local_5 + path_strength` 212, both 212, the avoidance strength summed that way 212 (each the same
// code), the path minimum declared with the path strength 727 (3719 B). Body unchanged.
// M3 lane 7 r275 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212). The two zero vectors (and the count) initialised ahead of the nearest distance, its point and the
// speed 208 (the entry block is then retail's); with that, the request's speed vector stored before its forward 204
// (the tail stores retail's too; both are order moves, kept only with a match); on that 204 form the forward scale
// written per component 216 (3716 B: the reload after the walk becomes retail's, the entry moves again), the scaled
// add's i product written field-first like j and k 204 (same code), the count declared ahead of the centroid sum 204
// (same code). Left on the 204 form: the operand sides at the walk's alignment i term, the two steering helper sites
// and the scaled centre, and the reload order after the walk. Body unchanged.
// M3 lane 13 r203 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212). The steering helper's two resets through a nested reset-if-opposed inline called twice 212 and the helper
// taking the direction by const reference 212 (both identical code: the helper's own shape does not renumber either
// site); lane 7 r275's 204 form re-measured 204. Code moved between the two sites: the avoidance test's arms the other
// way (`if (!(strength > 0)) { if (!flag) k drop } else` the helper) 237 (3721 B), 229 on the 204 form; the second site
// called ahead of the path step's scaled add and strength sum 487 (3708 B), 483 on the 204 form. In none of them does
// either site fold the previous dot's i load (`mulss xmmN, [ebx + 0x28]`) as retail does. Body unchanged.
// M3 w2e r1318 (fast; control 212): the walk's cone cosine named ahead of the dot test 212 (same code). The remaining
// rows are the rank-decided operand sides already listed (the forward scale-add's i term loads the forward member into
// xmm5 and multiplies, where retail copies the strength and multiplies by memory; retail 0x29466c). Body unchanged.
// M3 lane 12 r238 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212, aligned 30 with addresses masked). The steering helper's first dot written direction-first 212, the avoidance
// k drop's product named 212, the neighbour's forward through a pointer local 212, the path strength declared ahead of its
// vector 212 (identical code each); the neighbour alias dropped (the iterator result cast once in the `while` condition)
// 408 at 3716 B, aligned 27: the first steering site is then retail's (`mulss xmm3, [ebx + 0x28]`) and the second still
// ours, the same as the diagnostic phase 7 (one symbol fewer). Diagnostic (removed): on that form 1-5 unused locals placed
// between the two sites 212 (1 and 2 give this body's exact code), 212, 500, 502, 483, so the sides follow the count of
// symbols, not where they sit. Body unchanged.
// M3 lane 1 r219 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212, aligned 30 rows, 23 with registers masked). The helpers' parameter orders, which renumber the temporaries
// the operand sides follow: the scaled add taking (sum, direction, strength) 164 at retail's 3716 B (first +0x14c,
// aligned 25/18; a helper parameter order chosen by count with no retail call to show it, match-only, not kept), on
// lane 16 r213's 385 lead 411 (3721 B, aligned 11); the steering reset taking (direction, record) 212, on the lead 385
// (same code each); the clamp helper taking its strength by value (the target step passes the field, its named
// strength gone) 530 at 3738 B, on the lead 552 (3747 B); the wander step through the clamp helper on the lead 464
// (3725 B). A screen with this file compiled alone for LTCG and linked with chosen objects (its count for this body 31
// rows), all 288 orders of the three helpers' parameters (6 x 2 x 24) on this body, on the 385 lead and on the
// entry-order plus tail-order form: only the scaled add's order changes the code (aligned rows by its order, this body
// 31/26/31/26/31/34, the lead 7/12/9/14/12/15, the third form 25/20/25/20/25/28; the reset's and the clamp's orders
// never do), no order matches. A second screen on the entry-order plus tail-order form, the scaled add's six orders by
// the four spellings of the reset's two dots, with and without the unnamed reciprocal, the wander step through the
// clamp helper and the centroid sum through vector3f_add either way (288 forms): least 7 rows, the 385 lead itself,
// where only the second reset site's previous dot is left. Re-measured: the entry initialisers ordered count, the two
// zero vectors, nearest distance, speed 208; the 385 lead 385 (3720 B, aligned 6). Every add through the existing
// vector3f_add_scaled (sum, direction, strength, sum), the file's own add helper gone, 408 at 3716 B (aligned 27/23),
// on the 385 lead 411 (3721 B, aligned 11); the file's helper calling it 236 (3718 B). Body unchanged.
// M3 lane 2 r208 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050 and 0x295600, all MATCH each run; control 212). The steering
// reset's two dots through a file-local k-first accumulate dot (`d = k * k; d += j * j; d += i * i;`, the flock sibling
// 0x293d30's own dot) 485 at 3716 B (both reset sites unchanged: the sums are reordered either way, the extra symbol moves
// other sites); the scaled add in sibling 0x294050's form (`a->i = s * v->i + a->i;`, j and k likewise) 212 (same code); the
// reset helper taking the two wander vectors and the direction (the call sites pass both member addresses) 212 (same code);
// the reset helper reading through named pointers to the two wander vectors 408 at 3716 B (the first site's previous dot
// then folds `mulss xmm3, [ebx + 0x28]` as retail, the second site still loads the stored i into a register and multiplies
// it after the k product, retail multiplies the direction's i register by memory first); on that: the second dot
// vector-first 408, the pointers declared previous first 408, only the previous pointer 410, only the current pointer 408,
// both dots vector-first 408, a named direction copy as well 216 (3717 B). Body unchanged.
// M3 lane 14 r214 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212 at 3717 B, aligned 30). The walk's cone cosine through cosf 212 (same code); the centroid's scaled centre
// declared as a vector3f (the casts moved to the offset call) 212 (same code); the path maximum declared with the path
// strength re-measured 727 (3719 B); the path direction and strength declared at function scope 761 (3735 B); the
// avoidance flag declared at function scope 718 (3731 B); the path strength left without its zero 505 (3711 B,
// first +0x65). Body unchanged.
// M3 lane 2 r213 (fast screen listing the same six, all MATCH each run; control 212, aligned 30, masked 27). Both reset
// sites load the previous vector's i and multiply it by the direction, where retail multiplies the direction's
// register by memory. Order moves between the two sites: the avoidance strength summed before its scaled add 241; on
// the path step the reset first 487 (3708 B), the sum first 486 (3720 B); the k drop's product field first 212 (same
// code); the 0xb75a0 call after the avoidance reset and k drop 617 (3701 B, first +0x65). Body unchanged.
// M3 lane 14 r216 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212, aligned 30). Order moves around the two steering helper sites: the path strength summed after the path
// step's reset 208 (3717 B; the second site still loads the previous i and multiplies it); the avoidance strength
// summed after the reset / k drop 487 (3716 B), after the 0xb75a0 call 251; the 0xb75a0 call ahead of the avoidance
// add 634 (3690 B, first +0x65); both sums moved late 521 (3716 B). Body unchanged.
// M3 lane 3 r373 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212, aligned 30, masked 23). Forms: the walk's alignment add through the existing vector3f_add_scaled 212 (same
// code); the path direction zero-initialised ahead of its query 555 (3759 B); the avoidance strength zero-initialised
// 605 (3726 B); the avoidance strength declared ahead of its direction 212 (same code); the scaled add helper's i row
// written member-first like j and k 212 (same code). Body unchanged.
// M3 lane 14 r218 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212). Entry initialisers on main: count, the two zero vectors, nearest distance, speed (the order lane 5 r291 measured
// on another form) 208 (3717 B: the entry schedule is then retail's, the zero vector's k store and the second copy's
// first load ahead of the 3.4e38 store; a declaration move, match-only, held as a lead); the two zero vectors first 212;
// the nearest distance after the zero vectors 214; the speed after them 212; the two zero vectors as one chained copy
// 217. On the 208 order: the three zero sums after the zero vectors 208, the centroid sum after them 232, the speed
// before the nearest point 208, the three zero sums ahead of the count 215, the sums interleaved with the vectors 213.
// Body unchanged.
// M3 lane 14 r219 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212 at 3717 B, aligned 30). The one extra byte is the walk's alignment i term (ours loads the forward member and
// multiplies by the weight, 9 bytes; retail copies the weight and multiplies by memory, 8). Forms: the alignment total
// summed ahead of its scaled add 648 (3720 B); the separation total summed ahead of its scaled add 634 (3720 B); the two
// accumulated vectors declared the other way round 217; the centroid sum through the existing vector3f_add 491 (3726 B);
// the centroid's reciprocal passed unnamed to the scale 408 (3716 B, aligned 27). Body unchanged.
// M3 lane 15 r216 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212 at 3717 B, aligned 30). The allocator's operand ranking puts each scaled add's i load (the walk's forward i
// ranks 0x133c0) above its weight (the alignment weight 0x11640), so the load is the destination; retail's alignment i
// row copies the weight instead. Forms: the alignment weight written as its product at both uses 212, at the call only
// 212 (both the same code: the product is shared before the last ranking); the forward passed through a named pointer
// 212 (same code); the forward copied into a local vector for the call 744 (3777 B); the separation step ahead of the
// alignment step 727 (3731 B). Body unchanged.
// M3 lane 1 r234 (fast screens listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each
// run; control 212 at 3717 B). Named values between the two reset sites add no numbered temporary: the k drop's
// product named 212, the k drop read through a forward pointer 212 (both the same code). The scaled-add helper's
// inlined copies do renumber the rank-decided sites (diagnostics, the helper's body written out): the path step's add
// written out 408 (3716 B, retail's length; the first reset site then folds its previous-dot i load as retail, the
// walk term, the second site and the scaled centre still not); with the nearest fallback's add written out as well 465
// (3711 B: the walk term and the second site retail's, the first site not, the nearest i row moves). On lane 16 r213's
// 389 form (rebuilt, 389 at 3720 B; left the entry order, the post-walk reload and the second site): the path add
// written out 395 (3722 B), the nearest add written out 213 (3719 B), both 507 (3724 B); none fixes the second site
// without moving another. Body unchanged.
// M3 lane 5 r318 (fast screen listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212 at 3717 B). Reading of the two reset sites: the first site's current/previous loads rank at symbol slots
// 1/2 and the second's at 5/6; retail's operand sides need 0/1 and 7/0, so the first site one symbol earlier and the
// second two later. Inline helpers on the path step that pass their parameters on to nested inlines number those
// parameters between the sites (a one-line forwarding helper does not): the path step's add and reset through a new
// helper taking (steering, member, direction, strength) puts the second site exactly at retail's gap, and with one
// function symbol fewer (the neighbour alias dropped, or the `3 - total` local unnamed) both sites are retail's: 446
// at 3712 B (the strength sum then has to sit ahead of that helper, which costs one instruction and shifts the rest
// by a line; lead, not kept: a new one-caller helper). Other forms: the walk's squared distance named once (used by
// the reciprocal and the separation test) 212 (same code); the whole path step (add, sum, reset) as a five-parameter
// helper 483 (3712 B, the second site two symbols too far); the add and sum as a helper, reset after, alias dropped
// 408 (3716 B, the second site's previous dot still loads first); that with the strength by pointer 412; a sum and
// reset helper after the plain add, alias dropped 348; the add-and-reset helper with the sum after it 397 (3709 B);
// the add alone through a forwarding helper 212 (same code). Body unchanged.
// M3 lane 1 r238 (H2M_FAST listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each run;
// control 212 at 3717 B). Forms on main: the walk's alignment weight written `local_27 * field_40` 212 (same code);
// the walk's neighbour assigned straight from the iterator's step as the slot-object view (no second pointer local)
// 408 at retail's 3716 B (the walk's i term still loads the forward first; the second reset site then loads its
// previous i and the clamp block below it moves one row); the `3 - total` value written into the centre strength
// with no local 408 (3716 B); both 410 (3716 B); the walk's range test with the zero test first 216 (3717 B). Body
// unchanged.
// F543 (fast 212). With the two zero vectors ahead of the nearest distance, the speed copy first in the
// request, vector3f_add for the sum and the reciprocal in the scale, both contributions returning the total
// 461, by pointer 385, through vector3f_add_scaled 385, weight by pointer 461. Test and add the positive
// path weight together 386, also with vector3f_add_scaled or both inputs by pointer. Whole path operation
// 509, returning the total 639, leaving the reset to the caller 65. A path query that adds positive weights
// and returns success, with the caller accumulating the returned strength and resetting the two directions,
// gives 5 at 3716 B. Only the reloads after the walk (k,j,i against i,k,j) and after function_b75a0
// (avoidance i before steering k) differ. NOT kept: one-caller helper and order, held as a patch.
// On 5, height by index 65, initial vector setter 520, aggregate 67, speed setter 511, weight initialized
// by the caller 5. Returned steering pointer 65, with direct centre weight or one neighbour view 511.
// Avoidance via vector3f_add_scaled 387, wander sum reversed 5, request or wander via vector3f_assign 523/466.
// A single initial weight with aggregate or setter 214/565, scale before sums or after zero stores 11/11.
// Return the saved positive test or assign in both arms 388/388, negative guard or vector3f_add_scaled
// inside the successful query 5/5, add outside the query 385.
// F544. Leaving the path query in the caller on the reordered entry, request and centroid form, the
// second reset still loads previous.i separately and the walk reloads k, j, i. Named projections at
// each reset 461, both ahead of the resets 475, both as tests 851, both on the state 522. Reset each
// vector separately 391 with either dot order or the projection at the call. State shared with the
// wander call 543. Separate scale and add for the path 489, including the scale result passed to the add,
// with a direct centre weight or one neighbour view 414. Avoidance alone 526, both 521. Member pointers
// or projections through one state 514/523.
// Separate weighted forward and steering outputs 770, copy on the planar arm 763, accumulate in the
// wander result 762, reuse the scale result at both sums 486. Using the existing flock_add_direction
// throughout gives 164 on the original body, 411 with the earlier centroid and store changes.
// Positive path query and weighted add with the strength and direction returned to the caller.
// With flock_add_direction / function_294240, original stores 190/190, ordered stores 182/182,
// also vector3f_add for the centre and reciprocal in the scale 61/5. The latter differs only
// in the post-walk i reload and steering k after function_b75a0. NOT kept: one-caller helper
// and order. function_294240 alone 212. Typed swarm request on the original / closest form 164/5.
// On 5, scale_vector_by_double for forward, centre or both 804/408/675 (both cost 0x293b30).
// Wander through function_294b56 465, copy forward and scale in place with scale_particle_vector_2b
// 773 or vector3f_scale 774. Declare steering with speed or accumulators, group vector declarations
// or group strengths 5 each. One forward pointer 631, initialize from the scale result 751.
// Split steering from weighted forward after walk, wander call or wander sum 766/765/772.
// Set total from wander length, use a separate wander output or flock_boundary_clip 590/765/5.
// Start from zero and accumulate forward with function_294240, flock_add_direction or
// vector3f_add_scaled (aggregate / vector3f_assign) 490/61/465/61/490/5.
// F623. The 0xdc frame agrees. The first vector copy at +0x14c and the reloads at +0x43a still differ.
// Typed creature flags or both tag blocks 164. Using copy_vector for the two accumulators 440,
// both resets 509, the request 798, both default speeds 801. Sum positions with flock_move_point
// 491, four unit-scale displacements with scaled_difference3f 222, unrestricted wander through
// flock_add_direction 164. Use the returned neighbour point for the offset 791, the returned
// scaled centre 164. On the held positive path query with function_294240, unrestricted wander
// through that same add 5 or vector3f_add_scaled 387, four scaled differences 72, accumulator
// copies 537. NOT kept: one-caller path helper and order of the opening and request stores, held
// as a patch. At 5 the post-walk i load still trails k and j, and avoidance i precedes steering k.
// F632. On the positive path form, limited wander returning weight or updating total 590/65,
// both modes together 417, including the query 438. Start steering and speed from the member
// or the forward axis 491/466. Measure all four offsets with one subtraction and normalization
// helper 211 on the original, 60 on the path form. Include the neighbour lookup 484, use the
// returned origin throughout 751. Return position change from the avoidance query and weighted
// add 38, also update the position 488, include the resets 433. At 38 the post-update reloads
// and both previous dots agree, but steering i reloads last after the walk and the first
// current dot loads i separately. On the original / path form, sum with point_offset_along_vector
// 491/387, seed both accumulators from the default velocity 164/5, direction_scale for forward
// alone or both scales 164/5 each.
// On the path form, cone test alone 60, including measurement 70, with member lookup 494.
// Returning position change with the vector add or the query alone 459/461.
// With function_293d31 on the original / path form, the walk alone 212/485, all dots
// 483/487. At 5 the walk still reloads k, j, i and avoidance i still precedes steering k.
// NOT kept: one-caller helpers and order of the initial and request stores, held as a patch.
// AC778. On the positive path form, initializing nearest distance, speed, the three weights and
// weighted forward together gives 4 at 3716 bytes. After the walk k, i, j still load instead of
// i, k, j and after function_b75a0 avoidance i precedes steering k. Scale before speed and weights
// 18, between weights and speed 17. At 18 both reloads agree but the opening stores move.
// Direction and velocity together on the original / path form 428/491, clearing velocity as a
// block 791/781. On the path form, return speed or take vector inputs 74/466, return after the
// weights 73, read speed first before or after the weights 498/497, speed output 61, returning
// speed with flock_add_direction in the walk or throughout 76/76. Chain two or three weight
// clears 5/5, with speed returned 73/73. Include the lower bound, all weights or velocity
// as well 50/60/510, both outputs first 67. Weights with heading or speed alone 49/61, also
// initialize both neighbour vectors 60, return speed after weights and scale 53. Original /
// path with function_206096 for forward 520/585, function_206095 for the position sum 491/387.
// Zero steering before speed then add forward with vector3f_add_scaled or function_294240 5/61,
// aggregate zero with the former 490. Initial weight returned inside the scale with nearest
// distance, without it or with speed bounds alone 61/61/5. Return the scaled direction with or
// without nearest distance 749/749. NOT kept: one-caller helpers and store order, held as patches.
// AC786. A distinct centre weight from the remaining budget fixes both
// reload groups at 161. With the budget named as well 209, an extra byte
// in the neighbour multiply. NOT kept: three gained, held as a patch.
// On the opening / positive path / grouped start forms, reading the
// forward weight before speed 190/95/38. Scale after both neighbour weights
// but before the speed floor on the path / grouped forms 9/8, after
// speed before all three clears in the grouped start 11.
// Initialize each direction with its own weight on the opening / path
// forms 167/8. Share weighted addition and the total between alignment,
// steering and the clamp 382/414, leave alignment separate 382.
// Accumulate positions with real_point3d_set 471/218.
// Separate centre weight on the path / grouped forms with the budget
// named 485/485, directly 5/5, named with one neighbour view 5/5.
// These exchange steering k and avoidance strength after the update.
// Return the running total from function_294b56 164/5/4. At 4 the walk
// reloads k,i,j instead of i,k,j and avoidance i precedes steering k
// after function_b75a0. Also take the individual weight by value
// 592/518. One strength for path and waypoint in the path / grouped
// forms 119/118, with a distinct centre weight 104.
// Horizontal dot_product2d plus the vertical product at both resets
// 174, also in the cone 694, stepwise 631, cone and resets on the path
// form 317.
// Group the resets and flight correction after the position update
// 387/42/41, include the update with the grouped start 465.
// NOT kept: one-caller helpers, order of initial and request stores,
// clamp interface and shared weight. Held as patches.
// M3 lane 1 r255 (reduced-image screens): F632's held positive-path form (existing 0x294240 adds, a one-caller path
// helper, the accumulators copied from the zeroed velocity, the request's speed vector stored first) re-measured at 5
// (3716 B); its five left are the steering vector's reload order after the walk (ours k, j, i: the allocator numbers
// those three pieces k < j < i and reloads go out in ascending number; retail i, k, j) and, after 0xb75a0, avoidance i
// ahead of steering k. On that form: a forced-ranking search of six scheduler decisions best 4; the steering vector's
// scaled initialisation at each of the other 16 places among the opening declarations 9 to 54 (the held place is the
// best); the avoidance arms swapped (`if (!(strength > 0)) { ... } else`) 84 (3720 B); the wander add with the steering
// vector as the first operand 5 (same code). Body unchanged.
// M3 lane 15 r241 (reduced-image screens, control 164 at 3716 B, +0x14c): the nearest point declared ahead of the
// nearest distance 164 (same code); the speed vector's three zero stores chained 166 (3716 B); the speed floor as
// `if (local_18 >= local_12)` 291 (3712 B); the flying reset chained (`local_6.k = local_19.k = 0.0f`) 166 (3716 B); the
// hold threshold named where it is computed, then tested 318 (3705 B). Body unchanged.
// M3 lane 1 r260 (fast screen, control 164 at 3716 B, +0x14c). Left: the opening's initialiser order, the steering
// vector's reload after the walk (ours k, j, i; retail i, k, j), the reset code's previous-dot i term at both sites
// (retail multiplies from memory where ours loads first: a one-row shift for about 140 rows) and the request's four
// stores. The previous dot through the existing `dot3f_kij` 171, both dots 468 (3712 B), the previous dot through
// `basis_dot_xzy` 465 (3712 B); `local_13` declared ahead of `local_10` 162 (+0x192), with `local_15` ahead of both 160
// (+0x43d: the whole opening matches; a declaration move of 4 points, lead only), with `local_15` after the second
// neighbour vector 164; the 160 form with the previous dot written direction-first 381 (3712 B), with both direction
// locals declared first 381, with the path direction declared first 160 (same code). Body unchanged at 164.
// M3 lane 16 r286 (fast screens listing 0x293b30, 0x293d30, 0x294050, 0x295600, 0x11c380 and 0x293130, all MATCH each
// run; control 164 at 3716 B, +0x14c, aligned 25). Left: the opening's copy and store order, the previous-direction
// dot's i term at both reset sites, the scaled centre's y and z loads, the request's last forward store. The reset
// helper with the zero point's address named once 463 (3716 B, aligned 30: the second site's previous dot then
// multiplies from memory as retail, but the first site's current dot loads its i first and the walk's alignment i
// term flips; one more symbol a site, the dead-local count effect again); the reset value passed as a third parameter
// 463 (the same code); the centroid sum reached through one vector pointer in the walk and at the scale 493 (3726 B);
// the object's forward through one pointer at its three uses 573 (3708 B); the wander strength accumulated with `+=`
// 164 (same code). Body unchanged.
// M3 lane 1 r263 (fast screens with 0x293d30, 0x294050 and 0x295600, all MATCH; control 164 at 3716 B, +0x14c). At
// both reset sites the previous vector's i term loads that vector first and multiplies by the direction where retail
// multiplies the direction in place. Forms: the reset as a per-vector inline helper called for both wander vectors
// 164 (same code), that helper taking the direction first 388 (3711 B, first +0x96); the previous vector through a
// named pointer in the reset helper 387 (first +0x96); the speed vector zeroed ahead of the steering scale 170; the request's speed vector copied
// ahead of its forward 160 (the request's stores then retail's; a statement order, lead only); that with the count
// and the alignment sum declared ahead of the nearest distance (lane 1 r260's opening) 156 (first +0x43d; left: the
// steering reload after the walk, both reset sites' previous i term and the shift after it, the scaled centre's early
// y and z loads). Body unchanged.
// M3 lane 1 r264 (fast screens with 0x293d30, 0x294050 and 0x295600, all MATCH; control 164 at 3716 B, +0x14c). The
// first reset site's previous dot is the one that shifts the ~150 rows after it (retail multiplies the direction's i
// in place). Forms: the avoidance strength declared ahead of its direction 164; the 0xb75a0 flag declared after the
// avoidance pair 164; the path strength declared ahead of its direction 164; the nearest fallback tested as
// `local_10 < 3.402823466e38f` 164; the centre strength as `local_33 * local_1->field_5c` 164 (the same code each).
// Body unchanged.
// M3 lane 5 r346 (fast screens with 0x293d30, 0x294050 and 0x295600, all MATCH; control 164 at 3716 B). Re-measured
// leads: the request's speed vector stored ahead of its forward 160; that with the neighbour count and the alignment
// sum declared ahead of the nearest distance 156 (first +0x43d); the declarations alone 160. Forms on the 156 text:
// the wander arm's strength total set ahead of its direction add 158; the flying reset's two k zeros in the other
// order 158; the avoidance flag initialised with the strengths at the top 715 (3730 B, +0x96); the centroid sum
// ahead of the neighbour's weight 594 (3711 B, +0x96); the +0x50 cosine through cosf 156 (the same code); the idle
// arm's forward fetch ahead of its speed reset 271 (3712 B, +0x96); the moving flag set ahead of the zero-length test
// 749 (3743 B, +0x65); the request's forward stored after the up call 169; the waypoint reach test with its arms
// swapped (`if (!(local_38 > local_37))` first) 204 (3717 B, +0x96); the flying reset ahead of the speed's i store
// 164. Body unchanged.
// AC792. Both resets still load previous.i separately. Pair j and k through dot_product2d
// before adding i at the resets 399, in the cone alone 506, in both 412. At 412 the
// two previous projections agree but both current projections change, 3706 bytes.
// With dot_product2d_stepwise at the resets or throughout 386/444.
// Inline member reset with dot3f or the j-k pair 769/769, two extra calls.
// Default point copied with memcpy 164, with the paired reset products 448.
// Separate centre weight with paired resets 516, with the member reset 766.
// Reading bit 4 through s_biped_movement::flags keeps 164 and the same instructions.
// F662. Both resets load previous.i separately. Retail multiplies XMM3 and XMM1 by the
// member at +0x28. Indexing the two directions 164, looping over them by index 219
// or by pointer 531. The k and j subtotal through shape_dot at both resets or also
// in the cone 164/164. With function_293d31 at the resets, incoming axis 389
// fixes the first previous product, stored axis 463 fixes the second.
// Path addition through function_294240 164. Both projected inputs added through
// vector3f_add_scaled 385, also using the stored-axis dot 463.
// Collect positions with function_28f998 491, take the mean with function_28f9e1
// 408, both 416, including copy_point_28f8d0 416. Scale a separate point
// 489. Wander sum through function_28f521 164, also scale with function_28f500 177.
// Point sum with direct reciprocal 415, with separate centre weight 488.
// Using vector3f_add_scaled for the two projected inputs with point sum, mean or
// both 491/408/416. Sum and mean with separate centre weight 413.
// Reuse direction and strength for the two corrections 737, direction alone
// 515, strength alone 470. Update the total at each positive reset
// by pointer 381 or as the return value 436. Neighbour repulsion through
// function_294240 211, both neighbour sums through vector3f_add_scaled 212.
// On the point sum with direct reciprocal, separate centre weight 412,
// neighbour repulsion 424, scaled neighbour sums 415, projected sums
// 415 or shared outputs 770. At 412 both reload groups, first reset
// and centre agree, but forward.i and the second previous.i cost five extra bytes.
// Separate neighbour scales and sums 680, repulsion alone scaled in place
// with function_28f500 then added by function_28f521 633. On 412, both sums
// through function_294240 389 or separate scales and sums 696.
// The former recovers forward.i but reloads k, j, i. With function_293d31 on
// 412, stored or incoming axis 485/416.
// On 389 with function_293d31, stored or incoming axis 463/394.
// The stored axis leaves the extra load in the first reset instead of the second.
// With function_294240 for both projected contributions as well 389,
// or throughout 389.
// M3 lane 13 r260 (reduced-image screens with 0x293b30, 0x293d30 and 0x294050 MATCH each run; control 164). NOT
// kept: everything here is on the 5 form of the earlier rounds (one-caller helper and statement order). Forward
// scale written per component in the order i,j,k 67; i,k,j 69; j,i,k 69; j,k,i 71; k,i,j 69; k,j,i 69; the first two
// ahead of the resets 67 and 69. Scale through the helper ahead of the resets 18, two resets swapped 7, the speed
// zeros ahead of the scale 14, the scale after the speed read 11, after the first zero weight 10, after the second
// 9, after all three with the speed read last 17, after two weights with the speed read and the last weight behind
// it 21, the speed read after the first weight 5 or after all three 5, the scale ahead of the nearest distance 32.
// Steering declared ahead of the speed 5, copied from forward and scaled in place 774 (3727 B), copied first 778
// (3727 B), initialised by the scale 750 (3735 B), written out after the weights 67. The centre weight in its own
// local 485 (3720 B), the resulting speed in its own local 497 (3720 B): retail's frame has neither. The path
// strength summed ahead of the direction 38. The height damping as a plain difference, the speed floor, the wander
// limit and the sum of the speed ramp in other spellings 5 each; the arrival scale as a ternary 28, with the other
// ternaries 28, those with the scale after the speed read 41. Reading: retail reloads steering's i, k, j after the
// walk, the 5 form k, j, i. The reloads go out in the order their split values were numbered, so retail numbers two
// of the three components before the resulting speed and the reused weight are split; no plain form found does that
// without moving the scale. Body unchanged at 164.
// @retail 0x294380
void function_294380(long arg_0, long arg_1)
{
    s_294380 *local_0 = &((s_294380 *)g_51ecb4->data)[arg_0 & 0xffff];
    s_294382 *local_1 = &((s_294383 *)g_4e0350)->field_354[local_0->field_2];
    s_slot_object_view *local_2 = object_get(arg_1);
    s_294384 *local_3 = (s_294384 *)flock_object_get_member((s_flock_object *)local_2);
    if (local_2->parent_index != NONE || !local_3) return;
    point3f local_4;
    real local_5 = 0.0f;
    /* arg_1 reread from its stack slot: keeps arg_0 arriving in eax, as retail */
    function_b9dd0(arg_1, &local_4);
    vector3f local_6 = *g_4687a4;
    bool local_7 = !TEST_FIELD_BIT((((s_biped_movement const *)
        (g_4e3b44[local_2->tag_index & 0xffff].bytes + 0xd4))->flags >> 4) & 1);
    real local_8 = local_1->field_34 * 0.5f;
    point3f local_9 = *g_468788;
    real local_10 = 3.402823466e38f;
    point3f local_11;
    real local_12 = local_1->field_54;
    short local_15 = 0;
    vector3f local_13 = *g_4687a4;
    vector3f local_14 = *g_4687a4;
    real local_16 = 0.0f;
    real local_17 = 0.0f;
    real local_18 = 0.0f;
    vector3f local_19;
    vector3f_scale(&local_2->forward, local_1->field_3c, &local_19);
    local_6.i = 0.0f;
    local_6.j = 0.0f;
    local_6.k = 0.0f;
    if (local_1->field_34 > 0.0f)
    {
        s_flock_member_iterator local_20;
        local_20.next_object_index = local_0->field_4;
        local_20.object_index = NONE;
        s_flock_object *local_21;
        while ((local_21 = function_2937a1(&local_20)) != NULL)
        {
            s_slot_object_view *local_22 = (s_slot_object_view *)local_21;
            if (local_22 != local_2)
            {
                point3f local_24;
                function_b9dd0(local_20.object_index, &local_24);
                vector3f local_25;
                vector3d_from_points3d(&local_4, &local_24, &local_25);
                real local_26 = function_30bf0(&local_25);
                if (dot3f(&local_25, &local_2->forward) > (real)cos(local_1->field_50))
                {
                    if (local_1->field_34 > local_26 && local_26 > 0.0f)
                    {
                        real local_27 = 1.0f / (local_26 * local_26);
                        real local_28 = local_1->field_40 * local_27;
                        flock_add_direction(&local_13, &local_22->forward, local_28);
                        local_16 += local_28;
                        if (local_1->field_38 * local_1->field_38 > local_26 * local_26)
                        {
                            real local_29 = (local_27 - 1.0f / (local_1->field_38 * local_1->field_38)) * local_1->field_44;
                            flock_add_direction(&local_14, &local_25, -local_29);
                            local_17 += local_29;
                        }
                        local_9.x += local_24.x;
                        local_9.y += local_24.y;
                        local_9.z += local_24.z;
                        local_15++;
                    }
                    else if (local_10 > local_26)
                    {
                        local_10 = local_26;
                        local_11 = local_24;
                    }
                }
            }
        }
    }
    vector3f wander_direction;
    function_295600(&local_3->field_18, local_7, local_1->field_74,
        local_1->field_78, local_1->field_7c, &wander_direction);
    if (local_7)
    {
        real wander_strength = function_30bf0(&wander_direction);
        if (wander_strength > 0.0f)
        {
            if (wander_strength > 3.0f) wander_strength = 3.0f;
            function_30bf0(&wander_direction);
            flock_add_direction(&local_19, &wander_direction, wander_strength);
            local_5 = wander_strength;
        }
    }
    else
    {
        vector3f_add(&wander_direction, &local_19, &local_19);
    }
    bool local_32 = false;
    vector3f avoid_direction;
    real avoid_strength;
    function_293d30((s_scenario_flock *)local_1, &local_4, &avoid_strength, &avoid_direction, local_7, &local_32);
    flock_add_direction(&local_19, &avoid_direction, avoid_strength);
    local_5 += avoid_strength;
    if (local_32) function_b75a0(arg_1, &local_4, NULL, NULL, NULL, false);
    if (avoid_strength > 0.0f) function_2949aa(local_3, &avoid_direction);
    else if (!local_7) local_19.k -= local_2->forward.k * local_1->field_48;
    vector3f path_direction;
    real path_strength = 0.0f;
    function_294050((s_294050 *)local_0, (s_294051 *)local_1,
        &local_4, &path_direction, &path_strength, &local_18);
    if (path_strength > 0.0f)
    {
        flock_add_direction(&local_19, &path_direction, path_strength);
        local_5 += path_strength;
        function_2949aa(local_3, &path_direction);
    }
    if (local_15 > 0)
    {
        if (local_5 < 3.0f)
        {
            function_294b56(&local_19, &local_14, &local_5, &local_17);
            if (local_5 < 3.0f)
            {
                function_294b56(&local_19, &local_13, &local_5, &local_16);
                if (local_5 < 3.0f)
                {
                    real local_33 = 3.0f - local_5;
                    local_16 = local_1->field_5c * local_33;
                    real local_34 = 1.0f / local_15;
                    point3f local_40;
                    vector3f_scale((vector3f *)&local_9, local_34, (vector3f *)&local_40);
                    vector3f centre_offset;
                    vector3d_from_points3d(&local_4, &local_40, &centre_offset);
                    real local_35 = function_30bf0(&centre_offset);
                    if (local_35 > local_1->field_60)
                    {
                        if (local_1->field_64 > local_35)
                            local_16 *= (local_35 - local_1->field_60) / (local_1->field_64 - local_1->field_60);
                        function_294b56(&local_19, &centre_offset, &local_5, &local_16);
                    }
                    if (local_35 > local_1->field_34) local_12 = local_1->field_58;
                    else if (local_35 > local_8)
                        local_12 += (local_1->field_58 - local_12) * (local_35 - local_8) / (local_1->field_34 - local_8);
                }
            }
        }
    }
    else if (3.402823466e38f > local_10)
    {
        vector3f nearest_offset;
        vector3d_from_points3d(&local_4, &local_11, &nearest_offset);
        function_30bf0(&nearest_offset);
        flock_add_direction(&local_19, &nearest_offset, local_1->field_5c);
        local_12 = local_1->field_58;
    }
    else local_12 = local_1->field_54;
    if (local_3->field_4 >= 0 && local_3->field_4 < local_1->field_14)
    {
        s_294381 *local_36 = &local_1->field_18[local_3->field_4];
        vector3f target_offset;
        vector3d_from_points3d(&local_4, &local_36->field_0, &target_offset);
        real local_37 = function_30bf0(&target_offset);
        if (local_37 > 0.0f)
        {
            real local_38 = 1.0f;
            if (local_36->field_c > 0.0f) local_38 = local_36->field_c;
            if (local_38 > local_37) local_3->field_c = true;
            else
            {
                real target_strength = local_1->field_4c;
                if (local_5 < 3.0f) function_294b56(&local_19, &target_offset, &local_5, &target_strength);
            }
        }
    }
    if (!(local_12 > local_18)) local_12 = local_18;
    local_6.i = local_12;
    if (local_7) { local_6.k = 0.0f; local_19.k = 0.0f; }
    if (local_3->field_d ? local_5 >= local_1->field_68 * 0.7f : local_5 >= local_1->field_68)
    {
        if (function_30bf0(&local_19) == 0.0f) function_b9fc0(arg_1, &local_19, NULL);
        local_3->field_d = true;
    }
    else
    {
        local_6 = *g_4687a4;
        object_get_forward(arg_1, &local_19);
        local_3->field_d = false;
    }
    s_orientation_request_118f90 local_39;
    function_118f90(&local_39);
    local_39.forward = local_19;
    *(vector3f *)local_39.unknown0c = local_6;
    function_11d090(&local_19, &local_39.up);
    function_118fe0(arg_1, true);
    *(s_orientation_request_118f90 *)((byte *)object_get(arg_1) + 0x13c) = local_39;
}
