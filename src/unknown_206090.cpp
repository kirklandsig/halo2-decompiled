// @flags /O2 /Oi /arch:SSE /Gr
#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_1cec30.h"
#include "impacts.h"
#include "unknown_2055f0.h"
#include "unknown_181a10.h"
#include "vehicle_ray.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
#include "slot_handler.h"
static __forceinline long real_to_long(real value);

#define MIN(arg_0, arg_1) ((arg_0) > (arg_1) ? (arg_1) : (arg_0))
#define MAX(arg_0, arg_1) ((arg_0) > (arg_1) ? (arg_0) : (arg_1))
#define PIN(arg_0, arg_1, arg_2) ((arg_0) < (arg_1) ? (arg_1) : ((arg_0) > (arg_2) ? (arg_2) : (arg_0)))

struct s_vehicle_physics_state;
struct s_vehicle_contact_result;
struct s_impact;
struct s_unknown_1eb550;
extern s_unknown_1eb550 *g_51e9c4;
extern s_record_pool *g_51ebfc;
extern vector3f *g_4687bc;

void function_ba1d0(long arg_0, vector3f *arg_1, vector3f *arg_2);
real function_17c900(short arg_0, real arg_1);
class c_bounded_query_world
{
public:
	bool function_182800(s_vehicle_ray *arg_0, long arg_1);
};
void __stdcall function_1821d0(long arg_0, real arg_1, s_query_batch_result *arg_2, long arg_3);
void function_207ab0(long arg_0, s_vehicle_physics_state *arg_1, s_vehicle_contact_result const *arg_2);
void havok_component_rigid_body_linear_velocity_change(long arg_0, s_havok_component *arg_1, vector3f const *arg_2);
long function_2078f0(long const *arg_0, s_impact_data const *arg_1, vector3f const *arg_2, real arg_3, bool arg_4);
void function_2079f0(long const *arg_0, long arg_1, bool arg_2);
void impact_release(long arg_0, s_impact *arg_1);
void impact_set_contact_from_component(s_impact *arg_0);

struct s_206090_point_def
{
    byte padding_0[8];
    real strength;
    byte padding_c[4];
    real length_b;
    real damping;
    real tilt_k1;
    real tilt_k0;
    real length_a;
    byte padding_24[0x4c - 0x24];
};
typedef char assert_206090_point_def_size[(sizeof(s_206090_point_def) == 0x4c) ? 1 : -1];

struct s_206090_contact_def
{
    byte padding_0[4];
    dword flags;
    real friction_scale;
    real distance;
    byte padding_10[8];
    real speed_threshold;
    real locked_kinetic;
    real locked_static;
    real locked_threshold;
    byte padding_28[0x40 - 0x28];
    c_type_47f957 material_a;
    byte padding_42[0x4c - 0x42];
};
typedef char assert_206090_contact_def_size[(sizeof(s_206090_contact_def) == 0x4c) ? 1 : -1];

struct s_206090_definition
{
    byte padding_0[4];
    real static_friction;
    real spring_length;
    real spring_damping;
    real kinetic_friction;
    real traction_max;
    real traction_min;
    byte padding_1c[0x2c - 0x1c];
    real bank_scale;
    real steer_scale;
    byte padding_34[8];
    long point_count;
    s_206090_point_def *points;
    long contact_count;
    s_206090_contact_def *contacts;
};

struct s_206090_point
{
    byte padding_0[0x24];
    real up_k;
    byte padding_28[0x34 - 0x28];
    point3f position;
    vector3f lever_arm;
    vector3f velocity;
    vector3f force;
    vector3f torque;
    byte padding_70[0x10];
    bool hit;
    bool active;
    byte padding_82[6];
    real steer_y;
    byte padding_8c[4];
    vector3f ray_force;
    real mass_factor;
    real wobble_amplitude;
    real compression;
};
typedef char assert_206090_point_size[(sizeof(s_206090_point) == 0xa8) ? 1 : -1];

struct s_206090_contact
{
    byte padding_0[4];
    vector3f forward;
    byte padding_10[0x24];
    point3f position;
    vector3f lever_arm;
    vector3f velocity;
    vector3f force;
    vector3f torque;
    bool moving_surface;
    byte padding_71[3];
    vector3f ground_velocity;
    bool active_compression;
    bool sliding;
    bool locked;
    bool braking;
    real compression;
    real normal_force;
    real drive_speed;
    real slip_speed;
    vector3f normal_force_vec;
    vector3f normal;
    byte padding_ac[4];
    c_type_47f957 material;
    byte field_b2;
    bool disabled;
    byte padding_b4[0x24];
};
typedef char assert_206090_contact_size[(sizeof(s_206090_contact) == 0xd8) ? 1 : -1];

struct s_206090
{
    long object_index;
    s_206090_definition *definition;
    transform4x3f matrix;
    matrix3x3 rotation;
    point3f mass_center;
    real mass;
    real load_torque;
    vector3f control;
    vector3f angular_control;
    real steering;
    s_206090_point points[16];
    s_206090_contact contacts[16];
};

struct s_206090_impact
{
    byte padding_0[8];
    short reference_count;
    byte padding_a[3];
    signed char contact_type;
    bool is_secondary;
    byte padding_f[0x2c - 0xf];
    c_type_47f957 material_a;
    c_type_47f957 material_b;
    byte padding_30[0xa0 - 0x30];
};
typedef char assert_206090_impact_size[(sizeof(s_206090_impact) == 0xa0) ? 1 : -1];
// Earlier header (merged into the note above the function in m3 lane 7 r187): 1375 (was 1375): Frame 0x5d0 versus retail 0x58c,
// component and velocity homes, and contact indexing still differ.
// Earlier: earlier 1391, 1367, 1379, 1355; frame 0x5d0 versus 0x58c, component/velocity homes and indexed contact induction remain.
// g1B walk (2026-11-05), every retail block 0x206090-0x2078eb read against this source, no behaviour difference found:
// fields/offsets, test directions, callees and argument order (0xba1d0, 0x182800, 0x17c900, 0x1821d0, 0x207ab0, 0x1d1010,
// 0x2078f0 twice with unknown38 0 then 1, 0x2079f0 on both its paths, 0x227990, 0x2294a0, 0x22a4b0), loop shapes (the found
// search does not stop the outer list loop, 0x207862 -> 0x20786b), the three final counters and all 19 float literals
// (read from retail's .rdata at 0x44ae90, 0x44541c, 0x45dbbc-0x45e5d0) agree. Only code shape differs.
// Frame 0x5d0 versus 0x58c; component/velocity homes, contact induction and scheduling remain.
// Earlier 1585 (was 1596): Frame 0x590 versus 0x58c; component/velocity homes and contact induction remain.
// Earlier 1600 from 1600: frame 0x580 versus 0x58c; velocity homes and contact induction differ;
// frame pointer 2092; inline depth zero 3049, eight 1600; point/contact row tables 1600/1600;
// double magnitude accumulator 1654.
// frame 0x580 versus 0x58c; velocity homes and indexed contact records differ.
// Function-scope impact record 1655; function-scope contact direction 1600; function-scope projection 1600;
// short fixed initialization index 1664; duplicate search in loop condition 1600.
// Earlier 1600 from 1600: frame 0x580 versus 0x58c and indexed contact homes remain.
// Shared point subtraction first/contact/both 1625/1656/1676;
// indexed normalized-direction copy 1645; indexed tangential-velocity copy 1638.
// Earlier 1596 from 1600: frame 0x58c recovered; velocity homes and indexed contacts differ. Contact velocity
// 1604; point velocity 1663; both 1659; result normalizers 1641; cross j/k/i 1642. On contact form:
// normalizers 1646; scale loop 1596 kept; cross order 1608; velocity names 1604; add loop 1622; scale/add
// loops 1618. Original-frame scale loop 1626.
// On recovered frame: entry return result 1599; native query records 1596; both configuration
// counts read once 1644 (frame 0x590); shared first/contact point subtraction 1620/1616.
// Round 357: Typed contact/point/both records 1612/1596/1612; indexed typed contacts
// 1585 kept (plain), indexed typed point/contact records 1593 (three-point gain rejected).
// Native configuration header/point rows/contact rows 1585 each; header/point, header/contact,
// both row tables and all layouts 1585 each; all layouts with both tables indexed at each use 1640.
// Round 140: cross first/second/both scalar captures 1581/1570/1587. Native-argument and cross-result forms
// 1620/1570/1955/1423/2158/1426/1402/1456/1504/1655/1680/1402/1772 reverted for generated local address
// cancellations.
// Pointer-interface magnitude vector capture alone/with second cross 1423/1402; three scalar magnitude
// captures alone/with second cross 1577/1604. Vector magnitude snapshot plus second cross scalars kept, plain
// 1402; all original interfaces and call expressions preserved.
// Complete cross-vector second/first/both captures with magnitude snapshot 1655/1552/1765; rejected.
// Round 143: pointer-interface complete add/scale/both captures 1991/1892/2424;
// first/second/both dot inputs 1885/1772/2221; add+dot and scale+dot 2664/2554.
// On the retained magnitude/second-cross graph, velocity/buffers/magnitude home names and
// all four combinations 1402 each; all three second-cross component names 1402. All restored.
// Consistent configuration/object/both pointer observations 1569/1524/1522; separate first/second/both
// normalizer input/output contracts 1402 each; both contracts with configuration/object reads 1569/1524.
// Round 208: named squared magnitude 1435; first/second normalizer component loops 1432/1410;
// squared magnitude with first/second loops 1434/1411; both loops 1432; all three 1450;
// all three with bounded word impact count 1445 (6238 bytes, frame 0x5d0).
// Round 149: Existing scale/add/cross output-return masks 1474/1402/1474/1402/1474/1402/1474; returned
// scale outputs at two immediate consumers 1474. First/second/both single-exit normalizers
// 1456/1410/1402; matching plain component loops 1410/1432/1432; both with first/second result name
// 1402/1402. All restored.
// Round 166: Ordinary inline at existing magnitude/cross/paired normalizer boundaries,
// individually and jointly, then all with scale/add: all eight 1402 fast at 6239/6238.
// Original producer declarations, captures, bodies and all call expressions restored.
// Round 135 (aligned difflib counts in brackets; base [1470]): the contact query rows sit at
// 0x1d8 and the 32-entry list at 0x15c in retail, 0x40 higher in ours. Magnitude read through
// the pointer 1570 (frame 0x590) [1449]; normalizer only through the pointer 1480 (0x5b4)
// [1460]; cross product without the scalar captures 1423 [1463]; both pointer forms 1585
// (0x590) [1442]; contact arrays declared at function scope 1402 [1470].
// Round P208: complete magnitude/cross/second-normalizer product terms 1471/1429/1410;
// magnitude-cross/magnitude-normalizer/cross-normalizer/all terms 1452/1435/1404/1461;
// library copy of repeated magnitude input 1402. All original producer bodies restored.
// Shared point/contact/both scales 1446/1467/1455; shared remaining crosses 1422; crosses with point/contact/both
// scales 1432/1478/1497; two output library copies 1402. Contact-scale frames 0x5c8, others 0x5cc; all restored.
// Round 159: Fast control 1402 versus full 1435. Direct
// arm/velocity/both/normal/arm-normal/velocity-normal/all/forward fields
// 1470/1462/1414/1434/1407/1475/1431/1484; direct velocity with no/arm/velocity/both field changes
// 1489/1476/1453/1460. Entry/completion/named/test-produced results 1428/1408/1404/1413 fast; completion
// result 1414 plain kept, named predicate 1433 plain restored. Result/field combinations
// 1412/1403/1408/1411 fast; completion result with direct arm/velocity fields 1405 plain kept. On that
// graph normal/forward/direct velocity/byte flags 1436/1517/1470/1403 fast, all restored.
// Round 237: Contact-counter entry constants individually/paired/joint
// 1444/1444/1493/1422/1463/1463/1492; all with entry moving-surface result 1484 fast (control 1403
// versus full 1405). Complete original counter/result lifetimes restored.
// Earlier 1405 from 1435.
// Round 161: Native point storage with direct record/arm/velocity/record-arm/record-velocity/arm-velocity/all
// observations 1445/1402/1428/1416/1415/1506/1429; complete native point members 1429.
// Fast control 1403 versus full 1405; one-point direct-arm gain rejected. Original storage and body restored.
// Round 219: Shared vector sums, point/contact/both/output/point-output/contact-output/all
// 1440/1441/1405/1405/1440/1441/1405; all with native output copies 1405. Single-phase local sums
// reach retail length but regress; combined sums restore frame 0x5d0. Original body and every
// private producer restored.
// Round 153: float products in the magnitude helper and the normalizer give retail's fld/fmul-mem x87 shape, 1364
// kept (plain). Without the snapshot copy 1606 (5990 bytes); buffered cross 1431/1445; float third-block magnitude
// 1402; float time-phase expression 1386 plain (retail's exact x87 block); single-exit normalizer through
// vector3f_scale 1581 and tangent vector from the contact field 1624 (both without the snapshot); contact pointer 1644.
// Round 108 (fast control 1403): the first loop's element pointer starts at +0x50 in retail, +0x54
// here; retail reads +0x88 once, keeps the first velocity's components in xmm2-4 from the loop top
// and computes the cross k, j, i (stores j, k, i). First-loop cross through function_206092 1472;
// +0x88 named once 1451 (read once, as retail); operands of the steering product swapped 1403
// (same code); retail's cross operand form written out 1439 (diagnostic); ray record at function
// scope 1403 (frame 0x5cc). All restored.
// Round 400: Joint coefficient branches 1364; word impact count 1386; word list probes 1369;
// coefficient/count, coefficient/probes, count/probes, all word and all byte
// 1378/1364/1399/1394/1410. The byte form has frame 0x5c8; the others 0x5d0.
// Joint coefficients reach 6238 bytes without lowering the score.
// Round 175: Native reference cross-formal subsets and magnitude input contract all 1364;
// canonical object calls, no address cancellations. On the current float-product graph, ordinary
// magnitude components/first-cross components/both/second-normalizer components/magnitude-normalizer/
// cross-normalizer/all/all with scalar cross outputs 1606/1394/1555/1400/1587/1440/1554/1554.
// Magnitude components recover frame 0x590 but shorten the body to 5990; all original input captures,
// private helper bodies, interfaces and complete force body restored. Frame and indexed homes remain.
// Round 253: Native component cursors scale/add/paired normalizers/scale-add/
// scale-normalizers/add-normalizers/all/all with ordered end tests
// 1638/1877/1557/1671/1535/1809/1633/3684. Original complete kernels, captures and body restored.
// Round 274: Narrow velocity/query/ray phase scopes, seven subsets 1364/1364/1364/1362/1362/1362/1362;
// all with bounded contact-velocity publication 1362. Two-point ray-scope lead below gate;
// original full body and every helper restored, frame remains 0x5d0 versus 0x58c.
// Round 189: char search result 1364; short search result 1435; long search result 1435; component role name
// 1364; all pointer-root names 1364; separate velocity declarations 1364; direct native byte admission 1417;
// existing point setter 1364.
// Original body retained; frame 0x5d0 versus 0x58c, component/velocity homes and contact induction remain. All checked matches survive.
// Round 41: Native impact list/pool/both schemas and signed list count, then list/count,
// pool/count, all three and all with direct kind equality:
// 1368/1364/1368/1365/1382/1365/1382/1404. List-only schema reaches 6238 bytes;
// frame stays 0x5d0 and component/velocity homes still differ. All original types and body restored.
// Round 195: On current float products, scalar magnitude/second-normalizer/first-cross
// input captures and their four combinations 1606/1364/1394/1606/1555/1394/1555;
// all with first-normalizer result join 1540. Complete original helpers, vector snapshot,
// cross captures and body restored; frame 0x5d0 versus 0x58c and indexed homes remain.
// Actual point-state/point-definition/contact-definition byte offsets, subsets 1-7: 1383/1381/1400/1400/1369/1404/1390; all with typed contact offset 1456.
// Reduced control 1363/6238 with frame 0x5cc differs from full 1364/6243 with frame 0x5d0; every offset form regresses against its control.
// Full original signed loops, live counts/bases, input captures, helpers, math groups and body restored.
// Round 452: native vector memcpy at magnitude/default/dynamic copy boundaries,
// subsets 1-7, 1364/1366/1366/1364/1364/1366/1366; complete memmove graph 1477.
// The caller/callee control reproduces full 1364/6243 without a target caveat.
// Original native copies, magnitude capture, helpers and complete body restored.
// Round 251: Native vector returns in scale/add/scale-add/cross/scale-cross/add-cross/all
// 1885/1941/2425/1674/2156/2117/2599; all with direct magnitude input 2277. Complete original helpers, magnitude
// snapshot, cross captures and body restored; frame 0x5cc versus 0x58c remains.
// Round 265: existing staged cross at point velocity/point torque/contact velocity/contact torque
// 1418/1417/1422/1384; paired points/paired contacts/private sites/all 1455/1360/1400/1445.
// Three-point contact-pair lead rejected; original body/captures restored, frame remains 0x5cc.
// Round 276: Projection snapshots through the existing scalar setter:
// direction/velocity/normalized-force/direction-velocity/direction-force/velocity-force/all
// 1438/1400/1360/1447/1441/1410/1452; all with contact-velocity publication 1421. Three-point lead
// rejected.
// Original executable source restored; Frame 0x5cc versus 0x58c, component/velocity/query homes and contact induction remain.
// Round 245: direct impact-position scalar stores with descriptor calculation/contact/phases/entry
// lifetimes 1402/1392/1397/1444; existing point setter with those lifetimes 1404/1392/1397/1444.
// The scalar forms reduce frame 0x5cc to 0x5c0 but regress; original position copy,
// descriptor lifetime, magnitude capture and complete executable source restored.
// DH round 268: retained second-input scalar capture orders ikj/jik/jki/kij/kji
// 1363/1363/1383/1383/1383; const captures ijk/kji/kij 1363/1383/1383.
// All inputs stayed before the first store; frame 0x5cc remained. Original helper and body restored.
// Round 505: Existing impact initializer, calculation/contact/phase/entry descriptor scopes,
// each with original/existing-setter position: 1401/1401/1358/1358/1383/1383/1439/1439.
// Contact-scope five-point gain rejected; original field construction and all body scopes restored.
// DL227: Real collected-array duplicate/active search cursors, index/relational/sentinel pairs
// 0-1/0-2/1-0/1-1/1-2/2-0/2-1/2-2: 1415/1415/1432/1432/1432/1433/1433/1433. Original searches
// restored; frame 0x5cc and component/velocity/contact homes remain.
// Round 309: Direct absolute force/range/nonnegative-root predicate subsets 1..7
// 1415/1389/1411/1388/1419/1386/1407; paired strict open intervals 1442.
// Original conditional magnitudes, both root guards, captures, private helpers and complete body restored; frame/home differences remain.
// Round 312: actual selected friction vector, default/explicit selection with native/setter
// transfer and separate/in-place normalized direction: 1417/1372/1465/1395;
// 1357/1474/1485/1400. Native explicit selection with a separate direction gains six
// at 6243 bytes, below the gate; pointer selection, original copies, all kernels and body restored.
// Round 314: Captured magnitude through the existing k/j/i dot kernel, with original/
// first/second/both shared scale tails, mutable or immutable capture, all 1403 at 6259
// bytes. Original magnitude, normalizers, includes and body restored; frame remains 0x5cc.
// M298: Separate collected membership and compatible-contact searches; body/head
// membership exits, byte/native list indexing and admitted/rejected filtering, eight forms
// [1449, 1449, 1449, 1449, 1449, 1449, 1449, 1449]. Original nested searches and all helpers restored.
// Round 356: Existing scaled translation with point/contact/both lever-arm subtraction,
// without/with shared contact-velocity sum: 1355/1407/1380/1362/1355/1407/1380/1362.
// Scaled translation alone kept, 1355 plain at 6243/6238; original captures and helper bodies preserved.
// DL236: Branch-owned tangent default/late force default/live control-bit subsets 1..7, then shared scalar default setters: 1365/1376/1367/1425/1423/1391/1382/1423.
// Native byte/short/long/dword final result at completion/entry: 1411/1407/1408/1408/1423/1392/1393/1393. All restored; frame 0x5cc versus 0x58c and component/velocity/query/list homes remain; Boolean interface and caller preserved.
// Y522: Existing rigid-body mass/keyframe/get helpers, seven subsets
// 1417/1387/1470/1355/1417/1387/1470; direct member mass/keyframe with getter 1470.
// All original producer bodies and force source restored; frame and velocity/query homes remain.
// DL240: Native contact direction/velocity/residual projection loops, masks 1/2/4/3/5/6/7/15:
// 1396/1405/1382/1417/1389/1373/1376/1398. Final mask includes moving-surface correction. All
// regress; original body, float trees, captures and helpers restored. Frame 0x5cc versus 0x58c and
// component/velocity/query homes remain.
// Round 137 (m3 lane 6, fast control 1355 = plain): the velocity outputs declared one per line, angular first
// 1355; the ray record and force vector declared at the first loop's top 1355; contact velocity at function scope
// 1355; the two collected arrays declared at entry 1355; the two arrays in swapped order 1355 (all the same code:
// no declaration moves a slot, so the extra 0x40 bytes are compiler temporaries, not declared locals).
// N322: Fused point-spring/contact-slip sums and native ray-origin setter, subsets 1/2/4/3/5/6/7:
// 1406/1468/1365/1403/1381/1395/1396; all with native contact-velocity setter 1416.
// Final publication uses frame 0x5c0 but regresses; original body and all kernels/captures restored,
// with frame 0x5cc versus 0x58c.
// DL245: Frame 0x5cc and component/velocity/query/list homes remain. Static/active count dword subsets 1355 each; word/long and long/word 1394; word/word and short/short 1351; byte/byte 1400. Four-point leads rejected. Matched impact-producer inline subsets 1355 each; every user unchanged. Original bodies and all declarations restored.
// P275: Actual contact-settings control bitfield with native point-row typing, read-only
// receivers and full-width zero/one control, subsets 0-7: 1355/1355/1355/1355/1356/1356/1356/1356.
// Original types and full body restored; frame 0x5cc/0x58c and component/velocity/query homes remain.
// AC486: Native-array magnitude loops, reverse/forward and zero/first-product sums
// 1398/1387/1535/1572; with reverse component dot loop 1468/1433/1608/1599. NOT kept:
// no match; original captures, float trees, kernels and whole body restored; frame/home differences remain.
// Round 490: Explicit near/increasing/decreasing compression-ramp result arms,
// seven subsets 1355 each; complete arms with twice-used ray length 1382.
// Original complete body and every kernel restored; excess frame and early homes remain.
// Y539: Existing peak/release lifecycle boundaries 1389/1389; native object/clock getters
// 1355/1355; peak/release with object or clock 1389 each. Original helpers and body
// restored; lifecycle APIs shorten to 6201 bytes without recovering frame 0x58c.
// F342: Direction-projection/velocity-projection/friction-ramp last-use scopes, masks 1/2/4/3/5/6/7,
// then all with the three coefficient lifetimes ended: 1355/1355/1355/1355/1355/1355/1355/1355. NOT
// kept: no byte match; original complete body and every helper restored. Excess frame and
// component/velocity/query homes remain.
// Round 35 (m3 lane 17, fast): the second normalizer's accumulator as real 1380 (6211 bytes); the steering
// magnitudes through fabs 1438 (6208 bytes); the three friction coefficients from one if/else on the dynamic
// flag 1353 (two points, not kept); the twice-used dynamic/moving test named for both impact calls 1395 (6211
// bytes, frame 0x5d0); the rest-length product computed before the other 1355 (same code).
// F347: Existing shared normalizer at direction/friction/tangent, masks 1/2/4/3/5/6/7, then
// all with the existing squared-length producer: 1385/1387/1414/1409/1421/1414/1457/1488. NOT kept: no match;
// original floating trees, all captured inputs, private kernels and complete body restored.
// Round 128 (lane 8, fast control 1355 = plain): retail recomputes `imul index, 0xd8/0x4c/0x3c` at the contact
// loop's top each iteration (no pointer induction) and leaves the duplicate search straight for its found exit.
// Tried: a contact pointer for the loop's element 1401 (6211 bytes, still walked); the result-record pointer
// declared at the loop's top 1355 (same code); the component index read at each use in the ray test 1474; the
// ray length named and used twice 1382; a collected flag for the duplicate search 1402.
// Round 201 (fast; aligned = difflib count): the five 12-byte magnitude copies are the frame excess
// (a compile-only frame probe lists one copy per inlined magnitude). The two buffers declared at the top
// 1355 (same code); the magnitude read through its pointer 1608 (6022 bytes, frame 0x590, aligned 968
// against 969); the contact element as a pointer local throughout the contact loop 1401 (frame 0x5c8,
// aligned 962); both together give retail's exact frame 0x58c and first difference +0x4e (local_4/local_5
// and the component homes) but 1689 (5942 bytes, aligned 933): our build still biases the element
// pointers (edi - 0x50) where retail keeps the element base and `lea ebp, [edi + 0xa0]`, and the first
// loop's per-element pointer starts at +0xe4 where retail's starts at +0xe0; on that form a single-exit
// normalizer 1689 (same code). Original body restored.
// Round 79 (m3 lane 16, fast): first-loop cross through cross3f_staged 1462 (6179 bytes); through the file's own
// k/j/i cross helper 1426 (6238 bytes, retail's length: local_5 then preloads like retail, but the local_4 add folds
// into the cross registers where retail stores the cross and re-adds); that plus vector3f_add(&local_4, v, v) 1426;
// the contact cross written straight into field_4c and summed in place (retail's form there: no contact-velocity
// local) 1388 (6238 bytes), with the first-loop helper too 1451. Aligned (difflib) counts stay 1340-1380 of 1455.
// Round 144 (m3 lane 5, fast = full 1355): seven of the accumulations through the existing vector3f_add 1401
// (6211 bytes); the crosses through the existing cross3f 1402 (6259 bytes); the dot product summed i, j, k 1355
// (same code); the second normalizer's sum i, k, j -> i, j, k 1355; the scales through the existing vector3f_scale
// 1433 (frame 0x5c8, 6211 bytes). Original body and helpers restored.
// Round 49 (m3 lane 15, fast control 1355): the two steering magnitudes as `x >= 0.0f ? x : -x` 1375 (6238 bytes,
// that block then exact: retail tests `jb` to the negation); the signed square grouped `(real)(l * l) * sign * f88`
// with the casts on both factors or the square only 1427 (6211, retail's mulss order but the clamp above shortens);
// the final loop's member count read through the element pointer local 1359 (6238); that with the magnitude form
// 1390 (6211). Retail places the duplicate-contact search out of line after the impact loop (rotated, entered by a
// forward jump when the list is non-empty); ours keeps it inline.
// P312: Native value-input magnitude/first-normalizer/second-normalizer masks 1/2/4/3/5/6/7,
// then immutable complete inputs: 1355/1357/1390/1357/1390/1410/1410/1410. NOT kept: no match;
// original pointer kernels/captures restored. Second-normalizer values enlarge frame to 0x5dc.
// Round 84 (m3 lane 9, fast control 1355): retail ends with `return a && b && c && d;` (two exits, `mov eax, 1` and
// `xor eax, eax`, registers popped before the tests); that return alone gives retail's exact tail but 1366 (6252
// bytes). Retail tests the impact list's count in the final loop's head, as impacts.cpp's sibling loop does (`for (i
// = 0; i < (list == NONE ? 0 : count); i++)`): that gives retail's loop head and 6238 bytes but 1383; with the list
// pointer local dropped (pool global read at each use) 1407; both with the direct return 1382. The magnitude helper
// without the snapshot, products in double 1548 (frame 0x590, but the double loads are shared: `fld` once and `fmul
// st(i)`, where retail reloads with `fld m; fmul m`); the component index read after the 0x81 flag test (retail's
// order) 1474 (6195 bytes). All restored.
// DL260: Current-float complete dot/magnitude/second-normalizer product parts, seven subsets, then complete squared length: 1381/1415/1415/1394/1394/1387/1424/1395.
// NOT kept: no exact native form; original complete executable source and every temporary contract restored.
// F365: Vector-owned captured magnitude and paired normalizers, masks 1/2/4/3/5/6/7, then ordinary inline:
// 1354/1354/1355/1354/1354/1354/1354/1354 fast. NOT kept: no qualifying byte match; complete original body and helpers restored.
// F367: Complete pointer-boundary aggregate magnitude/first-normalizer/second-normalizer input captures, masks 1/2/4/3/5/6/7, then all via existing setter: 1608/1413/1395/1618/1569/1453/1641/1666. NOT kept: all regress and miss native storage/extent; original captures, private helpers, APIs and full body restored.
// M3 lane 4 r165 (fast; count/aligned/bytes, control 1355/a969/6243, register-masked aligned 584 for g_contact below): LEAD: retail's first normalizer
// has no input snapshot: with the magnitude as `(real)sqrt(dot3f(v, v))` and normalize3d() ours gives retail's `movss [home], xmm; fld [home]; fmul
// [home]` at retail's offsets, `fst`, `fabs`, the epsilon `ja`, frame 0x590, but it threads the zero exit past the compare; a `do {} while (false);`
// between `real length = ...` and the compare (or an out parameter) stops that and gives retail's exact scale block and `xorps; ucomiss; lahf`:
// 1584/a946/6038 (masked 568), out parameter 1580/a947/6038. Length falls because of forms still to find. Steps: magnitude alone 1608/a967/6022; normalize3d
// for the first normalizer 1492/a1033/6112, for the double one 1384/a970/6259, both 1486/a1034/6112; magnitude with the first 1639/a977/5974, all three
// 1643/a977/5974. A const reference for the result does not stop the threading: 1395/a983/6195 on this body, on the magnitude form 1568/a963/6022,
// with normalize3d 1639/a977/5974, plus the double one's result 1608/a967/6022, all 1643/a977/5974. One result local in the normalizer 1639/a978/5974;
// `0.0f != x` 1642/a976/5974; `!(x == 0.0f)` 1639/a977/5974. Contact pointer local (retail's `imul; lea edi, [eax + ebp + 0xb10]` head) 1401/a962/6211;
// k/j/i cross in the first loop 1426/a984/6238, contact cross in place 1388/a983/6238, both 1451/a967/6185; with the join form 1610/a944/6022,
// 1631/a964/5980, 1675/a966/5964.
// Round 586: Magnitude input last-consumer scope at real/double squared-length or
// real/double magnitude producer, direct/complete named products: 1395/1383/1395/1433/1355/1386/1355/1383.
// NOT kept: nonexact lifetime/precision/staging; original helper and whole body restored.
// F385: Existing vector-union component-array observations in dot/cross/magnitude,
// seven producer subsets and the complete normalizer/add graph: eight at 1355.
// NOT kept: byte-neutral frame/home diagnostics; original complete kernels/body restored.
// P331: Point activity/query/compression admission results, masks 1/2/4/3/5/6/7 then complementary
// all: 1355/1355/1354/1351/1350/1350/1350/1380. NOT kept: at most five points, below margin; no
// exact predicate-storage match. Original helpers and body restored.
// Round 211 (m3 lane 3, fast; aligned with registers/register-blind, control 969/590): retail's contact loop keeps
// its three `imul` per iteration and no induction pointers. On Round 201's pair (re-measured 1689, 969 -> 933/575) a
// `short` contact index gives them from a dword load 1498 (6102 bytes, 918/484), but adds `movsx eax, ax` to the latch;
// the short alone 1631 (6496 bytes, 973/571). Compile-only on the pair, still reduced: while, do-while, two increments,
// a next-index local, a pointer or reference to the index, by-value and by-reference inline helpers, the whole body as
// a by-value inline helper, a dword index, one index shared with the first loop, 800 extra calls in the loop. Only the
// short or an address that survives (a real call taking it, `&index &&`) stop the reduction, so the real cause is open.
// x87 tree `(... * 0.1f + 0.9f) * (double)game_time * rate * 0.3f + index * 42.0f` 1383 (6211 bytes, 982/579): dword
// constants as retail's except the one after the double; retail's are all dword, as under a `sin` root (0x1a2197).
// Found arm first with `continue` in the impact loop 1408 (6253 bytes, 975/593). Original body restored.
// T60: Actual escaped-query schema, material initialization by long index/pointer/short/unsigned,
// private/native ray type: 1355/1421/1382/1355 in both sets. NOT kept: no native
// frame/home recovery; pointer/short traversal changes miss extent. Original raw query
// storage, private ray, captures, scaled translation and entire body restored.
// Round 136 (fast): the magnitude helper's input copy and result in an inner block 1395 (6195 bytes, frame 0x5cc);
// the copy const 1355; `sqrtf` 1415 (6259 bytes); the copy declared, then assigned 1355; the first normalizer with
// one exit (zero in the if arm, the scaling in the else) 1355.
// M3 lane 16 r91 (fast; aligned unmatched in brackets, control 1355 [969]): the first loop's offset and point-velocity
// vectors written as element expressions at each use (no pointer locals) 1403 (6211 B) [997]; the duplicate-impact search
// with the compare in the loop condition 1355 (same code); the k/j/i cross with the +0x88 factor named once for both
// steering products 1425 (6211 B) [983]; the add helper written `a = b + a` (retail loads the added vector first) 1355
// (same code), with the k/j/i cross 1426 (6238 B, round 79's code) [984]. Retail keeps the first loop's cross stores and
// re-reads j and k for the add (only i is forwarded); ours drops the cross stores and sums in registers.
// M3 lane 12 r93 (fast; 0x2056e0 matches): the first loop's element position through a named point pointer (also
// for the ray origin) 1385 (6195 bytes); its offset through the existing vector3d_from_points3d 1407 (6259 bytes); the
// magnitude summed i, j, k 1355 (same code); the magnitude from three named component locals 1608 (6022 bytes, as the
// pointer-read form); the snapshot declared const 1355 (same code). The frame excess is the snapshot copy (ours stores
// each component, copies it to the snapshot and loads x87 from there; retail loads x87 from the first store).
// Round 136 (fast): the magnitude helper's input copy and result in an inner block 1395 (6195 bytes, frame 0x5cc);
// the copy const 1355; `sqrtf` 1415 (6259 bytes); the copy declared, then assigned 1355; the first normalizer with
// one exit (zero in the if arm, the scaling in the else) 1355.
// Round 101 (m3 lane 9): 0x182800 became a member of the bounded world (it matched 0xf6670); here the world now
// loads straight into ESI as in retail (0x2063e6), one instruction fewer (6243 bytes still, masked aligned 986 ->
// 977), and the positional score moves 1355 -> 1379.
// m3 lane 1 r85 (fast = full here): the magnitude helper's result in a named real 1424 (6195 B, frame still 0x5cc,
// register-blind aligned 870 -> 743), as a double local cast on return 1448 (6275 B); re-measured: that with the sum
// i, j, k 1424, the snapshot initialised member by member 1622 (6022 B), snapshot and named result const 1424.
// Away from the helper: the contact flag bit as `(dword & 2) != 0` 1376 (colouring only); the query-record NONE loop
// stepping by the record size 1427 (6259 B); `++local_32`, the counters one per line, `0.0001f < x` 1379 each (same
// code); the first loop's arg_2 accumulation before arg_1's 1367 (not retail's order: retail adds arg_1 first); on it
// the bit test as above 1364, the named magnitude result 1424, then the 0xb4 field read at each use 1440 (6211 B),
// `1.0f + c * x` 1364, the products as `x * scale` 1364 (same code), `-a * b` 1388.
// M3 lane 1 r88 (fast with 0x2056e0, which stays matched; aligned/register-masked difflib counts, control 891/585):
// re-measured, the magnitude helper reading its input directly (no input copy) 1622 (6022 B, frame 0x590, 813/580: the
// first magnitude then is retail's `movss [esp + 0x80], xmm; fld [esp + 0x80]; fmul [esp + 0x80]` at retail's offsets).
// On it: the first loop's cross through the file's k/j/i helper 1634 (6006 B, 807/576); through cross3f_staged 1636 (6006 B,
// 806/575); the k/j/i helper reading its second vector at each use instead of staging it 1618 (5990 B, 802/570); both 1691
// (5958 B, 853/587). With the input copy kept: the k/j/i first-loop cross plus that unstaged helper 1429 (6211 B, 878/572).
// The direct-input magnitude is closer by every aligned count; the 216 missing bytes are retail's store-then-reload rows
// (results stored to their fields and read back) spread over the contact loop.
// Round 228 (m3 lane 3, fast; aligned counts exact/stack-masked/register-masked in brackets, base 1379 [1384/1485/988]).
// Re-measured on today's base: the direct `return a && b && c && d;` 1390 [1370/1457/977]; the final loop's count in
// its head (`i < (list == NONE ? 0 : count)`, the list read in the body) 1397 (6216 B) [1389/1588/916]. New: both
// 1389 (6238 B) [1371/1566/918]; on that, the found arm first 1401 [1374/1566/955], the magnitude read without its
// input copy 1632 (5991 B) [1434/1333/860], the list entries re-derived from the pool at each use (round 84's
// form, re-measured) 1426 (6287 B) [1372/1454/921], the steering sign as `if (field_74.i >= 0.0f) value = -value;` 1378 (6238 B) [1388/1560/914];
// with that, the two steering magnitudes as `x >= 0.0f ? x : -x` 1427 (6273 B) [1379/1479/904], those and the two
// threshold magnitudes in the same form 1376 (6238 B) [1381/1553/892] (three points, not kept), the threshold
// pair alone on the sign form 1427 (6273 B) [1392/1492/905], alone on main 1403 (6211 B) [1390/1549/963]. On the
// 1376 form: the first loop's cross through the file's k/j/i helper 1445 (6193 B) [1372/1536/876], the found arm
// first 1393 [1388/1556/929], the list entries re-derived 1379 (6255 B) [1370/1543/895]. Retail's final loop is not
// rotated (the latch jumps back to a head that re-reads the list handle) and its duplicate search sits after the
// loop, entered by `jg` when the found list is not empty. All restored.
// Round 184 (m3 lane 4, fast; stack- and register-masked difflib count 579 at 1379): kept the four magnitudes
// (local_95/96 and local_97/98) as `x >= 0.0f ? x : -x`, 1379 -> 1367 (masked 568): retail tests each as `comiss x, 0;
// jb` to the negating arm, so a NaN takes `0 - x`, which `x < 0.0f ? -x : x` did not; the steering pair alone 1391
// (6211 bytes). On 1367: the contact ratio's three arms in retail's predicates (`local_24 >= local_26 ? 0.0f : 1.0f`,
// `local_24 >= local_26 ? 0.0f : (local_26 >= local_23 ? 1.0f : ...)`, `local_23 >= local_26 ? 1.0f : (local_26 >=
// local_24 ? 0.0f : ...)`, each read from retail's branches) 1392 (6211 bytes, masked 560: the block is then retail's
// but for local_98, which retail computes only after the first threshold test); the clamp's mass bounds named before
// PIN (retail computes both before its first branch) 1378; both 1386 at 6238/6238 bytes (masked 574); the ratio arms
// with the final loop's count in its head 1402 (6264 bytes, masked 534), with the bounds too 1406 (masked 535).
// M3 lane 13 r81 (fast = plain 1367; aligned exact/fully masked counts, base 1108/580): retail's first loop head (0x206154)
// has no alignment pad because it would need 12 bytes; ours needs 9 (`jmp` + filler) only because local_2's home sits at
// [esp+0x94] (a 4-byte longer store than retail's [esp+0x54]), so the pad follows the frame and is not a separate cause.
// Diagnostics: a bounds test in local_8's read at the loop top 1451 (not threaded); the loop as `if (...) do ... while
// (++i < count)` 1364 (still padded; a hand-inverted loop, not kept). Kept, same code: the inline_depth pragmas around the
// function removed 1367; the file's own k/j/i dot helper replaced by the existing dot3f at all seven calls 1367. Also:
// local_77 through dot3f 1373 (6238 bytes); the magnitude helper as `(real)sqrt(dot3f(&copy, &copy))` 1412 (6195 bytes);
// the sign of local_13 as a named long 1367 (same code). Retail computes local_13 as (l * l) * sign * f88 in source order;
// ours multiplies sign * f88 first (the listed `(real)(l * l)` grouping gives retail's order). One first-loop add through
// the existing vector3f_add 1364 (the do-while's 3-point colour flip in local_28's products); the ray direction alone
// through the existing vector3f_scale 1334 (6211 bytes; positional only: that site then differs from retail, the other
// inlined scale loops flip to `s * v` where retail has `v * s`, exact aligned 1108 -> 1122; not kept); the first-loop
// contact cross through cross3f 1390 (6211 bytes); local_68 through sqrtf 1430 (6259 bytes); the impact count test as
// `(char)x == 1` 1407 (6195 bytes); local_18 computed before local_17 1367, the found flag stored after the ratio 1367, the
// component test before the 0x81 flag 1367 (each different code, same score); local_93 written into the call 1367 (same code).
// M3 lane 13 r83 (fast; fully masked aligned count in brackets, control 1367 [580]): retail tests the release time's NONE
// first and converts the 0.2 s threshold only inside the second test, reading the game time before the conversion; ours
// converts ahead of the whole condition. The conversion written into that test (local_93/local_94 dropped) 1374 (6249 B)
// [558: that block then has retail's order but for the game-time load]; that with the game time through the existing
// getter 0x146650 1405 (6201 B) [558: the game time is then read before the conversion as retail, and every product's
// operand order flips, the first-loop add included, as other added inline calls do]. Retail also reloads the timing
// global after 0x227990 inside the countdown loop where ours hoists it (0x227990 is unmatched, in a held file). The ray
// origin copied after the direction scale 1361 (statement order, six points, not kept); both normalizers' scale step
// through the existing vector3f_scale 1367 [581] (only the first component turns to retail's `s * v`); the second
// projection reading a copy of the contact normal (retail copies the normal to [esp+0xd0] there) 1489 (6313 B) [619];
// the existing magnitude3d (0x24590) at the three direct magnitude sites 1486 (6102 B, inlined) [569]; the impact
// position written straight by vector3f_add_scaled (no point local) 1431 (6211 B) [588]; the contact offset through the
// existing vector3d_from_points3d 1376 [569]. All restored.
// T95: Existing scaled-add direction/velocity/residual families, masks 1/2/4/3/5/6/7:
// 1397/1393/1388/1374/1380/1393/1365; all plus moving-surface correction 1394.
// NOT kept: 1374/1380/1365 clear the margin only as combinations; the first two
// improve only length with more differing instructions, and the last substitutes
// negated-scale addition for retail positive-product subtraction without equality.
// Frame remains 0x5d0 versus 0x58c; original captures, kernels and complete body restored.
// T97: Existing magnitude/first-normalizer/second-normalizer real values transported by double returns,
// seven subsets then all with explicit real consumers: 1411/1380/1432/1410/1381/1437/1461/1378.
// NOT kept: all regress against reduced control 1367 (full 1391); original contracts, captures and body restored.
// P444: first lever-arm array difference 1432f; contact lever-arm array difference 1410f; moving-surface array difference 1399f; residual-velocity array difference 1391f; direction-normalization result 1367f; tangent-normalization result 1367f; peak-update producer 1367f; release-due producer 1367f.
// NOT kept: no byte match or supported native frame/result recovery; original complete body restored.
// P446: Actual slip, force-transfer, movable-body, impact-record, append, collected-member, compatible-contact and created-impact producers;
// 1388/1388/1388/1388/1388/1388/1414/1388. NOT kept: three-point nonmatch gains are below the eight-point bar; original complete body restored.
// M3 lane 10 r101 (fast with 0x2056e0, which stays matched; fast = plain here, 1391; brackets = difflib counts exact / registers
// masked / registers and stack offsets masked, control [1384/1148/966]). NOT kept (coordinator: 5 points, under the 8-point bar): the contact velocity formed in
// place (the cross written straight into the contact's field_4c and local_4 added there, the `contact_velocity` local copy
// dropped) 1391 -> 1386 (6249 bytes, frame 0x5c8) [1487/1216/980]: retail stores that cross into the field and re-adds in
// memory (`movss [ebx], xmm3; addss xmm0, xmm3; movss [ebx], xmm0`). Before it: 0 to 7 unused longs ahead of the body
// (symbol-count phase scan) 1391 each, same code (no phase effect here); the magnitude helper reading its input directly
// re-measured 1623 (6022 bytes, frame 0x590) [1444/1080/915]; that with the in-place velocity 1639 (5964 bytes, frame 0x588)
// [1541/1111/880]. On that form: a `contact` pointer local for the whole contact loop 1443 (6166 bytes, frame 0x5c0)
// [1379/1464/905], the pointer without the in-place velocity 1430 (6195 bytes); the impact position written straight by
// vector3f_add_scaled 1448 (6163 bytes); the wheel force through the existing vector3f_add_scaled (no scaled temporary) 1395;
// the stored length read back from field_90 1437. Retail keeps the contact pointer in EDI, reads field_40 from memory at each
// cross product use and reloads field_40.k right after storing it.
// P449: Dominant-force/positive-force, moving-surface and friction-sign outcomes in bool/long:
// eight 1364 fast (control 1367; full 1391). NOT kept: three-point context-relative gain; no exact frame/result repair.

