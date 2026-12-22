#include "unknown_11c920.h"
#include "unknown_1cec30.h"
#include "unknown_1da540.h"
#include "object_tag_definitions.h"
#include <float.h>
#include <math.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

#define MAX(a, b) ((a) > (b) ? (a) : (b))

struct s_havok_object_type_header
{
 byte unknown00[3];
 byte type;
 byte unknown04[8];
};
struct s_damage_owner
{
 long player_index;
 long object_index;
 short team;
 short unknown0a;
};
struct s_collision_object_view
{
 long definition_index;
 byte unknown04[0xc2 - 0x04];
 short owner_team;
 long owner_player_index;
 long owner_object_index;
 byte unknowncc[0x10a - 0xcc];
 word : 2;
 word immune_to_collision_damage : 1;
 word : 13;
};
struct s_collision_model_view
{
 byte unknown00[0x60];
 long material_count;
};
struct s_collision_force_entry
{
 point3f position;
 long target_object_index;
 real impulse;
 vector3f direction;
 long source_object_index;
 real speed_b;
 real speed_a;
};
bool havok_component_any_rigid_body_active(s_havok_component *arg_0);
bool function_1c58a0();
bool function_e58e0(long arg_0);
bool havok_component_unknown10_recent(s_havok_component const *arg_0);
bool function_1da550(long arg_0, long arg_1, s_collision_damage_entry *arg_2);
void __stdcall object_get_damage_owner(long arg_0, s_damage_owner *arg_1);
bool function_1da6d0(long arg_0, long arg_1, point3f const *arg_2, real arg_3, real arg_4, real arg_5);
bool function_1da9e0(long arg_0, point3f const *arg_1, real arg_2, real arg_3,
 real arg_4, bool arg_5, long arg_6);
struct s_type_1e6529;
void function_184060(long arg_0, long arg_1, s_type_1e6529 *arg_2, long arg_3);

typedef void *(__fastcall *constructor_proc)(void *);
void __stdcall vector_constructor_iterator(void *arg_0, unsigned arg_1, int arg_2, constructor_proc arg_3);

PRIVATE __forceinline real havok_rigid_body_clamped_mass(hkRigidBody *body)
{
 return MAX(1.0f, body->m_motion->getMass());
}
real magnitude3d(vector3f const *v);
PRIVATE inline bool collision_damage_recent_inlined(s_havok_component const *component)
{
 long game_time = g_510c54->game_time;
 real seconds = g_510c54->field_2_3 * 0.35f;
 long ticks;
 __asm
 {
  fld seconds
  fistp ticks
 }
 return game_time - component->unknown10 < ticks;
}
PRIVATE inline bool valid_index_u16(long index)
{
 if ((dword)index < 16)
  return true;
 return false;
}
PRIVATE inline real contact_effective_impulse(s_havok_component const *component,
 s_havok_component_element48 const *contact, real total_mass)
{
 real impulse = contact->impulse;
 return havok_rigid_body_clamped_mass(havok_component_rigid_body_get(contact->rigid_body_index_a, component)) *
  (1.0f / total_mass) * impulse;
}
PRIVATE inline bool object_definition_is_damageable(s_object_definition const *definition)
{
 if ((definition->flags & (1 << 5)) == 0)
  return true;
 return false;
}

