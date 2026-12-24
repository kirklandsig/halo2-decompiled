// @flags /O2 /Ob1 /arch:SSE /Gr
/* DAMAGE.CPP: object damage */

#include "unknown_11c920.h"
#include "player_queries.h"
#include "bit_vector.h"
#include "globals.h"
#include "data_array.h"
#include "unknown_0259d0.h"
#include "effects.h"
#include "object_tag_definitions.h"
#include "units.h"
#include "object_markers.h"
#include "object_queries.h"
#include "unknown_1dee50.h"
#include "vector_products.h"
#include "bit_vector.h"
#include "unknown_1e1f20.h"
#include "impacts.h"
#include "unit_requests.h"
#include <math.h>
#include <string.h>

typedef long string_handle;

/* a tag block: a count and the elements' address */
template <typename t_element>
struct s_tag_block_of
{
	long count;
	t_element *elements;
};

/* the damage table (the game globals' at +0xd4): per damage group, the
   multiplier each armor type applies */
struct s_armor_modifier
{
	string_handle armor;
	real multiplier;
};

struct s_damage_group
{
	string_handle name;
	s_tag_block_of<s_armor_modifier> armor_modifiers;
};

struct s_damage_table
{
	s_tag_block_of<s_damage_group> damage_groups;
};

/* the object fields the damage code reads (g_4e0300 holds 12 byte headers
   with the object at +8) */
/* an object's damage flags, at +0x10a */
struct s_damage_object_flags
{
	word unknown0 : 1;
	word shield_damaged : 1;
	word body_depleted : 1;
	word shield_depleted : 1;
	word shield_double_charged : 1;
	word unknown5 : 1;
	word unknown6 : 1;
	word unknown7 : 1;
	word body_recharging : 1;
	word shield_recharging : 1;
	word unknown10 : 1;
	word unknown11 : 1;
	word unknown12 : 1;
	word unknown13 : 1;
	word unknown14 : 1;
};

/* the bit numbers of those flags in the word that holds them */
enum e_damage_object_flag
{
	_damage_object_flag_shield_damaged_bit = 1,
	_damage_object_flag_shield_depleted_bit = 3,
	_damage_object_flag_shield_double_charged_bit = 4,
	_damage_object_flag_unknown5_bit = 5,
	_damage_object_flag_unknown6_bit = 6,
	_damage_object_flag_body_recharging_bit = 8,
	_damage_object_flag_shield_recharging_bit = 9,
	_damage_object_flag_unknown10_bit = 10,
	_damage_object_flag_unknown13_bit = 13
};

struct s_damage_object
{
	long tag_index;
	union
	{
		byte unknown04[4];
		struct
		{
			dword unknown0 : 26;
			dword permutation_child : 1;
			dword : 5;
		} flags04;
	};
	byte unknown08[4];
	long next_object_index;
	long first_child_object_index;
	long parent_object_index;
	byte unknown18[0x30 - 0x18];
	point3f field_x221477;
	real field_xae9109;
	byte unknown40[0xaa - 0x40];
	byte type;
	byte unknownab[0xb4 - 0xab];
	long node_index;
	byte unknownb8[0xc2 - 0xb8];
	short owner_team;
	long owner_player_index;
	long owner_object_index;
	byte unknowncc[0xd4 - 0xcc];
	long unknownd4;
	byte unknownd8[0xe0 - 0xd8];
	word unknowne0;
	word unknowne2;
	real maximum_body_vitality;
	real maximum_shield_vitality;
	real body_vitality;
	real shield_vitality;
	real unknownf4;
	real unknownf8;
	real unknownfc;
	real unknown100;
	short shield_stun_ticks;
	short body_stun_ticks;
	byte unknown108;
	byte unknown109;
	union
	{
		s_damage_object_flags damage_flags;
		word damage_flags_word;
	};
	byte unknown10c[0x120 - 0x10c];
	short region_states_size;
	short region_states_offset;
	byte unknown124[0x12c - 0x124];
	long unknown12c;
	byte unknown130[0x138 - 0x130];
	short team;
	byte unknown13a[2];
	long player_index;
	byte unknown140[0x168 - 0x140];
	vector3f unknown168;
	byte unknown174[0x1fc - 0x174];
	short unknown1fc;
	byte unknown1fe[0x248 - 0x1fe];
	long unknown248;
};

struct s_damage_object_header
{
	byte unknown00[8];
	s_damage_object *object;
};

#define DAMAGE_OBJECT(index) (((s_damage_object_header *)g_4e0300->data)[(index) & 0xffff].object)

/* who is responsible for damage */
struct s_damage_owner
{
	long player_index;
	long object_index;
	short team;
	short unknown0a;
};

/* a damage event (0x88 bytes) */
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
	c_type_47f957 unknown7c; /* the material; constructed NONE, the store retail has ahead of each 0xd6660 call */
	short unknown7e;
	byte unknown80[4];
#if GAME_BUILD
	/* the kind of damage in the low 6 bits, two flags above them: the console copies this byte whole, where another
	   compiler may copy a bool's lowest bit alone */
	byte unknown84;
#else
	bool unknown84;
#endif
	byte unknown85[3];
};

extern short g_47d8e0;

extern s_damage_owner const g_440564 = { NONE, NONE, NONE };
s_damage_owner const *g_467420 = &g_440564;

struct s_damage_info;

/* what damaging an object collects (0x34 bytes; function_d7b80's
   per-object state, passed down to the shield, body and region code) */
struct s_damage_region_accumulator
{
	void *unknown00;
	s_damage_info *field_4_2;
	short unknown08;
	byte unknown0a[2];
	long unknown0c;
	long unknown10;
	long unknown14;
	real unknown18;
	real damage;
	real shield_damage;
	real unknown24;
	real unknown28;
	short unknown2c;
	short unknown2e;
	dword flags;
};

/* the damage definition (a jpt! tag's fields from +0x10) */
struct s_damage_effect_definition
{
	short side_effect;
	short category;
	dword flags;
	byte unknown08[0x40 - 0x8];
	string_handle damage_group;
	string_handle damage_group_b;
};

/* the damage effect tag up to its definition */
struct s_damage_effect_tag
{
	byte unknown00[0x10];
	s_damage_effect_definition definition;
};

/* a damage info region (0x38 bytes) */
/* a damage info region's permutation (0x50 bytes) */
struct s_damage_info_permutation
{
	short unknown00;
	word unknown02;
	dword flags;
	real unknown08;
	byte unknown0c[4];
	long unknown10;
	byte unknown14[4];
	long unknown18;
	byte unknown1c[4];
	short unknown20;
	short unknown22;
	long unknown24;
	long unknown28;
	real delay;
	byte unknown30[4];
	long effect_index;
	long unknown38;
	string_handle unknown3c;
	string_handle unknown40;
	real skip_chance;
	string_handle unknown48;
	real body_threshold;
};

struct s_damage_info_region
{
	string_handle name;
	dword flags;
	real vitality;
	long permutation_count;
	s_damage_info_permutation *permutations;
	byte unknown14[0x24 - 0x14];
	real damage_level_delay;
	byte unknown28[0x34 - 0x28];
	short unknown34;
	byte unknown36[2];
};

/* an object's per-region damage state (8 bytes, at object + object->+0x122) */
struct s_object_region_state
{
	word destroyed_permutations;
	byte unknown02;
	byte unknown03;
	union
	{
		word pending;
		struct
		{
			word pending_permutation : 3;
			word pending_ticks : 13;
		};
	};
	short damage_level_ticks;
};

struct s_damage_info
{
	dword flags;
	byte unknown04[4];
	short default_region_index;
	byte unknown0a[7];
	byte unknown11;
	byte unknown12[0x2c - 0x12];
	real body_stun_damage_threshold;
	real body_stun_time;
	byte unknown34[0x94 - 0x34];
	real shield_stun_damage_threshold;
	real shield_stun_time;
	byte unknown9c[4];
	real shield_damaged_threshold;
	byte unknowna4[4];
	long shield_damaged_effect;
	byte unknownac[0xbc - 0xac];
	long region_count;
	s_damage_info_region *regions;
	long unknownc4;
	byte *unknownc8;
	c_type_47f957 shield_material;
	short unknownce;
	byte unknownd0[8];
	long unknownd8;
	byte *unknowndc;
	long unknowne0;
	byte *unknowne4;
};

/* the object child iterator (unknown_0d0690.cpp) */
struct s_object_child_iterator
{
	long root;
	long current;
	long next;
	long child_value;
	long child_index;
	short child_short;
};

struct s_object;
s_object *function_badc0(long object_index, dword type_mask);
bool function_1df560(short team_a, short team_b);

/* the object header data's elements (g_4e0300, 12 bytes) */
struct s_damage_object_datum
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	s_damage_object *object;
};

/* the object definition tag fields read here */
struct s_damage_object_definition
{
	byte unknown00[0xbc];
	struct
	{
		dword unknown0 : 1;
		dword can_be_instant_killed : 1;
	} flags;
};

/* the damage definition tag (jpt!) fields read here */
struct s_damage_definition
{
	real minimum_radius;
	real radius04;
	byte unknown08[4];
	dword flags0c;
	byte unknown10[4];
	dword flags14;
	real ray_spread;
	byte unknown1c[0x28 - 0x1c];
	real cone_inner_angle;
	real cone_outer_angle;
	byte unknown30[0x44 - 0x30];
	real unknown44;
	real unknown48;
	real unknown4c;
	byte unknown50[0x58 - 0x50];
	real radius58;
	byte unknown5c[0x64 - 0x5c];
	real player_radius;
	real radius68;
};

/* the players (g_4e8c24, 0x21c byte elements): the unit at +0x2c */
struct s_damage_player
{
	byte unknown00[0x2c];
	long unit_index;
};

#ifndef MAX
#define MAX(a,b) ((a)>(b)?(a):(b))
#endif
#ifndef MIN
#define MIN(a,b) ((a)>(b)?(b):(a))
#endif
#ifndef CEILING
#define CEILING(n,ceiling) ((n)>(ceiling)?(ceiling):(n))
#endif
#ifndef FLOOR
#define FLOOR(n,floor) ((n)<(floor)?(floor):(n))
#endif
#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : CEILING((n),(ceiling)))
#endif

enum
{
	k_maximum_area_of_effect_objects = 64
};

real function_1e9700(short row);
real function_259a0(dword *seed);

bool function_d0690(s_object_child_iterator *iterator);
void function_d0620(s_object_child_iterator *iterator, long object_index);
void function_b7360(long object_index);
void __stdcall function_b8540(long a);
void function_b8b70(long object_index);
/* function_dbc80 stays declared ahead of function_dbfb0: link-time code generation walks 0xd6800's callees in
   this order, and 0x1c4040, 0x146bf0 and 0x1c51c0 match only with it (see 0x1c4040's comment). __stdcall is
   retail's convention for it: every caller pushes the three arguments and it returns with `ret 0xc` */
void __stdcall function_dbc80(long object_index, short section_mask_a, short section_mask_b);
void function_dbfb0(long object_index, s_damage_owner const *owner, bool a, bool b, bool c);
void __stdcall function_dae60(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_region_accumulator *accumulator);
void __stdcall function_da110(long permutation_index, s_damage_info *info, long object_index, s_damage_owner const *owner,
	long region_index, s_damage_region_accumulator *accumulator);
void function_d9d60(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool at_marker);
void function_ba690(long object_index, long *state_count, byte **states, long *a, long *b);
void function_a8360(long object_index, long region_index, long permutation_index, long a);
void __stdcall function_d7b80(s_type_1e6529 *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14);
struct s_damage_report;
void function_d9640(s_damage_report const *report, long object_index);
void __stdcall function_e6460(long object_index);
long function_176780(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b, point3f const *origin, vector3f const *direction);
void __stdcall function_ba7f0(long object_index, long a, long b, long c);
short __stdcall function_bb050(long a, dword type_mask, void const *location, point3f const *position, real radius,
	long *objects, short maximum_count);
void __stdcall function_d74e0(s_type_1e6529 *data, long object_index, bool child);
real function_30bf0(vector3f *v);
void function_baff0(long object_index, point3f const *origin, point3f *arg_149545, vector3f *normal);
bool function_d6f90(long object_index, point3f const *point, s_type_1e6529 const *data);
long unit_get_player_index(long unit_index);
void __stdcall function_153d10(long team, long definition_index, void *a, void *b, long c, real d, real e, bool f);
bool function_d74b0(byte const *owner);

void __stdcall function_184250(s_type_1e6529 const *data);

long function_d5b60(long object_index);
real function_1e9720(short kind, short team);
bool function_108fd0(long object_index);
void function_b58c0(long index, dword mask);
void function_a7a30(long object_index, dword mask);

typedef long (__stdcall *t_bsearch_compare_function)(const void *, const void *, const void *);
long function_13ddd0(const void *key, const void *base, long count, long element_size, t_bsearch_compare_function compare, const void *context);
long __stdcall cache_tag_group_compare(void const *a, void const *b, void const *context);

// @retail 0xd5bc0
real function_d5bc0(string_handle group_a, string_handle group_b, string_handle armor_a, string_handle armor_b)
{
	s_damage_table *table = g_4e034c->damage_table;
	real result = 1.0f;
	string_handle groups[2] = { group_a, group_b };
	string_handle armors[2] = { armor_a, armor_b };

	for (dword i = 0; i < 2; i++)
	{
		string_handle group_key = groups[i];
		long group_index = function_13ddd0(&group_key, table->damage_groups.elements, table->damage_groups.count,
			sizeof(s_damage_group), cache_tag_group_compare, NULL);

		if (group_index == NONE)
			continue;

		s_damage_group *group = &table->damage_groups.elements[group_index];
		for (dword j = 0; j < 2; j++)
		{
			string_handle armor_key = armors[j];
			long modifier_index = function_13ddd0(&armor_key, group->armor_modifiers.elements, group->armor_modifiers.count,
				sizeof(s_armor_modifier), cache_tag_group_compare, NULL);

			if (modifier_index != NONE)
				result *= group->armor_modifiers.elements[modifier_index].multiplier;
		}
	}
	return result;
}

/* inline: retail inlines it into function_b7b40 (src/unknown_0b7b40.cpp) and calls it everywhere else; this file is
   built /Ob1, so without the keyword it is no candidate */
// @retail 0xd5c90
inline void function_d5c90(long object_index, real *body_vitality, real *shield_vitality)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	byte *field_4_2 = (byte *)function_d5b60(object_index);
	real maximum_body = 0.0f;
	real maximum_shield = 0.0f;

	if (field_4_2)
	{
		maximum_body = *(real *)(field_4_2 + 0x28);
		maximum_shield = *(real *)(field_4_2 + 0x8c);
	}
	if (body_vitality)
		maximum_body = *body_vitality;
	if (shield_vitality)
		maximum_shield = *shield_vitality;

	object->maximum_body_vitality = maximum_body;
	object->maximum_shield_vitality = maximum_shield;
	object->body_vitality = maximum_body > 0.0f ? 1.0f : 0.0f;
	object->shield_vitality = maximum_shield > 0.0f ? 1.0f : 0.0f;
}

// @retail 0xd5d20
real function_d5d20(long object_index, bool ignore_difficulty)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real result = object->maximum_body_vitality;

	if (!ignore_difficulty && ((1 << object->type) & 3))
	{
		/* a short local: retail sign-extends it into eax and copies it to ecx */
		short team = object->team;
		result = function_1e9720(1, team) * result;
	}
	return result;
}

// @retail 0xd5d80
real function_d5d80(long object_index, bool ignore_difficulty)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real result = object->maximum_shield_vitality;

	if (!ignore_difficulty && ((1 << object->type) & 3))
	{
		short team = object->team;
		result = function_1e9720(2, team) * result;
	}
	return result;
}

/* the material word is stored through a pointer to its field: as a plain field store the NONE
   constant is scheduled ahead of that store (retail stores it first, then loads the bsp index) */
// score 3 (was 3): with the callers' image, only the schedule differs: ours puts `or eax, -1` right after the
// load of g_47d8e0 (before that value's store at +0x7c); retail stores it first, loads g_4686c4, then does the
// `or`. Tried: unknown22 assigned right after unknown7c (11), g_4686c4 in a local (3, same code), both globals
// in locals (28), team/player/object order swapped (5), unknown7c before definition_index (7), chained 1.0f
// stores (5). A one-function check scores this differently (5); judge it on the 515-source set.
// Also tried: +0x1c typed as s_location (3), the owner copied from the const NONE owner (42), unknown18 before
// the location (7), `player_index = object_index = NONE` (3), `unknown1c = unknown14 = NONE` (3). The alias status
// of both globals is retail's (g_47d8e0 address-taken there too, g_4686c4 not), so only the scheduler is left.
// M272: complete long/short/both sentinel chains 9/14/18 fast; adjacent byte clear alone/with long
// chain 18/18 fast (unchanged reduced preview 5 versus full 3). Short chain plus byte clear: Wine hang;
// remaining two prepared forms not run. Original body restored; the full-image OR schedule remains.
// R75: second global read after definition/before memset 3/3; both globals read early together 3; owner pointer 3;
// mutable/const owner aggregate 54/54; aggregate member reads 3; definition parameter through its address 3.
// Round 307: clear result reused 3; zero event aggregate copy 79; owner long/complete
// payload memset 36/36; individual long/short sentinel memsets 3/3;
// owner longs plus long sentinels 36; complete owner plus remaining sentinel memsets 35.
// P422: Complete zero-clear partitions at flags/owner/handle/location/vector/scale/
// material/tail boundaries 34/43/55/63/66/45/50/41, 111-133/104 bytes.
// NOT kept: split bulk clearing adds stores or another clear and lengthens native code.
// MiniMax G (11-12): no new form, no lower score (3): nothing new this round; ours still materialises `or eax,-1` right after the
// load of g_47d8e0 where retail stores that word at +0x7c first, loads g_4686c4 and only then materialises
// the sentinel.
// MiniMax G (11-12): no new form, no lower score (3): ours materialises `or eax, -1` right after the load of
// g_47d8e0, where retail stores that word at +0x7c first and only then loads g_4686c4 and does the `or`; the
// assignment orders around the sentinel stores and a local for either global leave the same schedule.
// MiniMax A (11-12, run 63): no new form, no lower score (3); the unknown18 assignment moved above the unknown22
// one is 5, and the two global loads stay where they are, so the constant's place is still the only difference.
// MiniMax A (11-12, run 62): no new form, no lower score (3); the owner.object_index assignment moved below the
// unknown22 assignment 12, the permuter on this function was stopped before it produced a try, and `or eax, -1`
// still comes right after the load of g_47d8e0 where retail stores that word at +0x7c first, loads g_4686c4 and
// only then materialises the constant.
// MiniMax H (11-12): no new form, no lower score (3): the `or eax,-1` still comes before the word store of g_47d8e0 where retail stores that word first, loads g_4686c4 and only then materialises the sentinel; a permuter run over this body was stopped before it printed a baseline.
// MiniMax C (11-09): no new form, no lower score (3); a 300 s permuter run (24 tries) found nothing lower.
// MiniMax E (11-09): no new form, no lower score (3); the `or eax, -1` still comes right after the load of g_47d8e0, where retail stores that word at +0x7c first, loads g_4686c4 and only then does the `or`.
// MiniMax D (11-06, run 49): no new form, no lower score (3); the `or eax, -1` still comes right after the load of g_47d8e0, retail stores that value at +0x7c first, loads g_4686c4 and only then does the `or`.
// MiniMax A (11-04, run 41): no new form, no lower score (3); the permuter on this function was stopped by the
// harness before it produced a try, and only the `or eax, -1` schedule against the two global loads is left.
// MiniMax B (11-06, run 42): no new form and no lower score (3); retail stores the g_47d8e0 word at +0x7c, then
// loads g_4686c4 and only then materialises `or eax, -1`; ours materialises the -1 right after the
// definition-index store, so the constant sits two instructions early.
// Round 163 (m3 lane 8, plain; the fast check carries a CAVEAT here): the +0x7c store as the existing material-type
// class (callers clear +0x7c to NONE as a default constructor would) built from the global 3 (same code); the same as an
// aggregate copy of the global viewed as that type 3; as an unsigned 16-bit copy 3; a barrier after the definition
// store (diagnostic) 12 (the 1.0 load sinks and `or eax, -1` still fills the load slot); the owner's three NONE stores
// through a forced-inline helper 3. Ours fills the 16-bit load's latency with the `or`; retail stores right after it.
// Also round 163 (plain): `data = (s_type_1e6529 *)memset(...)` 3 (same code); the +0x7e NONE store moved up beside +0x7c 15;
// the +0x84 field typed `byte` and cleared with 0 3 (same code).
// M3 lane 2 r85 (plain): the +0x7c copy after the +0x22 store 12 (the bsp load hoists above the definition store);
// a two-byte memcpy from the global 3 (same code); the definition store last 17 (105 bytes, `mov eax, -1`); the +0x7c
// copy after the owner's three stores 7 (the global load then waits for those stores: it may alias); the owner in
// declaration order (player, object, team) 5. The reduced (--fast) image hoists the g_47d8e0 load above the
// definition store (not address-taken there), so judge this body only with the plain check.
// M3 lane 13 r98 (plain): the +0x1c/+0x20/+0x22 stores through an inline location-reset helper (leaf, cluster,
// bsp) 3 (same code); `short bsp_index = g_4686c4;` right after the +0x7c copy 3 (same code); the +0x7c copy moved
// down beside the +0x7e store 16 (the bsp load then hoists above the definition store); the location as an
// initialised `s_location` local copied in 46 (119 bytes). Diagnostics: one to seven unused `long` locals 3 each
// (no phase effect); the body through a mirror of the event type without the +4 byte/dword overlay 3 (same code).
// Round 168 (m3 lane 7, plain): unknown14 ahead of the owner's three stores 7; the three 1.0f stores ahead of the +0x7c
// copy 37 (119 bytes); the +0x84 clear ahead of the +0x7e store 5; the location's cluster cleared before its leaf 5; the
// +0x7e store ahead of the three 1.0f stores 7; the +0x7e store right after the owner's team 3 (same code: still stored
// last). Diagnostic (reverted): g_4686c4 read through a pointer to it (address taken) 9: its load then waits for every
// store ahead of +0x22, so retail does not treat it as aliased; its load sits right after the +0x7c store, held only by CX.
// M3 lane 14 r104 (fast with 0xd8cb0 in the set, which reproduces the full build here; a single-address fast image hoists the
// g_47d8e0 load above the definition store): unknown18 ahead of the +0x22 copy 5; unknown14 after the location stores 7; the
// owner's team stored first 6; unknown18 after the three 1.0f stores 7; the +0x22 copy ahead of the leaf and cluster stores 6. Each
// moves only the stores (they follow source order); `or eax, -1` stays right after the g_47d8e0 load.
// M3 lane 3 r273 (fast, and a one-object link-time screen that reproduces this listing): every NONE written `-1` 3; the word
// fields as `(short)NONE` 3; screen: `(short)0xffff`, `0xffff`, `-1` for the word fields, `0xffffffff` for the owner object, the
// memset size as 0x88, the +0x7c copy as a word copy, with a cast or through a `long` local, the definition index through a
// local, 3 each (same code). Diagnostic bodies with stores removed: one NONE store before the +0x22 copy and at most one after
// it gives retail's order; two before it, or three in all, gives ours, so the `or` takes the slot because eight stores use it.
// M3 lane 11 r126 (fast with 0xd8cb0): the owner copied from the default-owner pointer (`*g_467420`) 49 (121 B); the owner,
// unknown14 and the leaf/cluster NONEs as two chained assignments in store order 3 (same code); the material global read into
// a short local ahead of the memset 28 (105 B, the bsp load then hoists above the definition store); the same local read
// after the memset, ahead of the definition store 7 (the material takes EAX and `or` lands after the bsp load as retail,
// but the definition goes through ECX); the material global's extern declared just above this function 3 (same code).
// @retail 0xd6660
void function_d6660(s_type_1e6529 *data, long definition_index)
{
	memset(data, 0, sizeof(*data));
	data->definition_index = definition_index;
	short *material = &data->unknown7c.m_index;
	*material = g_47d8e0;
	data->owner.object_index = NONE;
	data->owner.player_index = NONE;
	data->owner.team = NONE;
	data->unknown14 = NONE;
	data->unknown1c = NONE;
	data->unknown20 = NONE;
	data->unknown22 = g_4686c4;
	data->unknown18 = NONE;
	data->unknown54 = 1.0f;
	data->unknown58 = 1.0f;
	data->unknown5c = 1.0f;
	data->unknown7e = NONE;
	data->unknown84 = false;
}

