// @flags /O2 /arch:SSE /Gr
/* UNIT_OBJECT_TYPE.CPP: the unit object type

The unit object type's callbacks (its definition at 0x4679b0) and the unit
functions around them: unit placement, creation, update, seats, inventory,
weapons and grenades, melee, aiming, custom animations and scripting. The
functions upstream already has stay in their files (units.cpp,
unknown_0c7070.cpp, unknown_0c86e0.cpp, unknown_0c8880.cpp,
unknown_0cafc0.cpp, unknown_0cbd50.cpp, unknown_0cc2b0.cpp,
unknown_0cd660.cpp, unknown_0d0690.cpp, unknown_0d0e00.cpp). */

#include "unknown_11c920.h"
#include "globals.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "bit_vector.h"
#include "units.h"
#include "unit_requests.h"
#include "object_markers.h"
#include "unknown_1c62f0.h"
#include "unknown_0d0690.h"
#include "sound_sources.h"
#include "object_iterator.h"
#include "unknown_1cec30.h"
#include "object_queries.h"
#include "slot_handler.h"
#include "unknown_11cc90.h"
#include "unknown_1e1f20.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include "axis_rotation.h"
#include "object_tag_definitions.h"
#include "unit_motion.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

#define MIN(a, b) ((a) > (b) ? (b) : (a))

/* the last 0x24 bytes of a unit state (0xc6ef0), kept at the unit's +0x1c8 */
struct s_unit_state_tail
{
	long unknown00;
	long unknown04;
	long unknown08;
	byte unknown0c[0x18 - 0xc];
	short unknown18;
	byte unknown1a[2];
	real unknown1c;
	real unknown20;
};

/* clears a unit state tail: its floats, NONE indices and +0x18 */
inline void unit_state_tail_clear(s_unit_state_tail *tail)
{
	tail->unknown1c = 0.0f;
	tail->unknown20 = 0.0f;
	tail->unknown00 = NONE;
	tail->unknown04 = NONE;
	tail->unknown08 = NONE;
	tail->unknown18 = 0;
}

/* the unit (the object fields, then the unit's own; the fields read here) */
struct s_unit
{
	long definition_index;
	dword object_flags;
	byte unknown008[4];
	long next_sibling_index;
	long first_child_index;
	long parent_index;
	byte unknown018[0x28 - 0x18];
	long unknown028;
	long unknown02c;
	point3f unknown030;
	byte unknown03c[0x64 - 0x3c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	byte unknown094[0xaa - 0x94];
	byte type;
	byte unknownab[0xb4 - 0xab];
	long unknownb4;
	byte unknownb8[0xc0 - 0xb8];
	word unknownc0;
	short unknownc2;
	long unknownc4;
	long unknownc8;
	byte unknowncc[0xd4 - 0xcc];
	long unknown0d4;
	byte unknownd8[0xec - 0xd8];
	real unknownec;
	real unknownf0;
	real unknownf4;
	real unknownf8;
	real unknownfc;
	real unknown100;
	byte unknown104[0x10a - 0x104];
	byte flags_10a;
	byte unknown10b[0x12a - 0x10b];
	short animation_offset;
	long actor_index;
	long unknown130;
	dword flags_134;
	short unknown138;
	byte unknown13a[2];
	long unknown13c;
	long unknown140;
	byte unknown144[4];
	long unknown148;
	long unknown14c;
	vector3f unknown150;
	vector3f unknown15c;
	vector3f unknown168;
	vector3f unknown174;
	vector3f unknown180;
	real unknown18c;
	real unknown190;
	byte unknown194[4];
	vector3f unknown198;
	vector3f unknown1a4;
	vector3f unknown1b0;
	char unknown1bc;
	byte unknown1bd[3];
	long unknown1c0;
	long unknown1c4;
	s_unit_state_tail unknown1c8;
	long unknown1ec;
	long unknown1f0;
	byte unknown1f4;
	char unknown1f5;
	char unknown1f6;
	char unknown1f7;
	byte unknown1f8;
	byte unknown1f9;
	byte unknown1fa;
	byte unknown1fb;
	short parent_seat_index;
	byte unknown1fe[0x208 - 0x1fe];
	real unknown208;
	byte unknown20c[0x210 - 0x20c];
	short unknown210;
	char current_weapon_index;
	char next_weapon_index;
	short unknown214;
	char unknown216;
	char unknown217;
	long weapon_object_indices[4];
	long unknown228[4];
	long unknown238;
	char current_grenade_index;
	char next_grenade_index;
	char grenade_counts[2];
	char unknown240;
	char unknown241;
	byte unknown242;
	byte unknown243;
	long unknown244;
	long unknown248;
	long unknown24c;
	long unknown250;
	long unknown254;
	byte unknown258;
	byte unknown259;
	short unknown25a;
	real unknown25c[2];
	real unknown264;
	real unknown268;
	real unknown26c;
	point3f unknown270;
	vector3f unknown27c;
	vector3f unknown288;
	vector3f unknown294;
	long unknown2a0;
	short unknown2a4;
	byte unknown2a6[2];
	long unknown2a8;
	long unknown2ac;
	real unknown2b0;
	real unknown2b4;
	real unknown2b8;
	char unknown2bc;
	byte unknown2bd;
	short unknown2be;
	byte unknown2c0[0x2c4 - 0x2c0];
	real unknown2c4;
	word unknown2c8;
	short unknown2ca;
	real unknown2cc;
	long unknown2d0;
	long unknown2d4;
	real unknown2d8;
	real unknown2dc;
	long unknown2e0;
	real unknown2e4;
	short unknown2e8;
	short unknown2ea;
	long unknown2ec;
	byte unknown2f0[0x330 - 0x2f0];
	byte unknown330[4];
	real unknown334;
	real unknown338;
	short unknown33c;
	short unknown33e;
	short unknown340;
	short unknown342;
	short unknown344;
	short unknown346;
	byte flags_348;
};

/* the 0x14 bytes of camera data a seat (+0x24) or a unit definition
   (+0xf0) holds */
struct s_unit_camera_data
{
	real unknown00;
	real unknown04;
	real unknown08;
	real unknown0c;
	real unknown10;
};

/* the field offsets the retail code reads */
#define UNIT_OFFSET_CHECK(field, offset) typedef char unit_offset_check_##field[offsetof(s_unit, field) == (offset) ? 1 : -1]
UNIT_OFFSET_CHECK(unknown030, 0x30);
UNIT_OFFSET_CHECK(position, 0x64);
UNIT_OFFSET_CHECK(linear_velocity, 0x88);
UNIT_OFFSET_CHECK(type, 0xaa);
UNIT_OFFSET_CHECK(unknown25c, 0x25c);
UNIT_OFFSET_CHECK(unknown208, 0x208);
UNIT_OFFSET_CHECK(unknown243, 0x243);
UNIT_OFFSET_CHECK(unknown2c4, 0x2c4);
UNIT_OFFSET_CHECK(unknown268, 0x268);
UNIT_OFFSET_CHECK(unknown26c, 0x26c);
UNIT_OFFSET_CHECK(unknown174, 0x174);
UNIT_OFFSET_CHECK(unknownc4, 0xc4);
UNIT_OFFSET_CHECK(unknown100, 0x100);
UNIT_OFFSET_CHECK(unknown198, 0x198);
UNIT_OFFSET_CHECK(unknown1fa, 0x1fa);
UNIT_OFFSET_CHECK(unknown1f8, 0x1f8);
UNIT_OFFSET_CHECK(unknownb4, 0xb4);
UNIT_OFFSET_CHECK(unknownf8, 0xf8);
UNIT_OFFSET_CHECK(unknown0d4, 0xd4);
UNIT_OFFSET_CHECK(flags_10a, 0x10a);
UNIT_OFFSET_CHECK(actor_index, 0x12c);
UNIT_OFFSET_CHECK(unknown13c, 0x13c);
UNIT_OFFSET_CHECK(unknown180, 0x180);
UNIT_OFFSET_CHECK(unknown1c8, 0x1c8);
UNIT_OFFSET_CHECK(unknown1ec, 0x1ec);
UNIT_OFFSET_CHECK(parent_seat_index, 0x1fc);
UNIT_OFFSET_CHECK(weapon_object_indices, 0x218);
UNIT_OFFSET_CHECK(unknown238, 0x238);
UNIT_OFFSET_CHECK(grenade_counts, 0x23e);
UNIT_OFFSET_CHECK(unknown2a0, 0x2a0);
UNIT_OFFSET_CHECK(unknown2bc, 0x2bc);
UNIT_OFFSET_CHECK(unknown2d8, 0x2d8);
UNIT_OFFSET_CHECK(unknown2dc, 0x2dc);
UNIT_OFFSET_CHECK(unknown294, 0x294);
UNIT_OFFSET_CHECK(unknown2ec, 0x2ec);
UNIT_OFFSET_CHECK(unknown330, 0x330);
UNIT_OFFSET_CHECK(unknown140, 0x140);
UNIT_OFFSET_CHECK(unknown1f6, 0x1f6);
UNIT_OFFSET_CHECK(unknown25a, 0x25a);
UNIT_OFFSET_CHECK(unknown2e0, 0x2e0);
UNIT_OFFSET_CHECK(unknown342, 0x342);
UNIT_OFFSET_CHECK(unknown2e8, 0x2e8);
UNIT_OFFSET_CHECK(unknown346, 0x346);
UNIT_OFFSET_CHECK(flags_348, 0x348);

/* the unit's animation state, at the offset +0x12a holds */
struct s_unit_animation
{
	long unknown00;
	byte unknown04[2];
	short unknown06;
	byte unknown08[0x68 - 0x8];
	long unknown68;
	word flags;
	byte unknown6e[0x7c - 0x6e];
	long name;
};

struct s_unit_header
{
	byte unknown00[8];
	s_unit *unit;
};

#define UNIT_GET(index) (((s_unit_header *)g_4e0300->data)[(index) & 0xffff].unit)
#define UNIT_DEFINITION_GET(unit) (g_4e3b44[(unit)->definition_index & 0xffff].bytes)
#define UNIT_SEAT_COUNT(definition) (*(long *)((definition) + 0x1c8))
#define UNIT_SEATS(definition) (*(s_unit_seat_definition **)((definition) + 0x1cc))
#define UNIT_ANIMATION(unit) ((s_unit_animation *)((byte *)(unit) + (unit)->animation_offset))

/* UNIT_GET with the index masked before the header array is read: the
   lookups that address the header as offset + array (0xcea00, 0xce0c0) */
static inline s_unit *unit_at_masked_index(long unit_index)
{
	long index = unit_index & 0xffff;
	s_unit_header *headers = (s_unit_header *)g_4e0300->data;

	return headers[index].unit;
}

/* a float rounded to an integer as the x87 does (fld, fistp) */
__forceinline long unit_round(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* the units among an object's children, with their seats (as damage.cpp) */
struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};

struct s_damage_object;

void function_ccab0(long unit_index);
void __stdcall function_cc810(long vehicle_index);
bool function_c48f0(long unit_index);
bool __stdcall function_c49b0(long unit_index);
bool __stdcall function_c58f0(long unit_index);
bool __stdcall function_c60c0(long unit_index);
bool function_c5eb0(long unit_index);
bool function_c6740(long unit_index);
void function_114c60(long unit_index);
void function_c6990(long unit_index);
void function_c6810(long unit_index);
void function_c50a0(long unit_index);
bool function_0c7070(long unit_index);
void function_b8b70(long object_index);
void function_bb950(long object_index, bool add, long delta);
void function_db5c0(long object_index);
void function_e4bd0(long arg_159e6d_2);
void __stdcall function_b8540(long object_index);
void function_ce920(long unit_index, long slot_index, long mode, bool flag);
bool function_e4050(long object_index);
bool function_e6900(long unit_index, s_unit_request *request);
void function_ccf20(long unit_index);
void function_b58c0(long index, dword mask);
void function_c8bb0(long unit_index, long vehicle_index, long *object_index, short *seat_index, short *priority,
	real *distance, bool *flag);
bool function_d1080(long unit_index, transform4x3f *matrix, s_unit_camera_data *camera);
void function_e69c0(long unit_index, long type);
void function_114240(long unit_index);
void function_a94b0(long unit_index);
bool function_a9440(long unit_index, long player_index);
void function_a7bc0(long unit_index);
bool function_a9500(long unit_index, long index);
bool function_101640(long weapon_index);
bool function_e68c0(long unit_index, long type);
struct s_effect_owner;
void function_b7930(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall function_b7b40(void *data);
void function_101980(long weapon_index, short rounds_loaded, short magazine_index, short rounds_total);
void function_10cdf0(long object_index);
void function_10ca80(long object_index, long a);
void function_ce6b0(long unit_index, long name, long object_index, real scale);
short function_101010(long weapon_index, short field_240);
bool function_100fd0(long weapon_index);
bool function_10f630(long object_index, long *first, long *second);
void function_b7360(long object_index);
bool function_c9040(long vehicle_index, long unit_index, short seat_index, point3f const *position,
	vector3f const *forward);
long function_1e4a10(long index);
void function_c5740(long unit_index, bool start);
void function_1520f0(long player_index);
short __stdcall function_cdeb0(long unit_index, long state_name, short slot, short direction);
bool function_100f00(long weapon_index);
bool function_1e3370(long actor_index, void *unknown);
void function_10cec0(long weapon_index, long unit_index, long parent_marker_name, long marker_name);
void function_1c9c80(long object_index, long unknown2d0, word unknown2c8, real unknown2cc, long a, bool b);
bool unit_has_weapon_definition(long unit_index, long definition_index);
bool __stdcall function_cd0c0(long unit_index, long weapon_index, short mode);
void function_10cd50(long weapon_index);
bool unit_action_active(long unit_index, long action_type);
byte function_10fcd0(long unit_index, long unknown, long state_name, long action_name);
bool function_100880(long weapon_index, long magazine_index);
bool function_10f930(long object_index, real time, bool from_end);
/* who is responsible for damage (damage.cpp) */
struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
	short unknown0a;
};

/* a damage event (0x88 bytes, damage.cpp) */
struct s_type_1e6529
{
	long definition_index;
	union
	{
		byte unknown04[4];
		dword flags;
	};
	s_damage_owner owner;
	long unknown14;
	long unknown18;
	long unknown1c;
	short unknown20;
	short unknown22;
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real unknown54;
	real unknown58;
	real unknown5c;
	real distance;
	real distance_scale;
	bool in_unknown_radius;
	byte unknown69[3];
	vector3f cone_direction;
	real unknown78;
	short material_index;
	short unknown7e;
	byte unknown80[4];
	bool unknown84;
	byte unknown85[3];
};

/* what damage did to an object (damage.cpp) */
struct s_damage_report
{
	byte unknown00;
	byte unknown01[3];
	dword flags;
	long definition_index;
	s_damage_owner owner;
	vector3f direction;
	point3f origin;
	byte unknown30[4];
	real scale;
	real unknown38;
	long unknown3c;
	short unknown40;
	byte unknown42[2];
	real unknown44;
	real unknown48;
	real distance;
	long unknown50;
};

extern s_damage_owner const *g_467420;
void __stdcall function_d6800(long object_index, s_damage_owner const *owner, bool notify_parent, bool unknown);
void function_d6a70(long object_index);
void __stdcall function_caa60(long unit_index, long object_index, point3f const *point, bool knocked, bool force);
void __stdcall function_bd020(long object_index);
bool __stdcall function_c98a0(point2f const *direction, long unit_index, long type, short value);
void function_1e9070(long player_index);
void function_a7a30(long object_index, dword mask);
void function_a8950(long unit_index, long definition_index);
long unit_get_player_index(long unit_index);
void function_f8110(long equipment_index);
extern bool g_4f55dc[16];
struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_4f55ec;
bool function_0bfe60(const dword *flags, long bit);
struct s_time_entry;
struct s_unknown_1e6a40;
extern s_unknown_1e6a40 *g_51e9c0;
void function_1e6980(s_time_entry *entries, short a, byte b);

/* a unit request type's handlers (unknown_0e6900.cpp) */
typedef bool (__stdcall *t_unit_request_proc)(long unit_index, s_unit_request *request);
typedef bool (__stdcall *t_unit_request_update_proc)(long unit_index, long type);
typedef void (__stdcall *t_unit_request_end_proc)(long unit_index, long type);

struct s_unit_request_definition
{
	t_unit_request_proc perform;
	t_unit_request_update_proc update;
	t_unit_request_end_proc finished;
	t_unit_request_end_proc interrupted;
};

extern s_unit_request_definition *g_4677c8[60];
point3f *function_b9dd0(long object_index, point3f *result);
struct s_small_index;
short function_0b67a0(const s_small_index *data);
bool havok_component_rigid_body_keyframed(long rigid_body_index, s_havok_component *component);
struct s_vehicle_ray;
bool __stdcall function_168f40(long flags, s_vehicle_ray const *ray, long ignore_object_index, long ignore_unit_index);
extern const long g_467430[5];
bool function_10f9b0(long unit_index, long state_name, long action_name, long a, transform4x3f *matrix, bool flag);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
void function_15e050(long object_index, short value);
void __stdcall function_153d10(long team, long definition_index, void *a, void *b, long c, real d, real e, bool f);
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner);
void function_107370(long device_index, real value);
void function_184060(long unknown3c, long unknown59, s_type_1e6529 *data, long unknown50);
void function_cafc0(long unit_index, point3f *position);
real function_11cf50(vector3f const *a, vector3f const *b);
void function_ba1d0(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
void function_b9a90(long object_index);
long function_11bf90(long object_index, point3f *point);
void function_b75a0(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void __stdcall function_b77d0(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
bool function_b9d20(long object_index);
void __stdcall function_bef30(long object_index, long a, long b, long c, bool d);
real function_30bf0(vector3f *v);
void __stdcall function_def60(point3f *point, long arg_159e6d_2, short mode, point3f const *origin,
	vector3f const *forward, real const *offsets);
void function_f1070(long vehicle_index, long *location, long *unknown3c0, point3f *point, long *unknown3c8,
	long *unknown3cc);
bool function_101b80(long weapon_index, short barrel_index, point3f *point);
void function_ce0c0(long unit_index);
struct s_damage_report;
bool function_10f340(long unit_index, long mode, long set);
void function_e3f00(long arg_159e6d_2);
real function_d1210(long object_index);
bool __stdcall function_ff5f0(long weapon_index, long name, real *value, bool *active);
void function_b9fc0(long object_index, vector3f *forward, vector3f *up);
void matrix4x3_from_forward_and_up(transform4x3f *out, vector3f const *forward, vector3f const *up);
extern vector3f *g_4687b8;
extern vector3f *g_4687bc;
void __stdcall function_b8ee0(long parent_index, long marker_name, long object_index, long a);
void function_10b360(long object_index);
void random_vector_in_cone(dword *seed, vector3f const *forward, real min_angle, real max_angle, vector3f *result);
void function_10cf80(vector3f const *impulse, long item_index, bool flag);
point3f *function_b9ef0(long object_index, point3f *result);
bool __stdcall function_bc1d0(long object_index, point3f const *point, long ignore_unit_index);

/* the globals of 0x5107e8 (unknown_29f5b0.cpp) */
struct s_5107e8
{
	bool flag0;
	byte unknown01[3];
	long time4;
	bool flag8;
};

extern s_5107e8 *g_5107e8;
void function_1bbdf0(long vehicle_index);
long havok_component_new(long object_index);
void havok_component_delete(long component_index);
void function_1cf120(long component_index);
void function_1d1540(s_havok_component *component);
void __stdcall function_b9b90(long object_index, bool disable);
bool function_1d48f0(point3f *arg_0, s_havok_component *component, long rigid_body_index, long type, point3f const *target,
	vector3f const *offset, s_location *location, real a5, real radius, bool a7, point3f const *root_point,
	long root_index);
void function_1420f0(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
vector3f *function_11d000(vector3f const *v, vector3f *out);
long function_baf40(long object_index);
bool function_16a7c0(point3f const *from, point3f const *to, long ignore_object_index, long ignore_unit_index,
	point3f *result);
bool function_1cb920(void *data, long mode);
bool function_1c9500(long unit_index, long actor_index, bool notify);
bool __stdcall function_c92c0(long unit_index, long vehicle_index, short seat_index, long *a, bool *b);
bool function_1df560(short team_a, short team_b);
bool function_138880();
void *function_1e5240(long actor_index);
long function_cbd50(long unit_index, short weapon_index);
struct s_collision_result_1697c0;
bool function_16a040(long flags, point3f const *point0, point3f const *point1, long ignore_object_index,
	long ignore_unit_index, s_collision_result_1697c0 *result);
s_location *object_get_root_location(long object_index, s_location *location);
long __stdcall function_d6c80(s_type_1e6529 *data, long ignore_object_index);
short *function_1886d0(long object_index, short *material_type);
struct s_globals_element;
class c_type_47f957;
s_globals_element *function_188690(c_type_47f957 index);
bool function_101380(long weapon_index);
bool function_1013e0(long weapon_index);
bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector, long ignore_object_index,
	long ignore_unit_index, s_collision_result_1697c0 *result);
bool function_bc380(long object_index, long block_offset, short size, long a);
void __stdcall function_10f260(long unit_index);
void function_114ec0(long unit_index, long a);
bool __stdcall function_cd7b0(long unit_index, long weapon_index, bool *modes);
void function_a8a30(long unit_index, long definition_index);
real normalize2d(point2f *v);
real function_11cc90(vector2f const *a, vector2f const *b);
/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state function_e70b0(long unit_index);
bool function_10ff40(long unit_index, long type, short side, short value, bool *flag, short *side_out, short *value_out);
void function_ba350(long object_index, real seconds);
bool function_101240(long weapon_index);
real function_10f7f0(long object_index);
real function_10f690(long object_index, real *duration);
bool function_a7670(long object_index);
void __stdcall function_d6bc0(long object_index);
void function_edfa0(long unit_index, point2f const *facing);
void __stdcall function_e4a20(long arg_159e6d_2, long object_index, point3f const *point, bool knocked);
void function_14cad0(long player_index, long unit_index);
void function_152340(void);
void function_1e2a90(long actor_index);
void function_d0e00(long unit_index, real rate);
void function_114e80(long unit_index);
/* the weapon's control flags from its holder: a word, passed by value */
struct s_weapon_control_flags
{
	word bits;
};
void function_100430(long weapon_index, s_weapon_control_flags value, real amount);
bool function_106030(long weapon_index);
bool function_159dd0(long player_index);
bool function_101d20(long weapon_index);
void function_1509e0(long player_index, long weapon_index, bool *modes);
void function_1060a0(long weapon_index, long unit_index);
struct s_juggernaut_globals;
extern s_juggernaut_globals *g_510c9c;
long function_113da0(long unit_index);
void function_113d20(long unit_index, real time);
long function_113df0(long unit_index);
void function_113d60(long unit_index, real time);
bool __stdcall function_110ab0(long unit_index);
real function_11ce20(vector3f const *a, vector3f const *b);
real function_1201a0(vector3f *v, vector3f const *fallback);
void function_11f0d0(vector3f *forward, vector3f const *target, real rate, vector3f *position, real max_angle, real scale);
void function_bba20(long object_index);
long function_176780(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b,
	point3f const *origin, vector3f const *direction);
void function_15cbf0(long attacker_index, long player_index, bool flags);
bool function_1147e0(long unit_index, bool a, real b, real c, long definition_index, bool hard);
void function_c86e0(long unit_index, bool keep_weapon_zoom);
void function_1c95d0(long unit_index, long attacker_index, short type, real amount);
void function_1c9e10(long unit_index, vector3f const *direction, real shake);
void function_c7840(transform4x3f const *frame, vector3f *current, vector3f const *desired, real rate, vector3f *velocity,
	real const *limits, real arg_3097c5_2, real pitch_rate);
bool __stdcall function_10f430(long unit_index, long mode, long weapon_class, long weapon_type, long set, real blend,
	bool force, long flags);
bool function_1012c0(long weapon_index);
long function_baf80(long object_index);
struct s_location;
#include "impacts.h"
void function_188180(long tag_index, long object_index, long index, long variant, c_type_47f957 material,
	point3f const *point, vector3f const *forward, long effect_value, s_location const *location, real scale);
long function_189060(long object_index, short value, point3f const *position, vector3f const *direction, real scale,
	long tag_index);


void function_d6660(s_type_1e6529 *data, long definition_index);
void __stdcall function_d7b80(s_type_1e6529 *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);

struct s_sound_label_play
{
	long label;
	long tag_index;
	real scale;
	char const *variant;
};

long function_189210(long object_index, s_sound_label_play const *play, long marker_name);

/* sends the unit request 8 between two updates of the unit */
// @retail 0xc4820
void __stdcall function_c4820(long unit_index)
{
	s_unit_request request;

	function_ccab0(unit_index);
	memset(&request, 0, sizeof(request));
	request.type = 8;
	function_e6900(unit_index, &request);
	function_cc810(unit_index);
}

/* whether nothing holds the unit back: false when +0x13c is set and the
   unit has no parent, or is in a third-person seat of it */
// @retail 0xc4970
bool function_c4970(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = true;

	if (unit->unknown13c != NONE && (unit->parent_index == NONE || function_c48f0(unit_index)))
	{
		result = false;
	}
	return result;
}

/* plays one of the globals' sounds at the object's marker 0x4000095 */
// The last two instructions to match were the marker immediate (eax) and the play record's address (edi):
// callers set up register arguments last to first, so 0x189210 takes the play record before the marker name.
// @retail 0xc5890
void function_c5890(long object_index, short index)
{
	long tag_index = *(long *)(*(byte **)((byte *)g_4e034c + 0x134) + index * 8 + 0xe8);

	if (tag_index != NONE)
	{
		s_sound_label_play play;

		play.label = NONE;
		play.tag_index = tag_index;
		play.scale = 1.0f;
		play.variant = 0;
		function_189210(object_index, &play, 0x4000095);
	}
}

/* the unit's per-tick checks: whether any of them changed something */
// @retail 0xc6b30
bool __stdcall function_c6b30(long unit_index)
{
	bool changed = function_c49b0(unit_index);

	changed |= function_c58f0(unit_index);
	changed |= function_c60c0(unit_index);
	changed |= function_c5eb0(unit_index);
	changed |= function_c6740(unit_index);
	function_114c60(unit_index);
	function_c6990(unit_index);
	function_c6810(unit_index);
	function_c50a0(unit_index);
	return changed;
}

// @retail 0xc6f80
void __stdcall function_c6f80(long unit_index, long a, long b)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->unknown1ec = a;
	unit->unknown1f0 = b;
}

/* whether the unit's animation is one of three (or 0x0c7070 holds) */
// @retail 0xc70b0
bool function_c70b0(long unit_index)
{
	bool result = function_0c7070(unit_index);

	if (!result)
	{
		long name = UNIT_ANIMATION(UNIT_GET(unit_index))->name;

		if (name == 0x80000c4 || name == 0x400004a || name == 0x50000c3)
		{
			result = true;
		}
	}
	return result;
}

/* the last object of the chain the units' +0x24c links. The link is tested
   through the unit and the result read through the pointer, as retail reloads it */
// @retail 0xc7100
long function_c7100(long unit_index)
{
	long result = NONE;
	s_unit *unit = UNIT_GET(unit_index);
	long *next = &unit->unknown24c;
	long value = *next;

	while (value != NONE)
	{
		result = *next;
		unit = UNIT_GET(result);
		value = unit->unknown24c;
		next = &unit->unknown24c;
	}
	return result;
}

// @retail 0xc8860
short function_c8860(long unit_index)
{
	return UNIT_GET(unit_index)->unknown240;
}

/* whether the unit, a biped, has bit 4 of +0x348 set */
// @retail 0xc8a10
bool function_c8a10(long unit_index)
{
	bool result = false;
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->type == 0)
	{
		result = (unit->flags_348 >> 4) & 1;
	}
	return result;
}

/* the number of seats function_c8a40 lists for the object */
// @retail 0xc8b80
short __stdcall function_c8b80(long object_index, s_object_seat *seats, short maximum_count)
{
	short count = 0;

	function_c8a40(object_index, seats, &count, maximum_count);
	return count;
}

/* clears the unit's flag 2 at +0x10a and its state that depends on it */
// score 13 (was 13): the final call receives the unit in EAX rather than retail ESI and becomes a tail
// jump, and `1 << type` lands in EDX (retail EAX). BLOCKED-BY 0xe4bd0, which inlines 0xe5930 where retail
// calls it (BLOCKED-BY 0xe5930: only a noinline declaration beside its definition keeps it out). Existing indexed/both byte helpers 22/22; state pointer 22; subscript 23;
// explicit state assignment 23; native state flags via pointer/at use 22/23;
// native flags with masked lookup 22. Round 89: the animation flags cleared as the word they are
// (bipeds.cpp's `word const *animation_flags`) 13, kept (retail's `and byte [eax+edi], 0xfb` and dead
// `add eax, edi`); a `word *animation_flags` local 10 (matches once 0xe4bd0 is called as retail does,
// see 0xe4bd0's note); on the word clear, a word subscript/`0xfffb`/offset first/short 13 each, dword 23.
// Round 94: `unit->type == 0` or `!unit->type` for the mask test 12 (retail's length, not its shl/test);
// 0xe4bd0's flag test as a field bit 13; a noinline declaration of 0xe4bd0 13; inline depth 0 around
// 0xe4bd0 (diagnostic) gives it retail's 61 bytes but inlines it here (86).
// Round 37 (fast): the mask test written `!= 0`, `(long)` mask, `1 & mask`, `1u << type` 13 each; the
// unit re-read for the test 58. Still BLOCKED-BY 0xe4bd0 (src/bipeds.cpp, held by another lane this
// round), whose retail ESI convention needs 0xe5930 called out of line.
// Round 281: masked lookup with native word clear 13; existing word setter 10; both native setters 10;
// computed type mask 13; boolean predicate 10; word setter with early guard/void return 10/10;
// masked lookup, word setter and predicate 9; minimal word setter and predicate 9 (both 92 bytes).
// Both forms scoring 9 lose 0xc2d00 (0 -> 2) in ordinary full links; rejected and original body restored.
// Round 38 (lane 17, plain): 0xe4bd0 declared first among the callees 13; declared just before this function
// 13; the mask test `== 1` 13; flag 2 cleared through the file's s_unit_flags_10a_view bit (struct moved up)
// 13; an early return before the 0xe4bd0 call 13. Still BLOCKED-BY 0xe4bd0 (its file held by other lanes).
// Round 97 (fast): existing bitfield view for the first clear 13; literal 0xfb 13; explicit first clear 13;
// animation flag reference 10 (NOT kept: one-use reference and gain below four); named type predicate 10
// (NOT kept: narrow shift and gain below four); explicit return 13; early guard 13; const unit pointer 13;
// final parameter read through its address 13. Original body restored.
// Round 38 (lane 17, plain): 0xe4bd0 declared first among the callees 13; declared just before this function
// 13; the mask test `== 1` 13; flag 2 cleared through the file's s_unit_flags_10a_view bit (struct moved up)
// 13; an early return before the 0xe4bd0 call 13. Still BLOCKED-BY 0xe4bd0 (its file held by other lanes).
// Round 82 (lane 11, fast): 0xe4bd0 declared after 0xbd020 (the move that gave 0xc98a0 retail's convention) 13; after
// 0xdb5c0 13; 0xe5930 declared before it 13; the word pointer local with the move 10 (not kept: one-use local, no match);
// the unit re-read for the type test 58 (repeat). BLOCKED-BY 0xe4bd0 (src/bipeds.cpp held this round) and 0xe5930.
// Round 112 (m3 lane 16, plain with 0xe4bd0 and 0xc2d00): `inline` on 0xe4bd0's definition 13 (same code); the existing
// word_flags_set for the +0x33e clear with the mask test plain or `!= 0` 10/10; with unit_at_masked_index 10; with
// byte_flags_set for the first clear too 10; all three existing helpers 10 (each 95 bytes: the mask temp takes EAX as in
// retail and only the 0xe4bd0 tail call is left; 0xc2d00 flips to 2, the accepted link flip). Round 281's 9 adds a
// named bool used once for the type test, which is kept only on a match. Still BLOCKED-BY 0xe4bd0 / 0xe5930.
// M3 lane 11 r97 (fast with 0xe4bd0, 91 throughout): the type in a named local for the mask test 13; the unit as a byte
// pointer with raw offsets 13; the mask spelled `(1 << 0)` 13; the animation-state offset in a named short 13; the type
// test inverted with an early return ahead of the 0xe4bd0 call 13 (all the same code). Still BLOCKED-BY 0xe4bd0
// (src/bipeds.cpp, held by another lane this round) and BLOCKED-BY 0xe5930: retail calls 0xe5930 from all six of its
// callers, ours expands it inside 0xe4bd0 (113 bytes against 61), which gives 0xe4bd0 the EAX convention.
// M3 lane 7 r162 (fast): the type-mask test as TEST_FIELD_BIT 10 (93 bytes: the shift narrows to `mov al, 1; shl al,
// cl`, retail shifts EAX); the existing word_flags_set for the +0x33e clear 10 (95 bytes, round 112's form re-measured);
// both 9 (92 bytes, narrow shift); with byte_flags_set for the +0x10a clear too 9; the mask spelled `(1 << 0)` with the
// word setter 10. None kept (the 9s rest on a narrowing bool cast, the 10s gain 3). Still BLOCKED-BY 0xe4bd0 (src/bipeds.cpp
// held this round) and 0xe5930: the only differences left at 10 are the tail call and the argument register.
// Round 246 (m3 lane 3, fast with 0xe4bd0, 91 throughout): the +0x33e clear as a byte subscript `((byte *)unit)[offset] &= ~4`
// 23 (100 bytes); that with the +0x10a clear as a byte subscript too 23; the byte subscript with `!unit->type` 12 (92 bytes, gain
// below four, not kept); the type test inverted with an early return 13; `(1u << unit->type) & 1u` 13. Still BLOCKED-BY
// 0xe4bd0 (EAX convention and tail call), itself BLOCKED-BY 0xe5930 (contributor file): our link expands 0xe5930 there.
// Round 128 (m3 lane 16, fast with 0xe4bd0 and 0xe5930): 0xe4bd0's biped through object_header_get 13 (0xe4bd0 91);
// 0xe4bd0's index `long const` 13; its 0xe18d0 flag written `1` 13; the first clear as `&= (byte)~4` 13; this
// function's index `long const` 13 (all the same code). Still BLOCKED-BY 0xe5930 (expanded inside 0xe4bd0).
// Round 132 (m3 lane 16, fast; src/bipeds.cpp held by another lane, so 0xe4bd0 untouched): the type test as a one-case
// switch 12 (92 B, `test al, al` in place of retail's shl/test, still the tail jump); the type mask taken into a bool
// at the top, before the three calls, 48 (106 B); the final call as a ternary statement 13; the unit read through a
// header-record pointer 13; the shift on `(long)unit->type` 13. Still BLOCKED-BY 0xe4bd0 (EAX tail call, retail ESI).
// M3 lane 6 r196 (fast; src/bipeds.cpp held by four lanes this round, so 0xe4bd0 untouched): the +0x33e clear through the
// file's `byte *state = (byte *)unit + unit->unknown33e;` idiom with a word clear 10 (95 B: retail's EAX shift, only the
// 0xe4bd0 tail call and its argument register left; one-use pointer and gain 3, not kept); that local with a byte clear 22
// (99 B); that local from a second unit lookup 59 (114 B); `return function_e4bd0(unit_index);` 13; the mask in a named
// long 13 (both the same code). Still BLOCKED-BY 0xe4bd0 (EAX convention, tail call), itself BLOCKED-BY 0xe5930.
// M3 lane 11 r126 (fast with 0xe4bd0): the +0x10a clear written out as `flags_10a = flags_10a & ~4` 13; one to three
// redundant pairs around the +0x33e word address 13 each; the word clear written out as an assignment 13 (all the same
// code). Still BLOCKED-BY 0xe4bd0 (EAX convention, tail jump), itself BLOCKED-BY 0xe5930 (expanded inside 0xe4bd0).
// score 10 (was 13) with stand-in SDK headers: the +0x33e word flag is cleared with word_flags_set.
// @retail 0xcaf00
void function_caf00(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->flags_10a &= ~4;
	function_b8b70(unit_index);
	function_bb950(unit_index, false, NONE);
	function_db5c0(unit_index);
	word_flags_set((word *)((byte *)unit + unit->unknown33e), 2, false);
	if ((1 << unit->type) & 1)
	{
		function_e4bd0(unit_index);
	}
}

/* the position of the unit's marker 0x4000095 */
// @retail 0xcaf60
void function_caf60(long unit_index, point3f *position)
{
	s_object_marker marker;

	function_b8d30(unit_index, 0x4000095, &marker, 1, false);
	*position = marker.matrix.position;
}

/* the position of the unit's marker 0x40000bd */
// @retail 0xcaf90
void function_caf90(long unit_index, point3f *position)
{
	s_object_marker marker;

	function_b8d30(unit_index, 0x40000bd, &marker, 1, false);
	*position = marker.matrix.position;
}

// @retail 0xcb7e0
void function_cb7e0(long unit_index, vector3f *vector)
{
	*vector = UNIT_GET(unit_index)->unknown168;
}

/* the first weapon the unit holds that is neither its current nor its next */
// @retail 0xcbe60
long function_cbe60(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (i != unit->current_weapon_index && i != unit->next_weapon_index && unit->weapon_object_indices[i] != NONE)
		{
			result = unit->weapon_object_indices[i];
			break;
		}
	}
	return result;
}

/* whether the unit (or what +0x248 names) has an actor */
// @retail 0xcc380
bool function_cc380(long object_index)
{
	s_unit *unit = UNIT_GET(object_index);

	if (unit->unknown248 != NONE)
	{
		unit = UNIT_GET(unit->unknown248);
	}
	return unit->actor_index != NONE;
}

/* the name of the unit's current animation, or NONE when it has none */
inline long unit_animation_name(long unit_index)
{
	long result = NONE;
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_animation *animation = UNIT_ANIMATION(unit);

	if (animation->unknown68 != NONE && animation->unknown00 != NONE && animation->unknown06 != NONE)
	{
		result = animation->name;
	}
	return result;
}

/* whether the unit's animation is 0x600008c */
// @retail 0xcc3c0
bool function_cc3c0(long unit_index)
{
	bool result = false;

	if (unit_animation_name(unit_index) == 0x600008c)
	{
		result = true;
	}
	return result;
}

/* whether the unit's animation is 0xd000042 or 0xc000043 */
// @retail 0xcc410
bool function_cc410(long unit_index)
{
	long name = unit_animation_name(unit_index);

	return name == 0xd000042 || name == 0xc000043;
}

/* whether the unit's seat has bit 2 of its flags */
// @retail 0xcc750
bool function_cc750(long unit_index, short seat_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < UNIT_SEAT_COUNT(definition))
	{
		result = UNIT_SEATS(definition)[seat_index].flags.bit2;
	}
	return result;
}

/* whether the unit's seat has bit 3 of its flags */
// @retail 0xcc7b0
bool function_cc7b0(long unit_index, short seat_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < UNIT_SEAT_COUNT(definition))
	{
		result = UNIT_SEATS(definition)[seat_index].flags.bit3;
	}
	return result;
}

// @retail 0xccb80
long function_ccb80(long unit_index)
{
	return UNIT_GET(unit_index)->unknown238;
}

/* adds to the unit's count of a grenade type and makes it current */
// @retail 0xcccd0
short function_cccd0(long unit_index, short grenade_type, short delta)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->grenade_counts[grenade_type] += delta;
	s_unit *again = UNIT_GET(unit_index);
	again->next_grenade_index = (char)grenade_type;
	again->current_grenade_index = (char)grenade_type;
	return unit->grenade_counts[grenade_type];
}

/* deletes the object +0x238 names */
// @retail 0xccd20
void function_ccd20(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->unknown238 != NONE)
	{
		function_b8540(unit->unknown238);
		unit->unknown238 = NONE;
	}
}

/* the unit's first empty weapon slot, or NONE */
// @retail 0xcd620
short function_cd620(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	short result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (unit->weapon_object_indices[i] == NONE)
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

/* the unit's count of a grenade type */
// @retail 0xcdff0
short function_cdff0(long unit_index, short grenade_type)
{
	if (grenade_type != NONE)
	{
		return UNIT_GET(unit_index)->grenade_counts[grenade_type];
	}
	return 0;
}

// @retail 0xce020
short function_ce020(long unit_index)
{
	return UNIT_GET(unit_index)->current_grenade_index;
}

/* runs 0xce920 on each weapon slot but the current and the next */
// @retail 0xcece0
void function_cece0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	for (long i = 0; i < 4; i++)
	{
		if (i != unit->current_weapon_index && i != unit->next_weapon_index)
		{
			function_ce920(unit_index, i, 0, false);
		}
	}
}

/* forgets the object +0x2a8 names when it is this one */
// @retail 0xceea0
void __stdcall function_ceea0(long unit_index, long object_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->unknown2a8 == object_index)
	{
		unit->unknown2a8 = NONE;
	}
}

/* whether the unit is a biped that 0xe4050 holds for */
// @retail 0xd03b0
bool function_d03b0(long unit_index)
{
	bool result = false;

	if (UNIT_GET(unit_index)->type == 0)
	{
		result = function_e4050(unit_index);
	}
	return result;
}

/* starts listing the units among the object's children */
// @retail 0xd0590
void function_d0590(long object_index, s_unit_child_iterator *iterator)
{
	s_unit *object = UNIT_GET(object_index);

	iterator->object_index = object_index;
	iterator->unit_index = NONE;
	iterator->seat_index = NONE;
	iterator->next_index = object->first_child_index;
}

/* the next unit among the object's children, or 0 */
// @retail 0xd05c0
s_damage_object *function_d05c0(s_unit_child_iterator *iterator)
{
	s_damage_object *result = NULL;

	while (iterator->next_index != NONE)
	{
		long unit_index = iterator->next_index;
		s_unit *unit = UNIT_GET(unit_index);

		iterator->next_index = unit->next_sibling_index;
		if ((1 << unit->type) & 3)
		{
			iterator->unit_index = unit_index;
			iterator->seat_index = unit->parent_seat_index;
			result = (s_damage_object *)unit;
			break;
		}
	}
	return result;
}

/* clears the unit's weapon indices, then its weapons and +0x238 */
// @retail 0xc4880
void __stdcall function_c4880(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	unit->unknown216 = NONE;
	unit->unknown217 = NONE;
	unit->current_weapon_index = NONE;
	unit->next_weapon_index = NONE;
	function_ccf20(unit_index);
	function_ccd20(unit_index);
}

/* outside mode 4: steps the unit's 4-bit counter at +0x210 and marks the
   object +0xd4 names */
// @retail 0xcea00
void function_cea00(long unit_index)
{
	if (g_4e6948->mode != 4)
	{
		s_unit *unit = unit_at_masked_index(unit_index);
		word counter = ((byte)unit->unknown210 + 1) & 0xf;

		if (counter == (word)NONE)
		{
			counter = 0;
		}
		unit->unknown210 = counter;
		unit->unknown214 = counter;
		unit = unit_at_masked_index(unit_index);
		if (unit->unknown0d4 != NONE)
		{
			function_b58c0(unit->unknown0d4, 0x2000);
		}
	}
}

/* the nearest seat 0xc8bb0 finds for the unit: its object and seat
   index; returns 0xc8bb0's third result */
// @retail 0xc8ef0
short __stdcall function_c8ef0(long unit_index, long a, long *object_index, short *seat_index)
{
	short result = 0;
	long found_object_index = NONE;
	short found_seat_index = NONE;
	real distance = 3.4028235e38f;
	bool flag = false;

	function_c8bb0(unit_index, a, &found_object_index, &found_seat_index, &result, &distance, &flag);
	*object_index = found_object_index;
	*seat_index = found_seat_index;
	return result;
}

/* a number of ticks that shrinks with the difficulty: eight seconds' worth
   on easy and normal, six on heroic, four on legendary */
// @retail 0xc5340
short function_c5340()
{
	real scale = 1.0f;
	long difficulty;

	if (g_4e6948->state == 1)
	{
		difficulty = g_4e6948->difficulty;
	}
	else
	{
		difficulty = 1;
	}
	switch ((short)difficulty)
	{
	case 2:
		scale = 0.75f;
		break;
	case 3:
		scale = 0.5f;
		break;
	}
	return (short)unit_round(g_510c54->field_2_3 * (scale * 8.0f));
}

/* the first of the unit's weapons whose definition has bit 3 at +0x12c */
// @retail 0xcfe40
short function_cfe40(long unit_index)
{
	short result = NONE;
	s_unit *unit = UNIT_GET(unit_index);

	for (long i = 0; i < 4; i++)
	{
		long weapon_index = unit->weapon_object_indices[i];

		if (weapon_index != NONE && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(UNIT_GET(weapon_index)) + 0x12c) >> 3) & 1))
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

/* the next grenade type the unit has, from the given one in a direction
   (0 keeps the given one when the unit has it) */
// @retail 0xcbec0
short function_cbec0(long unit_index, short grenade_type, short direction)
{
	s_unit *unit = UNIT_GET(unit_index);
	short result = NONE;

	if (grenade_type == NONE)
	{
		grenade_type = 0;
	}
	short type = grenade_type;
	do
	{
		if (unit->grenade_counts[type] > 0)
		{
			result = type;
			if (type != grenade_type || direction == 0)
			{
				break;
			}
		}
		if (direction < 0)
		{
			type = type == 0 ? 1 : type - 1;
		}
		else
		{
			type = type == 1 ? 0 : type + 1;
		}
	} while (type != grenade_type);
	return result;
}

/* whether the unit rides in a seat of its parent unit with bit 6 */
// @retail 0xc48f0
bool function_c48f0(long unit_index)
{
	bool result = false;

	if (unit_index != NONE)
	{
		s_unit *unit = UNIT_GET(unit_index);

		if (unit->parent_index != NONE)
		{
			s_unit *parent = UNIT_GET(unit->parent_index);

			if ((1 << parent->type) & 3)
			{
				result = (*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(parent))[unit->parent_seat_index].flags >> 6) & 1;
			}
		}
	}
	return result;
}

/* stores the position 0xd1080 finds for the unit at +0x270 and clears the
   vector at +0x27c */
// @retail 0xd1000
void function_d1000(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_camera_data camera;
	transform4x3f matrix;

	if (function_d1080(unit_index, &matrix, &camera))
	{
		real_point3d_set(&unit->unknown270, matrix.position.x, matrix.position.y, matrix.position.z);
	}
	unit->unknown27c.i = 0.0f;
	unit->unknown27c.j = 0.0f;
	unit->unknown27c.k = 0.0f;
}

/* how far the unit's animation 0x700005c (rising) or 0x700005d (falling)
   has run, as 0 to 1; 1 otherwise */
// @retail 0xd1410
real function_d1410(long unit_index)
{
	real result = 1.0f;

	if (unit_index != NONE)
	{
		s_unit_animation *animation = UNIT_ANIMATION(UNIT_GET(unit_index));

		if (animation->name == 0x700005c)
		{
			result = 0.0f;
			if (animation->unknown00 != NONE && animation->unknown06 != NONE)
			{
				result = ((c_animation_channel *)animation)->get_frame_ratio();
			}
		}
		else if (animation->name == 0x700005d)
		{
			real ratio = 0.0f;

			if (animation->unknown00 != NONE && animation->unknown06 != NONE)
			{
				ratio = ((c_animation_channel *)animation)->get_frame_ratio();
			}
			result = 1.0f - ratio;
		}
	}
	return result;
}

/* the definition of the seat the unit rides in, or 0 */
// @retail 0xc8fc0
s_unit_seat_definition *function_c8fc0(long unit_index)
{
	s_unit_seat_definition *result = 0;
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->parent_index != NONE)
	{
		short seat_index = unit->parent_seat_index;

		if (seat_index != NONE)
		{
			s_unit *parent = UNIT_GET(unit->parent_index);

			if ((1 << parent->type) & 3)
			{
				result = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];
			}
		}
	}
	return result;
}

/* stops five of the unit's request types, sends request 0x13 and runs
   0x114240 */
// @retail 0xce040
void function_ce040(long unit_index)
{
	s_unit_request request;

	function_e69c0(unit_index, 8);
	function_e69c0(unit_index, 0x12);
	function_e69c0(unit_index, 0);
	function_e69c0(unit_index, 0xa);
	function_e69c0(unit_index, 0x1b);
	memset(&request, 0, sizeof(request));
	request.type = 0x13;
	function_e6900(unit_index, &request);
	function_114240(unit_index);
}

/* a unit state set to its defaults: the name 0x6000086, NONE indices and
   the default vector three times */
struct s_unit_state_c6ef0
{
	long name;
	short unknown04;
	short unknown06;
	char unknown08;
	char unknown09;
	short unknown0a;
	short unknown0c;
	byte unknown0e[2];
	long unknown10;
	vector3f unknown14;
	long unknown20;
	long unknown24;
	vector3f unknown28;
	vector3f unknown34;
	vector3f unknown40;
	vector3f unknown4c;
	s_unit_state_tail tail;
};

// score 2 (was 2): the name store and shared NONE setup are exchanged; name
// after NONE 7, name before the zero 2, zero after NONE 2, zero removed 46,
// cached default pointer 6, later default pointer 2, tail NONE grouped 45,
// first vector early 16, zero floats swapped 4.
// @retail 0xc6ef0
void function_c6ef0(s_unit_state_c6ef0 *state)
{
	memset(state, 0, sizeof(*state));
	state->unknown04 = 0;
	state->name = 0x6000086;
	state->unknown06 = NONE;
	state->unknown08 = NONE;
	state->unknown09 = NONE;
	state->unknown0a = NONE;
	state->unknown0c = NONE;
	state->unknown28 = *g_4687a8;
	state->unknown34 = *g_4687a8;
	state->unknown40 = *g_4687a8;
	unit_state_tail_clear(&state->tail);
}

/* how far the unit's timer at +0x2be has run, by its kind at +0x2bc: kind 1
   counts down from 0xc5340's ticks, kind 2 up to ten seconds */
// @retail 0xc53c0
real function_c53c0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	switch (unit->unknown2bc)
	{
	case 1:
		return 1.0f - (real)unit->unknown2be / (real)function_c5340();
	case 2:
		return (real)unit->unknown2be / (real)unit_round(g_510c54->field_2_3 * 10.0f);
	}
	return 0.0f;
}

/* in mode 4, tells the player and actor code when the unit's +0x13c and
   +0x130 no longer match the ones it last saw (+0x2a8, +0x2ac) */
// @retail 0xd0d20
void function_d0d20(long unit_index)
{
	if (g_4e6948->mode == 4)
	{
		s_unit *unit = UNIT_GET(unit_index);

		if (unit->unknown13c != unit->unknown2a8)
		{
			if (unit->unknown13c != NONE)
			{
				function_a94b0(unit_index);
			}
			long player_index = unit->unknown2a8;
			if (player_index != NONE && record_pool_lookup(g_4e8c24, player_index))
			{
				function_a9440(unit_index, player_index);
			}
		}
		if (unit->unknown130 != unit->unknown2ac)
		{
			if (unit->unknown130 != NONE)
			{
				function_a7bc0(unit_index);
			}
			if (unit->unknown2ac != NONE)
			{
				function_a9500(unit_index, unit->unknown2ac);
			}
		}
	}
}

/* sends request 0x13 when the unit holds two weapons and either of them
   fails 0x101640; each weapon is read through its own copy of the object
   pool, so the guard and both reads look the unit up again, as retail does */
// @retail 0xd1540
void __stdcall function_d1540(long unit_index)
{
	if (UNIT_GET(unit_index)->current_weapon_index != NONE && UNIT_GET(unit_index)->next_weapon_index != NONE)
	{
		s_record_pool *objects = g_4e0300;
		s_record_pool *other_objects = g_4e0300;

		short index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_index;
		long weapon_index = NONE;

		if (index != NONE)
		{
			weapon_index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->weapon_object_indices[index];
		}
		short other_index = ((s_unit_header *)other_objects->data)[unit_index & 0xffff].unit->next_weapon_index;
		long other_weapon_index = NONE;

		if (other_index != NONE)
		{
			other_weapon_index = ((s_unit_header *)other_objects->data)[unit_index & 0xffff].unit->weapon_object_indices[other_index];
		}

		if (!function_101640(weapon_index) || !function_101640(other_weapon_index))
		{
			function_e68c0(unit_index, 0x13);
		}
	}
}

/* a weapon the unit starts with: its tag and rounds */
struct s_unit_starting_weapon
{
	byte unknown00[4];
	long tag_index;
	short rounds_loaded;
	word rounds_total;
};

/* creates a starting weapon for the unit; when asked, sets bit 8 of the
   weapon's item flags (the word at +0x12c) */
// @retail 0xccd60
long function_ccd60(s_unit_starting_weapon const *weapon, long unit_index, bool flag)
{
	long object_index = NONE;

	if (weapon->tag_index != NONE)
	{
		byte data[0xc4];

		function_b7930(data, weapon->tag_index, unit_index, 0);
		object_index = function_b7b40(data);
		if (object_index != NONE)
		{
			s_unit *object = UNIT_GET(object_index);

			if (*(long *)(UNIT_DEFINITION_GET(object) + 0x2c0) > 0)
			{
				function_101980(object_index, weapon->rounds_loaded, 0, weapon->rounds_total);
			}
			if (flag)
			{
				*(word *)((byte *)object + 0x12c) |= 0x100;
			}
		}
	}
	return object_index;
}

/* whether either weapon the unit holds is in state 1 or 2 (+0x20c) */
// @retail 0xcc0c0
bool function_cc0c0(long unit_index)
{
	s_record_pool *objects = g_4e0300;
	bool result = false;

	for (long hand = 0; hand < 2; hand++)
	{
		s_unit *holder = UNIT_GET(unit_index);
		short index = (&holder->current_weapon_index)[hand];
		long weapon_index = index != NONE ? holder->weapon_object_indices[index] : NONE;

		if (weapon_index != NONE)
		{
			char *weapon;

			result = result ||
				(weapon = (char *)((s_unit_header *)objects->data)[weapon_index & 0xffff].unit)[0x20c] == 1 ||
				weapon[0x20c] == 2;
		}
	}
	return result;
}

/* gets rid of an object the unit held: deletes it (mode 1, or when the
   unit or the object's definition asks) or has 0xce6b0 drop it with an
   animation by mode */
// @retail 0xce470
void function_ce470(long unit_index, long object_index, long mode)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(object_index));

	if (TEST_FIELD_BIT((UNIT_GET(unit_index)->flags_134 >> 16) & 1))
	{
		mode = 1;
	}
	if (*(long *)(definition + 0x38) == NONE)
	{
		mode = 1;
	}
	function_10cdf0(object_index);
	function_10ca80(object_index, NONE);
	if (mode == 1)
	{
		function_b8540(object_index);
	}
	else
	{
		long name = 0;

		switch (mode)
		{
		case 2:
			name = 0xa0005ad;
			break;
		case 3:
			name = 0x9000536;
			break;
		}
		function_ce6b0(unit_index, name, object_index, 1.0f);
	}
}

/* the unit's next zoom level after the given one: its weapon's (0x101010)
   when the weapon has zoom levels (0x100fd0), else, unless the weapon's
   flag 0 at +0x12e forbids it, the next of the globals' count (NONE past
   the last) */
// @retail 0xc8960
short function_c8960(long unit_index, short value)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool flag = false;
	long weapon_index = function_cbd50(unit_index, unit->current_weapon_index);
	short result = NONE;

	if (weapon_index != NONE)
	{
		byte *definition = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));

		flag = *(definition + 0x12e) & 1;
		if (function_100fd0(weapon_index))
		{
			result = function_101010(weapon_index, value);
			goto done;
		}
	}
	if (!flag)
	{
		long count = *(long *)(*(byte **)((byte *)g_4e034c + 0x134) + 0xb8);

		if (count > 0 && value + 1 < count)
		{
			result = value + 1;
		}
	}
done:
	return result;
}

/* sends request 0x17 when the unit's seat has bit 15 */
// @retail 0xd12b0
void function_d12b0(long unit_index, long seat_index, bool a, bool b)
{
	if (unit_index != NONE && seat_index != NONE &&
		TEST_FIELD_BIT((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit_index)))[seat_index].flags >> 15) & 1))
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x17;
		request.type17.unknown4 = a;
		request.type17.unknown5 = b;
		function_e6900(unit_index, &request);
	}
}

/* sends request 0x18 when the unit's seat has bit 15 */
// @retail 0xd1360
void __stdcall function_d1360(long unit_index, long seat_index, bool a, bool b)
{
	if (unit_index != NONE && seat_index != NONE &&
		TEST_FIELD_BIT((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit_index)))[seat_index].flags >> 15) & 1))
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x18;
		request.type17.unknown4 = a;
		request.type17.unknown5 = b;
		function_e6900(unit_index, &request);
	}
}

/* the dot product of two vectors' horizontal (i, j) parts */
static inline real unit_dot_product2d(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + a->j * b->j;
}

/* whether a biped faces along the direction: always while in animation
   0x6000084, else by the sign of its facing's dot product with it */
// @retail 0xcc010
bool __stdcall function_cc010(long object_index, vector3f const *direction)
{
	s_unit *unit = (s_unit *)function_badc0(object_index, 3);
	bool result = false;

	if (unit && unit->type == 0)
	{
		long unknown;
		long name = NONE;

		function_10f630(object_index, &name, &unknown);
		if (!(*(UNIT_DEFINITION_GET(unit) + 0xbe) & 1))
		{
			if (name == 0x6000084)
			{
				result = true;
			}
			else
			{
				result = unit_dot_product2d((vector3f const *)&unit->unknown18c, direction) > 0.0f;
			}
		}
	}
	return result;
}

/* the byte at +0x10a as bits */
struct s_unit_flags_10a_view
{
	word bit0 : 1;
	word bit1 : 1;
	word bit2 : 1;
	word unknown3 : 4;
	word bit7 : 1;
};

/* the unit's death outside mode 4: clears its flags, applies the globals'
   damage at +0x144 to it and, unless flag 2 at +0x10a, marks it */
// @retail 0xcffc0
void function_cffc0(long unit_index)
{
	if (g_4e6948->mode != 4)
	{
		s_unit *unit = UNIT_GET(unit_index);
		byte *globals = *(byte **)((byte *)g_4e034c + 0x144);

		bit_vector_set(&unit->flags_134, 21, false);
		bit_vector_set(&unit->flags_134, 5, false);
		((s_unit_flags_10a_view *)&unit->flags_10a)->bit7 = false;
		if (globals && *(long *)(globals + 0x48) != NONE)
		{
			s_type_1e6529 damage;

			damage.material_index = NONE;
			function_d6660(&damage, *(long *)(globals + 0x48));
			function_d7b80(&damage, unit_index, NONE, NONE, NONE, 0);
		}
		if (!TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2))
		{
			unit->flags_10a |= 0x20;
			function_b7360(unit_index);
		}
	}
}

/* whether 0xc9040 holds for any of the seat's markers on the unit */
// @retail 0xc6fb0
bool __stdcall function_c6fb0(long unit_index, long a, short seat_index)
{
	long marker_name = *(long *)((byte *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit_index)))[seat_index] + 0xc);
	bool found = false;
	s_object_marker markers[4];
	long count = function_b8d30(unit_index, marker_name, markers, 4, false);

	for (long i = 0; !found && i < count; i++)
	{
		if (function_c9040(unit_index, a, seat_index, &markers[i].matrix.position, &markers[i].matrix.forward))
			found = true;
	}
	return found;
}

/* whether a rider of the unit sits in a seat with bit 11 whose +0x3e is
   the given value */
// score 2 (was 2): only the order of the two argument loads before function_d0620 differs
// (retail moves unit_index into eax before taking the iterator's address). Flag 11 read as a field
// bit gives the rest. Iterator first, result first or an iterator pointer local 2; result after the call 77.
// Round 94: matches with 0xd0620's formals as (iterator, object_index), held for src/damage.cpp's callers.
// Round 410: Initializer inline/noinline, next inline/noinline, both inline and both noinline 2
// each; natural for initializer 2; predicate-defined result 49. All restored; initializer
// argument-load order remains.
// @retail 0xc9200
bool __stdcall function_c9200(long unit_index, short value)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;
	s_object_child_iterator iterator;

	function_d0620(&iterator, unit_index);
	while (function_d0690(&iterator) && !result)
	{
		if (iterator.child_value == unit_index && iterator.child_short != NONE)
		{
			s_unit_seat_definition *seat = &UNIT_SEATS(definition)[iterator.child_short];

			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1) && *(short *)((byte *)seat + 0x3e) == value)
			{
				result = true;
			}
		}
	}
	return result;
}

/* how far out of range two values are for the unit: 0 within, 1 past the
   first limits, 2 past the second (its actor's, else its definition's) */
// @retail 0xc96b0
void function_c96b0(long unit_index, long *result, real a, real b)
{
	s_unit *unit = UNIT_GET(unit_index);

	*result = 0;
	if (unit->actor_index != NONE)
	{
		byte *limits = (byte *)function_1e4a10(*(long *)((byte *)g_4f55f0->data + (unit->actor_index & 0xffff) * 0x888 + 0x54));

		if (limits)
		{
			if (a > *(real *)(limits + 0x24) || b > *(real *)(limits + 0x28))
			{
				*result = 2;
			}
			else if (a > *(real *)(limits + 0x18) || b > *(real *)(limits + 0x1c))
			{
				*result = 1;
			}
			return;
		}
	}
	byte *definition = UNIT_DEFINITION_GET(unit);
	if (b > *(real *)(definition + 0x10c))
	{
		*result = 2;
	}
	else if (b > *(real *)(definition + 0x104) || a > *(real *)(definition + 0x104))
	{
		*result = 1;
	}
}

/* puts a weapon in the unit's slot, or empties the slot and gets rid of
   the weapon there by mode (mode 4 keeps it) */
// @retail 0xcea70
void __stdcall function_cea70(short slot_index, long weapon_index, long mode, long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (weapon_index != NONE)
	{
		function_10ca80(weapon_index, unit_index);
		function_10cd50(weapon_index);
		unit->weapon_object_indices[slot_index] = weapon_index;
		unit->unknown228[slot_index] = 0;
	}
	else
	{
		long old_weapon_index = unit->weapon_object_indices[slot_index];

		unit->weapon_object_indices[slot_index] = NONE;
		if (mode != 4)
		{
			function_ce470(unit_index, old_weapon_index, mode);
		}
	}
	unit = UNIT_GET(unit_index);
	if (unit->unknown0d4 != NONE)
	{
		function_b58c0(unit->unknown0d4, (1 << (slot_index + 0x12)) | (1 << (slot_index + 0xe)));
	}
	function_cea00(unit_index);
}

/* attaches the weapon to the unit at its hand's marker (the unit
   definition's +0x158 or +0x15c), at the unit's marker +0x160 when the
   weapon has it, else at the weapon definition's +0x284 */
// @retail 0xd0870
void __stdcall function_d0870(long weapon_index, long unit_index, long secondary)
{
	byte *local_98b918_2 = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	byte *local_67e06b = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
	long parent_marker_name;

	if (!secondary)
	{
		parent_marker_name = *(long *)(local_98b918_2 + 0x158);
	}
	else
	{
		parent_marker_name = *(long *)(local_98b918_2 + 0x15c);
	}
	s_object_marker marker;
	long marker_name = *(long *)(local_98b918_2 + 0x160);
	if (marker_name == NONE || marker_name == 0 ||
		!function_b8d30(weapon_index, marker_name, &marker, 1, true))
	{
		marker_name = *(long *)(local_67e06b + 0x284);
	}
	function_10cec0(weapon_index, unit_index, parent_marker_name, marker_name);
}

/* drops every weapon the unit holds (mode 1: deletes them) */
// @retail 0xccf20
void function_ccf20(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	for (long i = 0; i < 4; i++)
	{
		if (unit->weapon_object_indices[i] != NONE)
		{
			function_cea70((short)i, NONE, 1, unit_index);
		}
	}
}

/* counts down the unit's timers: +0x2e8 (clearing +0x2e4), +0x2ca (then
   runs 0x1c9c80 with +0x2c8..+0x2d0) and +0x1f4 (then 0xcffc0); whether
   any ran */
// @retail 0xc6740
bool function_c6740(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if (unit->unknown2e8 > 0)
	{
		if (--unit->unknown2e8 == 0)
		{
			unit->unknown2e4 = 0.0f;
		}
		result = true;
	}
	if (unit->unknown2ca > 0)
	{
		if (--unit->unknown2ca == 0)
		{
			function_1c9c80(unit_index, unit->unknown2d0, unit->unknown2c8, unit->unknown2cc, 0, true);
			unit->unknown2c8 = 0;
			unit->unknown2d0 = NONE;
			unit->unknown2cc = 0.0f;
		}
		result = true;
	}
	if (unit->unknown1f4 > 0)
	{
		if (--unit->unknown1f4 == 0)
		{
			function_cffc0(unit_index);
		}
		return true;
	}
	return result;
}

/* one of a unit definition's weapons (+0x1c4, 8 bytes each) */
struct s_unit_definition_weapon
{
	long unknown0;
	long tag_index;
};

/* creates the unit definition's starting weapons (+0x1c0, +0x1c4) and
   gives them to the unit; deletes those it cannot take (or, in state 2,
   already has) */
// @retail 0xccab0
void function_ccab0(long unit_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));

	for (long i = 0; i < *(long *)(definition + 0x1c0); i++)
	{
		s_unit_definition_weapon *entry = &(*(s_unit_definition_weapon **)(definition + 0x1c4))[i];

		if (entry->tag_index != NONE)
		{
			byte data[0xc4];

			function_b7930(data, entry->tag_index, unit_index, 0);
			long weapon_index = function_b7b40(data);
			if (weapon_index != NONE)
			{
				if ((g_4e6948->state == 2 &&
					unit_has_weapon_definition(unit_index, UNIT_GET(weapon_index)->definition_index)) ||
					!function_cd0c0(unit_index, weapon_index, 1))
				{
					function_b8540(weapon_index);
				}
			}
		}
	}
}

/* lowers both of the unit's weapons (requests 8 and 0x12), then drops them */
// @retail 0xccff0
void __stdcall function_ccff0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_request request;

	unit->unknown216 = NONE;
	if (unit->current_weapon_index != NONE)
	{
		memset(&request, 0, sizeof(request));
		request.type = 8;
		request.type17.unknown4 = true;
		function_e6900(unit_index, &request);
	}
	unit->unknown217 = NONE;
	if (unit->next_weapon_index != NONE)
	{
		memset(&request, 0, sizeof(request));
		request.type = 0x12;
		request.type17.unknown4 = true;
		function_e6900(unit_index, &request);
	}
	function_ccf20(unit_index);
}

/* takes an amount from the unit's +0x2b0 and caps +0x2b8 (a quarter by
   default), unless its state +0x2bc is set (then 0xc5740 runs) */
// @retail 0xd0e60
void function_d0e60(long unit_index, real amount, real limit)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->unknown2bc)
	{
		function_c5740(unit_index, 0);
		return;
	}
	if (limit == 0.0f)
	{
		limit = 0.25f;
	}
	if (limit > unit->unknown2b8)
	{
		limit = unit->unknown2b8;
	}
	unit->unknown2b8 = limit;
	unit->unknown2b0 -= amount;
	if (TEST_FIELD_BIT((unit->flags_134 >> 3) & 1) && 0.05f > unit->unknown2b0)
	{
		unit->unknown2b0 = 0.05f;
	}
	s_unit *current = UNIT_GET(unit_index);

	if (current->unknown0d4 != NONE)
	{
		function_b58c0(current->unknown0d4, 0x800000);
	}
}

/* which hands the unit holds weapons in, and whether its seat lacks bit 5 */
struct s_unit_weapon_hands
{
	byte unknown00[8];
	bool one;
	bool two;
	bool seat_allows;
	byte unknown0b;
};

// @retail 0xcb430
void function_cb430(long unit_index, s_unit_weapon_hands *hands)
{
	s_record_pool *objects = g_4e0300;
	s_unit *unit = UNIT_GET(unit_index);

	memset(hands, 0, sizeof(*hands));
	if (function_cbd50(unit_index, UNIT_GET(unit_index)->current_weapon_index) != NONE)
	{
		s_unit *next = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit;
		short next_index = next->next_weapon_index;

		if (next_index != NONE && next->weapon_object_indices[next_index] != NONE)
		{
			hands->two = true;
		}
		else
		{
			hands->one = true;
		}
	}
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit *parent = ((s_unit_header *)objects->data)[unit->parent_index & 0xffff].unit;

		hands->seat_allows = !((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(parent))[unit->parent_seat_index].flags >> 5) & 1);
	}
}

/* asks the unit sharing the seat group of the unit's seat to get out
   (request 0x20); returns false */
// @retail 0xd0f30
bool __stdcall function_d0f30(long unit_index, bool a, bool b)
{
	s_unit *unit = UNIT_GET(unit_index);
	long parent_index = unit->parent_index;
	if (parent_index == NONE)
		return false;
	s_unit *parent = UNIT_GET(parent_index);
	if (!((1 << parent->type) & 3))
		return false;
	short seat_index = unit->parent_seat_index;
	if (seat_index == NONE)
		return false;
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];
	long occupant_index = NONE;
	if (*(short *)((byte *)seat + 0x3e) != NONE)
		occupant_index = function_c8f60(parent_index, *(short *)((byte *)seat + 0x3e));
	if (occupant_index != NONE && occupant_index != unit_index)
	{
		s_unit_request request;
		request.type = 0x20;
		request.type17.unknown4 = a;
		request.type17.unknown5 = b;
		if (function_e6900(occupant_index, &request))
			function_cc810(parent_index);
	}
	return false;
}

/* lowers the weapon in one of the unit's hands (request 8, or 0x12 for the
   second hand) */
// @retail 0xcd4e0
bool __stdcall function_cd4e0(long unit_index, short hand, bool flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if ((&unit->current_weapon_index)[hand] != NONE && (&unit->unknown216)[hand] != NONE)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		(&unit->unknown216)[hand] = NONE;
		request.type = hand != 0 ? 0x12 : 8;
		request.type17.unknown4 = flag;
		if (function_e6900(unit_index, &request))
		{
			if (hand)
			{
				function_cea00(unit_index);
			}
			if (unit->unknown13c != NONE)
			{
				function_1520f0(unit->unknown13c);
			}
			result = true;
		}
	}
	return result;
}

/* the weapon the unit, or the first rider down its children with bit 27 of
   its definition's +0xbc, holds; which unit holds it */
// @retail 0xcbd80
long __stdcall function_cbd80(long object_index, long *holder_index)
{
	s_record_pool *objects = g_4e0300;
	long weapon_index = function_cbd50(object_index, UNIT_GET(object_index)->current_weapon_index);

	if (weapon_index != NONE)
	{
		if (holder_index)
		{
			*holder_index = object_index;
		}
	}
	else
	{
		for (long child_index = ((s_unit_header *)objects->data)[object_index & 0xffff].unit->first_child_index; child_index != NONE;)
		{
			s_unit *child = UNIT_GET(child_index);

			if ((1 << child->type) & 3 && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(child) + 0xbc) >> 27) & 1))
			{
				weapon_index = function_cbd80(child_index, holder_index);
				if (weapon_index != NONE)
				{
					break;
				}
			}
			child_index = child->next_sibling_index;
		}
	}
	return weapon_index;
}

/* empties a weapon slot of the unit (deleting the weapon in mode 4, when
   it is used up, or in state 2 when it is neither kept nor fit), and
   resets the hands that would have taken it */
// @retail 0xce920
void function_ce920(long unit_index, long slot_index, long mode, bool flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	long weapon_index = unit->weapon_object_indices[(short)slot_index];

	if (weapon_index != NONE)
	{
		if (g_4e6948->mode == 4 || *(real *)((byte *)UNIT_GET(weapon_index) + 0x184) >= 1.0f ||
			(g_4e6948->state == 2 && !function_100f00(weapon_index) && !function_101640(weapon_index)))
		{
			mode = 1;
		}
		function_cea70((short)slot_index, NONE, mode, unit_index);
		for (long hand = 0; hand < 2; hand++)
		{
			if ((short)slot_index == (&unit->unknown216)[hand])
			{
				if (flag)
				{
					(&unit->unknown216)[hand] = (char)function_cdeb0(unit_index, NONE, (&unit->current_weapon_index)[hand], 0);
				}
				else
				{
					(&unit->unknown216)[hand] = NONE;
				}
			}
		}
	}
}

/* once: sets the unit's flag 21 and a random angle at +0x2d8 around its
   actor's direction (or its own facing) */
// @retail 0xcfec0
void function_cfec0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (!TEST_FIELD_BIT((unit->flags_134 >> 21) & 1))
	{
		real actor_vector[2];
		real range;

		bit_vector_set(&unit->flags_134, 21, true);
		if (unit->actor_index != NONE && function_1e3370(unit->actor_index, actor_vector))
		{
			unit->unknown2d8 = 0.0f;
			range = 0.43633232f;
		}
		else
		{
			/* the angle keeps the vector's first component, as in retail; the
			   named double gives retail's 8-byte aligned frame */
			double angle = atan2(unit->forward.j, unit->forward.i);
			actor_vector[0] = (real)angle;

			if (actor_vector[0] > 3.1415927f)
			{
				actor_vector[0] -= 6.2831855f;
			}
			unit->unknown2d8 = actor_vector[0];
			range = 1.7453293f;
		}
		unit->unknown2d8 += function_259d0(&g_4e7408->unknown0, 0, 0, -range, range);
	}
}

/* the object that answers for the unit: the vehicle when the unit's seat
   has bit 0 or 3, or a rider of that vehicle with bit 27 of its
   definition's +0xbc and its object flag 26; else the unit */
// MATCH (was 1): one `return unit_index` for every path, the equality test at the top, and the child found in the loop
// assigned to `unit_index` before a `break`. Retail's per-level epilogues are copies of that one return: the back end
// gives every branch into a short return block its own copy before the registers are assigned, so each copy pops what
// its level has pushed, and the NONE exit keeps `mov eax, ebx` because the copy is made after the optimiser could have
// put the constant there. With the child returned from inside the loop there are two return statements and no copies
// (the 62 below).
// Earlier at 1 (was 113): a return after each closing brace gives retail's per-level epilogues, lazy pushes and
// exit order. Left: the last exit (unit_index == NONE) returns the constant (or eax, -1); retail moves ebx
// (mov eax, ebx), so it did not fold the value there - the 11-15 round's `>` spelling of that test keeps the fold
// away. Tried: a result variable returning at each level 47;
// (mov eax, ebx), so it did not fold the value there. Tried: a result variable returning at each level 47;
// early-return chain 99; nested ifs with one final return and the parameter reassigned 62 (one shared epilogue,
// all four registers pushed first); early return for NONE at the top 92; a result variable with one final
// return 113. Round 1 of #1049, all still 2 (or eax, -1 kept): result variable / copy of the parameter
// (`original`) returned at the last exit; `valid = unit_index != NONE` as the test; (dword) casts on the compare;
// while instead of if. Failing differently: `~unit_index != 0` 96; early return of unit_index for the NONE case
// at the top 99 (layout moves the exit first). The optimizer substitutes -1 on the NONE edge whatever the
// spelling of the returned copy.
// Permuter (25 min on #1049, about 900 variants): nothing below its own baseline (1 in its render).
// Round 82 (lane 11, fast): `NONE != unit_index` 2; `!(unit_index == NONE)` 2; the seat-level and parent-level returns
// merged into the final one 39 (246 B); the parent-level return merged into the final one 12 (252 B: the shared exit
// returns `mov eax, ebx` as retail, but VC then pushes EDI before the first test); the seat-level return merged into
// the parent-level one 32. So retail's NONE exit is a separate epilogue without the edge constant.
// m3 lane 16 r104 (fast, callers 0x1a4900/0x1a4c00 checked): the parent index through a ternary on the NONE test with the
// seat read through a second lookup 12 (252 B: every exit returns `mov eax, ebx` as retail, but EDI is pushed before the
// first test); `unit_index != NONE && UNIT_GET(unit_index)->parent_index != NONE` 99 (the argument moves to the stack and
// both callers lose their match); the unit as `unit_index != NONE ? UNIT_GET(unit_index) : NULL` 97 (same loss); one early
// return for `unit_index == NONE || parent == NONE` 99 (same loss); parent and seat tested together with && 33.
// Compile-only probes: VC puts the constant into every NONE exit that is its own block, for a parameter, a call result or a
// load alike; the 11 matched functions whose NONE edge returns the register all reach a return shared with another path.
// Hypothesis (inferred from that scan, not measured): retail's NONE exit was a shared return split again before the pushes
// were placed.
// MiniMax A (11-20): no new form, no lower score (1): the entry branch is still `jle` where retail has `je`; the
// equality spelling gives retail's branch but VC folds the NONE exit's register copy to `or eax, 0xffffffff` (2, 258
// bytes); a local copy of the parameter returned at that exit folds the same way (2) whichever way the test is spelled,
// one trailing `return` for all four paths merges the epilogues (62, 239 bytes) and a shared exit hoists retail's lazy
// pushes into the prologue (12); retail's NONE exit has a single predecessor, so no phi can restore the unfolded copy.
// This round added: the equality test written as an early return or with the body in an `else` measures 92 (the copy
// still folds and the entry block loses retail's `push edi`), and a `result` local assigned the parameter and returned
// at every exit measures 47 whether the entry test reads the parameter or the local (the extra phi moves the unit
// pointer from EAX into ECX).
// MiniMax A (11-20): no new form, no lower score (1): the NONE test is a jle here and a je in retail
// MiniMax B (11-19): no new form kept, no lower score (1): this round worked out why the equality spelling cannot be
// used - with `unit_index != NONE` VC proves the value to be -1 at the exit and folds the returned copy to a constant,
// so the copy survives only with the `> NONE` spelling and its `jle`; retail's exit block has a single predecessor
// as well, so no merge of two paths can restore the unfolded copy, and the one-instruction difference stands. A separate
// `long result` local, assigned the parameter at the top and the parent index in the seat branch, with the entry test
// on the parameter, scores 47: the extra phi moves the unit pointer from EAX to ECX and the exit copies out of place.
// The single-exit spelling of that body (one `return result` at the end) measures 113: it hoists retail's lazy pushes
// into the prologue, and the matched 0xbaf40 and 0x6a690 show that an unfolded exit needs a two-predecessor phi,
// which retail's single-predecessor NONE exit does not have.
// MiniMax R (11-16): no new form, no lower score (1): the entry branch is still `jle` where retail has `je`; the
// `!= NONE` spelling gives retail's `je` but VC folds the NONE exit to the constant again (2), and dropping the
// inner returns to merge the exits moves retail's lazy pushes into the prologue (62 for all three, 12 for the
// parent-level one, 39 for the seat-level and parent-level ones). Compile-only probes: a returned local or the
// returned parameter folds to `or eax, 0xffffffff` unless the exit is a merge of two paths, and retail's five
// exits are tail-duplicated copies of one return, which this build's frame layout cannot reproduce. This round's
// battery measured a merged exit (2), a copy tested and returned (2), a copy tested with the parameter returned (160),
// a masked compare (95) and an early return (92): every equality spelling folds the NONE exit to the constant, so the
// `jle` spelling stays as the closest form.
// MiniMax E (11-15): no new form, no lower score (1): the last exit still branches with `jle` where retail has `je`; the equality spelling gives `je` but folds the returned copy to the constant, a result variable keeps the copy only by losing retail's `mov ebx, eax` prologue (47), and a 300 s permuter run over the body (annealing, 2000 tries, 27 tries reached) stays at 1.
// MiniMax E (11-16): no new form, no lower score (1): the `!= NONE` spelling matches retail's branch but VC folds the
// NONE exit to `or eax, 0xffffffff` again (2, 258 bytes); the parameter copied into a local before the test, the test
// written on that copy and the copy returned at the exit all keep the fold (2 each), the exit value masked with a shift
// pair keeps the register but leaves the shifts in the body (4), and `unit_index + 1 != 0` changes the compare encoding
// (95). The `> NONE` spelling of the 11-15 round stands as the only form that keeps retail's `mov eax, ebx` there.
// MiniMax C (11-15): no new form, no lower score (2): the only difference left is still the last exit, where the value for unit_index == NONE is returned as the constant or eax, 0xffffffff and retail moves the register copy into eax instead; this round's forms - a return of the parameter through a copy of a different width, the test written on the copy, the sentinel compared as an unsigned constant, the sentinel written as a sum and as a bitwise negation - either keep the fold or change the compare encoding, and the permuter (300 s, 2 variants) found nothing below its own baseline.
// MiniMax D (11-15): the NONE test is spelled `unit_index > NONE` instead of `unit_index != NONE`, so
// VC no longer proves the value at the NONE exit to be exactly -1 and keeps retail's `mov eax, ebx` there (our
// `or eax, 0xffffffff` was the whole difference); the body is now retail's 257 bytes and every other instruction
// agrees. The two tests differ only for an index below NONE, which neither caller (a unit index read from a
// unit record) can pass.
// MiniMax D (11-14): no new form, no lower score (2): the only difference left is still the last exit, where the value for unit_index == NONE is returned as the constant or eax, 0xffffffff and retail moves the register copy into eax instead; a copy of the parameter returned at that exit still folds the constant (2), and a copy carried through the body drops the register copy (47).
// MiniMax R (11-14): no lower score (2): the last exit still returns the constant where retail moves the register copy, so
// the body is 258 bytes against retail's 257. New forms this round: a result local compared and returned at every level (the
// copy in ebx is dropped and the test moves to eax, 47), the same local tested through a pointer cast (2, the fold stays) and
// the NONE test written on the local copy itself (2). The value stays a register copy only where an exit is reached from two
// paths, and merging the exits moves the edi push into the prologue.
// MiniMax G (11-13): no lower score (2): the only remaining difference is the last exit, where the value for
// unit_index == NONE is returned as the constant (or eax, 0xffffffff) and retail moves the register copy
// (mov eax, ebx), so our body is 258 bytes against retail's 257. This round tried fifteen more forms: a result local
// returned at every level (113, 47 and 58, according to where it is assigned and returned), a copy of the value in the
// exit as int, long, unsigned or as an index (2 each), one return per level through that local (47), the exits shared
// by two paths (12, 32 and 39) and the local tested against itself (47 twice); every one of them scores 2 or worse,
// because the local's value merges the exits and drops the copy in ebx. The body stands as found.
// MiniMax H (11-12): no new form, no lower score (2): the exit for unit_index == NONE still returns the constant (or eax, 0xffffffff) where retail moves ebx; a result local (46) and a single final return (62) both change the frame and the register allocation, and this round's unsigned comparison (0xffffffffu) and the copy of the parameter that the test uses instead of the parameter itself both keep the fold, so the body stands as found.
// MiniMax H (11-11): no new form, no lower score (2): the exit for unit_index == NONE returns the constant (or eax, 0xffffffff) where retail moves ebx (mov eax, ebx), so the body is one byte longer; the value is kept in the register only where an exit is shared with another path, and merging the exits moves the edi push into the prologue.
// MiniMax S (11-11): no new form, no lower score (2); the copy propagation from the compared value into the returned one cannot be broken without a form review rejects, so the body stands as found.
// MiniMax G (11-11): no new form, no lower score: a result variable returned at each level 47 (the copy in ebx is
// dropped, so the prologue changes) and one final return 113 (the exits merge into one epilogue); a probe shows VC7
// folds the -1 into every separate exit, for a parameter, a copy or a cast alike, and keeps the register copy only
// when one return is reached from two paths, which merges the exits and moves the EDI push.
// MiniMax G (11-13): no lower score (2): the last exit still returns the constant where retail moves the register copy;
// dropping the unit-level return so that the NONE exit shares the final return gives retail's register copy but pushes
// EDI ahead of the branch (12, 252 B), so the per-level epilogues are what keep the lazy pushes.
// MiniMax G (11-12): no new form tried this round, no lower score (2): the only remaining difference is the last
// exit, which returns the constant where retail moves the register copy, and no spelling of the copy avoids the fold.
// MiniMax S (11-16): no new form, no lower score (1): the only difference left is the entry branch - this build's `>`
// spelling of the test gives retail's `jle` where retail has `je`, and with it every exit returns the register copy as
// retail does; the `!=` spelling gives retail's `je` but then the compiler folds the NONE exit to the constant, and a
// copy spelled as a local, as a widened index or as an unsigned value is copied away again. This round adds the
// complement test (`~unit_index != 0`, 96) and the shift test (`unit_index + 1`, 95), which leave three extra
// instructions at the entry, and a copy of the index in a local for the NONE exit only, which is propagated back and
// folds the exit as before (2); the permuter (annealing, 428 s, 38 tries) found no variant below 1.
// MiniMax E (11-20): no new form, no lower score (1): the one difference left is still the branch at the NONE test, where this build's greater-than spelling gives jle and retail has je; the equality spelling gives retail's branch but VC folds the NONE exit's register copy to the constant (2), and a copy that all four exits return keeps the copy but loses retail's `mov ebx, eax` prologue (47).
// MiniMax R (11-11): no new form tried this round, no lower score (2): the body is 258 bytes against retail's 257 and the last exit is the only difference left; every exit form measured before moves retail's lazy pushes into the prologue.
// Round 430: child result assigned before break 28; typed child flags 2;
// typed parent table 2; existing unit/parent/sibling getter 2/2/2;
// plain child while 2; null-child continue 2. No lower score.
// MiniMax B (11-13): no new form, no lower score (2): the body is 258 bytes against retail's 257 and the last exit is
// still the only difference left - it returns the constant where retail moves the register copy (mov eax, ebx); every
// spelling of that copy folds back into the constant, and the per-level epilogues of the earlier forms move retail's
// lazy pushes into the prologue.
// MiniMax E (11-16): no new form, no lower score (1): the one difference left is still the branch at the NONE test - this
// build's greater-than test gives jle where retail has je - and every spelling that produces the equality branch makes VC
// fold the NONE exit's value into `or eax, 0xffffffff`; the switch on the parameter, the equality test with an else arm,
// the test on a copy of the parameter with the parameter returned, the copy typed unsigned and the copy returned all fold
// the same way (2, 258 bytes), while the form that shares the NONE exit with the parent's NONE exit keeps the register copy
// but merges the two exits and moves `push edi` ahead of the branch (12, 252 bytes); a cast on the compare does give
// retail's je, but the exit still folds (2, 258 bytes), `unit_index + 1 != 0` gives 95 (255 bytes) and a result variable
// with a definition on each arm gives 50 (246 bytes); the body stands.
// MiniMax A (11-14): still no lower score (2): one exit for the whole body (a result variable with a
// break out of the child search) gives 97, and letting the parent-level path fall through to the last
// return so that it shares the exit with the NONE path gives 12, because the shared path moves
// `push edi` ahead of the branch on the NONE edge. Retail's NONE exit at 0xcb7cc has its own epilogue
// (pop ebx, pop ecx, ret, no pop edi), so it cannot be tail-shared with the other exits, and the
// shared-return observation from the earlier scan has to be about the value at that exit being a merge
// rather than about a shared block: the source would return a variable with more than one definition
// while the tested variable stays a separate copy in EBX (retail's `mov ebx, eax; cmp ebx, -1`). Every
// form tried that gives the returned variable a second definition also loses the EBX copy, because the
// test moves back onto the parameter in EAX, so the two requirements pull against each other.
// MiniMax A (11-14): no new form, no lower score (2): a plain full-build check of this body gives the
// same single difference as the reduced image (the NONE exit returns `or eax, 0xffffffff` where retail
// moves the register copy), so the reduced image's unresolved globals are not the cause; a result
// variable compared, assigned and returned through all four exits keeps our order (47), because VC's
// copy propagation drops the copy and takes the test on the parameter in EAX, which loses retail's
// `mov ebx, eax` prologue.
// P455: Explicit rejected else-return arms at unit/parent/seat levels, seven
// subsets 2/2/2/2/2/2/2; signed-range non-sentinel admission 92.
// NOT kept: no exact separate NONE exit; original body and lazy saves restored.
// MiniMax S (11-17): no new form, no lower score (1): the one difference left is still the branch at the NONE test, where this build's greater-than test gives jle and retail has je; the equality test with the body as the then arm gives retail's branch but folds the NONE exit's value into the constant (2), the same with the parameter copied into a local of its own (2), the equality test as an early return (92) and the one's complement form (96, which builds not/test instead of cmp); a local copy of the parameter that the body reassigns measures 46 and 47 and shortens the body to 247 bytes, so the copy goes to memory and the branch and the exit cannot both be had from one source shape.
// MiniMax C (11-17): no new form, no lower score (1): the entry branch is still jle where retail has je; the equality spelling gives retail's je but VC folds the NONE exit to or eax, 0xffffffff again (2), and dropping the inner returns to one return at the end moves retail's lazy pushes into the prologue (62), so the jle spelling stands.
// MiniMax A (11-19): no new form, no lower score (1): the one difference left is still the branch at the NONE
// test, where this build's greater-than test gives jle and retail has je. The equality spelling gives retail's
// je on EBX but VC then folds the NONE exit's register copy to the constant (2). A copy that all four exits
// return keeps the copy alive - the exit is no longer folded - but the copy takes EBX and the test moves to
// EAX, which loses retail's `mov ebx, eax` prologue (47). A copy that the test and the lookup share is
// propagated back into the parameter, so the branch matches and the exit folds again (2); the same copy
// tested and returned on its own gives the test on EAX (47). One exit at the end merges the four epilogues
// into one and moves retail's lazy pushes into the prologue (113). Retail's exit block has a single
// predecessor, so no merge can restore the copy there.
// MiniMax G (11-20): no new form, no lower score (1): the entry branch is still jle where retail has je;
// spelling the test as an equality gives retail's je but VC folds the NONE exit's register copy into
// the constant (2, 258 bytes); a copy returned by all four exits keeps the copy alive but the test moves to EAX,
// which loses retail's `mov ebx, eax` prologue (47, 247 bytes). The body stands.
// MiniMax H (11-20): no new form, no lower score (1): the entry branch is still jle where retail has je.
// return at the end, so the NONE exit holds a merged value instead of the parameter copy, merges the four
// lazy-push epilogues into one and moves the pushes into the prologue (97).
// M3 lane 2 r160 (fast screen with callers 0x1a4900 and 0x1a4c00, both MATCH unless noted; control 1): range tests that
// are an equality only for this sentinel are not narrowed to one: `(dword)unit_index < 0xffffffff` 1 (`jae` in place
// of `jle`), `(dword)unit_index <= 0xfffffffe` 2 (`cmp ebx, -2` / `ja`), `unit_index < NONE || unit_index > NONE` 92
// (253 B, two branches). The `!=` test with the NONE exit returning the parameter read through a pointer to it 104
// (264 B), the test itself read through that pointer 104, the pointer declared first 104 (all three the same code: the
// parameter then arrives on the stack, and the callers go to 180 and 293).
// M3 lane 12 r198 (h2m fast with callers 0x1a4900 and 0x1a4c00, MATCH unless noted; control 1): the test as
// `!(unit_index >= NONE && unit_index <= NONE)` 92 (253 B); `unit_index >= 0` 6 (256 B, test/jl); a separate
// `object_index` result returned at the three inner exits with the parameter returned at the NONE exit 53 (241 B);
// diagnostics: the body below the NONE test in an inline helper called as `if (unit_index != NONE) return
// helper(unit_index); return unit_index;` 340 (stays out of line, 14 B; both callers lose), the same helper
// `__forceinline` 51 (252 B; callers 3 and 1). No lower score.
// M3 lane 8 r249 (fast screen with callers 0x1a4900 and 0x1a4c00, both MATCH; control 1): the test as `unit_index ^ NONE`
// 96 (254 B); `unit_index >= 0 || unit_index < NONE` 90 and the halves the other way round 89 (255 B, two branches);
// `(unit_index != NONE) != false` 2 (258 B: the NONE exit folds to the constant); `unit_index > NONE || unit_index <
// NONE` 92 (253 B); `unit_index >= 0 || unit_index != NONE` 100 (264 B). No lower score.
// M3 lane 13 r170 (fast screen with callers 0x1a4900 and 0x1a4c00, both MATCH; control 1): the test as `unit_index -
// NONE` 95 (255 B); `!((dword)unit_index > 0xfffffffe)` 2 (the NONE exit folds); `(dword)unit_index + 1 != 0` 95;
// `unit_index < 0 ? unit_index != NONE : true` 109 (269 B); `unit_index >= NONE && unit_index != NONE` 107 (269 B);
// `unit_index > NONE || unit_index <= -2` 99 (264 B). No lower score.
// M3 lane 1 r182 (fast screen with callers 0x1a4900 and 0x1a4c00, both MATCH; control 1): the `!=` test through a
// file-local forceinline predicate 2 (the NONE exit folds through the expanded test as well); `unit_index != NONE ==
// true` 2; `unit_index != (long)NONE` with the NONE return in an else arm 2 (both fold); `unit_index != NONE &&
// unit_index > NONE` 1 (the `!=` half is dropped, same bytes); `unit_index > NONE || unit_index >= 0` 89 (255 B).
// No lower score.
// @retail 0xcb6d0
long function_cb6d0(long unit_index)
{
	if (unit_index != NONE)
	{
		s_unit *unit = UNIT_GET(unit_index);
		long parent_index = unit->parent_index;

		if (parent_index != NONE)
		{
			short seat_index = unit->parent_seat_index;

			if (seat_index != NONE)
			{
				s_unit *parent = UNIT_GET(parent_index);
				s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];

				if (*(byte *)seat & 1 || TEST_FIELD_BIT((*(dword *)seat >> 3) & 1))
				{
					unit_index = parent_index;
				}
				for (long child_index = parent->first_child_index; child_index != NONE;
					child_index = UNIT_GET(child_index)->next_sibling_index)
				{
					s_unit *child = (s_unit *)function_badc0(child_index, 3);

					if (child && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(child) + 0xbc) >> 27) & 1) &&
						TEST_FIELD_BIT((child->object_flags >> 26) & 1))
					{
						unit_index = child_index;
						break;
					}
				}
			}
		}
	}
	return unit_index;
}

/* applies a unit state (0xc6ef0's) to the unit */
// @retail 0xc6de0
void function_c6de0(long object_index, void *control)
{
	s_unit *unit = UNIT_GET(object_index);
	s_unit_state_c6ef0 *state = (s_unit_state_c6ef0 *)control;

	unit->unknown1b0 = state->unknown14;
	unit->unknown1c0 = state->unknown20;
	unit->unknown1c4 = state->unknown24;
	unit->unknown1bc = (char)state->unknown04;
	if (state->unknown06 == unit->unknown214)
	{
		*(dword *)&unit->unknown214 = *(dword *)&state->unknown06;
	}
	if (state->unknown0a != NONE)
	{
		unit->next_grenade_index = (char)state->unknown0a;
	}
	unit->unknown241 = (char)state->unknown0c;
	unit->unknown148 = state->unknown10;
	unit->unknown180 = state->unknown40;
	unit->unknown15c = state->unknown34;
	unit->unknown150 = state->unknown28;
	unit->unknown14c = state->name;
	unit->unknown1a4 = state->unknown4c;
	unit->unknown1c8 = state->tail;
}

/* in mode 4: follows the unit's seat changes with requests: leaving the
   seat it last had (+0x2a0, +0x2a4) and, when it has no parent, going back
   to it (request 0x1c) */
// @retail 0xd0c10
void function_d0c10(long unit_index)
{
	if (g_4e6948->mode == 4)
	{
		s_unit *unit = UNIT_GET(unit_index);

		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			long last_parent_index = unit->unknown2a0;

			if (unit->parent_index != last_parent_index || unit->parent_seat_index != unit->unknown2a4)
			{
				if (unit_action_active(unit_index, 0x1f) && last_parent_index == NONE)
				{
					function_e69c0(unit_index, 0x1f);
				}
				if (!unit_action_active(unit_index, 0x1d) && !unit_action_active(unit_index, 0x1e) &&
					!unit_action_active(unit_index, 0x20))
				{
					function_e68c0(unit_index, 0x1e);
				}
			}
		}
		if (unit->parent_index == NONE && unit->unknown2a0 != NONE)
		{
			s_unit_request request;

			request.type = 0x1c;
			request.type1c.object_index = unit->unknown2a0;
			request.type1c.seat_index = unit->unknown2a4;
			request.type1c.unknowna = unit_action_active(unit_index, 0x1f) != false;
			request.type1c.unknownb = true;
			function_e6900(unit_index, &request);
		}
	}
}

/* whether the unit may ready the weapon in a state: always in a vehicle,
   never from a seat without bit 5, else by 0x10fcd0; never while +0x13c
   is set and the weapon has bit 29 at +0x12c */
// @retail 0xcd6a0
bool __stdcall function_cd6a0(long unit_index, long unknown, long weapon_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *local_67e06b = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
	long seat_state_name;
	bool seat_blocks;
	bool result;

	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat =
			&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];

		seat_state_name = seat->label;
		seat_blocks = !(TEST_FIELD_BIT((*(dword *)&seat->flags >> 5) & 1));
	}
	else
	{
		seat_state_name = 0x7000101;
		seat_blocks = false;
	}
	if (unknown == NONE || unknown == 0x7000101)
	{
		unknown = seat_state_name;
	}
	if ((1 << unit->type) & 2)
	{
		result = true;
	}
	else if (seat_blocks)
	{
		result = false;
	}
	else
	{
		byte available = function_10fcd0(unit_index, unknown, *(long *)(local_67e06b + 0x288),
			*(long *)(local_67e06b + 0x28c));

		result = *(bool *)&available;
	}
	if (unit->unknown13c != NONE && TEST_FIELD_BIT((*(dword *)(local_67e06b + 0x12c) >> 29) & 1))
	{
		result = false;
	}
	return result;
}

/* gives the unit a starting profile (the globals' +0xfc, 0x44 bytes each):
   resets it first when asked, then its two weapons, its two reals and
   its grenades */
// @retail 0xcce00
void function_cce00(long unit_index, short starting_profile_index, bool reset, bool flag)
{
	long const *reference = &unit_index;

	if (*reference != NONE && starting_profile_index != NONE)
	{
		byte *profile = *(byte **)((byte *)g_4e0350 + 0xfc) + starting_profile_index * 0x44;
		s_unit *unit = UNIT_GET(unit_index);

		if (reset)
		{
			function_ccff0(unit_index);
			unit->unknownf0 = 1.0f;
			unit->unknownec = 1.0f;
			*(word *)unit->grenade_counts = 0;
		}
		s_unit_starting_weapon *weapon = (s_unit_starting_weapon *)(profile + 0x28);
		for (long i = 2; i != 0; i--, weapon++)
		{
			if (weapon->tag_index != NONE)
			{
				long weapon_index = function_ccd60(weapon, unit_index, flag);

				if (weapon_index != NONE && !function_cd0c0(unit_index, weapon_index, 1))
				{
					function_b8540(weapon_index);
				}
			}
		}
		unit->unknownf0 -= *(real *)(profile + 0x24);
		unit->unknownec -= *(real *)(profile + 0x20);
		for (long j = 0; j < 2; j++)
		{
			unit->grenade_counts[j] += profile[0x40 + j];
		}
	}
}

/* whether the unit is free to act: not riding, performing none of the
   actions 0x1a, 0x1b, 0x16, 8, 0x12, 0, 1, 0xa and 0xb (0xe6fe0), and
   neither hand's weapon busy (0x100880); the hands are read through a
   copy of the object pool, which looks the unit up again after the calls */
// @retail 0xc85c0
bool function_c85c0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = true;
	s_record_pool *objects = g_4e0300;

	if (unit->parent_index != NONE || unit_action_active(unit_index, 0x1a) || unit_action_active(unit_index, 0x1b) ||
		unit_action_active(unit_index, 0x16) || unit_action_active(unit_index, 8) ||
		unit_action_active(unit_index, 0x12) || unit_action_active(unit_index, 0) ||
		unit_action_active(unit_index, 1) || unit_action_active(unit_index, 0xa) ||
		unit_action_active(unit_index, 0xb))
	{
		result = false;
	}
	if (result)
	{
		for (long hand = 0; hand < 2; hand++)
		{
			short index = (&((s_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_index)[hand];
			long weapon_index = NONE;

			if (index != NONE)
			{
				weapon_index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->weapon_object_indices[index];
			}
			if (weapon_index != NONE && function_100880(weapon_index, NONE))
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

/* a unit's scenario placement data (the part the unit reads) */
struct s_unit_placement
{
	real unknown00;
	byte flags;
};

/* places the unit from the scenario: its +0xec and flags, and, when the
   placement says so, starts it dead (animation, damage, no weapons or
   grenades) */
// @retail 0xc42e0
void __stdcall function_c42e0(long unit_index, void const *placement)
{
	s_unit_placement const *data = (s_unit_placement const *)placement;
	s_unit *unit = UNIT_GET(unit_index);

	if (data->unknown00 > 0.0f)
	{
		unit->unknownec = data->unknown00;
	}
	if (data->flags & 4)
	{
		unit->flags_134 |= 0x1000;
	}
	unit->object_flags |= 0x8000;
	if (data->flags & 1)
	{
		unit->flags_134 |= 0x40;
		function_c98a0(0, unit_index, 3, NONE);
		s_unit_animation *animation = UNIT_ANIMATION(UNIT_GET(unit_index));
		if (animation->unknown68 != NONE && animation->unknown00 != NONE && animation->unknown06 != NONE &&
			animation->name == 0xc000043)
		{
			function_10f930(unit_index, 0.1f, true);
		}
		unit->unknownec = 0.0f;
		unit->unknownf0 = 0.0f;
		function_d6800(unit_index, g_467420, false, false);
		function_d6a70(unit_index);
		function_ccff0(unit_index);
		function_ccd20(unit_index);
		*(word *)unit->grenade_counts = 0;
		function_caa60(unit_index, NONE, 0, true, false);
		function_bd020(unit_index);
	}
}

/* picks up a grenade: when the globals allow its type (+0x104, 0x2c bytes
   each) and the unit carries fewer than the type's maximum, counts it,
   tells the player code, and deletes it */
// @retail 0xccba0
bool __stdcall function_ccba0(long unit_index, long grenade_index)
{
	s_unit *grenade = UNIT_GET(grenade_index);
	byte *definition = UNIT_DEFINITION_GET(grenade);
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if (*(void **)((byte *)g_4e034c + 0x100))
	{
		short *maximum = (short *)(*(byte **)((byte *)g_4e034c + 0x104) + *(short *)(definition + 0x12e) * 0x2c);

		if (maximum && unit->grenade_counts[*(short *)(definition + 0x12e)] < *maximum)
		{
			if (unit->unknown13c != NONE)
			{
				function_1e9070(unit->unknown13c);
			}
			if (g_4e6948->mode != 4)
			{
				unit->grenade_counts[*(short *)(definition + 0x12e)]++;
				function_a7a30(unit_index, 0x400000);
				function_a8950(unit_index, grenade->definition_index);
				long controller = unit_get_player_index(unit_index) == NONE ? NONE :
					*(short *)((byte *)g_4e8c24->data + (unit_get_player_index(unit_index) & 0xffff) * 0x21c + 0x28);
				if (controller != NONE)
				{
					function_f8110(grenade_index);
				}
				function_b8540(grenade_index);
				result = true;
			}
		}
	}
	return result;
}

/* an iterator over the units (as 0xfa9a0's over the projectiles): the
   current one, then the object iterator */
struct s_unit_list_iterator
{
	s_unit *datum;
	s_type_f1af8e iterator;
};

/* finds a unit that is dying or down: performing action 0x16, 0x1a or
   0x1b (0xe6fe0), or in animation 0xc000043 or 0xd000042 without flag 2
   at +0x33e and bit 0 at its animation's +0x6c */
// @retail 0xcc170
bool __stdcall function_cc170(long *value)
{
	s_unit_list_iterator iterator;

	function_bae80(&iterator.iterator, 3, 1);
	while ((iterator.datum = (s_unit *)function_baeb0(&iterator.iterator)) != 0)
	{
		long unit_index = iterator.iterator.object_index;
		long name = unit_animation_name(unit_index);
		s_unit *object = iterator.datum;

		if (unit_action_active(unit_index, 0x16) || unit_action_active(unit_index, 0x1a) ||
			unit_action_active(unit_index, 0x1b))
		{
			*value = unit_index;
			return true;
		}
		if ((name == 0xc000043 || name == 0xd000042) && !TEST_FIELD_BIT((*(word const *)((byte *)object + object->unknown33e) >> 2) & 1) &&
			!(*((byte *)object + object->animation_offset + 0x6c) & 1))
		{
			*value = unit_index;
			return true;
		}
	}
	return false;
}

/* the next weapon slot from the given one in a direction whose weapon the
   unit may ready in the state (0xcd6a0), not its second hand's; prefers
   weapons with bit 3 at +0x12c, then (direction 0) the newest */
// @retail 0xcdeb0
short __stdcall function_cdeb0(long unit_index, long state_name, short slot, short direction)
{
	s_unit *unit = UNIT_GET(unit_index);
	short result = NONE;
	bool result_flag = false;
	long best = 0;
	slot = slot != NONE ? (slot + direction + 4) % 4 : 0;
	short i = slot;

	do
	{
		if (unit->weapon_object_indices[i] != NONE &&
			function_cd6a0(unit_index, state_name, unit->weapon_object_indices[i]) && i != unit->next_weapon_index)
		{
			long weapon_index = unit->weapon_object_indices[i];
			long time = unit->unknown228[i];
			bool flag = (*(dword *)(UNIT_DEFINITION_GET(UNIT_GET(weapon_index)) + 0x12c) >> 3) & 1;
			bool better;

			if (result == NONE)
			{
				better = true;
			}
			else if (result_flag)
			{
				better = false;
			}
			else if (flag)
			{
				better = true;
			}
			else if (direction == 0)
			{
				better = time > best;
			}
			else
			{
				better = false;
			}
			if (better)
			{
				result = i;
				best = time;
				result_flag = flag;
			}
		}
		i = direction < 0 ? (i + 3) % 4 : (i + 1) % 4;
	} while (i != slot);
	return result;
}

/* starts (state 1, its timer from 0xc5340, flag 3) or ends (state 2, ten
   seconds) the unit's state +0x2bc while its player is in state 1 at
   +0x88 (or the campaign flag allows it), with the globals' sounds */
// score 15 (was 15): ours keeps unit_index in edi and the player data pointer in esi, retail the
// reverse: unit_index reaches 0xc5890 in the register that function hands on to 0x189210, which
// takes the object in edi here and in esi in retail. BLOCKED-BY 0x189210. Tried: a named
// player-state condition 15; the start arm's tests inverted 15; a player index local 15; the
// stop arm first 60; the state byte read in the test 15.
// @retail 0xc5740
void function_c5740(long unit_index, bool start)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->unknown13c != NONE)
	{
		byte state = *((byte *)g_4e8c24->data + (unit->unknown13c & 0xffff) * 0x21c + 0x88);

		if (state == 1 || (g_4e6948->state == 1 && g_4f55dc[0]))
		{
			if (start)
			{
				if (unit->parent_seat_index == NONE && !unit->unknown2bc)
				{
					unit->unknown2bc = 1;
					unit->unknown2be = function_c5340();
					unit->flags_134 |= 8;
					unit->unknown2b8 = g_510c54->field_2_3 * 0.05f;
					function_c5890(unit_index, 0);
				}
				else
				{
					function_c5890(unit_index, 2);
				}
			}
			else if (unit->unknown2bc == 1)
			{
				unit->unknown2bc = 2;
				unit->unknown2be = (short)unit_round(g_510c54->field_2_3 * 10.0f);
				unit->flags_134 &= ~8;
				unit->unknown2b8 = g_510c54->field_2_3 * 0.1f;
				function_c5890(unit_index, 1);
			}
		}
	}
}

/* plays the sounds of a unit's impact: its weapon's (+0x58) when it holds
   a weapon that allows it (0x1012c0), else the globals' material sound
   (+0x154, 0xb4 bytes each) and the definition's +0xac */
// Matched (coordinator, 12-13): Gemini lane GD r63's held form, measured again by Claude lane 2 r229. The material
// parameter is c_type_47f957, the type 0x188180's seventh parameter and its callee 0x1883e0 already take, so both
// callers pass that type (one call line each in contributor 0xcf040, which still matches, and in 0xcf3d0). The
// weapon and its root are read through one local pointer to the object pool, and the weapon's and the damage
// definition's sound tags through named tag pointers read at both the NONE test and the call, as retail re-reads
// them. The function's earlier notes (about 60 rounds at 90 to 97) are dropped with the match.
// @retail 0xceee0
void __stdcall function_ceee0(long unit_index, long definition_index, c_type_47f957 material_index, point3f const *point,
	vector3f const *forward)
{
	s_unit *unit = UNIT_GET(unit_index);
	short index = unit->current_weapon_index;

	if (index != NONE)
	{
		long weapon_index = unit->weapon_object_indices[index];

		if (weapon_index != NONE && function_1012c0(weapon_index))
		{
			s_record_pool *objects = g_4e0300;
			s_object_definition const *weapon_tag =
				(s_object_definition const *)UNIT_DEFINITION_GET(((s_unit_header *)objects->data)[weapon_index & 0xffff].unit);

			if (weapon_tag->footstep_effects.tag_index != NONE)
			{
				byte *root = (byte *)((s_unit_header *)objects->data)[function_baf80(weapon_index) & 0xffff].unit;

				function_188180(weapon_tag->footstep_effects.tag_index, unit_index, 0xf, 0, material_index,
					point, forward, (long)(root + 0x70), (s_location const *)(root + 0x28), 1.0f);
			}
			return;
		}
	}
	long tag_index = *(long *)(global_material_get(material_index.m_index) + 0x64);
	if (tag_index != NONE)
	{
		function_189060(unit_index, NONE, g_468788, g_4687a8, 1.0f, tag_index);
	}
	if (definition_index != NONE)
	{
		byte const *damage_tag = g_4e3b44[definition_index & 0xffff].bytes;

		if (*(long *)(damage_tag + 0xac) != NONE)
		{
			function_189060(unit_index, NONE, g_468788, g_4687a8, 1.0f, *(long *)(damage_tag + 0xac));
		}
	}
}

/* forgets an object everywhere the unit refers to it: +0x248, +0x24c, its
   weapon slots (and hands), +0x238, the seat it last had and its
   animation state's targets */
// @retail 0xced30
void __stdcall function_ced30(long unit_index, long object_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->unknown248 == object_index)
	{
		unit->unknown248 = NONE;
	}
	if (unit->unknown24c == object_index)
	{
		unit->unknown24c = NONE;
	}
	long *slot;
	long i;

	for (i = 0, slot = unit->weapon_object_indices; i < 4; i++, slot++)
	{
		if (*slot == object_index)
		{
			if (i == unit->current_weapon_index)
			{
				unit->current_weapon_index = NONE;
			}
			if (i == unit->next_weapon_index)
			{
				unit->next_weapon_index = NONE;
			}
			function_cea70((short)i, NONE, 4, unit_index);
		}
	}
	if (unit->current_weapon_index == NONE)
	{
		unit->unknown216 = (char)function_cdeb0(unit_index, NONE, NONE, 0);
	}
	if (unit->unknown238 == object_index)
	{
		unit->unknown238 = NONE;
	}
	if (unit->unknown2a0 == object_index)
	{
		unit->unknown2a0 = NONE;
		unit->unknown2a4 = NONE;
	}
	s_unit *again = UNIT_GET(unit_index);
	byte *state = (byte *)again + again->unknown346;
	if (*(long *)(state + 0x10) == object_index)
	{
		*(long *)(state + 0x10) = NONE;
		*(short *)(state + 0x14) = NONE;
	}
	if (*(long *)(state + 0x18) == object_index)
	{
		*(long *)(state + 0x18) = NONE;
	}
}

/* the request a weapon event sends the unit holding the weapon (and the
   unit +0x24c names): by the event type, for its first or second hand */
// @retail 0xc9d00
void __stdcall function_c9d00(long unit_index, long weapon_index, long type)
{
	if (type)
	{
		s_record_pool *objects = g_4e0300;
		short index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->current_weapon_index;
		long current_weapon_index = NONE;

		if (index != NONE)
		{
			current_weapon_index = ((s_unit_header *)objects->data)[unit_index & 0xffff].unit->weapon_object_indices[index];
		}
		bool first = weapon_index == current_weapon_index;
		bool second = weapon_index == function_cbd50(unit_index, UNIT_GET(unit_index)->next_weapon_index);
		long action;

		if (first)
		{
			switch (type)
			{
			case 3:
				action = 4;
				break;
			case 4:
				action = 5;
				break;
			case 1:
				action = 2;
				break;
			case 2:
				action = 3;
				break;
			case 7:
				action = 6;
				break;
			case 8:
				action = 7;
				break;
			default:
				return;
			}
		}
		else if (second)
		{
			switch (type)
			{
			case 3:
				action = 0xe;
				break;
			case 4:
				action = 0xf;
				break;
			case 1:
				action = 0xc;
				break;
			case 2:
				action = 0xd;
				break;
			case 7:
				action = 0x10;
				break;
			case 8:
				action = 0x11;
				break;
			default:
				return;
			}
		}
		else
		{
			return;
		}
		function_e68c0(unit_index, action);
		s_unit *unit = UNIT_GET(unit_index);
		if (unit->unknown24c != NONE)
		{
			function_e68c0(unit->unknown24c, action);
		}
	}
}

/* evens out two motions: the one that would finish first gives up part of
   its acceleration so both end together (or stops when its speed would
   vanish) */
// @retail 0xc75d0
void function_c75d0(s_unit_motion *a, s_unit_motion *b, real scale)
{
	if (!a->done && !b->done)
	{
		real total_a = a->s_type_8c87de + a->coast_time + a->field_10_4;
		real total_b = b->s_type_8c87de + b->coast_time + b->field_10_4;
		real difference;
		s_unit_motion *motion;

		if (a->field_10_4 > 0.0f && total_b > total_a)
		{
			difference = total_b - total_a;
			motion = a;
		}
		else if (b->field_10_4 > 0.0f && total_a > total_b)
		{
			motion = b;
			difference = total_a - total_b;
		}
		else
		{
			return;
		}
		if (motion)
		{
			real x = (difference + motion->coast_time) * scale;
			real speed = (real)fabs(motion->field_10_4 * motion->acceleration + motion->velocity);
			real step = ((real)sqrt(x * x - (0.0f - speed * difference) * scale * 4.0f) - x) / (scale + scale);
			real limit = motion->field_10_4 > motion->s_type_8c87de ? motion->s_type_8c87de :
				motion->field_10_4;

			if (step > limit)
			{
				step = motion->field_10_4 > motion->s_type_8c87de ? motion->s_type_8c87de :
					motion->field_10_4;
			}
			if (step > 0.0f)
			{
				real velocity = (motion->field_10_4 - step) * motion->acceleration + motion->velocity;

				if (0.0001f > (real)fabs(velocity))
				{
					motion->done = true;
					motion->field_10_4 = 0.0f;
					motion->s_type_8c87de = 0.0f;
					motion->coast_time = 0.0f;
					return;
				}
				motion->field_10_4 -= step;
				motion->s_type_8c87de -= step;
				motion->coast_time = ((motion->acceleration * step + velocity * 2.0f) * step) / velocity;
			}
		}
	}
}

/* moves the unit's two fades toward their targets each tick: +0x2b0 by
   +0x2b8 per second up to 1 while flag 3 is set (set here when its team
   +0x138 is not at peace with the campaign's team 16), else down to 0;
   +0x2b4 by a third per second by flag 4 */
// @retail 0xc6810
void function_c6810(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool clamped = false;

	if (unit->actor_index != NONE && g_4e6948->state == 1 && g_4f55dc[2] && team_is_enemy(1, unit->unknown138))
	{
		unit->flags_134 |= 8;
	}
	if (TEST_FIELD_BIT((unit->flags_134 >> 3) & 1))
	{
		unit->unknown2b0 += unit->unknown2b8 * g_510c54->rate;
		if (unit->unknown2b0 > 1.0f)
		{
			unit->unknown2b0 = 1.0f;
			clamped = true;
		}
	}
	else
	{
		unit->unknown2b0 -= unit->unknown2b8 * g_510c54->rate;
		if (0.0f > unit->unknown2b0)
		{
			unit->unknown2b0 = 0.0f;
			clamped = true;
		}
	}
	if (clamped)
	{
		s_unit *current = UNIT_GET(unit_index);

		if (current->unknown0d4 != NONE)
		{
			function_b58c0(current->unknown0d4, 0x800000);
		}
	}
	if (TEST_FIELD_BIT((unit->flags_134 >> 4) & 1))
	{
		unit->unknown2b4 += g_510c54->rate * 0.33333334f;
		if (unit->unknown2b4 > 1.0f)
		{
			unit->unknown2b4 = 1.0f;
		}
	}
	else
	{
		unit->unknown2b4 -= g_510c54->rate * 0.33333334f;
		if (0.0f > unit->unknown2b4)
		{
			unit->unknown2b4 = 0.0f;
		}
	}
}

/* drops a weapon of the unit: from its first hand by request 9, from its
   second hand by request 0x13 (both through 0xe6900), else from its slot
   (0xce920); retail has 0xe6900 expanded in the first branch only, so that
   branch is written out and inline_depth(0) keeps the second a call */
#pragma inline_depth(0)
// MATCH (was 150, 60). The request-9 branch is written out (0xe6900 expanded there only) and the player's
// controller is read twice through one player pointer: retail does not fold the +0x28 into the address, which a
// single read (60) or a pointer to the field (60, 30) does. Tried: both branches calling 0xe6900 179; a noinline
// declaration of 0xe6900 150 (not honoured); the call sites reordered 179; a shared request local 179; the
// requester unit and its player index re-read 60.
// @coldspear (#104, 2026-10-30): reading the request definition g_4677c8[9] through a volatile pointer gives 26,
// not kept: retail re-reads the definition there.
// @retail 0xce520
void function_ce520(long unit_index, long weapon_index, bool flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	long slot = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (unit->weapon_object_indices[i] == weapon_index)
		{
			slot = i;
			break;
		}
	}
	if (slot == unit->current_weapon_index)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 9;
		request.type17.unknown4 = !flag;
		s_unit_request_definition *definition = g_4677c8[9];

		function_b7360(unit_index);
		bool result = definition->perform(unit_index, &request);
		if (unit_index != NONE)
		{
			s_unit *requester = UNIT_GET(unit_index);

			if (requester->unknown13c != NONE)
			{
				byte *player = (byte *)g_4e8c24->data + (requester->unknown13c & 0xffff) * 0x21c;

				/* two reads of the controller: retail keeps the player pointer and loads +0x28 from it */
				if (*(short *)(player + 0x28) != NONE)
				{
					function_1e6980((s_time_entry *)((byte *)g_51e9c0 + *(short *)(player + 0x28) * 0x1b0 + 0x150),
						(short)request.type, result);
				}
			}
		}
	}
	else if (slot == unit->next_weapon_index)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x13;
		request.type17.unknown4 = !flag;
		function_e6900(unit_index, &request);
	}
	else
	{
		function_ce920(unit_index, slot, 0, flag);
	}
}

#pragma inline_depth()

/* where the unit's camera sits and its camera data: its seat's marker on
   the parent (when the parent has it), else the unit itself */
// MiniMax E (11-16): no new form, no lower score (91): the seat index's multiply is still scheduled before the parent lookup, the seats array still comes back in ecx where retail uses esi, and the camera data is still read at [ebp+0x24] where retail advances the base once.
// MiniMax E (11-15): no new form, no lower score (91): the seat camera copy still folds +0x24 into each of the five member reads where retail advances the seat pointer once, and the seat index's multiply is still scheduled before the parent lookup.
// score 91 (was 91): left are the seat index multiply scheduled before the parent lookup, the seats array in ecx
// (retail esi), the unit spill read after the matrix copy and the camera copies at [ebp+0x24]/[ebp+0xf0] where
// retail advances the base once (`add ebp, 0x24`, `add ebp, 0xf0`: the 6 bytes, as a record copy expands); a
// record copy here hoists the camera parameter into ebp at entry and spills the seat. Earlier rounds below.
// MiniMax G (11-13): no new form tried this round, no lower score (91): the seat index's multiply
// is scheduled before the parent lookup, the seats array comes back in ecx where retail uses esi,
// the unit spill is read after the matrix copy, and the camera data is read at [ebp+0x24] where
// retail copies the base up by 0x24.
// MiniMax H (11-13): no new form, no lower score (91): the seat index's multiply is still scheduled before the parent
// lookup, the seats array still comes back in ecx where retail uses esi, the unit spill is still read after the matrix copy
// and the camera data is still read at [ebp+0x24] where retail copies the seat base up by 0x24; this round a named parent
// definition (91, and the seat macro's 0x1cc follows the pointer's type, so the offset it adds changed) and a seat pointer
// advanced by 0x24 (91, the compiler folds the offset back into the accesses) were both measured and restored; the
// permuter over this body tried 54 rewrites in its window and none of them lowered its 86 differing instructions.
// MiniMax G (11-11): no new form, no lower score (113); retail keeps the false result as a stack byte and loads the camera
// argument only inside each branch with the seat in ebp, while this build folds the result to xor al,al, hoists the camera into
// ebp at entry and spills the seat; every form that names the camera twice keeps the camera in ebp.
// MiniMax G (11-11): later in the same round, still no lower score (113); the one-return forms (the result set on both
// paths with a single return at the end) score 116 to 131 depending on where the result byte is written, and a second
// view of the unit pointer (the seat read through it) scores 113 like the standing body, so the camera's home and the
// seat's home still cannot both match.
// MiniMax B (11-12): no new form, no lower score (113): a second view of the unit pointer for the parent lookup (the idiom that matches 0x13992a) reproduces retail's parent split (the compare in memory and the reload) and puts the seat in ebp, but the frame then loses four bytes (0x74 against retail's 0x78, the seat needs no spill) and scores 117; the single-return form that keeps retail's result byte promotes the camera into ebp instead of the seat (125 alone, 127 with the second view).
// MiniMax B (11-12): score 91 (was 113): copying the camera data field by field instead of one struct assignment keeps the camera argument out of ebp (the struct assignment takes its address, so the pointer is hoisted into ebp at entry), and with the parent index read at the test and at the call the parent test compares in memory and the parent reloads into ebx as retail does; the frame is retail's 0x78 and the result is retail's stack byte. Left: the seat's index multiply is scheduled before the parent lookup, the seats array is in ecx rather than esi, the unit spill is read after the matrix copy, and the camera data is read at [ebp+0x24] rather than the base being copied up by 0x24.
// Earlier at 91 (was 113; earlier 116): copying the camera data field by field (five float assignments) instead of one
// struct assignment keeps the camera argument off ebp - the struct assignment takes its address, so the pointer is
// hoisted into a callee-saved register at entry - and reading the parent index at the test and at the call (no local)
// makes the parent test compare in memory and the parent reload into ebx as retail does. The frame is retail's 0x78 and
// the result is retail's stack byte. Left: the seat's index multiply is scheduled before the parent lookup instead of
// after it, the seats array comes back in ecx instead of esi, the unit spill is read after the matrix copy instead of
// before it, and the camera data is read at [ebp+0x24] instead of the base being copied up by 0x24.
// Earlier at 113: false folded to xor al,al, camera held in ebp and seat spilled; block order agreed.
// Tried (all 113 or worse): result passed as the flag argument of 0xb8d30 (113), result set true on both paths
// with one return (125), volatile result (121), marker declared at the top (113), camera through a local (113).
// Round 5 of #1049: no logic difference in a fresh walk. The single-return form (`result = true;` after each copy,
// `return result;`) is what gives retail's stack byte (`mov [esp+0x13],0` at entry, `mov al,[esp+0x13]` on the
// failed-marker path) and the three-epilogue layout, but it scores 125 because the camera pointer still takes EBP at
// entry (retail leaves it on its stack slot and loads it into EAX for each copy, so the seat stays in EBP and only
// the unit and result spill) and the seat spills an extra slot (frame 0x7c versus 0x78). Also tried with that form:
// `result = true` before the copy 126; one `byte *source` for the seat and the definition 125; memcpy for the camera
// copy 125. 66 callers; none was changed. Unfixed: nothing found that lowers the camera's register priority.
// Round 144 (m3 lane 7): single-return form 125 again; with a `short seat_index` local 125; `unit->parent_index` read at
// the call 127. One copy after the if/else from a function-scope `camera_data` pointer (`if (result) *camera =
// *camera_data;`) 152 (342 bytes) gives retail's registers (camera read at the copy, seat or definition in EBP, the result
// a stack byte) but no second copy of the tail; NULL-initialised pointer tested 148; memcpy 152; `return true` inside 170;
// early failure return 174; two copies from the shared pointer 130 (the camera is hoisted whenever it is named twice).
// M3 lane 2 r72 (fast; masked = registers/slots-masked aligned count, base 32): `unit->parent_index` read at the seat
// lookup and the call (no parent local) 117 (masked 30); that with the single-return form 127 at 403 bytes, masked 18
// (the parent test reads memory and the parent loads into EBX as retail; only the camera/seat swap for EBP is left).
// On that form: result declared first 126; marker declared at the top or first in the block 127 (same code); one
// function-scope `byte *source` for the seat and the definition 127; a named parent unit, parent definition or seat
// array 127 each; the test inverted with the plain arm first 127; the copies through a two-use inline copy helper
// (forceinline or inline) 127; the camera's address taken (`(void)&camera`, or both copies through a const reference
// to it) 127, all the same code: the camera keeps EBP in every form that names it twice.
// MiniMax A (11-11), NOT kept (coordinator 11-11): 113 -> 78 with the camera parameter and the result made volatile; volatile is reverted, body at 113.
// Typed seats/acceleration fields 113; marker-result producer 115; CRT matrix transfer 113;
// shared axis setters 112 (NOT kept: gain one); CRT camera/axis transfers 113/113;
// plain axis traversals 128; sole-return failure jump with shared camera transfer 152.
// NOT kept: subthreshold setter gain and tied or larger differences; original control and copies restored.
// MiniMax A (11-12): no new form, no lower score (113): retail compares the parent index in memory and reloads it into ebx
// where ours keeps it in ecx, and the camera copy still takes ours's register home instead of retail's ebp.
// P434: current entry has native parent reload, camera residency and frame 0x78; first +0x41 is
// the arm span, then signed seat-index scheduling and copy/base registers. Complete camera record
// assignment 132; actual acceleration fields, camera/acceleration record references, seat lifetime,
// parent-marker name, actual-source lifetime and separate seat indexing all 91. NOT kept: ties or
// regressions; original body restored. Current copy tails remain six bytes longer than retail.
// Uniformly readonly tag receivers 91. Required parent seat-table access through the existing
// unit.seats.address field 91 in fast/plain checks, retained with no code-size or score change.
// P456: native 0x78 frame and parent reload retained. Direct owner camera reads 91; existing vector
// setter/complete vector prefix 106/111; plain five-component ordinal/cursors 91/91; result after
// scale 91; byte result 85 at native 396 bytes (NOT kept: gain six below eight); marker before seat on
// scalar-copy graph 91. Original copies/result restored; seat scheduling and native copy-base
// advancement remain.
// MiniMax A (11-14): no new form, no lower score (91): the seat camera copy still folds +0x24 into
// each of the five member reads where retail advances the seat pointer once and copies the five
// dwords from it; copying the whole five-field camera record (with and without the const cast)
// grows the frame to 0x7c and scores 142, so it is not kept.
// m3 lane 12 r122 (fast): the seat as `UNIT_SEATS(...) + unit->parent_seat_index` 91 (same code); a byte result
// with both success arms returning true directly 109 (result folded, frame 0x74); the record copies through
// `s_unit_camera_data *const *camera_ref = &camera` 127 (the read through the address is still hoisted into
// ebp); memcpy record copies 132; record copies straight from the seat and the definition field (no source
// locals) 127. Re-measured: record copies from the source locals 132; the byte result 85 (396 bytes, but one
// merged setne tail where retail has three epilogues).
// MiniMax S (11-14): no new form, no lower score (91): the seat camera copy still folds +0x24 into each of the five member reads where retail advances the seat pointer once and copies the five dwords from it.
// P543: Standard forward/backward/trivial camera copies 169/166/169; camera
// memmove 136; standard forward/backward marker matrix 111/127; both axes
// forward/backward 84/83 at native 396 bytes. NOT kept: 84 gains only seven;
// 83 emits two out-of-line transfers absent from retail, whose axes copy
// is inline scalar moves. Original camera/matrix/axis publications restored.
// MiniMax D (11-15): no new form, no lower score (91): the seat camera copy still folds +0x24 into each of the five member reads where retail advances the seat pointer once, and the seat index is scaled before the definition lookup where retail scales it after.
// MiniMax C (11-16): no new form, no lower score (91): retail takes the seat index's sign extension and its stride multiply after the
// MiniMax C (11-16): tag's triple and keeps the seat list in esi where this build keeps it in ecx, so the definition lookup and the seat
// MiniMax C (11-16): lookup are scheduled differently; a permutation run this round reached 85 in its own reduced image with forms the
// MiniMax C (11-16): rules reject, so nothing was kept.
// MiniMax R (11-17): no new form, no lower score (91): retail takes the seat index's sign extension and its stride multiply after the tag's triple and keeps the seat list in esi where this build keeps it in ecx, so the definition lookup and the seat lookup are scheduled differently.
// m3 lane 4 r208 (fast, all restored; still 91): the record assignment in both arms 132 (408 bytes; re-measured for its
// listing: it gives retail's seat schedule, the seats in ESI and retail's registers in the no-seat arm's forward/up
// copies, and only the camera is wrong: it is loaded into EBP at entry and the seat spills, frame 0x7c; retail loads
// the camera into EAX after each 0xb9dd0 call and forms the source with `add ebp, 0x24` / `add ebp, 0xf0`); the record
// assignment in the seat arm only 143 (421 bytes; the camera still takes EBP and the matrix then loses EDI); the
// marker failure as an early `return result` or `return false` with the field copies 109 each at retail's 396 bytes
// (the result folds to `xor al, al`, frame 0x74) and with the record assignment 170 each (338 bytes); one copy after the
// if/else from a function-scope source pointer, as a record assignment or as five fields, 152 each (345 bytes, no
// second copy of the tail); the record typed as a vector and two reals (the tag header's layout) with a vector
// assignment and two scalar copies per arm 111 (402 bytes: the unit takes EBP and the seat spills). The camera is
// enregistered whenever an arm names it once (the record assignment) and stays in its argument slot when an arm
// names it five times (a per-arm copy in EAX); no natural form found that has both the record assignment and the
// per-arm load. The copies through a file-local inline record-copy helper holding the five field assignments, `inline`
// or forced, with or without the source locals, 91 each (same code as the body: the offsets still fold).
// MiniMax S (11-17): no new form, no lower score (91): retail takes the seat index's sign extension and its stride multiply after the tag's triple and keeps the seat list in esi where this build keeps it in ecx, so the definition lookup and the seat lookup are scheduled differently; the seat camera copy still folds +0x24 into each of the five member reads where retail advances the seat pointer once.
// Round 562: seat index after parent tag lookup 91; masked parent with delayed seat index 102; shared
// header with delayed seat index 91; conditional seat index 91; parent index shared by lookup and marker
// 102; masked parent getter 102; shared parent object getter 102; masked parent with shared index 102;
// separate parent-test receiver with masked getter 91.
// NOT kept: The 400-byte forms delay scaling but replace the native memory test and parent reload. The
// separate test receiver reproduces the opening 91-point comparison.
// DH391: Typed seat marker, typed acceleration source, both, named and direct
// acceleration copies 91/91/91/91/91; typed full-record assignment 132, aggregate
// snapshot 250, typed sources with byte result 85 (396 bytes). NOT kept: best gains
// six and merges the retail's three epilogues.
// Shared matrix position 110; both axes by fields, ordinals or cursors
// 105/105/105; rotation subrecord 91; axis value copies 163. Shared
// position with fields or rotation subrecord 112/110. NOT kept: sharing
// position reaches 396 bytes but grows the frame and changes the caller,
// and the other forms leave the seat-stride and camera-base differences.
// Seat stride still precedes the parent lookup and the scalar camera copies still fold in the source
// offsets. Separate table and signed ordinal used at each seated read 140; seat reference 91;
// position pointer before matrix copy 91; unit receiver before matrix copy 91; complete unattached
// record only 84; both record copies through destination references 132; success before camera stores
// on the scalar-copy body 91; unattached arm first on the scalar-copy body 91. NOT kept: the 84 form
// reaches 396 bytes and gains seven, with the seated copy and early stride still different.
// Matched in a full build with stand-in SDK headers (was 91): both camera copies are record assignments straight from
// the member, with no source local, and the seat label is read into a local before the marker call. With the two
// record copies alone this scores 127: the label local is what lets the seat keep ebp and the camera be loaded in
// each arm, as retail does.
// @retail 0xd1080
bool function_d1080(long unit_index, transform4x3f *matrix, s_unit_camera_data *camera)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	matrix->scale = 1.0f;
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat =
			&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];
		s_object_marker marker;
		long label = *(long *)((byte *)seat + 8);

		if (function_b8d30(unit->parent_index, label, &marker, 1, false))
		{
			*matrix = marker.matrix;
			function_b9dd0(unit->parent_index, &matrix->position);
			*camera = *(s_unit_camera_data const *)((byte *)seat + 0x24);
			result = true;
		}
	}
	else
	{
		s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
		function_b9dd0(unit_index, &matrix->position);
		matrix->forward = unit->forward;
		matrix->up = unit->up;
		*camera = *(s_unit_camera_data const *)&definition->unit.acceleration;
		result = true;
	}
	return result;
}

/* the state of a unit's weapon use: 6 or 5 for the flags when asked, 7
   past the definition's limit at +0x114, else 3; otherwise 0xc96b0's
   range (2 when forced, at most 1 when held), clamped to 1 for players */
// @retail 0xc9770
long __stdcall function_c9770(long unit_index, bool flag, bool a, bool b, bool held, bool force, real c, real d)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	long result = 0;
	long range = 0;

	if (flag)
	{
		if (a)
		{
			result = 6;
		}
		else if (b)
		{
			result = 5;
		}
		else if (*(real *)(definition + 0x114) > 0.0f && unit->unknownf8 + d > *(real *)(definition + 0x114))
		{
			result = 7;
		}
		else
		{
			result = 3;
		}
	}
	else if (!TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2))
	{
		function_c96b0(unit_index, &range, c, d);
		if (force)
		{
			result = 2;
		}
		else if (held && range > 1)
		{
			result = 1;
		}
		else
		{
			result = range;
		}
		if (TEST_FIELD_BIT((unit->flags_134 >> 5) & 1) || (g_4e6948->state == 1 && g_4f55dc[7]) ||
			unit->unknown13c != NONE)
		{
			if (result > 1)
			{
				result = 1;
			}
		}
	}
	return result;
}

/* whether the object's root, simulated by Havok and not keyframed, has
   something in the way (0x168f40 from its main rigid body's position) */
// score 12 (was 12): the root index sits in EDI and the rigid body's element offset in EBP, retail the other way round.
// MiniMax G (11-13): no lower score (12): the body is retail's length and the only difference is the pair of saved
// registers - the root index sits in edi here and in ebp in retail, with the rigid body's byte offset in the other.
// This round tried six more forms (the result local first, the NONE constant written as -1, a while loop for the root
// walk, the byte offset in a local, the root read first and the result local last) and all of them score 12, so the
// choice between the two registers does not follow from the source.
// The sixteen-bit rigid-body index reaches retail's saved registers and its address order (mov ecx, dword ptr [edx +
// edi + 0x40]) but the NONE test then narrows to sixteen bits (cmp ax, 0xffff) where retail sign-extends (movsx eax,
// ax; cmp eax, -1), while the wide index keeps the thirty-two-bit test and swaps the registers again; a permuter run
// (736 tries, 612 s) found only a one-use local for the pool data and a redundant test, which are not kept.
// MiniMax H (11-12): no new form, no lower score (12): the root index still sits in edi where retail keeps it in ebp and the rigid body's byte offset in the other register; the short root index that gives retail's registers tests at 16 bits before extending.
// MiniMax H (11-11): no new form, no lower score (12): the body is retail's length and the only difference is the
// pair of saved registers: the root index sits in edi here and in ebp in retail, and the rigid body's byte offset
// takes the other; the rigid body pointer kept in a local scores 52 and the same call kept in a local scores 12.
// MiniMax S (11-11): no new form, no lower score (12): the body is retail's length and the only difference is the
// pair that tests the rigid-body index against -1, which sits at +0xe in ours and in retail's own registers, while
// the root index and the NONE constant are kept in EBP where retail puts them in EDI; the sixteen-bit form of the
// root index gives retail's registers but tests at 16 bits before extending, so the two cannot be had together.
// MiniMax I (11-11): no new form, no lower score (12); the root index and the NONE constant sit in EBP
// where retail puts them in EDI and keeps the byte offset there, and the short root index that would give
// retail's registers breaks the sixteen-bit semantics of the index.
// MiniMax G (11-12): no new form tried this round, no lower score (12): the root index and the rigid-body offset
// are still in the opposite registers from retail, and the short index that would swap them changes the width test.
// Earlier (12, was 12): root and rigid-body offset saved registers differ (a short index gives
// score 12 (was 12): root and rigid-body offset saved registers differ (a short index gives
// retail's registers but tests at 16 bits before extending: 3 aligned differences, 293 bytes);
// entry result 89; native short body index 12 at 293 bytes; root cursor/seed 110/96;
// parent while, existing keyframe method and point first 12; point value copy 46;
// 0xbaf80 call for the root 121 at 258 bytes (our link keeps the call); one combined
// index/fixed/keyframed test 12; root getter before the header 12; point read x, y, z 22.
// This round: a short root index 62 and an unsigned short one 77 (the saved registers do not
// change); int, unsigned int and unsigned long roots 12; a short rigid-body index 12 at 293
// bytes and an unsigned short one 13; a short loop variable 83 and an unsigned short one 18;
// the root loop over the root itself 22; the loop variable outside the `for` 12; the root index
// in a nested block 12; the rigid-body index declared before the root index 12.
// MiniMax R (10-31): no new form, no lower score.
// Round 94: the existing root helper inlined by dropping its noinline declaration 12, with an inline
// definition 12; a typed header view 18; root and body-index role renames 12/12; root and component
// predeclarations 12/12; a guarded do/while root traversal 12; a short body result copied to a
// widened body index 12. Original body and helper declaration restored.
// MiniMax R (11-11): no new form tried this round, no lower score (12): the body is retail's length and the first difference is at +0xe, in the pair that tests the rigid-body index against -1; every form that changes that test also changes which registers the whole function keeps, so the EBP against EDI choice and the test cannot be made separately.
// Round 430: direct query result 31; absent-body exit 102; typed fixed
// field 12; separate body tests 12; root getter after the header 12;
// branch result initialization 104; fixed-body exit 99; typed header
// with the salt at four 12. All executable forms restored.
// MiniMax B (11-13): no new form, no lower score (12): the body is retail's length and the only difference left is the
// pair of saved registers - the root index sits in edi here and in ebp in retail, and the rigid body's byte offset takes
// the other; the sixteen-bit root index that gives retail's registers changes the width of the NONE test, so the two
// cannot be had together.
// P455: Captured/direct point aggregate 12/22; captured/direct shared setter
// 12/12; standard point copy 46; entry point storage 12; setter result as
// query input 12; post-root point storage 12. NOT kept: no match; wide
// body comparison and original body restored; root/body saved-register pair remains.
// M3 lane 11 r97 (fast; control 12): cause narrowed. The pair is a ranking of two saved-register values: the root
// index (two definitions, one inside the walk) ranks above the rigid-body element offset here and below it in retail.
// Diagnostics that give retail's pair (root EBP, offset EDI), all with other code changes: root left uninitialised 87
// (298 bytes); a third element read after the query call 36 (305 bytes); the keyframed test ahead of the fixed test 48
// (293 bytes, the index itself kept across the call); two extra early tests with their own loads 91, three 101; two
// float tests before the query call 62; no loop, one conditional definition 102. Same pair as main (EDI/EBP): x through
// a third lookup 38; short root 62; one extra early test 74 or 81; two more tests on the loaded flags byte 85; one, two,
// six extra early stores 83/94/119; 1 to 8 unused locals 12 each (not a symbol-count phase). Natural forms: the masked
// root in a named local 12; header flags byte in a named local 25 (294 bytes); component index assigned in the test 12;
// typed `rigid_bodies[i].rigid_body->m_fixed` / `->m_motion` with or without `.data` 12/12; a named element offset
// (index * sizeof element) 12; a reference to the array 12; an element reference for the first read only 12; a named
// reference to the element for both reads 21 at 292 bytes (retail's pair, first difference +0x52, but the element
// address is kept across the keyframed call where retail keeps the offset and reloads the array); the loop's parent
// through unit_at_masked_index 12; the header through object_header_get 12; both 12; a local forceinline copy of the
// walk 12. Splitting the root from the walk: a walk-local current index with the root assigned once after it, as a
// while with a parent local 113, a guarded do/while 91, a guarded for 91 (retail's pair, but the walk's index takes EDX,
// the pool pointer ESI and a `mov ebp, edx` follows the loop); a walk-local last index under no guard 12 (folds away);
// the root's NONE in an else arm 95 / 86 (retail's pair, `or ebp, -1` after the loop). Permuter (fast, anneal, 600 s,
// 71 tries): best 12.
// M3 lane 7 r162 (fast, 12 throughout): the Havok part as a forceinline helper taking the root and the object index
// (diagnostic: the root as an inlinee parameter) 12, same pair; the component index read once into a named local for the
// test and the lookup 87 (293 bytes); one combined index/m_fixed/keyframed test with the keyframed method called on the
// component (0x1c4b00's form) 12; `bool result;` declared first and set false where it was 12; the query result as a
// conditional expression 27.
// Round 246 (m3 lane 3, fast, 12 throughout unless noted): the rigid-body index as a dword 12; the walk reading the parent
// into a named local before the root assignment 12; `bool result = false;` between the walk and the header 12; the walk
// over the parameter itself with the call given a copy of the original index 26 (the function then loses `ret 4`); the
// position as a const point reference 12.
// Round 130 (m3 lane 12, fast, 12 throughout; same pair): the rigid-body index declared ahead of the component and
// assigned after it 12; the walk as a while whose parent read goes through the root (`UNIT_GET(root_index)`) 12;
// `register` on the root 12; the unit pool in a local read by both the walk and the header 12; the walk's index as a
// `dword` 12; re-measured (listed): the component index assigned in the test 12. Diagnostic: the fixed test and the
// position read (translation through real_point3d_set) as two forceinline helpers taking the index and component 36
// (303 bytes), same pair.
// Round 100 (m3 lane 13, fast, 12 throughout unless noted): the translation read through an `hkVector4 const &` of the
// typed motion transform and real_point3d_set with its (0), (1), (2) reads 36 (303 bytes: the typed transform sits at
// +0xb0, not +0x70; otherwise the same code and the same pair); 0xe1a80's Havok idiom together (typed m_fixed, the member
// keyframed call, `m_motion + 0x70` through real_point3d_set) 12; the walk and the header through one pool local 87; the
// header's own tests and the root's tests as two nested ifs with the result declared first 89 (284 bytes); the walk
// reading the parent into a local before recording the root 12; re-measured: the parent read through the root 12.
// Matched in a full build with stand-in SDK headers (was 12): result is set to false again at the top of the rigid
// body arm, before the two component tests.
// @retail 0xcc460
bool __stdcall function_cc460(long object_index)
{
	long root_index = NONE;

	for (long index = object_index; index != NONE; index = UNIT_GET(index)->parent_index)
	{
		root_index = index;
	}
	byte *header = (byte *)g_4e0300->data + (root_index & 0xffff) * 0xc;
	s_unit *root = ((s_unit_header *)header)->unit;
	bool result = false;

	if (*(short *)(header + 4) != NONE && (header[2] & 1) && (header[2] & 0x40) &&
		TEST_FIELD_BIT((root->unknownc0 >> 6) & 1) && root->unknownb4 != NONE)
	{
		s_havok_component *component = havok_component_get(root->unknownb4);
		long rigid_body_index = function_0b67a0((s_small_index const *)component);

		if (rigid_body_index != NONE)
		{
			result = false;
			if (!((byte *)havok_component_rigid_body_get(rigid_body_index, component))[0x40] &&
				!havok_component_rigid_body_keyframed(rigid_body_index, component))
			{
				point3f const *position =
					(point3f const *)(*(byte **)((byte *)havok_component_rigid_body_get(rigid_body_index, component) + 0x3c) + 0x70);
				real z = position->z;
				real x = position->x;
				real y = position->y;
				point3f point;

				point.x = x;
				point.y = y;
				point.z = z;
				if (function_168f40(0x14800005, (s_vehicle_ray const *)&point, root_index, object_index))
				{
					result = true;
				}
			}
		}
	}
	return result;
}

/* the unit's team (+0x138): its player's, else its actor's, else for a
   vehicle the team its riders share (riders in seats with bit 11 count
   apart; any disagreement leaves it NONE) */
// @retail 0xc6990
void function_c6990(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2))
	{
		return;
	}
	if (unit->unknown13c != NONE)
	{
		unit->unknown138 = *((char *)g_4e8c24->data + (unit->unknown13c & 0xffff) * 0x21c + 0xc0);
		return;
	}
	if (unit->actor_index != NONE)
	{
		unit->unknown138 = *(short *)((byte *)g_4f55f0->data + (unit->actor_index & 0xffff) * 0x888 + 0x24);
		return;
	}
	if (unit->type != 1)
	{
		return;
	}
	short team = NONE;
	short other_team = NONE;
	s_object_child_iterator iterator;

	function_d0620(&iterator, unit_index);
	while (function_d0690(&iterator))
	{
		if (team != NONE && other_team != NONE)
		{
			break;
		}
		s_unit *rider = UNIT_GET(iterator.child_index);

		if (iterator.child_short != NONE && iterator.child_value != NONE)
		{
			s_unit_seat_definition *seat =
				&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(iterator.child_value)))[iterator.child_short];

			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1))
			{
				other_team = rider->unknown138;
			}
			else
			{
				team = rider->unknown138;
			}
		}
	}
	if (team == NONE)
	{
		unit->unknown138 = NONE;
	}
	else if (team == other_team || other_team == NONE)
	{
		unit->unknown138 = team;
	}
	else
	{
		unit->unknown138 = NONE;
	}
}

/* the entry animation (of five) whose end point on the vehicle's seat is
   nearest the unit's center; the seat marker's position and that point */
// @retail 0xc7160
long __stdcall function_c7160(long unit_index, short seat_index, long vehicle_index, long a, long b)
{
	point3f *marker_position = (point3f *)a;
	point3f *position = (point3f *)b;
	long result = NONE;
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index];
	bool blocks = !((*(dword *)&seat->flags >> 5) & 1);
	long marker_name = *(long *)((byte *)seat + 8);
	real best_distance = 3.4028235e38f;
	s_object_marker marker;

	if (function_b8d30(vehicle_index, marker_name, &marker, 1, false))
	{
		if (marker_position)
		{
			*marker_position = marker.matrix.position;
		}
		for (long i = 0; i < 5; i++)
		{
			transform4x3f offset;

			if (function_10f9b0(unit_index, seat->label, g_467430[i], 1, &offset, blocks))
			{
				transform4x3f matrix;

				vector3f delta;

				function_142a60(&marker.matrix, &offset, &matrix);
				delta.i = matrix.position.x - unit->unknown030.x;
				delta.j = matrix.position.y - unit->unknown030.y;
				delta.k = matrix.position.z - unit->unknown030.z;
				real distance = (delta.k * delta.k + delta.i * delta.i) + delta.j * delta.j;

				if (best_distance > distance || result == NONE)
				{
					result = g_467430[i];
					best_distance = distance;
					if (position)
					{
						*position = matrix.position;
					}
				}
			}
		}
	}
	return result;
}

/* throws away all the unit's grenades: outside mode 4 each one becomes a
   grenade object that is dropped (0xce470) */
// @retail 0xceb30
void __stdcall function_ceb30(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	for (long type = 0; type < 2; type++)
	{
		byte *globals = (byte *)g_4e034c;
		byte *grenade = *(void **)(globals + 0x100) ? *(byte **)(globals + 0x104) + type * 0x2c : NULL;

		if (grenade && unit->grenade_counts[type] > 0)
		{
			do
			{
				if (g_4e6948->mode != 4)
				{
					byte data[0xc4];

					function_b7930(data, *(long *)(grenade + 0x20), unit_index, 0);
					long grenade_index = function_b7b40(data);
					if (grenade_index != NONE)
					{
						function_10ca80(grenade_index, unit_index);
						function_10cd50(grenade_index);
						long drop_mode = 0;
						byte *grenade_definition = UNIT_DEFINITION_GET(UNIT_GET(grenade_index));

						if (TEST_FIELD_BIT((UNIT_GET(unit_index)->flags_134 >> 16) & 1))
						{
							drop_mode = 1;
						}
						if (*(long *)(grenade_definition + 0x38) == NONE)
						{
							drop_mode = 1;
						}
						function_10cdf0(grenade_index);
						function_10ca80(grenade_index, NONE);
						if (drop_mode == 1)
						{
							function_b8540(grenade_index);
						}
						else
						{
							long name = 0;

							switch (drop_mode)
							{
							case 2:
								name = 0xa0005ad;
								break;
							case 3:
								name = 0x9000536;
								break;
							}
							function_ce6b0(unit_index, name, grenade_index, 1.0f);
						}
					}
				}
			} while (--unit->grenade_counts[type] > 0);
		}
	}
}

/* puts a weapon of a definition (and a value at +0x17e) in the unit's slot,
   dropping the one there; sets the unit's +0x210 and +0x214 and, when the
   unit had no weapon, raises it (request 8) */
// score 4 (was 124): retail sets 0xcea70's NONE mode (EAX) before the weapon (ECX), and 0xce520's
// weapon (EDX) before the unit (EAX). The count declared first keeps the unit index in EBX from entry,
// so LTCG passes it there as retail (with the NONE initialisers first: NONE in EBX, stack argument);
// the unit through unit_at_masked_index and the definition/value declared before the weapon index
// give the rest. Other orders 8-60; NONE in an else arm 117. MATCH with 0xcea70 declared (slot, weapon,
// mode, unit) AND 0xce520 (unit, weapon, flag) at every call (the 0xce520 order alone 2, the 0xcea70
// order alone 2); both held: the retail setup orders are reg-to-reg copies or differ per caller, so they
// are not retail evidence, and 0xcea70 is matched code in @Banshee64's range. The 0xce520 order also
// changes its call in 0x15e360 (src/unknown_157450.cpp), which stays matched either way.
// Matched in a full build with stand-in SDK headers (was 4): the register moves in front of the calls of 0xcea70 and
// 0xce520 follow the callees' parameter order, so 0xcea70 is declared (slot_index, weapon_index, mode, unit_index) and
// 0xce520 (unit_index, weapon_index, flag); their bodies are unchanged and every call site passes the same values.
// @retail 0xd09c0
void __stdcall function_d09c0(long unit_index, long slot_index, long definition_index, short value, dword const *state)
{
	long count = 0;
	s_unit *unit = unit_at_masked_index(unit_index);
	long current_definition_index = NONE;
	short current_value = NONE;
	long weapon_index = unit->weapon_object_indices[slot_index];

	if (weapon_index != NONE)
	{
		s_unit *weapon = UNIT_GET(weapon_index);

		current_definition_index = weapon->definition_index;
		current_value = *(short *)((byte *)weapon + 0x17e);
	}
	if (unit->weapon_object_indices[0] != NONE)
	{
		count = 1;
	}
	if (unit->weapon_object_indices[1] != NONE)
	{
		count++;
	}
	if (unit->weapon_object_indices[2] != NONE)
	{
		count++;
	}
	if (unit->weapon_object_indices[3] != NONE)
	{
		count++;
	}
	if (current_definition_index == definition_index && current_value == value)
	{
		return;
	}
	if (weapon_index != NONE)
	{
		function_ce520(unit_index, weapon_index, false);
		weapon_index = NONE;
	}
	if (definition_index != NONE)
	{
		byte data[0xc4];

		function_b7930(data, definition_index, unit_index, 0);
		weapon_index = function_b7b40(data);
		if (weapon_index != NONE)
		{
			if (value != NONE)
			{
				function_15e050(weapon_index, value);
			}
			function_cea70((short)slot_index, weapon_index, NONE, unit_index);
			if (unit->unknown13c != NONE)
			{
				function_1520f0(unit->unknown13c);
			}
		}
	}
	s_unit *again = UNIT_GET(unit_index);
	*(dword *)&again->unknown214 = *state;
	again->unknown210 = again->unknown214;
	if (count == 0 && weapon_index != NONE && unit->unknown216 == slot_index)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 8;
		request.type17.unknown4 = true;
		request.type17.unknown5 = true;
		function_e6900(unit_index, &request);
	}
}

/* damages the unit with a damage definition from its center against its
   velocity +0x168 (in mode 4, through its player's controller) */
// @retail 0xd03e0
void function_d03e0(long unit_index, long definition_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (g_4e6948->mode == 4)
	{
		if (unit_get_player_index(unit_index) != NONE)
		{
			long player_index = unit_get_player_index(unit_index);
			long controller = *(short *)((byte *)g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x28);

			if (controller != NONE)
			{
				/* retail also writes a zero short after the team */
				struct { long player_index; long object_index; short team; short padding; } owner = { NONE, NONE, NONE, 0 };
				vector3f direction;

				/* retail zeroes .j and .k before filling the vector */
				memset(&direction.j, 0, 2 * sizeof(real));

				direction.i = 0.0f - unit->unknown168.i;
				direction.j = 0.0f - unit->unknown168.j;
				direction.k = 0.0f - unit->unknown168.k;
				function_153d10(controller, definition_index, &owner, &direction, 0, 1.0f, 1.0f, 0);
			}
		}
	}
	else
	{
		s_type_1e6529 damage;

		damage.material_index = NONE;
		function_d6660(&damage, definition_index);
		damage.flags |= 8;
		damage.direction.i = 0.0f - unit->unknown168.i;
		damage.direction.j = 0.0f - unit->unknown168.j;
		damage.direction.k = 0.0f - unit->unknown168.k;
		damage.origin = unit->unknown030;
		damage.position = unit->unknown030;
		function_d7b80(&damage, unit_index, NONE, NONE, NONE, 0);
	}
}

/* what a unit's melee hit: an object, or a surface */
#include "unit_hit.h"

/* applies the unit's melee damage to what it hit (a device of type 7 with
   bit 5 at +0x1cc is triggered first), then ends its state +0x2bc */
// @retail 0xcfc90
void __stdcall function_cfc90(long unit_index, long definition_index, s_unit_melee_hit const *hit)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_type_1e6529 damage;
	s_object_marker marker;

	damage.material_index = NONE;
	function_d6660(&damage, definition_index);
	damage.unknown84 = hit->unknown18;
	damage.unknown18 = unit_index;
	damage.flags |= 1;
	damage.unknown1c = unit->unknown028;
	*(long *)&damage.unknown20 = unit->unknown02c;
	object_get_damage_owner(unit_index, &damage.owner);
	function_b8d30(unit_index, 0x4000095, &marker, 1, false);
	damage.position = marker.matrix.position;
	damage.origin = unit->unknown030;
	damage.direction = unit->unknown168;
	damage.node_direction = unit->unknown168;
	damage.material_index = hit->material_index;
	damage.unknown54 = hit->unknown14;
	if (hit->object_index != NONE)
	{
		if (UNIT_GET(hit->object_index)->type == 7)
		{
			long device_index = hit->object_index;

			if (*((byte *)UNIT_GET(device_index) + 0x1cc) & 0x20)
			{
				function_107370(device_index, 1.0f);
			}
		}
		function_d7b80(&damage, hit->object_index, NONE, NONE, NONE, 0);
	}
	else if (hit->unknown04 != NONE)
	{
		function_184060(hit->unknown08, hit->unknown04, &damage, hit->unknown0c);
	}
	function_c5740(unit_index, false);
}

/* v multiplied by the scale, component by component */
static __forceinline void vector_scale_in_place(vector3f *v, real scale)
{
	v->i *= scale;
	v->j *= scale;
	v->k *= scale;
}

/* scales v to unit length and returns its old length, or 0 for a vector
   too short to normalize (items.cpp expands the same normalization) */
static inline real vector_normalize_in_place(vector3f *v)
{
	real length = (real)sqrt(length_sq3f(v));

	if (!(fabs(length) < 0.0001f))
	{
		vector_scale_in_place(v, 1.0f / length);
	}
	else
	{
		length = 0.0f;
	}
	return length;
}

/* whether a unit may enter the vehicle's seat from a marker: near enough
   (+0x98), facing it (+0xa0), the marker facing the unit (+0x9c), and
   moving with the vehicle (+0xa4) */
// @retail 0xc9040
bool function_c9040(long vehicle_index, long unit_index, short seat_index, point3f const *position,
	vector3f const *forward)
{
	bool result = false;
	s_unit *unit = UNIT_GET(unit_index);
	byte *seat = (byte *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index];
	point3f center;
	vector3f direction;
	real distance;

	function_cafc0(unit_index, &center);
	vector3d_from_points3d(&center, position, &direction);
	distance = vector_normalize_in_place(&direction);
	if (*(real *)(seat + 0x98) > distance &&
		*(real *)(seat + 0xa0) >= function_11cf50(&unit->unknown168, &direction) &&
		*(real *)(seat + 0x9c) >= 3.1415927f - function_11cf50(forward, &direction))
	{
		vector3f unit_velocity;
		vector3f vehicle_velocity;

		function_ba1d0(unit_index, &unit_velocity, 0);
		function_ba1d0(vehicle_index, &vehicle_velocity, 0);
		real dx = unit_velocity.i - vehicle_velocity.i;
		real dy = unit_velocity.j - vehicle_velocity.j;
		real dz = unit_velocity.k - vehicle_velocity.k;
		if (*(real *)(seat + 0xa4) >= (real)sqrt(dz * dz + dy * dy + dx * dx))
		{
			result = true;
		}
	}
	return result;
}

/* pushes the unit off its parent (when it is not seated; seated units
   get request 0x1e): detaches it with a push away from the parent's
   center, and wakes it */
// @retail 0xcc590
void function_cc590(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);

	if (unit->parent_index == NONE)
	{
		return;
	}
	if (unit->parent_seat_index != NONE)
	{
		function_e68c0(unit_index, 0x1e);
		return;
	}
	point3f parent_center;
	point3f center;
	vector3f direction;

	function_b9dd0(unit->parent_index, &parent_center);
	function_b9dd0(unit_index, &center);
	direction.i = center.x - parent_center.x;
	direction.j = center.y - parent_center.y;
	direction.k = center.z - parent_center.z;
	if (function_30bf0(&direction) == 0.0f)
	{
		direction = unit->forward;
	}
	direction.i *= 0.6f;
	direction.j *= 0.6f;
	direction.k *= 0.6f;
	function_b9a90(unit_index);
	{
		point3f position = unit->position;

		function_11bf90(unit_index, &position);
		vector3f velocity;
		velocity.i = unit->linear_velocity.i + direction.i;
		velocity.j = unit->linear_velocity.j + direction.j;
		velocity.k = unit->linear_velocity.k + direction.k;
		function_b75a0(unit_index, &position, 0, 0, 0, false);
		function_b77d0(unit_index, &velocity, g_4687a4);
	}
	s_unit *again = UNIT_GET(unit_index);
	if (TEST_FIELD_BIT(again->object_flags & 1))
	{
		again->object_flags &= ~1;
		if (function_b9d20(unit_index))
		{
			function_bef30(unit_index, 0, 1, 0, false);
		}
		function_b8b70(unit_index);
	}
}

/* where a unit aims from, moved by the offset between a reference point
   and the unit's own point (its vehicle's, else its center): a free biped
   leaves it to 0xdef60; otherwise mode 3 uses its weapon's barrel, modes
   1-3 its marker 0x4000095, and other modes its center */
// @retail 0xcb500
void __stdcall function_cb500(long unit_index, short mode, point3f const *origin, vector3f const *forward,
	real const *offsets, point3f *point)
{
	s_unit *unit = UNIT_GET(unit_index);
	long parent_index = unit->parent_index;
	point3f reference;

	if (parent_index == NONE && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2)))
	{
		if (unit->type == 0)
		{
			function_def60(point, unit_index, mode, origin, forward, offsets);
			return;
		}
	}
	else if (unit->type == 0 && parent_index != NONE && UNIT_GET(parent_index)->type == 1)
	{
		long location;

		function_f1070(parent_index, &location, 0, &reference, 0, 0);
		if (location != NONE)
		{
			goto have_reference;
		}
	}
	function_b9dd0(unit_index, &reference);
have_reference:
	switch (mode)
	{
	case 3:
	{
		s_unit *holder = UNIT_GET(unit_index);
		short index = holder->current_weapon_index;

		if (index != NONE && holder->weapon_object_indices[index] != NONE &&
			function_101b80(holder->weapon_object_indices[index], 0, point))
		{
			break;
		}
	}
	// fall through
	case 1:
	case 2:
	{
		s_object_marker marker;

		function_b8d30(unit_index, 0x4000095, &marker, 1, false);
		*point = marker.matrix.position;
		break;
	}
	default:
		function_cafc0(unit_index, point);
		break;
	}
	vector3f delta;

	delta.i = origin->x - reference.x;
	delta.j = origin->y - reference.y;
	delta.k = origin->z - reference.z;
	point->x += delta.i;
	point->y += delta.j;
	point->z += delta.k;
}

/* fades the unit's two definition-timed values (+0x25c, the definition's
   +0x1b8 entries) toward 1 while their condition holds, else toward 0:
   the first while +0x248 is set (or flag 1), the second while +0x24c is
   set apart from it; whether any moved */
// MATCH (was 110; round 1-2 of #1049 129 -> 110). Round 3 of #1049: the draft set `active = false` in a
// `default:` arm; retail clears it (`xor al, al`) BEFORE the switch, so `bool active = false;` is declared
// ahead of the switch and the switch has no default. That freed the registers: the -1 constant is no longer
// kept in EBX (retail compares the loop's NONE tests with an immediate) and the time globals pointer lands in
// EBX. The whole body inside `if (!flag)` with one `return result` gives retail's shared early exit, flag 2 of
// +0x10a through the word bitfield view and the flag clear through bit_vector_set give retail's loads and
// in-place AND. No effect (before the fix): parent index in a local, parent and seat tests nested, seat in
// a local (110 each); the time globals pointer cached in a local (108).
// @retail 0xc5eb0
bool function_c5eb0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	bool result = false;

	if (!TEST_FIELD_BIT((*(dword *)(definition + 0xbc) >> 11) & 1))
	{
		function_d0c10(unit_index);
		function_ce0c0(unit_index);
		if (TEST_FIELD_BIT((unit->flags_134 >> 26) & 1) && g_4e6948->mode != 4 && unit->parent_index != NONE &&
			unit->parent_seat_index != NONE)
		{
			bit_vector_set(&unit->flags_134, 26, false);
			function_e68c0(unit_index, 0x1e);
		}
		for (long i = 0; i < *(long *)(definition + 0x1b8); i++)
		{
			real const *time = (real const *)(*(byte **)(definition + 0x1bc) + i * 8);
			bool active = false;

			switch (i)
			{
			case 0:
				active = unit->unknown248 != NONE || TEST_FIELD_BIT((unit->flags_134 >> 1) & 1);
				break;
			case 1:
				active = unit->unknown24c != NONE && unit->unknown24c != unit->unknown248;
				break;
			}
			if (!(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2)) && active)
			{
				if (unit->unknown25c[i] != 1.0f)
				{
					if (*time > 0.0f)
					{
						unit->unknown25c[i] += 1.0f / (g_510c54->field_2_3 * *time);
					}
					else
					{
						unit->unknown25c[i] = 1.0f;
					}
					if (unit->unknown25c[i] > 1.0f)
					{
						unit->unknown25c[i] = 1.0f;
					}
					result = true;
				}
			}
			else
			{
				if (unit->unknown25c[i] != 0.0f)
				{
					if (*time > 0.0f)
					{
						unit->unknown25c[i] -= 1.0f / (g_510c54->field_2_3 * *time);
					}
					else
					{
						unit->unknown25c[i] = 0.0f;
					}
					if (0.0f > unit->unknown25c[i])
					{
						unit->unknown25c[i] = 0.0f;
					}
					result = true;
				}
			}
		}
	}
	return result;
}

/* turns a vector into the frame of a player's seat (seats without bit 4):
   built from the vehicle's up and the world's axes. The forward axis's j and
   k are written through axis: written as matrix fields, the transform at the
   end loads the input's k before j and multiplies its forward terms the other
   way round */
// @retail 0xcb810
bool function_cb810(long unit_index, vector3f *vector)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;

	if (unit->unknown13c != NONE)
	{
		short seat_index = unit->parent_seat_index;

		if (seat_index != NONE)
		{
			long parent_index = unit->parent_index;

			if (!TEST_FIELD_BIT((*(dword *)&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(parent_index)))[seat_index].flags >> 4) & 1))
			{
				vector3f forward;
				vector3f up;
				transform4x3f matrix;
				vector3f *axis = &matrix.forward;

				function_b9fc0(parent_index, &forward, &up);
				matrix.forward.i = g_4687b8->k * up.j - g_4687b8->j * up.k;
				axis->j = g_4687b8->i * up.k - g_4687b8->k * up.i;
				axis->k = g_4687b8->j * up.i - g_4687b8->i * up.j;
				if (function_30bf0(axis) == 0.0f)
				{
					matrix.forward.i = g_4687bc->k * up.j - g_4687bc->j * up.k;
					axis->j = g_4687bc->i * up.k - g_4687bc->k * up.i;
					axis->k = g_4687bc->j * up.i - g_4687bc->i * up.j;
					function_30bf0(axis);
				}
				matrix4x3_from_forward_and_up(&matrix, axis, &up);
				real i = vector->i;
				real j = vector->j;
				real k = vector->k;
				vector->i = matrix.up.i * k + matrix.left.i * j + i * matrix.forward.i;
				vector->j = matrix.up.j * k + matrix.left.j * j + matrix.forward.j * i;
				vector->k = matrix.up.k * k + matrix.left.k * j + matrix.forward.k * i;
				result = true;
			}
		}
	}
	return result;
}

/* how the unit reacts to damage it took: sets the report's reaction
   (+0x50) from 0xc9770, after the biped's knockdown checks */
// MATCH (was 109): memory fields read as field bits (TEST_FIELD_BIT) give retail's load-and-shift, the locals (type
// bits, flags) are plain mask tests, and the +0x1f0 bit is read through a fresh UNIT_DEFINITION_GET(unit) (retail does
// after 0xe4050, which keeps unit in ebp). Round 2 of #1049: the statements were already retail's; two spellings fixed
// the allocation: the 0x3dc byte is read through UNIT_GET(unit_index) (not through the reassigned `header`), which puts
// the type-bit pointer sum in esi like retail (109 -> 3), and ignore/held/force are declared in that order before the
// +0x50 store (retail zeroes them as ignore, held, force). Tried before: held/force before the store, ignore after (128).
// @retail 0xc9e70
void function_c9e70(long unit_index, dword flags, s_type_1e6529 const *data, s_damage_report const *report)
{
	byte *bytes = (byte *)report;
	s_unit *unit = UNIT_GET(unit_index);
	byte *header = (byte *)g_4e0300->data + (unit_index & 0xffff) * 0xc;
	byte *local_98b918_2 = UNIT_DEFINITION_GET(unit);
	bool is_biped = (1 << header[3]) & 1;
	byte *damage = g_4e3b44[*(long *)(bytes + 8) & 0xffff].bytes + 0x10;
	bool hard = bytes[4] & 1;
	bool knocked_down = false;
	bool strong = hard && *(real *)(damage + 0x30) >= 10.0f;

	if (hard)
	{
		knocked_down = function_10f340(unit_index, 0x7000101, 0xd000042) && is_biped && function_e4050(unit_index);
	}
	if (*(short *)damage == 3 && is_biped && TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(unit) + 0x1f0) >> 10) & 1))
	{
		function_e3f00(unit_index);
	}
	bool ignore = false;
	bool held = false;
	bool force = false;
	*(long *)(bytes + 0x50) = 0;
	if ((data->flags & 0x10) || TEST_FIELD_BIT((damage[4] >> 4) & 1) || TEST_FIELD_BIT((unit->flags_134 >> 19) & 1))
	{
		ignore = true;
	}
	header = (byte *)g_4e0300->data + (unit_index & 0xffff) * 0xc;
	dword type_bit = 1 << header[3];
	if (((type_bit & 1) && *((byte *)UNIT_GET(unit_index) + 0x3dc) == 2) || (type_bit & 2))
	{
		held = true;
	}
	else if ((flags & 2) || (flags & 0x100))
	{
		force = true;
	}
	else
	{
		if (unit->unknown13c != NONE)
		{
			held = true;
		}
		if (TEST_FIELD_BIT((*(dword *)(local_98b918_2 + 0xbc) >> 7) & 1) && !TEST_FIELD_BIT((damage[4] >> 2) & 1))
		{
			held = true;
		}
		if (TEST_FIELD_BIT((unit->flags_134 >> 5) & 1))
		{
			held = true;
		}
		if (unit->unknown1f4 > 0)
		{
			held = true;
		}
	}
	if (*(dword *)(damage + 4) & 0x4000)
	{
		force = true;
	}
	if (!ignore)
	{
		*(long *)(bytes + 0x50) = function_c9770(unit_index, hard, strong, knocked_down, held, force,
			unit->unknownf4 + *(real *)(bytes + 0x48), unit->unknownf8 + *(real *)(bytes + 0x44));
	}
}

/* the unit's exported function values by name (0 to 1), and whether each
   is active; two names come from its weapon (0xff5f0) */
// @retail 0xc6b90
bool __stdcall function_c6b90(long unit_index, long name, real *value, bool *active)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool found = true;
	real result;

	switch (name)
	{
	case 0x90005a1:
		if (TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2) ||
			TEST_FIELD_BIT((unit->flags_134 >> 18) & 1))
		{
			result = 0.0f;
		}
		else
		{
			result = 1.0f;
		}
		break;
	case 0x6000087:
		result = unit->unknown2c4;
		break;
	case 0x5000581:
		result = function_d1210(unit_index);
		break;
	case 0x90006aa:
		result = function_d1410(unit_index);
		break;
	case 0xb0006ab:
		result = 1.0f - function_d1410(unit_index);
		break;
	case 0xd00059d:
		result = (byte)unit->unknown243 * (1.0f / 255.0f);
		break;
	case 0xe00059f:
		result = unit->unknown208;
		break;
	case 0xf0006bf:
		result = unit->unknown1b0.k;
		break;
	case 0x11000088:
		result = unit->unknown2b0;
		break;
	case 0x1100059b:
		result = unit->unknown25c[0];
		break;
	case 0x1100059c:
		result = unit->unknown25c[1];
		break;
	case 0x140005a2:
		result = unit->unknown248 != NONE || TEST_FIELD_BIT((unit->flags_134 >> 1) & 1) ? 1.0f : 0.0f;
		break;
	case 0x140005a3:
		result = unit->unknown24c != NONE ? 1.0f : 0.0f;
		break;
	case 0x160005a0:
		result = unit->unknown264;
		break;
	case 0x1800059e:
		result = unit->unknown1f8 * (1.0f / 255.0f);
		break;
	default:
		found = false;
		break;
	}
	if (found)
	{
		if (0.0f > result)
		{
			result = 0.0f;
		}
		else if (result > 1.0f)
		{
			result = 1.0f;
		}
		*value = result;
		*active = result > 0.0f;
	}
	else if (name == 0xb0005a9 || name == 0x130005a8)
	{
		long weapon_name;
		short index;

		if (name == 0x130005a8)
		{
			weapon_name = 0xc000569;
		}
		else
		{
			weapon_name = 0xb0005a9;
		}
		index = unit->current_weapon_index;
		if (index != NONE && unit->weapon_object_indices[index] != NONE)
		{
			found = function_ff5f0(unit->weapon_object_indices[index], weapon_name, value, active);
		}
	}
	return found;
}

/* drops an object the unit held: detaches it (at a marker, 0x4000023 when
   the unit has it, else 0xa000798, unless named), throws it at a random
   speed in a cone around the unit's aim on top of the unit's velocity
   (capped at 4 unless the unit's +0xc0 bit 1 is set), and deletes it in
   state 1 when it has nowhere to go and is not a predicted copy (0xa7670) */
// @retail 0xce6b0
void function_ce6b0(long unit_index, long name, long object_index, real scale)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit *object = UNIT_GET(object_index);

	if (name == NONE || name == 0)
	{
		s_object_marker marker;

		name = function_b8d30(unit_index, 0x4000023, &marker, 1, false) ? 0x4000023 : 0xa000798;
	}
	function_b8ee0(unit_index, name, object_index, 0);
	function_b9a90(object_index);
	function_10b360(object_index);
	dword *seed = &g_4e7408->unknown0;
	/* a draw in [0.8, 1.2]; the conversion of the whole sum (what a range helper returning a real would make)
	   puts the speed's store ahead of the cone call's pointer setup, as retail has it */
	real speed = (real)(0.8f + (1.2f - 0.8f) * ((real)random_next(seed) * (1.0f / 65535.0f)));
	object->linear_velocity = *g_4687a4;
	*(vector3f *)((byte *)object + 0x94) = *g_4687a4;
	vector3f direction;
	random_vector_in_cone(seed, &unit->unknown168, 0.0f, scale * 0.3926991f, &direction);
	speed *= scale;
	direction.i *= speed;
	direction.j *= speed;
	direction.k *= speed;
	{
		vector3f velocity;

		function_ba1d0(unit_index, &velocity, 0);
		direction.i = velocity.i + direction.i;
		direction.j = velocity.j + direction.j;
		direction.k = velocity.k + direction.k;
	}
	if (!TEST_FIELD_BIT((unit->unknownc0 >> 1) & 1))
	{
		real length_squared = direction.j * direction.j;
		length_squared += direction.k * direction.k;
		length_squared += direction.i * direction.i;

		if (length_squared > 16.0f)
		{
			real factor = 4.0f / (real)sqrt(length_squared);

			direction.i *= factor;
			direction.j *= factor;
			direction.k *= factor;
		}
	}
	object->unknown14c = unit_index;
	function_10cf80(&direction, object_index, false);
	{
		point3f point;

		if (!function_bc1d0(object_index, function_b9ef0(unit_index, &point), unit_index))
		{
			if (!function_a7670(object_index) && g_4e6948->state == 1)
			{
				function_b8540(object_index);
			}
		}
	}
}

/* the player's unit's toggle on control bit 2 (+0x148): in campaign it
   flips flag 29 with its sounds and fades +0x264 in (a fifth of a second)
   or out (0.8 s) by it; in state 1 or with the campaign flag it runs the
   state +0x2bc and its timer instead */
// @retail 0xc50a0
void function_c50a0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	long player_index = unit->unknown13c;

	if (player_index == NONE || g_4e6948->state != 1)
	{
		return;
	}
	if (*((byte *)g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x88) == 1 || g_4f55dc[0])
	{
		if ((byte)unit->unknown148 & 4)
		{
			if (unit->unknown2bc != 1)
			{
				function_c5740(unit_index, true);
			}
			unit->flags_134 ^= 0x8000;
		}
		short timer = unit->unknown2be;
		if (timer > 0)
		{
			unit->unknown2be = --timer;
			if (timer == 0)
			{
				switch (unit->unknown2bc)
				{
				case 1:
					function_c5740(unit_index, false);
					break;
				case 2:
					function_c5890(unit_index, 3);
					unit->unknown2bc = 0;
					break;
				}
			}
		}
		return;
	}
	if ((byte)unit->unknown148 & 4)
	{
		if (TEST_FIELD_BIT((unit->flags_134 >> 29) & 1))
		{
			function_c5890(unit_index, 4);
			bit_vector_set(&unit->flags_134, 29, false);
		}
		else
		{
			function_c5890(unit_index, 5);
			bit_vector_set(&unit->flags_134, 29, true);
			unit->unknown268 = 4.0f;
		}
	}
	if (TEST_FIELD_BIT((unit->flags_134 >> 29) & 1))
	{
		if (unit->unknown268 > 0.0f)
		{
			unit->unknown268 -= g_510c54->rate;
			if (0.0f >= unit->unknown268)
			{
				unit->unknown268 = 0.0f;
			}
		}
		if (unit->parent_index != NONE || TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2) ||
			(!g_5107e8->flag0 && unit->unknown268 == 0.0f))
		{
			bit_vector_set(&unit->flags_134, 29, false);
		}
		if (unit->unknown264 != 1.0f)
		{
			unit->unknown264 += 1.0f / (real)unit_round(g_510c54->field_2_3 * 0.2f);
			if (unit->unknown264 > 1.0f)
			{
				unit->unknown264 = 1.0f;
			}
		}
	}
	else if (unit->unknown264 != 0.0f)
	{
		unit->unknown264 -= 1.0f / (real)unit_round(g_510c54->field_2_3 * 0.8f);
		if (0.0f > unit->unknown264)
		{
			unit->unknown264 = 0.0f;
		}
	}
}

/* finds the vehicle's driver (+0x248) and gunner (+0x24c) among its
   riders, in two passes (plain seats, then seat groups whose rider is in
   place), recursing into ridden units; tells 0x1bbdf0 when the driver
   changed */
// @retail 0xcc810
void __stdcall function_cc810(long vehicle_index)
{
	s_unit *vehicle = UNIT_GET(vehicle_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(vehicle);
	long old_driver_index = vehicle->unknown248;

	vehicle->unknown248 = NONE;
	vehicle->unknown24c = NONE;
	if (TEST_FIELD_BIT((definition->unit.flags >> 26) & 1) && vehicle->parent_index != NONE && vehicle->actor_index == NONE &&
		(1 << ((byte *)g_4e0300->data)[(vehicle->parent_index & 0xffff) * 0xc + 3]) & 3)
	{
		vehicle->unknown24c = vehicle->parent_index;
	}
	for (long pass = 0; pass < 2; pass++)
	{
		s_unit *child;

		for (long child_index = vehicle->first_child_index; child_index != NONE; child_index = child->next_sibling_index)
		{
			child = UNIT_GET(child_index);
			if (!((1 << child->type) & 3))
			{
				continue;
			}
			short seat_index = child->parent_seat_index;
			if (seat_index != NONE)
			{
				s_unit_seat_definition *seats = UNIT_SEATS((byte *)definition);
				s_unit_seat_definition *seat = &seats[seat_index];
				dword flags = *(dword *)&seat->flags;
				bool grouped = (flags >> 11) & 1;

				if (!grouped || TEST_FIELD_BIT((flags >> 13) & 1))
				{
					bool driver = (flags >> 2) & 1;
					bool gunner = (flags >> 3) & 1;
					bool assign;

					if (TEST_FIELD_BIT((flags >> 18) & 1) && child->unknown13c != NONE)
					{
						gunner = true;
					}
					if (pass == 0)
					{
						assign = !grouped && !unit_action_active(child_index, 0x20);
					}
					else
					{
						assign = grouped && unit_action_active(child_index, 0x1f);
					}
					if (grouped)
					{
						short other_seat_index = *(short *)((byte *)seat + 0x3e);

						if (other_seat_index != NONE)
						{
							s_unit_seat_definition *other_seat = &seats[other_seat_index];

							if (TEST_FIELD_BIT(other_seat->flags.bit2))
							{
								driver = true;
							}
							if (TEST_FIELD_BIT(other_seat->flags.bit3))
							{
								gunner = true;
							}
						}
					}
					if (assign)
					{
						if (driver && !TEST_FIELD_BIT((vehicle->flags_134 >> 1) & 1) && vehicle->unknown248 == NONE)
						{
							vehicle->unknown248 = child_index;
							if (gunner && vehicle->unknown24c == NONE)
							{
								vehicle->unknown24c = child_index;
							}
						}
						else if (gunner && (vehicle->unknown24c == NONE || vehicle->unknown24c == vehicle->unknown248))
						{
							vehicle->unknown24c = child_index;
						}
					}
				}
			}
			else if (TEST_FIELD_BIT((((s_unit_definition *)UNIT_DEFINITION_GET(child))->unit.flags >> 25) & 1) &&
				(vehicle->unknown24c == NONE || vehicle->unknown24c == vehicle->unknown248))
			{
				vehicle->unknown24c = child_index;
			}
			function_cc810(child_index);
		}
	}
	if (old_driver_index != vehicle->unknown248)
	{
		function_1bbdf0(vehicle_index);
	}
}

/* plans a motion over a distance from a velocity: accelerate, coast and
   decelerate (by the acceleration) without passing the speed limit when
   one is given; negative distances are planned mirrored */
// @retail 0xc7300
void __stdcall function_c7300(real distance, real velocity, real speed_limit, real acceleration, s_unit_motion *motion)
{
	motion->position = distance;
	motion->velocity = velocity;
	motion->done = (real)fabs(distance) < 0.001f && (real)fabs(velocity) < 0.001f;
	if (motion->done)
	{
		motion->acceleration = 0.0f;
		motion->field_10_4 = 0.0f;
		motion->deceleration = 0.0f;
		motion->s_type_8c87de = 0.0f;
		motion->coast_time = 0.0f;
		return;
	}
	real stop_time = (real)fabs(velocity) / acceleration;
	bool moving_away = velocity > 0.0f;
	if (0.0f > (stop_time * 0.5f) * velocity * 0.5f + distance)
	{
		function_c7300(0.0f - distance, 0.0f - velocity, speed_limit, acceleration, motion);
		motion->position *= -1.0f;
		motion->velocity *= -1.0f;
		motion->acceleration *= -1.0f;
		motion->deceleration *= -1.0f;
		return;
	}
	real stop_position = (velocity * 0.5f) * stop_time + distance;
	if (0.0f > stop_position)
	{
		real deceleration = velocity * velocity / (distance * 2.0f);

		motion->acceleration = 0.0f;
		motion->field_10_4 = 0.0f;
		motion->deceleration = deceleration;
		motion->s_type_8c87de = 0.0f - velocity / deceleration;
		motion->coast_time = 0.0f;
		return;
	}
	real time;
	if (moving_away)
	{
		time = (real)sqrt(stop_position / acceleration);
	}
	else
	{
		real a = 0.0f - acceleration;
		real b = velocity * 2.0f;
		real discriminant = b * b - a * stop_position * 4.0f;
		real first = (0.0f - b - (real)sqrt(discriminant)) / (a * 2.0f);
		real second = ((real)sqrt(discriminant) - b) / (a * 2.0f);

		if (first >= 0.0f && (0.0f > second || second > first))
		{
			time = first;
		}
		else
		{
			time = 0.0f > second ? 0.0f : second;
		}
	}
	real peak;
	if (speed_limit > 0.0f)
	{
		real limit_time = moving_away ? speed_limit / acceleration : (velocity + speed_limit) / acceleration;

		if (0.0f > limit_time)
		{
			limit_time = 0.0f;
		}
		if (time > limit_time)
		{
			peak = limit_time;
		}
		else
		{
			peak = time;
		}
	}
	else
	{
		peak = time;
	}
	motion->acceleration = 0.0f - acceleration;
	motion->deceleration = acceleration;
	if (moving_away)
	{
		motion->field_10_4 = peak + stop_time;
		motion->s_type_8c87de = peak;
	}
	else
	{
		motion->field_10_4 = peak;
		motion->s_type_8c87de = peak + stop_time;
	}
	real coast;
	if (time > peak)
	{
		real speed = motion->acceleration * motion->field_10_4 + velocity;

		coast = ((time - peak) * speed * 2.0f - (time - peak) * (time - peak) * acceleration) / speed;
	}
	else
	{
		coast = 0.0f;
	}
	motion->coast_time = coast;
}

/* moves an object to a point (its own center by default) while the
   physics allow it: finds a clear spot near the target with its Havok
   component (made for the check when it has none, tried with a doubling
   radius), then places it there; without physics it just places it */
// score 225 (was 225): same size and the same code in the same order, with one exit (the no-physics branch is
// the else, so it ends the function as in retail) and the center kept in the move's position (retail's frame
// holds both in one slot, 0x48). What differs is register allocation: retail keeps root_index, root_point, the
// a5 value and the component in ebx, ebp, esi and edi through the loop and leaves the header, the rigid body
// index and the object index on the stack (reloaded at each use); ours keeps the header, the root index and the
// rigid body index in registers and spills the root point. Retail also pushes ebp and edi only on the physics
// path; ours pushes all four first. a7 is a bool, which retail passes on to 0x1d48f0 unchanged (as a long it
// needed a setne conversion there, 238 at 745 bytes).
// Tried: block scope for the center (251, no frame change); `long` rigid body index (231); the a5 value in a
// local before the loop (225, same code).
// Round 5 of #1049: the no-parent flag test `(unknownc0 >> 6) & 1` is now TEST_FIELD_BIT, which gives retail's
// `mov cl,[..]; shr cl,6; test cl,1` (it was `test byte [..],0x40`; the function is 1 byte longer, 734, and the score
// the same 225). Logic re-walked statement by statement against retail: no difference. Retail's `moved` is in BL
// on every path except inside the physics block (stored at the top, reloaded into BL after the loop, returned as
// `mov al,bl`), and a5 is loaded into ESI just before the loop (the only integer loop invariant besides root_index,
// root_point and the component; the header and the rigid body index stay on the stack). Not kept (all 225-238):
// a5 declared `real` (the call then pushes it from memory, 225) or `long` with the 0x1d48f0 declaration changed to
// long (227); `moved` split into an outer result (BL) plus an inner flag copied after the loop (233); the header
// expression written out at each use instead of a `header` local (230); declaration order of root_index/root_point/
// root_origin (225).
// MATCH (applied 11-10 by the m3 coordinator from lane 11 r85's held patch; full check: lost [], gained [0xc5460]).
// Round 85 (m3 lane 11), held then: byte match in the plain check (0xe0070, 0xe18d0 and 0x14e200 stay
// MATCH) with a5 a `real` passed straight to 0x1d48f0 (which reads it with movss; 0x14e200 passes a float's bits), which
// needs this function's declarations in src/bipeds.cpp (a contributor's file) and src/unknown_14e0f0.cpp retyped, plus a
// `long` rigid body index (retail stores and compares it 32-bit), the location and the moved position as two plain locals
// in place of the move aggregate (retail's frame sorts the 8-byte location below the 12-byte points), root_point declared
// before root_index and `ignore_index == function_baf80(ignore_index)`. Patch: m3-lane11 build/r85/held-0xc5460.patch.
// The `&a5` reinterpretation is what keeps a5 out of ESI and gives the header EBX. Steps: long index 238 (754 bytes); with
// the two plain locals 237 (every stack slot as retail); then `moved` declared first, the location declared last,
// root_point first 237 each; `real a5` 129 (733 bytes); then root_point first 1, the compare swapped 128, both MATCH.
// All but `real a5` together 237.
// @retail 0xc5460
bool __stdcall function_c5460(long object_index, long ignore_index, point3f const *position, point3f *result,
	real a5, real radius, bool a7)
{
	byte *header = (byte *)g_4e0300->data + (object_index & 0xffff) * 0xc;
	s_unit *object = ((s_unit_header *)header)->unit;
	bool moved = false;

	if (g_47f058)
	{
		bool detached = *(short *)(header + 4) == NONE;
		bool had_component = object->unknownb4 != NONE;
		if (detached && !had_component)
		{
			object->unknownb4 = havok_component_new(object_index);
			function_1cf120(object->unknownb4);
		}
		if (object->parent_index == NONE && object->unknownb4 != NONE)
		{
			s_havok_component *component = havok_component_get(object->unknownb4);
			long rigid_body_index = havok_component_main_rigid_body_index_get(component);

			if (rigid_body_index != NONE)
			{
				s_location location;
				point3f center;
				point3f target;
				vector3f offset;
				point3f *root_point = 0;
				long root_index = NONE;
				point3f root_origin;

				function_b9dd0(object_index, &center);
				function_b9ef0(object_index, &target);
				offset.i = target.x - center.x;
				offset.j = target.y - center.y;
				offset.k = target.z - center.z;
				target = position ? *position : center;
				if (object->unknown13c != NONE && ignore_index != NONE && ignore_index == function_baf80(ignore_index))
				{
					root_index = ignore_index;
					root_point = function_b9ef0(ignore_index, &root_origin);
				}
				for (short attempt = 0; attempt < 3; attempt++)
				{
					if (component->function_1d48f0(&center, rigid_body_index, header[3] ? 0xc : 9, &target, &offset, &location, a5,
						radius, a7, root_point, root_index))
					{
						if (result)
						{
							*result = center;
						}
						moved = true;
						break;
					}
					radius *= 2.0f;
				}
				if (detached && !had_component)
				{
					if (*(short *)(header + 4) == NONE)
					{
						havok_component_delete(object->unknownb4);
						object->unknownb4 = NONE;
					}
					else if (TEST_FIELD_BIT((object->unknownc0 >> 6) & 1))
					{
						function_1d1540(havok_component_get(object->unknownb4));
					}
				}
				if (moved)
				{
					function_b75a0(object_index, &center, 0, 0, &location, false);
					function_b9b90(object_index, false);
				}
			}
		}
	}
	else if (position)
	{
		function_b75a0(object_index, position, 0, 0, 0, false);
		if (result)
		{
			*result = *position;
		}
	}
	return moved;
}

static void unit_direction_from_angles(vector3f *direction, real yaw, real pitch);
vector2f *function_11df30(vector2f *angles, vector3f const *v);
static void unit_vector_from_frame(vector3f *out, transform4x3f const *frame, vector3f const *v);
static void unit_vector_to_frame(vector3f *out, transform4x3f const *frame, vector3f const *v);

/* a vector's pitch */
static __forceinline real unit_vector_pitch(vector3f const *v)
{
	return (real)atan2(v->k, sqrt(v->j * v->j + v->i * v->i));
}

/* clamps a direction to the unit's yaw and pitch limits for aiming (or,
   when asked, for looking, relative to its aim) in its own frame; whether
   it changed */
// MATCH (was 169), M3 lane 14 r210: the rows through this file's to-frame helper (now reading its vector into three
// locals first) into `forward`, the yaw as `atan2(forward.j, forward.i)` and the pitch through a one-line inline
// helper (lane 4 r316's held form; it now loses nothing: 0xc7840 479, 0xc60c0, 0x1faf80, 0x1e5af0, 0x1faa20, 0xc7750,
// 0xc8290, 0xde190, 0x1fe120, 0x11f0d0 and 0x11df30 MATCH). Same round, against it: the helper call with 0x11df30 for
// the angles 182 (770 B); the helper into a new local with the same angles 182 (770 B); the pitch written in place
// without the inline helper 180 (770 B). Earlier notes follow.
// Before (score 169, was 169): The 0x50 frame agrees. The first cross preloads up.i, and the x87 forward scale is consumed in the last row.
// MiniMax E (11-20): no new form, no lower score (169): the first difference is still inside the shared cross-product
// helper, whose header this lane may not edit, so the products land in the other SSE registers; retail loads up.k and
// up.j before up.i where this build preloads all three.
// MiniMax I (11-20): no new form, no lower score (169): the first difference is still inside the inlined cross-product helper of the shared header this lane may not edit (this build preloads up.i, retail loads up.k and up.j first), and the double x87 scales that reproduce retail's three rows still need a frame qword for the cosine; the body stays 768 bytes against retail's 767.
// Earlier score 169 (was 169): The frame agrees at 0x50. The first cross loads up.i early, and the projection and x87 forward-scale lifetimes differ.
// Earlier score 169 (was 169). The frame agrees at 0x50. The first cross loads up.i early, and the projection and x87 forward-scale lifetimes differ.
// MiniMax E (11-16): no new form, no lower score (169): the first difference is still inside the shared cross-product helper, whose header this lane may not edit, so the products land in the other SSE registers; retail loads up.k and up.j before up.i where this build preloads all three, and the clamped angles still reuse the two incoming argument slots.
// MiniMax D (11-14): no new form, no lower score (169): re-measured this round: the body is 768 bytes against retail's
// 767 and the first difference is at +0x4a, inside the shared cross-product helper, whose own file this lane may not
// edit; the register plan of the three direction sums and the order retail loads up.k and up.j in still differ, and no
// spelling of the helper's callers moves them.
// MiniMax A (11-14): no new form, no lower score (169): the first difference is inside the shared cross-product helper,
// whose own file this lane may not edit, so the two products land in other registers; retail loads up.k and up.j before
// up.i where this build preloads all three.
// MiniMax H (11-14): no new form, no lower score (169): the first difference still falls inside the shared cross-product helper, whose file this lane may not edit, and the staged spelling of that helper measures 169 again; the body is one byte longer, so the branch after the helper shifts.
// MiniMax G (11-13): no new form, no lower score (169): the diff re-read this round puts the first difference inside the shared cross-product helper, whose own file this lane may not edit, and the staged spelling of that helper measures 169 again, so the body stands.
// MiniMax B (11-13): no new form, no lower score (169): re-measured with the plain build (768 bytes against retail 767, first difference at +0x4a); what is left is the x87 stack use in the three direction sums and the order retail loads up.k and up.j in.
// MiniMax H (11-12): no new form, no lower score (169): retail loads up.k and up.j before up.i where this build preloads all three, retail keeps the clamped yaw and pitch in the frame where this build reuses the two incoming argument slots, and the local vector sits at +0xc where retail's is at +0x18; the cross-product helper's own file stays as it is.
// MiniMax G (11-11): no new form, no lower score (169); the argument orders that reach 127 (the second cross product, the
// frame call and the two angle readings with their operands exchanged) compute other values than retail - retail's bytes
// give the up vector as forward x (up x forward), the frame's forward as the forward vector and its up as the up vector,
// and the angles as atan2(left, forward) and atan2(up, sqrt) - so the body stands as found. What still differs: retail
// loads up.k and up.j before up.i while this build preloads all three, the forward scale's x87 term is scheduled
// differently, retail keeps the clamped yaw and pitch in the frame (+0xc and +0x10) where this build reuses the two
// incoming argument slots, and the local vector sits at +0xc where retail's is at +0x18.
// MiniMax D (11-11): no new form, no lower score (169).
// MiniMax G (11-12): no new form tried this round, no lower score (169): the cross-product helper's own file stays
// as it is, so the two component loads and the vector home cannot be brought into retail's order from here.
// MiniMax I (11-15): no new form, no lower score (169): the body is still 768 bytes against retail's 767 and the first difference is at +0x4a, inside the shared cross-product helper, whose own file this lane may not edit; the register plan of the three direction sums and the order retail loads up.k and up.j in still differ.
// Earlier score history (169; earlier 179). the logic agrees with retail statement by statement (re-walked in round 4 of #1049).
// Round 4 of #1049: the two cross products through the repo's cross3f_staged / cross3f (retail's left vector is
// never stored and all three components are formed before the up stores) give 169 here, but including
// vector_products.h in this file costs matched 0x41640 (src/unknown_0350e0.cpp, two stack slots swapped) in the
// full build, so they are not kept; the staged form written out in place 184; plain cross3f for both 169; yaw and pitch in one local aggregate put them over `up` at +0x14/+0x18 as retail
// does, but scores the same 169 (not kept). What still differs: in the three direction sums' last term retail loads the matrix
// component and multiplies by forward_scale on the x87 stack (fld [m]; fmul st(n)) and keeps forward_scale and
// cosine until two final pops; ours copies the scale (fld st(3)) and consumes it at its last use. A double
// forward_scale (no cast) gives retail's forms (aligned differences 12 -> 9) but then cosine is rounded through a
// float spill (fstp/fmul [mem]), score 189; double on cosine, left_scale or up_scale as well 185-200. Also one
// load/multiply order in left.j. No effect: product operand orders in the cross products and sums; the order of
// the six cross product statements (36 permutations, only worse); order of the scale statements (176-183);
// scalars or an array for the local vector (189/179); the local over `forward` itself (183); other scopes or
// declaration orders for up/forward/local/yaw/pitch; one temporary per product (180); a component-wise copy of
// the aim into forward (172, different code).
// Round 85 (m3 lane 11): both cross products through cross3f (vector_products.h is included in this file now, and
// 0x41640 stays MATCH) 179 -> 169 at 768 bytes, kept; cross3f_staged for the second or both 169. On that: yaw and pitch
// as the existing s_view_angles (retail's slots exactly: plain-aligned 56 -> 34) 169; the clamped direction through
// vector_angles.h's direction_from_angles 169, with s_view_angles 169; s_view_angles with cross3f_staged second 169; the
// rotation through this file's unit_vector_from_frame (forward-declared) 169. Left: the cross products' SSE schedule
// (retail loads up.k and up.j first and up.i later; ours preloads all three) and the x87 forward_scale term.
// Round 232 (m3 lane 3): the local frame through dot3f(direction, &matrix.forward / left / up) 255 (690 bytes); the
// forward and left scales as `(real)(cos(yaw) * cosine)` 169 (same code); sinf/cosf for the four scales 169 (same
// code); s_view_angles re-measured 169 (aligned 34, register-masked 13: only the first cross product's load order and
// copies and the x87 forward term are left); yaw and pitch through atan2f/sqrtf 169 (same code); the four clamp
// comparisons with their operands reversed 169 (same code).
// P435: angle/vector/frame role names, result first, CRT forward copy, readonly
// receivers and immutable scales 169; direct projection field reads 262; alias-safe
// in-place staged crosses 188. NOT kept: no gain; native cross loads and scalar homes remain.
// MiniMax B (11-13): no new form, no lower score (169): the three direction sums' last term still multiplies the matrix component by forward_scale on the x87 stack where retail keeps the scale in a register until two final pops, and retail loads up.k and up.j first where ours preloads all three.
// T101: Existing vector setter at basis-copy/projection/reconstruction publications,
// sets 1..7: 179/183/178/169/174/183/178; all with disabled early result 185.
// NOT kept: no match or gain; delayed up.i, native scalar/vector homes and x87
// forward-scale residence remain. Original complete body and shared helpers restored.
// Round 198 (m3 lane 4, fast; all restored): up and forward in an inner block ending after 0x1420f0 169 (same
// code); with yaw and pitch as s_view_angles declared before the local vector 169, aligned 63 -> 41: every frame
// slot is then retail's (angles over up at +0xc/+0x10, the local over forward at +0x20), and the 169 is the one-
// instruction shift of the first cross product (one extra movaps: ours copies forward.j for up.k * forward.j,
// retail copies up.k) running through the body plus the x87 forward term. On that: the first cross product
// written out as forward.k * up.j - up.k * forward.j, up.k * forward.i - forward.k * up.i, up.i * forward.j -
// up.j * forward.i 180 (774 B); `double forward_scale = cos(yaw) * cosine` 189 (the forward terms and the k row
// become retail's `fld [m]; fmul st(n)`, but cosine is then rounded through a frame dword); also double cosine with
// `(real)(sin(yaw) * cosine)` 191 (cosine spilled as a qword); the double scale as cos(yaw) * cos(pitch) 189.
// P493: common byte flags 213; dword enabled/clamp carriers 209/188;
// aim-first dispatch 174; conditional selectors 198; dispatch-owned clamp
// default 182; standalone disabled exit 186; complete result exits 194.
// NOT kept: all tie or regress; delayed up.i, native angle homes and x87
// forward-scale residence remain. Original cross helpers and body restored.
// MiniMax S (11-14): no new form, no lower score (169): the cross products' SSE load order and copies and the x87
// forward term are unchanged; the earlier rounds' forms (the cross product helper, the staged one, the view angles,
// the double scales and the scale statement orders) all land at 169.
// P519: plain output-component loop 181; existing axes/full-transform
// reconstruction 291/169; in-place axes/full transform 290/169;
// independent axis outcomes 188; complete limit result 185; basis memmove 174.
// NOT kept: no exact reconstruction/result/transfer match; original body restored.
// P543: Standard real product/first-sum/final-sum/complete-row providers
// 382/325/309/450; double counterparts 532/296/297/620.
// NOT kept: larger frames/extents and no byte match; original parallel rows,
// scalar precision, cross helpers and all call values restored.
// MiniMax C (11-16): no new form, no lower score (169): the expression's x87 evaluation order still leaves the stack one level deeper here
// MiniMax C (11-16): (fld st(3) and fmul st(4) where retail has fld st(2) and a multiply by memory), so the products accumulate in the
// MiniMax C (11-16): other order.
// MiniMax R (11-17): no new form, no lower score (169): the expression's x87 evaluation order still leaves the stack one level deeper here (fld st(3) and fmul st(4) where retail has fld st(2) and a multiply by memory), so the products accumulate in the other order.
// MiniMax S (11-17): no new form, no lower score (169): the expression's x87 evaluation order still leaves the stack one level deeper here (fld st(3) and fmul st(4) where retail has fld st(2) and a multiply by memory), so the products accumulate in the other order.
// Round 407: yaw before vertical projection 169; aggregate local projection 169; named horizontal length 169;
// angle aggregate 169; angle record with yaw before vertical projection 169; input vector snapshot 229; scoped
// projection with angle record 169; complete yaw phase first 190.
// NOT kept: the projection rewrite ties in six forms. The complete yaw phase reaches 767 bytes with a different
// frame and scores 190. The first cross schedule and x87 forward-scale lifetime remain.
// Round 103 (m3 lane 15, fast): the forward product written at its three uses instead of forward_scale 169 (same
// code: it is the same common subexpression); cross3f_staged for the first product only 169 (same code); the
// forward product as `cosine * (real)cos(yaw)` 169 (same code); `left` declared beside up and forward 169; the
// direction components read at each use instead of the three named copies 262 (682 bytes). Retail keeps
// forward_scale on the x87 stack to the end (popped with cosine, `fld [m]; fmul st(n)` in all three rows) where
// ours consumes it in the k row with an fxch. Not kept; original body restored.
// MiniMax D (2026-11-19): no new form, no lower score (169): the first difference is inside the inlined cross-product
// helper, which lives in a header this lane may not edit, and our build is one byte longer than retail's, which moves
// the branch targets in the bit-test dispatch.
// projection components have independent scalar destinations 187; projection destination declared outside the
// basis phase 169; basis forward workspace reused as the projected direction 169; basis up workspace reused as the
// projected direction 184; scalar horizontal projection consumed before the vertical projection 187; planar
// projection stored separately from its vertical component 186; first cross updates a copy of basis up in place
// 217; first cross updates a copy of basis forward in place 238.
// NOT kept: scalar and planar projections reach 767 bytes at higher scores. The basis scope and forward workspace tie. The first cross still loads up.i early and the x87 forward scale is consumed in the last row.
// First cross still loads up.i early, and the x87 forward scale does not survive the last row.
// Complete reconstructed vector with separate stores or initialization 213/213; row-local transverse
// sums 169; complete transverse vector 272; scaled-vector addition for forward, left or both
// 272/276/276; staged forward vector 275. NOT kept: the per-row sums tie, and every full-vector stage
// grows the body.
// Replacement forward published between/after crosses 217/212; separate adjusted up 219;
// paired/separate angle bounds 169/169; forward/left scale updates 169/169; component-wise forward
// copy 173.
// NOT kept: the replacement basis vectors grow the frame to 0x5c. The component copy reaches 767 bytes
// with frame 0x50 but raises the score and leaves the first cross schedule different.
// m3 lane 11 r130 (a compile-only screen of this file reproduces both blocks exactly; fast with 0xc60c0, 0xde190, 0x1fe120):
// retail's forward term `fld [m]; fmul st(n)` is the pattern of a float times a double (the float operand is converted
// first), and its k row consumes up_scale and left_scale but not forward_scale: forward_scale double, the other two
// float. Screen: `double cosine = cos((double)pitch); double forward_scale = cos((double)yaw) * cosine;` with
// `real left_scale = (real)(sin((double)yaw) * cosine);` gives all three rows exactly, but cosine then goes to a
// frame qword (retail keeps it on the stack): real build 194 (776 B); with no named cosine 194; every double left_scale
// keeps cosine on the stack but takes the double row pattern (cosine, forward and left double 205 at 774 B; all four
// double 207); a real forward_scale used as `(double)forward_scale` in the rows 169. The first cross product's
// schedule ignores operand order: all 64 product orders of either cross product through a pointer helper, written
// out in place (35 or more), staged, statement orders, `left` at function scope, forward declared before up, and both
// crosses in one inline helper all leave up.i preloaded.
// Squared horizontal radius, component squares, both stages, and radius before vertical projection.
// Separate and paired view-angle homes: 169/169/169/169/169/169/169/169.
// NOT kept: All eight forms tie at 768 bytes with frame 0x50. The first cross still preloads up.i and the final row consumes the forward scale.
// Basis left, forward, or up in the final transform 205/173/190; separate
// three-axis basis 209, with projection in its forward member 205, or with
// a separate left vector 177; transform forward and up 173; forward copy
// from memcpy directly to the first cross 169.
// NOT kept: the forward member delays up.i but shrinks the frame to 0x44.
// The direct memcpy result keeps the early up.i load. The x87 lifetime remains.
// Aim getter 227; separately copied forward axis 202, through the aim getter 250; second cross
// overwrites the left vector before up normalization 227, or stays there through normalization 233;
// uncorrected up snapshot 212, with aim getter 257; separate fallback producer and normalization 169.
// NOT kept: the copy and workspace forms increase the length. The fallback split ties, and the
// early first-cross up.i load and final x87 scale lifetime remain.
// Named yaw cosine/sine/both, both immutable, and both sampled before the
// products with mutable or immutable terms all 169. Existing basis builder
// for first/second cross 186/225. NOT kept: the builder grows the branch
// and the yaw forms leave both schedules at their opening scores.
// Reuse frame left and forward, left and up, or all three axes 204/218/205.
// Staged first cross with frame left, left and forward, or all three 205/204/205; staged second with frame left and up 218; both staged with all three 205. NOT kept: longer bodies and higher scores.
// First staged cross: aggregate result 255; result members 255; member product differences 255;
// left vector value 216, right 231, both 261; repeated left components read at first use 184, both inputs 184.
// NOT kept: all lengthen the body. The first-cross load schedule and final x87 scale lifetime remain.
// M3 lane 3 r285 (h2m fast; x87 tail typings; `cos(real)` is the float overload in this build, so double maths needs
// `cos((double)x)`): `double forward_scale = (real)cos(yaw) * cosine;` 196 (776 B); `double cosine = cos(pitch)` with a
// double forward and `(real)(sin(yaw) * cosine)` 187 (774 B, cosine to a frame qword); no named cosine with `double
// forward_scale = cos(yaw) * cos(pitch)` 196 (the shared cosine to a frame dword); cosine first in both products 187; no
// named cosine with `(double)` arguments 187; `double cosine = cos((double)pitch)` with a double forward and `(real)(sin(
// (double)yaw) * cosine)` 187; a real cosine with `double forward_scale = cos((double)yaw) * cosine` 196 (cosine rounded
// through a frame dword); cosine, forward and left all double 185 (772 B: the scale block and the up and forward terms are
// retail's, cosine stays on the stack, the left terms take the double pattern `fld [m]; fmul st(n)`); double cosine and
// forward with `(real)sin(yaw) * cosine` 187, with `sin((double)yaw) * cosine` and a double up 193, with `(real)sin(yaw) *
// (real)cosine` 178 (776 B); double cosine, forward and left with a real up 185; left computed ahead of forward 198.
// Staged cross with component-by-component subtraction, all positive products first, all subtracted products
// first, or both product sets first: 169/169/169/169 for the first cross and 169/169/169/169 for both.
// NOT kept: the delayed up.i read and the 768-byte extent are unchanged.
// MiniMax R (11-20): re-checked, no new form and no lower score (169): the cross products use other xmm registers (xmm4, xmm5 and xmm7 here against xmm2 and xmm4 there) and multiply the operands in the other order, and the two branches near the entry land at different offsets.
// Separate yaw and pitch clip results 188/188, separate pitch result 188/188,
// compare final clipped values 195/195, disabled early return 186/188 (scalar/paired angles).
// NOT kept: all reach 767 bytes but raise the score. The early cross load and final
// x87 forward-scale lifetime still differ.
// The first cross still preloads up.i, and the angle spill homes and x87 forward scale differ.
// Read-once yaw/pitch/both minima 187/188/212, yaw/pitch/both maxima 178/188/199, all four 244.
// Angle declarations before the basis 169. NOT kept: bound snapshots raise the score, and
// early declarations tie without moving the slots.
// Forward component copy loop ascending/descending with ordinary crosses, staged first,
// staged second or both staged: 185 each. NOT kept: the copies lengthen the body and the
// first cross still preloads up.i.
// Forward split copy i then jk, ij then k, k then ij, and jk then i 183/99/99/183.
// With staged first cross 180/99/99/180. Both spans through memcpy, ij first or k first
// 94/96, also with the staged first cross. Shared aim pointer or reference for both spans 94/94.
// NOT kept: 94 grows to 772 bytes and retains the early up.i load. The 767-byte forms score 180.
// Inverse transform into separate storage 300, in place 278, or through its returned
// pointer 303. Reconstruction through the unit-scale transform with separate or
// reused storage 233/233, in place 199, and paired transforms with separate or shared
// direction storage 353/353. NOT kept: the transform forms shorten the body and
// raise the score without recovering the first cross schedule.
// Forward copy at the first cross input, ordinary/first staged/second staged/both staged
// 169/169/169/169. Named forward terms before or after the transverse sum: real 169/169,
// double 197/197. NOT kept: the copy and real terms leave the early up.i read. The double
// terms enlarge the body and change the caller's reduced score.
// Typed two-mode limit record 169; native bitfield enables 169; indexed mode 206;
// paired angles with typed limits 169; const aim copy 169; separately published corrected up
// 210; transform declared with the basis 169; scoped basis with paired angles 169.
// NOT kept: the indexed mode moves the first difference into setup. The separate correction
// enlarges the frame and body. The other forms still preload up.i and consume the forward scale.
// Full forward memmove with staged second cross, ordinary crosses, a bound aim source or a zero
// predicate 175 each. Direct zero predicate and named magnitude with equality or zero predicate
// 169/169/169; zero-first equality 179. NOT kept: memmove adds a call and raises the caller's reduced
// score. The zero-first test reaches 767 bytes but increases the score.
// Select the live aim or returned forward for both crosses and the frame: ordinary,
// first staged, second staged or both staged 152 each. Select a separately corrected
// up with the ordinary cross, staged second cross or branch selection 194 each;
// select both new axes 196. NOT kept: the live aim reads through the unit where
// retail copies it and grows the body to 781 bytes. Separate up grows the frame to 0x5c.
// Up j/k staged before aim and i afterward, ordinary/staged cross 182/183; contiguous pair copy 204/204.
// Separate queried up with branch publication 218/218, or publication after its correction 211/211.
// NOT kept: all lengthen and raise the score. The first up.i load and forward-scale lifetime still differ.
// The 0x50 frame remains. The first cross still loads up.i before the forward copy and the last row
// consumes the forward scale. NOT kept: staged k with leading pair copy grows to 773 bytes and stages a
// one-use component. The 767-byte forms raise the score. staged k with leading pair copy 99; staged i
// with trailing pair copy 183; staged i/j with k copy 172; staged j/k with i copy 182; native array copy
// k/j/i 173; aggregate aim copy 226; separate yaw trig results 169; aggregate direction publication 213.
// Up j/k staged before aim and i afterward, ordinary/staged cross 182/183; contiguous pair copy 204/204.
// Separate queried up with branch publication 218/218, or publication after its correction 211/211.
// NOT kept: all lengthen and raise the score. The first up.i load and forward-scale lifetime still differ.
// Lateral intermediate declared with the queried axes, first, or after the
// aim copy 169/169/169; first declaration with staged cross 169. Direct
// rotation member 169; rotation reference, three axis references or
// rotation reference with paired angles 191/191/191. NOT kept: the
// references grow the body. The first cross still preloads up.i.
// Read aim in the first cross with copy before/between 210/208, in the second with
// copy before 203, or in both with copy before/between/after 213/213/211.
// Staged first-cross helper with first-live/between or both-live/after 208/211.
// NOT kept: all keep frame 0x50 but increase length and score. The whole forward copy feeds both crosses again.
// Gemini lane GB r8 (2026-11-25, 20 trials on s_view_angles base, control 169 at 768/767 B, al=41, mk=12; 0xc8290/0xde190/0x1fe120 MATCH):
// cross3f_ret chained into 0x30bf0 169; full orthonormalize_up helper 169; orthonormalize_aim helper 184; scalar left_i/j/k ijk/retail order 182/182;
// inline first + cross3f_staged second 180; union n[] index crosses 178; temp new_up 210 (fr=0x5c); row += 169; fwd+(left+up) 169; no (real) casts on trig 169;
// vector3f_rotate_into_axes 294; vector3f_add_scaled chain 169; (double)forward_scale at use 169 (al=40, mk=11: row k uses fld [esp+0x30]; fmulp st(2));
// double cosine+forward_scale with real left_scale/up_scale 191 (774 B, al=38, mk=9: all 27 row insns match retail, only cosine spills to qword);
// double cosine+fwd+left with (real)left_scale at use (real/double up, real cosine, no cosine) 193/192/201/201. Body unchanged.
// Split aim copy, pair first or depth first: reused forward projection, paired angles,
// both, and both with a named horizontal magnitude 97/72/69/69 and 97/74/70/70.
// NOT kept: the split copies lengthen to 772 bytes. The first cross preload and the final
// x87 forward-scale lifetime still differ.
// First-cross up.i still loads early. Saved aim published before the second cross, before
// normalization, after fallback, or with separately corrected up: 217/212/215/249 with either
// first-cross helper. NOT kept: the aim copy grows the frame to 0x5c and separate up to 0x68.
// Scaled additions from vertical/transverse contributions: own vector 276/272,
// direction output 169/169, projected vector 276/272, forward vector 272/268.
// NOT kept: the direct output ties and the workspaces grow the frame and body.
// The early up.i load and x87 forward-scale lifetime remain.
// M3 lane 13 r158 (h2m fast; control 169): dead initialised longs at the top, K = 1..16, 169 at every K but K = 10 (168),
// so the cross product's and the x87 rows' operand orders are not a symbol-count state; up and forward declared the other
// way round 169 (same code). Reading of the cross product's operand ranks: forward.i and up.i rank from the 0xb9fc0 call
// that takes both addresses (178/179), below every other member, which the cross product meets later (up.j 182, forward.k
// 183, forward.j 184, up.k 185); retail's up.i * forward.j with up.i first needs up.i above forward.j, so in retail up.i
// was not ranked from that call. Also: the transform declared ahead of up and forward 169, the local vector declared
// there 169 (same code each); up_scale computed ahead of the cosine 190 (778 B); `left` declared beside up and forward
// (outside the aim branch) 169.
// GB r17 (fast with 0xde190/0x1fe120 MATCH, 0xc60c0 172; control 169 at 768/767 B): on s_view_angles base, reusing local
// for clamped direction 169; renaming up/forward/left/local/matrix 169/169; inline 0xb9fc0 wrapper 169; inline mat3 helper
// 169; inline trig without scale locals 169; plain double trig scales 191 (776 B); double cosine+forward_scale with real
// left/up 191 (774 B, all 26 row insns match retail, cosine spills to qword); direct cross3f_staged (both/first, with or
// without s_view_angles) 169; inline orthonormalize_up helper using cross3f_staged first (both/first, static/forceinline,
// vector3f* return, swapped params, HEAD/angles, kij/cb_kji/cb_kij) 156 at 768/767 B (delays up.i to retail's line after
// left.i, matching lines 37-56 and the second cross, still 1 extra movaps for up.j*fwd.i; NOT kept: new one-caller helper);
// helper with cross3f first or ijk/ikj staged 169, jki/jik 184 (774 B), reversed stores 181, by-value cross 358. Body unchanged.
// M3 lane 11 r177 (H2M_FAST with 0xc8290, 0xde190, 0x1fe120, 0xc60c0 and 0xc7840; control 169): the clamped direction
// rebuilt through this file's unit_direction_from_angles and unit_vector_from_frame (the helpers 0xc7840 uses; their
// bodies were written out here) 169, the same code, kept; on it cross3f_staged first, second or both 169 each. The first
// cross in 0x1420f0's two-step spelling (`left.k = f.j * u.i; left.k -= f.i * u.j;` ... k, j, i) 185 (776 B). Reading:
// matched 0xc60c0's look-limit branch (cross3f_staged for both, through a frame aggregate) compiles in retail to this
// build's schedule here (all three up components loaded first, the k row through a copy of forward.j), so retail's
// later up.i load is particular to this function.
// M3 lane 14 r166 (h2m fast with 0xc8290, 0xde190, 0x1fe120 and 0xc60c0 MATCH, 0xc7840 491; control 169): the local
// vector through this file's existing unit_vector_to_frame (declared ahead) 262 (684 B: it stays a call); the local's rows
// reading the direction at each use, no component locals, 262 (682 B); the aim copied into forward member by member,
// i, j, k 173 (767 B) and k, j, i 173 (767 B); the yaw minimum test as `yaw < limits[0]` 169 (same code). Restored.
// M3 lane 4 r281 (fast screen with 0xc8290, 0xde190 and 0x1fe120 MATCH; control 169). Packer reading: frame objects are
// packed by size ascending and then by references, so yaw and pitch as two 4-byte objects go first and take the two
// dead argument homes; as one 8-byte object they cannot, `up` joins their slot and the local vector opens the slot
// `forward` joins, which is retail's frame (the s_view_angles form listed above, same 169). Forms: yaw and pitch
// declared ahead of the local vector 169, at the top of the enabled block 169, at function scope 169 (all the same
// code); on the s_view_angles form: the clamped direction written back into the local vector 169, into the forward
// basis vector 169, into the up basis vector 169; its components written out with the forward component's cosine
// uncast 169, all three uncast 169, the forward product cast as a whole 169, as `cosine * cos(yaw)` 169 (all the same
// code). Operand ranks of the final rows: each scale outranks its matrix component, so every product is (scale,
// component); retail's forward term is (component, scale).
// M3 lane 3 r332 (fast with 0xc60c0, 0xde190 and 0x1fe120; control 169, aligned 63, masked 12): retail's final rows
// multiply the forward term component-first because its scale ranks below the matrix's forward row. The clamped
// direction's forward component in the input scalar `i` (left and up kept in the vector, the two helpers written out)
// gives retail's x87 tail exactly (both scales popped at the end) 182 (770 B, aligned 56, masked 5); all three
// components in i/j/k 191 (776 B: the left term turns component-first too); the `i` form with yaw and pitch as
// s_view_angles 182 (aligned 34, masked 5); with a new orthonormal-up helper (cross3f_staged then cross3f) 169 without
// and with the angle pair (aligned 42/20, masked 1 each, 770 B): only left.k's up.j * fwd.i is left, which retail
// multiplies in up.j's register while ours copies fwd.i (the compiler ranks fwd.i above up.j). On that: both staged
// 169, both cross3f 182, cross3f then staged 182, the helper's parameters swapped 169, the first cross written out in
// the helper in five statement orders 186 each (776 B), the helper copying the aim 169, left as an out parameter 169,
// the normalization fallback inside the helper 169 (all aligned 20, masked 1). NOT kept: a reused scalar, written-out
// helper bodies and a one-caller helper are match-only. Body unchanged.
// M3 lane 11 r191 (H2M_FAST with 0xc8290, 0xde190, 0x1fe120 and 0xc60c0; control 169, aligned 63, masked 12): the
// clamped direction declared with up and forward 169; the fallback as two statements (`function_11d000(&forward,
// &up); function_30bf0(&up);`) 169; `left` and both crosses in their own block after the aim copy 169, with the
// clamped direction declared with the basis vectors 169; that block with yaw and pitch as s_view_angles 169 (aligned
// 41); all the same cross-product code. Retail 0xf8eb0 (the same two crosses and fallback, written out) loads all six
// components first, so it is no evidence for a shared helper. Body unchanged.
// M3 lane 4 r290 (fast with 0xc8290, 0xde190 and 0x1fe120, all MATCH; control 169, aligned 63): in the rank view up.i and
// forward.i are numbered at the 0xb9fc0 call that takes both vectors' addresses, below forward.j, so the k row's product is
// forward.j first (a copy of forward.j and an early up.i load: one more row, which shifts every later row); retail's up.i
// first product needs up.i numbered after forward.j. Forms: the first cross reading the aim from the unit with `forward`
// assigned after it 208 (797 B); `forward` assigned first and the first cross reading the aim from the unit 210 (792 B);
// the second cross reading the aim from the unit 203 (786 B); the aim copied through vector3f_assign 179 (767 B, aligned
// 88: the aim is then read from the unit and the crosses reorder); the tail through matrix_transform_vector 169 (aligned
// 63, same code). Body unchanged.
// M3 lane GB r53 (28 untried fast trials across 2 batches with 0xc8290, 0xde190 and 0x1fe120 MATCH; control 169 at
// 768/767 B, fr=0x50, +0x4a, al=63, mk=12): dropping `(real)` on `sqrt(...)` alone or with `s_view_angles` 169/169 (same
// code); existing cross-TU cross helpers `matrix_cross` (both/first/first+angles) 169/169/169, `cross_out_11ea30`
// (both/first) 169/169, `cross_11e130` (both) 169 (all same code), by-value `cross_11ea30` (both/first) 254/193 (fr=0x68);
// `matrix_cross` first + `s_view_angles` + reused-`i` tail 182 (770 B, mk=6); existing `function_2477b1` tail 306 (879 B;
// + `direction_from_angles` + `s_view_angles` 305); `vector3f world = *direction` 229 (716 B; + `dot3f` 228); `static
// __forceinline` on `unit_direction_from_angles`/`unit_vector_from_frame` 169; `unit_vector_from_frame` forward-first,
// v-first, x/y/z locals, z/y/x locals all 169; `unit_direction_from_angles` k/j/i 181 (770 B), inline `cos(pitch)` 169,
// `double cosine` with `(real)` casts 205 (fr=0x54); `local` dot i/j/k 169; `local` rows k/j/i 169 (al=89, mk=33);
// `if (!looking)` first 174; `pitch` before `yaw` 131 (767 B, rows 214/212, al=73, mk=26: worse aligned/masked, statement
// order, not kept); `sqrt(local.i*local.i + local.j*local.j)` 169. Body unchanged.
// M3 lane 6 r275 (h2m fast with 0xc8290, 0xde190, 0x1fe120, 0xc60c0 and 0x11f0d0, all MATCH; control 169 at 768/767 B,
// +0x4a; listing 0x11f0d0 clears 0xc60c0's reduced-image difference). up and forward as one two-member local record
// filled by the 0xb9fc0 call 169 (same code), the record at function scope 177 (+0x2), with forward as its first member
// (homes flipped, diagnostic) 173: the first cross still loads up.i ahead of the aim copy either way; up and forward
// declared at function scope 169; `enabled` and `limits` as two conditional expressions 199 (771 B, +0x34); the
// direction's three components read ahead of the frame call 157 (770 B; retail reads them after the call, so the gain is
// positional: a statement move, not kept), that with yaw and pitch as s_view_angles 157; the record with s_view_angles
// 176. Body unchanged.
// M3 lane 4 r296 (fast with 0xc8290, 0xde190 and 0x1fe120 MATCH; control 169, aligned 56/33/9 exact, offset-masked and
// masked). Operand ranks of the first cross: the three vectors' first components rank by the inline cross's binding of
// their addresses (left.i, forward.i and up.i lowest), the other components by first read (up.j, forward.k, forward.j,
// up.k, then left.j and left.k); retail multiplies up.i * forward.j and left.i * forward.j with up.i and left.i first, so
// its forward.j ranks below both and its forward.k above them, which no spelling of the cross, its helper or the aim copy
// gives here (copies naming forward's members rank all three oldest). Forms: yaw and pitch through the existing 0x11df30
// into a vector2f 169 (aligned 34: retail's angle slots; LTCG inlines it); the local through this file's
// unit_vector_to_frame 262 (684 B: it stays a call). LEAD: that helper reading its vector into three locals first (as
// retail 0xc7840's two inlined copies load each vector once), the local through it and the angles through 0x11df30 182
// (770 B, aligned 28/27/3: every row but the first cross is retail's, the x87 tail's component-first forward term and
// both final pops included, since the matrix is then read only inside helpers), but it moves 0xc7840 491 -> 621. On
// that 182: both crosses in a one-caller helper 182 (same code); the aim copied member by member 175 (768 B, the copy
// becomes float loads from the unit). Body unchanged.
// M3 lane 5 r283 (H2M_FAST with 0xc8290, 0xde190 and 0x1fe120 MATCH; control 169): the basis build (the frame call, the
// aim copy, both crosses, the fallback and the matrix call) in a forceinline helper that fills the transform 169 (same
// code); the three local rows through a new forceinline transposed-rotation helper (component locals first, each row
// i + j + k) 182 (770 B: the x87 tail is then retail's exactly, the forward term component-first and both scales popped
// at the end, and so are the forward and left rows; the up row multiplies up.i first, that member being numbered late);
// that with yaw and pitch as s_view_angles 182; the helper reading the vector at each use 262 (684 B); the helper on the
// transform's rotation member 182. Operand ranks: the inlined crosses' members are numbered after every body symbol (the
// three first members as the cross binds them, then up.j, forward.k, forward.j and up.k by first read); retail's orders
// need forward.i and forward.j below up.i and left.i, and forward.k above them. NOT kept: a new one-caller helper is
// match-only. Body unchanged.
// M3 lane 16 r228 (h2m fast with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0 and 0x11df30, all MATCH; control 169).
// Kept 169 -> 169: yaw and pitch through the existing 0x11df30 (its body was written out by hand here; LTCG inlines
// it), which gives retail's homes for the angle pair and the local vector (aligned 84 -> 62, masked 63 -> 41). On it:
// the local rows through dot3f, either argument order, 262 (684 B, x87 rows), with the clamped direction reusing the
// local 255 (690 B); the tail through matrix_transform_vector 169 (same code), in place on `direction` 169 (same
// code); the clamped direction written into the local 169 (same code); the local through this file's
// unit_vector_to_frame 262 (684 B, re-measured); the tail through vector3f_rotate_into_axes on the matrix's rotation
// 290 (867 B). Match-only, not kept: a forceinline inverse-transform helper reading the vector into three locals (rows
// k+j+i or i+j+k) 182 (770 B: the x87 tail is then retail's exactly and only the first cross block differs); on it an
// orthonormal-up helper (staged or plain crosses), the aim copy inside it, its parameters swapped 182 each; the aim
// copied member by member in four orders 175 (768 B, float loads from the unit). Operand ranks of the first cross: up.i
// and forward.i are numbered at the 0xb9fc0 call, then forward.j, up.j, up.k and forward.k; retail's products need
// forward.j below up.i below forward.k, which no rank of an early-numbered up.i gives.
// M3 lane 8 r274 (fast with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0xc7840, 0x11f0d0 and 0x11df30; control 169 at 768/767 B,
// aligned 40/36/9 exact, stack-masked and masked; body unchanged). Rank reading: member symbols are numbered in three
// groups. Members named in this function's own text come first, in text order, wherever the statement stands; the first
// members of the three vectors come next, when the inlined cross binds their addresses (left.i, forward.i, up.i); the
// members the inlined cross reads through its pointers come last, by first read (up.j, forward.k, forward.j, up.k,
// left.j, left.k). Retail's twelve products need forward.j below up.i and left.i and forward.k above them, so in retail
// forward.j is named in the body's own text and forward.k is not. DIAGNOSTIC (not kept: a statement that does nothing):
// `real probe = forward.j;` between the aim copy and the first cross 26 (767/767 B, aligned 14/11/8), ahead of the aim
// copy 26, after the clamped block 20 (aligned 8/8/8: only the three forward terms of the x87 tail and its second final
// pop are left); `forward.i + forward.j` 26; `forward.i` alone 169; `forward.k` alone 186 (771 B); `forward.i +
// forward.j + forward.k` 167 (768 B); `forward.j + up.i + forward.k` 165 (768 B). HELD LEAD, a byte match in the fast
// and the plain check with all seven companions unchanged (0xc7840 491): that reference after the clamped block together
// with the local rows through a new `__forceinline` helper of this file that reads the direction into three locals i,
// j, k first (rows forward, left, up, each k + j + i; lane 5 r283's and lane 16 r228's 182 form), so that the transform's
// members are read only inside helpers. The helper alone 182 (770 B, aligned 28/27/3); the helper with the reference
// ahead of the first cross matches too. Not kept: the reference is a statement that does nothing. What the next round
// needs is the real statement that names forward.j (perhaps forward.i too) and not forward.k. Tried for it: the first
// cross written out k, j, i with the forward operands first 186 (773 B: written-out members are numbered right side
// first, then the target, so left.i lands above forward.k; no written-out cross can give retail's order); the first
// cross through the existing vector3f_assign 182 (774 B), both crosses through it 183 (774 B); `forward.j =
// unit->unknown168.j;` after the aim copy 174 (773 B); the local rows written into forward and the angles read from it
// 167 (768 B, the same code as naming all three members); on the helper form: the local in forward 182 (same code as
// the helper alone: a helper's reads are numbered after the crosses), the clamped direction in forward 191 (776 B), in
// the local 191 (776 B).
// M3 lane 7 r270 (fast with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0xc7840, 0x11f0d0 and 0x11df30; control 169 at
// 768/767 B; body unchanged). The real statement lane 8 r274 asked for is found: with the local rows written into
// `forward` through an inline (the direction read into i, j, k first, rows k + j + i), the yaw written in the body's
// own text on that vector (`angles.i = (real)atan2(forward.j, forward.i);`) and the pitch read through a pointer in
// a small inline (`return (real)atan2(v->k, sqrt(v->j * v->j + v->i * v->i));`), the function matches byte for byte
// in the fast screen and the fast check with all seven companions unchanged (0xc7840 491): the yaw names forward.j
// and forward.i in the body's text and nothing names forward.k. HELD, not kept: the rows inline is a second copy of
// this file's unit_vector_to_frame in another operand order (a twin, held at review even with a match), and the
// pitch inline and the written-out yaw are 0x11df30's two statements. Measured for one shared helper: the existing
// unit_vector_to_frame called here (forceinline or not; its own order, k + j + i or i + j + k through the pointer)
// 209 (681 B, x87 rows); unit_vector_to_frame itself rewritten with the three locals first (k + j + i or i + j + k,
// forceinline or not) matches this function but is then expanded in 0xc7840 (2490 B, 621) and costs matched 0xc60c0
// (376: its call of 0xc7840 changes). So the match here waits on 0xc7840 taking the locals-first helper inline
// (retail has no call there and is 2483 B against our 2453). Other forms on the rows inline: yaw and pitch both
// written out on `forward` 180 (770 B: forward.k is then named in the text); the rows inline alone, the local in
// `forward` or not, 182 (re-measured); on main's rows the yaw written out on the local with the pitch inline 169
// (same code as main: the local is not `forward`).
// M3 lane GD r2 (fast with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0xc7840, 0x11f0d0 and 0x11df30; control 169 at
// 768/767 B; body unchanged). Tried existing out-of-line helpers: function_1427f0 into local or forward 300/300
// (647 B, stays a call); function_142640 for the tail 232 (711 B, stays a call); both 353 (594 B). On main's rows:
// local matrix pointer 191 (776 B); local rows in `forward` with yaw inline and pitch reading `forward.n[2]` 167
// (768 B: array subscript still numbers offset +8 like `forward.k`). Diagnostic local pointers (`m = &matrix; v =
// &forward;`, not keepable): yaw on `forward` + pitch on `v->k` (direct sqrt or existing magnitude2d) 34/34 (773 B:
// matches every instruction through both crosses, 0x1420f0, the local rows, both atan2/sqrt and all four clamps,
// differing only in the x87 tail because `m->` still names matrix fields in this body); same with `forward.n[2]` 189
// (776 B); same with function_11df30(&angles, v) 191 (776 B). Confirms the match remains blocked on sharing one
// locals-first inverse-transform helper with 0xc7840 without breaking matched 0xc60c0 and obtaining `forward.j`/`.i`
// ahead of `forward.k` without splitting 0x11df30 or taking a local pointer.
// M3 lane 12 r229 (reduced-image screens with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0xc7840, 0x11f0d0 and 0x11df30;
// control 169 at 768/767 B, aligned 41 of 212; 0xc7840 491, aligned 464 of 611). The zero-length test as
// `!function_30bf0(&up)` 169 and the state pointer `byte const *` 169 (same code each). The shared to-frame helper of
// this file rewritten to read its vector into three locals first, with the local rows through it here (in place of the
// written-out rows), in its present operand order 182 (770 B, aligned 34), k + j + i 182, i + j + k 182 (the same code:
// this function's row orders come from the symbol ranks, not the spelling); the helper rewritten alone, rows left written
// out, 169 here. In every helper form 0xc7840 then expands the helper (as retail does, its loads all three components first,
// i + k + j) but takes `current` on the stack where retail and main take it in EDI (frame 0x8c, 621 at 2490 B, aligned
// 542), and matched 0xc60c0 drops to 376 at its call. So a shared locals-first helper needs 0xc7840's convention settled
// first; the match form (rows through a locals-first helper, the yaw on its result, the pitch through a pointer) stays held.
// M3 lane GA r69 (27 compiled untried fast trials across 2 batches with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0
// and 0x11df30 MATCH unless noted, 0xc7840 491 unless noted; control 169 at 768/767 B, +0x4a, fr 0x50; body unchanged):
// partial-preload `unit_vector_to_frame` called here: 2 locals (j/k 84 at 767 B, same returning `vector3f *`; i/j 84 at
// 768 B; i/k 83 at 768 B, mk 17-23, matching lines 123-214 including the full x87 tail) still breaks 0xc60c0 (281) and
// raises 0xc7840 (626-631); 1 local (k 180, j 180, i 178 at 767 B, either k+j+i or 0xc7840's term order) keeps 0xc60c0
// MATCH and recovers the exact x87 tail here but raises 0xc7840 (628-632); alias-safe `if (out == v)` 217/238 (0xc60c0
// 178, 0xc7840 696/693). On 0xcba50 alone (all peers MATCH, 0xc7840 491): reusing `left` (183, 774 B) or `up` (186,
// 774 B) for `local`; reusing `left` (with plain or `cross3f_staged` first cross) or `forward` for `clamped_direction`
// 169 each; `basis_dot_xzy` for local rows 262 (684 B, x87; 227 with `vector3f dir = *direction`; 260 into `forward`);
// `real_bounds const *limits`, shared `direction_from_angles` + `matrix_transform_vector`, in-place `direction`,
// reusing `local` with `matrix_transform_vector`, `memcpy(&forward, &unit->unknown168, ...)`, and early `matrix` + late
// `left` 169 each (same code); early `if (!clamped) return false;` 175 (767 B); `vector3f_assign(&local, ...)` 181 (770 B).
// M3 lane 5 r292 (fast with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0 and 0x11df30 MATCH, 0xc7840 491; control 169,
// aligned 41, masked 12). The aim copy through the existing 0xcb7e0 getter 227 (781 B, first +0x4: the copy goes
// through the call's out pointer), with both crosses staged 227; the direction's three components read ahead of the
// 0x1420f0 call 157 (770 B, a positional gain only: aligned 142, masked 36, and a read moved past a call, not kept); the
// local vector declared with up and forward 169 (same code); the angle pair declared with them 169 (same code).
// M3 lane 5 r293 (reduced-image screens with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0 and 0x11df30 MATCH, 0xc7840 491;
// control 169 at 768 B, aligned 41, masked 12): the extra byte is one more `movaps` copy in the second cross (3 B)
// against retail's second final `fstp st(0)` (2 B). `if (!enabled) return false;` ahead of the block 185 (767 B); the
// angle helper's rows i, k, j 181 (770 B, 0xc7840 493) and j, i, k 176 (767 B, the forward terms still `fld st(n);
// fmul [m]`, 0xc7840 495); the from-frame helper's rows with the left term first 169, with the forward term in the
// middle 169 (same code each). Body unchanged.
// M3 lane 14 r202 (fast screens with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0 and 0x11df30 MATCH, 0xc7840 491;
// control 169 at 768/767 B). The result flag declared ahead of the unit lookup 169; `left` declared with the two basis
// vectors 169; both 169 (same code each); the direction read through its pointer at each use in the local rows 262
// (682 B, x87 rows); the direction copied into a local vector and the rows read from it 228 (716 B). Body unchanged.
// M3 lane 8 r281 (fast screens with 0xc8290, 0xde190, 0x1fe120 and 0xc60c0 MATCH, 0xc7840 491; control 169): the up
// vector's length named before its zero test 169; `left` declared first, ahead of up and forward, at the enabled
// block's top 169; the transform declared at that block's top 169; the direction read into k, j, i in that order 169;
// the local vector declared ahead of the three direction reads 169 (the same code each). Body unchanged.
// M3 lane 14 r204 (fast screens with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0 and 0x11df30 MATCH, 0xc7840 491;
// control 169). The first cross through cross3f_staged 169; the clamp tests written with the angle first 169; both crosses
// with their operands exchanged (`cross3f(&forward, &up, &left); cross3f(&left, &forward, &up);`, the same up) 168, with
// the second staged 168, with the first staged 168 (768 B each: up.i is still loaded ahead of the aim copy, and the x87
// tail's forward terms and second final pop are unchanged). Body unchanged.
// M3 lane GD r18 (18 compiled fast trials across 2 batches with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0 and
// 0x11df30 MATCH, 0xc7840 491 unless noted; control 169 at 768/767 B, +0x4a, al 62, mk 12; body unchanged): local rows
// in k,j,i order 183 (770 B, al 84, mk 21: flips x87 tail to forward+left+up) and j,k,i order 169 (al 112, mk 35);
// written-out rows i+j+k, i+k+j, v-first, `matrix.rotation`, and staged `li/lj/lk` 169 each; both or second cross via
// `cross3f_staged`, `forward` declared before `up`, in-body from-frame, `unit_vector_from_frame` forward-first or
// 3-local, `real yaw/pitch` scalars (al 84), typed state struct, and reusing `up` for `clamped_direction` 169 each
// (same code); ternary `enabled`/`limits` 221 (783 B, breaks 0xde190 18, 0xc60c0 335, 0x1fe120 8); shared
// `unit_vector_to_frame` taking `matrix3x3 const *` with 3 locals 182 (770 B, mk 7, still breaks 0xc60c0 376 and
// raises 0xc7840 621).
// M3 lane GA r84 (18 compiled fast trials across 2 batches with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0 and
// 0x11df30 MATCH, 0xc7840 491 unless noted; control 169 at 768/767 B, +0x4a; body unchanged): shared
// `unit_vector_to_frame` with 3 locals as `(frame, v, out)` 182, returning `vector3f *` 182, or with `frame->scale !=
// 1.0f` 204 all still inline into 0xc7840 (621/621/741) and break 0xc60c0; const-ref cross 169; by-value cross return
// 284 (855 B; on 3-local to-frame 287); `b->j`-first `k`-row cross on 3-local to-frame 182; same-TU `static inline`
// angles helper on `forward` + 3-local to-frame 182 (same as cross-TU 0x11df30); by-value angles on `forward` 222
// (805 B); header `direction_from_angles` + `matrix_transform_vector` on 3-local to-frame 182; `vector3f_assign` aim
// copy 173 (767 B; on 3-local to-frame 176); `TEST_FIELD_BIT` enabled 169; aggregate `clamped_direction` 169; `memcpy`
// aim copy on 3-local to-frame 182; `magnitude2d` pitch 169 (180 on 3-local to-frame + `forward`); renamed vectors on
// 3-local to-frame 182.
// M3 lane GC r22 (15 compiled untried fast trials across 2 batches with 0xc8290, 0xde190, 0x1fe120, 0xc60c0, 0x11f0d0
// and 0x11df30 MATCH, 0xc7840 491 unless noted; control 169 at 768/767 B, +0x4a, al 41, mk 12; body unchanged):
// separate `vector3f aim` inside `if (looking)` (`forward = aim` before/after `0x11d000`) 212/215 (790/785 B, +0x2);
// `local` written into `forward` with `function_11df30(&angles, &forward)` 167 (mk 30; + swapped cross operands 171);
// `vector3f_scale` + `vector3f_add_scaled` tail (up-first or forward-first) 169/169 (same code); stepwise local rows
// 169 (same code); `real dir[3]` 169 (al 53); `vector3f const *aim` copy 178 (775 B); `point2f angles` 169 (same code);
// shared `unit_vector_from_frame` stepwise up-first 169 (`0xc7840` 483), stepwise forward-first 183 (770 B, `0xc7840`
// 493), caching `frame->forward` 169 (`0xc7840` 499), via `vector3f_scale`+`vector3f_add_scaled` 169 (`0xc7840` 487),
// via `matrix3x3 const *rot` 169 (`0xc7840` 494).
// M3 lane 4 r316 (fast screens with 0xc60c0, 0x1faf80, 0x1e5af0 and 0x1faa20 MATCH and 0xc7840 491 unless noted;
// control 169 at 768/767 B, +0x4a): MATCH with the shared to-frame helper reading its vector into three locals first,
// called here into `forward`, then `atan2(forward.j, forward.i)` for the yaw and a one-line inline pitch helper, but
// the three-local helper moves 0xc7840's current vector off EDI (0xc7840 621) and costs 0xc60c0 376, 0x1faf80 175 and
// 0x1e5af0 40 (held lead); the same call on the two-row helper 209 (681 B, the helper stays a call); the helper's row
// order written out here into `local` or `forward` (with 0x11df30, with both atan2 forms, with the angles and clamped
// vectors declared ahead of the three reads) 169/167/167/167/167 (first difference still at the cross products);
// 0xc7750 in its own `/Ob1` file in its matching three-phase form keeps 0xc7840's register convention only together
// with the angle, speed and offset pairs in 0xc7840 (0xc7750 MATCH, 0xc7840 629, all four callers MATCH; held lead),
// and the three-local helper on top of that still costs all four callers (0xc7840 606-609, 0xc60c0 173). Body
// unchanged.
// M3 lane 15 r206 (fast screens with 0xc60c0, 0x11df30 and 0x23bd70 MATCH and 0xc7840 491; control 169 at 768/767 B,
// +0x4a): one to sixteen unused locals 169 each; dead reads of `forward.i` and `forward.j` after the rows (diagnostic
// only) 20 at 767 B with both crosses retail's, of `forward.k` alone 186, of all three 167, so retail's text names the
// first two members and not the third. The rows through the existing in-place unrotate helper 0x23bd70 on a
// copy in a new local 195 (774 B), on `forward` 191; that with the yaw written on `forward` and a one-line inline pitch
// 133 (771 B, aggregate copy through integer moves); the rows written here into `forward` through vector3f_assign 25
// (767 B, the matrix members named: first row's sum order and the x87 tail differ); the copy through vector3f_assign
// from the direction's members 17, from named i/j/k locals 15 (and with those declared k, j, i or j, k, i 15 each), as
// three member stores 180 (770 B). The in-place helper reuses `forward`'s member symbols for input and output, so the
// transform block has five candidates of two to four refs where the matching form has three of four refs; that is the
// remaining 15. Lead not kept (new one-caller pitch inline and the angle helper's statements by hand, no match). Body
// unchanged.
// @retail 0xcba50
bool __stdcall function_cba50(long unit_index, vector3f *direction, bool looking)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *state = (byte *)unit + unit->unknown33e;
	bool clamped = false;
	bool enabled;
	real const *limits;

	if (looking)
	{
		enabled = (state[0] >> 6) & 1;
		limits = (real const *)(state + 0x14);
	}
	else
	{
		enabled = (state[0] >> 5) & 1;
		limits = (real const *)(state + 4);
	}
	if (enabled)
	{
		vector3f up;
		vector3f forward;

		function_b9fc0(unit_index, &forward, &up);
		if (looking)
		{
			vector3f left;

			forward = unit->unknown168;
			cross3f(&up, &forward, &left);
			cross3f(&forward, &left, &up);
			if (function_30bf0(&up) == 0.0f)
			{
				function_30bf0(function_11d000(&forward, &up));
			}
		}
		transform4x3f matrix;
		function_1420f0(&matrix, g_468788, &forward, &up);
		unit_vector_to_frame(&forward, &matrix, direction);
		vector2f angles; /* the yaw in i, the pitch in j */

		angles.i = (real)atan2(forward.j, forward.i);
		angles.j = unit_vector_pitch(&forward);

		if (limits[0] > angles.i)
		{
			angles.i = limits[0];
			clamped = true;
		}
		else if (angles.i > limits[1])
		{
			angles.i = limits[1];
			clamped = true;
		}
		if (limits[2] > angles.j)
		{
			angles.j = limits[2];
			clamped = true;
		}
		else if (angles.j > limits[3])
		{
			angles.j = limits[3];
			clamped = true;
		}
		if (clamped)
		{
			vector3f clamped_direction;

			unit_direction_from_angles(&clamped_direction, angles.i, angles.j);
			unit_vector_from_frame(direction, &matrix, &clamped_direction);
		}
	}
	return clamped;
}

/* where a unit's view or weapon is: its aim (when asked, the unit's own),
   a point projected onto the aim line from its center, moved by offsets
   along the aim and its left and up, then held clear of the world from
   its center; and its root object's velocity */
// Parameter order: retail's one caller sets aim (EAX) before point (ECX), so point is declared ahead of aim; and the
// first cross product reads world-up.k ahead of aim.i, which the compiler's operand ranking gives only with aim sixth
// from the end of the list (as seventh it ranks aim.i above world-up.k). The unit index leads, as in the file's other
// unit functions.
// @retail 0xc8290
void __stdcall function_c8290(long unit_index, point3f *point, vector3f *aim, vector3f *velocity, real const *offsets,
	bool project, bool use_aim, bool clip)
{
	s_unit *unit = UNIT_GET(unit_index);
	point3f center;

	if (project || clip)
	{
		function_cafc0(unit_index, &center);
	}
	if (use_aim)
	{
		*aim = unit->unknown168;
	}
	if (project)
	{
		vector3f offset;

		vector3d_from_points3d(&center, point, &offset);
		vector3f_add_scaled((vector3f const *)&center, aim, dot3f(aim, &offset), (vector3f *)point);
	}
	if (offsets)
	{
		vector3f left;
		vector3f up;

		cross3f_staged(g_4687b0, aim, &left);
		if (function_30bf0(&left) == 0.0f)
		{
			left = *g_4687ac;
		}
		cross3f_staged(aim, &left, &up);
		function_30bf0(&up);
		vector3f_add_scaled((vector3f const *)point, aim, offsets[0], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &left, offsets[1], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &up, offsets[2], (vector3f *)point);
	}
	if (clip)
	{
		point3f clipped;
		long ignore_index = function_baf40(unit_index);

		if (function_16a7c0(&center, point, ignore_index, NONE, &clipped))
		{
			*point = clipped;
		}
	}
	long root_index = NONE;
	for (long index = unit_index; index != NONE; index = UNIT_GET(index)->parent_index)
	{
		root_index = index;
	}
	function_ba1d0(root_index, velocity, 0);
}

void rotate_direction(vector3f *vector, vector3f const *axis, real sine, real cosine); /* forced inline in src/unknown_1eb8a0.cpp */

/* the unit's wandering direction: its actor's (else the default vector)
   turned about the world's up by the angle +0x2d8, which drifts by a
   random turn rate (+0x2dc) kept away from its limits */
// Matched (58 -> 0): the four limits and the two unity caps go through the MIN macro, the sums come before the pair of
// tests, the two random turns are function_259d0's, and the turn rate, the sine and the cosine are named. The macro's
// parentheses matter: c2 numbers a parenthesised float expression apart, and that number decides which memory operand
// of a later product is loaded. The same body without the macro (plain comparisons and assignments) is 6: the turn
// rate's add loads the field, where retail adds the field to the turn.
// @retail 0xd0080
void function_d0080(long unit_index, vector3f *direction)
{
	s_unit *unit = UNIT_GET(unit_index);
	bool from_actor = false;

	if (unit->actor_index != NONE && function_1e3370(unit->actor_index, direction))
	{
		from_actor = true;
	}
	else
	{
		*direction = *g_4687a8;
	}
	real high = 1.0f;
	real low = 1.0f;
	if (from_actor)
	{
		real above = 0.7853982f - unit->unknown2d8;
		real below = unit->unknown2d8 + 0.7853982f;

		high = MIN(high, above * 4.2441316f);
		low = MIN(low, below * 4.2441316f);
	}
	real above = 6.2831855f - unit->unknown2dc;
	real below = unit->unknown2dc + 6.2831855f;

	high = MIN(high, above * 0.53051645f);
	low = MIN(low, below * 0.53051645f);
	real turn;
	if (low > high)
	{
		if (-1.0f > high)
		{
			turn = -0.62831855f;
		}
		else
		{
			turn = function_259d0(&g_4e7408->unknown0, __FILE__, __LINE__, -0.62831855f, MIN(1.0f, high) * 0.62831855f);
		}
	}
	else if (-1.0f > low)
	{
		turn = 0.62831855f;
	}
	else
	{
		turn = function_259d0(&g_4e7408->unknown0, __FILE__, __LINE__, MIN(1.0f, low) * -0.62831855f, 0.62831855f);
	}
	real turn_rate = unit->unknown2dc + turn;
	unit->unknown2dc = turn_rate;
	unit->unknown2d8 += g_510c54->rate * turn_rate;
	if (-3.1415927f > unit->unknown2d8)
	{
		unit->unknown2d8 += 6.2831855f;
	}
	else if (unit->unknown2d8 > 3.1415927f)
	{
		unit->unknown2d8 -= 6.2831855f;
	}
	real sine = (real)sin(unit->unknown2d8);
	real cosine = (real)cos(unit->unknown2d8);

	rotate_direction(direction, g_4687b0, sine, cosine);
}

/* the best seat for the unit to enter among the object's and its riders'
   seats (0xc8a40): one it can reach (0xc6fb0) with an entry animation
   (0xc7160) its animation graph has, ranked by 0xc92c0's priority and
   then distance (non-driver seats count half again as far once a
   driver's seat is found) */
// @retail 0xc8bb0
void function_c8bb0(long unit_index, long vehicle_index, long *object_index, short *seat_index, short *priority,
	real *distance, bool *flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit *vehicle = UNIT_GET(vehicle_index);
	s_object_seat seats[0x40];
	short count = 0;

	function_c8a40(vehicle_index, seats, &count, 0x40);
	if (unit->unknown13c != NONE && TEST_FIELD_BIT((vehicle->flags_134 >> 12) & 1))
	{
		return;
	}
	short entry_count = count;
	for (short i = 0; i < entry_count; i++)
	{
		s_object_seat *entry = &seats[i];
		long candidate_index = entry->object_index;
		s_unit *candidate = UNIT_GET(candidate_index);

		if (unit->unknown13c != NONE && TEST_FIELD_BIT((candidate->flags_134 >> 12) & 1))
		{
			continue;
		}
		s_unit_seat_definition *definition = entry->definition;
		short seat = entry->seat_index;
		if (!(unit->unknown13c == NONE && !TEST_FIELD_BIT((*(dword *)&definition->flags >> 17) & 1) ||
			unit->unknown13c != NONE && !TEST_FIELD_BIT((*(dword *)&definition->flags >> 16) & 1)))
		{
			continue;
		}
		if (!function_c6fb0(candidate_index, unit_index, seat))
		{
			continue;
		}
		point3f marker_position;
		point3f entry_position;
		if (function_c7160(unit_index, seat, candidate_index, (long)&marker_position, (long)&entry_position) == NONE)
		{
			continue;
		}
		real dx = unit->unknown030.x - entry_position.x;
		real dy = unit->unknown030.y - entry_position.y;
		real dz = unit->unknown030.z - entry_position.z;
		real entry_distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
		dx = unit->unknown030.x - marker_position.x;
		dy = unit->unknown030.y - marker_position.y;
		dz = unit->unknown030.z - marker_position.z;
		real marker_distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
		real nearest = entry_distance > marker_distance ? marker_distance : entry_distance;

		if (TEST_FIELD_BIT((*(dword *)&definition->flags >> 9) & 1) && candidate->unknown248 == NONE)
		{
			continue;
		}
		long label = definition->label;
		if (label == NONE || !function_1cb920(UNIT_ANIMATION(UNIT_GET(unit_index)), label))
		{
			continue;
		}
		long blocker_index = NONE;
		bool blocked_by_driver = false;
		short rank;
		if (function_c92c0(unit_index, candidate_index, seat, &blocker_index, &blocked_by_driver))
		{
			rank = blocked_by_driver ? 3 : 2;
		}
		else
		{
			if (blocker_index == NONE)
			{
				continue;
			}
			s_unit *blocker = UNIT_GET(blocker_index);
			if (blocker->actor_index == NONE || !function_1c9500(unit_index, blocker->actor_index, 0))
			{
				continue;
			}
			rank = 1;
		}
		if (rank <= 0)
		{
			continue;
		}
		bool driver = TEST_FIELD_BIT((*(dword *)&definition->flags >> 2) & 1);
		real scale = 1.0f;
		if (*flag && !driver)
		{
			scale = 1.5f;
		}
		if (*seat_index == NONE || rank > *priority || *distance > scale * nearest)
		{
			*object_index = candidate_index;
			*seat_index = seat;
			*priority = rank;
			*distance = nearest;
			*flag = driver;
		}
	}
}

/* one of the unit's four recent damage sources (+0x2f0, 0x10 bytes each) */
struct s_unit_damage_source
{
	long time;
	real amount;
	long object_index;
	long player_index;
};

#define UNIT_DAMAGE_SOURCES(unit) ((s_unit_damage_source *)((byte *)(unit) + 0x2f0))

/* records damage the unit took from a player or object (adding to its
   entry, else filling a free one or replacing the least recent of those
   but the largest); when asked, counts a hit from an ally against the
   unit or vehicle seat responsible (betrayal, reset after four seconds) */
// MiniMax H (11-12): the threshold test now compares the short count against a short limit, so it is a
// 16-bit compare as in retail (31 -> 13, 855 bytes against retail's 854); what was left was the first loop's
// add (ours loads the source amount and adds the incoming amount, retail copies the incoming amount and
// adds the source amount) and the two branch targets that follow it. Nine forms of that add (the two
// operand orders, the addend in a local, the pointer to the amount field, the time store before the amount
// store and the cast) all compile to the same bytes here. The order is reached by taking the damage source
// entry itself through a pointer - `s_unit_damage_source *source = &UNIT_DAMAGE_SOURCES(unit)[i];` with the
// amount read and written as `source->amount` - so the entry's amount is added to the incoming amount with
// retail's operand order and the flag load lands where retail puts it: the function matches retail byte for
// byte.
// score 0 (was 31; earlier 129, 140, 313): matches retail: the first loop takes the damage source entry
// through its own pointer, so the amount is added to the entry's stored amount with retail's operand order
// (the incoming amount copied into the register and the entry's amount added to it) and the flag load falls
// where retail puts it. Earlier loop and responsible-source differences (all closed by that pointer form):
// score 31 (was 31; earlier 129, 140, 313): 857/854 bytes; the first accumulation's load order
// and the final short comparison remain. Earlier loop and responsible-source differences:
// retail keeps the largest source's index in EDX and the slot in EAX where ours has them the other
// way round (it widens the index once, `movsx edx, dx`; ours copies it to a long, `kept`, which
// gives that widening but in the other register), and retail holds NONE in EBP for the team, player,
// unit and seat compares (`or ebp, -1`) where ours compares against -1. The datum lookup of the
// object also differs by one register. Behaviour fixes in this version: the largest amount is
// kept, not the smallest (retail's comiss order), and the team test takes the unit's team first.
// Tried: largest declared first 200 (index lands in EDI); slot not reset to NONE before the
// slot-0 test 231; largest tested directly as a short 191; `slot = largest != 0 ? 0 : NONE` 211;
// the seat NONE test inside each type arm 146; the seat index set by an if/else 140.
// Round 3 of #1049 (retail walk: no logic difference found; the callee, its arguments and every field agree):
// what keeps the score is the constant -1. Retail hoists NONE into EBP for the second half (`or ebp, -1` after
// the notify test; the team, player, player-unit and both seat tests compare against EBP; the object test and
// the two tail tests use an immediate where EBP is reused), puts the objects pool in EDI and the header in EBP,
// and keeps the seat test in each type arm (two `cmp ecx, ebp`) with one shared lookup. Ours compares every
// test with an immediate, merges the two seat tests after the ternary, and takes the pool in EBP. Nothing
// triggered the hoist: seat test in each arm of an if/else (the compiler merges them again) 146, an extra
// `responsible_index != NONE` 150 (858 bytes), `responsible_index` uninitialised 140, the whole betrayal part
// nested under `if (notify && team != NONE && ...)` 140. Every second-half change below also flips the first
// loop's `total += amount` to `movss xmm1, [src]; addss xmm1, amount` (retail: movaps then addss with the
// source), so its score is not comparable: `largest` kept as a short with no `kept` (16-bit compares) 191;
// `(long)largest` casts 191; `kept` declared before `largest` 140; the threshold compare cast to short
// (`cmp cx, bx` as retail, instead of ours movsx + 32-bit) 146; the pool cached in a local, `objects` (lands in
// EDI as retail) 146; that with the object path's unit in its own `s_unit *object_unit = 0` assigned to
// `responsible` after the header test (gives retail's `xor esi, esi` / `test esi, esi` shape) 146 at 848 bytes,
// also 146 and 854 bytes without the pool local. Not kept: none lowers the score. Largest-block residual: retail
// keeps `slot` live in EAX across the block so `largest` takes EDX and widens in place (`movsx edx, dx`).
// Round 144 (m3 lane 7): 140 -> 129 with the largest search and the oldest-other choice as two plain loops over the four
// sources (main's `slot = NONE;` kept between them): VC hoists the loop-invariant widening of `largest` into EDX, and
// the whole first half now matches retail. Without the `slot = NONE;` 229; short counters 342. On the loops: object
// index assigned before the header lookup 135; seat test and lookup in each type arm 135 (our compiler merges both
// tests); short threshold 135; both of the first two 143; the objects pool in a local at the top of the second half 135
// (pool in EDI as retail, still no NONE register), after the player lookup 140. Left: retail's NONE in EBP (`or ebp, -1`
// before the team test and again before the seat tests), the header in EBP, the seat test per arm, `cmp cx, bx`.
// Round 232 (m3 lane 3): 129 -> 31 with three changes together: the object path through the existing type-checked
// getter function_badc0 (alone 142 at 846 bytes, aligned 41 -> 33); the seat test and lookup in each type arm (with it
// 137); the unit lookups through the field read at each use, seat arms (135, 854 bytes, arms no longer merged) and player
// path (31: NONE now in EBP, pool EDI, header EBP as retail). Left (31, 857 bytes): the threshold compare, ours
// `movsx ecx, cx; cmp ecx, ebx`, retail `cmp cx, bx`; and the first loop's add, ours `movss xmm1, [eax]; addss xmm1,
// xmm0`, retail `movaps xmm1, xmm0; addss xmm1, [eax]`. The limit as a one-use named short before the test gives the
// 16-bit compare: 13 (855 bytes), not kept (one-use local, width only). The add order follows whole-function numbering:
// the compile-only harness reproduces it (main's body and the per-arm form without the field reads give retail's order,
// each later change flips it). Measured under LTCG, same code: `+=` in place of the total copy; the limit inside an
// `if (g_4f55d0->active)` block. Harness screens only, the add stays ours: `total = source + amount`, `amount + source`,
// a pointer to the source entry, the time store first, found declared before now, `last` read at each use, the player
// as a typed player datum, the notify return without braces (found stored first changes other code). Also: the
// player's unit index assigned alone then looked up after its own NONE test 142.
// Round 234 (m3 lane 3), each on the one-use short limit (13): the damage sources as a real member array of s_unit
// in place of the byte pad and cast 13 (same code); the time global read at each use 54; `(short)(c ? 5 : 3)` 13;
// `c ? (short)5 : (short)3` 13; `short const limit` 13; `c == NONE ? 3 : 5` 13; `short limit = 3; if (c) limit = 5;`
// before the active test 59 and as if/else 71; inside `if (g_4f55d0->active)` with `limit = 3; if (c) limit = 5;` 24
// (the add takes retail's order, but the limit is a branch where retail has setne/lea), with `limit <= count` 24,
// if/else 60, `limit = 5; if (c == NONE) limit = 3;` 36, `limit += 2` 36, `long limit` 31. Re-measured under LTCG:
// `total = amount + source` 13, found declared first 13, `last` read at each use 13. In the harness only the second
// half's code moves the add (spellings, operand sides, nested early returns and dummy stores do not).
// Native source/free-slot cursors 35/35; updated count used for store/test 34;
// complete expiry/admission predicates 31/31; selected threshold tests 52;
// separate three/five-hit cases 49; separate second clock value 31.
// NOT kept: ties or regressions; original body restored.
// @retail 0xca700
void __stdcall function_ca700(long unit_index, real amount, short type, bool notify, long player_index, short team,
	long object_index, byte flag)
{
	s_unit *unit = UNIT_GET(unit_index);
	long now = g_510c54->game_time;
	bool found = false;

	for (long i = 0; i < 4; i++)
	{
		if ((player_index != NONE && UNIT_DAMAGE_SOURCES(unit)[i].player_index == player_index) ||
			(object_index != NONE && UNIT_DAMAGE_SOURCES(unit)[i].object_index == object_index))
		{
			s_unit_damage_source *source = &UNIT_DAMAGE_SOURCES(unit)[i];
			real total = amount;

			total += source->amount;
			source->amount = total;
			UNIT_DAMAGE_SOURCES(unit)[i].time = now;
			unit->unknown330[i] = flag;
			found = true;
		}
	}
	if (!found)
	{
		short slot = NONE;

		for (long i = 0; i < 4; i++)
		{
			if (UNIT_DAMAGE_SOURCES(unit)[i].time == NONE)
			{
				slot = (short)i;
				break;
			}
		}
		if (slot == NONE)
		{
			short largest = 0;

			for (long i = 1; i < 4; i++)
			{
				if (UNIT_DAMAGE_SOURCES(unit)[i].amount > UNIT_DAMAGE_SOURCES(unit)[largest].amount)
				{
					largest = (short)i;
				}
			}
			slot = NONE;
			for (long i = 0; i < 4; i++)
			{
				if (i != largest && (slot == NONE || (dword)UNIT_DAMAGE_SOURCES(unit)[i].time < (dword)UNIT_DAMAGE_SOURCES(unit)[slot].time))
				{
					slot = (short)i;
				}
			}
		}
		UNIT_DAMAGE_SOURCES(unit)[slot].object_index = object_index;
		UNIT_DAMAGE_SOURCES(unit)[slot].player_index = player_index;
		UNIT_DAMAGE_SOURCES(unit)[slot].amount = amount;
		UNIT_DAMAGE_SOURCES(unit)[slot].time = now;
		unit->unknown330[slot] = flag;
	}
	if (!notify || team == NONE || !function_1df560(unit->unknown138, team))
	{
		return;
	}
	long responsible_index = NONE;
	s_unit *responsible = 0;
	byte *player = datum_get_inlined(g_4e8c24, player_index);
	if (player && *(long *)(player + 0x2c) != NONE)
	{
		responsible_index = *(long *)(player + 0x2c);
		responsible = UNIT_GET(*(long *)(player + 0x2c));
	}
	if (!responsible)
	{
		responsible_index = object_index;
		responsible = (s_unit *)function_badc0(object_index, 3);
		if (!responsible)
		{
			return;
		}
	}
	if (type == 9)
	{
		if (responsible->unknown248 != NONE)
		{
			responsible_index = responsible->unknown248;
			responsible = UNIT_GET(responsible->unknown248);
		}
	}
	else if (responsible->unknown24c != NONE)
	{
		responsible_index = responsible->unknown24c;
		responsible = UNIT_GET(responsible->unknown24c);
	}
	if (TEST_FIELD_BIT(((s_unit_flags_10a_view *)&responsible->flags_10a)->bit2))
	{
		return;
	}
	long last = responsible->unknown2ec;
	now = g_510c54->game_time;
	if (last == NONE || (now - last) * g_510c54->rate > 4.0f)
	{
		responsible->unknown2ea = 0;
	}
	responsible->unknown2ea++;
	responsible->unknown2ec = now;
	if (g_4f55d0->active &&
		responsible->unknown2ea >= (short)(UNIT_GET(responsible_index)->unknown13c != NONE ? 5 : 3))
	{
		responsible->unknown2ea = 0;
	}
}

/* the unit's seat acceleration: from where its camera sits (0xd1080) this
   tick and the last, in the camera's frame scaled by its data; sets flag
   25 (and, seated, flag 26) when it passes the data's limits; then eases
   the smoothed copy at +0x288 toward it */
// @retail 0xce0c0
void function_ce0c0(long unit_index)
{
	s_unit *unit = unit_at_masked_index(unit_index);
	transform4x3f matrix;
	s_unit_camera_data camera;

	bit_vector_set(&unit->flags_134, 26, false);
	bit_vector_set(&unit->flags_134, 25, false);
	bool still = TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2) &&
		(unit_at_masked_index(unit_index)->type != 0 || !function_e4050(unit_index));
	if (function_d1080(unit_index, &matrix, &camera) && !still)
	{
		real ticks = g_510c54->field_2_3;
		vector3f velocity;
		vector3f acceleration;
		vector3f left;

		cross3f_staged(&matrix.up, &matrix.forward, &left);
		velocity.i = (matrix.position.x - unit->unknown270.x) * ticks;
		velocity.j = (matrix.position.y - unit->unknown270.y) * ticks;
		velocity.k = (matrix.position.z - unit->unknown270.z) * ticks;
		acceleration.i = (velocity.i - unit->unknown27c.i) * ticks;
		acceleration.j = (velocity.j - unit->unknown27c.j) * ticks;
		acceleration.k = (velocity.k - unit->unknown27c.k) * ticks;
		unit->unknown294.i = dot3f(&matrix.forward, &acceleration) * camera.unknown00;
		unit->unknown294.j = dot3f(&left, &acceleration) * camera.unknown04;
		unit->unknown294.k = dot3f(&matrix.up, &acceleration) * camera.unknown08;
		real forward = (real)fabs(unit->unknown294.i);
		real sideways = (real)fabs(unit->unknown294.j);
		real vertical = (real)fabs(unit->unknown294.k);
		real limit = camera.unknown0c;

		if (limit > 0.0f && (forward > limit || sideways > limit || vertical > limit))
		{
			bit_vector_set(&unit->flags_134, 25, true);
		}
		limit = camera.unknown10;
		if (limit > 0.0f && unit->parent_index != NONE && unit->parent_seat_index != NONE &&
			(g_4e6948->state != 2 || !function_138880()) &&
			(forward > limit || sideways > limit || vertical > limit))
		{
			bit_vector_set(&unit->flags_134, 26, true);
		}
		unit->unknown270 = matrix.position;
		unit->unknown27c = velocity;
	}
	else
	{
		unit->unknown294.k = 0.0f;
		unit->unknown294.j = 0.0f;
		unit->unknown294.i = 0.0f;
	}
	real keep = 0.7f;
	real take = 0.3f;
	if (TEST_FIELD_BIT((unit->flags_134 >> 28) & 1))
	{
		keep = 0.95f;
		take = 0.05f;
		bit_vector_set(&unit->flags_134, 28, false);
	}
	unit->unknown288.i = unit->unknown288.i * keep + unit->unknown294.i * take;
	unit->unknown288.j = take * unit->unknown294.j + keep * unit->unknown288.j;
	unit->unknown288.k = unit->unknown288.k * keep + unit->unknown294.k * take;
}

/* outside mode 4, damages around the unit by type: 1 and 2 use the
   definition's +0x180 and +0x188; otherwise its +0x168, an actor's
   override, a seat group's +0x170 or the weapon's +0x190; from its
   marker 0x500000a (type 0, when clear of the world), slightly above its
   center (type 1) or its center; then plays the impact sounds of what it
   hit */
// @retail 0xcf040
void function_cf040(long unit_index, short type)
{
	/* a volatile read of the mode: retail loads it into a register first, which sets the operand order
	   of the unit lookup below */
	char mode = *(char volatile *)&g_4e6948->mode;

	if (mode == 4)
	{
		return;
	}
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	long damage_definition_index;

	switch (type)
	{
	case 1:
		damage_definition_index = *(long *)(definition + 0x180);
		break;
	case 2:
		damage_definition_index = *(long *)(definition + 0x188);
		break;
	default:
		damage_definition_index = *(long *)(definition + 0x168);
		if (unit->actor_index != NONE)
		{
			byte *actor_definition = (byte *)function_1e5240(unit->actor_index);

			if (actor_definition && *(long *)(actor_definition + 0xc8) != NONE)
			{
				damage_definition_index = *(long *)(actor_definition + 0xc8);
			}
		}
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_seat_definition *seat =
				&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];

			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1))
			{
				damage_definition_index = *(long *)(definition + 0x170);
			}
		}
		else
		{
			long weapon_index = function_cbd50(unit_index, UNIT_GET(unit_index)->current_weapon_index);

			if (weapon_index != NONE)
			{
				byte *local_67e06b = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));

				if (TEST_FIELD_BIT((*(dword *)(local_67e06b + 0x12c) >> 15) & 1))
				{
					damage_definition_index = *(long *)(local_67e06b + 0x190);
				}
			}
		}
		break;
	}
	if (damage_definition_index == NONE)
	{
		return;
	}
	vector3f forward = unit->forward;
	point3f point;
	switch (type)
	{
	case 1:
		function_b9dd0(unit_index, &point);
		point.x += g_4687b0->i * 0.1f;
		point.y += g_4687b0->j * 0.1f;
		point.z += g_4687b0->k * 0.1f;
		break;
	case 0:
	{
		s_object_marker marker;

		if (function_b8d30(unit_index, 0x500000a, &marker, 1, false) == 1)
		{
			byte collision[0x5c];

			point = marker.matrix.position;
			forward = marker.matrix.forward;
			*(short *)(collision + 0x24) = NONE;
			if (function_16a040(0x3480000f, &unit->unknown030, &point, unit_index, NONE,
				(s_collision_result_1697c0 *)collision))
			{
				point = unit->unknown030;
			}
			break;
		}
	}
	/* fall through */
	default:
		point = unit->unknown030;
		break;
	}
	{
		s_type_1e6529 damage;

		damage.material_index = NONE;
		function_d6660(&damage, damage_definition_index);
		object_get_root_location(unit_index, (s_location *)&damage.unknown1c);
		object_get_damage_owner(unit_index, &damage.owner);
		damage.position = point;
		damage.origin = unit->unknown030;
		*(byte *)&damage.unknown84 = 3;
		damage.unknown18 = unit_index;
		damage.cone_direction = forward;
		long hit_index = function_d6c80(&damage, unit_index);
		if (hit_index != NONE)
		{
			short material_type;

			damage.material_index = *function_1886d0(hit_index, &material_type);
		}
		long material_index = *(long *)&damage.material_index;
		if (function_188690(c_type_47f957((short)material_index)))
		{
			function_ceee0(unit_index, damage_definition_index, c_type_47f957((short)material_index), &point, g_4687b0);
		}
	}
}

// MiniMax G (11-13): no lower score (1): the whole difference is still the base and index order of the header read
// inside the weapon loop (ours [eax+edi+8], retail [edi+eax+8]). This round added five more spellings of that read -
// the unit in a local, the byte-pointer sum, the header array in a local, the index term first as an integer sum and
// the unit in a local together with the sum - and they score 303, 1, 1, 1 and 303; the three that keep the body at
// retail's length also keep our operand order. A 300 second permuter run over this body (2 tries) found nothing
// below 1, so the body stands.
// MiniMax A (11-12): no new form, no lower score (1): the single difference is still the operand order of the weapon index read (ours [eax + edi + 8] against retail [edi + eax + 8]); retail own matched 0xe9370 emits both orders for the same unit-header lookup, so the order is not a fixed convention of one macro and the spellings tried earlier do not reach it. The body stands.
/* whether the unit may enter the vehicle's seat: not its own, allowed for
   players or AIs (bits 16, 17), its weapons fit (bits 2, 3), the seat
   free, its seat group's partner friendly and willing, no enemy riding
   (outside state 2), and for players a clear line to the vehicle; also
   the seat's occupant and whether the seat is grouped */
// MiniMax E (11-16): matches (score 0): the weapon loop's header read now takes the byte offset as the address base and the pool data as the index, as in retail - the pool copied into a local of its own, with both reads written through it and no intermediate holder pointer.
// MiniMax E (11-16): no new form, no lower score (1): the one difference left is still the base and index order of the
// weapon loop's header read (ours [eax+edi+8], retail [edi+eax+8]); this round's spellings - the lookup as a byte
// pointer sum on the pool data, as a long sum with the offset first and with the data first, as a header array in a
// local, with the offset in a local of its own and through the masked-index helper - all compile to the same bytes,
// so the order still does not follow from the source and the body stands.
// MiniMax E (11-15): no new form, no lower score (1): the weapon loop's header lookup still takes the pool data as the address base where retail takes the byte offset; the byte-arithmetic, offset-first and pointer-to-header spellings compile to the same bytes, and a 203 s permuter run (18 tries) stays at 1.
// MiniMax E (11-14): no new form, no lower score (1): the only difference left in the whole body is still the base and
// index order of the weapon loop's header read (ours [eax+edi+8], retail [edi+eax+8]); the offset hoisted into a local
// of its own and used at both lookups, the lookup written as a byte pointer sum and the offset-first integer sum all
// compile to the same bytes, and hoisting the offset to the top of the function moves the prologue (23), so the body stands.
// MiniMax D (11-14): no new form, no lower score (1): the whole body still agrees except the weapon loop header read, whose base and index order is the other way round (ours [eax+edi+8], retail [edi+eax+8]); the cast deref of the element address at offset eight, the offset-first integer sum and the masked-index helper all keep our order.
// MiniMax H (11-12, third pass): no new form, no lower score (1); the only difference left in the whole body is the
// base and index order of the header read inside the weapon loop (ours [eax+edi+8], retail [edi+eax+8]). This round
// added the index term first and the pool first as integer sums, the byte-pointer sum, the element pointer with the
// unit field, the element pointer cast, the pool in a local at the top of the function (at both lookups and at the loop
// lookup only), the masked index in a local at the top, the element pointer in a local at the top, and the same
// spellings on the first lookup: the two integer sums make the compiler materialise the address (lea eax, [eax+edi+8])
// instead of folding it into the load, and the locals at the top of the function move the whole register plan (238 to
// 292), so the base and index order still follows neither the spelling nor the site.
// MiniMax H (11-12, second pass): no new form, no lower score (1); the only difference left in the whole body is the
// base and index order of the header read inside the weapon loop (ours [eax+edi+8], retail [edi+eax+8]). This round
// added eight more spellings of that read (the element pointer, the pool in a local, the byte-pointer arithmetic, the
// element pointer then the byte field, the slot in a local, the scaled slot in a local, the address of the field and
// the cast of the element address) and all of them compile to the same bytes. The one form that does come out with
// retail's operand order is a cast deref of the element pointer at offset zero, which reads as [edi+eax] - the same
// registers as retail but without the +8 displacement - so the address shape retail uses is not reachable from that
// source. Retail's own entry reads the same unit twice, once as [ecx+edx*4+8] with the index scaled by four and once
// as [edi+ecx+8], and only the read inside the loop differs here. The permuter started this round was stopped at the
// run's time limit without a result (the earlier run's 26 tries found nothing below 1).
// MiniMax H (11-12): no new form, no lower score (1); the only difference left in the whole body is the base and
// index order of the header read inside the weapon loop (ours [eax+edi+8], retail [edi+eax+8]). This round added the
// header-pointer form, the byte-pointer arithmetic, the offset in a local, the pool in a local and the word-index
// forms of that lookup, and every one of them compiles to the same bytes, so the order does not follow from the
// source, and the permuter (26 tries, 305 s, full image 924 s) found nothing below 1 either.
// MiniMax D (11-15): no new form, no lower score (1): the weapon loop's header lookup keeps our SIB order (base eax,
// index edi) where retail has the byte offset as the base; the lookup through the masked-index helper, through a
// local pool pointer read inside the loop and as the offset-first pointer sum all compile to the same bytes here.
// MiniMax G (11-11): no new form, no lower score (1); the only difference left is the base and index order of the
// header read inside the weapon loop (ours [eax+edi+8], retail [edi+eax+8]); the lookup macro, the data-first
// pointer arithmetic, the same address spelled as an integer and the masked-index helper all compile to the same
// bytes here, and an annealed permuter run over this file (26 tries, best 1) left the score as it was, so the swap
// does not follow from the source and the body stands.
// MiniMax S (11-11): no lower score (1): the weapon loop's holder through unit_at_masked_index 1 (same code), the
// lookup as the pool data plus the masked index times twelve plus eight 1 (same code), the same address as an
// integer with the offset first and the data first 1, the data read untyped at the pool's 0x44 1 and the offset
// as a pointer cast 1 - every spelling keeps our [eax+edi+8] against retail's [edi+eax+8].
// MiniMax I (11-11): no new form, no lower score (1); the only difference left is the base and index
// order of the header lookup inside the weapon loop - retail addresses it with the byte offset as the
// base and the data pointer as the index, ours has them the other way round, and writing that lookup as
// the offset plus the data pointer compiles to the same bytes here.
// MiniMax E (11-11): no new form tried, no lower score (1): the only difference left is the base and
// index order of the weapon loop's header read (ours [eax+edi+8], retail [edi+eax+8]); the lookup macro,
// a data-first pointer arithmetic, a local header array, a plain integer sum and the masked-index
// helper all compile to the same bytes here, so the swap is not reachable from the source and the body
// stands.
// MiniMax S (11-16): no new form, no lower score (1): the weapon loop's header lookup still keeps this build's SIB order (base eax,
// index edi) where retail has the offset as the base; the lookup through the existing masked-index helper, as a named header pointer, as
// byte arithmetic with the load and as long arithmetic in both orders all compile to the same bytes, so the order follows the register
// allocation rather than the source text. The permuter (annealing, 428 s, 41 tries) found no variant below 1.
// score 1 (was 274): what is left is the header lookup of the weapon loop, whose address operands are
// swapped (ours [eax+edi+8], retail's [edi+eax+8]). Fixes made: the team test takes the unit's team first,
// the bit 16 and 17 tests are two separate ifs, the seat flags are read in place, the group flag is
// declared after the result (274 -> 24), the root walk is a guarded do-while with its index declared
// first (24 -> 17), a blocked line of sight clears the result instead of returning false (17 -> 1).
// Tried for the lookup: unit_at_masked_index, the holder declared before the loop, a local header
// array, two lookups, a volatile read of the weapon index (all 1); a short hand counter 180, a char
// weapon slot 71. Before the tail change: a while or a for for the root walk 24, a copy of the vehicle
// index 24, an explicit offset for the header 24, the two tail conditions swapped 20.
// @coldspear (#104, 2026-10-30): the remaining difference is the order of an address's two registers on a byte array
// (ours [index + pointer], retail [pointer + index]), as in 0x4c450, 0x181cf0, 0x23600, 0x1988e0 and 0x194710. About 20
// forms tried on two of them (index spelling, declaration order, pointer formation, char and const types): none changed it.
// Round 82 (lane 11, fast): the weapon loop through the existing 0xcbd50 getter 1, with the
// MiniMax R (11-16): no new form, no lower score (1): the one difference is still the SIB byte of the weapon loop's
// header lookup. This round's compile-only probes show VC keeping the pool data in the base slot of that address in
// every spelling - the index form, the offset-first pointer sum, the offset-first integer sum, the pool data copied
// into a long-typed local and the offset cast to a pointer - so the base is the term that comes from the pointer
// field, and the only way to put the offset there would be a pool data field that is not a pointer. Spelling the
// loop's lookup in the function itself as the offset-first pointer sum leaves the loop's bytes unchanged (1). A
// second battery (fourteen spellings: the offset term first in the sum, the offset through a header pointer, the
// offset in a local of its own, the pool data as a byte pointer, the offset cast to a pointer) leaves the address
// with the pool data in the base slot in every one of them, so the swap is not reachable from the source text.
// Retail's own two lookups of that array differ from each other (the first scales the index by four and keeps the
// pool data in the base slot, the second keeps the offset unscaled and puts it in the base slot), so the order
// follows the expression's shape rather than a fixed convention.
// holder kept for its slot argument 1; the first unit lookup through unit_at_masked_index 1, both lookups through it 1;
// the unit looked up before the vehicle 139. Diagnostic: 1-32 initialised unused locals at the top or before the loop
// leave the order unchanged (not symbol numbering here).
// m3 lane 16 r104 (fast, callers unchanged): the root walk's lookup through unit_at_masked_index 1; the rider lookup
// through it 1; both 1; the rider read through a named child index (also stored as the occupant) 1; the weapon loop's
// slot and weapon reads through the existing unit_weapon_view_get 1; the slot through unit_weapon_view_get with the
// weapon through 0xcbd50 1 (a variant of round 82's 0xcbd50 form). Lead: matched 0xe9370 shows both orders in one body,
// its lookups by the parameter as [data + offset] and its loop lookups by child_index as [offset + data], whether the
// offset is fresh or reused, so the order seems to follow the index variable the offset came from.
// Permuter (r104, 10 minutes, 53 variants): nothing below 1.
// Round 430: shared low-word slot 263; shared header offset 2; direct
// loop fields 1; hand while 1; outer hand declaration 1; const holder 1;
// empty-hand continue 1; typed seat-table field 1. No lower score.
// MiniMax G (11-13): no lower score (1): the weapon loop's header lookup still takes the data pointer as the address
// base where retail takes the byte offset; this round tried the offset-first integer sum, the element-pointer form and
// the pool copy inside the loop, and a standalone compile of the same lookup puts the offset in the base slot only when
// the base pointer is a global's own value, which this lookup is not (it reads the pool's data field).
// MiniMax B (11-13): no new form, no lower score (1): one instruction is left, the SIB byte of the weapon loop's header
// lookup, whose address operands retail orders the other way round; the same lookup written as a pointer to the header
// or through the masked index keeps our order.
// P455: Actual holder/input/occupant/group/result/iterator/unit/origin role names,
// eight isolated forms 1/1/1/1/1/1/1/1. NOT kept: no byte match;
// original executable body restored; frame and lone lookup operand exchange remain.
// MiniMax A (11-14): still no lower score (1): the index the loop looks the header up with, copied into
// a local of its own, and the same lookup written as a plain integer sum over the header array, both
// compile to exactly the same bytes as the form above; retail's straight-line lookup in this function
// orders the SIB with the offset as the base as we do, and its loop lookup keeps the pool data in the
// same register we use, so the base/index order is a register-allocation artefact rather than
// something the source can spell.
// MiniMax A (11-14): no new form, no lower score (1): the weapon loop's header lookup keeps our
// SIB order (base eax, index edi) where retail has the offset as the base; the lookup written as
// pointer arithmetic on the header array, with the offset term first, and with the header's own
// offset folded into the offset, all compile to the same bytes.
// MiniMax A (11-14): still no lower score (1): a full build gives the same single difference, so
// the reduced image is not the cause; the matched sibling 0xc85c0 in this file reaches retail's
// order (base esi, the offset, index eax, the pool data) for the same pool lookup, but it holds the
// pool pointer in a register while retail reloads the pool inside this loop; the lookup through the
// existing helper, through a named header pointer, with the offset added to the data as a long in
// both orders, with the offset as a pointer added to the data as a long, with a byte offset local,
// with the loop's hand variable as an int and with the hand variable declared outside the loop all
// compile to the same bytes; a 280 s permuter run (28 tries) stays at 1.
// MiniMax G (11-14): no new form, no lower score (1): the one difference is still the SIB byte of the weapon loop's
// header lookup, ours taking the pool data as the address base and retail the byte offset; the offset-first and the
// pointer-to-header spellings in the lines above compile to the same bytes here as well, so the body stands.
// MiniMax S (11-14): no lower score (1): the weapon loop's header lookup keeps this build's SIB order (base eax,
// index edi) where retail has the offset as the base; the lookup through the existing masked-index helper, as a
// named header pointer, as byte arithmetic with the load and as long arithmetic in both orders give the same bytes.
// @retail 0xc92c0
bool __stdcall function_c92c0(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *grouped)
{
	s_unit *vehicle = UNIT_GET(vehicle_index);
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(vehicle))[seat_index];
	s_unit *unit = UNIT_GET(unit_index);
	bool occupied = false;
	long occupant_index = NONE;
	bool result = true;
	bool group = TEST_FIELD_BIT((*(dword *)&seat->flags >> 11) & 1);
	long other_seat_index = group ? *(short *)((byte *)seat + 0x3e) : NONE;
	bool partner_friendly = false;
	bool partner_willing = false;
	bool enemy_aboard = false;

	if (unit_index == vehicle_index)
	{
		result = false;
	}
	if (unit->unknown13c != NONE && TEST_FIELD_BIT((vehicle->flags_134 >> 12) & 1))
	{
		result = false;
	}
	if (unit->unknown13c == NONE && TEST_FIELD_BIT((*(dword *)&seat->flags >> 17) & 1))
	{
		result = false;
	}
	if (unit->unknown13c != NONE && TEST_FIELD_BIT((*(dword *)&seat->flags >> 16) & 1))
	{
		result = false;
	}
	s_object_child_iterator iterator;
	function_d0620(&iterator, vehicle_index);
	while (function_d0690(&iterator))
	{
		s_unit *rider = UNIT_GET(iterator.child_index);

		if (iterator.child_short == seat_index && iterator.child_value == vehicle_index)
		{
			occupied = true;
			occupant_index = iterator.child_index;
		}
		else if (group && rider->parent_seat_index == other_seat_index && iterator.child_value == vehicle_index)
		{
			if (!function_1df560(unit->unknown138, rider->unknown138))
			{
				partner_friendly = false;
			}
			else
			{
				partner_friendly = true;
				partner_willing = unit->actor_index == NONE && function_c9200(vehicle_index, (short)other_seat_index);
			}
		}
		else if (rider->parent_seat_index != NONE && unit->unknown138 != NONE &&
			function_1df560(unit->unknown138, rider->unknown138))
		{
			enemy_aboard = true;
		}
	}
	s_record_pool *unit_pool = g_4e0300;

	for (long hand = 0; hand < 2; hand++)
	{
		short index = (&((s_unit_header *)unit_pool->data)[unit_index & 0xffff].unit->current_weapon_index)[hand];

		if (index != NONE)
		{
			long weapon_index = ((s_unit_header *)unit_pool->data)[unit_index & 0xffff].unit->weapon_object_indices[index];

			if (weapon_index != NONE &&
				((TEST_FIELD_BIT((*(dword *)&seat->flags >> 2) & 1) && function_101380(weapon_index)) || (TEST_FIELD_BIT((*(dword *)&seat->flags >> 3) & 1) && function_1013e0(weapon_index))))
			{
				result = false;
			}
		}
	}
	if (result)
	{
		if (!group)
		{
			if (occupied || (enemy_aboard && g_4e6948->state != 2))
			{
				result = false;
			}
		}
		else if (occupied)
		{
			result = false;
		}
		else if (other_seat_index == NONE)
		{
			if (TEST_FIELD_BIT((*(dword *)&seat->flags >> 14) & 1) && !enemy_aboard)
			{
				result = false;
			}
		}
		else if (!partner_friendly || partner_willing)
		{
			result = false;
		}
	}
	if (blocker_index)
	{
		*blocker_index = occupant_index;
	}
	if (grouped)
	{
		*grouped = group;
	}
	if (result && unit->unknown13c != NONE)
	{
		long index = vehicle_index;
		long root_index = NONE;
		if (vehicle_index != NONE)
		{
			do
			{
				root_index = index;
				index = UNIT_GET(index)->parent_index;
			} while (index != NONE);
		}
		point3f origin;
		point3f target;
		vector3f direction;
		byte collision[0x5c];

		*(short *)(collision + 0x24) = NONE;
		function_b9ef0(unit_index, &origin);
		function_b9ef0(root_index, &target);
		direction.i = target.x - origin.x;
		direction.j = target.y - origin.y;
		direction.k = target.z - origin.z;
		if (function_1697c0(0x80080d, &origin, &direction, unit_index, vehicle_index,
			(s_collision_result_1697c0 *)collision))
		{
			result = false;
		}
	}
	return result;
}

/* the unit object type's creation callback: resets the unit's fields,
   allocates its three state blocks (+0x33c, +0x340, +0x344; out of memory
   otherwise), takes its team from the creation data (in campaign, the
   definition's when unset), starts its animation and finds its two
   animation graph entries */
// The result is set from the animation test and then from the three allocations, as the type's
// sibling creation callback 0x118510 does; the two entry reads share one header offset.
// @retail 0xc4410
bool __stdcall function_c4410(long unit_index, void const *creation, bool *out_of_memory)
{
	byte const *data = (byte const *)creation;
	long header_offset = (unit_index & 0xffff) * sizeof(s_unit_header);
	s_unit *unit = ((s_unit_header *)((byte *)g_4e0300->data + header_offset))->unit;
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);

	unit->unknown238 = NONE;
	memset(unit->weapon_object_indices, 0xff, sizeof(unit->weapon_object_indices));
	unit->unknown214 = 0;
	unit->unknown210 = 0;
	unit->next_weapon_index = NONE;
	unit->current_weapon_index = NONE;
	unit->unknown217 = NONE;
	unit->unknown216 = NONE;
	unit->current_grenade_index = NONE;
	unit->next_grenade_index = NONE;
	unit->unknown240 = NONE;
	unit->unknown241 = NONE;
	unit->unknown13c = NONE;
	unit->unknown140 = NONE;
	unit->actor_index = NONE;
	unit->unknown130 = NONE;
	unit->parent_seat_index = NONE;
	unit->unknown248 = NONE;
	unit->unknown24c = NONE;
	unit->unknown2a0 = NONE;
	unit->unknown2a4 = NONE;
	unit->unknown2a8 = NONE;
	unit->unknown2ac = NONE;
	unit->unknown1ec = 0;
	unit->unknown2c8 = 0;
	unit->unknown2ca = 0;
	unit->unknown2cc = 0.0f;
	unit->unknown2d0 = NONE;
	unit->unknown2e0 = NONE;
	unit->unknown250 = NONE;
	unit->unknown254 = NONE;
	unit->unknown258 = 0;
	unit->unknown25a = NONE;
	unit->unknown1f4 = 0;
	unit->unknown2d4 = NONE;
	unit->unknown2ea = 0;
	unit->unknown2ec = NONE;
	unit->unknown1f6 = NONE;
	unit->unknown1f7 = NONE;
	unit->unknown334 = 0.0f;
	unit->unknown338 = 0.0f;
	unit_state_tail_clear(&unit->unknown1c8);
	for (dword i = 0; i < 4; i++)
	{
		UNIT_DAMAGE_SOURCES(unit)[i].time = NONE;
		UNIT_DAMAGE_SOURCES(unit)[i].amount = 0.0f;
		UNIT_DAMAGE_SOURCES(unit)[i].object_index = NONE;
		UNIT_DAMAGE_SOURCES(unit)[i].player_index = NONE;
		unit->unknown330[i] = 0;
	}
	bool result;
	if (((s_unit_header *)((byte *)g_4e0300->data + header_offset))->unit->animation_offset != NONE)
		result = true;
	else
		result = false;
	if (result)
	{
		result = function_bc380(unit_index, 0x33c, 0x124, 0) && function_bc380(unit_index, 0x340, 0x58, 0) &&
			function_bc380(unit_index, 0x344, 0x44, 0);
		if (result)
		{
			unit = UNIT_GET(unit_index);
			byte *state = (byte *)unit + unit->unknown346;
			*(long *)(state + 0x10) = NONE;
			*(short *)(state + 0x14) = NONE;
			*(long *)(state + 0x18) = NONE;
			*(long *)(state + 0x2c) = NONE;
			*(long *)((byte *)unit + unit->unknown33e + 0x2c) = NONE;
			function_10f260(unit_index);
			byte *weapon_state = (byte *)unit + unit->unknown342;
			*(long *)weapon_state = NONE;
			*(long *)(weapon_state + 0x44) = NONE;
			function_114ec0(unit_index, *(long *)(data + 0xc));
			*(vector3f *)&unit->unknown18c = unit->forward;
			unit->unknown180 = unit->forward;
			unit->unknown168 = unit->forward;
			unit->unknown15c = unit->forward;
			unit->unknown150 = unit->forward;
			unit->unknown14c = 0x6000086;
			short grenade_type = definition->unit.grenade_type;
			if (grenade_type >= 0 && grenade_type < 2 && definition->unit.grenade_count >= 0)
			{
				unit->grenade_counts[grenade_type] = (char)definition->unit.grenade_count;
			}
			unit->object_flags |= 0x1000;
			unit->unknown138 = *(short *)(data + 0x64);
			if (g_4e6948->state == 1 && (unit->unknown138 == 0 || unit->unknown138 == NONE))
			{
				unit->unknown138 = definition->unit.default_team;
			}
			function_10f430(unit_index, 0x7000001, 0x7000101, 0x7000101, 0x7000001, 0.0f, false, 2);
			long first_index = NONE;
			if (definition->object.model_tag_index != NONE)
			{
				byte *graph = g_4e3b44[definition->object.model_tag_index & 0xffff].bytes;

				for (long i = 0; i < *(long *)(graph + 0x78); i++)
				{
					if (*(long *)(*(byte **)(graph + 0x7c) + i * 0x5c) == 0x80001a2)
					{
						first_index = i;
						break;
					}
				}
			}
			unit->unknown1f6 = (char)first_index;
			long second_index = NONE;
			if (definition->object.model_tag_index != NONE)
			{
				byte *graph = g_4e3b44[definition->object.model_tag_index & 0xffff].bytes;

				for (long i = 0; i < *(long *)(graph + 0x78); i++)
				{
					if (*(long *)(*(byte **)(graph + 0x7c) + i * 0x5c) == 0x90001a3)
					{
						second_index = i;
						break;
					}
				}
			}
			unit->unknown1f7 = (char)second_index;
		}
		else
		{
			*out_of_memory = true;
		}
	}
	return result;
}

/* gives the unit a weapon (unless it is held or flagged, or the unit may
   not ready it) by mode: 0 and 1 into a free slot (1 readies it), 2 after
   dropping all, 3 and 4 into the first hand after lowering the second
   (4 also changing weapons), 5 to 7 into the second hand beside a
   matching first (6 lowering it first, 7 readying it); tells the player
   code */
// @retail 0xcd0c0
bool __stdcall function_cd0c0(long unit_index, long weapon_index, short mode)
{
	s_unit *weapon = UNIT_GET(weapon_index);
	s_unit *unit = UNIT_GET(unit_index);
	bool result = false;
	bool ready;
	short hand;

	bool held = TEST_FIELD_BIT((weapon->object_flags >> 7) & 1);
	if (held)
	{
		goto done;
	}
	bool flagged = TEST_FIELD_BIT(*((byte *)weapon + 0x12c) & 1);
	if (flagged)
	{
		goto done;
	}
	if (!function_cd6a0(unit_index, NONE, weapon_index))
	{
		goto done;
	}
	ready = true;
	if (mode == 2)
	{
		function_ccff0(unit_index);
	}
	else
	{
		if (mode == 3 || mode == 4)
		{
			long second_index = function_cbd50(unit_index, UNIT_GET(unit_index)->next_weapon_index);

			if (second_index != NONE && (!function_101640(weapon_index) || !function_101640(second_index)))
			{
				bool hands[4];

				if (!function_cd7b0(unit_index, second_index, hands) || !hands[1] || !function_cd4e0(unit_index, 1, true))
				{
					function_e68c0(unit_index, 0x13);
				}
			}
			if (mode == 4)
			{
				if (function_cbe60(unit_index) != NONE)
				{
					s_unit_request request;

					memset(&request, 0, sizeof(request));
					request.type = 9;
					request.type17.unknown4 = true;
					ready = function_e6900(unit_index, &request);
				}
				else if (second_index != NONE)
				{
					ready = function_cd4e0(unit_index, 0, true);
				}
				else
				{
					ready = function_e68c0(unit_index, 9);
				}
			}
		}
		else if (mode == 5 || mode == 6 || mode == 7)
		{
			long first_index = function_cbd50(unit_index, UNIT_GET(unit_index)->current_weapon_index);

			if (first_index == NONE || !function_101640(first_index) || !function_101640(weapon_index))
			{
				goto done;
			}
			ready = true;
			if (mode == 6)
			{
				s_unit_request request;

				memset(&request, 0, sizeof(request));
				request.type = 0x13;
				request.type17.unknown4 = true;
				ready = function_e6900(unit_index, &request);
			}
		}
		if (!ready)
		{
			goto done;
		}
	}
	hand = mode == 5 || mode == 6 || mode == 7;
	if (!ready)
	{
		goto done;
	}
	bool hands[4];
	if (!function_cd7b0(unit_index, weapon_index, hands) || !hands[hand])
	{
		goto done;
	}
	short slot_index = function_cd620(unit_index);
	if (slot_index == NONE)
	{
		goto done;
	}
	if (weapon->parent_index != NONE)
	{
		function_b9a90(weapon_index);
	}
	function_cea70(slot_index, weapon_index, NONE, unit_index);
	switch (mode)
	{
	case 0:
	case 1:
		unit->unknown216 = function_cdeb0(unit_index, NONE, unit->current_weapon_index, 0);
		if (mode == 1 && unit->unknown216 == slot_index)
		{
			s_unit_request request;

			memset(&request, 0, sizeof(request));
			request.type = 8;
			request.type17.unknown4 = true;
			request.type17.unknown5 = true;
			function_e6900(unit_index, &request);
		}
		break;
	case 2:
	case 3:
	case 4:
		unit->unknown216 = slot_index;
		function_e68c0(unit_index, 8);
		break;
	case 5:
	case 6:
		unit->unknown217 = slot_index;
		function_e68c0(unit_index, 0x12);
		break;
	case 7:
		s_unit_request request;

		unit->unknown217 = slot_index;
		memset(&request, 0, sizeof(request));
		request.type = 0x12;
		request.type17.unknown4 = true;
		request.type17.unknown5 = true;
		function_e6900(unit_index, &request);
		break;
	default:
		__assume(0);
	}
	if (unit->unknown13c != NONE)
	{
		function_1520f0(unit->unknown13c);
	}
	if (mode != 1 && mode != 7)
	{
		function_a8a30(unit_index, weapon->definition_index);
	}
	result = true;
done:
	return result;
}

/* the unit's death by a damage type, from a direction: picks the side it
   fell toward (front, back, left, right), plays its death (0x10ff40) and,
   from type 3, sets its ragdoll timer +0x1f5, its flags and (when the
   death had no animation) its deadness; a free biped turns to face it */
// MiniMax I (11-16): no new form, no lower score (242): the body is retail's length and the first difference is still at +0x51; what is left is retail's native facing GPR transfers, the first-scale ownership, the dead flag-byte stores and the state pointer's home; the permuter over 300 s made nine tries and reached 229 against its baseline of 242 differing instructions (the check's 242), but that variant adds a local holding only a constant, a flag set by one test and tested by the next and a swapped call argument, so it is not kept; the two forms written by hand here - the ternary written as an if/else, and the two tests of the same condition in the other order - measure 242 and 243.
// MiniMax G (11-19): no new form, no lower score (187): retail's inline 2-D normalizer multiplies the first component
// as scale * x and the second as y * scale, while the shared helper in include/unknown_11cc90.h multiplies both as
// component * scale; the helper is used by other files where retail's order is component * scale, so it cannot be
// changed from here, and writing the normalizer out by hand is a form the review list rejects.
// Coordinator review (11-20): kept at 125 (was 187) without the one-byte helper below; a new __forceinline hkBool helper
// made only for retail's two dead byte stores is a byte-length device (match-only), so the flag tests are main's again.
// MiniMax D (11-20): 33 with that helper (was 144): the definition's two flag bits through one inline one-byte helper (retail's two
// dead frame-byte stores), the face switch's `default: __assume(0)` (retail's jump table has no range check and four
// entries) and the weapon timing's 0x10f690 output in its own `duration` local (the value 0x259d0 scales; retail never
// stores the first time) and the side bit as one ternary (retail's sete/test/je and its byte update in memory) and the
// 2-D normalizer through the shared planar_normalize helper, whose scale-first multiply is retail's order; the body is
// retail's length (1112) again. Still differing: the side bit's materialised bool and its un-merged byte update, the
// animation flag's base+index address and its flag register, the switch's index register and the jump table's own
// addresses. The side bit cannot have both halves: every form that keeps retail's sete/test/je (a bool local, with
// either the compound or the assignment form in the branches, or a signed char state pointer) makes the compiler merge
// the two arms into one load of the byte, one register update and one store.
// Earlier score 125 (was 187): the normalizer's operand order, the face switch's table, the timing's duration and the side bit are retail's now; the definition-flag bytes, the side bit's bool and memory update, the animation flag's address, the switch's registers and the table's addresses still differ.
// Earlier 199 (was 242): m3 lane 16 r120 (fast and plain agree): the direction through the existing header
// normalizer normalize2d_fast (retail's scale block before the `> 0` test; P494's 242, kept now that losing 0xc2d00 is
// accepted) 242; both weapon indices through the existing 0xcbd50 getter in place of its body written out 242 (code
// changed); facing as the planar copy `*(point2f const *)&unit->forward` (retail's four dword moves) 242 at 1104 B; the
// ragdoll ticks stored to +0x1f5 and then clamped there `> 1 ? : 1`, +0x1f5 typed char (retail's two stores and movsx/jg;
// 0xc58f0 already reads it as char) 253 alone, 234 with the facing copy (retail's length): HELD (needs the owner's OK,
// build/r120/held-c98a0.patch): the char type is a declaration also read by the contributor's 0xcaa60 (its bytes
// unchanged); the body is the 242 form until then. Not kept, measured on the 234 form:
// byte_flags_set for the side bit (same code); 0x10f690's output in its own `duration` local 241, with `!(time >= 0.0f)`
// 241 (that block then byte-identical, 1104 B); UNIT_ANIMATION(unit)->unknown6c[0] (same code); `default: __assume(0)` on
// the duration form 247; TEST_FIELD_BIT on the bit-1 test 240, with the duration form 252; both tests through
// TEST_FIELD_BIT 248 (re-measured); the side chain's last arm as if/else (same code); the getter fed from `unit` 251; a
// file-static named-result bit-test helper (src/bipeds.cpp's field_bit_test shape) for both tests 233 (`shr; test`, still
// no stored byte; a new helper, not kept). Still differing: retail stores both definition-flag bools to dead frame bytes
// (`and cl,1; mov [esp+x],cl; jcc`: matched functions get that from a bool with two definitions, or an inline helper's
// `bool result = false; if (...) result = bit;`), which also hoists `mov ecx, 2` and keeps unit_index in ESI for the
// tail; retail's second weapon lookup is not merged with the first; the inline normalizer's x multiply is `scale * x`.
// MiniMax D (11-14): no new form, no lower score (250): the first difference is still at +0x9, the zero constant rides
// in xmm0 here and in xmm2 in retail, and retail's scale block multiplies the x component in place and the y component
// into a fresh register; the one-use bool test that reached 209 is kept only with a byte match and the coordinator
// rejected it, so the body stands at 250.
// MiniMax A (11-14): no new form, no lower score (250): the zero constant rides in xmm0 here and in xmm2 there, and
// retail's scale block multiplies the x component in place and the y component into a fresh register, which no single
// expression form gives.
// MiniMax B (11-14), NOT kept (coordinator: the 250 -> 209 rests on the one-use `bool bit9` test, a form kept only
// with a byte match; B's body without it measures 252, and without the `__assume(0)` default too 247):
// lower score (209, was 250): the face switch's `default: __assume(0)` drops the jump table's range
// check (retail has none) and realigns the two instruction streams; the nested `length > 0.0f` test (retail defers the
// jbe past the multiplies) and the bit-9 bool local (retail's shr/and form) are kept. Still differing: the y scale
// multiply - retail keeps the scale's register live and does `movss xmm3,[y]; mulss xmm3,xmm0`, ours folds the scale
// into the multiply (`mulss xmm0,[y]`) and sinks both stores, which shifts every later instruction. The dword facing
// copy (`facing = *(point2f const *)&unit->forward`) gives retail's four dword moves but leaves the body 12 bytes short
// (215), and the side chain with `side = 2` hoisted into a register also scores 215. This round: both components with
// the scale on the left, both with the scale on the right, the two mixed compound assignments and the dword copy
// together with the left-hand spelling all fold the same way (209); `/fp:precise` changes nothing, `/GL-` is worse
// (298), and the permuter (300 s, 7 tries) finds nothing below the 209 baseline. Later this round: the x multiply
// already matches retail (`movaps xmm3,xmm0; mulss xmm3,[x]`) and only the y multiply differs, so the scale's register
// has to stay live across it; the y multiply first (210), the y value through a temporary, both components through a
// scaled copy (307), the compound assignments, the scale on the left of both and the multiplies inside the length test
// (210) all fold the same way. The scale's register is therefore still live in retail's tree, and no third use of it
// appears in retail's bytes, so the ingredient is still unidentified.
// MiniMax B (11-13): no new form, no lower score (250): retail's scale block multiplies the x component in place and the y
// component into a fresh register, which no single expression form gives; the facing copy, the split length test, the
// __assume and the duration forms were measured again on the committed convention and none of them reached the 250
// baseline, and the permuter (300 s, 7 tries) found 243 against a 244 reduced-image baseline, below the eight-point bar,
// so the body is the committed one.
// B's form, not kept: 209 (was 250): Frame 0x24 agrees; retail takes the direction in ECX (round 82: now ours too) and keeps
// the unit pointer in EBX, the definition on the stack. Round 5 of #1049: retail's epilogue clears AL (`xor al,
// al` on every path, including the early return), so the function returns bool false (256 -> 254). The
// convention is coupled to 0xd6800's: declaring this function after 0xbd020 (forward declarations) WITHOUT
// __stdcall gives retail's ECX-only convention and a head that agrees to the scale step (250), but 0xd6800
// then takes ECX/EDX and the MATCHED 0xd6bc0 goes to 63 (and 0xc42e0 5 -> 32), so that is not kept. On that
// convention a fresh walk found these retail forms (each measured there, none kept without a match):
// (a) the scale block runs before the `length > 0.0f` test (`if (!(0.0001f > fabs(length))) { scale; toward
// *= scale; if (length > 0.0f && normalize2d(&facing) > 0.0f) ...`; the test's comiss is scheduled above the
// divss in the same block), 255; `facing = *(point2f const *)&unit->forward` (dword copy as retail) and
// `default: __assume(0)` in the face switch (retail's jump table has no range check); (b) retail stores each
// definition-flag bool to a dead frame byte exactly when the test is a __forceinline helper returning a one-
// byte struct (`s_flag { bool value; }`, as 0x1c32d0's hkBool does): both bit tests then agree and the
// hoisted `mov ecx, 2` appears; (c) `bool front = side == 3;` gives retail's sete/test/je; (d) the weapon
// timing's `!(time >= 0.0f)` with the 0x10f690 output in a separate local (retail never stores the first
// time); (e) the ticks stored to the field, then re-stored 1 when `<= 1` (store, `cmp al, 1`, `jg`).
// Still differing on that convention: the y multiply of the scale (retail loads y into xmm3, ours multiplies
// in xmm0); the state pointer's spill slot (+0x14 retail, +0x1c ours); retail keeps the first weapon index in
// a frame slot and looks the unit table up again for the second (ours merges the two lookups; a pool
// pointer local, `holder` re-read: no change); `or byte [mem], imm` flag updates (ours load/or/store through
// AL); the tail loading ESI = unit_index at the join. On the committed (stdcall) convention these forms
// Earlier convention forms were worse (facing copy 310, scale split 263, __assume 271, duration 270), so they are not applied.
// Historical forms scored worse (facing copy 310, scale split 263, __assume 271, duration 270), so they are not applied.
// Round 82 (lane 11): the declaration moved after 0xbd020's (still __stdcall) gives retail's convention, the
// direction in ECX and the rest pushed: 254 -> 250 (aligned 198 -> 96), and matches 0xc42e0.
// Round 151: __stdcall in place of the file's /Gr
// fastcall (which passed the unit in EDX) 258, kept; the unit read through its address 258; the
// direction declared last/second 255/256 (no retail evidence, not kept). Round 89: 0x11cc90 takes its
// operands as retail passes them (toward in EDI, facing in ESI) 258; both definition tests through
// TEST_FIELD_BIT 278, the bit-9 one alone 285 (retail stores each test's bool to a dead stack byte);
// angle/turn/flag declared first 256; `!(time >= 0.0f)` 258 (gives retail's comiss order).
// Round 3: the two weapon indices as short locals assigned under `if` (retail compares them as words, movsx
// dx/cx, and stores NONE to the first one's slot before the test) 256, ternaries on the char fields 258;
// a separate unit lookup for each index (retail re-reads the table for the second one; ours merges the two) 256;
// the bit-9 test through a bool local 285 (no store appears); the direction copied field by field 258.
// P435: typed tag flags 250 (plain 250); CRT direction/facing copies 250/253;
// immutable angle magnitude, decision role names, entry state workspace, entry facing
// output and one-completion animation admission 250; native case order 3,0,1,2 262.
// NOT kept: no tuning gain; native zero/flag storage, state slot and facing tail remain.
// P457: shared magnitude/bit-vector predicates 254/258; existing state-byte setter 250;
// successful-turn/final-identity library point copies 250/250; point-role names,
// entry side workspace and byte turn result 250 each. NOT kept: ties or regressions;
// native zero SIMD carrier, dead flag stores and state home remain.
// Earlier 250 (was 254): frame 0x24 agrees; native zero, dead flag stores, state home and facing tail differ.
// P494: complete existing inline normalizer 242, immutable length 250, named squared sum 250,
// both squared components 251, complete turn result 225, duration ticks named 250,
// paired duration bounds 250, state receiver name 250. NOT kept: normalizer plain 242
// loses matched 0xc2d00 (0 -> 2); turn result grows to 1120/1112 bytes. Original body restored.
// P528: Actual toward/facing/output vector2f workspaces, seven subsets, then all with
// paired scalar input stores: 242/242/242/242/242/242/242/247. NOT kept: no exact alias/home repair;
// original point workspaces, normalizers, calls and complete body restored.
// P541: Both definition-flag results with branch-defined positive/complementary bool/byte/short/long producers:
// 242/242/242/242/242/242/242/242. NOT kept: one-use flag outcomes require equality; native facing copy, flag-byte stores and state home remain.
// Original complete executable source and existing helper contracts restored.
// P544: complete direction/facing/turn/identity transfers through memmove
// 265/257/246/253; standard forward point copies 266/257/247/253.
// NOT kept: all regress, several grow the frame or extent; native flag-byte
// stores, state home and shared facing tail remain. Original complete body restored.
// MiniMax D (11-15): no new form, no lower score (242): the planar copy of the unit's forward gives retail's four dword moves but leaves the body twelve bytes short, and the scale block still multiplies the y component in place where retail keeps the scale in a register.
// P546: Toward scope, late escaped flag, independent side/value outputs, action result,
// full duration eligibility, conditional side store and standard tick clamp:
// 242/266/240/242/252/248/280/258. NOT kept: two-point side lead is below the gate;
// other forms tie/regress. Native flag-byte stores, state home and facing join remain.
// P548: Existing inner/inner-plus-outer forced normalization declarations 242/242;
// complete paired-normalization success/failure in bool/byte/short/long: eight 491
// at 1272 bytes. NOT kept: completion grows away from native 1112; every original
// helper contract, comparison and complete body restored. Facing/flag/state homes remain.
// P550: Complete point transfers through standard backward copies at direction/facing/turn/identity
// boundaries 266/257/255/253; uninitialized copies at those boundaries 266/257/247/253.
// NOT kept: all regress; several enlarge frame/extent. Original body and headers restored;
// native facing GPR transfers, first-scale ownership, flag bytes and state home remain.
// Round 170 (m3 lane 7, fast, then plain, with 0xc42e0/0xd6bc0/0xd6800/0xc6b30 matched each time): 242 -> 199. Kept: the
// bit-9 test through TEST_FIELD_BIT (as 0xc58f0 and 0xc60c0 test this field) with the planar facing copy 199 at 1112 bytes
// (the bit-9 form alone 208 at 1116, the copy alone 242 at 1104). Not kept (HELD lead, r120's char type for +0x1f5): on
// the 199 body the ticks stored to +0x1f5 and clamped there, read back through `(char)` casts standing in for the char
// type, give 187 with retail's store/cmp/movsx/store block (one cast 187; `if ((char)field <= 1) field = 1;` 198); the
// casts on the comparison are not kept, so this waits on the owner's OK for the type. Not kept: `!(time >=
// 0.0f)` (retail's comiss order; it admits NaN as retail does) 242 at first, 187 (same score) on the 187 body; with
// 0x10f690's output in its own `duration` local 241, 199 on the 187 body; the bit-1 test through TEST_FIELD_BIT 248, 233 on
// the 187 body (it gives retail's hoisted `mov ecx, 2` and `cmp [edx+8], ecx`, the tail then shifts); both tests through
// it with the duration form 257, with the copy too 251; the face switch in retail's layout order 3,0,1,2 218, with
// `default: __assume(0)` 213 (both on the duration form); the ticks clamp as `if ((char)field <= 1) field = 1;` 198;
// byte_flags_set for the side bit and for the two `|=` of the !animated block, UNIT_ANIMATION for the 0x6c byte (all same
// code); diagnostics (removed): a named bool for bit 9 (same code), a named-result inline bit test on bit 9 (same code) and
// on both (233), an inline wrapper for the first weapon lookup (same code). Still differing: the scale block's x multiply,
// retail's dead bit-9 and bit-1 byte stores, the first weapon index in a frame slot with the unit looked up again, the
// side-bit `sete` and `or byte [mem]` updates, the state pointer's home (+0x14 retail, +0x1c ours), unit_index in ESI for
// the tail, the face switch (no range check, case 3 laid out first) and the ticks' second store (held type).
// Round 178 (m3 lane 8, fast with 0xc42e0, 0xd6bc0, 0xd6800 and 0xc6b30, matched throughout; the convention now agrees, both
// `ret 0xc`): the toward normalizer written out with `v->i = scale * v->i;` 199 (same code: the x load still goes ahead of
// the divide); both weapon indices in a two-element array 199 (same code, scalar-replaced). Diagnostics, not keepable
// without a match (a new one-member aggregate and helper): both definition-flag tests through a forced-inline helper
// returning a one-byte aggregate holding the bool 151 (retail's `and cl,1; mov [esp+x],cl` dead stores and the hoisted
// `mov ecx, 2` appear), bit 9 alone 204, with the weapon array 151. Left on the 151 form: the x multiply, retail's first
// weapon index in a frame slot (its store kills the unit lookup, which retail repeats for the second index; ours keeps
// it in EBP) and the state pointer's home (+0x14 retail, +0x1c ours).
// Nested normalization 199, delayed facing read 219, conditional side selection 199,
// typed weapon header 199, weapon veto tests 199, flag byte lvalue 199, shared ragdoll test 222,
// in-place facing 264, and wide side selection 240. The timer's signed field with two stores
// 187. Direct store and the combined turn guard 187/187. Kept the direct signed timer store and clamp.
// Earlier counts were 250, 254.
// Round 433. The scale still loads x before the divide. The dead flag stores, separate weapon lookups and state
// slot still differ.
// normalizer single length result 187; normalizer result first 187; normalizer indexed components 187; normalizer
// component loop 187; combined side override 187; default value first 227; fixed state receiver 187; fixed weapon
// results 187.
// NOT kept: seven forms tie at the original extent, and handling the default value first regresses.
// m3 lane 1 r130 (fast with 0xc42e0, 0xd6bc0, 0xd6800, 0xc6b30, all MATCH each time; body unchanged, 187). LEAD, match-only:
// each definition-flag test in its own named bool with its own `if` (`bool fixed = TEST_FIELD_BIT(bit 9); if (!fixed) { if
// (unit->type == 0 && ...) ... }` and `bool settles = TEST_FIELD_BIT(bit 1); if (settles) { if (!function_a7670(...)) ...
// }`) gives retail's two dead byte stores and the hoisted `mov ecx, 2` with no new helper: bit 9 alone 187 (other code),
// bit 1 alone 233, both 233 (1112 B, aligned 56/54 instructions unmatched ours/retail, 57/58 before); + `!(time >= 0.0f)`
// with 0x10f690's output in its own `duration` local 247 (1100 B); + byte_flags_set for the side bit 247 (same code); +
// `default: __assume(0)` on the face switch 150 (1112 B, aligned 49/48); + the switch cases in retail's layout order 3,
// 0, 1, 2 171 (1096 B, aligned 41/42: the whole switch then agrees). The same two tests as nested unnamed `if`s 245 (no
// stores: the name is what keeps the byte). On the 150 form: the state as `word *` with word_flags_set (bipeds reads it
// as a word) 160 (retail's `or byte ptr [edi], 8` / `and byte ptr [edi], 0xf7` in each arm, where the byte form merges
// the load and store); that with the 0x6c animation flag ORed as a word 166 (1104 B, retail's `or byte ptr [x + 0x6c],
// 1`, a dead `lea` of the field where retail has a dead `add` of the block's base), as a dword 161; the 0x6c flag as a
// byte bit-field of the animation block through UNIT_ANIMATION 160, as a dword bit-field 161, through a named block
// pointer 170 (byte bit-field: the base add comes before the OR and is used) and 161 (dword); the first weapon index read
// through a `long const &` 160 (same code); one to seven unused locals 160 each (the scale block's x multiply is not a
// symbol-count tie). Without the two named bools nothing gains: the duration form alone 199, the word state alone 196,
// with word_flags_set 196, the `__assume` alone 195, duration + word state 206, word state + `__assume` 196, all three
// 207. Left on the 171 form: the scale block's x multiply (`movaps xmm3, xmm0; mulss xmm3, [x]`), the first weapon index
// in a frame slot with the unit looked up again for the second, the state pointer's home (+0x14), the dead base `add`
// after the animation flag, and unit_index in ESI from the bit-1 test to the facing call.
// Dedicated current, pointer-based next, mixed, separate record and explicit short slot forms 187 each.
// Shared planar normalization with the current, next or both accessors 181/181/181.
// NOT kept: the scale sequence matches but gains six. The weapon lookups still merge and the flag
// bytes and state slot differ.
// shared planar scaler 181; scoped toward point with shared scaler 181; source-vector toward with shared
// scaler 181; component-initialized toward with shared scaler 240; turn assigned from action-state result
// with shared scaler 218; default side before angle bounds with shared scaler 182; point setter for all
// rotations with shared scaler 220; state flag updates through byte helper with shared scaler 181.
// NOT kept: the shared planar scaler recovers the reciprocal and both multiplies at retail length but gains
// only six. The direction branch span, flag-result bytes, state home and weapon reloads still differ.
// Shared planar scaler with conditional length 493, nested action gate 181, type-first animation rejection
// 185, named state and weapon roles 181, branch-local fallback duration 190, animation accessor and nested
// definition gate 181, conditional side selector 181, named weapon eligibility 208.
// NOT kept: the scale sequence agrees at 181 and retail length, but gains six. Flag bytes, state home and
// independent weapon lookups remain.
// Round 498: absolute-angle scope; direction/angle scope; angle after vectors; signed/absolute angle names; request/retained/output direction names; requested vector first; fixed state-flags pointer; action predicate names.
// Fast scores in order 187/190/190/187/187/187/187/187.
// NOT kept: Six forms tied at 187 and the two that moved the angle declaration regressed to 190.
// The frame remains 0x24. The reciprocal/load order, definition-flag bytes, state at +0x14 and independent weapon lookups still differ.
// The direction span first differs at the spilled definition-test result. The frame and scale agree.
// Condition-scope complementary flags 229, late flag alone 235, typed animation byte setter 125,
// paired animation/state setters 125, shared setters for all bits 121, separate side-arm setters 130,
// nested early animation gate 125, typed animation object 129. NOT kept: all shared setters gain
// four at retail length. The byte results and the side and animation memory updates still differ.
// MATCH (m3 lane 3 r287; fast and plain, 125 -> 0, callers 0xc42e0 MATCH and 0xca0b0 62 unchanged): each definition-flag
// test in its own named bool with its own `if` (retail's dead `and cl, 1` byte stores and the hoisted `mov ecx, 2`) 33;
// the side bit through the existing setter on the byte (`sete` / `test`, the arms still merged through AL) 41; the
// state read as word flags, as the other readers of that offset do, with the existing word setter (retail's `or` /
// `and byte ptr [edi]` in each arm) 57 positional; the animation block's word flags at +0x6c named as a field of its own and
// ORed through UNIT_ANIMATION 23 (a dead `lea` of the field where retail has a dead `add` of the block's base); the
// animation block in a named pointer for that OR: MATCH.
// @retail 0xc98a0
bool __stdcall function_c98a0(point2f const *direction, long unit_index, long type, short value)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	real angle = 0.0f;
	bool turn = false;
	bool flag = false;
	point2f facing;
	point2f toward;

	if (direction)
	{
		toward = *direction;
		facing = *(point2f const *)&unit->forward;
		if (planar_normalize((vector2f *)&toward) > 0.0f && normalize2d(&facing) > 0.0f)
		{
			angle = function_11cc90((vector2f const *)&toward, (vector2f const *)&facing);
			bool facing_fixed = TEST_FIELD_BIT((definition->unit.flags >> 9) & 1);
			if (!facing_fixed)
			{
				if (unit->type == 0 && unit->parent_index == NONE)
				{
					if (function_e70b0(unit_index).value == NONE)
					{
						facing = toward;
						turn = true;
					}
				}
			}
		}
	}
	short side;
	real magnitude = (real)fabs(angle);
	if (0.7853982f > magnitude)
	{
		side = 3;
	}
	else if (magnitude > 2.159845f)
	{
		side = 0;
	}
	else
	{
		side = angle > 0.0f ? 1 : 2;
	}
	if (g_4e6948->state == 2 && value == 2)
	{
		if (type == 7)
		{
			side = 1;
		}
	}
	else if (value == NONE)
	{
		value = 0;
	}
	bool animated = function_10ff40(unit_index, type, side, value, &flag, &side, &value);
	if (!animated && type < 3)
	{
		return false;
	}
	word *state = (word *)((byte *)unit + unit->unknown33e);
	if (flag)
	{
		function_ba350(unit_index, 0.1335f);
		*state |= 1;
	}
	if (type >= 3)
	{
		long first_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->current_weapon_index);
		long second_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->next_weapon_index);

		if (flag && type != 6 && (first_index == NONE || !function_101240(first_index)) &&
			(second_index == NONE || !function_101240(second_index)))
		{
			real time = function_10f7f0(unit_index);

			if (!(time >= 0.0f))
			{
				real duration;
				function_10f690(unit_index, &duration);
				time = function_259d0(&g_4e7408->unknown0, 0, 0, duration * 0.25f, duration * 0.75f);
			}
			unit->unknown1f5 = unit_round(g_510c54->field_2_3 * time);
			unit->unknown1f5 = unit->unknown1f5 > 1 ? unit->unknown1f5 : 1;
		}
		else
		{
			unit->unknown1f5 = 0;
		}
		word_flags_set(state, 3, side == 3);
		if (!animated)
		{
			s_unit_animation *animation = UNIT_ANIMATION(unit);
			animation->flags |= 1;
			*state |= 4;
			bool dies_unanimated = TEST_FIELD_BIT((definition->unit.flags >> 1) & 1);
			if (dies_unanimated)
			{
				if (!function_a7670(unit_index))
				{
					function_d6bc0(unit_index);
				}
			}
		}
	}
	if (turn)
	{
		point2f face;

		switch (side)
		{
		case 3:
			face = facing;
			break;
		case 0:
			face.x = 0.0f - facing.x;
			face.y = 0.0f - facing.y;
			break;
		case 1:
			face.x = 0.0f - facing.y;
			face.y = facing.x;
			break;
		case 2:
			face.x = facing.y;
			face.y = 0.0f - facing.x;
			break;
		default:
			__assume(0);
			break;
		}
		function_edfa0(unit_index, &face);
	}
	return false;
}

/* the unit dies: the biped's death (0xe4a20), its player and actor let
   go, its weapons and grenades dropped, it leaves its seat, its requests
   end (unless a ragdoll timer runs, when forced) and its actions stop */
// score 58 (was 212): HELD lead to a byte match (needs the owner's OK for contributor 0xce470's parameter order; diff in
// build/r208/held-0xcaa60.patch). m3 lane 4 r208 (plain): three places where retail expands an existing function.
// (1) KEPT: 0x100430's flags argument is a two-byte aggregate passed by value (lane 10 r109's form: retail stores the
// word, `mov word ptr [esp + 0x44], 0`, and pushes the slot as a dword), definition in src/weapons.cpp, both callers
// here: alone 236 (1177 bytes; `push ebx` moves below the first call), 0xc58f0 244 -> 224. (2) KEPT: the hand loop's
// weapon through the existing function_cbd50 (retail's NONE-first `or edx, -1; cmp cx, -1`): alone 215, with (1) 58 at retail's
// 1175 bytes; all that differs from there (+0x25a) is one scratch-register step: the held object (+0x238) loads into
// EAX where retail uses ECX (retail sets `xor eax, eax` for 0xce470's mode before `mov esi, ecx`), and the two
// requests' zero/pool registers follow from it. (3) NOT kept alone: the two death requests as `memset; request.type =
// N; function_e6900(unit_index, &request);` in place of unit_perform_request (LTCG expands 0xe6900 and 0x1e77c0 at
// both sites, as retail) 91 (1179 bytes: retail's two block shapes, one rotation step late). With (3) and 0xce470
// declared (unit_index, object_index, mode) at its definition and both calls (0xcea70, here): MATCH in the plain
// check, 0xce470 and 0xcea70 still MATCH; without (3) that order gives 48. Other 0xce470 orders (diagnostic):
// (object, mode, unit) 164, (mode, object, unit) 168, (object, unit, mode) 163, each with 0xcea70 at 2; (unit, mode,
// object) 58. Also tried on 58: the held object in a named local used at the test and the call 58 (same code); the
// held object through the existing 0xccb80 at the test 156, at the test and the call 170 (1183 bytes), at every use
// with no holder local 177 (1190 bytes).
// Earlier at 212 (was 224, fast build): Round 4 of #1049, walked against retail statement by statement (0xcaa60-0xcaef4):
// no logic, field, offset, condition or callee difference; the 312 retail instructions are the same sequence as ours.
// Retail does not fold the base into the address of three 16-bit loads: the weapon state (0xcabc8 `add eax, ecx`,
// 0xcabca `mov ax, [eax+0xc]`) and the controller in each inlined request (0xcad7d/0xcad7f, 0xcae22/0xcae24). A
// block/player pointer read through twice (as 0xce520 does) gives that form, and the 3 added adds take back the
// one-instruction shift that made most of the old 224 (224 -> 212; size 1167, retail 1175). Earlier rounds: the bit-21
// clear is bit_vector_set (243 -> 229); each request handler is read before the request is cleared (226); the bit-1
// clear as bit_vector_set puts the flag load after the 1.0f load as retail (224). Still differs: (1) retail passes
// 0x100430's value from a stack word (0xcac08 `mov word [esp+0x44], 0` in the dead `knocked` slot, 0xcac1b reloaded as
// a dword; the callee uses only its low word and a 0x1df mask, so behaviour is the same) where ours pushes 0, and keeps
// NONE in edx before the test (0xcac01 `or edx, -1`) where ours branches with a jmp; (2) register picks: the
// flag-clear temp is EBX (ours EDX); the request zeroing uses EAX in the 0x1e block and ECX/EDX in the first/second
// request (ours EDX/ECX); the interrupted-callback state pointer is EBP, value EBX (ours the reverse); the 0x1e
// block's unit argument load sits after the stores in retail. Callers: 0xc42e0 stays 5, 0xca0b0 stays 370 (both as
// before in the same check). Tried: inline request helper 628; forced expansion 323; two-hand do/while 323; entry
// request workspace 324; zero aggregate 327; word local, volatile word local (219 but movzx and a size of 1176, not
// kept), word_flags_set local for the value 229 (folded to push 0); player pointer local, data base local, forceinline
// player helper for the controller read, weapon block pointer local with a single read 226/224 (folded, no change);
// hand loop's weapon index as `long = NONE; if (...)` instead of the ternary 215 (no jmp, but the word slot still
// missing).
// @retail 0xcaa60
void __stdcall function_caa60(long unit_index, long object_index, point3f const *point, bool knocked, bool force)
{
	s_unit *unit = UNIT_GET(unit_index);

	if ((1 << unit->type) & 1)
	{
		function_e4a20(unit_index, object_index, point, knocked);
	}
	if (unit->unknown13c != NONE)
	{
		unit->flags_134 &= ~0x20000000;
		unit->unknown264 = 0.0f;
		unit->unknown2bc = 0;
		unit->unknown2be = 0;
	}
	function_bb950(unit_index, true, g_510c54->field_2_3 * 10);
	long player_index = unit->unknown13c;
	if (player_index != NONE)
	{
		byte *player = (byte *)g_4e8c24->data + (player_index & 0xffff) * 0x21c;

		*(long *)(player + 0x30) = *(long *)(player + 0x2c);
		/* the player lets go of its unit: retail passes NONE in ebx */
		function_14cad0(player_index, NONE);
		function_152340();
	}
	if (unit->unknown130 != NONE)
	{
		function_a7bc0(unit_index);
	}
	long actor_index = unit->actor_index;
	if (actor_index != NONE)
	{
		unit->unknown25a = *(short *)((byte *)g_4f55f0->data + (actor_index & 0xffff) * 0x888 + 0x30);
		function_1e2a90(actor_index);
		unit->actor_index = NONE;
	}
	unit->unknown2e0 = g_510c54->game_time;
	bit_vector_set(&unit->flags_134, 1, false);
	function_d0e00(unit_index, 1.0f);
	unit->unknown148 = 0;
	s_unit *again = UNIT_GET(unit_index);
	byte *weapon_block = (byte *)again + again->unknown342;
	if (*(short *)(weapon_block + 0xc) > 0 && *(short *)(weapon_block + 0xc) < 0xf)
	{
		function_114e80(unit_index);
	}
	for (long hand = 0; hand < 2; hand++)
	{
		if ((&unit->current_weapon_index)[hand] != NONE)
		{
			s_weapon_control_flags flags;

			flags.bits = 0;
			function_100430(function_cbd50(unit_index, (&UNIT_GET(unit_index)->current_weapon_index)[hand]), flags, 0.0f);
		}
	}
	bit_vector_set(&UNIT_GET(unit_index)->flags_134, 21, false);
	if (unit->parent_index != NONE)
	{
		if (unit->parent_seat_index != NONE)
		{
			s_unit_request request;

			memset(&request, 0, sizeof(request));
			request.type = 0x1e;
			function_e6900(unit_index, &request);
		}
		else
		{
			function_cc590(unit_index);
		}
	}
	function_cece0(unit_index);
	s_unit *holder = UNIT_GET(unit_index);
	if (holder->unknown238 != NONE && g_4e6948->mode != 4)
	{
		function_ce470(unit_index, holder->unknown238, 0);
		holder->unknown238 = NONE;
	}
	function_ceb30(unit_index);
	if (!unit->unknown1f5 || force)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = 0x13;
		function_e6900(unit_index, &request);
		memset(&request, 0, sizeof(request));
		request.type = 9;
		function_e6900(unit_index, &request);
	}
	byte *state = (byte *)UNIT_GET(unit_index) + UNIT_GET(unit_index)->unknown346;
	if (g_4677c8[0x1a]->interrupted)
	{
		g_4677c8[0x1a]->interrupted(unit_index, 0x1a);
	}
	*(dword *)(state + 4) &= ~0x4000000;
	state = (byte *)UNIT_GET(unit_index) + UNIT_GET(unit_index)->unknown346;
	if (g_4677c8[0x1b]->interrupted)
	{
		g_4677c8[0x1b]->interrupted(unit_index, 0x1b);
	}
	*(dword *)(state + 4) &= ~0x8000000;
	state = (byte *)UNIT_GET(unit_index) + UNIT_GET(unit_index)->unknown346;
	if (g_4677c8[0x16]->interrupted)
	{
		g_4677c8[0x16]->interrupted(unit_index, 0x16);
	}
	*(dword *)(state + 4) &= ~0x400000;
	function_114240(unit_index);
}

/* the engine object's vtable as far as the weapon pickup check reads it */
class c_unit_engine_view
{
public:
	virtual void v00() = 0;
	virtual void v01() = 0;
	virtual void v02() = 0;
	virtual void v03() = 0;
	virtual void v04() = 0;
	virtual void v05() = 0;
	virtual void v06() = 0;
	virtual void v07() = 0;
	virtual void v08() = 0;
	virtual void v09() = 0;
	virtual void v10() = 0;
	virtual void v11() = 0;
	virtual void v12() = 0;
	virtual void v13() = 0;
	virtual void v14() = 0;
	virtual void v15() = 0;
	virtual bool may_pick_up_weapon(long player_index, long weapon_index) = 0;
};

/* which of the unit's hands (0, 1) and slots (2, 3) may take the weapon:
   free hands, a second hand for dual-wieldable weapons, a matching weapon
   replaced only by a fresher one, an empty weapon only when it adds
   rounds, not a fully used one for AIs; the player code and the engine
   have the last word, then the weapon learns its holder. A weapon's rounds
   are its magazines' (+0x22a, 0x10 bytes each), or its definition's
   (+0x2c4, 0x5c bytes each) for weapons 0x106030 says refill and, when
   counting a held weapon in a multiplayer engine mode 7 with option 0x20,
   for the dropped weapon of a player on a flagged team; retail expands both
   counts in place */
// MiniMax A (11-20): no new form, no lower score (508): retail keeps the pool in ECX and the unit in EDX
// MiniMax D (11-17): no new form, no lower score (492): the frame and the length agree, but the first block still loads the pool global into eax and the unit into ebp where retail loads the global into ecx and takes the first unit's row pointer in edx, and the slot loop's two induction registers and the frame slot layout follow that plan; the call to 0x106030 (src/weapons.cpp, another file) is expanded here where retail calls it out of line, and that file is not this lane's. BLOCKED-BY 0x106030.
// MiniMax E (11-16): no new form, no lower score (492): the frame and the length agree, but the first block still loads the pool global into eax and the unit into ebp where retail loads the global into ecx and takes the first unit's row pointer in edx, and the rest of the body follows that plan; the forms recorded below (the held index through the existing function_cbd50, the modes stored before the lookup, the empty/loaded pair declared first) all tie or regress.
// MiniMax E (11-15): no new form, no lower score (492): the call boundaries agree with retail's except that 0x106030 (src/weapons.cpp) is expanded here where retail calls it out of line, and that file is not this lane's. What is left in this file is the pool register, the base and index order of the first lookup and the frame slot layout.
// MiniMax E (11-20): no new form, no lower score (508): the frame agrees (0x3c) and the body is 1799 bytes against retail's 1785, but the first block still loads the pool global into eax and the unit into ebp where retail loads the global into ecx and takes the first unit's row pointer in edx, so the frame homes differ (+0x38/+0x40/+0x14 against +0x28/+0x2c/+0x24); the call to 0x106030 (src/weapons.cpp, another file) is expanded here where retail calls it out of line: BLOCKED-BY 0x106030.
// MiniMax A (11-20): no new form, no lower score (508): the head still loads the object pool into EAX and the table into ECX where retail loads the pool into ECX and keeps it in that register, the unit's pointer goes to EBP and a frame slot where retail keeps it in EDX, and the 0x106030 call boundary and the frame's flag bytes still differ.
// score 495 (was 508; Codex M455's 493 not kept at review, see below): Early object and tag homes differ.
// Early object/tag spills, magazine flags, later register/slot choices and the
// expanded 0x106030 call remain. The ordinary whole-file check confirmed the
// indexed pass and native countdown at 492 (530 before), then at retail length.
// Earlier 530 from 1032: Round 2 of #1049. The draft's logic agreed; the drop came from
// shape. Retail expands the round counts in place (the draft called a static helper): the slot loop's magazine loop
// reloads the unit and the definition count each pass and calls 0x106030 per magazine, the held-weapon loop reads
// the engine mode/team words each pass; the three flag tests
// are TEST_FIELD_BIT (load, shift, test dl,1) and the second-hand bit is read from the definition again; `empty`
// and `loaded` are declared with the other flags (registers DL/BL, as retail); the body sits in `if (0xcd6a0)` with
// one `return result` so the early exit shares the epilogue (prologue now identical); the definition-match tests are
// repeated, not a bool. Still differs: register and spill-slot choices only (retail keeps the weapon and definition
// pointers in EDI/ESI until `push ebp`, spills them at 0x18/0x24 and the unit offset at 0x2c; ours spills early to
// 0x14/0x18, so most later [esp+N] differ), the slot loop's two induction registers (retail EBP=0x5c step, EBX=0x10;
// ours the reverse), the order of two loads in the match loop, the modes pointer in EBX versus ESI, and 0x106030,
// which retail calls and ours inlines. A file-scope inline_depth(0) pair around this function keeps it a call
// (482) but is not kept, as it doesn't give a match.
// Tried: weapon looked up before the unit 510; first_slot or total declared elsewhere 483/482; state word as
// short-array index, branch order swapped in the magazine loop, magazine pointer arithmetic 482 each; `break`
// replaced by `return result` inside and `return false` after the loop 490 (separate early epilogue); helper static
// function for both loops 780-1032.
// Round 87: the first magazine pass uses its ordinary index for both real
// strides, which compile to pointer steps and a countdown as in retail.
// Body pointer steps 530; slot indexing 530; tag-pointer rename 530;
// shared initial headers 512/1809 (NOT kept: mixed cached/direct pool reads);
// indexed magazines 492/1785; per-arm held sums 510/1809; direct empty answer
// 506/1767; library zero initialization 530. NOT kept: the per-arm held sums
// and direct empty answer; the indexed pass is confirmed by the plain check.
// Round 198 (m3 lane 4, fast; all restored): the held index through the existing function_cbd50 (retail's
// NONE-first `or eax,-1; cmp si,-1; je` shape in the hand loop) 498 (aligned 344 -> 299); on it, modes[hand] and
// modes[hand + 2] set before the lookup (retail stores them first) 511 (1799 B, aligned 283); the second hand
// loop's written-out 0x106030 test as a call to function_106030 539 (ours then inlines both sites and calls
// 0x159dd0 at the second, retail calls 0x106030 at the first and inlines both at the second); empty/loaded
// declared first 498; the magazine count read at each use 496. A __declspec(noinline) on this file's
// declaration of 0x106030 (diagnostic, reverted at once) leaves it inlined (498). Ours keeps
// weapon->definition_index and the pool data pointer in frame slots across the slot loop because the inlined
// 0x106030 writes no memory; retail's call to it forces the reloads it shows.
// MiniMax E (11-14): no new form, no lower score (492): the pool read for the two header lookups still compiles to
// `mov eax,[0x4f4eac]; mov ecx,[eax + 0x44]` where retail loads the pool into ECX and reuses that register for the
// data pointer (`mov ecx,[0x4e0300]; mov ecx,[ecx + 0x44]`), so retail's first lookup is `mov edx,[ecx + eax + 8]`
// (the data as the base) and ours is `mov ebp,[eax + ecx + 8]` (the offset as the base). Worse: the pool and the data
// in locals (the file's matched pattern) 500 (the data then takes EBP and EBP is pushed, retail keeps the data in
// ECX); the data as a local of g_4e0300->data 500; the headers array in a local 500; the pool local used at both
// lookups 492 (no change); the data local for the unit only and the macro for the weapon 507; empty/loaded declared
// before the other flags 492 (no change). Still differs: the pool register, the base/index order of the first
// lookup, the unit in EBP (retail keeps it in EDX and stores it), the weapon definition in a frame slot (retail keeps
// it in ESI), the empty flag in a frame byte (retail keeps it in DL), the slot loop's induction registers and the
// frame slot layout.
// P554: Scan-only outcome scope 492; complete matching-slot phase 493; uniform existing
// object provider 507; both scan outcomes as bytes 492; incoming-weapon/tag storage names
// 492/492; indexed slot pass on the native magazine baseline 492; complete ordered mode
// admission 513. NOT kept: no permitted native spill repair; complete original body restored.
// P576: Slot pointer body step, twice-used magazine receiver and paired scan names 492/492/492;
// rounds-accumulation/first-slot lifetimes 511/492; actual modes/dual memset 492/492; eager final mode admission 521.
// NOT kept: ties or regressions. Native early object/tag spills, scan flag homes and query-call boundary remain; whole body restored.
// MiniMax R (11-17): no new form, no lower score (492): the slot pointer body step, the twice-used magazine receiver and the paired scan names measure 492 each, and the native early object and tag spills and the query-call boundary still differ.
// b9K (11-17) walk against retail, fast build on r840: every statement, jcc sense, offset, local type and callee
// argument agrees (magazine pass, slot loop, hand loop, dual/first-slot/empty blocks, 0x1509e0 with the player in eax,
// the 0x40 call with (player, weapon)); no behaviour difference found. Floats agree: held > weapon at +0x184 is
// comiss+ja (0xcdbad), the == 1.0f test ucomiss/lahf/test ah,0x44/jnp (0xcddfb-0xcde06, 1.0 at 0x45dbc0). One change,
// retail's statement order: modes[hand] and modes[hand + 2] are stored (0xcda24, 0xcda28) before the held-weapon
// lookup (0xcda2b-0xcda4a); the loop head then has retail's opcodes and registers (pool in ebp, tag table in ebx,
// 0xcd9ed-0xcda20; slot numbers differ) but modes is reloaded into eax after the loop where retail uses ebx: 492 ->
// 508, 1799 against 1785 bytes. Measured, not kept: the held index through function_cbd50 (0xcbd50; retail's
// 0xcda3e-0xcda4a is its body inlined, NONE first, and this file calls it elsewhere) 498, with the stores first 511;
// the engine answer as a ternary, the definition looked up before the compare (0xcdc4c) 508 (no change); rounds set to
// 0 before the tests (retail's xor edi,edi at 0xcdca4) with an if in place of the ternary 509; empty/loaded swapped,
// unit after weapon 498. The rest is 0x106030: retail calls it at 0xcd96e (its four other callers too) and expands it
// with 0x159dd0 at 0xcdcaf-0xcdd24; ours inlines the first site (cached definition index, extra state slot, shifted
// frame).
// Y616: One indexed scan entry test 574, count at scan boundary 506, shared
// header ordinals 510, capacity continue 508, nonzero rounds first 508,
// scan outcome names and loaded-first declaration 508.
// NOT kept: shared per-pass slot index 496 moves length to 1802/1785.
// Signed short rounds 467 tests AX where retail tests EAX. Frame 0x3c
// agrees, but early pointer homes and the refill query call remain.
// MiniMax G (11-20): no new form, no lower score (508): the pool global is still loaded into EAX where retail loads
// it into ECX, and the first unit's row pointer into EBP where retail uses EDX, so the frame homes and the two
// induction registers follow; the call to 0x106030 is still expanded inline here while retail calls it out of line:
// BLOCKED-BY src/weapons.cpp.
// Tag-only cursor, state-only cursor, then equality latches 494/508/494/508.
// Inclusive last tag or state ordinal 508/510; paired advancing cursors with
// one remaining count 493; both indexed with equality latch 508. Kept the
// paired cursors. One scan admission, both steps and the DL/BL flag roles
// agree with retail. Early spills and the expanded refill query remain.
// Review (m3, 11-20): the 493 not kept: a countdown with two cursors stepped by hand at the end of the body is
// a comma loop in separate statements (match-only, as on 0x29e0f0 11-20). Code back to main's indexed loop.
// Masked-index helper for unit, weapon, or both 506/508/506. Object-header
// accessor 508 for each. Initial pool data shared 508, deferred unit lookup
// 507 at retail length, and existing single-weapon rounds query 532.
// NOT kept: masked unit gains two with a 0x40 frame, and the deferred lookup
// gains one with an earlier difference. The refill call boundary remains.
// Single magazine classification 515, capacity guard with loaded precedence 512, scan mask 526,
// paired Boolean accumulation 526, provisional empty result 494, usable and empty counts 518,
// loaded count 508, any usable and all empty 508. NOT kept: the provisional result reaches 1785
// bytes but writes the final flag inside the scan, clears it afterwards and leaves the early spills.
// The early EBP save and unit/tag spills remain. Typed magazine block reads for the pickup, matching slot
// or held weapon and their four combinations all score 508. Using a reused pickup magazine block pointer
// with all three typed lookups also scores 508. The frame stays 0x3c and the refill query remains expanded.
// M3 lane 3 r332 (fast with its seven matched callers, all MATCH; control 508, aligned 331, masked 126): both entry
// lookups sort index-first here (the index*12 temporaries rank above the pool data), where retail's unit lookup is
// data-first and its weapon lookup index-first. Weapon looked up first 469 (aligned 376, masked 132: a positional gain
// only, the head no closer, a declaration order picked by score, not kept); weapon and its definition before the unit
// 470 (aligned 351); the second-hand flags read from the same weapon definition 537 (1735 B); the hand loop's held
// index through the existing function_cbd50 with the weapon first 498 (aligned 292; the call alone is 511 on this
// body); the hand loop reading the entry `unit` 533 (1825 B). Body unchanged.
// M3 lane 11 r191 (H2M_FAST with its seven matched callers, all MATCH; control 508, aligned 331, masked 126): retail
// looks the unit up first (data-first) and the weapon second, as here. Combinations: the unit looked up just ahead of
// the slot loop with the weapon alone at the top 531 (1763 B), with the magazine count read at each use 531, with
// empty/loaded declared beside the weapon too 531; the weapon looked up first with the count read at each use 467
// (aligned 376, masked 133), with empty/loaded declared beside it 469 (aligned 376): positional gains only, the head
// further from retail's, not kept. Body unchanged.
// M3 lane 4 r290 (fast with its seven matched callers, all MATCH; control 508): the magazine pass without the outer
// `magazine_count > 0` test (retail tests the count once, ours again at the loop) 577 (1863 B); the slot loop indexed with
// the slot read at each use 508 (same code); `weapon_empty = empty && !loaded;` 508 (same code); the held definition index
// compared at each use 508 (same code); the held weapon's state byte read at each use 526 (1815 B). Reading: the entry's 9
// extra rows and the slot loop's 15 come from 0x106030's expansion at the slot loop (its `state == 2` read hoisted into a
// frame cell, an extra guard and spills), where retail calls it out of line as its four callers in src/weapons.cpp do:
// BLOCKED-BY 0x106030 (that file was another lane's this round). Body unchanged.
// M3 lane 12 r219 (fast with 0xa3420, 0xcd0c0, 0xe5470, 0xe9000, 0x106030, 0x1008f0 and 0x100b40; control 508, aligned
// 331): the slot loop's per-magazine body is matched 0x1008f0 with its own-weapon flag set (retail looks the weapon up
// before the 0x106030 call and steps both magazine strides as 0x1008f0 does); written as that call 532 (1815 B, aligned
// 321): the call is expanded and its 0x106030 is then expanded inside it, so the slot loop is no closer; the held-hand
// loop through it as well 589, that loop alone 588 (both 1870 B, and 0x1008f0 itself goes 0 -> 26). A guard on the
// magazine count around the slot loop's magazine loop (diagnostic) 526 (1815 B; 0x106030 stays expanded). The unit
// lookup's index read into a named absolute index first, or both lookups through one header-array local, 508 each
// (same code: the pool data temporary still ranks under both index temporaries, where retail's unit lookup is
// data-first). Body unchanged.
// M3 lane 3 r343 (fast with its seven matched neighbours, all MATCH; control 508, aligned 330, masked 319): retail's
// pickup tail keeps the no-engine path on the join (`mov al, bl` before the engine test, `test al, al; mov bl, al`
// after it) where ours threads it to the 0x1060a0 call: the engine answer in its own flag (`bool allowed = true; if
// (engine) allowed = ...; result = allowed;`) 509 (aligned 324, masked 313; the same code with `allowed = result`),
// declared ahead of the engine lookup 510 (1801 B; aligned 322, masked 311; the tail is then retail's instruction for
// instruction, one row late), not kept as the count rises. Retail reads the held weapon's state byte after the
// definition flag test (ours before it): with the flag, the state in an else arm 541 (1736 B, the frame changes),
// through a const reference 528 (1816 B). The magazine pass as a do-while under its count test 495 (aligned 337, masked
// 327: the countdown becomes an up-counter with a reloaded bound; a positional gain only, not kept). Body unchanged;
// BLOCKED-BY 0x106030.
// M3 lane 4 r298 (h2m fast with 0x106030, 0x1008f0, 0x100b40 and the matched callers; control 508): retail's two
// refill sites both have 0x1008f0's own-weapon shape (rounds zeroed, then definition or magazine rounds). The slot
// loop through `function_1008f0(m, *slot, true)` 532 (1815 B; 0x106030 still expanded in it), with the held loop's
// refill test as a 0x106030 call as well 516 (1810 B, but matched 0x1008f0 0 -> 26); the slot loop's bound as the
// entry's `magazine_count` 508 (same code); the entry definition read through a fresh `UNIT_GET(weapon_index)` 496
// (positional only, a second path to the same data: match-only lead), with the 0x1008f0 slot loop 529; the slot's
// weapon index read once ahead of the magazine loop 496 (1802 B, aligned 331 -> 321, but retail reloads it each pass:
// a one-use local, match-only lead). Body unchanged; BLOCKED-BY 0x106030.
// M3 lane 16 r228 (h2m fast with 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0, 0x106030, 0x1008f0 and 0x100b40, all
// MATCH; control 508, aligned 432, masked 331). Kept 508 -> 508: the held-weapon loop's written-out 0x159dd0 test as a
// call to the existing function_159dd0 (the same code: LTCG inlines it). Measured, not kept: every lookup through the
// inline unit_at_masked_index 506 (1767 B; 0x106030 still expanded at the slot loop); a count guard around the slot
// loop's magazine loop 526 (1815 B); 0x106030 alone in its own /Ob1 file 515 (1751 B, aligned 316, masked 237: the slot
// loop then calls it and is retail's but for the EBX/EBP roles, while the entry keeps the pool global in EBP across the
// first magazine pass where retail re-reads it at each lookup and gives EBP to the pass's count; a flags move is
// match-only); the hand loop's held index through function_cbd50 511 (masked 283), with the holder lookup in the
// argument 511 (same code). BLOCKED-BY 0x106030.
// M3 lane 7 r270 (fast screen with 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0, 0x106030, 0x1008f0, 0x100b40 and
// 0xcd6a0, all MATCH; control 508, aligned 331). Body unchanged, 508 -> 508; HELD lead 338 (1770 B, aligned 110, frame
// 0x3c as retail, 0x106030 still MATCH, confirmed with the fast check). The BLOCKED-BY 0x106030 reading is superseded:
// the callee's file flags are not the cause. Retail calls 0x106030 at the slot loop and expands it (0x159dd0 with it)
// at the held loop because the inliner rates each call site by the tests and loops ahead of it. Measured here with
// extra real tests around each site: every two-way test on the way halves the site's rating, wherever it sits in the
// enclosing chain; `a || b` written in place rates its body 0.75 where the same test in an inline helper rates 0.5; a
// `for` loop that only precedes the site raises the rating of everything after it, while a `while` or `do`/`while`
// loop, or a loop inside a forced-inline helper, does not. Main's slot site is two halvings hotter than retail's (it
// is expanded with one extra test and called with two: 494, 1785 B; one test of any kind 526-528), and the held site
// rates 8x the slot site (0x106030 expanded there up to four extra tests, 0x159dd0 inside it up to two). The lead
// gets both halvings from source: the first magazine pass as a plain `while` over the two flags without the count
// guard, and the definition-match test of the three places through one forced-inline helper. With these the slot
// loop is retail's to the byte and the entry and first pass differ by two frame homes 4 bytes off. The rest of the
// lead: the slot's magazine rounds and the held weapon's total through the existing function_1008f0 (weapon only),
// the held index through the existing function_cbd50, the first held weapon's two dual-wield flag bits through a
// second forced-inline helper, the held loop's two lookups named once, and in 0x106030 a local for the player index
// used as the 0x159dd0 argument only (a field read twice is narrowed at its second read once the callee is expanded
// with its own callee, which costs a frame slot; the local keeps 0x106030 matched and gives retail's 0x3c frame).
// HELD, not kept: two new one-caller helpers, a declaration order and a one-use local inside 0x106030, and no
// helper-free subset is keepable (the existing-function calls only 600; with the `while` pass 575-644; function_cbd50
// alone 511; the held total through function_1008f0 alone 560). Also measured: 0x106030's body written out at the slot
// loop 467 (0x159dd0 still a call there; a helper's body written out by hand, not kept); the held site as a direct
// 0x106030 call 495; no loop form without a helper (do/while, `while` without the guard, a switch, several nestings)
// stops the slot site's expansion. Left on the lead (110 rows): the unit offset and unit pointer homes 4 bytes off;
// the entry's flag block (retail looks the weapon up data-first, keeps the definition pointer beside the flags word
// and reads the word again for the second-hand bit where ours shares the read: eleven forms without effect, the two
// flag bytes in one aggregate 381); the first hand loop (retail holds the pool global and the definitions table
// across it and reloads the unit offset from the frame); the held weapon's state byte read after the definition flag
// test (a read at each use is worse); the modes pointer's register after the hand loop; the weapon-empty block's
// separate `!has_rounds` store (ours merges it); the pickup tail's join.
// M3 lane 5 r293 (reduced-image screens with 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0, 0x106030, 0x1008f0, 0x100b40 and 0xcd6a0,
// all MATCH; control 508 at 1799 B): the dual-wield pair as `bool dual[2] = { false, false };` 526 (1815 B); the pickup
// loop's player index read from the unit at each use 508 (same code); the dual-wield pair stored second first 527
// (1815 B); the hand loop's holder lookups through the entry's `unit` 533 (1825 B); the held weapon's state byte as
// `byte` 508 (same code). Body unchanged.
// M3 lane 13 r203 (fast screen with 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0, 0x106030, 0x1008f0 and 0xcd6a0, all
// MATCH; control 508). Measured 508 -> 494 (1785 B, retail's length; fast and plain), held by machine 3 (the batch
// full check with this form and the 0xfc030 one lost the layout-sensitive 0x185be0): the first held weapon's NONE
// test and its two dual-wield bits in one `||` condition over one copy of the two stores. Retail shares that block: the NONE
// `je` and the failed bit tests both reach the one `mov ebx, [esp + 0x58]` / two byte stores block. On it: the
// second-hand bit read through a fresh lookup 494 (same code); the weapon's own two bits read in place without the
// flags local 494 (same code); the hand loop's held index through the existing function_cbd50 498 (aligned 222 ->
// 202, positional rise); empty/loaded declared inside the first pass's count test 494 (same code); the held-total
// block with the held weapon and its count named ahead of the definition compare (a nested if) 488 (1799 B, aligned
// 253), with the definition pointer named there instead 492 (1799 B, aligned 247; retail forms the held definition
// before that compare). Still BLOCKED-BY 0x106030 (expanded at the slot loop where retail calls it).
// M3 lane 4 r314 (H2M_FAST with 0x106030, 0x1008f0, 0x100b40, 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0, 0xcd6a0
// and 0xcbd50, all MATCH each run; control 508). Lane 7 r270's held lead rebuilt on this body without its change
// inside 0x106030: 329 (1791 B, frame 0x40 against 0x3c; 0x106030 stays MATCH). On it, the dual-wield helper used
// for the weapon's own test as well (two sites) 319 (1791 B, 53 differing rows when aligned; with the 0x106030
// argument-only local 328 at 1770 B, frame 0x3c, 36 rows); the first magazine pass back as a `for` loop 554
// (1839 B: the slot site expands again); the definition-match helper and the dual-wield helper written out 554;
// the count guard ahead of the `while` 319 (same code); the slot loop through a slot pointer 321. HELD lead (held
// as a patch): the `while` pass and the two forced-inline helpers are match-only forms, and the frame's last cell
// needs the local inside 0x106030. Body unchanged.
// M3 lane 16 r243 (H2M_FAST with the same ten neighbours, all MATCH each run unless noted; control 508, lane 4's
// held lead re-measured 319). New cause: in retail the store into the held-index pair ends the pool data pointer's
// value (the hand loop reads the pool's data twice per pass, keeps the pool global in EBP and the definitions table
// in EBX, and reloads the unit's row offset from the frame), as a store into an escaped local does. On the 319 lead:
// the pair passed to an undefined extern (diagnostic) 382 at 1805 B with that hand loop; the dual-wield pair filled
// through an inline reader that reads its own pointer parameter through the parameter's address (`long const *const
// *reference = &held; (*reference)[hand] != NONE`) 371 (1796 B, the same effect); a pointer to the element, a cursor
// over the pair, the value read back, an empty inline call, a plain inline reader and a non-static reader 319 each
// (same code); one cursor shared with the slot loop 321; the hand loop in a `__forceinline` helper 472 (1785 B), as a
// plain static one 663. With the reader and the argument-only local inside 0x106030 (lane 4's 328 form) 237 at
// 1785 B, retail's length and 0x3c frame. On that: the engine's answer through a small inline helper (`bool result =
// true;` ahead of the engine lookup; the same in place) 236 with retail's pickup tail; the held weapon's state byte
// read at each use 343 alone, 347 with the engine helper (1801 B, but 16 differing rows when aligned); the match
// helper taking the other weapon's pointer (retail loads the weapon's own definition index first in the first-slot
// loop) 347 (14 rows); the holder's slot as `long held_index = NONE; if (index != NONE) held_index = ...;` on a named
// holder 345 (12 rows: the hand's sum is then formed first); and the dual-wield helper reading the flags word once
// per test through a named definition pointer 4 at 1785 B (`check.py --fast` agrees, the ten neighbours MATCH): the
// definitions table then outranks the unit's row offset by one for EBX. The four rows left are swapped address
// operands (`[offset + data + 8]` twice, the weapon-empty loop's `[difference + address]` and the last loop's hand
// sum); they follow the function's symbol count: the same body with 220 unused initialised locals at the top
// (diagnostic) is a byte MATCH, 200 and 240 give 1, 260 gives 2, so retail's body carried about that many more
// symbols ahead of the loops' temporaries. Did not move it: the file's masked-index getter at the held weapon, the
// holder or inside the dual-wield helper (same code), the dual-wield helper taking the weapon pointer (345), the held
// index read back from the pair (345), the pair's element written without a local 360, the first held weapon's two
// tests as separate branches 343, main's ternary holder 361, main's hand-written held-total loop 416. Without the
// local inside 0x106030 the 4 form measures 373 (1798 B). HELD lead (held as a patch, both files): 0x106030's file
// was another lane's this round, the helpers and the own-parameter read are match-only forms, and the symbol count
// is still open. BLOCKED-BY 0x106030 (the argument-only local). Body unchanged.
// M3 lane 8 r288 (fast screen with 0x106030, MATCH; the held 4 form rebuilt on today's tree, 4 at 1785 B).
// Diagnostics on it: 220 unused initialised locals at the if-block's top a byte match again; 28, 60 and 92 give 4, 5
// and 5 (no 32-symbol period); the 220 placed ahead of the hand pair or after the last loop 454 (1793 B). Forms on
// the 4 form: every unit lookup through the file's unit_at_masked_index 424; the first magazine pass as a plain
// inline helper returning `empty && !loaded` 557 (1731 B, kept out of line), forced inline 6; the definition-match
// helper taking the two weapon indices with its own lookups 643 (1913 B); the dual-wield pair as plain `!= NONE`
// tests 326 (1772 B). Body unchanged.
// M3 lane 14 r208 (fast screens with 0x106030, 0x1008f0, 0x100b40, 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0,
// 0xcd6a0 and 0xcbd50, all MATCH; control 508). KEPT (first held at review because the full check lost 0xc2d00,
// a layout-sensitive function, then landed by machine 3 once that loss was accepted): the held-total loop's
// hand-written copy of 0x106030's body (the engine state, the item flag, the owner's player and the 0x159dd0 test)
// replaced by a call of the existing function_106030 on the held weapon, 508 -> 495 (1815 B; the call pattern is
// unchanged: 0x106030 is still expanded there and at the slot site); the plain check of the whole file agrees. On
// main's body: `dual` cleared by two
// byte stores 526 (1815 B); modes cleared by four byte stores 528; the slot loop indexed with a per-pass slot
// pointer 508 (same code). On the kept form: dual's two stores 545; the slot rounds through the existing
// function_1008f0 552; the held total through function_1008f0 574, both 612; the holder's slot as `held_index =
// NONE; if (index != NONE) ...` 491 (aligned 352 -> 304; four points, a lead); the state byte read at each use 545;
// the first magazine pass as a plain `for` with no count guard 597; the held-definition test nested inside the
// dual test 505, with the if-form holder 515; the `hand_dual` copy dropped (`if (!dual[hand]) modes[hand] = false;`)
// 495 (same code); the holder read through the entry's `unit` 553. Lane 8 r288's held 4 form rebuilt on today's
// tree (both files): 4 at 1785 B with every neighbour matching; on it 1 to 8 or 16 unused initialised locals at the
// if-block top 4 each and 220 a byte match (diagnostic), so the four swapped address sums need some 220 more symbols
// ahead of the temporaries, which no small natural edit gives.
// M3 lane 15 r206 (fast screens with the same ten neighbours, all MATCH; control 495, aligned 352). On today's body:
// lane 13 r203's one `||` over the first held weapon's NONE test and dual-wield bits 510 (1799 B, aligned 348), with
// the if-form holder 515 (aligned 299); the first pass's state test inverted 495, as a `while` under the count guard
// 495, with `<= 0 continue` 495 (same code each); the magazine and state pointers ahead of the count guard 510; the
// second-hand bit read first 510; the dual pair stored ahead of the second-hand test 495; the dual-wield if/else
// swapped 487 (the not-dual stores move to the front where retail lays them out last: positional only, not kept);
// `total += rounds` ahead of the flag store 488 (a memory add where retail loads, adds and stores around the flag
// store: positional only, not kept); the first-slot store after the slot's magazine loop 495; the slot loop's count
// test as if/else 495; `rounds <= 0 continue` 495; `continue` forms in the first-slot loop 508 (1793 B) and the last
// loop 495. No existing helper does the definition-match test. Body unchanged; BLOCKED-BY 0x106030.
// M3 lane GC r39 (31 untried fast trials across 2 batches with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0
// MATCH each run; control 495 at 1815/1785 B, +0x2, fr 0x40, al 352; body unchanged). Tested existing matched weapon
// flag queries never tried here before (`function_101640`, `function_101240`) and helper-free slot-site halvings:
// `function_101240(held_index)` with `held_weapon` local matches retail's entire flag-before-state held-weapon check
// verbatim (`509`, `1799 B`, al `352 -> 266`; in-place `UNIT_GET(held_index)` `545`); `function_101640(weapon_index)`
// alone `510` (fresh `second_hand_only` raw or TEST_FIELD_BIT) / `495` (through `local_67e06b`); `function_101640` at
// both sites `510` (combined `||` `1799 B`, al 314, mk 123; separate `510`); `function_101240` + `function_101640`
// (held[0] or both) `509`/`510` (`1799 B`, al 266/265; with in-place state `525`, + `cbd50`/`if`-holder `515`, +
// `function_1008f0` slot/both `512`/`590`); `function_101240` + `cbd50`/`if`-holder `545`/`545`; `function_101240` +
// `function_101640(held[0])` + `if`-holder `487` (`1815 B`, al 240, mk 117; NOT kept: combination whose parts alone
// regress). Helper-free `0x106030` call-site halving: plain `while` first pass (no count guard) + `function_101640`
// keeps `0x101640` out of line (`495`/`496`, `1785 B`, + `1008f0`+`cbd50` `543`), while plain `while` + a count guard
// around the slot magazine loop stops `0x106030` from expanding at the slot loop with zero new helpers while keeping
// it expanded at the held loop (`magazine_count > 0` `486` at `1785 B`, al 259, mk 117, NOT kept: redundant guard
// repeating the loop's own test; `*(long *)(def + 0x2c0) > 0` `516` at `1767 B`, + `101240` `503`, + `101640` `503`, +
// `cbd50`/`if`-holder `513` al 244/243 mk 111, + `1008f0` slot/both `639`/`615`/`597`; `while` slot loop `511`).
// Still BLOCKED-BY 0x106030 (frame cell in weapons.cpp) and the held-pair escape / symbol-order residuals.
// M3 lane GA r106 (15 untried fast trials across 2 batches with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0
// MATCH each run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): existing
// `unit_action_pool_hand_weapon_get(g_4e0300, unit_index, hand)` 491 (`1815 B`, matches retail `or eax,-1; cmp; je`,
// under bar); `unit_weapon_in_slot` on one `unit_weapon_view_get` 491, on two lookups (`0x1509e0` idiom) 545 (`1831 B`),
// + `function_101240` + `function_101640` 511 (`1799 B`). Helper-free `0x106030` slot-site halving: `while` magazine
// pass inside `if (magazine_count > 0)` + `bool same_def` in slot loop keeps `0x106030` a call with zero new helpers
// (`512` at `1767 B`, mk `124 -> 108`, one-use bool; without `if` guard `515`; each part alone `495` still expands
// `0x106030`; + `101240`/`101640`/`uap`+`1008f0` `507`, + `101240`/`101640`/`uwi` `512`, both leave `0x101640` a call);
// `while` magazine + `while` slot 511, + negated `&& continue` slot 511 (both still expand `0x106030`); nested first-slot
// match without `continue` 499 (`1785 B`); `if (has_rounds) ... else` weapon-empty loop 495 (same code); direct engine
// null check in pickup tail 514 (`1824 B`). Still BLOCKED-BY 0x106030 and held-pair escape / symbol-count residuals.
// M3 lane GA r114 (16 untried single-file fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000, 0xcbd50,
// 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH each
// run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): helper-free slot-site inliner forms
// (De Morgan `!(a != x && b != x)` 495, nested `if (a != x) { if (b != x) continue; }` alone 495, + `while` first
// pass inside `if` 495, + `while` first pass without `if` 506 at 1799 B, + `do-while` first pass 498, `while` first
// pass + `while` inner `m` loop 495) all keep `0x106030` expanded at both loops. On today's 495 body: `long rounds = 0;
// if (count > m)` in slot loop, direct `unit->weapon_object_indices[i]` indexing, and `TEST_FIELD_BIT` on
// `second_hand_only` tie 495 (same code); `do-while` first pass 498; direct `function_cbd50(unit_index,
// (&UNIT_GET(unit_index)->current_weapon_index)[hand])` 491 (-4 under keep bar); `short i` first pass 544 (1831 B);
// held-total `long rounds = 0; if (count > m)` 548 (1831 B, fr=0x44; + slot `rounds = 0` 548; + `held_def` ahead of
// compare 547; + in-loop `UNIT_GET(held[hand])` 551 at fr=0x40). Still BLOCKED-BY 0x106030 and held-pair escape /
// symbol-count residuals. Body unchanged.
// M3 lane GA r119 (15 valid untried single-file fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH
// each run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): typed local weapon-definition and
// magazine structs eliminate the `loaded` stack spill and match retail's `dl`/`bl` first-pass flags at 509 (1799 B);
// reloading `*(long *)(local_67e06b + 0x2c0)` in the first `for` condition 493 (-2 under keep bar, 1815 B); `short m`
// in slot and held loops 517 (1809 B, fr=0x3c, +0x1e); `short hand` in the four hand loops 519 (1823 B); held-loop
// `continue` shape 501 (1785 B); pickup-tail ternary engine check (in-loop or split `if (result)`) 501 each (1819 B);
// AI-block `for` loop clearing `modes` 511 (1802 B); per-branch `UNIT_GET(*slot)` in slot loop 545 (1831 B); `empty`/
// `loaded` declared inside `if (magazine_count > 0)`, multi-use `slot_weapon_index`, `rounds = 0` before
// `function_106030(*slot)`, `if`-assigned `dual`, `memset` for `modes`/`dual`, and multi-use `held_index` in the
// weapon-empty loop all tie 495 (1815 B, same code). Every single-file trial still expands `0x106030` at both loops.
// Still BLOCKED-BY 0x106030 and held-pair escape / symbol-count residuals. Body unchanged.
// M3 lane GA r122 (15 untried single-file compiled fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0
// MATCH each run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40, al=352, mk=197; body unchanged): combining
// the first-pass `*(long *)(local_67e06b + 0x2c0)` loop bound with the `if`-form holder, with
// `unit_action_pool_hand_weapon_get(g_4e0300, unit_index, hand)`, or with `function_cbd50` gives 489 each (-6 under
// keep bar, 1815 B, al=305, mk=197); inline `bool can_pick_up = true;` in the pickup tail matches retail's entire
// `mov al, bl; je; ...; test al, al; mov bl, al` engine-check sequence verbatim at 505 (1816 B, al=344, mk=194);
// forming `held_weapon` and `held_def` before the weapon-empty definition compare 505 (1804 B); combining all four
// (`if`-holder + `0x2c0` reload + early `held_def` + pickup `can_pick_up`) 497 (1816 B); slot-loop ternary `rounds`
// (matching the held-total loop), that with a `while` first pass, and using `magazine_count` in the slot loop all
// tie 495 (1815 B); inverting `if (!function_106030(...))` in the slot loop / both loops 495 / 494 (1815 / 1806 B);
// multi-use `same` bool / nested `if` in the first-slot loop 525 / 501 (1813 / 1785 B); `held[0] != NONE` first 510
// (1799 B, mk=191); early `return false` on `!function_cd6a0(...)` 570 (1837 B, fr=0x44). Every single-file trial
// still expands `0x106030` at both loops. Still BLOCKED-BY 0x106030 and held-pair escape / symbol-count residuals.
// Body unchanged at 495.
// M3 lane 1 r228 (fast screens with 0x106030, 0x1008f0, 0x100b40, 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0,
// 0xcd6a0 and 0xcbd50, all MATCH unless said; control 495 at 1815 B, frame 0x40). Diagnostics on the frame's extra
// cell, each reverted at once (0x106030's file was another lane's this round): retail's own 0x106030 loads the
// owner's player index once (`mov eax, [ecx + 0x13c]; cmp eax, -1; je; push eax`) and its expanded copy here does
// the same in ECX, then shifts by CL. With the player index in a local of 0x106030 used for the test and the
// argument 467 here (1799 B, frame 0x3c) but 0x106030 itself 2 (first difference +0x43); the local used for the
// argument only 508 (1799 B, frame 0x3c, 0x106030 MATCH: lane 7's form re-measured on this body); the juggernaut
// test taking a `long` (so that the argument is not narrowed) 508 with frame 0x3c, but that function then differs
// by 13 and 0x159dd0 by 1: its 16-bit parameter is retail's and not the cause. Lane 16 r243's held lead rebuilt on
// today's body (the `while` first pass, the two forced-inline helpers, the own-parameter reader, function_1008f0 at
// both rounds sites, the if-form holder, the engine helper, the argument-only local in 0x106030): 4 at 1785 B, the
// same four swapped address sums. New on the symbol count: 210 or 220 unused initialised locals at the if-block top
// give a byte match, 200, 230 and 240 give 1; the same 220 locals at the function top match too, and so do 220
// locals declared inside a forced-inline helper called once at the block top. So symbols that arrive with an
// expanded callee count like the function's own, and the window is about 205 to 225 more symbols ahead of the
// loops' temporaries: what lookups through inline functions with locals of their own would leave where this body
// uses macros. Two such getters on the lead: every unit lookup through a new inline getter with a header-pointer
// local 424 (1785 B; the sums' operand order moves at once, as with the file's masked-index getter), that plus the
// definition lookups through a getter with an index local 502 (1769 B). Nothing kept: the lead still needs the
// local inside 0x106030. Body unchanged at 495; BLOCKED-BY 0x106030 (the argument-only local) and the symbol count.
// M3 lane 5 r311 (H2M_FAST with the fifteen peers listed above, all MATCH each run; control 495, aligned 352,
// register-masked 136). The 4 lead was not rebuilt: 0x106030's file was another lane's this round. Plain forms:
// `second_hand_only` from the `weapon_flags` local (one read for both tests) 495 (aligned 354); the weapon's own
// definition pointer reused for the flags, no second lookup, 525 (1751 B, aligned 292, masked 142); the four mode
// clears after the actor test as one dword store like the top 511 (1802 B); the slot weapon looked up once per slot,
// ahead of its definition compare, 545 (1831 B); the hand loop reading the unit pointer already held 553 (1841 B).
// Body unchanged; still BLOCKED-BY 0x106030 and the symbol count.
// M3 lane 8 r300 (fast screens with the fifteen peers, all MATCH each run; control 495). The 4 lead rebuilt on today's
// tree with 0x106030's argument-only local (its file was free this round): 4 at 1785 B. Diagnostic count of unused
// initialised locals at the if-block top on it: 18 to 40 give 4, 64 to 128 give 5, 160 gives 3, 184 to 208 give 1,
// 212 to 220 a byte match, 224 to 232 give 1, so the window does not repeat in 32-symbol steps and the last row needs
// some 210 more symbols. Forms on the lead: every unit lookup through the file's masked-index getter 424 (all the
// lookup sums flip); the held weapon index through the existing hand-weapon getter 6 (the window then opens at 210);
// the engine through the existing engine getter 4 (same code); the unit lookups through the existing object header
// getter 8. Body unchanged at 495.
// M3 lane 6 r310 (H2M_FAST with the fifteen peers, all MATCH each run; control 495): the definition's +0x304 alternate
// index named once for the three definition-match tests 501 (1785 B, 0x106030 still expanded at the slot loop);
// `weapon_empty = empty && !loaded;` 495 (same code); the dual-wield flags as one mask test 505 (1799 B); the weapon's
// definition index named once for its four compares 506 (1793 B); both names 502 (1785 B). Body unchanged.
// M3 lane 5 r317 (H2M_FAST with 0x106030, 0x1008f0 and 0xcbd50, MATCH each run; control 495). The 4 lead rebuilt on
// today's tree (with 0x106030's argument-only local): 4 at 1785 B, the same four address sums (retail adds the pool's
// data pointer first, ours the shared offset temporary). Whether expression nodes ahead of the first sum move them
// (they moved 0x4cbf0's key): the first pass's two zero tests as `!(a || b)` 4 (same code); its count test `>= 1` 6;
// the second-hand bit as `(x & 0x800000) != 0` 4 (same code); `weapon_empty = empty && !loaded;` 503 (1801 B, the
// helpers then change); the first pass as a `for` 563 (1849 B). The four sums follow symbols, not nodes. Body
// unchanged at 495.
// M3 lane 16 r262 (fast screen with the fifteen peers, all MATCH each run; control 495). Forms: the held-total loop's
// infinite arm as the slot loop's `count <= m` continue 501 (1785 B by coincidence: 0x106030 is still expanded at both
// sites); the slot weapon looked up once per slot after the definition compare, ahead of the magazine loop 523; the
// held magazine count read in the loop condition with no count local 488 (-7, under the bar); `second_hand_only`
// through TEST_FIELD_BIT 495 (same code); the dual pair cleared as `dual[0] = dual[1] = false;` 545 (1831 B); the
// first and third together 501. Body unchanged; 0x106030's file was another lane's this round.
// M3 lane 15 r220 (H2M_FAST with 0xcd6a0, 0x106030, 0x1008f0, 0x100b40, 0xcbd50, 0x1509e0, 0x101d20 and 0x1060a0, all
// MATCH each run; control 495; 0x106030's file was another lane's this round, so the argument-only local lead was not
// rebuilt). Register assignment on main: from +0x1a8 on retail's EAX/ECX are ours ECX/EAX, the first pass's `empty`
// and `loaded` sit in DL/BL in retail and BL/a frame byte here. Forms: the first pass's test negated with its arms
// swapped (`loaded` first) 495 (same code); `total` declared just ahead of the slot loop 529; `first_slot` declared
// there 493; the slot cursor declared after `magazine_count` 514 (1799 B); `empty` and `loaded` in one declaration
// 495. Body unchanged; still BLOCKED-BY 0x106030 and the symbol count.
// M3 lane 13 r228 (H2M_FAST with 0x106030, 0x1008f0, 0x100b40, 0xcd0c0, 0xa3420, 0xe9000, 0xe5470, 0x159dd0 and
// 0xcd6a0, all MATCH each run; control 495, 1815 B). Forms: the pickup loop's player index through the existing
// unit_get_player_index 653 (1910 B); the slot loop's held definition index read at each of its two compares with no
// local 495 (same code); the two mode sets of the hand loop as one chained assignment 495 (same code); the 0x1509e0
// test and argument through unit_get_player_index 782 (2003 B); the first pass's state pair tested with `!` 495 (same
// code). Body unchanged; still BLOCKED-BY 0x106030 (expanded at the slot loop where retail calls it) and the symbol
// count.
// M3 lane GA r125 (12 untried single-file compiled fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH
// each run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40, al=352, mk=197; body unchanged): reading both loop
// bounds directly from the +0x2c0 field (with or without dropping `magazine_count`) 486 (NOT kept: 1815 B, fr=0x40,
// 0x106030 still expanded at both sites, positional tail shift only with aligned rising 352 -> 396); adding `if`-holder,
// `unit_action_pool_hand_weapon_get`, or `function_cbd50` to either gives 528 (al=348; + `can_pick_up` 529 at 1816 B);
// dropping `magazine_count` alone 493 (al=353); two `UNIT_GET(unit_index)` lookups with `if`-holder in the hand loop
// 491 (al=304, -4 under bar); forming `held_weapon` and `held_def` before the weapon-empty compare with no `held_count`
// local 533 (1820 B, mk=169); dropping both count locals plus `function_101240` 494 (1785 B, al=407, 0x106030 still
// expanded at both loops). Still BLOCKED-BY 0x106030 and the held-pair escape / symbol-count residuals. Body unchanged.
// M3 lane GB r123 (12 untried single-file compiled fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH
// each run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): existing `unit_at_masked_index` at
// the unit lookups 490 (-5 under keep bar, retail's 1785 B, dl/bl flags, fr=0x40); direct indexing in the first pass
// inside `if (magazine_count > 0)` 508 (1799 B, dl/bl flags) and unshifted base pointers 509 (1799 B), plain `for` with
// direct indexing and no count guard (with or without `magazine_count`) 597 (1879 B); `if (bit3) ... else { char state
// = ...; }` in the hand loop 526 (1751 B, fr=0x38, loads state after bit 3); re-looking up the held weapon inside the
// weapon-empty magazine loop 549 (1829 B, +0x1e, recovers retail's 0x3c frame); direct `held[hand]` assignment in the
// hand loop (ternary / `if` without `held_index`) 495 / 515 (1815 / 1799 B); slot loop early-continue flattening and
// first-slot direct `held_weapon->definition_index` with `modes[hand] = false` tie 495 (same code); early `return
// result` inside the pickup loop 500 (1815 B). Every trial still expands `0x106030` at both loops. Still BLOCKED-BY
// 0x106030 and the held-pair escape / symbol-count residuals. Body unchanged.
// M3 lane GC r68 (14 untried single-file compiled fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH
// each run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): existing `unit_at_masked_index` at
// all lookups combined with existing `function_101240` + `function_101640` (both sites) 488 (-7 under keep bar, 1785 B,
// fr=0x40, dl/bl flags, masked 316 -> 263), with direct empty-loop count read (no `held_count`) 489 (-6, 1785 B,
// masked 291), with existing `function_cbd50` 507 (1803 B, aligned 471 -> 424, masked 263), with `if`-form holder 507,
// with both `function_cbd50` and no `held_count` 507; `unit_at_masked_index` on weapon/slot/held lookups only (keeping
// `unit`/`holder` as `UNIT_GET`) 495 (1815 B); `function_cbd50` + no `held_count` (without `unit_at_masked_index`) 530;
// bitwise OR `(state[i * 8 + 1] | state[i * 8]) == 0` in the first pass 523; unguarded `while` first pass + `while`
// inner `m` loops 506 (1799 B); slot loop early `continue`s 495 (same code), + unguarded `while` first pass 511 (1799
// B); combined `if (!has_rounds || !dual[hand])`, nested `if (unit->actor_index != NONE)`, and `if`-assigned
// `dual_wieldable` all tie 495 (same code). Every trial still expands `0x106030` at both loops. Still BLOCKED-BY
// 0x106030 and the held-pair escape / symbol-count residuals. Body unchanged.
// M3 lane GD r74 (14 untried single-file compiled fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH
// each run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40, al=503, mk=129; body unchanged): existing
// `unit_at_masked_index` at all lookups with the first-pass `0x2c0` loop-bound reload or with `magazine_count` dropped
// 488 each (-7 under keep bar, retail's 1785 B, `dl`/`bl` flags, `al=481, mk=125`); `unit_at_masked_index` with
// existing `function_101240` alone 490 (`1785 B, mk=124`), with existing `function_101640` alone 494 (`1787 B`), with
// existing `unit_action_pool_hand_weapon_get` or `function_cbd50` 507 each (`1803 B, al=421`), with `function_101640`
// and `unit_action_pool_hand_weapon_get` 504, with all four plus `0x2c0` reload 492 (`al=415`), with typed weapon and
// magazine structs plus `101240`/`101640` 498, with early `held_weapon` and definition lookup ahead of the weapon-empty
// compare plus `101240`/`101640` 493; a three-site file-local force-inline definition-match helper alone ties 495
// (still expanding `0x106030`), and with the unguarded `while` first pass keeps `0x106030` a call at the slot loop and
// expanded at the held loop at 515 (`1767 B, al=421, mk=119`); `short i` in the 4-slot loop 546 (`fr=0x44`); indexed
// `unit->weapon_object_indices[i]` local without the `slot` pointer ties 495. Still BLOCKED-BY 0x106030 and held-pair
// escape / symbol-count residuals. Body unchanged at 495.
// M3 lane 2 r230 (H2M_FAST with 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240,
// 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH each run; control 495 at 1815/1785 B, +0x2,
// al=352, mk=136): the existing `unit_at_masked_index` at every lookup 490 (1785 B, al=336, mk=129; re-measured, -5
// under the bar); with the existing `function_101240` for the held weapon's bit-3 test 490 (same code); with the
// existing `function_101640` for the first held weapon's dual-wield bits 499 (1803 B); with `function_101640` also for
// the weapon's own `dual_wieldable` 565 (1843 B); `unit_at_masked_index` with the magazine count read from the field at
// each use (no `magazine_count` local) 488 (1785 B, al=336, mk=130, -7 under the bar); on that 488 form the holder's
// slot through the existing `unit_action_pool_hand_weapon_get` 505 (1803 B, al=306), as `held_index = NONE; if (index
// != NONE) ...` 505 (same code), the held total's rounds as if/else 488 (same code), and the held loop's bound read
// from the field at each use (no `held_count`) 487 (al=379: positional only, and retail keeps that count in a frame
// cell). Body unchanged; still BLOCKED-BY 0x106030 (expanded at the slot loop, where retail calls it).
// M3 lane 11 r241 (plain checks only: the reduced image builds this function and 0x159dd0 differently, 516 at 1810 B;
// control 495). Existing calls where the body writes the callee out: the slot loop's per-magazine rounds through
// `function_1008f0(m, *slot, true)` 552 (1831 B); the weapon's own dual-wield test through `function_101640` 545
// (1831 B); both 551 (1831 B); both with the holder's slot through `function_cbd50` 599 (1868 B); the first held
// weapon's NONE test and dual-wield test as one `held[0] == NONE || !function_101640(held[0])` over one copy of the
// two stores 510 (1799 B). Body unchanged; still BLOCKED-BY 0x106030.
// M3 lane GD r83 (14 untried compiled clean single-file fast trials with all 15 peers 0xcd6a0, 0xcd0c0, 0xa3420,
// 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and
// 0x1060a0 MATCH every run; control 495 at 1815/1785 B, +0x2, fr=0x40, al=503, mk=129; body unchanged): existing
// `unit_at_masked_index` at all lookups with direct `unit->weapon_object_indices[i]` gives 490 (`1785 B, al=481,
// mk=122`, -5 under keep bar); existing `unit_weapon_in_slot` directly on `holder` gives 491 (`1815 B`, -4 under bar);
// bitfield `+0x12c` flags, existing `function_101640(held[0])` alone, `else if` in the first-slot loop, and moving the
// pickup check after the mode-scan loop all tie 495 (`1815 B`, identical code); `unit_at_masked_index` with typed
// magazine/definition structs 497 (`1785 B, al=479, mk=121`); nested `held_weapon` before the weapon-empty definition
// compare 505 (`1804 B`); post-loop pickup check with `bool can_pick_up` 506 (`1817 B, mk=126`); first-pass typed
// magazine structs alone 509 (`1799 B, mk=125`); `memset(modes, 0, 4)` in the AI block 511 (`1802 B`); `char index` with
// `if`-form in the hand loop 519 (`1815 B`); all three loops rewritten as `while` (guarded or unguarded first pass)
// 538 / 544 (`1749 / 1739 B`, still expanding `0x106030` at both sites while `0x159dd0` turns into a call at the held
// site too). Still BLOCKED-BY 0x106030 and held-pair escape / symbol-count residuals. Body unchanged at 495.
// M3 lane GC r87 (22 untried compiled clean single-file fast trials across 3 batches with all 15 peers 0xcd6a0,
// 0xcd0c0, 0xa3420, 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0,
// 0x100b40 and 0x1060a0 MATCH every run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged):
// `bool allowed = true` engine tail reproduces retail's `test ecx, ecx; mov al, bl; je; ...; test al, al; mov bl, al`
// tail (`505` at `1816 B` alone on HEAD; ternary engine `501` at `1819 B` alone or with post-loop pickup); on
// `unit_at_masked_index` + no `magazine_count`: `bool allowed` ties 488 (`1785/1785 B`, same with `function_101240`),
// ternary engine 490 (`1787 B`), `unit_weapon_in_slot` 505 (`1803 B`), `function_101240` + `function_101640` (held or
// both) 497 / 507 (`1803 B`; with inline double lookup 501 / 503, + ternary 507, + `unit_weapon_in_slot` 511),
// `function_1008f0` at slot / both / with `while` first pass 523 / 583 / 594 (`1812 / 1860 / 1864 B`, `0x106030` still
// expanded), unguarded `for` first pass on `unit_at_masked_index` 561 (`1847 B`); `unit_at_masked_index` + `bool
// allowed` (alone or + `function_101240`) 490 (`1785 B`), + `function_101240` + both `function_101640` 510 (`1804 B`);
// `unit_at_masked_index` + `function_101240` + `function_101640(held[0])` + `bool allowed` scores 483 (keeping
// `magazine_count`) / 481 (dropping `magazine_count`, both `1804/1785 B` — NOT kept: moves length away from retail's
// `1785 B` and combines parts that regress alone, `505`/`497`). Still BLOCKED-BY 0x106030 and held-pair escape /
// symbol-count residuals. Body unchanged at 495.
// F624. Frame 0x40 vs 0x3c. The slot query expands, and the held loop loads CL after testing
// +0x13c in memory. Four slots via unit_weapon_in_slot 550, function_cbd50 570, the former for
// slots and hands 569. Typed live items 498, typed tag and limits 509, both 509, both reserve
// reads via function_1008f0 on those records 589. Share compatibility for first slot and reserve
// count and for hand heat and modes 525, with guarded while scan 545, plus both reserve queries
// 510 or both records 555, all four 434. Repeat the hand comparisons as retail does 430. Without
// the outer count guard 434/430, direct slot indexing on the latter 431. The guarded 430 without
// records or queries 512, without records 536, without queries 517, with the first for loop 589,
// with the original slot condition 589. Resolve the held index and object once 505, with the
// held reserve query 551, on guarded 430 still 430. Both unit rows via unit_at_masked_index on
// guarded 430 give 486. NOT kept: combined forms only, held as a patch. The while scan and split
// slot decisions are match-only here. The 430 forms call 0x106030 at +0x1be and agree from
// +0x1a0 through +0x20a, then reload the tag from a different stack slot.
// M3 lane 6 r323 (fast screens with the fifteen peers, all MATCH each run; control 495). The 4 lead rebuilt on today's
// tree with 0x106030's argument-only local (its file was free): 4 at 1785 B. The four sums read with the compiler's
// operand ranks: a temporary's rank is its symbol record's position modulo 0x10000, records come in blocks that move
// late temporaries 0x800 at a time, and the retail order needs every later temporary exactly seven blocks further on
// (+0x3800; six or eight blocks leave one row each), which is why 216 unused initialised locals match (diagnostic)
// and 200 or 230 do not. What adds blocks: named locals and the named results of expanded inline functions; inline
// functions that return their expression add none. Forms on the lead: unit and definition lookups through inline
// getters with a named result 4 (two blocks), the same with a type-mask argument 4, returning the expression 499
// (1769 B), through a named header pointer 426, in two levels 426, in two levels with named results 5, the unit
// getter alone 456 (1794 B), the definition getter alone 456, with the masked index named too 484; the held weapon's
// bit-3 test through the existing function_101240 4 (one block); `memset` for the mode and dual clears 4 (one block);
// the hand's slot through the existing unit_weapon_in_slot 4, through function_cbd50 6; both dual-wield tests
// through function_101640 494. Combined: function_101240, `memset` and unit_weapon_in_slot 4; the named-result
// getters with any of `memset`, unit_weapon_in_slot and function_101240 4 (still two blocks, the steps do not add),
// with function_101240 alone 456; the two-level getters with them 5; the named masked index with them 426. Nothing
// natural reaches seven blocks. Body unchanged; the lead stays held (its inline twins and the argument-only local in
// 0x106030 are match-only).
// M3 lane GD r95 (14 untried compiled clean single-file fast trials with all 15 matched peers 0xcd6a0, 0xcd0c0,
// 0xa3420, 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40
// and 0x1060a0 MATCH every run, 0 caveats; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): existing
// `unit_at_masked_index` on only the entry `unit` and `weapon` lookups reaches the same 490 as using it everywhere
// (`1785/1785 B`, -5 under keep bar, aligned 471 -> 450); chained false mode-clear assignments 490 (`1815 B`, -5 under
// bar, aligned worsens 471 -> 483); `1.0f ==` age check ahead of `function_101d20` 502 (`1815 B`); combined `held[0]
// == NONE || !dual_flags` without `else` 510 (`1799 B`); `for`-loop AI mode clear 511 (`1802 B`); direct
// `g_55e4d0[g_4e9ae8->engine_index]` without `engine` local 514 (`1824 B`); `short hand` in all four hand loops 519
// (`1823 B`); swapped `modes[hand + 2] || modes[hand]` with direct `unit->unknown13c` in the pickup loop 520 (`1811 B,
// fr=0x38`); `short` counters in the first pass and both magazine loops 541 (`1841 B, +0x1e`, recovers `fr=0x3c`);
// hoisting `!has_rounds` out of the `weapon_empty` hand loop 569 (`1847 B`); swapped `<` age compare, `state >= 1 &&
// state <= 2`, stepping `state += 8` in the first-pass body, and `>= 1` magazine/rounds tests all tie 495 (`1815 B`).
// Still BLOCKED-BY 0x106030 (expanded at the slot loop) and held-pair escape / symbol-count residuals. Body unchanged
// at 495.
// AC766. The 0x40 frame still exceeds 0x3c. The slot query expands, and the held loop compares
// +0x13c in memory before a separate CL read. Walk slots to the end, saving distance or position
// 567/551. End sentinel, minimum or first handle 545/547/545. Stop at a loaded record by break,
// for or while condition 532/551/551. Test exhaustion 498, advance before testing each ordinal
// 495, stop on the first loaded ordinal 533. Primary match then alternate on a miss 547, after
// the advancing scan 499 with either acceptance or rejection. On that scan, include presence
// in the match 495, select a matching handle 488 or an optional object 545. The fallback with
// function_1008f0 for slots, hands or both gives 498/536/535. Slots alone recover the call to
// 0x106030, both strides and the count reload. Handle alone 533, on the scan with the slot query
// 487 or both queries 499. 488/487 held as patches for keeping the handle across the call.
// Only the combination gains eight. Ordinal alone, after scan or with both queries 545/499/532.
// Share the secondary clear 509, assign the pair directly 547, independent hand conditions 511,
// choose heat or dual test 510. Final clears without rewriting the pair 493, local eligibility
// 526, both frame 0x44. Default both handles to NONE 530. Publish presence or set only the occupied
// mode 556/548, with unit_action_pool_hand_weapon_get 541/551. First or both modes from the tests
// 546/510. One enabled fill 486 held as a patch for store order. Retail clears then sets each pair.
// On the 498 slot query, unit_at_masked_index for unit, item or both 508/498/508. The unit
// getter delays the EBP save but still spills a flag. Hand getter, function_101240 or function_101640
// 499/497/513, all three 500 or 501 with both reserve queries. All keep the separate CL read.
// M3 lane GB r163 (12 untried compiled fast trials with all 15 matched peers 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000,
// 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0 MATCH
// every run, 0 caveats on 0xcd7b0; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): on HEAD (495),
// `unit_at_masked_index(unit_index)` alone 490 (`1785/1785 B`, -5 under keep bar), `unit_at_masked_index(weapon_index)`
// alone 495 (`1815 B`, identical), slot-loop ternary rounds without `continue`, nested `dual[hand]` guard in the
// weapon-empty loop, and a `slot_mag_count` local all tie 495 (`1815 B`, identical); existing `function_101240` +
// `function_101640` together on HEAD 496 (`1785/1785 B`); `weapon_empty`-first AI check 505 (`1815 B`); `same_weapon`
// bool in the first-slot loop 525 (`1813 B`), and combined with masked entry lookups and the slot ternary 507 (`1767
// B`); existing `function_1008f0` on the held-weapon loop alone 574 (`1850 B`), on both loops 612 (`1879 B`), and on
// the slot loop with masked entry lookups 525 (`1812 B`). Still BLOCKED-BY `0x106030` (expanded at the slot loop) and
// held-pair escape / symbol-count residuals. Body unchanged at 495.
// M3 lane GA r162 (16 untried compiled single-file fast trials with all 15 matched peers 0xcd6a0, 0xcd0c0, 0xa3420,
// 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and
// 0x1060a0 MATCH every run, 0 caveats on 0xcd7b0; control 495 at 1815/1785 B, +0x2, fr=0x40; body unchanged): swapped
// first-pass `state[i * 8] == 0 && state[i * 8 + 1] == 0`, negated `!= 0 || != 0` first-pass swap, LHS
// `held_definition_index` compares, direct `unit->unknown13c` in the pickup loop, literal `modes[hand] = false` under
// `if (!hand_dual)`, `if/else` held-magazine rounds on HEAD, LHS `m` magazine-bound compares, and unsigned `byte state`
// in the hand loop all tie 495 (`1815 B, fr=0x40`); hoisting `held_definition` outside the held magazine loop 498
// (`1806 B`); `(held_flags & 0xc00000) == 0` 510 (`1799 B`); shifted bitwise-OR `dual_wieldable` 511 (`1799 B`);
// stepping `magazine += 0x5c` in the first pass 512 (`1799 B`); hand-loop `& 8` bit-3 mask 527 (`1815 B`); hoisting
// `slot_weapon` and `slot_definition` outside the slot magazine loop 529 (`1815 B, fr=0x44`); `!has_rounds` early
// `continue` 534 (`1820 B`); `state == 1 || state == 2` ahead of bit 3 545 (`1831 B`). Still BLOCKED-BY `0x106030`
// (expanded at the slot loop) and held-pair escape / symbol-count residuals. Body unchanged at 495.
// M3 lane GA r165 (12 untried compiled clean single-file fast trials with all 15 matched peers 0xcd6a0, 0xcd0c0,
// 0xa3420, 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40
// and 0x1060a0 MATCH every run, 0 caveats on 0xcd7b0; control 495 at 1815/1785 B, +0x2, fr=0x40, ins=510/510, al=352,
// mk=197; body unchanged): `memset(modes, 0, 4)` + `memset(dual, 0, 2)`, flipped `if (has_rounds)` in the weapon-empty
// loop, `held[hand] != NONE && dual[hand]`, `state == 2 || state == 1` in the hand loop, and direct `weapon_empty =
// empty && !loaded` all tie 495 (`1815 B, fr=0x40`); combining entry `unit_at_masked_index` with `memset` (`al=336,
// mk=180`) or with chained AI mode clears (`al=342, mk=182`) both score 490 (`1785/1785 B`, -5 under keep bar, same as
// entry `unit_at_masked_index` alone); all-lookups `unit_at_masked_index` + `memset` + existing `function_101240` +
// `function_101640(held[0])` 499 (`1803 B, mk=187`); stepping both `magazine += 0x5c` and `state += 8` in the first
// pass 512 (`1799 B`), and with entry `unit_at_masked_index` 500 (`1795 B, al=305`); reusing `local_67e06b` for
// `weapon_flags` 525 (`1751 B, al=292, mk=174`); guarding the held magazine loop with `if (held_count > 0)` 545 (`1831
// B`). Every trial still expands `0x106030` at both loops. Still BLOCKED-BY `0x106030` and held-pair escape /
// symbol-count residuals. Body unchanged at 495.
// M3 lane 5 r335 (H2M_FAST with 0xcd6a0, 0xcd0c0, 0xa3420, 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240,
// 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40 and 0x1060a0, all MATCH each run; control 495 at 1815/1785 B, frame
// 0x40 against 0x3c). Retail tests the magazine count once (`test ecx, ecx; jle`) and sets up the magazine and state
// pointers after it; ours tests it twice (the guard, then the loop's own entry test). Forms: the entry unit through
// unit_at_masked_index (U) with the dual-wield tests through function_101640 and the hand loop's bit 3 through
// function_101240 510 (1767 B); U with the hand loop's holder the same way 490 (1785 B); U with the count read at its
// uses (no local) 488 (1785 B, -7, under the bar); the first with the holder 510; the third with the helper calls 508
// (1767 B); U with the magazine pass as a plain unguarded `for` (reads indexed in the loop, the empty test after it)
// 572 (1863 B), with the bound read at the loop 572, with the two pointers ahead of the loop 561 (1847 B), with the
// holder 572; the unguarded loop without U 597 (1879 B). Body unchanged.
// M3 lane GA r171 (10 untried compiled clean single-file fast trials with all 15 matched peers 0xcd6a0, 0xcd0c0,
// 0xa3420, 0xe9000, 0xcbd50, 0xe5470, 0x1509e0, 0x159dd0, 0x101240, 0x101640, 0x101d20, 0x106030, 0x1008f0, 0x100b40
// and 0x1060a0 MATCH every run, 0 caveats on 0xcd7b0; control 495 at 1815/1785 B, +0x2, fr=0x40, al=363, mk=78; body
// unchanged): existing `function_1008f0` on the slot loop with `magazine_count` dropped and indexed
// `unit->weapon_object_indices[i]` scores 491 (`1815 B, fr=0x40, al=362, mk=77`, -4 under keep bar; with the `slot`
// pointer 550 at `1831 B`, + `function_1008f0` on the held loop too 610 at `1879 B`, + unguarded `for` first pass 619
// at `1895 B`, + unguarded `while` first pass 525 at `1815 B`, + `memset`/`function_101240`/`function_101640` 522 at
// `1809 B` leaving `0x101640` out of line); early `held_definition` before the weapon-empty definition compare with
// `function_1008f0` 574 (`1850 B`), combined with slot `function_1008f0`, no `magazine_count` and shared dual clear
// 591 (`1866 B`); entry `unit_at_masked_index` + no `magazine_count` with early `held_definition` 497 (`1803 B`) or
// with `memset` + `function_101240` 505 (`1767 B`). Every trial keeps `fr=0x40` and expands `0x106030` at both loops.
// Still BLOCKED-BY `0x106030` and held-pair escape / symbol-count residuals. Body unchanged at 495.
// @retail 0xcd7b0
bool __stdcall function_cd7b0(long unit_index, long weapon_index, bool *modes)
{
	bool result = false;

	if (function_cd6a0(unit_index, NONE, weapon_index))
	{
		s_unit *unit = UNIT_GET(unit_index);
		s_unit *weapon = UNIT_GET(weapon_index);
		byte *local_67e06b = UNIT_DEFINITION_GET(weapon);
		long magazine_count = *(long *)(local_67e06b + 0x2c0);
		long first_slot = NONE;
		bool weapon_empty = false;
		bool second_hand_only;
		bool has_rounds = false;
		bool dual_wieldable;
		long total = 0;
		bool empty = false;
		bool loaded = false;

		if (magazine_count > 0)
		{
			byte *magazine = *(byte **)(local_67e06b + 0x2c4) + 8;
			short *state = (short *)((byte *)weapon + 0x22a);

			for (long i = 0; i < magazine_count; i++)
			{
				if (*(short *)(magazine + i * 0x5c) > 0)
				{
					if (state[i * 8 + 1] == 0 && state[i * 8] == 0)
					{
						empty = true;
					}
					else
					{
						loaded = true;
					}
				}
			}
			if (empty && !loaded)
			{
				weapon_empty = true;
			}
		}
		byte *local_67e06b_4 = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		dword weapon_flags = *(dword *)(local_67e06b_4 + 0x12c);
		dual_wieldable = TEST_FIELD_BIT((weapon_flags >> 22) & 1) || TEST_FIELD_BIT((weapon_flags >> 23) & 1);
		second_hand_only = (*(dword *)(local_67e06b_4 + 0x12c) >> 23) & 1;
		long *slot = unit->weapon_object_indices;
		for (long i = 0; i < 4; i++, slot++)
		{
			if (*slot != NONE)
			{
				long held_definition_index = UNIT_GET(*slot)->definition_index;

				if (weapon->definition_index == held_definition_index ||
					*(long *)(local_67e06b + 0x304) == held_definition_index)
				{
					if (first_slot == NONE)
					{
						first_slot = i;
					}
					for (long m = 0; m < *(long *)(local_67e06b + 0x2c0); m++)
					{
						s_unit *slot_weapon = UNIT_GET(*slot);
						long rounds;

						if (function_106030(*slot))
						{
							byte *slot_definition = UNIT_DEFINITION_GET(slot_weapon);

							if (*(long *)(slot_definition + 0x2c0) <= m)
							{
								continue;
							}
							rounds = *(short *)(*(byte **)(slot_definition + 0x2c4) + m * 0x5c + 0xc);
						}
						else
						{
							rounds = *(short *)((byte *)slot_weapon + 0x22a + m * 0x10);
						}
						if (rounds > 0)
						{
							has_rounds = true;
							total += rounds;
						}
					}
				}
			}
		}
		long held[2];
		*(dword *)modes = 0;
		for (long hand = 0; hand < 2; hand++)
		{
			modes[hand] = true;
			modes[hand + 2] = true;

			s_unit *holder = UNIT_GET(unit_index);
			short index = (&holder->current_weapon_index)[hand];
			long held_index = index != NONE ? holder->weapon_object_indices[index] : NONE;

			held[hand] = held_index;
			if (held_index != NONE)
			{
				s_unit *held_weapon = UNIT_GET(held_index);
				char state = *((char *)held_weapon + 0x20c);

				if (TEST_FIELD_BIT((*(dword *)(UNIT_DEFINITION_GET(held_weapon) + 0x12c) >> 3) & 1) || state == 1 || state == 2)
				{
					modes[hand] = false;
				}
			}
			else
			{
				modes[hand + 2] = false;
			}
		}
		bool dual[2];
		*(word *)dual = 0;
		if (dual_wieldable)
		{
			if (held[0] == NONE)
			{
				modes[1] = false;
				modes[3] = false;
			}
			else
			{
				dword held_flags = *(dword *)(UNIT_DEFINITION_GET(UNIT_GET(held[0])) + 0x12c);

				if (!TEST_FIELD_BIT((held_flags >> 22) & 1) && !TEST_FIELD_BIT((held_flags >> 23) & 1))
				{
					modes[1] = false;
					modes[3] = false;
				}
			}
			if (second_hand_only)
			{
				modes[0] = false;
				modes[2] = false;
			}
			dual[0] = held[1] != NONE;
			dual[1] = held[0] != NONE;
		}
		else
		{
			modes[1] = false;
			modes[3] = false;
		}
		if (first_slot != NONE)
		{
			for (long hand = 0; hand < 2; hand++)
			{
				bool hand_dual = dual[hand];

				if (!hand_dual)
				{
					modes[hand] = hand_dual;
				}
				if (modes[hand + 2])
				{
					s_unit *held_weapon = UNIT_GET(held[hand]);
					long held_definition_index = held_weapon->definition_index;

					if ((weapon->definition_index == held_definition_index ||
						*(long *)(local_67e06b + 0x304) == held_definition_index) &&
						*(real *)((byte *)held_weapon + 0x184) > *(real *)((byte *)weapon + 0x184))
					{
						continue;
					}
					if (weapon->definition_index == held_definition_index ||
						*(long *)(local_67e06b + 0x304) == held_definition_index || !hand_dual)
					{
						modes[hand + 2] = false;
						modes[hand] = false;
					}
				}
			}
		}
		if (weapon_empty)
		{
			for (long hand = 0; hand < 2; hand++)
			{
				if (!has_rounds)
				{
					dual[hand] = false;
				}
				else if (dual[hand] && held[hand] != NONE && UNIT_GET(held[hand])->definition_index == weapon->definition_index)
				{
					s_unit *held_weapon = UNIT_GET(held[hand]);
					long held_count = *(long *)(UNIT_DEFINITION_GET(held_weapon) + 0x2c0);
					long held_total = 0;

					for (long m = 0; m < held_count; m++)
					{
						long rounds;

						if (function_106030(held[hand]))
						{
							byte *held_definition = UNIT_DEFINITION_GET(held_weapon);

							rounds = *(long *)(held_definition + 0x2c0) > m ?
								*(short *)(*(byte **)(held_definition + 0x2c4) + m * 0x5c + 0xc) : 0;
						}
						else
						{
							rounds = *(short *)((byte *)held_weapon + 0x22a + m * 0x10);
						}
						held_total += rounds;
					}
					if (held_total == total)
					{
						dual[hand] = false;
					}
				}
				if (!dual[hand])
				{
					modes[hand] = false;
					modes[hand + 2] = false;
				}
			}
		}
		if (unit->actor_index != NONE &&
			((function_101d20(weapon_index) && *(real *)((byte *)weapon + 0x184) == 1.0f) || weapon_empty))
		{
			modes[0] = false;
			modes[1] = false;
			modes[2] = false;
			modes[3] = false;
		}
		if (unit->unknown13c != NONE)
		{
			function_1509e0(unit->unknown13c, weapon_index, modes);
		}
		for (long hand = 0; hand < 2; hand++)
		{
			if (modes[hand] || modes[hand + 2])
			{
				result = true;
				long player_index = unit->unknown13c;
				if (player_index != NONE)
				{
					c_unit_engine_view *engine = (c_unit_engine_view *)g_55e4d0[g_4e9ae8->engine_index];

					if (engine)
					{
						result = engine->may_pick_up_weapon(player_index, weapon_index);
					}
				}
				if (result)
				{
					function_1060a0(weapon_index, unit_index);
				}
				break;
			}
		}
	}
	return result;
}

// score 224 (was 224): m3 lane 4 r208 applied lane 10 r109's held form below as written (0xcaa60 is machine 3's now and
// was in that round's queue; plain 244 -> 224 at retail's 1470 bytes, 0x100430 MATCH, build/r109/held-0xc58f0.patch).
// Earlier at 244 (was 244), HELD then (one call line in 0xcaa60, a contributor's at the time). m3 lane 10 r109: 0x100430's
// flags argument is a two-byte aggregate passed by value: both retail callers write the word into a stack slot and push
// the dword (here `mov word ptr [esp + 0x20], cx` ... `mov eax, dword ptr [esp + 0x20]; push eax`; 0xcaa60 does the same
// with a stored word 0), so `s_weapon_control_flags { word bits; }` as 0x100430's second parameter (definition, both
// declarations and 0xcaa60's call, which passes a cleared one) gives retail's 0x28 frame: plain 244 -> 229; with the flags
// cleared first and bit 1 set by the same ternary as the other bits (`flags.bits = 0; flags.bits = bit ? flags.bits | 2 :
// flags.bits & ~2;`) 224 at retail's 1470 bytes (retail's `and cl, 1; movzx cx, cl; shl cx, 1` exactly); 0x100430 stays
// MATCH, 0xcaa60 224 -> 218 (1177 bytes). Held diff: build/r109/held-0xc58f0.patch. With the listed match-only forms on
// top (the byte compares of the two animation results, the second pool local for the zoom weapon's lookup, the NONE-then-if
// zoom weapon, the zoom's low byte for the scale) 3 (plain build): only the three re-lookups' address operands are left
// (`[off + data + 8]` against retail's `[data + off + 8]`: the zoom holder, the second loop's holder, the inlined 0xe6fe0
// lookup). On that 3 form, same 3: the zoom holder as unit_at_masked_index, as header pointer + index, as `data + off * 12
// + 8`, as `off * 12 + data + 8`, as plain UNIT_GET (so the first pool local is not needed), the entry lookup as
// unit_at_masked_index, the parameter renamed (diagnostic); the zoom weapon through 0xcbd50 258 (data kept, not reloaded).
// On the 224 form the NONE-then-if zoom weapon alone 260. 0x113da0/0x113df0 returning bool (callers test AL) 227 on the
// 229 form, but both callees lose their match (`xor al, al`/`mov al, 1` for retail's `xor eax, eax`/`mov eax, 1`), also
// with a result variable. The permuter refuses this body (--fast reduced image scores it 191 against the full image's 3).
// On the 3 form, UNIT_GET written as `*(s_unit **)(data + offset + 8)` with a named `long offset = (unit_index & 0xffff) *
// 12;` for the entry, zoom holder and second-loop lookups 24 (1472 bytes: the zoom holder then has retail's `[data + off +
// 8]`, but the offset's frame slot moves from +0x4 to +0x8 and the second loop keeps the offset in EDI), the local renamed
// to sort first 24 (same code).
// MiniMax E (11-14), NOT kept (coordinator: steering casts and a union, never kept; the UNIT_GET body written out
// through two copies of one pool pointer; `(char)zoom` also changes the value for zooms over 127): score 15 (was 244):
// the two animation-slot results are compared as bytes, the trigger flags keep
// a word view and a wide view of the same slot and the call takes the wide view, the zoom block's two header lookups
// each read the pool's data through a pool local of their own, the zoom weapon is NONE and then an `if`, and the zoom's
// scale takes the zoom's low byte. The function's extent is retail's 1470 bytes (it was 1454). Still differs: retail's
// first shift of the flags is 16-bit (`shl cx, 1`) against our 32-bit `shl ecx, 1`, and three address operands are
// ordered the other way round (`[ecx + eax + 8]` against retail's `[eax + ecx + 8]`).
// MiniMax A (11-12): no new form, no lower score (253): the frame is still 0x24 against retail 0x28 (retail keeps the second loop first in a stack slot, the flags word in memory and the hand index spilled), the unit is still held in edx, and retail still looks the unit up again after 0x110ab0 and reloads the state offset and word for each of the three state-bit tests where ours reads them once; the byte compares of the 0x113da0 and 0x113df0 results reach retail test al, al for two points only, which is under the keep bar, so the body stands.
/* the unit's control update: counts down its ragdoll (+0x1f5) and two
   short timers, crouches or stands by the control bits, keeps its weapon
   and grenade choices, zoom (with the weapon's or the globals' zoom
   sounds), and passes each hand's trigger state to its weapon; whether
   anything changed */
// MiniMax E (11-16): no new form, no lower score (244): the frame is still 0x24 against retail's 0x28 and the trigger flags are still built with 32-bit shifts where retail uses 16-bit ones; retail's 16-bit flag operations follow from 0x100430's second parameter being a word, and that declaration is not this lane's to change (the flag value cast to a word before the shift measures 249 at eight bytes shorter, and the ternary chain written as if/else with |= and &= gives the same 244); the 15-point form recorded below rests on a word/dword union for the flags, byte casts on the two animation results and the pool lookup written out by hand, which the rules do not keep, so the body stands.
// MiniMax C (11-15): no new form, no lower score (244): the frame is still 0x24 against retail's 0x28 (retail keeps the
// second loop's `first` in a stack slot, the flags word in memory and the hand index spilled), the unit is still held in
// EDX where retail looks it up again after 0x110ab0, and the trigger flags are still built with 32-bit operations where
// retail uses 16-bit ones; the 15-point form recorded below rests on a word/dword union for the flags, byte casts on the
// two animation results and UNIT_GET written out by hand, and those are steering forms the rules do not keep, so the body
// stands as found.
// MiniMax H (11-12): no new form, no lower score (253); the frame is still 0x24 against retail's 0x28 (retail keeps
// the second loop's `first` in a stack slot, the flags word in memory and the hand index spilled), the unit is still
// held in EDX, and retail still looks the unit up again after 0x110ab0 and reloads the state offset and word for each
// of the three state-bit tests where ours reads them once.
// MiniMax G (11-11): no new form, no lower score (253); the frame is still 0x24 against retail's 0x28 (retail keeps
// the second loop's `first` in a stack slot, the flags word in memory and the hand index spilled), the unit is still
// held in EDX, and retail still looks the unit up again after 0x110ab0 and reloads the state offset and word for
// each of the three state-bit tests where ours reads them once; the byte compares of the 0x113da0/0x113df0 results
// reach retail's `test al, al` for two points only, which is under the keep bar, so the body stands.
// MiniMax S (11-11): no lower score (253): the trigger flags' first bit with the word cast moved in front of the
// shift 253 (same code, still a movzx cx,cl and a 32-bit shl where retail has a 16-bit shl cx,1) and the same with
// an explicit word cast around the bit 257 (1446 bytes, worse); the frame stays 0x24 against retail's 0x28.
// MiniMax I (11-11): no new form, no lower score (253); the frame is still 0x24 against retail's 0x28
// (retail keeps the second loop's `first` in a stack slot, the flags word in memory and the hand index
// spilled), the unit is still held in EDX, and retail still looks the unit up again after 0x110ab0 and
// reloads the state offset and word for each of the three state-bit tests where ours reads them once.
// MiniMax C (11-10): NOT kept (coordinator, 11-11): 232 from the trigger flags as a word in a word/dword union passed as its dword (a single local wrapped in a union) together with byte compares of the 0x113da0/0x113df0 results; retail has the 16-bit flag ops and the 0x28 frame. Try the byte compares alone, or a 16-bit flags local passed widened, before any aggregate.
// MiniMax E (11-11): no new form kept, no lower score (253): the coordinator's byte compares of the
// 0x113da0/0x113df0 results do reach retail's `test al, al` (251, two points, under the bar, so the body
// is restored), the hand loop's values as chars give 267, the flags local as a dword 278 and the second
// loop's hand index as a char 255 (253 with the byte compares); what is left is the frame, 0x24 against
// retail's 0x28, with the changed flag at [esp+0x13] where retail has [esp+0x12] - retail keeps the
// second loop's `first` in a stack slot, the flags word in memory and the hand index spilled, so retail
// carries four more bytes of locals - and the unit is still held in EDX while retail looks the unit up
// again after 0x110ab0 and reloads the state offset and word for each of the three state-bit tests.
// MiniMax B (11-14), NOT kept (coordinator: the 244 -> 15 rests on steering forms: `(byte)` casts on the two call
// results, `(real)(char)zoom`, a word/long union for the trigger flags, and UNIT_GET written out by hand through two
// copies of the pool pointer; the natural if-form of the zoom weapon alone measures 274. LEAD: B's form is 15 from a
// match): score 15 (was 23): the changed flag is a bool, so the return is not normalised and the extent
// matches retail's 1470 bytes; the zoom's scale takes the zoom's low byte (`(real)(char)zoom`), which gives retail's
// `movsx edx, bl`; the first flag bit keeps retail's byte test and word widening (`and cl, 1` and `movzx cx, cl`).
// Still differs: retail's first shift of the flags is 16-bit (`shl cx, 1`) where ours shifts 32-bit (`shl ecx, 1`)
// (MSVC6 narrows a shift only on a 16-bit load, as retail 0x43740's `short count = source->point_count[slot] * 2;`),
// and three address operands are ordered the other way round (`[ecx + eax + 8]` against retail's `[eax + ecx + 8]`).
// Tried for the 16-bit shift: the word cast on the bit, a word local, the multiply by two, the compound assignment,
// the two-step assignment, a signed member, a char or unsigned char cast or local, a bool local, a word-only chain
// variable and a word variable read as a dword; each keeps the 32-bit shift or scores worse, and the three pool
// lookups keep our SIB order under the macro, byte-arithmetic and header-pointer spellings. This round again: the
// shifted operand is the only lever and VC6 folds the flag bit back into it every time - an unsigned short, short, byte
// or unsigned char cast on the bit, a word or byte local for it, the multiply by two, the ternary `? 2 : 0`, the int
// expression without the bool cast, the two-step through the flags storage (plain, cast and compound), a second word
// view of that storage and a word cast on the int operand all keep the 32-bit shift, and a plain word variable for the
// whole chain makes the chain's OR and AND 32-bit as well, so the 16-bit loads of the flags storage are what keep
// them 16-bit.
// B's form, not kept: score 15 (was 23): the changed flag is a bool and the two animation-slot results are compared as bytes; the
// trigger flags keep both views of their storage (the word is built with retail's 16-bit operations and the call
// takes the wide view of the same slot), which gives retail's 0x28 frame and the dword the call reads; the zoom
// block's two header lookups each read the pool's data through a pool local of their own, and the zoom weapon is
// NONE then an `if`, which gives retail's hoisted `or eax, -1`. Still differs: retail's first shift of the flags
// is 16-bit (`shl cx, 1`) where ours shifts 32-bit (`shl ecx, 1`), and three address operands are ordered the
// other way round (`[ecx + eax + 8]` against retail's `[eax + ecx + 8]`).
// +0x10a goes through s_unit_flags_10a_view (load, shift, test), the zoom is a short compared against
// the stored field (cmp bx; the field is then read, not the local, for the NONE tests), the zoom sound is read
// before the level count, and the second loop's weapon index is NONE then an `if`. Still differs: frame 0x24 versus 0x28 (retail keeps the second loop's `first`
// at [esp+0x13], the flags word in memory with the call reading it as a dword, and the hand index spilled),
// and register choices (holder in EDX, first in BL/memory, a few scheduling swaps); and retail looks the unit
// up again after 0x110ab0 and reloads the state offset and word for each of the three state-bit tests, which
// ours reads once. Volatile reads of the state offset and word reproduce those reloads (249) but are not kept:
// volatile goes only on parameters and locals here.
// Tried: the flags passed as *(long *)&flags 252; with the volatile reads: bit mask computed before the pointer
// 249, the pointer read volatile 254.
// Round 179: the four action-bit tests as unit_action_active calls (retail inlines 0xe6fe0 there, reloading +0x346
// per test) 310 -> 254, kept; the second loop's weapon through the existing 0xcbd50 254 (same code), kept. Still
// differs: frame 0x24 versus 0x28 (retail writes the flags word once from CX into a stack slot and pushes it as a
// dword, builds it with 16-bit ops, spills `first` and uses EBX/EDX where ours uses EDX/EDI); 0x113da0/0x113df0
// results tested as AL in retail (ours EAX); 0xd1540 takes the unit on the stack in retail. Tried: 0x100430's
// `value` as word (definition and declaration) 257; the zoom block's weapon as NONE then if, with the scales from
// the stored byte field 293; only the scales from the byte field `(real)unit->unknown240` 253; the zoom block's
// weapon through 0xcbd50 293 (retail re-reads the header data pointer there, ours keeps it).
// Round 5 of #1049: no logic difference found in a fresh walk (every test, store and call agrees; behaviour is the
// same except that retail passes the flags dword with its upper half unwritten, see below). The 20 missing bytes
// are the flags slot (4: retail keeps the flags in a stack dword, writes the word `mov [esp+0x20],cx` and
// passes `mov eax,[esp+0x20]`), `first` stored at [esp+0x13] (4; pushes `changed` to [esp+0x12]), the loop-head
// alignment (jmp over 8 bytes of padding, follows from the size) and the zoom block's second header lookup.
// Tried (not kept; layout-only forms count only on a MATCH): flags as `union { word w; long l; }` built through .w
// and passed as .l: 253 -> 238 (frame 0x28 as retail and `or cx,4` / `and cx,0xfffb` become retail's 16-bit ops;
// a plain word local or short gives 32-bit `ecx` ops), with `last` as dword `(control >> 30) & 1` 234; the same
// with `last = control >> 30` tested `& 1` 259; word-typed bitfield struct built bit by bit 344; the `flags |= n`
// / `flags &= ~n` if/else form of the ternaries (same code); `short flags` 283; the zoom weapon as NONE then an if
// 284, through 0xcbd50 292 (that one matches retail's `or eax,-1` shape but ours takes the idx in DI, because retail
// holds the header global in EDI for its second data load; ours keeps the data pointer and loads the global once).
// Still differs after the union: `first` is not spilled (retail needs EBX as a third bit-test temp because it keeps
// `control` in EDX where ours uses EDI), `shl ecx,1` for `shl cx,1`, `test dl,dl` after `and dl,1` for `test bl,1`.
// Round 85 (m3 lane 11, fast; header before this round: score 254 (was 310)): 0x113da0/0x113df0 returning bool (definitions and declarations; retail's callers test AL)
// 251 but both callees stop matching (5, 8); the flag block reading unit->unknown148 at each use 253 (`sar`, control
// still in EDI); `last` a dword shift tested `& 1` (no union) 261, with the field reads 261; flags/last declared at the
// loop top 253, the order last, flags, control 253 (same code).
// Round 175 (m3 lane 6, fast then plain): kept 253 -> 244: bit 7 (0x80) set inside each hand's arm from its own
// control bit (30 / 31), with no `last` local; retail tests the shifted control after the arms join (`test bl, 1`),
// which gives retail's second-loop registers (control in EDX, EBX as the bit temp, `first` spilled to [esp+0x13]).
// The definition flags read as `definition->unit.flags` (same code). On 244: the zoom weapon through 0xcbd50 274
// (masked 27: retail's `or eax, -1` shape, but retail keeps the header global in EDI and reloads the data pointer
// for the weapon's lookup, ours keeps the data pointer); the NONE-then-if zoom weapon 274 (re-measured); the zoom
// block's unit read at each use 244; the weapon definition through object_get 244 (same code); `word flags = 0;`
// with bit 1 set by the same ternary as the others 246 (`movzx ecx, cl; and ecx, 1` for retail's `shl cx, 1`); the
// second loop's body under `if (current != NONE)` 244; the rate written into the call 244; `hand == 0` at each use
// for `first` 282. Diagnostic: the listed word/dword overlay for the flags on 244 gives 229 (frame 0x28, first
// difference +0xed; aligned with registers masked only the zoom block's reload and the loop pad remain; unmasked
// also the two `test al, al`, `movsx edx, bl` for the scale, `[ecx + edx + 8]` at the second loop's two unit
// lookups where ours has `[edx + ecx + 8]`, and `shl cx, 1`); with the 0xcbd50 zoom weapon too 266.
// MiniMax B (11-13): no new form, no lower score (253): retail keeps the flags in a stack dword and spills `first`, ours keeps the control word in edi and does not spill `first`; the 0x113da0 and 0x113df0 results are tested as al in retail and as eax here.
// P457: existing word setter for updates/all bits 244/246; zero-based set-only flags 362;
// wide/byte changed result 398/237 (byte gives native 1470 bytes, gain seven below eight);
// held countdown as complete outcome 239; sound-request/flag-word role names 244/244.
// NOT kept: ties, regressions or subthreshold gains; native flag dword transfer remains.
// Earlier 244 (was 253): frame 0x24 versus retail 0x28; native word flags use a dword stack transfer.
// Earlier 244 (was 253): frame 0x24 versus retail 0x28; native word flags use a dword stack transfer.
// P494: result before lookups 245; positive crouch admission 244; direct held outcome 236;
// requested zoom initialized before its test 290; complete rate producers 244;
// sound aggregate 244; both last-level divisors named 244; full-scope sound request 278.
// NOT kept: held outcome shortens to 1448/1470 bytes; other forms tie or regress.
// P519: existing current-weapon provider 274; object getter at entry/zoom/all
// acquisitions 244/244/244; contiguous word-setter loop 423;
// packed control flags 506; dword bit-vector construction 473; double sound scale 273.
// NOT kept: native frame/flag transfer unresolved; no exact storage/provider match.
// P543: Complete five-control-bit window, dword/word/byte with conditional/arm
// producers 346/346/346/346/363/363; named/nested shift producers 341/342.
// NOT kept: every form regresses and shortens away from native extent;
// original per-hand expressions restored. Native frame/flag transport remains.
// P554: Complete conditional-mask accumulation 355; first-hand lifetime after
// held admission / occupied-hand guard 304/304; first-hand / held byte storage
// 244/244; immutable control snapshots 244; shared two-request table
// 391; full-hand rate storage 244. NOT kept: no native flag-home/frame repair;
// original complete body restored. Positive-only bit construction repeats an earlier form and is excluded.
// MiniMax R (11-17): no new form, no lower score (244): retail's native flag home and frame slots still differ from this build's, and the forms the earlier rounds recorded all measure 244 or worse.
// MiniMax S (11-17): no new form, no lower score (244): every form tried this round regresses and shortens away from the native extent, so the per-hand expressions and the native frame and flag transport stay as they are.
// Round 276. The AL query tests and the repeated header-base loads still differ.
// Zoom predicate 257, byte zoom request 282, predicate with typed header 257, typed holder 224,
// positive action admission 224, one flag initializer 224, typed live hand header 224,
// short admitted slot 224, direct sound request 274, single zoom-state read 258,
// signed stored level 223, and both weapon-index arms 224.
// NOT kept: the signed stored level recovers the native byte extension for one point.
// m3 lane 2 r105 (fast): the scale from the stored zoom field `(real)unit->unknown240` 223 (retail's movsx edx, bl
// by store forwarding); lane 10 r109's score-3 lead re-applied as written 3 (fast and plain now agree). On 3: a named
// header offset (byte offset plus header array) for the entry and zoom holder 3 (zoom holder takes retail's
// [data + off + 8]), entry only 3, entry and loop holder 25, all three 24 (the named offset takes frame slot +0x8 and
// `hand` +0x4, and the loop keeps the offset in EDI); names byte_offset, entry_offset, unit_offset 24 each; redundant
// parens in the zoom holder (5 places) or 1-3 elsewhere 3 each; the entry through unit_at_masked_index, header pointer
// plus index, a masked-index local, a header pointer local, object_get, object_header_get 3 each; a function-scope
// `long hand;` declared before the named offset (entry and zoom holder named) 2 (frame as retail; left: the second
// loop's holder read, shared with the inlined 0xcbd50, and the inlined 0xe6fe0 read keep [off + data + 8] for the
// spilled offset); that loop holder as unit_at_masked_index, header pointer plus index, object_get 2 each, through
// `unit` 193. The 2 form rests on the match-only forms above, so the body stands.
// Round 433. The animation query result widths, zoom lookup reload and second-hand address operands still differ.
// joined completion long 188; joined completion bool 188; joined completion byte 188; independent byte completion
// results 222; independent completion bit tests 224; unsigned countdown tests 226; shared requested zoom level
// 258; held query with countdown admission 281.
// NOT kept: joined results score 188 but add a direction retest and lose the retail prologue. Separate byte
// results recover both AL tests at 222, a two-point gain from one-use locals.
// score 2 in a full build with stand-in SDK headers (was 224): 0x113da0 and 0x113df0 are tested as bytes (retail's
// `test al, al` at 0xc59dd and 0xc59f6); the weapon index starts at NONE and is assigned in an if (retail's
// `or eax, -1` at 0xc5b4e before the slot test); the zoom scale reads unit->unknown240 in both arms (`movsx edx, bl` at
// 0xc5bea); and the unit pool is copied into a local declared after `holder`, with the weapon's unit read through it
// at both definition reads (retail keeps the pool pointer in edi and reads its data pointer twice, 0xc5b35..0xc5b6e).
// Left: the address operand order of two loads in the hand loop (retail [data + index*12 + 8] at 0xc5c75 and 0xc5cbb,
// ours the same address with base and index exchanged).
// Matched in a full build with stand-in SDK headers (was 2): the cleared arm of each of the fifteen flag updates is
// written `(word)(flags.bits & (word)~N)`. The casts change no instruction; they add to the function's count of
// internal expression nodes, and the id of the `(unit_index & 0xffff) * 12` common subexpression depends on that
// count. Past a wrap point its rank drops below the data pointer's, which gives the two hand-loop loads retail's
// [data + index*12 + 8] operand order (0xc5c75, 0xc5cbb).
// @retail 0xc58f0
bool __stdcall function_c58f0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool changed = false;

	if (!(TEST_FIELD_BIT((definition->unit.flags >> 11) & 1)))
	{
		if ((char)unit->unknown1f5 > 0)
		{
			if (--unit->unknown1f5 == 0)
			{
				function_e68c0(unit_index, 0x13);
				function_e68c0(unit_index, 9);
			}
			changed = true;
		}
		if (unit->unknown1fa > 0)
		{
			unit->unknown1fa--;
			changed = true;
		}
		if (unit->unknown1fb > 0)
		{
			unit->unknown1fb--;
			changed = true;
		}
		if (TEST_FIELD_BIT((unit->flags_134 >> 1) & 1))
		{
			dword control = unit->unknown148;

			if (!(control & 0x8000000) && !((1 << unit->type) & 1 && control & 0x4000))
			{
				if (!(byte)function_113da0(unit_index))
				{
					function_113d20(unit_index, 0.5f);
					changed = true;
				}
			}
			else if (!(byte)function_113df0(unit_index))
			{
				function_113d60(unit_index, 0.5f);
				changed = true;
			}
		}
	}
	if (!(TEST_FIELD_BIT((definition->unit.flags >> 10) & 1)) && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2)))
	{
		if (*((byte *)unit + 0x19) & 8)
		{
			function_e68c0(unit_index, 0x13);
			function_e68c0(unit_index, 9);
		}
		else
		{
			for (long hand = 0; hand < 2; hand++)
			{
				long current = (&unit->current_weapon_index)[hand];
				long wanted = (&unit->unknown216)[hand];

				if (current != NONE)
				{
					unit->unknown228[current] = g_510c54->game_time;
				}
				if (wanted != current)
				{
					if (hand == 0)
					{
						function_e68c0(unit_index, 8);
					}
					else if (hand == 1)
					{
						function_e68c0(unit_index, 0x12);
					}
				}
			}
		}
		if (unit->unknown148 & 0x10000000)
		{
			function_e68c0(unit_index, 0);
			function_e68c0(unit_index, 0xa);
		}
		if (unit->next_grenade_index != unit->current_grenade_index && !function_110ab0(unit_index))
		{
			short grenade_type = function_cbec0(unit_index, unit->next_grenade_index, 0);

			if (grenade_type != NONE)
			{
				unit->current_grenade_index = (char)grenade_type;
			}
		}
		short zoom = function_c85c0(unit_index) ? unit->unknown241 : NONE;
		if (unit->unknown240 != zoom)
		{
			unit->unknown240 = zoom;
			if (unit->unknown240 == NONE)
			{
				unit->unknown26c = 0.0f;
			}
			s_unit *holder = UNIT_GET(unit_index);
			s_record_pool *pool = g_4e0300;
			short index = holder->current_weapon_index;
			long weapon_index = NONE;

			if (index != NONE)
			{
				weapon_index = holder->weapon_object_indices[index];
			}
			real scale = 1.0f;
			long sound;

			if (weapon_index != NONE && *(short *)(UNIT_DEFINITION_GET(((s_unit_header *)pool->data)[(weapon_index) & 0xffff].unit) + 0x1fe) > 0)
			{
				byte *local_67e06b = UNIT_DEFINITION_GET(((s_unit_header *)pool->data)[(weapon_index) & 0xffff].unit);

				if (unit->unknown240 == NONE)
				{
					sound = *(long *)(local_67e06b + 0x278);
				}
				else
				{
					sound = *(long *)(local_67e06b + 0x270);
					short levels = *(short *)(local_67e06b + 0x1fe);

					if (levels > 1)
					{
						scale = (real)unit->unknown240 / (real)(levels - 1);
					}
				}
			}
			else
			{
				byte *globals = *(byte **)((byte *)g_4e034c + 0x134);

				if (unit->unknown240 == NONE)
				{
					sound = *(long *)(globals + 0xd0);
				}
				else
				{
					sound = *(long *)(globals + 0xc8);
					long levels = *(long *)(globals + 0xb8);

					if (levels > 1)
					{
						scale = (real)unit->unknown240 / (real)(levels - 1);
					}
				}
			}
			if (sound != NONE)
			{
				s_sound_label_play play;

				play.label = NONE;
				play.tag_index = sound;
				play.scale = scale;
				play.variant = 0;
				function_189210(unit_index, &play, 0x4000095);
			}
		}
	}
	if (!(TEST_FIELD_BIT((definition->unit.flags >> 11) & 1)))
	{
		for (long hand = 0; hand < 2; hand++)
		{
			bool first = hand == 0;

			if ((&unit->current_weapon_index)[hand] == NONE)
			{
				continue;
			}
			long weapon_index = function_cbd50(unit_index, (&UNIT_GET(unit_index)->current_weapon_index)[hand]);
			bool held = function_110ab0(unit_index);

			if (unit->unknown1ec > 0)
			{
				held = false;
			}
			if (unit_action_active(unit_index, 0x16) || unit_action_active(unit_index, 0x1a) ||
				unit_action_active(unit_index, 0x1b) || unit_action_active(unit_index, first ? 8 : 0x12))
			{
				held = true;
			}
			dword control = unit->unknown148;
			s_weapon_control_flags flags;

			if (first)
			{
				flags.bits = 0;
				flags.bits = TEST_FIELD_BIT((control >> 16) & 1) ? flags.bits | 2 : (word)(flags.bits & (word)~2);
				flags.bits = TEST_FIELD_BIT((control >> 17) & 1) ? flags.bits | 4 : (word)(flags.bits & (word)~4);
				flags.bits = TEST_FIELD_BIT((control >> 18) & 1) ? flags.bits | 8 : (word)(flags.bits & (word)~8);
				flags.bits = TEST_FIELD_BIT((control >> 19) & 1) ? flags.bits | 0x10 : (word)(flags.bits & (word)~0x10);
				flags.bits = TEST_FIELD_BIT((control >> 20) & 1) ? flags.bits | 1 : (word)(flags.bits & (word)~1);
				flags.bits = TEST_FIELD_BIT((control >> 30) & 1) ? flags.bits | 0x80 : (word)(flags.bits & (word)~0x80);
			}
			else
			{
				flags.bits = 0;
				flags.bits = TEST_FIELD_BIT((control >> 21) & 1) ? flags.bits | 2 : (word)(flags.bits & (word)~2);
				flags.bits = TEST_FIELD_BIT((control >> 22) & 1) ? flags.bits | 4 : (word)(flags.bits & (word)~4);
				flags.bits = TEST_FIELD_BIT((control >> 23) & 1) ? flags.bits | 8 : (word)(flags.bits & (word)~8);
				flags.bits = TEST_FIELD_BIT((control >> 24) & 1) ? flags.bits | 0x10 : (word)(flags.bits & (word)~0x10);
				flags.bits = TEST_FIELD_BIT((control >> 25) & 1) ? flags.bits | 1 : (word)(flags.bits & (word)~1);
				flags.bits = TEST_FIELD_BIT((control >> 31) & 1) ? flags.bits | 0x80 : (word)(flags.bits & (word)~0x80);
			}
			flags.bits = TEST_FIELD_BIT((control >> 29) & 1) ? flags.bits | 0x100 : (word)(flags.bits & (word)~0x100);
			flags.bits = held ? flags.bits | 0x20 : (word)(flags.bits & (word)~0x20);
			flags.bits = unit->unknown240 != NONE ? flags.bits | 0x40 : (word)(flags.bits & (word)~0x40);
			real rate = first ? *(real *)&unit->unknown1c0 : *(real *)&unit->unknown1c4;
			function_100430(weapon_index, flags, rate);
		}
		function_d1540(unit_index);
	}
	return changed;
}

/* the first byte of the unit's state record as bits: whether the aim and the look turn within limits */
struct s_unit_turn_state_view
{
	word unknown0 : 5;
	word aim_limits_on : 1;
	word look_limits_on : 1;
	word unknown7 : 1;
};

/* turns the unit's aim (+0x168) toward its desired aim (+0x15c) and its
   look (+0x18c) toward +0x180 at the definition's rates (scaled while it
   is in state 1 at +0x1bc), within its aim and look limits when they are
   on (0xc7840); records the aim's turn speeds (+0x243, +0x1f8); whether
   either moved */
// Each share is the turned angle over the rate product, clamped in place in its own slot; the
// state pointer is taken before the two aim rates, and the look frame's position is set after its axes.
// @retail 0xc60c0
bool __stdcall function_c60c0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool moved = false;

	if (!(TEST_FIELD_BIT((definition->unit.flags >> 10) & 1)) && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2)))
	{
		vector3f old_aim = unit->unknown168;
		vector3f old_look = *(vector3f *)&unit->unknown18c;
		real scale = unit->unknown1bc == 1 ? definition->unit.casual_aiming_modifier : 1.0f;
		byte *state = (byte *)unit + unit->unknown33e;
		real arg_3097c5_2 = definition->unit.aiming_velocity_maximum * scale;
		real pitch_rate = definition->unit.aiming_acceleration_maximum * scale;

		if (arg_3097c5_2 == 0.0f && pitch_rate == 0.0f)
		{
			unit->unknown168 = unit->unknown15c;
			if (function_c4970(unit_index))
			{
				function_cba50(unit_index, &unit->unknown168, false);
			}
			unit->unknown174 = *g_4687a4;
		}
		else if (TEST_FIELD_BIT(((s_unit_turn_state_view *)state)->aim_limits_on))
		{
			transform4x3f frame;

			frame.scale = 1.0f;
			function_b9fc0(unit_index, &frame.forward, &frame.up);
			frame.position = *g_468788;
			cross3f_staged(&frame.up, &frame.forward, &frame.left);
			function_c7840(&frame, &unit->unknown168, &unit->unknown15c, g_510c54->rate, &unit->unknown174,
				(real const *)(state + 4), arg_3097c5_2, pitch_rate);
		}
		else
		{
			function_11f0d0(&unit->unknown168, &unit->unknown15c, g_510c54->rate, &unit->unknown174, arg_3097c5_2, pitch_rate);
		}
		real yaw_share;
		real pitch_share;
		if (0.0f == definition->unit.aiming_velocity_maximum)
		{
			yaw_share = 0.0f;
			pitch_share = 0.0f;
		}
		else
		{
			vector3f new_flat;
			vector3f old_flat;

			yaw_share = function_11ce20(&unit->unknown168, &old_aim) / (g_510c54->rate * definition->unit.aiming_velocity_maximum);
			if (0.0f > yaw_share)
			{
				yaw_share = 0.0f;
			}
			else if (yaw_share > 1.0f)
			{
				yaw_share = 1.0f;
			}
			old_flat = old_aim;
			new_flat = unit->unknown168;
			old_flat.k = 0.0f;
			new_flat.k = 0.0f;
			function_1201a0(&old_flat, g_4687b0);
			function_1201a0(&new_flat, g_4687b0);
			pitch_share = function_11ce20(&old_flat, &new_flat) / (g_510c54->rate * definition->unit.aiming_velocity_maximum);
			if (0.0f > pitch_share)
			{
				pitch_share = 0.0f;
			}
			else if (pitch_share > 1.0f)
			{
				pitch_share = 1.0f;
			}
		}
		unit->unknown243 = (byte)(long)(yaw_share * 255.0f);
		unit->unknown1f8 = (byte)(long)(pitch_share * 255.0f);
		real look_yaw_rate = definition->unit.looking_velocity_maximum * scale;
		real look_pitch_rate = definition->unit.looking_acceleration_maximum * scale;
		if (look_yaw_rate == 0.0f && look_pitch_rate == 0.0f)
		{
			*(vector3f *)&unit->unknown18c = unit->unknown180;
			function_cba50(unit_index, (vector3f *)&unit->unknown18c, true);
			unit->unknown198 = *g_4687a4;
		}
		else if (TEST_FIELD_BIT(((s_unit_turn_state_view *)state)->look_limits_on))
		{
			transform4x3f frame;

			frame.scale = 1.0f;
			function_b9fc0(unit_index, &frame.forward, &frame.up);
			frame.forward = unit->unknown168;
			cross3f_staged(&frame.up, &frame.forward, &frame.left);
			cross3f_staged(&frame.forward, &frame.left, &frame.up);
			frame.position = *g_468788;
			function_c7840(&frame, (vector3f *)&unit->unknown18c, &unit->unknown180, g_510c54->rate, &unit->unknown198,
				(real const *)(state + 0x14), look_yaw_rate, look_pitch_rate);
		}
		else
		{
			function_11f0d0((vector3f *)&unit->unknown18c, &unit->unknown180, g_510c54->rate, &unit->unknown198, look_yaw_rate, look_pitch_rate);
		}
		if (!(0.0001f > (real)fabs(old_aim.i - unit->unknown168.i) && 0.0001f > (real)fabs(old_aim.j - unit->unknown168.j) &&
			0.0001f > (real)fabs(old_aim.k - unit->unknown168.k) &&
			0.0001f > (real)fabs(old_look.i - ((vector3f *)&unit->unknown18c)->i) &&
			0.0001f > (real)fabs(old_look.j - ((vector3f *)&unit->unknown18c)->j) &&
			0.0001f > (real)fabs(old_look.k - ((vector3f *)&unit->unknown18c)->k)))
		{
			moved = true;
			function_bba20(unit_index);
		}
	}
	return moved;
}

/* a direction from a yaw and a pitch */
static void unit_direction_from_angles(vector3f *direction, real yaw, real pitch)
{
	real cosine = (real)cos(pitch);

	direction->i = (real)cos(yaw) * cosine;
	direction->j = (real)sin(yaw) * cosine;
	direction->k = (real)sin(pitch);
}

/* a world vector in a frame's axes, and back */
static void unit_vector_to_frame(vector3f *out, transform4x3f const *frame, vector3f const *v)
{
	vector3f c;

	c.i = v->i;
	c.j = v->j;
	c.k = v->k;
	real x = frame->forward.i * c.i + frame->forward.k * c.k + frame->forward.j * c.j;
	real y = frame->left.j * c.j + frame->left.i * c.i + frame->left.k * c.k;
	real z = frame->up.i * c.i + frame->up.k * c.k + frame->up.j * c.j;
	out->i = x;
	out->j = y;
	out->k = z;
}

static void unit_vector_from_frame(vector3f *out, transform4x3f const *frame, vector3f const *v)
{
	out->i = frame->up.i * v->k + frame->left.i * v->j + frame->forward.i * v->i;
	out->j = frame->up.j * v->k + frame->left.j * v->j + frame->forward.j * v->i;
	out->k = frame->up.k * v->k + frame->left.k * v->j + frame->forward.k * v->i;
}

real function_50650(real cosine);

/* turns a direction toward a desired one within yaw and pitch limits (in
   a frame, when given), keeping an angular velocity: plans both angles'
   motions under a speed limit and an acceleration (0xc7300), evens them
   (0xc75d0), steps them (0xc7750), snapping when both are done */
// MiniMax S (11-20): no new form, no lower score (560 in the reduced image): the frame is still 0x8c against retail's 0x80, retail
// branches on the frame pointer before it stores the two zeroed speeds, and retail keeps each vector's three components in XMM0-2;
// named component locals in the to-frame helper (either operand order), the zero stores moved into an else arm and the prediction axis
// as three scalars all measure worse (592, 608 and 592).
// MiniMax R (11-16): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80, retail still tests its second
// pointer at the entry and leaves the body when it is null where this build stores two zeroed speeds first and only then branches, and
// the two 0xc7750 calls still push the position and the velocity on the stack where retail passes them in xmm5 and xmm4.
// BLOCKED-BY 0xc7750's inlining.
// MiniMax E (11-15): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80, the two 0xc7750 calls still push position and velocity on entry, and the two speeds are still stored as zeros first where retail branches first.
// MiniMax A (11-14): no new form, no lower score (563): the frame is 0x8c against retail's 0x80, retail tests its
// second pointer at the entry and leaves the body when it is null, while this build stores two zeroed speeds first and
// only then branches; the two 0xc7750 calls still push position and velocity on the stack where retail passes them in
// xmm5 and xmm4 (BLOCKED-BY 0xc7750's inlining).
// MiniMax H (11-14): no new form, no lower score (563): re-measured with the plain build (2474 bytes against retail's 2483); the second pointer's entry test and the frame size still differ, and the cheaper 0xc7750 body that would take the call out of line would be inlined here and lose the matched 0x1e5af0 and 0x1faf80.
// MiniMax D (11-14): no new form, no lower score (563): the frame is still 0x8c against retail 0x80, and the input and vector homes and the prediction and call scheduling remain.
// MiniMax B (11-13): no new form, no lower score (563): re-measured with the plain build (2474 bytes against retail 2483, first difference at +0x2); what is left is the entry test of the second pointer and the frame size.
// MiniMax H (11-12): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80, retail tests its second pointer at the entry while this build stores two zeroed speeds first, and the two 0xc7750 calls still push position and velocity on the stack where retail passes them in xmm5 and xmm4; the accumulator form of 0xc7750 that gives 28 also inlines into this body, so neither change is kept.
// MiniMax S (11-11): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80 - retail tests
// its second pointer at the entry and leaves when it is null, while this build stores two zeroed speeds first and
// branches afterwards, and retail reuses the current angle slots for the new speeds while ours gives them their own;
// moving the zero stores into an else arm removes the entry stores but the frame becomes 0x88 and the accumulators
// become xmm5 and xmm6 (614), and parenthesising the frame helper's sums gives 565, so neither is kept:
// BLOCKED-BY 0xc7750's inlining.
// MiniMax G (11-11): no new form, no lower score: the two 0xc7750 calls still push position and velocity on the
// stack where retail passes them in xmm5 and xmm4 with the time in xmm3, and 0xc7750's accumulator form (28,
// retail's convention) is inlined into both calls (1103 here) and flips the matched caller 0x1faf80 to 16.
// MiniMax G (11-12): no new form tried this round, no lower score (563): the frame is still 0x8c against retail's
// 0x80, and the two 0xc7750 calls still pass their arguments on the stack instead of in xmm registers.
// MiniMax D (11-15): score 558 (was 563): the second of the two final directions now shares the velocity copy's
// stack home instead of a separate local (563 -> 558, 2474 -> 2479 bytes, the first difference still at +0x2);
// what remains: the frame is 0x98 against retail's 0x80, the two frame rotations still re-read the vector's
// components and re-associate the three products where retail keeps them in registers and adds them in the
// source order, and the two 0xc7750 calls still pass their arguments on the stack where retail passes them in
// xmm registers.
// MiniMax S (11-16): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80 and the two 0xc7750 calls still
// push position and velocity where retail passes them in XMM5/XMM4 with the time in XMM3; that call's register convention is decided by
// 0xc7750's own declaration, which this lane may not change: BLOCKED-BY 0xc7750.
// MiniMax C (11-17): no new form, no lower score (563, was 563): the frame is still 0x8c against retail's 0x80, and the input and vector homes and the prediction/call scheduling still differ.
// MiniMax E (11-20): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80 and the input and vector homes and the prediction/call scheduling still differ; a 300 s permuter run over the body (13 tries on the reduced image, with the twelve other functions of the queue as context) found no variant below its own baseline, and the two 0xc7750 calls still push position and velocity where retail passes them in XMM5/XMM4: BLOCKED-BY 0xc7750.
// MiniMax A (11-20): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80, the two 0xc7750 calls still push the position and the velocity where retail passes them in XMM5/XMM4 with the time in XMM3, and the input and vector homes and the prediction's call scheduling still differ: BLOCKED-BY 0xc7750.
// score 0 (was 17): matches retail since m3 lane 15 r209 (the form is the last note above the marker; main's body measured 217 before that round). Earlier line: exact 2483/2483 B, exact 0x80 frame, exact 611/611 insns (+0x41); only unit_vector_to_frame left-row scheduling and target_angles i*i+j*j commutativity remain (earlier 479, was 491: frame 0x98 versus retail 0x80, 0x8c before the round 209 pair form). Frame-space vector homes, speed initialization
// and the 0xc7750 stack inputs differ. Earlier at 563, the vector homes and prediction/call scheduling differed.
// GB8 (34 fast trials on 491; 0xc7300, 0xc75d0, 0x1e5af0, 0x1faf80 MATCH): `s_unit_motion motions[2]` 491,
// `azimuth_motion`/`elevation_motion` 491, scoped `local_0588e7` 491, `unit_direction_from_angles(..., pitch, yaw)` or
// `s_view_angles next_angles` 491 (al 452->438, mk 349->344, fixes yaw-before-pitch order), late `inverse_rate` with or
// without `predicted_yaw`/`predicted_pitch` 498 (fr=0x88), `s_view_angles` pairs keeping 491 pred 495 (with separate
// `new_speed` 579, + pred angles 568/560 at 2483 B), full `s_view_angles` + `motions[2]` + `normalize_inline` + else zeros
// 666 (fr=0xa0, al 452->349, mk 349->238: recovers `yaw_motion` first, `mov bl, al; test bl, bl`, and `wraps` at `[esp+7]`),
// `unit_angles_from_direction` helper 603, `axis = *velocity` before `sqrt` 586 (with late inv/pred angles 598/599),
// `normalize_inline` keeping entry zeros 605/606 (in-place rotated copy 631, mk=312), `matrix_transform_vector` or preloaded
// `unit_vector_from_frame` in place dropping `world` 589/595 (al=412, mk=321; + `pitch_yaw` 590, al=398, mk=316), scalar
// `predicted` 571, `cross3f` 597, else zeros + scoped + `motions[2]` 658 (fr=0x88). Still BLOCKED-BY 0xc7750. Body unchanged.
// MiniMax D (11-01): no new form tried, no lower score.
// Earlier 700 (was 723): frame 0x94 versus retail 0x80, input staging, vector homes and prediction/call scheduling remain.
// Paired role names 723; angular-velocity value 700 (kept); complete direction values 653; shared axes rotation 697;
// shared final cross 723; direction plus velocity values 628 (rejected: lose matched 0x1e5af0), with names 628 (unconfirmed);
// parallel predicted-angle results 723. The angular-velocity value alone preserves all matches.
// Round 178: both frame-to-world rotations through the existing matrix_transform_vector (retail rotates
// target in place with its components preloaded; that block then has retail's exact instructions) 717,
// 2363 bytes (offset-masked aligned misses 599 -> 547: the lead to build on); with the world-to-frame
// helper reading v's components into locals first (i, j, k or i, k, j) 669/671, but our LTCG then moves
// a parameter to the stack and matched 0x1e5af0 (43) and 0x1faf80 (4 -> 211) break; plus the prediction
// as an in-place unit-axis rotation of a copy (0x2551f0's helper shape) 721; plus named predicted angles 718.
// Round 180: the direction helper replaced by the shared direction_from_angles 700 (identical code, but not
// kept: the include and the dropped static helper move image-dependent 0x24cf66 from 114 to 115); the
// world-to-frame rows as dot3f calls 700 (identical), both 700; the rows computed into locals before the stores
// 700, the same in both helpers 700 (VC still folds the vector's loads). Reading v's components first (i, j, k)
// 650 and copying v into a local vector first 618 (2479 bytes) both make our LTCG pass `current` on the stack
// (ret 0x18), which breaks matched 0x1e5af0 (43, plain) and 0x1faf80 (4 -> 211): rejected. Retail keeps
// `current` in EDI with the components preloaded; find what keeps it a register parameter.
// Round 117: parameters reordered to (frame, current, desired, ...): retail sets up EAX (desired), EDI (current), ESI
// (frame) in that order at both 0xc60c0 calls, EAX before ESI at the other two; 700 (same), and 0x1faf80 4 -> 2.
// Round 37: the round-180 copy form rechecked 618 (2479 bytes, `current` on the stack); components read first 650
// (2435, stack); with the desired vector rotated first 634 (2445) but `current` still a stack argument (ret 0x18);
// both frame-to-world rotations through matrix_transform_vector in place 717 (2363); components first with the
// in-place rotations 669 (2411, stack). Every preloading form frees EDI, which then takes the velocity pointer
// (retail EBX), and `current` is spilled, so LTCG passes it on the stack. Retail keeps `wraps` in a stack byte
// copied to BL.
// Round 57 (m3 lane 9): retail reuses slots: the desired-in-frame vector also holds the clamped target and the final
// direction, and the velocity copy's slot later holds a copy of the current vector for the prediction. The clamped
// target computed into the desired-in-frame vector 700 (frame still 0x94); also the final direction there and the
// next direction in the velocity copy 700 (frame 0xa0); the velocity copied into the axis and normalized by the
// existing normalize_inline (retail's epsilon test, divide and `jnp` order) 706 (frame 0x88, the copy's slot now
// shared; sum and scale operand orders differ), by normalize3d 708 (0x88). 0xc7750 in retail's XMM convention
// (accumulators, ternary steps) is inlined here (2786 bytes, 995). Next: the prediction through 0x2551f0's
// static axis-rotation helper once it can be shared, on top of the axis normalization. The first atan2 as a named
// double (0xcfec0's fix) 694 (frame 0x98, plain) but caller 0xc60c0 401 -> 447.
// Round 282: motion/prediction scopes, their pair and common-output pair 700/700/700/700;
// complete planning scopes without/with motion or common output 653/653/653/653; planning with
// original speed initialization 700; only both speed results initialized at entry 653 (plain kept).
// Frame 0x94 and direction staging remain; every original vector, arithmetic tree and call is retained.
// Round 288: Complete frame-input value/ijk/ikj/kji staging on entry-zero speed graph, each
// without/with complete from-frame input value, 613/685/647/625/647/625/647/625. Best value-only form
// reaches retail 2483 bytes at 613, but all eight lose exact callers (43/210); all original helpers,
// body, parameter delivery and entry speed zeros restored.
// Round 343: Complete input value/scalar staging with early wrap bool/byte/word/long:
// 648/648/637/645/673/673/655/676; all lose exact callers 43/210.
// Early wrap alone bool/word 725/719. Entire helper, frame inputs, arithmetic,
// parameter delivery and entry speed zeros restored.
// DH274: existing clamped arccosine 601; direct axis 600, with early reciprocal 591;
// native copied axis normalized in place 574, with early reciprocal 563 (plain kept);
// either axis scaled before trigonometry 600/574; reciprocal without native axis 591;
// native axis/reciprocal without clamped producer 615. Original transform helpers retained.
// DH277: complete prediction field/scalar accumulators and radial/cosine terms 566/566/563/556; with shared
// cross 585/585/585/595. Seven-point cosine-term lead at 2479/2483 rejected below eight; original body and
// transform helpers restored.
// Round 515: Complete prediction through the existing vector setter, with magnitude-squared
// part, paired frame/motion names and phase-entry result declarations: 563/567/563/567/563/567/563/567.
// Frame/input homes remain; complete original body and every shared helper restored.
// MiniMax E (11-16): no new form tried this round, no lower score (563): the ten call segments still line up with retail's, but
// the two 0xc7750 calls pass the position and velocity on the stack where retail passes them in XMM5/XMM4 with the time in XMM3,
// and the frame is still 0x84 against retail's 0x80, with the offset, the root and the cosine temporaries sharing the lowest
// slot; the only source that keeps 0xc7750 out of line at these calls is a steering test: BLOCKED-BY 0xc7750's inlining.
// Round 316: Native prediction input copy mutable/const, before-angle/after-trig
// 614/614/614/614; component aggregate counterparts 563/563/563/563.
// Early native copy reserves 0x98, late copy 0x8c; both matched callers stay exact.
// Original prediction input, axis, reciprocal and complete body restored.
// Round 286: Current native-axis graph with target/current-direction storage reuse and joint
// motion-record lexical order, seven subsets then all with complete cosine parts: 563/563/563/563/563/563/563/556. Original
// storage lifetimes and body restored; frame, vector homes and prediction/motion scheduling remain.
// Round 309: Plain axis/final-scale loops and accumulated actual completion result, subsets 1..7, then
// all unsigned component counters: 1090/576/1090/565/1091/577/1091/1091. Axis loops also lose caller 0x1faf80 at 16.
// Original scaling, completion results and body restored; frame/input/vector homes and
// prediction/call scheduling remain.
// Round 197 (lane 3, fast with 0x1e5af0, 0x1faf80): the stack `current` traces to the callee. 0xc7750 in its accumulator form
// takes retail's XMM5/XMM4/XMM3 convention (28, its note) and then, kept out of line, `current` stays in EDI with the
// components preloaded and both matched callers still match. Only a test ahead of the two 0xc7750 calls keeps them out of
// line (LTCG's inline choice follows the call's nesting): `if (&yaw_motion)` 648 (2441 bytes), on the second call only 844
// (2677), `if (sizeof(s_unit_motion))` (same code as the first on the kept form), float tests 639/653. That is a steering
// test, so nothing here is kept: BLOCKED-BY 0xc7750's inlining. Forms with the test, aligned count with stack slots and XMM
// numbers hidden in brackets (this body 292): `target` reusing the desired vector with matrix_transform_vector in place, a
// rotated copy `predicted` after normalize_inline(&axis), speeds zeroed in an else arm, late `inverse_rate` 642 (2440) [225]
// and with cross terms named 657 (2429) [211]; plus components read first in the to-frame helper 597 (2443) [151], without
// named crosses 585 (2454) [165]; read as i, j, k with named predicted angles 585 (2442) [134]; other read orders 599/599/605/
// 606; plus yaw and pitch as vector2f pairs (current, desired, speed, offset, new speed from 0xc7750's out argument, final
// angles) 534 (2437) [103]: limits then takes ECX as retail and speed and angles overlay the frame-local current as retail.
// Left: frame 0x84 against 0x80 (retail's order: offset sharing the lowest slot with the root and cosine temporaries, frame-
// local current, desired, current, axis, target, motions), scheduling. On it: the to-frame current written in the arm 533
// (2438) [107]; as a value-returning helper 617 (2475) [189]; scalar angles through pointer helpers 571 (2455) [145]; scalar
// new speeds 586 (2442) [134]; an angle-limit helper for both clamps 585 (same code); flag declaration orders 671/585/643;
// normalize3d 588 (2439); early offsets 585 (same code); to-frame and from-frame row orders 534 (same code); renames and
// to-angles, direction-from-pair and dot3f helpers: same frame order. Without the test: a plain scope, do/while(false) 1050
// (2825); the second call in the condition 1049 (2827); `!= false` 1065 (2844); forceinline or inline wrapper 1049/1049
// (2824); the rewrite on the old 0xc7750 624 (2441), `current` on the stack and both callers lost. Earlier steps without the
// test on the old 0xc7750: `target` reuse 563 (same code); in place 580 (2450); else-arm zeros 614 (2470), with both 638
// (2446); direction in `target` 565, with in place 582 (2453), all 640 (2449); prediction rewrite 644/669/621; preloaded
// components 578 (2451) and 646 (2508), ret 0x18. Body restored.
// M341: Complete current/desired/predicted double angle-result ownership, seven phase
// subsets then all const: 565/565/565/563/563/563/565/565. Exact-only result copies restored;
// frame 0x8c/0x80, input/vector homes and prediction/call scheduling remain.
// Round 84 (m3 lane 9, fast control 563): the calls now line up with retail's (same ten segments, near-equal
// instruction counts); at the 0xc7750 calls ours pushes position and velocity where retail passes them in XMM5/XMM4
// with time in XMM3, and so keeps yaw_done in a stack byte where retail copies it to BL. 0xc7750's accumulator form
// (28, retail's convention) is still inlined into both calls against today's body: 1103 (2870 bytes, 0x1faf80 0 ->
// 16); with both frame-to-world rotations through the existing matrix_transform_vector 1067 (2846), plus the
// to-frame rows through dot3f 1067 (2846): extra inline levels in this body do not use up the inliner's budget. On
// the current 0xc7750: both rotations through matrix_transform_vector 566 (2450 bytes); the target's in-place
// rotation alone 566 (2450). All restored; still BLOCKED-BY 0xc7750's inlining.
// Round 7 of #1049 (full statement walk of all 612 retail lines against this body, fast 563 unchanged): no logic
// difference. Verified: the to-frame rows (i,k,j / i,j,k / i,k,j orders and frame offsets 4/8/0xc, 0x10/0x14/0x18,
// 0x1c/0x20/0x24), wraps (limits[1]-limits[0]-2pi > -0.0001), the yaw/pitch clamp tails (retail jumps straight to the
// target construction when the pitch clamp fires, same as `unchanged = false`), cos(p)cos(y) / cos(p)sin(y) / sin(p),
// the in-place frame rotation of target then 0x30bf0, the speed test (|speed| < 0.0001 or == 0 zeroes both speeds,
// retail only on that path), the prediction rows (all three cross terms and operand orders), both atan2/sqrt
// pitch terms, `(x - current) * (1/rate)` with 1/rate divided late, the +-pi offset wrap, the five c7300 arguments
// (offset, speed, max_speed, acceleration, &motion), 0xc75d0's (yaw, pitch, acceleration), 0xc7750's arguments
// (motion in ECX, new speed pointer in EDX, offset pointer on the stack, XMM3 rate / XMM4 speed / XMM5 offset),
// both calls running before the `yaw_done && pitch_done` test, the done path (current = target, velocity =
// *0x4687a4), the yaw/pitch clamps without the `unchanged` flag, direction and next (speed * rate + angle),
// clamped dot in operand order i,k,j, the cross product signs, 0x30bf0, acos(dot) / rate capped at max_speed
// (0x322bd8 behind function_50650), the velocity scaling and the frame/no-frame tail. Constants checked in the XBE:
// 2pi 0x43f17c, pi 0x45dddc, -pi 0x45df50, 1.0 0x45dbc0, -1.0 0x45dbcc, +-0.0001 0x45dbdc/0x45ddfc. The 9 missing
// bytes are encodings (ours folds [edi] loads into mulss memory operands where retail preloads XMM0-2; stack
// layout 0x8c vs 0x80), not a statement. Retail's slot map (offsets after its `push ebx`): wraps byte 7; offsets 8/0xc;
// current-in-frame 0x10..0x18 reused for the speeds and later yaw/pitch; desired angles 0x1c/0x20; current angles
// 0x24/0x28 reused for the new speeds; velocity copy 0x2c..0x34 reused for next; desired-in-frame 0x38..0x40 reused for
// target then direction; motions 0x44/0x64.
// Inlining probes (accumulator 0xc7750, 28, 227 bytes): `static` on 0xc7750 1103 (same); 40 dead statements
// before the calls 1098 (2866, still inlined); 60 live statements (4059 bytes, still inlined: the caller's size does not
// matter); file flag /Ob1 1204 (1889 bytes: the static helpers and trig stop inlining); the c7300..c7750 sequence
// duplicated into the wraps and else arms (no inlining, 2575 bytes, the compiler does not merge them) 718. The inliner
// keeps the calls out of line only when they sit in a conditional block (round 197's tests), never from the size
// of the caller or the callee's linkage.
// MiniMax R (11-11): no new form tried this round, no lower score (563): retail tests its second pointer at the entry and leaves the body when it is null, this build stores two zeroed speeds first and only then branches, and the frame is 0x8c against retail's 0x80.
// MiniMax B (11-13): no new form, no lower score (563): retail tests its second pointer at the entry and leaves the body when it is null, ours stores two zeroed speeds first and only then branches; the frame is 0x8c against retail's 0x80.
// MiniMax G (11-13): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80, and the
// two 0xc7750 calls still pass their arguments on the stack where retail passes them in xmm registers; the
// accumulator form of 0xc7750 that gives 28 is inlined into this body, so neither change is kept.
// MiniMax A (11-13): no new form tried this round, no lower score (563): retail tests its second pointer at the
// entry and leaves the body when it is null, this build stores two zeroed speeds first and only then branches,
// and the frame is 0x8c against retail's 0x80; the two 0xc7750 calls still push position and velocity on the
// stack where retail passes them in xmm5 and xmm4: BLOCKED-BY 0xc7750's inlining.
// MiniMax D (11-15), NOT kept: 608 (was 614), a 6-point gain, under the 8-point bar for a function above 30.
// MiniMax D (11-15): no new form, no lower score (563): the frame is 0x8c against retail's 0x80, retail tests its second pointer at the entry and leaves the body when it is null while this build stores two zeroed speeds first and branches afterwards, and the two 0xc7750 calls still pass their arguments on the stack where retail passes them in xmm registers.
// Y616: Paired speed zeros after transforms or after initial angles 570/575,
// selected converted direction pointers 662, azimuth/elevation storage names
// 563, velocity sampled directly into the axis 591, named horizontal lengths
// 563, shared i-k-j dot in both phases 563 (2480 bytes), untransformed arm
// first 572. The frame immediate and motion argument delivery still differ.
// MiniMax R (11-17): no new form, no lower score (563): the frame is 0x8c against retail's 0x80 and this build zeroes two xmm registers into stack slots where retail keeps the first vector in xmm0, xmm1 and xmm2; the inlining of 0xc7750's callee is what the rest of the body rides on: BLOCKED-BY 0xc7750.
// MiniMax G (11-20): no new form, no lower score (563): the frame is still 0x8c against retail's 0x80 and the two
// calls to 0xc7750 still pass position, velocity and time on the stack where retail keeps them in XMM5, XMM4 and
// XMM3; giving 0xc7750 retail's own convention (28 at 227 bytes) makes LTCG inline it into this function and the
// score goes to 995, so the two functions cannot both improve: BLOCKED-BY 0xc7750's convention.
// MiniMax I (11-20): 491 (was 560): the velocity copy is gone - the speed comes from the pointer's own components and the axis is sampled from it inside the branch - which drops a frame slot and 30 bytes (2453 against retail's 2483); what is left is the frame at 0x8c against retail's 0x80 and the two 0xc7750 calls, which still pass position, velocity and time on the stack where retail keeps them in XMM5, XMM4 and XMM3: BLOCKED-BY 0xc7750's convention.
// Separate speed, angle, or both outputs 498/491/498.
// With prediction-entry defaults 635/634/634. Defaults after magnitude 542.
// Paired outputs 591, idle-arm defaults 544, late reciprocal with
// original/separate speed outputs 498/505. NOT kept: all forms tie or
// regress. The frame and speed slots still differ.
// Framed directions through shared basis dots, setter, or both 491/491/491.
// Return by value 628, with shared dots 627. Pass by value 669, with setter
// 669, and pass/return by value 703. NOT kept: the shared operations tie.
// Returned values raise the score, and by-value inputs also lose the two
// matched transitive callers. The frame and step arguments still differ.
// M3 lane 3 r333 (fast with 0x1e5af0 and 0x1faf80, both MATCH in every form; control 491): yaw and pitch as vector2f
// pairs (current and desired angles, speed, offset) with the speeds zeroed in the non-moving branch 555 (2450 B); plus
// 0xc7750's new speeds in their own pair (retail's EDX slot is not the input speed's) 638 (2446 B); plus the final
// angles as a pair 631 (2449 B); the prediction through the existing turn in include/axis_rotation.h on a copy of the
// frame-local current (retail copies current into the velocity copy's slot and turns it in place) 637 (2451 B), with
// the angle pairs 634 (2444 B), with the first pairs only 636. With stack offsets and XMM numbers masked (base 256) the
// turn with the angle pairs is 229. Diagnostic: 0xc7750's accumulator form in a file of its own built /Ob1 stays a call
// as in retail (28 there); this body is then 668 and loses 0x1e5af0 (42) and 0x1faf80 (228), while the pair forms give
// 626-630 with both callers matched (the turn with the angle pairs 628, masked 214). Body unchanged; BLOCKED-BY 0xc7750.
// M3 lane 14 r182 (fast with 0xc7750 86, 0x1e5af0, 0x1faf80, 0x1faa20, 0xc7300 and 0xc75d0; control 491): the
// prediction's axis through normalize_inline and its projection through dot3f 603 (2441 B); plus the final dot and cross
// product through dot3f/cross3f 603; only the latter two 492; the to-frame helper's components read into locals bound by
// reference (retail preloads them) 614 (2475 B), with 0x1e5af0 40, 0x1faf80 175 and 0x1faa20 287 lost; that plus
// 0xc7750's accumulator form in an /Ob1 file of its own 657, the same three lost. Body unchanged.
// M3 lane 16 r217 (fast screen with 0xc7750 86, 0x1e5af0, 0x1faf80, 0x1faa20 and 0xc60c0; control 491): the velocity copy
// restored (`vector3f angular_velocity = *velocity;`, retail copies it at 0xc7b5c) 560; the speeds left uninitialised
// and zeroed in an else arm of the speed test (retail zeroes them at 0xc7dba, after the test; the entry then tests the
// frame first as retail does, frame 0x88) 544, with the velocity copy as well 608; limits read into four named locals
// 616 (0x1faf80 16, 0x1faa20 259 and 0xc60c0 311 lost: velocity becomes a register parameter). With 0xc7750's
// accumulator form kept out of line (diagnostic, see its note) this body colours limits and velocity to EBX/EBP in the
// first pass, so they become register parameters and all four callers lose; retail's needs both uncoloured there.
// Body unchanged.
// M3 lane 3 r343 (fast with 0x1e5af0, 0x1faf80, 0x1faa20 and 0xc60c0; control 491): the frame (0x8c against retail's
// 0x80) compared slot by slot with retail's sharing (the wraps byte; one 8-byte cell for magnitude, cosine, predicted
// angles, offsets, dot and turn; 12 B for the frame-local current, then sine, speeds and final angles; desired angles;
// current angles, then the new speeds 0xc7750 writes; 12 B for the velocity copy, then a turned copy of the frame-local
// current, then next; 12 B for desired-in-frame, target and direction; two motions). Yaw/pitch pairs as s_view_angles,
// speeds zeroed in an else arm, the velocity copy normalised by normalize_inline, a late reciprocal, the target turned
// in place by matrix_transform_vector and the prediction as the existing axis turn of a copy of the frame-local current
// 604 (2480 B; aligned 464 -> 406, masked 357 -> 245, frame 0x90); without the predicted pair 658; the prediction on
// the current itself 634; a separate unit axis ahead of the copy 634 (frame 0x8c, every slot as retail's but the axis's
// own 12 B: retail keeps the axis in XMM6/XMM0/XMM1), with the early reciprocal 662; the to-frame input read first
// (retail preloads it) 645 on that form and 621 on this body, both losing all four callers (current becomes a stack
// argument). Body unchanged; BLOCKED-BY 0xc7750.
// M3 lane 4 r298 (h2m fast with 0xc7750 (86), 0x1e5af0, 0x1faf80, 0x1faa20 and 0xc60c0 (MATCH); control 491):
// 0xc7750's new speeds into their own locals (retail's EDX slot is apart from the input speed) 498; with the speeds
// zeroed in an else arm of the speed test 544 (2452 B); the velocity copied into the axis ahead of the speed, the speed
// read from the copy, 586 (2454 B), with the separate new speeds 581; the done path as if/else (single exit) 491 (same
// code); the velocity turn through the existing scale helper (velocity, turn, velocity) 491 (same code). Body
// unchanged; BLOCKED-BY 0xc7750.
// M3 lane 11 r204 (fast screen with 0x1e5af0, 0x1faf80, 0x1faa20 and 0xc60c0, MATCH each run; control 491). One-file
// link-time builds searching for the smallest inlining threshold that expands the 0xc7750 calls: this body's
// stack-argument 0xc7750 58 (a call in the full image), the accumulator form 42 (expanded); with the accumulator form,
// one enclosing test around both calls 50, an early return ahead of them 50, an extra unused parameter 40. 0x38450's
// call reads 56 expanded and 57 kept, so the accumulator form needs about two more conditional levels than retail shows
// at these calls. Forms: the velocity axis as three scalars from the velocity pointer 662 (2421 B, frame 0x88); those
// scalars from the velocity copy 592 (as above); the from-frame rows with their first two terms swapped 491 (same
// code); the clamped target built in a direction of its own, the from-frame rotation written straight into the target
// 599 (2440 B); the two motion records declared at function scope 491 (same code). Body unchanged; BLOCKED-BY 0xc7750.
// M3 lane 7 r268 (h2m fast with 0x1e5af0, 0x1faf80 and 0x1faa20, MATCH each run; control 491, register- and
// offset-masked aligned 266 of 611 rows): the to-frame helper's rows through dot3f 491 (masked 268); the two speed
// initialisers moved down to the speed test (the entry then tests the frame first, as retail) 635 (2450 B, masked 265);
// the to-frame rows built in a local and stored once 628 (2469 B); the two frame-local vectors given descriptive names
// (retail keeps current below desired) 491, the same code (their homes follow reference counts); `inline` on the
// to-frame helper 491 (same code). Body unchanged; BLOCKED-BY 0xc7750.
// M3 lane 1 r210 (fast screen with 0x1e5af0, 0x1faf80, 0x1faa20 and 0xc60c0, MATCH each run; control 491, aligned 464,
// masked 238). The to-frame rows load the vector's component and multiply by the frame row from memory, where retail
// preloads the vector in XMM0-XMM2 and loads each frame element: 1, 2, 3, 4, 5, 6, 7, 8, 12 or 16 dead initialised
// locals at the top 491 each (no numbering phase); the to-frame helper's parameters as (out, v, frame), (v, frame,
// out) or (frame, v, out) 491 each (same code). Forms: `wraps` computed after the four angles 660 (2426 B); the
// `unchanged` flag declared ahead of `wraps` 654 (2425 B); the axis scaled through the file's vector_scale_in_place
// on the velocity copy 490 (one point, under the bar). Body unchanged; BLOCKED-BY 0xc7750.
// M3 lane 11 r213 (fast screen with 0xc7750 86, 0x1e5af0, 0x1faf80, 0x1faa20, 0xc60c0, 0xc7300 and 0xc75d0 MATCH;
// control 491): the final turn scaling through the file's vector_scale_in_place 491; the final angles summed as
// `desired + offset` 491; the turn angle as `rate * speed` 491; the speed through magnitude3d 491 (the same code each);
// the speed test as `fabs(speed) >= 0.0001f && speed != 0.0f` 576 (2455 B). Retail keeps the yaw result in BL across
// the second 0xc7750 call, ours in a stack byte. BLOCKED-BY 0xc7750. Body unchanged.
// M3 lane 16 r243 (H2M_FAST with 0xc7750 86, 0x1e5af0, 0x1faf80, 0x1faa20, 0xc60c0, 0xc7300 and 0xc75d0; control 491,
// aligned 464). Measured on two bases: main's, and one with 0xc7750's register form (28 at 227 B) kept out of line by
// a diagnostic that is never kept. On the out-of-line base main's body is 668 (2420 B) and loses 0x1e5af0 42,
// 0x1faf80 228, 0x1faa20 309 and 0xc60c0 382: `limits` then holds EBX for the whole body and is passed in EBX where
// retail pushes it. There: speeds zeroed in an else arm 670; plus the velocity copy through normalize_inline 674;
// plus the late reciprocal 677; plus separate new speeds 677 (callers lost each time); current, desired, speed and
// offset as yaw/pitch pairs with the else-arm zeros 629 (2456 B) with all four callers MATCH, so the pairs give
// retail's convention; plus separate new speeds 630; plus the final angles as a pair 626; plus normalize_inline and
// the late reciprocal 641; plus the predicted angles named as a pair 605 (2486 B); plus the target turned in place
// and the prediction through the existing axis turn on a copy of the frame-local current 604 (2487 B); plus the
// to-frame helper reading the vector's three components into locals 485 (2501 B, aligned 368; callers MATCH, where
// the same helper form loses them on main's scalar body). From that: without the in-place target 546; without the
// named predicted pair 508; without the late reciprocal 497; without the final pair 485; the last from-frame through
// matrix_transform_vector 485 and the turn written out with named cross terms 485 (same code each); without the
// separate new speeds 477 (2507 B, aligned 356), and from that without the in-place target 546, without the
// predicted pair 487, without the late reciprocal 480, without the final pair 485, without the current pair 492,
// without the desired pair 477 (same code), without the offset pair 485, without the speed pair 475. The prediction
// written out in place of the axis turn gives retail's exact 2483 bytes there (601, 603 without the new speeds, 601
// with the copy kept) but `limits` takes EBX again and the callers are lost (0x1e5af0 41, 0x1faf80 210, 0x1faa20
// 192, 0xc60c0 173); without the preloading helper as well 621 with the callers MATCH; without the in-place target
// as well 638, lost. 0xc7750's register form left to the link with the 485 body: expanded twice, 1135 (2900 B).
// On main's base (0xc7750 unchanged): the 477 form (pairs for current, desired, speed, offset and final angles, the
// named predicted pair, else-arm zeros, normalize_inline on the velocity copy, the late reciprocal, the in-place
// target, the axis turn on the copy and the preloading to-frame helper) 472 (2501 B, aligned 392, every companion as
// on main); without the late reciprocal 483; without the speed pair 642 (callers lost); without the final pair 481;
// without the preloading helper 516; without it and the axis turn 631. Only the calls to existing helpers and the
// helper's named locals (normalize_inline, the axis turn, the in-place target, the preloading helper) 625; plus the
// else-arm zeros 501; plus the late reciprocal 509; without the preloading helper 645; without normalize_inline 640;
// normalize_inline, the in-place target and the helper alone 669 (callers lost); the 509 form plus the offset pair
// 565 (callers lost), plus the speed pair 514, plus current and desired 501, plus the final pair 496. HELD lead (held
// as a patch): the 472 form; its gain needs the predicted angles named (used once each) and the reciprocal's
// declaration moved, which are match-only forms. Its frame is 0x90 against retail's 0x80; the entry is then retail's
// (frame test first, the vector preloaded in XMM0, XMM2, XMM1). Body unchanged; BLOCKED-BY 0xc7750.
// M3 lane 14 r208 (fast screens with 0xc7750 86, 0x1e5af0, 0x1faf80, 0x1faa20 and 0xc60c0, MATCH each run; control 491,
// aligned 464, masked 266): `wraps` computed at the top, ahead of the to-frame block, 659 (2425 B); the turn clamp
// through the file's MIN macro 491, the dot clamp's first test written `dot < -1.0f` 491, `target` declared with the
// frame-local vectors 491 (the same code each); the speeds declared without initialisers and zeroed in an else arm of
// the speed test 544 (2452 B). Both 0xc7750 calls sit at top level in retail too, with the same calls ahead of them
// (0x30bf0 three times, 0xc7300 twice, 0xc75d0). Body unchanged; BLOCKED-BY 0xc7750.
// M3 lane 2 r209 (reduced-image screens with 0xc7750, 0x1e5af0, 0x1faf80, 0x1faa20, 0xc60c0, 0xc7300, 0xc75d0, 0xc8290
// and 0xcba50; control 491). 0xc7750 now has a file of its own built /Ob1 and matches there, as retail calls it at
// 0xc7e73 and 0xc7e9c. With it out of line main's body is 668 and loses 0x1e5af0 42, 0x1faf80 228, 0x1faa20 309 and
// 0xc60c0 382 (`limits` becomes a register parameter). Kept, 491 -> 479 with all four callers MATCH and the full check
// losing nothing: current, desired, speed, offset and the final angles as the existing yaw/pitch pair type, the speeds
// zeroed in the else arm of the speed test (retail's stores at 0xc7dba), the velocity copy through normalize_inline,
// the clamped target turned in place by matrix_transform_vector, the prediction through the existing axis turn on a
// copy of the frame-local current, and the to-frame helper reading its vector's components into three locals (retail
// preloads them). On that form (each with 0xc7750 and the callers MATCH): only the four pairs and the else-arm zeros
// 629; the reciprocal's declaration after the predicted vector 487, with the predicted angles named as a pair too 477
// (lane 16 r243's form), the named pair alone 480; the reciprocal written `* (1.0f / rate)` at each use 494, with the
// named pair 472; `/ rate` at each use 487 (the compiler forms one late reciprocal), with the named pair 477; separate
// new speeds from 0xc7750 496 (485 on lane 16's form); 0xc7750's parameters as (motion, time, position, velocity,
// out_velocity, out_position), the order retail's float argument setup implies, 479 (no count moves), with the
// separate new speeds 496. Left: the frame (0x98 against 0x80), where retail keeps the scaled axis in XMM6/XMM0/XMM1
// and overlays the predicted copy on the velocity copy's slot (ours stores the first scaled component back while the
// early reciprocal holds a register), reads the predicted angles back as floats for the two speeds (ours finishes
// them on the x87 stack), and passes 0xc7750 a speed slot apart from the input speed.
// M3 lane 14 r210 (fast screens with 0xc7750, 0x1e5af0, 0x1faf80, 0x1faa20 and 0xc60c0, MATCH each run; control 479).
// Frame reading: retail's 0x80 frame is nine cells in creation order: wraps; an 8-byte cell for the speed magnitude,
// the cosine, the predicted-angle pair (both atan2 results stored there, yaw then pitch) and the offset pair; a 12-byte
// cell for the frame-local current vector, the sine, the speed pair and the final angles; the target angles; the
// current angles shared with 0xc7750's output speeds (retail passes it X+0x20/X+0x24, apart from the input speed); the
// axis shared with the predicted copy and `next`; the desired-in-frame vector shared with the target and `direction`;
// the two motion records. Forms: separate output speeds 496 (frame 0x94); `/ rate` at both uses 487 (0x94); both 508
// (0x90, the current angles and output speeds then share a cell); sine and cosine passed straight to the axis turn 485
// (0x90); those three with the predicted angles as a pair 487 (2513 B, frame 0x88: the predicted copy then shares the
// axis cell and the target the desired cell as in retail, the speeds take retail's late divss; left are two 4-byte
// spill cells in the axis turn); the same through rotate_vector_170d70 487 (same code). The rest of the grid of those
// four (n separate output speeds, r `/ rate` at both uses, d sine and cosine passed straight, p the predicted pair):
// p 480; p+d 491; r+d 490; r+p 477 (2507 B); r+p+d 488; n+d 483; n+p 497; n+p+d 491; n+r+d 488; n+r+p 485 (2501 B);
// through rotate_vector_170d70: n+r+d 488, r+p+d 488, n+r+p 485, n+p+d 489, n+d 483. Body unchanged.
// M3 lane GB r96 (121 fast trials across 13 batches + plain full-LTCG checks; all 13 peers MATCH throughout; control
// 479 at 2462/2483 B, fr=0x98, 608/611 insns, +0x2, al=403, mk=116): best 479 -> 17 (-462 pts, exact 2483/2483 B,
// exact 0x80 frame, exact 611/611 insns, +0x41, al=24, mk=14, all 493 tail insns exact): called existing matched
// function_11df30 at all three angle conversions (current_angles, target_angles, predicted_angles) using vector2f,
// existing vector_normalize_in_place on axis, rotate_vector_170d70(&predicted, &axis, (real)sin(angle), (real)cos(angle)),
// vector2f new_speed for 0xc7750 outputs, / rate at both speed divides, unit_direction_from_angles(dir, pitch, yaw)
// (swapped across declaration, definition, 0xcba50 and 0xc7840's three calls), dot3f(&next, &direction),
// cross3f(&direction, &next, velocity), and 0xc7750 parameter order (motion, time, position, velocity, out_velocity,
// out_position) matching retail's caller register setup (without the 0xc7750 parameter order 23, al=28, mk=14). Also
// tried (not kept): function_x84d9e8 + basis_dot_xzy 47, direct sin/cos without vector_normalize_in_place 70/76, without
// predicted_angles 0x11df30 485 (fr=0x90), basis_dot_xzy 17/23 (flips 0x0c2d00 to 2; dot3f keeps 0x0c2d00 MATCH),
// normalize3d.h 17 (flips 0x185be0 to 2; vector_normalize_in_place keeps 0x185be0 MATCH), HEAD tail dot 82/97,
// unit_vector_to_frame flat row orders 17/23 (dot3f/stepwise/matrix3x3/ikj decl order break 0xcba50 8-170), shared
// axis_rotation.h edit 81/86 (breaks 0x1161f0/0x1ff360/0x2551f0/0x26d570), diagnostic asymmetric target pitch 7 (al=8;
// symmetric on both 35, mk=7).
// HELD by machine 3: the 17 form also needs the 0xc7750 outputs in a second vector2f (match-only split), the
// direction helper's parameters swapped and a 0xc7750 parameter order that retail's call registers do not show (rate
// in xmm3, offset in xmm5, speed in xmm4 at both calls). KEPT the real forms only (0x11df30 at the three angle
// conversions with vector2f, vector_normalize_in_place, rotate_vector_170d70, / rate, dot3f, cross3f): 479 -> 217
// (full check). Lead: retail's new speed goes to its own stack slot (esp+0x28 at the first call), not back over speed.
// M3 lane 15 r208 (reduced-image screens with 0xcba50, 0xc7750, 0xc7300, 0xc75d0, 0xc8290, 0xc60c0, 0x1e5af0, 0x1faf80
// and 0x1faa20, MATCH unless named; control 217). The held lead rebuilt on today's tree: the new speeds in a second pair
// and the direction helper's angles swapped 239 with the sine and cosine locals, 23 with sin and cos passed straight to
// the rotation (frame 0x80), plus 0xc7750's (motion, time, position, velocity, ...) order 17. Without the direction
// helper's swap 26: retail evaluates the `next` call's yaw argument first, the right-to-left order of a last-declared
// yaw. Reading on the 17 form: the compiler canonicalises each to-frame row (row 1 or row 2 written in another term
// order, the same code), ranking the terms by the preloaded components' order (forward and up rows first, third,
// second; left row third, second, first), where retail keeps the left row as written at the first site and gives it
// the other rows' order at the second. Forms on the 17 form: the helper without its preloaded components 613 (0xcba50
// 209); the components preloaded i, k, j / k, j, i / j, i, k 28/29/29 (0xcba50 8 each); the rows stored forward, up,
// left 27 (0xcba50 17) and left first 26 (0xcba50 16); the rows built in a local vector and copied 646 (0xcba50 140);
// the three rows named and then stored 35 (0xcba50 MATCH: the second site's left row and the target-angle square
// order become retail's, but the axis normalize, the predicted rotation and the predicted angles' square order flip);
// those stored up row first 50; only the left row named 42; two rows named 35 each (forward and up: 0xcba50 32); only
// the forward row named 42; three rows named with each other preload order 49 each; the frame-local vectors renamed
// three ways, declared in the other order, the angle pairs declared together or at the top 17 each. Body unchanged.
// M3 lane GD r43 (24 compiled untried fast trials across 2 batches + full-image confirmation with 0xcba50, 0xc7750,
// 0xc7300, 0xc75d0, 0x30bf0, 0xc60c0, 0x1faa20, 0x1faf80, 0x1e5af0 and 0xc8290 all MATCH unless noted; control 217 at
// 2483/2483 B, fr 0x88, 611/611 insns, +0x2, al 63, mk 25). HELD 217 -> 186 (-31, full-image confirmed, 0 lost, ONLY
// 0xc7840 changed across the whole image; 2483/2483 B, fr 0x84, 611/611 insns, al 26, mk 21): passed (real)sin(angle)
// and (real)cos(angle) straight into rotate_vector_170d70, removing the two one-use sine/cosine locals and matching
// retail's entire prediction rotation register schedule. Other clean trials on 217: late speed decl 217, tail
// matrix_transform_vector 217, unit_vector_to_frame returning vector3f * + static inline 217, unit_vector_to_frame
// (frame, v, out) 217 (all same code); unit_direction_from_angles taking vector2f const * 257 (0xcba50 11) or vector2f
// by value 603 (0xcba50 85). On 186: MIN on turn 186, vector_scale_in_place on velocity 186 (same code); bitwise &
// dropping pitch_done 532 (2484 B); unit_vector_to_frame alias guard 685 (5 peers lost). Match-pursuit trials on the
// held 17 form (rebuilt at 17, al 15, mk 14): late speed decl 17, unit_vector_to_frame returning vector3f * + static
// inline 17, (frame, v, out) 17, tail matrix_transform_vector 17 (all same code); vector2f const * direction helper 60
// (0xcba50 11, al 11, mk 9); vector3f copy in unit_vector_to_frame 658 (5 peers lost); matrix3x3 const * to-frame or
// local matrix3x3 const *m 103 each (0xcba50 2/34); axis pointers in to-frame 74 (0xcba50 34); alias guard 684; bitwise
// & dropping pitch_done 503 (with 3 named rows 497).
// HELD by machine 3: dropping the two one-use locals is a match-only form, kept only inside a byte match; the patch is
// held and the body is unchanged.
// M3 lane GC r42 (39 compiled untried fast trials across 5 batches with 0xcba50, 0xc7750, 0xc7300, 0xc75d0, 0x30bf0,
// 0xc60c0, 0x1faa20, 0x1faf80, 0x1e5af0, 0xc8290 and 0x11df30, all MATCH unless noted; control 217 at 2483/2483 B,
// +0x2; body unchanged): on HEAD 217: C89 top-of-function local declarations, real_bounds const *limits,
// frame->rotation + __forceinline to-frame, and real c[3] assigned to-frame all tie 217; real c[3] brace-init and
// field-copied vector3f c + named rows x/y/z both drop 217 -> 211 (-6, under keep bar, all 11 peers MATCH; vector3f c
// without named rows 212); shared unit_clamp_angles across 0xc7840 and 0xcba50 223 (0xcba50 118); atan2 +
// unit_vector_pitch at all 3 sites 455 (2496 B). Match-pursuit breakthrough on the held 17 lead (rebuilt at 17, 11/11
// peers MATCH): field-copied vector3f c (c.i = v->i; c.j = v->j; c.k = v->k;) + named rows real x, y, z in
// unit_vector_to_frame drops 17 -> 7 (2483/2483 B, exact 0x80 frame, +0x41, 604/611 insns byte-exact, all 11 peers
// including 0xcba50 MATCH), fixing both Site 2 left row and target_angles sqrt without flipping axis/predicted/
// predicted_angles (leaving only the 7 insns of Site 1 left row; same 7 with j/i/k row order, brace-init vector3f c,
// interleaved row stores, vector3f_assign input, frame->rotation inline, y-x-z order, or (frame, v, out); vector3f_assign
// out/both and x-z-y order 7 with 0xcba50 32; NOT kept: rests on held match-only 17 base and named row locals); real
// c[3] assigned without named rows drops 17 -> 11 (11/11 peers MATCH, fixes Site 2 left row; returning vector3f * 11;
// + named rows 16, 0xcba50 11; k/j/i assign 25, 0xcba50 8); real c[3] brace-init and vector3f c without named rows 35
// each (11/11 peers MATCH); c.i/k/j or c.j/i/k + named rows 21 (0xcba50 8); vector3f r output copy 60; C89 all/scalars,
// top vectors, real_bounds const *limits, frame->rotation + __forceinline, and v->n[0..2] scalars all tie 17; shared
// unit_clamp_angles 48 (0xcba50 118); dot3f on field-copied c 75/74 (0xcba50 36); stepwise y 95 (0xcba50 6); early
// unchanged 119; 3-row loops 279/283 (0xcba50 61); atan2 + unit_vector_pitch all 3 sites 393; if (!frame) 611 (2474 B).
// M3 lane 15 r209: MATCH (reduced-image screens, the fast check and the plain check; 0xcba50, 0xc7750, 0xc7300,
// 0xc75d0, 0xc8290, 0xc60c0, 0x1e5af0, 0x1faf80 and 0x1faa20 MATCH in every run named here unless a score is given).
// Control 217. The four parts of the held lead measured alone and together on today's tree: sin and cos passed
// straight to the rotation 186; 0xc7750's (motion, time, position, velocity, ...) order 213; the direction helper's
// angles swapped 212; those two 208; the new speeds in a second pair 244 (with the 0xc7750 order 244, with the helper
// swap 239, with both 239); sin/cos + the 0xc7750 order 182; sin/cos + the helper swap 181; those three 177; sin/cos +
// the second pair 32; + the 0xc7750 order 26; sin/cos + the second pair + the helper swap 23; all four 17. With the
// to-frame helper copying its vector member by member into a local and naming its three rows (GC r42's form) 7: the
// first site's left row summed k, j, i where retail sums j, i, k.
// Cause of the last 7 (a traced compile's rank view of the reassociation sort): a product's weight is the higher
// leaf plus twice the lower, modulo 0x10000, and the copied vector's members at the first site weighed 0x1b40, 0x1b80
// and 0x1bc0, so the left row's j and k products (frame element 0xc008) weighed 0xf738 and 0xf7b8, above the i product
// (0x1b80). Retail's order needs the k member in the next block of 32 symbols (weight 0x2800 and up: its product then
// wraps to a small weight) while i and j stay below it, which is the count with two or three more symbols ahead of
// the first site: 2, 3, 34 or 35 unused initialised locals at the top of the body each gave a byte match (diagnostic,
// not kept: 33 and 36 leave 7), 34 in the middle of the body matched too, 34 after the last statement, or 17 or 34
// inside the helper, gave the other wrong order (i, k, j at the first site, 7).
// Kept, with the match: the two next angles named (next_yaw, next_pitch: two symbols, and retail's yaw-first
// evaluation of the `next` direction, so the direction helper keeps its (direction, yaw, pitch) order and the held
// lead's parameter swap is not needed); sin and cos passed straight to the rotation; the stepped speeds in their own
// pair (retail gives 0xc7750 a stack home for the new speed apart from the old one's); 0xc7750's parameters as
// (motion, time, position, velocity, out_velocity, out_position), the order retail's two calls set their float
// registers up in, last to first (velocity in xmm4, position in xmm5, then time in xmm3; 0xc7750 matches in either
// order); and the to-frame helper's member copy and named rows (0xcba50 keeps its match).
// Also measured on the matching form: without the 0xc7750 order 6 (only the two calls' register set-up order); the
// helper's local copied as a whole (`vector3f c = *v;`) 658 (0xcba50 177, 0xc60c0 173, 0x1e5af0 41, 0x1faf80 210,
// 0x1faa20 192); the helper with three scalar locals and no named rows 76; on the 7 form the yaw range named alone 7,
// the angle between the two directions named alone 7, both named a byte match (two symbols again, not kept: the next
// angles give the count and the evaluation order together); the next angles named with the helper swap kept: match.
// @retail 0xc7840
void function_c7840(transform4x3f const *frame, vector3f *current, vector3f const *desired, real rate, vector3f *velocity,
	real const *limits, real max_speed, real acceleration)
{
	vector2f speed;
	vector3f local_263186;
	vector3f local_0588e7;

	if (frame)
	{
		unit_vector_to_frame(&local_263186, frame, current);
		unit_vector_to_frame(&local_0588e7, frame, desired);
	}
	else
	{
		local_263186 = *current;
		local_0588e7 = *desired;
	}
	bool wraps = limits[1] - limits[0] - 6.2831855f > -0.0001f;
	vector2f current_angles;
	function_11df30(&current_angles, &local_263186);
	vector2f target_angles;
	function_11df30(&target_angles, &local_0588e7);
	bool unchanged = true;

	if (wraps)
	{
		if (limits[0] > target_angles.i)
		{
			target_angles.i += 6.2831855f;
		}
		else if (target_angles.i > limits[1])
		{
			target_angles.i -= 6.2831855f;
		}
	}
	else if (limits[0] > target_angles.i)
	{
		target_angles.i = limits[0];
		unchanged = false;
	}
	else if (target_angles.i > limits[1])
	{
		target_angles.i = limits[1];
		unchanged = false;
	}
	if (limits[2] > target_angles.j)
	{
		target_angles.j = limits[2];
		unchanged = false;
	}
	else if (target_angles.j > limits[3])
	{
		target_angles.j = limits[3];
		unchanged = false;
	}
	vector3f target;
	if (unchanged)
	{
		target = *desired;
	}
	else
	{
		unit_direction_from_angles(&target, target_angles.i, target_angles.j);
		if (frame)
		{
			matrix_transform_vector(frame, &target, &target);
			function_30bf0(&target);
		}
	}
	vector3f axis = *velocity;
	real speed_magnitude = vector_normalize_in_place(&axis);
	if (speed_magnitude != 0.0f)
	{
		vector3f predicted;
		real angle = speed_magnitude * rate;

		predicted = local_263186;
		rotate_vector_170d70(&predicted, &axis, (real)sin(angle), (real)cos(angle));
		vector2f predicted_angles;
		function_11df30(&predicted_angles, &predicted);
		speed.i = (predicted_angles.i - current_angles.i) / rate;
		speed.j = (predicted_angles.j - current_angles.j) / rate;
	}
	else
	{
		speed.i = 0.0f;
		speed.j = 0.0f;
	}
	vector2f offset;

	offset.i = current_angles.i - target_angles.i;
	offset.j = current_angles.j - target_angles.j;
	if (wraps)
	{
		if (offset.i > 3.1415927f)
		{
			offset.i -= 6.2831855f;
		}
		else if (-3.1415927f > offset.i)
		{
			offset.i += 6.2831855f;
		}
	}
	s_unit_motion yaw_motion;
	s_unit_motion pitch_motion;
	function_c7300(offset.i, speed.i, max_speed, acceleration, &yaw_motion);
	function_c7300(offset.j, speed.j, max_speed, acceleration, &pitch_motion);
	function_c75d0(&yaw_motion, &pitch_motion, acceleration);
	vector2f new_speed;
	bool yaw_done = function_c7750(&yaw_motion, rate, offset.i, speed.i, &new_speed.i, &offset.i);
	bool pitch_done = function_c7750(&pitch_motion, rate, offset.j, speed.j, &new_speed.j, &offset.j);
	if (yaw_done && pitch_done)
	{
		*current = target;
		*velocity = *g_4687a4;
		return;
	}
	vector2f angles;

	angles.i = offset.i + target_angles.i;
	angles.j = offset.j + target_angles.j;
	if (wraps)
	{
		if (limits[0] > angles.i)
		{
			angles.i += 6.2831855f;
		}
		else if (angles.i > limits[1])
		{
			angles.i -= 6.2831855f;
		}
	}
	else if (limits[0] > angles.i)
	{
		angles.i = limits[0];
	}
	else if (angles.i > limits[1])
	{
		angles.i = limits[1];
	}
	if (limits[2] > angles.j)
	{
		angles.j = limits[2];
	}
	else if (angles.j > limits[3])
	{
		angles.j = limits[3];
	}
	vector3f direction;
	vector3f next;
	unit_direction_from_angles(&direction, angles.i, angles.j);
	real next_yaw = new_speed.i * rate + angles.i;
	real next_pitch = new_speed.j * rate + angles.j;
	unit_direction_from_angles(&next, next_yaw, next_pitch);
	real dot = dot3f(&next, &direction);
	if (-1.0f > dot)
	{
		dot = -1.0f;
	}
	else if (dot > 1.0f)
	{
		dot = 1.0f;
	}
	cross3f(&direction, &next, velocity);
	function_30bf0(velocity);
	real turn = function_50650(dot) / rate;
	if (turn > max_speed)
	{
		turn = max_speed;
	}
	velocity->i *= turn;
	velocity->j *= turn;
	velocity->k *= turn;
	if (frame)
	{
		unit_vector_from_frame(current, frame, &direction);
		function_30bf0(current);
	}
	else
	{
		*current = direction;
	}
}

/* the unit's reaction to a damage report: the campaign's explosive
   grenade chain, the player controller's report, its shield recharge
   delay and stun, the timer +0x2bc, its death direction, the player and
   betrayal bookkeeping, the hit animation, the actor's perception of the
   attacker, its camera shake and, when it was a killing blow, its death */
// score 62 (was 116): The 0xb8 frame and length agree. Retail loads the owner player index before the grenade tag mask.
// MiniMax B (11-20): no new form kept, no lower score (62): the three statement-order forms this lane measured - the
// owner's two fields stored in the other order, the damage record's byte store before the owner store, and the shake
// call's direction taken through a named pointer - measure 56 together, but they are statement order, kept only with a
// match, so the file was restored to the body that scores 62; the stun block's add rate written with its operands
// swapped (report->scale * the definition's +0x34) measures 56 with the same code, so the product's operand order
// does not move it, and the shake's fields are still named locals where retail re-reads the definition's +0x58.
// MiniMax A (11-20): no new form kept, no lower score (62): reading the owner fields in retail's load order and putting the damage record's byte store before the owner copy measure 56, but that is a store order picked by score and under the keep bar, so the body is unchanged
// MiniMax E (11-14): the shake's minimum (the definition's +0x5c) named as a local and read twice: 116 -> 62 (1602 bytes,
// retail's length); the stun block then follows retail's instructions; left is the shake's own load order (retail reloads
// the definition's +0x58 for its division), the owner and damage store orders and the 0xc98a0 call's register roles.
// MiniMax E (11-20): no new form, no lower score (62): the owner fields are read in the other order and the 0xc98a0
// call materialises its word argument in ECX where retail uses EDX and loads the direction pointer before the pushes.
// Earlier score 62 (was 116): Retail interleaves owner-field reads and the grenade tag lookup. Earlier scores 129, 383, 399.
// Retail keeps unit_index in ebx (reloaded after the grenade
// block), report in ebp and the unit in esi, and spills the definition to [esp+0x10]; ours spills unit_index and the
// definition and uses ebx and edi as temporaries, so the prologue order, the stack slots (retail: definition 0x10,
// total 0x18, unit 0x1c, hard 0x20) and the byte re-load of flags for the sign test differ. Retail passes the bit of
// flags to function_15cbf0 masked with 0xffffff01, as a bool (its parameter and c_engine_peer::p29's are bool, 379 -> 370).
// Tried: definition written out at every use (605), unit declared after the other locals (353), total as one sum
// expression (367; it loads +0x44 first, so total is built with += to load +0x48 first), a (bool) cast on the
// function_15cbf0 argument (343, no change).
// Round 6 of #1049 (full statement walk against retail: the 19 calls, their order, every field offset, constant,
// condition direction and the switch table (cases 0-4, 6, 8, 9) agree; the 12 missing bytes are encodings, not a
// statement: 3 for `and edx, 0xffffff01` vs ours `and edx, 1` on the function_15cbf0 argument, the rest register moves).
// Two real differences. (1) Fixed (behaviour): retail passes function_ca700's last argument as the raw byte
// `report->unknown00` (`xor ecx, ecx; mov cl, [ebp]`; ca700 stores that byte at unit+0x330+i unchanged), where the
// source converted it to a bool (`test cl, cl; setne cl`), storing a nonzero byte other than 1 as 1. ca700's `flag` is
// a `byte` and `unknown330` a `byte[4]` now (ca700 stays 140, d9640 stays MATCH); this function's score goes 344 -> 379
// because the call is one instruction shorter and the positional score shifts (without the array change ca700 grows to
// 517). (2) Retail's function_15cbf0 takes a bool (`and 0xffffff01`): fixed, 379 -> 370 (0x15cbf0 still matches).
// What decides the rest: retail enregisters unit_index in ebx from entry (`mov ebx, [esp+0xc0]`; the non-grenade path
// reaches the badc0 call with it, only the grenade path reloads it) and spills the definition (reloaded from [esp+0x10]
// in five places, edi holds attacker_index); ours loads the argument straight into eax, uses bl for the hard temp,
// reloads ebx at the join and keeps the definition in edi. Retail also loads the flags byte twice (hard, then the sign
// test) where ours shares one load. Tried: all 24 orders of the unit/definition/hard/total declarations (with the byte
// flag: 379-390; 379 for unit first with definition before hard), `hard` as `(flags & 1) != 0` (344) or `== 1` (442).
// Round 85 (m3 lane 11, fast and plain; header before this round: score 370 (was 413)): the player index through the existing unit_get_player_index for both the test
// and the controller lookup (retail's NONE-first `or ecx, -1` shape of the inlined helper; matched 0xd03e0's form) 399 ->
// 438 (1586) alone; the sign test as the mask `report->flags & 0x80` (retail reads the byte again and tests it with
// `test dl, dl; jns`) 400 alone, both together 383 (1610): kept. Then (no gain, same code unless noted): the owner's
// object index stored before the player index (projectiles.cpp's order; retail stores +0xc8 first) 383; the switch on
// `report->unknown00 & 0x3f` with cases 0x1d.. 383, with the owner order 383; the 0x1147e0 block reading report->flags at
// each use 383; `hard` through TEST_FIELD_BIT 383. Left: retail gives unit_index EBX (reloaded after the grenade
// block) and keeps the definition in memory; ours gives the definition EBX and unit_index EDI there; slot order.
// Round 232 (m3 lane 3): 383 -> 129 (1602 bytes, retail's length) with the shake's range as a named local, read once
// under the other three tests and used for its own test, the subtraction and the division (`real range = ...0x58;
// if (range > report->distance) {...}`): the definition then stays in memory as in retail (masked aligned 56 -> 15).
// The same local with the test still reading the field (a mix) 127. Before it: the grenade owner through the existing
// function_bc190(unit_index, &owner) 478 (1546 bytes: it stays a call, its file is /Ob1); the shield maximum as
// `if (unit->unknown2cc > shield)` 383 (same code); a diagnostic only (reverted): the definition as a volatile local 268;
// the type word read once at the top into a short for its three uses 366 (aligned worse, a declaration moved up).
// On 129: the owner stored in function_bc190's order (object, player, team) 125, not kept (statement order); the
// shake's minimum named 75 positional only (aligned 47 unchanged, masked 15 -> 18), not kept; the add rate named before
// its test 129; `add < 0.0f` / `cap < 0.0f` 129; the cap's upper test without else 129; the shake passed straight to
// 0x1c9e10 129; `minimum > unit->unknown2e8` 129. Left: retail reads the shake's fields through a second copy of the
// definition pointer (`mov eax, edx`, no shared loads); the late blocks' ECX/EDX roles; the 0xc98a0 call sets its ECX
// argument before the pushes (a parameter-order lead for 0xc98a0, whose matched caller 0xc42e0 would have to follow);
// the owner store order; the damage NONE/byte store order. BLOCKED-BY 0xbc190's /Ob1 file for the owner fill.
// Round 234 (m3 lane 3): 129 -> 116 by the damage's NONE material store before function_b9dd0/function_d6660, where
// retail stores it (d6660 then clears the record and sets its own default, so retail's damage keeps that default);
// between the two calls 120. On 116: `inline` on 0xbc190's definition with the owner through function_bc190 141 (1598
// bytes; the grenade block matches, but 0xfaa60 inlines it too and rises 1220 -> 1275); the owner in 0xbc190's order
// (re-measure) 112; a named `distance` for the shake 61 positional only (aligned 46 unchanged, masked 14 -> 15, an extra
// register load); the stun's globals read at each use 93 (1606 bytes, masked 16); the shake test with its sides swapped,
// `scale * def[0x34]`, `x = x + add`, the minimum first in the shake sum and the grenade globals at each use 116 (same
// code); a named fraction 125 (1598 bytes, masked 12) and the shake in two steps 125.
// Combinations: distance + fraction 63 (aligned 45, masked 14, still the extra distance load), with the owner order 59
// (masked 10); globals at each use + fraction 138, + distance 122 (1610 bytes), all three 93; distance + owner order
// 57 (masked 11), fraction + owner order 121 (1598 bytes, masked 8), globals + owner order 89 (1606 bytes); the cap's
// upper test as `cap > 1.0f` 116 (other code, masked 15). The low counts are positional; only the owner order (a
// statement order, kept only with a match) and the fraction's stun multiply order move masked lines.
// Interleaved owner and grenade-tag reads 64, early player before both
// tag reads 64, tag before player and object 62, one owner-unit receiver 141,
// separate grenade handle 64, library owner copy 64, returned center for both
// event fields 389, and distinct event/center names 64. The 64 forms reach
// +0xd8 at retail length and delay the owner object-index load.
// MiniMax E (11-19): no new form, no lower score (62, baseline): the owner's two fields are still read in the opposite
// order (ours +0xc8 then +0xc4, retail +0xc4 then +0xc8), the shake's fields are still named locals where retail
// re-reads them from memory (dropping both names measures 383, re-reading only the divisor measures 116), the 0xc98a0
// call still sets its pointer argument after the other three pushes where retail sets it first, and a 300 s permuter
// run over the body found nothing below 62.
// Earlier score 62 (was 62): only register allocation and the block layout are left - the 0xc98a0 call sets its pointer
// argument after the three pushes where retail sets it first, and the shake and stun blocks take their pointers in
// other registers.
// One tag table 183. Typed grenade block, projectile reference, or both 62/62/62.
// Explicit selection with both 395, both with one table 183, typed handle before the player read 64,
// and masked typed handle before all owner reads 121. NOT kept: the 64 form advances the first difference to
// +0xd8 at retail length but delays the object-index load and raises the score.
// Owner declared before grenade lookup, early center or damage buffer, and both early 62 each.
// Split owner copy 62, flag before the trailing owner words 60, library copy 62, and player field plus remaining copy 62.
// NOT kept: the two-point gain keeps the initial owner load difference.
// Object-header or object accessor for the grenade owner alone or with the
// initial lookup, each with or without a named grenade handle, 62 in all
// eight forms. The owner load order and call setup still differ.
// Sampled player/object, player/object/team, player alone or object alone
// before publishing the owner, player first or object first: 62/58 in each pair.
// NOT kept: the object-first forms fix the first owner block through +0x14b
// at 1602 bytes, but four points is below the threshold and the one-use
// samples require a match. The damage flag, later call setup and shake remain.
// The owner indices still load in the opposite order. Typed damage, effect, or both grenade tag links
// 62/62/62, and both with a typed input block and projectile link 62. The four corresponding object-first
// forms score 58 and reach +0x14b. NOT kept: the tag types do not change the emitted loads, and the owner
// order alone gains four.
// M3 lane 6 r250 (fast screen with 0xca700 and 0x15cbf0, both MATCH; control 62). Retail's shake block tests the range
// through the spilled definition in EDX and then reads every field again through a copy in EAX, as an inlined helper
// taking the definition would. Forms: the shake through a new file-local inline helper taking the definition and the
// distance (fields read at each use), the range read in the test, 383 (1610 B), the same helper forceinline 383, the
// whole expression written into the call 383, the helper with the range named for the test 383 (1614 B): without the
// named shake fields the definition takes a register again; the minimum named ahead of the range test 62 (same code).
// M3 lane 3 r333 (fast with 0xc98a0, 0xc42e0, 0x10ff40, 0xca700, 0x15cbf0; control 62): retail sets 0xc98a0's ECX
// pointer before the three pushes, so under LTCG it is declared last: 0xc98a0 as (unit_index, type, value, direction)
// with the definition, the declaration and both calls (0xc42e0 and this one) changed together 56 (aligned 59 -> 54),
// 0xc98a0 and 0xc42e0 still MATCH and the call then matches retail; a 6-point lead, under the bar, not kept. On it: the
// 0x15cbf0 test as nested ifs 56; the owner stored object first 52; plus the type byte stored before the owner copy 50
// (statement orders, match-only); all three 50. A forced-ranking search (30 candidates) found nothing. Left: retail
// loads the unit's +0x13c ahead of the player test's branch, the shake block, and the ECX/EDX roles after it.
// M3 lane 14 r182 (fast with 0xbc190, 0x10b4d0, 0x242660, 0xc98a0, 0xc42e0, 0xca700 and 0x15cbf0, all MATCH in every
// form; 0xfaa60 1146 -> 1212 with the `inline`; control 62). Lead, match-only, not kept: `inline` on 0xbc190's definition
// with the owner through function_bc190(unit_index, &owner) 135 (1598 B; the owner block becomes retail's: +0xc4 loaded
// first, stores object, player, team); 0xc98a0 as (unit_index, type, value, direction) everywhere 56; the unit's +0x13c
// named once (`long player_index`) for the 0x15cbf0 test and call 62 (same code); the first two 129; all three 52 (1602
// B, first +0x14b: the +0x13c load moves ahead of the branch as in retail); plus the type byte stored before the owner
// copy 50 (first +0x478). Left on 50: the shake block, where retail tests the range through the reloaded definition
// (EDX), copies the pointer (`mov eax, edx`) and re-reads every field through the copy, and the stun block's and the
// 0xcaa60 call's scratch rotation (likely following it). On 50: the shake fields read at each use 385, through a new
// inline helper (definition, distance) 385, through a second named pointer 392, through a pointer bound by reference (in
// the block, for the test too, as a reference parameter) 386 each: the extra references lift the definition (rank 20
// over B1..B70) above unit_index (7-11) for EBX. Only the minimum named 102 (first +0x478: the test's range value is
// reused for the subtraction); range named and reused, the others read 111; range for the test only 393; only the
// maximum 393; range and minimum named with range re-read 132. A forced-ranking search from the 50 form found no single
// decision. The lead is held as a patch.
// M3 lane 16 r217 (fast screen with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xbc190, 0x10b4d0, 0x242660 (all MATCH in every
// form), 0xfc330 29 and 0xfaa60 1146 (1212 with the `inline`); control 62). Lane 14 r182's lead re-measured: 52, and 50
// with the type byte stored before the owner copy. On the 50 form the shake block: the range bound by reference
// (`real const &range = *(real *)(definition + 0x58);`) 102 (the divisor is then read from memory as in retail, the
// subtraction still reuses the test's load), the same reference declared inside the block for the computation only 102;
// the minimum bound by reference 111 (`movss` +0x60, `subss` +0x5c, `addss` +0x5c as in retail); both references 386,
// with the maximum too 386, the range reference and the minimum read at each use 386 (the definition then outranks
// unit_index for EBX, first difference +0x7); the computation through a second lookup of the definition 363 (1590 B:
// retail's unshared reloads through EAX, but a real lookup where retail copies EDX), with the range named for the test
// 377, test and computation both through lookups 381 (the loads are shared again); a second pointer with the same
// lookup initialiser at the top used for the computation 386 (propagated into the definition). Body unchanged.
// M3 lane 8 r268 (fast screen with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH; control 62): 0xc98a0 as
// (unit_index, type, value, direction) at its definition, declaration and both calls re-measured 56 (a 6-point lead
// under the bar, not kept); on that form the shake fraction named 58, the shake maximum named as well (all three shake
// fields named) 58, the stun block's report scale read once into a two-use local 98, the fraction and the scale 119
// (1606 B), the unit's +0x13c named once for the 0x15cbf0 test and call 56 (same code). Body unchanged.
// M3 lane 3 r344 (h2m fast with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH; control 62). Retail calls
// 0xbc190 out of line from 0xfaa60, 0xfc330, 0x10b4d0 and 0x242660 but expands it here (the owner block's +0xc4 load
// first and the +0x13c load ahead of the branch follow from that); our 0xbc190 sits in an /Ob1 file. A `__forceinline`
// declaration of 0xbc190 in this file with the owner through function_bc190(unit_index, &owner) 474 (1550 B: it stays a
// call, with or without the 0xc98a0 order; 0xfaa60 1146, 0xfc330 29 and 0x10b4d0/0x242660 MATCH unchanged); the plain
// declaration the same 474. The shake block read through a `real const *` to the definition's +0x58 (range, minimum,
// maximum by index) 383 (1614 B), with the 0xc98a0 order 383; the range named and the minimum and maximum through a
// `real const *` to +0x5c 116 (minimum read twice as in retail; register-masked aligned 21 against 26), with the
// 0xc98a0 order 110 (masked 19 against 24). 0xc98a0 as (unit_index, type, value, direction) re-measured 56. Body unchanged.
// M3 lane 7 r264 (h2m fast with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH; control 62). Re-measured: the
// 0xc98a0 order 56; the shake fields read at each use 383, with that order 383; lane 14 r182's lead (`inline` on
// 0xbc190's definition, its call for the owner, the 0xc98a0 order, +0x13c named, the type byte first) 50. New: that lead
// with the shake fields read at each use as retail reads them 386 at retail's 1602 B (first +0x7); the computation through
// a `real const *` to the definition's +0x58 declared in the in-range block 383 (1610 B), with the range named for the
// test 383 (1614 B), with the 0xc98a0 order 383. The allocator leaves the definition uncoloured on this body because it
// ranks below unit_index (12, EBX); reading the shake fields at each use lifts it to 21 and it takes EBX. On the lead the
// expanded 0xbc190 drops two unit_index references and unit_index is split before it can take EBX; the lead's tail
// differs only by a one-step scratch rotation that follows retail's `mov eax, edx` in the shake block.
// A forced-ranking search on the lead with the field reads: best 366 over 40 decisions; over the definition and index candidates alone
// the search's best 126 (the grenade block's damage index in EDI). Body unchanged.
// M3 lane 7 r268 (h2m fast with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60 and 0xbc190, all MATCH; control 62). The
// 0xc98a0 order re-measured 56, lane 14 r182's lead 50. Retail's computation reads every field again with no reuse of the
// test's range load, the divisor and the minimum loaded twice, so something between the steps kills the loads; stores
// through an out pointer do that here. Forms: on the 56 form the shake built in four steps on a named local, each field
// read at each use, 383 (1614 B); a new inline helper storing each step through an out pointer (the divisor and the
// minimum are then re-read as in retail) 383; on the 50 lead that helper 386; the whole shake block (test, scale and
// call) in a new inline helper taking (unit_index, report, definition) 50 (same code); that helper with every field
// read at each use 386. Each re-read form lifts the definition into EBX (priority 21 over unit_index's 12). Body
// unchanged.
// M3 lane 5 r292 (fast with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH; control 62, aligned 46, masked
// 18). Reading: with every shake field read at each use our block re-reads the divisor and the minimum as retail does,
// but reuses the test's range load across the branch and keeps the definition in EBX; retail reloads it in EDX for the
// test, copies it to EAX and loads the range again, so the test's load and the computation's are not one value there.
// Forms: the fields read at each use 383 (1610 B, first +0x7); the computation in a function of an /O2 math file of its
// own (diagnostic: expanded by the link like a local inline, its parameter propagated into the definition), fields at
// each use with the range named for the test 383 (1614 B), with the test read at each use too 383, with the range and
// minimum named in it 63 (1602 B, first +0xc6); the same function in this machine's /Ob1 file stays a call (147 at
// 1578 B, the definition passed in EAX through `mov eax, ecx`). The owner fields read through `unit` in place of the
// three lookups 409 (1582 B, first +0xf). Body unchanged.
// M3 lane 11 r213 (fast screen with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60, 0xbc190, 0x10b4d0 and 0x242660
// MATCH; control 62). Re-measured: the 0xc98a0 order 56, with +0x13c named 56, lane 14 r182's lead 50. On that lead with
// the shake fields read at each use (386) the allocator ranks the definition 20 against unit_index's 11 (the computation
// block alone adds 60), so the definition takes EBX; with the fields named (50) the definition stays uncoloured and its
// piece over the shake and stun blocks takes ECX, where retail reloads it into EDX and computes through a copy in EAX
// (`mov eax, edx`), whose reads do not count for the definition. A forced-ranking search over 21 decisions on the 386
// form found nothing below it. Diagnostic only, reverted at once: the definition as a volatile local 239 with the fields
// at each use, 229 without (each read reloads the pointer). On the 56 form: the computation through `((real const
// *)definition)[0x16]` and its neighbours (a lexically different pointer expression) 385; the reverse (the test through
// the index form) 385; the range test folded into the block's condition with the fields at each use 385; the test as
// `report->distance < range` 56 (same code); the index-form computation on the object-first, type-first order 386. Body
// unchanged.
// M3 lane 12 r237 (H2M_FAST with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH in every form; control 62).
// Re-measured: the 0xc98a0 order 56; with the owner stored object first and the type byte first 50 (no 0xbc190 change).
// Reading: on that 50 form the definition is uncoloured and only a late piece over the shake and stun blocks takes ECX
// (one reload shared by the test and the computation); with the fields read at each use the computation block alone
// adds 60 to the definition's priority (21 against unit_index's 12), so it takes EBX. Retail reads the computation
// through `mov eax, edx`, a second pointer that our build always forwards into the definition, and every block after
// it is one step of the scratch rotation behind retail (that extra pick). A forced-ranking search over the reload and
// pick decisions of the 50 form (16 decisions) found nothing below it. On the 50 form: report->distance named for the
// test and the computation 117 (1606 B); 0x15cbf0's +0x13c argument in a named local for its test and call 50 (the
// load moves ahead of the branch as in retail, first difference +0x478, aligned 50 -> 45; match-only lead); the shake
// built in two statements on one local 52; the minimum and maximum through a `real const *` to +0x5c 104; the stun
// block's globals pointer declared at its first use 67. Body unchanged.
// M3 lane 4 r317 (H2M_FAST with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH; control 62, aligned 29).
// Allocator reading with the shake fields read at each use: the definition's whole-body web sums +150 over eleven
// referenced blocks less 129 over 51 live blocks (21), and the computation block alone gives +60 (five reads, six
// candidates referenced there); retail's reads go through a copy in EAX whose references the definition never gets.
// Forms: the 0x1147e0 test on the hard flag local 212 (1606 B); the definition pointer to const 62 (same code); the
// stun amount assigned in the test's condition and used for the add 62 (same code); the stun amount as a named local
// under a nested player test, its test and the add reading it 62 (same code: the add still loads the report scale
// first); all three shake fields named 64 (aligned 27). Body unchanged.
// M3 lane 2 r209 (fast screen with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60 and 0xbc190, all MATCH each run; control
// 62). Correction to the readings above: retail's `mov eax, edx` needs no second pointer. Matched 0x256150 has the same
// shape from one pointer parameter that is tested in a block and used again in the arm (`mov ecx, [home]`, the compare
// through ECX, the branch, `mov edx, ecx`, the store through EDX), and it still matches with that one parameter named
// at every access (checked this round and restored). There the pointer is uncoloured and cut into pieces; the arm's
// piece takes the next scratch register and is set from the neighbouring piece by a copy in place of a reload. Retail
// here reads the same way: the `jbe` goes past the reload at 0xca587, so one piece in EDX runs from the range test
// into the stun block, the computation block has a piece of its own in EAX (the next scratch after EDX), and EAX is
// then free for the unit index argument, whose load follows the last field read. Priorities with the shake fields read
// at each use: the definition 21 against unit_index's 12, the computation block alone +60 (five reads at cost 2 times
// the six items referenced there: the call's three register arguments, unit_index, the NONE constant and the
// definition; unit_index's own reference there counts 0), so the definition takes EBX. A forced-ranking search on that
// form found nothing below it over 14 decisions, and two narrower ones over the definition's and unit_index's
// decisions did not finish. Forms: the fields read at each use 383 (1610 B); with the expression passed straight to
// 0x1c9e10 383; with the fraction named 383 (1614 B); with the range test folded into the block's condition 383; with
// the direction pointer named once for its four calls 377 (1606 B); that named pointer alone 82. Diagnostic: the fields
// at each use with the damage type word named once at the top 377 (1598 B); the definition is then uncoloured as in
// retail, but this build keeps one piece in ECX over the test and the computation (no copy), reuses the test's range
// value after the branch where retail loads it again, and loads the unit index argument into EAX between the float
// steps, so EAX is not free for a piece there. Lead: a form that leaves the definition uncoloured with the fields read
// at each use and the argument load after the float steps. Body unchanged.
// M3 lane GA r106 (13 fast trials with 21 matched peers MATCH, 0 target caveats; control 62 at 1602/1602 B, +0xc6,
// fr=0xb8, al=141, mk=23): 0xc98a0 reordered `(unit_index, type, value, direction)` 56 (al=136, mk=21, 0xc98a0/0xc42e0
// MATCH, under bar); typed `s_damage_effect_tag` struct with `real_bounds ai_stun_bounds` keeping range/minimum 62
// (same code), all shake fields read from struct 383 (1610 B), range only 116 (1602 B, mk=15), range + `real_bounds
// const *` 116 (mk=15); `real_bounds` value copy in shake 208 (1618 B, fr=0xb4; + 0xc98a0/stun 202); commuted
// `(hi - minimum) * fraction + minimum` 64 (al=138, mk=21); `distance < *(real *)(definition + 0x58)` without locals
// 383; minimum-first sum with range only 116 (mk=15); 0xc98a0 + `real_bounds` stun_times 180 (1622 B, fr=0xbc);
// `TEST_FIELD_BIT` on report->flags bits 75 (1606 B); nested stun local 62 (same code). Reading of 0x1c9e10 setup
// (0xca56a-0xca574): retail sets `shake` (XMM0), `unit_index` (EAX) after the float math, then `&report->direction`
// (EDI), pointing to callee parameter order `(direction, unit_index, shake)` (0x1c9e10 is another lane's file, not
// edited). Body unchanged.
// M3 lane 3 r370 (fast screen with 0xc98a0, 0xc42e0, 0xca700 and 0x15cbf0, all MATCH each run; control 62). Forms on
// main's body: the shake's fraction named 64; the shake passed straight to 0x1c9e10 62 (same code); the range test
// written `report->distance < range` 62 (same code); the range read ahead of the actor and flag guard 129; the report
// flags word read once at the top for the hard flag and the 0x1147e0 test 454 (1650 B). Body unchanged.
// M3 lane 8 r299 (H2M_FAST with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0x1c9e10 and 0x1e28b0, all MATCH each run; control
// 62, aligned 61). 0x1c9e10 is now this machine's, so its parameters were tried in the order retail's setup implies
// (direction, unit index, shake: retail sets XMM0, then EAX, then EDI): 62 (the same code: the setup order here follows
// the float steps, not the declaration); with the shake fields read at each use 383 (1610 B); with 0xc98a0's
// (unit_index, type, value, direction) order as well 56 (that order's own 56), plus the fields at each use 383, plus a
// distance local for the test and the subtraction 123 (1606 B). Allocator reading of the fields-at-each-use form: the
// definition ranks 21 against the unit index's 12 (its pieces 11 and 7), and the computation block alone gives it +60
// (five reads at cost 2 times six candidates referenced there); without that block it would rank -39 and stay
// uncoloured as in retail. Body unchanged.
// M3 lane 4 r326 (H2M_FAST with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, plus 0x1c9e10 when its order
// changed, all MATCH each run; control 62, aligned 59, masked 26). The lead rebuilt: 0xc98a0 as (unit_index, type,
// value, direction) 56; with the owner object first and the type byte first 50 (+0x2fb); with the +0x13c two-use local
// 50 (+0x478, aligned 45, masked 16). On it the definition's piece over the shake block (priority 54, free ECX/EDX/EDI,
// no scores) takes ECX where retail's takes EDX; with the shake fields read at each use the definition ranks 20 over
// unit_index's 11 and takes EBX. A forced-ranking search over 10 decisions on the 50 lead found nothing below 50.
// Forms: 0x1c9e10 as (direction, unit_index, shake) with the shake passed straight to the call, on main 62 and on the
// lead 50 (the same code each); range, minimum and maximum named ahead of the range test 124 (1598 B); minimum and
// maximum named inside the in-range block 124 (1598 B); the stun rate (+0x34) named for its test and its product, on
// main 62 (masked 28), on the lead 48 (masked 20). Body unchanged.
// M3 lane 16 r262 (fast screen with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60 and 0x1c9e10, all MATCH each run;
// control 62). Forms: the damage record's type byte stored ahead of the owner copy 60 (retail stores it between the
// owner's second and third dwords; that pair of rows then agrees); the unit's +0x13c named for the 0x15cbf0 test and
// call 62 (re-measured, same code); the owner in 0xbc190's own order (object, player, team) with the type byte first 56
// (first difference +0x2e2: the grenade block is then retail's row for row); that with 0xc98a0 as (unit_index, type,
// value, direction) 50 (+0x2fb). Statement orders and a parameter order picked by score: leads only. The definition
// pointer to const 62 (same code); the final 0xcaa60 test reading the report's hard bit again 89 (1598 B). Body
// unchanged.
// M3 lane 15 r220 (H2M_FAST with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH each run; control 62). In
// the register assignment on main, from the 0xc98a0 call setup (+0x2e1) on, retail's ECX/EDX are ours EDX/ECX; with 0xc98a0
// as (unit_index, type, value, direction) (56, re-measured) the swap starts only at the shake test (+0x487), so the
// shake block alone sets the tail's rotation. Forms: `__assume(range > 0.0f)` at the top of the in-range block (a
// stripped-check form) 66; the fields read at each use with that assume 383 (1614 B); the stun add
// spelled `report->scale * rate` 62 (same code: retail multiplies the test's rate load by the scale, ours the scale
// load by the rate); on the 0xc98a0 order with the damage type word read once at the top for its three uses, the shake
// fields at each use and the assume 368 (1602 B, frame 0xbc: the definition is uncoloured but the test's range load is
// still reused after the branch, the assume separates nothing); the computation there in a one-caller inline helper
// taking the definition 377 (1598 B, the parameter is propagated). Body unchanged.
// M3 lane 13 r228 (H2M_FAST with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, all MATCH each run; control 62).
// Reading: ahead of the shake block both builds read the engine global through ECX for the mode test; retail's
// definition piece then takes EDX, the next scratch register, where ours reuses ECX. Forms: the damage type word
// (+0x12) read once into a named short for its three uses 342 (1598 B); the shake guard's mode test through the
// existing 0x138880 predicate, negated, 64; the player index fetched once into a two-use local for the test and the
// controller lookup 340 (1582 B: retail expands the getter twice); the hit test on +0x44 / +0x48 held in one named
// bool for its three uses 322 (1574 B); the entry's unit through the file's masked-index getter 62 and the three owner
// reads through it 62 (the same code each). Body unchanged.
// M3 lane GA r125 (14 fast trials with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and
// 0xc86e0, all MATCH each run; control 62 at 1602/1602 B, +0xc6). Forms on main: both 0x15cbf0 players named ahead of
// the if 62 (fixes both the hoisted +0x13c load ahead of je and the stun multiply movaps/mulss order, adding 1 nop
// ahead of the jump table because mov eax is 1 byte shorter than retail's mov ecx; masked 19); existing
// function_138860() for mode != 4 64 (same stun multiply fix, masked 21); controller ternary on unit_get_player_index,
// dropping attacker_index, long stun ticks, split shake guard, named shake span, and nested stun if all 62 (same
// code); direct shake ratio / 3-step / combined with ternary controller and no attacker_index 383 (1614 B, +0x7,
// definition takes EBX and range is still reused across jbe); stun ticks local 104 (1586 B). On the 50 lead: +
// function_138860(), ternary controller and long stun ticks 124 (1598 B, +0x247); + named shake span and no
// attacker_index 50 (+0x478, aligned 50, masked 9: first 331 insns exact and entire stun/death tail zero masked diffs,
// leaving only the 10-insn shake body and the 1-step ECX/EDX/EAX rotation after it). Body unchanged.
// M3 lane GD r66 (21 compiled untried fast trials across 2 batches with all 9 matched peers 0xc98a0, 0xc42e0, 0xca700,
// 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH and 0 caveats every run; control 62 at 1602/1602 B,
// +0xc6, fr=0xb8, al=55, mk=23; body unchanged): on clean main, `unknown44 + unknown48` in the 0x15cbf0 guard, ternary
// shield max, a seconds-to-ticks inline helper at all 4 sites, and a full shake helper with range/minimum locals all
// tie 62 (same code; `unknown44 + unknown48` + both 0x15cbf0 players named 62, al=52, mk=19); `cap > 1.0f` and `< 0.0f`
// clamps 63; single-expression `total` 142 (1598 B); a `real_bounds const *` linear interpolation helper with named
// `range` 125 (1598 B, al=51, mk=11: drops `minimum` local so `subss`/`addss` read `[+0x5c]` directly); same with
// direct `range` 383 (1614 B); by-value `real_bounds` interpolation 200 (1614 B, fr=0xb4). On the 50 lead (with both
// 0x15cbf0 players named, 50 at +0x478, al=45, mk=15): full shake helper with locals 50 (direct fields 386); direct
// `range` with named `minimum` and fraction 102 (1602 B, +0x478, al=41, mk=13: puts range in xmm0 and `divss [ecx+0x58]`
// without colouring `definition`); `real_bounds const *` interpolation helper with named `range` 137 (1594 B, mk=6;
// expression inlined into call 111, 1598 B, +0x417, al=42, mk=5); direct `range` + pointer interpolation 386; by-value
// `real_bounds` interpolation (reducing `definition` refs inside shake by 1) 190/197/206 (fr=0xb4: keeps `definition`
// uncoloured at `[esp+0x10]` with `movss xmm0, [ecx+0x58]`, yet MSVC still reuses `xmm0` across `jbe`); re-reading
// `definition` from `g_4e3b44` at the stun guard 414. Body unchanged.
// M3 lane GC r68 (20 untried compiled fast trials across 2 batches with all 9 matched peers 0xc98a0, 0xc42e0, 0xca700,
// 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH and 0 caveats every run; control 62 at 1602/1602 B,
// +0xc6, fr=0xb8; body unchanged): `0xc98a0` reordered `(unit_index, type, value, direction)` (matching both retail
// callers) with named `unit_player` or both `0x15cbf0` players 56 (-6 under keep bar, 1602 B, fixes both the 0xc98a0
// setup and the hoisted `+0x13c` load plus stun `movaps/mulss`, leaving 1 extra jump-table `nop`; both players alone
// 62); adding a two-use `stun_rate` local (`+0x34`) to either gives 54 (-8, 1602 B, NOT kept: `stun_rate` alone ties
// 62 and only removes the jump-table `nop` by reverting the stun-multiply fix; `stun_rate` + `0xc98a0` alone 56;
// `stun_rate` + both players on main 60). Testing `definition` priority with direct shake reads: `stun_rate` local +
// direct shake / pointer lerp helper / two-step out-pointer helper 392 / 392 / 385 (`+0x7`, `definition` still takes
// EBX); nested 3-level shake guards + direct shake 383 (same on 48 lead 386); naming damage type `+0x12` only for its
// bottom two uses (`0xca700` + `switch`) 145 alone, and with direct shake drops `definition` back off EBX to `[esp+0x14]`
// (`222` on main; `188` at `+0x55` on the 48 lead, same with an out-pointer helper that pre-zeroes `*out`, confirming a
// non-escaped local out-pointer still lets MSVC reuse `xmm0` across `jbe`). On the 48 lead (`50` lead + `stun_rate`):
// direct shake / direct pointer lerp 386 / 386; pointer lerp with named `range` / direct `range` + named `minimum` +
// fraction 102 / 102 (`1602 B, +0x478`). Body unchanged.
// M3 lane GD r74 (21 compiled fast trials, 20 untried + 50-lead control, with all 9 matched peers 0xc98a0, 0xc42e0,
// 0xca700, 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH and 0 caveats every run; control 62 at
// 1602/1602 B, +0xc6, fr=0xb8, al=141, mk=23; body unchanged): on clean main, `0xc98a0` reordered `(unit_index, type,
// value, direction)` combined with existing `function_138860()` or `!function_138880()` 58 each (`1602 B, mk=19`, +
// both `0x15cbf0` players named 130 at `1598 B, mk=17`), with `s_tag_array` grenade/stun-globals reads or a two-site
// file-local inline tag getter 56 each (`1602 B, mk=21`, -6 under bar; `s_tag_array` alone ties 62); direct shake
// through an inline const member function (computation only or test+call), commuted direct `(max - min) * fraction`,
// direct `span` computed first, and a 12-byte shake struct const reference all propagate into `definition`, promote it
// to `EBX`, and reuse `xmm0` across `jbe` at 383 (`1610`/`1614 B, +0x7`); named `range` with a `real_bounds const &`
// 116 (`1602 B, mk=15`). On the held 50 lead (`50` at `1602 B, +0x478, mk=15`): inline const member function, commuted
// direct shake, direct `span` first, direct `range` with `real const &minimum`, and 12-byte shake struct const
// reference all give 386 (`1602 B, +0x7`); named `range` with `real_bounds const &` 111 (`1598 B, +0x417, mk=5`);
// `!function_138880()` 124 (`1598 B, +0x247`); direct `range` with named `minimum` 102 (`1602 B, +0x478, mk=10`). Body
// unchanged at 62.
// M3 lane 2 r230 (H2M_FAST with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0
// MATCH each run; control 62 at 1602/1602 B, +0xc6, al=59, mk=26). Lead rebuilt (match-only: 0xc98a0 as (unit_index,
// type, value, direction) at its definition, declaration and both calls 56; + the owner stored object first and the
// type byte first 50 at +0x2fb; + the unit's +0x13c named once for the 0x15cbf0 test and call 50 at +0x478, al=45,
// mk=16). On that lead: the shake fields read at each use with the damage type word named once at the top 411 (1598 B,
// fr=0xbc: the type gets a frame cell, the test's range load is reused after the branch); the range named for the test
// only and re-read in the computation with the minimum named 102 (al=41, mk=13); that with the test written `distance
// < range` 102 (same code); the range named with the maximum and minimum read at each use 111 (1598 B, +0x417, al=42,
// mk=9: every row but the shake block's own agrees once registers are masked; ours computes the maximum minus the
// minimum first and divides by the test's range value held in XMM2, where retail copies the definition to EAX and
// reads the range again, so its fraction comes first); that expression passed straight to 0x1c9e10 111 (same code).
// Body unchanged.
// M3 lane 11 r241 (fast screen; control 62). Reading: retail's stun block reuses the rate it loaded for its test, so
// loads are shared across blocks there; the shake's computation alone reads through a copy (`mov eax, edx`) that the
// compiler did not fold into the definition. Forms: the computation through a second block-local pointer copied from
// the definition 383 (1614 B: the copy is folded, the computation block gives the definition +60 and it ranks 21 for
// EBX); the three shake fields through a `real const *` to +0x58, indexed, 383 (1610 B, folded as well); 0xc98a0 as
// (unit_index, type, value, direction) everywhere 56 (re-measured), with a two-use stun rate local 56; that order with
// both 0x15cbf0 players named ahead of the test 56 (the +0x13c hoist and the stun multiply become retail's, a nop
// appears ahead of the jump table); that with the shake fields read at each use 385. Body unchanged.
// M3 lane GD r83 (16 untried compiled clean fast trials with all 9 peers 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0,
// 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH every run; control 62 at 1602/1602 B, +0xc6, fr=0xb8,
// al=141, mk=23; body unchanged): on main (62), commuted `1.5f * field_2_3` with `0.0f <` damage tests, dropping the
// `flags` local in the `0x1147e0` block, `switch (report->unknown00 & 0x3f)` (`0x1d..0x26`), minimum-first shake sum,
// ternary `add`/`cap` stun clamps, and commuted stun `unit_round` multiplies with 3-level nested shake guards all tie
// 62 (`1602 B`, identical code); chained `damage.origin = damage.position = center` with nested grenade `state == 1`
// / `g_4f55dc[1]` 68 (`1602 B`); named `range` + `maximum` with `minimum` read directly twice 125 (`1598 B, al=137,
// mk=11`: keeps `definition` uncoloured and matches retail's `subss`/`addss [reg+0x5c]` and stun multiply, 4 B short
// from reusing `range`); `hard = (report->flags & 1) != 0` 139 (`1598 B`); `short controller` 321 (`1606 B`). On the
// retail-backed `0xc98a0` `(unit_index, type, value, direction)` parameter order (56): dropping the `flags` local,
// ternary stun clamps, and `switch (0x1d..0x26)` all tie 56 (`1602 B, al=136, mk=21`, -6 under bar); re-reading
// `*(real *)(definition + 0x58)` at the divisor while keeping `range`/`minimum` 110 (`1602 B, al=131, mk=17`); named
// `range` + `maximum` with direct `minimum` 119 (`1598 B, al=132, mk=9`); `short controller` 323 (`1606 B`). Body
// unchanged at 62.
// M3 lane GA r146 (20 untried compiled fast trials across 2 batches checking all 9 matched peers 0xc98a0, 0xc42e0,
// 0xca700, 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH every run, 0 caveats; control 62 at
// 1602/1602 B, +0xc6, fr=0xb8, al=62, mk=16; body unchanged): on clean main, a local pointer to `g_510c54` in the stun
// block 62 (same code; 56 with `0xc98a0` reordered `(unit_index, type, value, direction)`, and 56 with `unit->unknown13c`
// named once for `0x15cbf0` as well, `mk=13`); inlining `unit_get_player_index(unit_index)` directly into `0x153d10`'s
// lookup 62 (same code); `((unit->flags_10a >> 2) & 1)` 151 (`1598 B`); `MIN`/ternary `unit->unknown2e4`/`unknown2e8`
// clamps 94 (`1590 B`); top-level `g_4e034c` pointer shared by grenade and stun 425 (`1614 B, fr=0xbc`; 407 on the 50
// lead with direct shake); casting `definition` to a local offset-0 struct pointer inside the shake arm (with direct
// range test or named `range`) 383 each (`1614 B, +0x7`; 386 each on the 50 lead, still folded into `definition` and
// taking `EBX`); named `range` for the test and subtraction with direct divisor/min/max (4 reads in the shake body) 119
// (`1598 B`) with `0xc98a0` reordered. On the held 50 lead (`50` at `1602 B, +0x478, mk=13` with the stun `g_510c54`
// pointer): an inner `*(real *)(definition + 0x58) > 0.0f` guard 390 (`1606 B, +0x7`); named `ratio` and `span` with 5
// direct reads 386 (`1602 B, +0x7`), with 4 reads (`range` in test/sub) 138 (`1594 B`); `1.0f - distance / range` with
// named locals 115 (`1610 B`) and with 4 direct reads 59 (`1610 B, al=51, mk=12`); and 4-read named `range` in test/sub
// with direct divisor/min/max 111 (`1598 B, +0x417`), confirming that 4 reads keep `definition` uncoloured at `[esp+0x10]`
// and match all 8 shake math instructions verbatim while MSVC still keeps one `ECX` piece and reuses `xmm0` across `jbe`
// (missing only retail's `mov eax, edx` + `movss xmm0, [eax + 0x58]`). Body unchanged at 62.
// F613. Through s_tag_instance::bytes at each use, direct shake fields 398 (1638 B). Nine rows match
// from the second range load through the direction setup, but EAX serves both sides of jbe
// and the tag pointer reloads across calls. With interpolate_real 402, with range and minimum 394.
// On the original base, interpolate_real with range 62, direct fields 146. Typed response at 0xc9e70's
// +0x10 base with range and minimum 341, direct fields 378. game_seconds_to_ticks_round 62,
// function_184443 for the cap 63. Implicit short argument to 0xc98a0 and unsigned category 62 each.
// Tag-first 0x176780 alone, with s_effect_owner aggregate or field assignments all 62. bit_vector_set
// for bit 27 and bit_vector_test for call arguments 62 each, also testing the guards 420.
// Source kind and modifier split as at 0x15ce70 163. Owner load order and shake base still differ.
// M3 lane GB r152 (33 untried compiled real fast trials across 3 batches + 3 diagnostics with all 9 matched peers
// 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH and 0 caveats every run;
// control 62 at 1602/1602 B, +0xc6, fr=0xb8, al=55, mk=23; body unchanged): on clean main, dropping the grenade
// damage-tag local, existing function_2ac270_get(1), a single byte local for report->unknown00 in the switch, total
// built with += before hard, c_type_47f957 default-constructed material_index, ternary controller with the bit-3 flag
// evaluated ahead of the test, a typed stun-globals view with real_bounds, and flipped unit->unknown2e4 < cap all tie
// 62 (1602 B, identical code); a file-local inline dealt-damage predicate at all three sites 64 (1602 B); a two-use
// unit->unknown2e4 local 85 (1594 B); a unit->unknown2e8 local 104 (1586 B); total as unknown48 + unknown44 before
// hard 142 (1598 B, +0x2a); TEST_FIELD_BIT((unit->flags_10a >> 2) & 1) 151 (1598 B); a file-local real_bounds
// interpolation method with named range 116 (1602 B, mk=15); a file-local inline helper taking distance, direct range
// by value and real_bounds const * 114 (1602 B, mk=14, definition uncoloured, comiss xmm0 exact); !function_138880() or
// function_138860() with direct shake fields 383 each (1614 B, +0x7); range declared inside the range-test branch with
// minimum named 61 (1602 B, al=54, NOT kept: -1 under bar and branch-moved mixed reload; 55 at al=49, mk=21 on the
// 0xc98a0 retail order, -7 under bar). On the held 50 lead (50 at 1602 B, +0x478, al=45, mk=15; combined with the
// 62-tying forms 50, with direct shake 386, or 56 on clean 0xc98a0 order + victim player local): range declared inside
// the range-test branch with minimum named 49 (1602 B, +0x478, al=44, mk=15, matches comiss xmm0, held as a patch);
// same with direct minimum/maximum (4 body reads) or the range-by-value/bounds-pointer helper 109 each (1598 B, +0x417,
// al=43, mk=4, uncoloured); same with direct divisor as well (5 body reads) 386; interpolate_real with direct range
// 102 (1602 B, +0x478, al=39, mk=10); real_bounds method with named range, range in test and divisor with direct
// numerator/min/max (4 body reads), or named range and span with direct minimum 111 each (1598 B, +0x417, mk=5);
// by-value real_bounds local with direct range 197 (1618 B, fr=0xb4); a split-argument shake helper 390 (1606 B); a
// file-local inline range predicate with direct shake 386. Diagnostics (not kept): a 4-byte float wrapper with
// operator> on +0x58 383 (folded), a conditional pointer inside the shake arm 386 (folded), and #pragma optimize("p",
// on) with direct shake 341 (1606 B, still colours definition to EBX and reuses xmm0 across jbe). Body unchanged at 62.
// AC759. The +0xc4/+0xc8 loads and the direction setup at 0xc98a0 still differ. Event code as byte, typed item
// with both tag links, event_player_get for the controller and planar/point direction members 62 each. Report tag
// saved for both calls 422, total at the player threshold 259, source player through history 250, hard bit read
// at each use 346, both hit components saved 430. Source byte through the switch 190, scale through stun 391,
// owner object from the shield test 284. Signed category from shield through actor 336, with direct shake fields
// 349 (divisor and both minimum reads from memory, still no range reload after jbe). Whole flag record with
// bitfields 64, multiplayer_mode_23d970 at the stun guard 62. Body unchanged.
// M3 lane GC r91 (42 compiled untried real fast trials across 4 batches + 1 compiler-setting diagnostic, with all 9
// matched peers 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH and 0
// caveats every run; control 62 at 1602/1602 B, +0xc6, fr=0xb8, al=141, mk=23; body unchanged): on clean main, separate
// controller initialized to NONE with its own if, file-local inline campaign-flag/globals/tag-block getters, file-local
// inline max/pin helpers for shield and stun, bitfield views on the four shifted-bit call arguments, void const *
// definition cast at each use, and an early return when not hard all tie 62 (1602 B, identical code); an actor-block
// if-chain in place of the switch 186 (1586 B); a 12-byte shake struct passed by value inside the range test 183 (1634
// B, fr=0xb8, definition uncoloured). With 5-read direct shake on clean main: separate controller-NONE if, file-local
// inline globals/tag-block getters, named remaining numerator, nested 3-level stun ifs, file-local inline max/pin
// helpers, and bitfield views on the four shifted-bit call arguments all give 383 (1610 B); a file-local bool/out-float
// shake helper 383 (1614 B); a bool local for the actor test 383 (1614 B); nested 0x15cbf0 and 0x1147e0 ifs 385 (1602
// B); distance named ahead of the shake guard 387 (1602 B); actor if-chain 391 (1584 B); grenade if/else without ternary
// and nested campaign guard 426 (1606 B). On the held 50 lead: damage scale stored ahead of the byte and owner 53 (1602
// B, +0x14b; with 5-read direct shake 384); 4-read branch-scoped range combined with both 0x15cbf0 players and a local
// g_510c54 pointer, or with a single 4-condition shake if, tie 109 each (1598 B, +0x417, mk=4), and split into two
// statements 136 (1594 B, mk=6); 5-read direct shake with UNIT_GET(unit_index) on flags_134 360 (1606 B), with all three
// tag definitions typed, min-first shake sum, commuted min-first sum, 3-step compound shake, file-local void tag-member
// shake helpers (with or without the range test), const-reference report helper, void const * definition, or plain
// inline seconds-to-ticks all 386 (1602 B, +0x7), with distance named inside the guard, bool/out-float helper, or the
// combined shape bundle 390 each (1606 B), and with a file-local inline stun helper 575 (1330 B, left out of line). Two
// structural splits isolated: (1) a 12-byte shake struct copied by value (inline helper or local copy) inside the range
// test gives 172 (1634 B, +0x55, definition uncoloured via lea eax, [edx + 0x58]) and drops definition's late piece
// below g_510c54 so the entire stun and 0xcaa60 tail rotates into retail's exact EDX/ECX/EAX registers; (2) re-reading
// definition from g_4e3b44 for the stun block with 5-read direct shake gives 414 (1626 B, mk=12, definition uncoloured)
// and puts the shake computation in EAX, matching all 9 instructions from subss through call 0x1c9e10 verbatim.
// Diagnostic (not kept): #pragma optimize("w", on) on the 50 lead with 5-read direct shake 386 (1602 B, still EBX). Body
// unchanged at 62.
// AC768. The two owner loads still trade places. Copying the index pair from the unit 139,
// team first 62 (first difference +0xd7), aggregate owner 380, two event copies 62. Selecting the actor index 62,
// guarding the response before the category 188, tag as switch default 187, full byte override 181
// (EDX through stun but 12 bytes short), full byte with tag default 173, high bits first 97.
// Direct shake reads with the early guard or either tag default 398/177/173. A response record at +0x30
// for stun, delay and stun, shake and stun or all settings gave 62 each, with direct reads 383 each.
// Separate high bits 145, byte range 162, conditional category in the case 89. An override flag from the masked
// or full byte switch 210/173. Direct reads with full byte override 392, with either flag 189/173.
// M3 lane GD r101 (18 untried compiled real fast trials across 2 batches + 1 compiler-setting diagnostic, with 0xc98a0,
// 0xc42e0, 0xca700, 0x15cbf0, 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 all MATCH and 0 caveats every run;
// control 62 at 1602/1602 B, +0xc6, fr=0xb8, al=59, mk=26; body unchanged): on main, typing `s_type_1e6529::unknown84`
// as `byte`, naming `owner_player` for `0x15cbf0` alone, and nesting the stun guard (`unit->unknown13c != NONE`) all
// tie 62 (same code; nested stun guard also ties 50 on the held 50 lead); naming both `ratio` and `span` or naming the
// `range - report->distance` numerator alone both fix stun's `movaps/mulss` multiply (`al=58, mk=24`) at 64 (1602 B,
// jump-table padding shift); a 32-bit flag wrapper member on `s_damage_report::flags` 241 (`1594 B, +0x7`). On the
// retail-backed `0xc98a0` `(unit_index, type, value, direction)` order: file-local inline clamp helpers on stun
// `add`/`cap` 119 (`1606 B`), and `ratio`/`span` with `victim_player` 130 (`1598 B, mk=20`). On the held 50 lead with
// 5-read direct shake: negative indexing from `+0x5c` (`bounds[-1]`..`bounds[1]`), a block-local `definition + 0x58`
// byte pointer, two distinct offset-0 struct views for test vs computation, a `+0x5c`-first accumulated shake with a
// local direction pointer, and a `report->distance` const reference with a local unit index all fold back into
// `definition`, promote it to EBX and reuse `xmm0` across `jbe` at 386 (`1602 B, +0x7`); negative indexing from `+0x60`
// gives 391 (`1606 B, +0x7`, re-associates division ahead of subtraction so `+0x58` reloads only after `xmm0` is
// overwritten); two separate plain-inline test/eval methods on a `+0x58` sub-struct 393 (`1598 B, +0x7`, still EBX);
// keeping `range` named with negative `+0x5c` divisor or a `+0x5c` sub-struct interpolation method keeps `definition`
// uncoloured at 112 (`mk=12`) and 111 (`mk=9`, `1598 B, +0x417`). Diagnostic (not kept): `#pragma optimize("a", on)`
// on the 50 lead with 5-read direct shake 386 (`1602 B, +0x7`, still EBX and `xmm0` reuse). Body unchanged at 62.
// AC781. Object before player and event byte before owner, with the planar direction at function_c98a0,
// named reaction and low word, or both 56 each. One direction for the later calls 57. The 56s first differ at
// +0x2e2 with ECX taking the word instead of EDX. NOT kept: order and bindings, short of a match.
// Scalar SSE comparison with range and minimum named, range only or direct fields 444/447/449.
// Scalar fraction 436, full interpolation 435, comparison and interpolation 436. All align the frame.
// Stun products through planar_scale 125, compound products 139, real_bounds 138, clamp before cap 114.
// Fixed-size copies of range and minimum 152, range and bounds 212. Copying the test input only 377
// reads the radius three times but puts the definition in EBX. Copying range and bounds after the test 230.
// M3 lane GB r168 (9 compiled untried fast trials with all 9 matched peers 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0,
// 0xcaa60, 0x1c9e10, 0x1e28b0, 0xd0e60 and 0xc86e0 MATCH every run, 0 caveats; control 62 at 1602/1602 B, +0xc6,
// fr=0xb8, al=141, mk=23; body unchanged): on main, a single typed damage-effect struct covering all offsets (`+0x12`
// through `+0x60`, keeping `range`/`minimum`) ties 62 (`1602 B`, identical code); caching `UNIT_GET(unit_index)` once
// for the grenade owner stores 139 (`1598 B`); re-reading `definition` from `g_4e3b44` inside the shake body 377
// (`1594 B, +0x7`; 376 on the held 50 lead — keeps `definition` uncoloured in `EDX` across shake and stun and matches
// all 10 instructions from `movss xmm0, [eax + 0x58]` through `call 0x1c9e10` plus stun's `movaps/mulss` verbatim,
// proving only the unmerged `mov eax, edx` pointer split separates shake and stun from retail). On retail-backed
// `0xc98a0` `(unit_index, type, value, direction)`: ternary shield/add/cap clamps tie 56 (`1602 B`, -6 under bar). On
// the held 50 lead: `*(real *)(definition + 0x34) > 0.0f` first in the stun guard ties 50 (`1602 B, +0x478`), `state
// == 2` first 54 (`1602 B, +0x478`); `(report->flags & 4)` first with 4-read shake 117 (`1598 B, mk=13`); file-local
// inline shake helper taking `(unit_index, report, definition)` with 5 direct reads 386 (`1602 B, +0x7`, still folds
// into `definition` and promotes it to `EBX`). Body unchanged at 62.
// M3 lane 15 r239 (fast screens with 0xc98a0, 0xc42e0, 0xca700, 0x15cbf0 and 0xcaa60, MATCH each run; control 62).
// The 50 lead rebuilt without `inline` on 0xbc190, step by step on main's body: the owner filled in 0xbc190's own field
// order (object, player, team) 58 (+0x14b, the owner block retail's); + the type byte stored before the owner copy 56
// (+0x2e2); + 0xc98a0 as (unit_index, type, value, direction) 50 (+0x2fb); + the unit's +0x13c named for the 0x15cbf0
// test and call 50 (+0x478: everything ahead of the shake block is retail's, the stun block's movaps/mulss too); + the
// shake fields read at each use 386 (+0x7). Allocator reading of that last form: the definition is spilled at first,
// but a later piece of it (15 references over the whole body) ranks 20 and takes EBX while EBX is still free, the shake
// computation block alone giving it +60; unit_index's pieces rank 7 and 1 and come after it. Retail's `mov eax, edx`
// is the join of a spilled definition's pieces (EDX for the range test, EAX for the computation), so the direct reads
// are the source shape; what is missing is why that late piece does not outrank unit_index there. Statement orders
// and a parameter order whose callee matches either way: leads only. Body unchanged at 62.
// @retail 0xca0b0
void __stdcall function_ca0b0(long unit_index, s_damage_report const *report)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = g_4e3b44[report->definition_index & 0xffff].bytes;
	bool hard = report->flags & 1;
	real total = report->unknown48;

	/* retail loads +0x48 first; a single sum expression is emitted with +0x44 first */
	total += report->unknown44;

	if (report->flags & 0x80)
	{
		unit->flags_134 |= 0x8000000;
		if (g_4e6948->state == 1 && g_4f55dc[1])
		{
			byte *globals = (byte *)g_4e034c;
			byte *grenade = *(void **)(globals + 0x100) ? *(byte **)(globals + 0x104) + 0x2c : 0;
			byte *grenade_definition = g_4e3b44[*(long *)(grenade + 0x20) & 0xffff].bytes;
			long damage_definition_index = *(long *)(grenade_definition + 0x110);
			s_damage_owner owner;

			/* retail re-reads the unit from the object table here instead of using its register */
			owner.player_index = UNIT_GET(unit_index)->unknownc4;
			owner.object_index = UNIT_GET(unit_index)->unknownc8;
			owner.team = UNIT_GET(unit_index)->unknownc2;
			if (damage_definition_index != NONE)
			{
				point3f center;
				s_type_1e6529 damage;

				/* retail sets the material before the record is initialized, which then replaces it with its default */
				damage.material_index = NONE;
				function_b9dd0(unit_index, &center);
				function_d6660(&damage, damage_definition_index);
				damage.owner = owner;
				*(byte *)&damage.unknown84 = 4;
				damage.unknown54 = 1.0f;
				object_get_root_location(unit_index, (s_location *)&damage.unknown1c);
				damage.origin = center;
				damage.position = center;
				function_d6c80(&damage, NONE);
			}
			function_176780(unit_index, (s_effect_owner const *)&owner, 0.0f, *(long *)(grenade_definition + 0x128), 0.0f, 0,
				0);
		}
	}
	if (unit_get_player_index(unit_index) != NONE)
	{
		long player_index = unit_get_player_index(unit_index);
		long controller = *(short *)((byte *)g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x28);

		if (controller != NONE)
		{
			function_153d10(controller, report->definition_index, (void *)&report->owner, (void *)&report->direction, 0,
				report->scale, report->unknown38, (report->flags >> 3) & 1);
		}
	}
	real shield = unit->unknown100 + unit->unknownfc;
	if (shield > 0.0f)
	{
		unit->unknown2c8 = *(word *)(definition + 0x12);
		unit->unknown2ca = (short)unit_round(g_510c54->field_2_3 * 1.5f);
		if (shield < unit->unknown2cc)
		{
			shield = unit->unknown2cc;
		}
		unit->unknown2cc = shield;
		if (report->owner.object_index != NONE)
		{
			unit->unknown2d0 = report->owner.object_index;
		}
	}
	if (report->unknown44 > 0.0f || report->unknown48 > 0.0f)
	{
		function_d0e60(unit_index, *(real *)(definition + 0x30), 0.0f);
	}
	if (report->unknown50 > 0)
	{
		function_c98a0((point2f const *)&report->direction, unit_index, report->unknown50, (word)report->unknown3c);
	}
	if (report->owner.player_index != NONE && unit->unknown13c != NONE &&
		report->unknown48 + report->unknown44 > 0.0001f)
	{
		function_15cbf0(report->owner.player_index, unit->unknown13c, (report->flags >> 4) & 1);
	}
	if (report->owner.player_index != NONE || report->owner.object_index != NONE)
	{
		function_ca700(unit_index, total, *(short *)(definition + 0x12), hard, report->owner.player_index,
			report->owner.team, report->owner.object_index, report->unknown00);
	}
	dword flags = report->flags;
	if (!(flags & 0x20) && (flags & 1 || report->unknown44 > 0.0f || report->unknown48 > 0.0f))
	{
		function_1147e0(unit_index, (flags >> 6) & 1, unit->unknownf8, unit->unknownf4, report->definition_index, hard);
	}
	if (report->unknown44 > 0.0f || report->unknown48 > 0.0f)
	{
		function_c86e0(unit_index, false);
	}
	long attacker_index = report->owner.object_index;
	s_unit *attacker = (s_unit *)function_badc0(attacker_index, 3);
	if (unit->actor_index != NONE || (attacker && attacker->actor_index != NONE))
	{
		short type = *(short *)(definition + 0x12);

		switch ((report->unknown00 & 0x3f) - 0x1d)
		{
		case 0:
		case 1:
		case 2:
		case 3:
		case 4:
		case 6:
		case 8:
		case 9:
			if ((report->unknown00 & 0xc0) == 0xc0)
			{
				type = 9;
			}
			break;
		}
		if (hard)
		{
			function_1c95d0(unit_index, attacker_index, type, total);
		}
		else if (!TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2))
		{
			function_1c9c80(unit_index, attacker_index, type, total, (long)&report->direction, false);
		}
	}
	if (g_4e6948->mode != 4 && unit->actor_index != NONE && report->flags & 4)
	{
		real range = *(real *)(definition + 0x58);

		if (range > report->distance)
		{
			real minimum = *(real *)(definition + 0x5c);
			real shake = (range - report->distance) / range *
				(*(real *)(definition + 0x60) - minimum) + minimum;

			function_1c9e10(unit_index, &report->direction, shake);
		}
	}
	if (unit->unknown13c != NONE && *(real *)(definition + 0x34) > 0.0f && g_4e6948->state == 2)
	{
		byte *globals = *(byte **)((byte *)g_4e034c + 0x134);
		real add = *(real *)(definition + 0x34) * report->scale;
		real cap = *(real *)(definition + 0x38) * report->scale;

		if (0.0f > add)
		{
			add = 0.0f;
		}
		if (0.0f > cap)
		{
			cap = 0.0f;
		}
		else if (cap >= 1.0f)
		{
			cap = 1.0f;
		}
		if (cap > unit->unknown2e4)
		{
			unit->unknown2e4 += add;
			if (unit->unknown2e4 > cap)
			{
				unit->unknown2e4 = cap;
			}
		}
		short ticks = (short)unit_round(g_510c54->field_2_3 * *(real *)(definition + 0x3c));
		short minimum = (short)unit_round(g_510c54->field_2_3 * *(real *)(globals + 0x84));
		short maximum = (short)unit_round(g_510c54->field_2_3 * *(real *)(globals + 0x88));
		if (unit->unknown2e8 < minimum)
		{
			unit->unknown2e8 = minimum;
		}
		unit->unknown2e8 += ticks;
		if (unit->unknown2e8 > maximum)
		{
			unit->unknown2e8 = maximum;
		}
	}
	if (hard)
	{
		function_caa60(unit_index, report->unknown40, (point3f const *)&report->direction, false,
			(report->flags >> 10) & 1);
	}
}

typedef char unit_state_size_check[sizeof(s_unit_state_c6ef0) == 0x7c ? 1 : -1];
typedef char unit_motion_offset_check[offsetof(s_unit_motion, s_type_8c87de) == 0x1c ? 1 : -1];
typedef char unit_motion_position_check[offsetof(s_unit_motion, position) == 0x4 ? 1 : -1];
typedef char unit_damage_size_check[sizeof(s_type_1e6529) == 0x88 ? 1 : -1];
typedef char unit_damage_report_check[offsetof(s_damage_report, unknown50) == 0x50 ? 1 : -1];

long function_10f5f0(long object_index);
long function_10f720(long object_index, bool first);
bool function_f42f0(long vehicle_index);
bool function_1143d0(long unit_index);
bool function_a76b0(long unit_index, long flag);
void __stdcall function_a9260(long unit_index, struct s_unit_melee_hit const *hit, long damage_index);
extern short g_47d8e0;

/* the unit's control input for a tick: its wandering direction (flag 21)
   or its facing (through its parent's node) as its desired aim and look;
   scripted controls (+0x1ec, +0x1f0); for a vehicle, its driver's
   controls and its gunner's aim and triggers when their animations allow;
   then its boost charge (+0x334, +0x338); whether anything changed */
// MATCH (was 204; 419 before round 4 of #1049). Round 5 of #1049: the gunner block's copy_controls in the
// else arm is `!leaving && !entering` evaluated again, not a copy of copy_aim (retail recomputes the
// two tests, which also put `leaving` in bl and the gunner pointer on the stack as retail), and entering is
// declared before leaving (retail zeroes entering's byte first). Earlier attempts at the allocation by
// declaration order (leaving/entering swapped, state before the gunner, copy flags first) were 204-209 while
// the copy was still there.
// @retail 0xc49b0
bool __stdcall function_c49b0(long unit_index)
{
	s_unit *unit = UNIT_GET(unit_index);
	byte *definition = UNIT_DEFINITION_GET(unit);
	bool changed = false;

	function_d0d20(unit_index);
	if (TEST_FIELD_BIT((unit->flags_134 >> 21) & 1))
	{
		function_d0080(unit_index, &unit->unknown150);
		unit->unknown15c = unit->unknown150;
		unit->unknown180 = unit->unknown150;
		unit->unknown1b0 = *g_4687a8;
		changed = true;
		unit->unknown148 = 0;
	}
	else if (TEST_FIELD_BIT((unit->flags_134 >> 1) & 1))
	{
		changed = true;
	}
	else
	{
		s_unit *object = UNIT_GET(unit_index);
		vector3f direction;

		if (object->parent_index == NONE)
		{
			direction = object->forward;
		}
		else
		{
			s_unit *parent = UNIT_GET(object->parent_index);
			transform4x3f const *node = (transform4x3f const *)((byte *)parent + *(short *)((byte *)parent + 0x116) +
				*((char *)object + 0x18) * 0x34);

			real i = object->forward.i;
			real j = object->forward.j;
			real k = object->forward.k;

			direction.i = node->up.i * k + node->left.i * j + node->forward.i * i;
			direction.j = node->up.j * k + node->left.j * j + node->forward.j * i;
			direction.k = node->up.k * k + node->left.k * j + node->forward.k * i;
		}
		unit->unknown180 = direction;
		unit->unknown15c = direction;
		unit->unknown150 = direction;
		unit->unknown1b0 = *g_4687a4;
		unit->unknown148 = 0;
	}
	if (!(TEST_FIELD_BIT((*(dword *)(definition + 0xbc) >> 11) & 1)))
	{
		bool frozen = TEST_FIELD_BIT((unit->flags_134 >> 22) & 1);

		if (unit->unknown1ec > 0)
		{
			real fire;

			unit->unknown148 |= unit->unknown1f0;
			if (unit->unknown1f0 & 0x10000)
			{
				long period = unit_round(g_510c54->field_2_3 * 0.25f);

				if (unit->unknown1ec % period == 0)
				{
					unit->unknown148 |= 0x10000;
				}
				else
				{
					unit->unknown148 &= ~0x10000;
				}
				fire = 1.0f;
			}
			else
			{
				fire = 0.0f;
			}
			*(real *)&unit->unknown1c0 = fire;
			if (--unit->unknown1ec == 0)
			{
				unit->unknown1f0 = 0;
			}
			changed = true;
		}
		if (!frozen)
		{
			long driver_index = unit->unknown248;

			if (driver_index != NONE && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2)))
			{
				s_unit *driver = UNIT_GET(driver_index);
				long state = function_10f5f0(driver_index);
				bool copy;

				if (function_0c7070(driver_index))
				{
					long phase = function_10f720(driver_index, true);

					if (driver->unknown13c != NONE && !*((byte *)g_4e8c20 + 6))
					{
						copy = phase != 2;
					}
					else
					{
						copy = phase == 1;
					}
				}
				else if (state == 0x400004a || state == 0x80000c4)
				{
					copy = function_10f720(driver_index, true) == 2;
				}
				else
				{
					copy = true;
				}
				if (copy)
				{
					unit->unknown148 |= driver->unknown148 & 0xffff;
					unit->unknown150 = driver->unknown150;
					unit->unknown1b0 = driver->unknown1b0;
				}
				changed = true;
			}
			if (unit->unknown24c != NONE && !(TEST_FIELD_BIT(((s_unit_flags_10a_view *)&unit->flags_10a)->bit2)) && function_1143d0(unit_index))
			{
				long gunner_index = unit->unknown24c;
				s_unit *gunner = UNIT_GET(gunner_index);
				long state = function_10f5f0(gunner_index);
				bool copy_aim;
				bool copy_controls;
				bool entering = false;
				bool leaving = false;

				if (function_0c7070(gunner_index))
				{
					long phase = function_10f720(gunner_index, true);

					entering = phase == 2 || phase == 0;
				}
				else if (state == 0x400004a || state == 0x80000c4)
				{
					long phase = function_10f720(gunner_index, true);

					leaving = phase == 1 || phase == 0;
				}
				if (gunner->unknown13c != NONE && !*((byte *)g_4e8c20 + 6))
				{
					copy_aim = !leaving;
					copy_controls = !leaving && !entering;
				}
				else
				{
					copy_aim = !leaving && !entering;
					copy_controls = !leaving && !entering;
				}
				if (copy_aim)
				{
					unit->unknown15c = gunner->unknown15c;
					unit->unknown180 = gunner->unknown15c;
				}
				if (copy_controls)
				{
					unit->unknown148 |= gunner->unknown148 & 0xffff0000;
					unit->unknown148 |= gunner->unknown148 & 0x20;
					unit->unknown1c0 = gunner->unknown1c0;
				}
				changed = true;
			}
			if (unit->unknown148 & 0xffff0000)
			{
				unit->unknown244 = g_510c54->game_time;
				changed = true;
			}
		}
	}
	bool boosting = (unit->type == 1 && function_f42f0(unit_index)) || unit->unknown148 & 0x800;
	if (TEST_FIELD_BIT((*(dword *)(definition + 0xbc) >> 28) & 1) && (boosting || unit->unknown334 > 0.0f))
	{
		if (unit->unknown338 == 0.0f)
		{
			real full = *(real *)(definition + 0x1d8) + *(real *)(definition + 0x1d4);
			if (boosting)
			{
				unit->unknown334 += g_510c54->rate;
				if (full > unit->unknown334)
				{
					return true;
				}
			}
			real recover;
			real cooldown;
			if (full > unit->unknown334)
			{
				if (*(real *)(definition + 0x1d4) > unit->unknown334)
				{
					recover = unit->unknown334 / *(real *)(definition + 0x1d4) * *(real *)(definition + 0x1dc);
				}
				else
				{
					recover = *(real *)(definition + 0x1dc);
				}
				cooldown = (unit->unknown334 + recover) * *(real *)(definition + 0x1e0) / (*(real *)(definition + 0x1dc) + full);
			}
			else
			{
				recover = *(real *)(definition + 0x1dc);
				cooldown = *(real *)(definition + 0x1e0);
			}
			if (function_cc380(unit_index))
			{
				cooldown = 0.0001f;
			}
			unit->unknown334 = cooldown + recover;
			unit->unknown338 = cooldown;
			return true;
		}
		unit->unknown334 -= g_510c54->rate;
		if (0.0f >= unit->unknown334)
		{
			unit->unknown334 = 0.0f;
			unit->unknown338 = 0.0f;
		}
		return true;
	}
	return changed;
}

/* the collision test result 0x1697c0 fills (unknown_1689b0.cpp's layout) */
struct s_unit_melee_collision
{
	long type;
	real t;
	point3f point;
	byte start_location[8];
	byte end_location[8];
	c_type_47f957 material_type;
	byte unknown26[2];
	vector3f normal;
	real distance;
	long instance_index;
	long unknown3c;
	long object_index;
	byte unknown44[0x4c - 0x44];
	long bsp_surface_reference[3];
	byte bsp_surface_flags[2];
	short bsp_surface_index;
};

void direction_scale(vector3f const *vector, real scale, vector3f *out); /* forced inline in src/unknown_24f590.cpp */

/* the unit's melee strike: casts a 5 by 5 fan of rays over its weapon's
   melee box along its aim, keeping the best hit (a biped first, else the
   nearest object; the first surface otherwise), picks the melee damage by
   the attack's name (or the seat's, for a seat group), damages what it
   hit (through the player code when it asks), plays the impact and
   applies the second damage to the striker */
// MiniMax D (11-20): no new form, no lower score (484): the frame is still 0x180 against retail's 0x17c; retail
// keeps the unit pointer in EBX across the calls and its two loop counters in EAX and ECX, while this build gives
// EBX to the inner counter and spills the unit to [esp+0x54], and retail holds the weapon slot's NONE in EBP where
// this build materializes it in EAX.
// MiniMax G (11-19): no new form, no lower score (484): the range field read at each ray, as retail reads it in every
// row, gives retail's 0x17c frame but measures 531 at 2205 bytes: this build then holds the weapon definition in EDI and
// the aim in ESI where retail has them the other way round, and the two products of the ray sum come out in the other
// order; the named range local stays.
// score 127 (was 132): the body is retail's 2229 bytes; the three ray rows are now written alike (up, across, aim).
// Still differs: the weapon slot and weapon are read through a second lookup of the unit where retail reads them
// through the unit pointer in EBX, the third products' operand order, and the damage direction and position stores.
// Earlier 132 (was 344): the body is retail's 2229 bytes. Still differs (at 344): retail keeps the tag table in ESI and the pool
// in EDI from entry (the pool's data pointer re-read at the weapon and parent lookups) and NONE in EBP for the slot
// compare, where this build reads the pool first into a scratch register and re-reads the pool global later; the j and
// k ray rows' product order; the point and normal copy order; the 0xcfc90 arm (inline after 0xa9260 in retail, moved
// after the next unconditional jump here) and the tail's NONE register.
// Earlier 388 (was 397): GB r37 typed s_unit_melee_collision::material_type as existing c_type_47f957 (matching
// retail's constructor store before ray.j/k, 395 alone) and used existing TEST_FIELD_BIT(UNIT_SEATS(...).flags.bit11)
// at both seat tests (matching retail's shr 0xb / test 1 at both sites, 390 alone): 397 -> 388 (-9, 2219/2229 B,
// fr=0x17c, all 124 matched file peers/caller/flippers MATCH). Earlier at 397: GB24's 314 form is not kept (declaration and statement order are kept only on a byte match): declaring
// damage_index before weapon_index and definition after read-only function_cbd50 (exact
// 2229/2229 B, fixes collision point/normal copies and removes or esi,-1 in tail), using the existing seat bitfield
// flags.bit11, initializing collision.material_type before ray, and symmetric (j*up + i*across + aim*range) ray rows
// drops 397 -> 314 (al 265 -> 164, lines 63-93, 105-119, 134-142, 148-277 verbatim). Left: prologue pool/tag-table
// registers, seat bit11 shift-test vs byte test, and inline 0xcfc90 placement after 0xa9260. Earlier (447 -> 397): the
// frame is now 0x17c as retail's, the body 2214 bytes against 2229; the prologue still differs
// (retail loads the unit index first and keeps the tag table in ESI and the pool in EDI, with NONE in EBP for the
// weapon slot's compare; this build loads the pool first and materialises NONE in EAX).
// Earlier detail: The frame is 0x180 against retail 0x17c. Unit and fan counter placement still differ.
// MiniMax E (11-16): score 484 (was 493): the material index local is typed c_type_47f957 (impacts.h, the type this file's own damage code uses), so its copies are the word moves retail's are, and the weapon index comes through the existing function_cbd50, which retail inlines here in its NONE-first form; the body is now retail's 2229 bytes. Still differs: the frame is 0x180 against retail's 0x17c, and the prologue still loads the pool global first and keeps the unit in ebx with the tag table in esi, where retail loads the tag table into esi and the pool into edi before the pushes and holds -1 in ebp for the weapon slot's compare.
// MiniMax D (11-15): 493 -> 429 (2221 bytes vs retail 2229): the material local typed c_type_47f957 (impacts.h, the
// type the file's own damage code passes), so its copies are the word moves retail's are; the range read from the
// weapon definition at each use, with no named local; TEST_FIELD_BIT at both seat-flag tests; and the aim of the
// second and third ray sums read through the unit (unit->unknown168.j/.k) while the first sum and the cross
// product read it through the aim pointer, as retail does (it loads [ebx+0x16c] and [ebx+0x170] for those two sums
// but [edi] for the first). The prologue still differs: retail loads the unit index from the stack first, keeps the
// tag table in ESI and the pool in EDI and holds -1 in EBP for the weapon slot's compare, while this build loads the
// pool global first, compares the slot against the immediate and materialises the -1 default in the merge block.
// Tried and dropped, all worse: the weapon index through the existing function_cbd50 (449) or as `= NONE; if` (449),
// the unit, weapon and parent lookups through a pool local `objects = g_4e0300` (508), the player's index as
// `long player_index = NONE; if (object) ...` (465), the else arm's seat test and flag test as one condition (429,
// the same code).
// MiniMax E (11-14): 493 -> 456 (2204 bytes vs retail 2229): the unit and the parent unit read through one pool
// local (objects = g_4e0300 with its data pointer in data, the file's matched pattern), the material local typed
// c_type_47f957 (its copies are word moves, as retail's) and the range read from the weapon definition at each use
// (the frame is 0x17c as retail's; with a range local it is 0x180). The prologue now loads the unit index from the
// stack first and keeps the pool in EDI with the unit in EBX, as retail does. Still differs: the tag table is in ECX
// and the data pointer in ESI (retail: ESI and ECX), the definition is stored before the weapon index test (retail
// stores it after), the -1 is materialised late (retail holds it in EBP and compares `cmp cx, bp`), and the
// definition and unit sit in slots 0x50/0x58 (retail: the definition alone in 0x58). Worse: the pool local at every
// lookup (543), the weapon index through the existing function_cbd50 (514) or as `= NONE; if` (473, 534), the NONE
// locals declared before the weapon index (502, 537), the pool local without the data pointer (474), the tag table
// as a local alone (487), the material class alone (487).
// MiniMax I (11-15): no new form, no lower score (493): the melee damage and the self damage are still set only when the melee table entry exists where retail reaches the weapon's defaults with none still in both, and hit_t is still not initialised where retail has no store; the accessor macros are kept as they are.
// Earlier score history (493; 504 and 507 before). the melee damage and self damage are set only when the melee table entry exists
// (retail reaches the weapon's defaults with NONE still in both), hit_t is not initialised (retail has no store
// for it), and the damage data's material_index is set to NONE before 0xd6660 (retail order). Retail's tail
// shapes (the controller as a long, the player pointer taken before the rounding) cost 7 through slot offsets
// (511) at the time; they are kept since round 6 (below), when they stopped costing.
// Still differs: register allocation (retail: EBX unit, ESI weapon definition, EDI &aim, EBP scratch, the
// unit index read from the stack each time; ours keeps the unit index in EDI and the unit in EBP), short
// locals copied as words by retail (material_index) but as dwords by ours, and the callee-saved registers
// retail pops before the player-timer tail. Tried: aim read as unit->unknown168 (548 with range inlined, 518
// otherwise), range read at each use (+30), hit_t = 0.0f (+6).
// Round 180: the impact's material test through the existing global_material_get 504 (2209 bytes, kept).
// Round 6 of #1049 (504 -> 493, 2220 bytes vs retail 2229): a statement walk found these logic differences:
// (1) the biped-preference test is `type == 0 && hit_type == 0 && hit_t > t` OR `type == 0 && hit_type != 0`
// (retail tests the type twice and the hit_t compare comes first), with hit_type taken as a signed char (movsx);
// (2) s_damage_owner has a zero short after the team that retail writes (`owner.unknown0a = 0`, as the
// damage.cpp layout has); (3) the melee hit's seat group byte is stored as a plain byte (the header types it bool,
// so a plain assignment adds a setne); (4) the rounding tail's controller is a long (movsx) and the player
// pointer is taken first (the tail's instructions now equal retail's). Not kept, to avoid raising the score:
// TEST_FIELD_BIT around the two seat-flag tests (retail loads the dword, shr 11, test 1 at both: those exact
// instructions, but the score goes 493 -> 526, 2229 bytes; only one of the two: 504/525); `long weapon_index =
// NONE; if (index != NONE) weapon_index = ...` (retail does set eax = ebp = NONE before its je; 514); position
// before origin (493, same); aim read from the unit for ray.j/.k as retail's addressing does ([ebx+0x16c] while
// i goes through edi=&aim; 533-543, with unit in ebx but j in a register and -1 no longer in ebp); aim declared
// before the weapon definition (543); an unknown26 short in the collision struct (no change).
// Still differs (register allocation, frame 0x180 vs 0x17c): retail keeps the unit in ebx, the weapon definition
// in esi, &aim in edi and -1 in ebp with both loop counters on the stack; ours spills the unit and keeps j in ebx.
// Retail also loads g_4e3b44 and g_4e0300 into esi/edi up front and compares the weapon slot with `cmp cx, bp`.
// Round 85 (m3 lane 11, fast): the self-damage controller's player index through the existing unit_get_player_index
// (test and lookup, the form that helped 0xca0b0) 523 (2218).
// Round 198 (m3 lane 4, fast; all restored): LEAD (match-only, a type and a mixed aim read): the material local
// typed c_type_47f957 (impacts.h; every retail copy of it is a word move, ours were dword moves; `.m_index` at
// its four reads) 487 (2229 B); with range read from the weapon definition at each use 478 (frame 0x17c as
// retail); + TEST_FIELD_BIT at both seat tests 473; + `long player_index = NONE; if (object) ...` 475 (retail's
// `or ecx,-1; test; je; mov` there); + height computed after the across scaling 534 (but the cross product and
// scaling then schedule exactly as retail's); + the three ray sums reading unit->unknown168 while the aim
// pointer serves 0x11d000 and the cross product 436 (2219 B, aligned 359 -> 194: EBX unit, EDI aim, ESI weapon
// definition, both counters on the stack, as retail). That set with the plain short material 447. What the 436
// form still differs in: the prologue (retail loads g_4e3b44 into ESI and g_4e0300 into EDI first and reloads
// [edi+0x44] at the weapon and seat lookups; ours keeps the data pointer in ECX), the else arm's parent index
// (ECX in retail, EDI here), and EDI/ESI swapped for the self damage index and unit index in the tail. Also: on
// 487, aim read from unit->unknown168 everywhere (cross product written out) 551; on 478, the weapon index as
// NONE then if 529; cross3f(&unit->unknown168, ...) with the unit read in the sums 540 (535 with the seat
// macro; cross3f's schedule is not retail's); range-first products in ray.j/.k 436 (same code).
// The weapon index through the existing function_cbd50 (retail inlines it here; it gives retail's NONE-first
// `or eax,-1; cmp; je; movsx; mov`): alone 514, on the 436 lead 386 (the best form found). On that 386: the unit,
// weapon and parent lookups through a pool local `objects = g_4e0300` (the file's matched pattern) 524 (the pool
// lands in EBP, not EDI); the seat test and the flags test as one condition without the goto 386 (aligned 239;
// retail still places the 0xcfc90 arm inline after 0xa9260, ours moves it to the end); the seat group byte as `byte`
// 386 (same code); the parent index assigned after its two NONE tests 389. Without the class, the aim mix and the moved
// declaration (only the 0xcbd50 call, range at each use and the seat macro) 538.
// MiniMax E (11-15), NOT kept: 456 (was 493) spelled UNIT_GET out by hand (the pool's data pointer, & 0xffff,
// * 12 + 8) instead of the existing accessor, wrapped the material index in a class, and read the range field
// three times instead of the named local. Code back to main, notes kept.
// NOT kept (coordinator review, MiniMax D 11-15): 493 -> 429 came from the named range read re-read three times
// through *(real *)(local_67e06b + 0x1b8) and aim->j/k read as unit->unknown168.j/k beside aim->i; with those
// restored and c_type_47f957 / TEST_FIELD_BIT kept it measures 523, so the whole form was reverted.
// P554: Typed unit/parent tag fields 493; existing staged cross 522; both basis
// scales through the shared helper 493; named fan-coordinate expressions 493;
// per-row collision workspace 493; object-first collision case order 493;
// successful-query-owned publication 493; positive seat admission 494. NOT kept:
// no permitted frame/material-home gain. Only the verified typed field cleanup retained.
// P576: Range at each use on the material/provider graph 531; whole-fan collision and outer hit/damage/basis scopes 484/484/490/485;
// existing ray/paired point producers 484/567; complete fan/trace names 484. NOT kept: ties or regressions;
// frame 0x180/native 0x17c and native tag/pool/counter carriers remain. Original entire body restored.
// MiniMax R (11-17): no new form, no lower score (484): the range at each use on the material and provider graph, the whole-fan collision and the outer hit, damage and basis scopes all measure 484 or worse, and this build's frame stays 0x180 against retail's 0x17c.
// MiniMax S (11-17): no new form, no lower score (484): the frame is still 0x180 against native 0x17c and the native tag, pool and counter carriers remain; the forms that moved them were reverted and the original body stands.
// Round 407: impact point/normal names 484; masked incoming unit provider 484; masked providers throughout 484;
// early weapon-admission predicate 484; seat arm first 496; range after both basis scales 474; sequential basis
// scales 457; grid ray plus shared scaled aim 486; aim address after center 484; height after across scale 496.
// NOT kept: the 474 and 457 forms retain the once-loaded range where retail reads it in each ray expression.
// Moving only the height read scores 496. Frame 0x180 and the different fan register assignment remain.
// N404: Current-slot query and its resolved-unit helper 544/484, range once per row/ray 491/481,
// ordinary cross 528, exclusive fan counters 485, separate scaled basis 572, selected object type
// read once 485, long surface type 487. NOT kept: ray-local range restores the 0x17c frame but
// gains only three and shortens the body to 2201 bytes. Native unit, tag and loop counter homes remain.
// Round 103 (m3 lane 15, fast): the range field read in each ray row with no range local (retail's [esi+0x1b8]
// in every row) 531 (2205 bytes); plus the rows reading unit->unknown168 (retail's [edi] for i, [ebx+0x16c] and
// [ebx+0x170] for j and k) 521; no aim pointer at all, the address passed to 0x11d000 and cross3f_staged 549
// (2200 bytes); the range rows with TEST_FIELD_BIT on both seat tests (retail's dword load, shr 11, test 1)
// 529; plus the player index NONE first 531; that with the rows reading unit->unknown168 466 (2219 bytes; the
// aim mix the review reverts unless it matches). In the 466 form the 0xcfc90 arm moves out of line to the end
// (retail keeps it inline after 0xa9260's jmp), which is most of what is left there. Not kept; body restored.
// outer coordinate converted at row entry 485; row and ray coordinates with independent lifetimes 485; one ray
// output workspace for a row 484; one ray output workspace for the fan 484; fixed-width row with a bottom-tested
// column count 484; fixed-height fan with a bottom-tested row count 484; selected trace type and distance
// alongside the selected index 542; one parent index for collision admission and resolution 481.
// NOT kept: one parent index gains three at the original extent and leaves the 0x180 frame. The other forms tie or regress.
// Frame 0x180 versus 0x17c, with the unit still spilled across the fan. Selected-type name 484;
// losing-collision guard 494; direct material word assignments 484; defaults before weapon lookup
// 476; read-only tags 484; conditional damage pair 519; staged fan sum 486; separate fan ordinals and
// reversed trace workspace order 484. NOT kept: the 476 form shortens to 2215 bytes with frame 0x180.
// The conditional pair recovers the 0x17c frame at 2233 bytes but increases the score.
// Live range with row, column or both fan weights 531/530/531, shared basis scalers 531,
// staged cross 531, positive hit-publication guard 531, positive boarding admission 520,
// and conditional damage values 494. NOT kept: seven forms recover the 0x17c frame at shorter
// extents and higher scores. The conditional pair shrinks the frame to 0x178.
// range reference 533; range address 533; range reference with shared scaled addition 480; aim and range
// references 533; range reference at fan entry 533; chained index defaults 483; candidate trace time shared
// by test and publication 484; collision classification by tests 486.
// NOT kept: the live range forms recover the 0x17c frame but shorten the body. The scaled-add form gains
// four at 2201 bytes, and chained defaults gain one at 2229. Retail's unit and fan counter homes remain.
// Native per-ray range with sequential basis scales 511, shared across 511, shared up 511, shared across and
// up 511, aim after center 531, factored biped preference 536, successful query around collision dispatch 531,
// basis and ordinal names 531.
// NOT kept: all recover 0x17c but shorten to 2205 bytes and raise the score. The early pool load and fan
// register allocation remain.
// M3 lane 3 r285 (h2m fast): the unit lookup through the file's `unit_at_masked_index` 484, with the weapon object's
// lookup through it too 484 (same code); no aim pointer (every aim read through `unit->unknown168`, the call taking its
// address) with the range field read in each ray row 529 (2213 B, frame 0x17c, the unit then in EBP), that with the NONE
// defaults declared ahead of the weapon index 519 (2220 B), that with both seat-flag tests through TEST_FIELD_BIT 528.
// Round 498: weapon before unit tag, explicit across normalization, live range with weapon first, explicit normalization, shared cross, trace reset at declaration, fixed unit pointer or independent scale scopes.
// Fast scores in order 479/555/532/493/531/530/531/511.
// NOT kept: Weapon lookup first gains five at 2229 bytes, below the eight-point gate. Five live-range trials recover 0x17c but shorten the body and raise the score. Explicit normalization by address enlarges the frame.
// The opening frame is 0x180. Reading the range at each product still needs the retail unit/tag/fan homes and extent.
// Ray aggregate, named coordinates, named transverse sums or named axial products:
// range snapshot 484/484/485/484, range per product 531/531/533/531.
// NOT kept: every per-product form recovers 0x17c but shortens the body by 24 bytes.
// The unit and both fan counters still need their retail homes.
// Retail reads range from the tag for each product and keeps the unit in EBX across the fan.
// Live range with up declared first 531, basis slot names 531, query output names 531, contact receiver
// names 531, selected-hit word set after the seat byte 533, collision storage first 531, object case
// first 531, and branch-produced damage scale 531. NOT kept: the frame reaches 0x17c but the body
// shortens to 2205 bytes and scores rise.
// Per-product range with row, column or both while loops 531/531/531. Axial addition in each ray coordinate with
// for loops, row while, column while or both while 533/533/533/533. Named transverse sums and axial products
// 533. NOT kept: these reach frame 0x17c but shrink to 2205 bytes and raise the score.
// Tag table captured at entry or after the unit lookup, shared pool with armed header acquisition,
// and combined entry tag table and pool: snapshot range 484/484/552/552,
// range read at each product 529/529/536/536.
// NOT kept: all repeated-range forms recover the 0x17c frame. The pool forms align through the
// first argument load (first difference +0xd) but reach 2243 bytes, and every repeated-range score rises.
// Typed weapon tag view with cached range 484, with per-product range 531. On the per-product
// form: signed int ordinals 531; named row and column weights 531; attack slot ordinal 532;
// consistent direct unit aim through the ray rows 521; shared self-damage direction negation
// 531; typed collision plane 531. NOT kept: the repeated loads recover 0x17c but shorten
// the body by at least 13 bytes and raise the score. The unit and fan homes still differ.
// Point setter, normal setter or both with the range snapshot 494/494/506; the same forms with per-
// product range 519/521/509; normal-first or byte copies with per-product range 531/531. NOT kept:
// both setters with per-product range recover 0x17c and 2229 bytes but score 509, with the pool load
// and fan registers still displaced.
// A range read per component with a row-offset vector once per row or inside the ray loop
// scored 489/532. A column-offset vector 532, both vectors with the row offset outside/inside
// 492/533, scalar row products 493, aggregate row vector 489 and a whole-ray assignment 489.
// NOT kept: the 0x17c forms shorten to 2205 bytes. Row products held across the inner
// loop grow the frame to 0x184 and the body to at least 2240 bytes.
// The range snapshot still gives a 0x180 frame and the unit still spills through the fan. With per-
// product range, the following forms recover 0x17c but shorten the function and raise the score.
// interval melee selector 535; single collision type read 527; direct fallback before self damage 520;
// single final parent handle 531; single final parent and seat 531; half-open signed fan 531; named
// trace and surface slots 531; separate clamp stores 531.
// The 0x180 frame and fan ordinal homes still differ. The existing player-index
// query inlines the second checked lookup and its fallback.
// indexed ray with cached range 485, indexed ray with per-component range 533.
// indexed transverse sum 533, indexed ray with direct unit aim 521.
// existing player-index query 447, query with indexed live range 536.
// shared across scale 532, shared up scale 532.
// shared transverse stages 533, three shared vector operations 480.
// NOT kept: live-range forms recover 0x17c but shorten the body. The other ray forms tie or regress.
// Unit tag at branch entry or each use 524/524; the same with per-product range 536/536.
// Aggregate impact record 537; aggregate with per-product range 510; BSP and damage names 447;
// query-center declaration first with live range 534. NOT kept: both deferred tag forms and the
// aggregate with live range recover frame 0x17c at 2229 bytes but raise the score. The fan register homes remain.
// The fan still needs the native unit and ordinal homes with a 0x17c frame.
// Resolved-type capture snapshot/live range 532/552, replacement from tests 521/528,
// candidate time shared on live range 534, shared type and time 532/556,
// and resolved-type replacement with the shared time 548.
// NOT kept: live-range frames recover 0x17c at shorter lengths and higher scores.
// Direct damage default after the fan 446/535, response default 520/537, both defaults
// 500/553, and shared ray setter 447/536, each with a range snapshot or per-product loads.
// NOT kept: the direct default gains one at the original frame. Late response assignment
// reaches 0x17c even with a range snapshot, but lengthens the function to 2232 and raises the score.
// Occupied-hit rejection, selected-type conditional, signed candidate type snapshot, and staged hit
// selection with the range snapshot: 496/496/525/531. With a range read at each product: 539/539/542/491.
// NOT kept: the live range recovers frame 0x17c but shortens the body and all selection forms regress.
// The unit and fan ordinal homes remain displaced.
// The frame is still 0x180 against 0x17c, and the fan carries the unit and loop ordinals in different
// homes.
// Direct tag in each selector arm cached 521, direct tag in each selector arm live 450, live hit output
// fields cached 553, live hit output fields live 562, timer player handle cached 447, timer player
// handle live 534, damage owner initializer cached 447, damage owner initializer live 534.
// NOT kept: The range-at-use forms either shorten the body or retain the displaced frame, and no form
// beats the opening score.
// Short row ordinal with cached/live range 538/514, short column 520/524. One self-damage
// origin for both consumers with cached/live range 447/534. Distinct surface and damage
// workspace names with cached/live range 447/534. NOT kept: ordinal widths enlarge the frame,
// and the other live forms reach 0x17c but shorten the body. The unit and fan spill homes still differ.
// Candidate parent captured in the vehicle branch or selected by type, cached/per-product
// range 481/537 each. Separate trace handle or publish selected type first, 447/534 each.
// NOT kept: the parent selections raise the score. Per-product range restores 0x17c
// but shortens the body and leaves the unit and fan homes displaced.
// Per-product range and one aim receiver in both paths, pointer/reference 516/516.
// Point and center names 534, basis and normal names 534, material reset before ray 533,
// fan-wide trace storage 534, normal declared before point 534, distinct controller and
// timer indices 534. NOT kept: both aim forms recover frame 0x17c at 2235 bytes but
// raise the score. Other forms reach 2203 bytes and still displace the fan homes.
// M3 lane 13 r158 (h2m fast; control 447). Reading (register trace): the aim pointer (172) is coloured before the tag
// table's value and takes ESI (retail EDI, with the table then the weapon definition in ESI); the weapon definition
// pointer ranks -75 and the inner counter -84 here, so the counter takes EBX and the unit spills, where retail's rows
// read the aim's j and k through the unit and the range from the weapon definition at each product. Forms: the NONE
// defaults declared ahead of the weapon index 502, at the top 502; with the material index object ahead of them 532 (2216 B);
// the melee entry selected ahead of the fan 551 (2259 B); the hit type as a long 518 (2224 B).
// GB r14 (fast with 0xcfc90 and 0xcf040 MATCH; control 447 at 2229 B, fr 0x180, al 344, mk 181; 22 real trials):
// dropping `aim` (`&unit->unknown168` in 0x11d000 and existing cross3f, direct unit->unknown168 in ray) + per-product
// range + existing vector3f_scale (normalize3d.h) for across/up + existing TEST_FIELD_BIT on both seat-flag tests +
// structured ifs (no goto impact): 390 (2219/2229 B, 520/522 insns, fr 0x17c, al 240, mk 100; plain check confirmed 390
// with all 128 unit_object_type.cpp peers + 0xea090/0x1697c0 intact, BUT adding `#include "normalize3d.h"` or a local
// inline scale helper to this TU triggers the known 2-point LTCG tie in matched 0x185be0 at +0x21c, confirmed even on
// HEAD + `#include "normalize3d.h"` alone; NOT kept to preserve 0 lost). Tried and not kept: drop aim + live range
// alone 532 (fr 0x17c, mk 109); + cross3f 551 (al 295); + split width/height mul-left + TEST_FIELD_BIT 546 (2203 B,
// al 278, mk 117); + unit_at_masked_index (all/4/unit+post) 546/546/539 (2203 B, al 263); + vector3f_add_scaled ray
// 548 (2187 B); + `+=` ray 539; + cross3f_staged 539; vector3f_scale without TEST_FIELD_BIT 397 (2214 B); damage_index
// before weapon_index 428 (2230 B, 521/522 insns, al 185, mk 83; drops or esi,-1 in tail), with structured ifs 427
// (al 183, mk 81), at very top 428, with flipped a76b0 test 426 (al 179, mk 76); all NONE defaults before weapon_index
// 532; definition after weapon_index 425 (al 166, mk 87); s_record_pool *objects = g_4e0300 547/573 (fr 0x180);
// damage_index before hit_index 501, before material_index 429; unit_at_masked_index on 390 form 390 (same code);
// swapped ray operands/orders on 390 form 390 (same code). Body unchanged.
// M3 lane 15 r149: a 390 form (was 447; frame 0x17c as retail's, 2219 B against 2229) is held as a patch, code back to
// main, because it costs matched 0xc2d00 (0 -> 2, the /GL coin flip) with either scale helper: no aim pointer
// (unit->unknown168 at each read), the cross product through cross3f, the range field read in each ray row, both
// seat-flag tests through TEST_FIELD_BIT, the gotos replaced by nested tests, and across/up scaled through the existing
// forced-inline direction_scale of src/unknown_24f590.cpp with the half width and half height passed straight in.
// Variants: named width/height locals 546, gotos kept 390 (same code), without TEST_FIELD_BIT 397, without the scale
// helper 551, the cross written out 530, a pool local for every unit lookup 547. The prologue still differs (retail
// loads the unit index first, tag table in ESI, pool in EDI, NONE in EBP for the weapon slot's compare).
// M3 lane 13 r161 (fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; 0xc2d00 flips to 2 with this body, an
// accepted whole-image flipper): the held 390 form kept without the bool-cast seat tests, 397 (2214 B): no aim pointer,
// cross3f, the range field in each ray row, the existing direction_scale for across/up, nested tests for the gotos.
// Lead (match-only, a cast that only steers): TEST_FIELD_BIT at the two seat-flag tests 390 (2219 B). On 390: the damage
// direction through the existing forced-inline vector3f_negate (src/unknown_0b7740.cpp) 390 (same code); the origin and
// position copies chained 390 (same code); the case-4 test as `type == 0 && (hit_type != 0 || hit_t > t)` 515 (2213 B);
// a pool local for the unit and weapon lookups 479 (2238 B); the NONE defaults ahead of the weapon index 532 (2216 B).
// A forced-ranking search over 20 decisions found nothing below 390. Left: the prologue (retail holds the pool in EDI,
// re-reads its data pointer at the weapon lookup and compares the weapon slot against NONE held in EBP), and the j/k
// ray rows (retail sums the up product first and loads the aim component ahead of the range).
// GB24 (32 fast trials across 2 batches with 0xcfc90/0xcf040/0x24f590/0x185be0 MATCH; 397 -> 314 not kept): flags.bit11 alone
// 397; definition after weapon_index 376 (al=185); damage_index before weapon_index 469 (2229 B); both + flags.bit11 321
// (2229 B, al=174; without bit11 321); + collision.material_type before ray 319 (al=172); + symmetric ray.i up-first 314
// (2229 B, al=164). Also tried on 397: flip a76b0 411; split flags inner/outer 397/393; handled local 397; col before
// ray/jk 395/395; fi/fj 511; mul swap 399; vector3f_negate_ab 397; mode==4 first 388; unit_at_masked_index 397; melee dmg
// order 391; on 321: flip a76b0 335 (al=171, moves 0xcfc90 inline); mode==4 first 326/324; melee dmg order 328; dmg at top
// 321; def after mat 321; dmg+self_dmg before wpn 321; queued bool 321; objects local 520; byte hit_seat + col 319.
// M3 lane 13 r162 (h2m fast with 0xcfc90, 0xcf040 and 0x24f590 MATCH; control 397). Retail stores the collision's
// material type before the j and k ray stores, keeps the 0xcfc90 arm inline after 0xa9260's jump (ours moves it to the
// end, where the join reloads the unit index into EDI), and in the tail holds the unit index in ESI with NONE as
// immediates (ours: unit index EDI, NONE in ESI). Forms: the material type set ahead of the ray rows 395 (retail's
// store position; statement order, under the bar); the normal copied ahead of the point 397; the owner as a brace
// initialiser `{ NONE, NONE, NONE, 0 }` 397 (same code); TEST_FIELD_BIT at both seat tests with the material type first
// 388 (2219 B; both parts match-only); `up` declared ahead of `across` 397 (same code). Body unchanged.
// GB27 (20 fast trials with 0xcfc90/0xcf040/0x24f590/0xea090 MATCH; control 397 at 2214/2229 B, body unchanged): typed
// `TEST_FIELD_BIT(UNIT_SEATS(...).flags.bit11)` at both seat tests 390 (2219 B, -7, under 8-pt bar; same 390 with `dealt`
// flag, inline `g_4e6948->mode != 4` helper, `!flags` first, outer `collision`, `tags` local, or `aim*range`-first `j/k`
// ray rows); `direction_scale` + `vector3f_add_scaled` ray construction (across/up/aim orders) 518/432/515 (432 at
// 2229 B); `objects = g_4e0300` for unit/weapon/parent 515 (2230 B, first diff +0xd, mk 113 -> 91, removes tail `or
// esi,-1`; unit/weapon only 479); inline weapon lookup 505; `damage_index` before `weapon_index` alone 427 (2230 B,
// mk 76); on GB24's 314 form + typed `TEST_FIELD_BIT(flags.bit11)` 324 (+0x0, with `objects` 475); `objects` +
// `damage_index` before `weapon_index` (+ `tags` / `col`+sym) 550/550/551.
// M3 lane 6 r250 (plain checks with 0xcfc90 and 0xcf040 MATCH; control 397; the reduced fast image builds this function
// at 2182 B, so only plain checks count here). TEST_FIELD_BIT at both seat tests alone 390 (2219 B: both tests become
// retail's `shr edx, 0xb; test dl, 1`, aligned 183 -> 167); the i ray row spelled up-first like the j and k rows alone
// 393, both 386 (2219 B). Not kept: the idiom alone is under the bar and the respelled i row is an operand order picked
// by score. Reading: in this build the i row's spelling alone sets the product order of all three rows (across-first
// spelled i row: all rows across-first; up-first: all up-first; the factor order inside each product and the j and k
// spellings change nothing), where retail's i row is across-first and its j and k rows up-first, as main spells them.
// The tail's NONE register (ESI) and the unit index in EDI are the allocator's; retail reloads the unit index into ESI
// before 0xceee0 and uses immediates.
// M3 lane 1 r176 (plain checks with 0xcfc90 and 0xcf040 MATCH; control 397): the two direction_scale calls swapped 397;
// the material index constructed ahead of the weapon index 397; the seat group read after the center query 397; the
// NONE defaults ahead of the point and normal copies 526; the unit through the existing unit_at_masked_index 397.
// Reading (operand ranking of the ray rows' sums): each row sorts its three products by rank, and the (real)i
// product outranks the (real)j one by six temps; the up component ranks just above across in the i row but below it in
// the j and k rows, so every spelling gives the same order in all three rows (the i row's
// spelling only picks which conversion is made first). Retail's mixed rows need the up j/k values ranked more than
// six temps above the across ones; swapping the scale calls leaves those ranks as they are.
// M3 lane 14 r166 (h2m fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 397). Reading: the tail keeps
// NONE in ESI (one candidate for the material test, the damage record's material store, the three NONE arguments and
// the owner stores) and the unit index in EDI; retail uses immediates there, materialises NONE in ECX for the owner
// only and keeps the unit index in ESI. A forced-ranking search over 20 decisions found nothing below 397. Forms: the
// owner's two long NONEs as one chained assignment 397; the parent seat test through the typed
// `parent_definition->unit.seats.address` 397, the hit block's seat test the same way 397; the hit material as a member
// store (`material_index.m_index = ...`) 397; the hit seat read as `*(definition + 0x1fc)` 397 (all the same code).
// GB r37 (12 untried fast trials + plain check across all 134 file peers/callers/flippers; control 397 -> kept 388,
// 2219/2229 B): s_unit_melee_collision::material_type as c_type_47f957 395; + TEST_FIELD_BIT(flags.bit11) at both
// seat tests 388 (kept, plain confirmed, 124/124 matched peers and 0xc2d00/0x185be0/0x1c4590/0x24cf66 MATCH); typed
// s_weapon_melee_def 397 (with c47+bit11 388, with 6-bit seat_group bitfield 388); e5470-style no-CSE unit getter
// all 3 early lookups 508 (+ c47+bit11 345 at 2236 B), weapon+parent+bit11 346 at 2229 B (reloads g_4e0300 from
// memory via one-caller helper, not kept); negated !function_a76b0 + c47+bit11 393 (2205 B); named material ptr /
// vector3f_assign ray + c47+bit11 388; direct UNIT_DEFINITION_GET(unit) + c47+bit11 533.
// M3 lane 11 r180 (h2m fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 388, aligned 238). Kept: the
// weapon index through the existing unit_get_current_weapon (its lookup is unconditional, so the unit pointer is shared
// with it in the entry block and the slot is a short, as retail's `movsx cx, byte` / `mov eax, [ebx+ecx*4+0x218]`):
// 344 at retail's 2229 B (aligned 252), plain-confirmed with every file peer, the caller and the flippers unchanged.
// Lead (not kept, the helper form scores lower): the definition read through its own lookup from the unit index, declared
// ahead of or after the unit pointer (same code either way), with 0xcbd50 kept: 347 at 2236 B, aligned 154, first
// difference +0xf: the tag table then sits in ESI and the pool in EDI from entry, NONE in EBP at the slot compare and the
// data pointer is re-read at each later lookup, all as retail, but 0xcbd50's own lookup is then not shared with the
// unit pointer. Reading: once the unit lookup is shared inside one block, its data-pointer read is no longer available
// to the later lookups, so they re-read it as retail does; with the helper the pool global is not kept in a register
// across the copies. On the helper form: the definition through its own lookup first 344 (same code); the weapon index
// declared ahead of the unit 371 (2221 B, aligned 188); unit, weapon index, definition 336 (2230 B, aligned 217: a
// declaration moved later, match-only); unit, weapon index, the definition through its own lookup 471. On 0xcbd50: the
// definition first with the slot read through a second lookup 523; the weapon index written out from the unit pointer
// 511 (2229 B, a byte compare of the slot); the damage index declared ahead of the weapon index on the 347 form 469;
// the earlier 314 lead re-measured in this tree 324 (2221 B, aligned 183), with the definition's own lookup or a named
// weapon unit 324 (same code). Diagnostics (reverted): a store through an unrelated pointer ahead of the weapon test
// 532 (2241 B: this build then re-reads the pool global as well as its data pointer), on the 314 lead 549.
// The slot through the existing unit_weapon_in_slot on the unit pointer 388 (the earlier code), with the definition's own
// lookup first 344, on the helper's own view lookup 344 / 344 (the kept form's code each time): the code follows only
// whether a second lookup of the unit stands in the entry block.
// M3 lane 1 r183 (fast screens with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; full check confirmed, nothing
// lost): 344 -> 132 at retail's 2229 B. Kept: in the boarding branch the hit index is set to the parent only inside the
// seat-flag test (the parent read at each use), which gives retail's branch exactly (no store of the hit index there,
// the parent index held in ECX to the join, the tail's NONE values as immediates and the 0xcfc90 arm inline after
// 0xa9260): 333 (2219 B); on it, the definition through its own lookup from the unit index and the weapon through
// function_cbd50 give retail's entry (the tag table in ESI and the pool in EDI from entry, NONE in EBP at the slot
// compare): 132. Still differs: 0xcbd50's lookup is not shared with the unit pointer (ours re-reads the data pointer
// and the element where retail reads the slot and the weapon through EBX), so the loops' padding differs; the ray rows'
// product order (retail: the aim component ahead of the reach in each third product, up ahead of across in the j and k
// rows); the order of the damage direction and position stores. Tried: on main the weapon through function_cbd50 alone
// 388; the tail's player test through unit_get_player_index twice 344 (same code); the hit seat as a byte 344 (same
// code); on 333: a pool local for the entry, weapon and parent lookups 470; function_cbd50 alone 395; the definition's
// own lookup with unit_get_current_weapon 333 (same code); on 132: the definition declared ahead of the unit pointer
// 132 (same code); unit_weapon_in_slot through the view getter 333; the slot through its own lookup 132 (same code); a
// named reach local ahead of the fan 563; the unit pointer declared after the weapon 522; unit_weapon_in_slot on the
// unit pointer 333 (every form whose weapon lookup merges with the unit pointer gives the 333 allocation). A
// forced-ranking search over 20 decisions on 333 found nothing lower.
// M3 lane 3 r326 (h2m fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 132). Reading: a second
// lookup of the unit in the entry block (the definition's own) shares the pool's data read there, and that read is
// then carried to no later block: the weapon and boarding lookups re-read it through the pool held in EDI as retail,
// but so does 0xcbd50's slot read; with one lookup in the entry the data pointer is carried in a scratch register to
// every later lookup and the slot read goes through the unit (retail's slot read). Forms: the definition read from
// the unit pointer 395 (2217 B); its own lookup after the weapon index 371 (2219 B); its own lookup through
// unit_at_masked_index 132 (same code); the unit through unit_at_masked_index 395; the slot through
// unit_weapon_in_slot on the unit pointer re-measured 333 (retail's sharing, but the allocator ranks the unit index
// above the pool, 50 against 45, so the index takes EDI, the pool EDX, and the boarding branch reloads the pool);
// the damage direction stored between the origin and position copies 128 (statement order, under the bar); the
// unit looked up at each use with no local 728 (2400 B). A forced-ranking search over 24 decisions on the 333 form's
// unit index (each pass, up and down) left 333 every time, so that rank alone does not move the entry.
// M3 lane 4 r277 (fast screen with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 132): the slot argument read
// through a fresh unit lookup 132; the slot in a `short` local passed to 0xcbd50 132 (both the same code); the material
// constructed ahead of the unit lookups 517; the definition's own lookup after the weapon index and the material 371
// (2219 B); both entry lookups through unit_at_masked_index 395 (2217 B). Body unchanged.
// M3 lane 1 r186 (h2m fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0, all MATCH; control 132). Kept 132 -> 127: the
// i row written like the j and k rows (the up product first), so the three rows are one form. Tried: the j and k rows
// written like the old i row instead (across first) 132; the reach ahead of the aim component in all three third
// products 132 (same code: the order follows the symbols, not the spelling); the normal copied ahead of the point 144.
// Reading of the entry: retail has one unit lookup and reads the definition, the slot and the weapon through EBX,
// then re-reads the pool's data pointer at the weapon and boarding lookups although no call sits between, only
// stores to the point, normal and material locals; ours with one lookup (395, 2217 B) carries the data pointer past
// those stores. Diagnostics: an opaque call taking the point's address at the function's end, on the one-lookup form
// 398 (2229 B) and on main's 167: it also makes our build reload the pool global itself, which retail keeps in EDI,
// so that probe is too strong to size the effect.
// M3 lane 6 r263 (h2m fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 127). Lead (statement scope,
// match-only): center, across and up declared in a nested block opened after the weapon definition pointer is formed
// 127: the definition loads then no longer wait for the stores to those address-taken locals, and the across/up scaling
// takes retail's schedule exactly (across.k stored first, the up products interleaved, across.i and j stored late),
// still shifted one row by the entry's extra lookup. On it: the weapon through unit_weapon_in_slot on the unit pointer
// 333 (2219 B; one lookup as retail, but the unit index takes EDI and the pool EDX), with the definition read from the
// unit pointer 390 (2217 B); the i row spelled across-first 132. Diagnostic: 0xcbd50's logic as an inline of this file
// with its own unit lookup 127 (the same code: a lookup inside the conditional block never shares the entry's load,
// whichever file it comes from, so retail reads the weapon through the unit pointer). On the 333 form the pool's
// pass-2 web (entry, weapon and boarding lookups, retail's EDI web) ranks 45 against the unit index's 50, but a
// forced-ranking search raising the pool above it gives 461, so that ranking alone is not the entry's cause.
// M3 lane 14 r175 (fast screen with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 127, aligned 40). Rank view of
// the ray rows' third products: each operand ranks as its base pointer's definition number x 0x20 plus twice the
// field offset, and the higher rank is loaded first; the reach (the weapon definition pointer, the 19th definition,
// +0x1b8) outranks the aim (the unit pointer, the 5th, +0x168..0x170) by 0x230 to 0x260, so retail's aim-first products
// need the aim's base defined at least five (six for the i row) definitions after the weapon definition pointer. Forms:
// the weapon definition pointer declared after one, two, three or all five of the block's other locals 127 each; declared
// bare at the function's top ahead of the unit 127; with the block's two scalars there too 127 (same code each: the
// number follows the first assignment, not the declaration); all six block locals declared bare ahead of the unit 152,
// after the function's other locals 152 (aligned 76: the vectors' function scope moves their homes and the loads
// around them, the products stay reach-first); a second unit pointer copied just ahead of the loops for the three aim
// reads 127, copied inside the inner loop 127, for the j and k rows only 127 (the copy folds back to the unit); an aim
// pointer formed just ahead of the loops 517; a fresh lookup of the unit just ahead of the loops 554 (2253 B); the reach
// through a typed real pointer formed once 127 (folds back); the three third products each in an explicit real
// conversion 151 (aligned 57: the j row's product then loads the aim first as retail, the i and k rows keep the reach
// first and each row's sum order changes).
// M3 lane 8 r258 (fast screen with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 127). The entry is two
// instructions longer than retail's, so the positional count hides what is left; the two listings aligned (targets
// masked) differ in 40 rows, in six groups: the entry (ours re-derives the unit for the weapon read, retail reads the
// slot and the weapon through EBX), the normal's last two stores (retail's follow the NONE defaults), the across/up
// scaling schedule (retail stores across.i and across.j after the up products), the loop padding, the ray rows (the i
// row's sum order and the three third products) and the tail's four stores (retail stores the direction's j and k
// ahead of the position's y and z). Counts below are positional / aligned rows. Rank reading of the rows: a product
// ranks a + b + min(a, b); the (real)j conversion sits 6 ids above the (real)i one; `up` and `across` are numbered at
// their first assignment (29 at the cross, 30 at the scale) and their j and k components get fresh ids in the rows
// (194/196 and 200/202); so retail's across-first i row with up-first j and k rows needs `across` at least 4 ids above
// `up` with the components as they are. The third products' operands tie in the last sort and keep the first sort's
// order, where the reach (base id 19, +0x1b8) outranks the aim (base id 5, +0x168). Forms: named half width and half
// height ahead of the two scales 511 / 71; the ray rows and the 0x1697c0 call as one `__forceinline` helper (unit index,
// unit, weapon definition, center, across, up, i, j, collision) 519 / 83 (2213 B: the cross then multiplies from memory
// and the third product moves to the front), with its i row across-first 519 / 83 (same code); the shared entry lookup
// (definition from the unit pointer, weapon through unit_weapon_in_slot) re-measured 390 / 235 (2217 B: the pool is
// then a scratch value re-read at each lookup), with the helper 541 / 261 (2201 B). A grid of 31, cross (cross3f or
// written out) x scale (direction_scale, named halves, `*=` with named halves, `*=` reading the field) x row spelling
// (all up-first, all across-first, i across-first, j and k across-first): nothing below the body (127 / 40; j and k
// across-first is the same code); i or all across-first 132 / 47; named halves 511 / 71 to 86; `*=` with named halves
// 509 / 76; `*=` reading the field 636 / 118 (2331 B); the written-out cross 527 to 629 / 194 to 256.
// M3 lane 2 r174 (fast screens with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 127, aligned 40). Forms: the
// damage direction assigned ahead of the origin and position copies 123 (aligned 36: retail's tail store order
// exactly; statement order, under the bar); `normal` declared after the NONE locals 127 (36: retail's placement of the
// normal's last two stores), between hit_seat and self_damage_index 127 (40), point and normal both after the NONE
// locals 127 (36); the nested block for center, across and up re-measured 127 (34); that block + the direction first
// + normal after the NONE locals 123 (26: what is left is the entry, the two loop pads, the i row's sum order and the
// three third products); the direction first + normal after the NONE locals 123 (32); an aim pointer formed ahead of
// 0x11d000 and used by 0x11d000, cross3f and all three rows 517, used by the two calls only 127 (same code); both on
// the 123/26 combination 514/123; the weapon through unit_get_current_weapon on that combination 528 (2235 B).
// Diagnostics (restored): with one entry lookup (390, 2217 B) the pool's data pointer stays in ECX up to the weapon
// lookup even when the point's, the normal's or the material's address is stored through a heap pointer at the end
// (396/396/383) or into a global ahead of their initialising stores (522; the point only 405), so stores to those
// locals never end that read in this build; an opaque call after the material store gives retail's slot read through
// the unit (EBX) but reloads the pool global as well (551, 2257 B). A forced-ranking search over 12 decisions on the
// one-lookup form found nothing lower.
// M3 lane GA r52 (12 untried fast trials on the 127 base with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH, zero
// caveats; control 127 at 2229/2229 B, al 38, mk 39): ray via existing `direction_scale` + `vector3f_add_scaled` in
// across/up/aim, up/across/aim, aim/across/up orders 523/524/524 (2224/2221/2232 B: folds reach into one load); ray
// via three `direction_scale` locals + two `vector3f_add` 534 (2249 B); `cross3f_staged` 127 (same code);
// `vector3f_scale` for across/up 127 (same code), + `vector3f_add_scaled` ray 524; `short slot` + ternary from `unit`
// with 2 / 1 entry lookups 366 / 442 (2218 B: emits `or eax, -1` on else); `ray` and `collision` declared outside the
// loops 519 (2236 B); `damage.position` ahead of `damage.origin` + `vector3f_negate_ab` 131 (2229 B);
// `vector3f_negate_ab` alone 127 (same code). Body unchanged.
// M3 lane 4 r290 (fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0, all MATCH; control 127): the weapon index looked up
// before the definition, the definition read from the unit pointer 366 (2219 B, first +0x0); the definition from the unit
// pointer with the weapon through unit_get_current_weapon 333 (2219 B); the rest of the body after the weapon index in a
// nested block 127 (same code); the weapon index computed after the material, point and normal 148. Diagnostic (another
// owner's body, not kept): 0xcbd50 doing its unit lookup ahead of the slot test still matches out of line (the lookup is
// sunk there), and inlined here it then shares the entry's load, so the slot and the weapon are read through the unit
// register as in retail. That is the 333 allocation: the unit index's register web (entry, weapon block and tail, 82
// referenced less 32 live and unreferenced = 50) outranks the pool's (entry, weapon and boarding lookups, 60 less 15 = 45),
// where on main the conditional block's own lookup adds 8 to the pool (58). A forced-ranking search of 12 decisions on that
// form found nothing better. Body unchanged.
// M3 lane GB r53 (22 untried fast trials across 2 batches with 0xcfc90, 0xcf040, 0x24f590, 0x185be0 and 0xea090 MATCH;
// control 127 at 2229/2229 B, fr=0x17c, +0xf, al=38, mk=30): typed weapon-definition struct pointer (`s_weapon_melee_def *`
// and `const *`) on 127 127/127 (same code: typed pointer still aliases address-taken across/up in the same scope; +
// normal-after-NONEs + direction-first 123 at al=30/mk=24; + nested block 123 at al=24/mk=18; on 333 form 333);
// `local_67e06b = NULL` at top 127 (same code); `local_67e06b = NULL` + 7 NONE locals ahead of `unit` 579 (2272 B: flips
// ray.j and ray.k third products to retail aim-first `[ebx+0x16c/0x170] * [esi+0x1b8]`, ray.i still 1 symbol short; +
// dir-first 579); definition + weapon_index + `local_67e06b = NULL` + 7 NONEs ahead of `unit` 519 (2235 B, also flips
// ray.j/k third products); definition + weapon_index ahead of `unit` 522 (2234 B); rebinding `melee_unit = UNIT_GET`
// before 0xcafc0 552 (2262 B, fr=0x180: flips ray.i third product via `[ebp]`); swapping direction_scale up/across on 127
// 127 (al=47); definition from unit + slot from `UNIT_GET`, weapon via `unit_at_masked_index`, weapon/boarding via
// `unit_weapon_view_get`, `unit_weapon_in_slot(unit_weapon_view_get(...))` with 2 entry lookups, raw-offset aim diagnostic,
// and boarding `parent_index` local all 127 (same code); 333 form + masked or view lookups 333/333; `unit_get_current_weapon`
// ahead of `unit` 366 (2219 B, +0x0); `unit_get_current_weapon` after material/point/normal 548 (2202 B). Body unchanged.
// M3 lane 6 r275 (h2m fast with 0xcfc90, 0xcf040, 0x24f590, 0x185be0 and 0xea090 MATCH; control 127): the across vector's
// fallback cross and its normalize as two statements 556 (2265 B); the material index constructed after the point and
// normal copies 127 (other code: the material's store moves behind the copies); the current slot read into a named short
// ahead of 0xcbd50 127 (same code); the damage position copied from the record's origin 127 (same code); the weapon and
// boarding arms swapped with the test negated 517 (2234 B). The entry still follows 0xcbd50's own lookup inside its slot
// test (a contributor body, BLOCKED-BY 0xcbd50 for the entry). Body unchanged.
// M3 lane 4 r296 (fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 127, aligned 29/27/23 exact,
// offset-masked and masked). Forms: the fan coordinates as named reals (the row's set in the outer loop, the column's
// in the inner) 565 (2271 B); the column's alone 517 (2235 B: its conversion then ranks lowest and the i row's sum
// changes order); the row's alone 557 (2265 B); the scaled across written into a new vector that the rows read 570
// (2280 B, frame 0x190, first difference +0x2: the three row products of the new vector are then made once per outer
// pass and kept in new slots), with the up scale ahead of it 570. Re-measured as a reading: the weapon through
// unit_weapon_in_slot on the unit pointer 333 (2219 B; the unit index's register web, entry, weapon block and tail,
// outranks the pool's, so the index takes EDI and the pool EDX). Body unchanged.
// M3 lane 5 r283 (H2M_FAST with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0 MATCH; control 127): `up` declared ahead of
// `across` 127; the weapon definition pointer declared at function scope ahead of `unit` (assigned in the weapon block)
// 127; `center` declared after `across` and `up` 127 (all the same code: declaration order does not move the operand
// ranks, first use does); the three rows reading the aim through a fresh unit lookup 667 (2354 B, diagnostic); 0xcbd50
// doing its unit lookup ahead of its slot test (a contributor's body, diagnostic, restored) 333 (2219 B, as before).
// Operand ranks: each row's third product follows the rank of its address base, the unit pointer (numbered first)
// against the weapon definition (numbered later), so the range leads; the i row's sum order needs across.i numbered at
// least four symbols above up.i, where both are first read in the i row and adjacent. Body unchanged.
// M3 lane 16 r228 (h2m fast with 0xcfc90, 0xcf040, 0x24f590 and 0x185be0, all MATCH; control 127, masked 40). Forms:
// the definition from the unit pointer and the weapon through unit_weapon_in_slot on it 390 (2217 B, re-measured); the
// aim product written first in all three ray sums 127 (same code: the sum order follows the ranks); the reach in a
// named real inside the inner loop 464 (masked 150); an aim pointer formed inside the inner loop for the third
// products 517; on the earlier rounds' statement-order combination (nested block, normal after the NONE locals,
// direction first; re-measured 123, masked 26: the entry, the loop pads, the i row's sum and the three third products
// are left) the weapon through unit_weapon_in_slot on the unit pointer 528 (2235 B) and ray and collision declared in
// the outer loop 519 (2236 B). Body unchanged.
// M3 lane 7 r270 (fast screens with 0xcfc90, 0xcf040, 0x24f590, 0x185be0, 0xcbd50 and 0xea090, all MATCH each run;
// control 127 at 2229/2229 B, aligned 40; body unchanged). LEAD 123 (aligned 36; four points, under the bar): the
// two half angles and the reach read through one pointer to the weapon's melee parameters at +0x1b0 (`real const *`,
// declared anywhere between the weapon definition pointer and the scales: the same code at four places): the j and k
// rows' third products are then retail's, aim first. It fits lane 14 r175's ranking (base pointer's number x 0x20 plus
// twice the offset): the reach at +8 of a later pointer ranks below the aim at +0x16c of the unit, where at +0x1b8 of
// the definition it ranked above. The i row's third product stays reach first.
// The i row's sum order follows the number of definitions ahead of the rows with a period of 8 (dead initialised
// longs, diagnostic, at the function's top, at the block's top or between the cross product and the scales alike):
// main + 1: 127, + 2: 123 (retail's across-first i row), + 3 to + 5: 127, + 6: 514, + 7: 132, + 8: 127. The lead's
// pointer counts as one, so the lead + 1 gives 119 (aligned 32; + 5: 514, + 6: 130, + 7: 123), and so does an aim
// pointer used by the i row alone with the lead (119: it only counts as the second definition; the third product does
// not move). Not kept: a gain that needs a second new name comes from the symbol count. Other forms: the three rows
// as one inline taking the unit after the weapon definition, or ahead of it, 509 each (aligned 94); an aim pointer for
// 0x11d000, the cross product and the rows with the lead 516, for the rows alone 517. Left on the 119 diagnostic: the
// entry (BLOCKED-BY 0xcbd50, as lane 6 r275 recorded), the scale schedule, the normal's last two stores and the tail's
// store order (the three statement-scope and statement-order leads above), the two loop pads and the i row's third
// product.
// M3 lane GC r6 (13 compiled untried fast trials across 2 batches with 0xcfc90, 0xcf040, 0x24f590, 0x185be0, 0xcbd50
// and 0xea090 all MATCH; control 127 at 2229/2229 B, 522/522 insns, al=29, mk=21): typed weapon melee-parameters
// substruct at +0x1b0 (`width`, `height`, `depth`, `hits[4]`, `reporting_type`) used from `hit_seat` before 0xcafc0
// through the scales and ray rows (with or without `hits[0..3]` switch) 123 (al=25, mk=17: flips ray.j and ray.k third
// products to retail aim-first, ray.i stays reach-first because `&unit->unknown168` in EDI still ranks below +8 of
// melee_params); substruct starting at +0x190 regresses to 541 (2201 B, al=36, mk=28). Combining the +0x1b0 substruct
// (raw cast or `&weapon_def->melee` on a typed weapon-definition view) with the three layout leads (`normal` after the
// NONE locals, nested block for `center`/`across`/`up`, `damage.direction` ahead of `origin`/`position`) reaches 119
// at 2229/2229 B (al=18, mk=11: last 395 of 522 insns exact; only entry 0xcbd50, loop pads and ray.i remain); without
// the nested block 119 (al=21, mk=14; also without late `normal` 119 at al=23, mk=15). Adding a two-use `aim` pointer
// for 0x11d000 and cross3f on the clean 119 form reaches 115 (al=17, mk=14: flips ray.i sum to across-first via the
// mod-8 symbol count); using `aim->i` in ray.i as well flips ray.i to aim-first but reverts ray.j/k to reach-first
// (126, al=26, mk=21). Not kept: the +0x1b0 substruct alone is -4 (under the bar), 123 -> 119 depends on statement
// order, and 119 -> 115 depends on the symbol count. Body unchanged.
// M3 lane 1 r210 (fast screen with 0xcfc90, 0xcf040, 0x24f590, 0x185be0 and 0xcbd50, all MATCH; control 127, aligned 40).
// Diagnostic: the entry's unit read through a header record laid out like 0xcbd50's (the same name, or another) 127
// each (same code: the record type does not let 0xcbd50's lookup share the entry's unit load). Forms: the material
// index constructed ahead of the weapon query 146 (aligned 98); the point and normal copies ahead of the weapon query
// 515; the reach named once in the weapon block ahead of the loops 563 (2282 B); the hit seat read after the 0xcafc0
// call 125 (aligned 46; a read moved past a call, two points, not kept). Loop pads: retail's code ahead of the outer
// loop is 10 bytes shorter (the entry's second unit lookup and its `shl`), so its head needs retail's 9-byte pad
// where ours gets none; they follow the entry. Body unchanged.
// M3 lane 4 r317 (H2M_FAST with 0xcfc90, 0xcf040, 0x24f590, 0x185be0 and 0xcbd50, all MATCH; control 127, aligned 36).
// Reading of the one-lookup entry: the pool's data pointer is then carried in ESI through the boarding arm and the weapon
// block (retail reloads it from the pool in EDI after the material, point and normal stores), so retail's stores to
// those locals end the data value where ours keeps it. Forms: the definition read from the unit pointer after the
// weapon query 366 (2219 B); the definition's own lookup made after the weapon query 366 (the same code: the second
// lookup joins the first); the hit scale clamp as an if / else-if chain 127 (same code); the seat group byte typed
// unsigned 127 (same code); the definition's lookup declared ahead of the unit pointer 127 (same code). Still BLOCKED-BY
// 0xcbd50 (contributor) for the entry. Body unchanged.
// M3 lane GA r106 (13 fast trials with 14 matched peers MATCH, 0 caveats; control 127 at 2229/2229 B, +0xf, fr=0x17c,
// al=139, mk=29): self-damage tail via existing unit_get_player_index 127 (same code; on one-lookup 333 form 548 at
// 2201 B); 333 form with unit_at_masked_index on later weapon/boarding lookups 390 (2217 B); existing
// unit_action_pool_hand_weapon_get(g_4e0300, unit_index, 0) with 1-lookup or 2-lookup definition 127/127 (same code);
// unit_weapon_in_slot(unit_weapon_view_get(unit_index), ...) with 2-lookup definition 333 (2219 B); existing
// vector_scale_in_place for across/up 127 (same code; with +0x1b0 melee-params pointer 123 at al=135); pre-0xcafc0
// UNIT_GET rebind with +0x1b0 melee-params 556 (2262 B, fr=0x180); inner-loop fi and fj 565 (2271 B); collision switch
// case 4 first 127 (same code); !flags ahead of boarding seat test 175 (2233 B). Still BLOCKED-BY 0xcbd50 (contributor)
// for the entry lookup. Body unchanged.
// M3 lane 16 r252 (fast screen with 0xcfc90, 0xcf040, 0x24f590, 0x185be0, 0xcbd50 and 0xea090 MATCH; control 127,
// aligned 40, masked 34). Reading of the entry's order: retail reads the slot between the definition index's load and
// its mask (`mov edx, [ebx]; movsx cx, [ebx+0x212]; and edx, 0xffff`), and a slot named in a short ahead of the
// definition line gives that order on both entries: with 0xcbd50 517 (one row longer; aligned 42, masked 27: the slot
// read is retail's, in DX because the shared index still holds ECX) and with unit_weapon_in_slot on the unit pointer
// 331 (aligned 77 from 83). So retail's statement order is unit, slot, definition, weapon test. On that shared form:
// the definition's tag index named as well 331 (aligned 73), named ahead of the slot 331 (same code), the weapon
// ahead of the definition 366 / 520, the definition from the unit pointer 390; with 0xcbd50 and both names 517
// (aligned 38). Pool pointer forms on the shared entry: one pool local for the entry and the weapon definition's
// lookups 529 (2239 B), with the definition from the unit pointer 559 (2259 B), with unit_weapon_in_slot 355 (2229 B);
// unit_get_current_weapon ahead of the definition's own lookup 519 (2204 B). Ranks on the shared form: the pool's
// second-pass piece (entry, weapon and boarding lookups) 45 against the unit index's 50 (entry, weapon block and the
// tail from 0xceee0 on: the tail gives the index +36 less 17, the boarding lookup gives the pool +14). Diagnostic (a
// forced-ranking search, not source): with the pool piece raised above the index the pool takes EDI as retail, but
// the index then takes EDX for the entry and the weapon block (retail reads its home at both), the definition index's
// temp stays in EAX (retail EDX) and NONE is still made after the slot compare. So the pool's rank is not the whole
// cause: on main the slot holds EDX and the shared index ECX through the entry, which leaves the index no entry
// piece, and the shared form frees both. Still BLOCKED-BY 0xcbd50 (contributor) for the shared lookup. Body unchanged.
// M3 lane GD r60 (19 untried compiled fast trials across 2 batches with 0xcfc90, 0xcf040, 0x24f590, 0xcbd50 and 0xea090
// all MATCH every run, 0 caveats; control 127 at 2229/2229 B, +0xf, al=29, mk=17; body unchanged):
// Batch 1 (13): typed +0x1b0 melee-parameters substruct with definition declared ahead of unit 123 (al=25, mk=17: ray.j/k
// aim-first, ray.i stays reach-first because CSE folds unit->unknown168.i to offset-0 [edi]), + two-use aim pointer for
// 0x11d000 and cross3f 119 (al=22, mk=18: flips ray.i sum to across-first), + the three layout leads (late normal, nested
// block for center/across/up, direction first) 115 (al=15, mk=12), layout leads without aim 119 (al=18, mk=11), +
// vector3f_negate_ab ahead of origin/position 119 (al=23, mk=15), + material_index ahead of unit 517 (al=67); 0xd1540-style
// two-pool locals on unit_weapon_in_slot shared entry (entry+weapon+boarding pools, with/without short slot, entry pool
// only, or direct entry with weapon+boarding pools) 386/390/386/386 (2217 B, 1-lookup) and 333/333 (2219 B, 2-lookup:
// pool locals do not overturn unit_index vs pool rank), and weapon+boarding pools on main 127 (same code).
// Batch 2 (6 on the 115 layout-leads base): aim pointer declared after 0xcafc0 (where retail emits lea edi) 115 (al=14,
// mk=11), with the +0x1b0 substruct declared after 0xcafc0 too 115 (al=14, mk=11), or with a typed four-entry switch on
// the substruct 115 (al=14, mk=11); using aim in ray.i only 126 (al=20, mk=14: flips ray.i but reverts ray.j/k); using aim
// in all three ray rows (substruct before or after 0xcafc0) 513/514 (replaces [ebx+0x16c/0x170] with [edi+4/8]). Not kept:
// +0x1b0 substruct alone is under the 8-point bar and 119/115 depend on statement/declaration order or symbol count without
// a match; still BLOCKED-BY 0xcbd50 (contributor) for the entry. Body unchanged.
// M3 lane 8 r299 (H2M_FAST with 0xcfc90, 0xcf040, 0x24f590, 0x185be0 and 0xcbd50, all MATCH each run; control 127,
// aligned 40). Forms: the slot argument read through a fresh unit lookup (the file's other 0xcbd50 callers' form) 127;
// the seat group local typed byte 127; the definition's lookup written ahead of the unit pointer 127; the tail's
// player index named for its test and its row 127 (the same code each); both fan loops bounded `< 3` 129 (`cmp 3; jl`).
// Still BLOCKED-BY 0xcbd50 (contributor) for the entry; the loop pads follow the entry's length. Body unchanged.
// M3 lane 4 r326 (H2M_FAST with 0xcfc90, 0xcf040, 0x24f590, 0x185be0 and 0xcbd50, all MATCH each run; control 127,
// aligned 40, masked 34). Forms: the ray and the collision record declared in the outer loop's block 519 (2236 B); the
// melee entry as an offset into the weapon definition instead of a pointer 399 (2223 B); the two fan indices declared
// with the weapon block's locals 127 (same code); the collision call's result as an if block around the hit handling
// instead of `continue` 127 (same code); case 4's material written ahead of the hit index 131. Still BLOCKED-BY 0xcbd50
// (contributor) for the entry. Body unchanged.
// M3 lane 16 r262 (fast screen with 0xcfc90, 0xcf040, 0x24f590, 0x185be0 and 0xcbd50, all MATCH each run; control 127).
// Past the entry the rows from the 0xcafc0 call on are retail's shifted by the entry's two extra rows; what differs
// there is the ray rows' operand order and the self-damage tail's store order. Forms: the self-damage position copied
// from the origin just stored 127 (same code); the direction negated with unary minus 127 (same code); origin and
// position as one chained assignment 131; the ray declared with the weapon block's locals 149; the ray and the
// collision record both declared there 522 (2235 B). Still BLOCKED-BY 0xcbd50 (contributor) for the entry. Body
// unchanged.
// M3 lane 15 r220 (H2M_FAST with 0xcfc90, 0xcf040, 0x24f590, 0x185be0, 0xcbd50 and 0xea090, all MATCH each run;
// control 127; a reduced image of this function alone leaves two callees out and builds 2213 B, 526, so screen it with
// the peers). Forms: one pointer to the weapon's +0x1b0 block read for the seat byte (+0x4c), the two half angles and
// the reach, so the pointer is first used ahead of the 0x11d000 call, 123 (the j and k rows' third products become
// retail's as in lane 7 r270's lead; the i row's stays reach first, so the forward temporary's rank is not set by that
// pointer's first use); the four melee entries read through it too 123; with the damage direction assigned ahead of the
// origin and position copies 119; with `normal` declared after the NONE locals as well 119; with a forward pointer for
// the 0x11d000 call and the cross product as well 115; the block pointer and the forward pointer alone 119 (the second
// name's symbol-count effect, not kept). Still BLOCKED-BY 0xcbd50 (contributor) for the entry. Body unchanged.
// M3 lane 13 r228 (H2M_FAST with 0xcfc90, 0xcf040, 0x24f590 and 0xcbd50, all MATCH each run; control 127). Past the
// entry's two extra rows only the ray rows' operand order and the tail's store order differ. Forms: the damage
// direction negated ahead of the origin and position copies 123 (a statement order, 4 under the bar); the two surface
// NONE locals in one declaration 127 (same code); the across and up half sizes named ahead of the two direction_scale
// calls 511; the damage flag set after the origin and position copies 147. Still BLOCKED-BY 0xcbd50 (contributor) for
// the entry. Body unchanged.
// M3 lane GA r125 (fast screen with 0xcfc90, 0xcf040, 0x24f590, 0xcbd50 and 0xea090, all MATCH each run; control 127,
// aligned 40). Forms: the self-damage tail ordered origin, direction, position (inline negate, vector3f_negate_ab, or
// position copied from origin) 123 (aligned 36, matches retail's tail verbatim; statement order under bar); with a typed
// +0x1b0 substruct pointer 119 (aligned 32); with late normal and nested center/across/up block as well 119 (aligned
// 22); incremental += ray sums j-first 125 (aligned 38, flips ray.k's third product aim-first without any substruct
// pointer), i-first 132, aim-first 153; / 2.0f, 0.5f *, if/else if scale clamp on hit.unknown14, and explicit default
// melee = 0 in the name switch all 127 (same code). Still BLOCKED-BY 0xcbd50 (contributor) for the entry. Body
// unchanged.
// M3 lane GB r123 (12 untried single-file compiled fast trials with all 14 peers 0xcfc90, 0xcf040, 0x24f590, 0xcbd50,
// 0xea090, 0xcafc0, 0x11d000, 0x30bf0, 0x1697c0, 0xa76b0, 0xa9260, 0xd6660, 0xbadc0 and 0x153d10 MATCH each run, 0
// caveats on 0xcf3d0; control 127 at 2229/2229 B, +0xf, fr=0x17c; body unchanged): reading `definition` from `unit`
// while keeping `function_cbd50(unit_index, unit->current_weapon_index)`, or using existing `unit_at_masked_index` on
// entry `unit`/`definition` or on all unit lookups, each fold `0xcbd50`'s lookup onto `EBX` and score 390 (2217 B,
// +0x6, same code: `ECX` then holds `g_4e0300->data` into both arms instead of reloading `[edi+0x44]`); declaring
// `normal` uninitialized at its current spot and assigning `*g_4687b0` after the NONE locals 127 (2229 B, moves the
// last two `normal` stores behind the NONE defaults like retail); default-constructed `material_index` with `.m_index`
// set, `vector3f_assign` for `ray` or `damage.direction`, and `ray.n[0..2]` all tie 127 (same code); 3-component `ray`
// loop 526 (2213 B); `damage.position` ahead of `damage.origin` with inline `0.0f -` 131 (2229 B); memberwise `origin`/
// `position` copies 571 (2277 B); capturing the multi-use pointer returned by `function_11d000` 534 (2242 B, fr=0x180).
// Still BLOCKED-BY 0xcbd50 (contributor) / shared entry pool-data carry. Body unchanged.
// M3 lane 2 r229 (fast screen with 0xcfc90, 0xcf040, 0x24f590, 0x185be0, 0xcbd50 and 0xea090, all MATCH each run;
// control 127 at 2229/2229 B, first +0xf, aligned 29). HELD LEAD 2 (2229 B, first difference +0x224, aligned 2: one
// product), not a byte match, so the body is main's; kept as this round's patch. The entry no longer needs 0xcbd50's
// body.
// The entry: with the weapon read through unit_weapon_in_slot on the entry's unit (one lookup, the note's 333 form;
// `unit_weapon_view_get(unit_index)` or a cast of `unit` give the same code) the allocator's second pass ranks the
// unit index 50 (entry, the 0xcafc0 call and the tail's four calls: 82 referenced less 32 live and unread) above the
// pool pointer's 45, so the index takes EDI. A forced-ranking search of 24 single decisions on it: the best one makes
// the unit index a plain reload at its last use (first difference +0x49). In source, the unit index read through a
// pointer-to-volatile to its own parameter at the 0xcafc0 call only takes that block's 28 points off: 442 positional,
// but the first difference moves to +0x5b and the whole entry is retail's (pool in EDI, slot in CX, NONE in EBP ahead
// of the slot test, the index read from its stack home twice). That read at the 0xceee0 call instead 461, at the
// tail's four calls 509 (2223 B), at 0xcafc0 and the tail 449, at every later use 480 (2255 B): the parameter is then
// killed by each call that takes a local's address, so only the one read at 0xcafc0 keeps the tail's ESI piece once
// the rest is right.
// On that entry the earlier rounds' leads add up: `normal` assigned after the NONE locals 25 (aligned 15: the NONE
// register's uses, both loop pads and the tail's unit index in ESI all become retail's with it); the damage direction
// ahead of the origin and position copies alone 442 (aligned 31), both 21; plus one pointer to the weapon definition's
// +0x1b0 block for the seat byte, the two half sizes and the reach 17; plus a two-use forward pointer for 0x11d000 and
// the cross product 13 (aligned 5); plus center, across and up in a nested block 2. Left on it: the i row's third
// product loads the reach first (`movss xmm3, [esi+0x1b8]; mulss xmm3, [edi]`) where retail loads the aim first.
// On the 2 form, third-product states (i, j, k row; A = aim first as retail, R = reach first): main R R R; the 2 form
// R A A; without the forward pointer 6 (R A A and the i row's sum order); without the block pointer 10 (R R R); the i
// row read through the forward pointer 13 (A R R); the forward pointer assigned ahead of the block pointer 5 (R A A,
// the address formed two rows early), at the function's top 153 (2233 B); the block pointer assigned after the cross
// product, as `byte *` or `real const *`, 2 / 2 (R A A); those two with the i row through the forward pointer 4 / 4 (A
// R R: the i row is retail's, the j and k rows flip); the i row through the forward pointer and the definition's own
// reach, block pointer first 11, block pointer after the cross product 2 (A R A: only the j row's product is left;
// kept as a second patch); no block pointer and the i row through the forward pointer 8 (A R R); a pointer to the
// reach alone 13 (R R R); all three rows through the forward pointer 411 (A A A, but 2223 B: the pointer then lives in
// ESI across the loops), the j and k rows only 405; the product's operands swapped in the i row or in all three 2 / 2
// (same code); a second aim pointer formed just ahead of the loops for the i row 6 with the forward pointer, 2 without
// (R A A); the tail's player index folded into its lookup 2; the forward pointer assigned first with the i row through
// it 18 (R R R). Diagnostic, never kept: one to four dead initialised locals at the top 432 / 6 / 6 / 6 (the i row's
// sum order moves, its third product does not), so that product is not a symbol-count state.
// Reading of the states: a row spelled through the unit loads the reach first where the block's reach first appears
// (the i row on the 2 form, the j row when the i row reads the definition's reach) and the aim first in the rows after
// it; an i row spelled through the forward pointer loads the aim first, and when it reads the block's reach the j and
// k rows then load the reach first. Retail has all three aim first with the i row through EDI and the j and k rows
// through EBX, a state no spelling here reaches. Not kept: the own-parameter read, the two statement orders and the
// nested block are match-only forms and the best is 2, not a match. Body unchanged (127).
// M3 lane GA r133 (39 untried compiled fast trials + 1 repro across 3 batches with 0xcfc90, 0xcf040, 0x24f590, 0x185be0,
// 0xcbd50 and 0xea090 all MATCH each run, 0 caveats on 0xcf3d0; control 127 at 2229/2229 B, +0xf, al=38, mk=30; body
// unchanged): on HEAD (127), declaring the weapon-definition pointer at top scope, typing the weapon definition as a
// struct (block- or top-scoped), and testing `unit_get_player_index(unit_index) != NONE` directly all tie 127 (`RRR`);
// i-first ray sums 132 (`RRR`); top-scoped weapon-definition or +0x1b0 block pointer with the held layout leads 123
// (`RRR`) / 115 (`RAA`, same with `UNIT_GET(unit_index)->current_weapon_index` into `function_cbd50`). Clean one-lookup
// entries without volatile: non-volatile own-parameter reads (at `0xcafc0` or top), `UNIT_GET` slot + `unit_weapon_view_get`,
// and two `unit_get_player_index` calls on `unit_weapon_in_slot` all score 527..528 (`2235 B`, `unit_index` in `EDI`,
// `RAA`); `UNIT_DEFINITION_GET(unit)` + `function_cbd50` (and `unit_weapon_view_get`) with layout leads gives `ps=AAA`
// (all three ray products aim-first with `[edi]`/`[ebx+0x16c/0x170]`, 1-lookup entry without volatile) at 381 (`2219 B`,
// `g_4e0300->data` kept in `ECX`; 543 plain layout; 540 `slot` before `definition`; 353 `weapon_index` before
// `definition`; 522 `ARR` without block/forward pointers; `s_record_pool *` local for 3 or all lookups 515/570, breaking
// the `0xcbd50` fold). On the held `2` lead (repro 2 inline, 432 with named ref local, 6 without block pointer or with
// typed weapon def): i-first or aim-first ray sums 17 (`RAA`), incremental `+=` j-first 13 / i-first 8 (`RAR`),
// top-scoped weapon def 2 (`RAA`), and `UNIT_DEFINITION_GET(unit)` collapses to the same 381 (`AAA`) / 522 (`ARR`).
// Body unchanged at 127.
// M3 lane GB r142 (13 untried compiled fast trials with 0xcfc90, 0xcf040, 0x24f590, 0xcbd50 and 0xea090 all MATCH
// every run, 0 caveats; control 127 at 2229/2229 B, +0xf, 522/522 insns, al=38, ps=RRR; body unchanged): shifted
// weapon-melee substruct bases at `+0x1ac`, `+0x1a8` and `+0x1a4` all score 123 (`2229 B, al=34, ps=RAA`), + two-use
// forward pointer for `0x11d000` and `cross3f` 119 (`al=32, ps=RAA`), + forward pointer in `ray.i` 121 (`al=34,
// ps=ARR`), and `+0x1b0` substruct with `direction_scale` reading `local_67e06b + 0x1b0/+0x1b4` and forward in `ray.i`
// 130 (`al=48, ps=ARR`, because single-use scale fields do not add a CSE temp ahead of the reach load); `+0x1b0`
// substruct with `hit_seat` read after `function_cafc0` 121 (`al=40, ps=RAA`, -6 under bar and moves a read past a
// call); brace-initialized `s_damage_owner` (as in sibling `function_d03e0`) ties 127 (same code); named boarding
// parent and seat locals 129 (`RRR`); post-join `can_apply` bool 317 (`2242 B`); `case 4` `better` bool 443 (`2220 B`);
// melee switch slot-index form 407 (`2237 B`); `clamped_scale` local 333 (`2224 B`). Still BLOCKED-BY 0xcbd50
// (contributor) for the entry. Body unchanged at 127.
// M3 lane GD r83 (16 untried compiled clean single-file fast trials with all 14 peers 0xcfc90, 0xcf040, 0x24f590,
// 0xcbd50, 0xea090, 0xcafc0, 0x11d000, 0x30bf0, 0x1697c0, 0xa76b0, 0xa9260, 0xd6660, 0xbadc0 and 0x153d10 MATCH every
// run; control 127 at 2229/2229 B, +0xf, fr=0x17c, al=139, mk=30, ps=RRR; body unchanged): on HEAD (127), typed weapon
// definition with 6-bit `seat_group` bitfield and `melee[4]`, typed `melee` pointer alone, `scale < 0.0f` clamp, direct
// boarding `model_tag_index` with typed graph struct, existing `!function_138880()` at both mode checks, and nested
// `damage_index`/`!flags` guards all tie 127 (`2229 B`, identical code); `ray.k, ray.j, ray.i` / `ray.j, ray.k, ray.i`
// with the `+0x1b0` substruct 129 / 133 (`2229 B`, `ray.i` stays reach-first even when last); `short controller` +
// commuted `0.5f * field_2_3` 179 (`2233 B`); factored `case 4` biped test 466 (`2229 B`); `short` fan indices 575
// (`2284 B, fr=0x184`); `UNIT_DEFINITION_GET(unit)` + `function_cbd50` + `+0x1b0` substruct (plain layout) 545 (`2201 B`,
// `ps=AAA` with `ray.i` product moved first). On the clean `unit_weapon_in_slot` 333 entry (no `volatile`): both args
// via `unit_weapon_view_get(unit_index)` and nested damage/`!flags`/`object` guards both tie 333 (`2219 B, al=176,
// mk=36`); `unit_at_masked_index(unit_index)` on entry `unit` alone 390 (`2217 B, ps=ARR`, flipping `ray.i` to aim-first
// without a `+0x1b0` substruct); `+0x1b0` substruct + 2-use forward ptr + layout leads 528 (`2235 B, mk=21, ps=RAA`).
// Still BLOCKED-BY 0xcbd50 (contributor) / shared entry pool rank without `volatile`. Body unchanged at 127.
// M3 lane GC r87 (16 untried clean single-file fast trials with all 14 peers 0xcfc90, 0xcf040, 0x24f590, 0xcbd50,
// 0xea090, 0xcafc0, 0x11d000, 0x30bf0, 0x1697c0, 0xa76b0, 0xa9260, 0xd6660, 0xbadc0 and 0x153d10 MATCH every run,
// 0 caveats on 0xcf3d0; control 127 at 2229/2229 B, +0xf, ps=RRR; body unchanged): on HEAD (127), `+0x1b8` reach-only
// pointer 127 (`ps=RRR`), + 2-use forward ptr 130 (`ps=ARR`); `+0x1b4` height/reach substruct 123 (`ps=RAA`); `+0x1b0`
// substruct + separate reach ptr 123 (`ps=RRR`); `ray` + `collision` hoisted above `i`/`j` loops 519 (`2236 B`), `ray`
// alone 149 (`2229 B`); chained `damage.position = damage.origin = ...` and `damage.position = damage.origin` both tie
// 127. Clean 1-lookup entries (no `volatile`): `UNIT_DEFINITION_GET(unit)` + `unit_weapon_in_slot` on `unit` with
// `+0x1b0` substruct + 2-use forward ptr 543 (`2201 B, +0x6, ps=AAA`), with `+0x1b8` reach ptr 545 (`2201 B, ps=ARR`),
// via `unit_weapon_view_get(unit_index)` 333 (`2219 B, +0x7, ps=RRR`); `UNIT_DEFINITION_GET(unit)` + `function_cbd50`
// with two `unit_get_player_index` calls 390 (`2217 B, +0x6, ps=ARR`). On the held clean `115` layout lead: `+0x1b8`
// reach ptr 126 (`ps=ARR`); `+0x1b4` substruct 115 (`ps=RAA`); `+0x1b0` substruct with `ray.k/j/i` order 125 (`ps=RAR`)
// or outer `ray` 115 (`ps=RAA`). Still BLOCKED-BY 0xcbd50 (contributor) / shared entry pool rank without `volatile`.
// Body unchanged at 127.
// M3 lane 6 r323 (fast screens with 0xcfc90, 0xcf040, 0x24f590, 0x185be0, 0xcbd50 and 0xea090 MATCH each run; control
// 127 at 2229/2229 B, +0xf). Kept at 127 (the same code, byte for byte): the tail's player test through the existing
// unit_get_player_index, as 0xd03e0 and the damage report function of this file spell it, in place of that getter's
// body written out by hand (retail calls 0xbadc0 twice there, once per getter). Tried, all reverted: the tail's
// 0xd7b80 call through a two-argument inline that forwards the three NONE values and the zero 127 on main (same code),
// 333 on the one-lookup form (that form's code), 355 with the getter test as well on that form (2219 B); on the
// one-lookup form the two boarding tag indices read into locals ahead of the seat-flag test 333 (same code: the reads
// sink back into the arm, so the lookup block's candidate count does not rise). Reading re-measured on the one-lookup
// form (the weapon through unit_weapon_in_slot on the unit pointer, 333, 2219 B): the unit index's pass-2 web is entry
// 28 + weapon block 18 + tail 36 (8, 8, 8, 12) less 32 live and unreferenced = 50, the pool's is entry 28 + weapon
// block 18 + boarding lookup 14 less 15 = 45; the two share the entry, weapon-block and boarding-test terms, so the
// tail's net 19 against the boarding lookup's 14 is the whole gap, and retail's tail (the index loaded into ESI only at
// 0xceee0, into EDI for 0xa76b0 and 0xa9260 alone) is the later split that follows once the pool wins EDI. A
// forced-ranking search of 8 more decisions on that form left 333. Still BLOCKED-BY 0xcbd50's unshared lookup
// (contributor) on main and by that ranking on the one-lookup form.
// M3 lane GB r157 (57 untried clean volatile-free fast trials + 1 repro across 4 batches with all 15 matched peers
// 0xcfc90, 0xcf040, 0x24f590, 0xcbd50, 0xea090, 0xceee0, 0xcafc0, 0x11d000, 0x30bf0, 0x1697c0, 0xa76b0, 0xa9260,
// 0xd6660, 0xbadc0 and 0x153d10 MATCH every run, 0 caveats on 0xcf3d0; control 127 at 2229/2229 B, +0xf, fr=0x17c,
// ps=RRR; body unchanged): reading `definition` from `unit` while passing `UNIT_GET(unit_index)->current_weapon_index`
// to `function_cbd50` ties 127 (plain, ps=RRR) and 115 (with the held layout leads, same with `unit_weapon_view_get`,
// ps=RAA). On the 1-lookup `UNIT_DEFINITION_GET(unit)` + `function_cbd50(unit_index, unit->current_weapon_index)` base
// (repro 381, ps=AAA, `g_4e0300->data` carried): `0xcb430`-style `s_record_pool *` at top or after `0xcbd50` used for
// weapon + boarding lookups 527/527 (2235 B, folds `0xcbd50` and restores both `[reg+0x44]` reloads, but `unit_index`
// wins `EDI` and `cross3f` flips `[edi]` right; with `global_material_get` local, `!flags` first, nested hit guard, or
// `unit_at_masked_index` on entry `unit` 527/531/527/527; `unit_get_current_weapon` + layout/CFG combo 528/540);
// extending that pool local to the second seat check, `case 4`, or both beats `unit_index` at entry and folds `0xcbd50`
// without `volatile`, but spanning the fan loop strength-reduces `&pool->data` into `EBP` and spills to `fr=0x180`
// (541/541/538, 504 plain, 552 `mode == 4` first); using it on entry `definition` + weapon + boarding 525 (2219 B,
// +0xd, carries `pool->data` again; same 525 on `unit_weapon_in_slot`). Per-branch or weapon-only pool locals 540/540
// (2203 B, ps=AAA); boarding-only pool local, `unit_at_masked_index` or `unit_weapon_view_get` on weapon+boarding,
// `cross3f_staged`, `vector_scale_in_place`, or `copy_vector` on `normal` 374/374/374/374/374/373 (2219 B: all three
// ray rows match retail verbatim at `ps=AAA`, while `cross3f` flips `[edi+4/8]` right and `g_4e0300->data` stays
// carried; `copy_vector` on both or early `normal` 542/546). On HEAD / the held clean `115` layout base: nesting only
// `across`/`up`/loops after `0xcafc0` (`center` outside) ties 127 on plain HEAD (reproducing retail's interleaved
// `direction_scale` schedule) and 115 on the layout base (119 without the two-use aim pointer, 115 with
// `vector_scale_in_place`, 381 on the 1-lookup base); on `115`, `cross3f_staged`, outer-loop `+0x1b0` substruct,
// reference views for the `+0x1b0` substruct or two-use aim, boarding pool local, and named boarding parent+seat all
// tie 115 (`ps=RAA`); inner-loop `+0x1b0` substruct 119 (`ps=RRR`); two-stage transverse + `+=` ray 148 (`ps=ARA`
// without the aim pointer in `ray.i`; j/k/i order 149 `RRR`, on plain HEAD 152 `RRR`); `vector3f_add_scaled` third
// term 522 (2223 B); named weapon object 516; `copy_vector` on `normal` 134; post-fan named parent+seat+material 277.
// A `+0x1b8` reach-anchored substruct (reach at `+0` with seat byte at `+0x44`, with or without the four melee entries,
// `real const *`, negative-indexed scales, post-`0xcafc0` placement, or `center` outside) folds offset-0 reach back
// onto the weapon definition and scores 119 (`ps=RRR`; 123 without the aim pointer; 126 `ps=ARR` with aim in `ray.i`;
// 127 on plain HEAD; 527 `ps=RAA` on the pool-local 1-lookup form). Still BLOCKED-BY 0xcbd50 (contributor) / shared
// entry pool rank without `volatile`. Body unchanged at 127.
// M3 lane GA r159 (16 untried compiled clean single-file fast trials with all 15 matched peers 0xcfc90, 0xcf040,
// 0x24f590, 0xcbd50, 0xea090, 0xceee0, 0xcafc0, 0x11d000, 0x30bf0, 0x1697c0, 0xa76b0, 0xa9260, 0xd6660, 0xbadc0 and
// 0x153d10 MATCH every run, 0 caveats on 0xcf3d0; control 127 at 2229/2229 B, +0xf, fr=0x17c; body unchanged): on main,
// symmetric running sums in the three ray rows j-first 125 (2229 B, flips ray.k to aim-first without a substruct
// pointer, -2 under keep bar), i-first 132, aim-first j/i 151, aim-first i/j 153; on the held clean 115 base, running
// ray sums j-first 121 / i-first 128 (2229 B); `while` or `do/while` fan loops 511 each (2230 B); a typed four-word
// melee entry struct in the name switch ties 127 (same code); cached `case 4` object type local 479 (2209 B). On the
// clean 1-lookup entry (`UNIT_DEFINITION_GET(unit)` + `unit_weapon_in_slot`, no `volatile`): `while` or `do/while` fan
// loops 543 each (2203 B); fresh `UNIT_GET(unit_index)` for `point` 548 (2201 B), for the second seat check 384
// (2231 B, fr=0x180), or for the self-damage and cooldown tail 533 (2261 B, fr=0x180; same 533 with `function_cbd50`).
// Still BLOCKED-BY 0xcbd50 (contributor) / shared entry pool rank without `volatile`. Body unchanged at 127.
// M3 lane GB r163 (16 untried compiled clean single-file fast trials with all 15 matched peers 0xcfc90, 0xcf040,
// 0x24f590, 0xcbd50, 0xea090, 0xceee0, 0xcafc0, 0x11d000, 0x30bf0, 0x1697c0, 0xa76b0, 0xa9260, 0xd6660, 0xbadc0 and
// 0x153d10 MATCH every run, 0 caveats on 0xcf3d0; control 127 at 2229/2229 B, +0xf, fr=0x17c; body unchanged): on HEAD
// (127), existing `vector3f_negate_ab(&unit->unknown168, &damage.direction)` in HEAD's tail order and capturing
// `global_material_get(material_index.m_index)` into a `byte *` local both tie 127 (`2229 B`, identical code);
// `if`/`else if` in place of `switch (collision.type)` 155 (`2233 B`); `if`/`else` melee fallbacks 496 (`2269 B,
// fr=0x178`); ternary `controller` via `unit_get_player_index` 514 (`2229 B`); building `ray` via existing
// `vector3f_add_scaled` for the aim term alone 522 (`2223 B`), or via `direction_scale` + two `vector3f_add_scaled`
// calls 526 (`2219 B`, and 530 at `2238 B` on the held clean 115 base). On the clean 1-lookup entry
// (`UNIT_DEFINITION_GET(unit)` + `unit_weapon_in_slot`, no `volatile`): ternary `controller`, `byte *material` local,
// and nested `damage_index`/`!flags` + ternary `controller` all score 390 (`2217 B, +0x6`); `direction_scale` + two
// `vector3f_add_scaled` 472 (`2230 B`); flipped `mode == 4` if/else 538 (`2211 B`); nested `damage_index`/`!flags`
// alone and `unit_at_masked_index` on `case 4` + second seat check both 548 (`2201 B`); inverted `!function_a76b0`
// if/else 561 (`2187 B`). Still BLOCKED-BY 0xcbd50 (contributor) / shared entry pool rank without `volatile`. Body
// unchanged at 127.
// M3 lane 1 r250 (fast screens with 0xcfc90, 0xcf040, 0x24f590, 0xcbd50 and 0xea090 MATCH every run; control 127 at
// 2229/2229 B, +0xf; body unchanged): a forced-ranking search on the body found nothing under 127 (the search's best is
// 127; moving the first pick from EAX to ECX costs 560 and more). Forms: the weapon index written out like 0xceee0 (slot
// local, NONE default, `unit->weapon_object_indices[slot]` under `slot != NONE`, ahead of the weapon test) 451 (2232 B,
// +0x7); the same weapon index as one ternary at its declaration 335 (2218 B, +0x7); that with `normal` assigned after
// the NONE locals and the self-damage direction ahead of the position 529 (2235 B); `hit_type` and `hit_t` declared at
// function scope with the NONE locals 127 (same code); the ternary weapon index with one `byte *` pointer to the
// weapon's melee parameters at +0x1b0 for the seat byte, both half extents and the reach 358 (2218 B); the melee table's
// damage and self-damage indices read in each switch arm (no `melee` pointer) 540 (2251 B). Still BLOCKED-BY 0xcbd50
// (contributor) for the entry. Body unchanged at 127.
// M3 lane GB r168 (8 compiled untried clean single-file fast trials with all 15 matched peers 0xcfc90, 0xcf040,
// 0x24f590, 0xcbd50, 0xea090, 0xceee0, 0xcafc0, 0x11d000, 0x30bf0, 0x1697c0, 0xa76b0, 0xa9260, 0xd6660, 0xbadc0 and
// 0x153d10 MATCH every run, 0 caveats on 0xcf3d0; control 127 at 2229/2229 B, +0xf, fr=0x17c, ps=RRR, al=139, mk=30;
// body unchanged): on plain main, existing `vector_scale_in_place` on `across` and `up` ties 127 (`2229 B`, identical
// code); `damage.position`, `damage.direction` (direct or via existing `vector3f_negate_ab`), `damage.origin` both
// score 129 (`2229 B, mk=26`, matching the `0x144`/`0x148` direction stores while swapping `0x128`/`0x134`, confirming
// retail's `origin`/`direction`/`position` order); asymmetric ray (`ray.i` i-first, `ray.j`/`ray.k` j-first) directly
// or via existing `vector3f_assign` both 132 (`2229 B, ps=RRR`), and with a `vector3f const *` aim pointer for
// `0x11d000`, `cross3f` and `ray.i` 130 (`2229 B, ps=ARR, mk=28`). On the clean 1-lookup `UNIT_DEFINITION_GET(unit)` +
// `unit_weapon_in_slot` entry (no `volatile`): asymmetric `vector3f_assign` ray + `position`/`direction`/`origin` 395
// (`2217 B, +0x6, ps=ARR`); moving `s_unit_melee_hit` setup inside the seat/`!flags` guard 538 (`2211 B, +0x6,
// ps=ARR`). Still BLOCKED-BY 0xcbd50 (contributor) / shared entry pool rank without `volatile`. Body unchanged at 127.
// M3 lane 15 r239 (fast screens with 0xcfc90, 0xcf040, 0x24f590, 0xcbd50 and 0xea090, MATCH each run; control 127).
// Besides the entry, retail interleaves the across and up half-extent products before it stores across, where ours
// stores across first, and the entry's initialiser stores come in another order. Forms: the start point and normal
// declared after the NONE locals 127; the material declared after them 127; the seat byte ahead of the hit index 127;
// the normal ahead of the start point 127 (the same code each); the 0xcbd50 lookup declared ahead of the definition
// lookup 358 (+0x0, 2232 B). Still BLOCKED-BY 0xcbd50 (contributor) for the entry. Body unchanged at 127.
// @retail 0xcf3d0
void __stdcall function_cf3d0(long unit_index, long name, byte flags, real scale)
{
	s_unit *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	long weapon_index = function_cbd50(unit_index, unit->current_weapon_index);
	c_type_47f957 material_index(g_47d8e0);
	point3f point = unit->position;
	vector3f normal = *g_4687b0;
	long hit_index = NONE;
	char hit_seat = 3;
	long self_damage_index = NONE;
	short surface_type = NONE;
	long surface_a = NONE;
	long surface_b = NONE;
	long damage_index = NONE;

	if (weapon_index != NONE)
	{
		byte *local_67e06b = UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		short hit_type = NONE;
		real hit_t;
		point3f center;
		vector3f across;
		vector3f up;

		hit_seat = local_67e06b[0x1fc] & 0x3f;
		function_cafc0(unit_index, &center);
		function_30bf0(function_11d000(&unit->unknown168, &across));
		cross3f(&unit->unknown168, &across, &up);
		direction_scale(&across, *(real *)(local_67e06b + 0x1b0) * 0.5f, &across);
		direction_scale(&up, *(real *)(local_67e06b + 0x1b4) * 0.5f, &up);
		for (long i = -2; i <= 2; i++)
		{
			for (long j = -2; j <= 2; j++)
			{
				vector3f ray;
				s_unit_melee_collision collision;

				ray.i = (real)j * up.i + (real)i * across.i + unit->unknown168.i * *(real *)(local_67e06b + 0x1b8);
				ray.j = (real)j * up.j + (real)i * across.j + unit->unknown168.j * *(real *)(local_67e06b + 0x1b8);
				ray.k = (real)j * up.k + (real)i * across.k + unit->unknown168.k * *(real *)(local_67e06b + 0x1b8);
				if (!function_1697c0(0x2480000f, &center, &ray, unit_index, NONE, (s_collision_result_1697c0 *)&collision))
				{
					continue;
				}
				point = collision.point;
				normal = collision.normal;
				switch (collision.type)
				{
				case 1:
				case 3:
					if (hit_index == NONE)
					{
						material_index = collision.material_type;
						if (collision.bsp_surface_flags[0] & 8)
						{
							surface_type = collision.bsp_surface_flags[1];
							surface_a = collision.unknown3c;
							surface_b = collision.bsp_surface_reference[1];
						}
					}
					break;
				case 4:
				{
					long object_index = collision.object_index;
					s_unit *object = UNIT_GET(object_index);

					if (object->type == 2 && object->parent_index != NONE)
					{
						object_index = object->parent_index;
						object = UNIT_GET(object_index);
					}
					if (hit_index == NONE || (object->type == 0 && hit_type == 0 && hit_t > collision.t) ||
						(object->type == 0 && hit_type != 0))
					{
						hit_index = object_index;
						hit_type = (char)object->type;
						material_index = collision.material_type;
						hit_t = collision.t;
					}
					break;
				}
				}
			}
		}
		byte *melee = 0;
		switch (name)
		{
		case 0x500000a:
		case 0xc000073:
		case 0xe000607:
		case 0xe000608:
		case 0xe000609:
		case 0xe00060a:
			melee = local_67e06b + 0x1bc;
			break;
		case 0xc000075:
			melee = local_67e06b + 0x1cc;
			break;
		case 0xc000077:
			melee = local_67e06b + 0x1dc;
			break;
		case 0xb0005b2:
		case 0x140005b3:
			melee = local_67e06b + 0x1ec;
			break;
		}
		if (melee)
		{
			damage_index = *(long *)(melee + 4);
			self_damage_index = *(long *)(melee + 0xc);
		}
		if (damage_index == NONE)
		{
			damage_index = *(long *)(local_67e06b + 0x190);
		}
		if (self_damage_index == NONE)
		{
			self_damage_index = *(long *)(local_67e06b + 0x198);
		}
		if (damage_index == NONE)
		{
			damage_index = definition->unit.melee_damage.tag_index;
		}
	}
	else
	{
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_definition *parent_definition = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index));
			if (TEST_FIELD_BIT(UNIT_SEATS((byte *)parent_definition)[unit->parent_seat_index].flags.bit11))
			{
				hit_index = unit->parent_index;
				damage_index = definition->unit.boarding_melee.boarding_melee_damage.tag_index;
				self_damage_index = definition->unit.boarding_melee.boarding_melee_response.tag_index;
				long graph_index = parent_definition->object.model_tag_index;
				if (graph_index != NONE)
				{
					byte *graph = g_4e3b44[graph_index & 0xffff].bytes;

					if (*(long *)(graph + 0x60))
					{
						material_index = c_type_47f957(*(short *)(*(byte **)(graph + 0x64) + 0xce));
					}
				}
			}
		}
	}
	if (damage_index != NONE && (hit_index != NONE || surface_type != NONE))
	{
		s_unit_melee_hit hit;

		hit.object_index = hit_index;
		hit.unknown04 = surface_type;
		hit.unknown08 = surface_a;
		hit.unknown0c = surface_b;
		hit.material_index = material_index.m_index;
		/* the header types this byte as a bool, but retail stores the seat group byte unchanged */
		*(char *)&hit.unknown18 = hit_seat;
		hit.unknown14 = 0.0f > scale ? 0.0f : (scale > 1.0f ? 1.0f : scale);
		if ((unit->parent_index == NONE || unit->parent_seat_index == NONE ||
			TEST_FIELD_BIT(UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index].flags.bit11)) && !flags)
		{
			if (function_a76b0(unit_index, 0))
			{
				function_a9260(unit_index, &hit, damage_index);
			}
			else if (g_4e6948->mode != 4)
			{
				function_cfc90(unit_index, damage_index, &hit);
			}
		}
	}
	if (global_material_get(material_index.m_index))
	{
		function_ceee0(unit_index, damage_index, material_index, &point, &normal);
		if (self_damage_index != NONE)
		{
			s_type_1e6529 damage;

			damage.material_index = NONE;
			function_d6660(&damage, self_damage_index);
			damage.flags |= 8;
			damage.origin = unit->unknown030;
			damage.position = unit->unknown030;
			damage.direction.i = 0.0f - unit->unknown168.i;
			damage.direction.j = 0.0f - unit->unknown168.j;
			damage.direction.k = 0.0f - unit->unknown168.k;
			if (g_4e6948->mode != 4)
			{
				function_d7b80(&damage, unit_index, NONE, NONE, NONE, 0);
			}
			else
			{
				if (unit_get_player_index(unit_index) != NONE)
				{
					long player_index = unit_get_player_index(unit_index);
					long controller = *(short *)((byte *)g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x28);

					if (controller != NONE)
					{
						s_damage_owner owner;

						owner.player_index = NONE;
						owner.object_index = NONE;
						owner.team = NONE;
						owner.unknown0a = 0;
						function_153d10(controller, self_damage_index, &owner, &damage.direction, 0, 1.0f, 1.0f, 0);
					}
				}
			}
		}
	}
	if (unit->unknown13c != NONE)
	{
		byte *player = (byte *)g_4e8c24->data + (unit->unknown13c & 0xffff) * 0x21c;

		player[0x40] = (byte)unit_round(g_510c54->field_2_3 * 0.5f);
	}
}

/* the unit object type's definition: its datum size and the callbacks it
   dispatches to (only this file's callbacks are filled in) */
struct s_unit_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short unknown0a;
	long unknown0c;
	void *functions[29];
	void *parent;
	void *self;
	byte unknown8c[0xc8 - 0x8c];
};

void __stdcall function_d0980(long object_index);
void __stdcall function_112070(long unit_index, dword const *node_mask, long node_count,
	real_quaternion_transform *transforms);
void __stdcall function_112dc0(long unit_index, transform4x3f *matrix);
void __stdcall function_1130f0(long unit_index, long node_count, transform4x3f *nodes);
void __stdcall function_114710(long arg_0, long arg_1, long arg_2);
void __stdcall function_72c70(dword value);
struct s_object_type_definition_0bb760;
extern s_object_type_definition_0bb760 g_4678e8;

/* empty three-argument stdcall stub folded with the library's 0x2dae30
   (`ret 0xc`) in retail */
void __stdcall function_2dae30(long arg_0, long arg_1, long arg_2)
{
}

extern s_unit_type_definition_view g_4679b0;
s_unit_type_definition_view g_4679b0 =
{
	"unit",
	'unit',
	0x348,
	NONE,
	NONE,
	{
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, (void *)function_c4410,
		NULL, NULL, (void *)function_c4820, (void *)function_c4880,
		(void *)function_c6b30, NULL, NULL, (void *)function_c6b90,
		NULL, (void *)function_d0980, (void *)function_ced30, (void *)function_ceea0,
		(void *)function_2dae30, NULL, NULL, (void *)function_112070,
		(void *)function_112dc0, (void *)function_1130f0, NULL, (void *)function_114710,
		(void *)function_72c70
	},
	&g_4678e8,
	&g_4679b0
};
