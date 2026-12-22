#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "unknown_11cb00.h"
#include "camera_storage.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "matrix_transform.h"
#include "floor_to_long.h"
#include "effects.h"
#include "sound_sources.h"
#include <float.h>
#include <math.h>
// @flags /O2 /arch:SSE /Gr

struct s_slot_entry_list;
struct s_bsp3d;
extern s_slot_entry_list *g_4e0340;
bool g_46dd50 = true;

struct s_184440
{
    short field_0;
    word field_2;
    byte field_4;
    byte field_5;
    short field_6;
};
struct s_184441
{
    word field_0[2];
    word field_4[2];
    short field_8[2];
};
struct s_184442
{
    byte field_0[0xc];
    plane3f *field_c;
    byte field_10[0x28 - 0x10];
    long field_28;
    s_184440 *field_2c;
    long field_30;
    s_184441 *field_34;
    long field_38;
    byte *field_3c;
};
struct s_184443
{
    transform4x3f field_0;
    short field_34;
    byte field_36[0x58 - 0x36];
};
struct s_184444
{
    byte field_0[0x70];
    s_184442 field_70;
    byte field_b0[0xc8 - 0xb0];
};
struct s_184445
{
    byte field_0[8];
    short field_8;
    byte field_a[0x14 - 0xa];
};
struct s_184446
{
    byte field_0[0x10];
    s_184445 *field_10;
    byte field_14[0x13c - 0x14];
    s_184444 *field_13c;
    long field_140;
    s_184443 *field_144;
};
struct s_184447
{
    byte field_0[0x34];
    long field_34;
    byte field_38[0xb4 - 0x38];
};
struct s_184448
{
    byte field_0[0x150];
    long field_150;
    s_184447 *field_154;
};
struct s_184449
{
    byte field_0[0x10];
    long field_10;
    long field_14;
    s_effect_particle_system_definition *field_18;
    real field_1c;
};
struct s_18444a
{
    long field_0;
    byte field_4[0x1c - 4];
    s_location field_1c;
    byte field_24[0x30 - 0x24];
    point3f field_30;
    vector3f field_3c;
};
struct s_18444b
{
    real field_0;
    real field_4;
    real field_8;
    real field_c;
    real field_10;
    real field_14;
};

plane3f *bsp3d_get_plane(s_bsp3d const *bsp, long plane_index, plane3f *plane);
long function_48e70(real arg_0);
long function_173fd0(s_effect_particle_system_definition *arg_0, long arg_1, long arg_2, short arg_3, long arg_4);
void __stdcall function_175430(s_particle_system_datum *arg_0, point3f const *arg_1, vector3f const *arg_2);
dword vector3d_compress(vector3f const *arg_0);
long function_1895f0(s_sound_position const *arg_0, real arg_1, long arg_2);
bool function_23a220(point2f const *arg_0, short volatile arg_1, point2f const *arg_2, real arg_3);

class c_particle_interface;
class c_particle_model_interface;
extern c_particle_interface g_479868;
extern c_particle_model_interface g_479874;

__forceinline real function_184443(real arg_0, real arg_1, real arg_2)
{
    return arg_0 < arg_1 ? arg_1 : (arg_0 > arg_2 ? arg_2 : arg_0);
}

__forceinline void function_184445(transform4x3f const *arg_0, point3f *arg_1)
{
    point3f local_0;
    real_point3d_set(&local_0, arg_1->x, arg_1->y, arg_1->z);
    if (arg_0->scale != 1.0f)
    {
        local_0.x *= arg_0->scale;
        local_0.y *= arg_0->scale;
        local_0.z *= arg_0->scale;
    }
    arg_1->x = arg_0->up.i * local_0.z + arg_0->left.i * local_0.y + arg_0->forward.i * local_0.x + arg_0->position.x;
    arg_1->y = arg_0->up.j * local_0.z + arg_0->left.j * local_0.y + arg_0->forward.j * local_0.x + arg_0->position.y;
    arg_1->z = arg_0->up.k * local_0.z + arg_0->left.k * local_0.y + arg_0->forward.k * local_0.x + arg_0->position.z;
}

__forceinline bool function_184448(long arg_0)
{
    c_type_4e7709 *handler = NULL;
    switch (*(dword *)((byte *)g_4e3b44 + (short)arg_0 * 0x10))
    {
    case 0x5052544d:
        handler = (c_type_4e7709 *)&g_479874;
        break;
    case 0x70727433:
        handler = (c_type_4e7709 *)&g_479868;
        break;
    default:
        return false;
    }
    handler->initialize(arg_0);
    return true;
}

