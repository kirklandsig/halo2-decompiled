// @flags /O2 /arch:SSE /Gr
// Earlier 1547 (4688/5128 B; was 1696, 4700 B): TEST_FIELD_BIT on weapon/seat/unit flags, x87 dx^2+dz^2+dy^2 order in actor_target_visibility, flags default check, vector3d_from_points3d + vector3f_add_scaled prop follow/lead, and fsubr minimum_range adjust. fecheck: behaves like retail
// 0x24cf66 (a layout flipper, score 2; an accepted loss) and gained nothing. Batch r294 (#574) lost 0x1c83c0 and
// 0x1e2f50 with it; r183 cleared 0x1e2f50's cost (see the aim
// push below) and the fast check then kept 0x1c83c0, 0x1e2f50 and all 43 matched callees. fecheck: behaves like retail
// on 6/6 in-game snapshots (caller 0x1e34e0 pushes actor_index; ret 4).
/* UNKNOWN_1FC7E0.CPP: one tick of an actor's combat: its state (+0x6fe), its
   target, its aim and the firing outputs (+0x810, +0x820, +0x824) that
   function_1e4390 hands to the unit (see docs/unknown_1fc7e0.md) */

#include "unknown_11c920.h"
#include "globals.h"
#include "hud_messages.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "unknown_0259a0.h"
#include "slot_handler.h"
#include "props.h"
#include "unknown_20fe20.h"
#include "unknown_1fb7e0.h"
#include "unknown_1e1f20.h"
#include "unknown_1e3920.h"
#include <math.h>
#include "vector_products.h"
#include "units.h"
#include "object_tag_definitions.h"

/* the actor (0x888 bytes) as its combat update reads it */
struct s_actor_combat_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x24 - 0x1c];
	short team;
	byte unknown026[0x7c - 0x26];
	long clump_object_index;
	byte unknown080[0x86 - 0x80];
	short alert_state;
	byte unknown088[0x223 - 0x88];
	bool unknown223;
	byte unknown224[0x229 - 0x224];
	bool unknown229;
	byte unknown22a[0x22c - 0x22a];
	point3f look_position;
	byte unknown238[0x264 - 0x238];
	bool unknown264;
	bool unknown265;
	byte unknown266;
	bool unknown267;
	byte unknown268[0x26c - 0x268];
	long unknown26c;
	byte unknown270[0x338 - 0x270];
	long prop_index;
	byte unknown33c[0x488 - 0x33c];
	bool unknown488;
	bool unknown489;
	byte unknown48a;
	bool unknown48b;
	bool unknown48c;
	byte unknown48d[0x490 - 0x48d];
	s_type_c3b527 unknown490;
	bool unknown4a0;
	bool unknown4a1;
	bool unknown4a2;
	byte unknown4a3[0x5d0 - 0x4a3];
	bool unknown5d0;
	byte unknown5d1[3];
	bool unknown5d4;
	byte unknown5d5[0x620 - 0x5d5];
	short value620;
	byte unknown622[0x6d0 - 0x622];
	bool unknown6d0;
	byte unknown6d1[0x6f8 - 0x6d1];
	bool aiming;
	byte unknown6f9[0x6fc - 0x6f9];
	word unknown6fc;
	short state;
	short timer;
	short unknown702;
	short shot_delay;
	short blocked_ticks;
	short special_cooldown;
	short unknown70a;
	bool special_pending;
	bool second_barrel;
	bool special_second_barrel;
	byte unknown70f;
	real blend;
	bool unknown714;
	byte unknown715[3];
	long unknown718;
	byte unknown71c[4];
	word unknown720;
	short target_type;
	union
	{
		long prop_reference;
		s_type_c3b527 point;
	} target;
	long target_ticks;
	bool unknown738;
	bool unknown739;
	bool unknown73a;
	bool unknown73b;
	bool unknown73c;
	byte unknown73d;
	short visibility;
	bool unknown740;
	byte unknown741[3];
	s_type_c3b527 aim_position;
	real target_distance;
	vector3f aim_direction;
	real aim_distance;
	s_type_c3b527 aim_base;
	point3f aim_point_base;
	vector3f aim_offset;
	vector3f aim_offset_step;
	point3f aim_point;
	bool unknown7a8;
	byte unknown7a9[3];
	real unknown7ac;
	vector3f unknown7b0;
	byte unknown7bc[0x7c4 - 0x7bc];
	short unknown7c4;
	byte unknown7c6[0x810 - 0x7c6];
	dword flags810;
	byte unknown814[0x820 - 0x814];
	real first_scale;
	real second_scale;
	byte unknown828[0x888 - 0x828];
};
typedef char assert_actor_combat_view_size[(sizeof(s_actor_combat_view) == 0x888) ? 1 : -1];

static inline s_actor_combat_view *actor_combat_get(long actor_index)
{
	return (s_actor_combat_view *)(g_4f55f0->data + (actor_index & 0xffff) * sizeof(s_actor_combat_view));
}

/* the unit object as the update reads it */
struct s_combat_unit_flags_134
{
	dword unknown0 : 25;
	dword bit25 : 1;
	dword unknown26 : 6;
};

struct s_combat_unit_view
{
	long tag_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	byte unknown018[0xaa - 0x18];
	byte type;
	byte unknown0ab[0x134 - 0xab];
	s_combat_unit_flags_134 flags_134;
	byte unknown138[0x1fc - 0x138];
	short parent_seat_index;
	byte unknown1fe[0x2c4 - 0x1fe];
	real unknown2c4;
};

struct s_combat_weapon_object_view
{
	long tag_index;
	byte unknown004[0x16c - 0x4];
	word bit0 : 1;
	word bit1 : 1;
	word unknown16c : 14;
};

static inline s_combat_unit_view *combat_unit_get(long object_index)
{
	return (s_combat_unit_view *)((s_moving_object_header *)g_4e0300->data)[object_index & 0xffff].object;
}

/* a ramp of the blend factor per difficulty */
struct s_combat_ramp
{
	real start;
	real end;
	real seconds;
};

/* the character's entry for the weapon it holds (function_1e5280) */
struct s_combat_weapon_entry
{
	dword flags;
	byte unknown04[0xc - 0x4];
	real range;
	real minimum_range;
	byte unknown14[0x1c - 0x14];
	real unknown1c;
	byte unknown20[0x78 - 0x20];
	short special_mode;
	short type;
	real special_chance;
	real special_delay;
	byte unknown84[0x98 - 0x84];
	s_combat_ramp difficulty[3];
};

/* the character's entry for the unit's grenade type (function_1e5380) */
struct s_combat_grenade_entry
{
	byte unknown00[4];
	short grenade_type;
};

/* the weapon definition's barrels */
struct s_combat_weapon_data
{
	byte unknown000[0x2d0];
	long barrel_count;
	byte *barrels;
};

struct s_combat_blend_values
{
	real field_0;
	real field_4;
	real field_8;
	real field_c;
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
	real field_38;
	real field_3c;
};

/* doubles the firing rate of enemies of team 1 in a campaign game */
#define g_4f55e9 (g_4f55dc[13])

struct s_type_67e06b;
struct s_combat_delay;
struct s_combat_wait_range;

long function_1e1fd0(long actor_index);
void *function_1e5380(long actor_index);
s_type_67e06b *function_1fe0e0(long actor_index);
void function_1e4220(long actor_index, bool enabled);
bool function_1e2030(long actor_index);
void function_1fc710(long actor_index, point3f *position);
bool function_255ce0(long arg_0);
short function_cdff0(long unit_index, short grenade_type);
short function_cccd0(long unit_index, short grenade_type, short delta);
bool function_1e4310(long actor_index);
void function_26b770(long clump_index);
long function_113da0(long unit_index);
bool function_e4020(long arg_159e6d);
real function_1e9720(short kind, short team);
bool function_1fdbf0(long actor_index, short type);
bool function_1fdce0(long arg_0, short arg_1);
bool function_200110(long arg_0, long arg_1, point3f *arg_2, s_type_c3b527 *arg_3);
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *collision);
bool function_1ffbd0(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool flag, vector3f *direction,
	void *unknown0, void *unknown1, void *unknown2, void *unknown3);
bool function_1f50e0(long actor_index);
bool function_298b60(long actor_index);
bool function_298bc0(long actor_index);
void function_1fe120(long actor_index, vector3f *direction);
bool function_255d60(long arg_0, point3f const *arg_1, real arg_2, real arg_3, short *arg_4);
bool function_1fe1e0(long actor_index, real blend, s_combat_blend_values *out);
void function_1fed70(long actor_index, s_combat_wait_range const *range);
bool function_1fee20(long actor_index, s_combat_delay const *delay);
void function_1fe620(long arg_0, byte const *arg_1, byte const *arg_2);
real function_1e9700(short row);
real weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance);
real function_30bf0(vector3f *v);
bool function_1c8d20(long actor_index, long excluded_object, point3f const *origin,
	vector3f const *direction, long *blocking_index);
short __stdcall function_1c8df0(short arg_2, point3f const *arg_1, point3f const *arg_4, short arg_3,
	long arg_0, long arg_5, bool arg_6, bool arg_7, bool arg_8, long *arg_9);