// @retail 0xd6790
bool function_d6790(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (!TEST_FIELD_BIT(object->damage_flags.body_depleted) && object->body_vitality < 1.0f)
	{
		object->body_vitality = 1.0f;
		s_damage_object *damage = DAMAGE_OBJECT(object_index);
		if (damage->unknownd4 != NONE)
			function_b58c0(damage->unknownd4, 0x40);
		result = true;
	}
	return result;
}

// @retail 0xd6af0
bool function_d6af0(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = object->shield_vitality <= 1.0f;

	if (result)
	{
		object->damage_flags.shield_double_charged = true;
		if (object->shield_vitality == 0.0f)
			object->shield_vitality = 0.01f;
		object->shield_stun_ticks = 0;
	}
	return result;
}

// @retail 0xd6b60
void __stdcall function_d6b60(long object_index)
{
	long child_index = DAMAGE_OBJECT(object_index)->first_child_object_index;

	while (child_index != NONE)
	{
		long next_index = DAMAGE_OBJECT(child_index)->next_object_index;

		if (!function_108fd0(child_index))
			function_d6b60(child_index);
		child_index = next_index;
	}
}

/* who an object's damage is credited to */
// @retail 0xd66d0
void __stdcall object_get_damage_owner(long object_index, s_damage_owner *owner)
{
	if (object_index != NONE)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);

		if ((1 << object->type) & 3)
		{
			if (object->unknown248 != NONE)
			{
				object_get_damage_owner(object->unknown248, owner);
				/* always true here, so it compiles to nothing; without a test
				   after the call the compiler turns this tail call into a loop,
				   where retail jumps back to its own entry (and so keeps the
				   stack convention its callers use) */
				if (object->unknown248 != NONE)
					return;
				return;
			}
			if (object->unknown12c != NONE || object->player_index != NONE)
			{
				owner->object_index = object_index;
				owner->player_index = object->player_index;
				owner->team = object->team;
				return;
			}
		}
		owner->object_index = object->owner_object_index;
		owner->player_index = object->owner_player_index;
		owner->team = object->owner_team;
	}
	else
	{
		*owner = *g_467420;
	}
}

// MATCH (coordinator 11-11 on r754): MiniMax C's held word_flags_set form (11-09), kept now that 0x54590 (network_voice.cpp),
// which it cost at link time, is an accepted loss on main (r753); full check: gained 0xd6a70, lost none.
// @retail 0xd6a70
void function_d6a70(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.shield_depleted))
	{
		long field_4_2 = function_d5b60(object_index);

		if (field_4_2 && object->maximum_shield_vitality > 0.0f)
			function_176780(object_index, (s_effect_owner const *)g_467420, 0.0f, *(long *)(field_4_2 + 0xb0), 0.0f, NULL, NULL);
		object->unknownf4 = 0.0f;
		word_flags_set((word *)&object->damage_flags, 3, true);
		function_ba7f0(object_index, NONE, 2, NONE);
	}
}

/* Retail keeps the standard stack convention here. The body matches only with it: with this marker every byte agrees;
   without it (with or without `__stdcall`) LTCG's custom regime keeps the object index in EBP and reloads g_4e0300 at each
   lookup (172, 600 bytes). Retail holds no reference to the address (no dword 0x000d6800 in the image), and its callers
   0xc42e0, 0xd5de0, 0xd6bc0, 0xd7b80, 0xd8cb0, 0xda110 (two sites), 0xdc0a0 and 0x11a320 are all LTCG code that pushes
   all four arguments. Tried without the marker: a volatile read of the index parameter (162-203), a read through its
   address (184), a local pool pointer (162), the flag writes in byte and word forms (170-190). */
// @retail 0xd6800 standard
void __stdcall function_d6800(long object_index, s_damage_owner const *owner, bool notify_parent, bool unknown)
{
	s_damage_object_datum *datum = &((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff];
	s_damage_object *object = datum->object;
	s_damage_region_accumulator accumulator;

	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.body_depleted))
		return;

	object->damage_flags.body_depleted = true;
	function_b8b70(object_index);
	memset(&accumulator, 0, sizeof(accumulator));
	dword flags = accumulator.flags;

	if (unknown)
		flags |= 0x400;
	else
		flags &= ~0x400;

	s_damage_object *notified = DAMAGE_OBJECT(object_index);

	accumulator.flags = flags;
	if (notified->unknownd4 != NONE)
		function_b58c0(notified->unknownd4, 1);

	if (g_4e6948->mode != 4)
	{
		s_damage_info *info = (s_damage_info *)function_d5b60(object_index);

		if (info)
		{
			for (long i = 0; i < info->region_count; i++)
			{
				if (info->regions[i].flags & 2)
					function_dae60(info, object_index, owner, i, &accumulator);
			}
		}
	}

	if (g_4e6948->mode != 4 && object->type == 1)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE;)
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			if (child->type == 0 && child->unknown1fc != NONE)
				function_dbfb0(child_index, owner, false, false, false);
			child_index = child->next_object_index;
		}
	}

	function_d6a70(object_index);

	if (g_4e6948->mode != 4 && object->parent_object_index != NONE && notify_parent)
	{
		s_damage_object *parent = DAMAGE_OBJECT(object->parent_object_index);

		if (TEST_FIELD_BIT(DAMAGE_OBJECT(object->parent_object_index)->damage_flags.unknown12) && ((1 << parent->type) & 2))
		{
			s_object_child_iterator iterator;
			bool last = true;

			function_d0620(&iterator, object->parent_object_index);
			while (function_d0690(&iterator))
			{
				if (iterator.child_short != NONE && iterator.child_index != object_index)
					last = false;
			}
			if (last)
			{
				parent->damage_flags.unknown13 = true;
				function_b7360(object->parent_object_index);
			}
		}
	}

	if (accumulator.unknown2c || accumulator.unknown2e)
		function_dbc80(object_index, accumulator.unknown2c, accumulator.unknown2e);
	if ((accumulator.flags & 4) && g_4e6948->mode != 4)
		function_b8540(object_index);
}

// @retail 0xd6bc0
void __stdcall function_d6bc0(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_region_accumulator accumulator;

	function_d6800(object_index, g_467420, true, false);

	s_damage_info *info = (s_damage_info *)function_d5b60(object_index);

	memset(&accumulator, 0, sizeof(accumulator));
	if (info)
	{
		for (long i = 0; i < info->region_count; i++)
		{
			if (info->regions[i].flags & 8)
				function_dae60(info, object_index, g_467420, i, &accumulator);
		}
	}
	if (object->type == 0)
		function_e6460(object_index);
	function_d6b60(object_index);
	function_b8540(object_index);
}

/* whether a damage event can affect an object */
// @retail 0xd72e0
bool function_d72e0(long object_index, s_type_1e6529 const *data)
{
	s_damage_object_datum *datum = &((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff];
	s_damage_definition *definition = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
	s_damage_object *object = datum->object;
	bool result = false;

	if (!(datum->flags & 0x10) && !(object->unknown04[0] & 1))
	{
		if (definition->flags0c & 2)
		{
			s_damage_object *unit = (s_damage_object *)function_badc0(object_index, 3);
			long player_index = NONE;

			if (unit)
				player_index = unit->player_index;
			result = player_index != NONE;
		}
		else
		{
			dword flags = definition->flags14;

			if (!((flags & 1) && object_index == data->owner.object_index))
			{
				if (!((1 << object->type) & 3))
					result = true;
				else if (!((flags & 0x8000) && g_4e6948->state == 1 && object->player_index != NONE))
				{
					if (!(flags & 8) || function_1df560(object->team, data->owner.team))
						result = true;
				}
			}
		}
	}
	return result;
}

/* whether any rigid body of the havok component (the 0x60 byte entries of the
   array at +0x70, counted at +0x74) is fixed: the byte at +0x40 of the Havok
   body each entry points to at +0x40 */
// Standard convention (DECOMPILING.md evidence): (1) this body matches retail byte for byte only with the
// standard convention (the component in ecx); with LTCG's own convention a direct call moves it to edx (8).
// (2) Retail holds no absolute reference to 0xd74b0 and has one call, 0xd7603 in 0xd74e0 (LTCG code,
// `mov ecx, edi`). (3) Tried (m3 lane 16 r114): `inline` on the definition and the declaration 8, PRIVATE 8,
// a member function of a probe aggregate 8 (`this` moves to edx too), one to eight probe locals 8.
// @retail 0xd74b0 standard
bool function_d74b0(byte const *owner)
{
	bool result = false;
	long count = *(long const *)(owner + 0x74);

	for (long i = 0; i < count; i++)
	{
		if ((*(byte const *const *)(*(byte const *const *)(owner + 0x70) + i * 0x60 + 0x40))[0x40])
		{
			result = true;
			break;
		}
	}
	return result;
}

// @retail 0xd7ae0
long function_d7ae0(long object_index)
{
	long result = NONE;

	while (object_index != NONE)
	{
		s_damage_object_datum *datum = (s_damage_object_datum *)datum_get_inlined(g_4e0300, object_index);

		if (datum && ((1 << datum->type) & 3) && datum->object)
		{
			s_damage_object *unit = (s_damage_object *)function_badc0(object_index, 3);

			long player_index = NONE;

			if (unit)
				player_index = unit->player_index;
			result = player_index;
			break;
		}
		object_index = DAMAGE_OBJECT(object_index)->parent_object_index;
	}
	return result;
}

/* the creature instant-kill roll: clears *instant_kill unless the damage may
   kill the object outright, and returns the outcome */
// @retail 0xd73c0
bool function_d73c0(long object_index, s_type_1e6529 const *data, bool *instant_kill)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_definition *definition = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
	bool result = false;

	if (*instant_kill && (definition->flags14 & 0x1000))
	{
		*instant_kill = result;
		if (((1 << object->type) & 0x1000) &&
			TEST_FIELD_BIT(((s_damage_object_definition *)g_4e3b44[object->tag_index & 0xffff].bytes)->flags.can_be_instant_killed) &&
			object_index != data->owner.object_index)
		{
			real chance = function_1e9700(8);

			*instant_kill = true;
			if ((definition->flags14 & 0x400) && (data->unknown04[0] & 0x40))
				*instant_kill = false;
			if (chance > 0.0f && function_259a0((dword *)g_4e7408) < chance * 0.5f)
				*instant_kill = false;
			else if (*instant_kill)
				result = true;
		}
	}
	return result;
}

/* the root of an object's parents, as 0xbaf80 (which is noinline): retail
   writes this walk out inline in 0xd6f90's ray loop */
PRIVATE inline long damage_object_root(long object_index)
{
	long root = NONE;

	while (object_index != NONE)
	{
		root = object_index;
		object_index = DAMAGE_OBJECT(object_index)->parent_object_index;
	}
	return root;
}

/* the squared distance between two points */
static inline real damage_distance_squared3d(point3f const *a, point3f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real dz = a->z - b->z;

	return dz * dz + dy * dy + dx * dx;
}

/* damages everything in the damage's radius; returns the first player unit
   hit, else the last object hit */
// @retail 0xd6c80
long __stdcall function_d6c80(s_type_1e6529 *data, long ignore_object_index)
{
	s_damage_definition *definition = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
	real radius = MAX(definition->radius04, MAX(definition->radius58, definition->radius68));
	point3f const *position = &data->position;
	long objects[k_maximum_area_of_effect_objects];
	long type_mask = (definition->flags0c & 2) ? 3 : 0;
	long object_count = function_bb050(0, type_mask, &data->unknown1c, position, radius, objects,
		k_maximum_area_of_effect_objects);
	long last_object_index = NONE;
	long first_object_index = NONE;

	*(dword *)data->unknown04 |= 1;

	if (definition->player_radius > radius)
	{
		s_player_iterator iterator;

		iterator.data = g_4e8c24;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while ((iterator.player = (s_player_datum *)data_iterator_next_inlined((s_record_pool_iterator *)&iterator.data)) != NULL)
		{
			if (iterator.player->unit_index == NONE)
				continue;

			s_damage_object *root = DAMAGE_OBJECT(damage_object_root(iterator.player->unit_index));

			if (object_count >= k_maximum_area_of_effect_objects)
				continue;

			real inner = root->field_xae9109 + radius;
			if (damage_distance_squared3d(&root->field_x221477, position) <= inner * inner)
				continue;

			real outer = definition->player_radius + root->field_xae9109;
			if (damage_distance_squared3d(&root->field_x221477, position) <= outer * outer)
				objects[object_count++] = iterator.player->unit_index;
		}
	}

	/* the guard repeats the loop's own test: with it the three object lookups below stay calls, as in retail */
	long i = 0;

	if (0 < object_count)
	{
		for (; i < object_count; i++)
		{
			long object_index = objects[i];

			if (definition->flags0c & 2)
			{
				s_damage_object *unit = (s_damage_object *)function_badc0(object_index, 3);
				if (!unit || unit->player_index == NONE)
					continue;
			}
			if (object_index == ignore_object_index)
				continue;

			s_damage_object *unit = (s_damage_object *)function_badc0(object_index, 3);
			s_type_1e6529 copy = *data;

			function_d74e0(&copy, object_index, false);
			last_object_index = object_index;
			if (unit)
			{
				if (first_object_index == NONE)
				{
					first_object_index = object_index;
				}
				else
				{
					s_damage_object *other = (s_damage_object *)function_badc0(object_index, 3);
					if (other && other->player_index != NONE)
						first_object_index = object_index;
				}
			}
		}
	}

	if (g_4e6948->mode != 4)
		function_184250(data);

	return first_object_index != NONE ? first_object_index : last_object_index;
}

/* damages one object of the radius (and its children and siblings): the geometry to it, then the damage */
// @retail 0xd74e0
void __stdcall function_d74e0(s_type_1e6529 *data, long object_index, bool child)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool affects = function_d72e0(object_index, data);
	bool instant_kill = function_d73c0(object_index, data, &affects);

	if (affects)
	{
		long field_4_2 = function_d5b60(object_index);
		s_damage_definition *definition = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
		point3f surface_point;
		vector3f surface_normal;
		bool outside = false;
		real scale;

		point3f const *origin = &data->origin;
		vector3f *direction = &data->direction;

		function_baff0(object_index, origin, &surface_point, &surface_normal);
		vector3d_from_points3d(origin, &surface_point, direction);
		data->distance = function_30bf0(direction);

		if (object->node_index == NONE)
		{
			data->node_direction = data->direction;
		}
		else
		{
			byte *node = g_51e9b8->data + (object->node_index & 0xffff) * 0xa0;
			point3f node_center;
			if (node && *(long *)(node + 0x74) && !function_d74b0(node))
			{
				point3f *body_center = (point3f *)(*(byte **)(*(byte **)(*(byte **)(node + 0x70) + 0x40) + 0x3c) + 0x70);

				real_point3d_set(&node_center, body_center->x, body_center->y, body_center->z);
			}
			else
			{
				node_center = object->field_x221477;
			}

			vector3d_from_points3d(origin, &node_center, &data->node_direction);
			function_30bf0(&data->node_direction);

			real dx = origin->x - surface_point.x;
			real dy = origin->y - surface_point.y;
			real dz = origin->z - surface_point.z;
			if (0.05f * 0.05f > dz * dz + dy * dy + dx * dx)
			{
				surface_normal.i = 0.0f - surface_normal.i;
				surface_normal.j = 0.0f - surface_normal.j;
				surface_normal.k = 0.0f - surface_normal.k;
				vector3f_add(&data->node_direction, &surface_normal, &data->node_direction);
			}
			else
			{
				vector3f_add(&data->node_direction, direction, &data->node_direction);
				function_30bf0(&data->node_direction);
			}
		}

		if (definition->cone_outer_angle != 0.0f)
		{
			vector3f *cone = &data->cone_direction;

			if (!(fabs(1.0f - (cone->i * cone->i + cone->j * cone->j + cone->k * cone->k)) > 0.0001f))
			{
				real dot = cone->k * direction->k + cone->j * direction->j + cone->i * direction->i;
				real angle = (real)acos(PIN(dot, -1.0f, 1.0f));

				if (!(definition->cone_inner_angle + 0.0001f > angle))
				{
					if (definition->cone_outer_angle > angle)
					{
						real cone_scale = 1.0f - (angle - definition->cone_inner_angle) /
							(definition->cone_outer_angle - definition->cone_inner_angle);

						data->unknown5c = PIN(cone_scale, 0.0f, 1.0f);
					}
					else
					{
						scale = 0.0f;
						outside = true;
					}
				}
			}
		}

		if (!outside)
		{
			real falloff = 1.0f;

			if (definition->radius04 - definition->minimum_radius > 0.0f)
			{
				falloff = 1.0f - (data->distance - definition->minimum_radius) / (definition->radius04 - definition->minimum_radius);
				if (0.0f > falloff)
				{
					outside = true;
					falloff = 0.0f;
				}
				else if (falloff > 1.0f)
				{
					falloff = 1.0f;
				}
			}
			scale = falloff;
		}

		data->distance_scale = scale;
		data->unknown58 = scale;
		if (outside)
		{
			data->unknown5c = 0.0f;
			*(dword *)data->unknown04 |= 0x2000;
		}
		if (!(definition->flags0c & 1))
			data->unknown54 = scale;

		if (definition->player_radius > 0.0f)
		{
			s_damage_object *unit = (s_damage_object *)function_badc0(object_index, 3);

			if (unit && unit->player_index != NONE)
				data->unknown58 = 1.0f - PIN(data->distance / definition->player_radius, 0.0f, 1.0f);
			else
				data->unknown58 = 0.0f;
		}

		data->in_unknown_radius = definition->radius68 > data->distance;
		if (scale > 0.0f || data->in_unknown_radius || data->unknown58 > 0.0f)
		{
			if (!child && function_d6f90(object_index, &surface_point, data))
				return;

			if (g_4e6948->mode == 4)
			{
				if (((1 << object->type) & 3) && data->definition_index != NONE)
				{
					s_damage_object *unit = DAMAGE_OBJECT(object_index);

					if (unit_get_player_index(object_index) != NONE)
					{
						long player_index = unit_get_player_index(object_index);
						long team = *(short *)(g_4e8c24->data + (player_index & 0xffff) * 0x21c + 0x28);

						if (team != NONE)
						{
							s_damage_owner owner = { NONE, NONE, NONE };
							vector3f unit_direction = { 0.0f };

							unit_direction.i = 0.0f - unit->unknown168.i;
							unit_direction.j = 0.0f - unit->unknown168.j;
							unit_direction.k = 0.0f - unit->unknown168.k;
							function_153d10(team, data->definition_index, &owner, &unit_direction, 0, 1.0f, 1.0f, 0);
						}
					}
				}
			}
			else
			{
				function_d7b80(data, object_index, NONE, NONE, NONE, NULL);
				if (instant_kill)
					*(dword *)data->unknown04 |= 0x40;
				if (field_4_2 && (*(byte *)field_4_2 & 8) && object->first_child_object_index != NONE)
					function_d74e0(data, object->first_child_object_index, true);
			}
		}
	}

	if (child && object->next_object_index != NONE)
		function_d74e0(data, object->next_object_index, true);
}

/* the material of one of an object's model regions */
// @retail 0xd8ae0
short *function_d8ae0(long object_index, long region_index, short *material)
{
	/* a 16-bit bit-field, as in 0x1886d0: retail loads the default with a
	   16-bit move, where a plain short local is loaded as a dword */
	struct s_default_material { signed short value : 16; };
	s_default_material result;
	result.value = g_47d8e0;

	if (object_index != NONE)
	{
		long model_index = *(long *)(g_4e3b44[DAMAGE_OBJECT(object_index)->tag_index & 0xffff].bytes + 0x38);

		if (model_index != NONE)
		{
			byte *regions = *(byte **)(g_4e3b44[model_index & 0xffff].bytes + 0x5c);

			*material = *(short *)(regions + region_index * 0x14 + 0x10);
			return material;
		}
	}
	*material = result.value;
	return material;
}

/* the bits of the entries (0x14 bytes, at +0xe4, counted at +0xe0) that
   match the target's value at +0x3c and are not masked */
// @retail 0xdaa50
void function_daa50(byte const *owner, byte const *target, word mask, word *bits)
{
	for (long i = 0; i < *(long const *)(owner + 0xe0); i++)
	{
		byte const *entry = *(byte const *const *)(owner + 0xe4) + i * 0x14;

		if (*(long const *)(entry + 8) == *(long const *)(target + 0x3c) && !(mask & (1 << i)))
			*bits |= (word)(1 << i);
	}
}

/* recent damage fades: after its delay (in seconds, from the damage info at
   +0x30/+0x38) each accumulator decays to zero over its decay time
   (+0x34/+0x3c); the timer stops at NONE once both are zero */
// @retail 0xd8b50
bool function_d8b50(bool reset, real *recent_a, real *recent_b, char *timer, byte const *field_4_2)
{
	bool result = false;

	if (*timer != NONE)
	{
		real delay_a = 0.0f;
		real decay_a = 2.0f;
		real delay_b = 2.0f;
		real decay_b = 2.0f;

		if (field_4_2)
		{
			delay_a = *(real const *)(field_4_2 + 0x30);
			decay_a = *(real const *)(field_4_2 + 0x34);
			delay_b = *(real const *)(field_4_2 + 0x38);
			decay_b = *(real const *)(field_4_2 + 0x3c);
		}

		*timer = (char)MIN(*timer + 1, 0x7f);

		if (*recent_a > 0.0f)
		{
			real seconds = g_510c54->field_2_3 * delay_a;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			if (*timer >= ticks)
			{
				if (decay_a > 0.0001f)
				{
					*recent_a -= 1.0f / (g_510c54->field_2_3 * decay_a);
					*recent_a = FLOOR(*recent_a, 0.0f);
				}
				else
				{
					*recent_a = 0.0f;
				}
			}
		}

		if (*recent_b > 0.0f)
		{
			real seconds = g_510c54->field_2_3 * delay_b;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			if (*timer >= ticks)
			{
				if (decay_b > 0.0001f)
				{
					*recent_b -= 1.0f / (g_510c54->field_2_3 * decay_b);
					*recent_b = FLOOR(*recent_b, 0.0f);
				}
				else
				{
					*recent_b = 0.0f;
				}
			}
		}

		if (reset)
			*recent_a = 0.0f;
		if ((reset || *recent_a == 0.0f) && *recent_b == 0.0f)
			*timer = NONE;
		result = true;
	}
	return result;
}

/* a weighted random choice among the entries function_daa50 matches: sets
   the chosen entry's bit */
// @retail 0xda860
void function_da860(byte const *owner, byte const *target, word mask, word *bits)
{
	real total = 0.0f;

	for (long i = 0; i < *(long const *)(owner + 0xe0); i++)
	{
		byte const *entry = *(byte const *const *)(owner + 0xe4) + i * 0x14;

		if (!(mask & (1 << i)) && *(long const *)(entry + 8) == *(long const *)(target + 0x3c))
			total = *(real const *)(entry + 0xc) + total;
	}

	real fraction = (real)random_next(&g_4e7408->unknown0) * (1.f / 65535.f);
	real choice = fraction * total;
	long count = *(long const *)(owner + 0xe0);
	real sum = 0.0f;

	for (long i = 0; i < count; i++)
	{
		byte const *entry = *(byte const *const *)(owner + 0xe4) + i * 0x14;

		if (!(mask & (1 << i)) && *(long const *)(entry + 8) == *(long const *)(target + 0x3c))
		{
			sum += *(real const *)(entry + 0xc);
			if (sum >= choice)
			{
				*bits |= (word)(1 << i);
				return;
			}
		}
	}
}

/* how much of a vehicle's damage reaches its rider: the rider's seat's
   entry in the vehicle's damage info, scaled by the definition */
