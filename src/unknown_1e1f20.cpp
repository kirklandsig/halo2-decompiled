// @flags /O2 /Gr
/* UNKNOWN_1E1F20.CPP: the actor's weapon (lane M; called by the behaviors of
   0x1a8000..0x1affff) */

#include "unknown_11c920.h"
#include "ai_actor.h"
#include "unknown_2551c0.h"
#include "object_markers.h"
#include "object_queries.h"
#include "unknown_19ec40.h"
#include "unknown_1e46c0.h"
#include "unknown_26b230.h"
#include <string.h>

struct s_ai_weapon_definition
{
	byte unknown000[0x12f];
	byte flags12f_0 : 1;
};

long function_cbd50(long unit_index, short weapon_index);

/* the weapon in the current slot of the unit at +0x274 when the flag at
   +0x268 is set, else (or when that one holds none) of the actor's unit at
   +0x18 (0xcbd50 inlined by LTCG) */
// @retail 0x1e1f20
long function_1e1f20(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->unknown268 && actor->unknown274 != NONE)
	{
		long unit_index = actor->unknown274;
		result = function_cbd50(unit_index, ai_object_get(actor->unknown274)->current_weapon);
	}
	if (result == NONE && actor->unknown018 != NONE)
	{
		long unit_index = actor->unknown018;
		result = function_cbd50(unit_index, ai_object_get(actor->unknown018)->current_weapon);
	}
	return result;
}

/* the weapon in the slot at +0x213 of the actor's unit, NONE without a unit
   (0xcbd50 inlined by LTCG) */
// @retail 0x1e1fd0
long function_1e1fd0(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;

	if (actor->unknown018 != NONE)
	{
		long unit_index = actor->unknown018;
		result = function_cbd50(unit_index, *((signed char *)ai_object_get(actor->unknown018) + 0x213));
	}
	return result;
}

// @retail 0x1e2030
bool function_1e2030(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long weapon_index = function_1e1f20(actor_index);
	bool result = false;

	if (weapon_index != NONE)
	{
		s_ai_weapon_definition *definition = (s_ai_weapon_definition *)g_4e3b44[ai_object_get(weapon_index)->definition_index & 0xffff].bytes;
		result = !TEST_FIELD_BIT(definition->flags12f_0);
		if (result && actor->unknown018 != NONE && (ai_object_get(actor->unknown018)->flags19 & 2))
			result = false;
	}
	return result;
}

void __stdcall function_cb500(long unit_index, short mode, const point3f *origin,
	const vector3f *forward, const real *offsets, point3f *point);

struct s_object_position_view
{
	byte field_0[0x30];
	point3f position;
	byte field_3c[0xaa - 0x3c];
	byte type;
};

// @retail 0x1e3b00
void function_1e3b00(long object_index, long mode, point3f const *reference,
	void const *unknown0, void const *unknown1, point3f *position)
{
	s_object_position_view *object = (s_object_position_view *)ai_object_get(object_index);
	const long *mode_reference = &mode;
	const point3f *const *origin_reference = &reference;
	const void *const *local_41f0cc = &unknown0;
	const void *const *offset_reference = &unknown1;
	if ((1 << object->type) & 3)
		function_cb500(object_index, (short)*mode_reference, *origin_reference,
			(const vector3f *)*local_41f0cc, (const real *)*offset_reference, position);
	else
		*position = object->position;
}

struct s_unit_state_c6ef0;
void function_c6ef0(s_unit_state_c6ef0 *state);
void function_c6de0(long object_index, void *control);
void function_118e80(long object_index, vector3f *forward);
void __stdcall function_cbf60(long unit_index, bool active);

/* the standard marker (docs/DECOMPILING.md): (1) with it this body matches
   byte for byte (`ret 4`); without it LTCG passes the actor in eax, and
   when 0x2902b0 and 0xb7b40 are built it passes it in ecx even with the
   actor's address taken. (2) retail holds no reference to 0x1e1250's
   address, and its one caller (0x1e0d50) is LTCG code that pushes the
   argument (`push edi; call 0x1e1250`). (3) tried: taking the argument's
   address (matches alone, lost once the object cycle is built). */
// @retail 0x1e1250 standard
void __stdcall function_1e1250(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long unit_index = actor->unknown018;
	if (unit_index != NONE)
	{
		*(long *)((byte *)ai_object_get(unit_index) + 0x12c) = NONE;
		actor->unknown018 = NONE;
		function_cbf60(unit_index, false);
	}
}

void __stdcall function_1e1a00(long actor_index, bool value);
long function_1e4990(long character_index);

// @retail 0x1e0d50
void function_1e0d50(long actor_index, long unit_index)
{
	long const *unit_reference = &unit_index;
	s_actor_view *actor = actor_get(actor_index);
	s_ai_object *unit = ai_object_get(*unit_reference);
	long old_actor = *(long *)((byte *)unit + 0x12c);
	if (old_actor != actor_index)
	{
		if (old_actor != NONE)
			function_1e1a00(old_actor, 0);
		if (actor->unknown018 != NONE)
			function_1e1250(actor_index);
		actor->unknown018 = *unit_reference;
		*(long *)((byte *)unit + 0x12c) = actor_index;
		function_cbf60(*unit_reference, true);
	}
}

struct s_actor_unit_state
{
	long name;
	short mode;
	byte field_6[0x28 - 6];
	vector3f forward;
	vector3f first;
	vector3f second;
	byte field_4c[0x7c - 0x4c];
};

struct s_actor_unit_vectors
{
	byte field_0[0x168];
	vector3f first;
	byte field_174[0x18c - 0x174];
	vector3f second;
};

// @retail 0x1e31b0
void function_1e31b0(long unit_index)
{
	s_actor_unit_state state;
	function_c6ef0((s_unit_state_c6ef0 *)&state);
	state.name = 0x6000085;
	state.mode = 1;
	function_118e80(unit_index, &state.forward);
	s_actor_unit_vectors *unit = (s_actor_unit_vectors *)ai_object_get(unit_index);
	state.first = unit->first;
	state.second = unit->second;
	function_c6de0(unit_index, &state);
	function_cbf60(unit_index, false);
}

struct s_actor_object_query
{
	long definition_index;
	dword flags;
	byte field_8[0x14 - 8];
	long parent_index;
	byte field_18[0x28 - 0x18];
	dword location[2];
	byte field_30[0x70 - 0x30];
	vector3f direction;
	byte field_7c[0xaa - 0x7c];
	byte type;
	byte field_ab[0x134 - 0xab];
	dword flags134;
	byte field_138[2];
	short link_offset;
};

PRIVATE inline s_actor_object_query *actor_query_object(long index)
{
	return (s_actor_object_query *)ai_object_get(index);
}

PRIVATE inline long actor_query_root(long index)
{
	long result = NONE;
	while (index != NONE)
	{
		result = index;
		index = actor_query_object(index)->parent_index;
	}
	return result;
}

struct s_actor_object_sample
{
	point3f point;
	point3f center;
	vector3f direction;
	dword location[2];
	vector3f velocity;
};

// @retail 0x1e3a00
void function_1e3a00(long object_index, s_actor_object_sample *sample)
{
	s_actor_object_sample *const *sample_reference = &sample;
	point3f *point_output = &(*sample_reference)->point;
	s_actor_object_query *object = actor_query_object(object_index);
	function_b9dd0(object_index, &(*sample_reference)->center);
	(*sample_reference)->direction = object->direction;
	if ((1 << object->type) & 3)
	{
		s_object_marker marker;
		function_b8d30(object_index, 0x4000095, &marker, 1, false);
		memcpy(point_output, &marker.matrix.position, sizeof(point3f));
	}
	else
		memcpy(point_output, &point_output[1], sizeof(point3f)); /* the sample's center follows its point */
	function_ba1d0(object_index, &(*sample_reference)->velocity, NULL);
	s_actor_object_query *root = actor_query_object(actor_query_root(object_index));
	struct location_pair { long first; long second; };
	*(location_pair *)(*sample_reference)->location = *(location_pair *)root->location;
}

struct s_actor_variant_entry
{
	long value;
	short variant;
	byte field_6[6];
};

struct s_actor_variant_definition
{
	byte field_0[0x2c];
	long count;
	s_actor_variant_entry *entries;
};

// @retail 0x1e06b0
long function_1e06b0(long tag_index)
{
	long result = 0;
	s_actor_variant_definition *definition = (s_actor_variant_definition *)g_4e3b44[tag_index & 0xffff].bytes;
	if (definition->count == 1)
	{
		result = definition->entries[0].value;
		goto done;
	}
	if (definition->count > 1)
	{
		signed char counts[64];
		signed char choices[64];
		memset(counts, 0, sizeof(counts));
		s_actor_iterator iterator;
		function_x66da2b(&iterator, false);
		s_actor_view *actor;
		while ((actor = (s_actor_view *)function_1e46c0(&iterator)) != NULL)
		{
			if (*(long *)((byte *)actor + 0x54) == tag_index && actor->unknown018 != NONE)
			{
				signed char variant = *((signed char *)ai_object_get(actor->unknown018) + 0xb1);
				if (variant >= 0 && variant < 64)
					counts[variant]++;
			}
		}
		short choice_count = 0;
		short minimum = 32767;
		for (short i = 0; i < definition->count; i++)
		{
			s_actor_variant_entry *entry = &definition->entries[i];
			if (entry->value && entry->variant >= 0 && entry->variant < 64)
			{
				short count = counts[entry->variant];
				if (count < minimum)
				{
					choices[0] = (signed char)i;
					choice_count = 1;
					minimum = count;
				}
				else if (count == minimum)
					choices[choice_count++] = (signed char)i;
			}
		}
		if (choice_count > 0)
		{
			dword seed = g_4e7408->unknown0 * 0x19660d + 0x3c6ef35f;
			g_4e7408->unknown0 = seed;
			short choice = (short)(((seed >> 16) * choice_count) >> 16);
			result = definition->entries[choices[choice]].value;
		}
	}
done:
	return result;
}

void swarm_set_team(long perception_index, short team);
void swarm_reset_orientations(long perception_index);

// @retail 0x1e1150
void function_1e1150(long actor_index, short team)
{
 s_actor_view *actor = actor_get(actor_index);
 actor->unknown024 = team;
 if (actor->unknown007)
  swarm_set_team(*(long *)actor->unknown01c, team);
 else if (actor->unknown018 != NONE)
  *(short *)((byte *)ai_object_get(actor->unknown018) + 0x138) = team;
}

// @retail 0x1e3240
void function_1e3240(void)
{
 s_actor_iterator iterator;
 function_x66da2b(&iterator, true);
 while (function_1e46c0(&iterator))
 {
  s_actor_view *actor = actor_get(iterator.actor_index);
  if (actor->unknown007 && *(long *)actor->unknown01c != NONE)
   swarm_reset_orientations(*(long *)actor->unknown01c);
  else
   function_1e31b0(actor->unknown018);
  actor->unknown008 = 1;
 }
}

void function_1f86a0(long actor_index);

// @retail 0x1e22d0
void function_1e22d0(long actor_index, bool conditional)
{
 s_actor_view *actor = actor_get(actor_index);
 function_2628f0(actor_index, g_470fa0);
 if (actor->unknown4ac == 4 || actor->unknown4ac == 5 || actor->unknown4ac == 6)
 {
  if (!conditional || (*(word *)((byte *)actor + 0x4ba) & 0x8000))
   function_1f86a0(actor_index);
 }
 byte *entry = (byte *)actor + 0x402;
 long count = 4;
 do
 {
  if (!conditional || (*(word *)(entry + 2) & 0x8000))
   *(s_reference *)entry = g_470fa0;
  entry += 6;
 } while (--count);
 for (short slot_index = 0; slot_index <= actor->current; ++slot_index)
 {
  short type = actor->slots[slot_index].type;
  s_slot_handler volatile const *handler = g_46eeb8[type];
  t_slot_notify callback = handler->notify34;
  if (callback)
   callback(actor_index, slot_index < 4 ? &actor->slots[slot_index] : NULL, conditional);
 }
}

void swarm_forget_prop(long perception_index, long index);

// @retail 0x1e2150
void function_1e2150(long actor_index, long object_index)
{
 s_actor_view *actor = actor_get(actor_index);
 if (*(long *)((byte *)actor + 0x338) == object_index)
  *(long *)((byte *)actor + 0x338) = NONE;
 if (*(long *)((byte *)actor + 0x32c) == object_index)
  *(long *)((byte *)actor + 0x32c) = NONE;
 if (actor->unknown344 == object_index)
  actor->unknown344 = NONE;
 if (actor->unknown368 == object_index)
 {
  actor->unknown368 = NONE;
  actor->unknown358 = 0;
 }
 if (*(short *)((byte *)actor + 0x722) == 1 && *(long *)((byte *)actor + 0x724) == object_index)
 {
  *(long *)((byte *)actor + 0x724) = NONE;
  *(short *)((byte *)actor + 0x722) = 0;
 }
 if (*(long *)((byte *)actor + 0x7e0) == object_index)
  *(long *)((byte *)actor + 0x7e0) = NONE;
 if (actor->unknown3b4 == object_index)
  actor->unknown3b4 = NONE;
 if (actor->unknown4ac == 7 && *(long *)((byte *)actor + 0x4b8) == object_index)
 {
  actor->unknown4ac = 0;
  actor->unknown4e4 = NONE;
 }
 if (*(short *)((byte *)actor + 0x688) == 1 && *(long *)((byte *)actor + 0x68c) == object_index)
  *(long *)((byte *)actor + 0x68c) = NONE;
 if (*(short *)((byte *)actor + 0x6a0) == 1 && *(long *)((byte *)actor + 0x6a4) == object_index)
  *(long *)((byte *)actor + 0x6a4) = NONE;
 if (*(short *)((byte *)actor + 0x6b0) == 1 && *(long *)((byte *)actor + 0x6b4) == object_index)
  *(long *)((byte *)actor + 0x6b4) = NONE;
 if (actor->unknown007 && *(long *)actor->unknown01c != NONE)
  swarm_forget_prop(*(long *)actor->unknown01c, object_index);
 for (short i = 0; i <= actor->current; ++i)
 {
  s_slot *slot = &actor->slots[i];
  t_slot_release callback = g_46eeb8[slot->type]->release28;
  if (callback) callback(actor_index, i < 4 ? &actor->slots[i] : NULL, object_index);
 }
}

void swarm_creatures_clear_index20(long perception_index);

/* empties a location: no leaf or cluster, in the current structure bsp */
PRIVATE inline void location_make_empty(s_location *location)
{
 location->leaf_index = NONE;
 location->cluster_index = NONE;
 location->bsp_index = g_4686c4;
}

/* the walk over an actor's props: 0x26be00 starts it, 0x26be30 returns the
   next prop (NULL at the end) */
struct s_node_view;
void function_26be00(long actor_index, s_iterator *iterator);
s_node_view *function_26be30(s_iterator *iterator);

// @retail 0x1e23c0
void function_1e23c0(long actor_index)
{
 s_actor_view *actor = actor_get(actor_index);
 location_make_empty((s_location *)((byte *)actor + 0x250));
 *(bool *)((byte *)actor + 0x278) = false;
 *(long *)((byte *)actor + 0x28c) = NONE;
 actor_reset_state(actor_index);
 if (actor->unknown4ac == 2)
  *(long *)((byte *)actor + 0x4c8) = NONE;
 *(long *)((byte *)actor + 0x4fc) = NONE;
 if (actor->unknown007 && *(long *)actor->unknown01c != NONE)
  swarm_creatures_clear_index20(*(long *)actor->unknown01c);
 for (short i = 0; i <= actor->current; ++i)
 {
  s_slot *slot = &actor->slots[i];
  t_slot_proc callback = g_46eeb8[slot->type]->proc30;
  if (callback)
   callback(actor_index, i < 4 ? &actor->slots[i] : NULL);
 }
 s_iterator iterator;
 function_26be00(actor_index, &iterator);
 s_prop_node_view *prop;
 while ((prop = (s_prop_node_view *)function_26be30(&iterator)) != NULL)
 {
  /* retail calls 0x25d690 here rather than inlining it */
#pragma inline_depth(0)
  byte *prop_block = (byte *)function_25d690((s_prop_datum *)prop);
#pragma inline_depth()
  byte *view = (byte *)prop_node_view(prop);
  location_make_empty((s_location *)(prop_block + 0x28));
  *(long *)(prop_block + 0x44) = NONE;
  if (view && *(short *)(view + 0x70) == 1)
  {
   view[0x68] = false;
   view[0x69] = false;
   view[0x4c] = false;
   *(short *)(view + 0x70) = 0;
   view[0x6c] = true;
   view[0x6d] = true;
   view[0x88] = false;
   *(short *)(view + 0x90) = 0;
   *(short *)(view + 0x8a) = 0;
  }
 }
}

bool function_1e13f0(long actor_index);
void function_203d70(long actor_index, short squad_index, bool keep_team);
void function_203ed0(long actor_index, bool keep_count);
void function_203f60(long actor_index);
void function_203fb0(long actor_index);

// @retail 0x1e3400
void function_1e3400(long actor_index, short squad_index)
{
 s_actor_view *actor = actor_get(actor_index);
 function_1e22d0(actor_index, false);
 if (*((byte *)actor + 0xa))
  function_203fb0(actor_index);
 else if (*(long *)((byte *)actor + 0x30) != NONE)
  function_203ed0(actor_index, false);
 if (function_1e13f0(actor_index))
 {
  if (squad_index != NONE)
  {
   function_203d70(actor_index, squad_index, true);
   return;
  }
 }
 else
  *(long *)((byte *)actor + 0x34) = squad_index;
 function_203f60(actor_index);
}

void function_26def0(long actor_index, long owner_index);
void function_25aa10(long actor_index, long object_index);

// @retail 0x1e17d0
void function_1e17d0(long actor_index, long object_index)
{
 const long *object_reference = &object_index;
 s_actor_view *actor = actor_get(actor_index);
 if (actor->unknown26c == *object_reference)
 {
  actor->unknown26c = NONE;
  *((byte *)actor + 0x266) = 0;
  *((byte *)actor + 0x267) = 0;
  *(short *)((byte *)actor + 0x270) = 0;
 }
 if (actor->unknown274 == *object_reference)
 {
  actor->unknown274 = NONE;
  actor->unknown268 = 0;
 }
 if (*(long *)((byte *)actor + 0x5ac) == *object_reference)
 {
  *(long *)((byte *)actor + 0x5ac) = NONE;
  *(short *)((byte *)actor + 0x5b0) = NONE;
 }
 if (*(long *)((byte *)actor + 0x348) == *object_reference)
  *(long *)((byte *)actor + 0x348) = NONE;
 if (*(long *)((byte *)actor + 0x300) == *object_reference)
 {
  *(long *)((byte *)actor + 0x300) = NONE;
  *(short *)((byte *)actor + 0x304) = 0;
 }
 if (*(long *)((byte *)actor + 0x2e8) == *object_reference)
  *(long *)((byte *)actor + 0x2e8) = NONE;
 if (*(long *)((byte *)actor + 0x7e4) == *object_reference)
  *(long *)((byte *)actor + 0x7e4) = NONE;
 if (*(long *)((byte *)actor + 0x3f8) == *object_reference)
  function_26def0(actor_index, NONE);
 for (short i = 0; i <= actor->current; ++i)
 {
  s_slot *slot = &actor->slots[i];
  t_slot_release callback = g_46eeb8[slot->type]->release2c;
  if (callback) callback(actor_index, i < 4 ? &actor->slots[i] : NULL, *object_reference);
 }
 function_25aa10(actor_index, *object_reference);
}

void function_26dc20(long actor_index);
void function_11bed0(s_location *location, point3f const *point);
struct s_bsp3d;
extern s_bsp3d *g_4e033c;
long function_14a280(s_bsp3d *bsp, long index, point3f *point);

struct s_actor_leaf_view
{
 short cluster;
 byte field_2[6];
};
struct s_actor_bsp_view
{
 byte field_0[0x30];
 s_actor_leaf_view *leaves;
};

bool actor_update_bsp_locations(long actor_index);

extern void *g_5047f4;
void function_258600(long actor_index);
void function_2694d0(long clump_index, long actor_index);
void record_pool_release(s_record_pool *pool, long index);
void function_1e1740(long actor_index, long object_index);
void function_26dc20(long actor_index);
void swarm_leader_detach(long actor_index);

