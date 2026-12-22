#include "unknown_11c920.h"
#include "slot_handler.h"
#include "globals.h"
#include "unknown_1cec30.h"
#include "unknown_0259d0.h"
#include "object_tag_definitions.h"
#include <new>
// @flags /O2 /arch:SSE /Gr

struct s_shape_state;
struct s_state_c570;
struct s_biped_physics_move;
struct s_biped_physics_output;
class c_z_shape_view
{
public:
 virtual void v0() = 0;
 virtual void v1() = 0;
 virtual void v2() = 0;
 virtual void v3() = 0;
 virtual void v4() = 0;
 virtual long v5() = 0;
};
#include "unknown_0a9f20.h"
struct s_shape_carrier_contact;
struct s_motion_adjustment_result;
struct s_motion_adjustment;
struct s_ease_input;
struct s_ease_output;
struct s_ease_state;
struct s_tracking_state;
struct s_tracking_output;
struct s_tracked_point;
struct s_contact_dispatch_output;
struct s_biped_physics_move;
struct s_havok_component;
extern real g_47f05c;
void __stdcall function_1f0450(s_shape_state *state, byte *out, s_shape_carrier_contact const *input);
void __stdcall function_1fa810(long *ticks, s_motion_adjustment_result *out, s_motion_adjustment const *input);
void function_1ec690(byte const *input, s_state_c570 *state, byte *output);
void function_1eb6f0(s_ease_input *input, s_ease_state *state, s_ease_output *output);
void function_1fc4b0(s_tracked_point *state, s_tracking_output *output, s_tracking_state const *input);
void function_1e5b50(byte const *state, s_contact_dispatch_output *output, byte const *input);
void function_b7740(long object_index, vector3f const *linear, vector3f const *angular, bool skip);
void function_1c4b00(long object_index, void *linear, void *angular, bool force);
void __stdcall function_b9b90(long object_index, bool disable);
void function_b7360(long object_index);
void function_bba20(long object_index);
void __stdcall function_b87b0(long object_index);
void __stdcall function_b8600(long object_index, long mode);
void function_1c4a80(long object_index, bool first, bool second);
void function_b58c0(long object_index, dword mask);
bool function_1c5210(transform4x3f const *matrix, void *shape, long component, long filter);

static __forceinline long real_to_long(real value);

/* the shape the input carries. It is read at each use: retail loads it again around the shape's
   virtual calls */
#define INPUT_SHAPE(input) (*(c_z_shape_view **)((input) + 0x14c))

/* sets or clears the blocked flag by testing a capsule just inside the shape at the component's
   position */
