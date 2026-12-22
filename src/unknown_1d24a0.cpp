#include "object_tag_definitions.h"
#include "unknown_11c920.h"
#include "unknown_1cec30.h"
#include "unknown_1eb550.h"
#include "object_markers.h"
#include "unknown_1428b0.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"
#include "vector2f_products.h"
#include "vector2f_normalize.h"
// @flags /O2 /arch:SSE /Gr
#define MIN(a, b) ((a) > (b) ? (b) : (a))

struct s_object;
s_object *function_badc0(long arg_0, dword arg_1);
word *function_def30(long arg_0);
void function_119250(long arg_0);
transform4x3f *function_ba160(long arg_0, transform4x3f *arg_1);
real function_30bf0(vector3f *arg_0);
real magnitude3d(vector3f const *arg_0);
bool __stdcall function_a75d0(vector3f *arg_0, real arg_1);
quaternionf *function_141f60(matrix3x3 const *arg_0, quaternionf *arg_1);
matrix3x3 *function_142eb0(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
void function_11d790(quaternionf const *arg_0, real *arg_2, vector3f *arg_1);
void havok_component_rigid_body_angular_velocity_get(s_havok_component *arg_1, long arg_0, vector3f *arg_2);
void havok_component_rigid_body_linear_velocity_get(s_havok_component *arg_1, long arg_0, vector3f *arg_2);
real havok_component_rigid_body_mass_get(long arg_0, s_havok_component *arg_1);
void havok_component_rigid_body_angular_velocity_set(long arg_0, s_havok_component *arg_1, vector3f const *arg_2);
real function_1d2280(bool arg_0, bool arg_1, real arg_2, real arg_3, real arg_4, real arg_5, real arg_6, real arg_7, real arg_8, bool arg_9, real *arg_10);

struct s_1d24a0
{
 signed char field_0;
 signed char field_1;
 byte field_2;
 signed char field_3;
 long field_4;
};
struct s_1d24a1
{
 dword field_0;
 long field_4;
 long field_8;
 long field_c;
 real field_10;
 real field_14;
 real field_18;
 real field_1c;
 real field_20;
 real field_24;
 real field_28;
 real field_2c;
 real field_30;
 real field_34;
 byte field_38[0x54-0x38];
 real field_54;
 real field_58;
 real field_5c;
 byte field_60[8];
};
PRIVATE __forceinline double function_1d24a1(vector3f const *arg_0, vector3f const *arg_1)
{
 return (double)arg_0->i * arg_1->i + (double)arg_0->j * arg_1->j + (double)arg_0->k * arg_1->k;
}
PRIVATE __forceinline real function_1d24a6(vector3f const *arg_0, vector3f const *arg_1)
{
 return arg_0->i * arg_1->i + arg_0->j * arg_1->j + arg_0->k * arg_1->k;
}
PRIVATE __forceinline vector3f *function_1d24a2(vector3f const *arg_0, real arg_1, vector3f *arg_2)
{
 arg_2->i = arg_0->i * arg_1;
 arg_2->j = arg_0->j * arg_1;
 arg_2->k = arg_0->k * arg_1;
 return arg_2;
}
PRIVATE __forceinline void function_1d24a3(vector3f *arg_0, vector3f const *arg_1)
{
 arg_0->i += arg_1->i;
 arg_0->j += arg_1->j;
 arg_0->k += arg_1->k;
}
PRIVATE __forceinline long function_1d24a5(real arg_0)
{
 long local_0;
 __asm
 {
  fld arg_0
  fistp local_0
 }
 return local_0;
}

PRIVATE __forceinline real function_1d24a7(point3f const *arg_0, point3f const *arg_1,
 vector3f const *arg_2, vector3f *arg_3)
{
 vector3f local_0;
 local_0.i = arg_0->x - arg_1->x;
 local_0.j = arg_0->y - arg_1->y;
 local_0.k = arg_0->z - arg_1->z;
 real local_1 = dot_product2d((vector2f const *)&local_0, (vector2f const *)arg_2);
 local_1 += local_0.k * arg_2->k;
 vector3f projection;
 vector3f_scale(arg_2, local_1, &projection);
 vector3d_from_points3d((point3f const *)&projection, (point3f const *)&local_0, arg_3);
 return function_30bf0(arg_3);
}
// score 159 (was 381): 4260/4259 B, frame 0x1d4, 982 instructions each. Left: the option word's register in the first
// flag pair, the marker call's argument setup, the type byte's load, the k products of Block 2's two forward
// projections and Block 3's scale (retail has forward.i and forward.j on the right and forward.k on the left in all
// three), the second marker call's argument order and Block 4's angular dot order.
// Earlier 381 (was 502): 4262/4259 B, frame 0x1d4, 982 instructions each. Exit displacement
// at +0x14, then the option word in ECX vs EAX and early component reload at +0x197.
// The high flags, marker setup, type byte, forward projections, second clamp and angular
// dot still differ. Both linear wide dots now sum k,j,i as in retail.
// Earlier 502 (was 510): 4259/4259 B, frame 0x1d4, first diff +0x198 (981/982 insns, al=167, mk=58).
// M3 lane GB r136 kept calling existing function_1d24a1(&local_63, &local_29) in Block 4 (fixing
// all 30 insns of Block 4's local_63 scale/subtract except the hoisted g_510c54 load; plain check
// confirmed 502 at 4259/4259 B, +0x198). Remaining: first flag pair register/order, second flag pair
// and marker setup, mov cl vs movzx ecx type byte, Block 1/2/4 wide-dot orders, Block 2 local_50
// register rotation and limit clamp, and Block 3's 1-insn missing k-scale movaps (causing a 303-line
// shift from 0x1d3052 to the end). Earlier 510 (was 626): 4256/4259 B, frame 0x1d4. Exit displacement +0x14, first changed load
// at +0x197 puts the option word in ECX instead of EAX and reloads the component early. The
// second flag pair, marker setup, type byte, first wide dot and the last two scales still differ.
// The displacement and both velocity dots now add j,i,k as in retail. F584 below.
// Earlier 626 (was 636; M3 lane GD r42: all six tick-rate reads through shared component_time_step in
// include/unknown_1cec30.h and both gravity reads through existing physics_gravity_get; earlier 636 (was 642; w5i:
// the double dot helper summed i, j, k, block 1's call taking the direction first; earlier 642 (was 705))): m3 lane 7
// r270 kept the swap-remove as a remove_at member of the contact list (used here and by 0x1d2070), the loop head
// reading the component's list field, and the in-place subtracts through the existing vector3d_from_points3d (its
// entry at the end).
// Earlier first line: 705 (was 736): m3 lane 3 r342 kept the angular coefficients read from the record at each use and the three
// hand-written velocity and position differences through the existing vector3d_from_points3d (its entry at the end).
// Earlier first line: 736 (was 746): M3 lane GA r8 kept `function_142eb0(&local_24.matrix.rotation, &local_60.rotation, &local_61)`
// (behaviour fix: 0x142eb0 takes its right matrix in EDX and its left in ECX, and retail's call at 0x1d317e passes
// local_24's rotation in EDX and the transposed body rotation in ECX; main had the two swapped; 808 either way at m3
// review) and a `MIN` slew in the tail, which gives the 30 points (`if (local_74 > local_72) local_72 =
// MIN(local_72 + local_70, local_74); else local_72 = MIN(local_72 - local_70, local_74);`, matching retail's entry `push
// ebx` and entire 79-instruction tail `0x1d343a..0x1d3540`, 838 -> 808 plain, 4260/4259 B, aligned 247 -> 223, masked
// 123 -> 112); earlier 838 notes follow. Earlier first line: r143, m3 lane 8 r221, m3 lane 11 r152 and r158 unchanged (r152's line just above the marker); the 780 removal through the shared Havok array's remove_at lost matched 0x54590 in the full check (see the end of this note). Earlier first line: score 838: m3 lane 11 r141 reached 780 with the list local moved from the loop head to the removal (the head reading the component's field itself), not kept at review (a moved declaration, kept only on a byte match; lead in the r141 note below). Kept: the three rigid-body reads through the existing havok_component_rigid_body_get (838 alone, no rise). The r141 note shows the loop head is not blocked by 0xbadc0. Earlier 838 (was 895): m3 lane 11 r139 kept the validity tests nested around the body with the removal after it, the slot index read from the element, the scale helper as three statements, the motion position copied field by field and the angular residual scaled then added (see the end of this note). Earlier 895 (was 1014): round 116 kept the residual subtract in both limit arms and the record flags read from the field. Earlier at 949 (was 949): retail keeps the argument pointer in ECX and the field it reads in EAX, ours keeps the
// pointer in EAX and the field in ECX; the frame is 0x1f0 against retail's 0x1d4, the second activity flag sits
// at +0xa where ours has +9, and the record pointer and the counter sit at other homes.
// MiniMax A (11-20): no new form, no lower score (949); the first difference is still the argument's register (retail EAX, ours ECX) and the frame (retail 0x1d4 against our 0x1f0), so every later stack home differs, and the rolled scale loop stays unrolled into three multiplies; the cross-file causes stand (BLOCKED-BY 0x24590, 0xbadc0 and the contact array's destructor).
// Earlier score line: 949 (was 949): frame 0x1f0/0x1d4, entry/second activity and record/vector homes remain; earlier 949 (was 902), 902 (was 902).
// Frame 0x1f0/0x1d4 (ours 28 bytes larger), entry argument/flags in EAX/ECX against retail ECX/EAX,
// byte-flag homes and the record/vector homes still differ; the forms below were measured.
// MiniMax B (11-18): no new form, no lower score (949, was 949): the frame is still 0x1f0 against retail's
// 0x1d4, so every stack home differs; retail unrolls the scale helper into three multiplies with both
// vectors in memory while this build rolls the loop, retail reloads the delta from its stack copy after the
// 0x24590 call and keeps two subtract arms, and retail's loop head (the element pointer formed with
// `shl eax,3; add`, the object index in EDI across 0xbadc0) belongs to that callee's own file; the calls,
// the argument values and the float constants are unchanged.
// MiniMax H (11-14): no new form, no lower score (902): this round re-walked retail's listing block by
// block against the source; the conditions, fields, constants and callee arguments agree, so what is
// left opens with the frame and the entry's register roles, and the loop head's shape is settled in the
// callee 0xbadc0's own file; the body is unchanged.
// MiniMax E (11-14): no new form, no lower score (902): the frame is still 0x1f0 against retail's 0x1d4, so every
// stack home differs; retail pushes EBX, forms the element pointer with `shl eax,3; add esi,eax` and keeps the
// object index in EDI across the call to 0xbadc0, whose own file is off-limits here, so the loop head's shape and
// the extra frame slots stay as they are.
// MiniMax E (11-11): no new form, no lower score (902): the frame, the entry/second activity and the record/vector homes remain; the loop head's shape is decided by the callee 0xbadc0, which lives in another file: BLOCKED-BY 0xbadc0.
// MiniMax S (11-11): no new form, no lower score (902): the frame is 0x1f0 against retail's 0x1d4, and retail walks the element array through a computed pointer kept at [esp+0x64] where this build uses indexed addressing.
// MiniMax G (11-12): no new form, no lower score (902): the frame is still 0x1f0 against retail's 0x1d4, the entry flag byte
// still sits at frame+0x09 where retail has frame+0x0a, and the record bit 2 and the second activity byte are still the other
// way round; the loop head's shape is still decided by the callee 0xbadc0 in another file, so the body stands.
// MiniMax B (11-14): no new form, no lower score (902); the frame is 0x1f0 against retail's 0x1d4 (our frame is 28 bytes larger)
// and the difference opens in the first block, so every later home is out of step; the earlier rounds record the work as
// BLOCKED-BY the contact-array destructor, which lives in another file.
// MiniMax R (11-15): no new form, no lower score (902): the frame is still 0x1f0 against retail's 0x1d4, so every
// stack home below the top differs, and the loop head's shape is still decided by the callee 0xbadc0, whose file
// this lane may not edit.
// MiniMax S (11-16): no new form, no lower score (902); retail's scale helper is still unrolled while this build's loop is rolled, the frame stays 0x1f0 against retail's 0x1d4, and the contact array's destructor that blocks the unroll is set in another lane's header.
// Earlier score line: 949 (was 902): frame 0x1f0/0x1d4, entry/second activity and record/vector homes remain.
// MiniMax A (11-18): no new form, no lower score (949 in the reduced image): the first difference is still the argument's register (retail keeps the argument in ECX and tests the field in EAX, ours the other way round) and the frame (0x1f0 against retail's 0x1d4), so every stack home below the top is out of step.
// Earlier 949 (was 949): earlier 902 (was 902); Frame 0x1f0/0x1d4, entry/second activity and record/vector homes remain.
// Earlier score line: 902 (was 902): frame 0x1f0/0x1d4, entry/second activity and record/vector homes remain.
// Earlier at 949 (was 902): Frame 0x1f0/0x1d4, entry/second activity and record/vector homes remain.
// Earlier score line: 949 (was 949): earlier 902 (was 902); Frame 0x1f0/0x1d4, entry/second activity and record/vector homes remain.
// M3 lane 3 r268 (fast, control 949): the three entry flags renamed (time step, newly active, velocity changed) 949
// (same code: the flag bytes stay at +8/+9 where retail leaves +9 between them); the newly-active test with the
// flags-word bit first and the time-step flag second 997; the swap-remove copy reading `[--size]` in one statement 949
// (same code); the speed product written field first 949 (same code); the object-type mask computed at each of its two
// tests (no mask local) 1008 (4283 bytes). The three cross-file causes above (rolled scale loops behind the contact
// array's destructor, 0x24590 treated as clobbering, 0xbadc0 treated as writing memory) are unchanged and their files
// (src/unknown_1cec30.cpp, src/unknown_023540.cpp, src/unknown_0bad50.cpp) are avoided this round.
// Earlier at 902 (was 902): Frame 0x1f0/0x1d4, entry/second activity and record/vector homes remain.
// Walked against retail block by block (b2A, 11-06): conditions, fields, callees, argument order and loop/removal shape agree. One precision
// difference fixed: the angular block's x87 dot product (0x1d31a6-0x1d31f2) adds (i + k) + j, where the helper's other two sites (0x1d289c, 0x1d2c6d) add
// (k + j) + i. The source spells out (i*i + k*k) + j*j; ours adds k*k + i*i first and then j*j, the same grouping. Same score 902.
// Earlier score 902 (was 920): Frame 0x1f0 versus 0x1d4; entry EAX/ECX, delayed EBX, second activity byte and record/vector homes differ.
// Round 105: retail has 23 more mulss, 22 more movss and 15 more movaps, ours ~10 extra counted loops
// (xor/dec/jne/add): retail's scale helper is unrolled. The helper as three statements gives retail's frame
// 0x1d4 and the same 32 calls with matching instruction counts between calls in all but four segments, but
// 4008 bytes and 1199: our build keeps the scaled/residual vectors (local_37, local_40, local_50, local_52) in
// XMM registers where retail keeps them in memory (it loads and stores each component). On that base: the
// residual subtract written in both arms 1181/1161 (retail's layout, frame 0x1d0), the add/subtract helpers as
// loops 1074-1192 (frame grows), all three last-block loops unrolled 1233, plain external helpers 1199. On the
// loop base: locals renamed in either order 920 (identical code), local_1 declared after local_2/local_3
// 1010, local_3 before local_2 920, the record pointer as `data + index` 920, a shared simulating-state
// helper for both body tests 939, a word scale counter 920 (not unrolled).
// Round 97: offset vector built in place (no copy) 1019 (frame 0x1e4, 4167 bytes); body position
// through its pointer 1046 (0x1e4, 4153 bytes): retail is longer, so it has more copies, not fewer;
// marker, accumulated velocity and response output at function scope 920 each (no frame change).
// Round 73: shared flags word for both entry tests 920; set-then-clear second flag 1019; result/accumulator
// declared first 927; `>=` threshold flag 994; record object field read first into a named local 923.
// Earlier: frame 0x1f4 versus 0x1d4; entry EAX/ECX, delayed EBX and record/vector homes remained.
// Earlier 1218 from 1259: frame agrees; early EBX save, array/entry allocation and delta reloads differ.
// Function-scope linear change 1259; function-scope velocity outputs 1259; broader matrix workspace 1259;
// inline depth one 1259; counted angular residual 1218, kept after plain check.
// Earlier 1214 from 1218: frame 0x1d0 versus 0x1d4; early EBX/entry allocation and vector reloads differ.
// Direct radial residual loop 1282; planar residual loop 1261; angular residual loop 1214, kept;
// displacement loop 1246; all three residual loops 1227.
// Earlier 1207 from 1214: frame 0x1d4 restored; early EBX, entry homes and vector reloads remain.
// Record-scope angular residual 1214; function-scope angular change 1214; early angular axis 1214;
// native removed-slot element 1214; one record option-word read for all four flags 1207, kept.
// Earlier 1016 from 1207: frame 0x1e8 versus 0x1d4; early EBX, entry homes and vector reloads remain. Plain
// scale helper loop 1016 kept; add loop 1233; subtract loop 1126; all three 1328; shared planar difference
// 1207; scale/subtract 1123; scale/add 1261; add/subtract 1201.
// Scale helper void result 1016; unsigned/signed-word ordinal 1016/983 plain; counted while
// 1016; equality termination 1016. Word counter fully unrolls; frame grows four bytes.
// Complete linear coefficient observations 966; angular pair 953 kept (plain); shared limits 1011;
// linear/angular 980; linear/limits 1065; angular/limits 979; all 1065; all/read-only record 1065.
// Round 155: five alternate scale formal orders, source-first add/subtract and all three
// helper orders together 953 each; every definition and call restored.
// Native scale input/output/both coordinate cursors 1045/1032/953; end cursor 993;
// add/subtract/both coordinate cursors 1155/1115/1218; all producer cursors 1212 (fast).
// Original scale word ordinal, angular coefficient pair and all helpers restored.
// Native scale/add/subtract input values singly and in pairs/all [1295, 992, 977, 1455, 1456, 1130, 1555];
// all with planar input values 1746. Original helpers and coefficient pair restored.
// Complete native vector outputs in scale/add/subtract helpers 1291/1048/984; scale-add/scale-subtract/add-subtract/all 1466/1434/1147/1610;
// all native vector outputs with completed planar workspace 1668. Original helpers and accepted loop/coefficient pair restored.
// Scale signed-byte/unsigned-byte/unsigned-word ordinals 953/953/953; unsigned-word scale with signed-word
// add/subtract/both loops 1152/1115/1215; all unsigned-byte/signed-byte producer loops 1215/1215. Original
// helpers and coefficient pair restored.
// Earlier declarations of vector workspaces local_75, local_37, local_40, local_43, local_50,
// local_52, local_53 and local_58 each 953.
// Round 137: response pairs 34/48, 34/56, 34/66, 48/56, 48/66, 56/66 959,959,957,933,920,925;
// all responses at record/function scope 979,979;
// triples 34-48-56/34-48-66/34-56-66/48-56-66 973,974,987,959;
// disjoint pairs 34-48+56-66/34-56+48-66/34-66+48-56 987,986,984.
// Selected t5 920 plain; the same real response output is read before its next write.
// Round 140: Shared change pairs 37/50,37/58,37/59,50/58,50/59,58/59 and linear/all phases
// 969/945/988/945/988/956/960/1012; residual pairs 40/52,40/68,52/68/all 1012/966/988/1027; axis pairs
// 31/43,31/63,43/63/all 1004/991/980/1018. Existing shared scale on the retained response graph, with shared
// changes and consistent flag reads 1199/1201/1188/1200; all restored. Shared linear changes recover frame
// 0x1d4 at 960; input and record homes still differ.
// Matrix output in dead body rotation, alone/with first/third/both response outputs
// 931/986/959/987; in dead marker rotation 946/978/952/985. Original separate product
// matrix, response outputs, helper calls and complete body restored.
// Native current record value/point setter/both 1003/935/1009; live option word
// 1007, with record/point setter/both 990/1005/985; full component aggregate 985.
// Record value fixes entry registers, point setter fixes the second byte home; all restored.
// Record memmove, center/input/initial-vector library copies and combinations
// 999/920/920/920/999/999/920/999; record copy recovers entry registers but frame grows to 0x1f4. All restored.
// Round 227: Direct array/entry/tag bases, each pair/all, all with descriptor 966/968/1135/997/1153/1160/1193/1405.
// Original body and all helpers restored.
// Round 202: Linear workspace ending 920; rotation/quaternion endings, their pairs with linear,
// both endings, all three and all with tag-chain ending 938 each. Original lifetimes restored.
// Round 364: second activity word/admission byte/both/first activity word
// 997/920/997/993; first-second/first-admission/all/all words
// 988/993/988/987. Word activity can recover entry registers but not frame; all restored.
// Entry predicate long/bool, bool/long, long/long, short/long carriers
// 996/1012/953/1003; complemented step/admission/both 1013/920/1013;
// long/short entry carriers 981. Original entry predicates and full body restored.
// Round 172: native actual-vector reference formals in scale/add/subtract, seven nonempty
// subsets and all with native planar inputs/output, all eight 920. Original pointer contracts,
// helpers and body restored; entry carriers, frame 0x1f0/0x1d4 and record/vector homes remain.
// Round 161: Native external option dword/word/byte units 1007/965/1006; read-only selected record
// with those units 1007/965/1006; native twelve-byte descriptor 920; descriptor plus dword options
// 1007. All declarations, flag observations and original body restored.
// Round 176: Library source captures in scale/add-subtract/both/planar/scale-planar/
// add-subtract-planar/all 1310/1130/1552/1072/1500/1341/1762; all with projected output copy 1796.
// Original helpers, short scale loop, response sharing and coefficient pair restored.
// Round 33: Ordinary inline scale/add/subtract subsets, then all with planar producer: 920/920/920/920/920/920/920/920. Original forced producers, body and response sharing restored.
// Round 388: Shared complete linear/angular change accumulator 1007; with intermediate
// change pairs 37-50/37-58/50-58 or all linear changes 1003/1008/1008/1027;
// with linear residual/axis reuse 1024/1018; all three reuse families 1064.
// Original separate accumulators and all intermediate vectors restored; entry/frame homes remain.
// Round 257: Final rounded-step/level/target declaration pairs at entry, all seven
// nonempty subsets, then all with native scalar role names: 920 each. Every conversion
// and read stayed at its producer; original declarations and complete body restored.
// Round 268: Shared constraint error/axial speed/residual speed, seven subsets, then all with speed
// change: 975/979/991/974/974/991/974/974. Original body restored.
// Round 41: Native signed body-slot and composed owner/other activity carriers:
// [997, 1001, 921, 970, 956, 1010, 1011, 1008]. Narrow byte/short slots recover entry ECX/EAX at unchanged frame 0x1f0;
// body and record/vector homes still differ. Original slot, predicates, helpers and body restored.
// Round 195: Complete wide-dot/real-dot/planar product groups and their four
// combinations 947/938/938/954/947/920/954; all with projected-vector result
// 958. Original kernels, short scale loop, coefficient pair, solver response
// sharing and full body restored; entry, frame and record/vector homes remain.
// Round 203: existing shared scale/accumulation/real-dot kernels, seven
// subsets and all with shared displacement 1199/920/920/1199/1199/920/1199/1199.
// Coordinated solver inline declaration on counted/expanded kernels 920/1199;
// existing center point setter on expanded scale/scale-add 1168/1168.
// Point production retains the expanded entry pair and grows frame to 0x1d8;
// all helpers, declarations, original center copy and body restored.
// Round 97 (lane 7): the angular accumulate through the existing vector3f_add_scaled 961 alone; with the
// angular residual as three statements 902 (4267 bytes); with the residual through the existing
// vector3d_from_points3d instead 902, kept (retail keeps the accumulated vector in XMM registers to the join);
// the residual helper alone 913; the two linear-block residual subtracts through the same helper too 906,
// either one alone 902 (same code); on 902 a long scale counter 933; the attached object index read once into
// a named local 926. A renamed second activity bool moves no byte slot.
// Round 455: Shared scaled accumulation at radial correction/planar projection/both/planar correction/
// radial-planar corrections/both planar sites/all: 941/917/941/917/941/917/920; all with existing
// point-difference producer 920. Frame remains 0x1f0; original residuals, helpers and body restored.
// Round 255: existing shared difference API in the repeated subtract kernel, crossed
// with radial/planar residual and initial displacement consumers, all eight 920.
// Original kernels and full body restored; frame 0x1f0/0x1d4 and entry/record/vector homes remain.
// Round 477: Add/subtract publication ikj/jik/jki/kij/kji 903/902/903/903/903; add-only jki/kji and subtract-only kji 904/904/904.
// Original repeated producers, short scale loop, accepted angular consumers and complete body restored; frame 0x1f0/0x1d4 and entry/record/vector homes remain.
// Round 268: scalar maximum selections at radial/planar/axial/angular response joins,
// linear pairs 1-2/2-3, axial-angular pair and all four, all eight 902. Original branch updates restored.
// Round 448: Early captured bit-25/26 options 993/993/989; late captured bit-2/1
// options 949; the three combinations 907/907/907, complete role names 907.
// Original option lifetimes and all kernels, response sharing and body restored.
// Round 237: native wide-dot/real-dot/planar input values, seven nonempty subsets 1249/1274/1605/1145/1402/1446/1741;
// all with long scale ordinal 1682
// Original executable body and helpers restored.
// Round 50 (m3 lane 11, fast): retail's byte slots hold local_17 (record bit 2) at +9 and local_1 at +0xa where
// ours has them the other way; local_17 renamed to sort before local_1, local_1 renamed to sort after it,
// local_17 declared at the top, local_17 declared between local_0 and local_1: 902 each (identical code); the
// early return as a single-exit if 902 (identical code).
// Round 65 (lane 16, fast): address-taken homes mapped from both listings: the marker, quaternion, body matrix
// and product matrix stack identically at the top (each 0x1c higher in ours); the gap is all below the marker.
// Retail keeps the second-block and angular response fractions in separate homes (+0xdc, +0x2c; ours shares
// +0x10), the angular block's real output at +0xf4 next to the first block's response output (+0xf8). Each block's
// response fraction declared in its own block 935 (frame 0x1f4; homes +0xf8/+0x20, not retail's); the one-use
// motion-position pointer dropped 965 (4284 bytes); the first block's difference through the existing
// vector3d_from_points3d without the staging copy 961 (frame 0x1e4, 4235 bytes); split responses with it 968.
// The body slot index read once into its local everywhere (the angular block's three direct field reads through
// the local) 941 (4232 bytes); the re-read after the lookup calls dropped 985 (frame 0x1ec); both 999.
// Round 217: standard slot upper, paired byte bounds and response-fraction bounds, seven subsets,
// then all with target-level bound: 998/980/1046/963/1006/1067/1131/1135. Original restored.
// Round 331: Complete factor-first scale, reversed wide-dot and real-dot multiplicands, seven subsets
// and all with planar product order: 902 each. Original private kernels and complete body restored;
// entry/frame, second activity byte and lower vector/scalar homes remain.
// Round 259: Shared scale for radial/planar/axial/angular/radial-planar/radial-angular/planar-angular/radial-planar-angular phases
// 1009/1014/912/939/1136/1090/1074/1206. Original body and producer sites restored.
// Round 283: reverse scale short/long/signed-byte 902/929/902; reverse short scale with reverse
// add/subtract/both 1086/1060/1158; with forward add/subtract loops 1157; all reverse long 1239.
// Original producers, accepted angular consumers and full body restored; frame and entry homes remain.
// Round 237: native wide-dot/real-dot/planar input values, seven nonempty subsets 1249/1274/1605/1145/1402/1446/1741;
// all with long scale ordinal 1682
// Original executable body and helpers restored.
// Round 241: In-place direction-to-residual storage at radial/planar/angular sites,
// singles/pairs/all 946/934/939/954/962/954/963; all with shared radial/planar differences 963.
// Original separate direction/residual vectors, short scale loop and complete body restored.
// Round 245: existing component upper-bit field at admission/activity/publication, seven
// subsets 904/902/904/902/904/902/904; all with test-produced activity result 999.
// Original component flag observations and publication, helpers, solver-response sharing
// and complete executable source restored; entry/frame and activity/vector homes remain.
// Round 293: Owner/other body-simulation result preset/fill and exhaustive outcomes, singles and all
// pairings: 945/983/992/966/984/992/991/993. Original predicates, kernels and full body restored;
// entry/frame and activity/record/vector homes remain.
// Round 235: Full selected coefficient value, early bit-25/26 and late low-option subsets
// 998/990/990/993/993/998/998/990. All recover entry ECX/EAX and activity-byte home,
// but frame grows to 0x24c versus 0x1d4. Complete original body restored;
// entry/frame, activity and lower record/vector homes remain.
// DL227: Composed owner/other simulation-result
// byte-bool/word-bool/bool-byte/bool-word/byte-byte/byte-word/word-byte/word-word carriers:
// 902/929/902/982/902/982/929/980. Other-result word forms use frame 0x1ec at 982/980; original
// Boolean expressions restored; entry EAX/ECX, frame 0x1f0 and activity/record/vector homes
// remain.
// DL230: complete explicit add/subtract/standalone vector updates, seven subsets: 902/902/902/902/902/902/902/903.
// Last form also names every complete coefficient gate; original kernels and body restored.
// Round 345: Existing native setter for complete initial linear/angular change and fallback direction values, seven subsets; all with the existing staged displacement producer: 954/912/951/947/991/942/960/960.
// Original executable source restored; Entry EAX/ECX, frame 0x1f0/0x1d4, activity/record/vector homes remain.
// DH277: complete linked-component conditional/compound/nested/failure-first outcomes 901/901/902/992; each
// with result declaration before object lookup 901/901/902/992. One-point leads rejected; all original
// tests, fields, kernels and body restored.
// Round 77 (m3 lane 12, fast control 902): retail reads the element's object field once into EDI ahead of the
// record lookups, materialises the element pointer (`shl 3; add`) and spills it, and clamps the byte body slot
// from AL. A named object-index local read before the record lookups 951 (4283 bytes), after them 926; the first
// block's difference written straight into its normal (no staging copy) 961 (frame 0x1e4, 4235 bytes), with
// the late object-index local 966; the element pointer as `(s_1d24a0 *)data + index` 902 (same code). Original
// body restored.
// Y522: Existing body getter at owner activity/other activity/center, seven subsets
// 902/902/902/902/902/902/902; all with existing free matrix getter 902.
// Original body observations, center snapshot, kernels and complete force body restored.
// DL243: Actual escaped radial/axial/angle output role-name subsets, then the shared response
// name: all eight 902. Saved canonical vertical/mass/high-response option decisions in byte
// storage, seven subsets: 902/989/989/985/985/1030/1030; all four in word storage 1058. Original
// names, Boolean domains and complete body restored. Frame 0x1f0 versus 0x1d4, entry
// receiver/flags, activity byte and lower scalar/vector homes remain.
// DL248 (reduced): Existing scale returned outputs at immediate radial/planar/angular consumers,
// subsets 1..7 [902, 902, 902, 906, 902, 902, 906]; all with axial accumulation 906. Existing
// out-of-line quaternion/inverse/both returned-pointer chains, then all private/output chains [894,
// 899, 900, 904]. Frame 0x1f0 versus 0x1d4; entry receiver/flags, activity byte and lower scalar/vector
// homes remain. NOT kept: Private producer consumers tie or regress; quaternion-return chain 894
// removes the retail q-address copy and moves quaternion/body homes, so its eight-point preview gain is
// unsupported; other out-of-line chains fail the gain threshold. Original executable source restored.
// Round 128 (lane 8, fast control 902): retail reads the record's flag word from memory again for the bit-25/26
// flags and walks the element with a pointer (`[esi + 3]`). Tried: the flag word read at each use (no record_flags)
// 964 (4248 bytes); the element as `data + index` 902 (same code); the clamp test without the NONE-default
// local 917; the activity flag tested before the list pointer 933; the list read through arg_0 at each use (no
// list local) 955.
// Round 42 (m3 lane 2, fast control 902): mnemonic census against retail: ours ~10 rolled scale loops (dec 12/2,
// mulss 35/58, movaps 19/32); a long scale counter re-measured 933 and still rolled (mulss 35). The bit-13 test as
// `!(flags & 0x2000)` 939; the four record option bits as `(flags & mask) != 0` 902 (same code); the zero vector
// copied before `if (!local_21) continue;` 909; the shared response fraction declared at function scope 902; the
// body-slot clamp as a NONE default plus `if (local_14)` 917 (4283 bytes). Original body restored.
// Round 81 (m3 lane 12, fast): the record's object index named once (three uses) 926 (4283 bytes); the clamp,
// its test and the simulating query on the record's byte field directly 955 (4244); the second entry flag
// renamed 902 (same code); the record flag word read at each bit test 964 (4248); the entry flag as `>=` 1009.
// Round 79 (m3 lane 16, fast): the mass-center point copied without the pointer local 965 (4284 bytes); a
// block-scoped response fraction in each of the two blocks that share it 935; the clamp compared inline without
// the NONE-default count 917 (4283 bytes); the linked component as one ternary 901 (one point, not kept); the
// record flags read at each use 964 (4248 bytes). Retail keeps the array header in EBX across the loop (reloaded
// at the top, reused by the swap-remove block) and saves EBX; ours never uses EBX here.
// Round 144 (m3 lane 5, fast = full 902): local_17 renamed to sort after local_0 902 (local_1 stays at +9, retail
// +0xa); the body position read through its pointer (no copy) 965 (frame 0x1e4, 4216 bytes); the accumulations
// through the existing vector3f_add 902 (same code); the scale helper replaced by the existing vector3f_scale 1181
// (retail's frame 0x1d4, 4026 bytes: the vectors stay in registers); the helper's loop as `scale * component` 902.
// Original body and helpers restored.
// Round 49 (m3 lane 15, fast control 902): swap-remove as `data[i] = data[--size]` 902 (same code); the removed
// element overwritten through the element pointer 902 (same code); the linked-object test without the repeated
// `!= NONE` (the pointer is already NULL then) 961 (4251 bytes); owner activity as `local_1 || (...)` 989 (4248);
// other activity as `local_20 || ...` 970 (4254).
// P312: Wide-dot left/right and complete real-dot native value-formal masks 1/2/4/3/5/6/7,
// then immutable complete inputs: 1117/1117/1274/1250/1424/1395/1606/1606. NOT kept: no match;
// native input copies enlarge frames/extents. Original pointer kernels and complete body restored.
// Round 84 (m3 lane 9, fast control 902): retail's scale helper is unrolled with memory homes. In the compile-only
// harness (no /GL) our scale loops unroll, and the frame comes to retail's 0x1d4, only when the body has no destructor
// call: the contact array's `delete` (its inline destructor; every destructor spelling tried, inline, out-of-class,
// template or inside an inlined helper) stops VC unrolling every loop in the function. Under LTCG the delete removed
// (diagnostic only) still leaves the loops rolled, 956 (1072 also without the asm conversion), so a second cause that
// only LTCG shows remains. Forms: long counter 933 (rolled, cmp/jl); dword counter 933; the entry test wrapping the
// body (single exit) 902 (same code); the attached object index in a named local right after the element pointer
// (retail reads it first) 951; the attached component set in an if/else 901 (one point, not kept). All restored.
// DL260: Existing scale/add/subtract kernels with deduced actual vector input types, seven subsets, then existing planar kernel: 1087/1140/1099/1327/1320/1295/1505/1644.
// NOT kept: no exact native form; original complete executable source and every temporary contract restored.
// Round 129 (m3 lane 7, fast; aligned/masked control 548/232): the attached object index named before the lookups 951 (556/237), with the lookup nested under its test 977 (555/236), nested without the name 977 (551/235); removal as an else arm after
// the body 902 (same code); position copied by field 947 (4283 B, 530/219), both 947. Register-masked 366 by line: retail's lower vector/scalar homes still rest on the rolled scale loops; the `inline` lead on 0x24590 stays a coordinator question (it raises other callers).
// M383: Absolute-value APIs at entry/radial/planar bound families, subsets 1/2/4/3/5/6/7,
// then all double APIs with real results: 900/927/944/931/945/974/975/974. NOT kept:
// two-point entry lead fails the gate; native conditional bounds, helpers and full body restored.
// Round 148 (m3 lane 6, fast; aligned in brackets, control 902 [681]): HELD LEAD, needs a ruling on a shared helper: `inline` on
// magnitude3d's definition (0x24590) makes our build spill live xmm values across that call as retail does. Recipe, 849 [384],
// 4241 bytes: the scale helper as three statements (retail's frame 0x1d4 and calls), the rigid-body position copied field by
// field, the subtract in both arms at the two limit sites, the record flags read from the field at each pair (second-bit flag
// first), the removal path as an else arm after the body with no long index local at the test, `inline` on 0x24590. On the way:
// three statements 1181 (4026) [546], with n[] the same, through local pointers 1174; position copy 1173 [539]; both arms 1144
// (4070); `inline` alone 934 (4299) [707]; all with it 956 (4252) [415]; flag reads 897 (4241); product operand swaps 897; else
// arm 861 [395]; attached index first 987; coefficients at each use 893 (4211) [366], frame 0x1cc; `!(a > b)` limit form 863;
// flag order second pair 862; rate product swap 861; local copy field by field 964. Without `inline`: that recipe 1069 (4068)
// [546]; file-local inline or forceinline declaration 1069; each form alone on the body below 964/955/947/906/968/977/926, so
// none is keepable. Plain check of the callers with `inline`, nothing lost, 0x1d24a0 861, but 0xf8eb0 946->1030, 0xd1e10 542->596,
// 0x185be0 622->958, 0x1aa0d0 375->402, 0x2c0d60 882->952, 0xf6d10 749->759 (aligned mixed: three fall, three rise).
// M3 lane 10 r73 (fast; aligned/masked in brackets, control 902 [681/535]): an empty else arm on the body block 1002 (4283) [690/542]; three-statement
// scale helper re-measured 1181 (4026) [546/436], with that else arm 1185 [555/440], as plain `inline` 1181; one flags local for both entry tests 926
// (4283) [686/546]; the element read through its array expression at the attached-object test 902 (same code); response fraction as a struct member
// through a reference 926 (4283) [686/546]; const record flags 902 (same code). Two untried leads from matched 0x247fd0: `lea dst, [idx + base]` where ours
// has `add idx, base; mov dst, idx` is the sum written twice; and an x87 store followed by a split memory compare wants the existing cross-file helper.
// M383: Absolute-value APIs at entry/radial/planar bound families, subsets 1/2/4/3/5/6/7,
// then all double APIs with real results: 900/927/944/931/945/974/975/974. NOT kept:
// two-point entry lead fails the gate; native conditional bounds, helpers and full body restored.
// T61: Actual wide-dot left/right/both and real-dot left/right/both reference inputs,
// both complete dot interfaces, then both with planar input references: eight at 902.
// NOT kept: native input identities do not recover the entry pair or frame; original kernels
// and complete body restored.
// MiniMax E (11-04): the residual subtract in both limit arms 1065, the subtract helper taking a scale in both arms 1017 and with a scale variable 1009, the contact array hoisted out of the loop 1004, the fused scaled subtract in both limit arms 1016 and in the radial arm only 996 or the planar arm only 1017; no lower score.
// M3 lane 16 r91 (fast; aligned unmatched in brackets, control 902 [548]): retail's in-loop byte homes are record bit 2
// at +9 and the second activity flag at +0xa (ours the other way round); record bit 2 renamed to sort before the activity
// flag 902 (same code: names do not move these homes); the clamp tested in the condition after the null test (no clamped
// local) 917 (4283 B) [552]; the removal as one `data[i] = data[--size]` statement 902 (same code); the body position
// copied without its pointer local 965 (4284 B) [612]; the record flags read from the field at each use (retail reads
// the word twice) 964 (4248 B) [547]. Retail also keeps the record element as a pointer (`shl eax, 3; add esi, eax`) and
// the attached object index in EDI across the lookup, where ours re-reads `[ebx + edi*8 + 4]` three times.
// M3 lane 12 r93 (fast): LEAD, the unroll blocker found: under LTCG the scale helper's loop unrolls only with a
// `long` counter (a `short` one stays rolled even alone in a three-line body) and only when the function calls no
// destructor (`delete` of the contact array, its explicit destructor call, plain or inside a helper all keep every
// loop rolled; a non-destructor member doing the same frees unrolls them). Long counter with the frees written out
// (the destructor body by hand, diagnostic) 1174 at 4033 bytes but retail's frame 0x1d4, entry pair and scale shape
// (difflib-matched lines 518 against 444 here); with a release member in the header 1168. Forms on this body: explicit
// destructor call plus operator delete 925, with the long counter 930; long counter alone 933 (listed); a byte local
// renamed on the unrolled body 1174 (same code). Next: retail frees the list with no destructor call, so the contact
// array type wants a plain free path (all three users, 0x1cf9f0 and 0x1d2070 matched); the asm conversion is no blocker.
// M3 lane 12 r108 (fast): `local_0 = fabs(arg_1) >= 0.0001f` 1009 (4299 B; round 81's `>=` form, a re-measure); the attached object as a NULL default with `if
// (field_4 != NONE)` around the lookup 902 (masked aligned 538 against 535); the final free through a `contacts` local for the
// test, size and delete 917 (4283 B); the three rigid-body reads through the existing havok_component_rigid_body_get 917 (4283
// B), the owner's alone 902 (same code), the body position's alone 902 (same code), the simulating test's alone 917 (4283 B). Retail frees the list with the destructor body and operator delete inline (0x1d33f9),
// so the unroll blocker is the destructor itself; its other users (0x1cf9f0, 0x1d2070) sit in src/unknown_1cec30.cpp, held by
// another lane this round. Restored.
// M3 lane 3 r225 (fast = plain 902; aligned [exact, stack-masked, register-masked] base [688, 620, 370]): the type mask through the
// existing object-header element (`1 << header->type`) 902 (same code; retail loads the byte with movzx); the mask as a long 902
// (same code); the position copy without its one-use pointer 965 (4284 bytes) [784, 908, 379]; the position read through a pointer
// with no copy 965 (4216, frame 0x1e4) [642, 591, 369]; that plus the scale helper as three statements 1246 (3971, frame 0x1c8)
// [570, 471, 323]; the three statements alone re-measured 1184 (4023, frame 0x1d4) [557, 471, 338]. Retail walks the element
// array through a computed pointer kept at [esp+0x64] (shl/add) where ours uses indexed addressing, and saves EBX at entry.
// Lane 5 r166 (fast alone, control 902): the repeated `field_4 != NONE` dropped from the attached-component test 960 (4251
// bytes); the second read of field_1 into local_15 dropped 984; a named contacts pointer for the final free 917 (4283); local_3
// declared before local_2 902; the attached component chosen by a ternary 901 (one point, not kept); the object lookup as
// `local_13 = NULL; if (...) local_13 = ...` 902; the entry flag as `fabs(arg_1) >= 0.0001f` 1009 (4299); the two field tests
// nested 902; a short loop index 989 (4272); response_fraction declared at the top 902; the contact array pointer read
// once before the loop and used in its test 1004 (4287). All restored. The unroll lead
// (no destructor call) needs the contact array type in include/unknown_1cec30.h, whose other users 0x1cf9f0 and 0x1d2070
// sit in src/unknown_1cec30.cpp (another lane's file this round).
// m3 lane 14 r77 (fast; difflib counts with registers and offsets masked, control 232): retail never tests the attached
// component pointer after its lookup and places the swap-remove block after the body: the validity tests (object index,
// object, component index) as one `if` around the lookup, the slot clamp compared in a nested `if` around the body, the
// body ending in `continue;` and the removal after both, 964 (4267 B, masked 228; close to round 148's removal-after-body
// part, whose own score the note does not single out); on it the clamped slot named again 964, the component pointer
// declared ahead of the tests 964 (both the same code), the record flags read from the field at each bit 972 (4248 B,
// masked 226), the rigid-body position copied field by field (retail's movss copy) 1004 (4283 B, masked 218). Diagnostics (not keepable): a long scale counter with the
// contact-array frees written out 1177 (4030 B, masked 207: listed as 1174), both with the nested tests 1199 (4022 B,
// masked 201). So the nested validity tests and the unrolled scale loops are independent structural fixes.
// MiniMax D (11-10): no new form, no lower score: the removal path as an else arm after the body 902 (4267 bytes),
// the entry flag word in a named local 917, the motion point copied member by member 943 (4283 bytes); all reverted.
// Round 169 (m3 lane 6, fast; control 902): retail reads the record's option word twice (bits 2 and 1, then 25 and 26
// after the two simulating calls), keeps the element pointer in ESI (`shl 3; add`) with the array in EBX, and keeps the
// element's object index in EDI across the 0x0badc0 call. Re-measured on this body: the option word read at each of the
// four flags 971 (4232 bytes; frame unchanged); the attached object index in a three-use local 917 (4283 bytes). New: the
// clamp folded into the removal test 902 (same code); the element's field_1 read at each use with local_15 defined at
// its later assignment 956 (4244 bytes); `local_1 = local_0` cleared by the bit-13 test 941; the element array as a
// named typed local for the element and the removal copy 917 (4283 bytes).
// M3 lane 1 r90 (fast with 0x1152e0, 0x11bce0, 0x1d2280, 0x24590; aligned/register-masked counts in brackets, control 902
// [657/381]): BLOCKED-BY 0xbadc0 for the loop head. Diagnostic, reverted at once: an opaque library call right after the
// attached-object lookup gives retail's head exactly (array header in EBX, element pointer formed by `shl eax, 3; add`, then
// spilled) 979 [686/373], so retail's link treats 0xbadc0 as writing memory (the same held lead as 0xc86e0's; its file
// src/unknown_0bad50.cpp is not ours to edit this round). Forms: the attached-object lookup moved ahead of the record
// lookups 975 [667/399]; the one-use shape pointer local_11 folded into local_12 902 (same code); the angular pair
// (field_58/field_5c) read from the record at each use 906 [653/375] (4250 B). On lane 14 r77's nested validity body
// (re-measured 964 [615/378], 4267 B): the angular pair read at each use 993 [611/376] (4234 B); local_11 folded 964 (same
// code); the attached-object lookup ahead of the record lookups 973 [634/395]. Lane 10 r73's two leads
// from 0x247fd0 do not apply: neither listing has an `add`/`mov` pair or a two-register `lea` now, and the x87 store with its
// split compare after 0x30bf0 is the same on both sides. The unmatched callee 0x1d2280 (26) uses XMM0-XMM7 as retail, so
// its register use does not explain the caller's spills. The other single-point forms I found are already listed;
// the larger causes are cross-file: the rolled scale loops (destructor blocker, include/unknown_1cec30.h) and
// magnitude3d's `inline` (held).
// MiniMax B (11-14, run 75): no new form, no lower score (902); the body is left as it was. What still differs: retail's scale helper is
// unrolled into three `mulss` and keeps both vectors in memory, while this build's rolled loop walks a counter and leaves a 0x1f0 frame
// against retail's 0x1d4; a by-value helper that returns the scaled vector (measured this round) is worse at 1555 (4795 bytes), and the
// earlier unrolled pointer form is worse at 1199 (4008 bytes).
// M3 lane 10 r106 (fast; masked aligned count in brackets, base 366): the matrix product and quaternion conversion as
// two statements (no nested returned pointer) 917 [367] (4283 B); the slot index read into its local ahead of the
// attached-object lookup 946 [359] (4244 B); the other three solver coefficients as `arg_1 * field` 902 (same code); the
// component and slot locals renamed to the other sort order 902 (same code); the angular pair read from the record at
// each use (retail's [ebp+0x58]/[ebp+0x5c]) with a long scale counter 950 [357] (4220 B). Retail re-makes its zero
// (`xorps`) and reloads every live XMM value after both 0x24590 calls although 0x24590 is pure x87.
// MiniMax D (11-17): no new form, no lower score (902): the first difference is still the argument's
// register (retail reads it into EAX and tests EAX, ours into ECX) and the frame (retail 0x1d4 against our
// 0x1f0), so every later stack home differs by four bytes; retail's rolled scale loop is also still
// unrolled into three multiplies with both vectors in memory, which is what decides the frame size here.
// M3 lane 11 r115 (fast with 0x1cf9f0, 0x1d2070, 0x1d1260, 0x24590, 0x1d2280; the baseline is 949 since main made 0x1d1010 a
// member; aligned unmatched [exact/stack-masked/register-masked], base [528/391/229]): the unroll lead with the header free.
// The contact array freed through a plain release member in place of its destructor and operator delete, at all three users,
// with a long scale counter 1170 (4032 bytes, frame 0x1d4) [450/316/206], but 0x1d2070 loses its match (32, 510 bytes: its
// `delete` carries a null test the member lacks). The release member beside the destructor, used here only: 1170 (4032
// bytes) [450/316/206], 0x1cf9f0 and 0x1d2070 still matched. On that, `inline` on 0x24590's definition 1044 (4171 bytes)
// [536/253/144]; with the rigid-body position copied field by field 1033 (4176 bytes) [435/214/121]; with the record flags
// read from the field at each pair as well 1033 (4156 bytes) [434/213/120]. Positionally every one is above the base (the
// body is then 83 to 103 bytes short, mostly the loop head that 0xbadc0 decides), so none is kept; aligned, the three
// cross-file causes (destructor-free release, `inline` 0x24590, opaque 0xbadc0) account for about half of what differs.
// Body, header and both other files restored.
// M3 lane 4 r222 (fast with 0x1cf9f0, 0x1d2070, 0x1d1260, 0x24590 matched and 0x1d2280 26 throughout; control 949, aligned 689):
// the component flags read once into a `dword flags` for the entry test and the bit-13 test 962 (4283 B), as `long` 962;
// the attached-object lookup as `local_13 = NULL; if (field_4 != NONE) local_13 = ...` 949 (same code); the later
// `field_4 != NONE &&` dropped from the component test (local_13 is NULL then) 982; the slot clamp replaced by its range
// test 964 (retail computes the clamp, `movsx`/`jle`/`mov ecx, edx`, so not retail's form). The cross-file causes stand:
// 0x24590 and 0xbadc0 (both files held this round) and the contact array's destructor.
// M3 lane 13 r115 (fast, all restored): the body as one `if (flags & 0x104000) { ... }` with no early return 949 (same
// code); the flags word read once into a named local for both entry tests 962 (4283 B); the was-active bit tested as
// `!(flags & 0x2000)` 951; the activity flag and response maximum declared before the two entry flags 956; the
// contact array pointer read once before the loop test 1003 (4287 B).
// M3 lane 6 r205 (fast with 0x1cf9f0, 0x1d2070, 0x1d1260, 0x24590, 0x1d2280, 0x1152e0, 0x11bce0; control 949, aligned unmatched
// [exact/stack-masked] [528/391]): the flags word in a named local for both entry tests re-measured 962 [532/395]; the
// validity tests nested around the body with the removal after it re-measured on this baseline 964 [533/405]; that with the
// slot byte read from the element at each use and the long slot local defined at its later assignment (retail keeps the
// byte in AL and widens it at the clamp, the compare and the first body lookup) 974 [540/407]; that with the record flags
// read from the field at each bit 983 [538/405]; the entry test as two shifted bit tests of the flags word 1011 (4283 B)
// [524/391] (still `test ecx, 0x104000` with the component in EAX where retail has EAX and ECX the other way round). Retail
// saves EBX with ESI and EDI for the whole function and only EBP around the loop; ours saves EBX with EBP around the loop,
// which is one instruction of shift from the third push to the loop head. All restored.
// MiniMax B (11-19): no new form, no lower score (949): the frame is still 0x1f0 against retail's 0x1d4 and the first
// difference is still the argument's register (retail keeps the argument in ECX and tests the field in EAX, this build
// the other way round), so every stack home below the top is out of step; the loop head's shape is decided by the callee
// 0xbadc0, which lives in another file - BLOCKED-BY 0xbadc0.
// M3 lane 5 r214 (fast; control 949, aligned 528): record bit 1 declared before bit 2 949 (aligned 521); local_2 and
// local_3 declared ahead of the entry flags 956; the activity flag as `!bit13 && local_0` 997; the activity flag as a
// copy of local_0 cleared when bit 13 is set 994 (retail's entry registers, first difference +0x9, but the flag takes
// its own byte at +3); the record loop counter declared at block scope 949 (same code). Both builds are in asm
// slot-ordering mode (inlined fistp helper, cvttss2si).
// M3 lane 15 r116 (fast = plain; control 1014 at 4299 B, frame 0x1f4): main's count rose from 949 when lane 8 r201 put
// `inline` on magnitude3d's definition (0x24590; the old file swapped into the fast image gives 949 again), the round 148
// held lead's condition. Kept: the residual subtract written in both arms at the two limit sites (retail keeps two subtract
// blocks) and the record flags read from the field at each bit (no flags local): 895 (4278 B, aligned 670, frame 0x1f0).
// LEAD (no count change, so not kept): with the scale helper as three statements (retail's unrolled multiplies) and the motion
// position copied field by field (retail's three movss) as well, 895 at 4240 B, frame 0x1dc, aligned 405 (plain 895).
// Steps (fast): subtract alone 951; helper alone 1048 (4167 B); helper with the subtract 958; with the field copy as well
// 952; all four 895; the scale helper with the subtract and the field reads 921; plus the second-bit flag declared first 895 (same as without); plus the
// removal as an else arm after the body with the clamp test written on the field 898 (aligned 377), with the slot locals
// kept 895 (same code). Not kept: the first block's offset through the existing vector3d_from_points3d with no staging copy
// 948 on the old body (frame 0x1e8), 1028 with the kept forms (frame 0x1cc); the angular block's slot index through local_15
// 944 (aligned 736: retail reads the field there); both 964; each block's response fraction in its own block 1012; the
// motion-position pointer dropped 1017; the two in-place differences through vector3d_from_points3d 948 (same code); the
// attached object index named at its tests 895 (same code), named right after the element pointer 901; the angular
// coefficients read from the record at each use 916 (4210 B, aligned 348). Left: retail pushes EBX at entry and keeps the
// element pointer (shl/add) in a stack home with the attached index in EDI; the frame is 8 bytes over retail's 0x1d4.
// M3 lane 11 r139 (h2m fast = check.py --fast = plain; aligned unmatched [exact/stack-masked/register-masked], control 895
// [498/375/209]): kept, 895 -> 838 at 4255 B [340/196/92], first difference +0x9 (retail's entry registers), frame 0x1d8:
// the scale helper as three statements and the motion position copied field by field (round 116's lead, re-measured 895
// at 4240 B [352/184/104]); the validity tests (attached index, object, component index) as one `if` around the component
// lookup with the slot clamp nested in it, the body ending in `continue` and the swap-remove after both (retail jumps
// straight to the removal and never tests the component pointer); the slot index read from the element at the clamp and
// at the first rigid-body lookup, its long local defined where retail re-reads it after the object-type calls (retail
// keeps the byte in AL at the clamp and re-reads `[element + 1]`); the angular residual scaled by -1.0 and then added
// through the file's scale and add helpers (retail multiplies by -1.0 and adds; the fused add-scaled call folds to a
// subtract). Steps on the lead: slot from the field 898 [323/185/104]; slot in a signed-char local 914; nested tests with
// the long slot local at the clamp 980; nested with the field 857 [344/206/102]; nested with a signed-char local 862. On
// 857: the scale helper's products as `scale * component` 857 (same code); the five coefficient and rate products with
// their sides swapped, one at a time and together, 857 each (same code: the compiler orders them itself); one, two or
// three redundant paren pairs around the first block's x difference 862/871/857 and around the first solver product
// 857/862/871 (a three-state phase, each state flips other product pairs; not keepable); the angular coefficients read
// from the record at each use (retail's [record + 0x58] and [record + 0x5c] reads) 893 at 4205 B [322/199/98]; the
// scale-then-add alone 838; both 871 at 4225 B [312/189/88], frame 0x1cc (the lead for the next round). On 838: the
// aggregate position copy again 868; the helper's loop again 1033; the attached index in a named local after the element
// pointer 973, after the record pointer 970; the slot index read from the element at every use (no local) 938 (first
// difference back to +0x1). Diagnostic, reverted at once: an opaque call after the attached-object lookup on the 871 form
// gives retail's loop head (list in EBX, element pointer formed by shl/add and spilled) 899 [319/190/75], so BLOCKED-BY
// 0xbadc0 stands (its file is another lane's this round), and with it the attached index wants a named local (retail
// keeps it in EDI across the call). Left on 838 besides that head: the operand order of the float products and sums
// (retail loads the vector component and multiplies by the scale in the first two blocks, the other way round in the
// third), the object-type byte read with movzx, EBX saved at entry, and ECX/EDX swapped in the tail's level arithmetic.
// Also on 838: the object-type mask computed at each of its two tests from the byte field (no mask local) 852 (4259 B,
// retail's length; still `mov cl`); from a long type local 834 (4256 B, retail's `movzx` read; under the bar and a
// computed value written out at each use, so not kept).
// M3 lane 11 r141 (h2m fast = check.py --fast = plain; aligned unmatched [exact/stack-masked/register-masked], control 838
// [340/196/92]): kept, 838 -> 780 at 4264 B [282/139/70]. The loop head was not blocked by 0xbadc0: retail keeps the list
// in EBX from the loop top to the removal and re-reads its data pointer there, which is the component's list field read
// once at the loop top (for the element pointer) and once more at the removal into the list local (four uses there):
// 786 [287/145/73], with retail's head (`shl eax, 3`, the attached index in EDI, `add esi, eax`, the element pointer
// spilled) and retail's removal block byte for byte. The same code from a private swap-remove helper taking the list
// (786, a new one-caller helper, not needed) and from the old top-of-loop local with the field read again at the removal
// (786). Other removal spellings on the 838 body: only the size decrement through the component's field 788 (head
// retail's, removal 5 rows off); the decrement inside the index expression through the field 932; every removal read
// through the field 932 (4281 B, the list is reloaded after the size store); no list local at all 932 [323/166/79]; the
// copy through the element pointer 838 (same code), with the decrement through the field 956; the list local at
// function scope, set before the entry test, or also used by the final free 838 each (same code); the counter at
// function scope 838; a named data pointer 838. On 786: the second simulating query through the existing
// havok_component_rigid_body_get 780 (retail forms the body pointer before the result-buffer push), the owner body and
// the motion position through it too 780 (same code; all three kept); the record's bit-1 flag declared ahead of its
// bit-2 flag 773, with the getter 767 (retail copies the flags word for bit 1 and shifts the original for bit 2, as it
// does for bits 25 and 26 in that order; a declaration order, so not kept); the angular coefficients read from the
// record at each use 815 at 4231 B [272/138/69], frame 0x1cc (retail's reads, positional rise), with the bit-1 flag
// first 804. On 780: the list local at function scope (declared only, or set for the entry test) 780 (same code); the
// scale of the first limit arm in a named local 793 [305/163/74], of the second 780 (same code), both 793; the
// object-type byte in a long local 780 (same code). Tail forms on the 838 body (same code unless a count is given): the
// step arms as a ternary, with `<=` and the arms swapped, with the compare turned round; the two levels declared in
// the other order; the clamps in named locals; the else arm's two steps or the two step locals in the other order; the
// final clamp as a ternary; the first clamp testing the upper bound first 834 (4259 B); the first level's step ahead of
// the target test 807 at retail's 4259 B (not kept: a statement order, and the tail is then not retail's; it is the one
// form that uses EBX outside the loop, which moves `push ebx` to the entry as retail has it).
// Left on 780: retail saves EBX with ESI and EDI at the entry though it uses EBX only inside the loop, exactly where
// this build does (the same 18 rows), and this build saves it around the loop with EBP (one row of shift from the
// third push to the loop, and one at the exit); the frame is 0x1d8 against 0x1d4 with the two angular coefficient
// homes retail does not have; the flag pairs' copy roles and the argument loads at the marker calls; `mov cl` against
// retail's `movzx` for the object type; the operand sides of about a dozen float products (retail loads the vector
// component and multiplies by the scale at both limit arms); and the tail (retail keeps the first level in EDX with its
// clamp result in ECX, and loads the second step into ESI only in the add arm).
// MiniMax H (11-20): no new form, no lower score (895): the frame is still 0x1f0 against retail's 0x1d4 and the first
// difference is still the argument's register (retail keeps the argument in ECX and tests the field in EAX, this build
// the other way round), so the stack homes below the top stay out of step: BLOCKED-BY 0xbadc0 in another file.
// M3 lane 3 r289 (fast, single address; control 838): 0..35 unused initialised locals at the top 838 each (no symbol-count
// state here); the two simulating bools declared at function scope 838; the marker record at function scope 838; both 838;
// the record's bit-2 and bit-1 bools at function scope 838 (same code each: scope does not move `push ebx`, which retail has
// with ESI/EDI at the entry and uses only for the loop's list, the simulating bool and the EBX/BL arguments of 0xb8d30 and
// 0x1d2280); the attached-object test without the repeated NONE test of the element's index 970 (4244 B); the first
// simulating bool as `local_1 || (...)` 845; the two step levels declared in the other order 838; the response fraction
// declared ahead of the first zero vector 838; the element pointer as `data + index` 838; the removal's copy through the
// element pointer 838 again. Body unchanged.
// M3 lane 1 r143 (fast = check.py --fast; aligned [exact/stack-masked/register-masked]): on 838 the angular coefficients read
// from the record at each use 871 (4225 B). The removal as the existing `remove_at` of the shared Havok array members
// (s_havok_array08 declared with ELEMENTS_2D91D0_MEMBERS in include/unknown_1cec30.h, the same data/size/capacity layout),
// called on `arg_0->unknown94`, with the loop head reading the component's field (no list local) 780 [282/139/70] at
// 4264 B, r141's code with no moved declaration. Not kept: the full check then loses matched 0x54590 (and flips 0xc2d00
// to matched); with the macros moved into a header free of the memory classes 0x54590 is still lost, while r141's
// hand-written form with the headers untouched passes the full check (12325 matched, nothing lost). So the members
// added to that header, not the 780 code, move 0x54590 (the include of the memory classes alone moved 0x185be0 60 -> 62).
// On 780: one flags word local for the four record bit tests 813 (4270 B), for the bit-2/bit-1 pair only 780;
// `field_20 * arg_1` for `arg_1 * field_20` 780; the shared vector3f_scale for the private scale copy at all eleven
// calls 780; the shared dot3f for the private copy 780 (each the same code). Left at 780 as r141 lists: EBX saved around
// the loop with EBP (retail at the entry), the frame 0x1d8 against 0x1d4, the flag pairs' copy roles, `mov cl` for
// retail's `movzx`, product sides, and the tail's ECX/EDX rotation (ours tests the response flag through DL, retail CL).
// M3 lane 11 r147 (fast, single address, control 838): the entry test as one `if` around the body in place of the early
// return 838 (same code: EBX is still saved around the loop, retail saves it with ESI and EDI); the removal in
// src/unknown_1cec30.cpp's form `data[i] = data[--size]` on the array's own element type 838; the element pointer as a
// cast of `&list->data[i]` 838; the final free through a named list local 838 (all the same code); the half rate named
// once for both rounding calls 869 (4230 B: retail converts it twice). Body unchanged.
// M3 lane 4 r244 (h2m fast; control 838; body unchanged): the removal in the sibling contact-removal function's form
// (`data[i] = data[--list->size]` through the list local) 838; the object-type byte read into a long local for the shift
// 838 (still `mov cl`, the table data still in EDI where retail reuses EDX); local_2 and local_3 initialised ahead of
// local_0/local_1 851; the two angular coefficients bound `real const &` to the record 871 (4225 B, as the reads at each
// use); the element pointer as `data + index` 838 (same code). Reading: retail's head forms and spills the element pointer
// because its data pointer is not kept across the attached-object lookup to the removal; ours keeps it in EBX for that path.
// M3 lane 13 r140 (H2M_FAST, single address; control 838, difflib-aligned 340 with call targets masked): the angular
// coefficient field_5c read from the record at its two uses (field_58's local kept) 843 at 4242 B (aligned 317): the frame is
// then retail's 0x1d4 and the first difference moves to +0x14 (left there: `push ebx` at the entry, which this body saves around
// the loop); field_58 read at each use with field_5c's local kept 857 (4238 B, frame 0x1d4, aligned 316); all four response
// fractions through the one `response_fraction` local 876 (4243 B), with field_5c at each use 888. Lead (match-only, a statement
// order): field_5c at each use plus the first level's step ahead of the target test (lane 11 r141's 807 form) 809 at 4245 B,
// aligned 299: the whole entry block, frame and `push ebx` are then retail's to the loop head, where this body still keeps the
// element list's data pointer in a register (retail re-reads it; r141's 780 removal form). With r141's list local moved to the
// removal as well 739 at 4254 B (aligned 239; three match-only forms together). Body unchanged.
// M3 lane 8 r221 (full checks unless marked). The removal as the
// shared Havok array's existing `remove_at` (s_havok_array08 typed in include/unknown_1cec30.h with the existing
// growable-array members macro, the loop head reading the component's field) 780 (h2m fast and full, 4264 B), but the
// full check loses matched 0x54590 (two loads swapped at +0xff) and gains 0xc2d00, 0x24cf66 114 -> 115; with all four
// arrays of that header typed the same way (a second change, as the coordinator advises for a lone 0x54590 loss) the
// identical result. Diagnostic: lane 11 r141's hand-written 780 body with the header untouched loses nothing (only
// 0x1d24a0 moves), so the header's members, not the body, flip the 0x54590/0xc2d00 pair. Restored. On main's body
// (h2m fast): the type mask as `long` 838 and the four running-maximum updates as conditionals 838 (same code each).
// M3 lane 7 r215 (H2M_FAST, single address; control 838, difflib-aligned 386 here). Lead, under the keep bar (4
// points): the object-type byte in a `long` local read by both mask tests (`(1 << type) & 1`, `(1 << type) & 0x1000`,
// no mask local) 834 at 4256 B: the dispatch block is then retail's byte for byte (`movzx ecx`, the header table in
// EDX; aligned 384). The two tests written on the byte itself with no local 852 (4259 B: `lea` + `mov cl`); the mask
// local with a `(long)` cast on the byte 838 (same code). With the type local and field_5c read at its two uses (lane
// 13 r140's frame form, 843 alone at 4242 B) 838 at 4243 B, frame 0x1d4, first difference +0x14, aligned 365. Diagnostic,
// restored at once: an indirect call right after the attached-object lookup (0xbadc0 made opaque) 820 at 4262 B, aligned
// 333: the list is then in EBX with the element pointer formed by `shl eax, 3; add` as retail, but EBX is still saved
// with EBP around the loop and the frame is still 0x1d8, so neither follows from 0xbadc0's write summary; with the
// type local too 864 (4261 B). Body unchanged.
// M3 lane 11 r152 (h2m fast; control 838). Retail re-reads both angular coefficients at each use (the test, the
// 0x1d2280 arguments, the 0xa75d0 product) and gives the four 0x1d2280 fraction outputs four homes (+0x108, +0xec,
// +0xd8, +0x3c), where this body shares one fraction local between the second limit block and the angular block.
// The coefficients read at each use 871 (4225 B, frame 0x1cc); the shared fraction split into one per block 836
// (frame 0x1dc); both 848 (frame 0x1d4 = retail's, first difference `push ebx`). With the removal through the
// existing remove_at (the array typed with the growable-array members, the head reading the field): alone 780,
// with the reads 808, with the split 776, with both 775 (full check too: the loop head, frame and fraction homes are
// retail's), but the full check again loses matched 0x54590 and gains 0xc2d00, so not kept. Body unchanged.
// M3 lane 7 r218 (H2M_FAST, single address; control 838, difflib-aligned 386): r215's object-type long local (the mask
// written at both tests) with the angular block's fraction split off into its own local 831 (4256 B, aligned 339; 7
// points and the mask computed at each use, so not kept); that with the angular coefficients read at each use 843
// (4226 B, aligned 267, first difference +0x14); the two level bytes read ahead of the two step conversions 837 (a
// statement order, one point); the swap-remove through a named elements pointer 885 (4259 B); the second limit block's
// fraction split off instead of the angular block's 836 (aligned 341, the same count as lane 11 r152's split). The loop
// head stays BLOCKED-BY 0xbadc0 (its file is on this round's avoid list). Body unchanged.
// M3 lane 11 r158 (h2m fast, single address; control 838): the angular coefficients read at each use with one fraction
// local per block (r152's 848, re-measured at 4225 B, frame 0x1d4, first difference `push ebx`); on it the loop counter
// at function scope 848, the list local at function scope set before the entry test and used by it 848 (same code
// each), the object type in a long local for both mask tests 843 (4226 B), one flags-word local for the four record bit
// tests 884 (4230 B); on the body `if (!local_21) continue;` as a block around the rest 838 (same code). Body unchanged.
// M3 lane 3 r302 (H2M_FAST, single address; control 838 at 4255 B, difflib-aligned exact/register-masked 386/299): the
// list bound as `s_havok_array08 *const &` to the component's field 927 (4277 B); the element as `s_1d24a0 &` 838 (same
// code); main's mix of `local_15` and direct `field_1` reads made uniform: the field at every use 934 (4271 B), the local at
// every later use 862 (4253 B). One `real response_fraction;` declared inside each of the two blocks that share it (the
// same name in both scopes; retail gives the four fraction outputs four homes) 836 (aligned 341/260: a structural gain of
// 45 rows, 2 points positional, under the bar); with both angular coefficients read at each use 848 at 4225 B (aligned
// 269/172, frame 0x1d4 = retail's, first difference `push ebx`), with only field_5c at each use 848 (4242 B, 332/246).
// Lead (match-only, a moved declaration): those two plus lane 11 r141's list local at the removal (the head reading the
// field) 775 at 4234 B, aligned 206/149, the same 775 as r152's remove_at form but with no header change. The loop head
// stays BLOCKED-BY 0xbadc0's write summary (src/unknown_0bad50.cpp, on this round's avoid list). Body unchanged.
// M3 lane 7 r224 (fast screen, single address; control 838 at 4255 B, aligned exact / register-and-slot-masked 386/123).
// Rebuilt: both angular coefficients at each use with a fraction local of the angular block's own 848 (4225 B,
// 269/116, frame 0x1d4, first difference `push ebx`); that with lane 11 r141's list local at the removal 775 (4234 B,
// 206/91). On the 775 form the allocator's view of the tail was read for the first time: retail's `push ebx` at the
// entry needs an EBX reference outside the loop, since forcing any one of the three tail values (either level or the
// target) into EBX moves the push to the entry and nothing else (775 -> 736, forced, not source); retail's tail shows
// no EBX, so the reference is one the final code no longer has. Retail keeps the first level in EDX and the target in
// ECX, which needs the target coloured ahead of the first level (ours ranks the level 28 against the target's 18: the
// level is live but unreferenced over the six blocks of the target's compare and step). Source forms on the 775 form:
// the first level's step ahead of the target test (lane 11 r141's 807 form on main's body, re-measured 807 at 4259 B,
// 374/122) 740 (4237 B, 187/89: `push ebx` at the entry, the step's load in EBX); the record's bit-1 flag declared
// ahead of its bit-2 flag 761 (195/85); both 726 (4237 B, 176/83), the lowest count so far; the object type in a long
// local for both mask tests (lane 7 r215's form) on the 775 form 840, with the flag order 827, on the 740 form 802, on
// the 726 form 789 (it helps main's body only). None kept: the 726 form is four match-only forms together (two moved
// declarations, a statement order, the coefficient reads) and is 22 bytes short of retail. Left on it: retail
// multiplies field_28 by the rate in source order at both uses in the second limit arm where ours loads the rate
// first, the same side swap at the scale products of both limit arms, the flag pairs' store order, and the tail's
// ECX/EDX roles. Body unchanged.
// M3 lane 11 r165 (fast screen, single address; control 838 at 4255 B, aligned exact / register-masked 340 / 88).
// Retail holds the list in EBX only from the loop head through the validity tests to the swap-remove (the body's
// paths never reach the removal and reuse EBX as a call argument register) and materialises the element pointer in
// ESI; this build ranks the list's data pointer 204 over the whole loop (EBX) and the index 144 (EDI). The operand
// sort is what orders the limit products: the field_20 load ranks above the step parameter (the first symbol the
// function references, so the lowest rank) and field_28 ties with the rate, where retail's orders need the step
// ranked between the field_20 and field_28 loads; one to four dead locals leave those load ranks alone. Forms: the
// first arm's product written `field_20 * arg_1` 838 (same code); the step named once in the loop body for the three
// limit products 838 (same code, the copy is folded before the sort); the tick rate named once in the second limit
// arm for its two products 839 (4254 B: both products then load in retail's order, aligned 358 / 84); the second arm's
// step limit named once 858 (4236 B); the tick rate named in both limit arms 828 (4268 B, aligned 365 / 88: positional
// only, the length moves from 4 short to 9 long, and retail multiplies by the rate from memory at each use, so not
// kept). Body unchanged.
// Typed object model field 838, also with typed runtime object and/or named linked indices 838.
// Shared tag table base with each of those forms 844. The 0x1d8 frame and late EBX save remain.
// Kept the typed object model field alone. Plain comparison 838 at 4255 bytes.
// M3 lane 1 r167 (h2m fast, single address; control 838, aligned 333, masked 81; full check where noted). The removal
// through the existing remove_at (the array declared with the growable-array members, the loop head reading the
// component's field) re-measured: 780 at 4264 B (masked 64), and the full check still loses matched 0x54590 (two
// loads swapped at +0xff) and 0xc2d00, so reverted. The same 780 code with the header untouched: the head reading the
// field and the removal through a reference bound there (`s_havok_array08 &list = *arg_0->unknown94;`, four uses) 780
// (lead, not kept: it is lane 11 r141's list local moved to the removal under another spelling); r141's pointer form
// re-measured 780; the head's list pointer declared `*const` 838 (same code); the reference form with the object
// type in a long local for both mask tests 838 (4263 B). Body unchanged.
// M3 lane GA r8 (fast with 0x1d2280, 0x1d2070, 0x1cf9f0, 0x54590 and 0xc2d00, all MATCH each run; control 838 at 4255 B,
// aligned 247, masked 123). KEPT 838 -> 808 (plain-confirmed, 4260/4259 B, aligned 223, masked 112): (1) BEHAVIOUR FIX at
// 0x1d3155: `function_142eb0(&local_24.matrix.rotation, &local_60.rotation, &local_61)` (the old call swapped the two
// non-commutative matrix arguments; 838 alone, exact `lea ecx, [esp+0x194]; lea edx, [esp+0x14c]`), and (2) Bungie's `MIN`
// slew in the tail (`if (local_74 > local_72) local_72 = MIN(local_72 + local_70, local_74); else local_72 = MIN(local_72
// - local_70, local_74);`), which explains retail's `>` clamp on the subtract arm, moves `push ebx` to entry with no EBX
// in the tail, and matches retail's entire 79-instruction tail (`0x1d343a..0x1d3540`) instruction for instruction (`je;
// jle; mov esi, [esp+0x1c]; add eax, esi; jmp; sub eax, [esp+0x1c]`, `local_71` in EDX clamped into ECX). Other trials:
// `if (local_74 > local_72) { ... if > } else if (local_74 < local_72) { ... if > }` 805 (4256 B, aligned 232, masked 119,
// + `0x142eb0` fix 805, + staged `function_1d24a2` 805, + 4 separate fraction locals 803); staged `function_1d24a2` alone
// 838; separate `scaled` vector + `local_39 + local_37.k` 838; reversed dot operand order 847; nested `function_142b80`
// inside `function_142eb0` + split tail 811; `if (local_74 > local_72) ... else if (local_74 < local_72) ...; if (local_72
// > local_74) local_72 = local_74;` (shared clamp) 836 (+ split fraction 834, + `field_5c` read 846, + both reads/split
// 848); `if (local_74 != local_72)` with `if/else` clamp duplicated 810 (4256 B, masked 118); `if (local_74 != local_72)`
// with `else if` shared clamp 834 (4259 B); `MIN` with `if/else if` (no outer `!=`) 808 (aligned 225, + split fraction
// 806); `MIN` using `<` 808 (aligned 224); `MIN` + split fraction 806 (frame 0x1dc); split tail + angular reads + split
// fraction 818 (4226 B, frame 0x1d4, +0x14). Lead (not kept here: adding `remove_at` directly to `s_havok_array08` in
// `include/unknown_1cec30.h` without `ELEMENTS_2D91D0_MEMBERS` would have only one caller until `0x1d2070` in another file
// also calls it): `s_havok_array08::remove_at` alone 780 (4264 B, aligned 175, masked 100), + `0x142eb0` fix + split tail
// 753 (4265 B, aligned 160, masked 96), + angular reads + split fraction 742 (4235 B, frame 0x1d4, +0x14, aligned 150,
// masked 89, first 84 rows byte-exact; `0x54590` and `0xc2d00` both MATCH in fast check). Left on 808: frame 0x1d8 vs
// 0x1d4 (angular coefficient homes), loop head / swap-remove (`s_havok_array08::remove_at`), object-type `movzx`, and
// limit-arm float product sides.
// M3 lane GA r12 (fast with 0x1d2280, 0x1d2070, 0x1cf9f0, 0x142eb0, all MATCH; control 808 at 4260/4259 B, fr 0x1d8, al
// 352, mk 112; 29 valid compiled trials, body unchanged): on 808: `long object_type` for both mask tests (`movzx`) 806 (al
// 350, mk 111); `local_18` before `local_17` 796 (al 341, mk 103, exact flag-shift block; declaration order, not kept), +
// `long object_type` 794 (mk 102); `local_23` before `local_22` 809, both flag pairs swapped 797; `field_58`/`field_5c`
// read at each use + 4 block-scoped `response_fraction` locals 809 (4230 B, fr 0x1d4, +0x14, al 228, mk 105), + `long
// object_type` 804 (al 226, mk 104), + `local_18` first 796 (al 216, mk 96), + all 3 791 (al 214, mk 95); `field_5c` read
// alone 807 (fr 0x1d4, al 326), + split fraction 814; aggregate `local_28 = *local_76` 834; operand/dot/limit trials
// (`function_1d24a1(&local_31,&local_30)`, `local_37.k = local_39 + local_37.k`, angular/block-2/block-3 dot orders,
// separate `scaled` vector in limit arms, `k,j,i` `function_1d24a6`): all 808 on main (MSVC canonicalizes operands), 809
// on `fr=0x1d4` (al 222/226), 804 with `long object_type` (al 220, mk 104). Diagnostics (moved list local at removal on
// 808): alone 757 (al 289, mk 89), + `fr=0x1d4` 738 (al 164, mk 82), + `local_18` first 724 (4239 B, fr 0x1d4, +0x14, al
// 153, mk 76; + math/limit 724, al 151), + `long object_type` 800.
// M3 lane 4 r265 (fast screen, control 808 at 4260 B, frame 0x1d8 against 0x1d4; 71 stack cells sit elsewhere
// than retail's): the attachment offset through vector3d_from_points3d into local_31 with no local_75 909 (4218 B);
// into local_75 then copied 808 (same code); local_31 written by three field rows with no local_75 912 (4216 B);
// response_fraction declared above local_25 808 (same code); the body-slot clamp as `local_16 = field_1;` plus an
// if / else-if pair 913 (4259 B); the marker declared at the top of the loop body 808 (same code). Body unchanged.
// M3 lane 5 r253 (fast screen with 0x1d2070, 0x1cf9f0, 0x1d1260, 0x1d2280, 0x54590 and 0xc2d00; full checks). LEAD, held
// as a patch: a `remove_at(index)` member on the contact list type (`size--; data[index] = data[size];`, the shared
// growable array's remove_at form) used by this swap-remove and by matched 0x1d2070's, with the loop head reading the
// component's list field (no list local), 757 (4269 B; retail's entry, loop head and removal); with the angular
// coefficients read from the record at each use and the second limit block and the angular block each given its own
// fraction output (as the first and third blocks have) 738 (4239 B, frame 0x1d4 = retail's, first difference +0x14).
// Not kept: every full check with the member used (by either caller alone or both, `data[index] = data[--size]` too,
// under another member name, with a second member) loses matched 0x24cf66 (two tied loads before its split-screen
// branch swap), whose file does not include the header; the member unused loses nothing. `operator[]` with remove_at
// through it (the shared array's two members) loses 0x54590 instead. On the member: the list local kept at the loop
// top 809; the coefficients alone 774; the fractions alone 753.
// M3 lane 14 r164 (H2M_FAST, single address; control 808 at 4260/4259 B, frame 0x1d8 against 0x1d4, difflib-aligned
// 352, 226 with stack offsets masked). Retail forms the element pointer in place (`mov edi, [esi + eax + 4]` folded,
// then `add esi, eax`, spilled) with the list header in EBX, the shape of a pointer with more than one definition. Forms:
// the element pointer declared ahead of the loop and assigned at its top 808 (same code); the list pointer declared
// ahead of the loop 808 (same code); 1/2/4/8 dead initialised longs at the top of the body 808 each, the frame staying
// 0x1d8 (not a symbol-count state); the second rigid body looked up with the clamped slot local 829 (4267 B, frame 0x1dc);
// local_15 initialised from the clamped slot 929 (4273 B); the zero vector local_25 and response_fraction declared after
// the object-type block 853 (4259 B, retail's length). Body unchanged.
// M3 lane 3 r321 (H2M_FAST with 0x1d2070, 0x1cf9f0, 0x1d1260, 0x1d2280, 0x54590, 0xc2d00 and 0x142eb0, all MATCH each
// run; control 808 at 4260 B, register-masked aligned 110 rows of 977/982). LEAD without any new member or helper
// (match-only, held as a patch): the element pointer formed from the component's list field at the loop head
// (`&((s_1d24a0 *)arg_0->unknown94->data)[local_8]`, as the loop test already reads the field) and the list local
// declared at the removal for its three uses 757 (4269 B, aligned 87): the loop head (list header in EBX, `shl eax, 3`,
// the element pointer formed in place and stored at +0x64) and the swap-remove are then retail's instruction for
// instruction, the same result as round 253's member lead. Not kept: it is the field read directly at one use with a
// local for the others, and a declaration moved later, both match-only. The same head with the list local left at the
// loop top 757 (the same code); with the removal spelled `data[i] = data[--size]` as matched 0x1d2070 spells it 757;
// no list local at all, the removal reading the field at each use 910 (4286 B, aligned 96); on main's head: the
// removal as `*local_10 = data[size]` 808 and spelled as 0x1d2070's 808 (same code each); the list local declared
// ahead of the loop with the loop test through it 929 (4256 B). Left on the 757 form: frame 0x1d8 against 0x1d4, the
// flag bytes' homes and `and cl, 1` placement after the two simulating tests, the object-type `movzx`, and the float
// product sides in the limit arms. Body unchanged.
// Bounded vertical step: MIN 746, a selected scalar 808, separate add arms 833, cap the gravity scalar 811.
// Reading both rates through one time-globals pointer gave the same four scores. NOT kept: MIN recovers the
// vertical add and register copy but grows to 4263 B against retail's 4259 B. Held as a patch.
// Computing angular acceleration at admission or after quaternion decomposition scored 808 each with cached
// coefficients; reading both fields at use scored 824 (frame 0x1d0) and 835 (0x1cc), against retail's 0x1d4.
// The entry frame is four bytes larger. Three activity states 967, previous-activity bit 972,
// admitted-list activity bit 973, paired activity branches 957. Advance on retention 844,
// consume and retry a removed slot 886, replace only interior slots 811, validated component 893.
// M3 lane 14 r176 (fast screens; plain check and the full check confirm): kept the bounded vertical step through the
// file's MIN macro (`local_37.k += MIN(local_38, local_39);`, the form held above for length), 808 -> 746 (4263 B):
// retail's extra movaps copy comes back and the rows after it realign. On it: the four `local_3` lower bounds through a
// MAX macro 746 (same code); fabs for the two tested and the two named absolute values 891 (4183 B), the tests alone
// 822, the named values alone 831; lead (a declaration order, match-only): the field_0 bit-1 flag declared ahead of
// the bit-2 flag 734.
// M3 lane 11 r190 (H2M_FAST with 0x1d2070, 0x1cf9f0, 0x1d1260, 0x1d2280 and 0x142eb0, all MATCH; control 746 at
// 4263 B): the object type as a `long` local read by both mask tests 744 (4264 B, retail's `movzx` block again; under
// the bar), as a `byte` local 745; with the field_0 bit-1 flag declared ahead of the bit-2 flag as well 732 (a
// declaration order, match-only: lead); every rigid-body call on the clamped slot through local_15 (no field reads)
// 876 (4261 B), with the long type local 872. Body unchanged.
// M3 lane 3 r335 (H2M_FAST with 0x1d2070, 0x1cf9f0, 0x1d1260, 0x1d2280 and 0x142eb0, all MATCH; control 746 at 4263 B).
// KEPT 746 -> 736 (4263 B): the angular block gives its 0x1d2280 call its own fraction output, declared at the block's top
// as the third limit block declares its own, where it shared the second limit block's `response_fraction`. On it: the two
// angular coefficients read from the record at each use 729 (4233 B, frame 0x1d4 as retail, first difference +0x14;
// seven points, under the bar: lead); that with the element pointer formed from the component's list field at the loop
// head and the list local declared at the removal (lane 3 r321's lead, match-only) 659 (4242 B); that loop head alone
// 681 (4272 B); `response_fraction` declared inside the second limit block 736 (same code). Before it, on main: the
// coefficients alone 763 (4233 B); the coefficients with the angular output 729; the loop head alone 692 (4272 B), with
// the coefficients and the angular output 659 (4242 B).
// M3 lane 1 r193 (fast screens with 0x1d2070, 0x1cf9f0, 0x1d1260, 0x1d2280 and 0x142eb0, all MATCH; control 736). Both
// angular coefficients read at each use 729 (4233 B, frame 0x1d4); with the object type in a `long` local tested by both
// mask tests (`(1 << type) & 1`, `& 0x1000`, no mask local) 724 (4234 B, entry exact up to the loop head), not kept: the
// mask is then computed at each test in place of a two-use local (match-only; lead). The type local with a mask local
// 729 (it folds); the type local alone 734; on 724 the type through the object header element, `rate * field_28` and
// `field_20 * rate` each spelled the other way 724 (same code each); lane 3 r321's loop head 722, with the bit-1 flag
// declared first 709, the flag order alone 711 (match-only leads); on 729 the slot local at the angular block's three
// reads 884, the shared vector3f_scale and dot3f for the private copies 729 (same code). Diagnostic, restored at once:
// 0xbadc0 storing its result through a reference-bound local (a callee the link then counts as writing memory; 0xbadc0
// and its file peers still match) gives retail's loop head shape (list in EBX from the field, element pointer formed by
// `shl eax, 3; add` and spilled) but 919 (the element pointer takes EDI and field_4 EAX), so the loop head waits on
// 0xbadc0's write summary. Body unchanged.
// M3 lane 14 r186 (fast screens with 0x1d2070, 0x1cf9f0, 0x1d1260, 0x1d2280 and 0x142eb0, all MATCH; control 736).
// Retail's removal reloads the list's data from the list it keeps in EBX, where this build keeps the data pointer in EBX
// from the loop head (the only call on that path is 0xbadc0), the same reading as the write summary above. On the
// two coefficients read at each use (729, frame 0x1d4, re-measured): the body's position copied by aggregate
// assignment 795 (4223 B); the difference to the marker through the existing vector3d_from_points3d 933 (4191 B); the
// slot index read from the element at every use (no local copy) 886 (4249 B, alone 913); the component's list read
// from its field at every use (no list local) 868 (4259 B, alone 910). Body unchanged.
// M3 lane 3 r342 (H2M_FAST with 0x1d2280, plain with 0x1d2070, 0x1cf9f0, 0x1d1260, 0x142eb0 and the matched callers and
// callees, all MATCH; control 736, 259 rows unmatched when the listings are aligned, 76 with registers and offsets masked).
// KEPT 736 -> 705 (4233 B, frame 0x1d4 as retail, first difference +0x14; aligned 188, masked 68): (1) the three
// differences written out by hand (the marker position minus the body position in the linear block, the velocity minus its
// projection in both limit blocks) through the existing vector3d_from_points3d, as the angular block already forms its
// own: alone 725; the marker one left by hand 711, the first limit block's alone 712 (one copy in another form, not kept);
// (2) the two angular coefficients read from the record at each use, like the other three blocks' fields: 705 with (1),
// 729 alone. On 705: the angular dot through the existing double-precision dot helper of this file, either operand order,
// 713 (aligned 179, masked 65: the angular scale block is then retail's but for the rate pointer's early load; the score
// rises, so not kept: lead); the first block's product spelled `field_20 * arg_1` like the others 705, the third block's
// dot through dot3f 705, the difference inside the second block's projection helper through vector3d_from_points3d 705
// (the same code each); every rigid-body call in the angular block through the slot local 883; the body position set
// through real_point3d_set 711 (on the two-helper form; the same code as the field copies there). Left: the loop head
// (retail forms the element pointer and keeps the list in EBX; this build keeps the data pointer and the counter, see
// the write-summary reading above), and float product sides in the limit blocks (retail multiplies |field_28| by the rate
// with the field first, and the limit scales vector-first).
// M3 lane 13 r188 (fast screen with 0xbadc0, 0x1d2280, 0x1d2070, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH; control 705,
// 188 rows unmatched when the listings are aligned). 0xbadc0's write summary, measured for the whole image: its result
// stored through a reference bound to its result local (0xbadc0 itself still matches) gives this loop head's retail shape
// (the list in EBX, the element pointer formed by `shl eax, 3; add`) and 931 here (4240 B; aligned 134, down from 188), but
// the full check then loses 22 matched callers of 0xbadc0 (among them 0x3d2c0, 0x683a0, 0xd74e0, 0x153d10, 0x265680) and
// gains none, so retail's 0xbadc0 is no memory-writing function in general; reverted. Left in the head on that form:
// retail keeps the attached index in EDI across the call and tests it again after it (`cmp edi, -1`). Forms: the
// attached index in a two-use local 955 (4225 B), with the write summary 936 (aligned 151: the second test is then
// threaded away); the lookup as an if/else assignment 705 (same code); the result cleared first and set by an `if` 934.
// Body unchanged.
// M3 lane 7 r263 (fast screens, single address; control 705 at 4233 B, aligned 228, masked 103). Lane 3 r321's lead
// re-measured on this body (the element pointer formed from the component's list field at the loop head, the list
// local declared at the removal; a moved declaration, match-only) 642 at 4242 B (aligned 168, masked 77): the head and
// the removal are then retail's row for row. On it: the record's bit-1 flag declared ahead of its bit-2 flag 628 (aligned
// 157, masked 71; a declaration order, match-only); the object type in a `long` local read by both mask tests 705
// (4241 B, aligned 355); both 692; the bit-26 flag declared ahead of the bit-25 flag 642 (same code); all three 692.
// Left on the 628 form: the second flag pair's schedule, the `movzx` of the object type, and the float product and sum
// orders of the limit blocks (the first block's step product, the projection dot, the second block's scale).
// Body unchanged.
// M3 lane 7 r264 (fast screens, single address; control 705, aligned 228, masked 103). Retail evaluates the first block's
// double-precision dot as spelled (k, then j, then i, the velocity operand first); this build sums i, j, k with the
// direction operand first, and the reassociation ranks of the nine loads do not follow their spelling. Forms: the dot
// helper's sum with its first two products parenthesised 714 (4229 B); every product and the pair parenthesised 709
// (4230 B: j, k, then i); the single-precision dot helper's sum parenthesised 705 (other code, aligned 232), every term
// parenthesised 705 (same code); the object type in a `long` local tested by both masks (`(1 << type) & 1`, `& 0x1000`)
// 700 (4234 B; the mask then at each test, match-only, under the bar); the projection residual factor-first (`local_1 *
// arg_2->i`) 705 and the projection dot's operands swapped 705 (same code each); the residual through the scale helper and
// vector3d_from_points3d 711 (4236 B); the second limit test spelled `rate * field_28` 705 (same code), with the type
// local 700. Body unchanged.
// M3 lane 6 r286 (h2m fast with 0xbadc0, 0x1d2280, 0x1d2070, 0x1cf9f0, 0x1d1260 and 0x142eb0, MATCH each run; control
// 705 at 4233 B, aligned 228; body unchanged). The tick rate read through a file-local inline accessor (`PRIVATE inline
// real` returning the rate, as three other files have): at every read 707 at 4243 B (aligned 213); at the second limit
// block's two reads only (the `field_28 * rate` test and the |field_28| product) 708 at 4241 B (aligned 207: the test
// then loads the field and multiplies by the rate in memory as retail, `movss xmm2, [ebp + 0x28]; mulss xmm2, [eax +
// 4]`, and 8 of the 26 missing bytes come back; the positional count rises, so not kept: lead); at that test alone 705
// (same code as the control); at the first block's `rate * field_20` alone 712 (aligned 234); at the gravity step
// alone 705 (aligned 230: retail has the gravity factor first there, as the plain spelling gives); at the angular rate
// product alone 705 (same code). On the every-read form: the second block's absolute value written inside the product
// (no local) 715 (aligned 213), the product written rate-first 707 (same code). Diagnostic, reverted at once: the
// float-consistency optimize pragma around the function 805 at 4278 B (aligned 476, first difference +0x9), so retail
// is not built that way. Left in the second block on the lead: retail keeps zero in XMM0 and the magnitude in XMM1
// (this build the reverse) and multiplies |field_28| by the rate in place.
// M3 lane 7 r270 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH
// each run; check.py --fast and a plain listed check agree; control 705 at 4233 B, aligned 228). KEPT 705 -> 642
// (4242 B, aligned 168): round 253's lead, the swap-remove as a `remove_at(index)` member of the contact list, used by
// this function and by matched 0x1d2070, with the loop head reading the component's list field (no list local): the
// head (list in EBX, `shl eax, 3`, the element pointer formed in place and spilled) and the removal are retail's. It
// was held since round 253 because every full check with the member lost matched 0x24cf66, whose two tied loads follow
// the number of functions instantiated in files linked ahead of it. This round the file's private in-place subtract
// (three statements, five uses) goes through the existing vector3d_from_points3d as the three earlier differences
// already do (the same code, 705 alone), so the file gains one function and loses one: the plain listed check of
// 0x24cf66, 0x185be0, 0x1c4590, 0x54590, 0xc2d00 and 0x1b2c0 then keeps all six.
// Not kept, on 642: (1) the double-precision dot helper summed i, j, k with the first block's call taking the
// direction first: 636 (aligned 154; both x87 dots of the limit blocks are then retail's instruction for instruction:
// the members a helper reads through its pointers are numbered in the order it reads them, and each product loads its
// younger member first); six points, under the bar. The helper i, j, k alone 642; the call order alone 640; the angular
// dot through the helper 635 to 638 with either helper order and either call order, but its sum is then grouped
// (j + k) + i where retail and the hand-written form group (i + k) + j, so the hand-written form stays.
// (2) Diagnostics, each reverted at once (dead reads that only number symbols): the compiler's operand ranking shows
// why the limit blocks' products differ: retail ranks the marker's forward.i and forward.j below the velocity's
// members, the projection's locals and the dots, and forward.k above them. Two dead reads of forward.i and forward.j
// in the function's own text give 543 placed ahead of the body position's copy and 534 (4254 B, aligned 134) placed
// after it (anywhere up to the second block's body): the second block's residual and the whole third block are then
// retail's. A dead read of forward.k as well 570 or 551, of i alone 636, of j alone 633; eight dead longs 641 (plain
// locals are numbered apart from members). So retail's text names forward.i and forward.j directly and never
// forward.k; no real statement that does so was found (the direction passed by value 506 at 4284 B with a 12-byte
// copy and frame 0x1e0, not retail's; a reference parameter 636, the same code; a dead whole-vector copy 641).
// (3) The scale helper as a component loop is still rolled here (798); with the list's delete removed (diagnostic) it
// unrolls, but the projection's order does not change (778 at 4208 B), so the loop is not the cause of (2).
// Left on 642: the two flag pairs' schedule (the bit-1 flag declared first, match-only, 628 in round 263), the object
// type's `movzx`, `arg_1 * field_20` (retail loads the argument first: the field's load ranks lowest there), and the
// orders in (2).
// M3 lane 15 r191 (fast screens, single address; control 642 at 4242 B, aligned 168), nothing kept. Real forms: the
// first rigid body read through the component's body array in place of the getter 642 (same code); the second
// block's projection written in the body with every member named directly 671 (4232 B, aligned 257), the same with
// the dot through the float dot helper 671; that block through the shared helpers its own residual step uses (points
// difference, dot, scale, difference, normalize) 634 (aligned 155: a helper's body copied inline, eight points, not
// kept), with the scaled direction written into the result first 640 (4241 B, aligned 185); the projection helper's
// residual through the scale helper and a points difference, its dot written in its own text, or the whole helper
// built from the shared ones: 642 each (same code); the direction by reference 642 (same code), by value 503 (4284 B,
// first difference at +0x9, aligned 219: round 270's 12-byte copy and frame again, not retail's). Diagnostics on (2),
// each restored at once: the two dead reads through a `vector3f const *` local 641 (no effect: the members must be
// named in the text, not reached through a pointer); dead reads of left.i and left.j, of up.j and up.k, or of the node
// matrix's forward.i and forward.j 641 each (only the marker's forward.i and forward.j matter); the two reads right
// after the simulating test 547 (aligned 160), just ahead of the second block's projection 538 (aligned 143; j read
// first 539), at the top of the third block's body 587 (aligned 158); i, j and k ahead of the projection 574 (aligned
// 196). With the two reads ahead of the projection the second block's one difference is where forward.k is loaded
// (retail: with i and j, ahead of the subtractions; this build: at its first product).
// M3 lane GA r67 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH
// each run; control 642 at 4242 B, aligned 136, masked 77; 21 real trials, body unchanged). New leads (not kept: under
// bar / one-caller helpers): the tick-rate inline accessor on this 642 body 640 (4249 B, aligned 118, masked 65: fixes
// block 2's `field_28 * rate` compare and the entire block-2 scaled subtract); block 4's angular double-dot in a
// `(i+k)+j` inline helper so `local_63` is not named in the body 635 (4245 B, aligned 130, masked 75: fixes block 4's
// entire scale/store order `local_63 * local_67`); both together 638 (4252 B, aligned 107, masked 65); all three x87
// dots through the shared i,j,k helper + tick-rate accessor 635 (4255 B, aligned 113, masked 62; helper alone 638;
// sequential i,k,j statements 771 at 4259 B); projection helper taking `transform4x3f const *` or `s_object_marker const *`
// 642 (aligned 131: flips `forward.i` to retail's right-operand order in block 2 while `forward.j` stays left). Also:
// `s_object_marker[1]` 642; bitfield `field_0` 642; `long` object type into single mask 634 (one-use local, no `movzx`,
// shifts block 2 only); type getter helper 650; typed object header 642; direct type masks 860; block-2 abs inline 642
// (with tick-rate accessor 640); block 3 via `vector3f_add_scaled` 642 (4239 B, aligned 148); shared `vector3f_scale` /
// `vector3f_add` / `dot3f` 642; `matrix.rotation.forward` 642; block 1 `field_20 * arg_1` 642.
// M3 lane GA r70 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH
// each run; control 642 at 4242 B, aligned 319, masked 106; 26 real trials, body unchanged). New leads (NOT kept: new
// one-caller tick-rate helper / under bar without it): tick-rate inline accessor + existing 3-site i,j,k double-dot
// (dir-first) + `function_1d24a7(transform4x3f const *)` 629 at retail's exact 4259/4259 B and 982/982 insns (al 292,
// mk 92; without tick-rate 637 at 4249 B; with `(j+i)+k` SSE dot 633, al 284, mk 91, or 635 without tick-rate; alone
// `(j+i)+k` SSE dot 635; 3-site double-dot + tick-rate in i+k+j 634, i+j+k 635, k+j+i 638, j+k+i 641; 4-caller abs +
// tick-rate 641). `transform4x3f const *` flips `forward.i` to right-operand order because block 4's
// `&local_24.matrix.rotation` shares offset +0x3c with `forward.i`. Object-type `movzx`: a `dword`/`long` type local
// shifted in both tests (`(1 << type) & 1` / `& 0x1000`) reproduces retail's exact `movzx ecx, byte ptr [...]; mov edx,
// 1; shl edx, cl; test dl, 1; ...; test dh, 0x10`, but swaps `local_14` to ESI (705 alone, 692 on the 635 lead; `byte`
// local 712 without `movzx`; dropping `local_26` 642; inline mask helper 882; inline long getter 650). Also: 5-use
// `axis` ptr 641 (on 635 lead 515 at 4219 B, spills ptr, al 465/mk 137, not retail); 7-use `marker_matrix` ptr 650;
// plain `inline` on file vector helpers 642; 2-caller `perpendicular_to_axis` helper 652; `n[0..2]` dot 642.
// M3 lane 7 r272 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH
// each run; control 642 at 4242 B, aligned 168): the second limit's test written `rate * field_28` 642, its scale
// written rate first 642, both 642, the projection dot with the forward axis first 642, the first limit written
// `field_20 * rate` 642 (the same code each: the products follow operand ranks, not spelling). Body unchanged.
// M3 lane 2 r195 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH
// each run; control 642 at 4242 B). The first real difference is still the flag-bit block (retail loads the record's
// flag word into EAX and copies it to ECX; ours the reverse, with the component loaded early into EDX), then the zero
// vector copy (retail stores j, i, then k; ours k, j, then i) and the object-type byte (retail `movzx`). A
// forced-ranking search gives at best 635. Forms: the zero vector assigned after its declaration 642 (same code);
// copied member by member 792 (4263 B); through a const reference to the global's vector 662 (4239 B); the type mask as
// a `long` 642 (same code); the bit-2 flag as a masked test against zero 642 (same code). Body unchanged.
// M3 lane GB r72 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH
// each run; control 642 at 4242 B, 977/982 insns, aligned 168, masked 116, ms 77; 34 real trials, body unchanged).
// Ablated the existing-helper and projection forms without any new one-caller helper: 3-site k,j,i double-dot alone
// 635 (4245 B, al 154, mk 104, ms 73: fixes block 4 scale/store order, but changes block 4 dot grouping from retail's
// (i+k)+j to (j+k)+i); 3-use attached_object local alone 634 (4242 B, al 164, mk 110, ms 78: zero change at the
// object-index site, shifts float reassociation ranks across blocks 1-3 via symbol IDs only, so not kept);
// function_1d24a7 using vector3d_from_points3d + function_1d24a2 (temp or in-place) alone 642 (ties);
// function_1d24a7(transform4x3f const *) + vector3d_from_points3d/function_1d24a2 + 3-site i,j,k dir-first dot +
// (j+i)+k SSE dot 626 (4249 B, al 147, mk 98, ms 71: moves forward.i into the pre-subss load block, but combines tying
// parts and changes block 4 grouping); same + attached_object local (with or without (j+i)+k SSE dot, temp or in-place)
// 624 (4246 B, al 147, mk 100, ms 77); drop xf_arg 633, drop 3-site dot 632, drop b2_vec_sub 630, k,j,i 3-site variant
// 626-628; attached_object + 3-site dot only 633-639 (with b2_vec_sub 633-639). Also on the 635 base: (i+k)+j SSE dot
// 641; block 2/3/4 vector3f_add 636; `< 0 ? -x : x` abs 728; (dword)1 << type 630 (no movzx); long type local into both
// masks 695; inline scale/sub/abs/bit-test variations 635.
// M3 lane 2 r197 (h2m fast with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH;
// control 642 at 4242 B, aligned masked 116 of 982 rows; the tail from the fade block on is exact). The bit-26 flag
// declared ahead of the bit-25 flag 642; the first rigid body read ahead of the two record-bit flags 644; the object
// header pointer formed ahead of the zero vector copy 642; the attachment offset written straight into local_31 with
// no local_75 862 (4200 B, re-measured on this base); the first limit's clamp written `MIN(local_39, local_38)` 644.
// Body unchanged.
// M3 lane 6 r294 (H2M_FAST with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH each
// run; control 642 at 4242 B, aligned 168, masked 77). Byte reading: the 17 missing bytes sit mostly in the second limit
// block (ours loads the rate and multiplies by |field_28| in a register, retail multiplies by the rate in memory) and
// the two dot-product orders. The Havok component file already reads the tick length through its own accessor
// (component_time_step, used by 0x1d2280); that accessor at every rate read here 640 (4249 B, aligned 149, masked 65: the
// whole second limit block becomes retail's), at the second limit block's two reads only 632 (4250 B, a mixed spelling,
// not kept), at both limit blocks' reads 640; on the every-read form the gravity product and both limit products
// written with their operands the other way round 640 each (same code: the products follow ranks). Lead (not kept,
// a gain of 2): move the existing accessor into the shared header and read the rate through it everywhere here. Body
// unchanged.
// M3 lane 13 r202 (H2M_FAST with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH each
// run; control 642 at 4242 B, aligned 95). The flag block and the zero vector copy differ from retail as one step of the
// scratch register rotation (retail's flag word in EAX with the copy in ECX and the vector pointer in EDX, ours one
// register on). The record's flag word through a `dword const &` for the bit-2/bit-1 pair 644 (4238 B); for the
// bit-25/bit-26 pair 644 (4238 B); one reference for all four bits 634 (4242 B); a reference per pair 638 (4241 B); the
// four bits through a const reference to the whole record 634 (the same code as one reference for all four). The flag
// block and the vector copy keep their registers in each; the 634 forms change only the float blocks' schedules (the
// added name shifts symbol ranks), a steering lead, not kept. Body unchanged.
// M3 lane GD r16 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH
// each run; control 642 at 4242/4259 B, 977/982 insns, al 168, mk 77; 13 valid trials, body unchanged): direct
// `(1 << local_26[3])` in both type tests without a mask local 860 (al 356, mk 103); `short type` local in both tests
// 708 (al 355, mk 102); positive `if (local_21)` wrapping the body 642 (same code); `if (!local_21) local_21 = local_20`
// 676 (4239 B, al 220); `s_object_marker local_24` at top of the clamped-slot block 642 (same code); scalar `dx/dy/dz`
// projection helper (with or without `ax/ay/az` preloads) 642 each (same code); direct 3-component Block-2 velocity
// projection without `local_53` 619 (4236 B, al 208, mk 86: shorter and worse aligned, not kept); stepwise `j,i,k` SSE
// dot 635 (4239 B, al 164, mk 78: -7 under bar and shorter); named Block-2 `|field_28| * rate` local 642; shared
// `vector3f_add` at all five add sites (dropping `function_1d24a3`) 642; `local_34` at Block-1 top 642, with
// `response_fraction` inside Block 2 642 (same code each).
// w5i r1330 (fast with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0 MATCH, callers 0x11bce0
// and 0x1152e0 MATCH, 0xefde0 561 before and after; control 642 at 4242 B): kept 636, the r270 lead: the double dot
// helper (`function_1d24a1`) summed i, j, k, with block 1's call taking the direction first (`&local_31, &local_30`).
// Block 1's x87 dot at 0x1d2898-0x1d28e2 is now retail's: main's six fld/fmul rows there took each product's operands
// the other way round (the two SSE rows interleaved there still differ). Lead, not adopted: the single-precision dot
// (`function_1d24a6`) through a three-use accumulator (`s = j*j; s += i*i; s += k*k`) reaches 629 and reproduces the
// projection's (j+i)+k SSE dot at 0x1d2bf4-0x1d2c0d, but the one-expression `j*j + i*i + k*k` is the same code as 642.
// On the 629 form, block 2's call, the SSE dot's three call sites and the projection's own dot with their operands
// swapped stay 629; block 4's hand-written dot through the double helper 635 (4245 B). Left: retail loads forward.i, j
// and k together ahead of the projection's subtracts (0x1d2bbb-0x1d2bcd), where ours loads k at its use.
// M3 lane 15 r207 (fast screen with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH;
// control 636 at 4242/4259 B): an opcode-level alignment of the listing leaves 54 unmatched rows, the rest is register
// choice and drift. The Havok component file's existing tick-step accessor (a same-bodied copy) at all six rate reads
// 634 (4249 B; moving it into the shared header for 2 is under the bar); that plus the projection helper taking the
// marker transform 630 (4252 B; an inlined helper's parameter list chosen by score, not kept); the transform helper
// alone 635 (4243 B); the four record option bits from a named copy of the record's flag word 659 (4248 B); the
// single-precision dot helper's sum in the five other term orders 636 each, with the accessor 634 each (same code).
// Body unchanged.
// M3 lane 4 r319 (fast screen with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x142eb0, all MATCH;
// control 636; with registers and offsets masked 932 of 977 rows align, frame retail's). Block 2's two rate products
// come out rate first where retail has the field (and its absolute value) first; block 1's agree. Forms: block 2's
// limit field named once and used three times 637 (4240 B); the response-fraction maximum as a ternary assignment
// 636 (same code); the gravity step's product spelled the other way 636 (same code); the attachment test without its
// repeated index test 939 (4232 B: retail tests the index twice); the two top results declared the other way 638.
// Body unchanged.
// M3 lane GD r42 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550,
// all MATCH each run; control 636 at 4242/4259 B, 977/982 insns, aligned 138, masked 75; 26 compiled trials). KEPT
// 636 -> 626 (4250/4259 B, 979/982 insns, aligned 124, masked 62): moved sibling 0x1d2280's existing component_time_step
// into include/unknown_1cec30.h and read all six tick-rate uses through it together with both gravity reads through the
// existing physics_gravity_get from include/unknown_1eb550.h (reproduces all 15 instructions of block 2's scale/subtract/
// store block while keeping block 1's gravity product order). Other trials on 636: physics_gravity_get alone 636 (al 136,
// mk 73); component_time_step alone 634 (4249 B, al 120, mk 63); stepwise (j*j + i*i) + k*k SSE dot alone 629 (4239 B,
// al 134, mk 76: shorter and worse masked), + component_time_step 639 (al 116, mk 64), + block-4 function_1d24a1 in either
// arg order 638 (4252 B, al 109, mk 61; + block-3 vector3f_add_scaled 641; + block-2 direct 3-component vel projection 627
// at 4238 B, al 170, mk 76, shorter and worse aligned; + 2-caller axis-removal helper 656; + component_scalar_magnitude
// 640; + aggregate motion pos copy 701; + drop local_75 857; + block-4 vector3f_negate_ab 650; + arg_0->k first 639);
// component_time_step + block-4 function_1d24a1 (no stepwise dot) 635 (4255 B, al 113, mk 60), + physics_gravity_get 629
// (4256 B, al 117, mk 59, same with plain inline; + (i+k)+j in all 3 double dots 634); all 4 abs as `< 0.0f ? 0.0f-x : x`
// 728 (+ gravity/time-step 714); dropping one-use local_42 and local_55 on 626 631; existing real_to_long from
// slot_handler.h 636; 3-use object_index + typed object header with mask 636, with long type shifts 699; all 4 response
// maxima as `>=` 676. Left on 626: flag-pair order, object-type movzx, marker forward.i/j vs forward.k operand ranks,
// block-2 `local_54`/zero XMM swap, and block-4 `(i+k)+j` dot vs `local_63` scale/store order.
// M3 lane GB r103 (15 compiled untried fast trials on 626 with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0,
// 0x1d1260, 0x142eb0 and 0x1eb550 all MATCH throughout; control 626 at 4250/4259 B, 979/982 insns, +0x14, al=251,
// mk=48; body unchanged): `function_1d24a7(transform4x3f const *)` + block-4 `function_1d24a1` hits 615 at retail's
// exact `4259/4259 B` (`981/982 insns`, first diff `+0x198`, first 109 insns byte-identical, `mk=43`; same with
// swapped `&local_29, &local_63`; NOT kept: inlined helper param list chosen by score, and `transform4x3f` alone is
// 622 at `4253 B, mk=46` while block-4 `function_1d24a1` alone regresses to 629; + stepwise `(j+i)+k` SSE dot 632 at
// `4253 B, mk=45`); `vector3f_add_scaled(&local_0, arg_2, -local_1, arg_3)` inside `function_1d24a7` 425 (`4260 B,
// 982 insns, al=254, mk=46`; NOT kept: emits `xorps`/`subss`/`addss` instead of retail's `subss` and only aligns
// rows 800..981 by length). Shared `vector3f_scale` + `vector3f_add` + `dot3f` (+ `real_to_long` + `object_header_get`),
// `vector3d_from_points3d` + `function_1d24a2` inside `function_1d24a7`, typed `s_havok_object` + `object_header_get`,
// bitfield union `s_1d24a1` (`TEST_FIELD_BIT`), and flipping all 6 `arg_1`/`component_time_step()` product spellings
// all tie 626 (identical `4250 B` code). Direct `local_14->rigid_body_mass_get` + free `havok_component_rigid_body_matrix_get`
// 621 (`4254 B, al=268, mk=49`, worsens block-2 sum); block-3 `vector3f_add_scaled` 631 (`4247 B, mk=52`); block-4
// `function_1d24a1` + `vector3f_negate_ab` 639 (`4245 B, mk=54`); struct copy `point3f local_28 = *local_76` 695.
// M3 lane GB r106 (17 compiled untried fast trials across 2 batches with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40,
// 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550 all MATCH and 0 caveats on 0x1d24a0; control 626 at 4250/4259 B, +0x14,
// ins 979/982, al 293, mk 70; body unchanged): `transform4x3f *marker_matrix = &local_24.matrix` (8-use after
// `local_21` or 9-use from `s_object_marker`) 634 (`4249 B, al 290, mk 67`, flips `field_28`/`field_30`/`field_58 * arg_1`
// to retail order while flipping gravity*rate; + block-4 `function_1d24a1` 632 at `4252 B, ins 980, al 283, mk 64`;
// + 3-use `other_object` 634); 5-use `marker_forward` ptr 744 (`4195 B`). `dword object_type = local_26[3]` + single
// mask local 631 (`4253 B`, still `mov cl`), 3-use `other_object` alone 631 (`4253 B`); `object_type_mask` helper,
// nested pair structs in `s_1d24a1`, scalar-first multiply in `1d24a2`/`1d24a7`, `(scale, vector, out)` param order on
// `1d24a2`, `MAX` ternary for `local_3`, `s_1d24a1::flag_bit` method, and `real_point3d_set` for `local_28` all tie
// 626 (`4250 B`, identical code); inline `real_abs` at all 4 sites 627 (`4249 B`); shared 2-site `remove_axis` helper
// 636; shared 2-site `damp_perp` helper 951 (`4104 B`, flips `field_28`/`field_30`/`field_58`).
// M3 lane GD r49 (16 compiled untried fast trials across 2 batches with all 8 peers 0xbadc0, 0x1d2280, 0x1d2070,
// 0x1d1e40, 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550 MATCH and 0 caveats; control 626 at 4250/4259 B, +0x14,
// ins 979/982, al 124, mk 70; body unchanged): 2-use `long object_type` for both mask tests (either 1-local or
// keeping `local_26`) recovers retail's `movzx ecx, [edx+ecx*4+3]` at 693 (`4249 B, al 328, mk 94`; + block-4
// `function_1d24a1` 692 at `4255 B, mk 91`; + `local_14->rigid_body_mass_get` 685 at `4253 B`; + both 676 at exact
// `4259/4259 B, +0xf2, ins 980`); `local_14->rigid_body_mass_get` alone (keeping `local_14->rigid_body_matrix_get`)
// 621 (`4254 B, ins 980, al 141, mk 72`, -5 under keep bar; + block-4 `function_1d24a1` 625 at `4260 B, ins 981,
// mk 69`); inlining `function_1d24a7` directly in block 2 via `vector3d_from_points3d`/`function_1d24a6`/`function_1d24a2`
// 636 (`4250 B, al 121, mk 79`; + `long object_type` 701); block-4 `vector3f_add_scaled(&local_59, &local_68, -1.0f,
// &local_59)` 641 (`4230 B, mk 82`); 4-site inline `clamp` helpers 910 (`4248 B`); 2-use `marker_pos = &local_24.matrix.position`
// 655 (`4238 B, +0x9`); 2-use `ang_axis = &local_63` in block 4 631 (`4253 B, al 124, mk 70`); `&local_24.matrix.rotation.forward`
// and 3-site inline `tag_bytes` helper both tie 626 (`4250 B`, identical code). Body unchanged at 626.
// M3 lane GB r111 (14 compiled untried fast trials with all 8 matched peers 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40,
// 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550 MATCH and 0 caveats each run; control 626 at 4250/4259 B, +0x14,
// ins 979/982, al 123, mk 65; body unchanged): dropping one-use `local_11`, block-4 `(double)` on `local_29`, block-4
// reversed dot operands, `response_fraction` inside Block 2, and direct `s_havok_object_header` lookup for `local_4`
// all tie 626 (`4250 B`, identical code); `0x1d1d00`-style `long type` + `long local_27` 631 (`4253 B`, folds `movzx`
// back to `mov cl`); dropping `local_11` + `local_14->rigid_body_mass_get` 621 (`4254 B, ins 980, al 137, mk 67`, -5
// under keep bar); dropping `local_11` + block-4 `function_1d24a1` 629 (`4256 B, ins 980, al 116, mk 62`, matches all
// 30 insns of block-4 `local_63` scale/subtract except hoisted `g_510c54`), + `rigid_body_mass_get` 625 (`4260 B, ins
// 981`); direct `rigid_bodies[...].rigid_body` at all 3 sites 633 (`+` drop `local_11` 638); 2-use `byte type` 700
// (`4248 B`); 2-use `word type` 696 (`4250 B, al 299, mk 85`, CSEs single `shl edx, cl` with `movzx cx` and flips
// `field_28 * arg_1` to retail order while swapping `esi`/`edi`); `0x1d2070`-style `s_havok_array08 *array` 946
// (`4240 B`). Body unchanged at 626.
// M3 lane GA r117 (22 compiled untried fast trials across 2 batches with all 8 matched peers 0xbadc0, 0x1d2280,
// 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550 MATCH and 0 caveats each run; control 626 at
// 4250/4259 B, +0x14, ins=979/982, al=124, mk=70; body unchanged): `0x1d1d00`-style typed tag/shape chain, all 4
// record flags as `(flags & (1 << N)) != 0`, unary `-x` abs, `0.0f <= x` + `0.001f <` abs, `function_1d24a7` writing
// straight into `arg_3` (no `local_0`), `void function_1d24a2` + `const` `local_10`/`local_12`, `!(0.0001f > fabs)`,
// `TEST_FIELD_BIT` bit 13, and all 5 `TEST_FIELD_BIT` flags all tie 626 (`4250 B`, identical code); `0x1d1d00` chain +
// block-4 `function_1d24a1` 629 (`4256 B, al=117, mk=67`), + member `rigid_body_mass_get` 625 (`4260 B, ins=981/982`),
// + `0xa80f0`-style `long type` + `long mask` + `(1u << type)` 676 (`4259/4259 B, +0xf2, ins=980/982`); `0xa80f0`-style
// type mask alone (signed or unsigned second shift) 695 (`4252 B, al=328, mk=94`, `movzx` still swaps `local_14` to
// `esi`); `arg_0->unknown04` bit 13 as `(unknown04 & (1 << 13)) == 0` with the 4 masked record flags 974 (`4250 B,
// ins=978/982, al=117, mk=63`: shortens bit-13 test to `test ah, 0x20` while flipping all five `arg_1`/`rate`
// multiplies `arg_1*field_20`, `field_28*arg_1`, `field_28*rate`, `field_30*arg_1` and `field_58*arg_1` to retail order
// at once); 3-site `pin_long` 910 (`4248 B`); `function_1d24a7` in-place `local_0` copy 682 (`4292 B, +0x9`);
// `fabs(arg_1) >= 0.0001f` 661 (`4251 B`); `local_1` ternary 984 (`4240 B`); `local_1` `if` 781 (`4256 B`);
// `TEST_FIELD_BIT` bit 13 + block-4 `function_1d24a1` 629 / + member mass 621 (`4254 B`). Body unchanged at 626.
// M3 lane GC r52 (24 compiled untried fast trials across 2 batches with all 8 matched peers 0xbadc0, 0x1d2280, 0x1d2070,
// 0x1d1e40, 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550 MATCH and 0 caveats each run; control 626 at 4250/4259 B, +0x14,
// ins=979/982, al=124, mk=70; body unchanged): `bit_vector_test(&arg_0->unknown04, 13)` (alone or with `bit_vector_test`
// on all 4 record flags and `bit_vector_set` in the tail) 951 (`4248 B, +0x1, ins=977, al=114, mk=61`: keeps retail's
// `shr/test` and fixes all 35 insns of Block 2's velocity-limit block plus Block 2/3/4 `arg_1` multiplies, while taking
// `&arg_0->unknown04` swaps entry `eax`/`ecx` and flips Block 1 `rate*field_20`; + block-4 `function_1d24a1` 945 at
// `4254 B, al=107, mk=58`; reversed `&&` 782; entry bits 14/20 via `bit_vector_test` 988 at `4266 B`); `!((unknown04 &
// 0x2000) != 0)` (or `== 0` + record `bit_vector_test`) 974 (`4250 B, al=117, mk=63`, `test ah, 0x20`), while `!(bool)(...)`
// and value-taking inline flag-bit helpers tie 626. 3-use `long object_index = local_14->object_index` 631 (`4253 B`, with
// `local_26` dropped or an inline `long` type getter called twice 626; with `long object_type` 693 at `4249 B`, `movzx`
// still swaps `local_14` to `esi`). Record `bit_vector_test` alone, tail `bit_vector_set` alone, dropping the duplicate
// `havok_component_rigid_body_mass_get` declaration, free `havok_component_rigid_body_matrix_get`, Block-4-only member
// `rigid_body_mass_get`, splitting `function_30bf0(&local_43)` out of `function_1d24a7`, and plain `inline` on all 5
// private helpers all tie 626 (`4250 B`, identical). Block-4 `component_time_step() * field_58` local right after
// `local_67` 631 (`4253 B`, with block-4 `function_1d24a1` 624 at `4253 B, al=117, mk=67`, -2 under bar). Body unchanged.
// M3 lane GA r121 (22 untried compiled fast trials + 2 repros across 3 batches with all 8 matched peers 0xbadc0,
// 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550 MATCH and 0 caveats every run; control 626
// at 4250/4259 B, +0x14, ins=979/982, ex=140, st=127, mk=98; body unchanged): declaring `local_18` (bit 1) ahead of
// `local_17` (bit 2) matches all 14 instructions of retail `0x1d2637..0x1d2662` verbatim and scores 612 (`4250 B,
// ins=979, ex=129, st=116, mk=92`, NOT kept: order; combined with `local_24` before flags and `local_23` before
// `local_22` 612 at `ex=130, st=117, mk=96`; `local_23` before `local_22` alone 626; `local_24` before flags alone 626;
// combined with 2-statement `(i+j)+k` SSE dot + member `rigid_body_mass_get` + block-4 `function_1d24a1` 609 at exact
// `4259/4259 B, ins=982/982, ex=145, st=121, mk=98`, NOT kept: order). Member `rigid_body_mass_get` + block-4
// `function_1d24a1` + block-4 `angular_limit` (`component_time_step() * field_58` or `field_58 * component_time_step()`,
// either dot arg order, or with swapped SSE dot args) 617 (`4259/4259 B, ins=983, ex=157..161, st=140, mk=104`, NOT
// kept: one-use local and worse aligned/masked; with `(i+k)+j` in all 3 double dots 619 at `4259 B, +0x198, ins=981,
// mk=98`; without `angular_limit`: swapped block-4 dot 625 at `4260 B`, all-3 `(i+k)+j` 621 at `4259 B, +0x198`,
// shared `vector3f_scale`/`vector3f_add`/`dot3f` 625 at `4260 B`, 2-statement `(i+j)+k` SSE dot 623 at `4259 B,
// st=131`; `field_58 * component_time_step()` alone 631). Other untried forms on 626 HEAD: 2-statement `(i+j)+k` SSE
// dot alone 631 (`4247 B, ex=131, st=118, mk=94`); wrapping the body in `if (arg_0->unknown04 & 0x104000)` and calling
// a file-local inline header-type getter once into `1 << ...` both tie 626 (`4250 B`, identical); 4-use
// `arg_object_index = arg_0->object_index` 971 (`4228 B`); 3-use `target_object = local_14->object_index` + `long type`
// 693 (`4249 B`, `movzx` still swaps `local_14` to `esi`); member mass + reversed Block-1 `&&` 684 (`4252 B`); member
// mass + `local_15` in Block 4 917 (`4240 B`); 6-use value copy `marker_fwd = local_24.matrix.forward` 731 (`4286 B`).
// Body unchanged at 626.
// M3 lane 7 r289 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1cf9f0, 0x1d1260, 0x142eb0 and 0x1eb550
// MATCH each run; control 626 at 4250 B, aligned 139; body unchanged). Question: is one node count ahead of the first
// limit block behind all five step products? Diagnostic (redundant paren pairs around the entry test's fabs, restored
// at once): one pair 634 (4249 B, aligned 137), two pairs 635 (4246 B, aligned 113), three pairs 624 (4250 B, aligned
// 129). With three pairs `arg_1 * field_20`, `rate * field_20` and the three later `field * arg_1` products are all
// retail's at once. The compiler's operand ranking on the kept body says why: the first block's field load ranks
// 0x14008, above the argument's 0x10020, and the three later field loads rank 0x10008, below it, where retail has each
// the other way round; so retail's text ahead of the first block is three nodes longer or one shorter than this one,
// counted modulo four. With two pairs the second block's zero and magnitude registers are retail's but
// `rate * field_20` flips. No pair count changes the forward products of the second and third blocks: those follow
// symbol numbers, as the earlier rounds found (forward.i is numbered 865, right after the projection's dot local 864;
// forward.j and forward.k 1135 and 1136, after the velocity's j and k at 1122 and 1124; the velocity's i 687 and the
// projection's difference 699, 701 and 703 lie between, where retail needs forward.i and forward.j below all of them).
// Real forms: the bit-13 flag converted without its cast 974 (4250 B, aligned 142: `test ah, 0x20` again and all five
// products still the wrong way round), all five flags without casts 974 (the same code), the four record flags
// without casts 626 (the same code as the control).
// M3 lane 12 r247 (reduced-image screens with 0xbadc0, 0x1d2280, 0x1d2070 and 0x142eb0 MATCH each run; control 626
// at 4250/4259 B, +0x14, masked 70 rows; body unchanged): the entry magnitude converted, `!((real)fabs(arg_1) <
// 0.0001f)`, 626; the entry test as `(arg_0->unknown04 & 0x104000) == 0` 626; local_3 declared ahead of local_2 628;
// the first block's step product (`component_time_step() * field_20`) computed ahead of the 0x1d2280 call 606 at
// 4280 B (21 B over retail's length; a statement moved, not kept); the entry flag as a select (`fabs(arg_1) <
// 0.0001f ? false : true`) 983 (4242 B). Body unchanged at 626.
// M3 lane 12 r248 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070 and 0x142eb0, MATCH each run; control 626 at 4250 B,
// aligned 95 with stack offsets masked). The four limit products with the step parameter (field_20, field_28, field_30,
// field_58) all take the operand order opposite to retail's: in the compiler's operand ranking the step weighs 0x20,
// the field_20 load 0x4008 and the field_28/30/58 loads 0x0008, where retail needs field_20 below the step and the other
// three above it. Forms: the field_20 product named as `linear_step_limit` ahead of the call 631 (4253 B, the same
// instructions), the field_28 product named the same way 631 (same), both 631 (same); the rigid-body index taken from
// the clamped index local 893 (4259 B, aligned 243); the limit record pointer const 626 (same code). Body unchanged.
// M3 lane 7 r292 (fast screens; control 626 at 4250/4259 B; 95 rows differ once aligned with stack offsets masked, 48
// with registers masked too): the rigid body fetch ahead of the two record-bit flags 628; the 0xbadc0 mask as
// 0xffffffff 626 and as NONE 626 (same code each); the type byte widened with a `(long)` cast before the shift 626
// (same code, still `mov cl`). Diagnostics for the product operand ranking (restored at once): one record flag
// without its `(bool)` cast 626 and local_20's redundant parenthesis pair dropped 626, the same code each, so
// neither casts nor parentheses inside a statement move the ranking. A forced-ranking search (12 candidates) found
// no single decision below 619 (one register pick in the first scheduler region). Body unchanged.
// M3 lane 13 r220 (fast screens with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and
// 0x1eb550 MATCH each run; control 626 at 4250/4259 B, aligned 139; body unchanged): the marker-object pointer set in an
// `if` after a NULL initialiser 915 (4254 B); a parameter copy `real step = arg_1;` read by the four limit products 631
// (4253 B, the same product orders, aligned 145); the limit record's flag word signed (`long field_0`) 626 (4250 B, `sar`
// where retail has `shr`, aligned 141); a block-local object-index copy for the second marker fetch 631 (4253 B,
// aligned 145). In the second block's projection helper the dot written as `k + (j + i)` 626 (4250 B, aligned 139): the
// sum order becomes retail's (j + i) + k, but each product still copies the forward component and multiplies by the
// difference where retail copies the difference; the same with each product's operands swapped in the text gives
// identical code, and a value copy of the forward vector inside the helper 679 (4292 B, copied through the frame).
// M3 lane 8 r304 (H2M_FAST with 0xbadc0, 0x1d2280, 0x1d2070 and 0x142eb0 MATCH each run; control 626 at 4250/4259 B,
// +0x14; 581 of 982 rows differ with stack offsets and addresses masked, from row 436 on continuously). Forms: the
// record's flag word read once into a `dword` local for the four bit flags 648 at retail's 4259 B (first difference
// moves to +0x39); the four bit flags declared together ahead of the rigid body fetch 654 (4249 B); both 659 (4252 B);
// the marker record declared at the top of the matched-slot block 626 and at the top of the loop body 626 (same code
// each: the scope moves no load). Body unchanged.
// M3 lane 15 r218 (H2M_FAST with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550
// MATCH each run; control 626 at 4250/4259 B, aligned 139; body unchanged). The loop head's tables as named locals
// ahead of the loop: the limit table pointer 649 (4275 B, first difference +0x9: the hoisted pointer takes a register
// across the loop), the node table pointer 649 (4275 B), both 647 (4272 B); the entry and limit rows formed by pointer
// addition instead of `&a[i]` 626 (same code); the node's limit index read into a short local in place of the node
// pointer 626 (same code). Body unchanged.
// M3 lane 16 r264 (H2M_FAST with 0xbadc0, 0x142eb0, 0x1cf9f0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1d1260 and 0x1eb550
// MATCH each run; control 626 at 4250/4259 B, register-masked aligned 70, exact aligned 139). The entry test as
// `fabsf(arg_1)` (one inline overload level fewer than the float `fabs`) 624: all five step products (`arg_1 *`
// the two rates, the tick read times the rate, and the two later products) take retail's operand order (masked 60,
// exact 129), but -2 alone is under the keep bar. `fabs((double)arg_1)` 640; `abs(arg_1)` 626 (same code as the
// float `fabs`). `fabsf` with the bit-1 flag declared ahead of the bit-2 flag (retail's home order) 610 (masked 54,
// exact 118; declaration order is match-only); that with the type byte through a `long` local 615 (the shift count
// is still loaded as `mov cl`, retail `movzx ecx`). Left: the bit-25/26 flag stores and the component re-read
// (rows 153-175), the type byte load, then product and divide register orders from row 438. Body unchanged.
// Decoding bits 1/2, 25/26 or both pairs from shared shifts 636/636/629. The first pair loads EAX
// but shifts before copying to ECX. Testing shifted options at use 906/852/890, original masks
// at use 916/877/900. Both shrink the frame to 0x1d0. Keeping only the repeated call decisions
// as bools 911/866/915, testing limited gravity 871. Idle owner / idle pair 629/631. Including
// activation after both simulation queries with active / idle tests 650/647, after the marker
// 659/659, accumulating both queries into activation 898 at 4259 B but with a 0x1d8 frame.
// All twenty keep 32 calls. Retail shifts the two copies independently and reserves 0x1d4.
// M3 lane 8 r311 (H2M_FAST with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550,
// MATCH each run; control 626 at 4250/4259 B, +0x14). Forms: the attached component's rigid-body count named once
// for both clamp arms 665 (4252 B); the four record flags typed byte 917 (4270 B, +0x9); block 4's matrix product as
// its own statement ahead of the quaternion conversion 626 (same code); the first rigid body fetched at each of its
// two uses (no pointer local) 626 (same code); the bit-13 test ahead of the entry flag in local_1 781 (4256 B). Body
// unchanged.
// M3 lane GB r122 (25 compiled untried fast trials across 3 batches with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0,
// 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH each run; control 626 at 4250/4259 B, +0x14, ins=979/982,
// al=124, mk=70; body unchanged): `fabsf(arg_1)` + member `local_14->rigid_body_mass_get` at all 4 calls hits 619
// (`4254 B, ins=980/982, al=131, mk=62`, -7 under keep bar; identical at 619 when also dropping `local_19`, using
// existing `dot3f` + `vector3f_add`, using `s_havok_object::havok_component_index`, scalar-first `function_1d24a2`,
// forward-first Block 2/3 dot, or `min > val` clamp order; + `hkVector4` `operator()` or `m_quad.m128_f32` position
// 624 at `4265 B`; + Block-1 velocity-first dot 625; + `vector3d_from_points3d` + `dot3f` in `function_1d24a7` 629;
// + `fabsf` at all 4 abs sites 802 at `4165 B`; + 2-use `marker_pos` value copy 886 at `4299 B`). `fabsf(arg_1)` +
// block-4 `function_1d24a1` 627 (`4256 B, ins=980/982, al=107, mk=57`; + member `rigid_body_mass_get` in either arg
// order 623 at `4260 B, ins=981/982, mk=59`; + 2-stmt `(i+j)+k` SSE dot 621 at exact `4259/4259 B, ins=982/982,
// al=122, mk=62`; + `local_18` before `local_17` diagnostic 607 at exact `4259/4259 B, ins=982/982, al=111, mk=56`,
// NOT kept: order). Dropping `local_15` (`local_10->field_1` everywhere) 902 (with `fabsf` 905, + drop `local_19` 905,
// + member mass + block-4 `function_1d24a1` 901). `fabsf` + Block-3 `vector3f_add_scaled` 629; + Block-4
// `vector3f_add_scaled` 639; + both + member mass + block-4 `function_1d24a1` 642. Left: `mov cl` vs `movzx ecx` on
// the single type shift, and `local_24.matrix.forward.i/j` vs `.k` symbol rank in Blocks 2/3. Body unchanged at 626.
// F570 (fast 626 at 4250/4259 B, frame 0x1d4). The jump at +0x14 differs in displacement. At +0x198
// the flags load into ECX instead of EAX and the component reload comes early. On the 619 fabsf and member
// mass control, separate word reads for the two pairs 622, masking the low, high or both pairs 747/721/631,
// two-bit fields 619, two-bit values 627. A horizontal forward pair for dot_product2d plus the k product in
// local_51 gives 442 (536 alone). Using the forward pointer for k and scale 545, at both velocity dots 551.
// All three components for the displacement axis 472, vector3f_assign 555, for the residual 474 either way.
// Without the copy, dot_product2d plus k for both velocity dots 632, all real dots 619, second or third only
// 632/622 (on 626, 640/626/640/631). Stepwise all or both 620/634. Using that pair for planar_scale too
// 500 (541 alone), both velocity sites 490, without copies 636/635. The scale and both differences through
// shared helpers in the projection 619, separate, in place or passing the scale result straight through.
// On 442, a split real dot 441, long type for both tests 604, bit 1 before bit 2 fixes all 14 flag rows
// for 428, function_1d24a1 for the angular dot 303, separate inline preserving i,k,j 302 (with bit 1 first
// 288). Velocity pair instead of axis 635, both pairs 450. With the separate angular sum 632/276, then bit 1
// first on 276 gives 262, 4259 B and 982 instructions, first +0x222. Held as a patch, NOT kept: two one-use
// planar copies, a one-caller sum and declaration order. The flags at 25/26, marker lookup and type load
// (mov cl vs movzx ecx), the order of the projection products and the second limit still differ.
// On 262 the second flags word read once 256, marker id first 259 or at lookup 287, marker count 256,
// simulation result in hkBool 841, selecting activity 867, both bools 859, fixed owner selection 866.
// A one-use owner index at the marker fixes the high flag pair and reaches 245, first +0x261 at the fallback.
// Held as a patch, same match-only forms plus that local. Sharing it with the fallback 872, before or
// between the two flags 873/872. Replacing the duplicate scale, add and float dot with the shared helpers,
// including feeding the returned scales to the adds or point differences, ties both 626 and 619.
// Reading that second word alone on 626/619 gives 631/622, naming the owner alone 620/611.
// On 245 the second word read once 245. Body unchanged.
// F571 (fast, 626 at 4250/4259 B, +0x14, frame 0x1d4). The 619 fabsf and member mass form still
// misses the keep threshold. On the held 245 the first 170 instructions agree. Retail reloads the
// component in ECX and forms the matrix address in EAX before reading the owner in the fallback,
// then takes the type with movzx ecx. Ours uses EAX for both reads, EDX for the address and mov cl.
// Naming the fallback matrix or index, both, refreshing the owner or naming the count 245. Matrix
// pointer before/after the query 601, with the count 602. Selecting the returned matrix 849, updating
// the pointer from it 876 or 866 with the count. Type widened for both shifts 383 (movzx, retains EDI,
// 4260 B), for one stored shift 245, short 399, both predicates 816. Header type from object_header_get
// 251, with the index 245, two widened shifts 389 or 383 with the index.
// On 245, velocity first in either or both wide dots 245. In the displacement dot, one or two planar
// copies, dot_product2d or dot_product2d_stepwise plus k 245, adding height in place 247, height
// first 248. Naming the planar and height terms or accumulating j,i,k 244, i,j,k or three scalar
// products 245, aggregate or vector3f_assign 564/563. With vector3f_scale between the two point
// differences, j,i,k restores all three forward loads but loses two instructions later, 474 at 4251 B,
// with a planar dot 477, both planar pairs 479. On 244, bit_vector_test on bit 13 911, all remaining
// real dots stepwise or with a planar sum 245. Scaling the second bound in place or naming the
// time-scaled limit 244, shared tick 509, limit field once 280. Naming the excess in both limits
// 244, its fraction 248, forming it in place 246, naming both scales 663.
// Nonnegative magnitude named 244, reversed on a failed test 732, bound chosen by branch 244.
// Shared vector3f_add either way 244, separate component adds for the second response 669. The
// third response through vector3f_add_scaled 250, passing the scale result to vector3f_add 244.
// Both planar copies again, either, neither, axis pointer or named speed 244, axis value 608,
// stepwise horizontal dot or staged j,i,k 245.
// On 626/619 independently, object_get with or without object_header_get and the Havok component
// field 626/619. Horizontal contribution then k for all real sums 631/620. Time-scaled bound in
// place 626/619, one tick for both uses 644/637. Named planar and height terms with shared scale
// and differences 626/619. On 619, record bits via bit_vector_test 619, j,i,k accumulation 620.
// On 245, the forward components before or after subtraction as an initializer, fields, scalars,
// vector3f_assign or planar and height 245, whole vector copy 665, staged dot with the components
// 244. At the caller, initializer 265, vector3f_assign 530, vector copy 665. Header array and two
// wide shifts 383 with the array or slot first, or the array taken before the response, one mask
// 245, byte type 371, type at each use 373, both booleans 816.
// Staging the j,i,k dot or naming its planar and height terms, vector3f_scale and just one shared
// difference give 227 at 4259 B, +0x261. The forward loads agree, seven instructions still differ in
// the dot and projection. Same with vector3f_assign after the scale or scaled components before the
// final difference. Both differences shared with the scale chained, in place or separate 474.
// On 227, taking the time pointer, step or angular limit before or between rotation scales, or
// forming the bound in place, 227.
// Wide angular dot with the first pair named 227, accumulated 232, opposite factor first 228,
// three products 230. The wide linear dots k,j,i with the pair named 497, accumulated either way
// 511, three products 419.
// The shared scale with either difference on 626, with the original dot, staged j,i,k, named
// contributions or planar dot 626. On 619, sharing the final difference 619, sharing the first
// 629 except with j,i,k or vector3f_assign for the result, 619.
// The 227 is held as a patch, NOT kept: bit declaration order, one-use owner index and planar
// copies, a private angular sum and dot grouping. Retail folds the step into mulss at 0x1d2e63
// and adds from the stack at 0x1d2f4a. Here both use extra loads before the third response.
// Body unchanged.
// M3 lane GD r68 (14 compiled untried clean fast trials + 1 repro with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0,
// 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH every run, 0 caveats; control 626 at 4250/4259 B, +0x14;
// `fabsf(arg_1)` + member `local_14->rigid_body_mass_get` repro 619 at 4254 B; body unchanged): on the clean 619
// base, existing `vector3f_add(&local_50, &local_25, &local_25)` in Block 2 (alone or at all five adds), replacing
// `function_1d24a2`/`a3`/`a6` with existing `vector3f_scale`/`vector3f_add`/`dot3f`, `local_12->field_20 * arg_1`,
// and `component_time_step()` first in Block 2 all tie 619 (same code); existing `point_offset_along_vector` in
// Block 3 (alone or with Block 2 reversed `vector3f_add`) 622 (`4251 B`); inlining `function_1d24a7` with existing
// `vector3d_from_points3d`/`dot3f`/`vector3f_scale` 633 (`4251 B`), and with `point_offset_along_vector` 470 (`4261 B`,
// NOT kept: positional only, emits `xorps`/`subss`/`addss` instead of retail's `subss`); existing `object_header_get`
// with `long` type shifted in both tests 683 (`4253 B`); reusing `local_15` in Block 4 917 (`4240 B`); `local_3 <= x`
// at all four response-fraction updates 664 (`4238 B`); double-precision `function_1d24a1` in Block 3 462 (`4250 B`,
// NOT kept: positional only, retail Block 3 dot is SSE); dropping `local_75` in Block 1 843 (`4212 B, +0x9`). Body
// unchanged at 626.
// M3 lane 3 r384 (H2M_FAST with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550, MATCH
// each run; control 626 at 4250 B): the first body lookup (local_19) ahead of the two option bits 628; the second
// pair of option bits (bits 25 and 26) declared right after the first pair 654 (4249 B); local_20 tested `local_1 ||`
// first 635; the first option-bit pair declared after the activity `continue` 679 (4253 B); the second pair so 668
// (4247 B). Body unchanged.
// F581 (626, 4250/4259 B, frame 0x1d4). Exit displacement +0x14, flags in ECX vs EAX at +0x197,
// then marker setup, type load, projections and the second limit. Updating activity in place 626,
// promoting on the second query 898, starting from entry activity 872, separate owner test 650.
// Measuring displacement at the caller and projecting separately 636, in place 626, with shared
// scale and difference or field expressions. Shared parallel projection for displacement and velocity
// into the result 633, scratch 628, in place 633, chained 633. Marker fallback on the record 909,
// through the component 626, named success 631. Separate scaled velocity for any or all residuals 631.
// Two transverse projections with successive outputs or reused scratch 626, distinct or chained 631.
// On 227 the type widened for two shifts gives 365, with a four-argument marker helper 221 (4260 B,
// 982 instructions). The fallback and movzx agree. Apart from jump distances the first change is
// the radial fld at +0x3f8. Held as a patch, NOT kept: bit order, one-use owner and planar copies,
// marker and angular helpers, regrouped projection and repeated shift.
// On 221, radial fallback or displacement copied by fields 542/814. Dropping both planar copies
// restores the first wide dot at 561. Planar scale at the second, third or both sites 525/247/521.
// Free mass lookups 454 restore the stack add at +0xaaa. The tick still loads before the multiply.
// Naming all three wide products in either order 639, the first pair 682 (frame 0x1dc).
// The forward pair with direct planar velocity 234, a full forward initializer 264. Direct planar
// velocity with the free mass calls 451 at 4259 B, first +0x346. Held as a patch, same restrictions
// as 221. The multiply at +0x432 uses ESP+0x80 vs ESP+0x7c (+3 B). The second velocity projection
// and final stack add agree, the tick still costs four bytes and the third scale saves seven.
// Rotation marker ID read once 631. On 221, that ID, refreshing the owner in the branch or calling
// function_b8d30 directly for the second marker all give 221.
// Returning the wide linear sums as double and narrowing at assignment 626. On 451, narrowing
// all three sums at assignment 451, just the linear sums 451. Body unchanged at 626.
// M3 lane GB r132 (24 untried compiled fast trials + 2 repros across 3 batches with 0xbadc0, 0x1d2280, 0x1d2070,
// 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH every run, 0 caveats; control 626 at 4250/4259 B,
// +0x14; `fabsf(arg_1)` + member `rigid_body_mass_get` repro 619 at 4254 B; body unchanged): a file-local 4-arg
// inline wrapper around `function_b8d30(..., false)` snaps all 11 differing instructions of the `function_ba160`
// fallback (`mov ecx, [esp+0x1e8]; lea eax, [esp+0x144]; push eax; mov eax, [ecx+8]`) and the `*g_4687a4` copy
// (`j, i, k` stores) verbatim: 614 on clean 626 (`4250 B, al=282, mk=127`), 607 on 619 (`4254 B, al=296, mk=137`,
// same with `__forceinline` or at the first marker call alone), 604 at exact `4259 B` with a file-local `(i+k)+j`
// angular dot helper, and **216** on the held 227 lead (repro 227 at `4259 B, +0x261, al=275, mk=114` -> 216 at
// `4259/4259 B, 982/982 insns, +0x2a7` — first 187 instructions verbatim to the `movzx ecx` type load, `al=265,
// mk=110`; NOT kept: one-caller helper + match-only forms on 216, held as a patch; on the 506/495 `vel_xy`-first
// variant it also drops 506 -> 495, or 516 without the owner local). Other untried trials on 619: a file-local
// tick-rounding helper, separate Block-4 `function_142eb0`, typed `model_tag_index`/`havok_component_index`, a
// file-local `short` object-type getter, and a file-local `k,j,i` projection helper all tie 619; `local_38 < local_39`
// gravity clamp 621; tail `if` clamps 621 (`4252 B`); Block-1 `vector3f_add_scaled` 774; merging the duplicated
// `vector3d_from_points3d` out of `if/else` in Blocks 1-2 799 (805 on 626); `local_10->field_1` at mass calls 859;
// file-local center-of-mass helper 894 (bundle with ticks + marker + typed fields 880); `if`-form simulation flags
// 903; plain `>= 0 && <= size` range check 914. Body unchanged at 626.
// F584 (626 at 4250/4259 B, +0x14, frame 0x1d4). The small previews below understate the
// frame with a double accumulator. Larger and plain checks follow. Planar displacement and
// height with planar_scale or 3D scale gave 626. Velocity alone, both, or all three dots 649/642.
// Horizontal direction, velocity, both or neither in the planar residual 598/650/599/649,
// with separate projection 598/650/602/649. Horizontal and vertical axis reused for dot and
// residual 571, both inputs 578, full difference 566, planar scale in place 571, axis copy 569.
// With displacement held in the output 561/559/556/561/556. Using the split axis for displacement
// with separate height, displacement or projection in the output 626/625/626, both sites 564/553/561.
// In-place displacement through vector3d_from_points3d, dot3f and vector3f_scale before subtracting
// 614, chained too. With fabsf, mass members or both 612/617/615. Signed vector3f_add_scaled 425,
// both sites 469 in place or separate, with fabsf, mass or both on 425 421/462/462. Negative unit
// scale on dot, parallel vector, dot with separate scaled vector, correction or axis 411/624/416/640/652.
// Signed projections held as patches, NOT kept: ADDSS changes the sign of some zero components.
// Velocity dot at scale, private, shared or chained 626 each, with displacement in place 614 each.
// Wide angular accumulator i,k,j in the body 616, first pair together 617, named wide result 618.
// With displacement in place 607/608/609. Accumulating with split axis and full difference, both
// inputs split or axis alone 559/571/564, with displacement in place 549/552/554. On 552, mass
// members 527, fabsf 546, both 519. Mass members without accumulation, both inputs or axis with
// full difference 543/535, with displacement in place 533/526.
// Third planar scale 624, with mass members 548, with fabsf too 544. With accumulator 624, all
// three 554, displacement in place too 615. On 519 the third planar scale gives 364 with either
// velocity dot, scaled add 525 either way. With accumulation, mass and fabsf 474, displacement
// in place 620, split axis with full difference 520/503, both inputs split 529/519.
// On 364, free mass calls 542, fabs 372, neither change nor angular accumulator 554, mass only
// 528, accumulator only 548. Original displacement 353. With axis alone and a 3D residual 340
// on original displacement, 365 with displacement in place. On 353 reading both planar inputs
// directly with both vertical locals 630, full dot with planar scale and 3D difference 627,
// planar dot with the same scale and difference 628, planar difference with either dot 644,
// changing just the second dot on the third-scale form 622.
// On 353 adding height to the planar dot at the velocity, in the common float dot, or both
// 355/356/354, stepwise planar helper or component accumulator 359/359.
// The two planar scales with the horizontal and vertical axis used in both dot and scale 561.
// Adding fabsf and direct mass calls 522, accumulating the angular dot in the body too 340.
// Without fabsf 348, without the mass members 546. Each axis value is used twice.
// On 340, adding height separately in all three real dots 343, stepwise planar dot 349,
// component accumulation 348. Displacement dot alone with planar sum then k 345, stepwise
// 344, one expression 340. Shared vector3f_scale and final difference 327 with the original dot,
// 328 with the planar sum then k. Sharing the initial difference too 365/358.
// Direct private or shared dot in the scale 351/351, planar contributions at all dots with
// ordinary or stepwise planar dot 332/338. Both differences shared with direct dot or all
// planar contributions 365/363. Two forms held as patches at 327, NOT kept: one-use scalar
// with the original dot, or a one-point operand order change with dot_product2d_stepwise.
// A larger preview and plain check both give 683 for the small preview's 328, first +0x9,
// frame 0x1dc, 4275 B. The larger preview on 340 gives 691 with the same frame. NOT kept:
// the wide accumulator adds eight bytes. With the original angular expression 522, with both
// velocity inputs split 530. On 522 the displacement planar dot then k, vector3f_scale and
// final shared difference give 510, sharing the first difference too 514. On 510, both angular
// scales planar with a full or planar difference 511, both through vector3f_scale 510, chained too.
// Splitting both velocity inputs too 520, separate height addition 518, same with a planar
// third dot. On 510 the third dot split 510, adding the vertical speed term separately 508
// with either third dot. Held as a patch, NOT kept: only the third rate product swaps operands.
// Kept the two planar scales, two-use axis, displacement projection, fabsf and mass members.
// The first wide dot emits k,i,j rather than k,j,i with the original expression unchanged.
// M3 lane GB r136 (63 untried compiled fast trials across 6 batches with 0xbadc0, 0x1d2280, 0x1d2070,
// 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH every run, 0 caveats; control 510 at
// 4256/4259 B, +0x14): on 510, Block 4 calling existing function_1d24a1(&local_63, &local_29) hits 502
// (4259/4259 B, +0x198, ins=981/982, al=167, mk=58; plain check confirmed 502, KEPT). Other trials on
// 510: Block 1 velocity-first function_1d24a1 509 (4253 B), + Block 4 function_1d24a1 504 (4259 B);
// Block 3 two-use vertical local alone 505 (4253 B, al=161, restores Block 1 k,j,i dot), horizontal +
// vertical 516; Block 2 vertical-first k product, planar_scale in function_1d24a7, both, Block 3
// dot_product2d + k, replacing function_1d24a2/a3/a6 with shared vector3f_scale/vector3f_add/dot3f,
// and Block 2 vector3f_scale + reversed vector3f_add all tie 510; a long type local with two shifts 610
// (4255 B); horizontal + vertical inside function_1d24a7 alone 516 (4256 B). On kept 502: horizontal
// + vertical inside function_1d24a7 reaches 498 (4259/4259 B, +0x198, al=158, mk=58, restores Block 2
// k,j,i dot; also 498 with Block 3 vertical local, 506 with Block 1 velocity-first; held as a patch,
// NOT kept: function_1d24a7 part alone regresses to 516); shared horizontal copy before Block 2 used
// in Block 2 and Block 3 velocity dots with function_1d24a2 scales hits 281 (4262/4259 B, 982/982
// insns, al=116, mk=45, matches all 38 insns of Block 2 velocity projection, 27 insns of limit rescale,
// and Block 3 dot verbatim; with vertical too 311, with Block 3 planar_scale 510; held as a patch,
// NOT kept: mixes horizontal copy with direct forward reads and hoists above Block 2); Block 2
// horizontal copy used in displacement and velocity dots with function_1d24a2 scales 533 (4259 B,
// 982/982 insns, mk=42; + vertical 541), and with Block 3 planar_scale 299 (4262 B, 982/982 insns,
// al=133, mk=44, held as a patch, NOT kept: mixes copy with direct reads); fully consistent horizontal
// + vertical with planar_scale across Block 2 (532, 4251 B, mk=42), across Blocks 2 and 3 shared (532,
// 4251 B, al=118, mk=40) or separate (529, 4248 B, al=116, mk=42); forward pointer across Blocks 2
// and 3 514 (4217 B); Block 3 function_1d24a2, vector3f_scale, vector3f_add_scaled,
// point_offset_along_vector, reversed vector3f_add with function_1d24a2, + Block 2/function_1d24a7
// tweaks, shared Block 3 helpers, or all shared helpers all 517 (4255 B, 980 insns, mk=55..58; + Block
// 1 velocity-first 519); Block 3 reversed vector3f_add with planar_scale, Block 3 vertical local (with
// or without reversed add), scalar-first k scales, Block 2 reversed vector3f_add, Block 2 dt-first
// limit products, function_1d24a7 + Block 3 horizontal/vertical, and Block 3 dot_product2d all tie
// 502; Block 2 `< 0.0f` abs ternaries 569 (4251 B); Block 2 two-step `+=` velocity dot 500 (4259 B,
// al=165, mk=56, under bar); function_1d24a7 single-expression dot or dot3f 501 each (4259 B, al=170,
// mk=58), vector3d_from_points3d initial difference 514 (4260 B), dot passed directly to vector3f_scale
// 513 (4260 B); Block 3 direct componentwise scaled add 681 (4264 B, frame 0x1d8); Block 4
// vector3f_add_scaled with -1.0f 531 (4239 B); structural lead (NOT kept, positional rise from 1-insn
// Block 2 clamp shift): function_1d24a1 returning double (narrowed at all three assignments) scores
// 533 (4255 B, 980 insns) while cutting masked diffs 58 -> 36 and aligned 167 -> 140, matching Block 1
// `mov eax, esi`, Block 2 limit clamp through `0x1d2e84`, and Block 4 `faddp` plus `g_510c54` through
// `ret 8` verbatim; on that double-return lead: Block 3 vertical local or horizontal + vertical 529
// (al=131, mk=36), Block 2 planar_scale limit rescale 530 (al=134, mk=42), Block 2 two-step dot 533
// (mk=38), Block 4 velocity-first 533, function_1d24a7 1-expr dot 534, Block 1 velocity-first 535,
// Block 3 function_1d24a2 536 (4251 B, al=137, mk=33), Block 2 direct forward 607 (4259 B, 982 insns,
// al=129), Blocks 2 and 3 direct forward 619 (4256 B, al=125).
// F592: kept the second velocity projection through vector3f_scale with dot3f as in
// 0x109580, 381. Nested function_1d24a6 also 381, separate speed 382. Direct marker
// reads with planar dot and scale 632, 3D dot only 631, 3D scale only 621. Both
// velocity projections through 3D helpers 623, with a planar sum then height in
// the two dots or all three forward dots 621. Bool bitfields in bytes 545, gravity
// mask or shifted bit in a dword 885/622. Third response through flock_add_direction
// or function_294240 517, scale_vector_by_double there or at both clamps 568/845.
// Three wide dots accumulated i,j,k with real or double return 735, horizontal pair
// then height 722 (frame 0x1dc). In-place scales through scale_particle_vector_2b 502.
// F593: the type load saves 1 B, displacement 6 and forward velocity 4. The second
// clamp and add each cost 4 B, the last forward scale 6. No length change after +0xbda.
// In function_1d24a7, dot3f nested in vector3f_scale 379, with both differences through
// vector3d_from_points3d 554. Displacement by vector2d_from_points2d and height,
// vector3f_assign, function_28e774 or subtract_points3f 381 each, passing the final
// subtract_points3f result to function_30bf0 also 381. dot_product2d_components at
// displacement, second velocity or third response 379/538/566. The latter two reach
// the second magnitude on the right row but run two late at the third mass call.
// component_scalar_magnitude for speeds, bounds or both 381/380/380. function_25eb45
// for the angular dot 385, both linear dots 786 (frame 0x1dc).
// All private scales and adds through vector3f_scale and vector3f_add 381, scales
// through scripted_vector_scale 381, in-place scales through function_28f500 618.
// object_header_type 381. Sending both single-use responses straight to vector3f_scale
// 381, the third to vector3f_add_scaled 623 (4259 B includes two bytes of padding).
// Both absolute limits through component_scalar_magnitude inside vector3f_scale 612.
// Third response dot_product2d_components with function_28f500 on the in-place scales
// 279, all 32 calls on their retail rows but 4264 B. Held as a patch, NOT kept:
// combination only, 566 and 618 separately. The last multiply of the first wide dot uses
// ESP+0x80 vs ESP+0x7c at +0x432. Both extra loads at +0x9c3 and +0xaaa remain.
// F594: sharing the definitions of function_28f500 and dot_product2d_components
// in vector_products.h gives 279 plain, 4264 B. Third response through vector3f_scale
// alone or fed to vector3f_add 276, vector3f_add_scaled 515. Component dots for both
// speeds or all three forward dots 512 each (4259 B with a trailing int3), planar_scale
// with those dots 572/566. In function_1d24a7 the displacement through vector3d_from_points3d
// and the component dot gives 275, also chaining the returned scale or nesting the dot.
// Passing the three wide projections straight to vector3d_from_points3d 279. All four
// response scales through vector3f_scale 276. Scaling the second direction at last use
// through function_28f500 279, all three 506. Angular correction through vector3f_add_scaled
// 442, with the third response 527. All separate scales and adds through vector3f_scale
// and vector3f_add 267, with the displacement difference and component dot 263 plain
// and full (4260 B, 982 instructions, all 32 calls on their retail rows). First wide sum
// back to k,j,i. Extra loads at +0x9c3 and +0xaaa remain. Both 279 and 263 held as
// patches. Both lose 0x185be0 to xorps and movss trading places at +0x21c (score 2).
// M3 lane GC r77 (26 untried compiled fast trials across 3 batches with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0,
// 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH, 0 caveats; control 381 at 4262/4259 B, +0x14, 982/982 insns,
// al=134, mk=86; body unchanged). On 381: `function_1d24a7` via `vector3d_from_points3d` + `dot3f` 379 (`4262 B,
// al=128, mk=81`, under bar; + Block 3 `vector3f_scale` 623 at `4260 B, al=120, mk=77`); reversed `vector3f_add`
// (Block 2 or all 5 adds), `function_1d24a7` `planar_scale`, `dot_product2d_stepwise` in `function_1d24a7` + Block 3,
// forward-first Block 2 `dot3f`, `dt`-first Block 2 clamp, and existing `scale_particle_vector_2b` for in-place scales
// (with or without `vector3f_scale`/`vector3f_add`) all tie 381; `dot_product2d` or `dot_product2d_stepwise` + `k` in
// Block 3 alone 383; Block 3 `point_offset_along_vector` 623 (`4259 B, 980/982`); inline `(1 << local_26[3])` type
// tests without `local_27` 656. Structural lead on 381 (NOT kept, positional 1-insn deficit in Block 2 forward
// projections): `double function_1d24a1` narrowed at all 3 calls scores 606 at exact `4259/4259 B` (`981/982` insns)
// while cutting `al` `134 -> 111` and `mk` `86 -> 48`, matching all of Block 1, all 57 insns of Block 2's clamp
// including `+0x9c3`, and all 212 tail insns verbatim; on it, `function_1d24a7` `planar_scale`, Block 2
// `function_1d24a2`, all `vector3f_scale`/`vector3f_add`, and `scale_particle_vector_2b` tie 606 (`4259 B, al=111,
// mk=48`), `function_1d24a7` `vector3d_from_points3d` + `dot3f` 606 (`4259 B, al=109, mk=47`), Block 3 `dot_product2d`
// + `k` 608 (`4259 B, mk=48`), Block 2 `dot_product2d` + `k` 618 (`4251 B, mk=46`), Block 3 `vector3f_scale` 619
// (`4256 B, al=103, mk=44`; + `function_1d24a7` `vector3d_from_points3d` + `dot3f` 619 at `al=101, mk=43`), and Block
// 2 `planar_scale` (alone or with `function_1d24a7` `planar_scale`) 625 (`4244 B`). Body unchanged at 381.
// M3 lane GB r142 (31 untried compiled fast trials across 3 batches with 0xbadc0, 0x1d2280, 0x1d2070, 0x142eb0,
// 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH every run, 0 caveats; control 381 at 4262/4259 B, +0x14,
// 982/982 insns, al=181; body unchanged): dropping one-use `local_55` in Block 2's limit clamp (alone, with Block 1's
// `local_42` dropped too, with `vector3d_from_points3d` inside `function_1d24a7`, or with a named scaled limit) matches
// all 35 instructions of retail's Block 2 clamp verbatim including `mulss xmm0, [eax+4]` at `+0x9c3`, scoring 611 at
// exact `4259/4259 B` (`981/982` insns, `al=161` / `157`, positional rise from 1-insn shift); inlining `function_1d24a7`
// directly into Block 2 via `vector3d_from_points3d` + `dot3f` + `vector3f_scale` cuts `al` `181 -> 107` (matching
// `local_50` and `local_25 += local_50` verbatim, `607` at exact `4259/4259 B`, `981/982` insns; same `607` with
// reversed `vector3f_add` or `dword` type local; with direct subtraction `391` at `4264 B, 982/982, al=126`; with
// `dot_product2d` + `k` `623`/`630` at `980/979` insns); combining the inlined `vector3d_from_points3d` + `dot3f` +
// `vector3f_scale` projection with dropping `local_55` cuts `al` `181 -> 87` (`613` at `4254 B, 980/982`, same with
// forward-first Block 2 velocity `dot3f`, missing 2 `movaps` across the two Block 2 forward projections; with Block 2
// `dot_product2d` + `k` variants `618..634` at `977..979` insns, `al=92..117`; with `planar_scale` + `.k` at one or
// both Block 2 projections `620..633` at `975..978` insns, `al=90..112`). `dword`/`long` type locals, `dt`-first
// `local_55`, bitfield union with `TEST_FIELD_BIT` for the option bits, and calling `havok_component_rigid_body_get`
// twice without `local_19` all tie 381 (same code). Body unchanged at 381.
// M3 lane GC r81 (22 compiled untried fast trials across 2 batches with all 8 matched peers 0xbadc0, 0x1d2280,
// 0x1d2070, 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 MATCH every run, 0 caveats; control 381 at
// 4262/4259 B, +0x14, 982/982 insns, al=117, mk=45; body unchanged): on 381, `function_1d24a7` via
// `vector3d_from_points3d` + `dot3f` + `planar_scale` + `.k` 379 (`4262 B, 982/982, al=111, mk=36`, -2 under bar;
// + Block 3 `vector3f_scale` 623 at `4260 B, 981/982, al=87, mk=36`); a file-local 4-argument inline marker wrapper
// around `function_b8d30(..., false)` 369 (`4262 B, al=108, mk=42`, NOT kept: one-caller helper); `local_18` (bit 1)
// ahead of `local_17` (bit 2) 367 (`4262 B, al=109, mk=42`, NOT kept: order); those two with the `379` projection
// 353 (`4262 B, 982/982, al=96, mk=35`, held as a patch, NOT kept: one-caller helper + order); scalar-first `i, j` /
// vector-first `k` in `function_1d24a2` called from `function_1d24a7`, Block 3 `dot3f`, and separate `local_51` in
// Block 2 all tie 381 (`al=117, mk=45`; scalar-first `function_1d24a2` + dropping `local_55` 611 at `4259/4259 B,
// 982/982, al=102, mk=41`, + marker wrapper + bit-1 order 585 at `4259 B, al=85, mk=35`); swapping all three
// `function_1d24a1` calls 387; Block 4 `vector3f_negate_ab` 538 (`4251 B`); Block 2 `dot_product2d` + `.k` with
// `vector3f_scale` 621 (`4254 B`); plain `inline` on `function_1d24a1..a7` 636 (`4229 B`); named Block 2 `limit_2`
// 646 (`4235 B`). Structural lead (NOT kept: positional rise at `980/982` insns): inlining `function_1d24a7` +
// dropping `local_55` + Block 3 `vector3f_scale` cuts diffs to `al=63, mk=28` (`618` at `4256 B`, matching Block 2
// `local_50`/clamp/`local_25 += local_50`, Block 3 `field_30 * arg_1`, and Block 4 `(i+k)+j` dot verbatim; same `618`
// with scalar-first `function_1d24a2` or forward-first dots; + `double function_1d24a1` `612` at `al=60, mk=25`; +
// Block 2 `dot_product2d` `624` / `planar_scale` `634`; + the 4-arg marker wrapper + bit-1 order `592` at `4256 B,
// 980/982, al=46, mk=22`, first 153 insns verbatim, leaving only the 2 missing Block 2 `forward.j` `movaps` and
// minor schedules). Body unchanged at 381.
// AC740 found +3 B net. Type load at +0x2b4 -1, displacement -6 (two MOVAPS),
// velocity -4, step and accumulator loads +4 each, last forward scale +6.
// Two s_tag_array blocks or a word dispatch mask with raw or typed header 381.
// Feeding scale results to differences at the limits via function_1d24a2 or
// vector3f_scale, all in-place or all residuals 381. subtract_points3f into
// magnitude3d, function_a75d0, both, nested scales, corrections or all residuals 381.
// function_29ffb1 on displacement, second velocity, third response, both speeds
// or all three 618/514/560/514/514. The speed dots recover both scalar copies.
// function_11c471 for the first two projections, in-place scales, directed
// responses or wide products 381, third response, all forward or all scales 623.
// planar_scale plus k for limits, responses, wide products, in-place, responses
// and wide products or all of these 674/581/558/672/598/678 (last 4259 B).
// On the planar limits, component_scalar_magnitude for speeds, bounds or both
// 674/689/689, direct second bound 688. Bounds recover the multiply at +0x9c3
// and add at +0xaaa. Planar limits with function_29ffb1 for the second speed,
// third response or both 685/678/685.
// With 3D corrections, component_scalar_magnitude directly in the limit factors
// 612, with function_29ffb1 on the third response 489 or all forward dots 267
// plain (4258 B plus INT3, 30/32 calls aligned). Held as a patch, NOT kept:
// combination only (612 and 514 separately). The copies at +0x771 and +0x778
// and multiply at +0x9c3 agree, the load at +0xaaa remains.
// All forward dots through function_29ffb1 with vector3f_scale or function_11c471
// at all three projections 520/520, also nesting the two limit magnitudes
// 508/508. Body unchanged at 381.
// F607 still loads the options into ECX at +0x197. Marker array, response
// array or typed contact header 381 each. function_227812 for the transverse term,
// displacement, velocity or capped corrections 379/379/679/618. From its original file for both
// in-place projections, three wide terms, whole transverse response or in-place
// terms with caps 379/860/679/618. basis_dot3f for all forward dots 379.
// NOT kept: two points at +0xd26 and +0xd2b. The product at +0xb4f also
// uses the retail operands but still starts one instruction early.
// Subtracting the projection in the caller with function_227812 and dot3f,
// planar dot plus height or dot_product2d_components plus height 607/617/569.
// Also removing the transverse term with dot3f for displacement 607 (4258 B
// plus INT3). Planar components for both projections or all three 568/566.
// function_29ffb1 for displacement, both or all three 551/552/552. The copies at
// +0x771 and +0x778 and add at +0xaaa agree. The separate step load remains.
// shape_scale3d on the last or all forward scales 623/623, last with the three
// component sums 558. function_206096 for the last scale or velocity 684/705.
// M3 lane GC r86 (45 untried compiled fast trials + 1 repro across 5 batches with 0xbadc0, 0x1d2280, 0x1d2070,
// 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH every run, 0 caveats; control 381 at 4262/4259 B,
// +0x14, fr 0x1d4, ins 982/982; body unchanged): on clean 381 HEAD (12), `basis_dot_xzy` at `function_1d24a7`,
// Block 3, or both 379 (`4262 B`, -2 under bar; at Block 2 velocity or all 3 602 at `4259 B, +0x198, al=100..104,
// mk=43`); separate Block-4 `function_142eb0` and dropping `local_42` alone tie 381; `k,j,i` `function_1d24a1` 385;
// `real_truncate` in tail 481 (`4272 B`); Block 4 `vector3f_add_scaled(-1.0f)` 548 (`4242 B`); Block 2 shared `dt`
// local 619 (`4250 B`); 2-site `dot_product2d` + `.k` axis-removal helper 622 (`4250 B`). Held match-pursuit leads
// (held as a patch, NOT kept: one-caller helpers, combination of regressing parts, bit-1 order, one-use owner local,
// and repeated shift): on AC740's 267 repro (file-local 6-scalar dot + file-local scalar-abs directly in both limit
// factors, `4259 B, ins 983, al 89, mk 22`), `double function_1d24a1` drops 267 -> 235 (`4259 B, al 86, mk 19`,
// matching all 268 tail instructions `714..981` verbatim); + bit-1 order + file-local 4-arg marker wrapper 209 (207
// with `j,i,k` order; same with `vector3f_scale`/`vector3f_add`, alone on 267 241, Block 3 `vector3f_scale` 508).
// Using a file-local 2D component dot helper (`a->i*bi + a->j*bj`) + `fwd.k * v.k` on all 3 forward dots + direct
// inline `>= 0.0f` abs (no `local_42`/`local_55`, fixing `subss xmm0, [ebp+0x28]`) + `double function_1d24a1` hits
// 193 without bit-1/marker/owner (`4259/4259 B, +0x198, ins 982/982, al 83, mk 17`; with scalar-abs helper 263 / 231
// with double), 167 with bit-1 + 4-arg marker wrapper (`4259/4259 B, +0x22b, ins 982/982, al 66, mk 11`, zero int3;
// same with reversed Block-2 `vector3f_add`, 168 with 2-stmt `function_1d24a7` or `k`-first, 205 with scalar-abs
// helper / `j`-first / all-4 abs / `vector3f_scale`+`vector3f_add`, 211 with component-taking marker wrapper, 473/493
// with Block-3 `vector3f_scale`, 585 with 2-stmt helper at all 3), and **157** with a one-use owner local at the first
// marker (`4259/4259 B, +0x2a7`, first 187 instructions verbatim, `ins 982/982, al 59, mk 9`; same with second owner
// local, 162 with `long` type `movzx`, `al 57, mk 8`). Switching to free `havok_component_rigid_body_mass_get` (all 4
// or Block 2 alone) eliminates the `+0xaaa` `movss` and, with bit-1 + 4-arg marker + owner + `long` type, hits
// **al=34, mk=7** (`369` at `4256/4259 B, ins 981/982`: first 443 and last 268 instructions byte-exact; same with
// `dot_product2d` in Block 3, `al 27 / mk 13` at `498` with inline 2-stmt dots at all 3, `al 30 / mk 17` at `509` with
// `planar_scale` at all 3, `597` passing `&forward` as pointer, `684` by-value `vector2f`); keeping `dot_product2d` +
// `dot3f` in Block 2 with the 2D component dot in Block 3 alone reaches **131** (`4265/4259 B, ins 982/982, al 41,
// mk 9`; `140` without `long` type/direct second marker, `400..415` on other subsets). Only `forward.k` operand side
// (left vs right at 3 sites, missing 1 insn / 3 B in Block 3) and second marker setup remain on the `mk=7` lead.
// M3 lane GD r92 (71 untried compiled fast trials + 1 repro across 7 batches with 0xbadc0, 0x1d2280, 0x1d2070,
// 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH every run, 0 caveats; control 381 at 4262/4259 B,
// +0x14, ins 982/982; body unchanged): on clean 381 HEAD (10), forward-first `dot3f` at all 3 sites `379` (`4262 B`,
// -2 under bar); Block 3 `planar_scale` + `vector3f_add` and direct `long` type index tie `381`; `double
// function_1d24a1` `606` (`4259 B`); free `havok_component_rigid_body_mass_get` `613` (`4259 B`); Block 3
// `vector3f_add_scaled` and `point_offset_along_vector` `623` (`4259 B`); inline `(1 << type) & 1` / `0x1000` (raw,
// typed header, or + forward-first `dot3f`) `667` (`4261 B`); combining only the real pieces (free mass + `double
// function_1d24a1` + inline abs + inline `(1 << type)` + forward-first `dot3f` + Block 3 `vector3f_scale`/`vector3f_add`)
// `698` (`4251 B`). Held match-pursuit leads (`61` untried + `1` repro; held as a patch, NOT kept: bit-1 order,
// one-use owner local, one-caller marker wrapper, and scalar-split `i,j` + pointer-`k` helper parameters): adding inline
// `(1 << type)` on a `long` type local fixes `movzx ecx, byte ptr [edx+ecx*4+3]` (`406 -> 375`); passing `forward.i,j`
// by value with `&forward` by pointer for `.k` across all 3 forward dots and Block 3 scale + `vector3f_add` matches all
// 6 forward ops and hits `14` (`4259/4259 B, +0x756, ins 982/982, al 14, mk 6`; same w/ direct 5-arg second marker or
// `j,i,k` `function_1d24a1`, `22` w/ `i,k,j`) and **10** with 3-stmt `j` then `i` then `k` (`4259/4259 B, +0xc3d,
// ins 982/982, al 10, mk 4`: first 710 and last 213 instructions byte-exact; same `10` w/ non-inline static 4-arg,
// `__cdecl`, or 3-arg marker wrapper, pre-`if` owner, direct `function_b8d30` w/ owner, non-inline `double
// function_1d24a1`, or object-index getter; `33..47` w/ grouped/stepped Block 4 x87 dot or `real` return). Plain
// `vector3f const *` forms (`580..593`), by-value `vector3f` (`808`), and 6-scalar `function_29ffb1`-style pairs
// (`374..501`) lose the `i,j`-right/`k`-left split. Only `+0xc3d` (second marker `ecx` load before `push 1`) and
// `+0xd06` (Block 4 `(i+k)+j` x87 dot) remain on the held `10` lead. Body unchanged at 381.
// M3 lane GB r156 (26 untried compiled fast trials + 2 repros across 3 batches with all 7 matched peers 0xbadc0,
// 0x142eb0, 0x1cf9f0, 0x1d2280, 0x1d2070, 0x1d1e40 and 0x1d1260 MATCH every run, 0 caveats; control 381 at
// 4262/4259 B, +0x14, fr=0x1d4, ins=982/982; body unchanged): dropping `local_75` (`vector3d_from_points3d` directly
// into `local_31`) loses 6 instructions and jumps `381 -> 837` (`4220 B`; + aggregate `local_28` `862`; + real pieces
// and 4-site `owner` `995` or 3-site `dot_product2d`/`planar_scale` `934`; on intermediate base `863`), confirming the
// `local_75` copy is real. A `double` accumulator local in `function_1d24a1` inflates the frame by 8 B (`fr=0x1dc`,
// `648`, `4276 B`, same with inline owner/helper/Block-4 3-stmt probes, `689` with Block-4 expr, `789` reusing loop
// `owner`), whereas single-expression `double` `k,j,i` return keeps `fr=0x1d4` (`225`, `4262 B, 982/982`). On the
// rebuilt match-pursuit `10` lead (`4259/4259 B, +0xc3d, fr=0x1d4, 982/982, al=10`; single-expr `double`
// `function_1d24a1`, 4-arg marker wrapper, 3-stmt `j,i,k` split forward dot): targeting `+0xc3d` with an inner-`if`
// owner local, a file-local component-taking marker wrapper (plain or `__fastcall`), or a named `second_marker` local
// all tie `10`; targeting `+0xd06` with swapped `function_1d24a1(&local_29, &local_63)` or declaring `local_63` ahead
// of `local_29` ties `10`, while a file-local `(i+k)+j` `double` dot helper scores `35` (groups `(i+k)+j` with
// `local_29` still on the left, same with `local_63` declared first) and inline `(real)`-cast Block-4 `double` dots
// score `202`/`216` (`4256 B, 981/982`). Replacing the scalar-split forward helpers on that base with existing
// `dot_product2d`/`planar_scale` (`569`, `4241 B`), `local_24.matrix.rotation.forward` (`580`, `4253 B`), or a 6-use
// `vector3f forward` local (`885`, `4287 B, fr=0x1e0`) loses the `i,j`-right/`k`-left split. Body unchanged at 381.
// M3 lane GC r94 (51 compiled untried fast trials + 1 repro across 3 batches with 0xbadc0, 0x1d2280, 0x1d2070,
// 0x142eb0, 0x1d1e40, 0x1cf9f0, 0x1d1260 and 0x1eb550 all MATCH every run, 0 caveats; control 381 at 4262/4259 B,
// +0x14, fr=0x1d4, ins=982/982; body unchanged): on 381 HEAD, dropping `local_19` ties 381 (`4262 B`), dropping
// `local_15` scores 898 (`4259 B`, snaps `+0xc3d` 2nd marker load to retail's `mov ecx, [esp+0x1e8]; mov ecx, [ecx+8]`
// ahead of `push 1`), copying `local_24.matrix.position` after `local_25` scores 890 (`4304 B, fr=0x1e0`). On the clean
// real-forms base (free `havok_component_rigid_body_mass_get`, `double function_1d24a1`, direct inline abs, plain
// `dot3f`/`vector3f_scale`/`vector3f_add` in Blocks 2 and 3, inline `(1 << type)`): base / dropping `local_19` 672
// (`4259/4259 B, 982/982`, hoists `mov edx, [esp+0x1e8]` at `+0xc3d`), a file-local body-position getter 671 (`4259 B`),
// `forward`/`matrix` pointers 698/696 (`4251/4248 B`), dropping `local_15` 897, position copy 904 (`fr=0x1e0`), all three
// 944. Adding bit-1 order + a file-local 4-arg marker wrapper + a file-local type getter scores 566 (`4259/4259 B,
// +0x22b, ins=981`; natural `vector3f const *` Block-2 forward scale lands on `R,L,L` vs `HEAD` `L,L,R` and retail
// `R,R,L`; same 566 with direct 2nd marker, no type getter, `local_24.matrix.rotation.forward`, dropping `local_19`,
// dropping `local_38`/`local_39`, Block-1 `vector3f_scale`, option bitfields, swapped Block-1 `arg_1`/`dt`, or `hkVector4`
// motion read); adding a 1st-marker owner local 551 (`4256 B`), Block-3 `vector3f_add_scaled` 578, `basis_dot_xzy` 592,
// named Block-2 dots 590, keeping `function_1d24a7` with `dot3f` 590, `forward`/`matrix` pointers 590/576, a file-local
// scalar-magnitude helper 575, a file-local value-returning point difference 574, Block-1 `vector3f_add` 586 (shifts
// Block-2 forward scale to `L,L,L`), direct 5-arg `function_b8d30` at both sites 659 (`4259 B, 982/982`), shared
// `response_fraction` 629, struct-copy `local_28` 655, position copy 865 (`fr=0x1e0`), dropping `local_15` 898 (`+0xc3d`
// verbatim). On the rebuilt held `10` lead (`4259/4259 B, +0xc3d`, held as a patch): direct 2nd marker, named 2nd marker,
// free `havok_component_rigid_body_matrix_get`, dropping `local_19`, separate `function_142eb0`, and declaring `local_63`
// or `local_64` earlier all tie 10; binding a pointer to `local_63` before Block 4's dot ties 10 while flipping `local_63`
// onto the left of `fld`; pairing that pointer with a file-local `(i+k)+j` double dot helper scores 37/33 (`4259 B`,
// exact `(i+k)+j` with `local_63` on the left); binding a pointer to `local_29` scores 172 (`4271 B`); passing
// `local_10->field_1` to `rigid_body_linear_velocity_change` snaps `+0xc3d` verbatim (338 at `4261 B`). Body unchanged at 381.
// M3 lane GB r160 (20 compiled untried clean real-form fast trials across 2 batches with all 8 matched peers 0xbadc0,
// 0x142eb0, 0x1cf9f0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1d1260 and 0x1eb550 MATCH every run, 0 caveats; control 381 at
// 4262/4259 B, +0x14, fr=0x1d4, ins=982/982; body unchanged): on HEAD 381, `dot_product2d_stepwise` in `function_1d24a7`
// scores 379 (`4262 B`, -2 under keep bar); `hkVector4` motion position read, typed `s_havok_object *` for `local_13`,
// replacing `function_1d24a2` with `vector3f_scale` at all 10 sites, replacing `function_1d24a3` with `vector3f_add` at
// all 5 sites, free `havok_component_rigid_body_matrix_get`, `object_header_get` keeping `local_27`, `MAX`/`PIN` macros
// on `local_3` and tail clamps, `signed char local_15`, swapped `arg_1` multiply operand order in Blocks 1/3/4,
// `planar_scale` + `.k` in `function_1d24a7`, and renaming `local_63`/`local_29` all tie 381 (`4262 B`, same code);
// `dot_product2d` + `.k` in Block 3 alone scores 383 (`4261 B`); dropping one-use `local_55` alone or with `local_42`
// hits retail length at 611 (`4259/4259 B`, 981/982 insns, fixing the Block-2 clamp `mulss`); `dot_product2d_stepwise` +
// `.k` in Block 2 velocity and Block 3 scores 624 (`4251 B`); `planar_scale` + `.k` in Block 2 (with `dot3f`,
// `dot_product2d` + `.k`, or `dot_product2d_stepwise` + `.k` across all 3 forward sites) scores 631/632/635
// (`4251/4250/4247 B`); combining clean real forms (free `havok_component_rigid_body_mass_get`, `double function_1d24a1`,
// dropped `local_42`/`local_55`, `object_header_get` `long` type, `dot_product2d` + `.k`, and `planar_scale` + `.k` at
// all 3 forward sites) scores 625 (`4239 B`, still `L,L,R` on `forward` vs retail `R,R,L`). Body unchanged at 381.
// M3 lane GD r100 (39 compiled fast trials across 3 batches checking all 8 matched peers 0xbadc0, 0x142eb0, 0x1cf9f0,
// 0x1d2280, 0x1d2070, 0x1d1e40, 0x1d1260 and 0x1eb550 MATCH every run, 0 caveats; control 381 at 4262/4259 B, +0x14,
// fr=0x1d4, ins=982/982; body unchanged): on HEAD 381 (13): writing `local_24.matrix.forward.i/j/k` directly in Block 2
// velocity and Block 3 scores 326 (`4259/4259 B, +0x14`, Block 3 scale `R,R,R`, NOT kept: writes out existing `dot3f`
// and `vector3f_scale` by hand); a file-local inline tag-block element accessor for `local_11`/`local_12`, a file-local
// value-returning point difference helper for `local_31`, and existing `dot3f_kij` in Block 3 alone all tie 381
// (`4262 B`); reusing one `bool local_20` without `local_19`/`local_21` 391 (`4265 B`); named `arg_0->unknown1a`/
// `unknown1b` 421 (`4272 B`); existing `copy_vector` on the four vector copies 443 (`4260 B`); passing
// `local_10->field_1` to `rigid_body_linear_velocity_change` 594 (`4264 B`); existing `dot3f_kij` at all 3 forward dots
// 602 (`4259 B, +0x198`); `double` `k,j,i` `function_1d24a1` 610 (`4259 B`); `dot_product2d` + `.k` and `planar_scale`
// + `.k` in Block 2 velocity 632 (`4250 B`, Block 3 `L,L,R`); `object_header_get(local_14->object_index)->type` inline
// without `local_26`/`local_27` 667 (`4261 B`); `vector3f_add_scaled` for Block 1/2 residual subtractions 762 (`4245 B`).
// On GC r94's rebuilt clean `vector3f const *` `566` base (repro 566 at `4259 B, +0x22b`; 25 trials): passing
// `local_10->field_1` to `rigid_body_linear_velocity_change` snaps `+0xc3d` ahead of `push 1` at 376 (`4261 B`, NOT
// kept: relies on match-only bit-1 order and a file-local 4-argument marker wrapper); reusing single `bool local_20`,
// inline tag-block element accessors (alone or with single `bool`), `object_header_get`, Block 1 `vector3f_scale`,
// typed model/physics-model tag-block structs, forward-first `dot3f`, and file-local `vector3f const &` helpers all tie
// 566 (`4259 B, +0x22b`, Block 3 `L,L,L`); keeping `real function_1d24a1` 571 (`4259 B`); Block 3 direct multiply-add
// 553 (`4271 B`); `dot_product2d` + `.k` at all 3 forward dots 569 (`4250 B`, Block 3 `L,L,R`; + `planar_scale` + `.k`
// 592 at `4240 B`); Block 1 `vector3f_add` (alone or with all `vector3f_scale`/`vector3f_add`) 586 (`4256 B`); file-
// local `transform4x3f const *` or `s_object_marker const *` forward helpers and an early `&local_24.matrix.forward`
// pointer each 590 (`4253 B`, Block 3 `L,L,L`); Block 1 `vector3f_add_scaled` residual 729 (`4239 B`); a file-local
// inline clamp helper for `local_16` 908 (`4254 B`). Direct `local_24.matrix.forward.i/j/k` across Blocks 2 and 3 gives
// `581` (`4250 B`) with Block 3 scale `R,R,R` (and `582` still `R,R,R` even with `forward.k * local_57` written on the
// left, while K=1..3 diagnostic expressions ahead of Block 2 on the pointer base stay `L,L,L` at `566/561/561`): direct
// fields always rank strictly below `local_57` (`R,R,R`) and pointer/reference dereferences always rank strictly above
// it (`L,L,L`), regardless of written operand order. Body unchanged at 381.
// M3 lane 5 r329 (6 fast trials with all 8 matched peers 0xbadc0, 0x142eb0, 0x1cf9f0, 0x1d2280, 0x1d2070, 0x1d1e40,
// 0x1d1260 and 0x1eb550 MATCH every run; control 381 at 4262/4259 B, +0x14): bits 25/26 and bits 2/1 as mask tests,
// the removal as `remove_at(local_8--)` and either gravity product order (radial clamp, closing up-velocity add) all
// tie 381 (same code); `local_1`'s bit 13 as `!(unknown04 & 0x2000)` 963 (4259 B). The bit-25/26 pair already uses
// retail's homes (+0x83 and +0x100 after the push); retail finishes bit 25 in ECX before bit 26 and loads the
// component argument first, ours shifts bit 26 first and hoists the marker index read. Body unchanged at 381.
// M3 lane 15 r233 (fast; control 381): the rigid-body lookup ahead of the two record bits 383; record bits 2/1 and
// 25/26 tested as `(field_0 & mask) != 0` 381 each (same code); the marker record declared ahead of bits 25/26 381;
// the slot clamp as a copy plus two plain `if`s 910 (4254 B). Body unchanged at 381.
// M3 lane 5 r333 (fast with 0x1d2280, 0x1d2070 and 0x1d1e40 MATCH; control 381). A forced-ranking search's best single
// decision is one register pick (EAX for ECX in the first flag pair) at 376. Lead, held (declaration order, match-only):
// the bit-1 flag declared ahead of the bit-2 flag 367 (the first flag pair's load and copy roles then match retail;
// first real difference moves to the bit-25/26 pair); the bit-26 flag ahead of bit 25 381 (same code), both swaps 367.
// Forms: one `dword options` local for the four record bits 422 (4268 B); bits 25/26 declared right after bits 2/1
// (ahead of the rigid-body lookup) 407 (4261 B), the same with the options local 407, with bit 1 ahead of bit 2 398.
// Body unchanged at 381.
// M3 lane 16 r280 (fast; control 381 at 4262/4259 B, +0x14): Block 1's time-step limit as field times step 381 (same
// code); Block 1's clamp without the one-use difference local (`MIN(local_38, local_36 - local_35)`) 379 (-2, under the
// bar), also without the gravity-step local 379, with the field-first limit 379, the clamp added on the left 381;
// Block 3's dot through dot3f 381 (same code); Block 3's scale through the file's three-row scale helper 623
// (4260 B); Block 2's projected velocity through that helper 381 (same code); Block 1's absolute limit declared ahead
// of its test 388; Block 4's clamp length as field times step 381. Body unchanged at 381.
// M3 lane GB r173 (10 untried compiled fast trials with all 8 matched peers 0xbadc0, 0x142eb0, 0x1cf9f0, 0x1d2280,
// 0x1d2070, 0x1d1e40, 0x1d1260 and 0x1eb550 MATCH every run, 0 caveats; control 381 at 4262/4259 B, +0x14; body
// unchanged): `PIN(local_10->field_1, 0, local_14->rigid_bodies.size)` for `local_16`, `/ 2.0f` for `local_69`/
// `local_70`, explicit `(double)` on both operands in `function_1d24a1`, `local_24.matrix.rotation.forward` at all six
// sites, and `TEST_FIELD_BIT` on all five shifted dword flags all tie 381 (4262 B); Block 4 `vector3f_add_scaled`
// residual 531 (4253 B); `function_1d24a7` `vector3f_add_scaled` 545 (4269 B); `fabsf` on the two `> 0.001f`
// thresholds 789 (4217 B, +0x9); `fabsf` or `(real)fabs` at all four inline abs sites 792 each (4173 B, confirming
// retail uses the inline ternary at all four sites). Body unchanged at 381.
// M3 lane GB r177 (40 untried compiled fast trials across 3 batches with all 8 matched peers 0xbadc0, 0x142eb0,
// 0x1cf9f0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1d1260 and 0x1eb550 MATCH every run, 0 caveats on 0x1d24a0; control 381
// at 4262/4259 B, +0x14, fr=0x1d4; body unchanged): on 381 HEAD (14), `dot3f_kij` in `function_1d24a7` alone or with
// Block 3 379 (4262 B, -2 under keep bar); tail `bit_vector_set` on bit 13, record bits 2/1/25/26 via
// `bit_vector_test`, and Block 4 shared `vector3f_scale` + `vector3f_add` all tie 381 (4262 B); split entry mask
// bits 20 and 14 387 (4261 B); tail `if/else if` clamps 417 (4260 B); Block 3 `vector3f_assign` 549 (4268 B); Block 2
// velocity `dot3f_kij` alone 602 (4259/4259 B, +0x198); `real_point3d_set` on `local_28` 611 (4259/4259 B, shifts
// Block 2/3 dots to retail `(j+i)+k` with `L,L,R` on `forward`); Block 2 velocity `dot_product2d_stepwise` + `.k`
// alone 624 (4251 B); factoring common `vector3d_from_points3d` out of Block 1/2 clamp branches 791 (4180 B);
// `bit_vector_test` on entry bit 13 (alone or with record/tail bits) 941 (4263 B, +0x1). On the clean shared-helper
// base (`double function_1d24a1`, free `havok_component_rigid_body_mass_get`, direct inline abs, inline `(1 << type)`,
// plain `dot3f`/`vector3f_scale`/`vector3f_add`, 14 trials): base, `real_point3d_set` on `local_28`, `hkVector4`
// motion read, forward-first `dot3f` (with or without `real_point3d_set`), and reversed `vector3f_add` all 679
// (4254 B, `disp=R,L,L`, `vel=L,L,L`, `b3=L,L,L`); typed `s_havok_object *` + `real_point3d_set` + `copy_vector` on
// `local_25` 641 (4253 B); manual `local_0` sub in `function_1d24a7` (with or without `real_point3d_set`),
// `basis_dot_xzy`, and `dot3f_kij` all 698 (4251/4248 B, `L,L,L`); struct-copy `local_28` 713 (4242 B); inlining
// `function_1d24a7` directly into Block 2 (12 trials) shifts both Block 2 `forward` projections to `R,L,L` while
// Block 3 stays `L,L,L` at 691 (4254 B, same with `real_point3d_set`, dropped `local_38`/`local_39`, separate
// `local_44`, `rotation.forward`, or Block 3 `dot3f_kij`), 672 at exact 4259/4259 B keeping `function_1d24a3` (with or
// without `function_1d24a2`, dropped `local_38`/`local_39`, separate `local_44`, or `real_point3d_set`), 698 (4251 B)
// with named Block 2 dots, and 696 (4237 B) with `dot_product2d` + `.k` at all 3 forward dots (`d=R,L,R`, `v=R,L,R`,
// `b3=L,L,R`, showing plain `vector3f_scale` inherits `.i/.j` pointer rank vs direct `.k` field rank). Body unchanged
// at 381.
// M3 lane 15 r248 (reduced-image screens with 0xbadc0, 0x142eb0, 0x1cf9f0, 0x1d2280, 0x1d2070, 0x1d1e40, 0x1d1260 and
// 0x1eb550, MATCH each run; control 381 at 4262 B, +0x14). Forms: function_1d24a7's dot through function_1d24a6 379
// (under the bar), its height product first with the planar dot added after 381; Block 3's height scaled ahead of its
// planar scale 383; Block 2's double dot velocity first 381; the tail's half step in a `real` local for both
// conversions 555 (4237 B, first +0x9: retail reads the step global for each). Re-measured on this body: Block 4's
// double dot velocity first 381, the four response updates as a larger-of ternary 381 (same code). Body unchanged at
// 381.
// M3 lane GA r190 (14 untried compiled fast trials with all 8 matched peers 0xbadc0, 0x142eb0, 0x1cf9f0, 0x1d2280,
// 0x1d2070, 0x1d1e40, 0x1d1260 and 0x1eb550 MATCH every run, 0 caveats on 0x1d24a0; control 381 at 4262/4259 B,
// +0x14, fr=0x1d4; body unchanged): on HEAD, passing `function_1d2280` directly into `function_1d24a2` in Blocks 2 and
// 4, unary negation at all four inline abs sites, `vector3f::n[0..2]` in `function_1d24a1`/`a2`/`a3`/`a6`, a typed
// object-header byte type keeping `local_27`, a three-use object-index local across the type lookup and
// `function_def30`/`function_119250`, and hoisting Block 4's `component_time_step() * local_12->field_58` local ahead
// of `local_59`/`local_68` all tie 381 (`4262 B`, same code); `(i+k)+j` and `(j+i)+k` `function_1d24a1` 386/388
// (`4265 B`); `vector3f::n[0..2]` across `function_1d24a7` and Block 3 596 (`4278 B`); passing `function_1d2280`
// directly into Block 3 `vector3f_add_scaled` or `vector3f_scale` 623 each (`4259`/`4260 B`); on the clean
// shared-helper base, Block 3 direct `vector3f_add_scaled` 690 (`4247 B`) and with `transform4x3f const *` forward
// helpers 698 (`4251 B`); a file-local value-returning point-difference helper in Block 1 and `function_1d24a7` 755
// (`4358 B, +0x9`). Body unchanged at 381.
// M3 lane GA r194 (9 untried compiled fast trials + 1 re-measure with all 8 matched peers 0xbadc0, 0x142eb0, 0x1cf9f0,
// 0x1d2280, 0x1d2070, 0x1d1e40, 0x1d1260 and 0x1eb550 MATCH every run, 0 caveats on 0x1d24a0; control 381 at
// 4262/4259 B, +0x14, fr=0x1d4; body unchanged): a file-local `double` `(i+k)+j` dot helper on Block 4 only scores 379
// (`4262 B`, -2 under keep bar and one-caller helper, NOT kept); `(dword)local_26[3]` shift cast, dropping `projection`
// in `function_1d24a7` (vector-first or scalar-first), `function_1d24a6` in Block 2 velocity, and `function_1d24a2` in
// both `function_1d24a7` and Block 2 velocity (and Block 2 velocity alone, re-measured) all tie 381 (`4262 B`); inline
// `(real)`-cast Block 4 `double` `(i+k)+j` dot 545 (`4262 B`); direct Block 2 velocity projection-subtract without
// `vector3f_scale` 593 (`4247 B`); dropping both one-use `local_39` and `local_55` 611 (`4259/4259 B`). Body unchanged
// at 381.
// M3 lane 13 r258 (fast screens, the eight matched peers above MATCH at the kept form; control 381 at 4262/4259 B).
// Kept, 159 at 4260 B: the double dot helper returning its double, the four mass reads through the shared
// havok_component_rigid_body_mass_get, and Block 3's scale through the shared vector3f_assign. The three gain only
// together: Block 3's form alone 549, with the double dot 493, with the mass getter 513, the last two without Block 3's
// form 614 (4254 B). Reading of the operand ranks: a component that the body names directly is numbered early, one that
// is only read through a helper's pointer is numbered late, and retail needs forward.i and forward.j early and
// forward.k late. Naming all three (the kept form) fixes the first two; no real form found names only two.
// On main's body with the pair above and Block 3 left as it was: with vector3f_add 614, through vector3f_scale and
// vector3f_add 626, through vector3f_add_scaled 629, its dot as dot_product2d plus the height product 618.
// On 159: the displacement dot through dot3f or function_1d24a6 159, Block 3's dot arguments swapped 159, the one-use
// absolute-value locals dropped (either or both) 159, the type mask through object_header_get 159 (one long mask, a
// header pointer with a mask, or the getter called for each test), one header pointer with a shift for each test 646,
// one long type with a shift for each test 510 (4259 B; the slot pointer and the component trade ESI and EDI),
// real_point3d_set for the position copy 161, vector3d_from_points3d for the displacement 164, vector3f_assign in
// both forward projections with a named axis speed 555 (4245 B, fewer aligned rows). NOT kept (match-only): the bit-1
// flag declared first 145; the slot's index read again at the velocity change 448, with the long type 324, with both 312.
// Left on a diagnostic form that scores 10: the second marker call loads the object index ahead of its count in retail,
// and Block 4's dot adds i, then k, then j.
// F667. Only the first function_b8d30 tests AX and calls function_ba160 on a miss. Matched callers with both
// calls get the matrix first. All pass the flag explicitly. No shared fallback or default shown.
// Both zero vectors through copy_vector 164, also reading one long header type for both shifts 438 (movzx
// but swaps ESI and EDI), memcpy 159. Count != 1 scores 136, NOT kept: cmp ax,1 for test ax,ax, same fallback
// and copy. Count <= 0 scores 160. Skipping the angular update with continue 159.
// Final angular sum through vector3f_assign 156 (axis first, i,j,k, under the bar), with basis_dot_xzy 181
// (x87 i,k,j but the first add precedes push ecx), with i,k,j in the shared double dot 160 (still i,j,k).
// Both axis scales through vector3f_assign 161, direct transverse spin 178. Subtracting scaled components
// in vector3f_assign for the forward velocity 607, also displacement 623, second in-plane subtraction alone
// 531, both radial subtractions 354, all four velocity residuals and displacement 680. The forward products
// still flip all three sides together. Block 3 sum in vector3f_assign 586, aggregate scale initializer 445.
// M3 lane 13 r260 (reduced-image screens; the eight matched peers MATCH in every run that listed them; control 159 at
// 4260 B). Best real-looking pair, 118 at 4261 B, NOT kept because it needs a wrapper that only drops an argument:
// both marker reads through one file-local inline that leaves out the flag function_b8d30 takes last, and the
// object's type in one long tested by a shift for each mask, in place of a pointer local and a mask local. The inline
// alone 147, the type alone 510 (r258). With the inline the arguments of the fallback after the first marker call
// and the zero vector's copy become retail's instruction for instruction, so look for what else gives them.
// On 159: Block 4's dot through basis_dot_xzy 184, Block 2's velocity projection alone through
// vector3f_assign with a named speed 555 (4245 B). On 118: Block 4's dot through dot3f, through function_1d24a6 or
// with the velocity first 118 each, Block 3's dot through dot3f 118, both one-use absolute-value locals dropped 118;
// the object index in a local for the first marker call and its fallback 889 (4251 B), Block 4's last sum as a
// difference 287 (4241 B) or through vector3f_add_scaled 287; the position copy through real_point3d_set 120,
// function_1d24a7's offset through vector3d_from_points3d 118, both 120; the displacement without its copy 826 (4219
// B, +0x9); Block 3's sum through vector3f_add 118; function_1d24a7's dot with the height product written first 119,
// NOT kept (an order picked by score), though 65 aligned rows differ there against 80. NOT kept (match-only order):
// the bit-1 flag declared first 104; on that Block 4's dot through basis_dot_xzy 129, through dot3f_kij 130,
// function_1d24a7's dot through dot3f 104 or its scale through function_1d24a2 104, Block 3's scale through
// planar_scale 569 (4255 B), through vector3f_scale 590 (4253 B), also with dot3f and vector3f_add 590. On the 590
// form a diagnostic sweep of 0 to 7 unused locals by 0 to 3 extra expression nodes ahead of the projections (32
// builds, 576 to 590) moves none of forward's operands, so r258's reading stands: forward.i and forward.j are named
// by the body and forward.k only through a pointer.
// @retail 0x1d24a0
void __stdcall function_1d24a0(s_havok_component *arg_0, float arg_1)
{
 if (!(arg_0->unknown04 & 0x104000)) return;
 bool local_0 = !(fabsf(arg_1) < 0.0001f);
 bool local_1 = local_0 && !(bool)((arg_0->unknown04 >> 13) & 1);
 bool local_2 = false;
 real local_3 = 0.0f;
 if (arg_0->unknown94 && local_0)
 {
  byte *local_4 = (byte *)havok_object_get(arg_0->object_index);
  const s_object_definition *definition = (const s_object_definition *)g_4e3b44[*(long *)local_4 & 0xffff].bytes;
  byte *local_6 = g_4e3b44[definition->model.tag_index & 0xffff].bytes;
  byte *local_7 = g_4e3b44[*(long *)(local_6 + 0x24) & 0xffff].bytes;
  for (long local_8 = 0; local_8 < arg_0->unknown94->size; ++local_8)
  {
   s_1d24a0 *local_10 = &((s_1d24a0 *)arg_0->unknown94->data)[local_8];
   byte *local_11 = *(byte **)(local_7 + 0x44) + local_10->field_0 * 12;
   s_1d24a1 *local_12 = &(*(s_1d24a1 **)(local_7 + 0x2c))[*(short *)(local_11 + 8)];
   byte *local_13 = local_10->field_4 != NONE ? (byte *)function_badc0(local_10->field_4, (dword)-1) : NULL;
   if (local_10->field_4 != NONE && local_13 && *(long *)(local_13 + 0xb4) != NONE)
   {
    s_havok_component *local_14 = havok_component_get(*(long *)(local_13 + 0xb4));
    long local_16 = local_10->field_1 < 0 ? 0 : local_10->field_1 > local_14->rigid_bodies.size ? local_14->rigid_bodies.size : local_10->field_1;
    if (local_16 == local_10->field_1)
    {
     bool local_17 = (bool)((local_12->field_0 >> 2) & 1);
     bool local_18 = (bool)((local_12->field_0 >> 1) & 1);
     hkRigidBody *local_19 = havok_component_rigid_body_get(local_10->field_3, arg_0);
     bool local_20 = (!local_19->m_fixed && local_19->body_is_simulating().m_bool) || local_1;
     bool local_21 = havok_component_rigid_body_get(local_10->field_1, local_14)->body_is_simulating().m_bool || local_20;
     bool local_22 = (bool)((local_12->field_0 >> 25) & 1);
     bool local_23 = (bool)((local_12->field_0 >> 26) & 1);
     s_object_marker local_24;
     if (!function_b8d30(arg_0->object_index, local_12->field_8, &local_24, 1, false))
      function_ba160(arg_0->object_index, &local_24.matrix);
     if (!local_21) continue;
     vector3f local_25 = *g_4687a4;
     real response_fraction;
     byte *local_26 = g_4e0300->data + (local_14->object_index & 0xffff) * 12;
     dword local_27 = 1 << local_26[3];
     if (local_27 & 1) function_def30(local_14->object_index);
     else if (local_27 & 0x1000) function_119250(local_14->object_index);
     long local_15 = local_10->field_1;
     point3f const *local_76 = (point3f const *)((byte *)havok_component_rigid_body_get(local_15, local_14)->m_motion + 0x70);
     point3f local_28;
     local_28.x = local_76->x;
     local_28.y = local_76->y;
     local_28.z = local_76->z;
     vector3f local_29;
     vector3f local_30;
     havok_component_rigid_body_angular_velocity_get(local_14, local_15, &local_29);
     havok_component_rigid_body_linear_velocity_get(local_14, local_15, &local_30);
     if (local_12->field_20 != 0.0f && local_12->field_24 != 0.0f)
     {
      vector3f local_75;
      vector3d_from_points3d(&local_28, &local_24.matrix.position, &local_75);
      vector3f local_31 = local_75;
      real local_32 = function_30bf0(&local_31);
      if (local_32 == 0.0f) local_31 = *g_4687b0;
      real local_33 = function_1d24a1(&local_31, &local_30);
      real local_34;
      real local_35 = function_1d2280(true, local_18, havok_component_rigid_body_mass_get(local_15, local_14),
       local_32, arg_1 * local_12->field_20, local_33, local_12->field_24, local_12->field_1c,
       local_12->field_18, local_22, &local_34);
      real local_36 = component_time_step() * local_12->field_20;
      vector3f local_37;
      function_1d24a2(&local_31, local_35, &local_37);
      if (!local_17 && local_36 > local_35)
      {
       real local_38 = physics_gravity_get() * component_time_step();
       real local_39 = local_36 - local_35;
       local_37.k += MIN(local_38, local_39);
      }
      if (local_32 - local_12->field_1c >= 0.0f)
      {
       vector3f local_40;
       function_1d24a2(&local_31, local_33, &local_40);
       vector3d_from_points3d((point3f const *)&local_40, (point3f const *)&local_30, &local_40);
       real local_41 = magnitude3d(&local_40);
       if ((local_41 >= 0.0f ? local_41 : 0.0f-local_41) > 0.001f)
       {
        if (local_41 > local_36)
        {
         real local_42 = local_36 >= 0.0f ? local_36 : 0.0f-local_36;
         function_1d24a2(&local_40, 1.0f - (local_41-local_42)/local_41, &local_40);
         vector3d_from_points3d((point3f const *)&local_40, (point3f const *)&local_37, &local_37);
        }
        else
         vector3d_from_points3d((point3f const *)&local_40, (point3f const *)&local_37, &local_37);
       }
       if (!(local_3 > local_34)) local_3 = local_34;
       local_2 = true;
      }
      function_1d24a3(&local_25, &local_37);
     }
     if (local_12->field_28 != 0.0f && local_12->field_2c != 0.0f)
     {
      vector3f local_43;
      real local_46 = function_1d24a7(&local_24.matrix.position, &local_28, &local_24.matrix.forward, &local_43);
      if (local_46 != 0.0f)
      {
       real local_47 = function_1d24a1(&local_43, &local_30);
       real local_49 = function_1d2280(true, local_18, havok_component_rigid_body_mass_get(local_15, local_14),
        local_46, local_12->field_28 * arg_1, local_47, local_12->field_2c, local_12->field_1c,
        local_12->field_18, local_22, &response_fraction);
       vector3f local_50;
       function_1d24a2(&local_43, local_49, &local_50);
       if (local_46 - local_12->field_1c >= 0.0f)
       {
        vector3f local_52;
        vector3f_scale(&local_24.matrix.forward, dot3f(&local_30, &local_24.matrix.forward), &local_52);
        vector3d_from_points3d((point3f const *)&local_52, (point3f const *)&local_30, &local_52);
        vector3f local_53;
        function_1d24a2(&local_43, local_47, &local_53);
        vector3d_from_points3d((point3f const *)&local_53, (point3f const *)&local_52, &local_52);
        real local_54 = magnitude3d(&local_52);
        if ((local_54 >= 0.0f ? local_54 : 0.0f-local_54) > 0.001f)
        {
         if (local_54 > local_12->field_28 * component_time_step())
         {
          real local_55 = local_12->field_28 >= 0.0f ? local_12->field_28 : 0.0f-local_12->field_28;
          function_1d24a2(&local_52, 1.0f-(local_54-local_55*component_time_step())/local_54, &local_52);
          vector3d_from_points3d((point3f const *)&local_52, (point3f const *)&local_50, &local_50);
         }
         else
          vector3d_from_points3d((point3f const *)&local_52, (point3f const *)&local_50, &local_50);
        }
        if (!(local_3 > response_fraction)) local_3 = response_fraction;
        local_2 = true;
       }
       function_1d24a3(&local_25, &local_50);
      }
     }
     if (local_12->field_30 != 0.0f && local_12->field_34 != 0.0f)
     {
      real local_56;
      real local_57 = function_1d2280(true, local_18, havok_component_rigid_body_mass_get(local_15, local_14),
       10000.0f, local_12->field_30 * arg_1, function_1d24a6(&local_30, &local_24.matrix.forward),
       local_12->field_34, local_12->field_1c, local_12->field_18, local_22, &local_56);
      vector3f local_58;
      vector3f_assign(&local_58, local_24.matrix.forward.i * local_57, local_24.matrix.forward.j * local_57,
       local_24.matrix.forward.k * local_57);
      function_1d24a3(&local_25, &local_58);
      if (!(local_3 > local_56)) local_3 = local_56;
      local_2 = true;
     }
     if (local_17) local_25.k += component_time_step() * physics_gravity_get();
     local_14->rigid_body_linear_velocity_change(local_15, &local_25);
     if (!TEST_FIELD_BIT(local_14->flag1))
     {
      if (local_12->field_c != 0x7000001)
       function_b8d30(arg_0->object_index, local_12->field_c, &local_24, 1, false);
      vector3f local_59 = *g_4687a4;
      if (local_12->field_58 != 0.0f && local_12->field_5c != 0.0f)
      {
       real angular_fraction;
       transform4x3f local_60;
       local_14->rigid_body_matrix_get(local_10->field_1, &local_60);
       function_142b80(&local_60.rotation, &local_60.rotation);
       matrix3x3 local_61;
       quaternionf local_62;
       function_141f60(function_142eb0(&local_24.matrix.rotation, &local_60.rotation, &local_61), &local_62);
       vector3f local_63;
       real local_64;
       function_11d790(&local_62, &local_64, &local_63);
       real local_65 = function_1d24a1(&local_63, &local_29);
       real local_67 = function_1d2280(true, local_18, havok_component_rigid_body_mass_get(local_10->field_1, local_14),
        local_64, local_12->field_58 * arg_1, local_65, local_12->field_5c, 0.0f,
        local_12->field_54, local_23, &angular_fraction);
       function_1d24a2(&local_63, local_67, &local_59);
       vector3f local_68;
       function_1d24a2(&local_63, local_65, &local_68);
       vector3d_from_points3d((point3f const *)&local_68, (point3f const *)&local_29, &local_68);
       function_a75d0(&local_68, component_time_step() * local_12->field_58);
       function_1d24a2(&local_68, -1.0f, &local_68);
       function_1d24a3(&local_59, &local_68);
       if (!(local_3 > angular_fraction)) local_3 = angular_fraction;
       local_2 = true;
      }
      function_1d24a3(&local_29, &local_59);
      havok_component_rigid_body_angular_velocity_set(local_10->field_1, local_14, &local_29);
     }
     continue;
    }
   }
   arg_0->unknown94->remove_at(local_8);
   --local_8;
  }
 }
 if (arg_0->unknown94 && !arg_0->unknown94->size)
 {
  delete arg_0->unknown94;
  arg_0->unknown94 = NULL;
 }
 long local_69 = function_1d24a5((real)g_510c54->field_2_3 * 0.5f);
 long local_70 = function_1d24a5((real)g_510c54->field_2_3 * 0.5f);
 long local_71 = ((byte *)arg_0)[0x1a];
 long local_72 = ((byte *)arg_0)[0x1b];
 if (local_2)
 {
  real local_73 = local_3 < 0.0f ? 0.0f : local_3 > 1.0f ? 1.0f : local_3;
  long local_74 = (long)(local_73 * 255.0f);
  if (local_74 != local_72)
  {
   if (local_74 > local_72) local_72 = MIN(local_72 + local_70, local_74);
   else local_72 = MIN(local_72 - local_70, local_74);
  }
  local_71 += local_69;
 }
 else
 {
  local_71 -= local_69;
  local_72 -= local_70;
 }
 ((byte *)arg_0)[0x1a] = (byte)(local_71 < 0 ? 0 : local_71 > 255 ? 255 : local_71);
 ((byte *)arg_0)[0x1b] = (byte)(local_72 < 0 ? 0 : local_72 > 255 ? 255 : local_72);
 if (local_0) arg_0->unknown04 |= 0x2000;
 else arg_0->unknown04 &= ~0x2000;
}