// @retail 0xdc230
real function_dc230(long rider_index, long vehicle_index, s_type_1e6529 const *data)
{
	real result = 1.0f;
	s_damage_definition *definition = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
	s_damage_object *rider = DAMAGE_OBJECT(rider_index);
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	byte *field_4_2 = (byte *)function_d5b60(vehicle_index);
	long seat_index;

	if (field_4_2 && ((1 << rider->type) & 3) && ((1 << vehicle->type) & 3) && !(definition->flags14 & 0x2000) &&
		(seat_index = rider->unknown1fc) != NONE)
	{
		byte *seat = seat_index * 0xb0 + *(byte **)(g_4e3b44[vehicle->tag_index & 0xffff].bytes + 0x1cc);
		long count = *(long *)(field_4_2 + 0xd8);

		for (long i = 0; i < count; i++)
		{
			byte *entry = *(byte **)(field_4_2 + 0xdc) + i * 0x14;

			if (*(long *)entry == *(long *)(seat + 4))
			{
				result = *(real *)(entry + 4) * definition->unknown44;
				break;
			}
		}
	}
	return result;
}

/* damages an object with the globals' default damage (from +0x144), credited
   to an owner if one is given */
// MiniMax B (11-19): no new form tried this round, no lower score (10): the two remaining differences are the owner
// copy's register rotation (ecx, edx, eax here, eax, ecx, edx in retail) and the flag store's schedule (this build
// stores the finished flags at [esp+0x1c] after the pushes, retail at [esp+0x14] before `push edi`); the earlier
// rounds' copy, cast and pointer forms and a permuter with annealing (66 tries) leave both alone. The flag chain
// written as three ternaries and the union's own dword member for the read, for the write and for both measure 10
// as well, so neither the copy's rotation nor the store's schedule follows from that spelling.
// MiniMax C (11-15): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the damage record's address is built where retail stores them before `push edi`; reading the flags before the owner copy measures 17 (worse); this round the owner copy written as a memcpy of the twelve bytes, as three member assignments (52), as three member assignments through a dword cast, as three long reads and writes through a pointer to the member, and the flags stored through the union's named dword member each measure 10 (unchanged), the first three of them because this build's twelve-byte copy always takes the three chunks through ecx, edx and eax, and a permuter run with annealing (66 tries, 1230 s) found nothing under 10.
// MiniMax G (11-14): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where
// retail uses eax, ecx, edx, and the finished flags are still stored after the record's address is built where retail
// stores them before `push edi`; a pointer to the record for the flags read and write, three dword copies of the
// owner, a conditional expression for the three flag bits and a permuter run with annealing (20 tries) leave the same ten.
// MiniMax B (11-13): no new form, no lower score (10): a copy through a local (10) and a cast destination (10) leave the same code; the owner's three dwords still go through ecx, edx, eax where retail uses eax, ecx, edx.
// MiniMax A (11-13): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the damage record's address is built where retail stores them before.
// MiniMax G (11-12): no new form, no lower score (10): nothing new this round; retail copies the owner through eax, ecx, edx
// (this uses ecx, edx, eax) and stores the finished flags before `push edi` and the `lea` (this stores them
// after the lea).
// MiniMax G (11-12): no new form, no lower score (10): retail copies the owner through eax, ecx, edx (this uses
// ecx, edx, eax) and stores the finished flags before `push edi` and the `lea` (this stores them after the lea).
// MiniMax H (11-12): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the damage record's address is built where retail stores them before it.
// MiniMax G (11-11): no new form, no lower score (10); the aggregate copy of *owner still goes through ecx, edx, eax where retail
// has eax, ecx, edx, and the finished flags are still stored after the `lea` where retail stores them before it; the copy
// written as separate field reads splits it into more instructions, and the flag store moved ahead of the copy changes the
// schedule elsewhere.
// MiniMax H (11-11): no new form, no lower score (10); the copy of the owner's three dwords still goes through ecx,
// edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the address of the damage
// record is built where retail stores them before it; the flags read and written through the union member (10), a
// pointer to the flags word (10), a copy through a temporary (10) and the flags read before the copy (17) all fail.
// MiniMax A (11-11): no new form, no lower score (10); the aggregate copy of *owner still goes through ecx, edx, eax
// where retail has eax, ecx, edx, and the finished flags are still stored after the `lea eax, [data]` where retail
// stores them before; the copy written as four field reads (the owner's three longs and its two shorts) splits into
// more stores and worse, and a memcpy of the owner compiles to the same three loads (10).
// MiniMax I (11-11): no new form, no lower score (10); the copy of the owner's three dwords still goes through
// ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the whole
// argument setup where retail stores them before the `push edi`; reading and writing the flags through a
// pointer local leaves the same code (10), and a permuter run over this body was killed by its outer time limit
// before it printed anything.
// MiniMax I (11-10): no new form, no lower score (10); a memcpy of the owner (10) and reading the flags through the union member instead of the byte array (10) compile to the same code, and copying the owner's four fields one by one splits the copy into three dwords and two words (52); the owner copy before the unknown54 store (17) and after the flags read (17) both move the first difference earlier, so the copy stays where it is.
// MiniMax C (11-09): no new form, no lower score (10).
// MiniMax E (11-09): no new form, no lower score (10); the copy of *owner still goes through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after `push edi` where retail stores them before; reading and writing the flags through the overlapping dword instead of the byte-array alias changes nothing (10), and so does putting the store in the first argument of the call (10).
// MiniMax D (11-06, run 49): no new form, no lower score (10); the copy of *owner still goes through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after `push edi` where retail stores them before.
// MiniMax A (11-04, run 41): no new form, no lower score (10); the aggregate copy of *owner keeps ecx, edx, eax
// where retail has eax, ecx, edx, and retail stores the flags before `push edi`.
// MiniMax B (11-06, run 42): no new form and no lower score (10); the aggregate copy of *owner still goes through
// ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after `push edi` where
// retail stores them before.
// MiniMax D (11-14): no new form, no lower score (10): the owner's three dwords still copy through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the record's address is built.
// MiniMax D (11-15): no new form, no lower score (10): the owner's three dwords still copy through ecx, edx, eax where
// retail uses eax, ecx, edx, and the finished flags are still stored after the record's address is built; the copy's
// register order and the store's place are the allocator's and the scheduler's, and the matched 0xd9e70 copies the same
// owner through a third order.
// MiniMax I (11-15): no new form, no lower score (10): the owner's three dwords still go through ecx, edx and eax where retail uses eax, ecx and edx, and the finished flags are still stored after the record's address is built where retail stores them before the push; a memcpy of the owner and the field's dword member instead of the byte array alias both leave the ten. Retail's tail stores the flags into the record right after the four pushes and then forms the record's address into eax, while this build forms that address into ecx and stores the flags after it, so the two differences are the allocator's register order and the scheduler's store place.
// MiniMax R (11-16): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where retail
// uses eax, ecx, edx, and the finished flags are still stored after the record's address is built where retail stores them
// before the push; the register order and the store's place are the allocator's and the scheduler's, and reading and writing
// the flags through the union's flags member instead of the cast measures the same 10.
// score 10 (was 10): two schedule differences remain. Retail copies *owner through eax, ecx, edx (this uses ecx,
// edx, eax) and stores the finished flags before `push edi` / `lea eax,[data]` (this stores them after the lea,
// which then goes through ecx instead of eax). Everything else, including the usercall registers, matches.
// Tried: memcpy of the owner (10), the owner copied through a local (10), flags updated with ?: chains (10),
// the flags read and written through data.flags instead of the byte-array alias (10).
// Round 39 (lane 13, --fast): definition index through a named globals pointer 10, data declared first 10, object
// pointer local 10, single exit 10, `flags = data; flags |= 4;` 10, with blank-line splits 10, data.flags
// read-modify-writes 10; permuter 16 tries, best 10. 0xd6660 (score 3) uses retail's registers, so its summary is not
// the cause.
// Round 473: required bit at final publication 32; flag declaration before event 10; event name 10;
// damage_flags name 10; owner before scale 17; owner/late bit 35; both names/late bit 32; flags before
// disjoint publications 17. Original body restored; aggregate-copy registers and final flag-store schedule
// remain.
// Round 303: one initial clear of the three controlled bits, positive branches in abc/acb/bac/bca/cab/cba
// order 51,51,52,52,52,52; combined/separate conditional contributions 67,67.
// Original copy, flag graph and body restored; aggregate registers and final store schedule remain.
// MiniMax C (11-14): the flags read and stored through the dword alias of the four-byte field, and the owner
// copy read through a named pointer and through a named value, each give 10 (unchanged); no new form, no lower score.
// MiniMax H (11-14): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the record's address is built; a copy through a local and a cast destination both leave the same ten.
// MiniMax S (11-16): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where retail uses eax, ecx, edx, and the finished flags are still stored after the record's address is built where retail stores them before the push; the two are one cause, the late store keeps eax live across the address computation.
// MiniMax C (11-16): no new form, no lower score (10): the owner copy goes through ecx, edx and eax in retail and through eax, ecx and edx here, and retail keeps the event's flags in eax until the address of the event is pushed while this build stores the flags before the four pushes.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (10): the owner's three dwords still go through ecx, edx, eax where retail
// uses eax, ecx, edx and the flags store still sinks below the record's address computation; the union's flags member, a memcpy
// of the owner and a member-wise copy all leave the same ten (the last one worse), and a permuter run over the body (13 tries)
// found nothing below the ten.
// MiniMax R (11-17): no new form, no lower score (10): the owner's three dwords still copy through ecx, edx and eax where retail uses eax, ecx and edx, and the flags store still sinks below the record's address; moving the owner copy after the 1.0f store scores 17 and a cast destination still gives 10.
// Matched in a full build with stand-in SDK headers (was 10): the pointer at g_4e034c + 0x144 is held in a local that a
// const reference names before the definition index is read from it.
// @retail 0xdbfb0
void function_dbfb0(long object_index, s_damage_owner const *owner, bool a, bool b, bool c)
{
	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.body_depleted))
		return;

	byte *pointer = *(byte **)((byte *)g_4e034c + 0x144);
	byte *const &kept = pointer;
	long definition_index = *(long *)(kept + 0x14);
	if (definition_index == NONE)
		return;

	s_type_1e6529 data;

	function_d6660(&data, definition_index);
	data.unknown54 = 1.0f;
	if (owner)
		data.owner = *owner;

	dword flags = *(dword *)data.unknown04 | 4;
	if (a)
		flags |= 0x10;
	else
		flags &= ~0x10;
	if (b)
		flags |= 0x80;
	else
		flags &= ~0x80;
	if (c)
		flags |= 0x800;
	else
		flags &= ~0x800;
	*(dword *)data.unknown04 = flags;
	function_d7b80(&data, object_index, NONE, NONE, NONE, NULL);
}

/* whether an object, or anything seated in or attached to it, is a unit (a
   player's unit, if players_only) */
// score 70 (was 70): frame 0x18 and entry homes agree; first +0x39 enters a shorter iterator loop.
// The verifier is called out of line; preheader/latch placement and result-tail scheduling remain, 233/246 bytes.
// Earlier 187: the compiler inlines 0xbadc0 (the datum lookup and the type test) at the unit check in the
// iterator loop; retail calls it (`mov eax,child_index; push 3; call 0xbadc0`). That is the only real difference:
// with the call kept out of line (checked with a throwaway noinline copy of 0xbadc0 in this file) the rest of the
// function compiles to retail's 246 bytes with `result` in the dead first argument slot, if the tails are written
//     if (first_child != NONE) result = result || db110(first_child, players_only, true);
//     if (next != NONE && walk_siblings) result = result || db110(next, players_only, true);
//     return result;
// (the first-child part is `result = result || ...` in either form). The if/else form below turns the sibling
// `return function_db110(...)` into a loop (246 bytes, 82 with the call out of line) and so does not match even then;
// it is kept only because with 0xbadc0 inlined it scores 187 where the `||` form scores 206 (212 with
// `return result || db110(next...)`, whose end is `xor eax,eax` / `mov eax,1` where retail returns al). Also tried
// with the `||` tails: local copy of child_index (212), `!= NULL` (212), `||` inside one condition (212), nested
// `if (players_only)` (212), `for` and `do`-style loops and `unit` declared outside the loop (206), `return true`
// from the loop (253). All inline 0xbadc0. A noinline declaration of 0xbadc0 in its own file (unknown_0bad50.cpp)
// makes this function MATCH with the `||` tails, but breaks 0x11a570, 0x11a680, 0x274f30, 0x275160, 0x275270 and
// 0x2736c0 (retail inlines it there), so it cannot be used. 0xd0620 (not ours) takes the iterator in ebx in retail.
// Round 478: result-first recursive admission and one return, bool/byte/short/long result
// 184/195/207/205; comparison-produced iterator result 190/201/175/170.
// Three-point ordinary gain rejected; comparison-result flags are exact-only and restored.
// The verifier still expands, frame remains 0x1c versus 0x18, and recursive/result homes differ.
// Round 529: independent short/player rejection guards and one admitted-child commit,
// result/iterator lifetime subsets 99/99/99/99; common recursive result tails 71/78/71/78.
// Nested admission/positive player arms and their for initializers 206 each (verifier expands).
// Guarded admission with common recursive results kept: 70 plain, 233/246 bytes, first +0x39.
// Round 532: result-owned iterator termination with bool/byte/short/long carriers, guarded success
// or comparison-produced success: fast 71/67/95/104/58/57/93/98 against unchanged fast 71.
// Byte predicate measures 246 bytes but none matches; result-tested flags restored. First-call receiver and latch remain.
// B374: complete type-owned false before iterator initialization, OR/conditional/negative/positive
// recursive joins 82/89/108/89; after initialization 102/108/125/110.
// No exact match; original entry default, verifier boundary, loop and recursive tails restored.
// Round 534: rejection-guard for initializer 70; direct successful search
// returns 84/84; canonical byte/short/long/word/dword results
// 66/95/104/95/104. Byte result gains four only; original body restored.
// Initializer receiver and independent latch remain; iterator still owns the search test.
// N324: Separate null/player rejection, scan-scoped iterator and result-admitted recursive calls, seven
// subsets then result-first initialization 71/71/71/118/118/118/118/120. Original complete body restored;
// initializer receiver and loop latch remain.
// DH305: Per-visit result refinement on the retained recursive-OR graph, nested admission,
// short rejection, short-predicate refinement and null/player refinement, bool/byte:
// 58/58/78/75/56/56/78/75. NOT kept: result-tested predicates require an exact match; initializer receiver and latch remain.
// Round 69 (lane 1): BLOCKED-BY 0xbadc0's inline decision. With 0xbadc0 out of line in a scratch copy, or with one
// diagnostic file-scope inline_depth(0) around this function (not kept), a plain rotated `while (next)` with positive
// arms (`if (child != NONE) { if (players_only) { unit test: result = true, break } else { result = true, break } }`)
// and the `||` tails is byte exact (0, 246/246). Rotated forms inline it, 206 (338 bytes): positive player arm with
// else, continue guard, continue inside a positive guard, getter in && / || / positive arm; `players_only == true`
// 204. One more real test above the call keeps it out (97, 258 bytes). `while (!result && next)` 70 (unrotated).
// @retail 0xdb110
bool __stdcall function_db110(long object_index, bool players_only, bool walk_siblings)
{
	s_damage_object_datum *datum = &((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff];
	s_damage_object *object = datum->object;
	bool result = false;
	s_object_child_iterator iterator;

	if ((1 << datum->type) & 2)
	{
		function_d0620(&iterator, object_index);
		if (function_d0690(&iterator))
		{
			do
			{
				if (iterator.child_short == NONE)
					continue;
				if (players_only)
				{
					s_damage_object *unit = (s_damage_object *)function_badc0(iterator.child_index, 3);
					if (!unit || unit->player_index == NONE)
						continue;
				}
				result = true;
				break;
			} while (function_d0690(&iterator));
		}
	}

	if (object->first_child_object_index != NONE)
		result = result || function_db110(object->first_child_object_index, players_only, true);
	if (object->next_object_index != NONE && walk_siblings)
		result = result || function_db110(object->next_object_index, players_only, true);
	return result;
}

/* the damage multiplier of a resistance against a source on a material: the
   resistance's scale (+0x1c), times the armor table's entry for the source's
   damage groups and the struck material's armor types */
// @retail 0xd9020
real function_d9020(long object_index, byte const *resistance, byte const *source, s_type_1e6529 const *data)
{
	real result = *(real const *)(resistance + 0x1c);

	if (TEST_FIELD_BIT(DAMAGE_OBJECT(object_index)->damage_flags.unknown7))
		result = 0.0f;
	if ((**(byte const *const *)(resistance + 4) & 0x20) && !(source[4] & 0x20))
		result = 0.0f;

	if (global_material_get(data->unknown7c.m_index))
	{
		byte *armor_a = global_material_get(data->unknown7c.m_index);
		byte *armor_b = global_material_get(data->unknown7c.m_index);

		result = function_d5bc0(*(string_handle const *)(source + 0x40), *(string_handle const *)(source + 0x44),
			*(string_handle *)(armor_b + 0x10), *(string_handle *)(armor_a + 0x14)) * result;
	}
	return result;
}

/* destroys a damage region: picks the permutations whose chance and body
   threshold allow it, and destroys each now or schedules it after its
   delay */
// @retail 0xdae60
void __stdcall function_dae60(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset) + region_index;

	for (long i = 0; i < region->permutation_count; i++)
	{
		if (state->destroyed_permutations & (1 << i))
			continue;

		s_damage_info_permutation *permutation = &region->permutations[i];

		if (permutation->unknown08 != 0.0f)
			continue;

		if (permutation->skip_chance != 0.0f &&
			permutation->skip_chance > (real)random_next(&g_4e7408->unknown0) * (1.f / 65535.f))
			continue;
		if (1.0f > permutation->body_threshold && (permutation->flags & 0x200000))
			continue;
		if (permutation->body_threshold > 1.0f && !(permutation->flags & 0x200000))
			continue;

		if ((accumulator->flags & 0x400) && (permutation->flags & 0x1000000))
			continue;
		if (!(accumulator->flags & 0x400) && (permutation->flags & 0x800000))
			continue;

		if (permutation->delay > 0.0f)
		{
			if ((state->pending & 0xfff8) && (state->pending & 7) != i)
				function_da110(state->pending & 7, info, object_index, owner, region_index, accumulator);

			state->pending = (state->pending & 0xfff8) | (i & 7);

			real seconds = g_510c54->field_2_3 * permutation->delay;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			state->pending = (word)((state->pending & 7) | (ticks << 3));

			if (permutation->effect_index != NONE)
			{
				function_d9d60(object_index, permutation->unknown38, permutation->effect_index, owner,
					(permutation->flags >> 20) & 1);
				function_a8360(object_index, region_index, i, true);
			}
		}
		else
		{
			function_da110(i, info, object_index, owner, region_index, accumulator);
		}
	}
	state->unknown02 = 0xff;
}

/* whether a permutation's model state allows it: false when its state index
   (+0x22) is in range and that region's chosen state (ba690's fifth array,
   8 bytes per region, state at +1) is at or above the permutation's (+0x20) */
// @retail 0xd9f70
bool function_d9f70(long region_index, long permutation_index, s_damage_info *info, long object_index)
{
	s_damage_info_permutation *permutation = &info->regions[region_index].permutations[permutation_index];
	byte *states;
	long state_count;
	long saved_states;
	long choices;
	bool result = true;

	function_ba690(object_index, &state_count, &states, &saved_states, &choices);
	if (permutation->unknown22 >= 0 && permutation->unknown22 < state_count)
	{
		if ((short)(char)((byte *)choices)[permutation->unknown22 * 8 + 1] >= permutation->unknown20)
			result = false;
	}
	return result;
}

struct s_globals_element;
s_globals_element *function_188690(c_type_47f957 index);
long function_1e4a10(long index);

/* rounds as the x87 does (fld/fistp) */
static __forceinline long damage_real_to_long(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

/* damages an object's shield, passes overflow to the body, and stuns shield recharge */
// @retail 0xd9110
void function_d9110(long object_index, s_damage_effect_definition const *definition, s_type_1e6529 *data,
	s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real body_damage = accumulator->damage;
	real shield_damage = MAX(body_damage, 0.0f);

	real vitality = MAX(object->shield_vitality, 0.0f);
	object->shield_vitality = vitality;
	if (vitality == 0.0f)
		shield_damage = 0.0f;

	if (TEST_FIELD_BIT(object->damage_flags.shield_double_charged))
	{
		body_damage = 0.0f;
	}
	else if (!TEST_FIELD_BIT(object->damage_flags.unknown7))
	{
		/* a bool local: retail stores it to a stack byte and pushes the whole dword */
		bool is_category_1 = definition->category == 1;
		real maximum_shield = function_d5d80(object_index, is_category_1);
		real inverse_maximum_shield = maximum_shield > 0.0f ? 1.0f / maximum_shield : 0.0f;
		byte *material = (byte *)function_188690(accumulator->field_4_2->shield_material);
		real multiplier = 1.0f;

		if (!data->in_unknown_radius)
			body_damage -= shield_damage;
		if (shield_damage > 0.0f && material)
		{
			multiplier = function_d5bc0(definition->damage_group, definition->damage_group_b,
				*(string_handle *)(material + 0x10), *(string_handle *)(material + 0x14));
		}

		shield_damage = multiplier * shield_damage;
		real absorbed = inverse_maximum_shield * shield_damage;
		accumulator->shield_damage = absorbed;
		object->shield_vitality -= absorbed;
		if (object->shield_vitality > 0.0f && definition->side_effect == 3 && data->in_unknown_radius)
			object->shield_vitality = 0.0f;

		if (object->shield_vitality <= 0.0f)
		{
			if (object->shield_vitality < 0.0f)
			{
				real overflow = (0.0f - object->shield_vitality) * maximum_shield;

				if (overflow > 0.0f && multiplier > 0.0001f)
					body_damage += overflow * (1.0f / multiplier);
				object->shield_vitality = 0.0f;
			}
			if (!TEST_FIELD_BIT(object->damage_flags.shield_depleted))
			{
				function_d6a70(object_index);
				bit_vector_set(&accumulator->flags, 3, true);
			}
		}

		if (!TEST_FIELD_BIT(object->damage_flags.shield_damaged))
		{
			s_damage_info *info = accumulator->field_4_2;
			if (info->shield_damaged_threshold > object->shield_vitality)
			{
				function_176780(object_index, (s_effect_owner const *)&data->owner, 0.0f,
					info->shield_damaged_effect, 0.0f, NULL, NULL);
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_damaged_bit, true);
			}
		}

		{
			s_damage_info *info = accumulator->field_4_2;
			if (shield_damage > info->shield_stun_damage_threshold ||
				object->shield_vitality == 0.0f && body_damage > 0.0001f ||
				definition->side_effect == 3 && data->in_unknown_radius)
			{
				real stun_time = info->shield_stun_time;

				if ((1 << object->type) & 3)
				{
					long actor_index = object->unknown12c;
					if (actor_index != NONE)
					{
						byte *bounds = (byte *)function_1e4a10(*(long *)(g_4f55f0->data + (actor_index & 0xffff) * 0x888 + 0x54));

						if (bounds)
							stun_time = *(real *)(bounds + 0x48);
					}
				}
				if (object->shield_stun_ticks != 0x7fff)
				{
					object->shield_stun_ticks = (short)damage_real_to_long(g_510c54->field_2_3 * stun_time);
				}
			}
		}
	}

	s_damage_object *damaged = DAMAGE_OBJECT(object_index);
	if (damaged->unknownd4 != NONE)
		function_b58c0(damaged->unknownd4, 0x80);
	accumulator->damage = body_damage;
}

/* damages a region: raises its damage level by the damage over the span to
   its next permutation's threshold, and when the level fills, destroys the
   permutations at that threshold */