// Earlier 976 (was 986): BLOCKED-BY 0x20670 until r197: the full build expands the compiler's array-constructor helper for
// the 16 damage entries into an in-line loop where retail calls 0x20670 (`push 0x1da540; push 0x10; push 0x94`);
// the reduced image keeps the call (985, 3660 bytes). Beyond it: retail's frame is 4 bytes smaller, its zero register
// is EBX (ours EBP) and the entry count's zero is stored after the array is built (ours at entry). Round 158 (m3 lane
// 14, fast, with 0x20670 0xd66d0 0xe58e0 0x184060 0x1c58a0 0x1cfdf0 0x1d1c10 0x1da550 0x1da6d0 0x1da9e0 listed):
// `long local_7 = 0;` declared after the entry array 951 (lead: a declaration moved later); with local_8 there too
// 951; the mass total assigned after its declaration 985; the object flag as `!(local_5[2] & 0x20)` 985; the inverse
// mass computed once 1063.
// M3 lane 6 r248 (H2M_FAST with the same ten callees, control 985 at 3660 B; plain control 1088): the entry count's
// zero declared beside the second count, before it 951, after it 951 (plain 1072 at 3677 B: a declaration moved later,
// so match-only, and the function cannot match while the iterator expands), both counts after the entry array 951,
// after the object flag 951, just before the contact loop 1066. On the 951 forms the reduced image still differs
// from the first instruction: frame 0xc60 against 0xc5c, the zero in EBP (retail EBX) and the component pointer's
// home at the frame's bottom (retail 0xc above it). Body unchanged.
// M3 lane 5 r253 (fast screen, control 985 at 3660 B; plain 1088). Read from the register allocator: the zero takes EBP,
// its own first-pass preference, because EBX carries 4600 of last-register penalties from four locals; retail's zero is
// in EBX. Forms: the final damage loop through a named entry pointer 1004 (3657 B); the final link loop through a named
// link pointer 985 (same code); the link record filled through a named pointer 999; all three 992; the object flag
// computed after the speed magnitude 983 (a statement order, two points); the flag tested at its use with no local
// 1054 (3676 B). Still BLOCKED-BY 0x20670. Body unchanged.
// M3 lane 3 r321 (H2M_FAST with the same ten callees, control 985 at 3660 B, aligned 633 rows; plain 1088). Read on
// the reduced image, where the iterator call stays: retail tests both entry counts unsigned (`cmp [count], 0x10; jae`
// at 0x1d9b80 and 0x1d9bda) yet bounds its two final loops signed (`test edi, edi; jle`), so the counts are signed and
// the bound is an unsigned one; and retail keeps the contact index and both counts in memory with nothing strength
// reduced (`imul esi, esi, 0x94` + `lea esi, [esp+esi+0x32c]` at the damage call, `imul eax, eax, 0x2c` for the link
// record, `lea ecx, [eax+eax*8]` for the contact, `inc dword ptr [count]`), where ours carries a stepped pointer for
// each of the three; ours also keeps the fixed-body flag in BL where retail has it in a stack byte and the per-contact
// flag in BL. Forms: both tests against the arrays' sizeof-based element counts 985 (the two `jae` appear, aligned
// 630; plain 1088, no gain, not kept); the counts declared unsigned with the final loops cast back 985 (same code); a
// dead pointer to each count 985 and the damage count stepped through a pointer in an inline step 985 (both same code:
// an address that does not escape changes nothing); the damage count stepped by the call's result (`count += f()`) 1009
// (3644 B): the entry pointer is then retail's multiply and the frame is retail's 0xc5c, but the step is `movzx; add`
// where retail has `test al, al; je; inc`; the contact index declared ahead of its loop 985 (same code); diagnostic,
// the contact index stepped by a value the compiler cannot fold: its offset is no longer carried and the frame is
// 0xc5c again, while both entry pointers stay stepped (1000), so each of the three is reduced on its own and retail
// has a cause for each or one that makes all three memory variables. Still BLOCKED-BY 0x20670. Body unchanged.
// M3 lane 5 r258 (fast screen with the same ten callees, control 985 at 3660 B; plain 1088): the fixed-body flag
// written directly (`local_19 == NULL || ...m_fixed || ...kind_code() == 6`) 1017 (3644 B); assigned from that test
// inside the `if` 997; the other-object flag written directly into its named bool (`local_18 == NONE || !TEST...`)
// 981 (3676 B, aligned rows 413 -> 316), plain 1069 at 3693 B, but with the test written in the `if` itself (no
// named bool) 986 (3660 B), so the gain needs the one-use bool: a lead kept only with a match; both direct forms
// 1012. The existing mass and keyframed members of the component are /Ob1 calls (retail expands both tests here).
// Body unchanged; still BLOCKED-BY 0x20670.
// The reduced image calls the constructor iterator, including with an empty array initializer (985). A damage
// output cursor recovers the 0xc5c frame but saves EDI first (1085); a link output cursor 1088; retaining
// the strongest contact by pointer 1001; the indexed rigid-body accessor 985; both late recency tests
// through the existing predicate 1059; shared squared length 985; the typed object header 985.
// The model field alone, both typed object tags, and removing the old flag view each give 985 in the reduced image.
// M3 lane GB r45 (fast control 985 at 3660 B, plain 1088 at 3677 B; 17 compiled fast trials + 2 plain checks, all 11 peers MATCH):
// body unchanged (still BLOCKED-BY 0x20670 expansion in the full build). New lead (held, not kept): declaring `bool local_23 = true;`
// ahead of `if (local_19)` alone drops fast 985 -> 947 (3692 B) and fixes the long-standing zero-register swap (EBX, as retail),
// spilling `local_21` to `[esp+0x13]` and putting `local_23` in BL; adding `real local_11 = 0.0f;` before the recent check (alone
// 973), `long local_7 = 0;` after the early returns beside `local_8`, `sizeof`-based unsigned bounds, and dropping the `(byte)` cast
// on `local_3[local_46].material_index` (fixing `movzx` to retail's `mov ecx, [esi+0x8c]`) reaches 902 fast at retail's exact
// 3691/3691 B (46/50 prologue insns and the entire first unrolled loop aligned), but only 1082 plain (3708 B, -6 under the bar)
// because the full build expands 0x20670 into an 8-insn loop that consumes ESI/EDI and shifts the rest of the body; without moving
// `local_7` it is 939 fast (3691 B) and 1097 plain. Also tried (fast): drop `(byte)` cast alone 986 (3659 B), `local_10` before
// definition 986, `local_10`+`local_11`+`local_7` early 942, 3-caller contact impulse helper by ptr 1067 / by val 985, cached inner
// loop count 985, `local_21 = true` with assign 997, `local_20 >= local_13` + swapped stores 998, `(mass / local_11) * impulse` on
// lead 904, post-increment on lead 905.
// M3 lane 15 r168 (plain checks only, as the fast image calls the iterator; the ten callees and 0x1da540 MATCH in
// each run; control 1088): the other object's flag (`local_23 = true`) declared ahead of the fixed-body test 1119
// (3725 B); the mass total's zero ahead of the recency test 1090; the material argument without its `(byte)` cast 1087
// (3676 B: retail reads the whole long, `mov ecx, [esi+0x8c]`; one point, a lead); the first two 1120, all three 1097
// (3708 B). Retail zeroes both entry counts side by side after the object lookup, keeps the damage count purely in
// memory (`inc dword ptr`) and forms each entry and contact address from its index each pass where ours steps
// pointers. Body unchanged.
// M3 lane 7 r252: why the full build expands the helper: the link takes the compiler's own copy of the array-constructor
// iterator from the first object in link order that needs one, src/main_menu.cpp (built /O1), and link-time code
// generation expands that copy here; the reduced image takes it from an /O2 object (src/unknown_1cafc0.cpp) and keeps the
// call. Adding a main_menu function (0x14741b) to the reduced image's list makes the fast screen take main_menu's copy and
// reproduce the plain count exactly (1087), so that list screens this function as the plain check does. Kept: the material
// argument passed whole (no `(byte)` cast; retail reads the dword, `mov ecx, [esi+0x8c]`) 1088 -> 1087 plain (986 fast).
// Forms: the three contact pointers const 986 fast (same code); both entry bounds as the arrays' element counts (unsigned)
// 1087 plain-equivalent (same code); the other object's flag declared ahead of the fixed-body test 1096 plain-equivalent
// (948 fast at retail's 3691 B: the lead stays behind the helper's expansion).
// M3 lane 7 r255 (fast screen with 0x14741b and the eight matched callees, which reproduces the plain 1087; aligned 866 /
// masked 864). Retail keeps the other object's flag as a local: `mov bl, 1` right after the fixed-body flag's `sete`,
// then `mov bl, [def+2]; shr bl, 5; not bl; and bl, 1` when there is another object, so main's flag is retail's shape.
// Forms: that flag written directly into its bool (`local_18 == NONE || ...`) 1087; the test written into the `if` with
// no flag 1086 (plain check 1086, masked 784; not kept: one point, and retail has the flag); on that, the fixed-body flag
// written directly 1115 (3740 B, masked 621), assigned from its test inside the `if` (`local_21 = m_fixed || kind == 6`)
// 1075 (3675 B; a flag form whose direct spelling scores 1115, so a lead only); the other component chosen by an `if`
// with a NULL initialiser 1087 (masked 789). Still BLOCKED-BY 0x20670 (the link's iterator copy). Body unchanged.
// M3 lane 11 r197: the block is lifted by calling the existing vector_constructor_iterator (0x20670) for the 16
// entries, as matched 0x221a70 and 0x2f3030 call it with the fastcall 0x31bc70; the entry constructor 0x1da540 is that
// fastcall function (retail pushes it as a plain pointer: `push 0x1da540; push 0x10; push 0x94`), 1087 -> 986 in the
// plain check, which now builds this function as the reduced image does (fast 986). Leads on it, all declaration moves
// (match-only): `bool local_23 = true;` ahead of `if (local_19)` 948 (3691 B); `long local_7 = 0;` beside `local_8` (retail
// zeroes both counts there) 952; both 911 (3691 B); those plus `real local_11 = 0.0f;` ahead of the speed 902 (3691 B:
// frame 0xc64 for retail's 0xc5c, so the homes and the xmm numbers still differ).
// M3 lane 16 r221 (fast with the same ten callees, all MATCH each run; control 986): kept, the damage-entry call folded
// into its block's condition (`if (flag && count < 16 && function_1da550(...)) ++count;` for a nested `if`) 986 -> 976
// (plain 976): NONE is no longer held in EAX, so the link block's tests and the search's NONE start are retail's
// immediates. Reading: retail strength-reduces every loop here except the main contact loop, whose contact index (`lea
// ecx, [eax+eax*8]`), damage count (`imul esi, esi, 0x94`, `inc dword ptr`) and link count (`imul eax, eax, 0x2c`) are
// formed from the index each pass; this build steps an offset or pointer for all three. Diagnostics (not kept): three
// extra conditional stores in the main loop body make this build form all three retail's way and the loop body is then
// retail's row for row up to register numbers (874-912 even with 48-80 bytes of added code); two such stores do not;
// three unconditional stores do not; three after or ahead of the loop do not; extra branches inside inlined helpers (an
// if/else mass inverse), a `MAX` ternary and if/else forms of register values do not; the three strongest-contact values
// as one local record do not. So retail's main loop carries about three more conditional blocks than this one at the
// loop-optimisation stage, gone from its final code. Forms: local_13's update as `MAX` under `if (local_21)` 986 (same
// code); the existing `havok_component_rigid_body_get` at all five fetches 986 (same code); on the 902 lead, the other
// component chosen by an `if` with a NULL initialiser 903 and that with the fixed-body flag set by an `if` 908; on the
// kept body, the entry early-return test as one condition 976 (same code); the second-object flag passed straight into
// 0x1da9e0 989; the link block's count bound nested 976; the inner search's two tests nested 976; the third loop's
// second search tests nested 976 (all the same code).
// M3 lane 11 r200 (fast screen, the eleven peers MATCH each run; control 976): not kept (declaration order is a
// match-only form; machine 3 review), `bool local_23 = true;` and
// `real local_11 = 0.0f;` declared earlier (ahead of `if (local_19)` and of the speed: constant initialisers moved
// earlier, nothing in between writes them) 976 -> 939 at retail's 3691 B (local_23 alone 948). Leads on it:
// `long local_7 = 0;` beside `local_8` (a move later, match-only) 902; dead index stores in three main-loop arms 939
// (same code: removed before the loop stage). The fixed-body flag as an if/else (`local_21 = m_fixed || kind == 6`
// in the arm, `true` in the else) 941: the third loop's unrolled search then takes retail's shape (a 180-row block
// stops being displaced; register-masked rows 547 -> 227) but the flag loses retail's `sete`; with the `sete`
// initialiser kept and the `||` assigned in the arm 938; that if/else on the 902 lead 904. The other object's flag as
// an if/else 954 (3659 B); as a conditional clear (`if (flags & 0x20) local_23 = false;`) 1007 (3645 B: retail's
// `shr/not/and` is not formed from a branch), with the object flag cleared the same way 1093; the fixed-body flag set
// by `if (!local_19)` 963 (3707 B); the definition and its flag after the speed 957. Allocator reading: 1.0f takes
// xmm3 at priority 233, and the zero, the reciprocal and local_20 follow at negative priorities (xmm5, xmm4, xmm6);
// retail has local_20 in xmm3, 1.0f in xmm4, the zero in xmm6 and the reciprocal in xmm7.
// M3 lane 12 r222 (fast with the same eleven peers, MATCH each run; control 976, aligned 499, masked 140). Reading: retail
// keeps the fixed-body flag in a stack byte (`sete byte ptr [esp+0x13]`, `mov byte ptr [esp+0x13], 1`, two reloads) and
// the other-object flag in BL; the main loop's blocks are otherwise the same as this build's. Forms: diagnostic, the
// fixed-body flag as the existing Havok boolean type (its char member set and tested) 976 (same code: the object is
// enregistered); both entry bounds as `sizeof(array) / sizeof(array[0])` 976 (retail's `jae`, aligned 497); the damage
// bound alone that way 976, the link bound alone 976; the impulse threshold as `!(local_20 < 0.001f)` 932 (positional
// only: `movss; comiss; ja` where retail has `comiss; jb`, aligned 499, masked 142); the fixed-body flag assigned from
// its test inside the `if` 990. Body unchanged.
// M3 lane 4 r299 (fast screen with the same eleven peers, MATCH each run; control 976). Diagnostics (reverted at once):
// the fixed-body flag volatile 988 (3675 B: its home becomes retail's stack byte at +0x13, but all three main-loop
// indices stay stepped); the flag set through a pointer by an inline helper 976 (same code: the address folds); the
// flag set through a `bool &` bound to it 933 (positional only: aligned rows 831 -> 834, reductions unchanged). So
// keeping the flag in memory is not what leaves retail's loop unreduced. Forms: the other component chosen by an
// if/else 976; the strongest-contact update with its two tests nested 976; the contact pointer const 976 (all the
// same code); the update's tests in the other order 978; the other component's ternary on `== NONE` 976. Body
// unchanged.
// M3 lane 6 r281 (fast with the same eleven peers, MATCH each run; control 976, aligned 831, masked 578). The main loop's
// branch kinds and counts are retail's (67 jumps each side but for retail's two `jae`), so the gap is the strength
// reduction alone. Forms: the contact's fields read through `data[local_16]` at each use with no contact pointer 981
// (3691 B; the offset is still stepped); the existing 0x1cfdf0 called at the two late recency tests 1040 (3579 B: both
// stay calls; retail expands those two and calls the first two); that with `inline` on 0x1cfdf0's definition 1027
// (3739 B, all four expanded, and matched 0x1da6d0 drops to 162); the other object's flag computed ahead of the
// fixed-body block 954 (3691 B: a statement order, match-only; retail sets the flag's `true` ahead of the fixed test
// but extracts the bit after it); the rigid body read through the component at both uses 994 (3675 B). Diagnostics,
// reverted at once: the damage count's address held in a volatile pointer 1087 (the damage pointer is still stepped),
// both counts 1081, the contact index 975 (the contact address is then formed from the index as retail), so the
// counts' memory homes are not what stops the reduction. Retail forms the mass total's reciprocal once per loop (three
// divides), so one named reciprocal would not be its shape. Body unchanged.
// M3 lane 11 r208 (fast screen with the same eleven peers, MATCH each run; control 976 at 3659 B, aligned 831,
// register-and-stack-masked 578). Body unchanged. Finding: what leaves retail's main loop unreduced is the loop's count
// of conditional blocks at the loop stage, and a condition held as a value counts there where the same test written
// into the `if` does not. Measured with ruler branches in the loop body (`if (local_18 == 77) function_1c58a0();`):
// three distinct ones stop all three reductions, two do not, three on one constant merge into one and do not, three new
// constants and locals with no branch do not; conditional calls and conditional stores to a local count alike. One
// named condition (`bool x = a && b && c; if (x)`) or one bool-returning inline helper used as the condition (three
// returns, or one `&&` return) plus two ruler branches also stops them, and each compiles to the plain test's code when
// alone, so earlier "same code" forms may still have moved the count. A nested `if`, a `MAX` ternary and the fixed-body
// test's `||` held as a value do not count. So retail's loop holds about three more conditions as values (named bools
// or small bool helpers) than this body, with no trace in its final code.
// Diagnostics on that (reverted; one-use locals): the strongest-contact, link and damage conditions each as a named
// bool 1033 at 3627 B, but masked 201: both entry addresses are formed by `imul`, the damage count steps by `inc dword
// ptr` and the loop is retail's row for row. Any one or two of the three 976 (same code); the fixed-body test named
// with any two of them 976 (same code).
// Leads built on the three named conditions, all match-only forms (one-use locals, declarations moved, statement
// order), so nothing is kept without a byte match. (a) With the three earlier declaration leads (`bool local_23 =
// true;` ahead of `if (local_19)`, `real local_11 = 0.0f;` ahead of the speed, `long local_7 = 0;` beside `local_8`)
// and both bounds as the arrays' element counts: 790 (3675 B, aligned 700, masked 168). (b) On that, the contact's
// impulse read into a named local ahead of the mass expression in all three contact loops (retail loads it right after
// the rigid-body index, `movsx eax, byte ptr [esi+0x45]; movss xmm2, [esi+0x38]`, and its unrolled searches walk +0x45
// with the impulse at -0xd): 831 positional, but retail's exact 3691 B and frame 0xc5c, first difference at +0x56,
// aligned 290, masked 74; with the index named too 834 (masked 78). A three-caller by-value helper for the product is
// the plain expression's code (the argument is substituted); a by-value accessor for the impulse 745 on (a) (masked
// 427: the load stays late) and 984 on main. (c) On (b), the object definition looked up ahead of the speed and the
// damageable flag after it (definition, speed, counts, flag, mass total): 807, aligned 260, masked 39, the function top
// then retail's but for the stack homes and the definition's store (retail sinks it below the two count stores); flag
// ahead of the counts 807 (masked 41), mass total ahead of the speed 807 (masked 45), speed ahead of the definition 834
// (masked 73), counts first 807 (masked 39).
// Left on the 807 form: retail keeps local_20 in xmm3 (the mass ternary writes it directly; this build computes in xmm0
// and copies to xmm7, with 1.0f in xmm3) and adds the recency bonus in place (`addss xmm3, [ebp+0x14]`; this build
// loads the field and stores the sum back); retail compares the damage count in memory and reloads it for the multiply;
// the homes of the counts, flags, definition, speed and mass total differ; a few schedule rows at the tail. The operand
// ranks at the reassociation sort put the field load (0x1c008) ahead of every named local (0x101c0-0x102c0), so
// retail's in-place adds are a register outcome, not a term order. Forms on the 807 lead: the bonus field through a
// by-value accessor at its five reads 815 (masked 49; on main 976, same code); the product as three statements 807
// (masked 38), as two 807, as `mass / total * impulse` 807 (same code).
// Other forms on main: the damage entries and their count as one record (array, then count) 990 (3641 B: frame 0xc5c,
// `inc dword ptr` on the count and the entry address by `imul`, but the record sits below the link array and aligned
// rises to 944); count first in that record 968 (aligned 945, positional only and a grouping record: not kept); the
// keyframed test through an (index, component) inline helper 996 (3675 B, the body pointer is read again); the
// fixed-or-keyframed test as a three-return inline helper 976 (same code); the impulse named in the three loops without
// the conditions 1068 (3675 B, masked 179).
// M3 lane 15 r191 (fast screen with the same eleven peers, MATCH each run; control 976 at 3659 B, aligned 832), aimed at
// round 208's finding with conditions held as values that are not one-use locals. `local_18 != NONE` named once for
// its two uses in the main loop 991 (3675 B, aligned 824); the damageable flag (definition bit 5 clear) through one
// file-level inline helper for this object and the other object 1085 (3675 B, aligned 850); the 0.001 threshold
// through one file-level inline helper for the link block's test and the tail's test 930 (3659 B, aligned 834:
// positional only, as round 222's 932: the compare is unchanged, two float temporaries swap in two mass expressions
// and one padding row goes; not kept); the three together 1066 (retail's 3691 B, aligned 842); the other object's flag
// through a two-return inline helper (`NONE` gives true) 974 (aligned 837; two points, one caller, not kept). All
// three main-loop reductions stay in every one: a twice-used bool and a single-compare helper do not count at the
// loop stage as round 208's one-use `a && b && c` bools do. Body unchanged.
// M3 lane GA r67 (fast screens with the same eleven peers, all MATCH each run; control 976 at 3659 B, aligned 822,
// masked 853; 20 real trials, body unchanged). New structural finding: multi-return / `&&` inline helpers stop all
// three main-loop strength reductions without one-use `bool` locals (`valid_index_16` + `havok_component_try_get` +
// `object_is_damageable` + 3-caller `contact_effective_impulse`: 1055 at 3659 B, aligned 588, masked 141; `valid_index_16`
// alone 1013, masked 471; `i >= 0 && i < 16` inline 990; with 3-caller impulse helper 1083; with try_get 985; with
// immovable helper 1009; nested ifs + range bounds 978 at 3691 B; 3-caller impulse helper alone 1068, aligned 459,
// masked 175; impulse-arg-first 3-caller helper 976; two multi-return predicates on main 989). On round 208's held
// lead (3691/3691 B, frame 0xc5c): 3-caller `contact_effective_impulse` 807 (aligned 216, masked 38); sequential
// multiply-assign for `local_20` 778 (3691 B, aligned 217, masked 39; inside the 3-caller helper 868 at 3723 B);
// splitting the damage-count condition out of `cond_d` 807 (masked 38; with sequential `local_20` 807, masked 37; with
// if/else mass clamp into `local_20` 807, masked 37); `local_20` declared before the loop 807; named bonus local 840
// (3675 B); `valid_index_16` replacing `cond_d` and `cond_l` 838 (3707 B, aligned 225, masked 49: emits signed `jl`/`jge`
// instead of `jae`); three multi-return inline predicates replacing all three `cond_*` bools 837 (3707 B, aligned 225,
// masked 48).
// M3 lane GA r70 (fast screens with the same eleven peers, all MATCH each run; control 976 at 3659 B, al 988, mk 788;
// 22 real trials, body unchanged). New structural finding (leads, NOT kept: one-caller helpers / positional only):
// replacing GA r67's signed `valid_index_16` with an unsigned 2-return `(dword)i < 16` helper (`valid_index_u16`, 2
// sites) alongside 2-site `havok_component_try_get`, 3-site `contact_effective_impulse`, and 2-site 2-return
// `above_threshold` stops all three main-loop strength reductions (`imul=2`) while preserving BOTH retail `jae` bounds
// (`jae=2`, no one-use `bool` locals): 956 on main's declaration order (3659 B, mk 351), and 818 with retail's
// declaration order (exact 3691/3691 B, exact 0xc5c frame, +0x56, al 685, mk 79; sequential `local_20` multiply-assign
// 818, mk 78; `local_6` ahead of `local_10` 837, mk 109; nested damage `if` 837; pointer-arg `valid_index_u16` 857;
// signed `i >= 0 && i < 16` 2-return helper 1028, loses `jae`). Direct `/ local_11` instead of `* (1.0f / local_11)`
// gives 930 on main (positional only: 1074 vs 1075 insns, al 988 unchanged, mk 786, not kept) and identical 956/818 on
// the helper forms; direct `>= 0 && < 16` bounds 990 (with `/ local_11` 989; 3-site div helper + direct bounds 1520 at
// 3147 B, not inlined); `getMass()` if/else + `/ local_11` 971; `valid_index_u16` + `try_get` + impulse without
// `above_threshold` 1069 (still reduces); adding 2-return `object_is_damageable_def` 956 (same code). Copying `local_20`
// into a `link_impulse` local beside `local_26 = local_13` grows the frame by 4 B (`0xc60`/`0xc64`, 987 on main, 857 at
// 3707 B on the 818 lead, same with nested `if`/ptr-u16/seq20/`< 1.0f`) and does not flip `xmm3`/`xmm4`, confirming
// retail mutates `local_20` in place.
// M3 lane 7 r272 (fast screens with the same ten peers, MATCH each run; control 976 at 3659 B, aligned 831). Forms:
// the three contact products and the mass total through the component's existing mass getter (0x1d0bb0) 2461 (2299 B:
// the getter's file is built /Ob1, so it stays a call where retail expands it); the other body's keyframed test
// through the component's existing keyframed member 983 (aligned 855). Flag shapes for the fixed-body flag and the
// other object's flag (a flag set by a test: kept only with a match): the fixed-body flag started true and cleared
// when the body is neither fixed nor keyframed 971 (3627 B, aligned 704); the other object's flag set in an else arm
// instead of its initializer 966 (aligned 833); the fixed-body flag started false, set true in a no-component arm and
// by the test in the else arm 895 (3659 B, aligned 838: positional, the reductions stay); that with the other flag's
// else arm 897; the first with it 1000 (aligned 702); the 895 form with the keyframed member 999. Its direct forms do
// not hold the gain: the flag assigned in both arms of an if/else 980 (3643 B, aligned 867), one `||` expression over
// the other body 1006 (3643 B, retail's 1073 instructions, aligned 722). All keep the three stepped pointers (no
// `imul`) and frame 0xc60. Body unchanged.
// M3 lane 2 r195 (fast screen with the same eleven peers, MATCH each run; control 976 at 3659 B, masked aligned 536
// equal rows). Forms: the damage-entry call taking the object index kept at entry 963 (3659 B, positional only: 523
// equal rows, and retail reads the component's field at the call, `mov eax, [ebp+8]`; not kept); the strongest-link
// test with the impulse compare ahead of the NONE test 978; the entry-count bound ahead of the contact bit 976 (same
// code); the link-count bound ahead of the 0.001 threshold 975; the link count post-incremented in the last field
// store 976 (same code). All three main-loop reductions stay. Body unchanged.
// Earlier 885 (was 976, 3659/3691 B, 1000/1073 masked-matched): multi-return/inline helpers (`valid_index_u16`, `havok_component_try_get`,
// `contact_effective_impulse` reading `impulse` first, `above_threshold`, `object_definition_is_damageable`, `magnitude3d`,
// `collision_damage_recent_inlined`, `MAX`, typed object/model/contact views, and direct `other_immovable` assignment) stop
// all three main-loop strength reductions (`imul=2`), recover both retail `jae` bounds, and fix the prologue zero register (`ebx`).
// Remaining diffs: frame `0xc58` vs `0xc5c` and declaration-order / `local_21` spill (`[esp+0x13]` vs `bl`).
// score 684 (was 822): copy_vector for the force direction, 3675/3691 bytes.
// Added retail point3f const *position parameter to 0x1da6d0 (sole caller here; 0x1da6d0 stays MATCH;
// reproduces retail 0x1da487..0x1da48d best_object_contact_index transfer and uses force_entries[i].position); remaining diffs:
// frame 0xc58 vs 0xc5c, other_immovable in bl vs [esp+0x13], effective_impulse in xmm4 vs xmm3 (1.0f in xmm3 vs xmm4),
// addss operand order at Sites 2/4, and top declaration order.
// Earlier 849 (was 885): M3 lane GD r26 (37 fast trials + plain check, all 11 callees MATCH). Kept: removed unnecessary
// `havok_component_try_get` (writing the contact ternary directly and testing `other_component_index != NONE` before
// `havok_component_get`, eliminating the spurious post-get NULL branch and matching 19 insns at 0x1d9f90..0x1d9fc6,
// 885 -> 850) and removed unnecessary `above_threshold` (writing `>=` directly, fixing `object_speed` x87 sum order,
// 850 -> 849, 3643/3691 B, al 1040, mk 132, imul=2). Remaining diffs: frame 0xc58 vs 0xc5c, `other_immovable` in `bl`
// vs `[esp+0x13]`, `effective_impulse` in `xmm4`/`xmm7` vs `xmm3` (`1.0f` in `xmm3` vs `xmm4`), `damage_entry_count`
// loaded before `cmp`, `addss` operand order at both `unknown14` pair updates, and top declaration order. Also tried
// (fast, on 885/850/held): `if (m_fixed || kind == 6) other_immovable = true;` alone 935 (+ `other_comp_if` 997);
// `add_component_impulse_bonus` ptr helper 997; `real bonus = component->unknown14` 873 (loads once vs retail's twice);
// `sqrt(length_sq3f)` both/other 850/850; `/ total_mass` 850; `if` for contact `other_component` 894; sequential `*=`
// for `effective_impulse` in helper 889 / main site 850 (mk 136); dropping `object_definition_is_damageable` (alone
// 850, with `above_threshold` 960, imul=0) or `valid_index_u16` (960, imul=0); nested damage `if` 850; `force_entries`
// element ptr 915; `applied_other_force` `if` 850. Held match-only lead (declaration moves): `other_immovable` `if` +
// `other_damageable = true` ahead of `if (other_component)` 880 (exact 3691 B, fr 0xc5c, `[esp+0x13]` x5, mk 98), +
// retail top order (`damage_entry_count`/`force_entry_count` before `object`, `definition`, `object_speed`,
// `object_damageable`, `total_mass`) 815 (3691 B, fr 0xc5c, +0x56, mk 64; + main-site sequential `*=` 815, mk 62;
// `real bonus` 842; `valid_index_u16` by ref/ptr 815; direct `(dword)` bound 815; double-nested damage `if` 815;
// `applied_other_force` `if` 833).
// M3 lane GA r90 (fast screen with all 11 matched callees; control 849 at 3643/3691 B, +0x2, al 410, mk 113; 39
// compiled untried trials across 4 batches, all 11/11 callees MATCH). Held match-only lead (declaration order +
// `other_immovable` `if` + `other_damageable = true` ahead of `if (other_component)` + `force_entries` right after the
// two zeroed counts + main-site sequential `*=`): 807 at exact 3691/3691 B, fr 0xc5c, +0x56, al 287, mk 40 (matching
// 220/231 opening insns; with `contact_effective_impulse` helper 807, al 285, mk 41). Findings on 807 and 849: renaming
// non-address-taken 4-byte locals (ascending/descending/original `local_N`) gives identical 849/807 (spill slots follow
// global allocation, not local names); `effective_impulse` is spilled to `[esp+0x4c]` and post-pass cached in `xmm7`
// (writing back to `[esp+0x4c]` at Site 2), whereas retail globally colors both Loop 1 `effective_impulse` and Loop 3
// `inv_total_mass` into `xmm3` (pushing `1.0f` to `xmm4`, `best_contact_impulse` to `xmm5`, `0.0f` to `xmm6`, Loop 1
// `inv_total_mass` to `xmm7`). On 807: `if (effective_impulse >= max_fixed_impulse)` (and/nested) or swapped
// `MAX(effective_impulse, max_fixed_impulse)` 783 (mk 39, positional: `comiss; jb` vs retail's `movss; comiss; ja`; on
// 849 843, mk 424); `/ total_mass` at main site 773 (mk 62) / all 3 sites 807 (mk 41); `MAX(getMass(), 1.0f)` 1008;
// `if/else` mass into `effective_impulse` 807 (all 3 sites 868; on 849 849); `real min_mass = 1.0f` 815 (mk 51, flips
// `object_speed` x87 sum order; on 849 850); `a = a + b`, `a = b + a`, value/ptr/ref/late-defined/byte-offset/recent-pair
// helpers all keep `[reg+0x14]` left of locals at Sites 2 and 4 (807, mk 40; struct diagnostic 807, mk 51); `valid_index_u16`
// late-defined / nested `if` / ptr-count helper all keep `mov eax, [esp+0x40]; cmp eax, 0x10` (807, mk 40; direct
// `(dword)damage_entry_count < 16` 887, imul=0); nested `force_entries`/`best_object_index` 807 (on 849 849); explicit
// `j*j+k*k+i*i` for `other_speed` 807; counts below `object_damageable` 807 (al 293, mk 46). Body unchanged.
// M3 lane 12 r240 (5 fast trials with all 11 callees MATCH; control 849 at 3643/3691 B, +0x2): `other_damageable` as
// one `other_object_index == NONE || ...` expression with the lookup inline 849 (other block order, same score); the
// search loop's object test as a `continue` ahead of the impulse compare 849 (same code); the tail damage loop through
// an element pointer 852 (3641 B); the last tail loop through an element pointer 850 (entry scheduling moves);
// the 0x1da6d0 result flag as a `?:` with `false` 850. Retail's extra frame cell shows as one store of
// `best_object_contact_index` into a cell no later instruction reads, just before the first 0x1da6d0 call; ours has no
// such store. Body unchanged.
// M3 lane GD r32 (22 compiled fast trials across 2 batches + 1 plain confirmation, all 11 callees MATCH every run;
// control 849 at 3643/3691 B, +0x2, fr=0xc58, ins=1069/1073, al=265, mk=106): Kept: added retail `point3f const *position`
// parameter to `0x1da6d0` (sole caller here; `0x1da6d0` stays MATCH), passing `&component->unknown88.data[best_object_contact_index].position`
// at Call 1 and `&force_entries[force_i].position` at Call 2 -> 849 -> 822 (-27, plain-confirmed; 3659/3691 B, fr=0xc58,
// ins=1071/1073, al=246, mk=105; reproduces retail's `0x1da487..0x1da48d` dead load+store of `best_object_contact_index`).
// Other slot trials for `position`: arg 1 (after `object_index`) 822 (3659 B), last 824 (3657 B); `long contact_index` 849.
// Untried trials on 849: `__forceinline` on all 4 helpers 849, plain `inline` `havok_rigid_body_clamped_mass` 849, nested
// `best_object_index` `if` 849, `!(max_fixed_impulse > effective_impulse)` 849, nested tail immune check 849, `< 1.0f`
// mass ternary 849 (same code each); swapped `best_contact` decl order 852; `CONTACT_EFF_IMP` macro 904 (`fr=0xc54`);
// `contact_mass_ratio` helper 906 (`fr=0xc54`); `if`/`else if` `other_immovable` 999; per-loop `inv_total_mass` 1066;
// 1-caller `object_index_is_damageable` 738 (positional only: al 274, mk 114; with 2 callers 1028; + `position` 701, al 253,
// mk 113; not kept). On GA r90's held 807 declaration-order lead + `position`: arg 2/arg 1/last/before-impulse
// 799/799/797/798 (`fr=0xc5c, al=167, mk=51, 3692-3695 B`); + `contact_effective_impulse` helper 847; + `object_index_is_damageable`
// 1025 (with `position` 1009). Kept at 822.
// M3 lane GC r30 (20 untried fast trials across 2 batches with all 11 callees 0x20670/0xd66d0/0xe58e0/0x184060/
// 0x1c58a0/0x1cfdf0/0x1d1c10/0x1da540/0x1da550/0x1da6d0/0x1da9e0 MATCH each run; control 822 at 3659/3691 B, +0x2,
// fr=0xc58, ins=1071/1073; body unchanged): swapping `(speed_b, speed_a)` on `0x1da6d0` (sole caller here; `0x1da6d0`
// stays MATCH) fixes both call sites' `xmm0`-before-`xmm1` setup order to `820` (`3659 B, al=197, mk=67`; same `820`
// with `other_object_index` first, or `(object_index, position, speed_b, speed_a, other_object_index, impulse)`, or
// `(object_index, speed_b, speed_a, position, other_object_index, impulse)`; `821` with `position` after speeds/other;
// NOT kept: -2 under keep bar); signed-range `valid_index_u16` (`index >= 0 && index < 16`) as `if` `893` (with
// `0x1da6d0` swap `893`), as single `return` `894`, direct without helper `1495` (`3148 B`, re-enables strength
// reduction); `contact_effective_impulse` reading `contact->impulse` directly `881`; `other_immovable` `if`-only on
// HEAD `978`; inline `collision_object_header_get`/`collision_object_tag_get` helpers `822` (`al=198, mk=67`). On the
// match-only declaration-order lead (`fr=0xc5c`) + `0x1da6d0` speed swap: + inline hdr/tag helpers `780` (`3695 B,
// +0x2e, al=133, mk=28`), + signed `valid_index_u16` `764` (`3711 B, mk=37`), keeping `contact_effective_impulse`
// `827` (`mk=29`) and with counts before `object_damageable` `826` (`3707 B, +0x2e, al=132, mk=27`, 0 masked diffs
// across the first 292 insns; `seq *=` `793`, `mk=29`; diagnostic 40/80 dead locals `826`, `mk=27`).
// M3 lane 15 r207 (fast screen with all eleven callees, MATCH each run; control 822 at 3659/3691 B, +0x2): the recent
// block's two sums in the other order (effective impulse first) 822 (same code); the tail's two sums in the other order
// (object impulse first) 824; the strongest-link search's three locals declared index, impulse, adjusted 822 (same
// code); `other_immovable` as `m_fixed ? true : kind == 6` 886 (3660 B); `force_entry_count` declared beside
// `damage_entry_count` at the top 822 (same code). Body unchanged.
// M3 lane 4 r319 (fast screen with 0x1da6d0, 0x1da9e0, 0x1da550 and 0x14741b, all MATCH; control 822). Allocator
// reading: the force block's copy of the other object's index takes EBX at a negative priority only because EBX is
// still free there; retail gives EBX to the search loop's contact pointer and EBP to its hoisted count-minus-3 bound
// and reads the index from its stack home at each compare. Forms: the search compare against the outer contact's
// field 946 (3707 B); the force entry's target read from the contact's field (a second read of the same value) 922
// at retail's 3691 B and retail's 0xc5c frame (first difference +0x29; a lead, kept only with a match); the force
// test on the contact's field 963; the index read from the contact at every use, no local, 946 (3675 B); the
// damageable helper as one `return` expression 954 (922 with the stack below). On the 922 lead: the damage count
// declared beside the force count 884 (+0x2b); with the mass total's zero ahead of the speed 877; the speed ahead of
// the definition lookup 880 (the x87 loads and the definition chain then interleave as retail's do); definition,
// speed, damageable 853 (the entry block is retail's but for store order and slots); both counts ahead of the
// object lookup, then definition, speed, damageable 851 (the entry block matches but for slot offsets; first
// register difference the mass loop's count in ESI against EDI); that with retail's immovable `if` and the early
// damageable `true` 854 (3707 B, frame 0xc60). Body unchanged.
// M3 lane GA r102 (fast screen with all 11 matched callees, MATCH each run; control 822 at 3659/3691 B, +0x2,
// fr=0xc58, ins=1071/1073, al=414, mk=148; 23 compiled untried trials across 2 batches; body unchanged): swapping
// `other_speed` magnitude sum to `j*j + k*k + i*i` 822 (same code; with `0x1da6d0` `(speed_b, speed_a)` swap 820, -2
// under keep bar); nested `valid_index_u16` `(dword)` check 822; `force_entry` struct local copied into
// `force_entries[force_entry_count]` 867 (`3691 B, fr=0xc84`; with `0x1da6d0` swap 866); `force_entries[force_entry_count++]`
// element ptr 898; tail `unknown14` sum order swapped 824; Loop 3 inner `if` order swapped 846; Loop 3 local decl order
// swapped 825; `havok_rigid_body_clamped_mass` `const real one = 1.0f` 823; `contact_effective_impulse` as `(mass / total)
// * impulse` 908; `object_definition_is_damageable` bit-5 shift 954 (`imul=0`); tail force loop element ptr 823; dropping
// `valid_index_u16` on damage-only 953 or force-only 953 (`imul=0`, proving all three multi-return helpers are needed to
// stop main-loop strength reduction); swapping `other_immovable` `if` + `other_damageable` 897 (`3707 B, +0x29, fr=0xc5c,
// al=301, mk=93, ins=1078/1073`, snapping the 236-insn inner search loop to retail's `EBX`/`EBP`/`[esp+0x18]` with only
// 5 extra insns from `effective_impulse` spill across `0x1cfdf0` + `damage_entry_count` reload before `cmp`); nested
// `best_object_index` / force-guard / tail-immune checks all 822; tail `model` ptr local 823; `applied_other_force` `if`
// 835 (`3645 B`; with `0x1da6d0` swap 836); final damage loop element ptr 834 (`3646 B`). Note: retail's call setup to
// `0x1da9e0` (`0x1da4ab..0x1da4b1`) loads `xmm0` ahead of `xmm1` (same swapped speed order as `0x1da6d0`), untouched
// because `0x1da9e0` is outside this lane's ownership.
// M3 lane GB r102 (28 untried fast trials across 3 batches with all 11 matched callees MATCH each run; control 822 at
// 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=498, mk=67; body unchanged): `0x1da6d0` param order with `position`
// before `object_index` and `(speed_b, speed_a)` swapped (`(pos, obj, oth, sb, sa, imp)`, `(oth, pos, obj, sb, sa, imp)`,
// `(pos, oth, obj, sb, sa, imp)`) drops to `818` (`3659 B, al=485, mk=69`, `0x1da6d0` MATCH; `-4` under keep bar, NOT
// kept); other `0x1da6d0` orders with `other_object_index` or `position` last `820..822` (`3657-3658 B`);
// `other_component` declared before `other_object_index` `720` (`3659 B, al=500, mk=70`, positional/statement-order only,
// NOT kept: retail loads `other_object_index` before `je 0x1d9a48`); direct `(dword)damage_entry_count < 16` + 2-return
// `contact_has_damage_flag` `822` (`im=2`, same code, still reloads `eax` before `cmp`), + 2-return `rigid_body_is_immovable`
// `953` (`im=0`, `cmp10=2` only because strength reduction drops the second read); split `damage_entries` ptr `823`;
// template ref `valid_index_arr` `938` (stays a call); inline `real_max`, `rigid_bodies[0]` `operator[]`, force-block
// decl order `(imp, idx, adj)`, `__forceinline contact_effective_impulse`, and named velocity ptrs all tie `822`;
// `contact_effective_impulse` in-place `*=` `900`, `inv_mass` local first `908`, by `contact_index` `1523` (leaves a call,
// `im=0`, `1f=xmm4`); `clamped_mass` `motion` local `846`; diagnostic separate bonus locals `823`, non-const bonus getter
// `823`, diagnostic `max_impulses[2]` array `822` (none flips Site 2/4 `addss` order). On the match-only `fr=0xc5c` lead
// + `0x1da6d0` `position`-first swap: `848` (`3707 B, +0x2e, al=348, mk=25`, `847` with `other_object_index` last; by
// `contact_index` `1431`).
// M3 lane GB r106 (19 untried fast trials across 2 batches with all 11 matched callees MATCH except by-value position
// on 0x1da6d0; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=566, mk=105; body unchanged): separate
// `adjusted_effective_impulse` local in the impulse block `872` (`3675 B, +0x29, fr=0xc5c`), + retail `other_immovable`
// `if` and early `other_damageable` `898` (`3707 B, fr=0xc60, al=409, mk=80`, `sete [esp+0x13]` and snaps the 236-insn
// inner search loop; + `other_component` `if` `956` at `fr=0xc6c`); `other_component` `if` alone `866`; 7-use
// `force_entry` pointer `891`; `slot_handler.h` `real_to_long` in `collision_damage_recent_inlined` `823`; `inline` /
// `__forceinline` `component_total_mass` `2809`/`2378` (`1947`/`2379 B`, stays out of line under `/Ob1`); cached
// Loop 2/3 contact counts `833`; `component->object_index` as `source_object_index` `1051` (`3691 B, fr=0xc54`);
// 2-param `valid_index_u16(index, 16)` `823`; 2-site `object_view_definition` / `body0_speed` helpers tie `822`,
// `object_view_get` `823`; inline `j*j+k*k+i*i` for `other_speed` `817` (`al=561, mk=103`, -5 under keep bar and
// hand-written `magnitude3d`, not kept); adding unused `vector3f const *direction` to `0x1da6d0` (`0x1da6d0` stays
// MATCH) with `contact->normal` at Call 1 `807` (`3675 B, ins=1075, mk=114`, +pos/dir/speed swap `808`, not kept:
// emits 3 spurious dead contact-address insns at Call 1 absent from retail), with `g_4687a4` `822` (same code);
// by-value `point3f position` on `0x1da6d0` `1035` (`0x1da6d0` DIFF).
// M3 lane GD r49 (23 compiled untried fast trials across 3 batches with all 11 matched callees MATCH each run; control
// 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=246, mk=105; body unchanged): dropping `search_contact` in
// Loop 2's inner search `769` (`3659 B`, `al=284`, `mk=119`, NOT kept: positional only, breaks `object_speed`'s x87 sum
// order and swaps `edi`/`ebp` away from retail; on the `fr=0xc5c` lead `863` at `al=233`, `mk=75`); dropping
// `entry_contact` in Loop 3 `817` (`3663 B`, `al=294`, `mk=119`); dropping both `818` (`3663 B`, `al=314`, `mk=118`);
// dropping `/Ob1` (`// @flags /O2 /arch:SSE /Gr`) alone ties `822` (same code; on `fr=0xc5c` ties `855`), and calling
// `havok_component_unknown10_recent` at Sites 3 & 4 without `/Ob1` keeps all 4 sites out of line (`982`, `3595 B`,
// `ins=1057/1073`, since `0x1cfdf0` lives in `/Ob1` `src/unknown_1cec30.cpp`); precomputed `inv_total_mass` passed to
// `contact_effective_impulse` `1045` (`3643 B`, `fr=0xc54`); `__forceinline contact_effective_impulse` by
// `contact_index` `888` (`3679 B`, `ins=1078`); copied velocity local for `other_speed` `822` (`3675 B`, `al=268`,
// `mk=126`), for both speeds `1076` (`3707 B`); dropping `impact_position` copy `855` (`3627 B`, `ins=1063`, confirming
// retail copies `impact_position` ahead of `0x1da6d0`); `object_definition_is_damageable` 2-return `TEST_FIELD_BIT`
// `823` (`al=250`, `mk=109`); `owner_team` stored first `825`; separate temps for Site 4 `addss` `823`; `real const &`
// bonus getter `822`; `valid_index_u16(long const &)`, struct-layout `force_entries` store order, Loop 1
// `havok_component_rigid_body_get`, `.bytes` tag lookups, direct `other_component->rigid_bodies.data[...].rigid_body`,
// and 2-site `damage_entry_at` all tie `822` (same code). On the match-only `fr=0xc5c` lead: `valid_index_u16(long
// const &)` + `TEST_FIELD_BIT` `855` (`3707 B`, `+0x2e`, `al=186`, `mk=68`).
// M3 lane GB r111 (14 compiled untried fast trials with all 11 matched callees 0x20670, 0xd66d0, 0xe58e0, 0x184060,
// 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0 and 0x1da9e0 MATCH and 0 caveats each run; control 822
// at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=243, mk=94; body unchanged): `if (effective_impulse > max_fixed_impulse)`,
// `>=`, and reversed ternary all 814 (`3659 B, al=264, mk=100`; NOT kept: emits `comiss reg, [esp+0x24]; jbe` instead
// of retail's `movss xmm0, [esp+0x24]; comiss xmm0, xmm3; ja` and worsens `al`/`mk`); `contact_effective_impulse` with
// `/ total_mass * impulse`, `(1.0f / total_mass) * ...`, or `impulse * ...`, Loop 0 `rigid_bodies[body_index]`, and
// nested `<` `best_object_index` all tie 822 (same code); Loop 3 reversed outer `&&` 822 (`al=248, mk=98`);
// `havok_rigid_body_clamped_mass` as `if/return` (`1.0f >` / `> 1.0f`) 900/913 (`3707/3659 B`); `other_immovable`
// `false` + `if/else` 1081 (`3643 B`) and `true` + negated clear 1079 (`3691 B, fr=0xc64`); Site 2 `real bonus` local
// 855 (`3659 B, fr=0xc54`). Body unchanged at 822.
// M3 lane GA r117 (14 compiled untried fast trials with all 11 matched callees 0x20670, 0xd66d0, 0xe58e0, 0x184060,
// 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0 and 0x1da9e0 MATCH and 0 caveats each run; control 822
// at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, st=246, mk=105; body unchanged): `valid_index_u16(dword)`, all three
// `rigid_bodies` sites via `operator[]`, `contact_effective_impulse(contact, component, total_mass)` with non-const
// `component`, dropping `object_headers` local, three separate early-return `if`s, and nested `if (model_tag_index !=
// NONE) if (material_count > 0)` all tie 822 (same code); `damage_entry` element pointer inside nested `if`, 3-site
// `collision_object_get` helper, and cached Loop-0 `body_count` all 823 (`st=250, mk=109`); combined `if (other_immovable
// && effective_impulse > max_fixed_impulse)` 808 (`3659 B, st=254, mk=111`, NOT kept: emits non-retail `comiss; jbe`
// instead of retail's `movss; comiss; ja` and worsens `st`/`mk`); Loop-1 `best_contact_*` declared after
// `havok_component_unknown10_recent` 827 (`st=249, mk=108`); `applied_other_force` declared before `impact_position`
// 835 (`3645 B, ins=1067`); Loop-3 `best_*` declared after `collision_damage_recent_inlined` 851 (`ins=1072, st=489,
// mk=123`); retail `other_immovable` `if` paired with `other_damageable` ternary 979 (`3659 B, ins=1070, st=497,
// mk=120`). Body unchanged at 822.
// M3 lane 15 r210 (reduced-image screens with the same eleven callees MATCH each run; control 822 at 3659 B, aligned
// 349, masked 119 by this lane's counter): one, two, three and five unused longs after the entry count 823 each (no
// numbering phase within reach); the model tag index read again through the object's definition instead of the
// `definition` local 972 (3675 B), with the damageable test also reading it in its call (no `definition` local) 972;
// the damage test's two impulse terms swapped 826; the immunity bit tested ahead of the impulse terms 881. Body
// unchanged.
// M3 lane GC r55 (14 compiled untried fast trials with all 11 matched callees 0x20670, 0xd66d0, 0xe58e0, 0x184060,
// 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0 and 0x1da9e0 MATCH and 0 caveats each run; control 822
// at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, im=2, al=246, mk=105; body unchanged): reversing `valid_index_u16`
// (`(dword)index >= 16 -> false`) `953` (`3675 B, fr=0xc64, im=0`, re-enables main-loop strength reduction; paired with
// reversed `object_definition_is_damageable` `953`, `im=0`); `template <long N>` `valid_index_u16` `1024` (`3740 B,
// fr=0xc60, im=0`, also re-enables strength reduction); reversed `object_definition_is_damageable` alone, Loop-0
// `havok_component_rigid_body_get`, post-increment on all six loops, splitting the force guard into two nested `if`s,
// and nesting the tail contact guard all tie `822` (identical code); an inline damage-append helper taking `long *count`
// `822` (`al=256, mk=111`); macro `#define` for clamped mass `901` (`3691 B, im=2, al=365, mk=125`); naming `mass` (or
// `mass` and `ratio = mass / total_mass`) after `impulse` in `contact_effective_impulse` `900` (`3707 B, im=2`);
// De Morgan tail impulse test `854` (`3659 B, al=254, mk=113`); outer-scope `s_damage_owner` `823` (`3659 B`). Body
// unchanged at 822.
// M3 lane 1 r228 (fast with the same eleven callees, MATCH each run; control 822 at 3659 B). Body unchanged. The held
// declaration-order lead rebuilt on today's body (the damage count's zero after the constructor, then the force count
// and its array, the object, the definition, the speed, the damageable flag, the mass total and the recent test; the
// immovable flag set by an `if` with the other flag's `true` ahead of it): 825 at 3707 B, frame 0xc5c, first
// difference +0x2e, the top through the mass loop retail's but for three stack homes; with the damageable flag ahead
// of the speed 852. What separates that lead from retail, each measured:
// (1) XMM colours, one ranking. Retail has the contact's effective impulse in xmm3, 1.0f in xmm4, the search's best
// impulse in xmm5, the zero in xmm6, the main loop's reciprocal in xmm7 and the third loop's reciprocals in xmm3. This
// build colours 1.0f first (priority 169: +722 for its 47 references, -553 for 86 blocks it crosses unread) and the
// impulse last (-390: +76 for its ten blocks, -466 for the 46 search-loop blocks it crosses unread). A diagnostic
// compile with that one ranking reversed gives every one of retail's XMM registers and retail's exact 3691 B (735);
// raising the impulse two steps (to -51) gives 823 and lowering 1.0f two steps (to 39) 825, so the gap is the whole
// 559 points, not a tie.
// (2) The four recency-bonus adds. Retail adds the field to the local in place (`addss xmm1, [ebp+0x14]`, `addss
// xmm3, [ebp+0x14]`, and the same pair at the tail) where this build loads the field and adds the local. The field's
// operand rank at those four sums is set by the count of expression nodes ahead of its first read (the speed's bonus
// at the function top), not by anything in the loops: two more live integer operators anywhere from the component
// lookup to that first read (diagnostic: an unrelated `(x >> 3) & 5` kept live to the end) rank the field below the
// locals and all four adds are then retail's (seen in the image); one or three more do not, the same operators after
// the first read move only the first add, and operators inside the main loop move none. Spellings that add no counted
// node (rank read, same ranks as the lead): `!= 0` on the type-mask test, `<= 0` on the contact count, the body
// array's `[]` for the first body, two-caller accessors for the speed (by component, by body pointer, by body
// reference) and for the definition. Unused initialised locals do not move it: 1 to 32 ahead of the component 836
// (the first speed's squares change order), 48 to 160 825 (the lead's code), 176 to 256 1114; 1 to 7 ahead of the
// tail block 836. So retail's top holds two more operators (mod 4) than this one that leave no code.
// (3) The damage count's bound: retail compares the count in memory and loads it again for the entry address; this
// build loads it once into EAX for both. That one extra scratch step is what rotates the argument registers of the
// last three calls (retail EAX/ECX/EDX where this build has ECX/EDX/EAX).
// (4) The second speed's squares are summed in the other order (retail `fld st(1); fmul st(2); fld st(3); fmul
// st(4)`), and six 4-byte homes differ: retail orders them speed, force count, contact index, definition,
// reciprocal, impulse; the lead contact index, impulse, definition, speed, reciprocal, force count.
// Also on the lead: redundant float parentheses on the mass sum, one to three pairs, 825 (same code); live operators
// ahead of the main loop but after the first read 880 (one or two) and 863 (three or four), diagnostics.
// M3 lane 12 r248 (fast screens with the same eleven callees, MATCH each run; control 822 at 3659/3691 B, aligned 206
// with stack offsets masked). Element pointers named where an entry is used several times: the tail damage loop's
// entry 834 (3646 B, aligned 209); the tail force loop's entry 823 (3659 B, aligned 209); both 834 (3646 B); the new
// force entry in the contact loop (seven member stores) 891 (3659 B, aligned 210); all three 905 (3647 B). Body unchanged.
// M3 lane 4 r325 (fast screens with the same eleven callees, MATCH each run; control 822 at 3659/3691 B, aligned 779
// of retail's 1073 by this lane's counter, which masks addresses only). The other object's damageable test as one
// `||` expression with no object or tag locals 822 (aligned 778); the best-object index, then the object impulse,
// then the fixed impulse declared in that order 823 (aligned 778); the immovable flag started `true` ahead of the
// component test 932 (3643 B); the other object's index read after the effective impulse instead of first in the
// loop 739 (3659 B) but aligned 765 (positional only: one more instruction moves every later pair, and a moved
// declaration is kept only with a match); the force guard's impulse threshold as `0.001f <= impulse` 822 (same code).
// Body unchanged.
// M3 lane 16 r257 (fast screens with 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540,
// 0x1da550, 0x1da6d0 and 0x1da9e0, all MATCH each run; control 822 at 3659/3691 B, +0x2). The type test's mask as
// `(1 << 0)` 822; `bool other_damageable = true;` declared right after the fixed-body flag's test, ahead of the MAX
// update (retail's `mov bl, 1` place) 866 (3691/3691 B); the impulse helper reading the contact's impulse in its return
// expression with no local 881 (3675 B); the fixed maximum as `if (other_immovable && effective_impulse >
// max_fixed_impulse) max_fixed_impulse = effective_impulse;` 808 and `MAX(effective_impulse, max_fixed_impulse)` 814,
// both positional only (retail loads the maximum and compares, `movss; comiss; ja`, as main's MAX does; these compare
// the impulse against memory and run one instruction shorter, so later rows realign); the fixed-contact block's two bonus adds
// impulse first 822; the best-object test as `max_object_impulse < effective_impulse` 822; the immovable flag
// initialised `!other_component` 822; the empty-contact test as `!size` 822. Body unchanged.
// M3 lane 6 r312 (H2M_FAST with 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540,
// 0x1da550, 0x1da6d0 and 0x1da9e0, all MATCH each run; control 822 at 3659/3691 B, aligned 256, register-masked 115).
// Statement order at the top (match-only, declaration moves): both entry counts zeroed together after the damage
// records' constructor (none ahead of the early returns) 789 (aligned 255); that with the speed computed ahead of the
// object's damageable flag 776 (aligned 234); that with the mass total's zero beside them, ahead of the speed bonus,
// 757 (aligned 219, masked 78); that with the listed immovable-flag form (the flag started from the null test, the
// other object's damageable flag declared true ahead of `if (other_component)`, the flag set to true under the fixed
// or keyframed test) 825 at 3707/3691 B but aligned 150, register-masked 34, frame 0xc5c and the first 230 rows retail's
// (held as a patch). Left on it: the 1.0f constant, the reciprocal, the impulse and the running maximum in a rotated
// XMM order (ours xmm3/xmm5/xmm7/xmm4, retail xmm4/xmm7/xmm3/xmm5); the impulse, the contact index and the force count
// in permuted homes; both bonus adds with the field loaded first; the damage count compared in a register; the
// other speed's x87 stack order; the two tail calls' argument schedule. On that form the speed bonus read through a
// file-local inline accessor at all six sites 825 (aligned 152: the adds still load the field first). Body unchanged.
// M3 lane 15 r218 (H2M_FAST with 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540,
// 0x1da550, 0x1da6d0 and 0x1da9e0, all MATCH each run; control 822 at 3659/3691 B, +0x2, aligned 350). Retail keeps
// the other body's immovable flag in a stack byte (`sete [esp+0x13]`, then `mov byte [esp+0x13], 1` on the fixed and
// keyframed paths) and the damageable flag in BL; ours has them the other way round. Forms: the other component
// fetched by an `if` after a NULL initialiser instead of the conditional 866; the immovable flag set to true by an
// `if` on the fixed-or-keyframed test (retail's shape, a flag set inside a test) 978 alone on main's body; the
// collision-immunity bit read straight from its bitfield, without TEST_FIELD_BIT, 849; the mass loop's rigid body in a
// named local 822 (same code); the object-type test joined with the object test in one `&&` early return 822 (same
// code). Body unchanged.
// M3 lane 16 r264 (H2M_FAST with the same eleven callees, MATCH each run; control 822 at 3659 B). On the held
// declaration-order lead (counts zeroed after the constructor, speed ahead of the damageable flag, mass total beside
// them, the immovable flag set by an `if` with the other flag's `true` ahead of it: 825 at 3707 B, aligned 167,
// register-masked 34, the four causes lane 1 r228 lists): the damage records built by a real default constructor
// (0x1da540 as the record's constructor, the array declared plainly, no explicit iterator call) 825 (the same code,
// the iterator call still lands on 0x20670); the object index read from the component at every use, no local, 1036
// (3691 B, masked 94); only the force entry's source index read from the component 1024 (masked 80); the type test
// through an inline type getter returning `long` 825 (same code); the force block's impulse as its own copy beside
// the fixed copy (impulse first, bonus added to both copies) 833 (masked 62). Body unchanged.
// M3 lane 2 r225 (H2M_FAST with 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540,
// 0x1da550, 0x1da6d0 and 0x1da9e0, all MATCH each run; control 822 at 3659/3691 B). Reading: retail's contact loop
// starts the immovable flag from the null test (a `sete` into its byte cell), sets the damageable flag true (`mov bl,
// 1`) before the component test, and stores 1 into the immovable flag only on the fixed-or-keyframed path, one
// rigid-body lookup serving both tests. Forms: that shape (the damageable flag declared true ahead of the component
// test, the immovable flag set true under the fixed-or-keyframed test) 897 (3707 B); the mass reciprocal named once
// after the mass loop and passed to the impulse helper at its three sites 1045 (3643 B); the immovable flag as one
// `||` expression over the null test and the two body tests 1079 (3691 B); the fixed maximum update after the
// damageable block 837; the effective impulse computed ahead of the other component lookup 945 (3643 B). Body
// unchanged.
// The damage bound still uses a register. Keep counts for insertion but stop at an end pointer in
// the final damage, force or both walks 806/806/799. NOT kept: extra address calculations in place
// of retail's countdown. Counts after construction with the earlier flag split 848/848/867.
// On the original setup / counts after construction, prepare the force record before the search.
// Adjust in place 899/884, select both speeds 913/815, search on the stored target 898/838, fill all
// but position 905/861. Keep recency through the scan and select the speeds with one branch
// 916/871 or two conditionals 920/888. NOT kept: 815 still has a 0xc58 frame and needs order.
// Original / 0xc5c setup, share the impulse or contact index across outer walks or the candidate
// across searches 822/825 each, share the strongest pair 825/833. In the damageability test,
// complement before shifting 906/1051 or after shifting 896/810. The latter folds all four +0x14
// adds and reaches 3691 bytes but differs at +0xd9 in the speed squares, still spills the impulse
// and compares the damage count in a register. NOT kept: order. On 0xc5c, positive active test
// 1072, named exclusion 836, scope the active path 825, defer the exclusion return 1444.
// M3 lane GB r121 (14 untried compiled single-file fast trials with all 12 matched peers 0x20670, 0xd66d0, 0xe58e0,
// 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH and 0 caveats each
// run; control 822 at 3659/3691 B, +0x2, fr=0xc58, al=355, mk=115, im=2; body unchanged): on 822, `object_speed <
// other_speed`, `while` tail loops, `<` search-impulse compares, `adjusted_fixed_impulse = max_fixed_impulse +
// unknown14`, `sqrt(dot3f)` for `other_speed`, and `damage_entries + damage_entry_count` all tie 822 (identical code);
// `object_definition_is_damageable` with `((flags >> 5) ^ 1) & 1` 822 (`mk=117`), `!(bool)((flags >> 5) & 1)` 823
// (`mk=119`); `speed_a` stored before `speed_b` 822 (`mk=114`); separate `adjusted_effective_impulse` assigned from
// `effective_impulse + unknown14` 872 (`3675 B, +0x29, fr=0xc5c, mk=111`). On the held `0xc5c` declaration-order lead
// (match-only): `^ 1` damageable 837 (`3707 B, +0x2e, al=181, mk=50`), `!(bool)` shift 836 (`3707 B, +0x2e, al=177,
// mk=46`), `adjusted_effective_impulse` from originals 833 (`3707 B, fr=0xc60, al=176, mk=61`), and `(~(flags >> 5)) & 1`
// with `adjusted_effective_impulse` 1008 (`3723 B, fr=0xc60`); none moves `1.0f` off `xmm3` or compares `damage_entry_count`
// in memory.
// M3 lane 13 r231 (fast screens with 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540,
// 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0, all MATCH each run; control 822 at 3659/3691 B, +0x2, aligned 350; body
// unchanged). Const references, a form that settled operand-order ties elsewhere: the speed bonus as `real const &bonus
// = component->unknown14;` at the five own-component reads, bound after the object index read or just ahead of the
// speed, 823 each (aligned 354; the recent-block and tail adds still load the field first); the tail damage entry as a
// const reference 834 (3646 B, the element-pointer code); the last tail loop's entry as one 823. The early return as one
// negated conjunction 822 (same code). What is left is still the four causes lane 1 r228 lists.
// M3 lane GB r125 (14 compiled single-file fast trials, 13 untried, with all 12 matched peers 0x20670, 0xd66d0,
// 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH and 0
// caveats every run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=246, mk=105; body unchanged):
// reversed tail-loop compares (`damage_entry_count > damage_i`, `force_entry_count > force_i`), `__forceinline` on
// `contact_effective_impulse`, `__forceinline` on `collision_damage_recent_inlined`, and `sqrt(length_sq3f)` for both
// speeds all tie 822 (identical code); `owner_object_index` stored ahead of `owner_player_index` 823 (`al=246,
// mk=105`); `s_collision_force_entry &entry` non-const reference in Loop 2 891 (`3659 B`); `valid_index_u16` as
// `return index >= 0 && index < 16;` 894 (`3675 B, fr=0xc58`), as `return (dword)index < 16;` 953 (`3675 B, fr=0xc64`),
// with single-return `object_definition_is_damageable` 954 (`3675 B, fr=0xc64`; single-return damageable alone
// re-measured 954); `contact_effective_impulse` with `/ total_mass` and no `impulse` local 935 (`3643 B, fr=0xc54`);
// `type == 0` early-return test 947 (`3659 B`); `havok_rigid_body_clamped_mass` via single-call `real mass` local
// (`mass > 1.0f` or `1.0f > mass`) 1485 (`3275 B`, confirming retail uses the double-call `MAX` macro). Body unchanged
// at 822.
// M3 lane GA r129 (26 compiled single-file fast trials across 2 batches, 21 untried, with all 12 matched peers
// 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and
// 0xbc5e0 MATCH and 0 caveats every run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, im=2, al=419,
// mk=135; body unchanged): on 822, a file-local inline bonus getter on the left of `+` at all 6 sites, a 2-return
// `object_definition_is_damageable` with `(~flags >> 5) & 1` (`mk=137`), a 2-return 1-bit bitfield view for
// `definition->flags` bit 5, a file-local inline byte object-type getter, separate `havok_component_rigid_body_get`
// calls for `m_fixed` and `kind_code() == 6`, splitting `if` around `function_1da550` or all three damage-append
// checks, a file-local inline damage-append helper taking `long &`, and explicit `sqrt(i*i + j*j + k*k)` for
// `other_speed` all tie 822 (`3659 B, im=2`); file-local inline contact-field getters 823; a file-local force-inline
// inner-search helper 828 (`3659 B, im=2, al=443, mk=160`); plain `word` bit-2 mask in place of `TEST_FIELD_BIT` at
// `0x10a` 849 (`3659 B, ins=1070/1073`, confirming retail uses the bitfield read); a separate adjusted effective
// impulse declared and updated ahead of `adjusted_fixed_impulse` 872 (`3675 B, +0x29, fr=0xc5c, ins=1073/1073`);
// 2-return `(~(flags >> 5)) & 1` without byte cast 906 (`3659 B`); 1-return 1-bit bitfield view 954 (`3675 B,
// fr=0xc64, im=0`). On the held `0xc5c` declaration-order lead (`825`, `3707/3691 B, +0x2e, fr=0xc5c, al=266, mk=61`,
// match-only): 2-return 1-bit bitfield view and file-local inline `long &` damage-append helper both tie 825 (still
// loading `eax` before `cmp`); file-local force-inline inner-search helper 836 (`3675 B, fr=0xc58`); 1-return
// `(~(flags >> 5)) & 1` 913 (`3723 B, fr=0xc68, im=0`); 2-return `(~(flags >> 5)) & 1` without byte cast 1054
// (`3723 B`, emits `xor eax, eax; shr eax, 5`; + split damage `if` 1054, + explicit `other_speed` `sqrt` 1054, + two
// `havok_component_rigid_body_get` calls 1047, + adjusted effective impulse first and struct-layout `force_entries`
// stores 1008). Body unchanged at 822.
// M3 lane GC r65 (15 compiled untried single-file fast trials with all 12 matched peers 0x20670, 0xd66d0, 0xe58e0,
// 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH and 0 caveats every
// run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, im=2, al=382, mk=118; body unchanged): on 822,
// `(mass / total_mass) * impulse` keeping `impulse` local, direct `component->object_index` in the early return with
// `object_index` declared after, `linear_velocity` pointer local, and a file-local inline `sqrt(i*i+j*j+k*k)` length
// helper all tie 822 (`3659 B`, identical code); `other_component_index` local before `other_object_index` 823;
// separate `adjusted_effective_impulse` and `adjusted_fixed_impulse` updated from originals with struct-layout
// `force_entries` stores 872 (`3675 B, +0x29, fr=0xc5c, ins=1073/1073`); dropping `impulse` local (`mass * (1/total)
// * contact->impulse` or `(1/total) * mass * contact->impulse`) 881 (`3675 B, fr=0xc54`); `MAX(getMass(), 1.0f)` 1145
// (`3579 B`, + no `impulse` local 1123, confirming `MAX(1.0f, getMass())`); `MAX(effective_impulse, max_fixed_impulse)`
// and `if (effective_impulse > max_fixed_impulse)` 814 (`3659 B, al=552, mk=423`, NOT kept: flips `comiss` away from
// retail's `max_fixed_impulse > effective_impulse` and worsens `al`/`mk`). On the held `0xc5c` declaration-order lead
// (match-only): direct early `component->object_index` 844 (`3707 B, +0x2e, fr=0xc5c, al=277, mk=63`, bonus adds still
// load field first); `MAX(getMass(), 1.0f)` 1000 (`3627 B`); all three (`t01 + t05 + t06`) 866 (`3643 B, fr=0xc60`).
// M3 lane GC r67 (14 compiled untried fast trials with all 12 matched peers 0x20670, 0xd66d0, 0xe58e0, 0x184060,
// 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH and 0 caveats every run;
// control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, im=2, al=382, mk=118; body unchanged): reordering existing
// `function_1da6d0` to `(object_index, impulse, position, other_object_index, speed_b, speed_a)` fixes the `xmm0`/`xmm1`
// setup order at both call sites while keeping `0x1da6d0` MATCH 820 (`3659 B, al=380, mk=114`, -2 under keep bar; same
// 820 with an unused `vector3f const *` direction parameter); three file-local inline contact-flag and rigid-body-state
// helpers with direct unsigned `< 16` bounds and branchless `(flags & 0x20) == 0` reproduces retail's memory compare
// `cmp [esp+...], 0x10; jae` at both sites but re-enables main-loop strength reduction 953 (`3675 B, fr=0xc64, im=0`;
// same 953 with single-return `(~(byte)(flags >> 5)) & 1`); keeping `object_definition_is_damageable` with those three
// helpers, nesting the damage bound, five nested force-guard `if`s, and interleaved Loop-3 declarations all tie 822
// (identical code); two-return `(~(byte)(flags >> 5)) & 1` 906 (`3659 B`); guarded `> 0` tail loops 823 (`al=386,
// mk=121`). On the held `0xc5c` declaration-order lead (match-only): five nested force-guard `if`s 825 (`3707 B, +0x2e,
// fr=0xc5c, al=257, mk=41`); three helpers + direct bounds + branchless damageable 904 (`3723 B, fr=0xc68, im=0`,
// both memory compares; same 904 with single-return byte complement and reordered `0x1da6d0`, `mk=96`); two-return byte
// complement 1054 (`3723 B, fr=0xc5c, mk=68`). Body unchanged at 822.
// M3 lane GC r69 (14 compiled single-file fast trials, 13 untried, with all 12 matched peers 0x20670, 0xd66d0,
// 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH every
// clean run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=566, mk=100, im=2; body unchanged): on 822,
// passing `(component, rigid_body_index)` to `havok_rigid_body_clamped_mass`, dropping `contact_effective_impulse`
// while keeping the raw-impulse local inline at all three sites, a 7-site file-local inline contact-element getter,
// two-return `((flags >> 5) & 1) == 0` in `object_definition_is_damageable`, and a named `best_object` pointer local
// all tie 822 (identical code); dropping `contact_effective_impulse` with direct `contact->impulse` 881 (`3675 B,
// fr=0xc54, al=729, mk=136`); passing `object_index` instead of `component->object_index` to `0x1da550`/`0x1da6d0`/
// `0x1da9e0` 823 (`ins=1070, mk=104`); commuting `0.35f * field_2_3` and dropping `game_time` in
// `collision_damage_recent_inlined` 841 (and breaks matched `0x1da9e0` to 110). On the held `0xc5c` declaration-order
// lead (`825`, `3707 B, +0x2e, fr=0xc5c, al=367, mk=28`, match-only): dropping `contact_effective_impulse` with direct
// `contact->impulse` 765 (`3691 B, fr=0xc58, al=675, mk=86`, positional only); the 7-site contact-element getter,
// two-return `((flags >> 5) & 1) == 0`, renaming the five 4-byte locals to retail's slot order (proving those homes
// do not sort by name), and byte-offset object-type addressing (diagnostic: bonus adds stay field-first) all tie 825
// (`mk=28`). Body unchanged at 822.
// M3 lane GD r74 (19 compiled fast trials across 2 batches, 18 untried, with all 12 matched peers 0x20670, 0xd66d0,
// 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH and 0
// caveats every run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=566, mk=105, im=2; body unchanged):
// on clean 822, two-return `((byte)~(byte)flags >> 5) & 1` and `(byte)~((byte)(flags >> 5)) & 1` in
// `object_definition_is_damageable` both fold all four `+0x14` bonus adds cleanly into `[reg + 0x14]` without a dead
// clear at 896 (`3643 B, mk=101/99`), while `~((byte)flags >> 5) & 1` and byte-pointer shift-then-not score 906 (`3659
// B`, no fold); reordering existing `function_1da6d0` to `(object_index, impulse, position, speed_b, speed_a,
// other_object_index)` keeps `0x1da6d0` MATCH and fixes the `xmm0`/`xmm1` call setup at 820 (-2 under bar, `al=544`);
// a two-site file-local inline velocity-address helper, explicit byte-offset component/object lookups, dropping the
// `object_headers` local, and struct-order `force_entries` stores all tie 822. On the held `0xc5c` declaration-order
// and immovable-branch lead (`825`, `3707 B, +0x2e, fr=0xc5c, al=367, mk=34`, match-only): `((byte)~(byte)flags >> 5)
// & 1` folds all four `+0x14` bonus adds and reaches retail's exact `3691/3691 B` at 800 (`+0xf0`, first 68 insns exact,
// `ins=1074/1073, mk=30`), and with reordered `function_1da6d0` reaches 799 (`3691 B, +0xf0, mk=30`, held as a patch;
// match-only parts: the `0xc5c` declaration order and immovable branch); `(byte)~((byte)(flags >> 5)) & 1` gets
// retail's exact `shr al, 5; not al` order and folds all four `+0x14` adds at 810 (`3691 B, +0xd9, mk=36`, flipping
// `object_speed`'s x87 sum order); `~((byte)flags >> 5) & 1` / byte-pointer shift-not 1054; reordered `0x1da6d0` alone,
// explicit top byte offsets, and `j*j + k*k + i*i` for `other_speed` tie 825. Body unchanged at 822.
// M3 lane 2 r230 (H2M_FAST with 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550,
// 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH each run; control 822 at 3659/3691 B, +0x2, al=349, mk=115): the other object's
// damageable flag set `true` in an `else` arm with no initialiser 700 (3659 B, al=349, mk=116: positional only, and an
// initialiser in the else is match-only); `bool other_damageable = true;` right after the immovable flag's declaration
// 892 (3707 B, +0x29, al=190, mk=77) and at the top of the contact loop body 923 (3707 B, al=191, mk=78), both
// declaration moves (match-only); the tail immune-bit test ahead of the impulse thresholds 881 (al=641); the
// fixed-contact entry guard testing the object's damageable flag ahead of the immovable flag 822 (al=352; retail
// tests immovable first). The two tail loops differ only in scratch order around the register argument (retail loads
// the 0x184060 surface index into EAX and reloads EAX for the first argument after the pushes). Body unchanged.
// M3 lane GC r75 (18 compiled untried single-file fast trials with all 12 matched peers 0x20670, 0xd66d0, 0xe58e0,
// 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH and 0 caveats
// every run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, im=2, al=246, mk=105; body unchanged): on 822,
// `valid_index_u16(long const &)`, direct `(dword)` `< 16` bounds paired with five file-local 2-return inline helpers
// (contact damage flag, fixed/keyframed body tests, 0.001f threshold and optional component lookup; keeps `im=2`
// without `valid_index_u16` while `damage_entry_count` still CSE-loads into `eax` before `cmp`, proving `im=2` itself
// triggers the `eax` load), `if (other_immovable && !(max_fixed_impulse > effective_impulse))`, plain `inline`
// `havok_rigid_body_clamped_mass`, and swapped force-block `+0x14` adds all tie 822 (`al=246..247`); direct
// `damage_entry_count` bound only with three 2-return helpers 823; 2-stmt `contact_effective_impulse` (`scaled *
// impulse`) 823; nested `if (!(max_fixed_impulse > effective_impulse))` 827 (`al=463`); byte-shift `0x10a` immune bit
// 849 (`ins=1070`); `((byte)~(byte)flags >> 5) & 1` with `valid_index_u16(long const &)` or with the direct-bound
// 2-return helpers both 896 (`3643 B, mk=101`); 2-return `if` `havok_rigid_body_clamped_mass` 900 (`3707 B`). On the
// held `0xc5c` + `((byte)~(byte)flags >> 5) & 1` lead (`800`, `3691 B, +0xf0, al=144, mk=30`, match-only):
// `valid_index_u16(long const &)` and direct `(dword)` bounds with the five 2-return helpers both tie 800 (`im=2`,
// `eax` still loaded before `cmp eax, 0x10`); adding nested `if (!(max_fixed_impulse > effective_impulse))` 798
// (`3691 B, +0xf0, ins=1075, mk=31`); 2-return `havok_rigid_body_clamped_mass` 856 (`3723 B`); direct
// `damage_entry_count` only with three 2-return helpers 811 (`+0xd9`); on the `810` `shr/not` lead, naming the
// velocity pointer before `magnitude3d` with `valid_index_u16(long const &)` ties 810 (`3691 B, +0xd9, mk=36`). Body
// unchanged at 822.
// M3 lane GA r140 (18 untried compiled single-file fast trials + 1 repro with all 12 matched peers 0x20670, 0xd66d0,
// 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and 0xbc5e0 MATCH and 0
// caveats every run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, im=2, al=246, mk=100; body unchanged):
// on clean 822 (10 trials), `__forceinline` on `valid_index_u16` and `object_definition_is_damageable`,
// `damage_entry_count++`/`force_entry_count++`, `+= 1` on both counts, and explicit `sqrt(j*j + k*k + i*i)` for
// `other_speed` all tie 822 (identical code); 2-arg `valid_index_u16(index, 16)` 823 (`al=250, mk=104`); declaring
// `best_contact_impulse`/`best_contact_index` after the Loop-2 recency check 827; `bool applied_other_force = false;
// if (best_object_index != NONE) applied_other_force = ...;` 835 (`3645 B`); 2-return signed `index >= 0 && index <
// 16` in `valid_index_u16` 893 (`3675 B, im=2`); `mass` before `impulse` in `contact_effective_impulse` 917 (`3691 B,
// fr=0xc54`); flipped 2-return `(dword)index >= 16` in `valid_index_u16` 953 (`3675 B, fr=0xc64, im=0`, emitting both
// memory compares while re-enabling main-loop strength reduction). On the held `800` lead (`0xc5c` declaration order +
// immovable branch + `((byte)~(byte)flags >> 5) & 1`, repro 800 at `3691/3691 B, +0xf0, fr=0xc5c, im=2, al=144,
// mk=28`, match-only; 8 trials): post-increment counts, `damage_entries + damage_entry_count`, and explicit
// `other_speed` `sqrt(j*j + k*k + i*i)` all tie 800 (`mk=28`); 2-arg `valid_index_u16(index, 16)` 811 (`+0xd9`);
// `applied_other_force` `if` 816 (`3675 B`); Loop-2 search locals after recency 824 (`3675 B, fr=0xc58`); 2-return
// signed `valid_index_u16` 834 (`3707 B, im=2`); flipped 2-return `(dword)index >= 16` 887 (`3707 B, fr=0xc68, im=0`,
// both memory compares). Body unchanged at 822.
// M3 lane GA r142 (38 untried compiled single-file fast trials + 3 repros across 3 batches with all 12 matched peers
// 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and
// 0xbc5e0 MATCH and 0 caveats every run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, im=2, mk=100; body
// unchanged): on clean 822 (12 trials), two separate file-local inline fixed/keyframed body helpers, reversed post-
// Loop-3 `&&` guard, and `dword` counts with `(long)` tail bounds all tie 822 (`im=2`); force-entry position/direction
// pointer locals 823; `havok_rigid_body_clamped_mass(component, idx)` with four file-local inline contact getters 845;
// two-loop `if (size > 0)` `inv_total_mass` with a file-local force-inline helper 835 (`3663 B`, plain `inline`
// outlines at `1509`); separate `speed_b`/`speed_a` locals (`effective_impulse + bonus` or `+=`, either order) 872
// (`3675 B, fr=0xc5c`), and paired with `(byte)~((byte)(flags >> 5)) & 1` 894 (`3643 B, mk=92`); dropping the `impulse`
// local with `contact->impulse` on the LHS 935 (`3643 B, fr=0xc54`). On the held `800` lead (repro 800 at `3691 B,
// +0xf0, fr=0xc5c, mk=28`, match-only; 26 untried trials): adding separate `speed_b = effective_impulse; speed_a =
// max_fixed_impulse;` locals in Loop 2 (updated from originals or via `+=`, either order, or with struct-order force
// stores) snaps all 18 stack slots and `xmm5`/`xmm6`/`xmm7` to retail, drops the extra `movaps` and post-`addss` spill,
// and jumps `effective_impulse` from 5th (`xmm7`) to 2nd (`xmm4`, leaving only the `xmm3`/`xmm4` swap with `1.0f`) at
// 764 (`3679 B, +0x2e, fr=0xc5c, ins=1071/1073, mk=36`); pairing that with `(byte)~((byte)(flags >> 5)) & 1` reaches
// 747 (`3679 B, +0x2e, mk=22`, first 231 insns verbatim), and further replacing `MAX(max_fixed_impulse,
// effective_impulse)` with `if (!(max_fixed_impulse > effective_impulse))` reaches 735 (`3691/3691 B, +0x2f1, fr=0xc5c,
// ins=1074/1073, mk=21`, first 753 bytes / 232 insns byte-identical, held as a patch; match-only parts: the `0xc5c`
// declaration order and immovable branch). Also on that `747` base: a file-local inline max helper, nested best-object
// or 5-nested force guards, explicit `j*j+k*k+i*i` `other_speed`, split damage-append pointer, and plain `inline`
// `havok_rigid_body_clamped_mass` all tie 747 (`mk=22`); byte-pointer `+2` flags 748; `(mass / total_mass) * impulse`
// 759 (`mk=32`); force-inline two-loop `inv_total_mass` 776 (`3679 B`); dropping `contact_effective_impulse` inline
// 730 (`3677 B, mk=431`, regresses masked diffs). On `800`: two fixed/keyframed helpers, `dword` counts, and saved
// velocity pointers tie 800 (`mk=28`); split damage pointer 811 (`+0xd9`); `clamped_mass` + contact getters 827; direct
// early `component->object_index` 844; force-entry stores ahead of the search loop 864 (`fr=0xc58, mk=87`); a file-
// local flipped `>= 16` bound helper on `damage_entry_count` only 887 (`fr=0xc68, im=0, cmp10=2`); plain-`inline` two-
// loop `inv_total_mass` outlines at 1437. Body unchanged at 822.
// M3 lane GD r86 (27 untried compiled single-file fast trials + 2 repros across 2 batches with all 12 matched peers
// 0x20670, 0xd66d0, 0xe58e0, 0x184060, 0x1c58a0, 0x1cfdf0, 0x1d1c10, 0x1da540, 0x1da550, 0x1da6d0, 0x1da9e0 and
// 0xbc5e0 MATCH and 0 caveats every run; control 822 at 3659/3691 B, +0x2, fr=0xc58, ins=1071/1073, al=382, mk=118;
// body unchanged): on clean 822 (12 trials), explicit `sqrt` with `k*k+j*j+i*i`, `i*i+k*k+j*j`, or `j*j+i*i+k*k` for
// `other_speed`, `k*k+j*j+i*i` for both speeds, `while` loops on Loops 1, 2, or 3, and `!(effective_impulse < 0.001f)`
// (`mk=425`) all tie 822 (`3659 B, fr=0xc58`); `!(best_contact_impulse >= search_impulse)` 824 (`3659 B`);
// `!(other_speed <= object_speed)` 847 (`3675 B`); `1.0f < getMass()` ternary 1145 (`3579 B`); `while` on Loop 0 2378
// (`2379 B`, `ins=679/1073`). On the held `735` lead (`3691/3691 B, +0x2f1, fr=0xc5c, ins=1074/1073, al=227, mk=27`,
// repro verified; 8 trials): `k*k+j*j+i*i` and `i*i+k*k+j*j` `other_speed`, `impulse * scaled` inside
// `contact_effective_impulse`, outer `real effective_impulse`, `!(effective_impulse < 0.001f)` (`mk=31`), and `real
// min_mass = 1.0f` inside `havok_rigid_body_clamped_mass` all tie 735 (`3691 B, +0x2f1, fr=0xc5c`); double-call `if`
// `havok_rigid_body_clamped_mass` 832 (`3723 B`); single precomputed `inv_total_mass` 1109 (`3631 B, fr=0xc58`). On a
// 1-return damageable variant of the `0xc5c` lead (`929`, `3723 B, fr=0xc6c`; 7 trials): `k*k+j*j+i*i`/`i*i+k*k+j*j`,
// `impulse * scaled`, and outer `effective_impulse` tie 929; `!(effective_impulse < 0.001f)` 949; double-call `if`
// clamped mass 971; single `inv_total_mass` 1055. Body unchanged at 822.
// The nested search still needs EBX for the first contact and EBP for the bound. A saved contact
// array base in that search 707, in the last scan 970, both 784. NOT kept: hoisted base. The 707
// and 784 forms (held as patches) give EBP the bound but EBX the winning index, losing the separate
// +0x45 pointer and shrinking the frame to 0xc54. s_havok_array48 pointer 823, final winners by
// pointer 935, nullable rigid-body record 999, tag instance 953, game_seconds_to_ticks_round 823.
// OBJECT_DATUM_GET, signed header type, flags by word, unsigned object handles with or without
// unsigned force fields 822 each. Signed or unsigned short counts 832 (both memory compares but
// word loads), unsigned counts and walks 822 (jbe for jle). Body and scalar impulse arguments 881,
// mass * (impulse / total_mass) 899, mass * impulse / total_mass 822. Both speeds via basis_dot_xzy
// or dot3f 1093, second via particle_direction_squared_2b 827.
// Const contact references with pointer or reference impulse input 822 each, clamped mass
// through s_havok_component_rigid_body records 1081.
// The two motion tests as one mobility predicate 1079, or a conditional result 924.
// object_header_get alone or with object_get 822/822. Clamp on the motion state 846.
// Pass the body or its mass with the contact 822/918. Both position copies through
// real_point3d_set 883, with vector3f_assign 868. The direction alone through
// vector3f_assign ties copy_vector at 684. The model materials as s_tag_array 822,
// byte entry counts 965. One search for both walks returning the matching index and
// optionally the overall index or contact 2553/2558. The damage bound still loads EAX
// before the compare and EBX holds the object handle across the inner search.
// collision_damage_contact_get for the walks, selected positions or both 684 each. Both speeds via
// component_surface_length 684, late time tests via function_1cf528 or the shared comparison 684 each.
// copy_point_28f8d0 for the force position, impact or both 684/688/688. Skip ineligible forces or objects
// 684/684, fixed and movable maxima in one branch 827. A checked array slot for damage, force or both
// 927/982/955 stays a call. Return the damage count by value 805. Nullable destinations at the inline bound
// 801/897/881 keep the early register load and add a null test. Share the current or winning object test
// or both 886/866/969. Select both speeds before the scan by branch or two conditionals 814/692. Shared
// winner predicate 2205. With copy_vector the earlier count, speed and mass order plus the fixed flag,
// byte complement, peak test and two adjusted speeds give 714 (3691 bytes, 0xc5c frame, first +0x2f1).
// EBX walks contacts and all four field adds fold, but XMM3 and XMM4 swap, the bound still uses EAX
// and +0x53c copies XMM1. Branch or conditional speed selection there 786/555.
// The 555 form (held as a patch) needs match-only changes. With the original order and fixed assignment,
// the guarded peak, byte predicate or both with those speeds 692/830/830. Restore just the fixed assignment
// and damageable declaration 763, just the opening order 628 (also held as a patch, still needs the
// moved damageable declaration and fixed flag).
// NOT kept: order, flag set inside a test, one-caller helpers and pointer bindings.
// Damage write returning success 684, shared flag and bound 684, testing the flag by
// contact index in the writer 925, array-sized write 911 (stays a call). Both positions
// via memcpy 684, direction alone or all three 822 (restores the direction address).
// Time adjustment by value for body speeds 684, final peaks 867, both pairs or all six 874.
// Check tags for moving contacts or possible winners only 892 each, direct admission 891.
// Filter by target before mass 1513 (both memory bounds but neither multiply), test the
// lower peak first in the final scan 725. Assign the fixed speed by branch 689, select only
// the fixed or current speed 894/817. The last recovers the 0xc5c frame but keeps the
// mobility flag in BL. With the earlier opening and fixed flag these give 777/823/828.
// The damage count still loads before the compare. NOT kept: order and flag inside a test.
// m3 lane 1 r253: dead initialised locals at the top of the body (0-4, 6, 8, 12, 16) 684 each, and on the
// 555 form at the top (1, 2, 4) or before the contact loop (1, 2, 3, 5) 555 each. On the 555 form the frame
// stays four bytes short under every single register decision of a forced-ranking search (best
// 555). Both speeds as separate copies adjusted together before the search 817 on this body
// (0xc5c frame, first +0x29) and 714 on the 555 form (3691 bytes, 1.0 in XMM3 for XMM4, inverse
// mass at +0x5c for +0x58); the best single decision on that 714 is 713. Body unchanged.
// m3 lane 5 r336: the first early return as a single-exit nest around the body 684 (same code); the other body's
// fixed or keyframed test through the accessor at both reads with no body pointer 684 (same code); the force block's
// recency bonus named once for its two adds 862 (3659 B); the contact's damage bit as `(flags44 >> 3) & 1` 684 (same
// code); the other object's damageable test with its view and definition inline 684 (same code). Body unchanged.
// m3 lane 1 r259 (fast screens with 0x1da6d0, MATCH each run; control 684). Leads, NOT kept (declarations moved
// later, match-only): both counts declared after the array 651; the damageable flag after the speed 682; both 638; that
// with the mass total zeroed ahead of the speed 621 (3675 B, first +0x2: the frame is still 0xc58 for 0xc5c, the
// component's home 0xc for 0x14); on 621 the other body's immovable test as `if (fixed || keyframed) other_immovable =
// true;` 910. Body unchanged.
// AC789. Frame 0xc58 for 0xc5c. EAX holds the damage count before its bound and EBX
// keeps the target through the search. Select the pushed body by mobility, source eligibility
// or all physical tests 684 each, carry it through the damage call 1080. Common damageable
// participant 874 (0xc5c and 3691 bytes but mobility stays in BL), include recipient
// validity 1088 or the threshold too 1082, optional moving tag 1077. Bound insertion by
// the array end for damage 940, push 937 or both 926. The push bound alone restores the damage
// comparison in memory but loses both address multiplies. Winning component by index
// 684 or nullable pointer 635. NOT kept: hoisted pointer and an extra null branch at
// +0x8da after both index tests. Gate the model index on impact eligibility 684, absent
// model as zero materials 684. Select the speed 684 or the faster-body test 893 by recency.
// m3 lane 5 r347 (reduced images with every caller, body unchanged): on main's body 0x1da6d0's parameters as (position,
// object, speed, other object, second impulse, first impulse) 685, with the direction by pointer 685, the keyframed flag
// through its shared accessor 836, the mass through one 2815 (the accessor stays a call); the header's inverse-mass
// getter with two returns 685, the object index through a small accessor 821, a plain direction copy 823, both 833.
// Lead, 14 differing rows and 1073/1073 instructions: the 735 form with MAX for the peak impulse (a negated test before),
// the object index read through that accessor at its three calls (the damage bound then compares in memory), 0x1da6d0's
// order above, 0x1da9e0's two speeds exchanged (a contributor's function, so not kept) and the inverse-mass getter as
// `if (inverse == 0) return 0; return 1 / inverse;` (82 -> 14: 1.0f and the impulse take retail's XMM registers
// everywhere; 0x1d0bb0 inlines it too and still matches). Steps: 735, order 733, keyframed accessor 255, MAX rows 63 ->
// 58, index accessor 54, position first 32, all of them 90, speed order 84, the exchange 82. Parts put back one at a
// time on the 14: flag by assignment 781, damage count place 48, object place 17, mass total after the recency test 41,
// type headers unnamed 26, damage entry pointer 81, new force entry pointer 488, model pointer 360, body named before
// the impulse 50, null test turned round 23, applied flag by `if` 114. Shared getters each through a named pointer 14,
// three together 10. What is left on it: the total's inverse and the impulse reload in the other order after the
// virtual call, two reload pairs at the loop remainders, and the squares of the second speed. The order follows symbol
// numbers: 7 to 13 unused locals (diagnostic) turn all but the search remainder's pair, none turns that one.
// F668. Frame 0xc58 for 0xc5c. The raw impulse is read before the virtual call. After it
// retail reloads the total's reciprocal then the scaled impulse, tests the original contact
// at +0x44 and reads the index from the component at +8 for the damage call.
// The MAX lead above with the existing component_object_index and two mass returns 79,
// with 0x1da6d0's position first 16 (3691 B). NOT kept: the moved declarations and flag,
// the accessor and the call order need a match. The shared change costs 0x1cf520 (24)
// and raises 0x206090 to 1344. No exchange at 0x1da9e0, so its last two loads still differ.
// On 16 the second speed via length_sq3f 16, grouped j and k squares 120 (retail's i,j,k
// then j,k,i but different addressing), successive sums 125, 0x1da6d0's velocity copy 137,
// dot3f_kij 446. Inner counts after the calls 61 (last remainder only gets EBP before EBX).
// Indexed impulse and body 1573, separate inputs 741, indexed damage bit 704 (extra array
// read), keyframe getter 785 (stays a call).
// On 684 the reciprocal at each call 685, body array input 684, impulse by index with body
// from the contact 886, scalar weight inputs 916, unrelated targets skipped after weighting
// 684. Keyframe getter in the full test 1084, per component path 910, after a fixed
// gate 1065. Mass member for the sum 1479, for the three contact walks 2428. Indexed damage
// bit 933, second speed by successive squares 686. Body unchanged.
// @retail 0x1d96d0
void function_1d96d0(long havok_component_index)
{
 long damage_entry_count = 0;
 s_havok_component *component = havok_component_get(havok_component_index);
 if (component->unknown88.size == 0 || !havok_component_any_rigid_body_active(component) || function_1c58a0())
  return;
 long object_index = component->object_index;
 if (object_index != NONE)
 {
  s_havok_object_type_header *object_headers = (s_havok_object_type_header *)g_4e0300->data;
  if (((1 << object_headers[object_index & 0xffff].type) & 1) && function_e58e0(object_index))
   return;
 }
 s_collision_damage_entry damage_entries[16];
 vector_constructor_iterator(damage_entries, sizeof(s_collision_damage_entry), 16, function_1da540);
 s_collision_object_view *object = (s_collision_object_view *)havok_object_get(object_index);
 s_object_definition const *definition = (s_object_definition const *)g_4e3b44[object->definition_index & 0xffff].data;
 bool object_damageable = object_definition_is_damageable(definition);
 long force_entry_count = 0;
 s_collision_force_entry force_entries[16];
 real object_speed = magnitude3d(&component->rigid_bodies.data[0].linear_velocity);
 if (havok_component_unknown10_recent(component))
  object_speed += component->unknown14;
 real total_mass = 0.0f;
 for (long body_index = 0; body_index < component->rigid_bodies.size; ++body_index)
  total_mass += havok_rigid_body_clamped_mass(component->rigid_bodies.data[body_index].rigid_body);
 real max_fixed_impulse = 0.0f;
 real max_object_impulse = 0.0f;
 long best_object_index = NONE;
 for (long contact_index = 0; contact_index < component->unknown88.size; ++contact_index)
 {
  s_havok_component_element48 *contact = &component->unknown88.data[contact_index];
  long other_object_index = contact->object_index_b;
  s_havok_component *other_component = contact->component_b != NONE ? havok_component_get(contact->component_b) : NULL;
  real effective_impulse = contact_effective_impulse(component, contact, total_mass);
  bool other_immovable = other_component == NULL;
  if (other_component)
  {
   hkRigidBody *other_body = havok_component_rigid_body_get(contact->rigid_body_index_b, other_component);
   other_immovable = other_body->m_fixed || other_body->m_motion->kind_code() == 6;
  }
  if (other_immovable)
   max_fixed_impulse = MAX(max_fixed_impulse, effective_impulse);
  bool other_damageable = true;
  if (other_object_index != NONE)
  {
   s_collision_object_view *other_object = (s_collision_object_view *)havok_object_get(other_object_index);
   s_object_definition const *other_tag = (s_object_definition const *)g_4e3b44[other_object->definition_index & 0xffff].data;
   other_damageable = object_definition_is_damageable(other_tag);
  }
  if (!other_immovable && other_damageable && (best_object_index == NONE || effective_impulse > max_object_impulse))
  {
   max_object_impulse = effective_impulse;
   best_object_index = other_object_index;
  }
  if ((contact->flags44 & 8) && valid_index_u16(damage_entry_count) &&
   function_1da550(component->object_index, contact_index, &damage_entries[damage_entry_count]))
   ++damage_entry_count;
  if (other_immovable && object_damageable && other_object_index != NONE &&
   effective_impulse >= 0.001f && valid_index_u16(force_entry_count))
  {
   real adjusted_fixed_impulse = max_fixed_impulse;
   real best_contact_impulse = -FLT_MAX;
   long best_contact_index = NONE;
   if (havok_component_unknown10_recent(component))
   {
    adjusted_fixed_impulse += component->unknown14;
    effective_impulse += component->unknown14;
   }
   for (long search_index = 0; search_index < component->unknown88.size; ++search_index)
   {
    s_havok_component_element48 *search_contact = &component->unknown88.data[search_index];
    real search_impulse = contact_effective_impulse(component, search_contact, total_mass);
    if (search_contact->object_index_b == other_object_index && search_impulse > best_contact_impulse)
    {
     best_contact_index = search_index;
     best_contact_impulse = search_impulse;
    }
   }
   force_entries[force_entry_count].position = component->unknown88.data[best_contact_index].position;
   force_entries[force_entry_count].target_object_index = other_object_index;
   copy_vector(&force_entries[force_entry_count].direction, g_4687a4);
   force_entries[force_entry_count].impulse = 0.0f;
   force_entries[force_entry_count].source_object_index = object_index;
   force_entries[force_entry_count].speed_b = effective_impulse;
   force_entries[force_entry_count].speed_a = adjusted_fixed_impulse;
   ++force_entry_count;
  }
 }
 if (best_object_index != NONE)
 {
  long other_component_index = havok_object_get(best_object_index)->havok_component_index;
  if (other_component_index != NONE)
  {
   s_havok_component *other_component = havok_component_get(other_component_index);
   real other_speed = magnitude3d(&other_component->rigid_bodies.data[0].linear_velocity);
   if (collision_damage_recent_inlined(other_component))
    other_speed += other_component->unknown14;
   if (other_speed > object_speed)
   {
    s_damage_owner damage_owner;
    object_get_damage_owner(other_component->object_index, &damage_owner);
    object->owner_player_index = damage_owner.player_index;
    object->owner_object_index = damage_owner.object_index;
    object->owner_team = damage_owner.team;
   }
  }
 }
 if ((max_fixed_impulse >= 0.001f || max_object_impulse >= 0.0f) &&
  !TEST_FIELD_BIT(object->immune_to_collision_damage))
 {
  long model_tag_index = definition->model_tag_index;
  if (model_tag_index != NONE && ((s_collision_model_view *)g_4e3b44[model_tag_index & 0xffff].data)->material_count > 0)
  {
   long best_object_contact_index = NONE;
   long best_overall_contact_index = NONE;
   real best_object_contact_impulse = -FLT_MAX;
   real best_overall_contact_impulse = -FLT_MAX;
   if (collision_damage_recent_inlined(component))
   {
    max_fixed_impulse += component->unknown14;
    max_object_impulse += component->unknown14;
   }
   for (long contact_i = 0; contact_i < component->unknown88.size; ++contact_i)
   {
    s_havok_component_element48 *entry_contact = &component->unknown88.data[contact_i];
    real entry_impulse = contact_effective_impulse(component, entry_contact, total_mass);
    if (entry_impulse > best_overall_contact_impulse)
    {
     best_overall_contact_index = contact_i;
     best_overall_contact_impulse = entry_impulse;
    }
    if (entry_contact->object_index_b == best_object_index && entry_impulse > best_object_contact_impulse)
    {
     best_object_contact_index = contact_i;
     best_object_contact_impulse = entry_impulse;
    }
   }
   if ((best_object_index == NONE || best_object_contact_index != NONE) && best_overall_contact_index != NONE)
   {
    point3f impact_position = component->unknown88.data[best_overall_contact_index].position;
    bool applied_other_force = best_object_index != NONE &&
     function_1da6d0(component->object_index, best_object_index,
      &component->unknown88.data[best_object_contact_index].position,
      max_fixed_impulse, max_object_impulse, object_speed);
    function_1da9e0(component->object_index, &impact_position, max_object_impulse, max_fixed_impulse,
     object_speed, applied_other_force, best_object_index);
   }
  }
 }
 for (long damage_i = 0; damage_i < damage_entry_count; ++damage_i)
  function_184060(damage_entries[damage_i].instance_index, damage_entries[damage_i].material_index,
   (s_type_1e6529 *)&damage_entries[damage_i], damage_entries[damage_i].surface_index);
 for (long force_i = 0; force_i < force_entry_count; ++force_i)
  function_1da6d0(force_entries[force_i].target_object_index, force_entries[force_i].source_object_index,
   &force_entries[force_i].position, force_entries[force_i].speed_a, force_entries[force_i].speed_b, force_entries[force_i].impulse);
}
