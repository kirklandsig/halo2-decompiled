// @flags /O2 /arch:SSE /Gr
// Enabled in round 185 (m3 lane 15): with 0x1f38c0 enabled since round 183 and this body enabled as written (stub
// removed), the full check loses nothing (12556 matched; 0x1c83c0, 0x1e2f50, 0x137fe0 and 0x1f38c0 MATCH; score 1828,
// 6892 of 7132 bytes). The cost below no longer reproduces; 0x1f38c0's note says what removed it.
// Earlier: BLOCKED-BY the full check (#581, batch r294): enabling 0x1f38c0 and 0x1f6090 lost matched 0x1c83c0 and
// 0x1e2f50 under whole-program optimisation; neither byte-matched then. fecheck: both behave like retail on 6/6
// in-game snapshots (0x1f38c0 takes the actor in eax; 0x1f6090 is __stdcall, 7 pushed arguments, ret 0x1c).
// The stub for 0x1f38c0 stayed then.
/* UNKNOWN_1F6090.CPP: a biped actor moving toward its current path point:
   whether the point is reached, the requests the path entry needs, the
   facing and the throttle, the path entry's own movement, a target object,
   and a pending jump */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "unknown_1e3920.h"
#include "slot_handler.h"
#include "unit_requests.h"
#include "unknown_1fa590.h"
#include "unknown_26c380.h"
#include "unknown_0259a0.h"
#include "object_markers.h"
#include "object_tag_definitions.h"
#include "path.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>

struct s_effect_owner;
struct s_type_952051;
struct s_1fb7e0_data;

/* the movement block of the actor's character (function_1e4a50) */
struct s_actor_movement_block
{
	byte flags;
	byte unknown01[3];
	real unknown04;
	real arrival_radius;
	byte unknown0c[0x1c - 0xc];
	dword marker_flags;
	real maximum_scale;
};

/* an entry of the actor's path (s_actor_view's unknown53c) */
struct s_actor_path_entry
{
	short type;
	byte unknown02[2];
	long node_index;
	short surface_index;
	byte unknown0a[2];
	s_type_c3b527 point;
};

/* a surface of the pathfinding data (0x14 bytes) */
struct s_actor_path_surface
{
	short type;
	short next;
	word unknown04;
	word first_vertex;
	word second_vertex;
	word unknown0a;
	byte flags;
	signed char types[3];
	short source_output;
	short destination_output;
};

/* the arguments of the requests built here (s_unit_request after its type) */
struct s_request_move
{
	long type;
	point3f point;
	point2f direction;
	bool unknown18;
	byte unknown19[0x20 - 0x19];
};

struct s_request_vector
{
	long type;
	point3f point;
	vector3f vector;
	byte unknown1c[0x20 - 0x1c];
};

/* full 0x5c-byte collision result written by function_26d100 (through +0x5a);
   the shared result type (include/unknown_0259a0.h) is all of it */
struct s_collision_result_1f6090
{
	s_collision_result_1697c0 prefix;
};

struct s_request_jump
{
	long type;
	bool unknown04;
	byte unknown05[3];
	point2f direction;
	byte unknown10[0x20 - 0x10];
};