// @retail 0xdaaa0
void function_daaa0(s_damage_info *info, long object_index, s_damage_owner const *owner, long region_index,
	real damage, s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];

	if (region_index >= 0 && region_index < (long)((dword)(long)object->region_states_size / sizeof(s_object_region_state)))
	{
		s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset) + region_index;
		real previous_threshold = 1.0f;
		real next_threshold = 0.0f;
		long i;
		s_damage_info_permutation *permutation;

		for (i = 0; i < region->permutation_count; i++)
		{
			permutation = &region->permutations[i];

			if (!(state->destroyed_permutations & (1 << i)))
			{
				next_threshold = permutation->unknown08;
				break;
			}
			previous_threshold = permutation->unknown08;
		}

		bool last_permutation = next_threshold == 0.0f;

		real fraction = damage / MAX(previous_threshold - next_threshold, 1.0f / 255.0f);

		if (fraction > 0.0f)
		{
			long level = (long)(fraction * 255.0f + (real)state->unknown02);

			state->unknown02 = (byte)PIN(level, 0, 255);

			real seconds = g_510c54->field_2_3 * region->damage_level_delay;
			long ticks;

			__asm
			{
				fld seconds
				fistp ticks
			}
			state->damage_level_ticks = (short)ticks;
		}

		if (state->unknown02 == 0xff)
		{
			state->unknown02 = 0;

			bool have_threshold = false;
			real threshold = 0.0f;

			for (i = 0; i < region->permutation_count; i++)
			{
				if (state->destroyed_permutations & (1 << i))
					continue;

				permutation = &region->permutations[i];

				bool blocked = false;

				if (!have_threshold)
				{
					have_threshold = true;
					threshold = permutation->unknown08;
				}
				else if (permutation->unknown08 != threshold)
				{
					break;
				}

				bool destroy = true;

				if (last_permutation && (region->flags & 4) && function_db110(object_index, false, false))
					destroy = false;
				if (!function_d9f70(region_index, i, info, object_index))
				{
					destroy = false;
					blocked = true;
				}
				if (damage > permutation->body_threshold)
				{
					if (permutation->flags & 0x200000)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (!(permutation->flags & 0x200000))
				{
					destroy = false;
					blocked = true;
				}
				if (accumulator->flags & 0x400)
				{
					if (permutation->flags & 0x1000000)
					{
						destroy = false;
						blocked = true;
					}
				}
				else if (permutation->flags & 0x800000)
				{
					destroy = false;
					blocked = true;
				}

				if (!(permutation->skip_chance != 0.0f &&
					permutation->skip_chance > (real)random_next(&g_4e7408->unknown0) * (1.f / 65535.f)))
				{
					if (destroy)
					{
						if (permutation->delay > 0.0f)
						{
							if (state->pending_ticks && state->pending_permutation != i)
								function_da110(state->pending_permutation, info, object_index, owner, region_index, accumulator);

							state->pending_permutation = i;

							real seconds = g_510c54->field_2_3 * permutation->delay;
							long ticks;

							__asm
							{
								fld seconds
								fistp ticks
							}
							state->pending_ticks = ticks;

							if (permutation->effect_index != NONE)
							{
								function_d9d60(object_index, permutation->unknown38, permutation->effect_index, owner,
									(permutation->flags >> 20) & 1);
								function_a8360(object_index, region_index, i, true);
							}
						}
						else
						{
							function_da110(i, info, object_index, owner, region_index, accumulator);
						}
						continue;
					}
					if (!blocked)
						continue;
				}
				state->destroyed_permutations |= 1 << i;
			}
		}
	}
}

/* applies damage to the region a model region entry (or the damage info's
   default) belongs to; returns the damage left for the body, none if the
   region absorbs it */
// @retail 0xdb090
real function_db090(s_damage_info *info, void const *region_entry, long object_index, s_damage_owner const *owner,
	real damage, real scale, s_damage_region_accumulator *accumulator)
{
	real region_damage = damage * scale;
	long region_index = info->default_region_index;

	if (region_entry)
		region_index = *(short const *)((byte const *)region_entry + 6);
	if (region_index >= 0 && region_index < info->region_count)
	{
		s_damage_info_region *region = &info->regions[region_index];

		if (region->vitality > 0.0f)
			function_daaa0(info, object_index, owner, region_index, region_damage / region->vitality, accumulator);
		if (region->flags & 1)
			damage = 0.0f;
	}
	return damage;
}

/* whether the damaged region exists in the info and kills outright */
static inline bool damage_region_is_lethal(s_damage_info const *info, long region_index)
{
	return region_index >= 0 && region_index < info->region_count && (info->regions[region_index].flags & 0x80);
}

/* damages an object's body: scales the damage by the body's material,
   applies region damage, takes it off the body and depletes the body when
   it runs out */
// @retail 0xd8cb0
void function_d8cb0(long object_index, s_damage_effect_definition const *definition, s_type_1e6529 *data,
	s_damage_region_accumulator *accumulator)
{
	s_damage_info *info = accumulator->field_4_2;
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	real damage = function_d9020(object_index, (byte const *)accumulator, (byte const *)definition, data);

	if (damage > 0.0f)
	{
		bool ignore_difficulty = definition->category == 1;
		real maximum_body = function_d5d20(object_index, ignore_difficulty);
		real inverse_maximum_body = maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f;

		void *entry = accumulator->unknown00;

		if (info && entry)
		{
			if (damage_region_is_lethal(info, *(short *)((byte *)entry + 6)) && (definition->flags & 2))
			{
				if (g_4e6948->state != 1 || object->type != 0 || DAMAGE_OBJECT(object_index)->player_index == NONE)
				{
					*(byte *)&data->unknown84 = (*(byte *)&data->unknown84 & 0x3f) | 0x40;
					object->body_vitality = 0.0f;
					accumulator->flags |= 0x1c0;
				}
			}
		}

		damage = function_db090(info, accumulator->unknown00, object_index, &data->owner, damage, inverse_maximum_body,
			accumulator);

		real body_damage = inverse_maximum_body * damage;

		object->body_vitality -= body_damage;
		if ((char)(info->flags & 0x80) != 0 || TEST_FIELD_BIT(object->damage_flags.unknown14))
		{
			if (0.0001f > object->body_vitality)
				object->body_vitality = 0.0001f;
		}
		s_damage_object *damaged = DAMAGE_OBJECT(object_index);
		if (damaged->unknownd4 != NONE)
			function_b58c0(damaged->unknownd4, 0x40);
		accumulator->unknown28 = body_damage;
	}

	s_damage_object *current = DAMAGE_OBJECT(object_index);
	real body_vitality = current->body_vitality;
	real maximum_body_vitality = current->maximum_body_vitality;

	if ((1 << current->type) & 3)
	{
		short team = current->team;
		maximum_body_vitality = function_1e9720(1, team) * maximum_body_vitality;
	}
	if (maximum_body_vitality * body_vitality <= 0.0f)
	{
		if (function_db110(object_index, false, false))
		{
			object->damage_flags.unknown12 = true;
		}
		else if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			function_d6800(object_index, &data->owner, true, (accumulator->flags >> 10) & 1);
			accumulator->flags |= 1;
		}
	}

	if (damage > accumulator->field_4_2->body_stun_damage_threshold)
	{
		real stun_time = accumulator->field_4_2->body_stun_time;

		if (((1 << object->type) & 3) && object->unknown12c != NONE)
		{
			byte *bounds = (byte *)function_1e4a10(*(long *)(g_4f55f0->data + (object->unknown12c & 0xffff) * 0x888 + 0x54));

			if (bounds)
				stun_time = *(real *)(bounds + 0x40);
		}

		real seconds = g_510c54->field_2_3 * stun_time;
		long ticks;

		__asm
		{
			fld seconds
			fistp ticks
		}
		object->body_stun_ticks = (short)ticks;
	}

	if ((data->unknown04[0] & 1) && object->type == 0)
	{
		long effect_index = ((s_biped_definition const *)g_4e3b44[object->tag_index & 0xffff].bytes)->biped.area_damage_effect.tag_index;

		if (effect_index != NONE &&
			(!TEST_FIELD_BIT(object->damage_flags.body_depleted) && damage > 10.0f || (accumulator->flags & 0x41)))
		{
			function_176780(object_index, (s_effect_owner const *)&data->owner, 0.0f, effect_index, 0.0f, NULL, NULL);
		}
	}
	accumulator->damage -= damage;
}

void function_176870(s_effect_owner const *owner, long object_index, long marker_name, real scale_a, long tag_index, short unknown18, real scale_b, point3f const *origin, vector3f const *direction);
void function_176ad0(s_effect_owner const *owner, vector3f const *velocity, long marker_count,
	s_effect_marker *markers, long tag_index, long unknown30, real scale_a, real scale_b, point3f const *origin,
	vector3f const *direction, long mode);
void function_176330(point3f const *point, s_effect_marker *markers);

/* starts a destroyed permutation's effect: attached to the object, or at
   the marker with the object's velocity; the flag is the last parameter because
   retail's four callers evaluate it before the owner and effect pushes */
// @retail 0xd9d60
void function_d9d60(long object_index, long marker_name, long effect_index, s_damage_owner const *owner,
	bool at_marker)
{
	if (!at_marker)
	{
		function_176870((s_effect_owner const *)owner, object_index, marker_name, 1.0f, effect_index, NONE, 1.0f, NULL, NULL);
	}
	else
	{
		s_object_marker marker;
		vector3f velocity;
		s_effect_marker markers[3];

		if (!marker_name)
			marker_name = 0x400054f;
		function_b8d30(object_index, marker_name, &marker, 1, false);
		function_ba1d0(object_index, &velocity, NULL);
		function_176330(&marker.matrix.position, markers);
		markers[2].name = marker_name;
		markers[2].position = marker.matrix.position;
		markers[2].forward = marker.matrix.forward;
		function_176ad0((s_effect_owner const *)owner, &velocity, 3, markers, effect_index, marker_name, 1.0f, 1.0f,
			NULL, NULL, 1);
	}
}

/* a destroyed permutation's area damage, at its marker */
// @retail 0xd9e70
void function_d9e70(long object_index, s_damage_owner const *owner, long definition_index, long marker_name,
	byte unknown)
{
	s_object_marker marker;
	long marker_count = function_b8d30(object_index, marker_name, &marker, 1, false);

	if (marker_name == NONE || marker_name == 0 || marker_count)
	{
		s_type_1e6529 data;

		function_d6660(&data, definition_index);
		data.owner = *owner;
		*(byte *)&data.unknown84 = unknown;
		data.unknown54 = 1.0f;
		object_get_root_location(object_index, (s_location *)&data.unknown1c);
		data.origin = marker.matrix.position;
		data.position = marker.matrix.position;
		data.direction = marker.matrix.forward;
		data.unknown18 = object_index;
		function_d6c80(&data, NONE);
	}
}

/* destroys the child objects a destroyed permutation named: those attached
   for the model's permutations of that name */
// @retail 0xd9ff0
void function_d9ff0(long object_index, string_handle name)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long model_index = *(long *)(g_4e3b44[object->tag_index & 0xffff].bytes + 0x38);

	if (model_index != NONE)
	{
		byte *model = g_4e3b44[model_index & 0xffff].bytes;
		long region_count = *(long *)(model + 0x50);

		for (long i = 0; i < region_count; i++)
		{
			byte *region = *(byte **)(model + 0x54) + i * 0x38;
			long permutation_count = *(long *)(region + 0x1c);

			for (long j = 0; j < permutation_count; j++)
			{
				byte *permutation = *(byte **)(region + 0x20) + j * 0x10;

				if (*(string_handle *)permutation == name)
				{
					long child_tag_index = *(long *)(permutation + 0xc);

					if (child_tag_index != NONE)
					{
						long child_index = object->first_child_object_index;

						while (child_index != NONE)
						{
							s_damage_object *child = DAMAGE_OBJECT(child_index);
							long next_index = child->next_object_index;

							if (TEST_FIELD_BIT(child->flags04.permutation_child) && child->tag_index == child_tag_index)
								function_d6bc0(child_index);
							child_index = next_index;
						}
					}
				}
			}
		}
	}
}

/* the units among an object's children, with their seats */
struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};

void function_d0590(long object_index, s_unit_child_iterator *iterator);
s_damage_object *function_d05c0(s_unit_child_iterator *iterator);
void __stdcall function_b9b90(long object_index, bool disable);
void function_b9c60(long object_index, bool flag);
void __stdcall function_ba6f0(long object_index, long region_index, long state, bool flag);
bool function_b9d20(long object_index);
void __stdcall function_bef30(long object_index, long a, long b, long c, bool d);
bool function_100390(long weapon_index, long barrel_index);
bool function_1003e0(long weapon_index, long barrel_index);
void function_10d4e0(long object_index);
void __stdcall function_fc330(long projectile_index, bool detach_contrail, real contrail_time); /* projectiles.cpp, 0xfc330 */
void function_da860(byte const *owner, byte const *target, word mask, word *bits);
void function_daa50(byte const *owner, byte const *target, word mask, word *bits);
struct s_time_entry;
void function_1e6980(s_time_entry *entries, short a, byte b);
struct s_unknown_1e6a40;
extern s_unknown_1e6a40 *g_51e9c0;

/* the unit event handler (its first function takes a unit and an event) */
struct s_unit_event_handler
{
	bool (__stdcall *handle)(long unit_index, void *event);
};

struct s_unit_request_definition;
extern s_unit_request_definition g_467644;

s_unit_event_handler *g_467840 = (s_unit_event_handler *)&g_467644;

/* destroys a permutation of a region: hides it, starts its effects and
   area damage, and applies its side effects to the object (depletes the
   body, drops weapons, ejects riders, destroys attached children) */