// score 59 (was 59): r143 and m3 lane 8 r221 unchanged (r221's line just above the marker). Earlier 59 (was 236): m3 lane 11 r141 kept the memory walk as a plain loop testing through the cached actor with the release steps as retail expands them, the prop walk through 0x26be00/0x26be30 with the node re-read after the callback, the iterator compared against the cached actor and `value` as a bool (see the end of this note). Left: the slot loop forms the slot address ahead of the handler loads where retail forms it after the test, the definition bit is tested in place where retail stores it in a byte first, and the compare's operand order. Earlier 236 (was 236): actor pool register, displacement spill and invitation countdown still differ. M3 lane 3 r268
// MiniMax G (11-20): no new form, no lower score (236): the raw value turned into a bool before the 0x203ed0 call rises to 289, the prop walk through prop_node_get rises to 280 and to 274 with the cached-actor iterator compare, and calling the real 0x26ed40 instead of expanding it rises to 348 (910 bytes); the offset-first head form compiles to the same bytes as the kept body and was dropped; the body is still 22 bytes short of retail's 980 because retail expands 0x26ed40 into it (BLOCKED-BY 0x26ed40, src/unknown_26e370.cpp), and the head still loads the pool global into EAX where retail keeps it in ECX and holds the scaled actor index in EBX where retail keeps it in EAX.
// MiniMax B (11-20): no new form, no lower score (236): the head still loads the pool global into EAX where retail keeps it in ECX and holds the scaled actor index in EBX where retail keeps it in EAX, and the body is still 22 bytes short of retail's 980 because retail expands 0x26ed40 into it (BLOCKED-BY 0x26ed40, src/unknown_26e370.cpp); the known 216 form holds the definition bit in a byte flag set by one test and read by the next, which is kept only with a byte match; this round's permuter (2 tries, 339.9 s) reaches 205 differing instructions against its baseline of 219 only through a constant-only local and a bool flag set by one test, both banned.
// MiniMax G (11-20): no new form, no lower score (236): the head still loads the actor pool global into eax where retail keeps it in ecx and holds the scaled actor index in ebx where retail keeps it in eax, and the tail still keeps the pool in edi where retail keeps it in ebp; the body is still 22 bytes short of retail's 980 because retail expands 0x26ed40 into it.
// (fast with 0xf0fd0, 0x1fb360 and the eleven matched callers/neighbours, all MATCH): the prop walk through 0x26be00/
// 0x26be30 with the view index read through a prop_node_get pointer after the callback 285 (948 bytes); the
// actor-iterator test as `actor != other` against the cached actor 308 (942 bytes); the participant slot read at each of
// the two stores 282 (974 bytes); the slot loop through a handler pointer (`handler->stop` tested and called) 236 (same
// code); the prop walk and the cached compare together 299. Without the expanded 0x26ed40 (its file keeps it a call)
// and the bool parameter (one declaration sits in src/unknown_1e3920.cpp, avoided this round) every form here rises:
// BLOCKED-BY 0x26ed40.
// MiniMax G (11-18): no new form, no lower score (236): the head still loads the actor pool into EAX where retail
// loads it into ECX and keeps the scaled index in EAX where this build keeps it in EBX, and the body is still 22
// bytes short of retail's 980 because retail expands 0x26ed40 into it; that expansion is settled in
// src/unknown_26e370.cpp, which this lane may not edit, so the body stands.
// MiniMax E (11-14): no new form, no lower score (236): the first difference is still at +0x3, where the actor
// pool goes into EAX and retail puts it in ECX; the slot loop is still rotated by a jump with an alignment pad
// retail has not, retail's memory walk still indexes the record as actor base + 12*i in EDX and re-reads the slot
// after the store, and the body still expands the callee at 0x26ed40 that lives in another file:
// BLOCKED-BY 0x26ed40.
// MiniMax B (11-11), NOT kept (coordinator): 236 to 216 (plain, 966 bytes) holds the definition bit in a byte flag set
// by tests (`definition_counted`), a match-only form. The lead as written: the definition bit is now shifted and kept in
// the dead parameter slot as retail does, and the counts loop and the tail follow it; still differs:
// ours loads the actor pool into EAX and keeps the scaled index in EBX (retail: ECX and EAX) and
// spills the actor pointer to a stack slot retail has not; the slot loop is rotated with an extra
// jump and its slot displacement is in ECX (retail: EDX); the memory-entry walk keeps its countdown
// in EBX and folds the entry pointer into the offset (retail: an entry pointer in EBX, the byte
// offset in EDX and the countdown in a stack slot); the prop entry address is folded into the loads
// instead of being materialised and re-derived after the callback; the iterator compare reloads the
// actor pointer instead of comparing against the cached one; and the second parameter becomes a
// Boolean before the 0x203ed0 call where retail pushes the raw value.
// MiniMax D (11-15): 216 (was 236): the definition bit is now tested through a named flag after a separate
// null check, so the tested bit is kept in a byte slot and the branch reads it from there, as retail does.
// What still differs: the prologue loads the record pool into EAX and keeps the scaled index in EBX (retail
// loads the pool into ECX and the index into EAX and leaves the actor pointer unspilled in EBP) and this
// build spills the actor pointer to a stack slot retail has not; the memory-entry walk keeps its countdown
// in EBX and folds the entry pointer into the offset (retail: an entry pointer in EBX, the byte offset in
// EDX and the countdown in a stack slot); and the body is 22 bytes short of retail's 980 because retail
// expands 0x26ed40 into it (src/unknown_26e370.cpp).
// MiniMax I (11-17): no new form, no lower score (236): the head still loads the actor pool into EAX where retail
// loads it into ECX and keeps the scaled index in EAX where this build keeps it in EBX, and this build still spills
// the actor pointer to [esp+0x14] where retail holds it in EBP; the definition-bit test written as a nested if
// compiles to the same bytes as the && form, and the permuter's best variant (300 s, two tries, 205 differing
// instructions on the reduced image against a baseline of 219) only reaches it through a constant local and a bool
// flag set by one test, both banned, so the body stands.
// MiniMax A (11-18): no new form tried this round, no lower score (236): the head still loads the actor pool into
// EAX where retail loads it into ECX and keeps the scaled index in EBX where retail keeps it in EAX, and this build
// still spills the actor pointer to a stack slot retail holds in EBP; the body is also still 22 bytes short of
// retail's 980 because retail expands 0x26ed40 into it, and that helper's body lives in src/unknown_26e370.cpp,
// which this lane may not edit: BLOCKED-BY 0x26ed40.
// Earlier 236 (was 236): actor pool register, displacement spill and invitation countdown still differ.
// Earlier: no new form and no lower score; the prologue still loads the actor pool into ECX and
// keeps the scaled index in EAX where retail loads the pool into EAX and keeps the index in EBX, and the body
// is 22 bytes short of retail's 980 because retail expands 0x26ed40 into it (src/unknown_26e370.cpp).
// MiniMax E (11-16): no new form, no lower score (236); the body is still 22 bytes short of retail's 980 because
// retail expands 0x26ed40 into it (src/unknown_26e370.cpp, BLOCKED-BY), and the prologue still loads the actor pool
// into EAX where retail loads it into ECX.
// MiniMax B (11-14): no new form, no lower score (236); retail's first slot loop builds the `slot_index < 4` argument with
// setge/dec/and and its memory loop is a countdown over the actor base, while ours branches on the ternary and re-reads the
// actor through the pool; a permuter run was stopped at its time limit without reporting a variant.
// Earlier at 236 from 281, frame 0x1c versus 0x20 (earlier body), entry actor displacement and cleanup stack homes remain;
// at 236 the prologue registers, the memory walk (retail's inlined joint_decline: offset in EDX, count in a stack
// slot) and the iterator compare against the cached actor differ.
// MiniMax I (11-09): no new form, no lower score; the body has retail's shape but the allocation differs from the first instruction: retail loads the actor table into EAX and keeps the scaled actor index in EBX with the actor pointer in EBP, ours loads the table into ECX and keeps the index in EAX; the memory walk's helper 0x26ed40 is another lane's file: BLOCKED-BY 0x26ed40 (src/unknown_26e370.cpp).
// this round: no new form and no lower score; the prologue still loads the actor
// pool into EAX and keeps the byte offset in EBX where retail uses ECX and EAX, the memory-entry walk
// still keeps its count in EBX and folds the entry pointer into the offset, and the body is 22 bytes
// short of retail's 980.
// MiniMax S (11-09): two more forms for the memory-entry walk: the type test through the cached actor
// with every other field read through a fresh actor_get gives 344, and the whole walk through the
// cached actor gives 308, against the unchanged 236. Both put the entry pointer in EBX as retail has
// it, but they fold the byte offset into that pointer and lose retail's offset in EDX with the count
// in a stack slot, so the body stays.
// MiniMax S (11-09): the actor view is the cached local for the fields retail reads through EBP (0x7c,
// the prop-list clear, 0x3f4, 7, 0x1c, 0x18 and 0x54) and the prop entry is reached through one pointer;
// the frame is 0x20 and the score is 236 (was 281). Still differs: the prologue loads the actor pool into
// EAX and keeps the byte offset in EBX (retail ECX and EAX), the memory-entry walk keeps its count in
// EBX and folds the entry pointer into the offset (retail a pointer in EBX, the offset in EDX and the
// count in a stack slot), and the prop entry address is folded into the load instead of being
// materialised before it.
// MiniMax H (11-07): no new form, no lower score; the prologue still differs (retail loads the actor pool into ecx and the byte offset into eax, ours into eax and ebx, with a frame of 0x1c against 0x20) and the memory walk with it: retail walks an entry pointer in ebx with the byte offset in edx, the count in a stack slot and the actor re-derived inside the body, and it reads the slot field twice, while ours keeps the count in ebx, the offset in esi and the slot in a local.
// MiniMax I (11-06): the actor view inlined at every use (310) and a local copy of the actor
// index (same code) were tried; the memory loop as a countdown, with the slot read twice and with
// the fields read through the indexed form gave 268, 286 and 363; no lower score.
// Earlier: Frame 0x20 agrees; early actor-pool allocation, cleanup and slot homes remain.
// frame 0x1c versus 0x20, early actor/pool allocation,
// cleanup countdown and slot homes remain.
// Frame 0x1c versus 0x20; entry actor/displacement allocation and cleanup countdown/slot homes remain.
// Round 141: the memory loop is the existing joint_decline (0x26ed40) inlined in retail (test through the
// cached actor, body re-derived, participant index re-read per store), BLOCKED-BY 0x26ed40: its /Ob1
// file keeps it out of line (a call there 317/343). The tail block (flag 9 clear, as 0x1c7bb0/0x1e3920
// write it) takes one fresh actor lookup as retail does: 277 (a shared helper in slot_handler.h gives
// the same, but any new inline function there costs 0x73360). `value` is a bool in retail (pushed
// through to 0x203ed0 unconverted, tested as a byte): 275 with it, but src/unknown_1bba20.cpp declares
// the parameter long (MiniMax file).
// Round 139's actor local + walk helpers with the bool and the shared tail 306 (942 bytes, aligned 114),
// with the memory test through the local 299 (974 bytes) or re-derived and per-store reads 304.
// Round 139: retail keeps the actor pointer in EBP from the entry (slot loop, current store, 0xa/0x7c
// tests, prop-list clear, iterator compare, 0x3f4/7/0x1c/0x18/0x54 reads) and re-derives it from the
// pool and the saved offset only in the memory-slot body, the prop walk start, the inlined 0x1e1250,
// the tag lookup and the tail. An actor local at those first uses with the prop walk through the
// existing 0x26be00/0x26be30 gives retail's length (980) and 270, but mixes the local with direct
// re-reads (kept only on a match); the local everywhere 343 (904 bytes, 127 sequence-aligned
// differences against 192); local without the walk helpers 316/289; cached memory test 300; tail
// through the local 323. The tag walk now calls the existing 0x1e4990 (identical code).
// Earlier: Frame 0x20, early actor offset and cleanup/scan homes remain; slot element
// 290; scan for-header 338; repeated input predicate 305; retained reference pool 290; word slot
// Frame 0x20 agrees; early actor displacement, cleanup countdown and scan homes remain.
// Earlier slot element 290; scan for-header 338; repeated input predicate 305; retained reference pool 290; word slot
// with fresh lookup 304.
// frame 0x20 agrees; actor-offset storage, cleanup counter and slot reloads differ.
// frame 0x20 agrees; early actor displacement, cleanup and slot homes remain.
// frame 0x20 agrees; early actor-offset retention and cleanup/slot homes differ.
// Final actor lifetime 290; actor/prop-handle names 290/290; byte/signed-byte cleanup 301/301;
// native memory cursor with fresh lookup 344; final lifetime plus actor name 290; direct stop member 290.
// frame 0x20 agrees; actor-offset storage, cleanup counter and slot reloads differ.
// Ordinary actor/iterator locals 330; direct parameters 330; guarded callback 324; fresh memory lookup 291;
// live memory-slot reads 326; slot reuse at lookups 301; callback plus fresh lookup 290; direct combined
// parameters 290.
// actor offset retention, fresh memory-slot reads and cleanup homes remain.
// Short cleanup index 301; pretested cleanup loop 560; entry iterator declaration 290;
// direct current-slot store 290; ancestor failure-first continuation 290. Original body retained.
// Fresh-lookup live slots 300; unsigned cleanup index 290; iterator local home 290; Boolean bit
// test 290; native masked slot 308.
// Round 122: Shared marked scan 289; native actor for 290; ancestor cursor scope 290; empty-memory
// continue 290; exact cleanup endpoint 290.
// Guarded-callback/direct-parameter context: word slot at memory/prop/early/tag/all
// resolutions 302/312/327/313/301;
// natural long slot at all/early/memory resolutions 307/314/311;
// every original pool refresh and full callback handle retained.
// Cleanup/dispatch local homes separately and together 290 each; outer/shared prop workspace
// 290/290; released reference home 290; slot before entry-address reads 288 (two-point gain
// rejected). Original body retained.
// Real signed-word memory field with promoted/native/per-use slot 290/304/300;
// promoted/native slot before entry 288/304; per-use slot plus entry stop ordinal 300;
// direct entry query with promoted/per-use field 290/300. Two-point gain rejected; record declaration restored.
// Complete actor getter observations, full-handle/native-slot 283/314; with shared prop
// byte displacement 282/315; with live count record 283/314; both additions 282/315.
// Full-handle actor getter plus reused prop displacement kept; getter alone gains only seven.
// Round 168: Complete getter graph: short/byte/signed-byte cleanup 282 each; live slots 284; live
// slots with those ordinals 284 each; shared callback element 284. Opening body restored.
// Round 180: Shared cleanup getter/native prop fields/both 282 each; terminal indexed for
// alone and with those three forms 314 each; signed stop while on the complete getter graph 299.
// Existing complete count-record fields, terminal do with long/short/byte/unsigned
// indices 282 each; terminal for 314/282/282/314. Original body and record view restored.
// Round 344: phase-specific stop/memory receivers 304/286; shared cleanup/terminal ordinal 282;
// stop/memory pair 293; stop/memory with shared ordinal 304/286; both with ordinal 293;
// both with byte shared ordinal 293. All phase snapshots and ordinal changes restored.
// Round 143: 0x26ed40 is open now, but its file is another lane's this round; the bool parameter
// still needs src/unknown_1bba20.cpp. Short memory index 277 (identical); the memory loop as a for
// loop 565 (1204 bytes); the counts loop as a for loop 309; both 565; the `current` store as a plain
// `= NONE` 277 (identical, kept: the word cast was not needed).
// Round 26 (lane 9): a __forceinline declaration of 0x26ed40 in this file with the memory loop calling
// it 324 (917 bytes; it stays a call, so the helper's own file must allow inlining); flag test as a bool
// cast 291; actor local in the slot loop 309; memory test without the entry pointer 277; prop view index
// re-derived 278. Still BLOCKED-BY 0x26ed40 (src/unknown_26e370.cpp) and the bool parameter
// (src/unknown_1bba20.cpp).
// Round 31: still BLOCKED-BY 0x26ed40 (lane file) and the bool parameter (src/unknown_1bba20.cpp).
// Prop walk through 0x26be00/0x26be30 alone (fresh pool reads after the callback) 298 (996 bytes);
// tail read per use 282; prop record re-derived per use 278; named bool for the definition bit 277;
// the bit test as `(bool)((x >> 3) & 1)` 291 (retail: shr/and al, stored in the dead index slot).
// Earlier: the frame is 0x1c instead of 0x20, the actor byte offset is kept in EBX
// instead of EAX and the slot index in ECX instead of EDX, and the cleanup loop keeps its
// countdown in a register instead of a stack slot.
// Round 167: entry cleanup/scan/both constants 285/322/322; uninitialized
// callback/memory/both workspaces 285/285/285; both constants and workspaces
// alone/with final receiver 322/322. Entry scan recovers frame 0x20, not allocation.
// Native unsigned scan late/early 285/322; prop displacement/complete handles
// 285/285; early scan with displacement/handles 322/322; all domains late/early
// 285/322. Original declarations, domains, observations and executable body restored.
// Round 27 reduced preview 261 with a full-image caveat: cleanup pointer/offset/stack countdown 283/981;
// with shared prop walk 297/964; explicit actor offset/retained pointer 311/958; with countdown 310/958;
// native bool predicate 265/983; with countdown 304/999; declarations reordered 320/1012;
// countdown for 283/981, ordinary 285/981. Opening body restored.
// Round 250: existing cleanup helper with fresh admission and long/short/byte/unsigned
// indices 335/335/325/335; cached admission with those domains
// 347/347/346/347. Shared declaration unchanged; original body restored.
// Shared inline/forced declaration diagnostics, each long/short/byte/unsigned,
// 330/303/285/330 and 330/303/285/330; declarations restored.
// Round 29: Existing record/current-datum reference scans, normal/entry workspace declarations and both workspace names: 266 each against unchanged fast 261; ordinary baseline 285 retained. Original scan and include restored.
// Round 109: joint_decline declared inline and called from the memory loop 330 (it then also inlines
// into 0x1bead0 and 0x26ef70, which lose their matches); on the fast image (261 there, caveat): the
// memory test through the cached actor 352, the participant index re-read per store 287, both 371,
// a short memory index 261. The bool `value` needs every declaration changed, one of them in
// src/unknown_1e3920.cpp (another lane's this round).
// Round 383 (fast control 261, ordinary 285): native invitation/destination/both records
// 261/261/261; per-store participant field with invitation/destination/both/both plus short
// ordinal/both plus destination reference 287 each. Original types, field reads and body restored.
// Round 222: Native callback-handler ownership, conditional iterator-result declaration,
// cleanup-only workspace scope, all seven subsets and readonly handler: eight 261 fast
// against unchanged fast 261 (ordinary 285). Original executable body restored.
// Self-exclusion by native pool-slot identity, word/long/dword/unsigned-int
// entry carriers 288/312/312/312; uniformly reused getter carriers 294/313/313/313
// against unchanged fast 261 (ordinary 285). Original pointer test, complete
// handles, getter observations and executable body restored.
// DH round 230 (fast control 261, ordinary 285): iterator actor/handle/both outputs initialized
// 279/274/274; complete zero aggregate 301; their entry-declaration forms 279/274/274/326.
// All restored; frame 0x1c/0x20, actor/displacement allocation and cleanup countdown remain.
// DH round 234 (fast control 261, ordinary 285): direct callback-field observations with
// native iterator/cleanup lexical scopes and unsigned cleanup ordinal, eight forms 261 each.
// Original body restored; frame 0x1c/0x20 and actor/displacement/countdown homes remain.
// Round 186 (fast control 261, ordinary 285): participant pool/readonly pool/guarded data/pool-data
// observations with original/const callback locals 262/262, 262/262, 261/261, 262/262.
// Original pool observations, callback local and body restored; frame and cleanup homes remain.
// DH round 236: terminal three-slot table ordinal initialized at function entry or before
// the tag query, long/short/byte/dword in each lifetime: eight 261 fast, equal to unchanged
// fast control (full 285). Original ordinal lifetime and entire executable body restored;
// frame 0x1c/0x20, actor displacement and cleanup countdown homes remain.
// Y423: Absent-stop continuation with empty-memory continuation, false-count
// dispatch first and ordinary-unit branch first, all eight subsets 261 fast
// against unchanged fast 261 (ordinary 285). Original complete body restored.
// Round 179 (plain 285; an LTCG link of this file with the callee closure, globals and the callers' files
// reproduces the full listing exactly, where --fast does not): `value` as bool at the definition and all
// eight declarations 286 plain; memory test through the entry actor with the body re-derived 1028 bytes,
// with the participant index read per store 1044; joint_decline called (stays a call, 900 bytes); the
// participant index read per store alone 996 bytes; the duplicate memory pointer re-derivation dropped:
// identical code, kept. Without unknown_272b70's object (0x272b70 unresolved, so the 0x258600 ->
// 0x258540 -> 0x258480 chain is compiled with unknown clobbers) the entry and slot loop take retail's
// registers (actor EBP, index EDI, offset spilled to [esp+0x10]): the allocation follows what LTCG knows
// about 0x258600's chain. The memory loop is joint_decline inlined, which its /Ob1 file prevents.
// Round 184 (lane 3, fast control 261, plain 285): the iterator compare against the entry actor 285;
// the 0x7c test and argument through the entry actor 287 (964 bytes); the tail reads (0x3f4, 7, 0x1c,
// 0x18, 0x54) through it 291 (974 bytes); the prop-list clear through it 290; 0x1e1740's slot-local
// loop 261 (same code). 0x258600 takes the actor index in EDI in both builds. Still BLOCKED-BY
// 0x26ed40 (inlined in retail, kept out of line by its file's flags).
// Round 132 (lane 6, plain): the prop-owner scan through the existing record-pool iterator
// (data_iterator_next_inlined) in place of the hand-expanded index scan and NULL test 281 (kept;
// 981 bytes; the found block now sits out of line as in retail); on that: the prop walk through
// prop_node_get at each use 284; through one prop_node_get pointer local 290 (965 bytes); the
// participant index read at each store 299 (997 bytes); the scan through the datum iterator 281
// (same code); every actor read through a fresh actor_get with no actor local 310 (1012 bytes, but
// aligned 153 against 190: frame 0x20, index EDI, callback ECX and the spilled offset are then all
// retail's, and only retail's cached actor pointer in EBP is missing).
// Round 67 (lane 16, plain each): every function in 0x258600's callee closure (0x258540, 0x258480, 0x16ba40) is
// matched, so that lead is not a stub or unmatched body there; 0x2628f0 (a direct callee) and deeper 0x1e3b60,
// 0xcc810, 0x203bf0 and 0x28f8d0 are unmatched. A named bool for the definition bit (`bool counted = definition
// && ...; if (counted)`) 285 (identical code); the memory test through the entry actor with the body re-derived
// 352 (1028 bytes: frame 0x20 and the cursor spilled to +0x14 as retail, but the actor offset and index fold into
// one `index * 0xb6 + i` multiply instead of retail's spilled offset plus an i*12 IV); that with a short memory
// index 371 (1044 bytes); the bit tested as `*definition & 8` 285; 0x203ed0's argument as `value != 0` 285.
// Y488: native actor members at 0x10/0x1c/0x3f4, seven subsets and
// all with short bounded cleanup ordinal, eight 261 against fast control 261.
// Real type and complete body restored; ordinary 285, frame/actor/cleanup homes remain.
// Y499: native cleanup/prop-iterator/actor-iterator phase scopes, seven subsets and
// all with terminal receiver role name, eight 266 against fast control 266 (ordinary 281).
// Original body restored; frame 0x1c/0x20, actor/displacement and cleanup homes remain.
// M305: Native terminal parallel-table bound walk, for/while, less/not-equal and pointer declaration orders
// 270/269/270/269/270/269/270/269 fast versus unchanged fast 266 (ordinary 281).
// M3 lane 10 r73 (fast control 266 at 980 bytes, plain 281; aligned/masked in brackets, control [182/112]): the slot pointer named after the stop read 283
// (981) [192/110], before it 283 [192/110], with a type local and a selected pointer 286 [193/114]; the memory test through the entry actor alone 293 (997)
// [155/90], the best shape here; the actor refreshed after 0x258600 296 (997) [200/112]. Retail reads `.type` folded and computes the slot address with a
// separate `lea` before the branch, with the stop pointer in ECX and the index in EDI; ours keeps the index in ECX, so stop takes EDI. Still BLOCKED-BY 0x26ed40.
// T61: Actual memory-entry/callback-field/terminal-actor record references, seven subsets
// 266/282/282/266/266/282/282; all with bounded short memory ordinal 282
// (unchanged reduced control 266, full 281). NOT kept: no exact receiver graph;
// original observations, ordinal, iterators and complete body restored.
// MiniMax E (11-10): no new form, no lower score: the memory walk is still expanded at this site, so
// the walk's index keeps the actor offset and the step's size apart where retail keeps them
// together; that expansion's shape is set in another file, which this lane may not edit.
// MiniMax E (11-04): no new form, no lower score; the memory walk's pointer walk, its index
// body, the twice-read slot and the for-loop forms score 285, 370, 286, 288 and 555 against the
// unchanged 266 (fast; 281 ordinary).
// Y606: Actual participant element pointer/reference, promoted/native slot: four
// at 288 fast; member-array mutable/immutable bases, captured/live slots:
// 259/259/285/285 versus fast 266 (full 281). NOT kept: seven-point lead;
// native frame remains 0x1c/0x20. Original type/body restored.
// Y608: One twice-used low-byte input truth carrier, bool/byte/signed-char/word/short/
// dword/long/64-bit, 307/266/266/282/282/282/282/343 fast against control 266 (full 281).
// NOT kept: no exact graph; frame/displacement/countdown homes remain. Original body restored.
// DH379: Condition-owned stop/prop-next/actor-next results, seven subsets and immutable
// bindings: 266/266/266/266/266/266/266/266 fast, against its unchanged reduced control. NOT kept:
// no byte match or native frame/receiver recovery; original complete body restored.
// Round 82 (m3 lane 10, fast control 236, aligned 106 [LCS, frame offsets kept]): the prop walk through the
// existing 0x26be00/0x26be30 with the node pointer for the view index 285 (974 bytes) [142]; the same with the
// view index re-read through prop_node_get after the callback 287 (948) [141]; that plus the iterator compare
// against the cached actor 298 (942) [76: the prop walk, slot loop head and compare then line up with retail;
// the frame is 0x1c without retail's memory-walk counter slot]; the cached-actor compare alone 308 (942) [104];
// that walk and compare with the memory type test through the cached actor 292 (990) [124], with a short
// memory index 294 (990) [124]; walk and compare with a short memory index 298 (942) [76]. Still BLOCKED-BY
// 0x26ed40: the memory walk is joint_decline inlined (its short index keeps the actor offset and i*12 apart).
// Round 62 (m3 lane 2, fast; 0x26ed40 matched each time it was called): the counts record read through g_5047f4 at each
// use 236 (same code); the stop argument as `slot_index >= 4 ? NULL : slot` 236 (same code); the joint entry address
// written at each store 314 (1006 bytes); the memory walk as retail's source presumably was (short index, type tested
// through the cached actor, a call to the existing 0x26ed40) 364 (894 bytes: the actor offset then goes to EAX and is
// spilled as in retail, the index takes EBX); that with the prop walk through the existing 0x26be00/0x26be30 and
// prop_node_get for the view index 361 (884 bytes); the actor-iterator test by index (`iterator.actor_index !=
// actor_index`) 289; the slot loop with a slot pointer as the matched 0x1e23c0 writes it 236 (same code). Retail's tail
// also keeps NONE in EDI for the definition walk and stores the definition bit into the dead index slot. Still
// BLOCKED-BY 0x26ed40 (inlined in retail; its file's /Ob1 keeps it out of line here: a build-flag decision).
// M3 lane 10 r94 (fast, 0x26ed40/0x1e2150/0x258600/0x1e4990 listed, all MATCH; base 236, aligned 106, masked 65): no new form.
// The first difference (+0x3: retail loads the actor pool into ECX and the offset into EAX, and keeps the actor pointer in EBP
// unspilled) follows the memory walk, which is joint_decline (0x26ed40, MATCH) inlined in retail: its file's /Ob1 keeps it out
// of line (a build-flag decision; `inline` on it costs 0x1bead0 and 0x26ef70), and the bool `value` needs the declaration in
// src/unknown_1e3920.cpp, another lane's file this round. Still BLOCKED-BY 0x26ed40. Tried in the body: the prop walk with a
// `next_index` local in place of the `current` copy 237; the unit branch first (`if (!actor->unknown007)`) 271; the prop record
// released before the view record 286; the counts loop index as short 236 and the stop callback read at each use 236 (both the
// same code).
// MiniMax A (11-13): no new form, no lower score (236): the first difference is at +0x3, where retail loads the record pool
// pointer into ecx and this build loads it into eax, and the body is 22 bytes short because retail expands 0x26ed40 into it
// (BLOCKED-BY 0x26ed40, whose file is not this lane's).
// MiniMax B (11-14, run 75): no new form, no lower score (236); the body is left as it was. What still differs: the first difference is
// at +0x3, where retail loads the record pool pointer into ECX and this build loads it into EAX, and the body is 22 bytes short of
// retail's 980 because retail expands 0x26ed40 into it: BLOCKED-BY 0x26ed40 (src/unknown_26e370.cpp).
// M3 lane 10 r106 (fast, callers and callees matched throughout): `value` as bool at the definition and all eight
// declarations 288 (retail pushes the raw dword to 0x203ed0 and later tests its low byte); the memory walk as a test
// through the cached actor and a call to joint_decline with a file-local `__forceinline` declaration 364 (894 B: the
// redeclaration is not honoured across files); the view index re-read from the pool after the 0x1e2150 callback 280
// (974 B), with the iterator compare against the cached actor 274; the memory walk as a counted for 526 (1182 B, it
// unrolls). Retail also stores the definition-bit test into the dead actor_index slot ([esp+0x34]) before branching on
// it, the shape of an inlined helper's returned bool.
// NOT kept (coordinator review, MiniMax D 11-15): 236 -> 216 rested on a bool flag set by one test and read by the
// next (definition_bit = false; if (definition) definition_bit = ...; if (definition_bit)), a form kept only with
// a byte match.
// Round 454: successor captured before unlink, while, byte address, same tracking receiver 237, successor
// captured before unlink, while, typed helper, same tracking receiver 237, successor captured before
// unlink, for, byte address, same tracking receiver 237, successor captured before unlink, for, typed
// helper, same tracking receiver 237, successor captured before unlink, while, byte address, refreshed
// tracking lookup 278, successor captured before unlink, while, typed helper, refreshed tracking lookup
// 278, successor captured before unlink, for, byte address, refreshed tracking lookup 278, successor
// captured before unlink, for, typed helper, refreshed tracking lookup 278. Capturing the successor
// separately scores 237 with the existing tracking receiver. Refreshing the receiver after the callback
// follows the retail load but scores 278. The original walk and body are restored. The two opening score
// headings are merged into one.
// MiniMax D (11-17): no new form, no lower score (236): the first difference is still at +0x3, where retail
// loads the record pool pointer into ECX and this build loads it into EAX, and the body is still 22 bytes
// short of retail's 980 because retail expands 0x26ed40 into it; BLOCKED-BY 0x26ed40
// (src/unknown_26e370.cpp), which this lane may not edit.
// M3 lane 5 r197 (fast with 0x1e0160, 0x26ed40, both MATCH throughout; aligned exact / register-masked counts in
// brackets, base [106/69]; all restored). Diagnostic, reverted at once (a hand copy of an existing helper is not keepable):
// a file-local forceinline twin of joint_decline (actor re-derived, participant index read at each store) called from
// `for (short i = 0; i < 4; i++) if (actor->memory[i].type != NONE)` 301 at 1006 B [75/48]: the head then takes retail's
// registers (pool ECX, offset EAX and spilled to +0x10) and the memory walk is retail's (cursor EBX, byte offset EDX,
// countdown in a stack slot); left with it: frame 0x24 against 0x20 with the actor pointer spilled (ours uses EBP inside
// the prop walk), the raw `value` push, retail's prop walk (pool re-read after the 0x1e2150 callback, its two record
// lookups) and the definition bit's byte in the dead index slot. On the twin: the prop record re-derived from the pool at
// both reads 325 (1022 B) [84/72], that with the iterator compared against the cached actor 284 (990 B) [77/64]; those
// two without the twin 274. The 0x258600 call replaced by an undefined extern (no register summary) 240: not the cause
// (the opaque call takes no argument, so the index leaves EDI). The definition-bit test through a new forceinline helper
// with a false-then-set result 216 (966 B; the byte lands in the dead index slot as retail, the same code as the flag
// form reverted on 11-15, a match-only form), through a helper returning the direct expression 236 (same code). Still
// BLOCKED-BY 0x26ed40: retail expands it here and its file's inline setting keeps it a call in this build.
// M3 lane 4 r222 (fast with 0x26ed40, 0x1e2150, 0x258600, 0x1e4990 and 0x1e0160, all matched; control 236, aligned 108): the
// iterator compared against the cached actor alone 308 (942 B); the memory walk as the existing joint_decline call under the
// type test 348 (910 B, a call where retail expands it); the definition bit as a byte test `*definition & 8` 236 (same code);
// `(bool)value` for the 0x203ed0 argument 236 (same code); the counts loop index as short 236 (same code). Still
// BLOCKED-BY 0x26ed40 (expanded in retail, kept out of line by its file's inline setting).
// M3 lane 13 r115 (plain unless marked fast; each step on the one before; lead saved as build/r115/lead-1e1a00.patch
// in the m3-lane13 worktree; all restored): memory walk as `for (short i...) if (actor->memory[i].type != NONE)` calling
// a file-local forceinline copy of joint_decline 301 (1006 B, fast); prop walk through 0x26be00/0x26be30 as matched
// 0x1e23c0 writes it, the view index re-read through prop_node_get after the 0x1e2150 callback 303; the iterator
// compared against the cached actor 223 (974 B); written `actor != other` (retail's cmp order) 223; the post-callback
// prop node as a named pointer for the test and the release 196 (prop walk exact); the definition bit as a bool flag
// (false, set when the definition exists) 218 (980 B, tail exact); `value` as bool at the definition and all eight
// declarations, passed to 0x203ed0 unconverted, 4 plain and fast: only the slot loop's `lea` of the slot address
// sits before the handler-table loads where retail has it after the `test`. Slot-loop spellings on that 4: a slot
// pointer local 4 / passed as the argument 6; the type named first 4; a handler pointer with a stop local 4; the table
// expression at the test and the call 4; type and handler and stop locals 4; a handler pointer with `handler->stop`
// tested and called, also const, also with a stop local tested: MATCH on the fast image but 297 plain (996 B, frame
// 0x24: actor_index leaves EDI in the head and the byte offset takes EBX); the type named with the table read at the
// test and the call 297. The fast image flips to 297 too once it holds both 0xf0fd0's closure and the file of
// 0x1fb360/0x1fb510 (each alone keeps the match; their path into 0xcbf60 changes where LTCG enters the cycle
// 0x1e1a00 -> 0xcbf60 -> 0xcc810 -> 0x1bbdf0 -> 0x1e1a00; with 0x1fb510 emptied, diagnostic, still 297, so 0x1fb360's
// path decides it); 0x1e1a00's definition moved to the end of its file 297.
// Permuter on the 4 (600 s): no better variant. Alone on the original body, `value` as bool 288.
// M3 lane 5 r212 (fast on round 189's full-image list: 0xf0fd0, 0x1fb360, the callers and callees, all as before; control 236
// [masked 41, exact 82]): `(bool)value` at the 0x203ed0 call 236 (same code); `actor_get(actor_index) != other` 236 (same
// code); `!unit[0xaa]` 236 (same code); the memory walk through the cached actor pointer 308 (942 B), with a short index 308.
// Diagnostic (reverted): the memory walk removed 397 (862 B): the head then loads the pool into ECX and the offset into EAX
// as retail (actor_index moves to EBX), so the walk's shape is what sets the head. Still BLOCKED-BY 0x26ed40 (retail expands
// it here) and the bool parameter's declaration in src/unknown_1e3920.cpp (avoided this round).
// M3 lane 7 r189 (fast with 0xf0fd0, 0x1fb360, the ten callers, 0x26be00, 0x26be30, 0x203ed0, 0x1e22d0, 0x26ed40: this list
// reproduces the full image's allocation; control 236, nothing kept). Re-built lane 13's lead on today's body (file-local
// forceinline copy of joint_decline called from a `for (short ...)` memory walk with the test through the entry actor, the
// prop walk through 0x26be00/0x26be30 with a two-use node pointer, `actor != other`, the definition bit as a false-then-set
// bool, `value` as bool at the definition and in all eight declarations): 4 at 980 bytes, the only difference being the slot
// loop, where ours forms the slot address right after the type read and loads the handler into EDX, retail loads handler and
// stop through ECX and forms the address after the test. On that lead, same code (4 each): the stop read twice with no
// local; the type in a short or long local; `slot_index >= 4 ? NULL : &slot`; `stop != NULL` with `(*stop)(...)` and
// `actor->slots + slot_index`; the handler held as a dword or an untyped pointer and cast for the stop read; a handler
// pointer read once into the stop local; the stop local with the test re-reading the table; one more named local in the tail
// (the game time). Flips the whole allocation (frame 0x24, the byte offset in EBX, the actor index read from the stack and
// EDI pushed only before 0x258600): the handler pointer with `handler->stop` tested and called 297 (996 bytes); that with one
// to seven unused locals 297 each; with the handler const, at function scope, with `other != actor`, with the slot index
// declared ahead of its loop, with a slot pointer in the call's block or ahead of the loop, with the counts pointer dropped
// or one more local 297 each; with the direct definition test 289 (990); with a long memory index 494 (1172); the slot
// pointer named in the call's block 297, between the stop read and its test 297, as the selected argument 298; a pointer to
// the stop field tested and called 299; the handler pointer with a stop local and the test on the field 297. So any pointer
// local the loop reads twice, or a named slot address, flips it; integers and once-read pointers are propagated away.
// The handler-pointer form is byte-exact (MATCH) in a reduced image without src/unknown_1fb350.cpp, and the permuter's
// baseline shows the flip in the full image too (285 by its count, `sub esp, 0x24`); its 600 s annealed run with 0xf0fd0
// and 0x1fb360 as context (21 tries) found nothing below that. Diagnostic: this whole file's contents placed in
// src/actors.cpp (same flags, earlier in source order) 297, so the file's position does not choose the state. Built only
// from existing functions (joint_decline called, direct definition test, the prop walk, the cached compare, bool value) 397
// (862 bytes), so no part of the lead is a gain without the expanded helper. Still BLOCKED-BY 0x26ed40 for a natural form
// (marked inline it also expands in 0x1bead0 and 0x26ef70), and on the link-time state for the handler pointer.
// MiniMax C (11-19): no gain (236, baseline; body restored). The known 216 form holds the definition bit in a byte flag set by the tests and read by the next test, which is kept only with a byte match. What is left is the head: ours loads the pool global and the slot table into other registers than retail (the pool into EAX against retail ECX) and keeps the actor index in EBX against retail EAX.
// M3 lane 2 r114 (fast with 0xf0fd0/0x1fb360/0x26be00/0x26be30/0x203ed0/0x1e22d0/0x26ed40; control 236), tail forms the
// list above lacks: the definition test held in a bool from the `&&` expression (retail stores the bit into the dead
// [esp+0x34] slot before branching, the shape of a named phi) 236 (same code: no store); the definition read from the
// cached actor instead of a fresh lookup 298 (946 B); the last block through the cached actor 296 (990 B); the last
// block re-deriving the actor at each of its three uses 251 (980 B, retail's length, aligned 161 / masked 114 against
// 106 / 65); the bit test spelled `!= NULL` / `!= 0` 236 (same code). In the tail retail keeps NONE in EDI and the pool in
// EBP after the 0xcbf60 call and reloads the scaled index from +0x10 at each lookup; ours puts the pool in EDI, the index
// in EBP and compares with -1 immediates. Still BLOCKED-BY 0x26ed40.
// M3 lane 8 r202 (fast with the nine callers, all MATCH each time; control 236, aligned 110, register-masked 69): every caller is
// machine 3's, so `value` as bool at the definition and all eight declarations (retail's raw push to 0x203ed0 and low-byte
// tests) 288 (aligned 108, masked 66); that with the view index re-read after the 0x1e2150 callback and the iterator compared
// against the cached actor 208 at 958 B but aligned 113, masked 86 (the prop walk hoists the pool's data address; one shifted
// region re-syncs, so not a real gain), the same through the existing prop_node_get at each use 208 (same code); bool with the
// re-read 255; bool with the cached compare 327 (926 B, aligned 105, masked 63). Still BLOCKED-BY 0x26ed40.
// M3 lane 12 r160 (fast with 0x26ed40's nine callers and the matched functions of its file; control 236): the memory
// walk calling 0x26ed40 under the type test through the cached actor 364 as a short for loop or a long do loop (a call);
// with `inline` on 0x26ed40 301/319 (1006 bytes), 0x1bead0 and 0x26ef70 then expanding it too and losing their match;
// its file without the inline-depth flag (diagnostic, flags unchanged) the same three expansions; `value != 0` 236 and
// `memory + memory_index` 236 (same code). Retail keeps the call at all eight other sites. Still BLOCKED-BY 0x26ed40.
// Signed/unsigned byte-displacement for/do walks 297 each. End-bounded screen with a
// fresh entry from byte distance, element distance, short index or advanced byte
// displacement 285/362/341/296. The actor-pool load and scaled-index register remain.
// M3 lane 2 r118 (fast with 0xf0fd0/0x1fb360/0x26be00/0x26be30/0x203ed0/0x1e22d0/0x26ed40, all MATCH; control 236): the
// memory walk's entry through the existing element_502424_get 236 (same code); the prop walk's node through the existing
// prop_node_get view (next_index, view_index) 236 (same code); both 236; the slot loop with a slot pointer local as
// matched 0x1e23c0 writes it 236 (same code); the prop walk through the 0x26be00/0x26be30 iterator with the node
// re-derived through prop_node_get after the 0x1e2150 callback (retail's re-read) 285 (948 B). Still BLOCKED-BY
// 0x26ed40 (expanded in retail, kept a call by its file's inline setting) and by `value` as bool, whose declaration in
// src/unknown_1e3920.cpp sits in a file another lane holds this round.
// Signed/unsigned byte-displacement for/do walks 297 each. End-bounded screen with a
// fresh entry from byte distance, element distance, short index or advanced byte
// displacement 285/362/341/296. The actor-pool load and scaled-index register remain.
// M3 lane 6 r217 (fast with 0xf0fd0/0x1fb360/0x26be00/0x26be30/0x203ed0/0x1e22d0/0x26ed40, all MATCH; control 236, aligned
// 82, masked 41): the invitation test through the entry actor with the body through the re-derived entry 319 (1006 B), that
// as a `for (short ...)` walk 339 (1022 B); the first prop index read through the cached actor 309 (942 B); the invitation
// index as short in the do-while 236 (same code); the invitation walk as a plain `for (long ...)` 526 (1182 B). Still
// BLOCKED-BY 0x26ed40.
// M3 lane 11 r141 (fast with 0xf0fd0, 0x1fb360, the ten callers, 0x26be00, 0x26be30, 0x203ed0, 0x1e22d0, 0x26ed40, 0x1e2150,
// 0x258600 and 0x1e4990, all as before in every run; control 236, aligned differing rows 82, 43 with registers masked):
// kept, 236 -> 59 at 974 B (aligned 9), plain check 59. No copy of a helper function is needed for round 115's lead: the
// memory walk written in place as `for (short ...)` testing `actor->memory[i].type` through the cached actor, with the
// release steps as retail expands them (the owner looked up again, the entry's short read at each of its two uses, the
// final store through `owner->memory[i]`), together with the prop walk through 0x26be00/0x26be30 (the node re-read
// through prop_node_get after the 0x1e2150 callback) and the iterator compared against the cached actor, is 196 (aligned
// 9, first difference +0x40); each alone or in pairs raises the count (walk 301, prop walk 285, compare 308, walk and
// prop walk 303, prop walk and compare 299). On 196: `value` as bool at the definition and its eight declarations
// (retail pushes the parameter's dword to 0x203ed0 unconverted and tests its low byte) 58 with `actor != other`, 59 with
// `other != actor` (kept: the operand order main had); with the definition bit as a false-then-set bool 4 at retail's
// 980 B (the flag form, match-only: only the slot loop's `lea` then sits ahead of the handler loads) and on 196 alone
// 218. Spellings of the walk on the 58 form: the final store through the entry pointer (`memory->type = NONE`) 294, also
// without the owner local 294; the entry's short in a named local 107; a long counter 486 (1166 B); the real
// joint_decline called in place of the steps 397 at 862 B (retail expands it here and calls it from its six other
// callers, all matched). Slot loop on the 4 form: the slot address in a pointer local between the stop read and its
// test 4 (on 196: 198, the select then masks the other way round), ahead of the stop read 4 (same code); the type in a
// short local or bound to a `short const &` 4 (same code); the stop bound to a const reference 4 (same code); the
// argument through a new inline accessor returning the slot or NULL 4 (same code); the handler pointer with its stop
// tested and called 297 (996 B, frame 0x24: the listed whole-allocation flip), with the accessor 297. Still open for the
// match: the handler loads staying in ECX with the `lea` after the test, and the stored definition bit.
// M3 lane 3 r289 (fast with 0x1e23c0, 0x1e22d0, 0x1e2150 and 0x1e17d0, all MATCH throughout; control 59; plain where noted).
// Retail's sibling slot loops fall in two groups: 0x1e23c0, 0x1e2150 and 0x1e17d0 keep the actor index on the stack in the
// loop and form the slot address right after the type load (their slot-pointer-first source matches), while 0x1e22d0 and
// this function keep it in a callee-saved register and form the address after the stop test, the handler chain staying
// in ECX. On the listed 4 form (flag bool + `actor != other`; 4 in the plain check too): address spellings for the call's
// slot pointer or the type read (byte arithmetic in either association, `actor->slots + slot_index`, a `slots` pointer
// for both) 4 each (same code); a `slots` pointer for only one of the two 264 (980 B, the flipped allocation); a
// file-local inline accessor for the handler, the type, the stop pointer or two of them 4 each; handler and type in
// named locals 4; the stop read twice through the type 297; the selected slot pointer in a local before or after the
// stop read 298; references or an entry pointer for the handler, the stop field or the type 4 each; a memcpy read of
// the stop field or of the type 4 each; 1..13 unused locals at the top 4, 14..64 8 (no matching state). Diagnostic
// (reverted at once): the handler read through a pointer-to-volatile, as 0x1e22d0 has it, gives MATCH in the fast image;
// so does the handler read as a four-byte memcpy of its table entry (const or plain pointer, `&table[type]` or
// `table + type`; check.py --fast agreed, 19 of 19 in this file; without the flag 53, without the compare order 1). The
// plain check gives 297 at 996 B for every one of them (the volatile read, the memcpy in three spellings and with a type
// local, with 1, 2, 4 or 8 unused locals; 289 at 990 B without the flag): in the full image they push EDI only after the
// loop, keep the actor index on the stack inside it and form the address early, the other group's shape. The fast image
// is not faithful for this function once the loop holds such a read: trust only the plain check. Body unchanged (59).
// Open: what keeps the actor index in EDI through the loop in the full image while the address is formed late.
// M3 lane 1 r143 (fast with 0xf0fd0 and 0x1fb360, the image that reproduces the plain result): the definition bit as a
// named bool in its own `if` nested under `if (definition)` 54 (976 B; the byte store is still dropped); the false-then-set
// bool 5, with `actor != other` 4 (B: only the slot loop's `lea` left; ours gives the handler EDX once the `lea` frees it,
// retail reuses ECX and forms the `lea` after the test). On B: the handler and stop read again at the call 4; a handler
// pointer local 4; a short type local plus the handler local (0x1e22d0's text without its volatile) 4; the handler bound
// by `s_slot_handler *const &` 4, with the type local 4, through a slot pointer 297 (996 B); the type bound by
// `short const &` 4; the argument as `actor->slots + slot_index` 4, as `slot_index >= 4 ? NULL : ...` 4.
// M3 lane 3 r291 (H2M_FAST with 0xf0fd0 and 0x1fb360, the image that reproduces the plain result; on the listed 4 form,
// the false-then-set definition flag plus `actor != other`, rebuilt: 4 at 980 B, only the slot loop's `lea` ahead of the
// handler loads): the slot loop under a guard `actor->current >= 0` 272 (first difference +0x23); the stop pointer
// declared in the `if` condition 4; the slot index declared ahead of the loop 4; the argument as a slot pointer
// local set to NULL and assigned under `slot_index < 4` 281 (964 B: a branch, not the setge select); the loop as a
// `while` with the increment at the end 4; diagnostic, reverted at once: a compiler read/write barrier between the
// stop read and its test 4 (the barrier does not keep the `lea` after the loads; only a volatile or copied handler
// read does, and those flip the full image to 297). Body unchanged (59).
// M3 lane 7 r211 (h2m fast with 0xf0fd0 and 0x1fb360; on the listed 4 form, rebuilt: 4 at 980 B): the type in a `long`
// local 4; `if (!stop) continue;` then the call 4; the call as `(*stop)(...)` with a typed null arm 4; the handler table
// bound to a `s_slot_handler *const *` local before the loop 4 (all the same code); the argument's slot through a second
// actor_get(actor_index) 273. Body unchanged (59).
// M3 lane 16 r174 (h2m fast with 0xf0fd0 and 0x1fb360; control 59, aligned 13): the false-then-set flag rebuilt as
// `bool counted = false; if (definition) counted = (*(dword *)definition >> 3) & 1; if (counted)` with `actor != other`
// 4 at 980 B (plain check 4 too); the same flag set by `if (definition && bit) counted = true;` 57 (974 B, the byte store
// dropped) and nested under `if (definition)` 57. On the 4 form: the stop assigned inside the `if` condition 4; the
// stop declared ahead of the loop 4; the selected slot in a local inside the call's block 4; the table read twice (test
// and call) 4; `slot_index >= 4 ? NULL : ...` 4 (all the same code). Diagnostic, reverted: the handler read as a
// four-byte memcpy now gives 297 in the reduced image too (996 B, frame 0x24, actor index on the stack in the loop), so
// the reduced image agrees with the plain check on that form. Reading of the last 4: retail's handler reuses the type's
// ECX while the slot offset is still live (the `lea` comes after the stop test); ours forms the `lea` first, the offset's
// EDX is then free and the handler takes it, which pins the `lea` ahead of the handler load. Body unchanged (59).
// M3 lane 8 r221 (h2m fast with 0xf0fd0 and 0x1fb360; control 59): the listed 4 form rebuilt (false-then-set definition
// flag plus `actor != other`; 4 at 980 B, only the slot loop's `lea` ahead of the handler loads). On it: the slot loop's
// condition as `actor->current >= slot_index` 6; `if (stop != NULL) (*stop)(..., slot_index > 3 ? NULL : &slot)` 6; the
// flag computed as `(... & 8) != 0` 4 (same code). On main's body with `actor != other`: the bit held by a conditional
// initialiser (`bool counted = definition ? bit : false;`) 52 (976 B, no byte store). Body unchanged.
// M3 lane 7 r215 (h2m fast with 0xf0fd0 and 0x1fb360; control 59; the listed 4 form rebuilt, 4 at 980 B). Retail's own
// 0x1e22d0 loop keeps the slot offset in EAX and forms the address in place after the stop test, 0x1e23c0's forms it
// right after the type load: the placement follows from whether the type load and the argument share one address
// temporary. On the 4 form: the slot loop, the `current` store and the 0x258600 call as a force-inlined routine that
// looks the actor up itself 275 (980 B), the loop alone in such a routine 275: the loop then forms the address after
// the test as retail does (offset in EAX, address in place, the handler still through EDX), but two actor pointers
// are live, the outer one is spilled to a stack home and the memory countdown takes EBP (aligned 19). The same
// routines declared plain `static inline` stay out of line: 366 (894 B), 347 (910 B), and 328 (932 B) for the one
// that receives the actor pointer; force-inlined, the one that receives the actor pointer 4 (same code); a per-slot
// routine taking the actor pointer and the index 4 (same code); a per-slot routine taking the slot pointer 297
// (996 B, the listed whole-allocation flip). A second actor pointer local for the loop, declared after or ahead of
// the main one 275/275, also with the `current` store through it 275; a slots pointer taken from a second lookup
// 275; only a loop-local actor pointer, the main one looked up after the 0x258600 call 282 (pool reloaded there).
// Diagnostic, restored at once: 0x1e22d0's text (short type local, handler through a pointer-to-volatile) in this
// image 297 (996 B, frame 0x24), as the plain check gave in r289. The loop's pointer as a plain copy of the main
// one 4, the main one copied from the loop's after the 0x258600 call 4 (same code: copies coalesce, so the late
// address needs two looked-up pointers live at once). Body unchanged (59).
// M3 lane 15 r137 (H2M_FAST with 0xf0fd0 and 0x1fb360; control 59; the listed 4 form rebuilt, 4 at 980 B, only the
// slot loop's `lea` ahead of the handler loads). Retail's own 0x1e2150 and 0x1e23c0 (slot pointer named, type read
// through it) form the address right after the type load as ours does; 0x1e22d0 and this function form it after the
// stop test, where the handler reuses the type's ECX. On the 4 form: the type in a `short` local and the handler in a
// plain `s_slot_handler const *` local 4; the type read by a raw offset associated the other way
// (`actor + slot_index * 0x40 + 0x90`) 4; the argument as `(s_slot *)((byte *)actor + 0x90) + slot_index` 4 and as
// `actor->slots + slot_index` 4 (all the same code: the address is shared whatever its spelling). On main's body with
// `actor != other`: the bit held as `bool counted = definition && bit;` 57 (974 B, no byte store). Body unchanged (59).
// M3 lane 3 r302 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B). Reading of the definition block: retail computes the bit into AL (`shr eax, 3; and al, 1`), stores it to the
// dead actor-index home [esp+0x34] and branches on the flags, which is exactly the false-then-set flag form; so that form
// is retail's there and only the slot loop's `lea` stays (ours forms it after the type load, the handler then takes EDX;
// retail's handler reuses the type's ECX and the `lea` sits between the stop test and its jump). On the 4 form, each a
// no-code file-local inline accessor: for the loop bound (`actor->current`) 4, for the `slot_index < 4` test 4, for the
// type read 4, all three together 4 (same code each). Diagnostic, restored at once: the handler read as a four-byte
// memcpy of its table entry 297 (996 B, frame 0x24, EDI pushed after the loop: the listed whole-allocation flip, now in the reduced image too).
// Body unchanged (59).
// M3 lane 5 r240 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH throughout; on the listed 4 form, rebuilt: 4 at 980 B): the
// stop call split into two calls by `slot_index < 4` arms 282 (964 B, a branch for the select); a `slots` base local for
// both the type read and the argument 4 (same code); the handler bound by `s_slot_handler const &`, its stop tested and
// called through it 297 (996 B); the loop's actor pointer bound by `s_actor_view *const &` 4 (same code); the stop bound
// by `t_slot_proc const &` to the handler's field 299 (996 B). Body unchanged (59).
// M3 lane 4 r257 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B). Measured cause of the last 4: on that form the code is generated slot address first, then the type load;
// the three loop temporaries then take scratch registers in turn (type ECX, offset EDX, handler EDX again because the
// address has already consumed the offset), and the handler overwriting EDX is what pins the `lea` ahead of it in the
// schedule. Retail generates the address last (after the stop test): the offset is still live when the handler is
// loaded, EAX is already bound to the address, so the handler reuses the type's ECX. So retail's slot address is
// materialised after its first use inside the type load, not ahead of it. Forced schedule changes in that block (30
// tried) leave the 4, as expected from that reading. On the 4 form: a plain slot pointer taken after the stop read
// and ahead of the test, the call passing `slot_index < 4 ? slot : NULL` 297 (996 B, frame 0x24: the listed
// whole-allocation flip, in which the actor's pool offset keeps EBX through the memory loop and the actor index
// stays on the stack in the slot loop); that with a `short` type local 297; that with the pointer declared ahead of
// the stop read and assigned after it 297; the pointer assigned inside the type read's index expression 297; the
// pointer declared in the call's block 297; a NULL pointer assigned under `slot_index < 4` in the call's block 281
// (964 B, a branch for the select); a named byte offset used for the type read and for the argument 299 (996 B).
// Body unchanged (59).
// M3 lane 13 r154 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59, the listed 4 form rebuilt: 4 at 980 B).
// Scheduler reading of the slot loop's test block on the 4 form: the slot address (`lea eax <- edx, ebp`) is generated
// before the type load and shared with it, so the handler load is given EDX after the address has read it and must
// follow the `lea`; retail's handler reuses the type's ECX and the `lea` lands after the stop test. On the 4 form:
// 0x1a80e0's spelling (slot pointer first, type read through it, `slot_index < 4 ? slot : 0`) 297 (996 B); a slot pointer
// for the type read with the argument formed again 4 (same code); a short type local with the handler table read at the
// test and at the call 297 (996 B); a NULL slot pointer set under `slot_index < 4` in the call's block 281 (964 B). On
// main's body: `actor != other` alone 58 (one point). Body unchanged (59).
// With the false-then-set definition Boolean and actor-first compare, slot type through a member
// pointer 4/4, header view 4/4, or fixed-size copy 297/297 with stop-member/guard forms.
// Direct type with stop member pointer 4, and const slot record with guard declaration 4.
// NOT kept: the six 980-byte forms still form the slot address before the handler test.
// The fixed-size copies grow the frame to 0x24 and keep the early address.
// M3 lane 15 r145 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B). Measured cause of the listed whole-allocation flip (297): on the 4 form the handler is a scratch temporary
// (EDX, the slot offset's register once the address is formed); a handler pointer local with `handler->stop` tested and
// called makes it an allocator candidate that takes ECX as retail's does, but the slot loop's test block then holds six
// candidates instead of five, the actor pointer's rank rises from 14 to 18 (its one reference there, weight 2), passes
// the memory walk's pointer (15), the actor is coloured first and the scaled actor offset then takes EBX for the head
// and the memory walk. With that one rank forced back under the walk pointer's (a forced compile, not source) the
// handler-local form MATCHes, so one count is left: the actor pointer must rank at or below the memory walk's pointer
// with the handler named (three points). On the handler-local form: the handler read once into a `stop` local 4 (it
// folds back); the clump index, the unit index, the prop index or the view index named for their two uses 297 / 297 /
// 297 / 295; a guard `if (0 <= actor->current)` around the slot loop 270 at 980 B (the allocation and the slot loop are
// retail's: the index's initialisation leaves the entry block, nine candidates become eight and the actor ranks 8; but
// the head then tests `cmp ..., 0` ahead of `xor esi, esi` and jumps over padding), written `actor->current >= 0` 272;
// the index initialised ahead of the guard, or assigned inside it 297 / 297; the index declared ahead of the lookup,
// or initialised outside a `for (; ...)` 297 / 297; an empty `do {} while (false);` after the lookup, after the slot
// loop, ahead of the memory walk, or wrapped round the slot loop 297 each; the memory test through a pointer local 297;
// the owner looked up after the entry pointer 355 (1028 B); the `current` store after the 0x258600 call 297; the memory
// walk in a force-inlined helper 297; the slot loop (handler local) in a force-inlined helper, with or without the
// `current` store 297 / 297. Body unchanged (59).
// With the separate definition flag, slot-owner bound/type/both/callback/bound and callback/type and callback/all 4/4/4/4/4/8/4.
// Slot-owner view acquired first 4. NOT kept: the match-only forms still form the slot address before the handler test.
// M3 lane 16 r189 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B;
// with the handler named and `handler->stop` tested and called 297 at 996 B). The allocator's ranking on the named form:
// the slot loop's test block holds six values (five on the 4 form), so the actor ranks 18 (14) and is coloured ahead of
// the memory walk's stepped pointer (15, created later than the actor), and the scaled actor offset then takes EBX for the
// head and the walk. One more value referenced in the walk's test block or in its latch block would put the walk pointer
// first. On the named form: the walk's last store through the body's `memory` pointer 304 (998 B); the walk's test
// through a named pointer 297 (same code); the joint index read once into a named short for both stores 281 (980 B, the
// head still flipped); the walk index typed long 494 (1172 B). Body unchanged (59).
// M3 lane 5 r252 (H2M_FAST and the plain check, both with 0xf0fd0 and 0x1fb360 listed; control 59; the listed 4 form
// rebuilt, 4 at 980 B; with the handler named, `handler->stop` tested and called, 297 at 996 B). Caution: screened with
// 0x1e1a00 alone (both fast tools agree there) the handler-named form with `other != actor` reads 1 (only the compare's
// operand order left), and with `if (actor == other) continue;`, with `if (!(actor == other))`, or with `actor != other`
// and `other` declared ahead of the iterator it reads MATCH; with 0xf0fd0 and 0x1fb360 listed each is 297, and the plain
// check of the `continue` form is 297 too, so those single-address results are reduced-image artifacts. Allocator reading
// of the handler-named form: the actor pointer ranks 18 (slot-loop test block 6 values, 5 on the 4 form);
// a forced-ranking search: the actor at 15 MATCHes, at 16 not; the memory walk's stepped pointer raised to 16 or 17 does nothing
// and to the top 277. Body unchanged (59).
// M3 lane 6 r251 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B).
// Allocator reading of the handler-named form (297), read with 0xf0fd0 and 0x1fb360 kept in the reduced image (without
// them that image does not reproduce 297): the actor ranks 18 (the slot-loop test block references six values: index, actor,
// slot address, handler, stop and the zero constant) above the memory walk's stepped pointer (15); forced compiles:
// the actor at 15 MATCH, and the walk pointer at 18 (a tie it wins as the later-created value) or 19 MATCH as well, so
// either the actor -3 or the walk pointer +3 is the count to move (the walk pointer loses 22 in the walk body, eleven
// values, where it is live and unreferenced). A forced-ranking search on the 4 form (16 decisions) found nothing below
// 4. Forms on the handler-named form: the walk body without the `memory` pointer local 281 (964 B); the stop tested
// `!= NULL` and called as `(*handler->stop)(...)` 297 (same code). On the 4 form: the slot loop test written
// `actor->current >= slot_index` 6. Body unchanged (59).
// The slot address still precedes the handler loads. Occupied invitations found by a range search with the owner slot derived from the cursor ordinal:
// memory-entry view 335/336/343/344, typed invitations 335/336/343/344 (original tests, handler-owned stop, definition byte, then both).
// Advancing before the callback 291/299, consuming the slot at lookup 296/304, searching for
// callable slots 333/341 and bounding the slot address by the array end 208/157 (direct definition
// test / counted byte with actor-first comparison). Absent definition as zero options 67, shifted
// options 69; both still form the slot address before the stop test.
// M3 lane 8 r259 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B,
// aligned 6). On the 4 form: the slot loop as a `while` with the index declared ahead and stepped at the bottom 4; the
// stop as a `t_slot_proc const` local 4; the type read as `(actor->slots + slot_index)->type` 4; `t_slot_proc stop;`
// declared at function scope 4 (same code each); a guard `if (actor->current >= 0)` around the `for` 272 (980 B, first
// +0x23); that guard around a `do ... while (++slot_index <= actor->current)` 4 (the guard folds). Scratch order on the
// 4 form: the handler load is given EDX once the address has consumed the slot offset, which keeps the `lea` ahead of
// it. Body unchanged (59).
// M3 lane 11 r191 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B; `value` is now bool in every declaration). On the 4 form: the stop read through a file-local inline accessor
// taking the type 4, one taking the actor and the slot index 4; the stop declared in the `if` condition (`if (t_slot_proc
// stop = ...)`) 4; the table entry bound by `s_slot_handler *const &` and its stop read through it 4 (same code each);
// the NULL-or-slot argument computed into a slot pointer ahead of the stop read 298 (996 B, the whole-allocation flip).
// Body unchanged (59).
// M3 lane 12 r213 (fast with 0xf0fd0 and 0x1fb360, MATCH each run; control 59, the listed 4 form 4, the handler-named
// form 297, all re-measured). Allocator ranking on the handler-named form: the actor ranks 18 (entry block +72 over nine
// values, slot-loop test block +24 over six, 31 live-but-unreferenced blocks -170), the memory walk's stepped pointer 15
// (+16, +8, +16, then -3 and -22 in the walk body); the walk body's count moves both alike, so only the entry block, the
// slot-loop blocks, the walk's test and latch blocks or the later blocks where only the actor is live can part them. On the
// 4 form: the memory walk as a `do ... while (++memory_index < 4)` 4 (same code); a base pointer to the memory array for
// the walk's test 278 (964 B). On the handler-named form: the same `do` walk 297; the base pointer 278 (964 B); the handler
// declared at function scope and assigned in the loop 297. Diagnostics, reverted at once: `value` read once (counter test
// on another value) 292, `value` passed as a constant 277 (980 B), so the parameter's entry count is not the lever; the
// handler-named loop calling the stop untested 275 (980 B, still flipped). Body unchanged (59).
// M3 lane 2 r179 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B;
// the handler-named form 297 at 996 B). Allocator reading of the handler-named form: the actor ranks 18 in the first pass
// and is coloured ahead of the memory walk's stepped pointer (15), which is then left without a register. Forced compiles
// of the actor's rank: 15, 13, 10, 8 and 5 MATCH, 16 does not (297), 2 and the bottom 271; a forced-ranking search over
// the slot loop's other values (index, handler, stop, actor index; 24 decisions) found nothing. So the handler-named form
// matches once the walk pointer outranks the actor: each value added to the walk's test or latch block gives the walk
// pointer 4 and costs the actor 2; in the block after the slot loop the actor moves 4 and the walk pointer 2 per value.
// Forms on the handler-named form: the prop index named for its three uses 297; the node's view index named for its test
// and release 295; the unit index named for its test and lookup 297; the 0x7c value named for its test and call 297; the
// handler typed `s_slot_handler const *` 297. Body unchanged (59).
// M3 lane 13 r185 (fast screens with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B;
// the handler-named form 297 at 996 B). Allocator reading: on the 4 form the actor ranks 14 against the walk pointer's 15,
// so one point decides it; each value referenced in the prop walk's body (where the actor is live but unused) costs the
// actor 2. The 4 form with the node's view index named for its test and release 295 (the node pointer stops being a
// value there, the actor rises to 16 and the whole allocation flips); with the unit index, the 0x7c value or the prop
// index named 4 each. Diagnostic, reverted at once: `value` read once (the counts test on another value) 296 on the
// handler-named form, 14 on the 4 form: the entry block still counts nine values, so the parameter is not the lever. On
// the handler-named form: the view index named 295, with the unit index 295, with the unit index and the 0x7c value 295,
// with the 0x7c value 295 (the actor 20); the prop index named 297; the NULL-or-slot argument named inside the stop test's
// block 297. Body unchanged (59).
// M3 lane 5 r282 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B;
// the handler-named form 297 at 996 B). On the 4 form: a NULL slot pointer set under `slot_index < 4` in the call block
// 281 (964 B); the handler named and read once into the stop local 4; the loop as a `while` stepped at the bottom 4 (same
// code each). On the handler-named form: the actor pointer declared const 297; the handler typed const 297. Reading of the
// last 4: scratch temporaries are handed out round-robin (EAX, ECX, EDX); the pool takes ECX, the slot offset EDX and the
// type ECX, so the handler load is allocated with the cursor at EDX, which the address `lea` has already freed; retail's
// handler takes ECX, which needs EDX still busy there (the address formed after the handler load). On the handler-named
// form the memory walk's stepped pointer ranks 15 (entry +16, test +8, latch +16, its first block -3, the walk body -22)
// against the actor's 18 (entry block +72 over nine values, slot test block +24 over six). Body unchanged (59).
// M3 lane 6 r281 (fast with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B).
// Retail forms the slot address in the type-load block too (its `lea` sits after `test ecx, ecx`, ahead of the `je`), so
// the address is not formed in the call block there; the 4 form's one left difference is the handler, which takes EDX
// here (the `lea` has already freed the slot offset) and ECX in retail. On the 4 form: a short type local 4; the
// argument as `slot_index >= 4 ? NULL : ...` 4; the argument as `actor->slots + slot_index` 4; the NULL-or-slot pointer
// named inside the stop test's block 4 (same code each); a slot pointer named after the stop read 297 and ahead of it
// (the type read through it) 297, both at 996 B with the handler in ECX but the slot offset and type swapped (ECX, EDX).
// Diagnostic, reverted at once: the handler read through a volatile pointer as 0x1e22d0 does 297 (996 B, the same swap).
// Body unchanged (59).
// M3 lane 14 r196 (H2M_FAST with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B; the handler-named form 297 at 996 B). On main's body: the definition's flag word as a file-scope bit-field
// with the counted bit tested (`definition && definition->counted`) 59, with `actor != other` 58. On the 4 form: a short
// type local 4; the argument as `slot_index >= 4 ? NULL : ...` 4 (same code each); the memory walk's owner looked up
// ahead of its test and the test read through it 280 (964 B). On the handler-named form: the walk's test as
// `if (... == NONE) continue;` 297 (same code); the owner looked up ahead of the test 280 (964 B). Body unchanged (59).
// Splitting physical slots from excess null callbacks 305, or 313 with the counted byte and actor-first comparison.
// Consuming the physical array by pointer 365/373. Dispatch and invitation release through the slot-owner view
// 59/4 with the original tests / stored bit and actor-first comparison. The split and pointer walks on that view scored 305 and 365. Clearing
// the reacquired invitation through its pointer 294/304. Screening by pointer and passing the ordinal to the
// withdrawal function 338 (894 bytes). The pool accessor and named participant fields 58/4. Both four-difference
// forms reserve 0x20 and reach 980 bytes but still put the slot LEA before the handler load at +0x40.
// NOT kept: the gain requires the false-then-set counted flag and the reversed actor comparison.
// M3 lane 15 r191 (fast screens with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B; the handler-named form 297 at 996 B). Allocator ledger of the handler-named form, block by block: constants
// count as values in a block (0, -1, 4, 0xffff, 1, 0xc and 0x1f are one value each for the whole function), and the
// constant 4 (the slot bound, the walk's countdown and the counts loop's step) and both parameters are counted in the
// entry block, which is how it comes to nine values. The actor's 18 is +188 from thirteen blocks (entry 72, slot test
// 24, slot latch 8, the block after the slot loop 32) less 170 over 31 blocks where it is live and unused; the walk
// pointer's 15 is +40 (the block ahead of the walk 16, its test 8 over two values, its latch 16 over four) less 25.
// One more value in the walk's test or latch block, one fewer in the entry block or the slot test block, one more in
// the prop scan's inner bit loop (weight 4, the shared iterator helper) or two more in any weight-2 block where the
// actor is live and unused would each put the walk pointer first. Forms on the handler-named form: the handler and the
// stop held in one `void *` variable assigned twice 4, in one `long` 4 (the handler folds back to a temporary: the 4
// form's code each); `value` read through a `bool const *` to the parameter at both uses 297 (same code: the address
// does not escape, so the parameter stays a value in the entry block); the walk's test written `type + 1 != 0` 298, as
// `(word)type != 0xffff` 298 (the test block still counts two values). Body unchanged (59).
// M3 lane 6 r289 (fast screen with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B).
// On main's body: the definition bit in a bool set by if/else (`counted = bit` / `counted = false`) 53 (976 B, the byte
// store dropped). On the 4 form: the stop test as `if (!stop) continue;` 4 (same code); the type read through a second
// actor lookup 298 (996 B); the slot index as long 292 (964 B); the argument as `actor->slots + slot_index` 4 (as listed).
// The matched creation side (0x1dfb90) also stores its bit into a dead parameter home before the count step. Body
// unchanged (59).
// M3 lane GD r7 (fast screen with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, all MATCH; control 59; 4 form
// rebuilt 4 at 980 B; handler-named form rebuilt 297 at 996 B): on handler-named form, direct prop_node_get without
// node local 295 (CSE drops node from the release block, same +2 actor swing as naming view_index), with prop_index
// local 295, with memory_index <= 3 295, with clump_index + unit_index locals 295; clump_index + unit_index alone 297;
// prop_iterator.datum_index = NONE 297; memory_index <= 3 / != 4 / unsigned short 297 each; s_joint_invitation struct
// in memory walk 297; s_clump_node in prop walk 297; s_clump_prop in prop_iterator 297; the actor walk comparing
// iterator.actor without other local 297; inline counted-bit helper 297 (4 on the 4 form); batch 2 on handler-named:
// short type local in memory test 297, stepped walk pointer 297, while memory walk 297, other_index / walk_node /
// iter_pool / owner_slot / view_pool locals 297 each (combo 297), prop_pool local 316, counts array pointers 286.
// Body unchanged (59).
// GA r73 (34 fast trials across 3 batches with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, all MATCH; control 59;
// 4 form rebuilt 4 at 980 B; handler-named form rebuilt 297 at 996 B; body unchanged): on the handler-named form,
// confirming the weight-2 live-unused allocator lever in source: re-reading `prop_iterator.data->data + size * index`
// in either the clear or the test (with `prop` in the other) flips the entire head, slot loop (`lea` after `test ecx,
// ecx`), memory walk, prop walk and tail to retail's allocation (`122` at 980 B, first diff `+0x1d6`, `mk=8`; same with
// `data_datum_iterator_next_inlined` 122; both arms re-indexed or `prop` from iterator CSE back to 297; `g_50241c`
// directly 319); `for` loop on `prop_walk` (`entry = function_26be30(...)`) also flips the allocation (`204` at 982 B,
// first diff `+0x139`); and duplicating `record_pool_release(g_502418, prop_walk.index)` into both `if (node->view_index
// != NONE)` and `else` arms (diagnostic, reverted, copied statement where shared code suffices) drops `actor` by -4
// before tail-merging collapses the duplicate call, giving a 0-diff byte MATCH (`980/980 B`, with `prop_index` or
// `continue` also MATCH). Clean non-duplicated trials on handler-named: `prop_node_get`/`prop_ref_get` inside the view
// release `if` 295 each (drops `node`, raises `actor`), `data_datum_iterator_next_inlined` (with `prop` or direct) 297,
// `counts` pointers `do..while` 298, `element_502424_get` + `object_get` + `iterator.actor` 297, `signed char`/`byte`
// memory index 297 each, `handlers` table local 297, `prop_iterator`/`slot` `continue` 297 each, `s_actor_iterator` `for`
// 297, `prop_iterator` `for` 405, flipped `00a`/`007` 298, `object_header_get` unit 297, `short type` + `handler` 297,
// `function_146650()` 297, combined clean forms 297.
// Lane 15 r195 BYTE MATCH, held by machine 3 (2026-12-05; apply only on the user's word): 59 -> 0 in the plain and
// full checks, nothing lost, with: the node release `record_pool_release(g_502418, prop_walk.index)` written in both
// arms of the view-index test (an extra release before it in the first arm; 297 with the single shared call, 183 with
// a `continue` arm, 297 with a helper), the counted bit as a bool started false and set under `if (definition)`,
// `actor != other`, and the slot handler named once and used twice. The same call copied into both arms is held under
// the review rules, so the body is unchanged.
// M3 lane 16 r236 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, all MATCH; control 59; the 4 form
// rebuilt 4 at 980 B; the handler-named form 297 at 996 B). Allocator ranking on the handler-named form re-read: the
// actor 18 against the memory walk's stepped pointer 15 (a tie goes to the walk pointer, created later). On it: the
// memory walk's body behind a file-local always-inline copy of the existing 0x26ed40 helper (a diagnostic, reverted at
// once) 297 (59 on main's body, 4 on the 4 form: the inline boundary is not the lever); the slot loop and the `current`
// store in a new static inline helper with its own actor lookup, called ahead of the body's lookup 367 or after it 364
// (894 B, the helper stays a call); one `short index` shared by the slot loop and the memory walk 297 (same code); the
// prop scan's iterator initialised as an aggregate `{ g_50241c, NONE, NONE }` 297 (4 on the 4 form, same code).
// Body unchanged (59).
// M3 lane GA r77 (29 untried compiled fast trials across 3 batches with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and
// 0x1e23c0 all MATCH; control 59, 4 form rebuilt 4 at 980/980 B, handler-named form rebuilt 297 at 996/980 B; body
// unchanged): on the 4 form, direct `g_46eeb8[actor->slots[slot_index].type]->stop` without `stop` or `handler` local
// 4 (same code), with `short type` local 297 (same code as handler-named); inline `actor_slot_get`, `handlers` table,
// `(long)slot_index` in call, `slots` pointer, and `&(&actor->slots[0])[slot_index]` all 4 (same code). On the
// handler-named form: real cross-TU `joint_decline` (`0x26ed40`) 392 (868 B, stays out of line); `long memory_index`
// 494 (1172 B); `joint_index` + `participant` locals in memory walk body 281 (980 B, frame 0x24); `m =
// &actor->memory[memory_index]` in test, `prop_ref = function_26be30(...)`, `ref_pool`/`view_pool` inside `prop_walk`,
// `slot_index <= 3`, typed `s_ai_counts_view` struct, `owner_ptr` in `prop_iterator`, `slot_index++`, `for` on
// `prop_walk` without entry local, wrapper structs on `prop_walk`/`prop_iterator`, reused `node` across `0x26be30` and
// `prop_node_get`, `slot_handler_get`, `actor_slot_get`, `for` counts loop, `++memory_index`, and `prop_pool` local all
// 297 (same allocation).
// M3 lane 8 r281 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, all MATCH; control 59; the 4
// form rebuilt 4 at 980 B). The counted bit written directly (the rule's direct form of the 4 form's flag): as a
// conditional `bool` 53 (976 B), as a conditional `dword` 52 (980 B: `shr; and eax, 1; je` with no byte store, where
// retail stores `al` to the dead parameter home before its `je`), as `definition != NULL && bit` 58. On the 4 form: the
// slot argument as `slot_index >= 4 ? NULL : ...` 4, the slot argument named inside the `if (stop)` block 4 (same code
// each: the slot address stays ahead of the handler loads). Body unchanged.
// M3 lane 1 r215 (fast screen with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, all MATCH; control 59). The
// counted bit as a named bool inside `if (definition)` (`bool counted = bit; if (counted)`) 54 (976 B), with
// `actor != other` 53; the bool declared false right after the actor lookup and set under `if (definition)` 5 (980 B,
// the byte store into the dead index slot as retail), with `actor != other` 4 (the listed 4 form; both are flag forms,
// match-only); `actor != other` alone 58. Body unchanged.
// M3 lane GB r78 (22 compiled fast trials across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0 all
// MATCH; control 59 at 974/980 B, +0x40, al=13, mk=7; body unchanged): on the 4 form, `s_slot *slot =
// &actor->slots[slot_index]` (as `actor_behavior.cpp:251`) with `stop` / direct / `handler` / `handler`+`stop` all 297
// (996 B); `handler` + `t_slot_proc stop = handler->stop` without `slot` 4 (980 B, same code); `if (slot_index < 4) arg
// = &actor->slots[slot_index]` moves `lea` after `test` without triggering the 297 flip (`281`, 964 B, al=15, mk=6:
// `jge` vs `setge`); ternary `slot` ahead of `stop` 298 (996 B). On the handler-named form (`297`): ternary `slot`
// ahead of `handler`, `actor == other` `continue`, `memory_index` `continue`, `memory_index` `do-while`, `while (true)`
// + `break` on `prop_iterator` or `prop_walk`, flipped `unknown00a`, `while` slot loop, `const` handler + `slot_index++`,
// and in-condition `other`/`prop` declarations all 297; flipped `unknown007` 298 (with both `continue`s 298); `do-while`
// memory walk + `clump_index` + `unit_index` + direct `prop_node_get` 295; `do-while` `prop_walk` diagnostic flips the
// allocation (`204`, 982 B, `+0x139`, matching the entire head, slot loop with `lea` after `test`, and memory walk).
// M3 lane GD r18 (25 compiled fast trials across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0 all
// MATCH; control 59 at 974/980 B, fr 0x20, +0x40; 4 form rebuilt 4 at 980 B; handler-named form rebuilt 297 at 996 B,
// fr 0x24; body unchanged): on the 4 form, shifted byte-pointer call arg 4, `s_slot_owner_entry` cast arg 4 (same code
// each). On the handler-named form: dropping constant `4` from `slot_index <= 3` + `memory_index <= 3` + pointer-stepped
// `counts` loop 298 (`997 B`), from `memory_index <= 3` + `counts` only 298; prop-iterator bit-loop variants (early
// `return index`, `mask` local, `high_water`+`bitmap`, `word_index`+`mask`+`bits`, no `data` local, `iter_begin` +
// `while` bit loop) 297 each, `result == NONE` in bit-loop condition 323 (`1006 B`, fr 0x28), direct `for` scan 243
// (`948 B`); direct `while (prop_index != NONE)` prop walk (reused `node`, separate `after_node`, or combined with
// bit-loop locals) 289/289/289 (`996 B`, fr 0x24, al=115, mk=21); outer `ref_pool`/`view_pool` 343 (`1028 B`, fr 0x28);
// `prop_walk.index = NONE` 297; `joint_state`/`s_joint_invitation` body 297; in-place `function_1e1250` 297; dropping
// `memory` local 281 (`964 B`, fr 0x20, +0x3: folds walk pointer into `[edx+ebp+0x194]`, head still flipped); `memories`
// pointer ahead of memory loop 278 (`964 B`, fr 0x20, +0x3: same fold); `(1 << type) & 1` unit test 300 (`998 B`).
// M3 lane 13 r207 (fast screens with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B; with the handler named and `handler->stop` tested and called, 297 at 996 B). Allocator ledger of the
// handler-named form: the actor ranks 18 against the memory walk's stepped pointer 15; the held release-in-both-arms
// form changes only the view-release block, whose referenced values go from 1 to 4 (the second release's index and
// pool), so the actor loses 6 there (12) and the walk pointer is coloured first. On the handler-named form: a `slots` base
// pointer ahead of the loop for the type read and the argument 297 (folds); the argument as `actor->slots + slot_index`
// 297; the counted flag declared first, or right before the definition lookup, 297/297; the view index named from
// `prop_node_get(...)->view_index` with no node local 295; the node read through `prop_node_get` at the test and at the
// release 295; the node local for the test with `prop_node_get` at the release 295; the prop index named after the
// iterator step for the callback, lookup and release 297. Reading of the ledger (no source form found): one more value
// referenced in the walk's test or latch block, or a block boundary between the `current` store / 0x258600 call and the
// walk's set-up, would also put the walk pointer first. Body unchanged (59).
// M3 lane GB r83 (31 compiled fast trials across 3 batches with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0 all
// MATCH; control 59 at 974/980 B, +0x40; 4 form rebuilt 4 at 980 B; handler-named form rebuilt 297 at 996 B; body
// unchanged): on the 4 form, `actor->slots + slot_index` 4, inline `character_is_counted` helper replacing the counted
// flag 4 (emits retail's `mov byte ptr [esp+0x34], al; je`), inline slot-address accessors (ternary / `if`) 4/4, `if`
// testing table stop then copying to `stop` inside 4 (same code each); handler local with `stop` copy inside `if` 297.
// On the handler-named form: pointer-stepped memory walk (`s_slot_memory_entry *m = actor->memory; m < actor->memory +
// 4; ++m`) flips the allocator back to retail's entire prologue, slot loop (`lea` after `test ecx, ecx`), prop walk,
// prop scan, actor scan and tail (`273` at 996 B, frame 0x1c; only the walk itself differs from `(short)(m -
// actor->memory)` division); `view_index` (with `node`), `tracking`+`prop_index`, `unit`+`clump`+`view`, combined index
// locals, and `prop_node_get` test with `node` local inside view-release `if` 295 each; `unit_index`, `clump_index`,
// both, `joint_data`, `other_index`, `prop_actor`, `slot_type`+`handler`, `memory.type >= 0`, `view_pool`+`ref_pool`
// before `if`, `view_pool`+`view_index` inside `if`, `swarm`+`unk3f4`, combined `unit` `&&`, `while` memory loop,
// `owner_field` pointer inside prop-scan `if`, outer `joint_pool`, and `ref_pool` after callback 297 each; assigning
// `iterator.actor` 299 (998 B); `memory->type = NONE` 304 (998 B); dropping `owner` local with two `actor_get` calls 364
// (1046 B).
// M3 lane 2 r206 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, all MATCH; control 59; the 4 form
// rebuilt 4 at 980 B, the handler-named form 297). Reading of the 4 form's last rows: the slot address is formed once,
// ahead of the type read, in both builds; ours then loads the handler into EDX (the slot offset's register, free after
// the type read), and that write must wait for the `lea` that reads EDX, so the `lea` goes first; retail loads type,
// handler and stop all into ECX, so the `lea` drops below the test. On the 4 form: the type named in a `short` local
// 4; that with the handler named and `stop` read from it 4; the ternary argument named inside the `if (stop)` block 4;
// the type in a `long` local 4; the ternary as `slot_index >= 4 ? NULL : ...` 4 (the same code each). Body unchanged.
// M3 lane GC r23 (22 untried compiled fast trials across 2 batches on handler-named + `actor != other` + counted
// helper/flag with 0x1e1250, 0x1e22d0, 0x1e2150 and 0x1e23c0 MATCH each run; control 59 at 974/980 B, 4-form rebuilt
// 4 at 980 B, handler-named rebuilt 297 at 996 B; body unchanged): `if (actor->current >= 0) { short slot_index = 0;
// do { ... } while (++slot_index <= actor->current); }` drops `slot_index` from the entry block (9 -> 8 values) and
// flips the allocator back to retail's exact allocation (`270` at exact `980/980 B`, `+0x23`, `al=9, mk=9`: every
// instruction from `0x1e1a32` through `ret 8`, including retail's slot loop `lea` after `test ecx, ecx`, matches
// retail verbatim; same `270` with counted flag); declaring `slot_index = 0` ahead of `if (slot_index <=
// actor->current)` returns to `297`. Two-call `while` on `prop_walk` (`walk_entry = function_26be30(&prop_walk);
// while (walk_entry)`) also flips the allocation (`204` at `982 B`, `+0x139`, matching the entire head, slot loop and
// memory walk verbatim; same `204` with `view_index` or counted flag). Plain `while` slot loop (`297`), `slot_index <
// actor->current + 1` (`295`), `joint_index` / `joint_data` / `joint_pool` in memory body (`297` each), assign-`while`
// `prop_walk` (`297`), 2-call `while` `other` (`297`), `other_index`+`self_index` (`297`), `slot` inside `if
// (handler->stop)` (`297`), inline `actor_slot_stop` (`297`), `prop_walk` at top (`297`), `swarm_index` (`297`),
// `view_pool`+re-read `prop_node_get` (`295`), 2-call `while` `prop_iterator` (`405`, `1078 B`), and inline
// `actor_counts_release` (`456`, `797 B`, out of line). Body unchanged (59).
// M3 lane 8 r289 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, all MATCH; control 59). On main's
// body: the counted bit cast to bool in the `&&` (the TEST_FIELD_BIT spelling) 54 (976 B: the `+0x54` address row is
// fixed as well; left the slot loop's `lea`, the iterator compare and retail's byte store before the `je`), cast to
// byte 54, `(byte)(flags >> 3) & 1` 54, written `!= 0` 59 (same code); a static inline helper doing the lookup and
// returning the bool 58 (974 B), one returning the bit of the given definition 54. No direct form gives the byte store
// into the dead index home; it only comes with a bool live from the function's top (the flag form). The count block
// as a `__forceinline` helper taking the bit as a bool parameter: with `definition && bit` as the argument 58 (974 B),
// under `if (definition)` with the cast bit 54, the bit in a named bool passed by const reference 54 or by pointer
// 54 (the address is propagated away, no byte store). Body unchanged.
// M3 lane GD r30 (16 untried fast trials with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990,
// 0x26be00 and 0x26be30 MATCH every run; control 59 at 974/980 B, +0x40; 4-form rebuilt 4 at 980 B; handler-named H
// rebuilt 297 at 996 B; body unchanged): on H, `bool counted = false` placed after `actor->current = NONE`, after
// `function_258600`, or after the memory walk, 2-call `for` on the actor scan iterator (with `if` or `continue`), existing
// `data_find_index` (`data_array.h`) for the prop scan iterator, `s_slot_handler const &handler`, `slot_index >= 4` ternary,
// 1-call `for` on `prop_walk`, direct `prop_walk.next` init, `actor_index == *(long *)(prop + 0x1c)` (al 48), and
// typed `s_ai_object *unit` all 297 (996 B, fr 0x24); inline `character_is_counted` on H 289 (990 B, drops byte store).
// On the 4-form, inline `actor_slot_stop` helper with `t_slot_proc stop` 4 (980 B, same code), with `s_slot_handler *`
// 297, and taking `s_slot *` 297. Body unchanged (59).
// M3 lane GC r28 (20 untried compiled fast trials across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150,
// 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH each run; control 59 at 974/980 B, +0x40; body unchanged):
// on the handler-named form H, direct `data_next_absolute_index_inlined` loop with `prop_pool`/`abs_index` flips the
// allocator back to retail's exact `fr=0x20` layout (`196`, `964 B`, `+0x19a`, `al=54, mk=54`: all 111 prefix insns
// including slot loop `lea` after `test ecx, ecx`, and all 138 suffix insns from `0x1e1bdf` through `ret 8`, match
// retail byte-for-byte; using `prop_iterator.data`/`.index` returns to `298` at `fr=0x24`, confirming the flip comes
// from `prop_pool` reload inside the `while` loop); `&actor->memory[memory_index] < &actor->memory[4]` bound 265
// (`980 B`, `+0x3`, `fr=0x20`, drops countdown `4`); `actor->current >= slot_index` 298; shared `actor_view` from
// definition lookup through final `unknown009` 290 (`991 B`); inline `character_is_counted_local` with `result` local,
// `s_prop_node_view *node` before `prop_walk`, `view_pool` inside `if`, `view_index` inside `if`, inline
// `actor_prop_remove_local`, `other_index` inside `if`, `handler` before slot loop, outer `memory_index`,
// `prop_iterator_new_local`, `data_datum_iterator_next_inlined` (`data_iterator.h`), typed `s_slot_object_view *unit`,
// `do-while` `prop_iterator`, and direct `g_502418->data` array indexing all 297 (`996 B`, `fr=0x24`). On the 4-form,
// `(long)slot_index` in type lookup and byte-arith slot arg off `actor->slots` both 4 (`980 B`, same code). Body
// unchanged (59).
// M3 lane 5 r305 (fast screen with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59; the listed 4 form rebuilt 4 at 980 B, the handler-named form 297 at 996 B,
// lane 15 r195's held form MATCH in the fast image). Ranking re-read on the handler-named form and on the held form:
// the actor 18 against the walk pointer's 15, and 12 against 15 with the release in both arms. The entry block's nine
// values include the `value` parameter, so this round tried taking that parameter out of the count with reads through
// its own address (diagnostics, reverted at once; this prompt's two rules on such reads disagree, so nothing of the
// kind is kept). On the handler-named form: the 0x203ed0 argument read through a pointer-to-volatile 298; the counts
// test read that way 297; both 214 at retail's 980 B (first difference +0x10f, aligned 4: the allocation is retail's
// throughout, the walk pointer coloured ahead of the actor, and what is left is the argument itself, which the
// volatile byte read loads as `xor ecx, ecx; mov cl, [value]` where retail has a plain dword load, plus the two pad
// bytes after it); the argument read through a `bool const *` to the parameter 297, that with the counts test
// volatile 297 (the plain read through the address folds and the parameter stays counted). The actor index read
// through a pointer-to-volatile at the 0x258600 call 297, at the final release 292 (997 B). On the 4 form, both
// `value` reads volatile 218 (980 B). Reading: one value fewer in the entry block does put the walk pointer first, as
// the earlier ledgers said, but `value` cannot leave that count while its argument read stays a plain load. Body
// unchanged (59).
// M3 lane 15 r207 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59). On main's body: the definition's actor in a named pointer ahead of the
// 0x1e4990 call 59 (same code); the definition read from the cached actor 89 (962 B); the two count words through a
// `short *` to the record's +6 59 (same code); the counts loop as a `for` with `i < 3` 58; the bit cast to bool in the
// `&&` with `actor != other` 53 (976 B, the byte store still dropped). The matched creation side writes its bit through a
// reference to its own dead parameter; here the actor index is still read after the store, so that form does not
// apply. Body unchanged (59).
// M3 lane 4 r319 (fast screen with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH; control 59). On main's body: the iterator test as `if (other == actor) continue;` 59 (same
// code); the definition's character index in a named local ahead of the lookup 59 (same code); one actor lookup ahead
// of the definition, reused for the tail's flag 82 (968 B); the prop iterator's index set before its pool 59 (same
// code); the counts loop index as `short` 58. Body unchanged (59).
// M3 lane 6 r302 (fast screens with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at
// 980 B; the handler-named form 297 at 996 B). On the handler-named form: the counts loop as a `for` with `i < 3` 297;
// its index `short` 297; the prop node fetched ahead of the 0x1e2150 callback 325 (1012 B); the last block reading the
// actor through `actor_get` at each of its three uses 325 (1025 B); the prop walk's index bound by `long const &` for
// its three uses 297; the prop scan as a `for` re-measured 405 (1078 B). Body unchanged (59).
// M3 lane GD r44 (14 untried compiled fast trials + 2 rebuilt controls with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150,
// 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH each run; control 59 at 974/980 B, +0x40; 4-form 4 at
// 980 B; handler-named H 297 at 996 B; body unchanged): on H, `prop_ref_get`, C89 top declarations, shared `ref_pool`
// for prop lookup and release, `object_get` for the unit detach, early `byte counted = 0`, and `prop_iterator.datum_index`
// first with `actor->unknown01c` all tie 297 (996 B, fr=0x24); `(word)` low-16 casts at entry 321 (1012 B, emits `movzx`),
// at entry + memory walk 292 (998 B), at all lookups 292 (998 B). On the 4-form, byte-offset slot arg, shifted slot-type
// read, cast slot-array arg, and loop-local `handlers` table pointer all tie 4 (980 B, same code). On main, `actor !=
// other` + `TEST_FIELD_BIT` 53 (976 B, under bar). Body unchanged (59).
// M3 lane GC r43 (14 untried compiled fast trials with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250,
// 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at 974/980 B, +0x40; body unchanged). On
// main: exact `0x1e2150`/`0x1e23c0` `s_slot *slot = &actor->slots[slot_index]` with `&actor->slots[slot_index]` call
// arg 59 (same code). On the 4-form: that same `slot` + `&actor->slots[slot_index]` spelling, `s_slot_handler const
// &handler` + `stop`, inline `handler_get`, and `short type` + `(long)slot_index * 0x40` byte-offset arg all tie 4
// (980 B, +0x40, al 6, mk 2); `s_slot &slot` flips to 297 (996 B, fr 0x24). On handler-named H: extra named locals in
// the memory-walk `if` body (`mem_pool`/`mem_idx`/`mem_data`), `owner_field` before `if` in `prop_iterator`,
// `other_index` before `if (actor != other)`, and `prop_pool` into `prop_iterator.data` all tie 297 (996 B, fr 0x24);
// `view_pool` + fresh `prop_node_get` inside view-release `if` 295 (996 B); guarded `for` (`if (actor->current >= 0)
// for (...)`) flips to retail's exact fr 0x20 layout (`272`, 980/980 B, +0x23, al 11, mk 11, every insn from `0x1e1a32`
// through `ret 8` verbatim); `data_next_absolute_index_inlined` + `if (!prop) break` 189 (964 B, +0x19a, fr 0x20, mk
// 40); `actor_get` on the `+0x1c` swarm check alone flips to fr 0x20 (`173`, 996 B, +0x9, al 41, mk 12, confirming 1
// fewer `actor` use flips `walk_ptr` first, though retail reads `[ebp+0x1c]`). Body unchanged (59).
// Gemini GC r46: byte MATCH (final full check 12630) with the second prop walk written out by hand (the record
// index loop through data_next_absolute_index_inlined, the record address computed and tested against null
// before use), the slot handler read once into a pointer, the definition flag set in a bool first and
// `actor != other`. HELD by machine 3: the walk is a per-site copy of the iterator and its null test cannot
// fire; the body stays as it was.
// M3 lane 16 r252 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59 at 974/980 B, +0x40; the listed 4 form rebuilt 4 at 980 B; the handler-named
// form 297 at 996 B, and 297 as well with 0x1e1a00 listed alone, with 0xf0fd0, with 0x1fb360 or with both, so no reduced
// list reproduces that form's earlier match today). Ranking re-read block by block on the handler-named form. The
// entry block counts nine values: the index, the actor, the pool, the scaled offset, the actor index, the constants 0
// and 0xffff, and two with no reference of their own there, the `value` parameter and the constant 4 that the slot loop
// reads. The slot loop's call block counts seven, and the actor is live and unread there at weight 2. The block after
// the slot loop counts eight (-1, actor, actor index, 0, the walk's offset, its stepped pointer, 4, its countdown): the
// walk's three start values are counted with the `current` store and the 0x258600 call, and the walk's own preheader
// holds only its three invariants. The walk's test block counts two and its latch four. So two more values in the slot
// loop's call block, one more in the walk's test or latch block, or the walk's start values counted in its preheader
// would each put the walk pointer first. On the handler-named form, 297 each (996 B, the same code as that form): the
// NULL-or-slot argument through a file-local inline accessor taking the actor and the index; one `short` index declared
// at the top and used by both loops; the walk index unsigned; the walk's type read into a named short ahead of its
// test; a source-level stepped entry pointer beside the index with the walk's test through it. Body unchanged (59).
// M3 lane GA r119 (28 untried compiled fast trials + 2 repros across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at 974/980
// B, +0x40; 4-form rebuilt 4 at 980 B; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged): on the 4-form
// (6 trials), entry offset computed ahead of the pool read, `if (t_slot_proc stop = ...)`, pointer-arithmetic table
// lookup, `short const &slot_type`, and `(long)`/`(int)` casts on `.type` all tie 4 (980 B, +0x40, same code). On
// handler-named H (22 trials): three clean forms flip back to retail's `fr=0x20` layout: `&actor_get(actor_index)->
// slots[slot_index]` in the slot call 271 (980/980 B, +0x3, matching all 247 insns from 0x1e1a6f through `ret 8`
// verbatim, reloading `g_4f55f0` inside the call arg), `s_slot *arg = NULL; if (slot_index < 4) arg =
// &actor->slots[slot_index];` 280 (964 B, +0x31, putting `lea` after `test` and matching prologue plus 0x1e1a6f..ret 8
// but emitting `jge` instead of `setge`), and dropping the `memory` pointer local with typed joint structs 278 (964 B,
// +0x3, folding the walk pointer). Other H trials: `data_next_absolute_index_inlined` + `datum_get_absolute_inlined`
// 286 (982 B); `counted` set in `if/else` without pre-init 292 (992 B); `s_data_datum_iterator` manual set-current
// 298; inline `g_502424->data` on both memory stores 299 (1012 B); `actor_get(actor_index)->unknown054` in unit detach
// 310 (1010 B, fr=0x28); `actor_get(actor_index)->memory[memory_index].type = NONE` 364 (1046 B, fr=0x28, + inline
// `g_502424->data` 390 at 1070 B); entry offset first, a bounds bool + slot-arg local in the call block, typed joint struct
// with `joint_slot`, `prop_iterator.index` before `.data`, `s_clump_node` from `function_26be30` re-read after
// `function_1e2150`, scoped `s_actor_iterator` block, `s_object_position_view` + `*(long *)actor->unknown01c`,
// `4 > memory_index`, empty `if (view_index == NONE) {} else`, `while (function_1e46c0(&iterator))` comparing
// `iterator.actor`, `bool is_swarm = actor->unknown007`, and `while (byte *prop = ...)` with `datum_index = NONE` all
// tie 297 (996 B, fr=0x24). Body unchanged (59).
// M3 lane GA r121 (16 untried compiled fast trials across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150,
// 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at 974/980 B, +0x40;
// body unchanged): on the 4-form, `s_slot *slot = &actor->slots[slot_index]` inside `if (stop)` (alone, with `short
// slot_type`, or with direct `g_46eeb8[...]->stop`) immediately flips to handler-named H's 297 (996 B, fr=0x24). On
// handler-named H (13 trials): `joint_index` + `participant` locals in the memory walk + `prop_node_get` inside the
// view-release `if` 279 (980 B, fr=0x24); `prop_node_get` inside the view-release `if` combined with
// `owner_slot`/`other_actor`, `s_slot *slot` inside `if (handler->stop)`, `!unit[0xaa]` + `clump_index`, `def_actor` +
// `for (long i = 0; i < 3; ++i)`, or a file-local inline counted-flag helper all 295 (996 B, fr=0x24); `value` staged
// in `else` + `clump` in `if`, `memory_index != 4`, `prop_walk = { NONE, NONE }` + `prop_iterator` in `for`-init,
// `view_index` inside `if`, and `s_slot_memory_entry const &` in the memory test all tie 297 (996 B, fr=0x24); calling
// `record_pool_iterator_step(&prop_iterator)` 304 (932 B, fr=0x24) and `data_iterator_next_calling(&prop_iterator)` 324
// (916 B, fr=0x24), both kept out of line. Body unchanged (59).
// M3 lane 7 r289 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59 at 974/980 B, aligned 13; the listed 4 form rebuilt 4 at 980 B (aligned 6),
// the handler-named form 297 at 996 B, that form with the guarded do-while slot loop 270 at 980 B (aligned 9: only the
// entry rows, a constant compare and the index cleared after the guard with a jump over a pad, where retail clears
// ESI first, compares against SI and falls into an unpadded loop). Question: does that guard keep retail's entry when
// the index is cleared ahead of it? On the handler-named form, `short slot_index = 0;` ahead of
// `if (actor->current >= 0)` and the do-while 297 (996 B, the flipped allocation again: the index is back in the
// entry block's count). The memory walk's index as a `long`, on the handler-named form and on the 4 form, 494 each
// (1172 B: the walk is unrolled). On the 4 form, 4 each (the same code): the argument as
// `&actor->slots[0] + slot_index`, the stop pointer tested and called through the table at each use with no local,
// the argument's select written with the NULL arm first. Body unchanged (59).
// M3 lane 16 r254 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00,
// 0x26be30, 0x26ed40 and that helper's seven retail callers 0x1b6120, 0x1b7e40, 0x1ba090, 0x1bead0, 0x26ea10, 0x26edb0
// and 0x26ef70; control 59 at 974/980 B, the handler-named form with the false-then-set bit and `actor != other`
// rebuilt 297 at 996 B). New this round: the memory walk's release as a call to the existing 0x26ed40 with that helper
// defined `inline` in its own file (the earlier rounds could only call it, and it stayed a call). It expands here: 58
// (974 B, the same code as the hand-written release but for the `+0x54` address row, which takes retail's operand
// order `[edx + ecx + 0x54]`), so retail's release is an expanded callee and not statements written here. NOT kept:
// two matched users of the helper expand it as well where retail calls it (0x1bead0 166 at 246/148 B, 0x26ef70 192 at
// 338/238 B; 0x1b6120, 0x1b7e40, 0x26ea10 and 0x26edb0 stay MATCH, 0x1ba090 3 as before), and their sites are no
// colder than this one, so retail's expanded callee is not 0x26ed40 under a plain `inline` (BLOCKED-BY 0x26ed40
// stands as written above). With that expanded helper: the 4 form 4 (980 B, the slot address still ahead of the
// handler loads), the handler-named form 289 (990 B), the handler-named form with the flag and `actor != other` 297
// (996 B). On that last form without the helper: the whole memory walk in a file-local always-inline routine taking
// the index and the actor 297 (same code); that routine looking the actor up itself 297 (996 B, other code: the frame
// is retail's 0x20, but a second actor pointer is formed for the walk, the first is spilled across it and the
// countdown takes EBP); the walk's bound in a plain local (diagnostic for a block boundary ahead of the walk's
// set-up) 297 (same code: the bound folds before the blocks are counted). Body unchanged (59).
// M3 lane 12 r248 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59 at 974/980 B, aligned 9). The definition read as a `dword *` to its flags,
// tested `(*flags >> 3) & 1` 59 (same code); that pointer tested and the bit held in a bool named inside its block
// (`bool counted = ...; if (counted)`) 54 (976 B, aligned 6: retail's `shr eax, 3` row, still `test al, 1` with no
// byte store into the dead parameter home; a test held in a one-use bool); the stop call's slot argument named inside
// `if (stop)` 59 (same code); the slot loop's index as `long` 297 (958 B); the flags pointer with the named argument
// 59. Body unchanged.
// M3 lane 4 r325 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59; the listed 4 form rebuilt 4 at 980 B). A forced-ranking search on the 4
// form over fourteen scheduler and alias decisions in the slot loop's head region (the `lea` node's height and earliest
// slot, two call alias ids) leaves every one at 4: the `lea` ahead of the handler loads is fixed before scheduling. In
// the scratch-register order the handler takes EDX because the slot offset in EDX is already dead there; retail keeps
// that offset live to the late `lea`, so its handler falls back to ECX. Forms: the definition bit as `bool counted =
// definition ? (bit) != 0 : false;` with `actor != other` 52 (976 B; a test held in a named bool used once); as
// `definition != NULL && (bit) != 0` 57 (974 B); on the 4 form, the slot loop's increment as `slot_index++` 4, the
// argument as `actor->slots + slot_index : (s_slot *)NULL` 4, the stop as a const local tested `!= NULL` 4 (all the
// same code). Body unchanged (59).
// M3 lane AO r13 (fast with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, MATCH each run; control 59 at 974 B;
// the listed 4 form rebuilt, 4 at 980 B). The definition test as a conditional expression in the `if` (`definition ?
// bit : false`) 52 at 980 B (the bit is then formed with `shr`/`and` as in retail, but not stored to the dead home), with
// `actor != other` 51 (NOT kept: a conditional in place of `&&` picked by score, the gain reaching 8 only with the
// compare's operand order, and the byte store still missing); spelled `(... & 8) != 0` with `actor != other` 51, through
// a `dword const *` 51; the bit read as `*(byte *)definition & 8` with `actor != other` 57 (974 B); the conditional with
// the definition looked up through the cached actor 85 (965 B); the iterator test as `if (actor == other) continue;` 58
// (974 B). On the 4 form the slot argument guarded `slot_index >= 0 &&` 27 (980 B, positional only: a branch in place of
// retail's setge select, and a test the loop already implies; NOT kept). Body unchanged (59).
// M3 lane 2 r217 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59 at 974/980 B; the listed 4 form rebuilt 4 at 980 B; the handler-named form
// with the false-then-set bit and `actor != other` rebuilt 297 at 996 B). Ledger of that form re-read: the actor 18
// (+188 over thirteen blocks, -170 over 31) against the walk pointer's 15 (+40, -25). The walk's body (eleven values)
// and its preheader cost both of them the same, so only a block where one of the two is referenced, or where the
// walk pointer is dead, can move them apart, and each such block's count is fixed by retail's own rows but for
// values that leave no row. Question this round: do the by-value parameters of an expanded helper count as such
// values in the caller's block? On that form, 297 each (996 B, the same code): the walk's test through a file-local
// inline predicate taking the entry pointer; that predicate taking the actor and the index; the stop call through a
// file-local inline routine taking the handler, the actor index and the slot, called under the `handler->stop` test;
// the prop walk's body (the 0x1e2150 call, the node lookup and both releases) in a file-local inline routine taking
// the actor index and the prop index; the first actor lookup written out as the pool expression in place of the
// accessor. So they do not: an expanded helper's parameters fold before the blocks are counted. Rebuilt for
// reference on that form: the prop walk with two step calls 204 (982 B: the loop is bottom-tested where retail's
// jumps back to its head test); the prop scan by hand through data_next_absolute_index_inlined with the record
// tested for null 189 (964 B, first difference +0x19a; not the held form's exact spelling). Body unchanged (59).
// M3 lane AO r15 (fast with 0xf0fd0 and 0x1fb360, MATCH each run; control 59 at 974 B; the listed 4 form rebuilt, 4 at
// 980 B). Reading: retail's type load already folds the slot address into its operand, as ours does, so the `lea` is a
// separate value in both; the difference is which scratch register the handler gets (ours EDX once the offset is
// consumed, retail ECX with the offset still live), not a shared address temporary. On the 4 form: a slot pointer
// local set after the stop read and selected in the call 297 (996 B, the whole-allocation flip; the `lea` still
// comes first); the slot pointer set first with the type read through it 297; the selected argument computed into a
// local ahead of the stop read 298; the loop bound as `actor->current + 1` with `<` 295; the select as
// `slot_index <= 3` 6 (`cmp si, 3; setg`); the counted flag declared ahead of the definition lookup 4 and the actor
// pointer declared const 4 (same code). On main's body the slot pointer after the stop read 289 (990 B). Body
// unchanged (59).
// M3 lane 6 r312 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59 at 974/980 B, aligned 13; the listed 4 form rebuilt 4 at 980 B, aligned 6).
// Question: do the counts block or the memory walk's per-entry release, written as routines with the plain
// arguments they need, change the code? The counts block as a file-local `__forceinline` routine taking (actor index,
// value), called under main's `&&` test 59; the memory walk's release as a file-local `__forceinline` routine taking
// (actor index, entry index), called under the walk's type test 59; both together 59 (all 974 B, the same code as
// main's body); on the 4 form, the counts routine under the false-then-set flag 4, the release routine 4 (980 B, the
// same code). So neither routine boundary is a lever: both expand to the statements written here. Body unchanged (59).
// M3 lane 8 r305 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, MATCH each run; control 59 at
// 974/980 B). Tail forms: the group index (+0x7c) named for its test and call 59; the unit object index (+0x18) named
// for its test and lookup 59; the walked prop index named per iteration 59 (all the same code); the closing release
// reading the cached actor in place of a fresh lookup 276 (984 B); the memory entry's record index named for its two
// stores 108 (958 B). Body unchanged (59).
// M3 lane 6 r314 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B). Reading of the slot loop's head
// (instruction order before and after scheduling): ours generates the address `lea` first and the type load reads
// through it, so the offset in EDX dies at the `lea`, the handler takes EDX, and the handler load can then not move
// above the `lea` (it overwrites the register the `lea` reads); retail's handler reuses ECX, which leaves the `lea` free
// to fall after the test. On the 4 form: the stop pointer declared ahead of the loop 4; the handler as a const
// pointer local with its stop tested and called 297 (996 B); the slot index declared ahead of the loop 4; the slot
// pointer named first and the type read through it (0x1a80e0's spelling) 297 (996 B); the call written twice, the
// slot in one arm and NULL in the other, 282 (964 B). A forced-ranking search over the head's scheduling decisions
// ended on a link hang. Body unchanged (59).
// M3 lane 2 r225 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, all MATCH each run; control 59).
// Reading: the counted-bit byte is stored into the dead actor-index home; the counts block is a separate routine
// taking (actor index, value) that retail expands here. The listed 4 form rebuilt: 4 at 980 B (match-only forms, only the slot
// loop's `lea` left). Ranking searches on it over the slot loop's 12 scheduling decisions and 12 register picks found
// nothing below 4 (the `lea` order is a register dependency, not a priority). On the 4 form: the increment as
// `slot_index++` 4; the loop written with the sibling functions' names 4; the slot loop as a `while` with the
// increment at the end 4; `if (stop != NULL)` 4 (all four the same code). Body unchanged (59).
// M3 lane 11 r238 (H2M_FAST with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and
// 0x26be30, all MATCH each run; control 59 at 974/980 B). Listing as before: the slot loop's `lea` ahead of the handler
// loads, the iterator compare's operand order, retail's stored definition bit (and the `+0x54` address row). Forms on
// main's body: the counts record through the state type 0x295970 uses for the same global (`--counts->field06`,
// `counts->indices[i]`, `counts->counts[i]`) 59 (same code); the slot loop's bound read once into a short before the
// loop 298 (958 B); the slot loop as a do-while guarded by `actor->current >= 0` 274 (974 B); the iterator's actor
// declared in the `while` condition 59 (same code); the counts loop as `for (long i = 0; i < 3; i++)` 58 (974 B).
// Body unchanged (59).
// M3 lane GC r59 (12 untried compiled fast trials + 2 repros with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0,
// 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH throughout, 0 caveats; control 59 at 974/980 B, +0x40; 4-form 4 at
// 980 B; handler-named H 297 at 996 B, fr=0x24; body unchanged): on H, a participant pointer local in the memory walk
// 264 (980 B, fr=0x24) and a short participant index local 281 (980 B, fr=0x24); a unit-type local inside the unit-detach
// block, combined `&&` unit test with fresh lookup, a 3-argument file-local prop-release helper taking `(NONE, NONE,
// index)`, `other_index` inside `if (actor != other)`, direct `g_4e0300` header lookup in unit detach, combined inner-if
// locals, `if (actor->current != NONE)` around a slot `do...while`, and a `stop` local inside `if (h->stop != NULL)` all
// tie 297 (996 B, fr=0x24). On the 4-form, pointer-arithmetic table indexing ties 4 (980 B). On main's body, `(bool)`
// shift bit test with `for (long i = 0; i < 3; i++)` 54 (976 B, under bar). Body unchanged (59).
// M3 lane GC r62 (22 untried compiled fast trials + 2 repros across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at 974/980
// B, +0x40; 4-form rebuilt 4 at 980 B; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged): on the 4-form
// (5), byte-offset shift call arg, direct table lookup with byte-offset shift arg, raw type + stop offset lookup, a
// file-local inline stop-callback getter called twice, and a file-local inline slot-argument selector all tie 4 (980 B,
// `lea` still ahead of `test`). On handler-named H (17): initializing `byte *result = 0;` at declaration inside a
// file-local inline copy of `data_iterator_next_inlined` (tested alone, with `__forceinline`, with `data_find_index`,
// with `data_datum_index`, with a salt re-read, and with `index == NONE` first) flips the entire function back to
// retail's `fr=0x20` layout and places `lea` after `test ecx, ecx` (`196`, 964/980 B, +0x19a, al=54, mk=42: all 111
// prefix insns through `0x1e1b99` and all 138 suffix insns from `0x1e1bdf` through `ret 8` match retail byte-for-byte,
// because `result = 0;` stops jump-threading of `data_next_absolute_index_inlined`'s `NONE` exits and adds a live
// value in the weight-4 inner bit loop, dropping `actor` below `15` while spilling `g_50241c` inside the scan);
// `participant` pointer local + `value ? true : false` 267 (980 B, fr=0x24); a file-local inline prop-walk next helper
// 299 (996 B, fr=0x28); `stop`+`slot` locals inside `if (handler->stop)`, a 3-argument file-local prop-release helper
// with folded unlink checks, inline actor-iterator init, inline unit detach with `s_object_position_view`,
// `data_datum_index` without `result = 0;`, early-return iterator step (`!= NONE` or `== NONE` first), and dropping
// the `data` local inside the iterator step all tie 297 (996 B, fr=0x24). Body unchanged (59).
// M3 lane GB r127 (30 compiled untried fast trials + 2 repros across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at
// 974/980 B, +0x40; 4-form rebuilt 4 at 980 B; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged): on the
// 4-form (3 trials), file-local force-inline slot-stop helper taking the slots array and `slot_index = slot_index + 1`
// both tie 4 (980 B, same code), while `unsigned short slot_index` scores 259 (964 B, fr=0x20, emits `movzx`/`sbb`).
// On handler-named H (27 trials): `unsigned short slot_index` and `(unsigned short)slot_index < 4` alone each score
// 100 (980/980 B, 283/283 insns, fr=0x24, masked 16/15: dropping `xor edx, edx` keeps `actor_index` in `EDI` and puts
// `lea` after `test`, though emitting `sbb` and still spilling the walk pointer); `long` byte-offset memory walk 283
// (964 B, fr=0x1c, folds walk pointer); file-local force-inline slot-argument helper taking a `long` index 293 (996 B,
// 287/283 insns); flipped `!actor->unknown007` with `else if` 298 (996 B); two-call `for` on `prop_iterator` 405
// (1078 B, fr=0x20); `s_data_datum_iterator` passed to `data_iterator_next_inlined` (directly or with `prop` copy,
// alone or combined with `void *other` and `actor_query_object`), `short` byte-offset memory walk (`for` or `do-while`),
// `(long)` memory-type cast, empty-`if`/`else` on `actor == other`, `prop_iterator` and `!handler->stop`, pointer-arith
// and `(long)`-index handler lookup, `data`/`index`/`datum_index` init order, `void *other`, explicit `!= 0` on
// `unknown00a`/`unknown007`/`unknown009`, existing `actor_query_object` in unit detach, one-call `for` and in-condition
// `prop`/`other` declarations, `s_slot_memory_entry &` reference in memory body, and file-local force-inline prop-release
// helper taking one or two pool pointers all tie 297 (996 B, fr=0x24). Body unchanged at 59.
// M3 lane GD r68 (17 compiled untried fast trials + 2 repros across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at
// 974/980 B, +0x40; 4-form rebuilt 4 at 980 B; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged): on
// main, a 1-bit bitfield struct view with `TEST_FIELD_BIT` on bit 3 scores 54 (`976 B, 283/283 insns`, -5 under bar,
// emits `shr`/`test` without the dead-slot byte store). On the 4-form, `s_slot_handler const &handler` with a `stop`
// local ties 4 (`980 B`, same code). On handler-named H (15 trials): outer `node` assigned from `function_26be30`,
// 3-use `prop_index` and 2-use `g_502418` pool locals in the prop walk, 2-use `owner_ref` pointer in the prop scan,
// `unsigned short memory_index`, `s_slot *slots` for both slot accesses, `s_slot_handler const &handler`, combined
// walk/scan locals with a `for` counts loop, peeled `function_1e46c0` actor walk, a file-local step using existing
// `data_find_index` (without `result = 0`), `slot_index <= 3`, `(long)slot_index < 4`, and `memory_index <= 3` all
// tie 297 (`996 B, fr=0x24`); dropping `owner` in the memory loop (`memory->type = NONE`) 304 (`998 B, fr=0x28`);
// direct `data_next_absolute_index_inlined` scan loop 400 (`1060 B, fr=0x28`). Body unchanged at 59.
// M3 lane GD r70 (16 compiled untried fast trials + 2 repros with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0,
// 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at 974/980 B, +0x40; 4-form
// rebuilt 4 at 980 B; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged): on the 4-form (3), a `handlers`
// table pointer with direct `handlers[...]->stop` (no `stop` local), `g_46eeb8[...][0].stop` directly, and
// `((long)slot_index << 6)` byte-offset type and call arg all tie 4 (`980 B, +0x40`, same code). On handler-named H
// (13): `value != false` at `0x203ed0` 298 (`996 B, fr=0x24`); a file-local iterator step with `byte *result = 0;` and
// no `result = 0;` in `else` flips back to retail's `fr=0x20` layout and places `lea` after `test ecx, ecx` (`196`,
// `964/980 B, +0x19a`, matching all 111 prefix and 138 suffix insns while reloading `g_50241c` inside the scan);
// file-local iterator steps using `bit_vector_test`, early-return `index < 0` or found index, `iterator->index` before
// `result` with a `salt` local, `while`-loop bit scan, or a file-local iterator init helper, plus a typed prop-owner
// struct, inlined `g_4f55d0->active` init, `object_get` typed `unit->type == 0`, `s_slot_header` cast, and `for`-loop
// prop scan all tie 297 (`996 B, fr=0x24`). Body unchanged at 59.
// M3 lane GC r69 (14 compiled untried single-file fast trials with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0,
// 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 all MATCH every run, 0 caveats; control 59 at 974/980 B, +0x40; body
// unchanged): on the 4-form, mismatched `((short *)((byte *)actor + 0x90))[slot_index * 32]` slot-type addressing
// ties 4 (`980 B, +0x40`, same code), while an indirect handler-table pointer `s_slot_handler **entry` flips to 296
// (`996 B, fr=0x24`). On handler-named H (12 trials): combining a participant pointer local in the memory walk with
// `prop_node_get` inside the view-release `if` scores 263 (`980 B, fr=0x24`, keeping `actor_index` in `EDI` across
// the slot loop); declaring `bool counted = false` at function top, existing `element_502424_get` in the memory walk,
// a `short` `do...while` memory walk, naming the squad/firing/unit locals, a typed counts struct, early `continue`
// guards in the slot, memory, prop-scan, or all four loops, a file-local forced-inline counts-release helper, and
// existing `s_clump_node` in the prop walk all tie 297 (`996 B, fr=0x24`). Body unchanged at 59.
// M3 lane 8 r315 (fast screen with 0xf0fd0 and 0x1fb360, MATCH each run; control 59; the listed 4 form rebuilt, 4 at 980 B;
// the handler-named form rebuilt, 297 at 996 B). On the handler-named form: the actor iterator's result declared in the
// `while` condition 297; the memory walk's type test as `if (... == NONE) continue;` 297; the prop-walk and actor
// iterators declared at the top beside the actor 297; the prop scan's owner test with the actor index first 297. On the
// 4 form: that owner test 5. None moves the actor below the memory walk's stepped pointer. Body unchanged (59).
// M3 lane GB r136 (26 untried compiled fast trials + 3 controls across 2 batches with 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 checked every run, 0 caveats; control 59 at 974/980 B,
// +0x40; 4-form rebuilt 4 at 980/980 B, +0x40; handler-named H rebuilt 297 at 996/980 B, fr=0x24; body unchanged): on
// the 4-form (6 trials), reassociated byte-offset slot call arg or type load, `!(slot_index > actor->current)`, `slots`
// local inside `if (stop)`, and shifted byte-offset arg local inside `if (stop)` all tie 4 (980 B, +0x40, same code);
// `slots` local before the slot loop used only for the call arg flips to 264 (980 B, fr=0x24, +0x2). On handler-named
// H (20 trials): ignoring `data_iterator_next_inlined`'s return pointer and re-deriving `prop` via `g_50241c->data +
// (prop_iterator.index & 0xffff) * 0xc4` (180 at 1006 B, +0x19a, mk=25), via `g_50241c->data +
// prop_iterator.data->size * prop_iterator.index` (166 at 998 B, +0x19a, mk=19), or via `datum_get_absolute_inlined`
// (322 at 1022 B, +0x30) each flip the entire function back to retail's `fr=0x20` layout (180 and 166 matching all 111
// prefix insns including slot `lea` after `test ecx, ecx`, and all 138 suffix insns verbatim, while adding scan-loop
// address arithmetic); `g_50241c->data + g_50241c->size * prop_iterator.index` (in `prop`, directly at both uses, or in
// the clear only) 319 each (1012 B, fr=0x24); copying `g_470fa0` into a local 299 (996 B, fr=0x24); `4 > slot_index`,
// `!(slot_index >= 4)`, `(slot_index - 4) < 0`, shifted byte-offset slot arg or type load, `!(slot_index >
// actor->current)`, `!(memory_index >= 4)`, a file-local inline iterator step taking a reference parameter, a local bool
// for `actor->unknown00a[0]` or `function_x66da2b`'s second argument, `prop_iterator.data->data +
// prop_iterator.data->size * prop_iterator.index`, `slots` local inside `if (handler->stop)`, and raw offset memory
// clear all tie 297 (996 B, fr=0x24). Body unchanged at 59.
// M3 lane GC r74 (18 untried compiled fast trials + 2 controls with all 9 matched peers 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats; control 59 at 974/980 B,
// +0x40; 4-form rebuilt 4 at 980 B, fr=0x20; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged): on the
// 4-form (6 trials), `s_slot (&slots)[4]` array reference and `if ((stop = ...) != NULL)` assignment tie 4 (`980 B,
// fr=0x20, +0x40`); testing `g_46eeb8[actor->slots[slot_index].type]->stop` then naming `handler` inside `if` 22
// (`980 B, fr=0x20, +0x31`, `call dword ptr [ecx+0x1c]`, `lea` still ahead of `test`); `t_slot_proc const *` and
// `t_slot_proc const &` to the `stop` field flip to 299 (`996 B, fr=0x24`, materializing `add eax, 0x1c`); naming
// `short type` then `handler` inside `if` 300 (`996 B, fr=0x24`). On handler-named H (12 trials): testing
// `handler->stop` while calling `g_46eeb8[actor->slots[slot_index].type]->stop(...)` snaps back to the 4-form (`4` at
// `980 B, fr=0x20, +0x40`, proving the second slot-type read makes CSE hoist the slot `lea` before the handler loads);
// combining `clump_index`, `unit_index`, `other_index` and `view_index` 295 (`996 B, fr=0x24`); `t_slot_proc const *`
// to `handler->stop` 299 (`996 B, fr=0x24`); combining all five actor-field locals (`unknown00a`, `unknown07c`,
// `+0x3f4`, `+0x1c`, `unknown018`), `short type` with direct table lookup plus `clump_index`/`unit_index`,
// `if ((handler = ...)->stop)`, a file-local inline `s_data_datum_iterator` step using
// `data_next_absolute_index_inlined` (with or without a `prop` local), a typed 12-byte participant array inside the
// `0xbc`-byte joint entry, `s_slot (&slots)[4]` with `s_actor_view &owner`, `long const &` to `prop_walk.index` with
// `clump_index`/`unit_index`, and copying `value` into a bool local for both uses all tie 297 (`996 B, fr=0x24`). Body
// unchanged at 59.
// M3 lane GA r138 (36 untried compiled fast trials + 2 repros across 3 batches with all 9 matched peers 0xf0fd0,
// 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats;
// control 59 at 974/980 B, +0x40; 4-form rebuilt 4 at 980 B, fr=0x20; handler-named H rebuilt 297 at 996 B, fr=0x24;
// body unchanged): on H, initializing `prop_iterator.index = NONE` right ahead of `prop_walk` (alone, with
// `s_data_datum_iterator` + `data_datum_iterator_next_inlined`, or with `prop_iterator.data = g_50241c` ahead of
// `actor->first_prop_index = NONE`) flips the entire function back to retail's `fr=0x20` layout and places `lea` after
// `test ecx, ecx`, scoring 137 each (`990/980 B, +0x142, 284/284 insns, al=9, mk=9`: all 84 prefix insns and every
// insn outside `prop_iterator.index`'s stack spill match retail verbatim); initializing `prop_iterator.data = g_50241c`
// alone before `prop_walk` flips to 204 (`980/980 B, +0x131, fr=0x20, al=23, mk=12`), and both together to 223 (`996 B,
// +0x132, fr=0x20, al=20, mk=12`), while moving `prop_iterator.index = NONE` earlier ahead of `unknown07c`,
// `unknown00a`, or at function top keeps `prop_iterator.index` live across `actor`-using blocks and reverts to
// `fr=0x24` (`309`/`309`/`321`). Direct `data_next_absolute_index_inlined` with two index locals and no null check
// scores 298 (`996 B, fr=0x24`); `do...while (--remaining)` memory countdown 296 (`996 B, fr=0x24`); initializing
// `prop_iterator` or `s_data_datum_iterator` right ahead of `actor->first_prop_index = NONE`, declaring `prop_iterator`
// or all three iterators (either order) at top, `bool counted = false` ahead of `prop_walk`/`prop_iterator`/actor
// iterator, combined live-unused inner-block locals across all seven blocks, existing `props.h` types (`s_prop_datum`/
// `prop_ref_get`, `s_type_76cf92`, `element_502424_get`), `s_slot_target_list` owner/memory references, `handlers`
// ahead of `actor`, inline `function_x66da2b` pointer, `unit_index` + `actor_query_object` + `actor->unknown01c`,
// bitfield `counted` local, `iterator` declared ahead of `prop_iterator`, `for`-init `function_26be00` or
// `function_x66da2b`, `actor_pool` local for the memory walk, `for (;;)` slot loop with `break`, `while (true)` actor
// scan, and four file-local inline iterator-step diagnostics (separate loop index, reversed `datum_index`/`index`
// stores, `bitmap`/`high_water_index` locals, or early return) all stay 297 (`996 B, fr=0x24`). On main, a bitfield
// struct with `bool counted` inside `if (definition)` scores 54 (`976 B`, -5 under bar, no byte store). Body unchanged
// at 59.
// M3 lane GA r140 (23 untried compiled fast trials + 2 repros across 2 batches with all 9 matched peers 0xf0fd0,
// 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run; control 59 at
// 974/980 B, +0x40; 4-form rebuilt 4 at 980 B, +0x40; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged):
// on the 4-form (4 trials), `0x1e22d0`/`0x1e23c0`'s sibling `s_slot *slot` local with `&actor->slots[slot_index]` in
// the call, `for` slot loop with body increment, `for` counts loop, and `s_slot_owner_entry` type cast all tie 4
// (`980 B, +0x40`, same code). On handler-named H (19 trials): replacing `function_26be00`/`function_26be30` with a
// direct `prop_index`/`next_prop` walk (`while` / `for` 289 at `996 B, al=29, mk=21`; with `view_index` local 269 at
// `980 B, al=32`; from cached `actor->first_prop_index` 270 at `980 B`) drops `actor` below `walk_ptr`, placing `lea`
// after `test ecx, ecx` and matching the entire prologue, slot loop, memory walk, and `0x203fb0`/`0x2694d0` blocks
// verbatim while spilling `actor` across the manual walk (`fr=0x24`); `prop_index` + `view_index` without `node`
// scores 295 (`996 B`); `if (actor->unknown007 && ...)` with `else if (!actor->unknown007)` 299; `(1 << unit[0xaa]) &
// 1` 300 (`998 B`); outer `ref_pool = g_502418` ahead of `prop_walk` 316 (`1012 B`); sibling `s_slot *slot` local,
// NULL-first slot select, `actor->slots + slot_index`, body-increment `for` on slot and memory loops, Yoda `(short)NONE
// !=`, outer `node` local, braced `prop_iterator` aggregate init, `char_index` read ahead of `ai_object_get`,
// `s_slot_owner_entry`/`s_joint_invitation` in the memory walk, and a bitfield struct view for `counted` all tie 297
// (`996 B, fr=0x24`). Body unchanged at 59.
// M3 lane GA r142 (19 untried compiled fast trials + 3 repros/overlaps with all 9 matched peers 0xf0fd0, 0x1fb360,
// 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats; control 59 at
// 974/980 B, +0x40; 4-form rebuilt 4 at 980 B, +0x40; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged):
// on handler-named H, dropping `node` to call `prop_node_get(prop_walk.index)->view_index` directly at both uses
// (alone or with `views = g_502414` inside `if`) scores 295 (`996 B, fr=0x24`); `while (remaining-- > 0)` memory
// countdown with separate `memory_index` 296 (`996 B, fr=0x24`); file-local plain-`inline` iterator step with inner
// bit-mask or word-shift locals (alone or combined with memory/prop/unit locals) outlines at 304 (`932 B, fr=0x24`);
// `short memory_type`, `memory_index != 4`, stepped `mem` pointer in the memory walk (comma or body step),
// `ref_idx`/`refs`/`ref_data` and `abs_idx`/`byte_off` prop-walk locals, file-local inline iterator step naming
// `next_idx`/`stride`/`base`, `prop_pool = g_50241c`, `owner_idx` in prop scan, `objs = g_4e0300` in unit detach, late
// `actor` alias `a`, `aidx` local, and `actors = g_4f55f0` in release all tie 297 (`996 B, fr=0x24`). Body unchanged
// at 59.
// M3 lane GD r86 (14 untried compiled fast trials + 2 repros with all 9 matched peers 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats; control 59 at 974/980 B,
// +0x40; 4-form rebuilt 4 at 980/980 B, +0x40, fr=0x20; handler-named H rebuilt 297 at 996/980 B, +0x2, fr=0x24; body
// unchanged): on handler-named H, dropping one `actor` reference via `actor_get(actor_index)` on `unknown00a[0]`
// (`219`, `980/980 B, +0xfe, fr=0x20, ins=284/283, al=11`), `unknown07c` (`210`, `980/980 B, +0x11b, fr=0x20,
// ins=285/283, al=10`), or `first_prop_index` (`173`, `980/980 B, +0x19a, fr=0x20, ins=284/283, al=7`, matching all
// 111 prefix insns including slot-loop `lea` after `test ecx, ecx` verbatim) each lowers `actor` below the memory-walk
// pointer and recovers retail's `fr=0x20` layout (though retail reads all three through `ebp`); `long participant` in
// the memory walk `281` (`980/980 B, fr=0x24`); pointer-bounded `m != actor->memory + 4` memory walk `273` (`996/980 B,
// fr=0x1c`); `mem_pool` before the memory loop, `while` memory loop, `slot_arg` inside `if (handler->stop)`, raw
// byte-offset call arg, `s_actor_view &owner`, `for (short i = 0; i < 3; ++i)` counts loop, and `char_index` ahead of
// `function_1e4990` all tie `297` (`996/980 B, fr=0x24`). On the 4-form, loop-local `table = g_46eeb8` and `long type`
// both tie `4` (`980/980 B, +0x40, fr=0x20`). Body unchanged at 59.
// M3 lane GD r89 (18 untried compiled fast trials + 2 repros across 2 batches with all 9 matched peers 0xf0fd0,
// 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats;
// control 59 at 974/980 B, +0x40; 4-form rebuilt 4 at 980 B, fr=0x20; handler-named H rebuilt 297 at 996 B, fr=0x24;
// body unchanged): on the 4-form (5 trials), direct table lookup without a `stop` local plus a ternary slot-arg local
// inside `if` and `stop` local plus the ternary slot-arg local inside `if (stop)` both tie 4 (`980 B, fr=0x20`);
// guarded `do...while` slot loop 269 (`980 B, fr=0x20, +0x23`); a file-local inline stop-dispatch helper taking
// `s_slot_handler *` and an inline stop-dispatch member method on a derived `s_slot_handler` view both snap to H-form's
// 297 (`996 B, fr=0x24`). On handler-named H (13 trials): existing `data_datum_iterator_next_inlined` (using
// `prop_iterator.datum` directly or through a `prop` local), `data_iterator_next_inlined` with `prop_iterator.data =
// g_50241c` inside the `while` condition, a file-local two-argument pool-iterator step in 0x1fb760's shape taking
// `g_50241c` or `prop_iterator.data`, an indexed `s_slot_memory_entry *` in the memory loop (with `!= NONE` or early
// `continue`), `actor != iterator.actor` without `other`, reading `g_502424->data` ahead of `actor_get` in the memory
// loop, typed `s_clump_prop`/`s_ai_object` pointers, and inlining 0x1e1250's body all tie 297 (`996 B, fr=0x24`);
// existing `data_datum_iterator_next_called` 324 (`916 B, fr=0x24`); catching `function_26be30`'s return with direct
// `prop_node_get` at both uses 295 (`996 B, fr=0x24`). Body unchanged at 59.
// M3 lane GD r91 (28 untried compiled fast trials + 1 H repro across 2 batches with all 9 matched peers 0xf0fd0,
// 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats;
// control 59 at 974/980 B, +0x40; handler-named H rebuilt 297 at 996 B, fr=0x24; body unchanged): on main, existing
// `bit_vector_test` on definition bit 3 scores 54 (`976 B, al=112, mk=41`, -5 under keep bar), and existing
// `s_object_position_view` for `unit->type == 0` ties 59. On handler-named H (26 trials): wrapping the slot loop in
// `if (actor->current >= 0)` (`272`, `980 B, +0x23, fr=0x20`; diagnostic guarded `do...while` `270`, `980 B`) or using
// `(word)actor_index` in a file-local actor lookup (`230`, `980 B, +0x14, fr=0x20`) stops `offset` from stealing `EBX`
// and shrink-wrapping `EDI` past the slot loop, matching all 265 instructions from the slot loop body (`test ecx, ecx;
// lea eax, [edx+ebp+0x90]; je`) through the epilogue verbatim including unmodified `data_iterator_next_inlined`;
// `handler` + `stop` local snaps back to the 4-form (`4` at `980 B, +0x40, fr=0x20`); a file-local iterator step
// reading `iterator->data` directly without a `data` local ties 297 (`fr=0x24`, with early return 297, with
// `s_data_datum_iterator` 298), while initializing `byte *result = 0;` at its top hits 196 (`964 B, +0x19a, fr=0x20`);
// dropping the `memory` pointer local 281 (`964 B, fr=0x20`); `long do...while` memory loop 236 (`964 B, fr=0x1c`);
// `long slot_index` 294 (`964 B, fr=0x20`); `if/else` stop call 282 (`964 B, fr=0x20`); `if (actor->current != NONE)`
// 322 (`1012 B`); `slot_index < actor->current + 1` 295; `actor->current >= slot_index` and swapped `!actor->unknown007`
// 298 each; file-local `static inline` memory release, `for`-init `prop_iterator`, scoped iterator blocks, `while` slot
// loop, `slot_index++`, `slot_index` declared before `for`, `slot_index >= 4 ? NULL : ...`, direct `g_5047f4`,
// `bit_vector_test`, and `s_object_position_view` all tie 297 (`996 B, fr=0x24`). Body unchanged at 59.
// M3 lane 2 r232 (fast screen with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, MATCH each run; control 59;
// the 4 form rebuilt 4 at 980 B). On the 4 form the actor totals 14 (+184 where referenced, -170 live and unused over
// 31 blocks; the -1 blocks are the 0x203fb0 call, the prop walk's entry, the prop scan's entry and the actor scan's
// exit) against the memory walk pointer's 15. Forms on the 4 form: the prop scan's iterator index set before its data
// 4 (same code); `first_prop_index = NONE` stored after the prop scan, ahead of the actor scan, 191 (964 B); the actor
// scan as `if (actor == other) continue;` 4 (same code); the leader index at +0x7c named for its test and the
// 0x2694d0 call 4 (same code); the node's view index read through `prop_node_get` at both uses 295 (996 B). Body
// unchanged at 59.
// M3 lane GC r92 (14 untried compiled single-file fast trials + 2 repros with all 9 matched peers 0xf0fd0, 0x1fb360,
// 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats on 0x1e1a00;
// control 59 at 974/980 B, +0x40; 4-form rebuilt 4 at 980/980 B, +0x40, fr=0x20; handler-named H rebuilt 297 at
// 996/980 B, +0x2, fr=0x24; body unchanged): on handler-named H (12 trials), mixing `memory` and `owner->memory`
// across `unknown4` and the participant index folds the stepped walk pointer into `[edx+ebp+0x194]` at 281/278
// (`964 B, +0x3, fr=0x20`); guarded `while` slot loop under `if (actor->current >= 0)` hits 272 (`980/980 B, +0x23,
// fr=0x20, mk=11`, matching all instructions after the slot head); nested `bool counted` inside `if (definition != NULL)`
// 292 (`992 B, fr=0x24`); a typed actor/unit view struct, file-local `__forceinline` prop-release and prop-walk helpers
// taking `(node, prop_index)` or `(actor_index, &prop_walk)`, `s_actor_view &actor` reference for the whole body,
// nesting `function_1e1250` under `actor->unknown018 != NONE`, a scoped `while` memory loop, guarding the whole actor
// scan under `g_4f55d0->active`, and inlining `prop_walk.next = actor_get(actor_index)->first_prop_index` all tie 297
// (`996 B, fr=0x24`). On the 4-form, an outer `g_46eeb8` table pointer ahead of the slot loop ties 4 (`980 B, +0x40`).
// On main, a typed actor/unit view + bitfield `TEST_FIELD_BIT` + `for` counts loop scores 54 (`976 B`, -5 under keep
// bar). Body unchanged at 59.
// With actor first in the comparison and a stored definition bit, releasing the node in the loop step
// scores 4 (held as a patch, NOT kept: comparison order and flag, slot address still early). With the
// handler named, the step after an optional view release or a continue scores 297 each. Starting the slot
// or memory index at NONE 297 each. Taking the next ordinal at entry 239, consuming it in the type read
// 257 (both pointers step too early), byte extent 264, postincrement against the last ordinal 271,
// occupancy predicate 297. Clearing the head from the exhausted iterator or with the scan index 297 each,
// actor_prop_view_get for both prop fields 275. Unit handle before the kind test 22 at 980 bytes (held as
// a patch, NOT kept: early read, flag and comparison order), link before kind or character before unit 297.
// Searching for owned props through the record or datum iterator 271 each, filtering out self in the actor
// search 308. Selecting the link by kind 115 (extra load at +0x25c), sharing the link test 172, separating
// unit cleanup 297, naming both unit inputs 297, character after lookup 297. Selecting link presence,
// the applicable unit or both status and unit 310/80/310. Common presence guard 296, selecting
// the link field 297, selecting the unit in the other arm before a separate update 297. The 80 compares
// the field directly but moves the branch to the tail. Unit first in the conditional 80, guarded unit read
// 80, leader only 297, selecting the unit before grouped cleanup 297, separate links 115.
// M3 lane GD r95 (23 untried compiled single-file fast trials + 2 controls across 2 batches with all 9 matched peers
// 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats
// on 0x1e1a00; control 59 at 974/980 B, +0x40; 4-form rebuilt 4 at 980/980 B, +0x40, fr=0x20; handler-named H rebuilt
// 297 at 996/980 B, +0x2, fr=0x24; body unchanged): on handler-named H, a file-local inline prop-release helper with an
// extra `prop_index != NONE` guard drops `actor` below `walk_ptr` and recovers retail's exact `0x20` frame and every
// instruction verbatim except the two guard instructions (`189` at `980/980 B, +0x146`); a `while`-condition bit search
// followed by an explicit `index < high_water_index` check in the prop iterator also flips the allocation back to
// retail's `0x20` frame (`178` at `958/980 B, +0x1b2`, matching head, slot loop `lea` after `test`, memory walk and prop
// walk verbatim, with the prop-found block left inline); `signed char` `slot_index` scores 301 on H (`996 B, fr=0x24`)
// and 279 on the 4-form (`980 B, +0x3, fr=0x20`). Tying 297 on H (`996 B, fr=0x24`): `do/while` bit search with cached
// `high_water`/`bitmap` (with or without early `return 0` or inline counted-bit helper), `for`-loop `high_water` local,
// existing `data_find_index` (`data_array.h`), cached bitmap word local, shared pool-iterator init helper, `signed char`
// and `byte` `memory_index`, `thiscall` member methods for the slot loop, memory walk and handler lookup, `for`-loop
// prop/actor walks, inline prop-clear/actor-notify body helpers, a file-local inline three-argument prop-release helper
// called with `(NONE, NONE, prop_walk.index)`, `memory[memory_index].type > NONE`, a file-local inline counts-decrement
// helper, and all three inline helpers combined. On the 4-form, reading `g_46eeb8[type] + 0x1c` through a table pointer
// local ties 4 (`980 B, +0x40`). Body unchanged at 59.
// M3 lane GB r162 (19 untried compiled fast trials + 2 repros across 2 batches with all 9 matched peers 0xf0fd0,
// 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats on
// 0x1e1a00; control 59 at 974/980 B, +0x40; 4-form rebuilt 4 at 980/980 B, +0x40, fr=0x20; handler-named H rebuilt 297
// at 996/980 B, +0x2, fr=0x24; body unchanged): on main, a bit-testing member method on the definition flags and a
// nested `if (definition)` with a bool-converted shift test each score 54 (`976 B`, -5 under bar, no dead-slot byte
// store). On the 4-form, a pointer-to-member for `s_slot_handler::stop` ties 4 (`980 B, +0x40`). On handler-named H
// (16 trials): `4 - memory_index > 0` stops strength reduction and drops `fr=0x20` (`277`, `980/980 B, +0x3`, still
// keeping `actor_offset` in `EBX`); `for (short memory_index = -4; memory_index < 0; memory_index++)` indexing `+ 4`
// scores 296 (`996 B, fr=0x24`); a function-wide `g_4f55f0` pool local 302 (`995 B, fr=0x28`); an entry `actor_slot`
// masked local 341 (`1028 B, fr=0x28`); and a `{ prop; s_record_pool_iterator }` struct (assigning `prop` in the
// `while` or re-indexing from the iterator), a shared pool-iterator initializer helper for both scans, `thiscall`
// iterator wrapper structs for the prop walk and both pool scans, combined call-block locals inside `if
// (handler->stop)`, an `actor_offset` local (0x1dfb90 idiom), a pointer-to-member for `handler->stop`, existing
// `s_slot_target_list` in the memory walk, an unsigned `0xffffu` entry mask, a raw byte actor view for the tail
// offsets, and a raw byte-cast memory array all tie 297 (`996 B, fr=0x24`). Body unchanged at 59.
// M3 lane 15 r232 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150 and 0x1e23c0, all MATCH; control 59 at
// 974/980 B): on main's body, the definition looked up from the cached actor's +0x54 in place of a fresh lookup 89
// (962 B); the closing view block on the cached actor 276 (984 B); the definition bit tested as `& 8` 59 (same code); a
// `long` memory index 486 (1166 B: the walk is no longer strength-reduced); a `long` slot index 297 (958 B). The match
// still needs the held parts listed above. Body unchanged.
// andrewnakas lanes HL and HM (reduced image; forced builds with the setter gate opened at the previous function).
// The held 4-form (`actor != other` plus the false-then-set `bool counted` flag, still match-only under the
// coordinator's ruling) gets +0x316's base/index order right only through its symbol load: the index temp is a
// value-table temp, and those take a fresh 32-symbol block above the peak symbol count, so the 4-form's block 0x200
// (main 0x1e0, 15 symbols short) ranks it under the pool deref; blocks 0x220-0x280 give 8 (the walk's four
// base/index orders at +0xaa..+0xe3 flip). Its last 4 does not depend on the block: the back end hands scratch temps
// to eax, ecx, edx in turn (one cursor per function, a busy register is skipped); the type load finds eax taken by
// the slot-address lea and takes ecx, so the handler load starts at edx and gets it, and the lea must then precede
// `mov edx`. Setting the cursor to ecx at the handler pick alone gives a byte MATCH. Retail needs one more scratch
// value between the type and handler loads, or a preference pick there. Same code (4): pointer-arithmetic or
// `(long)` table index, `[0].stop`, `4 > slot_index`, `(*stop)(..)`, `if (!stop) continue;`, a byte-offset stop
// read, `(*(actor-> slots + i)).type`, type as short/long/int local, handler local, both, const handler; a
// `t_slot_proc const &stop` 299, the slot pointer named before the stop read 297; h2m legalise with the cursor
// decision as target (154 mutations) none below 4. Named one-use locals and casts never add a cursor step (copies
// are propagated before registers are picked). Body unchanged.
// M3 lane 15 r235 (H2M_FAST with 0x1e22d0, 0x1e2150, 0x1e23c0, 0xf0fd0 and 0x1fb360, all MATCH each run; control 59 at
// 974/980 B, +0x40). The block under the definition test (live count down, lost count and time when `value` is set,
// the three entry slots cleared) moved into a new file-local static inline helper taking the actor index and the
// flag: on main 59 (974 B, same rows); on the listed 4 form 4 (980 B, the slot loop's `lea` still ahead of the handler
// loads); on the 4 form with the handler named and its stop tested and called through it 297 (996 B, +0x2), also with
// the helper __forceinline 297; the 4 form with the helper __forceinline 4. The handler-named 4 form without the
// helper re-measured 297. The helper is expanded in every case and changes no row. Body unchanged.
// M3 lane 16 r280 (fast and plain with 0x1e1a00's file and its callers, all MATCH; control 59 at 974/980 B, +0x40):
// the three-entry clear loop as a plain `for` in place of `do ... while (++i < 3)` 58 (a loop-shape change, match-only, so not kept; on the listed 4 form
// still 4). The memory walk's release through the named entry pointer (`memory->type = NONE`) 294 (990 B), on the
// 4 form 304. With the for loop at 58: `actor != other` 57 (a compare order, match-only); the definition bit in a named bool 58; the
// unit byte tested as `!*(byte *)(unit + 0xaa)` 58; the slot loop's handler in a const pointer local 58 (on the 4
// form 4). The 4 form still has only the slot loop's `lea` ahead of the handler loads.
// M3 lane GA r171 (10 untried compiled single-file fast trials + 4-form repro with all 9 matched peers 0xf0fd0,
// 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats on
// 0x1e1a00; control 59 at 974/980 B, +0x40, fr=0x20, al=82, mk=5; 4-form repro 4 at 980/980 B, +0x40, al=76, mk=1;
// body unchanged): on the 4-form, direct entry pool lookup without `actor_get`, post-increment `slot_index++`, a
// `while` slot loop, mismatched base-plus-0x90 slot call-arg addressing, raw byte-offset slot type load, and direct
// table lookup without `stop` plus base-plus-0x90 arg addressing all tie 4 (`980/980 B, +0x40`, same `lea` ahead of
// handler loads); `if`/`else` split `stop` call 282 (`964 B, +0x31, fr=0x20`, still hoists `lea` ahead of handler);
// fresh `actor_get(actor_index)` in the slot call arg 273 (`980 B, +0x3, fr=0x20`, avoids early `lea` yet still picks
// `edx` for the handler load). On main, a file-local inline bit-3 predicate on `definition` and existing
// `bit_vector_test` paired with a `for` counts-clear loop each score 54 (`976 B, fr=0x20, al=79, mk=3`, -5 under keep
// bar, dropping retail's dead-slot byte store). Body unchanged at 59.
// M3 lane 15 r247 (fast screens; control 59 at 974/980 B; the listed 4 form rebuilt, 4 at 980 B). Allocator reading
// on the 4 form: the handler load takes EDX, which the slot `lea` reads, so the `lea` has to be emitted ahead of it;
// with retail's ECX the `lea` is free to sink below the test. On the 4 form: `counted` assigned in an if/else with no
// initialiser 52 (976 B, no byte store); the stop pointer declared once ahead of the loop 4 (same code); the type read
// through a fresh actor_get 298 (996 B); the loop test as `actor->current >= slot_index` 6; `counted` declared ahead of
// the slot loop 4 (same code). Body unchanged at 59.
// M3 lane GA r179 (14 compiled untried fast trials + 2 repros with all 9 matched peers 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats on 0x1e1a00; control 59 at
// 974/980 B, +0x40; 4-form rebuilt 4 at 980/980 B, +0x40, fr=0x20; handler-named H rebuilt 297 at 996/980 B, +0x2,
// fr=0x24; body unchanged): on main, `(bool)((*(dword *)definition >> 3) & 1)` inline scores 54 (`976 B`, -5 under keep
// bar, `shr`/`test` without the dead-slot byte store); `short i = 0` in the counts `do/while` loop scores 58 (`974 B`,
// -1, fixing `+0x316`'s base/index order); `prop_iterator.datum_index = NONE` and naming `squad_index`+`unit_index`
// locals both tie 59 (`974 B`). On the 4-form, `bool counted = definition && (bool)((*(dword *)definition >> 3) & 1)`
// scores 53 (`976 B`, no byte store), and `prop_iterator.datum_index = NONE` ties 4 (`980 B, +0x40`). On handler-named
// H, `unit_index` local alone, `squad_index` local alone, both together, `prop_iterator.datum_index = NONE`, flipped
// `!actor->unknown00a[0]`, `actor->memory[memory_index].type >= 0`, `actor == other` `continue` + locals + `datum_index`,
// and initializing `prop_iterator` (with `datum_index = NONE`) ahead of `actor->first_prop_index = NONE` + locals all
// tie 297 (`996 B, fr=0x24`). Body unchanged at 59.
// M3 lane GB r185 (14 untried compiled single-file fast trials + H repro with all 9 matched peers 0xf0fd0, 0x1fb360,
// 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats on 0x1e1a00;
// control 59 at 974/980 B, +0x40, fr=0x20; handler-named H rebuilt 297 at 996/980 B, +0x2, fr=0x24; body unchanged):
// on the 4-form, hoisting a `g_46eeb8` table pointer ahead of `actor_get` and widening the slot bound compare to
// `(long)slot_index <= actor->current` both tie 4 (`980/980 B, +0x40`, same code); a derived slot-struct dispatch
// method flips to 297 (`996 B, fr=0x24`); moving the full definition lookup, counted test and counts clear into a
// file-local plain `static inline` helper stays out of line at 193 (`857 B, fr=0x20`; 194 on main, 383 on H). On
// handler-named H: a `for`-condition bit-search helper in the prop scan followed by an `index < high_water_index`
// check flips back to retail's `fr=0x20` layout and matches the prologue, slot loop (`lea` after `test`), memory walk
// and prop walk verbatim at 178 (`958/980 B, +0x1b2`); naming `actor_get(actor_index)->memory` as the walk-body array
// pointer 279 (`980/980 B, fr=0x24`); an iterator-next helper setting end defaults ahead of `if (index != NONE)` 313
// (`996 B, fr=0x28`); and an `index == NONE`-first iterator-next helper without initialization, short-circuit `&&` with
// a bool-returning inline memory-decline helper, aggregate `{ NONE, actor_get(actor_index)->first_prop_index }` prop
// walk initialization, reading `actor->unknown054` at the top of the non-swarm arm, and a two-argument inline handler
// getter taking `(actor, slot_index)` all tie 297 (`996 B, fr=0x24`). Body unchanged at 59.
// F655. With actor first and the definition bit stored, testing the slot bound before the
// handler lookup with a saved stop / named handler 4/297. NOT kept at 4 because the slot
// address is still early and the comparison order and flag need a match. Clearing the
// pointer on overflow 257/100, selecting into it 297/297. With the handler named,
// binding the pool per step with record / datum iterators 297/178, carrying just the
// index 288/283, advancing it on record success 297, rebinding on resumption 297/297.
// Testing the original actor after selecting the owner or invitation 260 each, after
// reading the actor pool / joint pool / joint data 297/297/297.
// M3 lane GA r190 (12 untried compiled single-file fast trials with all 9 matched peers 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats on 0x1e1a00; control 59 at
// 974/980 B, +0x40, fr=0x20; body unchanged): on main, a typed counts record with `short i = 0` in the counts loop and
// `bool counted = definition && ((*(dword *)definition & 8) != 0)` each score 58 (`974 B, +0x40`, -1 under keep bar);
// `s_slot_handler const *handler` with `stop` ties 59 (`974 B`, identical code); handler-named H on main (keeping
// `other != actor` and the inline definition test) 289 (`990 B, +0x2, fr=0x24`). On the 4-form, `(*g_46eeb8[...]).stop`,
// `counted = (*(dword *)definition & 8) != 0` (still emits the dead-slot byte store before `je`), `t_slot_proc const
// stop`, and `short i = 0` in the counts loop all tie 4 (`980/980 B, +0x40`). On handler-named H, `s_slot_handler const
// *handler`, `short i = 0` in the counts loop, and explicit `!= 0` on `unknown00a[0]` / `unknown007` / `unknown009` all
// tie 297 (`996 B, fr=0x24`), and a pointer-walked counts loop alone scores 298 (`997 B, fr=0x24`). Body unchanged at
// 59.
// AC797. At +0x40 the handler still takes EDX before the callback can use ECX, so the slot
// address has to come first. The earlier 4 at 980 bytes differs only in rows 20-23.
// actor_datum_get with the owner and prop views 59, also with the fresh invitation owner
// and element_502424_get 59. The swarm leader fields 59. handler_object_get for the unit
// fixes only +0x316 at 58. actor_perception_index reloads the pool at +0x25c and scores 165.
// On the actor datum, bit_vector_test on the definition dword or a byte inside the guard
// 55 each (test after the shift, no byte store). prop_ref_get with the typed owner clear
// through data_iterator_next_inlined or data_datum_iterator_next_inlined 59 each.
// Testing and calling stop through the handler with the guarded bit_vector_test result
// and actor first, the typed invitation owner, either typed prop step, or the leader
// and unit getters give 297 each (0x24 frame). actor_perception_index restores the
// slot sequence but delays saving EBX and adds the pool lookup, 173. Body stays at 59.
// M3 lane GA r195 (12 untried compiled single-file fast trials with all 9 matched peers 0xf0fd0, 0x1fb360, 0x1e22d0,
// 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00 and 0x26be30 MATCH every run, 0 caveats on 0x1e1a00; control 59 at
// 974/980 B, +0x40, fr=0x20; body unchanged): on main, a 1-bit bool bitfield view on definition bit 3 (inline or nested
// `if`) and combining that with typed counts/prop/unit/globals views and `for (short i = 0; i < 3; ++i)` each score 58
// (`974 B, +0x40`, -1 under keep bar, fixing `+0x316`'s base/index order while keeping `test byte ptr [eax], 8`). On
// the 4-form, array-indexed entry actor lookup and an entry-only `g_4f55f0` pool local both tie 4 (`980/980 B, +0x40`,
// `lea` still ahead of handler loads); the 1-bit bool bitfield in `counted` scores 6 (`980 B, +0x40`, emitting byte
// `mov al`/`shr al, 3` instead of retail's dword shift); `(unsigned short)slot_index < 4` scores 258 (`964 B, +0x31`,
// `sbb`); `(word)actor_index` entry lookup scores 321 (`1012 B, +0x0`). On handler-named H, the 1-bit bool bitfield
// with `short` counts `for` loop, loop-local `g_502424` pool ahead of the memory `if`, four-field-initialized
// `s_data_datum_iterator` with `data_datum_iterator_next_inlined`, and `while (true)` `break` prop scan over
// `data_iterator_next_inlined` all tie 297 (`996/980 B, fr=0x24`). Body unchanged at 59.
// M3 lane 13 r261 (fast screens with 0xf0fd0, 0x1fb360, 0x1e22d0, 0x1e2150, 0x1e23c0, 0x1e1250, 0x1e4990, 0x26be00
// and 0x26be30, all MATCH each run; control 59 at 974/980 B, aligned 13; the listed 4 form rebuilt 4 at 980 B, the
// handler-named form 297 at 996 B, the slot pointer named after the stop read 297, the argument as a NULL pointer
// assigned under `slot_index < 4` 281 at 964 B). On the 4 form: the slot's type read as the low half of a four-byte
// read (`(short)*(long *)&actor->slots[slot_index]`) 4; as `(short)(*(dword *)&slot & 0xffff)` 4; through a 16-bit
// bit-field view of the slot's first word 4 (the same code each: the conversion folds before registers are picked,
// so no pick is added between the type and the handler loads). On the handler-named form: the walk body's entry
// addressed by `sizeof` arithmetic off the owner's array 297; the walk index declared and cleared right after the
// actor lookup with the walk as `for (; memory_index < 4; ...)` 297; the type as the low half of a four-byte read
// 297 (the same code each). Register ledger of the four rebuilt forms: the cached actor ranks 14 on the 4 form, 16
// with the slot pointer named (the call block then counts six values in place of seven, the select's result no
// longer being a value of its own) and 18 with the handler named (the test block counts six in place of five),
// against the memory walk's stepped pointer at 15 in each. In all four the slot address is generated ahead of the
// type load, which reads through it, and the `lea` is then sunk as far as the registers allow: on the 4 form the
// scratch picks run pool ECX, slot offset EDX, type ECX (EAX is bound to the address for the whole block), handler
// EDX (the offset is dead once the address is formed), so the `lea` stays ahead of the handler load; with the
// if-assigned argument the address takes the offset's own register and the `lea` lands between the stop test and its
// jump as in retail, but the select is a branch. The calls that end the slot loop and the prop walk also count the
// actor pool's global as a value of their blocks. NOT kept (no form below 59 but the listed match-only 4 form). Body
// unchanged at 59.
// F671. Main 59, rewrite best 4 at 980 bytes. At +0x40 the handler takes EDX so the slot
// address must precede its load. The callback local leaves those four rows. NOT kept because
// the comparison order and guarded definition flag need a match. Calling joint_decline 392,
// existing cleanup with the handler named 297. slot_walk_advance 299 on either version
// (bound reloaded). Unit presence before kind 299, kind then handle 22 (unit loaded early,
// NOT kept), kind then presence or both presence tests 299. Unit arm first with the saved,
// applicable or shared handle 113/298/308, separate unit processing 297. Array lengths for
// memory, slots or both 297/100/100 (unsigned slot test), memory with callback 4. Motion
// fields on the handler and callback versions 297/4, looked up after 0x26dc20 167/301.
// Starting both scans after the last node release 280 with the handler, callback or
// current-datum iterator (980 bytes, frame 0x24). Body unchanged.
// @retail 0x1e1a00
void __stdcall function_1e1a00(long actor_index, bool value)
{
	s_actor_view *actor = actor_get(actor_index);
	for (short slot_index = 0; slot_index <= actor->current; ++slot_index)
	{
		t_slot_proc stop = g_46eeb8[actor->slots[slot_index].type]->stop;
		if (stop)
			stop(actor_index, slot_index < 4 ? &actor->slots[slot_index] : NULL);
	}
	actor->current = NONE;
	function_258600(actor_index);
	for (short memory_index = 0; memory_index < 4; memory_index++)
	{
		if (actor->memory[memory_index].type != NONE)
		{
			s_actor_view *owner = actor_get(actor_index);
			s_slot_memory_entry *memory = &owner->memory[memory_index];
			byte *entry = g_502424->data + (memory->unknown4 & 0xffff) * 0xbc;
			*(long *)(entry + *(short *)((byte *)memory + 2) * 12 + 4) = NONE;
			*(short *)(entry + *(short *)((byte *)memory + 2) * 12 + 8) = 1;
			owner->memory[memory_index].type = NONE;
		}
	}
	if (actor->unknown00a[0])
		function_203fb0(actor_index);
	else
		function_203ed0(actor_index, value);
	if (actor->unknown07c != NONE)
		function_2694d0(actor->unknown07c, actor_index);
	s_iterator prop_walk;
	function_26be00(actor_index, &prop_walk);
	while (function_26be30(&prop_walk))
	{
		function_1e2150(actor_index, prop_walk.index);
		s_prop_node_view *node = prop_node_get(prop_walk.index);
		if (node->view_index != NONE)
			record_pool_release(g_502414, node->view_index);
		record_pool_release(g_502418, prop_walk.index);
	}
	actor->first_prop_index = NONE;
	s_record_pool_iterator prop_iterator;
	byte *prop;
	prop_iterator.data = g_50241c;
	prop_iterator.index = NONE;
	while ((prop = data_iterator_next_inlined(&prop_iterator)) != NULL)
	{
		if (*(long *)(prop + 0x1c) == actor_index)
			*(long *)(prop + 0x1c) = NONE;
	}
	s_actor_iterator iterator;
	function_x66da2b(&iterator, false);
	s_actor_view *other;
	while ((other = (s_actor_view *)function_1e46c0(&iterator)) != NULL)
	{
		if (other != actor)
			function_1e1740(iterator.actor_index, actor_index);
	}
	function_2628f0(actor_index, g_470fa0);
	if (*(long *)((byte *)actor + 0x3f4) != NONE)
		function_26dc20(actor_index);
	if (actor->unknown007)
	{
		if (*(long *)((byte *)actor + 0x1c) != NONE)
			swarm_leader_detach(actor_index);
	}
	else
	{
		if (actor->unknown018 != NONE)
		{
			byte *unit = (byte *)ai_object_get(actor->unknown018);
			if (*(byte *)(unit + 0xaa) == 0)
				*(long *)(unit + 0x3d8) = actor->unknown054;
		}
		function_1e1250(actor_index);
	}
	byte *definition = (byte *)function_1e4990(actor_get(actor_index)->unknown054);
	if (definition && ((*(dword *)definition >> 3) & 1))
	{
		byte *counts = (byte *)g_5047f4;
		--*(short *)(counts + 6);
		if (value)
		{
			++*(short *)(counts + 8);
			*(long *)(counts + 0xc) = g_510c54->game_time;
		}
		long i = 0;
		do
		{
			if (*(long *)(counts + 0x18 + i * 4) == actor_index)
			{
				*(long *)(counts + 0x18 + i * 4) = NONE;
				*(short *)(counts + 0x12 + i * 2) = 0;
			}
		} while (++i < 3);
	}
	s_actor_view *actor_view = actor_get(actor_index);
	if (actor_view->unknown009)
	{
		actor_view->unknown009 = false;
		*(long *)((byte *)actor_view + 0x10) = g_510c54->game_time;
		--*(short *)((byte *)g_4f55d0 + 0x36a);
	}
	record_pool_release(g_4f55f0, actor_index);
}