long function_1e4a50(long character_index);
long function_1e4990(long character_index);
void *function_1e4ef0(long actor_index);
bool __stdcall function_110ab0(long unit_index);
/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state function_e70b0(long unit_index);
bool function_114b60(short entry_index, short fallback_index, long unit_index, long priority, void const *extra);
point3f *function_b9dd0(long object_index, point3f *result);
void function_b9fc0(long object_index, vector3f *forward, vector3f *up);
long function_1fa7f0(void);
long function_1f5f30(long actor_index);
bool function_10f630(long object_index, long *first, long *second);
byte function_10fcd0(long unit_index, long mode, long weapon_class, long weapon_type);
long function_cbd50(long unit_index, short weapon_index);
void function_b7930(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall function_b7b40(void *creation);
bool __stdcall function_cd0c0(long unit_index, long weapon_index, short mode);
bool function_1f57f0(long actor_index, long animation, long const *target);
bool function_2967b0(long actor_index, s_type_952051 *specification,
	bool aiming, vector3f *direction, bool *has_aim_position, point3f *arg_0e6828);
real function_30bf0(vector3f *v);
real normalize2d(point2f *v);
long function_1469f0(real seconds);
void function_26c180(long actor_index);
bool function_26bf10(long object_index);
bool function_210770(short output_index, vector3f const *vector, vector3f *out);
point3f *function_210850(s_type_c3b527 const *point, point3f *out);
void function_e64e0(vector3f const *reference, vector3f const *direction, vector3f const *fallback,
	bool three_dimensional, vector3f *result, short *axis_index);
void function_1f40b0(long actor_index, real *stopping_distance, real *round_trip_distance);
bool function_1f58c0(long actor_index, vector3f *facing, short *unknown);
bool function_1f9240(long actor_index, s_path_settings *settings);
bool function_26f2d0(point3f const *start, point3f const *end, s_path_settings const *settings);
bool function_1f8160(long actor_index, signed char const *types, point3f const *target, bool force);
bool function_2702a0(long actor_index, long mode, long set, long target_mode, long target_set,
	point3f const *position, vector3f const *forward, point3f *out_position,
	long *location, vector3f *out_forward, long *node_index);
void function_1fa600(vector3f *vector, long flags);
long function_26d100(vector3f const *up, point3f const *point, long *unknown, s_collision_result_1697c0 *collision);
bool __stdcall function_1f7c70(long actor_index, short type, bool allow_jump, vector3f *direction_out,
	short *type_out, vector3f *movement_out);
bool function_26fc80(long actor_index, long object_index, real distance, void *path, point3f *point);
void function_1f9450(long actor_index, long value);
bool function_1f50e0(long actor_index);
bool function_1fb7e0(short type, long actor_index, s_1fb7e0_data const *data, long target_index, long unknown);
void function_1e4260(long actor_index);
union vector2f;
extern vector2f *g_468778;

/* a jump that is pending for the actor (from its 0x464) */
struct s_actor_path_jump
{
	bool pending;
	bool unknown01;
	bool has_direction;
	byte unknown03;
	point2f direction;
	real minimum_distance;
	real maximum_distance;
};

/* the current action of a unit (at the offset in the unit's 0x346) */
struct s_unit_action_view
{
	byte unknown00[0x36];
	short value;
};

/* marks a jump pending along a direction */
static inline void actor_path_jump_pending(s_actor_path_jump *jump, point2f const *direction, real distance)
{
	jump->pending = true;
	jump->has_direction = true;
	jump->direction = *direction;
	jump->minimum_distance = distance;
	jump->maximum_distance = distance;
}

// score 1509 (was 1536): exact 7132/7132 B and frame 0x1ac (retail 0x1b0) with the full 0x5c collision result and
// case 1/6's retail `moved` CFG (crossing falls into `if (moved)`, jump arm sets `moved = true`). Still differs: the unit action
// read (retail adds the state offset before the read); the move requests (retail copies point and forward as dwords);
// the facing switch (retail switches on the range-tested override value with no bounds check and merges the four
// identical store tails); case 1/6's layout (retail lays the crossing and jump arms after the facing block and re-tests
// the move result after the crossing arm, threading only the jump arm); the target-object block (retail tests the
// target index twice and lays the block after the switch); the jump record copy at the end (retail loads ahead of the
// stores, as for a record of four reals, which the actor field at 0x468 is not typed as). Tried (r348): the rotation
// helper forceinline 1634; plus the post-transition vector as a ternary 1609; plus the jump helper
// forceinline 1704; plus case 1/6 with the crossing arm falling into a `moved` re-test and `moved = true` after the
// jump 1715, with the ternary 1687; `lined_up` as a ternary 1609 (same code), the lined-up test written in the `if`
// 1615; the last request as one call with a `? 0x28 : 0x27` code 1609 (same code); every facing case setting all three
// components 1709, with `switch (override_axis)` 1701, plus the jump helper forceinline 1624 (7116 B).
// M3 lane 7 r268 (fast, then plain with the 43 matched callees and 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0: all MATCH):
// the file-local rotation copy replaced by the existing shared axis turn (include/axis_rotation.h, which 0x2551f0 calls
// for the same turn about the same axis): it is now expanded in place as in retail, 1602 (7116 B). Left: the frame
// (0x19c against 0x1b0; retail gives the turn's sine and cosine slots of their own and keeps 16 more bytes between the
// collision record and the object creation record), the turn's operand order, and the items above. On 1602: both move
// requests' direction as a point2f copy (retail copies them as dwords) 1626 (7092 B: those blocks become retail's, the
// turn's operand order moves); the jump request's fallback direction as a point2f copy of the facing 1618 (the tail
// becomes retail's, the turn moves); both 1634; the facing switch with an `__assume(0)` default (no bounds check, as in
// retail, but every case shares one store tail where retail keeps case 0's own) 1723 (7000 B); with each case storing k
// as well 1719.
// The path query writes through collision+0x5a. The complete 0x5c result, as a prefix with its tail or
// as the producer's type, scores 1602/1602 and gives a 0x1ac frame against 0x1b0. The typed AI block alone
// and with the complete result score 1602/1602. Separate node-up, converted-normal output, or both give
// 1603/1608/1608. Named sine/cosine, real trig calls, or named trig with both vectors give 1602/1614/1608.
// The point-pair helper at the object, marker, both, or both with the full collision gives 1602/1614/1614/1614.
// Sharing the world direction, sector direction, result, or all three between the two traces gives
// 1599/1614/1610/1650. Turning the live heading and restoring it on rejection gives 1600. Committing the
// clear trace first gives 1602. Carrying the facing result, deferring it, or revoking admission gives
// 1603/1616/1617. The state getter at path entry, at the movement veto, or at both gives 1602/1610/1610.
// With the complete collision destination, the shared world direction gives 1595 and the restored heading
// gives 1596. Both have the retail 0x1b0 frame and first differ at +0x13 on the actor-table load. The
// restored heading also puts both trace results at ESP+0x68. Both forms are held as patches.
// Looking up the character before retaining the actor gives retail's indexed load and LEA, 1607. Reading
// both axes before the lookup gives 1603. Copying the heading before rotating gives 1718, setting each axis
// through the vector setter 1723, direct dispatch with automatic facing in default 1740, or 1716 with a
// forward copy. Shared request storage gives 1614, the position query into the payload 1648, one send 1731,
// and a sixteen-byte jump copy 1626. The lookup with the full collision gives 1607. Adding the saved heading
// gives 1582 at retail's 7132 bytes and 0x1b0 frame, first +0x3f. Swapping the two axis reads gives 1579,
// first +0x55: the selected axis is at ESP+0x30 instead of +0x3c. Renaming the override alone gives 1582
// on the saved-heading form. NOT kept: declaration and read order. The retail-length forms are held as patches.
// Splitting the inactive axis, facing, or both scored 1621/1638/1575. The paired
// split emitted 7160 bytes. NOT kept: length. A separate automatic-axis output scored 1602 at 7132
// bytes. Staging the automatic vector and axis scored 1544 at 7144 bytes, also
// 1544 with the full collision record (frame 0x1ac). NOT kept: one-use outputs.
// Reusing the saved facing for zero length scored 1610, the fallback normalizer
// with the actor or saved facing 1835/1836, in-place throttle scaling 1610, and
// automatic-first dispatch 1602. An active axis and facing used through throttle
// scored 1604 with either collision extent. Retail passes the final facing slots.
// M3 lane GB r61 (27 fast trials across 3 batches + plain check with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0 all MATCH;
// control 1602 at 7116/7132 B, al 585, mk 340): kept 1602 -> 1536 (7136/7132 B, 1669/1673 insns, al 501, mk 295; plain
// check agrees): split the unit-action and mode veto `||` into separate `if` / `else if` arms (retail 0x1f6817..0x1f6849;
// alone 1598, al 568, mk 325), switched the facing dispatch to `switch (override_axis)` (alone 1614, al 547; with split
// veto 1590, al 525, mk 315), typed `s_request_move`'s direction as `point2f` for both 0x22 dword copies (with split veto +
// switch 1542, 7140 B) and copied the 0x30 jump fallback direction as `point2f` (with split veto + switch 1586; all four
// 1536). Left: frame 0x19c vs 0x1b0, unit-action `add` offset, pending-animation CFG, case 1/6 layout and 16-byte jump
// copy. Also tried: pending-animation 1-bool/2-bool retail CFG 1630/1630 (with split veto 1657/1658, mk 302/300); unit
// actions pointer local + split veto 1598 (same code); direct jump-pending stores removing the un-inlined helper 1633 (al
// 543; both jump sites match retail verbatim); case 1/6 `if/else` wrapping with `moved = true` and ternary/if-else 1641/1616
// (no-`sete` form 1646, with direct jump 1608, combined with all five 1689/1697, + full 0x5c collision 1689 at fr 0x1ac, +
// dword/16-byte copies 1661 at al 479, mk 289); `bool moving = false` with split veto 1544 (not kept: retail 0x1f6d16 keeps
// the `else` store); 16-byte jump copy on 1590/1536 bases 1574/1578.
// M3 lane GB r64 (19 compiled fast trials across 2 batches + plain full-LTCG confirmation over all 12 matched peers,
// callees, and flippers 0x185be0, 0x1c4590, 0x24cf66, 12/12 MATCH; control 1536 at 7136/7132 B, fr=0x19c, al=752,
// mk=596): KEPT 1536 -> 1509 (-27 pts, exact 7132/7132 B, fr=0x1ac): full 0x5c-byte collision result for 0x26d100
// (alone 1534, fr=0x1ac, al=751, mk=594) + case 1/6 retail `moved` CFG (`else if (crossing)` clears unknown5d0 without
// early break, `else` sets `moved = true`, and `if (moved && entry->type == 6 && !actor->unknown264)`; alone 1509 at
// 7132 B; wrapped `if (moved) if (...)` ties 1509). Other trials on 1536 / 1509: case 1/6 no-sete ternary 1539 (+ moved
// 1511, + full coll 1510); direct jump-pending stores 1652 (+ case 1/6 1660, + full coll 1660); full coll + prologue
// block-first lookup 1555 (7132 B); full coll + 1-bool pending anim 1588; target double-test via current->unknown5ac
// 1600 (al=731, mk=573; + full coll + case 1/6 1591); full coll + named sine/cosine locals 1534 (al=748, mk=589);
// facing switch k inside each case 1680 (7040 B); on 1509: post-transition ternary 1618 (7096 B), last request ternary
// 1596 (7116 B).
// M3 lane GB r66 (33 compiled fast trials across 3 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590,
// 0x26d100 all MATCH; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 1696/1698 insns, al=839, mk=634; body unchanged):
// on the 1509 base (with full 0x5c collision), sharing `probe_dir` between weave and second trace reaches retail's
// 0x1b0 frame and drops aligned diffs (`1570`, `7148 B`, `+0x13`, `al=713`; + prologue block-first `1578` at `+0x36`;
// + swapped axes `1575`; + named sin/cos drops back to `fr=0x1ac` `1511`; saved-heading + block-first `1503` at `7148 B`,
// `+0x36`, `fr=0x1b0`, alone `1580`). Making `actor_path_jump_pending` `__forceinline` scores `1492` (`mk=622`, `7208 B`,
// NOT kept: length moves away from 7132 B; + shared `probe_dir` `1681` / saved-heading `1694` / + double target `1680`,
// + 16-byte jump copy `1638` at `7192 B`, + shared `probe_dir` + 16-byte jump copy `1494` at `7216 B`, `fr=0x1b0`,
// `al=738`). Combining `__forceinline actor_path_jump_pending` + `facing.k = v.k` inside each switch case (`1628` at
// `7092 B`, `mk=604`; `facing.k` alone `1711` at `7008 B`; + `case 0: facing = v` `1611`/`1598`; + `unit_action_get`
// `1628`; + shared `probe_dir` `1597`, + block-first `1596` at `fr=0x1b0`, `+0x36`, `al=653`) + retail pending-animation
// `cancel` CFG (alone `1619`, + `__forceinline` jump `1696`, + shared `probe_dir` + block-first `1611`) hits `1574` at
// exact `7132/7132 B` (`1695/1698` insns, `al=817`, `mk=579`), `1474` with shared `probe_dir` + block-first (`7144 B`,
// `al=821, mk=595`), and `1479` with 16-byte jump struct copy (`7120 B`, `al=808, mk=575`; jump copy alone `1604` at
// `7108 B`; all NOT kept: individual parts regress and sub-1509 combos move length off 7132 B). `unit_action` paren add,
// inverted weave `if`, and `case 5` before `case 1/6` all tie `1509` (same code).
// M3 lane 12 r230 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590 and 0x26d100, all MATCH; control 1509,
// aligned 837, stack-masked 574, register-masked 370): the facing switch with every case setting all three members
// (case 0 member by member) and an `__assume(0)` default, with the jump helper `__forceinline`, gives retail's switch
// exactly (no bounds check; case 0 keeps the k load and the three stores, cases 1-3 jump back into it; only the i/j
// register pair is swapped) and retail's 0x1b0 frame: 1625 (7096 B, aligned 740/621/321); the same without the
// `__forceinline` 1707 (7012 B, 669/546/336); case 0 as an aggregate copy 1610 (7112 B; integer moves where retail
// copies floats), without the `__forceinline` 1698 (7028 B); the default alone re-measured 1712 (7008 B, frame 0x1b0,
// the shared tail in case 3), with the `__forceinline` 1630 (7092 B, 738/618/325); the `__forceinline` alone
// re-measured 1492 (7208 B, frame 0x1ac, 888/594/342). Left on the 1625 form: retail keeps a zero in ESI through the
// pending-animation block (stores and compares read it), re-reads the 0x6cc flag before setting 0x44d, and stores the
// 0x6d1 result from two arms; the case 1/6 move CFG. Body unchanged.
// M3 lane 12 r232 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590 and 0x26d100, all MATCH; control 1509):
// LEAD: the input direction through the existing normalize3d (one return, the length zeroed in its else arm; with
// normalize3d.h included) in place of normalize_inline gives retail's normalize block and radius test instruction for
// instruction (the length stays in XMM2 for the radius test and is not stored twice; the head's differences fall
// from 58 to 40), but 1581 overall (7112 B): the shared axis turn's operand order loses an instruction and the
// later blocks shift. The include alone 1509 (same code); with the override axis declared first 1579. The override
// axis declared first alone 1507 (retail's load order, homes unchanged); the 0x6d1 flag of the first arm set by an
// if/else 1562 (its true store merges with a later arm's). Body unchanged.
// M3 lane GD r11 (28 compiled fast trials across 3 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590 and
// 0x26d100 all MATCH; control 1509 at 7132/7132 B, fr=0x1ac, al=567, mk=352; body unchanged): pending-animation block
// rewritten with `bool play = false; if (!actor->unknown6cc) play = true; else { ... }` clearing 0x6c8/0x6cc on invalid
// arms and ending `if (play) { ... } else if (actor->unknown6cc) actor->unknown44d = true;` matches the entire
// pending-animation and veto block verbatim (including retail's `xor esi, esi` zero register and 0x6cc re-read: 1620,
// al=535, mk=325; with `valid` bool 1614, al=550; with `play = !unknown6cc` 1624, al=543). `__forceinline` jump helper
// taking `point2f const *` matches retail's integer moves at both jump sites: alone 1491 (7192 B, mk=336; NOT kept: +60 B
// off retail length); with pending-animation CFG 1684 (mk=304); + facing `k` per case 1585 (mk=283); + `normalize3d` 1586
// (mk=275); + no-sete `lined_up` ternary + `if (moved) if (...)` 1585 (al=468, mk=272); + `current->unknown5ac != NONE`
// target double-test **1553** at exact 7132/7132 B and 1685/1685 insns (al=447, mk=260, -120 aligned / -92 masked; held as
// a patch). Also tried: case 1/6 `if/else` without `break` 1523 (no-`lined_up` ternary 1520, + pending CFG 1614, +
// `__forceinline` jump 1667/1710); `rotate_vector_170d70` 1596 (+ `normalize3d` 1581); `switch (override_axis)` with
// automatic facing in `default:` 1724 (+ pending CFG 1678, + jump 1610); shared vector helpers 1596; `jump_p2f` +
// facing `k` 1645 (+ `normalize3d` 1637); pending CFG + facing `k` + `normalize3d` 1655.
// M3 lane 12 r234 (H2M_FAST with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590 and 0x26d100, all MATCH; control
// 1509). Reading: retail shares one 0x27/0x28 request call at the end of the request block and lays the 0x27 arm
// first (`mov ecx, 0x27; jmp` at both 0x27 sites, 0x28 falling into the call), as one call with a chosen code would;
// ours lays the 0x28 arm first and merges the first site into the 0x27 arm. Forms: the last request as one call with
// `? 0x28 : 0x27` 1596 (7116 B: the request block is the same code, only the axis turn's operand order moves); the code
// in a local set by the test 1561 (7132 B); the test negated with the 0x27 arm first 1509, the action read as `unit +
// 0x36 + offset` 1509, the surface test with no first pointer local 1509 (the same code each). Body unchanged.
// M3 lane GA r79 (38 compiled untried fast trials across 3 batches + full-check confirmation; all 6 core peers and 4
// matched rotate_direction callers MATCH throughout; control 1509 at 7132/7132 B, fr=0x1ac, +0x2, al=1225, mk=431):
// best form 1322 (held by machine 3: the jump helper's __forceinline is a match-only form, and without it 1611;
// 7136/7132 B, 1699/1698 insns, 1673/1673 code insns, !! 1318, al=1133, mk=328):
// the existing shared 3-D normalize helper, existing matched cross-TU rotate_direction (src/unknown_1eb8a0.cpp),
// prologue block lookup ahead of actor, pending-animation valid/play + `else if (actor->unknown6cc)` veto CFG,
// __forceinline point2f const * actor_path_jump_pending, per-case facing.k = v.k, inline lined-up ternary (dropping 1-use
// lined_up local), and current->unknown5ac != NONE double test. Every active piece ablates cleanly on 1322 (no block-first
// 1566, no lined-up ternary 1535, no current->unknown5ac 1571, no shared normalize 1578, no per-case facing.k 1670, no
// pending-anim CFG 1591, no __forceinline jump 1611; redundant nested `if (moved)` dropped with identical 1322). Also
// tried: rotate_direction / rotate_vector_146320 alone 1596/1596 (7116 B); typed unit action struct 1509; 16-byte jump
// struct copy alone 1604 (on 1322: 1561 at 7120 B, mk=318); shared 0x27/0x28 request code on 1322: 1535 at exact 7132 B
// (mk=307; + jump16 1564); shared probe_dir on b3_t03 + block-first + rotate_direction/rotate_vector_146320 1380/1380
// (7176 B, mk=314; without the shared normalize 1622); zero-sete case 1/6 if/else alone 1572 (on 1322: 1558, on 1380: 1599).
// Body unchanged (the 1322 form is held).
// M3 lane GB r78 (16 compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590 and
// 0x26d100 all MATCH; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, al=996, mk=791; body unchanged): deleting the
// un-inlined one-caller `actor_path_jump_pending` helper and writing direct `point2f` + 2 `real` inline stores (as
// `0x1f5560` and retail `0x1f6e64`/`0x1f7524`): alone 1638 (7196 B, mk=733); on GA r79's clean parts (`normalize3d`,
// `rotate_direction`, block-first prologue, pending-anim `play` + `else if (unknown6cc)` veto CFG, per-case `facing.k`,
// inline lined-up ternary, `current->unknown5ac != NONE`) 1535 at exact 7132/7132 B (al=800, mk=661; without block-first
// 1553; with 4-real stores 1569 at 7152 B; + 16-byte jump copy `s_type_c3b527` 1564 at 7116 B); + shared `0x27`/`0x28`
// request ternary hits 1336 (-173 pts, 7140/7132 B, al=794, mk=683, NOT kept: length +8 B off 7132 B and individual parts
// regress; same 1336 with swapped unit-action offset add or nested case 1/6 `else { if (crossing) ... }`; + 16-byte jump
// copy 1561 at 7120 B; with `0x27`-first local 1454 at 7144 B); + `default: __assume(0)` on facing switch recovers exact
// retail `0x1b0` frame and `+0x36` (1550 at 7136 B, mk=577; + 16-byte jump copy 1547 at exact 7132/7132 B, mk=596; +
// `0x27`-first local 1536 at exact 7132/7132 B, mk=604, same with nested case 1/6; + ternary 1554 at 7140 B; + both 1557
// at 7120 B). Left: case 1/6 `if (moved)` layout (`0x1f7423..0x1f756f`) and weave rotation schedule.
// w5c r1327 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590 and 0x26d100, all MATCH; control 1509,
// 7132/7132 B): the score is a positional compare (check.py pairs ours and retail instruction by instruction), so it
// counts every row after a net count drift. Most of the 1509 sits after the case 1/6 layout (retail lays the
// continuation after the lined-up test before the join, with the target block after it; ours puts the join straight
// after the fail arm and the continuation after the target block's first 29 instructions: 54 calls before the target
// block against retail's 61) and in the stack-slot order (retail, low to high: v, throttle, block, axis, last,
// threshold, distance, facing, entry, scale, override; ours has block and axis below throttle, distance below
// threshold). Tried, none kept: declarations with facing/throttle first 1543, reversed 1547 (slots barely move); case
// 1/6 as `if (!lined_up || ...) { actor->unknown5d0 = false; } else { ... }` with no break 1523 (layout unchanged);
// radius clamp as `if (field > 0.05f) radius = field; else radius = 0.05f` 1593 (7120 B); direct jump stores at the
// first site only 1609, at the second site only 1608 (both 7160 B).
// M3 lane 13 r206 (H2M_FAST on the function alone; control 1509 at 7132/7132 B, 839 aligned rows; body unchanged).
// Of 1449 positional rows only 10 differ in a frame offset alone and 72 in registers alone; the rest is drift. Tried:
// the last request as one call with `? 0x28 : 0x27` 1596 (7116 B, the request block is our code again, the axis turn's
// operand order moves); the same with the negated test and the 0x27 code first 1596 (same code); the request action
// read through the existing unit-action accessor 1510 and through a `short const *` to the action record 1510 (both
// keep our folded `[edx + eax + 0x36]` load; retail's `add` form is not from the pointer's type); the veto test
// through the accessor 1592 (7120 B). Reading: retail's two 0x27 sites each keep `mov ecx, 0x27; jmp` into one shared
// `push ebx; call`, with 0x28 falling into it; ours merges the first site into the last 0x27 arm whole, so the first
// test's second jump is inverted; retail also keeps a zero in ESI through the request and pending-animation blocks
// (`mov [ebp + 0x5d6], si`, `cmp [eax + 0x36], si`), where ours uses immediates.
// M3 lane GB r82 (32 compiled untried fast trials across 3 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 all MATCH throughout, plus 0x137fe0 MATCH in control; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77
// calls, al=567, mk=328; body unchanged): standalone on 1509: negated `if (!function_210770(...))` 1509 (same code),
// facing `case 3:` as `default:` or `case 3: default:` (no `__assume`) 1677 each (7040 B), full no-break `case 1/6`
// `if/else` wrapping both `node_index` and inline `lined_up` 1511 (7132 B, mk=325), `if (!wait) ... else if
// (actor->unknown6cc)` 1591 (7140 B), single-bool `done` pending-animation CFG (clearing `6c8/6cc` once under `if (done)`,
// calling `0x1f57f0` on both play paths) 1592 (7144 B, al=559). Re-measured GB r78's clean 9-piece bundle (`normalize3d`,
// `rotate_direction`, block-first prologue, pending-anim `play`/`else if (6cc)`, direct inline `point2f`+2-real jump
// stores, per-case `facing.k`, inline `lined_up` ternary, `current->unknown5ac != NONE`, shared `0x27`/`0x28` ternary):
// 1336 (7140/7132 B, fr=0x1ac, 77/77 calls, al=453, mk=257; NOT kept: +8 B off 7132 B and individual pieces regress).
// On 1336: `if (!function_210770)` 1336 (mk=256), inverted `0x27`-first ternary 1336, full no-break `case 1/6` 1336;
// dropping `current->unknown5ac` 1571 (7112 B), dropping block-first 1571 (7136 B), `case 3` as `default:`/`case 3:
// default:` 1581 each (7168 B: lowers switch to cmp chain); replacing pending-anim with `if (!wait)` 1576 (7112 B,
// al=536; `play || !wait` 1576 at al=487; + short/direct `surface_index` 1582/1575; + 16-byte tail copy 1589; - req
// ternary 1581; + shared `direction` 1575 at 7152 B; + `!crossing` first 1572; + `if (!moved)` 1580; + `rotate_vector_146320`
// 1580; + `!function_210770` 1576); replacing pending-anim with single-bool `done` removes the 13-byte duplicate clear
// and matches `0x1f67cb..0x1f67ee` verbatim, but drops `xor esi, esi` and shortens to 7116/7132 B (1568, al=480, mk=290;
// - req ternary 1580; + short/direct `surface_index` 1571/1569; + `!crossing` first 1562 at al=471, mk=270; + shared
// `direction` 1576; + 16-byte tail copy 1592). Left: keeping `xor esi, esi` with the single clear, bounds-check-free
// facing switch without `__assume(0)`, and `case 1/6` `if (moved)` layout (`0x1f7423..0x1f756f`).
// M3 lane GA r85 (24 untried fast trials across 3 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100
// all MATCH throughout, plus 0x137fe0 MATCH in control; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls,
// al=567, mk=352; body unchanged): standalone on 1509: `play`+`done` single-clear pending-anim 1591 (7140 B, `esi=0`),
// 5-clear tail-merged pending-anim (`else if (unknown6cc)`) 1582 (7140 B, `esi=0`, `clr=1`), `play`+`valid`
// (`if (play) { call; clear; } else if (!valid) { clear; } else if (unknown6cc) 44d=1;`) 1603 (7156 B, `esi=1`,
// `clr=1`); false-first `unknown6d1` `if/else` 1562 (7132 B); `vector3f_add` for last-point `target` 1596 (7116 B,
// al=562: matches all 9 insns `0x1f7a30..0x1f7a68` verbatim; `position.x + input->i` alone 1509); `short`/`direct`
// `surface_index` 1513/1565 (7132 B); `switch (axis)` facing 1591 (7120 B); `case 1/6` `if/else` around `node_index`
// 1509 and nested `else { if (crossing) }` 1509 (same code); `long action_offset` at both `0x346` sites 1592 (7120 B).
// On GB r78's clean 9-piece `1336` lead (re-measured 1336 at 7140 B, `al=453, mk=252, esi=1, clr=2`): **`play`+`valid`**
// resolves the `xor esi, esi` vs single-clear cliff, hitting **exact `7132/7132 B`** with `esi=1` and `clr=1` (matching
// all 66 insns `0x1f66b0..0x1f67f2` verbatim; positional 1552, `al=518, mk=270` from removing the 2 duplicate-clear
// insns; + false-first `unknown6d1` 1570 at 7112 B, + `vector3f_add` 1559 at 7120 B); `play`+`done` 1576 (7112 B,
// `esi=0`; + `6d1`+`pos` 1575, + 16B jump copy 1589, - req ternary + `6d1`/`pos`/`short` 1575 at `al=474, mk=274`);
// 5-clear tail-merge 1566 (`esi=0, clr=1`; plain `else` 1583 at `al=483, mk=279`; + `vector3f_add`+`6d1` 1587; + 16B
// jump 1578). Body unchanged.
// M3 lane 1 r220 (H2M_FAST with 0x26c590 and 0x1f38c0, both MATCH; control 1509 at 7132 B). Reading from an aligned
// count: main's facing switch is 20 instructions longer than retail's (each case keeps its own copy of the store tail
// and a bounds-failed path), which happens to offset a deficit of 16 instructions built up before it (the shared 0x27
// request site, the unit-action add, the two-arm 0x6d1 store, the 0x6cc re-read, the weave rotation); with an
// `__assume(0)` default the switch has retail's shape and count (no bounds check, stores sunk into one tail; only the
// tail sits under case 3 where retail keeps it under case 0), but the deficit before it then shifts every later row:
// 1712 (7008 B). Both trace calls: retail reads the sector index into EDI after the 0x210770 call and before calling
// 0x1fa7f0, then pushes, as for a callee it must assume writes memory; this build calls 0x1fa7f0 between the pushes
// and reads the index after it, even with the index and the pathfinding pointer read into locals first (diagnostic,
// one-use locals, 1493), so the order follows what the link knows of 0x1fa7f0 at this caller, not the source (the
// matched 0x1b2770 calls it between the pushes as this build does). Forms: both trace calls through the header's
// legacy-order overload 1507 (7120 B, same call code); the weave test's comma written as a nested `if` with its own
// `else` clearing 0x6fa 1592 (7120 B, the two clears no longer merge); the `__assume(0)` default with the last request
// as one call choosing 0x28 or 0x27 1716 (7004 B). Body unchanged.
// M3 lane GA r88 (25 compiled untried fast trials across 3 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 MATCH throughout; control 1509 at 7132/7132 B, +0x2, al=567, mk=328; body unchanged): on 1509, `case 1/6`
// `!moved` first 1508 (7132 B, -1 under keep bar), two `if`s 1591 (7120 B), `!crossing` first 1509 (`mk=304`),
// `moved || jumped` 1596 (7116 B), `if/else` lined-up without early `break` (with or without `case 5` first +
// `!function_210770`) 1579 (7132 B); 3-site turn-in-place helper plain `inline` / `__forceinline` 1727 (6976 B, 82/77
// calls) / 1592 (7120 B); facing switch `k`-per-case or `vector3f` assigns 1711 (7008 B), `facing.k = v.k` before
// switch 1658 (7060 B). On GA r85's clean `play`+`valid` base: `!moved` first 1543 (7132 B, `al=446, mk=252`), two
// `if`s 1559, `!crossing` first 1551 (7132 B, `mk=248`), `moved || jumped` 1559 (7120 B), `moved | jumped` 1556,
// nested `else` 1552 (7132 B), `if/else` lined-up + `case 5` first 1569 (7116 B), plain `inline` turn helper 1702.
// On GB r78's clean `1336` base: `moved || jumped` hits exact 7132/7132 B and 1685/1685 insns (`77/77` calls,
// `al=435`, `mk=246`, positional 1535); `if/else` lined-up (alone or + `case 5` first + `!function_210770`) 1558
// (7148 B), + `vector3f_add`/16B jump/`actor->unknown5ac` 1561 (7120 B), nested `surface` `if/else` 1549 (7132 B);
// two `if`s + turn helper 1685. Body unchanged.
// M3 lane 7 r282 (fast screen with 0x1f38c0 and 0x26c590, MATCH each run; control 1509): the arrival radius as one
// ternary 1593 (7120 B); the mode veto's unit index through the actor local in place of the two accessor reads 1598
// (7104 B); the facing dot test through dot3f 1596 (7116 B); the zero-length fallback copying `facing` (the same value)
// 1592 (7120 B); `last` as `index + 1 == count` 1510. Body unchanged.
// M3 lane 11 r219 (fast screen with 0x1f38c0 and 0x26c590, MATCH each run; control 1509): the input direction through
// normalize3d re-measured 1581 (7112 B; the head then matches up to the unit action read); the action read through a
// named state pointer (`unit + *(short *)(unit + 0x346)`, retail adds the offset before the read) 1510 (still folded
// into one address), with normalize3d 1581; on that, the last request through a code local (`request = 0x27; if (...)
// request = 0x28;` then one call; retail's 0x28 block falls into the shared call) 1546 (the 0x27 load is hoisted ahead
// of the tests); the code local alone 1515. Body unchanged.
// M3 lane GC r26 (10 compiled untried fast trials with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100 MATCH
// throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls, al=395, mk=213; body unchanged): facing
// `case 0: default:` 1739 (6980 B, lowers switch to `dec`/`je` chain) and `if`/`else if`/`else` chain 1733 (6988 B,
// `cmp`/`jne` chain); `entry->type` as `if (type == 5) ... else if (type == 1 || type == 6)` 1554 (7152 B, 80 calls),
// `if (type == 1 || type == 6) ... else if (type == 5)` 1549 (7152 B, 80 calls), standalone `case 5:` first in switch
// 1509 (same code); inline `lined_up` ternary on 1509 drops `mk 213 -> 195` (`1511` at exact 7132/7132 B, removes
// `sete al; test al, al`); combining `if (type == 1 || type == 6)` + inline `lined_up` 1499 (7152 B, 80 calls, NOT
// kept: length +20 B off 7132 B and parts regress; + inline direct jump stores 1673 at 7224 B, 78 calls); parenthesized
// unit-action offset add 1509 (same code); `byte *action_block` local at both `0x346` sites 1592 (7120 B). Body
// unchanged.
// M3 lane GD r33 (27 compiled untried fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 plus 0x137fe0 and all 4 rotate_direction callers MATCH throughout; control 1509 at 7132/7132 B, +0x2,
// fr=0x1ac, 79/77 calls, al=703, mk=429; body unchanged): on GA r85's clean `play`+`valid` base (`1552`, 7132 B,
// 77/77 calls, al=624, mk=349): `bool moved = false; if (function_1f8160(...)) { ... moved = true; }` drops to 1470
// (7136 B, al=520, mk=322, NOT kept: +4 B off 7132 B and standalone on 1509 regresses to 1537; + case 5 scale/short
// surface 1496 at 7140 B); boolean `||` lined-up condition (`(unknown5d0 && dot > 0.95) || (!unknown5d0 && e70b0 == 5)`)
// with `if/else` or early `break` removes `sete` and moves the target-object block out of `0x1f731c` (1552 at 7132 B,
// al=598, mk=319; with `moved = false` 1559 at 7144 B, + case 5 scale/short 1556 at al=511; standalone on 1509 1579);
// separate `if (moved)`/`if (!moved)` 1559 (al=567, mk=318; on 1509 1591); `!moved` with `!crossing` first 1543 (al=538);
// `if (moved)` outer 1552 (same code); split lined-up/surface `break` 1557 (78 calls); `function_e70b0` at both `0x346`
// sites inlines cleanly (77/77 calls, still folds `[edx+eax+0x36]`, 1559 at al=608, mk=336; on 1509 1592); case 5
// `request.point` before `type` + `vector3f_scale` + `short surface_index` 1555 (7132 B, al=582, mk=320; on 1509 1592);
// `unknown622 = true` before 16B jump copy + `vector3f_add` 1572 (7108 B, mk=344; `622`-first on 1509 1604); named
// `sine`/`cosine` for `rotate_direction` 1552; `override_axis` first + `unknown6d1` `if/else` 1568; negated `0x27`-first
// `if/else` 1559 (al=615, mk=338; + `moved = false` + boolean `||` 1559). Body unchanged.
// M3 lane GD r36 (21 compiled untried fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls; body unchanged): on GB
// r78's clean 9-piece `1336` lead (repro 1336 at 7140 B, 77/77 calls, al=757, mk=267, target block at O[1128] inside
// case 1/6): boolean `||` lined-up (`break` or `if/else`) moves the target-object block out of `0x1f731c` (`O[1224]`)
// at 1558 (7148 B, al=848, mk=316; + `moved || jumped` 1558 at al=820; + `!function_210770` 1558 at al=843; + separate
// `if (moved)`/`if (!moved)` 1554 at 7144 B, al=789, mk=302; + `bool moved = false` 1555 at 7156 B, al=694, mk=301,
// same with `case 5` first; `bool moved = false` with ternary lined-up 1544 at 7152 B, al=737, mk=287); `play`+`valid`
// with `moved || jumped` 1559 (7120 B, mk=285) or with boolean `||` + `moved = false` + `!function_210770` 1559
// (7144 B, al=743). Batch 2 on `1336`: negated `0x27`-first `if/else` 1535 at exact 7132/7132 B and 1685/1685 insns
// (al=763, mk=261; on `play`+`valid` 1559 at 7120 B; + `moved || jumped` 1552 at 7132 B); `short` / direct `surface_index`
// 1370 (7140 B, 1698/1698) / 1455 (7144 B, al=755, mk=264, still hoists `surface_index * 20` before `0x1fa7f0`);
// `if (!(dot > threshold)) moving = false;` 1526 (7140 B, moves target block out to O[1239]; + `neg_if_27` + `vector3f_add`
// 1527; on `play`+`valid` + `vector3f_add` + `jump16` 1576 at 7108 B); `vector3f_add` (`vector_products.h`) 1535 at
// exact 7132/7132 B and 1685/1685 insns (al=742, mk=268); 16-byte jump copy with `unknown622 = true` first 1559 at
// exact 7132/7132 B. Body unchanged.
// M3 lane GD r38 (12 compiled untried fast trials with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100 MATCH
// throughout, plus 0x137fe0 MATCH in control; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls; body
// unchanged): standalone on 1509: `case 1/6` `if (!moved) { if (crossing) ... else ... } else *movement_out = *g_4687a8`
// 1508 (`7132 B`, `-1` under bar, `al=888, mk=356`), separate `if (!moved && !crossing)` 1509 (same code), `byte moved`
// with nested `if (moved) { if (entry->type == 6 && !actor->unknown264) ... }` 1509 (same code), `long override_axis`
// with `override_axis < 4` 1588 (`7108 B`, still keeps switch `cmp/ja` bounds check), `real radius = 0.2f` default 1636
// (`7132 B`), typed `s_unit_action_block` at both `0x346` sites 1592 (`7120 B`, still folds `[edx+eax+0x36]`). On GB
// r78's clean `1336` base: separate `if (!moved && !crossing)` 1336 (`7140 B`, same code), `!moved` with `crossing` first
// 1365 (`7140 B`), `long override_axis` with `< 4` 1562 (exact `7132 B`, `al=734, mk=261`, merges case 0..3 store tails
// while keeping `cmp/ja`), `action == 5` `request.point`/`direction` before `type` + `radius = 0.2f` 1637 (`7136 B`). On
// GA r85's clean `play`+`valid` base: separate `if (!moved && !crossing)` 1552 (`7132 B`), `!moved` + `byte moved`
// nested `entry->type == 6` 1543 (`7132 B`, `al=732, mk=267`). Body unchanged.
// M3 lane GD r41 (14 compiled untried fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls, al=1193, mk=358; body
// unchanged): standalone on 1509: `case 1/6` boolean `||` lined-up + `moved || jumped` 1583 (`7136 B`, un-splices
// `0x1f731c` target block to `tgt=1221`, + `current->unknown5ac` 1594 at `7152 B`, + direct inline jump stores 1673
// at `7224 B`, `77/77` calls; no-break `case 1/6` + `moved || jumped` + `current->unknown5ac` 1615 at `7168 B`),
// negated `||` (`!((block->flags & 0x20) || (other && (*other & 2)))`) 0x27-first 1509 (same code), shared `long
// request_type` combining `action == 6 || 7` with `entry->type == NONE && action == 5` 1509 (`7132 B`, `mk=377`),
// `switch (axis)` with `case 0: default:` and per-case `k` 1684 (`7036 B`), facing `real fi, fj` before `switch
// (override_axis)` 1729 (`7004 B`, merges all four store tails and matches retail's exact case 0..3 `xmm0`/`xmm1`
// registers without `__assume(0)`, leaving only `cmp/ja` + two default reads; with `case 0: default:` 1768 at
// `6968 B`). Clean zero-`__forceinline`/zero-`__assume(0)` retail-backed synthesis (`normalize3d`, `rotate_direction`,
// block-first, `play`+`valid`, direct inline jump stores `77/77` calls, `case 1/6` boolean `||` + `moved || jumped` +
// `current->unknown5ac`): with `fi`/`fj` 1566 (`7136 B, al=1172, mk=303`; + initialized `fi`/`fj` 1561 at `7116 B`;
// with no-break + shared `request_type` + `vector3f_add` + 16B jump copy 1560 at `7136 B, mk=325`), with per-case
// `facing.k` 1552 at exact `7132/7132 B` (`al=1169, mk=293`; + 0x27/0x28 ternary 1556 at `7136 B`): still jump-threads
// `else if (crossing)` into the target block at `1219` instead of re-testing `al` at `0x1f7448`. Body unchanged.
// M3 lane 11 r221 (fast screens with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100 MATCH; control 1509; body
// unchanged): the last request as one call with a ternary code 1596 (7116 B); the move veto's unit through `actor` 1598
// (a re-measure); the action read spelled `unit + 0x36 + offset`, through a file-local inline returning the state
// address, or with the address formed as an integer sum, 1509 each (same code, still folded); the first site as a state
// pointer read at each of the six action tests (no `action` local) 1508 (-1, al 830): that site then reads `movsx eax;
// add eax, ecx; mov ax, [eax + 0x36]` row for row as retail (a pointer with several uses is formed before the loads are
// merged; retail's matched 0x1e3b60 and 0x1f4a20 fold the same read). With a one-use state pointer at the second site
// as well 1521 (7120 B; that site still folds).
// M3 lane GA r108 (19 compiled untried fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls, al=1193, mk=358; body
// unchanged): standalone on 1509: prologue block-first lookup 1580 (7120 B); normalize3d + rotate_direction 1581 (7112 B);
// inner arrival_radius ternary 1593 (7120 B); case 1/6 `long moved` 1576 (7132 B, still threads `else if (crossing)`);
// `crossing` clearing unknown5d0 before `*movement_out = *g_4687a4` 1513 (7132 B, prevents tail-merge with `!lined_up`
// and cuts `mk 358 -> 319`, + inline lined-up ternary 1515 at 7140 B); separate `if (moved)`/`if (!moved)` 1591 (7120 B);
// two-bool `bool transition = moved` in case 1/6 1591 (7120 B, copy-propagated and still threads `crossing`; + direct
// inline jump stores `77/77` calls 1491 at 7192 B, NOT kept: +60 B off 7132 B); kind-1 `point_offset_along_vector` 1596
// (7116 B); kind-1 `count > 6 ? 5 : count - 1` clamp 1596 (7116 B); `s_request_jump request = { 0 }` 1524 (7120 B);
// weave `ticks` before `angle` 1509 (7132 B, same score). Combining `actions` pointer (`unit + *(short *)(unit + 0x346)`)
// + `normalize3d` + `rotate_direction` + weave `ticks` first hits 1504 without block-first (7116 B) and 1488 with
// block-first (7116 B, + crossing unknown5d0-first 1488 at 7120 B, `mk=321`; NOT kept: length moves 12-16 B off 7132 B
// and parts regress individually). On GA r85's clean `play`+`valid` + direct inline jump stores (`77/77` calls) base:
// `transition = moved` scores 1550 (7120 B, `al=1127, mk=260`), + `actions` pointer 1557 (7120 B, `al=1109, mk=257`),
// + shared `0x27`/`0x28` ternary 1541 at exact 7132/7132 B (`al=1089, mk=247`, still splicing the target block at
// insn 1127). Body unchanged.
// M3 lane GD r48 (15 compiled untried fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac/0x1b0, 79/77 calls; body unchanged):
// frame audit maps the +4 B gap (`0x1b0` vs `0x1ac`) to `cos`/`real_to_long` taking `[esp+0x90]` above `trace`
// (`0x68..0x8b`) beside `second`/`sin`/`round_trip` (`0x8c`) where ours reuses `angle`'s `[esp+0x10]` for `cos`.
// Standalone on 1509: direct inline pending-jump stores (`77/77` calls, matching `0x1f7524..0x1f7556` verbatim) 1461
// (`7192 B, mk=335`, NOT kept: +60 B off 7132 B; same with `entry_point` before `collision` or nested `else { if
// (crossing) }`); single `switch (override_axis)` with `default:` = `else` 1668 (`7048 B, al=561, mk=347`, merges all
// 4 facing store tails and drops the extra `cmp/ja` without `__assume(0)`; + nested `fi`/`fj` 1765 at `6972 B`; +
// direct jumps 1593 at `7120 B`, with `axis = override_axis` 1655 at `7064 B`); `vector3f_assign` in `switch (axis)`
// 1717 (`7004 B`); unified `s_unit_request` union across all 4 `0xe6900` sites 1509 (same code); retail top-local decl
// order 1592 (`7116 B`); 16-byte struct jump copy 1604 (`7108 B`); angle-taking `rotate_by_angle` wrapper 1832 (`6888 B,
// 80 calls`, left out of line); direct jumps + `play`+`valid` + 16B jump struct + `vector3f_add` 1663 (`7208 B`).
// Syntheses with `normalize3d` + `rotate_direction` + block-first + `play`+`valid` + direct jumps (`77/77` calls):
// with single `switch (override_axis)` + `vector3f_add` 1594 (`7092 B, mk=321`), with `vector3f_assign` + unified
// request union 1571 (`7104 B, al=675, mk=265`). Every trial stays `fr=0x1ac`. Body unchanged.
// M3 lane 3 r369 (fast screens with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, all MATCH; control 1509 at
// 7132 B; body unchanged). Reading of the idle arm's surface test: retail scales the raw index after each getter call
// (`lea edx, [esi + esi*4]` twice, where ours forms index * 20 once ahead of the first call) and builds the first
// surface pointer in EAX between the compare and the branch (`cmp word [eax + edx*4 + 0xa], 2; lea eax, [eax +
// edx*4]; jne`), a value neither path reads before the second call returns in EAX. So retail has the first pointer
// and the raw index both live at that second call. Forms: the else arm keeping the first pointer (only the data
// fetched again) 1590 (7120 B); a file-local inline accessor at the test 1594 (7120 B); the else arm's pair under
// names of its own 1592 (7120 B); the index held as a short 1513 (a re-measure); the test read through a table local
// with the element's address taken beside it 1510; the kind read into a local ahead of the element's address 1510;
// the else arm's end points through a file-local inline taking the first pointer and the index 1595 (7116 B: it is
// left out of line, and the test block is then retail's row for row, `lea ecx, [esi + esi*4]; cmp word [edx + ecx*4 +
// 0xa], 2; lea eax, [edx + ecx*4]`), the same as `__forceinline` 1586 (7140 B: the index is scaled once again and the
// getter expands inside it); the second fetch through a same-body getter that takes the surface (the linker folds it
// into 0x1fa7f0) 1514 (the pointer is formed in EAX, but ahead of the compare, and the index is still scaled once),
// with the index as a second parameter or with both parameters assigned in its body 1514 (same code), with the short
// index 1562, taking only the index 1509 (same code as main: an unread parameter is not passed).
// M3 lane GC r48 (30 compiled untried fast trials across 3 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls, al=703, mk=439; body
// unchanged): **structural breakthrough on case 1/6**: declaring `bool moved = false;` outside `switch (entry->type)`
// and moving `if (moved && entry->type == 6 && !actor->unknown264)` after the switch matches retail's un-threaded
// `0x1f7448: test al, al; je 0x1f75af`, `else if (crossing)` jumping to `0x1f7448`, `else` jumping to `0x1f7450`, and
// completely un-splices the target-object block (alone on HEAD: 1541 at 7140 B, al 703 -> 514, mk 439 -> 294; combined
// with `normalize3d` + `rotate_direction` + block-first + `play`+`valid` + direct inline jumps `77/77` + per-case
// `facing.k` + inline boolean `||` lined-up + `current->unknown5ac != NONE` + `0x27`/`0x28` ternary + `!function_210770`:
// 1546 at 7148 B, **al=384, mk=195**, held as a patch; without `0x27`/`0x28` ternary 1547 at mk=204; with `vector3f_add`
// + 16B jump copy 1533 at exact 7132/7132 B, al=386, mk=197; with `actions` ptr 1536; single `switch (override_axis)`
// 1567 at 7200 B; ternary/HEAD lined-up 1489/1492 at 7144 B and without block-first 1456 at 7152 B, NOT kept: length
// moves off 7132 B and individual parts regress; diagnostic with `default: __assume(0)` hits 1366 at `+0x3f`, exact
// `fr=0x1b0`, `1697/1698` insns). Other standalone trials on HEAD (all `fr=0x1ac`): `jumped || moved` (before/after
// `moved`) and `!jumped && !moved` break 1591 each (with direct jumps 1491 at 7192 B, on bundle 1557/1552); `(double)`
// on both `sin`/`cos` 1503 (7132 B, evaluates `cos` before `sin`, confirming float overloads; on bundle 1558), `cos((double)angle)`
// alone or `sinf`/`cosf` 1596 each; `__forceinline` angle-taking rotation wrapper 1592; `if (!moved && crossing) ... else if
// (!moved)` 1508; separate `if (!moved)` nested `else` 1591; explicit `moved = false` in crossing 1509; `switch ((word)override_axis)`
// 1509; `(dword)(long)override_axis <= 3` 1587; uninitialized `long request` `if/else` 0x28/0x27 1596; direct idle-arm
// surface indexing 1510. Body unchanged.
// M3 lane GA r118: 1509 -> 1424 (7140/7132 B, retail frame 0x1b0, 77/77 calls), no match, 0 lost, from these forms
// together: the unit's action block read at each of the 6 action tests (retail re-reads it); the pending-animation
// play/wait/flag tests as one if/else-if chain; the weave turning `v` in place with a saved copy restored when the
// trace is blocked (gives retail's 0x1b0 frame and merges the four facing store tails); `facing.k = v.k` in each case;
// the two pending-jump store groups written in place (the file's helper is not inlined: 79 calls against retail's 77);
// `moved` declared before `switch (entry->type)` and tested after it; and a memcpy for the 16-byte jump record copy.
// HELD by machine 3: no byte match, and most of these are match-only forms (moved declarations, restructured
// conditions, an aggregate copy) or copies of a 2-caller helper at both sites; the patch is kept for a later round.
// Next lead: keep the existing jump helper and find why it is not inlined. Body unchanged.
// M3 lane GB r116 (16 compiled untried fast source trials + 1 inline-depth diag across 2 batches with 0x1f38c0,
// 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100 MATCH throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77
// calls, al=1223, mk=434; body unchanged): tested why `actor_path_jump_pending` stays out of line (`c=79`): plain
// `static inline` with `point2f const *` (3 args, `point2f` copy), `vector3f const *`, chained assigns, and non-static
// `inline` each score 1604 (`7116 B, c=79, mk=416`); dropping `real *jump` on the 4-arg signature ties 1509 (`7132 B,
// c=79`); 2-distance `point2f const *` 1588 (`7132 B, c=79`); by-value `point2f` 1493 (`7132 B, c=79`, NOT kept: still
// out of line and raises `al 1223 -> 1262, mk 434 -> 446`); diagnostic `#pragma inline_depth(255)` ties 1509 (`c=79`).
// MSVC declines auto-inlining two cold sites in this 7132 B function without `__forceinline`. Making the existing
// `point2f const *` `actor_path_jump_pending` `__forceinline` restores `77/77` calls and retail's integer `point2f`
// stores at `1638` (`7196 B, mk=416`; + existing `vector3f_scale`/`vector3d_from_points3d`/`point_offset_along_vector`/
// `vector3f_add` `1461` at `7192 B, mk=407`, NOT kept: +60 B off 7132 B and both parts regress alone; + `dot3f`/
// `dot_product2d` `1486`, both `1490` at `7192 B`; + single `switch (override_axis)` + `rotate_vector_170d70` `1613` at
// `7100 B`). Standalone clean helpers on HEAD (`c=79`): `function_e70b0` at all 6 action tests + line 804 `1651`
// (`7176 B, c=84`), `rotate_vector_170d70` `1596` (`7116 B, mk=416`), existing vector helpers `1596` (`7116 B, mk=413`),
// existing `dot3f`/`dot_product2d` `1591` (`7120 B`). Body unchanged at 1509.
// M3 lane GC r54 (26 compiled untried fast trials across 3 batches checking all 5 matched peers 0x1f38c0, 0x1c83c0,
// 0x1e2f50, 0x26c590 and 0x26d100 all MATCH throughout, plus 0x137fe0 MATCH in control, 0 caveats; control 1509 at
// 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls, al=703, mk=439; body unchanged): **solved why `actor_path_jump_pending`
// stayed out of line (`c=79`):** removing the pointer-arithmetic byte casts from the `point2f const *` body (using
// cast-free typed jump fields instead of `(real *)((byte *)actor + 0x470/0x474)`) lets plain `static inline
// actor_path_jump_pending` auto-inline at both cold sites (`c=77/77`, no `__forceinline`): alone on HEAD 1639 (7196 B,
// al=718, mk=413; same 1639 with chained assigns; passing a 16-byte record by pointer stays out of line at 1682,
// 7236 B, fr=0x1c0, c=79). Other standalone HEAD trials (`c=79`): typed unit-action pointer read at all 6 action tests
// 1508 (7132 B, al=693, mk=411); existing `vector3f_scale` throttle 1509 (7132 B, al=702, mk=415); `switch (axis)` with
// per-case `k` 1717 (7004 B); 4-value enum switch 1711 (7008 B); cast-free `static inline` jump + `vector3f_assign`
// facing 1637 (7080 B, c=77). Combining cast-free plain `static inline actor_path_jump_pending` (`c=77/77`) with the
// GC r48 `moved`-outside-switch base (`normalize3d`, `rotate_direction`, block-first, `play`+`valid`, inline `||`
// lined-up, `current->unknown5ac != NONE`, `0x27`/`0x28` ternary, `!function_210770`, `vector3f_add`, `vector3f_scale`,
// 6-site unit-action pointer): with `memcpy` 16-byte jump copy 1420 (7136 B, al=377, mk=185; identical to `__forceinline`
// jump 1420; + named `sin`/`cos` 1419; + `fi`/`fj` facing 1510 at al=364; + in-place weave 1555 at 7148 B; keeping old
// cast-heavy `static inline` jump 1614 at 7064 B, c=79); with typed 16-byte struct jump copy 1417 at exact 7132/7132 B
// (al=371, mk=183; reusing `throttle` in case 6 or reordering case 5 `request.point` 1447 each at 7132 B); replacing
// per-case `facing.k` with existing `vector3f_assign` hits **1407** at exact 7132/7132 B (`c=77/77`, al=365, mk=176,
// held as a patch). Ablations on the 1417/1407 base: dropping per-case `k` 1683 (7248 B), dropping block-first 1533
// (7140 B, al=424, mk=224), dropping `moved` outside switch 1558 (7120 B, al=586, mk=311), dropping `play`+`valid` 1579
// (7104 B, al=470, mk=254), dropping ternary+`current->unknown5ac` 1424 (7120 B, al=391, mk=194); clean non-match-only
// subset alone 1450 (7192 B, +60 B off retail, al=687, mk=406), with `vector3f_assign` 1620 (7076 B), + `moved` outside
// switch 1609 (7084 B, al=435, mk=229). Not kept without a byte match because the sub-1509 exact-length gain still
// depends on match-only forms (block-first, `play`+`valid`, `moved` outside switch); next lead: put the real typed jump
// struct on `s_actor_view` and resolve the facing switch bounds check / `0x1b0` frame gap without `__assume(0)`. Body
// unchanged at 1509.
// M3 lane 7 r290 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132/7132 B, +0x2, frame 0x1ac): `*reached = distance < radius` 1509, the jump helper's four values stored ahead of
// its two flags 1509, and the facing test's dot product in natural operand order 1509 (all three the same code); the
// closing jump flag stored right after the first copied value 1509 (the flag store follows the source; retail's
// loads-ahead copy is still missing); the movement block's test through `actor` in place of a second lookup 1624
// (7092 B). Body unchanged.
// M3 lane 14 r216 (fast screen with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac). The weapon placement buffer as 0xc4 bytes (the other callers' spelling) 1509 (same code); the
// pending animation's facing dot through dot3f 1596 (7116 B); the turning dot through dot3f 1596 (7116 B); the weave's
// sine and cosine through sinf/cosf 1596 (7116 B; the three are one phase: any added inline instance gives this code);
// the weave's two element fields named where the test reads them and reused for the angle and period 1566 (7144 B,
// first +0x13). Body unchanged.
// M3 lane 3 r373 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac, aligned 838, masked 369). The frame packer puts the weave's cosine in the angle's cell at the
// bottom of the frame (it is stored after the angle's last read) where retail gives it a cell of its own. Forms: the
// sine and cosine named in call order 1509; the turned copy declared just before the rotation 1509; the tick count
// held as a short 1509; the cosine named and computed ahead of the sine 1503 (frame still 0x1ac; an evaluation order
// picked by score, under the bar); the double-cast pair re-measured 1503; the weave turning the direction in place with
// a saved copy restored when the trace is blocked, alone 1580 (7148 B: retail's 0x1b0 frame, aligned 771). Body
// unchanged.
// M3 lane AO r13 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac). Retail reads the axis (0x5d6) ahead of the override (0x454) after the 0x1e4a50 call and forms
// the actor pointer with `lea` after reading the block index. Forms: the override declared ahead of the axis 1507
// (declaration order, gain 2: NOT kept); throttle copied ahead of facing 1600 (7120 B); the block lookup after the axis
// and override reads 1510; the radius initialised to 0.2 ahead of the block test 1636; threshold declared ahead of scale
// 1510; the zero-length fallback copying `facing` 1592 (7120 B); the path entry declared ahead of `last` 1510; the input
// copied by components 1681 (7116 B). Body unchanged.
// M3 lane 12 r251 (fast screen with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x137fe0, 0x26c590, 0x26d100 and 0x1f50e0, MATCH each
// run; control 1509 at 7132 B, aligned 838, register-masked 626). Reading: the move veto's unit test is the matched
// 0x1f50e0 expanded in place. Written `else if (function_1f50e0(actor_index))` that block is retail's row for row
// (`mov eax, [table + 0x44]; add eax, [saved offset]; mov eax, [eax + 0x18]; cmp eax, -1; je; push eax; call 0x110ab0`)
// and the late 0x1f50e0 call stays a call as in retail, but alone it scores 1595 (7116 B, aligned 911): the weave
// rotation's operand order, the closing tick compare (the stored tick moves to ESI and the actor index is loaded ahead
// of the pushes) and the jump record's zero fill (the 0x466 read is hoisted above it) all move, and main has retail's
// rows in the last two. So retail holds the expanded test and main's tail at once; what else in its source keeps the
// tail is open. On the 0x1f50e0 call, none kept: normalize3d 1582 (7112 B, aligned 824; the head then matches up to
// the action read but for the x87 load order); rotate_vector_170d70 for the weave 1509 (7132 B, aligned 885: a
// positional tie, the rotation's rows are further off); both 1582; `(double)` on the weave's sin and cos 1591; the
// pending animation's facing dot through dot3f 1519 (7120 B, aligned 888); the last point's target through
// vector3f_add 1591 (7120 B); the action read through a state pointer at each of the six tests (no `action` local)
// 1523 (7116 B); the last request as one call with `? 0x28 : 0x27` 1509 (7132 B, aligned 889: the rotation is main's
// again, the tick compare and zero fill are not); the casts with vector3f_add 1587. With the state pointer: the casts
// 1517, dot3f 1520, vector3f_add 1559 (7132 B), the one-call request 1520, the casts with vector3f_add 1555 (7132 B),
// vector3f_add with the one-call request 1524. With normalize3d: the casts, dot3f, vector3f_add, the one-call request
// or the casts with vector3f_add 1582 each (7112 B); vector3f_add with the one-call request 1506 (7116 B, aligned 831).
// With the state pointer and normalize3d: 1510 (7112 B, aligned 840), the casts 1510, dot3f 1557, the one-call request
// 1557, vector3f_add 1499 (7116 B, aligned 825, masked 633 against 626; NOT kept: 16 B off retail's length, the
// masked count rises and no part gains alone), the same with the casts 1499, with the one-call request 1510, with
// dot3f 1510, with both 1553 (7120 B). The state pointer, normalize3d and vector3f_add without the 0x1f50e0 call 1505
// (7116 B, aligned 866). Body unchanged.
// M3 lane 3 r375 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, first +0x2). Retail's override switch has no bounds check, and cases 1 to 3 jump into case 0's store tail
// (k loaded there, then the three stores). Forms with every case storing k and an `__assume(0)` default: case 0 as
// `facing = v;` 1698 (7028 B: no bounds check, but case 0 copies through integer registers and cases 2 and 3 jump into
// case 1's tail, which holds i in XMM1 and j in XMM0 where retail's holds i in XMM0); the same switching on `axis`
// 1699 (7028 B); the default ahead of case 0 1707 (7012 B); case 0 last 1708 (7012 B); case 0 as `facing = v;`
// without the default 1701 (7024 B, the bounds check back). Body unchanged.
// M3 lane 13 r222 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac, aligned 837). Frame gap read off the packing order and a row-by-row offset map: retail loads
// the weave's cosine once (a store and one load, kept in XMM5), so it packs among the two-reference values after the
// 0x4b8430 out value it then shares a cell with, and the sine, which overlaps the angle, opens a new cell that the
// round-trip flag and the 0x55bfd0 out value join; ours reloads the cosine (three references), packs it earlier and
// puts it in the angle's cell at the frame's bottom, one cell short. Retail also sums the rotation's dot (i + k) + j.
// Forms: rotate_vector_170d70 for the weave 1596 (7116 B, a new inline instance); K dead locals ahead of `turned`
// (diagnostic) 1510 for K = 1, 1591-1592 at 7120 B for K = 2..7, frame 0x1ac every K, K = 5 giving retail's dot
// order but still reloading the cosine; `direction` and the blocked test's record declared at the block's top 1509
// (same code); `angle` declared ahead of `turned` 1509; `angle` and `ticks` ahead of `turned` 1509; sine and cosine
// declared at the block's top and set just before the call 1509 (aligned 834). Body unchanged.
// M3 lane 11 r232 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac). At both path-trace calls retail reads the actor's sector index (+0x28c) into EDI ahead of the
// 0x1fa7f0 call and passes it from there; ours reads it into EAX after that call. With EDI taken, retail's blocked
// arm stores an immediate zero and stays in line; ours stores DI and is merged with the outer arm's zero store, so the
// blocked test jumps where retail's falls through. Our build moves the read past the getter whatever the source does
// (it knows the getter writes nothing), so that difference does not come from this body's spelling. Forms: the weave's
// trace through the header's node-index-first overload 1509 (same code); that overload at both sites 1507 (7120 B),
// at the movement block's site only 1507 (7120 B: the added inline instance turns the weave rotation's operands); the
// sector index named ahead of the weave's trace 1510; the blocked test negated with the arms swapped 1509 (same code).
// Body unchanged.
// M3 lane 13 r226 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac). Forms: the input copied member by member with the k zero 1681 (7116 B); the zero-length
// fallback copied from the local facing copy 1592 (7120 B); the last-entry test as `index + 1 == count` 1510; the entry
// pointer declared ahead of the last flag 1510; the once-only request's unit read from the named unit index 1602.
// Body unchanged.
// M3 lane 6 r315 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac, brackets = [aligned, registers and slots masked], control [837, 373]). Why the cosine is
// reloaded: retail multiplies the j and k rows as cosine times the component (a copy of the cosine for j, the cosine
// itself for k, with k's component read from memory there), and only the i row as component times cosine. That puts
// two more references on the cosine and two fewer on k's component, so retail colours the cosine whole (XMM5) and
// splits k's component, where ours computes all three rows into the components, colours the three components first
// and splits the cosine. Read off the compiler's operand sort, our leaves order i, k, j above the cosine (sine and
// cosine are the helper's first-numbered values, the three component loads its last), with the axis loads of j and i
// below the components and k's above them; retail's rows need i above the axis loads and the cosine, and j and k below
// both, which no shift of the whole numbering gives since ours numbers i after j and k. Forms, each through a
// file-local copy of the shared turn (the plain copy is the same code): k read through the pointer at every use 1596
// (7116 B) [861, 366], the dot then summing (k + j) + i; only the k row reading it 1509 (same code); a late copy of
// the cosine for the j and k rows 1592 (7120 B) [833, 377], still component-first (the copy is propagated); the cross
// terms ahead of the projection 1592 (7120 B) [845, 366]; i and j named as well 1814 (6904 B) [806, 408]. Body
// unchanged.
// M3 lane 6 r316 (fast screens with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100; control 1509). Forms: the
// override axis read ahead of the actor's own axis 1507 (order only); the element angle held as a `double` 1615 (7156
// B, frame 0x1b8); sine and cosine named as `double` locals ahead of the turn call 1598 (frame 0x1b8); the throttle
// local renamed 1509, the movement block pointer renamed 1509 (same code each: names do not move these homes).
// Reading: retail's stack total (0x1e0: the frame with its pushes and return address) is a multiple of 8, ours (0x1dc)
// is not, and retail gives sine and cosine their own cells at 0x8c/0x90; a double here pads the frame but takes those
// cells. Body unchanged.
// M3 lane 5 r322 (fast screens; control 1509 at 7132 B, frame 0x1ac). Reading: retail's whole stack use (0x1e0 with
// its pushes, return address and 28 argument bytes) is a multiple of 8 but its only caller's is not, so the missing 4
// bytes are no alignment need passed up from a callee; they are the weave cosine's own cell. Grid of the weave's trig
// spellings: `(real)sin((double)angle)` and `(real)cos((double)angle)` 1503 (the arguments evaluate right to left, so
// the cosine is computed first, as the listed cosine-first form; frame still 0x1ac); double sine with `cosf` 1575;
// double sine with the float overload of cos 1592 (7116 B); `sinf` with the double cosine 1579; `sinf`/`cosf` 1596
// (7116 B); `sinf` with the float overload of cos 1591 (7120 B); the float overload of sin with the double cosine 1596
// (7116 B); the float overload of sin with `cosf` 1591 (7120 B); sine and cosine named as reals from the double forms,
// sine first, 1509; named as `double` locals converted at the call 1598. Body unchanged.
// M3 lane GD r61 (23 compiled untried fast trials across 3 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and
// 0x26d100 MATCH throughout; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, c=79/77, al=642, mk=209; body unchanged):
// inline weave rotation with staged component copies, xzy dot and `cosine * component` recovers retail's `fr=0x1b0`,
// exact `[esp+0x8c]`/`[esp+0x90]` sine/cosine slots and zero cosine reload (`1569` at `7152 B, +0x13, al=530`, -112
// aligned rows; as a file-local inline helper outlines `1814`/`1812`, `c=80/77`; with `normalize3d` + `function_1f50e0`
// veto + jump record copy `1580` at `7120 B, +0x13, fr=0x1b0, al=544`). Existing vector helpers for the weave
// (`basis_dot_xzy`/`dot3f` + `cross3f` + `vector3f_scale` + `vector3f_add` `1646`/`1645` at `7180 B`, `fr=0x1ac`;
// in-place `1665` at `7208 B, fr=0x1bc`), staged `cosine * turned` without component copies `1579`/`1579` (`7132 B,
// fr=0x1ac`), `override_axis < 4` (`short`) `1509` (with `vector3f_assign` `1711`, keeps bounds check), direct idle
// surface lookup `1509` (same code), and clean `normalize3d` + `function_1f50e0` veto + jump record copy (`1607`,
// `7088 B, mk=194`; + staged weave + `vector3f_scale` + `vector3f_add` `1596`, `7100 B`). On the GC r54 base with
// `function_1f50e0` veto (`c=79/77` when the jump helper takes a cast view): with `rotate_direction` `1622` (`7052 B,
// mk=124`), with the staged `fr=0x1b0` weave `1580` (`7080 B, +0x3f, fr=0x1b0, al=429, mk=127`), + `default: __assume(0)`
// `1613` (`7060 B, +0x3f, fr=0x1b0, al=457, mk=135`; with `rotate_direction` `1618` at `7056 B, fr=0x1b0, mk=124`; with
// `function_e70b0` at all 4 action sites `1611`; with `actor_get` at the path check `1632`, `fr=0x1ac`). Body unchanged.
// M3 lane 1 r242 (H2M_FAST with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100 and 0x137fe0, MATCH each run;
// control 1509 at 7132 B, +0x2, frame 0x1ac). Reading: retail loads the actor table's data pointer into EDX and forms
// the actor with `lea ebp, [edx + eax]` after the 0x54 read, where ours loads it straight into EBP and adds the offset;
// the scaled offset is kept on the stack in both for the later lookup at the unit test. Forms: that later test read
// through the entry's actor pointer 1598 (7104 B); the entry lookup through the existing typed actor accessor (header
// added) 1509; the same as typed pointer arithmetic on the view 1509; the later test through the typed accessor 1509;
// both lookups through it 1509 (the four the same code). Body unchanged.
// M3 lane GD r65 (17 compiled untried fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100 and 0x137fe0 all MATCH, plus 0x1f8660 MATCH in batch 2; control 1509 at 7132/7132 B, +0x2, frame 0x1ac,
// 1696/1698 insns, 79/77 calls, aligned 567, masked 356; body unchanged): standalone on main: `actor_get(actor_index)`
// on both halves of the entry path test (`actor_get(actor_index)->unknown50c && actor_get(actor_index)->unknown504 == 1`)
// hits 1499 (-10 pts, exact 7132/7132 B, code-only aligned 541 -> 536, masked 332 -> 327; held as a patch, NOT kept
// because mixing `actor_get(actor_index)` with `actor` is a reload mix; reproduces all 15 prologue instructions
// verbatim including `mov edx, [ecx+0x44]` and `lea ebp, [edx+eax]` without moving `block` ahead of `actor`); a single
// `actor_get(actor_index)` local there 1581 (7120 B, aligned 558, masked 337); a file-local inline path predicate at
// both sites 1581 (7120 B); existing matched `function_1f8660(actor_index)` stays out of line (1622 at site 1, 1658 at
// both sites, 1649 with `function_1f50e0` veto); cast-free jump helper taking a cast local view stays out of line
// (`c=79/77`, showing auto-inlining needs cast-free fields directly on `s_actor_view`): with 16-byte jump copy 1617
// (7096 B), with `function_1f50e0` veto 1606 (7108 B), with `normalize3d` + `function_1f50e0` + 16-byte copy 1607
// (7088 B); existing shared vector helpers (`vector3f_scale`, `vector3d_from_points3d`, `point_offset_along_vector`,
// `vector3f_add`) 1596 (7116 B). On the held `moved`-outside-switch synthesis (`c=79/77` with cast jump view): repro
// 1618 (7056 B, aligned 432, masked 201); + `function_1f50e0` veto 1622 (7052 B, aligned 381, masked 181); + inline
// staged weave rotation recovers exact retail frame `0x1b0` and `+0x3f` (1589 at 7080 B; + `function_1f50e0` veto 1593
// at 7076 B, aligned 395; + all shared vector helpers 1593; + file-local inline path predicate 1585 at `+0x36`; + single
// `switch (override_axis)` with `default:` = `else` 1505 at exact 7132/7132 B, `+0x36`, frame `0x1b0`, aligned 406).
// Body unchanged at 1509.
// M3 lane GD r67 (18 compiled untried fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x137fe0 and 0x1f8660 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, frame 0x1ac, 79/77 calls,
// code aligned 837, masked 361; body unchanged): standalone on main: dropping `jumped` (calling `function_1e4260` on
// both false paths) 1579 (7132 B, aligned 816, masked 336); sharing the `function_1f9450` clear block via a bool flag
// 1620 (7092 B, 78/77 calls: MSVC also merges one `function_1f8160` call, confirming main already merges `0x1f9450`);
// direct inline jump stores + 16-byte jump copy (`*(s_type_c3b527 *)&actor->unknown624 = actor->unknown468`) 1638
// (7192 B, 77/77 calls, masked 326), + `function_1f50e0` veto + `normalize3d` + `vector3f_assign` facing 1633 (7068 B,
// 77/77, masked 295), + `rotate_vector_170d70` + per-case `k` 1637 (7072 B, 77/77, masked 307), with single
// `switch (override_axis)` (`default:` = `else`) 1666 (7052 B, 77/77, aligned 780, masked 305). Putting cast-free jump
// union fields directly on `s_actor_view` in `include/slot_handler.h` still leaves the 4-argument `(actor, i, j,
// distance)` `static inline actor_path_jump_pending` out of line (79/77 calls; auto-inlining specifically needs the
// 3-argument `point2f const *` signature or direct inline stores): alone 1604 (7108 B, masked 339), + `function_1f50e0`
// veto 1607 (7104 B), + `normalize3d` + `vector3f_assign` 1721 (6980 B, masked 315), + single `switch (override_axis)`
// 1750 (6968 B), + no `jumped` + shared clear 1631 (7080 B, 78/77), with direct inline stores + `rotate_vector_170d70`
// + no `jumped` + shared clear 1658 (7044 B, 76/77). On the held `moved`-outside-switch + staged `frame 0x1b0` weave +
// `function_1f50e0` veto synthesis: with 4-arg cast-free `s_actor_view` jump (79/77) 1612 (`vector3f_assign`), 1633
// (single switch), 1623 (per-case `k`); with direct inline stores + no `jumped` + shared clear 1552 (7120 B, `+0x36`,
// frame 0x1b0, 76/77); with direct inline stores alone (`77/77` calls + exact `frame 0x1b0`) 1552 (`vector3f_assign`,
// 7144 B) and 1541 (single `switch (override_axis)` at exact 7132/7132 B, `+0x36`, frame 0x1b0, 77/77 calls, held as a
// patch). Body unchanged at 1509.
// M3 lane GD r69 (14 compiled untried fast trials with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x137fe0,
// 0x1f8660, 0x1f50e0 and 0x146650 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, frame 0x1ac, 79/77 calls;
// body unchanged): standalone on main: existing `function_146650()` at all three `game_time` sites 1510 (7132 B, same
// 1510 at the two timed-jump sites only; + `function_1f50e0(actor_index)` veto 1595 at 7116 B); `direction.k =
// forward->k` after `switch (axis)` 1522 (7120 B; + `function_146650()` 1524); case 5 `vector3f_scale` 1592 (7120 B)
// and unary negation `-away->x/y/z` 1533 (7112 B); combined `direction.k` + `function_146650()` + existing shared
// vector helpers (`vector3f_scale`, `vector3d_from_points3d`, `point_offset_along_vector`, `vector3f_add`) 1602
// (7112 B); adding `normalize3d`, 16-byte jump copy and direct inline jump stores (`77/77` calls) reaches 1431 with
// `function_1f50e0` veto and 1461 without it (NOT kept: both grow to 7168 B, +36 B away from retail's 7132 B, raise
// aligned diffs 1165 -> 1211/1245, and every component regresses alone). On GD r67's held `frame 0x1b0, 77/77`
// synthesis: + `function_146650()` 1611 (7088 B, `+0x13`), + `direction.k` and shared vector helpers 1617 (7084 B), +
// `actor_get(actor_index)` path test and `current->unknown5ac != NONE` 1587 (7100 B, `+0x36`, masked 309), + dropping
// `jumped` 1610 (7092 B). Body unchanged at 1509.
// M3 lane GA r132 (16 untried compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660 and 0x1f50e0 all MATCH, full 10-peer control 1509 at 7132/7132 B, +0x2, frame 0x1ac, 79/77
// calls; body unchanged). On HEAD (1509, 10 trials): reusing `handled` to drop `bool approached` (both flat and
// nested `if (!handled)`) 1508 each (exact 7132/7132 B, -1 under bar, aligned 429, masked 223); 3-argument
// `point2f const *` `static inline actor_path_jump_pending` with `*(point2f *)` copy 1604 (7116 B, aligned 369,
// masked 195, still 79/77 calls); retail `actor->unknown6cc` pending-animation re-test (`clear` + `if (unknown6cc)`)
// 1589 (exact 7132/7132 B, aligned 388, masked 209); dropping `forward` pointer with `direction.k` after
// `switch (axis)` 1602 (7108 B); `dot3f` at all three inline dot sites 1596 (7116 B); `function_1469f0(2.0f)` at
// `unknown620` 1629 (7092 B, 80 calls); `handled` reuse + 3-arg jump 1603, + `unknown6cc` re-test 1593, all four
// combined 1609. On the `normalize3d` + `moved`-outside-switch + 16-byte jump copy synthesis (6 trials, frame 0x1ac):
// direct inline jump stores (`77/77` calls) + single `switch (override_axis)` 1669 (7040 B, masked 204), + `handled`
// reuse 1669, + `unknown6cc` re-test 1659 (7048 B, masked 200), + `axis` + shared `0x27`/`0x28` ternary 1662, keeping
// `if (override_axis >= 0 && override_axis <= 3)` + nested `if/else` pending jump 1622 (7188 B, 1699/1698 insns,
// 77/77 calls, masked 201), with 3-arg `point2f const *` jump helper 1737 (6972 B, 79/77 calls, aligned 376). Body
// unchanged at 1509.
// M3 lane GA r134 (14 untried compiled fast trials with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x137fe0,
// 0x1f8660, 0x1f50e0 and 0x146650 all MATCH throughout, 0 caveats; control 1509 at 7132/7132 B, +0x2, frame 0x1ac,
// 79/77 calls, aligned 567, masked 354; body unchanged): on main: single-exit pending jump (`if (!unknown264 &&
// unknown26c == NONE) ... else unknown622 = false`) and `? 1 : 0` ternaries at `*reached` and `unknown6d1` both tie
// 1509 (same code); single-exit pending jump + dropping `jumped` + `unknown622 = true` ahead of 16-byte struct copy
// 1598 (7112 B, + `handled` reuse 1597, + per-case `facing.k` + int ternaries 1725 at 6996 B, + no `armed` + inline
// `lined_up` 1713 at 7008 B); per-case `facing.k` (keeping the range guard) 1711 (7008 B, aligned 551, masked 335;
// with `vector3f_assign` 1711, aligned 546, masked 341); dropping `armed` via nested `if/else` 1591 (7120 B); inline
// `lined_up` ternary in case 1/6 1510 (7132 B, masked 337); dropping `forward` pointer while keeping per-case
// `direction.k` 1597 (7112 B, aligned 561); 3-arg `point2f const *` `__forceinline` jump helper reaches 77/77 calls
// at 1491 (7192 B, aligned 798, masked 337; + single-exit no-`jumped` pending jump + `handled` reuse 1488 at 7188 B,
// aligned 753, masked 347; NOT kept: grows +56..+60 B away from retail's 7132 B, raises aligned diffs, and force-
// inlines a one-caller helper; + staged weave 1608 at 7112 B, frame 0x1b4, masked 334). Body unchanged at 1509.
// M3 lane GD r75 (20 untried compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660, 0x1f50e0 and 0x146650 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, frame 0x1ac,
// 79/77 calls, aligned 1193, masked 352; body unchanged). Batch 1 (12): case 1/6 positive `if/else` dropping
// `lined_up` (`1511`, `7132 B`, masked `316`); separate `up` + `!function_210770(..., &vector)` (`1598`, `7116 B`,
// masked `320`; + positive `if/else` `1582` at `7132 B`; + `handled` reuse `1582` at `7132 B`); `clear`/`play`
// pending-animation CFG with `unknown6cc` re-test (`1608`, `7160 B`); direct inline `point2f` jump stores dropping
// `actor_path_jump_pending` (`1638`, `7196 B`, `77/77` calls, masked `320`; + case 1/6 positive `if/else` + direct
// `up`/`vector` `1634`, masked `313`); `if/else` `*reached` + `actor_get` path check (`1638`, `7108 B`); `direction.k`
// after `switch` + `0.0f` after `0x210770` (`1602`, `7108 B`); full clean combo (`1712`, `77/77`, masked `316`; +
// per-case `facing.k` + `normalize3d` `1644` at `7100 B`, masked `312`; + 16-byte jump copy `1660` at `7084 B`).
// Batch 2 (8): case 1/6 3-break split dropping `lined_up` (`1571`, `7132 B`, `80/77`, masked `310`; identical with
// `case 5` first; + `!moved`-first `1570`, + direct `up`/`vector` `1520` at `7136 B`, masked `304`); short-circuit
// `&&` lined-up test (`1601`, `7108 B`, masked `309`); 3-break + direct `point2f` jump + direct `up`/`vector` (`1653`,
// `78/77`; + per-case `facing.k` + `normalize3d` + `handled` `1626`; + shared probe direction `1607`, `7100 B`,
// `+0x13`, frame `0x1b0`, aligned `1082`). Body unchanged at 1509.
// M3 lane GA r137 (18 untried compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660, 0x1f50e0 and 0x146650 all MATCH throughout; control 1509 at 7132/7132 B, +0x2, frame 0x1ac,
// 79/77 calls, aligned 843, masked 360; body unchanged). Batch 1 (12): `vector3f_scale(&throttle, scale, &throttle)`
// (`1509`, `7132 B`), `point_offset_along_vector` + `vector3f_add` target offsets (`1509`, `7132 B`), and `bool moving
// = dot > threshold;` (`1511`, `7132 B`, aligned `841`); default `mode = 0x6000086` dropping `armed` (`1561`, `7132 B`,
// exact `1686/1686` insns); single-reset `bool wove` (`1579`, `7116 B`); `long shift`/`limited` (`1595`, `7116 B`);
// `ratio < 1.0f` and `<= 0.99f`/`0.95f` compares (`1610`, `7108 B`); combined clean forms (`1562`, `7132 B`, masked
// `343`; + `function_1f50e0` veto + direct `point2f` jump stores `1589` at `7188 B`, `77/77` calls, aligned `802`,
// masked `316`; + staged weave rotation + single `override_axis` switch `1636` at `7088 B`, `+0x13`, frame `0x1b0`,
// `77/77`; minimal `1667` at `7060 B`, frame `0x1ac`; + `actor_get` path check `1624` at `7088 B`, `+0x36`, frame
// `0x1b0`). Batch 2 (6): unified request union across all four `function_e6900` sites ties `1509` (`7132 B`, same
// code); combined `vector3f_scale` + `point_offset_along_vector`/`vector3f_add` + `moving` init + `handled` reuse
// `1510` (`7132 B`); default `mode` + `handled` reuse + `vector3f_scale` `1511` (`7132 B`); `if/else` for `unknown6d1`
// `1562` (`7132 B`, aligned `827`); staged weave rotation + `handled` + `vector3f_scale` `1570` (`7152 B`, `+0x13`,
// frame `0x1b0`, aligned `752`); `real_truncate` for `unknown620` `1577` (`7132 B`, aligned `758`, masked `349`). Body
// unchanged at 1509.
// M3 lane GD r78 (16 untried compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660, 0x1f50e0, 0x146650 and 0xe70b0 all MATCH throughout, plus 0x1f5560 and 0x1a9b50 MATCH in
// batch 2; control 1509 at 7132/7132 B, +0x2, frame 0x1ac, 79/77 calls, aligned 1193, masked 352; body unchanged):
// Batch 1 (10, src/unknown_1f6090.cpp): `mode == 0x4000089` / `else if (mode != NONE)` storing `unknown7fc` in both
// arms 1613 (`7144 B`); standalone `if/else` `*reached` 1644 (`7112 B`); `facing.i * ... + (j*j + k*k)` turning dot
// 1578 (`7132 B`); De Morgan `0x27`-first `if/else` and `if (scale > ratio)` throttle clamp both tie 1509 (`7132 B`,
// same code); `bool locked` for `unknown6d1` 1595 (`7116 B`); case 1/6 ternary `lined_up` with nested `surface` guard
// 1579 (`7132 B, mk=329`); case 5 `request.point`/`type` ahead of `away` lookup 1512 (`7132 B, mk=317`); `ready =
// !unknown6cc` + `cancel` pending-animation CFG 1583 (`7140 B`); existing helpers combined (`normalize3d`,
// `function_e70b0` at both `0x346` sites, `function_1f50e0` veto, `vector3f_scale`, `vector3f_add`) 1506 (`7116 B,
// -3 under bar, al=1176, mk=346`). Batch 2 (6, adding a 16-byte jump union on `s_actor_view` with a cast-free 3-arg
// `point2f const *` `static inline actor_path_jump_pending` and typed 16-byte tail jump copy): standalone 1616
// (`7096 B, 79/77 calls, mk=320`, still out of line); + the 5 existing helpers 1602 (`7092 B, mk=327`), without
// `function_e70b0` 1611 (`7092 B, mk=309`), + per-case `facing.k` 1733 (`6976 B, mk=311`), + single `switch
// (override_axis)` + case 5 order + nested surface guard 1733 (`6960 B`), + `ready`/`cancel` + case 5 order +
// per-case `facing.k` 1711 (`6996 B, al=1101`). Body unchanged at 1509.
// M3 lane 13 r233 (fast with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590 and 0x26d100, MATCH each run; control 1509 at
// 7132 B, frame 0x1ac). Forms: the once-only request without its unit-index local 1596 (7116 B); the 0x449/0x44a flags
// as one chained store 1509; `armed` declared at the top of the weapon block 1509; the creation record as a byte array
// of the same size 1509 (the three the same code); the 0x114b60 call reading the named unit index 1602. Body unchanged.
// M3 lane GD r82 (22 untried compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660, 0x1f50e0, 0x146650 and 0xe70b0 all MATCH throughout, plus 0x137fe0 MATCH in control; control
// 1509 at 7132/7132 B, +0x2, frame 0x1ac, 79/77 calls, aligned 1198, masked 362; body unchanged). Batch 1 (16):
// merging `if (mode == 0x4000089 && actor->unknown26c == NONE)` ties 1509 (same code); target-only `dot3f` 1510
// (`7132 B`, masked 354); `surface_index` scoped inside `action == 0` 1514 (`7132 B`); `actor_path_jump_pending`
// taking `long actor_index` 1514 (`7132 B`, still 79/77 calls); dropping `start`/`end` locals in `action == 0` 1515
// (`7132 B`); case 6 reusing `target` for `entry_point` 1521 (`7120 B`, masked 354); simplified `count > 2` shift
// clamp 1526 (`7116 B`); ternary `surface` lookup ahead of `handled = true` 1536 (`7136 B`, masked 348); inner target
// `actor_get(actor_index)->unknown5ac != NONE` 1540 (`7132 B`, 80/77 calls); using `unit_index` throughout the weapon
// block 1590 (`7120 B`, `+0x13`, frame `0x1b0`: spills `mode` to `[esp+0x10]`, showing retail's re-reads of
// `actor->unknown018` after `0x10fcd0` match retail); dropping `unit_index` there 1596 (`7116 B`, masked 347); case 5
// dropping `vertices` local with `request.point` before `away` and `request.type` 1591 (`7120 B`, masked 315);
// standalone `vector3d_from_points3d` at both target offsets 1596 (`7116 B`, masked 347); standalone
// `vector3f_add_scaled` at kind-1 target 1596 (`7116 B`); case 6 `!function_210770(..., &vector)` keeping `point` for
// `0x1fa600` 1598 (`7116 B`, exact `1685/1685` insns, masked 314); combined existing helpers + `unit_index` + target
// reuse + `!function_210770(&vector)` 1592 (`7108 B`, `+0x13`, frame `0x1b0`). Batch 2 (6): case 6 `!function_210770`
// + case 5 order 1593 (`7120 B`, masked 314; + target reuse 1609; + ternary `surface` + target `dot3f` 1542 at `7132 B`,
// masked 334); GD r78's 5-helper `1506` bundle (`normalize3d`, `function_e70b0`, `function_1f50e0`, `vector3f_scale`,
// `vector3f_add`) + target reuse + `!function_210770` 1589 (`7104 B`, masked 316), + `!function_210770` + case 5 order
// + `vector3d_from_points3d` 1508 (`7120 B`, masked 316), + `vector3d_from_points3d` + `vector3f_add_scaled` + target
// `dot3f` 1506 (`7116 B`, aligned 1188, masked 345). Body unchanged at 1509.
// M3 lane 15 r227 (reduced-image screens with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0 and 0x146650,
// MATCH each run; control 1509 at 7132 B, frame 0x1ac). Retail keeps the input length in XMM2 from the root to the
// arrival test (its zero arm copies the zero into it); ours reloads the length's stack cell. Forms: the zero-length
// input falling back to the facing copy (not a second field read) 1591 (7120 B); the last-entry flag and entry pointer
// declared at the path block 1658; the scale and threshold declared after the radius 1639; the radius's no-block arm
// first (test negated) 1508 (an arm swap, not kept); the once-only request testing a unit-index local declared ahead
// of it 1611. Body unchanged.
// M3 lane GB r148 (15 untried compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660, 0x1f50e0, 0x146650 and 0x1fa600 all MATCH throughout; control 1509 at 7132/7132 B, +0x2,
// fr=0x1ac, 79/77 calls, al=541, mk=329; body unchanged): throttle switch cases in 2/3/0/1 order, weave `angle *=`
// with `distance < 1.6f`, and direction-first inline dots all tie 1509 (`7132 B`, identical code); `basis_dot_xzy`
// at all three inline dot sites 1522 (`7120 B`) and at the turning dot only 1596 (`7116 B`); `vector3f_negate_ab`
// in case 5 1600 (`7112 B`); `target` kind-1/kind-4 `else if` dropping `approached` 1567 (`7104 B, c=80/77`);
// trace case-0 fallback copying `origin`/`direction` 1578 (`7132 B`); cross-range `function_1fa600(vector3f *, long)`
// passing `(short)node->flags` (matches retail `movsx ecx, word ptr [edi]`, 0x1fa600 MATCH) 1578 (`7132 B`); case 6
// reusing `target` for `entry_point` with separate `up` and `!function_210770` into `point` 1598 (`7132 B, mk=309`);
// case 5 direct `pathfinding->vertices` with `request.type`/`point` before `away` and `vector3f_scale` 1591 (`7120 B,
// mk=302`). Batch 2 combinations of those case 6 and case 5 forms: together 1598 (`7132 B, mk=298`), + `0x1fa600`
// `long` flags 1598 (`7132 B, mk=310`), + existing 5 helpers (`normalize3d`, `function_e70b0`, `function_1f50e0`,
// `vector3f_scale`, `vector3f_add`) 1593 (`7120 B, mk=295`), + all plus `0x1fa600` `long` flags 1584 (`7120 B,
// mk=307`). Body unchanged at 1509.
// M3 lane 1 r245 (fast screen with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650,
// 0xe70b0 and 0x1fa600 MATCH each run; control 1509 at 7132/7132 B, +0x2, frame 0x1ac, aligned 837, masked 373; body
// unchanged). Frame order read from a frame-order listing: our cosine (three references, the second a reload) is
// placed ahead of the conversion result and joins the angle's cell at +0x10, the conversion result then opens the cell
// the sine, the unread second output and the round-trip distance join; retail has the conversion result with the
// cosine at +0x90 and the other three at +0x8c, which is what the placement gives if the cosine cannot share the
// angle's cell. Forms meant to keep it out: the angle's two adjustments written through a pointer to it 1509 (frame
// 0x1ac, aligned 881); sine and cosine set through a file-local helper taking their addresses 1588 (7120 B, frame
// 0x1ac); the half-turn flip in a file-local helper taking the angle's address 1634 (7088 B, frame 0x1ac): an address
// that only reaches inline code does not keep the cell apart. Statement order in the weave block: the half count ahead
// of the distance scaling 1509; the tick count ahead of the angle read 1509; the reset arm tested ahead of the flip
// 1509 (frame 0x1ac each).
// M3 lane GC r89 (15 untried compiled fast trials + 7 repros across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50,
// 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 all MATCH every run, 0 caveats; control 1509
// at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls, al=1193, mk=352; body unchanged): `memcpy` for the three move-request
// point/direction copies, dropping the redundant inner `actor->unknown5ac != NONE`, and existing `s_dwords3` for
// `*facing_out`/`*movement_out` all tie 1509 (`7132 B`, same code); typed `s_slot_object_view *` local in kind-4
// target 1509 (`7132 B, mk=357`); uninitialized `target` assigned in `else` of `entry->type == 6` 1538 (`7100 B,
// al=1187, mk=350`); `function_1469f0(4.0f)`/`function_1469f0(3.0f)` at `unknown634`/`unknown7f8` 1581 (`7132 B,
// c=81`, left out of line); `switch (actor->unknown5b0)` for cases 3/5 1590 (`7120 B`); `count - 1` clamped `> 5`
// after subtraction 1595 (`7116 B`); `long override_axis` keeping `<= 3` 1610 (`7108 B, al=1153`); strict `< 0.99f`/
// `< 0.95f` thresholds 1610 (`7108 B`); hoisting `!function_110ab0 && actor->unknown5d0` over kind-1/kind-4 1620
// (`7088 B, c=78`). Direct inline jump stores (`77/77` calls) + per-case `facing.k` + inline staged weave + `unknown6d1`
// `if/else` + `unknown6cc` re-test 1603 (`7148 B, fr=0x1b4, al=1163, mk=329`), + 16-byte struct copy keeping `jumped`
// 1591 (`7136 B, fr=0x1b4, c=77, al=1168, mk=337`), without staged weave 1625 (`7092 B, fr=0x1ac, c=77, mk=333`), and
// + unit-action state pointer + no-`jumped` 16-byte tail copy 1584 (`7136 B, +0x13, exact fr=0x1b0, c=78, al=1166,
// mk=340`). Body unchanged at 1509.
// The frame still differs at +0x2. The cosine takes the angle slot at +0x10 and loads twice instead of
// once at +0x90. Seventeen argument reads use +0x1c0 instead of +0x1c4. With copy_vector on the initial
// facing and throttle 1665, input and fallback 1685, turn and acceptance 1510, path case outputs 1607, typed collision
// normal and converted result 1581. Typed 0x4c character record 1509, unit_weapon_view_get 1509, both turn
// limits as selections 1596, vector3f_assign for the second trace axes 1510, dot_product2d in both path cases
// 1596. Both active bytes through function_1f8640 1676 (EDX base and LEA, two extra calls), shared signed
// path index 1510, radius read once then clamped 1510. Angle from signed amplitude 1592, scaled or full
// amplitude 1595, second trace testing only the additional limit 1621. Facing after a move or a non-crossing
// path without changing the move result 1596.
// M3 lane GB r156 (12 untried compiled fast trials with all 10 peers MATCH every run; control 1509 at 7132/7132 B,
// +0x2, fr=0x1ac, 79/77 calls; body unchanged): a file-local 7-argument trace wrapper passing NULL location at both
// `function_26c590` sites hits 1493 (`-16`, exact 7132/7132 B, 1695/1698 insns; NOT kept: one-caller helper); a
// file-local staged xzy-dot weave helper alone 1587 (`7120 B, fr=0x1ac`), + `normalize3d` 1571 (`7116 B`), + case 1/6
// boolean `||` lined-up and `moved` declared outside switch 1568 (`7136 B`), + `normalize3d` and `handled` reuse 1551
// (`7132 B`), + direct inline jump stores (`77/77` calls) 1629 (`7208 B`); standalone on HEAD: `moved` declared
// outside switch (keeping `if (moved && ...)` in case 1/6) 1509 (same code), nested `if (moved)` 1509 (same code),
// negated ternary lined-up 1511 (`7132 B`), boolean `||` lined-up (alone or + `moved` outside switch) 1579 (`7132 B`),
// a file-local typed unit-action reader at both `0x346` sites 1510 (`7132 B`, still folds `[edx+eax+0x36]`).
// M3 lane GB r158 (12 untried compiled fast trials with all 10 matched peers 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every run; control 1509 at 7132/7132 B, +0x2,
// fr=0x1ac, 79/77 calls; body unchanged). Structural `fr=0x1b0` lead: a file-local inline weave rotation using
// `basis_dot_xzy`, `cross3f` and `projection * axis->i`-first rows without a `vector_k` local (direct or staged
// outputs) drops `cosine` from 3 refs to 2, snapping `sine` to `[esp+0x8c]`, `cosine` to `[esp+0x90]`, exact
// `fr=0x1b0`, `+0x13` and exact `7132/7132 B` (`1571`, `1682/1698 insns`, `turned`/`angle` swapped at `+0x10`/`+0x1c`;
// angle-taking `sin`/`cos` or `sinf`/`cosf` variants stay out of line at `1832`, `c=80/77`). Standalone on HEAD:
// symmetric `actor->position.x + input->i` ties `1509` (same code); `shift` `PIN` ternary `1592` (`7120 B`); single
// `function_1fa7f0()` in `action == 0` `1602` (`7112 B, c=78/77`); `quaternionf` 16-byte tail copy `1603` (`7108 B`);
// `memcpy` 16-byte tail copy `1608` (`7104 B`); dropping `ratio` local `1615` (`7100 B`); preset `direction = *forward`
// ahead of `switch (axis)` `1644` (`7068 B`); combining staged `projection`-first weave + `memcpy` tail + no `ratio` +
// single `function_1fa7f0()` `1632` (`7092 B, +0x13, fr=0x1b0, c=78/77`). Body unchanged at 1509.
// F635. Still 0x1ac against 0x1b0, actor offset +0x68 against +0x58. Both path tests through
// actor_moving_get recover the EDX base and LEA at 1582. Movement view for path state, also for
// both indices or all shared fields, 1568 each. Entry validity gating arrival 1636, nullable
// entry selection 1670, validity with normalize3d 1630, flat vector3f_assign with normalize3d 1695.
// vector3f_assign for the turn input alone gives the 0x1b0 frame and one cosine load at +0x90
// but 1585 at +0x13. With both path tests 1588 and the extra load returns. With rotate_vector_170d70 1591.
// Stepwise planar dots at both path tests 1594. shape_dot on two or three headings 1591 each.
// Planar dot in the approach projection 1509, stepwise 1596. Motion from the final trace threshold
// 1602, a separate required dot on hit 1524. Shared turn permission 1509, sector result flag 1588.
// M3 lane GA r157 (22 genuinely untried compiled fast trials across 2 batches checking all 10 matched peers 0x1f38c0,
// 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every run, 0
// caveats; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls; body unchanged): standalone on HEAD: `else if`
// single-exit pending jump ties `1509` (`7132 B`); `function_e70b0` at site 1 only `1510` (`7132 B`) and at site 2
// only `1592` (`7120 B`); case 1/6 positive ternary `if/else` dropping `lined_up` `1511` (`7132 B`); `(word)override_axis
// <= 3` `1587` (`7108 B`); kind-1 `point_offset_along_vector` alone `1596` (`7116 B`). Existing rotation helpers with
// the 5 existing helpers (`normalize3d`, `function_e70b0` at both `0x346` sites, `function_1f50e0` veto, `vector3f_scale`,
// `vector3f_add`): `rotate_vector_170d70` `1582` (`7112 B, fr=0x1ac`; + `handled` reuse + `!function_210770(&vector)` +
// `else if` pending jump `1583`), `rotate_direction` `1582` (`7112 B, fr=0x1ac`; + extras `1583`), and `function_x84d9e8`
// + `point_offset_along_vector` + `handled` + `else if` pending jump `1580` (`7112 B, fr=0x1ac`). Direct in-block weave
// using `basis_dot_xzy` + `cross3f` + `projection * g_4687b0->i`-first rows recovers exact retail `fr=0x1b0`, `[esp+0x8c]`/
// `[esp+0x90]` sine/cosine and `+0x13` (still swapping `turned`/`angle` at `+0x10`/`+0x1c`): alone `1501` (`7144 B`, same
// `1501` staged with `cosine * turned.j/k` or `angle` declared first; with `up` pointer local or `dot`-before-`sin`/`cos`
// drops back to `fr=0x1ac` at `1579`, + 5 helpers `1573`, + `handled`/`!210770`/pending-jump `1576`, + case 6/5 `1572`,
// + `moved` outside switch `1539`); direct `basis_dot_xzy` + `cross3f` weave + the 5 existing helpers reaches `1478`
// (`7136/7132 B, +0x13, fr=0x1b0`, + `handled`/`!210770`/pending-jump `1482`; NOT kept: expands existing `function_x84d9e8`
// by hand and +4 B over retail, held as a patch). Body unchanged at 1509.
// M3 lane GD r100 (10 genuinely untried compiled fast trials plus 4 re-measurements across 2 batches checking all 10
// matched peers 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0
// MATCH every run; control 1509 at 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls; body unchanged): making the existing
// 4-argument `actor_path_jump_pending` `__forceinline` restores 77/77 calls at 1492 (`7208/7132 B, +0x2`, NOT kept:
// grows +76 B away from retail's 7132 B and force-inlines a one-caller helper); existing `vector3d_from_points3d` +
// `vector3f_add` + `point_offset_along_vector` + `vector3f_scale` combined and named `sine`/`cosine` locals with
// `function_x84d9e8` both tie 1509 (`7132 B`); existing `dot3f_kij` at the turning dot only 1510 (`7132 B`) and at both
// 3D dot sites 1591 (`7120 B`); case 1/6 dropping `lined_up` via `if (actor->unknown5d0)` / `else if (e70b0 != 5)`
// 1571 (`7132 B`); `vector3f_assign` on `turned` (recovering `fr=0x1b0` and `+0x13`) + `function_1f50e0` veto +
// `function_e70b0` at both `0x346` sites + `vector3f_scale` + `vector3f_add` 1584 (`7120 B, +0x13`); existing
// `copy_vector` on `*facing_out`/`*movement_out` 1587 (`7108 B`); existing `rotate_vector_146320` with named
// `sine`/`cosine` locals 1596 (`7116 B`); full clean bundle 1664 (`7216 B`). Body unchanged at 1509.
// F647. The frame still differs at +0x2. Turn input aggregate 1585 restores 0x1b0 and
// one cosine load at +0x90. Memory copies both ways 1509. Slot owner at both path
// gates 1568, actor_get on all four reads 1582 (both restore EDX and LEA).
// Horizontal input pair 1693. Saved movement mode 1509, action result object 1509,
// position into the request 1640, direct mode result 1591, valid direction before wait 1560.
// A common next weave tick gives 1476 at 7140 B. Keeping the inactive reset separate gives
// 1373 at 7152 B, restores ESI as zero and lines up both final jump sections. Both recover
// 0x1b0 but load cosine twice. Held as patches. NOT kept: one-use tick, merged stores after
// the threshold update and extra length. Conditional element with direct increment 1587.
// Facing from the forward vector 1707, both reverse axes by component 1595, cap read once
// 1576, common turn result 1553. Shared setup for entries 1/5/6 1669, one call for
// targets 3/5 1622, jump request initialized with type and flag 1510.
// M3 lane 5 r329 (8 fast trials; control 1509 at 7132/7132 B, +0x2, fr=0x1ac vs 0x1b0): retail inlines both
// jump-pending sites (77 calls against our 79), copying the direction's i/j as two dwords and storing the distance
// twice, and its tail copies 0x468..0x474 to 0x624..0x630 as one 16-byte record (three loads ahead of the stores, the
// 0x622 flag set after the first store). A four-real jump record type for both actor fields with the tail as one
// aggregate copy 1603 (7108 B), with the helper always-inline 1638 (7188 B); `override_axis` read before `axis` 1507
// (declaration order, under the keep bar); `unknown622` set ahead of the four copies 1509; the block lookup after the
// two short reads 1510; `threshold` before `scale` 1510; `throttle` before `facing` 1600 (7120 B); `entry` before
// `last` 1510. Body unchanged at 1509.
// M3 lane 16 r277 (reduced-image screens with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0,
// 0x146650, 0x1fa600 and 0xe70b0, all MATCH each run; control 1509 at 7132/7132 B, +0x2). Reading of the 0x267 arm:
// retail holds zero in ESI there (`xor esi, esi`, the 0x5d6 store from SI), so its false 0x6d1 arm loads its own
// `xor eax, eax`; ours zeroes EAX for the 0x5d6 store and sends the false arm into the true arm's byte store. Forms: the
// request block's unit read through `actor->unknown018` (the index kept for the calls) 1596 (7116 B); the move veto's
// NONE test through `actor`, only the call's argument through `actor_get` 1509 (same code); `distance` declared with the
// head's locals 1509 (same code); the 0x6d1 flag cleared first and set under the test 1573 (7132 B); the block lookup's
// index read through `actor_get` 1581 (7120 B). Body unchanged.
// M3 lane GA r166 (13 untried compiled fast trials across 2 batches with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590,
// 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every run; control 1509 at 7132/7132 B, +0x2,
// fr=0x1ac, 79/77 calls; body unchanged): re-reading `entry->surface_index` in the `action == 0` `else` path and
// duplicating `actor->unknown5d0 = false` into both `unknown4ac` sub-arms tie 1509 (`7132 B`); throttle `scale`
// ternaries 1576 (`7132 B`); kind-1 `ai_properties` `shift` ternary and pending-jump `if/else` dropping `jumped` alone
// both 1578 (`7132 B`); dropping `unit_index` in the entry-requests block, nested weave `if` dropping the comma
// expression with `short ticks`, and `switch (axis)` after `axis = override_axis` all 1591 (`7120 B`); dropping
// `unit_index` in the `unknown225` block (alone or in all three blocks), existing `vector3f_add` for the timed-jump
// target, and two `point2f` copies for the pending-jump tail all 1596 (`7116 B`); shared target-clear bool across
// kind-1 and kind-4 1620 (`7092 B, c=78/77`). Body unchanged at 1509.
// M3 lane GB r171 (10 untried compiled fast trials checking 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100,
// 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every run, 0 caveats; control 1509 at 7132/7132 B, +0x2,
// fr=0x1ac, 79/77 calls; body unchanged): weave `short ticks` (keeping the comma expression) ties 1509 (`7132 B`, same
// code); case-6 separate `vector3f up` alone 1512 (`7132 B`); passing `unit_index` to `action == 5`'s `function_e6900`
// 1514 (`7132 B`); case-6 reusing `target` with separate `up` 1523 (`7120 B`); second-trace `case 0: direction =
// *forward;` 1578 (`7132 B`); facing-switch `case 0: facing = v;` 1612 (`7096 B`) and with per-case `facing.k = v.k`
// 1701 (`7024 B`); dropping `current = actor_get(actor_index)` 1624 (`7092 B`); initializing `throttle` inside the
// branches 1691 (`7112 B, fr=0x1a0`); clean combined bundle (direct inline jump stores at 77/77 calls, `normalize3d`,
// `function_1f50e0`, `function_e70b0` at both `0x346` sites, case-1/6 positive `if/else`, `handled` reuse, `unit_index`,
// `short ticks`, case-6 `target`/`up`, and `case 0` aggregate copies) 1615 (`7096 B, fr=0x1ac`). Body unchanged at 1509.
// M3 lane GB r176 (15 untried compiled fast trials checking all 10 matched peers 0x1f38c0, 0x1c83c0, 0x1e2f50,
// 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every run, 0 caveats; control 1509 at
// 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls; body unchanged): `scale * throttle.*`, weave `unknown6fa + unknown6fa`,
// positive `if / else if` pending jump (no early return), and kind-4 outer `offset` + `object` local all tie 1509
// (`7132 B`, same code); kind-1 target dropping `reach` local (`actor->position.* + v.* * (along * 2.0f)`) 1508
// (`7132 B`, -1 under bar); `throttle.k/j/i *= scale` 1512 (`7132 B`); `switch (action)` in `entry->type == 2` 1514
// (`7132 B`); a file-local inline surface lookup returning the pathfinding pointer at both `action == 0` sites 1516
// (`7140 B, c=78/77`); `short surface_index` in `entry->type != NONE` 1591 (`7120 B`); weave `long half` without
// `short` casts 1594 (`7116 B`); a file-local inline surface getter at both `action == 0` sites 1595 (`7108 B,
// c=80/77`); case-6 single `vector3f up` reused across `function_1fa600`, `function_26d100`, `!function_210770` and
// `actor->unknown648` 1598 (`7116 B`); nesting `mode == 0x4000089` inside `if (mode != NONE)` 1659 (`7148 B`); combining
// `short surface_index`, single `up`, positive `if / else if` pending jump and nested `mode != NONE` scores 1651
// (`7144 B`) on HEAD and 1660 (`7140 B`) with `normalize3d`, `function_1f50e0`, `function_e70b0`, `vector3f_scale`,
// `vector3f_add` and `handled` reuse. Body unchanged at 1509.
// M3 lane 16 r285 (fast screens with 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650,
// 0x1fa600 and 0xe70b0, all MATCH each run; control 1509 at 7132/7132 B, +0x2). Reading of the entry's own movement
// block: retail keeps `surface` in EBX from its NULL store through the case 1/6 surface tests and passes `pathfinding`
// through ECX to its stack cell; ours gives `pathfinding` EBX (priority 25 over that block) and splits `surface` into
// three pieces (the NULL/lookup piece, the case 1/6 piece in EDI, and one with no register), so the surface tests
// reload it from the stack. Forms: the pending animation's dot with its last term as `actor->unknown290.i *
// direction.i` 1509 (same code); `surface = NULL` declared ahead of the `pathfinding` fetch 1510; `handled = true`
// ahead of the fetch 1511; the transition's node flags read in place (no `node` local) 1597 (7116 B); `*facing_out`
// stored ahead of `*type_out` 1509 (the output stores reorder, no gain). Body unchanged at 1509.
// Lane AO r21 (fast with the 10 matched peers listed above, all MATCH; control 1509 at 7132 B). Reading: retail forms
// the unit's action address with `add eax, ecx` before the 0x36 read at both sites, where its matched siblings
// 0x1e3b60 and 0x1f4a20 fold the same spelling into one address. Forms: the arrival radius as one conditional value
// 1592 (7120 B); the busy-unit and 0x6000084 stop arms joined into one test 1649 (7072 B); the weapon block's unit read
// from its local at every use 1590 (7120 B), from the actor at every use (no local) 1596 (7116 B); the zero-distance
// fallback from the facing copy 1591 (7120 B); the pending animation's two clears swapped, the weave's near test
// written distance-first, the armed flag set from its tests 1509 each. Body unchanged at 1509.
// M3 lane GB r178 (12 untried compiled fast trials checking all 10 matched peers 0x1f38c0, 0x1c83c0, 0x1e2f50,
// 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every run, 0 caveats; control 1509 at
// 7132/7132 B, +0x2, fr=0x1ac; body unchanged): combining aggregate `turned = { v.i, v.j, v.k }` (recovering retail
// `fr=0x1b0` and `+0x13`) with existing `function_e70b0` at both `0x346` sites gives 1573 (`7132/7132 B, fr=0x1b0`),
// with the 5 existing helpers (`normalize3d`, `function_e70b0`, `function_1f50e0`, `vector3f_scale`, `vector3f_add`)
// 1574 (`7116 B, fr=0x1b0`), with `moved` outside `switch (entry->type)` 1586 (`7136 B, fr=0x1b0`), with `play`+`valid`
// pending-animation CFG 1592 (`7152 B, fr=0x1b0`), with direct inline pending-jump stores (`77/77` calls) 1647 (`7196 B,
// fr=0x1b0`), with both the 5 helpers and inline jump stores 1624 (`7188 B, fr=0x1b0`), and with all plus 16-byte jump
// copy 1656 (`7212 B, fr=0x1b0`); aggregate `turned` with `function_1f50e0` veto alone 1593 (`7108 B, fr=0x1ac`) and
// with single `switch (override_axis)` + inline jump stores 1608 (`7112 B, fr=0x1ac`). Standalone on HEAD: existing
// `copy_vector(&turned, &v)` only 1591 (`7120 B, fr=0x1ac`); ternary weave `angle` scale 1591 (`7120 B, fr=0x1ac`);
// direct `&actor->unknown648` in case 6's `function_210770` 1552 (`7132 B, fr=0x1ac`). Body unchanged at 1509.
// On the 1320 body (#2228, #2229): the weave copy is an integer struct copy in retail followed by an in-place turn of
// `turned`; with `vector3f_assign` LTCG forwards v's cells, and every existing rotation spelling (function_x84d9e8,
// rotate_vector_170d70, rotate_vector_146320's or rotate_direction's body, 0x23d260's staged rows) gives the same code
// (1364 on the 1364 body); main's `vector3f turned = v;` copy back 1606 (fr=0x1ac); spellings that copy the axis into a
// local stay out of line (80 calls) 1766. The jump-pending helper stays out of line (79/77 calls): IL size 37, inline
// cost 15 at two sites of frequency 0.002/0.0009 (c2's (cost/freq + 6*cost)/7 test, limit 71: 1109/2520); typed fields,
// chained stores and a 3-argument form are 37-45; `__forceinline` (not kept) gives 77/77 calls but 1685. A typed
// `s_actor_path_jump` record copy in the tail 1331 (on the 1335 body: lea base pointers, not retail's load/store order).
// About 2800 content combinations on 1320 plateau at 1316-1318; the 1316 one needs a declaration move (match-only).
// Remaining drift: the facing switch's bounds check (+19), the case 1/6 splice (+29/-35), the pending block (+8/-6),
// the weave copy (-6). Splitting the pending-jump `||` guard 1488 on the 1509 body (duplicates the shared exit). Body
// unchanged at 1320.
// M3 lane GB r183 (10 untried compiled fast trials checking all 10 matched peers 0x1f38c0, 0x1c83c0, 0x1e2f50,
// 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every run, 0 caveats; control 1509 at
// 7132/7132 B, +0x2, fr=0x1ac, 79/77 calls; body unchanged): standalone on HEAD: `action == 0` indexing surfaces via
// `entry->surface_index` 1565 (`7132 B`), positive combined `&&`/`||` wrapping `case 1/6` (no `lined_up` local or
// early `break`) 1579 (`7132 B`), `switch (entry->type)` in the first requests block 1583 (`7132 B`), inner target
// `current->unknown5ac != NONE` (outer kept on `actor`) 1583 (`7140 B`), and staged `fi`/`fj` in the facing switch
// 1716 (`7008 B`). Passing a file-local cast-free jump-block view at `&actor->unknown464` to the existing 3-argument
// plain `static inline actor_path_jump_pending` auto-inlines both cold jump sites (`77/77` calls, no `__forceinline`,
// no shared-header edit): taking `point2f const *` 1639 (`7196 B, fr=0x1ac`), taking `vector3f const *` 1650 (`7200 B,
// fr=0x1ac`). Aggregate `turned = { v.i, v.j, v.k }` with existing `normalize3d` recovers exact retail `fr=0x1b0` and
// `+0x13` at 1573 (`7116 B, 79/77 calls`), with existing `rotate_direction` 1569 (`7120 B, fr=0x1b0`), and combined
// with `function_1f50e0` veto, the cast-free `point2f` jump helper (`77/77` calls), `vector3f_assign` facing, `moved`
// outside `switch (entry->type)`, inner `current->unknown5ac != NONE` and 16-byte tail jump copy 1608 (`7100 B, +0x13,
// fr=0x1b0, 77/77 calls`). Body unchanged at 1509.
// AC788. Still 1320 at +0x13, 0x1b0 frame, actor offset at ESP+0x64 against +0x58.
// Post-facing function_1f8660 1581. Optional 0x28 or 0x2c 1562, gate on chosen request
// 1541, all scalar requests together 1687. Carry creation index to equip test 1371,
// replacement tag past weapon check 1562, optional record 1551, tag on equipped path 1551.
// Shared forward projection 1655, NONE for automatic axis 1677, planar pairs 1613 (turn
// aligned at +0xbe9, last section 12 instructions early), opposite headings by negation 1687.
// Target from function_210850 result 1546, common projection fallback 1562, select height
// alone 1579. Follow-up for local or accepted movement 1562, jump or common output 1590.
// Positive distance for approach 1329 (7132 bytes, frame 0x1ac, actor offset +0x68),
// common object and marker request 1596.
// M3 lane GA r189 (20 untried compiled fast trials across 2 batches on the 1320 base with all 10 matched peers
// 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every
// run; control 1320 at 7148/7132 B, +0x13, fr=0x1b0, 79/77 calls; body unchanged): single-exit `else if` tail pending
// jump ties 1320 (`7148 B, fr=0x1b0`); existing `function_e70b0` at both `0x346` action reads 1326 (`7148 B,
// fr=0x1b0`); target-object and last-jump `vector3d_from_points3d`/`point_offset_along_vector`/`vector3f_add` 1330
// (`7132/7132 B, fr=0x1ac`); 16-byte `memcpy` tail jump copy 1333 (`7136 B, fr=0x1b0`, same 1333 with `else if` tail;
// + `function_e70b0` 1566 at `7140 B`); pending-animation `0.98f` `dot3f` 1377 (`7152 B, fr=0x1b0`); all 6 existing
// vector helpers together 1563 (`7144 B`, `vector3f_scale` on `throttle` or `case 5` alone 1577 each); direct
// `!function_210770(..., &vector)` in `case 1/6` 1566 (`7144 B, fr=0x1b0`); existing `copy_vector(&turned, &v)` 1585
// (`7148 B, fr=0x1ac`); cast-free jump-block view in `actor_path_jump_pending` (`77/77` calls) 1644 (`7220 B,
// fr=0x1b0`; + tail `memcpy`/`else if` & `copy_vector` 1655 at `7208 B, fr=0x1ac`); inlining both jump sites directly
// (`77/77` calls) 1665 (`7240 B, fr=0x1b0`; + tail `memcpy`/`else if` 1640 at `7216 B`; + `function_e70b0` & `default:`
// case 3 1608 at `7080 B, fr=0x1ac`; + all 6 vector helpers & tail `memcpy` 1611 at `7080 B, fr=0x1b0`); `default:`
// case 3 facing switch 1687 (`7004 B, fr=0x1b0`) and single `switch (override_axis)` 1686 (`7016 B, fr=0x1b0`). Body
// unchanged at 1320.
// M3 lane GB r193 (12 genuinely untried compiled fast trials across 2 batches on the 1320 base checking all 10 matched
// peers 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH
// every run, 0 caveats; control 1320 at 7148/7132 B, +0x13, fr=0x1b0, 79/77 calls; body unchanged): tail jump copy as
// two `point2f` assignments matches retail's pre-store load schedule (`ecx/edx/eax/pop edi/[ebp+0x624]/ecx/pop esi`)
// verbatim at `1322` (`7148 B, +0x13, fr=0x1b0`), whereas `unknown622 = true` + 16-byte `s_type_c3b527` copy uses
// base-pointer moves at `1331` (`7136 B, fr=0x1b0`); existing shared `vector3f_negate_ab` in `case 5` `1325` (`7144 B,
// +0x13, fr=0x1b0`); `entry->type == NONE && action == 5` single call via a `long` request local (`0x27` default,
// `0x28` when flag set) `1344` (`7136 B, +0x2, fr=0x1ac`), via a `short` request local `1520` (`7156 B, fr=0x1b0`);
// setting `actor->unknown7fc = mode` inside the `0x4000089` arm + `else if (mode != NONE)` `1479` (`7156 B, +0x6,
// fr=0x1b0`); pending-animation two-bool single-clear CFG reproduces retail's `0x1f67b7..0x1f67ef` block verbatim at
// exact `7132/7132 B` (`1541, +0x13, fr=0x1b0`; identical `1541` with `0x27`-first `if/else`); dropping `current` +
// inline ternary in `case 1/6` `1545` (`7132/7132 B, +0x2, fr=0x1ac`); `switch (axis)` in the facing override `1562`
// (`7144 B, fr=0x1b0`); reading both `0x346` unit-action sites through a file-local action-block view still folds the
// offset addition at `1577` (`7152 B, fr=0x1b0`); combining `short` request local, two-bool pending animation, 16-byte
// tail copy and `0x4000089` `unknown7fc` `1657` (`7148 B, +0x6, fr=0x1b0`). Body unchanged at 1320.
// Claude lane 1 r270 (53 untried trials on the fast screen, the ten matched peers above checked every run; control
// 1320 at 7148/7132 B, +0x13). T = the jump copied as two points, H = `handled` reused for the approach result, S =
// the case-6 result written straight into its vector, C = the movement block fetched before the actor pointer, L = the
// last request type in one local before a single call. T 1322, H 1581, S 1566, L 1344, TH 1375, TS 1327 (7132 B), TC
// 1358, TL 1310 (7148 B), HS 1380, HC 1311, HL 1373, SC 1521, SL 1319, THS 1383, THC 1325, TSC 1357, TCL 1551, HSC
// 1335, HCL 1297 (7152 B, +0x36, the best of the round), SCL 1554, THCL 1563, TSCL 1345, HSCL 1554, THSCL 1555; THSC
// 1304 (7148 B). NOT kept: every form with C at or under 1311 looks the actor up a second time (retail's opening does
// compute the actor's address twice, so C may well be right once the rest matches), and L loads 0x27 ahead of the
// tests where retail has two arms joining at one call. The last request as a ternary argument on the bases T 1320, TS
// 1578, TH 1369, THS 1584, the 0x27 arm first 1322, 1327, 1375, 1383, the ternary with the actor's own unit index
// 1320, 1578, 1369, 1584. With the pending-play flags: C alone 1545, L 1342, with T 1525, without C 1555, also without
// the `current` and `lined_up` locals 1533. The two traces without a result pointer through one seven-argument helper
// 1336 (7136 B), with C, L, T and the flags 1542; an unreachable default on the facing switch 1669 (7016 B), both
// 1643, with the jump assigned directly 1601 (7204 B), all 1570. The facing switch on all of those: the vertical part
// set in every case 1644, the first case copying the vector 1630, every case through vector3f_assign 1657, copy,
// assign and direct jump 1560, staged weave 1643. Body unchanged at 1320.
// M3 lane GA r196 (16 untried compiled fast trials across 2 batches on the 1320 base with all 10 matched peers
// 0x1f38c0, 0x1c83c0, 0x1e2f50, 0x26c590, 0x26d100, 0x1f8660, 0x1f50e0, 0x146650, 0x1fa600 and 0xe70b0 MATCH every
// run; control 1320 at 7148/7132 B, +0x13, fr=0x1b0, 79/77 calls; body unchanged): renaming `throttle`/`block`/
// `axis`/`override_axis`/`last` and a file-local inline unit-action reader at both `0x346` sites both tie `1320`
// (`7148 B, fr=0x1b0`, still folding the `0x346` offset); a separate up-vector local in case 6 `1323` (`7148 B,
// fr=0x1b0`); dropping `current = actor_get` with second-trace `case 0` aggregate copy `1547` (`7132/7132 B,
// fr=0x1ac`); `switch (entry->type)` in the requests block `1562` (`7144 B`); 3-argument `point2f const *` jump
// helper `1565` (`7140 B, fr=0x1b0, 79/77` calls); case 1/6 nested `else` without early `break` `1573` (`7148 B`);
// dropping `reach` with `*facing_out` before `*type_out` `1581` (`7156 B`); per-case `facing.k = v.k` with direct
// inline jump stores `1583` (`7112 B, fr=0x1b0, 77/77` calls; + 2-bool pending-animation CFG `1600` at `7092 B,
// fr=0x1ac`; staged x/y locals + `vector3f_assign` + inline jumps `1620` at `7096 B, fr=0x1ac`); case 1/6 inline
// `lined_up` ternary `1586` (`7160 B`); standalone facing switch `case 0: facing = v;` + per-case `k` `1661` (`7036 B,
// fr=0x1ac`), per-case `k` `1668` (`7032 B, fr=0x1b0`), staged x/y locals + `vector3f_assign` `1673` (`7020 B,
// fr=0x1ac`); nesting `mode == 0x4000089` inside `if (mode != NONE)` `1674` (`7160 B, fr=0x1b0`). Body unchanged at
// 1320.
// M3 lane 16 r300 (body written again from the listing, block by block; fast screens with matched peers MATCH every run
// unless said; control 1320 at 7148/7132 B, +0x13). The count here is by position, so any change of length moves it by
// hundreds; al = rows that differ once the listings are aligned: all / stack offsets masked / registers masked too.
// Control al 480/366/217. Best 1297 (7120 B, +0x9b, al 204/187/56, all ten matched peers MATCH), NOT kept: it needs an
// edit in 0x2702a0 and many of its parts are kept only with a match. Main's first differing row (+0x13) is the opening:
// retail looks the movement block up through its own actor fetch, ahead of the actor local. The rewrite's (+0x9b) is
// the length, where retail computes i * i ahead of j * j.
// The frame has one cause. 0x2702a0 reads its point through a pointer to its own parameter, so every caller's point
// counts as reachable from any later call; the case-6 point then stays live to the end and keeps six vectors of the
// target block out of the throttle's slot. With that parameter read directly 0x2702a0, 0x270400, 0x29e0f0 and 0x29e730
// still MATCH and the frame here becomes retail's (al 399/220/71 to 263/225/74, 1541 to 1304). On main's body that edit
// alone is 1604 (7164 B, al 677/448/313).
// What gave retail's rows: the block found first, override axis read ahead of axis; the radius as one conditional; the
// action read through a typed view; pending animation with a play and a valid flag; the weave turned in place; the
// facing switch on the override axis with the vertical part set in every case and no default; no else arm for moving;
// both traces with sector and pathfinding data named; the jump record passed as a typed record to a two-site helper; case
// 1/6 with moved declared ahead of the switch, the lined-up test held in a flag, its own up vector, and `inline` on the
// matched 0x1fa600; two point copies at the tail behind the 0x622 store; the first surface lookup by the local index and
// the second by the entry's own (retail works the index out twice); one action pointer assigned at both of its sites
// (retail adds the offset to a pointer there).
// Forms in order. New body 1563 (al 460/295/97); with `inline` on 0x1fa7f0 1563 (0x1f5ab0 loses its match); opening,
// radius, moving, boolean lined-up test 1305 (464/251/80); a two-site trace helper 1585; first trace named 1301
// (397/237/78); both traces, lined-up flag, own up vector 1541 (401/223/74); only the data named 1545; the last request's
// condition negated 1541 (same code); `inline` on 0x1fa600 1541 (399/220/71), on 0x1fa7f0 too 1541; an inline surface
// getter 1547 (not expanded). With 0x2702a0 changed 1304 (7140 B, 263/225/74), and on that: the inner target test on the
// actor, 0x27 arm first 1546 (254/228/74), a surface getter with the data passed in 1546 (same code), the data named 1547;
// the request in a local and the target test in a flag, first lookup by the entry's index 1549, second by it 1550
// (257/233/66), a short index 1536; a target test with its calls in one inline 1583 to 1594 (not expanded, a 78th call),
// with v ahead of last and entry 1586 and 1501; the shared action pointer 1549 (247/224/65), v ahead 1549, 1546; the
// inner target condition held in a bool 1543, with the outer one too and a short request 1297 (the best), without the
// short request 1549; the first request's unit read from the actor and the target test through a pointer 1549, 1539,
// 1534; one request local called after the chain 1543, 1529 (with an unsigned index), 1536 (short); the target test on the
// path record at 0x504, the request from a returning helper 1556, 1555 (not expanded), from a bool 1543.
// The same body from accepted forms only (main's opening; no second fetch or read, no `inline`, no moved declaration, no
// short request), with 0x2702a0 changed: 1577 (7112 B, +0x13, al 256/231/79), the same without the two held target
// conditions, with the request in a local 1577 (al 252/229/77). NOT kept: a rise in the count, though fewer rows differ.
// Left in the best form: the order of i * i at the length and of the weave's, the turning test's and the target's dots
// (operand ranks); the object table read early at the first object fetch; retail's own `mov ecx, 0x27` at the first
// request (here the two 0x27 arms always merge, retail has the 0x28 arm last above the shared call); retail's second
// compare of 0x5ac, with no store between the two (here it is folded away unless the pointer or the type differs); the
// throttle switch's shared arms; and the scratch register rotation, which one more short temporary in the last request
// puts right in four later places. Body unchanged at 1320.
/* what the actor is moving toward besides its path (from its 0x5ac) */
struct s_actor_target_view
{
	long object_index;
	short type;
};

static __inline real norm2_(vector3f *v)
{
	real i2 = v->i * v->i, j2 = v->j * v->j, k2 = v->k * v->k;
	real m = (real)sqrt(i2 + j2 + k2);
	if (!(fabs(m) < 0.0001f))
		vector3f_scale(v, 1.f / m, v);
	else
		m = 0.f;
	return m;
}

static inline bool unit_busy_(s_actor_view const *actor)
{
	long unit_index = actor->unknown018;
	return function_110ab0(unit_index);
}

static inline void const *block_first_(s_tag_array const *block)
{
	return (void const *)block->address;
}

// @retail 0x1f6090
void __stdcall function_1f6090(long actor_index, vector3f const *input, vector3f *facing_out,
	short *type_out, vector3f *movement_out, bool *turning, bool *reached)
{
	s_actor_movement_block const *block =
		(s_actor_movement_block const *)function_1e4a50(actor_get(actor_index)->unknown054);
	s_actor_view *actor = actor_get(actor_index);
	short override_axis = *(short *)actor->unknown454;
	short axis = actor->unknown5d6;
	vector3f facing = actor->unknown290;
	vector3f throttle = *g_4687a4;
	real scale = 1.0f;
	real threshold = 0.8660254f;
	bool last = false;
	s_actor_path_entry *entry = NULL;
	s_unit_action_view const *action;

	vector3f v = *input;
	v.k = 0.0f;
	real distance = norm2_(&v);
	if (distance == 0.0f)
		v = actor->unknown290;

	real radius;
	if (block)
	{
		radius = block->arrival_radius > 0.05f ? block->arrival_radius : 0.05f;
	}
	else
	{
		radius = 0.2f;
	}

	if (actor->unknown50c && actor->unknown504 == 1)
	{
		entry = (s_actor_path_entry *)&actor->unknown53c[actor->unknown53a];
		last = actor->unknown53a == actor->unknown539 - 1;
		if (entry->type != 2)
			*reached = radius > distance;
	}
	else
	{
		*reached = false;
	}

	/* a request made once */
	if (actor->unknown225 && !actor->unknown226 && !unit_busy_(actor) &&
		!actor->unknown264 && !actor->unknown229)
	{
		long unit_index = actor->unknown018;
		if (function_e70b0(unit_index).value == 0)
		{
			if (function_e68c0(unit_index, 0x33))
				function_114b60(NONE, 0x10, actor->unknown018, 0xd, NULL);
			actor->unknown226 = true;
		}
	}

	/* the requests the current entry needs */
	if (!*reached && block && !unit_busy_(actor) && function_1f8660(actor_index))
	{
		byte *unit = (byte *)object_get(actor->unknown018);
		action = (s_unit_action_view const *)(unit + *(short *)(unit + 0x346));

		bool busy = action->value == 6 || action->value == 7;
		if (busy)
		{
			function_e68c0(actor->unknown018, 0x27);
		}
		else if ((actor->unknown4ac == 6 || actor->unknown4ac == 5 || actor->unknown4ac == 3) &&
			!actor->unknown229 && (block->flags & 0x20))
		{
			if (action->value == 5)
				function_e68c0(actor->unknown018, 0x28);
			else if (!actor->unknown264)
				function_e68c0(actor->unknown018, 0x2c);
			actor->unknown5d0 = false;
		}
		else if (entry->type == 2)
		{
			long surface_index = entry->surface_index;
			if (surface_index != NONE && !actor->unknown264)
			{
				if (action->value == 5)
				{
					point3f position;
					vector3f forward;
					function_b9dd0(actor->unknown018, &position);
					function_b9fc0(actor->unknown018, &forward, NULL);
					s_request_move request;
					request.type = 0x22;
					request.point = position;
					request.direction = *(point2f *)&forward;
					request.unknown18 = true;
					function_e6900(actor->unknown018, (s_unit_request *)&request);
				}
				else if (action->value == 0)
				{
					s_actor_path_surface *surface = (s_actor_path_surface *)
						((s_pathfinding_data *)function_1fa7f0())->surfaces + surface_index;
					if (surface->unknown0a == 2)
					{
						*reached = true;
					}
					else
					{
						s_pathfinding_data *pathfinding = (s_pathfinding_data *)function_1fa7f0();
						surface = (s_actor_path_surface *)pathfinding->surfaces + entry->surface_index;
						point3f const *start = &pathfinding->vertices[surface->first_vertex];
						point3f const *end = &pathfinding->vertices[surface->second_vertex];
						s_request_move request;
						request.type = 0x22;
						request.point = *start;
						request.direction = *(point2f *)end;
						request.unknown18 = false;
						function_e6900(actor->unknown018, (s_unit_request *)&request);
					}
				}
				else
				{
					function_e68c0(actor->unknown018, 0x27);
				}
			}
			actor->unknown5d0 = false;
		}
		else if (entry->type == NONE && action->value == 5)
		{
			byte const *other = (byte const *)function_1e4990(actor->unknown054);
			long request;
			if (!(block->flags & 0x20) && (!other || !(*other & 2)))
				request = 0x27;
			else
				request = 0x28;
			function_e68c0(actor->unknown018, request);
		}
	}

	/* the unit's animation mode, taking the character's weapon for 0x4000089 */
	long mode = function_1f5f30(actor_index);
	if (mode == 0x4000089)
	{
		if (actor->unknown26c == NONE)
		{
			long unit_index = actor->unknown018;
			long first;
			long second;
			if (function_10f630(unit_index, &first, &second) && first != mode &&
				!function_10fcd0(unit_index, mode, 0x7000101, 0x7000101))
			{
				bool armed = false;
				long weapon_index = function_cbd50(actor->unknown018,
					*((signed char const *)((s_object_header_view *)g_4e0300->data)[actor->unknown018 & 0xffff].object + 0x212));
				if (weapon_index != NONE)
				{
					byte const *element = (byte const *)function_1e4ef0(actor_index);
					if (element)
					{
						long tag_index = *(long const *)(element + 0x48);
						if (tag_index != NONE && object_get(weapon_index)->tag_index != tag_index)
						{
							long placement[0xc4 / 4];
							function_b7930(placement, tag_index, actor->unknown018, NULL);
							long object_index = function_b7b40(placement);
							if (object_index != NONE && function_cd0c0(actor->unknown018, object_index, 4))
								armed = true;
						}
					}
				}
				if (!armed)
					mode = 0x6000086;
			}
		}
	}
	if (mode != NONE)
		actor->unknown7fc = mode;

	/* whether the actor may move, and a pending animation */
	if (actor->unknown267)
	{
		actor->unknown5d0 = false;
		actor->unknown5d6 = 0;
		actor->unknown6d1 = actor->unknown004 == 0xf || actor->unknown274 != NONE;
	}
	else if (function_1f50e0(actor_index))
	{
		actor->unknown5d0 = false;
		actor->unknown6d1 = false;
	}
	else if (actor->unknown6c8 != 0)
	{
		actor->unknown6d1 = true;
		actor->unknown5d0 = false;
		actor->unknown620 = (short)real_to_long(g_510c54->field_2_3 * 2.0f);

		bool play = true;
		bool valid = true;
		if (actor->unknown6cc)
		{
			vector3f direction;
			play = false;
			valid = false;
			if (actor->unknown686 > 0 && actor->unknown684 >= 1 &&
				function_2967b0(actor_index, (s_type_952051 *)actor->unknown688, false, &direction, NULL, NULL))
			{
				direction.k = 0.0f;
				if (function_30bf0(&direction) > 0.0f)
				{
					valid = true;
					play = dot3f(&actor->unknown290, &direction) > 0.98f;
				}
			}
		}
		if (play)
		{
			function_1f57f0(actor_index, actor->unknown6c8, NULL);
			actor->unknown6c8 = 0;
			actor->unknown6cc = false;
		}
		else if (!valid)
		{
			actor->unknown6c8 = 0;
			actor->unknown6cc = false;
		}
		else if (actor->unknown6cc)
		{
			actor->unknown44d = true;
		}

	}
	else
	{
		byte const *unit = (byte const *)object_get(actor->unknown018);
		action = (s_unit_action_view const *)(unit + *(short const *)(unit + 0x346));
		if (action->value != 0)
		{
			actor->unknown5d0 = false;
			actor->unknown6d1 = false;
		}
		else if (actor->unknown7fc == 0x6000084)
		{
			actor->unknown5d0 = false;
			actor->unknown6d1 = false;
		}
		else if (actor->unknown264 && !actor->unknown229)
		{
			actor->unknown5d0 = false;
			actor->unknown6d1 = true;
		}
		else if (actor->unknown3e2 > 0)
		{
			actor->unknown5d0 = false;
		}
		else if (actor->unknown7fc != 0x6000086 || (block && (block->flags & 2)))
		{
			actor->unknown5d1 = false;
		}
	}

	if (actor->unknown3e0 > 0)
	{
		actor->unknown449 = true;
		actor->unknown44a = true;
	}
	if (actor->unknown44d)
		actor->unknown6d2 = true;

	if (actor->unknown5d0 && !actor->unknown5d2)
	{
		/* weaving from side to side */
		if (actor->unknown481 && distance > 0.8f)
		{
			byte const *element = (byte const *)function_1e4ef0(actor_index);
			if (element && *(real const *)(element + 0x3c) > 0.0f && *(real const *)(element + 0x38) > 0.0f &&
				(function_26c180(actor_index), actor->unknown27c.unknown10 != NONE))
			{
				real angle = *(real const *)(element + 0x38);
				vector3f turned = v;
				long ticks = function_1469f0(*(real const *)(element + 0x3c));
				if (1.6f > distance)
					angle = (distance - 0.8f) * angle * 1.25f;
				short half = (short)(actor->unknown6fa * 2 / (short)ticks);
				if (half == 1)
					angle = -angle;
				else if (half > 1)
					actor->unknown6fa = 0;
				function_x84d9e8(&turned, g_4687b0, (real)sin(angle), (real)cos(angle));

				vector3f direction;
				function_210770(actor->unknown27c.point.output_index, &turned, &direction);
				s_sector_trace_result trace;
				long sector_index = actor->unknown27c.unknown10;
				s_pathfinding_data const *pathfinding = (s_pathfinding_data const *)function_1fa7f0();
				function_26c590(pathfinding, &actor->unknown27c.point.point,
					sector_index, NONE, &direction, 0.5f, NULL, (s_path_trace_result *)&trace);
				if (trace.blocked)
				{
					actor->unknown6fa = 0;
				}
				else
				{
					v = turned;
					actor->unknown6fa++;
					threshold = -0.2f;
				}
			}
			else
			{
				actor->unknown6fa = 0;
			}
		}
		else
		{
			actor->unknown6fa = 0;
		}

		/* the facing */
		if (override_axis >= 0 && override_axis <= 3)
		{
			axis = override_axis;
			switch (override_axis)
			{
			case 0:
				facing.i = v.i;
				facing.j = v.j;
				facing.k = v.k;
				break;
			case 1:
				facing.i = -v.i;
				facing.j = -v.j;
				facing.k = v.k;
				break;
			case 2:
				facing.i = -v.j;
				facing.j = v.i;
				facing.k = v.k;
				break;
			case 3:
				facing.i = v.j;
				facing.j = -v.i;
				facing.k = v.k;
				break;
			default:
				__assume(0);
			}
		}
		else
		{
			if (distance > 0.8f && threshold > 0.0f)
				threshold = 0.0f;
			if (actor->unknown5d1)
			{
				function_e64e0(input, &actor->unknown5f8, &actor->unknown290, false, &facing, &axis);
			}
			else
			{
				facing = v;
				axis = 0;
			}
		}

		/* turning in place or moving */
		real dot = dot3f(&actor->unknown290, &facing);
		if (actor->unknown604 && !(threshold > 0.99f))
			threshold = 0.99f;
		bool moving = dot > threshold;
		if (moving)
		{
			if (function_26bf10(actor->unknown018))
			{
				function_26c180(actor_index);
				if (actor->unknown27c.unknown10 != NONE)
				{
					vector3f const *forward = &actor->unknown290;
					vector3f direction;
					switch (axis)
					{
					case 0:
						direction.i = forward->i;
						direction.j = forward->j;
						direction.k = forward->k;
						break;
					case 1:
						direction.i = -forward->i;
						direction.j = -forward->j;
						direction.k = forward->k;
						break;
					case 2:
						direction.i = forward->j;
						direction.j = -forward->i;
						direction.k = forward->k;
						break;
					case 3:
						direction.i = -forward->j;
						direction.j = forward->i;
						direction.k = forward->k;
						break;
					}
					if (normalize2d((point2f *)&direction) > 0.0f)
					{
						vector3f converted;
						function_210770(actor->unknown27c.point.output_index, &direction, &converted);
						long sector_index = actor->unknown27c.unknown10;
						s_pathfinding_data const *pathfinding = (s_pathfinding_data const *)function_1fa7f0();
						s_sector_trace_result trace;
						if (function_26c590(pathfinding, &actor->unknown27c.point.point,
							sector_index, NONE, &converted, 0.4f, NULL, (s_path_trace_result *)&trace))
						{
							if (!(threshold > 0.95f))
								threshold = 0.95f;
							moving = dot > threshold;
						}
						if (trace.unknown1c && block->unknown04 * 1.5f > trace.unknown20 && trace.unknown20 > 0.0f)
							actor_path_jump_pending((s_actor_path_jump *)&actor->unknown464, (point2f const *)&direction, 0.75f);
					}
				}
			}
		}

		/* the throttle */
		real stopping;
		real round_trip;
		function_1f40b0(actor_index, &stopping, &round_trip);
		if (!actor->unknown4ae && stopping > distance)
		{
			if (distance > round_trip + 0.05f && stopping > round_trip)
			{
				real ratio = (distance - round_trip) / (stopping - round_trip);
				if (1.0f > ratio)
					scale = ratio;
			}
			else
			{
				scale = 0.0f;
			}
		}
		if (moving)
		{
			switch (axis)
			{
			case 0:
				throttle.i = 1.0f;
				break;
			case 1:
				throttle.i = -1.0f;
				break;
			case 2:
				throttle.j = -1.0f;
				break;
			case 3:
				throttle.j = 1.0f;
				break;
			}
			if (actor->unknown483)
				scale = 0.5f;
			if (block && block->maximum_scale > 0.0f && scale > block->maximum_scale)
				scale = block->maximum_scale;
			vector3f_scale(&throttle, scale, &throttle);
			actor->unknown604 = false;
			*turning = false;
		}
		else
		{
			actor->unknown604 = true;
			actor->unknown6d2 = true;
			*turning = true;
		}
	}
	else
	{
		actor->unknown604 = false;
	}

	*type_out = axis;
	*facing_out = facing;
	*movement_out = throttle;
	bool handled = function_1f58c0(actor_index, facing_out, type_out);

	/* the current entry's own movement */
	s_actor_view *current = actor_get(actor_index);
	if (current->unknown50c && current->unknown504 == 1 && !unit_busy_(actor) &&
		!handled && entry->type != NONE)
	{
		s_pathfinding_data *pathfinding = (s_pathfinding_data *)function_1fa7f0();
		s_actor_path_surface *surface = NULL;
		handled = true;
		if (entry->surface_index != NONE && pathfinding)
			surface = (s_actor_path_surface *)pathfinding->surfaces + entry->surface_index;

		bool moved = false;
		switch (entry->type)
		{
		case 1:
		case 6:
		{
			function_26c180(actor_index);
			*facing_out = v;
			*type_out = 0;
			*movement_out = *g_4687a4;
			actor->unknown6d2 = true;
			actor->unknown6d1 = false;
			if (actor->unknown27c.unknown10 == entry->node_index)
			{
				*reached = true;
				break;
			}

			bool lined_up = false;
			if (actor->unknown5d0)
			{
				if (v.j * actor->unknown290.j + v.i * actor->unknown290.i > 0.95)
					lined_up = true;
			}
			else if (function_e70b0(actor->unknown018).value == 5)
			{
				lined_up = true;
			}
			if (!lined_up || (surface && surface->type == 1 && (surface->flags & 1)))
			{
				actor->unknown5d0 = false;
				break;
			}

			point3f point;
			function_210850(&entry->point, &point);
			point3f target = point;
			bool crossing = surface && surface->source_output != surface->destination_output;
			if (entry->type == 6)
			{
				if (function_2702a0(actor_index, 0x11000555, 0x5000049, 0x6000086, 0x800001e,
					&point, g_4687a8, &target, NULL, NULL, NULL))
				{
					target.x = point.x;
					target.y = point.y;
				}
				else
				{
					target = point;
				}
			}
			moved = function_1f8160(actor_index, surface ? surface->types : NULL, &target, !crossing);
			if (moved)
			{
				*movement_out = *g_4687a8;
			}
			else if (crossing)
			{
				*movement_out = *g_4687a4;
				actor->unknown5d0 = false;
			}
			else
			{
				actor_path_jump_pending((s_actor_path_jump *)&actor->unknown464, (point2f const *)&v, 1.5f);
				moved = true;
			}
			break;
		}
		case 5:
			if (actor->unknown5d0)
			{
				function_26c180(actor_index);
				*facing_out = v;
				*type_out = 0;
				*movement_out = *g_4687a4;
				actor->unknown6d2 = true;
				actor->unknown6d1 = false;
				*reached = false;
				if (v.j * actor->unknown290.j + v.i * actor->unknown290.i > 0.95)
				{
					s_path_settings settings;
					function_1f9240(actor_index, &settings);
					point3f const *vertices = pathfinding->vertices;
					point3f const *end = &vertices[surface->second_vertex];
					if (function_26f2d0(&actor->position, end, &settings))
					{
						s_request_vector request;
						request.type = 0x2b;
						request.point = *end;
						point3f const *away = &vertices[surface->unknown0a];
						request.vector.i = away->x * -1.0f;
						request.vector.j = away->y * -1.0f;
						request.vector.k = away->z * -1.0f;
						if (function_e6900(actor->unknown018, (s_unit_request *)&request))
							*reached = true;
					}
					else if (function_1f8160(actor_index, NULL, end, true))
					{
						*reached = true;
					}
				}
				else
				{
					actor->unknown5d0 = false;
				}
			}
			break;
		}

		/* where the actor will face after the transition */
		if (moved && entry->type == 6 && !actor->unknown264)
		{
			s_pathfinding_node const *node = &pathfinding->nodes[entry->node_index];
			s_collision_result_1f6090 collision;
			point3f entry_point;
			vector3f up;
			collision.prefix.unknown24 = NONE;
			function_210850(&entry->point, &entry_point);
			function_1fa600(&up, (short)node->flags);
			if (function_26d100(&up, &entry_point, NULL, &collision.prefix) != NONE)
			{
				vector3f const *normal = (vector3f const *)((byte const *)&collision.prefix + 0x28);
				vector3f vector;
				if (!function_210770(entry->point.output_index, normal, &vector))
					vector = *normal;
				actor->unknown634 = g_510c54->game_time + g_510c54->field_2_3 * 4;
				actor->unknown638 = entry->point;
				actor->unknown648 = vector;
			}
		}
	}

	/* a target object */
	if (block && actor->unknown5ac != NONE)
	{
		s_actor_target_view *target_record = (s_actor_target_view *)&actor->unknown5ac;
		if ((block->marker_flags & 0x1803) && target_record->object_index != NONE &&
			!unit_busy_(actor) && actor->unknown5d0)
		{
			if (target_record->type == 3)
				handled = function_1f7c70(actor_index, 3, true, facing_out, type_out, movement_out);
			else if (target_record->type == 5)
				handled = function_1f7c70(actor_index, 5, false, facing_out, type_out, movement_out);
		}
		if (!handled)
		{
			bool approached = false;
			if (target_record->type == 1 && !unit_busy_(actor) && actor->unknown5d0)
			{
				s_slot_object_view *object = object_get(target_record->object_index);
				vector3f offset;
				vector3d_from_points3d(&actor->position, &object->unknown030, &offset);
				real length = function_30bf0(&offset);
				if (length > 0.0f && block->unknown04 * 2.0f + object->unknown03c > length)
				{
					real along = dot3f(&offset, &v) * length;
					if (along > 0.0f)
					{
						approached = true;
						if (dot3f(&v, &actor->unknown290) > 0.99f)
						{
							long shift = 1;
							s_object_definition const *definition = (s_object_definition const *)g_4e3b44[object->tag_index & 0xffff].bytes;
							if (definition->ai_properties.count > 0)
							{
								short count = *(short const *)((byte const *)block_first_(&definition->ai_properties) + 0xe);
								if (count > 0)
								{
									short limited = (count > 6 ? 6 : count) - 1;
									if (limited > 1)
										shift = limited;
								}
							}
							signed char types = (signed char)(1 << shift);
							real reach = along * 2.0f;
							point3f target;
							target.x = reach * v.i + actor->position.x;
							target.y = reach * v.j + actor->position.y;
							target.z = reach * v.k + actor->position.z;
							if (function_1f8160(actor_index, &types, &target, true))
							{
								function_1f9450(actor_index, target_record->object_index);
								target_record->object_index = NONE;
								target_record->type = NONE;
							}
						}
						else
						{
							*facing_out = v;
							*type_out = 0;
							*movement_out = *g_4687a4;
							actor->unknown6d2 = true;
							actor->unknown6d1 = false;
							actor->unknown5d0 = false;
						}
					}
				}
			}
			if (!approached && (block->marker_flags & 0xe0) && target_record->type == 4 &&
				!unit_busy_(actor) && actor->unknown5d0)
			{
				s_object_marker marker;
				point3f target;
				if (function_26fc80(actor_index, target_record->object_index, block->unknown04, &marker, &target))
				{
					vector3f offset;
					vector3d_from_points3d(&actor->position, &target, &offset);
					real length = magnitude3d(&offset);
					if (length > 0.0f &&
						block->unknown04 * 2.0f + object_get(target_record->object_index)->unknown03c > length &&
						function_1f8160(actor_index, NULL, &target, true))
					{
						function_1f9450(actor_index, target_record->object_index);
						target_record->object_index = NONE;
						target_record->type = NONE;
					}
				}
			}
		}
	}

	/* a jump toward the last point now and then */
	if (actor->unknown5d0 && last && actor->unknown5ac == NONE && !actor->unknown464 &&
		block && (block->flags & 8) && actor->unknown086 >= 3 && distance > 2.0f &&
		g_510c54->game_time - actor->unknown7f8 > g_510c54->field_2_3 * 3)
	{
		point3f target;
		vector3f_add(input, (vector3f const *)&actor->position, (vector3f *)&target);
		function_1f8160(actor_index, NULL, &target, false);
		actor->unknown7f8 = g_510c54->game_time;
	}

	/* the pending jump */
	if (actor->unknown264 || actor->unknown26c != NONE)
	{
		actor->unknown622 = false;
		return;
	}
	if (actor->unknown464 && !function_1f50e0(actor_index))
	{
		bool jumped = false;
		if (actor->unknown465)
		{
			s_request_jump request;
			memset(&request, 0, sizeof(request));
			request.type = 0x30;
			request.unknown04 = true;
			if (actor->unknown466)
			{
				request.direction = *(point2f *)&actor->unknown468;
			}
			else
			{
				request.direction = *(point2f *)&actor->unknown290;
				if (normalize2d(&request.direction) == 0.0f)
					request.direction = *(point2f const *)g_468778;
			}
			if (function_e6900(actor->unknown018, (s_unit_request *)&request))
			{
				function_1fb7e0(0x5a, actor_index, NULL, NONE, -1);
				jumped = true;
			}
		}
		if (!jumped)
			function_1e4260(actor_index);
		if (actor->unknown466)
		{
			actor->unknown622 = true;
			*(point2f *)&actor->unknown624 = *(point2f const *)&actor->unknown468.point.x;
			*(point2f *)&actor->unknown62c = *(point2f const *)&actor->unknown468.point.z;
		}
	}
}