// @retail 0xda110
void __stdcall function_da110(long permutation_index, s_damage_info *info, long object_index, s_damage_owner const *owner,
	long region_index, s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info_region *region = &info->regions[region_index];
	s_damage_info_permutation *permutation = &region->permutations[permutation_index];

	if (g_4e6948->mode != 4)
	{
		function_a8360(object_index, region_index, permutation_index, false);
		function_a7a30(object_index, 0x100);
		function_a7a30(object_index, 0x200);
	}

	s_object_region_state *region_states = (s_object_region_state *)((byte *)object + object->region_states_offset);
	word_flags_set(&region_states[region_index].destroyed_permutations, permutation_index, true);

	if (permutation->unknown22 != NONE && permutation->unknown20 != NONE)
	{
		function_b9b90(object_index, false);
		function_ba6f0(object_index, permutation->unknown22, permutation->unknown20, false);
		if (((1 << object->type) & 3) && permutation->unknown20 >= 3)
		{
			s_unit_definition *definition = (s_unit_definition *)g_4e3b44[object->tag_index & 0xffff].bytes;
			s_unit_child_iterator iterator;

			function_d0590(object_index, &iterator);
			while (function_d05c0(&iterator))
			{
				if (iterator.seat_index != NONE)
				{
					byte *seat = (byte *)definition->unit.seats.address + iterator.seat_index * 0xb0;

					bool seat_ejects = bit_vector_test((dword *)seat, 19);

					if (seat_ejects && *(long *)(seat + 0xac) == permutation->unknown22)
						function_b9c60(iterator.unit_index, false);
				}
			}
		}
	}

	if (permutation->unknown10 != NONE)
	{
		bool at_marker = bit_vector_test(&permutation->flags, 20);

		function_d9d60(object_index, permutation->unknown24, permutation->unknown10, owner, at_marker);
	}
	if (g_4e6948->mode != 4 && permutation->unknown18 != NONE)
	{
		byte damage_source = info->unknown11 & 0x3f;

		function_d9e70(object_index, owner, permutation->unknown18, permutation->unknown28, damage_source);
	}

	if (permutation->flags & 2)
		byte_flags_set(&object->unknown18[1], 0, true);
	if (permutation->flags & 4)
		byte_flags_set(&object->unknown18[1], 1, true);
	if (permutation->flags & 8)
		byte_flags_set(&object->unknown18[1], 2, true);
	if (permutation->flags & 0x10)
		byte_flags_set(&object->unknown18[1], 3, true);
	if (permutation->flags & 0x400000)
		bit_vector_set(&accumulator->flags, 10, true);

	if (permutation->flags & 0x60)
	{
		long barrel_index = !((permutation->flags >> 5) & 1);

		if ((1 << ((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff].type) & 3)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->current_weapon_index);

			if (weapon_index != NONE)
				function_100390(weapon_index, barrel_index);
		}
		else if ((1 << ((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff].type) & 4)
		{
			function_100390(object_index, barrel_index);
		}
	}
	if (permutation->flags & 0x300)
	{
		long barrel_index = !((permutation->flags >> 8) & 1);

		if ((1 << ((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff].type) & 3)
		{
			long weapon_index = unit_weapon_in_slot(unit_weapon_view_get(object_index),
				unit_weapon_view_get(object_index)->current_weapon_index);

			if (weapon_index != NONE)
				function_1003e0(weapon_index, barrel_index);
		}
		else if ((1 << ((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff].type) & 4)
		{
			function_1003e0(object_index, barrel_index);
		}
	}
	if (permutation->flags & 0x20000)
	{
		if ((1 << ((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff].type) & 0x1c)
			function_10d4e0(object_index);
		else if ((1 << ((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff].type) & 0x20)
			function_fc330(object_index, false, 0.0f);
	}

	if ((1 << ((s_damage_object_datum *)g_4e0300->data)[object_index & 0xffff].type) & 2)
	{
		byte *vehicle = (byte *)DAMAGE_OBJECT(object_index);

		if (permutation->flags & 0x400)
			word_flags_set((word *)(vehicle + 0x352), 0, true);
		if (permutation->flags & 0x800)
			word_flags_set((word *)(vehicle + 0x352), 1, true);
		if (permutation->flags & 0x1000)
			word_flags_set((word *)(vehicle + 0x352), 2, true);
		if (permutation->flags & 0x2000)
			word_flags_set((word *)(vehicle + 0x352), 3, true);
		if (permutation->flags & 0x4000)
			word_flags_set((word *)(vehicle + 0x352), 4, true);
		if (permutation->flags & 0x8000)
			word_flags_set((word *)(vehicle + 0x352), 5, true);
	}

	bool destroyed = false;

	if (permutation->flags & 1)
	{
		if (function_db110(object_index, false, false))
		{
			destroyed = false;
		}
		else
		{
			object->body_vitality = 0.0f;
			function_d6800(object_index, owner, true, false);
			destroyed = true;
		}
	}
	else if (permutation->flags & 0x10000)
	{
		if (g_4e6948->state == 1 && function_db110(object_index, true, false))
		{
			destroyed = false;
		}
		else
		{
			object->body_vitality = 0.0f;
			function_d6800(object_index, owner, true, false);
			destroyed = true;
		}
	}
	if (destroyed)
		bit_vector_set(&accumulator->flags, 0, true);

	if (permutation->flags & 0x80)
	{
		if (g_4e6948->mode == 4)
		{
			s_damage_object *current = DAMAGE_OBJECT(object_index);

			bool already_set = bit_vector_test((dword *)current->unknown04, 0);

			if (!already_set)
			{
				if (function_b9d20(object_index))
					function_bef30(object_index, 1, 0, 0, false);
				bit_vector_set((dword *)current->unknown04, 0, true);
				function_b8b70(object_index);
			}
		}
		else
		{
			bit_vector_set(&accumulator->flags, 2, true);
		}
	}

	if (permutation->flags & 0x80000)
	{
		for (long child_index = object->first_child_object_index; child_index != NONE; )
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			bool is_child = bit_vector_test((dword *)child->unknown04, 26);

			if (is_child)
				function_d6800(child_index, owner, true, false);
			child_index = child->next_object_index;
		}
	}

	string_handle section_name = permutation->unknown3c;

	if (section_name && section_name != NONE)
	{
		long section_index = NONE;

		for (long i = 0; i < info->unknowne0; i++)
		{
			if (*(string_handle *)(info->unknowne4 + i * 0x14 + 4) == section_name)
			{
				section_index = i;
				break;
			}
		}
		if (section_index != NONE)
		{
			long kind = permutation->unknown02;

			if (kind)
			{
				if (kind > 2)
					word_flags_set((word *)&accumulator->unknown2e, section_index, true);
				else
					word_flags_set((word *)&accumulator->unknown2c, section_index, true);
			}
		}
		else
		{
			switch (permutation->unknown02)
			{
			case 0:
				break;
			case 2:
				function_daa50((byte const *)info, (byte const *)permutation, object->unknowne0, (word *)&accumulator->unknown2c);
				break;
			case 4:
				function_daa50((byte const *)info, (byte const *)permutation, object->unknowne2, (word *)&accumulator->unknown2e);
				break;
			case 1:
				function_da860((byte const *)info, (byte const *)permutation, object->unknowne0, (word *)&accumulator->unknown2c);
				break;
			case 3:
				function_da860((byte const *)info, (byte const *)permutation, object->unknowne2, (word *)&accumulator->unknown2e);
				break;
			default:
				__assume(0);
			}
		}
	}

	string_handle seat_name = permutation->unknown40;

	if (seat_name && seat_name != NONE && ((1 << object->type) & 3))
	{
		s_unit_definition *definition = (s_unit_definition *)g_4e3b44[object->tag_index & 0xffff].bytes;
		long seat_count = definition->unit.seats.count;
		long seat_index;

		for (seat_index = 0; seat_index < seat_count; ++seat_index)
		{
			if (((s_unit_seat_definition const *)definition->unit.seats.address)[seat_index].label == seat_name)
				break;
		}
		if (seat_index != seat_count)
		{
			s_unit_child_iterator iterator;

			function_d0590(object_index, &iterator);
			while (function_d05c0(&iterator))
			{
				if (iterator.seat_index == seat_index)
				{
					s_unit_request request;

					memset(&request, 0, sizeof(request));
					request.type = 0x1e;
					function_e6900(iterator.unit_index, &request);
				}
			}
		}
	}

	string_handle child_name = permutation->unknown48;

	if (child_name != NONE && child_name)
		function_d9ff0(object_index, child_name);
}

struct s_ai_scale_source;
bool function_1c8440(long actor_index, real *value, s_ai_scale_source const *source);
real function_15dec0(long player_index, long other_index);
bool function_0bfe60(const dword *flags, long bit);
struct s_game_allegiance_globals;
extern s_game_allegiance_globals *g_4f55ec;

/* a random real in [lower, upper] */
PRIVATE inline real damage_random_range(real lower, real upper)
{
	real random = function_x82e52f(&g_4e7408->unknown0, __FILE__, __LINE__);

	return (upper - lower) * random + lower;
}

/* whether two teams are enemies in the campaign's allegiance table (the
   campaign arm of function_1df560, 0x1df560) */
PRIVATE inline bool damage_teams_hostile(short team_a, short team_b)
{
	bool result = true;

	if (team_a >= 0 && team_a < 16 && team_b >= 0 && team_b < 16)
		result = !function_0bfe60((dword const *)((byte *)g_4f55ec + 0xc4), team_a * 16 + team_b);
	return result;
}

/* the damage a damage event does to an object before armor: a random
   amount between the definition's bounds, scaled by the event, the owner's
   AI and the game engine; sets *friendly when the team scale applies */
// MATCH (was 5): one `return damage` with both paths scaling the damage in place, and the allegiance test through the
// inline two-team predicate above. Retail's two cold exits are copies of that one return: the back end gives every
// branch into a short return block its own copy of it, in the order of the block's predecessor list (read in the
// compiler). With the enemy flag tested in this body the not-enemy copy comes first (the 5 of the body before, and
// of this single-return body with the flag written out); with the test inside the predicate the no-team and state
// branches come first and the not-enemy stack reload is the last block, as in retail.
// MiniMax B (11-20): no new form, no lower score (5): the two cold exits keep this build's order (the stack reload
// before the xmm1 copy) where retail copies xmm1 first and lets the stack reload fall into the shared epilogue; the
// no-team exit written as an early return (`team == NONE || state != 1`) measures 5 and lays the blocks out the same
// way, so the source order of the two returns does not decide the block order.
// MiniMax B (11-19): no new form kept, no lower score (5): this round tried the two early-return spellings of the
// team test - the team test as an early return, and both tests as early returns with a braced enemy block - and both
// compile to the same bytes and leave the same order of the two cold exits, so that order is the scheduler's and not
// the source's; four more spellings measured the same way - the not-enemy return hoisted ahead of the enemy path (60),
// the outer test inverted with an else (5), the range test with an else arm that reaches the enemy path twice (70) and
// the inner damage return dropped so the two exits merge (24) - and a permuter run with annealing over the body (127
// tries in 1206 s, no confirming build) found nothing below the five either. The aligned listing pins the whole
// difference on the block layout: the frame (8 bytes, damage at [esp+8], the flag byte at [esp+7]), the values in both
// cold blocks (the xmm1 copy and the stack reload) and the bool store already agree, and what is left is three branch
// displacements plus the pair of cold return blocks in the other order (this build lays the stack reload out first,
// retail the xmm1 copy); the file was restored to the body that scores 5.
// MiniMax C (11-15): no new form, no lower score (5): the two cold exits keep this build's order (the stack reload before the xmm1 copy) where retail copies first, and inverting the two exits in the source compiles to the same bytes.
// MiniMax G (11-14): no new form, no lower score (5): the two cold exits keep this build's order (the stack reload
// before the xmm1 copy) where retail copies first; the no-team case as an early return, the team test as an early
// return, the no-team return in an else branch, a goto to a separate not-enemy return, the enemy logic inside the
// test with the no-team return in an else (which merges the two exits, 24) and a nested state test with a return for
// each of the team, state and not-enemy cases (505 bytes, same order) all leave the two blocks alone or make them
// worse; the no-team return first with the not-enemy return last compiles to the same bytes (the early return is
// folded back into the outer test) and two separate early returns put the not-enemy exit last but split the no-team
// exit in two (28); a permuter run with annealing (31 tries) found nothing under 5.
// MiniMax B (11-13): no new form, no lower score (5): the permuter with annealing (27 tries) found nothing below 5.
// MiniMax B (11-12): no new form, no lower score (5): the two final return blocks keep this build's order - the stack reload before the register copy where retail puts the copy first; an inverted outer test with an early return (5), separate team and state returns (28), the not-enemy return hoisted (60) and a merged tail return (24) all fail to swap them.
// MiniMax A (11-13): no new form, no lower score (5): the CFG is retail's (both arms of the team test reach the one no-team exit) and only the order of the two cold exits differs; an inverted outer test (with and without an else), an explicit else and a single shared return all leave the layout alone or move the reload earlier, and two separate early returns give 28.
// MiniMax G (11-12): no new form, no lower score (5): the tail's two `return damage` blocks swapped inside the
// team test give 16, the no-team case as an early return before the team test gives 5 and the friendly case as
// an early return with one enemy tail gives 59; the two cold blocks keep retail's code but not retail's order.
// MiniMax G (11-12): no new form, no lower score (5): both cold return blocks have retail's code (the no-team block copies xmm1
// into xmm0, the not-enemy block reloads the damage from the stack), only the two blocks are laid out the
// other way round; an inverted outer test (5), an early return for the not-enemy case (16), an if/else (5),
// a single tail return (24) and a permuter run with annealing (30 tries) all leave the order unchanged.
// MiniMax G (11-12): no new form, no lower score (5): only the order of the two final "return damage" blocks
// differs - ours lays out the block that reloads the value from the stack before the one that returns the register
// copy, retail the other way round. The if/else arm, the early return, the inverted condition and the enemy flag's
// scope all leave the same two blocks.
// MiniMax H (11-12): no new form, no lower score (5): the two final `return damage` blocks keep our order (the stack reload before the xmm1 copy) where retail has the xmm1 copy first; the swapped tail conditions score 9, the inverted enemy test 16, an early team return 5 and a single tail return 24.
// MiniMax G (11-11): no new form, no lower score (5); the two final `return damage` blocks keep this build's order and retail
// puts the xmm1 copy before the stack reload; inverting the outer test (an early `return damage` when the team is none or the
// state is not 1) gives the same two blocks in the same order and the same score, and the enemy test in a bare block with one
// return at the end gives a single block instead of two.
// MiniMax H (11-11): no new form, no lower score (5); the two final `return damage` blocks keep our order, retail
// puts the xmm1 copy before the stack reload in the block that returns without a team.
// MiniMax A (11-11): no new form, no lower score (5); the two final `return damage` blocks keep our order, retail
// puts the xmm1 copy before the stack reload. Inverting the outer test (`if (team == NONE || state != 1) return
// damage;` with the enemy logic in a bare block) leaves the two blocks in the same order and the same score (5), and
// so do the team test as an early return and the damage product written in two statements (5). The original body is
// kept.
// MiniMax I (11-10): no new form, no lower score (5); an early return for the no-team case with the enemy test
// flattened into it keeps the same two blocks but pushes ecx in the prologue (59), so the frame changes. The two cold
// return blocks are still in the wrong order: retail's no-team block at 0xd9d42 copies xmm1 into xmm0 and the not-enemy
// block at 0xd9d4c reloads the damage from [esp+8], ours has the two the other way round.
// flattened into it keeps the same two blocks but pushes ecx in the prologue (59), so the frame changes.
// MiniMax C (11-09): an explicit else scores 5 and splitting the two returns into separate exits scores 28; an early return for the team test keeps the same block order (5), a single final return 24, an inverted enemy test 16 and a function-scope enemy flag 24; no lower score (5).
// MiniMax E (11-09): no new form, no lower score (5); the two final return blocks keep our order, retail puts the xmm1 copy before the stack reload; an early `return damage` for the not-enemy case moves the blocks the other way and costs 11 (16).
// MiniMax D (11-06, run 49): no new form, no lower score (5); the two final return blocks keep our order, retail puts the no-team return before the not-enemy one.
// MiniMax A (11-04, run 41): no new form, no lower score (5); the two final return blocks keep our order (the
// team-false one reloads damage from the stack where retail copies the xmm1 copy), and splitting the damage
// product into two statements gives the same code.
// MiniMax B (11-06, run 42): no new form and no lower score (5); the two final `return damage` blocks keep our order:
// retail puts the no-team return (the xmm1 copy) before the not-enemy one (the stack reload), ours the reverse, and
// writing the team test as an early return compiles to the same bytes.
// MiniMax I (11-11): no new form, no lower score (5); an early-return restructure (5), two separate early
// returns (28: the two blocks are tail-merged) and a single return (28) all fail, and `if (!enemy) return
// damage;` leaves the layout unchanged and only flips the branch polarity; a permuter run over this body was
// killed by its outer time limit before it printed anything.
// MiniMax D (11-14): no new form, no lower score (5): the two cold exits keep our order (the stack reload before the xmm1 copy) where retail copies xmm1 first; a permuter run over this body (99 tries, 900 s) found nothing below 5.
// MiniMax D (11-15): no new form, no lower score (5): the two cold exits still keep this build's order (the stack reload
// before the xmm1 copy) where retail copies xmm1 first, and the early-return form of the team test compiles to the same
// bytes and the same order, so the two blocks' physical order is the scheduler's.
// MiniMax I (11-15): no new form, no lower score (5): the two cold exits still keep this build's order (the stack reload before the xmm1 copy) where retail copies xmm1 first; a permuter run with annealing over this body (67 tries, 603 s) found nothing below 5, and an early return for the no-team case, two separate early returns and an if/else that creates the early exit first all leave the order alone.
// MiniMax R (11-16): no new form, no lower score (5): only the order of the two final "return damage" blocks still differs
// (retail puts the no-team return before the not-enemy one, this build the reverse); the early-return form of the team test
// compiles to the same bytes and the same order, so the two blocks' physical order is the scheduler's.
// MiniMax E (11-20): no new form, no lower score (5): the two cold exits keep this build's order (the stack reload
// before the xmm1 copy) where retail copies xmm1 first; the outer return written as an early return for the team test
// compiles to the same bytes and the same order.
// Earlier (5, was 108): only the order of the two final "return damage" blocks differs (retail
// puts the no-team return before the not-enemy one, ours the reverse). Tried: three early returns
// (16), a goto to one shared return (24), a flat team/state test (5, same order), separate team and
// state tests (28)
// Also tried: a single-exit `result` for the team part (44, frame 0xc), `else { return damage; }` on the team
// test (5), the team test as an early return before the enemy block (5), the enemy branch scaling `damage` in
// place with one final return (32), `enemy = team < 0 || team >= 16 || !bfe60(...)` (73). Every `return damage`
// becomes one block whose damage location (xmm1 or the stack home) the allocator picks; its order follows that.
// Also tried: damage declared before the random amount (5), team read at every use (5), a positive
// allegiance predicate (74, frame 4), enemy assigned in the valid/invalid team arms (67, frame 4), one result
// across both engine/team paths (42, frame 0xc), both paths scaling damage in place (5), the engine product
// computed at return (52), a team result initialized from damage then multiplied (5), enemy live from entry (5).
// MiniMax C (11-14): the team test as an early return with the state test left in place 5, both tests as
// early returns 28, and one enemy flag with a single final return (worse); no new form, no lower score.
// MiniMax H (11-14): no new form, no lower score (5): only the order of the two cold exits differs (this build reloads the stack before it copies xmm1, retail copies first); a merged tail return measures 24 and an explicit else 5, so the block order stands.
// MiniMax S (11-16): no new form, no lower score (5): only the order of the two cold exits differs, and an early return that leaves the state test in place compiles to the same five, so the source order does not decide the block order; dropping the inner damage return merges the two exits (24), inverting the enemy test flips the branch (16) and writing the block as an if/else changes nothing (5).
// MiniMax C (11-16): no new form, no lower score (5): the two cold returns hold the same values on both sides, but retail lays the outer return out before the not-enemy return and this build lays the not-enemy one first; an explicit else on the enemy test compiles to the same order.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (5): the two cold returns still hold the same values on both sides, but retail
// lays the outer return (xmm1) out before the not-enemy return (the stack slot) where this build lays the not-enemy one first;
// the source order of the two returns does not decide it (an early return, an explicit else and a merged tail all keep the
// same order or score worse), so the difference is the compiler's block layout; a permuter run over this body
// (30 tries, 305 s) found nothing below the five.
// MiniMax R (11-17): no new form, no lower score (5): the two cold returns still hold this build's order (the stack reload before the xmm1 copy) where retail copies xmm1 first, and the source order of the two returns does not decide it (an early return, an explicit else and a merged tail all keep the order or score worse).
// MiniMax E (11-19): no new form, no lower score (5): the two cold exits keep this build's order (the stack reload
// before the xmm1 copy) where retail copies xmm1 first; four return shapes were measured (an early return for the
// not-enemy case 16, the enemy test with an else return 5, a merged single return 24, and the outer return in an else
// of the team test 5 with byte-identical code), so the order of the two returns does not decide the block order.
// M3 lane 14 r150 (h2m fast; control 5). Reading: every two-return spelling compiles to one layout, because returns
// that sit out of line come out in the reverse order of their tests, so the no-team exit (tested first) is always the
// last block and falls into the shared epilogue; retail has the not-enemy exit there. New forms: the enemy arm setting a
// `result` and falling through to `return result` with the not-enemy return in its else arm 5 (same bytes); the three
// tests as one early return through a new inline enemy predicate 24 forced inline (the single-return code below; 217 at
// 432 B as a plain inline, which stays a call); the not-enemy case as one `&&` early return with no flag 59 (that return
// stays in line ahead of the enemy code). The single final return (listed 24, 492 B) read in full: it is retail's code
// row for row except that the damage reload into xmm1 sits right after the allegiance call, ahead of the flag test, and
// serves both the enemy arm and the one exit, where retail reloads it at the top of the enemy arm and gives the
// not-enemy edge its own stack-reload exit after the xmm1 exit; on it the product written damage first 24 (same code),
// a named scale with the flag store ahead of the product 26. Diagnostic, restored (it repeats a test): the not-enemy
// early return written `team == NONE || !enemy` after the no-team early return 5 (same bytes: both exits then sit out
// of line, still the stack reload first). Re-measured: the no-team return in an else arm 5, one combined early return
// 5 (both the same bytes), two separate early returns 28, both cases as early returns with the enemy code last 16, the
// enemy arm scaling the damage in place 32.
// M3 lane 14 r151 (fast screen with 0xdb210/0xd8cb0; control 5). Reading (allocator and block trace): no single forced
// register decision gives retail's layout; on the single-final-return form (24) the best forced split of the damage
// value (kept in its stack home across the allegiance test) reaches 17 and leaves the no-team exit merged into the
// enemy arm's epilogue, and on this body the best forced decision is the same 17, so the order of the two cold exits is
// block placement, not register choice. New forms: the team and state tests nested, each with an else arm returning
// the damage 5 (same bytes); the enemy arm storing the flag first and returning the product directly 10; the product
// written damage first 5 (same bytes); diagnostics: the final return given a different value with the no-team return
// in an else arm, or as an early return, 142 each (511 B: the exits then differ in value, retail's order still not
// reached). Re-measured: both cases as early returns 16, the no-team early return with the state test in place 5, the
// single final return 24.
// M3 lane 3 r320 (h2m fast; control 5): the not-enemy case as an early return re-measured 16 (retail's exit order, but
// the enemy arm then sits out of line and the not-enemy return falls through); `enemy = !(team >= 0 && team < 16 &&
// 0xbfe60(...))` 74 (487 B); the enemy arm storing the flag first and returning the product 10; the team read into a
// long 155 (492 B); explicit else arms for both damage returns 5; the range test held in a named bool 5.
// M3 lane 7 r240 (fast screen; control 5). Retail's engine-path `jp` lands in the epilogue of the last exit block (the
// not-enemy stack reload in retail, the no-team xmm1 copy here), so the question is which return block falls into that
// shared epilogue. Forms: the engine test negated with the team logic in its arm and the engine scaling last 51 (the
// team code then comes first, its exits still not-enemy first); the zero-scale store arm with its own return 5; the
// state read into a `long mode` local (0x20f040's spelling) 5; a positive ally flag tested false 74 (487 B); the team
// logic in an explicit else of the engine test 5.
// M3 lane 4 r273 (fast screen with 0xdb210 and 0xd8cb0; control 5): the enemy flag as one ternary 66 (491 B); the
// allegiance call tested `== false` 5; its result named first and negated 5; the no-team return as the team test's
// else arm with the not-enemy path falling to the final return 5; the team read inside the test's block (the test on
// the field) 5. All but the ternary give the same bytes. Body unchanged.
// M3 lane 1 r182 (fast screen with 0xdb210 and 0xd8cb0; control 5): the team test as `!(team == NONE || state != 1)` 5
// (same bytes); the team and state tests nested with no else arm and one final return 24 (492 B); the allegiance bit
// named first as 0x1df560 does (`long bit = team * 16 + 1;`) 5 (same bytes); the 0xd7ae0 result named ahead of the
// 0x15dec0 call 5 (same bytes); the range test as `team <= 15` 7 (`jg` for `jge`). Body unchanged.
// @retail 0xd9b60
real function_d9b60(s_type_1e6529 *data, byte const *definition, long object_index, bool *friendly)
{
	real amount = *(real const *)(definition + 0x10);

	if (amount == *(real const *)(definition + 0x14))
		amount = *(real const *)(definition + 0x10);
	else
		amount = damage_random_range(*(real const *)(definition + 0x10), *(real const *)(definition + 0x14));

	real damage = ((1.0f - data->unknown54) * *(real const *)(definition + 0xc) + amount * data->unknown54) *
		data->unknown5c;

	if (data->owner.object_index != NONE)
	{
		byte *owner = (byte *)function_badc0(data->owner.object_index, 3);

		if (owner)
		{
			if (*(long *)(owner + 0x24c) != NONE)
				owner = (byte *)DAMAGE_OBJECT(*(long *)(owner + 0x24c));
			if (*(long *)(owner + 0x12c) != NONE)
				function_1c8440(*(long *)(owner + 0x12c), &damage, (s_ai_scale_source const *)data);
			if (g_4e6948->state == 1)
			{
				s_damage_object *object = DAMAGE_OBJECT(object_index);

				if (((1 << object->type) & 3) && (bool)((*(dword *)((byte *)object + 0x134) >> 31) & 1) &&
					*(short *)(owner + 0x138) != 1)
				{
					damage = 0.0f;
				}
			}
		}
	}

	if (g_55e4d0[g_4e9ae8->engine_index])
	{
		real scale = function_15dec0(data->owner.player_index, function_d7ae0(object_index));

		damage = scale * damage;
		if (scale == 0.0f)
			data->in_unknown_radius = false;
	}
	else
	{
		short team = data->owner.team;

		if (team != NONE && g_4e6948->state == 1 && damage_teams_hostile(team, 1))
		{
			damage = function_1e9700(0) * damage;
			*friendly = true;
		}
	}
	return damage;
}

/* what an object is told about the damage it took */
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

void function_c9e70(long unit_index, dword flags, s_type_1e6529 const *data, s_damage_report const *report);
void function_211600(long arg_0, word arg_1, long arg_2);
void function_119280(long object_index, dword flags, s_damage_report const *report);

/* the creature branch of the damage report: when the damage has depleted the
   creature's body, starts its death timer (a random time in the tag's range)
   and tells its controller the damage's category; see
   docs/unknown_119280.md */
#pragma inline_depth(0)
// @retail 0x119280
void function_119280(long object_index, dword flags, s_damage_report const *report)
{
	s_damage_object *creature = DAMAGE_OBJECT(object_index);
	if (flags & 1)
	{
		byte *tag = g_4e3b44[creature->tag_index & 0xffff].bytes;

		if ((*(real *)(tag + 0x178) > *(real *)(tag + 0x17c) ? *(real *)(tag + 0x178) : *(real *)(tag + 0x17c)) > 0.0f)
		{
			real b = *(real *)(tag + 0x17c);
			real a = *(real *)(tag + 0x178);
			real ticks = ((b - a) * ((real)((g_4e7408->unknown0 = g_4e7408->unknown0 * 0x19660d + 0x3c6ef35f) >> 16) * (1.f / 65535.f)) + a) * g_510c54->field_2_3;
			long countdown;
			__asm
			{
				fld ticks
				fistp countdown
			}
			*(short *)((byte *)creature + 0x206) = (short)countdown;
		}
		if (*(long *)((byte *)creature + 0x134) != NONE)
		{
			byte *damage_effect_tag = g_4e3b44[report->definition_index & 0xffff].bytes;
			function_211600(object_index, *(word *)(damage_effect_tag + 0x12), report->owner.object_index);
		}
	}
}
#pragma inline_depth(255)

/* reports damage to the object it hit (units and type 12 objects); callers set up its register arguments
   last to first, and retail's 0xdc0a0 leas the report, then the accumulator, then the data */
// @retail 0xd9490
void function_d9490(s_type_1e6529 const *data, s_damage_region_accumulator const *accumulator, s_damage_report *report,
	long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	report->flags = 0;
	report->definition_index = data->definition_index;
	report->unknown44 = accumulator->unknown28;
	report->unknown48 = accumulator->shield_damage;
	report->origin = data->origin;
	report->owner = data->owner;
	report->scale = data->unknown5c * data->unknown54;
	report->unknown38 = data->unknown58;
	report->unknown3c = accumulator->unknown08;
	report->unknown40 = (short)accumulator->unknown10;
	report->distance = data->distance;
	report->unknown50 = 0;
	if (data->unknown04[0] & 1)
		report->direction = data->node_direction;
	else
		report->direction = data->direction;
	report->unknown00 = data->unknown84;

	if (accumulator->flags & 1)
		report->flags |= 1;
	if (accumulator->flags & 4)
		report->flags |= 0x400;
	if (accumulator->flags & 8)
		report->flags |= 2;
	if (data->unknown04[0] & 0x80)
		report->flags |= 0x800;
	if (data->unknown04[0] & 1)
		report->flags |= 4;
	if (accumulator->flags & 0x10)
		report->flags |= 0x10;
	if (data->unknown04[0] & 0x10)
		report->flags |= 0x20;
	if (accumulator->flags & 0x40)
		report->flags |= 0x40;
	if (accumulator->flags & 0x80)
		report->flags |= 0x80;
	if (*(dword const *)data->unknown04 & 0x2000)
		report->flags |= 0x200;
	if (accumulator->flags & 0x200)
		report->flags |= 0x100;
	if (accumulator->unknown18 > 0.0f)
		report->flags |= 8;

	if ((1 << object->type) & 3)
		function_c9e70(object_index, accumulator->flags, data, report);
	else if ((1 << object->type) & 0x1000)
		function_119280(object_index, accumulator->flags, report);
}

long function_cbd50(long unit_index, short field_x11c898);
void function_101c80(long weapon_index, long unit_index);
void __stdcall function_b7880(long object_index, long node_index, point3f const *point, vector3f const *impulse,
	vector3f const *angular_impulse);
void function_fa820(long projectile_index, vector3f const *impulse); /* projectiles.cpp, 0xfa820 */
void function_10cf80(vector3f const *impulse, long item_index, bool flag);
void __stdcall function_de620(long arg_159e6d, vector3f const *impulse);
void function_119020(long creature_index, vector3f const *impulse);
struct s_statborg;
s_statborg *game_engine_get_statborg();
void __stdcall function_1e9fa0(void *engine_globals, long object_index, long player_index, word team, byte kind);
void function_1e8fa0(long player_index, long object_index, byte kind);
void __stdcall function_ca0b0(long unit_index, s_damage_report const *report);
void function_a80f0(long object_index, s_damage_report const *report);

#include "hud_messages.h"
#define g_4f55e4 (g_4f55dc[8])
#define g_4f55e6 (g_4f55dc[10])

/* what follows damage: the recent damage the object took, the impulse the
   damage gives it, the game engine's and the players' notices, and the
   object's own response */
// @retail 0xd9640
void function_d9640(s_damage_report const *report, long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	byte *object_definition = g_4e3b44[object->tag_index & 0xffff].bytes;
	byte *definition = g_4e3b44[report->definition_index & 0xffff].bytes;
	real body_damage = report->unknown44;

	if ((report->flags & 1) && !(body_damage > 1.0f))
		body_damage = 1.0f;
	if (body_damage > 0.0001f)
	{
		object->unknown100 = CEILING(body_damage + object->unknown100, 1.0f);
		object->unknownf8 = CEILING(object->unknownf8 + body_damage, 1.0f);
		object->unknown109 = 0;
	}

	if ((report->flags & 1) && report->owner.object_index != NONE)
	{
		s_damage_object *owner = (s_damage_object *)function_badc0(report->owner.object_index, 3);

		if (owner)
		{
			long weapon_index = function_cbd50(report->owner.object_index,
				*(char *)((byte *)DAMAGE_OBJECT(report->owner.object_index) + 0x212));

			if (weapon_index != NONE)
			{
				byte kind = report->unknown00 & 0x3f;

				if (kind == 0x14)
				{
					function_101c80(weapon_index, object_index);
				}
				else if (owner->player_index != NONE && g_4e6948->state == 1 && g_4f55e4 && kind == 3)
				{
					owner->shield_vitality += 1.0f;
					if (owner->shield_vitality > 3.0f)
						owner->shield_vitality = 3.0f;
				}
			}
		}
	}

	real shield_damage = report->unknown48;

	if (!TEST_FIELD_BIT(object->damage_flags.unknown11))
	{
		if ((report->flags & 2) && !(shield_damage > 1.0f))
			shield_damage = 1.0f;
		if (shield_damage > 0.0001f)
		{
			object->unknownfc = CEILING(shield_damage + object->unknownfc, 1.0f);
			object->unknownf4 = CEILING(object->unknownf4 + shield_damage, 1.0f);
			object->unknown108 = 0;
		}
	}

	if (*(real *)(object_definition + 0x14) > 0.001f && (report->flags & 0x100))
	{
		vector3f direction = report->direction;
		real scale = *(real *)(definition + 0x40) * *(real *)(object_definition + 0x14);

		if (!(report->flags & 0x200) && scale > 0.001f)
		{
			long type = (char)object->type;
			dword type_mask = 1 << type;

			if (!(type_mask & 0x20))
			{
				object->owner_player_index = report->owner.player_index;
				object->owner_object_index = report->owner.object_index;
				object->owner_team = report->owner.team;
			}
			bool pushable = true;

			if (type_mask & 3)
				pushable = !((*(dword *)((byte *)object + 0x134) >> 19) & 1);
			if (pushable)
			{
				bool large = report->scale > 0.5f && (*(dword *)(definition + 0x14) & 0x20);
				vector3f impulse;
				vector3f lifted_impulse;
				vector3f thrown_impulse;

				impulse.i = direction.i * scale;
				impulse.j = direction.j * scale;
				impulse.k = direction.k * scale;
				if (g_4e6948->state == 1 && g_4f55e6)
					scale *= 3.0f;

				direction.k += 0.15f;
				function_30bf0(&direction);
				lifted_impulse.i = direction.i * scale;
				lifted_impulse.j = direction.j * scale;
				lifted_impulse.k = direction.k * scale;
				direction.k += 0.3f;
				function_30bf0(&direction);
				thrown_impulse.i = direction.i * scale;
				thrown_impulse.j = direction.j * scale;
				thrown_impulse.k = direction.k * scale;

				if (!(type_mask & 0x1883) || scale > 0.3f)
				{
					switch (type)
					{
					case 1:
					case 7:
					case 11:
						if (report->flags & 4)
							function_b7880(object_index, NONE, &report->origin, &lifted_impulse, NULL);
						else
							function_b7880(object_index, report->unknown40, &report->origin, &impulse, NULL);
						break;
					case 5:
						function_fa820(object_index, &thrown_impulse);
						break;
					case 2:
					case 3:
					case 4:
						function_10cf80(&thrown_impulse, object_index, large);
						break;
					case 0:
						function_de620(object_index, &thrown_impulse);
						break;
					case 12:
						function_119020(object_index, &thrown_impulse);
						break;
					}
				}
			}
		}
	}

	if (g_4e6948->mode != 4 && !(report->flags & 0x800) && ((1 << object->type) & 3) && (report->flags & 1))
	{
		if (game_engine_get_statborg())
		{
			function_1e9fa0(game_engine_get_statborg(), object_index, report->owner.player_index, report->owner.team,
				report->unknown00);
		}

		long player_index = report->owner.player_index;

		if (player_index != NONE && record_pool_lookup(g_4e8c24, player_index))
			function_1e8fa0(player_index, object_index, report->unknown00);
	}
	if ((1 << object->type) & 3)
		function_ca0b0(object_index, report);
	if (report->flags & 0x400)
		function_d6bc0(object_index);
	function_a80f0(object_index, report);
}

enum
{
	k_maximum_damage_markers = 32
};

/* damages an object's regions through the model's damage markers within
   the damage's radius and cone, then its attached children the same way */
// MATCH (1272 B). The cause is the one m3 lane 4 found at r235 (note below): retail hands 0x188690 its material index
// as a two-byte aggregate by value. Applied here with the material type include/impacts.h already has, c_type_47f957,
// in place of the held patch's block index wrapper: 0x188690's parameter, this record's +0x7c, the info's shield
// material, src/projectiles.cpp's copy of the +0x7c field and src/unknown_184250.cpp's material entry have that type,
// 0xcf040 constructs it at its call, and the marker name is read into a local ahead of the 0xb8d30 call (without that
// local 115, as r235 measured). The type's constructor sets NONE, so declaring a `s_type_1e6529` now emits the store
// that the seven `... = NONE;` lines ahead of the 0xd6660 calls stood for (0xdbfb0, 0xd9e70, 0xdc0a0, 0xfc330 twice,
// 0xfaa60 twice); those lines are removed. With them kept as `.m_index = NONE;` this function matches too.
// Measured outside the lanes on r1040 (full build, stand-in SDK headers): this function 203 -> 0 and no other
// function moves (0x188690, 0xcf040, 0x184060, 0xd9020, 0xd6660, 0xdbfb0, 0xd9e70 and 0xdc0a0 still match; 0xd9110,
// 0xd7b80, 0xfc330 and 0xfaa60 keep their scores).
// Earlier at 203 (was 215): the code is the same instruction for instruction except for the material block: retail
// loads data->unknown7c again (`xor ecx, ecx; mov cx, [esi + 0x7c]`) for each function_188690 call, while ours
// keeps the first load (the inlined global_material_get's argument) in di across both calls, which makes the
// function 16 bytes shorter and shifts the loop padding after it. Tried: a short local for the material index in
// front of the check or inside the block (203), (word) casts on the arguments (203), armor pointers in locals
// (203), the multiplier in a local or `amount *=` (203), calling function_188690 for the check too (259, not
// inlined), the check's result in a local (203); `scale = 1` as the initial value with the PIN inside the if
// (270), PIN as a ternary (216), the PIN's lower/upper tests as statements (216).
// Friendly output second 203, material field pointer/reference 203/203, named armor groups 213.
// Conditional adjustment 203, separate adjusted amount 213, shared point difference 209, named model index 330.
// NOT kept: the material index remains in DI through both lookups, and naming the model index shifts the object spill.
// m3 lane 4 r235: HELD then (applied since with another wrapper type, see MATCH above), build/r235/held-d82e0.patch: MATCH, fast and plain, and nothing else moves
// among the 234 functions of the five edited files (0xcf040, 0x184060, 0x188690 and 0xd9020 still match, 0xd9110 8,
// 0xfaa60 1160). Cause: retail hands 0x188690 its material index as a two-byte aggregate by value. Each call copies the
// field afresh (`xor r, r; mov r16, [esi + 0x7c]; push r`, never shared with the inlined test's load), 0x188690 keeps it
// on the stack and reads the whole slot, and 0xcf040 pushes its local's dword. The patch gives 0x188690's parameter and
// the fields passed to it (this record's +0x7c, the info's shield material, one field in each of the other two callers'
// files) the index wrapper type of 0x188690's own file, moved to include/impacts.h, and names the marker name here
// (`long marker_name = *(long *)entry;` ahead of the 0xb8d30 call, a one-use local that the match keeps). Held because
// 0xcf040's call line, inside a contributor's body, has to construct the wrapper explicitly: left to the implicit
// conversion it loses its match (236, a frame temporary). Tried on the way (fast): `inline` on 0x188690's definition 376
// (expanded at every site, 0xd9110 191); the wrapper parameter with the short wrapped at each call 198 (frame
// temporaries, 0xd9110 171); 0x188690 kept out of line and opaque 203 (same code, diagnostic); the field passed as a
// wrapper-typed lvalue 115 at 1272 bytes (the material block is retail's, scratch registers left). On that 115 form: the
// 0xd9b60 parameters as (data, friendly, definition, object_index) 115; one, two or three redundant paren pairs 115
// each; the region lookup as an inline accessor 115 (short parameter) or 306 (long); no region_index local 115; the
// region as a ternary 250; in the share loop a short local for the test 115, for the test and the call 98, a long local
// for the call 98, the count on the left of the test 115; the named marker name MATCH. Without the wrapper parameter
// the named marker name alone 193 (not kept); 0x188690 called through a pointer cast to the wrapper-parameter type
// matches this function but pins 0x188690's convention (0x188690 23, 0xcf040 7, 0x184060 123, 0xd9110 167).
// m3 lane 6 r221 (H2M fast): the held wrapper form re-applied, still MATCH. With an `operator short() const` added to the
// wrapper, contributor 0xd9020 needs no text change and the plain stores keep main's text (0xd82e0 MATCH, every matched
// neighbour as before), but 0xcf040's call line still needs the explicit construction: an implicit conversion of a
// by-value class-type argument builds a frame temporary (0xcf040 236, also with the constructor taking long), and a
// user-declared copy constructor changes the passing (0xd82e0 237, 0x184060 115, 0xd9110 162). HELD patch:
// build/r221/held-d82e0.patch (m3-lane6 worktree). On main's body: the material index bound by `short const &` for the
// test and both calls 203.
// M3 lane 14 r138 (fast; control 203): still BLOCKED-BY 0xcf040 (the held wrapper-parameter patch needs its call line,
// in a contributor's body). Retail's other callers support the aggregate reading: 0x184060 and 0xd9110 load the field
// fresh (`xor ecx, ecx; mov cx, [..]; push ecx`, which our matched 0x184060 gives with the short parameter), and 0xcf040
// stores a word into a stack slot and pushes the slot's whole dword, so an unsigned 16-bit parameter would not explain
// it. Tried in this file only: the two handles named (+0x14 first) 213; one element lookup for both handles 224 (1240 B,
// one call); the index in a long local cast back to short at the test and both calls 203; `amount * d5bc0(..)` 203; the
// material test as `!= NULL` 203.
// @retail 0xd82e0
void __stdcall function_d82e0(s_type_1e6529 *data, real damage, long object_index, s_damage_region_accumulator *accumulator)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition = (s_object_definition *)g_4e3b44[object->tag_index & 0xffff].bytes;
	s_damage_info *info = (s_damage_info *)function_d5b60(object_index);
	s_damage_definition *jpt = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
	s_damage_effect_definition *definition = (s_damage_effect_definition *)((byte *)jpt + 0x10);

	if (info && object_definition->model_tag_index != NONE)
	{
		byte *model = g_4e3b44[object_definition->model_tag_index & 0xffff].bytes;
		long marker_count = 0;
		byte marker_indices[k_maximum_damage_markers];
		real marker_scales[k_maximum_damage_markers];

		for (long i = 0; i < *(long *)(model + 0x68); i++)
		{
			byte *entry = *(byte **)(model + 0x6c) + i * 0x1c;
			short region_index = *(short *)(entry + 0xc);
			s_damage_info_region *region = NULL;

			if (region_index >= 0 && region_index < info->region_count)
				region = &info->regions[region_index];
			if (region && !(region->vitality > 0.0f))
				continue;

			s_object_marker marker;

			long marker_name = *(long *)entry;

			if (function_b8d30(object_index, marker_name, &marker, 1, false) == 1)
			{
				vector3f direction;

				direction.i = data->origin.x - marker.matrix.position.x;
				direction.j = data->origin.y - marker.matrix.position.y;
				direction.k = data->origin.z - marker.matrix.position.z;

				real distance = function_30bf0(&direction) - *(real *)(entry + 4);

				if (!(distance > 0.0f))
					distance = 0.0f;
				if (jpt->radius04 >= distance &&
					*(real *)(entry + 8) > acos(marker.matrix.forward.k * direction.k +
						marker.matrix.forward.j * direction.j + marker.matrix.forward.i * direction.i))
				{
					real range = jpt->radius04 - jpt->minimum_radius;
					real scale;

					if (range > 0.0f)
						scale = 1.0f - (distance - jpt->minimum_radius) / range;
					else
						scale = 1.0f;
					scale = PIN(scale, 0.0f, 1.0f);
					marker_indices[marker_count] = (byte)i;
					marker_scales[marker_count] = scale;
					marker_count++;
				}
			}
		}

		if (marker_count > 0)
		{
			bool friendly = false;
			real amount = function_d9b60(data, (byte const *)definition, object_index, &friendly);

			if (global_material_get(data->unknown7c.m_index))
			{
				amount = function_d5bc0(definition->damage_group, definition->damage_group_b,
					*(string_handle *)((byte *)function_188690(data->unknown7c) + 0x10),
					*(string_handle *)((byte *)function_188690(data->unknown7c) + 0x14)) * amount;
			}
			if (amount > 0.0f)
			{
				real total = 0.0f;
				real maximum_body = function_d5d20(object_index, friendly);
				real scale = (maximum_body > 0.0f ? 1.0f / maximum_body : 0.0f) * amount;
				long i;

				for (i = 0; i < marker_count; i++)
					total += marker_scales[i];
				for (i = 0; i < marker_count; i++)
				{
					byte *entry = *(byte **)(model + 0x6c) + marker_indices[i] * 0x1c;
					real share = 0.0f;

					if (total > 0.0001f)
						share = marker_scales[i] / total * scale;

					if (*(short *)(entry + 0xc) >= 0 && *(short *)(entry + 0xc) < info->region_count)
					{
						function_daaa0(info, object_index, &data->owner, *(short *)(entry + 0xc),
							share / info->regions[*(short *)(entry + 0xc)].vitality, accumulator);
					}
				}
			}
		}
	}

	for (long child_index = object->first_child_object_index; child_index != NONE; )
	{
		s_damage_object *child = DAMAGE_OBJECT(child_index);

		if (TEST_FIELD_BIT(child->flags04.permutation_child) && !TEST_FIELD_BIT(child->damage_flags.unknown7))
		{
			s_damage_region_accumulator child_accumulator;
			s_damage_report report;

			memset(&child_accumulator, 0, sizeof(child_accumulator));
			function_d82e0(data, damage, child_index, &child_accumulator);
			function_d9490(data, &child_accumulator, &report, child_index);
			if (g_4e6948->mode == 4)
				report.flags &= ~1;
			function_d9640(&report, child_index);
			if ((child_accumulator.flags & 4) && g_4e6948->mode != 4)
				function_b8540(child_index);
		}
		child_index = child->next_object_index;
	}
}

bool __stdcall function_cc010(long object_index, vector3f const *direction);
void __stdcall function_db210(s_type_1e6529 const *data, long vehicle_index);
void function_15cd90(long player_index, short identifier, long other_player_index);

enum
{
	k_maximum_damage_parents = 16
};

/* damages an object, and the objects it rides in: for each, the shield
   first, then the body and regions, then the aftermath */
// @retail 0xd7b80
void __stdcall function_d7b80(s_type_1e6529 *data, long object_index, short node_index, short unknown0c, short region_entry_index,
	vector3f const *unknown14)
{
	bool body_children = true;
	bool shield_children = true;
	bool friendly = false;
	s_damage_effect_tag *tag = (s_damage_effect_tag *)g_4e3b44[data->definition_index & 0xffff].bytes;
	s_damage_effect_definition *definition = &tag->definition;
	real amount = function_d9b60(data, (byte const *)&tag->definition, object_index, &friendly);
	real damage = amount;
	long objects[k_maximum_damage_parents];
	long object_count = 0;
	bool reported = false;

	if ((data->flags & 5) || (data->flags & 0x200))
	{
		objects[0] = object_index;
		object_count = 1;
	}
	else
	{
		long index = object_index;
		while (index != NONE)
		{
			objects[object_count++] = index;
			index = DAMAGE_OBJECT(index)->parent_object_index;
		}
	}

	s_damage_info *local_9127e6 = (s_damage_info *)function_d5b60(object_index);
	if (local_9127e6)
	{
		body_children = !((local_9127e6->flags >> 4) & 1);
		shield_children = !((local_9127e6->flags >> 6) & 1);
	}

	for (long i = object_count - 1; i >= 0; i--)
	{
		long current_index = objects[i];
		s_damage_object *object = DAMAGE_OBJECT(current_index);
		s_damage_info *info = (s_damage_info *)function_d5b60(current_index);
		s_object_definition *object_definition = (s_object_definition *)g_4e3b44[object->tag_index & 0xffff].bytes;
		s_damage_region_accumulator accumulator;

		memset(&accumulator, 0, sizeof(accumulator));
		accumulator.unknown18 = amount;
		accumulator.damage = damage;
		accumulator.unknown08 = NONE;
		if (i == 0)
			accumulator.flags |= 0x200;

		if (data->unknown7e != NONE && data->owner.player_index != NONE && ((1 << object->type) & 3) &&
			object->player_index != NONE)
		{
			function_15cd90(data->owner.player_index, data->unknown7e, object->player_index);
			data->unknown7e = NONE;
		}

		if (info && object_definition->model_tag_index != NONE)
		{
			byte *model = g_4e3b44[object_definition->model_tag_index & 0xffff].bytes;
			bool region_absorbs = false;

			accumulator.field_4_2 = info;
			if (node_index >= 0 && node_index < info->unknownc4)
				accumulator.unknown08 = *(short *)(info->unknownc8 + node_index * 0x10);
			if (current_index == object_index)
			{
				if (region_entry_index == NONE)
				{
					data->unknown7c.m_index = info->unknownce;
				}
				else
				{
					byte *entry = *(byte **)(model + 0x5c) + region_entry_index * 0x14;

					data->unknown7c.m_index = *(short *)(entry + 0x10);
					accumulator.unknown00 = entry;
				}
			}
			else if (data->flags & 1)
			{
				data->unknown7c.m_index = info->unknownce;
			}

			if (i == 0)
			{
				accumulator.unknown0c = unknown0c;
				accumulator.unknown10 = node_index;
				accumulator.unknown14 = (long)unknown14;
			}
			else
			{
				accumulator.unknown0c = NONE;
				accumulator.unknown10 = NONE;
				accumulator.unknown14 = 0;
			}

			long region_index = accumulator.unknown00 ? *(short *)((byte *)accumulator.unknown00 + 6) :
				info->default_region_index;

			if (region_index >= 0 && region_index < info->region_count && (info->regions[region_index].flags & 0x100))
				region_absorbs = true;

			if (damage == 0.0f && i == 0 && object->shield_vitality > 0.0f && !region_absorbs)
			{
				data->unknown7c = info->shield_material;
				data->unknown78 = object->shield_vitality;
			}

			if (damage > 0.0f || data->in_unknown_radius || data->unknown58 > 0.0f)
			{
				bool kill = (data->flags >> 2) & 1;
				s_damage_object *current = DAMAGE_OBJECT(current_index);

				current->owner_object_index = data->owner.object_index;
				current->owner_player_index = data->owner.player_index;
				current->owner_team = data->owner.team;
				if (friendly)
					accumulator.flags |= 0x20;
				if (data->owner.team != NONE && ((1 << object->type) & 3) &&
					!function_1df560(object->team, data->owner.team))
				{
					accumulator.flags |= 0x10;
				}

				if (i == 0 && object->parent_object_index == NONE && !(data->flags & 0x200) &&
					definition->side_effect == 2 && function_cc010(current_index, &data->direction) &&
					!TEST_FIELD_BIT(object->damage_flags.unknown7))
				{
					if (!((1 << ((s_damage_object_datum *)g_4e0300->data)[current_index & 0xffff].type) & 3) ||
						function_1df560(data->owner.team, DAMAGE_OBJECT(current_index)->team))
					{
						kill = true;
						*(byte *)&data->unknown84 = (*(byte *)&data->unknown84 & 0x3f) | 0x80;
					}
				}

				if (i + 1 < object_count)
					accumulator.damage = function_dc230(current_index, objects[i + 1], data) * damage;

				if (!(info->flags & 0x80) && !TEST_FIELD_BIT(object->damage_flags.unknown14) && kill &&
					!TEST_FIELD_BIT(object->damage_flags.body_depleted))
				{
					object->shield_vitality = 0.0f;
					function_d6a70(current_index);
					object->body_vitality = 0.0f;
					function_d6800(current_index, &data->owner, !((data->flags >> 7) & 1), false);
					accumulator.flags |= 0x41;
				}

				if (!(data->flags & 0x20) && !(definition->flags & 0x200) && (!region_absorbs || data->in_unknown_radius) &&
					object->maximum_shield_vitality > 0.0f)
				{
					if (i == 0 || shield_children && (info->flags & 1))
						function_d9110(current_index, definition, data, &accumulator);
				}

				if (g_4e6948->mode != 4 &&
					((1 << ((s_damage_object_datum *)g_4e0300->data)[current_index & 0xffff].type) & 2) && i == 0 &&
					accumulator.field_4_2 && (!(data->flags & 0x1000) || (info->flags & 0x100)))
				{
					function_db210(data, current_index);
				}

				if (!(definition->flags & 0x40) && (i == 0 || body_children && (accumulator.field_4_2->flags & 2)))
				{
					if ((data->flags & 1) || (data->flags & 0x100))
						function_d82e0(data, accumulator.damage, current_index, &accumulator);
					function_d8cb0(current_index, definition, data, &accumulator);
				}

				if (!reported &&
					(accumulator.shield_damage > 0.0001f || accumulator.unknown24 > 0.0001f || accumulator.unknown28 > 0.0001f))
				{
					if (accumulator.shield_damage > MAX(accumulator.unknown28, accumulator.unknown24))
					{
						data->unknown7c = accumulator.field_4_2->shield_material;
						data->unknown78 = object->shield_vitality;
					}
					else
					{
						data->unknown78 = PIN(object->body_vitality, 0.0f, 1.0f);
					}
					function_b7360(current_index);
					reported = true;
				}
			}
		}

		if (object->node_index != NONE && (accumulator.unknown2c || accumulator.unknown2e))
			function_dbc80(object_index, accumulator.unknown2c, accumulator.unknown2e);

		s_damage_report report;

		function_d9490(data, &accumulator, &report, current_index);
		if (g_4e6948->mode == 4)
			report.flags &= ~1;
		function_d9640(&report, current_index);
		if ((accumulator.flags & 4) && g_4e6948->mode != 4)
			function_b8540(current_index);
		damage = accumulator.damage;
	}
}

/* passes damage a vehicle takes on to its riders, scaled by their seats'
   entries in its damage info, and to the vehicles it carries */
// @retail 0xdb210
void __stdcall function_db210(s_type_1e6529 const *data, long vehicle_index)
{
	s_damage_definition *definition = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
	s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);
	s_damage_info *info = (s_damage_info *)function_d5b60(vehicle_index);
	byte *local_a2a045 = g_4e3b44[vehicle->tag_index & 0xffff].bytes;
	s_type_1e6529 rider_data = *data;
	s_unit_child_iterator iterator;

	function_d0590(vehicle_index, &iterator);
	rider_data.flags |= 0x200;
	while (function_d05c0(&iterator))
	{
		long unit_index = iterator.unit_index;
		s_damage_object *unit = DAMAGE_OBJECT(unit_index);
		real delta_x = unit->field_x221477.x - data->origin.x;
		real delta_y = unit->field_x221477.y - data->origin.y;
		real delta_z = unit->field_x221477.z - data->origin.z;
		real distance_squared = delta_z * delta_z + delta_y * delta_y + delta_x * delta_x;

		if (unit->unknown1fc == NONE || unit_index == data->unknown18)
			continue;
		if ((definition->flags14 & 1) && unit_index == data->owner.object_index)
			continue;
		if ((definition->flags14 & 8) && !function_1df560(unit->team, data->owner.team))
			continue;

		byte *seat = *(byte **)(local_a2a045 + 0x1cc) + unit->unknown1fc * 0xb0;

		for (long i = 0; i < info->unknownd8; i++)
		{
			byte *entry = info->unknowndc + i * 0x14;

			if (*(long *)entry == *(long *)(seat + 4))
			{
				real radius = *(real *)(entry + 8);
				real scale;

				if (radius * radius > distance_squared)
					scale = *(real *)(entry + 0xc) * definition->unknown48;
				else
					scale = *(real *)(entry + 0x10) * definition->unknown4c;
				rider_data.unknown5c = data->unknown5c * scale;
				function_d7b80(&rider_data, unit_index, NONE, NONE, NONE, NULL);
				break;
			}
		}
	}

	for (long child_index = vehicle->first_child_object_index; child_index != NONE; )
	{
		s_damage_object *child = DAMAGE_OBJECT(child_index);

		if (((1 << child->type) & 2) && child_index != NONE && function_d5b60(child_index))
			function_db210(&rider_data, child_index);
		child_index = child->next_object_index;
	}
}

/* sets or clears whether the objects of an object list, and their
   attached children, can't take damage */
// @retail 0xd87e0
void function_d87e0(long list_index, bool can_take_damage)
{
	long reference_index;
	long object_index = list_index;

	if (list_index != NONE)
	{
		reference_index = ((s_object_list_1dee50 *)g_4f55d8->data)[list_index & 0xffff].first_reference_index;
		object_index = function_1dee80(&reference_index);
	}

	while (object_index != NONE)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);

		if (!can_take_damage)
			object->damage_flags.unknown7 = true;
		else
			object->damage_flags.unknown7 = false;
		for (long child_index = object->first_child_object_index; child_index != NONE; )
		{
			s_damage_object *child = DAMAGE_OBJECT(child_index);

			if (TEST_FIELD_BIT(child->flags04.permutation_child))
			{
				if (!can_take_damage)
					child->damage_flags.unknown7 = true;
				else
					child->damage_flags.unknown7 = false;
			}
			child_index = child->next_object_index;
		}
		object_index = function_x457076(&reference_index);
	}
}