// score 471 (was 973): From-scratch rewrite using existing shared helpers (bsp3d_get_plane, matrix_transform_vector,
// dot3f, plane_distance_to_point, normalize3d, cross3f, point_offset_along_vector, vector3f_add_scaled,
// function_259d0), real types (box3f, box2f, plane3f, short_rectangle2d, point2f), direct g_440b94 with bool
// faces_forward, long edge/vertex indices, bool edge side, do/while worklist and switch in function_184448 (4593/4590 B,
// 994/994 insns, frame 0x11cc, first +0x23 exit-branch displacement; first code difference +0x4e instance/geometry
// order in non-NONE arm, folded surface lea, then 0.0f in XMM0 for XMM2 and six pow reloads).
// Earlier 973 (was 1014): real_point3d_set for the input of function_184445 restores the 0x11cc frame. The three
// vertex coordinates reach XMM registers before the scale branch as at 0x184889. First difference +0x1d, start
// surface in ESI for EDI, instance at +0x7c for +0x98. The plane normal still goes through memory. 4594/4590 B.
// Earlier 1014 (was 965; 965 until lane 13 r223, when `inline` on 0x48e70's definition matched 0x48ee0 and brought retail's reloads after each 0x48e70 call here, 4623 B against 4590): m3 lane 11 r158 unchanged (its line just above the marker); the frame is 0x11d4 against retail's 0x11cc, so every later slot sits at another offset;
// the head's registers differ (retail: base in EDX, local_6 in ECX, arg_3 in EDI; ours: base in ECX, local_6 in
// EBX, arg_3 in ESI) and the record and surface pointers' stack homes are exchanged.
// MiniMax D (11-20): no new form, no lower score (965): the frame is still 0x11d4 against retail's 0x11cc, so every later slot sits
// at another offset, and the head's registers differ (retail: base in EDX, local_6 in ECX, arg_3 in EDI); the 0x48e70 call sets
// the rest and its definition is in another machine's file: BLOCKED-BY 0x48e70.
// M3 lane 15 r124 (H2M_FAST with the callers 0x9cca0/0x184060, both MATCH each run; control 965): the start face
// parameter read through its address for the group read 965 (same code); the surface list declared ahead of the record
// pointer 965 (same code); the record pointer read through a const reference at its two tests and calls 984 (4573 B);
// the cached axis locals typed `long` 982 (4605 B); the surface list read through a const reference at every use 965
// (4573 B, other code, the head unchanged). Body unchanged.
// MiniMax A (11-20): no new form, no lower score (965); the frame is still 0x11d4 against retail's 0x11cc, so the worklist array and every later slot sit at another offset, and retail carries the start surface in edi where this build carries it in esi; the 0x48e70 call sets the rest (BLOCKED-BY, its definition is in another machine's file).
// Earlier score line: 965 (was 965): the frame is 0x11d4 against retail's 0x11cc (the two cached axis shorts), the head's registers and the
// record and surface pointers' homes differ (retail keeps both in memory); earlier rounds below, this round's at the end.
// MiniMax H (11-18): no new form, no lower score (965): the frame is still 0x11d4 against retail's 0x11cc, and the
// record and surface records still sit in each other's stack homes where retail keeps the record pointer at +0x98 and
// the surface list at +0xe0/+0xe4 from the start; dropping the two cached axis indices gives retail's frame and
// retail's length but scores 976, because the first difference moves later and the homes stay different; the 0x48e70
// call, whose body is in another machine's file, still decides the register rotation.
// MiniMax H (11-18): no new form, no lower score (965): the first difference is still the frame (ours 0x11d4,
// retail 0x11cc) and the record pointer's home (ours at +0x64, retail at +0x98 with the slot zeroed at the start),
// with the surface record in edi where retail keeps it in esi; the two cached axis shorts are what the eight bytes
// are made of, and reading them from g_440b94 at their use gives retail's frame and length but scores 976, so the
// body stands: BLOCKED-BY 0x48e70, whose body is in another file.
// MiniMax E (11-11): no new form, no lower score (965); the frame is 0x11d4 against retail's 0x11cc and the two
// cached short axis locals are what costs the eight bytes - the form that drops them matches retail's frame and
// length but scores 976 because the first difference moves earlier, so the 965 body stays.
// MiniMax I (11-10): no new form, no lower score (965); the first difference is still the frame size (ours
// 0x11d4 against retail's 0x11cc) together with the scene and surface records sitting in each other's stack
// homes, and that rotation depends on 0x48e70 in another lane's file.
// MiniMax G (11-11): no new form, no lower score (965): the first difference is at +0x7 - ours loads 0x11d4 where retail loads 0x11cc and keeps the argument in esi where retail moves it into edi; the body length agrees (4590 bytes both).
// MiniMax A (11-13): no new form, no lower score (965); the frame is still 0x11d4 against retail's 0x11cc —
// the two cached short axis locals cost those eight bytes — and the definition and surface records still sit
// in each other's stack homes.
// MiniMax B (11-14): no new form, no lower score (965); the gap opens in the first block, where retail loads the base pointer into
// EDI and keeps the computed offset in EAX while ours uses ESI and EBX, and retail clears the frame dword with a single store
// where ours zeroes a register first; the extent is retail's 4590 bytes, so only the block layout differs.
// MiniMax S (11-14): no new form, no lower score (965): the two type changes that give retail's frame and
// length were measured last round at 976, above the score here, so they were not taken again; the body was
// re-measured after the comment edits and did not move.
// MiniMax I (11-17): no new form, no lower score (965): the frame is still 0x11d4 against retail's 0x11cc, and the
// two type changes retail's bytes show (the axis values reloaded from g_440b94 and the full-width vertex counters)
// were measured at 976 last round, above the score here, so they were not taken again; the length is retail's 4590
// bytes, so only the block layout and the stack homes differ.
// Earlier 965 (was 977): the frame is 0x11d4 versus retail 0x11cc, and the scene and surface homes differ.
// A statement walk found no behaviour difference. Every condition, field,
// callee and argument order agrees. Not kept, since together they score 976: two type changes retail's bytes show (1) no cached axis locals - retail
// reloads g_440b94[idx][0/1] in the cell loop (0x185171/0x185178) and keeps the pre-scaled offsets only as loop-invariants in
// the vertex loop (0x1847e2); (2) full-width vertex counters (retail's count at [esp+0xb8] is a dword, pushed whole at
// 0x185241, with pointer-stepped vertex stores at 0x18497a). Together they give frame 0x11cc and 4590 bytes as retail (the
// 0x11d4 excess of the older rounds below came from the cached short axes), but score 976 because the first
// difference moves from +0x7 to +0x10 and every later stack home still differs. The code here keeps the short axes. Still open: retail keeps the record/surface
// pointers at [esp+0x98]/[esp+0xe0]/[esp+0xe4] from the start; retail tests the plane flag as movsx + `test dh,dh` (ours
// zero-extends); retail's point/plane transforms read scalars (no vector copy); retail stores the four cell bounds as words
// at +0x3c..+0x42. On the 976 form (opcode-normalized similarity vs retail, base 0.724 -> 0.741): bool local_29 (retail's
// sete/test al at 0x184834) 1001; face bounds at the top of the iteration 997; both 993; plus plane transform on scalars
// 967 (4567 bytes, frame 0x11c4); plus point scalars too 1007 (frame 0x11bc); point scalars alone 1028; test as `< 0` 1003;
// long loop counters for the cells 993; cell bounds as a short rectangle 984/994; surface lookup as one && test 976;
// record/list declarations swapped 976.
// MiniMax S (11-10): no new form, no lower score (965); the frame is 0x11d4 against retail's 0x11cc, the definition and listener records sit in different stack slots and the falloff and bounds values are kept in separate homes.
// MiniMax B (11-04): no new form, no lower score.
// Earlier (965, was 977): the same frame and homes.
// Round 419: scene field observations 983; effect record reference 977; scene field observations/effect
// record reference 983; surface record reference 977; scene field observations/surface record reference
// 983; effect record reference/surface record reference 977; scene field observations/effect record
// reference/surface record reference 983; scene field observations/effect record reference/surface record
// reference/material record reference 989. Frame 0x11d4 versus 0x11cc and scene/surface geometry homes
// remain. Original body restored.
// frame 0x11d4 versus 0x11cc; initial surface and
// geometry/transform homes differ. Complete scalar normalization capture
// scored 989; common length result 999 recovers 0x11cc. Native copies
// scored 1097/1070. Full-width low endpoints 976 (one-point gain rejected);
// high/both 1009; row combinations 1020/1004/1035; selectors 1038/1017.
// Scalar-capture/endpoint combinations scored 992/1005/979/1014.
// Existing in-place point/plane transforms with complete scalar input capture: point 1045,
// plane 1024, both 1093; point scalar capture/native publication 984; plane 979; both 989;
// point staged/plane direct 1027, point direct/plane staged 1028. All original helpers restored;
// frame excess and initial surface/geometry homes remain.
// Plane scalar capture alone recovers frame 0x11cc at 1024 (4538 bytes, first +0x1d);
// staged point publication with that capture 1027. Both remain rejected.
// Round 315: Existing projection-point setter/sample displacement additions/velocity additions in
// seven subsets 989/976/983/990/1001/985/1001; full graph with sound-origin setter 996. The one-count
// gain is rejected. Original helpers, snapshots, arithmetic trees and complete 4590-byte body
// restored; frame 0x11d4 versus 0x11cc remains.
// Round 447: Native short worklist count/cursor and existing shared group lookup, seven subsets; shared lookup with full-width edge pair
// 982/981/982/990/981/984/981/990. Frame 0x11d4 versus 0x11cc and initial surface/geometry homes remain.
// Original executable source and all trial helper/interface changes restored.
// Round 245: complete double product/squared-sum/square-root intermediate ownership,
// seven subsets 989/977/989/989/977/989/977; full graph with single result 981.
// Original two-use normalizer and complete body restored; frame excess remains.
// Round 464: projected bounds initialized after both projection origins 965 (kept, plain);
// per-face 3D/2D/both polygon arrays 977/977/977; each with late projected bounds 965;
// all with world bounds declared at initialization 965. Keep only the later projected
// bounds initialization. Frame 0x11d4 versus 0x11cc and initial geometry homes remain.
// Round 50 (lane 1, fast): arg_0 test as `!= NONE` with the record arm first 986; NULL record set
// before the surface pointer 965; worklist entry stored before its count 965; both 965; the record
// and worklist-count locals renamed to sort first/last 965 each with every stack home unchanged.
// Round 144 (lane 4, fast): retail keeps the transform pointer only in its stack home (+0x98) and the surface
// list in ECX, loads the block count into a register before the index compare (as the compile-only build
// does) and initializes the projected bounds at the top of each face iteration. Defaults then `if (arg_0 !=
// NONE)` override 978 (4573 bytes); the bounds lookup as one `&&` test 962 (three-point gain rejected); the
// non-NONE arm first 986; NULL stored before the default list 965; a short surface group 967 (4573 bytes).
// Round 13 (lane 17): the plane transform reading the three normal components into scalars (no vector copy) 978 at
// 4557 bytes (frame 0x11cc as retail; the transform's products and adds then follow retail's sequence, one spill
// slot apart); the per-face bounds initialized at the top of the face loop (retail stores them there) 977; both 1024
// (4538 bytes); the existing normalize3d for both normalizations 1002 (4542 bytes); the two vector copies before
// the plane-distance dots dropped (the dots on the originals) 1062 (4477 bytes). Original helpers and body restored.
// Round 49 (lane 10, fast): the surface lookup as one `&&` test with the table pointer declared before it 962
// (three-point gain, not kept); on it: the per-face bounds initialized at the top of the face loop 974; the plane
// transform reading the normal into scalars (i, j, k) 975 (4557 bytes, frame 0x11cc as retail), captured k, j, i
// 996 (4541), j, k, i 975 (4557); scalars plus face-top bounds 1021 (4538). Body restored.
// Round 484: native packed plane index/orientation and Boolean edge-side, subsets
// index/flag/side/index+flag/index+side/flag+side/all/signed flag
// 965/982/981/982/981/982/982/964. Last form 4602 bytes (retail 4590), one-point gain
// rejected. Eight-byte record asserted in each typed form;
// frame excess remains. Original surface declaration and complete body restored.
// Round 487: actual matrix-pointer lifetime 974; full-width bounded polygon count 1021; both 1035;
// native projected box2f 965; box2f/matrix pointer 974; box2f/count 1021; all three 1035; all three with
// native world box3f initialized at its first store 1053. All eight forms restored; frame 0x11d4 versus
// 0x11cc and initial surface/transform homes remain.
// Round 49 (lane 10, fast): the surface lookup as one `&&` test with the table pointer declared before it 962
// (three-point gain, not kept); on it: the per-face bounds initialized at the top of the face loop 974; the plane
// transform reading the normal into scalars (i, j, k) 975 (4557 bytes, frame 0x11cc as retail), captured k, j, i
// 996 (4541), j, k, i 975 (4557); scalars plus face-top bounds 1021 (4538). Body restored.
// Round 245: repeated request position/direction/location snapshots, seven subsets:
// 1025/1005/1100/992/1076/1056/1124; all three acquired after admission 1112.
// Location captures raise caller 0x9cca0 from 9 to 12; all eight regress.
// workspaces, transforms, random sequence and complete executable source; frame/homes remain.
// DH round 268: complete dot-input vector/point/both captures 1018/1035/1081;
// paired polygon projections through the same dot producer, original/vector/point/both inputs
// 977/1020/1133/1236; complete product parts 1236. Original dot helper and body restored.
// Round 455: Existing point/plane input capture through native field initialization,
// point/plane/both, memcpy point/plane/both, memmove point/plane:
// 1021/1007/1022/965/965/965/1109/1039. Both field inputs give frame 0x11cc at 4506/4590 bytes; regresses.
// Original native copies, transform helpers and complete body restored.
// Round 458: Actual external face-plane/polygon-vertex transfers, native/memcpy/memmove
// pairs excluding native/native: 965/1021/965/965/1021/989/989/1027. Original source transfers and
// existing in-place transforms restored; frame 0x11d4 versus 0x11cc remains.
// Round 463: complete normalizer output publication, scalar/native early result, direct/scalar/native
// common result, then early scalar/common direct/common native with inverse declared first:
// 965/1087/988/988/1062/965/988/1062. Original helper restored; frame excess remains.
// Round 249: Matrix input snapshots in existing point/plane transforms: point matrix 1110, plane
// matrix 1152, both 1248; reused point scale 992, with plane matrix 1129; complete point
// basis/translation 1199, plane 1181, both 1398. Original helpers restored; frame excess remains.
// Round 318: Existing point/plane transforms return completed native values: point 1024, plane
// 1016, both in ijk/ikj/jik/jki/kij/kji producer orders 1086 each.
// Original native input copies, in-place helpers and full body restored; frame 0x11d4 versus
// 0x11cc remains.
// Round 465: complete plane input before orientation, native/memcpy/normal-distance/
// normal setter-distance, at face/entry scope: 987/987/966/973 twice.
// Original split plane producer and body restored; frame and geometry homes remain.
// Round 523: Scalar plane-transform input with complete scalar/native normalizer capture,
// early/common result and original/scalar point input, 999/1080/1011/1052/1060/982/1033/976.
// First form recovers frame 0x11cc and first +0x1d but regresses; original in-place inputs,
// helpers, projection lifetimes and complete body restored.
// P263: existing dominant-axis provider 1057; six persistent instance/geometry/material
// pointer priorities 965/965/965/965/965/965; first/last with late worklist 965/965.
// Original body and declaration restored; excess frame and geometry homes remain.
// DH285: Joint projection-origin/perpendicular-origin/grid-spacing scalar lexical
// priorities, six, then two with uninitialized face-owned spacing: 965/965/965/965/965/965/965/965.
// Original complete body restored; eight-byte frame excess and initial geometry homes remain.
// M3 lane 4 r155 (fast; also LCS-aligned counts, base 710): retail stores the four projected cell bounds as one packed
// short rectangle (word stores at +0x3e/+0x3c/+0x42/+0x40 for left/top/right/bottom, zeroed bottom/right/top/left). The bounds
// as the existing short_rectangle2d (fields left, top, right, bottom assigned, loops over top..bottom / left..right) 1007
// (4630 bytes, aligned 709; ours then packs it at +0x2c, frame still 0x11d4), with the zeroing in retail's order 1007 (chained
// or as four statements), declared at function scope 1007 (aligned 709); the per-face projected bounds initialized by four
// statements 969 (4595 bytes, aligned 718). Re-measured: record/surface declarations before the instance pointer 965, surface
// before record 965, rectangle plus that order 1007.
// Retail keeps the record pointer (+0x98) and surface pointer (+0xe4) in memory from the start; ours holds them in EDI/EBX.
// AC485: complete plane-transform input including distance, normal-plus-distance/native/scalar/memcpy,
// direct/native output: 965/1011/999/1011/1046/1041/981/1041; original in-place helper restored.
// Frame and geometry homes remain; no other helper user exists.
// AC489: Plain component traversals for normalization output, point input scale and world
// bounds expansion, subsets 1/2/4/3/5/6/7: 984/986/969/987/969/991/971; complete graph
// with short counters 1093. Original helpers and body restored; frame and geometry homes remain.
// MiniMax G (11-14): no new form, no lower score (965): the frame is still 0x11d4 against retail's 0x11cc and the
// initial surface pointer is still held in ESI where retail holds it in EDI; the remaining difference is set by the
// 0x48e70 call, whose definition is in another machine's file.
// m3 lane 11 r60 (fast 965): record/list pointer declarations swapped 965; both chosen by ternaries 998
// (4608 bytes); NULL/list defaults then `if (arg_0 != NONE)` 978; 0x23a220 with its two point parameters
// swapped (retail's three callers set the single point up in EBX before the polygon in EDX; definition and every
// call) 965, 0x23a220 still matched, 0x173910 69 -> 70, so not kept; point/plane arrays declared in the other
// order 965; the per-face bounds pair set field by field 969 (4595 bytes).
// AC495: Existing shared plane decoder with native polygon-count/edge-pair/selector carrier
// masks 0/1/2/4/3/5/6/7: 969/1021/985/988/1044/1022/981/1031. Original decoder,
// declarations, carriers and complete body restored; excess frame and initial geometry homes remain.
// m3 lane 11 r63 (fast): the two-bounds aggregate initializer as four stores 969 (4595 bytes); the vertex and
// planar arrays declared inside the loop 965; short queue count/cursor 969 (4595 bytes); the world bounds
// declared after the definition lookup 965; the four arrays declared in reverse 965. Frame stays 0x11d4 in all;
// original declarations restored.
// Round 127 (lane 8, fast): record/surface pointers as two ternary initializers 998 (4608 B); axis selection as
// if/else-if 965; vector copies, dots and bounds loop in an inner block 965; selector incremented when positive 976;
// one falloff scalar shared by both force arms 994 (4564 B, frame 0x11cc as retail, first difference +0x1d).
// AC497: Eligible effect, created resource and accepted sample regions, subsets
// 1/2/4/3/5/6/7, then origin-owned zero-spacing fallback: 965/965/965/991/965/965/991/991.
// Original admission, copies, random order and body restored; frame and geometry homes remain.
// Round 130 (m3 lane 8, fast): the 2D sample point assigned by fields 965 (same code); both direction copies
// before the two plane-distance calls 965 (same code); the force record pointer before the velocity copy 969
// (4595 B); the four arrays declared in reverse order 965 (same code); the sample point copied after its two
// random offsets 966. Ours still uses every slot to +0x1e0 where retail ends at +0x1d8 (frame 0x11d4/0x11cc).
// Round 144 (m3 lane 6, fast; [LCS-aligned] this body [938]): the worklist seeded before its count 965, the world
// bounds initialized after the seed 965, the neighbour test with the group compare first 965 (same code each); the
// per-face projected bounds initialized by a two-pass loop 980 [1026], that loop at the top of each face iteration
// 997 [975]. BLOCKED-BY 0x48e70: in the cell-bounds block retail spills the inverse spacing (+0xd8) and reloads it
// after every 0x48e70 call, the pattern of a caller that does not see the callee's register usage (the 0x22750
// effect on 0x22cf0, reproduced there by `inline` on that definition); ours keeps it in XMM2. 0x48e70's definition
// is in machine 1's src/unknown_02b400.cpp.
// Round 109 (m3 lane 12, fast; 965): the plane flip test as `field_0 < 0` 984 (4573 B, `test cx, cx; jge`); the flag
// word read once into a long local for the index and the flip test 974 (gives retail's `movsx` load, registers move);
// the recorded axes-at-each-use and long counters form re-measured 976 (frame 0x11cc), with that long flag word 992
// (4593 B); the first record as an element pointer before its field read 965 (same code); the bounds compare written
// count first (retail loads the count into EBX before the compare) 966. The file-scope
// inline_depth pragma pair around this function removed: identical code (kept as a cleanup).
// MiniMax D (11-14): no new form, no lower score (965): the frame is still 0x11d4 against retail's 0x11cc; dropping
// the 2D sample array to seven entries matches the frame size but reaches only 964 and needs a declaration change,
// and the remaining difference is set by the 0x48e70 call, whose definition is in another machine's file.
// MiniMax D (11-11): no new form, no lower score (965): the frame is still 0x11d4 against retail's 0x11cc and the
// initial surface pointer is still held in ESI where retail holds it in EDI; the remaining difference is set by the
// 0x48e70 call, whose definition is in another machine's file.
// M3 lane 10 r106 (fast; masked aligned count in brackets, base 454): retail's normalizes square each component with
// memory operands (`fld [k]; fmul [k]`, sum k, j, i) and keep the root on the x87 stack for fabs; the double-product
// helper here loads each component once and pops three leftovers. The zero-velocity copy and the force-record lookup
// ahead of the sample normalize (retail schedules both inside its x87 block) 981 [430]; both normalizes through the
// existing normalize_inline 982 [414] (4563 B; its squares come k, i, j); the helper as `(real)sqrt((double)(k*k + j*j +
// i*i))` with the scale arm first 990 [415] (4563 B; the compile-only build gives retail's x87 block exactly); reorder plus
// normalize_inline 958 [407] (4590 B, 994 instructions as retail; seven points, not kept); that plus the axis table read
// at each use 967 [374] (frame 0x11cc, first difference +0x1c); plus a long vertex counter 1006 [396] (4622 B); plus a
// long bounds index 991 [383]; reorder plus the float-sum helper 963 [393] (4596 B); reorder, normalize_inline and the
// per-face bounds at the face-loop top 969 [412], the same on the axis form 969 [365]; reorder, normalize_inline and a
// bool edge side 963 [397]. The positional count stays near 965 because the first block's registers shift every line.
// MiniMax R (11-15): no new form, no lower score (965): the frame is still 0x11d4 against retail's 0x11cc, so the
// worklist array sits at +0x1e0 where retail's sits at +0x1d8 and the interior slot layout differs throughout; the
// initial surface pointer is still carried in ESI where retail carries it in EDI, and the surface list pointer in EBX
// where retail carries it in ECX; the negated plane is still computed in the registers where retail stores it and reads
// it back. New forms tried and dropped: the search condition with the element test first (971), the permuter's four
// forms (969 with the cached worklist entry dropped and the sample store moved), the negation in the other order (964,
// one point), and the prefix increment and the zero comparison (no change).
// MiniMax S (11-15): no new form, no lower score (965): retail's stack reserve is 0x11cc against our 0x11d4 and the scene and
// geometry homes are rotated, so every later load sits at a different offset; the endpoint, counter and width forms of the
// earlier rounds all score 965 or worse.
// MiniMax I (11-16): no new form, no lower score (965): retail's stack reserve is 0x11cc against our 0x11d4, so the
// worklist array and every later slot sit at a different offset and the scene and geometry homes are rotated; the
// earlier rounds' form that does reach retail's frame (the axes read at each use with full-width vertex counters)
// scores 976, and the endpoint, counter and width forms of those rounds score 965 or worse.
// MiniMax I (11-17): no new form, no lower score (965): the first difference is still the stack reserve (retail
// 0x11cc against our 0x11d4), so the worklist array and the scene and geometry homes sit at other offsets and retail
// carries the start surface in edi where this build carries it in esi; the earlier rounds' form that does reach
// retail's frame (the axes read at each use with full-width vertex counters) scores 976, and the endpoint, counter
// and width forms of those rounds score 965 or worse.
// M3 lane 15 r97 (fast with the callers 0x9cca0/0x184250 and the callees, all matched throughout; LCS-aligned count in
// brackets, base 965 [549]): retail never gives the record or the surface a callee-saved register (the record is read from
// +0x98 at both transforms, the surface is reloaded into ECX at the top of each face and its edge and vertex arrays are
// fetched just before the vertex loop), where ours hoists both loads above the face loop into EDI/EBX. The selection through
// an inline helper with two output pointers 965 [552] (4573 B; the indirection is removed and both stay in registers); the
// face array in a per-face local used for the face and the neighbour test 965 [551] (same head); the edge and vertex arrays
// in locals before the vertex loop 984 [551] (4573 B), with the face-array local 978 [545]; the worklist cursor declared
// before the world-bounds loop with the loop as a while 958 [548] (retail's `xor eax, eax` before the six bounds stores and
// its entry-then-count stores; a moved declaration, so match-only), the same with the count assigned before the entry 958
// (same code); that with the lookup as one `&&` test and the table pointer declared first 955 [543] (the table load then
// sits above the tests where retail loads it after them), with the table global written at both uses 971 [542].
// MiniMax G (11-20): no new form, no lower score (965): retail's stack reserve is 0x11cc against our 0x11d4, so the worklist array and every later home sit at a different offset, and the scene and geometry homes are still rotated from retail's (retail carries the surface pointer in edi and the surface list in ecx, where this build carries them in esi and ebx).
// MiniMax C (11-17): no new form, no lower score (965): retail's stack reserve is 0x11cc against our 0x11d4, so the worklist array and every later slot sit at a different offset, and the scene and geometry homes are rotated (retail carries the surface pointer in edi and the surface list in ecx, where this build carries them in esi and ebx); the earlier rounds' form that does reach retail's frame (the axes read at each use with full-width vertex counters) scores 976, and the endpoint, counter and width forms of those rounds score 965 or worse.
// 463: shared two-axis projection at vertices/samples/both 1034/1056/1033, or with long
// vertex traversal 1037/1083/1037. Both with Boolean orientation 1037, direct table
// reads through the coordinate setter 1007, advancing 3D vertex pointer with direct
// reads/shared projection 992/1033. NOT kept: the 992 form recovers the frame but
// shortens the body and loses a caller match in the reduced image. All scores regress.
// M3 lane 1 r122 (fast with the callers 0x9cca0/0x184250 and the callees, all MATCH throughout; LCS-aligned 711 on
// this body): the worklist cursor declared before the world-bounds loop with the loop as a while re-measured 958
// (aligned 710; seven points and a moved declaration, not kept). On that 958: the record defaulted to NULL at its
// declaration with only the list chosen in both arms 959; the group count read into a local for the range test 958;
// the first face through an element pointer for its group read 958; the seed stored before the count 958 (same code
// each); the record through a block local with the list computed from it and the record assigned last 967 (4573
// bytes). Read in the entry block: retail takes the start face (arg_3) in EDI, clears the record's home with an
// immediate store and never holds the record or the list in a callee-saved register, where ours takes the face in
// ESI and keeps the record in EDI and the list in EBX; none of the five forms moves that.
// M3 lane 6 r203 (fast with the callers 0x9cca0/0x184060, both MATCH throughout; control 965, aligned 711/705): dead-local
// scan after the early return, K = 1, 2, 3, 5, 7 ... 31 (diagnostic, removed): the frame stays 0x11d4 (first difference +0x7)
// at every K, so the 8 extra bytes are not a symbol-count state; lengths 4557-4595 B, scores 964 (K = 7, 29) to 991. Tried:
// the two plane offsets through the existing dot3f in place of the private dot helper 984 (4573 B); the six clamps through
// the existing PIN_126660 965 (same code); the start face through a pointer local for local_7 (retail forms that address
// with its own lea) 965 (same code: folded); the record and list chosen by two conditional expressions 998 (4608 B).
// M3 lane 13 r117 (fast, control 965): everything after the definition lookup as a new forceinline inner function
// taking the looked-up pointers 965 (same code); the same split right after the record/list choice 976 (4575 bytes);
// the entry surface through an element pointer (retail forms its address with a lea and reads +6 through it) 965;
// the block count named before its compare (retail loads it into EBX first) 965; both 965; the group entry through
// its own element address 965 (the four are the same code: the pointers are folded away). Body unchanged.
// M3 lane 1 r131 (fast with 0x9cca0/0x184250; register-masked LCS-aligned counts ours/retail in brackets, base
// [278/272]): a dead-local scan (K = 1-8, 10, 12, 16 initialised longs at the top, diagnostic) keeps frame 0x11d4 at
// every K (983/991/980/1011/976/976/964/965/990/980/965), so the frame is not a symbol-count state. Forms: the two
// projection axes read from g_440b94 at each use with no axis locals (short counters kept) 974 at 4595 B [251/244]:
// frame 0x11cc as retail, and the NONE record is then an immediate store to its home as retail's; on it the start
// face through an element pointer 974 (same code); on it the per-face projected bounds declared at the face-loop
// top 987 [249/241] (their four stores land at +0xa0..+0xac before the flip test, as retail's); on that the face's
// flag word read once into a long for the plane index and the flip test 986 at retail's 4590 B [249/234] (retail's
// `movsx` + `test dh, dh`; the loop top is then retail's instruction for instruction but for registers: the list
// in EDI for retail's ECX, the plane array in ESI for EDI, the face index in EDX for ESI, and the homes); on that a
// long vertex counter 1020 (4625 B, and 0x9cca0 stops matching in the fast image). Left on the 986 form: the entry
// takes the start face in EBX (retail EDI) and the list in EDI (retail ECX, homed at +0xe4). Body unchanged.
// m3 lane 4 r224 (one-object LTCG screen linking the reduced build's objects and the ballast: 0 rows from the full
// build, 709 aligned from retail, masked 277): the record and surface pointers held in one local aggregate 712 (masked
// 274; each alone the same code: they are still enregistered); the axes read from g_440b94 at each use (frame 0x11cc as
// retail) 974 at 4595 bytes (aligned 682, masked 251); the flag word read once into a long for the index and the flip
// test 974 (4590 B, aligned 711); with the axes at each use 970 (aligned 688); the axes plus the per-face projected
// bounds initialised at the top of the face loop 987 (4595 B, aligned 675); all three 986 (4590 B, aligned 681; 670 in
// the screen); full-width vertex counters alone 721 aligned in the screen, with the axes 684, with the axes and bounds
// 683, all four 681. Every evidence form lowers the aligned count but raises the positional one (the head's registers
// stay: arg_3 in ebx/esi where retail takes edi, g_4e0348 in ecx where retail uses edx, the record and surface
// pointers kept in edi/ebx where retail keeps them in their stack homes). Body unchanged.
// M3 lane 11 r131 (fast with the callers 0x9cca0/0x184060, both MATCH unless said; aligned / register-and-slot-masked
// counts in brackets, this body [710/278]). The forms retail's bytes show were combined instead of measured one by one.
// Alone on this body: axis table at each use with a bool sign 988 [688/254]; long vertex count and bounds counter 1008
// (the callers lose their match: arg_0 moves to a register); bool edge side 981; per-face bounds at the top of the face
// loop 977; plane transform on three scalars 978; plane word in a long 974; cell bounds as short_rectangle2d 1007.
// Together: the first and the plane scalars 1015; all but the count and rectangle forms 946 (4575 B); all seven 1002
// [686/225] (frame 0x11cc, head agrees through instruction 14, callers MATCH); plus long edge indices 992, plus an element
// pointer for the current vertex 984, plus both 957 [653/212]: there the record and surface pointers leave their
// callee-saved registers for their stack homes (retail's `mov dword ptr [home], 0`) and the vertex loop agrees with
// retail but for registers. Plus the else arm assigning the surface list before the record 952 [649/211], the lowest
// count (not kept: 980 without the moved bounds declaration, and the forms that need no match reach 985, 961 with the
// float normalizer, 1046 with point scalars, 1012 without the rectangle). On 952: seed before count 952, cursor declared
// before the bounds loop 952, start-face element pointer 952, lookup spellings (global at each use, named count, one &&
// test, both) 954/952/952/954; leave-one-out in the order above, then edge indices, vertex pointer: 960/966/970/980/
// 1022/976/993/979/987. On 957, further toward retail's structure but off its frame (0x11c4): point transform on
// scalars 1033 [-/206]; neighbour index read before the vertex copy 1012 (callers differ); a found flag for the worklist
// scan (retail has no index == count test) 960; those three 961 [609/180]; with the normalizer squaring in float 981
// [612/156] (962 with the else-arm order); with a point2f element pointer for the projection 975 [607/153]. The float
// normalizer on 957: 962/963 (early return / scale arm first), with the else-arm order 958. Open on 952: arg_3 in EBX
// where retail takes EDI (then the group table in ESI and its count in EBX; ours EDI/ESI). The 8 bytes the structural
// form lacks are retail's homes for the inverse spacing and the clamp constants it reloads after each 0x48e70 call:
// BLOCKED-BY 0x48e70.
// M3 lane 7 r200 (fast with 0x9cca0/0x184250/0x184060, all MATCH throughout; control 965): the worklist scan as a for
// loop with a break on a hit 965 (same code); the start face bound by a const reference for the entry lookup and the
// seed 965 (other code); the face and plane arrays read into per-face locals at the face-loop top (retail loads both
// there into EBX/EDI) with the face array also in the neighbour test 965 (other code); the axis row through one
// `short const *` pointer at all four uses 999 (4572 B, frame 0x11cc as retail, first difference +0x1c); that with the
// sign named as a bool 1001 (4598 B). BLOCKED-BY 0x48e70 as above.
// M3 lane 15 r116 (fast with the callers 0x9cca0/0x184060, both MATCH; control 965): the flipped plane negated with unary
// minus 965 (same code); the plane copied first and negated in place under the flip test 987 (4602 B), with unary minus 987;
// the else arm's copy written field by field 1017 (4544 B); the three magnitudes through fabsf 965 (same code), computed
// k, j, i 965 (same code).
// M3 lane 1 r141 (fast with the callers 0x9cca0 / 0x184060 and 0x184250, all MATCH unless said; control 965, aligned 938,
// register-masked 459, frame 0x11d4). Lane 11 r131's 952 lead re-applied and re-measured 952 (frame 0x11cc, aligned 890,
// masked 371; still a moved-declaration form, not kept). Reading of the head on that lead: retail loads the start face
// into EDI for the head only (later uses read its parameter home, `cmp eax, [ebp + 0x14]`), never gives the record
// pointer a register (an immediate zero or EAX stored to its home in each arm, reloaded at each test) and takes the group
// count into EBX for `cmp eax, ebx`; the lead takes the start face in EBX and carries the record pointer in EDI to one
// store at the join. On this body: the record pointer cleared at its declaration and set only in the instance arm 966;
// the instance arm written first with the world arm in the else 986 (both callers lose their match, 15 each: arg_0
// moves); the group count read into a named long for the bounds test 965 (same code); the start face through an element
// pointer for its group read 965 (same code). On the 952 lead: the named count and the element pointer together 954
// (aligned 886, masked 358); the record pointer cleared ahead of the test 970 (4600 B). Still BLOCKED-BY 0x48e70 (its
// file is another machine's this round) for the reloads after each of its calls. Body unchanged.
// M3 lane 11 r145 (H2M fast with the callers 0x9cca0/0x184060, both MATCH each run; control 965): the four clamped
// cell bounds named first and then floored/ceiled 991 (4562 B); the zero-spacing arm first (`== 0.0f`) 976 (4595 B);
// the axes read from g_440b94 at each use with a long table index 985 (4595 B, frame 0x11cc as retail, first
// difference +0x1c), with the dominant axis long as well 985 (same code); the particle system through the existing
// DATUM macro 965 (same code). Still BLOCKED-BY 0x48e70 for the reloads after its calls. Body unchanged.
// M3 lane 12 r169 (h2m fast with 0x9cca0, 0x184060 and 0x184250, all MATCH; control 965): the worklist scan index as a
// short 1013 (4621 B); the projected cell point stored member by member 965 (same code); the neighbour tests through the
// element's address 965 (same code); the random cell offsets ahead of the point copy 966; the bounds products bound-first
// 965 (same code). Still BLOCKED-BY 0x48e70: retail reloads XMM values after its calls here and in 0x48ee0 alike.
// M3 lane 6 r224 (H2M_FAST with the callers 0x9cca0/0x184060, MATCH unless said; control 965): the loop's two start-face
// compares against the worklist's seed slot 974 (4593 B; the callers 18 / 11); the start face copied into a local for its
// four reads 1004 (4541 B); the table global cast at each use with no local for it 978; the bounds-initialisation counter
// typed short 1004 (4570 B); the record tests written on the instance argument (`arg_0 != NONE`) 989 (4599 B). Body
// unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 12 r169 (h2m fast with 0x9cca0, 0x184060 and 0x184250, all MATCH; control 965): the worklist scan index as a
// short 1013 (4621 B); the projected cell point stored member by member 965 (same code); the neighbour tests through the
// element's address 965 (same code); the random cell offsets ahead of the point copy 966; the bounds products bound-first
// 965 (same code). Still BLOCKED-BY 0x48e70: retail reloads XMM values after its calls here and in 0x48ee0 alike.
// M3 lane 16 r176 (H2M_FAST with 0x9cca0, 0x184060 and 0x184250, all MATCH each run; control 965): the start face read
// through the face-pointer local (declared at the top, reassigned per face) 965; the side bit as `> 0.0f ? 1 : 0` 965;
// the dominant axis as an if/else-if chain 965; the definition lookup after the world-bounds loop 965; the worklist scan
// as a for loop with a break 965 (all the same code). Diagnostic, not kept: the two 0x48e70 calls redirected to a
// same-file copy of 0x48e70 declared `__declspec(noinline) inline` 1014 (4623 B): the inverse spacing and both clamp
// constants are then reloaded after each call exactly as retail does (the head is unchanged); the same copy without
// `inline` 965 (no reloads). So the reloads follow 0x48e70 being an inline-declared definition kept out of line, as
// 0x22750 is for 0x22cf0; the lead is `inline` on 0x48e70's own definition (machine 1's file), not measured here.
// M3 lane 16 r178 (coordinator diagnostic, one full check, restored byte for byte): `inline` on 0x48e70's own definition
// (0x22750's spelling) 965 -> 1014 (4590 -> 4623 B, first +0x7 unchanged); 0x48ee0 174 -> 175 (1486 -> 1496 B, first
// +0x5c -> +0x29); 0x48e70 itself still matched (kept out of line); no other count moved, no match lost or gained.
// M3 lane 11 r158 (h2m fast with the callers 0x9cca0/0x184060, both MATCH each run; control 965): the surface-list
// pointer declared const 965 (same code); the per-face bounds initialised by a two-pass loop at the same place 980; the
// material lookup through the existing global_material_get in place of its body written out 978 (head identical, later
// homes move), with the one-use index folded into the call 978; the edge side as a bool re-measured 981; the two early
// returns as nested blocks 965 (same code). Body unchanged.
// M3 lane 7 r224 (fast screen with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965, aligned 938,
// register-and-slot-masked 454, frame 0x11d4). Lane 11 r131's two saved leads rebuilt: the 952 lead 952 (frame 0x11cc,
// aligned 888, masked 363) and the structural lead 975 (4573 B, frame 0x11c4, aligned 803, masked 252). Lane 16 r176's
// diagnostic (the two 0x48e70 calls sent to a same-file copy declared `__declspec(noinline) inline`, which gives
// retail's reloads after each call) had only been measured on this body (1014, re-measured, aligned 929); on the
// leads: 952 lead 1033 (4651 B, frame back to 0x11d4, aligned 803, masked 346), structural lead 977 (4602 B, frame
// 0x11c4, aligned 756, masked 247). New forms read from retail's sample loop: (A) the two random cell offsets named
// ahead of the two scaled sums (retail stores each to a float home, 0x120/0x124, and adds it with addss to a
// cvtsi2ss of the column and to the row's hoisted float; ours folds the sum into the x87 chain with fiadd): on this
// body 1012 (4559 B, frame 0x11cc as retail, aligned 973, masked 432); (C) the zero-velocity copy and the force
// record lookup ahead of the sample normalize (lane 10 r106's order) re-measured 981 (aligned 992, masked 430); both
// 1014 (4556 B, frame 0x11cc, masked 415). On the structural lead with the diagnostic: A 840 (4572 B, aligned 666,
// masked 244), C 969 (4603 B, aligned 756, masked 220), A and C 822 at retail's 4590 B and retail's 994 instructions
// (aligned 648, masked 221; frame 0x11c4, so two dword homes are still missing: retail's slot run ends at +0x12c with
// +0xf4 and +0x104 never referenced); the structural lead with A and C but without the diagnostic 1004 (4516 B, frame
// 0x11bc). None kept: every one is a match-only form (one-use locals, moved declarations) and the 822 needs `inline`
// on 0x48e70's definition, which is another machine's file and a held form. Left on the 822 form: the start face's
// group read (retail forms the element address with a lea and reads +6 through it), the worklist cursor zeroed ahead
// of the six bounds stores, the per-face bounds constants loaded at the face-loop top, and the product order in the
// plane transform. Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 5 r244 (fast screen with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965). On the form
// with retail's frame (the axes read from g_440b94 at each use, re-measured 974 at 4595 B, first difference +0x1c; with
// the flag word in a long for the index and the flip test, re-measured 970 at retail's 4590 B): the face array in a
// per-face local indexed by the face for both field reads and for the neighbour tests, with no element pointer
// (retail's `[ebx + esi*8]` and its +0x10 home) 970 (same code: the array was already one value); that with the plane
// array in a per-face local as well 975 (4573 B); that with the edge and vertex arrays in locals ahead of the vertex
// loop 968 (4590 B); that with the per-face bounds initialised at the face-loop top 979 (4590 B); the worklist scan
// with a found flag (retail has no index == count test) on this body 970 (4573 B), on the 968 form 987 (4595 B).
// Reading of the allocator's order on the 970 and 968 forms: the head's three register differences (the start face in
// EBX for retail's EDI, the scenario base in ECX for EDX, the surface list in EDI for ECX) are one decision. The list's
// range from the head to the vertex loop ranks 124 and takes EDI, the lowest-scored free register; retail gives it ECX,
// which needs the face array (EBX; ranked 56 here), the plane array (EDI) and the face index (ESI; ranked 152 here and
// given EDX) coloured ahead of it, and the flag word (ranked 96 here, given ECX) in EDX. Forcing any one of those
// decisions (a diagnostic, not source) moves the count by 13 at most (957), so no single count gives retail's head.
// Body unchanged; still BLOCKED-BY 0x48e70 for the reloads after its calls.
// Per-face surface-array capture 965, neighbor record 984, both 984; signed plane word alone
// 984, with the array 983, with the neighbor 983, with both 978, and current-face reference 978.
// The 0x11d4 frame and the initial scene and surface homes remain.
// M3 lane 2 r148 (screens with the callers 0x9cca0/0x184060/0x184250 and 0x48e70 in the image, all MATCH each run; control
// 965 at 4590 B, aligned 711, 279 with registers and offsets masked; body unchanged): the worklist's first entry stored ahead
// of its count (retail's store order) 965 (same count); the material lookup's inner test as a conditional expression 968; the
// surface list computed ahead of the record pointer in the else arm 963; the material table pointer declared ahead of the
// lookup 962 (three points, a declaration move); the plane word read once into a long for the index and the flip test on
// this body 974; the lookup's sign test joined to the count test 965 (same count); the edge's far face read ahead of the
// vertex copy 986 (4602 B); the first and third together 963. Reading of retail's head, for the next round: the record
// pointer is never in a register there (its NULL is one immediate store to +0x98 and every later test reloads it), the
// material count is loaded into EBX ahead of its compare, and the vertex loop keeps the two axis offsets pre-scaled
// (`axis * 4 - 8` from a pointer stepped through the vertex array) with the table row offset saved for the sample loop,
// which is the axes-read-at-each-use form already listed at 974/970. Still BLOCKED-BY 0x48e70 for the reloads after its calls.
// M3 lane 5 r251 (fast screen with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965). Reading of
// the head: retail keeps the record pointer (local_5) in memory from the start (one immediate NULL store, +0x98) and the
// material record (local_9) in memory as well (+0xe0, NULL stored from a zeroed EDX). Forms: local_5 started NULL at its
// declaration with the NONE arm setting local_6 only 966; the material count named ahead of its compare (retail loads
// it into EBX first) 965 (same code); the start face as a named element pointer read at +6 965 (same code); the three
// together 966; local_5 and local_6 as two conditional initialisers 965 (same code). 0x48e70 is machine 3's now, but its
// lever (its register use hidden from link-time code generation: an `inline` definition or a separate non-LTCG build)
// is a held or flag-only form, so this stays BLOCKED-BY 0x48e70.
// M3 lane 12 r196 (fast screen with the callers 0x9cca0/0x184060/0x184250 and 0x48e70, all MATCH each run; control 965).
// The start face's plane distance through the existing plane_distance_to_point in place of its body written out 965 (the
// same count; that block's three products then run z, y, x as retail's do), but the full check then lost the matched
// 0x1c4590 and 0x24cf66 (whole-image flips), so it was reverted. Forms: the projected point through the
// existing vector3f_add_scaled 1009 (4553 B), with the distance helper as well 1009; the two sample offsets through it
// 964 (4591 B; one lower at another length, not kept); the two force sums through it 986 (4563 B). Still BLOCKED-BY
// 0x48e70 for the reloads after its calls.
// M3 lane 8 r246 (fast screen with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965). Reading:
// 0x48e70 is integer-only code (it reads its argument's bits from the stack and touches no XMM register), so retail's
// XMM reloads after both calls can only come from callers that could not see its register use, which keeps the held
// lead (an inline-declared definition kept out of line) as the one explanation. Forms: the material record's effect
// index named once for its NONE test, the table index and the 0x173fd0 argument 981; the two force arms through one
// file-local inline helper (distance, radius, exponent, scale) 1054 (4669 B); the spacing default as one conditional
// expression 972; the worklist append as a store and a separate increment 965 (the same code); the start face's
// plane offset written `d - (dot)` 959 (4592 B; six lower at another length, not kept). Body unchanged; still
// BLOCKED-BY 0x48e70.
// Gathering world bounds with each transformed vertex, just after the edge ring, before
// the projection scan, or after it gives 1027/1006/975/991. A coordinate loop at the same
// four points gives 991/997/974/979. All retain the 0x11d4 frame against retail's 0x11cc.
// M3 lane 12 r209 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965). Home trials
// on the frame: the axes read from g_440b94 at each use re-measured 974 (4595 B, frame 0x11cc); on it the start point
// declared at the face-loop top beside the plane 974, the sample point declared once ahead of the row loop 974, the
// face plane declared at function scope 974 (same code each: block scope does not move these homes); on this body the
// face plane at function scope 965 (same code) and the per-face projected bounds pair declared at function scope and
// set by four statements 969 (4595 B). Still BLOCKED-BY 0x48e70 (its file is another lane's this round).
// M3 lane 12 r211 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250 and 0x48e70, all MATCH each run; control 965):
// the no-record arm clearing the record pointer first 965 and the three absolute plane components taken k, j, i 965
// (same code each); the scenario global read at each use instead of its pointer local 978; the material table global
// read at both uses 978; the material index as a long 973. Still BLOCKED-BY 0x48e70.
// M3 lane 14 r181 (fast screen with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965, aligned 938,
// masked 454): the start face's group index typed short 967 (4573 B); the record pointer typed as its transform, the list
// index read from the record element 965 (same code); the plane side named as a bool ahead of the axis index 983; the
// worklist scan as a file-local inline helper returning on a hit (retail's scan jumps past the admission on a hit with no
// index == count test) 964 (aligned 1022; one point, not kept); the edge side as a bool with the far face read right after
// it 1012 (4618 B). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 5 r273 (fast screen with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965). The side
// vector through the existing cross3f (plane normal, edge) 970 (4601 B), through cross3f_staged 970 (4601 B); the
// two by-value copies of the edge and side vectors dropped (the dots and the projection loop reading the vectors
// themselves) 1062 (4477 B), with cross3f as well 1061 (4461 B); the plane flip's normal through the existing
// vector3f_negate_ab 965 (same code); the effect definition through the TAG_GET macro 965 (same code). 0x48e70's file is
// another lane's this round. Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 4 r292 (fast screen with the callers 0x9cca0/0x184060/0x184250 and 0x48e70, all MATCH each run; control 965).
// Retail draws each random cell offset as fmul 1/65535, fmul 1.5, fsub 0.75 (the two products kept apart), where
// this file's helper folds them into one constant. Forms: the helper rounding through a named real 984 (4573 B); the
// offset through the header's function_x82e52f times 1.5 minus 0.75, either operand order, 965 (same code, still
// folded); through the existing inline range function 0x259d0 with bounds -0.75/0.75 975 (retail's x87 sequence, but
// the column add folds into fiadd); that with the two offsets named ahead of the two scaled sums 993, with retail's
// frame 0x11cc, the first difference at +0x1d and the material count loaded into EBX as retail (a lead: the named
// offsets are one-use locals); /Op on the file (diagnostic) 1151 (4657 B); the two offsets as one point2f drawn x then y
// (retail's float homes +0x120/+0x124 are adjacent) 983 (4591 B, frame 0x11d4). Kept, 965 (same code): the upper cell
// bounds floored through the shared floor_to_long_inline in place of this file's identical inline-asm copy.
// M3 lane 1 r199 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965). Head forms:
// local_9's NULL declaration ahead of local_7 961 (retail's length, first +0x7; a moved declaration, so match-only, and
// the head's registers are unchanged); local_7 typed short (its field's type) 967 (4573 B); that with the moved NULL 967
// (4573 B); local_4 and local_6 each typed as const pointers 965 (same code each). Body unchanged; still BLOCKED-BY
// 0x48e70.
// M3 lane 3 r347 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965): local_8 bound
// by a const reference to its field 963 (two lower, a steering form, not kept); the zero-spacing arm's four bounds
// cleared by four statements 965 (same code); the zero-spacing test first (`== 0.0f` arm, then the scaled arm) 976
// (4595 B); the vertex loop through a `point3f const *` element pointer 984 (4573 B); the edge-plane bounds pair set by
// four statements in place of its initialiser 969 (4595 B); the record pointer cleared at its declaration re-measured
// 966. 0x48e70's file is in another lane's hands this round. Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 8 r272 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965; 0x48e70's file is
// on this round's avoid list). The worklist count and cursor typed short with the casts dropped 969 (4595 B); the
// zero-spacing arm's chained clear as four statements 965 (same code); the sample point's copy declared after the two
// random offsets 966; the world bounds declared with a three-pair initialiser where the clearing loop stood 960 (a moved
// declaration, five lower, not kept); the containment test wrapping the sample body in place of its `continue` 965 (same
// code). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 4 r305 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250, all MATCH each run; control 965; 0x48e70's file is
// on this round's avoid list). Reading of the tail: retail holds the effect record in ESI and the particle-system index in
// EBX through the system loop and reads the event pointer from its parameter home at each use there, where this build
// holds the record in EBX and the event pointer in ESI with the index in memory; in the sample loop retail's column index
// is in ESI and the four cell bounds stay in their word homes. Forms: the second arm's scale written field first
// (`field * factor`, retail's load order there) 965 and the first arm likewise 965 (same code each); both powers through
// powf 984 (4573 B); the scan's two projections through this file's dot helper 977; the start face's plane offset
// through that helper (`dot - d`) 965 (other code: the three products then run z, y, x as retail's, with the x product
// loading the point where retail copies the normal); the per-face projected bounds as two named pairs 965 (other code,
// homes move, frame still 0x11d4). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 13 r195 (fast screen with the callers 0x9cca0/0x184060/0x184250, 0x14a300 and 0x48e70 in the image, all MATCH
// each run; control 965). New form: the face plane through the existing bsp3d_get_plane (0x14a300, inlined here by the
// link-time build; retail's `movsx edx, word ptr [ebx + esi*8]`, `and eax, 0x7fff`, `test dh, dh` is that function's
// long index parameter given the face's short) in place of the flip block written out: alone 987 (4590 B); with the
// axes read from g_440b94 at each use 967 (4591 B, frame 0x11cc as retail, first difference +0x1c: the record pointer
// is then memory-only as retail's, with the immediate NULL store, the material count is loaded into a register ahead
// of its compare and the face-loop top is retail's instruction for instruction but for registers); with the plane
// transform on three scalars 999 (4547 B); with the per-face bounds declared at the face-loop top 983; axes and
// scalars 1003 (4559 B); axes and bounds 973 (4591 B). Lane 11 r131's structural lead rebuilt on the current file (the
// upper bounds through floor_to_long_inline): 952 (4524 B, frame 0x11c4), and 900 with lane 16 r176's callee
// diagnostic (4590 B, 991 instructions against retail's 994); on both, the getter in place of the lead's plane word
// read into a long is the same code (952 / 900), so the lead no longer needs that block written out. On the lead with
// the getter: the else arm in main's order (record first) 957 / 905; and with the diagnostic: the per-face bounds set
// by a two-pass loop first in the face iteration 913, after the face pointer 913, by four statements 900 (same code),
// the worklist seed stored ahead of its count 900 (other code), the loop with the seed order 913; without the
// diagnostic the loop with the seed order 1020 (4532 B). None lowers 965 on this body, and the lead's other parts are
// match-only forms. Body unchanged; still BLOCKED-BY 0x48e70 (its file is on this round's avoid list).
// M3 lane 4 r308 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250 and 0x48e70, all MATCH each run; control 965).
// 0x48e70 already matches with its stack convention (`ret 4`), so neither the `standard` marker nor a flags move is
// sanctioned for it; head forms instead: the material lookup without the NONE test (`local_8 >= 0` alone) 1001 (4557 B);
// the material table global read in place with no local 969 (4595 B); the whole lookup as one conditional expression
// 967; the world-bounds loop counter short 1003 (4570 B); the record pointer and the surface list chosen by two
// conditional initialisers off arg_0 and the record 998 (4608 B). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 12 r231 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250, 0x14a300 and 0x48e70, all MATCH each run;
// control 965). The particle-system loop counter typed short with its cast dropped 1013 (4543 B); the random cell
// offset through the existing range function 0x259d0 (bounds -0.75/0.75) with each scaled sum written offset first 975
// (retail's x87 sequence for the offset, but the column add still folds into fiadd from the column's long home, where
// retail holds that long in ESI and adds with cvtsi2ss/addss after storing the offset); that with the axes read from
// g_440b94 at each use 1034 (4635 B); the system loop without its element pointer (the element indexed at each use) 989
// (4608 B); the projected sample point set by two statements 965 (same code). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 13 r198 (fast screen with the callers 0x9cca0/0x184060/0x184250, 0x14a300 and 0x48e70 in the image, all MATCH
// each run; control 965 at 4590 B, 579 aligned rows; 0x48e70's file is on this round's avoid list). The getter with the
// axes read from g_440b94 at each use re-measured 967 (4591 B, frame 0x11cc, 544 aligned rows). New combinations on it:
// with the per-face bounds declared at the face-loop top and the plane transform on three scalars 971 (4559 B, frame
// 0x11c4, 521 aligned rows: the four bounds stores then sit ahead of the flip test and the transform reads the flipped
// components from their registers as retail's, but its first row sums up, left, forward where retail sums forward, up,
// left); that with the plane side named as a bool ahead of the table index (retail's `mov dl, 1` / `xor dl, dl` /
// `movzx edx, dl` / `lea ecx, [edx + edi*2]`) 965 (4563 B, 515 aligned rows; a tie on another body with a one-use
// local and two homes fewer than retail, not kept); that with the table index typed long 968; with the start face
// through an element pointer 965 (same code as the bool form); with the else arm setting the list ahead of the
// record 965 (other code in that arm, same count); the bool alone on the getter-and-axes form 986 (4595 B). Body
// unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 1 r212 (H2M_FAST with the callers 0x9cca0/0x184060/0x184250 and 0x48e70/0x48ee0, all MATCH each run but
// 0x48ee0; control 965, 0x48ee0 155). 0x48e70 is this machine's now, so the legal spelling of lane 16 r176's callee
// diagnostic was measured: `inline` on 0x48e70's own definition with lane 7 r224's structural lead (A and C) rebuilt on
// today's file 900 (4590 B, masked aligned 217; the same 900 as the same-file noinline copy, which no longer gives 822
// here), 0x48ee0 156; the lead without either 952 (4524 B). On that 900 form: the worklist cursor declared and zeroed
// ahead of the world-bounds loop 900 (aligned 683, other code); the start face's group read through an element pointer
// 903; the per-face bounds as four statements in member order 900 (same code); as a two-pass loop 913. Retail keeps the
// two bounds constants from the world-bounds stores live into the first face iteration (reloaded only on the back edge),
// where every form here loads them again at the loop top. Body unchanged; `inline` on 0x48e70 is a match-only lead.
// M3 lane GA r78 (18 fast trials across two batches with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70, all MATCH;
// control 965 at 4590/4590 B): `particle_object_for_tag` from effects.h 986 (`4573 B`); `do/while` worklist loop 965
// (`4573 B`); `do/while` + `local_14 = 0` + aggregate `local_3[3]` + aggregate `local_33[2]` at the top of the `do` loop
// 976 (`4590 B`: reproduces retail's exact `FLT_MAX`/`-FLT_MAX` carryover from the world-bounds stores into the first
// face iteration with reload only on the back edge); with direct `g_440b94` axes (`frame 0x11cc`, `+0x1c`) 986, plus
// `bsp3d_get_plane` 978, with aggregate `local_33[2]` right after `local_16` (`4590 B`, `frame 0x11cc`, exact
// `[esp+0xa0..0xac]` stores before `jns`) 974, as a `for` loop 992 (`4573 B`); `do/while` + four-statement `local_33` at
// loop top / before flip 983/983; 4-scalar plane transform without `local_0` copy 1021 (`4529 B`, `frame 0x11c4`, all
// four stores at end); plane transform via temp `plane3f` 981; 3-scalar point transform 1021 (`4523 B`); `if/else` clamp
// 1000 (`4560 B`); 3-use vertex element pointer in edge loop 977; sound midpoint `0.5f * (lo + hi)` 965; combined
// `bsp3d_get_plane`/`particle_object_for_tag`/`do/while`/4-scalar plane/axes 1007 (`4546 B`), with aggregate `local_3`
// 995 (`4550 B`), plus `function_259d0` sample offsets and early force lookup 1021 (`4533 B`). Body unchanged; still
// BLOCKED-BY 0x48e70.
// M3 lane GD r15 (40 untried fast trials across 3 batches with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70 MATCH
// each run, 0x48ee0 155 or 156 under `inline` on 0x48e70; control 965 at 4590/4590 B, fr=0x11d4). Structural discovery:
// retail's unreferenced +0xf4/+0x104 dwords beside [+0xe8..+0xf0] and [+0xf8..+0x100] -- and the sample loop reading
// those slots instead of `local_29`/`local_30` -- are two 16-byte `plane3f` locals (`u_plane`, `v_plane`, set from
// `local_29`/`local_30` and `function_184441`, read by both the bounds loop and the sample loop), supplying the exact
// 8 missing frame bytes on the structural lead (`fr=0x11cc`) and recovering retail's full entry register assignment
// (`EDI` start face, `EDX` scenario, `ECX` surface list, memory-only `local_5`, `ESI`/`EBX` material lookup).
// Individual/real-callee trials on main (no 0x48e70 edit): `function_188690` (outlined `call`) 1014 (4544 B), with
// axes/`bsp3d_get_plane`/`do/while` carryover 1009 (fr=0x11cc, +0x23); `function_120850` (noinline) 1074;
// `function_137bd0` (outlined) 996; `shape_transform_point` (`scale * x`) 1021; all real callees 1153; `box3f`/`box2f`
// carryover 1074; `plane3f u_plane, v_plane` alone on main 980 (`fr=0x11dc`), sample reading `local_55`/`local_56` 973.
// Match-only leads (held as patches): unified structural form with `plane3f u_plane, v_plane` + `bsp3d_get_plane` +
// `shape_transform_point` + 3-scalar plane + float normalizer + `short_rectangle2d` + `do/while` carryover + direct
// `g_440b94` axes + `bool local_29` + `long` counters + `found` flag reaches 934 (`4572 B`, `fr=0x11c4`, `al=470`,
// `mk=363`) without touching 0x48e70 (clean ablation without one-use locals/moved decls/reorders: 971..1006, `fr=0x11cc`,
// `+0x1c/+0x23`, `mk=313`), and with `inline` on 0x48e70 (0x48ee0 156) reaches 877 (`4590/4590 B`, `fr=0x11cc`, `+0x23`,
// `al=406`, `mk=259`, exact entry/world-bounds/carryover through instruction 74; `box3f`/`box2f` ties 904, `global_material_get`
// 898, `else_list_first` 899, `particle_object_for_tag` 941, `function_259d0` 890/904). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 8 r285 (fast screen with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70 MATCH, each run; control 965):
// 0x48e70 built in a file of its own flags plus /GL- (a flags diagnostic, restored) 989 (4607 B, masked 457 -> 443) with
// 0x48ee0 144 -> 134 (first +0xe9 -> +0x29); the plane transform helper reading three scalars (no 12-byte copy) 999
// (4541 B, frame 0x11cc as retail's, first +0x1d, masked 431); the two projected vectors as 16-byte planes carrying their
// offsets, the sample loop on them 967 (frame 0x11dc); both 1003 (4552 B, frame 0x11d4); the dot helper without its two
// one-use pointer renames 965 (kept: a cleanup at the same count, masked 457 -> 453); that with both 1003; that with the
// three-scalar helper 978 (4557 B). With 0x48e70 opaque to its callers the masked count falls 14 and 0x48ee0 gains 10,
// which reads as retail's 0x48e70 carrying no link-time register summary; a flags move waits for a byte match. Still
// BLOCKED-BY 0x48e70.
// M3 lane 16 r242 (fast screen with the callers 0x9cca0/0x184060/0x184250 and 0x14a300, all MATCH each run; control 965,
// aligned 938, masked 457). Retail fills the per-face bounds pair at the top of each face pass, ahead of the plane copy;
// on main's body (no other change) that pair declared right after the face-record pointer 977, at the top of the loop
// body 977, after the worklist read 977 (4590 B each). The worklist's first entry stored ahead of the count's
// initialiser 965 (masked 452); the material table pointer read at the head beside the other globals 962 (positional,
// a declaration moved past code, under the bar), with the worklist order 962, with the bounds pair after the face
// record 974. Body unchanged; still BLOCKED-BY 0x48e70 (its file is on this round's avoid list).
// M3 lane GC r20 (18 untried fast trials with 0x9cca0, 0x184060, 0x184250, 0x14a300, 0x48e70, 0x173fd0, 0x175180,
// 0x175430, 0x188dd0, 0x1895f0 and 0x23a220, all MATCH each run; control 965 at 4590/4590 B, +0x7, fr=0x11d4,
// ins=1000/994, al=710, mk=278; body unchanged): `function_184448` as `if/else if` interface pointer (no ternary ref)
// 960 (al=711, mk=279); sound midpoint `lo + hi` with location before velocity 963 (al=709, mk=278); both together
// 958 (under the keep bar of 8, al=710, mk=279); world bounds aggregate initializer alone 960 (al=730, mk=282), with
// `if/else if` 978, plus sound order 978; interleaved sample u-add before v-draw 1002 (fr=0x11cc, +0x1d, 4555 B,
// al=709, mk=287); sample `(rand + idx) * spacing` 965, `spacing * (idx + rand)` 965, force mul order (`field_c *
// falloff`, `dir * falloff`) 965 (same code each); zero-spacing else in retail's store order 965; inline `if/else`
// force clamps 975; worklist duplicate scan with `bool found` and `break` 970 (994/994 ins, mk=276); swapped `local_15
// != arg_3` origin branch 966; origin plane dot via existing `function_184441` 984; `plane3f u_plane, v_plane` with
// interleaved sample add 1008 (mk=274); clean combo (`u_plane`/`v_plane` + interleave + direct `g_440b94` axes +
// `do/while` carryover + `if/else if` particle init) 975 (mk=254), plus 3-scalar plane transform and force mul order
// 1017 (fr=0x11cc, +0x1c, 4558 B, al=695, mk=231). Still BLOCKED-BY 0x48e70.
// M3 lane 15 r203 (reduced-image screen with the callers 0x9cca0/0x184060/0x184250, all MATCH each run, and 0x48e70
// MATCH in the control; control 965): the particle system's spawn result tested `!= NONE` with the cell loops nested
// under it in place of its `continue` 965 (same code); the zero-spacing arm as `else if (local_15 == arg_3)` with the
// `continue` in a last else 965 (same code); the spacing read as one conditional initialiser 972; the world-bounds
// loop through a bounds element pointer 965 (4573 B, other code); the system guard split into the NONE test and the
// rest, two `continue`s 965 (same code). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 3 r363 (H2M_FAST with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70, all MATCH unless said; control 965,
// aligned 938, masked 744). Head reading: retail holds the region table pointer in EDX, the surface record in ECX (home
// +0xe4), the start face in EDI and the record pointer only in memory (+0x98, zeroed on the NONE arm); ours ECX, EBX,
// ESI and EDI. Forms: the NONE test as `arg_0 != NONE` with the arms swapped 986 (and 0x9cca0 and 0x184060 drop to 15
// each); the record pointer initialised NULL where declared, the NONE arm setting only the surface record, 966; the
// material lookup as one three-part test through the global with no table local 978 (aligned 1019); the table local
// read ahead of the result pointer with one three-part test 962 (a moved declaration); the second table read through
// the global instead of the head's local 965 (aligned 943). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 6 r299 (fast screen with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70, all MATCH; control 965). 0x48e70's
// file is again another lane's this round. Forms: the record and surface pointers declared ahead of the region table
// local 965; each world-bounds row setting the far limit first 965; the enable test written `== false` 965; the
// material table pointer and the result row read as const 965; the effect definition index named once for its NONE
// test and the definition lookup 965 (the same code each). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane GD r31 (24 untried fast trials across 2 batches with 0x9cca0, 0x184060, 0x184250, 0x14a300, 0x48e70,
// 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0 and 0x23a220 all MATCH each run; control 965 at 4590/4590 B,
// fr=0x11d4, +0x7, ins=1000/994, al=917, mk=612; body unchanged): `point_offset_along_vector` on both sample steps
// 964 (4591 B, al=900, mk=598, one point under keep bar), on origin projection only 1009 (4553 B), on both 1005
// (4557 B); `plane_distance_to_point` at origin projection 965 (al=920, mk=610), + origin `point_offset_along_vector`
// 1009; `function_x82e52f` in `function_184447` 965; plain-float `function_184442` early return 966 (4590 B, al=897,
// mk=588) / scale arm first 990 (4563 B, al=886, mk=564); `vector3f_add_scaled` on both forces 986 (4563 B); shared
// inline force helper 1053 (4661 B, fr=0x11e4); inline `bounds_include` helper for all five bounds 987 (4557 B,
// 994/994 ins); direct surface indexing (`local_6->field_2c[local_15]`) 985 (4595 B, al=908, mk=585), direct plane
// indexing 1000 (4605 B), both 1006 (4611 B, al=877); `function_184448` `if/else if` with NULL guard 986 (4573 B),
// + direct surface index 976, + plain-float normalize + sound `lo + hi` 988, + sample `point_offset_along_vector`
// 983, + else arm `local_6` before `local_5` 975, + both 974 (al=893, mk=593), + plain-float normalize 980 (al=873,
// mk=570), + `d - dot` 995 (with else+poav 984), + `bool found` worklist scan 975 (al=892, mk=593). Body unchanged;
// still BLOCKED-BY 0x48e70.
// M3 lane GC r30 (134 untried fast trials across 11 batches with 0x9cca0, 0x184060, 0x184250, 0x14a300, 0x48e70,
// 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0 and 0x23a220 all MATCH unless noted; control 965 at 4590/4590 B,
// +0x7, fr=0x11d4, ins=1000/994, al=803, mk=263; body unchanged). Isolated clean forms on HEAD (no 0x48e70 edit):
// `function_259d0` sample offsets 975 (`mk=266`), + sample `point_offset_along_vector` 972 (`mk=263`), interleaved 992
// (`fr=0x11cc, +0x1d`); `cross3f` / `cross3f_staged` 970 (`mk=256`); `vector3f_negate_ab` 965; `normalize_inline` 982
// (`mk=244`); plain-float `k*k+j*j+i*i` normalize with `j*=inv, k*=inv` 966 (`mk=251`), scale arm first 990 (`mk=242`);
// early velocity+force lookup before `vector3d_from_points3d` 981 (`mk=248`); 2-stmt falloff clamp 975; `powf` 984;
// `vector3f_add_scaled` on Force 1 only 972 / Force 2 only 985; `plane3f u_plane, v_plane` + `plane_distance_to_point`
// + sample `point_offset_along_vector` 979 (`mk=245`); clean HEAD bundles 976 (`mk=221`) / 1101 (`mk=200`); on GC r20's
// 958 lead: + sample `point_offset_along_vector` 964, + `vector3f_negate_ab` 964, + plain-float normalize 960 (`mk=245`,
// under keep bar), + `cross3f` 981, + `function_259d0` 981. Retail structural breakdown (single-file without 0x48e70 edit
// reaches `fr=0x11cc, +0x23, al=580, mk=56` at 984 / 4537 B; restored diagnostic `inline` on 0x48e70 keeps 0x48e70 MATCH
// and improves 0x48ee0 144 -> 136): combining `bsp3d_get_plane` + 3-scalar point/plane transforms + direct `g_440b94`
// axes + `long` edge/vertex/axis indices + `bool` edge-side + hoisted neighbor lookup + `point3f *vertex` + `box2f`
// face bounds after face lookup + `cross3f` + `plane3f u_plane, v_plane` + `function_184441` bounds dot on `point3f *p`
// + `switch` in `function_184448` + `short_rectangle2d` (`short` cell loops, `bottom/right/top/left` zeroing) +
// `point2f` `function_259d0` jitter + `point_offset_along_vector` samples + early velocity/force lookup + single-return
// plain-float `function_184442` (`local_0 = 0.0f` on epsilon branch, eliminating the extra 4-byte slot to hit exact
// `fr=0x11cc` and align all 90 stack slots) reaches 614 (`4590/4590 B, +0x23, al=446, mk=57`; held as a patch), and with
// `vector3f_add_scaled` on Force 1 + worklist init order (`local_14=0` before `local_3`, `local_0[0]` before `local_13`)
// reaches `al=382, mk=38` (`930, 4574 B, +0x23`, 508/524 exact addr-normalized verbatim instructions in the second half
// `470..994`; held as a patch; `+=` plane transform matches all 45 transform instructions up to the 6-register `xmm0..xmm5`
// shift from `xorps xmm0` vs retail `xorps xmm2`). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 8 r293 (fast screen with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70, all MATCH each run, and 0x48ee0;
// control 965, 0x48ee0 144). `inline` on 0x48e70's definition alone on main's body 1014 (4623 B), 0x48ee0 136. Lane GC
// r30's 614 lead re-measured with it 614 (351 aligned rows). On that lead: the per-face bounds by one aggregate
// initialiser 614 (same code); the four bounds statements first in the face pass 615, the aggregate there 615, the
// bounds between the worklist read and the face pointer 614 (same code); the start face through an element pointer
// 620; the plane fetched ahead of the bounds 616 (zero is then created at the top of the pass as retail's, but in XMM0
// and with the four stores behind the flip arms' join). Retail creates zero in XMM2 at the top of the pass with both
// limits still live in XMM0/XMM1 and stores the bounds ahead of the flip branch; the lead creates it in XMM0 after two
// of the stores, which is the whole XMM0..XMM5 shift of the flip and transform rows. Body unchanged; still BLOCKED-BY
// 0x48e70 (`inline` on it is a match-only lead).
// M3 lane GD r39 (93 fast trials across 7 batches: 30 single-file + 63 with restored `inline` on 0x48e70; all 11 peers
// 0x9cca0, 0x184060, 0x184250, 0x14a300, 0x48e70, 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0 and 0x23a220 MATCH
// every run; control 965 at 4590/4590 B, +0x7, fr=0x11d4, al=803, mk=263; body unchanged). Clean single-file edits
// directly on HEAD (no moved `local_33`, no 0x48e70 edit): `local_53 * field_c/field_0` passed directly into
// `vector3f_add_scaled` on both forces 980 (4590 B, fr=0x11d4, second-half zero in xmm7), + inlined sample
// `point_offset_along_vector` 997 (4563 B, fr=0x11cc), + scale-arm-first plain-float normalize 997 (4551 B). Single-file
// structural bundles (with `do/while` carryover and moved `box2f`, not kept: shrink 37..52 B below retail's 4590 B):
// `do/while` carryover 909 (4542 B, fr=0x11cc, +0x23), + scale-arm-first plain-float normalize 869 (4540 B, mk=119),
// + `box2f` after `bsp3d_get_plane` 870 (stores move past `jns` join while 0.0f still takes xmm0), `box3f` + inlined
// sample `point_offset_along_vector` 855 (4550 B, al=509), `std_ab` cross + `plane_distance_to_point` 867 / 875 / 877
// (4538..4553 B, al=486, mk=94, second-half zero in xmm7), `cross3f` + `f1/f2` expr 925 (4537 B). With restored
// diagnostic `inline` on 0x48e70 (held as patches): passing `local_53 * local_52->field_c` and
// `local_53 * local_52->field_0` directly into `vector3f_add_scaled` (dropping `local_53 *= ...`) + inlining
// `((real)local_44 + jitter.x) * local_38` into `point_offset_along_vector` (dropping `local_46`/`local_47`) +
// scale-arm-first single-return plain-float `function_184442` + `bottom/right/top/left` zeroing locks all 8 second-half
// XMM regs (`0.0f` in xmm7, `local_51.i` in xmm3 across Force 1 -> Force 2 and reloaded into xmm3 after Force 2 `pow`)
// to 511/524 verbatim instructions in lines 470..994 (`h2=13`); `3scalar_pe_d` (`+=` on `arg_1->i/j/k`) matches all 34
// plane-transform `i/j/k` instructions; standard `a->j*b->k - a->k*b->j` cross moves `local_17.i` into retail's xmm4;
// `dot3f` for `u_plane.d`/`v_plane.d` + `plane_distance_to_point` in the bounds loop matches retail's `(k*z+j*y)+x*i`
// order (`mk=52` across 994 insns at 869 / 4574 B, `al=273, h2=16`). Best match-only leads with restored `inline` on
// 0x48e70: `std_ab` + inline origin + `plane_distance_to_point` bounds + `f1/f2` expr + `poav` samples 398 (4590/4590 B,
// fr=0x11cc, +0x23, al=256, h1=230, h2=26, mk=91; with `point_offset_along_vector` origin + `f1/f2` `vector3f_add_scaled`
// 494 at 4575 B, mk=78; `f1/f2` `vector3f_add_scaled` 550); `std_ab` + `dot3f` + `plane_distance_to_point` origin/bounds
// + `f1/f2` expr 769 (4590/4590 B, fr=0x11cc, +0x2b, al=246, h1=233, h2=13, mk=62; with dot helper 770 at al=244, h2=15;
// with swapped `local_15 != arg_3` 871 at h2=12). Remaining blockers on the leads: head ECX/EDX swap (`local_4`/`local_6`)
// + unfolded `lea eax, [eax+edi*8]; movsx eax, word ptr [eax+6]` at 0x1844b1 (pointer renames and `s_184440 const &`
// leave both unchanged: 869, mk=52), and first-half XMM 5-clique coloring (`0.0f` in xmm0 vs retail xmm2; `k,j,i` plane
// locals, `box2f` at loop top and 6-stmt `local_3` all keep xmm0: 862..870). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 6 r302 (fast screen with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70, all MATCH each run; control 965).
// On main's body, head forms: the worklist's first entry stored ahead of the count's initialiser 965; the global record
// view read ahead of the enable test 970; the material pool pointer declared in the outer block 962; the material
// lookup as one test with the pool global read at both uses 978; the worklist count and cursor as `short` without
// casts 969 (4595 B). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 13 r214 (fast screen with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70, all MATCH unless noted, and
// 0x48ee0 144; control 965 at 4590 B, first +0x7). On main's body, head forms: the NONE arm written `local_5 = NULL;`
// ahead of the default record 965 (same code); `local_5` initialised NULL at its declaration with a one-statement NONE
// arm 966; the record test inverted (`arg_0 != NONE` arm first) 986 (0x9cca0 and 0x184060 lost in the screen); the
// material's tag index read once into a named long for its NONE test and the lookup 965 (the head's scratch registers
// rotate, same count); the start face through an element pointer ahead of its plane index 965 (same code); the bounds
// reset as a do/while 985 (4570 B). None lower. Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane GA r112 (35 untried fast trials + 1 lead repro; fast screen with 0x9cca0, 0x184060, 0x184250, 0x14a300,
// 0x48e70, 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0, 0x23a220 all MATCH each run, and 0x48ee0 144 -> 136 when
// 0x48e70 is inline; control 965 at 4590 B, +0x7). On main's body (12 untried): 6 explicit world-bounds assignments
// 960 (4590 B, -5 under keep bar); byte-offset start face, point-first origin, `<` bounds, ternary bounds, named
// force-product locals and `a*b - a*b` cross each 965; `local_38 > 0.0f` 969; `short` worklist `while` 969; sound
// midpoint loop 984 (4573 B); inline force products 987; nested positive particle guards 991. On restored `inline`
// `0x48e70` diagnostic lead (repro 931 at 4609 B, fr=0x11cc, +0x23; 23 untried): `cross3f` 670 (4593 B); inline origin
// + `dot3f` plane `d` 756 (4590/4590 B, fr=0x11cc, al=280; with late `local_4` 788); `d - dot3f` origin 845 (4621 B,
// fr=0x11d4: dropping one `0.0f` use moves `0.0f` from xmm0 straight to xmm4, confirming 5-clique live-range priority
// causes xmm0 vs retail xmm2); inline-mul forces 921; `!(n <= 0.0f)` side 923 (4590 B); unary flip 925; inline origin
// 929 (al=268, mk=119); `dot3f` plane `d` 929 (h2=22); late `local_4` 930 (h1=267, h2=23); `k,j,i,d` / `d,i,j,k` flip
// orders 930 / 936; tag-block helper, `local_6`-first, `hi`-first `box2f` and `box2f` helper each 931; `y`-first and
// top 4-stmt `box2f` each 932; no `local_4` 933; `k,j,i` plane transform 946; 2-pass `box2f` loop 982. None unfolded
// `lea eax, [eax+edi*8]` at 0x1844b1 or colored `0.0f` in xmm2. Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane GD r51 (22 untried compiled fast trials + 1 lead769 repro across 2 batches with 0x9cca0, 0x184060, 0x184250,
// 0x14a300, 0x48e70, 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0 and 0x23a220 all MATCH each run, and 0x48ee0
// 144 or 136 under restored `inline` on 0x48e70; control 965 at 4590/4590 B, +0x7, fr=0x11d4; body and 0x48e70
// unchanged): clean single-file trials on HEAD (no 0x48e70 edit): `bsp3d_get_surface` byte-offset helper 965 (same
// code); `plane_from_point_normal` + `plane_distance_to_point` bounds 978 (4590 B, fr=0x11dc); `+=` 3-scalar plane
// transform 977 (4557 B, fr=0x11cc, +0x1d); `plane3f` + `dot3f` + `plane_distance_to_point` bounds 984 (4573 B,
// fr=0x11dc); `switch` in `function_184448` 986 (4573 B); `switch` + inlined sample `point_offset_along_vector` 1000
// (4555 B, fr=0x11cc); single-return plain-float `function_184442` 1002 (4542 B, fr=0x11cc). On GD r39's match-only
// `lead769` (repro 769 at 4590 B, +0x2b, al=239, mk=63 with restored `inline` 0x48e70): `plane_from_point_normal`
// helper (`out->n = *n; out->d = dot3f(&out->n, pt)`) reaches 329 (4590/4590 B, fr=0x11cc, +0x23, al=229, mk=69,
// h1=219, h2=19, locking 379 consecutive bounds+sample instructions verbatim; single-file without 0x48e70 edit 798 at
// 4552/4590 B, fr=0x11cc, al=287, mk=99; held as a patch); on that 329 lead: returning `plane3f *` 329 and Force 2
// `field_0 * local_53` 329 (same code each); inline origin 374 (4590 B, al=245); `cross3f` 859 (4573 B, al=267,
// mk=56); `dot3f(n, pt)` 867 (4590 B, al=357). Also on `lead769`: `bsp3d_get_surface`, unary `-` origin, and inline
// `-plane_distance_to_point` arg each tie 769; 3-arg plane transform 782; `k,j,i,d` plane statement order 788; bounds
// loop without `point3f *p` 788; `!(n <= 0.0f)` side 890; `get_surface_material` helper 1043 (4525 B). Body unchanged;
// still BLOCKED-BY 0x48e70.
// M3 lane GD r56 (24 untried compiled fast trials across 2 batches with 0x9cca0, 0x184060, 0x184250, 0x14a300,
// 0x48e70, 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0 and 0x23a220 all MATCH each run, and 0x48ee0 144 or 136
// under restored `inline` on 0x48e70; control 965 at 4590/4590 B, +0x7, fr=0x11d4; body and 0x48e70 unchanged): clean
// single-file trials on HEAD (6, no 0x48e70 edit): swapped Force 1/2 multiply operand orders, worklist seed ahead of
// world-bounds loop, and sound midpoint `0.5f * (lo + hi)` all tie 965 (4590 B); 4-statement `local_33` init 969
// (4595 B, al=829, mk=424); `else` `inst` local 974 (4573 B); edge-loop `bool` + hoisted neighbor + vertex ptr 990
// (4615 B, al=796, mk=417). On GD r51's match-only `329` lead with restored `inline` on 0x48e70 (18): pointer-add
// start surface, 4-statement `box2f`, file-local 2D or 2D+3D bounds-invalidation helpers, and `const` `local_4`/
// `local_6`/`local_16` pointers all tie 329 (4590 B, fr=0x11cc, al=229, mk=69); `box2f` first inside `do` 330
// (al=240, mk=69); `materials` local ahead of start surface 347 (al=244, mk=82); `box2f` after plane transform 385
// (al=274, mk=76); Force 2 direct `dir * scale` (with `f2_s` local or `local_53 *=`) 777 (4590 B, +0x2b, al=241,
// mk=87), both Force 1/2 direct 761 (al=304); no outer `local_4` 779 (al=245); `const zero = 0.0f` inside or before
// `do` 818 (al=242); inline plane flip (no `bsp3d_get_plane`) 930 (al=262); `real_bounds local_33[2]` 2-iter loop 964
// (+0x2b, al=255); `box2f` moved to bounds loop 976 (4590 B, al=282, mk=67: snaps `xorps` to line 75 ahead of `movsx`
// while keeping `xmm0`, confirming `0.0f`'s `xmm0` vs `xmm2` coloring causes the delay past `0xa0`/`0xa8`); swapped
// `arg_0 != NONE` 978 (4573 B). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane GD r59 (48 untried compiled fast trials across 3 batches with 0x9cca0, 0x184060, 0x184250, 0x14a300,
// 0x48e70, 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0 and 0x23a220 all MATCH each run, and 0x48ee0 144 or 136
// under restored `inline` on 0x48e70; control 965 at 4590/4590 B, +0x7, fr=0x11d4; body and 0x48e70 unchanged):
// Clean single-file trials on HEAD (9, no 0x48e70 edit): two-use start-surface pointer replacing `local_7` at head and
// edge loop 957 (4590 B, al=841, not kept: spills pointer and reloads in edge loop, worse alignment); direct
// `local_6->field_2c[arg_3].field_6` at both uses 997 (4608 B, fr=0x11cc); two-use start-surface pointer at head only
// 974 (4573 B), + dropping `local_22`/`local_23`/`local_24` with a two-caller 2D-projection helper 976 (4590 B,
// fr=0x11cc, al=751); projection helper alone 983 (4590 B, fr=0x11cc, al=732); template tag-block `operator[]` 1077
// (4672 B); inline material-element helper 978 (4590 B); `cross3f_staged` + left-product scaled-add helper 976 (4592 B);
// combined structural lead without `inline` on 0x48e70 776 (4553/4590 B, fr=0x11cc, al=267, mk=94, not kept: 37 B short).
// On GD r51's match-only `329` lead with restored diagnostic `inline` on 0x48e70 (39 trials; held as a patch):
// dropping `local_22` (`g_440b94[local_21 * 2 + positive]` directly) snaps the head `ECX`/`EDX` assignment and every
// integer register in the outer `do` loop and vertex preheader to retail verbatim (`off=+0x6e`, `al=190`, `sc=739` from
// 1-line shift); adding a two-caller 2D-projection helper (evaluating both coordinates before storing) locks all 50
// vertex-projection instructions verbatim (`al=191, mk=59`, `sc=778`); adding a two-use start-surface pointer at the head
// (`local_7` and `local_8` both reading `field_6` through `&local_6->field_2c[arg_3]`) reproduces retail's unfolded
// `lea eax, [eax + edi*8]` at 0x1844b1 and locks all 76 entry/head instructions verbatim through `+0x168`; adding
// `local_53 *= local_52->field_0` on Force 2 + `plane_distance_to_point` distance local before `0.0f - dist` (or 3-arg
// `function_184446` with `d` local) reaches `4590/4590 B, fr=0x11cc, off=+0x168, al=178, mk=45` (`sc=676` from one
// alignment `nop` shift at the particle-system loop; 508/514 second-half instructions verbatim; single-expr
// `function_184446` `al=186, mk=49`). Other 329-lead trials: start-surface pointer at head+edge 823 (`lea` unfolded,
// pointer spilled), direct head+edge 652, tag-block `operator[]` 1070, cross-file `point2f_set` 979, `short local_7`
// 484, `local_6` declared first / function-scope `plane3f`+`box2f` / `plane3f` before `box2f` / swapped cross /
// left-product scaled-add all tie 329, inline material-element helper 778, `cross3f_staged` 859 (`mk=56`), `plane.i * x`
// origin 779, `k,j,i` plane capture / unary origin / hi-lo `box2f` 686/686/683, `fabs` `k,j,i` 699, `if` positive 841,
// `vector3f` plane copy 957, mid `box2f` 725, swapped `local_15 != arg_3` 688, inline origin 683/707, hi-lo world
// bounds 690, `function_184441` on `u`/`v` planes 681, both Force 1/2 `*=` 684. Only the first-half XMM 5-clique
// (`0.0f` in `xmm0` vs retail `xmm2`) and `inline` on 0x48e70 remain. Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 5 r310 (H2M_FAST with 0x9cca0, 0x184060, 0x184250, 0x14a300, 0x48e70, 0x173fd0, 0x175180, 0x175430,
// 0x188dd0, 0x1895f0 and 0x23a220, MATCH each run; control 965, aligned 938): the axis pair through a pointer to its
// g_440b94 row 974; the axes at each use with the lookup table pointer declared ahead of the index test 971 (4595 B);
// the worklist cursor's increment in the for header 957 (positional only: aligned 938 -> 969; not kept); the bounds
// tests written value-first 965 (same code); local_27 bumped after the neighbour append 964 (aligned 997); the edge
// walk ending on local_16->field_2 with no copy 978; the append test with its NONE test first 971; the other edge side
// as `1 - local_29` 969 (4573 B); the projected lo tests ahead of the hi tests 965; the append's two face-field tests
// swapped 965; the world-bounds updates ahead of the projected ones 984 (4573 B). Still BLOCKED-BY 0x48e70. Body
// unchanged.
// M3 lane 11 r226 (H2M_FAST with 0x9cca0, 0x184060, 0x184250, 0x14a300, 0x48e70, 0x173fd0, 0x175180, 0x175430,
// 0x188dd0, 0x1895f0 and 0x23a220, MATCH each run; control 965, aligned 938 / masked 455): the material table read
// through its global at both uses (no local_10) 978; the world-bounds initialisation walking a bounds pointer 1000
// (4570 B); the local_52 record taken once ahead of the worklist 986; the particle location set ahead of the
// cell-size read 985 (4605 B); the effect index in a local for its NONE test and lookup 965 (other code, aligned 943).
// Still BLOCKED-BY 0x48e70. Body unchanged.
// M3 lane 4 r326 (H2M_FAST with 0x9cca0, 0x184060, 0x184250 and 0x48e70, all MATCH each run; control 965, aligned
// 938, masked 454). `inline` on 0x48e70's definition alone 1014 (4623 B; 0x48ee0 then 136). Lane GD r59's saved lead
// with that `inline` 676 at 4590 B (aligned 183, masked 45), without it 773 (4553 B); left on it: the plane-flip
// block's register clique (retail: zero in XMM2 at the loop top, plane i/j/k/d in XMM4/1/0/3), the u/v plane block's
// XMM schedule, one loop pad and one constant-load order. The plane j/k values (priority 318) rank below the fabs
// block's (332 to 400); a forced-ranking search over 10 decisions (best 669) and over j's priority alone (677) found
// no single decision. Forms: the edge cursors (local_25/local_26) typed long 970 (4573 B); the dominant axis
// (local_21) typed long 995 (4557 B); the table row (local_22) typed long 974; the worklist seed stored ahead of the
// count's declaration 965 (masked 452; statement order); the cursors and the row long 982 (4605 B). Body unchanged;
// still BLOCKED-BY 0x48e70.
// M3 lane 2 r220 (fast screen with 0x9cca0, 0x184060, 0x184250 and 0x48e70, all MATCH each run; control 965): the sample's
// 2D point (local_48) set by two member statements 965; the zero-velocity copy (local_51) taken at the top of the
// sample body, ahead of the sample point 967; the four empty-cell bounds cleared by four statements 965; the sound's
// compressed forward set ahead of its position 965; the falloff record pointer (local_52) declared ahead of the velocity
// copy 969 (4595 B). Body unchanged; still BLOCKED-BY 0x48e70.
// M3 lane 13 r223 (fast screens with 0x9cca0, 0x184060, 0x184250, 0x14a300 and 0x48e70, all MATCH each run). 0x48e70's
// definition now carries `inline` (with it 0x48ee0 matches byte for byte in the plain check), so this body reads 1014
// at 4623 B where it read 965 at 4590 B: retail's reloads of the inverse spacing and both clamp constants after each
// 0x48e70 call are now here, and aligned with branch targets and addresses masked 307 rows agree where 290 did (699
// unmatched where 710), but the body is 33 bytes longer than retail's and every later row shifts, so the positional
// count rises. The earlier lines' BLOCKED-BY 0x48e70 is lifted. Forms on today's state: the face plane through the
// existing bsp3d_get_plane 1018 (4629 B); that with the axes read from the table at each use 1050 (4650 B); the axes
// alone 1052 (4654 B); the per-face bounds declared at the face-loop top 1012 (4623 B; a moved declaration, not kept),
// with the getter 1012 (4629 B), with the axes 1051, with both 1043 (4650 B); lane 11 r131's structural lead with the
// getter (held as a patch; match-only forms) 900 at retail's 4590 B, where it read 952 without the keyword. Body
// unchanged.
// M3 lane 1 r237 (H2M_FAST with 0x9cca0, 0x184060, 0x48e70 and 0x48ee0, all MATCH each run; control 1014 at 4623 B).
// Per-call segments against retail: head to the first call 561 instructions where retail has 546, the cell block
// between the two 0x48e70 calls and the inside test 136 where retail has 147, the next block 97 where retail has 88.
// Retail stores the four face bounds at the top of each face iteration: the face bounds declared there (constant
// initialiser) 1012 at three placements (ahead of or after the cursor read, after the plane local; stores aligned,
// under the bar); the in-plane axis through the existing cross3f (normal, edge) 1025 (4635 B); the start face's plane
// distance through the existing plane_distance_to_point 1014 (same code); that distance named in a local before its
// negation 989 (4607 B; a one-use call result, match-only: lead), also with the bounds at the loop top 989; the axis
// pair typed long 1037 (4643 B); the foot point through the existing point_offset_along_vector 1034 (4647 B), with the
// distance helper 1034, both in one call 1028. Body unchanged.
// M3 lane 1 r239 (H2M_FAST with 0x9cca0, 0x184060, 0x184250, 0x48e70 and 0x48ee0, all MATCH unless noted; control
// 1014 at 4623 B; aligned 699, register-and-slot-masked 274). Re-measured on the 0x48e70 `inline` state: the two edge
// planes as plane3f locals (normal copied, d from 0x184441, the projection loop subtracting d) 1000 (4619 B, frame
// 0x11dc, aligned 719, masked 262: further from retail's frame, a type picked by score, lead only), with the sample loop
// reading the planes' normals too 1001; the projection loop's counter typed long 987 (4607 B, aligned 696, masked 276:
// no retail evidence for that counter's width, lead only); the vertex count typed long (retail keeps it as a dword at
// +0xb8 and steps it with `inc esi`) 1086 (4674 B), with the long loop counter 1027 (4642 B), both lose 0x9cca0 and
// 0x184060 (15 each); the sample point written as one sum per row 1024 (4531 B); the projection dots through 0x184441
// 1014 (4629 B). Body unchanged.
// vector3f_assign on the rotated normal from a copy 1014, directly or with saved distance or named rows 977
// (12 padding bytes), through a local normal before or after distance 1016. Setting the input normal 995
// (0x11dc), input point 973, both 1001. Using the setters on output too 995/973/1001. bsp3d_get_plane with
// direct normal output 976, normal input 979, both inputs 1020. real_point3d_set on output from the scaled
// copy, a scale-or-copy choice or three results 1014/1005/1014, with direct normal output 977/985/977. Direct normal
// output and point input 1028. NOT kept: larger frame, shorter body or combined changes.
// M3 lane 6 r317 (H2M_FAST with 0x9cca0, 0x184060, 0x184250, 0x48e70 and 0x48ee0, all MATCH each run; control 973 at
// 4594/4590 B, +0x1d). Head reading: retail loads the start face into EDI before the first test, stores the NULL
// instance straight to its home (+0x98) in the NONE arm, keeps the list in ECX and forms the start face's address
// with an unfolded `lea` before its group read. Forms: the worklist membership search as a for loop with a break
// 973 (same code); the worklist append as a store then a separate count increment 973 (same code); the start face's
// foot point read through a pointer to the source point 978 (4590 B); the world-bounds updates through a pointer to
// the vertex 979; the sound position through the existing real_point3d_set 973 (same code). Body unchanged.
// M3 lane 8 r311 (H2M_FAST with 0x9cca0, 0x184060, 0x184250, 0x48e70 and 0x48ee0, all MATCH each run; control 973 at
// 4594/4590 B, +0x1d). Forms: the instance arm's surface list indexed through the instance table's own field rather
// than the record pointer 973 (same code); the edge's far side as `field_8[0] != local_15` 987; the world-bounds
// initialisation as six statements 976 (4590 B); the unflipped plane copied by four member statements 983 (4549 B);
// the sound block behind an early return 973 (same code). Body unchanged.
// Shared rotation and dot 1006, with bsp3d_get_plane 993 (0x11c4). Two projection planes and the shared
// origin and cross 979 (0x11d4). All plane distances 1006, with cross and origin 1007. Direct axis
// reads on that 1018, with boxes and grid 1005. Boxes and grid alone 1033, point steps 979, velocity
// sums 977, range draws and both operations 1008. All shared geometry and sample operations with the
// original setup 1046, plus shared material and particle lookup 1047. The lookups alone 976 and 996.
// A 16-byte vertex record 973, with the shape constructor's edge and count types 994. On the geometry
// form with the typed walk and Boolean side 1037, seeded do/while 1015, both lookups 1017. The face
// reaches EDI and the instance +0x98, but EBX holds the instance through the material count test.
// particle_direction_squared_2b with the exact root 978, with scale_particle_vector_2b too 978,
// either scale helper alone 973, normalize3d 1018. On the full walk, particle math 943 (4613 B),
// normalize3d 953 (0x11c4). Unscaled point draws 990, with particle math 988 or normalize3d 989.
// decal_project_point_17d9a0 at both sites 996, full walk 985, with particle math 983 or normalize3d
// 994. With the earlier 424 form 845, restoring the setup and clear order and clamp 1013. NOT kept:
// the 424 form held as a patch moves the bounds, neighbour, velocity and effect setup, flips a clamp,
// changes the normalization and switches the tag tests. The shared draws alone give 968 at 4590 B,
// under the keep threshold. Separate grid rectangle 1038, face box 973, world box 976, side bit 989.
// bsp3d_get_plane alone 984, range draws with the two point offsets 975.
// M3 lane GB r122 (60 compiled untried fast trials across 6 batches with 0x9cca0, 0x184060, 0x184250, 0x14a300,
// 0x48e70, 0x48ee0, 0x173fd0, 0x175180, 0x175430, 0x188dd0, 0x1895f0 and 0x23a220 all MATCH each run; control 973 at
// 4594/4590 B, +0x1d, al=791, mk=399): reached 424 (-549 pts; full plain check 12665 matched, 0 lost, 0 other functions changed,
// exact 4590/4590 B, frame 0x11cc, +0x23, al=263, mk=85), HELD, body unchanged here: replaced hand-written plane
// transform/dot/cross/offset/force/random math with existing shared helpers (matrix_transform_vector, dot3f,
// bsp3d_get_plane, plane_distance_to_point, point_offset_along_vector, cross3f, vector3f_add_scaled symmetrically on
// both forces, function_259d0), real box3f/box2f/plane3f/short_rectangle2d/point2f types, bool faces_forward dropping the
// cached short axes, do-while worklist, tag-group switch in function_184448, arg_1 > arg_0 PIN test, and early
// velocity/effect setup matching retail 0x185270..0x1852a0. Other trials on this base: 3-scalar plane transform with +=
// split 425 (4590 B, mk=97; with 3-scalar point transform 425, with HEAD real_point3d_set 427); single-expr 3-scalar
// plane transform 843 (4590 B, al=260, loop pad shifts tail by 1 insn); symmetric local_53 *= + vector3f_add_scaled
// 567 (4569 B); raw *= force updates 597; plane_distance_to_point origin 854/843; original cross 829; word edge
// cursors 469; original if/ternary function_184448 747; original vector3f-copy function_184446 990 (frame 0x11d4);
// late velocity/effect setup 470 (4593 B); box2f initialized after planes 927; transform4x3f_apply_point 1236 (4318 B,
// out-of-line); normalize_inline 911 (frame 0x11d4); while worklist 857 (4568 B); cross3f_staged 844; asymmetric
// force/surface-pointer trial 312 (4590 B, al=202, mk=84; NOT kept: hand-reload mix and asymmetric forces).
// Held because the 424 form mixes real forms (the shared helpers, types and widths) with match-only ones (the early
// velocity/effect setup moved ahead, the clamp test written arg_1 > arg_0, the normalize test flipped with its arms
// swapped), which are kept only inside a byte match. Next: the same form without those three, kept if it scores
// below 973.
// At +0x1d the surface goes into ESI before the EDI save. Retail saves EDI and uses it
// for the surface. Material via c_type_47f957, s_tag_block_entry or the global table
// 973/973/976, with global_material_get 976/976/979. Both reads through the initial surface
// 974 for all three. Restoring the three changes above on 424 gives 937 (0x11d4, 4632 bytes).
// With bounds, neighbour, cell clears and scaled draws back in order 934 (0x11cc, 4598 bytes),
// original tag and worklist flow too 968 (4614 bytes). NOT kept: order, grouping and length.
// In-place function_2477b1 with original distance or dot3f 978/979, on restored flow 1054,
// on 424 990. magnitude3d or sqrt of length_sq3f 987, vector3f_rotate_into_axes 983.
// On restored flow magnitude3d 971, axis rotation 1021. The 1054 and 1021 use ret 0xc,
// both callers 15. function_259d0 in function_184447 968, under the keep threshold.
// On 424 the typed material with both initial reads gives 355, with global_material_get 397.
// Cursor before world bounds and seed before count 347 at +0x4e. Geometry at +0xf4 for +0xe4,
// second plane at +0xe4 for +0xe8. Zero in XMM0 after two bounds stores for XMM2 before them.
// Returning projected points, planes or both by value 988/936/1118, points with magnitude3d 988.
// Output helpers with the table row cached for projected points 995, planes alone 792,
// both 979. On both, instance after mesh 1003, vertex record or function_184441 979,
// origin distance local 1002, both force weights scaled first 995, vector3f_rotate_into_axes
// 1037, row helper with named results or direct setter 996, scaled axes 999 (0x11c4).
// On 347 the direct axis table in the point helper scores 360, with both helpers 786. Reading
// both vertex coordinates before the stores 342. Keeping the transform after the mesh lookup
// 329 at +0x14d, with both helpers 791. On 329, reading both coordinates first 355, direct
// point helper 365, plane helper 798, scalar rotation sums 335, cross3f_staged 355, both force
// weights scaled first 507. Naming the origin distance ties 329 with all 76 entry rows through
// +0x168. Absolute components at each use 592, in a vector by initializer or setter 896/901.
// One helper for the axis and side gives 235. It gets the zero into XMM2 at 0x1845a7 and the
// plane into XMM4/1/0/3. Geometry returns to +0xf4. The rotation starts with up for forward.
// On the transform pointer, row sums with named or direct setter inputs 907/918, scaled axes
// 904. On 235, running sums with scalar inputs 185, earlier coordinate reads 214, direct
// projector 219, named origin distance 657. Sums with both reads 158 at +0x508, 994 instructions.
// Plus origin distance 684, plane helper 185. After the scan there is an extra compare and jump.
// Membership helper 562, found flag 549, index >= count or for with break 158. The first two
// remove that test but move the geometry and plane. Row sums with the projector 201, with
// membership helper 545, flag 559, index >= count 201, named distance 275, second weight first 199.
// With the projector and membership helper, naming the origin distance 111, function_184441
// or dot3f 115, original arithmetic 711, separate second scale 543. With the found flag
// 84/67/67/711/558 respectively. The 67 has the vertex and scan blocks, with 994 instructions
// and 4590 bytes. First difference +0x90, geometry at +0xf4, second plane at +0xe4.
// decal_project_point_17d9a0 ties 545/559/67, point2f_set ties 67. On 67 a plane output
// helper with dot3f or function_184441 92/90. With the named distance 84, flag alone 543.
// With the membership helper 558. Declaring both planes first, naming the geometry or
// renaming the two planes 67. function_184441 on both copied normals 65, still at +0x90.
// With the shared projector and copied normals, setting a duplicate to NONE 551 (geometry
// and both planes in place), opposite flag 65, append helper 634. Surface table per pass 622,
// named neighbour 622, neighbour test helper 618, all three first at +0x2ca. Typed vertex
// 65, cross3f_staged 88. NOT kept: one-caller helper, flag, moved setup, row sums and order.
// With NONE on a hit, plane_distance_to_point for the origin 111, named 557, function_184441
// 551. With a plane output helper on the 111 or 551, 67/543. The latter keeps all three slots
// and the matrix sums but falls through to the bounds loop with x+y first. function_184441
// for the plane output ties 543, for bounds on 551 ties 551.
// On 551, saving d with the three rotation inputs gives 30 at +0x2ca. The matrix adds x
// before scale*d, origin loads x for a register copy, both bounds start with y/z exchanged,
// six reloads after the first power differ. A distance sum without saving d gives 49, original
// arithmetic in point_offset_along_vector 777, second force weight multiplied first 561.
// With d saved, the sum gives 543, single expression 92, function_184441 on position or
// scale*d last 30. Scaling d on input gives 22 at +0x5ae. All matrix instructions agree.
// decal_plane_17d9a0 for both planes on 30 gives 49.
// On 30, function_184441 on both bounds ties 30, running sum inside it 88, expanded origin
// 755. dot3f on the copied normals 22 at +0x2ca, with both bounds in the right order.
// Scaled d and dot3f for both copied normals give 14. The x product at +0x5c8 loads x into
// XMM6 for a multiply by XMM4. Retail copies XMM4 first, one byte shorter. The first eight
// differing rows end at the padding. Six are reloads after the first power call.
// On the scaled d form at 22, decal_plane_17d9a0 41, plane_distance_to_point or dot3f at
// origin 566/22, named plane distance or named dot minus d 78/614, projection helper 119.
// Source point pointer 136 (register copies on all three products), named dot terms 545,
// running sum 80, function_184441 for bounds 22, paired coordinate helper 615, indexed points 561.
// rotate_projection_plane on the original, restored flow and 14 gives 986/965/569.
// The 965 is 4613 bytes. decal_plane_17d9a0 alone on the original 976, with that rotation
// 1002. NOT kept: frame, length and grouping. Both existing callers still match.
// On 14, point first for all products or just z and y, dot3f for the origin, or negation
// instead of subtraction all tie 14. A z and y subtotal 543, a pointer in the origin branch
// or through both uses 568/552. In-place origin on a copy 752.
// Named negative distance 583, projection helper with function_184441 121, cross3f_staged
// 76, plane_distance_to_point on the origin 566.
// Two typed strength/radius/exponent records alone tie 973, a weight helper 977, an
// application helper 988.
// On 14, fraction before clamp 245, typed records 14, weight, fraction after power and
// application helpers 579/626/577.
// Multiplying both weights first 194, original component additions 276, vector3f_scale to
// normalize, normalize3d on the direction or length_sq3f all 14. One velocity helper stays
// out of line at 1567 (4007 bytes).
// On 14, planes by value 774 (0x11ec). Taking both distances from the input axes before
// or after copying gives 813 (0x11cc, 4542 bytes). Both forms get all six reloads in order.
// vector3f_assign on both normals 973 (0x11bc).
// Both decal_plane_17d9a0 calls in one helper 78, output helper using its input for d 814,
// direct plane initializer 813, initializer returned by value 813 (0x11ec).
// Original axes for sample steps or bounds 698/767, function_184441 on those axes for d
// 813. Both distance and sample steps on those axes 825.
// Separate normal copies and distances, stepping along the copies or the input axes, give
// 239/739 with dot3f and 237/741 with function_184441.
// The 14 is held as a patch (4590 bytes, 994 instructions, 0x11cc, first +0x5ae).
// NOT kept: one-caller helper for the axis and side, order of the worklist, bounds and
// velocity setup, rotation sums, clamp and normalize tests, mixed material reads and
// duplicate marked NONE. After the first power retail reloads distance, k, one, zero, j, i.
// This form reloads k, j, i, distance, one, zero.
// On the held 14, dot3f with the point first and the normal second for the origin gives
// 6 in both checks (4590 bytes, 994 instructions, 0x11cc). The x product at 0x184a08 and
// all padding agree. Only the six reloads at +0xf81 differ, in the order above.
// Held as a patch. NOT kept: the one-caller axis helper, worklist and setup order, rotation
// sums and tests still require a match. The full image also loses 0x185be0 (2 at +0x21c,
// xorps xmm6 before loading 1.0f into xmm4). No other score changed.
// Other trials on 14: both normals before either distance, declaring each at its copy,
// dot3f in both bounds, point first in both plane dots and memcpy for both copies all 14.
// Separate distances 67, first plane before cross 716, aggregate normals 604, plane array
// 693. Common origin pointer, named distances and paired distances before stores all 614.
// Paired coordinates with point2f_set 616, both planes in one helper 41, with edge and cross
// 1270. Naming the origin dot or the signed shift 564/614, d minus dot 606, normal pointer
// 564, contact reference and plane distance 579. Helpers choosing the origin, projecting
// from the event or returning a signed offset 104/77/76. Named plane distance with normal
// pointer 625, contact pointer with plane_distance_to_point 194, contact reference with
// dot3f and shift 570. Origin via vector3f_add_scaled 14, real_point3d_set 313, first vertex
// arm first 78, seed comparison 561. Named x product 543, x scaled after y and z 57, saved
// components 76, scaled separately 543, running sum 541, basis_dot_xzy 16, point first
// on the x term alone 14.
// On the held 6 the first power still restores k, j, i before distance, one, zero.
// Using just the original edge or cross for d 757/710, bounds 709/662, steps 727/124.
// Copying the edge before cross 6, using the copy for cross 732, with d first 761,
// cross plane first 73. Both normalize3d calls 6, direction and distance from both
// pairs of points or just the sample 627, paired outputs 609, normalized output
// copy 940, separate displacement 979. Distance, direction or both declared first
// 6, force lookup before velocity 64 or after subtraction 211.
// Exponent once 651, radius once 559, both 684, named strengths 631. Conditional
// powers 6, new result or two branches 946, zero first 945. Helpers for exponent,
// curve, linear part or clamp and exponent 941/638/610/676.
// function_11f771 on world bounds 610, indexed 545, polygon helper 1209.
// function_11f770 gets the six reloads in order at new offsets, extra call (1441,
// 5134 bytes). Projected point fields or initializer 614, point2f_set 616,
// function_11f5f0 618, projection and bounds together 65 or with function_11f771
// 628, immediate x update 558. World helper with real_point3d_set on the center 41,
// with normalize3d 610, with normalize3d and decal_plane_17d9a0 41.
// Grid helper 620, corner or scale helpers 610, clamped box 719, coordinate first 6.
// PIN_126660 on grid, forces or both 33/50/75. Direct function_259d0 or point
// initializer 6, computed offsets 785, scaled pair 620, draws at each step 792,
// paired draws helper 610, common offset helper 797, both draws before origin 67.
// function_11f770 per point 804, with function_11f5f0 783. Inline both boxes
// per vertex 22 or per polygon 14, world after distances 598, first step from
// origin 728. Immediate rounding via box, clamped value, scaled value, corners,
// successive scale and clamp or one reused value 708/699/620/700/717/714.
// Velocity helper with output or emission 616, by value 940 (ret 0xc and both
// callers differ), forces from points 627 or direction and distance 634. Direct
// conditional weights 942, exponent test 6, powf 52, implicit shortening or
// strength first 6.
// magnitude3d alone or with vector3f_scale 6. Returning from the scale arm 530,
// early zero 699. sqrtf on length_sq3f or dot3f 52, normalize_inline 503. The
// 530 and 503 reload distance and k first, then j, i, one, zero, but split the
// length and result across two slots (0x11d4 frame). Separate vector3f_scale
// and vector3f_add in place on the radial vector 547 or on both contributions 315.
// Single return with the result set before scaling 717 using either value for
// the reciprocal, after 713, zero default 718.
// Short vector first 108, conditional result 528, named reciprocal 6. On the
// original body function_11f771 alone 979, function_11f5f0 alone 982, both 976.
// The 6 is held as a patch. NOT kept: one-caller axis helper, worklist and
// setup order, rotation sums and tests still require a match.
// AC714 on the held 6. Unit divided in place for length or spacing, or a common
// reciprocal helper, all 6. Deducting the fraction, dividing first, reusing the
// initial weight for the clamp, naming the fraction or three updates 238/538/25/609/543.
// Direction returned from points, displacement or scaled displacement 913/891/728,
// separate scale output 618. Length output used for scale 52, assigned in each arm
// 546. Sample or origin copied for subtraction 634/768.
// Matrix axes for the two planes 827, using the axes for distances 551, steps 931,
// both 985. Projected origin on the up axis before or after cross 972/951. Transform
// with origin 880. Matrix output or return 945/1143. Two tangents in an array
// 691, distances 875, steps 861, both 956. Both copies first or aggregate planes
// 875, separate normalized edge 807, tangent helper 864.
// The 551 restores the six loads in sequence but shifts four slots by eight bytes.
// Separate axes for both distances with the point-first origin restore the slots
// and order at 812 (either dot order or both normals first), 4542 bytes, nine fewer
// instructions. Distances before assembly as scalars or point2f 810/808. First plane
// then cross3f_staged in place 847 using axes (4590 bytes, 0x11c4), 766 using normals.
// Common clamp with early returns, input updated, result defaulting to input or
// lower return and upper conditional 513/934/962/513. Independent limits 934,
// ceiling replaced on the upper path 551, shared result 975.
// The 6 is held as a patch. NOT kept: the one-caller axis helper, worklist and
// setup order, rotation sums and tests require a match. The reloads still differ.
// F578. Reconstructed walk with scalar rotation and typed material 675. Unordered length on the scale
// path 650, vertex end pointer 703, remaining vertices 650. Both normalize3d calls 49. Clearing the
// rectangle in edge order 45 with normalize3d, native squares or dot3f. Paired draws 45, centers 743.
// Shared material entry or typed index 45, single material load 153, retained face 641, short 728,
// typed vertex and material 45. Event ray, caller's vector pair or point and vector views 45.
// Ray pointer for walk or face 553/551, value copy 1062/880. Both copies get the six reloads in
// order but grow the frame to 0x11f4. Origin alone per face 827 (right order, 0x11dc), direction
// alone 807 (wrong order). Separate components per face 889. Per sample, ray, fields or components
// 669/764/939. Separate projection and motion with the ray by pointer or value 1499/1445.
// Low endpoints first 45, center point 511, complete sound initializer 45. Intervals for world or
// both boxes 53, axis loops 53, common interval update 560.
// Contact setter in the projected point or separate 663/661, first vector copied or staged 826/663,
// separate perpendicular displacement on captured or direct input 678/658.
// The 45 is held as a patch. NOT kept: one-caller axis helper, setup and worklist order, rotation sums,
// tests and marking a duplicate NONE require a match. The x product, spacing and power reloads, second
// force and padding still differ. Both the 45 and the earlier 6 restore k, j, i before distance.
// F579. On the held 45, scalar x, y, z before the conditional scale in function_184445 give 10.
// The x product, second force and padding agree, 4590 bytes, 994 instructions, frame 0x11cc.
// normalize3d twice and direct function_259d0 draws tie 10. At +0xc10 and +0x10aa zero
// still precedes spacing. At +0xf81 k, j, i, distance, one, zero for distance, k, one, zero, j, i.
// Spacing from the field or a helper 591/543, clearing corners in pairs or separately 539/545.
// Scaled and unscaled point setters 751, scale read once 152, result setter 45, result
// aggregate 829. Returning axis or sign 539/61. Three axis branches 10, function_120850 1018.
// Scalar draws 800, adding indices in place 43, both scaled steps in place 74. Row outside
// the column loop 541, inside 543. Separate indices 88, point pair 713, jittering it in place 662.
// Direct pins for grid, weights or both 37/79/54. Rotation through matrix member 18, staged
// scalars 45. subtract_points3f chained or separate and square_root 10, distance3d 910/909.
// Typed force pair 10, common force helper 636, named speed 194, record method 103.
// World coordinates once 557, before projection 588, vertex copy 762, conditional bounds 10.
// Old endpoint pairs 623, upper first 53, minima together 43. World and plane initializers 10.
// Spacing with rectangle 218, four independent edges 866, integer cell pair 863.
// Plane from axis by value with d from input or copy 695/18, both planes together 729/63.
// Axis and computed d passed separately 813. Both spacing pairs agree, distance and k come
// first, but the normal copies change and nine instructions disappear (4542 bytes).
// Offset on a value axis 687, paired offsets 819, origin via vector3f_assign 557 or 832
// with both input axes. Point setter for jitter 821/820, cell indices 441/431, offsets 126.
// planar_scale in place 135, separate result 606. particle_object_for_tag 54, separate
// result 18. TAG_GROUP, TAG_GET and DATUM 10. On the opening body those accessors 973,
// particle_object_for_tag 996, subtract_points3f at both sites or vector3f_scale 973,
// point2f_set on the two cached coordinates 974.
// Sampling helper with real or short indices 1187/1260, offsets or displaced coordinates
// 10/54, copying the origin 1174, returning a point 1157, including projection 1245.
// The 10 is held as a patch. NOT kept: one-caller axis helper, setup and worklist order,
// rotation sums, mixed material reads, tests and marking a duplicate NONE require a match.
// F585. Start face still in ESI for EDI at +0x1d. function_120810 for both projections 999, function_180d83
// for vertices 982. function_11fc81 for steps, origin or both 1002/997/996, chaining
// function_272af3 for steps or all three 979/992. plane_negate_168b40 973, function_294240
// for both forces or plane3f_axis_positive 990. particle_clamp_175430 or shape_dot_reverse
// 979. Both norms via function_206094 or function_29419d 1013/1003.
// With function_259d0, planar_scale on displaced vector or point 970, both draws first 983,
// grid first 981. With point_offset_along_vector on both steps 968/983 (point/draws first).
// fabsf throughout 978, clamp_11ea30 on both weights 973, dot_11ea30 on lengths or all
// projections too 987/983. plane_distance_to_point and steps from both normals 982, with
// cross3f 978. Decal face and planes 1022, projections and planes 1018, all 994, face and
// projections 1017. Vertex displacement via vector3f_scale 978. Vertex alone or both rotations
// via matrix_transform_vector 1031/996, function_2477b1 1151/1151, vector3f_rotate_into_axes
// 1133/1149. bounds_vector_length, function_1a8fa1 or sqrt of function_2274f1 987/973/983.
// camera_random_23da00 or particle_random_fraction 991. Default c_type_47f957 equality or
// loop_path_pin 973, point_out_11ea30 992. contact_normalize 962 at 4590 bytes held as a patch.
// NOT kept: both sums add k squared last instead of i squared. Early zero with function_2941a7
// or component_surface_length 973/987 with or without vector3f_scale. lighting_normalize_ordered
// on length_sq3f or dot_11ea30 973, projectile_normalize 987. All three restore the six values
// in order after pow but split the length across +0x20 and +0xa8.
// function_245270_project and prism_project with direct sign or plane3f_axis_positive 996.
// cross_out_11ea30 alone, segment cross with dot and point output, point_11ea30 by value
// 988/992/1056.
// On the held 10, function_120810, function_180d83 or function_11fc81 gave 998/100/538.
// decal_face_plane_17fd20 967, function_294240 37, particle_clamp_175430 614, function_29419d
// 54. Planar vector scale, both draws first or grid first 772/74/664. clamp_11ea30 and fabsf
// 10, decal_plane_17d9a0 45. Range and particle fractions 55/339, material equality 45,
// contact_normalize 594, loop_path_pin or point_out_11ea30 10. lighting_normalize_ordered
// 527/530, projectile_normalize 561. Distance and k first, j and i before one and zero, 0x11d4.
// Prism projections as above 10/49 and 45/84. All four cost 0x185be0 in preview.
// Event methods for direction, foot or both, both with plane_distance_to_point, then both
// on the embedded ray via dot3f or plane_distance_to_point 10/629/629/625/656/656.
// Segment cross, shared products and point by value 10/18/895 on the scalar walk.
// The 10 is held as a patch. NOT kept: one-caller axis helper, setup and worklist order,
// rotation sums, mixed material reads, tests and marking a duplicate NONE require a match.
// Spacing still follows zero at +0xc10 and +0x10aa. The first power reloads k, j, i,
// distance, one, zero at +0xf81 where retail reloads distance, k, one, zero, j, i.
// AC728. Typed plane, surface, edge and vertex blocks, owner blocks, system blocks or mesh and
// owner together 973/973/973/973. Typed mesh with bsp3d_get_plane 984, separate instance matrix 968.
// Parent tag with a nested force block or separate radius records 999/999.
// Edge via normalize_projection_axis, function_1d3fc1 or its result in cross3f 976/976/968.
// function_299a36 on both, sample or edge 1003/1008/964. That edge form is held as a patch.
// NOT kept: it sums i and k squares before j squared.
// Point differences via function_28e774 or scaled_difference3f 973/982.
// On the held 6 the three edge forms 6/6/6, function_299a36 557/355/561,
// function_28e774 or scaled_difference3f 15/450. The first power still restores k, j, i before distance.
// normalize3d for sample or edge 1008/976. particle_direction_squared_2b with lighting_normalize_ordered
// on both or sample 985/985. function_29419d on edge or sample 964/1008, function_29ab91
// and vector3f_scale on both 1102. On 6 the two particle sums or the thresholded length 530/503/1013.
// Edge and cross straight into plane normals 1106, steps via point_offset_along_vector 1103,
// stepping on copies 983.
// On 6 direct output, step copies or both distances from the copies 948/850/871.
// Both step copies restore the six loads in order. The 850 moves i to +0x2c and the 871 moves
// distance to +0x14. Edge or cross directly into one plane 891/829, cross from the copied normal
// or cross3f_staged in place 819/930.
// Searching by pointer, inserting at the cursor, reading pending faces by pointer or using
// one moving end for all three operations 982/987/999/988. Pointer scan on 6 gave 716.
// Cell offsets via slot_random_range, slot_random, projectile_random_range or random_295600
// 986/986/984/973. On 6 slot_random_range or random_295600 gave 553/541.
// transform_vertical_plane_163db0 in place 1006, on 6 570.
// Vertex via sweep_transform_point, transform_parent_point, function_2281a1 or
// unit_action_point_to_world after scaling 978/978/982/982. From a typed vertex
// straight into the polygon via sweep_transform_point 1053. On 6 the first and fourth
// in-place operations gave 14/82.
// s_tag_reference and s_tag_array 973, nested force record via TAG_GET 973. The latter also ties 6.
// The particle square sum and lighting_normalize_ordered for the edge alone 989.
// The edge-only function_29419d form is held as a patch. NOT kept: 964 at 4590 bytes in
// the plain and full checks costs 0x185be0 its match (2 at +0x21c, xorps xmm6 before the
// load of 1.0 into xmm4). The edge root stays live for fabs but still loads j before k.
// The 6 stays held as a patch. NOT kept: one-caller axis helper, setup and worklist order,
// rotation sums, changed tests and setting a duplicate to NONE require a match.
// AC737. Start surface still in ESI at +0x1d. Signed short neighbour alone or with bool side
// 1017/979, widening only the edge cursor or limit 989/985, side selecting the opposite face
// or all three edge fields 1003/1031. Bool with short and wide cursor get EDI, instance at +0xc0/+0x7c.
// Vertex scale via function_28f9e1, normalized vectors via function_292220 or function_28f500
// 973/973/973. Vertex via function_290852 or plane via function_290a16 1034/987. Steps, forces or
// weights via flock_move_point, flock_add_direction or flock_boundary_clip 979/989/973.
// function_293d31 on both lengths, plane offsets, vertex dots or all six 978/973/985/967.
// The last is held as a patch, six points at 4558 bytes. function_1d24a1 lengths 970,
// function_1d24a2 and function_1d24a3 contributions 1028. Staged start dot, all five projections
// or projections and lengths 973/974/973. Normal via vector3f_assign or staged dot and vector3f_scale 973/978.
// Vertex cursor with short or long count 1017/1023. Loop over both projected bounds or offsets
// 989/1005. Plane loop with d from copy, from input or with bounds loop too 978/994/971.
// Vertex dots on original axes, d and steps on copies, staging those dots or all six 993/1019.
// On the held 6, vertex and vector scales 45/6/6, steps, forces or weights 610/627/610.
// Same four staged dot forms 6/14/534/536, wide lengths or scaled contributions 648/315.
// Staged start, projections, with lengths or also translation 552/540/540/41.
// Normal setter or staged dot with scale 68/6. Vertex cursor 625, bounds or offset loop 721/437,
// the three plane loops 716/866/689. Staged offsets from inputs 812 get all six reloads in order
// after pow but miss six float reads of copied normals. Vertex dots on originals as above
// 764/754. Normals built in planes, copies for d and steps, staging offsets, vertex dots
// or both 871/855/870. All five restore the order but move distance to +0x14 and give 44 XMM
// instructions from the first root to the loop guard against 47. The 6 stays held as a patch.
// NOT kept: one-caller axis helper, worklist and setup order, rotation sums and changed tests.
// AC741. Still +0x1d, starting face in ESI for EDI. Following edge records by pointer gives
// 999 (instance cleared directly, but at +0xa8 for +0x98). Indexed edge table alone or
// with a typed vertex table 986/986. Transform from the vertex into the polygon or
// a separate point via function_184445 1053/1152, in-place translation via function_28f998 973.
// Each pair below scores the original first, then the held 6. With function_275388 for
// both segment lengths, passing points 1087/788, passing squares 1039/732, selecting the scaled
// or raw difference 1047/945. Both norms via function_30bf0 1166/1080 (two calls). Distances via
// function_1be9e2 1088/1007 or function_29e3b1 1087/788.
// Vertex via decal_vector_17ef10 1077/923, with function_28f998 1015/828. Scaled vertex via
// decal_rotate_vector_17fd20 1038/895 or rotate_axis_vector 1095/859. On the original alone,
// the former on normal or both 1007/1000, the latter 981/1079.
// Grid and weights via real_pin 973/6, function_2922b3 1011/934, control_pitch_pin 973/6.
// Weights only via pin_unit 980/920 or clamp_2e9e0 977/949. These and function_206096 for
// normalization 982/50 give 4590 bytes on the original but keep ESI. Both contributions
// via function_206096 and function_206095 987/619. Tangent via matrix_cross 988/68 or
// vector_basis_cross 988/68, cross_11ea30 unresolved. Steps via particle_scale_position
// and function_28f998 994/431. Draws via random_unit_fraction 991/78, function_180d82
// 986/310 or filter_random_fraction 986/552. Both projections via function_210d10 1014/1024.
// On the original the first argument moves to ECX, ret 0xc, both callers 15.
// The 6 stays held as a patch. NOT kept: one-caller axis helper, worklist and setup order,
// rotation sums, changed tests and marking a duplicate NONE. The first pow still reloads
// k, j, i, distance, one, zero. Retail reloads distance, k, one, zero, j, i. The 6 via
// real_pin also gives 2 at 0x185be0 in preview.
// m3 lane 1 r253 on the held 6: the six reloads follow the split pieces' numbering. Stores of
// real constants to a scratch global (diagnostic only) right after the direction subtraction give
// retail's order for one, two or three stores (also one store of 1.0f, or two integer stores but
// not one); at the top of the body one to eight never do. Velocity copy after the subtraction,
// after the distance, or declared first and assigned after the subtraction 222/108/222; named
// squared length in the normalising helper 6; jitter as two reals 570; subtraction written out
// by components 305; normalisation written out at the call 585. Dead longs at the top
// 884/766/769/633/609 (1, 2, 3, 5, 8), before the force section 610/614/620/620 (1 to 4).
// m3 lane 5 r336 on the held 6 (reproduced, 4590 bytes, the peers and 0x185be0 matching): after the power call
// the values come back in ascending split-piece number. The split pass visits the two plane-axis triples (six
// values used in the vertex loop and the cell loop) before the distance and direction, so those take the later free
// numbers; visited after them, the free list gives exactly retail's distance, k, one, zero, j, i. The cell loop
// stepping along its own copies of the two axes gives retail's order but 735 (4639 bytes, frame 0x11e4). The cell
// loop on the edge and cross vectors 700 (order unchanged), the vertex loop as dots with them minus the plane
// offsets 755. The helper multiplying k, j, i 656, with an early zero return 699, testing the short length first
// 108, products as inverse times component 6. Force vector and record after the subtraction 211, scaling the power
// factor first 186. The direction, both planes or the edge vectors declared at the top, the loop bodies or beside
// the edge 6 each (ten placements). A constant store after the subtraction (diagnostic) 552, order unchanged.
// m3 lane 1 r259 on main's 973 (fast screen with 0x9cca0, 0x184250 and 0x185be0, MATCH unless named): the opening
// selection with the record pointer started NULL at its declaration and only the other arm assigning it 974; the
// selection's arms swapped under `arg_0 != NONE` 986 (first +0x10; 0x9cca0 drops to 15); both pointers as conditional
// definitions 999 (4613 B); the two pointers declared in the other order 973 (same code); the NULL store first in the
// NONE arm 973 (same code). Body unchanged.
// F666. At +0x1d the surface still goes to ESI. EDI carries the instance across the join
// where retail leaves it at +0x98. The plane rotation copies i,j,k through +0x120..128.
// matrix_transform_vector with the original distance 987, with bsp3d_get_plane 1003. Only j spills
// at +0x124 but the frame shrinks to 0x11c4. Three vector3f_scale column products 1007, with
// the lookup 995 (0x11d4). Accumulating via vector3f_add_scaled 1034. Search through the
// insertion slot 986, worklist bounded by its end pointer 1013. In-place matrix rotation and
// both tangent planes built directly 1101. Both forces via vector3f_scale and vector3f_add 1023.
// Vertex column products or running sum 1104/1004, both transforms that way 1071/989.
// m3 lane 5 r347 on the held 6 (4590 bytes, 994/994 instructions, the peers and 0x185be0 matching; body unchanged): the
// projected box as two axis bounds, a start helper, all three box helpers, dot3f or normalize3d in the normalise, both
// start helpers 6 each. World box as three axis bounds with a loop 553, straight line or as six reals 41, six named
// reals 166, include-point helper 610, centre helper 41; four projected reals 192; chained assignments 16, low then
// high 12. fabsf in the axis helper 538, in the normalise 52, in the grid 552. The two limits from their named
// constants 20, the upper only 10. No inverse local 338, clamp with an early return 513, axis returned by value
// 535-537. Jitter drawn with a file and line as elsewhere 10, with the particle object getter 81, the shared random
// scale 334, the shared transform on the normal 553; 0x16ae0 called directly 594; 0.0f of the clamps from its named
// constant 34, their 1.0f 234. The cause is unchanged: the six reloads after the first power call come back in ascending
// split-piece number, and retail's order needs two fewer low numbers taken before the distance and the direction. Two
// more named constants in the body do that in the reduced image, but only by the count of data symbols, so the order
// stays a lead. Unused locals (diagnostic) never give it: 0 to 32 at the top, 1 to 24 before the force section and 1
// to 12 in the last block give 6 at best (every eighth or sixteenth count), otherwise 41 to 886.
// F666. At +0x1d the surface still goes to ESI. EDI carries the instance across the join
// where retail leaves it at +0x98. The plane rotation copies i,j,k through +0x120..128.
// matrix_transform_vector with the original distance 987, with bsp3d_get_plane 1003. Only j spills
// at +0x124 but the frame shrinks to 0x11c4. Three vector3f_scale column products 1007, with
// the lookup 995 (0x11d4). Accumulating via vector3f_add_scaled 1034. Search through the
// insertion slot 986, worklist bounded by its end pointer 1013. In-place matrix rotation and
// both tangent planes built directly 1101. Both forces via vector3f_scale and vector3f_add 1023.
// Vertex column products or running sum 1104/1004, both transforms that way 1071/989.
// AC802. Both frames are 0x11cc. After the first power the distance returns last instead of first.
// Using the returned plane of bsp3d_get_plane 975, also with copy_vector for the input normal,
// the two tangents or all five vectors. On the original those copies 978/982/978, velocities 982.
// Writing the rotated normal via copy_vector tests EBX, 981 or 984 with the returned plane.
// Short scan while the opposite face is valid 1027. All locals named by role 973. Both squared
// lengths via function_25eb45 with or without vector3f_scale 973. Projected end cursor alone or
// with decal_project_point_17d9a0 1060/974. Using the world end through the bounds pass
// 1090/1055, both ret 0xc and lose both callers.
// Returned plane and shared projector 996, with output copy 993. With short_rectangle2d 1053/1043,
// both restore the grid at +0x3c..42. The first gets EDI for the face, the second EAX for the
// instance from +0x94. Neither restores both, or the single j spill at +0x12c.
// M3 lane GB r202 (36 fast trials of a from-scratch rewrite from retail's listing, all 12 peers MATCH every run,
// 0 caveats on 0x184440; main control 973 at 4594/4590 B, +0x1d, frame 0x11cc, al=791, mk=399). Rewrite deletes
// private function_184441/42/46/47 for existing bsp3d_get_plane, matrix_transform_vector, dot3f,
// plane_distance_to_point, normalize3d, cross3f, point_offset_along_vector, vector3f_add_scaled, function_259d0,
// box3f, box2f, plane3f, short_rectangle2d, point2f, direct g_440b94 with bool faces_forward, long edge/vertex indices,
// bool edge side, do/while worklist and switch in function_184448. Initial batch (3x macro clamp, scan inside guard):
// R1 851 (4593 B, mk=179); + __FILE__/__LINE__ random R2 853 (all six pow reloads in retail order); +
// decal_project_point_17d9a0 R3 1007 (fr=0x11f4); + early velocity/forces and start surface pointer R4 848 (4590 B,
// mk=150); + three-scalar plane rotation R5 864; combo R6 1014. With function_184443 clamp, while worklist scan and
// sample copy ahead of random draws: R7a 486 (4590 B, 1000 insns, al=496, mk=128, all six pow reloads exact with
// __FILE__/__LINE__); NULL/0 R7b 491; face_bounds after planes R7c 979; HEAD worklist/tag order R7d 978; + early
// velocity/forces and three-scalar plane R7e 848; + early velocity/forces, start surface pointer and dot3f origin
// R7f 449 (4590 B, mk=104). Stepping sample loop along u_plane.n/v_plane.n: R8a 842 (mk=98); + early velocity/forces
// and dot3f origin R8b 839 (4590 B, +0x4e, mk=71, 434/444 second-half insns verbatim, +1 shift); running-sum plane
// R8c 851; + duplicate marked NONE R8d 840; NULL/0 R8e 844; late face_bounds R8f 972. Adding bool found scan on R8b
// removes the +1 shift: R9d 365 (rewrite's best; 4590/4590 B, 994/994 insns, +0x4e, al=435, mk=83, 453/470 back-half
// insns verbatim; NOT kept: match-only early velocity/forces, start surface pointer and bool found flag); with
// __FILE__/__LINE__ R9e 369; on R8a R9c 454; on R7f R9f 458; HEAD neighbour/worklist/cells on R7a R9a 1004 / R9b
// 991. Pure real-form ablations (no early velocity/forces, no bool found, no start pointer, inlined origin distance,
// HEAD worklist init order, chained cell clear): R10a 837; late neighbour R10b 993; NULL/0 R10c 837; + stepping
// along u_plane.n/v_plane.n R10d 475 (4593 B, 994 insns, mk=115); with NULL/0 R11a 471 (kept, confirmed plain 471,
// 4593/4590 B, 994/994 insns, fr=0x11cc, al=437, mk=111); ablations on R10d: late neighbour R11b 998 (4561 B), late
// face_bounds R11c 926, real_bounds[3] loop R11d 856, if/ternary function_184448 R11e 749, both late R11f 1005. On
// R9d: running-sum plane + duplicate NONE R10e 840 (mk=74); duplicate NONE + if/else axis R10f 819. Main's score
// 973, rewrite's best 365 (match-only R9d) / 471 (kept pure real-form R11a, first +0x23 exit-branch displacement;
// first code difference +0x4e non-NONE instance/geometry order, folded surface lea, then 0.0f in XMM0 for XMM2).
// @retail 0x184440
void __stdcall function_184440(long instance_index, long cluster_index, s_18444a const *event, long start_surface)
{
    long worklist[1024];
    point3f polygon3d[8];
    point2f polygon2d[8];
    box3f world_bounds;
    if (!g_46dd50)
        return;
    s_184446 *bsp = (s_184446 *)g_4e0348;
    s_184443 const *instance;
    s_184442 *geometry;
    if (instance_index == NONE)
    {
        geometry = (s_184442 *)g_4e0340;
        instance = NULL;
    }
    else
    {
        instance = &bsp->field_144[instance_index];
        geometry = &bsp->field_13c[instance->field_34].field_70;
    }
    long surface_material = geometry->field_2c[start_surface].field_6;
    short global_material = bsp->field_10[surface_material].field_8;
    s_184447 *material = NULL;
    if (global_material != NONE && global_material >= 0)
    {
        s_184448 *materials = (s_184448 *)g_4e034c;
        if (global_material < materials->field_150)
            material = &materials->field_154[global_material];
    }
    if (material->field_34 == NONE)
        return;
    s_184449 *definition = (s_184449 *)g_4e3b44[material->field_34 & 0xffff].bytes;
    world_bounds.x0 = FLT_MAX;
    world_bounds.x1 = -FLT_MAX;
    world_bounds.y0 = FLT_MAX;
    world_bounds.y1 = -FLT_MAX;
    world_bounds.z0 = FLT_MAX;
    world_bounds.z1 = -FLT_MAX;
    long worklist_count = 1;
    worklist[0] = start_surface;
    long worklist_index = 0;
    do
    {
        box2f face_bounds;
        face_bounds.x0 = FLT_MAX;
        face_bounds.x1 = -FLT_MAX;
        face_bounds.y0 = FLT_MAX;
        face_bounds.y1 = -FLT_MAX;
        long surface_index = worklist[(short)worklist_index++];
        s_184440 *surface = &geometry->field_2c[surface_index];
        plane3f plane;
        bsp3d_get_plane((s_bsp3d const *)geometry, surface->field_0, &plane);
        if (instance)
        {
            matrix_transform_vector(&instance->field_0, &plane.n, &plane.n);
            plane.d = instance->field_0.scale * plane.d +
                dot3f(&plane.n, (vector3f const *)&instance->field_0.position);
        }
        real ax = (real)fabs(plane.i);
        real ay = (real)fabs(plane.j);
        real az = (real)fabs(plane.k);
        short axis = az >= ay && az >= ax ? 2 : (ay >= ax ? 1 : 0);
        bool faces_forward = plane.n.n[axis] > 0.0f;
        long first_edge = surface->field_2;
        long edge_index = first_edge;
        long vertex_count = 0;
        do
        {
            s_184441 const *edge = &geometry->field_34[edge_index];
            bool side = edge->field_8[1] == surface_index;
            long neighbour = edge->field_8[!side];
            point3f *vertex = &polygon3d[vertex_count];
            *vertex = *(point3f *)(geometry->field_3c + edge->field_0[side] * 0x10);
            if (instance)
                function_184445(&instance->field_0, vertex);
            polygon2d[vertex_count].x = vertex->n[g_440b94[axis * 2 + faces_forward][0]];
            polygon2d[vertex_count].y = vertex->n[g_440b94[axis * 2 + faces_forward][1]];
            vertex_count++;
            long k = 0;
            while (k < (short)worklist_count && worklist[k] != neighbour)
                k++;
            if (k == (short)worklist_count && neighbour != NONE &&
                geometry->field_2c[neighbour].field_5 == cluster_index &&
                geometry->field_2c[neighbour].field_6 == surface_material)
                worklist[(short)worklist_count++] = neighbour;
            edge_index = edge->field_4[side];
        } while (edge_index != first_edge);
        point3f origin;
        if (surface_index == start_surface)
        {
            point_offset_along_vector(&event->field_30, &plane.n,
                0.0f - plane_distance_to_point(&plane, &event->field_30), &origin);
        }
        else
        {
            origin = polygon3d[0];
        }
        vector3f u_axis;
        vector3d_from_points3d(&polygon3d[0], &polygon3d[1], &u_axis);
        normalize3d(&u_axis);
        vector3f v_axis;
        cross3f(&plane.n, &u_axis, &v_axis);
        plane3f u_plane;
        u_plane.n = u_axis;
        u_plane.d = dot3f(&u_plane.n, (vector3f const *)&origin);
        plane3f v_plane;
        v_plane.n = v_axis;
        v_plane.d = dot3f(&v_plane.n, (vector3f const *)&origin);
        for (long i = 0; i < vertex_count; i++)
        {
            point3f const *p = &polygon3d[i];
            real u = plane_distance_to_point(&u_plane, p);
            real v = plane_distance_to_point(&v_plane, p);
            if (face_bounds.x0 > u) face_bounds.x0 = u;
            if (u > face_bounds.x1) face_bounds.x1 = u;
            if (face_bounds.y0 > v) face_bounds.y0 = v;
            if (v > face_bounds.y1) face_bounds.y1 = v;
            if (world_bounds.x0 > p->x) world_bounds.x0 = p->x;
            if (p->x > world_bounds.x1) world_bounds.x1 = p->x;
            if (world_bounds.y0 > p->y) world_bounds.y0 = p->y;
            if (p->y > world_bounds.y1) world_bounds.y1 = p->y;
            if (world_bounds.z0 > p->z) world_bounds.z0 = p->z;
            if (p->z > world_bounds.z1) world_bounds.z1 = p->z;
        }
        for (long s = 0; s < definition->field_14; s++)
        {
            s_effect_particle_system_definition *sys_def = &definition->field_18[s];
            if (sys_def->tag_index == NONE || !function_184448(sys_def->tag_index) || sys_def->unknown30 <= 0)
                continue;
            long sys_index = function_173fd0(sys_def, NONE, material->field_34, (short)s, NONE);
            if (sys_index == NONE)
                continue;
            s_particle_system_datum *sys = (s_particle_system_datum *)g_510c74->data + (sys_index & 0xffff);
            real spacing = definition->field_1c;
            if (fabs(spacing) < 0.0001f)
                spacing = 0.25f;
            sys->set_location(&event->field_1c);
            short_rectangle2d cells;
            if (spacing != 0.0f)
            {
                real inv = 1.0f / spacing;
                cells.left = (short)function_48e70(function_184443(inv * face_bounds.x0, -1000.0f, 1000.0f));
                cells.top = (short)function_48e70(function_184443(inv * face_bounds.y0, -1000.0f, 1000.0f));
                cells.right = (short)floor_to_long_inline(function_184443(inv * face_bounds.x1, -1000.0f, 1000.0f));
                cells.bottom = (short)floor_to_long_inline(function_184443(inv * face_bounds.y1, -1000.0f, 1000.0f));
            }
            else
            {
                if (surface_index != start_surface)
                    continue;
                cells.top = cells.left = cells.bottom = cells.right = 0;
            }
            for (short y = cells.top; y <= cells.bottom; y++)
            {
                for (short x = cells.left; x <= cells.right; x++)
                {
                    point3f sample = origin;
                    point2f jitter;
                    jitter.x = function_259d0(&g_4e7408->seed, NULL, 0, -0.75f, 0.75f);
                    jitter.y = function_259d0(&g_4e7408->seed, NULL, 0, -0.75f, 0.75f);
                    point_offset_along_vector(&sample, &u_plane.n, ((real)x + jitter.x) * spacing, &sample);
                    point_offset_along_vector(&sample, &v_plane.n, ((real)y + jitter.y) * spacing, &sample);
                    point2f sample2d;
                    sample2d.x = sample.n[g_440b94[axis * 2 + faces_forward][0]];
                    sample2d.y = sample.n[g_440b94[axis * 2 + faces_forward][1]];
                    if (!function_23a220(polygon2d, (short)vertex_count, &sample2d, 0.0f))
                        continue;
                    vector3f dir;
                    vector3d_from_points3d(&event->field_30, &sample, &dir);
                    real distance = normalize3d(&dir);
                    vector3f velocity = *g_4687a4;
                    s_18444b *forces = (s_18444b *)(g_4e3b44[event->field_0 & 0xffff].bytes + 0xb0);
                    if (forces->field_10 > 0.0f)
                    {
                        real t = function_184443(1.0f - distance / forces->field_10, 0.0f, 1.0f);
                        if (forces->field_14 != 0.0f)
                            t = (real)pow(t, forces->field_14);
                        vector3f_add_scaled(&velocity, &dir, t * forces->field_c, &velocity);
                    }
                    if (forces->field_4 > 0.0f)
                    {
                        real t = function_184443(1.0f - distance / forces->field_4, 0.0f, 1.0f);
                        if (forces->field_8 != 0.0f)
                            t = (real)pow(t, forces->field_8);
                        vector3f_add_scaled(&velocity, &event->field_3c, t * forces->field_0, &velocity);
                    }
                    function_175430(sys, &sample, &velocity);
                }
            }
        }
    } while ((short)worklist_index < (short)worklist_count);
    if (definition->field_10 != NONE)
    {
        s_sound_position sound;
        sound.position.x = (world_bounds.x1 + world_bounds.x0) * 0.5f;
        sound.position.y = (world_bounds.y1 + world_bounds.y0) * 0.5f;
        sound.position.z = (world_bounds.z1 + world_bounds.z0) * 0.5f;
        sound.compressed_forward = vector3d_compress(g_4687a8);
        sound.velocity = *g_4687a4;
        sound.location = event->field_1c;
        function_1895f0(&sound, 1.0f, definition->field_10);
    }
}