static __forceinline void capsule_update_1e55d0(c_z_shape_view *shape, s_havok_component *component, byte const *input, byte *out)
{
	real margin = g_47f05c + 0.001f;
	real radius = *(real *)((byte *)shape + 0xc) - margin;
	if (g_47f05c > radius) radius = g_47f05c;
	c_z_capsule_temp capsule((byte *)shape + 0x10, (byte *)shape + 0x20, radius);
	transform4x3f matrix;
	component->rigid_body_matrix_get(0, &matrix);
	matrix.position.z += margin * 0.5f;
	if (!function_1c5210(&matrix, &capsule, *(long *)(input + 0x18), *(long *)(input + 0x24))) *(dword *)out |= 2;
	else *(dword *)out &= ~2;
}
// MiniMax D (11-20, round 132): no new form, no lower score (319): the body is unchanged. The aligned 0x94 frame still
// agrees and the first argument still arrives in eax as retail has it, but the output and the input take the other two
// of the registers retail uses because 0x1ec690 is still a stub in the file this lane may not edit, and the arms and
// the rate load are unchanged.
// MiniMax G (11-20): no new form, no lower score (319): the aligned 0x94 frame still agrees and the first argument still arrives in eax as retail has it, but the output and the input take the other two of the registers retail uses because 0x1ec690 is still a stub; the rest of the body is unchanged.
// score 262 (was 281): case 6 ahead of cases 4/5 as retail 0x1e56b5..0x1e56f6 (GA r102); earlier parameter orders of 0x1e5b50 and 0x1fc4b0 as retail's call setup (GB r85); earlier 302 (r239 unchanged; 348 in r189's baseline): r130 (below) reads the objects through object_get (same code). The aligned 0x94 frame agrees. Left: retail keeps the output in EBX and the input in EDI (0x1ec690,
// still a stub, takes its input in EDI in retail) and never gives the state a register; it lays the non-compound and
// capsule arms after the epilogue, calls 0x1c4a80 where ours expands it, loads the rate once and tests the 0x20 flag by
// shift. Round 191's line at the end of this note has the latest forms.
// MiniMax A (11-19): no new form, no lower score (319): 0x1ec690 is still a stub in src/stubs/bipeds.cpp, so the output and the input still go to the other two of the registers retail uses, and the body is unchanged. BLOCKED-BY 0x1ec690 and 0xb7430.
// M3 lane 13 r125 (fast with 0xb7740, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1e5b50, 0x1fc4b0, 0x1eb6f0, all MATCH): still
// BLOCKED-BY 0x1ec690 (its stub's convention; the draft's file is another lane's this round). Case 6's countdown local
// initialised in its declaration 319, the countdown passed straight to the byte store 319, both case-6 locals dropped 319,
// the velocity reference renamed 319, the tick value renamed 319 (all the same code: the slot homes do not move).
// MiniMax G (11-18): no new form, no lower score (319): the aligned 0x94 frame still agrees and the body still
// runs two bytes longer than retail's 1164; retail keeps the move pointer in EBX and the input pointer in EDI
// where this build keeps them the other way round, and that trade is settled by the case-3 callee 0x1ec690's
// stub convention in src/stubs/bipeds.cpp: BLOCKED-BY 0x1ec690.
// MiniMax H (11-18): no new form, no lower score (319): retail keeps the EAX argument in EBX and the third argument
// in EDI (`mov ebx, eax` then `mov edi, dword ptr [ebp + 0xc]`), this build keeps the third in EBX and the EAX one
// in EDI, and that trade is settled by the case-3 callee 0x1ec690's stub convention in src/stubs/bipeds.cpp, which
// this lane may not edit (BLOCKED-BY 0x1ec690); the six alias orders, the aligned capsule local and the case orders
// were already measured by earlier rounds at 319 each, so the body stands.
// MiniMax I (11-17, run 103): no new form, no lower score (319): re-measured the baseline (1176 bytes against retail's
// 1164) and the frame still agrees at 0x94; the output pointer's and the input pointer's registers still trade with
// each other against retail, and that trade is settled by the 0x1ec690 stub's convention in src/stubs/bipeds.cpp:
// BLOCKED-BY 0x1ec690.
// MiniMax S (11-16): at 319 (from 319): no new form; the aligned 0x94 frame still agrees, but retail takes its
// first argument in EAX and keeps the move pointer in EBX and the input pointer in EDI, while this build takes all
// three arguments on the stack and keeps the move pointer in EDI and the input pointer in EBX; the swap is settled
// by the stub for the case-3 callee 0x1ec690, which lives in a file this lane may not edit.
// MiniMax I (11-17): no new form, no lower score (319): the aligned 0x94 frame still agrees, but retail still
// takes the output pointer in EAX and keeps it in EBX with the input in EDI, while this build keeps the output in
// EDI and the input in EBX; both take the second argument from the stack, and the trade is settled by the 0x1ec690
// stub's convention in another file (a 900-second permuter run found no variant below the baseline of 310
// differing instructions): BLOCKED-BY 0x1ec690 (src/stubs/bipeds.cpp).
// Earlier 319 (was 319): no new form and no lower score; the aligned 0x94 frame still agrees, but the move
// pointer is in EDI here and in EBX in retail while the physics pointer trades it with it, and that swap is
// settled by the stub for 0x1ec690 (src/stubs/bipeds.cpp).
// MiniMax R (11-14): no new form, no lower score (319): retail keeps the output pointer in EBX and the input
// pointer in EDI, ours keeps the input in EBX and the output in EDI, and that swap decides the register of
// every later address field; the state, input and output pointers each taken through their parameters, the two
// late state reads through the parameter and the input without its const qualifier all compile to the same
// bytes, and a 300-second permuter run (3 tries) found no better form.
// MiniMax D (11-14): no new form, no lower score (319): the rate as a named local (one load instead of three) reaches 320, and the move/input registers still trade EBX and EDI, which the case-3 callee 0x1ec690's stub convention settles (BLOCKED-BY 0x1ec690).
// MiniMax C (11-14): no new form, no lower score (319): retail's prologue takes the state pointer in EAX
// and puts it in EBX, zeroes [EBX], then takes [ebp+0xc] into EDI; ours takes [ebp+0xc] into EBX and the
// state pointer into EDI, so every later lea and copy follows the swap and the body runs two bytes longer;
// the case-3 callee at 0x1ec690 (src/stubs/bipeds.cpp) settles which pointer the callee expects in which
// register: BLOCKED-BY 0x1ec690.
// MiniMax A (11-13): no new form, no lower score (319): the output pointer declared before the state
// pointer and declared after the first store (that store written through the move pointer) both compile to
// the same bytes; retail still keeps the output pointer in EBX and the input pointer in EDI where ours
// keeps them the other way round, and that swap is settled by the case-3 callee's own convention:
// BLOCKED-BY 0x1ec690 (src/stubs/bipeds.cpp).
// MiniMax G (11-12): no new form, no lower score (319): the velocity pointer as a pointer local gives the same code (the null test still folds), and the move/input register swap stays BLOCKED-BY 0x1ec690.
// MiniMax H (11-10): no new form, no lower score (319): the move and input pointers still trade EBX and
// EDI, and the case-3 callee's stub convention settles that swap: BLOCKED-BY 0x1ec690
// (src/stubs/bipeds.cpp).
// Earlier 319 (was 319): Aligned 0x94 frame agrees; move/input register ownership, physics reloads and velocity null test remain.
// Earlier measurement: Aligned 0x94 frame agrees; move/input register ownership, physics reloads and velocity null test remain.
// Walk b3I (11-06): every statement and block checked against retail 0x1e55d0-0x1e5a58 (field offsets, switch table 1..6 with
// 4/5 shared, case-6 0.3f scale and fistp into the countdown byte, shape compare at 0x1e5740-0x1e5757/0x1e591a, capsule arm at
// 0x1e5940-0x1e59f9, position range test at 0x1e587f-0x1e58ae, constants 0.3/1e-4/0.001/0.5/+-32768 read from the XBE): no
// behaviour difference found. Retail inlines 0xb77d0 (0x1e5775-0x1e57e1; angular NULL) and the disabled 0xb7430 position
// move (0x1e5801-0x1e58ed); the draft writes both out. `function_b77d0(object_index, &velocity, NULL)` instead of the
// written-out velocity block stays a call: 374 (1076 bytes), and the full build moves its caller 0x118700 from 92 to 148, not kept. Retail's `test ebx, ebx` (0x1e5796) is that
// inlined parameter's null test and is always false for &velocity, so no behaviour changes. The fast build also
// inlines the capsule destructor where retail calls 0xdc370 (0x1e59e1/0x1e59f4); full build not affected by this note.
// MiniMax R (11-10): no new form, no lower score (319); the move and input pointers still trade EBX and EDI,
// which the case-3 callee's stub convention settles, and the countdown byte is still converted out of line.
// MiniMax R (11-10): no new form, no lower score.
// MiniMax I (11-05): no new form, no lower score. Retail takes its first argument in eax and keeps the
// output in ebx and the physics pointer in edi, ours takes all three on the stack; retail's case-3
// callee 0x1ec690 also takes the input in edi and the state in eax (src/stubs/bipeds.cpp, another lane).
// MiniMax B (11-04): no new form, no lower score.
// Earlier: Aligned frame 0x94 agrees; move/input ownership, physics reloads and native velocity guard remain.
// MiniMax lane C (run 36, 10-31): no new form, no lower score; the move and input pointers still
// trade EBX and EDI, and ours still keeps the state pointer in ESI where retail reads it from its
// stack slot; 1176 bytes against retail's 1164.
// Round 16: retail takes its first argument in EAX and copies it to EBX at once, and reads the
// third argument from [ebp+0xc]; ours takes the same three arguments in the same registers, but
// keeps the output pointer in EDI and the input pointer in EBX where retail keeps them the other
// way round.
// Earlier: Aligned 0x94 frame agrees; move/input register ownership, physics reloads and velocity null test remain.
// BLOCKED-BY 0x1ec690 (round 30): retail passes the case-3 callee's input in EDI with two stack arguments; our
// stub (src/stubs/bipeds.cpp) takes ECX/EDX and one stack argument, which is what moves input/output to
// EBX/EDI here.
// Earlier: retail's aligned frame (and esp, -16; 0x94) and prologue. Left: the move and
// input pointers trade EBX and EDI (retail move EBX, input EDI, physics read from its stack slot at
// each use; ours keeps physics in ESI), and the inlined 0xb77d0 lacks retail's velocity null test
// (1176 bytes against 1164).
// Round 74: the capsule test (an automatic 16-byte-aligned capsule, the flag update inside its scope)
// moved into a force-inline helper: the frame aligns as retail's while 0xb77d0, 0x1c4b00, 0x1ed340 and
// 0x2901e0 keep matching (the aligned local in this body itself moves 0x1c4b00's EBX argument to the
// stack) 353 -> 319; replaces the hand-aligned placement-new buffer and the explicit destructor call.
// At 319 or worse: move/state/input alias declaration orders 319 each; case 6 before 4/5 (retail's
// block order) 318; compound test as an if/else 388 (1212 bytes); 0xb77d0 called (stays out of
// line) 374; input flag as a shifted bit 325; both 366.
// Global optimization off 988, inline depth 2 348, no reference truth test 348, shape flag result 352, combined 352.
// Base-position/velocity/both input values 379f/382f/413f; move-stage handle 352f;
// minimum-radius value 352f; activity/compound byte 352f/352f; header offset 352f.
// Last five forms retain the unchanged reduced executable instructions (preview 352f).
// frame 0x8c versus aligned 0x94; global optimization off 988, inline depth 2 348, no reference truth test 348, shape flag result 352, combined 352.
// qword backing 357; entry backing lifetime 357.
// entry matrix lifetime 357; both entry workspaces 357.
// immutable margin 357; immutable shape 357.
// immutable component 357; native point initializer 357.
// Native stack allocation 362 (1148 bytes); shared component/body/both lookups 353/353/353;
// base-position reference 353; shared object lookups 353; named height offset 353;
// distinct current-shape lifetime 353. Seven tying forms share the preview instruction prefix.
// Lead (@coldspear, #801): with the capsule made an aligned local instead of the placement-new
// buffer, the frame becomes retail's aligned one (and esp, -16) and the count falls to 326.
// Frame 0x8c versus aligned 0x94 remains; complete dispatch 4/5,1,3,6,2 350;
// 4/5,3,2,6,1 350; 4/5,6,3,1,2 354; 6,3,1,4/5,2 353; 6,4/5,2,3,1 354.
// Position yzx/zxy/zyx 353/353/353 (plain); no qualifying executable gain.
// Native output velocity 369; orientation 353; velocity/orientation 369; control fields 353;
// velocity/control 369; orientation/control 353; all fields 369; all fields with one time-step observation 374.
// Round 223: Complete shape decision result bool/byte/short/long, declared at its producer
// or at entry, all 364 (1148 bytes); common flag publication restored.
// Round 148: shape reads at every use 374; body-shape reads at every use 353; handle reads at
// every use 392; shape/body-shape 374; shape/handle 413; body-shape/handle 392; all field
// observations 413; all fields/shared length helper 413. All executable forms restored.
// Round 254: cached fallback shape kind with manual/aligned/shared-update/aligned-shared
// 361/316/435/398; those four with one time step 362/314/431/394.
// Aligned forms lose matched callees; other forms regress. Original repeated queries,
// manual capsule lifetime, expanded update and complete executable body restored.
// Round 358: Existing duration conversion with raw/shared length and raw/shared point production
// 353/353/353/353; all four with one three-use step 356 each. Manual capsule lifetime and body
// restored; matched controls preserved.
// Round 23: library input-orientation/zero-velocity/support copies and all pairs/all
// 353 each; all with final point library publication 353. All eight keep 1164 bytes,
// the plain 0x8c frame and 340 executable instructions; original transfers restored.
// Round 203: native vector setter for orientation, velocity, both, support/reset, orientation/support,
// velocity/support and all transfers 377/353/380/371/398/374/395; all with final point setter 395.
// All keep plain frame 0x8c and grow the code; every transfer and original body restored.
// Round 227: Capsule/intermediate-base destruction, each with immutable binding and earlier matrix combinations 355/353/355/353/355/353/355/353.
// Original body and all helpers restored.
// Round 237: component/body at uses and one input handle 368/357/356; component-body/
// component-handle/body-handle/all 398/367/356/359; all with automatic capsule 344, losing seven
// checked matches (control 353). Original body restored; plain frame and callee propagation remain.
// Round 14: the placement-new buffer as a 16-byte aligned local reaches 305 with retail's exact
// aligned frame and length (1164 bytes), the automatic aligned local 307; both break the matched
// functions 0xb77d0, 0x1c4b00, 0x1ed340 and 0x2901e0 (29/49/133/45) that the plain form keeps
// matching. Original body restored; plain frame and callee propagation remain.
// Round 390: Separate target inline/noinline contracts with manual/aligned-byte/automatic
// capsule lifetimes and aligned-byte period observation: 353/353/305/305/307/307/306/306. Original body restored.
// Aligned forms recover frame 0x94 but lose four matched controls; declaration contracts do not fix it.
// Round 269: velocity pointer 319; direct state parameter 319; both 319; direct input parameter 319;
// velocity/input 319; state/input 319; all 319; all with shared squared length 319. Original body restored.
// Round 418: native capsule component/flag-word/both/read-only-shape/
// component-shape/flags-shape/all/output-first contracts 319/319/319/319/319/319/319/319.
// All original contracts restored; aligned frame retained, move/input/physics
// ownership and the velocity null test remain.
// Round 308: Tail-handle/entry-point-workspace/native-byte-countdown subsets 325/319/325/319/325/319/325;
// all with word countdown 325. Every form preserves four matched controls; original lifetimes and
// carrier restored. Aligned frame agrees; pointer ownership and native velocity guard remain.
// Round 223: existing complete velocity updater on the aligned-helper graph, with fallback-kind/step/both,
// 374/386/370/382; each with direct state/input parameters 374/386/370/382. Updater stays out of line;
// original aligned capsule helper, expanded motion update and complete body restored.
// Round 2 of lane 18: the shape decision as a force-inline bool helper (compound arm returning the
// two-way test, else the direct compare) with early returns/one result 388/388 (1212 bytes; gives
// retail's block layout, the non-compound and capsule arms after the return, but the input then reloads
// from its slot and the velocity pointer takes EBX); with case 6 before 4/5 388; with a velocity
// pointer 388; both 388. Original body restored.
// Round 30 (lane 11, plain): the disabled 0x1ec690 draft (src/unknown_1eb8a0.cpp) activated with the stub
// removed 349: LTCG then passes that input in EDI and moves the output pointer to EBX as retail, but the
// draft is far off (601) and matched 0x2901e0 and 0x1ed340 stop matching (29/45); reverted.
// Also (fast): the velocity reference as a pointer local with `velocity &&` kept 319 (same code; VC folds
// the null test, where retail tests the pointer reloaded from its slot: 0xb77d0's inlined body, which
// LTCG cannot inline from its /Ob1 file).
// Also (fast): the rate on the right of each position product 319; the activity bit in shift form 319;
// the object lookup and activity read before the position computation 324 (1180 bytes). All restored.
// Round 54 (lane 10, fast): case 6 rounding straight into the state byte through real_to_long 319 (same
// code); countdown tested `!= 0` with post-decrement 320; moving test through length_sq3f 319 (same code);
// same-shape arm last as an if/else swap 319 (same code); current shape read once for both tests 368;
// the capsule radius clamp as a conditional expression 319 (same code); the ease state as the switch's
// default instead of case 6 with __assume 336.
// Round 280: aligned-helper conditional radius selection, matrix-first declaration,
// result-first lower clamp and consistent minimum-radius snapshot combinations: eight
// forms 319 each. Original helper and complete body restored; pointer ownership remains.
// Round 332: Native state header with shared squared length, one time step and native point, subsets
// 0-7: 319/319/320/320/319/319/320/320.
// Original executable source restored; no eligible gain.
// Round 284: inactive-tail early return, activity bool/byte/short/long and separate
// refreshed-object lifetime: 319/319/318/319 twice. One-point word-storage gain rejected;
// original aligned helper and complete body restored. Entry pointer ownership remains.
// DL231: Existing aligned capsule helper complete bool/byte/short/long results, direct predicate then
// result-first: 330/330/330/330/330/330/339/334. Move/input/physics ownership, case-3 convention and
// native velocity guard remain; original executable source restored.
// Round 43 (m3 lane 2, fast): the three alias locals in all six declaration orders 319 each (local
// symbol order does not move the move/input registers); countdown as `if (state[1]) state[1]--;` 320;
// the 0x54 flag stored after the 0x58 copy 323; the velocity test without `&velocity &&` 319 (same
// code); case 6 as one expression 319 (same code). Still BLOCKED-BY 0x1ec690 (input in EDI).
// Round 58 (lane 14; aligned counts in brackets, this body [215]): the draft of 0x1ec690 activated, plain, 349 [235] (input still EBX->EAX at entry; the draft inlines
// 0x1ed340 where retail calls it; 0x2901e0 29, 0x1ed340 45, 0xb77d0 49, 0x1c4b00 133 stop matching, 0xfa100 holds); fast: state through a pointer to its parameter 319
// at each use and read once 319, state written as the parameter at each use 319 (all same code); a named base pointer for the three position reads 319; with a named
// component index too 319.
// Round 138 (m3 lane 8; plain unless marked): the 0x1ec690 draft activated with its stub removed 349 again (0x2901e0 29, 0xb77d0 49,
// 0x1c4b00 133, 0x1ed340 45 stop matching; restored), so the move/input roles (retail EBX/EDI, state kept on the stack) stay
// BLOCKED-BY 0x1ec690. Fast: the shape test as an if/else on the compound result, each arm re-reading the current shape, 388 (1212);
// `same = compound ? current == shape || inner == shape : current == shape` 335 (1204 bytes, masked 235 -> 110: retail's
// `cmp eax, 0x17; jne` with the non-compound path out of line); the same ternary in the `if` 335; the `||` written in the `if` 319
// (same code); the input flag as `(bool)((flags >> 5) & 1)` 325 (1180: retail's `shr ecx, 5; test cl, 1`), with the ternary 351.
// Round 398: Existing aligned capsule shape/component/flag-word object-reference contracts,
// seven subsets then ordinary inline: 319/319/319/319/319/319/319/530. NOT kept: forced forms tie;
// ordinary expansion loses the native frame and regresses. Original helper, caller and full body restored.
// F402: Four-byte movement/input/state pointer-home lexical identities, seven
// subsets then the complete graph with the velocity identity, 319 each. NOT kept:
// all canonicalize; original names, aligned helper and complete body restored.
// M400: Complete original matrix/position/conversion output defaults, seven subsets and CRT,
// 312/330/323/319/312/330/323/317. NOT kept: matrix default gives native move/input registers
// and first +0x8f at 312, but grows to 1200/1164 bytes and gains only seven; all original producers restored.
// Round 112 (m3 lane 9, fast): both builds end in `mov esp, ebp; pop ebp; ret 8`; retail puts the epilogue
// mid-body with the non-compound shape test and the capsule/flag arms after it. Ours inlines 0x1c4a80 where retail
// calls it (an inline budget or site-frequency effect, perhaps of retail inlining 0xb77d0 here). Tried: the position
// through the existing vector3f_add_scaled 320; case 6 as `0.3f * ticks` 319 (same code); the bounds as
// `x <= 32768.0f` 319 (same code); `*(long *)(state + 4)` at each use instead of object_index 339 at 1192; object_get()
// for the two tail lookups 319 (same code). The move/input registers stay BLOCKED-BY 0x1ec690 (stub in
// src/stubs/bipeds.cpp); M400's matrix default looks like an initialiser that rigid_body_matrix_get overwrites.
// Round 244 (m3 lane 3, fast): the 0x1ec690 stub (its only caller is this function) declared __cdecl, caller-pops as
// retail's callee is, 328 (1180 bytes; input stays EBX, output EDI: the stub's ECX argument is not what picks them);
// 0xb7430's matching body enabled with its stub removed (diagnostic, restored) 319: 0x1c4a80 stays inlined here, so its
// inlining is not from 0xb7430 being a stub. The velocity block on its own object-index read and a second
// `*(long *)(state + 4)` read for the position move (retail reads [state+4] once per inlined helper) 319: the tail then
// has retail's re-read and its lea/object/flags registers, but the count does not move; on it the input flag in shift
// form 330, the shape match as `compound ? a || b : a` 345 (1204 bytes), both 348. All restored.
// MiniMax C (11-17): no new form, no lower score (319): the arguments already sit in retail's homes (the move
// pointer in EAX, the state at +0x8 and the input at +0xc) and only the two pointer registers differ (retail's
// out in EBX and its input in EDI, ours the other way round), which turns every later instruction; the six
// orders of the three aliases do not move them.
// M3 lane 6 r191 (fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH; control 319): stubs are built without
// link-time conventions (docs/DECOMPILING.md), so no stub signature can take the input in EDI as retail's 0x1ec690 does
// (it reads [edi + 0x18] at entry, two stack arguments, callee pops): the EBX/EDI trade needs the real 0x1ec690, whose
// draft is disabled in src/unknown_1eb8a0.cpp. With that trade masked out 298 of 335 aligned instructions still differ,
// from the block layout, the expanded 0x1c4a80 and the hand-written 0xb77d0/0xb7430 bodies. Combinations of forms that
// need no match, all worse: the rate named for its three products 320; the 0x20 flag in shift form 325 (1180 bytes);
// both 330 (1184); both with the rate on the right of each product 330; both with the object index read again for the
// position move 331. BLOCKED-BY 0x1ec690.
// Round 620: the move and input exchange EBX and EDI, and the physics pointer stays in ESI.
// Live shape slot 328, saved shape identity with live virtual accesses 342, direct shape field 331,
// conditional child comparison on the saved identity form 353. Capsule floor first 319,
// single minimum-radius read 319, extracted activity byte 319, typed late parent access 319.
// M3 lane 9 r138 (fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, MATCH each; positional / bytes / aligned /
// register-masked, base 319 / 1176 / 320 / 235): the unparented position move as a file-local forced-inline function
// with 0xb7430's own parameter tests (`if (position)`, `if (physics)`, the keep-partition tests) called with
// constants 355 / 1104 / 299 / 207: 0x1c4a80 is then a call as in retail, whose call sits under 0xb7430's `if
// (physics)` (the test folds away after the expansion but keeps the nested call out of line). The shape flag assigned
// in the two arms of the compound test, non-compound arm first 411 / 1220 / 336 / 204, compound arm first 388 / 1212
// / 268 / 116 (retail's out-of-line arm with `sete al; test al, al`); the position function with the compound-first
// flag 358 / 1140 / 244 / 91; those with the 0x20 flag in shift form 358 / 1140 / 241 / 90. None is keepable without
// a match (the positional count rises). Left on the last: the output/input registers (BLOCKED-BY 0x1ec690), retail's
// null test and single rate load from the expanded 0xb77d0, and the shape re-read from the input at each use of the
// capsule chain. BLOCKED-BY 0xb7430 (disabled: it closes a call cycle) for the 0x1c4a80 call.
// Round 145 (m3 lane 16, fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH; control 319): the component
// and its first rigid body read through the existing havok_component_get / havok_component_rigid_body_get (the body had
// both written out), the capsule helper taking the component typed: 319, the same code (kept). Retail's position
// update loads the rate once and multiplies `rate * v.i`, `v.j * rate`, `v.k * rate` with the base added from memory:
// the existing vector3f_scale into a temporary then the base added 335 (1188 bytes); scaled and added through
// vector3f_add 335; scaled into the position then the base added in place 335 (the compiler loads the base and adds
// the product to it). Still BLOCKED-BY 0x1ec690 for the EBX/EDI trade (its draft sits in another lane's file).
// M3 lane 6 r201 (fast with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, all MATCH unless noted; control 319;
// positional / bytes / aligned-equal of retail's 335 / register-masked equal, base 319 / 1176 / 133 / 216; all restored).
// Diagnostic: with the disabled 0x1ec690 draft switched on in place of its stub, the call is retail's (two pushes, the
// input moved into EDI) but the output takes EBX, the state ESI and the input only EAX: 349, and in that image
// 0x2901e0, 0xb77d0, 0x1c4b00 and 0x1ed340 all lose, so the draft is no shortcut. The existing 0xb77d0 called in place
// of its written-out body 374 / 1076: the call is not expanded (its file is /Ob1) and this function's own return
// becomes `ret 4` (the input then arrives in a register; retail and main return with `ret 8`), so every form with that
// call is off retail's convention (with the forms below 292 / 1128, 312 / 1128, 307 / 1132, 338 / 1100). On main's
// calls: the shape match assigned in the two arms of the compound test, compound arm first (lane 9 r138's form,
// re-measured) 388 / 1212 / 156 / 283; that with the shape read from the input at each use after the match (retail
// re-reads [input + 0x14c] before each call of the chain) 345 / 1224 / 213 / 294; with no shape local at all (the
// field read at every use) 362 / 1224 / 201 / 290. The state read once through the parameter's own address 319 (same
// code as main), on the 345 form 346: the state keeps ESI either way. Retail never gives the state a saved register
// (it reloads [ebp + 8] before the switch, for 0x1e5b50 and for each object index read) and adds 0x10 to that copy
// in place in each case.
// Round 149 (m3 lane 16, fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH; control 319): the capsule
// helper with two exits (`|= 2; return;`) 350 (1200 bytes; the destructor stays expanded, now twice, where retail calls
// 0xdc370 in each arm as the matched 0xa9f70 does); the capsule in its own block with a hit result tested after it
// (0xa9f70's shape) 323; the position products as `rate * v.i`, `v.j * rate`, `v.k * rate` 319 (same code); the body's
// current-shape field read at each use with main's `||`/`&&` 319 (same code); the same as `compound ? (field == shape ||
// field->0x30 == shape) : field == shape` 388 (1212 bytes) but aligned exact 214 -> 206 and register-masked 131 -> 79:
// the compound test with its out-of-line non-compound arm, the velocity block and the position block become retail's,
// while the input loses its register (reloaded from [ebp+0xc]); with the shape also read from the input at each use of
// the type chain and for the capsule (retail re-reads [input+0x14c] before each virtual call) 346 (1224 bytes, aligned
// exact 136, register-masked 55). Left on that: the input register (BLOCKED-BY 0x1ec690), and 0x1c4a80 and the 0xdc370
// destructor expanded here where retail calls both (open: retail also expands 0xb77d0 here, which its /Ob1 file keeps
// a call in this build, or the link's inline threshold sits one level deeper than retail's, as at 0x25d740).
// M3 lane 4 r227 (fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH; control 319; a/s/r = LCS-aligned
// unmatched lines exact / stack-masked / register-masked, control 214/207/131): the active flag as
// `(bool)((flags >> 8) & 1)` 319 (same code: ours already emits retail's `shr ebx, 8; and bl, 1`); that with the 0x20
// input flag in shift form 319 (215/208/131); the countdown stored as `(byte)real_to_long(ticks)` with no `rounded`
// local 319 (same code); the velocity reference declared ahead of the first output store 331; the active flag read as
// the flags' second byte (`object[5] & 1`) 304 at retail's 1164 bytes but 220/212/133 (a byte read where retail
// shifts the dword, so a realignment, not kept). Still BLOCKED-BY 0x1ec690: its draft sits under `#if 0` in a file on
// this round's Avoid list, and no stub convention passes the input in EDI.
// M3 lane 8 r202 (fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH; control 319, aligned 324, register-masked 251):
// the 0x1ec690 stub and its declaration `__stdcall` 317 (aligned 317, masked 242; the EBX/EDI trade stays); on that the 0x20
// flag in shift form 318 (aligned 306), the rate read once 318 (aligned 312), the shape match as `compound ? a || b : a` 349
// (1204 B, aligned 223, masked 123), all four 346 (1208 B, aligned 202, masked 115: the non-compound arm, rate and flag test
// then as retail; the extra 44 bytes are 0x1c4a80 and the capsule destructor expanded where retail calls both).
// Shared case payload 317, with countdown snapshot, separate state scopes, or both 317 each.
// Mode read before decrement 341, separate state scopes with or without countdown snapshot
// 319 each, shared payload with scoped state and countdown declared in the test 318.
// NOT kept: the shared payload reaches 1164 bytes with at most a two-point gain and
// keeps the entry register exchange.
// M3 lane 7 r200 (fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH throughout; control 319): the
// countdown through a byte reference bound to the state's second byte 319 (only the position products' operand order
// moves); the switch byte read into a named long 319 (same code); the input bound by a const reference for the shape
// read 319 (same code); the three aliases declared input first with the state as a const reference to the parameter 319
// (same code); the velocity pointer held through a const reference and tested in place of `&velocity` 319 (the null
// test still folds, operand order only). Still BLOCKED-BY 0x1ec690 (the input in EDI; its draft sits in an Avoid-list
// file this round).
// M3 lane 2 r118 (fast with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH; control 319): the output flag word
// bound once by reference for the shape block's three updates 319; the position base through a const reference to the
// input's point 319; the velocity reference formed from the move parameter instead of the output alias 319 (all the
// same code); case 6 ahead of 4/5 (retail's block order) re-measured 318; the capsule helper plain `static inline` 530
// (968 B, it stays out of line); the position bounds as a negated `||` chain 319, the shape match folded into the `if`
// 319, the active flag through TEST_FIELD_BIT 319, `NONE !=` on the parent test 319 (all the same code). Also
// BLOCKED-BY 0xb77d0 this round: `inline` on its /Ob1 definition (so the link could expand it here as retail does, in
// place of the written-out velocity block) needs src/unknown_0b7740.cpp, another lane's file this round.
// Shared case payload 317, with countdown snapshot, separate state scopes, or both 317 each.
// Mode read before decrement 341, separate state scopes with or without countdown snapshot
// 319 each, shared payload with scoped state and countdown declared in the test 318.
// NOT kept: the shared payload reaches 1164 bytes with at most a two-point gain and
// keeps the entry register exchange.
// M3 lane 1 r141 (fast with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0 and 0x1c4a80, all MATCH each run; control 319 at 1176 B,
// aligned 321, register-masked 236). Still BLOCKED-BY 0x1ec690 (ours; its draft under `#if 0` in src/unknown_1eb8a0.cpp is
// far off and, switched on, loses 0x2901e0, 0xb77d0, 0x1c4b00 and 0x1ed340, rounds 30 / 58 / 138 / 201 above) and by the
// written-out 0xb77d0 / 0xb7430 bodies (0xb77d0's /Ob1 file is another lane's this round; 0xb7430 is still a stub). Forms:
// the velocity pointer as a local read once through its own address, the way the real 0xb77d0 keeps its parameter, 319
// (same code: the null test still folds); that with the shape match as `compound ? (a || b) : a` 335 (1204 B, aligned
// 229, masked 113: round 138's form re-measured, the pointer read changes nothing on it); the input's flag word pointer
// read into a local ahead of the shape block 323 (1180 B); the object index read ahead of the shape block 325 (1180 B);
// the mode byte read into a named long ahead of the countdown 321. Body unchanged.
// MiniMax R (11-20): re-checked, no new form and no lower score (319): retail keeps the result pointer in ebx and the input pointer in edi while this build keeps the input pointer in ebx and the result pointer in edi, so every instruction from the prologue on differs, and the spilled address of the velocity field lands in [esp + 0x20] where this build uses [esp + 0x1c]; replacing the reference bound local with a pointer and reordering the aliases change nothing.
// M3 lane 2 r127 (fast; control 319, aligned / register-masked 320 / 247): the component as
// `(s_havok_component *)g_51e9b8->data + (index & 0xffff)` 319 (same code; retail loads the pool before masking here);
// round 138's `compound ? (a || b) : a` re-measured 335 (1204 B, 228 / 129); the compound test written in that ternary's
// condition with the shape reloaded in its arm 388 (1212 B, 268 / 135: retail's shape block, lane 18's 388 layout); on
// the ternary the 0x20 flag as `(flags >> 5) & 1` 335 and the state read through the parameter at each use 335 (both the
// same code). On the ternary the masked rows left are mostly the expanded 0x1c4a80 (retail calls it from the inlined
// 0xb7430 position move, which is disabled: BLOCKED-BY 0xb7430), the output/input register trade (BLOCKED-BY 0x1ec690)
// and the state pointer held in ESI where retail re-reads it.
// M3 lane 5 r222 (H2M_FAST with 0xb77d0/0x1c4b00/0x1ed340/0x2901e0/0x1c4a80, all MATCH; control 319 at 1176 B, aligned 320,
// register-masked 247): the shape match as `same = current == shape;` then set under `if (!same && compound)` 331 (1184 B);
// the shape pointer not read again after the type call 368 (1180 B); the position rows with the base first and the rate
// on the right in the j and k rows 319; the active flag in shift form 319; `if (shape != NULL)` with the last arm on its
// own line 319 (the last three the same code). Still BLOCKED-BY 0x1ec690 for the output/input registers.
// M3 lane 2 r130 (h2m fast with 0xb77d0, 0x2056e0, 0x1c4b00, 0x1ed340, 0x2901e0 and 0x1c4a80, all MATCH; control 319;
// plain confirmed). Kept: the two object lookups through the existing object_get 319 (same code). Measured, not kept:
// 0xb77d0's definition marked `inline` in its own /Ob1 file and called here in place of its written-out body 319 (the
// link then expands it here as retail does, same code), but the full check loses matched 0x2056e0, which expands it
// too (1390 B against 1265); on that, the position as vector3f_add_scaled(base, &velocity, rate, &position) in place
// of the three written-out rows 315 (1172 B), which without the inline call is 320; the disabled 0x1ec690 draft
// switched on (stub removed) 349, with 0xb77d0 49, 0x1c4b00 133, 0x1ed340 45 and 0x2901e0 29 (round 201's losses
// again); the velocity reference renamed 319 (same code); on the 315 form: the 0x20 input flag in shift form 320, the
// shape match as one ternary on the compound test 383 (1208 B), the active flag through TEST_FIELD_BIT 315 (same
// code), the input's flag word in a pointer local 315 (same code), the current shape read from the body at its first
// use 320. Still BLOCKED-BY 0x1ec690 for the output/input registers.
// M3 lane 6 r225 (H2M_FAST with 0xb77d0, 0x1c4a80 and 0x1c4b00, all MATCH; control 319, aligned 320, register-masked
// 235; the masked rows are the out-of-line arms, the expanded 0x1c4a80 and the state held in ESI): diagnostic, 0xb7430's draft enabled with its stub removed and
// called here for the position move (`function_b7430(object_index, &position, NULL, NULL, NULL, false, true, false,
// false)`) 355 (1104 B; 0x1c4a80 is then a call as in retail, but 0xb7430 itself 109 and matched 0xb75a0 73 on the
// reduced image); the state read through the parameter's own address 319 (same code); a second named state pointer for
// the contact call and the object-index read 319 (same code); diagnostics on the 0x1ec690 stub (its only live caller is
// this function): parameters as (state, output, input) 318, that `__stdcall` 316 (the EBX/EDI trade stays). Still
// BLOCKED-BY 0x1ec690 and 0xb7430.
// M3 lane 16 r180 (H2M_FAST; control 319, aligned 320, register-masked 247; still BLOCKED-BY 0x1ec690): the 0x20-flag block
// behind an early `return` when the flag is clear 319 (same code); the countdown test as `if (state[1])` 320; the object
// index read ahead of the flag test 319 (masked 251); the capsule chain reading the shape from the input at each use 342
// (1200 B); the case-6 countdown declared ahead of the tick value 319 (same code). Re-measured: the compound test as an
// if/else setting the match flag, compound arm first, 388 (1212 B, aligned 268, masked 135). Body unchanged.
// M3 lane 5 r239 (H2M_FAST with 0xb77d0, 0x1c4b00, 0x1c4a80, 0x1ed340 and 0x2901e0; control 319, all MATCH). Reading:
// retail calls the capsule's base destructor 0xdc370 out of line in both capsule arms (`lea ecx, [esp + 0x30]; call`),
// as 0xa9f70 does; ours expands it in the forced-inline capsule helper. Diagnostic, restored at once: 0xdc370 (a
// contributor's) compiled without link-time code generation beside the capsule constructor 0x2de0a0 303 at retail's
// 1164 B (0xa9f70 172 -> 188, then calling 0xdc370 through ECX as retail does), so retail's 0xdc370 sits outside it (a
// placement and flags lead for its owner); with the 0x1ec690 stub `__stdcall` as well 301; with the 0x1ec690 draft
// enabled 334 (its usual losses). The capsule arm written at its only call site with the one-caller helper dropped 307
// at retail's 1164 B (each arm then calls the capsule destructor, retail's shape), but the plain check loses matched
// 0xb77d0 (49), 0x1c4b00 (133), 0x1ed340 (45) and 0x2901e0 (29): 0x1c4b00's linear argument leaves EBX because the
// flag block then gives the velocity ESI (the same four the 0x1ec690 draft loses). On that form: the flag set after a
// block holding the capsule 319 (1148 B); the object index read from the parameter 307 (same code); the arm reading
// the shape from the input 312 (1172 B), every shape test reading it 344 (1192 B); the capsule placement-constructed
// and never destroyed (diagnostic) 325 with the same four losses; with the 0xdc370 diagnostic 307 (losses unchanged).
// Body unchanged; BLOCKED-BY 0x1ec690 and 0xdc370's placement.
// M3 lane 8 r235 (H2M_FAST with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0 and 0x1c4a80, all MATCH; control 319). Why the
// 0x1ec690 draft loses four matches (diagnostics on the draft, restored): with it on, this body's tail holds the object
// index in EBX and the velocity address in ESI at the 0xb7740 / 0x1c4b00 calls (main and retail the other way), and
// 0x1c4b00's linear register argument follows that caller. The draft without its sphere-selection block keeps all four
// (this body 348: move pointer in retail's EBX, but the input in EAX and the state still in ESI); the block reduced to
// a loop computing the clamped radius from a hoisted margin still loses them, the loop with only the subtraction or only
// the clamp keeps them, an empty real body keeps them (305 at 1164 B). Forms: the component through the pool data bound
// to a const reference (data loaded before the mask, as retail) 318; on it the input's shape field bound to a
// `c_z_shape_view *const &` 326 (1188 B), the body's current shape so bound 319, both 331 (1192 B), the tail's object
// index read through the physics parameter 318, the countdown byte bound to a `byte &` 318.
// M3 lane 1 r167 (h2m fast with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0 and 0x1c4a80, all MATCH; control 319, aligned
// 214/202, registers masked 131/119). Retail's case 3 pushes only the output and the state and passes the input in
// EDI, so the input's EDI and the output's EBX follow that callee's register argument, which the stub cannot give
// (still BLOCKED-BY 0x1ec690). Forms: the three byte views declared `*const` 319 (same code); the mode switch's
// default as `break` 343 (1180 B, a range check returns); the tail's object index read at the top 369 (1180 B); the
// shape match as a bool set by a second test 331 (1184 B); the input's flags word through a named pointer 319 (same
// code). Body unchanged.
// M3 lane 11 r168 (fast screen with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0 and 0x1c4a80, all MATCH each run; control
// 319 at 1176 B, aligned 321; body unchanged). Reading: the allocator ranks the move pointer first (175 against the
// input's 93) and it takes EDI because EBX carries a large penalty over its range; retail's case-3 callee takes the
// input in EDI, which is what would turn that choice, so still BLOCKED-BY 0x1ec690. Diagnostic (a forced register
// choice, not source): the move pointer alone moved to EBX gives 296 with the first difference at +0x8f, so 296 of
// the count is layout, the expanded 0x1c4a80 and capsule destructor and the hand-written 0xb77d0 / 0xb7430 bodies.
// Forms: the velocity as a pointer local set at the top and used for the two calls, the test and the products 319
// (same code: this build already reloads that address from its slot into EBX for 0x1c4b00, as retail does); with a
// null pointer local for the angular argument (diagnostic) 319 (same code); the pointer local with the rate named
// once and the products as rate * i, j * rate, k * rate 320; the j and k components read into named locals ahead of
// the products 319 (same code); the pointer local, the named rate and the object index read again for the position
// move 325 (1180 B); the named rate and the second index read alone 325.
// M3 lane 1 r174 (fast screen with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0 and 0x1c4a80, all MATCH each run; control 319
// at 1176 B). Retail reads the shape pointer from the input again in each out-of-line type arm and keeps the state in no
// register (loaded into EAX at the switch and in case 6); still BLOCKED-BY 0x1ec690 (input in EDI). Forms: the velocity
// reference bound ahead of the first store 331; the countdown as `if (state[1]) state[1]--;` 320; the +0x64 vector
// copied from the velocity just cleared 345 (1168 B); the mode payload `state + 0x10` named once for the five calls 317
// (retail's 1164 B, but the add is hoisted ahead of the jump table where retail adds in each case); the velocity
// reference bound only in the flag block 325 (1180 B). Body unchanged.
// M3 lane 3 r317 (H2M_FAST with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0 and 0x1c4a80, all MATCH; control 319 at 1176 B).
// Forms: the mode read into a byte local for the switch 319, the shape local declared `*const` 319, the shape match
// tested directly with no bool 319, the countdown as `state[1] = state[1] - 1` 319 (the same code each); the capsule
// helper as plain `static inline` 530 (968 B: it then stays out of line and the entry changes). Still BLOCKED-BY
// 0x1ec690 (its stub's convention) and the placement of 0xdc370. Body unchanged.
// M3 lane 8 r246 (fast screen with 0x1ec690, 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0xfa100, 0x1c4a80 and 0xb7740).
// Earlier rounds measured the 0x1ec690 draft only against this body; this round tried caller forms on top of it. With
// the draft on and its stub removed: this body 349 (the move pointer in retail's EBX; the input in EAX up to the mode
// calls and EDI after them, the state in ESI, where retail holds the input in EDI from the entry and the state in no
// saved register) with 0xb77d0 49, 0x1c4b00 133, 0x1ed340 45 and 0x2901e0 29 no longer matching. A 32-point grid on
// it (the velocity as a pointer local with a reference bound in the flag block; the object index read again for the
// position move; the rate named with the products as rate * i, j * rate, k * rate; the shape match as an if/else on
// the compound result; the 0x20 flag in shift form): 349 to 384, and the same four stay unmatched at the same counts
// in all 32, so those losses come from the draft's own body (round 235 traced them to its sphere-selection block),
// not from this caller's tail. Retail's tail, for the round that has the callee: the flag is tested in shift form,
// the velocity address is reloaded from its slot into EBX and tested against NULL, the rate is loaded once, the
// object index is read from the state a second time for the position move, and the flag block sits straight after
// the shape match with the other shape arms out of line. Body unchanged; BLOCKED-BY 0x1ec690.
// The case-3 callee now takes input in EDI. The caller keeps it in EAX until dispatch and keeps state
// in ESI. Using the first case's contact record for both axes and dispatch, for settings and position,
// or throughout scored 348 each. Using the setup record for the axes and component, for all available
// fields, or with named move destinations also scored 348 each. Shared scaled-add integration from
// the contact point or setup point scored 353 each (1180 bytes). The aligned 0x94 frame agrees.
// M3 lane 11 r189 (fast screen with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0xb7740 and 0x1ec690; this round's
// baseline 348): KEPT 302 (plain, 1188 B, aligned 227/203 -> 190/180; those neighbours and 0x118700 MATCH): the shape read from
// the input at every use (retail loads it again at each step of its type chain; the local took ESI and pushed the state off
// EAX) 311, plus the rate named once for the three position rows (retail loads it once) 302. Forms: only the type arms reading
// the input 319; the 0x20 flag in shift form 311 (same code); the match without the `same` bool 311 (same code); the compound
// test as an if/else reading the body pointer in each arm 323 (1224 B), with the rate 321, also with the shift test 327; the
// state argument and the object index read through the parameter 311 each (same code); the rows with the rate second 302 (same
// code); the existing 0xb77d0 called 339 (1100 B); the shape match as one conditional expression 351, with the shape local
// 333, as an if/else on a bool 344.
// M3 lane 2 r174 (fast screens with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0xb7740 and 0x118700, all MATCH;
// control 302 at 1188 B, aligned 341). Lead (match-only: a flag set inside a test): the shape held in a local for the
// null test and the two compares, and the match written as an if/else on the compound test (`same = current == shape
// || child == shape` in the compound arm, `same = body shape == shape` in the other) 327 (1224 B) but aligned 341 ->
// 118: the whole shape section is then retail's instruction for instruction (the compound test branching to the
// non-compound and capsule arms placed after the epilogue, the shape in ESI across the virtual call); with case 6
// placed ahead of cases 4 and 5 (retail's block order) 316 (aligned 110). Retail's register-argument setup at 0x1fc4b0
// (ECX input, then EDX output) and at 0x1e5b50 (ECX state, EAX input, ESI output) is last-declared first: declaring
// 0x1fc4b0 (tracked, output, state) and 0x1e5b50 (output, contact, state), definitions, declarations and calls
// together, gives both setups exactly with both callees still matching: 300 alone (aligned 339, under the bar), on the
// 316 form 312 (aligned 106). Left on that form: the state in ESI through the switch (retail keeps it in EAX and
// reads the parameter again for 0x1e5b50; the allocator gives the state's head piece ESI at priority 66 with ESI free),
// the 0x20 flag tested with a byte test (retail: dword load, shr 5, test 1), retail's NULL test of the velocity
// pointer, and the flag block's tail, which is 0xb7430 (the object move, a stub here) expanded with constant
// arguments: its 0x1c4a80 call is decided inside it and stays out of line in retail, where ours calls 0x1c4a80 with
// constants and expands it (a diagnostic that keeps that call out of line: 316 at 1116 B). Also: the state bound by
// `byte *const &` to the parameter 302 (same code), with the shape local 315; case 6 ahead of cases 4 and 5 alone 296
// (statement order, under the bar); the object index read again for the position part (on the 312 form) 317, the
// state still in ESI. BLOCKED-BY 0xb7430 (its matching body is held back for the call cycle that costs 0xb75a0).
// M3 lane 3 r335 (fast screens with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0xb7740 and 0x118700, all MATCH;
// control 302). With 0x1ec690 written the output is in EBX and the input in EDI as retail; the first difference is the
// state pointer, held in ESI through the switch where retail loads it into EAX for the countdown and the cases and reads
// the parameter again for 0x1e5b50. A forced-ranking search moving the state's priority (down, to the bottom, up) leaves
// 300 each time, so its register is not decided by its ranking. Forms: 0x1fc4b0 as (tracked, output, tracking state) and
// 0x1e5b50 as (output, contact, state), from retail's register setup at both calls, re-measured 300 (both callees
// MATCH; two points, not kept); on that, the state local declared just before the countdown with 0x1e5b50 and the object
// index reading the parameter 300 (same code); the input shape in a local for the null test and the two compares 315
// (1192 B); the countdown through a `byte &` 312 (1196 B); case 6 ahead of cases 4 and 5 re-measured 296 (1192 B,
// a statement order). Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 1 r193 (fast screens with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0xb7740 and 0x118700, all MATCH;
// control 302). Retail loads the state parameter from its home at the countdown, for 0x1e5b50 and at both object-index
// reads, and never colours it. The state local in a block around the countdown and the switch with the later uses
// reading the parameter 302, the state local `byte *const` 302 (same code each: the reads merge). Kept (same code, 302):
// the velocity's squared length through the existing dot3f, whose body it was. The position rows through
// vector3f_add_scaled 302 (same code, not applied). Still BLOCKED-BY 0xb7430.
// M3 lane 14 r186 (fast screens with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0xb7740 and 0x118700, all MATCH;
// control 302). Allocator reading (own words): the state's head piece runs from the countdown to the 0x1e5b50 call
// across the case calls, where ESI is the only register still free, so it takes ESI whatever its ranking; retail's
// state never holds a callee-saved register there. Forms: no state local, the parameter cast at every use 302; the
// velocity as a pointer local (tested and passed as itself) 302; both 302; the case 6 tick count stored straight from
// real_to_long with no named locals 302 (same code each); the countdown as `!= 0` with a post-decrement 303.
// M3 lane 3 r342 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1c4a80 and 0xb7740, all MATCH; control 302, 190 rows unmatched
// when the listings are aligned). Reading: retail holds the state in EAX from the countdown through the switch (each case
// adds 0x10 to it) and reads the parameter again for 0x1e5b50, so the state never lives across a call there. Forms: the
// shape pointer not read again from the body after the type call (retail reloads its own spilled copy) 301 (a point,
// not kept), the same with the child read by index 301 (same code); the state taken through a constant pointer to the
// parameter (`void *const *`, read at each use) 302 (the same code: the address does not escape, so the reads merge);
// the countdown test as `!= 0` 303. A forced-ranking search over cuts and picks did not finish (its link hung).
// Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane GA r62 (25 untried fast trials across 3 batches with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0xb7740,
// 0xb77d0 and 0x118700 MATCH; control 302 at 1188/1164 B, +0x8f, aligned 340, masked 312; body unchanged). A `shape` local
// with a single-init ternary `bool same = (current->v5() == 0x17) ? ... : ...` moves the shape/capsule arms into retail's
// post-epilogue order (327 at 1224 B, aligned 118, masked 76); adding `(bool)((... >> 5) & 1)` (retail's `shr 5; test cl, 1`,
// alone 318 / TEST_FIELD_BIT 318), a ternary capsule radius `g_47f05c > r ? g_47f05c : r` (alone 302, aligned 329), `case 6`
// ahead of `4/5`, and a separate move `object_index` read reaches 312 at 1232/1164 B (aligned 80, masked 54; without the
// second object read 313, aligned 96; without case 6 reorder 323), leaving the +68 B gap entirely to auto-inlined 0x1c4a80
// (+48 B via disabled 0xb7430) and 0xdc370 (+20 B). Other trials on that form: negated 0xb7430 bounds 311 (with input-first
// position add 311), velocity * rate 312, shifted active flag 312, two-exit capsule helper 346 (on HEAD 334, +shr5/MAX 349),
// dropping `vector3f &velocity` 331 (on HEAD 326), calling 0xb77d0 out of line 273 at 1140 B (on HEAD 339, changes ret 8 to
// ret 4 and breaks matched caller 0x118700). Other HEAD trials: case 6 ahead of 4/5 296 (-6, under bar; +MAX 296, +shr5 306),
// separate move object_index 307, typed physics struct 302, inlining c_z_capsule_temp directly 352 (breaks 0x1eb6f0/0x1c4b00/
// 0xb77d0), dropping `default: __assume(0)` 354. Still BLOCKED-BY 0xb7430 (and inlined 0x1c4a80/0xdc370).
// M3 lane 5 r284 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1c4a80, 0xb7740, 0xb77d0, 0x1c4b00 and 0x118700, all MATCH;
// control 302). The velocity block as a call to the existing 0xb77d0 with `inline` on its definition (so the link can
// expand it here as retail does) 312 (1196 B; 0x2056e0 then 434 and 0x118700 6, so not keepable anyway); the same call
// without `inline` 339 (1100 B, it stays a call). The countdown and the mode switch as a file-local inline taking the
// state as its own parameter (so that value would end inside the switch, as retail's does) 422 (1045 B: it stays a
// call), as `__forceinline` 302 (same code: the parameter copy merges with the state), that with the inline 0xb77d0
// 312. Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 13 r192 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1c4a80, 0xb7740, 0xb77d0, 0x1c4b00 and 0x118700, all MATCH;
// control 302): diagnostic, 0x1e5b50 given the parameter while the switch reads the state local 302 (same code: the reads
// merge); the cases' data pointer named once ahead of the switch 315 (1180 B); the countdown as `!= 0` with a
// post-decrement re-measured 303; the position through the existing vector3f_add_scaled (the vector header included),
// with and without the rate local, 302 (same code, not applied: no gain for a new include in this file). Still
// BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 6 r286 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1c4a80, 0xb7740, 0xb77d0, 0x1c4b00, 0x118700 and 0x1eb6f0, all
// MATCH in every run; control 302 at 1188 B, 341 rows unmatched when the listings are aligned; body unchanged). New form:
// the 0x20 flag read as a one-bit bit-field after five low bits gives retail's test (dword load, `shr ecx, 5`,
// `test cl, 1`): alone 312 at 1196 B (the 8 bytes are retail's; the count rises with the shift, so not kept). On the
// shape-local form (the shape in a local for the null test and the compares, the match one conditional on the compound
// test; re-measured 321 at 1220 B, aligned 135) the bit-field takes the aligned count to 118 (327, 1224 B), and with case
// 6 ahead of cases 4 and 5 to 110 (316): these are the 327/118 and 316/110 numbers recorded above. Other forms: that
// conditional straight in the `if` with no named bool 328 (1224 B, aligned 139); the rate read at each position row
// with no local 311 at 1196 B, velocity-first 311, velocity-first with the local 302 (same code); on the 316 form the
// rate without its local 312 (aligned 121, worse). The state (own words): its first piece is the countdown, the switch
// and the 0x1e5b50 argument at priority 66 and takes ESI; the shape is one candidate of priority 40 (its definition and
// null test 28, the type-call block -6, the three compares 6, 8 and 8). Diagnostics (reverted): a test that does not
// read the state placed between the switch and the 0x1e5b50 call 353 (1236 B, the state still in ESI: an unreferenced
// block does not end the piece); `default: __assume(0)` first in the switch 316 (same code); a forced-ranking
// diagnostic placing the shape above the state's piece 316 (same code: the two share ESI already, the state's last use
// comes ahead of the shape's load). So neither ranking nor block layout gives retail's state (EAX through the switch,
// the parameter read again for 0x1e5b50). 0x1e5b50's parameter order was not tried here (its file belongs to another
// lane). Still BLOCKED-BY 0xb7430.
// The state still enters ESI at +0x8f. Separate timed dispatch 349, reset-or-decrement 352, reset before dispatch 351,
// tracking modes first 361, two dispatch families 320, root-or-child selection 316, and indexed inclusive bounds 306.
// Scalar absolute bounds 296. NOT kept: indexed absolute bounds 273 at retail length, with a rejection flag and an
// x87 fabs loop where retail tests both signed limits for each coordinate with six scalar SSE comparisons.
// M3 lane 16 r234 (H2M_FAST with 0x1e5b50, 0x1fc4b0, 0x1c4a80, 0xb7740, 0xb77d0, 0x1c4b00 and 0x118700, all MATCH
// unless noted; control 302 at 1188/1164 B, aligned 341, masked 312). Retail calls 0x1c4a80 with two pushed zeros (the
// expanded 0xb7430 decided that call before its constant arguments folded); ours passes the same constants and the link
// expands it. Forms: the position move as a call to the existing 0xb7430 (its stub here) 488 (944 B); that with the
// velocity block as a call to the existing 0xb77d0 582 (856 B; 0x118700 146); the state local declared just before
// the countdown 302 (same code: the head piece still takes ESI). Reading: retail's ESI carries the output into the
// 0x1e5b50 call and then the input shape; its state is read from the parameter's home at the countdown, for 0x1e5b50
// and at both object-index reads, as an address-exposed parameter would be. 0xb7430's draft loses seven matched
// functions when enabled (its note), so still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 8 r276 (H2M_FAST with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0xb7740
// and 0x118700, all MATCH unless given; control 302 at 1188 B, aligned 341). The capsule arm written at its call site
// (the one-caller helper dropped, a shape local) 351 at 1188 B, reading the shape from the input at each use 352: both
// lose 0xb77d0 49, 0x1c4b00 133, 0x1ed340 45, 0x2901e0 29, 0x1eb6f0 31 and 0x118700 92, now that 0x1ec690 is live too.
// The 0x1c4a80 flag written as 0xb7430 computes it (`&position == NULL`, as 0xe24f0's lead) keeps that call out of
// line: 316 at 1116 B; with the object index read again from the state for the move block (retail reads it twice)
// 300 at 1132 B. LEAD 250 at retail's 1164 B (aligned 89; held as a patch; match-only: an always-false address test,
// a re-read into the same local and a flag set in an if/else): those two plus the shape in a local and the match set
// in an if/else on the compound test (the compound arm `same = current == shape || child == shape;`, the other `same
// = field == shape;`) give retail's whole shape section and its 0x1c4a80 call; the match as a ternary 256 (1172 B);
// without the re-read 265 (1148 B); with the 0x20 flag in shift form 243 (1172 B, aligned 87). Left on the lead: the
// state's ESI piece at the head, retail's velocity null test (`test ebx, ebx`, from the expanded 0xb77d0), the rate
// and position load order, and the capsule destructor, expanded here where retail calls 0xdc370 in each arm (its
// placement; the function is a contributor's). A forced-ranking search of 12 decisions on main: best 313 (one range
// cut, instruction distance 373 -> 320). Body unchanged.
// M3 lane 6 r291 (fast screen with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0x1e5b50, 0x1fc4b0, 0x1eb6f0,
// 0xb7740 and 0x118700, all MATCH unless given; control 302; body unchanged). On r276's 250 lead (rebuilt, 1164 B,
// aligned 89): case 6 written ahead of cases 4 and 5 (where retail lays it) 239 (aligned 82); the velocity as a pointer
// local 250 (same code: its NULL test still folds). On 239: the 0x20 flag as a one-bit field of the flags dword read
// through TEST_FIELD_BIT 237 (1176 B; retail's `mov ecx, [eax]; shr ecx, 5; test cl, 1`); on that, the rate read
// before the object index is read again 232 (1172 B, aligned 57; the re-read after the position the same); then the
// capsule radius as `if (g_47f05c > reduced) radius = g_47f05c; else radius = reduced;` 233 (aligned 47: its rows are
// then retail's). LEAD 233, held as a patch (match-only, as r276's). On it, the same code: x as `velocity.i * rate`,
// y and z so too, the radius as a ternary; the range test as a negated or-chain 233 (aligned 59); the capsule helper
// as plain `inline` or as a plain static 511 (988 B: the helper becomes a call); the velocity block as a call to
// 0xb77d0 331 (it stays a call; 0x118700 146). A forced-ranking search of 24 decisions on the 239 form: best 238.
// Left on the lead: the state's ESI piece at the head (retail never gives it a register: its countdown load stays in
// EAX through the dispatch and each case adds 0x10 to it), the velocity NULL test (retail expands 0xb77d0, whose
// parameter stays on the stack), the first position product's operand side, the range test's reload order, and
// 0xdc370 (the capsule's base destructor, a contributor's), called in retail but expanded here inside the
// `__forceinline` capsule helper.
// M3 lane GA r74 (16 clean compiled fast trials across 2 batches with 14 peers MATCH; control 302 at 1188/1164 B,
// al=313, mk=303; body unchanged): `case 6` ahead of `case 4/5` (retail's `0x1e56b5`/`0x1e56ee` order) 296 (`1192 B`,
// -6 under keep bar; + `MAX(g_47f05c, reduced)` / inline `real_to_long` / `0xb7430` negated range 296 each; + inline dot
// dropping `&velocity &&` 301); `(bool)((**(dword const **)(input + 8) >> 5) & 1)` alone 318 (`1200 B`); flag-free
// ternary compound-shape check with 4-use `shape` local (no `bool same` flag) 333 (`1228 B`, `al=180, mk=79`; using
// `shape` everywhere 313, `1208 B`, `mk=87`), combined with `case 6` + `(bool)((... >> 5) & 1)` + `MAX` 317 (`1236 B`,
// `al=163, mk=64`, matching the shape, capsule and tail blocks verbatim; dropping `state` alias / `point_offset_along_vector`
// / negated range / inline dot all 317 same code); smaller plain `inline bool` capsule helper stays out of line 381
// (`1112 B`). Still blocked on disabled `0xb7430` (`0x1c4a80` expands +72 B), `0xb77d0` inlining, `0xdc370` expansion
// inside `__forceinline`, and `state` in ESI at `+0x8f`.
// M3 lane 11 r211 (H2M_FAST with 0x1e5b50, 0x1fc4b0, 0x1c4a80, 0xb7740, 0xb77d0, 0x1c4b00, 0x118700, 0x1eb6f0, 0x1ed340
// and 0x2901e0, all MATCH; control 302). Diagnostic, reverted at once: the state read again through the parameter for the
// 0x1e5b50 call and the object index as a volatile read 373 (1200 B, first difference +0xe), so the state's register is
// not the bulk of the count. Forms: the capsule's matrix declared ahead of the capsule 302; the radius as if/else on a
// `reduced` local alone 302; the clamp written in the capsule's constructor argument 302; that if/else with case 6
// ahead of cases 4/5 296 (1192 B, under the bar); the parameter itself passed to 0x1e5b50 and read for the object index
// 302 (the same code where 302). Body unchanged; still BLOCKED-BY 0xb7430.
// M3 lane 4 r312 (fast screen with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0xb7740
// and 0x118700, all MATCH unless given; control 302 at 1188 B, aligned 341). Reading: retail loads the state from its
// parameter slot into EAX once for the dispatch (each case adds 0x10 to that EAX) and reads the slot again for 0x1e5b50,
// where ours holds it in ESI from the head through that call. On main, the state as a reference bound to the parameter
// (plain or const) 302 (same code); the parameter's address taken and read back through it, as 0xb77d0 does with its
// linear velocity, with the state a reference to it 303. On r291's 233 lead (rebuilt: 1172 B, aligned 47): the two
// reference forms 233 (same code); the address-taken parameter 234 (aligned 43: the first position product then takes
// retail's operand side, `movaps xmm0, xmm2; mulss xmm0, [ebx]`, but the state keeps ESI at the head); the velocity
// passed through an address-taken pointer local, as 0xb77d0 keeps its parameter, 233 (same code: its NULL test still
// folds; 0x118700 6), with the address-taken parameter 234. Left on the lead: the state's ESI piece, the velocity NULL
// test, the range test's reload order and 0xdc370's calls. Body unchanged.
// M3 lane 1 r215 (fast screen with 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80, 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0xb7740
// and 0x118700, all MATCH unless given; control 302). The input's shape in a named pointer tested and read at every
// shape use 353 (1180 B), declared inside the shape test's block 353, with case 6 ahead of cases 4 and 5 352; the
// velocity as a `vector3f *` local instead of the reference 302 (same code); the object index read from the state
// ahead of the dispatch (a diagnostic of the state's range) 381 (1200 B, 0x118700 21). Still BLOCKED-BY 0xb7430
// (0x1c4a80's third retail caller, disabled, so this build expands 0x1c4a80 here). Body unchanged.
// M3 lane GD r16 (10 source trials + 6 pragma diagnostics with 0x1e5b50, 0x1fc4b0, 0x1c4a80, 0xb7740, 0xb77d0,
// 0x1c4b00, 0x118700, 0x1eb6f0, 0x1ed340 and 0x2901e0 all MATCH each run; control 302 at 1188/1164 B, 345/335 insns,
// al 342, mk 313; body unchanged): source trials on main: typed `c_z_capsule_temp const *` fields (as in 0xa9f70) 302,
// `length_sq3f(&velocity)` 302, `point_offset_along_vector` 302, shifted active flag `(bool)((... >> 8) & 1)` 302,
// typed state struct 302 (same code each); scoped capsule block (as 0xa9f70) 307 (`1192 B`); `__forceinline bool`
// capsule helper 307 (`1192 B`); tiny 2-stmt plain `inline bool` capsule helper (moving margin/radius/matrix out) 381
// (`1120 B`, stays out of line); typed `s_biped_physics_move` struct 312 (`1196 B`); shared `object_index & 0xffff`
// slot index in move block 328 (`1208 B`, `mk 235`). Pragma diagnostics (not kept: new `#pragma`): file-scope
// `#pragma inline_depth(1)` (or `(0)`) around `capsule_update_1e55d0` stops `0xdc370` expansion and reproduces retail's
// exact 13-insn two-branch `call 0xdc370` block (297 at `1184 B`, `al 333, mk 304`; with 2-exit return 292 at `1180 B`,
// hoists `lea`; `#pragma auto_inline(off)` 514 at `984 B` un-inlines helper; `#pragma inline_depth(1)` around `0x1e55d0`
// 302); combined with r291's 233 lead gives **225 at retail's exact `1164/1164 B` (`333/335` insns, `al 38, mk 19`, 0
// bad peers; held as a diagnostic lead)**. Still BLOCKED-BY `0xb7430` / `0xb77d0` / `0xdc370` / state ESI.
// M3 lane 16 r241 (fast screen with ten matched peers; control 302, 1188/1164 B). The output pointer and the input now
// take EBX and EDI as retail; the state parameter stays one range from the countdown through the 0x1e5b50 argument
// (ESI), where retail ends it at each case's call and reloads the parameter's home for the 0x1e5b50 argument and the
// object-index reads (a range split; a forced-ranking search does not reach it). Forms: round 291's 233 lead
// re-measured 233 (1172 B); on it the 0x1e5b50 argument read through the parameter's address 233 (same code), a second
// pointer from the parameter for that argument and both object-index reads 233 (same code), the countdown and switch
// written on the parameter with `state` set only afterwards 233 (same code); on main the parameter-address read 302
// (same code); on the lead the position stored to the object as three component stores 228 (1168 B, rows worse:
// retail copies it as three dwords). Copy propagation merges every spelling of the state into the one parameter.
// Still BLOCKED-BY 0xb7430.
// M3 lane GD r21 (20 compiled untried fast trials across 3 batches with 12 matched peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0,
// 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 all MATCH unless noted; control
// 302 at 1188/1164 B, +0x8f, al=348, mk=313; body unchanged). Two pragma-free structural breakthroughs: (1) moving the whole
// `if (INPUT_SHAPE(input))` block into `static __forceinline void shape_block_1e55d0` (replacing `capsule_update_1e55d0`)
// keeps `0xdc370` as an out-of-line call in both capsule arms with zero `#pragma` and zero bad peers: on HEAD 297 (1184/1164 B,
// al=339, mk=304, -5 under bar; + `case 6` ahead of `4/5` 286 at 1184 B, match-only order+helper); (2) storing
// `*(vector3f *)(out + 0xc) = *g_4687a4;` before binding `velocity` stops the compiler proving `&velocity != NULL` and recovers
// retail's `test ebx, ebx; je` null check without changing `0xb77d0` (on HEAD 318 at 1200 B, bound after store or after init).
// Combined on r291's match-pursuit lead (held as a patch, zero `#pragma`, 0 bad peers): `shape_block_1e55d0` alone 226 (1164 B,
// 332/335 insns, al=64, mk=25; same with `dispatch_1e55d0` 226 or inline `0xb7430` helper 226); + `*(vector3f *)(out + 0xc) =
// *g_4687a4;` before binding `velocity` (after switch without extra helper, via `init_and_dispatch_1e55d0`, or as a tail
// pointer) 61 at retail's exact 1164/1164 B (341/341 insns, al=53, mk=14; with inline `0xb7430` helper 151 at 1168 B); +
// address-taken `physics` parameter 60 (1164/1164 B, 341/341 insns, al=51, mk=12, 0 bad peers: all 233 insns from `0x1e5702`
// through `0x1e5a3e` match masked retail verbatim, leaving only `state` in `ESI` across `+0x8f..0x1e56fb`, call-arg setup
// order and one `xmm0`/`xmm1` reload swap). Other HEAD trials: direct capsule + `__forceinline` tail 351 (6 peers lost; on
// mp233 299, 6 lost), `0x1e5b50` duplicated in every case 396 (1252 B), typed state with inline getters 302 (same code),
// `init_output` `__forceinline` 318, separate `case 4`/`case 5` after `case 6` 317, `__forceinline` `0xb77d0` with
// `&linear_velocity` 312 (0x118700 6; + getters + `case 6` 301, 0x118700 6). Still BLOCKED-BY 0xb7430 and state ESI.
// M3 lane 8 r287 (fast screen with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0,
// 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 302 at 1188 B). The allocator ranks the state's piece from
// the countdown through the 0x1e5b50 argument at 64, referenced in every block it spans, so it takes ESI. Forms: a named
// `mode_data = state + 0x10` for the five case arguments 315 (1180 B), with case 6 ahead of cases 4 and 5 318; the mode
// read into a `long` for the switch 302 (same code); the countdown through a `byte &` bound to `state[1]` 312 (1196 B);
// the countdown as `if (state[1] != 0) state[1]--;` 303. Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane GB r85 (56 compiled fast trials across 7 batches with 12 peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80,
// 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 MATCH unless noted; plain-confirmed
// across 34 VAs including src/unknown_1e67a0.cpp, src/unknown_1fc2f0.cpp and flippers, 31/31 matched peers MATCH,
// 0x1e5bb0 unchanged 111; baseline 302 at 1188/1164 B, +0x8f). Lane form 262 (-40; plain-confirmed at 1192/1164 B, +0xbb,
// al=158, mk=127): (1) 0x1e5b50 reordered to `(const byte *state, s_contact_dispatch_output *output, const byte *contact)`
// (definition in src/unknown_1e67a0.cpp, declarations and calls updated; retail 0x1e56fb..0x1e5702 sets up
// `mov ecx, [ebp+8]; mov eax, edi; mov esi, ebx; call 0x1e5b50`; uniquely among all 6 parameter permutations forces
// `state` out of ESI into EAX across the switch, alone 281 at 1192 B, +4 B from retail's two `[ebp+8]` reloads plus
// 2 B jump-table pad `mov edi, edi`; `(state, contact, output)` and `(contact, state, output)` 283 with swapped ESI/EAX
// setup; `(output, contact, state)` 300 and `(output, state, contact)` stay in ESI); (2) 0x1fc4b0 reordered to
// `(s_tracked_point *tracked, s_tracking_output *output, s_tracking_state const *state)` (definition in
// src/unknown_1fc2f0.cpp; retail 0x1e56ee..0x1e56f6 sets up `push eax; mov ecx, edi; mov edx, ebx; call 0x1fc4b0`,
// alone with 0x1e5b50 281, with case 6 drops 264 -> 262); (3) `case 6` placed ahead of `case 4`/`case 5` (matching
// retail 0x1e56b5/0x1e56ee fall-through and matched sibling 0x1e5b50). All 104 instructions from 0x1e55d0 through
// `call 0x1e5b50` now match retail verbatim. HELD match-pursuit lead (score 2 at retail's exact 1164/1164 B, +0x29c,
// al=2, mk=0, 0 bad peers, zero `#pragma`, zero `volatile`, held as a patch; NOT kept: always-false `&position == NULL`
// for disabled 0xb7430, address-taken `physics` parameter, one-caller `shape_block_1e55d0`): kept changes plus
// `shape_block_1e55d0` (flag-free ternary `same`, keeping 0xdc370 a call), `*(vector3f *)(out + 0xc) = *g_4687a4;`
// before binding `velocity` (recovering `test ebx, ebx`), `TEST_FIELD_BIT` on `0x20`, `void *const *physics_ref = &physics;`,
// and `&position == NULL` match 339/341 instructions (only one swapped `movss xmm3, [esp+0x2c]; movss xmm0, [esp+0x24]`
// after `call 0xb87b0`; without `physics_ref` 34 at +0x175, al=5, mk=3; without `&position == NULL` via 1- or 2-level
// `__forceinline` move helper 214 at 1224 B, plain `inline` 377 at 972 B). Other trials: on kept 262: `shape_block_1e55d0`
// with HEAD shape 262 (al=140, mk=124), with retail ternary shape 266 (1212 B, al=53, mk=37), `+ TEST_FIELD_BIT` 277
// (1204 B), rate second 262; on the 60 lead before 0x1e5b50 reorder: `state += 0x10` in cases 106/110, `default: break`
// 315, `__forceinline` switch 106, `mode_data` helper 304, `thiscall` 61, non-`__stdcall`/reordered 0x1e55d0 params 106
// (loses 0x118700), 0x1e5b50 permutations 56/56/4/4/2; on the score-2 lead: `__forceinline` move / `point_offset_along_vector`
// / `point3f *` / inverted bounds / `x,y,z` init / top `position` / input-first add / `velocity * rate` / `vector3f_add_scaled`
// / `real pz, py, px` decl all 2, compute `z,y,x` 161, `pz,py,px`/`px,py,pz` bounds 173, `object_get` before position 73.
// Still BLOCKED-BY 0xb7430 (disabled; expands 0x1c4a80 and sets post-0xb87b0 reload order) and 0xdc370 expansion.
// Machine 3 review (GB r85): kept (1) and (2), the parameter orders shown by retail's call setup: 281 in the full
// check, 0 lost. (3), the `case 6` move, is case order (match-only) and is left as main had it: 281 -> 262 with it.
// M3 lane GD r27 (13 compiled untried fast trials on the 281 base with 12 peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0,
// 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 all MATCH each run;
// control 281 at 1192/1164 B, +0xbb; body unchanged): `*(vector3f *)(out + 0xc) = *g_4687a4;` before binding
// `velocity` (as ref or ptr, recovering `test ebx, ebx; je`) 292/292 (1200 B); uniform `shape` local at all uses
// with ternary 286 (1208 B, mk 85), with if/else 280 (1204 B, mk 81, under bar); uniform `INPUT_SHAPE` ternary
// 319 (1224 B, mk 92); velocity store-before-bind + uniform `shape` ternary 289 (mk 83), + `TEST_FIELD_BIT` on
// 0x20 294 (as ptr 294, with if/else 288 mk 79, with `INPUT_SHAPE` 317 mk 81); direct `*(long *)(state + 4)` at
// every use 300 (with store-before-bind + shape + TFB 303); replacing `capsule_update_1e55d0` with
// `shape_block_1e55d0` (uniform `shape` local) + store-before-bind + TFB 279 (1208 B, mk 70, matching 0x1e5707..
// 0x1e5762 and the capsule calls verbatim, leaving the single `object_index` spill at [esp+0x18] before 0xb7740
// plus expanded 0x1c4a80 shifting the tail). Still BLOCKED-BY 0xb7430.
// M3 lane 7 r283 (fast screen with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0,
// 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 281 at 1192 B). Reading: retail reads the object index from
// the state again (through the parameter's home) for the position move, the shape of 0xb7430 expanded with its own
// index argument. Forms: that second read as a `moved_index` local for the move part 286 (1196 B); the shape match as one
// conditional on the compound test with the body's shape read in each arm 313 (1220 B); the velocity bound as a pointer
// with a plain pointer test 281 (same code: the null test still folds); the compound test read straight from the body
// ahead of the `current` local 286 (1196 B); the input local declared ahead of the state local 281 (same code). Body
// unchanged.
// M3 lane 8 r291 (fast screen with 0x1e5b50, 0x1fc4b0, 0xb77d0, 0x1c4b00, 0x1ed340, 0x2901e0, 0x1c4a80 and 0xb7740;
// control 281): the capsule arm written at its call site with the one-caller helper dropped re-measured 334 (1188 B; the
// same four callees lost); the 0x20 flag test as `(bool)((flags >> 5) & 1)` 296 (1204 B); one shape local for the outer
// test and both compares with the match flag set by an if/else on the compound type 299 (1224 B), with main's match
// expression 288; the position through the existing point_offset_along_vector 281. Body unchanged.
// M3 lane 12 r241 (fast screen with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 281 at 1192/1164 B, +0xbb; body unchanged). The
// r291 lead (233 then) rebuilt on the current body, which already has r85's two parameter orders: 201 at 1176 B, and only
// 12 of our 336 instructions differ once the listings are aligned (main: 174 of 346). With the velocity store written
// ahead of the reference binding as well, 79 at 1180 B (first difference +0x173, 12 of 338 aligned; retail's
// `test ebx, ebx` on the velocity pointer is back). Held as a patch; every part is a match-only form (case 6 ahead of 4
// and 5, the match flag set by an if/else on the compound test, the one-bit field read of the 0x20 flag, the capsule
// radius as an if/else, the object index read again for the move, the store ahead of the binding) or the always-false
// `&position == NULL` argument that stands in for the disabled 0xb7430. What is left on the 79 form, in order: the x
// product (retail copies the rate and multiplies by the velocity's i from memory, `movaps xmm0, xmm2; mulss xmm0, [ebx]`,
// while j and k are loaded into their own registers and multiplied by the rate; ours loads all three); the three
// position reloads after the 0xb87b0 call (retail x, y, z; ours z, y, x); the capsule's destructor at both exits of
// the capsule arm (retail calls 0xdc370, ours expands it: most of the 16 extra bytes). Forms on the 79 lead: products written velocity first
// 79 (same code); x rate first with y and z velocity first 79 (same code); the rate read from the global in each product
// with no local 178 (1176 B, three memory multiplies), either operand order. A forced-ranking search of 30 single
// decisions on the 79 form (float priorities, register picks and range cuts) found none below 79, so the x product and
// the reload order are not one priority or one pick apart. Still BLOCKED-BY 0xb7430 (the 0x1c4a80 call) and the
// 0xdc370 expansion.
// M3 lane 16 r249 (reduced-image screens with 0x1e5b50, 0x1fc4b0, 0x1c4a80, 0x1c4b00, 0xb7740, 0xb77d0, 0x2056e0, 0x118700
// and 0xb77d0's other callers; control 281 at 1192 B; body unchanged). Aimed at the two written-out callee bodies.
// (1) 0xb77d0 marked `inline` on its definition and called here for the velocity block 286 (1196 B); 0x2056e0 then
// expands it too (434 at 1390 B), and the cause is the `for` over the three axes ahead of its call: with that loop as a
// `while` 0x2056e0 matches again with the helper still `inline`. 0x118700 (which does not call it) is 6 in every screen
// with the `inline`. (2) On that, 0xb7430's disabled body switched on and called for the position move, the object
// index read from the state again for it: 266 (1140 B); with one index local for both calls 282 (1124 B). The expanded
// move then gives retail's rows from the object lookup to the last call: the 0x1c4a80 call with its two pushed zeros
// and the x, y, z reloads after 0xb87b0. (3) With no velocity reference, the field address written at each use 277
// (1148 B) and with the 0x20 test in shift form 275: the move parameter then leaves EAX for the stack, so the reference
// stays. (4) On (2): the velocity store written ahead of the reference binding and the 0x20 test in shift form 258
// (1148 B); with case 6 ahead of 4 and 5 and the match flag set by an if/else on the compound test 100 (1180 B, the
// capsule destructor still expanded); with the whole shape block in one always-inline helper 50 at retail's 1164 B;
// with the state read once through the physics parameter's address 18 at 1164 B (first difference +0x1cd). Left on the
// 18 form: the expanded 0xb77d0's squares load j, k, i (retail i, j, k), the reloads after 0xb87b0 come y, z, x, and
// two register picks inside the expanded move, whose own body differs in the reduced image. The reference declared in
// the tail block 50, with one case-6 local as well 50 (the x product follows the pointer's symbol phase, and only the
// address-taken parameter moved it). Held as a patch: `inline` on 0xb77d0 is match-only, and 0xb7430 switched on still
// loses 0x1d0c20, 0x1d1b60, 0x1d3fc0, 0xe1c40, 0x115b10, 0x275380 and the layout flippers 0x24cf66 and 0x185be0 in a
// listed plain check, the same with its 0x1c4a80 or its 0xb8600 declaration first. Still BLOCKED-BY 0xb7430.
// M3 lane GA r102 (17 compiled untried fast trials across 2 batches + 1 plain confirmation, all 11 peers + caller
// 0x118700 + flippers MATCH throughout; control 281 at 1192/1164 B, +0xbb, al=337, mk=307): KEPT `case 6:` ahead of
// `case 4: case 5:` matching retail's switch order at `0x1e56b5..0x1e56f6` (first 104 insns verbatim): 281 -> 262 (-19,
// plain-confirmed, 1192/1164 B, al=325, mk=295, 0 lost). Other trials: direct ternary compound check with `shape` local
// `if (v5 == 0x17 ? ... : ...)` 305 (`1228 B, al=133, mk=79`), with `bool same` 299 (`1224 B, al=127, mk=75`, puts
// non-compound/capsule arms after `ret 8` as retail; + `case 6` 280, + bit-5 shift 278, + `MAX` capsule radius 278 at
// `al=96, mk=56`); early-return arms in `capsule_update_1e55d0` 307 (`1212 B`, expands `~c_z_capsule_temp` twice; +
// ternary/`case 6`/bit-5/all-`shape` 345/326/317/313/301); bit-5 shift alone 296 (with `case 6` 277); `case 6` + `MAX`
// capsule radius 262 (`al=309, mk=293`, not kept: `raw` one-use local); bit-8 shift active / velocity-first multiply tie.
// Still BLOCKED-BY 0xb7430.
// M3 lane GD r43 (10 compiled untried fast trials with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340,
// 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 all MATCH; control 262 at 1192/1164 B, +0xbb, ins
// 346/341, al 308, mk 290; body unchanged): component_time_step(), havok_object_get(), vector3f_add_scaled,
// point_offset_along_vector, and 0xb7430 negated bounds + bit-8 TEST_FIELD_BIT all tie 262 (same code); if/else same
// without shape local (INPUT_SHAPE directly) 294 (1220 B, al 113, mk 62), + bit-5 TEST_FIELD_BIT 305 (1232 B, al 94,
// mk 52; same 305 with component_time_step + 0xb7430 bounds + bit-8 TEST_FIELD_BIT); bool-returning capsule helper 280
// (1204 B, +0x5b), + if/else same 311 (1232 B, al 107, mk 65). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GB r106 (10 compiled untried fast trials on the 262 case-6-first base with all 11 matched peers 0x1e5b50,
// 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x1f0450 and 0x1fa810 MATCH and 0
// caveats on 0x1e55d0; control 262 at 1192/1164 B, +0xbb; body unchanged): store before velocity binding alone 273
// (`1200 B, test ebx, ebx`), + retail `if (v5() == 0x17)` compound branch 286 (`1228 B, al 152, mk 59`), + bit-5 shift
// 279 (`1236 B, al 147, mk 55`), + preset capsule radius 279 (`al 139, mk 54`), + second read of `*(long *)(state + 4)`
// for position move 237 (`1236 B, al 135, mk 49`, lines 1..180 exact minus 3 branch targets; NOT kept: length 1236 moves
// away from retail 1164, field re-read into local after calls, store ahead of binding). Inline `body_contains_shape`
// helper alone 275 (`1220 B, al 165, mk 67`), + store before vel + bit-5 shift 279 (`al 147, mk 55`), + early-return
// capsule arms 314 (`1264 B`); direct ternary compound check + store before vel + bit-5 shift 287 (`1240 B, mk 58`);
// preset capsule radius alone 262 (`1192 B`). Still BLOCKED-BY 0xb7430.
// M3 lane GD r49 (12 compiled untried fast trials across 2 batches with all 12 peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0,
// 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 MATCH and 0 caveats on
// 0x1e55d0; control 262 at 1192/1164 B, +0xbb; body unchanged): plain `static inline capsule_update_1e55d0` outlines
// at 514 (`984 B`, with no-`current` `if/else` compound shape check 467 at `1032 B`); `0xa9f70`-style inner-scoped
// `c_z_capsule_temp` before flag store 264 (`1192 B, +0x5b`); `0xa9f70`-style typed `c_z_capsule_temp const *` + inline
// ternary radius in ctor arg, `length_sq3f(&velocity)`, `real_point3d_set` for `position`, 3-use `point3f const *origin`,
// `0xb7430`-exact `if/else` move + `comp` local, 5-use `dword *out_flags = (dword *)out`, and `bool hit` local inside
// `capsule_update_1e55d0` all tie 262 (`1192 B`, same code); no-`current` `if/else` compound check with `__forceinline`
// `capsule_update_1e55d0` 297 (`1224 B`), with uniform `shape` local + preset `same = false` 261 (`1204 B`, -1 under bar
// and longer). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GB r111 (12 compiled untried fast trials with all 11 matched peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80,
// 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x1f0450 and 0x1fa810 MATCH each run; control 262 at 1192/1164 B,
// +0xbb, ins 346/341; body unchanged): `if (v5() != 0x17)` reversed compound check 317 (`1240 B`, `al=315, mk=300`);
// direct ternary compound check without `shape` local 304 (`1228 B`, `al=103, mk=62`, moves non-compound/capsule arms
// past `ret 8` as retail while leaving expanded `0x1c4a80` and `0xdc370`); positive `function_1c5210` arm order,
// `radius < g_47f05c`, inline `velocity` squared length, and `velocity * rate` all tie 262 (`1192 B`); separate `== 4`
// and `== 0x15` arms 277 (`1200 B`); `switch (INPUT_SHAPE(input)->v5())` 261 (`1192 B`, -1 under bar); `position`
// initialized from `*(point3f const *)(input + 0xe8)` then `+=` 289 (`1212 B`); `g_510c54->rate` at each axis 266
// (`1196 B`); `vector3f &velocity` bound inside the `0x20` block after the entry store 273 (`1200 B`, `mk=196`,
// recovers `test ebx, ebx`); skipping the `current` reload 260 (`1192 B`, -2 under bar). Still BLOCKED-BY 0xb7430.
// M3 lane GB r113 (19 compiled untried fast trials across 2 batches with all 12 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 MATCH unless
// noted and 0 caveats on 0x1e55d0; control 262 at 1192/1164 B, +0xbb, ins 346/341; body unchanged): on clean 262 HEAD,
// typed `s_biped_physics_output`, natural `<= 32768.0f` bounds, and direct `real_to_long` without `ticks`/`rounded`
// locals tie 262 (`1192 B`); typed `s_biped_physics_move` (alone or with typed output) 293 (`1196 B, +0xe`, loses
// 0x118700); `rigid_body_contains_shape_1e55d0(body, shape)` with `shape` local 275 (`1220 B, al=114, mk=60`);
// `shape_block_1e55d0` with early returns 256 (`1208 B, al=95, mk=51`, -6 under bar, one-caller helper), ternary +
// inner-bound `velocity` + bit-5 `TEST_FIELD_BIT` 272 (`1228 B, al=88, mk=45`), plus second `*(long *)(state + 4)`
// read 229 (`1228 B, al=72, mk=38`, NOT kept: one-caller helper + re-read + longer than retail 1164 B); dropping
// `&velocity &&` 267 (`1196 B`); shared `object_header_get` 274 (`1200 B`); capsule `flags` local 272 (`1200 B`);
// byte load `*(byte *)(object + 5) & 1` 253 (`1184 B`, NOT kept: non-retail 8-bit load instead of `shr 8; and 1`). On
// the held `1164 B` lead (`shape_block_1e55d0` + store-before-bind + bit-5 `TEST_FIELD_BIT` + `physics_ref` +
// `&position == NULL`, held as a patch): `rigid_body_contains_shape_1e55d0(body, shape)` + `cap_shape` local inside
// `== 7` reproduces score 2 (`1164/1164 B, +0x29c, 341/341 insns, al=4, mk=0`, eliminating ternary/`bool same` and
// matching 339/341 insns, leaving only the swapped `xmm3`/`xmm0` reload after `call 0xb87b0`; without `cap_shape` 49,
// without `physics_ref` 34 at `+0x175`, with separate `px`/`py`/`pz` stored z,y,x 173); assignment-in-ternary variant
// 86 (same with `0xb7430` `bool result` 86). Still BLOCKED-BY 0xb7430.
// M3 lane 1 r227 (reduced-image screen with the 12 matched peers listed above, all MATCH each run; control 262 at
// 1192 B): the bounds test as a negated `<` chain 262 (same code); the object pointer not fetched again after the
// position store 247 (1180 B; NOT kept: retail loads the object table again there, as 0xb7430's own body does); the 0x20
// flag tested as `(... >> 5) & 1` 267 (1196 B); the position local declared at the top of the 0x20 block 262 (same
// code); the rate read at each axis (re-measured) 266 (1196 B). Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane GA r121 (10 untried clean compiled fast trials + 2 diagnostic probes with all 12 matched peers 0x1e5b50,
// 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 MATCH
// every run; control 262 at 1192/1164 B, +0xbb, ins=346/341, ex=254, st=250, mk=217; body unchanged): on 262 HEAD,
// skipping the `current` reload combined with `switch (INPUT_SHAPE(input)->v5())` 259 (`1192 B, ins=344, ex=227,
// mk=204`, -3 under bar); `shape` local + `switch (shape->v5())` 263 (`1184 B, mk=215`); ternary compound check without
// `shape` local + `switch (INPUT_SHAPE(input)->v5())` 278 (`1208 B, ex=198, mk=98`, moving non-compound/capsule arms
// past `ret 8`); positive `function_1c5210` arm + ternary radius inside `capsule_update_1e55d0` 262 (`1192 B, ex=306,
// mk=216`); `dword &` flag parameter on `capsule_update_1e55d0`, `bool valid` bounds flag, typed object-move view
// struct in the tail, and early return when the `0x20` flag is clear all tie 262 (`1192 B`, identical code);
// `vector3f *` velocity pointer bound after `function_1e5b50` or right before the `0x20` block both 273 (`1200 B,
// mk=209`, recovering `test ebx, ebx`). Diagnostics on the held score-2 patch: a file-local `__forceinline` copy of
// `0xb7430` taking `point3f const *position` (alone or with `real_point3d_set`) scores 6 (`1164/1164 B, +0x29c,
// 341/341 insns, ex=8, mk=0`), confirming the post-`0xb87b0` reload order stays tied to the disabled real `0xb7430`.
// Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane 7 r289 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 262 at 1192/1164 B, aligned 309; body
// unchanged). Question: does the written-out position move come closer when it is spelled as 0xb7430's own body
// spells it? The component index of the moved object in a named local (two uses) 262 (the same code); the refused
// position as an empty arm with the move in the else arm 262 (the same code); the 0x1c4a80 argument written
// `&position == NULL` 267 (1120 B, aligned 288: 0x1c4a80 is then a call with its two pushed zeros as in retail, the
// arms and registers around it as before); the object index read through the `physics` parameter 262 (the same
// code); the countdown test as `if (state[1])` 263 (re-measured on this base, first difference +0xad). Still
// BLOCKED-BY 0xb7430.
// M3 lane 16 r254 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, plus 0xa9f70 and 0xdc370 for the capsule trials, all MATCH in the controls;
// control 262 at 1192/1164 B, +0xbb; body unchanged). Question: is the one-caller capsule routine what keeps the
// capsule's base destructor expanded? The capsule arm written in place, the shape named once in the arm: 334 (1188 B).
// Each arm then calls 0xdc370 as retail does, but this function's own register parameter moves (the input arrives in
// EAX, the output and the state on the stack, first difference +0xf) and six matched peers change with it (0x118700
// 92, 0x1c4b00 133, 0xb77d0 49, 0x1ed340 45, 0x1eb6f0 31, 0x2901e0 29), so the routine stays. The same with the shape
// read through the input at each of its three uses 333 (same losses); with the three pointer locals at the top
// declared input, state, output 334, and output, input, state 334 (the same code as the in-place form each: the
// parameter pick is not a tie that declaration order settles). On main's body, the position built by a brace
// initialiser 262 (same code). Re-measured on today's base, as round 249 found it: the velocity step as a call to
// the existing 0xb77d0 with that helper defined `inline` in its own file 267 (1196 B), and 0x2056e0 then expands the
// helper too (434 at 1390 B) and 0x118700 becomes 6, so nothing of it is kept. Still BLOCKED-BY 0xb7430.
// M3 lane 12 r248 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 262 at 1192/1164 B, aligned 168 with stack
// offsets masked). The input's shape in one named local for the null test, the two compares and the type calls 263
// (1180 B, aligned 144: retail's shape load into ESI at the head); the body's current shape not read again after the
// compound test 260 (1192 B, aligned 167; retail reads it again); both 244 (1176 B, aligned 178: positional only, the
// re-read retail has is gone); case 6's tick count stored straight from the conversion with no locals 262 (same code);
// all three 244. Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 4 r325 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 262 at 1192/1164 B, aligned 178 by this
// lane's counter). The object index read again from the state into a second local for the position move 267 (1196
// B); that with `&position == NULL` as the 0x1c4a80 argument (0xb7430's own `position == 0`: the call then stays out
// of line with retail's two pushed zeros) 251 (1136 B, aligned 218); that with the input's shape in a local for the
// null test and the compares and the match as one conditional on the compound test (`field == shape || child ==
// shape` : `field == shape`, the type calls still reading the input) 212 (1172 B, aligned 307: the shape block and
// the arms after the epilogue are then retail's; left are the 0x20 flag's shift test, the velocity NULL test, the
// rate and index load order, the capsule radius preset and the capsule destructor called in each arm); plus the flag
// tested as `(... >> 5) & 1` 212 (same code); plus the velocity as a pointer local at the top 212 (same code); with
// that pointer bound in the flag block instead 215 (1176 B). Split: the shape local and the conditional alone 280
// (1224 B); those with `&position == NULL` and no second index read 215 (1152 B). Not kept: `&position == NULL` is
// an always-false test that only keeps a call out of line, and the second read fetches a value a local already
// holds; both are reverted without a match, so 212 stays a lead. Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 16 r257 (fast screens with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH unless noted; control 262 at 1192/1164 B, +0xbb). The input's
// shape in a local for the null test and the two compares only, the type calls still reading the input, 269 (the
// shape then takes a stack cell and the body ESI; retail has the reverse); the capsule arm written in place with the
// third parameter read once through its address 351 (diagnostic: 0xb77d0 49, 0x118700 130, 0x1c4b00 133, 0x1eb6f0 31,
// 0x1ed340 45 and 0x2901e0 29); the shape match tested directly with no `same` bool 267 (1196 B); the position rows
// with the input's point first 262 (same code); the match as `same = current == shape;` widened under
// `if (compound)` 282 (1224 B). Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane AO r15 (fast screens with the twelve matched peers above, all MATCH each run; control 262 at 1192/1164 B).
// Retail's shape block: the input's shape loaded once into ESI for the null test, a direct branch on the compound
// type call, the compound arm re-reading the body's shape for both compares, and the plain arm comparing the body's
// shape through a `sete` bool; the type calls re-read the input's field. Forms: the shape in a local for the null test
// and the compares with the result set by `if (compound) { ... } else ...` (current read inside the compound arm) 280
// (1224 B; the whole shape block is then retail's row for row, but the capsule arm grows: a lead); that with no shape
// local 297; that with the 0x20 flag as `(... >> 5) & 1` 280 (same code); with velocity stored before the reference
// is bound 286 (1228 B); with the type calls reading the shape local too 261 (1204 B; retail re-reads the field there,
// and 1 is under the bar); the result as one conditional on the compound test 306 (1228 B); on main's body the shape
// local for the null test and the compares 269, and for the compares only 269. Still BLOCKED-BY 0xb7430. Body
// unchanged.
// M3 lane 6 r312 (H2M_FAST with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 262 at 1192/1164 B, aligned 308 by this lane's
// counter, which masks stack offsets). With 0x1ec690 live the head now agrees through the 0x1e5b50 call; the first
// difference is the shape block. Forms: lane AO r15's shape block (the input's shape in a local for the null test and
// the compares, the result set by `if (compound) { ... } else ...`) 280 (1224 B, aligned 85); that with the capsule
// radius as if/else on a `reduced` local 280 (aligned 74), as a conditional on it 280 (aligned 74); the radius if/else
// alone on main's body 262 (aligned 297); the moved object's component index in a named local for the test and the
// call 262 (same code); the velocity test with its sum written out 262 (same code). Left on the aligned-74 form: the
// 0x20 flag's shift test, the velocity NULL test, 0x1c4a80 expanded (retail calls it from the expanded 0xb7430 with a
// non-constant argument), the rate and object-index reloads, and 0xdc370 called at both capsule exits. Still
// BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 15 r218 (H2M_FAST with the twelve matched peers above plus 0xa9f70 and 0xdc370, all MATCH unless noted;
// control 262 at 1192/1164 B). Question: is the capsule destructor expanded only because the `__forceinline` helper
// carries its nested calls in with it? Written in place (retail's two 0xdc370 calls come back), the in-place arm 333
// (1188 B), the in-place arm with the capsule in its own block and a `hit` result tested after it, as matched 0xa9f70 does, 321 (1180
// B; one destructor call, not retail's two); in both this function's register parameter moves (the input arrives in
// EAX) and six peers change with it, as round 254 saw: 0x1c4b00 then takes a parameter on the stack where retail passes
// it in ESI (133), 0xb77d0 49, 0x118700 92, 0x1eb6f0 31, 0x1ed340 45, 0x2901e0 29. With `&position == NULL` at the
// 0x1c4a80 call as well, so that the call set is retail's exactly (0xdc370 called, 0x1c4a80 out of line), the same six
// still change (342, 1120 B, diagnostic), so the peers follow the order in which the link reaches the capsule's
// callees, not the call set: a lead for a link-order model, not a spelling. Also: the velocity as a pointer local at
// the top (tests, calls and the position rows through it) 262 (same code); the radius passed to the capsule as a
// conditional on the reduced value 262 (same code). Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane 6 r314 (H2M_FAST with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0,
// 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 262 at 1192/1164 B). The 0x20 flag tested as `(... >> 5)
// & 1` on this body 267 (1196 B), held in a named bool 277 (1204 B); the placed flag as `(... >> 8) & 1` 262 (same
// code); the world-bounds test spelled with the position on the left 262 (same code); the frame rate read at each of
// the three position rows 266 (1196 B). Still BLOCKED-BY 0xb7430 and 0x1ec690. Body unchanged.
// M3 lane 2 r225 (H2M_FAST with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 262 at 1192/1164 B). Forms: case 6's tick
// count stored straight from the rounding call, no rounded local, 262 (same code); the attachment notification in the
// bounds block through an attachment index read from a fresh lookup 262 (same code); the last two shape arms swapped
// with the test negated 262 (same code); the plain-type arm tested ahead of the capsule arm 271 (1200 B); the
// velocity bound through a pointer local and a reference 267 (1196 B). Still BLOCKED-BY 0xb7430. Body unchanged.
// AC693: whole shape test through the live root slot, direct / single address read of state.
// Grouped motion 302/302, nested contact and motion 302/298, both in one block 381/381 (five
// matches lost), integration through the active checks 302/302. Using c_311ba0::shape restores
// ESI. Direct position, const reference, shared present or absent test, real_point3d_set and
// point_offset_along_vector 223 each. Late unchanged argument, final update outside, named
// unchanged 223 each, separate bounds predicate 223. NOT kept: one-caller helper and order.
// At 223 the first position product, reloads after 0xb87b0 and expanded 0x1c4a80 remain.
// M3 lane 11 r238 (H2M_FAST with 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740,
// 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810, all MATCH each run; control 262 at 1192/1164 B). Forms on main's body: the
// switch's default as `break` 340 (1200 B, first +0xa6: the range check comes back); the object fetch and placed flag
// ahead of the position rows 278 (1204 B); the position rows with the input term first 262 (same code); the attachment
// test through the object view's parent index 262 (same code); the object index read from the state at each use, no
// local, 281 (1208 B). Still BLOCKED-BY 0xb7430. Body unchanged.
// M3 lane GC r59 (14 untried compiled fast trials with all 12 matched peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80,
// 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 MATCH each run; control 262 at
// 1192/1164 B, +0xbb, al=288, mk=308; body unchanged): C++ if-condition `shape` local at all uses 263 (`1180 B, al=284,
// mk=234`), for compares only 269 (`1192 B`); `capsule_update_1e55d0` reading `INPUT_SHAPE(input)` inside (3 args) 262
// (same code), taking scalar `component_index`/`filter` and `dword *out_flags` 288 (`1208 B, +0x5b`); nested `switch`
// inside `else` after `if (same)` (case 7 first) 261 (`1192 B`, -1 under bar); existing shared `bit_vector_test` for
// `0x20` and `0x100` 277 (`1204 B`), `bit_vector_set` for blocked flag 274 (`1200 B`), both 284 (`1208 B`); velocity
// pointer bound after `object_index` inside `0x20` block 273 (`1200 B`); single `bool blocked` across all four shape
// arms with bool-returning capsule helper 269 (`1196 B, +0x5b`); caching `INPUT_SHAPE(input)->v5()` after `same` 241
// (`1176 B, al=269, mk=315`, NOT kept: retail calls `v5()` three separate times at 0x1e5934, 0x1e5a06 and 0x1e5a1a);
// preset `radius <= reduced` + negated velocity dot 267 (`1196 B`); typed rigid-body shape-view struct 267 (`1196 B`);
// `component_index` and `parent_index` locals 262 (same code). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GB r125 (12 compiled untried clean single-file fast trials with all 12 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450 and 0x1fa810 MATCH every
// run; control 262 at 1192/1164 B, +0xbb, al=308, mk=292; body unchanged): `havok_component_rigid_body_matrix_get`,
// typed `hkRigidBody *body`, `0.0001f < dot3f`, `position.n[0..2]` axis indexing, and `if (!same)` all tie 262 (same
// code); `0.5f * margin` with preset capsule radius 262 (`al=299, mk=292`); `shape` local for null/compares with
// `switch (INPUT_SHAPE(input)->v5())` 266 (`1192 B`); retail `if (v5() == 0x17)` compound check with `switch` 256
// (`1204 B, al=136, mk=97`, NOT kept: under bar, longer than retail 1164 B, and retail calls `v5()` three times), with
// `if (!same)` 280 (`1224 B, al=85, mk=55`); nested `if/else` for `v5() == 0x15` 277 (`1200 B`); positive early return
// inside `capsule_update_1e55d0` 288 (`1212 B`); `for (axis = 0; axis < 3)` world-bounds loop 254 (`1184 B, +0x5b`, NOT
// kept: non-retail loop replacing six straight `comiss`/`jb` compares and regressing first diff). Still BLOCKED-BY
// 0xb7430. Body unchanged at 262.
// M3 lane GA r129 (16 untried compiled single-file fast trials + 1 repro with all 14 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and 0xdc370
// MATCH every run, 0 caveats on 0x1e55d0; control 262 at 1192/1164 B, +0xbb; body unchanged): on HEAD (10), `c_311ba0`
// typed shape read and 0xb7430-exact `if/else` bounds with `bool ok` tie 262 (same code); double-eval `MAX` capsule
// radius macro, reversed `MAX`, and `MAX` with reversed z-offset add all 267 (`1196 B, al=234, mk=217`); shared `bool`
// in the non-capsule else arm 275 (`1200 B`); bit-5 bitfield `TEST_FIELD_BIT` 277 (`1204 B`); `c_311ba0` + retail
// `if (v5() == 0x17)` compound check, a 3-arg `(component, 0, shape)` inline helper, and its 2-return form all 280
// (`1224 B, al=87, mk=63`). On the rebuilt held 1164 B patch (`4` at `+0x29c, 341/341` insns with `>=` clamp; 6
// untried): double-eval `MAX` macro hits `2` (`1164/1164 B, +0x29c, 341/341` insns, `al=4, mk=4`, matching the capsule
// clamp verbatim without a `reduced` local or preset); a pointer-arg bounds helper and 0xb7430-exact `bool result`
// `if/else` tie `4` (still `xmm3`/`xmm0` swapped after `0xb87b0`); value-arg bounds helper 182 (`1180 B`); split `bool
// ok` bounds 139 (`1168 B`); dropping the address-taken physics ref 36 (`1164 B, +0x175`). Still BLOCKED-BY 0xb7430.
// Body unchanged at 262.
// M3 lane GD r68 (Machine 3 review): reached a byte match (1164/1164 B), held as a patch, not kept. It needs three
// reverted forms: an address-taken pointer temporary for the physics parameter, a one-bit bitfield view of the input
// flags read through TEST_FIELD_BIT, and a file-local inline copy of 0xb7430's body. With the temporary dropped: 32
// (+0x175); with the bitfield dropped: 204; with both dropped: 204 (all 1164 B). Body unchanged at 262. Still
// BLOCKED-BY 0xb7430.
// M3 lane GD r70 (20 compiled untried single-file fast trials + 1 repro across 2 batches with all 14 matched peers
// 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450,
// 0x1fa810, 0xa9f70 and 0xdc370 MATCH every run, 0 caveats on 0x1e55d0; control 262 at 1192/1164 B, +0xbb; body
// unchanged): on HEAD (8), typed character-physics struct, dropping `state` alone, and dropping both `state`/`input`
// tie 262 (`1192 B`); inline double-eval `MAX` in capsule ctor arg + `0.5f * margin` 267 (`1196 B`);
// `(bool)((**(dword const **)(input + 8) >> 5) & 1)` + `MAX` ctor 277 (`1204 B`), + store-before-bind `velocity` 283
// (`1208 B`), + `if (current->v5() == 0x17)` compound check with `shape` local 278 (`1232 B, al=70, mk=50`), +
// `switch (INPUT_SHAPE(input)->v5())` 256 (`1212 B`, NOT kept: -6 under bar, longer than retail 1164 B, collapses
// retail's three `v5()` calls). On the held `1164 B` patch (12 untried): `(bool)((**(dword const **)(input + 8) >> 5)
// & 1)` produces byte-identical code to the reverted 1-bit bitfield view (both 97 on 1-level move helper; 2 at
// `1164/1164 B, +0x2a2, 341/341 insns, al=2, mk=0` on 2-level move helper, eliminating the bitfield view); without the
// address-taken `physics` temporary, 2-level move helper + `velocity` pointer or ref scores 34 (`1164/1164 B, +0x175,
// al=6, mk=4`, leaving only `movss [ebx]; mulss xmm0, xmm2` vs `movaps; mulss [ebx]` and `xmm1`/`xmm3` reload swap;
// separate move-object local 35; dropping `state`, `input`, both, or adding `byte mode` local all tie 112 on 1-level
// helper; `y,z,x` position 41; per-axis `rate` 164). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GC r69 (18 compiled untried single-file fast trials across 2 batches with all 14 matched peers 0x1e5b50,
// 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70
// and 0xdc370 MATCH every run; control 262 at 1192/1164 B, +0xbb; body unchanged): on clean HEAD (8), widening
// `capsule_update_1e55d0` to handle the whole `!same` chain (`== 7`/`== 4`/`== 0x15`/`else`) still expands `0xdc370`
// (`262` alone; `280` at `1224 B` with retail's `if (v5() == 0x17)` compound check); ternary flag store inside
// `capsule_update_1e55d0`, existing `havok_object_get` for the `+0xd4` tail lookup, and upper-limit-first bounds all
// tie `262` (`1192 B`); direct `*(long *)(state + 4)` at every use in the move block `294` (`1216 B`); inline active
// bit tested at both uses `260` (`1192 B`, -2 under bar); scalar `real` position stores `250` (`1184 B, +0x5b`, NOT
// kept: retail copies as 3 dwords and first diff regresses). On the held `1164 B` patch using plain `(bool)((flags >>
// 5) & 1)` (10 compiled untried; held as a patch): with double-eval `MAX` clamp, `move_index` local, a file-local
// inline copy of `0xb7430` re-fetching `object`, and an address-taken `physics` pointer temporary `3` (`1164/1164 B,
// +0x29c`, only post-`0xb87b0` `xmm` reload order; without `move_index`/`MAX` `97` at `1168 B`); dropping that
// temporary `35` (`1164/1164 B, +0x175`; `112` on `1168 B` base), with existing `point_offset_along_vector` `34`,
// existing `vector3f_add_scaled` `34`, a `point3f const *` origin pointer `35`, `rate` before `position` with
// `velocity.{j,k} * rate` `35`, existing `real_point3d_set` `112`, and a shared `s_game_time_globals *` local `348`.
// Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GB r134 (27 compiled untried source trials + 1 repro across 2 batches with all 14 matched peers 0x1e5b50,
// 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70
// and 0xdc370 MATCH every run, 0 caveats; control 262 at 1192/1164 B, +0xbb; body unchanged): on clean HEAD (7),
// late-defined static non-inline capsule helper `514` (`984 B`, out of line), late-defined static shape-membership
// helper `280` (`1224 B`), typed physics view with inline accessors, late-defined static case-6 countdown helper, and
// a file-local velocity-apply helper (`__forceinline` or late-defined static) all tie `262` (`1192 B`); wrapping
// HEAD's exact shape block inside a `__forceinline` helper scores `252` (`1184/1164 B`, stopping `0xdc370` expansion;
// NOT kept: one-caller helper is match-only). On the held `1164 B` 2-level move-helper patch using plain `(bool)((flags
// >> 5) & 1)` without the 1-bit bitfield and without the address-taken `physics` temporary (held as a patch; 20
// compiled untried): passing `*(long *)(state + 4)` straight to the 2-level move helper with a double-eval `MAX`
// capsule clamp and a file-local shape-membership helper inside the shape helper reaches `32` (`1164/1164 B, +0x175`,
// matching 339/341 instructions including the post-`0xb87b0` `xmm` reload order and leaving only `movss xmm0, [ebx];
// mulss xmm0, xmm2` vs `movaps xmm0, xmm2; mulss xmm0, [ebx]`); dropping `state`, `input`, `out`, or both `state` and
// `input`, typed physics accessors, binding the velocity reference inside the `0x20` block, declaring a velocity
// pointer right before `switch`, `velocity * rate`, `origin + rate * velocity`, `origin + velocity * rate`, and a
// file-local velocity-apply helper (alone or with an inline tick-length getter) all tie `32` (`1164 B, +0x175`); a
// `__forceinline` position-step helper `34`, array-indexed velocity `35`, `z,y,x` position order `39`, velocity
// reference declared first `47` (`+0x21`), `move_index` before `rate` `69` (`1168 B`), velocity pointer before entry
// store `189` (`1164 B`), late-defined static move helper `388` (`960 B`), and late-defined static shape helper `740`
// (`756 B`). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GC r72 (14 compiled untried source trials + 1 repro with all 14 matched peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0,
// 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and 0xdc370 MATCH
// every run; control 262 at 1192/1164 B, +0xbb; body unchanged): on clean HEAD (8), `capsule_update_1e55d0` taking
// `(component, input, dword *)` (reading `INPUT_SHAPE(input)` inside), `real const rate` with `point3f const &base`,
// and a file-local pointer-arg world-bounds helper all tie `262` (`1192 B`, same code); store-before-bind `velocity`
// with a file-local 3-arg velocity-apply helper `273` (`1200 B`); a file-local shape-membership helper called directly
// on `INPUT_SHAPE(input)` `275` (`1220 B, al=100, mk=61`); shifting both the `0x20` and `0x100` flags `277` (`1204 B`);
// `if (current->v5() == 0x17)` without reloading `current` `286` (`1216 B, al=112, mk=66`); a file-local by-value
// world-bounds helper `308` (`1224 B`). On the held `1164 B` 2-level move-helper patch using plain `(bool)((flags >> 5)
// & 1)` without the 1-bit bitfield and without the address-taken `physics` temporary (`36` repro at `1164/1164 B,
// +0x175, al=8, mk=4`, held as a patch; 6 untried): renaming the velocity and rate locals, existing
// `component_time_step()`, dropping one or both case-6 locals (`ticks`/`rounded`), and `rate` before `position` with
// a `point3f const *origin` local all tie `36` (`1164 B, +0x175`), and existing `vector3f_add_scaled` scores `38`
// (`1164 B, +0x175`), confirming local symbol count/name parity does not flip `movss xmm0, [ebx]; mulss xmm0, xmm2` to
// retail's `movaps xmm0, xmm2; mulss xmm0, [ebx]`. Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GB r142 (13 untried compiled fast trials + 1 repro with all 14 matched peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0,
// 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and 0xdc370 MATCH
// except where noted; control 262 at 1192/1164 B, +0xbb; body unchanged): on clean HEAD (6), tail-only `shape` local
// after `same` 243 (`1172/1164 B`, NOT kept: caches `INPUT_SHAPE(input)` in `ESI` across virtual calls where retail
// re-reads `[edi+0x14c]` before each `v5()` call), file-local non-forceinline 3-arg velocity helper and typed
// object-move macro view both tie 262 (`1192 B`), `thiscall` shape-membership method on a component view 280
// (`1224 B`), 5-arg typed `c_z_capsule_temp const *` capsule helper with scalar component/filter/flags 288 (`1208 B,
// +0x5b`), and dropping the named `velocity` reference 293 (`1196 B, +0xe`, breaks `0x118700=141`). On the held
// `shape`-helper + shift-flag patch without `&physics` (`223` at `1224 B` with `__forceinline` 2-level move helper; 7
// untried): local `g_510c54` pointer inside the `0x20` block, `origin` pointer ahead of `rate`, both together,
// non-forceinline 3-arg velocity helper, and early-initialized `rate = 1.0f` all tie `223` (same `movss xmm0, [ebx];
// mulss xmm0, xmm2`), `position += rate * velocity` 270 (`1244 B`), and dropping the `velocity` reference 289
// (`1220 B, +0xe`, breaks `0x118700=141`). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GB r144 (19 untried compiled fast trials + 1 repro across 2 batches with all 14 matched peers 0x1e5b50,
// 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70
// and 0xdc370 MATCH every run; control 262 at 1192/1164 B, +0xbb; body unchanged): on clean HEAD (7), two-use
// `vector3f const *zero = g_4687a4`, `shape_radius` local inside `capsule_update_1e55d0`, both together, and `byte
// mode = *state` all tie `262` (`1192 B`); `if (state[1] != 0) state[1]--;` + inline `0.3f *` `263` (`1192 B, +0xad`);
// `vector3f *vel` bound after store `273` (`1200 B`); `vector3f delta` + existing `vector3f_add` `277` (`1204 B`). On
// the held `1164 B` 2-level move-helper patch using plain `(bool)((flags >> 5) & 1)` without the 1-bit bitfield and
// without the address-taken `physics` temporary (repro `34` at `1164/1164 B, +0x175`, held as a patch; 12 untried):
// adding the two-use `vector3f const *zero = g_4687a4` local ahead of the velocity store flips `movss xmm0, [ebx];
// mulss xmm0, xmm2` to retail's `movaps xmm0, xmm2; mulss xmm0, [ebx]`, reaching `2` (`1164/1164 B, +0x29c`, 339/341
// instructions verbatim, leaving only the `xmm3`/`xmm0` reload swap after `0xb87b0`, with neither `&physics` nor the
// 1-bit bitfield); same `2` with `0xb7430`-exact `bool result` or `rate` ahead of `position`; with a typed object-move
// view `6` (`1164 B, +0x29c`); with `vector3f delta` + `vector3f_add` `179` (`1176 B, +0xbb`); without `zero`,
// 3-local `dx`/`dy`/`dz`, a file-local tick-length getter into a point-offset helper, a scale-first point-offset
// helper, `vector3f *vel` + point-offset helper, a file-local velocity-apply helper + point-offset helper, and `byte
// mode = *state` all tie `34` (`1164 B, +0x175`), and computing `position` inside the move helper scores `38`. Still
// BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GC r84 (15 untried compiled single-file fast trials with all 14 matched peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0,
// 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and 0xdc370 MATCH
// every run, 0 caveats; control 262 at 1192/1164 B, +0xbb; body unchanged): on clean HEAD (9), an inlined
// `0xb7430`-exact tail (`bool result` + `long component` re-fetch), two-use `vector3f const *zero = g_4687a4` +
// `length_sq3f` + input-first position add, `zero` + direct case-6 store + `state[1]--`, and `zero` + double-eval
// `MAX` capsule clamp all tie 262 (`1192 B`); typed move/output structs (with or without `zero`) 267 (`1196 B`);
// `zero` + retail ternary shape 275 (`1220 B`); `zero` + plain `(bool)((flags >> 5) & 1)` + store-before-bind
// `velocity` (or `vel` pointer inside the `0x20` block) 278 (`1204 B`). On the held `1164 B` patch (6 untried, held
// as a patch): combining the real two-use `vector3f const *zero = g_4687a4` local, plain `(bool)((flags >> 5) & 1)`,
// store-before-bind `velocity`, a file-local shape-update helper with double-eval `MAX` capsule clamp, and a
// file-local 2-level move wrapper over `0xb7430`'s exact 9-argument body (re-fetching `object` in the position arm)
// reaches 0 (`MATCH 1164/1164 B`, all 14 peers `MATCH`, same 0 with a file-local velocity-apply helper; without
// store-before-bind `velocity` 189 at `1164 B`, 1-level exact copy 98 at `1168 B`, without shape-update helper 235 at
// `1152 B`, minimal 2-level move helper 214 at `1224 B`), eliminating both the reverted `&physics` temporary and the
// reverted 1-bit bitfield view from the held match so only the file-local copy of disabled `0xb7430` remains. Still
// BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GC r86 (14 untried compiled fast trials with all 14 matched peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80,
// 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and 0xdc370 MATCH every run;
// control 262 at 1192/1164 B, +0xbb, ins 346/341, al 168, mk 153; body unchanged): `vector3f const &zero = *g_4687a4`,
// `dword` zero stores with `const` `g_468788`, dropping the `(real)` cast in case 6, `case 5` before `case 4`, a
// single `min_radius = g_47f05c` local inside `capsule_update_1e55d0` (alone or with ternary radius and `0.5f *
// margin`, `al 160, mk 152`), and a 3-use `byte *` shape pointer inside `capsule_update_1e55d0` all tie 262
// (`1192 B`); `fabsf` world bounds 250 (`1180 B, al 168, mk 153`, NOT kept: emits x87 `fabs` where retail uses six
// scalar SSE signed-limit comparisons); two-use `vector3f const *zero = g_4687a4` + store-before-bind `velocity` +
// plain `(bool)((flags >> 5) & 1)` + file-local shape-update helper with double-eval `MAX` capsule clamp (GC r84's
// match pieces without the file-local copy of disabled `0xb7430`) 257 (`1220 B, al 47, mk 27`, -5 under bar and
// +56 B from expanded `0x1c4a80`, one-caller helper); two-stage `move_ok` bounds 269 (`1196 B, +0x5b`); `c_z_shape_view
// **` body-shape slot pointer 270 (`1196 B`); testing `v5() == 0x15` ahead of `== 4` 270 (`1196 B`); unconditional
// `in_bounds` local 274 (`1200 B`); `if (state[1] >= 1) --state[1];` 284 (`1192 B, +0xab`). Still BLOCKED-BY 0xb7430.
// M3 lane 2 r232 (fast screen with 0x1e5b50 and 0x118700, MATCH each run; control 262 at 1192/1164 B): the compound
// test through a named body-shape type (`long body_type = ...->v5()`, no second `current` read) 266 (1192 B); the
// +0xd4 component index named once for its test and the 0xb58c0 call 262 (same code); `point3f position` declared at
// the top of the 0x20 block 262 (same code); the tick rate read from the globals at each of the three position rows
// 266 (1196 B); the world-bounds test ahead of the parent test in the move condition 262 (same code). The 28 extra
// bytes are the expanded 0x1c4a80, which retail calls from inside the inlined 0xb7430. Still BLOCKED-BY 0xb7430.
// Body unchanged at 262.
// M3 lane GA r154 (12 untried compiled fast trials on clean HEAD with all 14 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and
// 0xdc370 MATCH unless noted; control 262 at 1192/1164 B, +0xbb; body unchanged): output blocked-flag bitfield and
// `<` ternary capsule radius in the ctor argument both tie `262` (`1192 B`); existing `basis_dot_xzy(&velocity,
// &velocity)` `256` (`1188 B`, `-6` under bar and retail `0x1e579a` sums `i,j,k`, NOT kept); dropping the second
// `object_get` re-fetch `247` (`1180 B`, NOT kept: retail `0x1e58c7` reloads `g_4e0300` there); inline `same`
// condition without local `267` (`1196 B`); dropping `&velocity` null guard `267` (`1196 B`); compound-first `same`
// `||` `272` (`1200 B`); copying origin before `+=` position steps `289` (`1212 B`); calling matched `function_b77d0`
// directly `299` (`1100 B, +0xe`, breaks `0x118700`); existing `real_truncate` in case 6 `304` (`1188 B, +0xa6`);
// `default: break;` `340` (`1200 B, +0xa6`); existing `copy_vector` on all five entry vector copies `366` (`1192 B,
// +0x1a`). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 F631: 262 at 1192/1164 B. The +0xbb table displacement follows the extra code. The first shape
// difference at +0x137 is ESI holding the body instead of the request. With the two-use zero, shifted bit,
// velocity bound after its store and whole shape helper, the first product, reloads after 0xb87b0 and
// expanded 0x1c4a80 remain. Parent and bounds predicate, separate point store, split three-call finish,
// guarded step with bounds predicate, setter result, and full step with required origin or input all 223.
// Ordinary inline finish 180, position update 388, write with notification 322, two-call refresh 172
// (1144 B, both 0x1c4a80 and 0xb8600 left inside the helper). Scoped finish 184, map only 179, map with
// requested point 184. Optional origin through integration 338, with velocity 394, with the input bit 295
// (direct 0x1c4a80 but a run-time null test, last two lose 0x118700). NOT kept: one-caller helpers, order
// and grouping need a match. The 172 form is held as a patch.
// M3 lane GC r94 (11 compiled untried fast trials on clean HEAD with all 14 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and
// 0xdc370 MATCH every run; control 262 at 1192/1164 B, +0xbb; body unchanged): typed `*(point3f *)(out + 0x58) =
// *g_468788`, existing `bit_vector_test` on active bit 8 only, `matrix.position.z = margin * 0.5f + matrix.position.z`
// inside `capsule_update_1e55d0`, and `0.3f * (real)g_510c54->field_2_3` in case 6 all tie 262 (`1192 B`, same code);
// `point3f const &` origin reference without `rate` local 266 (`1196 B`); existing `bit_vector_set` on the outer
// blocked-flag writes only 267 (`1196 B`); `length_sq3f(&velocity)` without `&velocity &&` guard 267 (`1196 B`);
// preset `g_47f05c` capsule radius with `candidate > radius` 268 (`1196 B`); inlining `margin` inside
// `capsule_update_1e55d0` 275 (`1200 B`); existing `bit_vector_test` on the `0x20` flag only 277 (`1204 B`);
// compound ternary without reloading `current` 286 (`1216 B`). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// M3 lane GA r158 (12 compiled untried fast trials on clean HEAD with all 14 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and
// 0xdc370 MATCH every run; control 262 at 1192/1164 B, +0xbb; body unchanged): `capsule_update_1e55d0` with
// `(component, shape, input, out)` parameter order, inline member form on `c_z_shape_view`, existing
// `vector3f_add_scaled` or `point_offset_along_vector` reading `g_510c54->rate` directly (no `rate` local), nested
// `if (&velocity) { if (dot3f(...) > 0.0001f) ... }`, `0xb7430`'s `!(parent == NONE && !(bounds))` guard, and typed
// `s_object_view` via `s_object_header` table lookup all tie 262 (`1192 B`); re-fetching `object` after
// `function_b87b0` 267 (`1196 B`); dropping `body` local to call `havok_component_rigid_body_get` at both reads 274
// (`1196 B`), with `if/else` on `v5() == 0x17` 313 (`1232 B`); named `input_flags` pointer with `(bool)((*input_flags
// >> 5) & 1)` 277 (`1204 B`); bool-returning `c_z_capsule_temp const *` `capsule_update_1e55d0` with double-eval max
// and scalar component/filter args 292 (`1212 B, +0x8`). Still BLOCKED-BY 0xb7430. Body unchanged at 262.
// F641: 262 at 1192/1164 B. The aligned frame and input registers agree now. The jump table moves at
// +0xbb. At +0x137 retail holds the requested shape across the type query, then reads the body again.
// With that shape check, shifted movement bit and two-use zero, sharing the wake and placement finish,
// the reconnect, the two force settings or just their last calls gives 223. Notifications alone 234.
// One operation taking either the mode output or a point, reading the state index at each call and
// sharing the final update, restores the call to 0x1c4a80 at 34 (1164 B, +0x175). Fixed force settings,
// typed move or object, point_offset_along_vector, direct defaults, grouped setup or dispatch, whole
// step with or without the flag, aggregate point, root and bounds predicates, state receiver, three
// deltas, setter result and separate point write all 34. Component local 38, vector3f_scale 180,
// separate placement 223. Binding velocity just after initialization gives the rate copy and memory
// multiply at +0x237 and reaches 2 (+0x29c). Only the first and last coordinate reloads after 0xb87b0
// trade places. Constructor bound, separate write or membership, typed records, positive wake test,
// state receiver, typed origin and point_offset_along_vector still 2. Keeping capsule_update_1e55d0
// gives 57, with typed endpoints and the double radius expression 48.
// On the 2 form, object point setter 136, per-axis bounds and separate detach 2, integrated placement
// 63, placement arm first 2, bounds ahead of parent 174, detachment conditioned on a point 163, optional
// detach and write together 2, shared force option 2.
// NOT kept: one-caller helpers and binding order require a match. The 2 form is held as a patch.
// M3 lane GC r98 (13 compiled untried single-file fast trials across 2 batches with all 14 matched peers 0x1e5b50,
// 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70
// and 0xdc370 MATCH every run; control 262 at 1192/1164 B, +0xbb; body unchanged): `shape` local for null, compares
// and the capsule call while keeping `INPUT_SHAPE(input)` on the virtual type calls 252 (`1188/1164 B`, puts `shape` in
// `ESI` at entry as retail; NOT kept: mixes a local copy with direct field reads and retail reloads `[edi + 0x14c]` in
// the capsule arm); uniform `shape` local everywhere with `if/else` compound check 261 (`1204 B`, -1 under bar and
// longer); `matrix` declared before `capsule` with `0.5f * margin`, `point3f` copies on `+0x18`/`+0x24` with const
// `g_468788`, const `rounded` in case 6, forward-declared `capsule_update_1e55d0` defined after `function_1e55d0`, and
// combined `length_sq3f` + `point_offset_along_vector` + direct `g_4e0300` lookup all tie 262 (`1192 B`); countdown
// `state[1] != 0` with pre-decrement 263 (`1192 B, +0xad`); inner `vel_ptr` inside `0x20` block 267 (`1196 B`); 3-arg
// `capsule_update_1e55d0` with const `margin` and double-eval ternary radius 267 (`1196 B`); late `capsule_update_1e55d0`
// with `shape` local + `if/else` compound check 275 (`1220 B`); `same = current == shape` ahead of `v5() == 0x17` 287
// (`1220 B, +0x5b`, or 293 with reloaded `current` and `INPUT_SHAPE(input)`). Still BLOCKED-BY 0xb7430. Body unchanged
// at 262.
// M3 lane 1 r249 (plain checks with the 14 matched peers, 0xb7430 and its six callers; control 262): 0xb7430 is live
// now, in an /Ob1 file, so a call to it stays a call: the move as `function_b7430(index, &position, NULL, NULL, NULL,
// false, true, false, false)` 439 (948 B); with `inline` on 0xb7430's definition 267 (1120 B; 0x275380 then expands it
// too and loses its match, where retail keeps that deeply nested call out of line); the velocity block as a 0xb77d0
// call with `inline` on it as well 263 (1124 B, loses 0x118700 and 0x2056e0). HELD lead, as a patch (it needs `inline`
// on 0xb7430, an inliner calibration question): `inline` on 0xb7430 with the move as its call, the index read again
// for the move after the position, a two-use zero local, the velocity stored before its reference is bound, the
// shifted 0x20 bit, and the shape block through a bool shape-test helper with the radius as a double-evaluated maximum:
// 5 at 1164/1164 B in the plain check (0 in the reduced image), 0xb7430 and every peer still MATCH, 0x275380 lost.
// Left on it: one object lookup's SIB operand order, the object's register before 0xb58c0 and the 0xb8600 argument
// register. 0xb7430's position branch re-fetching the object like its forward branch fixes the last two in the caller
// (2) but changes 0xb7430's own code (81). On the lead: the index read at each move call 95 (1168 B), declared ahead of
// the position 64, the radius maximum without the shape-test helper 3. Body unchanged at 262.
// M3 lane GB r165 (18 untried compiled fast trials across 2 batches with all 14 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70 and
// 0xdc370 MATCH unless noted, 0 caveats on 0x1e55d0 unless noted; control 262 at 1192/1164 B, +0xbb; body unchanged):
// two-use `g_4687a4` pointer local alone and negated `0xb7430`-style bounds polarity alone tie 262 (`1192 B`);
// re-reading `*(long *)(state + 4)` for the position update alone 267 (`1196 B`); plain shifted 0x20 bit alone 277
// (`1204 B`), with two-use zero and store-before-bind `velocity` 278 (`1204 B`); direct `if/else` compound shape check
// keeping the capsule helper 297 (`1224 B`), with requested-shape local 280 (`1224 B`), or through a file-local bool
// shape-membership helper keeping the capsule helper 280 (`1224 B`); caller-TU `inline` or `__forceinline` forward
// declaration of live `function_b7430` called directly for the move both score 435 (`952 B, cav=1`, `0xb7430` stays a
// call under its file's `/Ob1`); moving the aligned capsule local directly into `function_1e55d0` (4 trials: inline
// capsule + compound check 363, + zero/re-read 379, + bool shape-membership helper 366 / 369, and 2 non-inline combined
// motion/position probes 536 / 540) breaks 6 matched peers (`0x2901e0`, `0xb77d0`, `0x118700`, `0x1c4b00`, `0x1eb6f0`,
// `0x1ed340`) via the aligned-local `ebx` rule; whole-shape `__forceinline` helper (preserving all 14 peers) +
// `__forceinline` combined motion/position helper with negated bounds (with or without inner bool membership helper)
// 205 (`1244 B, +0x8`, NOT kept: one-caller helpers, expands `0x1c4a80`). Still BLOCKED-BY `0xb7430` (`/Ob1`). Body
// unchanged at 262.
// M3 lane 1 r255 (reduced-image screens; the 14 matched peers checked on the first form, all MATCH): the held form
// with a one-caller shape-check helper, a two-call motion helper (velocity call with the position NULL, position call
// with the output NULL), a two-use zero pointer, a pointer to the output velocity and the shifted 0x20 bit scores 2 at
// 1164/1164 B (first +0x29c). The two left are the position reloads after 0xb87b0: ours z, y, x, retail x, y, z (same
// registers). The x, y and z coordinates are split together and their pieces come out numbered z, y, x, and reloads go
// in ascending number. On that form: the position written z, y, x 161; as a braced initialiser 2; through the existing
// vector3f_add_scaled 2; the rate read ahead of the declaration 2; the position declared ahead of the first motion
// call 2. Not kept (one-caller helpers without a match). Body unchanged at 262.
// M3 lane GA r172 (69 compiled untried fast trials + 7 plain full-image checks across 11 batches with all 15 matched
// peers 0x1e5b50, 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450,
// 0x1fa810, 0xa9f70, 0xdc370 and 0x1ec690 MATCH unless noted; control 262 at 1192/1164 B, +0xbb; body unchanged):
// on clean HEAD (3), typed input view and nested world-bounds guard tie 262 (`1192 B`), typed output view 267
// (`1196 B`). On the non-0xb7430-copy held 2 lead (two-use `g_4687a4` zero pointer, velocity pointer bound after its
// store, plain shifted `0x20` bit, file-local shape-update helper with double-eval maximum capsule clamp, and a
// file-local two-call motion helper): ordinary `inline` motion helper stays out of line at 401 (`976 B`, or 537 at
// `860 B` breaking `0x118700`); literal `false` at `0x1c4a80` expands it to 214 (`1224 B`); by-value `point3f` 191
// (`1184 B`), scalar position stores 136 (`1164 B`), rate ahead of first call 215 (`1176 B`), split `||` bounds 14
// (`1164 B`), dropping aliases 37 (`1164 B`); adding a shared `force` parameter to a two-level forced-inline motion
// helper shifts the post-`0xb87b0` `xmm` reloads from `z, y, x` (2) to `z, x, y` (3), wrapping the `0x20` block shifts
// them to `x, z, y` (2 at `+0x2a2`), and combining that block helper with a file-local velocity helper, a file-local
// active-detach helper, and a two-level `if (force)` motion helper whose outer layer runs the reattach and `0xbba20`
// notification clears the post-`0xb87b0` reloads to retail `x, y, z` and reaches 0 (`MATCH 1164/1164 B`, 16/16 MATCH,
// 0 caveats, 169 verified targets) in the reduced image with no copy of `0xb7430`'s 9-argument body, no address-taken
// parameter and no bitfield view. In the plain full-image check (all 19 watched peers and flippers `MATCH`, 0 lost),
// that form keeps `x, y, z` verbatim and scores 2 (`1164/1164 B, +0x270`), leaving only the SIB base+index order of
// the two `g_4e0300->data` table lookups (`[esi + eax + 8]` vs `[eax + esi + 8]`, `[esi + edx + 8]` vs
// `[edx + esi + 8]`, unchanged with `havok_object_get`, `object_header_get`, direct table indexing or byte-pointer
// addition; `(word)` index 161). Held as a patch (not kept: one-caller helpers and binding order need a plain byte
// match). Body unchanged at 262.
// M3 lane 1 r260 (fast screen with 0x1e5b50 and 0x1c4a80; control 262 at 1192/1164 B). The position update through
// the existing `vector3f_add_scaled` 262 (same code); the object index read again from the state before the position
// update 267 (1196 B); the speed test through the existing `length_sq3f` 262 (same code); a `shape` local for the
// requested shape in the two identity tests 269; the output velocity as a `vector3f *` local 262 (same code). Body
// unchanged at 262.
// M3 lane GA r175 (23 compiled untried fast trials across 3 batches with all 16 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70, 0xdc370,
// 0x1ec690 and 0x241620 MATCH unless noted, 0 caveats on 0x1e55d0 unless noted; control 262 at 1192/1164 B, +0xbb;
// body unchanged): on HEAD (3): physics-state mode/payload accessors and `vector_products.h` (`vector3f_add_scaled` +
// `length_sq3f`) both tie 262 (`1192 B`); a component shape-membership helper 275 (`1220 B`). With `0x241620` included
// in `--fast`, r172's held form reproduces the exact full-image score 2 (`1164/1164 B, +0x270`, only the two
// `g_4e0300->data` SIB operand orders `[esi+eax+8]`/`[esi+edx+8]`): adding state mode accessors, real min-radius/tick/
// countdown/shape-membership accessors, world-bounds + `length_sq3f`, merging the velocity/detach helpers into the
// inner motion helper, and using `object_header_get` at the second lookup all stay 2 (`1164 B`, same two SIBs);
// dropping the outer step wrapper, collapsing to a single 2-site motion helper, `vector3f_add_scaled`, and
// `point_offset_along_vector` all score 4 (`1164 B`, same two SIBs plus swapped `xmm0`/`xmm3` reloads); direct
// `g_4687a4` without the zero pointer local 34 (`1164 B`, same two SIBs); adding init/capsule/dispatch helpers 81
// (`1180 B`); direct `g_510c54->rate` at each row (alone or with inline case-6 and `length_sq3f`) 165 (`1164 B`, same
// two SIBs); caching the two-use object index in the step helper (alone or with `vector3f_add_scaled`) 178 (`1148 B`);
// full input/move/shape accessor views (with or without direct init) 215 (`1164 B`, same two SIBs); flattening the
// shape block into `function_1e55d0` with one 2-site motion helper 237 (`1172 B, cav=2`, breaks 6 peers). Body
// unchanged at 262.
// M3 lane GA r184 (11 untried compiled clean fast trials on HEAD with all 16 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70, 0xdc370,
// 0x1ec690 and 0x241620 MATCH every run, 0 caveats on 0x1e55d0; control 262 at 1192/1164 B, +0xbb; body unchanged):
// existing `point_offset_along_vector` keeping `rate` local, origin-first position integration, inline `i*i + j*j +
// k*k` wake check, existing `dot3f_kij` wake check, shifted `(bool)` active bit-8 test alone, post-decrement
// `state[1]--`, ternary `radius` assignment inside `capsule_update_1e55d0`, and `<=` world-bounds polarity all tie
// 262 (`1192 B`, identical code); chained `out[8] = out[0x54] = false` 264 (`1192 B, +0x79`); shifted `(bool)` on
// both `0x20` and active bit 8 277 (`1204 B`); typed `hkRigidBody *` with explicit `if/else` reloading `current` in
// both arms 294 (`1220 B`). Still BLOCKED-BY `0xb7430` (`/Ob1`). Body unchanged at 262.
// M3 lane GA r190 (10 untried compiled clean fast trials on HEAD with all 16 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70, 0xdc370,
// 0x1ec690 and 0x241620 MATCH every run, 0 caveats on 0x1e55d0; control 262 at 1192/1164 B, +0xbb; body unchanged):
// `memcpy` for the five entry vector copies, `switch ((long)*state)`, `true` for `1` in `function_1c4b00` with
// `&velocity != NULL`, negated `||` world-bounds skip with `else`, direct `component->rigid_bodies.data[0].rigid_body`
// with a `dword &` out-flags parameter on `capsule_update_1e55d0`, and `point3f const *origin` with a `rate` local and
// origin-first integration all tie 262 (`1192 B`, identical code); split `else if` for shape types `4` and `0x15` 277
// (`1200 B`); negative early return inside `capsule_update_1e55d0` (alone, with double-evaluated max radius, or with
// `memcpy` position store) 288 each (`1212 B`). Still BLOCKED-BY `0xb7430` (`/Ob1`). Body unchanged at 262.
// AC791: +0xbb is the table displacement. At +0x137 ESI holds the request
// across the root type query in retail, the rigid body here. The +0x30
// and +0xc children through their own records separately or together,
// tag owner and segment, typed body with both children with or without
// segment ends, and the shared shape query all 262. Direct body field
// tests 267, membership selected by root type 297 (either query, separate
// arms or segment parameter also 297). Holding the request for membership
// only 280 with either radius clamp, testing the child on a root miss 285.
// Shared positive flag store 297/280, one capsule and sphere verdict 312/295
// (field reads / held request). Shifted movement flags 277, with held
// request and segment maximum 275 (extra index spill at +0x1b7). All five
// type calls remain. The movement tag's flags with the original mask 262.
// M3 lane 11 r273 (control 262 at 1192/1164 B): the lead of the r172 note, rebuilt on this body with the typed movement
// record, scores 2 at 1164/1164 B (+0x270) in the plain check. The reduced image reads it as a match when only this
// function is asked for, so its result there is not evidence. Left are the two object table lookups' operand orders,
// `[esi + eax + 8]` against retail's `[eax + esi + 8]` and `[esi + edx + 8]` against `[edx + esi + 8]`. On the lead, in
// screens with 16 peers MATCH (caveats on 0x2901e0 and 0x118700): both flag tests through the existing bit_vector_test 2, only the 0x20 flag through it 2,
// the position through point_offset_along_vector 4, both flag tests with the position 4. NOT kept: the lead's helpers
// have one caller each or repeat 0xb77d0 and 0xb7430, and need a plain byte match. Still BLOCKED-BY 0xb7430 (file /Ob1).
// Body unchanged at 262.
// M3 lane GA r197 (10 untried compiled clean single-file fast trials with all 16 matched peers 0x1e5b50, 0x1fc4b0,
// 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70, 0xdc370,
// 0x1ec690 and 0x241620 MATCH every run, 0 caveats on 0x1e55d0; control 262 at 1192/1164 B, +0xbb; body unchanged):
// typed `c_z_capsule_temp const *` with `<` clamp and explicit `+` on `matrix.position.z`, origin-first `velocity *
// rate` with negated `< || >` world bounds, and explicit `dword` read-modify-write on `out` flags all tie 262 (`1192
// B`, identical code); `switch (INPUT_SHAPE(input)->v5())` with `case 4:` first 261 (`1192 B`, -1 under keep bar and
// collapses retail's three `v5()` calls, NOT kept); inner-scoped `c_z_capsule_temp` with double-evaluated maximum and
// an outer-scoped boolean hit flag 264 (`1192 B, +0x5b`); existing `vector3f_add_scaled` keeping `rate` local without
// `&velocity &&` 267 (`1196 B`); uniform `shape` local with `if (current->v5() == 0x17)` and split `4`/`0x15` arms
// 277 (`1208 B`); early `return` on negated shifted `0x20` bit 277 (`1204 B`); `component->rigid_bodies[0].rigid_body`
// with `if (current->v5() == 0x17)` keeping `INPUT_SHAPE(input)` 294 (`1220 B`); explicit two-branch `parent != NONE`
// / `else if` world-bounds store 303 (`1220 B, +0x5b`). Still BLOCKED-BY `0xb7430` (`/Ob1`). Body unchanged at 262.
// M3 lane GB r198 (30 compiled untried single-file fast trials across 4 batches with all 16 matched peers 0x1e5b50,
// 0x1fc4b0, 0x1eb6f0, 0x1c4a80, 0x1c4b00, 0x1ed340, 0x2901e0, 0xb7740, 0xb77d0, 0x118700, 0x1f0450, 0x1fa810, 0xa9f70,
// 0xdc370, 0x1ec690 and 0x241620 MATCH unless noted, 0 caveats on 0x1e55d0 every run; control 262 at 1192/1164 B,
// +0xbb; body unchanged): `/Ob1` flag on this file alone 262 (`1192 B`, identical code — `/Ob1` is a callee attribute
// and does not suppress cross-TU auto-inlining of `0x1c4a80` or `0xdc370`; with plain `inline` on
// `capsule_update_1e55d0` 514 at `984 B`, with retail `if (v5() == 0x17)` + double-eval maximum radius + shifted 0x20
// bit 278 at `1232 B`, plus two-use `g_4687a4` local + store-before-bind `velocity` + second `state + 4` read 230 at
// `1236 B` either directly or through a file-local plain inline three-argument shape-membership helper, with `0xb77d0`
// called 240 at `1140 B` losing `0x118700=146`; NOT kept: flag). Under clean `/O2 /arch:SSE /Gr`: `const` `v5()` with
// `c_z_shape_view const *`, `bit_vector_set` only inside `capsule_update_1e55d0`, `!(radius >= g_47f05c)` clamp, typed
// `s_biped_physics_output` passed directly into `capsule_update_1e55d0`, `real const` world-bounds limit, interval
// `-32768.0f <= x && x <= 32768.0f` bounds, and typed `s_biped_physics_move` keeping `vector3f &velocity` all tie 262
// (`1192 B`, identical code); separate `case 4:` and `case 5:` after `case 6:` 264 (`1192 B`); `current` declared once
// after `v5()`, split `else if` on `same`, shared non-capsule `blocked` flag, and `!(dot3f(...) <= 0.0001f)` all 267
// (`1196 B`); inline `v5() == 0x17` inside `||` without `compound`/`current` locals 268 (`1196 B`); combined existing
// helpers (`g_4687a4` pointer, `length_sq3f`, `point_offset_along_vector`, `bit_vector_test`, typed move view) 272
// (`1200 B`); shared two-use component index into `capsule_update_1e55d0` 276 (`1196 B`); file-local plain inline
// three-argument shape-membership helper on `INPUT_SHAPE(input)` 280 (`1224 B`), and with two-use zero + store-before-
// bind + double-eval maximum + shifted 0x20 bit + second `state + 4` read 230 (`1236 B`, matching 200 head instructions
// through `0xb87b0` up to one `g_4e0300->data` SIB order, `+72 B` from expanded `0x1c4a80` + `0xdc370`; NOT kept:
// longer than retail `1164 B`, plus store-before-bind, re-read and one-caller helper are match-only; ablations without
// re-read 277, without store-before-bind 275, without both 281); `dword`-returning `capsule_update_1e55d0` 289
// (`1212 B`); file-local plain inline position-move helper 455 (`932 B`), plus plain inline velocity helper 559
// (`840 B`, `0x118700=146`), and file-local plain inline whole-shape helper 693 (`800 B`), confirming plain `inline`
// stays out of line on all three. Still BLOCKED-BY `0xb7430` (`/Ob1`), `0x1c4a80` (compiled without `/Ob1`) and
// `0xdc370` expansion inside `capsule_update_1e55d0`. Body unchanged at 262.
// @retail 0x1e55d0
void __stdcall function_1e55d0(s_biped_physics_move *move, void *physics, s_biped_physics_output *output)
{
	byte *out = (byte *)move;
	byte *state = (byte *)physics;
	byte const *input = (byte const *)output;
	*(long *)out = 0;
	*(vector3f *)(out + 0x24) = *(vector3f const *)(input + 0x100);
	*(vector3f *)(out + 0x18) = *(vector3f const *)(input + 0xf4);
	vector3f &velocity = *(vector3f *)(out + 0xc);
	velocity = *g_4687a4;
	*(long *)(out + 4) = 0;
	out[8] = false;
	out[0x54] = false;
	*(vector3f *)(out + 0x58) = *(vector3f *)g_468788;
	*(vector3f *)(out + 0x64) = *g_4687a4;
	if (state[1] > 0) --state[1];
	switch (*state)
	{
	case 1: function_1f0450((s_shape_state *)(state + 0x10), out, (s_shape_carrier_contact const *)input); break;
	case 2: function_1fa810((long *)(state + 0x10), (s_motion_adjustment_result *)out, (s_motion_adjustment const *)input); break;
	case 3: function_1ec690(input, (s_state_c570 *)(state + 0x10), out); break;
	case 6:
	{
		real ticks = (real)g_510c54->field_2_3 * 0.3f;
		long rounded;
		rounded = real_to_long(ticks);
		state[1] = (byte)rounded;
		function_1eb6f0((s_ease_input *)input, (s_ease_state *)(state + 0x10), (s_ease_output *)out);
		break;
	}
	case 4:
	case 5: function_1fc4b0((s_tracked_point *)(state + 0x10), (s_tracking_output *)out, (s_tracking_state const *)input); break;
	default: __assume(0);
	}
	function_1e5b50(state, (s_contact_dispatch_output *)out, input);
	if (INPUT_SHAPE(input))
	{
		s_havok_component *component = havok_component_get(*(long *)(input + 0x18));
		byte *body = (byte *)havok_component_rigid_body_get(0, component);
		c_z_shape_view *current = *(c_z_shape_view **)(body + 0xc);
		bool compound = current->v5() == 0x17;
		current = *(c_z_shape_view **)(body + 0xc);
		bool same = current == INPUT_SHAPE(input) || compound && *(c_z_shape_view **)((byte *)current + 0x30) == INPUT_SHAPE(input);
		if (same) *(dword *)out |= 2;
		else if (INPUT_SHAPE(input)->v5() == 7)
			capsule_update_1e55d0(INPUT_SHAPE(input), component, input, out);
		else if (INPUT_SHAPE(input)->v5() == 4 || (INPUT_SHAPE(input)->v5() == 0x15 && (*(c_z_shape_view **)((byte *)INPUT_SHAPE(input) + 0xc))->v5() == 4)) *(dword *)out |= 2;
		else *(dword *)out &= ~2;
	}
	if ((*(s_biped_movement const *const *)(input + 8))->flags & 0x20)
	{
		long object_index = *(long *)(state + 4);
		function_b7740(object_index, &velocity, NULL, false);
		function_1c4b00(object_index, &velocity, NULL, 1);
		if (&velocity && dot3f(&velocity, &velocity) > 0.0001f)
		{
			function_b9b90(object_index, false);
			function_b7360(object_index);
			function_bba20(object_index);
		}
		point3f position;
		real rate = g_510c54->rate;
		position.x = rate * velocity.i + *(real *)(input + 0xe8);
		position.y = rate * velocity.j + *(real *)(input + 0xec);
		position.z = rate * velocity.k + *(real *)(input + 0xf0);
		byte *object = (byte *)object_get(object_index);
		bool active = (*(dword *)(object + 4) & 0x100) != 0;
		if (active) function_b87b0(object_index);
		if (*(long *)(object + 0x14) != NONE ||
			(position.x >= -32768.0f && 32768.0f >= position.x && position.y >= -32768.0f &&
			32768.0f >= position.y && position.z >= -32768.0f && 32768.0f >= position.z))
		{
			*(point3f *)(object + 0x64) = position;
			object = (byte *)object_get(object_index);
			if (*(long *)(object + 0xd4) != NONE) function_b58c0(*(long *)(object + 0xd4), 2);
		}
		function_1c4a80(object_index, false, false);
		if (active) function_b8600(object_index, 0);
		function_bba20(object_index);
	}
}