/* how many of the model markers of a name an object and its attached
   children are missing */
// @retail 0xd88f0
short __stdcall function_d88f0(long object_index, long marker_name)
{
	short missing_count = 0;

	for (long index = object_index; index != NONE; )
	{
		s_damage_object_datum *datum = (s_damage_object_datum *)datum_get_inlined(g_4e0300, index);
		s_damage_object *object = NULL;

		if (datum && (1 << datum->type))
		{
			object = datum->object;
			if (object && (object_index == index || TEST_FIELD_BIT(object->flags04.permutation_child)))
			{
				long model_index = *(long *)(g_4e3b44[object->tag_index & 0xffff].bytes + 0x38);

				if (model_index != NONE)
				{
					byte *model = g_4e3b44[model_index & 0xffff].bytes;
					long marker_count = *(long *)(model + 0x68);

					for (long i = 0; i < marker_count; i++)
					{
						byte *entry = *(byte **)(model + 0x6c) + i * 0x1c;

						if (*(string_handle *)entry == marker_name)
						{
							s_object_marker marker;

							if (!function_b8d30(index, *(string_handle *)entry, &marker, 1, false))
								missing_count++;
						}
					}
				}
			}
		}
		if (index == NONE)
			break;
		if (index == object_index)
			index = object->first_child_object_index;
		else
			index = object->next_object_index;
	}
	return missing_count;
}