long __stdcall function_1dfb90(long definition_index);
void function_1e3b60(long actor_index);

/* the initial team of each actor type */
extern short const g_44aee8[20];

// @retail 0x1e0160
long __stdcall function_1e0160(long entry_index, long squad_index, long unit_index, bool flag)
{
	long actor_index = NONE;
	long resolved_squad = squad_index;
	long const *unit_reference = &unit_index;
	bool const *flag_reference = &flag;
	byte *squad = NULL;
	if (squad_index != NONE)
		squad = g_51e9d8->data + (squad_index & 0xffff) * 0x98;
	if (*unit_reference != NONE && entry_index != NONE)
	{
		actor_index = function_1dfb90(entry_index);
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			function_1e0d50(actor_index, *unit_reference);
			if (squad_index == NONE)
				function_203f60(actor_index);
			else
			{
				if (!(squad_index & 0xffff0000))
					resolved_squad = (*(short *)squad << 16) | (squad_index & 0xffff);
				function_203d70(actor_index, (short)resolved_squad, false);
			}
			byte *unit = (byte *)ai_object_get(*unit_reference);
			short entry_team = 0;
			if (resolved_squad != NONE)
			{
				byte *entry = *(byte **)((byte *)g_4e0350 + 0x164) + (resolved_squad & 0xffff) * 0x74;
				if (entry)
					entry_team = *(short *)(entry + 0x24);
			}
			short unit_team;
			if (entry_team != 0)
				function_1e1150(actor_index, entry_team);
			else if (unit && (unit_team = *(short *)(unit + 0x138)) != NONE && unit_team != 0)
				function_1e1150(actor_index, unit_team);
			else
				function_1e1150(actor_index, g_44aee8[actor->unknown004]);
			if (squad && !squad[0x76] && actor->unknown024 != 0)
				squad[0x76] = (byte)actor->unknown024;
			actor->unknown084 = *flag_reference ? 0 : 3;
			function_1e3b60(actor_index);
			if (*(short *)((byte *)actor + 0x254) == NONE)
			{
				if (*(long *)((byte *)actor + 0x1c) != NONE)
					swarm_leader_detach(actor_index);
				function_1e1a00(actor_index, 0);
				actor_index = NONE;
			}
		}
	}
	return actor_index;
}