/* one tick of the actor's combat */
// score 996 (was 1057): both follow and lead guards written as `(1.0f > x ? x : 1.0f) > 0.0f` (matching retail's
// `movss [1.0f]; comiss; jbe` at 0x1fd664 and 0x1fd705, 1057 -> 1000) and the aim-offset sum step-first (`vector3f_add`
// with `aim_offset_step` first, matching retail's load order at 0x1fd77d, 1000 -> 996 plain, 5120/5128 B, all 10 peers
// and layout flippers MATCH). Earlier 1057 (was 1065): the grenade block reads the unit index and the grenade type from their fields at both calls,
// no locals, and is then retail's instruction for instruction, registers included; 0x113da0's result is tested as a
// byte, as its other two callers do (retail `test al, al`). Earlier 1065 (was 1101): Frame 0xac vs 0xa4. The first weapon tag call still expands,
// the constant alert calls merge and the transition uses SI for the next state.
// M3 lane GD r26 kept calling existing matched function_1c8df0 (inlined at both visibility sites,
// replacing the local copy, 1547 -> 1129) and `if (weapon_tag_data->barrel_count <= 0) allowed = false;` in special_mode
// case 1 (1129 -> 1101 plain, 5112/5128 B, 1277/1284 insns, 55/55 calls, all 48 matched peers/callees MATCH). Remaining:
// 0x1fe0e0 inlines here where retail calls it, 0x1e4220 stays a call at three constant-bool sites where retail inlines it,
// frame 0xac vs 0xa4 (aim_position does not share with base), and late outputs/vector helpers. Tried on 1c8df0 base (fast,
// 41 trials across 4 batches; control 1547): call 1c8df0 alone 1129; + special_mode case 1 if-false 1102; + late
// fire/second_barrel/scale decls with scale=1.0f in fire arms 1115 (matches all 80 tail insns; with sw_if + MIN(1,x)>0 +
// vector3d_from_points3d on aim 1095 at 5128/5128 B, or + point_offset_along_vector on min_range 1095 at 1283/1284 insns,
// NOT kept: declaration move); vector3f_add on aim_offset/aim_point 1145 (1102 on core, mk 157; + direct cluster_index
// 1114, mk 149); MIN(1,x)>0 alone 1122 (1103 with sw_if); PIN macro 1539; switch case 2 first 1547; if/else-if
// special_mode 1121; direct cluster_index 1133; dot3f facing 1103; aim_point ptr 1209; aim_point_base ptr 1125;
// aim_position block before aim/transition 1106/1095 (fr still 0xac); long next_state 1099. M3 lane GC r25 measured direct
// actor->unit_index and grenade_entry->grenade_type in the grenade block (1102 -> 1099 alone, fixes 0x1fcba2..0x1fcbbf
// edi/esi verbatim) and scale = 1.0f in the three fire arms without moving declarations (1102 -> 1098 alone, matches
// 0x1fda9a..0x1fdb27 tail stores) -> 1090 plain (5140/5128 B, 1282/1284 insns, al 343, mk 181, all 46 matched
// peers/callees MATCH). Clean single-file trials on 1101 (fast control 1102): unknown7c4-- direct actor->state = 0 1254
// (fr 0xb0, al 354, mk 179; recovers 4 prologue byte inits and 0x1fcbfe -> 0x1fd3f2); goto-free if/else with reset flag
// 1254 (same code); scoped aim_position + late aim 1102; State 2 vector3f_scale + vector3f_add + point_offset_along_vector
// 1138 (al 337, mk 154; + goto-free 1204, al 333, mk 151); drop delta/lead 1102; point_offset_along_vector + vector3f_scale
// + length_sq3f + MIN(1,x)>0 1142 (al 317, mk 145; + direct cluster_index 1153, al 308, mk 138); point_offset_along_vector
// alone 1115; bottom State 2 helpers alone 1142; length_sq3f alone 1109; aim_offset_step first 1102; min_range + aim
// helpers 1122; scale-in-arms + bottom helpers 1097 (+ MIN(1,x)>0 1097 at 5128 B; + direct grenade 1090/1091, NOT kept:
// component subset); scale-in-arms + MIN(1,x)>0 1115; direct actor->state in transition on kept 1091. BLOCKED-BY 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0 (restored diagnostics): removing unnecessary `local_0 = &arg_2` in 0x200110 (0x200110 still
// MATCH) clears LTCG escape taint on aim_position so aim_position/base/direction pack automatically at 0x2c and recover
// retail's exact 0xa4 frame; paired with `inline` on 0x1e4220 (still MATCH, sole caller; alone 1361), /Ob1 on 0x1fdbf0's
// file (all 11 peers MATCH, keeps 0x1fe0e0 called at 0x1fc8b9; with inline 0x1e4220 on main 1246), direct 7c4-- reset,
// State 2 helpers, late tail decls, bool decl order, and (byte) on 0x113da0 (bool return on 0x113da0 regresses 0x113da0 to
// 5), 0x1fc7e0 reaches 976 (5132/5128 B, 1279/1284 insns, al 174, mk 50, first diff +0x3c3, first 306 insns byte-identical;
// NOT kept: outside-file body/flag/decl-move/cast); remaining gap on that lead is actor_index/entry splitting into esi/edi
// across 0x1fd12b..0x1fd5c3 (inline may-fire/target/transition helpers 1296/1039/1280; drop transition braces 976).
// Machine 3 review: the scale store moved into the three arms is match-only, and the direct-argument half was only
// plain-measured together with it, so both are held and the body stays at 1101; the direct arguments alone (retail
// re-reads both fields after the first call) can come back as their own full-check-measured change.
// M3 lane 15 r205 (fast screen with 0x1fc7e0 and 19 peers/callees, all at their baseline counts; control 1102 at
// 5112/5128 B, +0x2; body unchanged): `1.0f <= follow` and `1.0f <= blend.field_8` in the two State 2 tests 1102 (same
// code); `unit` from a conditional expression 1264; `may_advance` declared after `evaluated` 1102 (same code); `ticks >
// 2 ? ticks : 2` 1118 (5096 B); `rate < 0.0001f` 1102 (same code). Diagnostics, all restored: the 0x200110 cleanup alone
// (dropping `local_0`, or both `local_0` and `local_1`; 0x200110 still MATCH) 1110 (5104 B, frame 0xa0); the r26 lead
// re-measured at 976 (5132 B, first difference +0x3c3, 75 masked rows) and 1348 without /Ob1 on 0x1fdbf0's file, where
// 0x1fe0e0 expands here again; on that flag-free lead, one, two or three extra tests enclosing the 0x1fe0e0 call (a
// probe that changes behaviour) keep it a call at 992/994/1254, so this site is one halving too hot. Frame reading:
// retail keeps `may_advance` in a frame byte (five flag bytes and the +4 slot shift) where ours holds it in a register.
// `inline` on 0x1e4220 is match-only and the flag change is not allowed, so BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110
// stands.
// M3 lane GD r31 (12 fast trials with 23 matched peers/callees all MATCH each run; control 1102 at 5112/5128 B, fr=0xac,
// +0x2, al=456, mk=396; body unchanged): direct grenade args (`actor->unit_index`, `grenade_entry->grenade_type`) 1099
// (5108 B, al=448, mk=395, under keep bar), + direct `actor->state` in transition 1099 (al=444, mk=391);
// `point_offset_along_vector` on follow+lead 1102 (same code), + `time * velocity` first 1102; `vector3f_add` on
// `aim_offset_step` + `aim_point` 1118 (5096 B, al=432, mk=371: keeps `&actor->aim_point` in ESI across State 2); full
// State 2 `&actor->aim_point` helper bundle (`vector3f_add`, `vector3d_from_points3d` for distance_squared and aim,
// `point_offset_along_vector` on min_range) 1143 (5072 B, al=443, mk=381); `unknown7c4` `bool thrown` with direct
// `actor->state = 0; goto transition;` on decrement 1254 (5132 B, fr=0xb0, al=436, mk=380); split first gates 1102,
// `prop_ref_get` at both sites 1102, natural `<` float compares 1102 (same code each); `threshold` ternary + direct
// `actor->state` 1106 (al=451, mk=391); `state == 0 || state == 1 || state == 4` ramp order 1102 (al=464). Still
// BLOCKED-BY 0x200110, 0x1fe0e0 and 0x1e4220.
// M3 lane 12 r241 (fast screens with 0x1fe0e0, 0x1e4220, 0x200110, 0x1fdbf0, 0x1c8df0 and 0x113da0, all MATCH each run;
// control 1102 at 5112/5128 B, +0x2; body unchanged). All five trials sit on the r26 lead, rebuilt on the current file and
// re-measured at 976 (5132 B, +0x3c3; 133 aligned differences with stack offsets masked, 51 with registers masked too).
// Besides the two x87 square sums inside the expanded 0x1c8df0 (ours k, j, i; retail i in place, then k, then j), what is
// left on it is one allocation. From the join after the target block (0x1fd1a4) through the transition retail holds
// actor_index in ESI and entry in EDI, loading both on the three edges that enter that region (the state 4 arm ahead of
// its may_advance store, the skip edge of the target block, the reset block after its may_advance store) and at first
// use on the main path. Ours reads both from their homes at each use and only registers them inside the transition,
// entry in ESI first and actor_index in EDI. The allocator's ledger for the lead shows why: the actor_index piece that
// covers the whole region has five counted references (two ahead of the transition, three in it; its other argument
// uses in the region count nothing) and ends at a weighted cost of -2, so it stays uncoloured and the transition's
// entry piece (cost 6) takes ESI. Forms on the lead: direct `actor->unit_index` / `grenade_entry->grenade_type`
// arguments in the grenade block 973 (5136 B, the first difference moves to +0x413: retail's EDI/ESI pair there); the
// 0x298b60/0x298bc0 test as two nested ifs 976 (same code); the 0x1f50e0 result in a named bool 976 (same code); and two
// diagnostics that change behaviour, one more 0x1fe120(actor_index) call in the facing block 958 (5148 B) and two more
// 1021 (5160 B). With two the entry piece reaches back to the state 4 arm (retail's EDI load there) but actor_index
// still has no register in the region, so the missing weight is not just two references in that block. Nothing here
// is keepable on main (the lead needs `inline` on 0x1e4220, /Ob1 on 0x1fdbf0's file and the 0x200110 change); still
// BLOCKED-BY 0x200110, 0x1fe0e0 and 0x1e4220.
// M3 lane 12 r242 (fast screens with 0x1fe0e0, 0x1e4220, 0x200110, 0x1fdbf0, 0x1c8df0, 0x113da0 and nine more functions
// of the two callee files, all MATCH each run; control 1102 at 5112/5128 B, +0x2; body unchanged). The two call-pattern
// causes come without a flag line or an `inline` word when the callees' bodies are compiled in other files: 0x1e4220
// in a file without /Ob1 (it then expands at the three constant sites and stays a call at the fourth, retail's
// pattern) 1361 (5228 B); 0x1fe0e0 in an /Ob1 file (it stays a call) 1340 (5052 B); both 1246 (5136 B). With both,
// the 0x200110 cleanup (no parameter-address local for the point; 0x200110 still MATCH) 1236 (5128/5128 B, frame
// 0xa0); and the grenade countdown's decrement path as `actor->state = 0; goto transition;` 1013 (5152 B, frame 0xa4,
// first +0x6f). Retail shows that path: its `dec` at 0x1fcbf7 jumps to 0x1fd3f2, past the may_advance store at
// 0x1fd3ed that every other jump to the reset block goes through, and with it may_advance lives in the frame (retail's
// fifth flag byte). On that: the two blend tests as `(1.0f > x ? x : 1.0f) > 0.0f` 983; the existing vector helpers
// in the aim block (scale, add, offset along a vector, difference, squared length) 957 (5120 B); direct
// `actor->unit_index` / `grenade_entry->grenade_type` arguments 948 (5120 B; 160 aligned differences with stack
// offsets masked, 83 with registers masked too): the lead, held as a patch, since a body moved for its file's flags
// is kept only with a byte match. On the lead: the cluster index read at both uses 972 (aligned 158/78: retail's
// `cmp word ptr [eax + 0x2c], -1` then `movsx eax, word ptr [eax + 0x2c]`); the fire and second-barrel flags and
// the scale declared at their first use 999 (5100 B; aligned 141/68), with the cluster reads 996 (139/63). Without
// the moves nothing gains: cleanup + direct reset 1247 (5128 B, +0xb), with the helpers, tests and grenade arguments
// 1246, with only 0x1e4220 moved 1366, with only 0x1fe0e0 moved 1314. Left on the lead: actor_index and entry held in
// ESI/EDI from the join after the target block (r241's reading), the 0x113da0 result tested as a byte, the two x87
// square sums inside the expanded 0x1c8df0, and operand order in the aim block's scaled sums. Still BLOCKED-BY
// 0x1fe0e0, 0x1e4220 and 0x200110 on main.
// M3 lane GA r103 (17 compiled untried fast trials across 2 batches with all 19 matched callees MATCH throughout;
// control 1102 at 5112/5128 B, +0x2, fr=0xac; body unchanged): typed `s_unit_definition` seat lookup (`unit.seats.address`),
// `vector3f_scale` on `lead` alone, `MIN(x, 1.0f) > 0.0f` (`x > 1.0f ? 1.0f : x`), ternary `PIN` blend clamp, and
// `special_mode` `case 2:` before `case 1:` all tie 1102 (identical 5112 B code); multi-use `aim_base` pointer 1109
// (`5104 B`), direct `actor->state` in transition 1106 (`5108 B`), `shot_delay` `if`/`else` 1114 (`5100 B`),
// `factor = actor->blend` clamp 1114 (`5100 B`), `bit_vector_set`/`bit_vector_test` helpers 1117 (`5100 B`),
// `vector3f_add` on `aim_point` alone 1118 (`5096 B`), `difficulty` `if`/`else` 1121 (`5104 B`), 4-use `barrel` local
// 1122 (`5096 B, fr=0xb4`), target selection `switch` 1133 (`5108 B`), `scale = fire ? 1.0f : 0.0f` 1154 (`5068 B,
// fr=0xb0`), combined clean bundle (typed seats + direct grenade + `vector3f_scale` lead + `MIN(x,1)>0`) 1099
// (`5108 B`, -3 under keep bar, NOT kept; + `vector3f_add` `aim_point` 1116). Still BLOCKED-BY 0x1fe0e0, 0x1e4220
// and 0x200110 on main.
// M3 lane GB r103 (14 compiled untried single-file fast trials with all 16 matched callees MATCH throughout, 0x1fe620
// 373; control 1102 at 5112/5128 B, +0x2, fr=0xac, al=715, mk=127; body unchanged): `switch (next_state)` as `if/else
// if` 1060 (`5116 B, mk=146`, NOT kept: replaces retail's `dec eax` switch with `cmp` chains and aligns later rows
// only by length); second `switch (entry->special_mode)` as `if/else if` 1098 (`5116 B, mk=131`, -4 under bar and
// worse `mk`). Clean existing-helper trials: `dot3f(&facing, &actor->aim_direction)` 1102 (`mk=127`), `basis_dot_xzy`
// 1102 (`mk=129`), `vector3f_add(&actor->aim_offset, &actor->aim_point_base, &actor->aim_point)` 1118 (`5096 B,
// al=702, mk=115`), `point_offset_along_vector` on `min_range` alone 1114 (`5100 B, mk=123`), `vector3d_from_points3d`
// on `aim` alone 1110 (`5104 B, mk=125`), direct grenade + `dot3f` + `aim` `vector3d_from_points3d` 1103 (`5104 B,
// al=708, mk=124`), `(1.0f > x ? x : 1.0f) > 0.0f` alone on 1102 1103 (`5120 B, mk=121`), `point_offset_along_vector`
// on follow+lead 1102, combined `goto reset` chain 1102, direct `actor->target_type > 0` before `old_type` 1102
// (`mk=125`), late `fire`/`second_barrel`/`scale` decls without moving `scale = 1.0f` 1128 (`5092 B, fr=0xb0, al=679,
// mk=116`), inline `prop_ref_get(actor->target.prop_reference)` 1106 (`5108 B, mk=126`). Still BLOCKED-BY 0x1fe0e0,
// 0x1e4220 and 0x200110 on main.
// M3 lane GA r109 (11 compiled untried clean single-file fast trials + 5 restored lead diagnostics with all 18 matched
// callees MATCH throughout; control 1102 at 5112/5128 B, +0x2, fr=0xac, 1277/1284 insns, al=566, st=372, mk=194; body
// unchanged): clean single-file forms on HEAD: `vector3f_add(&actor->aim_offset_step, &actor->aim_offset, ...)` +
// `vector3f_add(&actor->aim_point_base, &actor->aim_offset, &actor->aim_point)` 1118 (`5096 B, al=536, mk=164`, +
// `vector3f_scale` + `point_offset_along_vector` on follow/lead 1118, `al=534, mk=162`); zero-goto structured `if/else`
// gates ending in `if (!may_advance) actor->state = 0;` 1254 (`5132 B, fr=0xb0, al=512, mk=187`); `do { ... } while
// (0)` gates 1469 (`fr=0xb4`); dropping `factor` local (clamping `actor->blend` in place) 1095 (`5112 B, al=494,
// mk=191`, NOT kept: -7 under bar and splits retail's single `[ebp+0x710]` store into two); `dot3f(&actor->aim_direction,
// &facing)` 1102 (`mk=193`), removing `goto aim;` (`if (actor->state == 0) next_state = NONE; else next_state = 0;`)
// 1102, and combined single `if` may-fire gates 1102 (same code each); ternary tail `flags810` stores 1125 (`5092 B`),
// flat `&&` target selection 1119, single post-branch `evaluated = true` 1167 (`fr=0xb0`). Restored diagnostics on the
// `0x1fdbf0` `/Ob1` + `inline 0x1e4220` + clean `0x200110` lead (all 4 files restored): rebuilt 942 at exact `5128/5128
// B, 1284/1284 insns, fr=0xa4, +0x6f, al=267, st=226, mk=98`; zero-goto structured `if/else` gates hits 940 at exact
// `5128/5128 B, 1284/1284 insns, fr=0xa4, +0x6f, al=265, st=224, mk=96` (0 masked diffs in first 306 insns; `ESI`/`EDI`
// allocation across `0x1fd1a4..0x1fd5c3` still unchanged, ruling out `goto reset;` vs structured `if/else` branch
// weights); removing `goto aim;` 942 and combined may-fire `if` 942 (same code); `do/while(0)` gates 1411 (`fr=0xa8`).
// Still BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110 on main.
// M3 lane 11 r222 (fast screen with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220 and 0x113da0, all MATCH each run; control
// 1102 with these peers, aligned 566, masked 194). A cross-reference scan of retail finds one call each to 0x1fe0e0
// (0x1fc8b9) and 0x1e4220 (0x1fc95d), both here, so no other caller explains the inlining. Forms: the cluster test
// through the existing `bit_vector_test(g_4e6948->active_clusters, state->location.cluster_index)` 1125 (5096 B); both
// blend tests as `!(1.0f > x) || x > 0.0f` (retail's `comiss` against 1.0 then the zero test) 1103 (5120 B); that
// plus the grenade block's direct `actor->unit_index` / `grenade_entry->grenade_type` arguments 1100 (5116 B, under
// the bar); the facing dot spelled i, j, k 1102 (emitted k, j, i: this build reverses the source sum and puts the aim
// member first in each product); spelled i, k, j 1102 (emits retail's j, k, i order; only the i product's operand
// order differs). Body unchanged; still BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110.
// M3 lane 4 r321 (fast screen with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220 and 0x113da0, all MATCH each run; control
// 1102; with stack offsets masked 1007 of 1284 rows align, with registers masked too 1150). The aim point through the
// existing `vector3f_add(&aim_point_base, &aim_offset, &aim_point)` (base first, as retail adds through a result pointer)
// 1118 (5096 B); special mode case 2 written like case 1 (`if (barrel_count <= 1) allowed = false;`) 1128 (5100 B);
// the tail's three non-scale flag updates through the existing `bit_vector_set` 1097 (5116 B, under the bar); the shot
// delay floor as an `if` on `ticks` 1121 (5096 B); the speed store tested on `!linear` 1103. Body unchanged; still
// BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110.
// M3 lane 5 r309 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1102 at 5112/5128 B, +0x2, aligned 566, register-masked 194; body unchanged). Frame reading: retail zeroes
// four flag bytes in the entry block and keeps them as may_advance +0x13, not_facing +0x14, evaluated +0x15, changed
// +0x16, in_range_check +0x17 (neither name nor count order); ours packs changed, in_range_check, not_facing and
// evaluated at +0x10..+0x13 and may_advance alone at +0x1b. Forms: evaluated set once after the target arms (ahead of
// the 0x1ffbd0 call) 1167 (5148 B, aligned 553), with the 0x200110 cleanup 1149 (5140 B); the cleanup alone and the
// cleanup with the direct reset re-measured 1110 / 1247 (5128 B, aligned 495; the frame is then retail's 0xa4 and
// may_advance a frame byte, as r242 found). Existing helpers: the tail's three non-scale flag updates through
// bit_vector_set 1097 (aligned 574, masked 189, the r321 form); that with the grenade block's direct
// `actor->unit_index` / `grenade_entry->grenade_type` arguments 1094 (5112 B, aligned 568, masked 188); that with the
// fire bit through bit_vector_set too (`if (fire) scale = 1.0f;` kept) 1096 (aligned 563, masked 197); that with the
// facing dot through dot3f, either argument order, 1091 (5116 B, aligned 577, masked 198: a positional gain from the
// length while the aligned counts get worse, not kept); the direct arguments with dot3f alone 1095 (aligned 559,
// masked 193); bit_vector_set with bit_vector_test for the cluster test 1120 (5100 B), with the direct arguments 1113.
// Still BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110.
// M3 lane GC r55 (16 compiled untried clean single-file fast trials + 8 restored lead diagnostics with all 46 matched
// peers/callees MATCH and 0x1fe620=373 each run; control 1102 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=364,
// mk=185; body unchanged): clean HEAD forms: pre-decrement/pre-increment on all timers `1101` (`al=354, mk=175`, fixes
// expanded `0x1c8df0` Site 1 x87 square-sum order); single `bool` dispatch for `function_1e4220` `1101` (`al=354,
// mk=175`, also swaps `aim_offset` add order); dropping `old_type` `1106` (`5108 B`); inlining `function_259a0` into the
// `special_chance` test `1129` (`5100 B`); `visibility` `if`/`else` `1098` (`5116 B, al=369, mk=188`, -4 under bar and
// worse `al`/`mk`) and `>= 0 && <= 1` `1102` (`al=370`); nesting or combining (`||`) the two `!actor->unknown48b &&
// in_range_check` range checks both `1122` (`5096 B, fr=0xb0`); ternary `unknown73b`, `difficulty` `case 3:`-first
// switch, and `rate = blend.field_0 * 2.0f` all tie `1102` (identical code); `if/else` cluster lookup `1269` (`5136 B,
// fr=0xb0`); `!view`-first visibility branch `1101` (`al=367`); `switch (next_state)` `case 1 -> case 2` fallthrough
// `1074` (`5104 B, al=306, mk=192`, NOT kept: puts `next_state` in `esi` across `switch (state)` where retail stores
// constants directly to `[esp+0x28]` and worsens `mk`); explicit `+=` `aim_offset` + `vector3f_add` `aim_point` `1119`
// (`5096 B, al=348, mk=169`); 4-site inline mask-bit helper for `flags810` `1103`. Restored 4-file diagnostics
// (`0x1fdbf0` `/Ob1` + `inline 0x1e4220` + clean `0x200110`; all 4 files restored): base lead `979` (`5140 B, +0x6f,
// fr=0xa4, ins=1280/1284, al=184, mk=64`); pre-decrement timers ties `979`; nested range checks `977` (`5128 B, al=198`);
// `next_state` fallthrough `983` (`al=136, mk=74`); `visibility` `if/else` `987`; explicit `+=` `aim_offset` `979`
// (`al=187`); `(byte)` on `0x113da0` `978`; diagnostic local copy of `actor_index` ahead of `target_type > 0` `953`
// (`5132 B, fr=0xa8, ins=1283/1284, al=171, mk=65` — immediately recovers retail's `ESI = actor_index` / `EDI = entry`
// coloring across `0x1ffbd0`, `0x1f50e0`, `0x298b60`, `0x298bc0`, `0x1fe120`, `0x1fe1e0`, `0x1fed70`, `0x1fee20`,
// confirming the remaining `ESI`/`EDI` gap is the live-range split cost on `actor_index`). Still BLOCKED-BY 0x1fe0e0,
// 0x1e4220 and 0x200110 on main.
// M3 lane 15 r211 (fast screen with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 MATCH and 0x1fe620
// 373 each run; control 1102 at 5112/5128 B, +0x2, aligned 566, masked 194; body unchanged): the cluster test reading
// `state->location.cluster_index` at both uses (no `cluster` local) 1121 (5108 B, aligned 562, masked 188);
// `not_facing = threshold > ...;` in place of the `if` 1094 (5116 B, aligned 564, masked 198; a length-only gain that
// moves away from retail, whose `comiss; jbe; mov byte [esp + 0x14], 1` is the current `if`; not kept); `threshold`
// as one conditional expression 1102 (same code); `actor->timer == 0 && !not_facing` in case 1/3 1101 (aligned 578,
// masked 198); the ramp picked as `&entry->difficulty[difficulty == 2 ? 1 : difficulty == 3 ? 2 : 0]` 1098 (aligned
// 577, masked 207); `0.33f * g_510c54->field_2_3` for the period 1102 (same code). Still BLOCKED-BY 0x1fe0e0,
// 0x1e4220 and 0x200110.
// M3 lane 5 r311 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1102 at 5112/5128 B, aligned 566, register-masked 194; body unchanged). The seat test, the target-type block
// and the timers agree row for row; the rest follows the 0x1fe0e0 and 0x1e4220 sites and the frame. Forms: transition
// `case 0` as `next_state = may_advance ? 1 : NONE;` 1107; `changed` as one `||`/`&&` expression 1207 (5092 B); `long
// difficulty` 1113 (5108 B); the tail as `if (entry) { ... }` in place of the early return 1102 (same code); `real
// scale = 0.0f;` at its declaration with no later store 1140 (5080 B). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110.
// M3 lane 7 r292 (fast screens with 0x1fe0e0, 0x1e4220, 0x200110, 0x1c8df0 and 0x113da0, all MATCH each run; control
// 1102 at 5112/5128 B, +0x2; with stack offsets masked 277 rows differ once aligned, 132 with registers masked too).
// The countdown's decrement path through a second label between the may_advance store and the state store (retail's
// `dec` jumps to 0x1fd3f2, past that store at 0x1fd3ed) 1254 (5132 B, frame 0xb0: the code of the direct-reset form,
// with may_advance a frame byte); the aim point sums with the offset spelled first 1102 (same code); the lead products
// with the time first 1102 (same code); the aim offset step as three written-out sums, step first, 1124 (5096 B); the
// unknown740 store ahead of may_advance in the facing block 1102 (aligned 274/130). Reading: past the head, the special
// mode and target blocks agree row for row apart from frame offsets; for the 0x113da0 and 0xe4020 calls retail holds
// unit_index in ESI and reloads unit, where ours keeps unit in ESI. Body unchanged; still BLOCKED-BY 0x1fe0e0, 0x1e4220
// and 0x200110.
// M3 lane 16 r257 (fast screens with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1102 at 5112/5128 B, +0x2; body unchanged). In this tree 0x1fe0e0 has one caller (this function), as in
// retail's call graph, so the link expands it here where retail calls it. Forms: the unit pointer as one conditional
// at its declaration 1276 (5152 B); the four flag bools declared changed, evaluated, may_advance, not_facing 1102
// (same code: their bytes do not follow declaration order); `in_range_check` declared at its 0x1e2030 call 1102 (same
// code); the cluster flag as `cluster == NONE || (active bits & mask) == 0` 1270 (5136 B); `evaluated = true;` once
// ahead of the two target arms 1285 (5144 B). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110.
// M3 lane 6 r312 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1102 at 5112/5128 B, aligned 372). Retail expands 0x1e4220 at the three constant-flag sites of the alert
// chain (the third tail-merged into the first) and calls it at the fourth (`alert_state < 6`); ours makes one merged
// call, since 0x1e4220's file is built /Ob1. `inline` on 0x1e4220's definition expands all four sites 1361 (5228 B),
// so the decision is the file flag's, not the keyword's. Forms: the entry lookup ahead of the 0x1fe0e0 call 1094
// (5116 B, aligned 400: a call-order swap picked by score, not kept); the unit pointer's null initialiser after the
// grenade lookup 1105; the entry and tag-data pointers cleared in an else arm of the weapon test 1266 (5140 B); the
// seat test's last bit read through `unit` instead of a second lookup 1263 (5088 B; retail looks the unit up again).
// Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged.
// M3 lane 1 r237 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1102; screened alone the reduced image builds this function differently, 1148 at 5172 B: list those peers).
// 0x1fe0e0's table read through a file-local inline accessor (one more inline level in the callee; diagnostic) 1102,
// still expanded here; an always-expand declaration of 0x1e4220 in this file 1102 (no expansion: the callee's file
// decides across files); the 0x73b store as an if/else 1115; the 0x738 test as one unsigned compare 1126 (5100 B); the
// target arm's two lookups declared first and assigned after 1102 (same code). Still BLOCKED-BY 0x1fe0e0, 0x1e4220
// (its file's /Ob1) and 0x200110. Body unchanged.
// M3 lane 1 r239 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1101 at 5112/5128 B). Forms: the projectile radius test and its proximity call as two nested ifs 1101 (same
// code); the blocked-tick bound written `60 * rate` 1101 (same code); the squared distance summed x, y, z 1101 (same
// code); the ramp chosen by an if/else-if chain in place of the switch 1120 (5104 B); the transition switch and the
// ramp test reading the state field at each use (no state local) 1105 (5108 B). Body unchanged; still BLOCKED-BY
// 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110.
// Reusing the evaluated point for the base or the second prop sample shrinks the frame to 0xa0, both
// 1109, also with the aim vector for both directions. All adjustments in that vector 1118. A separate
// prop output copied to the evaluated point 1021 at 5136 B, NOT kept: extra copy absent in retail.
// With the countdown resetting only the state, either reuse gives retail's 0xa4 and 5128 B, 1249
// at +0xb, also with the shared direction or movement and unit getters. The copied output then 1243.
// Clearing both pointers on the absent path 1184 at +0x15. A private entry and flag lookup with
// the presence test outside or inside 1165/1258. The actor offset still dies before the alert cases.
// M3 lane GB r121 (10 untried single-file fast trials with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and
// 0x1fdbf0 MATCH each run; control 1101 at 5112/5128 B, +0x2, fr=0xac, al=572, mk=211; body unchanged):
// `switch (type)` for target-change and target stores 1122 (5104 B, al=584, mk=224); `switch (actor->target_type)` for
// target evaluation 1281 (5152 B, fr=0xb0); `long type` 1110 (5116 B, al=609, mk=200); structured `if/else` removing
// `goto proximity` 1101 (same code); `vector3f_add` on `aim_offset_step` + `aim_offset` alone 1101 (al=570, mk=209);
// `if/else if` in place of `switch (state)` 1076 (5103 B, al=605, mk=225, NOT kept: drops retail's jump table);
// second `switch (entry->special_mode)` `case 2:` first 1101 (same code); ternary `flags810` bit updates 1124 (5092 B);
// direct `actor->first_scale` without `scale` local 1099 (5116 B, al=594, mk=235, -2 under bar); combined false alert
// arms `unknown488 || (!unknown4a1 && unknown4a2)` 1102. Still BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110.
// M3 lane 13 r231 (fast screens with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each
// run; control 1101 at 5112/5128 B, +0x2, aligned 566; body unchanged). Head reading: retail zeroes the entry and
// tag-data homes from EAX between the 0x1e1fd0 and 0x1e5380 calls, clears the unit home with an immediate after
// 0x1e5380 and makes a fresh zero for the 0x6fc/0x720 clears; ours keeps one zero in ESI from the first clear to the
// 0x720 store. Forms: the unit pointer declared ahead of the grenade lookup 1104; the entry and tag-data pointers
// declared after it 1110 (5104 B, aligned 587); the 0x6fc clear ahead of the unit lookup 1096 (one row moved ahead of
// the first branch, aligned 566 as control; not kept); the unit pointer cleared in an else arm 1264; the 0x720 clear
// ahead of the 0x714 store 1101; the blend record declared first, and aim_position ahead of origin, 1101 each (same
// code); `long old_type` 1122 (5120 B). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110.
// M3 lane GB r125 (12 compiled untried clean single-file fast trials with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220,
// 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=364, mk=185;
// body unchanged): `adjust * direction.{i,j,k}`, `vector3f_assign` for `lead`, flipped `<` blend clamp, `next_state`
// `case 3:` before `case 2:`, and State 2 `s_prop_datum *datum` local all tie 1101 (identical code); first
// `switch (entry->special_mode)` as `if/else if` 1102 (`al=385, mk=204`); `vector3d_from_points3d` + `length_sq3f`
// for `distance_squared` 1108 (`5104 B, al=352, mk=173`); `vector3f_add_scaled` on `min_range` adjust 1113 (`5100 B,
// al=360, mk=181`); `real_point3d_set` for `aim_point` 1127 (`5092 B, al=356, mk=175`); `type == 2` ahead of `type == 1`
// in target update 1135 (`al=404, mk=215`); `else if (actor->target_type == 2)` 1078 (`5128 B, al=367, mk=190`, NOT
// kept: retail at 0x1fcfe9 is a plain `else` with no `cmp 2`, positional length-shift only and worsens `al`/`mk`);
// flipped `!function_1c8d20` arms 1093 (`5128 B, al=455, mk=269`, NOT kept: swapped `if/else` and worsens `al`/`mk`).
// Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GA r129 (16 compiled untried clean single-file fast trials with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220,
// 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=489, mk=292;
// body unchanged): `actor->state != 4` in `special_mode > 0`, `special_delay` first, `1.0f + unknown_radius`,
// `ramp->seconds` first, negated-nonzero cluster bool, and `actor->state != 0` in blend failure all tie 1101
// (identical 5112 B code); `real delta = ramp->end - ramp->start` 1101 (`al=490, mk=294`); `if (!linear)` skipping
// false `unknown7a8` store 1106 (`5108 B, al=491, mk=295`); `word_flags_set` for `unknown6fc |= 1` 1107 (`5108 B,
// al=446, mk=289`); `in_range_check && !actor->unknown48b` 1117 (`5100 B, fr=0xb0`); explicit `+=` `aim_offset` alone
// (and with `actor->state != 4`) 1123 (`5096 B, al=492, mk=291`); calling `function_1469f0(0.33f)` for `period` 1132
// (`5096 B, fr=0xb0`, stays a call); bitfield union for tail `flags810` 1161 (`5056 B, fr=0xb0`); `aim_point_base` +
// `aim_point` pointers in State 2 1175 (`5044 B, fr=0xb4, mk=218`); nested ternary `function_1e4220` 1276 (`5112 B,
// al=486`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GC r65 (20 compiled untried single-file fast trials across 2 batches with 0x1c8df0, 0x200110, 0x1fe0e0,
// 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=456,
// mk=396; body unchanged): `1.0f <= x || x > 0.0f` and `(1.0f < x ? 1.0f : x) > 0.0f` on follow/lead, `dot3f` facing
// test (`al=454, mk=394`), `short cluster` local, and `unknown6fc` bitfield union all tie 1101 (`5112 B, fr=0xac`);
// `scale = 1.0f` inside each fire branch 1097 (`5140 B, al=444, mk=390`, -4 under bar); `aim_point_base` pointer alone
// in State 2 1108 (`5104 B, fr=0xac, al=420, mk=340`); `vector3d_from_points3d` on `aim` 1109 (`5104 B, al=448`);
// `point_offset_along_vector` on min-range adjust or all three State-2 offsets 1113 (`5100 B, al=452`); `vector3f_add`
// on `aim_point` alone 1117 (`5096 B, al=432, mk=371`); `fire`/`second_barrel` declared at Outputs (`t09` 1127 at `5092
// B, fr=0xb0, al=428`, + `scale = 1.0f` in arms 1119 at `5104 B, fr=0xac, al=423`); `aim_point` pointer alone 1182
// (`5040 B, fr=0xac`); `[0,1]` clamp ternaries (`lo`-first or `hi`-first) 1087 (`5120 B, fr=0xb4, al=443-447, mk=421`)
// and a 3-site file-local inline clamp helper (blend/follow/lead) `lo`-first 1099 / `hi`-first 1031 (`5108 B, fr=0xb4,
// al=460, mk=434`, NOT kept: grows frame away from retail's `0xa4`, emits an extra 3rd `comiss`, and worsens `al`/`mk`;
// `hi`-first ternary + `vector3f_add` + `scale` in arms 1101 at `fr=0xb0, al=407, mk=323`). Still BLOCKED-BY 0x1fe0e0,
// 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GD r70 (17 compiled untried clean single-file fast trials with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220,
// 0x113da0 and 0x1fdbf0 all MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=364,
// mk=190; body unchanged): direct `actor->unit_index` in the grenade block while keeping `short grenade_type` 1098
// (`5108 B, al=353, mk=187`, -3 under keep bar, NOT kept); direct `grenade_entry->grenade_type` while keeping
// `unit_index` 1105 (`5108 B, al=360, mk=188`); `long unit_index = actor->unit_index` at function top reused across
// unit lookup, seat test, `0x113da0` and `0xe4020` 1256 (`5116 B, fr=0xb0, al=354, mk=181`); `actor->target.prop_reference`
// direct with `prop_ref_get` 1105 (`5108 B, al=360`); swapped `actor->target.prop_reference != actor->prop_index` 1103;
// ternary target-type select 1150 (`5128 B, al=418`); `byte` bitfield at weapon `+0x16c` 1274 (`5108 B, al=388`);
// typed barrel struct, gate-local `unit_index` for `0x113da0`/`0xe4020`, passing actor cluster at `+0x254` to
// `0x1c8df0`, nested proximity `if`, `facing`-first dot products, explicit `actor->blend = actor->blend + ...`,
// `dy*dy + dz*dz + dx*dx`, `sqrtf(distance_squared)`, and nested `else` arms in the tail firing logic all tie 1101
// (`5112 B, fr=0xac, al=364, mk=190`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body
// unchanged at 1101.
// M3 lane GC r69 (14 compiled single-file fast trials, 10 untried, with all 6 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac,
// ins=1277/1284, al=866, mk=181; body unchanged): clamping `actor->blend` in place without `factor` 1094 (`5112 B,
// al=792, mk=177`, -7 under keep bar and replaces retail's `factor` register clamp); delayed `fire`/`second_barrel`/
// `scale` declarations with `scale = 1.0f` in each fire arm re-measured 1092 (`5128/5128 B, al=815, mk=153`: matches
// the entire 60-insn tail fire/scale block verbatim, NOT kept: declaration move and moved statement); `!(1.0f > x) ||
// x > 0.0f` at both follow/lead guards 1102 (`5120 B, al=866, mk=175`, same as `(1.0f > x ? x : 1.0f) > 0.0f`
// re-measured 1102, matching retail's `movss [1.0f]; comiss; jbe`); combining that guard with `vector3f_add` on
// `aim_offset` (step first) and `aim_point` 1117 (`5104 B, al=836, mk=147`, matching retail's 13-insn `aim_point`
// addition verbatim); `shot_delay` `if (ticks < 2)` clamp 1120 (`5096 B`); `special_mode` case 1 `allowed =
// barrel_count > 0` 1129 (`5100 B`); direct prop velocity without local, existing `prop_node_get` at both sites,
// nested `type == 1`/`2` changed checks, split reset guards, and split proximity barrel guards all tie 1101 (re-measured
// step-first `aim_offset` and ternary blend clamp also tie 1101). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's
// /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GD r74 (13 untried compiled single-file fast trials with all 6 matched peers 0x1c8df0, 0x200110, 0x1fe0e0,
// 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=866,
// mk=185; body unchanged): existing `prop_ref_get` at both `target_type == 1` sites, typed `s_unit_definition` seat
// lookup, existing `basis_dot_xzy` facing dot (either argument order, `mk=187`), existing `point_offset_along_vector`
// on follow and lead, scoped `old_type` inside `else if (actor->state != 2)` (`al=864, mk=183`), and `word flags16c`
// shift-and-test all tie 1101 (`5112 B, fr=0xac`); existing `distance_sq3f` for min-range 1112 (`5100 B, mk=183`);
// `state == 0` in blend failure 1112 (`5108 B`); `factor = actor->blend` before clamp 1113 (`5100 B`); step-first
// `vector3f_add` `aim_offset` + `vector3f_add` `aim_point` 1117 (`5096 B, al=836, mk=157`); direct `actor->state = 0;
// goto transition;` on countdown 1254 (`5132 B, fr=0xb0, al=813, mk=178`); direct inline follow difference-scale
// dropping `delta` 1089 (`5132 B, al=833, mk=204`, NOT kept: writes out `vector3d_from_points3d` + `vector3f_add_scaled`
// by hand, drops retail's `[edi+4]/[edi+8]` addressing, and worsens `mk`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its
// file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane 2 r230 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1101 at 5112/5128 B, aligned 566, masked 194; body unchanged). The facing vector declared ahead of the
// threshold 1101, at the top with the other points 1101, and the facing dot's i product written aim member first
// 1101 (the same code each: the sum and its products keep their emitted order whatever the declarations); the advance
// flag renamed 1101 (same code); the facing threshold as one conditional expression 1101 (re-measured, same code);
// the grenade block's type local declared ahead of the unit index 1094 (aligned 559: the block's EDI/ESI pair becomes
// retail's, a declaration order, so a lead under the bar, not kept). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 and 0x200110.
// M3 lane GC r74 (15 untried compiled clean single-file fast trials with all 6 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run, 0 caveats; control 1101 at 5112/5128 B, +0x2, fr=0xac,
// ins=1277/1284, al=901, mk=396; body unchanged): named `parent`/`seat` pointers with a seat-blocked bool, const-first
// facing threshold with facing-first `i, j, k` dot, typed barrel and projectile structs with `0.0f < unknown_radius`,
// separate `case 1:`/`case 3:` with named ramp `duration`, and nested `if` in `next_state` `case 1:` with `default:
// break;` all tie 1101 (`5112 B, fr=0xac`); combined `&&` grenade check with direct `actor->unit_index` and
// `grenade_entry->grenade_type` 1098 (`5108 B`, -3 under bar); 3-use `min_range` local 1098 (`5120 B`, -3 under bar);
// bitfield struct on `entry->flags` (`TEST_FIELD_BIT` bit 1) 1040 (`5128 B, al=929, mk=417`, NOT kept: replaces
// retail's `test byte ptr [edi], 2` with `mov/shr/test` and worsens aligned/masked counts); computing `period` inside
// each target arm 1085 (`5140 B, fr=0xb0, al=915, mk=462`, NOT kept: duplicates retail's single `period` computation,
// grows frame away from retail's `0xa4`, and worsens aligned/masked counts); flipped `!special_pending` with `short
// max_blocked` 1109 (`5104 B`); inlining `seconds` into `function_1469f0` with `default: break;` 1124 (`5104 B`);
// uninitialized target `type` with explicit `else` arms 1150 (`5128 B`); `aim_offset`/`aim_point` references in State
// 2 1182 (`5040 B`); `if/else` cluster test with existing `bit_vector_test` 1262 (`5128 B, fr=0xb0`); plain word `& 2`
// on weapon `+0x16c` 1274 (`5108 B`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body
// unchanged at 1101.
// M3 lane GD r77 (12 compiled untried clean single-file fast trials with all 6 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac,
// ins=1277/1284, al=866, mk=185; body unchanged): direct pool indexing for `weapon`, `memcpy` for `target.point`/
// `aim_position`, `word grenade_type`, `else if` gate chain, negated `!(a < b)` range checks (`al=912, mk=187`), and
// 3-use `aim_dir` pointer (`al=868, mk=183`) all tie 1101 (`5112 B, fr=0xac`); 2-use `dword *seed` in special mode
// 1098 (`5112 B, al=876`, -3 under bar); 3-use `special_type` 1032 (`5120 B, fr=0xb4, al=873, mk=225`), 3-use
// `special_mode` 1036 (`5128 B, fr=0xb0, al=891, mk=198`), and `real_truncate` for `period` 1036 (`5116 B, fr=0xb0,
// al=826, mk=188`, NOT kept: all three grow frame away from retail's `0xa4`, worsen `mk`, and cache fields or add a
// stack spill absent in retail); State 2 `is_second` bool 1121 (`5096 B, fr=0xb4`); nested `!actor->unknown488` alert
// chain 1263 (`5112 B`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GA r139 (15 untried compiled clean single-file fast trials + 1 pragma diagnostic with all 6 matched peers
// 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run, 1 reduced-image global caveat;
// control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284; body unchanged): `if (linear) actor->unknown7a8 = false;
// else { actor->unknown7a8 = true; actor->unknown7ac = speed; }` gives 1096 (`5116 B`, -5 under keep bar, worsens
// masked diff); `vector3f_scale` twice + `vector3f_add` on lead gives 1102 (`5120 B`); swapping `0.0001f > rate` to
// `rate >= 0.0001f` gives 1105 (`5108 B`); existing `scaled_difference3f` + `vector3f_add` on follow gives 1108
// (`5112 B, fr=0xb8`); existing `particle_direction_squared_2b` for min-range gives 1108 (`5104 B`, improves masked
// diff); explicit `offset + step` `aim_offset` gives 1123 (`5096 B`); caching `actor->flags810` in a local across
// primary and secondary tail updates gives 1142 (`5072 B`); sharing one `direction` difference vector across min-range
// `length_sq3f` and `function_30bf0` gives 1151 (`5068 B`); statement-by-statement `+=` facing dot, reordered facing
// threshold (`dist < 1.5f` and `0.70710677f + 0.17526217f * dist`), reversed blocked-ticks compare, nested enemy-rate
// `2.0f * rate`, ramp `ticks` local, nested `special_mode > 0` with `chance < special_chance`, `!function_cdff0` with
// pre-decrement `unknown7c4`, and `#pragma inline_depth(1)` (diagnostic; `0x1fe0e0` still inlines) all tie 1101
// (`5112 B, fr=0xac`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GD r81 (12 untried compiled clean single-file fast trials with all 6 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1279,
// al=866, mk=173; body unchanged): existing `vector3f_scale` for `lead` (keeping `vector3f_add_scaled`), that plus
// existing `point_offset_along_vector` on follow and lead, and reordered `state == 0 || state == 1 || state == 4 ||
// changed` ramp-reset test all tie 1101 (`5112 B, fr=0xac`); existing `bit_vector_set` for the four tail `flags810`
// updates 1102 (`5112 B`); direct `actor->target.prop_reference` with raw pool lookup (no `prop_reference` local) 1105
// (`5108 B, mk=171`); plain `(long)` cast for `period` 1106 (`5108 B, fr=0xb0`); explicit `if (ticks < 2)` / `else`
// `shot_delay` store 1113 (`5100 B`), and combined with delayed `fire`/`second_barrel`/`scale` declarations and
// per-arm `scale = 1.0f` 1104 (`5116 B, al=824, mk=149`); `aim_point_base` pointer with `vector3f_scale` + step-first
// `vector3f_add` + `aim_point` `vector3f_add` 1117 (`5096 B, al=821, mk=165`); existing `bit_vector_test` in place for
// `active_clusters` 1124 (`5096 B`); combined State-2 helpers (`vector3f_scale` + `!(1.0f > x) || x > 0.0f` + step-first
// `vector3f_add` + `aim_point` `vector3f_add` + min-range `vector3f_add_scaled` + `vector3d_from_points3d` for `aim`)
// 1137 (`5084 B, ins=1279/1279, al=830, mk=140`); `aim_point` pointer with `vector3f_add` + `vector3d_from_points3d`
// 1186 (`5036 B`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GD r83 (14 untried compiled clean single-file fast trials with all 6 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run; control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1279,
// al=866, mk=173; body unchanged): 3-use `aim_offset` pointer in State 2 gives 1100 (`5112 B, al=854, mk=170`, -1 under
// keep bar); `(x < 1.0f ? x : 1.0f) > 0.0f` on follow and lead gives 1102 (`5120 B, ins=1279/1279, mk=167`); existing
// `moving_object_get` for the three unit lookups, commuted `blend.field_4 + function_1e9700(15)`, `(j + k) + i` and
// `i + (j + k)` facing dot parenthesizations, `in_range_check = false` at declaration, `else` removing `goto
// transition` in State 2, `!(actor->target_ticks % period)` modulo test, `else` countdown decrements, follow-only
// `point_offset_along_vector`, and uncast `sqrt` `adjust` all tie 1101 (`5112 B, fr=0xac`); ternary `rate` doubling
// 1117 (`5096 B`); uninitialized `allowed` with `default: allowed = true;` in `special_mode` switch 1129 (`5100 B`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220
// (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GD r86 (16 untried compiled clean single-file fast trials with all 6 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0 MATCH every run, 1 reduced-image global caveat; control 1101 at 5112/5128
// B, +0x2, fr=0xac, ins=1277/1284, al=456, mk=396; body unchanged): `switch (actor->state)` for the State 4 / State 2
// aim block 1083 (`5128/5128 B, fr=0xb4, ins=1285/1284, al=458, mk=432`, NOT kept: grows frame away from retail's
// `0xa4`, replaces retail's `cmp 4 / cmp 2` chain, and worsens aligned/masked counts); both `special_mode` switches as
// `if/else if` 1098 (`5116 B, al=483, mk=421`, -3 under bar and worsens `al`/`mk`); named `span`/`denom` in ramp
// update 1100 (`5112 B, al=446, mk=386`, -1 under bar and one-use locals); `visibility == 1 || visibility == 0`,
// `target_type != 0` at both sites, `unit->unknown2c4 < 1.0f`, split 6-way entry gate `if`s, combined entry/unit gate,
// split post-eval guards, reversed `<=` range bounds, `if`-initialized `difficulty`, `shot_delay <= 0` with `2 > ticks`,
// and `flags810 |=` before `scale = 1.0f` with `second_scale = first_scale` all tie 1101 (`5112 B, fr=0xac`); combined
// `aim_point_base` + `aim_offset` pointers in State 2 1108 (`5104 B, al=420, mk=340`); `long next_state` 1112 (`5108
// B`); flat `if/else if` target `type` selection 1119 (`5116 B`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's
// /Ob1) and 0x200110. Body unchanged at 1101.
// M3 F610 (body unchanged at 1101): every timed transition written as a state or NONE scored 1088 (5128 B), NOT kept
// at review: next_state is already NONE there, so each NONE arm is a dead store that only shapes the code, and
// cases 2 and 4 then use SETE/LEA and NEG/SBB where retail branches and stores constants. Other trials from 1101:
// One target_type read 1039 (NOT kept: AX replaces two memory compares), evaluated point pointer 1068 (NOT kept:
// replaces a byte flag, frame 0xb4), real_pin on both weights 1087 (NOT kept: third compare, frame 0xb4).
// State 4/2 test results for may_advance 1094, once after proximity 1117, from range 1122, eligibility 1113,
// proximity result 1221, allowed by default 1270. evaluated from positive type 1237, from 0x1ffbd0 1164,
// direct reset on failure 1099, changed from type inequality 1176. Both clear results 1105, fire from pending
// 1096, from rate 1099, second barrel from pending 1104, unit_flags_set 1102. real_pin on ramp 1111, positive
// weights alone 1131. ai_distance_squared3d, shape_dot or shape_dot_reverse on separation, and carrying the
// 0x210850 base result each 1108. Both facing dot helpers, vector3f_assign on aim, game_seconds_to_ticks_round,
// shared grenade settings, actor_get, named parent tag, dword object flags, byte entry mask, one gate state read,
// typed prop state, typed 0x1fe0e0 result and bool first on 0x1e4220 each 1101.
// M3 lane 6 r322 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1101 at 5112/5128 B, +0x2). Forms: the third-kind cooldown store after the pending-flag switch 1101 (same
// code); the cluster index read once into a local ahead of the 0x739 store 1120 (5108 B); the 0x73a clear after the
// 0x73b store 1102; the 0x73c store ahead of the 0x739 store 1101 (same code); the projectile radius read through a
// pointer to the field at both uses 1093 (5116 B, NOT kept: retail's radius block is the control's code row for row,
// and the pointer adds an `add eax, 0xd0` retail does not have, so the gain is from the length alone); the point
// arm's 0x739/0x73c clears as one chained assignment 1101 (same code). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its
// file's /Ob1) and 0x200110. Body unchanged.
// M3 lane 16 r272 (H2M_FAST with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0 and 0x1fdbf0, all MATCH each run;
// control 1101 at 5112/5128 B, +0x2; body unchanged). An empty statement standing for one the release build compiles
// out, the form that matched 0x5e7f0, does nothing here: ahead of the special-mode block, under an
// `if (actor->state != 0)` at the transition, as the default arm of the state switch, after the countdown decrement,
// and ahead of the weapon test or of the 0x1fe0e0 call (which still expands) 1101 each (same code); one in its own
// block at each of the eleven failure tests after the target block 1110 (5116 B). A `short` failure code set at those
// tests and never read 1101: only the first aim-offset sum swaps its operands, to the order retail does not have. No
// `__stdcall`, here and at the caller's declaration, 1101 (same code: the argument stays on the stack). On lane 12
// r242's held lead (948 again, 5120 B; 218 aligned differences with stack offsets and addresses masked), diagnostics
// only: the tail's two flags and the scale declared at their first use with `scale = 1.0f` in the three fire arms 981
// (5136 B, 181 aligned), with the cluster index read at both uses as well 976 (175 aligned). The tail from the 0x1c8d20
// result on then differs only in the scratch register at three loads, so judge this lead by aligned rows: its
// positional count rises while the code gets closer. On that form the plain convention and one to three pairs of
// parentheses on the first float test are the same code; the unread failure code 976 (173 aligned: there the swapped
// sum is retail's); the empty blocks 975 (185 aligned); one to eight unused locals 972 to 976 (170 to 175 aligned, the
// best at two to four), so the symbol count is not what is left. Allocation reading: the piece of actor_index that
// reaches the transition counts only the 0x1fe120, 0x255d60, 0x1fe1e0, 0x1fee20 and 0x1fe620 argument reads and costs
// -2, so it gets no register; the 0x1ffbd0, 0x1f50e0, 0x298b60 and 0x298bc0 reads, which retail serves from the same
// ESI, fall outside it. What is missing is where the range is cut, not more reads. Still BLOCKED-BY 0x1fe0e0, 0x1e4220
// (its file's /Ob1) and 0x200110.
// AC758: 1101, frame 0xac vs 0xa4. The actor offset still dies before the alert calls.
// moving_object_get and unit.seats.address 1101 (no gain, not kept). Current entry via 0x1e5240
// 1270, ai_object_get throughout 1101, optional object guard 1209, typed barrel block 1101.
// Follow via 0x25d670, prop_node_view and prop_view_fields_get each 1101, both queries
// by index 1271, shared visibility 1494, optional prop 1119. Secondary presence bool 1251,
// four-use distance 1123, uninitialized transition result assigned in every case 1298.
// Delay before dispatch 1069 (5108 B), NOT kept: order, held as a patch. Moving 0x1fee20
// outside case 1 is match-only. Retail dispatches first and keeps the state at ESP+0x28.
// Local ramp through clamp 1141. One clearance or output enum 1129/1121, mirrored mask
// 1192, scale without a separate fire flag 1099 (moved stores, match-only, held as a patch).
// M3 lane GB r155 (16 genuinely untried compiled clean single-file fast trials with all 7 matched peers 0x1c8df0,
// 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50 MATCH every run, 1 reduced-image global caveat;
// control 1101 at 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=456, mk=330; body unchanged): `dword` bitfield at
// weapon `+0x16c`, `!(actor->alert_state >= 6)`, `-= 1`/`+= 1` timers, `0.25f < function_210a30(...)`,
// `!function_cdff0` with `unknown7c4 -= 1`, nested `special_mode` entry guard, nested `chance < special_chance`,
// nested `switch (state)` `case 1/3`, and State 2 locals declared at first use all tie `1101` (`5112 B, fr=0xac`,
// identical code); `!actor->unknown48c` first `1107` (`5112 B`); 3-use `prop_index` local in target selection `1119`
// (`5116 B, fr=0xb0`); cluster shift-right mask `1124` (`5104 B`); 2-use `distance` local in facing threshold `1105`
// (`5108 B`); existing `vector3f_add_scaled` on min-range adjust without `adjust` local `1113` (`5100 B, al=452,
// mk=326`); `first_scale`/`second_scale` stored after `second_barrel` updates `1116` (`5100 B`); existing
// `scale_vector_by_double` + `vector3f_add` on min-range adjust `1079` (`5116 B, fr=0xb0, ins=1281/1284, al=465,
// mk=351`, `0x1e2f50` still `MATCH`, NOT kept: grows frame away from retail's `0xa4`, spills scaled `direction`
// components where retail fuses `fmul`/`fadd`, and worsens `al`/`mk`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its
// file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GD r95 (14 untried compiled clean single-file fast trials with all 7 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50 MATCH every run, 1 reduced-image global caveat; control 1101
// at 5112/5128 B, +0x2, fr=0xac; body unchanged): `short period` scores 1066 (`5116 B, fr=0xac`, NOT kept: retail
// divides directly by a 32-bit slot `idiv dword ptr [esp + 0x18]`, whereas `short` emits `movsx ecx, word ptr` and
// shifts later rows into positional alignment); factoring `actor->special_pending` across `primary_clear ||
// secondary_clear` scores 1094 (`5120 B, fr=0xac`, -7 under keep bar and restructures retail's `primary_clear` /
// `secondary_clear` arms); existing `vector3d_from_points3d` + `dot3f` for min-range `distance_squared` 1108
// (`5104 B`); 2-use `short barrel_index` in State 2 1111 (`5108 B`); 2-use `short special_type` inside `if (allowed)`
// 1120 (`5108 B`); `long ticks` in `shot_delay` 1124 (`5092 B`); caching `g_510c54` or `g_4e6948` across their three
// uses 1209 / 1213 (`5112 / 5144 B, fr=0xb0`); existing `function_2ac270_get(13)`, upper-bound-first blend clamp,
// typed `s_unit_definition` seat + barrel/projectile/velocity views, `long max_blocked`, shift-and-mask `entry->flags`
// bit 1, and existing `function_x82e52f` for `chance` all tie 1101 (`5112 B, fr=0xac`). Still BLOCKED-BY 0x1fe0e0,
// 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// F635. Frame 0xac against 0xa4, ESI still holds zero instead of the actor offset. object_get and
// unit.seats.address 1101, a tie (restored at review; a typed lead only). Folding the last two or three alert cases
// into the computed call 1280 each. Countdown with evaluation in the else arm 1254, fourth byte
// at +0x1b against +0x13. Shared timer result 1114, separate timed states 1128, readiness before
// dispatch 1104, current state as the default destination 1321.
// scale_vector_by_double on the velocity 1093 at 5116 B, held as a patch. NOT kept: x87 in place
// of SSE and a larger 0xb0 frame. The vector3f_scale result passed to vector3f_add_scaled 1105.
// real_point3d_set at minimum range 1100, direction from the three differences 1146, one vector
// for shape_dot and normalization 1152. Primary clearance from state 4 1096. Pending before
// secondary clearance 1105, both other outputs from one pending read 1120, delay result 1101,
// rate limit shared with delay renewal 1096. Both outputs set on every path with one pending
// read 1080, secondary admission before the primary rate test 1088. Both 5128 B, held as
// patches. NOT kept: frames 0xb4 and 0xb0. The first restores two initial clearance bytes.
// Explicit results in the original clearance arms 1107, primary alone 1090, secondary
// alone 1088. All three grow the frame to 0xb0. Both gains held as patches.
// Choosing both results by the pending test 1111.
// M3 lane GB r160 (13 compiled untried clean single-file fast trials with all 7 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50 MATCH every run, 1 reduced-image global caveat; control 1101 at
// 5112/5128 B, +0x2, fr=0xac, al=901, mk=396; body unchanged): replacing `switch (next_state)` with `if/else if` scores
// 1059 (`5116 B, fr=0xac, al=902, mk=449`, NOT kept: replaces retail's `movsx/dec/je` switch chain at `0x1fd561` with
// `cmp si, 1/2/3` and worsens both aligned and masked counts); `if/else if` on the second `special_mode` switch alone
// 1097 (`5116 B`, -4 under bar); pre-decrement/increment on the six countdown/tick counters 1100 (`5112 B`, -1 under
// bar); combining the `unknown223`/`!entry`/`unit` reset gates, nesting `if (allowed)` around `function_1fdbf0`, and
// typed array indexing for `s_prop_datum` at both sites all tie 1101 (`5112 B, fr=0xac`); testing `!linear` directly
// for `unknown7ac` 1102 (`5112 B`); `word_flags_set` on `unknown6fc` bit 0 (guarded or unconditional) 1107 / 1199
// (`5108 / 5116 B`); `if/else if` on `difficulty` 1120 (`5104 B`); `switch (type)` for `changed` and target copy 1122
// (`5104 B`); ternary `flags810` bit updates in the tail 1124 (`5092 B`); reusing `unit->flags_134.bit25` instead of
// re-calling `combat_unit_get` in the seat check 1263 (`5088 B`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's
// /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane 13 r237 (fast screen with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50, all MATCH
// each run; control 1101 at 5112/5128 B): the range flag declared where 0x1e2030's result is stored 1101; `old_type`
// declared at its read 1101; `origin` declared just ahead of 0x1fc710's call 1101; the target ticks' test on the field
// instead of `old_type` 1101; the unit pointer declared just ahead of its lookup 1101 (all the same code). Body
// unchanged; still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110.
// M3 lane GB r164 (12 untried compiled clean single-file fast trials with all 7 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50 MATCH every run, 1 reduced-image global caveat; control 1101 at
// 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=456, mk=398; body unchanged): existing `dot3f_kij` facing dot (either
// argument order), reversed `switch (state)` case order, and explicit `second_barrel ? 1 : 0` at both barrel calls all
// tie 1101 (`5112 B, fr=0xac`); `actor->alert_state <= 5` 1102 (`5112 B`); folding `secondary_weapon_index != NONE`
// into the `fire`/`second_barrel` tail arms 1102 (`5116 B, fr=0xb0`); 2-use `in_vehicle` bool in target evaluation
// 1098 (`5108 B, fr=0xb4`, -3 under bar); single-dispatch target-update `if/else if` 1219 (`5092 B`); `bool visible`
// cluster flag 1264 (`5132 B, fr=0xb0`); 2-use `short team` local in `special_mode` 1040 (`5112 B, fr=0xac, al=484,
// mk=398`, NOT kept: retail reads `actor->team` at both calls and `al` worsens); 3-use `look_position` pointer local
// 1050 (`5128 B, fr=0xb0, al=471, mk=396`, NOT kept: steering pointer local that grows frame away from retail's `0xa4`
// and worsens `al`); extracting `next_state == 1` ahead of `switch (next_state)` 1069 (`5108 B, fr=0xac, al=388,
// mk=450`, NOT kept: replaces retail's single `dec eax` switch dispatch with `cmp si, 1` and worsens `mk`). Still
// BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GA r165 (16 untried compiled clean single-file fast trials with all 7 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50 MATCH every run, 1 reduced-image global caveat; control 1101 at
// 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, al=566, mk=196; body unchanged): reading `actor->unit_index` and
// `grenade_entry->grenade_type` directly without locals in the grenade block scores 1098 (`5108 B, al=560, mk=195`, -3
// under keep bar); reloading `blend.field_0 * 2.0f`, `1.0f <=` lead/follow compares, `short cluster`, and reversed
// `vector3f_add(&actor->aim_offset_step, &actor->aim_offset, ...)` all tie 1101 (`5112 B, fr=0xac`; reversed add
// `al=564, mk=194`); dropping `old_type`, dropping `state`, dropping both, in-place ternary ramp clamp without `factor`,
// and a 2-use `gate_unit_index` local all score 1105 (`5108..5112 B`); existing `vector3d_from_points3d` on `aim` 1109
// (`5104 B`); default-initialized `ramp` switch 1112 (`5108 B`); existing `vector3f_add` on `aim_point` 1117 (`5096 B,
// al=538, mk=168`, cuts masked diff by 28 via base-register addressing), and combined with the state-2 step-first and
// compare edits 1117 (`5096 B, al=536, mk=166`); reading `state->location.cluster_index` directly without `cluster` 1120
// (`5108 B, mk=190`); all clean retail-shape edits combined 1133 (`5088 B, al=531, mk=166`). Still BLOCKED-BY 0x1fe0e0,
// 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GA r167 (12 untried compiled fast trials on the 1101 base with all 7 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50 MATCH every run, 1 reduced-image global caveat; control 1101 at
// 5112/5128 B, +0x2, fr=0xac, ins=1277/1284, eq=199, al=1007, mk=964; body unchanged): default `0.97f` `threshold`
// with single-branch override 1096 (`5116 B, eq=200`, -5 under keep bar, pre-branch store away from retail's `if/else`,
// NOT kept); `0.0f < entry->unknown1c`, explicit `case 0:` in `switch (next_state)`, lead-only
// `point_offset_along_vector`, `i, k, j` facing dot with `facing.i * actor->aim_direction.i` (emits retail's `j, k, i`
// sum order), `unknown7c4` countdown `threw` flag with `goto reset`, and negated `> 0` cooldown/`unknown70a` guards all
// tie 1101 (`5112 B`); 2-use `can_see` bool for `unknown738` 1105 (`5108 B`); existing `point_offset_along_vector` with
// inline minimum-range `sqrt` adjustment 1113 (`5100 B`, matches retail's base-register addressing without breaking
// `0x1e2f50`); existing `byte_flags_set` on `unknown6fc` bit 0 1118 (`5108 B`, recovers retail's `or byte ptr [ebp +
// 0x6fc], 1` while `0x1fe0e0` expands inline); direct `short` conversion on `second_barrel` at both barrel calls 1120
// (`5100 B`, drops retail's `setne`); single-store blend via `factor` 1140 (`5080 B`). Still BLOCKED-BY 0x1fe0e0,
// 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at 1101.
// M3 lane GA r171 (12 untried compiled clean single-file fast trials with all 7 matched peers 0x1c8df0, 0x200110,
// 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0 and 0x1e2f50 MATCH every run, 1 reduced-image global caveat; control 1101 at
// 5112/5128 B, +0x2, fr=0xac, al=714, mk=126; body unchanged): existing `prop_node_get`/`prop_node_state`/
// `prop_node_view` at both target-type 1 sites, De Morgan on the `unknown738` gate, structured `else` in the grenade
// block without the inner `goto reset`, initializing `blocker = NONE`, unsigned `1u` cluster bit shift, existing
// `s_unit_definition` seat array lookup, and setting `actor->flags810 |= 0x10000` ahead of `scale = 1.0f` all tie 1101
// (`5112 B, fr=0xac`, `al=714, mk=126..127`); `actor->state` stored inside each `switch (next_state)` case 1120
// (`5192 B`); separate `switch (type)` for target copy only 1170 (`5108 B`) and for `changed` only 1179 (`5108 B`);
// dropping `TEST_FIELD_BIT` on seat bit 12 and unit `flags_134` bit 25 1226 (`5112 B`); dropping `TEST_FIELD_BIT` on
// `weapon->bit1` 1274 (`5108 B`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110. Body unchanged at
// 1101.
// M3 lane 5 r344 (reduced-image screens with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0, 0x1e5280,
// 0x1e1f20, 0x1e2030, 0x1e1fd0 and 0x1e5380, MATCH each run unless named; control 1101 at 5112/5128 B; body
// unchanged). Two readings the earlier rounds do not list. (1) Retail keeps `or byte ptr [ebp + 0x6fc], 1` in the
// weapon block where ours folds the 0x6fc clear and the bit into one store of 1 across the two lookups, so retail
// treats a call between them as one that may write memory. A result written through a pointer to the callee's own
// local (a diagnostic) in 0x1e5280 gives that `or` (1107, 5108 B), but twelve of 0x1e5280's matched callers then
// differ (0x1abcf0, 0x1ac010, 0x1aec30, 0x1af160, 0x1b7cc0, 0x1bf5c0, 0x1ca2d0, 0x1e3b60, 0x1e5240, 0x1f38c0,
// 0x257320, 0x25eea0); the same in 0x1e1f20 gives it too (1118, 5108 B), and 0x1af160, 0x267370 and 0x2967b0 then
// differ. So both stay non-writing and the `or` belongs to the 0x1fe0e0 call itself: with 0x1fe0e0 compiled in an
// /Ob1 file (lane 12's diagnostic, a call) the `or` is there with no other change (1340 at 5052 B), and the pointer
// form inside 0x1fe0e0 on top of that gives the same code. (2) The 0x1fe0e0 call is one site level of the link-time
// inliner's calibration, and no flag is needed to show it: with the call under a repeated `if (weapon_index !=
// NONE)` inside the weapon block it stays a call, and the code is the /Ob1 form's row for row (1340 at 5052 B; the
// repeated test leaves no code); under that and `if (weapon)` 1331 (5060 B, the pointer test stays). The repeated
// test with `inline` on 0x1e4220's definition (this function is its only caller, 0x1e4220 still MATCH) 1245
// (5136 B): lane 12's two-callee base with no body moved. A repeated test is match-only, so nothing is kept. Still
// BLOCKED-BY 0x1fe0e0 (one level of inliner calibration), 0x1e4220 (its file's /Ob1) and 0x200110.
// M3 lane 5 r345 (reduced-image screens with 0x1fe0e0, 0x1e4220, 0x200110, 0x1fdbf0, 0x1c8df0 and 0x113da0, all MATCH
// each run; control 1101; body unchanged). A trial of /Ob1 on 0x1fe0e0's file, whose eleven functions all still match:
// 0x1fe0e0 is then called here as in retail (the callee's file decides, not this one's), and this function goes to 1340
// (5052 B, +0x2). With `inline` on 0x1e4220's definition as well 1245 (5136 B), and with the 0x200110 cleanup too 1235
// (5128 B, retail's length). No match, so the flag is not kept; the scores are a lead. On top of those three, r242's
// body re-measured 948 (5120 B, +0x6f, 160 aligned rows off with stack offsets masked, 83 with registers masked too);
// with r272's tail (the two flags and the scale declared at their first use) 981 (134/61), and the cluster index read at
// both uses 976 (132/56). On that 976 form: an unread failure code set at every failing test 976 (130/54), and also set
// per state after the reset 973 (5132 B, 139/63), both diagnostics (dead stores); the five countdowns as pre-decrements
// 976 (same counts); the facing dot spelled i, k, j 976 (131/55); both 976 (131/55). What is left on it is the reading of
// r241 and r272: retail holds actor_index in ESI and the entry in EDI from the end of the target block through the
// transition, loading both on the state 4, skip and reset edges, where ours reads their homes; then the byte test of
// 0x113da0's result, the length sum inside the expanded 0x1c8df0, and scratch registers in the aim block. Still BLOCKED-BY
// 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110 on main.
// AC787. One function_1fe620 call for the state resolved by the delay and wait
// cases 1065, also with the parent tag field and unit.seats.address (alone 1101).
// Dispatch only on admission 1120, admission vs reset 1115. Continuity by new
// or old kind 1184/1115, during selection 1184. Signed sample kind 1245,
// uninitialized 1157 invalid on state 4. Blend failure resets directly 1108.
// NOT kept: grouped starts 1010 retest state 1, wait first 1057 changes case
// order, NONE guard on the final store 1091 changes test order. Single start
// condition 1129. Cancel primary or secondary requests 1106/1096, both 1099.
// M3 lane 16 r290 (1065, unchanged): the target-kind test inverted into nested ifs 1193 (5108 B). The facing
// threshold as a ternary 1065. The ramp picked by an indexed ternary 1099 (5116 B). The blend clamped in place 1068
// (5116 B). The blocked arm's timer first 1065. The projectile's data pointer named 1065. NOT kept: `fire =
// special_pending` in the last arm 1055 (5120 B), because retail tests the flag there and sets a constant, so the
// gain is only row alignment.
// M3 lane 16 r292 (1065 -> 1057 kept, above; fast screens with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0,
// 0x1fdbf0, 0x1e2f50, 0x1e5280, 0x1e1f20 and 0x1e2030 MATCH each run). On 1065: the direct reads alone 1058, the
// byte test alone 1064; vector3f_add for the aim point 1080 (5096 B; retail's base-register addressing appears,
// aligned rows off 392 -> 375), with the byte test 1079, with both 1072 (367); that with the offset step first in
// its sum 1072 (361, the closest rows, NOT kept: score rises with the shorter length); the aim vector through
// vector3d_from_points3d 1069, with the byte test and the aim point 1083; the minimum-range shift through
// vector3f_add_scaled 1077, with those two 1091; the squared distance through vector3d_from_points3d and
// length_sq3f 1068 (385); the cluster index read at both uses 1101; all of the direct forms together 1117. On 1057:
// the offset step first 1057 (aligned 379, retail's load order, NOT kept: the same count); the squared distance
// form 1062, the cluster form 1094.
// M3 lane 13 r260 (reduced-image screens with 0x1c8df0, 0x200110, 0x1fe0e0, 0x1e4220, 0x113da0, 0x1fdbf0, 0x1e2f50,
// 0x1e5280, 0x1e1f20 and 0x1e2030 MATCH each run; control 1057 at 5112 B). The minimum range in one local for its
// three reads 1048 (5120 B), NOT kept: the block is already retail's instruction for instruction, the local adds a
// store retail lacks and 38 more aligned rows differ, so the lower count is only length. The second-barrel choice in
// one local for the state 2 block 1063 (5104 B). The three point copies as aggregate assignments 1163. The
// visibility test as a range 1057, the reset edge storing the state first 1057, the parent seat through its
// element's address 1057, the rate doubled by adding it to itself 1057. Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its
// file's /Ob1) and 0x200110. Body unchanged.
// M3 lane GA r198 (1057 -> 996 kept, plain-confirmed at 5120/5128 B, +0x2, fr=0xac, all 10 matched peers and layout
// flippers 0x41640/0xc2d00/0x185be0/0x1c4590 MATCH, 0x24cf66 unchanged at 2; 17 compiled untried clean single-file
// fast trials across 2 batches on the 1057 body, control 1057 at 5112/5128 B, al=372, mk=453): `!(1.0f > x) || x >
// 0.0f` and `(1.0f > x ? x : 1.0f) > 0.0f` at both follow and lead guards 1000 (`5120/5128 B`, `al=365, mk=449`, -57);
// plus step-first `vector3f_add(&actor->aim_offset_step, &actor->aim_offset, &actor->aim_offset)` 996 (plain 996, kept;
// same 996 with `point_offset_along_vector` on follow and lead); pre-decrement timers, single bool alert dispatch,
// direct `actor->state` in transition/ramp, `i, k, j` facing dot, and combined `&&` grenade check all tie 1057;
// in-place blend clamp 1060; `switch (next_state)` case 1 -> case 2 fallthrough 1065 (`5104 B, al=349, mk=428`);
// ternary secondary `flags810` bits only 1067 (`5100 B`); `bit_vector_set` on the 3 non-scale tail flags 1052 (and
// 993 at `5128/5128 B` on 1000, NOT kept: adds a reload of `actor->flags810` absent in retail and worsens `al`/`mk`
// `365/449 -> 371/455`), on all 4 tail flags 1053; `vector3f_add` on `aim_point` on 1000 / 996 gives 1015 / 1011
// (`5104 B, al=341, mk=424`). Still BLOCKED-BY 0x1fe0e0, 0x1e4220 (its file's /Ob1) and 0x200110 on main.
// @retail 0x1fc7e0
void __stdcall function_1fc7e0(long actor_index)
{
	s_actor_combat_view *actor = actor_combat_get(actor_index);
	long weapon_index = function_1e1f20(actor_index);
	long secondary_weapon_index = function_1e1fd0(actor_index);
	s_combat_weapon_entry const *entry = NULL;
	s_combat_weapon_data const *weapon_tag_data = NULL;
	s_combat_grenade_entry const *grenade_entry = (s_combat_grenade_entry const *)function_1e5380(actor_index);
	s_combat_unit_view *unit = NULL;
	short next_state = NONE;
	bool may_advance = false;
	bool not_facing = false;
	bool changed = false;
	bool evaluated = false;
	bool in_range_check;
	short old_type;
	point3f origin;
	point3f aim_position;
	s_combat_blend_values blend;

	if (actor->unit_index != NONE)
		unit = combat_unit_get(actor->unit_index);
	actor->unknown6fc = 0;
	if (actor->unknown5d0)
	{
		actor->unknown714 = true;
		actor->unknown720 = 0;
	}
	if (weapon_index != NONE)
	{
		s_combat_weapon_object_view const *weapon = (s_combat_weapon_object_view const *)moving_object_get(weapon_index);

		weapon_tag_data = (s_combat_weapon_data const *)function_1fe0e0(actor_index);
		entry = (s_combat_weapon_entry const *)function_1e5280(actor_index, weapon->tag_index);
		if (TEST_FIELD_BIT(weapon->bit1))
			actor->unknown6fc |= 1;
	}

	if (actor->unknown488)
		function_1e4220(actor_index, false);
	else if (actor->unknown4a1)
		function_1e4220(actor_index, true);
	else if (actor->unknown4a2)
		function_1e4220(actor_index, false);
	else
		function_1e4220(actor_index, actor->alert_state < 6);

	in_range_check = function_1e2030(actor_index);
	if (actor->timer > 0)
		actor->timer--;
	if (actor->unknown702 > 0)
		actor->unknown702--;
	if (actor->shot_delay > 0)
		actor->shot_delay--;
	if (actor->special_cooldown > 0)
		actor->special_cooldown--;
	old_type = actor->target_type;
	if (old_type > 0)
		actor->target_ticks++;
	if (actor->value620 > 0)
		actor->value620--;

	if (unit && unit->parent_index != NONE && unit->parent_seat_index != NONE &&
		TEST_FIELD_BIT(((s_unit_seat_definition const *)((s_unit_definition const *)
			g_4e3b44[combat_unit_get(unit->parent_index)->tag_index & 0xffff].bytes)->unit.seats.address)
			[unit->parent_seat_index].flags.bit12) &&
		TEST_FIELD_BIT(combat_unit_get(actor->unit_index)->flags_134.bit25))
	{
		actor->target_type = 0;
		function_1fb7e0(0x38, actor_index, NULL, NONE, NONE);
	}
	else if (actor->state != 2)
	{
		short type = 0;

		if (actor->unknown488)
		{
			if (actor->unknown48c)
				type = 2;
			else if (actor->prop_index != NONE)
				type = 1;
		}
		if (type != old_type)
			changed = true;
		else if (type == 1)
			changed = actor->prop_index != actor->target.prop_reference;
		else if (type == 2)
			changed = function_210a30(&actor->target.point, &actor->unknown490) > 0.25f;
		if (changed)
			actor->target_ticks = 0;
		actor->target_type = type;
		if (type == 1)
			actor->target.prop_reference = actor->prop_index;
		else if (type == 2)
			actor->target.point = actor->unknown490;
	}

	actor->unknown740 = false;
	function_1fc710(actor_index, &origin);

	if (actor->unknown7c4 > 0)
	{
		if (function_255ce0(actor_index))
		{
			if (grenade_entry)
			{
				if (function_cdff0(actor->unit_index, grenade_entry->grenade_type) == 0)
					function_cccd0(actor->unit_index, grenade_entry->grenade_type, 1);
			}
			if (function_1e4310(actor_index))
			{
				function_1fb7e0(0x1c, actor_index, NULL, NONE, NONE);
				function_26b770(actor->clump_object_index);
				actor->unknown7c4 = 0;
				goto reset;
			}
		}
		actor->unknown7c4--;
		goto reset;
	}

	if (actor->value620 > 0 || !function_1e2030(actor_index) || actor->unknown6d0 ||
		!(byte)function_113da0(actor->unit_index) || actor->unknown26c != NONE && actor->unknown5d4 ||
		unit && unit->type == 0 && function_e4020(actor->unit_index))
	{
		goto reset;
	}
	if (actor->state == 4)
	{
		may_advance = true;
		goto proximity;
	}
	if (actor->unknown223 || !entry)
		goto reset;
	if (unit && !actor->unknown267 && (entry->flags & 2) && 1.0f > unit->unknown2c4)
		goto reset;

	if (entry->special_mode > 0 && actor->state != 2 && actor->special_cooldown <= 0 && actor->unknown70a <= 0)
	{
		bool allowed = true;

		function_1e9720(0x12, actor->team);
		switch (entry->special_mode)
		{
		case 1:
			function_1e9720(0x11, actor->team);
			if (weapon_tag_data->barrel_count <= 0)
				allowed = false;
			break;
		case 2:
			allowed = weapon_tag_data->barrel_count > 1;
			break;
		}
		if (allowed && function_1fdbf0(actor_index, entry->type))
		{
			real seconds = function_259d0(&g_4e7408->unknown0, __FILE__, __LINE__, 0.0f, 1.5f) + entry->special_delay;
			real chance = function_259a0(&g_4e7408->unknown0);

			actor->special_cooldown = (short)function_1469f0(seconds);
			if (entry->special_chance > chance && function_1fdce0(actor_index, entry->type))
			{
				if (entry->type == 3)
					actor->unknown70a = 3;
				switch (entry->special_mode)
				{
				case 1:
					actor->special_pending = true;
					break;
				case 2:
					actor->special_second_barrel = true;
					break;
				}
			}
		}
	}

	if (actor->target_type > 0)
	{
		long period = real_to_long(g_510c54->field_2_3 * 0.33f);

		if (actor->target_type == 1)
		{
			long prop_reference = actor->target.prop_reference;
			s_prop_datum *datum = (s_prop_datum *)(g_502418->data + (prop_reference & 0xffff) * sizeof(s_prop_datum));
			s_type_5cfb45 *state = function_25d690(datum);
			s_type_f95cd3 *view = function_25d740((s_prop_node *)datum);

			actor->target_distance = datum->unknown28;
			function_200110(actor_index, prop_reference, &aim_position, &actor->aim_position);
			evaluated = true;
			if (view)
				actor->visibility = view->unknown06;
			else if (actor->target_ticks % period == 0)
				actor->visibility = function_1c8df0(NONE, &actor->look_position, &aim_position, NONE, NONE, 0, false, actor->unknown26c != NONE, true, NULL);
			actor->unknown739 = state->unknown69;
			actor->unknown73c = true;
			if (state->location.cluster_index != NONE)
			{
				long cluster = state->location.cluster_index;
				actor->unknown73c = (g_4e6948->active_clusters[cluster >> 5] & (1 << (cluster & 31))) == 0;
			}
		}
		else
		{
			actor->aim_position = actor->target.point;
			actor->target_distance = function_210ac0(&actor->target.point, &actor->look_position);
			actor->unknown739 = false;
			actor->unknown73c = false;
			function_210850(&actor->aim_position, &aim_position);
			evaluated = true;
			if (actor->target_ticks % period == 0)
				actor->visibility = function_1c8df0(NONE, &actor->look_position, &aim_position, NONE, NONE, 0, false, actor->unknown26c != NONE, true, NULL);
		}

		actor->unknown73a = false;
		actor->unknown73b = actor->unknown489 && entry->unknown1c > 0.0f;
		if (!function_1ffbd0(actor_index, weapon_index, 0, &origin, &aim_position, false,
			&actor->aim_direction, NULL, &actor->aim_distance, NULL, NULL))
		{
			actor->target_type = 0;
		}
	}

	if (actor->target_type == 0 || actor->unknown73c)
		goto reset;
	if (!actor->unknown48b && actor->unknown702 > 0)
		goto reset;
	if (function_1f50e0(actor_index))
		goto reset;
	if (!actor->unknown48b && actor->unknown264 && !actor->unknown229)
		goto reset;
	if (actor->unknown739 || actor->unknown265 || !actor->aiming)
		goto reset;
	if (!actor->unknown48c && (!function_298b60(actor_index) || !function_298bc0(actor_index)))
		goto reset;
	if (actor->state == 2)
	{
		may_advance = true;
		goto proximity;
	}
	actor->unknown738 = actor->visibility == 0 || actor->visibility == 1;
	if (!actor->unknown4a0 && !actor->unknown738 && !actor->unknown73b)
		goto reset;
	if (!actor->unknown48b && in_range_check && actor->target_distance >= entry->range)
		goto reset;
	if (!actor->unknown48b && in_range_check && entry->minimum_range >= actor->target_distance)
		goto reset;
	{
		real threshold;
		vector3f facing;

		may_advance = true;
		actor->unknown740 = true;
		if (1.5f > actor->target_distance)
			threshold = actor->target_distance * 0.17526217f + 0.70710677f;
		else
			threshold = 0.97f;
		function_1fe120(actor_index, &facing);
		if (threshold > actor->aim_direction.j * facing.j + actor->aim_direction.k * facing.k + facing.i * actor->aim_direction.i)
			not_facing = true;
	}

proximity:
	if (actor->target_type > 0 && evaluated && weapon_tag_data->barrel_count > 0)
	{
		long projectile_index = *(long const *)(weapon_tag_data->barrels + 0x90);

		if (projectile_index != NONE)
		{
			real unknown_radius = *(real const *)(g_4e3b44[projectile_index & 0xffff].bytes + 0xd0);

			if (unknown_radius > 0.0f && function_255d60(actor_index, &aim_position, 0.0f, unknown_radius + 1.0f, NULL))
				goto reset;
		}
	}
	goto transition;

reset:
	may_advance = false;
	actor->state = 0;

transition:
	{
		short state = actor->state;

		switch (state)
		{
		case 0:
			if (may_advance)
				next_state = 1;
			break;
		case 1:
		case 3:
			if (!not_facing && actor->timer == 0)
				next_state = 2;
			break;
		case 2:
			if (actor->timer == 0)
				next_state = 3;
			break;
		case 4:
			if (actor->timer == 0)
				next_state = 0;
			break;
		}

		if (entry)
		{
			short difficulty = g_4e6948->state == 1 ? g_4e6948->difficulty : 1;
			s_combat_ramp const *ramp;
			real factor;

			switch (difficulty)
			{
			case 2:
				ramp = &entry->difficulty[1];
				break;
			case 3:
				ramp = &entry->difficulty[2];
				break;
			default:
				ramp = &entry->difficulty[0];
				break;
			}
			if (changed || state == 1 || state == 4 || state == 0)
				actor->blend = ramp->start;
			else
				actor->blend += (ramp->end - ramp->start) / ((real)g_510c54->field_2_3 * ramp->seconds);
			if (0.0f > actor->blend)
				factor = 0.0f;
			else if (actor->blend > ramp->end)
				factor = ramp->end;
			else
				factor = actor->blend;
			actor->blend = factor;
			if (!function_1fe1e0(actor_index, factor, &blend))
			{
				if (actor->state == 0)
					goto aim;
				next_state = 0;
			}
		}

		if (next_state != NONE)
		{
			switch (next_state)
			{
			case 1:
				if (!function_1fee20(actor_index, (s_combat_delay const *)entry) && !not_facing)
					next_state = 2;
				break;
			case 3:
				function_1fed70(actor_index, (s_combat_wait_range const *)&blend);
				break;
			}
			if (next_state == 2)
				function_1fe620(actor_index, (byte const *)&blend, (byte const *)entry);
			actor->state = next_state;
		}
	}

aim:
	if (!entry)
		return;
	{
		bool primary_clear = false;
		bool secondary_clear = false;
		bool fire = false;
		bool second_barrel = false;
		real scale;

		actor->unknown7a8 = false;
		if (actor->state == 4)
		{
			primary_clear = true;
			actor->unknown718 = NONE;
		}
		else if (actor->state == 2)
		{
			long ignore_object = NONE;
			real distance_squared;
			real speed;
			bool linear;
			vector3f aim;
			long blocker;

			function_210850(&actor->aim_base, &actor->aim_point_base);
			if (actor->target_type == 1)
			{
				s_type_5cfb45 *state = function_25d690(
					(s_prop_datum *)(g_502418->data + (actor->target.prop_reference & 0xffff) * sizeof(s_prop_datum)));
				real follow;

				ignore_object = state->unknown40;
				follow = function_1e9700(15) + blend.field_4;
				if (((1.0f > follow ? follow : 1.0f) > 0.0f) && !actor->unknown73b)
				{
					point3f base;
					point3f prop_point;
					vector3f delta;

					function_210850(&actor->aim_base, &base);
					function_200110(actor_index, actor->target.prop_reference, &prop_point, NULL);
					vector3d_from_points3d(&base, &prop_point, &delta);
					vector3f_add_scaled((vector3f *)&actor->aim_point_base, &delta, blend.field_4, (vector3f *)&actor->aim_point_base);
				}
				if ((1.0f > blend.field_8 ? blend.field_8 : 1.0f) > 0.0f)
				{
					/* the prop's velocity */
					vector3f const *velocity = (vector3f const *)((byte const *)state + 0x1c);
					real time = weapon_barrel_estimate_time_to_target(weapon_index, actor->second_barrel != 0, actor->aim_distance);
					vector3f lead;

					lead.i = velocity->i * time;
					lead.j = velocity->j * time;
					lead.k = velocity->k * time;
					vector3f_add_scaled((vector3f *)&actor->aim_point_base, &lead, blend.field_8, (vector3f *)&actor->aim_point_base);
				}
			}

			vector3f_add(&actor->aim_offset_step, &actor->aim_offset, &actor->aim_offset);
			actor->aim_point.x = actor->aim_point_base.x + actor->aim_offset.i;
			actor->aim_point.y = actor->aim_point_base.y + actor->aim_offset.j;
			actor->aim_point.z = actor->aim_point_base.z + actor->aim_offset.k;
			if (actor->second_barrel)
				function_1fc710(actor_index, &origin);

			{
				real dx = actor->aim_point.x - origin.x;
				real dy = actor->aim_point.y - origin.y;
				real dz = actor->aim_point.z - origin.z;

				distance_squared = dz * dz + dy * dy + dx * dx;
			}
			if (entry->minimum_range * entry->minimum_range > distance_squared)
			{
				vector3f direction;

				vector3d_from_points3d(&origin, &actor->aim_point, &direction);
				if (function_30bf0(&direction) > 0.0f)
				{
					/* no named double: one makes LTCG pad 0x1e2f50's frame (0x18 -> 0x1c; retail 0x18) */
					real adjust = entry->minimum_range - (real)sqrt(distance_squared);

					actor->aim_point.x += direction.i * adjust;
					actor->aim_point.y += direction.j * adjust;
					actor->aim_point.z += direction.k * adjust;
				}
			}

			function_1ffbd0(actor_index, weapon_index, actor->second_barrel != 0, &origin, &actor->aim_point,
				actor->unknown73a, &actor->unknown7b0, NULL, NULL, &speed, &linear);
			actor->unknown7a8 = !linear;
			if (actor->unknown7a8)
				actor->unknown7ac = speed;

			aim.i = actor->aim_point.x - origin.x;
			aim.j = actor->aim_point.y - origin.y;
			aim.k = actor->aim_point.z - origin.z;
			if (function_1c8d20(actor_index, ignore_object, &origin, &aim, &blocker))
			{
				actor->blocked_ticks = 0;
				if (actor->second_barrel)
					secondary_clear = true;
				else
					primary_clear = true;
			}
			else
			{
				if (actor->blocked_ticks < g_510c54->field_2_3 * 60)
					actor->blocked_ticks++;
				actor->timer++;
			}
		}

		scale = 0.0f;
		if (primary_clear)
		{
			real rate = blend.field_0;

			if (g_4e6948->state == 1 && g_4f55e9 && team_is_enemy(1, actor->team))
				rate *= 2.0f;
			if (actor->special_pending)
			{
				actor->special_pending = false;
			}
			else if (0.0001f > rate)
			{
				fire = true;
			}
			else if (actor->shot_delay == 0)
			{
				short ticks;

				fire = true;
				ticks = (short)function_1469f0(1.0f / rate);
				actor->shot_delay = ticks < 2 ? 2 : ticks;
			}
		}
		else if (secondary_clear)
		{
			if (actor->special_pending)
				actor->special_pending = false;
			else
				second_barrel = true;
		}
		else if (actor->special_pending)
		{
			fire = true;
		}

		if (fire)
		{
			scale = 1.0f;
			actor->flags810 |= 0x10000;
		}
		else
		{
			actor->flags810 &= ~0x10000;
		}
		actor->first_scale = scale;
		if (second_barrel)
			actor->flags810 |= 0x20000;
		else
			actor->flags810 &= ~0x20000;
		if (secondary_weapon_index != NONE)
		{
			if (fire)
				actor->flags810 |= 0x200000;
			else
				actor->flags810 &= ~0x200000;
			actor->second_scale = scale;
			if (second_barrel)
				actor->flags810 |= 0x400000;
			else
				actor->flags810 &= ~0x400000;
		}
	}
}