/* damages an object's region of a name */
// @retail 0xd8a40
void function_d8a40(long object_index, string_handle region_name, real damage)
{
	if (object_index != NONE)
	{
		s_damage_info *info = (s_damage_info *)function_d5b60(object_index);

		if (info && region_name && region_name != NONE)
		{
			long region_index;

			for (region_index = 0; region_index < info->region_count; region_index++)
			{
				if (info->regions[region_index].name == region_name)
					break;
			}
			if (region_index != info->region_count)
			{
				s_damage_region_accumulator accumulator;

				memset(&accumulator, 0, sizeof(accumulator));
				function_daaa0(info, object_index, g_467420, region_index, damage, &accumulator);
				if (accumulator.unknown2c || accumulator.unknown2e)
					function_dbc80(object_index, accumulator.unknown2c, accumulator.unknown2e);
				if (accumulator.flags & 4)
					function_d6bc0(object_index);
			}
		}
	}
}

bool function_cc410(long unit_index);
void function_155b60(long unit_index);

/* kills an object outright with the globals' default damage (falling,
   for one), reporting it as maximum damage */
// Setting `data.flags |= 4` right after `data.unknown54 = 1.0f` (before the accumulator stores) puts the `or edx, 4`
// in retail's place. The `lea`s for 0xd9490 come out in retail's order (report, accumulator, data) only with its
// parameters in the order data, accumulator, report.
// @retail 0xdc0a0
void function_dc0a0(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
	{
		byte *damage_globals = *(byte **)((byte *)g_4e034c + 0x144);

		if (*(long *)(damage_globals + 0x14) != NONE)
		{
			bool unknown = ((1 << object->type) & 3) ? function_cc410(object_index) : false;

			if ((1 << object->type) & 1)
			{
				vector3f velocity;

				function_ba1d0(object_index, &velocity, NULL);
				if (*((byte *)object + 0x3dc) == 1 && -velocity.k > *(real *)(damage_globals + 0x5c) &&
					object->player_index != NONE)
				{
					function_155b60(object_index);
				}
			}

			function_d6a70(object_index);
			object->body_vitality = 0.0f;
			function_d6800(object_index, g_467420, true, false);

			s_type_1e6529 data;
			s_damage_region_accumulator accumulator;
			s_damage_report report;

			function_d6660(&data, *(long *)(damage_globals + 0x14));
			memset(&accumulator, 0, sizeof(accumulator));
			data.unknown54 = 1.0f;
			data.flags |= 4;
			accumulator.shield_damage = 1.0f;
			accumulator.unknown28 = 1.0f;
			accumulator.unknown08 = NONE;
			accumulator.flags = 0x49;
			accumulator.unknown18 = 3.4028235e38f;
			function_d9490(&data, &accumulator, &report, object_index);
			if (unknown)
				report.unknown50 = 0;
			function_d9640(&report, object_index);
		}
	}
}

struct s_collision_result_1697c0
{
	byte unknown00[8];
	point3f point;
	byte unknown14[0x24 - 0x14];
	short unknown24;
	byte unknown26[0x5c - 0x26];
};

bool __stdcall function_1697c0(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_result_1697c0 *result);
vector3f *function_11d000(vector3f const *v, vector3f *out);
long function_baf80(long object_index);

#include "collision_test_points.h"

/* whether the structure blocks damage from the damage's origin to a point
   on an object; around units, four rays offset sideways by the
   definition's spread must all be blocked */
// @retail 0xd6f90
bool function_d6f90(long object_index, point3f const *point, s_type_1e6529 const *data)
{
	s_damage_definition *definition = (s_damage_definition *)g_4e3b44[data->definition_index & 0xffff].bytes;
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_collision_result_1697c0 collision;

	if (((1 << object->type) & 3) && definition->ray_spread > 0.0001f)
	{
		vector3f offset;
		vector3f side;
		vector3f up;
		real side_scale;
		real up_i;
		real up_scale;
		bool result;

		vector3d_from_points3d(&data->origin, point, &offset);
		function_30bf0(function_11d000(&offset, &side));
		cross3f(&offset, &side, &up);
		function_30bf0(&up);

		for (long i = 0; i < 4; i++)
		{
			collision.unknown24 = NONE;
			switch (i)
			{
			case 0:
				side_scale = definition->ray_spread;
				offset.i = side.i * side_scale;
				offset.j = side.j * side_scale;
				offset.k = side.k * side_scale;
				break;
			case 1:
				side_scale = -definition->ray_spread;
				offset.i = side.i * side_scale;
				offset.j = side.j * side_scale;
				offset.k = side.k * side_scale;
				break;
			case 2:
				up_i = up.i;
				up_scale = definition->ray_spread;
				offset.i = up_i * up_scale;
				offset.j = up.j * up_scale;
				offset.k = up.k * up_scale;
				break;
			case 3:
				up_i = up.i;
				up_scale = -definition->ray_spread;
				offset.i = up_i * up_scale;
				offset.j = up.j * up_scale;
				offset.k = up.k * up_scale;
				break;
			}

			function_1697c0(0x4a08c2d, &data->origin, &offset, damage_object_root(object_index), data->unknown18,
				&collision);

			point3f start = collision.point;

			result = collision_test_points(0x14a08c2d, &start, point, damage_object_root(object_index),
				data->unknown18, &collision);
			if (!result)
				break;
		}
		return result;
	}
	else
	{
		collision.unknown24 = NONE;
		return collision_test_points(0x14a08c2d, &data->origin, point, function_baf80(object_index), data->unknown18,
			&collision);
	}
}

/* whether an object's damage section with these two keys is in the first
   (0xdb4c0) or second (0xdb540) of its section masks */
// @retail 0xdb4c0
bool function_db4c0(long object_index, long key_a, long key_b)
{
	s_damage_info *info = (s_damage_info *)function_d5b60(object_index);
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (info)
	{
		for (long i = 0; i < info->unknowne0; i++)
		{
			byte *section = info->unknowne4 + i * 0x14;

			if (*(short *)(section + 0x12) == key_b && *(short *)(section + 0x10) == key_a)
			{
				result = (object->unknowne0 & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

// @retail 0xdb540
bool function_db540(long object_index, long key_a, long key_b)
{
	s_damage_info *info = (s_damage_info *)function_d5b60(object_index);
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	bool result = false;

	if (info)
	{
		for (long i = 0; i < info->unknowne0; i++)
		{
			byte *section = info->unknowne4 + i * 0x14;

			if (*(short *)(section + 0x12) == key_b && *(short *)(section + 0x10) == key_a)
			{
				result = (object->unknowne2 & (1 << i)) != 0;
				break;
			}
		}
	}
	return result;
}

/* restores an object's damage state: clears its damage flags and the
   destroyed permutations of its regions that can be restored */
// @retail 0xdb5c0
void function_db5c0(long object_index)
{
	if (g_4e6948->mode != 4)
	{
		s_damage_object *object = DAMAGE_OBJECT(object_index);
		s_damage_info *info = (s_damage_info *)function_d5b60(object_index);

		*(word *)&object->damage_flags = 0;
		if (info)
		{
			s_object_region_state *states = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < info->region_count; i++)
			{
				s_damage_info_region *region = &info->regions[i];

				if (region->flags & 0x10)
				{
					states[i].destroyed_permutations = 0;
					if (region->unknown34 != NONE)
						function_ba6f0(object_index, region->unknown34, 0, true);
				}
			}
		}
	}
}

/* when no biped is left among a vehicle's children, lets it be destroyed
   again and clears its regions' damage levels */
// score 44 (was 62): the rest comes from function_d0620's convention. Retail passes it the
// iterator in ebx (object in eax) and keeps ebx as the zero constant afterwards, so no_bipeds
// lives in the frame; ours (d0620 is unmatched in unknown_0d0690.cpp) passes the iterator on
// the stack and keeps no_bipeds in bl. The tail loop after the vehicle update is otherwise
// identical (unsigned region_states_size / 8, state pointer loaded after the vitality clamp).
// @retail 0xdb670
void function_db670(long object_index, long vehicle_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);

	if (!TEST_FIELD_BIT(object->damage_flags.body_depleted))
	{
		bool no_bipeds = true;
		s_object_child_iterator iterator;

		function_d0620(&iterator, vehicle_index);
		while (function_d0690(&iterator))
		{
			if ((1 << DAMAGE_OBJECT(iterator.child_index)->type) & 1)
				no_bipeds = false;
		}
		if (no_bipeds)
		{
			s_damage_object *vehicle = DAMAGE_OBJECT(vehicle_index);

			vehicle->damage_flags.unknown12 = false;
			if (0.25f > vehicle->body_vitality)
				vehicle->body_vitality = 0.25f;

			s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = (dword)(long)object->region_states_size / sizeof(s_object_region_state); i > 0; i--, state++)
			{
				if (state->unknown02 > 0)
				{
					state->unknown02 = 0;
					state->damage_level_ticks = 0;
				}
			}
		}
	}
}

/* a permutation destroyed elsewhere (over the network): starts its delayed
   effect, or destroys it here */
// @retail 0xdb760
void function_db760(long region_index, long object_index, long permutation_index, long mode)
{
	s_damage_info *info = (s_damage_info *)function_d5b60(object_index);

	if (info)
	{
		s_damage_owner owner = { 0 };

		owner.object_index = NONE;
		owner.player_index = NONE;
		owner.team = NONE;
		if (mode == 1)
		{
			s_damage_info_permutation *permutation = &info->regions[region_index].permutations[permutation_index];

			function_d9d60(object_index, permutation->unknown38, permutation->effect_index, &owner,
				(permutation->flags >> 20) & 1);
		}
		else
		{
			s_damage_region_accumulator accumulator = { 0 };

			function_da110(permutation_index, info, object_index, &owner, region_index, &accumulator);
		}
	}
}

real function_1588b0(long player_index, long mode);
void function_13a6e8(long player_index, real amount);
bool function_138880();

/* an object's damage per tick: delayed permutations, stun timers, shield
   and body recharge, the regions' damage levels and the recent damage;
   returns whether anything changed */
// MiniMax C (11-20): no new form, no lower score (194 in the full image, 357 in the reduced image): a `word` local holding the
// team and read at both 0x1e9720 calls moves the frame's other homes and scores 418, and retail's `xor ecx, ecx` ahead of the
// team word comes from its callee taking the team as a 32-bit value where this file declares it `short`, which would change
// every other 0x1e9720 caller in the tree: BLOCKED-BY 0x1e9720's declaration.
// MiniMax C (11-19): no new form, no lower score (194 in the full image, 357 in the reduced image this lane measures):
// retail's 0xda110 takes its first argument in eax while this file declares it __stdcall, so the permutation still
// travels on the stack; changing that declaration would move the call setup of every caller across the tree, which
// this lane cannot check: BLOCKED-BY 0xda110.
// MiniMax E (11-17): no new form, no lower score (194): the first block still masks the index in eax where retail copies it into esi and masks the copy, and the blocks after that then sit at other offsets, so the calls and the jumps below compare one instruction out.
// MiniMax I (11-16): no new form, no lower score (357): the body is two bytes longer than retail's and the first difference is
// the schedule of the mask and the word store (retail moves the mask into ESI and stores the word first, this
// build masks in EAX and stores the word after the move).
// MiniMax I (11-14), NOT kept at review (a one-use team local at each call and a score-picked statement order are kept only with a match; 0xd5de0 357 -> 330 back to main): score 117 (was 194): the object's team read into one `word` local that both 0x1e9720 calls use (retail's `xor ecx, ecx; mov cx` at both), and the body block's info branch takes its rate before its maximum, so retail's XMM2 (maximum) and XMM0 (rate) loads come out in that order.
// MiniMax C (11-14): no new form, no lower score (194 in the full image, 357 in the reduced image this lane measures): the
// 0xda110 permutation still arrives in EAX where retail keeps its convention, the flag pairs still merge into one word test and the
// second 0x138880 is still inlined where retail calls it: BLOCKED-BY 0xda110.
// MiniMax I (11-15): no new form, no lower score (194 in the full image, 357 in the reduced image this lane measures): the flag pairs still merge into one word test at three sites, retail takes the 0xda110 permutation in a register where this build uses another, and the second 0x138880 is still inlined where retail calls it.
// MiniMax S (11-15): no new form, no lower score (194): the 0xda110 permutation still arrives in EAX where retail keeps its convention, the flag pairs still merge into one word test and the second 0x138880 is still inlined where retail calls it: BLOCKED-BY 0xda110.
// MiniMax E (11-20): no new form, no lower score (194): the flag pairs still merge into one word test at three sites, the 0xda110 permutation still arrives where retail keeps its own convention, and the second 0x138880 is still inlined where retail calls it: BLOCKED-BY 0xda110.
// score 194 (was 229): 229 before m3 lane 7 r155's 0xda110 convention; 400, 402, 607 before that; at r94's start 2148 bytes against 2170, frame 0x70. Round 75 (b4E) walked every block against retail 0xd5de0-0xd6657:
// one behaviour fix (the region decay else arm also runs when `info->region_count <= i`, retail 0xd6518 jle -> 0xd6571); every other test,
// field, callee, argument order and float op agrees. `if (shield > max) {clamp} else {changed}` arm order: no change (393 alone, 400 with the callers, the same as without it). Left: flag pairs that cross the word's bytes merge into one `and word` (three
// sites, each a line short, which shifts what follows), retail takes the 0xda110 permutation in EAX (`mov eax, esi`, BLOCKED-BY 0xda110's
// convention), `xor ecx, ecx` ahead of the team word at both 0x1e9720 calls, bounds and info in swapped frame slots, the 0x80 notify
// arguments hoisted over the clamp test, the second 0x138880 inlined (retail calls it), and scratch rotation in the region loop.
// Round 74 (m3 lane 1): `/ sizeof` without a cast (retail `shr`), one exit, flag writes through a flags pointer so they don't share the
// test's word load (retail's byte and/or), the permutation named after the owner copies, `>=` and `!(a > b)` arm orders, 0xd8b50's flag first, region pointer.
// Flag writes: direct bitfields 543 at 2193; existing word_flags_set 284 at 2170 but it loses matched 0xc2d00 (any inlined setter
// here does: an object-level one too, 543); the second flag of each pair through the object 284 at 2170 (two paths to one field to
// stop the merge: not kept, needs a ruling); word pointer or SET_FLAG through it 402; byte pointer, byte array or byte bitfields,
// through the object or a pointer, 457-472, register RMW. Figures below are on the 284 form. Bool locals for 0xd8b50's flag 281, masked 27 (direct 284, masked 38: one-use locals, not kept). `word team` at the two calls
// fixes the xor but is one-use (not kept). One maximum for shield and body 284 (slots rotate), with rate, recharge and stun shared 299; names don't move
// the slots (bounds renamed 290). Recharge spellings 299 each; ternary arms 299; `dword pending` 496; permutation `&= 7` 281; second
// 0x138880 nested, arms swapped: still inlined. --fast leaves src/juggernaut.cpp out, and 0x1588b0 only leaves xmm3 alone with it in:
// add 0x192950 to a fast check of this function.
// m3 lane 1 r94 (plain full checks): 400 -> 394 with the walk kept for 0xd9d60; every flag write through the existing
// word_flags_set on a word view of the damage flags declared beside them in the object (round 74's 284 form, whose one loss,
// 0xc2d00, no longer happens) 278 at 2170 bytes (kept; bits named after the members, same code); the 0x80 notify written once
// after the recharge/stun if/else instead of in its three arms 229 (kept: retail calls it in each arm through tail
// duplication, without our hoist of its arguments over the clamp test); only the two clamp arms merged 373. On 229: the clamp
// test positive with the clamp arm first 285 (2159 bytes, masked 38 -> 27: the notify block then agrees, the shortfall is
// the two 0xd8b50 flags); that with bool locals for those flags 278 at 2170, masked 23 (retail's byte temp; one-use, not
// kept); the body maximum and rate as ternaries 229, the stun count declared with them 229, the shield rate as an if/else
// 229, the two 0xd8b50 flags read through the word view 229 (all same code). Left (masked 38): 0xda110's convention at its
// call (ours region EAX + permutation ECX, retail permutation EAX), `xor ecx, ecx` before both team calls, the clamp arm
// order, the second 0x138880 inlined (retail calls it, so its stun count sits in SI), the 0xd8b50 flag temps.
// m3 lane 7 r160 (fast with 0x192950, 0xd9f70 and 0xd8b50, control 194): the clamp test positive with the clamp arm first 251
// (2158 bytes); the permutation index named before the owner copies 245; read through the `pending_permutation` bitfield 194
// (same code); the team passed as `(word)object->team` 194 (no `xor ecx, ecx`); a one-use `word team` local at both 0x1e9720
// calls 159 (retail's `xor ecx, ecx; mov cx` at both; not kept, one-use locals): retail's team argument is a zero-extended
// 16-bit variable, where 0xd5d20 and 0xd5d80 sign-extend a short one.
// MiniMax R (11-17): no new form, no lower score (194): the flag pairs still merge into one word test at three sites, retail takes the 0xda110 permutation in a register where this build uses another, and the second 0x138880 is still inlined where retail calls it.
// MiniMax S (11-17): no new form, no lower score (194): the flag pairs still merge into one word test at three sites, retail takes the 0xda110 permutation in a register where this build uses another, and the second 0x138880 is still inlined where retail calls it.
// m3 lane 12 r156 (fast with 0x192950, 0xd9f70, 0xd8b50, 0xda110 and 0x138880; control 194, aligned 196): the body
// recharge test as nested ifs (maximum, then rate) 194, the body block's guard as nested ifs 194, both 194 (same code
// each: the second 0x138880 stays inlined, so its site frequency does not follow `&&` against nested tests); one `word
// team` local at the top of the info block for both recharge calls 354, the same as `short` 354. Diagnostics (one-use
// locals and a score-picked arm order, reverted): one-use `word team` locals at both calls 159 at 2172 B but aligned 194
// (the positional gain is the length); the clamp arm first with bool locals for both 0xd8b50 flags 244 at 2170 B; those
// three together 165 at 2170 B (aligned 165; left: the `& 7` copy order, a zero's register, and the body block from the
// inlined 0x138880 on).
// m3 lane 6 r218 (fast with 0x192950, 0xd9f70, 0xd8b50, 0xda110 and 0x138880, control 194; the held form also in a plain check).
// HELD (needs the owner's OK), build/r218/held-0xd5de0.patch: this function MATCHES byte for byte (2170/2170; 0xd8b50, the
// other callees and the caller 0xbc470 as before) with 0xd8b50's flag parameter declared first (at both calls retail loads
// the three address registers and pushes the flag last; 0xd8b50 itself still matches) plus these forms here: an implied
// `stun_ticks != 0 &&` ahead of the second 0x138880 test (the link-time inliner's limit follows how often it estimates a
// site runs, and one more test in front makes that test a call as in retail), a `word team` local at each 0x1e9720 call, a
// bool local for each 0xd8b50 flag, the info branch reading its rate before its maximum, `pending & 7` written at both of
// its uses, the shield clamp test held in a named bool with the clamp arm first, and the last loop reading `states[i]` at
// each use. 0xd8b50 is a contributor's function, so the body here is main's and nothing of this is kept.
// Counts on the way (each form added to the ones before): implied test 231 (2170 bytes), word team locals 179, bool flag
// locals 192 (2180), rate-first info branch 24, 0xd8b50's flag first 16, `pending & 7` at both uses 13, then the clamp
// test: positive 172, parenthesised 172, `!!` 172, `!(shield <= maximum)` 174, a double negation 172, `!(maximum >=
// shield)` 4, `!= false` 2, a named bool 2; on the 2 the last loop: the region pointer at the loop top 132, `state++, i++`
// 7, `i < info->region_count` 4, indexed states with a state local 3 (four spellings), `states[i]` at each use MATCH.
// The same body without the 0xd8b50 reorder 8 (the flag pushed ahead of the three address registers at both calls),
// without the implied test 134, without the rate-first info branch 179. With the positive clamp test the body block's
// float registers move (zero in xmm3, rate in xmm1), whatever the body block's own order: declaration, either branch,
// ternaries, nested tests, recharge spellings and one to three redundant parentheses 169 each, one maximum for shield and
// body 190 (slots rotate), the 0x80 notify in each arm 199 and 200; the two-step `&= 7` 169 (same code).
// @retail 0xd5de0
bool function_d5de0(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_damage_info *info = (s_damage_info *)function_d5b60(object_index);
	bool changed = false;

	if (((1 << object->type) & 3) && g_4e6948->state == 1 && g_4f55e4 && object->player_index != NONE)
		object->shield_stun_ticks = 10;
	if (info)
	{
		byte *bounds = NULL;

		if (info->region_count > 0)
		{
			long state_count = object->region_states_size / sizeof(s_object_region_state);
			s_object_region_state *state = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < state_count; i++, state++)
			{
				word pending = state->pending;

				if ((word)(pending >> 3) > 0)
				{
					pending = (word)((((pending >> 3) - 1) << 3) | (pending & 7));
					changed = true;
					state->pending = pending;
					if (!(pending & 0xfff8))
					{
						s_damage_object *current = DAMAGE_OBJECT(object_index);
						s_damage_owner owner;

						owner.object_index = current->owner_object_index;
						owner.player_index = current->owner_player_index;
						owner.team = current->owner_team;

						if (function_d9f70(i, pending & 7, info, object_index))
						{
							s_damage_region_accumulator accumulator;

							memset(&accumulator, 0, sizeof(accumulator));
							function_da110(pending & 7, info, object_index, &owner, i, &accumulator);
							if (accumulator.unknown2c || accumulator.unknown2e)
								function_dbc80(object_index, accumulator.unknown2c, accumulator.unknown2e);
							if (accumulator.flags & 4)
								function_d6bc0(object_index);
						}
					}
				}
			}
		}

		if (((1 << object->type) & 3) && object->unknown12c != NONE)
			bounds = (byte *)function_1e4a10(*(long *)(g_4f55f0->data + (object->unknown12c & 0xffff) * 0x888 + 0x54));

		if (TEST_FIELD_BIT(object->damage_flags.unknown13))
		{
			s_damage_owner owner;

			object_get_damage_owner(object_index, &owner);
			function_d6800(object_index, &owner, true, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown13_bit, false);
		}
		if (TEST_FIELD_BIT(object->damage_flags.unknown5) || TEST_FIELD_BIT(object->damage_flags.unknown6) ||
			TEST_FIELD_BIT(object->damage_flags.unknown10))
		{
			if (g_4e6948->mode != 4)
			{
				function_dbfb0(object_index, NULL, TEST_FIELD_BIT(object->damage_flags.unknown6),
					TEST_FIELD_BIT(object->damage_flags.unknown10), false);
			}
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown5_bit, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown6_bit, false);
			word_flags_set(&object->damage_flags_word, _damage_object_flag_unknown10_bit, false);
		}

		long state = g_4e6948->state;
		real maximum_shield = 1.0f;

		if (state == 2 && ((1 << object->type) & 3) && object->player_index != NONE)
			maximum_shield = function_1588b0(object->player_index, 2);

		if (!TEST_FIELD_BIT(object->damage_flags.body_depleted) && object->maximum_shield_vitality > 0.0f)
		{
			if (TEST_FIELD_BIT(object->damage_flags.shield_double_charged))
			{
				object->shield_vitality += 2.0f / (g_510c54->field_2_3 * 2.0f);
				if (object->shield_vitality >= 3.0f)
				{
					object->shield_vitality = 3.0f;
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_double_charged_bit, false);
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				}
				else
				{
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, true);
					changed = true;
				}
			}
			else if (object->shield_vitality > maximum_shield && state == 2)
			{
				long player_index = unit_get_player_index(object_index);
				real drain = 2.0f / (g_510c54->field_2_3 * 90.0f);
				real excess;

				excess = object->shield_vitality - 1.0f;
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				if (drain > excess)
				{
					object->shield_vitality = maximum_shield;
					if (player_index != NONE)
						function_13a6e8(player_index, excess);
				}
				else
				{
					object->shield_vitality -= drain;
					if (player_index != NONE)
						function_13a6e8(player_index, drain);
				}
				function_a7a30(object_index, 0x80);
				changed = true;
			}
			else if (maximum_shield > object->shield_vitality)
			{
				short stun_ticks = object->shield_stun_ticks;

				if (stun_ticks == 0)
				{
					real rate = bounds ? *(real *)(bounds + 0x6c) : *(real *)((byte *)info + 0xd0);
					real recharge = g_510c54->rate * rate;

					if ((1 << object->type) & 3)
					{
						word team = object->team;

						recharge = function_1e9720(3, team) * recharge;
					}
					if (TEST_FIELD_BIT(object->damage_flags.shield_depleted))
					{
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_depleted_bit, false);
						function_ba7f0(object_index, NONE, 2, 0);
					}
					if (!TEST_FIELD_BIT(object->damage_flags.shield_recharging))
					{
						s_damage_owner owner;

						object_get_damage_owner(object_index, &owner);
						function_176780(object_index, (s_effect_owner const *)&owner, 0.0f, *(long *)((byte *)info + 0xb8), 0.0f,
							NULL, NULL);
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, true);
					object->shield_vitality += recharge;
					bool overcharged = object->shield_vitality > maximum_shield;

					if (overcharged)
					{
						object->shield_vitality = maximum_shield;
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
						word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_damaged_bit, false);
					}
					else
					{
						changed = true;
					}
				}
				else
				{
					if (!function_138880() && stun_ticks != 0x7fff)
					{
						object->shield_stun_ticks = stun_ticks - 1;
						changed = true;
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
				}
				function_a7a30(object_index, 0x80);
			}
			else
			{
				word_flags_set(&object->damage_flags_word, _damage_object_flag_shield_recharging_bit, false);
			}
		}

		if (object->maximum_body_vitality > 0.0f && !TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			real maximum_body;
			real rate;

			if (bounds)
			{
				maximum_body = *(real *)(bounds + 0x14);
				rate = *(real *)(bounds + 0x68);
			}
			else
			{
				rate = *(real *)((byte *)info + 0xd4);
				maximum_body = *(real *)((byte *)info + 0x38);
			}
			if (maximum_body > object->body_vitality && rate > 0.0f)
			{
				short stun_ticks = object->body_stun_ticks;

				if (stun_ticks == 0)
				{
					real recharge = g_510c54->rate * rate;

					if ((1 << object->type) & 3)
					{
						word team = object->team;

						recharge = function_1e9720(3, team) * recharge;
					}
					word_flags_set(&object->damage_flags_word, _damage_object_flag_body_recharging_bit, true);
					object->body_vitality += recharge;
					if (object->body_vitality > maximum_body)
					{
						object->body_vitality = maximum_body;
						word_flags_set(&object->damage_flags_word, _damage_object_flag_body_recharging_bit, false);
					}
					else
					{
						changed = true;
					}
				}
				else if (stun_ticks != 0 && !function_138880())
				{
					object->body_stun_ticks = stun_ticks - 1;
					changed = true;
				}
				function_a7a30(object_index, 0x40);
			}
		}

		if (object->maximum_body_vitality > 0.0f && !TEST_FIELD_BIT(object->damage_flags.body_depleted))
		{
			long state_count = object->region_states_size / sizeof(s_object_region_state);
			s_object_region_state *states = (s_object_region_state *)((byte *)object + object->region_states_offset);

			for (long i = 0; i < state_count; i++)
			{
				if (states[i].unknown02 > 0)
				{
					if (states[i].damage_level_ticks == 0 && info->region_count > i)
					{
						s_damage_info_region *region = &info->regions[i];

						if (*(real *)((byte *)region + 0x2c) > 0.0f)
						{
							real decay = g_510c54->rate * *(real *)((byte *)region + 0x2c) * 255.0f;
							long amount;

							__asm
							{
								fld decay
								fistp amount
							}
							if ((long)states[i].unknown02 > amount)
							{
								states[i].unknown02 -= (byte)amount;
							}
							else
							{
								states[i].unknown02 = 0;
								continue;
							}
							changed = true;
						}
					}
					else
					{
						states[i].damage_level_ticks--;
						changed = true;
					}
				}
			}
		}

		/* retail passes the character's vitality properties ([esp+0x14] at
		   0xd6598, NULL for a unit no actor drives), not the damage info */
		bool body_depleted = TEST_FIELD_BIT(object->damage_flags.body_depleted);

		changed |= function_d8b50(body_depleted, &object->unknownf8, &object->unknown100, (char *)&object->unknown109, bounds);
		if (TEST_FIELD_BIT(object->damage_flags.unknown11))
		{
			if ((char)object->unknown108 > 0)
			{
				object->unknown108--;
				object->unknownf4 = object->unknownfc + object->unknownf4;
			}
			changed = true;
		}
		else
		{
			bool shield_depleted = TEST_FIELD_BIT(object->damage_flags.shield_depleted);

			changed |= function_d8b50(shield_depleted, &object->unknownf4, &object->unknownfc, (char *)&object->unknown108, bounds);
		}
	}
	return changed;
}