void __stdcall swarm_leader_attach(long actor_index, long perception_index);

// @retail 0x1e02f0
long __stdcall function_1e02f0(long entry_index, long squad_index, long unit_index, long perception_index, bool flag)
{
	long actor_index = NONE;
	long const *unit_reference = &unit_index;
	long const *perception_reference = &perception_index;
	bool const *flag_reference = &flag;
	byte *squad = NULL;
	if (squad_index != NONE)
		squad = g_51e9d8->data + (squad_index & 0xffff) * 0x98;
	if ((*unit_reference != NONE || *perception_reference != NONE) && entry_index != NONE)
	{
		actor_index = function_1dfb90(entry_index);
		if (actor_index != NONE)
		{
			s_actor_view *actor = actor_get(actor_index);
			if (*unit_reference != NONE)
				function_1e0d50(actor_index, *unit_reference);
			else if (*perception_reference != NONE)
				swarm_leader_attach(actor_index, *perception_reference);
			if (squad_index == NONE)
				function_203f60(actor_index);
			else
			{
				if (!(squad_index & 0xffff0000))
					squad_index = (*(short *)squad << 16) | (squad_index & 0xffff);
				function_203d70(actor_index, (short)squad_index, false);
			}
			byte *unit = *unit_reference != NONE ? (byte *)ai_object_get(*unit_reference) : NULL;
			short entry_team = 0;
			if (squad_index != NONE)
			{
				byte *entry = *(byte **)((byte *)g_4e0350 + 0x164) + (squad_index & 0xffff) * 0x74;
				if (entry)
					entry_team = *(short *)(entry + 0x24);
			}
			short unit_team;
			if (entry_team != 0)
				function_1e1150(actor_index, entry_team);
			else if (unit && (unit_team = *(short *)(unit + 0x138)) != NONE && unit_team != 0)
				function_1e1150(actor_index, unit_team);
			else
				function_1e1150(actor_index, g_44aee8[actor->unknown004]);
			if (squad && !squad[0x76] && actor->unknown024 != 0)
				squad[0x76] = (byte)actor->unknown024;
			actor->unknown084 = *flag_reference ? 0 : 3;
			function_1e3b60(actor_index);
			if (*(short *)((byte *)actor + 0x254) == NONE)
			{
				if (*(long *)((byte *)actor + 0x1c) != NONE)
					swarm_leader_detach(actor_index);
				function_1e1a00(actor_index, 0);
				actor_index = NONE;
			}
		}
	}
	return actor_index;
}

#include "unit_requests.h"

void function_caf00(long unit_index);
long function_1e4a10(long tag_index);
void function_d5c90(long object_index, real *body_vitality, real *shield_vitality);
bool function_1df5d0(short first, short second);
bool function_1e11b0(long actor_index, bool active);
bool function_114b60(short entry_index, short fallback_index, long unit_index, long priority, void const *extra);

real function_259a0(dword *seed);
long function_1469f0(real seconds);
void *character_grenade_settings_get(long character_index, short key);
long function_cbd50(long unit_index, short weapon_index);
void __stdcall function_c6f80(long unit_index, long ticks, long flags);
void function_101a10(long weapon_index, real fraction);
void function_1018b0(long weapon_index, short const *rounds);