// score 1068 (was 1186): Joins retail's four real pieces and shared impact-list counting into one body: shares
// the impact-list getter and count helper in unknown_2055f0.h with matched 0x1d5460 and 0x2079f0 (turning Loop 3
// to retail's release-before-search, L3 Mk 113 -> 37), adds body_index/max_push/min_mass/max_mass and two-step
// push_speed (exact 74/74 insns, Mk 28 -> 0), bool found dedup (42/42 insns), early kinetic_root ahead of
// normalize3d (SSE kinetic friction), moving-surface vector3d_from_points3d, non-in-place normal_velocity component
// subtraction into tangent_velocity, and retail's g_45dbd8 zero comparisons across Loop 2 (freeing xmm2 from
// hoisted xorps; exact 6238/6238 B, exact 1455/1455 insns, exact 0x58c frame, imul 3/3, component at +0xcc,
// Al 760 -> 593, Mk 414 -> 284, first +0x62: spills EBP definition to +0x2c before ESI object to +0x40 where retail
// spills ESI to +0x54 then EBP to +0x24 because Loop 3 still spills j to +0x3c sharing object's slot).
// Earlier 1186 (was 1249): Names ray_a = pdef->length_a and steer_y = point->steer_y ahead of bank_x = PIN(...) in
// Loop 1 and scales ray_a *= bank_factor in place, closing Loop 1 to retail's exact 364/364 instructions and flipping
// Entry to retail's exact state=EDI, definition=EBP, object=ESI registers without hoisting component_index (6214/6238 B,
// 1451/1455 insns, exact 0x58c frame, imul 3/3, 0 tail int3, Al 816 -> 760, Mk 454 -> 414, first +0x62: spills EBP
// definition to +0x3c before ESI object to +0x34 where retail spills ESI to +0x54 then EBP to +0x24; Loop 3 remains
// search-before-release).
// Earlier 1249 (was 1275): Drops the hoisted tilt-ramp difference locals diff_10/diff_01, uses retail's NaN-matching
// if (u <= k0) ramp = 0.0f; else ramp = 1.0f; in the near-zero tilt-ramp branch (matching all 55 instructions
// 0x206430..0x2064d6 verbatim and eliminating the 8 tail int3 bytes), and replaces raw object + 0xb4 casts with
// havok_object_get and object->havok_component_index (6214/6238 B, exact 0x58c frame, imul 3/3, Al 875 -> 816,
// Mk 476 -> 454, first +0x11: component_index inside if (point->active) drops object priority so state takes EBP
// for EDI; Loop 3 remains search-before-release).
// Earlier 1275 (was 1344): From-scratch rewrite using existing shared helpers (normalize3d, vector3f_scale,
// vector3f_add, vector3f_add_scaled, cross3f_staged, length_sq3f, dot3f, vector3d_from_points3d,
// point_offset_along_vector, havok_component_rigid_body_get, s_vehicle_ray), typed point/contact/impact structs,
// nested if (point->active) component lookup, if/else-if tilt ramp, in-place contact velocity and scaled normal
// copy, natural-order locked ternaries ahead of locked_or_braking, late kinetic sqrt, field-by-field impact
// record, direct impact-list lookup and direct return (exact 6238/6238 B, exact 0x58c frame, imul 3/3, aligned
// 836 -> 627, masked 737 -> 477, first +0x11: component_index inside if (point->active) drops object priority so
// state takes EBP for EDI; on the hoisted-component_index form at 1396, first +0x62: EBP saved before ESI vs
// retail ESI then EBP; Loop 3 remains search-before-release and 8 int3 padding bytes sit at the tail).
// Earlier 1291 (was 1311): Frame 0x5cc versus retail 0x58c (exact 6238/6238 B). Component and velocity stack homes still differ (earlier 1311, was 1327; an earlier
// Earlier header line, a second stacked score line merged here in m3 lane 13 r149: 1346 (was 1346; m3 lane 2 r139, m3 lane 8 r221 and m3 lane 1 r154 unchanged, their lines just above the marker): Frame 0x5d0 versus retail 0x58c. Component and velocity stack homes still differ (an earlier
// Earlier header line, a stack merged here in m3 lane 2 r139: 1346 (was 1346; m3 lane 8 r221 and m3 lane 5 r234 unchanged, its line just above the marker): Frame 0x5d0 versus retail 0x58c. Component and velocity stack homes still differ (an earlier
// header line, 1375 (was 1375), sits further up this file).
// (Second note, merged:) Frame 0x5d0 versus retail 0x58c. Component and velocity stack homes still differ.
// Earlier header, merged into this note (1375): Frame 0x5d0 versus retail 0x58c. Component and velocity stack homes still differ.
// P452: Independent magnitude/velocity-publication/query-origin/tangent/direction/velocity/friction-input/impact-normal memmove boundaries:
// 1436/1376/1409/1397/1440/1407/1425/1376. NOT kept: 1376 leads retain nonnative record-transfer boundaries and excess frame; no byte equality. Original captures, all helpers, call tuples and full body restored; matched caller survives.
// P454: Existing magnitude snapshot as aggregate/shared setter, five remaining native component-store
// schedules ikj/jik/jki/kij/kji, plain component copy: 1623/1675/1623/1623/1623/1623/1623/1627.
// NOT kept: no gain; construction shortens to 6022/5974 or grows to 6480 versus 6238, without native
// frame recovery. Original snapshot, reduction, every helper and full body restored.
// m3 lane 7 r159 (plain; fast prints a CAVEAT for this function, fast 1367 against full 1391): the two steering magnitudes
// through fabs 1442 (6272 B); the scale helper as three component statements in place of its 3-pass loop 1446 (6195 B,
// aligned 1384 -> 1358, frame 0x5cc); the cross helper reading its second operand directly 1396; the magnitude helper
// reading its input directly 1623 (6022 B, frame 0x590: re-measured); both of the last two together 1673 (5974 B).
// A /GL harness of this file alone gives frame 0x5cc for the body (full 0x5d0), so callee bodies add one spill here.
// Without the snapshot copy retail's magnitude shape appears (components stored, then fld/fmul from those slots) but our
// spill slots sit 4 bytes above retail's (one extra spill slot low in the frame, shared by a float and an int).
// P477: Standard ordered first-loop/contact-normal/direction/tangent/friction/peak dots, retained-snapshot magnitude and mixed-precision normalizer reductions:
// 1373/1487/1375/1404/1435/1372/1900/1449. NOT kept: 1373/1375/1372 add an arithmetic call absent from retail (15 versus 14); frame stays 0x5d0. Other forms regress; matched caller survives. Original helpers, captures, call tuples and complete body restored.
// P490: Standard collected-prefix duplicate/membership find and count producers:
// find/original, original/find, find/find, count/original, original/count, count/count,
// find/count, count/find: 1410/1389/1452/1468/1372/1399/1452/1399.
// NOT kept: 1372 adds a search call absent from retail (15 calls versus 14);
// its frame is 0x5c8 and extent 6220 versus 0x58c/6238. Other forms regress or
// gain only two. Original indexed searches, snapshots, helpers and complete body restored.
// m3 lane 15 r84 (plain each, 0x2056e0 matched throughout; control 1391). Phase regime: one statement or local name added
// or removed flips commutative operand orders and same-size stack homes across the whole body, swinging the count by
// about +-40 with no local change, so single forms here cannot be judged by count. Examples: `__assume(count <= 16)` ahead of
// the wheel loop or of the contact loop 1374/1374 (6238 B, different operand orders each); the two threshold fields
// (+0x18/+0x1c of the wheel definition) read at each use 1355 (6238 B), the wheel +0x24 field at each use 1363 (6211 B),
// both together 1474 (6291 B); none kept. Other forms: one counter shared by the wheel and contact loops 1388 (the contact
// loop is still strength-reduced; retail recomputes `imul i, 0xd8/0x4c/0x3c` each pass, counter in one stack slot shared
// with the wheel loop); the skipped-contact arm first with `continue` 1371 (6243 B, skip call moved to the loop top, not
// retail's layout; arms swapped, not kept); the threshold ratio's nested ternaries as if/else 1423 (6275 B); the mass
// factor `(k + 1) * 0.5f` named 1434 (retail multiplies by 0.5 before the divide; `0.5f * (k + 1)` and `/ 2.0f` same code);
// the tangent dot reading the contact field instead of its copy 1375 (a copy/field mix, not kept); the rigid-body index
// at each use 1423; the impact strength at each use 1456 (6281 B); the field_70 update as one ternary add 1391.
// Same code: local_27 and local_15 as if/else. Re-measured: the 0.2 s conversion inside the test 1398 (6265 B); the direct
// `return a && b && c && d;` 1413 (6275 B; retail's exit shape, pops ahead of the last tests).
// M3 lane 1 r104 (plain; the fast check CAVEATs this function): the duplicate-impact search's not-found test as
// `local_75 >= local_33` 1391 -> 1375 at 6238 B (kept: the loop's own exit compare now threads past the re-test, as
// retail's not-found path goes straight to the capacity test; the found exit still re-tests where retail jumps out). On
// it: the search compare in the loop condition 1375 (same code); the capacity as the array's element count 1375 (same
// code); local_12's negation on its first factor 1420; the steering sign as a named long 1375 (same code); the
// velocity-change bound's product named ahead of the mass clamp (retail computes it there) 1377. Before it: the magnitude
// helper taking its vector by value 1391 (same code as the snapshot copy).
// P501: Standard whole-record
// magnitude/ray/contact-publication/direction/tangent/normalized-force/carried-force/impact-normal transfers:
// 1410/1427/1375/1380/1436/1388/1397/1417. NOT kept: All retain frame 0x5d0 versus native 0x58c. t03/t04 gains
// 16/11 add one absent library call (15 versus 14), and t06 gains only three. All transfer contracts rejected;
// original helpers and body restored. Original complete executable body restored.
// m3 lane 14 r96 (fast = full 1375, 0x2056e0 stays matched): the final loop's inactive-impact skip as a nested if block
// in place of `continue` 1375 (same code); local_4/local_5 named linear_velocity/angular_velocity 1375 (same code: the
// names do not swap their homes, retail has local_4 below local_5, ours the reverse); the final loop's member count read
// through local_81 (`*(short *)(local_81 + 2)`) 1391 (6211 B); the havok component index read at each use after the
// 0x81 flag test (no local_20) 1460 (6259 B); the steering product's first two factors swapped 1375 (same code). Retail's
// final loop reads the pool's data pointer at each use (count, member, search), forms the list pointer only inside the
// found-duplicate search, and reaches that search by `jg` with the countdown as the fall-through.
// P511: Explicit actual steering-range/dominant-force/dead-zone/compression/mass-floor/mass-range/impulse-cap/friction-slope results:
// 1394/1375/1375/1375/1366/1394/1409/1416. NOT kept: best 1366 grows to 6243 versus native 6238,
// with excess frame unchanged; other results tie or regress. Original complete body and all helpers restored.
// P520: Standard steering/dead-zone/mass/impulse/slope/speed/kind/complete range providers:
// 1534/1519/1441/1506/1445/1421/1420/1809. NOT kept: no exact native storage/provider recovery; original complete body and helpers restored.
// P522: Real second-coefficient root/first-normalizer absolute/second-normalizer absolute,
// seven domains then complete real-root API graph: 1396/1394/1396/1449/1394/1449/1375/1394. NOT kept: no exact native frame/API recovery; original complete body and helpers restored.
// P524: Actual contact decision-byte storage at 70/80/81/82/83/b3, then all signed/unsigned:
// 1375/1430/1375/1375/1375/1375/1430/1430. NOT kept: no exact native storage recovery; original record declarations, helpers and full body restored.
// P526: Native first/second/both material value assignments, complete descriptor aggregate, plain paired-publication loop, loop-owned collection, aggregate plus loop, materials plus loop:
// 1375/1375/1375/1409/1368/1425/1449/1391. NOT kept: seven-point loop lead below margin; other forms tie or regress, frame still 0x5d0 versus 0x58c.
// Original complete executable source restored.
// P528: Individual shared scale sites at point impulse/normal force/body impulse/
// driven slip/projection/dynamic friction/static friction/load projection:
// 1394/1443/1394/1394/1394/1394/1394/1380. NOT kept: all regress or move extent away;
// excess frame and indexed homes remain. Original body, kernels and includes restored.
// Round 128 (m3 lane 12, fast; control 1375, frame 0x5d0; retail keeps local_4 below local_5 at 0xb4/0xc0 and the component
// at 0xcc, ours local_5 0xe0, local_4 0xec, component 0x11c; both builds inline the fld/fistp rounding, so both use the
// asm-mode slot order): the two 0xba1d0 outputs named linear_velocity/angular_velocity 1392 (6211 bytes, frame 0x5cc, the pair
// keeps its order); the impact position built by vector3f_add_scaled straight into the impact record 1412 (6163 bytes, 0x5c0);
// the first loop's force added to +0x90 by vector3f_add_scaled in place of the scaled temporary 1373 (6243 bytes, 0x5cc); both
// 1419 (0x5c0); the first loop walking its element and definition pointers (`+= 0xa8`, `+= 0x4c` at the body's end) 1397.
// P542: Independent computed point/contact spring-damping, slope quotient, wave response, kinetic/static force, impulse-bound and excess-speed parts: 1398/1413/1426/1377/1397/1397/1375/1394.
// NOT kept: ties or regressions; native frame 0x58c and component/velocity homes remain unresolved. Original body and all kernels restored.
// P545: Standard component transforms at point/contact lever arms, moving-surface correction,
// residual subtraction, repeated add/scale and first/second normalization tails:
// 1453/1419/1408/1393/1592/1712/1476/1398. NOT kept: no native frame/extent
// recovery; full control 1375, reduced 1392. Original kernels and complete body restored.
// P556: Actual escaped velocity/query/impact object references, then contact relative-velocity/
// normal-force/accumulated-force/lever-arm/torque field lvalues: 1375/1391/1375/1379/1429/1379/1431/1398.
// NOT kept: no native frame recovery or equality; complete body, input captures and existing kernels retained.
// Round 112 (m3 lane 10; fast on the reduced image, whose control reads 1392 at frame 0x5cc): the magnitude helper with
// double-promoted products through the pointer, no snapshot copy, 1596 (6006 bytes, frame 0x590: each component is loaded
// once, `fld st(0); fmul st(1)`); with float products through the pointer 1637 plain (5974 bytes, frame 0x590): every
// magnitude is then retail's own `movss [esp+X], xmm; fld [X]; fmul [X]` from the vector's home (the first at retail's
// 0x80/0x7c/0x78), so retail has no snapshot copy; the stack disp32/disp8 use counts then agree (133/199 against
// 133/192), so the 264 missing bytes are block layout and contact-record addressing, not the frame (lead for a
// rewrite on that basis). The helper taking its vector by value 1392 (same code as the copy); the two contact arrays
// declared at the top 1392 (same code); the impact direction through the float normalizer in place of the
// double-accumulating one 1454 (6307 bytes, frame 0x5dc). All restored.
// M3 lane 16 r127 (plain; fast prints a CAVEAT here): a contact pointer for the whole contact loop with the contact cross
// written straight into its field_4c and summed in place 1409 (6182 B, frame 0x5c0; ours still walks a strength-reduced record
// pointer where retail recomputes `imul index, 0xd8` each pass); the steering product as `field_8c * local_1[0x30]` 1375 (same
// code); the wave term as a float tree, `((real)(quotient) * 0.10000002f + 0.9f) * game_time * rate * 0.3f + (real)index *
// 42.0f`, 1421: LEAD, that block is then retail's exact x87 sequence with dword constants, but the first loop's allocation shifts
// (local_13's sign/field_88 product reassociates); that with field_88 read once for local_12 and local_13 1450 (6275 B); the
// float wave term with the contact pointer and in-place cross 1439 (6166 B).
// P583: Advance-before-admission signed point/contact/query-initialization ordinals,
// seven subsets, then both collected-prefix searches: 1375/1375/1375/1375/1375/1375/1375/1375. NOT kept: no exact
// native frame/indexed-contact recovery; original loops, helpers and complete body restored.
// M3 lane 7 r172 (fast prints the reduced-image CAVEAT: fast control 1392 at 6211 B, aligned 1379; plain control 1375,
// aligned 1402): nothing kept. Plain: the result returned directly as `return !local_34 && ... && ...;` (no flag) 1376
// (6243 B, aligned 1384: retail's tail exactly, `mov eax, 1` / `xor eax, eax` exits with the pops before the tests, but one
// over the control; fast 1384); the last loop as a counted `for` testing the impact count in its condition (no `for (;;)` and
// break) 1397 (6264 B; fast 1378); the contact velocity formed in place (the cross straight into field_4c, local_4 added
// there, no copy local) re-measured 1421 (6217 B). Fast: the steering sign folded into local_11's initialiser 1433; the
// impact offset scale written into the vector3f_add_scaled call (no named local_71) 1392 (same as the fast control).
// Retail's impact record sits at 0xd4 below ours (0x11c against 0x160 on the listing), so the whole 0x44 frame excess
// lies below it; retail lays the found-search loop out after the impact loop.
// M3 lane 13 r104 (fast = plain here, 0x2056e0 matched; control 1375, difflib exact/masked aligned 981/585): three
// retail-shape leads, each raising the count through the phase regime. The impact-list loop as a plain `for` testing
// `h == NONE ? 0 : arrays[h & 0xffff].count` through a typed 0x40-byte impact array, the element read as
// `arrays[h & 0xffff].impact_indices[i]` and the inner search the same way, 1398 (982/556: the loop head is then retail's
// exactly, the count read in the `jne` arm from a fresh pool load and the element at `[eax + (h * 16 + i) * 4 + 4]`); that
// with a typed array pointer for the inner search 1428 (6289 B); `return a && b && c && d;` for the flag-set result alone
// 1376 (6243 B, retail's `mov eax, 1` / `xor eax, eax` tail; one over the control), with the plain loop 1397; the friction
// arm's `sqrt(x * 0.9f)` before the direction copy and its normalize 1405 (6240 B, 945/568: retail computes and stores that
// root first, then multiplies in SSE where ours keeps it on the x87 stack); root first with the direct return 1420, with
// both other leads 1468. One to five unused locals on the plain-loop form 1397 each (unused locals do not move the phase).
// M3 lane 11 r112 (fast = full at 1375; "aligned" = difflib-aligned differing lines with numbers masked, then with
// registers masked too, control 901/537): the magnitude helper without its snapshot copy (read through the pointer) 1637 at
// 5974 B, aligned 822/519: the frame drops to 0x590 (retail 0x58c; the five 12-byte copies were the extra slots) and every
// magnitude reads its vector in place as retail does (`fld [v+8]; lea eax, [v]; fmul [v+8]`), but the body is 264 B short;
// the existing cross3f for the first loop's torque cross 1417, for both torque crosses 1371 (6243 B; retail reloads the
// second operand at each use there); the contact velocity's cross written straight into the contact's +0x4c field with
// the base velocity added in place (no `contact_velocity` copy, as retail's `lea ebx, [edi + 0x4c]`) 1421 (6217 B,
// aligned 831/443); that with the copy-free magnitude 1656 (5948 B, 775/436); with cross3f at both torque crosses 1401
// (6201 B, 832/445); all three together 1626 (5980 B, aligned 700/427, build/r112/leads/lead-0x206090.patch). So those
// forms are retail's but leave the body about 260 B short. Retail's contact loop also does no strength reduction (each
// pass forms the contact, the +0x48 record and the query result with `imul` from the counter at +0x1c, the counter the
// first loop also uses); ours steps all three as induction pointers. Compile-only screen of the loop: a `continue` for
// the inactive contact, a `while` loop, the bound written first, `++local_38`, the counter declared outside or shared
// with the first loop, a `dword` counter, a contact pointer local: all keep the pointers; only a `short` counter gives
// the `imul`s (with a `movsx` and a second slot, not retail).
// Native frame 0x58c, component/velocity homes and indexed contact induction still differ.
// magnitude helper for projection 1421; magnitude helper for slip 1421; magnitude helper for tangent 1433;
// magnitude helper for projection and slip 1430;
// magnitude helper for projection and tangent 1452; magnitude helper for slip and tangent 1446; squared-length
// helper for slip 1421; squared-length helper at the three direct roots 1518.
// NOT kept: removing individual magnitude input copies reduces the frame to 0x5c0, pairs reach 0x5b8, and
// replacing all three direct roots reaches 0x5a8 at 6070 bytes. Every preview regresses and the magnitude
// grouping requires equality.
// The frame remains 0x5d0 against 0x58c. Component and velocity homes and contact indexing differ.
// Slip in impact buffer 1447. Save slip before in-place force normalization 1517.
// Direct tangential velocity 1373. Direct projected forward 1445. Both projections 1403.
// Both with slip in impact buffer 1559. Both with in-place normalization 1508.
// Direct tangential with slip in impact buffer 1454. Direct forward with in-place normalization 1547.
// NOT kept: the direct tangential form gains two points. The smaller frames shorten the body.
// Round 415. typed physics object 1375, shared collision ray 1375, ray length shared with compression 1389,
// conditional world choice 1396, branch-selected world 1394, ray scoped to admitted query 1440, shared ray scale
// 1371, typed object with conditional world 1396. NOT kept: the shared ray scale gains four points while adding 21
// bytes. The frame is still 0x5d0.
// M3 lane 4 r213 (fast = plain 1375 here; aligned = difflib-aligned differing instructions exact / registers and
// slots masked, control 981 / 585). Lead: retail's contact loop keeps its counter in memory and forms the contact, the
// definition row and the query row with `imul` each pass; (diagnostic only) letting the counter's address reach an
// opaque call on a never-taken path gives exactly that (1666, 6512 bytes, aligned 952 / 548), and with lane 11's
// copy-free forms (magnitude read in place, cross3f at both torque crosses, the contact velocity formed in place) the
// body is 6278 bytes against retail's 6238 with the diagnostic's own ~15 bytes in it (1438, frame 0x580, 933 / 535);
// with the copy-free magnitude alone 1393 (6278 bytes, 938 / 545). So the snapshot copies stand in for the bytes the
// unreduced indexing costs, and what keeps the counter out of a register in retail is the open question (no `lea` of
// its slot in retail; an inlined out-parameter does not do it, see 0x1608e0's note). Source forms: lane 11's three
// forms re-measured 1626 (5980 bytes, frame 0x588, 945 / 549); a contact pointer local at the top of the pass 1422
// (6211 bytes, 957 / 589); that on the copy-free forms 1650 (5948 bytes, 959 / 567); with one function-scope counter
// for the first two loops as well 1649 (955 / 562). All three keep the stepped pointers (one `imul` in the listing
// against retail's three). Body unchanged.
// (An earlier second header line at 1375, was 1375, merged into this note in lane 13 r112.)
// The extra 0x44 frame bytes, escaped velocity and component homes, and indexed contact loop remain.
// Independent slip/tangent lengths use a default then tangent 1447, complete branch results
// with direct or selected tangent 1455/1455, and a common predicate with selected or direct
// tangent 1388/1455. Selected-pointer test 1389, choice before coefficients 1453,
// slip branch first 1455. Every form retained the 0x5d0 frame.
// Query scope 1375. Ray scope 1374. Velocity scope 1394. Typed query scope 1375.
// Descriptive workspace names 1375. Query and ray scopes 1374.
// Velocity scope with typed query 1394, with workspace names 1394.
// NOT kept: ray scope gains one point and all forms retain the larger frame.
// Live point or contact count field references 1394/1394; live point or contact
// definition-table field references 1375/1375; count and table references together
// in either phase 1394/1394; shared motion-origin field reference 1449, with all
// count and table references 1449. The frame and original contact induction remain.
// Shared in-place scale in the mixed-precision normalizer, named reciprocal/argument: 1449/1375.
// Float-sum normalizer, named reciprocal alone/with named/with direct mixed reciprocal: 1424/1421/1424.
// Direct float-sum reciprocal alone/with named/with direct mixed reciprocal: 1436/1390/1436.
// The 0x5d0 frame and displaced velocity and component homes remain.
// Lane 13 r112 (plain checks: a `--fast` run of this function alone or with its eleven callees, 0x24590 and 0x30bf0 builds
// it differently, 1392 at 6211 B with frame 0x5cc, so fast counts for it need a wider list). Retail's first loop and
// contact loop keep their counters in one home (0x1c, read with `fild` in the first loop and passed to 0x2079f0 in the
// second) and the definition pointer in the next (0x20). One counter variable for the first loop and the contact loop
// 1375; for the first, the 16-entry and the contact loops 1375; for the 16-entry and the contact loops 1375; the contact
// loop as a `while` with its counter declared ahead and stepped at the end 1375 (the same code each: the contact, the
// definition row and the query row stay stepped pointers, no `imul`); one counter for the first and the 16-entry loops
// 1450 (6275 B).
// Copy-free squared accumulator or named terms 1625/1625; descending component loop with
// direct or named term 1568/1558; double accumulator 1591; shared squared-length helper 1637;
// staged float root 1599; ascending component accumulator 1625. NOT kept: all regress and
// shorten. Direct scalar forms recover frame 0x590, still four bytes above retail.
// One magnitude workspace at contact phase or entry, assignment/memcpy, 1515 each. Separate root and
// normalization workspaces at the same scopes, assignment/memcpy, 1457 each. NOT kept: the frames shrink
// to 0x5a0/0x5a8 but the body loses 120/88 bytes and retail's component homes still differ.
// M3 lane 7 r187 (plain each, 0x2056e0 MATCH each time; control 1375, difflib-aligned 1402). Kept: function_206092 holds
// its first operand in locals and reads the second through its pointer at each use (it held the second): 1346 at 6243 B
// (aligned 1399); the same with other local names 1346. Retail evidence: the contact loop's cross loads local_5's three
// components once (`movss xmm4/xmm3/xmm2, [esp+0xc0/0xc4/0xc8]`) and reads field_40's at each use (two loads each).
// Tried: the first loop's cross through cross3f_staged (before the kept change) 1422 (6243 B); on the kept change the
// contact cross written straight into field_4c with local_4 added there (no contact_velocity copy; retail's `lea ebx,
// [edi+0x4c]` shape) 1419 (6185 B, frame 0x5c8); the first loop's cross through function_206092 1405 (6238 B: k, j, i
// stores as retail, but the products interleave where retail computes all six first); cross3f_staged at the three
// function_206092 sites 1357 (6243 B: the second contact cross then reads both operands at each use and stores after all
// products, as retail, with some products' operand loads the other way round); the first loop's cross through
// cross3f_staged on the kept change 1421 (6238 B); the kept helper computing k, j, i into locals before its three stores
// 1386 (6243 B, aligned 1388).
// M3 lane 9 r143 (a reduced-link LTCG screen of this file, faithful to the fast build; aligned difflib rows against retail,
// control 1382, frame 0x5d0): the magnitude helper's snapshot bound by const reference 1433 (frame 0x590, 23 rows short);
// the add helper as a three-pass component loop 1399; the cross helper staging its second vector as one vector3f copy 1439
// (0x5e8); the add helper plain `inline` 1382 (same code); the scale loop's counter as short 1460; the cross's staged
// reals declared k, j, i 1383. Not kept.
// M3 lane 10 r126 (plain with 0x207ab0, 0x2078f0, 0x2079f0; fast builds this body at 6211 B, so plain only; control 1375):
// the magnitude helper taking the vector by value 1375 (same code; a compile-only screen keeps five 12-byte copies, the
// by-value temporaries do not share a slot either); the steering sign as `if (...) local_11 = -local_11;` 1378; the result
// returned as one expression 1376 (6243 B); the impact loop's count test in the `for` condition 1397 (6264 B); the two
// query arrays declared at the top 1375 (same code). This note and the one above it were one stacked pair; merged here.
// M3 lane 7 r189 (plain each, 0x2056e0 MATCH each time; control 1346; aligned = rows outside a minimal diff against retail,
// exact / stack offsets masked / registers and stack offsets masked, control 937 / 768 / 519). Nothing kept. LEAD for the
// contact loop's three per-pass `imul`s (compile-only screen, then plain): retail needs BOTH a contact pointer formed at the top
// of the pass AND a counter the optimiser does not treat as an induction variable. Forms that stop the reduction without
// emitting code: the counter read once through a null-checked pointer in an inline helper (`p ? *p : NONE` on its address), or
// the counter held in a one-long aggregate that is passed whole, by value, to the real call 0x2079f0 (0x207ab0 taking the
// plain long); both give retail's exact loads of the counter (top of the pass, the impact data's index store, the 0x2079f0
// argument, the latch) and put the counter in the first loop's counter slot right below the definition pointer's home, as
// retail's 0x1c / 0x20. Forms that still reduce: a counter that is a member of a local aggregate read only by member; a
// two-member overlay of the counter; a discarded address-of; the aggregate passed by value into an inline helper; the increment
// through a pointer helper; the counter read after the loop; an inline-assembly block in the pass. One function-scope counter
// for the first loop and the contact loop keeps the first loop's stepped pointers and still gives the contact loop's three
// multiplies, so retail's shared slot can be one variable. Without the contact pointer the exposed counter gives 23
// multiplies (4 with the by-value aggregate), with it exactly 3.
// Plain trials (all use the null-checked read, a diagnostic only): contact pointer + exposed counter 1512 (6320 B, aligned
// 955 / 815 / 511); that with the magnitude read in place (no input copy) 1565 (6083 B, frame 0x588, 930 / 798 / 491); that
// with the contact cross written straight into field_4c and local_4 added there 1558 (6073 B, 859 / 737 / 479); that with the
// direct `return a && b && c && d;` 1543 (6089 B, 854 / 727 / 477); that with the impact data filled by the existing
// impact_data_set (shape NULL) 1522 (6095 B, frame 0x580, 848 / 718 / 476, build/r189/lead-206090-t5.diff): the loop head is
// then retail's but for registers (ours counter EAX and state EBX, retail EDX and EBP), and retail still has 24 more
// disp32 stack rows (133 against 109) and 12 more frame bytes, so one 12-byte copy that retail makes is still missing.
// On main's body alone: impact_data_set in place of the fourteen stores 1370 (6243 B, 934 / 769 / 520); with the impact data
// declared at the top of the admitted contact's block 1363 (6259 B, 929 / 772 / 523). Retail's duplicate search leaves
// straight past the append when it finds the impact (`je` out of the scan), the shape of a return inside an inlined
// add-if-absent helper; ours re-tests the scan index.
// Same round, evidence trial for the aggregate reading (plain; restored): 0x2079f0's index parameter as a one-long aggregate
// by value (definition, its three declarations, 0x2078f0's call passing the impact data's field through a cast, this
// function's two calls passing a temporary initialised from the counter) with the callee's discarded address-of of that
// parameter removed: 0x2078f0 still MATCH; 0x2079f0 20 at 190 bytes (the parameter stays on the stack by itself with
// `ret 8`, but it is loaded after the component lookup and EBX/EDI swap); this function 1658 at 6496 bytes (the contact
// counter is no longer an induction variable although only a copy of it is passed, so every indexed use re-multiplies:
// the contact pointer form above is what turns that into retail's three).
// Captured slip with branch/conditional/direction selection 1348/1345/1374. Published slip with
// these forms 1393/1393/1375. Selected speed before/after coefficient reads 1371/1663.
// NOT kept: captured conditional gains one at retail length with frame 0x5d0. Late speed
// reaches frame 0x5c8 at 6502 bytes. The component and velocity homes remain displaced.
// M3 lane 15 r112 (fast = full 1346, 0x2056e0 matched; difflib aligned 1399): the contact loop's counter as a short
// 1687 (6528 B); the contact count named once for the query test and the loop bound 1355 (6238 B, aligned 1395); the
// wheel count named once for the bound and the wave term 1432 (6238 B); the velocity pair declared local_5, local_4 or
// in two statements 1346 (same code: the homes do not move).
// M3 lane 16 r154 (fast = full here, 0x2056e0 MATCH each run; control 1346, difflib-aligned 1399): a named contact pointer
// (`&local_0->field_b10[local_38]`) for the whole contact pass, every contact access through it, 1445 (6179 B, aligned
// 1374: still stepped, no `imul`); with the contact velocity's cross written into field_4c and local_4 added there 1426
// (6182 B, aligned 1465); with the query row pointer formed beside the definition row 1445 (same code); with the result
// returned as one expression 1427 (6195 B, aligned 1373); that plus the wave term as a float tree 1396 (6211 B, aligned
// 1379); the float wave term alone on this body 1360 (6243 B, aligned 1404). Retail's first loop is strength-reduced
// (stepped record pointer, row offset in a slot) and only its contact loop is not, with the counter in the +0x1c home
// the first loop also uses for its `fild`; the cause is still open.
// degenerate spring result 1346, falling spring result 1346, rising spring result 1346, explicit spring
// results 1346, spring coefficient default 1359, steering sign result 1391, steering deadband arms 1346,
// compression default and adjustment 1406, direct wide magnitude products 1566.
// The 0x58c frame and native velocity homes remain unresolved. Direct wide magnitude products reduce the
// frame to 0x590 and shorten the body to 6022 bytes.
// M3 lane 14 r131 (fast = plain 1346 here, 0x2056e0 MATCH each run; body unchanged): the contact cross written straight
// into field_4c and local_4 added there, alone on this body, 1419 (6185 B); descriptive names for the four tail
// counters and the flag 1346 (same code: names do not move these homes); the object lookup through the existing
// havok_object_get and its component-index field 1346 (same code); the signed square written sign first 1346 (same
// code: the chain is canonicalised; ours multiplies the sign by the +0x88 factor first, retail squares local_11 first);
// local_11 declared at function scope 1346 (same code).
// M3 lane 2 r119 (fast = plain here, 0x2056e0 MATCH each run; control 1346 at 6243 B; aligned = rows outside a minimal diff
// against retail with addresses, stack offsets and registers masked, control 932). A chain, each step on the one before:
// (1) the magnitude helper reading its input directly (no snapshot) 1624 (5990 B, frame 0x590, aligned 939); (2) in the
// friction arm the root `sqrt(local_62 * 0.9f)` computed before the normalised copy (retail evaluates and stores it first,
// then does the scale product in SSE from the normalised components held in xmm) 1603 (6018 B, aligned 912); (3) the
// contact cross written straight into field_4c and local_4 added there (retail's `lea ebx, [edi + 0x4c]` shape) 1618
// (5977 B, frame 0x588, aligned 827); (4) the friction ternaries in retail's order (local_62, local_64, local_63) 1618
// (5977 B, aligned 817); on (3), a named bool for `field_82 || field_83` ahead of the ternaries with that order 1602 (5993 B,
// aligned 889; retail recomputes the `||` at both impact calls). Not kept: the positional count rises because the body is
// 261 bytes short; retail's contact loop still multiplies the counter (three `imul`) and its homes need disp32 offsets.
// Patch: build/r119/lead-206090.patch in the m3-lane2 worktree.
// M3 lane 5 r216 (plain, 0x2056e0 MATCH each time; control 1346): a compile-only listing of this file names the frame's
// locals: the five inlined copies of the magnitude helper's input (12 bytes each) are 60 of the 68 extra frame bytes, and
// retail computes every magnitude in x87 straight from the vector's own slots; the helper reading its input directly
// re-measured 1624 (5990 B, frame 0x590), so retail's extra length is elsewhere. The helpers' bodies as the existing
// shared ones: the cross product as cross3f_staged 1357; the in-place add as vector3f_add(a, b, a) 1346 (same code); the
// scale as vector3f_scale 1412 (6238 B, retail's length); the normalize as normalize3d 1470 (6131 B).
// Round 499: entry object index, common zero-vector source, ray-admission component read, point pulse clock, named
// excess slip, normalized direction scope, impact-position scope, and contact-velocity scope.
// Fast scores in order 1370/1370/1447/1346/1370/1346/1346/1346.
// NOT kept: Four forms tie at 1346. The named object index, common zero-vector source, ray admission and excess-
// slip forms raise the score.
// The excess magnitude snapshot storage, 0x58c frame and retail component and velocity homes remain.
// Point velocity snapshots at the arm/cross (angular), sum (linear), or both
// boundaries 1415/1415/1417/1490. Contact equivalents 1361/1361/1362/1469.
// NOT kept: all regress. Point copies retain 0x5d0; contact copies add frame storage.
// The 0x58c frame and the escaped velocity homes remain.
// Projected heading aggregate 1424, tangent aggregate 1440, both 1510, unpowered projection aggregate 1374,
// all three 1460, kinetic direction normalized in the force output 1433, translated impact point aggregate
// 1349, both projections through component setters 1524. NOT kept: all regress from the reduced control. The
// 1374 and 1349 forms reach retail length but retain a frame difference.
// M3 lane 16 r166 (fast with 0x2056e0, MATCH each run; control 1346, difflib-aligned 1399, register-and-slot-masked 920).
// Retail's contact pass loads the counter once from its home, forms the contact with `mov eax, edx; imul eax, eax, 0xd8;
// lea edi, [eax + ebp + 0xb10]` ahead of the disabled test, then multiplies the same register by 0x4c and by 0x3c: a
// copy and an in-place multiply each time, the shape an index conversion leaves. A contact pointer at the top of the
// pass 1445 (6179 B, re-measure; still stepped); that with `(dword)` on the index in the three products 1445 (same code:
// the conversion folds); `(dword)` on every indexed access without the pointer 1347 (6238 B, retail's length; masked
// 911); a dword counter under a signed test 1347 (the same code as that), with the contact pointer 1445; diagnostic,
// the index masked `& 0xffff` in the three products with the contact pointer 1434 (6320 B, aligned 1242, masked 788:
// the three per-pass multiplies appear and nothing is stepped, at the cost of three `and`s). Body unchanged.
// contact normalization returns success, early failure 1368, impact normalization returns success, early
// failure 1386, contact normalization and impact normalization returns success, early failure 1368,
// contact normalization returns success, test result 1350, impact normalization returns success, test
// result 1390, contact normalization and impact normalization returns success, test result 1405, contact
// normalization returns success, early success 1350, contact normalization and impact normalization
// returns success, early success 1405.
// NOT kept: All eight forms retain the 0x5d0 frame and raise the score. Three reach retail length.
// The 0x5d0 frame exceeds 0x58c. The component and velocity homes remain displaced.
// M3 lane 2 r129 (h2m fast, 0x2056e0 MATCH each run; control 1346 at 6243 B, first loop's element pointer at +0xe4 against
// retail's +0xe0): the first loop's offset and velocity rows bound as references instead of pointers 1346 (same code);
// local_2 declared ahead of local_1 1346 (same code: retail stores local_2's home first, ours local_1's, unchanged); the
// ray record local_19 declared at function scope 1386 (6243 B); the magnitude helper taking its vector by value (the
// copy as its parameter) 1346 (same code: still one 12-byte copy per site); the contact loop placed under the query
// call's `count > 0` test 1456 (6257 B).
// M3 lane 13 r139 (fast with 0x2056e0, MATCH each run; control 1346): the magnitude helper's input read directly 1624
// (5990 B, frame 0x590), through a const reference 1686 (5958 B), as three scalar copies 1624; the snapshot kept with double
// products 1393 (6238 B); the snapshot summed i, j, k 1346 (same code). The direct form's instruction count is within two
// of the control's, so its short length is displacement size: its busiest locals sit below +0x80 where retail's sit above.
// M3 lane 8 r217 (h2m fast with 0x2056e0, MATCH each run; control 1346). Retail pads the two join points after the contact
// loop's skip calls (0x207420, 0x207640) to 16 bytes as if they were loop heads; ours pads neither. Tried: the disabled
// contact's skip call written first (`if (field_b3) skip; else { ... }`, no inverted test) 1349 (6238 B); the zero-depth skip
// call written first 1366 (6238 B); both 1402 (6211 B); the first loop's cross through function_206092 re-measured 1405 (6238 B);
// both skip calls first with that cross 1451 (6195 B). Body unchanged.
// Entry object identifier 1370, typed lookup with entry identifier 1370, scoped component index 1346,
// scoped component with entry identifier 1370, both identifiers scoped through velocity call 1370,
// entry identifier with shared zero-vector pointer 1346, typed lookup and scoped component 1346,
// typed lookup and both identifiers 1370. NOT kept: the 0x5d0 frame, velocity homes and 6243-byte
// extent persist in all eight forms.
// M3 lane 12 r172 (H2M_FAST, 0x2056e0 MATCH each run; control 1346, difflib-aligned 1399, register-and-slot-masked
// 1355): the magnitude helper's terms written i, j, k with the snapshot kept 1346 (6243 B; aligned 1388, masked 1161:
// every magnitude then evaluates k*k, j*j, i*i in retail's order, where the current text gives i*i, j*j, k*k; a lead,
// the count does not move); the magnitude read directly with i, j, k terms 1624 (5990 B, masked 1099); the two velocity
// outputs declared local_5 first 1346 (same code); on the i, j, k form, the contact cross written into the contact's
// velocity field with the base velocity added there 1419 (6185 B); the scale helper copying its input vector (retail
// copies the normal before the projection at 0x206d0c) with the magnitude read directly 1543 (6358 B, frame 0x5e8).
// M3 lane 12 r174 (h2m fast with 0x2056e0, MATCH each run; control 1346): the first loop's offset rows through the
// existing vector3d_from_points3d(&field_60, element + 0x34, local_9) 1379; the definition row pointer declared ahead of
// the element pointer 1347; the torque pointer declared ahead of the offset pointer 1346 (same code); the ground probe's
// component reused from the entry lookup (same index) 1453; the probe's component index read at the loop top 1431.
// Diagnostic, the magnitude read directly (1624, 5990 B, frame 0x590): 1426 instructions against retail's 1455; between
// the two 0x2078f0 skip calls 425/439, and the three tail calls sit in another block order (119/72, then 8/60
// instructions), so most of the byte shortfall is displacement size and tail block order. Body unchanged.
// M3 lane 8 r221 (h2m fast with 0x2056e0, MATCH each run; control 1346): lane 2 r119's lead rebuilt (magnitude read in
// place, the contact cross straight into field_4c, local_64 ahead of local_63, the root ahead of the normalised copy)
// 1618 (5977 B); that with `(dword)` on every contact index 1618 (same code); the duplicate-impact search with a found
// flag set at the match and `if (!found && ...)` 1342 (6243 B; four points, a flag set inside a test: match-only); the
// handbrake bit as `(... & 2) != 0` 1346 (same code); the first loop's wheel record read at each of its six uses (no
// local_8) 1446. Body unchanged.
// M3 lane 1 r154 (H2M_FAST with 0x2056e0, MATCH each run; control 1346): the magnitude helper reading its input directly
// re-measured 1624 (5990 B); its stack references then follow retail's map (the same counts per offset, ours 4 bytes
// higher from the middle of the frame up: 0x158/0x15a and 0x1e4/0x1e8 for retail's 0x154/0x156 and 0x1e0/0x1e4; 133
// references at +0x80 or above in both), so the 248 missing bytes are not displacement size: retail has 25 more movss,
// 9 more mulss, 6 fewer fld/fmul, three imul and a second ret. On that direct form: local_5 declared before local_4 1624
// (same code); the ray record local_19 declared at function scope 1608; the scale helper as three component statements
// 1649 (5974 B); the two normalisations through the existing normalize3d 1609 (5990 B). Body unchanged.
// M3 lane 5 r234 (h2m fast with 0x2056e0, MATCH each run; control 1346). Retail materialises `field_82 || field_83` into
// DL right after the field_90 store and tests it at the local_65 choice, recomputing the `||` at both impact calls; at
// that choice it reads local_58/local_60 straight from their homes where ours copies them into the magnitude snapshot.
// A named bool for the `||` ahead of the friction ternaries, tested at the choice, 1431 (6262 B); declared at the friction
// block's top and used at the choice and both impact calls 1440 (6195 B), that with the first loop's cross through
// function_206092 1442 (6195 B; function_206092 alone re-measured 1405 at 6238 B); the friction ternaries in the order
// local_62, local_64, local_63 on this body 1346 (same code); the else arm's residual as `local_60 = local_58;` then three
// in-place `-=` 1426 (6259 B). All restored.
// M3 lane 11 r157 (H2M_FAST with 0x2056e0, MATCH each run; control 1346, aligned 1399, register-masked 1100). The frame's
// scalar area is 0x44 bytes (17 cells) larger than retail's (cells 0x10..0x1ac against 0x10..0x168; the aggregates then
// start 0x44 higher). The first loop's cross through function_206092 1405 (6238 B, aligned 1403, masked 1126: retail's
// length but further off); the steering factor's product written field_8c first 1346 (same code: ours still loads field_8c
// first where retail loads the definition's +0x30 first); the sign applied as `*=` 1346 (same code), as a negation under
// an if 1396; local_13's sign factor in reals 1402. Body unchanged.
// M3 lane 2 r139 (h2m fast with 0x2056e0, MATCH each run; control 1346, register-masked aligned 896). Retail aligns two
// forward-only joins in the contact pass as if they were loop heads (0x207420 after the impact block and its skip arm,
// padded behind a `jmp`; the latch 0x207640 behind `mov edi, edi`) and does not align the wheel loop's head, where ours
// pads the wheel loop and neither join. Forms: the disabled contact's skip call with `continue` at the top of the pass
// (no else) 1351 (6238 B, retail's length; masked 908), with the result returned as `return !local_34 && ... ;` 1349
// (6243 B), with the magnitude helper reading its input directly 1634 (5990 B) and with both 1618 (6006 B); the wheel
// loop's cross through function_206092 re-measured 1405, with the `continue` 1425 (6211 B), with both other forms 1411
// (6238 B). The `continue` form does not pad the latch. Body unchanged.
// M3 lane 13 r149 (H2M_FAST with 0x2056e0, MATCH each run; control 1346): one `long local_6` counter for the wheel and
// contact loops (retail keeps both counters in one slot) 1345 (frame unchanged, ours already shares the slot); that on the
// direct magnitude helper (re-measured 1624, 5990 B, frame 0x590) 1626; in the slip arm, the sqrt of 0.9 times the friction
// term computed ahead of the normalisation of the copied direction (retail interleaves that sqrt with the copy) 1428 (6256
// B); that with the scale helper as three component statements 1371 (6224 B); both on the direct magnitude helper 1665
// (5986 B). LEAD, not kept: with the straight-line scale and the direct magnitude, the slip arm is retail's shape (the
// normalised components stay in XMM registers, the factor is formed in SSE, three mulss and three stores) and the opcode
// census moves to retail's (mulss 118 -> 126 against 127, fld 35 -> 32 against 29): retail's scale helper is straight-line
// and its normalisation scalar-replaces the copy. Retail still has 25 more movss, three imul (the contact loop indexed from
// its counter each pass) and a second ret. Body unchanged.
// M3 lane 11 r162 (H2M_FAST with 0x2056e0, MATCH each run; control 1346). Reading: retail's two exits are `mov eax, 1` and
// `xor eax, eax` each with its own `add esp; ret`, the four pops ahead of the final tests (only EAX, ECX and EDX used
// there), the shape matched bool functions such as 0x1ecef0 get from `return a && b ...;`. Here every spelling gives one
// exit with `xor al, al` set ahead of the tests and `mov al, 1`: the result as `if (...) return true; return false;` 1345
// (retail's 6238 B, frame 0x5cc: the result's cell goes), as `return !local_34 && ...;` 1345 (same code), as an early
// `return false` on the negated chain 1345 (same code; the fast check flags these as building differently from the full
// build); the magnitude helper reading its input directly 1624 (5990 B, frame 0x590) with or without the two returns.
// The 0x5d0 frame and velocity homes remain. Typed point pointer/reference/direct access 1346/1346/1413.
// Base-first shared point/both velocity sums 1346/1346; shared output sums 1346; read-only point definition 1346; ray-origin aggregate 1426.
// NOT kept: direct typed reads reach 6238 bytes but regress at the same frame. The ray aggregate grows the body and the other forms tie.
// M3 lane 12 r184 (h2m fast with 0x2056e0, MATCH each run; control 1346, aligned distance 1727; opcode census against
// retail). The scale helper straight-line re-measured 1412 (6238 B, aligned 1514, frame 0x44 -> 0x3c over retail's); with
// the magnitude read in place re-measured 1649 (5974 B, aligned 1514, frame exactly retail's 0x58c, 264 bytes short: 28
// fewer movss, 7 fewer mulss, six more each of fld/fmul/fstp = the slip arm's factor and scale in x87 where retail
// stores the early sqrt as a float and scales in SSE); the slip arm's sqrt ahead of the copy and normalisation
// re-measured 1428 (6256 B, aligned 1477); all three 1665 (5986 B, aligned 1447, then 25 movss short). New on that
// combination: the ending as `if (...) return true; return false;` 1619 (6031 B, aligned 1421, 9 movss short, but two
// epilogues with 8 pops against retail's 4 pops ahead of the final tests); as one `return a && b && c && d;` 1621 (6002
// B, aligned 1437). Body unchanged.
// M3 lane 16 r185 (h2m fast with 0x2056e0, MATCH each run; control 1346, register-masked aligned 922). Frame reading: the
// five magnitude snapshot copies each keep a 12-byte home of their own (their ranges do not share one), 60 of the 68
// extra frame bytes; retail's first normalise site (0x206c25-0x206c66) stores the vector's own three components to
// its home and squares them from there in x87, so retail's helper reads its input in place and the 264 bytes that form
// loses are elsewhere. Re-measured: magnitude in place 1624 (5990 B, masked 929), with the straight-line scale 1649
// (5974 B, 987), with the slip arm's root first 1665 (5986 B, 940), with two returns 1619 (6031 B, 885). New: magnitude
// in place with two returns 1599 (5987 B, masked 903), with the straight-line scale too 1620 (6019 B, 943); the frame is
// 0x590 in each of the six here, with 13 vector homes (retail has no contact-velocity one). First loop: retail preloads
// all three components of the first cross operand at the loop top, forms the six products before any store, stores
// the cross (j, k, i) and re-reads j and k for the sum. cross3f_staged there 1421 (6238 B, masked 955: three preloads,
// but the sum folds into the cross registers and the first stores go); the file's k/j/i helper there 1405 (6238 B, masked
// 975: two preloads, k and j stored and re-read, the i product folds into the sum). That helper's statements as i, j, k
// with the first loop through it 1385 (masked 967), at its three sites only 1375 (938); as j, k, i with the first loop
// 1415 (6238 B, 936), at its three sites only 1345 (934; one point, not kept). The first loop's element pointer is
// biased +0xe4 (retail +0xe0) in every form. The two joins retail pads like loop heads (0x207420, 0x207640) each follow
// the statement whose else arm is the skip call; retail's wheel loop head is unpadded only because it would need 12
// bytes. `do {} while (false);` after the hit/skip statement, at the end of the contact loop's body, or both: 1346 each
// (same code, no new padding). Body unchanged.
// M3 lane GB r1 (fast with 0x2056e0, MATCH each run; control 1346, 6243/6238 B, frame 0x5d0, aligned exact/reg-masked
// 1419/883). Diagnostic `/Ob1` flag 1346 (same code). Retail XBE scan: 0x206090 is the only function with a non-loop
// 16-byte pad immediately after a `call` (0x207639 call 0x2079f0 -> 0x207640; and 0x20740a -> 0x207420). Tried 10 forms:
// line 1233 float-product magnitude as double accumulator 1371 (aligned 1486/903) or float expr 1371 (1490/903);
// inline add-unique helper with early return for duplicate-impact search 1342 (6243 B, 1455/1455 insns, 1417/881:
// reproduces 0x2073cf-0x20740f instruction-for-instruction; 4 pts / 1-caller helper, NOT kept); that + lazy 0.2s 1350
// (846); retail final impact loop (fresh pool count/reads, list ptr inside match, lazy 0.2s, direct return) 1491 (6303 B,
// 1405/828); direct proj56 + normal_copy in proj58 1407 (6288 B, 0x5e0); shared normalize_inline + add-unique + direct
// proj56 1475 (6160 B, 0x5cc); combined retail shapes on direct magnitude (direct i,j,k mag, straight-line scale, unstaged
// k,j,i cross at all 4 sites, float wave, in-place contact vel, early slip sqrt, float line 1233 mag, add-unique, retail
// final loop + direct return) 1672 (5973 B, frame 0x580, aligned 970/631); that + direct proj56 + normal_copy + found-first
// tail 1600 (6047 B, 0x598, 956/669); that + contact ptr 1571 (6076 B, 0x598, 960/641). NOT kept: contact loop stays
// strength-reduced in all forms; body restored.
// Contact-normal ramp numerator 1344 at 6238 bytes, angle range 1404, both 1381.
// Named quotient 1344, named limited fraction 1346, live quotient in explicit arms
// 1350, one quotient in explicit arms 1344, and quotient limited in place 1424.
// NOT kept: best gain two points, with the same 0x5d0 frame and displaced velocity homes.
// Kinetic coefficient root after one direction store (i/j/k, i/k/j, j/i/k, j/k/i,
// k/i/j, k/j/i), after two (i/j/k, k/j/i), or with a named radicand and the root
// after the copy or before its final store: 1446/1446/1446/1446/1446/1446/1446/1446/1403/1403. NOT kept: every form
// regresses while retaining the frame and displaced component/velocity homes.
// M3 lane 8 r238 (plain, 0x2056e0 MATCH each run; control 1346): `local_2` declared ahead of `local_1` 1346 (the entry
// spill stores then come in retail's order, ESI's first, but at homes 0x98/0x3c against retail's 0x54/0x24); the two
// 0xba1d0 outputs declared local_5 first 1346 (same code); in the first loop `local_10` ahead of `local_9` 1346 (same
// code, element pointer still biased +0xe4 where retail has +0xe0), `local_8` ahead of `local_7` 1347; the magnitude
// helper as `sqrt(dot3f(v, v))` 1624 (5990 B, the direct-read code).
// Remove magnitude snapshots for projected/residual/alternate velocity 1375/1379/1396,
// pairwise 1421/1458/1402, all three with normalizer assignment or memcpy 1518/1518.
// NOT kept: the frame shrinks as far as 0x5a8, but the body shortens and the score rises.
// The retail 0x58c frame and earlier component and velocity homes remain different.
// GB6 (fast with 0x2056e0, then plain with 0x2056e0/0x2078f0/0x2079f0/0x207ab0 all MATCH; control 1346, 6243/6238 B,
// al=1555, mk=1178; 25 trials): 1334 at 6243 B (fr=0x5d0, al=1376, mk=1143), NOT kept (coordinator review: statement
// order, a moved declaration and one-use locals, all kept only with a byte match), from: (1) local_19.field_c
// computed ahead of local_19.field_0 (1341 alone; retail lines 175-194 store field_c before field_0); (2) local_48 = *g_4687b0
// moved to the top of `if (field_84 > 0.0001f)` (1343 alone, al=1444; retail loads g_4687b0 ahead of field_88/field_94);
// (3) speed_change_limit = g_510c54->field_2_3 * local_47 ahead of getMass() with minimum_mass/maximum_mass bounds for PIN
// (1342 alone, al=1486, mk=1162; matches 61 retail insns across the mass/impulse block, keeping g_510c54 in a register;
// pairs 1338/1337/1339, dv-only 1346, bounds-only 1366). Also tried: wheel local_25 interpolation with lazy
// `local_24 - local_23` inside `||` and if/else bounds 1383 (exact 6238 B, al=1521, mk=1141: matches all 49 insns of retail's
// local_25 block; on the 1334 form 1375 at 6238 B, al=1330, mk=1106); local_20 inside `if (local_7[0x81])` 1447 (6259 B); bundle
// with float wave + in-place vector3f_add_scaled 1461 (al=1304, mk=1098); typed query array 1346; `for (;;)` contact loop
// 1346; direct local_56 + early local_48 1387 (6208 B); split local_54 on the 1334 form 1390 (6238 B, al=1274); split local_13
// square on the 1334 form 1420 (al=1277, mk=1095); all together 1461 (al=1231, mk=1041); dot3f(&local_42, local_76) 1334; direct
// return on the 1334 form 1349; diagnostic `/Op` flag 1833 (6652 B).
// The 0x5d0 frame, escaped velocity homes and ray setup schedule still differ.
// Typed ray 1346; with point setter 1331, shared direction scale 1318, shared hit scale 1370, both scales 1357;
// shared ray length 1370, with point setter 1375, shared hit-normal address 1340 at 6238 bytes.
// Direction before origin with shared length 1367, origin memcpy 1346, in-place direction scale 1444, shared length
// with shared direction scale 1389, copied hit normal 1379. NOT kept: the point setter uses SSE for retail's integer
// origin copy. The direction scale still publishes the origin and tests admission before the first direction store.
// The hit-normal address gains six at retail length, below the threshold.
// The magnitude captures still displace the escaped velocity homes.
// Individually captured coordinates with named squares, a planar subtotal,
// or real or double running sums 1654/1612/1654/1613.
// The same direct-field reducers 1612/1612/1612/1623.
// NOT kept: removing the full input capture loses the retail extent.
// The point loop still uses different relative-vector homes in the 0x5d0
// frame. Typed point with vector pointers, direct fields, reference, or index
// 1346/1394/1394/1372. Typed settings alone or with typed points 1346/1346.
// Shared point difference or with k-first cross 1379/1415.
// NOT kept: both retail-length forms raise the score and retain the frame gap.
// M3 lane 3 r311 (fast screen with 0x24590 and 0x30bf0; the fast image builds this body at 1345 with the "builds
// differently" caveat, the full build 1346). Frame reading: the five inlined copies of the magnitude helper's input
// snapshot take five separate 12-byte homes (60 bytes of the 0x44 by which this frame exceeds retail's), where retail's
// magnitudes read the vectors' own stack homes just after their component stores. Forms: the magnitude helper returning
// the existing out-of-line magnitude (inlined) 1624 (5990 B); the sign flip as `local_11 *= ... ? -1.0f : 1.0f` 1345,
// the gain as `1.0f + rate * local_15` 1345 and the speed sum passed as `local_18 + local_17` 1345 (all three the same
// code); the steering product negated on its first factor (`-field_74.j * x`) 1349 (6243 B). Body unchanged.
// M3 lane 16 r193 (H2M_FAST with 0x2056e0, MATCH each run; the reduced image builds this body at 1346 like the full
// build; control masked-aligned 922): retail adds the base velocity first (`local_4.k + cross.k`); the wheel loop's add as
// the existing vector3f_add(&local_4, local_10, local_10) 1346, the contact loop's as well 1346 (same code: the sum's
// operands follow ranks); the wheel loop's velocity cross through this file's k-first cross helper 1405 (6238 B), through
// cross3f_staged 1421 (6238 B); the centre (+0x60) typed as a point with both lever arms through the existing
// vector3d_from_points3d 1344 (1455 instructions like retail, masked-aligned 946). Retail's contact loop recomputes its
// three element addresses with `imul` from the counter each pass and reloads the state pointer from its argument slot,
// where ours steps induction pointers.
// M3 lane 3 r314 (H2M_FAST with 0x2056e0, MATCH each run; control 1346, masked-aligned 922 over 85 clusters; the wheel loop's
// element pointer stays biased +0xe4 against retail's +0xe0 in every form): the velocity pointer declared ahead of the
// lever-arm pointer 1346 (masked 924); the speed sum named once for the ray scale and the hit fraction 1370 (6238 B); the
// definition element pointer computed ahead of the state element pointer 1347; local_18 computed ahead of local_17 1346
// (same code); the steering choice's two magnitudes through fabs 1397 (6240 B). Body unchanged.
// where ours steps induction pointers. On the point-typed centre form (1344): both base-velocity adds through vector3f_add
// as well 1344 (same code); every call of this file's scale helper through the existing vector3f_scale 1425 (6211 B);
// both end-of-loop torque crosses through cross3f 1378 (6238 B).
// M3 lane 13 r166 (reduced-image screens, control 1346): the two output clears written arg_2 first 1346 (same code); the
// first normalizer's scaling through this file's scale helper with 1 / length, in place, 1419; the magnitude helper's
// three products cast to double, copy kept, 1393; the definition pointer read after the datum pointer 1346 (same code);
// the result array and query buffer declared at the top of the function 1346 (same code, frame still 0x44 over).
// Body unchanged.
// M3 lane 8 r248 (fast screen with 0x2056e0, MATCH each run; control 1346; body unchanged). The magnitude helper reading its
// input directly re-measured 1624 (5990 B): its first magnitude then stores the vector at [esp+0x80]/0x7c/0x78 and the
// result at [esp+0x14] as retail (the x87 leaves are those stores), but the body is 248 B short elsewhere. Forms: the
// direct read with every square cast to double 1566 (6022 B); the input copy declared `const` 1346 (same code); the copy
// as a separate assignment 1346 (same code); the helper as `(real)sqrt(dot3f(arg_0, arg_0))` 1624 (5990 B); the copy
// kept with the squares summed into a `double` (k, j, i) 1370.
// M3 lane 2 r163 (reduced-image screen, control 1345 there at 6238 B; full 1346). Diagnostic: 20 or 80 extra calls of
// 0x2079f0 in a never-taken arm of the contact pass (6474/7242 B) still step every contact pointer, so no loop-size
// limit stops the reduction. Forms: one counter for the first loop and the contact loop 1344; the three counters and the
// moving-surface flag declared at the top of the function 1439; the magnitude helper's snapshot copy in its own block with
// a named result 1368 (6211 B, frame 0x5cc: each inlined snapshot still takes a slot of its own, the five never share
// although their ranges are disjoint); that with the shared counter 1367. Body unchanged.
// M3 lane 6 r259 (reduced-image screens with 0x2056e0, MATCH each run; control 1346, aligned 1399, registers and stack
// offsets masked 920). The impact loop at the end, read against retail: retail tests the count from a fresh pool read,
// then reads the pool again for the element (`[data + (handle * 16 + i) * 4 + 4]`) and keeps that data pointer in a
// stack slot for the duplicate search; it compares the stored tick against NONE before it converts the 0.2 s span; in
// the duplicate search it loads the outer impact's two material words (`mov cx, [edi + 0x2c]; cmp [eax + 0x2c], cx`)
// where ours loads the candidate's. Forms: the duplicate search's two word compares written outer impact first 1346,
// only the first one 1346, the candidate's active byte read as a bool 1346 (all three the same code); the tick span
// converted inside the condition (no span locals) 1353 (6249 B, masked 884); the list pointer formed after the count
// test 1353 (6248 B, masked 865). The last two align better and score worse, like the earlier natural forms of this
// loop. Body unchanged.
// M3 lane 16 r206 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0 and 0x207ab0, all MATCH each run; control 1346 at
// 6243 B; body unchanged). Retail's nine square roots are double sums in x87 read from each vector's own stack home
// (`fld m32; fmul m32` right after the SSE stores of that vector), which a double product of the fields gives by
// itself. The magnitude helper reading its argument directly with each product cast to double (lane 8 r248's form
// re-measured) 1566 (6022 B): the frame is then 0x590 against retail's 0x58c (this body 0x5d0), and both listings have
// 1458 / 1455 instructions, so the 216 missing bytes are not missing instructions but short stack displacements: this
// build's vectors sit below +0x80 where retail's sit at +0x60 to +0xcc above some twenty dword cells, i.e. the cells'
// order in the frame, not the code, is what is left on that form. On it: the wheel loop's velocity cross through this
// file's k-first cross helper 1619 (6022 B); the three products summed i, j, k 1566 (same code); the three components
// read into named doubles 1605 (6022 B). On this body: the snapshot kept with its three products cast to double and
// the k-first wheel cross 1446 (6238 B, retail's length).
// M3 lane 15 r166 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0 and 0x207ab0, all MATCH each run; control 1346 at
// 6243 B, aligned 967 / 881 with stack offsets masked / 563 with registers masked too; body unchanged). Re-measured:
// the magnitude helper reading its argument directly with `(double)k * k + (double)j * j + (double)i * i` 1566 (6022
// B, aligned 971/828/581), with each whole product cast to double 1613 (5974 B); the wave term as a float tree 1360
// (6243 B, aligned 957/870/568), with its 0.1 written `(1.0f - 0.9f)` 1360 (same code). New forms: the direct double
// magnitude with the float wave tree 1566 (6022 B, aligned 962/816/585); the snapshot kept with its three products
// started in double 1393 (retail's 6238 B, aligned 1002/869/622), with the float wave tree 1393 (6246 B). Frame
// reading on the direct form (frame 0x590, retail 0x58c): the excess 0x44 of this body is the five expanded snapshot
// copies (five 12-byte slots that never share) plus two cells. On the direct form the packer has two byte slots, 17
// dword slots and 13 vector slots, laid out densest first (references per byte): the impact direction's vector (23
// references) sits after only 12 dword cells, the three counters and the object pointer (4 references each) share
// the 1000 level with two vectors, and the component pointer (2 references) is below six vectors, where retail has
// about twenty dword cells under its first vector at +0x60; so what is left on that form is the reference counts of
// the spilled dwords against the vectors, not the instructions (1458 against 1455). Both builds read all three
// argument homes to the end, so no local takes an argument's home in either.
// M3 lane 13 r178 (fast screen, control 1345 there at 6238 B, masked aligned 931 of 1455; body unchanged). Frame view of
// this body: the five expanded copies of the magnitude helper's snapshot take five 12-byte slots of their own (60 of
// the 0x40 excess), each first referenced in a different block, so none joins another. Masked alignment against
// retail gives the same count for the snapshot body (931) and the direct double read (949), so neither is nearer in
// structure; the largest unequal blocks are retail's 35 instructions ahead of the second normalizer and 30 in the
// impact loop's head. On the direct read with `(double)k * k + (double)j * j + (double)i * i` (re-measured 1566,
// 6022 B, frame 0x590): the last magnitude through that helper 1566 (same code); the first normalizer as a
// single-exit result 1605; its test inverted with the scaling inside 1605; the second normalizer through the first
// one's helper 1591.
// M3 lane 1 r191 (fast screen with 0x2056e0 MATCH each run; fast = full 1346 now; masked aligned-equal rows 894 of
// 1455 on main). The magnitude helper reading its input in place re-measured 1624 (5990 B, frame 0x590; masked 884:
// its x87 `fld [v]; fmul [v]` from the vector's own home is retail's, the rest of the body moves); with the products
// in double (`(double)v.k * v.k + ...`) 1566 (6022 B, frame 0x590, masked 877: each component loaded once and squared
// on the stack where retail loads it twice); as a double sum built k, j, i 1623 (5990 B, masked 886); the final test
// as `if (...) return true; return false;` 1390 (6256 B: two exits, but the pops stay after the tests and the
// constants are `mov al` where retail pops first and returns `mov eax, 1` / `xor eax, eax`); the magnitude through three
// named components 1624 (the in-place code). Body unchanged.
// M3 lane 8 r263 (fast screen with 0x2056e0, MATCH each run; control 1346 at 6243 B, frame 0x5d0): the two 0xba1d0
// output vectors declared first 1346, the ray record declared at the first loop body's top 1346, the force vector
// declared beside it 1346 (the same code each); the two output clears through one named read of the zero-vector
// global 1370; the component looked up after the 0xba1d0 call 1434. Body unchanged.
// M3 lane 11 r196 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0 and 0x207ab0, all MATCH each run; control 1346 at
// 6243 B): the closing test as one initialiser (`bool result = !local_34 && ...;`) 1359 (6256 B); the query buffer
// declared ahead of the impact list 1346; the three counters declared one per line in reverse order 1346; the three
// counters renamed by role (static count, contact count, impact count, which changes their order by name) 1346; the
// magnitude helper's snapshot renamed so it sorts first among the vectors 1346 (the same code each: names and
// declaration order do not move these homes). Body unchanged.
// M3 lane GB r54 (14 fast trials with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1346 at 6243/6238 B, fr=0x5d0, al=1842, mk=888; body unchanged): third-loop hand-inlined release replaced by existing
// matched impact_release 1347 (exact 6238 B, mk=859, matches retail's release/peak block insn-for-insn; + impact_data_set
// 1392, + retail third-loop list order 1428); site-7 hand-written magnitude replaced by existing matched magnitude3d 1343
// (exact 6238 B, -3 under bar; + impact_release 1421, + split local_13 1432, + havok_component_rigid_body_get 1421);
// site-6 normalizer replaced by normalize_inline 1393 (6243 B, fr=0x5cc, al=1591; + impact_release + magnitude3d 1361 at
// 6217 B, mk=845); wheel force through vector3f_add_scaled 1375 (6238 B); friction projections through vector3f_add_scaled
// 1387 (6238 B, al=1624); all helpers together 1385 (6217 B, mk=857); four early-return guards at tail 1347 (6240 B);
// direct magnitude + impact_release + normalize_inline + magnitude3d + wheel add_scaled + early returns 1579 (6018 B,
// fr=0x590, mk=836).
// M3 lane 7 r260 (plain checks; the reduced image builds this function differently). Retail's first-loop walker sits
// 4 bytes lower in the contact element (0xe0 against 0xe4 here) and its cross product is formed k, j, i and stored j,
// k, i. Forms: local_2 declared ahead of local_1 1346 (same code); both outputs set by one chained assignment 1445
// (6259 B); local_10 declared ahead of local_9 1346 (same code); the first-loop add through the existing vector3f_add
// 1346 (same code); local_8 declared ahead of local_7 1347. Body unchanged.
// M3 lane 12 r223 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1346, aligned 937, registers and stack offsets masked 521). Retail's impact loop releases each impact through the
// existing impact_release inlined (the peak setter's NONE test first, the game time read before the 0.2 s conversion
// inside the second test); this body writes that helper and the peak setter out by hand. The release loop as `while
// (count > 0) impact_release(index, impact);` 1347 (6238 B, retail's length; that block is then retail's but for the
// game-time load); the float wave tree re-measured 1360; the release call with the float wave tree 1383, with `return
// !local_34 && ...;` 1357, with both 1398; the final loop reading the list from the pool at each use (no list pointer,
// the matched 0x2079f0's shape) 1427, with the release call 1434, with the release call and the direct return 1456,
// with the release call and the float wave tree 1375; impact_data_set for the impact data 1370, with the release call
// 1392; magnitude3d at the last magnitude 1343 (6238 B), with the release call 1421, with impact_data_set 1382, all
// three 1350. Retail pads two joins of the contact pass (0x207420, 0x207640) like loop heads although every branch to
// them is forward. Body unchanged.
// M3 lane 7 r267 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; plain-confirmed).
// Kept 12-03 in a set measured together (its full check loses only the layout flipper 0x24cf66, an accepted loss): the centre
// (+0x60) typed as a point, and both lever arms (the wheel loop's and the contact loop's) through the
// existing vector3d_from_points3d in place of its body written out by hand, 1346 -> 1344 (6243 B; 1455 instructions
// like retail, register-masked aligned rows 1100 -> 1082). Forms: the last magnitude through the existing magnitude3d
// 1343 (6238 B; not kept: that block then sums k, j, i where retail sums i, k, j, as the written-out form does); the
// wheel loop's torque cross through cross3f_staged 1373; on the kept form, the release loop through the existing
// impact_release 1398 (6265 B); the tangent difference (local_58 minus local_61) through vector3d_from_points3d 1346.
// M3 lane 6 r284 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1346 at 6243 B, frame 0x5d0). Diagnostic: the magnitude helper's snapshot in one function-scope vector passed by
// reference to every expansion 1510 (6134 B, frame 0x5a0: the five snapshot slots are 48 of the 68 excess bytes).
// Forms: the snapshot declared `const` 1346 (same code); the snapshot bound as a const reference 1686 (5958 B); the
// three counters declared one per statement 1346 (same code); the last loop's member count read through the named
// list pointer, as the inner loop reads it, 1349 (6238 B, retail's length). Body unchanged.
// The shared point-velocity helper at the wheel, at the contact temporary, and directly in the contact
// record scores 1408/1361/1413. Both passes with the contact temporary or both writing in place give 1406/1423.
// Computing wheel/contact velocity before its lever gives 1408/1413, staging that velocity until after the
// lever store gives 1470/1361, and staging both contact outputs gives 1401. The in-place contact frame is 0x5c0.
// The component still spills at ESP+0x11c instead of +0xcc. The existing peak setter alone, on typed impacts,
// or through the full release gives 1398 each. Typed material comparisons and filtering before the pair both give
// 1344. Searching the collected handles before the material scan gives 1485 (frame 0x5c8), refreshing before the
// release loop 1441, typed impact lists with the peak setter 1380, and stopping the collected scan on success 1363.
// The 0x5d0 frame still exceeds 0x58c. Resolving the static majority before impact cleanup gives 1331 at
// 6250 bytes, with retail's shift occurring after cleanup. NOT kept: earlier decision and increased length gap.
// Carrying the combined contact result or scoping the query to its pass gives 1380 each at 6238 bytes with a
// 0x5c8 frame. Carrying the minimum static count gives 1355, subtracting the static population 1404,
// transferring contacts between populations 1408, classifying at row end 1343, tracking the signed margin
// 1409, and counting contacts with relative motion 1412.
// A k,j planar self-dot scores 1599. It recovers the first root's +0x80/+0x7c/+0x78 inputs
// and +0x14 result, with a 0x590 frame at 5990 bytes. The j,k view of the snapshot gives
// 1427, of the input 1621, and a horizontal self-dot 1599. Ordered compression endpoints give
// 1394, one signed ratio 1383 at retail length, and bounded interpolation in the interior
// 1489. Reading the stored bounds together scores 1409 by pointer and 1375 by value.
// M3 lane GB r61 (10 valid fast trials + 1 flag diagnostic; 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0, 0x2277b0 MATCH
// each run; control 1344 at 6243 B, fr=0x5d0): duplicate impact search with `bool found` (threads straight to exit)
// 1344 (1454 insns); wheel loop without local_9/local_10 field pointers 1358 (6238 B), + cross3f_staged 1392;
// existing havok_component_rigid_body_mass_get 1387 (6211 B, out of line); local_51->m_motion->getMass() directly
// 1439 (6201 B, al 1552, mk 876); combined dedup + no local_9/10 + local_51->getMass() 1428; dv scale `-rate * x`
// 1345; powered slip via vector3f_add_scaled 1351 (6259 B); sqrtf on friction roots and site 7 1356 (6238 B);
// typed s_206090_point array indexed directly in wheel loop 1360; diagnostic `/Ob1` (without `/Oi`) 1344 (same code).
// Body unchanged.
// M3 lane GA r65 (held by machine 3): a typed `s_query_batch_result local_36[16]` whose material member is the
// existing `c_type_47f957` (its constructor gives retail's 16-element store loop), with `c_type_47f957 field_b0` and
// `point_offset_along_vector` at the impact position, reached 1328 (6238/6238 B, mk 1102 -> 1076). Held because
// src/unknown_181a10.cpp already defines s_query_batch_result with a `short` material: the record needs one shared
// definition first. No other form this round went below 1344 without the typed record.
// M3 lane GC r3 (28 fast trials across 4 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 all MATCH;
// control 1344 at 6243/6238 B, fr=0x5d0, al=854, mk=551; body unchanged). Structural breakthrough: adding
// `function_2079f0(&local_0->field_0, local_38, true);` after `function_2079f0(..., false);` in both inactive `else`
// arms (symmetric with the two `0x2078f0` calls) inlines `0x2079f0`'s dead `if (!true)` loop to zero instructions and
// reproduces BOTH of retail's non-loop 16-byte pads (`0x207420` and `0x207640`); on HEAD it also flips the contact
// loop to retail's three per-pass `imul`s (`0xd8/0x4c/0x3c`, 1710 at 6512 B, fr=0x5c8; site 1 only 1710; `for (k<2)`
// loop 1657 at mk=448). Alone on HEAD: `point_offset_along_vector`, `c_type_47f957 field_b0`, and both tie 1344.
// Combined with `contact` ptr + direct magnitude + in-place `field_4c` + direct `local_56` + `normal_copy` (`[esp+0xd0]`):
// 1505 (6121 B, fr=0x590, al=720, mk=481, 3 `imul`s, scale loops rolled). Switching scale to straight-line +
// `vector3f_add_scaled` + direct `return` + `cross3f_staged` torque crosses + float wave + `dynamic` bool + early
// kinetic `sqrt` + `point_offset_along_vector` + `impact_data_set` + `impact_release` + retail final loop drops
// `al 854 -> 551, mk 551 -> 335` (`1532` at 6105 B, 1450/1455 insns, fr=0x598; + `local_19.field_c`/`local_48` 1530 at
// al=535, mk=325; without `normal_copy` 1676 at fr=0x580; without `2079f0(true)` 1637 at al=628, mk=357; keeping
// `magnitude_input` copy 1504 at fr=0x5d0), but reverts the contact loop to strength reduction (`1` imul). Proved via
// threshold probes that 1 extra inner loop inside the contact loop (4 inner loops total: `local_75` + 2 dead
// `2079f0(true)` + 1, at first or last scale: 1532 at fr=0x590, **`al=512, mk=297`** / 1561 at mk=318; 3/5/7 loops
// 1425/1440/1396) flips the contact loop back to retail's exact 3 `imul`s (`0xd8/0x4c/0x3c`) and exact head/tail,
// whereas 1 extra loop in the wheel loop does not (1559/1527, 1 imul). Open: the 4th dead/inlined loop inside the
// contact loop and last 4 B of frame (`0x590 -> 0x58c`).
// M3 lane GA r69 (19 compiled untried fast trials across 2 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0, all MATCH; control 1344 at 6243/6238 B, fr=0x5d0, +0x2; body unchanged): on the clean direct-magnitude /
// straight-line-scale / paired-`2079f0(false/true)` / `impact_data_set(..., NULL)` / `impact_release` rebuild (`1668`
// at `5980 B`, `fr=0x590`, `imul=0`), replacing site-6 `function_206097` with existing `normalize_inline` recovers
// retail's exact **`0x58c` frame** and `+0x4e` first diff (`1618` at `5970 B`, `1451/1455` insns, 47/51 prologue insns
// exact, `local_4` at retail's `[esp+0xb8]`). Adding a 3rd dead `function_2079f0(..., true)` in `else` of the impact
// gate (`1620`, `5996 B`, `imul=0`; without `normal_copy` `1730` at `fr=0x580`; keeping `magnitude_input` `1397` at
// `6201 B`, `fr=0x5c8`; early kinetic `sqrt` `1596`, without `normal_copy` `1683` at `fr=0x588`; direct friction
// projections `1535` at `6098 B`; direct `local_51->getMass()` `1605`; site-7 `function_206093` `1624`), `else` of
// `normalize(&local_56)` (`1624`, `imul=0`), or `else` of `local_74 != NONE` (`1650`, `imul=0`) does not disable
// contact-loop strength reduction once scale is straight-line. On `HEAD` (`1344`): `contact` ptr `1461` (`fr=0x5c8`),
// + in-place `field_4c` `1410` (`fr=0x5c0`), paired `2079f0` + impact-gate `else` `2079f0(true)` `1711` (`imul=3`),
// direct `return` + float wave `1390`, `cross3f_staged` both torques `1377`, `vector3f_add_scaled` projections +
// `point_offset_along_vector` `1503` (+ `contact` ptr + direct `return` + float wave `1580`).
// M3 lane 12 r230 (fast, plain-confirmed, with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH; control
// 1344, aligned 1353/1408/943 raw/stack-masked/register-masked). Kept 1344 -> 1327 (6243 B, 1355/1421/930): the friction
// vector picked by a conditional expression on the contact's two flags, the condition named once and read again for the
// magnitude recompute (the same 1327 with the pointer compared instead of the name). Also tried: the contact-query
// arrays and everything after the first loop in their own block 1344 (frame still 0x5d0); the three friction limits as
// one if/else 1337 (6238 B), with the kept form 1326 (6243 B); the steering sign as `if (...) local_11 = -local_11` 1401
// (6238 B), with the if/else limits 1371; on 1327: the brake fraction as an if 1366 (6238 B), the trigger fraction's
// arms as nested ifs 1383 (6259 B), the damping term as an if/else 1327 (same code), the impact count as an if 1327, the
// friction limit compare with its operands swapped 1327 (same code).
// M3 lane 8 r278 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1327). Frame reading: ours packs five magnitude snapshot homes plus the slip arm's copy; retail has four snapshot
// homes, and its slip arm takes the length from the copy itself, then keeps the normalised components in XMM (the 0.9
// root is computed and stored as a float first). Forms: the slip arm's normalisation through normalize_inline 1376
// (6179 B, frame 0x5c0), through function_206097 1376 (6179 B), through normalize3d 1418 (6163 B); the friction
// direction's normalisation through function_206097 1400 (6195 B), with the slip arm's 1421 (6163 B, frame 0x5b8);
// normalize_inline with the slip scale through vector3f_scale 1416 (6195 B); vector3f_scale alone 1396 (6259 B).
// Body unchanged.
// M3 lane GD r26 (30 fast trials across 3 batches on the 1319 base with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH; control 1319 at 6249/6238 B, fr=0x5d0, ins=1451/1455, imul=0, al=2325, mk=1054; body unchanged).
// Structural finding: placing `use_planar_velocity` ahead of retail's three separate `field_82` ternaries (`local_62`,
// `local_64`, `local_63`) alone disables contact-loop strength reduction (`imul=3`, zero dead loops needed: 1720 at
// 6550 B, mk=794 on HEAD; 62/63/64 ternaries 1359, imul=0). Also on HEAD: `basis_dot_xzy` 1333 (mk=1023), `magnitude3d`
// site 7 1375 (mk=1023), `impact_data_set` 1370 (mk=993), direct return 1337, straight-line scale 1440, paired
// `2079f0(true)` 1711 (imul=3), combo 1677 (mk=764). On direct-magnitude + straight-line scale + `normalize_inline` +
// in-place `field_4c` + retail ternaries + `impact_data_set` + direct return (`1482`, fr=0x57c, imul=3, mk=715; + `for`
// scale/proj 1411/1390 at 6238 B, mk=704/743): adding `contact` ptr gives `1534` (fr=0x57c, mk=698; without `2079f0(true)`
// `1528`, still `imul=3`!), + early kinetic `sqrt` `1503` (mk=655), + `basis_dot_xzy` + `magnitude3d` `1542` (mk=649),
// + direct `local_56` + `normal_copy` `1472` (fr=0x590, mk=660; without `2079f0(true)` `1483`, imul=3; keeping `206097`
// `1498`), + retail tail `1493` (mk=640), + float wave + `cross3f_staged` torques `1517` (mk=616), + found-first tail
// `1459`, + GB6 `local_19.field_c`/`local_48` order **`1458`** (`6158/6238 B`, fr=0x590, imul=3, al=1804, **`mk=572`**);
// keeping `contact_velocity` without `normal_copy` gives `fr=0x588` (`1481`, mk=586; double mag `1462`/`1490`;
// `vector3f_add_scaled` `1565`). Frame now brackets retail's `0x58c` (`0x588`/`0x590`) with `imul=3` and no fake loops.
// M3 lane 7 r282 (fast screen, no caveat, fast = full 1319; 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 MATCH each
// run). Padding reading: ours pads the wheel loop's head (a jmp over the pad) and the query-result constructor loop,
// retail pads neither, but pads the contact loop's head and the joins after both skip calls. Forms: the in-place add
// helper as a 3-pass component loop like the scale helper 1397 (6265 B; unrolled before layout, no join padding); the
// query-result array and the impact list declared ahead of the three counters and the flag 1311 (frame 0x5cc; a
// declaration order, match-only: lead); the impact list after the query-result array 1319 (same code); the field_74
// subtraction through vector3d_from_points3d 1368 (6238 B); the result as one initialised bool 1334 (6262 B); the
// contact count named once for the guard, call, loop and result 1382; the wheel count named once 1447 (6265 B).
// Body unchanged.
// M3 lane 6 r300 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH; control 1319 at
// 6249 B, 951 opcode-aligned differences). Block-layout reading of the friction limit: retail lays the out-of-range
// result right after each compare (`jb` to the next test, then the 0.0 or 1.0 store and a jump to the join) and selects
// the near-zero arm's result by a default store. Tried: both range arms as range-first if/else chains 1389 (6265 B: the
// 0.0 arms merge into one shared block, unlike retail's per-arm copies), the same as range-first conditional
// expressions 1389; with the near-zero arm as a default store and an `if` 1378 (6249 B, 940 opcode differences); the
// first range arm alone as a chain 1328; the default-store arm alone 1368 (950). Body unchanged.
// M3 lane GB r88 (26 untried fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0
// all MATCH; control 1319 at 6249/6238 B, fr=0x5d0, +0x2; body unchanged): on HEAD (1319), computing `local_19.field_c`
// ahead of `local_19.field_0` (retail `0x206350..0x2063a0`) hits 1314 (-5, under keep bar, `mk=1135`; + `local_48`
// before `local_47` 1313, -6, `mk=1112`; + float-product `local_95` 1369; + direct return 1332; + swapped wheel `dot3f`
// 1314; + `vector3d_from_points3d` for `local_60` 1314). Other untried trials on HEAD: found-first tail `if (local_85)`
// 1393 (6243 B, drops row-52 pad and moves `0x227990`/`0x2294a0` 26-29 rows closer to retail; + direct return 1411; +
// `0x226f80`-style final `for` + direct return 1386; + `local_48` order 1387; + early kinetic `sqrt` 1404 at 6238 B,
// `al=1546`, `mk=1127`), early kinetic `sqrt` alone 1407 (6238 B, `al=1549`, `mk=1129`), `0x226f80`-style final `for`
// alone 1393, direct return alone 1337, combined + early `sqrt` 1422 (+ float wave 1422, + `impact_data_set` 1446, +
// `use_planar_velocity` ahead of three `field_82` ternaries 1698 at `fr=0x5c8`, `al=1399`, `mk=940`), wheel/slip/both
// `vector3f_add_scaled` 1382/1372/1400, wheel `cross3f_staged` / `function_206092` 1433/1419, float-product `local_95`
// alone 1374 (+ `basis_dot_xzy` 1334), `sign`-first `field_8c` 1319.
// M3 lane GB r91 (24 untried fast trials across 3 batches + plain full-LTCG confirmation with 0x2056e0, 0x2078f0,
// 0x2079f0, 0x207ab0, 0x2277b0, 0x185be0, 0x1c4590, 0x214ac0 and 0x214b80 all MATCH, 0x24cf66 2; control 1319 at
// 6249/6238 B, fr=0x5d0, 1451/1455 insns, al=1809, mk=905): KEPT 1319 -> 1311 (-8 pts, exact 6238/6238 B, exact
// 1455/1455 insns, fr=0x5cc, al=1542, mk=883, 0 lost): removed the 1-caller file-local duplicate `function_206097`
// and called existing shared `normalize_inline(&local_48)` at site 6 (matching retail 0x2071ac..0x20721f `i*i+k*k+j*j`,
// `fabs`, `1.0f/m`, `inv*i/inv*j/k*inv`). Also tried (not kept): `normalize_inline` + `local_19.field_c` first 1305
// (NOT kept: order), + `local_48` first 1309 (NOT kept: order), + both 1303 (`al=1464, mk=845`, NOT kept: order), +
// `((k+1)*0.5)/mass` 1358, + `basis_dot_xzy` 1439; on HEAD: `62/64/63` order 1319, early `speed_limit` 1335,
// `scale_vector_by_double` 1360 (`6238 B`), direct `local_56` 1404; on `1313` (`ray_c` + `local_48`): `62/64/63` 1313,
// early `speed_limit` 1345 (+ `62/64/63` 1345), retail `local_72` order 1314, `scale_vector_by_double` 1357 (`6238 B`),
// `normal_copy` 1536 (`fr=0x5e0`), direct `local_56` 1403, `62/64/63` + early kinetic `sqrt` 1407 (`6238 B`); on the
// retail-shape `fr=0x590`/`imul=3` bundle (`direct mag` + `straight scale` + `normalize_inline` + in-place `field_4c` +
// `contact` ptr + `use_planar_velocity` before 3 `field_82` ternaries + `normal_copy` + `early ksqrt` + `scale_vector_by_double`
// + `impact_data_set` + `basis_dot_xzy` + `magnitude3d` + found-first + direct return): 1535 (`6108 B, fr=0x590, imul=3`),
// + early `speed_limit` 1542, + wheel `vector3f_add_scaled` 1538, + by-value plane-project helper 1527 (`6118 B`), + loop
// scale 1482 (`6118 B`), without `impact_data_set` 1560.
// M3 lane 14 r210 (H2M_FAST with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1311).
// Frame reading: every memory object first referenced in the contact loop interferes with every other one there, so
// the five inlined magnitude-input copies take five 12-byte cells (60 of the 64 extra bytes; the direct read re-measured
// 1614 at 5996 B, frame 0x590, register- and offset-masked aligned 836 against 903). Forms: the result flag declared at
// the function's top 1329; the snapshot declared const 1311 (same code); the impact list's not-found test as
// `local_75 == local_33` 1359; the impact row count read through local_81 1333 (6217 B); the capacity test without the
// (dword) cast 1311 (same code). Body unchanged.
// M3 lane GB r96 (24 compiled untried fast trials across 3 batches + plain full-LTCG confirmation with 0x2056e0,
// 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 all MATCH; control 1311 at 6238/6238 B, fr=0x5cc, 1455/1455 insns, al=1348,
// mk=898): KEPT 1311 -> 1291 (-20 pts, exact 6238/6238 B, fr=0x5cc, 1452/1455 insns, al=1313, mk=877): deleted file-local
// duplicate function_206092 and called existing shared cross3f_staged (include/vector_products.h) at all three sites.
// Also tried on 1311 (not kept): wheel cross via function_206092 1405 (mk=843), all 4 crosses via cross3f_staged 1417
// (+ vector3f_add 1417), all 4 via plain cross3f 1305 (6249 B), vector3f_add alone 1358, scale_vector_by_double 1379,
// normalize_inline at local_56/local_99/both 1361/1383/1418 (fr=0x5c0/0x5c0/0x5b4), in-place field_4c 1411 (mk=866),
// typed final impact loop 1399 (+ found-first + direct return 1423), direct impact_data_set 1363, early kinetic sqrt +
// scale_vector_by_double 1379. Stacked on 1291: + vector3f_add 1291 (mk=878), + impact_data_set 1356, +
// scale_vector_by_double 1350, + early kinetic sqrt 1394 (mk=853), + normalize_inline(&local_56) 1366 (mk=872). Clean
// retail imul=3 bundle without mat_a (direct mag + straight scale + vector3f_add + cross3f_staged x4 + wheel add_scaled +
// contact ptr + in-place field_4c + use_planar_velocity before 3 ternaries + early ksqrt + scale_vector_by_double +
// direct impact_data_set + typed found-first final loop + direct return): 1488 (fr=0x590, mk=563; without normal_copy
// 1495 at fr=0x580, mk=545; + paired 0x2079f0(true) 1486 at fr=0x590, mk=526; + normalize_inline all 1488 at mk=571).
// M3 lane GA r101 (100+ fast trials + plain full-LTCG confirmation with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0,
// 0x2277b0, 0x185be0, 0x1c4590, 0x214ac0, 0x214b80 and 0x24cf66 all MATCH; control 1291 at 6238/6238 B, fr=0x5cc,
// imul=0/3, al=1726, mk=1038): HELD 1291 -> 1242 (-49 pts, 6207/6238 B, first +0x62, exact fr=0x58c, imul=3/3,
// al=803, mk=455; S00 al=2 mk=0, S02 al=8 mk=6, S03 al=13 mk=1, S06 74/74 mk=6, S14 29/29 al=0 mk=0): deleted all four
// remaining file-local helpers (function_206093..206096) in favour of existing shared length_sq3f, normalize3d (with
// existing g_45dbd8 at site 1 matching all 34 retail insns byte-for-byte), vector3f_add, vector3f_scale,
// vector3f_add_scaled, cross3f_staged (wheel site too), basis_dot_xzy and impact_data_set; typed s_206090_point[16],
// s_206090_contact pointer and s_havok_component_impacts_206090 (dropping local_7/9/10, local_30 and contact_velocity);
// retail operand order on wheel/contact vector3f_add; stepwise local_13 (`l*l`, `*= sign`, `*= field_88`); contact_vel
// pointer updated in place; speed_limit/min_mass/max_mass 2-use locals for PIN/MAX; local_58 -= in-place scaled
// normal_component; use_planar_velocity ahead of three field_82 ternaries (recovering all three imuls without dead
// loops); early kinetic sqrt ahead of normalize3d(&local_99); direct return. Also tried (not kept): local_56 via
// vector3f_scale + split local_54 1249 (al=785, mk=437); speed_limit right before MIN(MAX) 1302; local_13 with (real)
// casts 1051 (6223 B, S01 186/186, not kept: cast); local_48 moved early + local_58 rewrite 1015 (not kept: order/dead
// store); normal_copy dropped 1424 (fr=0x57c); plain cross3f x4 1125 (fr=0x590, mk=563); scale_vector_by_double 1217
// (fr=0x590); paired 0x2079f0(true) 1336..1422; S09 bool found flag 1238 (S09 23/23 exact, match-only); tail
// if(local_85)/continue/nested/if(local_33>0)/two-ifs 1060..1439 (still puts search loop ahead of while); out-of-line
// 0x30bf0/0x11d580 1708/1553; planar if/else 1317.
// HELD by machine 3: the bundle mixes real forms (existing shared helpers in place of the four file-local ones,
// the typed point record, arm swaps with negated conditions) with match-only ones (local_13 split into three
// statements, the local_98 store moved into the condition, two-term sum and vector3f_add operand reorders, named
// locals for the PIN and MAX arguments and the contact velocity); kept only inside a byte match.
// M3 lane GB r100 (21 compiled untried fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH, 0 caveats; control 1291 at 6238/6238 B, fr=0x5cc, imul=0/3; body unchanged): pure real-forms-only
// subset (deleting function_206093..206096 for existing length_sq3f, normalize3d + g_45dbd8, vector3f_add,
// vector3f_scale, vector3f_add_scaled, cross3f_staged x4, basis_dot_xzy and impact_data_set; typed s_206090_point[16],
// s_206090_contact * and s_havok_component_impacts_206090; use_planar_velocity ahead of 3 field_82 ternaries; early
// kinetic sqrt; direct return; zero match-only forms) scores 1490 (6147 B, fr=0x57c, imul=3/3, al=535, mk=301); keeping
// field_82 if/else 1631 (6006 B, fr=0x584, imul=0); vector3f_add_scaled projections 1564 (6073 B, fr=0x57c); final-loop
// variants on it: continue + found-first / found-first 1488 (6149 B), for-cond + continue 1470 (6165 B), if(local_33>0)
// + continue 1469 (6165 B, fr=0x578, all keep search loop ahead of while impact_release); local_58 normal_component via
// vector3f_scale 1467 (6147 B, fr=0x57c, al=520, mk=274; both local_56/local_58 1497; + positive for-cond 1485; indexed
// contact 1494 at 6339 B; vector3f_add_scaled local_60 1503); in-place scaled `normal_component = *local_46` on local_58
// 1458 (6169 B, fr=0x590, al=531, mk=280; + if(local_33>0) continue 1466 at al=521, mk=275; both local_56/local_58 1397
// at 6201 B, fr=0x59c, mk=273; plain cross3f x4 1470; late kinetic sqrt 1469; positive S11 arm first 1452 at 6174 B). On
// HEAD 1291: S11 if(local_33>0) continue 1410 (6259 B), continue + found-first 1394 (6243 B), typed s_206090_point +
// basis_dot_xzy 1367 (6249 B). Pure real forms halve masked diffs (mk ~500 -> 273) and recover all 3 imuls without
// match-only pieces, but remain short of retail's 6238 B with search ahead of while impact_release, so HEAD stays at
// 1291.
// M3 lane GC r41 (18 compiled untried fast trials across 2 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr 0x5cc, imul=0/3, al 1313, mk 1020; body
// unchanged): on HEAD (1291), replacing individual file-local helpers: `vector3f_scale` (deleting `function_206096`)
// 1441 (6201 B, fr 0x5c8; + `vector3f_add` deleting `function_206095` 1441), `normalize3d` (deleting `function_206094`)
// 1460 (6134 B, fr 0x5b4), `length_sq3f` in `function_206093` 1596 (5996 B, fr 0x590), deleting all 4 file-local
// helpers (`function_206093..206096`) for shared `length_sq3f`/`normalize3d`/`vector3f_add`/`vector3f_scale` 1680
// (5964 B, +0x4e, exact fr 0x58c; + `g_45dbd8` and `normalize3d(&local_48)` 1629 at 6012 B, +0x4e, fr 0x58c, al 1252;
// + `s_206090_contact *contact` + `use_planar_velocity` ahead of 3 `field_82` ternaries 1544 at 6092 B, fr 0x588,
// imul=1/3, al 1171, mk 899, + `if (local_33 > 0) { ... continue; } while (impact_release)` 1474 at 6112 B, al 1167,
// mk 898); `vector3f_add_scaled` on wheel+slip 1407 (6249 B); `normalize3d(&local_48)` alone 1327 (6238 B);
// `s_206090_contact *contact` alone 1438 (6201 B, fr 0x5c8); `use_planar_velocity` + 3 `field_82` ternaries alone 1704
// (6534 B, fr 0x5c4, imul=1/3, al 1214; + `contact` ptr 1530 at 6358 B, imul=1/3, al 1175, mk 906). Final-loop layout
// variants on HEAD (all keep search ahead of `while impact_release`, `wf=0`): `impacts.cpp`-style outer `for` +
// `if (local_84[0xe])` found-first 1388 (6243 B, al 1280, mk 1000), `while (local_86 < local_33)` ties 1291, inline
// search helper 1561 (6069 B, outlines), `if (local_33 > 0) { ... if (local_85) { ...; continue; } } while (...)` 1410
// (6259 B; + `impacts.cpp` outer `for` 1408). Body unchanged at 1291.
// M3 lane GB r105 (32 compiled untried fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc, imul=0/3; body unchanged): S11 final-loop
// layout probes on HEAD (`if (local_84[0xe])` + direct `s_havok_component_impacts` in both outer/inner loops 1418 at
// mk=849, found-first 1430, `!local_85 &&` no-break 1402 at 6238 B / fr=0x5c8, `while (local_86 < local_33)` 1418,
// `for (; count > 0; )` 1418, outer `local_85` 1430, `if (local_33 > 0)` inside `if (local_84[0xe])` 1415) all keep
// search ahead of `while impact_release` (`wf=0`); uncast `scale_vector_by_double` on HEAD 1350 (`fr=0x5d0`), 2-use
// `ray_length` + `local_20` inside `if` 1412 (`6238 B`). On 100% pure real-forms rebuild (deleting `function_206093..
// 206096` for shared `length_sq3f`/`normalize3d`+`g_45dbd8`/`vector3f_add`/`vector3f_scale`/`vector3f_add_scaled`/
// `cross3f_staged` x4/`basis_dot_xzy`/`impact_data_set`, typed `s_206090_point[16]`/`s_206090_contact *`/
// `s_havok_component_impacts`, `use_planar_velocity` before 3 ternaries, early kinetic `sqrt`, direct return; base
// 1479 at 6136 B, fr=0x57c, imul=3/3, mk=477): uncast `scale_vector_by_double` 1457 (`6172 B, fr=0x580`), + `normal_copy`
// 1446 (`fr=0x590`), + `s11_direct_if_e` **1316** (exact `6238/6238 B, 1455/1455 insns, fr=0x590, imul=3/3, mk=498`;
// found-first 1346; `l20` inside 1376; + `ray_length` 1468; + 2-use `steer_weight` 1320), in-place scaled `normal_component`
// 1333 (`6238 B, 1455 insns, mk=484`), + 2-use `steer_weight` **1302** (exact `6238/6238 B, 1455/1455 insns, fr=0x590,
// imul=3/3, mk=497`; without `point` ptr 1349; + `list_local` + retail ratio predicates 1318 at `6238 B, mk=455`);
// without `sdouble` 1373 (`fr=0x590, mk=484`, no `normal_copy` 1436 at `fr=0x57c`, `vector3f_scale` `normal_component`
// 1443 at `fr=0x57c`, `s11_orig` 1470, + `steer_weight` 1353 at `mk=465`, + in-place `nc` + `steer_weight` 1376 at `mk=466`,
// + retail ratio 1376 at `6238 B`, + `s11_list_local` 1374); inline `double` static friction 1330 (`6238 B`, + ratio +
// `steer_weight` 1395), `vscale` double cast 1373. Pure real forms now reach `1302` at exact `6238/6238 B` / `1455/1455`
// insns (`mk 877 -> 455`, `imul=3/3`, `fr=0x590` just +4 B over retail's `0x58c`), leaving S11 `wf=0` and the +4 B temp
// slot open. Body stays at 1291.
// M3 lane 5 r308 (reduced-image screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run, no
// caveat; control 1291 at 6238/6238 B, +0x2, frame 0x5cc). Frame reading: the packer gives each of the five
// magnitude snapshot copies a 12-byte home of its own (60 of the 0x40 bytes over retail's 0x58c; every one is refused
// by the other four as interfering although their reference ranges are disjoint). Wheel-loop forms not listed above:
// the larger-magnitude pick (local_14) as an if / else 1291 (same code); the spring term (local_28) as its difference
// followed by `local_28 *= ...` for the four factors 1291 (same code); the query world named in a pointer ahead of the
// hit test 1342 (6238 B); the two threshold magnitudes (local_97, local_98) through fabs 1384 (6217 B); the pick with
// both magnitudes written in its condition, no local_95 / local_96, 1292 (6238 B). Body unchanged.
// M3 lane 13 r215 (reduced-image screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run;
// control 1291 at 6238 B, frame 0x5cc; brackets = aligned rows exact / registers and stack offsets masked, control
// [1313/876]). Reading of the wheel loop's head: retail loads the point row's +0x20 factor and the wheel's +0x88 factor
// in the block of the steering clamp's first compare (0x206247, 0x20624c), long before their products, and later
// copies the gain and multiplies it by the kept +0x20 factor; ours loads each factor at its product. Forms: the +0x20
// factor read into a named local at the loop's top 1333 [1302/894] (the gain copy and the product are then retail's
// `movaps xmm1, xmm0; mulss xmm1, xmm7`); the +0x20 and +0x88 factors both named there 1411 (6265 B) [1321/826]; the
// +0x20 and +0x10 factors both named there 1472 (6265 B) [1373/904]; the +0x88 and +0x20 factors named after the
// steering clamp instead 1386 (6249 B) [1323/821]; the sum of the two spring forces named once for the ray direction
// and the compression test 1358 [1335/892]. Body unchanged.
// M3 lane GB r114 (29 compiled untried fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr 0x5cc, imul 0/3, al 1313, mk 877; body
// unchanged): pure real-forms rebuild (deleting function_206093..206096 for existing length_sq3f, normalize3d +
// g_45dbd8, vector3f_add, vector3f_scale, vector3f_add_scaled, cross3f_staged x4, basis_dot_xzy, impact_data_set and
// scale_vector_by_double; typed s_206090_point[16], s_206090_contact * and s_havok_component_impacts_206090; in-place
// contact->field_4c; steer_weight 2-use local; use_planar_velocity ahead of 3 field_82 ternaries; early kinetic sqrt;
// normal_component copy; direct return; zero match-only forms) scores 1303 (6220 B, fr 0x590, imul 3/3, al 836, mk
// 480); with length_sq3f(&local_78) or basis_dot_xzy(&local_78, &local_78) + g_45dbd8 hits 1289 (-2, under keep bar)
// at exact 6238/6238 B and 1455/1455 insns (fr 0x590, imul 3/3, al 799/785, mk 486/479; dropping steer_weight 1322/
// 1325; + dropping scale_vector_by_double 1340 at 6216 B, al 734, mk 435, matching lines 0..99 verbatim aside from +4 B
// frame). Without scale_vector_by_double on 1303: 1375 (6216 B, fr 0x590); without normal_component too 1459 (6178 B,
// fr 0x57c); without steer_weight on 1303: 1349; without wheel vector3f_add_scaled on 1322: 1309; S11 tail variants on
// 1303/1289 (reread+found+continue 1379, early local_33<=0 release 1666 at fr 0x598, nested if(local_33>0) 1407, outer
// while 1303, typed list pointer 1445, found-first on 1289 1404) all keep the search loop ahead of while
// impact_release; contact arm swaps (field_b3 continue 1378, + field_84<=0.0001f 1418, + local_66<=local_64 1418,
// without scale_vector_by_double 1420) and local_56 copy+add_scaled 1398; on 1289, direct local_56 without initial
// copy 1427 (6204 B, mk 462; via vector3f_add_scaled 1514 at fr 0x588; + direct local_58 with/without normal_component
// 1495/1401 at fr 0x580; + no steer_weight 1428, mk 453; + havok_component_rigid_body_get at both sites 1427; +
// local_51->m_motion->getMass() 1411, al 724, mk 450; diag early local_48 1427, mk 443). Stack map on 1289 shows all
// large objects from +0x9c..+0x5a0 match retail shifted by +4 B (0x590 vs 0x58c) because local_49 spills to [esp+0x10]
// instead of reusing ESI over local_40, leaving 18 vs 17 live scalar slots below +0xb4.
// M3 lane GA r119 (25 compiled untried fast trials + 1 repro across 3 batches + plain full-LTCG check with 0x2056e0,
// 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 all MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2,
// fr 0x5cc; body unchanged): HELD lead (held as a patch, costs layout flipper 0x24cf66 score 2 at +0x3bd in plain full
// LTCG): 1266 (-25 pts, exact 6238/6238 B, exact 1455/1455 insns, fr 0x590, imul 3/3, al 1391, mk 451, all 5 peers
// MATCH): pure real-forms rebuild (deleting function_206093..206096 for existing length_sq3f, normalize3d + g_45dbd8,
// normalize_inline, vector3f_add, vector3f_scale, vector3f_add_scaled, cross3f_staged x4, basis_dot_xzy,
// impact_data_set, scale_vector_by_double and point_offset_along_vector; typed physics/point/contact definitions and
// impact-list views; in-place contact->field_4c; 2-use point->field_88 local matching retail 0x2061b4..0x20622f
// verbatim; use_planar_velocity ahead of 3 field_82 ternaries; early kinetic sqrt; in-place normal copy; direct return)
// with outer impact-list count directly in the for condition (as impacts.cpp) and local_80 kept in the inner count
// loop (same 1266 with or without typed physics/point/contact definitions; without 2-use field_88 local 1340 at 6220 B,
// mk 458; without scale_vector_by_double 1366 at 6216 B, mk 465). Also tried on the pure real-forms base (1345 at
// 6220 B; all fr 0x590, wf 0): outer for-condition count reading local_3->unknown20 in both loops 1287 (6238 B,
// 1455 insns, mk 475), + component_time_step() 1373 (6238 B), + rigid_body_keyframed 1397 (6207 B), without 2-use
// field_88 local 1323 (6238 B, mk 463), without scale_vector_by_double 1365 (6216 B), direct local_56 without initial
// copy 1427 (6204 B, mk 458), g_45dbd8 at all 5 zero compares 1308 (1287 with local_80 inner, 1374 + component_time_step,
// 1336 + local_50 declared first, 1383 + found-first); on 1345 base: free havok_component_rigid_body_linear_velocity_change
// + havok_object_get 1400, typed definitions 1345, havok_component_rigid_body_get + free velocity change 1381, inlined
// local_52 inside PIN 1523, component_time_step() 1350 (6238 B, mk 455), typed impact view 1345, found-first for-loop
// release 1415, 2-use ray length local 1374. Body restored to 1291 due to 0x24cf66 flipper.
// M3 lane GB r117 (29 compiled fast trials across 2 batches + plain full-LTCG confirmation with 0x2056e0, 0x2078f0,
// 0x2079f0, 0x207ab0, 0x2277b0, 0x1c4590, 0x214ac0 and 0x214b80 all MATCH, 0 caveats, 0 lost matches vs baseline where
// 0x185be0 and 0x24cf66 are already DIFF(2); control 1291 at 6238/6238 B, +0x2, fr 0x5cc, imul 0/3): HELD 1291 -> 1266
// (-25 pts, plain confirmed at exact 6238/6238 B, exact 1455/1455 insns, +0x2, fr 0x590, imul 3/3, al 751, mk 450):
// pure real-forms rebuild (deleting file-local function_206093..206096 for existing length_sq3f, normalize3d + g_45dbd8,
// normalize_inline, vector3f_add, vector3f_scale, vector3f_add_scaled, cross3f_staged x4, basis_dot_xzy, impact_data_set,
// scale_vector_by_double and point_offset_along_vector; typed physics/point/contact definitions and impact-list view;
// in-place contact->field_4c; 2-use point->field_88 local; use_planar_velocity ahead of 3 field_82 ternaries in retail
// order; early kinetic sqrt; in-place normal copy matching retail [esp+0xd0..0xd8]; outer for-condition count with
// local_80 in inner count loop; direct return). Other untried trials on 1266 base: length_sq3f(&local_78) 1266 (al 765,
// mk 457), 0.0f tail compare 1279, natural 62/63/64 ternary order 1269, direct local_36[local_38] 1411, narrowing
// local_40 after 0x1d1010 1352, dropping local_51 for havok_component_rigid_body_get 1290 (1456 insns), direct local_41
// 1463 (fr 0x588, mk 448), non-copy vector3f_scale normal_component 1411 (fr 0x580, al 743), direct proj58 subtract 1408
// (fr 0x580), contact_vel ptr 1428, S11 found-first 1383, direct local_36 + narrow local_40 1397, no local_51 + narrow
// local_40 1320, direct local_36 + local_41 + no local_51 1436 (fr 0x588), direct local_3->unknown20 in both loops 1289,
// wheel cross3f first 1318; shared-normal_component / local_81 variants 1540..1639 (direct local_36 / local_41 fr 0x588).
// HELD by machine 3: the 1266 bundle depends on two match-only forms (the three field_82 ternaries placed after
// use_planar_velocity in place of the if/else, and the kinetic sqrt moved ahead of the normal copy); with both put
// back as on HEAD it scores 1512 (6098 B), so the bundle stays a held patch until it reaches a byte match.
// M3 lane 13 r217 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291
// at 6238 B). The frame layout puts the whole 0x40-byte frame excess on the magnitude helper's five 12-byte input
// copies: each instance gets its own slot (they interfere as inlined locals), 60 bytes that retail does not have, while
// retail's x87 reads each vector from its own home. Forms of that helper: the three components read into scalar
// locals 1596 (5996 B); the input bound by const reference 1647 (5996 B); the copy declared const 1291 (same code); the
// vector taken by value at the four call sites 1291 (same code); the sum held in a double before the root 1361 (6249 B).
// Body unchanged.
// M3 lane 14 r216 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291 at
// 6238 B). The normalizer computing its length straight from its vector (the three magnitude-only sites keep the
// snapshot copy) 1449 (6150 B); the magnitude helper's copy inside a nested block 1291 (same code); its root through
// sqrtf 1386 (6265 B); the normalizer as a single-exit result on this body (the scaling inside the inverted test) 1386
// (6265 B); the final loop's steering dot through dot3f with the contact's direction first 1289 (6238 B, under the
// bar). Body unchanged.
// M3 lane 2 r215 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291 at
// 6238 B, fast check 1291). Instruction-kind counts against retail: ours has one x87 negation more and retail nine more
// SSE load/multiply pairs. That is the kinetic arm: retail takes the coefficient's root first, stores it, normalizes the
// direction copy keeping the three scaled components in registers, forms the scale in SSE as zero minus the product and
// writes the friction vector straight from registers; ours takes the root after the normalizer, so the product stays on
// the x87 stack and the normalized copy is stored and read back (the early-root form above, held as match-only).
// Two isolated operand-order rows remain in the first loop's two closing adds (retail adds destination + source at the
// first add's j and source + destination at the second add's k; ours the reverse at both). New this round, redundant
// paren pairs as an operand-order phase: one, two and three pairs around the first loop's steering product 1337, 1341,
// 1365 (6249 B); one, two and three pairs around the contact loop's damping product 1327, 1356, 1386 (6265 B). The
// phase does move the products, but the unshifted one is the best of each four. Body unchanged.
// M3 lane 12 r250 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291
// at 6238 B). Forms of the magnitude helper: its copy declared bare and assigned 1291 (same code); the copy filled
// member by member 1596 (5996 B: the copy is then dropped and the squares go to SSE, the direct read's code); the
// copy's length through dot3f 1328 (6238 B); the float sum named ahead of the root 1327 (6238 B); the copy made from a
// `vector3f const &` bound to the argument 1386 (6265 B). Only the whole-aggregate copy keeps retail's x87 squares
// (`fld m32; fmul m32` read twice), but each inlined copy keeps its own home. Body unchanged.
// M3 lane 12 r251 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291
// at 6238 B). The wheel's +0x88 factor in a two-use named local declared at its first use 1375, at the wheel loop's
// top 1365 (retail loads it in the steering clamp's first block and keeps it in a register for both products); the
// contact definition's bit 1 read at each of its two uses (no local_41) 1368 (6249 B); the steering update's test
// reusing the dot it has just summed (`local_77 > 0.0f`) 1283 (6249 B; not retail: retail sums that dot a second
// time, k and j first, right ahead of the compare, so the gain is positional); the excess slip computed after the
// impact direction's normalize 1320 (6249 B); the query row pointer formed after the 0x207ab0 call 1299. Retail's
// last magnitude squares the scaled vector in x87 from its own frame cells, each component loaded twice. Body
// unchanged.
// M3 lane 5 r315 (reduced-image screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run;
// control 1291 at 6238 B, masked aligned 877). Frame ledger: every 12-byte aggregate here interferes with every other
// (even ones in disjoint blocks), so each of the magnitude helper's five inlined input copies keeps its own 12-byte cell:
// 60 of the 64 frame bytes over retail. With the helper reading its argument directly (1596, 5996 B) the normaliser's
// site already squares from the vector's own cells as retail (`fld m32; fmul m32` at retail's offsets). On that read:
// the kinetic arm's root taken ahead of the direction copy 1554 (6040 B, masked 777; x87 counts then equal retail's
// but for the last root); its four factors reordered 1554 / 1596 (same code); the scale as `0.0f - product` 1547
// (6040 B, masked 801); the last block's root as a float sum of the scaled vector's squares (no double casts, i, k, j)
// with the early root 1520 (6056 B, masked 752: every x87 count now equals retail's), with the zero-minus scale 1506
// (6040 B, masked 766), without the early root 1588; that float root alone on this body 1327 (6238 B, masked 889); the
// kinetic factor order alone 1291 (same code). Still short by the contact pass's three per-pass multiplies, retail's
// second exit and the contact loop's block order. Body unchanged.
// M3 lane AO r16 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291
// at 6238 B). The magnitude helper squaring in double straight from its argument 1556 (6044 B: each component is then
// loaded once and squared on the x87 stack, where retail multiplies by the memory operand again); the same double
// squares on the copy 1341 (6238 B); the scale helper written as three statements 1441 (6201 B); the last loop's member
// count read through the member-list pointer 1311 (6218 B); the last block's magnitude through the magnitude helper
// 1370 (6281 B); the list-full test without the unsigned cast 1291 (same code); the steering dot through dot3f
// (contact first) 1289 (under the bar); the first loop's yaw product as `0.0f - product` 1365 (6249 B). Body unchanged.
// M3 lane 15 r217 (H2M_FAST with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1291 at 6238 B, frame 0x5cc against retail's 0x58c). Forms: the magnitude helper's input copy declared const 1291
// (same code); the definition and owner-record pointers defined in the other order 1291 (same code); the ray record
// declared once ahead of the first loop 1386 (6265 B); the normaliser's velocity copy declared bare and then assigned
// 1291 (same code); the linear and angular velocity outputs declared separately, angular first, 1291 (same code).
// Body unchanged.
// M3 lane 11 r232 (fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1291 at 6238 B). With the magnitude helper reading its argument directly (re-measured 1596, 5996 B) the first
// normalise squares local_56 from retail's own cells (+0x80, +0x7c, +0x78), so retail's helper takes no copy; among the
// bytes then missing are two aggregate copies retail makes at the second projection (field_4c into +0x84 and the
// contact normal into +0xd0, the projection reading that normal copy) and the final search loop, which retail lays out
// after the tail. Forms: the helper's input bound by const reference with the squares in double 1548 (6044 B); the
// magnitude-only sites reading directly while the normaliser keeps its copy 1472 (6108 B); the direct helper with the
// second projection's dot taken from local_58 1599 (5996 B); local_99 initialised by an aggregate select of local_58
// or local_60 1346 (6265 B), with the direct helper 1584 (6012 B). Body unchanged.
// M3 lane 16 r263 (H2M_FAST with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control 1291
// at 6238 B, frame 0x5cc, register-masked aligned 877). Retail's second projection copies the contact normal into a
// frame cell (+0xd0) beside the field_4c copy (+0x84) and subtracts from the copy's cells. Forms: a named copy of the
// normal used for the three subtractions 1512 (6335 B, masked 905); the copy taken ahead of the dot and used by it as
// well 1510 (6335 B, masked 882); the normaliser squaring its argument directly while the magnitude-only sites keep
// the copy 1449 (6150 B, frame 0x5b4, masked 819); that with the named normal copy 1331 (6223 B, frame 0x5c4, masked
// 884); the magnitude helper's squares summed i, j, k 1292 (masked 872). Body unchanged.
// M3 lane 5 r319 (H2M_FAST with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1291 at 6238 B, frame 0x5cc, aligned 1313, register-masked 877). A compile-only frame listing shows the magnitude
// helper's input copy homed once per expanded site (five 12-byte cells), about retail's missing 0x40. Forms: the
// object pointer defined ahead of the definition pointer 1291 (same code); the two velocity outputs declared ahead of
// the component 1291 (same code); the component fetched after the velocity call 1362; the magnitude helper reading
// its argument through a `vector3f const &` (no copy) 1647 (5996 B, frame 0x590, masked 821); that with the
// conditional-copy normalise through normalize_inline 1586 (6012 B, frame 0x590, masked 794); that with the first
// projection's normalise through normalize_inline 1647 (5996 B). Body unchanged.
// M3 lane 15 r221 (reduced-image screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1291 at 6238 B, aligned 1313). Reading on the listed no-copy form (1647, 5996 B): its first normaliser is retail's
// (the three differences stored to their homes, x87 squares from them); the 242 bytes it lacks are not at the
// magnitude sites: retail has three `imul` contact indexings, more `[reg + N]` contact reads where ours steps a
// pointer at `[reg - N]`, and one more `movaps`/`mov` copy per block. Forms: the magnitude helper reading through a
// `vector3f const &` with the normaliser making its own copy for it 1547 (6092 B); the no-copy form with the squares
// summed i, j, k 1647 (same code); the copy written member by member as an initialiser list 1596 (5996 B, the copy
// folds); the squares summed into a named `real` ahead of the root with the copy kept 1327 (6238 B, aligned 1303),
// without the copy 1647 (5996 B). Body unchanged.
// M3 lane 15 r222 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run; control
// 1291 at 6238 B). Diagnostic (not kept): 64 or 250 extra live `long` locals read ahead of the first loop leave the
// contact loop strength-reduced (one `imul` against retail's three), so no limit on tracked locals explains retail's
// memory-held counter. Forms: the query result row read as `local_36[local_38]` at each use (no row pointer) 1344;
// the contact's sliding-mode bit read at each use (no bool) 1379 (6268 B); the contact normal read through the
// contact at each use (no normal pointer) 1383; the duplicate scan with a `found` flag set at the match (match-only:
// a flag set inside a test) 1289, which gives retail's scan shape (the hit jumps straight past the append); the
// append test as `local_75 == local_33` 1354. Body unchanged.
// M3 lane 5 r322 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291
// at 6238 B, frame 0x5cc). Forms: the planar-velocity magnitude taken from `&local_58` itself in its arm 1327; the
// velocity pointer chosen inside one `if (use_planar_velocity)` that also takes the magnitude 1357 (6249 B); the
// tangent's dot written normal first 1291 (same code); the second projection's dot taken ahead of the `local_58` copy
// 1392 (6239 B); the first projection's dot read from the contact field ahead of the `local_56` copy 1339 (6265 B).
// Body unchanged.
// M3 lane GB r120 (31 untried compiled fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH, 0 caveats; control 1291 at 6238/6238 B, +0x2, frame 0x5cc, 1452/1455 insns, aligned 1364, masked
// 963, imul 0/3; body unchanged): final-loop layout breakthrough (`while` release loop scheduled ahead of the `local_86`
// search loop, matching retail's CFG): using two file-local inline impact-list count/element accessors in both the
// `local_79` and `local_87` loops paired with `if (local_85) { impact_set_contact_from_component(...); continue; }`
// ahead of the `while` release loop flips the final loop to retail's `while`-first order on every tested base -- on
// main 1416 (6263 B, 1457/1455, aligned 1292, masked 881 [-82]; without `if (local_85) ... continue` 1368; replacing
// the accessors with inline expressions 1430 / with direct return 1435, caching `local_80`/`local_81` in the inner
// loop 1388 or 1414, or late `local_81` with found-first `else` 1407 all revert to search-first). Other forms on main:
// `vector3f_add` with `&local_4` first at both velocity sums 1291 (same code); sharing one loop counter across the
// wheel and contact loops 1291 (aligned 1360); a file-local two-output vector decomposition helper at the closing
// steering projection 1354 (6249 B) and at all four projection sites 1384 (6198 B, masked 941). On the held real-forms
// `imul=3/3` base (shared helpers replacing `function_206093..206096`, `contact` pointer, `use_planar_velocity` ahead
// of three `field_82` ternaries, early kinetic `sqrt`, in-place normal copy, direct return; 1438 at 6186 B, frame
// 0x590, masked 551; without typed point / `steer_weight` 1578 at frame 0x598, with the two-output decomposition helper
// at all four sites 1679 at frame 0x588, with the two impact-list accessors 1511, with shared loop counter 1593):
// adding the `while`-first impact-list accessors gives 1398 (-40 on that base, 6209 B, 1456/1455, frame 0x590, masked
// 512, `imul=3/3`, `0x227990`/`0x2294a0` at retail's exact rows 1331/1365); with `vector3f_scale`+`vector3f_add` on
// `local_60`, `(real)sqrt` static friction and `&shape_key` 1363 (6145 B, frame 0x598, aligned 1012, masked 493,
// `while`-first); adding `normalize3d(&local_48) == g_45dbd8`, early `local_48`, a `found` flag on the duplicate scan
// and direct `local_56` without the initial copy reaches masked 432 at 1439 (6193 B, frame 0x590, aligned 1005,
// `imul=3/3`, `while`-first). Search-first variants on the `1438` base (inline accessors 1386, inner `local_80` 1437 /
// 1396, clean `if/else` + late `sqrt` 1507 at `imul=0`, duplicate `found` flag 1387 at 6238 B, shared loop counter
// 1418, `local_50` first + `havok_component_rigid_body_get` 1418, combined 1437, `local_60` scale+add 1405, direct
// `local_56` 1445, `normalize3d(&local_48)` 1408, + early `local_48`/`found` 1428) stay search-first. Body unchanged.
// M3 lane 5 r323 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, MATCH each run; control 1291
// at 6238 B, frame 0x5cc). Frame reading: every address above +0x128 (the dedup list, the impact record, the query
// results) sits exactly 0x40 above retail's, so the extra bytes are all in the small homes. The back end keeps every
// aggregate here in its own home (none shares, even across the two loops), and the five inlined magnitude copies take
// 12 bytes each, 60 of the 64; retail's magnitude rows read the vector's own home (`fld [v+8]; fmul [v+8]`, k, j, i),
// so its helper has no copy, and one 4-byte cell is still to find. Forms: both arrays declared at the function's top
// 1409; both arrays declared after the two velocity outputs 1457 (6249 B); the query results declared ahead of the
// dedup list 1291 (same code); the magnitude copy declared and then assigned 1291 (same code); the ray record and its
// test in a block of their own 1292 (each frame 0x5cc). Body unchanged.
// M3 lane GD r65 (20 compiled untried fast trials across 2 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH, 0 caveats; control 1291 at 6238/6238 B, +0x2, frame 0x5cc, 1452/1455 insns, aligned 1455, masked
// 858, imul 0/3; body unchanged): standalone on main: paired `function_2079f0(..., false)` and `function_2079f0(...,
// true)` in both inactive contact arms 1722 (6534 B, frame 0x5c4, imul 3/3); moving-surface subtraction through
// `vector3d_from_points3d` 1356 (6238 B, masked 824); `havok_component_rigid_body_get` at both sites with
// `havok_component_rigid_body_linear_velocity_change` 1354 (6238 B); `vector3f_add_scaled` on `local_56` and `local_58`
// 1294 (6238 B) and on `local_56` alone 1368 (6217 B); existing `s_impact_object_view` lookup 1291 (same code). On the
// pure real-forms base (shared helpers replacing `function_206093..206096`, `if/else` for `field_82`, late kinetic root,
// zero match-only parts) adding paired `function_2079f0(..., true)` still keeps strength reduction (`imul 0/3`): 1462
// (6140 B, frame 0x598, masked 535; without 2-use steering weight 1457; with two file-local inline impact-list
// count/element accessors 1499; with a file-local two-output vector decomposition helper at all four sites 1450 at frame
// 0x5c8). On the held `1266` real-forms base (`use_planar_velocity` before three `field_82` ternaries, early kinetic
// root, frame 0x590, `imul 3/3`), combining paired `function_2079f0(..., true)` with two plain-inline impact-list
// count/element accessors reading `local_3->unknown20` directly plus `if (local_85) { ...; continue; }` ahead of the
// release loop reproduces all four retail hallmarks simultaneously (`imul 3/3`, both non-loop 16-byte pads after
// `function_2079f0`, `while`-first release loop ahead of the search loop with calls at rows 1333/1367/1422 vs retail
// 1331/1365/1426, frame 0x590): 1385 (6240/6238 B, 1454/1455 insns, aligned 830, masked 364, held as a patch); adding
// direct `local_56`, early speed limit before `getMass()`, early `local_48` and `local_19.field_c` before `field_0`
// reaches masked 313 (1451, 6192 B, aligned 799, `imul 3/3`, both pads, `while`-first, held as a patch). Force-inline
// accessors caching `local_80` keep `impact_set_contact_from_component` ahead of release: with paired `function_2079f0`
// 1364 (without `scale_vector_by_double` 1339 at 6242 B with both pads; without accessors 1380/1361; + early speed
// limit/`local_48`/`local_19.field_c` 1359 at 6238 B, masked 443; + direct `local_56` and `havok_component_rigid_body_get`
// 1415 at masked 424; + `havok_component_rigid_body_get` alone 1364; + the four-site decomposition helper 1445 at frame
// 0x5c0). Body unchanged at 1291.
// M3 lane GD r67 (30 compiled untried fast trials + 1 repro across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0,
// 0x207ab0 and 0x2277b0 all MATCH throughout, 0 caveats; control 1291 at 6238/6238 B, +0x2, frame 0x5cc, 1452/1455
// insns, imul 0/3, wf 0; body unchanged): standalone on main: `local_20` inside `if (local_7[0x81])` 1426 (6249 B),
// `havok_object_get` + `component_time_step()` 1359 (6249 B, masked 843), dropping `local_51` for
// `havok_component_rigid_body_get` 1291 (same code), `local_25` as `if/else` with `local_98` inside `||` 1446 (6281 B,
// masked 829), `vector3f_add_scaled` in the `local_41` arm 1380 (6249 B), dropping `local_46` 1383 (6238 B); pure
// real-forms rebuild (`if/else` `field_82`, late kinetic root, no one-caller helpers, paired `function_2079f0`,
// `havok_object_get`, `component_time_step()`, direct `local_56`, no `local_51`, `local_25` `if/else`) 1542 (6140 B,
// frame 0x598, imul 0/3). On the held `wf=1` + `imul=3/3` + paired `function_2079f0` base (plain-inline impact-list
// count/element accessors using `if (index == NONE) return 0;` give `wf=1` on every variant): dropping `local_51` +
// early speed limit 1407 (frame 0x590, masked 371), + direct `local_56` + early `local_48` + `local_19.field_c` first +
// `local_20` in `if` 1388 (6238 B, masked 372), with file-local inline rigid-body checks 1404, + `local_25` `if/else` +
// `vector3f_add_scaled` `local_41` + `bool result` epilogue 1393 (same with `if (local_84[0xe])` `if/else`, without
// steering weight 1395), + `havok_object_get`/`component_time_step()`/free velocity change 1418 (masked 368). Frame
// breakthrough: inline `normal_copy` without writeback keeps frame 0x590 with `local_49` spilled (1375 at 6238 B; +
// `local_25` `if/else` 1408; + `havok_object_get`/`component_time_step()`/free velocity change 1359; copy before dot
// 1375; `vector3f_add_scaled` 1427; dropping `local_45` 1402; dropping `local_46` 1302 at 6260 B, aligned 936, masked
// 347, `imul=3/3`, `wf=1`, held as a patch), whereas dropping `normal_copy` or using `vector3f_scale` without copying
// flips `local_49` into `ESI` (26 consecutive retail instructions exact) at frame 0x580 (1408/1429/1406, masked 363),
// and wrapping the `local_58` projection in a file-local inline plane-projection helper (taking the normal by value or
// copying `*local_46` inside it) keeps `local_49` in `ESI`, `imul=3/3`, `wf=1`, both pads AND puts `local_3` and all
// ten large aggregates in retail's exact stack order at frame 0x588 (-4 B vs retail 0x58c, 16 vs 17 scalar cells below
// `local_4`): 1392/1390/1405 (6217 B), dropping `local_46` 1382/1370 (6238 B), + `local_25` `if/else` and `bool result`
// 1440 (held as a patch). Body unchanged at 1291.
// M3 lane GD r69 (21 compiled untried fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH throughout, 0 caveats; control 1291 at 6238/6238 B, +0x2, frame 0x5cc, imul 0/3, wf 0; body
// unchanged): standalone on main: existing `rigid_body_keyframed` + `rigid_body_mass_get` methods on `local_49` 1406
// (6185 B; + direct `return` 1397 at 6194 B); direct `return` alone 1295 (6242 B); `use_planar_velocity` + three
// `field_82` ternaries in `62/64/63` order + `if/else` `local_65` 1686 (6518 B, frame 0x5c4, imul 3/3); `basis_dot_xzy`
// on HEAD 1454 (6281 B); a file-local inline plane-projection helper copying `*local_46` on HEAD 1473 (6303 B, frame
// 0x5dc); a file-local inline two-output decomposition helper at the closing projection 1310 (6217 B); a file-local
// inline unique-handle append helper for the duplicate scan 1289 (6238 B, -2 under keep bar); pure real-forms combo on
// HEAD (`basis_dot_xzy` + closing decomposition + unique-handle append) 1367 (6249 B). On a pure real-forms rebuild with
// `if/else` `field_82`, paired `function_2079f0(..., true)`, `rigid_body_keyframed`/`rigid_body_mass_get`, plain-inline
// impact-list accessors (`wf=1` throughout, `imul=0/3` without the three `field_82` ternaries, frame 0x5a0): base with
// plane-projection helper 1480 (6167 B), keeping `local_46` 1507, direct `local_56` 1530, closing decomposition helper
// 1459 (-21 on that base, 6167 B; + direct `local_56` 1526), ray direction before origin 1480, late speed limit 1464,
// float static-friction scale 1495, without plane-projection helper 1575 (6071 B, frame 0x590), without `contact`
// pointer 1441 (6183 B), `havok_object_get` + `component_time_step()` 1485, shared loop index 1484. Body unchanged at
// 1291.
// AC721, unchanged. List admission by missing-handle break, nullable list, combined bound or handle-only loop
// guard 1363/1376/1395/1355. Coefficient choice at the root or inside the weighted product 1346/1367, direct
// choices at all uses or with a shared mode 1346/1387, choose by speed from the three limits or from the fields
// 1327/1647, one root for both branches 1429.
// With shared vector routines, direct axis projection, separate friction choices, early kinetic root and inline
// list operations, tangent starting from the normal 1454, scaled normal in the output 1468, copied normal for
// dot and scale 1432, separate scaled normal 1467, both inputs copied with vector3f_add_scaled 1413, component
// differences via vector3f_assign 1435. All give three index multiplies and release before search.
// On the 1413/1432 projections, real static root or nested sqrt with scale_vector_by_double 1413/1432 and
// 1388/1426, with vector3f_scale 1441/1440 and 1432/1441. The two-input copy with real scale restores 0x58c,
// linear +0xb4, angular +0xc0 and component +0xcc. First difference +0x62, settings and object saves.
// On the latter 1432, a list getter with a count accessor or direct bounds 1432/1389, keeping handle and
// record with direct or accessor count 1449/1452, record count for the search 1473, nullable getter 1401.
// On the original body with function_206096 or vector3f_scale, both friction roots in the scale arguments
// 1356/1356, normalize in the friction output 1372/1443, select the factor and scale once 1371/1339.
// M3 lane GA r132 (19 untried compiled fast trials across 2 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH throughout, 0 caveats; control 1291 at 6238/6238 B, +0x2, frame 0x5cc, imul 0/3; body unchanged).
// Standalone on main (10 trials): early speed-change limit ahead of `getMass()` 1313 (6238 B, masked 504), named
// mass bounds before `PIN` 1331 (6249 B), both 1316 (masked 502), 2-use wheel steering-weight local 1375 (6238 B,
// 1455/1455), `scale_vector_by_double` static friction 1410 (6281 B, frame 0x5d0), `impact_data_set` 1356 (6238 B),
// in-place `field_4c` 1409 (6223 B, frame 0x5c4, masked 440), single `if/else` planar-velocity length and pointer
// selection 1327 (6238 B), scaled `normal_part` copy in the second projection 1489 (6319 B, frame 0x5dc), outer `for`
// impact-list count reading `local_3->unknown20` directly 1354 (6238 B). On the held plane-projection helper base
// (`imul=3/3`, both `function_2079f0` pads, `while`-first impact loop, `local_49` in ESI, frame 0x588): base 1447
// (6189 B, aligned 568, masked 319), + early speed-change limit and mass bounds 1393 (6205 B), + single `if/else`
// planar-velocity selection 1443 (6189 B), + closing two-output decomposition helper 1443 (masked 317), combined with
// `vector3f_scale` inside the plane-projection helper 1398 (6189 B), with clean `if/else` `field_82` and late kinetic
// root 1548 (6067 B, frame 0x590, reverts to `imul=0/3`); dropping `local_46` hits exact 6238/6238 B at 1402 (frame
// 0x588, `imul=3/3`, aligned 580, masked 300; same 1402 with float wave tree; + dropping `local_51` 1390 at 6238 B,
// masked 308): every aggregate from `local_4` through `local_36[16]` sits in retail's exact stack order exactly 4 B
// below retail's 0x58c frame because `local_31` shares a lower slot instead of keeping its own cell beside `local_47`
// and `local_67`. Body unchanged at 1291.
// M3 lane GA r135 (21 compiled untried fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 all MATCH throughout, 0 caveats; control 1291 at 6238/6238 B, +0x2, frame 0x5cc, imul 0/3; body unchanged).
// Standalone on clean HEAD (6 trials): typed 0xa8 point array alone 1334 (`6238 B, mk=894`), `contact` pointer alone
// 1438 (`6201 B, fr=0x5c8, mk=784`), declaring `local_2` (object) and `local_3` (component) ahead of `local_1`
// (settings) 1291 (`6238 B, al=1451, mk=859`: flips the prologue save order to retail's `esi`-before-`ebp`),
// `scale_vector_by_double` static friction with `local_31++` ahead and `rate` before `cdef+8` 1350 (`6249 B`), positive
// `if (local_85)` impact cleanup first 1394 (`6243 B`), and early kinetic `sqrt` before `function_206094` 1394 (`6238
// B, fr=0x5d0, al=1166`). On a shared-helpers rebuild (deleting `function_206093..206096` for existing `length_sq3f`,
// `normalize3d` + `g_45dbd8`, `vector3f_add`, `vector3f_scale`, `vector3f_add_scaled`, `cross3f_staged` x4,
// `impact_data_set`, typed point array, `contact` pointer, `use_planar_velocity` ahead of three `field_82` ternaries,
// early kinetic `sqrt`, direct `return` and plain-inline impact-list accessors; 15 trials, `imul=3/3` unless noted):
// separate velocity+normal copy `local_58` base 1472 (`6141 B, fr=0x5a0, mk=600`), + `local_2`/`local_3` before
// `local_1` 1471 (`al=967`, flips prologue to `esi`-before-`ebp`, + real `vector3f_scale` static 1523 at `fr=0x59c`, +
// `basis_dot_xzy` 1448 at `6157 B, mk=596`, + single `if/else` planar selection + positive impact + `local_31++` first
// 1504 at `al=923, mk=568`, dropping `contact` ptr 1542 at `6397 B`); in-place `local_58` + copied normal with
// `vector3f_add_scaled` and `if (local_84[0xe])` wrapping (`fr=0x590`): real static `esi`-before-`ebp` 1503 (`6106 B,
// al=898, mk=479`; `ebp`-before-`esi` 1503 at `al=900`; `continue` style 1504; `scale_vector_by_double` 1522; closing
// two-output decomposition helper 1537; `rigid_body_keyframed`/`rigid_body_mass_get` 1723 at `fr=0x598, imul=0/3`);
// dropping the local shape-key variable (`fr=0x588, esi`-before-`ebp`): direct `local_72` fields with real static 1488
// (`6146 B, mk=467`), with `scale_vector_by_double` 1462 (`6166 B`), and `impact_data_set(..., NULL)` with real static
// 1486 (`6146 B, al=910, mk=464`). Body unchanged at 1291.
// M3 lane 8 r316 (H2M_FAST with 0x2056e0, 0x207ab0 and 0x2079f0, MATCH each run; control 1291 at 6238 B, frame
// 0x5cc; a frame listing shows the five inlined magnitude-input copies as five separate 12-byte cells). Forms: the
// final impact walk's inner bound read from the outer count local 1313 (6217 B); the three contact counters given
// descriptive names 1291, the impact index array and query results renamed 1291, the two object velocities renamed
// 1291 (all the same code: names do not move these homes); the wheel count read once into a local used for the loop
// bound and the phase divisor 1421 (6249 B). Body unchanged.
// M3 lane GB r138 (16 valid untried compiled fast trials across 2 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0
// and 0x2277b0 all MATCH throughout, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): standalone
// on HEAD (8 trials): `local_19` ray direction scaled ahead of origin copy 1285 (`6238 B`, -6 under keep bar and
// statement order, NOT kept); `local_48 = *g_4687b0` at top of compression guard and normal-first wheel `dot3f` both tie
// 1291 (same code); float products in closing powered-friction magnitude 1327 (`6238 B`); nested tilt-ramp `else` for
// `local_98` 1378 (`6249 B`); split `(k + 1) * 0.5f` push step 1381 (`6265 B`); `cross3f_staged` in wheel loop 1417
// (`6217 B`); inline `normal_copy` in `local_58` 1512 (`6335 B, fr=0x5dc`). On the `esi`-before-`ebp` + shared-helpers
// base (`local_2`/`local_3` ahead of `local_1`, `vector3f_add`/`vector3f_scale`/`vector3f_add_scaled`, file-local inline
// magnitude and normalizer without a vector copy, direct `local_56`, two-input copy `local_58`, `use_planar_velocity`
// ahead of three `field_82` ternaries, early kinetic `sqrt`, paired `function_2079f0(..., true)`, plain-inline
// impact-list count/element accessors; 8 trials, `imul=3/3`, `esi`-before-`ebp` throughout): base 1482 (`6316 B,
// fr=0x598`), renaming the three 12-byte friction vectors identical 1482 (`6316 B`: order is not name-driven), + float
// closing magnitude + ray direction first + wheel `cross3f_staged` 1474 (`6313 B`), in-place `field_4c` 1519 (`6356 B,
// fr=0x590`), + `local_48` top + ray direction first + direct `return` 1520 (`6354 B`), + `local_48` top + in-place
// scaled `normal_copy` 1546 (`6396 B`; + `scale_vector_by_double` static 1538; + `vector3f_add_scaled` `local_56` +
// direct `return` + renamed vectors 1559). Body unchanged at 1291.
// M3 F601. Frame 0x5cc, component and velocity homes and stepped contact pointers still differ. Gravity field,
// contact matrix, Boolean states, shared support prefix, typed material row and bit_vector_test all 1291.
// physics_gravity_get 1359, with component_time_step 1343. real_pin on mass 1331, steering 1388, dead zones 1369,
// both wheel limits or both plus mass 1384. Five g_45dbd8 tests 1362. Common rolling subtraction 1364, with
// vector3f_scale 1465, separate scales 1401. Closing square via basis_dot_xzy 1328 or length_sq3f 1327, both
// load products via basis_dot_xzy 1308, with vector3f_scale 1448.
// Shared vector math, actual ray, in-place contact velocity, two copied projection inputs, impact_data_set and
// typed impact list with both load products 1680, square only 1678. On both products, mode before three choices
// 1590 (three index multiplies), plus early kinetic root 1564. From there real_pin on mass 1574 or a copied
// vector3f_add_scaled tangent 1579 (both 0x58c and retail velocity homes, first difference +0x62 at the pointer
// saves, 6051 B). Direct tangent 1618, vector3f_assign for velocity differences 1529.
// Mass clamp with the original coefficient branch and late root 1677, separate choices in original order 1587.
// Both steering clamps with mass on the early-root form 1574. Body unchanged at 1291.
// AC736 still differs at +0x2, frame 0x5cc vs 0x58c. physics_gravity_get 1359. Named gravity field, s_tag_array blocks,
// common marker rows, contact matrix, shared motion prefix, s_component_impact_view and object_header_get
// with the impact object record each 1291. bool at +0x82, both mode flags or all five contact flags 1291 each.
// particle_direction_squared_2b with input copy 1386, without 1547 (frame 0x590), just the normalizers 1449,
// free projection / slip / alternate speed 1387/1381/1402, all three 1503. scale_particle_vector_2b in the
// normalizers 1291, with five direct lengths 1547. Closing square via particle_vector_squared_2b 1433,
// via basis_dot_xzy 1328, both projection and square 1308. Sign test still shares two products.
// Copied normal scaled in place gives six integer stores before the drive test, 1489. vector3f_scale plus
// scaled_difference3f on that projection 1511, on the forward axis 1465. Unit-scale differences for surface,
// slip, point arm and contact arm 1396/1356/1391/1379. Copied normal with five direct lengths 1460,
// also storing velocity in the contact 1513. Both keep the six stores but miss the velocity offsets.
// Speed limit separate from the coefficient pair 1323, at comparison 1321, there with independent coefficient
// tests 1327 (1327 with bool fields). Vector choice per friction arm 1503. Body unchanged.
// M3 lane 15 r227 (reduced-image screens with 0x2056e0, 0x2078f0, 0x2079f0 and 0x207ab0, MATCH each run; control 1291 at 6238 B,
// frame 0x5cc). Ours uses 16 more 4-byte stack cells than retail below the impact array (0x40, the frame gap); retail's
// magnitude reads its input in place at every site (the planar pick's root loads the projection's own cells). The
// magnitude helper without its input copy re-measured 1596 (5996 B, frame 0x590, 37 fewer instructions, the missing code
// spread over the contact loop's blocks). Forms: the ray length named once and used for the scale and the hit fraction
// 1358 (6238 B); the second threshold difference as the negated first 1412 (6249 B); the contact definition's bit 1 as
// a mask test 1291 (same code); the tangent projection's dot reusing the earlier normal dot 1408 (6185 B: retail
// recomputes it); the stored length and its local in one chained assignment 1291 (same code). Body unchanged.
// M3 lane GA r147 (11 valid untried compiled fast trials with all 5 matched peers 0x2056e0, 0x2078f0, 0x2079f0,
// 0x207ab0 and 0x2277b0 MATCH throughout, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc, imul=0, al=1519,
// mk=865; body unchanged): `bool found` in the duplicate-handle scan 1289 (`6238 B, mk=861`, -2 under keep bar);
// replacing `function_206095` with existing `vector3f_add` everywhere and `local_56`-first rolling-friction `dot3f`
// calls both tie 1291 (`6238 B`); computing `local_81` after the `local_79 >= local_82` break 1305 (`6254 B, mk=841`);
// existing `normalize3d(&local_48)` 1327 (`6238 B`); `(g * depth / len - damp * dot) * mass` order for `field_88` 1338
// (`6238 B`); `&local_0->field_b10[local_38].field_4c` pointer local 1344 (`6238 B`); closing powered friction without
// `local_76` and with `dot3f(&local_42, ...)` 1416 (`6297 B, mk=829`); a file-local inline raycast helper inside
// `if (local_7[0x81])` 1426 (`6249 B`); `contact` pointer declared ahead of `if (!contact->field_b3)` 1438 (`6201 B,
// fr=0x5c8, mk=788`); in-place magnitude (no input copy) only at the three non-normalizer sites 1472 (`6108 B,
// fr=0x5a8, mk=788`). Body unchanged at 1291.
// M3 lane GD r90 (22 valid untried compiled fast trials across 3 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0
// and 0x2277b0 all MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc, 1452/1455 insns, imul=0,
// wf=0; body unchanged): standalone on HEAD (10 trials): existing s_vehicle_ray + s_unknown_1eb550 headers and early
// s_impact_data ahead of normalize_inline + `/ 16.0f` mass bound both tie 1291 (same code); inline abs inside `||`
// keeping ternaries 1292 (6238 B); defining s_vehicle_physics_state directly without local_0 cast 1327 (6238 B);
// gravity/length stiffness local 1339 (6238 B); inline abs + `<=`/`>=` tilt-ramp arms 1362 (6238 B); wheel force
// through vector3f_add_scaled 1369 (6238 B); split wheel sign square + push-down step 1390 (6249 B); typed impact-list
// lookup without local_81 1405 (6252 B); dropping local_20 1420 (6249 B). On a shared-helpers rebuild with plain-inline
// impact-list count/element accessors (`wf=1` without any extra function_2079f0 calls), both-inputs-copied local_58
// (`normal_copy` at retail [esp+0xd0]) and real vector3f_scale static friction (held as a patch; uses match-only
// use_planar_velocity ahead of three field_82 ternaries and early kinetic sqrt): with direct local_56, normalize3d,
// component-subtract local_58, no local_46 and local_1 first hits 1321 at exact 6238/6238 B, exact fr=0x58c, +0x11,
// 1453/1455 insns, imul=3/3, wf=1 (local_3/+0xcc, local_5/+0xc0, local_4/+0xb4, local_55/+0x110, local_35/+0x15c and
// the epilogue all at retail offsets; keeping local_46 gives fr=0x590 at 1361 / 1429 with copied local_56;
// scale_vector_by_double + vector3f_add_scaled 1383 at fr=0x590; esi-before-ebp + vector3f_add_scaled 1375 at exact
// 6238 B / fr=0x58c, + inline mass clamp/tilt/wheel add_scaled/early s_impact_data 1394 at 6248 B / fr=0x58c); file-local
// plane-projection helper 1377 (6197 B, fr=0x588, + inline mass clamp 1426). Pure real-forms variants on that base
// (no match-only forms): original-order field_82 choices + late kinetic sqrt 1380 (6224 B, fr=0x590, imul=3/3, wf=1)
// and 1443 (6176 B, fr=0x590); HEAD if/else + late kinetic sqrt 1505 / 1558 (fr=0x598/0x594, imul=0, wf=1). Body unchanged.
// M3 lane GA r151 (11 untried compiled fast trials with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 all MATCH
// every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): wheel oscillation commuted
// operands, `local_18 + local_17` ray length order, and nested `if (local_7[0x81]) { if (local_20 != NONE) ... }` all
// tie 1291 (same code); `long sign` local in `local_13` 1297 (`6238 B`); `local_71` without outer unary negation 1356
// (`6238 B`); 2-use `is_sliding` bool across both `function_2078f0` calls 1357 (`6238 B, fr=0x5d0`); `if`-clamped
// push-down `local_54` 1361 (`6249 B`); direct `*(short *)(local_81 + 2)` inner `local_87` bound 1363 (`6249 B`);
// `slope` local ahead of `PIN` for `local_67` 1372 (`6185 B`); inverted `>=` `local_25` ternaries keeping
// `local_97`/`local_98` 1376 (`6249 B`); `(local_21->unknown04 & 0x20)` mask replacing `TEST_FIELD_BIT(local_21->flag5)`
// 1415 (`6265 B`). Body unchanged at 1291.
// M3 lane 16 r273 (about 420 fast trials of a rewrite from retail's block order, with 0x2056e0, 0x2078f0, 0x2079f0 and
// 0x207ab0 MATCH every run; control 1291 at 6238 B, 1313 rows differing once lined up, 877 with registers and stack
// offsets masked). The rewrite: a typed wheel-point record, named locals, the existing vector helpers and
// impact_data_set, the ray test, ramp and index collection in place. Forms, score (bytes, frame, masked rows): that
// rewrite with the throttle square and the push factor in extra parentheses 1124 (6256 B, 0x590, 306); the same without
// either pair 1372 (6272 B, 304), without one 1397 / 1370, so the gain comes from the parentheses' node count and is not
// kept; plus the impact list read in the impact loop's condition and reused for the inner bound, both slip arms
// sharing one rolling vector, the material getters returning by value and the impact record written field by field
// 1251 (6254 B, 0x58c, 263; 1309 without the parentheses); the same through impact_data_set 1442 (6283 B, 0x590, 252).
// Causes found: (1) the frame: the record set through impact_data_set adds nine register candidates to its block, so
// the contact definition (priority 250 after its split) takes ESI ahead of the pushed component (242) and the frame is
// 0x590; written field by field it keeps 0x58c. (2) The sum order: retail's function numbers about 185 more symbols
// ahead of `forward` than ours (more inlined helper layers), so the later vector members wrap past 2048 and rank low;
// that puts the forward, planar and rolling sums in k, j, i order; 184 padding locals (diagnostic only) give that order
// and 118 masked rows (1387, 6238 B), with the ray normal's members then wrapped too (they must stay unwrapped).
// (3) 0x207ab0's real parameter order is (state, index, result) and it matches either way; on this body that order
// changes nothing (1291), on the rewrite it lines up the call. On the padded form: the shared rolling vector 1307 (406
// aligned) against a separate drive vector 1338 (525); a one-use rolling-speed local, the material lookup before the
// slide direction and the impact record declared ahead of the excess help there but are match-only; each declaration
// order of the three counters and the moving-surface flag 1222 to 1387; the flag as a long 1380; separate counters for
// the two loops 1338 (fewer rows at the second loop's head and at the end); radius and length scaled in place 1284 on
// the field-by-field record. Body unchanged at 1291.
// M3 lane GC r97 (12 untried compiled fast trials with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 all MATCH
// every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc, imul=0, wf=0; body unchanged): on HEAD, exact
// retail friction multiply orders (`cdef+8 * field_88 * local_68 * local_67` and `rate * local_69 * cdef+8 * field_88
// * local_67`) and rate-first wheel oscillation both tie 1291 (`6238 B`); `(*g_51e9c4 * (field_84 / len) - local_47 *
// damp) * mass` 1338 (`6238 B`); `/ 16.0f` and unary-negated push-down velocity 1353 (`6238 B`); all four arithmetic
// orders combined 1366 (`6249 B`); a file-local inline two-output vector decomposition helper with float magnitude and
// `dot3f(&local_42, local_76)` in closing powered friction 1395 (`6249 B`); a typed impact view with inline active,
// kind, by-value material and ref-count methods plus plain-inline list accessors and `if (found) { ...; continue; }`
// ahead of release 1416 (`6263 B, wf=1`); all six combined 1458 (`6295 B, wf=1`). On a rebuilt `fr=0x58c, imul=3, wf=1`
// shared-helpers base (in-place magnitude, `contact` pointer, in-place `field_4c`, both-inputs-copied `local_58`,
// `use_planar_velocity` before three `field_82` ternaries, early kinetic `sqrt`, field-by-field `local_72`, direct
// `return`, plain-inline list accessors; `+0x62, 6133 B`, matching prologue and `local_3`/`local_4`/`local_5` stack
// homes verbatim): base 1496, + all four arithmetic orders 1496, + typed impact methods 1495, + all plus closing
// decomposition 1497 (`6133 B` each). Body unchanged at 1291.
// M3 lane GD r100 (12 untried compiled fast trials with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 all MATCH
// every run; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): on HEAD (0 caveats unless noted),
// `c_type_47f957::operator==` (direct or constructor-wrapped) in the impact loop, existing `function_146650()` in wheel
// oscillation, a file-local inline 16.0f mass-ratio getter (`field_6c / r` and `field_6c * r`), a file-local inline
// tag-block element accessor at both loops, and a file-local inline float absolute-value helper at all four sites all
// tie 1291 (`6238 B`, same code); free `havok_component_rigid_body_keyframed` + `havok_component_rigid_body_mass_get`
// (dropping outer `MAX`) 1406 (`6185 B`, out of line); `function_146650()` + `physics_gravity_get()` +
// `component_time_step()` 1343 (`6265 B`); full helper-layer stack on HEAD 1472 (`6185 B`). On the rebuilt exact-
// `fr=0x58c` (`+0x62`) shared-helpers base: `c_type_47f957` constructor `operator==` 1379 (`6216 B`, 0 caveats); full
// helper-layer stack 1561 (`6104 B`, keyframed/mass out of line); + paired `function_2079f0(..., true)` +
// `scale_vector_by_double` static friction + `c_type_47f957` `operator==` 1582 (`6085 B`). Body unchanged at 1291.
// M3 lane 5 r329 (6 fast trials with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 MATCH every run; control
// 1291 at 6238/6238 B, +0x2, fr=0x5cc): the field_70 update as one `+=` with a signed ternary 1356; `-a * b` for the
// steering term 1365 (6249 B); the wheel radius/length products with the field first and the push-down cap's `MAX`
// operands swapped both tie 1291 (same code); the outer impact count read through the element pointer 1311 (6218 B);
// the dead-zone ternary with the `<= 0` arm first 1316. Retail's duplicate scan jumps straight past the append when it
// finds the handle (ours breaks and re-tests the index). Body unchanged at 1291.
// M3 lane 16 r277 (reduced-image screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run;
// control 1291 at 6238/6238 B, +0x2, frame 0x5cc). Frame reading from the slot packer: only 1- and 4-byte cells share
// slots; every aggregate keeps its own, so the five inlined magnitude copies take five 12-byte slots and the impact record
// and the hit list (64 and 128 bytes) never share, the hit list being live across the whole contact pass. Forms: the hit
// list declared after the query call 1291; the magnitude helper's copy declared const 1291; the result flag declared
// ahead of the three counters, each counter on its own line 1292; the query buffer declared ahead of the hit list 1291;
// the impact record declared at the top of the contact pass body 1364 (6249 B). Body unchanged.
// M3 lane GA r166 (12 untried compiled fast trials with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 MATCH
// every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): existing `object_get` for the
// owner object lookup, a file-local inline sign helper for the steering sign, and `0.9f *` ahead of the friction terms
// all tie 1291 (`6238 B`, same code); declaring `use_planar_velocity` ahead of the `field_82` branch 1327 (`6249 B`);
// squaring inside the push-down `MIN` argument 1329 (`6238 B`); static-friction `<=` arm first 1340 (`6238 B`);
// `*(long *)(local_1 + 0x44) > 0` in the epilogue and by-value `c_type_47f957` member getters on a typed impact view
// both 1356 (`6238 B`); reversed wobble-scale multiplication 1365 (`6249 B`); `rate * game_time` ahead of the wobble
// phase factor 1387 (`6238 B`); a file-local handle-list struct with an early-return append method 1416 (`6217 B`);
// existing `normalize_inline` at the two `function_206094` sites 1422 (`6134 B, fr=0x5b4`, dropping 0x18 of copy slots).
// Body unchanged at 1291.
// M3 lane GA r169 (19 untried compiled fast trials across 2 batches with 0x2056e0, 0x2078f0, 0x2079f0 and 0x207ab0
// all MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): existing
// `vector3d_from_points3d` on the unpowered slip difference drops 1291 -> 1288 (`6238 B, al=1432, mk=860`, -3 under
// keep bar, NOT kept; same 1288 with existing `vector3f_scale` on both friction arms; 1290 at `al=1430, mk=858`
// combined with `bool found` in the duplicate-handle scan); `vector3f_scale` on both friction arms alone ties 1291
// (`6238 B, mk=858`); inline abs without `local_95`/`local_96` 1292 (`6238 B`); `vector3f_add_scaled` on both plane
// projections 1294 (`6238 B`); direct `return` without `bool result` 1295 (`6242 B`); `scale_vector_by_double` on
// both friction arms 1300 (`6249 B, fr=0x5d0`) and on static friction alone 1336 (`6238 B`); `vector3f_add_scaled`
// impact offset + outer `(dword)local_33 < 32` duplicate-scan guard 1304 (`6249 B`); `vector3d_from_points3d` on
// moving-surface velocity 1356 (`6238 B, al=1315`; with unpowered slip 1357 at `al=1293`); `basis_dot_xzy` +
// `dot3f_kij` in closing powered friction 1366 (`6249 B`); `point_offset_along_vector` on wheel force 1369 (`6238 B`);
// `vector3f_add_scaled` on powered slip 1380 (`6249 B`); `field_8c`-first wheel steering + 3-way sign order 1389
// (`6249 B`); direct `field_4c` `cross3f_staged` without `contact_velocity` 1409 (`6223 B, fr=0x5c4, mk=732`);
// `dot3f_kij` on wheel damping dot 1415 (`6265 B`). Body unchanged at 1291.
// M3 lane GB r175 (13 untried compiled fast trials across 2 batches with all 5 matched peers 0x2056e0, 0x2078f0,
// 0x2079f0, 0x207ab0 and 0x2277b0 MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc, 1452/1455
// insns; body unchanged): `goto` straight past append in the duplicate-handle scan 1289 (`6238 B, 1451/1455 insns`, -2
// under keep bar and match-only); `local_0->field_6c` on the right of `field_88`, sign ternary before
// `function_206093(&local_61)` in `field_8c`, and rhs-first `arg_1 + arg_0` inside `function_206095` all tie 1291
// (`6238 B`, same code); `cross3f` at all four cross sites 1305 (`6249 B`); three `field_82` ternaries in `62/64/63`
// order keeping `use_planar_velocity` after 1328 (`6249 B`); clearing `local_74 = NONE; break;` in the duplicate-handle
// scan 1347 (`6217 B`); `point_offset_along_vector` directly into `&local_72.position` (dropping `local_100`) 1349
// (`6217 B, fr=0x5c0`); `function_206093(&local_78)` in closing powered friction 1370 (`6281 B, fr=0x5d8`); reading
// `local_3->unknown20` directly in the inner `local_87` impact loop 1409 (`6279 B`); existing `vector3f_scale` at the
// five non-friction scale sites or at only `local_19.field_c`, `field_94` and `local_55` 1414 each (`6217 B, fr=0x5c8`);
// direct in-place wheel-force add dropping `local_30` 1415 (`6265 B, 1455/1455 insns`). Body unchanged at 1291.
// M3 lane 16 r285 (fast screens with the 5 matched peers 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH
// each run; control 1291 at 6238/6238 B, fr=0x5cc): `function_206093` reading the components through its argument
// with no `magnitude_input` copy 1596 (5996 B, fr=0x590 against retail 0x58c); the same helper with three scalar
// component locals 1596 (same code); the `local_56` plane projection into an unset vector whose components read
// `field_4` directly (dot taken on `field_4`) 1424 (6214 B); that projection plus the copy-free helper 1565 (5996 B);
// the projection plus the same form for `local_58` from `field_4c` 1480 (6166 B). Reading: the helper's vector copy
// at its five expansions is most of the 0x40 frame excess, but without it the body loses 242 B of retail's spills.
// Body unchanged at 1291.
// Lane AO r21 (fast with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH; control 1291 at 6238 B). Forms:
// the steering sign applied as a negation under its test (no -1/1 factor) 1407 (6265 B); the threshold differences'
// magnitudes through fabs 1384 (6217 B); the wheel's sign as a real ternary chain 1409 (6265 B); the slip remainder
// through vector3d_from_points3d 1288 (under 8); the mass push's `* -1.0f` as a negation 1365 (6249 B); the first
// steering product's negation on its first factor 1365 (6249 B); the contact's flag bit as a mask test 1291 (same code);
// the ray's scale through vector3f_scale (with its header) 1348 (6249 B). Body unchanged at 1291.
// M3 lane GA r173 (14 untried compiled fast trials with all 5 matched peers 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0
// and 0x2277b0 MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): on HEAD (12
// trials), existing `dot3f(&local_42, local_76)` in closing powered friction drops 1291 -> 1289 (`6238 B, 1453/1455
// insns`, -2 under keep bar, NOT kept); `0.9f`-/`0.45f`-first wheel wobble, `if/else` dead-zone clamp, and a typed
// 0xa8 wheel struct replacing raw `local_7` byte offsets all tie 1291 (`6238 B`, same code); `local_22 <= 0.0f` spring
// ternary 1326 (`6238 B`); uncast `double` `sqrt(local_63 * 0.9f)` through `scale_vector_by_double` in static friction
// 1336 (`6238 B`, emitting retail's x87 `fsqrt`/`fmul`/`fchs` chain); explicit `local_70` ternary 1349 (`6265 B`);
// cached `contact_count` and cached `is_sliding` bool across both `function_2078f0` calls 1357 each (`6247`/`6238 B,
// fr=0x5d0`); `/ 16.0f` with reordered push-down divide 1381 (`6265 B`); `cross3f_staged` on wheel velocity 1417
// (`6217 B`), + `vector3d_from_points3d` unpowered slip + uncast `double` static friction 1408 (`6217 B`). On the
// clean `fr=0x58c`/`imul=3` structural base (2 trials): copy-free magnitude + typed wheel struct + `cross3f_staged`
// wheel + `contact` ptr + in-place `field_4c` + copied `local_58` + uncast `double` static friction 1544 (`6088 B,
// fr=0x588, imul=3`); + `vector3d_from_points3d` slip + direct `local_72.position` + `goto` past duplicate-handle
// append 1613 (`6024 B, fr=0x57c, imul=3`). Body unchanged at 1291.
// M3 lane GA r178 (11 compiled untried fast trials with all 5 matched peers 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0
// and 0x2277b0 MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): combining
// existing `vector3d_from_points3d` on unpowered slip with `dot3f(&local_42, local_76)` in closing powered friction
// drops 1291 -> 1289 (`6238 B`, -2 under keep bar, NOT kept; same 1289 with `vector3f_scale` on both friction arms;
// + `basis_dot_xzy(&local_78, &local_78)` 1329); inlining `local_71` into `point_offset_along_vector` and constructing
// `local_72.material_a` with `c_type_47f957` both tie 1291 (`6238 B`, same code); `basis_dot_xzy` inside
// `function_206093` 1328 (`6238 B`); `if (local_22 > 0.0f)` wheel compression 1341 (`6238 B`); a file-local inline
// pin helper on `local_67` traction slope 1372 (`6185 B`); `double local_69 = sqrt(local_63 * 0.9f)` keeping
// `function_206096` 1382 (`6265 B, fr=0x5d0`); nested `MIN(MAX(...))` on `local_11` and `local_53` 1401 (`6265 B`);
// direct tilt-ramp field reads dropping `local_23`/`local_24`/`local_26` 1429 (`6265 B`). Body unchanged at 1291.
// M3 lane GA r183 (18 genuinely untried 0-caveat compiled fast trials across 2 batches with all 5 matched peers
// 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 MATCH every run; control 1291 at 6238/6238 B, +0x2, fr=0x5cc;
// body unchanged): existing `cross3f` on `contact_velocity` alone, `(1.0f + local_46->k)` with velocity-first push-down
// cap, normal-first `dot3f` at `local_47` and `local_57`, and `local_49->rigid_bodies[local_50].rigid_body` all tie
// 1291 (`6238 B`, same code); combining `vector3d_from_points3d` unpowered slip, `dot3f(&local_42, local_76)` and
// `vector3f_add_scaled` on both `local_56` and `local_58` 1301 (`6238 B`); `cross3f` on both torque crosses 1305
// (`6249 B`); `vector3d_from_points3d` slip + `bool found` scan + `dot3f(&local_42, local_76)` + float closing `sqrt`
// 1329 (`6238 B`); `vector3f_add_scaled` on `local_58` alone 1345 (`6217 B`); `cross3f` on contact torque alone 1347
// (`6238 B`); signed `local_75 == local_33 && local_33 < 32` duplicate check 1354 (`6238 B`); `vector3f_scale` on
// closing `local_78` alone or combined with `vector3d_from_points3d` slip + `dot3f(&local_42, local_76)` 1354 each
// (`6249 B`); `vector3f_scale` on unpowered `local_61` alone 1356 (`6238 B`); reusing `local_51->m_motion->getMass()`
// 1364 (`6255 B, fr=0x5d0`); `cross3f` on wheel torque alone 1382 (`6238 B`); `function_206094(&local_48)` at impact
// direction 1410 (`6329 B, fr=0x5dc`); existing `copy_vector` on output clears, `local_42` and `local_48` 1425
// (`6238 B`); `vector3f_add_scaled` directly from `field_4` into `local_56` 1457 (`6182 B`). (Free
// `havok_component_rigid_body_linear_velocity_change` hit an unresolved-call caveat in the reduced image at 1354.)
// Body unchanged at 1291.
// M3 lane GA r188 (12 untried compiled fast trials with all 5 matched peers 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0
// and 0x2277b0 MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc; body unchanged): typed impact
// record fields in the final loop and typed wheel/contact definition structs replacing raw `local_8`/`local_40` byte
// offsets both tie 1291 (`6238 B`, same code); existing `point_offset_along_vector` on both `local_56` and `local_58`
// plane projections 1294 (`6238 B`); single `return !local_34 && ...` expression 1295 (`6242 B`); `dot3f(&local_58,
// local_46)` instead of re-reading `field_4c` 1309 (`6238 B`); typed `local_7 + 0x58`/`0x64` force/torque pointers
// 1333 (`6238 B`); 2-use `object_index` local 1356 (`6238 B`); nested `if/else` `local_25` keeping `local_97` and
// `local_98` above 1376 (`6249 B`); commuted `local_11` multiply with `> 0.0f ? 1 : < 0.0f ? -1 : 0` sign 1387
// (`6238 B`); 3-use `component_index` local 1441 (`6217 B`); existing `basis_dot_xzy(&local_42, local_76)` only on
// closing `local_77` 1454 (`6281 B`; 1405 combined with `vector3d_from_points3d` unpowered slip and `dot3f(&local_42,
// local_76)`). Body unchanged at 1291.
// M3 lane GB r193 (10 valid untried compiled fast trials across 2 batches with all 5 matched peers 0x2056e0,
// 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 MATCH every run, 0 caveats; control 1291 at 6238/6238 B, +0x2, fr=0x5cc;
// body unchanged): on HEAD (6 trials): `use_planar_velocity` ahead of the three separate `field_82` ternaries in
// `62/64/63` order flips the contact loop to retail's `imul=3` at 1704 (`6534 B, fr=0x5c4`); `local_68` `sqrt` ahead
// of `function_206094(&local_99)` 1394 (`6238 B, fr=0x5d0`); explicit `projected_normal = *local_46` copy in `local_58`
// plane projection 1427 (`6354 B, fr=0x5e0`); direct `g_51ec00->data` impact lookup without `local_81` with `if
// (local_85) ... else` 1415 (`6259 B, fr=0x5cc`); `vector3d_from_points3d` unpowered slip + `dot3f(&local_42,
// local_76)` + float closing `sqrt` 1329 (`6238 B, fr=0x5cc`); all five combined with `if (local_85) { ...; continue; }`
// 1800 (`6608 B, fr=0x5d4, imul=3`). On the copy-free `function_206093` retail-shaped stack (4 trials, all `fr=0x588,
// imul=3`): full retail body (`contact` ptr, direct `contact->field_4c`, direct `local_56`, copied `projected_normal`
// in `local_58`, `use_planar_velocity` first + 3 ternaries, `local_68` first, `scale_vector_by_double` static friction,
// `vector3f_add_scaled` wheel force, direct `g_51ec00` + `continue` tail) 1490 (`6157 B`), keeping `local_30` and
// copied `local_56` 1467 (`6173 B`), adding `local_2`/`local_3`/`local_1` prologue order + single `return` +
// `vector3d_from_points3d` slip + float closing `sqrt` 1450 (`6153 B`), and keeping indexed `field_b10[local_38]`
// without `contact` ptr 1535 (`6365 B`). Body unchanged at 1291.
// Claude lane 1 r270 (16 untried trials on the fast screen with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0;
// control 1291 at 6238/6238 B), all on the retail-shaped stack with the copy-free friction helper, rebuilt at 1495
// (6133 B): contact velocity as its own vector 1495, with the cross product through the shared helper 1471 (6165 B),
// early returns in place of the nested tests 1492, both 1492, all three with the second velocity vector 1421 (6149 B,
// the best of the round). The contact velocity through one pointer in the cross product and the add 1495 (6144 B,
// +0x2), also in the gravity subtraction 1510, also with early returns 1507; the load factor multiplied last 1510; the
// factors of the grip cap and of the mass product swapped 1507; all of these 1508. The contact normal through one
// pointer in the loaded-contact block 1558 (6080 B), also in the slip projection 1558, with early returns 1553, with
// the load factor last 1553. Body unchanged at 1291.
// M3 lane 16 r294 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 MATCH each run; control 1291
// at 6238 B, +0x2). One site at a time: the shared vector3f_scale for the wheel force 1356, for the push-down velocity
// 1356 (6238 B each), for the normal force 1416 (6217 B); the unpowered slip through scaled_difference3f 1347 (6238
// B); the powered slip through one vector3f_add_scaled 1380 (6249 B). Body unchanged.
// AC798. First +0x2, still 0x5cc against 0x58c. Five input vectors occupy F+a0 through F+db.
// Retail shares F+1c between wheel and contact ordinals. Here the wheel ordinal shares with the
// query cursor. impact_array_get and impact_get on the cleanup pass 1311, also with typed material
// equality or both shared impact views 1311 each. Both bounds and elements through the lookups 1405.
// vector3f_scale result to the body call 1356, also with the shared body lookup 1356, to vector3f_add
// at the ray hit or driven slip 1344/1356. Closing basis_dot_xzy into vector3f_scale 1386. Both
// subtract_points3f results into the crosses 1418. copy_vector at the five inputs, kinetic and tangent
// transfers or projection inputs 1353/1345/1358. Both projections via vector3f_assign 1495. Two integer
// tangent copies with direct forward projection and staged squares 1679. Publish contact velocity or
// both velocities via vector3f_add 1416/1438, both 0x5c0.
// Copy-free diagnostics with typed impact walk and separate velocity plus early exits 1500, in-place
// velocity with direct return 1470. Typed wheel, shared ray, both existing impact lookups and in-place
// tangent 1389, direct impact fields and component subtraction 1358, with the local copy-free lengths
// 1402. All three recover 0x58c and reach +0x62, saving definition at F+24 before object at F+30
// versus object at F+50 then definition at F+20. Separate angular and point velocities plus early
// exits 1346 at 6238 B but frame 0x598. On 1402, particle_direction_squared_2b at all five sites
// 1373 restores k, j, i at all five. Direct wheel cross 1306, two angular outputs 1436, shared impact
// views 1402, missing-list exit with one handle 1440.
// Direct wheel cross plus five staged roots 1300 at 6220 B. Forward root is at row 698, but the
// four vectors at F+60/6c/78/84 are planar, slip, kinetic and forward instead of slip, kinetic,
// forward and planar. On the staged roots, both tangent inputs via copy_vector with vector3f_assign
// or vector3f_add_scaled 1419/1408. Kinetic copy via copy_vector 1398, powered slip via returned
// scale 1312. Direct cross and early exits with contact or both angular results 1385/1439.
// Earlier list count and element accessors with impact_get on the copy-free diagnostic 1408, with
// separate velocities and early returns 1299/1303. Direct wheel cross and five staged roots there
// 1278 (6200 B, 0x58c, +0x62, release before search). NOT kept: one-caller list accessors, early
// kinetic root and coefficient order. Existing shared lookups in their place give 1300.
// M3 lane 13 r261 (fast screens with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0, all MATCH each run;
// control 1291 at 6238/6238 B). The body's vector helpers written through vector3f_assign: the add helper's body
// 1356 (6249 B); the scale helper's body in place of its component loop 1443 (6201 B); the normalise helper's
// scaling with the reciprocal first 1291 and with the component first 1291 (the same code each); the magnitude
// helper's input copy 1601 (5996 B: the copy is forwarded away, the same code as reading in place); add, scale and
// normalise together 1454 (6185 B); the magnitude copy with the normalise scaling 1601 (5996 B); add and scale 1454
// (6185 B). Reading: at retail's first magnitude site (0x206c5f on) the projected vector's members sit in XMM6, XMM7
// and XMM1 and in their home, and the root reads the home in place; this body reaches retail's length only because
// its five input copies stand in for other bytes retail has. Every form that removes the copies is closer once the
// rows are lined up (1212 differing rows against 1455) but shorter, so the count rises. NOT kept (none below 1291).
// Body unchanged at 1291.
// M3 lane GB r202 (27 fast trials of a from-scratch rewrite from retail's listing, with 0x2056e0, 0x2078f0,
// 0x2079f0 and 0x207ab0 MATCH every run, 0 caveats; main control 1291 at 6238/6238 B, +0x2, fr=0x5cc, al=1512,
// mk=876). Rewrite deletes private function_206093..206096 for existing normalize3d, length_sq3f, dot3f,
// vector3d_from_points3d, cross3f_staged, vector3f_add, vector3f_scale, vector3f_add_scaled,
// scale_vector_by_double, point_offset_along_vector, s_vehicle_ray, s_impact_data and typed point/contact/impact
// records, with in-place contact velocity, copied normal_velocity in the tangent projection, counted impact loop
// and direct return. Pure field-per-use R1 1645 (6447 B, fr=0x588, imul=3, mk=651); + definition/contact/cdef
// locals R2 1470 (6194 B, fr=0x58c, mk=530); + direct g_4e0300/g_51e9c4, pdef/query_result, early max_delta,
// component-sub forward_proj and early kinetic root R3 1347 (6238 B, fr=0x58c, +0x11, mk=491); + definition
// first and direct tangent sub R4 1449; + point local and length_sq3f(&tangent_velocity) R5 1255 (6238/6238 B,
// fr=0x58c, +0x11, imul=3, al=1111, mk=505). On R5: single if/else locked_or_braking R6a 1260 (6238 B, mk=463);
// + Loop 1 cross3f 1389; + normalize3d(&forward_proj) != g_45dbd8 1292 (6238 B, mk=438); both 1408; + if/else
// locked coefficients and late root R6e 1531 (6133 B, fr=0x594, imul=0). On R6a: inlined kinetic root 1333
// (imul=3); + late locked_or_braking 1553 (imul=0); if/else coefficients alone 1525 (imul=0); hoisted
// component_index local R7d 1365 (6197 B, exact 1455/1455 insns, fr=0x58c, +0x62, al=1021, mk=420); no pdef
// 1426; nested is_secondary with keep arm first 1277. On R7d + g_45dbd8: R8a 1275 (6213 B, fr=0x58c, +0x62,
// al=1011, mk=381); all five g_45dbd8 tests 1335 (mk=374); forward_proj copy-sub + tangent -= 1366; ray.vector
// before ray.point 1275 (mk=375); nested if (point->active) with component_index local R8e 1214 (rewrite's best;
// 6213 B, fr=0x58c, +0x11, imul=3, al=1070, mk=419); dot3f_kij + impact g_45dbd8 1329; tangent -= alone on R8a
// R9d 1265 (6213 B, fr=0x58c, +0x62, al=1020, mk=379); contact cross3f 1324. On R8e: inlining max_delta 1260;
// + two-use locked_or_braking ternaries 1259; + inlined kinetic root (pure real forms) 1390 (6178 B, imul=3).
// NOT kept: 1214/1255/1259/1265 rely on match-only early kinetic root and three-ternary coefficient order (without
// them the rewrite scores 1333/1390/1531). Main's score 1291, rewrite's best 1214 (R8e, first +0x11: component
// index inside if drops object priority so state takes EBP for EDI; on R9d at 1265, first +0x62: EBP saved at
// +0x24 before ESI at +0x40 vs retail ESI at +0x54 then EBP at +0x24, plus Loop 3 search before release). Body
// unchanged at 1291.
// M3 lane GB r203 (46 compiled fast trials across 4 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 MATCH every run, 0 caveats; baseline control 1344 at 6238/6238 B, +0x2, fr=0x5cc, 1453/1455 insns,
// imul=0, al=836, mk=737): region-by-region pure real-form refinement of the r202 rewrite (deleting private
// function_206093..206096 for existing shared headers; zero match-only forms: natural-order locked ternaries
// ahead of locked_or_braking and late kinetic sqrt). Batch 1: r202 R8e repro 1383 (fr=0x590, imul=3, al=598,
// mk=486); dropping early kinetic sqrt 1358 (fr=0x590, imul=3); pure if/else locked coeffs 1480 (fr=0x598,
// imul=0); natural-order locked ternaries with hoisted component_index 1439 (fr=0x590, imul=3, al=587, mk=474);
// single if/else locked_or_braking + if/else coeffs 1494/1492; keeping contact_velocity 1512; impact_data_set
// 1504; if/else-if steering/mass clamps 1534. Batch 2 (pure natural-order ternaries): single if/else
// locked_or_braking 1451 (fr=0x590); inlined scalar temps 1454; normalize3d at impact 1475 (mk=468); direct
// impact-list lookup without outer list ptr 1406 (al=592, mk=456); havok_component_rigid_body_get directly
// without body_index 1465 (recovers exact fr=0x58c and +0x62); contact normal ptr 1474; tangent -= in place
// 1453; direct list + direct push + tangent -= 1433 (fr=0x58c, +0x62, al=585, mk=471); real vector3f_scale
// static friction 1452 (al=579, mk=445); Loop 1 cross3f 1466 (mk=449); direct query_results[i] without row ptr
// 1422 (fr=0x58c, +0x62); HEAD without function_206095 + vector3d_from_points3d slip + dot3f closing 1351.
// Batch 3 (adding if/else-if tilt ramp matching retail 0x206477-0x2064c7 + nested if (point->active)
// component_index + 2-use steer_y local on the fr=0x58c direct-list/direct-push base): base 1323 (exact
// 6238/6238 B, fr=0x58c, +0x11, imul=3, al=666, mk=524); + direct query_results[i] 1335; + if/else-if mass
// clamp 1410; + shared rolling_velocity 1412; + nested is_secondary with keep first 1335; + real vector3f_scale
// static friction and normalize3d at impact 1319 (exact 6238/6238 B, fr=0x58c, +0x11, al=657, mk=502); direct
// component->unknown20 in Loop 3 1344; body_index + havok_component_rigid_body_get 1390 (fr=0x590); combo
// noqres/mass/pos_keep 1385; if/else locked coeffs 1555 (imul=0); object before definition diagnostic 1328;
// Loop 1 cross3f + vector3f_scale/vector3f_add ray force 1426. Batch 4 (ablations on 1319): hoisted
// component_index 1396 (fr=0x58c, +0x62, al=587, mk=460; with scale_vector_by_double 1394; inlined roots 1400;
// + direct query_results[i] 1416); dropping steer_y local 1300; dropping if/else-if tilt ramp 1427; inlining
// kinetic and static roots (removing both one-use locals) 1297 (al=643, mk=502); real static only 1354;
// normalize3d impact only 1410; short-circuit active && component != NONE with inlined roots 1330 (mk=475);
// dropping steer_y + inlining both roots + short-circuit active 1281 (exact 6238/6238 B, fr=0x58c); dropping
// steer_y + inlining both roots + scale_vector_by_double 1382; dropping steer_y + inlining both roots + nested
// if (point->active) component_index + all normalize3d/vector3f_scale 1275 (kept; -69 pts, exact 6238/6238 B,
// exact 0x58c frame, imul=3/3, al=627, mk=477; plain confirmed 1275 with 0x2056e0, 0x2078f0, 0x2079f0,
// 0x207ab0, 0x2277b0, 0x185be0, 0x1c4590, 0x24cf66, 0x214ac0 and 0x214b80 all MATCH). Baseline score 1344,
// rewrite's best 1275 (kept), first differing row +0x11 (component_index inside if (point->active) lowers
// object priority so state takes EBP for EDI).
// M3 lane GB r204 (54 compiled fast trials across 6 batches with 0x2056e0, 0x2078f0, 0x2079f0, 0x207ab0 and
// 0x2277b0 MATCH every run, 0 caveats; control 1275 at 6238/6238 B, +0x11, fr=0x58c, 1462/1455 insns, imul=3/3,
// 8 tail int3, al=1027, mk=514, Loop 3 search-before-release): region-by-region work on entry, Regions 05-07
// and Loop 3. Entry: reading object before definition with component_index hoisted outside if (point->active)
// flips EBP-before-ESI to retail's exact ESI-before-EBP (all 25 opening insns match, first diff +0x64, 0 tail
// int3: 1371 at 6214 B, al=964, mk=471; + ray.vector before ray.point 1371, al=959, mk=465; nested active with
// object before definition 1280, +0x11; direct active 1286). Regions 05-07: out-of-line rigid_body_mass_get
// breaks imul=3->0 (1606, fr=0x590; combos 1544/1510); keeping inline getMass() with impact_direction at top of
// compression > 0.0001f, body_index before kind_code(), max_push before body_mass, min_mass/max_mass before PIN,
// locked_or_braking before friction coeffs, early kinetic_root before normalize3d, real vector3f_scale static
// friction (scale_vector_by_double adds fld/fstp at 1334) and non-in-place normal_copy component subtraction
// (in-place vector3f_scale shifted +0xb4/+0xc0/+0xcc/+0xd0 at 1353, 1455/1455 insns, +0x4e, al=879, mk=412)
// gives the best pure-real hoisted form at 1371 (6239 B, 1457 insns, fr=0x58c, +0x64, imul=3, 0 int3, al=791,
// mk=401; without ray.vector first 1372, al=796, mk=407; positive-first tilt ramp 1375; contact normal ptr 1367;
// nested active on this base 1463/1415; impact_data_set + k == collected_count 1555 nested / 1413 hoisted;
// impact_data_set alone on 1275 scores 1397 at fr=0x590, +0x2; steer_y local on hoisted 1374). Hoisted form
// summary (NOT kept: scores 1371 vs kept 1275 because Loop 1 is 183 vs 186 insns and shifts positional diffs,
// despite lower al 791/mk 401 and +0x64): at entry declare object then component then definition, hoist
// component_index above if (point->active) with ray.vector before ray.point; in Loop 2 read impact_direction
// ahead of query_result, bind body_index before kind_code(), compute max_push before inline getMass() and
// min_mass/max_mass before PIN, compute locked_or_braking before the friction ternaries, compute kinetic_root
// ahead of normalize3d, and subtract normal_copy * vel_normal_dot component-wise into tangent_velocity. Loop 3:
// nested is_secondary + direct component->unknown20 + impact->material == other->material + if (keep) refresh
// else release gives 1287 on 1275 (0 int3, al=986, srch<rel) and 1331/1327 on hoisted (srch<rel); && loop
// conditions (for or while) give 1429/1437 on 1275 and 1367 on hoisted (srch<rel); a file-local inline long
// index-taking impact-list count helper flips Loop 3 to retail's release-before-search and drops to 1227 on 1275
// (-48, 6213 B, 1452 insns, 0 int3, al=975, mk=454, rel<srch; with element/get helpers 1236, short-index helper
// 1394; element-only or get-only 1287 srch<rel) and 1302 on hoisted (6213 B, 1452 insns, +0x64, 0 int3, al=715,
// mk=313, rel<srch; short-index helper 1328/1327, al=759, mk=337; NOT kept: one-caller helper; sharing the
// existing impact-list count helper in impacts.h is the next lead); for (long i = 0; ; i++) with break reaches
// 1207 (srch<rel; NOT kept: break loop); direct !keep 1301, material operand order alone 1275. Main score 1275
// (kept), pure-real hoisted rewrite best 1371 (+0x64: 3-insn Loop 1 gap and Loop 3 srch<rel; 1227/1302 with
// one-caller count helper). Body unchanged at 1275.
// M3 lane GB r205 (32 compiled fast trials across 3 batches + plain confirmation with 0x2056e0, 0x2078f0, 0x2079f0,
// 0x207ab0, 0x2277b0, 0x185be0, 0x1c4590, 0x24cf66, 0x214ac0 and 0x214b80 all MATCH, 0 caveats; baseline control
// 1275 at 6238/6238 B, +0x11, fr=0x58c, Al=875, Mk=476, 8 tail int3; kept 1275 -> 1249, -26): Batch 1 on 1275 (12):
// dropping diff_01 and writing u <= k0 ? 0.0f : 1.0f in the tilt ramp snaps all 55 instructions 0x206430..0x2064d6
// to retail verbatim and drops 1275 -> 1262 (6214 B, 0 int3, Al=852, Mk=451); havok_object_get ties 1275;
// impact_direction at top of compression > 0.0001f 1272 (Mk=470); body_index alone 1294 (fr=0x590); body_index +
// max_push + min_mass/max_mass 1304 (Al=821, Mk=459); steer_y + length_a + ray.vector first 1300; bool found dedup
// 1302 (0 int3, Mk=471); nested is_secondary with !keep 1301 (0 int3); locked_or_braking first 1304 (Mk=467);
// non-in-place normal_copy tangent subtraction 1326; real combo 1287 (Al=822, Mk=456), + bank locals 1344 (Al=766,
// Mk=429). Batch 2 ablations and combos on 1262 (12 valid): dropping both diff_10 and diff_01 with u <= k0 ? 0.0f :
// 1.0f drops 1275 -> 1249 (-26, 6214 B, 1452/1455 insns, fr=0x58c, 0 int3, Al=816, Mk=454); dropping only diff_01
// 1386; dropping both diffs with old k0 < u 1272; only u <= k0 keeping both diffs 1406 (Mk=450); on 1262,
// impact_direction at top 1246 (Mk=439; NOT kept: moved declaration), ray.vector first 1261 (Mk=440), double static
// product 1262, havok_object_get 1264, Loop 3 keep-first 1278, bool found dedup 1283 (Mk=442), in-branch
// kinetic_root 1390 (Mk=422), mass locals 1425 (Al=759, Mk=435). Batch 3 on 1249 (8): if (u <= k0) ramp = 0.0f;
// else ramp = 1.0f; ties 1249 (exact same code, kept), + havok_object_get and object->havok_component_index ties
// 1249 (kept, plain-confirmed 1249), + if/else bank_t ties 1249, dropping abs_a/abs_b 1272, vector3f_add_scaled
// forward_proj 1276, direct pdef/point tilt reads 1414, vector3f_add_scaled tangent_velocity 1543 (fr=0x57c), and
// hoisted object/component/definition + component_index with the exact tilt ramp 1374 (6198 B, +0x64, Al=747,
// Mk=424, 0 int3). Main score 1275, kept 1249 (-26, first +0x11: component_index inside if (point->active) drops
// object priority so state takes EBP for EDI; hoisted form 1374 at +0x64).
// M3 lane GB r206 (65 compiled fast trials across 6 batches + plain confirmation with 0x2056e0, 0x2078f0, 0x2079f0,
// 0x207ab0, 0x2277b0, 0x1c4590, 0x24cf66, 0x214ac0 and 0x214b80 MATCH and 0x185be0 unchanged at 2, 0 caveats; baseline
// control 1249 at 6214/6238 B, +0x11, fr=0x58c, Al=816, Mk=454; kept 1249 -> 1186, -63): block-by-block rewrite from
// retail's listing starting from the hoisted base (1374 at +0x64, Al=747, L1=361/364) targeting named causes (a) Loop 1
// count, (b) Loop 3 release-before-search, and (c) Loop 2 mass/push & friction. Cause (a) solved: declaring real ray_a
// = pdef->length_a and real steer_y = point->steer_y before bank_x = PIN(...) and scaling ray_a *= bank_factor closes
// Loop 1 to exact 364/364 (Entry + Loop 1 = 415/415 exact) and flips Entry's register allocation to retail's exact
// state=EDI, definition=EBP, object=ESI on nested if (point->active) (kept 1186, -63, 6214/6238 B, 1451/1455 insns,
// +0x62, Al=760, Mk=414, imul=3/3, 0 int3; putting object before definition with ray.vector before ray.point reaches
// +0x64 at 1186, Al=751, Mk=403; steer_y before ray_a 1187; ray_total local 1368; dot3f(&ray.normal, &point->velocity)
// 1368; hoisted component_index with ray_a/steer_y 1368 at Al=748, L1=364/364). Cause (b): all pure-C++ Loop 3
// spellings on 1186 stay search-before-release (nested is_secondary + if (keep) 1186/1185, while outer/k/j 1186,
// for (; ref_count > 0;) 1186, should_release flag 1186, != NONE ternary 1186, hand-inverted do-while 1186, swapped
// material compare 1185/1141); only a file-local inline long-index impact-list count helper flips Loop 3 to retail's
// release-before-search (cutting Loop 3 Mk 129 -> 34: 1239 at Al=730, Mk=335 on 1186; 1387 at Al=600, Mk=272 on the
// 1122 + mass base; NOT kept: one-caller helper). Cause (c): adding body_index, max_push, min_mass and max_mass brings
// the mass/push block to exact 74/74 insns (Mk=4; splitting push_speed = (contact->normal.k + 1.0f) * 0.5f then
// push_speed = push_speed / clamped_mass * contact->normal_force reaches 74/74 at Mk=2); bool found dedup reaches exact
// 42/42 (Mk=0) on the impact call block; early kinetic_root ahead of normalize3d switches kinetic friction to retail's
// SSE (384/384 insns, friction Mk 131 -> 83). Standalone on 1186 (higher positional scores, NOT kept): mass/push locals
// 1240 (Al=706), body_index alone 1231, bool found dedup 1193, vector3f_add_scaled forward_proj 1222, impact_data_set
// 1398, inline locked_or_braking 1562 (imul=0), locked_or_braking as bool ternary 1542 (imul=0), full Loop 2 rewrite
// 1282 (Al=660, Mk=328, M=74/74 Mk=2, L2_imp=42/42 Mk=0, L2_accum=120/120). Moving existing locked_or_braking ahead of
// the friction ternaries reaches 1127/1126 on 1186 (+0x62/+0x64, Al=750, Mk=402), + impact_direction at top of
// compression > 0.0001f 1122 (Al=728, Mk=376, 1454/1455), + mass/push + nested Loop 3 1147 (exact 1455/1455 insns,
// +0x64, Al=674, Mk=373, M=74/74; all NOT kept: moved declarations). Main score 1249, kept rewrite 1186 (-63, first
// diff +0x62 from EBP/ESI spill order and frame slot packing; 1122/1147/1282 leads).
// M3 lane GB r207 (49 compiled fast trials across 5 batches with 0x1d5460, 0x1d5500, 0x2055f0, 0x205680, 0x2056e0,
// 0x2078f0, 0x2079f0, 0x207ab0 and 0x2277b0 MATCH every run, 0 caveats except one external gravity header probe;
// baseline control 1186 at 6214/6238 B, +0x62, fr=0x58c, Al=760, Mk=414; kept 1186 -> 1068, -118): moved the
// impact-list struct, getter and ternary count helper into unknown_2055f0.h (shared by matched 0x1d5460, matched
// 0x2079f0 and 0x206090; all peers stay matched, while keeping 0x1d5500's direct component count helper).
// Batch 1 joined the four pieces with the shared Loop 3 helper (1197, Al 760 -> 620, Mk 414 -> 280, L3 REL<SRCH
// Mk 113 -> 34; local list_index/list ptr in Loop 3 reverted to SRCH<REL at 1365/1296; adding moving-surface
// vector3d_from_points3d and tangent scale-sub pure real hit 1180 at Al=617; with match-only moved declarations
// 1211 at Al=591, + forward_proj scale-sub 1308 at Mk=238, + signed_bank 1283, + gravity/time_step/!=0.0f 1237).
// Batch 2 replaced != g_45dbd8 with != 0.0f to eliminate the normal_velocity spill and restore component at +0xcc
// (pure real 1216..1342; moved-decl +0x64 1185 at Al=595/Mk=261; + basis_dot_xzy closing 1446 at Al=579/Mk=234).
// Batch 3 diagnosed hoisted xorps xmm2 across Loop 2 and used retail's g_45dbd8 at all four Loop 2 zero compares
// (0x206a3f, 0x206cba, 0x206e54, 0x207606): pure real with non-in-place normal_velocity tangent subtraction hits
// 1068 kept (exact 6238/6238 B, exact 1455/1455 insns, exact 0x58c frame, +0x62, Al=593, Mk=284, L1=364/364 m26,
// M=74/74 m0, L3=158/162 m37 REL; + basis_dot_xzy closing and impact==other material compare 1069 at Al=567/Mk=264;
// tangent scale-sub 1134/1136 at Al=565/539; only HEAD's g_45dbd8 1139/1179; forward_proj scale-sub 1345).
// With match-only moved declarations (object before definition, impact_direction at top of compression branch,
// locked_or_braking before friction ternaries), the combined body reaches 1076/1079 at +0x64 (Al=529/Mk=225),
// 1197 with scale-sub (Al=511/Mk=228) and 1309 with forward_proj scale-sub (Mk=215, F m93; NOT kept: moved
// declarations). Batch 4 ablations on 1068: dropping early kinetic_root 1320 (and without extra g_45dbd8 1384),
// late max_push 1390 (fr=0x590, L3 src), dropping found flag on late max_push 1384, direct-assign tangent 1048
// (NOT kept: dead initialization store), calling impact_data_set 1171 (fr=0x590). In unknown_2055f0.h, changing
// the list count helper to if/return gave 1350 (REL) and sharing the component-taking count helper with 0x1d5500
// reverted Loop 3 to search-before-release (1270..1294, L3 m132 src). Remaining first diff +0x62: Loop 3 still
// spills j to +0x3c (sharing object's slot and pulling object from +0x50 to +0x3c) and definition stays at +0x28
// (+0x2c pushed) before object at +0x40 pushed. Main score 1186, kept rewrite 1068 (-118; best match-only 1076 at
// +0x64, Al=511/Mk=215).
// @retail 0x206090
bool __stdcall function_206090(s_vehicle_physics_state *arg_0, vector3f *arg_1, vector3f *arg_2)
{
    s_206090 *state = (s_206090 *)arg_0;
    s_206090_definition *definition = state->definition;
    s_havok_object *object = havok_object_get(state->object_index);
    s_havok_component *component = havok_component_get(object->havok_component_index);
    vector3f linear_velocity, angular_velocity;
    function_ba1d0(state->object_index, &linear_velocity, &angular_velocity);
    *arg_1 = *g_4687a4;
    *arg_2 = *g_4687a4;
    for (long i = 0; i < definition->point_count; i++)
    {
        s_206090_point *point = &state->points[i];
        s_206090_point_def *pdef = &definition->points[i];
        vector3d_from_points3d(&state->mass_center, &point->position, &point->lever_arm);
        cross3f_staged(&angular_velocity, &point->lever_arm, &point->velocity);
        vector3f_add(&point->velocity, &linear_velocity, &point->velocity);
        real ray_a = pdef->length_a;
        real steer_y = point->steer_y;
        real bank_x = PIN(definition->steer_scale * state->steering * 0.31830987f, -1.0f, 1.0f);
        bank_x = (state->control.i >= 0.0f ? -1.0f : 1.0f) * bank_x;
        real bank_a = -(state->control.j * steer_y);
        real bank_b = bank_x * bank_x * (bank_x != 0.0f ? (bank_x < 0.0f ? -1 : 1) : 0) * steer_y;
        real abs_a = bank_a >= 0.0f ? bank_a : -bank_a;
        real abs_b = bank_b >= 0.0f ? bank_b : -bank_b;
        real bank_c = abs_a > abs_b ? bank_a : bank_b;
        real bank_t = bank_c > 0.0f ? PIN(bank_c - 0.1f, 0.0f, 1.0f) : PIN(bank_c + 0.1f, -1.0f, 0.0f);
        real bank_factor = definition->bank_scale * bank_t + 1.0f;
        ray_a *= bank_factor;
        real ray_b = bank_factor * pdef->length_b;
        s_vehicle_ray ray;
        ray.point = point->position;
        vector3f_scale(g_4687bc, ray_a + ray_b, &ray.vector);
        if (point->active)
        {
            long component_index = object->havok_component_index;
            if (component_index != NONE)
            {
                s_havok_component *ray_component = havok_component_get(component_index);
                if (TEST_FIELD_BIT(ray_component->flag5) && ray_component->unknown9c &&
                    ((c_bounded_query_world *)ray_component->unknown9c)->function_182800(&ray, NONE))
                {
                    real hit_depth = (ray_a + ray_b) * ray.t - ray_a;
                    real k1 = pdef->tilt_k1;
                    real k0 = pdef->tilt_k0;
                    real ramp;
                    real u = point->up_k;
                    if (((k1 - k0) >= 0.0f ? (k1 - k0) : -(k1 - k0)) < 0.001f ||
                        ((k0 - k1) >= 0.0f ? (k0 - k1) : -(k0 - k1)) < 0.001f)
                    {
                        if (u <= k0)
                            ramp = 0.0f;
                        else
                            ramp = 1.0f;
                    }
                    else if (k1 > k0)
                    {
                        if (u <= k0)
                            ramp = 0.0f;
                        else if (u >= k1)
                            ramp = 1.0f;
                        else
                            ramp = (u - k0) / (k1 - k0);
                    }
                    else
                    {
                        if (u <= k1)
                            ramp = 1.0f;
                        else if (u >= k0)
                            ramp = 0.0f;
                        else
                            ramp = (k0 - u) / (k0 - k1);
                    }
                    real compression = hit_depth > 0.0f ? 1.0f - hit_depth / ray_b : 1.0f;
                    real force = (*(real *)g_51e9c4 * compression * compression - pdef->damping * dot3f(&point->velocity, &ray.normal)) *
                        point->mass_factor * pdef->strength * state->mass * ramp;
                    if (point->wobble_amplitude > 0.0f)
                    {
                        real phase = (((i + 1) / definition->point_count) * 0.10000002384185791f + 0.9f) *
                            g_510c54->game_time * g_510c54->rate * 0.3f + i * 42.0f;
                        force *= 1.0f - point->wobble_amplitude * (function_17c900(8, phase) * 0.55f + 0.45f);
                    }
                    vector3f_add_scaled(&point->ray_force, &ray.normal, force, &point->ray_force);
                    point->hit = true;
                    point->compression = compression;
                }
            }
        }
        vector3f_add(&point->force, &point->ray_force, &point->force);
        cross3f_staged(&point->lever_arm, &point->force, &point->torque);
        vector3f_add(arg_1, &point->force, arg_1);
        vector3f_add(arg_2, &point->torque, arg_2);
    }
    long static_count = 0, contact_count = 0, collected_count = 0;
    bool moving_surface = false;
    long collected_impacts[32];
    s_query_batch_result query_results[16];
    if (definition->contact_count > 0)
        function_1821d0(object->havok_component_index, definition->traction_min, query_results, definition->contact_count);
    for (long i = 0; i < definition->contact_count; i++)
    {
        s_206090_contact *contact = &state->contacts[i];
        if (!contact->disabled)
        {
            s_206090_contact_def *cdef = &definition->contacts[i];
            bool powered = (bool)((cdef->flags >> 1) & 1);
            vector3f friction_force = *g_4687a4;
            vector3d_from_points3d(&state->mass_center, &contact->position, &contact->lever_arm);
            cross3f_staged(&angular_velocity, &contact->lever_arm, &contact->velocity);
            vector3f_add(&contact->velocity, &linear_velocity, &contact->velocity);
            contact_count++;
            s_query_batch_result *query_result = &query_results[i];
            function_207ab0(i, arg_0, (s_vehicle_contact_result *)query_result);
            if (contact->moving_surface)
            {
                vector3d_from_points3d((point3f const *)&contact->ground_velocity, (point3f const *)&contact->velocity, &contact->velocity);
                moving_surface = true;
            }
            if (contact->compression > 0.0001f)
            {
                real normal_dot = dot3f(&contact->velocity, &contact->normal);
                contact->normal_force = state->mass * (*(real *)g_51e9c4 / definition->spring_length * contact->compression - definition->spring_damping * normal_dot);
                vector3f_scale(&contact->normal, contact->normal_force, &contact->normal_force_vec);
                vector3f impact_direction = *g_4687b0;
                if (query_result->index != NONE && contact->normal_force > g_45dbd8)
                {
                    s_havok_component *hit_component = havok_component_get(query_result->index);
                    long body_index = query_result->other_index;
                    hkRigidBody *rigid_body = havok_component_rigid_body_get(body_index, hit_component);
                    if (!rigid_body->m_fixed && rigid_body->m_motion->kind_code() != 6)
                    {
                        real max_push = g_510c54->field_2_3 * normal_dot;
                        real body_mass = MAX(1.0f, havok_component_rigid_body_get(body_index, hit_component)->m_motion->getMass());
                        real min_mass = state->mass * 0.0625f;
                        real max_mass = state->mass * 16.0f;
                        real clamped_mass = PIN(body_mass, min_mass, max_mass);
                        real push_speed = (contact->normal.k + 1.0f) * 0.5f;
                        push_speed = push_speed / clamped_mass * contact->normal_force;
                        push_speed *= push_speed;
                        push_speed = MIN(push_speed, MAX(8.0f, max_push));
                        vector3f velocity_change;
                        vector3f_scale(&contact->normal, g_510c54->rate * push_speed * -1.0f, &velocity_change);
                        hit_component->rigid_body_linear_velocity_change(body_index, &velocity_change);
                    }
                }
                vector3f forward_proj;
                real forward_dot = dot3f(&contact->forward, &contact->normal);
                forward_proj.i = contact->forward.i - contact->normal.i * forward_dot;
                forward_proj.j = contact->forward.j - contact->normal.j * forward_dot;
                forward_proj.k = contact->forward.k - contact->normal.k * forward_dot;
                if (normalize3d(&forward_proj) != g_45dbd8)
                {
                    vector3f tangent_velocity = contact->velocity;
                    vector3f normal_velocity = contact->normal;
                    real vel_normal_dot = dot3f(&contact->velocity, &contact->normal);
                    tangent_velocity.i -= normal_velocity.i * vel_normal_dot;
                    tangent_velocity.j -= normal_velocity.j * vel_normal_dot;
                    tangent_velocity.k -= normal_velocity.k * vel_normal_dot;
                    vector3f slip_velocity;
                    if (powered)
                    {
                        vector3f_add_scaled(&tangent_velocity, &forward_proj, -contact->drive_speed, &slip_velocity);
                    }
                    else
                    {
                        vector3f rolling_velocity;
                        vector3f_scale(&forward_proj, dot3f(&tangent_velocity, &forward_proj), &rolling_velocity);
                        vector3d_from_points3d((point3f const *)&rolling_velocity, (point3f const *)&tangent_velocity, &slip_velocity);
                        contact->drive_speed = (real)sqrt(length_sq3f(&rolling_velocity)) * (dot3f(&rolling_velocity, &forward_proj) > g_45dbd8 ? 1.0f : -1.0f);
                    }
                    real slip_speed = (real)sqrt(length_sq3f(&slip_velocity));
                    contact->slip_speed = slip_speed;
                    real kinetic_coeff = contact->locked ? cdef->locked_kinetic : definition->kinetic_friction;
                    real static_coeff = contact->locked ? cdef->locked_static : definition->static_friction;
                    real speed_threshold = contact->locked ? cdef->locked_threshold : cdef->speed_threshold;
                    bool locked_or_braking = contact->locked || contact->braking;
                    vector3f *selected_velocity;
                    real friction_speed;
                    if (locked_or_braking)
                    {
                        selected_velocity = &tangent_velocity;
                        friction_speed = (real)sqrt(length_sq3f(&tangent_velocity));
                    }
                    else
                    {
                        selected_velocity = &slip_velocity;
                        friction_speed = slip_speed;
                    }
                    real traction = 1.0f - PIN((definition->traction_max - contact->normal.k) / (definition->traction_max - definition->traction_min), 0.0f, 1.0f);
                    if (friction_speed > speed_threshold)
                    {
                        real kinetic_root = (real)sqrt(kinetic_coeff * 0.9f);
                        vector3f friction_dir = *selected_velocity;
                        normalize3d(&friction_dir);
                        vector3f_scale(&friction_dir, -(cdef->friction_scale * kinetic_root * traction * contact->normal_force), &friction_force);
                        contact->sliding = true;
                    }
                    else
                    {
                        vector3f_scale(selected_velocity, -((real)sqrt(static_coeff * 0.9f) * cdef->friction_scale * g_510c54->rate * traction * contact->normal_force), &friction_force);
                        static_count++;
                    }
                    impact_direction = slip_velocity;
                }
                contact->active_compression = true;
                if (cdef->distance > 0.0001f && contact->normal.k > definition->traction_min)
                {
                    real impact_scale = MAX(0.0f, contact->slip_speed - cdef->speed_threshold);
                    if (normalize3d(&impact_direction) == 0.0f)
                        impact_direction = *g_4687b0;
                    point3f impact_position;
                    point_offset_along_vector(&contact->position, &contact->normal, -(cdef->distance - contact->compression - 0.0001f), &impact_position);
                    s_impact_data impact_data;
                    impact_data.unknown00 = false;
                    impact_data.component_a = object->havok_component_index;
                    impact_data.unknown08 = 0;
                    impact_data.material_a = cdef->material_a;
                    impact_data.component_b = NONE;
                    impact_data.unknown14 = NONE;
                    impact_data.material_b = contact->material;
                    impact_data.position = impact_position;
                    impact_data.normal = contact->normal;
                    impact_data.type = i;
                    impact_data.unknown38 = false;
                    impact_data.shape.type = NONE;
                    impact_data.shape.index = NONE;
                    function_2078f0(&state->object_index, &impact_data, &impact_direction, impact_scale, contact->locked || contact->braking);
                    impact_data.unknown38 = true;
                    long impact_index = function_2078f0(&state->object_index, &impact_data, &impact_direction, impact_scale, contact->locked || contact->braking);
                    if (impact_index != NONE)
                    {
                        bool found = false;
                        for (long k = 0; k < collected_count; k++)
                        {
                            if (collected_impacts[k] == impact_index)
                            {
                                found = true;
                                break;
                            }
                        }
                        if (!found && (dword)collected_count < 32)
                            collected_impacts[collected_count++] = impact_index;
                    }
                }
            }
            else
                function_2079f0(&state->object_index, i, false);
            vector3f_add(&contact->force, &contact->normal_force_vec, &contact->force);
            vector3f_add(&contact->force, &friction_force, &contact->force);
            cross3f_staged(&contact->lever_arm, &contact->force, &contact->torque);
            vector3f_add(arg_1, &contact->force, arg_1);
            vector3f_add(arg_2, &contact->torque, arg_2);
            if (powered && contact->active_compression)
            {
                vector3f projected_friction;
                vector3f_scale(&contact->forward, dot3f(&friction_force, &contact->forward), &projected_friction);
                real magnitude = (real)sqrt(length_sq3f(&projected_friction));
                if (dot3f(&contact->forward, &friction_force) > g_45dbd8)
                    state->load_torque -= magnitude;
                else
                    state->load_torque += magnitude;
            }
        }
        else
            function_2079f0(&state->object_index, i, false);
    }
    for (long i = 0; i < havok_impact_list_count(component->unknown20); i++)
    {
        long impact_index = havok_impact_list_get(component->unknown20)->impact_indices[i];
        s_206090_impact *impact = &((s_206090_impact *)g_51ebfc->data)[impact_index & 0xffff];
        if (impact->is_secondary)
        {
            bool keep = false;
            for (long k = 0; k < collected_count; k++)
            {
                if (collected_impacts[k] == impact_index)
                {
                    for (long j = 0; j < havok_impact_list_count(component->unknown20); j++)
                    {
                        long other_index = havok_impact_list_get(component->unknown20)->impact_indices[j];
                        s_206090_impact *other = &((s_206090_impact *)g_51ebfc->data)[other_index & 0xffff];
                        if (other->contact_type != NONE && !other->is_secondary &&
                            other->material_a == impact->material_a &&
                            other->material_b == impact->material_b)
                        {
                            keep = true;
                            break;
                        }
                    }
                }
            }
            if (keep)
                impact_set_contact_from_component((s_impact *)impact);
            else
            {
                while (impact->reference_count > 0)
                    impact_release(impact_index, (s_impact *)impact);
            }
        }
    }
    return !moving_surface && definition->contact_count && static_count > (contact_count >> 1) && state->matrix.up.k > definition->traction_min;
}