/* an object's render model sections by list (unknown_181a80.cpp) */
struct s_section_list
{
	byte sections[0x40];
	long count;
};

struct s_section_lists
{
	long count;
	s_section_list lists[256];
	s_section_list unlisted;
};

s_section_lists *function_181a80(s_section_lists *lists, long object_index, bool all_sections);

#include "physics_constraint_iterator.h"
long render_model_find_marker_group(long render_model_index, long index);

PRIVATE inline long damage_section_list_size(s_section_lists *lists, long list_index)
{
	return list_index == NONE ? lists->unlisted.count : lists->lists[list_index].count;
}

PRIVATE inline long damage_section_list_entry(s_section_lists *lists, long list_index, long i)
{
	return list_index == NONE ? (char)lists->unlisted.sections[i] : (char)lists->lists[list_index].sections[i];
}

/* the model node a physics node belongs to (a copy of
   render_model_find_marker_group, 0x16d890) */
PRIVATE inline long model_find_physics_node(long model_index, short physics_node)
{
	byte *model = g_4e3b44[model_index & 0xffff].bytes;
	long result = NONE;

	for (long i = 0; i < *(long *)(model + 0x70); i++)
	{
		if ((short)*(char *)(*(byte **)(model + 0x74) + i * 0x10 + 5) == physics_node)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* the model nodes still joined to a node through constraints that hold
   (those whose damage sections are intact) */
// @retail 0xdb810
dword function_db810(long object_index, long node_index)
{
	byte *object_definition = g_4e3b44[DAMAGE_OBJECT(object_index)->tag_index & 0xffff].bytes;
	dword node_mask = 1 << node_index;
	long model_index = *(long *)(object_definition + 0x38);

	if (model_index != NONE)
	{
		byte *model = g_4e3b44[model_index & 0xffff].bytes;

		if (*(long *)(model + 0x24) != NONE)
		{
			s_section_lists lists;
			byte *physics;
			bool changed;

			function_181a80(&lists, object_index, true);
			physics = g_4e3b44[*(long *)(model + 0x24) & 0xffff].bytes;
			node_mask |= 1 << node_index;
			do
			{
				s_physics_constraint_iterator iterator;

				changed = false;
				iterator.physics = g_4e3b44[*(long *)(model + 0x24) & 0xffff].bytes;
				function_1eb110(&iterator);
				for (;;)
				{
					long element_size;
					byte *constraint = damage_constraint_element(&iterator, &element_size);

					if (!constraint)
						break;
					if (!function_db4c0(object_index, iterator.type, iterator.index))
					{
						word list_a = *(word *)(constraint + 4);
						if (list_a != 0xffff)
						{
							word list_b = *(word *)(constraint + 6);

							if ((short)list_b != NONE)
							{
								for (long i = 0; i < damage_section_list_size(&lists, (short)list_a); i++)
								{
									for (long j = 0; j < damage_section_list_size(&lists, (short)list_b); j++)
									{
										long section_a = damage_section_list_entry(&lists, (short)list_a, i);
										long section_b = damage_section_list_entry(&lists, (short)list_b, j);

										if (section_a != NONE && section_b != NONE)
										{
											byte *rows = *(byte **)(physics + 0x3c);
											byte *row_a = rows + section_a * 0x90;
											byte *row_b = rows + section_b * 0x90;
											long node_a = model_find_physics_node(*(long *)(object_definition + 0x38), *(short *)(row_a + 2));
											long node_b = model_find_physics_node(*(long *)(object_definition + 0x38), *(short *)(row_b + 2));

											if (node_a != NONE && node_b != NONE)
											{
												dword bit_b = 1 << node_b;
												dword bit_a = 1 << node_a;

												if (((node_mask & bit_a) != 0) ^ ((node_mask & bit_b) != 0))
												{
													node_mask |= bit_a | bit_b;
													changed = true;
												}
											}
										}
									}
								}
							}
						}
					}
					function_1eb160(&iterator);
				}
			} while (changed);
		}
	}
	return node_mask;
}

/* the model node of the object's lowest ranked physics node */
// MiniMax B (11-19): no new form tried this round, no lower score (4): the two remaining differences are the mask's
// position (after `push ebp` here, before it in retail) and the tag entry's register (edx here, eax in retail), not
// stack slots; the earlier rounds' local and cast forms and a permuter with annealing (110 tries, round 11-16) leave
// them alone.
// MiniMax C (11-15): no new form, no lower score (4): the tag index is still masked after `push ebp` where retail masks it before, and the tag entry is still loaded into edx where retail reuses eax.
// MiniMax G (11-14): no new form, no lower score (4): the tag index is still masked after `push ebp` where retail
// masks it before, and the tag entry is still loaded into edx where retail reuses eax; a permuter run with annealing
// (31 tries) found nothing under 4.
// MiniMax B (11-13): no new form, no lower score (4): the tag index in a local (4), the definition bytes in a local (4), the definition bytes local first (7), both locals (4), the short tag index (45) and the typed object definition's model tag read (4) all leave the same four instructions, and the permuter with annealing (23 tries) found nothing below 4.
// MiniMax A (11-13): no new form, no lower score (4): the tag index is still masked after `push ebp` where retail masks it before, and the tag entry still goes into edx where retail reuses eax; a local for the masked index and a local for the tag entry leave the same four instructions, the permuter (307 s, 29 tries) found nothing under the baseline, and caching the masked index or the tag data pointer in a local changes neither difference.
// MiniMax G (11-12): no new form, no lower score (4): nothing new this round; the tag index is still masked after `push ebp`
// where retail masks it before, and the tag entry still goes into edx where retail reuses eax.
// MiniMax G (11-12): no new form, no lower score (4): the tag index is still masked after `push ebp` where retail
// masks it before, and the tag entry still goes into edx where retail reuses eax; a local for the masked index and
// one for the tag entry leave the same four instructions.
// MiniMax H (11-12): no new form, no lower score (4): the tag index is still masked after `push ebp` where retail masks it before, and the tag entry still goes into edx where retail reuses eax.
// MiniMax G (11-11): no new form, no lower score (4); retail masks the tag index before it pushes EBP and reuses EAX for the
// tag entry while this build masks it after the push and takes the entry in EDX; a local for the masked index, a local for the
// definition bytes and the tag table read through a local all leave the current code in place.
// MiniMax H (11-11): no new form, no lower score (4); retail masks the tag index before it pushes EBP and reuses EAX
// for the tag entry; a local for the model bytes, a local for the masked tag index and a local for the tag entry all
// compile to the same four instructions, and the same source line in the matched 0xd9ff0 gives retail's EAX reuse.
// MiniMax A (11-11): no new form, no lower score (4); retail masks the tag index before it pushes EBP and reuses
// EAX for the tag entry (`mov eax, [eax + esi + 8]; mov eax, [eax + 0x38]`), ours masks it after the push and takes
// the entry in EDX. A local for the masked tag index, a local for the definition bytes and the tag table read through
// its own address all leave the same four instructions (4), and the model index read first only moves the first
// difference (7). The original body is kept.
// MiniMax I (11-11): no new form, no lower score (4); naming the masked tag index in its own local leaves the same
// four instructions (the mask after `push ebp`, and the tag entry in edx where retail uses eax).
// MiniMax I (11-10): no new form, no lower score (4); a local for the model bytes and one for the masked tag index compile to the same four instructions, so the entry load still lands in edx; naming the masked tag index in its own local (4) leaves the same four instructions.
// MiniMax C (11-09): no new form, no lower score (4).
// MiniMax E (11-09): no new form, no lower score (4); the tag index is still masked after `push ebp` where retail masks it before, and the tag entry is still loaded into edx where retail reuses eax; a tag-entry local and a masked-index local both leave the same four instructions.
// MiniMax D (11-06, run 49): no new form, no lower score (4); the tag index is still masked after `push ebp` where retail masks it before, and the tag entry is still loaded into edx where retail uses eax.
// MiniMax A (11-04, run 41): no new form, no lower score (4); naming the masked tag index in a local leaves the
// same four instructions (the mask after `push ebp`, and the tag entry in edx where retail uses eax).
// MiniMax B (11-06, run 42): no new form and no lower score (4); retail masks the tag index before `push ebp` and
// keeps the tag entry in eax, ours masks it after the push and takes the entry in edx.
// MiniMax D (11-14): no new form, no lower score (4): the model index read through the typed model_tag_index field compiles to the same four instructions as the raw-offset read; retail still masks the tag index before it pushes EBP and keeps the tag entry in EAX, where we mask it after the push and take the entry in EDX.
// MiniMax D (11-15): no new form, no lower score (4): retail still masks the tag index before it pushes ebp and still
// reuses eax for the tag entry where this build masks it after the push and takes the entry in edx; the mask's place and
// the entry's register are the scheduler's and the allocator's.
// MiniMax I (11-15): no new form, no lower score (4): retail still masks the tag index before it pushes ebp and still takes the tag entry in eax where this build masks it after the push and takes the entry in edx; the mask's place and the entry's register are the scheduler's and the allocator's. Retail then reads the entry's model index through eax as well, so its whole tag lookup lives in one register, while this build keeps the entry's pointer in edx and only the model index in eax.
// MiniMax R (11-16): no new form, no lower score (4): the permuter (33 tries in 305 s, annealing) found no variant under 4; retail still masks the tag index before it pushes EBP and reuses EAX for the tag entry, where this build masks it after the push and takes the entry in EDX.
// score 4 (was 134): retail calls 0x16d890 here (its only caller), so it is declared noinline ahead of its
// definition in unknown_16d280.cpp (noinline only on this file's declaration still inlines it: 134). Left: the
// prologue's order (retail masks the tag index before it pushes EBP) and the register that holds the tag's
// definition (retail reuses EAX). Fixes made: the rigid body loop guarded by its count before its first
// pointer is formed, `j` declared before the inner guard, the model index read after the two results are set
// (28 -> 4). Tried: the model index read first 7, a definition pointer local 4, the row read inside the loop
// 4, an up-counting loop over an indexed rigid body 4. Before the guard: the row and index base pointers as
// locals before the inner loop (87, 116 with both), a component local dropped (84), `long j = 0` before the
// `if` (111), the inner `for` under the `if` (69).
// Also tried: `model_index` renamed (4) and every head local renamed (4: names do not steer it), no `object`
// local with DAMAGE_OBJECT(object_index) at each use (17), `result = lowest_rank = 0x7fffffff` (7), `lowest_rank`
// declared first (7); the permuter (51 tries) found nothing under 4.
// Also tried: result before the object lookup (17), rank before it (7), both before it (17), rank after the
// model lookup (6), a signed-short rank (4), the pointer advanced in the body (4), a count-consuming while
// with pointer advance in the body (4), read-only physics/rows/node indices (4).
// Round 113 (fast): the TAG_GET macro 4; a tag-entry pointer 4; a direct tag-object lookup with the object kept 4;
// nested initial guards 4; read-only object/model 4/4; the model declared before its assignment 4; output and rank
// assigned after the lookup 7; rank from output 4; output from rank 7.
// P338: complete tag-table snapshot at entry/object/output/minimum boundaries, direct or tag-data local:
// 39/34/34/34 twice (313/305 bytes). One scalar owns successive tag handles at four input boundaries,
// mask at acquisition or traversal: eight trials 4 (305/305 bytes). Original body restored;
// NOT kept: input lifetime/scalar ownership did not recover EAX reuse and the native save/mask schedule.
// MiniMax C (11-14): the model tag read through the typed tag field, the tag index through a named local
// and the definition through a named pointer all give 4 (unchanged); no new form, no lower score.
// MiniMax H (11-14): no new form, no lower score (4): the four instructions that differ are the tag index's mask, the tag entry's two loads and the entry's field; retail masks the index before it pushes EBP and reuses EAX for the entry, and no spelling of them that this lane may write moves the mask ahead of the push.
// MiniMax S (11-16): no new form, no lower score (4): retail still masks the tag index before it pushes ebp and still reuses eax for the tag entry and its field, where this build masks it after the push and takes the entry in edx; a local for the masked index, a local for the tag bytes and the typed tag field all compile to the same four instructions, and a permuter run over the body (110 tries) found nothing below the four.
// MiniMax C (11-16): no new form, no lower score (4): the model index's mask sits between the two prologue pushes in retail and after both pushes here, and retail loads the entry pointer into eax and reuses that register for the field while this build loads it into edx; both differences are one instruction.
// MiniMax I (11-17): no new form, no lower score.
// MiniMax D (11-17): no new form, no lower score (4): retail still masks the model tag index before it pushes ebp and reuses
// eax for the tag entry and its field where this build masks the index after both pushes and takes the entry in edx; a
// permuter run over the body (27 tries) found nothing below the four, and the frame still lacks retail's extra dword.
// MiniMax R (11-17): no new form, no lower score (4): retail still masks the model tag index before it pushes ebp and reuses eax for the tag entry and its field where this build masks the index after both pushes and takes the entry in edx; the typed model_tag_index field, a local for the masked index and a local for the tag bytes all compile to the same four instructions.
// Matched in a full build with stand-in SDK headers (was 4): the tag entry's data pointer is held in a local that a
// const reference names before the model index is read from it; retail then masks the tag index before the second
// push and reuses eax for the entry and its field.
// @retail 0xdbb40
long function_dbb40(long object_index)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	long result = 0x7fffffff;
	long lowest_rank = 0x7fffffff;
	byte *pointer = g_4e3b44[object->tag_index & 0xffff].bytes;
	byte *const &kept = pointer;
	long model_index = *(long *)(kept + 0x38);

	if (model_index != NONE && object->node_index != NONE)
	{
		long physics_index = *(long *)(g_4e3b44[model_index & 0xffff].bytes + 0x24);

		if (physics_index != NONE)
		{
			byte *physics = g_4e3b44[physics_index & 0xffff].bytes;
			byte *component = g_51e9b8->data + (object->node_index & 0xffff) * 0xa0;
			long rigid_body_count = *(long *)(component + 0x74);

			if (rigid_body_count > 0)
			{
				byte *rigid_body = *(byte **)(component + 0x70) + 0x48;

				for (long i = rigid_body_count; i > 0; i--, rigid_body += 0x60)
				{
					long node_count = *(long *)(rigid_body + 4);
					long j = 0;

					if (node_count > 0)
					{
						byte *rows = *(byte **)(physics + 0x3c);
						char *node_indices = *(char **)rigid_body;

						do
						{
							byte *row = rows + node_indices[j] * 0x90;
							long rank = *(short *)row;

							if (rank < lowest_rank)
							{
								lowest_rank = rank;
								result = render_model_find_marker_group(model_index, *(short *)(row + 2));
							}
						} while (++j < node_count);
					}
				}
			}
		}
	}
	return result;
}

struct s_havok_component;

/* a havok component's node matrices and velocities (unknown_1cec30.cpp) */
struct s_havok_node_states
{
	dword valid[2];
	transform4x3f matrices[64];
	vector3f linear_velocities[64];
	vector3f angular_velocities[64];
};

void havok_component_node_states_get(s_havok_component *component, s_havok_node_states *states);
void havok_component_node_states_set(s_havok_component *component, s_havok_node_states const *states);
void function_b7930(void *data, long tag_index, long object_index, s_effect_owner const *owner);
point3f *function_b9dd0(long object_index, point3f *result);
long __stdcall function_b7b40(void *creation);
void __stdcall function_1c3770(long object_index, dword flags);
extern s_record_pool *g_51e9b8;

/* what a new object is made from (b7930, b7b40) */
struct s_damage_object_creation
{
	byte unknown00[0x1c];
	point3f position;
	vector3f forward;
	vector3f up;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown58[0xac - 0x58];
	dword node_mask;
	word section_mask_a;
	word section_mask_b;
	byte unknownb4[4];
	bool unknownb8;
	byte unknownb9[3];
	long unknownbc;
	long unknownc0;
};

/* marks damage sections destroyed, and splits off the model nodes no
   longer joined to the object's root as new objects */
// Matched. Retail zero-extends the first section mask into EDI once ahead of the section loop and reloads the second
// mask from its argument slot on every pass (the `movzx ebx` between the two tests), with the count in EAX and the
// shifted bit in EDX. The second test reads `section_mask_b` once through a volatile view of the parameter's own
// address (the single volatile read of a function's own parameter that the review rules allow). With a plain read the
// emitted reload is the same, but the hoisted zero-extension is one more register candidate at the loop head: the
// shifted bit then outranks the info pointer (50 against 48) and count, mask and bit rotate to EDI, EDX and EAX
// (score 170); a forced-ranking search on that form matches with the bit's rank lowered 50 -> 47 and nothing else.
// The node bytes are signed, so their sentinel is the same NONE constant as the search's start and the record's long:
// one shared constant keeps the detached mask in memory and the frame at 0x13e0. The search for the first detached node
// starts from NONE and breaks, as retail's does, and the piece's object is looked up once for both of its uses.
// Each part is needed: without the piece pointer 24, with a `while`/ternary search 126, with unsigned node bytes 221,
// without the volatile read 170.
// @retail 0xdbc80
void __stdcall function_dbc80(long object_index, short section_mask_a, short section_mask_b)
{
	s_damage_object *object = DAMAGE_OBJECT(object_index);
	s_object_definition *object_definition = (s_object_definition *)g_4e3b44[object->tag_index & 0xffff].bytes;
	s_damage_info *info = (s_damage_info *)function_d5b60(object_index);

	if (info)
	{
		long section_count = info->unknowne0;

		for (long i = 0; i < section_count; i++)
		{
			if ((1 << i) & (word)section_mask_a)
				object->unknowne0 |= 1 << i;
			if ((1 << i) & *(word const volatile *)&section_mask_b)
				object->unknowne2 |= 1 << i;
		}
	}

	dword attached_nodes = function_db810(object_index, function_dbb40(object_index));

	if (object_definition->model_tag_index != NONE && object->node_index != NONE)
	{
		s_havok_component *component = (s_havok_component *)(g_51e9b8->data + (object->node_index & 0xffff) * 0xa0);
		s_havok_node_states states;

		havok_component_node_states_get(component, &states);
		if (section_mask_a)
		{
			char *node_states;
			long node_count;
			long node_records;
			long i;
			long detached_nodes = 0;

			function_ba690(object_index, &node_count, (byte **)&node_states, NULL, &node_records);

			for (i = 0; i < node_count; i++)
			{
				if (node_states[i] != NONE)
				{
					if (!(attached_nodes & (1 << i)))
					{
						char *node = (char *)node_records + i * 8;

						node_states[i] = NONE;
						node[0] = NONE;
						node[1] = 0;
						node[2] = 0;
						*(long *)(node + 4) = NONE;
						detached_nodes |= 1 << i;
					}
				}
			}
			if (detached_nodes > 0 && object_definition->crate_object.tag_index != NONE)
			{
				while (detached_nodes != 0)
				{
					long first_node = NONE;
					s_damage_object_creation creation;

					for (i = 0; i < node_count; i++)
					{
						if (detached_nodes & (1 << i))
						{
							first_node = i;
							break;
						}
					}

					dword piece_nodes = function_db810(object_index, first_node);

					detached_nodes &= ~piece_nodes;
					function_b7930(&creation, object_definition->crate_object.tag_index, object_index, 0);
					creation.unknownbc = *(long *)((byte *)object + 0x28);
					creation.unknownc0 = *(long *)((byte *)object + 0x2c);
					creation.unknownb8 = true;
					function_b9dd0(object_index, &creation.position);
					creation.up = *(vector3f *)((byte *)object + 0x7c);
					creation.forward = *(vector3f *)((byte *)object + 0x70);
					function_ba1d0(object_index, &creation.linear_velocity, &creation.angular_velocity);
					creation.node_mask = ~piece_nodes;
					creation.section_mask_a = object->unknowne0;
					creation.section_mask_b = object->unknowne2;

					long piece_index = function_b7b40(&creation);

					if (piece_index != NONE)
					{
						s_damage_object *piece = DAMAGE_OBJECT(piece_index);

						if (piece->node_index != NONE)
						{
							havok_component_node_states_set(
								(s_havok_component *)(g_51e9b8->data + (piece->node_index & 0xffff) * 0xa0), &states);
						}
					}
				}
			}

		}
		function_1c3770(object_index, 0);
		havok_component_node_states_set(component, &states);
	}
}
